/*============================================================================================================================================
                                                  RPOWEGBPURENDERER.JS
============================================================================================================================================*/
// WebGPU (+ WebGL2 fallback) Renderer for OASIS Sector 99 Skyway Gauntlet
// Renders real ControlVehicleBody.face + wheels for Player & 2 AI Rivals + Dynamic Mechanical Hazards & Skyscrapers

import {
    TrackLengthM,
    TrackHalfWidthM,
    getTrackCenterY,
    getTrackYaw,
} from "./RpoTrackSimulation.js";
import {
    BayAxleMounts,
    decodeFaceArchive,
    buildLocalWheelVerts,
    appendBox,
    appendCylinderSegment,
} from "../RobotBayDemo/RobotBayGeometry.js";

function multiplyMat4(a, b)
{
    const out = new Float32Array(16);
    for (let c = 0; c < 4; c++)
    {
        for (let r = 0; r < 4; r++)
        {
            out[c * 4 + r] =
                a[0 * 4 + r] * b[c * 4 + 0] +
                a[1 * 4 + r] * b[c * 4 + 1] +
                a[2 * 4 + r] * b[c * 4 + 2] +
                a[3 * 4 + r] * b[c * 4 + 3];
        }
    }
    return out;
}

function buildTransformMat4(px, py, pz, yaw, pitch = 0, roll = 0, scale = 1)
{
    const cy = Math.cos(yaw), sy = Math.sin(yaw);
    const cp = Math.cos(pitch), sp = Math.sin(pitch);
    const cr = Math.cos(roll), sr = Math.sin(roll);

    // Rz(yaw) * Ry(pitch) * Rx(roll)
    return new Float32Array([
        (cy * cp) * scale,                    (sy * cp) * scale,                    (-sp) * scale,      0,
        (cy * sp * sr - sy * cr) * scale,     (sy * sp * sr + cy * cr) * scale,     (cp * sr) * scale,  0,
        (cy * sp * cr + sy * sr) * scale,     (sy * sp * cr - cy * sr) * scale,     (cp * cr) * scale,  0,
        px, py, pz, 1,
    ]);
}

function buildLookAtRH(eye, target, up)
{
    let fx = target[0] - eye[0], fy = target[1] - eye[1], fz = target[2] - eye[2];
    const fl = Math.hypot(fx, fy, fz) || 1.0;
    fx /= fl; fy /= fl; fz /= fl;
    let sx = fy * up[2] - fz * up[1], sy = fz * up[0] - fx * up[2], sz = fx * up[1] - fy * up[0];
    const sl = Math.hypot(sx, sy, sz) || 1.0;
    sx /= sl; sy /= sl; sz /= sl;
    const ux = sy * fz - sz * fy, uy = sz * fx - sx * fz, uz = sx * fy - sy * fx;
    return new Float32Array([
        sx, ux, -fx, 0,
        sy, uy, -fy, 0,
        sz, uz, -fz, 0,
        -(sx * eye[0] + sy * eye[1] + sz * eye[2]),
        -(ux * eye[0] + uy * eye[1] + uz * eye[2]),
        (fx * eye[0] + fy * eye[1] + fz * eye[2]),
        1,
    ]);
}

function buildPerspectiveZeroToOne(fovRad, aspect, zNear, zFar)
{
    const f = 1.0 / Math.tan(fovRad * 0.5);
    const nf = 1.0 / (zNear - zFar);
    return new Float32Array([
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, zFar * nf, -1,
        0, 0, (zNear * zFar) * nf, 0,
    ]);
}

function buildPerspectiveMinusOneToOne(fovRad, aspect, zNear, zFar)
{
    const f = 1.0 / Math.tan(fovRad * 0.5);
    const nf = 1.0 / (zNear - zFar);
    return new Float32Array([
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, (zFar + zNear) * nf, -1,
        0, 0, (2 * zFar * zNear) * nf, 0,
    ]);
}

// Builds static ControlVehicleBody with configurable paint RGB (player vs AI rivals)
function buildColoredVehicleBodyVerts(archive, paintRgb)
{
    const { faceCount, positions, faces, families, cornerNormals } = archive;
    const out = [];
    const lift = 0.53 - 0.11285;
    for (let f = 0; f < faceCount; f++)
    {
        const fam = families[f];
        let col = [paintRgb[0], paintRgb[1], paintRgb[2], 0.14];
        if (fam === 9) col = [0.04, 0.06, 0.10, 0.05];
        else if (fam === 12 || fam === 13) col = [0.95, 0.98, 1.00, -1.0];
        else if (fam === 14) col = [0.98, 0.18, 0.24, -1.0];
        else if (fam === 15) col = [0.06, 0.065, 0.08, 0.65];

        for (let c = 0; c < 3; c++)
        {
            const vi = faces[f * 3 + c];
            const nx = cornerNormals ? cornerNormals[f * 9 + c * 3] : 0;
            const ny = cornerNormals ? cornerNormals[f * 9 + c * 3 + 1] : 0;
            const nz = cornerNormals ? cornerNormals[f * 9 + c * 3 + 2] : 1;
            out.push(
                positions[vi * 3],
                positions[vi * 3 + 1],
                positions[vi * 3 + 2] + lift,
                nx, ny, nz,
                col[0], col[1], col[2], col[3]
            );
        }
    }
    return new Float32Array(out);
}

