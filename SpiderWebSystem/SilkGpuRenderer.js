/*============================================================================================================================================
                                                   SILKGPURENDERER.JS
============================================================================================================================================*/
// Photorealistic WebGPU (+ WebGL2 Fallback) Renderer for the Procedural Spider Web Generation System:
//   - 2048x2048 PCF Shadow Map for Host Rocks, Roots, Egg Sacs & Cocoons
//   - Atmospheric Sunbeam Shafts & Host Surface PBR (Soil, Basalt, Bark, Dimpled Egg Sacs, Cocoons)
//   - Multi-Layer Anisotropic Micro-Weave Translucent Silk Sheet Pipeline (Subsurface Transmission + Torn Hole Rims)
//   - Kajiya-Kay Anisotropic Silk Strand Spline Pipeline + Instanced Dew/Dust Motes + Optional Anchor Debug Points

import {
    mat4Perspective,
    mat4Ortho,
    mat4LookAt,
    mat4Invert,
    mat4Mul,
    vAdd,
    vScale,
    vNorm,
} from "./WebMathKernel.js";

const WgslShadowVert = /* wgsl */`
struct SceneU {
    viewProj      : mat4x4<f32>,
    invViewProj   : mat4x4<f32>,
    lightViewProj : mat4x4<f32>,
    camPosTime    : vec4<f32>,
    sunDirGain    : vec4<f32>,
    sunColAmb     : vec4<f32>,
    fogColShaft   : vec4<f32>,
};
@group(0) @binding(0) var<uniform> u : SceneU;

@vertex
fn vsShadow(@location(0) pos : vec3<f32>) -> @builtin(position) vec4<f32> {
    return u.lightViewProj * vec4<f32>(pos, 1.0);
}
`;

