// =============================================================================
// RockSdfRainErosion.js — True 3D Pure-SDF Rain & Hydraulic Runoff Erosion
// for RockFormation 2.0 ONLY
//
// Ported from eosclient0001-rgb/Frontier@5079e133744eef7bb3a8bd22cab148d1fc4e3325:
//   - `src/geology/rain-erosion.js` (`erodeSdfWithRain`, `meanderTangentDirection3D`)
//   - `src/erosion/terrain-stack-presets.js` (`LAYER_OPERATION_SPECS['hydraulic-erosion']`)
//   - `src/erosion/erosion-shaders.js` (`PARTICLE_RENDER_VERT` `species == 0`)
//
// Enhanced with persistent 60 FPS 3D raindrop/runoff particle swarm, polydisperse
// Marshall-Palmer storm droplet sizes, kinetic raindrop splash impulse, overhang
// drip-line waterfalls (zero upward ceiling tunneling), 3D dendritic Y-tributary
// rill convergence, and full 6-mode heterogeneous 3D rock hardness integration.
// =============================================================================

import {
    clamp,
    smoothstep,
    createRng,
    fbm3D
} from './Core/SpatialNoise3D.js';
import {
    createPersistentSdfProcessTool
} from './RockSdfWindErosion.js';

const RAIN_BRUSH_R = 1.44; // Crisp sub-voxel V-rill footprint (`5079e133` C2 kernel)

function resolveGridBounds(sdf)
{
    const nx = sdf.nx ?? sdf.gx;
    const ny = sdf.ny ?? sdf.gy;
    const nz = sdf.nz ?? sdf.gz;
    const h = sdf.voxelSize;
    if (sdf.bounds) return sdf.bounds;
    const minX = sdf.originX ?? 0;
    const minY = sdf.originY ?? 0;
    const minZ = sdf.originZ ?? 0;
    return {
        minX,
        minY,
        minZ,
        maxX: minX + (nx - 1) * h,
        maxY: minY + (ny - 1) * h,
        maxZ: minZ + (nz - 1) * h
    };
}

// =============================================================================
// 1. `5079e133` 3D Tangent-Plane Meander, Dendritic Rill Basins & Polydisperse Drops
// =============================================================================

/**
 * Evaluates a Nyquist-clamped 3D dendritic catchment potential `[0 .. 1]` where
 * higher values represent rill/gully thalwegs and lower values represent smooth
 * interfluve ribs:
 *   - Upper slopes (`relY` high) activate finer first-order rill branches (`kMed`)
 *   - Descending elevation (`wy`) warps tributaries laterally so adjacent rills
 *     coalesce into deeper master cliff gullies (`kCoarse`)!
 */
export function evalDendriticRillPotential3D(wx, wy, wz, relY, h, seedSalt)
{
    const salt = (seedSalt | 0) || 0x45d9f3b;
    const kCoarse = 1.0 / Math.max(h * 11.0, 1.45);
    const kMed = 1.0 / Math.max(h * 6.2, 0.72);

    // Lateral domain warp evolves gently with elevation `wy` so upper rills merge going downhill
    const warpX = fbm3D(wx * kCoarse * 0.65, wy * kCoarse * 0.42, wz * kCoarse * 0.65, 2, (salt ^ 0x27d4eb2f) | 0);
    const warpZ = fbm3D(wx * kCoarse * 0.65 + 7.3, wy * kCoarse * 0.42 - 4.1, wz * kCoarse * 0.65 - 5.7, 2, (salt ^ 0x165667b1) | 0);

    const qx = wx + warpX * (0.55 + 0.55 * (1.0 - relY));
    const qz = wz + warpZ * (0.55 + 0.55 * (1.0 - relY));

    // Ridged-valley conversion (`1 - |fbm|`) creates sharp V-thalwegs separated by broad smooth interfluves!
    const nCoarse = fbm3D(qx * kCoarse, wy * kCoarse * 0.28, qz * kCoarse, 2, salt);
    const vCoarse = 1.0 - Math.min(1.0, Math.abs(nCoarse) * 2.15);

    const nMed = fbm3D(qx * kMed + vCoarse * 0.65, wy * kMed * 0.32, qz * kMed - vCoarse * 0.65, 2, (salt ^ 0x5bf03635) | 0);
    const vMed = 1.0 - Math.min(1.0, Math.abs(nMed) * 2.25);

    const tribWeight = 0.28 + 0.54 * clamp(relY, 0, 1);
    return clamp(0.62 * vCoarse * vCoarse + tribWeight * vMed * vMed, 0.0, 1.0);
}

/**
 * Deflects a tangent-plane steepest-descent vector `(sx, sy, sz)` laterally across
 * the 3D rock face using multi-scale 3D lithologic curl + micro-bounce (`5079e133`
 * `meanderTangentDirection3D`).
 */