// Builds the 1620m Elevated Urban Megastructure Highway + Skyscrapers + Jump Ramp + Mecha-Titan Frame!
function buildStaticSkywayVerts()
{
    const v = [];
    const asphaltCol  = [0.075, 0.082, 0.10, 0.78];
    const steelDeck   = [0.15, 0.17, 0.22, 0.42];
    const cyanNeon    = [0.16, 0.88, 0.98, -1.0];
    const magentaNeon = [0.96, 0.22, 0.68, -1.0];
    const goldNeon    = [0.98, 0.78, 0.18, -1.0];
    const towerDark   = [0.045, 0.05, 0.07, 0.62];

    const segStep = 10.0;
    for (let x = 0.0; x < TrackLengthM + 60.0; x += segStep)
    {
        const midX = x + segStep * 0.5;
        const cy = getTrackCenterY(midX);
        const yaw = getTrackYaw(midX);
        const fwd = [Math.cos(yaw), Math.sin(yaw), 0];
        const right = [-Math.sin(yaw), Math.cos(yaw), 0];

        // Broken 42m Overpass Chasm [650..692]
        const inChasm = (midX >= 650.0 && midX <= 692.0);
        if (!inChasm)
        {
            // Highway Slab + Steel Under-Girder
            appendBox(v, midX, cy, -0.35, segStep * 0.52, TrackHalfWidthM, 0.35, asphaltCol, fwd, right, [0, 0, 1]);
            appendBox(v, midX, cy, -1.25, segStep * 0.50, TrackHalfWidthM * 0.72, 0.55, steelDeck, fwd, right, [0, 0, 1]);

            // Neon Guardrail Strips (Cyan Left / Magenta Right)
            appendBox(v, midX - right[0] * TrackHalfWidthM, cy - right[1] * TrackHalfWidthM, 0.45, segStep * 0.50, 0.22, 0.45, steelDeck, fwd, right, [0, 0, 1]);
            appendBox(v, midX + right[0] * TrackHalfWidthM, cy + right[1] * TrackHalfWidthM, 0.45, segStep * 0.50, 0.22, 0.45, steelDeck, fwd, right, [0, 0, 1]);
            appendBox(v, midX - right[0] * (TrackHalfWidthM - 0.15), cy - right[1] * (TrackHalfWidthM - 0.15), 0.72, segStep * 0.48, 0.08, 0.08, magentaNeon, fwd, right, [0, 0, 1]);
            appendBox(v, midX + right[0] * (TrackHalfWidthM - 0.15), cy + right[1] * (TrackHalfWidthM - 0.15), 0.72, segStep * 0.48, 0.08, 0.08, cyanNeon, fwd, right, [0, 0, 1]);

            if (Math.floor(x / segStep) % 3 === 0)
            {
                appendBox(v, midX, cy, 0.02, 2.2, 0.22, 0.02, [0.85, 0.88, 0.94, -1.0], fwd, right, [0, 0, 1]);
            }
        }
        else
        {
            // Chasm edge warning pillars
            if (Math.abs(midX - 655.0) < 5.0 || Math.abs(midX - 687.0) < 5.0)
            {
                appendBox(v, midX, cy - 11.2, 2.5, 0.8, 0.8, 4.0, [0.95, 0.35, 0.12, -1.0]);
                appendBox(v, midX, cy + 11.2, 2.5, 0.8, 0.8, 4.0, [0.95, 0.35, 0.12, -1.0]);
            }
        }

        // Hyper-Boost Launch Ramp on Right Lane [618..650]
        if (midX >= 618.0 && midX < 650.0)
        {
            const u = (midX - 618.0) / 32.0;
            const rampZ = u * u * 5.8;
            const rampCy = cy - 4.8;
            appendBox(v, midX, rampCy, rampZ * 0.5, segStep * 0.52, 4.4, Math.max(0.25, rampZ * 0.5), [0.10, 0.24, 0.38, 0.28], fwd, right, [0, 0, 1]);
            appendBox(v, midX, rampCy, rampZ + 0.06, segStep * 0.45, 3.8, 0.06, cyanNeon, fwd, right, [0, 0, 1]);
        }

        // Towering Megacity Skyscrapers every 30m alternating sides
        if (Math.floor(x / segStep) % 3 === 0)
        {
            const side = (Math.floor(x / 30) % 2 === 0) ? 1.0 : -1.0;
            const dist = 24.0 + ((x * 17) % 14);
            const h = 38.0 + ((x * 29) % 44);
            const bx = midX;
            const by = cy + side * dist;
            appendBox(v, bx, by, h * 0.5 - 24.0, 7.5, 7.5, h * 0.5, towerDark);
            appendBox(v, bx - side * 0.0, by - side * 7.6, 8.0 + (x % 18), 5.2, 0.18, 0.45, side > 0 ? cyanNeon : magentaNeon);
        }
    }

    // Overhead Sector Portal Arches + Golden OASIS Key Finish Gate at 1620m!
    for (const ax of [160.0, 560.0, 800.0, 1250.0, TrackLengthM])
    {
        const cy = getTrackCenterY(ax);
        const yaw = getTrackYaw(ax);
        const fwd = [Math.cos(yaw), Math.sin(yaw), 0];
        const right = [-Math.sin(yaw), Math.cos(yaw), 0];
        const isFinish = (ax === TrackLengthM);
        const glow = isFinish ? goldNeon : cyanNeon;
        appendBox(v, ax - right[0] * 11.4, cy - right[1] * 11.4, 5.5, 0.8, 0.8, 5.5, steelDeck, fwd, right, [0, 0, 1]);
        appendBox(v, ax + right[0] * 11.4, cy + right[1] * 11.4, 5.5, 0.8, 0.8, 5.5, steelDeck, fwd, right, [0, 0, 1]);
        appendBox(v, ax, cy, 10.6, 1.0, 12.2, 0.9, glow, fwd, right, [0, 0, 1]);
    }

    // Towering Articulated Steel Mecha-Titan Superstructure straddling Final Straight [1380..1460]
    const titanX = 1435.0;
    const titanY = getTrackCenterY(titanX);
    appendBox(v, titanX, titanY - 14.5, 13.0, 3.2, 2.8, 14.0, [0.18, 0.20, 0.26, 0.36]); // Right titan leg
    appendBox(v, titanX, titanY + 14.5, 13.0, 3.2, 2.8, 14.0, [0.18, 0.20, 0.26, 0.36]); // Left titan leg
    appendBox(v, titanX, titanY, 24.5, 4.8, 11.5, 5.2, [0.22, 0.24, 0.30, 0.32]);        // Massive chest chassis
    appendBox(v, titanX - 4.9, titanY, 24.0, 0.3, 2.2, 2.2, [0.98, 0.42, 0.14, -1.0]);   // Glowing chest reactor core
    appendBox(v, titanX - 1.5, titanY, 32.5, 3.4, 3.8, 3.0, [0.16, 0.18, 0.22, 0.35]);   // Titan armored head
    appendBox(v, titanX - 5.0, titanY + 1.8, 32.8, 0.25, 1.0, 0.45, [1.0, 0.24, 0.16, -1.0]); // Optic visor L
    appendBox(v, titanX - 5.0, titanY - 1.8, 32.8, 0.25, 1.0, 0.45, [1.0, 0.24, 0.16, -1.0]); // Optic visor R

    return new Float32Array(v);
}

