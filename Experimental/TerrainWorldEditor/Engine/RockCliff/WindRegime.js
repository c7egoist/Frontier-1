// =============================================================================
// WindRegime.js — Time-Varying Prevailing-Wind Regimes & Compass Telemetry
//
// Ported directly from eosclient0001-rgb/Frontier@5079e133744eef7bb3a8bd22cab148d1fc4e3325
// (`Experimental/TerrainStudio/src/erosion/wind-regime.js` & `wind-field-debug.js`).
//
// Real erosive wind does not sweep left/right like a windscreen wiper, and it
// never teleports from north to south between two time steps. A synoptic
// weather pattern persists in one compass sector for a spell; when a front or
// new pressure pattern arrives, the surface wind veers or backs through the
// intervening bearings over a finite transition whose duration grows with the
// angular change.
// =============================================================================

export const WIND_SHIFT_MODES = Object.freeze([
    Object.freeze({ value: 0, id: 'fixed', label: 'Fixed prevailing wind' }),
    Object.freeze({ value: 1, id: 'variable', label: 'Variable wind rose (prevailing + smooth sector shifts)' }),
    Object.freeze({ value: 2, id: 'sectors', label: 'Weather fronts (smooth veer/back between sectors)' }),
    Object.freeze({ value: 3, id: 'rotate', label: 'Full wind rose (all sectors, smooth shifts)' })
]);

const MODE_ALIASES = new Map([
    ['0', 'fixed'],
    ['fixed', 'fixed'],
    ['steady', 'fixed'],
    ['prevailing', 'fixed'],
    ['1', 'variable'],
    ['variable', 'variable'],
    ['variable-wind-rose', 'variable'],
    ['prevailing-variable', 'variable'],
    ['weather', 'variable'],
    ['oscillate', 'variable'],
    ['oscillating', 'variable'],
    ['swing', 'variable'],
    ['seasonal', 'variable'],
    ['seasonal-swing', 'variable'],
    ['wind-rose-variable', 'variable'],
    ['2', 'sectors'],
    ['sector', 'sectors'],
    ['sectors', 'sectors'],
    ['fronts', 'sectors'],
    ['frontal', 'sectors'],
    ['weather-fronts', 'sectors'],
    ['3', 'rotate'],
    ['rotate', 'rotate'],
    ['rotating', 'rotate'],
    ['wind-rose', 'rotate'],
    ['full-wind-rose', 'rotate'],
    ['full-rose', 'rotate'],
    ['all-directions', 'rotate'],
    ['full-360', 'rotate'],
    ['rose', 'rotate']
]);

export const WIND_SECTOR_CENTERS_DEG = Object.freeze([-180, -135, -90, -45, 0, 45, 90, 135]);
const ROSE_OFFSETS_DEG = WIND_SECTOR_CENTERS_DEG;

export const WIND_SECTOR_LABELS_REL = Object.freeze([
    'Opp (-180°)',
    '-135°',
    'Cross (-90°)',
    '-45°',
    'Prevailing (0°)',
    '+45°',
    'Cross (+90°)',
    '+135°'
]);

function finite(value, fallback)
{
    const n = Number(value);
    return Number.isFinite(n) ? n : fallback;
}

function clamp(value, lo, hi)
{
    return Math.max(lo, Math.min(hi, value));
}

export function normalizeWindShiftMode(value, fallback = 'variable')
{
    if (typeof value === 'number' && Number.isFinite(value))
    {
        const byNumber = WIND_SHIFT_MODES.find((mode) => mode.value === clamp(Math.round(value), 0, 3));
        if (byNumber) return byNumber.id;
    }
    const key = String(value ?? '').trim().toLowerCase().replace(/[\s_]+/g, '-');
    if (MODE_ALIASES.has(key)) return MODE_ALIASES.get(key);
    const safeFallback = MODE_ALIASES.get(String(fallback ?? '').trim().toLowerCase().replace(/[\s_]+/g, '-'));
    return safeFallback || 'variable';
}

export function windShiftModeValue(value, fallback = 'variable')
{
    const id = normalizeWindShiftMode(value, fallback);
    return WIND_SHIFT_MODES.find((mode) => mode.id === id)?.value ?? 1;
}

export const windShiftModeCode = windShiftModeValue;