export function meanderTangentDirection3D(
    wx, wy, wz,
    nnx, nny, nnz,
    sx, sy, sz,
    sinSlope,
    seedSalt,
    jitter,
    meanderStrength,
    out
)
{
    let cx = nny * sz - nnz * sy;
    let cy = nnz * sx - nnx * sz;
    let cz = nnx * sy - nny * sx;
    const cl = Math.hypot(cx, cy, cz);
    if (cl < 1e-8)
    {
        out[0] = sx;
        out[1] = sy;
        out[2] = sz;
        return out;
    }
    cx /= cl;
    cy /= cl;
    cz /= cl;

    const salt = (seedSalt | 0) || 0x45d9f3b;
    const mCoarse = fbm3D(wx * 0.34, wy * 0.28, wz * 0.34, 2, salt);
    const mMed = fbm3D(
        wx * 0.86 + mCoarse * 1.15,
        wy * 0.72 - mCoarse * 0.80,
        wz * 0.86 - mCoarse * 1.05,
        2,
        (salt ^ 0x5bf03635) | 0
    );

    const strength = clamp(meanderStrength ?? 0.68, 0.0, 1.25);
    const slopeMod = (1.08 - 0.42 * clamp(sinSlope, 0, 1)) * strength;
    const theta = clamp((0.36 * mCoarse + 0.24 * mMed + jitter) * slopeMod, -0.76, 0.76);
    const ct = Math.cos(theta);
    const st = Math.sin(theta);
    out[0] = sx * ct + cx * st;
    out[1] = sy * ct + cy * st;
    out[2] = sz * ct + cz * st;
    return out;
}

/**
 * Samples a realistic polydisperse raindrop diameter (in mm) around `meanMm`
 * (`0.45 .. 4.50 mm`, default `1.85 mm`):
 *   - `spread = 0.0` -> uniform monodisperse drops
 *   - `spread = 0.68` -> natural Marshall-Palmer / log-normal storm spectrum
 *     spanning fine drizzle (`~0.55 mm`) to heavy convective drops (`~4.2 mm`).
 */
export function sampleRaindropDiameterMm(meanMm, spread, rng)
{
    const mu = clamp(meanMm ?? 1.85, 0.45, 4.50);
    const sp = clamp(spread ?? 0.68, 0.0, 1.0);
    if (sp <= 1e-4) return mu;

    const zNorm = ((rng() + rng() + rng() + rng()) - 2.0) * 1.73205;
    const sigma = sp * 0.56;
    const dMm = mu * Math.exp(zNorm * sigma - 0.32 * sigma * sigma);
    return clamp(dMm, 0.38, 5.20);
}

// =============================================================================
// 2. Persistent Live 3D Raindrop & Surface Runoff Swarm (`2,400` packets)
// =============================================================================

export function createLiveRainDropletSwarm(count = 2400)
{
    const n = clamp(Math.round(count), 64, 8192);
    return {
        count: n,
        renderData: new Float32Array(n * 8),
        water: new Float32Array(n),
        speed: new Float32Array(n),
        sediment: new Float32Array(n),
        dirX: new Float32Array(n),
        dirY: new Float32Array(n),
        dirZ: new Float32Array(n),
        dropDiameterMm: new Float32Array(n),
        dropMassNorm: new Float32Array(n),
        dropVisualScale: new Float32Array(n),
        attached: new Uint8Array(n),
        flowAge: new Uint16Array(n),
        age: new Uint16Array(n),
        maxAge: new Uint16Array(n),
        lastMeanMm: 1.85,
        lastSpread: 0.68,
        stats: {
            minDropMm: 1.85,
            meanDropMm: 1.85,
            maxDropMm: 1.85,
            fallingDropCount: 0,
            activeRunoffCount: 0,
            dripDetachments: 0,
            meanStreamPower: 0,
            maxStreamPower: 0,
            impactCount: 0
        },
        initialized: false,
        activeCount: 0
    };
}

const _rainHitTmp = [0, 0, 0];

function assignRaindropProperties(swarm, idx, meanMm, spread, rng)
{
    const dMm = sampleRaindropDiameterMm(meanMm, spread, rng);
    const dRel = dMm / 1.85;
    const massNorm = clamp(dRel * dRel * dRel, 0.02, 24.0);
    const visScale = clamp(0.52 + 0.48 * Math.pow(dRel, 0.58), 0.48, 2.25);

    swarm.dropDiameterMm[idx] = dMm;
    swarm.dropMassNorm[idx] = massNorm;
    swarm.dropVisualScale[idx] = visScale;
}

