/*==========================================================================================================================================
                                                   ROCKFORMATION2VIEWPORT.JS
==========================================================================================================================================*/
// Dual-Mode WebGL2 3D Viewport for RockFormation 2.0 (Composable Pure-SDF Plain Rock Layer Stack):
//   1. `ROCK2_BAKE_FS`: Evaluates the ordered Layer Stack (`d`, `r`, `g`, `b`) into a single `112^3` `RGBA16F`
//      3D texture (`uSdfVol`, single color attachment, zero noise loops -> < 1.5 ms GPU bake & instant HLSL compile).
//   2. `ROCK2_RAYMARCH_FS`: Sculptural Plain-Stone Studio Raymarcher with soft SDF shadows, volumetric 3D SDF AO,
//      studio reference grid, and 4 form-study lenses (Stone Tone Studio, Uniform Clay Maquette, 3D SDF AO, Normals).
//   3. `ROCK2_MESH_VS` / `ROCK2_MESH_FS`: 4^3 Sparse-Brick QEF Dual-Contour Triangle Mesh + Wireframe Overlay.

import { clamp, DEG2RAD } from './Core/SpatialNoise3D.js';
import {
    evalRock2StackSdf,
    pickRock2LayerAtRay,
    pickRock2SculptHitAtRay,
    resolveRock2EffectiveSculptOp,
    packRock2StackGpuBuffers,
    buildRock2EulerMatrix3,
    mulRock2Mat3,
    forwardRock2Point,
    inverseRock2Vector,
    buildRock2SplineArcTable,
    evaluateRock2GeneratorInstances,
    getOrCreateRock2InstanceOverride,
    normalizeSplineKnots,
    isRock2ModifierType,
    isRock2BooleanLayer,
    computeRock2FaultBasis,
    rock2FaultNormalToStrikeDip
} from './RockFormationStackEngine.js';
import { buildRock3DWindVectorField, traceRock3DWindStreamlines, windSpeedColor } from './WindFieldDebug.js';
import { windCompassFromAzimuth } from './WindRegime.js';

const FULLSCREEN_VS = `#version 300 es
precision highp float;
out vec2 vNdc;
void main() {
    vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    vNdc = p;
    gl_Position = vec4(p, 0.0, 1.0);
}
`;

const ROCK2_BAKE_FS = `#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
precision highp sampler3D;

in vec2 vNdc;
out vec4 outSdf; // (d, colR, colG, colB)

uniform sampler2D uLayerTex;
uniform sampler2D uBlockTex;
uniform sampler2D uPlaneTex;
uniform sampler3D uPrevVol;
uniform int uHasPrevVol;
uniform int uLayerStart;
uniform int uLayerCount;
uniform int uForceFirstUnion;
uniform int uBoolMaskOnly;
uniform vec3 uVolMin;
uniform vec3 uVolMax;
uniform float uSliceZNorm;

float sminPoly(float a, float b, float k) {
    if (k <= 1e-5) return min(a, b);
    float h = max(k - abs(a - b), 0.0) / k;
    return min(a, b) - h * h * k * 0.25;
}

float smaxPoly(float a, float b, float k) {
    if (k <= 1e-5) return max(a, b);
    float h = max(k - abs(a - b), 0.0) / k;
    return max(a, b) + h * h * k * 0.25;
}

float chamferMin(float a, float b, float r) {
    float m = min(a, b);
    if (r <= 1e-5) return m;
    return min(m, (a + b - r) * 0.70710678);
}

float chamferSubtract(float a, float b, float r) {
    float m = max(a, -b);
    if (r <= 1e-5) return m;
    return max(m, (a - b + r) * 0.70710678);
}

float evalPlainPrimitive(int bi, vec3 p) {
    vec4 m1 = texelFetch(uBlockTex, ivec2(1, bi), 0);
    int pStart = int(m1.x + 0.5);
    int pCount = int(m1.y + 0.5);
    float kLse = m1.z;
    float baseBevel = m1.w;

    vec4 r0 = texelFetch(uBlockTex, ivec2(2, bi), 0);
    vec4 r1 = texelFetch(uBlockTex, ivec2(3, bi), 0);
    vec4 r2 = texelFetch(uBlockTex, ivec2(4, bi), 0);

    vec3 q = vec3(dot(r0.xyz, p) + r0.w, dot(r1.xyz, p) + r1.w, dot(r2.xyz, p) + r2.w);

    vec4 m9 = texelFetch(uBlockTex, ivec2(9, bi), 0);
    float sharpBase = m9.x;
    float flatBaseCut = m9.y;
    bool hasDeform = m9.z > 0.5;
    float deformPenalty = m9.w;

    float scaleFactor = 1.0;
    if (hasDeform) {
        vec4 d0 = texelFetch(uBlockTex, ivec2(7, bi), 0); // (baseY, refH, taper, pinch)
        vec4 d1 = texelFetch(uBlockTex, ivec2(8, bi), 0); // (twistRad, bendX, bendZ, skewX)
        vec4 d2 = texelFetch(uBlockTex, ivec2(10, bi), 0); // (ringFreq, ringAmp, ringPhase, pinchHeightNorm)

        float h = clamp((q.y - d0.x) / max(0.15, d0.y), -0.25, 1.35);
        float u = h - 0.5;
        float h2 = max(0.0, h);
        float x1 = q.x - d1.y * h2 * h2 * d0.y - d1.w * u * d0.y;
        float z1 = q.z - d1.z * h2 * h2 * d0.y;

        if (abs(d1.x) > 1e-5) {
            float th = d1.x * u;
            float ct = cos(th), st = sin(th);
            float rx = x1 * ct + z1 * st;
            float rz = -x1 * st + z1 * ct;
            x1 = rx;
            z1 = rz;
        }

        float sTap = max(0.16, 1.0 - d0.z * (h - 0.35));
        float pRel = (h - d2.w) / 0.22;
        float sPinch = 1.0 - d0.w * exp(-pRel * pRel);
        float sRing = 1.0;
        if (d2.y > 1e-4 && d2.x > 0.05) {
            float hc = clamp(h, 0.0, 1.0);
            sRing = 1.0 + d2.y * sin(hc * d2.x * 6.2831853 + d2.z);
        }
        float s = clamp(sTap * sPinch * sRing, 0.14, 2.50);
        q.x = x1 / s;
        q.z = z1 / s;
        scaleFactor = min(1.0, s) * deformPenalty;
    }

    float dPoly = 1e9;
    if (pCount > 0) {
        float invKLse = 1.0 / max(1e-4, kLse);
        float dFloor = -1e9;
        float bestPd = -1e9;
        float sumExp = 0.0;

        for (int j = 0; j < 40; j++) {
            if (j >= pCount) break;
            vec4 pl = texelFetch(uPlaneTex, ivec2(0, pStart + j), 0);
            float pd = dot(pl.xyz, q) - pl.w;

            if (sharpBase > 0.5 && pl.y <= -0.92) {
                dFloor = max(dFloor, pd);
            } else if (pd > bestPd) {
                sumExp = bestPd > -1e8 ? sumExp * exp(max(-24.0, (bestPd - pd) * invKLse)) + 1.0 : 1.0;
                bestPd = pd;
            } else {
                sumExp += exp(max(-24.0, (pd - bestPd) * invKLse));
            }
        }

        dPoly = bestPd > -1e8 ? (bestPd + kLse * log(max(1.0, sumExp))) : dFloor;
        if (dFloor > -1e8 && bestPd > -1e8) {
            dPoly = smaxPoly(dPoly, dFloor, baseBevel);
        }
    }

    vec4 m6 = texelFetch(uBlockTex, ivec2(6, bi), 0); // (sqWeight, sqExpH, sqExpV, primOp)
    float sqWeight = m6.x;

    float dSq = 1e9;
    if (sqWeight > 0.001 || pCount == 0) {
        vec4 sq = texelFetch(uBlockTex, ivec2(5, bi), 0); // (sqRx, sqRy, sqRz, sqCy)
        float p1 = 2.0 / max(0.22, m6.y);
        float p2 = 2.0 / max(0.22, m6.z);
        float m12 = p2 / p1;

        float ux = max(1e-5, abs(q.x) / max(0.04, sq.x) + 1e-5);
        float uy = max(1e-5, abs(q.y - sq.w) / max(0.04, sq.y) + 1e-5);
        float uz = max(1e-5, abs(q.z) / max(0.04, sq.z) + 1e-5);

        float A = max(1e-6, pow(ux, p1) + pow(uz, p1));
        float B = max(1e-6, pow(A, m12) + pow(uy, p2));

        if (B < 1e-5) {
            dSq = -min(sq.x, min(sq.y, sq.z)) * 0.85;
        } else {
            float F = pow(B, 1.0 / p2) - 1.0;
            float bTerm = pow(B, 1.0 / p2 - 1.0);
            float aTerm = pow(A, m12 - 1.0);
            float gx = (bTerm * aTerm * pow(ux, p1 - 1.0)) / sq.x;
            float gy = (bTerm * pow(uy, p2 - 1.0)) / sq.y;
            float gz = (bTerm * aTerm * pow(uz, p1 - 1.0)) / sq.z;
            float gradLen = max(1e-4, length(vec3(gx, gy, gz)));
            dSq = (F / gradLen) * 0.92;
        }

        if (flatBaseCut > 0.02) {
            dSq = smaxPoly(dSq, -q.y, baseBevel);
        }
    }

    float dLocal = (pCount == 0) ? dSq : ((sqWeight <= 0.001) ? dPoly : mix(dPoly, dSq, sqWeight));
    return dLocal * scaleFactor;
}

void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    vec3 p = mix(uVolMin, uVolMax, vec3(uv.x, uv.y, uSliceZNorm));

    float dAcc = 1e9;
    vec3 colAcc = vec3(0.58, 0.57, 0.55);
    bool hasBase = false;

    if (uHasPrevVol == 1) {
        vec4 prev = textureLod(uPrevVol, vec3(uv.x, uv.y, uSliceZNorm), 0.0);
        dAcc = prev.x;
        colAcc = prev.yzw;
        hasBase = dAcc < 1e8;
    } else if (uLayerCount <= 0) {
        outSdf = vec4(10.0, 0.58, 0.57, 0.55);
        return;
    }

    for (int idx = 0; idx < 28; idx++) {
        if (idx >= uLayerCount) break;
        int li = uLayerStart + idx;
        vec4 lm0 = texelFetch(uLayerTex, ivec2(0, li), 0); // (bStart, bCount, combineOp, blendRadius)
        vec4 lm1 = texelFetch(uLayerTex, ivec2(1, li), 0); // (colR, colG, colB, intraBlend)

        int bStart = int(lm0.x + 0.5);
        int bCount = int(lm0.y + 0.5);
        int combineOp = int(lm0.z + 0.5);
        if (uForceFirstUnion == 1 && !hasBase) combineOp = 0;
        float blendR = lm0.w;
        vec3 lyrCol = lm1.rgb;
        float intraBlend = lm1.w;

        float dLyr = 1e9;
        float dInst = 1e9;
        bool hasInst = false;
        for (int k = 0; k < 256; k++) {
            if (k >= bCount) break;
            int bi = bStart + k;
            vec4 sph = texelFetch(uBlockTex, ivec2(0, bi), 0);
            float pOp = texelFetch(uBlockTex, ivec2(6, bi), 0).w;
            float lb = length(p - sph.xyz) - sph.w;
            float lbCons = lb > 0.0 ? lb * 0.25 : lb;

            if (pOp > -1.5 && pOp < -0.5) {
                if (hasInst) {
                    dLyr = (dLyr > 1e8) ? dInst : (intraBlend > 1e-4 ? sminPoly(dLyr, dInst, intraBlend) : min(dLyr, dInst));
                }
                hasInst = true;
                if (lbCons > dLyr + intraBlend + 0.25) {
                    dInst = lbCons;
                } else {
                    dInst = evalPlainPrimitive(bi, p);
                }
            } else if (pOp >= 0.0) {
                float subB = pOp;
                if (lbCons > min(dInst, dLyr + intraBlend) + subB + 0.25) continue;
                float dP = evalPlainPrimitive(bi, p);
                dInst = (dInst > 1e8) ? dP : (subB > 1e-4 ? sminPoly(dInst, dP, subB) : min(dInst, dP));
                hasInst = true;
            } else {
                float cutB = max(0.0, -pOp - 2.0);
                if (!hasInst || dInst > dLyr + intraBlend + 0.25 || lbCons > max(0.0, -dInst) + cutB + 0.25) continue;
                float dP = evalPlainPrimitive(bi, p);
                dInst = smaxPoly(dInst, -dP, cutB);
            }
        }
        if (hasInst) {
            dLyr = (dLyr > 1e8) ? dInst : (intraBlend > 1e-4 ? sminPoly(dLyr, dInst, intraBlend) : min(dLyr, dInst));
        }

        if (uBoolMaskOnly == 1) {
            if (!hasBase || dLyr < dAcc) {
                dAcc = dLyr;
                colAcc = vec3(lm0.z, lm0.w, 1.0); // (combineOpCode, isSelectedFlag, 1)
                hasBase = true;
            }
            continue;
        }

        if (!hasBase) {
            if (combineOp == 3 || combineOp == 5) continue;
            dAcc = dLyr;
            colAcc = lyrCol;
            hasBase = true;
            continue;
        }

        if (combineOp == 0) {
            if (dLyr < dAcc) {
                dAcc = dLyr;
                colAcc = lyrCol;
            }
        } else if (combineOp == 1) {
            float w = blendR > 1e-4 ? clamp(0.5 + 0.5 * (dAcc - dLyr) / blendR, 0.0, 1.0) : (dLyr < dAcc ? 1.0 : 0.0);
            dAcc = sminPoly(dAcc, dLyr, blendR);
            colAcc = mix(colAcc, lyrCol, w);
        } else if (combineOp == 2) {
            float w = blendR > 1e-4 ? clamp(0.5 + 0.5 * (dAcc - dLyr) / blendR, 0.0, 1.0) : (dLyr < dAcc ? 1.0 : 0.0);
            dAcc = chamferMin(dAcc, dLyr, blendR);
            colAcc = mix(colAcc, lyrCol, w);
        } else if (combineOp == 3) {
            float prev = dAcc;
            dAcc = smaxPoly(dAcc, -dLyr, blendR);
            float cutW = smoothstep(0.0, max(0.02, blendR + 0.04), dAcc - prev);
            colAcc = mix(colAcc, lyrCol, cutW * 0.65);
        } else if (combineOp == 4) {
            float w = dLyr > dAcc ? 1.0 : 0.0;
            dAcc = smaxPoly(dAcc, dLyr, blendR);
            colAcc = mix(colAcc, lyrCol, w * 0.5);
        } else if (combineOp == 5) {
            float prev = dAcc;
            dAcc = chamferSubtract(dAcc, dLyr, blendR);
            float cutW = smoothstep(0.0, max(0.02, blendR + 0.04), dAcc - prev);
            colAcc = mix(colAcc, lyrCol, cutW * 0.70);
        }
    }

    outSdf = vec4(dAcc, colAcc);
}
`;

const ROCK2_FAULT_MOD_FS = `#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
precision highp sampler3D;

in vec2 vNdc;
out vec4 outSdf;

uniform sampler3D uSrcVol;
uniform sampler2D uModMetaTex;
uniform sampler2D uFaultPlaneTex;
uniform sampler2D uFaultBlockTex;
uniform int uModIndex;
uniform vec3 uVolMin;
uniform vec3 uVolMax;
uniform float uSliceZNorm;

float smaxPoly(float a, float b, float k) {
    if (k <= 1e-5) return max(a, b);
    float h = max(k - abs(a - b), 0.0) / k;
    return max(a, b) + h * h * k * 0.25;
}

vec4 sampleSrcVol(vec3 q) {
    vec3 uvw = (q - uVolMin) / (uVolMax - uVolMin);
    vec3 clamped = clamp(uvw, vec3(0.004), vec3(0.996));
    vec4 v = textureLod(uSrcVol, clamped, 0.0);
    vec3 over = max(vec3(0.0), max(uVolMin - q, q - uVolMax));
    return vec4(v.x + length(over), v.yzw);
}

float hashFault2D01(int ix, int iy, int seedU) {
    uint h = uint(ix) * 374761393u + uint(iy) * 668265263u + uint(seedU) * 1442695041u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    h = h ^ (h >> 16u);
    return float(h) * (1.0 / 4294967296.0);
}

float faultValueNoise2DSigned(float x, float y, int seedU) {
    float fx0 = floor(x);
    float fy0 = floor(y);
    int ix = int(fx0);
    int iy = int(fy0);
    float fx = x - fx0;
    float fy = y - fy0;
    float ux = fx * fx * (3.0 - 2.0 * fx);
    float uy = fy * fy * (3.0 - 2.0 * fy);

    float n00 = hashFault2D01(ix, iy, seedU);
    float n10 = hashFault2D01(ix + 1, iy, seedU);
    float n01 = hashFault2D01(ix, iy + 1, seedU);
    float n11 = hashFault2D01(ix + 1, iy + 1, seedU);

    float nx0 = mix(n00, n10, ux);
    float nx1 = mix(n01, n11, ux);
    return mix(nx0, nx1, uy) * 2.0 - 1.0;
}

float evalFaultRoughness(
    float u, float v, int planeSeed,
    float macroAmp, float macroWave,
    float microAmp, float microFreq,
    int octaves, float rtAniso
) {
    float su = u / rtAniso;
    float sv = v * rtAniso;
    float disp = 0.0;

    if (macroAmp > 1e-5) {
        float invW = 1.0 / max(0.25, macroWave);
        disp += macroAmp * faultValueNoise2DSigned(su * invW, sv * invW, planeSeed);
    }

    if (microAmp > 1e-5) {
        float freq = microFreq;
        float amp = microAmp;
        float qu = su;
        float qv = sv;
        for (int oct = 0; oct < 4; oct++) {
            if (oct >= octaves) break;
            int sOct = planeSeed + (oct + 1) * 7919;
            float n = faultValueNoise2DSigned(qu * freq, qv * freq, sOct);
            float ridged = 1.0 - 2.0 * abs(n);
            disp += amp * (0.55 * n + 0.45 * ridged);
            float ru = qu * 0.80 - qv * 0.60;
            float rv = qu * 0.60 + qv * 0.80;
            qu = ru;
            qv = rv;
            freq *= 2.03;
            amp *= 0.50;
        }
    }
    return disp;
}

float evalFaultPlaneSdf(
    int planeRow, vec3 q,
    float macroAmp, float macroWave,
    float microAmp, float microFreq,
    int octaves, float rtAniso, float roughPenalty
) {
    vec4 pl0 = texelFetch(uFaultPlaneTex, ivec2(0, planeRow), 0); // (ox, oy, oz, offset)
    vec4 pl1 = texelFetch(uFaultPlaneTex, ivec2(1, planeRow), 0); // (nx, ny, nz, seed)
    vec3 r = q - pl0.xyz;
    float nDist = dot(r, pl1.xyz) - pl0.w;
    if (macroAmp <= 1e-5 && microAmp <= 1e-5) return nDist;

    vec4 pl2 = texelFetch(uFaultPlaneTex, ivec2(2, planeRow), 0); // strike
    vec4 pl3 = texelFetch(uFaultPlaneTex, ivec2(3, planeRow), 0); // dip
    float u = dot(r, pl2.xyz);
    float v = dot(r, pl3.xyz);
    int pSeed = int(pl1.w + 0.5);
    float rough = evalFaultRoughness(u, v, pSeed, macroAmp, macroWave, microAmp, microFreq, octaves, rtAniso);
    return (nDist + rough) * roughPenalty;
}

void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    vec3 p = mix(uVolMin, uVolMax, vec3(uv.x, uv.y, uSliceZNorm));

    vec4 m0 = texelFetch(uModMetaTex, ivec2(0, uModIndex), 0); // (pStart, pCount, bStart, bCount)
    vec4 m1 = texelFetch(uModMetaTex, ivec2(1, uModIndex), 0); // (macroAmp, macroWave, microAmp, microFreq)
    vec4 m2 = texelFetch(uModMetaTex, ivec2(2, uModIndex), 0); // (octaves, aniso, roughPenalty, crackGapWidth)
    vec4 m3 = texelFetch(uModMetaTex, ivec2(3, uModIndex), 0); // (lipChamfer, vTaperDepth, tipSharpness, useCustomTone)
    vec4 m4 = texelFetch(uModMetaTex, ivec2(4, uModIndex), 0); // (faceR, faceG, faceB, splitModeCode)

    int pStart = int(m0.x + 0.5);
    int bStart = int(m0.z + 0.5);
    int bCount = int(m0.w + 0.5);

    float macroAmp = m1.x;
    float macroWave = m1.y;
    float microAmp = m1.z;
    float microFreq = m1.w;
    int octaves = int(m2.x + 0.5);
    float rtAniso = sqrt(max(0.20, m2.y));
    float roughPenalty = m2.z;
    float halfGap = 0.5 * m2.w;

    float lipChamfer = m3.x;
    float vTaperDepth = m3.y;
    float tipSharpness = m3.z;
    bool useCustomTone = m3.w > 0.5;
    bool isBlind = vTaperDepth > 1e-3;

    float slipWeight = 1.0;
    if (isBlind) {
        float dBase0 = sampleSrcVol(p).x;
        float depth0 = max(0.0, -dBase0);
        float uSlip = clamp(1.0 - depth0 / (vTaperDepth * 1.35), 0.0, 1.0);
        slipWeight = uSlip * uSlip;
    }

    float bestD = 1e9;
    vec3 bestCol = vec3(0.58, 0.57, 0.55);
    float bestSeam = 0.0;

    for (int bi = 0; bi < 81; bi++) {
        if (bi >= bCount) break;
        int bRow = bStart + bi;
        vec4 br0 = texelFetch(uFaultBlockTex, ivec2(0, bRow), 0);
        vec4 br1 = texelFetch(uFaultBlockTex, ivec2(1, bRow), 0);
        vec4 br2 = texelFetch(uFaultBlockTex, ivec2(2, bRow), 0);
        vec4 bf  = texelFetch(uFaultBlockTex, ivec2(3, bRow), 0);

        vec3 q = vec3(
            dot(br0.xyz, p) + br0.w,
            dot(br1.xyz, p) + br1.w,
            dot(br2.xyz, p) + br2.w
        );
        if (isBlind && slipWeight < 0.9999) {
            q = mix(p, q, slipWeight);
        }

        vec4 srcSample = sampleSrcVol(q);
        float dRock = srcSample.x;
        float dBlk = dRock;
        float seamMask = 0.0;

        float fArr[4];
        fArr[0] = bf.x; fArr[1] = bf.y; fArr[2] = bf.z; fArr[3] = bf.w;

        if (!isBlind) {
            for (int fi = 0; fi < 4; fi++) {
                float fc = fArr[fi];
                if (abs(fc) < 0.5) continue;
                int pIdx = int(abs(fc) + 0.5) - 1;
                float sgn = fc > 0.0 ? 1.0 : -1.0;
                float phi = evalFaultPlaneSdf(pStart + pIdx, q, macroAmp, macroWave, microAmp, microFreq, octaves, rtAniso, roughPenalty);
                float dCut = sgn * phi + halfGap;
                float prev = dBlk;
                dBlk = lipChamfer > 1e-4 ? smaxPoly(dBlk, dCut, lipChamfer) : max(dBlk, dCut);
                if (abs(dCut - dRock) < lipChamfer + 0.08 || dBlk > prev + 1e-4) {
                    seamMask = max(seamMask, clamp(1.0 - abs(dCut) / max(0.06, lipChamfer + 0.06), 0.0, 1.0));
                }
            }
        } else {
            float depth = max(0.0, -dRock);
            float u = depth / vTaperDepth;
            float taper = u < 1.0 ? pow(max(0.0, 1.0 - u), tipSharpness) : 0.0;
            float aEff = max(0.012, halfGap) * taper;
            float rEff = lipChamfer * clamp(1.0 - u, 0.0, 1.0);
            float tipFloor = depth - vTaperDepth;

            for (int fi = 0; fi < 4; fi++) {
                float fc = fArr[fi];
                if (abs(fc) < 0.5) continue;
                int pIdx = int(abs(fc) + 0.5) - 1;
                float sgn = fc > 0.0 ? 1.0 : -1.0;
                float phi = evalFaultPlaneSdf(pStart + pIdx, q, macroAmp, macroWave, microAmp, microFreq, octaves, rtAniso, roughPenalty);
                float dSlot = max(-sgn * phi - aEff, tipFloor);
                float dCut = -dSlot;
                float prev = dBlk;
                dBlk = rEff > 1e-4 ? smaxPoly(dBlk, dCut, rEff) : max(dBlk, dCut);
                if (u < 1.0 && (abs(dCut - dRock) < rEff + 0.06 || dBlk > prev + 1e-4)) {
                    seamMask = max(seamMask, clamp(1.0 - abs(dCut) / max(0.06, rEff + 0.06), 0.0, 1.0));
                }
            }
        }

        if (dBlk < bestD) {
            bestD = dBlk;
            bestCol = srcSample.yzw;
            bestSeam = seamMask;
        }
    }

    if (bestSeam > 1e-3) {
        vec3 targetTone = useCustomTone ? m4.rgb : clamp(bestCol * vec3(0.84, 0.83, 0.82) + vec3(0.04, 0.035, 0.03), 0.0, 1.0);
        bestCol = mix(bestCol, targetTone, bestSeam * (useCustomTone ? 0.88 : 0.65));
    }

    outSdf = vec4(bestD, bestCol);
}
`;

const ROCK2_SCULPT_MOD_FS = `#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
precision highp sampler3D;

in vec2 vNdc;
out vec4 outSdf;

uniform sampler3D uSrcVol;
uniform sampler2D uSculptMetaTex;
uniform sampler2D uSculptDabTex;
uniform int uSculptIndex;
uniform vec3 uVolMin;
uniform vec3 uVolMax;
uniform float uSliceZNorm;

float sminPoly(float a, float b, float k) {
    if (k <= 1e-5) return min(a, b);
    float h = max(k - abs(a - b), 0.0) / k;
    return min(a, b) - h * h * k * 0.25;
}

float smaxPoly(float a, float b, float k) {
    if (k <= 1e-5) return max(a, b);
    float h = max(k - abs(a - b), 0.0) / k;
    return max(a, b) + h * h * k * 0.25;
}

vec4 sampleSrcVol(vec3 q) {
    vec3 uvw = (q - uVolMin) / (uVolMax - uVolMin);
    vec3 clamped = clamp(uvw, vec3(0.004), vec3(0.996));
    vec4 v = textureLod(uSrcVol, clamped, 0.0);
    vec3 over = max(vec3(0.0), max(uVolMin - q, q - uVolMax));
    return vec4(v.x + length(over), v.yzw);
}

void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    vec3 p = mix(uVolMin, uVolMax, vec3(uv.x, uv.y, uSliceZNorm));

    vec4 src0 = sampleSrcVol(p);
    float dAcc = src0.x;
    vec3 colAcc = src0.yzw;

    vec4 meta = texelFetch(uSculptMetaTex, ivec2(0, uSculptIndex), 0);
    int dStart = int(meta.x + 0.5);
    int dCount = int(meta.y + 0.5);

    for (int k = 0; k < 1024; k++) {
        if (k >= dCount) break;
        int row = dStart + k;
        vec4 d0 = texelFetch(uSculptDabTex, ivec2(0, row), 0); // (cx, cy, cz, r)
        vec4 d1 = texelFetch(uSculptDabTex, ivec2(1, row), 0); // (nx, ny, nz, s)
        vec4 d2 = texelFetch(uSculptDabTex, ivec2(2, row), 0); // (tx, tz, opCode, h)
        vec4 d3 = texelFetch(uSculptDabTex, ivec2(3, row), 0); // (colR, colG, colB, useTone)

        float r = d0.w;
        float s = d1.w;
        int op = int(d2.z + 0.5);
        float h = d2.w;
        bool useTone = d3.w > 0.5;

        vec3 v = p - d0.xyz;
        float dist = length(v);
        float blendK = r * (0.14 + 0.48 * (1.0 - h));

        if (op == 0) {
            float sink = -0.18 * r * (1.0 - 0.5 * s);
            if (dist - (r + abs(sink)) > dAcc + blendK) continue;
            vec3 q = v - d1.xyz * sink;
            float vn = dot(q, d1.xyz);
            float tang2 = max(0.0, dot(q, q) - vn * vn);
            float tau = clamp(0.34 + 0.54 * s, 0.34, 0.88);
            float ry = r * tau;
            float dDab = (sqrt(tang2 / (r * r) + (vn * vn) / (ry * ry)) - 1.0) * ry;
            float wCol = blendK > 1e-4 ? clamp(0.5 + 0.5 * (dAcc - dDab) / blendK, 0.0, 1.0) : (dDab < dAcc ? 1.0 : 0.0);
            dAcc = sminPoly(dAcc, dDab, blendK);
            if (useTone && wCol > 1e-3) {
                colAcc = mix(colAcc, d3.rgb, wCol * 0.88);
            }
        } else if (op == 1) {
            float sinkIn = -0.06 * r * s;
            if (dist - (r + abs(sinkIn)) > -dAcc + blendK) continue;
            vec3 q = v - d1.xyz * sinkIn;
            float vn = dot(q, d1.xyz);
            float tang2 = max(0.0, dot(q, q) - vn * vn);
            float tau = clamp(0.74 + 0.26 * s, 0.74, 1.0);
            float ry = r * tau;
            float dDab = (sqrt(tang2 / (r * r) + (vn * vn) / (ry * ry)) - 1.0) * ry;
            float prev = dAcc;
            dAcc = smaxPoly(dAcc, -dDab, blendK);
            if (dAcc > prev + 1e-4) {
                float cutW = smoothstep(0.0, max(0.02, blendK + 0.04), dAcc - prev);
                vec3 tCol = useTone ? d3.rgb : clamp(colAcc * vec3(0.86, 0.85, 0.84) + vec3(0.03), 0.0, 1.0);
                colAcc = mix(colAcc, tCol, cutW * (useTone ? 0.85 : 0.55));
            }
        } else if (op == 6) {
            float rEff = r * (0.72 + 0.36 * s);
            float feather = r * 0.08 * (1.0 - h);
            float dErase = dist - rEff;
            if (dErase > -dAcc + feather) continue;
            dAcc = smaxPoly(dAcc, -dErase, feather);
        } else {
            if (dist >= r) continue;
            float fall = 1.0 - smoothstep(h * 0.58, 1.0, dist / r);
            float w = fall * fall;
            if (w <= 1e-5) continue;

            if (op == 2) {
                float dPlane = dot(v, d1.xyz) + 0.14 * r * s;
                float target = smaxPoly(dAcc, dPlane, 0.04 * r * (1.0 - h));
                dAcc = mix(dAcc, target, clamp(s * 1.15, 0.05, 1.0) * w);
            } else if (op == 3) {
                float stepH = clamp(r * 0.24, 0.04, 0.42);
                float dAvg = (
                    sampleSrcVol(p + vec3(stepH, 0.0, 0.0)).x +
                    sampleSrcVol(p - vec3(stepH, 0.0, 0.0)).x +
                    sampleSrcVol(p + vec3(0.0, stepH, 0.0)).x +
                    sampleSrcVol(p - vec3(0.0, stepH, 0.0)).x +
                    sampleSrcVol(p + vec3(0.0, 0.0, stepH)).x +
                    sampleSrcVol(p - vec3(0.0, 0.0, stepH)).x
                ) / 6.0;
                dAcc = mix(dAcc, dAvg, clamp(s * 0.92, 0.05, 0.95) * w);
            } else if (op == 4) {
                dAcc -= (0.34 * r * s) * w;
            } else if (op == 7) {
                dAcc += (0.44 * r * s) * w;
            } else if (op == 5 || op == 8) {
                vec3 bVec = cross(d1.xyz, vec3(d2.x, 0.0, d2.y));
                float bLen = max(1e-4, length(bVec));
                bVec /= bLen;
                float crossCoord = abs(dot(v, bVec));
                float grooveDepth = 0.36 * r * s * w;
                float vCut = max(0.0, grooveDepth - crossCoord * (0.75 + 1.35 * h));
                float sgn = (op == 8) ? -1.0 : 1.0;
                dAcc += sgn * vCut * exp(-max(0.0, abs(dAcc)) * 2.5 / r);
            }
            if (useTone && w > 1e-3) {
                colAcc = mix(colAcc, d3.rgb, w * s * 0.75);
            }
        }
    }

    outSdf = vec4(dAcc, colAcc);
}
`;

const ROCK2_COMBINE_VOL_FS = `#version 300 es
precision highp float;
precision highp sampler3D;

in vec2 vNdc;
out vec4 outSdf;

uniform sampler3D uPrevVol;
uniform sampler3D uLayerVol;
uniform int uHasPrevVol;
uniform int uCombineOp;
uniform float uBlendRadius;
uniform float uSliceZNorm;

float sminPoly(float a, float b, float k) {
    if (k <= 1e-5) return min(a, b);
    float h = max(k - abs(a - b), 0.0) / k;
    return min(a, b) - h * h * k * 0.25;
}
float smaxPoly(float a, float b, float k) {
    if (k <= 1e-5) return max(a, b);
    float h = max(k - abs(a - b), 0.0) / k;
    return max(a, b) + h * h * k * 0.25;
}
float chamferMin(float a, float b, float r) {
    float m = min(a, b);
    if (r <= 1e-5) return m;
    return min(m, (a + b - r) * 0.70710678);
}
float chamferSubtract(float a, float b, float r) {
    float m = max(a, -b);
    if (r <= 1e-5) return m;
    return max(m, (a - b + r) * 0.70710678);
}

void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    vec3 uvw = vec3(uv.x, uv.y, uSliceZNorm);
    vec4 lyr = textureLod(uLayerVol, uvw, 0.0);
    float dLyr = lyr.x;
    vec3 lyrCol = lyr.yzw;

    if (uHasPrevVol == 0) {
        outSdf = (uCombineOp == 3 || uCombineOp == 5) ? vec4(10.0, 0.58, 0.57, 0.55) : lyr;
        return;
    }

    vec4 prev = textureLod(uPrevVol, uvw, 0.0);
    float dAcc = prev.x;
    vec3 colAcc = prev.yzw;

    if (uCombineOp == 0) {
        if (dLyr < dAcc) { dAcc = dLyr; colAcc = lyrCol; }
    } else if (uCombineOp == 1) {
        float w = uBlendRadius > 1e-4 ? clamp(0.5 + 0.5 * (dAcc - dLyr) / uBlendRadius, 0.0, 1.0) : (dLyr < dAcc ? 1.0 : 0.0);
        dAcc = sminPoly(dAcc, dLyr, uBlendRadius);
        colAcc = mix(colAcc, lyrCol, w);
    } else if (uCombineOp == 2) {
        float w = uBlendRadius > 1e-4 ? clamp(0.5 + 0.5 * (dAcc - dLyr) / uBlendRadius, 0.0, 1.0) : (dLyr < dAcc ? 1.0 : 0.0);
        dAcc = chamferMin(dAcc, dLyr, uBlendRadius);
        colAcc = mix(colAcc, lyrCol, w);
    } else if (uCombineOp == 3) {
        float p0 = dAcc;
        dAcc = smaxPoly(dAcc, -dLyr, uBlendRadius);
        float cutW = smoothstep(0.0, max(0.02, uBlendRadius + 0.04), dAcc - p0);
        colAcc = mix(colAcc, lyrCol, cutW * 0.65);
    } else if (uCombineOp == 4) {
        float w = dLyr > dAcc ? 1.0 : 0.0;
        dAcc = smaxPoly(dAcc, dLyr, uBlendRadius);
        colAcc = mix(colAcc, lyrCol, w * 0.5);
    } else if (uCombineOp == 5) {
        float p0 = dAcc;
        dAcc = chamferSubtract(dAcc, dLyr, uBlendRadius);
        float cutW = smoothstep(0.0, max(0.02, uBlendRadius + 0.04), dAcc - p0);
        colAcc = mix(colAcc, lyrCol, cutW * 0.70);
    }
    outSdf = vec4(dAcc, colAcc);
}
`;

const ROCK2_WEATHERING_MOD_FS = `#version 300 es
precision highp float;
precision highp sampler3D;

in vec2 vNdc;
out vec4 outSdf;

uniform sampler3D uSrcVol;
uniform sampler3D uMacroVol;
uniform sampler2D uWeatheringTex;
uniform int uWeatheringIndex;

uniform vec3 uVolMin;
uniform vec3 uVolMax;
uniform float uSliceZNorm;

uniform float uScaleS;
uniform vec3 uCenter;
uniform vec3 uSpan;
uniform vec3 uDims;
uniform vec3 uSunDir;

float hash31(int ix, int iy, int iz, int salt) {
    uint n = uint(ix) * 1597334677u ^ uint(iy) * 3812015801u ^ uint(iz) * 2798796415u ^ uint(salt) * 198491317u;
    n = (n ^ (n >> 15u)) * 2246822519u;
    n = (n ^ (n >> 13u)) * 3266489917u;
    n = n ^ (n >> 16u);
    return float(n) * 2.3283064365386963e-10;
}

uint hash3u(int ix, int iy, int iz, int salt) {
    uint h = uint(ix) * 374761393u + uint(iy) * 668265263u + uint(iz) * 2147483647u + uint(salt) * 1597334677u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    return h ^ (h >> 16u);
}

float scalarField3D(vec3 p, int salt) {
    vec3 fl = floor(p);
    ivec3 ip = ivec3(fl);
    vec3 f = p - fl;
    vec3 u = f * f * (3.0 - 2.0 * f);

    float n000 = hash31(ip.x,     ip.y,     ip.z,     salt);
    float n100 = hash31(ip.x + 1, ip.y,     ip.z,     salt);
    float n010 = hash31(ip.x,     ip.y + 1, ip.z,     salt);
    float n110 = hash31(ip.x + 1, ip.y + 1, ip.z,     salt);
    float n001 = hash31(ip.x,     ip.y,     ip.z + 1, salt);
    float n101 = hash31(ip.x + 1, ip.y,     ip.z + 1, salt);
    float n011 = hash31(ip.x,     ip.y + 1, ip.z + 1, salt);
    float n111 = hash31(ip.x + 1, ip.y + 1, ip.z + 1, salt);

    float nx00 = mix(n000, n100, u.x);
    float nx10 = mix(n010, n110, u.x);
    float nx01 = mix(n001, n101, u.x);
    float nx11 = mix(n011, n111, u.x);
    return mix(mix(nx00, nx10, u.y), mix(nx01, nx11, u.y), u.z) * 2.0 - 1.0;
}

void vorCorner(ivec3 base, int ox, int oy, int oz, vec3 p, float jitter, int salt,
               inout float min1, inout float min2, inout vec3 c1, inout vec3 c2, inout uint id1) {
    ivec3 c = base + ivec3(ox, oy, oz);
    vec3 j = (vec3(
        hash31(c.x, c.y, c.z, salt + 11),
        hash31(c.x, c.y, c.z, salt + 29),
        hash31(c.x, c.y, c.z, salt + 47)
    ) - 0.5) * jitter;
    vec3 sp = vec3(c) + 0.5 + j;
    vec3 r = sp - p;
    float d2 = dot(r, r);
    if (d2 < min1) {
        min2 = min1; c2 = c1;
        min1 = d2;   c1 = sp;
        id1 = hash3u(c.x, c.y, c.z, salt);
    } else if (d2 < min2) {
        min2 = d2;   c2 = sp;
    }
}

vec3 evalFastCleavage3D(vec3 p, float jitter, int salt) {
    ivec3 base = ivec3(floor(p - 0.5));
    float min1 = 1e9;
    float min2 = 1e9;
    vec3 c1 = vec3(0.0);
    vec3 c2 = vec3(0.0);
    uint id1 = 0u;

    vorCorner(base, 0, 0, 0, p, jitter, salt, min1, min2, c1, c2, id1);
    vorCorner(base, 1, 0, 0, p, jitter, salt, min1, min2, c1, c2, id1);
    vorCorner(base, 0, 1, 0, p, jitter, salt, min1, min2, c1, c2, id1);
    vorCorner(base, 1, 1, 0, p, jitter, salt, min1, min2, c1, c2, id1);
    vorCorner(base, 0, 0, 1, p, jitter, salt, min1, min2, c1, c2, id1);
    vorCorner(base, 1, 0, 1, p, jitter, salt, min1, min2, c1, c2, id1);
    vorCorner(base, 0, 1, 1, p, jitter, salt, min1, min2, c1, c2, id1);
    vorCorner(base, 1, 1, 1, p, jitter, salt, min1, min2, c1, c2, id1);

    float bLen = length(c2 - c1);
    float wallDist = bLen > 1e-5 ? (min2 - min1) / (2.0 * bLen) : 1.0;
    float cellRand = float((id1 >> 8u) & 0xffffu) / 32767.5 - 1.0;
    return vec3(wallDist, cellRand, sqrt(max(0.0, min1)));
}

vec4 evalOrganic90Crazing3D(float u, float v, float w, float spacing, int salt) {
    float L1 = max(0.08, spacing);
    float L2 = L1 * 0.94;

    float invMacro = 1.0 / (L1 * 2.15);
    float invMeso = 1.0 / (L1 * 0.68);
    float invJag = 1.0 / (L1 * 0.24);

    float macroU = L1 * 0.38 * scalarField3D(vec3(u * 0.35, v, w * 0.8) * invMacro, salt + 3);
    float macroV = L2 * 0.36 * scalarField3D(vec3(u * invMacro + 7.3, v * invMacro * 0.35 - 3.1, w * invMacro * 0.8), salt + 19);

    float mesoU = L1 * 0.14 * scalarField3D(vec3(u * 0.26, v, w * 0.8) * invMeso, salt + 29);
    float mesoV = L2 * 0.13 * scalarField3D(vec3(u * invMeso - 4.7, v * invMeso * 0.26 + 5.9, w * invMeso * 0.8), salt + 37);

    float jagU = L1 * 0.048 * (abs(scalarField3D(vec3(u * 0.20, v, w * 0.7) * invJag, salt + 43)) * 2.0 - 1.0);
    float jagV = L2 * 0.046 * (abs(scalarField3D(vec3(u * invJag + 2.1, v * invJag * 0.20, w * invJag * 0.7), salt + 59)) * 2.0 - 1.0);

    float uCoord = (u + macroU + mesoU + jagU) / L1;
    float k1f = floor(uCoord);
    int k1 = int(k1f);
    float fu = uCoord - k1f;
    float tier1Dist = min(fu, 1.0 - fu) * L1;

    float slabPhase = hash31(k1, 17, 53, salt + 41);
    float slabScale = 0.68 + 0.64 * hash31(k1, 89, 13, salt + 67);
    float effL2 = L2 * slabScale;

    float vCoord = (v + macroV + mesoV + jagV) / effL2 + slabPhase;
    float k2f = floor(vCoord);
    int k2 = int(k2f);
    float fv = vCoord - k2f;
    float tier2Dist = min(fv, 1.0 - fv) * effL2;

    float tileRand = hash31(k1, k2, 7, salt + 97);
    if (tileRand > 0.56) {
        float splitPos = 0.28 + 0.44 * hash31(k1, k2, 31, salt + 131);
        float splitTilt = (hash31(k1, k2, 59, salt + 137) - 0.5) * 0.22;
        float tier3Dist = abs(fu - (splitPos + splitTilt * (fv - 0.5))) * L1 * 1.45;
        tier2Dist = min(tier2Dist, tier3Dist);
    }

    float vit1 = scalarField3D(vec3(u * (0.48 / L1), v * (0.62 / L1), w * (0.52 / L1)), salt + 151);
    float vit2 = scalarField3D(vec3(u * (0.68 / L1) + 11.3, v * (0.48 / L1) - 3.8, w * (0.58 / L1)), salt + 173);
    float lipChip = 0.80 + 0.42 * abs(scalarField3D(vec3(u, v, w) * (invJag * 1.1), salt + 199));

    float open1 = smoothstep(-0.18, 0.42, vit1);
    float open2 = smoothstep(-0.10, 0.48, vit2);
    float mod1 = open1 * open1 * 1.38 * lipChip;
    float mod2 = open2 * sqrt(max(0.0, open2)) * 0.66 * lipChip;

    if (mod1 > 0.06 && mod2 > 0.04) {
        float spall = 0.35 * smoothstep(L1 * 0.14, 0.0, max(tier1Dist, tier2Dist));
        mod1 += spall * open1;
        mod2 += spall * open2;
    }
    return vec4(tier1Dist, tier2Dist, mod1, mod2);
}

float sminPoly(float a, float b, float k) {
    if (k <= 1e-6) return min(a, b);
    float h = max(k - abs(a - b), 0.0) / k;
    return min(a, b) - h * h * k * 0.25;
}

float smaxPoly(float a, float b, float k) {
    return -sminPoly(-a, -b, k);
}

float chamferMax(float a, float b, float r) {
    float m = max(a, b);
    if (r <= 1e-6) return m;
    return max(m, (a + b + r) * 0.70710678);
}

float chamferSub(float base, float cut, float r) {
    return chamferMax(base, -cut, r);
}

vec3 calcMacroNormal(vec3 uvw) {
    vec3 e = vec3(1.0 / 112.0, 0.0, 0.0);
    float dx = textureLod(uMacroVol, clamp(uvw + e.xyy, vec3(0.004), vec3(0.996)), 0.0).x
             - textureLod(uMacroVol, clamp(uvw - e.xyy, vec3(0.004), vec3(0.996)), 0.0).x;
    float dy = textureLod(uMacroVol, clamp(uvw + e.yxy, vec3(0.004), vec3(0.996)), 0.0).x
             - textureLod(uMacroVol, clamp(uvw - e.yxy, vec3(0.004), vec3(0.996)), 0.0).x;
    float dz = textureLod(uMacroVol, clamp(uvw + e.yyx, vec3(0.004), vec3(0.996)), 0.0).x
             - textureLod(uMacroVol, clamp(uvw - e.yyx, vec3(0.004), vec3(0.996)), 0.0).x;
    vec3 n = vec3(dx, dy, dz);
    float l = length(n);
    return l > 1e-5 ? (n / l) : vec3(0.0, 1.0, 0.0);
}

void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    vec3 uvw = vec3(uv.x, uv.y, uSliceZNorm);
    vec4 cur = textureLod(uSrcVol, uvw, 0.0);
    float dMacro = textureLod(uMacroVol, uvw, 0.0).x;

    vec4 w0 = texelFetch(uWeatheringTex, ivec2(0, uWeatheringIndex), 0);
    vec4 w1 = texelFetch(uWeatheringTex, ivec2(1, uWeatheringIndex), 0);
    vec4 w2 = texelFetch(uWeatheringTex, ivec2(2, uWeatheringIndex), 0);

    int typeCode = int(w0.x + 0.5);
    float strength = w0.y;
    int salt = int(w2.y + 0.5);

    if (typeCode <= 0 || strength <= 1e-4) {
        outSdf = cur;
        return;
    }

    vec3 p = mix(uVolMin, uVolMax, uvw);
    float S = max(1.5, uScaleS);
    float voxelSize = length(uVolMax - uVolMin) / 112.0;

    // Early out outside active surface weathering shell
    if (dMacro > S * 0.16 || dMacro < -max(S * 0.28, 1.55)) {
        outSdf = cur;
        return;
    }

    vec3 lp = p - uCenter;
    float yFrac = clamp(lp.y / max(0.5, uSpan.y), 0.0, 1.25);
    vec3 N = calcMacroNormal(uvw);

    float d = cur.x;
    vec3 col = cur.yzw;

    // (1) Global 360° Organic Multi-Shell Spheroidal Onion-Skin Exfoliation (Lipschitz-1, pinhole-free, ALL sides + multi-rock!)
    if (typeCode == 1) {
        float exfAct = smoothstep(0.02, 0.92, strength);
        float effS = min(S, 6.2);
        int nShells = clamp(int(w0.z + 0.5), 2, 5);
        float hShell = effS * w0.w * (0.76 + 0.24 * exfAct);
        float spallCov = w1.x;
        float plateCrack = w1.y;
        float undercutMult = w1.z;
        float coreFresh = w1.w;
        float basalHoldMult = w2.x;
        float totalDepth = (float(nShells) + 1.0) * hShell;

        if (exfAct > 0.005 && dMacro > -totalDepth && dMacro < effS * 0.06) {
            float fWarp  = 0.85 / effS;
            float fMacro = 1.55 / effS;
            float fMeso  = 2.65 / effS;

            vec3 warpV = effS * 0.22 * vec3(
                scalarField3D(lp * fWarp + vec3(1.7, -2.3, 0.9), salt + 401),
                scalarField3D(lp * fWarp + vec3(-3.1, 1.4, -2.7), salt + 409),
                scalarField3D(lp * fWarp + vec3(2.9, 3.5, -1.3), salt + 419)
            );
            vec3 pp = lp + warpV;

            float nMacro = scalarField3D(vec3(pp.x * fMacro, pp.y * fMacro * 0.94, pp.z * fMacro), salt + 431);
            float nMeso  = scalarField3D(vec3(pp.x * fMeso + 4.3, pp.y * fMeso * 0.96 - 1.9, pp.z * fMeso + 2.7), salt + 443);

            float basalHold = smoothstep(0.16, 0.0, yFrac) * 0.28 * basalHoldMult;
            float crownBoost = smoothstep(0.25, 0.90, yFrac) * 0.04;
            float peelBase = (0.72 * nMacro + 0.28 * nMeso) * 1.42 + crownBoost - basalHold;
            float peelShift = mix(-0.34, 0.34, clamp((spallCov - 0.25) / 0.90, 0.0, 1.0)) * exfAct;

            float plateWallWorld = 1.0;
            float plateMask = 0.0;
            if (plateCrack > 0.02) {
                float pScale = 1.85 / effS;
                vec3 pw = vec3(
                    0.22 * scalarField3D(lp * (pScale * 0.55), salt + 563),
                    0.20 * scalarField3D(lp * (pScale * 0.55) + vec3(-2.7, 4.1, 0.0), salt + 569),
                    0.22 * scalarField3D(lp * (pScale * 0.55) + vec3(4.8, 0.0, -3.1), salt + 571)
                );
                vec3 plateClv = evalFastCleavage3D(lp * pScale + pw, 0.72, salt + 577);
                plateWallWorld = plateClv.x / pScale;
                plateMask = smoothstep(-0.08, 0.42, scalarField3D(lp * (pScale * 0.45), salt + 587)) * plateCrack;
            }

            float metricScale = effS * 0.26;
            float cutMasks[5];
            float prevCut = -1e9;
            float shFreq = 1.75 / effS;
            for (int k = 0; k < 5; k++) {
                if (k >= nShells) { cutMasks[k] = 1e9; continue; }
                float fk = float(k);
                float tFrac = nShells > 1 ? (fk / float(nShells - 1)) : 0.5;
                float shMeander = 0.28 * scalarField3D(pp * shFreq + vec3(fk * 4.7, -fk * 3.1, fk * 2.9), salt + 503 + k * 19);
                float fanGap = 0.08 + 0.16 * (0.5 + 0.5 * scalarField3D(pp * (1.35 / effS) + vec3(-fk * 3.7, fk * 2.1, 0.0), salt + 541 + k * 11));
                float baseThresh = -0.44 + tFrac * (0.86 + 0.08 * exfAct);

                float rawCut = (peelBase + peelShift + shMeander + baseThresh) * metricScale;
                if (k > 0) rawCut = max(prevCut + fanGap * metricScale * 0.28, rawCut);
                cutMasks[k] = rawCut;
                prevCut = rawCut;
            }

            float dOnion = dMacro + float(nShells) * hShell;
            float exposedTier = 1.0;
            float undercutDark = 0.0;
            float lipHalo = 0.0;
            float plateDark = 0.0;
            float overhangSlope = 0.38 * undercutMult;

            for (int k = 0; k < 5; k++) {
                if (k >= nShells) break;
                float surfOff = float(nShells - 1 - k) * hShell;
                float dSurf = dMacro + surfOff;
                float cutM = cutMasks[k];

                float shearT = clamp(-dSurf / max(hShell, 1e-4), 0.0, 1.15);
                float cutOverhang = cutM + overhangSlope * hShell * (shearT * shearT);
                float dSlab = smaxPoly(dSurf, cutOverhang, hShell * 0.14);

                float localPlateDark = 0.0;
                if (plateMask > 0.02 && cutM < effS * 0.04) {
                    float rimFocus = smoothstep(-effS * 0.38, 0.0, cutM) * plateMask * (0.45 + 0.25 * (float(k) / max(1.0, float(nShells - 1))));
                    float plateAp = max(hShell * 0.16 * rimFocus, voxelSize * 0.32 * rimFocus);
                    if (plateAp > 0.002) {
                        float cutPlate = max(plateWallWorld - plateAp, (-dSurf) - hShell * 0.85);
                        float prevSlab = dSlab;
                        dSlab = chamferSub(dSlab, cutPlate, plateAp * 0.38);
                        if (dSlab > prevSlab + 0.0005) {
                            localPlateDark = smoothstep(plateAp * 2.2, 0.0, max(0.0, plateWallWorld - plateAp));
                        }
                    }
                }

                float inBasalCrease = smoothstep(hShell * 0.95, 0.0, abs(cutM))
                                    * smoothstep(hShell * 0.68, 0.0, abs(dSurf + hShell * 0.88));
                float onLipFace = smoothstep(hShell * 0.26, 0.0, abs(cutOverhang - dSlab))
                                * smoothstep(0.32, 0.95, shearT)
                                * smoothstep(hShell * 1.15, 0.0, abs(dSurf + hShell * 0.65));
                float localSeamDark = clamp(max(inBasalCrease * 0.92, onLipFace * 0.68) * (0.40 + 0.60 * clamp(undercutMult, 0.0, 1.5)), 0.0, 1.0);

                float onLip = smoothstep(hShell * 1.15, 0.0, abs(cutM)) * smoothstep(hShell * 0.45, -hShell * 0.35, dSurf);
                float blend = smoothstep(0.016, -0.016, dSlab - dOnion);
                if (dSlab < dOnion) dOnion = dSlab;
                float tFresh = float(nShells - 1 - k) / max(1.0, float(nShells));
                exposedTier = mix(exposedTier, tFresh, blend);
                undercutDark = max(undercutDark, inBasalCrease * 0.88 + localSeamDark * blend);
                plateDark = max(plateDark, localPlateDark * blend);
                lipHalo = max(lipHalo, onLip * blend);
            }

            float priorCarve = max(0.0, d - dMacro);
            d = dOnion + priorCarve;

            if (coreFresh > 0.01 || undercutDark > 0.01 || plateDark > 0.01) {
                float cf = coreFresh * exfAct;
                float microMineral = 0.036 * scalarField3D(lp * (11.5 / effS), salt + 701);
                float outerMask = (1.0 - exposedTier) * cf;
                float innerMask = exposedTier * cf;
                vec3 nextCol = col * (1.0 - vec3(0.16, 0.19, 0.24) * outerMask)
                             + vec3(0.12, 0.10, 0.07) * innerMask
                             - vec3(0.01, 0.025, 0.045) * outerMask
                             + vec3(0.048, 0.016, -0.018) * (lipHalo * cf)
                             + vec3(microMineral, microMineral * 0.92, microMineral * 0.85);
                float creaseDk = clamp(max(undercutDark * 0.62, plateDark * 0.56), 0.0, 0.72);
                if (creaseDk > 0.01) {
                    nextCol *= (1.0 - creaseDk);
                }
                col = clamp(nextCol, vec3(0.03), vec3(0.96, 0.94, 0.90));
            }
        }
    }

    // (2) Organic Domain-Warped 3D Voronoi Stress Cracks & Dendritic Splinters
    else if (typeCode == 2) {
        float crackScale = w0.z;
        float skinDepth = w0.w;
        float apScale = w1.x;
        float warpAmt = w1.y;
        float splinter = w1.z;
        float dirBias = w1.w;
        float grikeRound = w2.x;
        float thermalNorm = max(0.2, w2.w);

        float ndots = max(0.0, dot(N, uSunDir));
        float sunGate = clamp(pow(ndots, 1.25) + 0.14, 0.0, 1.0);
        float insol = mix(1.0, sunGate, dirBias) * thermalNorm;
        float tipDepth = skinDepth * clamp(0.35 + 0.65 * insol, 0.20, 1.40);

        if (dMacro > -(tipDepth + skinDepth * 0.55) && dMacro < S * 0.045) {
            float vTaper = max(0.0, 1.0 + min(0.0, d) / max(0.05, tipDepth));
            float vorScale = (1.35 / S) * 4.0 * crackScale;
            vec3 vp = vec3(lp.x, lp.y * 0.86, lp.z) * vorScale;

            vec3 w0v = warpAmt * vec3(
                0.38 * scalarField3D(vp * 0.55, salt + 311) + 0.12 * (abs(scalarField3D(vp * 2.15, salt + 317)) * 2.0 - 1.0),
                0.36 * scalarField3D(vp * 0.55 + vec3(5.2, -2.8, 0.0), salt + 331) + 0.12 * (abs(scalarField3D(vp * 2.15 + vec3(-3.4, 0.0, 0.0), salt + 337)) * 2.0 - 1.0),
                0.38 * scalarField3D(vp * 0.55 + vec3(-4.1, 6.3, 0.0), salt + 347) + 0.12 * (abs(scalarField3D(vp * 2.15 + vec3(0.0, 4.1, 0.0), salt + 353)) * 2.0 - 1.0)
            );
            vec3 clv = evalFastCleavage3D(vp + w0v, 0.78, salt + 307);
            float worldWallDist = clv.x / vorScale;

            float vorVit = scalarField3D(vp * 0.72 + vec3(-7.1, 3.9, 0.0), salt + 367);
            float openVor = 0.28 + 0.72 * smoothstep(-0.46, 0.34, vorVit);
            float vorBridge = openVor * sqrt(max(0.0, openVor)) * (0.86 + 0.42 * abs(scalarField3D(vp * 2.7, salt + 379)));

            float gFlare = 1.0 + 1.25 * grikeRound * smoothstep(-S * 0.05, 0.0, d);
            float rawAp = (0.015 + 0.036 * strength) * apScale * (0.55 + 0.45 * insol) * (S / 6.0) * vorBridge * gFlare;
            float surfHalfAp = max(rawAp, voxelSize * 0.46 * min(1.0, strength) * vorBridge);
            float prevD = d;

            if (surfHalfAp > 0.0012 && vTaper > 0.001) {
                float halfAp = surfHalfAp * vTaper;
                float cutVor = max(worldWallDist - halfAp, (-dMacro) - tipDepth);
                d = grikeRound > 0.15
                    ? smaxPoly(d, -cutVor, halfAp * (0.45 + 1.45 * grikeRound))
                    : chamferSub(d, cutVor, halfAp * 0.36);
            }

            if (splinter > 0.02 && vTaper > 0.001) {
                float nearPrimary = smoothstep(0.44, 0.02, clv.x) * smoothstep(0.10, 0.58, vorBridge);
                if (nearPrimary > 0.04) {
                    float subScale = 2.35;
                    vec3 subClv = evalFastCleavage3D((vp + w0v * 1.25) * subScale, 0.78, salt + 389);
                    float subWallWorld = subClv.x / (vorScale * subScale);
                    float subHalfAp = max((0.005 + 0.015 * strength) * splinter * apScale * nearPrimary * vTaper * (S / 6.0),
                                          voxelSize * 0.34 * splinter * nearPrimary * vTaper);
                    if (subHalfAp > 0.0010) {
                        float cutSub = max(subWallWorld - subHalfAp, (-dMacro) - tipDepth * 0.58);
                        d = chamferSub(d, cutSub, subHalfAp * 0.34);
                    }
                }
            }

            if (d > prevD + 0.0006) {
                float grooveMask = clamp((d - prevD) / max(0.015, surfHalfAp * 1.1), 0.0, 1.0);
                col = mix(col, col * vec3(0.42, 0.40, 0.38) + vec3(0.04, 0.03, 0.02), grooveMask * 0.85);
            }
        }
    }

    // (3) Hierarchical 90° T-Junction Thermal Crazing Cracks
    else if (typeCode == 3) {
        float spacing = max(0.18, w0.z);
        float skinDepth = w0.w;
        float apScale = w1.x;
        float dirBias = w1.y;
        float tier2W = w1.z;
        float grikeRound = w1.w;
        float angleRad = w2.x;
        float thermalNorm = max(0.2, w2.w);

        float ndots = max(0.0, dot(N, uSunDir));
        float sunGate = clamp(pow(ndots, 1.25) + 0.14, 0.0, 1.0);
        float insol = mix(1.0, sunGate, dirBias) * thermalNorm;
        float tipDepth = skinDepth * clamp(0.32 + 0.68 * insol, 0.18, 1.40);

        if (insol > 0.02 && dMacro > -(tipDepth + skinDepth * 0.55) && dMacro < S * 0.045) {
            vec3 aN = abs(N);
            vec3 uvwCoord;
            if (aN.y >= aN.x && aN.y >= aN.z)      uvwCoord = vec3(lp.x, lp.z, lp.y);
            else if (aN.x >= aN.z)                  uvwCoord = vec3(lp.z, lp.y, lp.x);
            else                                    uvwCoord = vec3(lp.x, lp.y, lp.z);

            float ca = cos(angleRad), sa = sin(angleRad);
            float u = uvwCoord.x * ca - uvwCoord.y * sa;
            float v = uvwCoord.x * sa + uvwCoord.y * ca;

            vec4 c90 = evalOrganic90Crazing3D(u, v, uvwCoord.z, spacing, salt + 211);
            float vTaper = max(0.0, 1.0 + min(0.0, d) / max(0.05, tipDepth));
            float gFlare = 1.0 + 1.25 * grikeRound * smoothstep(-S * 0.05, 0.0, d);
            float rawAp = spacing * 0.072 * strength * apScale * insol * gFlare;
            float surfHalfAp = max(rawAp, voxelSize * 0.44 * min(1.0, strength));
            float prevD = d;

            if (surfHalfAp > 0.0014 && vTaper > 0.001) {
                float ap1 = surfHalfAp * c90.z * vTaper;
                float ap2 = surfHalfAp * c90.w * tier2W * vTaper;
                float cut1 = c90.x - ap1;
                float cut2 = tier2W > 0.01 ? (c90.y * 1.12 - ap2) : 1e6;
                float cutOrganic = min(cut1, cut2);
                float effAp = max(ap1, ap2);
                float cut90 = max(cutOrganic, (-dMacro) - tipDepth);
                d = grikeRound > 0.15
                    ? smaxPoly(d, -cut90, effAp * (0.42 + 1.45 * grikeRound))
                    : chamferSub(d, cut90, effAp * 0.35);
            }

            if (d > prevD + 0.0006) {
                float grooveMask = clamp((d - prevD) / max(0.014, surfHalfAp * 1.15), 0.0, 1.0);
                col = mix(col, col * vec3(0.46, 0.42, 0.38) + vec3(0.03, 0.02, 0.01), grooveMask * 0.82);
            }
        }
    }

    // (4) Basic Rock Weathering: Sedimentary Strata Ledges, Crag Relief, Grain & Rind Patina
    else if (typeCode == 4) {
        float strataStr = w0.z;
        float strataFreq = w0.w;
        float cragRough = w1.x;
        float microGrain = w1.y;
        float edgeSoften = w1.z;
        float tiltRad = w1.w;
        float patinaStr = w2.x;

        float band = S * 0.14;
        if (abs(dMacro) < band) {
            float env = smoothstep(band, 0.0, abs(dMacro));
            float ct = cos(tiltRad), st = sin(tiltRad);
            float bedCoord = (lp.y * ct + lp.x * st) * (strataFreq / S)
                           + 0.48 * scalarField3D(vec3(lp.x * (1.6 / S), lp.y * (2.2 / S), lp.z * (1.6 / S)), salt + 149);
            float strataWave = sin(bedCoord * 6.2831853) * 0.68 + sin(bedCoord * 12.5663706 + 0.7) * 0.32;
            float strataDisp = S * 0.022 * strataStr * strataWave * (1.0 - 0.55 * abs(N.y));

            float cragN = abs(scalarField3D(lp * (2.2 / S), salt + 113)) * 2.0 - 1.0;
            float cragDisp = S * 0.020 * cragRough * cragN;
            float grainN = scalarField3D(lp * (5.6 / S), salt + 127);
            float grainDisp = S * 0.0085 * microGrain * grainN;
            float softInward = S * 0.014 * edgeSoften * max(0.0, 0.5 + 0.5 * cragN);

            d += (strataDisp + cragDisp + grainDisp + softInward) * strength * env;

            if (patinaStr > 0.01) {
                float pW = clamp(patinaStr * strength * env, 0.0, 0.90);
                float bandTint = 0.5 + 0.5 * strataWave;
                float upWeath = smoothstep(-0.15, 0.75, N.y);
                float ironN = 0.5 + 0.5 * scalarField3D(vec3(lp.x * (2.8 / S), lp.y * (2.0 / S), lp.z * (2.8 / S)), salt + 173);
                vec3 patCol = clamp(
                    col * (vec3(0.86, 0.84, 0.82) + vec3(0.24, 0.20, 0.14) * bandTint)
                    + vec3(0.06, 0.02, -0.04) * ironN
                    - vec3(0.06, 0.04, 0.05) * upWeath,
                    vec3(0.04), vec3(0.96)
                );
                col = mix(col, patCol, pW * 0.72);
            }
        }
    }

    // (5) Chemical Dissolution: Basal Groundwater Undercut Notch, Acid Rounding & Solute Pitting
    else if (typeCode == 5) {
        float notchDepth = w0.z;
        float notchHeight = w0.w;
        float cornerRound = w1.x;
        float solPit = w1.y;
        float stainStr = w1.z;

        if (dMacro > -S * 0.14 && dMacro < S * 0.05) {
            float env = smoothstep(S * 0.05, -S * 0.02, dMacro) * smoothstep(-S * 0.14, -S * 0.02, dMacro);
            float stain = 0.0;

            if (notchDepth > 0.01 && yFrac < notchHeight * 2.8) {
                float yRel = (yFrac - notchHeight) / max(0.035, notchHeight * 0.72);
                float notchBell = exp(-yRel * yRel);
                float bedMod = 0.76 + 0.24 * sin(lp.y * (11.0 / S) + 1.1 * scalarField3D(lp * (1.5 / S), salt + 701));
                float sideGate = smoothstep(0.85, 0.15, abs(N.y));
                d += S * 0.068 * notchDepth * strength * notchBell * bedMod * sideGate;
                stain = max(stain, clamp(notchBell * notchDepth * strength, 0.0, 1.0));
            }

            if (cornerRound > 0.01 || solPit > 0.01) {
                float pitN = scalarField3D(lp * (4.2 / S), salt + 713);
                float pitCup = smoothstep(0.05, 0.72, pitN) * solPit;
                d += S * (0.018 * cornerRound * (0.45 + 0.55 * max(0.0, N.y)) + 0.016 * pitCup) * strength * env;
                stain = max(stain, pitCup * 0.65 * strength);
            }

            if (stainStr > 0.01 && stain > 0.01) {
                float sW = clamp(stain * stainStr * 0.78, 0.0, 0.88);
                vec3 stainCol = clamp(col * vec3(0.78, 0.64, 0.48) + vec3(0.16, 0.06, 0.01), vec3(0.0), vec3(0.95));
                col = mix(col, stainCol, sW);
            }
        }
    }

    // (6) Pure-SDF Clustered 2-Tier Honeycomb Tafoni Caves
    else if (typeCode == 6) {
        float cavScale = w0.z;
        float cavDepth = w0.w;
        float shelterBias = w1.x;
        float hMin = w1.y;
        float hMax = w1.z;
        float tier2W = w1.w;
        float ribThick = w2.x;
        float stainStr = w2.w;

        if (dMacro > -S * 0.095 * cavDepth && dMacro < S * 0.045) {
            float shelterGate = mix(1.0, smoothstep(0.65, -0.05, N.y), shelterBias);
            float heightZone = smoothstep(hMin - 0.04, hMin + 0.06, yFrac)
                             * smoothstep(hMax + 0.08, hMax - 0.14, yFrac);
            float patchN = scalarField3D(vec3(lp.x * (1.15 / S), lp.y * (1.55 / S), lp.z * (1.15 / S)), salt + 719);
            float colonyGate = smoothstep(-0.22 + (1.0 - min(1.0, strength)) * 0.34, 0.30, patchN) * shelterGate * heightZone;

            if (colonyGate > 0.02) {
                float chemStain = 0.0;
                float ts1 = (4.8 / S) * cavScale;
                float twx = 0.20 * scalarField3D(lp * (ts1 * 0.5), salt + 727);
                float twz = 0.20 * scalarField3D(lp * (ts1 * 0.5) + vec3(3.9, -2.4, 0.0), salt + 731);
                vec3 tc1 = evalFastCleavage3D(vec3(lp.x * ts1 + twx, lp.y * ts1 * 1.38, lp.z * ts1 + twz), 0.58, salt + 733);

                float cellAct1 = 0.72 + 0.28 * (0.5 + 0.5 * tc1.y);
                float rPit1 = (0.43 * (0.62 + 0.38 * min(1.0, strength)) * cellAct1 * (0.55 + 0.45 * colonyGate)) / ts1;
                float tRib1 = (0.105 * ribThick) / ts1;
                float maxDepth1 = S * (0.022 + 0.032 * min(1.2, strength)) * cavDepth * colonyGate * cellAct1;

                float dBowl1 = smaxPoly(smaxPoly((tc1.z / ts1) - rPit1, tRib1 - (tc1.x / ts1), 0.055), (-dMacro) - maxDepth1, 0.055);
                float prevD = d;
                d = smaxPoly(d, -dBowl1, 0.045 + 0.024 * min(1.0, strength));
                if (d > prevD + 0.0015) chemStain = max(chemStain, clamp((d - prevD) * 14.0, 0.0, 0.92));

                if (tier2W > 0.02) {
                    float ts2 = (9.0 / S) * cavScale;
                    vec3 tc2 = evalFastCleavage3D(vec3(lp.x * ts2 - twz, lp.y * ts2 * 1.32, lp.z * ts2 + twx), 0.58, salt + 751);
                    float cellAct2 = smoothstep(-0.30, 0.25, tc2.y) * tier2W;
                    if (cellAct2 > 0.02) {
                        float rPit2 = (0.40 * (0.55 + 0.45 * min(1.0, strength)) * cellAct2 * colonyGate) / ts2;
                        float tRib2 = (0.105 * ribThick) / ts2;
                        float maxDepth2 = S * (0.011 + 0.017 * min(1.2, strength)) * cavDepth * colonyGate * cellAct2;
                        float dBowl2 = smaxPoly(smaxPoly((tc2.z / ts2) - rPit2, tRib2 - (tc2.x / ts2), 0.032), (-dMacro) - maxDepth2, 0.032);
                        float prevD2 = d;
                        d = smaxPoly(d, -dBowl2, 0.026 + 0.014 * min(1.0, strength));
                        if (d > prevD2 + 0.001) chemStain = max(chemStain, clamp((d - prevD2) * 18.0, 0.0, 0.85));
                    }
                }

                if (stainStr > 0.01 && chemStain > 0.01) {
                    float sW = clamp(chemStain * stainStr * 0.78, 0.0, 0.85);
                    col = mix(col, col * vec3(0.55, 0.46, 0.36) + vec3(0.14, 0.06, 0.02), sW);
                }
            }
        }
    }

    // (7) Pure-SDF Rainwater Rillenkarren Vertical Solution Flutes & Summit Gnamma Pans
    else if (typeCode == 7) {
        float fluteFreq = w0.z;
        float fluteDepth = w0.w;
        float rainBias = w1.x;
        float gnamma = w1.y;
        float crestSharp = w1.z;
        float hMin = w1.w;
        float stainStr = w2.x;

        if (dMacro > -S * 0.090 * fluteDepth && dMacro < S * 0.045) {
            float rainGate = mix(1.0, smoothstep(-0.12, 0.38, N.y), rainBias)
                           * smoothstep(hMin - 0.05, hMin + 0.16, yFrac);
            float stain = 0.0;
            float crestMask = 0.0;

            if (rainGate > 0.01) {
                float kw = S * 0.018;
                float kx = lp.x + kw * scalarField3D(vec3(lp.x * (1.6 / S), lp.y * (0.40 / S), lp.z * (1.6 / S)), salt + 769);
                float kz = lp.z + kw * scalarField3D(vec3(lp.x * (1.6 / S) + 4.7, lp.y * (0.40 / S) - 2.3, lp.z * (1.6 / S)), salt + 773);

                float fk1 = (10.2 / S) * fluteFreq;
                float fk2 = (21.5 / S) * fluteFreq;
                float u1 = pow(smoothstep(0.02, 0.66, abs(scalarField3D(vec3(kx * fk1, lp.y * fk1 * 0.05, kz * fk1), salt + 787))), 1.0 / max(0.35, crestSharp));
                float u2 = smoothstep(0.02, 0.66, abs(scalarField3D(vec3(kx * fk2 + 2.9, lp.y * fk2 * 0.05, kz * fk2 - 1.7), salt + 797)));

                float depthFade = smoothstep(-S * 0.075 * fluteDepth, 0.0, dMacro);
                d += S * (0.034 * u1 + 0.014 * u2) * fluteDepth * strength * rainGate * depthFade;
                crestMask = (1.0 - u1) * rainGate * min(1.0, strength);
                stain = max(stain, u1 * rainGate * min(1.0, strength) * 0.65);
            }

            if (gnamma > 0.02) {
                float benchGate = smoothstep(0.72, 0.94, N.y) * smoothstep(hMin + 0.08, hMin + 0.28, yFrac);
                if (benchGate > 0.01) {
                    float gs = (3.8 / S) * fluteFreq;
                    vec3 gc = evalFastCleavage3D(vec3(lp.x * gs, lp.y * gs * 0.35, lp.z * gs), 0.58, salt + 809);
                    float rPan = (0.38 * (0.60 + 0.40 * min(1.0, strength)) * benchGate * gnamma) / gs;
                    float panMaxD = S * 0.025 * fluteDepth * strength * gnamma * benchGate;
                    float dPan = smaxPoly(smaxPoly((gc.z / gs) - rPan, (0.11 / gs) - (gc.x / gs), 0.04), (-dMacro) - panMaxD, 0.035);
                    d = smaxPoly(d, -dPan, 0.032);
                    if (-dPan > -0.01) stain = max(stain, 0.70 * gnamma * benchGate);
                }
            }

            if (stainStr > 0.01 || crestMask > 0.02) {
                float sW = clamp(stain * stainStr * 0.62, 0.0, 0.72);
                col = mix(col, col * vec3(0.64, 0.66, 0.68), sW);
                if (crestMask > 0.02) {
                    col = mix(col, clamp(col + vec3(0.14, 0.14, 0.13), vec3(0.0), vec3(0.98)), clamp(crestMask * 0.28, 0.0, 0.35));
                }
            }
        }
    }

    outSdf = vec4(d, col);
}
`;

const ROCK2_RAYMARCH_FS = `#version 300 es
precision highp float;
precision highp sampler3D;

in vec2 vNdc;
out vec4 outColor;

uniform sampler3D uSdfVol;
uniform sampler3D uBoolVol;
uniform sampler3D uSimVol;
uniform int uShowBoolGhosts;
uniform int uHasSimVol;
uniform int uHasSimChanges;
uniform int uSimHydraulicMode;
uniform vec3 uVolMin;
uniform vec3 uVolMax;
uniform vec3 uSimMin;
uniform vec3 uSimMax;
uniform vec3 uSimDims;
uniform float uSimVoxelSize;
uniform vec2 uWindDebugDir;

uniform vec3 uCamPos;
uniform vec3 uCamFwd;
uniform vec3 uCamRight;
uniform vec3 uCamUp;
uniform mat4 uViewProj;
uniform vec2 uResolution;
uniform vec3 uSunDir;
uniform float uExposure;
uniform int uLens;

vec3 acesk(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

vec2 intersectAabb(vec3 ro, vec3 rd, vec3 bmin, vec3 bmax) {
    vec3 invD = 1.0 / rd;
    vec3 t0s = (bmin - ro) * invD;
    vec3 t1s = (bmax - ro) * invD;
    vec3 tsmaller = min(t0s, t1s);
    vec3 tbigger  = max(t0s, t1s);
    float tmin = max(max(tsmaller.x, tsmaller.y), tsmaller.z);
    float tmax = min(min(tbigger.x, tbigger.y), tbigger.z);
    return vec2(max(0.0, tmin), tmax);
}

vec4 sampleVol(vec3 p) {
    vec3 uvw = (p - uVolMin) / (uVolMax - uVolMin);
    vec3 clamped = clamp(uvw, vec3(0.004), vec3(0.996));
    vec4 v = textureLod(uSdfVol, clamped, 0.0);
    vec3 over = max(vec3(0.0), max(uVolMin - p, p - uVolMax));
    return vec4(v.x + length(over), v.yzw);
}

vec4 sampleSimVol(vec3 p) {
    if (uHasSimVol == 0) return vec4(1e4, 0.0, 0.0, 0.5);
    vec3 gridFrac = (p - uSimMin) / max(vec3(1e-5), uSimMax - uSimMin);
    vec3 uvw = (clamp(gridFrac, vec3(0.0), vec3(1.0)) * (uSimDims - 1.0) + 0.5) / uSimDims;
    vec4 sv = textureLod(uSimVol, uvw, 0.0);
    vec3 over = max(vec3(0.0), max(uSimMin - p, p - uSimMax));
    float overLen = length(over);
    float fade = 1.0 - smoothstep(0.0, max(0.18, uSimVoxelSize * 2.0), overLen);
    return vec4(sv.x + overLen, sv.y * fade, sv.z, sv.w);
}

float evalD(vec3 p) {
    float dMacro = sampleVol(p).x;
    if (uHasSimChanges == 0) return dMacro;
    // Additive Pure-SDF displacement (d_highres + delta_sim) preserves 100% of
    // crisp 128^3 fractures, strata & angular clasts with C1 continuity (zero banding)!
    return dMacro + sampleSimVol(p).y;
}

vec3 evalWindSpeedRamp(float t) {
    float x = clamp(t, 0.0, 1.0);
    vec3 c0 = vec3(0.239, 0.482, 0.992); // sheltered blue
    vec3 c1 = vec3(0.396, 0.902, 0.698); // moderate mint
    vec3 c2 = vec3(1.000, 0.820, 0.400); // brisk saltation amber
    vec3 c3 = vec3(1.000, 0.478, 0.420); // accelerated crest coral
    if (x < 0.45) return mix(c0, c1, x / 0.45);
    if (x < 0.75) return mix(c1, c2, (x - 0.45) / 0.30);
    return mix(c2, c3, (x - 0.75) / 0.25);
}

vec3 evalHydraulicDischargeRamp(float t) {
    float x = clamp(t, 0.0, 1.0);
    vec3 c0 = vec3(0.180, 0.210, 0.270); // dry rock
    vec3 c1 = vec3(0.140, 0.480, 0.740); // damp sheetflow
    vec3 c2 = vec3(0.220, 0.790, 0.980); // active rill runoff
    vec3 c3 = vec3(0.840, 0.970, 1.000); // concentrated gully chute
    if (x < 0.35) return mix(c0, c1, x / 0.35);
    if (x < 0.75) return mix(c1, c2, (x - 0.35) / 0.40);
    return mix(c2, c3, (x - 0.75) / 0.25);
}

vec3 shadeSimDebugLens(int lens, vec3 p, vec3 n, float ao, vec4 simData) {
    float hemi = 0.58 + 0.42 * clamp(dot(n, uSunDir) * 0.65 + 0.35, 0.0, 1.0);
    float h = max(0.05, uSimVoxelSize);
    if (lens == 4) {
        // Wind Erosion (+delta = carved rock) vs Lee Deposition (-delta = deposited sand)
        float delta = simData.y;
        vec3 neutral = vec3(0.16, 0.19, 0.24);
        vec3 c = neutral;
        if (delta > 0.0015) {
            float u = clamp(delta / (h * 2.6), 0.0, 1.0);
            vec3 warm1 = vec3(0.96, 0.62, 0.14);
            vec3 warm2 = vec3(0.95, 0.24, 0.20);
            vec3 warm3 = vec3(1.00, 0.94, 0.62);
            c = (u < 0.55) ? mix(neutral, warm1, smoothstep(0.0, 0.55, u))
              : (u < 0.88) ? mix(warm1, warm2, (u - 0.55) / 0.33)
                           : mix(warm2, warm3, (u - 0.88) / 0.12);
            float iso = 0.5 + 0.5 * cos(delta / h * 6.28318);
            c += vec3(0.06) * smoothstep(0.90, 1.0, iso) * smoothstep(0.0, 0.25, u);
        } else if (delta < -0.0015) {
            float u = clamp(-delta / (h * 1.8), 0.0, 1.0);
            c = mix(neutral, vec3(0.20, 0.82, 0.94), smoothstep(0.0, 1.0, u));
        }
        return c * hemi * (0.68 + 0.32 * ao);
    }
    if (lens == 5) {
        if (uSimHydraulicMode == 1) {
            float qVal = (uHasSimChanges == 1)
                ? clamp(simData.z * 1.25 + 0.08 * max(0.0, n.y), 0.0, 1.0)
                : clamp(0.25 * max(0.0, n.y), 0.0, 1.0);
            return evalHydraulicDischargeRamp(qVal) * hemi * (0.70 + 0.30 * ao);
        }
        // Wind Exposure & Lee Shelter (5079e133 windSpeedColor palette)
        vec2 wDir = length(uWindDebugDir) > 1e-4 ? normalize(uWindDebugDir) : vec2(0.82, 0.57);
        float stoss = clamp(-(n.x * wDir.x + n.z * wDir.y) * 0.55 + 0.45 * (1.0 - abs(n.x * wDir.x + n.z * wDir.y)), 0.0, 1.0);
        float expVal = (uHasSimChanges == 1 && simData.z > 0.01)
            ? mix(stoss, simData.z, 0.72)
            : stoss;
        return evalWindSpeedRamp(expVal) * hemi * (0.70 + 0.30 * ao);
    }
    // Lens 6: 3D Structural Rock Hardness (structuralRockWeakness3D)
    float hard = (uHasSimVol == 1) ? simData.w : 0.5;
    vec3 weakCol = vec3(0.76, 0.36, 0.22); // softer joint/cleavage zone (erodes faster)
    vec3 midCol  = vec3(0.52, 0.55, 0.58);
    vec3 hardCol = vec3(0.82, 0.88, 0.96); // resistant rib/caprock (stands proud)
    vec3 hc = (hard < 0.5) ? mix(weakCol, midCol, hard * 2.0) : mix(midCol, hardCol, (hard - 0.5) * 2.0);
    return hc * hemi * (0.68 + 0.32 * ao);
}

vec4 sampleBoolVol(vec3 p) {
    vec3 uvw = (p - uVolMin) / (uVolMax - uVolMin);
    vec3 clamped = clamp(uvw, vec3(0.004), vec3(0.996));
    vec4 v = textureLod(uBoolVol, clamped, 0.0);
    vec3 over = max(vec3(0.0), max(uVolMin - p, p - uVolMax));
    return vec4(v.x + length(over), v.yzw);
}

vec3 calcBoolNormal(vec3 p, float eps) {
    vec2 e = vec2(1.0, -1.0) * eps;
    return normalize(
        e.xyy * sampleBoolVol(p + e.xyy).x +
        e.yyx * sampleBoolVol(p + e.yyx).x +
        e.yxy * sampleBoolVol(p + e.yxy).x +
        e.xxx * sampleBoolVol(p + e.xxx).x
    );
}

vec3 calcNormal(vec3 p, float eps) {
    vec2 e = vec2(1.0, -1.0) * eps;
    return normalize(
        e.xyy * evalD(p + e.xyy) +
        e.yyx * evalD(p + e.yyx) +
        e.yxy * evalD(p + e.yxy) +
        e.xxx * evalD(p + e.xxx)
    );
}

float calcSoftShadow(vec3 ro, vec3 rd) {
    vec2 sb = intersectAabb(ro, rd, uVolMin, uVolMax);
    if (sb.y <= sb.x) return 1.0;
    float res = 1.0;
    float t = max(0.05, sb.x + 0.02);
    float tMax = min(sb.y, 28.0);
    for (int i = 0; i < 32; i++) {
        if (t > tMax) break;
        vec3 sp = ro + rd * t;
        float h = evalD(sp);
        if (h < 0.003) return 0.14;
        res = min(res, 8.0 * h / max(0.06, t));
        t += clamp(h * 0.85, 0.03, 0.45);
    }
    return clamp(res, 0.14, 1.0);
}

float calcVolAo(vec3 p, vec3 n) {
    float occ = 0.0;
    float w = 1.0;
    for (int i = 1; i <= 4; i++) {
        float dist = 0.08 * float(i) * float(i);
        float d = evalD(p + n * dist);
        occ += max(0.0, dist - d) * w;
        w *= 0.55;
    }
    return clamp(1.0 - 1.45 * occ, 0.16, 1.0);
}

vec3 renderSky(vec3 rd) {
    float h = clamp(rd.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 bot = vec3(0.055, 0.060, 0.072);
    vec3 top = vec3(0.115, 0.130, 0.155);
    float sunGlow = pow(max(0.0, dot(rd, uSunDir)), 18.0) * 0.08;
    return mix(bot, top, smoothstep(0.0, 1.0, h)) + vec3(1.0, 0.92, 0.80) * sunGlow;
}

void main() {
    vec2 aspect = vec2(uResolution.x / max(1.0, uResolution.y), 1.0);
    vec2 screen = vNdc * aspect * 0.44;
    vec3 ro = uCamPos;
    vec3 rd = normalize(uCamFwd + screen.x * uCamRight + screen.y * uCamUp);

    vec3 col = renderSky(rd);

    float tFloor = (abs(rd.y) > 1e-4) ? (-ro.y / rd.y) : -1.0;
    vec2 box = intersectAabb(ro, rd, uVolMin, uVolMax);
    bool hitRock = false;
    float tHit = 1e9;

    if (box.y > box.x) {
        float t = box.x;
        float voxelDiag = length(uVolMax - uVolMin) / 112.0;
        for (int i = 0; i < 148; i++) {
            vec3 p = ro + rd * t;
            float d = evalD(p);
            if (d < voxelDiag * 0.16) {
                hitRock = true;
                tHit = t;
                break;
            }
            t += max(voxelDiag * 0.22, d * 0.68);
            if (t > box.y) break;
        }
    }

    float outDepth = 1.0;

    if (hitRock && (tFloor <= 0.0 || tHit < tFloor)) {
        vec3 p = ro + rd * tHit;
        vec4 clipRock = uViewProj * vec4(p, 1.0);
        outDepth = clamp(0.5 * (clipRock.z / max(1e-5, clipRock.w)) + 0.5, 0.0001, 0.9999);

        float voxelSize = length(uVolMax - uVolMin) / 112.0;
        float normEps = (uHasSimChanges == 1)
            ? min(voxelSize * 0.36, max(0.032, uSimVoxelSize * 0.62))
            : voxelSize * 0.45;
        vec3 n = calcNormal(p, normEps);
        vec4 s = sampleVol(p);
        vec4 simD = sampleSimVol(p);
        float dSurf = evalD(p);
        float ao = calcVolAo(p, n);
        float shadow = calcSoftShadow(p + n * voxelSize * 0.65, uSunDir);

        // Subtle convexity bevel highlight from central difference Laplacian
        float dLap = evalD(p + n * normEps * 1.6) + evalD(p - n * normEps * 1.6) - 2.0 * dSurf;
        float edgeWear = clamp(dLap * 14.0, 0.0, 1.0);

        if (uLens == 2) {
            col = vec3(ao);
        } else if (uLens == 3) {
            col = n * 0.5 + 0.5;
        } else if (uLens >= 4 && uLens <= 6) {
            col = shadeSimDebugLens(uLens, p, n, ao, simD);
        } else {
            vec3 baseAlbedo = (uLens == 1) ? vec3(0.60, 0.58, 0.54) : s.yzw;
            float specBoost = 1.0;
            if (uLens == 0 && uHasSimVol == 1) {
                float hard = clamp(simD.w, 0.0, 1.0);
                // Sedimentary lithology contrast: resistant hard ledges vs softer recessive buff beds
                vec3 hardTint = baseAlbedo * vec3(0.85, 0.79, 0.73);
                vec3 softTint = baseAlbedo * vec3(1.10, 1.06, 0.98) + vec3(0.025, 0.020, 0.012);
                float lithoMix = (uHasSimChanges == 1) ? 0.54 : 0.22;
                baseAlbedo = mix(baseAlbedo, mix(softTint, hardTint, smoothstep(0.22, 0.76, hard)), lithoMix);
            }
            if (uLens == 0 && uHasSimChanges == 1) {
                float hSim = max(0.05, uSimVoxelSize);
                if (simD.y > 0.003) {
                    float abr = clamp(simD.y / (hSim * 2.4), 0.0, 1.0);
                    float softMask = 1.0 - smoothstep(0.35, 0.80, simD.w);
                    baseAlbedo = mix(baseAlbedo, baseAlbedo * 1.14 + vec3(0.042, 0.032, 0.018) * (0.5 + 0.5 * softMask), abr * 0.52);
                    // Micro-crevice self-occlusion inside deeply incised particle slots & bedding notches
                    ao *= (1.0 - 0.30 * abr);
                    specBoost += abr * 0.42;
                } else if (simD.y < -0.003) {
                    float dep = clamp(-simD.y / (hSim * 1.4), 0.0, 1.0);
                    vec3 depCol = (uSimHydraulicMode == 1) ? vec3(0.68, 0.59, 0.45) : vec3(0.79, 0.68, 0.51);
                    baseAlbedo = mix(baseAlbedo, depCol, dep * 0.80);
                    specBoost *= (1.0 - dep * 0.55);
                }
                if (uSimHydraulicMode == 1 && simD.z > 0.05) {
                    // Wet rock runoff darkening + glistening water-film sheen along incised rills & chutes
                    float wet = smoothstep(0.05, 0.62, simD.z);
                    baseAlbedo *= (1.0 - 0.22 * wet);
                    specBoost += wet * 1.35;
                }
            }
            baseAlbedo = mix(baseAlbedo, baseAlbedo * 1.14 + vec3(0.03), edgeWear * 0.45);

            float ndl = max(0.0, dot(n, uSunDir));
            vec3 halfV = normalize(uSunDir - rd);
            float spec = pow(max(0.0, dot(n, halfV)), 28.0) * 0.12 * specBoost;
            float rim = pow(1.0 - max(0.0, dot(n, -rd)), 3.2) * 0.12;
            vec3 hemi = mix(vec3(0.14, 0.15, 0.18), vec3(0.32, 0.34, 0.38), n.y * 0.5 + 0.5);

            vec3 lighting = hemi * ao + vec3(1.05, 0.99, 0.92) * ndl * shadow + vec3(0.75, 0.82, 0.92) * rim * ao;
            col = baseAlbedo * lighting + vec3(spec * shadow);
        }
    } else if (tFloor > 0.0 && tFloor < 90.0) {
        vec3 fp = ro + rd * tFloor;
        vec4 clipFloor = uViewProj * vec4(fp, 1.0);
        outDepth = clamp(0.5 * (clipFloor.z / max(1e-5, clipFloor.w)) + 0.5, 0.0001, 0.9999);

        float fade = exp(-length(fp.xz) * 0.055);
        vec2 g1 = abs(fract(fp.xz - 0.5) - 0.5) / max(fwidth(fp.xz), vec2(1e-4));
        float line1 = 1.0 - min(min(g1.x, g1.y), 1.0);
        vec2 g5 = abs(fract(fp.xz * 0.2 - 0.5) - 0.5) / max(fwidth(fp.xz * 0.2), vec2(1e-4));
        float line5 = 1.0 - min(min(g5.x, g5.y), 1.0);

        vec3 floorCol = vec3(0.068, 0.074, 0.086);
        floorCol = mix(floorCol, vec3(0.12, 0.13, 0.15), line1 * 0.42 * fade);
        floorCol = mix(floorCol, vec3(0.20, 0.22, 0.25), line5 * 0.65 * fade);

        // Soft floor contact shadow from the 3D SDF volume (supports elevated floating sky islands cleanly)!
        float fShadow = calcSoftShadow(fp + vec3(0.0, 0.04, 0.0), uSunDir);
        float contactAo = 1.0;
        if (uVolMin.y <= 0.25 && all(greaterThan(fp.xz, uVolMin.xz - vec2(1.0))) && all(lessThan(fp.xz, uVolMax.xz + vec2(1.0)))) {
            float dGround = evalD(fp + vec3(0.0, 0.12, 0.0));
            contactAo = clamp(0.45 + 0.55 * smoothstep(0.0, 0.85, dGround), 0.35, 1.0);
        }
        floorCol *= (0.45 + 0.55 * fShadow) * contactAo;
        col = mix(col, floorCol, fade);
    }

    // Semi-Transparent Red 3D Boolean Ghost Volume Overlay (Subtract / Chamfer-Subtract / Intersect)
    if (uShowBoolGhosts == 1 && box.y > box.x) {
        float tScene = (hitRock && (tFloor <= 0.0 || tHit < tFloor)) ? tHit : (tFloor > 0.0 ? tFloor : 1e9);
        float voxelDiag = length(uVolMax - uVolMin) / 112.0;
        float tB = box.x;
        bool hitBool = false;
        for (int i = 0; i < 104; i++) {
            vec3 pB = ro + rd * tB;
            float dB = sampleBoolVol(pB).x;
            if (dB < voxelDiag * 0.20) {
                hitBool = true;
                break;
            }
            tB += max(voxelDiag * 0.28, dB * 0.82);
            if (tB > box.y) break;
        }

        if (hitBool) {
            vec3 pB = ro + rd * tB;
            vec4 bMeta = sampleBoolVol(pB);
            vec3 nB = calcBoolNormal(pB, voxelDiag * 0.48);
            float opCode = bMeta.y;
            bool isSel = bMeta.z > 0.5;
            bool isIntersect = abs(opCode - 4.0) < 0.4;

            vec3 baseRed = isIntersect
                ? (isSel ? vec3(1.25, 0.24, 0.12) : vec3(0.95, 0.22, 0.12))
                : (isSel ? vec3(1.30, 0.10, 0.14) : vec3(0.96, 0.10, 0.13));
            float ndlB = 0.45 + 0.55 * max(0.0, dot(nB, uSunDir));
            float fres = pow(1.0 - clamp(abs(dot(nB, -rd)), 0.0, 1.0), 2.1);
            float scan = 0.5 + 0.5 * sin((pB.x + pB.y * 1.35 + pB.z) * 12.0);
            vec3 boolCol = baseRed * ndlB + vec3(1.15, 0.22, 0.24) * fres * (isSel ? 0.85 : 0.55);

            if (tB <= tScene + voxelDiag * 0.65) {
                float alphaFront = clamp(mix(isSel ? 0.30 : 0.21, isSel ? 0.72 : 0.54, fres) + scan * 0.04, 0.16, 0.78);
                col = mix(col, boolCol, alphaFront);
            } else {
                // Subtle X-ray semi-transparent red silhouette when boolean cutter is embedded inside rock
                float alphaXray = (isSel ? 0.20 : 0.10) * (0.30 + 0.70 * fres);
                col = mix(col, boolCol, alphaXray);
            }
        }
    }

    col = acesk(col * uExposure);
    col = pow(col, vec3(1.0 / 2.2));
    outColor = vec4(col, 1.0);
    gl_FragDepth = outDepth;
}
`;

// Instanced 3D Rain/Runoff & Wind-Sand Particle Shaders (ported from 5079e133 PARTICLE_RENDER_VERT)
const ROCK2_PARTICLE_VS = `#version 300 es
precision highp float;

layout(location = 0) in vec4 aPosState;
layout(location = 1) in vec4 aVelGlow;

uniform mat4 uViewProj;
uniform vec3 uCamPos;
uniform float uParticleRadius;
uniform int uParticleSpecies;

out vec2 vQuad;
out float vImpact;
out float vGlow;
out float vGrainScale;

void main() {
    int cid = gl_VertexID & 3;
    vec2 quad = vec2((cid & 1) == 1 ? 1.0 : -1.0, (cid >= 2) ? 1.0 : -1.0);

    vec3 pos = aPosState.xyz;
    vec3 vel = aVelGlow.xyz;
    float spd = length(vel);
    vec3 fallbackDir = (uParticleSpecies == 0) ? vec3(0.0, -1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 velDir = spd > 1e-4 ? (vel / spd) : fallbackDir;

    vec3 camDelta = uCamPos - pos;
    float distToCam = max(0.35, length(camDelta));
    vec3 toCam = camDelta / distToCam;
    vec3 side = cross(toCam, velDir);
    float sideLen = length(side);
    side = sideLen > 1e-4 ? (side / sideLen) : normalize(cross(toCam, vec3(0.0, 0.0, 1.0)));

    // Polydisperse per-drop / per-grain size encoded in abs(aPosState.w), sign encodes surface (> 0) vs airborne (< 0)
    float grainScale = clamp(abs(aPosState.w), 0.42, 2.40);
    float force01 = clamp(aVelGlow.w, 0.0, 1.0);
    float rad = uParticleRadius * grainScale;

    float halfLen;
    float halfWid;
    float camBias;
    if (uParticleSpecies == 0) {
        float dropWeight = clamp((grainScale - 0.48) * 0.72, 0.0, 1.0);
        if (aPosState.w < 0.0) {
            // 5079e133 airborne falling raindrop streak: elongated along fall vector + screen-space anti-dropout floor
            float dropStretch = clamp((3.10 + spd * 0.40) * mix(0.82, 1.34, dropWeight), 2.75, 7.40);
            float minWorldLen = distToCam * mix(0.0135, 0.0310, dropWeight);
            float minWorldWid = distToCam * mix(0.0020, 0.0037, dropWeight);
            halfLen = max(rad * dropStretch, minWorldLen);
            halfWid = max(rad * mix(0.70, 1.16, dropWeight), minWorldWid);
            camBias = 0.0;
        } else {
            // 5079e133 surface hydraulic runoff streamlet hugging 3D rock gullies & overhang chutes
            // (camBias clears raymarcher iso-threshold voxelDiag * 0.16 so runoff never depth-clips into cliff walls!)
            float flowStretch = clamp(2.35 + spd * 0.82, 2.10, 5.35);
            float minRunoffLen = distToCam * 0.0122;
            float minRunoffWid = distToCam * (0.0028 + 0.0009 * force01);
            halfLen = max(rad * flowStretch, minRunoffLen);
            halfWid = max(rad * (1.14 + 0.34 * force01), minRunoffWid);
            camBias = max(rad * 3.25, distToCam * 0.0095);
        }
    } else {
        float stretch = clamp((1.30 + spd * 0.34) * mix(1.12, 0.78, clamp((grainScale - 0.5) * 0.7, 0.0, 1.0)), 1.20, 4.50);
        halfLen = max(rad * stretch, distToCam * 0.0045);
        halfWid = max(rad * (aPosState.w > 0.0 ? (1.08 + 0.28 * force01) : 0.88), distToCam * 0.0018);
        camBias = aPosState.w > 0.0 ? max(rad * 2.40, distToCam * 0.0070) : 0.0;
    }

    vec3 worldPos = pos + toCam * camBias
                  + velDir * (quad.x * halfLen)
                  + side * (quad.y * halfWid);

    vQuad = quad;
    vImpact = aPosState.w > 0.0 ? 1.0 : 0.0;
    vGlow = force01;
    vGrainScale = grainScale;
    gl_Position = uViewProj * vec4(worldPos, 1.0);
}
`;

const ROCK2_PARTICLE_FS = `#version 300 es
precision highp float;
precision highp int;

uniform int uParticleSpecies;

in vec2 vQuad;
in float vImpact;
in float vGlow;
in float vGrainScale;
out vec4 outColor;

void main() {
    float r2 = dot(vQuad, vQuad);
    if (r2 > 1.0) discard;

    if (uParticleSpecies == 0) {
        // 5079e133 species == 0: Sky-blue falling rain streaks + specular head glint + cyan-to-ochre surface runoff!
        float dropWeight = clamp((vGrainScale - 0.48) * 0.72, 0.0, 1.0);
        if (vImpact < 0.5) {
            // Tapered raindrop motion streak: slender trailing wake -> bright specular droplet head
            float tailTaper = mix(0.44, 1.00, smoothstep(-1.0, 0.58, vQuad.x));
            float crossNorm = vQuad.y / max(0.24, tailTaper);
            float streakBody = exp(-(crossNorm * crossNorm * 2.35 + vQuad.x * vQuad.x * 0.82))
                             * (0.34 + 0.66 * smoothstep(-1.0, 0.68, vQuad.x));
            float headGlint = exp(-((vQuad.x - 0.56) * (vQuad.x - 0.56) * 6.8 + vQuad.y * vQuad.y * 4.4));
            vec3 skyStreak = mix(vec3(0.48, 0.82, 1.00), vec3(0.74, 0.92, 1.00), dropWeight * 0.65);
            vec3 col = mix(skyStreak, vec3(0.96, 0.99, 1.00), clamp(headGlint * (0.58 + 0.30 * dropWeight), 0.0, 0.92));
            float alpha = clamp(streakBody * mix(0.62, 0.88, dropWeight) + headGlint * 0.30, 0.0, 0.94);
            if (alpha < 0.025) discard;
            outColor = vec4(col, alpha);
            return;
        }

        // Attached 3D rock-surface runoff streamlet: clear glistening cyan -> wet copper-ochre silt water
        float headBias = smoothstep(-1.0, 0.62, vQuad.x);
        float core = exp(-r2 * 2.10) * (0.48 + 0.52 * headBias);
        float sheen = exp(-((vQuad.x - 0.25) * (vQuad.x - 0.25) * 4.2 + vQuad.y * vQuad.y * 5.6));
        vec3 clearRunoff = vec3(0.10, 0.80, 0.98);
        vec3 siltRunoff = vec3(0.84, 0.48, 0.16);
        float sedMix = clamp(vGlow * 0.90, 0.0, 0.90);
        vec3 surfRunoff = mix(clearRunoff, siltRunoff, sedMix);
        surfRunoff = mix(surfRunoff, vec3(0.90, 0.98, 1.00), sheen * (0.50 * (1.0 - sedMix * 0.45)));
        float alpha = clamp(core * (0.84 + 0.14 * vGlow) + sheen * 0.18, 0.0, 0.97);
        if (alpha < 0.025) discard;
        outColor = vec4(surfRunoff, alpha);
        return;
    }

    float headBias = smoothstep(-1.0, 0.65, vQuad.x);
    float core = exp(-r2 * mix(2.85, 2.15, clamp((vGrainScale - 0.5) * 0.65, 0.0, 1.0))) * (0.42 + 0.58 * headBias);

    // Species 2: Wind saltation sand & coarse grit
    float coarseMix = clamp((vGrainScale - 0.55) * 0.75, 0.0, 1.0);
    vec3 airSand = mix(vec3(0.86, 0.76, 0.58), vec3(0.78, 0.63, 0.44), coarseMix);
    airSand = mix(airSand, vec3(0.95, 0.83, 0.60), vGlow * 0.65);

    vec3 lowForceHit = vec3(0.92, 0.76, 0.50);
    vec3 highForceSpark = vec3(1.00, 0.94, 0.78);
    vec3 hitSpark = mix(lowForceHit, highForceSpark, smoothstep(0.25, 0.92, vGlow));
    vec3 col = mix(airSand, hitSpark, vImpact);

    float alpha = core * mix(0.40 + 0.28 * coarseMix, 0.68 + 0.28 * vGlow, vImpact);
    if (alpha < 0.02) discard;
    outColor = vec4(col, alpha);
}
`;

const ROCK2_BOOL_OVERLAY_FS = `#version 300 es
precision highp float;
precision highp sampler3D;

in vec2 vNdc;
out vec4 outColor;

uniform sampler3D uBoolVol;
uniform vec3 uVolMin;
uniform vec3 uVolMax;
uniform vec3 uCamPos;
uniform vec3 uCamFwd;
uniform vec3 uCamRight;
uniform vec3 uCamUp;
uniform vec2 uResolution;
uniform vec3 uSunDir;

vec2 intersectAabb(vec3 ro, vec3 rd, vec3 bmin, vec3 bmax) {
    vec3 invD = 1.0 / rd;
    vec3 t0s = (bmin - ro) * invD;
    vec3 t1s = (bmax - ro) * invD;
    vec3 tsmaller = min(t0s, t1s);
    vec3 tbigger  = max(t0s, t1s);
    return vec2(max(0.0, max(max(tsmaller.x, tsmaller.y), tsmaller.z)), min(min(tbigger.x, tbigger.y), tbigger.z));
}

vec4 sampleBoolVol(vec3 p) {
    vec3 uvw = (p - uVolMin) / (uVolMax - uVolMin);
    vec3 clamped = clamp(uvw, vec3(0.004), vec3(0.996));
    vec4 v = textureLod(uBoolVol, clamped, 0.0);
    vec3 over = max(vec3(0.0), max(uVolMin - p, p - uVolMax));
    return vec4(v.x + length(over), v.yzw);
}

vec3 calcBoolNormal(vec3 p, float eps) {
    vec2 e = vec2(1.0, -1.0) * eps;
    return normalize(
        e.xyy * sampleBoolVol(p + e.xyy).x +
        e.yyx * sampleBoolVol(p + e.yyx).x +
        e.yxy * sampleBoolVol(p + e.yxy).x +
        e.xxx * sampleBoolVol(p + e.xxx).x
    );
}

void main() {
    vec2 aspect = vec2(uResolution.x / max(1.0, uResolution.y), 1.0);
    vec2 screen = vNdc * aspect * 0.44;
    vec3 ro = uCamPos;
    vec3 rd = normalize(uCamFwd + screen.x * uCamRight + screen.y * uCamUp);

    vec2 box = intersectAabb(ro, rd, uVolMin, uVolMax);
    if (box.y <= box.x) discard;

    float voxelDiag = length(uVolMax - uVolMin) / 112.0;
    float tB = box.x;
    bool hitBool = false;
    for (int i = 0; i < 96; i++) {
        float dB = sampleBoolVol(ro + rd * tB).x;
        if (dB < voxelDiag * 0.20) { hitBool = true; break; }
        tB += max(voxelDiag * 0.28, dB * 0.82);
        if (tB > box.y) break;
    }
    if (!hitBool) discard;

    vec3 pB = ro + rd * tB;
    vec4 bMeta = sampleBoolVol(pB);
    vec3 nB = calcBoolNormal(pB, voxelDiag * 0.48);
    bool isSel = bMeta.z > 0.5;
    float fres = pow(1.0 - clamp(abs(dot(nB, -rd)), 0.0, 1.0), 2.1);
    float ndl = 0.48 + 0.52 * max(0.0, dot(nB, uSunDir));
    vec3 col = (isSel ? vec3(1.0, 0.22, 0.25) : vec3(0.92, 0.18, 0.21)) * ndl + vec3(1.0, 0.35, 0.35) * fres * 0.45;
    float alpha = clamp(mix(isSel ? 0.28 : 0.19, isSel ? 0.68 : 0.50, fres), 0.15, 0.72);
    outColor = vec4(col, alpha);
}
`;

const ROCK2_MESH_VS = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNorm;
layout(location = 2) in vec3 aAlbedo;
layout(location = 3) in vec4 aMasks;

uniform mat4 uViewProj;
out vec3 vPos;
out vec3 vNorm;
out vec3 vAlbedo;
out vec4 vMasks;

void main() {
    vPos = aPos;
    vNorm = aNorm;
    vAlbedo = aAlbedo;
    vMasks = aMasks;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
`;

const ROCK2_MESH_FS = `#version 300 es
precision highp float;
precision highp sampler3D;

in vec3 vPos;
in vec3 vNorm;
in vec3 vAlbedo;
in vec4 vMasks;
out vec4 outColor;

uniform sampler3D uSimVol;
uniform int uHasSimVol;
uniform int uHasSimChanges;
uniform int uSimHydraulicMode;
uniform vec3 uSimMin;
uniform vec3 uSimMax;
uniform vec3 uSimDims;
uniform float uSimVoxelSize;
uniform vec2 uWindDebugDir;

uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform float uExposure;
uniform int uLens;
uniform int uWirePass;

vec3 acesk(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

vec4 sampleSimVol(vec3 p) {
    if (uHasSimVol == 0) return vec4(1e4, 0.0, 0.0, 0.5);
    vec3 gridFrac = (p - uSimMin) / max(vec3(1e-5), uSimMax - uSimMin);
    vec3 uvw = (clamp(gridFrac, vec3(0.0), vec3(1.0)) * (uSimDims - 1.0) + 0.5) / uSimDims;
    return textureLod(uSimVol, uvw, 0.0);
}

vec3 evalWindSpeedRamp(float t) {
    float x = clamp(t, 0.0, 1.0);
    vec3 c0 = vec3(0.239, 0.482, 0.992);
    vec3 c1 = vec3(0.396, 0.902, 0.698);
    vec3 c2 = vec3(1.000, 0.820, 0.400);
    vec3 c3 = vec3(1.000, 0.478, 0.420);
    if (x < 0.45) return mix(c0, c1, x / 0.45);
    if (x < 0.75) return mix(c1, c2, (x - 0.45) / 0.30);
    return mix(c2, c3, (x - 0.75) / 0.25);
}

void main() {
    if (uWirePass == 1) {
        outColor = vec4(0.94, 0.96, 0.82, 0.42);
        return;
    }

    vec3 n = normalize(vNorm);
    float ao = vMasks.x;

    vec3 col;
    if (uLens == 2) {
        col = vec3(ao);
    } else if (uLens == 3) {
        col = n * 0.5 + 0.5;
    } else if (uLens >= 4 && uLens <= 6) {
        vec4 simD = sampleSimVol(vPos);
        float hemi = 0.58 + 0.42 * clamp(dot(n, uSunDir) * 0.65 + 0.35, 0.0, 1.0);
        float h = max(0.05, uSimVoxelSize);
        if (uLens == 4) {
            float delta = simD.y;
            vec3 neutral = vec3(0.16, 0.19, 0.24);
            vec3 c = neutral;
            if (delta > 0.0015) {
                float u = clamp(delta / (h * 2.6), 0.0, 1.0);
                c = mix(neutral, vec3(0.96, 0.42, 0.18), smoothstep(0.0, 1.0, u));
            } else if (delta < -0.0015) {
                float u = clamp(-delta / (h * 1.8), 0.0, 1.0);
                c = mix(neutral, vec3(0.20, 0.82, 0.94), smoothstep(0.0, 1.0, u));
            }
            col = c * hemi * (0.68 + 0.32 * ao);
        } else if (uLens == 5) {
            if (uSimHydraulicMode == 1) {
                float qVal = (uHasSimChanges == 1)
                    ? clamp(simD.z * 1.25 + 0.08 * max(0.0, n.y), 0.0, 1.0)
                    : clamp(0.25 * max(0.0, n.y), 0.0, 1.0);
                vec3 hc0 = mix(vec3(0.18, 0.21, 0.27), vec3(0.22, 0.79, 0.98), clamp(qVal * 1.35, 0.0, 1.0));
                hc0 = mix(hc0, vec3(0.84, 0.97, 1.00), smoothstep(0.72, 1.0, qVal));
                col = hc0 * hemi * (0.70 + 0.30 * ao);
            } else {
                vec2 wDir = length(uWindDebugDir) > 1e-4 ? normalize(uWindDebugDir) : vec2(0.82, 0.57);
                float stoss = clamp(-(n.x * wDir.x + n.z * wDir.y) * 0.55 + 0.45 * (1.0 - abs(n.x * wDir.x + n.z * wDir.y)), 0.0, 1.0);
                float expVal = (uHasSimChanges == 1 && simD.z > 0.01) ? mix(stoss, simD.z, 0.72) : stoss;
                col = evalWindSpeedRamp(expVal) * hemi * (0.70 + 0.30 * ao);
            }
        } else {
            float hard = (uHasSimVol == 1) ? simD.w : 0.5;
            vec3 hc = (hard < 0.5)
                ? mix(vec3(0.76, 0.36, 0.22), vec3(0.52, 0.55, 0.58), hard * 2.0)
                : mix(vec3(0.52, 0.55, 0.58), vec3(0.82, 0.88, 0.96), (hard - 0.5) * 2.0);
            col = hc * hemi * (0.68 + 0.32 * ao);
        }
    } else {
        vec3 albedo = (uLens == 1) ? vec3(0.60, 0.58, 0.54) : vAlbedo;
        vec3 V = normalize(uCamPos - vPos);
        float ndl = max(0.0, dot(n, uSunDir));
        vec3 H = normalize(uSunDir + V);
        float spec = pow(max(0.0, dot(n, H)), 28.0) * 0.12;
        float rim = pow(1.0 - max(0.0, dot(n, V)), 3.2) * 0.12;
        vec3 hemi = mix(vec3(0.15, 0.16, 0.19), vec3(0.34, 0.36, 0.40), n.y * 0.5 + 0.5);
        col = albedo * (hemi * ao + vec3(1.02, 0.97, 0.90) * ndl + vec3(0.75, 0.82, 0.92) * rim * ao) + vec3(spec);
    }

    col = acesk(col * uExposure);
    col = pow(col, vec3(1.0 / 2.2));
    outColor = vec4(col, 1.0);
}
`;

/*==========================================================================================================================================
                                         ROCKFORMATION2VIEWPORT CONTROLLER CLASS
==========================================================================================================================================*/

export class RockFormation2Viewport
{
    constructor(canvas, overlayCanvas = null, callbacks = {})
    {
        this.canvas = canvas;
        this.overlayCanvas = overlayCanvas || (typeof document !== 'undefined' ? document.getElementById('OverlayRock2') : null);
        this.ctx2d = this.overlayCanvas ? this.overlayCanvas.getContext('2d') : null;
        this.callbacks = callbacks || {};

        this.gl = canvas.getContext('webgl2', { antialias: true, alpha: false, depth: true });
        if (!this.gl)
        {
            console.warn('[RockFormation 2.0] WebGL2 context unavailable.');
            return;
        }

        this.compiledStack = null;
        this.activeLayer = null;
        this.showGizmos = true;
        this.showBooleanGhosts = true;
        this.hasBooleanLayers = false;
        this.numBooleanLayers = 0;
        this.gizmoToolMode = 'path'; // 'path' | 'translate' | 'rotate' | 'scale' | 'sculpt'
        this.sculptBrushPreview = {
            brushOp: 'add',
            brushPolarity: 'add',
            brushRadius: 0.78,
            brushStrength: 0.58,
            brushHardness: 0.42,
            strokeSpacing: 0.28,
            symmetryMode: 'none'
        };
        this._sculptHover = null;
        this._sculptDrag = null;
        this._sculptModDown = { shift: false, ctrl: false };
        this.selectedInstanceIndex = -1; // -1 = Whole Layer; >= 0 = Individual Rock #k inside multi-rock layer
        this.instancePickLock = false;
        this.selectedKnotIndex = 0;
        this._screenHandles = [];
        this._screenSplineSegs = [];
        this._screenRotateSegs = [];
        this._hoveredHandle = null;
        this._hoveredCurveInsert = null;
        this._gizmoDrag = null;

        this.renderMode = 'raymarch'; // 'raymarch' | 'qef-mesh'
        this.showWireframe = false;
        this.lens = 0;
        this.exposure = 1.12;

        this.yaw = 0.52;
        this.pitch = 0.30;
        this.distance = 11.5;
        this.target = [0, 2.2, 0];

        this.volRes = 112;
        this.volMin = new Float32Array([-4, 0, -4]);
        this.volMax = new Float32Array([4, 6, 4]);
        this.numLayers = 0;

        // Real-time 3D Simulation Volume (`RGBA16F`: d_sim, delta, windExposure, hardness)
        this.simVolTex = null;
        this.simVolDims = new Float32Array([1, 1, 1]);
        this.simVolMin = new Float32Array([-4, 0, -4]);
        this.simVolMax = new Float32Array([4, 6, 4]);
        this.simVoxelSize = 0.1;
        this.hasSimVolume = false;
        this.hasSimChanges = false;
        this.simulatorRef = null;

        // `5079e133` Wind Flow Debug Overlay state
        this.windDebugConfig = {
            enabled: false,
            showStreamlines: true,
            showCompassRing: true,
            azimuthDeg: 328,
            prevailingAzimuthDeg: 328,
            windSpeed: 0.74,
            turbulence: 0.65,
            streamlining: 0.55,
            curtainHeight: 0.42,
            gustiness: 0.45,
            seed: 4029,
            phase: 0
        };
        this._windFieldCache = null;
        this._windFieldKey = '';
        this._windFieldBuiltAt = 0;

        this.meshIndexCount = 0;
        this.wireIndexCount = 0;
        this.meshStats = null;

        this._initGlResources();
        this._bindPointerEvents();
    }

    _compileShader(type, src)
    {
        const gl = this.gl;
        const sh = gl.createShader(type);
        gl.shaderSource(sh, src);
        gl.compileShader(sh);
        if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS))
        {
            console.error('[RockFormation 2.0 Shader Error]', gl.getShaderInfoLog(sh));
            gl.deleteShader(sh);
            return null;
        }
        return sh;
    }

    _linkProgram(vsSrc, fsSrc)
    {
        const gl = this.gl;
        const vs = this._compileShader(gl.VERTEX_SHADER, vsSrc);
        const fs = this._compileShader(gl.FRAGMENT_SHADER, fsSrc);
        if (!vs || !fs) return null;
        const prog = gl.createProgram();
        gl.attachShader(prog, vs);
        gl.attachShader(prog, fs);
        gl.linkProgram(prog);
        gl.deleteShader(vs);
        gl.deleteShader(fs);
        if (!gl.getProgramParameter(prog, gl.LINK_STATUS))
        {
            console.error('[RockFormation 2.0 Link Error]', gl.getProgramInfoLog(prog));
            return null;
        }
        return prog;
    }

    _create2DDataTex()
    {
        const gl = this.gl;
        const tex = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, tex);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
        return tex;
    }

    _create3DVolumeTex(res)
    {
        const gl = this.gl;
        const tex = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_3D, tex);
        gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_WRAP_R, gl.CLAMP_TO_EDGE);
        gl.texImage3D(gl.TEXTURE_3D, 0, gl.RGBA16F, res, res, res, 0, gl.RGBA, gl.FLOAT, null);
        return tex;
    }

    _initGlResources()
    {
        const gl = this.gl;
        this.extColorBufferFloat = gl.getExtension('EXT_color_buffer_float');
        gl.getExtension('OES_texture_float_linear');

        this.bakeProg = this._linkProgram(FULLSCREEN_VS, ROCK2_BAKE_FS);
        this.faultModProg = this._linkProgram(FULLSCREEN_VS, ROCK2_FAULT_MOD_FS);
        this.sculptModProg = this._linkProgram(FULLSCREEN_VS, ROCK2_SCULPT_MOD_FS);
        this.weatheringModProg = this._linkProgram(FULLSCREEN_VS, ROCK2_WEATHERING_MOD_FS);
        this.combineVolProg = this._linkProgram(FULLSCREEN_VS, ROCK2_COMBINE_VOL_FS);
        this.rayProg = this._linkProgram(FULLSCREEN_VS, ROCK2_RAYMARCH_FS);
        this.boolOverlayProg = this._linkProgram(FULLSCREEN_VS, ROCK2_BOOL_OVERLAY_FS);
        this.meshProg = this._linkProgram(ROCK2_MESH_VS, ROCK2_MESH_FS);
        this.particleProg = this._linkProgram(ROCK2_PARTICLE_VS, ROCK2_PARTICLE_FS);

        this.emptyVao = gl.createVertexArray();
        this.particleVao = gl.createVertexArray();
        this.particleVbo = gl.createBuffer();
        this.particleInstanceCount = 0;
        gl.bindVertexArray(this.particleVao);
        gl.bindBuffer(gl.ARRAY_BUFFER, this.particleVbo);
        gl.enableVertexAttribArray(0);
        gl.vertexAttribPointer(0, 4, gl.FLOAT, false, 32, 0);
        gl.vertexAttribDivisor(0, 1);
        gl.enableVertexAttribArray(1);
        gl.vertexAttribPointer(1, 4, gl.FLOAT, false, 32, 16);
        gl.vertexAttribDivisor(1, 1);
        gl.bindVertexArray(null);

        this.rainParticleVao = gl.createVertexArray();
        this.rainParticleVbo = gl.createBuffer();
        this.rainParticleInstanceCount = 0;
        gl.bindVertexArray(this.rainParticleVao);
        gl.bindBuffer(gl.ARRAY_BUFFER, this.rainParticleVbo);
        gl.enableVertexAttribArray(0);
        gl.vertexAttribPointer(0, 4, gl.FLOAT, false, 32, 0);
        gl.vertexAttribDivisor(0, 1);
        gl.enableVertexAttribArray(1);
        gl.vertexAttribPointer(1, 4, gl.FLOAT, false, 32, 16);
        gl.vertexAttribDivisor(1, 1);
        gl.bindVertexArray(null);
        this.layerTex = this._create2DDataTex();
        this.boolLayerTex = this._create2DDataTex();
        this.blockTex = this._create2DDataTex();
        this.planeTex = this._create2DDataTex();
        this.modMetaTex = this._create2DDataTex();
        this.faultPlaneTex = this._create2DDataTex();
        this.faultBlockTex = this._create2DDataTex();
        this.sculptMetaTex = this._create2DDataTex();
        this.sculptDabTex = this._create2DDataTex();
        this.weatheringTex = this._create2DDataTex();
        this.weatheringGpu = null;

        this.sdfVolTexA = this._create3DVolumeTex(this.volRes);
        this.sdfVolTexB = this._create3DVolumeTex(this.volRes);
        this.sdfVolScratchA = this._create3DVolumeTex(this.volRes);
        this.sdfVolScratchB = this._create3DVolumeTex(this.volRes);
        this.boolVolTex = this._create3DVolumeTex(this.volRes);
        this.simVolTex = this._create3DVolumeTex(4);
        this.sdfVolTex = this.sdfVolTexA;
        this._gpuPasses = [];

        this.bakeFbo = gl.createFramebuffer();
        this.gpuVolBakeSupported = false;

        if (this.extColorBufferFloat)
        {
            gl.bindFramebuffer(gl.FRAMEBUFFER, this.bakeFbo);
            gl.framebufferTextureLayer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, this.sdfVolTexA, 0, 0);
            this.gpuVolBakeSupported = (gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE);
            gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        }

        this.meshVao = gl.createVertexArray();
        this.vboPos = gl.createBuffer();
        this.vboNorm = gl.createBuffer();
        this.vboAlbedo = gl.createBuffer();
        this.vboMasks = gl.createBuffer();
        this.iboTris = gl.createBuffer();
        this.iboWire = gl.createBuffer();

        gl.bindVertexArray(this.meshVao);
        gl.bindBuffer(gl.ARRAY_BUFFER, this.vboPos);
        gl.enableVertexAttribArray(0);
        gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 0, 0);

        gl.bindBuffer(gl.ARRAY_BUFFER, this.vboNorm);
        gl.enableVertexAttribArray(1);
        gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 0, 0);

        gl.bindBuffer(gl.ARRAY_BUFFER, this.vboAlbedo);
        gl.enableVertexAttribArray(2);
        gl.vertexAttribPointer(2, 3, gl.FLOAT, false, 0, 0);

        gl.bindBuffer(gl.ARRAY_BUFFER, this.vboMasks);
        gl.enableVertexAttribArray(3);
        gl.vertexAttribPointer(3, 4, gl.FLOAT, false, 0, 0);
        gl.bindVertexArray(null);
    }

    setCompiledStack(compiledStack, options = {})
    {
        if (!this.gl || !compiledStack) return;
        const gl = this.gl;
        this.compiledStack = compiledStack;

        const b = compiledStack.bounds;
        this.volMin[0] = b.minX; this.volMin[1] = b.minY; this.volMin[2] = b.minZ;
        this.volMax[0] = b.maxX; this.volMax[1] = b.maxY; this.volMax[2] = b.maxZ;

        const packed = packRock2StackGpuBuffers(compiledStack, { selectedLayerId: this.activeLayer?.id || '' });
        this.numLayers = packed.numLayers;
        this.hasBooleanLayers = !!packed.hasBooleanLayers;
        this.numBooleanLayers = packed.numBooleanLayers || 0;
        this._gpuPasses = packed.gpuPasses || [{ kind: 'plain', layerStart: 0, layerCount: packed.numLayers, hasPrevVol: false }];

        gl.bindTexture(gl.TEXTURE_2D, this.layerTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, packed.layerTexWidth, packed.layerTexHeight, 0, gl.RGBA, gl.FLOAT, packed.layerTexData);

        gl.bindTexture(gl.TEXTURE_2D, this.boolLayerTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, packed.boolLayerTexWidth, packed.boolLayerTexHeight, 0, gl.RGBA, gl.FLOAT, packed.boolLayerTexData);

        gl.bindTexture(gl.TEXTURE_2D, this.blockTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, packed.blockTexWidth, packed.blockTexHeight, 0, gl.RGBA, gl.FLOAT, packed.blockTexData);

        gl.bindTexture(gl.TEXTURE_2D, this.planeTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, packed.planeTexWidth, packed.planeTexHeight, 0, gl.RGBA, gl.FLOAT, packed.planeTexData);

        gl.bindTexture(gl.TEXTURE_2D, this.modMetaTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, packed.modMetaTexWidth, packed.modMetaTexHeight, 0, gl.RGBA, gl.FLOAT, packed.modMetaTexData);

        gl.bindTexture(gl.TEXTURE_2D, this.faultPlaneTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, packed.faultPlaneTexWidth, packed.faultPlaneTexHeight, 0, gl.RGBA, gl.FLOAT, packed.faultPlaneTexData);

        gl.bindTexture(gl.TEXTURE_2D, this.faultBlockTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, packed.faultBlockTexWidth, packed.faultBlockTexHeight, 0, gl.RGBA, gl.FLOAT, packed.faultBlockTexData);

        gl.bindTexture(gl.TEXTURE_2D, this.sculptMetaTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, packed.sculptMetaTexWidth, packed.sculptMetaTexHeight, 0, gl.RGBA, gl.FLOAT, packed.sculptMetaTexData);

        gl.bindTexture(gl.TEXTURE_2D, this.sculptDabTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, packed.sculptDabTexWidth, packed.sculptDabTexHeight, 0, gl.RGBA, gl.FLOAT, packed.sculptDabTexData);

        this.weatheringGpu = packed.weathering || null;
        if (this.weatheringGpu)
        {
            gl.bindTexture(gl.TEXTURE_2D, this.weatheringTex);
            gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, this.weatheringGpu.texWidth, this.weatheringGpu.texHeight, 0, gl.RGBA, gl.FLOAT, this.weatheringGpu.layerData);
        }

        if (this.gpuVolBakeSupported)
        {
            this._bakeVolumeGpu();
        }
        else
        {
            this._bakeVolumeCpuFallback();
        }

        if (options.reframe)
        {
            this.frameStack();
        }
    }

    _runVolumeSlices(prog, targetVolTex)
    {
        const gl = this.gl;
        const res = this.volRes;
        const uSliceLoc = gl.getUniformLocation(prog, 'uSliceZNorm');
        for (let z = 0; z < res; z++)
        {
            gl.framebufferTextureLayer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, targetVolTex, 0, z);
            gl.uniform1f(uSliceLoc, (z + 0.5) / res);
            gl.drawArrays(gl.TRIANGLES, 0, 3);
        }
    }

    _bakePlainSubpass(targetVol, prevVol, hasPrevVol, layerStart, layerCount, forceFirstUnion = false, boolMaskOnly = false)
    {
        const gl = this.gl;
        gl.useProgram(this.bakeProg);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, boolMaskOnly ? this.boolLayerTex : this.layerTex);
        gl.uniform1i(gl.getUniformLocation(this.bakeProg, 'uLayerTex'), 0);

        gl.activeTexture(gl.TEXTURE1);
        gl.bindTexture(gl.TEXTURE_2D, this.blockTex);
        gl.uniform1i(gl.getUniformLocation(this.bakeProg, 'uBlockTex'), 1);

        gl.activeTexture(gl.TEXTURE2);
        gl.bindTexture(gl.TEXTURE_2D, this.planeTex);
        gl.uniform1i(gl.getUniformLocation(this.bakeProg, 'uPlaneTex'), 2);

        gl.activeTexture(gl.TEXTURE3);
        gl.bindTexture(gl.TEXTURE_3D, prevVol);
        gl.uniform1i(gl.getUniformLocation(this.bakeProg, 'uPrevVol'), 3);

        gl.uniform1i(gl.getUniformLocation(this.bakeProg, 'uHasPrevVol'), hasPrevVol ? 1 : 0);
        gl.uniform1i(gl.getUniformLocation(this.bakeProg, 'uLayerStart'), layerStart);
        gl.uniform1i(gl.getUniformLocation(this.bakeProg, 'uLayerCount'), layerCount);
        gl.uniform1i(gl.getUniformLocation(this.bakeProg, 'uForceFirstUnion'), forceFirstUnion ? 1 : 0);
        gl.uniform1i(gl.getUniformLocation(this.bakeProg, 'uBoolMaskOnly'), boolMaskOnly ? 1 : 0);
        gl.uniform3fv(gl.getUniformLocation(this.bakeProg, 'uVolMin'), this.volMin);
        gl.uniform3fv(gl.getUniformLocation(this.bakeProg, 'uVolMax'), this.volMax);

        this._runVolumeSlices(this.bakeProg, targetVol);
    }

    _bakeSculptModifierSubpass(targetVol, srcVol, sculptIndex)
    {
        const gl = this.gl;
        gl.useProgram(this.sculptModProg);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_3D, srcVol);
        gl.uniform1i(gl.getUniformLocation(this.sculptModProg, 'uSrcVol'), 0);

        gl.activeTexture(gl.TEXTURE1);
        gl.bindTexture(gl.TEXTURE_2D, this.sculptMetaTex);
        gl.uniform1i(gl.getUniformLocation(this.sculptModProg, 'uSculptMetaTex'), 1);

        gl.activeTexture(gl.TEXTURE2);
        gl.bindTexture(gl.TEXTURE_2D, this.sculptDabTex);
        gl.uniform1i(gl.getUniformLocation(this.sculptModProg, 'uSculptDabTex'), 2);

        gl.uniform1i(gl.getUniformLocation(this.sculptModProg, 'uSculptIndex'), sculptIndex);
        gl.uniform3fv(gl.getUniformLocation(this.sculptModProg, 'uVolMin'), this.volMin);
        gl.uniform3fv(gl.getUniformLocation(this.sculptModProg, 'uVolMax'), this.volMax);

        this._runVolumeSlices(this.sculptModProg, targetVol);
    }

    _bakeFaultModifierSubpass(targetVol, srcVol, modIndex)
    {
        const gl = this.gl;
        gl.useProgram(this.faultModProg);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_3D, srcVol);
        gl.uniform1i(gl.getUniformLocation(this.faultModProg, 'uSrcVol'), 0);

        gl.activeTexture(gl.TEXTURE1);
        gl.bindTexture(gl.TEXTURE_2D, this.modMetaTex);
        gl.uniform1i(gl.getUniformLocation(this.faultModProg, 'uModMetaTex'), 1);

        gl.activeTexture(gl.TEXTURE2);
        gl.bindTexture(gl.TEXTURE_2D, this.faultPlaneTex);
        gl.uniform1i(gl.getUniformLocation(this.faultModProg, 'uFaultPlaneTex'), 2);

        gl.activeTexture(gl.TEXTURE3);
        gl.bindTexture(gl.TEXTURE_2D, this.faultBlockTex);
        gl.uniform1i(gl.getUniformLocation(this.faultModProg, 'uFaultBlockTex'), 3);

        gl.uniform1i(gl.getUniformLocation(this.faultModProg, 'uModIndex'), modIndex);
        gl.uniform3fv(gl.getUniformLocation(this.faultModProg, 'uVolMin'), this.volMin);
        gl.uniform3fv(gl.getUniformLocation(this.faultModProg, 'uVolMax'), this.volMax);

        this._runVolumeSlices(this.faultModProg, targetVol);
    }

    _bakeWeatheringSubpass(targetVol, srcVol, macroVol, wIndex)
    {
        const gl = this.gl;
        const wg = this.weatheringGpu;
        if (!wg) return;

        gl.useProgram(this.weatheringModProg);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_3D, srcVol);
        gl.uniform1i(gl.getUniformLocation(this.weatheringModProg, 'uSrcVol'), 0);

        gl.activeTexture(gl.TEXTURE1);
        gl.bindTexture(gl.TEXTURE_3D, macroVol);
        gl.uniform1i(gl.getUniformLocation(this.weatheringModProg, 'uMacroVol'), 1);

        gl.activeTexture(gl.TEXTURE2);
        gl.bindTexture(gl.TEXTURE_2D, this.weatheringTex);
        gl.uniform1i(gl.getUniformLocation(this.weatheringModProg, 'uWeatheringTex'), 2);

        gl.uniform1i(gl.getUniformLocation(this.weatheringModProg, 'uWeatheringIndex'), wIndex);
        gl.uniform3fv(gl.getUniformLocation(this.weatheringModProg, 'uVolMin'), this.volMin);
        gl.uniform3fv(gl.getUniformLocation(this.weatheringModProg, 'uVolMax'), this.volMax);
        gl.uniform1f(gl.getUniformLocation(this.weatheringModProg, 'uScaleS'), wg.scaleS);
        gl.uniform3fv(gl.getUniformLocation(this.weatheringModProg, 'uCenter'), wg.center);
        gl.uniform3fv(gl.getUniformLocation(this.weatheringModProg, 'uSpan'), wg.span);
        gl.uniform3fv(gl.getUniformLocation(this.weatheringModProg, 'uDims'), wg.dims);
        gl.uniform3fv(gl.getUniformLocation(this.weatheringModProg, 'uSunDir'), wg.sunDir);

        this._runVolumeSlices(this.weatheringModProg, targetVol);
    }

    _bakeCombineVolSubpass(targetVol, prevVol, layerVol, hasPrevVol, combineOp, blendRadius)
    {
        const gl = this.gl;
        gl.useProgram(this.combineVolProg);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_3D, prevVol);
        gl.uniform1i(gl.getUniformLocation(this.combineVolProg, 'uPrevVol'), 0);

        gl.activeTexture(gl.TEXTURE1);
        gl.bindTexture(gl.TEXTURE_3D, layerVol);
        gl.uniform1i(gl.getUniformLocation(this.combineVolProg, 'uLayerVol'), 1);

        gl.uniform1i(gl.getUniformLocation(this.combineVolProg, 'uHasPrevVol'), hasPrevVol ? 1 : 0);
        gl.uniform1i(gl.getUniformLocation(this.combineVolProg, 'uCombineOp'), combineOp);
        gl.uniform1f(gl.getUniformLocation(this.combineVolProg, 'uBlendRadius'), blendRadius);

        this._runVolumeSlices(this.combineVolProg, targetVol);
    }

    _bakeVolumeGpu()
    {
        const gl = this.gl;
        const res = this.volRes;

        gl.bindFramebuffer(gl.FRAMEBUFFER, this.bakeFbo);
        gl.viewport(0, 0, res, res);
        gl.disable(gl.DEPTH_TEST);
        gl.disable(gl.BLEND);
        gl.bindVertexArray(this.emptyVao);

        let curVol = this.sdfVolTexA;
        let nextVol = this.sdfVolTexB;
        let hasValidMain = false;

        const passes = this._gpuPasses || [];
        if (passes.length === 0)
        {
            this._bakePlainSubpass(curVol, nextVol, false, 0, 0, false);
            this.sdfVolTex = curVol;
        }
        else
        {
            for (let pi = 0; pi < passes.length; pi++)
            {
                const pass = passes[pi];
                if (pass.kind === 'plain')
                {
                    this._bakePlainSubpass(nextVol, curVol, hasValidMain && pass.hasPrevVol, pass.layerStart, pass.layerCount, false);
                    const tmp = curVol; curVol = nextVol; nextVol = tmp;
                    hasValidMain = true;
                }
                else if (pass.kind === 'split_fault')
                {
                    if (!hasValidMain)
                    {
                        this._bakePlainSubpass(curVol, nextVol, false, 0, 0, false);
                        hasValidMain = true;
                    }
                    this._bakeFaultModifierSubpass(nextVol, curVol, pass.modIndex);
                    const tmp = curVol; curVol = nextVol; nextVol = tmp;
                }
                else if (pass.kind === 'sculpt_layer')
                {
                    if (!hasValidMain)
                    {
                        this._bakePlainSubpass(curVol, nextVol, false, 0, 0, false);
                        hasValidMain = true;
                    }
                    this._bakeSculptModifierSubpass(nextVol, curVol, pass.sculptIndex);
                    const tmp = curVol; curVol = nextVol; nextVol = tmp;
                }
                else if (pass.kind === 'single_layer_mod')
                {
                    let sCur = this.sdfVolScratchA;
                    let sNext = this.sdfVolScratchB;
                    this._bakePlainSubpass(sCur, sNext, false, pass.layerIndex, 1, true);
                    const steps = pass.modSteps || (pass.modIndices || []).map(mi => ({ kind: 'split_fault', modIndex: mi }));
                    for (let m = 0; m < steps.length; m++)
                    {
                        const ms = steps[m];
                        if (ms.kind === 'sculpt_layer')
                        {
                            this._bakeSculptModifierSubpass(sNext, sCur, ms.sculptIndex);
                        }
                        else
                        {
                            this._bakeFaultModifierSubpass(sNext, sCur, ms.modIndex);
                        }
                        const st = sCur; sCur = sNext; sNext = st;
                    }
                    this._bakeCombineVolSubpass(nextVol, curVol, sCur, hasValidMain && pass.hasPrevVol, pass.combineOp, pass.blendRadius);
                    const tmp = curVol; curVol = nextVol; nextVol = tmp;
                    hasValidMain = true;
                }
            }
            this.sdfVolTex = curVol;
        }

        // Bake Semi-Transparent Red Boolean Ghost Volume (`boolVolTex`) when Boolean layers exist
        if (this.hasBooleanLayers && this.numBooleanLayers > 0)
        {
            this._bakePlainSubpass(this.boolVolTex, this.sdfVolScratchA, false, 0, this.numBooleanLayers, false, true);
        }

        // Dedicated Post-Geometry Weathering & Erosion Layer Stack (ping-pongs Scratch A/B while keeping `macroVol` pure!)
        if (this.weatheringGpu && this.weatheringGpu.layerCount > 0)
        {
            const macroVol = this.sdfVolTex;
            let wSrc = macroVol;
            let wDst = this.sdfVolScratchA;
            let wAlt = this.sdfVolScratchB;
            for (let wi = 0; wi < this.weatheringGpu.layerCount; wi++)
            {
                this._bakeWeatheringSubpass(wDst, wSrc, macroVol, wi);
                wSrc = wDst;
                const swap = wDst; wDst = wAlt; wAlt = swap;
            }
            this.sdfVolTex = wSrc;
        }

        gl.activeTexture(gl.TEXTURE3);
        gl.bindTexture(gl.TEXTURE_3D, null);
        gl.activeTexture(gl.TEXTURE2);
        gl.bindTexture(gl.TEXTURE_2D, null);
        gl.activeTexture(gl.TEXTURE1);
        gl.bindTexture(gl.TEXTURE_3D, null);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_3D, null);
        gl.bindVertexArray(null);
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    }

    _bakeVolumeCpuFallback()
    {
        const gl = this.gl;
        const res = 56;
        if (this.volRes !== res)
        {
            this.volRes = res;
            gl.deleteTexture(this.sdfVolTexA);
            this.sdfVolTexA = this._create3DVolumeTex(res);
        }
        this.sdfVolTex = this.sdfVolTexA;

        const buf = new Float32Array(res * res * res * 4);
        const col = { r: 0.58, g: 0.57, b: 0.55 };
        let ptr = 0;
        for (let z = 0; z < res; z++)
        {
            const wz = this.volMin[2] + ((z + 0.5) / res) * (this.volMax[2] - this.volMin[2]);
            for (let y = 0; y < res; y++)
            {
                const wy = this.volMin[1] + ((y + 0.5) / res) * (this.volMax[1] - this.volMin[1]);
                for (let x = 0; x < res; x++)
                {
                    const wx = this.volMin[0] + ((x + 0.5) / res) * (this.volMax[0] - this.volMin[0]);
                    buf[ptr]     = evalRock2StackSdf(this.compiledStack, wx, wy, wz, col);
                    buf[ptr + 1] = col.r;
                    buf[ptr + 2] = col.g;
                    buf[ptr + 3] = col.b;
                    ptr += 4;
                }
            }
        }
        gl.bindTexture(gl.TEXTURE_3D, this.sdfVolTex);
        gl.texSubImage3D(gl.TEXTURE_3D, 0, 0, 0, 0, res, res, res, gl.RGBA, gl.FLOAT, buf);
    }

    uploadQefMesh(mesh, sdfStats)
    {
        const gl = this.gl;
        this.meshStats = sdfStats;
        if (!gl || !mesh || !mesh.indices || mesh.indices.length === 0)
        {
            this.meshIndexCount = 0;
            this.wireIndexCount = 0;
            return;
        }

        gl.bindBuffer(gl.ARRAY_BUFFER, this.vboPos);
        gl.bufferData(gl.ARRAY_BUFFER, mesh.positions, gl.STATIC_DRAW);

        gl.bindBuffer(gl.ARRAY_BUFFER, this.vboNorm);
        gl.bufferData(gl.ARRAY_BUFFER, mesh.normals, gl.STATIC_DRAW);

        gl.bindBuffer(gl.ARRAY_BUFFER, this.vboAlbedo);
        gl.bufferData(gl.ARRAY_BUFFER, mesh.albedos, gl.STATIC_DRAW);

        gl.bindBuffer(gl.ARRAY_BUFFER, this.vboMasks);
        gl.bufferData(gl.ARRAY_BUFFER, mesh.colors, gl.STATIC_DRAW);

        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.iboTris);
        gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, mesh.indices, gl.STATIC_DRAW);
        this.meshIndexCount = mesh.indices.length;

        const triCount = (mesh.indices.length / 3) | 0;
        const wire = new Uint32Array(triCount * 6);
        for (let t = 0; t < triCount; t++)
        {
            const a = mesh.indices[t * 3], b = mesh.indices[t * 3 + 1], c = mesh.indices[t * 3 + 2];
            const w = t * 6;
            wire[w] = a; wire[w + 1] = b;
            wire[w + 2] = b; wire[w + 3] = c;
            wire[w + 4] = c; wire[w + 5] = a;
        }
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.iboWire);
        gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, wire, gl.STATIC_DRAW);
        this.wireIndexCount = wire.length;
    }

    syncSimulatorGpuVolume(simulator)
    {
        const gl = this.gl;
        this.simulatorRef = simulator || null;
        if (!gl || !simulator || !simulator.sdf)
        {
            this.hasSimVolume = false;
            this.hasSimChanges = false;
            this.particleInstanceCount = 0;
            this.rainParticleInstanceCount = 0;
            return;
        }

        // Upload live 3D wind-sand particle swarm (`5079e133` `PARTICLE_RENDER_VERT` species 2)
        const swarm = simulator.particleSwarm;
        if (swarm && swarm.initialized && swarm.activeCount > 0 && this.particleVbo)
        {
            gl.bindBuffer(gl.ARRAY_BUFFER, this.particleVbo);
            gl.bufferData(gl.ARRAY_BUFFER, swarm.renderData, gl.STREAM_DRAW);
            gl.bindBuffer(gl.ARRAY_BUFFER, null);
            this.particleInstanceCount = swarm.activeCount;
        }
        else
        {
            this.particleInstanceCount = 0;
        }

        // Upload live 3D rain & hydraulic runoff swarm (`5079e133` `PARTICLE_RENDER_VERT` species 0)
        const rainSwarm = simulator.rainSwarm;
        if (rainSwarm && rainSwarm.initialized && rainSwarm.activeCount > 0 && this.rainParticleVbo)
        {
            gl.bindBuffer(gl.ARRAY_BUFFER, this.rainParticleVbo);
            gl.bufferData(gl.ARRAY_BUFFER, rainSwarm.renderData, gl.STREAM_DRAW);
            gl.bindBuffer(gl.ARRAY_BUFFER, null);
            this.rainParticleInstanceCount = rainSwarm.activeCount;
        }
        else
        {
            this.rainParticleInstanceCount = 0;
        }

        const sdf = simulator.sdf;
        const b = sdf.bounds;
        this.simVolMin[0] = b.minX;
        this.simVolMin[1] = b.minY;
        this.simVolMin[2] = b.minZ;
        this.simVolMax[0] = b.minX + (sdf.nx - 1) * sdf.voxelSize;
        this.simVolMax[1] = b.minY + (sdf.ny - 1) * sdf.voxelSize;
        this.simVolMax[2] = b.minZ + (sdf.nz - 1) * sdf.voxelSize;
        this.simVoxelSize = sdf.voxelSize;
        this.hasSimVolume = true;
        this.hasSimChanges = Boolean(simulator.hasSimulatedChanges);

        const dimsChanged =
            this.simVolDims[0] !== sdf.nx ||
            this.simVolDims[1] !== sdf.ny ||
            this.simVolDims[2] !== sdf.nz;

        const slice = simulator.consumeGpuUploadSlice();
        if (!slice && !dimsChanged) return;

        gl.bindTexture(gl.TEXTURE_3D, this.simVolTex);
        if (dimsChanged || (slice && slice.full))
        {
            this.simVolDims[0] = sdf.nx;
            this.simVolDims[1] = sdf.ny;
            this.simVolDims[2] = sdf.nz;
            gl.texImage3D(
                gl.TEXTURE_3D,
                0,
                gl.RGBA16F,
                sdf.nx,
                sdf.ny,
                sdf.nz,
                0,
                gl.RGBA,
                gl.FLOAT,
                simulator.gpuVolData
            );
        }
        else if (slice && slice.zCount > 0)
        {
            gl.texSubImage3D(
                gl.TEXTURE_3D,
                0,
                0,
                0,
                slice.z0,
                slice.nx,
                slice.ny,
                slice.zCount,
                gl.RGBA,
                gl.FLOAT,
                slice.data
            );
        }
        gl.bindTexture(gl.TEXTURE_3D, null);
    }

    setWindDebugConfig(cfg = {})
    {
        Object.assign(this.windDebugConfig, cfg);
    }

    frameStack()
    {
        if (!this.compiledStack) return;
        const b = this.compiledStack.bounds;
        this.target = [
            (b.minX + b.maxX) * 0.5,
            b.minY > 0.2 ? (b.minY * 0.35 + b.maxY * 0.50) : (b.minY + b.maxY) * 0.42,
            (b.minZ + b.maxZ) * 0.5
        ];
        const span = Math.max(3.5, b.maxX - b.minX, Math.max(b.maxY, b.maxY - b.minY), b.maxZ - b.minZ);
        this.distance = span * 1.38;
        this.yaw = 0.52;
        this.pitch = 0.28;
    }

    setActiveLayer(layer)
    {
        const prevId = this.activeLayer?.id || '';
        this.activeLayer = layer || null;
        const knots = layer?.generator?.knots;
        if (Array.isArray(knots) && knots.length > 0)
        {
            this.selectedKnotIndex = clamp(this.selectedKnotIndex, 0, knots.length - 1);
        }
        else
        {
            this.selectedKnotIndex = 0;
        }

        if (layer?.type === 'sculpt_layer' && layer.params)
        {
            this.setSculptBrushPreview(layer.params);
        }

        // Refresh Boolean selection highlight flag in `boolVolTex` when active layer changes
        const nextId = this.activeLayer?.id || '';
        if (prevId !== nextId && this.hasBooleanLayers && this.compiledStack && this.gl && this.gpuVolBakeSupported)
        {
            this._refreshBooleanGhostSelection();
        }
    }

    _refreshBooleanGhostSelection()
    {
        if (!this.compiledStack || !this.gl || !this.hasBooleanLayers) return;
        const gl = this.gl;
        const boolLayers = this.compiledStack.compiledLayers.filter(l => l.isBoolean);
        if (!boolLayers.length) return;
        const selId = this.activeLayer?.id || '';
        const data = new Float32Array(boolLayers.length * 8);
        for (let i = 0; i < boolLayers.length; i++)
        {
            const bl = boolLayers[i];
            const off = i * 8;
            data[off + 0] = bl.blockStart;
            data[off + 1] = bl.blockCount;
            data[off + 2] = bl.combineOp;
            data[off + 3] = bl.id === selId ? 1.0 : 0.0;
            data[off + 4] = bl.color[0];
            data[off + 5] = bl.color[1];
            data[off + 6] = bl.color[2];
            data[off + 7] = bl.intraBlend;
        }
        gl.bindTexture(gl.TEXTURE_2D, this.boolLayerTex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, 2, boolLayers.length, 0, gl.RGBA, gl.FLOAT, data);

        gl.bindFramebuffer(gl.FRAMEBUFFER, this.bakeFbo);
        gl.viewport(0, 0, this.volRes, this.volRes);
        gl.disable(gl.DEPTH_TEST);
        gl.disable(gl.BLEND);
        gl.bindVertexArray(this.emptyVao);
        this._bakePlainSubpass(this.boolVolTex, this.sdfVolScratchA, false, 0, boolLayers.length, false, true);
        gl.activeTexture(gl.TEXTURE3);
        gl.bindTexture(gl.TEXTURE_3D, null);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, null);
        gl.bindVertexArray(null);
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    }

    setShowBooleanGhosts(visible)
    {
        this.showBooleanGhosts = !!visible;
    }

    setSculptBrushPreview(params = {})
    {
        if (!params) return;
        if (params.brushOp !== undefined) this.sculptBrushPreview.brushOp = params.brushOp;
        if (params.brushPolarity !== undefined) this.sculptBrushPreview.brushPolarity = params.brushPolarity;
        if (params.brushRadius !== undefined) this.sculptBrushPreview.brushRadius = clamp(Number(params.brushRadius) || 0.78, 0.08, 6.0);
        if (params.brushStrength !== undefined) this.sculptBrushPreview.brushStrength = clamp(Number(params.brushStrength) || 0.58, 0.02, 1.0);
        if (params.brushHardness !== undefined) this.sculptBrushPreview.brushHardness = clamp(Number(params.brushHardness) ?? 0.42, 0.0, 1.0);
        if (params.strokeSpacing !== undefined) this.sculptBrushPreview.strokeSpacing = clamp(Number(params.strokeSpacing) || 0.28, 0.08, 0.85);
        if (params.symmetryMode !== undefined) this.sculptBrushPreview.symmetryMode = params.symmetryMode;
    }

    _getEffectiveSculptOp(shiftDown = false, invertDown = false)
    {
        const bp = this.sculptBrushPreview;
        return resolveRock2EffectiveSculptOp(bp.brushOp || 'add', bp.brushPolarity || 'add', shiftDown, invertDown);
    }

    _getSculptProximityRadius(effOp)
    {
        // Erase, Carve, and Deflate (-) capture floating SDF fragments anywhere inside the 3D brush cylinder!
        if (effOp === 'erase' || effOp === 'carve' || effOp === 'deflate')
        {
            return clamp(this.sculptBrushPreview.brushRadius ?? 0.78, 0.12, 6.0);
        }
        return 0.0;
    }

    _getLayerTransform(layer)
    {
        const p = layer?.params || {};
        const R = buildRock2EulerMatrix3(p.yawDeg ?? 0, p.pitchDeg ?? 0, p.rollDeg ?? 0);
        const pivot = [p.posX ?? 0.0, p.posY ?? 0.0, p.posZ ?? 0.0];
        const upW = [R[1], R[4], R[7]];
        return { R, pivot, upW };
    }

    _projectWorldPoint(wx, wy, wz, cam, cssW, cssH)
    {
        const dx = wx - cam.camPos[0];
        const dy = wy - cam.camPos[1];
        const dz = wz - cam.camPos[2];
        const zCam = dx * cam.fwd[0] + dy * cam.fwd[1] + dz * cam.fwd[2];
        if (zCam <= 0.14) return null;

        const xCam = dx * cam.right[0] + dy * cam.right[1] + dz * cam.right[2];
        const yCam = dx * cam.up[0]    + dy * cam.up[1]    + dz * cam.up[2];
        const aspect = cssW / Math.max(1, cssH);
        const ndcX = xCam / (zCam * 0.44 * aspect);
        const ndcY = yCam / (zCam * 0.44);

        return {
            sx: (ndcX * 0.5 + 0.5) * cssW,
            sy: (0.5 - ndcY * 0.5) * cssH,
            depth: zCam
        };
    }

    _screenRay(clientX, clientY)
    {
        const rect = this.canvas.getBoundingClientRect();
        const cssW = Math.max(1, rect.width);
        const cssH = Math.max(1, rect.height);
        const sx = clientX - rect.left;
        const sy = clientY - rect.top;
        const ndcX = (sx / cssW) * 2.0 - 1.0;
        const ndcY = 1.0 - (sy / cssH) * 2.0;
        const aspect = cssW / cssH;

        const cam = this._computeCameraBasis();
        const u = ndcX * aspect * 0.44;
        const v = ndcY * 0.44;
        let rdx = cam.fwd[0] + u * cam.right[0] + v * cam.up[0];
        let rdy = cam.fwd[1] + u * cam.right[1] + v * cam.up[1];
        let rdz = cam.fwd[2] + u * cam.right[2] + v * cam.up[2];
        const rl = Math.hypot(rdx, rdy, rdz) || 1;
        rdx /= rl; rdy /= rl; rdz /= rl;

        return { ro: cam.camPos, rd: [rdx, rdy, rdz], sx, sy, cssW, cssH, cam };
    }

    _intersectHorizontalPlane(clientX, clientY, anchorW, upW)
    {
        const { ro, rd, cam } = this._screenRay(clientX, clientY);
        let nx = upW[0], ny = upW[1], nz = upW[2];
        let denom = rd[0] * nx + rd[1] * ny + rd[2] * nz;
        if (Math.abs(denom) < 0.06)
        {
            // Grazing-angle fallback onto view-aligned plane
            nx = -cam.fwd[0]; ny = -cam.fwd[1]; nz = -cam.fwd[2];
            denom = rd[0] * nx + rd[1] * ny + rd[2] * nz;
            if (Math.abs(denom) < 1e-5) return anchorW;
        }
        const t = ((anchorW[0] - ro[0]) * nx + (anchorW[1] - ro[1]) * ny + (anchorW[2] - ro[2]) * nz) / denom;
        const tClamped = clamp(t, 0.15, 160.0);
        return [ro[0] + rd[0] * tClamped, ro[1] + rd[1] * tClamped, ro[2] + rd[2] * tClamped];
    }

    _intersectVerticalAxis(clientX, clientY, anchorW, upW)
    {
        const { ro, rd } = this._screenRay(clientX, clientY);
        const vx = ro[0] - anchorW[0], vy = ro[1] - anchorW[1], vz = ro[2] - anchorW[2];
        const proj = vx * upW[0] + vy * upW[1] + vz * upW[2];
        let pnx = vx - upW[0] * proj;
        let pny = vy - upW[1] * proj;
        let pnz = vz - upW[2] * proj;
        const pl = Math.hypot(pnx, pny, pnz);
        if (pl < 1e-4) return 0.0;
        pnx /= pl; pny /= pl; pnz /= pl;

        const denom = rd[0] * pnx + rd[1] * pny + rd[2] * pnz;
        if (Math.abs(denom) < 1e-4) return 0.0;
        const t = ((anchorW[0] - ro[0]) * pnx + (anchorW[1] - ro[1]) * pny + (anchorW[2] - ro[2]) * pnz) / denom;
        const tClamped = clamp(t, 0.15, 160.0);
        const hx = ro[0] + rd[0] * tClamped - anchorW[0];
        const hy = ro[1] + rd[1] * tClamped - anchorW[1];
        const hz = ro[2] + rd[2] * tClamped - anchorW[2];
        return hx * upW[0] + hy * upW[1] + hz * upW[2];
    }

    setGizmoToolMode(mode = 'path')
    {
        const valid = (mode === 'translate' || mode === 'rotate' || mode === 'scale' || mode === 'sculpt') ? mode : 'path';
        this.gizmoToolMode = valid;
        if (valid !== 'sculpt')
        {
            this._sculptHover = null;
            this._sculptDrag = null;
        }
    }

    _projectRayOntoWorldAxis(clientX, clientY, originW, axisW)
    {
        const { ro, rd } = this._screenRay(clientX, clientY);
        const w0x = ro[0] - originW[0];
        const w0y = ro[1] - originW[1];
        const w0z = ro[2] - originW[2];
        const b = axisW[0] * rd[0] + axisW[1] * rd[1] + axisW[2] * rd[2];
        const d = axisW[0] * w0x + axisW[1] * w0y + axisW[2] * w0z;
        const e = rd[0] * w0x + rd[1] * w0y + rd[2] * w0z;
        const denom = 1.0 - b * b;
        if (denom < 1e-4) return 0.0;
        return clamp((d - b * e) / denom, -80.0, 80.0);
    }

    _pickHandleAt(sx, sy)
    {
        if (!this.showGizmos) return null;
        let best = null;
        let bestDist = 1e9;
        for (let i = 0; i < this._screenHandles.length; i++)
        {
            const h = this._screenHandles[i];
            const d = Math.hypot(sx - h.sx, sy - h.sy);
            if (d <= h.hitRadius && d < bestDist)
            {
                bestDist = d;
                best = h;
            }
        }
        if (best) return best;

        // Also allow clicking anywhere along a 3D rotation gimbal ring
        for (let i = 0; i < this._screenRotateSegs.length; i++)
        {
            const seg = this._screenRotateSegs[i];
            const abx = seg.x1 - seg.x0, aby = seg.y1 - seg.y0;
            const len2 = abx * abx + aby * aby;
            const f = len2 > 1e-4 ? clamp(((sx - seg.x0) * abx + (sy - seg.y0) * aby) / len2, 0.0, 1.0) : 0.0;
            const px = seg.x0 + abx * f;
            const py = seg.y0 + aby * f;
            const d = Math.hypot(sx - px, sy - py);
            if (d <= 9.5 && d < bestDist)
            {
                bestDist = d;
                best = {
                    id: `rot_seg_${seg.rotKey}`,
                    kind: seg.handleKind || 'trs_rotate',
                    rotKey: seg.rotKey,
                    centerWorld: seg.centerWorld,
                    strikeVec: seg.strikeVec || null,
                    planeUpW: seg.planeUpW || null,
                    sx: px,
                    sy: py,
                    hitRadius: 10,
                    anchorWorld: [
                        seg.w0[0] + (seg.w1[0] - seg.w0[0]) * f,
                        seg.w0[1] + (seg.w1[1] - seg.w0[1]) * f,
                        seg.w0[2] + (seg.w1[2] - seg.w0[2]) * f
                    ]
                };
            }
        }
        return best;
    }

    _pickSplineCurveSegmentAt(sx, sy, maxDistPx = 13)
    {
        if (!this.showGizmos || !this._screenSplineSegs.length) return null;
        let best = null;
        let bestD = maxDistPx;
        for (let i = 0; i < this._screenSplineSegs.length; i++)
        {
            const seg = this._screenSplineSegs[i];
            const abx = seg.x1 - seg.x0, aby = seg.y1 - seg.y0;
            const len2 = abx * abx + aby * aby;
            const f = len2 > 1e-4 ? clamp(((sx - seg.x0) * abx + (sy - seg.y0) * aby) / len2, 0.0, 1.0) : 0.0;
            const px = seg.x0 + abx * f;
            const py = seg.y0 + aby * f;
            const d = Math.hypot(sx - px, sy - py);
            if (d < bestD)
            {
                bestD = d;
                best = {
                    px, py,
                    insertIndex: seg.segIndex + 1,
                    localPt: [
                        seg.l0[0] + (seg.l1[0] - seg.l0[0]) * f,
                        seg.l0[1] + (seg.l1[1] - seg.l0[1]) * f,
                        seg.l0[2] + (seg.l1[2] - seg.l0[2]) * f
                    ],
                    scale: seg.s0 + (seg.s1 - seg.s0) * f
                };
            }
        }
        return best;
    }

    _bindPointerEvents()
    {
        let camDragging = false;
        let panMode = false;
        let lastX = 0, lastY = 0;
        let downClientX = 0, downClientY = 0;
        let clickCandidate = false;

        this.canvas.addEventListener('contextmenu', e => e.preventDefault());

        this.canvas.addEventListener('dblclick', e =>
        {
            const effMode = (this.gizmoToolMode === 'path' && this.activeLayer?.generator?.type !== 'none') ? 'path' : this.gizmoToolMode;
            if (!this.showGizmos || effMode !== 'path' || !this.activeLayer || this.activeLayer.generator?.type !== 'spline') return;
            const rect = this.canvas.getBoundingClientRect();
            const sx = e.clientX - rect.left;
            const sy = e.clientY - rect.top;
            if (this._pickHandleAt(sx, sy)) return;

            const hit = this._pickSplineCurveSegmentAt(sx, sy, 16);
            if (!hit) return;

            const g = this.activeLayer.generator;
            g.knots = normalizeSplineKnots(g.knots);
            if (g.knots.length >= 20) return;

            this.callbacks.onBeforeGizmoEdit?.();
            const insIdx = clamp(hit.insertIndex, 1, g.knots.length);
            g.knots.splice(insIdx, 0, {
                x: Number(hit.localPt[0].toFixed(3)),
                y: Number(hit.localPt[1].toFixed(3)),
                z: Number(hit.localPt[2].toFixed(3)),
                scale: Number(hit.scale.toFixed(2))
            });
            this.selectedKnotIndex = insIdx;
            this.callbacks.onLiveGizmoEdit?.();
            this.callbacks.onCommitGizmoEdit?.();
        });

        this.canvas.addEventListener('pointerdown', e =>
        {
            const rect = this.canvas.getBoundingClientRect();
            const sx = e.clientX - rect.left;
            const sy = e.clientY - rect.top;
            downClientX = e.clientX;
            downClientY = e.clientY;
            clickCandidate = (e.button === 0 && !e.altKey && !e.shiftKey && this.gizmoToolMode !== 'sculpt');

            // 3D Pure-SDF Brush Sculpting Stroke Start (`gizmoToolMode === 'sculpt'`)
            if (e.button === 0 && !e.altKey && this.gizmoToolMode === 'sculpt' && this.compiledStack)
            {
                const opOverride = this._getEffectiveSculptOp(!!e.shiftKey, !!(e.ctrlKey || e.metaKey));
                const proxR = this._getSculptProximityRadius(opOverride);
                const { ro, rd } = this._screenRay(e.clientX, e.clientY);
                const hit = pickRock2SculptHitAtRay(this.compiledStack, ro, rd, { proximityRadius: proxR });
                if (hit)
                {
                    this._sculptHover = hit;
                    const strokeCtx = this.callbacks.onSculptStrokeStart?.() || {};
                    const strokeId = strokeCtx.strokeId ?? Math.floor(Math.random() * 1e9);
                    this._sculptDrag = {
                        strokeId,
                        opOverride,
                        lastT: hit.distance,
                        lastPt: [hit.hitPoint[0], hit.hitPoint[1], hit.hitPoint[2]]
                    };
                    this.callbacks.onSculptDab?.({
                        x: hit.hitPoint[0], y: hit.hitPoint[1], z: hit.hitPoint[2],
                        nx: hit.normal[0],  ny: hit.normal[1],  nz: hit.normal[2],
                        tx: 1.0, tz: 0.0,
                        strokeId,
                        op: opOverride,
                        opOverride
                    });
                    this.canvas.setPointerCapture?.(e.pointerId);
                    return;
                }
            }

            if (e.button === 0 && !e.altKey && this.showGizmos && this.activeLayer && this.activeLayer.enabled)
            {
                const hit = this._pickHandleAt(sx, sy);
                if (hit)
                {
                    clickCandidate = false;
                    if (hit.kind === 'select_instance')
                    {
                        this.selectedInstanceIndex = hit.instanceIndex;
                        this.callbacks.onSelectInstance?.(this.activeLayer.id, hit.instanceIndex);
                        return;
                    }
                    if (hit.knotIndex !== undefined)
                    {
                        this.selectedKnotIndex = hit.knotIndex;
                    }
                    const { R, pivot, upW } = this._getLayerTransform(this.activeLayer);
                    const anchorW = hit.anchorWorld;
                    const p = this.activeLayer.params || {};
                    const g = this.activeLayer.generator;
                    const instIndex = (g && g.type !== 'none' && this.selectedInstanceIndex >= 0)
                        ? this.selectedInstanceIndex
                        : -1;
                    const compLayer = this.compiledStack?.compiledLayers?.find(c => c.id === this.activeLayer.id);
                    const instEntry = instIndex >= 0 ? compLayer?.instanceBounds?.[instIndex] : null;
                    const startOv = (instIndex >= 0 && g)
                        ? JSON.parse(JSON.stringify(getOrCreateRock2InstanceOverride(g, instIndex)))
                        : null;

                    let startAxisS = 0.0;
                    if (hit.axisVec)
                    {
                        startAxisS = this._projectRayOntoWorldAxis(e.clientX, e.clientY, hit.centerWorld || anchorW, hit.axisVec);
                    }

                    const startHitW = hit.axis === 'y'
                        ? anchorW
                        : this._intersectHorizontalPlane(e.clientX, e.clientY, anchorW, hit.planeUpW || upW);
                    const startAxisH = hit.axis === 'y'
                        ? this._intersectVerticalAxis(e.clientX, e.clientY, anchorW, upW)
                        : 0.0;

                    let rotMeta = null;
                    if (hit.kind === 'trs_rotate')
                    {
                        const cam = this._computeCameraBasis();
                        const cssW = Math.max(1, rect.width);
                        const cssH = Math.max(1, rect.height);
                        const cW = hit.centerWorld || pivot;
                        const cScr = this._projectWorldPoint(cW[0], cW[1], cW[2], cam, cssW, cssH) || { sx, sy };

                        if (instIndex >= 0 && instEntry && startOv)
                        {
                            const rawEuler = instEntry.rawEuler || [0, 0, 0];
                            const curWRot = instEntry.worldR || R;
                            const curWPivot = instEntry.worldPivot || cW;
                            const localInstCenter = inverseRock2Vector(
                                curWRot,
                                cW[0] - curWPivot[0],
                                cW[1] - curWPivot[1],
                                cW[2] - curWPivot[2]
                            );
                            const localGrab = inverseRock2Vector(
                                curWRot,
                                anchorW[0] - cW[0],
                                anchorW[1] - cW[1],
                                anchorW[2] - cW[2]
                            );

                            const deltaMap = { yawDeg: 'yawDelta', pitchDeg: 'pitchDelta', rollDeg: 'rollDelta' };
                            const dKey = deltaMap[hit.rotKey] || 'yawDelta';
                            const testDelta = {
                                yawDelta: startOv.yawDelta ?? 0,
                                pitchDelta: startOv.pitchDelta ?? 0,
                                rollDelta: startOv.rollDelta ?? 0
                            };
                            testDelta[dKey] += 1.0;

                            const testInstR = buildRock2EulerMatrix3(
                                rawEuler[0] + testDelta.yawDelta,
                                clamp(rawEuler[1] + testDelta.pitchDelta, -89, 89),
                                clamp(rawEuler[2] + testDelta.rollDelta, -89, 89)
                            );
                            const R1 = mulRock2Mat3(R, testInstR);
                            const p1W = forwardRock2Point(R1, cW, localGrab[0], localGrab[1], localGrab[2]);
                            const s0 = this._projectWorldPoint(anchorW[0], anchorW[1], anchorW[2], cam, cssW, cssH) || { sx, sy };
                            const s1 = this._projectWorldPoint(p1W[0], p1W[1], p1W[2], cam, cssW, cssH) || { sx: sx + 1, sy };

                            const vx = s1.sx - s0.sx, vy = s1.sy - s0.sy;
                            const vl = Math.hypot(vx, vy) || 1;
                            const crossVal = (s0.sx - cScr.sx) * vy - (s0.sy - cScr.sy) * vx;
                            const startAng = Math.atan2(sy - cScr.sy, sx - cScr.sx);

                            rotMeta = {
                                isInstance: true,
                                dKey,
                                rawEuler: [rawEuler[0], rawEuler[1], rawEuler[2]],
                                startWorldPivot: [curWPivot[0], curWPivot[1], curWPivot[2]],
                                localCenter: localInstCenter,
                                centerW: cW,
                                centerScr: cScr,
                                startSx: sx,
                                startSy: sy,
                                prevAng: startAng,
                                accumRad: 0.0,
                                crossVal,
                                crossSign: crossVal >= 0 ? 1.0 : -1.0,
                                tangentPx: [vx / vl, vy / vl]
                            };
                        }
                        else
                        {
                            const localCenter = inverseRock2Vector(R, cW[0] - pivot[0], cW[1] - pivot[1], cW[2] - pivot[2]);
                            const localGrab = inverseRock2Vector(R, anchorW[0] - cW[0], anchorW[1] - cW[1], anchorW[2] - cW[2]);

                            const testParams = {
                                yawDeg: p.yawDeg ?? 0,
                                pitchDeg: p.pitchDeg ?? 0,
                                rollDeg: p.rollDeg ?? 0
                            };
                            testParams[hit.rotKey] += 1.0;
                            const R1 = buildRock2EulerMatrix3(testParams.yawDeg, testParams.pitchDeg, testParams.rollDeg);
                            const p1W = forwardRock2Point(R1, cW, localGrab[0], localGrab[1], localGrab[2]);
                            const s0 = this._projectWorldPoint(anchorW[0], anchorW[1], anchorW[2], cam, cssW, cssH) || { sx, sy };
                            const s1 = this._projectWorldPoint(p1W[0], p1W[1], p1W[2], cam, cssW, cssH) || { sx: sx + 1, sy };

                            const vx = s1.sx - s0.sx, vy = s1.sy - s0.sy;
                            const vl = Math.hypot(vx, vy) || 1;
                            const crossVal = (s0.sx - cScr.sx) * vy - (s0.sy - cScr.sy) * vx;
                            const startAng = Math.atan2(sy - cScr.sy, sx - cScr.sx);

                            rotMeta = {
                                isInstance: false,
                                centerW: cW,
                                centerScr: cScr,
                                localCenter,
                                startSx: sx,
                                startSy: sy,
                                prevAng: startAng,
                                accumRad: 0.0,
                                crossVal,
                                crossSign: crossVal >= 0 ? 1.0 : -1.0,
                                tangentPx: [vx / vl, vy / vl]
                            };
                        }
                    }

                    this._gizmoDrag = {
                        handle: hit,
                        layer: this.activeLayer,
                        instIndex,
                        startOv,
                        R, pivot, upW,
                        anchorW,
                        startHitW,
                        startAxisH,
                        startAxisS,
                        startSx: sx,
                        startSy: sy,
                        rotMeta,
                        startSnapshotTaken: false,
                        moved: false,
                        startValues: JSON.parse(JSON.stringify(this.activeLayer.generator || {})),
                        startParams: JSON.parse(JSON.stringify(this.activeLayer.params || {}))
                    };
                    this.canvas.style.cursor = 'grabbing';
                    this.canvas.setPointerCapture(e.pointerId);
                    this.callbacks.onCommitGizmoEdit?.();
                    return;
                }
            }

            camDragging = true;
            panMode = (e.button === 1) || e.shiftKey;
            lastX = e.clientX;
            lastY = e.clientY;
            this.canvas.setPointerCapture(e.pointerId);
        });

        this.canvas.addEventListener('pointermove', e =>
        {
            this._sculptModDown.shift = !!e.shiftKey;
            this._sculptModDown.ctrl  = !!(e.ctrlKey || e.metaKey);

            if (this._sculptDrag && this.compiledStack)
            {
                const curOp = this._sculptDrag.opOverride;
                const proxR = this._getSculptProximityRadius(curOp);
                const { ro, rd } = this._screenRay(e.clientX, e.clientY);
                let hit = pickRock2SculptHitAtRay(this.compiledStack, ro, rd, { proximityRadius: proxR });
                if (hit)
                {
                    this._sculptDrag.lastT = hit.distance;
                }
                else if (curOp === 'erase' && Number.isFinite(this._sculptDrag.lastT))
                {
                    // Keep the 3D Erase cursor smoothly visible across empty air while sweeping between floating SDF crumbs!
                    const tSweep = this._sculptDrag.lastT;
                    this._sculptHover = {
                        hitPoint: [ro[0] + rd[0] * tSweep, ro[1] + rd[1] * tSweep, ro[2] + rd[2] * tSweep],
                        normal: [-rd[0], -rd[1], -rd[2]],
                        distance: tSweep,
                        isProximityHit: true
                    };
                    return;
                }

                this._sculptHover = hit;
                if (hit)
                {
                    const lp = this._sculptDrag.lastPt;
                    const dx3 = hit.hitPoint[0] - lp[0];
                    const dy3 = hit.hitPoint[1] - lp[1];
                    const dz3 = hit.hitPoint[2] - lp[2];
                    const dist3 = Math.hypot(dx3, dy3, dz3);
                    const minSpacing = curOp === 'erase'
                        ? Math.max(0.03, (this.sculptBrushPreview.brushRadius || 0.78) * 0.22)
                        : Math.max(0.035, (this.sculptBrushPreview.brushRadius || 0.78) * (this.sculptBrushPreview.strokeSpacing || 0.28));
                    if (dist3 >= minSpacing || hit.isProximityHit)
                    {
                        const tLen = Math.hypot(dx3, dz3);
                        const tx = tLen > 1e-4 ? (dx3 / tLen) : 1.0;
                        const tz = tLen > 1e-4 ? (dz3 / tLen) : 0.0;
                        this._sculptDrag.lastPt = [hit.hitPoint[0], hit.hitPoint[1], hit.hitPoint[2]];
                        this.callbacks.onSculptDab?.({
                            x: hit.hitPoint[0], y: hit.hitPoint[1], z: hit.hitPoint[2],
                            nx: hit.normal[0],  ny: hit.normal[1],  nz: hit.normal[2],
                            tx, tz,
                            strokeId: this._sculptDrag.strokeId,
                            op: curOp,
                            opOverride: curOp
                        });
                    }
                }
                return;
            }

            if (this._gizmoDrag)
            {
                const dg = this._gizmoDrag;
                const g = dg.layer.generator;
                const p = dg.layer.params;
                if (!p) return;

                if (!dg.startSnapshotTaken)
                {
                    this.callbacks.onBeforeGizmoEdit?.();
                    dg.startSnapshotTaken = true;
                }
                dg.moved = true;

                const h = dg.handle;
                const sv = dg.startValues;
                const sp = dg.startParams;
                const rect = this.canvas.getBoundingClientRect();
                const sx = e.clientX - rect.left;
                const sy = e.clientY - rect.top;

                // --- 3D FAULT PLANE MODIFIER GIZMO HANDLERS (D1: `split_fault`) ---
                if (h.kind === 'fault_origin_xz')
                {
                    const hitW = this._intersectHorizontalPlane(e.clientX, e.clientY, dg.anchorW, [0, 1, 0]);
                    p.originX = Number(clamp((sp.originX ?? 0) + (hitW[0] - dg.startHitW[0]), -24.0, 24.0).toFixed(3));
                    p.originZ = Number(clamp((sp.originZ ?? 0) + (hitW[2] - dg.startHitW[2]), -24.0, 24.0).toFixed(3));
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }
                if (h.kind === 'fault_origin_y')
                {
                    const curS = this._projectRayOntoWorldAxis(e.clientX, e.clientY, h.centerWorld || dg.anchorW, [0, 1, 0]);
                    p.originY = Number(clamp((sp.originY ?? 1.8) + (curS - dg.startAxisS), -8.0, 24.0).toFixed(3));
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }
                if (h.kind === 'fault_move_axis')
                {
                    const curS = this._projectRayOntoWorldAxis(e.clientX, e.clientY, h.centerWorld || dg.anchorW, h.axisVec);
                    const ds = curS - dg.startAxisS;
                    p.originX = Number(clamp((sp.originX ?? 0) + h.axisVec[0] * ds, -24.0, 24.0).toFixed(3));
                    p.originY = Number(clamp((sp.originY ?? 1.8) + h.axisVec[1] * ds, -8.0, 24.0).toFixed(3));
                    p.originZ = Number(clamp((sp.originZ ?? 0) + h.axisVec[2] * ds, -24.0, 24.0).toFixed(3));
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }
                if (h.kind === 'fault_normal_aim')
                {
                    const cW = h.centerWorld || [sp.originX ?? 0, sp.originY ?? 1.8, sp.originZ ?? 0];
                    const hitW = this._intersectHorizontalPlane(e.clientX, e.clientY, dg.anchorW, h.planeUpW || [0, 1, 0]);
                    const tipX = dg.anchorW[0] + (hitW[0] - dg.startHitW[0]) - cW[0];
                    const tipY = Math.max(0.0, dg.anchorW[1] + (hitW[1] - dg.startHitW[1]) - cW[1]);
                    const tipZ = dg.anchorW[2] + (hitW[2] - dg.startHitW[2]) - cW[2];
                    const att = rock2FaultNormalToStrikeDip(tipX, tipY, tipZ);
                    p.strikeYawDeg = att.strikeYawDeg;
                    p.dipPitchDeg = att.dipPitchDeg;
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }
                if (h.kind === 'fault_strike_ring')
                {
                    const cW = h.centerWorld || [sp.originX ?? 0, sp.originY ?? 1.8, sp.originZ ?? 0];
                    const hitW = this._intersectHorizontalPlane(e.clientX, e.clientY, cW, [0, 1, 0]);
                    const a0 = Math.atan2(dg.startHitW[0] - cW[0], dg.startHitW[2] - cW[2]);
                    const a1 = Math.atan2(hitW[0] - cW[0], hitW[2] - cW[2]);
                    let dRad = a1 - a0;
                    if (dRad > Math.PI) dRad -= Math.PI * 2.0;
                    if (dRad < -Math.PI) dRad += Math.PI * 2.0;
                    let nextStrike = (sp.strikeYawDeg ?? 18.0) + dRad / DEG2RAD;
                    while (nextStrike > 180.0) nextStrike -= 360.0;
                    while (nextStrike < -180.0) nextStrike += 360.0;
                    p.strikeYawDeg = Number(nextStrike.toFixed(1));
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }
                if (h.kind === 'fault_dip_ring')
                {
                    const cW = h.centerWorld || [sp.originX ?? 0, sp.originY ?? 1.8, sp.originZ ?? 0];
                    const strikeV = h.strikeVec || [0, 0, 1];
                    const hAz = [strikeV[2], 0.0, -strikeV[0]];
                    const cam = this._computeCameraBasis();
                    const viewDot = Math.abs(cam.fwd[0] * strikeV[0] + cam.fwd[1] * strikeV[1] + cam.fwd[2] * strikeV[2]);
                    if (viewDot > 0.22)
                    {
                        const hitW = this._intersectHorizontalPlane(e.clientX, e.clientY, cW, strikeV);
                        const x0 = (dg.startHitW[0] - cW[0]) * hAz[0] + (dg.startHitW[2] - cW[2]) * hAz[2];
                        const y0 = -(dg.startHitW[1] - cW[1]);
                        const x1 = (hitW[0] - cW[0]) * hAz[0] + (hitW[2] - cW[2]) * hAz[2];
                        const y1 = -(hitW[1] - cW[1]);
                        let dRad = Math.atan2(y1, Math.max(0.05, x1)) - Math.atan2(y0, Math.max(0.05, x0));
                        if (dRad > Math.PI) dRad -= Math.PI * 2.0;
                        if (dRad < -Math.PI) dRad += Math.PI * 2.0;
                        p.dipPitchDeg = Number(clamp((sp.dipPitchDeg ?? 68.0) + dRad / DEG2RAD, 0.0, 90.0).toFixed(1));
                    }
                    else
                    {
                        const dyPx = sy - dg.startSy;
                        p.dipPitchDeg = Number(clamp((sp.dipPitchDeg ?? 68.0) + dyPx * 0.42, 0.0, 90.0).toFixed(1));
                    }
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }
                if (h.kind === 'fault_conj_angle')
                {
                    const dxPx = sx - dg.startSx;
                    p.conjugateAngleDeg = Number(clamp((sp.conjugateAngleDeg ?? 62.0) + dxPx * 0.45, 20.0, 150.0).toFixed(1));
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }
                if (h.kind === 'fault_slip_vec')
                {
                    const basis = computeRock2FaultBasis(sp.strikeYawDeg ?? 18.0, sp.dipPitchDeg ?? 68.0);
                    const hitW = this._intersectHorizontalPlane(e.clientX, e.clientY, dg.anchorW, basis.normal);
                    const invVis = 1.0 / Math.max(0.25, h.visScale || 1.0);
                    const wx = (hitW[0] - dg.startHitW[0]) * invVis;
                    const wy = (hitW[1] - dg.startHitW[1]) * invVis;
                    const wz = (hitW[2] - dg.startHitW[2]) * invVis;
                    const dStrike = wx * basis.strike[0] + wy * basis.strike[1] + wz * basis.strike[2];
                    const dDip    = wx * basis.dip[0]    + wy * basis.dip[1]    + wz * basis.dip[2];
                    p.strikeSlip = Number(clamp((sp.strikeSlip ?? 0.0) + dStrike, -6.0, 6.0).toFixed(3));
                    p.dipSlip    = Number(clamp((sp.dipSlip ?? 0.0)    + dDip,    -6.0, 6.0).toFixed(3));
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }
                if (h.kind === 'fault_heave_axis')
                {
                    const curS = this._projectRayOntoWorldAxis(e.clientX, e.clientY, h.centerWorld || dg.anchorW, h.axisVec);
                    const ds = (curS - dg.startAxisS) / Math.max(0.25, h.visScale || 1.0);
                    p.normalHeave = Number(clamp((sp.normalHeave ?? 0.0) + ds, -1.0, 6.0).toFixed(3));
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }
                if (h.kind === 'fault_hinge_tilt')
                {
                    const dPx = (sx - dg.startSx) * 0.35 - (sy - dg.startSy) * 0.25;
                    p.hingeTiltDeg = Number(clamp((sp.hingeTiltDeg ?? 0.0) + dPx, -65.0, 65.0).toFixed(1));
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }

                // --- WHOLE-LAYER OR PER-INSTANCE TRS TRANSFORM GIZMO HANDLERS ---
                const isInstEdit = dg.instIndex >= 0 && g && g.type !== 'none' && dg.startOv;
                const lSx = clamp(sp.scaleX ?? 1.0, 0.12, 8.0);
                const lSy = clamp(sp.scaleY ?? 1.0, 0.12, 8.0);
                const lSz = clamp(sp.scaleZ ?? 1.0, 0.12, 8.0);

                if (h.kind === 'trs_move_axis')
                {
                    const curS = this._projectRayOntoWorldAxis(e.clientX, e.clientY, h.centerWorld || dg.anchorW, h.axisVec);
                    const ds = curS - dg.startAxisS;
                    if (isInstEdit)
                    {
                        const ov = getOrCreateRock2InstanceOverride(g, dg.instIndex);
                        const dLoc = inverseRock2Vector(dg.R, h.axisVec[0] * ds, h.axisVec[1] * ds, h.axisVec[2] * ds);
                        ov.offsetX = Number(clamp((dg.startOv.offsetX ?? 0) + dLoc[0] / lSx, -28.0, 28.0).toFixed(3));
                        ov.offsetY = Number(clamp((dg.startOv.offsetY ?? 0) + dLoc[1] / lSy, -20.0, 28.0).toFixed(3));
                        ov.offsetZ = Number(clamp((dg.startOv.offsetZ ?? 0) + dLoc[2] / lSz, -28.0, 28.0).toFixed(3));
                    }
                    else
                    {
                        p.posX = Number(clamp((sp.posX ?? 0) + h.axisVec[0] * ds, -24.0, 24.0).toFixed(3));
                        p.posY = Number(clamp((sp.posY ?? 0) + h.axisVec[1] * ds, -12.0, 24.0).toFixed(3));
                        p.posZ = Number(clamp((sp.posZ ?? 0) + h.axisVec[2] * ds, -24.0, 24.0).toFixed(3));
                    }
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }
                if (h.kind === 'trs_move_xz')
                {
                    const hitW = this._intersectHorizontalPlane(e.clientX, e.clientY, dg.anchorW, [0, 1, 0]);
                    const dx = hitW[0] - dg.startHitW[0];
                    const dz = hitW[2] - dg.startHitW[2];
                    if (isInstEdit)
                    {
                        const ov = getOrCreateRock2InstanceOverride(g, dg.instIndex);
                        const dLoc = inverseRock2Vector(dg.R, dx, 0.0, dz);
                        ov.offsetX = Number(clamp((dg.startOv.offsetX ?? 0) + dLoc[0] / lSx, -28.0, 28.0).toFixed(3));
                        ov.offsetY = Number(clamp((dg.startOv.offsetY ?? 0) + dLoc[1] / lSy, -20.0, 28.0).toFixed(3));
                        ov.offsetZ = Number(clamp((dg.startOv.offsetZ ?? 0) + dLoc[2] / lSz, -28.0, 28.0).toFixed(3));
                    }
                    else
                    {
                        p.posX = Number(clamp((sp.posX ?? 0) + dx, -24.0, 24.0).toFixed(3));
                        p.posZ = Number(clamp((sp.posZ ?? 0) + dz, -24.0, 24.0).toFixed(3));
                    }
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }
                if (h.kind === 'trs_rotate' && dg.rotMeta)
                {
                    const rm = dg.rotMeta;
                    let deltaDeg = 0.0;
                    if (Math.abs(rm.crossVal) >= 1.5)
                    {
                        const curAng = Math.atan2(sy - rm.centerScr.sy, sx - rm.centerScr.sx);
                        const stepRad = Math.atan2(Math.sin(curAng - rm.prevAng), Math.cos(curAng - rm.prevAng));
                        rm.prevAng = curAng;
                        rm.accumRad += stepRad;
                        deltaDeg = (rm.accumRad / DEG2RAD) * rm.crossSign;
                    }
                    else
                    {
                        const dpx = (sx - rm.startSx) * rm.tangentPx[0] + (sy - rm.startSy) * rm.tangentPx[1];
                        deltaDeg = dpx * 0.75;
                    }

                    if (rm.isInstance && isInstEdit)
                    {
                        const ov = getOrCreateRock2InstanceOverride(g, dg.instIndex);
                        const dKey = rm.dKey;
                        let nextVal = (dg.startOv[dKey] ?? 0) + deltaDeg;
                        if (dKey === 'yawDelta')
                        {
                            while (nextVal > 180) nextVal -= 360;
                            while (nextVal < -180) nextVal += 360;
                        }
                        else
                        {
                            nextVal = clamp(nextVal, -89.0, 89.0);
                        }
                        ov[dKey] = Number(nextVal.toFixed(1));

                        // Keep individual rock #k anchored around its own 3D gizmo center!
                        const totYaw = rm.rawEuler[0] + (ov.yawDelta ?? 0);
                        const totPitch = clamp(rm.rawEuler[1] + (ov.pitchDelta ?? 0), -89, 89);
                        const totRoll = clamp(rm.rawEuler[2] + (ov.rollDelta ?? 0), -89, 89);
                        const newWorldR = mulRock2Mat3(dg.R, buildRock2EulerMatrix3(totYaw, totPitch, totRoll));
                        const rotOff = forwardRock2Point(newWorldR, [0, 0, 0], rm.localCenter[0], rm.localCenter[1], rm.localCenter[2]);
                        const targetWPivot = [
                            rm.centerW[0] - rotOff[0],
                            rm.centerW[1] - rotOff[1],
                            rm.centerW[2] - rotOff[2]
                        ];
                        const dPW = [
                            targetWPivot[0] - rm.startWorldPivot[0],
                            targetWPivot[1] - rm.startWorldPivot[1],
                            targetWPivot[2] - rm.startWorldPivot[2]
                        ];
                        const dLoc = inverseRock2Vector(dg.R, dPW[0], dPW[1], dPW[2]);
                        ov.offsetX = Number(clamp((dg.startOv.offsetX ?? 0) + dLoc[0] / lSx, -28.0, 28.0).toFixed(3));
                        ov.offsetY = Number(clamp((dg.startOv.offsetY ?? 0) + dLoc[1] / lSy, -20.0, 28.0).toFixed(3));
                        ov.offsetZ = Number(clamp((dg.startOv.offsetZ ?? 0) + dLoc[2] / lSz, -28.0, 28.0).toFixed(3));
                    }
                    else
                    {
                        let nextVal = (sp[h.rotKey] ?? 0) + deltaDeg;
                        if (h.rotKey === 'yawDeg')
                        {
                            while (nextVal > 180) nextVal -= 360;
                            while (nextVal < -180) nextVal += 360;
                        }
                        else
                        {
                            nextVal = clamp(nextVal, -89.0, 89.0);
                        }
                        p[h.rotKey] = Number(nextVal.toFixed(1));

                        // Keep rotation anchored cleanly around the 3D gizmo center
                        const newR = buildRock2EulerMatrix3(p.yawDeg ?? 0, p.pitchDeg ?? 0, p.rollDeg ?? 0);
                        const rotOff = forwardRock2Point(newR, [0, 0, 0], rm.localCenter[0], rm.localCenter[1], rm.localCenter[2]);
                        p.posX = Number(clamp(rm.centerW[0] - rotOff[0], -24.0, 24.0).toFixed(3));
                        p.posY = Number(clamp(rm.centerW[1] - rotOff[1], -12.0, 24.0).toFixed(3));
                        p.posZ = Number(clamp(rm.centerW[2] - rotOff[2], -24.0, 24.0).toFixed(3));
                    }
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }
                if (h.kind === 'trs_scale_axis')
                {
                    const curS = this._projectRayOntoWorldAxis(e.clientX, e.clientY, h.centerWorld || dg.anchorW, h.axisVec);
                    const ds = curS - dg.startAxisS;
                    const refLen = Math.max(0.5, h.gizmoLen ?? 1.5);
                    const factor = Math.max(0.12, 1.0 + ds / refLen);
                    if (isInstEdit)
                    {
                        const ov = getOrCreateRock2InstanceOverride(g, dg.instIndex);
                        const baseS = dg.startOv[h.scaleKey] ?? 1.0;
                        ov[h.scaleKey] = Number(clamp(baseS * factor, 0.15, 6.0).toFixed(3));
                    }
                    else
                    {
                        const baseS = sp[h.scaleKey] ?? 1.0;
                        p[h.scaleKey] = Number(clamp(baseS * factor, 0.15, 6.0).toFixed(3));
                    }
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }
                if (h.kind === 'trs_scale_uniform')
                {
                    const deltaPx = (sx - dg.startSx) - (sy - dg.startSy);
                    const factor = Math.exp(deltaPx * 0.0075);
                    if (isInstEdit)
                    {
                        const ov = getOrCreateRock2InstanceOverride(g, dg.instIndex);
                        ov.scaleX = Number(clamp((dg.startOv.scaleX ?? 1.0) * factor, 0.15, 6.0).toFixed(3));
                        ov.scaleY = Number(clamp((dg.startOv.scaleY ?? 1.0) * factor, 0.15, 6.0).toFixed(3));
                        ov.scaleZ = Number(clamp((dg.startOv.scaleZ ?? 1.0) * factor, 0.15, 6.0).toFixed(3));
                    }
                    else
                    {
                        p.scaleX = Number(clamp((sp.scaleX ?? 1.0) * factor, 0.15, 6.0).toFixed(3));
                        p.scaleY = Number(clamp((sp.scaleY ?? 1.0) * factor, 0.15, 6.0).toFixed(3));
                        p.scaleZ = Number(clamp((sp.scaleZ ?? 1.0) * factor, 0.15, 6.0).toFixed(3));
                    }
                    this.callbacks.onLiveGizmoEdit?.();
                    return;
                }

                // --- GENERATOR PATH / CLOUD / ARRAY / SPLATTER / SCATTER HANDLERS ---
                if (!g) return;

                if (h.axis === 'y')
                {
                    const curH = this._intersectVerticalAxis(e.clientX, e.clientY, dg.anchorW, dg.upW);
                    const dy = curH - dg.startAxisH;

                    if (h.kind === 'spline_knot_y' && Array.isArray(g.knots) && g.knots[h.knotIndex])
                    {
                        g.knots[h.knotIndex].y = clamp((sv.knots[h.knotIndex]?.y ?? 0) + dy, -6.0, 14.0);
                    }
                    else if (h.kind === 'array_start_y')
                    {
                        g.startY = clamp((sv.startY ?? 0) + dy, -6.0, 12.0);
                    }
                    else if (h.kind === 'array_end_y')
                    {
                        g.endY = clamp((sv.endY ?? 0) + dy, -6.0, 12.0);
                    }
                    else if (h.kind === 'cloud_center_y')
                    {
                        g.centerY = clamp((sv.centerY ?? 3.8) + dy, -2.0, 16.0);
                    }
                    else if (h.kind === 'cloud_spread_y')
                    {
                        g.spreadY = clamp((sv.spreadY ?? 2.1) + dy, 0.15, 10.0);
                    }
                }
                else
                {
                    const hitW = this._intersectHorizontalPlane(e.clientX, e.clientY, dg.anchorW, dg.upW);
                    const dLocal = inverseRock2Vector(
                        dg.R,
                        hitW[0] - dg.startHitW[0],
                        hitW[1] - dg.startHitW[1],
                        hitW[2] - dg.startHitW[2]
                    );
                    const dlx = dLocal[0];
                    const dlz = dLocal[2];

                    if (h.kind === 'spline_knot_xz' && Array.isArray(g.knots) && g.knots[h.knotIndex])
                    {
                        g.knots[h.knotIndex].x = clamp((sv.knots[h.knotIndex]?.x ?? 0) + dlx, -16.0, 16.0);
                        g.knots[h.knotIndex].z = clamp((sv.knots[h.knotIndex]?.z ?? 0) + dlz, -16.0, 16.0);
                    }
                    else if (h.kind === 'array_start_xz')
                    {
                        g.startX = clamp((sv.startX ?? -4.8) + dlx, -16.0, 16.0);
                        g.startZ = clamp((sv.startZ ?? 0.0) + dlz, -16.0, 16.0);
                    }
                    else if (h.kind === 'array_end_xz')
                    {
                        g.endX = clamp((sv.endX ?? 4.8) + dlx, -16.0, 16.0);
                        g.endZ = clamp((sv.endZ ?? 0.0) + dlz, -16.0, 16.0);
                    }
                    else if (h.kind === 'array_grid_x')
                    {
                        const nx = Math.max(2, Math.round(sv.countX ?? 3));
                        const baseHalf = ((nx - 1) * (sv.stepX ?? 2.4)) * 0.5;
                        const nextHalf = Math.max(0.25, baseHalf + dlx);
                        g.stepX = clamp((nextHalf * 2.0) / (nx - 1), 0.35, 8.0);
                    }
                    else if (h.kind === 'array_grid_z')
                    {
                        const nz = Math.max(2, Math.round(sv.countZ ?? 3));
                        const baseHalf = ((nz - 1) * (sv.stepZ ?? 2.4)) * 0.5;
                        const nextHalf = Math.max(0.25, baseHalf + dlz);
                        g.stepZ = clamp((nextHalf * 2.0) / (nz - 1), 0.35, 8.0);
                    }
                    else if (h.kind === 'array_hex_spacing')
                    {
                        const rings = Math.max(1, Math.round(sv.hexRings ?? 2));
                        const curLocal = inverseRock2Vector(dg.R, hitW[0] - dg.pivot[0], hitW[1] - dg.pivot[1], hitW[2] - dg.pivot[2]);
                        const rad = Math.max(0.35, Math.hypot(curLocal[0], curLocal[2]));
                        g.cellSpacing = clamp(rad / rings, 0.30, 4.5);
                    }
                    else if (h.kind === 'array_ring_radius')
                    {
                        const curLocal = inverseRock2Vector(dg.R, hitW[0] - dg.pivot[0], hitW[1] - dg.pivot[1], hitW[2] - dg.pivot[2]);
                        g.ringRadius = clamp(Math.hypot(curLocal[0], curLocal[2]), 0.5, 14.0);
                    }
                    else if (h.kind === 'splatter_radius')
                    {
                        const curLocal = inverseRock2Vector(dg.R, hitW[0] - dg.pivot[0], hitW[1] - dg.pivot[1], hitW[2] - dg.pivot[2]);
                        g.outerRadius = clamp(Math.hypot(curLocal[0], curLocal[2]), 0.5, 14.0);
                        if (g.splatterMode === 'talus_fan')
                        {
                            g.fanAzimuthDeg = Math.round(Math.atan2(curLocal[0], curLocal[2]) / DEG2RAD);
                        }
                    }
                    else if (h.kind === 'scatter_width')
                    {
                        const curLocal = inverseRock2Vector(dg.R, hitW[0] - dg.pivot[0], hitW[1] - dg.pivot[1], hitW[2] - dg.pivot[2]);
                        g.scatterWidth = clamp(Math.abs(curLocal[0]) * 2.0, 1.0, 22.0);
                    }
                    else if (h.kind === 'scatter_length')
                    {
                        const curLocal = inverseRock2Vector(dg.R, hitW[0] - dg.pivot[0], hitW[1] - dg.pivot[1], hitW[2] - dg.pivot[2]);
                        g.scatterLength = clamp(Math.abs(curLocal[2]) * 2.0, 1.0, 22.0);
                    }
                    else if (h.kind === 'cloud_center_xz')
                    {
                        g.centerX = clamp((sv.centerX ?? 0.0) + dlx, -16.0, 16.0);
                        g.centerZ = clamp((sv.centerZ ?? 0.0) + dlz, -16.0, 16.0);
                    }
                    else if (h.kind === 'cloud_radius_xz')
                    {
                        const curLocal = inverseRock2Vector(dg.R, hitW[0] - dg.pivot[0], hitW[1] - dg.pivot[1], hitW[2] - dg.pivot[2]);
                        const cx = sv.centerX ?? 0.0, cz = sv.centerZ ?? 0.0;
                        g.radiusXZ = clamp(Math.hypot(curLocal[0] - cx, curLocal[2] - cz), 0.4, 16.0);
                    }
                }

                this.callbacks.onLiveGizmoEdit?.();
                return;
            }

            if (!camDragging)
            {
                if (this.gizmoToolMode === 'sculpt' && this.compiledStack)
                {
                    const effOp = this._getEffectiveSculptOp(!!e.shiftKey, !!(e.ctrlKey || e.metaKey));
                    const proxR = this._getSculptProximityRadius(effOp);
                    const { ro, rd } = this._screenRay(e.clientX, e.clientY);
                    this._sculptHover = pickRock2SculptHitAtRay(this.compiledStack, ro, rd, { proximityRadius: proxR });
                    this._hoveredHandle = null;
                    this._hoveredCurveInsert = null;
                    this.canvas.style.cursor = this._sculptHover ? 'crosshair' : '';
                    return;
                }

                const rect = this.canvas.getBoundingClientRect();
                const sx = e.clientX - rect.left;
                const sy = e.clientY - rect.top;
                this._hoveredHandle = this._pickHandleAt(sx, sy);
                const effMode = (this.gizmoToolMode === 'path' && this.activeLayer?.generator?.type !== 'none') ? 'path' : this.gizmoToolMode;
                this._hoveredCurveInsert = (!this._hoveredHandle && effMode === 'path' && this.activeLayer?.generator?.type === 'spline')
                    ? this._pickSplineCurveSegmentAt(sx, sy, 13)
                    : null;

                if (this._hoveredHandle)
                {
                    this.canvas.style.cursor = this._hoveredHandle.axis === 'y' ? 'ns-resize' : 'grab';
                }
                else if (this._hoveredCurveInsert)
                {
                    this.canvas.style.cursor = 'copy';
                }
                else
                {
                    this.canvas.style.cursor = '';
                }
                return;
            }

            if (clickCandidate && Math.hypot(e.clientX - downClientX, e.clientY - downClientY) > 4.5)
            {
                clickCandidate = false;
            }

            const dx = e.clientX - lastX;
            const dy = e.clientY - lastY;
            lastX = e.clientX;
            lastY = e.clientY;

            if (panMode)
            {
                const scale = this.distance * 0.0014;
                const cy = Math.cos(this.yaw), sy = Math.sin(this.yaw);
                this.target[0] -= cy * dx * scale;
                this.target[2] += sy * dx * scale;
                this.target[1] += dy * scale;
            }
            else
            {
                this.yaw -= dx * 0.0065;
                this.pitch = clamp(this.pitch + dy * 0.0055, -0.25, 1.48);
            }
        });

        this.canvas.addEventListener('pointerleave', () =>
        {
            if (!this._sculptDrag) this._sculptHover = null;
        });

        const endDrag = e =>
        {
            if (this._sculptDrag)
            {
                this._sculptDrag = null;
                this.canvas.style.cursor = this._sculptHover ? 'crosshair' : '';
                this.callbacks.onSculptStrokeEnd?.();
                clickCandidate = false;
                camDragging = false;
                return;
            }

            if (this._gizmoDrag)
            {
                const wasMoved = this._gizmoDrag.moved;
                this._gizmoDrag = null;
                this.canvas.style.cursor = this._hoveredHandle ? 'grab' : '';
                if (wasMoved) this.callbacks.onCommitGizmoEdit?.();
            }
            else if (clickCandidate && e && e.type === 'pointerup' && Math.hypot(e.clientX - downClientX, e.clientY - downClientY) <= 4.5)
            {
                // Click-on-rock in 3D Viewport -> Sphere-trace Pure-SDF stack!
                // When Semi-Transparent Red Boolean Ghosts are shown, clicking a red boolean helper directly selects it!
                const { ro, rd } = this._screenRay(e.clientX, e.clientY);
                const picked = pickRock2LayerAtRay(this.compiledStack, ro, rd, {
                    pickBooleanGhosts: this.showBooleanGhosts
                });
                if (picked && picked.layerId)
                {
                    const isSameLayer = (picked.layerId === this.activeLayer?.id);
                    const isMulti = (picked.rawInstanceCount ?? 1) > 1;
                    const nextInst = (isMulti && (this.instancePickLock || isSameLayer))
                        ? (picked.instanceIndex ?? 0)
                        : -1;
                    this.selectedInstanceIndex = nextInst;
                    if (nextInst >= 0 && this.callbacks.onSelectInstance)
                    {
                        this.callbacks.onSelectInstance(picked.layerId, nextInst, picked.hitPoint);
                    }
                    else
                    {
                        this.callbacks.onSelectLayer?.(picked.layerId, picked.hitPoint);
                    }
                }
                else if (this.selectedInstanceIndex >= 0 && this.activeLayer)
                {
                    // Clicking empty floor/sky exits sub-rock mode back to Whole Layer
                    this.selectedInstanceIndex = -1;
                    this.callbacks.onSelectInstance?.(this.activeLayer.id, -1);
                }
            }
            clickCandidate = false;
            camDragging = false;
        };
        this.canvas.addEventListener('pointerup', endDrag);
        this.canvas.addEventListener('pointercancel', endDrag);

        this.canvas.addEventListener('wheel', e =>
        {
            e.preventDefault();
            const factor = Math.exp(e.deltaY * 0.0011);
            this.distance = clamp(this.distance * factor, 1.5, 65.0);
        }, { passive: false });
    }

    _computeCameraBasis()
    {
        const cp = Math.cos(this.pitch), sp = Math.sin(this.pitch);
        const sy = Math.sin(this.yaw), cy = Math.cos(this.yaw);
        const camPos = [
            this.target[0] + this.distance * cp * sy,
            this.target[1] + this.distance * sp,
            this.target[2] + this.distance * cp * cy
        ];
        const fx = this.target[0] - camPos[0];
        const fy = this.target[1] - camPos[1];
        const fz = this.target[2] - camPos[2];
        const fl = Math.hypot(fx, fy, fz) || 1;
        const fwd = [fx / fl, fy / fl, fz / fl];

        const rx = -fwd[2], rz = fwd[0];
        const rl = Math.hypot(rx, rz) || 1;
        const right = [rx / rl, 0, rz / rl];

        const up = [
            right[1] * fwd[2] - right[2] * fwd[1],
            right[2] * fwd[0] - right[0] * fwd[2],
            right[0] * fwd[1] - right[1] * fwd[0]
        ];
        return { camPos, fwd, right, up };
    }

    _buildViewProjMatrix(camPos, fwd, right, up, aspect)
    {
        const f = 1.0 / 0.44;
        const near = 0.12, far = 160.0;
        const nf = 1.0 / (near - far);

        const p00 = f / aspect;
        const p11 = f;
        const p22 = (far + near) * nf;
        const p23 = -1.0;
        const p32 = (2.0 * far * near) * nf;

        const vx = -(right[0] * camPos[0] + right[1] * camPos[1] + right[2] * camPos[2]);
        const vy = -(up[0] * camPos[0] + up[1] * camPos[1] + up[2] * camPos[2]);
        const vz = (fwd[0] * camPos[0] + fwd[1] * camPos[1] + fwd[2] * camPos[2]);

        const V = [
            right[0], up[0], -fwd[0], 0,
            right[1], up[1], -fwd[1], 0,
            right[2], up[2], -fwd[2], 0,
            vx,       vy,     vz,     1
        ];
        const P = [
            p00, 0,   0,   0,
            0,   p11, 0,   0,
            0,   0,   p22, p23,
            0,   0,   p32, 0
        ];

        const out = new Float32Array(16);
        for (let col = 0; col < 4; col++)
        {
            for (let row = 0; row < 4; row++)
            {
                let s = 0;
                for (let k = 0; k < 4; k++) s += P[k * 4 + row] * V[col * 4 + k];
                out[col * 4 + row] = s;
            }
        }
        return out;
    }

    _drawHandleWithElevationArrow(ctx, cam, cssW, cssH, R, pivot, lx, ly, lz, opts)
    {
        const wBase = forwardRock2Point(R, pivot, lx, ly, lz);
        const wFloor = forwardRock2Point(R, pivot, lx, 0.0, lz);
        const arrowLenM = clamp(this.distance * 0.095, 0.55, 1.85);
        const wTip = forwardRock2Point(R, pivot, lx, ly + arrowLenM, lz);

        const pBase = this._projectWorldPoint(wBase[0], wBase[1], wBase[2], cam, cssW, cssH);
        if (!pBase) return;
        const pFloor = this._projectWorldPoint(wFloor[0], wFloor[1], wFloor[2], cam, cssW, cssH);
        const pTip = this._projectWorldPoint(wTip[0], wTip[1], wTip[2], cam, cssW, cssH);

        // Ground stem when elevated/lowered
        if (pFloor && Math.abs(ly) > 0.03)
        {
            ctx.save();
            ctx.setLineDash([3, 3]);
            ctx.strokeStyle = 'rgba(239, 244, 207, 0.38)';
            ctx.lineWidth = 1.25;
            ctx.beginPath();
            ctx.moveTo(pFloor.sx, pFloor.sy);
            ctx.lineTo(pBase.sx, pBase.sy);
            ctx.stroke();
            ctx.fillStyle = 'rgba(239, 244, 207, 0.55)';
            ctx.beginPath();
            ctx.arc(pFloor.sx, pFloor.sy, 2.6, 0, Math.PI * 2);
            ctx.fill();
            ctx.restore();
        }

        // Vertical Y Arrow Handle
        if (pTip && opts.kindY)
        {
            const isHoverY = (this._hoveredHandle?.id === opts.idY) || (this._gizmoDrag?.handle?.id === opts.idY);
            const arrowCol = isHoverY ? '#8ff7cb' : '#52d69c';

            ctx.save();
            ctx.strokeStyle = 'rgba(10, 12, 16, 0.78)';
            ctx.lineWidth = 4.0;
            ctx.beginPath();
            ctx.moveTo(pBase.sx, pBase.sy);
            ctx.lineTo(pTip.sx, pTip.sy);
            ctx.stroke();

            ctx.strokeStyle = arrowCol;
            ctx.lineWidth = isHoverY ? 2.6 : 2.0;
            ctx.beginPath();
            ctx.moveTo(pBase.sx, pBase.sy);
            ctx.lineTo(pTip.sx, pTip.sy);
            ctx.stroke();

            // Upward arrowhead triangle
            const ang = Math.atan2(pTip.sy - pBase.sy, pTip.sx - pBase.sx);
            const headLen = isHoverY ? 9.5 : 8.0;
            ctx.fillStyle = arrowCol;
            ctx.beginPath();
            ctx.moveTo(pTip.sx, pTip.sy);
            ctx.lineTo(pTip.sx - headLen * Math.cos(ang - 0.45), pTip.sy - headLen * Math.sin(ang - 0.45));
            ctx.lineTo(pTip.sx - headLen * Math.cos(ang + 0.45), pTip.sy - headLen * Math.sin(ang + 0.45));
            ctx.closePath();
            ctx.fill();
            ctx.restore();

            this._screenHandles.push({
                id: opts.idY,
                kind: opts.kindY,
                axis: 'y',
                knotIndex: opts.knotIndex,
                sx: pTip.sx,
                sy: pTip.sy,
                hitRadius: 12,
                anchorWorld: wBase
            });
        }

        // XZ Planar Disc Badge
        const isHoverXZ = (this._hoveredHandle?.id === opts.idXZ) || (this._gizmoDrag?.handle?.id === opts.idXZ);
        const rad = opts.selected ? 11.0 : 9.5;

        if (opts.selected || isHoverXZ)
        {
            ctx.save();
            ctx.strokeStyle = isHoverXZ ? '#ffffff' : opts.accent;
            ctx.lineWidth = 2.0;
            ctx.beginPath();
            ctx.arc(pBase.sx, pBase.sy, rad + 4.0, 0, Math.PI * 2);
            ctx.stroke();
            ctx.restore();
        }

        ctx.save();
        ctx.fillStyle = opts.selected ? opts.accent : 'rgba(20, 23, 29, 0.92)';
        ctx.strokeStyle = opts.accent;
        ctx.lineWidth = 2.2;
        ctx.beginPath();
        ctx.arc(pBase.sx, pBase.sy, rad, 0, Math.PI * 2);
        ctx.fill();
        ctx.stroke();

        ctx.fillStyle = opts.selected ? '#141610' : '#f4f6ef';
        ctx.font = '700 10px ui-sans-serif, system-ui, sans-serif';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText(opts.label, pBase.sx, pBase.sy + 0.5);
        ctx.restore();

        this._screenHandles.push({
            id: opts.idXZ,
            kind: opts.kindXZ,
            axis: 'xz',
            knotIndex: opts.knotIndex,
            sx: pBase.sx,
            sy: pBase.sy,
            hitRadius: 14,
            anchorWorld: wBase
        });
    }

    _drawSelectionBounds(ctx, cam, cssW, cssH, bounds, labelText, strokeColor = 'rgba(239, 244, 207, 0.44)', pillAccent = '#eff4cf')
    {
        if (!bounds) return;
        const { minX, minY, minZ, maxX, maxY, maxZ } = bounds;
        const corners = [
            [minX, minY, minZ], [maxX, minY, minZ], [maxX, minY, maxZ], [minX, minY, maxZ],
            [minX, maxY, minZ], [maxX, maxY, minZ], [maxX, maxY, maxZ], [minX, maxY, maxZ]
        ];
        const edges = [
            [0, 1], [1, 2], [2, 3], [3, 0],
            [4, 5], [5, 6], [6, 7], [7, 4],
            [0, 4], [1, 5], [2, 6], [3, 7]
        ];

        ctx.save();
        ctx.strokeStyle = strokeColor;
        ctx.lineWidth = 1.45;
        for (let i = 0; i < edges.length; i++)
        {
            const [ia, ib] = edges[i];
            const a = corners[ia], b = corners[ib];
            for (const [p0, p1] of [[a, b], [b, a]])
            {
                const q = [
                    p0[0] + (p1[0] - p0[0]) * 0.22,
                    p0[1] + (p1[1] - p0[1]) * 0.22,
                    p0[2] + (p1[2] - p0[2]) * 0.22
                ];
                const s0 = this._projectWorldPoint(p0[0], p0[1], p0[2], cam, cssW, cssH);
                const s1 = this._projectWorldPoint(q[0], q[1], q[2], cam, cssW, cssH);
                if (s0 && s1)
                {
                    ctx.beginPath();
                    ctx.moveTo(s0.sx, s0.sy);
                    ctx.lineTo(s1.sx, s1.sy);
                    ctx.stroke();
                }
            }
        }

        if (labelText)
        {
            const topP = this._projectWorldPoint(bounds.cx, maxY + 0.35, bounds.cz, cam, cssW, cssH);
            if (topP)
            {
                ctx.font = '600 10px ui-sans-serif, system-ui, sans-serif';
                const tw = ctx.measureText(labelText).width + 14;
                ctx.fillStyle = 'rgba(13, 16, 21, 0.88)';
                ctx.strokeStyle = pillAccent;
                ctx.lineWidth = 1.1;
                ctx.beginPath();
                ctx.roundRect(topP.sx - tw * 0.5, topP.sy - 20, tw, 18, 9);
                ctx.fill();
                ctx.stroke();
                ctx.fillStyle = pillAccent;
                ctx.textAlign = 'center';
                ctx.textBaseline = 'middle';
                ctx.fillText(labelText, topP.sx, topP.sy - 11);
            }
        }
        ctx.restore();
    }

    _renderTrsGizmo(ctx, cam, cssW, cssH, layer, mode, centerW, R)
    {
        const pCenter = this._projectWorldPoint(centerW[0], centerW[1], centerW[2], cam, cssW, cssH);
        if (!pCenter) return;

        const camDist = Math.hypot(
            centerW[0] - cam.camPos[0],
            centerW[1] - cam.camPos[1],
            centerW[2] - cam.camPos[2]
        );
        const gizmoLen = clamp(camDist * 0.155, 0.85, 4.4);
        const p = layer.params || {};

        if (mode === 'translate')
        {
            // XZ ground-plane free-move quad
            const qLen = gizmoLen * 0.34;
            const qPts = [
                this._projectWorldPoint(centerW[0], centerW[1], centerW[2], cam, cssW, cssH),
                this._projectWorldPoint(centerW[0] + qLen, centerW[1], centerW[2], cam, cssW, cssH),
                this._projectWorldPoint(centerW[0] + qLen, centerW[1], centerW[2] + qLen, cam, cssW, cssH),
                this._projectWorldPoint(centerW[0], centerW[1], centerW[2] + qLen, cam, cssW, cssH)
            ];
            const isHovXZ = (this._hoveredHandle?.id === 'trs_mv_xz') || (this._gizmoDrag?.handle?.id === 'trs_mv_xz');
            if (qPts.every(Boolean))
            {
                ctx.save();
                ctx.fillStyle = isHovXZ ? 'rgba(239, 244, 207, 0.42)' : 'rgba(239, 244, 207, 0.20)';
                ctx.strokeStyle = isHovXZ ? '#ffffff' : '#eff4cf';
                ctx.lineWidth = 1.6;
                ctx.beginPath();
                ctx.moveTo(qPts[0].sx, qPts[0].sy);
                ctx.lineTo(qPts[1].sx, qPts[1].sy);
                ctx.lineTo(qPts[2].sx, qPts[2].sy);
                ctx.lineTo(qPts[3].sx, qPts[3].sy);
                ctx.closePath();
                ctx.fill();
                ctx.stroke();
                ctx.restore();

                const qMid = this._projectWorldPoint(centerW[0] + qLen * 0.55, centerW[1], centerW[2] + qLen * 0.55, cam, cssW, cssH);
                if (qMid)
                {
                    this._screenHandles.push({
                        id: 'trs_mv_xz',
                        kind: 'trs_move_xz',
                        axis: 'xz',
                        sx: qMid.sx,
                        sy: qMid.sy,
                        hitRadius: 15,
                        centerWorld: centerW,
                        anchorWorld: [centerW[0] + qLen * 0.55, centerW[1], centerW[2] + qLen * 0.55]
                    });
                }
            }

            const axes = [
                { id: 'trs_mv_x', label: 'X', vec: [1, 0, 0], col: '#ff6b6b', hov: '#ffa8a8' },
                { id: 'trs_mv_y', label: 'Y', vec: [0, 1, 0], col: '#7ee787', hov: '#b2f2bb' },
                { id: 'trs_mv_z', label: 'Z', vec: [0, 0, 1], col: '#6cb6ff', hov: '#a5d8ff' }
            ];

            for (let i = 0; i < axes.length; i++)
            {
                const ax = axes[i];
                const tipW = [
                    centerW[0] + ax.vec[0] * gizmoLen,
                    centerW[1] + ax.vec[1] * gizmoLen,
                    centerW[2] + ax.vec[2] * gizmoLen
                ];
                const pTip = this._projectWorldPoint(tipW[0], tipW[1], tipW[2], cam, cssW, cssH);
                if (!pTip) continue;

                const isHov = (this._hoveredHandle?.id === ax.id) || (this._gizmoDrag?.handle?.id === ax.id);
                const strokeCol = isHov ? ax.hov : ax.col;

                ctx.save();
                ctx.strokeStyle = 'rgba(10, 12, 16, 0.84)';
                ctx.lineWidth = 5.0;
                ctx.beginPath();
                ctx.moveTo(pCenter.sx, pCenter.sy);
                ctx.lineTo(pTip.sx, pTip.sy);
                ctx.stroke();

                ctx.strokeStyle = strokeCol;
                ctx.lineWidth = isHov ? 3.2 : 2.5;
                ctx.beginPath();
                ctx.moveTo(pCenter.sx, pCenter.sy);
                ctx.lineTo(pTip.sx, pTip.sy);
                ctx.stroke();

                const ang = Math.atan2(pTip.sy - pCenter.sy, pTip.sx - pCenter.sx);
                const head = isHov ? 12.0 : 10.2;
                ctx.fillStyle = strokeCol;
                ctx.beginPath();
                ctx.moveTo(pTip.sx, pTip.sy);
                ctx.lineTo(pTip.sx - head * Math.cos(ang - 0.44), pTip.sy - head * Math.sin(ang - 0.44));
                ctx.lineTo(pTip.sx - head * Math.cos(ang + 0.44), pTip.sy - head * Math.sin(ang + 0.44));
                ctx.closePath();
                ctx.fill();

                // Axis badge near tip
                const bx = pTip.sx + Math.cos(ang) * 11;
                const by = pTip.sy + Math.sin(ang) * 11;
                ctx.fillStyle = 'rgba(14, 17, 22, 0.90)';
                ctx.strokeStyle = strokeCol;
                ctx.lineWidth = 1.6;
                ctx.beginPath();
                ctx.arc(bx, by, 8.0, 0, Math.PI * 2);
                ctx.fill();
                ctx.stroke();
                ctx.fillStyle = strokeCol;
                ctx.font = '700 9.5px ui-sans-serif, system-ui, sans-serif';
                ctx.textAlign = 'center';
                ctx.textBaseline = 'middle';
                ctx.fillText(ax.label, bx, by + 0.5);
                ctx.restore();

                this._screenHandles.push({
                    id: ax.id,
                    kind: 'trs_move_axis',
                    axis: ax.label === 'Y' ? 'y' : 'xz',
                    axisVec: ax.vec,
                    centerWorld: centerW,
                    anchorWorld: tipW,
                    sx: pTip.sx,
                    sy: pTip.sy,
                    hitRadius: 16
                });
            }

            if (this._gizmoDrag && (this._gizmoDrag.handle.kind === 'trs_move_axis' || this._gizmoDrag.handle.kind === 'trs_move_xz'))
            {
                const kIdx = this._gizmoDrag.instIndex ?? -1;
                const ov = kIdx >= 0 ? layer.generator?.instanceOverrides?.[kIdx] : null;
                const txt = ov
                    ? `Rock #${kIdx + 1} ΔMove  X ${(ov.offsetX ?? 0).toFixed(2)}m · Y ${(ov.offsetY ?? 0).toFixed(2)}m · Z ${(ov.offsetZ ?? 0).toFixed(2)}m`
                    : `Move  X ${(p.posX ?? 0).toFixed(2)}m · Y ${(p.posY ?? 0).toFixed(2)}m · Z ${(p.posZ ?? 0).toFixed(2)}m`;
                this._drawGizmoReadoutPill(ctx, pCenter.sx, pCenter.sy + 26, txt, ov ? '#7dd3fc' : '#eff4cf');
            }
            return;
        }

        if (mode === 'rotate')
        {
            const rings = [
                { id: 'trs_rot_pitch', rotKey: 'pitchDeg', label: 'P', col: '#ff6b6b', hov: '#ffa8a8', u: [0, 1, 0], v: [0, 0, 1] },
                { id: 'trs_rot_yaw',   rotKey: 'yawDeg',   label: 'Y', col: '#7ee787', hov: '#b2f2bb', u: [1, 0, 0], v: [0, 0, 1] },
                { id: 'trs_rot_roll',  rotKey: 'rollDeg',  label: 'R', col: '#6cb6ff', hov: '#a5d8ff', u: [1, 0, 0], v: [0, 1, 0] }
            ];

            const viewDir = [
                cam.camPos[0] - centerW[0],
                cam.camPos[1] - centerW[1],
                cam.camPos[2] - centerW[2]
            ];
            const vdLen = Math.hypot(viewDir[0], viewDir[1], viewDir[2]) || 1;
            viewDir[0] /= vdLen; viewDir[1] /= vdLen; viewDir[2] /= vdLen;

            const segs = 48;
            for (let ri = 0; ri < rings.length; ri++)
            {
                const rg = rings[ri];
                const isHov = (this._hoveredHandle?.rotKey === rg.rotKey) || (this._gizmoDrag?.handle?.rotKey === rg.rotKey);
                const strokeCol = isHov ? rg.hov : rg.col;

                // Use world-oriented basis for Yaw, layer-oriented basis for Pitch & Roll
                const uVec = rg.rotKey === 'yawDeg' ? rg.u : forwardRock2Point(R, [0, 0, 0], rg.u[0], rg.u[1], rg.u[2]);
                const vVec = rg.rotKey === 'yawDeg' ? rg.v : forwardRock2Point(R, [0, 0, 0], rg.v[0], rg.v[1], rg.v[2]);

                let bestFrontDot = -1e9;
                let badgePt = null;
                let badgeW = null;

                let prevP = null, prevW = null;
                for (let s = 0; s <= segs; s++)
                {
                    const a = (s / segs) * Math.PI * 2.0;
                    const ca = Math.cos(a), sa = Math.sin(a);
                    const rx = uVec[0] * ca + vVec[0] * sa;
                    const ry = uVec[1] * ca + vVec[1] * sa;
                    const rz = uVec[2] * ca + vVec[2] * sa;
                    const wPt = [
                        centerW[0] + rx * gizmoLen,
                        centerW[1] + ry * gizmoLen,
                        centerW[2] + rz * gizmoLen
                    ];
                    const p2 = this._projectWorldPoint(wPt[0], wPt[1], wPt[2], cam, cssW, cssH);
                    const fDot = rx * viewDir[0] + ry * viewDir[1] + rz * viewDir[2];

                    if (p2 && fDot > bestFrontDot)
                    {
                        bestFrontDot = fDot;
                        badgePt = p2;
                        badgeW = wPt;
                    }

                    if (prevP && p2)
                    {
                        const front = fDot >= -0.08;
                        ctx.save();
                        ctx.globalAlpha = front ? 0.96 : 0.26;
                        ctx.strokeStyle = strokeCol;
                        ctx.lineWidth = isHov ? (front ? 3.4 : 1.8) : (front ? 2.4 : 1.3);
                        ctx.beginPath();
                        ctx.moveTo(prevP.sx, prevP.sy);
                        ctx.lineTo(p2.sx, p2.sy);
                        ctx.stroke();
                        ctx.restore();

                        if (front)
                        {
                            this._screenRotateSegs.push({
                                rotKey: rg.rotKey,
                                centerWorld: centerW,
                                x0: prevP.sx, y0: prevP.sy,
                                x1: p2.sx,    y1: p2.sy,
                                w0: prevW,    w1: wPt
                            });
                        }
                    }
                    prevP = p2;
                    prevW = wPt;
                }

                if (badgePt && badgeW)
                {
                    ctx.save();
                    ctx.fillStyle = isHov ? strokeCol : 'rgba(14, 17, 22, 0.92)';
                    ctx.strokeStyle = strokeCol;
                    ctx.lineWidth = 2.0;
                    ctx.beginPath();
                    ctx.arc(badgePt.sx, badgePt.sy, 9.5, 0, Math.PI * 2);
                    ctx.fill();
                    ctx.stroke();
                    ctx.fillStyle = isHov ? '#101412' : strokeCol;
                    ctx.font = '700 9.5px ui-sans-serif, system-ui, sans-serif';
                    ctx.textAlign = 'center';
                    ctx.textBaseline = 'middle';
                    ctx.fillText(rg.label, badgePt.sx, badgePt.sy + 0.5);
                    ctx.restore();

                    this._screenHandles.push({
                        id: rg.id,
                        kind: 'trs_rotate',
                        rotKey: rg.rotKey,
                        centerWorld: centerW,
                        anchorWorld: badgeW,
                        sx: badgePt.sx,
                        sy: badgePt.sy,
                        hitRadius: 14
                    });
                }
            }

            if (this._gizmoDrag && this._gizmoDrag.handle.kind === 'trs_rotate')
            {
                const kIdx = this._gizmoDrag.instIndex ?? -1;
                const ov = kIdx >= 0 ? layer.generator?.instanceOverrides?.[kIdx] : null;
                const txt = ov
                    ? `Rock #${kIdx + 1} ΔYaw ${(ov.yawDelta ?? 0).toFixed(0)}° · ΔPitch ${(ov.pitchDelta ?? 0).toFixed(0)}° · ΔRoll ${(ov.rollDelta ?? 0).toFixed(0)}°`
                    : `Yaw ${(p.yawDeg ?? 0).toFixed(0)}° · Pitch ${(p.pitchDeg ?? 0).toFixed(0)}° · Roll ${(p.rollDeg ?? 0).toFixed(0)}°`;
                this._drawGizmoReadoutPill(ctx, pCenter.sx, pCenter.sy + 28, txt, ov ? '#7dd3fc' : '#eff4cf');
            }
            return;
        }

        if (mode === 'scale')
        {
            const axes = [
                { id: 'trs_sc_x', scaleKey: 'scaleX', label: 'X', vec: [R[0], R[3], R[6]], col: '#ff6b6b', hov: '#ffa8a8' },
                { id: 'trs_sc_y', scaleKey: 'scaleY', label: 'Y', vec: [R[1], R[4], R[7]], col: '#7ee787', hov: '#b2f2bb' },
                { id: 'trs_sc_z', scaleKey: 'scaleZ', label: 'Z', vec: [R[2], R[5], R[8]], col: '#6cb6ff', hov: '#a5d8ff' }
            ];

            for (let i = 0; i < axes.length; i++)
            {
                const ax = axes[i];
                const tipW = [
                    centerW[0] + ax.vec[0] * gizmoLen,
                    centerW[1] + ax.vec[1] * gizmoLen,
                    centerW[2] + ax.vec[2] * gizmoLen
                ];
                const pTip = this._projectWorldPoint(tipW[0], tipW[1], tipW[2], cam, cssW, cssH);
                if (!pTip) continue;

                const isHov = (this._hoveredHandle?.id === ax.id) || (this._gizmoDrag?.handle?.id === ax.id);
                const strokeCol = isHov ? ax.hov : ax.col;

                ctx.save();
                ctx.strokeStyle = 'rgba(10, 12, 16, 0.84)';
                ctx.lineWidth = 4.8;
                ctx.beginPath();
                ctx.moveTo(pCenter.sx, pCenter.sy);
                ctx.lineTo(pTip.sx, pTip.sy);
                ctx.stroke();

                ctx.strokeStyle = strokeCol;
                ctx.lineWidth = isHov ? 3.0 : 2.3;
                ctx.beginPath();
                ctx.moveTo(pCenter.sx, pCenter.sy);
                ctx.lineTo(pTip.sx, pTip.sy);
                ctx.stroke();

                // Box-tip scale handle
                const hs = isHov ? 7.5 : 6.5;
                ctx.fillStyle = isHov ? strokeCol : 'rgba(16, 19, 24, 0.94)';
                ctx.strokeStyle = strokeCol;
                ctx.lineWidth = 2.0;
                ctx.beginPath();
                ctx.rect(pTip.sx - hs, pTip.sy - hs, hs * 2, hs * 2);
                ctx.fill();
                ctx.stroke();

                ctx.fillStyle = isHov ? '#101412' : strokeCol;
                ctx.font = '700 9px ui-sans-serif, system-ui, sans-serif';
                ctx.textAlign = 'center';
                ctx.textBaseline = 'middle';
                ctx.fillText(ax.label, pTip.sx, pTip.sy + 0.5);
                ctx.restore();

                this._screenHandles.push({
                    id: ax.id,
                    kind: 'trs_scale_axis',
                    scaleKey: ax.scaleKey,
                    axisVec: ax.vec,
                    gizmoLen,
                    centerWorld: centerW,
                    anchorWorld: tipW,
                    sx: pTip.sx,
                    sy: pTip.sy,
                    hitRadius: 15
                });
            }

            // Center Uniform Scale Cube
            const isHovUni = (this._hoveredHandle?.id === 'trs_sc_uni') || (this._gizmoDrag?.handle?.id === 'trs_sc_uni');
            const us = isHovUni ? 9.0 : 7.8;
            ctx.save();
            ctx.fillStyle = isHovUni ? '#ffffff' : '#eff4cf';
            ctx.strokeStyle = '#12151a';
            ctx.lineWidth = 2.0;
            ctx.beginPath();
            ctx.rect(pCenter.sx - us, pCenter.sy - us, us * 2, us * 2);
            ctx.fill();
            ctx.stroke();
            ctx.fillStyle = '#12151a';
            ctx.font = '700 9.5px ui-sans-serif, system-ui, sans-serif';
            ctx.textAlign = 'center';
            ctx.textBaseline = 'middle';
            ctx.fillText('S', pCenter.sx, pCenter.sy + 0.5);
            ctx.restore();

            this._screenHandles.push({
                id: 'trs_sc_uni',
                kind: 'trs_scale_uniform',
                centerWorld: centerW,
                anchorWorld: centerW,
                sx: pCenter.sx,
                sy: pCenter.sy,
                hitRadius: 14
            });

            if (this._gizmoDrag && (this._gizmoDrag.handle.kind === 'trs_scale_axis' || this._gizmoDrag.handle.kind === 'trs_scale_uniform'))
            {
                const kIdx = this._gizmoDrag.instIndex ?? -1;
                const ov = kIdx >= 0 ? layer.generator?.instanceOverrides?.[kIdx] : null;
                const txt = ov
                    ? `Rock #${kIdx + 1} Scale  X ${(ov.scaleX ?? 1).toFixed(2)}× · Y ${(ov.scaleY ?? 1).toFixed(2)}× · Z ${(ov.scaleZ ?? 1).toFixed(2)}×`
                    : `Scale  X ${(p.scaleX ?? 1).toFixed(2)}× · Y ${(p.scaleY ?? 1).toFixed(2)}× · Z ${(p.scaleZ ?? 1).toFixed(2)}×`;
                this._drawGizmoReadoutPill(ctx, pCenter.sx, pCenter.sy + 26, txt, ov ? '#7dd3fc' : '#eff4cf');
            }
        }
    }

    _drawGizmoReadoutPill(ctx, sx, sy, text, accent = '#eff4cf')
    {
        ctx.save();
        ctx.font = '600 10.5px ui-sans-serif, system-ui, sans-serif';
        const tw = ctx.measureText(text).width + 16;
        ctx.fillStyle = 'rgba(13, 16, 22, 0.90)';
        ctx.strokeStyle = accent;
        ctx.lineWidth = 1.2;
        ctx.beginPath();
        ctx.roundRect(sx - tw * 0.5, sy - 10, tw, 20, 10);
        ctx.fill();
        ctx.stroke();
        ctx.fillStyle = accent;
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText(text, sx, sy);
        ctx.restore();
    }

    _drawFaultBadge(ctx, sx, sy, label, strokeCol, isHov, radius = 9.5)
    {
        ctx.save();
        ctx.fillStyle = isHov ? strokeCol : 'rgba(12, 15, 20, 0.92)';
        ctx.strokeStyle = strokeCol;
        ctx.lineWidth = isHov ? 2.4 : 1.8;
        ctx.beginPath();
        ctx.arc(sx, sy, isHov ? radius + 1.5 : radius, 0, Math.PI * 2);
        ctx.fill();
        ctx.stroke();
        ctx.fillStyle = isHov ? '#0b0e12' : strokeCol;
        ctx.font = '700 8.8px ui-sans-serif, system-ui, sans-serif';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText(label, sx, sy + 0.5);
        ctx.restore();
    }

    _draw3DProjectedDisc(ctx, cam, cssW, cssH, originW, uVec, vVec, radius, fillRgba, rimCol, lineWidth = 2.0, dashed = false)
    {
        const segs = 48;
        const pts = [];
        for (let i = 0; i <= segs; i++)
        {
            const a = (i / segs) * Math.PI * 2.0;
            const ca = Math.cos(a), sa = Math.sin(a);
            const wx = originW[0] + (uVec[0] * ca + vVec[0] * sa) * radius;
            const wy = originW[1] + (uVec[1] * ca + vVec[1] * sa) * radius;
            const wz = originW[2] + (uVec[2] * ca + vVec[2] * sa) * radius;
            const p2 = this._projectWorldPoint(wx, wy, wz, cam, cssW, cssH);
            if (!p2) return;
            pts.push(p2);
        }
        if (pts.length < 4) return;

        ctx.save();
        if (fillRgba)
        {
            ctx.fillStyle = fillRgba;
            ctx.beginPath();
            ctx.moveTo(pts[0].sx, pts[0].sy);
            for (let i = 1; i < pts.length; i++) ctx.lineTo(pts[i].sx, pts[i].sy);
            ctx.closePath();
            ctx.fill();
        }
        ctx.strokeStyle = rimCol;
        ctx.lineWidth = lineWidth;
        if (dashed) ctx.setLineDash([5, 4]);
        ctx.beginPath();
        ctx.moveTo(pts[0].sx, pts[0].sy);
        for (let i = 1; i < pts.length; i++) ctx.lineTo(pts[i].sx, pts[i].sy);
        ctx.stroke();
        ctx.restore();
    }

    _renderFaultModifierGizmo(ctx, cam, cssW, cssH, layer)
    {
        const p = layer.params || {};
        const originW = [p.originX ?? 0.0, p.originY ?? 1.8, p.originZ ?? 0.0];
        const pOrigin = this._projectWorldPoint(originW[0], originW[1], originW[2], cam, cssW, cssH);
        if (!pOrigin) return;

        const strikeYaw = p.strikeYawDeg ?? 18.0;
        const dipPitch = p.dipPitchDeg ?? 68.0;
        const basis = computeRock2FaultBasis(strikeYaw, dipPitch);
        const sVec = basis.strike;
        const dVec = basis.dip;
        const nVec = basis.normal;

        const sb = this.compiledStack?.bounds;
        const maxSpan = sb
            ? Math.max(3.2, sb.maxX - sb.minX, sb.maxY - sb.minY, sb.maxZ - sb.minZ)
            : 5.5;
        const discR = clamp(maxSpan * 0.36, 1.55, 4.4);

        const compMod = this.compiledStack?.compiledModifiers?.find(m => m.id === layer.id) || null;
        const splitMode = p.splitMode || 'single_plane';

        // 1. MULTI-PLANE / CONJUGATE / RADIAL SECONDARY FAULT TRACES
        if (splitMode === 'parallel_family' && compMod?.planes?.length > 1)
        {
            for (let i = 0; i < compMod.planes.length; i++)
            {
                const pl = compMod.planes[i];
                if (Math.abs(pl.offset) < 1e-3 && i === ((compMod.planes.length / 2) | 0)) continue;
                const plO = [
                    pl.ox + pl.nx * pl.offset,
                    pl.oy + pl.ny * pl.offset,
                    pl.oz + pl.nz * pl.offset
                ];
                this._draw3DProjectedDisc(
                    ctx, cam, cssW, cssH, plO,
                    [pl.sx, pl.sy, pl.sz], [pl.dx, pl.dy, pl.dz], discR * 0.86,
                    'rgba(251, 191, 36, 0.04)', 'rgba(251, 191, 36, 0.42)', 1.2, true
                );
            }
        }
        else if (splitMode === 'conjugate_pair' && compMod?.planes?.length >= 2)
        {
            const plB = compMod.planes[compMod.planes.length - 1];
            const plBS = [plB.sx, plB.sy, plB.sz];
            const plBD = [plB.dx, plB.dy, plB.dz];
            this._draw3DProjectedDisc(
                ctx, cam, cssW, cssH, originW,
                plBS, plBD, discR * 0.92,
                'rgba(251, 113, 133, 0.10)', 'rgba(251, 113, 133, 0.85)', 1.8, true
            );
            const conjTipW = [
                originW[0] + plBD[0] * (discR * 0.88),
                originW[1] + plBD[1] * (discR * 0.88),
                originW[2] + plBD[2] * (discR * 0.88)
            ];
            const pConj = this._projectWorldPoint(conjTipW[0], conjTipW[1], conjTipW[2], cam, cssW, cssH);
            if (pConj)
            {
                const isHovConj = (this._hoveredHandle?.id === 'fault_conj_angle') || (this._gizmoDrag?.handle?.id === 'fault_conj_angle');
                this._drawFaultBadge(ctx, pConj.sx, pConj.sy, 'X∠', '#fb7185', isHovConj, 10.0);
                this._screenHandles.push({
                    id: 'fault_conj_angle',
                    kind: 'fault_conj_angle',
                    centerWorld: originW,
                    anchorWorld: conjTipW,
                    sx: pConj.sx,
                    sy: pConj.sy,
                    hitRadius: 14
                });
            }
        }
        else if (splitMode === 'radial_wedge' && compMod?.planes?.length >= 3)
        {
            ctx.save();
            ctx.strokeStyle = 'rgba(251, 191, 36, 0.55)';
            ctx.lineWidth = 1.4;
            ctx.setLineDash([4, 3]);
            for (let i = 0; i < compMod.planes.length; i++)
            {
                const pl = compMod.planes[i];
                const spokeW = [
                    originW[0] + pl.sx * discR,
                    originW[1] + pl.sy * discR,
                    originW[2] + pl.sz * discR
                ];
                const pSpoke = this._projectWorldPoint(spokeW[0], spokeW[1], spokeW[2], cam, cssW, cssH);
                if (pSpoke)
                {
                    ctx.beginPath();
                    ctx.moveTo(pOrigin.sx, pOrigin.sy);
                    ctx.lineTo(pSpoke.sx, pSpoke.sy);
                    ctx.stroke();
                }
            }
            ctx.restore();
        }

        // 2. PRIMARY 3D FAULT PLANE DISC + STRIKE / DOWN-DIP GEOLOGICAL CROSSHAIRS
        this._draw3DProjectedDisc(
            ctx, cam, cssW, cssH, originW,
            sVec, dVec, discR,
            'rgba(245, 158, 11, 0.13)', '#fbbf24', 2.2, false
        );

        const sMinus = this._projectWorldPoint(originW[0] - sVec[0] * discR, originW[1] - sVec[1] * discR, originW[2] - sVec[2] * discR, cam, cssW, cssH);
        const sPlus  = this._projectWorldPoint(originW[0] + sVec[0] * discR, originW[1] + sVec[1] * discR, originW[2] + sVec[2] * discR, cam, cssW, cssH);
        const dPlus  = this._projectWorldPoint(originW[0] + dVec[0] * (discR * 0.78), originW[1] + dVec[1] * (discR * 0.78), originW[2] + dVec[2] * (discR * 0.78), cam, cssW, cssH);

        ctx.save();
        if (sMinus && sPlus)
        {
            ctx.strokeStyle = 'rgba(52, 211, 153, 0.62)';
            ctx.lineWidth = 1.4;
            ctx.setLineDash([6, 4]);
            ctx.beginPath();
            ctx.moveTo(sMinus.sx, sMinus.sy);
            ctx.lineTo(sPlus.sx, sPlus.sy);
            ctx.stroke();
        }
        if (dPlus)
        {
            ctx.strokeStyle = 'rgba(251, 113, 133, 0.72)';
            ctx.lineWidth = 1.8;
            ctx.setLineDash([]);
            ctx.beginPath();
            ctx.moveTo(pOrigin.sx, pOrigin.sy);
            ctx.lineTo(dPlus.sx, dPlus.sy);
            ctx.stroke();
        }
        ctx.restore();

        // Optional world X/Y/Z Move mode (`W`) for precision fault origin positioning
        if (this.gizmoToolMode === 'translate')
        {
            const moveLen = clamp(discR * 0.58, 1.15, 2.5);
            const axes = [
                { id: 'fault_mv_x', label: 'X', vec: [1, 0, 0], col: '#ff6b6b' },
                { id: 'fault_mv_y', label: 'Y', vec: [0, 1, 0], col: '#7ee787' },
                { id: 'fault_mv_z', label: 'Z', vec: [0, 0, 1], col: '#6cb6ff' }
            ];
            for (const ax of axes)
            {
                const tipW = [originW[0] + ax.vec[0] * moveLen, originW[1] + ax.vec[1] * moveLen, originW[2] + ax.vec[2] * moveLen];
                const pTip = this._projectWorldPoint(tipW[0], tipW[1], tipW[2], cam, cssW, cssH);
                if (!pTip) continue;
                const isHov = (this._hoveredHandle?.id === ax.id) || (this._gizmoDrag?.handle?.id === ax.id);
                ctx.save();
                ctx.strokeStyle = ax.col;
                ctx.lineWidth = isHov ? 3.2 : 2.3;
                ctx.beginPath();
                ctx.moveTo(pOrigin.sx, pOrigin.sy);
                ctx.lineTo(pTip.sx, pTip.sy);
                ctx.stroke();
                ctx.restore();
                this._drawFaultBadge(ctx, pTip.sx, pTip.sy, ax.label, ax.col, isHov, 8.5);
                this._screenHandles.push({
                    id: ax.id,
                    kind: 'fault_move_axis',
                    axisVec: ax.vec,
                    centerWorld: originW,
                    anchorWorld: tipW,
                    sx: pTip.sx,
                    sy: pTip.sy,
                    hitRadius: 14
                });
            }
        }

        // 3. HORIZONTAL STRIKE COMPASS RING (`STR`) + VERTICAL DIP PROTRACTOR ARC (`DIP`)
        const strikeRingR = discR * 0.90;
        const ringSegs = 48;
        let prevStrikeP = null, prevStrikeW = null;
        const isStrikeHov = (this._hoveredHandle?.kind === 'fault_strike_ring') || (this._gizmoDrag?.handle?.kind === 'fault_strike_ring');
        for (let i = 0; i <= ringSegs; i++)
        {
            const a = (i / ringSegs) * Math.PI * 2.0;
            const wPt = [originW[0] + Math.sin(a) * strikeRingR, originW[1], originW[2] + Math.cos(a) * strikeRingR];
            const p2 = this._projectWorldPoint(wPt[0], wPt[1], wPt[2], cam, cssW, cssH);
            if (prevStrikeP && p2)
            {
                ctx.save();
                ctx.strokeStyle = isStrikeHov ? '#6ee7b7' : 'rgba(52, 211, 153, 0.72)';
                ctx.lineWidth = isStrikeHov ? 2.8 : 1.7;
                ctx.beginPath();
                ctx.moveTo(prevStrikeP.sx, prevStrikeP.sy);
                ctx.lineTo(p2.sx, p2.sy);
                ctx.stroke();
                ctx.restore();

                this._screenRotateSegs.push({
                    rotKey: 'faultStrike',
                    handleKind: 'fault_strike_ring',
                    centerWorld: originW,
                    planeUpW: [0, 1, 0],
                    x0: prevStrikeP.sx, y0: prevStrikeP.sy,
                    x1: p2.sx,          y1: p2.sy,
                    w0: prevStrikeW,    w1: wPt
                });
            }
            prevStrikeP = p2;
            prevStrikeW = wPt;
        }

        const strikeHandleW = [originW[0] + sVec[0] * strikeRingR, originW[1], originW[2] + sVec[2] * strikeRingR];
        const pStrikeH = this._projectWorldPoint(strikeHandleW[0], strikeHandleW[1], strikeHandleW[2], cam, cssW, cssH);
        if (pStrikeH)
        {
            this._drawFaultBadge(ctx, pStrikeH.sx, pStrikeH.sy, 'STR', '#34d399', isStrikeHov, 10.5);
            this._screenHandles.push({
                id: 'fault_strike_ring',
                kind: 'fault_strike_ring',
                centerWorld: originW,
                planeUpW: [0, 1, 0],
                anchorWorld: strikeHandleW,
                sx: pStrikeH.sx,
                sy: pStrikeH.sy,
                hitRadius: 15
            });
        }

        // Dip Protractor Arc (0° horizontal -> 90° vertical down-dip in plane perpendicular to Strike)
        const hAz = [sVec[2], 0.0, -sVec[0]];
        const dipArcR = discR * 0.78;
        const arcSegs = 24;
        let prevDipP = null, prevDipW = null;
        const isDipHov = (this._hoveredHandle?.kind === 'fault_dip_ring') || (this._gizmoDrag?.handle?.kind === 'fault_dip_ring');
        for (let i = 0; i <= arcSegs; i++)
        {
            const a = (i / arcSegs) * (Math.PI * 0.5);
            const ca = Math.cos(a), sa = Math.sin(a);
            const wPt = [
                originW[0] + hAz[0] * ca * dipArcR,
                originW[1] - sa * dipArcR,
                originW[2] + hAz[2] * ca * dipArcR
            ];
            const p2 = this._projectWorldPoint(wPt[0], wPt[1], wPt[2], cam, cssW, cssH);
            if (prevDipP && p2)
            {
                ctx.save();
                ctx.strokeStyle = isDipHov ? '#fda4af' : '#fb7185';
                ctx.lineWidth = isDipHov ? 3.0 : 2.1;
                ctx.beginPath();
                ctx.moveTo(prevDipP.sx, prevDipP.sy);
                ctx.lineTo(p2.sx, p2.sy);
                ctx.stroke();
                ctx.restore();

                this._screenRotateSegs.push({
                    rotKey: 'faultDip',
                    handleKind: 'fault_dip_ring',
                    centerWorld: originW,
                    strikeVec: sVec,
                    planeUpW: sVec,
                    x0: prevDipP.sx, y0: prevDipP.sy,
                    x1: p2.sx,       y1: p2.sy,
                    w0: prevDipW,    w1: wPt
                });
            }
            prevDipP = p2;
            prevDipW = wPt;
        }

        const dipHandleW = [
            originW[0] + dVec[0] * dipArcR,
            originW[1] + dVec[1] * dipArcR,
            originW[2] + dVec[2] * dipArcR
        ];
        const pDipH = this._projectWorldPoint(dipHandleW[0], dipHandleW[1], dipHandleW[2], cam, cssW, cssH);
        if (pDipH)
        {
            this._drawFaultBadge(ctx, pDipH.sx, pDipH.sy, 'DIP', '#fb7185', isDipHov, 10.5);
            this._screenHandles.push({
                id: 'fault_dip_ring',
                kind: 'fault_dip_ring',
                centerWorld: originW,
                strikeVec: sVec,
                planeUpW: sVec,
                anchorWorld: dipHandleW,
                sx: pDipH.sx,
                sy: pDipH.sy,
                hitRadius: 15
            });
        }

        // 4. GOLDEN FAULT NORMAL ARROW (`N`)
        const normLen = clamp(discR * 0.68, 1.25, 2.8);
        const normTipW = [
            originW[0] + nVec[0] * normLen,
            originW[1] + nVec[1] * normLen,
            originW[2] + nVec[2] * normLen
        ];
        const pNormTip = this._projectWorldPoint(normTipW[0], normTipW[1], normTipW[2], cam, cssW, cssH);
        if (pNormTip)
        {
            const isNormHov = (this._hoveredHandle?.id === 'fault_normal_aim') || (this._gizmoDrag?.handle?.id === 'fault_normal_aim');
            const nCol = isNormHov ? '#fde68a' : '#f59e0b';
            const ang = Math.atan2(pNormTip.sy - pOrigin.sy, pNormTip.sx - pOrigin.sx);

            ctx.save();
            ctx.strokeStyle = nCol;
            ctx.lineWidth = isNormHov ? 3.4 : 2.6;
            ctx.beginPath();
            ctx.moveTo(pOrigin.sx, pOrigin.sy);
            ctx.lineTo(pNormTip.sx, pNormTip.sy);
            ctx.stroke();

            const head = 11.0;
            ctx.fillStyle = nCol;
            ctx.beginPath();
            ctx.moveTo(pNormTip.sx, pNormTip.sy);
            ctx.lineTo(pNormTip.sx - head * Math.cos(ang - 0.42), pNormTip.sy - head * Math.sin(ang - 0.42));
            ctx.lineTo(pNormTip.sx - head * Math.cos(ang + 0.42), pNormTip.sy - head * Math.sin(ang + 0.42));
            ctx.closePath();
            ctx.fill();
            ctx.restore();

            const bx = pNormTip.sx + Math.cos(ang) * 12;
            const by = pNormTip.sy + Math.sin(ang) * 12;
            this._drawFaultBadge(ctx, bx, by, 'N', nCol, isNormHov, 9.5);
            this._screenHandles.push({
                id: 'fault_normal_aim',
                kind: 'fault_normal_aim',
                centerWorld: originW,
                planeUpW: [-cam.fwd[0], -cam.fwd[1], -cam.fwd[2]],
                anchorWorld: normTipW,
                sx: bx,
                sy: by,
                hitRadius: 16
            });
        }

        // 5. KINEMATIC SLIP-VECTOR HANDLE (`SLIP`) + NORMAL HEAVE (`HV`) + HINGE TILT (`TLT`)
        if (this.gizmoToolMode !== 'rotate')
        {
            const visScale = 1.15;
            const nHeave = p.normalHeave ?? 0.0;
            const sSlip = p.strikeSlip ?? 0.0;
            const dSlip = p.dipSlip ?? 0.0;
            const heaveBaseLen = 0.55 + nHeave * visScale;

            const heaveTipW = [
                originW[0] + nVec[0] * heaveBaseLen,
                originW[1] + nVec[1] * heaveBaseLen,
                originW[2] + nVec[2] * heaveBaseLen
            ];
            const pHeave = this._projectWorldPoint(heaveTipW[0], heaveTipW[1], heaveTipW[2], cam, cssW, cssH);
            if (pHeave)
            {
                const isHvHov = (this._hoveredHandle?.id === 'fault_heave_axis') || (this._gizmoDrag?.handle?.id === 'fault_heave_axis');
                this._drawFaultBadge(ctx, pHeave.sx, pHeave.sy, 'HV', '#a78bfa', isHvHov, 8.8);
                this._screenHandles.push({
                    id: 'fault_heave_axis',
                    kind: 'fault_heave_axis',
                    axisVec: nVec,
                    visScale,
                    centerWorld: originW,
                    anchorWorld: heaveTipW,
                    sx: pHeave.sx,
                    sy: pHeave.sy,
                    hitRadius: 13
                });
            }

            // Slip-vector handle offset cleanly on the fault plane so it never collides with Origin when slip = 0
            const slipAnchorBase = [
                originW[0] + nVec[0] * (0.28 + nHeave * 0.65) - dVec[0] * 0.42,
                originW[1] + nVec[1] * (0.28 + nHeave * 0.65) - dVec[1] * 0.42,
                originW[2] + nVec[2] * (0.28 + nHeave * 0.65) - dVec[2] * 0.42
            ];
            const slipTipW = [
                slipAnchorBase[0] + (sVec[0] * sSlip + dVec[0] * dSlip) * visScale,
                slipAnchorBase[1] + (sVec[1] * sSlip + dVec[1] * dSlip) * visScale,
                slipAnchorBase[2] + (sVec[2] * sSlip + dVec[2] * dSlip) * visScale
            ];
            const pSlipBase = this._projectWorldPoint(slipAnchorBase[0], slipAnchorBase[1], slipAnchorBase[2], cam, cssW, cssH);
            const pSlipTip  = this._projectWorldPoint(slipTipW[0], slipTipW[1], slipTipW[2], cam, cssW, cssH);
            if (pSlipBase && pSlipTip)
            {
                const isSlipHov = (this._hoveredHandle?.id === 'fault_slip_vec') || (this._gizmoDrag?.handle?.id === 'fault_slip_vec');
                const slipCol = isSlipHov ? '#7dd3fc' : '#38bdf8';
                ctx.save();
                ctx.strokeStyle = slipCol;
                ctx.lineWidth = isSlipHov ? 3.2 : 2.4;
                ctx.beginPath();
                ctx.moveTo(pSlipBase.sx, pSlipBase.sy);
                ctx.lineTo(pSlipTip.sx, pSlipTip.sy);
                ctx.stroke();
                ctx.restore();

                this._drawFaultBadge(ctx, pSlipTip.sx, pSlipTip.sy, 'SLIP', slipCol, isSlipHov, 11.5);
                this._screenHandles.push({
                    id: 'fault_slip_vec',
                    kind: 'fault_slip_vec',
                    normalVec: nVec,
                    visScale,
                    centerWorld: originW,
                    planeUpW: nVec,
                    anchorWorld: slipTipW,
                    sx: pSlipTip.sx,
                    sy: pSlipTip.sy,
                    hitRadius: 16
                });
            }

            // Hinge Tilt handle (`TLT`)
            const tiltRad = (p.hingeTiltDeg ?? 0.0) * DEG2RAD;
            const ct = Math.cos(tiltRad), st = Math.sin(tiltRad);
            const tiltDist = discR * 0.56;
            const tiltTipW = [
                originW[0] + (-dVec[0] * ct + nVec[0] * st) * tiltDist,
                originW[1] + (-dVec[1] * ct + nVec[1] * st) * tiltDist,
                originW[2] + (-dVec[2] * ct + nVec[2] * st) * tiltDist
            ];
            const pTilt = this._projectWorldPoint(tiltTipW[0], tiltTipW[1], tiltTipW[2], cam, cssW, cssH);
            if (pTilt)
            {
                const isTiltHov = (this._hoveredHandle?.id === 'fault_hinge_tilt') || (this._gizmoDrag?.handle?.id === 'fault_hinge_tilt');
                this._drawFaultBadge(ctx, pTilt.sx, pTilt.sy, 'TLT', '#f472b6', isTiltHov, 9.5);
                this._screenHandles.push({
                    id: 'fault_hinge_tilt',
                    kind: 'fault_hinge_tilt',
                    centerWorld: originW,
                    anchorWorld: tiltTipW,
                    sx: pTilt.sx,
                    sy: pTilt.sy,
                    hitRadius: 14
                });
            }
        }

        // 6. FAULT ORIGIN HANDLE (`O`) + VERTICAL LIFT ARROW (`Y`)
        if (this.gizmoToolMode !== 'translate')
        {
            const yLiftW = [originW[0], originW[1] + clamp(discR * 0.42, 0.75, 1.5), originW[2]];
            const pYLift = this._projectWorldPoint(yLiftW[0], yLiftW[1], yLiftW[2], cam, cssW, cssH);
            if (pYLift)
            {
                const isYHov = (this._hoveredHandle?.id === 'fault_origin_y') || (this._gizmoDrag?.handle?.id === 'fault_origin_y');
                ctx.save();
                ctx.strokeStyle = isYHov ? '#bbf7d0' : '#4ade80';
                ctx.lineWidth = isYHov ? 2.8 : 2.0;
                ctx.beginPath();
                ctx.moveTo(pOrigin.sx, pOrigin.sy);
                ctx.lineTo(pYLift.sx, pYLift.sy);
                ctx.stroke();
                ctx.restore();
                this._drawFaultBadge(ctx, pYLift.sx, pYLift.sy, 'Y', '#4ade80', isYHov, 8.2);
                this._screenHandles.push({
                    id: 'fault_origin_y',
                    kind: 'fault_origin_y',
                    axisVec: [0, 1, 0],
                    centerWorld: originW,
                    anchorWorld: yLiftW,
                    sx: pYLift.sx,
                    sy: pYLift.sy,
                    hitRadius: 13
                });
            }
        }

        const isOrigHov = (this._hoveredHandle?.id === 'fault_origin_xz') || (this._gizmoDrag?.handle?.id === 'fault_origin_xz');
        this._drawFaultBadge(ctx, pOrigin.sx, pOrigin.sy, 'O', '#fbbf24', isOrigHov, 10.0);
        this._screenHandles.push({
            id: 'fault_origin_xz',
            kind: 'fault_origin_xz',
            planeUpW: [0, 1, 0],
            centerWorld: originW,
            anchorWorld: originW,
            sx: pOrigin.sx,
            sy: pOrigin.sy,
            hitRadius: 15
        });

        // Live Geological Attitude / Kinematic Slip Readout Pill
        const dragKind = this._gizmoDrag?.handle?.kind || '';
        if (dragKind.startsWith('fault_'))
        {
            let pillTxt = `Strike ${(p.strikeYawDeg ?? 18).toFixed(1)}° · Dip ${(p.dipPitchDeg ?? 68).toFixed(1)}°`;
            let pillCol = '#fbbf24';
            if (dragKind === 'fault_slip_vec' || dragKind === 'fault_heave_axis' || dragKind === 'fault_hinge_tilt')
            {
                pillTxt = `Heave ${(p.normalHeave ?? 0).toFixed(2)}m · Strike-Slip ${(p.strikeSlip ?? 0).toFixed(2)}m · Dip-Slip ${(p.dipSlip ?? 0).toFixed(2)}m · Tilt ${(p.hingeTiltDeg ?? 0).toFixed(1)}°`;
                pillCol = '#38bdf8';
            }
            else if (dragKind === 'fault_origin_xz' || dragKind === 'fault_origin_y' || dragKind === 'fault_move_axis')
            {
                pillTxt = `Fault Origin  X ${(p.originX ?? 0).toFixed(2)}m · Y ${(p.originY ?? 1.8).toFixed(2)}m · Z ${(p.originZ ?? 0).toFixed(2)}m`;
                pillCol = '#4ade80';
            }
            else if (dragKind === 'fault_conj_angle')
            {
                pillTxt = `Conjugate X-Shear Inter-Angle  ${(p.conjugateAngleDeg ?? 62).toFixed(1)}°`;
                pillCol = '#fb7185';
            }
            this._drawGizmoReadoutPill(ctx, pOrigin.sx, pOrigin.sy + 28, pillTxt, pillCol);
        }
    }

    _renderSculptBrushOverlay(ctx, cam, cssW, cssH)
    {
        const hov = this._sculptHover;
        if (!hov) return;

        const bp = this.sculptBrushPreview;
        const effOp = this._sculptDrag?.opOverride
            || this._getEffectiveSculptOp(this._sculptModDown.shift, this._sculptModDown.ctrl);

        const opPalette = {
            add:     { stroke: '#4ade80', fill: 'rgba(74, 222, 128, 0.13)',  label: '+ CLAY ADD' },
            carve:   { stroke: '#fb7185', fill: 'rgba(251, 113, 133, 0.15)', label: '− CARVE CHISEL' },
            erase:   { stroke: '#ff3355', fill: 'rgba(255, 51, 85, 0.20)',   label: '✕ ERASE SDF (DELETE)' },
            flatten: { stroke: '#fbbf24', fill: 'rgba(251, 191, 36, 0.13)',  label: 'FLATTEN FACET' },
            smooth:  { stroke: '#38bdf8', fill: 'rgba(56, 189, 248, 0.13)',  label: 'SMOOTH RELAX' },
            inflate: { stroke: '#c084fc', fill: 'rgba(192, 132, 252, 0.13)', label: '+ INFLATE BULGE' },
            deflate: { stroke: '#f472b6', fill: 'rgba(244, 114, 182, 0.15)', label: '− DEFLATE SHRINK' },
            crease:  { stroke: '#f97316', fill: 'rgba(249, 115, 22, 0.14)',  label: '− CREASE FISSURE' },
            ridge:   { stroke: '#34d399', fill: 'rgba(52, 211, 153, 0.14)',  label: '+ CHISEL RIDGE' }
        };
        const style = opPalette[effOp] || opPalette.add;
        const rad = clamp(bp.brushRadius ?? 0.78, 0.08, 6.0);
        const hard = clamp(bp.brushHardness ?? 0.42, 0.0, 1.0);
        const sym = bp.symmetryMode || 'none';

        const drawRing3D = (pt, nrm, isMirror = false) =>
        {
            const pCenter = this._projectWorldPoint(pt[0], pt[1], pt[2], cam, cssW, cssH);
            if (!pCenter) return null;

            // Tangent basis perpendicular to 3D rock surface normal `nrm`
            let refX = 0, refY = 1, refZ = 0;
            if (Math.abs(nrm[1]) > 0.92) { refX = 1; refY = 0; refZ = 0; }
            let uX = refY * nrm[2] - refZ * nrm[1];
            let uY = refZ * nrm[0] - refX * nrm[2];
            let uZ = refX * nrm[1] - refY * nrm[0];
            const uL = Math.hypot(uX, uY, uZ) || 1;
            uX /= uL; uY /= uL; uZ /= uL;
            const vX = nrm[1] * uZ - nrm[2] * uY;
            const vY = nrm[2] * uX - nrm[0] * uZ;
            const vZ = nrm[0] * uY - nrm[1] * uX;

            const segs = 40;
            ctx.save();
            ctx.beginPath();
            let started = false;
            for (let i = 0; i <= segs; i++)
            {
                const a = (i / segs) * Math.PI * 2.0;
                const ca = Math.cos(a) * rad, sa = Math.sin(a) * rad;
                const pr = this._projectWorldPoint(
                    pt[0] + uX * ca + vX * sa + nrm[0] * 0.015,
                    pt[1] + uY * ca + vY * sa + nrm[1] * 0.015,
                    pt[2] + uZ * ca + vZ * sa + nrm[2] * 0.015,
                    cam, cssW, cssH
                );
                if (!pr) continue;
                if (!started) { ctx.moveTo(pr.sx, pr.sy); started = true; }
                else ctx.lineTo(pr.sx, pr.sy);
            }
            ctx.closePath();
            if (!isMirror)
            {
                ctx.fillStyle = style.fill;
                ctx.fill();
            }
            ctx.strokeStyle = style.stroke;
            ctx.globalAlpha = isMirror ? 0.48 : 0.96;
            ctx.lineWidth = isMirror ? 1.5 : (this._sculptDrag ? 2.8 : 2.1);
            if (isMirror) ctx.setLineDash([4, 4]);
            ctx.stroke();

            // Inner Hardness Falloff Ring
            if (!isMirror && hard > 0.04)
            {
                const inR = rad * clamp(0.18 + 0.72 * hard, 0.18, 0.92);
                ctx.beginPath();
                let sIn = false;
                for (let i = 0; i <= 32; i++)
                {
                    const a = (i / 32) * Math.PI * 2.0;
                    const ca = Math.cos(a) * inR, sa = Math.sin(a) * inR;
                    const pr = this._projectWorldPoint(
                        pt[0] + uX * ca + vX * sa + nrm[0] * 0.015,
                        pt[1] + uY * ca + vY * sa + nrm[1] * 0.015,
                        pt[2] + uZ * ca + vZ * sa + nrm[2] * 0.015,
                        cam, cssW, cssH
                    );
                    if (!pr) continue;
                    if (!sIn) { ctx.moveTo(pr.sx, pr.sy); sIn = true; }
                    else ctx.lineTo(pr.sx, pr.sy);
                }
                ctx.closePath();
                ctx.setLineDash([3, 3]);
                ctx.lineWidth = 1.25;
                ctx.globalAlpha = 0.68;
                ctx.stroke();
            }

            // Surface Normal Needle + Center Dot
            const nLen = rad * 0.42;
            const pTip = this._projectWorldPoint(
                pt[0] + nrm[0] * nLen,
                pt[1] + nrm[1] * nLen,
                pt[2] + nrm[2] * nLen,
                cam, cssW, cssH
            );
            ctx.setLineDash([]);
            ctx.globalAlpha = isMirror ? 0.45 : 0.92;
            if (pTip)
            {
                ctx.beginPath();
                ctx.moveTo(pCenter.sx, pCenter.sy);
                ctx.lineTo(pTip.sx, pTip.sy);
                ctx.lineWidth = 1.8;
                ctx.stroke();
            }
            ctx.beginPath();
            ctx.arc(pCenter.sx, pCenter.sy, isMirror ? 2.5 : 3.6, 0, Math.PI * 2);
            ctx.fillStyle = style.stroke;
            ctx.fill();
            ctx.restore();
            return pCenter;
        };

        const pMain = drawRing3D(hov.hitPoint, hov.normal, false);
        if ((sym === 'x' || sym === 'xz') && Math.abs(hov.hitPoint[0]) > 0.05)
        {
            drawRing3D([-hov.hitPoint[0], hov.hitPoint[1], hov.hitPoint[2]], [-hov.normal[0], hov.normal[1], hov.normal[2]], true);
        }
        if ((sym === 'z' || sym === 'xz') && Math.abs(hov.hitPoint[2]) > 0.05)
        {
            drawRing3D([hov.hitPoint[0], hov.hitPoint[1], -hov.hitPoint[2]], [hov.normal[0], hov.normal[1], -hov.normal[2]], true);
        }
        if (sym === 'xz' && Math.abs(hov.hitPoint[0]) > 0.05 && Math.abs(hov.hitPoint[2]) > 0.05)
        {
            drawRing3D([-hov.hitPoint[0], hov.hitPoint[1], -hov.hitPoint[2]], [-hov.normal[0], hov.normal[1], -hov.normal[2]], true);
        }

        if (pMain)
        {
            const strPct = Math.round((bp.brushStrength ?? 0.58) * 100);
            const symTxt = sym !== 'none' ? ` · Sym ${sym.toUpperCase()}` : '';
            this._drawGizmoReadoutPill(
                ctx,
                pMain.sx,
                pMain.sy + 30,
                `${style.label} · R ${rad.toFixed(2)}m · S ${strPct}%${symTxt}`,
                style.stroke
            );
        }
    }

    _renderWindDebugOverlay(ctx, cam, cssW, cssH)
    {
        const cfg = this.windDebugConfig;
        if (!cfg || !cfg.enabled || !this.compiledStack) return;

        const bounds = this.compiledStack.bounds;
        const spanX = Math.max(1.5, bounds.maxX - bounds.minX);
        const spanZ = Math.max(1.5, bounds.maxZ - bounds.minZ);
        const cx = (bounds.minX + bounds.maxX) * 0.5;
        const cz = (bounds.minZ + bounds.maxZ) * 0.5;
        const floorY = Math.max(0.05, bounds.minY + 0.04);
        const now = typeof performance !== 'undefined' ? performance.now() : Date.now();

        // 1. Optional 3D Compass Rose Ring (`N = -Z`, `E = +X`, `S = +Z`, `W = -X`) + FROM -> TOWARD Banner
        if (cfg.showCompassRing !== false)
        {
            const ringR = Math.max(2.2, Math.max(spanX, spanZ) * 0.66);
            ctx.save();
            ctx.strokeStyle = 'rgba(148, 179, 204, 0.28)';
            ctx.lineWidth = 1.3;
            ctx.setLineDash([5, 5]);
            ctx.beginPath();
            let started = false;
            for (let s = 0; s <= 64; s++)
            {
                const a = (s / 64) * Math.PI * 2;
                const pr = this._projectWorldPoint(cx + Math.cos(a) * ringR, floorY, cz + Math.sin(a) * ringR, cam, cssW, cssH);
                if (!pr) { started = false; continue; }
                if (!started) { ctx.moveTo(pr.sx, pr.sy); started = true; }
                else ctx.lineTo(pr.sx, pr.sy);
            }
            ctx.stroke();
            ctx.setLineDash([]);

            const cardinals = [
                { lbl: 'N', dx: 0, dz: -1, col: '#7dd3fc' },
                { lbl: 'NE', dx: 0.7071, dz: -0.7071, col: 'rgba(203,219,232,0.65)' },
                { lbl: 'E', dx: 1, dz: 0, col: '#cbd5e1' },
                { lbl: 'SE', dx: 0.7071, dz: 0.7071, col: 'rgba(203,219,232,0.65)' },
                { lbl: 'S', dx: 0, dz: 1, col: '#cbd5e1' },
                { lbl: 'SW', dx: -0.7071, dz: 0.7071, col: 'rgba(203,219,232,0.65)' },
                { lbl: 'W', dx: -1, dz: 0, col: '#cbd5e1' },
                { lbl: 'NW', dx: -0.7071, dz: -0.7071, col: 'rgba(203,219,232,0.65)' }
            ];
            ctx.textAlign = 'center';
            ctx.textBaseline = 'middle';
            for (const c of cardinals)
            {
                const pLbl = this._projectWorldPoint(cx + c.dx * (ringR + 0.34), floorY, cz + c.dz * (ringR + 0.34), cam, cssW, cssH);
                if (!pLbl) continue;
                const major = c.lbl.length === 1;
                ctx.font = major ? '700 10.5px ui-sans-serif, system-ui, sans-serif' : '600 8.5px ui-sans-serif, system-ui, sans-serif';
                ctx.fillStyle = c.col;
                ctx.fillText(c.lbl, pLbl.sx, pLbl.sy);
            }

            // Upwind Entry Indicator Arrow on the Compass Ring
            const comp = windCompassFromAzimuth(cfg.azimuthDeg);
            const upX = cx - comp.wx * (ringR * 1.04);
            const upZ = cz - comp.wz * (ringR * 1.04);
            const inX = cx - comp.wx * (ringR * 0.72);
            const inZ = cz - comp.wz * (ringR * 0.72);
            const pUp = this._projectWorldPoint(upX, floorY + 0.08, upZ, cam, cssW, cssH);
            const pIn = this._projectWorldPoint(inX, floorY + 0.08, inZ, cam, cssW, cssH);
            if (pUp && pIn)
            {
                ctx.strokeStyle = '#38bdf8';
                ctx.fillStyle = '#38bdf8';
                ctx.lineWidth = 2.6;
                ctx.beginPath();
                ctx.moveTo(pUp.sx, pUp.sy);
                ctx.lineTo(pIn.sx, pIn.sy);
                ctx.stroke();

                const dx = pIn.sx - pUp.sx, dy = pIn.sy - pUp.sy;
                const dl = Math.hypot(dx, dy);
                if (dl > 4)
                {
                    const ux = dx / dl, uy = dy / dl;
                    ctx.beginPath();
                    ctx.moveTo(pIn.sx, pIn.sy);
                    ctx.lineTo(pIn.sx - ux * 9 - uy * 4.5, pIn.sy - uy * 9 + ux * 4.5);
                    ctx.lineTo(pIn.sx - ux * 9 + uy * 4.5, pIn.sy - uy * 9 - ux * 4.5);
                    ctx.closePath();
                    ctx.fill();
                }
                this._drawGizmoReadoutPill(
                    ctx,
                    pUp.sx,
                    pUp.sy - 15,
                    `FROM ${comp.fromPoint} → ${comp.towardPoint} (${Math.round(comp.azimuthDeg)}°)`,
                    '#38bdf8'
                );
            }
            ctx.restore();
        }

        const sim = this.simulatorRef;
        const simQuery = { dSim: 0, delta: 0, exposure: 0, hardness: 0.5 };
        const sampleSdf = (wx, wy, wz) =>
        {
            if (sim && sim.hasSimulatedChanges)
            {
                sim.sampleWorld(wx, wy, wz, simQuery);
                return simQuery.dSim;
            }
            return evalRock2StackSdf(this.compiledStack, wx, wy, wz, null);
        };
        const voxSz = sim?.sdf?.voxelSize || (Math.max(spanX, spanZ) / 84);

        // True 3D camera-ray rock occlusion test: prevents lee/backside arrows &
        // streamlines from being drawn across the front of solid cliffs!
        const bPad = 0.35;
        const bMinX = bounds.minX - bPad, bMaxX = bounds.maxX + bPad;
        const bMinY = bounds.minY - bPad, bMaxY = bounds.maxY + bPad;
        const bMinZ = bounds.minZ - bPad, bMaxZ = bounds.maxZ + bPad;
        const clipAxis = (o, u, lo, hi) =>
        {
            if (Math.abs(u) < 1e-6) return (o >= lo && o <= hi) ? [-1e9, 1e9] : [1e9, -1e9];
            const t0 = (lo - o) / u, t1 = (hi - o) / u;
            return t0 < t1 ? [t0, t1] : [t1, t0];
        };
        const isPointOccludedByRock = (wx, wy, wz) =>
        {
            const ox = cam.camPos[0], oy = cam.camPos[1], oz = cam.camPos[2];
            const rx = wx - ox, ry = wy - oy, rz = wz - oz;
            const dist = Math.hypot(rx, ry, rz);
            if (dist < 0.25) return false;
            const ux = rx / dist, uy = ry / dist, uz = rz / dist;
            let tMin = 0.05;
            let tMax = dist - Math.max(0.20, voxSz * 1.75);
            if (tMax <= tMin) return false;

            const [tx0, tx1] = clipAxis(ox, ux, bMinX, bMaxX);
            const [ty0, ty1] = clipAxis(oy, uy, bMinY, bMaxY);
            const [tz0, tz1] = clipAxis(oz, uz, bMinZ, bMaxZ);
            tMin = Math.max(tMin, tx0, ty0, tz0);
            tMax = Math.min(tMax, tx1, ty1, tz1);
            if (tMax <= tMin) return false;

            let t = tMin;
            const minStep = Math.max(0.11, voxSz * 0.72);
            for (let s = 0; s < 24 && t < tMax; s++)
            {
                const d = sampleSdf(ox + ux * t, oy + uy * t, oz + uz * t);
                if (d < -voxSz * 0.14) return true;
                t += Math.max(minStep, d * 0.78);
            }
            return false;
        };

        // 2 & 3. Build cached 1-direction obstacle-wrapping 3D Wind Field + Laminar Streamlines
        const simStepBucket = Math.floor((cfg.phase || 0) / 6);
        const key = [
            Math.round((cfg.azimuthDeg || 0) * 2),
            Math.round((cfg.windSpeed || 0) * 100),
            Math.round((cfg.streamlining || 0) * 100),
            Math.round((cfg.curtainHeight || 0) * 100),
            simStepBucket,
            this.hasSimChanges ? 1 : 0
        ].join('|');

        const age = now - this._windFieldBuiltAt;
        if (!this._windFieldCache || (key !== this._windFieldKey && age > 55) || age > 320)
        {
            const fieldOpts = {
                sampleSdf,
                bounds,
                voxelSize: voxSz,
                azimuthDeg: cfg.azimuthDeg,
                windSpeed: cfg.windSpeed,
                streamlining: cfg.streamlining,
                curtainHeight: cfg.curtainHeight,
                floorDivisions: 8,
                surfaceBands: 3
            };
            this._windFieldCache = buildRock3DWindVectorField(fieldOpts);
            this._windStreamlineCache = traceRock3DWindStreamlines({
                ...fieldOpts,
                linesPerBand: 4,
                bands: 2
            });
            this._windFieldKey = key;
            this._windFieldBuiltAt = now;
        }

        // Draw smooth 1-direction obstacle-wrapping 3D streamlines (occluded behind rock!)
        if (cfg.showStreamlines !== false && Array.isArray(this._windStreamlineCache) && this._windStreamlineCache.length > 0)
        {
            ctx.save();
            ctx.lineCap = 'round';
            ctx.lineJoin = 'round';
            for (let tIdx = 0; tIdx < this._windStreamlineCache.length; tIdx++)
            {
                const trail = this._windStreamlineCache[tIdx];
                if (!trail || trail.length < 2) continue;
                for (let k = 1; k < trail.length; k++)
                {
                    const a0 = trail[k - 1];
                    const a1 = trail[k];
                    const p0 = this._projectWorldPoint(a0.x, a0.y, a0.z, cam, cssW, cssH);
                    const p1 = this._projectWorldPoint(a1.x, a1.y, a1.z, cam, cssW, cssH);
                    if (!p0 || !p1) continue;
                    const mx = (a0.x + a1.x) * 0.5;
                    const my = (a0.y + a1.y) * 0.5;
                    const mz = (a0.z + a1.z) * 0.5;
                    if (isPointOccludedByRock(mx, my, mz)) continue;

                    const [r, g, b] = windSpeedColor(a1.speedNorm ?? 0.5);
                    const fadeEnds = Math.min(1.0, Math.min(k / 3.0, (trail.length - k) / 3.0));
                    const alpha = (a1.lee ? 0.28 : 0.52) * fadeEnds;
                    ctx.strokeStyle = `rgba(${r},${g},${b},${alpha.toFixed(2)})`;
                    ctx.lineWidth = a1.lee ? 1.2 : 1.75;
                    if (a1.lee) ctx.setLineDash([4, 4]);
                    else ctx.setLineDash([]);
                    ctx.beginPath();
                    ctx.moveTo(p0.sx, p0.sy);
                    ctx.lineTo(p1.sx, p1.sy);
                    ctx.stroke();
                }
            }
            ctx.restore();
        }

        const arrows = this._windFieldCache.arrows;
        ctx.save();
        ctx.lineCap = 'round';
        for (let i = 0; i < arrows.length; i++)
        {
            const a = arrows[i];
            const bPt = this._projectWorldPoint(a.x, a.y, a.z, cam, cssW, cssH);
            if (!bPt || bPt.sx < -60 || bPt.sx > cssW + 60 || bPt.sy < -60 || bPt.sy > cssH + 60) continue;

            // Depth-cull arrows occluded behind the 3D rock formation!
            const midX = (a.x + a.tipX) * 0.5;
            const midY = (a.y + a.tipY) * 0.5;
            const midZ = (a.z + a.tipZ) * 0.5;
            if (isPointOccludedByRock(midX, midY, midZ)) continue;

            if (!a.active)
            {
                ctx.strokeStyle = 'rgba(200,215,225,0.35)';
                ctx.lineWidth = 1;
                ctx.beginPath();
                ctx.arc(bPt.sx, bPt.sy, 2.2, 0, Math.PI * 2);
                ctx.stroke();
                continue;
            }

            const tPt = this._projectWorldPoint(a.tipX, a.tipY, a.tipZ, cam, cssW, cssH);
            if (!tPt) continue;
            const dx = tPt.sx - bPt.sx;
            const dy = tPt.sy - bPt.sy;
            const dl = Math.hypot(dx, dy);
            if (dl < 3) continue;

            const [r, g, bl] = windSpeedColor(a.speedNorm);
            const alpha = (a.zone === 'surface' ? 0.58 : 0.40) + 0.40 * a.exposure;
            const colStr = `rgba(${r},${g},${bl},${clamp(alpha, 0.28, 0.96).toFixed(2)})`;
            ctx.strokeStyle = colStr;
            ctx.fillStyle = colStr;
            ctx.lineWidth = (a.zone === 'surface' ? 1.7 : 1.35) + 1.0 * a.speedNorm;
            ctx.beginPath();
            ctx.moveTo(bPt.sx, bPt.sy);
            ctx.lineTo(tPt.sx, tPt.sy);
            ctx.stroke();

            const ux = dx / dl;
            const uy = dy / dl;
            const ah = Math.min(8.4, 3.2 + dl * 0.22);
            const aw = ah * 0.45;
            ctx.beginPath();
            ctx.moveTo(tPt.sx, tPt.sy);
            ctx.lineTo(tPt.sx - ux * ah - uy * aw, tPt.sy - uy * ah + ux * aw);
            ctx.lineTo(tPt.sx - ux * ah + uy * aw, tPt.sy - uy * ah - ux * aw);
            ctx.closePath();
            ctx.fill();

            // Travelling pulse dot matching `5079e133` so wind direction reads instantly at a glance
            if (dl > 13)
            {
                const pulsePhase = (now * 0.00038 * (0.4 + a.speedNorm) + ((i * 37) % 101) / 101) % 1;
                ctx.fillStyle = 'rgba(255,255,255,0.92)';
                ctx.beginPath();
                ctx.arc(bPt.sx + dx * pulsePhase, bPt.sy + dy * pulsePhase, 1.75, 0, Math.PI * 2);
                ctx.fill();
            }
        }
        ctx.restore();
    }

    _renderGizmoOverlay(cam)
    {
        const ov = this.overlayCanvas;
        const ctx = this.ctx2d;
        if (!ov || !ctx) return;

        const dpr = Math.min(window.devicePixelRatio || 1, 2);
        const cssW = Math.max(1, ov.clientWidth || this.canvas.clientWidth);
        const cssH = Math.max(1, ov.clientHeight || this.canvas.clientHeight);
        const pw = Math.max(1, Math.floor(cssW * dpr));
        const ph = Math.max(1, Math.floor(cssH * dpr));
        if (ov.width !== pw || ov.height !== ph)
        {
            ov.width = pw;
            ov.height = ph;
        }

        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        ctx.clearRect(0, 0, cssW, cssH);

        this._renderWindDebugOverlay(ctx, cam, cssW, cssH);

        this._screenHandles = [];
        this._screenSplineSegs = [];
        this._screenRotateSegs = [];

        if (this.gizmoToolMode === 'sculpt')
        {
            this._renderSculptBrushOverlay(ctx, cam, cssW, cssH);
            return;
        }

        const layer = this.activeLayer;
        if (!this.showGizmos || !layer || !layer.enabled) return;

        if (isRock2ModifierType(layer.type))
        {
            if (layer.type === 'split_fault')
            {
                this._renderFaultModifierGizmo(ctx, cam, cssW, cssH, layer);
            }
            return;
        }

        const { R, pivot } = this._getLayerTransform(layer);
        const lSx = clamp(layer.params?.scaleX ?? 1.0, 0.12, 8.0);
        const lSy = clamp(layer.params?.scaleY ?? 1.0, 0.12, 8.0);
        const lSz = clamp(layer.params?.scaleZ ?? 1.0, 0.12, 8.0);

        const compLayer = this.compiledStack?.compiledLayers?.find(c => c.id === layer.id);
        const lBounds = compLayer?.bounds || null;
        const g = layer.generator || { type: 'none' };

        // Clamp / validate per-instance selection against current generator count
        const totalGenCount = compLayer?.rawInstanceCount ?? 1;
        if (g.type === 'none' || totalGenCount <= 1 || this.selectedInstanceIndex >= totalGenCount)
        {
            this.selectedInstanceIndex = -1;
        }
        const selInstIdx = this.selectedInstanceIndex;
        const selInstEntry = (selInstIdx >= 0 && compLayer?.instanceBounds) ? compLayer.instanceBounds[selInstIdx] : null;

        // PER-INSTANCE SUB-ROCK EDIT MODE (Move / Rotate / Scale individual rock #k inside Array / Spline / Arch / Cloud / Scatter)
        if (selInstIdx >= 0)
        {
            this._drawSelectionBounds(ctx, cam, cssW, cssH, lBounds, null, 'rgba(239, 244, 207, 0.16)');

            // Draw sibling rock quick-pick markers so user can hop between individual rocks in 1 click
            if (compLayer?.instanceBounds)
            {
                ctx.save();
                for (const [kStr, ib] of Object.entries(compLayer.instanceBounds))
                {
                    const kNum = Number(kStr);
                    if (kNum === selInstIdx || !ib) continue;
                    const pSib = this._projectWorldPoint(ib.cx, ib.cy, ib.cz, cam, cssW, cssH);
                    if (!pSib) continue;
                    const hasOv = !!(g.instanceOverrides && g.instanceOverrides[kNum]);
                    const isHovSib = this._hoveredHandle?.id === `sel_inst_${kNum}`;
                    ctx.fillStyle = isHovSib ? '#7dd3fc' : (hasOv ? 'rgba(56, 189, 248, 0.88)' : 'rgba(239, 244, 207, 0.55)');
                    ctx.strokeStyle = 'rgba(10, 12, 16, 0.85)';
                    ctx.lineWidth = 1.5;
                    ctx.beginPath();
                    ctx.arc(pSib.sx, pSib.sy, isHovSib ? 6.5 : 4.5, 0, Math.PI * 2);
                    ctx.fill();
                    ctx.stroke();

                    this._screenHandles.push({
                        id: `sel_inst_${kNum}`,
                        kind: 'select_instance',
                        instanceIndex: kNum,
                        anchorWorld: [ib.cx, ib.cy, ib.cz],
                        sx: pSib.sx,
                        sy: pSib.sy,
                        hitRadius: 10
                    });
                }
                ctx.restore();
            }

            if (selInstEntry)
            {
                const instLabel = `Rock #${selInstIdx + 1} / ${totalGenCount} · Esc → Layer`;
                this._drawSelectionBounds(ctx, cam, cssW, cssH, selInstEntry, instLabel, 'rgba(56, 189, 248, 0.88)', '#7dd3fc');
                const instTool = this.gizmoToolMode === 'path' ? 'translate' : this.gizmoToolMode;
                this._renderTrsGizmo(
                    ctx, cam, cssW, cssH, layer, instTool,
                    [selInstEntry.cx, selInstEntry.cy, selInstEntry.cz],
                    selInstEntry.worldR || R
                );
            }
            return;
        }

        this._drawSelectionBounds(ctx, cam, cssW, cssH, lBounds, layer.name);

        const effectiveTool = (this.gizmoToolMode === 'path' && g.type === 'none')
            ? 'translate'
            : this.gizmoToolMode;

        if (effectiveTool !== 'path')
        {
            const centerW = lBounds
                ? [lBounds.cx, lBounds.cy, lBounds.cz]
                : [pivot[0], pivot[1] + Math.max(0.8, (layer.params?.height ?? 3.0) * 0.5), pivot[2]];
            this._renderTrsGizmo(ctx, cam, cssW, cssH, layer, effectiveTool, centerW, R);
            return;
        }

        const projLocal = (lx, ly, lz) =>
        {
            const w = forwardRock2Point(R, pivot, lx * lSx, ly * lSy, lz * lSz);
            return this._projectWorldPoint(w[0], w[1], w[2], cam, cssW, cssH);
        };

        // Draw generated rock instance markers + orientation ticks (customized rocks get a cyan ring!)
        const evalRes = evaluateRock2GeneratorInstances(g, layer.params, layer.type);
        const floatHover = layer.type === 'floating_rock' ? Math.max(0.0, layer.params?.hoverHeight ?? 2.4) : 0.0;
        ctx.save();
        for (let i = 0; i < evalRes.instances.length; i++)
        {
            const inst = evalRes.instances[i];
            const iy = inst.pos[1] + floatHover;
            const p0 = projLocal(inst.pos[0], iy, inst.pos[2]);
            if (!p0) continue;
            if (inst.hasOverride)
            {
                ctx.save();
                ctx.strokeStyle = '#38bdf8';
                ctx.lineWidth = 1.6;
                ctx.beginPath();
                ctx.arc(p0.sx, p0.sy, 6.2, 0, Math.PI * 2);
                ctx.stroke();
                ctx.restore();
            }
            if (floatHover > 0.1)
            {
                const pGround = projLocal(inst.pos[0], inst.pos[1], inst.pos[2]);
                if (pGround)
                {
                    ctx.save();
                    ctx.strokeStyle = 'rgba(124, 212, 248, 0.36)';
                    ctx.setLineDash([3, 3]);
                    ctx.lineWidth = 1.1;
                    ctx.beginPath();
                    ctx.moveTo(pGround.sx, pGround.sy);
                    ctx.lineTo(p0.sx, p0.sy);
                    ctx.stroke();
                    ctx.restore();
                }
            }
            const yawRad = inst.yawDeg * DEG2RAD;
            const tickLen = 0.42;
            const pDir = projLocal(
                inst.pos[0] + Math.sin(yawRad) * tickLen,
                iy,
                inst.pos[2] + Math.cos(yawRad) * tickLen
            );
            if (pDir)
            {
                ctx.strokeStyle = floatHover > 0.1 ? 'rgba(124, 212, 248, 0.58)' : 'rgba(239, 244, 207, 0.42)';
                ctx.lineWidth = 1.4;
                ctx.beginPath();
                ctx.moveTo(p0.sx, p0.sy);
                ctx.lineTo(pDir.sx, pDir.sy);
                ctx.stroke();
            }
            ctx.fillStyle = floatHover > 0.1 ? 'rgba(124, 212, 248, 0.86)' : 'rgba(239, 244, 207, 0.72)';
            ctx.beginPath();
            ctx.arc(p0.sx, p0.sy, 2.8, 0, Math.PI * 2);
            ctx.fill();
        }
        ctx.restore();

        // 1. INTERACTIVE 3D SPLINE OVERLAY & KNOT GIZMOS (WALL & 3D ARCH SPAN)
        if (g.type === 'spline')
        {
            const isArch = g.splineMode === 'arch_span';
            const arcTable = buildRock2SplineArcTable(isArch ? { ...g, closedLoop: 0 } : g, isArch ? 24 : 18);
            const samples = arcTable.samples;

            // Ground shadow projection at y = 0 + Upper Crest / Intrados Portal Guide
            ctx.save();
            ctx.setLineDash([4, 4]);
            ctx.strokeStyle = isArch ? 'rgba(125, 211, 252, 0.34)' : 'rgba(239, 244, 207, 0.24)';
            ctx.lineWidth = 1.3;
            ctx.beginPath();
            let startedFloor = false;
            for (let i = 0; i < samples.length; i++)
            {
                const pF = projLocal(samples[i].x, 0.0, samples[i].z);
                if (!pF) { startedFloor = false; continue; }
                if (!startedFloor) { ctx.moveTo(pF.sx, pF.sy); startedFloor = true; }
                else ctx.lineTo(pF.sx, pF.sy);
            }
            ctx.stroke();

            const cliffH = Math.max(0.5, layer.params?.height ?? 3.5);
            ctx.setLineDash([6, 5]);
            ctx.strokeStyle = isArch ? 'rgba(125, 211, 252, 0.52)' : 'rgba(240, 182, 127, 0.36)';
            ctx.lineWidth = 1.35;
            ctx.beginPath();
            let startedCrest = false;
            for (let i = 0; i < samples.length; i++)
            {
                const s = samples[i];
                const yGuide = isArch
                    ? Math.max(0.0, s.y - cliffH * 0.44 * (s.scale ?? 1.0) * (1.0 - (g.archCrownThin ?? 0.22) * Math.sin((i / Math.max(1, samples.length - 1)) * Math.PI)))
                    : (s.y + cliffH * (s.scale ?? 1.0));
                const pC = projLocal(s.x, yGuide, s.z);
                if (!pC) { startedCrest = false; continue; }
                if (!startedCrest) { ctx.moveTo(pC.sx, pC.sy); startedCrest = true; }
                else ctx.lineTo(pC.sx, pC.sy);
            }
            ctx.stroke();

            if (isArch && samples.length >= 3)
            {
                const sStart = samples[0];
                const sEnd = samples[samples.length - 1];
                let apexSample = samples[Math.floor(samples.length * 0.5)];
                for (let i = 0; i < samples.length; i++)
                {
                    if (samples[i].y > apexSample.y) apexSample = samples[i];
                }
                const spanM = (Math.hypot(sEnd.x - sStart.x, sEnd.z - sStart.z) * lSx).toFixed(1);
                const apexM = (apexSample.y * lSy).toFixed(1);
                const pApex = projLocal(apexSample.x, apexSample.y + cliffH * 0.65, apexSample.z);
                if (pApex)
                {
                    this._drawGizmoReadoutPill(ctx, pApex.sx, pApex.sy - 14, `Arch Span ${spanM}m · Apex ${apexM}m`, '#f0b67f');
                }
            }
            ctx.restore();

            // Outward cliff-face normal ticks along the spline
            if ((g.alignToTangent ?? 1) > 0.5)
            {
                ctx.save();
                ctx.strokeStyle = 'rgba(240, 182, 127, 0.55)';
                ctx.lineWidth = 1.4;
                const stride = Math.max(2, Math.floor(samples.length / 10));
                for (let i = stride; i < samples.length - 1; i += stride)
                {
                    const s = samples[i];
                    const nx = -s.tz, nz = s.tx;
                    const a = projLocal(s.x, s.y, s.z);
                    const b = projLocal(s.x + nx * 0.55, s.y, s.z + nz * 0.55);
                    if (a && b)
                    {
                        ctx.beginPath();
                        ctx.moveTo(a.sx, a.sy);
                        ctx.lineTo(b.sx, b.sy);
                        ctx.stroke();
                    }
                }
                ctx.restore();
            }

            // Main 3D Catmull-Rom Spline Curve (dark halo + bright studio lime-gold stroke)
            const pts2D = samples.map(s => projLocal(s.x, s.y, s.z));
            for (let i = 0; i < samples.length - 1; i++)
            {
                const a = pts2D[i], b = pts2D[i + 1];
                if (!a || !b) continue;
                this._screenSplineSegs.push({
                    x0: a.sx, y0: a.sy,
                    x1: b.sx, y1: b.sy,
                    segIndex: samples[i].segIndex,
                    l0: [samples[i].x, samples[i].y, samples[i].z],
                    l1: [samples[i + 1].x, samples[i + 1].y, samples[i + 1].z],
                    s0: samples[i].scale,
                    s1: samples[i + 1].scale
                });
            }

            const strokeSpline = (color, width) =>
            {
                ctx.strokeStyle = color;
                ctx.lineWidth = width;
                ctx.lineJoin = 'round';
                ctx.lineCap = 'round';
                ctx.beginPath();
                let open = false;
                for (let i = 0; i < pts2D.length; i++)
                {
                    const p = pts2D[i];
                    if (!p) { open = false; continue; }
                    if (!open) { ctx.moveTo(p.sx, p.sy); open = true; }
                    else ctx.lineTo(p.sx, p.sy);
                }
                ctx.stroke();
            };

            ctx.save();
            strokeSpline('rgba(10, 12, 16, 0.85)', 5.2);
            strokeSpline('#eff4cf', 2.4);
            ctx.restore();

            // Double-click curve insert preview badge
            if (this._hoveredCurveInsert && !this._gizmoDrag)
            {
                const hi = this._hoveredCurveInsert;
                ctx.save();
                ctx.fillStyle = '#52d69c';
                ctx.strokeStyle = '#101412';
                ctx.lineWidth = 2;
                ctx.beginPath();
                ctx.arc(hi.px, hi.py, 7.5, 0, Math.PI * 2);
                ctx.fill();
                ctx.stroke();
                ctx.fillStyle = '#0d120f';
                ctx.font = '700 11px ui-sans-serif, system-ui, sans-serif';
                ctx.textAlign = 'center';
                ctx.textBaseline = 'middle';
                ctx.fillText('+', hi.px, hi.py + 0.5);
                ctx.restore();
            }

            // Knot Gizmos (XZ planar move + Y vertical elevation arrow)
            const knots = arcTable.knots;
            for (let k = 0; k < knots.length; k++)
            {
                const kn = knots[k];
                this._drawHandleWithElevationArrow(ctx, cam, cssW, cssH, R, pivot, kn.x, kn.y, kn.z, {
                    idXZ: `sp_xz_${k}`,
                    idY: `sp_y_${k}`,
                    kindXZ: 'spline_knot_xz',
                    kindY: 'spline_knot_y',
                    knotIndex: k,
                    selected: k === this.selectedKnotIndex,
                    label: String(k + 1),
                    accent: '#eff4cf'
                });
            }
            return;
        }

        // 2. INTERACTIVE 3D ARRAY OVERLAY & ENDPOINT / EXTENT GIZMOS
        if (g.type === 'array')
        {
            const mode = (g.arrayMode === 'linear' || !g.arrayMode) ? 'line' : g.arrayMode;

            if (mode === 'line' || mode === 'colonnade_wall')
            {
                const ax = g.startX ?? -4.8, ay = g.startY ?? 0.0, az = g.startZ ?? 0.0;
                const bx = g.endX ?? 4.8,    by = g.endY ?? 0.0,   bz = g.endZ ?? 0.0;
                const pA = projLocal(ax, ay, az);
                const pB = projLocal(bx, by, bz);

                // Lateral jitter corridor preview lines
                const lat = g.lateralJitter ?? 0.24;
                if (lat > 0.02)
                {
                    const dx = bx - ax, dz = bz - az;
                    const hl = Math.hypot(dx, dz) || 1;
                    const nx = -dz / hl, nz = dx / hl;
                    ctx.save();
                    ctx.setLineDash([4, 5]);
                    ctx.strokeStyle = 'rgba(125, 211, 252, 0.28)';
                    ctx.lineWidth = 1.2;
                    for (const sgn of [-1, 1])
                    {
                        const c0 = projLocal(ax + nx * lat * sgn, ay, az + nz * lat * sgn);
                        const c1 = projLocal(bx + nx * lat * sgn, by, bz + nz * lat * sgn);
                        if (c0 && c1)
                        {
                            ctx.beginPath();
                            ctx.moveTo(c0.sx, c0.sy);
                            ctx.lineTo(c1.sx, c1.sy);
                            ctx.stroke();
                        }
                    }
                    ctx.restore();
                }

                if (pA && pB)
                {
                    ctx.save();
                    ctx.strokeStyle = 'rgba(10, 12, 16, 0.82)';
                    ctx.lineWidth = 4.6;
                    ctx.beginPath();
                    ctx.moveTo(pA.sx, pA.sy);
                    ctx.lineTo(pB.sx, pB.sy);
                    ctx.stroke();

                    ctx.setLineDash([7, 5]);
                    ctx.strokeStyle = '#7dd3fc';
                    ctx.lineWidth = 2.3;
                    ctx.beginPath();
                    ctx.moveTo(pA.sx, pA.sy);
                    ctx.lineTo(pB.sx, pB.sy);
                    ctx.stroke();
                    ctx.setLineDash([]);

                    // Midpoint meter & rock count readout pill
                    const mx = (pA.sx + pB.sx) * 0.5;
                    const my = (pA.sy + pB.sy) * 0.5 - 14;
                    const distM = Math.hypot(bx - ax, by - ay, bz - az).toFixed(1);
                    const tag = `${distM}m · ×${evalRes.instances.length} varied`;
                    ctx.font = '600 10px ui-sans-serif, system-ui, sans-serif';
                    const tw = ctx.measureText(tag).width + 12;
                    ctx.fillStyle = 'rgba(14, 18, 24, 0.86)';
                    ctx.strokeStyle = 'rgba(125, 211, 252, 0.45)';
                    ctx.lineWidth = 1;
                    ctx.beginPath();
                    ctx.roundRect(mx - tw * 0.5, my - 9, tw, 18, 9);
                    ctx.fill();
                    ctx.stroke();
                    ctx.fillStyle = '#bae6fd';
                    ctx.textAlign = 'center';
                    ctx.textBaseline = 'middle';
                    ctx.fillText(tag, mx, my);
                    ctx.restore();
                }

                this._drawHandleWithElevationArrow(ctx, cam, cssW, cssH, R, pivot, ax, ay, az, {
                    idXZ: 'arr_a_xz', idY: 'arr_a_y',
                    kindXZ: 'array_start_xz', kindY: 'array_start_y',
                    selected: true, label: 'A', accent: '#7dd3fc'
                });
                this._drawHandleWithElevationArrow(ctx, cam, cssW, cssH, R, pivot, bx, by, bz, {
                    idXZ: 'arr_b_xz', idY: 'arr_b_y',
                    kindXZ: 'array_end_xz', kindY: 'array_end_y',
                    selected: true, label: 'B', accent: '#7dd3fc'
                });
            }
            else if (mode === 'grid2d' || mode === 'grid3d')
            {
                const halfX = Math.max(0.4, ((Math.round(g.countX ?? 3) - 1) * (g.stepX ?? 2.4)) * 0.5);
                const halfZ = Math.max(0.4, ((Math.round(g.countZ ?? 3) - 1) * (g.stepZ ?? 2.4)) * 0.5);
                const corners = [
                    projLocal(-halfX, 0, -halfZ),
                    projLocal( halfX, 0, -halfZ),
                    projLocal( halfX, 0,  halfZ),
                    projLocal(-halfX, 0,  halfZ)
                ];
                if (corners.every(Boolean))
                {
                    ctx.save();
                    ctx.setLineDash([6, 4]);
                    ctx.strokeStyle = '#7dd3fc';
                    ctx.lineWidth = 1.8;
                    ctx.beginPath();
                    ctx.moveTo(corners[0].sx, corners[0].sy);
                    for (let i = 1; i < 4; i++) ctx.lineTo(corners[i].sx, corners[i].sy);
                    ctx.closePath();
                    ctx.stroke();
                    ctx.restore();
                }
                this._drawHandleWithElevationArrow(ctx, cam, cssW, cssH, R, pivot, halfX, 0, 0, {
                    idXZ: 'arr_gx', kindXZ: 'array_grid_x', selected: true, label: 'X', accent: '#7dd3fc'
                });
                this._drawHandleWithElevationArrow(ctx, cam, cssW, cssH, R, pivot, 0, 0, halfZ, {
                    idXZ: 'arr_gz', kindXZ: 'array_grid_z', selected: true, label: 'Z', accent: '#7dd3fc'
                });
            }
            else if (mode === 'hex' || mode === 'radial')
            {
                const rad = mode === 'hex'
                    ? Math.max(0.5, Math.round(g.hexRings ?? 2) * (g.cellSpacing ?? 1.02))
                    : Math.max(0.5, g.ringRadius ?? 3.8);
                ctx.save();
                ctx.setLineDash([5, 4]);
                ctx.strokeStyle = '#7dd3fc';
                ctx.lineWidth = 1.8;
                ctx.beginPath();
                let started = false;
                const steps = mode === 'hex' ? 6 : 40;
                for (let s = 0; s <= steps; s++)
                {
                    const a = (s / steps) * Math.PI * 2;
                    const p = projLocal(Math.sin(a) * rad, 0, Math.cos(a) * rad);
                    if (!p) { started = false; continue; }
                    if (!started) { ctx.moveTo(p.sx, p.sy); started = true; }
                    else ctx.lineTo(p.sx, p.sy);
                }
                ctx.stroke();
                ctx.restore();

                this._drawHandleWithElevationArrow(ctx, cam, cssW, cssH, R, pivot, rad, 0, 0, {
                    idXZ: 'arr_rad',
                    kindXZ: mode === 'hex' ? 'array_hex_spacing' : 'array_ring_radius',
                    selected: true, label: 'R', accent: '#7dd3fc'
                });
            }
            return;
        }

        // 3. INTERACTIVE 3D SPLATTER & SCATTER FIELD HANDLES
        if (g.type === 'splatter')
        {
            const rad = Math.max(0.5, g.outerRadius ?? 3.8);
            const isFan = g.splatterMode === 'talus_fan';
            const az = (g.fanAzimuthDeg ?? 0) * DEG2RAD;

            ctx.save();
            ctx.setLineDash([5, 4]);
            ctx.strokeStyle = '#f0b67f';
            ctx.lineWidth = 1.8;
            ctx.beginPath();
            if (isFan)
            {
                const halfSp = ((g.fanSpreadDeg ?? 110) * 0.5) * DEG2RAD;
                const c0 = projLocal(0, 0, 0);
                if (c0) ctx.moveTo(c0.sx, c0.sy);
                for (let s = 0; s <= 24; s++)
                {
                    const a = az - halfSp + (s / 24) * (halfSp * 2);
                    const p = projLocal(Math.sin(a) * rad, 0, Math.cos(a) * rad);
                    if (p) ctx.lineTo(p.sx, p.sy);
                }
                if (c0) ctx.lineTo(c0.sx, c0.sy);
            }
            else
            {
                let started = false;
                for (let s = 0; s <= 40; s++)
                {
                    const a = (s / 40) * Math.PI * 2;
                    const p = projLocal(Math.sin(a) * rad, 0, Math.cos(a) * rad);
                    if (!p) { started = false; continue; }
                    if (!started) { ctx.moveTo(p.sx, p.sy); started = true; }
                    else ctx.lineTo(p.sx, p.sy);
                }
            }
            ctx.stroke();
            ctx.restore();

            const hx = isFan ? Math.sin(az) * rad : rad;
            const hz = isFan ? Math.cos(az) * rad : 0;
            this._drawHandleWithElevationArrow(ctx, cam, cssW, cssH, R, pivot, hx, 0, hz, {
                idXZ: 'splat_r', kindXZ: 'splatter_radius', selected: true, label: 'R', accent: '#f0b67f'
            });
            return;
        }

        if (g.type === 'scatter')
        {
            const hw = Math.max(0.5, (g.scatterWidth ?? 6.8) * 0.5);
            const hl = Math.max(0.5, (g.scatterLength ?? 6.2) * 0.5);
            const corners = [
                projLocal(-hw, 0, -hl),
                projLocal( hw, 0, -hl),
                projLocal( hw, 0,  hl),
                projLocal(-hw, 0,  hl)
            ];
            if (corners.every(Boolean))
            {
                ctx.save();
                ctx.setLineDash([5, 4]);
                ctx.strokeStyle = '#c8d99b';
                ctx.lineWidth = 1.8;
                ctx.beginPath();
                ctx.moveTo(corners[0].sx, corners[0].sy);
                for (let i = 1; i < 4; i++) ctx.lineTo(corners[i].sx, corners[i].sy);
                ctx.closePath();
                ctx.stroke();
                ctx.restore();
            }
            this._drawHandleWithElevationArrow(ctx, cam, cssW, cssH, R, pivot, hw * lSx, 0, 0, {
                idXZ: 'scat_w', kindXZ: 'scatter_width', selected: true, label: 'W', accent: '#c8d99b'
            });
            this._drawHandleWithElevationArrow(ctx, cam, cssW, cssH, R, pivot, 0, 0, hl * lSz, {
                idXZ: 'scat_l', kindXZ: 'scatter_length', selected: true, label: 'L', accent: '#c8d99b'
            });
            return;
        }

        // 4. INTERACTIVE 3D CLOUD / FLOATING SATELLITES VOLUMETRIC GIZMO
        if (g.type === 'cloud')
        {
            const cx = g.centerX ?? 0.0;
            const cy = g.centerY ?? 3.8;
            const cz = g.centerZ ?? 0.0;
            const rad = Math.max(0.4, g.radiusXZ ?? 4.8);
            const sprY = Math.max(0.15, g.spreadY ?? 2.1);
            const innerClear = clamp(g.innerClearance ?? 0.42, 0.0, 0.92);
            const tiltRad = (g.orbitTiltDeg ?? 14) * DEG2RAD;
            const cosT = Math.cos(tiltRad), sinT = Math.sin(tiltRad);

            const drawTiltedRing = (ringR, strokeCol, dash) =>
            {
                ctx.save();
                ctx.setLineDash(dash);
                ctx.strokeStyle = strokeCol;
                ctx.lineWidth = 1.75;
                ctx.beginPath();
                let started = false;
                for (let s = 0; s <= 48; s++)
                {
                    const a = (s / 48) * Math.PI * 2.0;
                    const xOrb = Math.cos(a) * ringR;
                    const zOrb = Math.sin(a) * ringR;
                    const ox = xOrb * cosT;
                    const oy = xOrb * sinT;
                    const p = projLocal(cx + ox, cy + oy, cz + zOrb);
                    if (!p) { started = false; continue; }
                    if (!started) { ctx.moveTo(p.sx, p.sy); started = true; }
                    else ctx.lineTo(p.sx, p.sy);
                }
                ctx.stroke();
                ctx.restore();
            };

            drawTiltedRing(rad, '#7dd3fc', [6, 4]);
            if (innerClear > 0.08)
            {
                drawTiltedRing(rad * innerClear, 'rgba(125, 211, 252, 0.34)', [3, 4]);
            }

            // Vertical spread envelope line (cy - sprY -> cy + sprY)
            const pBot = projLocal(cx, cy - sprY, cz);
            const pTop = projLocal(cx, cy + sprY, cz);
            if (pBot && pTop)
            {
                ctx.save();
                ctx.setLineDash([4, 4]);
                ctx.strokeStyle = 'rgba(139, 233, 253, 0.45)';
                ctx.lineWidth = 1.4;
                ctx.beginPath();
                ctx.moveTo(pBot.sx, pBot.sy);
                ctx.lineTo(pTop.sx, pTop.sy);
                ctx.stroke();
                ctx.restore();
            }

            // Center XZ + Y altitude handle ('C')
            this._drawHandleWithElevationArrow(ctx, cam, cssW, cssH, R, pivot, cx * lSx, cy * lSy, cz * lSz, {
                idXZ: 'cld_c_xz', idY: 'cld_c_y',
                kindXZ: 'cloud_center_xz', kindY: 'cloud_center_y',
                selected: true, label: 'C', accent: '#7dd3fc'
            });

            // Outer Orbital Radius handle ('R')
            this._drawHandleWithElevationArrow(ctx, cam, cssW, cssH, R, pivot, (cx + rad * cosT) * lSx, (cy + rad * sinT) * lSy, cz * lSz, {
                idXZ: 'cld_r_xz',
                kindXZ: 'cloud_radius_xz',
                selected: true, label: 'R', accent: '#38bdf8'
            });

            // Upper Spread Y handle ('H')
            this._drawHandleWithElevationArrow(ctx, cam, cssW, cssH, R, pivot, cx * lSx, (cy + sprY) * lSy, cz * lSz, {
                idXZ: 'cld_h_base', idY: 'cld_h_y',
                kindXZ: 'cloud_center_xz', kindY: 'cloud_spread_y',
                selected: false, label: 'H', accent: '#a5f3fc'
            });
        }
    }

    flashParticles(durationMs = 1400)
    {
        const now = typeof performance !== 'undefined' ? performance.now() : Date.now();
        this._particleFlashUntil = now + durationMs;
    }

    _renderLiveParticles3D(vp, camPos)
    {
        const gl = this.gl;
        const sim = this.simulatorRef;
        if (!gl || !this.particleProg || !sim) return;

        const now = typeof performance !== 'undefined' ? performance.now() : Date.now();
        const flashActive = Boolean(this._particleFlashUntil && now < this._particleFlashUntil);
        const mode = sim.simPlaybackMode || 'solo';
        const solo = sim.simSoloProcess || 'hydraulic';

        const rainActiveContext = Boolean(
            sim.previewRainCurtain ||
            ((sim.liveSimRunning || sim.rainStepCount > 0 || sim.alwaysShowParticles || flashActive) &&
                (mode === 'all' ? Boolean(sim.simAvailable?.hydraulic || sim.rainStepCount > 0) : solo === 'hydraulic'))
        );
        const windActiveContext = Boolean(
            (sim.liveSimRunning || sim.alwaysShowParticles || flashActive) &&
            (mode === 'all' ? Boolean(sim.simAvailable?.wind) : solo === 'wind')
        );

        const wantRain = sim.showRainParticles !== false && this.rainParticleInstanceCount > 0 && rainActiveContext;
        const wantWind = sim.showParticles !== false && this.particleInstanceCount > 0 && windActiveContext;
        if (!wantRain && !wantWind) return;

        const span = Math.max(
            2.0,
            this.volMax[0] - this.volMin[0],
            this.volMax[1] - this.volMin[1],
            this.volMax[2] - this.volMin[2]
        );
        const radius = Math.max(0.015, Math.min(0.042, span * 0.0023));

        gl.enable(gl.DEPTH_TEST);
        gl.depthFunc(gl.LEQUAL);
        gl.depthMask(false);
        gl.enable(gl.BLEND);
        gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);

        gl.useProgram(this.particleProg);
        gl.uniformMatrix4fv(gl.getUniformLocation(this.particleProg, 'uViewProj'), false, vp);
        gl.uniform3fv(gl.getUniformLocation(this.particleProg, 'uCamPos'), camPos);
        gl.uniform1f(gl.getUniformLocation(this.particleProg, 'uParticleRadius'), radius);

        if (wantRain && this.rainParticleVao)
        {
            gl.uniform1i(gl.getUniformLocation(this.particleProg, 'uParticleSpecies'), 0);
            gl.bindVertexArray(this.rainParticleVao);
            gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, this.rainParticleInstanceCount);
            gl.bindVertexArray(null);
        }
        if (wantWind && this.particleVao)
        {
            gl.uniform1i(gl.getUniformLocation(this.particleProg, 'uParticleSpecies'), 2);
            gl.bindVertexArray(this.particleVao);
            gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, this.particleInstanceCount);
            gl.bindVertexArray(null);
        }

        gl.disable(gl.BLEND);
        gl.depthMask(true);
        gl.depthFunc(gl.LESS);
    }

    render()
    {
        const gl = this.gl;
        if (!gl || !this.compiledStack) return;

        const dpr = Math.min(window.devicePixelRatio || 1, 2);
        const w = Math.max(1, Math.floor(this.canvas.clientWidth * dpr));
        const h = Math.max(1, Math.floor(this.canvas.clientHeight * dpr));
        if (this.canvas.width !== w || this.canvas.height !== h)
        {
            this.canvas.width = w;
            this.canvas.height = h;
        }

        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.viewport(0, 0, w, h);

        const cam = this._computeCameraBasis();
        const { camPos, fwd, right, up } = cam;
        const vp = this._buildViewProjMatrix(camPos, fwd, right, up, w / h);
        const sunDir = this.compiledStack.sunDir || [0.5, 0.7, 0.5];
        const wAzRad = ((this.windDebugConfig?.azimuthDeg ?? 35) * Math.PI) / 180;
        const wDbgX = Math.cos(wAzRad);
        const wDbgZ = Math.sin(wAzRad);
        const simRef = this.simulatorRef;
        const isHydraulicActive = Boolean(
            simRef && (
                (simRef.simPlaybackMode === 'all' && simRef.simAvailable?.hydraulic) ||
                (simRef.simPlaybackMode !== 'all' && simRef.simSoloProcess === 'hydraulic' && (simRef.rainStepCount > 0 || simRef.simAvailable?.hydraulic))
            )
        );

        if (this.renderMode === 'qef-mesh' && this.meshIndexCount > 0)
        {
            gl.clearColor(0.068, 0.074, 0.086, 1.0);
            gl.depthMask(true);
            gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
            gl.enable(gl.DEPTH_TEST);
            gl.depthFunc(gl.LESS);

            gl.useProgram(this.meshProg);
            gl.activeTexture(gl.TEXTURE2);
            gl.bindTexture(gl.TEXTURE_3D, this.simVolTex);
            gl.uniform1i(gl.getUniformLocation(this.meshProg, 'uSimVol'), 2);
            gl.uniform1i(gl.getUniformLocation(this.meshProg, 'uHasSimVol'), this.hasSimVolume ? 1 : 0);
            gl.uniform1i(gl.getUniformLocation(this.meshProg, 'uHasSimChanges'), this.hasSimChanges ? 1 : 0);
            gl.uniform1i(gl.getUniformLocation(this.meshProg, 'uSimHydraulicMode'), isHydraulicActive ? 1 : 0);
            gl.uniform3fv(gl.getUniformLocation(this.meshProg, 'uSimMin'), this.simVolMin);
            gl.uniform3fv(gl.getUniformLocation(this.meshProg, 'uSimMax'), this.simVolMax);
            gl.uniform3fv(gl.getUniformLocation(this.meshProg, 'uSimDims'), this.simVolDims);
            gl.uniform1f(gl.getUniformLocation(this.meshProg, 'uSimVoxelSize'), this.simVoxelSize);
            gl.uniform2f(gl.getUniformLocation(this.meshProg, 'uWindDebugDir'), wDbgX, wDbgZ);
            gl.uniformMatrix4fv(gl.getUniformLocation(this.meshProg, 'uViewProj'), false, vp);
            gl.uniform3fv(gl.getUniformLocation(this.meshProg, 'uCamPos'), camPos);
            gl.uniform3fv(gl.getUniformLocation(this.meshProg, 'uSunDir'), sunDir);
            gl.uniform1f(gl.getUniformLocation(this.meshProg, 'uExposure'), this.exposure);
            gl.uniform1i(gl.getUniformLocation(this.meshProg, 'uLens'), this.lens);
            gl.uniform1i(gl.getUniformLocation(this.meshProg, 'uWirePass'), 0);

            gl.bindVertexArray(this.meshVao);
            gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.iboTris);
            gl.drawElements(gl.TRIANGLES, this.meshIndexCount, gl.UNSIGNED_INT, 0);

            if (this.showWireframe && this.wireIndexCount > 0)
            {
                gl.enable(gl.BLEND);
                gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
                gl.uniform1i(gl.getUniformLocation(this.meshProg, 'uWirePass'), 1);
                gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.iboWire);
                gl.drawElements(gl.LINES, this.wireIndexCount, gl.UNSIGNED_INT, 0);
                gl.disable(gl.BLEND);
            }
            gl.bindVertexArray(null);

            this._renderLiveParticles3D(vp, camPos);

            if (this.showBooleanGhosts && this.hasBooleanLayers && this.boolOverlayProg)
            {
                gl.disable(gl.DEPTH_TEST);
                gl.enable(gl.BLEND);
                gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
                gl.useProgram(this.boolOverlayProg);
                gl.activeTexture(gl.TEXTURE0);
                gl.bindTexture(gl.TEXTURE_3D, this.boolVolTex);
                gl.uniform1i(gl.getUniformLocation(this.boolOverlayProg, 'uBoolVol'), 0);
                gl.uniform3fv(gl.getUniformLocation(this.boolOverlayProg, 'uVolMin'), this.volMin);
                gl.uniform3fv(gl.getUniformLocation(this.boolOverlayProg, 'uVolMax'), this.volMax);
                gl.uniform3fv(gl.getUniformLocation(this.boolOverlayProg, 'uCamPos'), camPos);
                gl.uniform3fv(gl.getUniformLocation(this.boolOverlayProg, 'uCamFwd'), fwd);
                gl.uniform3fv(gl.getUniformLocation(this.boolOverlayProg, 'uCamRight'), right);
                gl.uniform3fv(gl.getUniformLocation(this.boolOverlayProg, 'uCamUp'), up);
                gl.uniform2f(gl.getUniformLocation(this.boolOverlayProg, 'uResolution'), w, h);
                gl.uniform3fv(gl.getUniformLocation(this.boolOverlayProg, 'uSunDir'), sunDir);
                gl.bindVertexArray(this.emptyVao);
                gl.drawArrays(gl.TRIANGLES, 0, 3);
                gl.bindVertexArray(null);
                gl.disable(gl.BLEND);
            }
        }
        else
        {
            gl.depthMask(true);
            gl.clear(gl.DEPTH_BUFFER_BIT);
            gl.enable(gl.DEPTH_TEST);
            gl.depthFunc(gl.ALWAYS);

            gl.useProgram(this.rayProg);
            gl.activeTexture(gl.TEXTURE0);
            gl.bindTexture(gl.TEXTURE_3D, this.sdfVolTex);
            gl.uniform1i(gl.getUniformLocation(this.rayProg, 'uSdfVol'), 0);
            gl.activeTexture(gl.TEXTURE1);
            gl.bindTexture(gl.TEXTURE_3D, this.boolVolTex);
            gl.uniform1i(gl.getUniformLocation(this.rayProg, 'uBoolVol'), 1);
            gl.activeTexture(gl.TEXTURE2);
            gl.bindTexture(gl.TEXTURE_3D, this.simVolTex);
            gl.uniform1i(gl.getUniformLocation(this.rayProg, 'uSimVol'), 2);
            gl.uniform1i(gl.getUniformLocation(this.rayProg, 'uHasSimVol'), this.hasSimVolume ? 1 : 0);
            gl.uniform1i(gl.getUniformLocation(this.rayProg, 'uHasSimChanges'), this.hasSimChanges ? 1 : 0);
            gl.uniform1i(gl.getUniformLocation(this.rayProg, 'uSimHydraulicMode'), isHydraulicActive ? 1 : 0);
            gl.uniform3fv(gl.getUniformLocation(this.rayProg, 'uSimMin'), this.simVolMin);
            gl.uniform3fv(gl.getUniformLocation(this.rayProg, 'uSimMax'), this.simVolMax);
            gl.uniform3fv(gl.getUniformLocation(this.rayProg, 'uSimDims'), this.simVolDims);
            gl.uniform1f(gl.getUniformLocation(this.rayProg, 'uSimVoxelSize'), this.simVoxelSize);
            gl.uniform2f(gl.getUniformLocation(this.rayProg, 'uWindDebugDir'), wDbgX, wDbgZ);
            gl.uniform1i(gl.getUniformLocation(this.rayProg, 'uShowBoolGhosts'), (this.showBooleanGhosts && this.hasBooleanLayers) ? 1 : 0);
            gl.uniform3fv(gl.getUniformLocation(this.rayProg, 'uVolMin'), this.volMin);
            gl.uniform3fv(gl.getUniformLocation(this.rayProg, 'uVolMax'), this.volMax);
            gl.uniform3fv(gl.getUniformLocation(this.rayProg, 'uCamPos'), camPos);
            gl.uniform3fv(gl.getUniformLocation(this.rayProg, 'uCamFwd'), fwd);
            gl.uniform3fv(gl.getUniformLocation(this.rayProg, 'uCamRight'), right);
            gl.uniform3fv(gl.getUniformLocation(this.rayProg, 'uCamUp'), up);
            gl.uniformMatrix4fv(gl.getUniformLocation(this.rayProg, 'uViewProj'), false, vp);
            gl.uniform2f(gl.getUniformLocation(this.rayProg, 'uResolution'), w, h);
            gl.uniform3fv(gl.getUniformLocation(this.rayProg, 'uSunDir'), sunDir);
            gl.uniform1f(gl.getUniformLocation(this.rayProg, 'uExposure'), this.exposure);
            gl.uniform1i(gl.getUniformLocation(this.rayProg, 'uLens'), this.lens);

            gl.bindVertexArray(this.emptyVao);
            gl.drawArrays(gl.TRIANGLES, 0, 3);
            gl.bindVertexArray(null);
            gl.depthFunc(gl.LESS);

            this._renderLiveParticles3D(vp, camPos);
        }

        this._renderGizmoOverlay(cam);
    }
}