export function windShiftModeLabel(value, fallback = 'variable')
{
    const id = normalizeWindShiftMode(value, fallback);
    return WIND_SHIFT_MODES.find((mode) => mode.id === id)?.label ?? WIND_SHIFT_MODES[1].label;
}

/** Wrap an azimuth to [-180, 180]. */
export function normalizeWindAzimuthDeg(value)
{
    let deg = finite(value, 0) % 360;
    if (deg > 180) deg -= 360;
    if (deg < -180) deg += 360;
    return deg === 0 ? 0 : deg;
}

export const wrapSignedAngleDeg = normalizeWindAzimuthDeg;

/** Shortest signed turn from one bearing to another, in [-180, 180] degrees. */
export function windAngleDeltaDeg(fromDeg, toDeg)
{
    return normalizeWindAzimuthDeg(finite(toDeg, 0) - finite(fromDeg, 0));
}

export const shortestAngleDeltaDeg = windAngleDeltaDeg;

function circularDistanceDeg(a, b)
{
    return Math.abs(windAngleDeltaDeg(a, b));
}

function smootherstep01(value)
{
    const t = clamp(finite(value, 0), 0, 1);
    return t * t * t * (t * (t * 6 - 15) + 10);
}

function transitionStrength(params = {})
{
    return clamp(finite(
        params.windShiftTransition ?? params.windTransition ?? params.shiftTransition,
        0.55
    ), 0, 1);
}

function transitionUnitsForDelta(deltaDeg, params = {}, totalScheduleUnits = 32)
{
    const steps45 = Math.max(1, Math.ceil(Math.abs(deltaDeg) / 45));
    const scale = 0.45 + 1.65 * transitionStrength(params);
    // Express a frontal turn first as a fraction of the whole weather-pattern
    // cycle (~3% per 45° at default transition strength), then convert back to
    // this schedule's quota units so every mode turns smoothly without teleports.
    const cycleFraction = (0.012 + 0.020 * steps45) * scale;
    return cycleFraction * Math.max(1, finite(totalScheduleUnits, 32));
}

function prevailingAzimuthDeg(params = {})
{
    return finite(
        params.windAzimuth ?? params.windAzimuthDeg ?? params.azimuthDeg ?? params.azimuth,
        35
    );
}

function shiftRangeDeg(params = {})
{
    return clamp(
        finite(params.windShiftRange ?? params.windShiftRangeDeg ?? params.shiftRangeDeg, 55),
        0,
        180
    );
}

function sectorCount(params = {})
{
    return clamp(Math.round(finite(params.windShiftSectors ?? params.shiftSectors, 5)), 2, 9);
}

function regimeSeed(params = {})
{
    return Math.round(finite(
        params.windSeed ?? params.windShiftSeed ?? params.seed ?? params.seedSalt,
        0
    )) | 0;
}

function episodesPerCycle(params = {}, fallback = 24)
{
    return clamp(Math.round(finite(
        params.windShiftEpisodes ?? params.windEpisodesPerCycle ?? params.episodesPerCycle,
        fallback
    )), 4, 64);
}

function hash32(a = 0, b = 0, c = 0, d = 0)
{
    let h = 2166136261 >>> 0;
    for (const value of [a, b, c, d])
    {
        h ^= (Number(value) | 0) >>> 0;
        h = Math.imul(h, 16777619);
        h ^= h >>> 13;
        h = Math.imul(h, 0x5bd1e995);
    }
    return h >>> 0;
}

function unitHash(a = 0, b = 0, c = 0, d = 0)
{
    return hash32(a, b, c, d) / 4294967296;
}

/**
 * Prevailing-weighted wind-rose probabilities for the eight 45° sectors.
 * Left/right pairs always receive identical weights so the target rose never
 * favours one side of the prevailing axis.
 */
export function windRoseWeightsDeg(params = {})
{
    const range = shiftRangeDeg(params);
    if (range <= 0)
    {
        return ROSE_OFFSETS_DEG.map((offsetDeg) => ({ offsetDeg, weight: offsetDeg === 0 ? 1 : 0 }));
    }
    const spread = range / 180;
    const kappa = 0.14 + 4.70 * Math.exp(-range / 50);
    const raw = ROSE_OFFSETS_DEG.map((offsetDeg) =>
    {
        const rad = (offsetDeg * Math.PI) / 180;
        return Math.exp(kappa * (Math.cos(rad) - 1));
    });
    const rawSum = raw.reduce((sum, value) => sum + value, 0) || 1;
    const uniformMix = 0.012 + 0.28 * Math.pow(spread, 1.35);
    return ROSE_OFFSETS_DEG.map((offsetDeg, index) => ({
        offsetDeg,
        weight: (1 - uniformMix) * (raw[index] / rawSum) + uniformMix / ROSE_OFFSETS_DEG.length
    }));
}