function respawnRaindropInSky(
    swarm, idx, tool, bounds, h,
    rainIntensity, meanMm, spread,
    slantDirX, slantDirZ, rainSlant,
    headwaterFlow, rng
)
{
    const { minX, maxX, minY, maxY, minZ, maxZ } = bounds;
    const margin = 1.6 * h;
    const spanX = Math.max(1.0, (maxX - margin) - (minX + margin));
    const spanZ = Math.max(1.0, (maxZ - margin) - (minZ + margin));
    const spanY = Math.max(1.2, maxY - minY);
    const skyTopY = maxY - 1.2 * h;
    const skyCeilingY = maxY + Math.max(1.45, spanY * 0.48);

    assignRaindropProperties(swarm, idx, meanMm, spread, rng);
    const dMm = swarm.dropDiameterMm[idx];
    const dRel = dMm / 1.85;
    const visScale = swarm.dropVisualScale[idx];

    const vTerm = clamp((9.65 - 10.3 * Math.exp(-0.58 * dMm)) * (0.78 + 0.28 * rainIntensity), 2.8, 10.2);
    const slantSpeed = vTerm * clamp(rainSlant, 0.0, 0.85) * 0.48;
    const rayDx = slantSpeed * slantDirX;
    const rayDy = -vTerm;
    const rayDz = slantSpeed * slantDirZ;
    const rayLen = Math.hypot(rayDx, rayDy, rayDz) || 1.0;

    let px = 0, py = skyTopY, pz = 0;
    let foundHit = false;
    const aimAtRock = tool && ((idx % 5) !== 0); // 80% targeted onto 3D rock catchment, 20% full-height 3D rain curtain

    if (aimAtRock)
    {
        for (let attempt = 0; attempt < 5; attempt++)
        {
            const tx = (minX + margin) + rng() * spanX;
            const tz = (minZ + margin) + rng() * spanZ;
            if (tool.traceRay(tx, skyTopY, tz, rayDx / rayLen, rayDy / rayLen, rayDz / rayLen, 190, _rainHitTmp))
            {
                const leadDist = h * (2.2 + Math.pow(rng(), 1.35) * 28.0);
                px = clamp(_rainHitTmp[0] - (rayDx / rayLen) * leadDist, minX - 0.10 * spanX, maxX + 0.10 * spanX);
                py = clamp(_rainHitTmp[1] - (rayDy / rayLen) * leadDist, minY + 2.0 * h, skyCeilingY);
                pz = clamp(_rainHitTmp[2] - (rayDz / rayLen) * leadDist, minZ - 0.10 * spanZ, maxZ + 0.10 * spanZ);
                foundHit = true;
                break;
            }
        }
    }

    if (!foundHit)
    {
        px = (minX - 0.06 * spanX) + rng() * (spanX * 1.12);
        pz = (minZ - 0.06 * spanZ) + rng() * (spanZ * 1.12);
        py = minY + (0.16 + 0.84 * rng()) * (skyCeilingY - minY);
    }

    const o = idx * 8;
    const rd = swarm.renderData;
    rd[o + 0] = px;
    rd[o + 1] = py;
    rd[o + 2] = pz;
    rd[o + 3] = -visScale;
    rd[o + 4] = rayDx;
    rd[o + 5] = rayDy;
    rd[o + 6] = rayDz;
    rd[o + 7] = 0.0;

    swarm.water[idx] = clamp((0.55 + 0.45 * rainIntensity) * (0.48 + 0.52 * Math.pow(dRel, 1.25)) + 0.35 * headwaterFlow, 0.15, 2.40);
    swarm.speed[idx] = 0.34;
    swarm.sediment[idx] = 0.0;
    swarm.dirX[idx] = 0.0;
    swarm.dirY[idx] = 0.0;
    swarm.dirZ[idx] = 0.0;
    swarm.attached[idx] = 0;
    swarm.flowAge[idx] = 0;
    swarm.age[idx] = 0;
    swarm.maxAge[idx] = 74 + ((rng() * 58) | 0);
}

/**
 * Advances the persistent 3D rain & hydraulic runoff swarm by `subSteps` physics ticks.
 */
