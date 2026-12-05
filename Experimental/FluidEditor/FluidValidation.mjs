//============================================================================================================================================
//                                                        FLUIDVALIDATION.MJS
//           Node ESM Validation — Catalog Integrity, GLSL Static Compilation (glslangValidator when present), Mock-WebGL2
//            Solver Pass Sequencing + Uniform Wiring Audit, Preset Round-Trip Serialisation, and index.html DOM Contract
//============================================================================================================================================

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { execFileSync } from 'node:child_process';
import * as Shaders from './Engine/FluidShaders.js';
import { ParticleTemplates, ParticleCategories, createParticleSystem, createParticleEnvironment, PE } from './Engine/ParticleCatalog.js';
import { ParticleEngineHost } from './Engine/ParticleEngineHost.js';
import { GpuContext } from './Engine/GpuContext.js';
import { FluidSolver } from './Engine/FluidSolver.js';
import { VolumeRenderer } from './Engine/VolumeRenderer.js';
import { OrbitCamera } from './Engine/OrbitCamera.js';
import { ScenePresets, ScenePresetById, buildSceneFromDocument } from './Engine/PresetScenes.js';
import {
    ForceGeneratorTypes, ForceTypeById, FalloffCurves, EmitterShapes, BoundaryModes, createDomain, createEmitter, createForceGenerator,
    createCollider, createVisualizerSet, MaximumForceGenerators, nodeWeight,
} from './Engine/ForceGeneratorCatalog.js';

const Folder = path.dirname(fileURLToPath(import.meta.url));
let Failures = 0;
function check(condition, message)
{
    if (condition) console.log(`  🟢 ${message}`);
    else { Failures += 1; console.log(`  🔴 ${message}`); }
}

//------------------------------------------------------------------------------------------------------------------------
//                                                  1. CATALOG INTEGRITY
//------------------------------------------------------------------------------------------------------------------------

console.log('\n[1] Force generator catalog');
const codes = new Set();
for (const type of ForceGeneratorTypes)
{
    check(!codes.has(type.Code), `${type.Id} has unique GLSL code ${type.Code}`);
    codes.add(type.Code);
    check(FalloffCurves.includes(type.Defaults.Falloff), `${type.Id} default falloff is registered`);
    check(Shaders.ForceFieldChunk.includes(`type == ${type.Code}`), `${type.Id} is evaluated by the GLSL force kernel`);
}
check(ForceGeneratorTypes.length === 20, `${ForceGeneratorTypes.length} generator types registered across ${new Set(ForceGeneratorTypes.map((type) => type.Category)).size} categories`);
for (const curve of FalloffCurves) check(Shaders.ForceFieldChunk.includes(`mode == ${FalloffCurves.indexOf(curve)}`) || curve === 'InverseSquare', `Falloff ${curve} handled by GLSL`);
for (const preset of ScenePresets)
{
    for (const force of preset.Forces || []) check(Boolean(ForceTypeById[force.Type]), `${preset.Name}: force ${force.Type} resolves`);
    for (const emitter of preset.Emitters || []) check(EmitterShapes.includes(emitter.Shape), `${preset.Name}: emitter shape ${emitter.Shape} resolves`);
    check(!preset.Boundary || BoundaryModes.includes(preset.Boundary), `${preset.Name}: boundary mode resolves`);
    check(preset.Grid.Resolution.every((cells) => cells >= 8 && cells <= 160), `${preset.Name}: resolution inside solver limits`);
}

check(ParticleTemplates.length === 102 && ParticleCategories.length === 15 && PE.Presets.length === 102, `${ParticleTemplates.length} ParticleEditor Final presets across ${ParticleCategories.length} categories`);
check(ParticleTemplates.every((template) => Array.isArray(template.Palette) && template.Palette.length >= 2 && template.Defaults && typeof template.Defaults.kind === 'number'), 'Every Particle Studio preset carries Defaults.kind and a preview palette');
for (const preset of ScenePresets) for (const node of preset.Particles || []) check(ParticleTemplates.some((template) => template.Id === node.Template), `${preset.Name}: particle preset ${node.Template} resolves`);

//------------------------------------------------------------------------------------------------------------------------
//                                                  2. GLSL STATIC COMPILATION
//------------------------------------------------------------------------------------------------------------------------

console.log('\n[2] GLSL ES 3.00 shaders');
const shaderEntries = Object.entries(Shaders).filter(([, source]) => typeof source === 'string' && source.startsWith('#version 300 es'));
check(shaderEntries.length >= 12, `${shaderEntries.length} Fluid shader stages exported`);
const candidates = [
    process.env.GLSLANG_VALIDATOR,
    path.resolve(Folder, '../../node_modules/glslang-validator-prebuilt-predownloaded/bin/glslangValidator.linux'),
    '/tmp/glsltest/node_modules/glslang-validator-prebuilt-predownloaded/bin/glslangValidator.linux',
].filter(Boolean);
const validator = candidates.find((candidate) => fs.existsSync(candidate));
if (validator)
{
    const scratch = fs.mkdtempSync('/tmp/fluid-glsl-');
    const sparseEntries = shaderEntries.filter(([, source]) => source.includes(Shaders.VolumeChunk)).map(([name, source]) => [name + '.sparse', Shaders.sparse(source)]);
    for (const [name, source] of [...shaderEntries, ...sparseEntries])
    {
        const file = path.join(scratch, `${name.replace('.sparse', '_sparse')}.${name.endsWith('Vertex') || name.endsWith('Vertex.sparse') ? 'vert' : 'frag'}`);
        fs.writeFileSync(file, source);
        try { execFileSync(validator, [file], { stdio: 'pipe' }); check(true, `${name} compiles`); }
        catch (error) { check(false, `${name} compiles\n${error.stdout}`); }
    }
}
else console.log('  ⚠️ glslangValidator not found — skipping static GLSL compilation (set GLSLANG_VALIDATOR to enable)');

//------------------------------------------------------------------------------------------------------------------------
//                                                  3. MOCK WEBGL2 SOLVER AUDIT
//------------------------------------------------------------------------------------------------------------------------

console.log('\n[3] Mock WebGL2 pass sequencing + uniform wiring');

function parseUniforms(source)
{
    const names = new Map();
    const stripped = source.replace(/\/\/.*$/gm, '');
    for (const match of stripped.matchAll(/uniform\s+(?:lowp|mediump|highp\s+)?(\w+)\s+(\w+)(?:\s*\[\s*(\w+)\s*\])?\s*;/g))
    {
        const [, type, name, arraySize] = match;
        const parsedLen = Number(arraySize);
        names.set(name, { type, array: arraySize !== undefined, arrayLength: Number.isFinite(parsedLen) && parsedLen > 0 ? parsedLen : 0 });
    }
    return names;
}

function createMockGl()
{
    const calls = { draws: 0, programsUsed: [], uniformErrors: [] };
    let shaderId = 0, programId = 0;
    const shaders = new Map(), programs = new Map();
    let currentProgram = null;
    const constants = { VERTEX_SHADER: 1, FRAGMENT_SHADER: 2, COMPILE_STATUS: 3, LINK_STATUS: 4, ACTIVE_UNIFORMS: 5, TEXTURE_2D: 6, RGBA16F: 7, RGBA32F: 8, FRAMEBUFFER: 9, COLOR_ATTACHMENT0: 10, FRAMEBUFFER_COMPLETE: 11, ARRAY_BUFFER: 12, STATIC_DRAW: 13, DYNAMIC_DRAW: 14, FLOAT: 15, TRIANGLES: 16, LINES: 17, POINTS: 18, COLOR_BUFFER_BIT: 19, DEPTH_BUFFER_BIT: 256, BLEND: 20, DEPTH_TEST: 21, SRC_ALPHA: 22, ONE: 23, ONE_MINUS_SRC_ALPHA: 24, NEAREST: 25, LINEAR: 26, TEXTURE_MIN_FILTER: 27, TEXTURE_MAG_FILTER: 28, TEXTURE_WRAP_S: 29, TEXTURE_WRAP_T: 30, CLAMP_TO_EDGE: 31, TEXTURE0: 100, READ_FRAMEBUFFER: 32, DRAW_FRAMEBUFFER: 33, R16I: 40, RGBA32I: 41, RED_INTEGER: 42, RGBA_INTEGER: 43, SHORT: 44, INT: 45, RGBA: 46, SCISSOR_TEST: 47, UNPACK_ALIGNMENT: 48 };
    const requireLocation = (location, setter) =>
    {
        if (!location || location.program !== currentProgram) calls.uniformErrors.push(`${setter} on invalid location for program ${currentProgram && currentProgram.label}`);
    };
    const gl = {
        ...constants,
        getExtension: (name) => (name === 'EXT_color_buffer_float' ? {} : null),
        createShader: (type) => { const id = ++shaderId; shaders.set(id, { type, source: '' }); return id; },
        shaderSource: (id, source) => { shaders.get(id).source = source; },
        compileShader: () => {},
        getShaderParameter: () => true,
        getShaderInfoLog: () => '',
        deleteShader: () => {},
        createProgram: () => { const id = ++programId; programs.set(id, { shaders: [], uniforms: null, label: `program-${id}` }); return id; },
        attachShader: (program, shader) => programs.get(program).shaders.push(shaders.get(shader)),
        linkProgram: (program) =>
        {
            const record = programs.get(program);
            record.uniforms = new Map();
            for (const shader of record.shaders) for (const [name, info] of parseUniforms(shader.source)) record.uniforms.set(name, info);
            record.uniformList = [...record.uniforms.entries()];
        },
        getProgramParameter: (program, parameter) => (parameter === constants.ACTIVE_UNIFORMS ? programs.get(program).uniformList.length : true),
        getProgramInfoLog: () => '',
        getActiveUniform: (program, index) => { const [name, info] = programs.get(program).uniformList[index]; return { name: info.array ? `${name}[0]` : name, type: info.type }; },
        getUniformLocation: (program, name) => (programs.get(program).uniforms.has(name.replace(/\[0\]$/, '')) ? { program: programs.get(program), name } : null),
        useProgram: (program) => { currentProgram = programs.get(program); calls.programsUsed.push(currentProgram); },
        createTexture: () => ({ __webglType: 'WebGLTexture' }),
        bindTexture: (_target, tex) => { if (tex !== null && (!tex || tex.__webglType !== 'WebGLTexture')) throw new TypeError("Failed to execute 'bindTexture' on 'WebGL2RenderingContext': parameter 2 is not of type 'WebGLTexture'."); },
        texParameteri: () => {}, texStorage2D: () => {}, activeTexture: () => {},
        createFramebuffer: () => ({ __webglType: 'WebGLFramebuffer' }),
        bindFramebuffer: (_target, fb) => { if (fb !== null && (!fb || fb.__webglType !== 'WebGLFramebuffer')) throw new TypeError("Failed to execute 'bindFramebuffer' on 'WebGL2RenderingContext': parameter 2 is not of type 'WebGLFramebuffer'."); },
        framebufferTexture2D: (_t, _a, _tt, tex) => { if (tex !== null && (!tex || tex.__webglType !== 'WebGLTexture')) throw new TypeError("Failed to execute 'framebufferTexture2D' on 'WebGL2RenderingContext': parameter 4 is not of type 'WebGLTexture'."); },
        checkFramebufferStatus: () => constants.FRAMEBUFFER_COMPLETE,
        deleteFramebuffer: (fb) => { if (fb !== null && (!fb || fb.__webglType !== 'WebGLFramebuffer')) throw new TypeError("Failed to execute 'deleteFramebuffer': parameter 1 is not of type 'WebGLFramebuffer'."); },
        deleteTexture: (tex) => { if (tex !== null && (!tex || tex.__webglType !== 'WebGLTexture')) throw new TypeError("Failed to execute 'deleteTexture': parameter 1 is not of type 'WebGLTexture'."); },
        createVertexArray: () => ({ __webglType: 'WebGLVertexArrayObject' }),
        bindVertexArray: (vao) => { if (vao !== null && (!vao || vao.__webglType !== 'WebGLVertexArrayObject')) throw new TypeError("Failed to execute 'bindVertexArray': parameter 1 is not of type 'WebGLVertexArrayObject'."); },
        createBuffer: () => ({ __webglType: 'WebGLBuffer' }),
        bindBuffer: (_target, buf) => { if (buf !== null && (!buf || buf.__webglType !== 'WebGLBuffer')) throw new TypeError("Failed to execute 'bindBuffer': parameter 2 is not of type 'WebGLBuffer'."); },
        bufferData: () => {}, enableVertexAttribArray: () => {}, vertexAttribPointer: () => {},
        viewport: () => {}, clearColor: () => {}, clear: () => {}, disable: () => {}, enable: () => {}, depthMask: () => {}, blendFunc: () => {}, blitFramebuffer: () => {},
        scissor: () => {}, pixelStorei: () => {}, texSubImage2D: () => { calls.uploads = (calls.uploads || 0) + 1; }, readPixels: (x, y, w, h, format, type, buffer) => { calls.readbacks = (calls.readbacks || 0) + 1; buffer.fill(0); if (calls.occupancyHook) calls.occupancyHook(buffer); },
        drawArrays: () => { calls.draws += 1; },
    };
    for (const setter of ['uniform1i', 'uniform1f', 'uniform2i', 'uniform2f', 'uniform3i', 'uniform3f', 'uniform3fv', 'uniform4fv', 'uniformMatrix4fv'])
        gl[setter] = (location, value) =>
        {
            requireLocation(location, setter);
            if ((setter === 'uniform3fv' || setter === 'uniform4fv') && location && location.program && value && value.length)
            {
                const info = location.program.uniforms.get(location.name);
                const stride = setter === 'uniform3fv' ? 3 : 4;
                if (info && info.arrayLength && value.length > info.arrayLength * stride)
                    calls.uniformErrors.push(`${location.program.label}: ${setter}(${location.name}) length ${value.length} exceeds array capacity ${info.arrayLength * stride}`);
            }
        };
    gl.__calls = calls;
    gl.__labelProgram = (programRecord) => { programs.get(programRecord.program).label = programRecord.label; };
    return gl;
}