function allocateVariableCounts(weights, episodes, seed, cycleIndex)
{
    const groups = [
        { indices: [4] },    // prevailing
        { indices: [3, 5] }, // ±45°
        { indices: [2, 6] }, // ±90°
        { indices: [1, 7] }, // ±135°
        { indices: [0] }     // opposite
    ];
    const counts = new Array(weights.length).fill(0);
    const allocated = groups.map((group) =>
    {
        const target = group.indices.reduce((sum, index) => sum + weights[index].weight, 0) * episodes;
        const unit = group.indices.length;
        const total = unit === 2 ? Math.floor(target / 2) * 2 : Math.floor(target);
        for (const index of group.indices) counts[index] = total / unit;
        return total;
    });
    let remaining = episodes - allocated.reduce((sum, value) => sum + value, 0);

    while (remaining > 0)
    {
        let bestGroup = -1;
        let bestScore = -Infinity;
        for (let groupIndex = 0; groupIndex < groups.length; groupIndex++)
        {
            const group = groups[groupIndex];
            const unit = group.indices.length;
            if (unit > remaining) continue;
            const target = group.indices.reduce((sum, index) => sum + weights[index].weight, 0) * episodes;
            const deficitPerUnit = (target - allocated[groupIndex]) / unit;
            const score = deficitPerUnit + unitHash(seed, cycleIndex, groupIndex, 0x71a3) * 1e-6;
            if (score > bestScore)
            {
                bestScore = score;
                bestGroup = groupIndex;
            }
        }
        if (bestGroup < 0) break;
        const group = groups[bestGroup];
        for (const index of group.indices) counts[index]++;
        allocated[bestGroup] += group.indices.length;
        remaining -= group.indices.length;
    }
    return counts;
}

function allocateEqualCounts(count, episodes)
{
    const base = Math.floor(episodes / count);
    const counts = new Array(count).fill(base);
    for (let i = 0; i < episodes - base * count; i++) counts[i]++;
    return counts;
}

function sequenceFromCounts(offsets, counts, seed, cycleIndex, jitterDeg, localityScale = 1)
{
    const selected = new Array(counts.length).fill(0);
    const total = counts.reduce((sum, value) => sum + value, 0);
    const sequence = [];
    const locality = clamp(finite(localityScale, 1), 0, 1.5);
    let previousOffset = null;
    let previousIndex = -1;
    let previousJitter = 0;
    let runIndex = -1;

    for (let position = 0; position < total; position++)
    {
        const candidates = offsets
            .map((offset, index) => ({ offset, index }))
            .filter(({ index }) => selected[index] < counts[index]);

        candidates.sort((a, b) =>
        {
            const score = (candidate) =>
            {
                const ideal = (counts[candidate.index] * (position + 1)) / total;
                let localityScore = 0;
                if (previousOffset !== null)
                {
                    const distance = circularDistanceDeg(candidate.offset, previousOffset);
                    if (distance <= 0.01) localityScore = 1.55;
                    else if (distance <= 45.01) localityScore = 0.55;
                    else if (distance <= 90.01) localityScore = 0.0;
                    else localityScore = (-1.15 * (distance - 90)) / 90;
                    localityScore *= locality;
                }
                return (ideal - selected[candidate.index])
                    + localityScore
                    + unitHash(seed, cycleIndex, position, candidate.offset) * 0.08;
            };
            return score(b) - score(a);
        });
        const chosen = candidates[0];
        selected[chosen.index]++;

        if (chosen.index !== previousIndex)
        {
            runIndex++;
            const globalRun = cycleIndex * Math.max(total, 1) + runIndex;
            previousJitter = jitterDeg > 0
                ? (unitHash(seed ^ 0x5f3759df, globalRun, chosen.offset, 0x27d4) * 2 - 1) * jitterDeg
                : 0;
        }
        sequence.push(chosen.offset + previousJitter);
        previousOffset = chosen.offset;
        previousIndex = chosen.index;
    }
    return sequence;
}

