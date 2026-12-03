/*============================================================================================================================================
                                                LEVEL2SHIPRENDERER.JS
============================================================================================================================================*/
// WebGPU (2048x2048 Shadow Map + Space/Re-entry Sky + Earth Globe + Translucent Glass Viewports + Sci-Fi PBR) + WebGL2 Fallback.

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
    slotTransforms : array<mat4x4<f32>, 48>,
};
struct EntityUniforms { model : mat4x4<f32>, };
@group(0) @binding(0) var<uniform> u : SceneUniforms;
@group(1) @binding(0) var<uniform> ent : EntityUniforms;

struct VertIn {
    @location(0) pos    : vec3<f32>,
    @location(1) normal : vec3<f32>,
    @location(2) uv     : vec2<f32>,
    @location(3) matSlot: vec2<f32>,
    @location(4) color  : vec3<f32>,
    @location(5) extra  : vec3<f32>,
};

@vertex
fn vsShadow(in : VertIn) -> @builtin(position) vec4<f32> {
    let slot = clamp(i32(round(in.matSlot.y)), 0, 47);
    let wp = (ent.model * u.slotTransforms[slot]) * vec4<f32>(in.pos, 1.0);
    return u.lightViewProj * wp;
}
`;

const WgslShipShader = /* wgsl */ `
struct SceneUniforms {
    viewProj      : mat4x4<f32>,
    invViewProj   : mat4x4<f32>,
    lightViewProj : mat4x4<f32>,
    camPosTime    : vec4<f32>,
    sunDirFlags   : vec4<f32>, // xyz = sunDir, w = envMode (0=Space, 1=Atmosphere)
    skyHorizon    : vec4<f32>, // rgb, w = exposure
    skyZenith     : vec4<f32>, // rgb, w = sunIntensity
    slotTransforms : array<mat4x4<f32>, 48>,
};

struct EntityUniforms { model : mat4x4<f32>, };

@group(0) @binding(0) var<uniform> u : SceneUniforms;
@group(0) @binding(1) var shadowMap : texture_depth_2d;
@group(0) @binding(2) var shadowSampler : sampler_comparison;
@group(1) @binding(0) var<uniform> ent : EntityUniforms;

struct VertIn {
    @location(0) pos     : vec3<f32>,
    @location(1) normal  : vec3<f32>,
    @location(2) uv      : vec2<f32>,
    @location(3) matSlot : vec2<f32>,
    @location(4) color   : vec3<f32>,
    @location(5) extra   : vec3<f32>,
};

struct VertOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos : vec3<f32>,
    @location(1) normal   : vec3<f32>,
    @location(2) uv       : vec2<f32>,
    @location(3) matSlot  : vec2<f32>,
    @location(4) color    : vec3<f32>,
    @location(5) extra    : vec3<f32>,
    @location(6) localPos : vec3<f32>,
};

@vertex
fn vsMain(in : VertIn) -> VertOut {
    var out : VertOut;
    let slot = clamp(i32(round(in.matSlot.y)), 0, 47);
    let worldM = ent.model * u.slotTransforms[slot];
    let wp = worldM * vec4<f32>(in.pos, 1.0);
    out.clipPos = u.viewProj * wp;
    out.worldPos = wp.xyz;
    out.normal = normalize((worldM * vec4<f32>(in.normal, 0.0)).xyz);
    out.uv = in.uv;
    out.matSlot = in.matSlot;
    out.color = in.color;
    out.extra = in.extra;
    out.localPos = in.pos;
    return out;
}

struct SkyOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) ndc : vec2<f32>,
};

@vertex
fn vsSky(@builtin(vertex_index) vid : u32) -> SkyOut {
    var pos = array<vec2<f32>, 3>(vec2<f32>(-1.0, -1.0), vec2<f32>(3.0, -1.0), vec2<f32>(-1.0, 3.0));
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
        q = q * 2.08 + vec2<f32>(13.1, 7.7);
        a *= 0.5;
    }
    return v;
}

