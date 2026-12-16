// =============================================================================
// RockSdfWindErosion.js — True 3D Particle-Driven Pure-SDF Wind Erosion &
// Saltation Solver for RockFormation 2.0
//
// Modeled directly on eosclient0001-rgb/Frontier@5079e133744eef7bb3a8bd22cab148d1fc4e3325:
//   - `src/geology/sdf-erosion-suite.js` (`createSdfProcessTool`, `erodeSdfWithWind`:
//     normalized `(1 - u^2)^2 / wSum` sub-voxel incision brush, ZERO blanket
//     Laplacian smoothing so particles incise sharp flutes/slots instead of
//     shrinking/melting the rock!)
//   - `src/erosion/erosion-shaders.js` (`evalRockHardness3D` + live 3D particle
//     saltation & rendering state)
// =============================================================================

import { createRng, fbm3D } from './Core/SpatialNoise3D.js';
import { effectiveWindAzimuthAtStep } from './WindRegime.js';

// `BRUSH_R = 1.72` (> sqrt(1^2 + 0.5^2 + 0.5^2) = 1.225, matching 5079e133's `1.64`+)
// so surface-projected saltation grains cleanly cross voxel shells and incise multi-voxel
// horizontal bedding slots, overhangs, and windward flutes without freezing at 1 voxel!
const BRUSH_R = 1.72;