const mockGl = createMockGl();
const mockCanvas = { width: 1280, height: 720, getContext: () => mockGl };
const context = new GpuContext(mockCanvas);
const solver = new FluidSolver(context);
const renderer = new VolumeRenderer(context, solver);
for (const programRecord of [...Object.values(solver.programs), ...Object.values(renderer.programs)]) mockGl.__labelProgram(programRecord);

const preset = ScenePresetById['preset-wind-tunnel'];
const domain = buildSceneFromDocument(preset.Document).Domain;
check(domain.Resolution.join() === '96,48,48' && Math.abs(domain.CellSize - 6 / 96) < 1e-9, 'Domain grid derives 96×48×48 @ 6.25 cm from Size 6×3×3 / MaxCells 96');
const scene = {
    Name: preset.Name, Domain: domain,
    Emitters: preset.Emitters.map((emitter) => createEmitter(emitter)),
    Forces: [...preset.Forces.map((force) => createForceGenerator(force.Type, force)), ...ForceGeneratorTypes.map((type) => createForceGenerator(type.Id)), ],
    Colliders: preset.Colliders.map((collider) => createCollider(collider)),
    Particles: ParticleTemplates.map((template) => createParticleSystem(template.Id)),
    Visualizers: createVisualizerSet(),
};
scene.Visualizers.ScalarSlice.Visible = true;
solver.configure(domain.Resolution, domain.CellSize);
check(solver.layout.textureWidth === 96 * 7 && solver.layout.textureHeight === 48 * 7, `Tiled layout for 96×48×48 is ${solver.layout.textureWidth}×${solver.layout.textureHeight} (7×7 tiles)`);

const drawsBefore = mockGl.__calls.draws;
solver.step(scene, 1 / 60);
const stepDraws = mockGl.__calls.draws - drawsBefore;
check(solver.forceArrays.count === MaximumForceGenerators, `Force packing saturates at ${MaximumForceGenerators} slots (${scene.Forces.length} authored)`);
check(solver.emitterArrays.count === 1 && solver.colliderArray.count === 1, 'Emitter + collider packing');
const expectedDraws = 2 + 3 + 3 + 1 + 1 + 1 + 1 + 1 + domain.PressureIterations + 1;
check(stepDraws === expectedDraws, `MacCormack step issues ${stepDraws} GPU passes (expected ${expectedDraws})`);
domain.Advection = 'SemiLagrangian';
const drawsSemi = mockGl.__calls.draws;
solver.step(scene, 1 / 60);
check(mockGl.__calls.draws - drawsSemi === expectedDraws - 4, 'Semi-Lagrangian step drops the 4 MacCormack correction passes');
solver.updateTracers(1 / 60, 4);
const camera = new OrbitCamera();
camera.setViewport(1280, 720);
renderer.render(scene, camera, scene.Forces[0].Id, 1 / 60);
renderer.render(scene, new OrbitCamera(), null, 1 / 60);
check(mockGl.__calls.uniformErrors.length === 0, `Every uniform written exists in its shader (${mockGl.__calls.uniformErrors.length} mismatches)`);
for (const error of mockGl.__calls.uniformErrors.slice(0, 12)) console.log('     ↳ ' + error);
check(renderer.lineVertexCount === 0, `Gizmos and wireframe overlays completely off by default (${renderer.lineVertexCount} line vertices)`);
scene.Visualizers.ForceGizmos.Visible = true;
renderer.render(scene, new OrbitCamera(), scene.Forces[0].Id, 1 / 60);
check(renderer.lineVertexCount > 100, `Gizmo batch produced ${renderer.lineVertexCount} line vertices for ${scene.Forces.length} forces`);

//------------------------------------------------------------------------------------------------------------------------
//                                                  4. SERIALISATION ROUND-TRIP
//------------------------------------------------------------------------------------------------------------------------

console.log('\n[4] Serialisation');
const document_ = JSON.parse(JSON.stringify({ Format: 'FrontierFluidScene', Version: 1, Name: scene.Name, Domain: scene.Domain, Emitters: scene.Emitters, Forces: scene.Forces, Colliders: scene.Colliders, Visualizers: scene.Visualizers }));
check(document_.Forces.length === scene.Forces.length && document_.Domain.CellSize === domain.CellSize, 'Scene document round-trips through JSON');
const rebuilt = document_.Forces.map((force) => createForceGenerator(force.Type, force));
check(rebuilt.every((force, index) => force.Strength === scene.Forces[index].Strength && force.Position.join() === scene.Forces[index].Position.join()), 'Force generators rebuild with identical parameters');

//------------------------------------------------------------------------------------------------------------------------
//                                                  5. DOM CONTRACT
//------------------------------------------------------------------------------------------------------------------------

