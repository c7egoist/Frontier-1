/*==========================================================================================================================================
                                                      TERRAINOCEANVIEWPORT.JS
==========================================================================================================================================*/
// Zero-Dependency WebGL2 Pure-SDF Multi-Terrain Raymarching Viewport (Zero Live Polygon Terrain/Water/Ocean/Boulder Meshes!):
// - Pure-SDF Thin-Slab + 3D Volumetric Cave/Arch/Tunnel GPU Sphere-Tracing with exact gl_FragDepth composition
// - Direct GPU Simulation Texture Binding (`GpuErosionEngine5079`: terrainTex, snowTex, chemTex, frostTex, mineralTex, velocityFieldTex)
// - Full 5079e13 Geological Studio & 10-Theme / 16-Bed Stratigraphic Shading + Horizon-Angle Soft Shadows + Multi-Radius SDF AO
// - Pure-SDF Analytical Ray-Plane Gerstner Ocean + Beer-Lambert Inland Water Raymarching
// - Pure-SDF Box-Proxy 6-DOF Calved Boulders (`RockCalving5079`), GPU Particles & 3D Meteorological Wind Flow Debug Arrows
// - Interactive 3D Spline Authoring, Landform Gizmos & Real-Time 3D Terrain SDF Sculpting

import {
    ApplyTerrainSculptDab,
    Clamp,
    SampleCatmullRomPolyline,
    CreateTerrainLayer,
    GetLandformArchetype,
    BuildLandformInstances,
    ComputeFlatLithologyColor,
    BuildVolumetric3DSdfVolume,
    EvaluateTerrainRegion,
    TurboRampJS
} from './TerrainLayerStack.js';
import { COMMON_GEOLOGY_GLSL } from './Simulation/ErosionShaders5079.js';
import { ROCK_SDF_BOUND } from './Simulation/RockCalving5079.js';
import { buildWindVectorField, windSpeedColor } from './Simulation/WindFieldDebug.js';
import { effectiveWindAzimuthAtStep } from './Simulation/WindRegime.js';

/*==========================================================================================================================================
                                                      MINIMAL 4x4 MATRIX HELPERS
==========================================================================================================================================*/
function Mat4Perspective(FovYRad, Aspect, Near, Far)
{
    const F = 1.0 / Math.tan(FovYRad * 0.5);
    const Nf = 1.0 / (Near - Far);
    return new Float32Array([
        F / Aspect, 0, 0, 0,
        0, F, 0, 0,
        0, 0, (Far + Near) * Nf, -1,
        0, 0, (2 * Far * Near) * Nf, 0
    ]);
}

function Mat4LookAt(Eye, Target, Up)
{
    let Zx = Eye[0] - Target[0], Zy = Eye[1] - Target[1], Zz = Eye[2] - Target[2];
    let Len = Math.hypot(Zx, Zy, Zz) || 1.0;
    Zx /= Len; Zy /= Len; Zz /= Len;

    let Xx = Up[1] * Zz - Up[2] * Zy;
    let Xy = Up[2] * Zx - Up[0] * Zz;
    let Xz = Up[0] * Zy - Up[1] * Zx;
    Len = Math.hypot(Xx, Xy, Xz) || 1.0;
    Xx /= Len; Xy /= Len; Xz /= Len;

    const Yx = Zy * Xz - Zz * Xy;
    const Yy = Zz * Xx - Zx * Xz;
    const Yz = Zx * Xy - Zy * Xx;

    return new Float32Array([
        Xx, Yx, Zx, 0,
        Xy, Yy, Zy, 0,
        Xz, Yz, Zz, 0,
        -(Xx * Eye[0] + Xy * Eye[1] + Xz * Eye[2]),
        -(Yx * Eye[0] + Yy * Eye[1] + Yz * Eye[2]),
        -(Zx * Eye[0] + Zy * Eye[1] + Zz * Eye[2]),
        1
    ]);
}

function Mat4Multiply(A, B)
{
    const Out = new Float32Array(16);
    for (let Col = 0; Col < 4; ++Col)
    {
        const B0 = B[Col * 4], B1 = B[Col * 4 + 1], B2 = B[Col * 4 + 2], B3 = B[Col * 4 + 3];
        Out[Col * 4]     = A[0] * B0 + A[4] * B1 + A[8]  * B2 + A[12] * B3;
        Out[Col * 4 + 1] = A[1] * B0 + A[5] * B1 + A[9]  * B2 + A[13] * B3;
        Out[Col * 4 + 2] = A[2] * B0 + A[6] * B1 + A[10] * B2 + A[14] * B3;
        Out[Col * 4 + 3] = A[3] * B0 + A[7] * B1 + A[11] * B2 + A[15] * B3;
    }
    return Out;
}

function ProjectWorldToScreen(ViewProj, WorldPt, Width, Height)
{
    const X = WorldPt[0], Y = WorldPt[1], Z = WorldPt[2];
    const Cx = ViewProj[0] * X + ViewProj[4] * Y + ViewProj[8]  * Z + ViewProj[12];
    const Cy = ViewProj[1] * X + ViewProj[5] * Y + ViewProj[9]  * Z + ViewProj[13];
    const Cw = ViewProj[3] * X + ViewProj[7] * Y + ViewProj[11] * Z + ViewProj[15];
    if (Cw <= 0.1) return null;
    const InvW = 1.0 / Cw;
    return [
        (Cx * InvW * 0.5 + 0.5) * Width,
        (0.5 - Cy * InvW * 0.5) * Height,
        Cw
    ];
}

function DistPointToSegment2D(Px, Py, Ax, Ay, Bx, By)
{
    const Ex = Bx - Ax, Ey = By - Ay;
    const LenSq = Math.max(1e-5, Ex * Ex + Ey * Ey);
    const T = Clamp(((Px - Ax) * Ex + (Py - Ay) * Ey) / LenSq, 0.0, 1.0);
    return Math.hypot(Px - (Ax + Ex * T), Py - (Ay + Ey * T));
}

function ClosestAxisParamToRay(AxisOrigin, AxisDir, RayOrigin, RayDir)
{
    const Wx = AxisOrigin[0] - RayOrigin[0];
    const Wy = AxisOrigin[1] - RayOrigin[1];
    const Wz = AxisOrigin[2] - RayOrigin[2];

    const A = AxisDir[0] * AxisDir[0] + AxisDir[1] * AxisDir[1] + AxisDir[2] * AxisDir[2];
    const B = AxisDir[0] * RayDir[0]  + AxisDir[1] * RayDir[1]  + AxisDir[2] * RayDir[2];
    const C = RayDir[0]  * RayDir[0]  + RayDir[1]  * RayDir[1]  + RayDir[2]  * RayDir[2];
    const D = AxisDir[0] * Wx + AxisDir[1] * Wy + AxisDir[2] * Wz;
    const E = RayDir[0]  * Wx + RayDir[1]  * Wy + RayDir[2]  * Wz;

    const Denom = A * C - B * B;
    if (Math.abs(Denom) < 1e-5) return 0.0;
    return (B * E - C * D) / Denom;
}

/*==========================================================================================================================================
                                             CALIBRATED DARK-STUDIO SHADERS (PURE-SDF)
==========================================================================================================================================*/
const SKY_VS = `#version 300 es
precision highp float;
out vec2 vNdc;
void main() {
    vec2 pts[3] = vec2[](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
    vNdc = pts[gl_VertexID];
    gl_Position = vec4(vNdc, 0.9999, 1.0);
}`;

const SKY_FS = `#version 300 es
precision highp float;
in vec2 vNdc;
uniform vec3 uCamFwd;
uniform vec3 uCamRight;
uniform vec3 uCamUp;
uniform float uTanHalfFov;
uniform float uAspect;
uniform vec3 uSunDir;
uniform float uExposure;
uniform int uAtmosMode;
out vec4 fragColor;

vec3 acesFilmSky(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 rd = normalize(uCamFwd + vNdc.x * uAspect * uTanHalfFov * uCamRight + vNdc.y * uTanHalfFov * uCamUp);
    float up = clamp(rd.y, -1.0, 1.0);
    float sunDot = max(dot(rd, normalize(uSunDir)), 0.0);

    vec3 zenithCol, horizCol, nadirCol, sunTint;
    if (uAtmosMode == 1) {
        zenithCol = vec3(0.015, 0.022, 0.042);
        horizCol  = vec3(0.068, 0.056, 0.065);
        nadirCol  = vec3(0.008, 0.011, 0.018);
        sunTint   = vec3(0.45, 0.24, 0.12);
    } else if (uAtmosMode == 2) {
        zenithCol = vec3(0.036, 0.062, 0.108);
        horizCol  = vec3(0.095, 0.125, 0.165);
        nadirCol  = vec3(0.014, 0.022, 0.032);
        sunTint   = vec3(0.32, 0.28, 0.22);
    } else {
        zenithCol = vec3(0.014, 0.017, 0.024);
        horizCol  = vec3(0.042, 0.050, 0.064);
        nadirCol  = vec3(0.007, 0.009, 0.014);
        sunTint   = vec3(0.24, 0.20, 0.15);
    }

    vec3 col = up >= 0.0
        ? mix(horizCol, zenithCol, pow(up, 0.58))
        : mix(horizCol, nadirCol, pow(-up, 0.45));

    float horizonBand = exp(-abs(up) * 8.0);
    col += sunTint * (pow(sunDot, 10.0) * 0.25 + pow(sunDot, 96.0) * 0.55) * (0.45 + 0.55 * horizonBand);
    vec3 mapped = acesFilmSky(col * uExposure);
    fragColor = vec4(pow(mapped, vec3(1.0 / 2.2)), 1.0);
}`;

/*------------------------------------------------------------------------------------------------------------------------------------------
  PURE-SDF LANDSCAPE BOX-PROXY RAYMARCHING SHADERS (ZERO POLYGON TERRAIN/WATER MESHES!)
------------------------------------------------------------------------------------------------------------------------------------------*/
const PURE_SDF_LANDSCAPE_VS = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aUnitBoxPos; // [0..1]^3 unit bounding box corners
uniform mat4 uViewProj;
uniform vec3 uBoxMin;
uniform vec3 uBoxMax;
out vec3 vWorldPos;

void main() {
    vec3 wp = mix(uBoxMin, uBoxMax, aUnitBoxPos);
    vWorldPos = wp;
    gl_Position = uViewProj * vec4(wp, 1.0);
}`;

const PURE_SDF_LANDSCAPE_FS = `#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
precision highp sampler3D;

in vec3 vWorldPos;
out vec4 fragColor;

uniform mat4 uViewProj;
uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform float uSeaLevel;
uniform float uExposure;
uniform int uAtmosMode;
uniform int uLensMode;
uniform int uShowContours;
uniform int uShowWireGrid;
uniform int uShowInlandWater;
uniform int uIsSelected;
uniform float uTime;
uniform vec4 uBrushRing; // (wx, wy, wz, radiusM)

uniform vec3 uBoxMin;
uniform vec3 uBoxMax;
uniform float uSlabBottom;
uniform float uMaxRegionH;
uniform vec2 uFieldRes;     // (nx, nz) of uSdfFieldTex
uniform float uSimGridRes;  // res of uSimTerrainTex when uSimActive == 1
uniform float uSimBaseFloorY; // world Y offset of GpuErosionEngine5079 textures

// Authoring SDF fields
uniform sampler2D uSdfFieldTex;  // R=height, G=sdf2D, B=waterChannel, A=falloff
uniform sampler2D uColorAuxTex;  // RGB=lithology/lens albedo, A=wetness/mapLens
uniform sampler2D uMaxBlockTex;  // 32x32 macro block: R=maxH, G=minSdf2D
uniform int uHasMapLens;
uniform int uHasVol3D;
uniform vec3 uVolMin;
uniform vec3 uVolMax;
uniform sampler3D uVolSdf3DTex;

// Live GPU Erosion Simulation fields (5079e13 direct GPU textures, zero CPU mesh!)
uniform int uSimActive;
uniform sampler2D uSimTerrainTex;  // R=bedrock, G=coarseSed, B=fineSed, A=water
uniform sampler2D uSimSnowTex;     // R=snow, G=ice
uniform sampler2D uSimChemTex;     // R=rust, G=salt, B=varnish/patina, A=hydrolysis
uniform sampler2D uSimFrostTex;    // R=damage, G=aperture
uniform sampler2D uSimMineralTex;
uniform sampler2D uSimVelocityTex;
uniform sampler2D uSimInitialTex;

uniform int uMaterialTheme;
uniform vec4 uHardnessParams;
uniform vec4 uStrataOrient;
uniform vec4 uClimate;
uniform vec4 uLayerVis;
uniform float uSeed;
uniform float uChemWeather;

${COMMON_GEOLOGY_GLSL}

