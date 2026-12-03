/*============================================================================================================================================
                                                 HMIVEHICLEVIEWPORT.JS
============================================================================================================================================*/
// 🧩 WebGL2 viewport for the HMI ControlVehicle: shaded clearcoat studio look, teal/orange x-ray wireframe,
//    blue LiDAR point cloud with a travelling sweep, blue perception highlight zones, contact-shadow blob,
//    orbit / preset cameras (perspective + orthographic), live paint/trim/rim recolour and ray picking.

import {
    mat4Identity, mat4Multiply, mat4Translate, mat4RotateY, mat4RotateZ, mat4Perspective, mat4Orthographic,
    mat4LookAt, mat4Inverse, mat4TransformPoint, vec3Subtract, vec3Normalize, intersectRayTriangle,
} from "./HmiMath.js";
import { BodyFamily, WheelPart } from "./HmiVehicleGeometry.js";

export const ViewMode = Object.freeze({ Shaded: 0, Xray: 1, Lidar: 2, Highlight: 3 });

export const ViewPreset = Object.freeze({
    hero:  { yaw: 0.62, pitch: 0.48, dist: 11.6 },
    iso:   { yaw: 0.80, pitch: 0.95, dist: 11.0 },
    top:   { yaw: Math.PI, pitch: 1.553, dist: 12.4 },
    front: { yaw: 0.00, pitch: 0.10, dist: 9.4 },
    rear:  { yaw: Math.PI, pitch: 0.12, dist: 9.4 },
    side:  { yaw: Math.PI / 2, pitch: 0.08, dist: 9.8 },
    bottom:{ yaw: 0.00, pitch: -1.553, dist: 12.4 },
});