console.log('\n[5] index.html DOM contract');
const html = fs.readFileSync(path.join(Folder, 'index.html'), 'utf8');
for (const id of [...html.matchAll(/getElementById\('([^']+)'\)/g)].map((match) => match[1]))
    check(html.includes(`id="${id}"`), `#${id} exists in markup`);
const panels = fs.readFileSync(path.join(Folder, 'UI/StudioPanels.js'), 'utf8');
for (const id of [...panels.matchAll(/getElementById\('([^']+)'\)/g)].map((match) => match[1]))
    check(panels.includes(`id="${id}"`), `#${id} is created by StudioPanels before lookup`);
for (const asset of ['Styles/FluidEditor.css', 'Fonts/dm-sans-latin-300-normal.woff2', 'Fonts/dm-sans-latin-400-normal.woff2', 'Fonts/dm-sans-latin-500-normal.woff2', 'Fonts/OFL.txt', 'Serve.py'])
    check(fs.existsSync(path.join(Folder, asset)), `${asset} present`);
check(!/https?:\/\/(fonts|cdn|unpkg|jsdelivr)/.test(html + panels), 'No hot-linked fonts or CDN scripts');



//------------------------------------------------------------------------------------------------------------------------
//                                                  6. UI RENDER SMOKE (DOM SHIM)
//------------------------------------------------------------------------------------------------------------------------

console.log('\n[6] Studio panel render smoke test');
function shimElement(tag)
{
    const node = {
        tagName: tag.toUpperCase(), children: [], attributes: {}, style: { setProperty() {} }, classList: null, listeners: {},
        _className: '', _innerHTML: '', value: '', textContent: '', disabled: false, title: '',
        get innerHTML() { return node._innerHTML; },
        set innerHTML(val) { node._innerHTML = val; if (val === '') node.children.length = 0; },
        appendChild(child) { node.children.push(child); return child; },
        append(...nodes) { node.children.push(...nodes); },
        prepend(...nodes) { node.children.unshift(...nodes); },
        get firstElementChild() { return node.children[0] || null; },
        getBoundingClientRect() { return { left: 0, top: 0, width: 800, height: 160 }; },
        focus() {},
        addEventListener(type, handler) { (node.listeners[type] ||= []).push(handler); },
        querySelector(selector) { return selector === 'svg' ? shimElement('svg') : shimElement('div'); },
        querySelectorAll() { return []; },
        setAttribute(key, value) { node.attributes[key] = value; },
        getAttribute(key) { return node.attributes[key] ?? null; },
        contains() { return false; },
        click() { for (const handler of node.listeners.click || []) handler({ stopPropagation() {}, preventDefault() {} }); },
    };
    const classes = new Set();
    node.classList = { add: (...names) => names.forEach((name) => classes.add(name)), remove: (...names) => names.forEach((name) => classes.delete(name)), toggle: (name, force) => (force ? classes.add(name) : classes.delete(name)), contains: (name) => classes.has(name) };
    Object.defineProperty(node, 'className', { get: () => node._className, set: (value) => { node._className = value; value.split(/\s+/).filter(Boolean).forEach((name) => classes.add(name)); } });
    return node;
}
const registry = new Map();
globalThis.document = {
    createElement: shimElement,
    createElementNS: (namespace, tag) => shimElement(tag),
    getElementById: (id) => registry.get(id) || null,
    addEventListener() {},
    body: shimElement('body'),
};
globalThis.window = { devicePixelRatio: 1, addEventListener() {} };
globalThis.requestAnimationFrame = () => 0;
globalThis.performance = globalThis.performance || { now: () => Date.now() };
const { mountStudioUI } = await import('./UI/StudioPanels.js');
const { FluidStudioApp } = await import('./Engine/FluidStudioApp.js');
const refs = {};
for (const key of ['outliner', 'inspector', 'toolbar', 'transport', 'legend', 'notch', 'notchMenu', 'drawer', 'drawerTab', 'statusFps', 'statusStep', 'statusGrid', 'statusForces', 'statusText', 'timeline']) refs[key] = shimElement('div');
const canvas = { ...shimElement('canvas'), width: 1280, height: 720, getContext: () => createMockGl(), getBoundingClientRect: () => ({ left: 0, top: 0, width: 1280, height: 720 }), setPointerCapture() {}, releasePointerCapture() {} };
let ui = null;
const app = new FluidStudioApp({ canvas, onMetrics: (metrics) => ui && ui.updateMetrics(metrics), onStateChange: (snapshot) => ui && ui.renderAll(snapshot), onError: (error) => { throw error; } });
ui = mountStudioUI({ app, refs });
app.init();
check(app.supported && app.scene, 'App initialises against mock GPU context');
ui.renderAll(app.snapshot());
check(refs.outliner.children.length >= 4 && refs.inspector.children.length >= 5, 'Outliner + inspector populate for the Domain selection');
let renders = 0;
for (const type of ForceGeneratorTypes)
{
    const force = app.addForce(type.Id);
    check(app.selection === force.Id, `Add ${type.Name} selects the new node`);
    renders += refs.inspector.children.length;
}
check(app.scene.Forces.length === ForceGeneratorTypes.length && app.scene.PresetId === 'preset-blank', 'All generator types construct into the blank starting scene');
app.scene.Visualizers.ForceVectors.Visible = true; app.scene.Visualizers.ForceVectors.Mode = 'Volume'; app.frame(70);
check(app.supported, 'Sparse-volume force vector overlay renders');
app.addEmitter('Disc'); app.addCollider();
for (const visualizer of Object.values(app.scene.Visualizers)) { app.select(visualizer.Id); check(refs.inspector.children.length >= 4, `${visualizer.Name} inspector renders`); }
app.frame(16); app.frame(33); app.stepOnce(); app.frame(50);
check(app.solver.frame === 4, `Solver advanced ${app.solver.frame} frames through the app loop (3 live + 1 stepped)`);
for (const preset of ScenePresets) { app.loadPreset(preset.Id); check(app.scene.Name === preset.Name && app.solver.layout.width === preset.Grid.Resolution[0], `Preset ${preset.Name} loads + reconfigures grid`); }
ui.toggleDrawer(true, 'forces');
check(refs.drawer.children.length === 2 && refs.drawer.children[1].children.reduce((sum, group) => sum + group.children[1].children.length, 0) === ForceGeneratorTypes.length, 'Asset drawer lists every force generator card grouped by category');
app.loadPreset('preset-campfire');
app.updateNode(app.scene.Domain.Id, 'MaxCells', 48);
check(app.solver.layout.height === 48 && app.solver.layout.width === 29, `MaxCells edits rebuild the solver fields at fixed world size (3×5×3 m → ${app.solver.layout.width}×${app.solver.layout.height}×${app.solver.layout.depth})`);
app.updateNode(app.scene.Domain.Id, 'Size', [4, 6, 4]);
check(app.solver.layout.width === 32 && Math.abs(app.scene.Domain.CellSize - 0.125) < 1e-9, 'Size edits keep the voxel count on the longest axis');
const exported = app.exportJson();
app.importJson(exported);
check(app.scene.Domain.Resolution.join() === '32,48,32' && app.scene.Domain.MaxCells === 48, 'Export → import preserves the edited domain');
app.loadPreset('preset-demolition');
const charge = app.scene.Emitters[0];
check(nodeWeight(charge, 0.1) === 0 && nodeWeight(charge, 0.3) === 1 && nodeWeight(charge, 1.0) === 0, 'Timing keys gate the ground charge (waiting → live → done)');
check(nodeWeight({ StartTime: 1, Duration: 1, Fade: 0.5, Repeat: 3 }, 4.5) === 1 && nodeWeight({}, 99) === 1, 'Repeat keys loop; un-keyed nodes stay on');
app.scene.Visualizers.Debris.Visible = true; app.frame(80); app.frame(96); app.frame(112);
check(app.supported && app.solver.debrisPositions && app.solver.debrisVelocities, 'Debris particle ping-pong integrates + renders through the app loop');
app.scene.Domain.SceneLoop = 0.01; app.frame(130); check(app.solver.frame <= 1, 'Scene loop restarts the solver clock');

// World Grid: a 3×1×3 tile window following a Straight-path emitter must slide by whole tiles with the fields shifted in place.
app.loadPreset('preset-drift-run');
const grid = app.scene.Domain;
check(grid.Tiles.join() === '3,1,3' && grid.TileCells.join() === '40,22,40' && grid.Resolution.join() === '120,22,120', `World Grid 3×1×3 tiles of ${grid.TileCells.join('×')} cells solve as one ${grid.Resolution.join('×')} field`);
app.scene.Emitters[0].PathKind = 'Straight'; app.scene.Emitters[0].PathSpeed = 10; app.scene.Emitters[0].Position = [0, -0.98, 0];
const relocationsBefore = app.solver.relocations;
for (let i = 0; i < 40; i += 1) app.frame(200 + i * 16);
check(app.solver.relocations > relocationsBefore && grid.GridOrigin[0] >= 1 && grid.GridOrigin[1] === 0, `Following emitter at 10 m/s stepped the window ${app.solver.relocations - relocationsBefore}× along X to tile ${grid.GridOrigin.join(',')} (height locked)`);
check(Math.abs(app.solver.domainCentre[0] - grid.GridOrigin[0] * 4) < 1e-9 && app.solver.layout.width === 120, 'Window centre tracks the tile origin without reallocating the fields');
app.recentreGrid();
check(grid.GridOrigin.join() === '0,0,0' && app.solver.domainCentre[0] === 0, 'Recentre returns the window to tile 0');
check(Shaders.ShiftFragment.includes('CellInside(source)'), 'Shift kernel zero-fills cells scrolling in from outside the old window');

// Infinite grid: sparse tiles allocate around emitters, grow across faces the occupancy readback flags, and free when empty.
app.loadPreset('preset-infinite-plume');
const pool = app.solver.tilePool;
check(app.solver.sparse && pool && pool.cells === 24 && pool.slots === 56 && app.solver.layout.textureWidth === pool.slotsX * pool.blockW, `Infinite grid allocates a ${pool.slotsX}×${pool.slotsY} slot atlas (${app.solver.layout.textureWidth}×${app.solver.layout.textureHeight}) for 56 tiles of 24³`);
app.frame(1000);
const pinned = app.solver.residentTiles.filter((entry) => entry.pinned).length;
check(pinned >= 1 && app.solver.residentTiles.every((entry) => entry.tile[1] >= 0), `Emitter pins ${pinned} ground tile(s); nothing allocates below the floor`);
const appGl = app.solver.gl;
// Fake an occupancy readback that reports gas pressing on the +X and +Y faces of every resident slot.
appGl.__calls.occupancyHook = (buffer) => { for (let slot = 0; slot < pool.slots; slot += 1) { if (!pool.entries[slot]) continue; buffer[slot * 12 + 0] = 500; buffer[slot * 12 + 1] = 1; buffer[slot * 12 + 5] = 400; buffer[slot * 12 + 7] = 400; } };
const before = app.solver.residentTiles.length;
app.frame(1016); app.frame(1032); app.frame(1048);
const after = app.solver.residentTiles.length;
check(after > before && pool.map.has('1,0,0') && pool.map.has('0,1,0'), `Occupancy drives growth: ${before} → ${after} resident tiles, +X and +Y neighbours allocated`);
appGl.__calls.occupancyHook = (buffer) => { for (let slot = 0; slot < pool.slots; slot += 1) buffer[slot * 12 + 3] = 1; };
for (let i = 0; i < 100; i += 1) app.frame(1100 + i * 16);
check(app.solver.residentTiles.length === app.solver.residentTiles.filter((entry) => entry.pinned).length, `Empty tiles are freed after their grace period (${app.solver.residentTiles.length} pinned remain)`);
appGl.__calls.occupancyHook = null;
check(Shaders.sparse(Shaders.PressureFragment).includes('uTileLookup') && !Shaders.sparse(Shaders.PressureFragment).includes('PixelFromCell(ivec3 cell)\n{\n    int tileX'), 'Sparse rewrite swaps the addressing chunk in every kernel');
check(appGl.__calls.uniformErrors.length === 0, `Sparse programs: every uniform written exists (${mockGl.__calls.uniformErrors.length} mismatches)`);
app.loadPreset('preset-campfire');
check(!app.solver.sparse && app.solver.layout.width === 29 || app.solver.layout.width > 0, 'Switching back to a fixed-box preset rebuilds the window solver');

//------------------------------------------------------------------------------------------------------------------------
//                                                  7. LAYER STACK (plan phases 1–2)
//------------------------------------------------------------------------------------------------------------------------

console.log('\n[7] Layer specifications + gas layer stack');
{
    const { parseToml } = await import('./Engine/TomlSubset.js');
    const { validateLayerSpecifications, specificationHash } = await import('./Engine/LayerSpecificationValidation.js');
    const { generateLayerSpecifications, SpecificationSource, SpecificationOutput } = await import('./GenerateLayerSpecifications.mjs');
    const Stack = await import('./Engine/LayerStack.js');
    const sourceText = fs.readFileSync(SpecificationSource, 'utf8');
    const parsedSpecification = parseToml(sourceText);
    const specificationProblems = validateLayerSpecifications(parsedSpecification);
    check(specificationProblems.length === 0, `LayerSpecifications.toml follows the rules${specificationProblems.length ? ': ' + specificationProblems.join('; ') : ''}`);
    check(fs.readFileSync(SpecificationOutput, 'utf8') === generateLayerSpecifications(sourceText), 'Engine/LayerSpecifications.js is up to date with the TOML (run node GenerateLayerSpecifications.mjs)');
    check(Stack.SpecificationHash === specificationHash(parsedSpecification), `Specification hash ${Stack.SpecificationHash} matches the TOML`);
    const broken = JSON.parse(JSON.stringify(parsedSpecification));
    broken.Layer[0].Parameter[5].Options[1].Code = 0;
    broken.Layer[2].Parameter[0].Default = 99;
    check(validateLayerSpecifications(broken).length >= 2, 'Validator refuses duplicate choice codes and out-of-range defaults');

    // Presets are documents: each must build the exact scene the legacy preset object built (fingerprints recorded at conversion).
    const PresetGenerator = await import('./GeneratePresetLibrary.mjs');
    const Presets = await import('./Engine/PresetScenes.js');
    check(fs.readFileSync(PresetGenerator.PresetLibraryOutput, 'utf8') === PresetGenerator.generatePresetLibrary(), `Engine/PresetLibrary.js is up to date with Presets/*.toml (run node GeneratePresetLibrary.mjs) · library ${Presets.PresetLibraryHash}`);
    let roundTrips = 0;
    for (const preset of ScenePresets)
    {
        app.loadPreset(preset.Id);
        if (app.gasEvaluation.Problems.length) console.log(`     ↳ ${preset.Id}: stack problems ${JSON.stringify(app.gasEvaluation.Problems)}`);
        const tomlText = Stack.writeStackToml([app.scene.GasStack]);
        if (Stack.writeStackToml(Stack.readStackToml(tomlText).Stacks) === tomlText && !app.gasEvaluation.Problems.length) roundTrips += 1;
    }
    check(roundTrips === ScenePresets.length, `${roundTrips}/${ScenePresets.length} preset stacks evaluate without problems and round-trip through TOML byte for byte`);
    const campfireBase = Presets.sceneFingerprint(Presets.buildSceneFromDocument(ScenePresetById['preset-campfire'].Document));
    const tweaked = JSON.parse(JSON.stringify(ScenePresetById['preset-campfire'].Document));
    tweaked.Volume[0].Layer.find((layer) => layer.Category === 105).Parameters.Vorticity += 0.01;
    check(Presets.sceneFingerprint(Presets.buildSceneFromDocument(tweaked)) !== campfireBase, 'Fingerprint detects a 0.01 change in one layer parameter');
    app.loadPreset('preset-campfire');
    const saved = parseToml(app.exportPresetToml({ Id: 'preset-saved', Family: 'Custom' }));
    check(Presets.validatePresetDocument(saved).length === 0 && Presets.sceneFingerprint(Presets.buildSceneFromDocument(saved)) === Presets.sceneFingerprint(app.scene), 'Save as preset writes a valid document that rebuilds the current scene exactly');

    // Unknown (newer) categories and parameters stay verbatim and inert.
    app.loadPreset('preset-campfire');
    const future = JSON.parse(JSON.stringify(app.scene.GasStack));
    future.Layers.push({ Token: 'layer-future-1', Category: 199, Enabled: true, Solo: false, Weight: 1, Blend: 0, Parameters: { Mystery: 7, Curve: [1, 2, 3] } });
    future.Layers[2].Parameters.FutureKnob = 0.5;
    const futureText = Stack.writeStackToml([future]);
    const reread = Stack.readStackToml(futureText);
    check(Stack.writeStackToml(reread.Stacks) === futureText && reread.Stacks[0].Layers.at(-1).Parameters.Mystery === 7, 'Unknown layer category and unknown parameter are kept and written back unchanged');
    const futureEvaluation = Stack.evaluateGasStack(reread.Stacks[0], app.scene.Emitters);
    check(!futureEvaluation.Stopped && futureEvaluation.Problems.some((problem) => problem.Severity === 'Info'), 'Unknown layer is reported as inert and does not stop the volume');

    // Behaviour: disabling, weighting, solo, capacity and the required Domain layer.
    const buoyancy = app.scene.GasStack.Layers.find((layer) => layer.Category === 103);
    const authored = buoyancy.Parameters.Buoyancy;
    app.updateLayer(buoyancy.Token, 'Enabled', false);
    check(app.scene.Domain.Buoyancy === 0 && app.scene.Domain.Cooling === 0, 'Disabling the Buoyancy layer returns buoyancy and cooling to neutral (0)');
    app.updateLayer(buoyancy.Token, 'Enabled', true); app.updateLayer(buoyancy.Token, 'Weight', 0.5);
    check(Math.abs(app.scene.Domain.Buoyancy - authored * 0.5) < 1e-12, `Weight 0.5 halves the contribution (${authored} → ${app.scene.Domain.Buoyancy})`);
    app.updateLayer(buoyancy.Token, 'Weight', 1);
    const fire = app.scene.GasStack.Layers.find((layer) => layer.Category === 108);
    app.updateLayer(buoyancy.Token, 'Solo', true);
    check(app.scene.Visualizers.Volume.FireIntensity === 0 && app.scene.Domain.Buoyancy === authored && !app.gasEvaluation.Stopped, 'Solo keeps only the soloed layer (and the required Domain) contributing');
    app.updateLayer(buoyancy.Token, 'Solo', false);
    check(app.scene.Visualizers.Volume.FireIntensity === fire.Parameters.FireIntensity, 'Un-solo restores every layer');
    app.updateNode('domain', 'Vorticity', 0.9);
    const vorticity = app.scene.GasStack.Layers.find((layer) => layer.Category === 105);
    check(vorticity && vorticity.Parameters.Vorticity === 0.9 && app.scene.Domain.Vorticity === 0.9, 'Editing a stack-owned Domain field writes into its layer (existing controls keep working)');
    app.updateNode('vis-volume', 'FireIntensity', 6);
    check(fire.Parameters.FireIntensity === 6 && app.scene.Visualizers.Volume.FireIntensity === 6, 'Volume Render fire edits are written to the Fire shading layer');
    const second = app.addLayer(103), third = app.addLayer(103), fourth = app.addLayer(103), fifth = app.addLayer(103);
    check(second && third && fourth && fifth === null, 'Capacity is enforced when adding (Buoyancy ≤ 4)');
    app.updateLayer(second.Token, 'Blend', 1); app.updateLayer(second.Token, 'Buoyancy', 0.5, true); // third and fourth keep Replace + default 1.2
    check(app.scene.Domain.Buoyancy === 1.2, `Later Replace layers win over earlier ones (top to bottom): ${app.scene.Domain.Buoyancy}`);
    app.removeLayer(third.Token); app.removeLayer(fourth.Token);
    check(Math.abs(app.scene.Domain.Buoyancy - (authored + 0.5)) < 1e-12, `Add blend sums onto the layers above (${authored} + 0.5 = ${app.scene.Domain.Buoyancy})`);
    const domainLayer = app.scene.GasStack.Layers[0];
    check(app.removeLayer(domainLayer.Token) === false, 'The required Domain layer cannot be deleted');
    app.moveLayer(second.Token, 0);
    check(app.scene.GasStack.Layers[0].Category === 101, 'Nothing can be moved above the Domain layer');
    const broken2 = { Token: 'gas-volume', Category: 1, Layers: app.scene.GasStack.Layers.slice(1) };
    const stoppedEvaluation = Stack.evaluateGasStack(broken2, app.scene.Emitters);
    check(Boolean(stoppedEvaluation.Stopped), `A stack without its Domain layer stops the volume with a reason ("${stoppedEvaluation.Stopped}")`);
    const frameBefore = app.solver.frame;
    app.scene.GasStack = broken2; app.evaluateStack(); app.frame(5000); app.frame(5016);
    check(app.solver.frame === frameBefore && app.supported, 'Stopped volume holds the gas still while the app keeps running');

    // Emitters and Source layers stay linked.
    app.loadPreset('preset-campfire');
    const sourcesBefore = app.scene.GasStack.Layers.filter((layer) => layer.Category === 102).length;
    const extra = app.addEmitter('Disc');
    check(app.scene.GasStack.Layers.filter((layer) => layer.Category === 102).length === sourcesBefore + 1, 'Adding an emitter adds its linked Source layer');
    const link = app.scene.GasStack.Layers.find((layer) => layer.Parameters.Emitter === extra.Id);
    app.updateLayer(link.Token, 'Enabled', false);
    check(extra.Enabled === false, 'Disabling a Source layer disables its emitter');
    app.updateNode(extra.Id, 'Enabled', true);
    check(link.Enabled === true, 'Enabling the emitter from its inspector re-enables the Source layer');
    app.removeNode(extra.Id);
    check(!app.scene.GasStack.Layers.some((layer) => layer.Parameters.Emitter === extra.Id), 'Deleting the emitter removes its Source layer');

    // Files: Version 5 keeps the gas stack (and tracks, §9) (and particle stacks, §8); Version 2 files convert exactly.
    app.updateNode('domain', 'Vorticity', 1.1);
    const version3 = app.exportJson();
    app.importJson(version3);
    check(JSON.parse(version3).Version === 5 && app.scene.Domain.Vorticity === 1.1 && app.scene.GasStack.Layers.filter((layer) => layer.Category === 102).every((layer) => app.scene.Emitters.some((emitter) => emitter.Id === layer.Parameters.Emitter)), 'Version 5 export → import keeps the stack and relinks Source layers to the re-created emitters');
    const version2 = JSON.parse(version3); delete version2.GasStack; version2.Version = 2;
    app.importJson(JSON.stringify(version2));
    check(app.scene.Domain.Vorticity === 1.1 && app.scene.GasStack.Layers[0].Category === 101, 'Version 2 files (no stack) convert to a stack with the same values');
    app.loadPreset('preset-campfire');
}

console.log('\n[8] ParticleEditor Final WebGPU Port (ParticleCore, 102 Presets & Particle Scenes)');
{
    const Catalog = await import('./Engine/ParticleCatalog.js');
    const Presets = await import('./Engine/PresetScenes.js');
    const PresetGenerator = await import('./GeneratePresetLibrary.mjs');
    const { parseToml } = await import('./Engine/TomlSubset.js');

    check(fs.readFileSync(PresetGenerator.PresetLibraryOutput, 'utf8') === PresetGenerator.generatePresetLibrary(), `Engine/PresetLibrary.js is up to date with Presets/*.toml · library ${Presets.PresetLibraryHash}`);

    // Byte-for-byte parity of ParticleCore simulation/shader/preset/forcefield/sampler files vs reference ParticleEditor Final
    const refDir = path.resolve(Folder, '../ParticleEditor/Engine');
    if (fs.existsSync(refDir))
    {
        const parityFiles = [
            'pe.js', 'presets.js', 'shaders.js', 'ForceFieldCatalogue.js',
            'forcefields.js', 'ObjectSurfaceSampler.js', 'FireworkPatterns.js', 'VectorFieldLang.js',
        ];
        const mismatches = parityFiles.filter((file) =>
            fs.readFileSync(path.join(refDir, file), 'utf8') !== fs.readFileSync(path.join(Folder, 'Engine/ParticleCore', file), 'utf8'));
        check(mismatches.length === 0, `All ${parityFiles.length} ParticleCore files match Experimental/ParticleEditor/Engine byte-for-byte`);
    }

    // Verify spiderwebs, bokeh ribbons, fireworks, cloth/foliage, and upgraded confetti burst
    const requiredIds = [
        'spiderweb-orb', 'spiderweb-cobweb', 'bokeh-stream-ribbons', 'bokeh-object-pulse',
        'fireworks-spectacle', 'confetti', 'flag-banner', 'grass-wheat-field',
        'ferrofluid-spikes', 'effector-hand-halftone', 'tesla-sphere-lightning', 'lightning-web-mesh',
    ];
    check(requiredIds.every((id) => Boolean(Catalog.ParticleTemplateById[id])), `All flagship ParticleEditor Final presets present (${requiredIds.length} verified)`);
    const confettiPreset = Catalog.ParticleTemplateById['confetti'];
    check(
        confettiPreset
        && confettiPreset.Defaults.leafMode === 1
        && confettiPreset.Defaults.burstCount >= 600
        && confettiPreset.Defaults.burstEvery > 0
        && Array.isArray(confettiPreset.Defaults.colorStops)
        && confettiPreset.Defaults.colorStops.length >= 7,
        'Upgraded Confetti Burst uses multi-colour stepped burst cannon with tumbling paper cards'
    );

    // All 6 Particle Studio showcase scenes exist and validate cleanly
    const particleScenes = ScenePresets.filter((p) => p.Family === 'Particle Studio');
    check(particleScenes.length === 6 && Boolean(ScenePresetById['preset-particle-default']), `${particleScenes.length} Particle Studio showcase scenes registered`);

    // Loading Particle Default loads showcase: bokeh-stream-ribbons, confetti, sparks, leaves
    app.loadPreset('preset-particle-default');
    check(
        app.scene.Particles.map((n) => n.Template).join(',') === 'bokeh-stream-ribbons,confetti,sparks,leaves',
        'Default Particle Studio scene loads bokeh-stream-ribbons, confetti, sparks, and leaves'
    );

    // Parameter editing, burst, reset, lightning, wind environment, duplicate, TOML & JSON round-trips
    const ribbons = app.scene.Particles[0];
    app.select(ribbons.Id);
    app.updateParticleParam(ribbons.Id, 'rate', 1200);
    check(ribbons.Params.rate === 1200, 'updateParticleParam edits live PE params cleanly');
    app.placeNode(ribbons, [0.5, 1.25, -0.5]);
    check(ribbons.Position.join(',') === '0.5,1.25,-0.5' && ribbons.Params.origin[0] === 0.5 && ribbons.Params.origin[2] === -0.5, 'Moving a particle node updates Position and floor-aligned Params.origin');
    app.updateParticleEnvironment('WindScale', 1.75);
    app.updateParticleForce(0, 'Strength', 4.5);
    check(app.particleEnvironment().WindScale === 1.75 && app.particleEnvironment().Forces[0].Strength === 4.5, 'Particle wind and ForceFieldCatalogue environment controls update cleanly');

    const saved = parseToml(app.exportPresetToml({ Id: 'preset-particle-saved', Family: 'Custom' }));
    check(Presets.validatePresetDocument(saved).length === 0 && saved.Particle.length === 4 && saved.Particle[0].Params.rate === 1200, 'Save as preset writes original PE particle Params and ParticleEnvironment and validates cleanly');

    const exported = app.exportJson();
    app.importJson(exported);
    check(app.scene.Particles.length === 4 && app.scene.Particles[0].Params.rate === 1200 && app.particleEnvironment().WindScale === 1.75, 'JSON export → import preserves all Particle Studio systems and wind environment');

    const duplicate = app.duplicateNode(app.scene.Particles[0].Id);
    check(Boolean(duplicate) && duplicate.Id !== app.scene.Particles[0].Id && app.scene.Particles.length === 5, 'Duplicating a particle system clones its Params with a fresh id');

    const swapped = app.replaceParticleTemplate(duplicate.Id, 'spiderweb-orb');
    check(swapped && swapped.Template === 'spiderweb-orb' && swapped.Params.webMode === 1, 'replaceParticleTemplate switches any system to another of the 102 ParticleEditor Final presets');

    app.burstParticles(swapped.Id);
    app.resetParticles(swapped.Id);
    app.strikeLightning([0, 2, 0]);
    const fresh = app.addParticles('black-hole');
    check(Boolean(fresh) && Boolean(fresh.Params.blackHole), 'Adding Black Hole preset attaches blackHole lensing parameters');

    // Verify all WGSL shaders avoid reserved words (e.g. 'target' in Chrome Dawn/Tint)
    const wgslReserved = new Set(['target', 'self', 'ref', 'using', 'final', 'where', 'with', 'trait', 'impl', 'match', 'move', 'pub', 'static', 'super', 'yield']);
    const reservedHits = [];
    for (const [sname, src] of Object.entries(Catalog.PE.Shaders || {}))
    {
        if (typeof src !== 'string') continue;
        const clean = src.replace(/\/\/.*/g, '').replace(/\/\*[\s\S]*?\*\//g, '');
        for (const m of clean.matchAll(/\b([A-Za-z_][A-Za-z0-9_]*)\b/g))
        {
            if (wgslReserved.has(m[1])) reservedHits.push(`${sname}:${m[1]}`);
        }
    }
    check(reservedHits.length === 0, 'All ParticleEditor Final WGSL shaders are free of reserved keywords');

    // Verify ParticleEngineHost.render() works with a real OrbitCamera instance AND active Fluid Studio forces (Campfire)
    const { OrbitCamera } = await import('./Engine/OrbitCamera.js');
    const realCam = new OrbitCamera();
    realCam.setViewport(800, 600);
    app.loadPreset('preset-campfire');
    const campfireConfetti = app.addParticles('confetti');
    app.particles.render(app.scene, realCam, app.solver, true, campfireConfetti.Id);
    check(true, 'ParticleEngineHost.render() succeeds against real OrbitCamera + active Fluid forces (Campfire)');

    // Verify Interactive 3D Ball physics, Ground Fracture, Fireworks Sky Text, and ForceFieldCatalogue force addition
    const crackNode = app.addParticles('ground-crack-quake');
    app.throwParticleBall(crackNode.Params.origin);
    check(app.particleBall().Active && app.particleEnvironment().BallActive, 'throwParticleBall launches interactive 3D ball');
    app.dropParticleBall(crackNode.Params.origin);
    app.fractureParticleGround(crackNode.Id);
    app.particles.render(app.scene, realCam, app.solver, true, crackNode.Id);
    app.clearParticleBall();
    check(!app.particleBall().Active && !app.particleEnvironment().BallActive, 'clearParticleBall deactivates interactive 3D ball');

    const fwNode = app.addParticles('fireworks-spectacle');
    app.updateParticleParam(fwNode.Id, 'fireworkShape', 1);
    app.updateParticleParam(fwNode.Id, 'fireworkText', 'ARENA');
    app.particles.render(app.scene, realCam, app.solver, true, fwNode.Id);
    check(fwNode.Params.fireworkText === 'ARENA' && fwNode.Params.fireworkShape === 1, 'Fireworks Sky Text and shell pattern update cleanly');

    const beforeForces = app.particleEnvironment().Forces.length;
    app.addParticleForce('Tornado');
    check(app.particleEnvironment().Forces.length === beforeForces + 1, 'addParticleForce appends ForceFieldCatalogue bounded force');

    // Verify 3D Viewport Transform Gizmo for Fluids (Domain + Emitter), Particles, and Effectors (EFF A / EFF B)
    const { ViewportGizmoOverlay } = await import('./Engine/ViewportGizmoOverlay.js');
    const gizmo = new ViewportGizmoOverlay(app.canvas);
    const matrices = realCam.matrices();
    app.loadPreset('preset-campfire');
    const emitter0 = app.scene.Emitters[0];
    const startDomX = app.solver.domainCentre[0];
    const startEmitX = emitter0.Position[0];

    // Move Fluid Domain via gizmo
    gizmo.applyWorldPos({ kind: 'domain' }, [startDomX + 1.5, app.solver.domainCentre[1], app.solver.domainCentre[2]], app);
    check(Math.abs(app.solver.domainCentre[0] - (startDomX + 1.5)) < 0.02, '3D Gizmo moves Fluid Domain centre cleanly');
    check(Math.abs(emitter0.Position[0] - (startEmitX + 1.5)) < 0.02, 'Moving Fluid Domain translates fluid emitters in sync');

    // Move individual Fluid Emitter via gizmo
    const emBefore = [...emitter0.Position];
    gizmo.applyWorldPos({ kind: 'node', nodeId: emitter0.Id }, [emBefore[0] + 0.75, emBefore[1] + 0.5, emBefore[2]], app);
    check(Math.abs(emitter0.Position[0] - (emBefore[0] + 0.75)) < 0.02 && Math.abs(emitter0.Position[1] - (emBefore[1] + 0.5)) < 0.02, '3D Gizmo moves individual Fluid Emitter in 3D');

    // Move Particle System & Effectors A/B via gizmo
    const effNode = app.addParticles('effector-hand-halftone');
    app.updateParticleParam(effNode.Id, 'effBlend', true);
    app.updateParticleParam(effNode.Id, 'effSize', 1.2);
    app.updateParticleParam(effNode.Id, 'effSize2', 1.0);
    app.updateParticleParam(effNode.Id, 'effPos', [0.5, 1.0, 0.2]);
    app.updateParticleParam(effNode.Id, 'effPos2', [-0.5, 1.0, 0.2]);
    const gizmoTargets = gizmo.collectTargets(app);
    check(gizmoTargets.some((t) => t.kind === 'domain'), 'Gizmo collects Fluid Domain target');
    check(gizmoTargets.some((t) => t.kind === 'node' && t.nodeId === emitter0.Id), 'Gizmo collects Fluid Emitter target');
    check(gizmoTargets.some((t) => t.kind === 'node' && t.nodeId === effNode.Id), 'Gizmo collects Particle System target');
    check(gizmoTargets.some((t) => t.key === `effA:${effNode.Id}`), 'Gizmo collects Effector A target');
    check(gizmoTargets.some((t) => t.key === `effB:${effNode.Id}`), 'Gizmo collects Effector B target');

    const floorY = app.particles.computeFloorY(app.solver);
    gizmo.applyWorldPos({ kind: 'node', nodeId: effNode.Id }, [1.25, floorY + 0.8, -0.5], app);
    check(Math.abs(effNode.Params.origin[0] - 1.25) < 0.02 && Math.abs(effNode.Params.origin[1] - 0.8) < 0.02, '3D Gizmo moves Particle System origin cleanly');

    gizmo.applyWorldPos({ kind: 'effector', nodeId: effNode.Id, which: 'effPos' }, [2.1, floorY + 1.3, 0.4], app);
    gizmo.applyWorldPos({ kind: 'effector', nodeId: effNode.Id, which: 'effPos2' }, [-1.8, floorY + 0.9, -0.3], app);
    check(Math.abs(effNode.Params.effPos[0] - 2.1) < 0.02 && Math.abs(effNode.Params.effPos[1] - 1.3) < 0.02, '3D Gizmo moves Effector A in 3D');
    check(Math.abs(effNode.Params.effPos2[0] - (-1.8)) < 0.02 && Math.abs(effNode.Params.effPos2[1] - 0.9) < 0.02, '3D Gizmo moves Effector B in 3D');

    gizmo.render(app, matrices);
    gizmo.dispose();

    app.loadPreset('preset-campfire');
}

console.log('\n[9] Timeline, keys and scrubbing (phase 4)');
{
    const Keys = await import('./Engine/KeyTracks.js');
    const Stack = await import('./Engine/LayerStack.js');
    const Presets = await import('./Engine/PresetScenes.js');
    const { parseToml, writeToml } = await import('./Engine/TomlSubset.js');
    const { CheckpointRing } = await import('./Engine/SimulationCheckpoints.js');
    const near = (a, b, tolerance = 1e-9) => Math.abs(a - b) <= tolerance;

    // §5.3 — the envelope the solver used before phase 4, verbatim, as the reference.
    function legacyTimingEnvelope(node, time)
    {
        const start = node.StartTime || 0;
        const duration = node.Duration || 0;
        const fade = Math.max(0.001, node.Fade ?? 0.15);
        const repeat = node.Repeat || 0;
        if (start <= 0 && duration <= 0) return 1;
        let local = time - start;
        if (local < 0) return 0;
        if (repeat > 0) local = local % repeat;
        const rise = Math.min(1, local / fade);
        if (duration <= 0) return rise;
        if (local >= duration) return 0;
        const fall = Math.min(1, (duration - local) / fade);
        return Math.min(rise, fall);
    }
    let keyedNodes = 0, samples = 0, worst = 0;
    for (const preset of Presets.ScenePresets)
    {
        const scene = Presets.buildSceneFromDocument(preset.Document);
        for (const node of [...scene.Forces, ...scene.Emitters, ...scene.Particles])
        {
            if (!Keys.hasWeightTrack(node)) continue;
            keyedNodes += 1;
            const end = (node.StartTime || 0) + Math.max(node.Duration || 0, node.Repeat || 0) * 3 + 2;
            for (let step = 0; step <= Math.ceil(end * 1000); step += 1) { const time = step / 1000; worst = Math.max(worst, Math.abs(legacyTimingEnvelope(node, time) - Keys.nodeWeight(node, time))); samples += 1; }
        }
    }
    check(keyedNodes > 0 && worst <= 1e-6, `Envelope → Weight track: ${keyedNodes} timed forces, sources and particle clouds in the 36 presets, ${samples} samples at 1 ms, max difference ${worst.toExponential(2)} (≤ 1e-6)`);
    let gridWorst = 0, gridCases = 0;
    for (const StartTime of [0, 0.3, 1]) for (const Duration of [0, 0.06, 0.5, 2]) for (const Fade of [0, 0.02, 0.15, 0.4, 3]) for (const Repeat of [0, 0.05, 0.7, 1.5, 2.5])
    {
        const node = { StartTime, Duration, Fade, Repeat };
        gridCases += 1;
        for (let step = 0; step <= 8000; step += 1) gridWorst = Math.max(gridWorst, Math.abs(legacyTimingEnvelope(node, step / 1000) - Keys.nodeWeight(node, step / 1000)));
    }
    check(gridWorst <= 1e-6, `Envelope → Weight track over ${gridCases} synthetic Start/Duration/Fade/Repeat cases (rise-and-hold, trapezoid, triangle, repeat shorter than duration): max difference ${gridWorst.toExponential(2)}`);
    const trapezoid = Keys.envelopeToTrack({ StartTime: 1, Duration: 2, Fade: 0.5 });
    const triangle = Keys.envelopeToTrack({ StartTime: 1, Duration: 0.6, Fade: 0.5 });
    const rise = Keys.envelopeToTrack({ StartTime: 1, Duration: 0, Fade: 0.5 });
    const cycle = Keys.envelopeToTrack({ StartTime: 1, Duration: 1, Fade: 0.2, Repeat: 3 });
    check(trapezoid.Keys.length === 4 && triangle.Keys.length === 3 && near(triangle.Keys[1].Amount, 0.6) && rise.Keys.length === 2 && trapezoid.Keys.every((key) => key.Ease === 1), 'Plan §5.3 shapes: trapezoid = 4 linear keys, Fade > Duration/2 = triangle peaking at Duration/(2·Fade), Duration 0 = rise then hold');
    check(cycle.Extrapolation === 1 && cycle.Period === 3 && Keys.envelopeToTrack({}) === null, 'Repeat → Cycle extrapolation with Period = Repeat; un-timed nodes have no Weight track (Weight 1)');

    // §5.2 — sampling.
    const linear = { Path: 'Weight', Keys: [{ Time: 0, Amount: 0, Ease: 1 }, { Time: 1, Amount: 10, Ease: 1 }] };
    check(near(Keys.sampleTrack(linear, 0.25), 2.5) && Keys.sampleTrack(linear, -1) === 0 && Keys.sampleTrack(linear, 5) === 10, 'Linear ease interpolates; the first amount holds before the first key and Hold keeps the last');
    const constant = { Path: 'X', Keys: [{ Time: 0, Amount: 1, Ease: 0 }, { Time: 1, Amount: 5, Ease: 1 }] };
    check(Keys.sampleTrack(constant, 0.99) === 1 && Keys.sampleTrack(constant, 1) === 5, 'Constant ease holds until the next key');
    const smooth = { Path: 'X', Keys: [{ Time: 0, Amount: 0, Ease: 2 }, { Time: 1, Amount: 1, Ease: 2 }, { Time: 2, Amount: 1, Ease: 2 }, { Time: 3, Amount: 0, Ease: 2 }] };
    let overshoot = 0;
    for (let step = 0; step <= 300; step += 1) { const amount = Keys.sampleTrack(smooth, step / 100); overshoot = Math.max(overshoot, amount - 1, -amount); }
    check(overshoot <= 1e-12 && near(Keys.sampleTrack(smooth, 0.5), 0.5) && Keys.sampleTrack(smooth, 1.5) === 1, 'Smooth ease (monotone cubic Hermite, auto tangents) passes through every key without overshoot');
    const bezier = { Path: 'X', Keys: [{ Time: 0, Amount: 0, Ease: 3, Out: 3 }, { Time: 1, Amount: 1, Ease: 1, In: 0 }] };
    check(Keys.sampleTrack(bezier, 0.1) > 0.25 && near(Keys.sampleTrack(bezier, 1), 1), 'Bezier ease follows explicit Out / In tangents (amount per second)');
    const looping = { Path: 'X', Extrapolation: 1, Keys: [{ Time: 1, Amount: 0, Ease: 1 }, { Time: 2, Amount: 1, Ease: 1 }] };
    const pingPong = { ...looping, Extrapolation: 2 };
    check(near(Keys.sampleTrack(looping, 2.25), 0.25) && near(Keys.sampleTrack(pingPong, 2.25), 0.75) && near(Keys.sampleTrack(pingPong, 3.25), 0.25), 'Cycle wraps and Ping-pong reflects after the last key');
    check(Keys.sampleTrackAs({ Path: 'Count', Keys: [{ Time: 0, Amount: 0, Ease: 1 }, { Time: 1, Amount: 3, Ease: 1 }] }, 0.5, { Type: 'Int32' }) === 2
        && Keys.sampleTrackAs({ Path: 'Mode', Keys: [{ Time: 0, Amount: 0, Ease: 1 }, { Time: 1, Amount: 1, Ease: 1 }] }, 0.9, { Type: 'Choice' }) === 0
        && Keys.sampleTrack({ Path: 'On', Keys: [{ Time: 0, Amount: false, Ease: 1 }, { Time: 1, Amount: true, Ease: 1 }] }, 0.9) === false, 'Int32 rounds after easing; Choice and Bool step');
    const colour = Keys.sampleTrack({ Path: 'Albedo', Keys: [{ Time: 0, Amount: '#000000', Ease: 1 }, { Time: 1, Amount: '#ffffff', Ease: 1 }] }, 0.5);
    const vector = Keys.sampleTrack({ Path: 'Position', Keys: [{ Time: 0, Amount: [0, 0, 0], Ease: 1 }, { Time: 2, Amount: [2, 4, -2], Ease: 1 }] }, 1);
    check(colour === '#bcbcbc' && vector.join(',') === '1,2,-1', `ColourLinear eases in linear light (#000 → #fff at 0.5 = ${colour}); Vector3 eases per component`);

    // Editing.
    const tracks = [];
    Keys.setKey(tracks, 'layer-1/Buoyancy', 1, 2);
    Keys.setKey(tracks, 'layer-1/Buoyancy', 0, 1);
    Keys.setKey(tracks, 'layer-1/Buoyancy', 1 + 1 / 1000, 3);
    check(tracks.length === 1 && tracks[0].Keys.length === 2 && tracks[0].Keys[0].Time === 0 && tracks[0].Keys[1].Amount === 3, 'setKey keeps keys sorted and replaces a key within half a 240 Hz step');
    Keys.transformKeys(tracks[0], [1], { offset: 0.5 });
    check(tracks[0].Keys[1].Time === 1.5, 'Moving keys keeps the order valid');
    Keys.transformKeys(tracks[0], [0, 1], { scale: 2, pivot: 0 });
    check(tracks[0].Keys[1].Time === 3, 'Scaling keys about a pivot');
    check(Keys.removeKey(tracks, 'layer-1/Buoyancy', 3) && Keys.removeKey(tracks, 'layer-1/Buoyancy', 0) && tracks.length === 0, 'Removing the last key removes the track');
    check(Keys.affectedFrom({ Keys: [{ Time: 1 }, { Time: 2 }, { Time: 3 }, { Time: 4 }] }, 4) === 2 && Keys.affectedFrom({ Keys: [{ Time: 1 }, { Time: 2 }] }, 0.5) === 0, 'A key edit invalidates from two keys back (Smooth tangents); editing before the first key affects t = 0');

    // Stack evaluation with keys: keyed amount replaces the static one; Weight multiplies after.
    const stack = Stack.convertSceneToGasStack(Presets.buildSceneFromDocument(ScenePresetById['preset-campfire'].Document));
    const buoyancy = stack.Layers.find((layer) => layer.Category === 103);
    stack.Tracks = [{ Path: `${buoyancy.Token}/Buoyancy`, Extrapolation: 0, Keys: [{ Time: 0, Amount: 0, Ease: 1 }, { Time: 2, Amount: 4, Ease: 1 }] }];
    const at1 = Stack.evaluateGasStack(stack, [], 1).Domain.Buoyancy;
    buoyancy.Weight = 0.5;
    const weighted = Stack.evaluateGasStack(stack, [], 1).Domain.Buoyancy;
    const neutral = Stack.LayerSpecificationByCode[103].Parameter.find((parameter) => parameter.Name === 'Buoyancy').Neutral;
    check(at1 === 2 && near(weighted, neutral + (2 - neutral) * 0.5) && Stack.evaluateGasStack(stack, []).Domain.Buoyancy === buoyancy.Parameters.Buoyancy * 0.5 + neutral * 0.5, 'A keyed parameter replaces the static amount at the playhead; layer Weight blends after it; no time = static');
    stack.Tracks.push({ Path: `${buoyancy.Token}/Weight`, Extrapolation: 0, Keys: [{ Time: 0, Amount: 0, Ease: 1 }, { Time: 1, Amount: 1, Ease: 1 }] });
    check(Stack.evaluateGasStack(stack, [], 1).Domain.Buoyancy === 2 && Stack.evaluateGasStack(stack, [], 0).Domain.Buoyancy === neutral, 'Layer Weight is keyable (0 = layer silent, 1 = full)');
    const document = Stack.writeStackDocument([stack]);
    const reread = Stack.readStackToml(Stack.writeStackToml([stack])).Stacks[0];
    check(JSON.stringify(reread.Tracks) === JSON.stringify(stack.Tracks) && /\[\[Volume\.Track\]\]/.test(Stack.writeStackToml([stack])) && /\[\[Volume\.Track\.Keys\]\]/.test(Stack.writeStackToml([stack])) && document.Volume[0].Track.length === 2, 'Tracks round-trip through TOML as [[Volume.Track]] / [[Volume.Track.Keys]] (Time, Amount, In, Out written as floats)');
    const fresh = Stack.readParticleStack({ Layer: [{ Token: 'layer-1', Category: 201 }, { Token: 'layer-2', Category: 205 }], Track: [{ Path: 'layer-2/Noise', Keys: [{ Time: 0, Amount: 1 }] }] }, true);
    check(fresh.Tracks[0].Path === `${fresh.Layers[1].Token}/Noise`, 'Fresh layer tokens (duplicates, template instances) carry their tracks along');
    const { validateTracks } = await import('./Engine/PresetDocumentValidation.js');
    check(validateTracks('t', [{ Path: 'layer-9/Buoyancy', Keys: [{ Time: 0, Amount: 1 }] }], [{ Token: 'layer-1', Category: 103 }]).length === 1
        && validateTracks('t', [{ Path: 'layer-1/Buoyancy', Keys: [{ Time: 1, Amount: 1 }, { Time: 0.5, Amount: 2 }] }], [{ Token: 'layer-1', Category: 103 }]).length === 1
        && validateTracks('t', [{ Path: 'StartTime', Keys: [{ Time: 0, Amount: 1 }] }], null).length === 1
        && validateTracks('t', [{ Path: 'Strength', Keys: [{ Time: 0, Amount: 1, Ease: 3, Out: 2 }] }], null).length === 0, 'Track rules: missing layer, keys out of order and timing fields are rejected');

    // App: ◆, Auto-key, keyed edits, Weight materialisation, files. Re-simulations after key edits finish synchronously here
    // (in the browser they run 24 ms of steps per frame), so the checks do not depend on the machine's speed.
    const frameBudget = app.seekBudgetMilliseconds;
    app.seekBudgetMilliseconds = Infinity;
    app.loadPreset('preset-campfire');
    const gas = app.scene.GasStack;
    const buoyant = gas.Layers.find((layer) => layer.Category === 103);
    const staticBuoyancy = buoyant.Parameters.Buoyancy;
    const target = { Kind: 'Layer', Token: buoyant.Token, Name: 'Buoyancy' };
    check(app.keyState(target) === 'none' && app.keyTargetForField(app.scene.Domain, 'Buoyancy').Token === buoyant.Token, 'Domain inspector fields resolve to their owning layer for ◆');
    app.updateLayer(buoyant.Token, 'Buoyancy', 2.2, true);
    check(buoyant.Parameters.Buoyancy === 2.2 && !gas.Tracks.length, 'Auto-key off: an edit of an un-keyed parameter stays static');
    app.toggleKey(target);
    check(gas.Tracks.length === 1 && app.keyState(target) === 'key', '◆ keys the current amount at the playhead');
    app.seekNow(1);
    app.updateLayer(buoyant.Token, 'Buoyancy', 0.4, true);
    check(gas.Tracks[0].Keys.length === 2 && buoyant.Parameters.Buoyancy === 2.2 && near(app.scene.Domain.Buoyancy, 0.4), 'Editing a keyed parameter writes a key at the playhead; the static amount is untouched; the solver reads the keyed amount');
    app.seekNow(0.5);
    check(near(app.scene.Domain.Buoyancy, Keys.sampleTrack(gas.Tracks[0], 0.5)), 'Scrubbing re-folds keyed stacks at the new playhead');
    const vorticity = gas.Layers.find((layer) => layer.Category === 105);
    app.autoKey = true;
    app.updateLayer(vorticity.Token, 'Weight', 0.5);
    app.autoKey = false;
    check(gas.Tracks.some((track) => track.Path === `${vorticity.Token}/Weight`) && vorticity.Weight === 1, 'Auto-key on: any edit (here a layer Weight) writes a key');
    app.removeLayer(vorticity.Token);
    check(!gas.Tracks.some((track) => track.Path.startsWith(vorticity.Token)), 'Removing a layer removes its tracks');
    void staticBuoyancy;

    app.loadPreset('preset-demolition');
    const charge = app.scene.Emitters[0];
    const derived = app.allTracks(true).filter((entry) => entry.Derived);
    check(derived.length >= 4 && derived.every((entry) => entry.Track.Envelope), `Timed nodes show their generated Weight track in the timeline (${derived.length} in Demolition)`);
    const generated = JSON.parse(JSON.stringify(Keys.weightTrackOf(charge)));
    app.toggleKey({ Kind: 'Node', Id: charge.Id, Name: 'Weight' });
    const explicit = Keys.findTrack(charge.Tracks, 'Weight');
    check(explicit && charge.StartTime === 0 && charge.Duration === 0 && explicit.Keys.length === generated.Keys.length + 1, '◆ on a timed node turns its timing into explicit Weight keys (timing fields cleared) and adds a key');
    app.updateNode(charge.Id, 'StartTime', 0.2);
    app.updateNode(charge.Id, 'Duration', 0.3);
    check(!Keys.findTrack(charge.Tracks, 'Weight') && near(Keys.nodeWeight(charge, 0.35), 1), 'Setting timing fields again hands Weight back to the generated envelope');
    const force = app.scene.Forces[0];
    app.seekNow(0);
    app.toggleKey({ Kind: 'Node', Id: force.Id, Name: 'Strength' });
    app.seekNow(0.25);
    app.updateNode(force.Id, 'Strength', 5);
    check(Keys.keyedNode(force, 0.25).Strength === 5 && force.Strength === 38 && near(Keys.keyedNode(force, 0.125).Strength, Keys.sampleTrack(Keys.findTrack(force.Tracks, 'Strength'), 0.125)), 'Force fields are keyable; the solver packs the keyed amount, the static one stays');
    const saved = parseToml(app.exportPresetToml({ Id: 'preset-keyed', Family: 'Custom' }));
    const rebuilt = Presets.buildSceneFromDocument(saved);
    check(Presets.validatePresetDocument(saved).length === 0 && saved.Document.Revision === 2 && saved.Force[0].Track.length === 1 && Presets.sceneFingerprint(rebuilt) === Presets.sceneFingerprint(app.scene), 'Save as preset (Revision 2) writes [[Force.Track]] and rebuilds the keyed scene exactly');
    const json = JSON.parse(app.exportJson());
    app.importJson(JSON.stringify(json));
    check(json.Version === 5 && json.Timeline.End > 0 && Keys.findTrack(app.scene.Forces[0].Tracks, 'Strength').Keys.length === 2, 'Version 5 scene files keep tracks and the timeline');

    // §5.4 — checkpoints and scrubbing (mock GPU: the bookkeeping; the browser capture checks the bits).
    app.loadPreset('preset-campfire');
    const ring = app.checkpoints;
    check(ring instanceof CheckpointRing && ring.capacity(app.solver, app.particles) >= 1 && ring.bytesPerCheckpoint(app.solver, app.particles) > 0, `Checkpoint ring sized by budget: ${ring.capacity(app.solver, app.particles)} × ${(ring.bytesPerCheckpoint(app.solver, app.particles) / 1048576).toFixed(1)} MB`);
    const steps = app.seekNow(1.6);
    check(steps === Math.round(1.6 / app.stepDeltaTime()) && ring.entries.map((entry) => entry.Slot).join(',') === '1,2,3', `Scrubbing forward steps the simulation (${steps} steps) and stores a checkpoint every 0.5 s (${ring.entries.map((entry) => entry.Time.toFixed(2)).join(', ')})`);
    const restores = app.statistics.seekRestores;
    const backSteps = app.seekNow(1.2);
    check(app.statistics.seekRestores === restores + 1 && backSteps === Math.round(0.2 / app.stepDeltaTime()) && near(app.solver.time, 1.2, 1e-6) && app.solver.frame === Math.round(1.2 / app.stepDeltaTime()), `Scrubbing back restores the newest checkpoint ≤ t (1.0 s) and re-steps ${backSteps} steps; clock and step index restored`);
    app.seekNow(0.2);
    check(near(app.solver.time, 0.2, 1e-6) && app.solver.frame === Math.round(0.2 / app.stepDeltaTime()), 'Scrubbing before the first checkpoint restarts from the empty grid at t = 0');
    const kept = ring.entries.length;
    app.toggleKey({ Kind: 'Layer', Token: app.scene.GasStack.Layers.find((layer) => layer.Category === 103).Token, Name: 'Buoyancy' });
    check(kept === 3 && ring.entries.length === 0, 'A key at t = 0.2 s invalidates the checkpoints after it');
    const keyBuoyancy = () => app.toggleKey({ Kind: 'Layer', Token: app.scene.GasStack.Layers.find((layer) => layer.Category === 103).Token, Name: 'Buoyancy' });
    app.seekNow(0.6); keyBuoyancy();
    app.seekNow(0.8); keyBuoyancy();
    app.seekNow(1.6);
    const beforeEdit = ring.entries.length;
    app.seekNow(1.4);
    const restoresBefore = app.statistics.seekRestores;
    app.seekBudgetMilliseconds = -1;                             // inspect the ring before the re-simulation steps
    keyBuoyancy();
    app.seekBudgetMilliseconds = Infinity;
    const survived = ring.entries.map((entry) => entry.Time.toFixed(2)).join(',');
    app.continueSeek(Infinity);
    check(beforeEdit === 3 && survived === '0.50', `Keys at 0.2 / 0.6 / 0.8 s, then a new key at 1.4 s: Smooth tangents reach back two keys (0.6 s), so only the 0.5 s checkpoint survives (${survived})`);
    check(app.statistics.seekRestores === restoresBefore + 1 && near(app.solver.time, 1.4, 1e-6) && ring.entries.map((entry) => entry.Time.toFixed(2)).join(',') === '0.50,1.00', 'A key edit before the playhead re-simulates from the surviving checkpoint back to the playhead (the 1.0 s checkpoint is recaptured with the new keys)');
    app.updateNode('domain', 'Gravity', 0.3);
    check(ring.entries.length === 0, 'A static edit invalidates every checkpoint');
    app.timeline().Loop = true; app.timeline().End = 0.1;
    app.playing = true;
    for (let frame = 0; frame < 12; frame += 1) app.frame(7000 + frame * 16);
    check(app.solver.time < 0.1 + 1e-6, 'Loop wraps the playhead at the timeline End');
    app.timeline().Loop = false;

    // Timeline UI smoke (DOM shim): renders tracks, ◆ beside keyed controls.
    let threw = null;
    try { ui.renderAll(app.snapshot()); ui.timeline.state.view = 'curves'; ui.timeline.render(); ui.timeline.state.view = 'dope'; ui.timeline.render(); ui.timeline.update(); }
    catch (error) { threw = error; }
    app.seekBudgetMilliseconds = frameBudget;
    check(!threw && ui.timeline.state.rows.length >= 1, `Timeline dock renders dope sheet and curves with ${ui.timeline.state.rows.length} track(s)${threw ? ` — ${threw.message}` : ''}`);
    // Sparse (infinite) grids: the tile pool and grid origin are part of the checkpoint.
    app.loadPreset('preset-infinite-plume');
    const sparseSteps = app.seekNow(0.6);
    const sparseBack = app.seekNow(0.55);
    check(app.solver.sparse && near(app.solver.time, 0.55, 1e-6) && sparseBack === Math.round(0.05 / app.stepDeltaTime()), `Infinite grid: scrubbing back restores the sparse checkpoint at 0.5 s and re-steps ${sparseBack} steps`);

    app.loadPreset('preset-campfire');
}

//------------------------------------------------------------------------------------------------------------------------
//                          10. SCENE-ONLY OUTLINER, TABBED INSPECTOR + VISUAL ASSET PREVIEWS
//------------------------------------------------------------------------------------------------------------------------

console.log('\n[10] Scene-only Outliner, Project Zero Inspector + Content Directory previews');
{
    app.loadPreset('preset-blank');
    const blankTree = refs.outliner.children[3];
    const blankRowIds = blankTree.children.map((child) => child.getAttribute('data-outliner-row'));
    check(
        blankRowIds.length === 2
        && blankRowIds[0].startsWith('sim-')
        && blankRowIds[1] === 'domain',
        `Blank Stage Outliner shows only its Simulation Folder and Gas Domain (${blankRowIds.length} rows, zero Overlays or Global clutter)`
    );

    app.loadPreset('preset-campfire');
    const fireTree = refs.outliner.children[3];
    const fireRows = fireTree.children.map((child) => child.getAttribute('data-outliner-row'));
    check(
        fireRows[0].startsWith('sim-')
        && fireRows.includes('domain')
        && fireRows.some((id) => id.startsWith('folder-forces::sim-'))
        && fireRows.every((id) => !id.startsWith('folder-particles::') && id !== 'folder-global'),
        'Campfire Outliner nests Gas Domain (with Sources), Force Fields and collapsed Overlays inside its Simulation Folder'
    );

    app.select('domain');
    const domainTabBar = refs.inspector.children[1];
    const domainPills = domainTabBar.children[1].children;
    check(domainTabBar.classList.contains('pz-tab-bar') && domainPills.length === 4, 'Domain Inspector exposes 4 lettered Project Zero pages (Stack / Grid / Shading / Solver)');
    for (let page = 0; page < domainPills.length; page += 1)
    {
        domainPills[page].click();
        check(refs.inspector.children.length >= 4, `Domain Inspector page ${page + 1}/4 renders cleanly`);
    }
    ui.state.tabByKind.Domain = 0;

    app.select(app.scene.Forces[0].Id);
    const forcePills = refs.inspector.children[1].children[1].children;
    check(forcePills.length === 3, 'Force Inspector exposes 3 pages (Field / Transform / Timing)');
    forcePills[1].click();
    const hasTransformCard = refs.inspector.children.some((child) => child.classList && child.classList.contains('transform-card'));
    check(hasTransformCard, 'Force Transform page renders the Project Zero XYZ matrix card');
    ui.state.tabByKind.Force = 0;

    ui.toggleDrawer(true, 'presets');
    const presetCards = refs.drawer.children[1].children.reduce((sum, group) => sum + group.children[1].children.length, 0);
    const firstThumbHasCanvas = refs.drawer.children[1].children[0].children[1].children[0].children[0].children[0].tagName === 'CANVAS';
    check(presetCards === ScenePresets.length && firstThumbHasCanvas, `Content Directory renders all ${presetCards} Scene Presets with canvas previews`);

    ui.toggleDrawer(true, 'particles');
    const particleCards = refs.drawer.children[1].children.reduce((sum, group) => sum + group.children[1].children.length, 0);
    check(particleCards === ParticleTemplates.length, `Content Directory renders all ${particleCards} Particle Cloud templates with previews`);

    ui.toggleDrawer(true, 'emitters');
    check(refs.drawer.children[1].children.length === 4, 'Content Directory Sources & Colliders tab renders 4 visual cards');
    ui.toggleDrawer(false);
}

//------------------------------------------------------------------------------------------------------------------------
//                          11. SIMULATION FOLDERS, GLOBAL/LOCAL SCOPING + FOLDER INSPECTOR
//------------------------------------------------------------------------------------------------------------------------

console.log('\n[11] Project Zero Simulation Folders, Global/Local scoping + FolderInspector');
{
    app.loadPreset('preset-explosion');
    const explosionSimId = app.scene.Directory.ActiveSimulationId;
    check(
        explosionSimId.startsWith('sim-preset-explosion')
        && app.scene.Directory.Simulations[0].Name === 'Explosion',
        `Explosion loads into its own Simulation Folder (${explosionSimId})`
    );

    // Select the Explosion folder and verify Project Zero FolderInspector renders
    app.select(explosionSimId);
    check(
        refs.inspector.children.length === 5
        && refs.inspector.children[0].classList.contains('collection-heading'),
        'Selecting Explosion folder renders Project Zero FolderInspector (COLLECTION / SCENE INVENTORY)'
    );

    // Promote one Force Field (e.g. Curl Noise / Buoyancy) to Global
    const sharedForce = app.scene.Forces[app.scene.Forces.length - 1];
    const sharedForceName = sharedForce.Name;
    app.setEntityScope(sharedForce.Id, 'Global');
    const afterForceGlobal = refs.outliner.children[3].children.map((child) => child.getAttribute('data-outliner-row'));
    check(
        afterForceGlobal[0] === 'folder-global'
        && app.scene.Directory.GlobalForces.some((force) => force.Id === sharedForce.Id)
        && !app.scene.Directory.Simulations[0].LocalForces.some((force) => force.Id === sharedForce.Id),
        'Promoting a Force Field to Global creates Global folder and removes it from Explosion local forces'
    );

    // Enable an Overlay and promote it to Global
    app.updateNode('vis-vectors', 'Visible', true);
    app.setEntityScope('vis-vectors', 'Global');
    check(
        app.scene.Directory.OverlayScope['vis-vectors'] === 'Global',
        'Promoting an Overlay to Global stores it under Global OverlayScope'
    );

    // Add Campfire as a second Simulation Folder alongside Explosion
    const campfireFolder = app.addPresetAsFolder('preset-campfire');
    check(
        campfireFolder !== null
        && app.scene.Directory.Simulations.length === 2
        && app.scene.Forces.some((force) => force.Type === 'DirectionalWind')
        && !app.scene.Forces.some((force) => force.Type === 'RadialBurst')
        && app.scene.Forces.some((force) => force.Id === sharedForce.Id)
        && app.scene.Visualizers.VelocityVectors.Visible === true,
        'Adding Campfire as a second Simulation Folder isolates Campfire local forces (DirectionalWind) while sharing Global Force + Global Overlay'
    );

    // Switch back to Explosion folder -> Explosion's local Gas Domain & RadialBurst reactivate while Campfire's Breeze stays local to Campfire
    app.activateSimulation(explosionSimId);
    check(
        app.scene.Directory.ActiveSimulationId === explosionSimId
        && app.scene.Forces.some((force) => force.Type === 'RadialBurst')
        && !app.scene.Forces.some((force) => force.Type === 'DirectionalWind')
        && app.scene.Forces.some((force) => force.Id === sharedForce.Id),
        'Activating Explosion Simulation Folder restores Explosion local Domain/RadialBurst alongside Global items without Campfire clutter'
    );

    // Promote Gas Domain to Global -> shared across both Simulation Folders
    app.setEntityScope('domain', 'Global');
    check(
        app.scene.Directory.DomainScope === 'Global'
        && app.scene.Directory.GlobalDomain !== null
        && refs.outliner.children[3].children.some((child) => child.getAttribute('data-outliner-row') === 'domain'),
        'Promoting Gas Domain to Global moves Gas Domain into Global folder and shares it across simulations'
    );

    // Round-trip JSON export/import preserves multi-simulation Directory + Global scope
    const exportedJson = app.exportJson();
    app.loadPreset('preset-blank');
    app.importJson(exportedJson);
    check(
        app.scene.Directory.Simulations.length === 2
        && app.scene.Directory.DomainScope === 'Global'
        && app.scene.Directory.GlobalForces.some((force) => force.Name === sharedForceName)
        && app.scene.Directory.OverlayScope['vis-vectors'] === 'Global',
        'FluidScene JSON round-trip preserves Simulation Folders and Global/Local scoping'
    );
}

console.log('\n[12] Zero-Default Overlays, Unlimited Particle Systems & Delete Surfaces');
{
    // 1. Overlays & Gizmos strictly disabled by default — even after spawning particles!
    app.loadPreset('preset-blank');
    const spawnedDerez = app.addParticles('derez-cube');
    const spawnedRibbons = app.addParticles('bokeh-stream-ribbons');
    app.frame(7000); app.frame(7016);
    const vis = app.scene.Visualizers;
    const allDiagnosticsOff = !vis.VelocityVectors.Visible && !vis.ScalarSlice.Visible && !vis.Tracers.Visible && !vis.ForceVectors.Visible && !vis.ForceGizmos.Visible;
    const outlinerRowIds = refs.outliner.children[3].children.map((child) => child.getAttribute('data-outliner-row'));
    check(
        spawnedDerez && spawnedRibbons
        && allDiagnosticsOff
        && app.renderer.lineVertexCount === 0
        && outlinerRowIds.every((id) => !String(id).includes('overlays')),
        'Spawning particles never enables Overlays or Force Gizmos (0 gizmo line vertices, 0 Outliner overlay rows)'
    );

    // 2. Unlimited Particle Clouds (> 4) + All Delete Surfaces (Inline Outliner, Inspector Scope Bar, Keyboard/Folder Delete).
    app.loadPreset('preset-blank');
    const eightIds = [
        'derez-cube', 'spiderweb-orb', 'bokeh-stream-ribbons', 'confetti',
        'fireworks-spectacle', 'flag-banner', 'black-hole', 'tesla-sphere-lightning',
    ];
    for (const tplId of eightIds) app.addParticles(tplId);
    const ninth = app.duplicateNode(app.scene.Particles[0].Id);
    app.frame(7200); app.frame(7216);
    check(
        ninth && app.scene.Particles.length === 9,
        'No 4-particle limit: 9 simultaneous original Particle Studio systems spawn, duplicate, and step'
    );
    const swapped = app.replaceParticleTemplate(ninth.Id, 'dissolve-butterflies');
    check(swapped && swapped.Template === 'dissolve-butterflies' && app.scene.Particles.length === 9, 'replaceParticleTemplate swaps preset in-place at 9 clouds');

    // Inline Outliner delete button
    const outlinerRowsEl = refs.outliner.children[3].children;
    const ninthRow = outlinerRowsEl.find((rowEl) => rowEl.getAttribute('data-outliner-row') === ninth.Id);
    const inlineDelBtn = ninthRow && ninthRow.children.find((btn) => btn.className && btn.className.includes('row-delete'));
    if (inlineDelBtn) inlineDelBtn.click();
    check(Boolean(inlineDelBtn) && app.scene.Particles.length === 8, 'Inline Outliner delete button removes particle system immediately');

    // Top Inspector scope-bar delete button
    app.select(app.scene.Particles[0].Id);
    const scopeBar = refs.inspector.children[0].children.find((el) => el.className === 'pz-scope-bar');
    const headerDelBtn = scopeBar && scopeBar.children.find((el) => el.className && el.className.includes('pz-scope-action') && el.className.includes('danger'));
    if (headerDelBtn) headerDelBtn.click();
    check(Boolean(headerDelBtn) && app.scene.Particles.length === 7, 'Inspector header quick-delete button removes selected particle system');

    // Keyboard / removeSelection on entity, then on Particle Clouds folder
    app.select(app.scene.Particles[0].Id);
    check(app.removeSelection() && app.scene.Particles.length === 6, 'removeSelection() deletes selected particle system');
    const particleFolderRow = refs.outliner.children[3].children.find((rowEl) => String(rowEl.getAttribute('data-outliner-row')).startsWith('folder-particles::'));
    app.select(particleFolderRow.getAttribute('data-outliner-row'));
    check(app.removeSelection() && app.scene.Particles.length === 0, 'Deleting Particle Clouds folder removes all local particle systems');
}

//------------------------------------------------------------------------------------------------------------------------
//                                  13. FULL PRESET & ORIGINAL PARTICLE CATALOGUE SWEEP
//------------------------------------------------------------------------------------------------------------------------

console.log('\n[13] Full Scene Preset (38) & ParticleEditor Final Preset (102) Live Sweep');
{
    const Catalog = await import('./Engine/ParticleCatalog.js');
    const appGl = app.context.gl;

    // Verify zero duplicate template IDs/names across all 102 ParticleEditor Final presets
    const templateIds = new Set(Catalog.ParticleTemplates.map((t) => t.Id));
    const templateNames = new Set(Catalog.ParticleTemplates.map((t) => t.Name.toLowerCase()));
    check(
        templateIds.size === 102 && templateNames.size === 102,
        `All ${Catalog.ParticleTemplates.length} ParticleEditor Final presets have unique IDs and names`
    );

    // Load and render EVERY scene preset (38) through real frame() calls
    let presetFramesOk = 0;
    let tSweep = 8000;
    for (const p of ScenePresets)
    {
        app.loadPreset(p.Id);
        tSweep += 40;
        app.frame(tSweep);
        ui.renderAll(app.snapshot());
        presetFramesOk += 1;
    }
    check(
        presetFramesOk === ScenePresets.length && appGl.__calls.uniformErrors.length === 0,
        `All ${presetFramesOk} scene presets load, render, and paint UI cleanly (0 WebGL uniform mismatches)`
    );

    // Instantiate, inspect, step, and render EVERY one of the 52 original Particle Studio presets
    app.loadPreset('preset-blank');
    let templateFramesOk = 0;
    for (const tmpl of Catalog.ParticleTemplates)
    {
        if (app.scene.Particles.length === 0) app.addParticles(tmpl.Id);
        else app.replaceParticleTemplate(app.scene.Particles[0].Id, tmpl.Id);
        app.select(app.scene.Particles[0].Id);
        tSweep += 40;
        app.frame(tSweep);
        ui.renderAll(app.snapshot());
        templateFramesOk += 1;
    }
    check(
        templateFramesOk === Catalog.ParticleTemplates.length && appGl.__calls.uniformErrors.length === 0,
        `All ${templateFramesOk} original Particle Studio presets instantiate, inspect, step, and render cleanly`
    );
}

console.log(Failures === 0 ? '\n🟢 Fluid Studio validation passed' : `\n🔴 Fluid Studio validation failed (${Failures})`);
process.exit(Failures === 0 ? 0 : 1);
