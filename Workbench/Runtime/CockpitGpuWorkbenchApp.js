/*============================================================================================================================================
                                                COCKPITGPUWORKBENCHAPP.JS
============================================================================================================================================*/
// 🧩 WebGL2 GPU Vehicle Instrumentation Workbench orchestrating 4 persistent FBOs, instanced SDF/MSDF shaders & 3D AR ControlVehicle cockpit

import { InstrumentPrimitiveVertexGlsl, InstrumentPrimitiveFragmentGlsl } from "../Shaders/InstrumentPrimitiveShaders.js";
import { WorldGeometryVertexGlsl, WorldGeometryFragmentGlsl, CockpitSurfaceVertexGlsl, CockpitSurfaceFragmentGlsl } from "../Shaders/CockpitWorldShaders.js";
import { CockpitFontPresets, InstrumentPrimitiveBuffer, ProceduralTypefaceSheet } from "./ProceduralTypefaceBuilder.js";
import { WindshieldOpticalHudEncoder, HudTouchCommand } from "../Units/WindshieldOpticalHudEncoder.js";
import { InstrumentClusterEncoder } from "../Units/InstrumentClusterEncoder.js";
import { CenterConsoleHmiEncoder, HmiCommand } from "../Units/CenterConsoleHmiEncoder.js";
import { DashboardWidgetOverlayEncoder, WidgetLayoutMode, DashboardPopupKind } from "../Units/DashboardWidgetOverlayEncoder.js";
import { AxleMounts, loadControlVehicleGeometry } from "./VehicleGeometryLoader.js";
import { ControlVehicleSurfaces, DriverEyeLocal, buildWorldSurfaceDescriptors, intersectRayWithCockpitSurfaces, VehicleDynamicsSimulator } from "./VehicleDynamicsSimulator.js";
import { VehicleStudioShowcase } from "./VehicleStudioShowcase.js";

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

function mat4Invert(m)
{
    const inv = new Float32Array(16);
    inv[0] = m[5]  * m[10] * m[15] - m[5]  * m[11] * m[14] - m[9]  * m[6]  * m[15] + m[9]  * m[7]  * m[14] + m[13] * m[6]  * m[11] - m[13] * m[7]  * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4]  * m[11] * m[14] + m[8]  * m[6]  * m[15] - m[8]  * m[7]  * m[14] - m[12] * m[6]  * m[11] + m[12] * m[7]  * m[10];
    inv[8] = m[4]  * m[9]  * m[15] - m[4]  * m[11] * m[13] - m[8]  * m[5]  * m[15] + m[8]  * m[7]  * m[13] + m[12] * m[5]  * m[11] - m[12] * m[7]  * m[9];
    inv[12]= -m[4] * m[9]  * m[14] + m[4]  * m[10] * m[13] + m[8]  * m[5]  * m[14] - m[8]  * m[6]  * m[13] - m[12] * m[5]  * m[10] + m[12] * m[6]  * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1]  * m[11] * m[14] + m[9]  * m[2]  * m[15] - m[9]  * m[3]  * m[14] - m[13] * m[2]  * m[11] + m[13] * m[3]  * m[10];
    inv[5] = m[0]  * m[10] * m[15] - m[0]  * m[11] * m[14] - m[8]  * m[2]  * m[15] + m[8]  * m[3]  * m[14] + m[12] * m[2]  * m[11] - m[12] * m[3]  * m[10];
    inv[9] = -m[0] * m[9]  * m[15] + m[0]  * m[11] * m[13] + m[8]  * m[1]  * m[15] - m[8]  * m[3]  * m[13] - m[12] * m[1]  * m[11] + m[12] * m[3]  * m[9];
    inv[13]= m[0]  * m[9]  * m[14] - m[0]  * m[10] * m[13] - m[8]  * m[1]  * m[14] + m[8]  * m[2]  * m[13] + m[12] * m[1]  * m[10] - m[12] * m[2]  * m[9];
    inv[2] = m[1]  * m[6]  * m[15] - m[1]  * m[7]  * m[14] - m[5]  * m[2]  * m[15] + m[5]  * m[3]  * m[14] + m[13] * m[2]  * m[7]  - m[13] * m[3]  * m[6];
    inv[6] = -m[0] * m[6]  * m[15] + m[0]  * m[7]  * m[14] + m[4]  * m[2]  * m[15] - m[4]  * m[3]  * m[14] - m[12] * m[2]  * m[7]  + m[12] * m[3]  * m[6];
    inv[10]= m[0]  * m[5]  * m[15] - m[0]  * m[7]  * m[13] - m[4]  * m[1]  * m[15] + m[4]  * m[3]  * m[13] + m[12] * m[1]  * m[7]  - m[12] * m[3]  * m[5];
    inv[14]= -m[0] * m[5]  * m[14] + m[0]  * m[6]  * m[13] + m[4]  * m[1]  * m[14] - m[4]  * m[2]  * m[13] - m[12] * m[1]  * m[6]  + m[12] * m[2]  * m[5];
    inv[3] = -m[1] * m[6]  * m[11] + m[1]  * m[7]  * m[10] + m[5]  * m[2]  * m[11] - m[5]  * m[3]  * m[10] - m[9]  * m[2]  * m[7]  + m[9]  * m[3]  * m[6];
    inv[7] = m[0]  * m[6]  * m[11] - m[0]  * m[7]  * m[10] - m[4]  * m[2]  * m[11] + m[4]  * m[3]  * m[10] + m[8]  * m[2]  * m[7]  - m[8]  * m[3]  * m[6];
    inv[11]= -m[0] * m[5]  * m[11] + m[0]  * m[7]  * m[9]  + m[4]  * m[1]  * m[11] - m[4]  * m[3]  * m[9]  - m[8]  * m[1]  * m[7]  + m[8]  * m[3]  * m[5];
    inv[15]= m[0]  * m[5]  * m[10] - m[0]  * m[6]  * m[9]  - m[4]  * m[1]  * m[10] + m[4]  * m[2]  * m[9]  + m[8]  * m[1]  * m[6]  - m[8]  * m[2]  * m[5];
    let det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (Math.abs(det) < 1e-12) return mat4Identity();
    det = 1.0 / det;
    for (let i = 0; i < 16; i++) inv[i] *= det;
    return inv;
}

function unprojectScreenRay(normX, normY, invViewProj)
{
    const unproj = (zNdc) => {
        const x = normX * 2.0 - 1.0;
        const y = 1.0 - normY * 2.0;
        const w = invViewProj[3] * x + invViewProj[7] * y + invViewProj[11] * zNdc + invViewProj[15];
        const iw = 1.0 / (Math.abs(w) > 1e-7 ? w : 1e-7);
        return [
            (invViewProj[0] * x + invViewProj[4] * y + invViewProj[8]  * zNdc + invViewProj[12]) * iw,
            (invViewProj[1] * x + invViewProj[5] * y + invViewProj[9]  * zNdc + invViewProj[13]) * iw,
            (invViewProj[2] * x + invViewProj[6] * y + invViewProj[10] * zNdc + invViewProj[14]) * iw,
        ];
    };
    const pNear = unproj(-1.0);
    const pFar  = unproj( 1.0);
    return {
        origin: pNear,
        dir: [pFar[0] - pNear[0], pFar[1] - pNear[1], pFar[2] - pNear[2]],
    };
}

//------------------------------------------------------------------------------------------------------------------------
//                                              WEBGL2 RESOURCE BUILDERS
//------------------------------------------------------------------------------------------------------------------------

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

function createRenderTarget(gl, logicalWidth, logicalHeight, withDepth = false, hiDpiScale = 1)
{
    const width  = logicalWidth * hiDpiScale;
    const height = logicalHeight * hiDpiScale;
    const useMip = !withDepth;

    const tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, width, height, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, useMip ? gl.LINEAR_MIPMAP_LINEAR : gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    if (useMip) applyAnisotropy(gl, 8);

    const fbo = gl.createFramebuffer();
    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0);

    if (withDepth)
    {
        const rbo = gl.createRenderbuffer();
        gl.bindRenderbuffer(gl.RENDERBUFFER, rbo);
        gl.renderbufferStorage(gl.RENDERBUFFER, gl.DEPTH_COMPONENT16, width, height);
        gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.RENDERBUFFER, rbo);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    return { fbo, tex, width, height, logicalWidth, logicalHeight, useMip };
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