const WgslRaceShader = /* wgsl */ `
struct Uniforms {
    viewProj : mat4x4<f32>,
    model    : mat4x4<f32>,
    camPos   : vec4<f32>,
    sunDir   : vec4<f32>,
};
@group(0) @binding(0) var<uniform> u : Uniforms;

struct VsIn {
    @location(0) pos : vec3<f32>,
    @location(1) nrm : vec3<f32>,
    @location(2) col : vec4<f32>,
};
struct VsOut {
    @builtin(position) clip : vec4<f32>,
    @location(0) wPos : vec3<f32>,
    @location(1) wNrm : vec3<f32>,
    @location(2) col  : vec4<f32>,
};

@vertex
fn vsMain(in : VsIn) -> VsOut {
    var out : VsOut;
    let wp = (u.model * vec4<f32>(in.pos, 1.0)).xyz;
    let wn = normalize((u.model * vec4<f32>(in.nrm, 0.0)).xyz);
    out.clip = u.viewProj * vec4<f32>(wp, 1.0);
    out.wPos = wp;
    out.wNrm = wn;
    out.col  = in.col;
    return out;
}

@fragment
fn fsMain(in : VsOut) -> @location(0) vec4<f32> {
    let rf = in.col.a;
    if (rf < -0.5) {
        return vec4<f32>(in.col.rgb * 1.45, 1.0);
    }
    let N = normalize(in.wNrm);
    let V = normalize(u.camPos.xyz - in.wPos);
    let L = normalize(u.sunDir.xyz);
    let ndl = max(dot(N, L), 0.0);
    let H = normalize(L + V);
    let rough = clamp(rf, 0.05, 0.92);
    let spec = pow(max(dot(N, H), 0.0), mix(110.0, 14.0, rough)) * mix(1.0, 0.14, rough);

    var lit = in.col.rgb * (0.24 + 0.85 * ndl) + vec3<f32>(spec * 0.72);
    let distFog = clamp((length(u.camPos.xyz - in.wPos) - 90.0) / 360.0, 0.0, 0.85);
    lit = mix(lit, vec3<f32>(0.03, 0.04, 0.08), distFog);
    lit = pow(lit / (lit + vec3<f32>(0.82)), vec3<f32>(1.0 / 2.15));
    return vec4<f32>(lit, 1.0);
}
`;