const WgslSilkShader = /* wgsl */`
struct SceneU {
    viewProj      : mat4x4<f32>,
    invViewProj   : mat4x4<f32>,
    lightViewProj : mat4x4<f32>,
    camPosTime    : vec4<f32>, // xyz = camPos, w = timeSec
    sunDirGain    : vec4<f32>, // xyz = sunDir, w = shaftIntensity
    sunColAmb     : vec4<f32>, // xyz = sunColor, w = ambStrength
    fogColShaft   : vec4<f32>, // xyz = fogColor, w = silkOpacityMul
};

@group(0) @binding(0) var<uniform> u : SceneU;
@group(0) @binding(1) var shadowTex : texture_depth_2d;
@group(0) @binding(2) var shadowSamp : sampler_comparison;

fn hash21(p : vec2<f32>) -> f32 {
    let q = fract(p * vec2<f32>(123.34, 456.21));
    let r = q + dot(q, q + 45.32);
    return fract(r.x * r.y);
}

fn hash31(p : vec3<f32>) -> f32 {
    let q = fract(p * vec3<f32>(0.1031, 0.1030, 0.0973));
    let r = q + dot(q, q.yxz + 33.33);
    return fract((r.x + r.y) * r.z);
}

fn valueNoise3(p : vec3<f32>) -> f32 {
    let i = floor(p);
    let f = fract(p);
    let s = f * f * (3.0 - 2.0 * f);
    let n000 = hash31(i + vec3<f32>(0.0, 0.0, 0.0));
    let n100 = hash31(i + vec3<f32>(1.0, 0.0, 0.0));
    let n010 = hash31(i + vec3<f32>(0.0, 1.0, 0.0));
    let n110 = hash31(i + vec3<f32>(1.0, 1.0, 0.0));
    let n001 = hash31(i + vec3<f32>(0.0, 0.0, 1.0));
    let n101 = hash31(i + vec3<f32>(1.0, 0.0, 1.0));
    let n011 = hash31(i + vec3<f32>(0.0, 1.0, 1.0));
    let n111 = hash31(i + vec3<f32>(1.0, 1.0, 1.0));
    let nx00 = mix(n000, n100, s.x);
    let nx10 = mix(n010, n110, s.x);
    let nx01 = mix(n001, n101, s.x);
    let nx11 = mix(n011, n111, s.x);
    return mix(mix(nx00, nx10, s.y), mix(nx01, nx11, s.y), s.z);
}

fn fbm3(p : vec3<f32>) -> f32 {
    var sum = 0.0;
    var amp = 0.5;
    var q = p;
    for (var i = 0; i < 4; i++) {
        sum += amp * valueNoise3(q);
        q *= 2.05;
        amp *= 0.5;
    }
    return sum;
}

fn sampleShadowPcf(worldPos : vec3<f32>) -> f32 {
    let lp = u.lightViewProj * vec4<f32>(worldPos, 1.0);
    let ndc = lp.xyz / lp.w;
    let uv = vec2<f32>(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
    let valid = step(0.0, uv.x) * step(uv.x, 1.0) * step(0.0, uv.y) * step(uv.y, 1.0) * step(0.0, ndc.z) * step(ndc.z, 1.0);
    let texel = 1.0 / 2048.0;
    var sum = 0.0;
    for (var dy = -1; dy <= 1; dy++) {
        for (var dx = -1; dx <= 1; dx++) {
            sum += textureSampleCompareLevel(shadowTex, shadowSamp, uv + vec2<f32>(f32(dx), f32(dy)) * texel, ndc.z - 0.0018);
        }
    }
    return mix(1.0, sum / 9.0, valid);
}

// ── SKY & VOLUMETRIC CAVERN SUNBEAM PASS ───────────────────────────────────────────────────────────────────────────

struct SkyOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) ndc : vec2<f32>,
};

@vertex
fn vsSky(@builtin(vertex_index) vid : u32) -> SkyOut {
    var pts = array<vec2<f32>, 3>(vec2<f32>(-1.0, -1.0), vec2<f32>(3.0, -1.0), vec2<f32>(-1.0, 3.0));
    var out : SkyOut;
    out.ndc = pts[vid];
    out.clipPos = vec4<f32>(pts[vid], 0.9999, 1.0);
    return out;
}

@fragment
fn fsSky(in : SkyOut) -> @location(0) vec4<f32> {
    let wFar = u.invViewProj * vec4<f32>(in.ndc, 1.0, 1.0);
    let rayDir = normalize(wFar.xyz / wFar.w - u.camPosTime.xyz);
    let L = normalize(u.sunDirGain.xyz);
    let t = u.camPosTime.w;

    let up = clamp(rayDir.z * 0.5 + 0.5, 0.0, 1.0);
    var col = mix(u.fogColShaft.xyz * 0.55, u.fogColShaft.xyz * 1.45 + vec3<f32>(0.05, 0.07, 0.11), up);

    // Volumetric sunbeam shaft glow piercing cavern opening
    let sunAlign = max(dot(rayDir, L), 0.0);
    let beamNoise = fbm3(rayDir * 4.5 + vec3<f32>(t * 0.04, 0.0, -t * 0.02));
    let shaft = pow(sunAlign, 5.0) * (0.55 + 0.65 * beamNoise) * u.sunDirGain.w;
    col += u.sunColAmb.xyz * shaft * 0.65;

    let ac = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
    return vec4<f32>(pow(clamp(ac, vec3<f32>(0.0), vec3<f32>(1.0)), vec3<f32>(1.0 / 2.2)), 1.0);
}

// ── HOST ENVIRONMENT PBR PASS ──────────────────────────────────────────────────────────────────────────────────────

struct HostIn {
    @location(0) pos   : vec3<f32>,
    @location(1) nrm   : vec3<f32>,
    @location(2) uv    : vec2<f32>,
    @location(3) matId : f32,
    @location(4) col   : vec3<f32>,
};

struct HostOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos : vec3<f32>,
    @location(1) normal   : vec3<f32>,
    @location(2) color    : vec3<f32>,
    @location(3) matId    : f32,
};

@vertex
fn vsHost(in : HostIn) -> HostOut {
    var out : HostOut;
    out.clipPos = u.viewProj * vec4<f32>(in.pos, 1.0);
    out.worldPos = in.pos;
    out.normal = in.nrm;
    out.color = in.col;
    out.matId = in.matId;
    return out;
}

@fragment
fn fsHost(in : HostOut) -> @location(0) vec4<f32> {
    let N = normalize(in.normal);
    let V = normalize(u.camPosTime.xyz - in.worldPos);
    let L = normalize(u.sunDirGain.xyz);
    let H = normalize(V + L);
    let m = i32(round(in.matId));

    let nMacro = fbm3(in.worldPos * 1.4);
    let nMicro = fbm3(in.worldPos * 8.5);

    var albedo = in.color * (0.72 + nMacro * 0.56) * (0.85 + nMicro * 0.30);
    var roughness = 0.85;
    var sss = 0.0;

    if (m == 0) {
        // Sandy soil & burrow rock with grain speckles
        roughness = 0.90;
        let grain = valueNoise3(in.worldPos * 18.0);
        albedo *= 0.86 + grain * 0.28;
    } else if (m == 1) {
        // Dark cavern basalt
        roughness = 0.82;
        albedo *= 0.78 + nMicro * 0.36;
    } else if (m == 2) {
        // Mossy bark / root
        roughness = 0.88;
        let mossMask = smoothstep(0.54, 0.72, nMacro) * clamp(N.z * 0.5 + 0.5, 0.0, 1.0);
        albedo = mix(albedo, vec3<f32>(0.18, 0.28, 0.14), mossMask * 0.55);
    } else if (m == 3) {
        // Grass blade
        roughness = 0.52;
        sss = 0.35;
    } else if (m == 4) {
        // Dimpled Egg-Sac Cluster (Subsurface creamy silk)
        roughness = 0.62;
        sss = 0.48;
        let dimple = valueNoise3(in.worldPos * 14.0);
        albedo = in.color * (0.88 + dimple * 0.20);
    } else if (m == 5) {
        // Hanging Silk-Wrapped Cocoon Pod
        roughness = 0.68;
        sss = 0.38;
        let wrap = abs(sin(in.worldPos.z * 26.0 + nMacro * 5.0));
        albedo = mix(in.color * 0.76, vec3<f32>(0.92, 0.95, 0.99), wrap * 0.45);
    } else if (m == 6) {
        // Arachnid Chitin + Rim Fuzz
        roughness = 0.42;
        let rim = pow(1.0 - max(dot(N, V), 0.0), 2.8);
        albedo = mix(in.color, vec3<f32>(0.68, 0.54, 0.38), rim * 0.55);
    }

    let shadow = sampleShadowPcf(in.worldPos);
    let NdotL = max(dot(N, L), 0.0);
    let wrapL = clamp((dot(N, L) + 0.45) / 1.45, 0.0, 1.0);
    let spec = pow(max(dot(N, H), 0.0), mix(64.0, 12.0, roughness)) * (1.0 - roughness) * 0.35;

    let sunCol = u.sunColAmb.xyz * 2.1 * shadow;
    let amb = u.sunColAmb.xyz * 0.22 + vec3<f32>(0.10, 0.13, 0.18) * u.sunColAmb.w * 2.2;

    var lit = albedo * (sunCol * NdotL + amb + sunCol * wrapL * sss) + sunCol * spec;

    // Subtle distance atmospheric haze & sunbeam dust scatter
    let dist = length(u.camPosTime.xyz - in.worldPos);
    let haze = 1.0 - exp(-dist * 0.028);
    lit = mix(lit, u.fogColShaft.xyz, haze * 0.65);

    let ac = (lit * (2.51 * lit + 0.03)) / (lit * (2.43 * lit + 0.59) + 0.14);
    return vec4<f32>(pow(clamp(ac, vec3<f32>(0.0), vec3<f32>(1.0)), vec3<f32>(1.0 / 2.2)), 1.0);
}

// ── TRANSLUCENT MULTI-LAYERED SILK SHEET PASS ──────────────────────────────────────────────────────────────────────

struct SheetIn {
    @location(0) pos      : vec3<f32>,
    @location(1) nrm      : vec3<f32>,
    @location(2) uv       : vec2<f32>,
    @location(3) silkAttr : vec4<f32>, // x = opacity, y = edgeGlow, z = layerIdx, w = sheetKind
};

struct SheetOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos : vec3<f32>,
    @location(1) normal   : vec3<f32>,
    @location(2) uv       : vec2<f32>,
    @location(3) silkAttr : vec4<f32>,
};

@vertex
fn vsSheet(in : SheetIn) -> SheetOut {
    var out : SheetOut;
    out.clipPos = u.viewProj * vec4<f32>(in.pos, 1.0);
    out.worldPos = in.pos;
    out.normal = in.nrm;
    out.uv = in.uv;
    out.silkAttr = in.silkAttr;
    return out;
}

@fragment
fn fsSheet(in : SheetOut) -> @location(0) vec4<f32> {
    let Nraw = normalize(in.normal);
    let V = normalize(u.camPosTime.xyz - in.worldPos);
    let N = select(-Nraw, Nraw, dot(Nraw, V) >= 0.0);
    let L = normalize(u.sunDirGain.xyz);

    // Procedural interwoven micro-fiber crisscross pattern (3 rotated anisotropic thread scales!)
    let wp = in.worldPos;
    let f1 = abs(sin((wp.x * 28.0 + wp.y * 19.0) + fbm3(wp * 4.2) * 3.8));
    let f2 = abs(sin((wp.x * -21.0 + wp.z * 31.0) + fbm3(wp * 5.7 + 7.1) * 3.5));
    let f3 = abs(sin((wp.y * 37.0 - wp.z * 24.0) + valueNoise3(wp * 11.0) * 2.6));
    let weave = smoothstep(0.62, 0.98, f1) * 0.45 + smoothstep(0.66, 0.99, f2) * 0.40 + smoothstep(0.72, 0.99, f3) * 0.35;
    let macroClump = fbm3(wp * 2.6 + vec3<f32>(in.silkAttr.z * 3.1));

    // Eroded gossamer holes inside broad sheets for natural ragged look
    let holeErode = smoothstep(0.24, 0.56, macroClump + weave * 0.32);

    let shadow = mix(0.45, 1.0, sampleShadowPcf(in.worldPos));
    let fresnel = pow(1.0 - abs(dot(N, V)), 2.2);
    let backLit = pow(max(dot(V, -L), 0.0), 3.0);
    let diff = abs(dot(N, L)) * 0.55 + 0.45;

    var silkCol = vec3<f32>(0.84, 0.88, 0.95) * (diff * shadow * 0.95 + 0.28);
    silkCol += u.sunColAmb.xyz * (backLit * 0.95 + fresnel * 0.68 + weave * 0.42) * shadow;

    // Funnel Retreat (sheetKind == 1): edgeGlow encodes throat depth (1 = deep dark burrow, 0 = bright outer lip)
    var baseAlpha = in.silkAttr.x * (0.34 + 0.66 * holeErode) * (0.72 + weave * 0.45);
    if (i32(round(in.silkAttr.w)) == 1) {
        let throatDark = smoothstep(0.45, 0.95, in.silkAttr.y);
        silkCol = mix(silkCol, vec3<f32>(0.02, 0.025, 0.035), throatDark * 0.92);
        baseAlpha = mix(baseAlpha, 0.94, throatDark * 0.78);
    } else {
        // Torn hole rim thickening (Ref 4)
        baseAlpha += in.silkAttr.y * 0.22;
    }

    let alpha = clamp(baseAlpha * u.fogColShaft.w, 0.03, 0.94);
    let ac = (silkCol * (2.51 * silkCol + 0.03)) / (silkCol * (2.43 * silkCol + 0.59) + 0.14);
    return vec4<f32>(pow(clamp(ac, vec3<f32>(0.0), vec3<f32>(1.0)), vec3<f32>(1.0 / 2.2)), alpha);
}

// ── KAJIYA-KAY ANISOTROPIC SILK STRAND SPLINE PASS ─────────────────────────────────────────────────────────────────

struct StrandIn {
    @location(0) pos      : vec3<f32>,
    @location(1) tanDir   : vec3<f32>,
    @location(2) uv       : vec2<f32>, // alongU, acrossV
    @location(3) silkAttr : vec4<f32>, // x = thickness, y = opacity, z = layerIdx, w = strandKind
};

struct StrandOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos : vec3<f32>,
    @location(1) tangent  : vec3<f32>,
    @location(2) uv       : vec2<f32>,
    @location(3) silkAttr : vec4<f32>,
};

@vertex
fn vsStrand(in : StrandIn) -> StrandOut {
    var out : StrandOut;
    out.clipPos = u.viewProj * vec4<f32>(in.pos, 1.0);
    out.worldPos = in.pos;
    out.tangent = in.tanDir;
    out.uv = in.uv;
    out.silkAttr = in.silkAttr;
    return out;
}

@fragment
fn fsStrand(in : StrandOut) -> @location(0) vec4<f32> {
    let T = normalize(in.tangent);
    let V = normalize(u.camPosTime.xyz - in.worldPos);
    let L = normalize(u.sunDirGain.xyz);
    let H = normalize(V + L);

    // Kajiya-Kay anisotropic cylinder silk specular: sin(T, H) = sqrt(1 - (T·H)^2)
    let TdotH = dot(T, H);
    let sinTH = sqrt(max(1.0 - TdotH * TdotH, 0.0));
    let kSpec = pow(sinTH, 24.0) * 1.45;

    let TdotL = dot(T, L);
    let sinTL = sqrt(max(1.0 - TdotL * TdotL, 0.0));
    let shadow = mix(0.55, 1.0, sampleShadowPcf(in.worldPos));

    // Soft cylindrical falloff across ribbon width (uv.y in [-1, 1])
    let edgeSoft = 1.0 - smoothstep(0.35, 1.0, abs(in.uv.y));
    let backLit = pow(max(dot(V, -L), 0.0), 3.0) * 0.75;

    var col = vec3<f32>(0.86, 0.90, 0.96) * (sinTL * 0.65 * shadow + 0.35);
    col += u.sunColAmb.xyz * (kSpec + backLit) * shadow;

    let alpha = clamp(in.silkAttr.y * edgeSoft * u.fogColShaft.w, 0.04, 0.92);
    let ac = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
    return vec4<f32>(pow(clamp(ac, vec3<f32>(0.0), vec3<f32>(1.0)), vec3<f32>(1.0 / 2.2)), alpha);
}

// ── INSTANCED SILK-DUST / DEW MOTE BILLBOARDS ──────────────────────────────────────────────────────────────────────

struct MoteOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) quadUv : vec2<f32>,
};

@vertex
fn vsMote(@builtin(vertex_index) vid : u32, @location(0) instPosRad : vec4<f32>) -> MoteOut {
    var quad = array<vec2<f32>, 6>(
        vec2<f32>(-1.0, -1.0), vec2<f32>(1.0, -1.0), vec2<f32>(1.0, 1.0),
        vec2<f32>(-1.0, -1.0), vec2<f32>(1.0,  1.0), vec2<f32>(-1.0, 1.0)
    );
    let q = quad[vid];
    let camFwd = normalize(u.camPosTime.xyz - instPosRad.xyz);
    let right = normalize(cross(vec3<f32>(0.0, 0.0, 1.0), camFwd));
    let up = cross(camFwd, right);
    let worldPos = instPosRad.xyz + (right * q.x + up * q.y) * instPosRad.w;

    var out : MoteOut;
    out.clipPos = u.viewProj * vec4<f32>(worldPos, 1.0);
    out.quadUv = q;
    return out;
}

@fragment
fn fsMote(in : MoteOut) -> @location(0) vec4<f32> {
    let r = length(in.quadUv);
    if (r > 1.0) { discard; }
    let glow = pow(1.0 - r, 2.2);
    return vec4<f32>(vec3<f32>(0.96, 0.98, 1.0), glow * 0.72);
}
`;