export function windDirectionScheduleDeg(params = {}, cycleIndex = 0)
{
    const mode = normalizeWindShiftMode(
        params.windShiftMode ?? params.windDirectionMode ?? params.shiftMode,
        'variable'
    );
    const range = shiftRangeDeg(params);
    const seed = regimeSeed(params);
    const cycle = Math.round(finite(cycleIndex, 0));

    if (mode === 'fixed' || (mode !== 'rotate' && range <= 0)) return [0];

    if (mode === 'variable')
    {
        const episodes = episodesPerCycle(params, 32);
        const weights = windRoseWeightsDeg(params);
        const counts = allocateVariableCounts(weights, episodes, seed, cycle);
        const jitter = clamp(3 + range * 0.08, 3, 12);
        return sequenceFromCounts(ROSE_OFFSETS_DEG, counts, seed, cycle, jitter);
    }

    if (mode === 'sectors')
    {
        const count = sectorCount(params);
        const offsets = Array.from({ length: count }, (_, index) =>
            count === 1 ? 0 : -range + (2 * range * index) / (count - 1));
        return offsets
            .map((offset, index) => ({ offset, key: unitHash(seed, cycle, index, 0x51f7) }))
            .sort((a, b) => a.key - b.key)
            .map(({ offset }) => offset);
    }

    const episodes = episodesPerCycle(params, 16);
    const counts = allocateEqualCounts(ROSE_OFFSETS_DEG.length, episodes);
    return sequenceFromCounts(ROSE_OFFSETS_DEG, counts, seed, cycle, 5, 0.18);
}

const timelineCache = new Map();

export function windDirectionTimelineDeg(params = {}, cycleIndex = 0)
{
    const mode = normalizeWindShiftMode(
        params.windShiftMode ?? params.windDirectionMode ?? params.shiftMode,
        'variable'
    );
    const range = shiftRangeDeg(params);
    const cycle = Math.round(finite(cycleIndex, 0));
    if (mode === 'fixed' || (mode !== 'rotate' && range <= 0))
    {
        return [Object.freeze({
            kind: 'dwell', start: 0, end: 1, durationUnits: 1,
            fromOffsetDeg: 0, toOffsetDeg: 0, deltaDeg: 0
        })];
    }

    const seed = regimeSeed(params);
    const sectors = sectorCount(params);
    const episodes = episodesPerCycle(params, mode === 'rotate' ? 16 : 32);
    const trans = Math.round(transitionStrength(params) * 1000);
    const cacheKey = `${mode}|${Math.round(range * 10)}|${sectors}|${episodes}|${trans}|${seed}|${cycle}`;
    const cached = timelineCache.get(cacheKey);
    if (cached) return cached;
    if (timelineCache.size > 256) timelineCache.clear();

    const schedule = windDirectionScheduleDeg(params, cycle);
    const runs = [];
    for (const offsetDeg of schedule)
    {
        const last = runs[runs.length - 1];
        if (last && Math.abs(windAngleDeltaDeg(last.offsetDeg, offsetDeg)) <= 1e-9)
        {
            last.units++;
        }
        else
        {
            runs.push({ offsetDeg, units: 1 });
        }
    }

    const transitionAfterRun = runs.map((run, runIndex) =>
    {
        const nextOffsetDeg = runIndex + 1 < runs.length
            ? runs[runIndex + 1].offsetDeg
            : (windDirectionScheduleDeg(params, cycle + 1)[0] || 0);
        let deltaDeg = windAngleDeltaDeg(run.offsetDeg, nextOffsetDeg);
        if (Math.abs(Math.abs(deltaDeg) - 180) <= 1e-9)
        {
            deltaDeg = unitHash(seed, cycle, runIndex, 0x6d2b) < 0.5 ? -180 : 180;
        }
        if (Math.abs(deltaDeg) <= 1e-9) return null;
        return {
            kind: 'transition',
            durationUnits: transitionUnitsForDelta(deltaDeg, params, schedule.length),
            fromOffsetDeg: run.offsetDeg,
            toOffsetDeg: run.offsetDeg + deltaDeg,
            deltaDeg
        };
    });

    const rawSegments = [];
    runs.forEach((run, runIndex) =>
    {
        rawSegments.push({
            kind: 'dwell',
            durationUnits: run.units,
            fromOffsetDeg: run.offsetDeg,
            toOffsetDeg: run.offsetDeg,
            deltaDeg: 0
        });
        if (transitionAfterRun[runIndex]) rawSegments.push(transitionAfterRun[runIndex]);
    });

    const totalUnits = rawSegments.reduce((sum, segment) => sum + segment.durationUnits, 0) || 1;
    let cursor = 0;
    const built = rawSegments.map((segment, index) =>
    {
        const start = cursor / totalUnits;
        cursor += segment.durationUnits;
        const end = index === rawSegments.length - 1 ? 1 : cursor / totalUnits;
        return Object.freeze({ ...segment, start, end });
    });

    timelineCache.set(cacheKey, built);
    return built;
}