export class RpoWebGpuRenderer
{
    constructor(canvas, onBackendReady)
    {
        this.canvas = canvas;
        this.onBackendReady = onBackendReady;
        this.backendMode = "Initializing";
        this.gpuReady = false;
        this.geometryReady = false;
        this.fallbackGl = null;
        this._init();
    }

    async _init()
    {
        const [bodyBytes, rimBytes, tyreBytes] = await Promise.all([
            fetch("./EngineContent/EnvironmentArchives/ControlVehicle/ControlVehicleBody.face").then((r) => r.arrayBuffer()),
            fetch("./EngineContent/EnvironmentArchives/ControlVehicle/ControlVehicleRim.face").then((r) => r.arrayBuffer()),
            fetch("./EngineContent/EnvironmentArchives/ControlVehicle/ControlVehicleTyre.face").then((r) => r.arrayBuffer()),
        ]);

        const bodyArch = decodeFaceArchive(bodyBytes);
        const rimArch  = decodeFaceArchive(rimBytes);
        const tyreArch = decodeFaceArchive(tyreBytes);

        this.staticStreams = {
            skyway:      buildStaticSkywayVerts(),
            playerBody:  buildColoredVehicleBodyVerts(bodyArch, [0.82, 0.34, 0.14]), // Anodized Copper Hypercar
            rivalGold:   buildColoredVehicleBodyVerts(bodyArch, [0.88, 0.66, 0.20]), // Parzival Gold
            rivalBlue:   buildColoredVehicleBodyVerts(bodyArch, [0.16, 0.54, 0.96]), // Art3mis Sapphire
            wheelLeft:   buildLocalWheelVerts(rimArch, tyreArch, false, [0.78, 0.82, 0.88], [0.04, 0.045, 0.055]),
            wheelRight:  buildLocalWheelVerts(rimArch, tyreArch, true,  [0.78, 0.82, 0.88], [0.04, 0.045, 0.055]),
        };
        this.geometryReady = true;

        if (typeof navigator !== "undefined" && navigator.gpu)
        {
            try
            {
                const adapter = await navigator.gpu.requestAdapter({ powerPreference: "high-performance" });
                if (adapter)
                {
                    const device = await adapter.requestDevice();
                    this._setupWebGpu(device);
                    this.backendMode = "WebGPU";
                    this.gpuReady = true;
                    if (this.onBackendReady) this.onBackendReady(this.backendMode);
                    return;
                }
            }
            catch (err)
            {
                console.warn("RPO WebGPU fallback:", err);
            }
        }

        this._setupWebGl2();
        this.backendMode = "WebGL2 Fallback";
        this.gpuReady = true;
        if (this.onBackendReady) this.onBackendReady(this.backendMode);
    }

    _setupWebGpu(device)
    {
        this.device = device;
        this.gpuCtx = this.canvas.getContext("webgpu");
        this.gpuFormat = navigator.gpu.getPreferredCanvasFormat();
        this.gpuCtx.configure({ device, format: this.gpuFormat, alphaMode: "opaque" });

        const mod = device.createShaderModule({ code: WgslRaceShader });
        this.gpuPipeline = device.createRenderPipeline({
            layout: "auto",
            vertex: {
                module: mod, entryPoint: "vsMain",
                buffers: [{
                    arrayStride: 40,
                    attributes: [
                        { shaderLocation: 0, offset: 0,  format: "float32x3" },
                        { shaderLocation: 1, offset: 12, format: "float32x3" },
                        { shaderLocation: 2, offset: 24, format: "float32x4" },
                    ],
                }],
            },
            fragment: { module: mod, entryPoint: "fsMain", targets: [{ format: this.gpuFormat }] },
            primitive: { topology: "triangle-list", cullMode: "none" },
            depthStencil: { format: "depth24plus", depthWriteEnabled: true, depthCompare: "less" },
        });

        const makeBuf = (f32) => {
            const buf = device.createBuffer({
                size: Math.max(64, f32.byteLength),
                usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST,
                mappedAtCreation: true,
            });
            new Float32Array(buf.getMappedRange()).set(f32);
            buf.unmap();
            return { buf, count: f32.length / 10 };
        };

        this.gpuStreams = {
            skyway:     makeBuf(this.staticStreams.skyway),
            playerBody: makeBuf(this.staticStreams.playerBody),
            rivalGold:  makeBuf(this.staticStreams.rivalGold),
            rivalBlue:  makeBuf(this.staticStreams.rivalBlue),
            wheelLeft:  makeBuf(this.staticStreams.wheelLeft),
            wheelRight: makeBuf(this.staticStreams.wheelRight),
        };
        this.maxDynFloats = 160000;
        this.gpuDynBuf = device.createBuffer({
            size: this.maxDynFloats * 4,
            usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST,
        });

        this.uniformStride = 256;
        this.uniformSlotCount = 24;
        this.uniformBuf = device.createBuffer({
            size: this.uniformStride * this.uniformSlotCount,
            usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST,
        });
        this.uniformBindGroups = Array.from({ length: this.uniformSlotCount }, (_, slot) =>
            device.createBindGroup({
                layout: this.gpuPipeline.getBindGroupLayout(0),
                entries: [{ binding: 0, resource: { buffer: this.uniformBuf, offset: slot * this.uniformStride, size: 160 } }],
            })
        );
        this.depthTex = null;
    }