const StudioBlitVs = `#version 300 es
precision highp float;
uniform vec4 uRectNdc;
out vec2 vUv;
void main() {
    const vec2 kC[6] = vec2[6](vec2(0,0), vec2(1,0), vec2(1,1), vec2(0,0), vec2(1,1), vec2(0,1));
    vec2 c = kC[gl_VertexID % 6];
    vUv = c;
    gl_Position = vec4(mix(uRectNdc.xy, uRectNdc.zw, c), 0.0, 1.0);
}`;

const StudioBlitFs = `#version 300 es
precision highp float;
in vec2 vUv;
uniform sampler2D uTex;
uniform vec3 uBackdrop;
out vec4 oCol;
void main() {
    vec4 t = texture(uTex, vUv);
    vec2 e = min(vUv, 1.0 - vUv);
    float border = smoothstep(0.008, 0.004, min(e.x, e.y));
    vec3 rgb = uBackdrop * (1.0 - t.a) + t.rgb + vec3(0.14, 0.24, 0.22) * border;
    oCol = vec4(rgb, 1.0);
}`;

//------------------------------------------------------------------------------------------------------------------------
//                                              MAIN WORKBENCH APPLICATION
//------------------------------------------------------------------------------------------------------------------------

class CockpitGpuWorkbench
{
    constructor()
    {
        this.canvas = document.getElementById("GpuViewportCanvas");
        this.gl = this.canvas.getContext("webgl2", { antialias: true, alpha: false, powerPreference: "high-performance" });
        if (!this.gl) throw new Error("WebGL2 required");

        this.typeface      = new ProceduralTypefaceSheet();
        this.hmiTypeface   = new ProceduralTypefaceSheet();
        this.hudEncoder    = new WindshieldOpticalHudEncoder();
        this.cluEncoder    = new InstrumentClusterEncoder();
        this.hmiEncoder    = new CenterConsoleHmiEncoder();
        this.widgetEncoder = new DashboardWidgetOverlayEncoder();
        this.simulator     = new VehicleDynamicsSimulator();

        this.hudBuffer    = new InstrumentPrimitiveBuffer(1024);
        this.cluBuffer    = new InstrumentPrimitiveBuffer(1024);
        this.hmiBuffer    = new InstrumentPrimitiveBuffer(4096);
        this.widgetBuffer = new InstrumentPrimitiveBuffer(2048);
        this.hudBuffer.configureSurface(1024, 512);
        this.cluBuffer.configureSurface(1280, 480);
        this.hmiBuffer.configureSurface(1280, 720);
        this.widgetBuffer.configureSurface(1280, 720);

        this.optionsDrawerOpen  = true;
        this.uploadedFontRev    = -1;
        this.customFontRegistry = [];
        this.applyFontToShell   = false;

        this.config = {
            clusterTheme: 2,
            activePage: 5, // Launch into 12-Icon Android Automotive Squircle App Launcher!
            driveProfile: 1,
            widgetLayout: WidgetLayoutMode.EvDynamicsCards,
            popupLifetimeSec: 3.5,
            driverCabinCelsius: 20.5,
            passengerCabinCelsius: 21.5,
            blowerFanLevel: 4,
            driverSeatHeatLevel: 2,
            passengerSeatHeatLevel: 1,
            windshieldHudEnabled: true,
            hudBrightness: 1.15,
            stabilityControlEnabled: true,
            tractionControlEnabled: true,
            activeAeroEnabled: true,
            mediaPlaying: true,
            mediaTrackIndex: 0,
            cabinBalanceX: 0.0,
            cabinFadeY: -0.1,
            navigationZoom: 1.0,
            hoveredCommand: HmiCommand.None,
            hoveredHudCommand: HudTouchCommand.None,

            // Augmented-Reality Windshield Scenarios
            roadCarpetEnabled: true,
            fuelStationRouteActive: true, // Active on launch so user sees curved road carpet into 3D Fuel Oasis!
            scenarioLeadCar: true,        // Active on launch so user sees "75M AHEAD | VEHICLE" target lock!
            scenarioOncoming: false,
            scenarioAnimal: false,
            forceOutOfFuel: false,
        };
        CenterConsoleHmiEncoder.ensureAppConfigDefaults(this.config);

        this.cameraMode   = 0;
        this.lookYawOff   = 0.0;
        this.lookPitchOff = 0.0;
        this.orbitYaw     = 0.58;
        this.orbitPitch   = 0.24;
        this.dragging     = false;
        this.lastMouse    = [0, 0];
        this.curInvVP     = mat4Identity();
        this.worldSurfaces= [];
        this.studioHmiRect    = { x0: 0, y0: 0, x1: 1, y1: 1 };
        this.studioHudRect    = { x0: 0, y0: 0, x1: 1, y1: 1 };
        this.studioWidgetRect = { x0: 0, y0: 0, x1: 1, y1: 1 };
        this.tablet2DRect     = { x0: 0, y0: 0, x1: 1, y1: 1 };

        this.fpsAccum    = 0;
        this.frameCount  = 0;
        this.cpuEncodeUs = 0.0;
        this.lastTimeMs  = performance.now();
    }

    async initialize()
    {
        const gl = this.gl;

        this.primProg    = compileProgram(gl, InstrumentPrimitiveVertexGlsl, InstrumentPrimitiveFragmentGlsl);
        this.worldProg   = compileProgram(gl, WorldGeometryVertexGlsl, WorldGeometryFragmentGlsl);
        this.surfaceProg = compileProgram(gl, CockpitSurfaceVertexGlsl, CockpitSurfaceFragmentGlsl);
        this.blitProg    = compileProgram(gl, StudioBlitVs, StudioBlitFs);

        this.auxRearFbo    = createRenderTarget(gl, 512, 288, true, 1);
        this.vehicleStudio = new VehicleStudioShowcase(gl, 1024, 576);
        this.hudFbo        = createRenderTarget(gl, 1024, 512, false, 2);
        this.cluFbo        = createRenderTarget(gl, 1280, 480, false, 2);
        this.hmiFbo        = createRenderTarget(gl, 1280, 720, false, 2);
        this.widgetFbo     = createRenderTarget(gl, 1280, 720, false, 2);

        this.typefaceTex = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, this.typefaceTex);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
        this.syncTypefaceTexture();

