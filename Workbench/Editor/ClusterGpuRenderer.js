/*============================================================================================================================================
                                                CLUSTERGPURENDERER.JS
============================================================================================================================================*/
// 🧩 WebGL2 2D-Flat & 3D-Cockpit RPM Cluster Renderer sharing verbatim Slang-mirrored shaders & InstrumentClusterEncoder

import { InstrumentPrimitiveVertexGlsl, InstrumentPrimitiveFragmentGlsl } from "../Shaders/InstrumentPrimitiveShaders.js";
import { WorldGeometryVertexGlsl, WorldGeometryFragmentGlsl, CockpitSurfaceVertexGlsl, CockpitSurfaceFragmentGlsl } from "../Shaders/CockpitWorldShaders.js";
import { ProceduralTypefaceSheet } from "../Runtime/ProceduralTypefaceBuilder.js";
import { InstrumentClusterEncoder } from "../Units/InstrumentClusterEncoder.js";
import { AxleMounts, loadControlVehicleGeometry } from "../Runtime/VehicleGeometryLoader.js";
import { DriverEyeLocal, buildWorldSurfaceDescriptors, VehicleDynamicsSimulator } from "../Runtime/VehicleDynamicsSimulator.js";
import { LayeredClusterBuffer } from "./ClusterLayerAnalyzer.js";

//------------------------------------------------------------------------------------------------------------------------
//                                           MINIMAL COLUMN-MAJOR MAT4 ALGEBRA
//------------------------------------------------------------------------------------------------------------------------

function mat4Identity()
{
    const m = new Float32Array(16);
    m[0] = m[5] = m[10] = m[15] = 1.0;
    return m;
}

function mat4Multiply(a, b)
{
    const out = new Float32Array(16);
    for (let col = 0; col < 4; col++)
    {
        for (let row = 0; row < 4; row++)
        {
            out[col * 4 + row] =
                a[0 * 4 + row] * b[col * 4 + 0] +
                a[1 * 4 + row] * b[col * 4 + 1] +
                a[2 * 4 + row] * b[col * 4 + 2] +
                a[3 * 4 + row] * b[col * 4 + 3];
        }
    }
    return out;
}

function mat4Translate(x, y, z)
{
    const m = mat4Identity();
    m[12] = x; m[13] = y; m[14] = z;
    return m;
}

function mat4RotateX(rad)
{
    const m = mat4Identity(), c = Math.cos(rad), s = Math.sin(rad);
    m[5] = c; m[6] = s; m[9] = -s; m[10] = c;
    return m;
}

function mat4RotateY(rad)
{
    const m = mat4Identity(), c = Math.cos(rad), s = Math.sin(rad);
    m[0] = c; m[2] = -s; m[8] = s; m[10] = c;
    return m;
}

function mat4RotateZ(rad)
{
    const m = mat4Identity(), c = Math.cos(rad), s = Math.sin(rad);
    m[0] = c; m[1] = s; m[4] = -s; m[5] = c;
    return m;
}

function mat4Perspective(fovYRad, aspect, near, far)
{
    const f  = 1.0 / Math.tan(0.5 * fovYRad);
    const nf = 1.0 / (near - far);
    const m  = new Float32Array(16);
    m[0]  = f / aspect;
    m[5]  = f;
    m[10] = (far + near) * nf;
    m[11] = -1.0;
    m[14] = (2.0 * far * near) * nf;
    return m;
}

function mat4LookAt(eye, center, up)
{
    let fx = center[0] - eye[0], fy = center[1] - eye[1], fz = center[2] - eye[2];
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

    const m = mat4Identity();
    m[0] = sx;  m[4] = sy;  m[8]  = sz;  m[12] = -(sx * eye[0] + sy * eye[1] + sz * eye[2]);
    m[1] = ux;  m[5] = uy;  m[9]  = uz;  m[13] = -(ux * eye[0] + uy * eye[1] + uz * eye[2]);
    m[2] = -fx; m[6] = -fy; m[10] = -fz; m[14] =  (fx * eye[0] + fy * eye[1] + fz * eye[2]);
    return m;
}