    _setupWebGl2()
    {
        const gl = this.canvas.getContext("webgl2", { antialias: true });
        this.fallbackGl = gl;
        if (!gl) return;

        const vs = `#version 300 es
        layout(location=0) in vec3 aPos;
        layout(location=1) in vec3 aNrm;
        layout(location=2) in vec4 aCol;
        uniform mat4 uViewProj;
        uniform mat4 uModel;
        out vec3 vPos; out vec3 vNrm; out vec4 vCol;
        void main() {
            vec4 wp = uModel * vec4(aPos, 1.0);
            vPos = wp.xyz;
            vNrm = normalize(mat3(uModel) * aNrm);
            vCol = aCol;
            gl_Position = uViewProj * wp;
        }`;

        const fs = `#version 300 es
        precision highp float;
        in vec3 vPos; in vec3 vNrm; in vec4 vCol;
        uniform vec3 uCamPos;
        out vec4 fragCol;
        void main() {
            if (vCol.a < -0.5) { fragCol = vec4(vCol.rgb * 1.4, 1.0); return; }
            vec3 N = normalize(vNrm);
            vec3 V = normalize(uCamPos - vPos);
            vec3 L = normalize(vec3(0.45, 0.35, 0.82));
            float ndl = max(dot(N, L), 0.0);
            float r = clamp(vCol.a, 0.05, 0.92);
            float sp = pow(max(dot(N, normalize(L + V)), 0.0), mix(110.0, 14.0, r)) * mix(1.0, 0.14, r);
            vec3 lit = vCol.rgb * (0.24 + 0.85 * ndl) + vec3(sp * 0.72);
            float distFog = clamp((length(uCamPos - vPos) - 90.0) / 360.0, 0.0, 0.85);
            lit = mix(lit, vec3(0.03, 0.04, 0.08), distFog);
            lit = pow(lit / (lit + vec3(0.82)), vec3(1.0 / 2.15));
            fragCol = vec4(lit, 1.0);
        }`;

        const compile = (t, s) => { const sh = gl.createShader(t); gl.shaderSource(sh, s); gl.compileShader(sh); return sh; };
        const prog = gl.createProgram();
        gl.attachShader(prog, compile(gl.VERTEX_SHADER, vs));
        gl.attachShader(prog, compile(gl.FRAGMENT_SHADER, fs));
        gl.linkProgram(prog);
        this.glProg = prog;

        const makeVao = (f32) => {
            const vao = gl.createVertexArray();
            const vbo = gl.createBuffer();
            gl.bindVertexArray(vao);
            gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
            gl.bufferData(gl.ARRAY_BUFFER, f32, gl.STATIC_DRAW);
            gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 40, 0);
            gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 40, 12);
            gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 4, gl.FLOAT, false, 40, 24);
            return { vao, vbo, count: f32.length / 10 };
        };

        this.glStreams = {
            skyway:     makeVao(this.staticStreams.skyway),
            playerBody: makeVao(this.staticStreams.playerBody),
            rivalGold:  makeVao(this.staticStreams.rivalGold),
            rivalBlue:  makeVao(this.staticStreams.rivalBlue),
            wheelLeft:  makeVao(this.staticStreams.wheelLeft),
            wheelRight: makeVao(this.staticStreams.wheelRight),
            dyn:        makeVao(new Float32Array(160000)),
        };
    }

    _buildDynamicHazardsVerts(sim, eyePos)
    {
        const v = [];
        const px = sim.player.x;
        const steelCol = [0.22, 0.25, 0.30, 0.34];

        // 1. Wrecking-Ball Demolition Cranes
        for (const cr of sim.cranes)
        {
            if (Math.abs(cr.x - px) > 380.0) continue;
            const cy = getTrackCenterY(cr.x);
            const bp = sim.getCraneBallPos(cr);
            appendBox(v, cr.x, cy + 12.2, 9.0, 0.7, 0.7, 9.5, steelCol);
            appendBox(v, cr.x, cy, 18.0, 0.65, 13.0, 0.65, [0.92, 0.56, 0.12, 0.32]);
            appendCylinderSegment(v, [cr.x, cy, cr.pivotZ], bp, 0.14, 0.14, 8, [0.55, 0.60, 0.68, 0.25]);
            // Molten Demolition Ball
            appendBox(v, bp[0], bp[1], bp[2], cr.ballRadius * 0.78, cr.ballRadius * 0.78, cr.ballRadius * 0.78, [0.98, 0.36, 0.10, -1.0]);
        }

        // 2. Hydraulic Split-Deck Drawbridge [650..692, Left Lane]
        if (Math.abs(670.0 - px) < 380.0)
        {
            const cy = getTrackCenterY(671.0);
            const yaw = getTrackYaw(671.0);
            const fwd = [Math.cos(yaw), Math.sin(yaw), 0];
            const right = [-Math.sin(yaw), Math.cos(yaw), 0];
            const cycle = 0.5 + 0.5 * Math.sin(sim.elapsedSec * 1.45);
            const deckZ = cycle > 0.34 ? -0.15 : -8.5 * smoothstepBridge((0.34 - cycle) / 0.34);
            const col = cycle > 0.34 ? [0.18, 0.92, 0.62, -1.0] : [0.98, 0.24, 0.18, -1.0];
            appendBox(v, 671.0, cy + 5.2, deckZ, 21.0, 4.8, 0.35, [0.22, 0.26, 0.32, 0.32], fwd, right, [0, 0, 1]);
            appendBox(v, 671.0, cy + 5.2, deckZ + 0.38, 20.5, 0.25, 0.08, col, fwd, right, [0, 0, 1]);
        }

        // 3. Plasma Laser-Grid Guillotine Gates + Armored Haulers
        for (const lg of sim.laserGates)
        {
            if (Math.abs(lg.x - px) > 380.0) continue;
            const cy = getTrackCenterY(lg.x);
            const lp = sim.getLaserSweeperPos(lg);
            appendBox(v, lg.x, cy, 8.2, 0.45, 11.2, 0.45, steelCol);
            appendCylinderSegment(v, [lp[0], lp[1], 8.0], [lp[0], lp[1], 0.1], 0.38, 0.22, 8, [0.98, 0.14, 0.48, -1.0]);
        }
        for (const hl of sim.haulers)
        {
            if (Math.abs(hl.x - px) > 380.0) continue;
            const hp = sim.getHaulerPos(hl);
            appendBox(v, hp[0], hp[1], hp[2], hl.len * 0.5, hl.width * 0.5, 1.15, [0.16, 0.18, 0.24, 0.35]);
            appendBox(v, hp[0] - hl.len * 0.5 - 0.1, hp[1], hp[2] + 0.3, 0.12, hl.width * 0.4, 0.22, [1.0, 0.24, 0.14, -1.0]);
        }

        // 4. Boss Mecha-Titan Slamming Hydraulic Claws + Warning Strips
        for (const sl of sim.titanSlams)
        {
            if (Math.abs(sl.x - px) > 420.0) continue;
            const st = sim.getTitanClawState(sl);
            // Ground warning target strip
            if (st.warningAlpha > 0.05)
            {
                appendBox(v, st.x, st.y, 0.05, 4.4, 3.6, 0.04, [0.98, 0.26, 0.14, -1.0]);
            }
            // Hydraulic forearm + giant steel slam fist
            appendCylinderSegment(v, [1435.0, getTrackCenterY(1435.0) + (st.y - getTrackCenterY(st.x)) * 1.4, 24.0], [st.x, st.y, st.z + 1.5], 0.95, 0.72, 10, [0.24, 0.28, 0.34, 0.32]);
            appendBox(v, st.x, st.y, st.z, 2.2, 2.4, 1.4, [0.85, 0.42, 0.12, 0.28]);
            appendBox(v, st.x - 2.25, st.y, st.z, 0.12, 1.8, 0.35, [1.0, 0.35, 0.12, -1.0]);
        }

        // 5. Collectible Golden OASIS Coins (spinning!)
        const spin = sim.elapsedSec * 3.2;
        const cFwd = [Math.cos(spin), Math.sin(spin), 0];
        const cSide = [-Math.sin(spin), Math.cos(spin), 0];
        for (const c of sim.coins)
        {
            if (c.taken || Math.abs(c.x - px) > 260.0) continue;
            appendBox(v, c.x, c.y, c.z, 0.22, 0.85, 0.85, [1.0, 0.82, 0.18, -1.0], cFwd, cSide, [0, 0, 1]);
        }

        // 6. Nitro Exhaust & Collision Sparks (camera-facing quads)
        for (const pt of sim.particles)
        {
            const r = pt.size * (0.4 + 0.6 * (1.0 - pt.life / pt.maxLife));
            const dx = eyePos[0] - pt.pos[0], dy = eyePos[1] - pt.pos[1], dz = eyePos[2] - pt.pos[2];
            const dl = Math.hypot(dx, dy, dz) || 1.0;
            const fwd = [dx / dl, dy / dl, dz / dl];
            const right = [-fwd[1], fwd[0], 0];
            const rl = Math.hypot(right[0], right[1]) || 1.0;
            right[0] /= rl; right[1] /= rl;
            const up = [fwd[1] * right[2] - fwd[2] * right[1], fwd[2] * right[0] - fwd[0] * right[2], fwd[0] * right[1] - fwd[1] * right[0]];
            const p0 = [pt.pos[0] - right[0] * r - up[0] * r, pt.pos[1] - right[1] * r - up[1] * r, pt.pos[2] - right[2] * r - up[2] * r];
            const p1 = [pt.pos[0] + right[0] * r - up[0] * r, pt.pos[1] + right[1] * r - up[1] * r, pt.pos[2] + right[2] * r - up[2] * r];
            const p2 = [pt.pos[0] + right[0] * r + up[0] * r, pt.pos[1] + right[1] * r + up[1] * r, pt.pos[2] + right[2] * r + up[2] * r];
            const p3 = [pt.pos[0] - right[0] * r + up[0] * r, pt.pos[1] - right[1] * r + up[1] * r, pt.pos[2] - right[2] * r + up[2] * r];
            const col = [pt.col[0], pt.col[1], pt.col[2], -1.0];
            for (const q of [p0, p1, p2, p0, p2, p3]) v.push(q[0], q[1], q[2], fwd[0], fwd[1], fwd[2], col[0], col[1], col[2], col[3]);
        }

        return new Float32Array(v);
    }

    renderFrame(sim)
    {
        if (!this.gpuReady || !this.geometryReady) return;
        const dpr = Math.min(2.0, window.devicePixelRatio || 1.0);
        const w = Math.max(320, Math.round((this.canvas.clientWidth || 1280) * dpr));
        const h = Math.max(200, Math.round((this.canvas.clientHeight || 720) * dpr));
        if (this.canvas.width !== w || this.canvas.height !== h)
        {
            this.canvas.width = w;
            this.canvas.height = h;
            if (this.depthTex) { this.depthTex.destroy(); this.depthTex = null; }
        }

        const p = sim.player;
        const boostPull = p.boosting ? 2.2 : 0.0;
        let eye, target;
        if (sim.cameraMode === "hood")
        {
            eye = [p.x + Math.cos(p.yaw) * 0.6, p.y + Math.sin(p.yaw) * 0.6, p.z + 1.55];
            target = [p.x + Math.cos(p.yaw) * 28.0, p.y + Math.sin(p.yaw) * 28.0, p.z + 1.2];
        }
        else
        {
            eye = [
                p.x - Math.cos(p.yaw) * (11.5 + boostPull),
                p.y - Math.sin(p.yaw) * (11.5 + boostPull),
                p.z + 4.4 + (p.boosting ? 0.4 : 0.0),
            ];
            target = [p.x + Math.cos(p.yaw) * 14.0, p.y + Math.sin(p.yaw) * 14.0, p.z + 1.4];
        }

        const fovRad = (p.boosting ? 56.0 : 46.0) * Math.PI / 180.0;
        const view = buildLookAtRH(eye, target, [0, 0, 1]);
        const dynVerts = this._buildDynamicHazardsVerts(sim, eye);

        const buildWheelModel = (carX, carY, carZ, carYaw, carPitch, carRoll, axle, spinRad, steerRad) => {
            const cy = Math.cos(carYaw), sy = Math.sin(carYaw);
            const wx = carX + axle.mount[0] * cy - axle.mount[1] * sy;
            const wy = carY + axle.mount[0] * sy + axle.mount[1] * cy;
            const wz = carZ + axle.mount[2];
            return buildTransformMat4(wx, wy, wz, carYaw + steerRad, spinRad, carRoll, 1.0);
        };

        if (this.backendMode === "WebGPU")
        {
            const proj = buildPerspectiveZeroToOne(fovRad, w / h, 0.25, 480.0);
            const vp = multiplyMat4(proj, view);
            if (!this.depthTex)
            {
                this.depthTex = this.device.createTexture({ size: [w, h], format: "depth24plus", usage: GPUTextureUsage.RENDER_ATTACHMENT });
            }

            const count = Math.min(dynVerts.length, this.maxDynFloats);
            this.device.queue.writeBuffer(this.gpuDynBuf, 0, dynVerts.buffer, 0, count * 4);
            const dynVertCount = Math.floor(count / 10);

            const writeSlot = (slot, modelMat) => {
                const buf = new Float32Array(40);
                buf.set(vp, 0);
                buf.set(modelMat, 16);
                buf.set([eye[0], eye[1], eye[2], 1.0], 32);
                buf.set([0.45, 0.35, 0.82, 0.0], 36);
                this.device.queue.writeBuffer(this.uniformBuf, slot * this.uniformStride, buf);
            };

            const ident = buildTransformMat4(0, 0, 0, 0);
            writeSlot(0, ident);
            writeSlot(1, buildTransformMat4(p.x, p.y, p.z, p.yaw, p.pitch, p.roll));
            for (let i = 0; i < 4; i++)
            {
                const steer = i < 2 ? p.steerAngle : 0.0;
                writeSlot(2 + i, buildWheelModel(p.x, p.y, p.z, p.yaw, p.pitch, p.roll, BayAxleMounts[i], p.wheelSpin, steer));
            }
            const r1 = sim.rivals[0], r2 = sim.rivals[1];
            writeSlot(6, buildTransformMat4(r1.x, r1.y, r1.z, r1.yaw));
            writeSlot(7, buildTransformMat4(r2.x, r2.y, r2.z, r2.yaw));
            for (let i = 0; i < 4; i++)
            {
                writeSlot(8 + i, buildWheelModel(r1.x, r1.y, r1.z, r1.yaw, 0, 0, BayAxleMounts[i], r1.wheelSpin, 0));
                writeSlot(12 + i, buildWheelModel(r2.x, r2.y, r2.z, r2.yaw, 0, 0, BayAxleMounts[i], r2.wheelSpin, 0));
            }

            const enc = this.device.createCommandEncoder();
            const pass = enc.beginRenderPass({
                colorAttachments: [{
                    view: this.gpuCtx.getCurrentTexture().createView(),
                    clearValue: { r: 0.025, g: 0.032, b: 0.065, a: 1.0 },
                    loadOp: "clear", storeOp: "store",
                }],
                depthStencilAttachment: {
                    view: this.depthTex.createView(),
                    depthClearValue: 1.0, depthLoadOp: "clear", depthStoreOp: "store",
                },
            });
            pass.setPipeline(this.gpuPipeline);
            const drawBatch = (slot, vBuf, vCount) => {
                if (vCount <= 0) return;
                pass.setBindGroup(0, this.uniformBindGroups[slot]);
                pass.setVertexBuffer(0, vBuf);
                pass.draw(vCount, 1, 0, 0);
            };
            drawBatch(0, this.gpuStreams.skyway.buf, this.gpuStreams.skyway.count);
            drawBatch(0, this.gpuDynBuf, dynVertCount);
            drawBatch(1, this.gpuStreams.playerBody.buf, this.gpuStreams.playerBody.count);
            for (let i = 0; i < 4; i++)
            {
                const wb = BayAxleMounts[i].mirror ? this.gpuStreams.wheelRight : this.gpuStreams.wheelLeft;
                drawBatch(2 + i, wb.buf, wb.count);
                drawBatch(8 + i, wb.buf, wb.count);
                drawBatch(12 + i, wb.buf, wb.count);
            }
            drawBatch(6, this.gpuStreams.rivalGold.buf, this.gpuStreams.rivalGold.count);
            drawBatch(7, this.gpuStreams.rivalBlue.buf, this.gpuStreams.rivalBlue.count);
            pass.end();
            this.device.queue.submit([enc.finish()]);
            return;
        }

        // WebGL2 Fallback
        const gl = this.fallbackGl;
        if (!gl) return;
        const proj = buildPerspectiveMinusOneToOne(fovRad, w / h, 0.25, 480.0);
        const vp = multiplyMat4(proj, view);
        gl.viewport(0, 0, w, h);
        gl.enable(gl.DEPTH_TEST);
        gl.clearColor(0.025, 0.032, 0.065, 1.0);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
        gl.useProgram(this.glProg);
        gl.uniformMatrix4fv(gl.getUniformLocation(this.glProg, "uViewProj"), false, vp);
        gl.uniform3fv(gl.getUniformLocation(this.glProg, "uCamPos"), eye);
        const uModel = gl.getUniformLocation(this.glProg, "uModel");

        const drawGl = (stream, mat) => {
            gl.uniformMatrix4fv(uModel, false, mat);
            gl.bindVertexArray(stream.vao);
            gl.drawArrays(gl.TRIANGLES, 0, stream.count);
        };
        const ident = buildTransformMat4(0, 0, 0, 0);
        drawGl(this.glStreams.skyway, ident);
        gl.bindBuffer(gl.ARRAY_BUFFER, this.glStreams.dyn.vbo);
        gl.bufferSubData(gl.ARRAY_BUFFER, 0, dynVerts.subarray(0, Math.min(dynVerts.length, 160000)));
        gl.uniformMatrix4fv(uModel, false, ident);
        gl.bindVertexArray(this.glStreams.dyn.vao);
        gl.drawArrays(gl.TRIANGLES, 0, Math.floor(Math.min(dynVerts.length, 160000) / 10));

        drawGl(this.glStreams.playerBody, buildTransformMat4(p.x, p.y, p.z, p.yaw, p.pitch, p.roll));
        for (let i = 0; i < 4; i++)
        {
            const wb = BayAxleMounts[i].mirror ? this.glStreams.wheelRight : this.glStreams.wheelLeft;
            drawGl(wb, buildWheelModel(p.x, p.y, p.z, p.yaw, p.pitch, p.roll, BayAxleMounts[i], p.wheelSpin, i < 2 ? p.steerAngle : 0));
        }
        for (const [rv, bodyStream] of [[sim.rivals[0], this.glStreams.rivalGold], [sim.rivals[1], this.glStreams.rivalBlue]])
        {
            drawGl(bodyStream, buildTransformMat4(rv.x, rv.y, rv.z, rv.yaw));
            for (let i = 0; i < 4; i++)
            {
                const wb = BayAxleMounts[i].mirror ? this.glStreams.wheelRight : this.glStreams.wheelLeft;
                drawGl(wb, buildWheelModel(rv.x, rv.y, rv.z, rv.yaw, 0, 0, BayAxleMounts[i], rv.wheelSpin, 0));
            }
        }
    }
}

function smoothstepBridge(t) { const x = Math.max(0, Math.min(1, t)); return x * x * (3 - 2 * x); }