const VertexShader = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in float aFamily;
uniform mat4 uViewProj;
uniform mat4 uModel;
out vec3 vWorld;
out vec3 vNormal;
out float vFamily;
void main()
{
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorld  = world.xyz;
    vNormal = normalize(mat3(uModel) * aNormal);
    vFamily = aFamily;
    gl_Position = uViewProj * world;
}`;

const ShadedFragmentShader = `#version 300 es
precision highp float;
in vec3 vWorld;
in vec3 vNormal;
in float vFamily;
uniform vec3  uCameraPos;
uniform vec3  uPaint;
uniform float uPaintGloss;
uniform vec3  uTrim;
uniform vec3  uRim;
uniform vec3  uHub;
uniform float uGlassTint01;
uniform float uHeadOn;
uniform float uTailOn;
uniform float uLeftOn;
uniform float uRightOn;
uniform float uHazardOn;
uniform float uBlinkPhase;
uniform float uHighlightOn;
uniform float uFamilySpace;
uniform float uGhost;
uniform float uBodyMinZ;
uniform float uBodyMaxZ;
out vec4 fragColor;
void main()
{
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCameraPos - vWorld);
    vec3 albedo = vec3(0.14, 0.16, 0.19);
    float gloss = 0.35;
    float alpha = 1.0;
    vec3 emissiveCol = vec3(0.0);
    if (uFamilySpace < 0.5)
    {
        int f = int(vFamily + 0.5);
        if (f == 6)       { albedo = uPaint; gloss = uPaintGloss; }
        else if (f == 7)  { albedo = vec3(0.06, 0.10, 0.14); gloss = 0.92; alpha = mix(0.62, 0.94, uGlassTint01); }
        else if (f == 9)  { albedo = vec3(0.05, 0.07, 0.10); gloss = 0.95; alpha = mix(0.78, 0.96, uGlassTint01); }
        else if (f == 8)  { albedo = vec3(0.07, 0.08, 0.10); gloss = 0.12; }
        else if (f == 12) { albedo = uTrim; gloss = 0.62; }
        else if (f == 13) { albedo = vec3(0.70, 0.78, 0.88); gloss = 0.9; emissiveCol = vec3(1.0, 0.98, 0.92) * 2.4 * uHeadOn; }
        else if (f == 14) { albedo = vec3(0.32, 0.03, 0.04); gloss = 0.8; emissiveCol = vec3(1.0, 0.08, 0.06) * 1.9 * max(uTailOn, uHazardOn * step(0.5, uBlinkPhase)); }
        float leftSide = step(0.0, vWorld.y);
        float indicator = mix(uRightOn, uLeftOn, leftSide) * step(0.5, uBlinkPhase);
        if (f == 13 || f == 14)
        {
            emissiveCol += vec3(1.0, 0.52, 0.04) * 1.7 * indicator;
        }
    }
    else
    {
        int p = int(vFamily + 0.5);
        if (p == 0)      { albedo = vec3(0.065, 0.070, 0.078); gloss = 0.08; }
        else if (p == 1) { albedo = uRim; gloss = 0.78; }
        else             { albedo = uHub; gloss = 0.5; }
    }
    vec3 keyLight  = normalize(vec3(0.55, 0.65, 0.75));
    vec3 fillLight = normalize(vec3(-0.70, -0.30, 0.45));
    float ndlKey  = max(dot(N, keyLight), 0.0);
    float ndlFill = max(dot(N, fillLight), 0.0);
    vec3 halfVec = normalize(keyLight + V);
    float specular = pow(max(dot(N, halfVec), 0.0), mix(12.0, 150.0, gloss));
    float fresnel = pow(1.0 - max(dot(N, V), 0.0), 4.0);
    float envUp   = smoothstep(-0.25, 0.9, N.z);
    float softbox = smoothstep(0.55, 0.95, N.z) * (0.5 + 0.5 * sin(atan(N.y, N.x) * 3.0));
    vec3 environment = mix(vec3(0.02, 0.022, 0.028), vec3(0.50, 0.53, 0.60), envUp) + softbox * 0.55;
    vec3 colour = albedo * (0.20 + ndlKey * 1.15 + ndlFill * 0.32);
    colour += environment * fresnel * (0.30 + 0.70 * gloss);
    colour += specular * (0.20 + 0.80 * gloss) * vec3(1.0, 0.98, 0.95);
    if (uHighlightOn > 0.5 && uFamilySpace < 0.5)
    {
        float height01 = clamp((vWorld.z - uBodyMinZ) / max(uBodyMaxZ - uBodyMinZ, 0.001), 0.0, 1.0);
        float hoodBand = smoothstep(1.05, 1.75, vWorld.x) * smoothstep(0.38, 0.50, height01) * (1.0 - smoothstep(0.62, 0.74, height01));
        float cornerBand = smoothstep(1.55, 2.05, vWorld.x) * smoothstep(0.55, 0.80, abs(vWorld.y)) * (1.0 - smoothstep(0.30, 0.40, height01));
        float zone = clamp(hoodBand + cornerBand, 0.0, 1.0);
        colour = mix(colour, vec3(0.12, 0.58, 1.0) * (1.1 + 0.9 * zone), zone * 0.72);
        colour += vec3(0.20, 0.60, 1.0) * pow(zone, 3.0) * 0.9;
    }
    colour += emissiveCol;
    if (uGhost > 0.5)
    {
        colour = albedo * 0.06;
        alpha = 0.42;
    }
    fragColor = vec4(colour, alpha);
}`;

const LineVertexShader = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in float aFamily;
uniform mat4 uViewProj;
uniform mat4 uModel;
uniform float uPushAlongNormal;
out float vFamily;
out vec3 vWorld;
void main()
{
    vec4 world = uModel * vec4(aPosition + aNormal * uPushAlongNormal, 1.0);
    vWorld = world.xyz;
    vFamily = aFamily;
    gl_Position = uViewProj * world;
}`;

const LineFragmentShader = `#version 300 es
precision highp float;
in float vFamily;
in vec3 vWorld;
uniform float uFamilySpace;
uniform float uOpacity;
out vec4 fragColor;
void main()
{
    vec3 teal = vec3(0.16, 0.83, 0.78);
    vec3 colour = (uFamilySpace < 0.5)
        ? mix(teal * 0.42, teal, step(5.5, vFamily) * (1.0 - step(6.5, vFamily)))
        : vec3(1.0, 0.46, 0.14);
    fragColor = vec4(colour * uOpacity, uOpacity);
}`;

