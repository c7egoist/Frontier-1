/*============================================================================================================================================
                                                LEVEL1BRIDGERENDERER.JS
============================================================================================================================================*/
// WebGPU (2048x2048 PCF Directional Shadow Map + PBR + Volumetric Sky/Water + Gallery Lights) + WebGL2 Fallback Renderer.

function vSub(a, b) { return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]; }
function vAdd(a, b) { return [a[0] + b[0], a[1] + b[1], a[2] + b[2]]; }
function vScale(v, s) { return [v[0] * s, v[1] * s, v[2] * s]; }
function vCross(a, b) { return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]; }
function vDot(a, b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
function vNorm(v) { const l = Math.hypot(v[0], v[1], v[2]); return l > 1e-8 ? [v[0] / l, v[1] / l, v[2] / l] : [0, 0, 1]; }

function mat4Perspective(fovRad, aspect, near, far)
{
    const f = 1.0 / Math.tan(fovRad * 0.5);
    const nf = 1.0 / (near - far);
    return new Float32Array([
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, far * nf, -1,
        0, 0, far * near * nf, 0,
    ]);
}

function mat4Ortho(l, r, b, t, near, far)
{
    const rl = 1.0 / (r - l);
    const tb = 1.0 / (t - b);
    const nf = 1.0 / (near - far);
    return new Float32Array([
        2.0 * rl, 0, 0, 0,
        0, 2.0 * tb, 0, 0,
        0, 0, nf, 0,
        -(r + l) * rl, -(t + b) * tb, near * nf, 1,
    ]);
}

function mat4LookAt(eye, target, up)
{
    const f = vNorm(vSub(target, eye));
    const s = vNorm(vCross(f, up));
    const u = vCross(s, f);
    return new Float32Array([
        s[0], u[0], -f[0], 0,
        s[1], u[1], -f[1], 0,
        s[2], u[2], -f[2], 0,
        -vDot(s, eye), -vDot(u, eye), vDot(f, eye), 1,
    ]);
}

function mat4Mul(a, b)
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

function mat4Invert(m)
{
    const inv = new Float32Array(16);
    inv[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    inv[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    inv[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
    inv[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
    inv[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
    inv[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
    inv[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
    inv[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];
    let det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
    if (Math.abs(det) < 1e-9) return inv;
    det = 1.0 / det;
    for (let i = 0; i < 16; i++) inv[i] *= det;
    return inv;
}

const WgslShadowVert = /* wgsl */ `
struct SceneUniforms {
    viewProj      : mat4x4<f32>,
    invViewProj   : mat4x4<f32>,
    lightViewProj : mat4x4<f32>,
    camPosTime    : vec4<f32>,
    sunDirFlags   : vec4<f32>,
    skyHorizon    : vec4<f32>,
    skyZenith     : vec4<f32>,
    bayTransforms : array<mat4x4<f32>, 48>,
};
struct EntityUniforms {
    model : mat4x4<f32>,
};
@group(0) @binding(0) var<uniform> u : SceneUniforms;
@group(1) @binding(0) var<uniform> ent : EntityUniforms;

struct VertIn {
    @location(0) pos     : vec3<f32>,
    @location(1) normal  : vec3<f32>,
    @location(2) uv      : vec2<f32>,
    @location(3) matBay  : vec2<f32>,
    @location(4) color   : vec3<f32>,
    @location(5) extra   : vec3<f32>,
};

@vertex
fn vsShadow(in : VertIn) -> @builtin(position) vec4<f32> {
    let slot = clamp(i32(round(in.matBay.y)), 0, 47);
    let worldM = ent.model * u.bayTransforms[slot];
    let wp = worldM * vec4<f32>(in.pos, 1.0);
    return u.lightViewProj * wp;
}
`;

const WgslBridgeShader = /* wgsl */ `
struct SceneUniforms {
    viewProj      : mat4x4<f32>,
    invViewProj   : mat4x4<f32>,
    lightViewProj : mat4x4<f32>,
    camPosTime    : vec4<f32>, // xyz = camPos, w = timeSec
    sunDirFlags   : vec4<f32>, // xyz = sunDir, w = envMode + 16*wireframe
    skyHorizon    : vec4<f32>, // rgb = horizon, w = exposure
    skyZenith     : vec4<f32>, // rgb = zenith, w = sunIntensity
    bayTransforms : array<mat4x4<f32>, 48>,
};

struct EntityUniforms {
    model : mat4x4<f32>,
};

@group(0) @binding(0) var<uniform> u : SceneUniforms;
@group(0) @binding(1) var shadowMap : texture_depth_2d;
@group(0) @binding(2) var shadowSampler : sampler_comparison;
@group(1) @binding(0) var<uniform> ent : EntityUniforms;

struct VertIn {
    @location(0) pos     : vec3<f32>,
    @location(1) normal  : vec3<f32>,
    @location(2) uv      : vec2<f32>,
    @location(3) matBay  : vec2<f32>, // x = matId, y = baySlot
    @location(4) color   : vec3<f32>,
    @location(5) extra   : vec3<f32>, // x = halfW, y = seed, z = faultedFlag
};

struct VertOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos : vec3<f32>,
    @location(1) normal   : vec3<f32>,
    @location(2) uv       : vec2<f32>,
    @location(3) matBay   : vec2<f32>,
    @location(4) color    : vec3<f32>,
    @location(5) extra    : vec3<f32>,
};

@vertex
fn vsMain(in : VertIn) -> VertOut {
    var out : VertOut;
    let slot = clamp(i32(round(in.matBay.y)), 0, 47);
    let bayM = u.bayTransforms[slot];
    let worldM = ent.model * bayM;
    let wp = worldM * vec4<f32>(in.pos, 1.0);
    let wn = normalize((worldM * vec4<f32>(in.normal, 0.0)).xyz);
    out.clipPos = u.viewProj * wp;
    out.worldPos = wp.xyz;
    out.normal = wn;
    out.uv = in.uv;
    out.matBay = in.matBay;
    out.color = in.color;
    out.extra = in.extra;
    return out;
}

struct SkyOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) ndc : vec2<f32>,
};

@vertex
fn vsSky(@builtin(vertex_index) vid : u32) -> SkyOut {
    var pos = array<vec2<f32>, 3>(
        vec2<f32>(-1.0, -1.0),
        vec2<f32>( 3.0, -1.0),
        vec2<f32>(-1.0,  3.0)
    );
    var out : SkyOut;
    out.clipPos = vec4<f32>(pos[vid], 0.9999, 1.0);
    out.ndc = pos[vid];
    return out;
}

fn hash21(p : vec2<f32>) -> f32 {
    var p3 = fract(vec3<f32>(p.x, p.y, p.x) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

fn valueNoise(p : vec2<f32>) -> f32 {
    let i = floor(p);
    let f = fract(p);
    let u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i + vec2<f32>(0.0, 0.0)), hash21(i + vec2<f32>(1.0, 0.0)), u.x),
        mix(hash21(i + vec2<f32>(0.0, 1.0)), hash21(i + vec2<f32>(1.0, 1.0)), u.x),
        u.y
    );
}

fn fbm4(p : vec2<f32>) -> f32 {
    var v = 0.0;
    var a = 0.5;
    var q = p;
    for (var i = 0; i < 4; i++) {
        v += a * valueNoise(q);
        q = q * 2.07 + vec2<f32>(17.3, 9.1);
        a *= 0.5;
    }
    return v;
}

@fragment
fn fsSky(in : SkyOut) -> @location(0) vec4<f32> {
    let farClip = u.invViewProj * vec4<f32>(in.ndc, 1.0, 1.0);
    let rayDir = normalize(farClip.xyz / farClip.w - u.camPosTime.xyz);
    let elev = clamp(rayDir.z, 0.0, 1.0);
    let sunDir = normalize(u.sunDirFlags.xyz);
    let sunD = max(dot(rayDir, sunDir), 0.0);

    // Rayleigh zenith gradient + golden Mie horizon scattering
    var skyCol = mix(u.skyHorizon.rgb, u.skyZenith.rgb, pow(elev, 0.48));
    let horizonBand = pow(1.0 - elev, 4.5);
    skyCol = mix(skyCol, u.skyHorizon.rgb * vec3<f32>(1.12, 1.02, 0.92), horizonBand * 0.65);

    // Multi-octave FBM volumetric cloud strata with sun silver-lining
    let t = u.camPosTime.w * 0.012;
    let cUv = rayDir.xy / max(0.09, rayDir.z + 0.12);
    let cloudDensity = fbm4(cUv * 1.15 + vec2<f32>(t, t * 0.35));
    let cloudShadow  = fbm4(cUv * 1.15 + vec2<f32>(t, t * 0.35) - sunDir.xy * 0.16);
    let flags = i32(round(u.sunDirFlags.w));
    let envMode = flags & 7;
    let cloudBase = select(vec3<f32>(0.97, 0.94, 0.90), vec3<f32>(0.34, 0.35, 0.39), envMode == 2);
    let cloudLit = mix(cloudBase * 0.62, cloudBase * (1.0 + pow(sunD, 5.0) * 0.45), clamp(1.15 - (cloudShadow - cloudDensity) * 3.5, 0.0, 1.0));
    let cloudMask = smoothstep(0.46, 0.78, cloudDensity) * smoothstep(0.015, 0.22, elev) * 0.62;
    skyCol = mix(skyCol, cloudLit, cloudMask);

    // Crisp sun disc + warm atmospheric halo
    let sunCol = select(vec3<f32>(1.0, 0.88, 0.66), vec3<f32>(1.0, 0.45, 0.22), envMode == 2);
    skyCol += sunCol * (pow(sunD, 10.0) * 0.28 + pow(sunD, 75.0) * 0.45 + pow(sunD, 700.0) * 3.2) * u.skyZenith.w * 0.42;

    // Subtle distant coastal mountain silhouette ridge near horizon
    let az = atan2(rayDir.y, rayDir.x);
    let ridgeH = (0.012 + 0.018 * valueNoise(vec2<f32>(az * 4.5, 1.3)) + 0.008 * valueNoise(vec2<f32>(az * 14.0, 2.7))) * smoothstep(0.15, 0.65, abs(rayDir.x));
    if (rayDir.z > -0.02 && rayDir.z < ridgeH) {
        skyCol = mix(u.skyHorizon.rgb * 0.72, skyCol, 0.38);
    }

    let x = skyCol * u.skyHorizon.w;
    let ac = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
    return vec4<f32>(pow(clamp(ac, vec3<f32>(0.0), vec3<f32>(1.0)), vec3<f32>(1.0 / 2.2)), 1.0);
}

fn sampleSunShadow(worldPos : vec3<f32>, N : vec3<f32>, L : vec3<f32>) -> f32 {
    let biasedPos = worldPos + N * 0.18;
    let sc = u.lightViewProj * vec4<f32>(biasedPos, 1.0);
    let proj = sc.xyz / sc.w;
    let uvRaw = vec2<f32>(proj.x * 0.5 + 0.5, 0.5 - proj.y * 0.5);
    let uv = clamp(uvRaw, vec2<f32>(0.002), vec2<f32>(0.998));
    let texel = 1.0 / 2048.0;
    let bias = max(0.0005, 0.0018 * (1.0 - max(dot(N, L), 0.0)));
    let d = clamp(proj.z - bias, 0.0001, 0.9999);

    // 4-tap PCF in unconditional uniform control flow
    let s0 = textureSampleCompare(shadowMap, shadowSampler, uv + vec2<f32>(-texel, -texel), d);
    let s1 = textureSampleCompare(shadowMap, shadowSampler, uv + vec2<f32>( texel, -texel), d);
    let s2 = textureSampleCompare(shadowMap, shadowSampler, uv + vec2<f32>(-texel,  texel), d);
    let s3 = textureSampleCompare(shadowMap, shadowSampler, uv + vec2<f32>( texel,  texel), d);
    let pcf = 0.25 * (s0 + s1 + s2 + s3);

    let inBounds = step(0.002, uvRaw.x) * step(uvRaw.x, 0.998) * step(0.002, uvRaw.y) * step(uvRaw.y, 0.998) * step(0.0, proj.z) * step(proj.z, 1.0);
    return mix(1.0, pcf, inBounds);
}

fn aaMask(dist : f32, halfW : f32, fw : f32) -> f32 {
    let w = max(fw, 0.012);
    return 1.0 - smoothstep(halfW - w, halfW + w, abs(dist));
}

fn evalHighwayMarkings(sM : f32, latM : f32, halfW : f32, fwU : f32, fwS : f32, envMode : i32) -> vec4<f32> {
    var col = vec3<f32>(0.0);
    var alpha = 0.0;
    let whiteP  = vec3<f32>(0.93, 0.92, 0.89);
    let yellowP = vec3<f32>(0.96, 0.74, 0.14);
    let dashOn = select(0.0, 1.0, fract(sM * 0.085) < 0.36);

    if (halfW < 4.5) {
        let rampEdge = max(aaMask(latM - (halfW - 0.22), 0.06, fwU), aaMask(latM + (halfW - 0.22), 0.06, fwU));
        let rampDash = aaMask(latM, 0.05, fwU) * dashOn;
        if (rampEdge > alpha) { col = vec3<f32>(0.22, 0.88, 0.98); alpha = rampEdge; }
        if (rampDash > alpha) { col = whiteP; alpha = rampDash; }
        return vec4<f32>(col, alpha);
    }

    let medY = max(aaMask(latM - 0.58, 0.06, fwU), aaMask(latM + 0.58, 0.06, fwU));
    if (medY > alpha) { col = yellowP; alpha = medY; }

    if (halfW > 10.2) {
        let lane1 = max(aaMask(latM - 4.72, 0.06, fwU), aaMask(latM + 4.72, 0.06, fwU)) * dashOn;
        let lane2 = max(aaMask(latM - 8.10, 0.055, fwU), aaMask(latM + 8.10, 0.055, fwU)) * dashOn;
        let aLane = max(lane1, lane2);
        if (aLane > alpha) { col = whiteP; alpha = aLane; }
    } else {
        let laneB = max(aaMask(latM - 4.72, 0.06, fwU), aaMask(latM + 4.72, 0.06, fwU)) * dashOn;
        if (laneB > alpha) { col = whiteP; alpha = laneB; }
    }

    let edgeOff = halfW - 0.52;
    let aEdge = max(aaMask(latM - edgeOff, 0.07, fwU), aaMask(latM + edgeOff, 0.07, fwU));
    if (aEdge > alpha) { col = whiteP; alpha = aEdge; }

    let cyc = (fract(sM / 55.0) - 0.5) * 55.0;
    if (abs(cyc) < 2.2 && abs(latM) > 1.2 && abs(latM) < halfW - 1.1) {
        let dirSign = select(1.0, -1.0, latM < 0.0);
        let ls = cyc * dirSign;
        let laneRel = abs(latM);
        var laneC = 2.675;
        if (laneRel > 8.10) { laneC = 9.55; }
        else if (laneRel > 4.72) { laneC = 6.60; }
        let lu = laneRel - laneC;
        let stem = aaMask(lu, 0.11, fwU) * select(0.0, 1.0, ls > -1.4 && ls < 0.6);
        let headT = clamp((1.6 - ls) / 1.1, 0.0, 1.0);
        let head = select(0.0, 1.0, ls >= 0.45 && ls <= 1.6 && abs(lu) < headT * 0.48);
        let aArr = max(stem, head);
        if (aArr > alpha) { col = whiteP; alpha = aArr; }
    }

    if (envMode == 3) {
        let fade = valueNoise(vec2<f32>(sM * 0.45, latM * 0.45));
        alpha *= smoothstep(0.28, 0.72, fade) * 0.65;
    }

    return vec4<f32>(col, clamp(alpha, 0.0, 1.0));
}

fn evalDeckZApprox(x : f32) -> f32 {
    let ax = abs(x);
    if (ax <= 420.0) {
        return 34.5 + 9.5 * cos((ax / 420.0) * 1.5707963);
    }
    let t = min(1.0, (ax - 420.0) / 220.0);
    let sm = t * t * (3.0 - 2.0 * t);
    return 34.5 - 6.5 * sm;
}

@fragment
fn fsMain(in : VertOut) -> @location(0) vec4<f32> {
    // Hoist ALL screen-space derivatives & textureSampleCompare calls in uniform control flow!
    let fwS = fwidth(in.uv.x);
    let fwU = fwidth(in.uv.y);

    let N = normalize(in.normal);
    let V = normalize(u.camPosTime.xyz - in.worldPos);
    let L = normalize(u.sunDirFlags.xyz);
    let H = normalize(L + V);
    let sunShadow = sampleSunShadow(in.worldPos, N, L);

    let flags = i32(round(u.sunDirFlags.w));
    let envMode = flags & 7; // 0=Traffic, 1=Seismic, 2=Kamikaze, 3=Abandoned
    let wireMode = (flags >> 4) & 1;
    let matId = i32(round(in.matBay.x));

    var albedo = in.color;
    var roughness = 0.65;
    var metallic = 0.0;
    var emissive = vec3<f32>(0.0);
    var ao = 1.0;

    if (matId == 0) {
        // Tactile Multi-Scale Asphalt + Tire Polish Tracks + Oil Sheen + Analytic Lane Paint
        let micro = valueNoise(in.worldPos.xy * 6.5) * 0.032 + valueNoise(in.worldPos.xy * 1.7) * 0.030;
        let patchN = valueNoise(in.worldPos.xy * 0.14);
        let tireTrack = exp(-pow(sin(in.uv.y * 0.92), 2.0) * 3.5);
        albedo = vec3<f32>(0.105, 0.110, 0.120) * (0.90 + patchN * 0.20 - tireTrack * 0.16) + vec3<f32>(micro);
        roughness = clamp(0.84 - tireTrack * 0.34 - micro * 1.5, 0.26, 0.92);

        let mark = evalHighwayMarkings(in.uv.x, in.uv.y, in.extra.x, fwU, fwS, envMode);
        albedo = mix(albedo, mark.rgb, mark.a);
        roughness = mix(roughness, 0.36, mark.a);

        if (envMode == 3) {
            let mossN = valueNoise(in.worldPos.xy * 0.16);
            if (mossN > 0.56) {
                albedo = mix(albedo, vec3<f32>(0.14, 0.27, 0.12), smoothstep(0.56, 0.78, mossN) * 0.85);
            }
            let crackN = abs(valueNoise(in.worldPos.xy * 0.42 + vec2<f32>(in.extra.y, 0.0)) - 0.5);
            if (crackN < 0.024) {
                albedo *= 0.25;
                if (in.extra.z > 0.5) {
                    emissive = vec3<f32>(0.95, 0.32, 0.10) * 0.85;
                }
            }
        }
    } else if (matId == 1 || matId == 4) {
        // Painted Structural Steel with Panel Plate Seams & Riveted Grain
        metallic = 0.62;
        roughness = 0.38;
        let pGrid = max(abs(fract(in.worldPos.x * 0.35) - 0.5), abs(fract(in.worldPos.z * 0.35) - 0.5));
        let seam = smoothstep(0.46, 0.495, pGrid);
        let grain = valueNoise(vec2<f32>(in.worldPos.x * 0.6 + in.worldPos.y * 0.6, in.worldPos.z * 0.6));
        albedo *= (0.90 + grain * 0.16) * (1.0 - seam * 0.18);
        ao *= 1.0 - seam * 0.22;
        if (envMode == 3) {
            let rust = valueNoise(in.worldPos.xy * 0.18 + vec2<f32>(0.0, in.worldPos.z * 0.22));
            albedo = mix(albedo, vec3<f32>(0.36, 0.20, 0.12), smoothstep(0.42, 0.72, rust) * 0.78);
            roughness = 0.78;
            metallic = 0.25;
        }
    } else if (matId == 2) {
        // Galvanized Helical Wire-Rope Cables
        metallic = 0.88;
        roughness = 0.25;
        let strand = sin((in.worldPos.x + in.worldPos.z) * 14.0) * 0.04;
        albedo *= 0.96 + strand;
        if (envMode == 3) {
            albedo = mix(albedo, vec3<f32>(0.38, 0.24, 0.16), 0.55);
            roughness = 0.65;
        }
    } else if (matId == 3 || matId == 18) {
        // Architectural Formwork Concrete + Coastal Salt-Water Weathering near Sea Level
        let cN = valueNoise(in.worldPos.xy * 0.32 + in.worldPos.z * 0.22);
        let formSeam = smoothstep(0.47, 0.495, abs(fract(in.worldPos.x * 0.28) - 0.5));
        let wetZone = smoothstep(11.0, 1.0, in.worldPos.z);
        albedo = in.color * (0.86 + cN * 0.22 - formSeam * 0.12) * mix(1.0, 0.62, wetZone);
        roughness = mix(0.86, 0.34, wetZone);
        if (envMode == 3) {
            let moss = valueNoise(in.worldPos.xy * 0.14 + vec2<f32>(in.worldPos.z * 0.1, 0.0));
            albedo = mix(albedo, vec3<f32>(0.18, 0.28, 0.15), smoothstep(0.50, 0.75, moss) * 0.70);
        }
    } else if (matId == 5) {
        // Deep Strait Ocean Water (FBM Gerstner Normals + Depth Bathymetry + Specular Sun Glitter)
        let t = u.camPosTime.w;
        let pW = in.worldPos.xy;
        let w1 = fbm4(pW * 0.075 + vec2<f32>(t * 0.38, t * 0.16));
        let w2 = fbm4(pW * 0.22 - vec2<f32>(t * 0.26, t * 0.44));
        let w3 = valueNoise(pW * 0.95 + vec2<f32>(t * 0.9, -t * 0.6));
        let waveN = normalize(vec3<f32>((w1 - 0.5) * 0.32 + (w3 - 0.5) * 0.10, (w2 - 0.5) * 0.32 - (w3 - 0.5) * 0.10, 1.0));
        let fresnel = pow(1.0 - max(dot(waveN, V), 0.0), 4.2);
        let refDir = reflect(-V, waveN);
        let skyRef = mix(u.skyHorizon.rgb, u.skyZenith.rgb, clamp(refDir.z * 1.45, 0.0, 1.0));
        let sunSpec = pow(max(dot(waveN, normalize(L + V)), 0.0), 320.0) * 4.5;

        let dTower1 = length(pW - vec2<f32>(-260.0, 0.0));
        let dTower2 = length(pW - vec2<f32>( 260.0, 0.0));
        let pierFoam = smoothstep(34.0, 21.0, min(dTower1, dTower2)) * (0.45 + 0.55 * w2);
        let shoreFoam = smoothstep(392.0, 412.0, abs(pW.x)) * (0.35 + 0.65 * w1);
        let foam = clamp(pierFoam + shoreFoam, 0.0, 0.80);

        let shallowT = smoothstep(300.0, 415.0, abs(pW.x));
        let deepSea = select(vec3<f32>(0.018, 0.085, 0.145), vec3<f32>(0.015, 0.06, 0.095), envMode == 2);
        let coastalSea = vec3<f32>(0.035, 0.165, 0.205);
        let baseSea = mix(deepSea, coastalSea, shallowT) * (0.65 + 0.35 * sunShadow);
        var waterCol = mix(baseSea, skyRef, clamp(fresnel * 0.90 + 0.10, 0.0, 1.0)) + vec3<f32>(1.0, 0.90, 0.72) * sunSpec * u.skyZenith.w * 0.52 * sunShadow;
        waterCol = mix(waterCol, vec3<f32>(0.80, 0.86, 0.90), foam * 0.70);

        let distW = length(u.camPosTime.xyz - in.worldPos);
        let fogW = 1.0 - exp(-distW * 0.00072);
        waterCol = mix(waterCol, u.skyHorizon.rgb, clamp(fogW * 0.85, 0.0, 0.92));
        let xw = waterCol * u.skyHorizon.w;
        let acw = (xw * (2.51 * xw + 0.03)) / (xw * (2.43 * xw + 0.59) + 0.14);
        return vec4<f32>(pow(clamp(acw, vec3<f32>(0.0), vec3<f32>(1.0)), vec3<f32>(1.0 / 2.2)), 1.0);
    } else if (matId == 6 || matId == 7) {
        // Stratified Coastal Cliff Rock & Grass Scrub
        let n1 = fbm4(in.worldPos.xy * 0.05);
        let strata = sin(in.worldPos.z * 0.85 + n1 * 4.5) * 0.08;
        albedo = in.color * (0.76 + n1 * 0.38 + strata);
        roughness = 0.94;
    } else if (matId == 8 || matId == 9) {
        let nL = valueNoise(in.worldPos.xy * 0.65 + in.worldPos.z * 0.4);
        albedo = in.color * (0.76 + nL * 0.45);
        roughness = 0.88;
    } else if (matId == 10 || matId == 14 || matId == 15 || matId == 17) {
        let boost = select(2.8, 0.25, envMode == 3 && matId == 10);
        emissive = in.color * boost;
    } else if (matId == 11) {
        roughness = 0.38;
        if (envMode == 3) { albedo *= 0.68; }
    } else if (matId == 12 || matId == 13 || matId == 16) {
        // Automotive Clearcoat Paint / Tinted Glass / Aircraft Aluminum
        metallic = select(0.68, 0.92, matId == 13 || matId == 16);
        roughness = select(0.18, 0.08, matId == 13);
    }

    if (wireMode == 1) {
        albedo = mix(albedo, vec3<f32>(0.18, 0.72, 0.92), 0.35);
    }

    // Bottom-Deck Shaded Gallery Ambient Occlusion + Warm Repeating Ceiling Fixtures
    let topZ = evalDeckZApprox(in.worldPos.x);
    let inGallery = step(abs(in.worldPos.x), 422.0) * step(abs(in.worldPos.y), 12.2) * smoothstep(topZ - 0.5, topZ - 2.2, in.worldPos.z) * smoothstep(topZ - 9.0, topZ - 7.0, in.worldPos.z);
    ao *= mix(1.0, 0.62, inGallery);

    var galleryLight = vec3<f32>(0.0);
    if (envMode != 3 && inGallery > 0.01) {
        let bayCellX = (fract((in.worldPos.x + 420.0) / 26.25) - 0.5) * 26.25;
        let distLampL = length(vec3<f32>(bayCellX, in.worldPos.y + 4.5, in.worldPos.z - (topZ - 1.2)));
        let distLampR = length(vec3<f32>(bayCellX, in.worldPos.y - 4.5, in.worldPos.z - (topZ - 1.2)));
        let att = 1.0 / (1.0 + 0.032 * distLampL * distLampL) + 1.0 / (1.0 + 0.032 * distLampR * distLampR);
        galleryLight = vec3<f32>(1.0, 0.80, 0.50) * att * 1.45 * inGallery;
    }

    // Cook-Torrance PBR Direct Sun (with 2048x2048 PCF Shadow Map!) + Sky Bounce + Metallic Specular Reflection
    let NdotL = max(dot(N, L), 0.0);
    let NdotV = max(dot(N, V), 0.001);
    let NdotH = max(dot(N, H), 0.0);
    let f0 = mix(vec3<f32>(0.04), albedo, metallic);
    let F = f0 + (vec3<f32>(1.0) - f0) * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    let a = roughness * roughness;
    let a2 = a * a;
    let denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    let D = a2 / max(3.14159 * denom * denom, 0.0001);
    let spec = (D * F) / max(4.0 * NdotL * NdotV, 0.05);

    let refDirM = reflect(-V, N);
    let envRef = mix(u.skyHorizon.rgb * 0.55, u.skyZenith.rgb * 1.15, clamp(refDirM.z * 0.5 + 0.5, 0.0, 1.0));
    let sunTint = select(vec3<f32>(1.0, 0.94, 0.84), vec3<f32>(1.0, 0.62, 0.38), envMode == 2);
    let sunCol = sunTint * u.skyZenith.w * sunShadow;
    let skyBounce = mix(vec3<f32>(0.13, 0.14, 0.15), u.skyHorizon.rgb * 0.56, N.z * 0.5 + 0.5) * ao;

    var lit = albedo * (1.0 - metallic) * (sunCol * NdotL + skyBounce + galleryLight)
            + (spec * sunCol * NdotL)
            + (envRef * F * (1.0 - roughness) * 0.55 * ao)
            + emissive;

    // Atmospheric Aerial Perspective Haze
    let distM = length(u.camPosTime.xyz - in.worldPos);
    let fogRate = select(0.00062, 0.00115, envMode == 2);
    let fog = 1.0 - exp(-distM * fogRate);
    lit = mix(lit, u.skyHorizon.rgb, clamp(fog * 0.80, 0.0, 0.88));

    let x = lit * u.skyHorizon.w;
    let ac = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
    return vec4<f32>(pow(clamp(ac, vec3<f32>(0.0), vec3<f32>(1.0)), vec3<f32>(1.0 / 2.2)), 1.0);
}
`;

//------------------------------------------------------------------------------------------------------------------------
//                                  WEBGL2 FALLBACK SHADERS (PARITY WITH WEBGPU)
//------------------------------------------------------------------------------------------------------------------------

const GlslVert = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in vec2 aMatBay;
layout(location = 4) in vec3 aColor;
layout(location = 5) in vec3 aExtra;

uniform mat4 uViewProj;
uniform mat4 uEntityModel;
uniform mat4 uBayTransforms[48];

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUv;
out vec2 vMatBay;
out vec3 vColor;
out vec3 vExtra;

void main() {
    int slot = clamp(int(floor(aMatBay.y + 0.5)), 0, 47);
    mat4 worldM = uEntityModel * uBayTransforms[slot];
    vec4 wp = worldM * vec4(aPos, 1.0);
    gl_Position = uViewProj * wp;
    vWorldPos = wp.xyz;
    vNormal = normalize((worldM * vec4(aNormal, 0.0)).xyz);
    vUv = aUv;
    vMatBay = aMatBay;
    vColor = aColor;
    vExtra = aExtra;
}`;

const GlslFrag = `#version 300 es
precision highp float;
uniform vec4 uCamPosTime;
uniform vec4 uSunDirFlags;
uniform vec4 uSkyHorizon;
uniform vec4 uSkyZenith;

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;
in vec2 vMatBay;
in vec3 vColor;
in vec3 vExtra;
out vec4 fragColor;

float hash21(vec2 p) {
    vec3 p3 = fract(vec3(p.x, p.y, p.x) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float valueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i + vec2(0.0, 0.0)), hash21(i + vec2(1.0, 0.0)), u.x),
        mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), u.x),
        u.y
    );
}

float aaMask(float dist, float hw, float fw) {
    float w = max(fw, 0.012);
    return 1.0 - smoothstep(hw - w, hw + w, abs(dist));
}

vec4 evalHighwayMarkings(float sM, float latM, float halfW, float fwU, float fwS, int envMode) {
    vec3 col = vec3(0.0);
    float alpha = 0.0;
    vec3 whiteP = vec3(0.93, 0.92, 0.89);
    vec3 yellowP = vec3(0.96, 0.74, 0.14);
    float dashOn = fract(sM * 0.085) < 0.36 ? 1.0 : 0.0;

    if (halfW < 4.5) {
        float rampEdge = max(aaMask(latM - (halfW - 0.22), 0.06, fwU), aaMask(latM + (halfW - 0.22), 0.06, fwU));
        float rampDash = aaMask(latM, 0.05, fwU) * dashOn;
        if (rampEdge > alpha) { col = vec3(0.22, 0.88, 0.98); alpha = rampEdge; }
        if (rampDash > alpha) { col = whiteP; alpha = rampDash; }
        return vec4(col, alpha);
    }

    float medY = max(aaMask(latM - 0.58, 0.06, fwU), aaMask(latM + 0.58, 0.06, fwU));
    if (medY > alpha) { col = yellowP; alpha = medY; }

    if (halfW > 10.2) {
        float lane1 = max(aaMask(latM - 4.72, 0.06, fwU), aaMask(latM + 4.72, 0.06, fwU)) * dashOn;
        float lane2 = max(aaMask(latM - 8.10, 0.055, fwU), aaMask(latM + 8.10, 0.055, fwU)) * dashOn;
        float aLane = max(lane1, lane2);
        if (aLane > alpha) { col = whiteP; alpha = aLane; }
    } else {
        float laneB = max(aaMask(latM - 4.72, 0.06, fwU), aaMask(latM + 4.72, 0.06, fwU)) * dashOn;
        if (laneB > alpha) { col = whiteP; alpha = laneB; }
    }

    float edgeOff = halfW - 0.52;
    float aEdge = max(aaMask(latM - edgeOff, 0.07, fwU), aaMask(latM + edgeOff, 0.07, fwU));
    if (aEdge > alpha) { col = whiteP; alpha = aEdge; }

    float cyc = (fract(sM / 55.0) - 0.5) * 55.0;
    if (abs(cyc) < 2.2 && abs(latM) > 1.2 && abs(latM) < halfW - 1.1) {
        float dirSign = latM < 0.0 ? -1.0 : 1.0;
        float ls = cyc * dirSign;
        float laneRel = abs(latM);
        float laneC = laneRel > 8.10 ? 9.55 : (laneRel > 4.72 ? 6.60 : 2.675);
        float lu = laneRel - laneC;
        float stem = aaMask(lu, 0.11, fwU) * ((ls > -1.4 && ls < 0.6) ? 1.0 : 0.0);
        float headT = clamp((1.6 - ls) / 1.1, 0.0, 1.0);
        float head = (ls >= 0.45 && ls <= 1.6 && abs(lu) < headT * 0.48) ? 1.0 : 0.0;
        float aArr = max(stem, head);
        if (aArr > alpha) { col = whiteP; alpha = aArr; }
    }
    if (envMode == 3) {
        float fade = valueNoise(vec2(sM * 0.45, latM * 0.45));
        alpha *= smoothstep(0.28, 0.72, fade) * 0.65;
    }
    return vec4(col, clamp(alpha, 0.0, 1.0));
}

void main() {
    float fwS = fwidth(vUv.x);
    float fwU = fwidth(vUv.y);
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPosTime.xyz - vWorldPos);
    vec3 L = normalize(uSunDirFlags.xyz);
    vec3 H = normalize(L + V);
    int flags = int(floor(uSunDirFlags.w + 0.5));
    int envMode = flags & 7;
    int matId = int(floor(vMatBay.x + 0.5));

    vec3 albedo = vColor;
    float roughness = 0.65;
    float metallic = 0.0;
    vec3 emissive = vec3(0.0);

    if (matId == 0) {
        float grain = valueNoise(vWorldPos.xy * 1.8) * 0.045 + valueNoise(vWorldPos.xy * 0.35) * 0.025;
        float wear = 1.0 - 0.14 * exp(-pow(abs(vUv.y) * 0.14, 2.0));
        albedo = vec3(0.115, 0.120, 0.130) * wear + vec3(grain);
        roughness = 0.78 - grain;
        vec4 mark = evalHighwayMarkings(vUv.x, vUv.y, vExtra.x, fwU, fwS, envMode);
        albedo = mix(albedo, mark.rgb, mark.a);
        roughness = mix(roughness, 0.42, mark.a);
        if (envMode == 3) {
            float mossN = valueNoise(vWorldPos.xy * 0.16);
            if (mossN > 0.56) albedo = mix(albedo, vec3(0.14, 0.27, 0.12), smoothstep(0.56, 0.78, mossN) * 0.85);
            float crackN = abs(valueNoise(vWorldPos.xy * 0.42 + vec2(vExtra.y, 0.0)) - 0.5);
            if (crackN < 0.024) {
                albedo *= 0.25;
                if (vExtra.z > 0.5) emissive = vec3(0.95, 0.32, 0.10) * 0.85;
            }
        }
    } else if (matId == 1 || matId == 4) {
        metallic = 0.62;
        roughness = 0.38;
        albedo *= 0.90 + valueNoise(vec2(vWorldPos.x * 0.25, vWorldPos.z * 0.25)) * 0.18;
        if (envMode == 3) {
            float rust = valueNoise(vWorldPos.xy * 0.18 + vec2(0.0, vWorldPos.z * 0.22));
            albedo = mix(albedo, vec3(0.36, 0.20, 0.12), smoothstep(0.42, 0.72, rust) * 0.78);
            roughness = 0.78; metallic = 0.25;
        }
    } else if (matId == 2) {
        metallic = 0.88; roughness = 0.25;
        if (envMode == 3) { albedo = mix(albedo, vec3(0.38, 0.24, 0.16), 0.55); roughness = 0.65; }
    } else if (matId == 3 || matId == 18) {
        albedo = vColor * (0.86 + valueNoise(vWorldPos.xy * 0.22 + vWorldPos.z * 0.18) * 0.24);
        roughness = 0.86;
        if (envMode == 3) {
            float moss = valueNoise(vWorldPos.xy * 0.14 + vec2(vWorldPos.z * 0.1, 0.0));
            albedo = mix(albedo, vec3(0.18, 0.28, 0.15), smoothstep(0.50, 0.75, moss) * 0.70);
        }
    } else if (matId == 5) {
        float t = uCamPosTime.w;
        float w1 = valueNoise(vWorldPos.xy * 0.08 + vec2(t * 0.35, t * 0.15));
        float w2 = valueNoise(vWorldPos.xy * 0.24 - vec2(t * 0.25, t * 0.42));
        vec3 waveN = normalize(vec3((w1 - 0.5) * 0.24, (w2 - 0.5) * 0.24, 1.0));
        float fresnel = pow(1.0 - max(dot(waveN, V), 0.0), 4.0);
        vec3 refDir = reflect(-V, waveN);
        vec3 skyRef = mix(uSkyHorizon.rgb, uSkyZenith.rgb, clamp(refDir.z * 1.4, 0.0, 1.0));
        float sunSpec = pow(max(dot(waveN, normalize(L + V)), 0.0), 220.0) * 3.2;
        vec3 waterCol = mix(vec3(0.03, 0.13, 0.20), skyRef, clamp(fresnel * 0.88 + 0.12, 0.0, 1.0)) + vec3(1.0, 0.90, 0.72) * sunSpec * uSkyZenith.w * 0.45;
        float fogW = 1.0 - exp(-length(uCamPosTime.xyz - vWorldPos) * 0.00085);
        waterCol = mix(waterCol, uSkyHorizon.rgb, clamp(fogW * 0.82, 0.0, 0.90));
        vec3 xw = waterCol * uSkyHorizon.w;
        fragColor = vec4(pow(clamp((xw * (2.51 * xw + 0.03)) / (xw * (2.43 * xw + 0.59) + 0.14), vec3(0.0), vec3(1.0)), vec3(1.0 / 2.2)), 1.0);
        return;
    } else if (matId == 6 || matId == 7) {
        albedo = vColor * (0.78 + valueNoise(vWorldPos.xy * 0.045) * 0.34);
        roughness = 0.94;
    } else if (matId == 8 || matId == 9) {
        albedo = vColor * (0.76 + valueNoise(vWorldPos.xy * 0.65 + vWorldPos.z * 0.4) * 0.45);
        roughness = 0.88;
    } else if (matId == 10 || matId == 14 || matId == 15 || matId == 17) {
        emissive = vColor * ((envMode == 3 && matId == 10) ? 0.25 : 2.8);
    } else if (matId == 12 || matId == 13 || matId == 16) {
        metallic = (matId == 13 || matId == 16) ? 0.92 : 0.68;
        roughness = (matId == 13) ? 0.08 : 0.18;
    }

    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.001);
    float NdotH = max(dot(N, H), 0.0);
    vec3 f0 = mix(vec3(0.04), albedo, metallic);
    vec3 F = f0 + (vec3(1.0) - f0) * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    float a = roughness * roughness;
    float a2 = a * a;
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    vec3 spec = ((a2 / max(3.14159 * denom * denom, 0.0001)) * F) / max(4.0 * NdotL * NdotV, 0.05);

    vec3 sunCol = (envMode == 2 ? vec3(1.0, 0.62, 0.38) : vec3(1.0, 0.94, 0.84)) * uSkyZenith.w;
    vec3 skyBounce = mix(vec3(0.13, 0.14, 0.15), uSkyHorizon.rgb * 0.56, N.z * 0.5 + 0.5);
    vec3 lit = albedo * (1.0 - metallic) * (sunCol * NdotL + skyBounce) + spec * sunCol * NdotL + emissive;
    float fog = 1.0 - exp(-length(uCamPosTime.xyz - vWorldPos) * 0.00062);
    lit = mix(lit, uSkyHorizon.rgb, clamp(fog * 0.80, 0.0, 0.88));
    vec3 x = lit * uSkyHorizon.w;
    fragColor = vec4(pow(clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), vec3(0.0), vec3(1.0)), vec3(1.0 / 2.2)), 1.0);
}`;

export class Level1BridgeRenderer
{
    constructor(canvasEl, onBackendStatus)
    {
        this.canvasEl = canvasEl;
        this.onBackendStatus = onBackendStatus;
        this.backend = "init";
        this.gpuMeshes = new Map();
        this.wireframe = false;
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
                    this.ctx = this.canvasEl.getContext("webgpu");
                    this.format = navigator.gpu.getPreferredCanvasFormat();
                    this.ctx.configure({ device: this.device, format: this.format, alphaMode: "opaque" });
                    const ok = await this._initWebGpu();
                    if (ok)
                    {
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
        this.sceneUniformBuf = d.createBuffer({
            size: 3584, // 848 floats = 3392 bytes, aligned up cleanly
            usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST,
        });
        this.entityUniformBuf = d.createBuffer({
            size: 256 * 256,
            usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST,
        });

        // 2048x2048 Directional Sun Shadow Map Texture & Comparison Sampler
        this.shadowTex = d.createTexture({
            size: [2048, 2048],
            format: "depth32float",
            usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING,
        });
        this.shadowView = this.shadowTex.createView();
        this.shadowSampler = d.createSampler({
            compare: "less",
            magFilter: "linear",
            minFilter: "linear",
        });

        const shadowMod = d.createShaderModule({ code: WgslShadowVert });
        const mainMod   = d.createShaderModule({ code: WgslBridgeShader });
        for (const [tag, mod] of [["shadow", shadowMod], ["main", mainMod]])
        {
            const info = await mod.getCompilationInfo();
            const errs = info.messages.filter((m) => m.type === "error");
            if (errs.length > 0)
            {
                console.error(`WGSL ${tag} shader error:`, errs);
                return false;
            }
        }

        this.shadowSceneBgl = d.createBindGroupLayout({
            entries: [{ binding: 0, visibility: GPUShaderStage.VERTEX, buffer: { type: "uniform" } }],
        });
        this.sceneBgl = d.createBindGroupLayout({
            entries: [
                { binding: 0, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: { type: "uniform" } },
                { binding: 1, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: "depth" } },
                { binding: 2, visibility: GPUShaderStage.FRAGMENT, sampler: { type: "comparison" } },
            ],
        });
        this.entityBgl = d.createBindGroupLayout({
            entries: [{ binding: 0, visibility: GPUShaderStage.VERTEX, buffer: { type: "uniform", hasDynamicOffset: true } }],
        });

        const shadowPipeLayout = d.createPipelineLayout({ bindGroupLayouts: [this.shadowSceneBgl, this.entityBgl] });
        const mainPipeLayout   = d.createPipelineLayout({ bindGroupLayouts: [this.sceneBgl, this.entityBgl] });

        this.shadowSceneBindGroup = d.createBindGroup({
            layout: this.shadowSceneBgl,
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
        this.entityBindGroup = d.createBindGroup({
            layout: this.entityBgl,
            entries: [{ binding: 0, resource: { buffer: this.entityUniformBuf, size: 64 } }],
        });

        const vertexLayout = [{
            arrayStride: 64,
            attributes: [
                { shaderLocation: 0, offset: 0,  format: "float32x3" },
                { shaderLocation: 1, offset: 12, format: "float32x3" },
                { shaderLocation: 2, offset: 24, format: "float32x2" },
                { shaderLocation: 3, offset: 32, format: "float32x2" },
                { shaderLocation: 4, offset: 40, format: "float32x3" },
                { shaderLocation: 5, offset: 52, format: "float32x3" },
            ],
        }];

        this.shadowPipeline = d.createRenderPipeline({
            layout: shadowPipeLayout,
            vertex: { module: shadowMod, entryPoint: "vsShadow", buffers: vertexLayout },
            primitive: { topology: "triangle-list", cullMode: "back" },
            depthStencil: {
                depthWriteEnabled: true,
                depthCompare: "less",
                format: "depth32float",
                depthBias: 2,
                depthBiasSlopeScale: 2.0,
            },
        });

        this.skyPipeline = d.createRenderPipeline({
            layout: mainPipeLayout,
            vertex: { module: mainMod, entryPoint: "vsSky" },
            fragment: { module: mainMod, entryPoint: "fsSky", targets: [{ format: this.format }] },
            primitive: { topology: "triangle-list" },
            depthStencil: { depthWriteEnabled: false, depthCompare: "less-equal", format: "depth24plus" },
        });

        this.mainPipeline = d.createRenderPipeline({
            layout: mainPipeLayout,
            vertex: { module: mainMod, entryPoint: "vsMain", buffers: vertexLayout },
            fragment: { module: mainMod, entryPoint: "fsMain", targets: [{ format: this.format }] },
            primitive: { topology: "triangle-list", cullMode: "back" },
            depthStencil: { depthWriteEnabled: true, depthCompare: "less", format: "depth24plus" },
        });

        const identity = new Float32Array([1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]);
        d.queue.writeBuffer(this.entityUniformBuf, 0, identity);
        return true;
    }

    _compileGl(gl, type, src)
    {
        const s = gl.createShader(type);
        gl.shaderSource(s, src);
        gl.compileShader(s);
        if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
        return s;
    }

    _initWebGl2()
    {
        const gl = this.gl;
        const p = gl.createProgram();
        gl.attachShader(p, this._compileGl(gl, gl.VERTEX_SHADER, GlslVert));
        gl.attachShader(p, this._compileGl(gl, gl.FRAGMENT_SHADER, GlslFrag));
        gl.linkProgram(p);
        if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p));
        this.glProg = p;
    }

    uploadScenePack(scenePack)
    {
        this.uploadMesh("bridge", scenePack.staticBridgeGpu);
        for (const [k, gpu] of Object.entries(scenePack.vehicleMeshes))
        {
            this.uploadMesh(k, gpu);
        }
        if (scenePack.constructionMeshes)
        {
            for (const [k, gpu] of Object.entries(scenePack.constructionMeshes))
            {
                this.uploadMesh(k, gpu);
            }
        }
        this.uploadMesh("planes", scenePack.planeMesh);
        this.uploadMesh("ship", scenePack.vesselMesh);
    }

    uploadMesh(key, gpuData)
    {
        const old = this.gpuMeshes.get(key);
        if (this.backend === "WebGPU")
        {
            old?.vbo?.destroy();
            old?.ibo?.destroy();
            const d = this.device;
            const vbo = d.createBuffer({ size: gpuData.vertexData.byteLength, usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST });
            d.queue.writeBuffer(vbo, 0, gpuData.vertexData);
            const ibo = d.createBuffer({
                size: Math.ceil(gpuData.indices.byteLength / 4) * 4,
                usage: GPUBufferUsage.INDEX | GPUBufferUsage.COPY_DST,
            });
            d.queue.writeBuffer(ibo, 0, gpuData.indices);
            this.gpuMeshes.set(key, { vbo, ibo, indexCount: gpuData.indices.length, indexFormat: gpuData.indexFormat });
        }
        else if (this.backend === "WebGL2")
        {
            const gl = this.gl;
            if (old) { gl.deleteVertexArray(old.vao); gl.deleteBuffer(old.vbo); gl.deleteBuffer(old.ibo); }
            const vao = gl.createVertexArray();
            const vbo = gl.createBuffer();
            const ibo = gl.createBuffer();
            gl.bindVertexArray(vao);
            gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
            gl.bufferData(gl.ARRAY_BUFFER, gpuData.vertexData, gl.STATIC_DRAW);
            const stride = 64;
            gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, stride, 0);
            gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, stride, 12);
            gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 2, gl.FLOAT, false, stride, 24);
            gl.enableVertexAttribArray(3); gl.vertexAttribPointer(3, 2, gl.FLOAT, false, stride, 32);
            gl.enableVertexAttribArray(4); gl.vertexAttribPointer(4, 3, gl.FLOAT, false, stride, 40);
            gl.enableVertexAttribArray(5); gl.vertexAttribPointer(5, 3, gl.FLOAT, false, stride, 52);
            gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ibo);
            gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, gpuData.indices, gl.STATIC_DRAW);
            gl.bindVertexArray(null);
            this.gpuMeshes.set(key, { vao, vbo, ibo, indexCount: gpuData.indices.length, glType: gpuData.indexFormat === "uint32" ? gl.UNSIGNED_INT : gl.UNSIGNED_SHORT });
        }
    }

    _envLighting(mode)
    {
        if (mode === "kamikaze")
        {
            return {
                envCode: 2,
                sunDir: vNorm([-0.68, -0.45, 0.24]),
                horizon: [0.36, 0.28, 0.26],
                zenith: [0.09, 0.12, 0.18],
                exposure: 1.15,
                sunIntensity: 2.2,
            };
        }
        if (mode === "abandoned")
        {
            return {
                envCode: 3,
                sunDir: vNorm([0.52, -0.58, 0.48]),
                horizon: [0.56, 0.60, 0.56],
                zenith: [0.22, 0.34, 0.42],
                exposure: 1.05,
                sunIntensity: 2.0,
            };
        }
        if (mode === "seismic")
        {
            return {
                envCode: 1,
                sunDir: vNorm([0.65, -0.52, 0.36]),
                horizon: [0.68, 0.56, 0.46],
                zenith: [0.16, 0.26, 0.42],
                exposure: 1.10,
                sunIntensity: 2.8,
            };
        }
        return {
            envCode: 0,
            sunDir: vNorm([0.66, -0.50, 0.38]),
            horizon: [0.76, 0.64, 0.52],
            zenith: [0.15, 0.32, 0.58],
            exposure: 1.10,
            sunIntensity: 3.1,
        };
    }

    render(sim)
    {
        const w = this.canvasEl.width;
        const h = this.canvasEl.height;
        if (w <= 0 || h <= 0) return;

        const proj = mat4Perspective(46.0 * Math.PI / 180.0, w / h, 1.0, 2600.0);
        const view = mat4LookAt(sim.camPos, sim.camTarget, [0, 0, 1]);
        const viewProj = mat4Mul(proj, view);
        const invViewProj = mat4Invert(viewProj);
        const env = this._envLighting(sim.mode);
        const flags = env.envCode + (this.wireframe ? 16 : 0);

        // Dynamic sun shadow frustum centered near camera target for crisp 25cm texel detail
        const focusX = Math.max(-340.0, Math.min(340.0, sim.camTarget[0]));
        const shadowTarget = [focusX, 0.0, 38.0];
        const shadowEye = vAdd(shadowTarget, vScale(env.sunDir, 380.0));
        const lightView = mat4LookAt(shadowEye, shadowTarget, [0, 0, 1]);
        const lightProj = mat4Ortho(-280.0, 280.0, -180.0, 180.0, 40.0, 820.0);
        const lightViewProj = mat4Mul(lightProj, lightView);

        const instances = sim.collectDynamicInstances();

        if (this.backend === "WebGPU")
        {
            const d = this.device;
            const fullArr = new Float32Array(848);
            fullArr.set(viewProj, 0);
            fullArr.set(invViewProj, 16);
            fullArr.set(lightViewProj, 32);
            fullArr.set([sim.camPos[0], sim.camPos[1], sim.camPos[2], sim.timeSec], 48);
            fullArr.set([env.sunDir[0], env.sunDir[1], env.sunDir[2], flags], 52);
            fullArr.set([env.horizon[0], env.horizon[1], env.horizon[2], env.exposure], 56);
            fullArr.set([env.zenith[0], env.zenith[1], env.zenith[2], env.sunIntensity], 60);
            fullArr.set(sim.bayTransforms, 64);
            d.queue.writeBuffer(this.sceneUniformBuf, 0, fullArr);

            if (!this.depthTex || this.depthTex.width !== w || this.depthTex.height !== h)
            {
                this.depthTex?.destroy();
                this.depthTex = d.createTexture({ size: [w, h], format: "depth24plus", usage: GPUTextureUsage.RENDER_ATTACHMENT });
            }

            const drawJobs = [];
            let entSlot = 1;
            for (const [key, mats] of Object.entries(instances))
            {
                const gpuM = this.gpuMeshes.get(key);
                if (!gpuM || mats.length === 0) continue;
                for (const m of mats)
                {
                    if (entSlot >= 256) break;
                    d.queue.writeBuffer(this.entityUniformBuf, entSlot * 256, m);
                    drawJobs.push({ gpuM, slot: entSlot });
                    entSlot++;
                }
            }

            const enc = d.createCommandEncoder();
            const bridgeM = this.gpuMeshes.get("bridge");

            // Pass 1: 2048x2048 Directional Sun Shadow Map
            const sPass = enc.beginRenderPass({
                colorAttachments: [],
                depthStencilAttachment: {
                    view: this.shadowView,
                    depthClearValue: 1.0,
                    depthLoadOp: "clear",
                    depthStoreOp: "store",
                },
            });
            sPass.setPipeline(this.shadowPipeline);
            sPass.setBindGroup(0, this.shadowSceneBindGroup);
            if (bridgeM)
            {
                sPass.setBindGroup(1, this.entityBindGroup, [0]);
                sPass.setVertexBuffer(0, bridgeM.vbo);
                sPass.setIndexBuffer(bridgeM.ibo, bridgeM.indexFormat);
                sPass.drawIndexed(bridgeM.indexCount);
            }
            for (const job of drawJobs)
            {
                sPass.setBindGroup(1, this.entityBindGroup, [job.slot * 256]);
                sPass.setVertexBuffer(0, job.gpuM.vbo);
                sPass.setIndexBuffer(job.gpuM.ibo, job.gpuM.indexFormat);
                sPass.drawIndexed(job.gpuM.indexCount);
            }
            sPass.end();

            // Pass 2: Main HDR PBR Render Pass
            const pass = enc.beginRenderPass({
                colorAttachments: [{
                    view: this.ctx.getCurrentTexture().createView(),
                    clearValue: { r: env.horizon[0], g: env.horizon[1], b: env.horizon[2], a: 1.0 },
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

            pass.setPipeline(this.skyPipeline);
            pass.setBindGroup(0, this.sceneBindGroup);
            pass.setBindGroup(1, this.entityBindGroup, [0]);
            pass.draw(3, 1, 0, 0);

            if (bridgeM)
            {
                pass.setPipeline(this.mainPipeline);
                pass.setBindGroup(0, this.sceneBindGroup);
                pass.setBindGroup(1, this.entityBindGroup, [0]);
                pass.setVertexBuffer(0, bridgeM.vbo);
                pass.setIndexBuffer(bridgeM.ibo, bridgeM.indexFormat);
                pass.drawIndexed(bridgeM.indexCount);
            }

            for (const job of drawJobs)
            {
                pass.setBindGroup(1, this.entityBindGroup, [job.slot * 256]);
                pass.setVertexBuffer(0, job.gpuM.vbo);
                pass.setIndexBuffer(job.gpuM.ibo, job.gpuM.indexFormat);
                pass.drawIndexed(job.gpuM.indexCount);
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
            gl.clearColor(env.horizon[0], env.horizon[1], env.horizon[2], 1.0);
            gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

            gl.useProgram(this.glProg);
            gl.uniformMatrix4fv(gl.getUniformLocation(this.glProg, "uViewProj"), false, viewProj);
            gl.uniformMatrix4fv(gl.getUniformLocation(this.glProg, "uBayTransforms[0]"), false, sim.bayTransforms);
            gl.uniform4f(gl.getUniformLocation(this.glProg, "uCamPosTime"), sim.camPos[0], sim.camPos[1], sim.camPos[2], sim.timeSec);
            gl.uniform4f(gl.getUniformLocation(this.glProg, "uSunDirFlags"), env.sunDir[0], env.sunDir[1], env.sunDir[2], flags);
            gl.uniform4f(gl.getUniformLocation(this.glProg, "uSkyHorizon"), env.horizon[0], env.horizon[1], env.horizon[2], env.exposure);
            gl.uniform4f(gl.getUniformLocation(this.glProg, "uSkyZenith"), env.zenith[0], env.zenith[1], env.zenith[2], env.sunIntensity);

            const idMat = new Float32Array([1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]);
            const uEnt = gl.getUniformLocation(this.glProg, "uEntityModel");
            const bridgeM = this.gpuMeshes.get("bridge");
            if (bridgeM)
            {
                gl.uniformMatrix4fv(uEnt, false, idMat);
                gl.bindVertexArray(bridgeM.vao);
                gl.drawElements(gl.TRIANGLES, bridgeM.indexCount, bridgeM.glType, 0);
            }
            for (const [key, mats] of Object.entries(instances))
            {
                const gpuM = this.gpuMeshes.get(key);
                if (!gpuM || mats.length === 0) continue;
                gl.bindVertexArray(gpuM.vao);
                for (const m of mats)
                {
                    gl.uniformMatrix4fv(uEnt, false, m);
                    gl.drawElements(gl.TRIANGLES, gpuM.indexCount, gpuM.glType, 0);
                }
            }
        }
    }
}