export function windShiftOffsetDeg(params = {}, cycles = 0)
{
    const mode = normalizeWindShiftMode(
        params.windShiftMode ?? params.windDirectionMode ?? params.shiftMode,
        'variable'
    );
    const range = shiftRangeDeg(params);
    if (mode === 'fixed' || (mode !== 'rotate' && range <= 0)) return 0;

    const c = finite(cycles, 0);
    const cycleIndex = Math.floor(c);
    const fraction = clamp(c - cycleIndex, 0, 1);
    const timeline = windDirectionTimelineDeg(params, cycleIndex);
    const segment = timeline.find((entry) => fraction < entry.end) || timeline[timeline.length - 1];
    if (!segment || segment.kind === 'dwell') return segment?.fromOffsetDeg || 0;
    const local = (fraction - segment.start) / Math.max(1e-9, segment.end - segment.start);
    return normalizeWindAzimuthDeg(segment.fromOffsetDeg + segment.deltaDeg * smootherstep01(local));
}

export const windDirectionOffsetDeg = windShiftOffsetDeg;

export function effectiveWindShiftPeriod(params = {})
{
    return clamp(
        finite(params.windShiftPeriod ?? params.windShiftPeriodSteps ?? params.shiftPeriodSteps, 720),
        240,
        36000
    );
}

export function windCyclesAtStep(params = {}, step = 0)
{
    return Math.max(0, finite(step, 0)) / effectiveWindShiftPeriod(params);
}

/** Effective azimuth in [0, 360) degrees (direction wind blows TOWARD). */
export function effectiveWindAzimuthDeg(params = {}, cycles = 0)
{
    const raw = prevailingAzimuthDeg(params) + windShiftOffsetDeg(params, cycles);
    return ((raw % 360) + 360) % 360;
}

export function effectiveWindAzimuthAtStep(params = {}, step = 0)
{
    return effectiveWindAzimuthDeg(params, windCyclesAtStep(params, step));
}

export function sampleWindDirectionSequenceDeg(params = {}, totalCycles = 1, maxSamples = 17)
{
    const mode = normalizeWindShiftMode(
        params.windShiftMode ?? params.windDirectionMode ?? params.shiftMode,
        'variable'
    );
    const prevailing = ((prevailingAzimuthDeg(params) % 360) + 360) % 360;
    if (mode === 'fixed') return Array.from({ length: 5 }, () => prevailing);

    const cycles = Math.max(0.001, finite(totalCycles, 1));
    const cap = clamp(Math.round(finite(maxSamples, 17)), 2, 32);
    const all = [];
    const wholeCycles = Math.ceil(cycles);
    for (let cycleIndex = 0; cycleIndex < wholeCycles; cycleIndex++)
    {
        const timeline = windDirectionTimelineDeg(params, cycleIndex);
        for (const segment of timeline)
        {
            const centre = cycleIndex + (segment.start + segment.end) * 0.5;
            if (centre <= cycles + 1e-9)
            {
                all.push(effectiveWindAzimuthDeg(params, centre));
            }
        }
    }
    if (!all.length) return [prevailing];
    if (all.length <= cap) return all;
    return Array.from({ length: cap }, (_, index) =>
        all[Math.round((index * (all.length - 1)) / (cap - 1))]);
}