export function stepLiveRainDropletSwarm(swarm, tool, options = {})
{
    const sdf = tool.sdf;
    const h = tool.h;
    const bounds = resolveGridBounds(sdf);
    const { minX, maxX, minY, maxY, minZ, maxZ } = bounds;
    const spanY = Math.max(1.5, maxY - minY);

    const rainIntensity = clamp(options.rainIntensity ?? 0.76, 0.0, 1.5);
    const erosionStrength = clamp(options.erosionStrength ?? 0.85, 0.0, 1.5);
    const sedimentCapacity = clamp(options.sedimentCapacity ?? 0.85, 0.05, 1.6);
    const depositionRate = clamp(options.depositionRate ?? 0.36, 0.0, 1.5);
    const evaporation = clamp(options.evaporation ?? 0.14, 0.01, 0.80);
    const headwaterFlow = clamp(options.headwaterFlow ?? 0.28, 0.0, 1.2);
    const rillMeander = clamp(options.rillMeander ?? 0.68, 0.0, 1.2);
    const rillConvergence = clamp(options.rillConvergence ?? 0.76, 0.0, 1.2);
    const edgeProtection = clamp(options.edgeProtection ?? 0.72, 0.0, 1.0);
    const hardnessRespect = clamp(options.hardnessRespect ?? 0.88, 0.0, 1.0);
    const dropletSizeMean = clamp(options.dropletSizeMean ?? 1.85, 0.45, 4.50);
    const dropletSizeSpread = clamp(options.dropletSizeSpread ?? 0.68, 0.0, 1.0);
    const rainSlant = clamp(options.rainSlant ?? 0.14, 0.0, 0.85);
    const rainAzDeg = Number(options.rainAzimuth ?? options.windAzimuth ?? 328);
    const groundY = Number.isFinite(options.groundY) ? options.groundY : Math.max(minY + 1.4 * h, -0.02);

    const stepIndex = Number(options.stepIndex ?? 0);
    const seed = (options.seed ?? 4029) | 0;
    const subSteps = clamp(Math.round(options.subSteps ?? 3), 1, 6);
    const stepGain = options.stepGain ?? 1.0;

    const azRad = (rainAzDeg * Math.PI) / 180;
    const slantDirX = Math.cos(azRad);
    const slantDirZ = Math.sin(azRad);

    const rng = createRng((seed + Math.imul(stepIndex + 1, 104729) + 6151) | 0).float;
    const meanderSalt = (seed ^ 0x6a09e667) | 0;

    const n = swarm.count;
    const rd = swarm.renderData;
    const waterArr = swarm.water;
    const speedArr = swarm.speed;
    const sedArr = swarm.sediment;
    const dirXArr = swarm.dirX;
    const dirYArr = swarm.dirY;
    const dirZArr = swarm.dirZ;
    const diamArr = swarm.dropDiameterMm;
    const massArr = swarm.dropMassNorm;
    const visArr = swarm.dropVisualScale;
    const attachedArr = swarm.attached;
    const flowAgeArr = swarm.flowAge;

    if (!swarm.initialized)
    {
        for (let i = 0; i < n; i++)
        {
            respawnRaindropInSky(
                swarm, i, tool, bounds, h,
                rainIntensity, dropletSizeMean, dropletSizeSpread,
                slantDirX, slantDirZ, rainSlant, headwaterFlow, rng
            );
            swarm.age[i] = (rng() * swarm.maxAge[i]) | 0;
        }
        swarm.lastMeanMm = dropletSizeMean;
        swarm.lastSpread = dropletSizeSpread;
        swarm.initialized = true;
    }
    else if (
        Math.abs((swarm.lastMeanMm ?? 1.85) - dropletSizeMean) > 0.04 ||
        Math.abs((swarm.lastSpread ?? 0.68) - dropletSizeSpread) > 0.03
    )
    {
        for (let i = 0; i < n; i++)
        {
            assignRaindropProperties(swarm, i, dropletSizeMean, dropletSizeSpread, rng);
            const o = i * 8;
            rd[o + 3] = rd[o + 3] < 0 ? -visArr[i] : Math.max(0.55, visArr[i]);
        }
        swarm.lastMeanMm = dropletSizeMean;
        swarm.lastSpread = dropletSizeSpread;
    }

    // Per-packet scaling keeps 1,800 live droplets smooth at 60 FPS while matching geological meter budgets!
    const packetScale = clamp(240.0 / n, 0.05, 1.0);
    const stepLen = 0.78 * h;
    const stepScaleM = Math.min(h, 0.165);
    const inertia = 0.20;
    const capacityK = 3.6 * sedimentCapacity * packetScale;
    const erodeRate = 0.32 * erosionStrength * (0.35 + 0.65 * rainIntensity);
    const depFrac = 0.34 * depositionRate;
    const evapPerTick = clamp(0.004 + 0.022 * evaporation, 0.002, 0.042);
    const maxCarvePerTick = 0.042 * stepScaleM * (0.30 + erosionStrength) * stepGain;
    const minSlopeCapacity = 0.010 * packetScale;

    const surf = { d: 0, nx: 0, ny: 1, nz: 0 };
    const projPt = [0, 0, 0];
    const meanderVec = [0, 0, 0];

    let impactCount = 0;
    let dripDetachments = 0;
    let streamPowerSum = 0;
    let streamPowerSamples = 0;
    let maxStreamPower = 0;

    for (let sub = 0; sub < subSteps; sub++)
    {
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
            let isAttached = attachedArr[i] === 1;
            const airPadX = Math.max(2.0 * h, (maxX - minX) * 0.14);
            const airPadZ = Math.max(2.0 * h, (maxZ - minZ) * 0.14);
            const outOfBounds = isAttached
                ? (
                    py < minY + 0.6 * h ||
                    px < minX + 1.2 * h || px > maxX - 1.2 * h ||
                    pz < minZ + 1.2 * h || pz > maxZ - 1.2 * h
                )
                : (
                    py < minY + 0.45 * h ||
                    px < minX - airPadX || px > maxX + airPadX ||
                    pz < minZ - airPadZ || pz > maxZ + airPadZ
                );
            if (swarm.age[i] >= swarm.maxAge[i] || outOfBounds)
            {
                respawnRaindropInSky(
                    swarm, i, tool, bounds, h,
                    rainIntensity, dropletSizeMean, dropletSizeSpread,
                    slantDirX, slantDirZ, rainSlant, headwaterFlow, rng
                );
                continue;
            }

            const dMm = diamArr[i] || 1.85;
            const massNorm = massArr[i] || 1.0;
            const visScale = visArr[i] || 1.0;

            // -----------------------------------------------------------------
            // PHASE A: Airborne Falling Raindrop / Overhang Waterfall Drip
            // -----------------------------------------------------------------
            if (!isAttached)
            {
                const vTerm = clamp((9.65 - 10.3 * Math.exp(-0.58 * dMm)) * (0.78 + 0.28 * rainIntensity), 2.8, 10.2);
                const slantSpeed = vTerm * rainSlant * 0.48;
                vx += (slantDirX * slantSpeed - vx) * 0.25;
                vy = Math.max(-vTerm * 1.08, vy - 1.65);
                vz += (slantDirZ * slantSpeed - vz) * 0.25;

                const vFall = Math.hypot(vx, vy, vz) || 1.0;
                const fallStep = py > maxY ? (h * 1.32) : (h * 0.88);
                const nxP = px + (vx / vFall) * fallStep;
                const nyP = py + (vy / vFall) * fallStep;
                const nzP = pz + (vz / vFall) * fallStep;

                if (nyP <= groundY + 0.45 * h)
                {
                    respawnRaindropInSky(
                        swarm, i, tool, bounds, h,
                        rainIntensity, dropletSizeMean, dropletSizeSpread,
                        slantDirX, slantDirZ, rainSlant, headwaterFlow, rng
                    );
                    continue;
                }

                if (tool.insideInner(nxP, nyP, nzP) && tool.sampleOnly(nxP, nyP, nzP) <= 0.36 * h)
                {
                    tool.projectToSurface(nxP, nyP, nzP, projPt);
                    tool.sampleSurface(projPt[0], projPt[1], projPt[2], surf);

                    // `5079e133` `rain-erosion.js` underside exclusion (`surf.ny < -0.25`)
                    if (surf.ny < -0.25)
                    {
                        respawnRaindropInSky(
                            swarm, i, tool, bounds, h,
                            rainIntensity, dropletSizeMean, dropletSizeSpread,
                            slantDirX, slantDirZ, rainSlant, headwaterFlow, rng
                        );
                        continue;
                    }

                    px = projPt[0];
                    py = projPt[1];
                    pz = projPt[2];
                    speedArr[i] = clamp(0.28 + 0.20 * Math.sqrt(Math.max(0.1, 1.0 - surf.ny * surf.ny)) * (vFall / 7.5), 0.22, 1.35);
                    flowAgeArr[i] = 0;

                    const relY = clamp((py - minY) / spanY, 0, 1);
                    if (relY > 0.65 && headwaterFlow > 0.01)
                    {
                        waterArr[i] = Math.min(2.6, waterArr[i] + 0.32 * headwaterFlow * relY);
                    }

                    // Kinetic Raindrop Splash Detachment ONLY for heavy storm drops (`dMm > 2.0 mm`)
                    // striking soft upward-facing rill hollows (never pitting smooth interfluve crests!)
                    if (dMm > 2.0 && surf.ny > 0.35 && erosionStrength > 0.05 && rainIntensity > 0.05)
                    {
                        const rillPot = evalDendriticRillPotential3D(px, py, pz, relY, h, meanderSalt);
                        if (rillPot > 0.58)
                        {
                            const vNormHit = Math.max(0, -(vx * surf.nx + vy * surf.ny + vz * surf.nz));
                            const splashForce = Math.pow(massNorm, 0.34) * (vNormHit / 8.0) * surf.ny * rainIntensity * erosionStrength;
                            const hard = tool.rockHardnessAt(px, py, pz);
                            const splashCrit = 0.28 + 1.45 * hard * hard;
                            const dBack = tool.sampleOnly(px - surf.nx * 3.2 * h, py - surf.ny * 3.2 * h, pz - surf.nz * 3.2 * h);
                            const thinGuard = 1.0 - smoothstep(-1.15 * h, -0.22 * h, dBack);
                            if (splashForce > splashCrit && thinGuard > 0.1)
                            {
                                const splashDelta = Math.min(
                                    maxCarvePerTick * 0.20,
                                    stepScaleM * 0.008 * packetScale * 3.0 * (splashForce - splashCrit) * thinGuard * stepGain
                                );
                                if (splashDelta > 1e-7)
                                {
                                    const app = tool.applyHydraulicBrushAt(px, py, pz, splashDelta, 1.32, 0.18, hardnessRespect);
                                    if (app > 0)
                                    {
                                        sedArr[i] += app * 0.50;
                                        impactCount++;
                                    }
                                }
                            }
                        }
                    }

                    rd[o + 0] = px;
                    rd[o + 1] = py;
                    rd[o + 2] = pz;
                    rd[o + 3] = Math.max(0.55, visScale * 0.92);
                    rd[o + 4] = 0.0;
                    rd[o + 5] = -0.35;
                    rd[o + 6] = 0.0;
                    rd[o + 7] = clamp(sedArr[i] / Math.max(1e-4, stepScaleM * 0.08), 0, 1);
                    attachedArr[i] = 1;
                    continue;
                }
                else
                {
                    px = nxP;
                    py = nyP;
                    pz = nzP;
                    rd[o + 0] = px;
                    rd[o + 1] = py;
                    rd[o + 2] = pz;
                    rd[o + 3] = -visScale;
                    rd[o + 4] = vx;
                    rd[o + 5] = vy;
                    rd[o + 6] = vz;
                    rd[o + 7] = clamp(sedArr[i] / Math.max(1e-4, stepScaleM * 0.08), 0, 1);
                    attachedArr[i] = 0;
                    continue;
                }
            }

            // -----------------------------------------------------------------
            // PHASE B: 3D Surface Hydraulic Runoff (`5079e133` `rain-erosion.js`)
            // -----------------------------------------------------------------
            if (!tool.insideInner(px, py, pz))
            {
                respawnRaindropInSky(
                    swarm, i, tool, bounds, h,
                    rainIntensity, dropletSizeMean, dropletSizeSpread,
                    slantDirX, slantDirZ, rainSlant, headwaterFlow, rng
                );
                continue;
            }

            tool.sampleSurface(px, py, pz, surf);
            const phi = surf.d;
            const nnx = surf.nx, nny = surf.ny, nnz = surf.nz;

            if (Math.abs(phi) > 2.2 * h)
            {
                attachedArr[i] = 0;
                rd[o + 3] = -visScale;
                continue;
            }

            // Overhang Drip-Line Waterfall Detachment (`nny < -0.20`):
            // Runoff detaches off sharp overhang lips into freefall waterfalls onto lower benches!
            if (nny < -0.20)
            {
                attachedArr[i] = 0;
                flowAgeArr[i] = 0;
                dripDetachments++;
                const pushOut = 0.52 * h;
                rd[o + 0] = px + nnx * pushOut;
                rd[o + 1] = py - 0.38 * h;
                rd[o + 2] = pz + nnz * pushOut;
                rd[o + 3] = -visScale;
                rd[o + 4] = dirXArr[i] * 0.55;
                rd[o + 5] = -2.4;
                rd[o + 6] = dirZArr[i] * 0.55;
                continue;
            }

            const gDotN = -nny;
            let sx = -nnx * gDotN;
            let sy = -1.0 - nny * gDotN;
            let sz = -nnz * gDotN;
            const sinSlope = Math.hypot(sx, sy, sz);

            let water = waterArr[i];
            let speed = speedArr[i];
            let sediment = sedArr[i];
            const fAge = flowAgeArr[i] + 1;
            flowAgeArr[i] = fAge;

            if (sinSlope < 0.018)
            {
                if (depositionRate > 0.005 && sediment > 1e-7 && nny > 0.78)
                {
                    const dep = Math.min(sediment, sediment * clamp(0.45 * depositionRate, 0, 1)) * stepGain;
                    if (dep > 1e-7)
                    {
                        tool.applyHydraulicBrushAt(px, py, pz, -dep, 1.36, clamp(water * 0.32, 0, 1), hardnessRespect);
                    }
                }
                respawnRaindropInSky(
                    swarm, i, tool, bounds, h,
                    rainIntensity, dropletSizeMean, dropletSizeSpread,
                    slantDirX, slantDirZ, rainSlant, headwaterFlow, rng
                );
                continue;
            }

            sx /= sinSlope;
            sy /= sinSlope;
            sz /= sinSlope;

            const relY = clamp((py - minY) / spanY, 0, 1);
            let rillPotCenter = evalDendriticRillPotential3D(px, py, pz, relY, h, meanderSalt);

            // Cross-slope unit tangent `c = normalize(n x s)` steers sheetflow into dendritic rills!
            let cxT = nny * sz - nnz * sy;
            let cyT = nnz * sx - nnx * sz;
            let czT = nnx * sy - nny * sx;
            const cLen = Math.hypot(cxT, cyT, czT);
            if (cLen > 1e-7 && rillConvergence > 0.01)
            {
                cxT /= cLen; cyT /= cLen; czT /= cLen;
                const probe = h * 1.15;
                // 1. Real SDF incised-channel feedback (`phi` higher inside carved rill)
                const phiL = tool.sampleOnly(px - cxT * probe, py - cyT * probe, pz - czT * probe);
                const phiR = tool.sampleOnly(px + cxT * probe, py + cyT * probe, pz + czT * probe);
                const sdfPull = clamp((phiR - phiL) / (2.0 * probe), -0.55, 0.55) * 0.58;

                // 2. 3D Dendritic tributary basin pull (gathers sheetflow off smooth interfluves into Y-junction rills!)
                const potL = evalDendriticRillPotential3D(px - cxT * probe, py - cyT * probe, pz - czT * probe, relY, h, meanderSalt);
                const potR = evalDendriticRillPotential3D(px + cxT * probe, py + cyT * probe, pz + czT * probe, relY, h, meanderSalt);
                const potPull = clamp((potR - potL) / (2.0 * probe) * (h * 4.5), -0.62, 0.62) * 0.62;

                const latPull = (sdfPull + potPull) * rillConvergence;
                sx += cxT * latPull;
                sy += cyT * latPull;
                sz += czT * latPull;
                const sl2 = Math.hypot(sx, sy, sz) || 1.0;
                sx /= sl2; sy /= sl2; sz /= sl2;
            }

            // `5079e133` 3D lithologic curl + subtle micro-bounce
            const bounceJitter = (rng() - 0.5) * 0.14;
            meanderTangentDirection3D(
                px, py, pz,
                nnx, nny, nnz,
                sx, sy, sz,
                sinSlope,
                meanderSalt,
                bounceJitter,
                rillMeander * 0.65,
                meanderVec
            );
            sx = meanderVec[0];
            sy = meanderVec[1];
            sz = meanderVec[2];

            let mx = sx * (1.0 - inertia) + dirXArr[i] * inertia;
            let my = sy * (1.0 - inertia) + dirYArr[i] * inertia;
            let mz = sz * (1.0 - inertia) + dirZArr[i] * inertia;
            const mdn = mx * nnx + my * nny + mz * nnz;
            mx -= nnx * mdn;
            my -= nny * mdn;
            mz -= nnz * mdn;
            const ml = Math.hypot(mx, my, mz);
            if (ml < 1e-7) { mx = sx; my = sy; mz = sz; }
            else { mx /= ml; my /= ml; mz /= ml; }
            dirXArr[i] = mx;
            dirYArr[i] = my;
            dirZArr[i] = mz;

            const oldY = py;
            let qx = px + mx * stepLen;
            let qy = py + my * stepLen;
            let qz = pz + mz * stepLen;

            if (!tool.insideInner(qx, qy, qz))
            {
                respawnRaindropInSky(
                    swarm, i, tool, bounds, h,
                    rainIntensity, dropletSizeMean, dropletSizeSpread,
                    slantDirX, slantDirZ, rainSlant, headwaterFlow, rng
                );
                continue;
            }

            if (qy <= groundY + 0.85 * h)
            {
                // Basal piedmont toe / ground contact: water checks out onto the flat floor (`y ~ groundY`)
                // and deposits its carried alluvial fan load at the foot of the gully!
                if (depositionRate > 0.005 && sediment > 1e-7 && nny > -0.08)
                {
                    const dep = Math.min(sediment, sediment * clamp(0.72 * depositionRate, 0, 1.2)) * stepGain;
                    if (dep > 1e-7)
                    {
                        const toeY = Math.max(minY + 1.2 * h, Math.min(py, groundY + 0.35 * h));
                        tool.applyHydraulicBrushAt(px, toeY, pz, -dep, 1.48, clamp(water * 0.45, 0, 1), hardnessRespect);
                    }
                }
                respawnRaindropInSky(
                    swarm, i, tool, bounds, h,
                    rainIntensity, dropletSizeMean, dropletSizeSpread,
                    slantDirX, slantDirZ, rainSlant, headwaterFlow, rng
                );
                continue;
            }

            tool.projectToSurface(qx, qy, qz, projPt);
            qx = projPt[0];
            qy = projPt[1];
            qz = projPt[2];

            if (Math.hypot(qx - px, qy - py, qz - pz) < 0.12 * h)
            {
                respawnRaindropInSky(
                    swarm, i, tool, bounds, h,
                    rainIntensity, dropletSizeMean, dropletSizeSpread,
                    slantDirX, slantDirZ, rainSlant, headwaterFlow, rng
                );
                continue;
            }

            const dh = oldY - qy;
            speed = clamp(Math.sqrt(Math.max(0.0025, speed * speed + Math.max(dh, -0.5 * h) * 3.0)), 0.08, 7.0);
            water *= (1.0 - evapPerTick);

            const conv = tool.convexityAt(px, py, pz, phi);
            if (conv < -0.04 || rillPotCenter > 0.55)
            {
                // Tributary flow accumulation inside concave rills & dendritic thalwegs!
                const boost = 0.025 * rillConvergence * Math.max(clamp((-conv - 0.04) * 0.8, 0, 1), smoothstep(0.55, 0.92, rillPotCenter));
                water = Math.min(3.0, water * (1.0 + boost));
            }

            const slopeTan = Math.max(dh, 0) / stepLen;
            const capacity = dh < 0
                ? 0
                : Math.max(slopeTan * speed * water * capacityK, minSlopeCapacity * speed * water) * stepScaleM;

            // Channel focus keeps smooth interfluve ribs clean (`~0.04`) while concentrating
            // stream-power detachment inside branching dendritic rill thalwegs (`~1.25`)!
            const thalwegMask = smoothstep(0.30, 0.78, rillPotCenter);
            const channelFocus = mix(1.0, 0.04 + 1.38 * thalwegMask, clamp(rillConvergence, 0, 1));

            const streamPower = erosionStrength * Math.pow(Math.max(0.05, water), 0.68) * (speed / 2.5) * Math.pow(sinSlope, 0.85) * (0.35 + 0.65 * thalwegMask);
            streamPowerSum += streamPower;
            streamPowerSamples++;
            if (streamPower > maxStreamPower) maxStreamPower = streamPower;

            // Stamp wet discharge ONLY along active rill threads (`thalwegMask > 0.25` or `conv < -0.04`)
            // so diagnostic lens 5 & wet-rock PBR show distinct branching water streams rather than uniform cyan paint!
            const wetThread01 = clamp(dischargeWeight(water, speed, thalwegMask, conv), 0.0, 1.0);

            if ((sediment > capacity || dh < 0) && depositionRate > 0.005)
            {
                if (nny > 0.62 && sinSlope < 0.62)
                {
                    let dep = dh < 0
                        ? Math.min(sediment, -dh * 0.55)
                        : (sediment - capacity) * depFrac;
                    dep = Math.min(dep, sediment) * stepGain;
                    if (dep > 1e-7)
                    {
                        const app = tool.applyHydraulicBrushAt(px, py, pz, -dep, 1.38, wetThread01, hardnessRespect);
                        sediment = Math.max(0, sediment + app);
                    }
                }
            }
            else if (fAge >= 3 && dh > 0 && sediment < capacity && erosionStrength > 0.002 && rainIntensity > 0.002)
            {
                // Critical shear threshold: gentle upper crests (`sinSlope < 0.28`) sheet cleanly
                // without pitting until runoff converges into steeper slope breaks!
                const slopeGate = smoothstep(0.16, 0.48, sinSlope);
                let erodeAmt = Math.min((capacity - sediment) * erodeRate * stepGain, dh * 0.82 * (stepScaleM / h));
                erodeAmt = Math.min(erodeAmt, maxCarvePerTick) * channelFocus * slopeGate;

                let edgeGuard = 1.0;
                if (conv > 0.06)
                {
                    const k = clamp((conv - 0.06) * 1.25, 0, 1);
                    edgeGuard = Math.exp(-edgeProtection * 2.45 * k) * (1.0 - edgeProtection * 0.58 * k);
                }
                else if (conv < -0.05)
                {
                    edgeGuard = 1.0 + 0.48 * rillConvergence * clamp((-conv - 0.05) * 0.85, 0, 1);
                }

                const dBack = tool.sampleOnly(px - nnx * 3.2 * h, py - nny * 3.2 * h, pz - nnz * 3.2 * h);
                const thinGuard = 1.0 - smoothstep(-1.15 * h, -0.22 * h, dBack);

                erodeAmt *= edgeGuard * thinGuard;

                if (erodeAmt > 1e-7)
                {
                    const rillBrushR = clamp(RAIN_BRUSH_R * (0.84 + 0.14 * Math.min(1.8, water)), 1.22, 1.65);
                    const app = tool.applyHydraulicBrushAt(px, py, pz, erodeAmt, rillBrushR, wetThread01, hardnessRespect);
                    if (app > 0)
                    {
                        sediment += app * 0.65;
                        impactCount++;
                    }
                }
                else if (wetThread01 > 0.12)
                {
                    tool.stampExposureAt(px, py, pz, wetThread01 * 0.65);
                }
            }
            else if (wetThread01 > 0.12)
            {
                tool.stampExposureAt(px, py, pz, wetThread01 * 0.50);
            }

            if (water < 0.03)
            {
                respawnRaindropInSky(
                    swarm, i, tool, bounds, h,
                    rainIntensity, dropletSizeMean, dropletSizeSpread,
                    slantDirX, slantDirZ, rainSlant, headwaterFlow, rng
                );
                continue;
            }

            const visualSpd = Math.max(0.65, speed * 1.6);
            waterArr[i] = water;
            speedArr[i] = speed;
            sedArr[i] = sediment;
            attachedArr[i] = 1;

            rd[o + 0] = qx;
            rd[o + 1] = qy;
            rd[o + 2] = qz;
            rd[o + 3] = Math.max(0.55, visScale * (0.76 + 0.34 * Math.min(1.6, water)));
            rd[o + 4] = mx * visualSpd;
            rd[o + 5] = my * visualSpd;
            rd[o + 6] = mz * visualSpd;
            rd[o + 7] = clamp(sediment / Math.max(1e-6, stepScaleM * packetScale * 0.32), 0.0, 1.0);
        }
    }

    let minD = Infinity, maxD = 0, sumD = 0;
    let fallingDropCount = 0, activeRunoffCount = 0;
    for (let i = 0; i < n; i++)
    {
        const d = diamArr[i];
        if (d < minD) minD = d;
        if (d > maxD) maxD = d;
        sumD += d;
        if (attachedArr[i] === 1) activeRunoffCount++;
        else fallingDropCount++;
    }

    swarm.stats = {
        minDropMm: Number.isFinite(minD) ? minD : dropletSizeMean,
        meanDropMm: n > 0 ? sumD / n : dropletSizeMean,
        maxDropMm: maxD > 0 ? maxD : dropletSizeMean,
        fallingDropCount,
        activeRunoffCount,
        dripDetachments,
        meanStreamPower: streamPowerSamples > 0 ? streamPowerSum / streamPowerSamples : 0,
        maxStreamPower,
        impactCount
    };
    swarm.activeCount = n;

    return {
        impactCount,
        dripDetachments,
        fallingDropCount,
        activeRunoffCount,
        meanStreamPower: swarm.stats.meanStreamPower,
        maxStreamPower
    };
}