//------------------------------------------------------------------------------------------------------------------------
//                                      WEBGL2 FALLBACK SHADERS
//------------------------------------------------------------------------------------------------------------------------

const GlslHostVert = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aUv;
layout(location = 3) in float aMatId;
layout(location = 4) in vec3 aCol;
uniform mat4 uViewProj;
out vec3 vPos; out vec3 vNrm; out vec3 vCol; out float vMat;
void main() {
    vPos = aPos; vNrm = aNrm; vCol = aCol; vMat = aMatId;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}`;

const GlslHostFrag = `#version 300 es
precision highp float;
uniform vec3 uSunDir; uniform vec3 uSunCol; uniform vec3 uFogCol;
in vec3 vPos; in vec3 vNrm; in vec3 vCol; in float vMat;
out vec4 fragColor;
void main() {
    vec3 N = normalize(vNrm);
    vec3 L = normalize(uSunDir);
    float diff = max(dot(N, L), 0.14);
    vec3 lit = vCol * (uSunCol * diff * 1.45 + 0.18);
    fragColor = vec4(pow(clamp(lit, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
}`;

const GlslSilkVert = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aUv;
layout(location = 3) in vec4 aMeta;
uniform mat4 uViewProj;
out vec3 vPos; out vec3 vNrm; out vec2 vUv; out vec4 vMeta;
void main() {
    vPos = aPos; vNrm = aNrm; vUv = aUv; vMeta = aMeta;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}`;

const GlslSilkFrag = `#version 300 es
precision highp float;
uniform vec3 uSunDir; uniform vec3 uCamPos; uniform float uOpMul; uniform float uIsStrand;
in vec3 vPos; in vec3 vNrm; in vec2 vUv; out vec4 fragColor;
in vec4 vMeta;
void main() {
    vec3 V = normalize(uCamPos - vPos);
    vec3 L = normalize(uSunDir);
    float backLit = pow(max(dot(V, -L), 0.0), 3.0) * 0.7;
    if (uIsStrand > 0.5) {
        vec3 T = normalize(vNrm);
        vec3 H = normalize(V + L);
        float sinTH = sqrt(max(1.0 - dot(T, H) * dot(T, H), 0.0));
        float spec = pow(sinTH, 20.0);
        float edge = 1.0 - smoothstep(0.35, 1.0, abs(vUv.y));
        vec3 col = vec3(0.88, 0.92, 0.98) * (0.48 + spec + backLit);
        fragColor = vec4(col, clamp(vMeta.y * edge * uOpMul, 0.04, 0.90));
    } else {
        float f = abs(sin(vPos.x * 26.0 + vPos.y * 18.0)) * 0.5 + 0.5;
        vec3 col = vec3(0.84, 0.89, 0.95) * (0.45 + f * 0.35 + backLit);
        float a = vMeta.x * (0.45 + 0.55 * f) * uOpMul;
        fragColor = vec4(col, clamp(a, 0.04, 0.90));
    }
}`;

export class SilkGpuRenderer
{
    constructor(canvasEl, onBackendStatus)
    {
        this.canvasEl = canvasEl;
        this.onBackendStatus = onBackendStatus;
        this.backend = "init";
        this.hostGpu = null;
        this.sheetGpu = null;
        this.strandGpu = null;
        this.moteGpu = null;
        this.anchorGpu = null;
    }

    async initialize()
    {
        if (navigator.gpu)
        {
            try
            {
                const adapter = await navigator.gpu.requestAdapter();
                if (adapter)
                {
                    this.device = await adapter.requestDevice();
                    this.format = navigator.gpu.getPreferredCanvasFormat();
                    const ok = await this._initWebGpu();
                    if (ok)
                    {
                        this.ctx = this.canvasEl.getContext("webgpu");
                        this.ctx.configure({ device: this.device, format: this.format, alphaMode: "opaque" });
                        this.backend = "WebGPU";
                        this.onBackendStatus?.("WebGPU");
                        return;
                    }
                }
            }
            catch (err)
            {
                console.warn("WebGPU unavailable, falling back to WebGL2:", err);
            }
        }

        const gl = this.canvasEl.getContext("webgl2", { antialias: true });
        if (gl)
        {
            this.gl = gl;
            this._initWebGl2();
            this.backend = "WebGL2";
            this.onBackendStatus?.("WebGL2");
        }
        else
        {
            this.backend = "NoGPU";
            this.onBackendStatus?.("NoGPU");
        }
    }

    async _initWebGpu()
    {
        const d = this.device;
        this.sceneUniformBuf = d.createBuffer({ size: 256, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });

        this.shadowTex = d.createTexture({
            size: [2048, 2048],
            format: "depth32float",
            usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING,
        });
        this.shadowView = this.shadowTex.createView();
        this.shadowSampler = d.createSampler({ compare: "less", magFilter: "linear", minFilter: "linear" });

        const shadowMod = d.createShaderModule({ code: WgslShadowVert });
        const mainMod   = d.createShaderModule({ code: WgslSilkShader });
        for (const [tag, mod] of [["shadow", shadowMod], ["main", mainMod]])
        {
            const info = await mod.getCompilationInfo();
            const errs = info.messages.filter(m => m.type === "error");
            if (errs.length > 0)
            {
                console.error(`WGSL ${tag} error:`, errs);
                return false;
            }
        }

        this.shadowBgl = d.createBindGroupLayout({
            entries: [{ binding: 0, visibility: GPUShaderStage.VERTEX, buffer: { type: "uniform" } }],
        });
        this.sceneBgl = d.createBindGroupLayout({
            entries: [
                { binding: 0, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: { type: "uniform" } },
                { binding: 1, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: "depth" } },
                { binding: 2, visibility: GPUShaderStage.FRAGMENT, sampler: { type: "comparison" } },
            ],
        });

        this.shadowBindGroup = d.createBindGroup({
            layout: this.shadowBgl,
            entries: [{ binding: 0, resource: { buffer: this.sceneUniformBuf } }],
        });
        this.sceneBindGroup = d.createBindGroup({
            layout: this.sceneBgl,
            entries: [
                { binding: 0, resource: { buffer: this.sceneUniformBuf } },
                { binding: 1, resource: this.shadowView },
                { binding: 2, resource: this.shadowSampler },
            ],
        });

        const hostLayout = [{
            arrayStride: 48,
            attributes: [
                { shaderLocation: 0, offset: 0,  format: "float32x3" },
                { shaderLocation: 1, offset: 12, format: "float32x3" },
                { shaderLocation: 2, offset: 24, format: "float32x2" },
                { shaderLocation: 3, offset: 32, format: "float32" },
                { shaderLocation: 4, offset: 36, format: "float32x3" },
            ],
        }];

        const silkLayout = [{
            arrayStride: 48,
            attributes: [
                { shaderLocation: 0, offset: 0,  format: "float32x3" },
                { shaderLocation: 1, offset: 12, format: "float32x3" },
                { shaderLocation: 2, offset: 24, format: "float32x2" },
                { shaderLocation: 3, offset: 32, format: "float32x4" },
            ],
        }];

        const moteLayout = [{
            arrayStride: 16,
            stepMode: "instance",
            attributes: [{ shaderLocation: 0, offset: 0, format: "float32x4" }],
        }];

        const shadowPipeLayout = d.createPipelineLayout({ bindGroupLayouts: [this.shadowBgl] });
        const mainPipeLayout   = d.createPipelineLayout({ bindGroupLayouts: [this.sceneBgl] });

        this.shadowPipeline = d.createRenderPipeline({
            layout: shadowPipeLayout,
            vertex: { module: shadowMod, entryPoint: "vsShadow", buffers: hostLayout },
            primitive: { topology: "triangle-list", cullMode: "back" },
            depthStencil: { depthWriteEnabled: true, depthCompare: "less", format: "depth32float", depthBias: 2, depthBiasSlopeScale: 2.0 },
        });

        this.skyPipeline = d.createRenderPipeline({
            layout: mainPipeLayout,
            vertex: { module: mainMod, entryPoint: "vsSky" },
            fragment: { module: mainMod, entryPoint: "fsSky", targets: [{ format: this.format }] },
            primitive: { topology: "triangle-list" },
            depthStencil: { depthWriteEnabled: false, depthCompare: "less-equal", format: "depth24plus" },
        });

        this.hostPipeline = d.createRenderPipeline({
            layout: mainPipeLayout,
            vertex: { module: mainMod, entryPoint: "vsHost", buffers: hostLayout },
            fragment: { module: mainMod, entryPoint: "fsHost", targets: [{ format: this.format }] },
            primitive: { topology: "triangle-list", cullMode: "back" },
            depthStencil: { depthWriteEnabled: true, depthCompare: "less", format: "depth24plus" },
        });

        const alphaBlend = {
            color: { srcFactor: "src-alpha", dstFactor: "one-minus-src-alpha", operation: "add" },
            alpha: { srcFactor: "one", dstFactor: "one-minus-src-alpha", operation: "add" },
        };

        this.sheetPipeline = d.createRenderPipeline({
            layout: mainPipeLayout,
            vertex: { module: mainMod, entryPoint: "vsSheet", buffers: silkLayout },
            fragment: { module: mainMod, entryPoint: "fsSheet", targets: [{ format: this.format, blend: alphaBlend }] },
            primitive: { topology: "triangle-list", cullMode: "none" },
            depthStencil: { depthWriteEnabled: false, depthCompare: "less-equal", format: "depth24plus" },
        });

        this.strandPipeline = d.createRenderPipeline({
            layout: mainPipeLayout,
            vertex: { module: mainMod, entryPoint: "vsStrand", buffers: silkLayout },
            fragment: { module: mainMod, entryPoint: "fsStrand", targets: [{ format: this.format, blend: alphaBlend }] },
            primitive: { topology: "triangle-list", cullMode: "none" },
            depthStencil: { depthWriteEnabled: false, depthCompare: "less-equal", format: "depth24plus" },
        });

        this.motePipeline = d.createRenderPipeline({
            layout: mainPipeLayout,
            vertex: { module: mainMod, entryPoint: "vsMote", buffers: moteLayout },
            fragment: { module: mainMod, entryPoint: "fsMote", targets: [{ format: this.format, blend: alphaBlend }] },
            primitive: { topology: "triangle-list", cullMode: "none" },
            depthStencil: { depthWriteEnabled: false, depthCompare: "less-equal", format: "depth24plus" },
        });

        return true;
    }

    _initWebGl2()
    {
        const gl = this.gl;
        const compile = (type, src) => {
            const s = gl.createShader(type);
            gl.shaderSource(s, src);
            gl.compileShader(s);
            return s;
        };
        const link = (vs, fs) => {
            const p = gl.createProgram();
            gl.attachShader(p, compile(gl.VERTEX_SHADER, vs));
            gl.attachShader(p, compile(gl.FRAGMENT_SHADER, fs));
            gl.linkProgram(p);
            return p;
        };
        this.glHostProg = link(GlslHostVert, GlslHostFrag);
        this.glSilkProg = link(GlslSilkVert, GlslSilkFrag);
    }

    _uploadIndexedGpu(oldGpu, verts, indices)
    {
        if (this.backend === "WebGPU")
        {
            oldGpu?.vbo?.destroy();
            oldGpu?.ibo?.destroy();
            if (!verts.length || !indices.length) return null;
            const d = this.device;
            const vbo = d.createBuffer({ size: Math.max(16, verts.byteLength), usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST });
            d.queue.writeBuffer(vbo, 0, verts);
            const ibo = d.createBuffer({ size: Math.max(16, indices.byteLength), usage: GPUBufferUsage.INDEX | GPUBufferUsage.COPY_DST });
            d.queue.writeBuffer(ibo, 0, indices);
            return { vbo, ibo, indexCount: indices.length };
        }
        else if (this.backend === "WebGL2")
        {
            const gl = this.gl;
            if (!verts.length || !indices.length) return null;
            const vao = gl.createVertexArray();
            const vbo = gl.createBuffer();
            const ibo = gl.createBuffer();
            gl.bindVertexArray(vao);
            gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
            gl.bufferData(gl.ARRAY_BUFFER, verts, gl.STATIC_DRAW);
            gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ibo);
            gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, indices, gl.STATIC_DRAW);
            gl.bindVertexArray(null);
            return { vao, vbo, ibo, indexCount: indices.length };
        }
        return null;
    }

    uploadHostMesh(hostMesh)
    {
        this.hostGpu = this._uploadIndexedGpu(this.hostGpu, hostMesh.vertices, hostMesh.indices);
        if (this.backend === "WebGL2" && this.hostGpu)
        {
            const gl = this.gl;
            gl.bindVertexArray(this.hostGpu.vao);
            gl.bindBuffer(gl.ARRAY_BUFFER, this.hostGpu.vbo);
            gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 48, 0);
            gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 48, 12);
            gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 2, gl.FLOAT, false, 48, 24);
            gl.enableVertexAttribArray(3); gl.vertexAttribPointer(3, 1, gl.FLOAT, false, 48, 32);
            gl.enableVertexAttribArray(4); gl.vertexAttribPointer(4, 3, gl.FLOAT, false, 48, 36);
            gl.bindVertexArray(null);
        }
    }

    uploadGeneratedWeb(generated)
    {
        this.sheetGpu = this._uploadIndexedGpu(this.sheetGpu, generated.sheetMesh.vertices, generated.sheetMesh.indices);
        this.strandGpu = this._uploadIndexedGpu(this.strandGpu, generated.strandMesh.vertices, generated.strandMesh.indices);

        if (this.backend === "WebGL2")
        {
            const gl = this.gl;
            for (const g of [this.sheetGpu, this.strandGpu])
            {
                if (!g) continue;
                gl.bindVertexArray(g.vao);
                gl.bindBuffer(gl.ARRAY_BUFFER, g.vbo);
                gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 48, 0);
                gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 48, 12);
                gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 2, gl.FLOAT, false, 48, 24);
                gl.enableVertexAttribArray(3); gl.vertexAttribPointer(3, 4, gl.FLOAT, false, 48, 32);
                gl.bindVertexArray(null);
            }
        }

        if (this.backend === "WebGPU")
        {
            this.moteGpu?.vbo?.destroy();
            if (generated.motes.length > 0)
            {
                const mBuf = this.device.createBuffer({ size: generated.motes.byteLength, usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST });
                this.device.queue.writeBuffer(mBuf, 0, generated.motes);
                this.moteGpu = { vbo: mBuf, count: generated.motes.length / 4 };
            }
            else
            {
                this.moteGpu = null;
            }

            this.anchorGpu?.vbo?.destroy();
            if (generated.anchors.length > 0)
            {
                const aArr = new Float32Array(generated.anchors.length * 4);
                generated.anchors.forEach((a, i) => {
                    aArr[i * 4 + 0] = a.pos[0];
                    aArr[i * 4 + 1] = a.pos[1];
                    aArr[i * 4 + 2] = a.pos[2];
                    aArr[i * 4 + 3] = 0.045;
                });
                const aBuf = this.device.createBuffer({ size: aArr.byteLength, usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST });
                this.device.queue.writeBuffer(aBuf, 0, aArr);
                this.anchorGpu = { vbo: aBuf, count: generated.anchors.length };
            }
            else
            {
                this.anchorGpu = null;
            }
        }
    }

    render(state)
    {
        const w = this.canvasEl.width;
        const h = this.canvasEl.height;
        if (w <= 0 || h <= 0) return;

        const spec = state.hostSpec;
        const camPos = state.camPos;
        const target = state.camTarget;
        const proj = mat4Perspective(48.0 * Math.PI / 180.0, w / h, 0.15, 160.0);
        const view = mat4LookAt(camPos, target, [0, 0, 1]);
        const viewProj = mat4Mul(proj, view);
        const invViewProj = mat4Invert(viewProj);

        const sunDir = vNorm(spec.sunDir);
        const lightEye = vScale(sunDir, 22.0);
        const lightView = mat4LookAt(lightEye, [0, 0, 1.5], [0, 0, 1]);
        const lightProj = mat4Ortho(-9.5, 9.5, -8.5, 8.5, 2.0, 48.0);
        const lightViewProj = mat4Mul(lightProj, lightView);

        if (this.backend === "WebGPU")
        {
            const d = this.device;
            const uArr = new Float32Array(64);
            uArr.set(viewProj, 0);
            uArr.set(invViewProj, 16);
            uArr.set(lightViewProj, 32);
            uArr.set([camPos[0], camPos[1], camPos[2], state.timeSec], 48);
            uArr.set([sunDir[0], sunDir[1], sunDir[2], state.shaftIntensity], 52);
            uArr.set([spec.sunColor[0], spec.sunColor[1], spec.sunColor[2], 0.48], 56);
            uArr.set([spec.fogColor[0], spec.fogColor[1], spec.fogColor[2], state.silkOpacityMul], 60);
            d.queue.writeBuffer(this.sceneUniformBuf, 0, uArr);

            if (!this.depthTex || this.depthTex.width !== w || this.depthTex.height !== h)
            {
                this.depthTex?.destroy();
                this.depthTex = d.createTexture({ size: [w, h], format: "depth24plus", usage: GPUTextureUsage.RENDER_ATTACHMENT });
            }

            const enc = d.createCommandEncoder();

            // Pass 1: 2048x2048 PCF Shadow Map
            if (this.hostGpu)
            {
                const sPass = enc.beginRenderPass({
                    colorAttachments: [],
                    depthStencilAttachment: { view: this.shadowView, depthClearValue: 1.0, depthLoadOp: "clear", depthStoreOp: "store" },
                });
                sPass.setPipeline(this.shadowPipeline);
                sPass.setBindGroup(0, this.shadowBindGroup);
                sPass.setVertexBuffer(0, this.hostGpu.vbo);
                sPass.setIndexBuffer(this.hostGpu.ibo, "uint32");
                sPass.drawIndexed(this.hostGpu.indexCount);
                sPass.end();
            }

            // Pass 2: Main Cavern + Host PBR + Multi-Layer Silk Sheets + Kajiya-Kay Strands
            const pass = enc.beginRenderPass({
                colorAttachments: [{
                    view: this.ctx.getCurrentTexture().createView(),
                    clearValue: { r: spec.fogColor[0], g: spec.fogColor[1], b: spec.fogColor[2], a: 1.0 },
                    loadOp: "clear",
                    storeOp: "store",
                }],
                depthStencilAttachment: { view: this.depthTex.createView(), depthClearValue: 1.0, depthLoadOp: "clear", depthStoreOp: "store" },
            });

            pass.setPipeline(this.skyPipeline);
            pass.setBindGroup(0, this.sceneBindGroup);
            pass.draw(3, 1, 0, 0);

            if (this.hostGpu)
            {
                pass.setPipeline(this.hostPipeline);
                pass.setBindGroup(0, this.sceneBindGroup);
                pass.setVertexBuffer(0, this.hostGpu.vbo);
                pass.setIndexBuffer(this.hostGpu.ibo, "uint32");
                pass.drawIndexed(this.hostGpu.indexCount);
            }

            if (this.sheetGpu && state.showSheets)
            {
                pass.setPipeline(this.sheetPipeline);
                pass.setBindGroup(0, this.sceneBindGroup);
                pass.setVertexBuffer(0, this.sheetGpu.vbo);
                pass.setIndexBuffer(this.sheetGpu.ibo, "uint32");
                pass.drawIndexed(this.sheetGpu.indexCount);
            }

            if (this.strandGpu && state.showStrands)
            {
                pass.setPipeline(this.strandPipeline);
                pass.setBindGroup(0, this.sceneBindGroup);
                pass.setVertexBuffer(0, this.strandGpu.vbo);
                pass.setIndexBuffer(this.strandGpu.ibo, "uint32");
                pass.drawIndexed(this.strandGpu.indexCount);
            }

            if (this.moteGpu && state.showMotes)
            {
                pass.setPipeline(this.motePipeline);
                pass.setBindGroup(0, this.sceneBindGroup);
                pass.setVertexBuffer(0, this.moteGpu.vbo);
                pass.draw(6, this.moteGpu.count, 0, 0);
            }

            if (this.anchorGpu && state.showAnchors)
            {
                pass.setPipeline(this.motePipeline);
                pass.setBindGroup(0, this.sceneBindGroup);
                pass.setVertexBuffer(0, this.anchorGpu.vbo);
                pass.draw(6, this.anchorGpu.count, 0, 0);
            }

            pass.end();
            d.queue.submit([enc.finish()]);
        }
        else if (this.backend === "WebGL2")
        {
            const gl = this.gl;
            gl.viewport(0, 0, w, h);
            gl.enable(gl.DEPTH_TEST);
            gl.enable(gl.CULL_FACE);
            gl.clearColor(spec.fogColor[0], spec.fogColor[1], spec.fogColor[2], 1.0);
            gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

            if (this.hostGpu)
            {
                gl.useProgram(this.glHostProg);
                gl.uniformMatrix4fv(gl.getUniformLocation(this.glHostProg, "uViewProj"), false, viewProj);
                gl.uniform3fv(gl.getUniformLocation(this.glHostProg, "uSunDir"), sunDir);
                gl.uniform3fv(gl.getUniformLocation(this.glHostProg, "uSunCol"), spec.sunColor);
                gl.uniform3fv(gl.getUniformLocation(this.glHostProg, "uFogCol"), spec.fogColor);
                gl.bindVertexArray(this.hostGpu.vao);
                gl.drawElements(gl.TRIANGLES, this.hostGpu.indexCount, gl.UNSIGNED_INT, 0);
            }

            gl.enable(gl.BLEND);
            gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
            gl.depthMask(false);
            gl.disable(gl.CULL_FACE);
            gl.useProgram(this.glSilkProg);
            gl.uniformMatrix4fv(gl.getUniformLocation(this.glSilkProg, "uViewProj"), false, viewProj);
            gl.uniform3fv(gl.getUniformLocation(this.glSilkProg, "uSunDir"), sunDir);
            gl.uniform3fv(gl.getUniformLocation(this.glSilkProg, "uCamPos"), camPos);
            gl.uniform1f(gl.getUniformLocation(this.glSilkProg, "uOpMul"), state.silkOpacityMul);

            if (this.sheetGpu && state.showSheets)
            {
                gl.uniform1f(gl.getUniformLocation(this.glSilkProg, "uIsStrand"), 0.0);
                gl.bindVertexArray(this.sheetGpu.vao);
                gl.drawElements(gl.TRIANGLES, this.sheetGpu.indexCount, gl.UNSIGNED_INT, 0);
            }
            if (this.strandGpu && state.showStrands)
            {
                gl.uniform1f(gl.getUniformLocation(this.glSilkProg, "uIsStrand"), 1.0);
                gl.bindVertexArray(this.strandGpu.vao);
                gl.drawElements(gl.TRIANGLES, this.strandGpu.indexCount, gl.UNSIGNED_INT, 0);
            }
            gl.depthMask(true);
            gl.enable(gl.CULL_FACE);
            gl.disable(gl.BLEND);
        }
    }
}