const PointVertexShader = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aPosition;
layout(location = 1) in float aFamily;
uniform mat4 uViewProj;
uniform mat4 uModel;
uniform float uPointSize;
uniform float uBodyMinZ;
uniform float uBodyMaxZ;
out float vHeight01;
out float vFamily;
out vec3 vWorld;
void main()
{
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorld = world.xyz;
    vHeight01 = clamp((aPosition.z - uBodyMinZ) / max(uBodyMaxZ - uBodyMinZ, 0.001), 0.0, 1.0);
    vFamily = aFamily;
    gl_Position = uViewProj * world;
    gl_PointSize = uPointSize * (0.85 + 0.6 * vHeight01);
}`;

const PointFragmentShader = `#version 300 es
precision highp float;
in float vHeight01;
in float vFamily;
in vec3 vWorld;
uniform float uSweepX;
uniform float uOpacity;
out vec4 fragColor;
void main()
{
    vec2 centered = gl_PointCoord * 2.0 - 1.0;
    float radius = dot(centered, centered);
    if (radius > 1.0) discard;
    float disc = 1.0 - radius;
    vec3 blue = vec3(0.16, 0.62, 1.0);
    float sweep = 1.0 - smoothstep(0.0, 0.55, abs(vWorld.x - uSweepX));
    float intensity = 0.30 + 0.70 * vHeight01 + sweep * 1.6;
    fragColor = vec4(blue * intensity * disc * uOpacity, disc * uOpacity);
}`;

const ShadowVertexShader = `#version 300 es
precision highp float;
layout(location = 0) in vec2 aCorner;
uniform mat4 uViewProj;
uniform vec3 uCentre;
uniform vec2 uHalfExtent;
out vec2 vUv;
void main()
{
    vUv = aCorner;
    vec3 world = vec3(uCentre.x + aCorner.x * uHalfExtent.x, uCentre.y + aCorner.y * uHalfExtent.y, uCentre.z);
    gl_Position = uViewProj * vec4(world, 1.0);
}`;

const ShadowFragmentShader = `#version 300 es
precision highp float;
in vec2 vUv;
out vec4 fragColor;
void main()
{
    float d = length(vUv);
    float a = (1.0 - smoothstep(0.15, 1.0, d)) * 0.85;
    fragColor = vec4(0.0, 0.0, 0.0, a);
}`;

function compileShader(gl, stage, source)
{
    const shader = gl.createShader(stage);
    gl.shaderSource(shader, source);
    gl.compileShader(shader);
    if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS))
    {
        const log = gl.getShaderInfoLog(shader);
        gl.deleteShader(shader);
        throw new Error(`Shader compile failed: ${log}`);
    }
    return shader;
}

function linkProgram(gl, vertexSource, fragmentSource)
{
    const program = gl.createProgram();
    gl.attachShader(program, compileShader(gl, gl.VERTEX_SHADER, vertexSource));
    gl.attachShader(program, compileShader(gl, gl.FRAGMENT_SHADER, fragmentSource));
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS))
    {
        throw new Error(`Program link failed: ${gl.getProgramInfoLog(program)}`);
    }
    const uniforms = {};
    const count = gl.getProgramParameter(program, gl.ACTIVE_UNIFORMS);
    for (let i = 0; i < count; i++)
    {
        const name = gl.getActiveUniform(program, i).name;
        uniforms[name] = gl.getUniformLocation(program, name);
    }
    return { program, uniforms };
}

function hexToRgb01(hex)
{
    const n = parseInt(hex.replace("#", ""), 16);
    return [((n >> 16) & 255) / 255, ((n >> 8) & 255) / 255, (n & 255) / 255];
}

export function parseHexColour(hex) { return hexToRgb01(hex); }

export class VehicleViewport
{
    constructor(canvas, options = {})
    {
        this.canvas   = canvas;
        this.gl       = canvas.getContext("webgl2", { antialias: true, alpha: true, premultipliedAlpha: true });
        if (!this.gl) throw new Error("WebGL2 unavailable");
        this.options  = options;
        this.basePath = options.basePath ?? "../../";

        this.shadedProgram  = linkProgram(this.gl, VertexShader, ShadedFragmentShader);
        this.lineProgram    = linkProgram(this.gl, LineVertexShader, LineFragmentShader);
        this.pointProgram   = linkProgram(this.gl, PointVertexShader, PointFragmentShader);
        this.shadowProgram  = linkProgram(this.gl, ShadowVertexShader, ShadowFragmentShader);

        this.shadowVao = this.createShadowQuad();
        this.geometry  = null;
        this.buffers   = null;

        this.mode          = options.mode ?? ViewMode.Shaded;
        this.orthographic  = false;
        this.fovRadians    = 0.56;
        this.target        = [0.0, 0.0, 0.62];
        this.view          = { ...ViewPreset.hero };
        this.viewGoal      = { ...ViewPreset.hero };
        this.autoOrbit     = false;
        this.orbitYawRate  = 0.22;
        this.drag          = null;
        this.sweepX        = -2.6;
        this.sweepRate     = 3.6;
        this.blinkPhase    = 0;
        this.blinkOn       = false;
        this.elapsed       = 0;
        this.wheelMotion   = { spin: 0, steer: 0 };
        this.onPick        = options.onPick ?? null;
        this.onTick        = null;
        this.running       = false;
        this.lastTimestamp = 0;

        this.paint = {
            body: hexToRgb01(options.bodyColour ?? "#1f4d42"),
            gloss: options.bodyGloss ?? 0.78,
            trim: hexToRgb01("#38404d"),
            rim: hexToRgb01("#858e9e"),
            hub: hexToRgb01("#3dd68c"),
            glassTint01: 0.35,
        };
        this.lights = { head: 0, tail: 0, left: 0, right: 0, hazard: 0 };

        this.resizeObserver = new ResizeObserver(() => this.resize());
        this.resizeObserver.observe(canvas.parentElement ?? canvas);
        this.bindPointerControls();
        this.resize();
    }

    createShadowQuad()
    {
        const gl  = this.gl;
        const vao = gl.createVertexArray();
        gl.bindVertexArray(vao);
        const vbo = gl.createBuffer();
        gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
        gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, 1, 1, -1, -1, 1, 1, -1, 1]), gl.STATIC_DRAW);
        gl.enableVertexAttribArray(0);
        gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
        gl.bindVertexArray(null);
        return vao;
    }

    setGeometry(geometry)
    {
        const gl = this.gl;
        this.geometry = geometry;
        const upload = (floats, layout) =>
        {
            const vao = gl.createVertexArray();
            gl.bindVertexArray(vao);
            const vbo = gl.createBuffer();
            gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
            gl.bufferData(gl.ARRAY_BUFFER, floats, gl.STATIC_DRAW);
            const stride = layout.reduce((s, l) => s + l.size, 0) * 4;
            let offset = 0;
            layout.forEach((l, index) =>
            {
                gl.enableVertexAttribArray(index);
                gl.vertexAttribPointer(index, l.size, gl.FLOAT, false, stride, offset);
                offset += l.size * 4;
            });
            gl.bindVertexArray(null);
            return { vao, vbo, vertexCount: floats.length / layout.reduce((s, l) => s + l.size, 0) };
        };
        const bodyLayout    = [{ size: 3 }, { size: 3 }, { size: 1 }];
        const edgeLayout    = [{ size: 3 }, { size: 3 }, { size: 1 }];
        const pointLayout   = [{ size: 3 }, { size: 1 }];

        const bodyEdges = interleaveEdgeNormals(geometry.body.edgeVertices, geometry.body.edgeFamilies);
        this.buffers = {
            body:      upload(geometry.body.vertices, bodyLayout),
            wheelLeft: upload(geometry.wheelLeft.vertices, bodyLayout),
            wheelRight:upload(geometry.wheelRight.vertices, bodyLayout),
            bodyEdges: upload(bodyEdges, edgeLayout),
            wheelEdges: upload(padEdges(geometry.wheelEdgeVertices), edgeLayout),
            rimEdges:  upload(padEdges(geometry.rimEdgeVertices), edgeLayout),
            lidar:     upload(geometry.lidarPoints, pointLayout),
        };
        const zValues = geometry.body.bounds;
        this.bodyMinZ = zValues.minimum[2];
        this.bodyMaxZ = zValues.maximum[2];
    }

    setViewPreset(name, immediate = false)
    {
        const preset = ViewPreset[name] ?? ViewPreset.hero;
        this.viewGoal = { ...preset };
        if (immediate) this.view = { ...preset };
    }

    setOrbit(yaw, pitch, dist)
    {
        this.viewGoal = { yaw, pitch, dist };
    }

    setProjection(orthographic)
    {
        this.orthographic = !!orthographic;
    }

    setMode(mode)
    {
        this.mode = mode;
    }

    setAutoOrbit(enabled)
    {
        this.autoOrbit = !!enabled;
    }

    setPaint(paint)
    {
        if (paint.body)       this.paint.body = hexToRgb01(paint.body);
        if (paint.gloss !== undefined)  this.paint.gloss = paint.gloss;
        if (paint.trim)       this.paint.trim = hexToRgb01(paint.trim);
        if (paint.rim)        this.paint.rim = hexToRgb01(paint.rim);
        if (paint.hub)        this.paint.hub = hexToRgb01(paint.hub);
        if (paint.glassTint01 !== undefined) this.paint.glassTint01 = paint.glassTint01;
    }

    setLights(lights)
    {
        Object.assign(this.lights, lights);
    }

    setWheelMotion(spin, steer)
    {
        this.wheelMotion.spin = spin;
        this.wheelMotion.steer = steer;
    }

    resize()
    {
        const parent = this.canvas.parentElement ?? this.canvas;
        const width  = Math.max(1, Math.floor(parent.clientWidth));
        const height = Math.max(1, Math.floor(parent.clientHeight));
        const ratio  = Math.min(window.devicePixelRatio || 1, 2);
        const targetW = Math.floor(width * ratio), targetH = Math.floor(height * ratio);
        if (this.canvas.width !== targetW || this.canvas.height !== targetH)
        {
            this.canvas.width = targetW;
            this.canvas.height = targetH;
            this.canvas.style.width = `${width}px`;
            this.canvas.style.height = `${height}px`;
        }
    }

    bindPointerControls()
    {
        const canvas = this.canvas;
        canvas.addEventListener("pointerdown", (e) =>
        {
            canvas.setPointerCapture(e.pointerId);
            this.drag = { x: e.clientX, y: e.clientY, yaw: this.viewGoal.yaw, pitch: this.viewGoal.pitch, moved: 0 };
            this.autoOrbit = false;
        });
        canvas.addEventListener("pointermove", (e) =>
        {
            if (!this.drag) return;
            const dx = e.clientX - this.drag.x, dy = e.clientY - this.drag.y;
            this.drag.moved = Math.max(this.drag.moved, Math.abs(dx) + Math.abs(dy));
            this.viewGoal.yaw   = this.drag.yaw - dx * 0.008;
            this.viewGoal.pitch = Math.min(1.55, Math.max(-1.55, this.drag.pitch + dy * 0.006));
            this.view.yaw = this.viewGoal.yaw; this.view.pitch = this.viewGoal.pitch;
        });
        const endDrag = (e) =>
        {
            if (!this.drag) return;
            if (this.drag.moved < 6 && this.onPick)
            {
                const family = this.pick(e.clientX, e.clientY);
                this.onPick(family, e);
            }
            this.drag = null;
        };
        canvas.addEventListener("pointerup", endDrag);
        canvas.addEventListener("pointercancel", () => { this.drag = null; });
        canvas.addEventListener("wheel", (e) =>
        {
            e.preventDefault();
            this.viewGoal.dist = Math.min(16, Math.max(4.2, this.viewGoal.dist * (1 + Math.sign(e.deltaY) * 0.09)));
        }, { passive: false });
    }

    start(onTick)
    {
        this.onTick = onTick ?? null;
        if (this.running) return;
        this.running = true;
        this.lastTimestamp = performance.now();
        const loop = (nowMs) =>
        {
            if (!this.running) return;
            const dt = Math.min(0.05, Math.max(0.001, (nowMs - this.lastTimestamp) / 1000));
            this.lastTimestamp = nowMs;
            this.elapsed += dt;
            if (this.onTick) this.onTick(dt, this.elapsed);
            this.render(dt);
            this.frameRequest = requestAnimationFrame(loop);
        };
        this.frameRequest = requestAnimationFrame(loop);
    }

    stop()
    {
        this.running = false;
        if (this.frameRequest) cancelAnimationFrame(this.frameRequest);
        this.frameRequest = 0;
    }

    dispose()
    {
        this.stop();
        this.resizeObserver.disconnect();
        const gl = this.gl;
        if (this.buffers)
        {
            for (const b of Object.values(this.buffers)) { gl.deleteVertexArray(b.vao); gl.deleteBuffer(b.vbo); }
        }
        for (const p of [this.shadedProgram, this.lineProgram, this.pointProgram, this.shadowProgram]) gl.deleteProgram(p.program);
        gl.deleteVertexArray(this.shadowVao);
    }

    computeCamera()
    {
        const v = this.view;
        const pitch = Math.min(1.553, Math.max(-1.553, v.pitch));
        const eye = [
            this.target[0] + v.dist * Math.cos(pitch) * Math.cos(v.yaw),
            this.target[1] + v.dist * Math.cos(pitch) * Math.sin(v.yaw),
            this.target[2] + v.dist * Math.sin(pitch),
        ];
        const view = mat4LookAt(eye, this.target, [0, 0, 1]);
        const aspect = Math.max(0.2, this.canvas.width / Math.max(1, this.canvas.height));
        let projection;
        if (this.orthographic)
        {
            const halfHeight = v.dist * Math.tan(this.fovRadians * 0.5);
            projection = mat4Orthographic(-halfHeight * aspect, halfHeight * aspect, -halfHeight, halfHeight, 0.1, 80);
        }
        else
        {
            projection = mat4Perspective(this.fovRadians, aspect, 0.1, 80);
        }
        return { eye, viewProj: mat4Multiply(projection, view), inverseViewProj: mat4Inverse(mat4Multiply(projection, view)) };
    }

    render(dt)
    {
        const gl = this.gl;
        this.resize();
        const smoothing = 1 - Math.exp(-dt * 7.5);
        this.view.yaw   += (this.viewGoal.yaw - this.view.yaw) * smoothing;
        this.view.pitch += (this.viewGoal.pitch - this.view.pitch) * smoothing;
        this.view.dist  += (this.viewGoal.dist - this.view.dist) * smoothing;
        if (this.autoOrbit)
        {
            this.viewGoal.yaw += this.orbitYawRate * dt;
            this.view.yaw = this.viewGoal.yaw;
        }
        this.sweepX += this.sweepRate * dt;
        if (this.sweepX > 2.8) this.sweepX = -2.8;
        this.blinkPhase = (this.blinkPhase + dt * 1.6) % 1.0;

        gl.viewport(0, 0, this.canvas.width, this.canvas.height);
        gl.clearColor(0, 0, 0, 0);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
        gl.enable(gl.DEPTH_TEST);
        gl.depthFunc(gl.LEQUAL);
        gl.enable(gl.CULL_FACE);
        gl.cullFace(gl.BACK);
        gl.enable(gl.BLEND);
        gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
        if (!this.geometry || !this.buffers) return;

        const camera = this.computeCamera();
        const drawShaded = this.mode === ViewMode.Shaded || this.mode === ViewMode.Highlight;
        const drawGhost  = false;

        if (drawShaded) this.renderShadowBlob(camera);

        if (drawShaded || drawGhost)
        {
            this.renderShadedBody(camera, drawGhost ? 1 : 0, this.mode === ViewMode.Highlight ? 1 : 0);
        }
        if (this.mode === ViewMode.Xray)
        {
            this.renderEdges(camera, this.buffers.bodyEdges, 0, mat4Identity(), 0.0, 0.22, false);
            this.renderShadedBody(camera, 1, 0);
            this.renderEdges(camera, this.buffers.bodyEdges, 0, mat4Identity(), 0.008, 0.9, true);
            for (const axle of this.geometry.axleMounts)
            {
                const model = this.wheelModel(axle);
                this.renderEdges(camera, this.buffers.wheelEdges, 1, model, 0.0, 0.95, true);
                this.renderEdges(camera, this.buffers.rimEdges, 1, model, 0.0, 0.95, true);
            }
        }
        if (this.mode === ViewMode.Lidar)
        {
            this.renderPoints(camera);
        }
    }

    wheelModel(axle)
    {
        let model = mat4Multiply(mat4Translate(axle.mount[0], axle.mount[1], axle.mount[2]), mat4RotateZ(this.wheelMotion.steer));
        model = mat4Multiply(model, mat4RotateY(this.wheelMotion.spin));
        return model;
    }

    renderShadowBlob(camera)
    {
        const gl = this.gl;
        const { program, uniforms } = this.shadowProgram;
        gl.useProgram(program);
        gl.depthMask(false);
        gl.disable(gl.CULL_FACE);
        gl.uniformMatrix4fv(uniforms.uViewProj, false, camera.viewProj);
        gl.uniform3f(uniforms.uCentre, 0.0, 0.0, 0.012);
        gl.uniform2f(uniforms.uHalfExtent, 2.95, 1.45);
        gl.bindVertexArray(this.shadowVao);
        gl.drawArrays(gl.TRIANGLES, 0, 6);
        gl.depthMask(true);
        gl.enable(gl.CULL_FACE);
    }

    renderShadedBody(camera, ghost, highlight)
    {
        const gl = this.gl;
        const { program, uniforms } = this.shadedProgram;
        gl.useProgram(program);
        gl.uniformMatrix4fv(uniforms.uViewProj, false, camera.viewProj);
        gl.uniform3fv(uniforms.uCameraPos, camera.eye);
        gl.uniform3fv(uniforms.uPaint, this.paint.body);
        gl.uniform1f(uniforms.uPaintGloss, this.paint.gloss);
        gl.uniform3fv(uniforms.uTrim, this.paint.trim);
        gl.uniform3fv(uniforms.uRim, this.paint.rim);
        gl.uniform3fv(uniforms.uHub, this.paint.hub);
        gl.uniform1f(uniforms.uGlassTint01, this.paint.glassTint01);
        gl.uniform1f(uniforms.uHeadOn, this.lights.head);
        gl.uniform1f(uniforms.uTailOn, this.lights.tail);
        gl.uniform1f(uniforms.uLeftOn, this.lights.left || this.lights.hazard);
        gl.uniform1f(uniforms.uRightOn, this.lights.right || this.lights.hazard);
        gl.uniform1f(uniforms.uHazardOn, this.lights.hazard);
        gl.uniform1f(uniforms.uBlinkPhase, this.blinkPhase);
        gl.uniform1f(uniforms.uHighlightOn, highlight);
        gl.uniform1f(uniforms.uGhost, ghost);
        gl.uniform1f(uniforms.uBodyMinZ, this.bodyMinZ);
        gl.uniform1f(uniforms.uBodyMaxZ, this.bodyMaxZ);

        gl.disable(gl.CULL_FACE);
        gl.uniformMatrix4fv(uniforms.uModel, false, mat4Identity());
        gl.uniform1f(uniforms.uFamilySpace, 0);
        gl.bindVertexArray(this.buffers.body.vao);
        gl.drawArrays(gl.TRIANGLES, 0, this.buffers.body.vertexCount);

        gl.uniform1f(uniforms.uFamilySpace, 1);
        for (const axle of this.geometry.axleMounts)
        {
            const buffer = axle.mirror ? this.buffers.wheelRight : this.buffers.wheelLeft;
            gl.uniformMatrix4fv(uniforms.uModel, false, this.wheelModel(axle));
            gl.bindVertexArray(buffer.vao);
            gl.drawArrays(gl.TRIANGLES, 0, buffer.vertexCount);
        }
        gl.enable(gl.CULL_FACE);
    }

    renderEdges(camera, buffer, familySpace, model, pushAlongNormal, opacity, depthTested)
    {
        const gl = this.gl;
        const { program, uniforms } = this.lineProgram;
        gl.useProgram(program);
        if (depthTested) gl.enable(gl.DEPTH_TEST); else gl.disable(gl.DEPTH_TEST);
        gl.uniformMatrix4fv(uniforms.uViewProj, false, camera.viewProj);
        gl.uniformMatrix4fv(uniforms.uModel, false, model);
        gl.uniform1f(uniforms.uFamilySpace, familySpace);
        gl.uniform1f(uniforms.uOpacity, opacity);
        gl.uniform1f(uniforms.uPushAlongNormal, pushAlongNormal);
        gl.bindVertexArray(buffer.vao);
        gl.drawArrays(gl.LINES, 0, buffer.vertexCount);
        gl.enable(gl.DEPTH_TEST);
    }

    renderPoints(camera)
    {
        const gl = this.gl;
        const { program, uniforms } = this.pointProgram;
        gl.useProgram(program);
        gl.disable(gl.DEPTH_TEST);
        gl.uniformMatrix4fv(uniforms.uViewProj, false, camera.viewProj);
        gl.uniformMatrix4fv(uniforms.uModel, false, mat4Identity());
        gl.uniform1f(uniforms.uPointSize, (this.canvas.width / 900) * 3.2 + 1.2);
        gl.uniform1f(uniforms.uSweepX, this.sweepX);
        gl.uniform1f(uniforms.uOpacity, 0.95);
        gl.uniform1f(uniforms.uBodyMinZ, this.bodyMinZ);
        gl.uniform1f(uniforms.uBodyMaxZ, this.bodyMaxZ);
        gl.bindVertexArray(this.buffers.lidar.vao);
        gl.drawArrays(gl.POINTS, 0, this.buffers.lidar.vertexCount);
        gl.enable(gl.DEPTH_TEST);
    }

    /** CPU ray cast against the body triangles; returns the material family under the pointer or -1. */
    pick(clientX, clientY)
    {
        if (!this.geometry) return -1;
        const rect = this.canvas.getBoundingClientRect();
        const ndcX = ((clientX - rect.left) / rect.width) * 2 - 1;
        const ndcY = 1 - ((clientY - rect.top) / rect.height) * 2;
        const camera = this.computeCamera();
        const near = mat4TransformPoint(camera.inverseViewProj, [ndcX, ndcY, -1]);
        const far  = mat4TransformPoint(camera.inverseViewProj, [ndcX, ndcY, 1]);
        const origin = near;
        const direction = vec3Normalize(vec3Subtract(far, near));
        const body = this.geometry.body;
        const zShift = this.geometry.zShift;
        let best = Infinity, bestFamily = -1;
        const a = [0, 0, 0], b = [0, 0, 0], c = [0, 0, 0];
        for (let f = 0; f < body.faceCount; f++)
        {
            for (let k = 0; k < 3; k++)
            {
                const vi = body.faces[f * 3 + k] * 3;
                const dst = k === 0 ? a : (k === 1 ? b : c);
                dst[0] = body.positions[vi]; dst[1] = body.positions[vi + 1]; dst[2] = body.positions[vi + 2] + zShift;
            }
            const t = intersectRayTriangle(origin, direction, a, b, c);
            if (t > 0 && t < best)
            {
                best = t;
                bestFamily = body.families[f];
            }
        }
        return bestFamily;
    }
}

/** Edge buffers carry xyz + family only; synthesise a zero normal so the shared 3-slot layout binds. */
function interleaveEdgeNormals(edgeVertices, edgeFamilies)
{
    const count = edgeFamilies.length;
    const out = new Float32Array(count * 7);
    for (let i = 0; i < count; i++)
    {
        out[i * 7]     = edgeVertices[i * 3];
        out[i * 7 + 1] = edgeVertices[i * 3 + 1];
        out[i * 7 + 2] = edgeVertices[i * 3 + 2];
        out[i * 7 + 3] = 0; out[i * 7 + 4] = 0; out[i * 7 + 5] = 0;
        out[i * 7 + 6] = edgeFamilies[i];
    }
    return out;
}

function padEdges(edgeVertices)
{
    const count = edgeVertices.length / 3;
    const out = new Float32Array(count * 7);
    for (let i = 0; i < count; i++)
    {
        out[i * 7]     = edgeVertices[i * 3];
        out[i * 7 + 1] = edgeVertices[i * 3 + 1];
        out[i * 7 + 2] = edgeVertices[i * 3 + 2];
    }
    return out;
}

export { BodyFamily, WheelPart };