        this.hmiTypefaceTex = gl.createTexture();
        await Promise.all([
            this.hmiTypeface.activatePreset("dm-sans-light"),
            this.vehicleStudio.initialize(),
        ]);
        gl.bindTexture(gl.TEXTURE_2D, this.hmiTypefaceTex);
        gl.texImage2D(
            gl.TEXTURE_2D, 0, gl.RGBA8,
            this.hmiTypeface.activeWidthPx, this.hmiTypeface.activeHeightPx,
            0, gl.RGBA, gl.UNSIGNED_BYTE, this.hmiTypeface.rgba8Texels);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);

        this.waveformTex = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, this.waveformTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, 64, 4, 0, gl.RGBA, gl.UNSIGNED_BYTE, this.hmiEncoder.waveformRgba8);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);

        this.primVao = gl.createVertexArray();
        this.primVbo = gl.createBuffer();
        gl.bindVertexArray(this.primVao);
        gl.bindBuffer(gl.ARRAY_BUFFER, this.primVbo);
        gl.bufferData(gl.ARRAY_BUFFER, 4096 * 96, gl.DYNAMIC_DRAW);
        for (let loc = 0; loc < 6; loc++)
        {
            gl.enableVertexAttribArray(loc);
            gl.vertexAttribPointer(loc, 4, gl.FLOAT, false, 96, loc * 16);
            gl.vertexAttribDivisor(loc, 1);
        }
        gl.bindVertexArray(null);
        this.emptyVao = gl.createVertexArray();

        const geom = await loadControlVehicleGeometry();
        this.meshes = {
            bodyOpaque:    createStaticMeshVao(gl, geom.bodyOpaque),
            bodyCanopy:    createStaticMeshVao(gl, geom.bodyCanopy),
            wheelLeft:     createStaticMeshVao(gl, geom.wheelLeft),
            wheelRight:    createStaticMeshVao(gl, geom.wheelRight),
            cockpit:       createStaticMeshVao(gl, geom.cockpitMesh),
            steeringWheel: createStaticMeshVao(gl, geom.steeringWheel),
            trackFloor:    createStaticMeshVao(gl, geom.trackFloor),
            trackGantries: createStaticMeshVao(gl, geom.trackGantries),
            fuelStation:   createStaticMeshVao(gl, geom.fuelStation),
            crossingStag:  createStaticMeshVao(gl, geom.crossingStag),
        };

        this.bindDomControls();
        this.handleResize();
        window.addEventListener("resize", () => this.handleResize());

        // Spawn 2 initial 1-5s transient popups on the physical 3D dashboard display on launch
        this.widgetEncoder.spawnPopup(DashboardPopupKind.FuelLowWarning, "Fuel Reserve Low", "6.2L Left  -  32 km Range  -  Oasis 168 m", 3.4);
        this.widgetEncoder.spawnPopup(DashboardPopupKind.CrewChatMessage, "Convoy Crew Chat", "Lead Car: Sector 2 clear, apex line open", 4.6);

        // Run power-on OS initialization & ECU self-check sequence on the 3D instrument cluster binnacle on launch
        this.cluEncoder.beginBootSequence();

        requestAnimationFrame(ts => this.tick(ts));
    }

    handleResize()
    {
        const dpr = Math.min(window.devicePixelRatio || 1, 2);
        const w   = Math.max(1, Math.floor(window.innerWidth * dpr));
        const h   = Math.max(1, Math.floor(window.innerHeight * dpr));
        if (this.canvas.width !== w || this.canvas.height !== h)
        {
            this.canvas.width  = w;
            this.canvas.height = h;
        }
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

    syncFontControls()
    {
        const selEl   = document.getElementById("CockpitFontSelect");
        const badgeEl = document.getElementById("ValCockpitFont");
        const shellBtn= document.getElementById("CockpitShellFontBtn");
        if (selEl)
        {
            const activeId = this.typeface.activeFontId;
            const presetHtml = CockpitFontPresets.map(f =>
                `<option value="${f.id}" ${f.id === activeId ? "selected" : ""}>${f.label}</option>`
            ).join("");
            const customHtml = this.customFontRegistry.map(f =>
                `<option value="${f.id}" ${f.id === activeId ? "selected" : ""}>File · ${f.label}</option>`
            ).join("");
            selEl.innerHTML = customHtml ? `${presetHtml}<optgroup label="Loaded Font Files">${customHtml}</optgroup>` : presetHtml;
        }
        if (badgeEl)
        {
            badgeEl.textContent = `${this.typeface.activeWidthPx}² · ${this.typeface.activeFontLabel}`;
        }
        if (shellBtn)
        {
            shellBtn.classList.toggle("active", this.applyFontToShell);
            const span = shellBtn.querySelector("span");
            if (span) span.textContent = this.applyFontToShell ? "UI Font: Custom" : "UI Font: Default";
        }
        if (this.applyFontToShell && this.typeface.customActive)
        {
            const preset = CockpitFontPresets.find(p => p.id === this.typeface.activeFontId);
            const custom = this.customFontRegistry.find(c => c.id === this.typeface.activeFontId);
            const family = custom ? `"${custom.family}"` : (preset ? preset.cssFamily : "");
            document.body.style.fontFamily = family ? `${family}, "DM Sans", sans-serif` : "";
        }
        else
        {
            document.body.style.fontFamily = "";
        }
    }

    toggleOptionsDrawer(forceState)
    {
        this.optionsDrawerOpen = (typeof forceState === "boolean") ? forceState : !this.optionsDrawerOpen;
        this.syncUiButtons();
    }

    toggleFuelDrainScenario()
    {
        if (this.simulator.reading.fuelLevel01 > 0.16)
        {
            this.simulator.reading.fuelLevel01 = 0.08;
            this.config.forceOutOfFuel = true;
            this.config.fuelStationRouteActive = true;
        }
        else
        {
            this.simulator.reading.fuelLevel01 = 0.88;
            this.config.forceOutOfFuel = false;
        }
        this.syncUiButtons();
    }

    bindDomControls()
    {
        document.querySelectorAll("[data-camera]").forEach(btn => {
            btn.addEventListener("click", () => {
                this.cameraMode   = Number(btn.dataset.camera);
                this.lookYawOff   = 0.0;
                this.lookPitchOff = 0.0;
                this.syncUiButtons();
            });
        });

        document.querySelectorAll("[data-cluster]").forEach(btn => {
            btn.addEventListener("click", () => {
                this.config.clusterTheme = Number(btn.dataset.cluster);
                this.cluEncoder.beginBootSequence();
                this.syncUiButtons();
            });
        });

        document.getElementById("BtnClusterBootCheck")?.addEventListener("click", () => {
            this.cluEncoder.beginBootSequence();
            this.syncUiButtons();
        });

        document.querySelectorAll("[data-hmipage]").forEach(btn => {
            btn.addEventListener("click", () => {
                this.config.activePage = Number(btn.dataset.hmipage);
                this.syncUiButtons();
            });
        });

        document.querySelectorAll("[data-widgetui]").forEach(btn => {
            btn.addEventListener("click", () => {
                this.config.widgetLayout = Number(btn.dataset.widgetui);
                this.syncUiButtons();
            });
        });

        document.querySelectorAll("[data-spawnpopup]").forEach(btn => {
            btn.addEventListener("click", () => {
                const kind = Number(btn.dataset.spawnpopup);
                if (this.config.widgetLayout === WidgetLayoutMode.Hidden)
                {
                    this.config.widgetLayout = WidgetLayoutMode.TransientPopupsOnly;
                }
                this.widgetEncoder.spawnPopup(kind, "", "", this.config.popupLifetimeSec);
                this.syncUiButtons();
            });
        });

        const popupSlider = document.getElementById("SliderPopupSec");
        const popupVal    = document.getElementById("ValPopupSec");
        popupSlider?.addEventListener("input", () => {
            const sec = Math.max(1.0, Math.min(5.0, parseFloat(popupSlider.value)));
            this.config.popupLifetimeSec = sec;
            if (popupVal) popupVal.textContent = `${sec.toFixed(1)} s`;
        });

        document.getElementById("BtnToggleOptionsDrawer")?.addEventListener("click", () => this.toggleOptionsDrawer());
        document.getElementById("BtnCloseOptionsDrawer")?.addEventListener("click", () => this.toggleOptionsDrawer(false));

        // AR Windshield HUD Interactive Scenario Buttons
        document.getElementById("BtnArFuelRoute")?.addEventListener("click", () => {
            this.config.fuelStationRouteActive = !this.config.fuelStationRouteActive;
            this.syncUiButtons();
        });
        document.getElementById("BtnArLeadCar")?.addEventListener("click", () => {
            this.config.scenarioLeadCar = !this.config.scenarioLeadCar;
            this.syncUiButtons();
        });
        document.getElementById("BtnArOncoming")?.addEventListener("click", () => {
            this.config.scenarioOncoming = !this.config.scenarioOncoming;
            this.syncUiButtons();
        });
        document.getElementById("BtnArLowFuel")?.addEventListener("click", () => {
            this.toggleFuelDrainScenario();
        });
        document.getElementById("BtnArAnimal")?.addEventListener("click", () => {
            this.config.scenarioAnimal = !this.config.scenarioAnimal;
            this.syncUiButtons();
        });
        document.getElementById("BtnArRoadCarpet")?.addEventListener("click", () => {
            this.config.roadCarpetEnabled = !this.config.roadCarpetEnabled;
            this.syncUiButtons();
        });

        document.getElementById("BtnAutoLap")?.addEventListener("click", () => {
            this.simulator.autoPilot = true;
            this.syncUiButtons();
        });
        document.getElementById("BtnManualDrive")?.addEventListener("click", () => {
            this.simulator.autoPilot = false;
            this.syncUiButtons();
        });

        const focalSlider = document.getElementById("SliderHudFocal");
        const focalVal    = document.getElementById("ValHudFocal");
        focalSlider?.addEventListener("input", () => {
            const d = parseFloat(focalSlider.value);
            const scale = 2.45 * (d / 2.40);
            ControlVehicleSurfaces[0].focalDistanceMeters = d;
            ControlVehicleSurfaces[0].virtualScale = scale;
            this.hudEncoder.focalDistM = d;
            this.hudEncoder.virtScale  = scale;
            if (focalVal) focalVal.textContent = `${d.toFixed(1)} m`;
        });

        const lumSlider = document.getElementById("SliderHudGain");
        const lumVal    = document.getElementById("ValHudGain");
        lumSlider?.addEventListener("input", () => {
            const g = parseFloat(lumSlider.value);
            this.config.hudBrightness = g;
            if (lumVal) lumVal.textContent = `${Math.round(g * 100)}%`;
        });

        document.getElementById("DockToggleHeader")?.addEventListener("click", () => {
            this.toggleOptionsDrawer();
        });

        const fontSelectEl = document.getElementById("CockpitFontSelect");
        const loadFontBtn  = document.getElementById("CockpitLoadFontBtn");
        const shellFontBtn = document.getElementById("CockpitShellFontBtn");
        const fontFileEl   = document.getElementById("CockpitFontFileInput");

        this.syncFontControls();

        fontSelectEl?.addEventListener("change", async e => {
            const val = e.target.value;
            const custom = this.customFontRegistry.find(c => c.id === val);
            if (custom)
                this.typeface.bakeFromCanvasFont(`"${custom.family}"`, "400", custom.label, custom.id);
            else
                await this.typeface.activatePreset(val);
            this.syncTypefaceTexture();
            this.syncFontControls();
        });

        loadFontBtn?.addEventListener("click", () => fontFileEl?.click());
        shellFontBtn?.addEventListener("click", () => {
            this.applyFontToShell = !this.applyFontToShell;
            this.syncFontControls();
        });

        fontFileEl?.addEventListener("change", async e => {
            const f = e.target.files && e.target.files[0];
            e.target.value = "";
            if (!f) return;
            try
            {
                const loaded = await this.typeface.loadCustomFontFile(f);
                this.customFontRegistry.push({
                    id: this.typeface.activeFontId,
                    family: loaded.familyName,
                    label: loaded.displayLabel,
                });
                this.syncTypefaceTexture();
                this.syncFontControls();
            }
            catch (err)
            {
                console.error("[CockpitWorkbench] Custom font load error:", err);
            }
        });

        window.addEventListener("keydown", e => {
            if (e.code === "Tab")
            {
                e.preventDefault();
                this.toggleOptionsDrawer();
                return;
            }
            if (this.config.activePage === 13)
            {
                if (e.key === "Enter")
                {
                    e.preventDefault();
                    CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.MessengerSendQuickMessage, this.config);
                    return;
                }
                if (e.key === "Backspace")
                {
                    e.preventDefault();
                    this.config.messengerDraftText = (this.config.messengerDraftText || "").slice(0, -1);
                    return;
                }
                if (e.key.length === 1 && !e.ctrlKey && !e.metaKey && !e.altKey)
                {
                    const cur = this.config.messengerDraftText || "";
                    if (cur.length < 52)
                        this.config.messengerDraftText = cur + e.key;
                    return;
                }
            }
            if (this.config.activePage === 9)
            {
                if (e.code === "KeyA" || e.code === "ArrowLeft")
                {
                    CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.ArcadeSteerLeft, this.config);
                    return;
                }
                if (e.code === "KeyD" || e.code === "ArrowRight")
                {
                    CenterConsoleHmiEncoder.applyTouchResult(HmiCommand.ArcadeSteerRight, this.config);
                    return;
                }
                if (e.code === "Space")
                {
                    e.preventDefault();
                    CenterConsoleHmiEncoder.applyTouchResult(
                        this.config.arcadeRoundOver ? HmiCommand.ArcadePlayAgain : HmiCommand.ArcadeTriggerBoost,
                        this.config);
                    return;
                }
            }
            this.simulator.keys.add(e.code);
            if (["KeyW", "KeyA", "KeyS", "KeyD", "ArrowUp", "ArrowDown", "ArrowLeft", "ArrowRight"].includes(e.code))
            {
                if (this.simulator.autoPilot)
                {
                    this.simulator.autoPilot = false;
                    this.syncUiButtons();
                }
            }
            if (e.code === "Digit1") { this.config.clusterTheme = 0; this.cluEncoder.beginBootSequence(); this.syncUiButtons(); }
            if (e.code === "Digit2") { this.config.clusterTheme = 1; this.cluEncoder.beginBootSequence(); this.syncUiButtons(); }
            if (e.code === "Digit3") { this.config.clusterTheme = 2; this.cluEncoder.beginBootSequence(); this.syncUiButtons(); }
            if (e.code === "Digit4") { this.config.clusterTheme = 3; this.cluEncoder.beginBootSequence(); this.syncUiButtons(); }
            if (e.code === "Digit5") { this.config.clusterTheme = 4; this.cluEncoder.beginBootSequence(); this.syncUiButtons(); }
            if (e.code === "KeyI")   { this.cluEncoder.beginBootSequence(); this.syncUiButtons(); }
            if (e.code === "KeyU")   { this.config.widgetLayout = (this.config.widgetLayout + 1) % 8; this.syncUiButtons(); }
            if (e.code === "KeyF")   { this.config.fuelStationRouteActive = !this.config.fuelStationRouteActive; this.syncUiButtons(); }
            if (e.code === "KeyL")   { this.config.scenarioLeadCar = !this.config.scenarioLeadCar; this.syncUiButtons(); }
            if (e.code === "KeyO")   { this.config.scenarioOncoming = !this.config.scenarioOncoming; this.syncUiButtons(); }
            if (e.code === "KeyE")   { this.toggleFuelDrainScenario(); }
            if (e.code === "KeyX")   { this.config.scenarioAnimal = !this.config.scenarioAnimal; this.syncUiButtons(); }
        });
        window.addEventListener("keyup", e => this.simulator.keys.delete(e.code));

        // Direct 3D / 2D Interactive Surface Ray-Casting (BOTH Center HMI & Collimated Windshield HUD!)
        const resolvePointerHit = (clientX, clientY) => {
            const rect = this.canvas.getBoundingClientRect();
            const nx   = (clientX - rect.left) / Math.max(1, rect.width);
            const ny   = (clientY - rect.top) / Math.max(1, rect.height);

            if (this.cameraMode === 6)
            {
                const rt = this.tablet2DRect;
                if (nx >= rt.x0 && nx <= rt.x1 && ny >= rt.y0 && ny <= rt.y1)
                    return { slot: "centerConsoleHmi", u: (nx - rt.x0) / (rt.x1 - rt.x0), v: (ny - rt.y0) / (rt.y1 - rt.y0) };
                return null;
            }
            if (this.cameraMode === 4)
            {
                const rd = this.studioWidgetRect;
                if (nx >= rd.x0 && nx <= rd.x1 && ny >= rd.y0 && ny <= rd.y1)
                    return { slot: "dashboardWidgets", u: (nx - rd.x0) / (rd.x1 - rd.x0), v: (ny - rd.y0) / (rd.y1 - rd.y0) };
                const rh = this.studioHmiRect;
                if (nx >= rh.x0 && nx <= rh.x1 && ny >= rh.y0 && ny <= rh.y1)
                    return { slot: "centerConsoleHmi", u: (nx - rh.x0) / (rh.x1 - rh.x0), v: (ny - rh.y0) / (rh.y1 - rh.y0) };
                const rw = this.studioHudRect;
                if (nx >= rw.x0 && nx <= rw.x1 && ny >= rw.y0 && ny <= rw.y1)
                    return { slot: "windshieldHud", u: (nx - rw.x0) / (rw.x1 - rw.x0), v: (ny - rw.y0) / (rw.y1 - rw.y0) };
                return null;
            }
            const ray = unprojectScreenRay(nx, ny, this.curInvVP);
            return intersectRayWithCockpitSurfaces(ray.origin, ray.dir, this.worldSurfaces);
        };

        this.canvas.addEventListener("pointerdown", e => {
            const surfHit = resolvePointerHit(e.clientX, e.clientY);
            if (surfHit?.slot === "dashboardWidgets")
            {
                const wHit = this.widgetEncoder.evaluateSurfaceTouch(surfHit.u, surfHit.v);
                if (wHit.dismissedPopupIdx >= 0)
                {
                    this.widgetEncoder.dismissPopupAt(wHit.dismissedPopupIdx);
                    this.syncUiButtons();
                    return;
                }
                if (wHit.layoutChanged)
                {
                    if (wHit.selectedLayout === -2)
                        this.config.widgetLayout = (this.config.widgetLayout + 1) % 6;
                    else
                        this.config.widgetLayout = wHit.selectedLayout;
                    this.syncUiButtons();
                    return;
                }
            }
            else if (surfHit?.slot === "centerConsoleHmi")
            {
                const hit = this.hmiEncoder.resolveTouch(surfHit.u, surfHit.v);
                if (hit.command !== HmiCommand.None)
                {
                    const prevTheme = this.config.clusterTheme;
                    CenterConsoleHmiEncoder.applyTouchResult(hit, this.config);
                    if (this.config.clusterTheme !== prevTheme)
                        this.cluEncoder.beginBootSequence();
                    this.syncUiButtons();
                    return;
                }
            }
            else if (surfHit?.slot === "windshieldHud")
            {
                const hudCmd = this.hudEncoder.resolveTouch(surfHit.u, surfHit.v);
                if (hudCmd !== HudTouchCommand.None)
                {
                    WindshieldOpticalHudEncoder.applyTouchCommand(hudCmd, this.config, this.simulator.reading);
                    this.syncUiButtons();
                    return;
                }
            }
            this.dragging  = true;
            this.lastMouse = [e.clientX, e.clientY];
        });

        window.addEventListener("pointermove", e => {
            const surfHit = resolvePointerHit(e.clientX, e.clientY);
            this.config.hoveredCommand    = HmiCommand.None;
            this.config.hoveredHudCommand = HudTouchCommand.None;
            let widgetInteractive = false;

            if (surfHit?.slot === "dashboardWidgets")
            {
                const wHit = this.widgetEncoder.evaluateSurfaceTouch(surfHit.u, surfHit.v);
                widgetInteractive = wHit.layoutChanged || (wHit.dismissedPopupIdx >= 0);
            }
            else if (surfHit?.slot === "centerConsoleHmi")
            {
                const hit = this.hmiEncoder.resolveTouch(surfHit.u, surfHit.v);
                this.config.hoveredCommand = hit.command;
                if ((e.buttons & 1) !== 0 && (
                    hit.command === HmiCommand.SliderRideHeightScrub ||
                    hit.command === HmiCommand.SliderDamperScrub ||
                    hit.command === HmiCommand.SliderSeatReclineScrub ||
                    hit.command === HmiCommand.SliderSeatSlideScrub ||
                    hit.command === HmiCommand.SliderMediaProgressScrub ||
                    hit.command === HmiCommand.SoundstagePadTouch ||
                    hit.command === HmiCommand.MessengerChatScrollbarScrub ||
                    hit.command === HmiCommand.MessengerThreadScrollbarScrub))
                {
                    CenterConsoleHmiEncoder.applyTouchResult(hit, this.config);
                    return;
                }
            }
            else if (surfHit?.slot === "windshieldHud")
            {
                this.config.hoveredHudCommand = this.hudEncoder.resolveTouch(surfHit.u, surfHit.v);
            }

            const interactive = (this.config.hoveredCommand !== HmiCommand.None) ||
                                (this.config.hoveredHudCommand !== HudTouchCommand.None) ||
                                widgetInteractive;
            this.canvas.classList.toggle("interactive-touch", interactive);

            if (this.dragging)
            {
                const dx = e.clientX - this.lastMouse[0];
                const dy = e.clientY - this.lastMouse[1];
                this.lastMouse = [e.clientX, e.clientY];
                if (this.cameraMode === 3)
                {
                    this.orbitYaw  -= dx * 0.006;
                    this.orbitPitch = Math.max(0.05, Math.min(1.15, this.orbitPitch + dy * 0.005));
                }
                else if (this.cameraMode < 3 || this.cameraMode === 5)
                {
                    this.lookYawOff   = Math.max(-0.85, Math.min(0.85, this.lookYawOff - dx * 0.0035));
                    this.lookPitchOff = Math.max(-0.45, Math.min(0.45, this.lookPitchOff - dy * 0.0035));
                }
            }
        });

        window.addEventListener("pointerup", () => { this.dragging = false; });
        this.canvas.addEventListener("wheel", e => {
            const surfHit = resolvePointerHit(e.clientX, e.clientY);
            if (surfHit?.slot === "centerConsoleHmi" &&
                CenterConsoleHmiEncoder.applyScrollDelta(surfHit.u, surfHit.v, e.deltaY * 0.75, this.config))
            {
                e.preventDefault();
            }
        }, { passive: false });
        this.syncUiButtons();
    }

    syncUiButtons()
    {
        document.querySelectorAll("[data-camera]").forEach(b => b.classList.toggle("active", Number(b.dataset.camera) === this.cameraMode));
        document.querySelectorAll("[data-cluster]").forEach(b => b.classList.toggle("active", Number(b.dataset.cluster) === this.config.clusterTheme));
        document.querySelectorAll("[data-hmipage]").forEach(b => b.classList.toggle("active", Number(b.dataset.hmipage) === this.config.activePage));
        document.querySelectorAll("[data-widgetui]").forEach(b => b.classList.toggle("active", Number(b.dataset.widgetui) === this.config.widgetLayout));
        document.getElementById("BtnAutoLap")?.classList.toggle("active", this.simulator.autoPilot);
        document.getElementById("BtnManualDrive")?.classList.toggle("active", !this.simulator.autoPilot);

        const dock       = document.getElementById("InspectorDock");
        const toggleBtn  = document.getElementById("BtnToggleOptionsDrawer");
        const stateBadge = document.getElementById("OptionsStateBadge");
        dock?.classList.toggle("drawer-closed", !this.optionsDrawerOpen);
        toggleBtn?.classList.toggle("closed", !this.optionsDrawerOpen);
        if (stateBadge) stateBadge.textContent = this.optionsDrawerOpen ? "OPEN" : "CLOSED";

        const activePopupsEl = document.getElementById("ValActivePopups");
        if (activePopupsEl)
        {
            const cnt = this.widgetEncoder.activePopups.length;
            activePopupsEl.textContent = cnt > 0 ? `${cnt} Active` : "1–5s → Destroyed";
        }

        document.getElementById("BtnArFuelRoute")?.classList.toggle("active", this.config.fuelStationRouteActive);
        document.getElementById("BtnArLeadCar")?.classList.toggle("active", this.config.scenarioLeadCar);
        document.getElementById("BtnArRoadCarpet")?.classList.toggle("active", this.config.roadCarpetEnabled);
        document.getElementById("BtnArOncoming")?.classList.toggle("danger-active", this.config.scenarioOncoming || this.simulator.reading.arHud.oncomingThreatActive);
        document.getElementById("BtnArLowFuel")?.classList.toggle("warn-active", this.simulator.reading.fuelLevel01 <= 0.16);
        document.getElementById("BtnArAnimal")?.classList.toggle("warn-active", this.config.scenarioAnimal);

        const bootBtn = document.getElementById("BtnClusterBootCheck");
        const bootLbl = document.getElementById("LblClusterBootCheck");
        const booting = this.cluEncoder.isBootActive();
        bootBtn?.classList.toggle("active", booting);
        if (bootLbl)
        {
            const pct   = Math.round(this.cluEncoder.getBootProgress01() * 100);
            const phase = this.cluEncoder.getActiveBootPhase();
            bootLbl.textContent = booting
                ? ((phase === 1) ? `Black-Screen OS Startup · ${pct}%` : `Loading Cluster & Sweep · ${pct}%`)
                : "Ignition · Bespoke OS Startup (Key: I)";
        }
    }

    renderInstrumentFbo(targetFbo, primitiveBuffer, clearAlpha, useLockedHmiFont = false, auxTexOverride = null)
    {
        const gl = this.gl;
        gl.bindFramebuffer(gl.FRAMEBUFFER, targetFbo.fbo);
        gl.viewport(0, 0, targetFbo.width, targetFbo.height);
        gl.disable(gl.DEPTH_TEST);
        gl.disable(gl.CULL_FACE);
        gl.enable(gl.BLEND);
        gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
        gl.clearColor(0.0, 0.0, 0.0, clearAlpha);
        gl.clear(gl.COLOR_BUFFER_BIT);

        if (primitiveBuffer.count > 0)
        {
            if (!useLockedHmiFont)
                this.syncTypefaceTexture();
            const fontTex   = useLockedHmiFont ? this.hmiTypefaceTex : this.typefaceTex;
            const distRange = useLockedHmiFont
                ? (this.hmiTypeface.activeDistRangePx || ProceduralTypefaceSheet.DistanceRangePx)
                : (this.typeface.activeDistRangePx || ProceduralTypefaceSheet.DistanceRangePx);

            gl.useProgram(this.primProg);
            gl.uniform2f(gl.getUniformLocation(this.primProg, "uSurfaceSizePx"), targetFbo.logicalWidth, targetFbo.logicalHeight);
            gl.uniform1f(gl.getUniformLocation(this.primProg, "uElapsedSeconds"), this.simulator.reading.elapsedSeconds);
            gl.uniform1f(gl.getUniformLocation(this.primProg, "uDistanceRangePx"), distRange);

            gl.activeTexture(gl.TEXTURE0);
            gl.bindTexture(gl.TEXTURE_2D, fontTex);
            gl.uniform1i(gl.getUniformLocation(this.primProg, "uTypefaceSheet"), 0);

            gl.activeTexture(gl.TEXTURE1);
            gl.bindTexture(gl.TEXTURE_2D, this.waveformTex);
            gl.uniform1i(gl.getUniformLocation(this.primProg, "uWaveformStrip"), 1);

            gl.activeTexture(gl.TEXTURE2);
            gl.bindTexture(gl.TEXTURE_2D, auxTexOverride || this.auxRearFbo.tex);
            gl.uniform1i(gl.getUniformLocation(this.primProg, "uAuxCameraFeed"), 2);

            gl.bindVertexArray(this.primVao);
            gl.bindBuffer(gl.ARRAY_BUFFER, this.primVbo);
            gl.bufferSubData(gl.ARRAY_BUFFER, 0, primitiveBuffer.activeSubarray());
            gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, primitiveBuffer.count);
            gl.bindVertexArray(null);
        }

        if (targetFbo.useMip)
        {
            gl.bindTexture(gl.TEXTURE_2D, targetFbo.tex);
            gl.generateMipmap(gl.TEXTURE_2D);
        }
    }


    drawTrafficVehicle(uModelLoc, pos, yawRad)
    {
        const gl   = this.gl;
        const base = mat4Multiply(mat4Translate(pos[0], pos[1], pos[2]), mat4RotateZ(yawRad));
        gl.uniformMatrix4fv(uModelLoc, false, base);
        gl.bindVertexArray(this.meshes.bodyOpaque.vao);
        gl.drawArrays(gl.TRIANGLES, 0, this.meshes.bodyOpaque.vertexCount);
        gl.bindVertexArray(this.meshes.bodyCanopy.vao);
        gl.drawArrays(gl.TRIANGLES, 0, this.meshes.bodyCanopy.vertexCount);

        for (const axle of AxleMounts)
        {
            let wm = mat4Multiply(base, mat4Translate(axle.mount[0], axle.mount[1], axle.mount[2]));
            wm = mat4Multiply(wm, mat4RotateY(this.simulator.wheelSpin));
            gl.uniformMatrix4fv(uModelLoc, false, wm);
            const mesh = axle.mirror ? this.meshes.wheelRight : this.meshes.wheelLeft;
            gl.bindVertexArray(mesh.vao);
            gl.drawArrays(gl.TRIANGLES, 0, mesh.vertexCount);
        }
    }

    renderWorldScene(viewProj, cameraPos, interiorView)
    {
        const gl  = this.gl;
        const sim = this.simulator;
        const ent = sim.worldEntities;
        const vehModel = mat4Multiply(mat4Translate(sim.posX, sim.posY, 0.0), mat4RotateZ(sim.yaw));

        gl.enable(gl.DEPTH_TEST);
        gl.disable(gl.BLEND);
        gl.useProgram(this.worldProg);
        gl.uniformMatrix4fv(gl.getUniformLocation(this.worldProg, "uViewProj"), false, viewProj);
        gl.uniform3fv(gl.getUniformLocation(this.worldProg, "uCameraWorldPos"), cameraPos);

        const uModelLoc = gl.getUniformLocation(this.worldProg, "uModel");
        const uFloorLoc = gl.getUniformLocation(this.worldProg, "uIsTrackFloor");

        // 1. Endless Track Floor & Gantries
        const snapX = Math.floor(sim.posX / 40.0) * 40.0;
        gl.uniform1i(uFloorLoc, 1);
        gl.uniformMatrix4fv(uModelLoc, false, mat4Translate(snapX, 0.0, 0.0));
        gl.bindVertexArray(this.meshes.trackFloor.vao);
        gl.drawArrays(gl.TRIANGLES, 0, this.meshes.trackFloor.vertexCount);

        gl.uniform1i(uFloorLoc, 0);
        gl.uniformMatrix4fv(uModelLoc, false, mat4Translate(snapX, 0.0, 0.0));
        gl.bindVertexArray(this.meshes.trackGantries.vao);
        gl.drawArrays(gl.TRIANGLES, 0, this.meshes.trackGantries.vertexCount);

        // 2. Roadside 3D Fuel Station Oasis (aligned with AR Fuel Station Exit Carpet!)
        gl.uniformMatrix4fv(uModelLoc, false, mat4Translate(ent.fuelStationPos[0], ent.fuelStationPos[1], 0.0));
        gl.bindVertexArray(this.meshes.fuelStation.vao);
        gl.drawArrays(gl.TRIANGLES, 0, this.meshes.fuelStation.vertexCount);

        // 3. 3D Lead Vehicle ahead in lane (aligned with "75M AHEAD | VEHICLE" AR Target Lock!)
        if (sim.reading.arHud.leadVehicleDetected)
        {
            this.drawTrafficVehicle(uModelLoc, ent.leadCarPos, 0.0);
        }

        // 4. 3D Oncoming Vehicle in opposing left lane (aligned with "ONCOMING LANE!" AR Collision Diamond!)
        if (ent.oncomingActive)
        {
            this.drawTrafficVehicle(uModelLoc, ent.oncomingCarPos, Math.PI);
        }

        // 5. 3D Bounding Crossing Stag (aligned with "ANIMAL CROSSING" Bio-LiDAR Thermal Tracker!)
        if (ent.stagActive)
        {
            const stagM = mat4Multiply(
                mat4Translate(ent.stagPos[0], ent.stagPos[1], ent.stagPos[2]),
                mat4RotateZ(Math.PI) // Facing right (-Y) across the road
            );
            gl.uniformMatrix4fv(uModelLoc, false, stagM);
            gl.bindVertexArray(this.meshes.crossingStag.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.crossingStag.vertexCount);
        }

        // 6. Ego ControlVehicle Body + Cockpit Interior + Rotating Steering Wheel + 4 Wheels
        gl.uniformMatrix4fv(uModelLoc, false, vehModel);
        gl.bindVertexArray(this.meshes.bodyOpaque.vao);
        gl.drawArrays(gl.TRIANGLES, 0, this.meshes.bodyOpaque.vertexCount);

        gl.bindVertexArray(this.meshes.cockpit.vao);
        gl.drawArrays(gl.TRIANGLES, 0, this.meshes.cockpit.vertexCount);

        if (!interiorView)
        {
            gl.bindVertexArray(this.meshes.bodyCanopy.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.bodyCanopy.vertexCount);
        }

        const steerAngle = sim.reading.steeringNormalized * 3.6;
        let swModel = mat4Multiply(vehModel, mat4Translate(0.41, 0.34, 1.02));
        swModel = mat4Multiply(swModel, mat4RotateY(-18.0 * Math.PI / 180.0));
        swModel = mat4Multiply(swModel, mat4RotateX(steerAngle));
        gl.uniformMatrix4fv(uModelLoc, false, swModel);
        gl.bindVertexArray(this.meshes.steeringWheel.vao);
        gl.drawArrays(gl.TRIANGLES, 0, this.meshes.steeringWheel.vertexCount);

        for (const axle of AxleMounts)
        {
            let wModel = mat4Multiply(vehModel, mat4Translate(axle.mount[0], axle.mount[1], axle.mount[2]));
            if (axle.front) wModel = mat4Multiply(wModel, mat4RotateZ(sim.reading.steeringNormalized * 0.42));
            wModel = mat4Multiply(wModel, mat4RotateY(sim.wheelSpin));
            gl.uniformMatrix4fv(uModelLoc, false, wModel);
            const mesh = axle.mirror ? this.meshes.wheelRight : this.meshes.wheelLeft;
            gl.bindVertexArray(mesh.vao);
            gl.drawArrays(gl.TRIANGLES, 0, mesh.vertexCount);
        }
        gl.bindVertexArray(null);
    }

    render3DCockpitDisplays(viewProj, cameraPos)
    {
        const gl = this.gl;
        gl.useProgram(this.surfaceProg);
        gl.uniformMatrix4fv(gl.getUniformLocation(this.surfaceProg, "uViewProj"), false, viewProj);
        gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uCameraWorldPos"), cameraPos);
        gl.bindVertexArray(this.emptyVao);

        const texBySlot = {
            windshieldHud:     this.hudFbo.tex,
            instrumentCluster: this.cluFbo.tex,
            centerConsoleHmi:  this.hmiFbo.tex,
            dashboardWidgets:  this.widgetFbo.tex,
        };

        const ordered = [this.worldSurfaces[1], this.worldSurfaces[2], this.worldSurfaces[3], this.worldSurfaces[0]];
        for (const s of ordered)
        {
            if (s.slot === "windshieldHud" && !this.config.windshieldHudEnabled) continue;

            if (s.collimated)
            {
                gl.enable(gl.BLEND);
                gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
                gl.depthMask(false);
            }
            else
            {
                gl.disable(gl.BLEND);
                gl.depthMask(true);
            }

            gl.activeTexture(gl.TEXTURE0);
            gl.bindTexture(gl.TEXTURE_2D, texBySlot[s.slot]);
            gl.uniform1i(gl.getUniformLocation(this.surfaceProg, "uDisplayTex"), 0);

            gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uQuadCenter"), s.worldCenter);
            gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uQuadRight"), s.worldRight);
            gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uQuadUp"), s.worldUp);
            gl.uniform2fv(gl.getUniformLocation(this.surfaceProg, "uHalfSizeMeters"), s.halfSizeMeters);
            gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uSurfaceNormal"), s.worldNormal);
            gl.uniform1i(gl.getUniformLocation(this.surfaceProg, "uCollimatedMode"), s.collimated ? 1 : 0);
            gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uVirtualOrigin"), s.virtualOrigin);
            gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uVirtualRight"), s.virtualRight);
            gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uVirtualUp"), s.virtualUp);
            gl.uniform3fv(gl.getUniformLocation(this.surfaceProg, "uVirtualNormal"), s.virtualNormal);
            gl.uniform2fv(gl.getUniformLocation(this.surfaceProg, "uVirtualHalfMeters"), s.virtualHalfMeters);
            gl.uniform1f(gl.getUniformLocation(this.surfaceProg, "uLuminanceGain"), s.luminanceGain);
            gl.uniform1f(gl.getUniformLocation(this.surfaceProg, "uGlassTintOpacity"), s.glassTintOpacity);

            gl.drawArrays(gl.TRIANGLES, 0, 6);
        }
        gl.depthMask(true);
        gl.disable(gl.BLEND);
        gl.bindVertexArray(null);
    }

    renderTriSurfaceStudioGrid()
    {
        const gl = this.gl;
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.viewport(0, 0, this.canvas.width, this.canvas.height);
        gl.disable(gl.DEPTH_TEST);
        gl.disable(gl.BLEND);
        gl.clearColor(0.03, 0.035, 0.042, 1.0);
        gl.clear(gl.COLOR_BUFFER_BIT);

        gl.useProgram(this.blitProg);
        gl.bindVertexArray(this.emptyVao);

        const drawPanel = (minX, minY, maxX, maxY, tex, bg) => {
            const ndcMinX = minX * 2.0 - 1.0;
            const ndcMaxX = maxX * 2.0 - 1.0;
            const ndcMinY = 1.0 - maxY * 2.0;
            const ndcMaxY = 1.0 - minY * 2.0;
            gl.uniform4f(gl.getUniformLocation(this.blitProg, "uRectNdc"), ndcMinX, ndcMinY, ndcMaxX, ndcMaxY);
            gl.uniform3fv(gl.getUniformLocation(this.blitProg, "uBackdrop"), bg);
            gl.activeTexture(gl.TEXTURE0);
            gl.bindTexture(gl.TEXTURE_2D, tex);
            gl.uniform1i(gl.getUniformLocation(this.blitProg, "uTex"), 0);
            gl.drawArrays(gl.TRIANGLES, 0, 6);
        };

        const leftX = this.optionsDrawerOpen ? 0.235 : 0.035;
        const midX  = 0.5 * (leftX + 0.980);
        drawPanel(leftX,        0.09, midX - 0.008, 0.49, this.hudFbo.tex,    [0.025, 0.045, 0.070]);
        drawPanel(leftX,        0.52, midX - 0.008, 0.92, this.cluFbo.tex,    [0.020, 0.024, 0.030]);
        drawPanel(midX + 0.008, 0.09, 0.980,        0.49, this.widgetFbo.tex, [0.020, 0.022, 0.030]);
        drawPanel(midX + 0.008, 0.52, 0.980,        0.92, this.hmiFbo.tex,    [0.020, 0.024, 0.030]);
        this.studioHudRect    = { x0: leftX,        y0: 0.09, x1: midX - 0.008, y1: 0.49 };
        this.studioWidgetRect = { x0: midX + 0.008, y0: 0.09, x1: 0.980,        y1: 0.49 };
        this.studioHmiRect    = { x0: midX + 0.008, y0: 0.52, x1: 0.980,        y1: 0.92 };
        gl.bindVertexArray(null);
    }

    renderFullscreenTablet2D()
    {
        const gl = this.gl;
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.viewport(0, 0, this.canvas.width, this.canvas.height);
        gl.disable(gl.DEPTH_TEST);
        gl.disable(gl.BLEND);
        gl.clearColor(0.022, 0.026, 0.034, 1.0);
        gl.clear(gl.COLOR_BUFFER_BIT);

        gl.useProgram(this.blitProg);
        gl.bindVertexArray(this.emptyVao);

        const leftBound  = this.optionsDrawerOpen ? 0.235 : 0.030;
        const rightBound = 0.980;
        const topBound   = 0.085;
        const botBound   = 0.935;
        const availW     = (rightBound - leftBound) * this.canvas.width;
        const availH     = (botBound - topBound) * this.canvas.height;
        const targetAsp  = 1280.0 / 720.0;

        let drawW = availW;
        let drawH = drawW / targetAsp;
        if (drawH > availH)
        {
            drawH = availH;
            drawW = drawH * targetAsp;
        }
        const cx   = 0.5 * (leftBound + rightBound);
        const cy   = 0.5 * (topBound + botBound);
        const halfX= 0.5 * (drawW / Math.max(1, this.canvas.width));
        const halfY= 0.5 * (drawH / Math.max(1, this.canvas.height));
        const minX = cx - halfX, maxX = cx + halfX;
        const minY = cy - halfY, maxY = cy + halfY;

        gl.uniform4f(gl.getUniformLocation(this.blitProg, "uRectNdc"), minX * 2.0 - 1.0, 1.0 - maxY * 2.0, maxX * 2.0 - 1.0, 1.0 - minY * 2.0);
        gl.uniform3fv(gl.getUniformLocation(this.blitProg, "uBackdrop"), [0.020, 0.024, 0.032]);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, this.hmiFbo.tex);
        gl.uniform1i(gl.getUniformLocation(this.blitProg, "uTex"), 0);
        gl.drawArrays(gl.TRIANGLES, 0, 6);

        this.tablet2DRect = { x0: minX, y0: minY, x1: maxX, y1: maxY };
        gl.bindVertexArray(null);
    }

    computeCamera(aspect)
    {
        const sim = this.simulator;
        const c = Math.cos(sim.yaw), s = Math.sin(sim.yaw);
        const toWorld = (lx, ly, lz) => [
            sim.posX + lx * c - ly * s,
            sim.posY + lx * s + ly * c,
            lz,
        ];

        let eye, look, fovDeg = 54.0, interior = true;

        if (this.cameraMode === 0)
        {
            // Exact Driver Eye (-0.18, 0.34, 1.40): frames Collimated AR HUD + Cluster + Center HMI + 3D Right-Dash Widget Display!
            eye = toWorld(DriverEyeLocal[0], DriverEyeLocal[1], DriverEyeLocal[2]);
            const lx = -0.18 + Math.cos(this.lookYawOff - 0.22) * 2.4;
            const ly =  0.34 + Math.sin(this.lookYawOff - 0.22) * 2.4;
            const lz =  1.40 + Math.sin(this.lookPitchOff - 0.11) * 2.4;
            look = toWorld(lx, ly, lz);
            fovDeg = 64.0;
        }
        else if (this.cameraMode === 5)
        {
            // Physical 3D Dashboard Widget Display Close-Up inside the ControlVehicle cabin
            eye  = toWorld(0.11, -0.21, 1.255);
            look = toWorld(0.665 + Math.sin(this.lookYawOff) * 0.18, -0.465 + this.lookYawOff * 0.25, 1.172 + this.lookPitchOff * 0.20);
            fovDeg = 36.0;
        }
        else if (this.cameraMode === 1)
        {
            eye  = toWorld(0.06, 0.06, 1.24);
            look = toWorld(0.66 + Math.sin(this.lookYawOff) * 0.2, -0.05 + this.lookYawOff * 0.3, 1.11 + this.lookPitchOff * 0.25);
            fovDeg = 44.0;
        }
        else if (this.cameraMode === 2)
        {
            const t = sim.reading.elapsedSeconds;
            const swayY = 0.065 * Math.sin(t * 1.9);
            const swayZ = 0.032 * Math.cos(t * 1.3);
            eye  = toWorld(DriverEyeLocal[0], DriverEyeLocal[1] + swayY, DriverEyeLocal[2] + swayZ);
            look = toWorld(18.0, DriverEyeLocal[1], 1.10);
            fovDeg = 42.0;
        }
        else
        {
            interior = false;
            const dist = 5.6;
            const ox = Math.cos(this.orbitYaw) * Math.cos(this.orbitPitch) * dist;
            const oy = Math.sin(this.orbitYaw) * Math.cos(this.orbitPitch) * dist;
            const oz = Math.sin(this.orbitPitch) * dist + 0.65;
            eye  = [sim.posX + ox, sim.posY + oy, oz];
            look = [sim.posX + 0.25, sim.posY, 0.88];
            fovDeg = 46.0;
        }

        const proj = mat4Perspective(fovDeg * Math.PI / 180.0, aspect, 0.08, 450.0);
        const view = mat4LookAt(eye, look, [0, 0, 1]);
        const vp   = mat4Multiply(proj, view);
        return { eye, vp, interior };
    }

    tick(nowMs)
    {
        const dt = Math.min(0.05, Math.max(0.001, (nowMs - this.lastTimeMs) * 0.001));
        this.lastTimeMs = nowMs;

        this.simulator.advance(dt, this.config);
        CenterConsoleHmiEncoder.advanceApplicationTimeline(dt, this.config);
        const sim = this.simulator;
        this.worldSurfaces = buildWorldSurfaceDescriptors([sim.posX, sim.posY, 0.0], sim.yaw);

        let hmiAuxTex = this.auxRearFbo.tex;
        if (this.config.activePage === 3)
        {
            const gl = this.gl;
            gl.bindFramebuffer(gl.FRAMEBUFFER, this.auxRearFbo.fbo);
            gl.viewport(0, 0, this.auxRearFbo.width, this.auxRearFbo.height);
            gl.clearColor(0.03, 0.045, 0.07, 1.0);
            gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
            const c = Math.cos(sim.yaw), s = Math.sin(sim.yaw);
            const rearEye  = [sim.posX - 2.25 * c, sim.posY - 2.25 * s, 0.84];
            const rearLook = [sim.posX - 18.0 * c, sim.posY - 18.0 * s, 0.42];
            const rearVP   = mat4Multiply(mat4Perspective(65.0 * Math.PI / 180.0, 512 / 288, 0.2, 240.0), mat4LookAt(rearEye, rearLook, [0, 0, 1]));
            this.renderWorldScene(rearVP, rearEye, false);
        }
        else if (VehicleStudioShowcase.requiresStudioViewport(this.config))
        {
            hmiAuxTex = this.vehicleStudio.render(dt, sim.reading, this.config) || this.auxRearFbo.tex;
        }

        const t0 = performance.now();
        if (this.hmiEncoder.advanceWaveformSamples(sim.reading))
        {
            this.gl.bindTexture(this.gl.TEXTURE_2D, this.waveformTex);
            this.gl.texSubImage2D(this.gl.TEXTURE_2D, 0, 0, 0, 64, 4, this.gl.RGBA, this.gl.UNSIGNED_BYTE, this.hmiEncoder.waveformRgba8);
        }
        this.hudEncoder.encodeSurface(this.hudBuffer, this.typeface, sim.reading, this.config);
        this.cluEncoder.encodeSurface(this.cluBuffer, this.typeface, sim.reading, this.config);
        this.hmiEncoder.encodeSurface(this.hmiBuffer, this.hmiTypeface, sim.reading, this.config);
        this.widgetEncoder.encodeSurface(this.widgetBuffer, this.typeface, sim.reading, this.config);
        const encodeUs = (performance.now() - t0) * 1000.0;
        this.cpuEncodeUs = this.cpuEncodeUs * 0.9 + encodeUs * 0.1;

        this.renderInstrumentFbo(this.hudFbo, this.hudBuffer, 0.0, false);
        this.renderInstrumentFbo(this.cluFbo, this.cluBuffer, 1.0, false);
        this.renderInstrumentFbo(this.hmiFbo, this.hmiBuffer, 1.0, true, hmiAuxTex);
        this.renderInstrumentFbo(this.widgetFbo, this.widgetBuffer, 1.0, false);

        if (this.cameraMode === 4)
        {
            this.renderTriSurfaceStudioGrid();
        }
        else
        {
            const gl = this.gl;
            gl.bindFramebuffer(gl.FRAMEBUFFER, null);
            gl.viewport(0, 0, this.canvas.width, this.canvas.height);
            gl.clearColor(0.025, 0.032, 0.046, 1.0);
            gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

            const aspect = this.canvas.width / Math.max(1, this.canvas.height);
            const cam    = this.computeCamera(aspect);
            this.curInvVP = mat4Invert(cam.vp);

            this.renderWorldScene(cam.vp, cam.eye, cam.interior);
            this.render3DCockpitDisplays(cam.vp, cam.eye);
        }

        this.fpsAccum += 1.0 / dt;
        this.frameCount++;
        if (this.frameCount >= 12)
        {
            const avgFps   = Math.round(this.fpsAccum / this.frameCount);
            const totalInst= this.hudBuffer.count + this.cluBuffer.count + this.hmiBuffer.count + this.widgetBuffer.count;
            const totalKb  = ((totalInst * 96) / 1024.0).toFixed(1);
            this.fpsAccum  = 0;
            this.frameCount= 0;

            const elFps = document.getElementById("MetricFps");
            const elCpu = document.getElementById("MetricCpuEncode");
            const elIns = document.getElementById("MetricInstances");
            const elMem = document.getElementById("MetricPcieUpload");
            if (elFps) elFps.textContent = `${avgFps} FPS`;
            if (elCpu) elCpu.textContent = `${Math.round(this.cpuEncodeUs)} us`;
            if (elIns) elIns.textContent = `${totalInst} (4 draws)`;
            if (elMem) elMem.textContent = `${totalKb} KB`;
            this.syncUiButtons();
        }

        requestAnimationFrame(ts => this.tick(ts));
    }
}

window.addEventListener("DOMContentLoaded", () => {
    const app = new CockpitGpuWorkbench();
    app.initialize().catch(err => console.error("[CockpitGpuWorkbench] Initialization error:", err));
});