function compileProgram(gl, vsSrc, fsSrc)
{
    const compile = (type, src) => {
        const s = gl.createShader(type);
        gl.shaderSource(s, src);
        gl.compileShader(s);
        if (!gl.getShaderParameter(s, gl.COMPILE_STATUS))
            throw new Error(gl.getShaderInfoLog(s));
        return s;
    };
    const prog = gl.createProgram();
    gl.attachShader(prog, compile(gl.VERTEX_SHADER, vsSrc));
    gl.attachShader(prog, compile(gl.FRAGMENT_SHADER, fsSrc));
    gl.linkProgram(prog);
    if (!gl.getProgramParameter(prog, gl.LINK_STATUS))
        throw new Error(gl.getProgramInfoLog(prog));
    return prog;
}

function applyAnisotropy(gl, maxRequested = 8)
{
    const ext = gl.getExtension("EXT_texture_filter_anisotropic") ||
                gl.getExtension("WEBKIT_EXT_texture_filter_anisotropic") ||
                gl.getExtension("MOZ_EXT_texture_filter_anisotropic");
    if (ext)
    {
        const maxSupported = gl.getParameter(ext.MAX_TEXTURE_MAX_ANISOTROPY_EXT) || 1;
        gl.texParameterf(gl.TEXTURE_2D, ext.TEXTURE_MAX_ANISOTROPY_EXT, Math.min(maxRequested, maxSupported));
    }
}

function createRenderTarget(gl, width, height)
{
    const tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, width, height, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    applyAnisotropy(gl, 8);

    const fbo = gl.createFramebuffer();
    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    return { fbo, tex, width, height };
}

function createPlaceholderTexture(gl, width, height)
{
    const tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, width, height, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(width * height * 4));
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    return tex;
}

function createStaticMeshVao(gl, interleavedFloats)
{
    const vao = gl.createVertexArray();
    const vbo = gl.createBuffer();
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
    gl.bufferData(gl.ARRAY_BUFFER, interleavedFloats, gl.STATIC_DRAW);
    const stride = 10 * 4;
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 3, gl.FLOAT, false, stride, 0);
    gl.enableVertexAttribArray(1);
    gl.vertexAttribPointer(1, 3, gl.FLOAT, false, stride, 12);
    gl.enableVertexAttribArray(2);
    gl.vertexAttribPointer(2, 4, gl.FLOAT, false, stride, 24);
    gl.bindVertexArray(null);
    return { vao, vertexCount: interleavedFloats.length / 10 };
}

const FlatDisplayBlitVs = `#version 300 es
precision highp float;
uniform vec4 uRectNdc;
out vec2 vUv;
void main() {
    const vec2 kCorners[6] = vec2[6](vec2(0,0), vec2(1,0), vec2(1,1), vec2(0,0), vec2(1,1), vec2(0,1));
    vec2 c = kCorners[gl_VertexID % 6];
    vUv = c;
    gl_Position = vec4(mix(uRectNdc.xy, uRectNdc.zw, c), 0.0, 1.0);
}`;

const FlatDisplayBlitFs = `#version 300 es
precision highp float;
in vec2 vUv;
uniform sampler2D uTex;
out vec4 oCol;
void main() {
    vec4 t = texture(uTex, vUv);
    vec2 edgePx = min(vUv, 1.0 - vUv) * vec2(1280.0, 480.0);
    float frameLine = smoothstep(2.0, 0.8, min(edgePx.x, edgePx.y));
    vec3 baseBg = vec3(0.018, 0.020, 0.024);
    vec3 rgb = baseBg * (1.0 - t.a) + t.rgb + vec3(0.16, 0.17, 0.19) * frameLine * 0.45;
    oCol = vec4(rgb, 1.0);
}`;

//------------------------------------------------------------------------------------------------------------------------
//                                           CLUSTER GPU RENDERER CLASS
//------------------------------------------------------------------------------------------------------------------------