function mix(a, b, t)
{
    return a + (b - a) * t;
}

function dischargeWeight(water, speed, thalwegMask, conv)
{
    const conc = Math.max(thalwegMask, clamp((-conv - 0.03) * 1.4, 0, 1));
    return conc * clamp(0.16 + 0.62 * (water / 1.6) * (speed / 2.2), 0.0, 1.0);
}

// =============================================================================
// 3. Real-Time Stepper Batch & Standalone `5079e133` `erodeSdfWithRain`
// =============================================================================

export function runRainStreamlineBatch(tool, options = {})
{
    const swarm = options._rainSwarm || createLiveRainDropletSwarm(options.dropletSwarmCount ?? 1800);
    const stepIndex = Number(options.stepIndex ?? 0);
    const res = stepLiveRainDropletSwarm(swarm, tool, {
        ...options,
        subSteps: options.subSteps ?? 3,
        stepGain: options.stepGain ?? 1.35
    });

    if (stepIndex % 6 === 5)
    {
        tool.redistance(4.5, 1);
    }

    return res;
}

/**
 * Standalone batch 3D SDF Rain / Hydraulic Erosion (`5079e133` `erodeSdfWithRain` API).
 */
export function erodeSdfWithRain(sdf, options = {})
{
    const t0 = typeof performance !== 'undefined' ? performance.now() : Date.now();
    const amount = clamp(options.amount ?? options.erosionStrength ?? 0.75, 0.0, 1.45);
    const dropletCount = Math.max(0, Math.floor(options.dropletCount ?? 3600));
    if (!sdf || amount <= 0 || dropletCount <= 0)
    {
        return { droplets: 0, steps: 0, erodedVolume: 0, depositedVolume: 0, elapsedMs: 0 };
    }

    const h = sdf.voxelSize;
    const tool = createPersistentSdfProcessTool(sdf, {
        ...options,
        maxCarveDepth: Math.min(h * 5.2, 0.48 + 0.28 * amount),
        maxDepositDepth: h * (0.55 + 0.65 * clamp(options.depositionRate ?? 0.35, 0, 1.5))
    });
    tool.bakeStructuralHardnessBand();

    const swarmSize = clamp(Math.round(dropletCount * 0.45), 320, 1800);
    const swarm = createLiveRainDropletSwarm(swarmSize);
    const batches = clamp(Math.round(dropletCount / 90), 24, 96);
    let totalImpacts = 0;

    for (let b = 0; b < batches; b++)
    {
        const res = stepLiveRainDropletSwarm(swarm, tool, {
            ...options,
            rainIntensity: options.rainIntensity ?? clamp(0.45 + 0.55 * amount, 0.1, 1.2),
            erosionStrength: amount,
            depositionRate: options.depositionRate ?? 0.35,
            edgeProtection: options.edgeProtection ?? 0.72,
            stepIndex: b,
            subSteps: 3,
            stepGain: 1.5
        });
        totalImpacts += res.impactCount;
        if (b % 6 === 5) tool.redistance(4.5, 1);
    }
    tool.redistance(4.5, 1);

    const metrics = tool.computeChangeMetrics();
    const t1 = typeof performance !== 'undefined' ? performance.now() : Date.now();
    return {
        droplets: dropletCount,
        steps: batches * 3,
        impacts: totalImpacts,
        erodedVolume: metrics.erodedVolumeM3,
        depositedVolume: metrics.depositedVolumeM3,
        maxCarveDepthM: metrics.maxCarveDepthM,
        maxDepositDepthM: metrics.maxDepositDepthM,
        elapsedMs: Math.round(t1 - t0)
    };
}
