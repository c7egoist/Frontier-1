// =============================================================================
// WindFieldDebug.js — Unidirectional Obstacle-Wrapping 2.5D & 3D Wind Flow Debug
//
// Models clean single-direction prevailing wind that approaches uniformly from
// ONE bearing, parts smoothly & tangentially around 3D rock formations (flank
// wrap + gentle crest lift + Bernoulli flank/crest speedup + calm lee shadow),
// and rejoins downstream — with ZERO chaotic random multi-directional scatter.
// =============================================================================

function clamp(v, lo, hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

function smoothstep(e0, e1, x)
{
    const t = clamp((x - e0) / Math.max(1e-6, e1 - e0), 0, 1);
    return t * t * (3 - 2 * t);
}

/**
 * Exact 4-stop color ramp from `5079e133/src/erosion/wind-field-debug.js:249`:
 *   - 0.00: `#3d7bfd` (sheltered lee / windward stagnation — cool blue)
 *   - 0.45: `#65e6b2` (freestream approach — mint/aqua)
 *   - 0.75: `#ffd166` (brisk flank deflection — warm amber)
 *   - 1.00: `#ff7a6b` (accelerated flank squeeze & crest — coral/orange)
 */
const SPEED_STOPS = [
    [0.00, 61, 123, 253],
    [0.45, 101, 230, 178],
    [0.75, 255, 209, 102],
    [1.00, 255, 122, 107]
];

export function windSpeedColor(speedNorm)
{
    const t = clamp(Number.isFinite(speedNorm) ? speedNorm : 0, 0, 1);
    for (let i = 1; i < SPEED_STOPS.length; i++)
    {
        const prev = SPEED_STOPS[i - 1];
        const next = SPEED_STOPS[i];
        if (t <= next[0])
        {
            const u = (t - prev[0]) / Math.max(1e-6, next[0] - prev[0]);
            return [
                Math.round(prev[1] + (next[1] - prev[1]) * u),
                Math.round(prev[2] + (next[2] - prev[2]) * u),
                Math.round(prev[3] + (next[3] - prev[3]) * u)
            ];
        }
    }
    const last = SPEED_STOPS[SPEED_STOPS.length - 1];
    return [last[1], last[2], last[3]];
}

export function windSpeedCssColor(speedNorm, alpha = 1)
{
    const [r, g, b] = windSpeedColor(speedNorm);
    const a = clamp(alpha, 0, 1);
    return a >= 0.999 ? `rgb(${r},${g},${b})` : `rgba(${r},${g},${b},${a.toFixed(3)})`;
}

// =============================================================================
// 1. 2.5D Heightfield Obstacle-Wrapping Wind Sampler (`sampleWindFieldAt`)
// =============================================================================

export function sampleWindFieldAt(x, z, cfg)
{
    const {
        heightAt,
        span = 256,
        azimuthDeg = 235,
        windSpeed = 0.68,
        streamlining = 0.72
    } = cfg;

    const az = ((Number(azimuthDeg) || 0) * Math.PI) / 180;
    const baseWx = Math.cos(az);
    const baseWz = Math.sin(az);
    const baseSpeed = Math.max(0, Number(windSpeed) || 0);

    const hC = heightAt(x, z);
    const eps = Math.max(0.5, span * 0.04);
    const gx = (heightAt(x + eps, z) - heightAt(x - eps, z)) / (2 * eps);
    const gz = (heightAt(x, z + eps) - heightAt(x, z - eps)) / (2 * eps);
    const gLen = Math.hypot(gx, gz);

    // Upwind shelter check along the single wind direction
    const look = Math.max(1.5, span * 0.08);
    const hUp1 = heightAt(x - baseWx * look, z - baseWz * look);
    const hUp2 = heightAt(x - baseWx * look * 2.0, z - baseWz * look * 2.0);
    const upRise = Math.max(0, (hUp1 - hC) / look, (hUp2 - hC) / (look * 2.0));
    const leeShadow = clamp(upRise * 1.15, 0, 0.72);

    // Smooth obstacle contour deflection around positive terrain gradients
    let vx = baseWx;
    let vz = baseWz;
    let flankBoost = 1.0;

    if (gLen > 0.04)
    {
        // Outward horizontal normal pointing away from higher ground (`-grad h`)
        const nx = -gx / gLen;
        const nz = -gz / gLen;
        const headOn = -(baseWx * nx + baseWz * nz); // >0 on windward slope
        if (headOn > -0.1)
        {
            // Forward-pointing tangent around the hill
            let tx = -nz;
            let tz = nx;
            if (tx * baseWx + tz * baseWz < 0) { tx = -tx; tz = -tz; }
            const wrapAmt = clamp(gLen * 0.85, 0, 1) * (0.35 + 0.60 * clamp(streamlining, 0, 1)) * smoothstep(-0.1, 0.35, headOn);
            vx = vx * (1 - wrapAmt) + tx * wrapAmt;
            vz = vz * (1 - wrapAmt) + tz * wrapAmt;
            const vl = Math.hypot(vx, vz) || 1;
            vx /= vl;
            vz /= vl;
            flankBoost = 1.0 + 0.32 * wrapAmt * (1.0 - Math.abs(headOn) * 0.5);
        }
    }

    const hMean = 0.25 * (
        heightAt(x + eps * 1.5, z) +
        heightAt(x - eps * 1.5, z) +
        heightAt(x, z + eps * 1.5) +
        heightAt(x, z - eps * 1.5)
    );
    const crestBoost = 1.0 + clamp((hC - hMean) / Math.max(1.0, eps * 1.5), -0.18, 0.38);

    const speedFactor = clamp(crestBoost * flankBoost * (1.0 - leeShadow), 0.14, 1.55);
    const speed = baseSpeed * speedFactor;

    return {
        x,
        y: hC,
        z,
        vx: vx * speed,
        vz: vz * speed,
        dirX: vx,
        dirZ: vz,
        speed,
        speedFactor,
        leeShadow
    };
}

export function buildWindVectorField(options = {})
{
    const {
        heightAt,
        span = 256,
        divisions = 13
    } = options;
    if (typeof heightAt !== 'function')
    {
        throw new Error('buildWindVectorField requires a heightAt(x, z) function');
    }

    const n = Math.max(3, Math.min(31, Math.round(divisions)));
    const half = span * 0.5;
    const margin = span * 0.06;
    const usable = span - margin * 2;
    const step = n > 1 ? usable / (n - 1) : 0;

    const samples = [];
    for (let j = 0; j < n; j++)
    {
        const z = -half + margin + j * step;
        for (let i = 0; i < n; i++)
        {
            const x = -half + margin + i * step;
            samples.push(sampleWindFieldAt(x, z, options));
        }
    }

    const spacing = step > 0 ? step : span * 0.1;
    let maxSpeed = 0;
    let minSpeed = Infinity;
    let sumSpeed = 0;
    for (const s of samples)
    {
        if (s.speed > maxSpeed) maxSpeed = s.speed;
        if (s.speed < minSpeed) minSpeed = s.speed;
        sumSpeed += s.speed;
    }
    if (!Number.isFinite(minSpeed)) minSpeed = 0;
    const meanSpeed = samples.length ? sumSpeed / samples.length : 0;

    const arrows = samples.map(s =>
    {
        const speedNorm = clamp((s.speedFactor - 0.30) / 1.05, 0, 1);
        const len = spacing * (0.34 + 0.50 * speedNorm);
        return {
            x: s.x,
            y: s.y,
            z: s.z,
            dx: s.dirX * len,
            dz: s.dirZ * len,
            tipX: s.x + s.dirX * len,
            tipY: heightAt(s.x + s.dirX * len, s.z + s.dirZ * len),
            tipZ: s.z + s.dirZ * len,
            dirX: s.dirX,
            dirZ: s.dirZ,
            speed: s.speed,
            speedNorm,
            leeShadow: s.leeShadow,
            active: s.speed > 1e-4
        };
    });

    return {
        arrows,
        spacing,
        maxSpeed,
        minSpeed,
        meanSpeed,
        azimuthDeg: Number(options.azimuthDeg) || 0
    };
}

// =============================================================================
// 2. True-3D Laminar Obstacle-Wrapping Wind Field Around Pure-SDF Rocks
// =============================================================================

/**
 * Evaluates a smooth macro obstacle normal `(nx, ny, nz)` using wide two-scale
 * SDF central differences (`r1`, `r2`) so micro-fractures and small talus clasts
 * never scatter flow directions — capturing the clean 3D silhouette of the rock!
 */
function sampleMacroObstacleNormal(sampleSdf, x, y, z, r1, r2)
{
    const gx1 = (sampleSdf(x + r1, y, z) - sampleSdf(x - r1, y, z)) / (2 * r1);
    const gy1 = (sampleSdf(x, y + r1, z) - sampleSdf(x, y - r1, z)) / (2 * r1);
    const gz1 = (sampleSdf(x, y, z + r1) - sampleSdf(x, y, z - r1)) / (2 * r1);

    const gx2 = (sampleSdf(x + r2, y, z) - sampleSdf(x - r2, y, z)) / (2 * r2);
    const gy2 = (sampleSdf(x, y + r2, z) - sampleSdf(x, y - r2, z)) / (2 * r2);
    const gz2 = (sampleSdf(x, y, z + r2) - sampleSdf(x, y, z - r2)) / (2 * r2);

    const gx = gx1 * 0.42 + gx2 * 0.58;
    const gy = gy1 * 0.42 + gy2 * 0.58;
    const gz = gz1 * 0.42 + gz2 * 0.58;
    const gl = Math.hypot(gx, gy, gz) || 1;
    return [gx / gl, gy / gl, gz / gl];
}

/**
 * Samples the 3D wind vector `(vx, vy, vz)` at world point `(x, y, z)` around a
 * 3D Rock SDF:
 *   - Far from the rock: 100% uniform single-direction wind `(baseWx, 0, baseWz)`.
 *   - Approaching & passing the rock: smoothly parts left/right around the macro
 *     horizontal silhouette normal `(hnx, hnz)` and lifts gently over upper crests,
 *     accelerating along flanks & crests (`amber -> coral`).
 *   - Behind the rock (lee wake): stays aligned with the single downstream wind
 *     direction (calm `blue` sheltered wake — NEVER reversing or scattering!).
 */
export function sampleRock3DWindAt(x, y, z, cfg)
{
    const {
        sampleSdf,
        bounds,
        voxelSize = 0.14,
        azimuthDeg = 235,
        windSpeed = 0.68,
        streamlining = 0.72,
        curtainHeight = 0.42
    } = cfg;

    const az = ((Number(azimuthDeg) || 0) * Math.PI) / 180;
    const baseWx = Math.cos(az);
    const baseWz = Math.sin(az);
    const baseSpeed = Math.max(0.05, Number(windSpeed) || 0.68);

    const spanX = bounds ? (bounds.maxX - bounds.minX) : 8.0;
    const spanY = bounds ? Math.max(1.0, bounds.maxY - bounds.minY) : 6.0;
    const spanZ = bounds ? (bounds.maxZ - bounds.minZ) : 8.0;
    const horizSpan = Math.max(2.0, Math.hypot(spanX, spanZ) * 0.7);
    const minY = bounds ? bounds.minY : 0.0;

    const d = sampleSdf(x, y, z);

    // Wide macro obstacle smoothing radii so wind wraps smoothly around the whole rock
    const r1 = Math.max(voxelSize * 3.8, horizSpan * 0.065);
    const r2 = Math.max(voxelSize * 8.0, horizSpan * 0.145);
    const wrapBand = Math.max(voxelSize * 12.0, horizSpan * (0.24 + 0.18 * clamp(streamlining, 0, 1)));

    let vx = baseWx;
    let vy = 0.0;
    let vz = baseWz;
    let flankBoost = 1.0;
    let stagDamp = 1.0;

    // 1. Upwind ray shelter check along the SINGLE prevailing wind direction
    let upwindBlock = 0;
    const nProbes = 6;
    const maxLook = Math.max(voxelSize * 16.0, horizSpan * 0.48);
    for (let s = 1; s <= nProbes; s++)
    {
        const dist = (s / nProbes) * maxLook;
        const dUp = sampleSdf(x - baseWx * dist, y + 0.02 * dist, z - baseWz * dist);
        if (dUp < voxelSize * 0.35)
        {
            const nearW = 1.0 - (s - 1) / nProbes;
            upwindBlock = Math.max(upwindBlock, clamp(0.45 + 0.55 * nearW, 0, 1));
        }
    }
    const leeShadow = clamp(upwindBlock * 0.72, 0, 0.72);

    // 2. Smooth 3D obstacle-wrapping deflection within `wrapBand` of the rock
    if (d < wrapBand)
    {
        const [nx, ny, nz] = sampleMacroObstacleNormal(sampleSdf, x, y, z, r1, r2);
        const prox = 1.0 - smoothstep(0.0, wrapBand, Math.max(0.0, d));

        // Horizontal silhouette normal `(hnx, hnz)` controls clean left/right parting around rock
        const hLen = Math.hypot(nx, nz);
        if (hLen > 0.08)
        {
            const hnx = nx / hLen;
            const hnz = nz / hLen;
            // `headOn > 0` on windward stoss & flanks; `< 0` on leeward backside
            const headOn = -(baseWx * hnx + baseWz * hnz);

            // Two horizontal tangents around the rock: right-hand `(-hnz, hnx)` and left-hand `(hnz, -hnx)`
            let tx = -hnz;
            let tz = hnx;
            const dotFwd = tx * baseWx + tz * baseWz;
            if (dotFwd < -1e-4)
            {
                tx = -tx;
                tz = -tz;
            }
            else if (Math.abs(dotFwd) <= 1e-4)
            {
                // Exact stagnation centerline: pick side deterministically from cross product with rock center
                const cx = bounds ? 0.5 * (bounds.minX + bounds.maxX) : 0;
                const cz = bounds ? 0.5 * (bounds.minZ + bounds.maxZ) : 0;
                const side = (x - cx) * (-baseWz) + (z - cz) * baseWx;
                if (side < 0) { tx = -tx; tz = -tz; }
            }

            // Strong, laminar tangential wrap around the rock flanks (`headOn > -0.25`);
            // in the lee wake (`headOn < -0.25`) flow smoothly aligns back to `(baseWx, baseWz)`!
            const windwardGate = smoothstep(-0.25, 0.18, headOn);
            const wrapStrength = Math.pow(prox, 0.72) * windwardGate * (0.68 + 0.30 * clamp(streamlining, 0, 1));

            vx = baseWx * (1.0 - wrapStrength) + tx * wrapStrength;
            vz = baseWz * (1.0 - wrapStrength) + tz * wrapStrength;

            // Gentle upward crest lift ONLY when approaching sloped upper shoulders (`ny > 0.25`)
            if (ny > 0.25 && headOn > -0.05)
            {
                const crestGate = smoothstep(0.25, 0.78, ny) * smoothstep(-0.05, 0.45, headOn);
                vy = prox * crestGate * 0.28;
            }

            // Hard non-penetration guard right next to the rock skin (`d < 2.5 * voxelSize`)
            if (d < voxelSize * 2.5)
            {
                const skinW = 1.0 - smoothstep(voxelSize * 0.4, voxelSize * 2.5, Math.max(0, d));
                const vn = vx * nx + vy * ny + vz * nz;
                if (vn < 0)
                {
                    vx -= vn * nx * skinW;
                    vy -= vn * ny * skinW * 0.45;
                    vz -= vn * nz * skinW;
                }
            }

            // Prevent any backward reversal against the prevailing wind (`dot >= 0.12`)
            const fwdCheck = vx * baseWx + vz * baseWz;
            if (fwdCheck < 0.12)
            {
                vx = vx * 0.45 + baseWx * 0.55;
                vz = vz * 0.45 + baseWz * 0.55;
            }

            // Bernoulli flank & shoulder acceleration vs nose stagnation:
            // Freestream stays ~0.92 (mint), flanks squeeze up to ~1.45 (amber -> coral), lee drops to ~0.32 (blue)!
            const flankAlignment = 1.0 - Math.min(1.0, Math.abs(headOn));
            flankBoost = 1.0 + Math.pow(prox, 0.75) * (0.58 * flankAlignment + 0.32 * Math.max(0, ny)) * (1.0 - leeShadow * 0.65);
            if (headOn > 0.68 && prox > 0.45)
            {
                stagDamp = 1.0 - 0.46 * smoothstep(0.68, 0.96, headOn) * smoothstep(0.45, 0.95, prox);
            }
        }
    }

    const vLen = Math.hypot(vx, vy, vz) || 1;
    vx /= vLen;
    vy /= vLen;
    vz /= vLen;

    // Height profile: freestream ~0.92 -> speedNorm ~0.46 (mint); flanks -> ~0.88..1.0 (coral); lee -> ~0.05 (blue)!
    const relY = clamp((y - minY) / spanY, 0, 1);
    const boundaryShear = 0.80 + 0.16 * smoothstep(0.0, Math.max(0.18, curtainHeight), relY);

    const speedFactor = clamp(boundaryShear * flankBoost * stagDamp * (1.0 - leeShadow), 0.16, 1.62);
    const speed = baseSpeed * speedFactor;
    const speedNorm = clamp((speedFactor - 0.36) / 1.12, 0, 1);

    const curtainEnvelope = 1.0 - smoothstep(curtainHeight * 0.55, Math.min(1.0, curtainHeight * 1.45), relY);

    return {
        x, y, z,
        dirX: vx, dirY: vy, dirZ: vz,
        vx: vx * speed, vy: vy * speed, vz: vz * speed,
        speed,
        speedFactor,
        speedNorm,
        leeShadow,
        sdfDist: d,
        saltationIntensity: curtainEnvelope * (1.0 - leeShadow)
    };
}

/**
 * Builds clean, structured 3D laminar wind vector layers around the rock:
 *   1. Ground saltation plane (`floorDivisions x floorDivisions`) around the rock base.
 *   2. Elevated horizontal flow slices (`surfaceBands` heights across the rock) showing
 *      the single-direction wind parting smoothly around the left & right flanks of the rock!
 */
export function buildRock3DWindVectorField(options = {})
{
    const {
        sampleSdf,
        bounds,
        voxelSize = 0.14,
        floorDivisions = 8,
        surfaceBands = 3
    } = options;

    if (typeof sampleSdf !== 'function' || !bounds)
    {
        return { arrows: [], maxSpeed: 0, minSpeed: 0, meanSpeed: 0, azimuthDeg: Number(options.azimuthDeg) || 0 };
    }

    const arrows = [];
    const minX = bounds.minX, maxX = bounds.maxX;
    const minY = bounds.minY, maxY = bounds.maxY;
    const minZ = bounds.minZ, maxZ = bounds.maxZ;
    const spanX = Math.max(2.0, maxX - minX);
    const spanY = Math.max(1.5, maxY - minY);
    const spanZ = Math.max(2.0, maxZ - minZ);
    const cx = 0.5 * (minX + maxX);
    const cz = 0.5 * (minZ + maxZ);
    const padX = spanX * 0.26;
    const padZ = spanZ * 0.26;

    // 1. Ground Saltation Sheet (clean uniform grid around the rock base)
    const fn = Math.max(5, Math.min(14, Math.round(floorDivisions)));
    const fSpanX = spanX + padX * 2;
    const fSpanZ = spanZ + padZ * 2;
    const stepX = fSpanX / (fn - 1);
    const stepZ = fSpanZ / (fn - 1);
    const floorY = minY + Math.min(0.24, spanY * 0.055);
    const baseSpacing = Math.min(stepX, stepZ);
    const minClearance = Math.max(voxelSize * 0.65, 0.10);

    for (let j = 0; j < fn; j++)
    {
        const z = (cx * 0 + minZ - padZ) + j * stepZ;
        for (let i = 0; i < fn; i++)
        {
            const x = (minX - padX) + i * stepX;
            const d0 = sampleSdf(x, floorY, z);
            if (d0 < minClearance) continue; // Inside rock base

            const s = sampleRock3DWindAt(x, floorY, z, options);
            const len = Math.min(1.25, baseSpacing * (0.34 + 0.32 * s.speedNorm));
            // Keep tip outside solid rock
            const tipX = s.x + s.dirX * len;
            const tipY = s.y + s.dirY * len * 0.35;
            const tipZ = s.z + s.dirZ * len;
            if (sampleSdf(tipX, tipY, tipZ) < voxelSize * 0.25) continue;

            arrows.push({
                zone: 'floor',
                x: s.x,
                y: s.y,
                z: s.z,
                tipX,
                tipY,
                tipZ,
                dirX: s.dirX,
                dirY: s.dirY,
                dirZ: s.dirZ,
                speed: s.speed,
                speedFactor: s.speedFactor,
                speedNorm: s.speedNorm,
                leeShadow: s.leeShadow,
                exposure: 1.0 - s.leeShadow,
                saltation: s.saltationIntensity,
                active: s.speed > 1e-4
            });
        }
    }

    // 2. Elevated Flank-Wrapping Flow Slices (`surfaceBands` horizontal levels around the rock)
    const nBands = Math.max(2, Math.min(5, Math.round(surfaceBands)));
    const sn = 7;
    const sPadX = spanX * 0.18;
    const sPadZ = spanZ * 0.18;
    const sStepX = (spanX + sPadX * 2) / (sn - 1);
    const sStepZ = (spanZ + sPadZ * 2) / (sn - 1);
    const nearBandMax = Math.max(voxelSize * 11.0, Math.hypot(spanX, spanZ) * 0.28);

    for (let b = 0; b < nBands; b++)
    {
        const fracY = (b + 0.85) / (nBands + 0.65);
        const y = minY + spanY * fracY;

        for (let j = 0; j < sn; j++)
        {
            const z = (minZ - sPadZ) + j * sStepZ;
            for (let i = 0; i < sn; i++)
            {
                const x = (minX - sPadX) + i * sStepX;
                const d = sampleSdf(x, y, z);
                // Keep arrows in the exterior obstacle-wrapping belt around the rock!
                if (d < Math.max(voxelSize * 0.75, 0.12) || d > nearBandMax) continue;

                const s = sampleRock3DWindAt(x, y, z, options);
                const len = Math.min(1.20, baseSpacing * (0.32 + 0.34 * s.speedNorm));
                const tipX = s.x + s.dirX * len;
                const tipY = s.y + s.dirY * len;
                const tipZ = s.z + s.dirZ * len;
                if (sampleSdf(tipX, tipY, tipZ) < voxelSize * 0.20) continue;

                arrows.push({
                    zone: 'surface',
                    x: s.x,
                    y: s.y,
                    z: s.z,
                    tipX,
                    tipY,
                    tipZ,
                    dirX: s.dirX,
                    dirY: s.dirY,
                    dirZ: s.dirZ,
                    speed: s.speed,
                    speedFactor: s.speedFactor,
                    speedNorm: s.speedNorm,
                    leeShadow: s.leeShadow,
                    exposure: 1.0 - s.leeShadow,
                    saltation: s.saltationIntensity,
                    active: s.speed > 1e-4
                });
            }
        }
    }

    let maxSpeed = 0;
    let minSpeed = Infinity;
    let sumSpeed = 0;
    for (const a of arrows)
    {
        if (a.speed > maxSpeed) maxSpeed = a.speed;
        if (a.speed < minSpeed) minSpeed = a.speed;
        sumSpeed += a.speed;
    }
    if (!Number.isFinite(minSpeed)) minSpeed = 0;

    return {
        arrows,
        center: [cx, 0.5 * (minY + maxY), cz],
        maxSpeed,
        minSpeed,
        meanSpeed: arrows.length ? sumSpeed / arrows.length : 0,
        azimuthDeg: Number(options.azimuthDeg) || 0
    };
}

/**
 * Integrates smooth, laminar 3D streamlines through `sampleRock3DWindAt` from a
 * parallel upwind rake so Wind Debug shows ONE prevailing wind approaching in
 * formation, parting smoothly around the 3D rock flanks, and continuing downwind.
 */
export function traceRock3DWindStreamlines(options = {})
{
    const {
        sampleSdf,
        bounds,
        voxelSize = 0.14,
        azimuthDeg = 235,
        linesPerBand = 6,
        bands = 3
    } = options;

    if (typeof sampleSdf !== 'function' || !bounds) return [];

    const az = ((Number(azimuthDeg) || 0) * Math.PI) / 180;
    const wx = Math.cos(az);
    const wz = Math.sin(az);
    const perpX = -wz;
    const perpZ = wx;

    const minX = bounds.minX, maxX = bounds.maxX;
    const minY = bounds.minY, maxY = bounds.maxY;
    const minZ = bounds.minZ, maxZ = bounds.maxZ;
    const cx = 0.5 * (minX + maxX);
    const cz = 0.5 * (minZ + maxZ);
    const spanX = Math.max(2.0, maxX - minX);
    const spanY = Math.max(1.5, maxY - minY);
    const spanZ = Math.max(2.0, maxZ - minZ);
    const halfDiag = 0.5 * Math.hypot(spanX, spanZ);

    const startBack = halfDiag * 1.12;
    const crossHalf = halfDiag * 0.88;
    const stepLen = Math.max(voxelSize * 1.45, halfDiag * 0.065);
    const maxSteps = Math.min(64, Math.ceil((halfDiag * 2.45) / stepLen));
    const minClear = Math.max(voxelSize * 0.55, 0.09);

    const streamlines = [];
    for (let b = 0; b < bands; b++)
    {
        const y0 = minY + spanY * ((b + 0.65) / (bands + 0.55));
        for (let k = 0; k < linesPerBand; k++)
        {
            const u = linesPerBand > 1 ? (k / (linesPerBand - 1)) * 2 - 1 : 0;
            const cross = u * crossHalf;
            let px = cx - wx * startBack + perpX * cross;
            let py = y0;
            let pz = cz - wz * startBack + perpZ * cross;

            const pts = [];
            let minDSeen = Infinity;
            for (let s = 0; s < maxSteps; s++)
            {
                const d = sampleSdf(px, py, pz);
                if (d < minDSeen) minDSeen = d;
                if (d < minClear)
                {
                    // Smooth horizontal slide outside the rock contour (never sharp kinks!)
                    const eps = Math.max(voxelSize * 4.0, 0.42);
                    const gx = sampleSdf(px + eps, py, pz) - sampleSdf(px - eps, py, pz);
                    const gz = sampleSdf(px, py, pz + eps) - sampleSdf(px, py, pz - eps);
                    const gl = Math.hypot(gx, gz);
                    if (gl > 1e-4)
                    {
                        const push = (minClear - d) + voxelSize * 0.22;
                        px += (gx / gl) * push;
                        pz += (gz / gl) * push;
                    }
                    else
                    {
                        py += (minClear - d) + voxelSize * 0.2;
                    }
                }

                const flow = sampleRock3DWindAt(px, py, pz, options);
                pts.push({
                    x: px,
                    y: py,
                    z: pz,
                    speedNorm: flow.speedNorm,
                    lee: flow.leeShadow > 0.42
                });

                // Midpoint RK2 step for silky-smooth curvature around rock flanks
                const mx = px + flow.dirX * stepLen * 0.5;
                const my = py + flow.dirY * stepLen * 0.5;
                const mz = pz + flow.dirZ * stepLen * 0.5;
                const flowMid = sampleRock3DWindAt(mx, my, mz, options);

                px += flowMid.dirX * stepLen;
                py = clamp(py + flowMid.dirY * stepLen, minY + 0.08, maxY + spanY * 0.25);
                pz += flowMid.dirZ * stepLen;

                // Stop once past the downwind exit plane
                const along = (px - cx) * wx + (pz - cz) * wz;
                if (along > startBack * 1.08) break;
            }

            // Only keep streamlines that pass through the obstacle-wrapping zone around the rock
            // (culls straight foreground open-air lines that cross the screen without interacting!)
            if (pts.length >= 4 && minDSeen < halfDiag * 0.42) streamlines.push(pts);
        }
    }

    return streamlines;
}