vec3 acesFilmT(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec2 worldToUv(vec2 xz) {
    return clamp((xz - uBoxMin.xz) / max(uBoxMax.xz - uBoxMin.xz, vec2(1.0)), vec2(0.0), vec2(1.0));
}

vec4 sampleFieldTexBilinear(sampler2D tex, vec2 uv, vec2 res) {
    vec2 st = clamp(uv, vec2(0.5 / res.x, 0.5 / res.y), vec2(1.0 - 0.5 / res.x, 1.0 - 0.5 / res.y)) * res - 0.5;
    ivec2 i0 = ivec2(floor(st));
    vec2 f = fract(st);
    ivec2 maxI = ivec2(int(res.x) - 1, int(res.y) - 1);
    vec4 c00 = texelFetch(tex, clamp(i0, ivec2(0), maxI), 0);
    vec4 c10 = texelFetch(tex, clamp(i0 + ivec2(1, 0), ivec2(0), maxI), 0);
    vec4 c01 = texelFetch(tex, clamp(i0 + ivec2(0, 1), ivec2(0), maxI), 0);
    vec4 c11 = texelFetch(tex, clamp(i0 + ivec2(1, 1), ivec2(0), maxI), 0);
    return mix(mix(c00, c10, f.x), mix(c01, c11, f.x), f.y);
}

float evalTopHeightAtUv(vec2 uv) {
    if (uSimActive == 1) {
        vec4 t = sampleGridBilinear(uSimTerrainTex, uv, uSimGridRes);
        return uSimBaseFloorY + t.r + t.g + t.b;
    }
    return sampleFieldTexBilinear(uSdfFieldTex, uv, uFieldRes).r;
}

float evalWaterDepthAtUv(vec2 uv) {
    if (uSimActive == 1) {
        return max(0.0, sampleGridBilinear(uSimTerrainTex, uv, uSimGridRes).a);
    }
    vec4 f = sampleFieldTexBilinear(uSdfFieldTex, uv, uFieldRes);
    float chan = max(0.0, f.b - 0.22);
    return chan > 0.0 ? chan * 2.2 : 0.0;
}

float evalLandscapeSdf(vec3 p, out float outTopH, out float outSdf2D) {
    vec2 uv = worldToUv(p.xz);
    vec4 f = sampleFieldTexBilinear(uSdfFieldTex, uv, uFieldRes);
    outSdf2D = f.g;
    outTopH = (uSimActive == 1)
        ? (uSimBaseFloorY + dot(sampleGridBilinear(uSimTerrainTex, uv, uSimGridRes).rgb, vec3(1.0)))
        : f.r;

    vec2 span = max(uBoxMax.xz - uBoxMin.xz, vec2(1.0));
    float cell = max(span.x / max(uFieldRes.x - 1.0, 1.0), span.y / max(uFieldRes.y - 1.0, 1.0));
    float skirtMaxD = cell * 1.45;
    float dTop = (p.y - outTopH) * 0.78;
    float dBot = uSlabBottom - p.y;
    float dMask = outSdf2D - skirtMaxD;
    float d = max(dTop, max(dBot, dMask));

    if (uHasVol3D == 1) {
        if (p.x >= uVolMin.x && p.x <= uVolMax.x &&
            p.y >= uVolMin.y && p.y <= uVolMax.y &&
            p.z >= uVolMin.z && p.z <= uVolMax.z) {
            vec3 uvw = clamp((p - uVolMin) / max(uVolMax - uVolMin, vec3(1e-3)), vec3(0.002), vec3(0.998));
            float dVol = texture(uVolSdf3DTex, uvw).r;
            // Smooth edge blend into 2.5D slab
            vec3 edgeDist = min(p - uVolMin, uVolMax - p);
            float eMin = min(edgeDist.x, min(edgeDist.y, edgeDist.z));
            float w = smoothstep(0.0, max(cell * 1.5, 4.0), eMin);
            d = mix(d, dVol, w);
        }
    }
    return d;
}

float evalLandscapeSdfSimple(vec3 p) {
    float h, d2;
    return evalLandscapeSdf(p, h, d2);
}

vec3 evalLandscapeNormal(vec3 p, float eps) {
    vec2 e = vec2(eps, 0.0);
    float dx = evalLandscapeSdfSimple(p + e.xyy) - evalLandscapeSdfSimple(p - e.xyy);
    float dy = evalLandscapeSdfSimple(p + e.yxy) - evalLandscapeSdfSimple(p - e.yxy);
    float dz = evalLandscapeSdfSimple(p + e.yyx) - evalLandscapeSdfSimple(p - e.yyx);
    return safeNorm3(vec3(dx, dy, dz), vec3(0.0, 1.0, 0.0));
}

vec2 intersectAABB(vec3 ro, vec3 rd, vec3 bmin, vec3 bmax) {
    vec3 invD = 1.0 / (sign(rd) * max(abs(rd), vec3(1e-6)));
    vec3 t0 = (bmin - ro) * invD;
    vec3 t1 = (bmax - ro) * invD;
    vec3 tsmall = min(t0, t1);
    vec3 tbig = max(t0, t1);
    float tEnter = max(max(tsmall.x, tsmall.y), tsmall.z);
    float tExit = min(min(tbig.x, tbig.y), tbig.z);
    return vec2(max(0.0, tEnter), tExit);
}

float computeSdfShadow(vec3 p, vec3 sunDir, float cellSize) {
    vec3 origin = p + vec3(0.0, 0.35, 0.0) + sunDir * max(0.8, cellSize * 0.45);
    vec2 boxT = intersectAABB(origin, sunDir, uBoxMin, uBoxMax);
    if (boxT.y <= boxT.x) return 1.0;
    float maxT = min(boxT.y, 1600.0);
    float t = boxT.x;
    float res = 1.0;
    for (int i = 0; i < 36; i++) {
        if (t >= maxT) break;
        vec3 sp = origin + sunDir * t;
        float d = evalLandscapeSdfSimple(sp);
        if (d < 0.08) return 0.14;
        res = min(res, clamp(8.0 * d / max(t, 1.0), 0.14, 1.0));
        t += max(cellSize * 0.75, d * 0.85);
    }
    return clamp(res, 0.14, 1.0);
}

float computeSdfAo(vec3 p, vec3 n, float cellSize) {
    float occ = 0.0;
    float weight = 1.0;
    for (int i = 1; i <= 4; i++) {
        float dist = float(i) * max(2.2, cellSize * 0.75);
        float d = evalLandscapeSdfSimple(p + n * dist);
        occ += max(0.0, dist - d) / dist * weight;
        weight *= 0.55;
    }
    return clamp(1.0 - occ * 0.48, 0.30, 1.0);
}

vec3 turboRampGlsl(float x) {
    float t = clamp(x, 0.0, 1.0);
    vec3 c0 = vec3(0.05, 0.20, 0.42);
    vec3 c1 = vec3(0.08, 0.42, 0.28);
    vec3 c2 = vec3(0.58, 0.42, 0.10);
    vec3 c3 = vec3(0.62, 0.14, 0.09);
    if (t < 0.35) return mix(c0, c1, t / 0.35);
    if (t < 0.70) return mix(c1, c2, (t - 0.35) / 0.35);
    return mix(c2, c3, (t - 0.70) / 0.30);
}

vec3 computeRockAlbedo(
    vec3 pHit, vec3 N, int theme, vec4 hardnessParams, vec4 strataOrient,
    float seed, float lithVis, int unusedMode, float unusedFabric, float chemVis,
    vec4 chemCell, vec4 frostCell, vec4 mineralCell
) {
    vec3 pSim = vec3(pHit.x, max(0.0, pHit.y - uSimBaseFloorY), pHit.z);
    float hardness = evalRockHardness3D(pSim, hardnessParams, strataOrient, seed);

    vec3 softRockCol, midRockCol, hardRockCol, summitCol, basinFloorCol, mossCol = vec3(0.0);
    if (theme == 1) {
        softRockCol = vec3(0.048, 0.047, 0.050); midRockCol = vec3(0.120, 0.064, 0.044);
        hardRockCol = vec3(0.198, 0.122, 0.082); summitCol  = vec3(0.270, 0.272, 0.288);
        basinFloorCol = vec3(0.034, 0.034, 0.037); mossCol = vec3(0.098, 0.140, 0.052);
    } else if (theme == 2) {
        softRockCol = vec3(0.098, 0.094, 0.100); midRockCol = vec3(0.188, 0.180, 0.180);
        hardRockCol = vec3(0.330, 0.300, 0.290); summitCol  = vec3(0.385, 0.380, 0.390);
        basinFloorCol = vec3(0.112, 0.104, 0.098);
    } else if (theme == 3) {
        softRockCol = vec3(0.245, 0.092, 0.064); midRockCol = vec3(0.385, 0.155, 0.092);
        hardRockCol = vec3(0.495, 0.415, 0.305); summitCol  = vec3(0.460, 0.405, 0.320);
        basinFloorCol = vec3(0.055, 0.052, 0.058);
    } else if (theme == 4) {
        softRockCol = vec3(0.055, 0.062, 0.072); midRockCol = vec3(0.095, 0.108, 0.124);
        hardRockCol = vec3(0.235, 0.132, 0.078); summitCol  = vec3(0.210, 0.205, 0.198);
        basinFloorCol = vec3(0.042, 0.046, 0.052); mossCol = vec3(0.125, 0.185, 0.058);
    } else if (theme == 5) {
        softRockCol = vec3(0.165, 0.105, 0.075); midRockCol = vec3(0.335, 0.205, 0.125);
        hardRockCol = vec3(0.440, 0.315, 0.195); summitCol  = vec3(0.195, 0.135, 0.108);
        basinFloorCol = vec3(0.145, 0.118, 0.096);
    } else if (theme == 6) {
        softRockCol = vec3(0.135, 0.106, 0.092); midRockCol = vec3(0.175, 0.142, 0.122);
        hardRockCol = vec3(0.365, 0.340, 0.312); summitCol  = vec3(0.210, 0.175, 0.148);
        basinFloorCol = vec3(0.335, 0.315, 0.292);
    } else if (theme == 7) {
        softRockCol = vec3(0.088, 0.090, 0.096); midRockCol = vec3(0.168, 0.170, 0.178);
        hardRockCol = vec3(0.315, 0.318, 0.326); summitCol  = vec3(0.365, 0.368, 0.378);
        basinFloorCol = vec3(0.070, 0.072, 0.078);
    } else if (theme == 8) {
        softRockCol = vec3(0.048, 0.050, 0.056); midRockCol = vec3(0.118, 0.098, 0.078);
        hardRockCol = vec3(0.175, 0.148, 0.122); summitCol  = vec3(0.220, 0.215, 0.210);
        basinFloorCol = vec3(0.042, 0.044, 0.046); mossCol = vec3(0.115, 0.245, 0.048);
    } else if (theme == 9) {
        softRockCol = vec3(0.175, 0.132, 0.098); midRockCol = vec3(0.335, 0.232, 0.148);
        hardRockCol = vec3(0.445, 0.355, 0.245); summitCol  = vec3(0.285, 0.215, 0.155);
        basinFloorCol = vec3(0.395, 0.355, 0.285); mossCol = vec3(0.072, 0.215, 0.055);
    } else {
        softRockCol = vec3(0.115, 0.068, 0.062); midRockCol = vec3(0.285, 0.148, 0.088);
        hardRockCol = vec3(0.395, 0.305, 0.215); summitCol  = vec3(0.340, 0.258, 0.185);
        basinFloorCol = vec3(0.165, 0.112, 0.078);
    }

    vec3 rockAlbedo = mix(softRockCol, midRockCol, smoothstep(0.18, 0.54, hardness));
    rockAlbedo = mix(rockAlbedo, hardRockCol, smoothstep(0.54, 0.88, hardness));

    float authoredMix = 0.0;
    int renderBedIdx = strataBedIndexAt(strataColumnCoord(pSim, strataOrient, seed));
    if (renderBedIdx >= 0) {
        vec3 bedCol = clamp(uStrataBedsC[renderBedIdx].rgb, vec3(0.0), vec3(1.0));
        bedCol *= 0.84 + 0.32 * hardness;
        authoredMix = clamp(uStrataColumnMeta.w, 0.0, 1.0);
        rockAlbedo = mix(rockAlbedo, bedCol, authoredMix);
    }

    float elevFrac = clamp(pSim.y / max(strataOrient.w, 1.0), 0.0, 1.2);
    rockAlbedo = mix(rockAlbedo, summitCol, smoothstep(0.76, 1.08, elevFrac) * 0.48 * (1.0 - 0.78 * authoredMix));
    rockAlbedo = mix(basinFloorCol, rockAlbedo, mix(smoothstep(0.03, 0.20, elevFrac), 1.0, authoredMix * 0.82));

    if (theme == 1 || theme == 4 || theme == 8) {
        float mossTop = theme == 8 ? 0.82 : 0.66;
        float mossFlora = smoothstep(0.42, 0.88, N.y) * (1.0 - smoothstep(mossTop - 0.30, mossTop, elevFrac));
        rockAlbedo = mix(rockAlbedo, mossCol, mossFlora * 0.85 * (1.0 - 0.78 * authoredMix));
    }

    if (lithVis < 0.999) {
        rockAlbedo = mix(vec3(0.24, 0.23, 0.22), rockAlbedo, lithVis);
    }

    // Mineral seepage & Chemical weathering stains
    if (chemVis > 0.001) {
        float rustAmt = clamp(chemCell.r + mineralCell.r * 0.35, 0.0, 1.0) * chemVis;
        float saltAmt = clamp(chemCell.g + mineralCell.a * 0.35, 0.0, 1.0) * chemVis;
        float patinaAmt = clamp(-chemCell.b + mineralCell.g * 0.30, 0.0, 1.0) * chemVis;
        float varnishAmt = clamp(chemCell.b, 0.0, 1.0) * chemVis;
        float altAmt = clamp(chemCell.a, 0.0, 1.0) * chemVis;
        rockAlbedo = mix(rockAlbedo, vec3(0.58, 0.52, 0.42), smoothstep(0.28, 0.92, altAmt) * 0.48);
        rockAlbedo = mix(rockAlbedo, mix(vec3(0.45, 0.20, 0.06), vec3(0.16, 0.07, 0.035), smoothstep(0.35, 0.95, rustAmt)), smoothstep(0.05, 0.65, rustAmt) * 0.78);
        rockAlbedo = mix(rockAlbedo, mix(vec3(0.11, 0.42, 0.33), vec3(0.07, 0.24, 0.48), smoothstep(0.35, 0.95, patinaAmt)), smoothstep(0.05, 0.65, patinaAmt) * 0.75);
        rockAlbedo = mix(rockAlbedo, mix(rockAlbedo * vec3(0.62, 0.52, 0.46), vec3(0.145, 0.095, 0.070), 0.55), smoothstep(0.18, 0.88, varnishAmt) * 0.52);
        rockAlbedo = mix(rockAlbedo, vec3(0.88, 0.87, 0.82), smoothstep(0.12, 0.75, saltAmt) * 0.78);
    }

    // Subtle frost micro-crack darkening
    float frostDmg = clamp(frostCell.r, 0.0, 1.0);
    rockAlbedo = mix(rockAlbedo, rockAlbedo * 0.68, frostDmg * 0.42);
    return rockAlbedo;
}

void main() {
    vec3 ro = uCamPos;
    vec3 rd = safeNorm3(vWorldPos - uCamPos, vec3(0.0, -1.0, 0.0));
    vec2 hitBox = intersectAABB(ro, rd, uBoxMin, uBoxMax);
    if (hitBox.y <= hitBox.x) discard;

    vec2 spanXZ = max(uBoxMax.xz - uBoxMin.xz, vec2(1.0));
    float cellSize = max(spanXZ.x / max(uFieldRes.x - 1.0, 1.0), spanXZ.y / max(uFieldRes.y - 1.0, 1.0));
    float stepMin = max(0.32, cellSize * 0.25);

    float t = hitBox.x + 0.02;
    float prevT = t;
    bool hit = false;
    bool hitWater = false;
    float waterHitT = 0.0;
    float hitTopH = 0.0;
    float hitSdf2D = 0.0;

    for (int i = 0; i < 168; i++) {
        if (t > hitBox.y) break;
        vec3 p = ro + rd * t;
        vec2 uv = worldToUv(p.xz);

        // Conservative 32x32 macro-block sky skip (disabled when 3D caves/arches exist near volume)
        if (uSimActive == 0) {
            ivec2 bIdx = clamp(ivec2(floor(uv * 32.0)), ivec2(0), ivec2(31));
            vec4 blk = texelFetch(uMaxBlockTex, bIdx, 0);
            float blkMaxH = blk.r;
            float blkMinSdf2 = blk.g;
            if (p.y > blkMaxH + 5.0 && (uHasVol3D == 0 || p.y > uVolMax.y + 3.0)) {
                if (rd.y >= 0.0 && p.y > uMaxRegionH + 6.0) break;
                float skip = max(stepMin, min(cellSize * 2.2, (p.y - blkMaxH - 3.0) / max(0.25, abs(rd.y) + 0.35)));
                prevT = t;
                t += skip;
                continue;
            }
            if (blkMinSdf2 > cellSize * 2.0) {
                float skip = max(stepMin, min(cellSize * 2.4, blkMinSdf2 - cellSize * 1.5));
                prevT = t;
                t += skip;
                continue;
            }
        }

        // Check inland water surface crossing
        if (uShowInlandWater == 1 && !hitWater) {
            float wD = evalWaterDepthAtUv(uv);
            if (wD > 0.08) {
                float wSurfY = evalTopHeightAtUv(uv) + wD;
                float sdf2DCheck = sampleFieldTexBilinear(uSdfFieldTex, uv, uFieldRes).g;
                if (p.y <= wSurfY && p.y >= uSlabBottom && sdf2DCheck <= cellSize) {
                    hitWater = true;
                    waterHitT = mix(prevT, t, 0.5);
                }
            }
        }

        float d = evalLandscapeSdf(p, hitTopH, hitSdf2D);
        float eps = clamp(0.0011 * t, 0.04, 0.60);
        if (d <= eps) {
            // 4-step bisection refinement for razor-sharp Pure-SDF intersection
            float lo = prevT;
            float hi = t;
            for (int b = 0; b < 4; b++) {
                float mid = 0.5 * (lo + hi);
                float dm = evalLandscapeSdfSimple(ro + rd * mid);
                if (dm <= 0.0) hi = mid; else lo = mid;
            }
            t = hi;
            hit = true;
            break;
        }
        prevT = t;
        t += max(stepMin, d * 0.78);
    }

    if (!hit) discard;

    vec3 pHit = ro + rd * t;
    vec2 uvHit = worldToUv(pHit.xz);
    evalLandscapeSdf(pHit, hitTopH, hitSdf2D);
    float activeCell = (uSimActive == 1)
        ? min(cellSize, max(spanXZ.x, spanXZ.y) / max(uSimGridRes - 1.0, 1.0))
        : cellSize;
    float normEps = clamp(max(0.28, activeCell * 0.38), 0.28, 2.2);
    vec3 N = evalLandscapeNormal(pHit, normEps);
    vec3 V = normalize(uCamPos - pHit);
    vec3 L = normalize(uSunDir);

    // Exact hardware depth write so multiple SDF regions, ocean, boulders & particles compose seamlessly!
    vec4 clipPos = uViewProj * vec4(pHit, 1.0);
    gl_FragDepth = clamp((clipPos.z / clipPos.w) * 0.5 + 0.5, 0.0, 0.999999);

    vec4 fieldCell = sampleFieldTexBilinear(uSdfFieldTex, uvHit, uFieldRes);
    vec4 auxCell = sampleFieldTexBilinear(uColorAuxTex, uvHit, uFieldRes);
    float falloff = fieldCell.a;
    float slopeDeg = acos(clamp(N.y, -1.0, 1.0)) * 57.2957795;

    // Base Albedo
    vec3 baseCol = auxCell.rgb;
    float wetness = auxCell.a;
    float waterDepth = evalWaterDepthAtUv(uvHit);

    if (uSimActive == 1) {
        vec4 tCell = sampleGridBilinear(uSimTerrainTex, uvHit, uSimGridRes);
        vec4 snowCell = sampleGridBilinear(uSimSnowTex, uvHit, uSimGridRes);
        vec4 chemCell = sampleGridBilinear(uSimChemTex, uvHit, uSimGridRes);
        vec4 frostCell = sampleGridBilinear(uSimFrostTex, uvHit, uSimGridRes);
        vec4 mineralCell = sampleGridBilinear(uSimMineralTex, uvHit, uSimGridRes);
        vec4 initCell = sampleGridBilinear(uSimInitialTex, uvHit, uSimGridRes);

        float rockH = tCell.r;
        float coarseSed = tCell.g;
        float fineSed = tCell.b;
        waterDepth = max(0.0, tCell.a);
        float initH = initCell.r + initCell.g + initCell.b;
        float deltaH = (rockH + coarseSed + fineSed) - initH;

        vec3 rockAl = computeRockAlbedo(
            pHit, N, uMaterialTheme, uHardnessParams, uStrataOrient,
            uSeed, uLayerVis.x, 0, uLayerVis.y, uChemWeather,
            chemCell, frostCell, mineralCell
        );

        // Coarse talus & fine alluvium / aeolian sand deposits
        vec3 coarseCol = (uMaterialTheme == 3 || uMaterialTheme == 5 || uMaterialTheme == 6)
            ? vec3(0.42, 0.28, 0.16)
            : (uMaterialTheme == 7 ? vec3(0.24, 0.24, 0.26) : vec3(0.29, 0.24, 0.18));
        vec3 fineCol = (uMaterialTheme == 3 || uMaterialTheme == 5)
            ? vec3(0.62, 0.44, 0.25)
            : (uMaterialTheme == 7 ? vec3(0.28, 0.28, 0.30) : vec3(0.50, 0.42, 0.30));

        float coarseW = smoothstep(0.04, 0.65, coarseSed);
        float fineW = smoothstep(0.03, 0.45, fineSed);
        baseCol = mix(rockAl, coarseCol, coarseW * 0.85);
        baseCol = mix(baseCol, fineCol, fineW * 0.88);

        // Snow & Glacial Blue Ice
        float snowT = clamp(snowCell.r / 0.45, 0.0, 1.0) * uLayerVis.z * smoothstep(0.28, 0.72, N.y);
        float iceT = clamp(snowCell.g / 0.85, 0.0, 1.0) * uLayerVis.z;
        baseCol = mix(baseCol, vec3(0.55, 0.76, 0.90), iceT * 0.84);
        baseCol = mix(baseCol, vec3(0.86, 0.88, 0.94), snowT * 0.92);
        wetness = smoothstep(0.005, 0.14, waterDepth);

        if (uLensMode == 1) {
            // Sedimentation Cut/Fill lens
            float cf = clamp(deltaH * 0.12 + 0.5, 0.0, 1.0);
            baseCol = mix(vec3(0.62, 0.14, 0.10), vec3(0.08, 0.42, 0.52), cf);
        } else if (uLensMode == 4) {
            baseCol = mix(vec3(0.22, 0.21, 0.20), vec3(0.66, 0.52, 0.30), fineW);
        } else if (uLensMode == 5) {
            baseCol = mix(vec3(0.14, 0.15, 0.17), vec3(0.85, 0.92, 0.98), clamp(snowT + iceT, 0.0, 1.0));
        } else if (uLensMode == 6) {
            baseCol = mix(vec3(0.15, 0.16, 0.18), vec3(0.06, 0.58, 0.82), smoothstep(0.01, 0.8, waterDepth));
        } else if (uLensMode == 9) {
            float mTot = clamp(mineralCell.r + mineralCell.g + mineralCell.b + chemCell.r + chemCell.g, 0.0, 1.5) / 1.5;
            baseCol = mix(vec3(0.16, 0.16, 0.18), vec3(0.84, 0.42, 0.12), mTot);
        } else if (uLensMode == 10) {
            baseCol = mix(vec3(0.16, 0.16, 0.18), vec3(0.32, 0.68, 0.92), clamp(frostCell.r * 1.4, 0.0, 1.0));
        }
    }

    // Underside dark basalt slab & cutaway rim
    if (N.y < -0.60) {
        baseCol = vec3(0.065, 0.070, 0.078);
    } else if (abs(N.y) < 0.35 && hitSdf2D > -cellSize * 0.6 && pHit.y < hitTopH - 1.5) {
        baseCol = mix(baseCol * 0.65, vec3(0.075, 0.078, 0.085), 0.72);
    }

    // Diagnostic Lens Overrides (shared between Authoring & Simulated modes)
    if (uHasMapLens == 1 && uLensMode == 0) {
        baseCol = auxCell.rgb;
    } else if (uLensMode == 1 && uSimActive == 0) {
        baseCol = mix(vec3(0.14, 0.15, 0.17), vec3(0.56, 0.44, 0.16), smoothstep(0.0, 1.0, falloff));
    } else if (uLensMode == 2) {
        float hNorm = clamp((pHit.y - uSeaLevel) / max(60.0, uMaxRegionH - uSeaLevel), 0.0, 1.0);
        baseCol = turboRampGlsl(hNorm);
    } else if (uLensMode == 3) {
        float sNorm = clamp(slopeDeg / 85.0, 0.0, 1.0);
        baseCol = mix(vec3(0.10, 0.32, 0.24), vec3(0.72, 0.20, 0.10), sNorm);
    } else if (uLensMode == 4 && uSimActive == 0) {
        baseCol = vec3(0.28, 0.27, 0.26);
    }

    // SDF Horizon-Angle Soft Shadow & Multi-Radius SDF AO
    float shadow = (N.y < -0.5) ? 0.25 : computeSdfShadow(pHit, L, cellSize);
    float sdfAo = computeSdfAo(pHit, N, cellSize);

    // Calibrated Dark-Studio Physically-Inspired Lighting
    float NdotL = max(dot(N, L), 0.0);
    vec3 rimDir = normalize(vec3(-L.x, 0.42, -L.z));
    float rimDiff = max(dot(N, rimDir), 0.0);
    float skyF = 0.5 + 0.5 * N.y;

    vec3 sunCol = uAtmosMode == 1 ? vec3(2.80, 1.85, 1.15) : (uAtmosMode == 2 ? vec3(3.05, 2.88, 2.55) : vec3(2.65, 2.38, 1.98));
    vec3 skyCol = uAtmosMode == 1 ? vec3(0.24, 0.20, 0.28) : (uAtmosMode == 2 ? vec3(0.42, 0.54, 0.72) : vec3(0.20, 0.26, 0.36));
    vec3 groundCol = vec3(0.045, 0.042, 0.040);

    vec3 lit = baseCol * (
        sunCol * (NdotL * shadow) +
        mix(groundCol, skyCol, skyF) * (0.72 * sdfAo) +
        vec3(0.16, 0.20, 0.28) * (rimDiff * 0.40 * sdfAo)
    );

    // Wetness darkening & grazing specular sheen
    if (wetness > 0.02 && N.y > 0.1) {
        lit *= mix(1.0, 0.62, wetness * 0.85);
        vec3 H = normalize(L + V);
        float wetSpec = pow(max(dot(N, H), 0.0), 72.0) * 0.42 * wetness;
        lit += sunCol * wetSpec;
    }

    // Pure-SDF Inland Water Volume Ray-Composition (Zero Water Polygon Meshes!)
    if (hitWater && waterHitT < t) {
        float colDepth = max(0.05, t - waterHitT);
        vec3 wPos = ro + rd * waterHitT;
        float flow = uTime * 1.8;
        float wnx = cos(wPos.x * 0.22 + flow) * 0.032 + sin((wPos.x + wPos.z) * 0.11 - flow * 0.7) * 0.024;
        float wnz = sin(wPos.z * 0.21 - flow * 0.85) * 0.032 + cos((wPos.x - wPos.z) * 0.13 + flow * 0.6) * 0.024;
        vec3 wN = normalize(vec3(wnx, 1.0, wnz));
        float wFres = pow(1.0 - max(dot(wN, V), 0.0), 4.0);
        vec3 absorb = exp(-colDepth * vec3(0.42, 0.16, 0.11));
        vec3 waterBody = mix(vec3(0.015, 0.072, 0.095), vec3(0.008, 0.036, 0.062), clamp(colDepth / 6.0, 0.0, 1.0));
        vec3 wSky = uAtmosMode == 1 ? vec3(0.12, 0.09, 0.09) : (uAtmosMode == 2 ? vec3(0.14, 0.20, 0.28) : vec3(0.06, 0.10, 0.15));
        vec3 Hw = normalize(L + V);
        float wSpec = pow(max(dot(wN, Hw), 0.0), 220.0) * 0.72;
        lit = lit * absorb + waterBody * (1.0 - absorb) * 0.82 + mix(vec3(0.0), wSky, clamp(0.15 + wFres * 0.68, 0.0, 0.85)) * 0.55 + sunCol * wSpec * 0.35;
    }

    // 25m / 100m Topographic Contour Lines
    if (uShowContours == 1 && N.y > 0.18) {
        float c25 = abs(fract((pHit.y + 12.5) / 25.0) - 0.5) * 25.0;
        float c100 = abs(fract((pHit.y + 50.0) / 100.0) - 0.5) * 100.0;
        float line25 = 1.0 - smoothstep(0.0, 0.75, c25);
        float line100 = 1.0 - smoothstep(0.0, 1.25, c100);
        lit = mix(lit, vec3(0.88, 0.92, 0.74), clamp(line25 * 0.24 + line100 * 0.45, 0.0, 0.65));
    }

    // 25m Metric Grid Overlay
    if (uShowWireGrid == 1 || uLensMode == 4) {
        vec2 g = abs(fract(pHit.xz / 25.0 - 0.5) - 0.5) * 25.0;
        float gridLine = 1.0 - smoothstep(0.0, 0.75, min(g.x, g.y));
        lit = mix(lit, vec3(0.58, 0.72, 0.82), gridLine * (uLensMode == 4 ? 0.32 : 0.16));
    }

    // Active 3D Brush Cursor Ring
    if (uBrushRing.w > 0.5) {
        float dRing = abs(length(pHit.xz - uBrushRing.xz) - uBrushRing.w);
        float ringAlpha = 1.0 - smoothstep(0.0, max(1.6, uBrushRing.w * 0.045), dRing);
        lit = mix(lit, vec3(0.95, 0.96, 0.78), ringAlpha * 0.88);
    }

    // Subtle aerial perspective & Studio dim when unselected
    float camDist = t;
    float fog = 1.0 - exp(-camDist * 0.000058);
    vec3 fogCol = uAtmosMode == 1 ? vec3(0.055, 0.048, 0.058) : (uAtmosMode == 2 ? vec3(0.085, 0.115, 0.148) : vec3(0.028, 0.034, 0.044));
    lit = mix(lit, fogCol, clamp(fog, 0.0, 0.52));
    if (uIsSelected == 0) lit *= 0.86;

    vec3 mapped = acesFilmT(lit * uExposure);
    fragColor = vec4(pow(mapped, vec3(1.0 / 2.2)), 1.0);
}`;

/*------------------------------------------------------------------------------------------------------------------------------------------
  PURE-SDF ANALYTICAL RAY-PLANE GERSTNER OCEAN (ZERO OCEAN POLYGON MESHES!)
------------------------------------------------------------------------------------------------------------------------------------------*/
const PURE_SDF_OCEAN_VS = `#version 300 es
precision highp float;
out vec2 vNdc;
void main() {
    vec2 pts[3] = vec2[](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
    vNdc = pts[gl_VertexID];
    gl_Position = vec4(vNdc, 0.0, 1.0);
}`;

const PURE_SDF_OCEAN_FS = `#version 300 es
precision highp float;
in vec2 vNdc;
uniform mat4 uViewProj;
uniform vec3 uCamPos;
uniform vec3 uCamFwd;
uniform vec3 uCamRight;
uniform vec3 uCamUp;
uniform float uTanHalfFov;
uniform float uAspect;
uniform vec3 uSunDir;
uniform float uSeaLevel;
uniform float uTime;
uniform float uWaveAmp;
uniform float uExposure;
uniform int uAtmosMode;
out vec4 fragColor;

vec3 acesFilmO(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

float evalWaveH(vec2 p, float t, float amp) {
    float w1 = sin(dot(p, vec2(0.035, 0.022)) + t * 1.35) * 0.52;
    float w2 = cos(dot(p, vec2(-0.026, 0.044)) - t * 1.08) * 0.32;
    float w3 = sin(dot(p, vec2(0.088, -0.065)) + t * 2.15) * 0.16;
    return (w1 + w2 + w3) * amp;
}

void main() {
    vec3 rd = normalize(uCamFwd + vNdc.x * uAspect * uTanHalfFov * uCamRight + vNdc.y * uTanHalfFov * uCamUp);
    if (abs(rd.y) < 1e-4) discard;
    float tPlane = (uSeaLevel - uCamPos.y) / rd.y;
    if (tPlane <= 0.5 || tPlane > 24000.0) discard;

    // 2 iterations to solve exact intersection with Gerstner wave surface
    vec3 wp = uCamPos + rd * tPlane;
    float h1 = evalWaveH(wp.xz, uTime, uWaveAmp);
    float t1 = (uSeaLevel + h1 - uCamPos.y) / rd.y;
    wp = uCamPos + rd * max(0.5, t1);
    float h2 = evalWaveH(wp.xz, uTime, uWaveAmp);
    float tFinal = (uSeaLevel + h2 - uCamPos.y) / rd.y;
    if (tFinal <= 0.5 || tFinal > 24000.0) discard;
    wp = uCamPos + rd * tFinal;

    // Exact hardware gl_FragDepth so SDF terrain & boulders cleanly occlude ocean!
    vec4 clipPos = uViewProj * vec4(wp, 1.0);
    gl_FragDepth = clamp((clipPos.z / clipPos.w) * 0.5 + 0.5, 0.0, 0.999999);

    float eps = 0.65;
    float hx = evalWaveH(wp.xz + vec2(eps, 0.0), uTime, uWaveAmp) - evalWaveH(wp.xz - vec2(eps, 0.0), uTime, uWaveAmp);
    float hz = evalWaveH(wp.xz + vec2(0.0, eps), uTime, uWaveAmp) - evalWaveH(wp.xz - vec2(0.0, eps), uTime, uWaveAmp);
    vec3 N = normalize(vec3(-hx / (2.0 * eps), 1.0, -hz / (2.0 * eps)));

    vec2 p = wp.xz;
    float microX = cos(p.x * 0.14 + uTime * 1.8) * 0.025 + sin((p.x + p.y) * 0.09 - uTime * 1.4) * 0.018;
    float microZ = sin(p.y * 0.13 - uTime * 1.6) * 0.025 + cos((p.x - p.y) * 0.10 + uTime * 1.3) * 0.018;
    N = normalize(N + vec3(microX, 0.0, microZ) * (0.45 + 0.45 * clamp(uWaveAmp, 0.0, 2.0)));

    vec3 V = normalize(uCamPos - wp);
    vec3 L = normalize(uSunDir);
    float fresnel = pow(1.0 - max(dot(N, V), 0.0), 5.0);

    vec3 deepCol = vec3(0.005, 0.020, 0.042);
    vec3 shallowCol = vec3(0.014, 0.056, 0.088);
    vec3 skyRefl = uAtmosMode == 1 ? vec3(0.085, 0.065, 0.075) : (uAtmosMode == 2 ? vec3(0.095, 0.145, 0.205) : vec3(0.040, 0.064, 0.098));
    vec3 bodyCol = mix(deepCol, shallowCol, clamp(0.35 + h2 * 0.18, 0.0, 1.0));
    vec3 col = mix(bodyCol, skyRefl, clamp(0.12 + fresnel * 0.78, 0.0, 0.90));

    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), 260.0) * 0.95 + pow(max(dot(N, H), 0.0), 32.0) * 0.06;
    col += vec3(1.0, 0.88, 0.68) * spec;

    float dist = length(wp - uCamPos);
    float fog = 1.0 - exp(-dist * 0.000105);
    vec3 fogCol = uAtmosMode == 1 ? vec3(0.055, 0.048, 0.058) : (uAtmosMode == 2 ? vec3(0.085, 0.115, 0.148) : vec3(0.028, 0.034, 0.044));
    col = mix(col, fogCol, clamp(fog, 0.0, 0.94));

    vec3 mapped = acesFilmO(col * uExposure);
    float alpha = clamp(0.84 + fresnel * 0.14, 0.80, 0.97);
    fragColor = vec4(pow(mapped, vec3(1.0 / 2.2)), alpha);
}`;

/*------------------------------------------------------------------------------------------------------------------------------------------
  PURE-SDF BOX-PROXY 6-DOF CALVED BOULDER SHADERS (`RockCalving5079` — ZERO BOULDER MESHES!)
------------------------------------------------------------------------------------------------------------------------------------------*/
const PURE_SDF_BOULDER_VS = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aUnitBox;     // [-1.62..+1.62]^3 proxy corners
layout(location = 1) in vec4 aInstCol0;    // (rightScaled.xyz, seedHash)
layout(location = 2) in vec4 aInstCol1;    // (upScaled.xyz, wear)
layout(location = 3) in vec4 aInstCol2;    // (fwdScaled.xyz, radiusY)
layout(location = 4) in vec4 aInstPosMeta; // (worldX, worldY, worldZ, isOutcrop)

uniform mat4 uViewProj;
uniform vec3 uWorldOffset; // (centerX, baseFloorY, centerZ)
out vec3 vWorldPos;
out vec3 vInstMeta;
out vec4 vInstCentre;
out vec3 vBasis0;
out vec3 vBasis1;
out vec3 vBasis2;

void main() {
    mat3 M = mat3(aInstCol0.xyz, aInstCol1.xyz, aInstCol2.xyz);
    vec3 centreWorld = aInstPosMeta.xyz + uWorldOffset;
    vec3 wp = M * aUnitBox + centreWorld;
    vWorldPos = wp;
    vInstMeta = vec3(aInstCol0.w, aInstCol1.w, aInstPosMeta.w);
    vInstCentre = vec4(centreWorld, aInstCol2.w);
    vBasis0 = aInstCol0.xyz;
    vBasis1 = aInstCol1.xyz;
    vBasis2 = aInstCol2.xyz;
    gl_Position = uViewProj * vec4(wp, 1.0);
}`;

const PURE_SDF_BOULDER_FS = `#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;

in vec3 vWorldPos;
in vec3 vInstMeta;
in vec4 vInstCentre;
in vec3 vBasis0;
in vec3 vBasis1;
in vec3 vBasis2;

out vec4 fragColor;

uniform mat4 uViewProj;
uniform sampler2D uTerrainTex;
uniform sampler2D uSnowTex;
uniform sampler2D uChemTex;
uniform sampler2D uMineralTex;
uniform sampler2D uRockSdfTex;
uniform int uRockArchetype;
uniform vec3 uCameraPos;
uniform vec3 uSunDir;
uniform vec4 uRegionXZ;       // (minX, minZ, spanX, spanZ)
uniform float uSimGridRes;
uniform vec4 uHardnessParams;
uniform vec4 uStrataOrient;
uniform vec4 uClimate;
uniform vec4 uLayerVis;
uniform int uMaterialTheme;
uniform float uSeed;
uniform float uChemWeather;
uniform float uExposure;

${COMMON_GEOLOGY_GLSL}

vec4 fetchRockSdfVoxel(int arch, int ix, int iy, int iz) {
    int cx = clamp(ix, 0, 23) + clamp(iz, 0, 23) * 24;
    int cy = clamp(iy, 0, 23) + clamp(arch, 0, 5) * 24;
    return texelFetch(uRockSdfTex, ivec2(cx, cy), 0);
}

vec4 sampleRockSdf3D(int arch, vec3 pLocal, float wearRound) {
    float bound = ${ROCK_SDF_BOUND.toFixed(2)};
    vec3 g = clamp((pLocal + bound) * (23.0 / (2.0 * bound)), vec3(0.0), vec3(22.999));
    ivec3 i0 = ivec3(floor(g));
    vec3 f = g - vec3(i0);
    vec4 c000 = fetchRockSdfVoxel(arch, i0.x, i0.y, i0.z);
    vec4 c100 = fetchRockSdfVoxel(arch, i0.x + 1, i0.y, i0.z);
    vec4 c010 = fetchRockSdfVoxel(arch, i0.x, i0.y + 1, i0.z);
    vec4 c110 = fetchRockSdfVoxel(arch, i0.x + 1, i0.y + 1, i0.z);
    vec4 c001 = fetchRockSdfVoxel(arch, i0.x, i0.y, i0.z + 1);
    vec4 c101 = fetchRockSdfVoxel(arch, i0.x + 1, i0.y, i0.z + 1);
    vec4 c011 = fetchRockSdfVoxel(arch, i0.x, i0.y + 1, i0.z + 1);
    vec4 c111 = fetchRockSdfVoxel(arch, i0.x + 1, i0.y + 1, i0.z + 1);
    vec4 x00 = mix(c000, c100, f.x);
    vec4 x10 = mix(c010, c110, f.x);
    vec4 x01 = mix(c001, c101, f.x);
    vec4 x11 = mix(c011, c111, f.x);
    vec4 vox = mix(mix(x00, x10, f.y), mix(x01, x11, f.y), f.z);
    vec3 ext = max(vec3(0.0), abs(pLocal) - vec3(bound));
    float d = vox.x + length(ext);
    vec3 gradL = safeNorm3(vox.yzw + sign(pLocal) * step(vec3(bound), abs(pLocal)), vec3(0.0, 1.0, 0.0));
    float wRound = clamp(wearRound, 0.0, 1.0) * 0.22;
    if (wRound > 0.0005) {
        float rLen = max(length(pLocal), 1e-5);
        d = mix(d, rLen - 0.88, wRound);
        gradL = safeNorm3(mix(gradL, pLocal / rLen, wRound), gradL);
    }
    return vec4(d, gradL);
}

vec3 acesFilmB(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    mat3 M = mat3(vBasis0, vBasis1, vBasis2);
    mat3 invM = inverse(M);
    vec3 rayWorld = safeNorm3(vWorldPos - uCameraPos, vec3(0.0, -1.0, 0.0));
    vec3 roL = invM * (uCameraPos - vInstCentre.xyz);
    vec3 rdRaw = invM * rayWorld;
    float rayScale = max(length(rdRaw), 1e-5);
    vec3 rdL = rdRaw / rayScale;

    float bnd = ${ROCK_SDF_BOUND.toFixed(2)};
    vec3 invD = 1.0 / (sign(rdL) * max(abs(rdL), vec3(1e-6)));
    vec3 t0 = (-vec3(bnd) - roL) * invD;
    vec3 t1 = (vec3(bnd) - roL) * invD;
    float tEnter = max(0.0, max(max(min(t0.x, t1.x), min(t0.y, t1.y)), min(t0.z, t1.z)));
    float tExit = min(min(max(t0.x, t1.x), max(t0.y, t1.y)), max(t0.z, t1.z));
    if (tExit <= tEnter) discard;

    float wearRound = clamp(vInstMeta.y, 0.0, 1.0);
    float tRay = tEnter;
    bool hit = false;
    vec4 sdfHit = vec4(1.0, 0.0, 1.0, 0.0);
    for (int i = 0; i < 24; i++) {
        if (tRay > tExit) break;
        vec3 p = roL + rdL * tRay;
        sdfHit = sampleRockSdf3D(uRockArchetype, p, wearRound);
        if (sdfHit.x <= 0.004) { hit = true; break; }
        tRay += max(0.015, sdfHit.x * 0.85);
    }
    if (!hit) discard;

    vec3 hitLocal = roL + rdL * tRay;
    sdfHit = sampleRockSdf3D(uRockArchetype, hitLocal, wearRound);
    vec3 sdfWorldPos = M * hitLocal + vInstCentre.xyz;
    vec3 N = safeNorm3(transpose(invM) * sdfHit.yzw, vec3(0.0, 1.0, 0.0));

    vec4 clipPos = uViewProj * vec4(sdfWorldPos, 1.0);
    gl_FragDepth = clamp((clipPos.z / clipPos.w) * 0.5 + 0.5, 0.0, 0.999999);

    vec2 uv = clamp((sdfWorldPos.xz - uRegionXZ.xy) / max(uRegionXZ.zw, vec2(1.0)), vec2(0.001), vec2(0.999));
    vec4 tCell = sampleGridBilinear(uTerrainTex, uv, uSimGridRes);
    vec4 snowCell = sampleGridBilinear(uSnowTex, uv, uSimGridRes);
    float hardness = evalRockHardness3D(sdfWorldPos + vec3(vInstMeta.x * 19.0, 0.0, 0.0), uHardnessParams, uStrataOrient, uSeed);
    vec3 softCol = (uMaterialTheme == 1 || uMaterialTheme == 4 || uMaterialTheme == 8) ? vec3(0.06, 0.06, 0.07) : vec3(0.16, 0.10, 0.08);
    vec3 hardCol = (uMaterialTheme == 3) ? vec3(0.45, 0.36, 0.25) : vec3(0.36, 0.29, 0.21);
    vec3 albedo = mix(softCol, hardCol, clamp(hardness * 0.85 + vInstMeta.x * 0.25, 0.0, 1.0));
    int bedIdx = strataBedIndexAt(strataColumnCoord(vInstCentre.xyz, uStrataOrient, uSeed));
    if (bedIdx >= 0) {
        albedo = mix(albedo, clamp(uStrataBedsC[bedIdx].rgb, vec3(0.0), vec3(1.0)), clamp(uStrataColumnMeta.w, 0.0, 1.0) * 0.78);
    }
    float snowCoat = smoothstep(0.48, 0.84, N.y) * smoothstep(0.05, 0.45, snowCell.r) * uLayerVis.z;
    albedo = mix(albedo, vec3(0.84, 0.88, 0.94), snowCoat * 0.90);
    float ao = clamp(1.0 - max(0.0, 0.15 - sampleRockSdf3D(uRockArchetype, hitLocal + sdfHit.yzw * 0.15, wearRound).x) * 3.2, 0.35, 1.0);

    vec3 L = normalize(uSunDir);
    float NdotL = max(dot(N, L), 0.0);
    vec3 lit = albedo * (vec3(2.65, 2.38, 1.98) * NdotL + vec3(0.22, 0.27, 0.35) * (0.5 + 0.5 * N.y) * ao);
    vec3 mapped = acesFilmB(lit * uExposure);
    fragColor = vec4(pow(mapped, vec3(1.0 / 2.2)), 1.0);
}`;

const LINE_VS = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aCol;
uniform mat4 uViewProj;
out vec4 vCol;
void main() {
    vCol = aCol;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}`;

const LINE_FS = `#version 300 es
precision highp float;
in vec4 vCol;
out vec4 fragColor;
void main() {
    fragColor = vCol;
}`;

function CreateGlProgram(Gl, VsSrc, FsSrc)
{
    const Compile = (Type, Src) =>
    {
        const S = Gl.createShader(Type);
        Gl.shaderSource(S, Src);
        Gl.compileShader(S);
        if (!Gl.getShaderParameter(S, Gl.COMPILE_STATUS))
        {
            const Info = Gl.getShaderInfoLog(S);
            Gl.deleteShader(S);
            throw new Error(`GLSL Compile Error: ${Info}`);
        }
        return S;
    };
    const Vs = Compile(Gl.VERTEX_SHADER, VsSrc);
    const Fs = Compile(Gl.FRAGMENT_SHADER, FsSrc);
    const Prog = Gl.createProgram();
    Gl.attachShader(Prog, Vs);
    Gl.attachShader(Prog, Fs);
    Gl.linkProgram(Prog);
    Gl.deleteShader(Vs);
    Gl.deleteShader(Fs);
    if (!Gl.getProgramParameter(Prog, Gl.LINK_STATUS))
    {
        throw new Error(`GLSL Link Error: ${Gl.getProgramInfoLog(Prog)}`);
    }
    return Prog;
}

/*==========================================================================================================================================
                                                  TERRAIN OCEAN VIEWPORT CLASS (PURE-SDF)
==========================================================================================================================================*/
export class TerrainOceanViewport
{
    constructor(Canvas, OverlayCanvas, World, Callbacks = {})
    {
        this.canvas = Canvas;
        this.overlayCanvas = OverlayCanvas;
        this.overlayCtx = OverlayCanvas ? OverlayCanvas.getContext('2d') : null;
        this.world = World;
        this.cb = Callbacks;

        const Gl = Canvas.getContext('webgl2', { antialias: true, alpha: false, depth: true, preserveDrawingBuffer: true });
        if (!Gl) throw new Error('WebGL2 is required for the Pure-SDF Terrain + Ocean Viewport.');
        this.gl = Gl;
        this.floatRenderExt = Gl.getExtension('EXT_color_buffer_float');
        const dbgInfo = Gl.getExtension('WEBGL_debug_renderer_info');
        const unmaskedRenderer = dbgInfo ? String(Gl.getParameter(dbgInfo.UNMASKED_RENDERER_WEBGL) || '') : '';
        this._isSoftwareGl = /swiftshader|llvmpipe|software/i.test(unmaskedRenderer + ' ' + String(Gl.getParameter(Gl.RENDERER) || ''));

        // Camera spherical orbit
        this.target = [-120.0, 35.0, -80.0];
        this.yaw = 0.68;
        this.pitch = 0.50;
        this.distance = 2450.0;
        this.fovDeg = 45.0;

        // Calibrated Dark-Studio Lighting & Ocean parameters
        this.sunAzimuthDeg = 134.0;
        this.sunElevationDeg = 34.0;
        this.exposure = 0.94;
        this.atmosphereMode = 0; // 0 = Dark Obsidian Studio, 1 = Coastal Dusk, 2 = Soft Daylight
        this.waveAmplitude = 1.25;
        this.animateWaves = true;

        // Multi-Terrain Visibility Scope: 'all' | 'selected' | 'solo'
        this.viewScope = 'all';
        this.activeRegionId = World.regions[0]?.id || null;
        this.selectedRegionIds = new Set(World.regions[0] ? [World.regions[0].id] : []);

        // Diagnostic & Overlay toggles
        this.lensMode = 0;
        this.showContours = false;
        this.showWireGrid = false;
        this.showBounds3D = true;
        this.showGizmo = true;
        this.showInlandWater = true;
        this.showWindFieldDebug = false;
        this.windDebugParams = null;

        // 3D Interaction mode
        this.tool3D = 'spline';
        this.sculptRadiusM = 110.0;
        this.sculptStrength = 0.62;
        this.hoverHit = null;

        // Active 3D Spline + Landform Gizmo State
        this.activeSplineLayerId = null;
        this.activeLandformLayerId = null;
        this.selectedKnotIndex = 0;
        this.hoverGizmoAxis = null;
        this.hoverLandformHandle = null;
        this.hoverKnotIndex = -1;
        this._lastViewProj = null;

        // Pure-SDF GPU Programs (zero polygon terrain/water/ocean/boulder meshes!)
        this.skyProg = CreateGlProgram(Gl, SKY_VS, SKY_FS);
        this.sdfLandscapeProg = CreateGlProgram(Gl, PURE_SDF_LANDSCAPE_VS, PURE_SDF_LANDSCAPE_FS);
        this.sdfOceanProg = CreateGlProgram(Gl, PURE_SDF_OCEAN_VS, PURE_SDF_OCEAN_FS);
        this.sdfBoulderProg = CreateGlProgram(Gl, PURE_SDF_BOULDER_VS, PURE_SDF_BOULDER_FS);
        this.lineProg = CreateGlProgram(Gl, LINE_VS, LINE_FS);

        this.emptyVao = Gl.createVertexArray();
        this.regionGpu = new Map();
        this.regionSimEngines = new Map();
        this._initBoxProxyVao();
        this._initBoulderBoxProxyVao();
        this._initDynamicLineBuffer();
        this._initDummyTextures();

        // Metrics (0 live triangle meshes — Pure-SDF raymarching!)
        this.totalVisibleTriangles = 0;
        this.totalVisibleVertices = 0;
        this.visibleTerrainCount = 0;
        this.activeSdfVoxelResolution = 0;

        this.dragState = null;
        this.startTime = performance.now();
        this._bindEvents();
    }

    _initDummyTextures()
    {
        const Gl = this.gl;
        this.dummy2DTex = Gl.createTexture();
        Gl.bindTexture(Gl.TEXTURE_2D, this.dummy2DTex);
        Gl.texParameteri(Gl.TEXTURE_2D, Gl.TEXTURE_MIN_FILTER, Gl.NEAREST);
        Gl.texParameteri(Gl.TEXTURE_2D, Gl.TEXTURE_MAG_FILTER, Gl.NEAREST);
        Gl.texParameteri(Gl.TEXTURE_2D, Gl.TEXTURE_WRAP_S, Gl.CLAMP_TO_EDGE);
        Gl.texParameteri(Gl.TEXTURE_2D, Gl.TEXTURE_WRAP_T, Gl.CLAMP_TO_EDGE);
        Gl.texImage2D(Gl.TEXTURE_2D, 0, Gl.RGBA32F, 1, 1, 0, Gl.RGBA, Gl.FLOAT, new Float32Array([0, 0, 0, 0]));

        this.dummy3DTex = Gl.createTexture();
        Gl.bindTexture(Gl.TEXTURE_3D, this.dummy3DTex);
        Gl.texParameteri(Gl.TEXTURE_3D, Gl.TEXTURE_MIN_FILTER, Gl.LINEAR);
        Gl.texParameteri(Gl.TEXTURE_3D, Gl.TEXTURE_MAG_FILTER, Gl.LINEAR);
        Gl.texParameteri(Gl.TEXTURE_3D, Gl.TEXTURE_WRAP_S, Gl.CLAMP_TO_EDGE);
        Gl.texParameteri(Gl.TEXTURE_3D, Gl.TEXTURE_WRAP_T, Gl.CLAMP_TO_EDGE);
        Gl.texParameteri(Gl.TEXTURE_3D, Gl.TEXTURE_WRAP_R, Gl.CLAMP_TO_EDGE);
        Gl.texImage3D(Gl.TEXTURE_3D, 0, Gl.R16F, 1, 1, 1, 0, Gl.RED, Gl.FLOAT, new Float32Array([100.0]));
    }

    _initBoxProxyVao()
    {
        const Gl = this.gl;
        const Corners = new Float32Array([
            0, 0, 0,  1, 0, 0,  1, 1, 0,  0, 1, 0,
            0, 0, 1,  1, 0, 1,  1, 1, 1,  0, 1, 1
        ]);
        const Indices = new Uint16Array([
            0, 2, 1,  0, 3, 2, // -Z
            4, 5, 6,  4, 6, 7, // +Z
            0, 4, 7,  0, 7, 3, // -X
            1, 2, 6,  1, 6, 5, // +X
            3, 7, 6,  3, 6, 2, // +Y
            0, 1, 5,  0, 5, 4  // -Y
        ]);
        this.boxVao = Gl.createVertexArray();
        Gl.bindVertexArray(this.boxVao);
        const Vbo = Gl.createBuffer();
        Gl.bindBuffer(Gl.ARRAY_BUFFER, Vbo);
        Gl.bufferData(Gl.ARRAY_BUFFER, Corners, Gl.STATIC_DRAW);
        Gl.enableVertexAttribArray(0);
        Gl.vertexAttribPointer(0, 3, Gl.FLOAT, false, 0, 0);
        const Ibo = Gl.createBuffer();
        Gl.bindBuffer(Gl.ELEMENT_ARRAY_BUFFER, Ibo);
        Gl.bufferData(Gl.ELEMENT_ARRAY_BUFFER, Indices, Gl.STATIC_DRAW);
        Gl.bindVertexArray(null);
    }

    _initBoulderBoxProxyVao()
    {
        const Gl = this.gl;
        const B = ROCK_SDF_BOUND;
        const Corners = new Float32Array([
            -B, -B, -B,   B, -B, -B,   B,  B, -B,  -B,  B, -B,
            -B, -B,  B,   B, -B,  B,   B,  B,  B,  -B,  B,  B
        ]);
        const Indices = new Uint16Array([
            0, 2, 1,  0, 3, 2,
            4, 5, 6,  4, 6, 7,
            0, 4, 7,  0, 7, 3,
            1, 2, 6,  1, 6, 5,
            3, 7, 6,  3, 6, 2,
            0, 1, 5,  0, 5, 4
        ]);
        this.boulderBoxVao = Gl.createVertexArray();
        this.boulderInstVbo = Gl.createBuffer();
        Gl.bindVertexArray(this.boulderBoxVao);
        const Vbo = Gl.createBuffer();
        Gl.bindBuffer(Gl.ARRAY_BUFFER, Vbo);
        Gl.bufferData(Gl.ARRAY_BUFFER, Corners, Gl.STATIC_DRAW);
        Gl.enableVertexAttribArray(0);
        Gl.vertexAttribPointer(0, 3, Gl.FLOAT, false, 0, 0);

        Gl.bindBuffer(Gl.ARRAY_BUFFER, this.boulderInstVbo);
        const Stride = 64;
        for (let A = 0; A < 4; ++A)
        {
            Gl.enableVertexAttribArray(1 + A);
            Gl.vertexAttribPointer(1 + A, 4, Gl.FLOAT, false, Stride, A * 16);
            Gl.vertexAttribDivisor(1 + A, 1);
        }

        const Ibo = Gl.createBuffer();
        Gl.bindBuffer(Gl.ELEMENT_ARRAY_BUFFER, Ibo);
        Gl.bufferData(Gl.ELEMENT_ARRAY_BUFFER, Indices, Gl.STATIC_DRAW);
        Gl.bindVertexArray(null);
    }

    _initDynamicLineBuffer()
    {
        const Gl = this.gl;
        this.lineVao = Gl.createVertexArray();
        this.lineVbo = Gl.createBuffer();
        Gl.bindVertexArray(this.lineVao);
        Gl.bindBuffer(Gl.ARRAY_BUFFER, this.lineVbo);
        Gl.enableVertexAttribArray(0);
        Gl.vertexAttribPointer(0, 3, Gl.FLOAT, false, 28, 0);
        Gl.enableVertexAttribArray(1);
        Gl.vertexAttribPointer(1, 4, Gl.FLOAT, false, 28, 12);
        Gl.bindVertexArray(null);
    }

    setRegionSimEngine(RegionId, Engine)
    {
        if (!RegionId) return;
        if (Engine) this.regionSimEngines.set(RegionId, Engine);
        else this.regionSimEngines.delete(RegionId);
    }

    getRegionSimEngine(RegionId)
    {
        return this.regionSimEngines.get(RegionId) || null;
    }

    /*======================================================================================================================================
                                            CAMERA, SPLINE HELPERS & RAYCASTING
    ======================================================================================================================================*/
    getCameraBasis()
    {
        const CosP = Math.cos(this.pitch), SinP = Math.sin(this.pitch);
        const CosY = Math.cos(this.yaw), SinY = Math.sin(this.yaw);
        const Eye = [
            this.target[0] + this.distance * CosP * SinY,
            this.target[1] + this.distance * SinP,
            this.target[2] + this.distance * CosP * CosY
        ];
        let Fx = this.target[0] - Eye[0], Fy = this.target[1] - Eye[1], Fz = this.target[2] - Eye[2];
        const Fl = Math.hypot(Fx, Fy, Fz) || 1.0;
        Fx /= Fl; Fy /= Fl; Fz /= Fl;

        let Rx = -Fz, Ry = 0.0, Rz = Fx;
        const Rl = Math.hypot(Rx, Ry, Rz) || 1.0;
        Rx /= Rl; Rz /= Rl;

        const Ux = Ry * Fz - Rz * Fy;
        const Uy = Rz * Fx - Rx * Fz;
        const Uz = Rx * Fy - Ry * Fx;

        return { eye: Eye, fwd: [Fx, Fy, Fz], right: [Rx, Ry, Rz], up: [Ux, Uy, Uz] };
    }

    getSunDirection()
    {
        const Az = (this.sunAzimuthDeg * Math.PI) / 180.0;
        const El = (this.sunElevationDeg * Math.PI) / 180.0;
        return [Math.cos(El) * Math.cos(Az), Math.sin(El), Math.cos(El) * Math.sin(Az)];
    }

    getVisibleRegions()
    {
        return this.world.regions.filter(R =>
        {
            if (!R.enabled) return false;
            if (this.viewScope === 'solo') return R.id === this.activeRegionId;
            if (this.viewScope === 'selected') return this.selectedRegionIds.has(R.id);
            return true;
        });
    }

    getActiveSplineContext()
    {
        const Reg = this.world.getRegion(this.activeRegionId);
        if (!Reg || !Reg.enabled) return null;
        let Lyr = Reg.stack.find(L => L.id === this.activeSplineLayerId && L.type === 'spline');
        if (!Lyr) Lyr = Reg.stack.find(L => L.type === 'spline' && L.enabled !== false);
        if (!Lyr || !Lyr.points || Lyr.points.length === 0) return null;
        this.selectedKnotIndex = Clamp(this.selectedKnotIndex | 0, 0, Lyr.points.length - 1);
        return { region: Reg, layer: Lyr };
    }

    getActiveLandformContext()
    {
        const Reg = this.world.getRegion(this.activeRegionId);
        if (!Reg || !Reg.enabled) return null;
        let Lyr = Reg.stack.find(L => L.id === this.activeLandformLayerId && L.type === 'landform_primitive' && L.enabled !== false);
        if (!Lyr && !this.activeSplineLayerId)
        {
            Lyr = Reg.stack.find(L => L.type === 'landform_primitive' && L.enabled !== false);
        }
        if (!Lyr) return null;
        return { region: Reg, layer: Lyr };
    }

    sampleTerrainSurfaceY(Region, Wx, Wz)
    {
        const Sim = Region ? this.getRegionSimEngine(Region.id) : null;
        if (Sim && Sim.stepCount > 0 && Sim.rockCalving && Sim.rockCalving.hasHeightSnapshot)
        {
            const B = Region.bounds;
            const BaseY = Sim.hasGpuSourceFromRegion ? Sim.sourceBaseFloorY : (Region.runtime?.slabBottom ?? 0.0);
            return BaseY + Sim.rockCalving.sampleTerrain(Wx - (B.x + B.width * 0.5), Wz - (B.z + B.depth * 0.5)).totalH;
        }
        const Rt = Region?.runtime;
        if (!Rt || !Rt.hasLand) return (this.world.seaLevel ?? 0) + 12.0;
        const Ix = Clamp(Math.round((Wx - Region.bounds.x) / Rt.stepX), 0, Rt.nx - 1);
        const Iz = Clamp(Math.round((Wz - Region.bounds.z) / Rt.stepZ), 0, Rt.nz - 1);
        return Rt.heights[Iz * Rt.nx + Ix];
    }

    getKnotWorldPos(Region, Knot)
    {
        const Y = Number.isFinite(Knot[2]) ? Knot[2] : this.sampleTerrainSurfaceY(Region, Knot[0], Knot[1]);
        return [Knot[0], Y, Knot[1]];
    }

    frameRegion(Region)
    {
        if (!Region) return;
        const B = Region.bounds;
        this.target[0] = B.x + B.width * 0.5;
        this.target[1] = Math.max(15.0, (Region.runtime?.maxHeight || 120.0) * 0.25);
        this.target[2] = B.z + B.depth * 0.5;
        this.distance = Math.max(340.0, Math.hypot(B.width, B.depth) * 0.96);
    }

    frameVisibleWorld()
    {
        const List = this.getVisibleRegions();
        const TargetList = List.length ? List : this.world.regions;
        if (!TargetList.length) return;
        let MinX = Infinity, MinZ = Infinity, MaxX = -Infinity, MaxZ = -Infinity, MaxH = 60.0;
        for (const R of TargetList)
        {
            MinX = Math.min(MinX, R.bounds.x);
            MinZ = Math.min(MinZ, R.bounds.z);
            MaxX = Math.max(MaxX, R.bounds.x + R.bounds.width);
            MaxZ = Math.max(MaxZ, R.bounds.z + R.bounds.depth);
            if (R.runtime?.maxHeight > MaxH) MaxH = R.runtime.maxHeight;
        }
        this.target[0] = 0.5 * (MinX + MaxX);
        this.target[1] = MaxH * 0.18;
        this.target[2] = 0.5 * (MinZ + MaxZ);
        this.distance = Math.max(520.0, Math.hypot(MaxX - MinX, MaxZ - MinZ) * 0.85);
    }

    screenRay(ClientX, ClientY)
    {
        const Rect = this.canvas.getBoundingClientRect();
        const NdcX = ((ClientX - Rect.left) / Math.max(1, Rect.width)) * 2.0 - 1.0;
        const NdcY = 1.0 - ((ClientY - Rect.top) / Math.max(1, Rect.height)) * 2.0;
        const Aspect = Math.max(1, Rect.width) / Math.max(1, Rect.height);
        const TanHalf = Math.tan((this.fovDeg * Math.PI) / 360.0);
        const { eye: Eye, fwd: Fwd, right: Right, up: Up } = this.getCameraBasis();

        let Dx = Fwd[0] + NdcX * Aspect * TanHalf * Right[0] + NdcY * TanHalf * Up[0];
        let Dy = Fwd[1] + NdcX * Aspect * TanHalf * Right[1] + NdcY * TanHalf * Up[1];
        let Dz = Fwd[2] + NdcX * Aspect * TanHalf * Right[2] + NdcY * TanHalf * Up[2];
        const L = Math.hypot(Dx, Dy, Dz) || 1.0;
        return { origin: Eye, dir: [Dx / L, Dy / L, Dz / L] };
    }

    raycastVisibleTerrains(ClientX, ClientY)
    {
        const { origin: Ro, dir: Rd } = this.screenRay(ClientX, ClientY);
        const Regions = this.getVisibleRegions();
        let BestHit = null;
        let BestT = 1e18;

        for (const R of Regions)
        {
            const Rt = R.runtime;
            if (!Rt || !Rt.hasLand) continue;

            const B = R.bounds;
            const MinY = Rt.slabBottom - 5.0;
            const MaxY = Math.max(Rt.maxHeight + 80.0, 100.0);

            const InvX = 1.0 / (Math.abs(Rd[0]) < 1e-7 ? 1e-7 : Rd[0]);
            const InvY = 1.0 / (Math.abs(Rd[1]) < 1e-7 ? 1e-7 : Rd[1]);
            const InvZ = 1.0 / (Math.abs(Rd[2]) < 1e-7 ? 1e-7 : Rd[2]);

            const Tx1 = (B.x - Ro[0]) * InvX, Tx2 = (B.x + B.width - Ro[0]) * InvX;
            const Ty1 = (MinY - Ro[1]) * InvY, Ty2 = (MaxY - Ro[1]) * InvY;
            const Tz1 = (B.z - Ro[2]) * InvZ, Tz2 = (B.z + B.depth - Ro[2]) * InvZ;

            const TEnter = Math.max(0.0, Math.min(Tx1, Tx2), Math.min(Ty1, Ty2), Math.min(Tz1, Tz2));
            const TExit = Math.min(BestT, Math.max(Tx1, Tx2), Math.max(Ty1, Ty2), Math.max(Tz1, Tz2));
            if (TExit < TEnter) continue;

            const Step = Math.max(3.5, Math.min(Rt.stepX, Rt.stepZ) * 0.65);
            let PrevT = TEnter;
            for (let T = TEnter; T <= TExit; T += Step)
            {
                const Px = Ro[0] + Rd[0] * T;
                const Py = Ro[1] + Rd[1] * T;
                const Pz = Ro[2] + Rd[2] * T;

                const Gx = (Px - B.x) / Rt.stepX;
                const Gz = (Pz - B.z) / Rt.stepZ;
                if (Gx < 0 || Gx >= Rt.nx - 1 || Gz < 0 || Gz >= Rt.nz - 1) { PrevT = T; continue; }

                const Ix = Math.floor(Gx), Iz = Math.floor(Gz);
                const D2 = Rt.sdf2D[Iz * Rt.nx + Ix];
                if (D2 > Rt.stepX) { PrevT = T; continue; }

                const Fx = Gx - Ix, Fz = Gz - Iz;
                const H00 = Rt.heights[Iz * Rt.nx + Ix], H10 = Rt.heights[Iz * Rt.nx + Ix + 1];
                const H01 = Rt.heights[(Iz + 1) * Rt.nx + Ix], H11 = Rt.heights[(Iz + 1) * Rt.nx + Ix + 1];
                const SurfH = (H00 * (1 - Fx) + H10 * Fx) * (1 - Fz) + (H01 * (1 - Fx) + H11 * Fx) * Fz;

                if (Py <= SurfH && Py >= Rt.slabBottom - 10.0)
                {
                    let Lo = PrevT, Hi = T;
                    for (let BStep = 0; BStep < 4; ++BStep)
                    {
                        const Mid = 0.5 * (Lo + Hi);
                        const Mx = Ro[0] + Rd[0] * Mid, My = Ro[1] + Rd[1] * Mid, Mz = Ro[2] + Rd[2] * Mid;
                        const Ux = Clamp((Mx - B.x) / Rt.stepX, 0, Rt.nx - 1.001);
                        const Uz = Clamp((Mz - B.z) / Rt.stepZ, 0, Rt.nz - 1.001);
                        const Jx = Math.floor(Ux), Jz = Math.floor(Uz);
                        const Mh = Rt.heights[Jz * Rt.nx + Jx];
                        if (My <= Mh) Hi = Mid; else Lo = Mid;
                    }
                    BestT = Hi;
                    BestHit = {
                        region: R,
                        point: [Ro[0] + Rd[0] * Hi, Ro[1] + Rd[1] * Hi, Ro[2] + Rd[2] * Hi]
                    };
                    break;
                }
                PrevT = T;
            }
        }
        return BestHit;
    }

    /*======================================================================================================================================
                                      3D SPLINE KNOT & XYZ (UP/DOWN) GIZMO HIT-TESTING
    ======================================================================================================================================*/
    _computeGizmoGeometry(Ctx3D, Width, Height)
    {
        if (!this.showGizmo || !this._lastViewProj || !Ctx3D) return null;
        const { region: Reg, layer: Lyr } = Ctx3D;
        const Knot = Lyr.points[this.selectedKnotIndex];
        if (!Knot) return null;

        const Origin = this.getKnotWorldPos(Reg, Knot);
        const { eye: Eye } = this.getCameraBasis();
        const CamDist = Math.hypot(Eye[0] - Origin[0], Eye[1] - Origin[1], Eye[2] - Origin[2]);
        const ScaleM = Clamp(CamDist * 0.115, 18.0, 520.0);

        const P0 = ProjectWorldToScreen(this._lastViewProj, Origin, Width, Height);
        if (!P0) return null;

        const Px = ProjectWorldToScreen(this._lastViewProj, [Origin[0] + ScaleM, Origin[1], Origin[2]], Width, Height);
        const PyUp = ProjectWorldToScreen(this._lastViewProj, [Origin[0], Origin[1] + ScaleM * 1.15, Origin[2]], Width, Height);
        const PyDn = ProjectWorldToScreen(this._lastViewProj, [Origin[0], Origin[1] - ScaleM * 0.52, Origin[2]], Width, Height);
        const Pz = ProjectWorldToScreen(this._lastViewProj, [Origin[0], Origin[1], Origin[2] + ScaleM], Width, Height);
        const Pxz = ProjectWorldToScreen(this._lastViewProj, [Origin[0] + ScaleM * 0.30, Origin[1], Origin[2] + ScaleM * 0.30], Width, Height);

        return { origin: Origin, scaleM: ScaleM, p0: P0, px: Px, pyUp: PyUp, pyDn: PyDn, pz: Pz, pxz: Pxz };
    }

    _computeLandformGizmoGeometry(LfCtx, Width, Height)
    {
        if (!this.showGizmo || !this._lastViewProj || !LfCtx) return null;
        const { region: Reg, layer: Lyr } = LfCtx;
        const Spec = GetLandformArchetype(Lyr.archetype);
        const Cx = Number(Lyr.centerX) || 0.0;
        const Cz = Number(Lyr.centerZ) || 0.0;
        const GroundY = this.sampleTerrainSurfaceY(Reg, Cx, Cz);
        const BaseY = GroundY + 5.0;
        const RadM = Math.max(20.0, Number(Lyr.radiusM) || 240.0);
        const LenM = Spec.elongated ? Math.max(RadM * 0.65, Number(Lyr.lengthM) || RadM * 1.45) : RadM;
        const HtM = Math.max(10.0, Number(Lyr.heightM) || 140.0);
        const AzRad = ((Number(Lyr.azimuthDeg) || 0.0) * Math.PI) / 180.0;
        const CosA = Math.cos(AzRad), SinA = Math.sin(AzRad);

        const Origin = [Cx, BaseY, Cz];
        const PeakWorld = [Cx, BaseY + Clamp(HtM * 0.55, 36.0, 260.0), Cz];
        const RadWorld = [Cx - SinA * RadM, this.sampleTerrainSurfaceY(Reg, Cx - SinA * RadM, Cz + CosA * RadM) + 6.0, Cz + CosA * RadM];
        const AzWorld = [Cx + CosA * LenM, this.sampleTerrainSurfaceY(Reg, Cx + CosA * LenM, Cz + SinA * LenM) + 6.0, Cz + SinA * LenM];

        const P0 = ProjectWorldToScreen(this._lastViewProj, Origin, Width, Height);
        if (!P0) return null;
        const PHeight = ProjectWorldToScreen(this._lastViewProj, PeakWorld, Width, Height);
        const PRadius = ProjectWorldToScreen(this._lastViewProj, RadWorld, Width, Height);
        const PAz = ProjectWorldToScreen(this._lastViewProj, AzWorld, Width, Height);

        return {
            origin: Origin,
            spec: Spec,
            radM: RadM,
            lenM: LenM,
            htM: HtM,
            azRad: AzRad,
            p0: P0,
            pHeight: PHeight,
            pRadius: PRadius,
            pAz: PAz
        };
    }

    _hitTestLandformGizmo(Sx, Sy, Width, Height)
    {
        if (!this._lastViewProj) return null;
        const LfCtx = this.getActiveLandformContext();
        if (LfCtx)
        {
            const Giz = this._computeLandformGizmoGeometry(LfCtx, Width, Height);
            if (Giz)
            {
                if (Giz.pHeight && (Math.hypot(Sx - Giz.pHeight[0], Sy - Giz.pHeight[1]) <= 13.5 || DistPointToSegment2D(Sx, Sy, Giz.p0[0], Giz.p0[1], Giz.pHeight[0], Giz.pHeight[1]) <= 10.5))
                {
                    return { kind: 'landform-handle', handle: 'height', ...LfCtx, giz: Giz };
                }
                if (Giz.pRadius && Math.hypot(Sx - Giz.pRadius[0], Sy - Giz.pRadius[1]) <= 13.5)
                {
                    return { kind: 'landform-handle', handle: 'radius', ...LfCtx, giz: Giz };
                }
                if (Giz.pAz && Math.hypot(Sx - Giz.pAz[0], Sy - Giz.pAz[1]) <= 13.5)
                {
                    return { kind: 'landform-handle', handle: 'azimuth', ...LfCtx, giz: Giz };
                }
                if (Math.hypot(Sx - Giz.p0[0], Sy - Giz.p0[1]) <= 14.0)
                {
                    return { kind: 'landform-handle', handle: 'center', ...LfCtx, giz: Giz };
                }
            }
        }

        const Reg = this.world.getRegion(this.activeRegionId);
        if (!Reg || !Reg.enabled) return null;
        for (let I = Reg.stack.length - 1; I >= 0; --I)
        {
            const Lyr = Reg.stack[I];
            if (!Lyr || Lyr.type !== 'landform_primitive' || Lyr.enabled === false) continue;
            const Cx = Number(Lyr.centerX) || 0.0, Cz = Number(Lyr.centerZ) || 0.0;
            const Gy = this.sampleTerrainSurfaceY(Reg, Cx, Cz) + 5.0;
            const Scr = ProjectWorldToScreen(this._lastViewProj, [Cx, Gy, Cz], Width, Height);
            if (Scr && Math.hypot(Sx - Scr[0], Sy - Scr[1]) <= 13.0)
            {
                return { kind: 'landform-pick', region: Reg, layer: Lyr };
            }
        }
        return null;
    }

    _hitTestSplineGizmoAndKnots(Sx, Sy, Width, Height)
    {
        const Ctx = this.getActiveSplineContext();
        if (!Ctx || !this._lastViewProj) return null;

        const Giz = this._computeGizmoGeometry(Ctx, Width, Height);
        if (Giz)
        {
            if (Giz.pxz && Math.hypot(Sx - Giz.pxz[0], Sy - Giz.pxz[1]) <= 12.0)
            {
                return { kind: 'gizmo', axis: 'xz', ...Ctx, origin: Giz.origin };
            }
            if (Giz.pyUp)
            {
                const EndDn = Giz.pyDn || Giz.p0;
                const Dy = DistPointToSegment2D(Sx, Sy, EndDn[0], EndDn[1], Giz.pyUp[0], Giz.pyUp[1]);
                if (Dy <= 12.0) return { kind: 'gizmo', axis: 'y', ...Ctx, origin: Giz.origin };
            }
            if (Giz.px && DistPointToSegment2D(Sx, Sy, Giz.p0[0], Giz.p0[1], Giz.px[0], Giz.px[1]) <= 11.0)
            {
                return { kind: 'gizmo', axis: 'x', ...Ctx, origin: Giz.origin };
            }
            if (Giz.pz && DistPointToSegment2D(Sx, Sy, Giz.p0[0], Giz.p0[1], Giz.pz[0], Giz.pz[1]) <= 11.0)
            {
                return { kind: 'gizmo', axis: 'z', ...Ctx, origin: Giz.origin };
            }
        }

        const Reg = Ctx.region;
        for (const Layer of Reg.stack)
        {
            if (Layer.type !== 'spline' || !Layer.enabled || !Layer.points) continue;
            for (let I = 0; I < Layer.points.length; ++I)
            {
                const WPos = this.getKnotWorldPos(Reg, Layer.points[I]);
                const Scr = ProjectWorldToScreen(this._lastViewProj, WPos, Width, Height);
                if (Scr && Math.hypot(Sx - Scr[0], Sy - Scr[1]) <= 13.5)
                {
                    return { kind: 'knot', region: Reg, layer: Layer, knotIndex: I, origin: WPos };
                }
            }
        }
        return null;
    }

    /*======================================================================================================================================
                                                3D VIEWPORT POINTER INTERACTION
    ======================================================================================================================================*/
    _bindEvents()
    {
        const El = this.canvas;
        El.addEventListener('contextmenu', E => E.preventDefault());

        El.addEventListener('pointerdown', E =>
        {
            const Rect = El.getBoundingClientRect();
            const Sx = E.clientX - Rect.left, Sy = E.clientY - Rect.top;

            if (E.button === 1 || (E.button === 2 && E.shiftKey))
            {
                El.setPointerCapture(E.pointerId);
                this.dragState = { kind: 'pan', pointerId: E.pointerId, lastX: E.clientX, lastY: E.clientY };
                return;
            }

            if (E.button === 0 && !E.altKey && this.showGizmo)
            {
                const LfHit = this._hitTestLandformGizmo(Sx, Sy, Rect.width, Rect.height);
                if (LfHit)
                {
                    if (LfHit.kind === 'landform-pick')
                    {
                        this.activeLandformLayerId = LfHit.layer.id;
                        this.activeSplineLayerId = null;
                        this.cb.onLandformSelected?.(LfHit.region, LfHit.layer);
                        return;
                    }
                    El.setPointerCapture(E.pointerId);
                    this.activeLandformLayerId = LfHit.layer.id;
                    this.cb.onBeforeLandformGizmoEdit?.(LfHit.region, LfHit.layer);
                    const Ray = this.screenRay(E.clientX, E.clientY);
                    const Origin = LfHit.giz.origin;
                    const StartYParam = ClosestAxisParamToRay(Origin, [0, 1, 0], Ray.origin, Ray.dir);
                    let StartPlaneXZ = [LfHit.layer.centerX || 0, LfHit.layer.centerZ || 0];
                    if (Math.abs(Ray.dir[1]) > 1e-4)
                    {
                        const TPlane = (Origin[1] - Ray.origin[1]) / Ray.dir[1];
                        if (TPlane > 0 && TPlane < 40000)
                        {
                            StartPlaneXZ = [Ray.origin[0] + Ray.dir[0] * TPlane, Ray.origin[2] + Ray.dir[2] * TPlane];
                        }
                    }
                    this.dragState = {
                        kind: 'landform-drag',
                        pointerId: E.pointerId,
                        handle: LfHit.handle,
                        region: LfHit.region,
                        layer: LfHit.layer,
                        spec: LfHit.giz.spec,
                        gizmoOrigin: Origin,
                        origCx: Number(LfHit.layer.centerX) || 0,
                        origCz: Number(LfHit.layer.centerZ) || 0,
                        origHeight: Number(LfHit.layer.heightM) || 140,
                        origRadius: Number(LfHit.layer.radiusM) || 240,
                        origLength: Number(LfHit.layer.lengthM) || 340,
                        startYParam: StartYParam,
                        startPlaneXZ: StartPlaneXZ
                    };
                    return;
                }
            }

            if (E.button === 0 && !E.altKey && this.showGizmo)
            {
                const GizHit = this._hitTestSplineGizmoAndKnots(Sx, Sy, Rect.width, Rect.height);
                if (GizHit)
                {
                    El.setPointerCapture(E.pointerId);
                    this.activeSplineLayerId = GizHit.layer.id;
                    if (GizHit.kind === 'knot')
                    {
                        this.selectedKnotIndex = GizHit.knotIndex;
                        this.cb.onSplineKnotSelected?.(GizHit.region, GizHit.layer, GizHit.knotIndex);
                        return;
                    }

                    this.cb.onBeforeSplineGizmoEdit?.(GizHit.region, GizHit.layer);
                    const Knot = GizHit.layer.points[this.selectedKnotIndex];
                    const OrigKnot = [Knot[0], Knot[1], GizHit.origin[1]];
                    const Ray = this.screenRay(E.clientX, E.clientY);

                    let AxisVec = [0, 1, 0];
                    if (GizHit.axis === 'x') AxisVec = [1, 0, 0];
                    else if (GizHit.axis === 'z') AxisVec = [0, 0, 1];

                    const StartParam = GizHit.axis === 'xz'
                        ? 0
                        : ClosestAxisParamToRay(GizHit.origin, AxisVec, Ray.origin, Ray.dir);

                    let StartPlaneXZ = [OrigKnot[0], OrigKnot[1]];
                    if (GizHit.axis === 'xz' && Math.abs(Ray.dir[1]) > 1e-4)
                    {
                        const TPlane = (GizHit.origin[1] - Ray.origin[1]) / Ray.dir[1];
                        if (TPlane > 0)
                        {
                            StartPlaneXZ = [Ray.origin[0] + Ray.dir[0] * TPlane, Ray.origin[2] + Ray.dir[2] * TPlane];
                        }
                    }

                    this.dragState = {
                        kind: 'gizmo-drag',
                        pointerId: E.pointerId,
                        axis: GizHit.axis,
                        axisVec: AxisVec,
                        region: GizHit.region,
                        layer: GizHit.layer,
                        knotIndex: this.selectedKnotIndex,
                        gizmoOrigin: GizHit.origin,
                        origKnot: OrigKnot,
                        startParam: StartParam,
                        startPlaneXZ: StartPlaneXZ
                    };
                    return;
                }
            }

            if (E.button === 0 && !E.altKey && (this.tool3D === 'spline-add' || (this.tool3D === 'spline' && E.shiftKey)))
            {
                const Hit = this.raycastVisibleTerrains(E.clientX, E.clientY);
                if (Hit)
                {
                    this._append3DSplineKnotAtHit(Hit);
                    return;
                }
            }

            const IsSculptBrush = ['raise', 'lower', 'smooth', 'flatten', 'pinch', 'overhang', 'cave', 'restore'].includes(this.tool3D);

            if (E.altKey || E.button === 2 || (!IsSculptBrush && E.button === 0))
            {
                El.setPointerCapture(E.pointerId);
                this.dragState = {
                    kind: 'orbit',
                    pointerId: E.pointerId,
                    startX: E.clientX, startY: E.clientY,
                    lastX: E.clientX, lastY: E.clientY,
                    moved: false,
                    shiftSelect: E.shiftKey || E.ctrlKey || E.metaKey
                };
                return;
            }

            if (IsSculptBrush && E.button === 0)
            {
                const Hit = this.raycastVisibleTerrains(E.clientX, E.clientY);
                if (!Hit)
                {
                    El.setPointerCapture(E.pointerId);
                    this.dragState = { kind: 'orbit', pointerId: E.pointerId, startX: E.clientX, startY: E.clientY, lastX: E.clientX, lastY: E.clientY, moved: true };
                    return;
                }

                El.setPointerCapture(E.pointerId);
                this.cb.onBeforeSculpt3D?.(Hit.region);
                ApplyTerrainSculptDab(this.world, Hit.region, Hit.point, this.tool3D, {
                    radius: this.sculptRadiusM,
                    strength: this.sculptStrength,
                    invert: E.ctrlKey,
                    flattenHeight: Hit.point[1]
                });
                Hit.region.meshDirty = true;
                this.cb.onSculptLive3D?.(Hit.region);

                this.dragState = {
                    kind: 'sculpt',
                    pointerId: E.pointerId,
                    region: Hit.region,
                    lastHitPos: Hit.point,
                    flattenHeight: Hit.point[1]
                };
            }
        });

        El.addEventListener('pointermove', E =>
        {
            const Rect = El.getBoundingClientRect();
            const Sx = E.clientX - Rect.left, Sy = E.clientY - Rect.top;
            const IsSculptBrush = ['raise', 'lower', 'smooth', 'flatten', 'pinch', 'overhang', 'cave', 'restore'].includes(this.tool3D);

            if (!this.dragState)
            {
                const LfHit = this.showGizmo ? this._hitTestLandformGizmo(Sx, Sy, Rect.width, Rect.height) : null;
                this.hoverLandformHandle = LfHit?.kind === 'landform-handle' ? LfHit.handle : null;
                const GizHit = (!LfHit && this.showGizmo) ? this._hitTestSplineGizmoAndKnots(Sx, Sy, Rect.width, Rect.height) : null;
                this.hoverGizmoAxis = GizHit?.kind === 'gizmo' ? GizHit.axis : null;
                this.hoverKnotIndex = GizHit?.kind === 'knot' ? GizHit.knotIndex : -1;
                El.style.cursor = (LfHit || GizHit) ? 'grab' : (this.tool3D === 'spline-add' ? 'crosshair' : 'default');

                if (IsSculptBrush || this.tool3D === 'spline-add')
                {
                    this.hoverHit = this.raycastVisibleTerrains(E.clientX, E.clientY);
                }
                else
                {
                    this.hoverHit = null;
                }
                return;
            }

            const D = this.dragState;
            if (D.kind === 'landform-drag')
            {
                El.style.cursor = 'grabbing';
                const Ray = this.screenRay(E.clientX, E.clientY);
                const Lyr = D.layer;
                if (D.handle === 'height')
                {
                    const CurY = ClosestAxisParamToRay(D.gizmoOrigin, [0, 1, 0], Ray.origin, Ray.dir);
                    const DeltaY = CurY - D.startYParam;
                    Lyr.heightM = Math.round(Clamp(D.origHeight + DeltaY * 1.45, 8.0, 520.0));
                }
                else if (Math.abs(Ray.dir[1]) > 1e-4)
                {
                    const TPlane = (D.gizmoOrigin[1] - Ray.origin[1]) / Ray.dir[1];
                    if (TPlane > 0 && TPlane < 40000)
                    {
                        const CurX = Ray.origin[0] + Ray.dir[0] * TPlane;
                        const CurZ = Ray.origin[2] + Ray.dir[2] * TPlane;
                        if (D.handle === 'center')
                        {
                            Lyr.centerX = Math.round(D.origCx + (CurX - D.startPlaneXZ[0]));
                            Lyr.centerZ = Math.round(D.origCz + (CurZ - D.startPlaneXZ[1]));
                        }
                        else if (D.handle === 'radius')
                        {
                            const NewR = Math.hypot(CurX - D.origCx, CurZ - D.origCz);
                            Lyr.radiusM = Math.round(Clamp(NewR, 24.0, 1400.0));
                        }
                        else if (D.handle === 'azimuth')
                        {
                            const Dx = CurX - D.origCx, Dz = CurZ - D.origCz;
                            let Deg = Math.round((Math.atan2(Dz, Dx) * 180.0) / Math.PI);
                            if (Deg < 0) Deg += 360;
                            Lyr.azimuthDeg = Deg;
                            if (D.spec.elongated)
                            {
                                Lyr.lengthM = Math.round(Clamp(Math.hypot(Dx, Dz), 40.0, 1800.0));
                            }
                        }
                    }
                }
                D.region.dirty = true;
                D.region.meshDirty = true;
                this.cb.onLandformGizmoLive?.(D.region, Lyr);
                return;
            }
            if (D.kind === 'gizmo-drag')
            {
                El.style.cursor = 'grabbing';
                const Ray = this.screenRay(E.clientX, E.clientY);
                const Knot = D.layer.points[D.knotIndex];
                if (!Knot) return;

                if (D.axis === 'xz')
                {
                    if (Math.abs(Ray.dir[1]) > 1e-4)
                    {
                        const TPlane = (D.gizmoOrigin[1] - Ray.origin[1]) / Ray.dir[1];
                        if (TPlane > 0 && TPlane < 40000)
                        {
                            const CurX = Ray.origin[0] + Ray.dir[0] * TPlane;
                            const CurZ = Ray.origin[2] + Ray.dir[2] * TPlane;
                            Knot[0] = Math.round(D.origKnot[0] + (CurX - D.startPlaneXZ[0]));
                            Knot[1] = Math.round(D.origKnot[1] + (CurZ - D.startPlaneXZ[1]));
                        }
                    }
                }
                else
                {
                    const CurParam = ClosestAxisParamToRay(D.gizmoOrigin, D.axisVec, Ray.origin, Ray.dir);
                    const Delta = CurParam - D.startParam;
                    if (D.axis === 'y')
                    {
                        Knot[2] = Math.round(Clamp(D.origKnot[2] + Delta, -65.0, 950.0) * 10.0) / 10.0;
                    }
                    else if (D.axis === 'x')
                    {
                        Knot[0] = Math.round(D.origKnot[0] + Delta);
                    }
                    else if (D.axis === 'z')
                    {
                        Knot[1] = Math.round(D.origKnot[1] + Delta);
                    }
                }

                D.region.dirty = true;
                D.region.meshDirty = true;
                this.cb.onSplineGizmoLive?.(D.region, D.layer, D.knotIndex);
                return;
            }

            if (D.kind === 'orbit')
            {
                const Dx = E.clientX - D.lastX, Dy = E.clientY - D.lastY;
                if (Math.hypot(E.clientX - D.startX, E.clientY - D.startY) > 5) D.moved = true;
                this.yaw -= Dx * 0.0055;
                this.pitch = Clamp(this.pitch + Dy * 0.0052, 0.05, 1.48);
                D.lastX = E.clientX;
                D.lastY = E.clientY;
            }
            else if (D.kind === 'pan')
            {
                const Dx = E.clientX - D.lastX, Dy = E.clientY - D.lastY;
                const { right: Right, fwd: Fwd } = this.getCameraBasis();
                const HLen = Math.hypot(Fwd[0], Fwd[2]) || 1.0;
                const Hx = Fwd[0] / HLen, Hz = Fwd[2] / HLen;
                const PanScale = this.distance * 0.0012;
                this.target[0] += (-Dx * Right[0] + Dy * Hx) * PanScale;
                this.target[2] += (-Dx * Right[2] + Dy * Hz) * PanScale;
                D.lastX = E.clientX;
                D.lastY = E.clientY;
            }
            else if (D.kind === 'sculpt')
            {
                this.hoverHit = this.raycastVisibleTerrains(E.clientX, E.clientY);
                if (this.hoverHit)
                {
                    const Hit = this.hoverHit;
                    const StepDist = Math.hypot(Hit.point[0] - D.lastHitPos[0], Hit.point[2] - D.lastHitPos[2]);
                    if (StepDist >= Math.max(6.0, this.sculptRadiusM * 0.18))
                    {
                        ApplyTerrainSculptDab(this.world, Hit.region, Hit.point, this.tool3D, {
                            radius: this.sculptRadiusM,
                            strength: this.sculptStrength,
                            invert: E.ctrlKey,
                            prevPos: D.lastHitPos,
                            flattenHeight: D.flattenHeight
                        });
                        Hit.region.meshDirty = true;
                        D.lastHitPos = Hit.point;
                        this.cb.onSculptLive3D?.(Hit.region);
                    }
                }
            }
        });

        const EndDrag = E =>
        {
            if (!this.dragState) return;
            const D = this.dragState;
            this.dragState = null;
            El.style.cursor = 'default';
            if (El.hasPointerCapture?.(E.pointerId)) El.releasePointerCapture(E.pointerId);

            if (D.kind === 'landform-drag')
            {
                this.cb.onLandformGizmoFinished?.(D.region, D.layer);
            }
            else if (D.kind === 'gizmo-drag')
            {
                this.cb.onSplineGizmoFinished?.(D.region, D.layer, D.knotIndex);
            }
            else if (D.kind === 'orbit' && !D.moved && E.button === 0)
            {
                const Hit = this.raycastVisibleTerrains(E.clientX, E.clientY);
                if (Hit) this.cb.onPickRegionIn3D?.(Hit.region, D.shiftSelect);
            }
            else if (D.kind === 'sculpt')
            {
                this.cb.onSculptStrokeFinished3D?.(D.region);
            }
        };

        El.addEventListener('pointerup', EndDrag);
        El.addEventListener('pointercancel', EndDrag);
        El.addEventListener('pointerleave', () => { this.hoverHit = null; this.hoverGizmoAxis = null; });

        El.addEventListener('wheel', E =>
        {
            E.preventDefault();
            const Factor = Math.exp(E.deltaY * 0.0012);
            this.distance = Clamp(this.distance * Factor, 60.0, 15000.0);
        }, { passive: false });
    }

    _append3DSplineKnotAtHit(Hit)
    {
        const Reg = Hit.region;
        this.cb.onBeforeSplineGizmoEdit?.(Reg, null);
        if (Reg.id !== this.activeRegionId)
        {
            this.cb.onPickRegionIn3D?.(Reg, false);
        }

        let Lyr = Reg.stack.find(L => L.id === this.activeSplineLayerId && L.type === 'spline')
               || Reg.stack.find(L => L.type === 'spline');
        if (!Lyr)
        {
            Lyr = CreateTerrainLayer('spline', {
                name: '3D Graded Spline Landform',
                splineMode: 'grade',
                width: 105.0,
                amount: 32.0,
                falloff: { mode: 'none', distance: 100, edgeFloor: 1.0 },
                points: []
            });
            Reg.stack.push(Lyr);
        }

        const NewPt = [Math.round(Hit.point[0]), Math.round(Hit.point[2]), Math.round(Hit.point[1] * 10) / 10];
        Lyr.points.push(NewPt);
        this.activeSplineLayerId = Lyr.id;
        this.selectedKnotIndex = Lyr.points.length - 1;
        Reg.dirty = true;
        Reg.meshDirty = true;
        this.cb.onSplineKnotAdded3D?.(Reg, Lyr, this.selectedKnotIndex);
    }

    /*======================================================================================================================================
                                          PURE-SDF GPU TEXTURE SYNCHRONIZATION (ZERO MESHES!)
    ======================================================================================================================================*/
    markRegionMeshDirty(RegionId = null)
    {
        if (RegionId)
        {
            const R = this.world.getRegion(RegionId);
            if (R) R.meshDirty = true;
        }
        else
        {
            for (const R of this.world.regions) R.meshDirty = true;
        }
    }

    _syncRegionSdfTextures(Region, PreviewLayerId = null)
    {
        const Gl = this.gl;
        let Entry = this.regionGpu.get(Region.id);
        if (!Entry)
        {
            const MakeTex = (Filter = Gl.NEAREST) =>
            {
                const T = Gl.createTexture();
                Gl.bindTexture(Gl.TEXTURE_2D, T);
                Gl.texParameteri(Gl.TEXTURE_2D, Gl.TEXTURE_MIN_FILTER, Filter);
                Gl.texParameteri(Gl.TEXTURE_2D, Gl.TEXTURE_MAG_FILTER, Filter);
                Gl.texParameteri(Gl.TEXTURE_2D, Gl.TEXTURE_WRAP_S, Gl.CLAMP_TO_EDGE);
                Gl.texParameteri(Gl.TEXTURE_2D, Gl.TEXTURE_WRAP_T, Gl.CLAMP_TO_EDGE);
                return T;
            };
            const VolT = Gl.createTexture();
            Gl.bindTexture(Gl.TEXTURE_3D, VolT);
            Gl.texParameteri(Gl.TEXTURE_3D, Gl.TEXTURE_MIN_FILTER, Gl.LINEAR);
            Gl.texParameteri(Gl.TEXTURE_3D, Gl.TEXTURE_MAG_FILTER, Gl.LINEAR);
            Gl.texParameteri(Gl.TEXTURE_3D, Gl.TEXTURE_WRAP_S, Gl.CLAMP_TO_EDGE);
            Gl.texParameteri(Gl.TEXTURE_3D, Gl.TEXTURE_WRAP_T, Gl.CLAMP_TO_EDGE);
            Gl.texParameteri(Gl.TEXTURE_3D, Gl.TEXTURE_WRAP_R, Gl.CLAMP_TO_EDGE);

            Entry = {
                sdfFieldTex: MakeTex(Gl.NEAREST),
                colorAuxTex: MakeTex(Gl.NEAREST),
                maxBlockTex: MakeTex(Gl.NEAREST),
                volSdf3DTex: VolT,
                hasVol3D: false,
                volMin: [0, 0, 0],
                volMax: [1, 1, 1],
                hasLand: false,
                hasMapLens: false,
                nx: 0,
                nz: 0,
                boxMin: [0, 0, 0],
                boxMax: [1, 1, 1],
                slabBottom: -10,
                maxRegionH: 100
            };
            this.regionGpu.set(Region.id, Entry);
            Region.meshDirty = true;
        }

        if (Region.dirty || Region.meshDirty)
        {
            const Rt = EvaluateTerrainRegion(this.world, Region, PreviewLayerId);
            Entry.hasLand = !!(Rt && Rt.hasLand);
            if (!Entry.hasLand)
            {
                Region.meshDirty = false;
                return Entry;
            }

            const Nx = Rt.nx, Nz = Rt.nz;
            const B = Region.bounds;
            const StepX = Rt.stepX, StepZ = Rt.stepZ;
            const SeaLevel = this.world.seaLevel ?? 0.0;
            const SlabBottom = Rt.slabBottom;
            const MaxRelH = Math.max(60.0, Rt.maxHeight - SeaLevel);

            const SdfField = new Float32Array(Nx * Nz * 4);
            const ColorAux = new Float32Array(Nx * Nz * 4);
            const MaxBlock = new Float32Array(32 * 32 * 4);
            for (let I = 0; I < 32 * 32; ++I)
            {
                MaxBlock[I * 4] = -1e9;
                MaxBlock[I * 4 + 1] = 1e9;
            }

            const Er = Rt.erosion;
            const HasLens = !!(Rt.mapLensData && Rt.mapLensData.length === Nx * Nz);
            Entry.hasMapLens = HasLens;

            for (let Z = 0; Z < Nz; ++Z)
            {
                const Zm = Math.max(0, Z - 1), Zp = Math.min(Nz - 1, Z + 1);
                const Wz = B.z + Z * StepZ;
                const Bz = Clamp(Math.floor((Z / Nz) * 32), 0, 31);
                for (let X = 0; X < Nx; ++X)
                {
                    const Cell = Z * Nx + X;
                    const Wx = B.x + X * StepX;
                    const H = Rt.heights[Cell];
                    const D2 = Rt.sdf2D[Cell];
                    const Wat = Er && Cell < Er.w.length ? Clamp(Er.w[Cell], 0, 12) : Rt.waterChannel[Cell];
                    const Fall = Rt.falloffMap[Cell];

                    const O = Cell * 4;
                    SdfField[O] = H;
                    SdfField[O + 1] = D2;
                    SdfField[O + 2] = Wat;
                    SdfField[O + 3] = Fall;

                    const Bx = Clamp(Math.floor((X / Nx) * 32), 0, 31);
                    // Expand macro bounds conservatively by 1 block radius to account for slopes
                    for (let Dz = -1; Dz <= 1; ++Dz)
                    {
                        const Tz = Clamp(Bz + Dz, 0, 31);
                        for (let Dx = -1; Dx <= 1; ++Dx)
                        {
                            const Tx = Clamp(Bx + Dx, 0, 31);
                            const Bo = (Tz * 32 + Tx) * 4;
                            if (H > MaxBlock[Bo]) MaxBlock[Bo] = H;
                            if (D2 < MaxBlock[Bo + 1]) MaxBlock[Bo + 1] = D2;
                        }
                    }

                    const Xm = Math.max(0, X - 1), Xp = Math.min(Nx - 1, X + 1);
                    const HL = Rt.heights[Z * Nx + Xm], HR = Rt.heights[Z * Nx + Xp];
                    const HU = Rt.heights[Zm * Nx + X], HD = Rt.heights[Zp * Nx + X];
                    const DhDx = (HR - HL) / ((Xp - Xm || 1) * StepX);
                    const DhDz = (HD - HU) / ((Zp - Zm || 1) * StepZ);
                    const NyVal = 1.0 / Math.hypot(DhDx, 1.0, DhDz);
                    const SlopeDeg = Math.acos(Clamp(NyVal, -1.0, 1.0)) * 57.2957795;
                    const Curvature = ((HL + HR + HU + HD) * 0.25 - H) / Math.max(2.0, StepX);

                    const Litho = ComputeFlatLithologyColor(
                        H, SeaLevel, SlopeDeg, Rt.waterChannel[Cell], D2, SlabBottom,
                        Rt.dominantBiome || 'default', Curvature, Wx, Wz, MaxRelH
                    );
                    let CR = Litho[0], CG = Litho[1], CB = Litho[2];
                    if (HasLens)
                    {
                        const T = Clamp(Rt.mapLensData[Cell], 0, 1);
                        CR = TurboRampJS(T, 0);
                        CG = TurboRampJS(T, 1);
                        CB = TurboRampJS(T, 2);
                    }
                    const Wet = Er && Cell < Er.wetness.length ? Clamp(Er.wetness[Cell], 0, 1) : Rt.waterChannel[Cell] * 0.4;
                    ColorAux[O] = CR;
                    ColorAux[O + 1] = CG;
                    ColorAux[O + 2] = CB;
                    ColorAux[O + 3] = Wet;
                }
            }

            Gl.bindTexture(Gl.TEXTURE_2D, Entry.sdfFieldTex);
            Gl.texImage2D(Gl.TEXTURE_2D, 0, Gl.RGBA32F, Nx, Nz, 0, Gl.RGBA, Gl.FLOAT, SdfField);

            Gl.bindTexture(Gl.TEXTURE_2D, Entry.colorAuxTex);
            Gl.texImage2D(Gl.TEXTURE_2D, 0, Gl.RGBA32F, Nx, Nz, 0, Gl.RGBA, Gl.FLOAT, ColorAux);

            Gl.bindTexture(Gl.TEXTURE_2D, Entry.maxBlockTex);
            Gl.texImage2D(Gl.TEXTURE_2D, 0, Gl.RGBA32F, 32, 32, 0, Gl.RGBA, Gl.FLOAT, MaxBlock);

            // Optional Pure-SDF 3D Volumetric Brick Texture for caves, tunnels, arches & cliff overhangs
            const Vol3D = BuildVolumetric3DSdfVolume(Region, Rt);
            if (Vol3D)
            {
                Gl.bindTexture(Gl.TEXTURE_3D, Entry.volSdf3DTex);
                Gl.texImage3D(Gl.TEXTURE_3D, 0, Gl.R16F, Vol3D.nx, Vol3D.ny, Vol3D.nz, 0, Gl.RED, Gl.FLOAT, Vol3D.data);
                Entry.hasVol3D = true;
                Entry.volMin = Vol3D.min;
                Entry.volMax = Vol3D.max;
            }
            else
            {
                Entry.hasVol3D = false;
            }

            Entry.nx = Nx;
            Entry.nz = Nz;
            Entry.slabBottom = SlabBottom;
            Entry.maxRegionH = Math.max(Rt.maxHeight, SeaLevel + 40.0);
            const PadY = Math.max(35.0, (Rt.maxHeight - SlabBottom) * 0.25);
            Entry.boxMin = [B.x, SlabBottom - 1.5, B.z];
            Entry.boxMax = [B.x + B.width, Math.max(Rt.maxHeight + PadY, Vol3D ? Vol3D.max[1] + 6.0 : 0.0, SeaLevel + 50.0), B.z + B.depth];
            Region.meshDirty = false;
        }

        return Entry;
    }

    /*======================================================================================================================================
                                                      PURE-SDF MAIN RENDER LOOP
    ======================================================================================================================================*/
    render(PreviewFalloffLayerId = null)
    {
        const El = this.canvas;
        const Rect = El.getBoundingClientRect();
        if (Rect.width < 4 || Rect.height < 4) return;

        const Dpr = this._isSoftwareGl ? 0.5 : Math.min(window.devicePixelRatio || 1, 2);
        const W = Math.max(1, Math.round(Rect.width * Dpr));
        const H = Math.max(1, Math.round(Rect.height * Dpr));
        if (El.width !== W || El.height !== H)
        {
            El.width = W;
            El.height = H;
        }

        const Gl = this.gl;
        Gl.viewport(0, 0, W, H);
        Gl.clearDepth(1.0);
        Gl.clear(Gl.COLOR_BUFFER_BIT | Gl.DEPTH_BUFFER_BIT);

        const Aspect = W / H;
        const FovRad = (this.fovDeg * Math.PI) / 180.0;
        const TanHalfFov = Math.tan(FovRad * 0.5);
        const { eye: Eye, fwd: Fwd, right: Right, up: Up } = this.getCameraBasis();
        const SunDir = this.getSunDirection();

        const Proj = Mat4Perspective(FovRad, Aspect, 4.0, 32000.0);
        const View = Mat4LookAt(Eye, this.target, [0, 1, 0]);
        const ViewProj = Mat4Multiply(Proj, View);
        this._lastViewProj = ViewProj;

        // 1. Calibrated Dark-Studio Sky Pass
        Gl.disable(Gl.DEPTH_TEST);
        Gl.disable(Gl.BLEND);
        Gl.disable(Gl.CULL_FACE);
        Gl.useProgram(this.skyProg);
        Gl.uniform3fv(Gl.getUniformLocation(this.skyProg, 'uCamFwd'), Fwd);
        Gl.uniform3fv(Gl.getUniformLocation(this.skyProg, 'uCamRight'), Right);
        Gl.uniform3fv(Gl.getUniformLocation(this.skyProg, 'uCamUp'), Up);
        Gl.uniform1f(Gl.getUniformLocation(this.skyProg, 'uTanHalfFov'), TanHalfFov);
        Gl.uniform1f(Gl.getUniformLocation(this.skyProg, 'uAspect'), Aspect);
        Gl.uniform3fv(Gl.getUniformLocation(this.skyProg, 'uSunDir'), SunDir);
        Gl.uniform1f(Gl.getUniformLocation(this.skyProg, 'uExposure'), this.exposure);
        Gl.uniform1i(Gl.getUniformLocation(this.skyProg, 'uAtmosMode'), this.atmosphereMode);
        Gl.bindVertexArray(this.emptyVao);
        Gl.drawArrays(Gl.TRIANGLES, 0, 3);

        // 2. Pure-SDF Multi-Terrain Box-Proxy Raymarching Pass (ZERO Live Polygon Meshes!)
        const VisibleRegions = this.getVisibleRegions();
        this.visibleTerrainCount = VisibleRegions.length;
        this.totalVisibleTriangles = 0;
        this.totalVisibleVertices = 0;
        let MaxGridRes = 0;

        Gl.enable(Gl.DEPTH_TEST);
        Gl.depthFunc(Gl.LEQUAL);
        Gl.depthMask(true);
        Gl.enable(Gl.CULL_FACE);
        Gl.cullFace(Gl.FRONT); // Render back faces of region AABB so camera works both outside AND inside!

        const Prog = this.sdfLandscapeProg;
        Gl.useProgram(Prog);
        Gl.uniformMatrix4fv(Gl.getUniformLocation(Prog, 'uViewProj'), false, ViewProj);
        Gl.uniform3fv(Gl.getUniformLocation(Prog, 'uCamPos'), Eye);
        Gl.uniform3fv(Gl.getUniformLocation(Prog, 'uSunDir'), SunDir);
        Gl.uniform1f(Gl.getUniformLocation(Prog, 'uSeaLevel'), this.world.seaLevel ?? 0.0);
        Gl.uniform1f(Gl.getUniformLocation(Prog, 'uExposure'), this.exposure);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uAtmosMode'), this.atmosphereMode);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uLensMode'), this.lensMode);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uShowContours'), this.showContours ? 1 : 0);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uShowWireGrid'), this.showWireGrid ? 1 : 0);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uShowInlandWater'), this.showInlandWater ? 1 : 0);
        const Elapsed = this.animateWaves ? (performance.now() - this.startTime) * 0.001 : 1.25;
        Gl.uniform1f(Gl.getUniformLocation(Prog, 'uTime'), Elapsed);

        const BrushRadius = this.tool3D === 'spline-add' ? 18.0 : this.sculptRadiusM;
        const BrushUniform = this.hoverHit
            ? [this.hoverHit.point[0], this.hoverHit.point[1], this.hoverHit.point[2], BrushRadius]
            : [0, 0, 0, -1];
        Gl.uniform4fv(Gl.getUniformLocation(Prog, 'uBrushRing'), BrushUniform);

        // Bind static texture slots once
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uSdfFieldTex'), 0);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uColorAuxTex'), 1);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uMaxBlockTex'), 2);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uVolSdf3DTex'), 3);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uSimTerrainTex'), 4);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uSimSnowTex'), 5);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uSimChemTex'), 6);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uSimFrostTex'), 7);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uSimMineralTex'), 8);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uSimVelocityTex'), 9);
        Gl.uniform1i(Gl.getUniformLocation(Prog, 'uSimInitialTex'), 10);

        Gl.bindVertexArray(this.boxVao);
        for (const Region of VisibleRegions)
        {
            const Gpu = this._syncRegionSdfTextures(Region, Region.id === this.activeRegionId ? PreviewFalloffLayerId : null);
            if (!Gpu.hasLand) continue;

            const Sim = this.getRegionSimEngine(Region.id);
            const SimActive = !!(Sim && Sim.stepCount > 0 && Sim.terrainTex && Sim.terrainTex[Sim.terrainIdx]);
            MaxGridRes = Math.max(MaxGridRes, SimActive ? Sim.gridRes : Math.max(Gpu.nx, Gpu.nz));

            const IsSel = this.selectedRegionIds.has(Region.id) || this.viewScope === 'all';
            Gl.uniform1i(Gl.getUniformLocation(Prog, 'uIsSelected'), IsSel ? 1 : 0);
            Gl.uniform3fv(Gl.getUniformLocation(Prog, 'uBoxMin'), Gpu.boxMin);
            Gl.uniform3fv(Gl.getUniformLocation(Prog, 'uBoxMax'), Gpu.boxMax);
            Gl.uniform1f(Gl.getUniformLocation(Prog, 'uSlabBottom'), Gpu.slabBottom);
            Gl.uniform1f(Gl.getUniformLocation(Prog, 'uMaxRegionH'), SimActive ? Math.max(Gpu.maxRegionH, (Sim.params?.relief || 160) * 1.35) : Gpu.maxRegionH);
            Gl.uniform2f(Gl.getUniformLocation(Prog, 'uFieldRes'), Gpu.nx, Gpu.nz);
            Gl.uniform1i(Gl.getUniformLocation(Prog, 'uHasMapLens'), Gpu.hasMapLens ? 1 : 0);
            Gl.uniform1i(Gl.getUniformLocation(Prog, 'uHasVol3D'), Gpu.hasVol3D ? 1 : 0);
            Gl.uniform3fv(Gl.getUniformLocation(Prog, 'uVolMin'), Gpu.volMin);
            Gl.uniform3fv(Gl.getUniformLocation(Prog, 'uVolMax'), Gpu.volMax);

            Gl.activeTexture(Gl.TEXTURE0); Gl.bindTexture(Gl.TEXTURE_2D, Gpu.sdfFieldTex);
            Gl.activeTexture(Gl.TEXTURE1); Gl.bindTexture(Gl.TEXTURE_2D, Gpu.colorAuxTex);
            Gl.activeTexture(Gl.TEXTURE2); Gl.bindTexture(Gl.TEXTURE_2D, Gpu.maxBlockTex);
            Gl.activeTexture(Gl.TEXTURE3); Gl.bindTexture(Gl.TEXTURE_3D, Gpu.hasVol3D ? Gpu.volSdf3DTex : this.dummy3DTex);

            if (SimActive)
            {
                const P = Sim.params || {};
                const SimBaseFloorY = Sim.hasGpuSourceFromRegion ? Sim.sourceBaseFloorY : (Region.runtime?.slabBottom ?? 0.0);
                const Hu = Sim._getHardnessUniforms();
                const Clim = Sim._getClimateUniforms();
                Gl.uniform1i(Gl.getUniformLocation(Prog, 'uSimActive'), 1);
                Gl.uniform1f(Gl.getUniformLocation(Prog, 'uSimGridRes'), Sim.gridRes);
                Gl.uniform1f(Gl.getUniformLocation(Prog, 'uSimBaseFloorY'), SimBaseFloorY);
                Gl.uniform1i(Gl.getUniformLocation(Prog, 'uMaterialTheme'), Sim._themeCode());
                Gl.uniform4fv(Gl.getUniformLocation(Prog, 'uHardnessParams'), Hu.hardnessVec);
                Gl.uniform4fv(Gl.getUniformLocation(Prog, 'uStrataOrient'), Hu.strataVec);
                Gl.uniform4fv(Gl.getUniformLocation(Prog, 'uClimate'), Clim.snowVec);
                Gl.uniform4f(Gl.getUniformLocation(Prog, 'uLayerVis'), P.lithologyOpacity ?? 1.0, P.fabricStrength ?? 0.0, P.snowVisOpacity ?? 1.0, P.waterVisOpacity ?? 1.0);
                Gl.uniform1f(Gl.getUniformLocation(Prog, 'uSeed'), P.seed ?? 1337);
                Gl.uniform1f(Gl.getUniformLocation(Prog, 'uChemWeather'), P.chemWeather ?? 0.45);
                Sim._bindStrataColumnUniforms(Prog);

                Gl.activeTexture(Gl.TEXTURE4); Gl.bindTexture(Gl.TEXTURE_2D, Sim.terrainTex[Sim.terrainIdx]);
                Gl.activeTexture(Gl.TEXTURE5); Gl.bindTexture(Gl.TEXTURE_2D, Sim.snowTex[Sim.snowIdx]);
                Gl.activeTexture(Gl.TEXTURE6); Gl.bindTexture(Gl.TEXTURE_2D, Sim.chemTex[Sim.chemIdx]);
                Gl.activeTexture(Gl.TEXTURE7); Gl.bindTexture(Gl.TEXTURE_2D, Sim.frostTex[Sim.frostIdx]);
                Gl.activeTexture(Gl.TEXTURE8); Gl.bindTexture(Gl.TEXTURE_2D, (Sim.mineralTex && Sim.mineralTex[Sim.mineralIdx]) || this.dummy2DTex);
                Gl.activeTexture(Gl.TEXTURE9); Gl.bindTexture(Gl.TEXTURE_2D, Sim.velocityFieldTex || this.dummy2DTex);
                Gl.activeTexture(Gl.TEXTURE10); Gl.bindTexture(Gl.TEXTURE_2D, Sim.initialTerrainTex || this.dummy2DTex);
            }
            else
            {
                Gl.uniform1i(Gl.getUniformLocation(Prog, 'uSimActive'), 0);
                Gl.uniform1f(Gl.getUniformLocation(Prog, 'uSimGridRes'), 1.0);
                Gl.uniform1f(Gl.getUniformLocation(Prog, 'uSimBaseFloorY'), 0.0);
                Gl.uniform4f(Gl.getUniformLocation(Prog, 'uStrataColumnMeta'), 0, 0, 0, 0);
                for (let S = 4; S <= 10; ++S)
                {
                    Gl.activeTexture(Gl.TEXTURE0 + S);
                    Gl.bindTexture(Gl.TEXTURE_2D, this.dummy2DTex);
                }
            }

            Gl.drawElements(Gl.TRIANGLES, 36, Gl.UNSIGNED_SHORT, 0);
        }
        this.activeSdfVoxelResolution = MaxGridRes;

        // 2B. Pure-SDF Box-Proxy 6-DOF Calved Boulders (`RockCalving5079` — Zero Boulder Meshes!)
        this._renderPureSdfBoulders(ViewProj, Eye, SunDir, VisibleRegions);

        // 2C. GPU Particle System Overlay (`GpuErosionEngine5079.renderParticles`)
        for (const Region of VisibleRegions)
        {
            const Sim = this.getRegionSimEngine(Region.id);
            if (Sim && Sim.stepCount > 0 && typeof Sim.renderParticles === 'function')
            {
                const SimBaseFloorY = Sim.hasGpuSourceFromRegion ? Sim.sourceBaseFloorY : (Region.runtime?.slabBottom ?? 0.0);
                Sim.renderParticles(
                    ViewProj,
                    Eye,
                    [Region.bounds.x + Region.bounds.width * 0.5, Region.bounds.z + Region.bounds.depth * 0.5],
                    SimBaseFloorY
                );
            }
        }

        // 3. 3D Terrain Bounds Cages & Meteorological Wind Debug Arrows
        Gl.cullFace(Gl.BACK);
        if (this.showBounds3D && VisibleRegions.length > 0)
        {
            this._renderBounds3D(ViewProj, VisibleRegions);
        }
        if (this.showWindFieldDebug && VisibleRegions.length > 0)
        {
            this._renderWindDebug3D(ViewProj, VisibleRegions);
        }

        // 4. Pure-SDF Analytical Ray-Plane Gerstner Ocean Pass (Zero Ocean Polygon Meshes!)
        if (this.world.oceanVisible !== false)
        {
            Gl.disable(Gl.CULL_FACE);
            Gl.enable(Gl.DEPTH_TEST);
            Gl.depthFunc(Gl.LEQUAL);
            Gl.depthMask(false);
            Gl.enable(Gl.BLEND);
            Gl.blendFunc(Gl.SRC_ALPHA, Gl.ONE_MINUS_SRC_ALPHA);

            Gl.useProgram(this.sdfOceanProg);
            Gl.uniformMatrix4fv(Gl.getUniformLocation(this.sdfOceanProg, 'uViewProj'), false, ViewProj);
            Gl.uniform3fv(Gl.getUniformLocation(this.sdfOceanProg, 'uCamPos'), Eye);
            Gl.uniform3fv(Gl.getUniformLocation(this.sdfOceanProg, 'uCamFwd'), Fwd);
            Gl.uniform3fv(Gl.getUniformLocation(this.sdfOceanProg, 'uCamRight'), Right);
            Gl.uniform3fv(Gl.getUniformLocation(this.sdfOceanProg, 'uCamUp'), Up);
            Gl.uniform1f(Gl.getUniformLocation(this.sdfOceanProg, 'uTanHalfFov'), TanHalfFov);
            Gl.uniform1f(Gl.getUniformLocation(this.sdfOceanProg, 'uAspect'), Aspect);
            Gl.uniform3fv(Gl.getUniformLocation(this.sdfOceanProg, 'uSunDir'), SunDir);
            Gl.uniform1f(Gl.getUniformLocation(this.sdfOceanProg, 'uSeaLevel'), this.world.seaLevel ?? 0.0);
            Gl.uniform1f(Gl.getUniformLocation(this.sdfOceanProg, 'uTime'), Elapsed);
            Gl.uniform1f(Gl.getUniformLocation(this.sdfOceanProg, 'uWaveAmp'), this.waveAmplitude);
            Gl.uniform1f(Gl.getUniformLocation(this.sdfOceanProg, 'uExposure'), this.exposure);
            Gl.uniform1i(Gl.getUniformLocation(this.sdfOceanProg, 'uAtmosMode'), this.atmosphereMode);

            Gl.bindVertexArray(this.emptyVao);
            Gl.drawArrays(Gl.TRIANGLES, 0, 3);

            Gl.depthMask(true);
            Gl.disable(Gl.BLEND);
        }

        Gl.bindVertexArray(null);

        // 5. Crisp 2D Projected Overlay: 3D Spline Curves, Knot Handles, Elevation Stalks & XYZ Up/Down Gizmo!
        this._renderSplineAndGizmoOverlay(Rect.width, Rect.height, Dpr, ViewProj);
    }

    _renderPureSdfBoulders(ViewProj, Eye, SunDir, VisibleRegions)
    {
        const Gl = this.gl;
        let AnyBoulders = false;
        for (const Region of VisibleRegions)
        {
            const Sim = this.getRegionSimEngine(Region.id);
            if (!Sim || !Sim.rockCalving || !Sim.rockCalving.rocks || Sim.rockCalving.rocks.length === 0) continue;
            if (Sim.params?.showOutcrops === false) continue;
            if (!AnyBoulders)
            {
                Gl.enable(Gl.DEPTH_TEST);
                Gl.depthFunc(Gl.LEQUAL);
                Gl.depthMask(true);
                Gl.enable(Gl.CULL_FACE);
                Gl.cullFace(Gl.FRONT);
                Gl.useProgram(this.sdfBoulderProg);
                Gl.uniformMatrix4fv(Gl.getUniformLocation(this.sdfBoulderProg, 'uViewProj'), false, ViewProj);
                Gl.uniform3fv(Gl.getUniformLocation(this.sdfBoulderProg, 'uCameraPos'), Eye);
                Gl.uniform3fv(Gl.getUniformLocation(this.sdfBoulderProg, 'uSunDir'), SunDir);
                Gl.uniform1f(Gl.getUniformLocation(this.sdfBoulderProg, 'uExposure'), this.exposure);
                Gl.uniform1i(Gl.getUniformLocation(this.sdfBoulderProg, 'uTerrainTex'), 0);
                Gl.uniform1i(Gl.getUniformLocation(this.sdfBoulderProg, 'uSnowTex'), 1);
                Gl.uniform1i(Gl.getUniformLocation(this.sdfBoulderProg, 'uChemTex'), 2);
                Gl.uniform1i(Gl.getUniformLocation(this.sdfBoulderProg, 'uMineralTex'), 3);
                Gl.uniform1i(Gl.getUniformLocation(this.sdfBoulderProg, 'uRockSdfTex'), 4);
                Gl.bindVertexArray(this.boulderBoxVao);
                AnyBoulders = true;
            }

            const Calv = Sim.rockCalving;
            const P = Sim.params || {};
            const B = Region.bounds;
            const SimBaseFloorY = Sim.hasGpuSourceFromRegion ? Sim.sourceBaseFloorY : (Region.runtime?.slabBottom ?? 0.0);
            const Hu = Sim._getHardnessUniforms();
            const Clim = Sim._getClimateUniforms();

            Gl.uniform3f(Gl.getUniformLocation(this.sdfBoulderProg, 'uWorldOffset'), B.x + B.width * 0.5, SimBaseFloorY, B.z + B.depth * 0.5);
            Gl.uniform4f(Gl.getUniformLocation(this.sdfBoulderProg, 'uRegionXZ'), B.x, B.z, B.width, B.depth);
            Gl.uniform1f(Gl.getUniformLocation(this.sdfBoulderProg, 'uSimGridRes'), Sim.gridRes);
            Gl.uniform1i(Gl.getUniformLocation(this.sdfBoulderProg, 'uMaterialTheme'), Sim._themeCode());
            Gl.uniform4fv(Gl.getUniformLocation(this.sdfBoulderProg, 'uHardnessParams'), Hu.hardnessVec);
            Gl.uniform4fv(Gl.getUniformLocation(this.sdfBoulderProg, 'uStrataOrient'), Hu.strataVec);
            Gl.uniform4fv(Gl.getUniformLocation(this.sdfBoulderProg, 'uClimate'), Clim.snowVec);
            Gl.uniform4f(Gl.getUniformLocation(this.sdfBoulderProg, 'uLayerVis'), P.lithologyOpacity ?? 1.0, P.fabricStrength ?? 0.0, P.snowVisOpacity ?? 1.0, P.waterVisOpacity ?? 1.0);
            Gl.uniform1f(Gl.getUniformLocation(this.sdfBoulderProg, 'uSeed'), P.seed ?? 1337);
            Gl.uniform1f(Gl.getUniformLocation(this.sdfBoulderProg, 'uChemWeather'), P.chemWeather ?? 0.45);
            Sim._bindStrataColumnUniforms(this.sdfBoulderProg);

            Gl.activeTexture(Gl.TEXTURE0); Gl.bindTexture(Gl.TEXTURE_2D, Sim.terrainTex[Sim.terrainIdx]);
            Gl.activeTexture(Gl.TEXTURE1); Gl.bindTexture(Gl.TEXTURE_2D, Sim.snowTex[Sim.snowIdx]);
            Gl.activeTexture(Gl.TEXTURE2); Gl.bindTexture(Gl.TEXTURE_2D, Sim.chemTex[Sim.chemIdx]);
            Gl.activeTexture(Gl.TEXTURE3); Gl.bindTexture(Gl.TEXTURE_2D, (Sim.mineralTex && Sim.mineralTex[Sim.mineralIdx]) || this.dummy2DTex);
            Gl.activeTexture(Gl.TEXTURE4); Gl.bindTexture(Gl.TEXTURE_2D, Sim.rockSdfTex || this.dummy2DTex);

            const Buckets = Calv.bucketCounts;
            for (let BIdx = 0; BIdx < Buckets.length; ++BIdx)
            {
                const Cnt = Buckets[BIdx];
                if (!Cnt) continue;
                Gl.uniform1i(Gl.getUniformLocation(this.sdfBoulderProg, 'uRockArchetype'), BIdx);
                Gl.bindBuffer(Gl.ARRAY_BUFFER, this.boulderInstVbo);
                Gl.bufferData(Gl.ARRAY_BUFFER, Calv.bucketData[BIdx].subarray(0, Cnt * 16), Gl.DYNAMIC_DRAW);
                Gl.drawElementsInstanced(Gl.TRIANGLES, 36, Gl.UNSIGNED_SHORT, 0, Cnt);
            }
        }
    }

    _renderBounds3D(ViewProj, VisibleRegions)
    {
        const Gl = this.gl;
        const Data = [];
        const PushSeg = (Ax, Ay, Az, Bx, By, Bz, R, G, B, A) =>
        {
            Data.push(Ax, Ay, Az, R, G, B, A, Bx, By, Bz, R, G, B, A);
        };

        const Sea = this.world.seaLevel ?? 0.0;
        for (const Region of VisibleRegions)
        {
            const B = Region.bounds;
            const IsPrimary = Region.id === this.activeRegionId;
            const IsSelected = this.selectedRegionIds.has(Region.id);
            const Col = IsPrimary ? [0.93, 0.96, 0.81, 0.62] : (IsSelected ? [0.49, 0.78, 1.0, 0.48] : [0.65, 0.70, 0.76, 0.20]);

            const X0 = B.x, X1 = B.x + B.width;
            const Z0 = B.z, Z1 = B.z + B.depth;
            const Y0 = (Region.runtime?.slabBottom ?? (Sea - 6.5));
            const Y1 = Math.max(Sea + 75.0, (Region.runtime?.maxHeight ?? 140.0) + 18.0);

            PushSeg(X0, Sea + 1.2, Z0, X1, Sea + 1.2, Z0, ...Col);
            PushSeg(X1, Sea + 1.2, Z0, X1, Sea + 1.2, Z1, ...Col);
            PushSeg(X1, Sea + 1.2, Z1, X0, Sea + 1.2, Z1, ...Col);
            PushSeg(X0, Sea + 1.2, Z1, X0, Sea + 1.2, Z0, ...Col);

            const Lx = Math.min(110.0, B.width * 0.11);
            const Lz = Math.min(110.0, B.depth * 0.11);
            const Ly = Math.min(50.0, (Y1 - Y0) * 0.24);
            const Corners = [
                [X0, Y1, Z0, 1, -1, 1],
                [X1, Y1, Z0, -1, -1, 1],
                [X1, Y1, Z1, -1, -1, -1],
                [X0, Y1, Z1, 1, -1, -1]
            ];
            for (const [Cx, Cy, Cz, Sx, Sy, Sz] of Corners)
            {
                PushSeg(Cx, Cy, Cz, Cx + Sx * Lx, Cy, Cz, ...Col);
                PushSeg(Cx, Cy, Cz, Cx, Cy + Sy * Ly, Cz, ...Col);
                PushSeg(Cx, Cy, Cz, Cx, Cy, Cz + Sz * Lz, ...Col);
            }
        }

        if (Data.length === 0) return;
        Gl.enable(Gl.BLEND);
        Gl.blendFunc(Gl.SRC_ALPHA, Gl.ONE_MINUS_SRC_ALPHA);
        Gl.useProgram(this.lineProg);
        Gl.uniformMatrix4fv(Gl.getUniformLocation(this.lineProg, 'uViewProj'), false, ViewProj);
        Gl.bindVertexArray(this.lineVao);
        Gl.bindBuffer(Gl.ARRAY_BUFFER, this.lineVbo);
        Gl.bufferData(Gl.ARRAY_BUFFER, new Float32Array(Data), Gl.STREAM_DRAW);
        Gl.drawArrays(Gl.LINES, 0, Data.length / 7);
        Gl.disable(Gl.BLEND);
    }

    _renderWindDebug3D(ViewProj, VisibleRegions)
    {
        const Gl = this.gl;
        const Data = [];
        const PushSeg = (Ax, Ay, Az, Bx, By, Bz, R, G, B, A) =>
        {
            Data.push(Ax, Ay, Az, R, G, B, A, Bx, By, Bz, R, G, B, A);
        };

        for (const Region of VisibleRegions)
        {
            const Rt = Region.runtime;
            if (!Rt || !Rt.hasLand) continue;
            const Sim = this.getRegionSimEngine(Region.id);
            const P = Sim?.params || this.windDebugParams || {};
            const B = Region.bounds;
            const Span = Math.max(B.width, B.depth);
            const OffX = B.x + B.width * 0.5;
            const OffZ = B.z + B.depth * 0.5;
            const Az = effectiveWindAzimuthAtStep(P, Sim?.stepCount ?? 0, 1400);
            const Field = buildWindVectorField({
                heightAt: (Lx, Lz) => this.sampleTerrainSurfaceY(Region, OffX + Lx, OffZ + Lz),
                span: Span,
                divisions: 11,
                azimuthDeg: Az,
                windSpeed: P.windSpeed ?? P.wind ?? 0.58,
                turbulence: P.windTurbulence ?? 0.65,
                streamlining: P.windStreamlining ?? 0.55,
                seed: P.seed ?? 1337,
                cellSize: Span / Math.max(64, Rt.nx || 148),
                phase: (Sim?.stepCount ?? 0) * 0.04,
                lift: 6.0
            });
            for (const Ar of Field.arrows)
            {
                const BaseX = OffX + Ar.x, BaseZ = OffZ + Ar.z, BaseY = Ar.y;
                const TipX = OffX + Ar.tipX, TipZ = OffZ + Ar.tipZ, TipY = Ar.tipY;
                const [r8, g8, b8] = windSpeedColor(Ar.speedNorm);
                const R = r8 / 255, G = g8 / 255, BCol = b8 / 255;
                PushSeg(BaseX, BaseY, BaseZ, TipX, TipY, TipZ, R, G, BCol, 0.90);
                const Dx = TipX - BaseX, Dz = TipZ - BaseZ;
                const Len = Math.hypot(Dx, Dz) || 1.0;
                const Ux = Dx / Len, Uz = Dz / Len;
                const Px = -Uz, Pz = Ux;
                const Head = Math.min(12.0, Len * 0.30);
                PushSeg(TipX, TipY, TipZ, TipX - Ux * Head + Px * Head * 0.5, TipY, TipZ - Uz * Head + Pz * Head * 0.5, R, G, BCol, 0.90);
                PushSeg(TipX, TipY, TipZ, TipX - Ux * Head - Px * Head * 0.5, TipY, TipZ - Uz * Head - Pz * Head * 0.5, R, G, BCol, 0.90);
            }
        }

        if (Data.length === 0) return;
        Gl.enable(Gl.BLEND);
        Gl.blendFunc(Gl.SRC_ALPHA, Gl.ONE_MINUS_SRC_ALPHA);
        Gl.useProgram(this.lineProg);
        Gl.uniformMatrix4fv(Gl.getUniformLocation(this.lineProg, 'uViewProj'), false, ViewProj);
        Gl.bindVertexArray(this.lineVao);
        Gl.bindBuffer(Gl.ARRAY_BUFFER, this.lineVbo);
        Gl.bufferData(Gl.ARRAY_BUFFER, new Float32Array(Data), Gl.STREAM_DRAW);
        Gl.drawArrays(Gl.LINES, 0, Data.length / 7);
        Gl.disable(Gl.BLEND);
    }

    /*======================================================================================================================================
                           2D OVERLAY CANVAS: 3D SPLINE CURVES, ELEVATION STALKS & XYZ UP/DOWN GIZMO
    ======================================================================================================================================*/
    _renderSplineAndGizmoOverlay(Width, Height, Dpr, ViewProj)
    {
        const Ov = this.overlayCanvas;
        const Ctx = this.overlayCtx;
        if (!Ov || !Ctx) return;

        const TargetW = Math.round(Width * Dpr);
        const TargetH = Math.round(Height * Dpr);
        if (Ov.width !== TargetW || Ov.height !== TargetH)
        {
            Ov.width = TargetW;
            Ov.height = TargetH;
        }

        Ctx.save();
        Ctx.setTransform(Dpr, 0, 0, Dpr, 0, 0);
        Ctx.clearRect(0, 0, Width, Height);

        if (!this.showGizmo)
        {
            Ctx.restore();
            return;
        }

        const ActiveReg = this.world.getRegion(this.activeRegionId);
        const LfCtx = this.getActiveLandformContext();

        if (ActiveReg && ActiveReg.enabled)
        {
            for (const Layer of ActiveReg.stack)
            {
                if (!Layer || Layer.type !== 'landform_primitive' || Layer.enabled === false) continue;
                const IsActiveLf = !!(LfCtx && LfCtx.layer.id === Layer.id);
                const Instances = BuildLandformInstances(Layer);

                for (let IIdx = 0; IIdx < Instances.length; ++IIdx)
                {
                    const Inst = Instances[IIdx];
                    const Segs = 36;
                    Ctx.beginPath();
                    let Started = false;
                    for (let S = 0; S <= Segs; ++S)
                    {
                        const Ang = (S / Segs) * Math.PI * 2.0;
                        const Lx = Math.cos(Ang) * Inst.length;
                        const Lz = Math.sin(Ang) * Inst.radius;
                        const Wx = Inst.cx + Lx * Inst.cosA - Lz * Inst.sinA;
                        const Wz = Inst.cz + Lx * Inst.sinA + Lz * Inst.cosA;
                        const Wy = this.sampleTerrainSurfaceY(ActiveReg, Wx, Wz) + 3.0;
                        const Scr = ProjectWorldToScreen(ViewProj, [Wx, Wy, Wz], Width, Height);
                        if (!Scr) { Started = false; continue; }
                        if (!Started) { Ctx.moveTo(Scr[0], Scr[1]); Started = true; }
                        else Ctx.lineTo(Scr[0], Scr[1]);
                    }
                    Ctx.strokeStyle = IsActiveLf
                        ? (IIdx === 0 ? 'rgba(239, 244, 207, 0.88)' : 'rgba(239, 244, 207, 0.42)')
                        : 'rgba(126, 200, 255, 0.36)';
                    Ctx.lineWidth = IsActiveLf && IIdx === 0 ? 2.1 : 1.25;
                    if (!IsActiveLf || IIdx > 0) Ctx.setLineDash([4, 4]);
                    Ctx.stroke();
                    Ctx.setLineDash([]);
                }

                if (!IsActiveLf)
                {
                    const Cx = Number(Layer.centerX) || 0, Cz = Number(Layer.centerZ) || 0;
                    const Gy = this.sampleTerrainSurfaceY(ActiveReg, Cx, Cz) + 5.0;
                    const Scr = ProjectWorldToScreen(ViewProj, [Cx, Gy, Cz], Width, Height);
                    if (Scr)
                    {
                        Ctx.beginPath();
                        Ctx.arc(Scr[0], Scr[1], 5.5, 0, Math.PI * 2);
                        Ctx.fillStyle = '#14161a';
                        Ctx.fill();
                        Ctx.lineWidth = 1.6;
                        Ctx.strokeStyle = '#7ec8ff';
                        Ctx.stroke();
                    }
                }
            }

            if (LfCtx)
            {
                const Giz = this._computeLandformGizmoGeometry(LfCtx, Width, Height);
                if (Giz)
                {
                    const ActiveH = this.dragState?.kind === 'landform-drag' ? this.dragState.handle : this.hoverLandformHandle;

                    const DrawLfArrow = (From, To, Color, Highlighted, Label) =>
                    {
                        if (!From || !To) return;
                        const Dx = To[0] - From[0], Dy = To[1] - From[1];
                        const Len = Math.hypot(Dx, Dy);
                        if (Len < 4) return;
                        const Ux = Dx / Len, Uy = Dy / Len;
                        const Px = -Uy, Py = Ux;
                        const Col = Highlighted ? '#fff7b2' : Color;
                        Ctx.strokeStyle = Col;
                        Ctx.fillStyle = Col;
                        Ctx.lineWidth = Highlighted ? 3.5 : 2.5;
                        Ctx.beginPath();
                        Ctx.moveTo(From[0], From[1]);
                        Ctx.lineTo(To[0] - Ux * 10, To[1] - Uy * 10);
                        Ctx.stroke();
                        Ctx.beginPath();
                        Ctx.moveTo(To[0], To[1]);
                        Ctx.lineTo(To[0] - Ux * 12 + Px * 5.2, To[1] - Uy * 12 + Py * 5.2);
                        Ctx.lineTo(To[0] - Ux * 12 - Px * 5.2, To[1] - Uy * 12 - Py * 5.2);
                        Ctx.closePath();
                        Ctx.fill();
                        if (Label)
                        {
                            Ctx.font = '700 10.5px "DM Sans", sans-serif';
                            Ctx.fillStyle = Col;
                            Ctx.textAlign = 'center';
                            Ctx.fillText(Label, To[0] + Ux * 13, To[1] + Uy * 13);
                        }
                    };

                    DrawLfArrow(Giz.p0, Giz.pAz, '#5ac8fa', ActiveH === 'azimuth', Giz.spec.elongated ? 'Az / L' : 'Az');
                    if (Giz.pRadius)
                    {
                        Ctx.save();
                        Ctx.setLineDash([4, 3]);
                        Ctx.strokeStyle = ActiveH === 'radius' ? '#fff7b2' : 'rgba(240, 147, 91, 0.85)';
                        Ctx.lineWidth = ActiveH === 'radius' ? 2.6 : 1.8;
                        Ctx.beginPath();
                        Ctx.moveTo(Giz.p0[0], Giz.p0[1]);
                        Ctx.lineTo(Giz.pRadius[0], Giz.pRadius[1]);
                        Ctx.stroke();
                        Ctx.restore();
                        Ctx.beginPath();
                        Ctx.arc(Giz.pRadius[0], Giz.pRadius[1], ActiveH === 'radius' ? 7.5 : 6.0, 0, Math.PI * 2);
                        Ctx.fillStyle = ActiveH === 'radius' ? '#fff7b2' : '#f0935b';
                        Ctx.fill();
                        Ctx.lineWidth = 2.0;
                        Ctx.strokeStyle = '#14160c';
                        Ctx.stroke();
                        Ctx.font = '700 10px "DM Sans", sans-serif';
                        Ctx.fillStyle = ActiveH === 'radius' ? '#fff7b2' : '#f0935b';
                        Ctx.textAlign = 'center';
                        Ctx.fillText('R', Giz.pRadius[0], Giz.pRadius[1] - 11);
                    }
                    DrawLfArrow(Giz.p0, Giz.pHeight, '#49e67c', ActiveH === 'height', 'H ↕');

                    const CCol = ActiveH === 'center' ? '#fff7b2' : '#eff4cf';
                    const Ds = ActiveH === 'center' ? 9.5 : 8.0;
                    Ctx.beginPath();
                    Ctx.moveTo(Giz.p0[0], Giz.p0[1] - Ds);
                    Ctx.lineTo(Giz.p0[0] + Ds, Giz.p0[1]);
                    Ctx.lineTo(Giz.p0[0], Giz.p0[1] + Ds);
                    Ctx.lineTo(Giz.p0[0] - Ds, Giz.p0[1]);
                    Ctx.closePath();
                    Ctx.fillStyle = CCol;
                    Ctx.fill();
                    Ctx.lineWidth = 2.0;
                    Ctx.strokeStyle = '#14160c';
                    Ctx.stroke();

                    const Lyr = LfCtx.layer;
                    const InfoText = `${Giz.spec.name} · H ${Math.round(Giz.htM)}m · R ${Math.round(Giz.radM)}m · Az ${Math.round(Number(Lyr.azimuthDeg) || 0)}°`;
                    Ctx.font = '500 11px "DM Sans", sans-serif';
                    const Tw = Ctx.measureText(InfoText).width;
                    const Bx = Giz.p0[0] + 15, By = Giz.p0[1] - 26;
                    Ctx.fillStyle = 'rgba(14, 15, 17, 0.90)';
                    Ctx.strokeStyle = ActiveH ? '#fff7b2' : 'rgba(239, 244, 207, 0.38)';
                    Ctx.lineWidth = 1;
                    Ctx.beginPath();
                    Ctx.roundRect(Bx, By, Tw + 14, 21, 999);
                    Ctx.fill();
                    Ctx.stroke();
                    Ctx.fillStyle = '#eff4cf';
                    Ctx.textAlign = 'left';
                    Ctx.textBaseline = 'middle';
                    Ctx.fillText(InfoText, Bx + 7, By + 10.5);
                }
            }
        }

        const SplineCtx = this.getActiveSplineContext();
        if (!SplineCtx)
        {
            Ctx.restore();
            return;
        }

        const { region: Reg, layer: ActiveSpline } = SplineCtx;

        for (const Layer of Reg.stack)
        {
            if (Layer.type !== 'spline' || !Layer.enabled || !Layer.points || Layer.points.length === 0) continue;
            const IsActiveLyr = Layer.id === ActiveSpline.id;

            if (Layer.points.length >= 2)
            {
                const Poly = SampleCatmullRomPolyline(Layer.points, 8);
                Ctx.beginPath();
                let Started = false;
                for (const Pt of Poly)
                {
                    const Wy = Number.isFinite(Pt[2]) ? Pt[2] : this.sampleTerrainSurfaceY(Reg, Pt[0], Pt[1]);
                    const Scr = ProjectWorldToScreen(ViewProj, [Pt[0], Wy + 2.2, Pt[1]], Width, Height);
                    if (!Scr) { Started = false; continue; }
                    if (!Started) { Ctx.moveTo(Scr[0], Scr[1]); Started = true; }
                    else Ctx.lineTo(Scr[0], Scr[1]);
                }
                Ctx.strokeStyle = IsActiveLyr ? '#eff4cf' : 'rgba(126, 200, 255, 0.55)';
                Ctx.lineWidth = IsActiveLyr ? 2.6 : 1.5;
                Ctx.stroke();
            }

            if (!IsActiveLyr) continue;

            for (let I = 0; I < Layer.points.length; ++I)
            {
                const Knot = Layer.points[I];
                const WPos = this.getKnotWorldPos(Reg, Knot);
                const GroundY = this.sampleTerrainSurfaceY(Reg, Knot[0], Knot[1]);
                const ScrKnot = ProjectWorldToScreen(ViewProj, WPos, Width, Height);
                const ScrGround = ProjectWorldToScreen(ViewProj, [Knot[0], GroundY, Knot[1]], Width, Height);
                if (!ScrKnot) continue;

                if (ScrGround && Math.hypot(ScrKnot[0] - ScrGround[0], ScrKnot[1] - ScrGround[1]) > 4)
                {
                    Ctx.save();
                    Ctx.setLineDash([3, 3]);
                    Ctx.strokeStyle = 'rgba(239, 244, 207, 0.45)';
                    Ctx.lineWidth = 1.25;
                    Ctx.beginPath();
                    Ctx.moveTo(ScrGround[0], ScrGround[1]);
                    Ctx.lineTo(ScrKnot[0], ScrKnot[1]);
                    Ctx.stroke();
                    Ctx.beginPath();
                    Ctx.arc(ScrGround[0], ScrGround[1], 3.0, 0, Math.PI * 2);
                    Ctx.fillStyle = 'rgba(239, 244, 207, 0.55)';
                    Ctx.fill();
                    Ctx.restore();
                }

                const IsSelKnot = I === this.selectedKnotIndex;
                const IsHoverKnot = I === this.hoverKnotIndex;
                const R = IsSelKnot ? 7.5 : (IsHoverKnot ? 6.8 : 5.6);

                Ctx.beginPath();
                Ctx.arc(ScrKnot[0], ScrKnot[1], R, 0, Math.PI * 2);
                Ctx.fillStyle = IsSelKnot ? '#eff4cf' : '#16181c';
                Ctx.fill();
                Ctx.lineWidth = 2.0;
                Ctx.strokeStyle = IsSelKnot ? '#14160c' : '#eff4cf';
                Ctx.stroke();

                Ctx.font = '600 9.5px "DM Sans", sans-serif';
                Ctx.fillStyle = IsSelKnot ? '#14160c' : '#eff4cf';
                Ctx.textAlign = 'center';
                Ctx.textBaseline = 'middle';
                Ctx.fillText(String(I + 1), ScrKnot[0], ScrKnot[1] + 0.5);
            }
        }

        const Giz = this._computeGizmoGeometry(SplineCtx, Width, Height);
        if (Giz)
        {
            const ActiveAxis = this.dragState?.kind === 'gizmo-drag' ? this.dragState.axis : this.hoverGizmoAxis;

            const DrawArrow = (From, To, Color, Highlighted, Label) =>
            {
                if (!From || !To) return;
                const Dx = To[0] - From[0], Dy = To[1] - From[1];
                const Len = Math.hypot(Dx, Dy);
                if (Len < 4) return;
                const Ux = Dx / Len, Uy = Dy / Len;
                const Px = -Uy, Py = Ux;

                const Col = Highlighted ? '#fff7b2' : Color;
                Ctx.strokeStyle = Col;
                Ctx.fillStyle = Col;
                Ctx.lineWidth = Highlighted ? 3.6 : 2.6;

                Ctx.beginPath();
                Ctx.moveTo(From[0], From[1]);
                Ctx.lineTo(To[0] - Ux * 10, To[1] - Uy * 10);
                Ctx.stroke();

                Ctx.beginPath();
                Ctx.moveTo(To[0], To[1]);
                Ctx.lineTo(To[0] - Ux * 12 + Px * 5.2, To[1] - Uy * 12 + Py * 5.2);
                Ctx.lineTo(To[0] - Ux * 12 - Px * 5.2, To[1] - Uy * 12 - Py * 5.2);
                Ctx.closePath();
                Ctx.fill();

                if (Label)
                {
                    Ctx.font = '700 10.5px "DM Sans", sans-serif';
                    Ctx.fillStyle = Col;
                    Ctx.textAlign = 'center';
                    Ctx.fillText(Label, To[0] + Ux * 11, To[1] + Uy * 11);
                }
            };

            if (Giz.pxz && Giz.px && Giz.pz)
            {
                const Hx = Giz.p0[0] + (Giz.px[0] - Giz.p0[0]) * 0.28;
                const Hy = Giz.p0[1] + (Giz.px[1] - Giz.p0[1]) * 0.28;
                const Zx = Giz.p0[0] + (Giz.pz[0] - Giz.p0[0]) * 0.28;
                const Zy = Giz.p0[1] + (Giz.pz[1] - Giz.p0[1]) * 0.28;
                Ctx.beginPath();
                Ctx.moveTo(Giz.p0[0], Giz.p0[1]);
                Ctx.lineTo(Hx, Hy);
                Ctx.lineTo(Giz.pxz[0], Giz.pxz[1]);
                Ctx.lineTo(Zx, Zy);
                Ctx.closePath();
                Ctx.fillStyle = ActiveAxis === 'xz' ? 'rgba(255, 247, 178, 0.45)' : 'rgba(232, 194, 122, 0.22)';
                Ctx.strokeStyle = ActiveAxis === 'xz' ? '#fff7b2' : 'rgba(232, 194, 122, 0.78)';
                Ctx.lineWidth = 1.4;
                Ctx.fill();
                Ctx.stroke();
            }

            DrawArrow(Giz.p0, Giz.px, '#ff6464', ActiveAxis === 'x', 'X');
            DrawArrow(Giz.p0, Giz.pz, '#5cb4ff', ActiveAxis === 'z', 'Z');
            if (Giz.pyDn) DrawArrow(Giz.p0, Giz.pyDn, '#3ec46d', ActiveAxis === 'y', '');
            DrawArrow(Giz.p0, Giz.pyUp, '#49e67c', ActiveAxis === 'y', 'Y ↕');

            const KnotElev = Giz.origin[1];
            const ElevText = `Knot #${this.selectedKnotIndex + 1} · Y ${(KnotElev >= 0 ? '+' : '') + KnotElev.toFixed(1)} m`;
            Ctx.font = '500 11px "DM Sans", sans-serif';
            const Tw = Ctx.measureText(ElevText).width;
            const Bx = Giz.p0[0] + 14, By = Giz.p0[1] - 24;
            Ctx.fillStyle = 'rgba(14, 15, 17, 0.88)';
            Ctx.strokeStyle = ActiveAxis === 'y' ? '#49e67c' : 'rgba(239, 244, 207, 0.35)';
            Ctx.lineWidth = 1;
            Ctx.beginPath();
            Ctx.roundRect(Bx, By, Tw + 14, 21, 999);
            Ctx.fill();
            Ctx.stroke();
            Ctx.fillStyle = '#eff4cf';
            Ctx.textAlign = 'left';
            Ctx.textBaseline = 'middle';
            Ctx.fillText(ElevText, Bx + 7, By + 10.5);
        }

        Ctx.restore();
    }
}

function Mix(A, B, T)
{
    return A + (B - A) * T;
}