export class ClusterGpuRenderer
{
    constructor(canvas)
    {
        this.canvas = canvas;
        this.gl = canvas.getContext("webgl2", {
            antialias: true,
            alpha: true,
            powerPreference: "high-performance",
        });
        if (!this.gl)
            throw new Error("WebGL2 is required for Slang-mirrored RPM Cluster rendering.");

        this.typeface      = new ProceduralTypefaceSheet();
        this.cluEncoder    = new InstrumentClusterEncoder();
        this.cluBuffer     = new LayeredClusterBuffer(2048);
        this.cluBuffer.configureSurface(InstrumentClusterEncoder.WidthPx, InstrumentClusterEncoder.HeightPx);
        this.simulator     = new VehicleDynamicsSimulator();

        this.hiDpiScale    = 2;
        this.renderScalePct= 100;

        // 2D Flat Viewport Navigation
        this.zoom2D        = 1.0; // Multiplier relative to "Fit"
        this.pan2DX        = 0.0; // CSS pixels
        this.pan2DY        = 0.0; // CSS pixels
        this.lastDisplayRectCss = { x: 0, y: 0, width: 1280, height: 480, scalePx: 1 };

        // 3D Cockpit Viewport Navigation
        this.cameraPreset3D     = "binnacle"; // "binnacle" | "column" | "driver"
        this.lookYaw3D          = 0.0;
        this.lookPitch3D        = 0.0;
        this.fovZoom3D          = 1.0;
        this.showSteeringWheel3D= true;

        this.meshes        = null;
        this.geometryReady = false;
        this.elapsedSec    = 0.0;
        this.cpuEncodeUs   = 0.0;
        this.uploadedFontRev = -1;
    }

    syncTypefaceTexture()
    {
        if (this.uploadedFontRev === this.typeface.textureRevision)
            return;
        const gl = this.gl;
        gl.bindTexture(gl.TEXTURE_2D, this.typefaceTex);
        gl.texImage2D(
            gl.TEXTURE_2D, 0, gl.RGBA8,
            this.typeface.activeWidthPx, this.typeface.activeHeightPx,
            0, gl.RGBA, gl.UNSIGNED_BYTE, this.typeface.rgba8Texels);
        this.uploadedFontRev = this.typeface.textureRevision;
    }

    async initialize()
    {
        const gl = this.gl;

        this.primProg    = compileProgram(gl, InstrumentPrimitiveVertexGlsl, InstrumentPrimitiveFragmentGlsl);
        this.worldProg   = compileProgram(gl, WorldGeometryVertexGlsl, WorldGeometryFragmentGlsl);
        this.surfaceProg = compileProgram(gl, CockpitSurfaceVertexGlsl, CockpitSurfaceFragmentGlsl);
        this.blitProg    = compileProgram(gl, FlatDisplayBlitVs, FlatDisplayBlitFs);

        this.cluFbo      = createRenderTarget(gl, 1280 * this.hiDpiScale, 480 * this.hiDpiScale);
        this.dummyWaveTex= createPlaceholderTexture(gl, 64, 4);
        this.dummyAuxTex = createPlaceholderTexture(gl, 16, 16);

        this.typefaceTex = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, this.typefaceTex);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
        this.syncTypefaceTexture();

        this.primVao = gl.createVertexArray();
        this.primVbo = gl.createBuffer();
        gl.bindVertexArray(this.primVao);
        gl.bindBuffer(gl.ARRAY_BUFFER, this.primVbo);
        gl.bufferData(gl.ARRAY_BUFFER, 2048 * 96, gl.DYNAMIC_DRAW);
        for (let loc = 0; loc < 6; loc++)
        {
            gl.enableVertexAttribArray(loc);
            gl.vertexAttribPointer(loc, 4, gl.FLOAT, false, 96, loc * 16);
            gl.vertexAttribDivisor(loc, 1);
        }
        gl.bindVertexArray(null);
        this.emptyVao = gl.createVertexArray();