export function windSectorIndexForOffsetDeg(offsetDeg)
{
    const wrapped = normalizeWindAzimuthDeg(offsetDeg);
    let best = 4;
    let bestDist = 1e9;
    for (let i = 0; i < WIND_SECTOR_CENTERS_DEG.length; i++)
    {
        const d = Math.abs(windAngleDeltaDeg(wrapped, WIND_SECTOR_CENTERS_DEG[i]));
        if (d < bestDist)
        {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

export function computeWindDirectionSectorStats(samplesDeg = [], prevailingDeg = 35)
{
    const counts = new Array(8).fill(0);
    const n = Array.isArray(samplesDeg) ? samplesDeg.length : 0;
    for (let i = 0; i < n; i++)
    {
        const offset = windAngleDeltaDeg(prevailingDeg, samplesDeg[i]);
        const sector = windSectorIndexForOffsetDeg(offset);
        counts[sector] += 1;
    }
    const denom = Math.max(1, n);
    const shares = counts.map(c => c / denom);
    return { counts, shares, totalSamples: n };
}

export function describeWindRegime(params = {})
{
    const mode = normalizeWindShiftMode(
        params.windShiftMode ?? params.windDirectionMode ?? params.shiftMode,
        'variable'
    );
    const range = Math.round(shiftRangeDeg(params));
    const period = Math.round(effectiveWindShiftPeriod(params));
    if (mode === 'fixed') return 'fixed prevailing direction';
    if (mode === 'variable') return `variable wind rose · spread ${range}° · ${period} steps/pattern`;
    if (mode === 'sectors') return `${sectorCount(params)} weather-front sectors (±${range}°) · ${period} steps/pattern`;
    return `full wind rose · all 8 sectors · ${period} steps/pattern`;
}

// =============================================================================
// Meteorological Compass Helpers (+X = East, -Z = North)
// =============================================================================

const COMPASS_16 = [
    'N', 'NNE', 'NE', 'ENE', 'E', 'ESE', 'SE', 'SSE',
    'S', 'SSW', 'SW', 'WSW', 'W', 'WNW', 'NW', 'NNW'
];

function wrapAzimuth360(deg)
{
    const n = Number(deg);
    if (!Number.isFinite(n)) return 0;
    return ((n % 360) + 360) % 360;
}

function compassPoint16(compassDeg)
{
    const b = wrapAzimuth360(compassDeg);
    return COMPASS_16[Math.round(b / 22.5) % 16];
}

// World coordinates match the 3D viewport camera: +X is East and -Z is North, so
// azimuth 0° blows toward +X (East), 90° toward +Z (South), 180° toward -X
// (West), and 270° toward -Z (North). Meteorological wind names describe where
// the wind comes FROM ("westerly" = from West, blowing East), so expose both.
export function windCompassFromAzimuth(azimuthDeg)
{
    const az = wrapAzimuth360(azimuthDeg);
    const wx = Math.cos((az * Math.PI) / 180);
    const wz = Math.sin((az * Math.PI) / 180);
    const towardCompassDeg = wrapAzimuth360((Math.atan2(wx, -wz) * 180) / Math.PI);
    const fromCompassDeg = wrapAzimuth360(towardCompassDeg + 180);
    return {
        azimuthDeg: az,
        wx,
        wz,
        towardDeg: towardCompassDeg,
        towardPoint: compassPoint16(towardCompassDeg),
        fromDeg: fromCompassDeg,
        fromPoint: compassPoint16(fromCompassDeg)
    };
}

// Convert a meteorological "wind FROM compass bearing" (0° = from North, blowing
// South; 270° = from West, blowing East) into the internal `windAzimuth`.
export function azimuthForWindFromBearing(fromCompassDeg)
{
    const towardRad = ((wrapAzimuth360(fromCompassDeg) + 180) * Math.PI) / 180;
    const wx = Math.sin(towardRad);
    const wz = -Math.cos(towardRad);
    return wrapAzimuth360((Math.atan2(wz, wx) * 180) / Math.PI);
}

export const COMPASS_FROM_PRESETS = Object.freeze([
    { label: 'From N',  fromDeg: 0,   tip: 'Northerly wind — blows toward South (+Z)' },
    { label: 'From NE', fromDeg: 45,  tip: 'North-easterly wind — blows toward SW' },
    { label: 'From E',  fromDeg: 90,  tip: 'Easterly wind — blows toward West (-X)' },
    { label: 'From SE', fromDeg: 135, tip: 'South-easterly wind — blows toward NW' },
    { label: 'From S',  fromDeg: 180, tip: 'Southerly wind — blows toward North (-Z)' },
    { label: 'From SW', fromDeg: 225, tip: 'South-westerly wind — blows toward NE' },
    { label: 'From W',  fromDeg: 270, tip: 'Westerly wind — blows toward East (+X)' },
    { label: 'From NW', fromDeg: 315, tip: 'North-westerly wind — blows toward SE' }
]);