@fragment
fn fsSky(in : SkyOut) -> @location(0) vec4<f32> {
    let farClip = u.invViewProj * vec4<f32>(in.ndc, 1.0, 1.0);
    let rayDir = normalize(farClip.xyz / farClip.w - u.camPosTime.xyz);
    let atmo = clamp(u.sunDirFlags.w, 0.0, 1.0); // 0.0 = Space Vacuum, 0.2..0.65 = Re-entry Plasma, 0.7..1.0 = Blue Sky
    let plasmaFactor = smoothstep(0.05, 0.32, atmo) * (1.0 - smoothstep(0.62, 0.92, atmo));
    let t = u.camPosTime.w;
    let sunD = max(dot(rayDir, normalize(u.sunDirFlags.xyz)), 0.0);

    // 1) Deep Space Starfield + Nebula (fades smoothly as atmospheric scattering thickens)
    let az = atan2(rayDir.y, rayDir.x);
    let el = asin(clamp(rayDir.z, -1.0, 1.0));
    let s1 = pow(hash21(floor(vec2<f32>(az * 42.0, el * 42.0))), 22.0) * 1.9;
    let s2 = pow(hash21(floor(vec2<f32>(az * 110.0, el * 110.0))), 26.0) * 1.4;
    let neb = fbm4(vec2<f32>(az * 2.4, el * 3.1));
    var spaceCol = vec3<f32>(0.006, 0.010, 0.022) + vec3<f32>(0.04, 0.07, 0.14) * smoothstep(0.45, 0.85, neb);
    spaceCol += vec3<f32>(0.88, 0.92, 1.0) * (s1 + s2);

    // 2) Atmospheric Sky & Volumetric Clouds + Supersonic Plasma Streaks
    let elev = clamp(rayDir.z, -0.3, 1.0);
    var atmoCol = mix(u.skyHorizon.rgb, u.skyZenith.rgb, pow(clamp(elev * 0.85 + 0.15, 0.0, 1.0), 0.58));
    let cloudUv = rayDir.xy / max(0.12, abs(rayDir.z) + 0.16);
    let clouds = fbm4(cloudUv * 1.5 - vec2<f32>(t * 0.18, 0.0));
    atmoCol = mix(atmoCol, vec3<f32>(0.92, 0.94, 0.97), smoothstep(0.48, 0.82, clouds) * smoothstep(0.55, 0.95, atmo) * 0.65);

    let streakUv = vec2<f32>(rayDir.x * 2.2 - t * 3.2, atan2(rayDir.y, rayDir.z + 0.5) * 3.5);
    let plasmaHot = smoothstep(0.42, 0.84, fbm4(streakUv)) * plasmaFactor;
    atmoCol = mix(atmoCol, vec3<f32>(1.0, 0.44, 0.10) * 1.65, plasmaHot * 0.78);

    var skyCol = mix(spaceCol, atmoCol, atmo);
    skyCol += vec3<f32>(1.0, 0.90, 0.74) * (pow(sunD, 20.0) * 0.28 + pow(sunD, 500.0) * 3.2);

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
    let s0 = textureSampleCompare(shadowMap, shadowSampler, uv + vec2<f32>(-texel, -texel), d);
    let s1 = textureSampleCompare(shadowMap, shadowSampler, uv + vec2<f32>( texel, -texel), d);
    let s2 = textureSampleCompare(shadowMap, shadowSampler, uv + vec2<f32>(-texel,  texel), d);
    let s3 = textureSampleCompare(shadowMap, shadowSampler, uv + vec2<f32>( texel,  texel), d);
    let inBounds = step(0.002, uvRaw.x) * step(uvRaw.x, 0.998) * step(0.002, uvRaw.y) * step(uvRaw.y, 0.998) * step(0.0, proj.z) * step(proj.z, 1.0);
    return mix(1.0, 0.25 * (s0 + s1 + s2 + s3), inBounds);
}