function clamp(v, lo, hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

function smoothstep(e0, e1, x)
{
    const span = e1 - e0;
    if (Math.abs(span) < 1e-6) return x >= e0 ? 1 : 0;
    const t = clamp((x - e0) / span, 0, 1);
    return t * t * (3 - 2 * t);
}

function scalarField3D(x, y, z, opts = {})
{
    const invScale = 1.0 / Math.max(1e-4, opts.scale ?? 1.0);
    return clamp(
        fbm3D(x * invScale, y * invScale, z * invScale, opts.octaves ?? 2, opts.seed ?? 1337) * 1.35,
        -1.0,
        1.0
    );
}

function resolveGridShape(sdf)
{
    const gx = sdf.gx ?? sdf.nx;
    const gy = sdf.gy ?? sdf.ny;
    const gz = sdf.gz ?? sdf.nz;
    const cnx = sdf.cnx ?? (gx - 1);
    const cny = sdf.cny ?? (gy - 1);
    const cnz = sdf.cnz ?? (gz - 1);
    const h = sdf.voxelSize;
    return { gx, gy, gz, cnx, cny, cnz, h };
}

export function resolveGridBounds(sdf)
{
    if (sdf.bounds && Number.isFinite(sdf.bounds.minX))
    {
        return sdf.bounds;
    }
    const { gx, gy, gz, h } = resolveGridShape(sdf);
    const minX = Number.isFinite(sdf.originX) ? sdf.originX : 0;
    const minY = Number.isFinite(sdf.originY) ? sdf.originY : 0;
    const minZ = Number.isFinite(sdf.originZ) ? sdf.originZ : 0;
    const bounds = {
        minX,
        minY,
        minZ,
        maxX: minX + (gx - 1) * h,
        maxY: minY + (gy - 1) * h,
        maxZ: minZ + (gz - 1) * h
    };
    sdf.bounds = bounds;
    return bounds;
}

export function sanitizeSparseSdfNaNs(sdf, _evalFallback = null)
{
    if (!sdf || !sdf.values) return sdf;
    const { gx, gy, gz, h } = resolveGridShape(sdf);
    resolveGridBounds(sdf);
    const vals = sdf.values;
    const gxy = gx * gy;
    const farDist = Math.max(h * 6.5, 1.0);

    // Propagate signed distance outward & inward from the evaluated narrow-band shell in O(N)
    // (forward + backward sweeps keep deep rock interiors < 0 `-farDist` and outer air > 0 `+farDist` in < 8 ms!)
    for (let z = 0; z < gz; z++)
    {
        for (let y = 0; y < gy; y++)
        {
            let idx = gx * (y + gy * z);
            for (let x = 0; x < gx; x++, idx++)
            {
                if (!Number.isNaN(vals[idx])) continue;
                let ref = NaN;
                if (x > 0 && !Number.isNaN(vals[idx - 1])) ref = vals[idx - 1];
                else if (y > 0 && !Number.isNaN(vals[idx - gx])) ref = vals[idx - gx];
                else if (z > 0 && !Number.isNaN(vals[idx - gxy])) ref = vals[idx - gxy];
                if (!Number.isNaN(ref))
                {
                    vals[idx] = ref < 0 ? Math.max(-farDist, ref - h) : Math.min(farDist, ref + h);
                }
            }
        }
    }
    for (let z = gz - 1; z >= 0; z--)
    {
        for (let y = gy - 1; y >= 0; y--)
        {
            let idx = (gx - 1) + gx * (y + gy * z);
            for (let x = gx - 1; x >= 0; x--, idx--)
            {
                if (!Number.isNaN(vals[idx])) continue;
                let ref = NaN;
                if (x + 1 < gx && !Number.isNaN(vals[idx + 1])) ref = vals[idx + 1];
                else if (y + 1 < gy && !Number.isNaN(vals[idx + gx])) ref = vals[idx + gx];
                else if (z + 1 < gz && !Number.isNaN(vals[idx + gxy])) ref = vals[idx + gxy];
                vals[idx] = !Number.isNaN(ref)
                    ? (ref < 0 ? Math.max(-farDist, ref - h) : Math.min(farDist, ref + h))
                    : farDist;
            }
        }
    }
    return sdf;
}

function activateBricksAroundNode(sdf, ix, iy, iz)
{
    if (!sdf.activeBricks || !sdf.brickSize) return;
    const bs = sdf.brickSize;
    const bnx = sdf.bnx;
    const bny = sdf.bny;
    const bnz = sdf.bnz;
    const bx0 = Math.max(0, Math.floor((ix - 1) / bs));
    const bx1 = Math.min(bnx - 1, Math.floor(ix / bs));
    const by0 = Math.max(0, Math.floor((iy - 1) / bs));
    const by1 = Math.min(bny - 1, Math.floor(iy / bs));
    const bz0 = Math.max(0, Math.floor((iz - 1) / bs));
    const bz1 = Math.min(bnz - 1, Math.floor(iz / bs));

    const bricks = sdf.activeBricks;
    for (let bz = bz0; bz <= bz1; bz++)
    {
        for (let by = by0; by <= by1; by++)
        {
            for (let bx = bx0; bx <= bx1; bx++)
            {
                const bIdx = bx + bnx * (by + bny * bz);
                if (bricks[bIdx] === 0)
                {
                    bricks[bIdx] = 1;
                    if (typeof sdf.activeBrickCount === 'number') sdf.activeBrickCount++;
                }
            }
        }
    }
}

// =============================================================================
// 1. Realistic Non-Uniform 3D Geological Bedrock Hardness & Lithology Presets
// =============================================================================

export const ROCK_HARDNESS_MODES = Object.freeze([
    Object.freeze({
        code: 0,
        id: 'sedimentary_hetero',
        label: 'Heterogeneous Sedimentary (Varied Beds & Lenses)'
    }),
    Object.freeze({
        code: 1,
        id: 'noisy_heterolithic',
        label: 'Noisy Patchy Rock (3D Volcanic Breccia / Tuff)'
    }),
    Object.freeze({
        code: 2,
        id: 'concretionary_nodular',
        label: 'Concretionary Sandstone (Hard Ironstone Knots)'
    }),
    Object.freeze({
        code: 3,
        id: 'cross_bedded_eolian',
        label: 'Cross-Bedded Aeolian (Sweeping Dune Foresets)'
    }),
    Object.freeze({
        code: 4,
        id: 'fractured_crystalline',
        label: 'Jointed Granite / Veined Gneiss (3D Clefts)'
    }),
    Object.freeze({
        code: 5,
        id: 'lenticular_caprock',
        label: 'Caprock & Lenticular Badlands (Hoodoo Mudstone)'
    })
]);

const HARDNESS_MODE_ALIASES = new Map([
    ['0', 0], ['sedimentary', 0], ['sedimentary-hetero', 0], ['sedimentary_hetero', 0], ['strata', 0], ['bedded', 0],
    ['1', 1], ['noisy', 1], ['noisy-heterolithic', 1], ['noisy_heterolithic', 1], ['patchy', 1], ['breccia', 1], ['tuff', 1],
    ['2', 2], ['concretionary', 2], ['concretionary-nodular', 2], ['concretionary_nodular', 2], ['nodular', 2], ['knots', 2],
    ['3', 3], ['cross-bedded', 3], ['cross_bedded', 3], ['cross-bedded-eolian', 3], ['cross_bedded_eolian', 3], ['eolian', 3],
    ['4', 4], ['crystalline', 4], ['fractured-crystalline', 4], ['fractured_crystalline', 4], ['granite', 4], ['gneiss', 4],
    ['5', 5], ['lenticular', 5], ['lenticular-caprock', 5], ['lenticular_caprock', 5], ['badlands', 5], ['hoodoo', 5]
]);

export function rockHardnessModeCode(value, fallback = 0)
{
    if (typeof value === 'number' && Number.isFinite(value))
    {
        return clamp(Math.round(value), 0, 5);
    }
    const key = String(value ?? '').trim().toLowerCase();
    if (HARDNESS_MODE_ALIASES.has(key)) return HARDNESS_MODE_ALIASES.get(key);
    return clamp(Math.round(Number(fallback) || 0), 0, 5);
}

export function normalizeRockHardnessMode(value, fallback = 'sedimentary_hetero')
{
    const code = rockHardnessModeCode(value, rockHardnessModeCode(fallback, 0));
    return ROCK_HARDNESS_MODES[code]?.id || 'sedimentary_hetero';
}

function hash01(ix, salt = 0)
{
    let h = Math.imul((ix | 0) ^ (salt | 0), 0x27d4eb2d);
    h = (h ^ (h >>> 15)) >>> 0;
    h = Math.imul(h, 0x85ebca6b) >>> 0;
    h = (h ^ (h >>> 13)) >>> 0;
    return (h & 0xffffff) / 0x1000000;
}

function hash3(ix, iy, iz, salt = 0)
{
    let h = (Math.imul(ix | 0, 374761393) ^ Math.imul(iy | 0, 668265263) ^ Math.imul(iz | 0, 2147483647) ^ Math.imul(salt | 0, 1597334677)) | 0;
    h = Math.imul(h ^ (h >>> 13), 1274126177);
    return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
}

/**
 * Evaluates a 3D jittered Voronoi concretion / hard-nodule field in `[0 .. 1]`,
 * returning high competency (`-> 1`) inside randomly sized & randomly placed
 * ironstone/calcite concretions and `0` in surrounding friable host rock.
 */
function evalConcretionField3D(wx, wy, wz, cellSize, density, seed, minRad = 0.28, maxRad = 0.46)
{
    const invC = 1.0 / Math.max(0.45, cellSize);
    const gx = wx * invC, gy = wy * invC, gz = wz * invC;
    const bx = Math.floor(gx), by = Math.floor(gy), bz = Math.floor(gz);
    let bestVal = 0.0;

    for (let dz = -1; dz <= 1; dz++)
    {
        const cz = bz + dz;
        for (let dy = -1; dy <= 1; dy++)
        {
            const cy = by + dy;
            for (let dx = -1; dx <= 1; dx++)
            {
                const cx = bx + dx;
                const appear = hash3(cx, cy, cz, seed + 17);
                if (appear > density) continue;

                const jx = cx + 0.18 + 0.64 * hash3(cx, cy, cz, seed + 53);
                const jy = cy + 0.18 + 0.64 * hash3(cx, cy, cz, seed + 97);
                const jz = cz + 0.18 + 0.64 * hash3(cx, cy, cz, seed + 149);
                const rad = minRad + (maxRad - minRad) * hash3(cx, cy, cz, seed + 211);
                const anisoY = 0.78 + 0.48 * hash3(cx, cy, cz, seed + 277);

                const ox = gx - jx;
                const oy = (gy - jy) * anisoY;
                const oz = gz - jz;
                const dist = Math.sqrt(ox * ox + oy * oy + oz * oz);
                if (dist < rad)
                {
                    const core = 1.0 - smoothstep(rad * 0.26, rad, dist);
                    if (core > bestVal) bestVal = core;
                }
            }
        }
    }
    return bestVal;
}

export function evalRockHardness3D(wx, wy, wz, options = {})
{
    const seed = (options.seed ?? 1337) | 0;
    const mode = rockHardnessModeCode(options.rockHardnessType ?? options.hardnessMode ?? 0, 0);
    const baseH = clamp(options.rockHardness ?? 0.44, 0.04, 0.98);
    const strataStr = clamp(options.strataStrength ?? options.cleavageStrength ?? 0.90, 0.0, 1.0);
    const strataFreq = clamp(options.strataFreq ?? 5.5, 1.0, 20.0);
    const caprockH = clamp(options.caprockHardness ?? 0.80, 0.0, 1.0);
    const faultWeak = clamp(options.jointDensity ?? 0.55, 0.0, 1.0);
    const variation = clamp(options.hardnessVariation ?? 0.74, 0.0, 1.0);
    const hScale = clamp(options.hardnessScale ?? 1.0, 0.25, 3.0);
    const voxelSize = Math.max(0.05, Number(options.voxelSize ?? 0.16));
    const nyquistCell = Math.max(1.65 * hScale, voxelSize * 8.5);

    const dipRad = ((options.dipDeg ?? 6) * Math.PI) / 180;
    const strikeRad = ((options.strikeDeg ?? 18) * Math.PI) / 180;
    const rawMinY = Number.isFinite(options.minY) ? options.minY : 0.0;
    const rawMaxY = Number.isFinite(options.maxY) ? options.maxY : 6.0;
    const rockMinY = Math.max(0.0, rawMinY);
    const reliefH = Math.max(2.2, (rawMaxY - rockMinY) * 0.78);

    const cs = Math.cos(strikeRad), ss = Math.sin(strikeRad);
    const td = Math.tan(clamp(dipRad, -1.22, 1.22));
    const uStrike = wx * cs + wz * ss;
    const acrossStrike = -wx * ss + wz * cs;

    // 3D domain-warp displacement so no geological feature ever looks mathematically planar or periodic
    const warpAmp = (0.18 + 0.52 * variation) * hScale;
    const dwX = fbm3D(wx * 0.34 / hScale + 11.7, wy * 0.38 / hScale - 4.3, wz * 0.34 / hScale + 23.1, 3, seed + 101) * warpAmp;
    const dwY = fbm3D(wx * 0.28 / hScale - 19.2, wy * 0.32 / hScale + 8.5, wz * 0.28 / hScale - 13.7, 3, seed + 137) * warpAmp;
    const dwZ = fbm3D(wx * 0.34 / hScale + 31.4, wy * 0.38 / hScale + 15.9, wz * 0.34 / hScale - 7.6, 3, seed + 173) * warpAmp;

    const qx = wx + dwX, qy = wy + dwY, qz = wz + dwZ;
    const stratY = (wy - rockMinY) + acrossStrike * td * 0.55 + dwY * (0.45 + 0.55 * variation);

    let structHard = 0.5;

    if (mode === 1)
    {
        // MODE 1: Noisy Patchy Heterolithic Rock / Volcanic Tuff Breccia ("noisy like rock")
        // Coherent 3D multi-scale FBM + Nyquist-safe rounded volcanic clasts & mineral cores
        // embedded in softer tuff matrix — zero periodic horizontal stripes and zero cubic stair-steps!
        const macroMass = fbm3D(qx * 0.28 / hScale, qy * 0.32 / hScale, qz * 0.28 / hScale, 3, seed + 811);
        const mesoPatch = fbm3D(qx * 0.52 / hScale + 7.1, qy * 0.56 / hScale - 3.4, qz * 0.52 / hScale + 12.9, 3, seed + 919);
        const clastBoss = evalConcretionField3D(qx, qy, qz, nyquistCell * 1.15, 0.52 * (0.45 + 0.55 * variation), seed + 1103, 0.30, 0.48);

        const rawPatch = clamp(
            0.50 +
            0.46 * macroMass +
            0.34 * mesoPatch * (0.40 + 0.60 * variation) +
            0.44 * clastBoss,
            0.0,
            1.0
        );
        structHard = smoothstep(0.18, 0.78, rawPatch);
    }
    else if (mode === 2)
    {
        // MODE 2: Concretionary / Nodular Sandstone (Goblin Valley / Moeraki Ironstone Knots)
        // Nyquist-safe rounded hard ironstone concretions (`4..7 voxels` across) protruding
        // cleanly out of softer cross-laminated host sandstone!
        const bigKnots = evalConcretionField3D(qx * 0.92, qy * 0.92, qz * 0.92, nyquistCell * 1.25, 0.68, seed + 1217, 0.30, 0.48);
        const medKnots = evalConcretionField3D(wx + dwX * 0.45, wy + dwY * 0.45, wz + dwZ * 0.45, nyquistCell * 0.85, 0.52 * (0.4 + 0.6 * variation), seed + 1321, 0.28, 0.44);
        const hostLaminae = 0.5 + 0.5 * Math.sin(((stratY / reliefH) * Math.min(strataFreq * 0.55, reliefH / (voxelSize * 5.0)) + dwX * 0.35) * Math.PI * 2.0);
        const hostNoise = fbm3D(qx * 0.45 / hScale, qy * 0.52 / hScale, qz * 0.45 / hScale, 3, seed + 1409);
        const host = clamp(0.14 + 0.18 * hostLaminae + 0.20 * hostNoise, 0.04, 0.48);
        const knotHard = Math.max(bigKnots, medKnots * 0.92);
        structHard = clamp(host + (0.95 - host) * smoothstep(0.06, 0.68, knotHard), 0.04, 0.98);
    }
    else if (mode === 3)
    {
        // MODE 3: Cross-Bedded Aeolian Dune Sandstone (Navajo / Wave Truncation Sets & Sweeping Foresets)
        // Nyquist-clamped foreset rib spacing (`>= 4.8 * voxelSize` per cycle) so diagonal dune ribs
        // sweep smoothly across arches and cliffs without staircase voxel aliasing!
        const maxSets = Math.max(1.8, Math.min(strataFreq * 0.38, reliefH / (voxelSize * 9.5)));
        const setWarp = fbm3D(uStrike * 0.12 / hScale, wy * 0.15 / hScale, acrossStrike * 0.12 / hScale, 2, seed + 1511) * (0.22 + 0.28 * variation);
        const setCoord = (stratY / reliefH) * maxSets + setWarp;
        const setId = Math.floor(setCoord);
        const setFrac = setCoord - setId;

        const azSet = strikeRad + (hash01(setId, seed + 1607) * 2.0 - 1.0) * (0.45 + 0.95 * variation);
        const dipSet = 0.30 + 0.26 * hash01(setId, seed + 1709); // 17..32 deg paleodune slipface
        const minRibWavelength = Math.max(0.88 * hScale, voxelSize * 5.2);
        const lamFreq = (0.88 + 0.34 * hash01(setId, seed + 1811)) / minRibWavelength;
        const alongSet = wx * Math.cos(azSet) + wz * Math.sin(azSet);
        const foresetCoord = alongSet * Math.sin(dipSet) + (wy - rockMinY) * Math.cos(dipSet) + dwX * 0.35;

        const lam = smoothstep(-0.42, 0.36, Math.sin(foresetCoord * lamFreq * Math.PI * 2.0) + 0.18 * fbm3D(qx * 0.45, qy * 0.45, qz * 0.45, 2, seed + 1901));
        const boundSurf = 1.0 - smoothstep(0.0, 0.14, Math.min(setFrac, 1.0 - setFrac));
        const cement = fbm3D(qx * 0.35 / hScale, qy * 0.35 / hScale, qz * 0.35 / hScale, 2, seed + 1999) * 0.20 * variation;
        structHard = clamp(0.07 + 0.80 * Math.max(lam, boundSurf * 0.92) + cement, 0.04, 0.98);
    }
    else if (mode === 4)
    {
        // MODE 4: Jointed Granite / Folded Veined Gneiss (Crystalline Pluton + Hard Quartz Dikes + Grus Clefts)
        const fold = fbm3D(qx * 0.42 / hScale, qy * 0.36 / hScale, qz * 0.42 / hScale, 3, seed + 2111);
        const gneissBand = smoothstep(-0.28, 0.18, Math.sin((stratY * 0.85 / hScale + fold * 2.4) * 2.2));
        // Crosscutting ultra-hard quartz/pegmatite dike plane
        const dikeCoord = (uStrike * 0.62 - acrossStrike * 0.48 + wy * 0.34) / (1.85 * hScale) + fold * 0.55;
        const dikeMask = 1.0 - smoothstep(0.0, 0.10, Math.abs(dikeCoord - Math.round(dikeCoord)));
        // Irregular 3D weathered grus pockets along joint intersections
        const grusPocket = smoothstep(0.18, 0.62, -fbm3D(qx * 0.68 / hScale - 9.4, qy * 0.68 / hScale + 4.1, qz * 0.68 / hScale + 14.2, 3, seed + 2213));
        structHard = clamp(0.58 + 0.30 * gneissBand + 0.38 * dikeMask - (0.52 + 0.30 * variation) * grusPocket, 0.05, 0.98);
    }
    else if (mode === 5)
    {
        // MODE 5: Caprock & Lenticular Badlands / Hoodoo Mudstone
        // Soft heterogeneous mudstone host interrupted by discontinuous hard channel-sandstone lenses & erratics!
        const lensCoordY = (stratY / reliefH) * strataFreq * 0.72 + dwY * 0.45;
        const lensBand = smoothstep(0.32, 0.68, Math.sin(lensCoordY * Math.PI * 2.0));
        const lateralPinch = smoothstep(-0.08, 0.38, fbm3D(uStrike * 0.32 / hScale, wy * 0.45 / hScale, acrossStrike * 0.32 / hScale, 3, seed + 2311));
        const erratics = evalConcretionField3D(qx, qy, qz, 1.55 * hScale, 0.45 * (0.4 + 0.6 * variation), seed + 2417);
        const mudNoise = fbm3D(qx * 0.95 / hScale, qy * 1.15 / hScale, qz * 0.95 / hScale, 2, seed + 2503) * 0.14;
        const hardLens = Math.max(lensBand * lateralPinch, erratics * 0.95);
        structHard = clamp(0.07 + mudNoise + 0.86 * hardLens, 0.04, 0.98);
    }
    else
    {
        // MODE 0 (Default): Realistic Heterogeneous Sedimentary Stratigraphy!
        // Non-uniform bed thicknesses (thick massive cliff benches + thin shale partings),
        // graded fining/coarsening cycles, 3D lenticular lateral pinch-outs, and diagenetic cementation!
        const thickStretch = fbm3D(
            uStrike * 0.06 / hScale,
            (wy - rockMinY) * 0.38 / hScale,
            acrossStrike * 0.06 / hScale,
            3,
            seed + 211
        ) * (0.42 + 0.82 * variation);

        const uBed = (stratY / reliefH) * (strataFreq * 0.74) + thickStretch;
        const bedId = Math.floor(uBed);
        const fBed = uBed - bedId;

        // Per-bed random shale-to-sandstone duty ratio & competency (`hash01` -> every bed is distinct!)
        const bedSeedDuty = hash01(bedId, seed + 307);
        const bedSeedComp = hash01(bedId, seed + 409);
        const bedSeedStyle = hash01(bedId, seed + 523);

        // 3D lateral lenticular pinch-out: soft shale beds thicken into alcoves in some spans and
        // pinch out into solid channel sandstone laterally!
        const lensField = fbm3D(
            uStrike * 0.28 / hScale + 5.7,
            wy * 0.52 / hScale - 2.3,
            acrossStrike * 0.28 / hScale + 11.4,
            3,
            seed + 613
        );
        const softDuty = clamp(
            0.20 + 0.42 * bedSeedDuty * (0.35 + 0.65 * variation) + 0.28 * lensField * variation,
            0.08,
            0.74
        );

        // Realistic intra-bed sedimentation profile: sharp erosional scour base + graded/cross-laminated top
        const sharpLedge = smoothstep(softDuty - 0.07, softDuty + 0.06, fBed);
        const gradedTrend = bedSeedStyle > 0.5
            ? (1.0 - 0.28 * variation * fBed) // fining-upward fluvial cycle
            : (0.76 + 0.24 * fBed);           // coarsening-upward shoreface cycle
        const subLaminae = 0.5 + 0.5 * Math.sin((fBed * (2.0 + 3.0 * bedSeedComp) + dwX * 0.5) * Math.PI * 2.0);

        // 3D patchy calcite/iron-oxide cementation & concretionary nodules inside beds
        const cementPatch = fbm3D(qx * 0.72 / hScale, qy * 0.90 / hScale, qz * 0.72 / hScale, 3, seed + 719);
        const nodules = variation > 0.15
            ? evalConcretionField3D(qx, qy, qz, 1.35 * hScale, 0.34 * variation, seed + 787)
            : 0.0;

        const ledgeComp = 0.64 + 0.32 * bedSeedComp;
        const seamComp = 0.04 + 0.16 * hash01(bedId, seed + 859) * (1.0 - 0.5 * variation);
        const rawBed = seamComp + (ledgeComp * gradedTrend - seamComp) * (0.86 * sharpLedge + 0.14 * subLaminae);
        structHard = clamp(
            rawBed + cementPatch * 0.24 * variation + nodules * 0.35 * variation,
            0.04,
            0.98
        );
    }

    const lowBand = baseH * 0.14 + 0.03;
    const highBand = Math.min(0.98, baseH * 0.45 + 0.55);
    const beddedH = lowBand + (highBand - lowBand) * structHard;
    let hard = baseH * (1.0 - strataStr) + beddedH * strataStr;

    // Upper caprock shield (irregular 3D thickness so caprock rim itself has natural relief!)
    if (caprockH > 0.01)
    {
        const capJitter = fbm3D(uStrike * 0.35 / hScale, wy * 0.25, acrossStrike * 0.35 / hScale, 2, seed + 947) * 0.08 * variation;
        const relY = clamp((wy - rockMinY) / reliefH + capJitter, 0.0, 1.0);
        const capMask = smoothstep(0.81, 0.93, relY);
        hard = Math.max(hard, hard + (0.96 - hard) * capMask * caprockH * 0.90);
    }

    // Domain-warped non-periodic conjugate fault & joint corridors where particles incise crevices!
    if (faultWeak > 0.01)
    {
        const fScale = Math.max(1.4, reliefH * 0.36 * hScale);
        const warpF1 = fbm3D(wx * 0.42 / fScale, wy * 0.28 / fScale, wz * 0.42 / fScale, 3, seed + 419) * (0.55 + 0.65 * variation);
        const warpF2 = fbm3D(wx * 0.38 / fScale + 19.1, wy * 0.26 / fScale - 7.3, wz * 0.38 / fScale + 5.4, 3, seed + 463) * (0.55 + 0.65 * variation);
        const uJ1 = (uStrike * 0.86 + acrossStrike * 0.51) / fScale + warpF1;
        const uJ2 = (uStrike * -0.48 + acrossStrike * 0.88) / (fScale * 1.18) + warpF2;
        const cellJ1 = Math.floor(uJ1);
        const cellJ2 = Math.floor(uJ2);
        // Randomly skip some joint cells when `variation > 0` so fractures aren't evenly spaced!
        const activeJ1 = hash01(cellJ1, seed + 487) > 0.28 * variation ? 1.0 : 0.25;
        const activeJ2 = hash01(cellJ2, seed + 499) > 0.34 * variation ? 1.0 : 0.20;
        const distJ1 = Math.abs(uJ1 - cellJ1 - (0.25 + 0.50 * hash01(cellJ1, seed + 541)));
        const distJ2 = Math.abs(uJ2 - cellJ2 - (0.25 + 0.50 * hash01(cellJ2, seed + 577)));
        const groove1 = (1.0 - smoothstep(0.0, 0.075, distJ1)) * activeJ1;
        const groove2 = (1.0 - smoothstep(0.0, 0.065, distJ2)) * activeJ2;
        const faultMask = clamp(Math.max(groove1, groove2 * 0.88), 0.0, 1.0);
        hard *= (1.0 - 0.84 * faultWeak * faultMask);
    }

    return clamp(hard, 0.04, 0.98);
}

/**
 * High-contrast bedrock resistance curve:
 *   - Hard sandstone/caprock (`H >= 0.58`) -> `0.02 .. 0.08` (ANCHORED — rock silhouette never shrinks!)
 *   - Soft recessive seams & fault joints (`H <= 0.25`) -> `1.4 .. 3.1` (particles cut sharp deep slots & flutes!)
 */
export function erodibilityFromHardness(hard)
{
    const h = clamp(hard, 0.04, 0.98);
    if (h >= 0.58)
    {
        const t = (h - 0.58) / 0.40;
        return clamp(0.036 * (1.0 - 0.84 * t), 0.006, 0.036);
    }
    const u = (0.58 - h) / 0.54; // 0 at H=0.58 -> 1 at H=0.04
    return clamp(0.036 + 3.45 * Math.pow(u, 1.45), 0.01, 3.50);
}

export function structuralRockWeakness3D(wx, wy, wz, options = {})
{
    return erodibilityFromHardness(evalRockHardness3D(wx, wy, wz, options));
}

// =============================================================================
// 2. Narrow-Band Godunov Upwind Eikonal Redistancing (with Optional Base Pinning)
// =============================================================================

export function redistanceSdfNarrowBand(
    sdf,
    bandVoxels = 3.5,
    sweeps = 2,
    workBufs = null,
    basePinValues = null,
    hardnessPinField = null
)
{
    const { gx, gy, gz, h } = resolveGridShape(sdf);
    const gxy = gx * gy;
    const total = gx * gy * gz;
    const vals = sdf.values;
    const band = bandVoxels * h;

    const next = (workBufs && workBufs.next && workBufs.next.length === total)
        ? workBufs.next
        : new Float32Array(total);
    const pinned = (workBufs && workBufs.pinned && workBufs.pinned.length === total)
        ? workBufs.pinned
        : new Uint8Array(total);

    pinned.fill(0);

    const activeBricks = sdf.activeBricks || null;
    const bs = sdf.brickSize || 4;
    const bnx = sdf.bnx || 0, bny = sdf.bny || 0, bnz = sdf.bnz || 0;

    const checkPin = (idx) =>
    {
        const c = vals[idx];
        let solidNbCount = 0;
        let hasErodedNb = false;
        if (c < 0 && basePinValues)
        {
            const n0 = idx - 1, n1 = idx + 1, n2 = idx - gx, n3 = idx + gx, n4 = idx - gxy, n5 = idx + gxy;
            if (vals[n0] < 0) solidNbCount++; else if (vals[n0] - basePinValues[n0] > 0.22 * h) hasErodedNb = true;
            if (vals[n1] < 0) solidNbCount++; else if (vals[n1] - basePinValues[n1] > 0.22 * h) hasErodedNb = true;
            if (vals[n2] < 0) solidNbCount++; else if (vals[n2] - basePinValues[n2] > 0.22 * h) hasErodedNb = true;
            if (vals[n3] < 0) solidNbCount++; else if (vals[n3] - basePinValues[n3] > 0.22 * h) hasErodedNb = true;
            if (vals[n4] < 0) solidNbCount++; else if (vals[n4] - basePinValues[n4] > 0.22 * h) hasErodedNb = true;
            if (vals[n5] < 0) solidNbCount++; else if (vals[n5] - basePinValues[n5] > 0.22 * h) hasErodedNb = true;

            // Shed isolated 1-voxel undercut skin crumbs so concretions/clasts never float in mid-air!
            if (hasErodedNb && solidNbCount <= 1 && basePinValues[idx] > -2.5 * h)
            {
                vals[idx] = 0.18 * h;
                return;
            }
        }

        // Pin untouched voxels (`vals === basePinValues`) AND anchored hard sandstone/caprock
        // (`H >= 0.58` with >= 2 solid neighbors) so untouched rock has exact 0.000000 drift
        // and Eikonal relaxation never bleeds soft-slot incision into overhanging hard ledges!
        if (basePinValues && Math.abs(vals[idx] - basePinValues[idx]) < 1e-6)
        {
            pinned[idx] = 1;
            return;
        }
        if (
            hardnessPinField &&
            hardnessPinField[idx] >= 0.58 &&
            (c >= 0 || (solidNbCount >= 2 && (!basePinValues || Math.abs(c - basePinValues[idx]) < 0.08 * h)))
        )
        {
            pinned[idx] = 1;
            return;
        }
        if (Math.abs(c) > band) return;
        if (
            c * vals[idx - 1] <= 0 || c * vals[idx + 1] <= 0 ||
            c * vals[idx - gx] <= 0 || c * vals[idx + gx] <= 0 ||
            c * vals[idx - gxy] <= 0 || c * vals[idx + gxy] <= 0
        )
        {
            pinned[idx] = 1;
        }
    };

    if (activeBricks && bnx > 0)
    {
        for (let bz = 0; bz < bnz; bz++)
        {
            for (let by = 0; by < bny; by++)
            {
                for (let bx = 0; bx < bnx; bx++)
                {
                    if (activeBricks[bx + bnx * (by + bny * bz)] === 0) continue;
                    const x0 = Math.max(1, bx * bs), x1 = Math.min(gx - 2, (bx + 1) * bs);
                    const y0 = Math.max(1, by * bs), y1 = Math.min(gy - 2, (by + 1) * bs);
                    const z0 = Math.max(1, bz * bs), z1 = Math.min(gz - 2, (bz + 1) * bs);
                    for (let z = z0; z <= z1; z++)
                    {
                        for (let y = y0; y <= y1; y++)
                        {
                            let idx = x0 + gx * (y + gy * z);
                            for (let x = x0; x <= x1; x++, idx++) checkPin(idx);
                        }
                    }
                }
            }
        }
    }
    else
    {
        for (let z = 1; z < gz - 1; z++)
        {
            for (let y = 1; y < gy - 1; y++)
            {
                let idx = 1 + gx * (y + gy * z);
                for (let x = 1; x < gx - 1; x++, idx++) checkPin(idx);
            }
        }
    }

    const solveNode = (idx) =>
    {
        const c = vals[idx];
        if (pinned[idx] || Math.abs(c) > band) return;

        if (c > 0)
        {
            let a = Math.min(vals[idx - 1], vals[idx + 1]);
            let b = Math.min(vals[idx - gx], vals[idx + gx]);
            let d = Math.min(vals[idx - gxy], vals[idx + gxy]);
            if (a > b) { const t = a; a = b; b = t; }
            if (b > d) { const t = b; b = d; d = t; }
            if (a > b) { const t = a; a = b; b = t; }

            let u = a + h;
            if (u > b)
            {
                const disc2 = 2 * h * h - (a - b) * (a - b);
                if (disc2 > 0) u = 0.5 * (a + b + Math.sqrt(disc2));
                if (u > d)
                {
                    const sum = a + b + d;
                    const disc3 = sum * sum - 3 * (a * a + b * b + d * d - h * h);
                    if (disc3 > 0) u = (sum + Math.sqrt(disc3)) / 3.0;
                }
            }
            next[idx] = c + 0.55 * (Math.min(u, band + h) - c);
            if (basePinValues && c >= basePinValues[idx])
            {
                next[idx] = Math.max(basePinValues[idx], next[idx]);
            }
        }
        else
        {
            let a = Math.max(vals[idx - 1], vals[idx + 1]);
            let b = Math.max(vals[idx - gx], vals[idx + gx]);
            let d = Math.max(vals[idx - gxy], vals[idx + gxy]);
            if (a < b) { const t = a; a = b; b = t; }
            if (b < d) { const t = b; b = d; d = t; }
            if (a < b) { const t = a; a = b; b = t; }

            let u = a - h;
            if (u < b)
            {
                const disc2 = 2 * h * h - (a - b) * (a - b);
                if (disc2 > 0) u = 0.5 * (a + b - Math.sqrt(disc2));
                if (u < d)
                {
                    const sum = a + b + d;
                    const disc3 = sum * sum - 3 * (a * a + b * b + d * d - h * h);
                    if (disc3 > 0) u = (sum - Math.sqrt(disc3)) / 3.0;
                }
            }
            next[idx] = c + 0.55 * (Math.max(u, -(band + h)) - c);
            if (basePinValues && c >= basePinValues[idx])
            {
                next[idx] = Math.max(basePinValues[idx], next[idx]);
            }
        }
    };

    for (let sw = 0; sw < sweeps; sw++)
    {
        next.set(vals);
        if (activeBricks && bnx > 0)
        {
            for (let bz = 0; bz < bnz; bz++)
            {
                for (let by = 0; by < bny; by++)
                {
                    for (let bx = 0; bx < bnx; bx++)
                    {
                        if (activeBricks[bx + bnx * (by + bny * bz)] === 0) continue;
                        const x0 = Math.max(1, bx * bs), x1 = Math.min(gx - 2, (bx + 1) * bs);
                        const y0 = Math.max(1, by * bs), y1 = Math.min(gy - 2, (by + 1) * bs);
                        const z0 = Math.max(1, bz * bs), z1 = Math.min(gz - 2, (bz + 1) * bs);
                        for (let z = z0; z <= z1; z++)
                        {
                            for (let y = y0; y <= y1; y++)
                            {
                                let idx = x0 + gx * (y + gy * z);
                                for (let x = x0; x <= x1; x++, idx++) solveNode(idx);
                            }
                        }
                    }
                }
            }
        }
        else
        {
            for (let z = 1; z < gz - 1; z++)
            {
                for (let y = 1; y < gy - 1; y++)
                {
                    let idx = 1 + gx * (y + gy * z);
                    for (let x = 1; x < gx - 1; x++, idx++) solveNode(idx);
                }
            }
        }
        vals.set(next);
    }
}

// =============================================================================
// 3. Persistent 3D SDF Particle Incision Tool (`createPersistentSdfProcessTool`)
// =============================================================================

export function createPersistentSdfProcessTool(sdf, options = {})
{
    sanitizeSparseSdfNaNs(sdf, options.evalMacroFallback || null);
    const { gx, gy, gz, cnx, cny, cnz, h } = resolveGridShape(sdf);
    const invH = 1.0 / h;
    const { minX, minY, minZ, maxX, maxY, maxZ } = resolveGridBounds(sdf);
    const minSpan = Math.max(h * 6, Math.min(maxX - minX, maxY - minY, maxZ - minZ));
    const gxy = gx * gy;
    const total = gx * gy * gz;
    const vals = sdf.values;

    // 1. Measure local gradient magnitude of the raw CSG/smin analytical SDF BEFORE
    //    Eikonal conditioning so GPU `dMacro + delta * macroGradScale` cuts exact
    //    physical meters without `smin` magnification or balloon shrinking!
    const macroGradScale = new Float32Array(total);
    macroGradScale.fill(1.0);
    {
        const bandRaw = h * 7.5;
        const activeBricks = sdf.activeBricks || null;
        const bs = sdf.brickSize || 4;
        const bnx = sdf.bnx || 0, bny = sdf.bny || 0, bnz = sdf.bnz || 0;
        const calcGrad = idx =>
        {
            if (Math.abs(vals[idx]) > bandRaw) return;
            const dx = (vals[idx + 1] - vals[idx - 1]) / (2 * h);
            const dy = (vals[idx + gx] - vals[idx - gx]) / (2 * h);
            const dz = (vals[idx + gxy] - vals[idx - gxy]) / (2 * h);
            const g = Math.hypot(dx, dy, dz);
            if (Number.isFinite(g) && g > 0.05)
            {
                macroGradScale[idx] = clamp(g, 0.32, 2.40);
            }
        };
        if (activeBricks && bnx > 0)
        {
            for (let bz = 0; bz < bnz; bz++)
                for (let by = 0; by < bny; by++)
                    for (let bx = 0; bx < bnx; bx++)
                    {
                        if (activeBricks[bx + bnx * (by + bny * bz)] === 0) continue;
                        const x0 = Math.max(1, bx * bs), x1 = Math.min(gx - 2, (bx + 1) * bs);
                        const y0 = Math.max(1, by * bs), y1 = Math.min(gy - 2, (by + 1) * bs);
                        const z0 = Math.max(1, bz * bs), z1 = Math.min(gz - 2, (bz + 1) * bs);
                        for (let z = z0; z <= z1; z++)
                            for (let y = y0; y <= y1; y++)
                            {
                                let idx = x0 + gx * (y + gy * z);
                                for (let x = x0; x <= x1; x++, idx++) calcGrad(idx);
                            }
                    }
        }
        else
        {
            for (let z = 1; z < gz - 1; z++)
                for (let y = 1; y < gy - 1; y++)
                {
                    let idx = 1 + gx * (y + gy * z);
                    for (let x = 1; x < gx - 1; x++, idx++) calcGrad(idx);
                }
        }
    }

    const redistanceWork = {
        next: new Float32Array(total),
        pinned: new Uint8Array(total)
    };

    // 2. Condition initial SDF into a true unit-gradient Eikonal field (`|∇φ| = 1`)
    //    FIRST, and snapshot `baseValues` AFTER — so `delta = vals - baseValues === 0`
    //    identically everywhere at step 0, while live particle incisions operate on a
    //    clean metric SDF!
    redistanceSdfNarrowBand(sdf, 5.8, 5, redistanceWork, null);

    const baseValues = new Float32Array(vals);
    const exposureField = new Float32Array(total);
    const hardnessField = new Float32Array(total);
    const erodibilityField = new Float32Array(total);
    hardnessField.fill(0.5);
    erodibilityField.fill(0.5);

    let maxCarveDepth = Math.min(options.maxCarveDepth ?? h * 4.8, minSpan * 0.24);
    let maxDepositDepth = Math.min(options.maxDepositDepth ?? h * 1.1, minSpan * 0.06);
    let rockOpts = {
        seed: (options.seed ?? 1337) | 0,
        rockHardnessType: rockHardnessModeCode(options.rockHardnessType ?? options.hardnessMode ?? 0, 0),
        rockHardness: options.rockHardness ?? 0.44,
        hardnessVariation: options.hardnessVariation ?? 0.74,
        hardnessScale: options.hardnessScale ?? 1.0,
        strataStrength: options.strataStrength ?? options.cleavageStrength ?? 0.90,
        strataFreq: options.strataFreq ?? 5.5,
        caprockHardness: options.caprockHardness ?? 0.80,
        dipDeg: options.dipDeg ?? 6,
        strikeDeg: options.strikeDeg ?? 18,
        jointDensity: options.jointDensity ?? 0.55,
        cleavageStrength: options.cleavageStrength ?? 0.90,
        voxelSize: h,
        minY,
        maxY
    };

    let dirtyZMin = gz;
    let dirtyZMax = -1;

    function markDirtyZ(z0, z1)
    {
        if (z0 < dirtyZMin) dirtyZMin = Math.max(0, z0);
        if (z1 > dirtyZMax) dirtyZMax = Math.min(gz - 1, z1);
    }

    function sampleSurface(px, py, pz, out)
    {
        const fx = clamp((px - minX) * invH, 0.001, cnx - 0.001);
        const fy = clamp((py - minY) * invH, 0.001, cny - 0.001);
        const fz = clamp((pz - minZ) * invH, 0.001, cnz - 0.001);

        const ix = Math.min(cnx - 1, Math.floor(fx));
        const iy = Math.min(cny - 1, Math.floor(fy));
        const iz = Math.min(cnz - 1, Math.floor(fz));

        const tx = fx - ix, ty = fy - iy, tz = fz - iz;
        const ox = 1.0 - tx, oy = 1.0 - ty, oz = 1.0 - tz;

        const base = ix + gx * (iy + gy * iz);
        const c000 = vals[base];
        const c100 = vals[base + 1];
        const c010 = vals[base + gx];
        const c110 = vals[base + gx + 1];
        const c001 = vals[base + gxy];
        const c101 = vals[base + gxy + 1];
        const c011 = vals[base + gxy + gx];
        const c111 = vals[base + gxy + gx + 1];

        const c00 = c000 * ox + c100 * tx;
        const c10 = c010 * ox + c110 * tx;
        const c01 = c001 * ox + c101 * tx;
        const c11 = c011 * ox + c111 * tx;
        const c0 = c00 * oy + c10 * ty;
        const c1 = c01 * oy + c11 * ty;
        out.d = c0 * oz + c1 * tz;

        const dx = ((c100 - c000) * oy + (c110 - c010) * ty) * oz +
                   ((c101 - c001) * oy + (c111 - c011) * ty) * tz;
        const dy = (c10 - c00) * oz + (c11 - c01) * tz;
        const dz = c1 - c0;
        const gl = Math.hypot(dx, dy, dz);
        if (gl > 1e-8)
        {
            out.nx = dx / gl;
            out.ny = dy / gl;
            out.nz = dz / gl;
        }
        else
        {
            out.nx = 0;
            out.ny = 1;
            out.nz = 0;
        }
        return out;
    }

    function sampleOnly(px, py, pz)
    {
        const fx = clamp((px - minX) * invH, 0.001, cnx - 0.001);
        const fy = clamp((py - minY) * invH, 0.001, cny - 0.001);
        const fz = clamp((pz - minZ) * invH, 0.001, cnz - 0.001);
        const ix = Math.min(cnx - 1, Math.floor(fx));
        const iy = Math.min(cny - 1, Math.floor(fy));
        const iz = Math.min(cnz - 1, Math.floor(fz));
        const tx = fx - ix, ty = fy - iy, tz = fz - iz;
        const ox = 1.0 - tx, oy = 1.0 - ty, oz = 1.0 - tz;
        const base = ix + gx * (iy + gy * iz);
        const c00 = vals[base] * ox + vals[base + 1] * tx;
        const c10 = vals[base + gx] * ox + vals[base + gx + 1] * tx;
        const c01 = vals[base + gxy] * ox + vals[base + gxy + 1] * tx;
        const c11 = vals[base + gxy + gx] * ox + vals[base + gxy + gx + 1] * tx;
        return (c00 * oy + c10 * ty) * oz + (c01 * oy + c11 * ty) * tz;
    }

    function insideInner(px, py, pz)
    {
        const m = 1.6 * h;
        return (
            px > minX + m && px < maxX - m &&
            py > minY + m && py < maxY - m &&
            pz > minZ + m && pz < maxZ - m
        );
    }

    const tmpSurf = { d: 0, nx: 0, ny: 1, nz: 0 };
    function projectToSurface(px, py, pz, outArr)
    {
        let x = px, y = py, z = pz;
        for (let iter = 0; iter < 2; iter++)
        {
            sampleSurface(x, y, z, tmpSurf);
            x -= tmpSurf.nx * tmpSurf.d;
            y -= tmpSurf.ny * tmpSurf.d;
            z -= tmpSurf.nz * tmpSurf.d;
        }
        outArr[0] = x;
        outArr[1] = y;
        outArr[2] = z;
        return outArr;
    }

    function traceRay(ox, oy, oz, dx, dy, dz, maxSteps = 320, hitOut = null)
    {
        let t = 0;
        let entered = false;
        const stepMin = 0.42 * h;
        for (let i = 0; i < maxSteps; i++)
        {
            const x = ox + dx * t;
            const y = oy + dy * t;
            const z = oz + dz * t;
            if (x < minX || x > maxX || y < minY || y > maxY || z < minZ || z > maxZ)
            {
                if (entered || t > 180.0 * h) return false;
                t += h;
                continue;
            }
            entered = true;
            const phi = sampleOnly(x, y, z);
            if (phi <= 0.25 * h)
            {
                if (hitOut) { hitOut[0] = x; hitOut[1] = y; hitOut[2] = z; }
                return true;
            }
            t += Math.max(stepMin, Math.min(phi * 0.78, 2.2 * h));
        }
        return false;
    }

    // Crisp sub-voxel incision brush (`5079e133` `(1 - u^2)^2 / wSum`, ZERO blanket blur!)
    const brushIdx = new Int32Array(256);
    const brushW = new Float32Array(256);
    const brushX = new Int16Array(256);
    const brushY = new Int16Array(256);
    const brushZ = new Int16Array(256);

    function applyBrushAt(px, py, pz, deltaD, radiusVoxels = BRUSH_R, exposureSample = -1, hardSample = -1)
    {
        if (!Number.isFinite(deltaD) || Math.abs(deltaD) <= 1e-10) return 0;

        const fx = (px - minX) * invH;
        const fy = (py - minY) * invH;
        const fz = (pz - minZ) * invH;
        const r = Math.max(1.05, radiusVoxels);
        const r2 = r * r;

        const ix0 = Math.max(1, Math.ceil(fx - r));
        const ix1 = Math.min(gx - 2, Math.floor(fx + r));
        const iy0 = Math.max(1, Math.ceil(fy - r));
        const iy1 = Math.min(gy - 2, Math.floor(fy + r));
        const iz0 = Math.max(1, Math.ceil(fz - r));
        const iz1 = Math.min(gz - 2, Math.floor(fz + r));
        if (ix0 > ix1 || iy0 > iy1 || iz0 > iz1) return 0;

        let count = 0;
        let wSum = 0;
        outerBrush:
        for (let z = iz0; z <= iz1; z++)
        {
            const dz = z - fz;
            const dz2 = dz * dz;
            for (let y = iy0; y <= iy1; y++)
            {
                const dy = y - fy;
                const dyz2 = dz2 + dy * dy;
                if (dyz2 >= r2) continue;
                let n = ix0 + gx * (y + gy * z);
                for (let x = ix0; x <= ix1; x++, n++)
                {
                    const dx = x - fx;
                    const dist2 = dyz2 + dx * dx;
                    if (dist2 >= r2) continue;
                    const u = dist2 / r2;
                    const om = 1.0 - u;
                    const w = om * om;
                    brushIdx[count] = n;
                    brushW[count] = w;
                    brushX[count] = x;
                    brushY[count] = y;
                    brushZ[count] = z;
                    wSum += w;
                    count++;
                    if (count >= 256) break outerBrush;
                }
            }
        }
        if (wSum <= 1e-12 || count === 0) return 0;

        const bandIn = Math.max(4.0 * h, maxCarveDepth + 2.2 * h);
        let applied = 0;

        for (let i = 0; i < count; i++)
        {
            const n = brushIdx[i];
            const baseD = baseValues[n];
            if (baseD < -bandIn || baseD > 2.8 * h) continue;

            // Deposition (`deltaD < 0`) ONLY at attached basal ground contacts (`baseD <= 0.85 * h`)
            if (deltaD < 0 && baseD > 0.85 * h) continue;

            const wNorm = brushW[i] / wSum;
            const old = vals[n];
            let nextVal;
            if (deltaD > 0)
            {
                // Per-voxel hardness resistance: hard rock beds (`H >= 0.58`) are strictly capped
                // (`nodeMaxCarve <= 0.045 * maxCarveDepth`, `nodeErod ~ 0.015`), locking the overall
                // rock silhouette & overhangs while soft seams/flutes incise deeply inward!
                const nodeErod = erodibilityField[n];
                const nodeHard = hardnessField[n];
                const nodeMaxCarve = nodeHard >= 0.58
                    ? maxCarveDepth * clamp(0.045 * (1.0 - (nodeHard - 0.58) / 0.42), 0.008, 0.045)
                    : maxCarveDepth * clamp(0.06 + 1.12 * Math.pow((0.58 - nodeHard) / 0.54, 1.05), 0.06, 1.18);
                nextVal = Math.min(baseD + nodeMaxCarve, old + deltaD * wNorm * nodeErod);
            }
            else
            {
                const depFloor = baseD > 0.30 * h ? 0.05 * h : (baseD - maxDepositDepth);
                nextVal = Math.max(depFloor, old + deltaD * wNorm);
            }

            const diff = nextVal - old;
            if (Math.abs(diff) > 1e-8)
            {
                vals[n] = nextVal;
                applied += diff;
                activateBricksAroundNode(sdf, brushX[i], brushY[i], brushZ[i]);
            }
            if (exposureSample >= 0)
            {
                const ew = clamp(wNorm * 1.8, 0, 0.35);
                exposureField[n] = exposureField[n] * (1 - ew) + exposureSample * ew;
            }
            // NOTE: NEVER overwrite `hardnessField[n]` with center-point `hardSample` —
            // `bakeStructuralHardnessBand()` already evaluated exact 3D world-space
            // `hardnessField[idx]` & `erodibilityField[idx]` at every voxel!
        }

        if (Math.abs(applied) > 1e-8 || exposureSample >= 0)
        {
            markDirtyZ(iz0 - 1, iz1 + 1);
        }
        return applied;
    }

    /**
     * Sub-voxel hydraulic rill & alluvial fan brush (`5079e133` `rain-erosion.js` `BRUSH_R = 1.52`):
     *   - Soft mudstone/shale (`H < 0.45`) incises deeply into dendritic gullies & plunge notches.
     *   - Medium sandstone/granite (`0.45 .. 0.75`) allows concentrated waterfall chutes (`1 / (0.32 + 2.8 * H^2)`)
     *     without dissolving broad benches.
     *   - Ultra-hard caprock/quartz (`H >= 0.78`) strongly resists wear, forming crisp pour-over lips!
     */
    function applyHydraulicBrushAt(px, py, pz, deltaD, radiusVoxels = 1.52, dischargeSample = -1, hardnessRespect = 0.85)
    {
        if (!Number.isFinite(deltaD) || Math.abs(deltaD) <= 1e-10) return 0;

        const fx = (px - minX) * invH;
        const fy = (py - minY) * invH;
        const fz = (pz - minZ) * invH;
        const r = Math.max(1.05, radiusVoxels);
        const r2 = r * r;

        const ix0 = Math.max(1, Math.ceil(fx - r));
        const ix1 = Math.min(gx - 2, Math.floor(fx + r));
        const iy0 = Math.max(1, Math.ceil(fy - r));
        const iy1 = Math.min(gy - 2, Math.floor(fy + r));
        const iz0 = Math.max(1, Math.ceil(fz - r));
        const iz1 = Math.min(gz - 2, Math.floor(fz + r));
        if (ix0 > ix1 || iy0 > iy1 || iz0 > iz1) return 0;

        let count = 0;
        let wSum = 0;
        outerHyd:
        for (let z = iz0; z <= iz1; z++)
        {
            const dz = z - fz;
            const dz2 = dz * dz;
            for (let y = iy0; y <= iy1; y++)
            {
                const dy = y - fy;
                const dyz2 = dz2 + dy * dy;
                if (dyz2 >= r2) continue;
                let n = ix0 + gx * (y + gy * z);
                for (let x = ix0; x <= ix1; x++, n++)
                {
                    const dx = x - fx;
                    const dist2 = dyz2 + dx * dx;
                    if (dist2 >= r2) continue;
                    const u = dist2 / r2;
                    const om = 1.0 - u;
                    const w = om * om;
                    brushIdx[count] = n;
                    brushW[count] = w;
                    brushX[count] = x;
                    brushY[count] = y;
                    brushZ[count] = z;
                    wSum += w;
                    count++;
                    if (count >= 256) break outerHyd;
                }
            }
        }
        if (wSum <= 1e-12 || count === 0) return 0;

        const bandIn = Math.max(4.0 * h, maxCarveDepth + 2.2 * h);
        const hResp = clamp(hardnessRespect, 0.0, 1.0);
        let applied = 0;

        for (let i = 0; i < count; i++)
        {
            const n = brushIdx[i];
            const baseD = baseValues[n];
            if (baseD < -bandIn || baseD > 2.8 * h) continue;
            if (deltaD < 0 && baseD > 0.85 * h) continue;

            const wNorm = brushW[i] / wSum;
            const old = vals[n];
            let nextVal;
            if (deltaD > 0)
            {
                // Strict overhang soffit / arch-ceiling / basal-underside protection (`baseNormalY < -0.28`):
                // spherical brush footprints near sharp overhang drip-lips must NEVER bleed upward into ceilings!
                const bGx = baseValues[n + 1] - baseValues[n - 1];
                const bGy = baseValues[n + gx] - baseValues[n - gx];
                const bGz = baseValues[n + gxy] - baseValues[n - gxy];
                const bGl = Math.hypot(bGx, bGy, bGz);
                if (bGl > 1e-7 && (bGy / bGl) < -0.28) continue;

                const rawH = hardnessField[n];
                const effH = 0.42 * (1.0 - hResp) + rawH * hResp;
                // Crisp differential hydraulic detachment: soft mudstone/shale (`effH < 0.40`) incises
                // deep branching rills & plunge alcoves, while hard beds (`effH >= 0.68`) stand proud as
                // stepped waterfall knickpoint ledges!
                const hydErod = effH >= 0.68
                    ? clamp(0.045 * (1.0 - (effH - 0.68) / 0.32), 0.008, 0.045)
                    : (0.06 + 1.55 * Math.pow(clamp((0.68 - effH) / 0.64, 0, 1), 1.55));
                const nodeMaxCarve = effH >= 0.68
                    ? maxCarveDepth * clamp(0.055 * (1.0 - (effH - 0.68) / 0.32), 0.010, 0.055)
                    : maxCarveDepth * clamp(0.08 + 1.08 * Math.pow(clamp((0.68 - effH) / 0.64, 0, 1), 1.20), 0.08, 1.15);
                nextVal = Math.min(baseD + nodeMaxCarve, old + deltaD * wNorm * hydErod);
            }
            else
            {
                const depFloor = baseD > 0.30 * h ? 0.05 * h : (baseD - maxDepositDepth);
                nextVal = Math.max(depFloor, old + deltaD * wNorm);
            }

            const diff = nextVal - old;
            if (Math.abs(diff) > 1e-8)
            {
                vals[n] = nextVal;
                applied += diff;
                activateBricksAroundNode(sdf, brushX[i], brushY[i], brushZ[i]);
            }
            if (dischargeSample >= 0)
            {
                const ew = clamp(wNorm * 1.9, 0, 0.42);
                exposureField[n] = Math.max(exposureField[n] * (1 - ew * 0.35), exposureField[n] * (1 - ew) + dischargeSample * ew);
            }
        }

        if (Math.abs(applied) > 1e-8 || dischargeSample >= 0)
        {
            markDirtyZ(iz0 - 1, iz1 + 1);
        }
        return applied;
    }

    function stampExposureAt(px, py, pz, exposureVal)
    {
        const ix = clamp(Math.round((px - minX) * invH), 1, gx - 2);
        const iy = clamp(Math.round((py - minY) * invH), 1, gy - 2);
        const iz = clamp(Math.round((pz - minZ) * invH), 1, gz - 2);
        const n = ix + gx * (iy + gy * iz);
        exposureField[n] = exposureField[n] * 0.76 + clamp(exposureVal, 0, 1) * 0.24;
        markDirtyZ(iz, iz);
    }

    function rockHardnessAt(px, py, pz)
    {
        return evalRockHardness3D(px, py, pz, rockOpts);
    }

    function rockCompetencyAt(px, py, pz)
    {
        return structuralRockWeakness3D(px, py, pz, rockOpts);
    }

    function convexityAt(px, py, pz, dCenter)
    {
        const s = h * 1.15;
        const sum =
            sampleOnly(px + s, py, pz) + sampleOnly(px - s, py, pz) +
            sampleOnly(px, py + s, pz) + sampleOnly(px, py - s, pz) +
            sampleOnly(px, py, pz + s) + sampleOnly(px, py, pz - s);
        return (sum - 6.0 * dCenter) / (s * 2.0);
    }

    function bakeStructuralHardnessBand()
    {
        const activeBricks = sdf.activeBricks || null;
        const bs = sdf.brickSize || 4;
        const bnx = sdf.bnx || 0, bny = sdf.bny || 0, bnz = sdf.bnz || 0;
        const bandIn = Math.max(5.5 * h, maxCarveDepth + 2.5 * h);

        const evalNode = (x, y, z, idx) =>
        {
            if (baseValues[idx] < -bandIn || baseValues[idx] > 2.8 * h) return;
            const wx = minX + x * h;
            const wy = minY + y * h;
            const wz = minZ + z * h;
            const hard = evalRockHardness3D(wx, wy, wz, rockOpts);
            hardnessField[idx] = hard;
            erodibilityField[idx] = erodibilityFromHardness(hard);
        };

        if (activeBricks && bnx > 0)
        {
            for (let bz = 0; bz < bnz; bz++)
                for (let by = 0; by < bny; by++)
                    for (let bx = 0; bx < bnx; bx++)
                    {
                        if (activeBricks[bx + bnx * (by + bny * bz)] === 0) continue;
                        const x0 = bx * bs, x1 = Math.min(gx - 1, bx === bnx - 1 ? gx - 1 : (bx + 1) * bs - 1);
                        const y0 = by * bs, y1 = Math.min(gy - 1, by === bny - 1 ? gy - 1 : (by + 1) * bs - 1);
                        const z0 = bz * bs, z1 = Math.min(gz - 1, bz === bnz - 1 ? gz - 1 : (bz + 1) * bs - 1);
                        for (let z = z0; z <= z1; z++)
                            for (let y = y0; y <= y1; y++)
                            {
                                let idx = x0 + gx * (y + gy * z);
                                for (let x = x0; x <= x1; x++, idx++) evalNode(x, y, z, idx);
                            }
                    }
        }
        else
        {
            for (let z = 0; z < gz; z++)
                for (let y = 0; y < gy; y++)
                {
                    let idx = gx * (y + gy * z);
                    for (let x = 0; x < gx; x++, idx++) evalNode(x, y, z, idx);
                }
        }

        // 1-voxel sub-grid boundary anti-aliasing on `hardnessField` (`0.58 * center + 0.07 * sum6`):
        // preserves 100% full competency (`H = 0.88+`) inside hard beds/knots and full erodibility
        // (`H = 0.08`) inside soft pockets while eliminating cubic staircase voxel aliasing at 3D
        // oblique cross-bedding, breccia clast, and concretion boundaries!
        const smoothBuf = redistanceWork.next;
        smoothBuf.set(hardnessField);
        const smoothNode = idx =>
        {
            if (baseValues[idx] < -bandIn || baseValues[idx] > 2.8 * h) return;
            const cH = smoothBuf[idx];
            const nbSum =
                smoothBuf[idx - 1] + smoothBuf[idx + 1] +
                smoothBuf[idx - gx] + smoothBuf[idx + gx] +
                smoothBuf[idx - gxy] + smoothBuf[idx + gxy];
            const hSmooth = 0.58 * cH + 0.07 * nbSum;
            hardnessField[idx] = hSmooth;
            erodibilityField[idx] = erodibilityFromHardness(hSmooth);
        };
        if (activeBricks && bnx > 0)
        {
            for (let bz = 0; bz < bnz; bz++)
                for (let by = 0; by < bny; by++)
                    for (let bx = 0; bx < bnx; bx++)
                    {
                        if (activeBricks[bx + bnx * (by + bny * bz)] === 0) continue;
                        const x0 = Math.max(1, bx * bs), x1 = Math.min(gx - 2, (bx + 1) * bs);
                        const y0 = Math.max(1, by * bs), y1 = Math.min(gy - 2, (by + 1) * bs);
                        const z0 = Math.max(1, bz * bs), z1 = Math.min(gz - 2, (bz + 1) * bs);
                        for (let z = z0; z <= z1; z++)
                            for (let y = y0; y <= y1; y++)
                            {
                                let idx = x0 + gx * (y + gy * z);
                                for (let x = x0; x <= x1; x++, idx++) smoothNode(idx);
                            }
                    }
        }
        else
        {
            for (let z = 1; z < gz - 1; z++)
                for (let y = 1; y < gy - 1; y++)
                {
                    let idx = 1 + gx * (y + gy * z);
                    for (let x = 1; x < gx - 1; x++, idx++) smoothNode(idx);
                }
        }
        markDirtyZ(0, gz - 1);
    }

    return {
        sdf,
        gx, gy, gz, cnx, cny, cnz,
        h,
        baseValues,
        macroGradScale,
        exposureField,
        hardnessField,
        erodibilityField,
        redistanceWork,
        insideInner,
        sampleSurface,
        sampleOnly,
        projectToSurface,
        traceRay,
        applyBrushAt,
        applyHydraulicBrushAt,
        stampExposureAt,
        rockHardnessAt,
        rockCompetencyAt,
        convexityAt,
        bakeStructuralHardnessBand,
        updateRockOptions(newOpts = {})
        {
            const nextStrata = newOpts.strataStrength ?? newOpts.cleavageStrength;
            const nextType = (newOpts.rockHardnessType !== undefined || newOpts.hardnessMode !== undefined)
                ? rockHardnessModeCode(newOpts.rockHardnessType ?? newOpts.hardnessMode, rockOpts.rockHardnessType)
                : undefined;

            const structChanged =
                (newOpts.seed !== undefined && (newOpts.seed | 0) !== rockOpts.seed) ||
                (nextType !== undefined && nextType !== rockOpts.rockHardnessType) ||
                (newOpts.rockHardness !== undefined && Math.abs(newOpts.rockHardness - rockOpts.rockHardness) > 0.015) ||
                (newOpts.hardnessVariation !== undefined && Math.abs(newOpts.hardnessVariation - rockOpts.hardnessVariation) > 0.015) ||
                (newOpts.hardnessScale !== undefined && Math.abs(newOpts.hardnessScale - rockOpts.hardnessScale) > 0.02) ||
                (nextStrata !== undefined && Math.abs(nextStrata - rockOpts.strataStrength) > 0.015) ||
                (newOpts.strataFreq !== undefined && Math.abs(newOpts.strataFreq - rockOpts.strataFreq) > 0.15) ||
                (newOpts.caprockHardness !== undefined && Math.abs(newOpts.caprockHardness - rockOpts.caprockHardness) > 0.015) ||
                (newOpts.dipDeg !== undefined && Math.abs(newOpts.dipDeg - rockOpts.dipDeg) > 0.25) ||
                (newOpts.strikeDeg !== undefined && Math.abs(newOpts.strikeDeg - rockOpts.strikeDeg) > 0.25) ||
                (newOpts.jointDensity !== undefined && Math.abs(newOpts.jointDensity - rockOpts.jointDensity) > 0.02);

            if (newOpts.seed !== undefined) rockOpts.seed = newOpts.seed | 0;
            if (nextType !== undefined) rockOpts.rockHardnessType = nextType;
            if (newOpts.rockHardness !== undefined) rockOpts.rockHardness = newOpts.rockHardness;
            if (newOpts.hardnessVariation !== undefined) rockOpts.hardnessVariation = newOpts.hardnessVariation;
            if (newOpts.hardnessScale !== undefined) rockOpts.hardnessScale = newOpts.hardnessScale;
            if (nextStrata !== undefined)
            {
                rockOpts.strataStrength = nextStrata;
                rockOpts.cleavageStrength = nextStrata;
            }
            if (newOpts.strataFreq !== undefined) rockOpts.strataFreq = newOpts.strataFreq;
            if (newOpts.caprockHardness !== undefined) rockOpts.caprockHardness = newOpts.caprockHardness;
            if (newOpts.dipDeg !== undefined) rockOpts.dipDeg = newOpts.dipDeg;
            if (newOpts.strikeDeg !== undefined) rockOpts.strikeDeg = newOpts.strikeDeg;
            if (newOpts.jointDensity !== undefined) rockOpts.jointDensity = newOpts.jointDensity;
            if (newOpts.maxCarveDepth !== undefined)
            {
                maxCarveDepth = Math.min(newOpts.maxCarveDepth, minSpan * 0.24);
            }
            if (newOpts.maxDepositDepth !== undefined)
            {
                maxDepositDepth = Math.min(newOpts.maxDepositDepth, minSpan * 0.06);
            }

            if (structChanged) bakeStructuralHardnessBand();
        },
        resetToBase()
        {
            vals.set(baseValues);
            exposureField.fill(0);
            markDirtyZ(0, gz - 1);
        },
        redistance(bandVoxels = 4.5, sweeps = 1)
        {
            // Pin untouched voxels AND resistant hard sandstone/caprock (`H >= 0.58`) so
            // pristine & hard-ledge regions keep exact geometry while incised soft slots stay Eikonal!
            redistanceSdfNarrowBand(sdf, bandVoxels, sweeps, redistanceWork, baseValues, hardnessField);
            markDirtyZ(0, gz - 1);
        },
        consumeDirtyZRange()
        {
            if (dirtyZMax < dirtyZMin) return null;
            const r = { z0: dirtyZMin, z1: dirtyZMax };
            dirtyZMin = gz;
            dirtyZMax = -1;
            return r;
        },
        computeDeltaMetrics()
        {
            return this.computeChangeMetrics();
        },
        computeChangeMetrics()
        {
            const voxelVol = h * h * h;
            let erodedVol = 0;
            let depositedVol = 0;
            let maxCarve = 0;
            let maxDep = 0;
            const band = Math.max(4.0 * h, maxCarveDepth + 2.0 * h);
            for (let i = 0; i < total; i++)
            {
                const b = baseValues[i];
                const v = vals[i];
                if (Math.abs(b) > band && Math.abs(v) > band) continue;
                const delta = v - b;
                if (delta > 1e-4)
                {
                    if (delta > maxCarve) maxCarve = delta;
                    if (b < 0 && v >= 0) erodedVol += voxelVol;
                    else if (Math.abs(b) < h * 0.65) erodedVol += (delta / h) * voxelVol * 0.35;
                }
                else if (delta < -1e-4)
                {
                    const dep = -delta;
                    if (dep > maxDep) maxDep = dep;
                    if (b > 0 && v <= 0) depositedVol += voxelVol;
                    else if (Math.abs(b) < h * 0.65) depositedVol += (dep / h) * voxelVol * 0.35;
                }
            }
            return {
                erodedVolumeM3: erodedVol,
                depositedVolumeM3: depositedVol,
                maxCarveDepthM: maxCarve,
                maxDepositDepthM: maxDep
            };
        }
    };
}

// =============================================================================
// 4. Polydisperse 3D Saltating Particle Swarm & Surface Impact Force Mechanics
//    (`createLiveWindParticleSwarm` / `stepLiveWindParticleSwarm`)
// =============================================================================

/**
 * Samples a realistic log-normal desert grain diameter (in mm) around `meanMm`
 * with polydisperse spread `spread` in `[0 .. 1]`:
 *   - `spread = 0.0` -> monodisperse uniform sand (`d = meanMm`)
 *   - `spread = 0.72` (default) -> natural bimodal/log-normal aeolian mix
 *     from fine silt/sand (`~0.10 mm`) through medium quartz sand (`0.35 mm`)
 *     up to heavy coarse impact granules (`~1.45 mm`).
 */
export function samplePolydisperseGrainMm(meanMm, spread, rng)
{
    const mu = clamp(meanMm ?? 0.35, 0.08, 1.80);
    const sp = clamp(spread ?? 0.72, 0.0, 1.0);
    if (sp <= 1e-4) return mu;

    // Approximate standard normal deviate `N(0, 1)` via Irwin-Hall 4-sample sum
    const zNorm = ((rng() + rng() + rng() + rng()) - 2.0) * 1.73205;
    const sigma = sp * 0.68;
    const dMm = mu * Math.exp(zNorm * sigma - 0.38 * sigma * sigma);
    return clamp(dMm, 0.06, 2.60);
}

/**
 * Allocates a persistent polydisperse 3D particle swarm (`count` grains, default 1,800)
 * with packed GPU instance attributes:
 *   `renderData[i * 8 + 0..2]` = world position `(x, y, z)`
 *   `renderData[i * 8 + 3]`    = signed state & grain visual scale:
 *                                `< 0` airborne (`-grainVisualScale`, `<= -0.42`),
 *                                `> 0.5` surface-cutting / impact (`>= 0.52`, scaled by grain diameter)
 *   `renderData[i * 8 + 4..6]` = world velocity `(vx, vy, vz)`
 *   `renderData[i * 8 + 7]`    = normalized physical surface impact force / abrasion flash `[0 .. 1]`
 */
export function createLiveWindParticleSwarm(count = 1800)
{
    const n = clamp(Math.round(count), 64, 8192);
    return {
        count: n,
        renderData: new Float32Array(n * 8),
        sediment: new Float32Array(n),
        maxAlong: new Float32Array(n),
        attached: new Uint8Array(n),
        age: new Uint16Array(n),
        maxAge: new Uint16Array(n),
        grainDiameterMm: new Float32Array(n),
        grainMassNorm: new Float32Array(n),
        grainVisualScale: new Float32Array(n),
        impactForce: new Float32Array(n),
        gustPhase: new Float32Array(n),
        lastMeanMm: 0.35,
        lastSpread: 0.72,
        stats: {
            minGrainMm: 0.35,
            meanGrainMm: 0.35,
            maxGrainMm: 0.35,
            meanImpactForce: 0,
            maxImpactForce: 0,
            thresholdBounces: 0,
            impactCount: 0
        },
        initialized: false,
        activeCount: 0
    };
}

const _spawnHitTmp = [0, 0, 0];

function assignParticleGrainProperties(swarm, idx, meanMm, spread, rng)
{
    const dMm = samplePolydisperseGrainMm(meanMm, spread, rng);
    const dRel = dMm / 0.35;
    const massNorm = clamp(dRel * dRel * dRel, 0.015, 28.0);
    const visScale = clamp(0.46 + 0.54 * Math.pow(dRel, 0.62), 0.44, 2.35);

    swarm.grainDiameterMm[idx] = dMm;
    swarm.grainMassNorm[idx] = massNorm;
    swarm.grainVisualScale[idx] = visScale;
    swarm.gustPhase[idx] = rng() * Math.PI * 2.0;
}

function respawnParticleInWindStream(
    swarm, idx, tool, bounds, h,
    baseWindX, baseWindZ, perpX, perpZ,
    curtainHeight, windSpeed, meanMm, spread, rng
)
{
    const { minX, maxX, minY, maxY, minZ, maxZ } = bounds;
    const cx = 0.5 * (minX + maxX);
    const cz = 0.5 * (minZ + maxZ);
    const spanX = Math.max(1.5, maxX - minX);
    const spanZ = Math.max(1.5, maxZ - minZ);
    const halfDiag = 0.5 * Math.hypot(spanX, spanZ);
    const groundY = Math.max(minY + 1.5 * h, -0.05);
    const activeSpanY = Math.max(1.2, (maxY - 1.5 * h) - groundY);

    assignParticleGrainProperties(swarm, idx, meanMm, spread, rng);
    const dMm = swarm.grainDiameterMm[idx];
    const dRel = dMm / 0.35;
    const visScale = swarm.grainVisualScale[idx];

    // Aeolian height-size stratification: heavy coarse granules (`dRel > 1.2`) saltate lower
    // in the high-energy basal curtain (driving pedestal & toe undercuts), while lighter fine
    // grains are suspended higher across upper cliff benches!
    const sizeHeightMod = clamp(1.16 / (0.58 + 0.58 * Math.pow(dRel, 0.62)), 0.36, 1.22);
    const effCurtain = clamp(curtainHeight * 1.65 * sizeHeightMod, 0.24, 0.95);

    let px = 0, py = 0, pz = 0;
    const aimAtRock = tool && ((idx % 5) !== 0); // 80% targeted upwind collision lanes, 20% ambient wind stream
    let foundHit = false;

    if (aimAtRock)
    {
        for (let attempt = 0; attempt < 4; attempt++)
        {
            const cross = (rng() * 2.0 - 1.0) * halfDiag * 0.88;
            const yFrac = rng() < 0.74
                ? Math.pow(rng(), 0.85 + 0.35 * Math.min(1.8, dRel)) * effCurtain
                : rng() * clamp(0.96 * sizeHeightMod, 0.48, 0.96);
            const oy = clamp(groundY + yFrac * activeSpanY, minY + 1.5 * h, maxY - 1.5 * h);
            const ox = cx - baseWindX * halfDiag * 1.18 + perpX * cross;
            const oz = cz - baseWindZ * halfDiag * 1.18 + perpZ * cross;
            if (tool.traceRay(ox, oy, oz, baseWindX, -0.02, baseWindZ, 180, _spawnHitTmp))
            {
                const leadDist = h * (2.0 + rng() * 10.5);
                px = _spawnHitTmp[0] - baseWindX * leadDist;
                py = clamp(_spawnHitTmp[1] + 0.02 * leadDist, minY + 1.5 * h, maxY - 1.5 * h);
                pz = _spawnHitTmp[2] - baseWindZ * leadDist;
                foundHit = true;
                break;
            }
        }
    }

    if (!foundHit)
    {
        const cross = (rng() * 2.0 - 1.0) * halfDiag * 0.94;
        const back = halfDiag * (0.20 + rng() * 0.88);
        const yFrac = rng() < 0.70
            ? Math.pow(rng(), 0.95 + 0.30 * Math.min(1.8, dRel)) * clamp(curtainHeight * 1.55 * sizeHeightMod, 0.24, 0.90)
            : rng() * clamp(0.96 * sizeHeightMod, 0.48, 0.96);
        px = cx - baseWindX * back + perpX * cross;
        py = clamp(groundY + yFrac * activeSpanY, minY + 1.5 * h, maxY - 1.5 * h);
        pz = cz - baseWindZ * back + perpZ * cross;
    }

    // Coarse grains lag slightly below freestream wind velocity due to higher inertia (`Stokes >> 1`),
    // yet carry much greater kinetic energy `(1/2) m v^2`!
    const inertiaVelFactor = clamp(1.08 / (0.82 + 0.26 * Math.pow(dRel, 0.45)), 0.72, 1.18);
    const spd = (3.6 + 6.0 * windSpeed) * inertiaVelFactor * (0.84 + 0.32 * rng());
    const o = idx * 8;
    const rd = swarm.renderData;
    rd[o + 0] = px;
    rd[o + 1] = py;
    rd[o + 2] = pz;
    rd[o + 3] = -visScale; // negative = airborne, `abs(w)` = per-grain visual scale!
    rd[o + 4] = baseWindX * spd;
    rd[o + 5] = -0.04 * Math.min(2.0, dRel);
    rd[o + 6] = baseWindZ * spd;
    rd[o + 7] = clamp(0.10 + 0.14 * Math.min(2.0, dRel), 0.08, 0.42);

    swarm.sediment[idx] = h * 0.004 * rng();
    swarm.maxAlong[idx] = px * baseWindX + pz * baseWindZ;
    swarm.impactForce[idx] = 0.0;
    if (swarm.attached) swarm.attached[idx] = 0;
    swarm.age[idx] = 0;
    swarm.maxAge[idx] = 46 + ((rng() * 38) | 0);
}

/**
 * Advances the polydisperse 3D wind-sand particle swarm by `subSteps` physics ticks:
 *   - Each grain has a realistic random diameter `grainDiameterMm` (`0.06 .. 2.60 mm`)
 *     and mass `grainMassNorm ~ d^3`, governing Stokes drag relaxation, gravitational
 *     settling, saltation height, and chisel footprint `grainBrushR`.
 *   - Surface collisions evaluate physical impact force `F_impact` from grain mass,
 *     velocity impulse, and Finnie/Hertzian incidence angle against the local rock's
 *     critical hardness yield threshold `F_crit(H)` — sub-threshold impacts bounce
 *     harmlessly off hard concretions/caprock (`H >= 0.58`), while super-threshold
 *     impacts incise soft pockets, lenses, and windward flutes!
 */
export function stepLiveWindParticleSwarm(swarm, tool, options = {})
{
    const sdf = tool.sdf;
    const h = tool.h;
    const bounds = resolveGridBounds(sdf);
    const { minX, maxX, minY, maxY, minZ, maxZ } = bounds;
    const centerX = 0.5 * (minX + maxX);
    const centerZ = 0.5 * (minZ + maxZ);
    const spanY = Math.max(1.5, maxY - minY);
    const halfDiag = 0.5 * Math.hypot(maxX - minX, maxZ - minZ);

    const windSpeed = clamp(options.windSpeed ?? 0.74, 0.0, 1.5);
    const windErosionRate = clamp(options.windErosionRate ?? 1.10, 0.0, 1.5);
    const windAbrasion = clamp(options.windAbrasion ?? 1.15, 0.0, 1.5);
    const windDeflation = clamp(options.windDeflation ?? 0.72, 0.0, 1.5);
    const streamlining = clamp(options.windStreamlining ?? 0.80, 0.0, 1.0);
    const deposition = clamp(options.windDeposition ?? 0.25, 0.0, 1.5);
    const sandSupply = clamp(options.windSandSupply ?? 0.85, 0.0, 1.2);
    const curtainHeight = clamp(options.windCurtainHeight ?? 0.42, 0.03, 1.0);
    const fluting = clamp(options.windFluting ?? 0.72, 0.0, 1.0);
    const edgeProtection = clamp(options.edgeProtection ?? 0.62, 0.15, 1.0);
    const particleSizeMean = clamp(options.particleSizeMean ?? 0.35, 0.08, 1.80);
    const particleSizeSpread = clamp(options.particleSizeSpread ?? 0.72, 0.0, 1.0);
    const impactForceScale = clamp(options.impactForceScale ?? 1.0, 0.15, 2.50);
    const windTurbulence = clamp(options.windTurbulence ?? 0.28, 0.0, 1.0);
    const stepIndex = Number(options.stepIndex ?? 0);
    const seed = (options.seed ?? 4029) | 0;
    const subSteps = clamp(Math.round(options.subSteps ?? 2), 1, 6);
    const stepGain = options.stepGain ?? 1.0;

    const azDeg = options.windAzimuthDeg !== undefined
        ? Number(options.windAzimuthDeg)
        : effectiveWindAzimuthAtStep({
            windAzimuth: options.windAzimuth ?? 328,
            windShiftMode: options.windShiftMode ?? 0,
            windShiftRange: options.windShiftRange ?? 0,
            windShiftPeriod: options.windShiftPeriod ?? 720,
            seed
        }, stepIndex);

    const azRad = (azDeg * Math.PI) / 180;
    const baseWindX = Math.cos(azRad);
    const baseWindZ = Math.sin(azRad);
    const perpX = -baseWindZ;
    const perpZ = baseWindX;

    const rng = createRng((seed + Math.imul(stepIndex + 1, 7919) + 3571) | 0).float;
    const rd = swarm.renderData;
    const n = swarm.count;
    if (!swarm.attached || swarm.attached.length !== n) swarm.attached = new Uint8Array(n);
    if (!swarm.grainDiameterMm || swarm.grainDiameterMm.length !== n)
    {
        swarm.grainDiameterMm = new Float32Array(n);
        swarm.grainMassNorm = new Float32Array(n);
        swarm.grainVisualScale = new Float32Array(n);
        swarm.impactForce = new Float32Array(n);
        swarm.gustPhase = new Float32Array(n);
        swarm.initialized = false;
    }
    const attachedArr = swarm.attached;
    const diamArr = swarm.grainDiameterMm;
    const massArr = swarm.grainMassNorm;
    const visArr = swarm.grainVisualScale;
    const forceArr = swarm.impactForce;
    const gustArr = swarm.gustPhase;

    if (!swarm.initialized)
    {
        for (let i = 0; i < n; i++)
        {
            respawnParticleInWindStream(
                swarm, i, tool, bounds, h,
                baseWindX, baseWindZ, perpX, perpZ,
                curtainHeight, windSpeed, particleSizeMean, particleSizeSpread, rng
            );
            swarm.age[i] = (rng() * swarm.maxAge[i]) | 0;
        }
        swarm.lastMeanMm = particleSizeMean;
        swarm.lastSpread = particleSizeSpread;
        swarm.initialized = true;
    }
    else if (
        Math.abs((swarm.lastMeanMm ?? 0.35) - particleSizeMean) > 0.015 ||
        Math.abs((swarm.lastSpread ?? 0.72) - particleSizeSpread) > 0.025
    )
    {
        // Re-sample grain sizes immediately when the user adjusts Mean Grain Size or Size Spread!
        for (let i = 0; i < n; i++)
        {
            assignParticleGrainProperties(swarm, i, particleSizeMean, particleSizeSpread, rng);
            const o = i * 8;
            rd[o + 3] = rd[o + 3] < 0 ? -visArr[i] : Math.max(0.55, visArr[i]);
        }
        swarm.lastMeanMm = particleSizeMean;
        swarm.lastSpread = particleSizeSpread;
    }

    const amount = clamp(windErosionRate * windAbrasion * (0.30 + 0.70 * windSpeed), 0.0, 1.45);
    const surf = { d: 0, nx: 0, ny: 1, nz: 0 };
    const projPt = [0, 0, 0];
    const fluteScale = Math.max(h * 3.8, 0.95);
    let impactCount = 0;
    let thresholdBounces = 0;
    let impactForceSum = 0;
    let impactForceSamples = 0;
    let maxImpactForce = 0;

    for (let sub = 0; sub < subSteps; sub++)
    {
        const gustTime = stepIndex * 0.21 + sub * 0.09;
        for (let i = 0; i < n; i++)
        {
            const o = i * 8;
            let px = rd[o + 0];
            let py = rd[o + 1];
            let pz = rd[o + 2];
            let vx = rd[o + 4];
            let vy = rd[o + 5];
            let vz = rd[o + 6];

            swarm.age[i]++;
            const alongPos = px * baseWindX + pz * baseWindZ;
            if (alongPos > swarm.maxAlong[i]) swarm.maxAlong[i] = alongPos;
            const alongCenter = (px - centerX) * baseWindX + (pz - centerZ) * baseWindZ;
            if (
                swarm.age[i] >= swarm.maxAge[i] ||
                alongCenter > halfDiag * 1.15 ||
                alongPos < swarm.maxAlong[i] - halfDiag * 0.45 ||
                py < minY + 0.5 * h || py > maxY + spanY * 0.25
            )
            {
                respawnParticleInWindStream(
                    swarm, i, tool, bounds, h,
                    baseWindX, baseWindZ, perpX, perpZ,
                    curtainHeight, windSpeed, particleSizeMean, particleSizeSpread, rng
                );
                continue;
            }

            const dMm = diamArr[i] || 0.35;
            const dRel = dMm / 0.35;
            const massNorm = massArr[i] || 1.0;
            const visScale = visArr[i] || 1.0;

            // Stokes-number aerodynamic response: fine grains (`dRel < 0.7`) respond rapidly to
            // airflow & turbulence; coarse granules (`dRel > 1.4`) carry high ballistic inertia
            // and stronger gravitational settling!
            const dragRate = clamp(0.28 / Math.pow(dRel, 0.42), 0.11, 0.48);
            const inertiaVelFactor = clamp(1.08 / (0.82 + 0.26 * Math.pow(dRel, 0.45)), 0.72, 1.18);
            const targetSpd = (3.6 + 5.8 * windSpeed) * inertiaVelFactor;
            const gravSettle = 0.08 + 0.13 * Math.pow(dRel, 0.58);
            const gustCross = windTurbulence * (0.55 / (0.45 + 0.55 * dRel)) *
                Math.sin(gustArr[i] + gustTime + px * 0.38 + pz * 0.31) * targetSpd * 0.14;

            const inDomain = tool.insideInner(px, py, pz);
            if (!inDomain)
            {
                vx += ((baseWindX * targetSpd + perpX * gustCross) - vx) * dragRate;
                vy += (-gravSettle - vy) * 0.30;
                vz += ((baseWindZ * targetSpd + perpZ * gustCross) - vz) * dragRate;
                const dt = (h * 0.92) / Math.max(1.5, Math.hypot(vx, vy, vz));
                attachedArr[i] = 0;
                forceArr[i] *= 0.75;
                rd[o + 0] = px + vx * dt;
                rd[o + 1] = py + vy * dt;
                rd[o + 2] = pz + vz * dt;
                rd[o + 3] = -visScale;
                rd[o + 4] = vx;
                rd[o + 5] = vy;
                rd[o + 6] = vz;
                rd[o + 7] = clamp(0.08 + 0.35 * forceArr[i], 0.08, 0.45);
                continue;
            }

            tool.sampleSurface(px, py, pz, surf);
            let phi = surf.d;
            let nnx = surf.nx, nny = surf.ny, nnz = surf.nz;

            let isAttached = attachedArr[i] === 1;
            let justImpacted = false;
            let preImpactNormalSpd = 0;

            if (!isAttached && phi <= 0.52 * h)
            {
                // Ballistic quartz grain strikes windward rock face — record pre-impact normal
                // velocity `-v · n` BEFORE surface projection to compute physical impact impulse!
                preImpactNormalSpd = Math.max(0, -(vx * nnx + vy * nny + vz * nnz));
                tool.projectToSurface(px, py, pz, projPt);
                px = projPt[0];
                py = projPt[1];
                pz = projPt[2];
                tool.sampleSurface(px, py, pz, surf);
                phi = surf.d;
                nnx = surf.nx; nny = surf.ny; nnz = surf.nz;
                isAttached = true;
                justImpacted = true;
            }
            else if (isAttached && Math.abs(phi) > 2.4 * h)
            {
                isAttached = false;
            }

            vx += ((baseWindX * targetSpd + perpX * gustCross) - vx) * dragRate;
            vy += ((isAttached ? -0.06 * Math.pow(dRel, 0.35) : -gravSettle) - vy) * 0.20;
            vz += ((baseWindZ * targetSpd + perpZ * gustCross) - vz) * dragRate;

            if (isAttached)
            {
                const vn = vx * nnx + vy * nny + vz * nnz;
                if (vn < 0)
                {
                    if (!justImpacted) preImpactNormalSpd = Math.max(preImpactNormalSpd, -vn);
                    const remove = vn * (0.32 + 0.65 * streamlining);
                    vx -= nnx * remove;
                    vy -= nny * remove * 0.35;
                    vz -= nnz * remove;
                }
                vy = clamp(vy * 0.45, -targetSpd * 0.26, targetSpd * 0.26);
                if (Math.hypot(vx, vy, vz) < targetSpd * 0.22 || (vx * baseWindX + vz * baseWindZ) < 0.15)
                {
                    const side = ((px - centerX) * perpX + (pz - centerZ) * perpZ) >= 0 ? 1 : -1;
                    vx = (baseWindX * 0.42 + perpX * side * 0.90) * targetSpd;
                    vy *= 0.25;
                    vz = (baseWindZ * 0.42 + perpZ * side * 0.90) * targetSpd;
                }
            }

            if (isAttached && Math.abs(phi) <= 1.45 * h && amount > 0.002)
            {
                const windDotN = nnx * baseWindX + nnz * baseWindZ;
                const headOn = clamp(-windDotN, 0, 1);
                const tangential = Math.sqrt(Math.max(0, 1 - windDotN * windDotN));
                const steepness = Math.sqrt(Math.max(0, 1 - nny * nny));
                const exposure = Math.pow(headOn, 1.05) + streamlining * 0.72 * tangential * (0.30 + 0.70 * steepness);

                let shelter = 0;
                const sx0 = px + nnx * 0.55 * h;
                const sy0 = py + nny * 0.55 * h;
                const sz0 = pz + nnz * 0.55 * h;
                for (const backProbe of [3.5, 7.5])
                {
                    const upPhi = tool.sampleOnly(sx0 - baseWindX * backProbe * h, sy0, sz0 - baseWindZ * backProbe * h);
                    shelter = Math.max(shelter, 1.0 - smoothstep(-0.65 * h, 0.10 * h, upPhi));
                }

                // Heavy coarse grains detach sooner around lee shoulders due to higher Stokes inertia!
                const inertiaDetachBias = clamp((dRel - 1.0) * 0.10, -0.04, 0.14);
                let detachAfterExchange =
                    windDotN > (0.36 - inertiaDetachBias) ||
                    (shelter >= 0.72 && rng() < 0.35) ||
                    (windDotN > 0.18 && shelter > 0.36 && rng() < 0.28);

                // Topographic groove steering: pull sliding grain into concave windward grooves & soft seams
                const crossProbeL = tool.sampleOnly(px - perpX * h, py, pz - perpZ * h);
                const crossProbeR = tool.sampleOnly(px + perpX * h, py, pz + perpZ * h);
                const groovePull = clamp((crossProbeR - crossProbeL) / (2 * h), -0.55, 0.55);
                vx += perpX * groovePull * targetSpd * 0.26;
                vz += perpZ * groovePull * targetSpd * 0.26;

                const vMag = Math.hypot(vx, vy, vz);
                const spdNorm = clamp(vMag / 8.5, 0.18, 1.65);
                const normExp = clamp(exposure * (1.0 - shelter * 0.78), 0.04, 1.0);
                const capacity = h * (2.60 + 4.80 * amount) * spdNorm * (0.35 + exposure) * (0.75 + 0.25 * Math.min(2.2, dRel));
                let sed = swarm.sediment[i] * Math.max(0.14, 0.70 - 0.38 * windDeflation);

                // -----------------------------------------------------------------
                // Physical Surface Impact Force (`F_impact`) vs Rock Yield (`F_crit`)
                //   Combines grain mass impulse (`m^0.36 ~ d^1.08`), kinetic speed
                //   scaling (`v^1.25`), Hertzian normal strike impulse (`preImpactNormalSpd`),
                //   and Finnie oblique micro-cutting shear!
                // -----------------------------------------------------------------
                const massImpulse = Math.pow(massNorm, 0.36);
                const normalImpulse = justImpacted
                    ? clamp(preImpactNormalSpd / Math.max(1.8, targetSpd), 0.22, 1.35)
                    : (0.36 + 0.64 * headOn);
                const obliqueShear = streamlining * tangential * (0.30 + 0.70 * steepness);
                const rawImpactForce =
                    impactForceScale *
                    massImpulse *
                    Math.pow(clamp(vMag / 6.8, 0.18, 1.85), 1.25) *
                    (0.58 * normalImpulse + 0.52 * obliqueShear) *
                    (1.0 - shelter * 0.78) *
                    (justImpacted ? 1.28 : 1.0);

                forceArr[i] = rawImpactForce;
                impactForceSum += rawImpactForce;
                impactForceSamples++;
                if (rawImpactForce > maxImpactForce) maxImpactForce = rawImpactForce;
                const forceGlow01 = clamp(0.28 + 0.72 * (rawImpactForce / 2.15), 0.22, 1.0);

                // Ground-toe lee sand settling ONLY (never bulges vertical rock walls!)
                const isGroundToe = (py - minY) < 2.2 * h && nny > 0.78;
                if ((shelter > 0.42 || windDotN > 0.20) && isGroundToe && deposition > 0.02 && sed > capacity * 0.32)
                {
                    const dep = Math.min(sed, sed * 0.24 * deposition) * stepGain;
                    if (dep > 1e-7)
                    {
                        const app = tool.applyBrushAt(px, py, pz, -dep, 1.16, normExp, -1);
                        sed = Math.max(0, sed + app);
                    }
                    rd[o + 3] = Math.max(0.54, visScale * 0.85);
                    rd[o + 7] = clamp(0.30 + sed / (h * 0.2), 0.2, 0.78);
                }
                else if (exposure > 0.05 && shelter < 0.72 && sed < capacity)
                {
                    const hard = tool.rockHardnessAt(px, py, pz);
                    // Critical Hertzian/Finnie fracture yield threshold of the local rock!
                    // Soft shale (`H ~ 0.10`) yields at `F_crit ~ 0.03`; hard concretions &
                    // quartzose caprock (`H ~ 0.82`) require `F_crit ~ 0.78+` so light/medium
                    // grains bounce off without scratching!
                    const yieldCrit = 0.025 + 1.12 * Math.pow(hard, 2.35);

                    if (rawImpactForce <= yieldCrit)
                    {
                        thresholdBounces++;
                        tool.stampExposureAt(px, py, pz, normExp * 0.5);
                        // Hard-rock elastic rebound: coarse grains striking hard ledges (`H > 0.62`)
                        // bounce off with physical restitution back into the saltation curtain!
                        if (justImpacted && hard > 0.62 && dRel > 0.95 && rng() < 0.44)
                        {
                            detachAfterExchange = true;
                        }
                    }
                    else
                    {
                        const excessForce = rawImpactForce - yieldCrit * 0.72;
                        const along = px * baseWindX + pz * baseWindZ;
                        const across = px * perpX + pz * perpZ;
                        const fluteRaw = scalarField3D(
                            across * 0.82,
                            py * 0.48,
                            along * 0.16,
                            { seed: seed + 1259, scale: fluteScale, octaves: 2 }
                        );
                        const channelFocus = 0.58 + 1.05 * fluting * smoothstep(-0.35, 0.55, fluteRaw);

                        const heightN = clamp((py - minY) / spanY, 0, 1);
                        const curtainBoost = 1.0 + 1.35 * (1.0 - smoothstep(0.02, curtainHeight, heightN));

                        const conv = tool.convexityAt(px, py, pz, phi);
                        let edgeGuard = 1.0;
                        if (conv > 0.06)
                        {
                            const k = clamp((conv - 0.06) * 1.35, 0, 1);
                            const ep = edgeProtection * (0.45 + 0.75 * hard);
                            edgeGuard = Math.exp(-ep * 2.8 * k) * (1.0 - ep * 0.65 * k);
                        }
                        else if (conv < -0.04)
                        {
                            edgeGuard = 1.0 + 0.48 * clamp((-conv - 0.04) * 0.9, 0, 1);
                        }

                        const dBack = tool.sampleOnly(px - nnx * 3.2 * h, py - nny * 3.2 * h, pz - nnz * 3.2 * h);
                        const thinGuard = 1.0 - smoothstep(-1.15 * h, -0.22 * h, dBack);

                        if (thinGuard > 0.01)
                        {
                            const stepScaleM = Math.min(h, 0.165);
                            // Grain-diameter-scaled chisel footprint (`1.30` voxels for fine silt/sand
                            // micro-grooves up to `2.12` voxels for coarse granule impact gouges!)
                            const grainBrushR = clamp(BRUSH_R * (0.76 + 0.24 * Math.pow(dRel, 0.45)), 1.30, 2.12);
                            const erode =
                                stepScaleM *
                                0.142 *
                                (0.25 + amount) *
                                excessForce *
                                channelFocus *
                                curtainBoost *
                                (0.35 + 0.65 * sandSupply) *
                                (0.55 + 0.45 * windDeflation) *
                                edgeGuard *
                                thinGuard *
                                stepGain;

                            const rawDelta = Math.min(erode, Math.max(0, capacity - sed) * 2.2);
                            if (rawDelta > 1e-7)
                            {
                                const app = tool.applyBrushAt(px, py, pz, rawDelta, grainBrushR, normExp, hard);
                                if (app > 0)
                                {
                                    sed += app * 0.16;
                                    impactCount++;
                                }
                            }
                            else
                            {
                                tool.stampExposureAt(px, py, pz, normExp);
                            }
                        }
                    }
                    rd[o + 3] = Math.max(0.55, visScale * (justImpacted ? 1.18 : 1.0));
                    rd[o + 7] = forceGlow01;
                }

                swarm.sediment[i] = sed;

                if (detachAfterExchange)
                {
                    isAttached = false;
                    const restitution = 0.24 + 0.16 * Math.min(1.8, dRel);
                    vx = (baseWindX + nnx * restitution) * targetSpd;
                    vy = vy * 0.35 + nny * (0.38 + 0.15 * restitution);
                    vz = (baseWindZ + nnz * restitution) * targetSpd;
                    const stepDist = h * 0.95;
                    const vl = Math.hypot(vx, vy, vz) || 1;
                    px += (vx / vl) * stepDist;
                    py += (vy / vl) * stepDist;
                    pz += (vz / vl) * stepDist;
                    rd[o + 3] = -visScale;
                }
                else
                {
                    const vnAfter = vx * nnx + vy * nny + vz * nnz;
                    if (vnAfter < 0)
                    {
                        vx -= nnx * vnAfter;
                        vy -= nny * vnAfter;
                        vz -= nnz * vnAfter;
                    }
                    const stepDist = h * 0.78 * clamp(spdNorm, 0.55, 1.45);
                    const vl = Math.hypot(vx, vy, vz) || 1;
                    let qx = px + (vx / vl) * stepDist;
                    let qy = py + (vy / vl) * stepDist;
                    let qz = pz + (vz / vl) * stepDist;
                    if (tool.insideInner(qx, qy, qz))
                    {
                        const qPhi = tool.sampleOnly(qx, qy, qz);
                        if (Math.abs(qPhi) < 2.4 * h)
                        {
                            tool.projectToSurface(qx, qy, qz, projPt);
                            qx = projPt[0];
                            qy = projPt[1];
                            qz = projPt[2];
                            if (Math.hypot(qx - px, qy - py, qz - pz) < 0.16 * h)
                            {
                                respawnParticleInWindStream(
                                    swarm, i, tool, bounds, h,
                                    baseWindX, baseWindZ, perpX, perpZ,
                                    curtainHeight, windSpeed, particleSizeMean, particleSizeSpread, rng
                                );
                                continue;
                            }
                        }
                        else
                        {
                            isAttached = false;
                            rd[o + 3] = -visScale;
                        }
                    }
                    else
                    {
                        isAttached = false;
                        rd[o + 3] = -visScale;
                    }
                    px = qx;
                    py = qy;
                    pz = qz;
                }
            }
            else
            {
                const vl = Math.hypot(vx, vy, vz) || 1;
                const stepDist = h * 0.88 * clamp(vl / 6.0, 0.60, 1.50);
                const qx = px + (vx / vl) * stepDist;
                const qy = py + (vy / vl) * stepDist;
                const qz = pz + (vz / vl) * stepDist;
                if (tool.insideInner(qx, qy, qz) && tool.sampleOnly(qx, qy, qz) <= 0.36 * h)
                {
                    tool.projectToSurface(qx, qy, qz, projPt);
                    px = projPt[0];
                    py = projPt[1];
                    pz = projPt[2];
                    isAttached = true;
                }
                else
                {
                    px = qx;
                    py = qy;
                    pz = qz;
                    isAttached = false;
                }
                forceArr[i] *= 0.80;
                rd[o + 3] = isAttached ? Math.max(0.55, visScale) : -visScale;
                rd[o + 7] = clamp(0.14 + 0.40 * (forceArr[i] / 2.0), 0.12, 0.65);
            }

            attachedArr[i] = isAttached ? 1 : 0;
            rd[o + 0] = px;
            rd[o + 1] = py;
            rd[o + 2] = pz;
            rd[o + 4] = vx;
            rd[o + 5] = vy;
            rd[o + 6] = vz;
        }
    }

    // Aggregate live grain-size & impact-force telemetry for UI readout and validation
    let minD = Infinity, maxD = 0, sumD = 0;
    for (let i = 0; i < n; i++)
    {
        const d = diamArr[i];
        if (d < minD) minD = d;
        if (d > maxD) maxD = d;
        sumD += d;
    }
    const meanImpactForce = impactForceSamples > 0 ? impactForceSum / impactForceSamples : 0;
    swarm.stats = {
        minGrainMm: Number.isFinite(minD) ? minD : particleSizeMean,
        meanGrainMm: n > 0 ? sumD / n : particleSizeMean,
        maxGrainMm: maxD > 0 ? maxD : particleSizeMean,
        meanImpactForce,
        maxImpactForce,
        thresholdBounces,
        impactCount
    };

    swarm.activeCount = n;
    return {
        azimuthDeg: azDeg,
        impactCount,
        thresholdBounces,
        meanImpactForce,
        maxImpactForce,
        meanGrainMm: swarm.stats.meanGrainMm,
        maxGrainMm: swarm.stats.maxGrainMm
    };
}

// =============================================================================
// 5. Batch Streamline Solver (`runWindStreamlineBatch` & `erodeSdfWithWind`)
//    Used by offline bakes, `+12 Steps`, and headless validation tests.
// =============================================================================

export function runWindStreamlineBatch(tool, options = {})
{
    const swarm = options._swarm || createLiveWindParticleSwarm(Math.max(240, (options.particles ?? 96) * 8));
    const res = stepLiveWindParticleSwarm(swarm, tool, {
        ...options,
        subSteps: options.subSteps ?? 3,
        stepGain: options.stepGain ?? 1.35
    });

    // Periodically maintain Eikonal `|∇φ| = 1` inside incised channels while pinning untouched rock
    const stepIndex = Number(options.stepIndex ?? 0);
    if (stepIndex % 8 === 7)
    {
        tool.redistance(4.5, 1);
    }

    // Build sample streamlines from active surface-hugging particles if requested
    const streamlines = [];
    if (options.captureTrails !== false)
    {
        const rd = swarm.renderData;
        const maxT = options.maxCapturedTrails ?? 12;
        const stride = Math.max(1, Math.floor(swarm.count / maxT));
        for (let i = 0; i < swarm.count && streamlines.length < maxT; i += stride)
        {
            const o = i * 8;
            const px = rd[o], py = rd[o + 1], pz = rd[o + 2];
            const vx = rd[o + 4], vy = rd[o + 5], vz = rd[o + 6];
            const vl = Math.hypot(vx, vy, vz) || 1;
            const stepL = tool.h * 1.4;
            streamlines.push([
                { x: px - (vx / vl) * stepL, y: py - (vy / vl) * stepL, z: pz - (vz / vl) * stepL, speedNorm: 0.55, lee: false },
                { x: px, y: py, z: pz, speedNorm: 0.72, lee: false },
                { x: px + (vx / vl) * stepL, y: py + (vy / vl) * stepL, z: pz + (vz / vl) * stepL, speedNorm: 0.68, lee: false }
            ]);
        }
    }

    return {
        streamlines,
        hitCount: res.impactCount,
        azimuthDeg: res.azimuthDeg
    };
}

export function erodeSdfWithWind(sdf, options = {})
{
    const amount = clamp(options.amount ?? 0.75, 0.02, 1.45);
    const { h } = resolveGridShape(sdf);
    const tool = createPersistentSdfProcessTool(sdf, {
        ...options,
        maxCarveDepth: h * (4.5 + 3.5 * amount),
        maxDepositDepth: h * 1.1
    });
    tool.bakeStructuralHardnessBand();

    const swarm = createLiveWindParticleSwarm(1400);
    const batches = Math.max(12, Math.round(28 * amount));
    for (let b = 0; b < batches; b++)
    {
        stepLiveWindParticleSwarm(swarm, tool, {
            ...options,
            windErosionRate: amount,
            windAbrasion: 1.15,
            windSpeed: options.windSpeed ?? 0.78,
            stepIndex: b,
            subSteps: 3,
            stepGain: 1.5
        });
        if (b % 6 === 5) tool.redistance(4.5, 1);
    }
    tool.redistance(4.5, 1);
    return sdf;
}

export const erodeSdfWithWindParticles = erodeSdfWithWind;