        // Load ControlVehicle 3D geometry asynchronously so 2D Flat mode is instantaneous and 3D Cockpit mode is ready seamlessly
        loadControlVehicleGeometry().then(geom => {
            this.meshes = {
                bodyOpaque:    createStaticMeshVao(gl, geom.bodyOpaque),
                bodyCanopy:    createStaticMeshVao(gl, geom.bodyCanopy),
                wheelLeft:     createStaticMeshVao(gl, geom.wheelLeft),
                wheelRight:    createStaticMeshVao(gl, geom.wheelRight),
                cockpit:       createStaticMeshVao(gl, geom.cockpitMesh),
                steeringWheel: createStaticMeshVao(gl, geom.steeringWheel),
                trackFloor:    createStaticMeshVao(gl, geom.trackFloor),
                trackGantries: createStaticMeshVao(gl, geom.trackGantries),
            };
            this.geometryReady = true;
        }).catch(err => {
            console.error("[ClusterGpuRenderer] 3D Geometry load warning:", err);
        });
    }

    setHiDpiScale(scale)
    {
        const next = scale >= 2 ? 2 : 1;
        if (next === this.hiDpiScale) return;
        this.hiDpiScale = next;
        this.ensureClusterFboScale(next);
    }

    ensureClusterFboScale(desiredScale)
    {
        const gl = this.gl;
        const maxTex = gl.getParameter(gl.MAX_TEXTURE_SIZE) || 4096;
        const maxAllowedScale = Math.max(1, Math.floor(maxTex / 1280));
        const clampedScale = Math.max(1, Math.min(maxAllowedScale, Math.min(4, desiredScale)));
        const targetW = 1280 * clampedScale;
        const targetH = 480 * clampedScale;
        if (this.cluFbo && this.cluFbo.width === targetW && this.cluFbo.height === targetH)
            return;
        if (this.cluFbo)
        {
            gl.deleteFramebuffer(this.cluFbo.fbo);
            gl.deleteTexture(this.cluFbo.tex);
        }
        this.cluFbo = createRenderTarget(gl, targetW, targetH);
    }

    snapEncoderSprings(reading)
    {
        this.cluEncoder.rpmSpring.reset(reading.engineRpm);
        this.cluEncoder.speedSpring.reset(reading.speedKph);
        this.cluEncoder.boostSpring.reset(reading.turboBoostBar);
        this.cluEncoder.gLatSpring.reset(reading.lateralG);
        this.cluEncoder.gLonSpring.reset(reading.longitudinalG);
        this.cluEncoder.rpmPeak.peak      = reading.engineRpm;
        this.cluEncoder.rpmPeak.holdTimer = 0.6;
        this.cluEncoder.gPeak.peak        = Math.hypot(reading.lateralG, reading.longitudinalG);
        this.cluEncoder.gPeak.holdTimer   = 0.8;
    }

    syncCanvasSize()
    {
        const rect  = this.canvas.getBoundingClientRect();
        const scale = (this.renderScalePct / 100.0) * Math.min(window.devicePixelRatio || 1, 2);
        const w     = Math.max(1, Math.round(rect.width * scale));
        const h     = Math.max(1, Math.round(rect.height * scale));
        if (this.canvas.width !== w || this.canvas.height !== h)
        {
            this.canvas.width  = w;
            this.canvas.height = h;
        }
        return { cssWidth: Math.max(1, rect.width), cssHeight: Math.max(1, rect.height) };
    }

    compute2DDisplayRect(cssWidth, cssHeight)
    {
        const padX   = 36.0;
        const padY   = 32.0;
        const availW = Math.max(120.0, cssWidth - padX * 2.0);
        const availH = Math.max(80.0, cssHeight - padY * 2.0);
        const fitScale = Math.min(availW / 1280.0, availH / 480.0);
        const scalePx  = fitScale * this.zoom2D;
        const dispW    = 1280.0 * scalePx;
        const dispH    = 480.0 * scalePx;
        const x        = 0.5 * (cssWidth - dispW) + this.pan2DX;
        const y        = 0.5 * (cssHeight - dispH) + this.pan2DY;
        this.lastDisplayRectCss = { x, y, width: dispW, height: dispH, scalePx, fitScale };
        return this.lastDisplayRectCss;
    }

    clientToSurfacePx(clientX, clientY)
    {
        const rect = this.canvas.getBoundingClientRect();
        const localX = clientX - rect.left;
        const localY = clientY - rect.top;
        const dr = this.lastDisplayRectCss;
        const sx = (localX - dr.x) / Math.max(dr.scalePx, 1e-5);
        const sy = (localY - dr.y) / Math.max(dr.scalePx, 1e-5);
        return {
            x: sx,
            y: sy,
            inside: sx >= 0.0 && sx <= 1280.0 && sy >= 0.0 && sy <= 480.0,
        };
    }

    buildReadingForMode(mode, dt, authoredState)
    {
        this.elapsedSec += dt;

        if (mode === "PLAY")
        {
            this.simulator.advance(dt, authoredState.config);
            return this.simulator.reading;
        }

        if (mode === "SIM")
        {
            const t = this.elapsedSec;
            const wave01 = 0.5 - 0.5 * Math.cos(t * 0.95);
            const rpm    = 850.0 + wave01 * (authoredState.maximumRpm - 1050.0);
            const spd    = wave01 * 246.0;
            const gear   = spd < 5.0 ? 0 : Math.min(7, 1 + Math.floor(spd / 38.0));
            const boost  = -0.25 + wave01 * 1.65;
            const gLat   = Math.sin(t * 1.35) * 0.88;
            const gLon   = Math.cos(t * 0.95) * 0.52;

            return this.composeManualReading(dt, {
                ...authoredState,
                engineRpm: rpm,
                speedKph: spd,
                activeGear: gear,
                turboBoostBar: boost,
                throttle01: Math.max(0.05, wave01),
                brake01: Math.max(0.0, -Math.sin(t * 0.95) * 0.65),
                lateralG: gLat,
                longitudinalG: gLon,
            });
        }

        // EDIT mode: rock-steady authored values from Inspector
        return this.composeManualReading(dt, authoredState);
    }

    composeManualReading(dt, s)
    {
        const rpmRatio = Math.max(0.0, Math.min(1.0, s.engineRpm / Math.max(1000.0, s.maximumRpm)));
        const powerKw  = Math.round(Math.max(18.0, 485.0 * Math.pow(rpmRatio, 1.25) * (0.45 + 0.55 * s.throttle01)));
        const torqueNm = Math.round(Math.max(95.0, 720.0 * Math.sin(Math.min(1.0, rpmRatio * 1.25) * Math.PI * 0.72) * (0.4 + 0.6 * s.throttle01)));
        const baseTyre = 72.0 + Math.abs(s.lateralG) * 16.0;

        return {
            deltaSeconds: dt,
            elapsedSeconds: this.elapsedSec,
            engineRpm: s.engineRpm,
            redlineRpm: s.redlineRpm,
            maximumRpm: s.maximumRpm,
            speedKph: s.speedKph,
            activeGear: s.activeGear,
            turboBoostBar: s.turboBoostBar,
            enginePowerKw: powerKw,
            engineTorqueNm: torqueNm,
            throttle01: s.throttle01,
            brake01: s.brake01,
            steeringNormalized: s.lateralG * 0.25,
            coolantCelsius: s.coolantCelsius,
            coolantTempCelsius: s.coolantCelsius,
            oilCelsius: s.oilCelsius,
            fuelLevel01: s.fuelLevel01,
            estimatedRangeKm: Math.round(s.fuelLevel01 * 520.0),
            odometerKm: 15874.2 + this.elapsedSec * (s.speedKph / 3600.0),
            lateralG: s.lateralG,
            longitudinalG: s.longitudinalG,
            aeroDownforceNewtons: Math.round(0.046 * s.speedKph * s.speedKph),
            leftSignalActive: s.leftSignalActive,
            rightSignalActive: s.rightSignalActive,
            absIntervening: s.absIntervening,
            escIntervening: !s.config.stabilityControlEnabled,
            augmentedHud: { roadCarpetEnabled: true },
            corners: [
                { tyreSurfaceCelsius: baseTyre + s.lateralG * 6.0 },
                { tyreSurfaceCelsius: baseTyre - s.lateralG * 6.0 },
                { tyreSurfaceCelsius: baseTyre + 3.0 + s.lateralG * 5.0 },
                { tyreSurfaceCelsius: baseTyre + 3.0 - s.lateralG * 5.0 },
            ],
        };
    }

    renderClusterFbo(elapsedSeconds)
    {
        const gl = this.gl;
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.cluFbo.fbo);
        gl.viewport(0, 0, this.cluFbo.width, this.cluFbo.height);
        gl.disable(gl.DEPTH_TEST);
        gl.disable(gl.CULL_FACE);
        gl.enable(gl.BLEND);
        gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
        gl.clearColor(0.0, 0.0, 0.0, 0.0);
        gl.clear(gl.COLOR_BUFFER_BIT);

        if (this.cluBuffer.filteredCount > 0)
        {
            this.syncTypefaceTexture();
            const distRange = this.typeface.activeDistRangePx || ProceduralTypefaceSheet.DistanceRangePx;
            gl.useProgram(this.primProg);
            gl.uniform2f(gl.getUniformLocation(this.primProg, "uSurfaceSizePx"), 1280.0, 480.0);
            gl.uniform1f(gl.getUniformLocation(this.primProg, "uElapsedSeconds"), elapsedSeconds);
            gl.uniform1f(gl.getUniformLocation(this.primProg, "uDistanceRangePx"), distRange);

            gl.activeTexture(gl.TEXTURE0);
            gl.bindTexture(gl.TEXTURE_2D, this.typefaceTex);
            gl.uniform1i(gl.getUniformLocation(this.primProg, "uTypefaceSheet"), 0);

            gl.activeTexture(gl.TEXTURE1);
            gl.bindTexture(gl.TEXTURE_2D, this.dummyWaveTex);
            gl.uniform1i(gl.getUniformLocation(this.primProg, "uWaveformStrip"), 1);

            gl.activeTexture(gl.TEXTURE2);
            gl.bindTexture(gl.TEXTURE_2D, this.dummyAuxTex);
            gl.uniform1i(gl.getUniformLocation(this.primProg, "uAuxCameraFeed"), 2);

            gl.bindVertexArray(this.primVao);
            gl.bindBuffer(gl.ARRAY_BUFFER, this.primVbo);
            gl.bufferSubData(gl.ARRAY_BUFFER, 0, this.cluBuffer.filteredSubarray());
            gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, this.cluBuffer.filteredCount);
            gl.bindVertexArray(null);
        }

        gl.bindTexture(gl.TEXTURE_2D, this.cluFbo.tex);
        gl.generateMipmap(gl.TEXTURE_2D);
    }

    render2DViewport(cssWidth, cssHeight)
    {
        const gl = this.gl;
        const dr = this.compute2DDisplayRect(cssWidth, cssHeight);

        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.viewport(0, 0, this.canvas.width, this.canvas.height);
        gl.disable(gl.DEPTH_TEST);
        gl.disable(gl.BLEND);
        // Transparent clear so CSS dark checkerboard or solid #0b0b0c stage shows outside the 1280x480 display
        gl.clearColor(0.0, 0.0, 0.0, 0.0);
        gl.clear(gl.COLOR_BUFFER_BIT);

        const minX = dr.x / cssWidth;
        const maxX = (dr.x + dr.width) / cssWidth;
        const minY = dr.y / cssHeight;
        const maxY = (dr.y + dr.height) / cssHeight;

        const ndcMinX = minX * 2.0 - 1.0;
        const ndcMaxX = maxX * 2.0 - 1.0;
        const ndcMinY = 1.0 - maxY * 2.0;
        const ndcMaxY = 1.0 - minY * 2.0;

        gl.useProgram(this.blitProg);
        gl.bindVertexArray(this.emptyVao);
        gl.uniform4f(gl.getUniformLocation(this.blitProg, "uRectNdc"), ndcMinX, ndcMinY, ndcMaxX, ndcMaxY);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, this.cluFbo.tex);
        gl.uniform1i(gl.getUniformLocation(this.blitProg, "uTex"), 0);
        gl.drawArrays(gl.TRIANGLES, 0, 6);
        gl.bindVertexArray(null);
    }

    compute3DCamera(aspect, vehPos, vehYaw)
    {
        const c = Math.cos(vehYaw), s = Math.sin(vehYaw);
        const toWorld = (lx, ly, lz) => [
            vehPos[0] + lx * c - ly * s,
            vehPos[1] + lx * s + ly * c,
            lz,
        ];

        let baseEye, baseLook, baseFov = 32.0;

        if (this.cameraPreset3D === "driver")
        {
            baseEye  = [DriverEyeLocal[0], DriverEyeLocal[1], DriverEyeLocal[2]];
            baseLook = [0.72, 0.34, 1.155];
            baseFov  = 44.0;
        }
        else if (this.cameraPreset3D === "column")
        {
            baseEye  = [0.04, 0.34, 1.325];
            baseLook = [0.72, 0.34, 1.148];
            baseFov  = 36.0;
        }
        else if (this.cameraPreset3D === "oblique")
        {
            baseEye  = [0.24, 0.14, 1.245];
            baseLook = [0.72, 0.34, 1.155];
            baseFov  = 34.0;
        }
        else
        {
            // "binnacle": Unobstructed close-up directly framing the 3D steering-column RPM cluster binnacle
            baseEye  = [0.30, 0.34, 1.205];
            baseLook = [0.72, 0.34, 1.155];
            baseFov  = 31.0;
        }

        const eye  = toWorld(baseEye[0], baseEye[1], baseEye[2]);
        const look = toWorld(
            baseLook[0],
            baseLook[1] + this.lookYaw3D * 0.36,
            baseLook[2] + this.lookPitch3D * 0.28
        );
        const fovDeg = Math.max(16.0, Math.min(68.0, baseFov * this.fovZoom3D));
        const proj   = mat4Perspective(fovDeg * Math.PI / 180.0, aspect, 0.05, 350.0);
        const view   = mat4LookAt(eye, look, [0, 0, 1]);
        return { eye, vp: mat4Multiply(proj, view) };
    }

    render3DViewport(mode, reading)
    {
        const gl = this.gl;
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.viewport(0, 0, this.canvas.width, this.canvas.height);
        gl.clearColor(0.032, 0.036, 0.044, 1.0);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

        const vehPos = mode === "PLAY" ? [this.simulator.posX, this.simulator.posY, 0.0] : [0.0, 0.0, 0.0];
        const vehYaw = mode === "PLAY" ? this.simulator.yaw : 0.0;
        const aspect = this.canvas.width / Math.max(1, this.canvas.height);
        const cam    = this.compute3DCamera(aspect, vehPos, vehYaw);

        const surfaces   = buildWorldSurfaceDescriptors(vehPos, vehYaw);
        const clusterSrf = surfaces[1]; // ControlVehicleSurfaces[1]: slot === "instrumentCluster"

        if (this.geometryReady && this.meshes)
        {
            const vehModel = mat4Multiply(mat4Translate(vehPos[0], vehPos[1], 0.0), mat4RotateZ(vehYaw));
            gl.enable(gl.DEPTH_TEST);
            gl.disable(gl.BLEND);
            gl.useProgram(this.worldProg);
            gl.uniformMatrix4fv(gl.getUniformLocation(this.worldProg, "uViewProj"), false, cam.vp);
            gl.uniform3fv(gl.getUniformLocation(this.worldProg, "uCameraWorldPos"), cam.eye);

            const uModelLoc = gl.getUniformLocation(this.worldProg, "uModel");
            const uFloorLoc = gl.getUniformLocation(this.worldProg, "uIsTrackFloor");

            const snapX = Math.floor(vehPos[0] / 40.0) * 40.0;
            gl.uniform1i(uFloorLoc, 1);
            gl.uniformMatrix4fv(uModelLoc, false, mat4Translate(snapX, 0.0, 0.0));
            gl.bindVertexArray(this.meshes.trackFloor.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.trackFloor.vertexCount);

            gl.uniform1i(uFloorLoc, 0);
            gl.uniformMatrix4fv(uModelLoc, false, mat4Translate(snapX, 0.0, 0.0));
            gl.bindVertexArray(this.meshes.trackGantries.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.trackGantries.vertexCount);

            gl.uniformMatrix4fv(uModelLoc, false, vehModel);
            gl.bindVertexArray(this.meshes.bodyOpaque.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.bodyOpaque.vertexCount);

            gl.bindVertexArray(this.meshes.cockpit.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.cockpit.vertexCount);

            if (this.showSteeringWheel3D && this.cameraPreset3D !== "binnacle")
            {
                const steerAngle = (reading.steeringNormalized || 0.0) * 3.6;
                let swModel = mat4Multiply(vehModel, mat4Translate(0.41, 0.34, 1.02));
                swModel = mat4Multiply(swModel, mat4RotateY(-18.0 * Math.PI / 180.0));
                swModel = mat4Multiply(swModel, mat4RotateX(steerAngle));
                gl.uniformMatrix4fv(uModelLoc, false, swModel);
                gl.bindVertexArray(this.meshes.steeringWheel.vao);
                gl.drawArrays(gl.TRIANGLES, 0, this.meshes.steeringWheel.vertexCount);
            }

            for (const axle of AxleMounts)
            {
                let wModel = mat4Multiply(vehModel, mat4Translate(axle.mount[0], axle.mount[1], axle.mount[2]));
                const mesh = axle.mirror ? this.meshes.wheelRight : this.meshes.wheelLeft;
                gl.uniformMatrix4fv(uModelLoc, false, wModel);
                gl.bindVertexArray(mesh.vao);
                gl.drawArrays(gl.TRIANGLES, 0, mesh.vertexCount);
            }
            gl.bindVertexArray(null);
        }

        // Render ONLY Surface 02 (RPM Instrument Cluster) onto the 3D cockpit binnacle via CockpitSurfaceRasterization shader
        gl.enable(gl.DEPTH_TEST);
        gl.disable(gl.BLEND);
        gl.depthMask(true);
        gl.useProgram(this.surfaceProg);
        gl.uniformMatrix4fv(gl.getUniformLocation(this.surfaceProg, "uViewProj"), false, cam.vp);
        gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uCameraWorldPos"), cam.eye);
        gl.bindVertexArray(this.emptyVao);

        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, this.cluFbo.tex);
        gl.uniform1i(gl.getUniformLocation(this.surfaceProg, "uDisplayTex"), 0);

        gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uQuadCenter"), clusterSrf.worldCenter);
        gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uQuadRight"), clusterSrf.worldRight);
        gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uQuadUp"), clusterSrf.worldUp);
        gl.uniform2fv(gl.getUniformLocation(this.surfaceProg, "uHalfSizeMeters"), clusterSrf.halfSizeMeters);
        gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uSurfaceNormal"), clusterSrf.worldNormal);
        gl.uniform1i(gl.getUniformLocation(this.surfaceProg, "uCollimatedMode"), 0);
        gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uVirtualOrigin"), clusterSrf.virtualOrigin);
        gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uVirtualRight"), clusterSrf.virtualRight);
        gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uVirtualUp"), clusterSrf.virtualUp);
        gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uVirtualNormal"), clusterSrf.virtualNormal);
        gl.uniform2fv(gl.getUniformLocation(this.surfaceProg, "uVirtualHalfMeters"), clusterSrf.virtualHalfMeters);
        gl.uniform1f(gl.getUniformLocation(this.surfaceProg, "uLuminanceGain"), clusterSrf.luminanceGain);
        gl.uniform1f(gl.getUniformLocation(this.surfaceProg, "uGlassTintOpacity"), clusterSrf.glassTintOpacity);

        gl.drawArrays(gl.TRIANGLES, 0, 6);
        gl.bindVertexArray(null);
    }

    renderFrame(dt, editorState)
    {
        const { cssWidth, cssHeight } = this.syncCanvasSize();
        const reading = this.buildReadingForMode(editorState.mode, dt, editorState.authored);

        const t0 = performance.now();
        this.cluEncoder.encodeSurface(this.cluBuffer, this.typeface, reading, editorState.authored.config);
        this.cluBuffer.analyzeAndFilter(
            editorState.authored.config.clusterTheme,
            editorState.hiddenLayers,
            editorState.soloLayerId,
            editorState.layerOverrides
        );
        const encodeUs = (performance.now() - t0) * 1000.0;
        this.cpuEncodeUs = this.cpuEncodeUs * 0.88 + encodeUs * 0.12;

        if (editorState.dimension === "2D")
        {
            const dr  = this.compute2DDisplayRect(cssWidth, cssHeight);
            const dpr = Math.min(window.devicePixelRatio || 1, 2);
            const neededScale = Math.ceil((dr.scalePx || 1.0) * dpr * (this.renderScalePct / 100.0));
            this.ensureClusterFboScale(Math.max(this.hiDpiScale, neededScale));
        }
        else
        {
            this.ensureClusterFboScale(this.hiDpiScale);
        }

        this.renderClusterFbo(reading.elapsedSeconds);

        if (editorState.dimension === "3D")
            this.render3DViewport(editorState.mode, reading);
        else
            this.render2DViewport(cssWidth, cssHeight);

        return { reading, cssWidth, cssHeight };
    }
}
