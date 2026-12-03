/*============================================================================================================================================
                                               WEBGPUROBOTBAYRENDERER.JS
============================================================================================================================================*/
// True WebGPU WGSL PBR + Progressive Paint + Dynamic Arc/Refuel Lighting Renderer (with automatic WebGL2 fallback if navigator.gpu is absent)

import {
    BayAxleMounts,
    decodeFaceArchive,
    buildVehicleBodyVerts,
    buildWheelVerts,
    buildStaticBayEnvironmentVerts,
    buildDynamicRobotsVerts,
} from "./RobotBayGeometry.js";

function buildLookAtRH(eye, target, up)
{
    let fx = target[0] - eye[0], fy = target[1] - eye[1], fz = target[2] - eye[2];
    const fl = Math.hypot(fx, fy, fz) || 1.0;
    fx /= fl; fy /= fl; fz /= fl;

    let sx = fy * up[2] - fz * up[1];
    let sy = fz * up[0] - fx * up[2];
    let sz = fx * up[1] - fy * up[0];
    const sl = Math.hypot(sx, sy, sz) || 1.0;
    sx /= sl; sy /= sl; sz /= sl;

    const ux = sy * fz - sz * fy;
    const uy = sz * fx - sx * fz;
    const uz = sx * fy - sy * fx;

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

function buildPerspectiveZeroToOne(fovRad, aspect, nearZ, farZ)
{
    const f = 1.0 / Math.tan(fovRad * 0.5);
    return new Float32Array([
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, farZ / (nearZ - farZ), -1,
        0, 0, (nearZ * farZ) / (nearZ - farZ), 0,
    ]);
}

function buildPerspectiveMinusOneToOne(fovRad, aspect, nearZ, farZ)
{
    const f = 1.0 / Math.tan(fovRad * 0.5);
    return new Float32Array([
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, (farZ + nearZ) / (nearZ - farZ), -1,
        0, 0, (2 * farZ * nearZ) / (nearZ - farZ), 0,
    ]);
}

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

const WgslRoboticsShader = /* wgsl */`
struct BayUniforms {
    viewProj     : mat4x4<f32>,
    cameraPos    : vec4<f32>,
    prevPaint    : vec4<f32>,
    targetPaint  : vec4<f32>,
    weldLight    : vec4<f32>, // xyz = pos, w = intensity
    refuelLight  : vec4<f32>, // xyz = pos, w = intensity
    params       : vec4<f32>, // x = paintSweepX, y = elapsedSec, z = 0, w = 0
    modelOffset  : vec4<f32>, // xyz = translation
};

@group(0) @binding(0) var<uniform> u : BayUniforms;

struct VsIn {
    @location(0) pos      : vec3<f32>,
    @location(1) normal   : vec3<f32>,
    @location(2) colRough : vec4<f32>,
};

struct VsOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos      : vec3<f32>,
    @location(1) worldNormal   : vec3<f32>,
    @location(2) colRough      : vec4<f32>,
};

@vertex
fn vsMain(in : VsIn) -> VsOut {
    var out : VsOut;
    let wp = in.pos + u.modelOffset.xyz;
    out.clipPos = u.viewProj * vec4<f32>(wp, 1.0);
    out.worldPos = wp;
    out.worldNormal = normalize(in.normal);
    out.colRough = in.colRough;
    return out;
}

@fragment
fn fsMain(in : VsOut) -> @location(0) vec4<f32> {
    let N = normalize(in.worldNormal);
    let V = normalize(u.cameraPos.xyz - in.worldPos);
    let roughFlag = in.colRough.a;

    // Emissive equipment/LED materials (roughFlag between -1.5 and -0.5)
    if (roughFlag < -0.5 && roughFlag > -1.5) {
        return vec4<f32>(in.colRough.rgb * 1.45, 1.0);
    }

    var albedo = in.colRough.rgb;
    var rough = clamp(roughFlag, 0.08, 0.92);
    var metallic = 0.35;

    // Progressive spray-paint sweep on ControlVehicle body panels (roughFlag < -1.5)
    if (roughFlag < -1.5) {
        let blend = smoothstep(u.params.x + 0.22, u.params.x - 0.22, in.worldPos.x);
        albedo = mix(u.prevPaint.rgb, u.targetPaint.rgb, blend);
        rough = 0.14;
        metallic = 0.72;
        let sprayBand = exp(-pow((in.worldPos.x - u.params.x) * 6.0, 2.0));
        albedo = mix(albedo, u.targetPaint.rgb * 1.35 + vec3<f32>(0.08), sprayBand * 0.45);
    }

    // Dual Studio Key + Cool Fill + Overhead Rim Lights
    let L1 = normalize(vec3<f32>(0.45, 0.55, 0.85));
    let L2 = normalize(vec3<f32>(-0.65, -0.45, 0.60));
    let ndl1 = max(dot(N, L1), 0.0);
    let ndl2 = max(dot(N, L2), 0.0);

    let H1 = normalize(L1 + V);
    let specPow = mix(96.0, 14.0, rough);
    let spec1 = pow(max(dot(N, H1), 0.0), specPow) * mix(0.95, 0.16, rough);
    let fresnel = pow(1.0 - max(dot(N, V), 0.0), 4.0);

    var lit = albedo * (0.20 + 0.85 * ndl1 + 0.36 * ndl2)
            + mix(vec3<f32>(0.9), albedo, metallic) * spec1 * 0.72
            + vec3<f32>(0.16, 0.20, 0.26) * fresnel * (1.0 - rough);

    // Dynamic R3 Arc Welding Point Light
    if (u.weldLight.w > 0.02) {
        let wVec = u.weldLight.xyz - in.worldPos;
        let wDist = max(length(wVec), 0.18);
        let wAtten = u.weldLight.w / (wDist * wDist * 1.4 + 0.25);
        let wNdl = max(dot(N, normalize(wVec)), 0.0);
        lit += vec3<f32>(0.38, 0.82, 1.0) * wAtten * (0.35 + 0.65 * wNdl) * 1.45;
    }

    // Dynamic R4 Refuel Point Light
    if (u.refuelLight.w > 0.02) {
        let rVec = u.refuelLight.xyz - in.worldPos;
        let rDist = max(length(rVec), 0.20);
        let rAtten = u.refuelLight.w / (rDist * rDist * 1.8 + 0.35);
        lit += vec3<f32>(0.15, 0.90, 0.62) * rAtten * 0.75;
    }

    // Subtle floor grid accent when near Z = 0
    if (in.worldPos.z < 0.02) {
        let gx = abs(fract(in.worldPos.x * 1.0 + 0.5) - 0.5);
        let gy = abs(fract(in.worldPos.y * 1.0 + 0.5) - 0.5);
        let gridLine = 1.0 - smoothstep(0.0, 0.028, min(gx, gy));
        lit += vec3<f32>(0.05, 0.07, 0.10) * gridLine;
    }

    let mapped = lit / (lit + vec3<f32>(0.85));
    let gamma = pow(max(mapped, vec3<f32>(0.0)), vec3<f32>(1.0 / 2.15));
    return vec4<f32>(gamma, 1.0);
}
`;

export class WebGpuRobotBayRenderer
{
    constructor(canvas, onBackendReady)
    {
        this.canvas = canvas;
        this.onBackendReady = onBackendReady;
        this.backendMode = "Initializing";
        this.orbitYaw = 0.68;
        this.orbitPitch = 0.44;
        this.orbitDist = 7.4;

        this.staticStreams = null;
        this.geometryReady = false;
        this.gpuReady = false;
        this.fallbackGl = null;

        this._initializeEngine();
    }

    async _initializeEngine()
    {
        // Load static bay + ControlVehicle FCT1 geometry first
        const [bodyBytes, rimBytes, tyreBytes] = await Promise.all([
            fetch("./EngineContent/EnvironmentArchives/ControlVehicle/ControlVehicleBody.face").then((r) => r.arrayBuffer()),
            fetch("./EngineContent/EnvironmentArchives/ControlVehicle/ControlVehicleRim.face").then((r) => r.arrayBuffer()),
            fetch("./EngineContent/EnvironmentArchives/ControlVehicle/ControlVehicleTyre.face").then((r) => r.arrayBuffer()),
        ]);

        const bodyArch = decodeFaceArchive(bodyBytes);
        const rimArch = decodeFaceArchive(rimBytes);
        const tyreArch = decodeFaceArchive(tyreBytes);

        this.staticStreams = {
            bayEnv: buildStaticBayEnvironmentVerts(),
            body: buildVehicleBodyVerts(bodyArch),
            wheels: BayAxleMounts.map((a) => buildWheelVerts(rimArch, tyreArch, a.mount, a.mirror)),
        };
        this.geometryReady = true;

        // Attempt True WebGPU initialization first
        if (typeof navigator !== "undefined" && navigator.gpu)
        {
            try
            {
                const adapter = await navigator.gpu.requestAdapter({ powerPreference: "high-performance" });
                if (adapter)
                {
                    const device = await adapter.requestDevice();
                    await this._setupWebGpu(device);
                    this.backendMode = "WebGPU";
                    this.gpuReady = true;
                    if (this.onBackendReady) this.onBackendReady(this.backendMode);
                    return;
                }
            }
            catch (err)
            {
                console.warn("WebGPU setup failed, falling back to WebGL2:", err);
            }
        }

        // Graceful WebGL2 fallback if browser lacks WebGPU
        this._setupWebGl2Fallback();
        this.backendMode = "WebGL2 Fallback";
        this.gpuReady = true;
        if (this.onBackendReady) this.onBackendReady(this.backendMode);
    }

    async _setupWebGpu(device)
    {
        this.device = device;
        this.gpuCtx = this.canvas.getContext("webgpu");
        this.gpuFormat = navigator.gpu.getPreferredCanvasFormat();
        this.gpuCtx.configure({
            device,
            format: this.gpuFormat,
            alphaMode: "opaque",
        });

        const shaderMod = device.createShaderModule({ code: WgslRoboticsShader });
        this.gpuPipeline = device.createRenderPipeline({
            layout: "auto",
            vertex: {
                module: shaderMod,
                entryPoint: "vsMain",
                buffers: [{
                    arrayStride: 40,
                    attributes: [
                        { shaderLocation: 0, offset: 0,  format: "float32x3" },
                        { shaderLocation: 1, offset: 12, format: "float32x3" },
                        { shaderLocation: 2, offset: 24, format: "float32x4" },
                    ],
                }],
            },
            fragment: {
                module: shaderMod,
                entryPoint: "fsMain",
                targets: [{ format: this.gpuFormat }],
            },
            primitive: { topology: "triangle-list", cullMode: "none" },
            depthStencil: { format: "depth24plus", depthWriteEnabled: true, depthCompare: "less" },
        });

        const makeGpuBuf = (f32) => {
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
            bayEnv: makeGpuBuf(this.staticStreams.bayEnv),
            body: makeGpuBuf(this.staticStreams.body),
            wheels: this.staticStreams.wheels.map((w) => makeGpuBuf(w)),
        };

        // Preallocate dynamic GPU vertex streams for robots (up to 120k floats) & particles (up to 30k floats)
        this.maxDynamicFloats = 120000;
        this.gpuRobotsBuf = device.createBuffer({
            size: this.maxDynamicFloats * 4,
            usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST,
        });
        this.gpuParticlesBuf = device.createBuffer({
            size: 36000 * 4,
            usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST,
        });

        // 7 uniform slots (bay, body, 4 wheels, robots+particles) each aligned to 256 bytes
        this.uniformStride = 256;
        this.uniformBuf = device.createBuffer({
            size: this.uniformStride * 8,
            usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST,
        });
        this.uniformBindGroups = Array.from({ length: 8 }, (_, slot) =>
            device.createBindGroup({
                layout: this.gpuPipeline.getBindGroupLayout(0),
                entries: [{
                    binding: 0,
                    resource: { buffer: this.uniformBuf, offset: slot * this.uniformStride, size: 176 },
                }],
            })
        );
        this.depthTex = null;
    }

    _buildParticleTriangles(kinematics, eyePos)
    {
        const out = [];
        for (const p of kinematics.particles)
        {
            const fade = Math.max(0.0, 1.0 - p.life / p.maxLife);
            const r = p.size * (0.55 + 0.65 * fade);
            const dx = eyePos[0] - p.pos[0], dy = eyePos[1] - p.pos[1], dz = eyePos[2] - p.pos[2];
            const dl = Math.hypot(dx, dy, dz) || 1.0;
            const fwd = [dx / dl, dy / dl, dz / dl];
            const right = [-fwd[1], fwd[0], 0];
            const rl = Math.hypot(right[0], right[1]) || 1.0;
            right[0] /= rl; right[1] /= rl;
            const up = [
                fwd[1] * right[2] - fwd[2] * right[1],
                fwd[2] * right[0] - fwd[0] * right[2],
                fwd[0] * right[1] - fwd[1] * right[0],
            ];
            const a = [p.pos[0] - right[0] * r - up[0] * r, p.pos[1] - right[1] * r - up[1] * r, p.pos[2] - right[2] * r - up[2] * r];
            const b = [p.pos[0] + right[0] * r - up[0] * r, p.pos[1] + right[1] * r - up[1] * r, p.pos[2] + right[2] * r - up[2] * r];
            const c = [p.pos[0] + right[0] * r + up[0] * r, p.pos[1] + right[1] * r + up[1] * r, p.pos[2] + right[2] * r + up[2] * r];
            const d = [p.pos[0] - right[0] * r + up[0] * r, p.pos[1] - right[1] * r + up[1] * r, p.pos[2] - right[2] * r + up[2] * r];
            const col = [p.col[0] * (0.7 + fade * 0.6), p.col[1] * (0.7 + fade * 0.6), p.col[2] * (0.7 + fade * 0.6), -1.0];

            for (const tri of [[a, b, c], [a, c, d]])
            {
                for (const pt of tri)
                {
                    out.push(pt[0], pt[1], pt[2], fwd[0], fwd[1], fwd[2], col[0], col[1], col[2], col[3]);
                }
            }
        }
        return new Float32Array(out);
    }

    _setupWebGl2Fallback()
    {
        const gl = this.canvas.getContext("webgl2", { antialias: true, alpha: false });
        if (!gl) return;
        this.fallbackGl = gl;

        const vs = `#version 300 es
        precision highp float;
        layout(location=0) in vec3 aPos;
        layout(location=1) in vec3 aNrm;
        layout(location=2) in vec4 aCol;
        uniform mat4 uViewProj;
        uniform vec3 uOffset;
        out vec3 vPos; out vec3 vNrm; out vec4 vCol;
        void main() {
            vec3 wp = aPos + uOffset;
            vPos = wp; vNrm = aNrm; vCol = aCol;
            gl_Position = uViewProj * vec4(wp, 1.0);
        }`;
        const fs = `#version 300 es
        precision highp float;
        in vec3 vPos; in vec3 vNrm; in vec4 vCol;
        uniform vec3 uCamPos, uPrevPaint, uTargetPaint, uWeldPos, uRefuelPos;
        uniform float uPaintSweepX, uWeldPower, uRefuelPower;
        out vec4 fragCol;
        void main() {
            vec3 N = normalize(vNrm);
            vec3 V = normalize(uCamPos - vPos);
            float rf = vCol.a;
            if (rf < -0.5 && rf > -1.5) { fragCol = vec4(vCol.rgb * 1.45, 1.0); return; }
            vec3 alb = vCol.rgb;
            float rough = clamp(rf, 0.08, 0.92);
            if (rf < -1.5) {
                float b = smoothstep(uPaintSweepX + 0.22, uPaintSweepX - 0.22, vPos.x);
                alb = mix(uPrevPaint, uTargetPaint, b);
                rough = 0.14;
            }
            vec3 L1 = normalize(vec3(0.45, 0.55, 0.85));
            float ndl = max(dot(N, L1), 0.0);
            float sp = pow(max(dot(N, normalize(L1 + V)), 0.0), mix(96.0, 14.0, rough)) * mix(0.9, 0.15, rough);
            vec3 lit = alb * (0.24 + 0.85 * ndl) + vec3(sp * 0.72);
            if (uWeldPower > 0.02) {
                float d = max(length(uWeldPos - vPos), 0.18);
                lit += vec3(0.38, 0.82, 1.0) * (uWeldPower / (d * d * 1.4 + 0.25));
            }
            if (uRefuelPower > 0.02) {
                float d = max(length(uRefuelPos - vPos), 0.20);
                lit += vec3(0.15, 0.90, 0.62) * (uRefuelPower / (d * d * 1.8 + 0.35)) * 0.7;
            }
            lit = pow(lit / (lit + vec3(0.85)), vec3(1.0 / 2.15));
            fragCol = vec4(lit, 1.0);
        }`;

        const compile = (type, src) => {
            const s = gl.createShader(type);
            gl.shaderSource(s, src);
            gl.compileShader(s);
            return s;
        };
        const prog = gl.createProgram();
        gl.attachShader(prog, compile(gl.VERTEX_SHADER, vs));
        gl.attachShader(prog, compile(gl.FRAGMENT_SHADER, fs));
        gl.linkProgram(prog);
        this.glProg = prog;

        const makeGlVao = (f32) => {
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
            bayEnv: makeGlVao(this.staticStreams.bayEnv),
            body: makeGlVao(this.staticStreams.body),
            wheels: this.staticStreams.wheels.map((w) => makeGlVao(w)),
            dynRobots: makeGlVao(new Float32Array(120000)),
            dynParts: makeGlVao(new Float32Array(36000)),
        };
    }

    renderFrame(kinematics)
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

        const eye = [
            Math.cos(this.orbitYaw) * Math.cos(this.orbitPitch) * this.orbitDist,
            Math.sin(this.orbitYaw) * Math.cos(this.orbitPitch) * this.orbitDist,
            0.85 + Math.sin(this.orbitPitch) * this.orbitDist,
        ];
        const view = buildLookAtRH(eye, [0, 0, 0.85], [0, 0, 1]);

        const r3 = kinematics.getRobot("r3");
        const r4 = kinematics.getRobot("r4");
        const robotsVerts = buildDynamicRobotsVerts(kinematics);
        const partVerts = this._buildParticleTriangles(kinematics, eye);

        if (this.backendMode === "WebGPU")
        {
            const proj = buildPerspectiveZeroToOne(42.0 * Math.PI / 180.0, w / h, 0.15, 50.0);
            const vp = multiplyMat4(proj, view);

            if (!this.depthTex)
            {
                this.depthTex = this.device.createTexture({
                    size: [w, h],
                    format: "depth24plus",
                    usage: GPUTextureUsage.RENDER_ATTACHMENT,
                });
            }

            const uploadVerts = (buf, f32, maxF) => {
                const count = Math.min(f32.length, maxF);
                this.device.queue.writeBuffer(buf, 0, f32.buffer, f32.byteOffset, count * 4);
                return Math.floor(count / 10);
            };
            const robotCount = uploadVerts(this.gpuRobotsBuf, robotsVerts, this.maxDynamicFloats);
            const partCount = uploadVerts(this.gpuParticlesBuf, partVerts, 36000);

            const writeUniformSlot = (slot, offsetVec) => {
                const u = new Float32Array(40);
                u.set(vp, 0);
                u.set([eye[0], eye[1], eye[2], 1.0], 16);
                u.set([...kinematics.prevPaintRgb, 1.0], 20);
                u.set([...kinematics.targetPaintRgb, 1.0], 24);
                u.set([...r3.joints[3], r3.toolPower], 28);
                u.set([...r4.joints[3], r4.toolPower], 32);
                u.set([kinematics.paintSweepX, kinematics.elapsedSec, 0, 0], 36);
                // modelOffset placed at float index 36..39? Wait: struct has 8 vec4s + mat4 = 16 + 7*4 = 44 floats!
                const full = new Float32Array(44);
                full.set(u.subarray(0, 36), 0);
                full.set([kinematics.paintSweepX, kinematics.elapsedSec, 0, 0], 36);
                full.set([offsetVec[0], offsetVec[1], offsetVec[2], 0.0], 40);
                this.device.queue.writeBuffer(this.uniformBuf, slot * this.uniformStride, full);
            };

            writeUniformSlot(0, [0, 0, 0]);
            writeUniformSlot(1, kinematics.flWheelOffset);
            writeUniformSlot(2, kinematics.rrWheelOffset);

            const enc = this.device.createCommandEncoder();
            const pass = enc.beginRenderPass({
                colorAttachments: [{
                    view: this.gpuCtx.getCurrentTexture().createView(),
                    clearValue: { r: 0.032, g: 0.035, b: 0.044, a: 1.0 },
                    loadOp: "clear",
                    storeOp: "store",
                }],
                depthStencilAttachment: {
                    view: this.depthTex.createView(),
                    depthClearValue: 1.0,
                    depthLoadOp: "clear",
                    depthStoreOp: "store",
                },
            });

            pass.setPipeline(this.gpuPipeline);

            const recordGeometryBatch = (slot, vBuf, vCount) => {
                if (vCount <= 0) return;
                pass.setBindGroup(0, this.uniformBindGroups[slot]);
                pass.setVertexBuffer(0, vBuf);
                pass.draw(vCount, 1, 0, 0);
            };

            recordGeometryBatch(0, this.gpuStreams.bayEnv.buf, this.gpuStreams.bayEnv.count);
            recordGeometryBatch(0, this.gpuStreams.body.buf, this.gpuStreams.body.count);
            recordGeometryBatch(1, this.gpuStreams.wheels[0].buf, this.gpuStreams.wheels[0].count); // FL
            recordGeometryBatch(0, this.gpuStreams.wheels[1].buf, this.gpuStreams.wheels[1].count); // FR
            recordGeometryBatch(0, this.gpuStreams.wheels[2].buf, this.gpuStreams.wheels[2].count); // RL
            recordGeometryBatch(2, this.gpuStreams.wheels[3].buf, this.gpuStreams.wheels[3].count); // RR
            recordGeometryBatch(0, this.gpuRobotsBuf, robotCount);
            recordGeometryBatch(0, this.gpuParticlesBuf, partCount);

            pass.end();
            this.device.queue.submit([enc.finish()]);
            return;
        }

        // WebGL2 fallback rendering path
        const gl = this.fallbackGl;
        if (!gl) return;
        const proj = buildPerspectiveMinusOneToOne(42.0 * Math.PI / 180.0, w / h, 0.15, 50.0);
        const vp = multiplyMat4(proj, view);

        gl.viewport(0, 0, w, h);
        gl.enable(gl.DEPTH_TEST);
        gl.clearColor(0.032, 0.035, 0.044, 1.0);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
        gl.useProgram(this.glProg);

        gl.uniformMatrix4fv(gl.getUniformLocation(this.glProg, "uViewProj"), false, vp);
        gl.uniform3fv(gl.getUniformLocation(this.glProg, "uCamPos"), eye);
        gl.uniform3fv(gl.getUniformLocation(this.glProg, "uPrevPaint"), kinematics.prevPaintRgb);
        gl.uniform3fv(gl.getUniformLocation(this.glProg, "uTargetPaint"), kinematics.targetPaintRgb);
        gl.uniform1f(gl.getUniformLocation(this.glProg, "uPaintSweepX"), kinematics.paintSweepX);
        gl.uniform3fv(gl.getUniformLocation(this.glProg, "uWeldPos"), r3.joints[3]);
        gl.uniform1f(gl.getUniformLocation(this.glProg, "uWeldPower"), r3.toolPower);
        gl.uniform3fv(gl.getUniformLocation(this.glProg, "uRefuelPos"), r4.joints[3]);
        gl.uniform1f(gl.getUniformLocation(this.glProg, "uRefuelPower"), r4.toolPower);

        const uOff = gl.getUniformLocation(this.glProg, "uOffset");
        const drawVao = (stream, offset) => {
            gl.uniform3fv(uOff, offset);
            gl.bindVertexArray(stream.vao);
            gl.drawArrays(gl.TRIANGLES, 0, stream.count);
        };

        drawVao(this.glStreams.bayEnv, [0, 0, 0]);
        drawVao(this.glStreams.body, [0, 0, 0]);
        drawVao(this.glStreams.wheels[0], kinematics.flWheelOffset);
        drawVao(this.glStreams.wheels[1], [0, 0, 0]);
        drawVao(this.glStreams.wheels[2], [0, 0, 0]);
        drawVao(this.glStreams.wheels[3], kinematics.rrWheelOffset);

        gl.bindBuffer(gl.ARRAY_BUFFER, this.glStreams.dynRobots.vbo);
        gl.bufferSubData(gl.ARRAY_BUFFER, 0, robotsVerts.subarray(0, Math.min(robotsVerts.length, 120000)));
        gl.uniform3fv(uOff, [0, 0, 0]);
        gl.bindVertexArray(this.glStreams.dynRobots.vao);
        gl.drawArrays(gl.TRIANGLES, 0, Math.floor(Math.min(robotsVerts.length, 120000) / 10));

        if (partVerts.length > 0)
        {
            gl.bindBuffer(gl.ARRAY_BUFFER, this.glStreams.dynParts.vbo);
            gl.bufferSubData(gl.ARRAY_BUFFER, 0, partVerts.subarray(0, Math.min(partVerts.length, 36000)));
            gl.bindVertexArray(this.glStreams.dynParts.vao);
            gl.drawArrays(gl.TRIANGLES, 0, Math.floor(Math.min(partVerts.length, 36000) / 10));
        }
    }
}