@fragment
fn fsMain(in : VertOut) -> @location(0) vec4<f32> {
    let N = normalize(in.normal);
    let V = normalize(u.camPosTime.xyz - in.worldPos);
    let L = normalize(u.sunDirFlags.xyz);
    let H = normalize(L + V);
    let sunShadow = sampleSunShadow(in.worldPos, N, L);

    let atmo = clamp(u.sunDirFlags.w, 0.0, 1.0);
    let plasmaFactor = smoothstep(0.05, 0.32, atmo) * (1.0 - smoothstep(0.62, 0.92, atmo));
    let matId = i32(round(in.matSlot.x));
    let t = u.camPosTime.w;

    var albedo = in.color;
    var roughness = 0.45;
    var metallic = 0.45;
    var emissive = vec3<f32>(0.0);

    if (matId == 12) {
        // Curved Orbital Earth Globe below Megaship: Continents + Ocean + Swirling Cloud Deck + Atmospheric Limb Halo!
        let p = in.localPos.xy * 0.0018;
        let cont = fbm4(p + vec2<f32>(1.4, -0.8));
        let cloud = fbm4(p * 1.65 + vec2<f32>(t * 0.008, -t * 0.004));
        let ocean = vec3<f32>(0.03, 0.16, 0.42);
        let land  = mix(vec3<f32>(0.16, 0.34, 0.15), vec3<f32>(0.48, 0.42, 0.28), smoothstep(0.55, 0.80, cont));
        var earthCol = mix(ocean, land, smoothstep(0.48, 0.56, cont));
        earthCol = mix(earthCol, vec3<f32>(0.96, 0.97, 0.99), smoothstep(0.46, 0.78, cloud) * 0.82);
        let limb = pow(1.0 - max(dot(N, V), 0.0), 3.2);
        let sunDiff = max(dot(N, L), 0.12);
        var eLit = earthCol * sunDiff * 1.45 + vec3<f32>(0.22, 0.56, 1.0) * limb * 1.15;
        eLit = mix(eLit, vec3<f32>(1.0, 0.46, 0.18), plasmaFactor * 0.28);
        let xe = eLit * u.skyHorizon.w;
        let ace = (xe * (2.51 * xe + 0.03)) / (xe * (2.43 * xe + 0.59) + 0.14);
        return vec4<f32>(pow(clamp(ace, vec3<f32>(0.0), vec3<f32>(1.0)), vec3<f32>(1.0 / 2.2)), 1.0);
    } else if (matId == 0 || matId == 1) {
        metallic = 0.65;
        roughness = 0.36;
        let pG = max(abs(fract(in.localPos.x * 0.22) - 0.5), abs(fract(in.localPos.z * 0.30) - 0.5));
        let seam = smoothstep(0.46, 0.495, pG);
        albedo *= (0.88 + valueNoise(in.localPos.xy * 0.4) * 0.18) * (1.0 - seam * 0.24);
        if (plasmaFactor > 0.01) {
            let outerMask = smoothstep(14.0, 22.0, abs(in.localPos.y));
            emissive += vec3<f32>(1.0, 0.34, 0.06) * outerMask * plasmaFactor * (0.55 + 0.35 * sin(t * 7.0 + in.localPos.x * 0.1));
        }
    } else if (matId == 2) {
        metallic = 0.48;
        roughness = 0.32;
        let grate = smoothstep(0.42, 0.48, abs(fract(in.localPos.x * 0.5) - 0.5));
        albedo *= 0.88 + grate * 0.16;
    } else if (matId == 4 || matId == 5 || matId == 6) {
        emissive = in.color * 2.8;
    } else if (matId == 9) {
        metallic = 0.82;
        roughness = 0.16;
    } else if (matId == 10) {
        metallic = 0.08;
        roughness = 0.92;
        let rN = fbm4(in.localPos.xy * 1.4 + in.localPos.z * 1.2);
        albedo *= 0.65 + rN * 0.65;
    } else if (matId == 11) {
        let flick = 0.75 + 0.55 * valueNoise(in.localPos.xy * 3.0 + vec2<f32>(t * 14.0, 0.0));
        emissive = mix(vec3<f32>(1.0, 0.28, 0.04), vec3<f32>(1.0, 0.92, 0.65), flick) * 3.6;
        albedo = vec3<f32>(0.0);
    } else if (matId == 13) {
        emissive = vec3<f32>(0.65, 0.88, 1.0) * (1.2 + 0.6 * sin(in.localPos.y * 1.5 - t * 24.0));
    }

    let inShip = step(abs(in.localPos.x), 462.0) * step(abs(in.localPos.y), 20.5);
    let bayPhase = (fract((in.localPos.x + 460.0) / 23.0) - 0.5) * 23.0;
    let dLight = length(vec3<f32>(bayPhase, in.localPos.y * 0.55, in.localPos.z - 9.5));
    let tunnelLight = vec3<f32>(0.55, 0.86, 1.0) * (1.0 / (1.0 + 0.018 * dLight * dLight)) * 1.55 * inShip;

    let NdotL = max(dot(N, L), 0.0);
    let NdotV = max(dot(N, V), 0.001);
    let NdotH = max(dot(N, H), 0.0);
    let f0 = mix(vec3<f32>(0.04), albedo, metallic);
    let F = f0 + (vec3<f32>(1.0) - f0) * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    let a = roughness * roughness;
    let a2 = a * a;
    let denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    let spec = (a2 / max(3.14159 * denom * denom, 0.0001) * F) / max(4.0 * NdotL * NdotV, 0.05);

    let sunTint = mix(vec3<f32>(0.96, 0.97, 1.0), vec3<f32>(1.0, 0.62, 0.34), plasmaFactor);
    let sunCol = sunTint * u.skyZenith.w * sunShadow;
    let ambCol = mix(vec3<f32>(0.10, 0.14, 0.22), vec3<f32>(0.24, 0.16, 0.14), atmo);

    var lit = albedo * (1.0 - metallic) * (sunCol * NdotL + ambCol + tunnelLight)
            + spec * sunCol * NdotL
            + emissive;

    let x = lit * u.skyHorizon.w;
    let ac = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
    return vec4<f32>(pow(clamp(ac, vec3<f32>(0.0), vec3<f32>(1.0)), vec3<f32>(1.0 / 2.2)), 1.0);
}

@fragment
fn fsGlass(in : VertOut) -> @location(0) vec4<f32> {
    let N = normalize(in.normal);
    let V = normalize(u.camPosTime.xyz - in.worldPos);
    let fresnel = pow(1.0 - abs(dot(N, V)), 3.2);
    let atmo = clamp(u.sunDirFlags.w, 0.0, 1.0);
    let plasmaFactor = smoothstep(0.05, 0.32, atmo) * (1.0 - smoothstep(0.62, 0.92, atmo));
    let edgeGlow = smoothstep(0.42, 0.49, max(abs(in.uv.x - 0.5), abs(in.uv.y - 0.5)));
    let glassTint = mix(vec3<f32>(0.25, 0.72, 0.96), vec3<f32>(1.0, 0.56, 0.24), plasmaFactor);
    let col = mix(glassTint * 0.45, vec3<f32>(0.82, 0.94, 1.0), fresnel * 0.75 + edgeGlow * 0.35);
    let alpha = clamp(0.14 + fresnel * 0.42 + edgeGlow * 0.22, 0.12, 0.72);
    return vec4<f32>(col, alpha);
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
layout(location = 3) in vec2 aMatSlot;
layout(location = 4) in vec3 aColor;
layout(location = 5) in vec3 aExtra;

uniform mat4 uViewProj;
uniform mat4 uEntityModel;
uniform mat4 uSlotTransforms[48];

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUv;
out vec2 vMatSlot;
out vec3 vColor;
out vec3 vLocalPos;

void main() {
    int slot = clamp(int(floor(aMatSlot.y + 0.5)), 0, 47);
    mat4 worldM = uEntityModel * uSlotTransforms[slot];
    vec4 wp = worldM * vec4(aPos, 1.0);
    gl_Position = uViewProj * wp;
    vWorldPos = wp.xyz;
    vNormal = normalize((worldM * vec4(aNormal, 0.0)).xyz);
    vUv = aUv;
    vMatSlot = aMatSlot;
    vColor = aColor;
    vLocalPos = aPos;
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
in vec2 vMatSlot;
in vec3 vColor;
in vec3 vLocalPos;
out vec4 fragColor;

void main() {
    int matId = int(floor(vMatSlot.x + 0.5));
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPosTime.xyz - vWorldPos);
    vec3 L = normalize(uSunDirFlags.xyz);
    if (matId == 7) {
        float fr = pow(1.0 - abs(dot(N, V)), 3.0);
        fragColor = vec4(vec3(0.35, 0.78, 0.98), clamp(0.16 + fr * 0.45, 0.14, 0.70));
        return;
    }
    if (matId == 4 || matId == 5 || matId == 6 || matId == 11 || matId == 13) {
        fragColor = vec4(vColor, 1.0);
        return;
    }
    float diff = max(dot(N, L), 0.18);
    float atmo = clamp(uSunDirFlags.w, 0.0, 1.0);
    float plasma = smoothstep(0.05, 0.32, atmo) * (1.0 - smoothstep(0.62, 0.92, atmo));
    vec3 sunTint = mix(vec3(0.96, 0.97, 1.0), vec3(1.0, 0.58, 0.28), plasma);
    vec3 lit = vColor * diff * sunTint * uSkyZenith.w * 0.75 + vColor * 0.22;
    fragColor = vec4(pow(clamp(lit, vec3(0.0), vec3(1.0)), vec3(1.0 / 2.2)), 1.0);
}`;

export class Level2ShipRenderer
{
    constructor(canvasEl, onBackendStatus)
    {
        this.canvasEl = canvasEl;
        this.onBackendStatus = onBackendStatus;
        this.backend = "init";
        this.gpuMeshes = new Map();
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
        this.sceneUniformBuf = d.createBuffer({ size: 3584, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
        this.entityUniformBuf = d.createBuffer({ size: 256 * 256, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });

        this.shadowTex = d.createTexture({
            size: [2048, 2048],
            format: "depth32float",
            usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING,
        });
        this.shadowView = this.shadowTex.createView();
        this.shadowSampler = d.createSampler({ compare: "less", magFilter: "linear", minFilter: "linear" });

        const shadowMod = d.createShaderModule({ code: WgslShadowVert });
        const mainMod   = d.createShaderModule({ code: WgslShipShader });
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
            depthStencil: { depthWriteEnabled: true, depthCompare: "less", format: "depth32float", depthBias: 2, depthBiasSlopeScale: 2.0 },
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

        this.glassPipeline = d.createRenderPipeline({
            layout: mainPipeLayout,
            vertex: { module: mainMod, entryPoint: "vsMain", buffers: vertexLayout },
            fragment: {
                module: mainMod,
                entryPoint: "fsGlass",
                targets: [{
                    format: this.format,
                    blend: {
                        color: { srcFactor: "src-alpha", dstFactor: "one-minus-src-alpha", operation: "add" },
                        alpha: { srcFactor: "one", dstFactor: "one-minus-src-alpha", operation: "add" },
                    },
                }],
            },
            primitive: { topology: "triangle-list", cullMode: "none" },
            depthStencil: { depthWriteEnabled: false, depthCompare: "less", format: "depth24plus" },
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

    uploadScenePack(pack)
    {
        this.uploadMesh("ship", pack.staticShipGpu);
        this.uploadMesh("glass", pack.glassGpu);
        this.uploadMesh("earth", pack.earthMesh);
        this.uploadMesh("airlockLeaf", pack.airlockLeafMesh);
        for (const [k, g] of Object.entries(pack.racerMeshes)) this.uploadMesh(k, g);
        for (const [k, g] of Object.entries(pack.cargoMeshes)) this.uploadMesh(k, g);
        this.uploadMesh("swingGirder", pack.swingGirderMesh);
        this.uploadMesh("asteroid", pack.asteroidMesh);
        this.uploadMesh("debris", pack.asteroidMesh);
        this.uploadMesh("explosion", pack.explosionMesh);
        this.uploadMesh("airVent", pack.airVentMesh);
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

    _envLighting(sim)
    {
        const atmo = Math.max(0.0, Math.min(1.0, sim.atmoDensity ?? 0.0));
        const plasma = Math.max(0.0, Math.min(1.0, (atmo - 0.05) / 0.27)) * (1.0 - Math.max(0.0, Math.min(1.0, (atmo - 0.62) / 0.30)));
        const tropo = Math.max(0.0, Math.min(1.0, (atmo - 0.55) / 0.42));

        const lerp3 = (a, b, t) => [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t];
        let horizon = lerp3([0.02, 0.04, 0.08], [0.76, 0.34, 0.14], plasma);
        horizon = lerp3(horizon, [0.56, 0.74, 0.92], tropo);

        let zenith = lerp3([0.01, 0.015, 0.03], [0.16, 0.14, 0.24], plasma);
        zenith = lerp3(zenith, [0.14, 0.32, 0.62], tropo);

        return {
            atmo,
            sunDir: vNorm([0.62 - 0.06 * atmo, -0.52 + 0.07 * atmo, 0.44 - 0.08 * atmo]),
            horizon,
            zenith,
            exposure: 1.15 - 0.04 * plasma + 0.03 * tropo,
            sunIntensity: 2.9 - 0.2 * plasma + 0.15 * tropo,
        };
    }

    render(sim)
    {
        const w = this.canvasEl.width;
        const h = this.canvasEl.height;
        if (w <= 0 || h <= 0) return;

        const target = sim.getCameraTarget();
        const proj = mat4Perspective(54.0 * Math.PI / 180.0, w / h, 0.6, 5200.0);
        const view = mat4LookAt(sim.camPos, target, [0, 0, 1]);
        const viewProj = mat4Mul(proj, view);
        const invViewProj = mat4Invert(viewProj);
        const env = this._envLighting(sim);

        const focusX = Math.max(-320.0, Math.min(320.0, sim.camPos[0]));
        const shadowTarget = [focusX, 0.0, 5.0];
        const shadowEye = vAdd(shadowTarget, vScale(env.sunDir, 260.0));
        const lightView = mat4LookAt(shadowEye, shadowTarget, [0, 0, 1]);
        const lightProj = mat4Ortho(-220.0, 220.0, -140.0, 140.0, 30.0, 620.0);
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
            fullArr.set([env.sunDir[0], env.sunDir[1], env.sunDir[2], env.atmo], 52);
            fullArr.set([env.horizon[0], env.horizon[1], env.horizon[2], env.exposure], 56);
            fullArr.set([env.zenith[0], env.zenith[1], env.zenith[2], env.sunIntensity], 60);
            fullArr.set(sim.slotTransforms, 64);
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
                    drawJobs.push({ key, gpuM, slot: entSlot });
                    entSlot++;
                }
            }

            const enc = d.createCommandEncoder();
            const shipM  = this.gpuMeshes.get("ship");
            const glassM = this.gpuMeshes.get("glass");

            // Pass 1: 2048x2048 Shadow Depth Pass (skip huge Earth globe & translucent air vents)
            const sPass = enc.beginRenderPass({
                colorAttachments: [],
                depthStencilAttachment: { view: this.shadowView, depthClearValue: 1.0, depthLoadOp: "clear", depthStoreOp: "store" },
            });
            sPass.setPipeline(this.shadowPipeline);
            sPass.setBindGroup(0, this.shadowSceneBindGroup);
            if (shipM)
            {
                sPass.setBindGroup(1, this.entityBindGroup, [0]);
                sPass.setVertexBuffer(0, shipM.vbo);
                sPass.setIndexBuffer(shipM.ibo, shipM.indexFormat);
                sPass.drawIndexed(shipM.indexCount);
            }
            for (const job of drawJobs)
            {
                if (job.key === "earth" || job.key === "airVent" || job.key === "explosion") continue;
                sPass.setBindGroup(1, this.entityBindGroup, [job.slot * 256]);
                sPass.setVertexBuffer(0, job.gpuM.vbo);
                sPass.setIndexBuffer(job.gpuM.ibo, job.gpuM.indexFormat);
                sPass.drawIndexed(job.gpuM.indexCount);
            }
            sPass.end();

            // Pass 2: Main HDR PBR + Translucent Glass Viewport Pass
            const pass = enc.beginRenderPass({
                colorAttachments: [{
                    view: this.ctx.getCurrentTexture().createView(),
                    clearValue: { r: env.horizon[0], g: env.horizon[1], b: env.horizon[2], a: 1.0 },
                    loadOp: "clear",
                    storeOp: "store",
                }],
                depthStencilAttachment: { view: this.depthTex.createView(), depthClearValue: 1.0, depthLoadOp: "clear", depthStoreOp: "store" },
            });

            pass.setPipeline(this.skyPipeline);
            pass.setBindGroup(0, this.sceneBindGroup);
            pass.setBindGroup(1, this.entityBindGroup, [0]);
            pass.draw(3, 1, 0, 0);

            pass.setPipeline(this.mainPipeline);
            if (shipM)
            {
                pass.setBindGroup(0, this.sceneBindGroup);
                pass.setBindGroup(1, this.entityBindGroup, [0]);
                pass.setVertexBuffer(0, shipM.vbo);
                pass.setIndexBuffer(shipM.ibo, shipM.indexFormat);
                pass.drawIndexed(shipM.indexCount);
            }
            for (const job of drawJobs)
            {
                pass.setBindGroup(1, this.entityBindGroup, [job.slot * 256]);
                pass.setVertexBuffer(0, job.gpuM.vbo);
                pass.setIndexBuffer(job.gpuM.ibo, job.gpuM.indexFormat);
                pass.drawIndexed(job.gpuM.indexCount);
            }

            // Glass Viewports rendered last with Fresnel Transparency so Earth, Stars & Asteroids show through!
            if (glassM)
            {
                pass.setPipeline(this.glassPipeline);
                pass.setBindGroup(0, this.sceneBindGroup);
                pass.setBindGroup(1, this.entityBindGroup, [0]);
                pass.setVertexBuffer(0, glassM.vbo);
                pass.setIndexBuffer(glassM.ibo, glassM.indexFormat);
                pass.drawIndexed(glassM.indexCount);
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
            gl.uniformMatrix4fv(gl.getUniformLocation(this.glProg, "uSlotTransforms[0]"), false, sim.slotTransforms);
            gl.uniform4f(gl.getUniformLocation(this.glProg, "uCamPosTime"), sim.camPos[0], sim.camPos[1], sim.camPos[2], sim.timeSec);
            gl.uniform4f(gl.getUniformLocation(this.glProg, "uSunDirFlags"), env.sunDir[0], env.sunDir[1], env.sunDir[2], env.atmo);
            gl.uniform4f(gl.getUniformLocation(this.glProg, "uSkyHorizon"), env.horizon[0], env.horizon[1], env.horizon[2], env.exposure);
            gl.uniform4f(gl.getUniformLocation(this.glProg, "uSkyZenith"), env.zenith[0], env.zenith[1], env.zenith[2], env.sunIntensity);

            const idMat = new Float32Array([1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]);
            const uEnt = gl.getUniformLocation(this.glProg, "uEntityModel");
            const shipM = this.gpuMeshes.get("ship");
            if (shipM)
            {
                gl.uniformMatrix4fv(uEnt, false, idMat);
                gl.bindVertexArray(shipM.vao);
                gl.drawElements(gl.TRIANGLES, shipM.indexCount, shipM.glType, 0);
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
            const glassM = this.gpuMeshes.get("glass");
            if (glassM)
            {
                gl.enable(gl.BLEND);
                gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
                gl.depthMask(false);
                gl.disable(gl.CULL_FACE);
                gl.uniformMatrix4fv(uEnt, false, idMat);
                gl.bindVertexArray(glassM.vao);
                gl.drawElements(gl.TRIANGLES, glassM.indexCount, glassM.glType, 0);
                gl.depthMask(true);
                gl.enable(gl.CULL_FACE);
                gl.disable(gl.BLEND);
            }
        }
    }
}
