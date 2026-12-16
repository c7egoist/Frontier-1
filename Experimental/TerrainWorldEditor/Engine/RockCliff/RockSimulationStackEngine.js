// =============================================================================
// RockSimulationStackEngine.js — Composable Real-Time Simulation Layers for
// RockFormation 2.0 (Starting with `5079e133` 3D Wind Erosion & Saltation)
//
// Modeled directly on eosclient0001-rgb/Frontier@5079e133744eef7bb3a8bd22cab148d1fc4e3325:
//   - `src/erosion/terrain-stack-pipeline.js` (`SIM_PROCESS_DEFS`, `applyLiveWindLayerParams`)
//   - `src/erosion/terrain-stack-presets.js` (`TERRAIN_LAYER_TYPES['wind-erosion']`)
//   - `src/erosion/erosion-presets.js` (`DEFAULT_EROSION_PARAMS`)
// =============================================================================

import { evaluateSparseSdf } from './Core/SparseSdfBrickGrid.js';
import {
    WIND_SHIFT_MODES,
    WIND_SECTOR_CENTERS_DEG,
    WIND_SECTOR_LABELS_REL,
    normalizeWindShiftMode,
    windShiftModeCode,
    effectiveWindAzimuthAtStep,
    describeWindRegime,
    windCompassFromAzimuth,
    computeWindDirectionSectorStats
} from './WindRegime.js';
import {
    ROCK_HARDNESS_MODES,
    rockHardnessModeCode,
    normalizeRockHardnessMode,
    createPersistentSdfProcessTool,
    createLiveWindParticleSwarm,
    redistanceSdfNarrowBand,
    runWindStreamlineBatch,
    sanitizeSparseSdfNaNs
} from './RockSdfWindErosion.js';
import {
    createLiveRainDropletSwarm,
    stepLiveRainDropletSwarm,
    runRainStreamlineBatch
} from './RockSdfRainErosion.js';

function clamp(v, lo, hi)
{
    return Math.max(lo, Math.min(hi, v));
}

function numOr(v, fb)
{
    const n = Number(v);
    return Number.isFinite(n) ? n : fb;
}

// =============================================================================
// 1. Exact `5079e133` Wind Erosion Defaults & Simulation Process Registry
// =============================================================================

export const DEFAULT_ROCK2_WIND_EROSION_PARAMS = Object.freeze({
    bakeSteps: 0,
    windSpeed: 0.74,
    windAzimuth: 328,
    windShiftMode: 0,       // 0=single fixed direction (flows around rock), 1=variable rose, 2=sectors, 3=full rose
    windShiftRange: 0,
    windShiftPeriod: 720,
    windErosionRate: 1.10,
    windAbrasion: 1.15,
    windDeflation: 0.72,
    windDeposition: 0.55,
    windTurbulence: 0.24,
    windGustiness: 0.25,
    windSandSupply: 0.85,
    windCurtainHeight: 0.42,
    windStreamlining: 0.80,
    windFluting: 0.68,
    edgeProtection: 0.58,
    particleSizeMean: 0.35,   // mm (medium quartz sand; 0.12 = fine silt/sand, 1.10 = coarse desert grit)
    particleSizeSpread: 0.72, // 0 = uniform monodisperse, 0.72 = natural log-normal polydisperse sand/granules
    impactForceScale: 1.00,   // physical Hertzian/Finnie surface impact force multiplier
    rockHardnessType: 0,      // 0=Hetero Sedimentary, 1=Noisy Patchy Breccia, 2=Concretionary, 3=Cross-Bedded, 4=Crystalline, 5=Caprock Badlands
    rockHardness: 0.44,
    hardnessVariation: 0.74,  // spatial randomness (varied bed thicknesses, lenses, cementation, clasts)
    hardnessScale: 1.00,      // 3D spatial scale of rock hardness features
    strataStrength: 0.90,
    strataFreq: 4.5,
    caprockHardness: 0.80,
    dipDeg: 6,
    strikeDeg: 18,
    jointDensity: 0.52,
    cleavageStrength: 0.90,
    seed: 4029
});

export const DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS = Object.freeze({
    bakeSteps: 0,
    rainIntensity: 0.76,
    erosionStrength: 0.85,
    sedimentCapacity: 0.85,
    depositionRate: 0.36,
    evaporation: 0.14,
    headwaterFlow: 0.28,
    rillMeander: 0.68,
    rillConvergence: 0.76,
    edgeProtection: 0.72,
    hardnessRespect: 0.88,
    dropletSizeMean: 1.85,    // mm (medium storm drops; 0.65 = drizzle, 3.20 = heavy convective cloudburst)
    dropletSizeSpread: 0.68,  // 0 = uniform monodisperse drops, 0.68 = realistic Marshall-Palmer storm spectrum
    rainSlant: 0.14,          // wind-driven rain slant [0 .. 0.85]
    rainAzimuth: 328,         // compass bearing for slanted rain
    rockHardnessType: 0,      // 0=Hetero Sedimentary, 1=Noisy Patchy Breccia, 2=Concretionary, 3=Cross-Bedded, 4=Crystalline, 5=Caprock Badlands
    rockHardness: 0.42,
    hardnessVariation: 0.76,
    hardnessScale: 1.00,
    strataStrength: 0.90,
    strataFreq: 4.5,
    caprockHardness: 0.82,
    dipDeg: 6,
    strikeDeg: 18,
    jointDensity: 0.56,
    seed: 4029
});

export const ROCK2_WIND_SHIFT_MODE_OPTIONS = Object.freeze([
    ['Single direction (flows around rock)', '0'],
    ['Variable wind rose (natural)', '1'],
    ['Weather-front sectors', '2'],
    ['Full wind rose (all directions)', '3']
]);

export const ROCK2_HARDNESS_TYPE_OPTIONS = Object.freeze(
    ROCK_HARDNESS_MODES.map(m => Object.freeze([m.label, String(m.code)]))
);

// Composable Simulation Seasons Registry (`5079e133` `SIM_PROCESS_DEFS`:
// Hydraulic / Rain Erosion + Wind Erosion & Saltation for RockFormation 2.0).
export const ROCK2_SIM_PROCESS_DEFS = Object.freeze([
    {
        id: 'hydraulic',
        flag: 'simHydraulicPlaying',
        label: 'Rain & hydraulic runoff',
        short: 'Rain',
        accent: '#38bdf8',
        layerTypes: ['hydraulic-erosion']
    },
    {
        id: 'wind',
        flag: 'simWindPlaying',
        label: 'Wind erosion & saltation',
        short: 'Wind',
        accent: '#f59e0b',
        layerTypes: ['wind-erosion']
    }
]);

export const ROCK2_SIM_LAYER_SPECS = Object.freeze({
    'hydraulic-erosion': {
        type: 'hydraulic-erosion',
        category: 'simulation',
        name: 'Hydraulic Erosion (Rain & Runoff)',
        defaultName: 'Hydraulic erosion (rain & runoff)',
        shortBadge: 'RAIN',
        accent: '#38bdf8',
        desc: 'Real-time 3D Pure-SDF rain & hydraulic runoff erosion from 5079e133: polydisperse storm raindrops, kinetic splash detachment, 3D tangent-plane dendritic rills, overhang drip-line waterfalls (zero ceiling tunneling), stepped caprock knickpoints, and basal alluvial aprons.',
        reads: ['3D Rock SDF', 'Surface Normal', '3D Hardness', 'Slope & Concavity'],
        writes: ['3D Rock SDF', 'Rill Incision Δ', 'Alluvial Apron', 'Runoff Wetness'],
        defaults: { ...DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS },
        summary(p = {})
        {
            const rainPct = Math.round(numOr(p.rainIntensity, 0.76) * 100);
            const dropMm = numOr(p.dropletSizeMean, 1.85).toFixed(2);
            const hm = ROCK_HARDNESS_MODES[rockHardnessModeCode(p.rockHardnessType, 0)]?.short || 'SEDIMENT';
            return `${hm} · Rain ${rainPct}% · ${dropMm}mm drops · Str ${numOr(p.erosionStrength, 0.85).toFixed(2)}×`;
        },
        sections: [
            {
                id: 'hardness',
                title: '3D Rock Hardness & Geological Lithology',
                controls: [
                    { key: 'rockHardnessType',  label: 'Rock Hardness Preset',    kind: 'select', options: ROCK2_HARDNESS_TYPE_OPTIONS },
                    { key: 'rockHardness',      label: 'Mean Rock Hardness',      min: 0.05, max: 0.95, step: 0.02, decimals: 2, unit: 'H' },
                    { key: 'hardnessVariation', label: 'Hardness Randomness',     min: 0.0,  max: 1.0,  step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'hardnessScale',     label: 'Lithology Feature Scale', min: 0.35, max: 2.50, step: 0.05, decimals: 2, unit: '×' },
                    { key: 'strataStrength',    label: 'Hard / Soft Contrast',    min: 0.0,  max: 1.2,  step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'strataFreq',        label: 'Bed / Set Density',       min: 1.5,  max: 14.0, step: 0.5,  decimals: 1, unit: '×' },
                    { key: 'caprockHardness',   label: 'Caprock Rim Shield',      min: 0.0,  max: 1.0,  step: 0.02, decimals: 2, unit: 'H' },
                    { key: 'dipDeg',            label: 'Bedding Dip',             min: 0,    max: 75,   step: 1,    decimals: 0, unit: '°' },
                    { key: 'strikeDeg',         label: 'Bedding Strike',          min: 0,    max: 360,  step: 2,    decimals: 0, unit: '°' },
                    { key: 'jointDensity',      label: 'Fault / Joint Weakness',  min: 0.0,  max: 1.0,  step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'hardnessRespect',   label: 'Hardness Selectivity',    min: 0.0,  max: 1.0,  step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'bakeSteps',         label: 'Pre-Baked Steps (Eval)',  min: 0,    max: 180,  step: 10,   decimals: 0, unit: ' st', nonLive: true }
                ]
            },
            {
                id: 'rainfall',
                title: 'Rainfall & Polydisperse Storm Droplets',
                controls: [
                    { key: 'rainIntensity',     label: 'Rain Intensity',          min: 0.0,  max: 1.4,  step: 0.02, decimals: 2, unit: '×' },
                    { key: 'dropletSizeMean',   label: 'Mean Raindrop Size',      min: 0.50, max: 4.20, step: 0.05, decimals: 2, unit: ' mm' },
                    { key: 'dropletSizeSpread', label: 'Drop Size Randomness',    min: 0.0,  max: 1.0,  step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'headwaterFlow',     label: 'Crest Catchment Seep',    min: 0.0,  max: 1.2,  step: 0.02, decimals: 2, unit: '×' },
                    { key: 'rainSlant',         label: 'Wind-Driven Rain Slant',  min: 0.0,  max: 0.80, step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'rainAzimuth',       label: 'Rain Slant Azimuth (→)',  min: 0,    max: 360,  step: 1,    decimals: 0, unit: '°' }
                ]
            },
            {
                id: 'runoff',
                title: 'Hydraulic Stream Power, Rills & Alluvial Aprons',
                controls: [
                    { key: 'erosionStrength',   label: 'Erosion Strength',        min: 0.05, max: 1.4,  step: 0.02, decimals: 2, unit: '×' },
                    { key: 'sedimentCapacity',  label: 'Sediment Capacity',       min: 0.05, max: 1.5,  step: 0.02, decimals: 2, unit: '×' },
                    { key: 'rillConvergence',   label: 'Dendritic Convergence',   min: 0.0,  max: 1.2,  step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'rillMeander',       label: '3D Rill Meander',         min: 0.0,  max: 1.2,  step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'edgeProtection',    label: 'Convex Rim Protection',   min: 0.0,  max: 1.0,  step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'depositionRate',    label: 'Alluvial Deposition',     min: 0.0,  max: 1.3,  step: 0.02, decimals: 2, unit: '×' },
                    { key: 'evaporation',       label: 'Evaporation Rate',        min: 0.01, max: 0.65, step: 0.01, decimals: 2, unit: 'w' }
                ]
            }
        ]
    },
    'wind-erosion': {
        type: 'wind-erosion',
        category: 'simulation',
        name: 'Wind Erosion & Sandblasting',
        defaultName: 'Wind erosion & sandblasting',
        shortBadge: 'WIND',
        accent: '#f59e0b',
        desc: 'Real-time 3D Pure-SDF aeolian wind erosion & saltation from 5079e133: turbulent eddies, 3D rock-flank wrap, upwind shelter shadows, basal saltation-curtain pedestal undercutting, domain-warped vertical fluting, and lee fine-sand deposition.',
        reads: ['3D Rock SDF', 'Surface Normal', '3D Hardness', 'Upwind Shelter'],
        writes: ['3D Rock SDF', 'Abrasion Δ', 'Lee Sand Drift', 'Wind Exposure'],
        defaults: { ...DEFAULT_ROCK2_WIND_EROSION_PARAMS },
        summary(p = {})
        {
            const mode = normalizeWindShiftMode(p.windShiftMode ?? DEFAULT_ROCK2_WIND_EROSION_PARAMS.windShiftMode);
            const range = Math.round(numOr(p.windShiftRange, DEFAULT_ROCK2_WIND_EROSION_PARAMS.windShiftRange));
            const shift = mode === 'rotate'
                ? ' · full wind rose'
                : mode === 'sectors'
                    ? ` · fronts ±${range}°`
                    : mode === 'variable'
                        ? ` · rose ±${range}°`
                        : ' · 1-dir wrap';
            const baked = (p.bakeSteps || 0) > 0 ? `${Math.round(p.bakeSteps)} baked · ` : '';
            const c = windCompassFromAzimuth(p.windAzimuth ?? 235);
            const hCode = rockHardnessModeCode(p.rockHardnessType ?? 0, 0);
            const hShort = ['Sediment', 'NoisyRock', 'Concretion', 'CrossBed', 'Granite', 'Caprock'][hCode] || 'Sediment';
            const dMm = numOr(p.particleSizeMean, 0.35).toFixed(2);
            return `${baked}${Math.round(numOr(p.windSpeed, 0.72) * 100)}% from ${c.fromPoint}${shift} · ${hShort} · ${dMm}mm`;
        },
        sections: [
            {
                id: 'competency',
                title: '3D Rock Hardness & Geological Lithology',
                controls: [
                    { key: 'rockHardnessType',  label: 'Rock Hardness Preset',    kind: 'select', options: ROCK2_HARDNESS_TYPE_OPTIONS },
                    { key: 'rockHardness',      label: 'Base Rock Hardness',      min: 0.05, max: 0.95, step: 0.02, decimals: 2, unit: 'H' },
                    { key: 'hardnessVariation', label: 'Hardness Randomness',     min: 0.0,  max: 1.0,  step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'hardnessScale',     label: 'Lithology Feature Scale', min: 0.35, max: 2.40, step: 0.05, decimals: 2, unit: '×' },
                    { key: 'strataStrength',    label: 'Hard / Soft Contrast',    min: 0.0,  max: 1.0,  step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'strataFreq',        label: 'Bed / Set Density',       min: 1.5,  max: 16.0, step: 0.5,  decimals: 1, unit: '×' },
                    { key: 'caprockHardness',   label: 'Caprock Rim Shield',      min: 0.0,  max: 1.0,  step: 0.02, decimals: 2, unit: 'H' },
                    { key: 'dipDeg',            label: 'Bedding Dip',             min: 0,    max: 75,   step: 1,    decimals: 0, unit: '°' },
                    { key: 'strikeDeg',         label: 'Bedding Strike',          min: 0,    max: 360,  step: 2,    decimals: 0, unit: '°' },
                    { key: 'jointDensity',      label: 'Fault / Joint Weakness',  min: 0.0,  max: 1.0,  step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'bakeSteps',         label: 'Pre-Baked Steps (Eval)',  min: 0,    max: 240,  step: 10,   decimals: 0, unit: ' st', nonLive: true }
                ]
            },
            {
                id: 'particles',
                title: 'Polydisperse Grain Sizes & Surface Impact Force',
                controls: [
                    { key: 'particleSizeMean',   label: 'Mean Grain Size',         min: 0.10, max: 1.50, step: 0.02, decimals: 2, unit: ' mm' },
                    { key: 'particleSizeSpread', label: 'Grain Size Randomness',   min: 0.00, max: 1.00, step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'impactForceScale',   label: 'Surface Impact Force',    min: 0.25, max: 2.25, step: 0.05, decimals: 2, unit: '×' }
                ]
            },
            {
                id: 'regime',
                title: 'Wind Direction & Speed (1-Dir Wrap)',
                controls: [
                    { key: 'windSpeed',       label: 'Wind Speed',             min: 0.0, max: 1.25, step: 0.02, decimals: 2, unit: '×' },
                    { key: 'windAzimuth',     label: 'Wind Azimuth (→)',       min: 0,   max: 360,  step: 1,    decimals: 0, unit: '°' },
                    { key: 'windShiftMode',   label: 'Directional Mode',       kind: 'select', options: ROCK2_WIND_SHIFT_MODE_OPTIONS },
                    { key: 'windShiftRange',  label: 'Wind-Rose Spread',       min: 0,   max: 180,  step: 5,    decimals: 0, unit: '°' },
                    { key: 'windShiftPeriod', label: 'Weather-Pattern Cycle',  min: 240, max: 3600, step: 60,   decimals: 0, unit: ' st' },
                    { key: 'windGustiness',   label: 'Gustiness',              min: 0.0, max: 1.0,  step: 0.02, decimals: 2, unit: 'w' }
                ]
            },
            {
                id: 'flow',
                title: '3D Obstacle Flow Wrap & Shelter',
                controls: [
                    { key: 'windStreamlining', label: '3D Flank Wrap Around Rock', min: 0.0, max: 1.0, step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'edgeProtection',   label: 'Hard Rim / Keel Guard',     min: 0.0, max: 0.9, step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'windTurbulence',   label: 'Micro Shear',               min: 0.0, max: 1.0, step: 0.02, decimals: 2, unit: 'w' }
                ]
            },
            {
                id: 'abrasion',
                title: 'Sandblasting, Saltation Curtain & Fluting',
                controls: [
                    { key: 'windErosionRate',   label: 'Wind Erosion Rate',        min: 0.0,  max: 1.5, step: 0.02, decimals: 2, unit: '×' },
                    { key: 'windAbrasion',      label: 'Rock Sandblasting',        min: 0.0,  max: 1.5, step: 0.02, decimals: 2, unit: '×' },
                    { key: 'windSandSupply',    label: 'Saltation Sand Supply',    min: 0.0,  max: 1.2, step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'windCurtainHeight', label: 'Saltation Curtain Height', min: 0.05, max: 1.0, step: 0.02, decimals: 2, unit: 'h' },
                    { key: 'windFluting',       label: '3D Windward Fluting',      min: 0.0,  max: 1.0, step: 0.02, decimals: 2, unit: 'w' },
                    { key: 'windDeflation',     label: 'Fine Dust Deflation',      min: 0.0,  max: 1.5, step: 0.02, decimals: 2, unit: '×' },
                    { key: 'windDeposition',    label: 'Lee Drift Deposition',     min: 0.0,  max: 1.5, step: 0.02, decimals: 2, unit: '×' }
                ]
            }
        ]
    }
});

export const ROCK2_SIM_LAYER_CATALOG = Object.freeze(
    Object.values(ROCK2_SIM_LAYER_SPECS)
);

export const ROCK2_HYDRAULIC_EROSION_PRESETS = Object.freeze([
    {
        id: 'monsoon_gully_rills',
        name: 'Monsoon Cliff Gullies & Rills',
        shortBadge: 'GULLIES',
        subtitle: '5079e133 dendritic cliff runoff carving branching gullies into softer shale/siltstone beds with stepped sandstone knickpoint ledges',
        params: {
            ...DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS,
            rainIntensity: 0.84,
            erosionStrength: 0.94,
            sedimentCapacity: 0.90,
            depositionRate: 0.34,
            evaporation: 0.12,
            headwaterFlow: 0.34,
            rillMeander: 0.68,
            rillConvergence: 0.84,
            edgeProtection: 0.72,
            dropletSizeMean: 2.15,
            dropletSizeSpread: 0.72,
            rainSlant: 0.14,
            rockHardnessType: 0,
            rockHardness: 0.42,
            hardnessVariation: 0.78,
            hardnessScale: 1.00,
            strataStrength: 0.92,
            strataFreq: 4.5,
            caprockHardness: 0.84,
            dipDeg: 5,
            jointDensity: 0.56
        }
    },
    {
        id: 'badlands_mudstone_rills',
        name: 'Badlands Hoodoo Rill Network',
        shortBadge: 'BADLANDS',
        subtitle: 'Fine branching rill flutes etched into recessive mudstone beneath a resistant caprock rim that sheds waterfall curtains',
        params: {
            ...DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS,
            rainIntensity: 0.78,
            erosionStrength: 0.98,
            sedimentCapacity: 0.86,
            depositionRate: 0.30,
            evaporation: 0.16,
            headwaterFlow: 0.24,
            rillMeander: 0.56,
            rillConvergence: 0.92,
            edgeProtection: 0.78,
            dropletSizeMean: 1.55,
            dropletSizeSpread: 0.64,
            rainSlant: 0.10,
            rockHardnessType: 5,
            rockHardness: 0.36,
            hardnessVariation: 0.82,
            hardnessScale: 0.95,
            strataStrength: 0.96,
            strataFreq: 5.5,
            caprockHardness: 0.94
        }
    },
    {
        id: 'cloudburst_splash_breccia',
        name: 'Cloudburst on Patchy Tuff',
        shortBadge: 'CLOUDBURST',
        subtitle: 'Heavy 2.9mm convective storm raindrops + splash impulse excavating irregular winding chutes around hard volcanic clasts',
        params: {
            ...DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS,
            rainIntensity: 1.02,
            erosionStrength: 0.96,
            sedimentCapacity: 0.95,
            depositionRate: 0.38,
            evaporation: 0.10,
            headwaterFlow: 0.38,
            rillMeander: 0.84,
            rillConvergence: 0.72,
            edgeProtection: 0.64,
            dropletSizeMean: 2.90,
            dropletSizeSpread: 0.84,
            rainSlant: 0.26,
            rainAzimuth: 315,
            rockHardnessType: 1,
            rockHardness: 0.42,
            hardnessVariation: 0.88,
            hardnessScale: 1.05,
            strataStrength: 0.92,
            jointDensity: 0.60
        }
    },
    {
        id: 'karst_flute_dissolution',
        name: 'Joint-Guided Chutes & Karren',
        shortBadge: 'JOINTS',
        subtitle: 'Steep channelized rill flutes & structural clefts focused along intersecting 3D fracture corridors in competent rock',
        params: {
            ...DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS,
            rainIntensity: 0.80,
            erosionStrength: 0.92,
            sedimentCapacity: 0.88,
            depositionRate: 0.18,
            evaporation: 0.14,
            headwaterFlow: 0.30,
            rillMeander: 0.46,
            rillConvergence: 0.88,
            edgeProtection: 0.76,
            dropletSizeMean: 1.95,
            dropletSizeSpread: 0.68,
            rainSlant: 0.08,
            rockHardnessType: 4,
            rockHardness: 0.56,
            hardnessVariation: 0.86,
            hardnessScale: 1.05,
            strataStrength: 0.88,
            caprockHardness: 0.84,
            dipDeg: 20,
            jointDensity: 0.86
        }
    },
    {
        id: 'crossbed_seep_alcoves',
        name: 'Cross-Bedded Pour-Over & Seeps',
        shortBadge: 'CROSSBED',
        subtitle: 'Crestpour-over streams deflected diagonally across sweeping Navajo sandstone foreset laminae',
        params: {
            ...DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS,
            rainIntensity: 0.76,
            erosionStrength: 0.88,
            sedimentCapacity: 0.84,
            depositionRate: 0.32,
            evaporation: 0.15,
            headwaterFlow: 0.44,
            rillMeander: 0.74,
            rillConvergence: 0.78,
            edgeProtection: 0.74,
            dropletSizeMean: 1.80,
            dropletSizeSpread: 0.66,
            rainSlant: 0.16,
            rockHardnessType: 3,
            rockHardness: 0.40,
            hardnessVariation: 0.80,
            hardnessScale: 1.00,
            strataStrength: 0.94,
            strataFreq: 5.5,
            caprockHardness: 0.80,
            dipDeg: 22,
            strikeDeg: 35
        }
    },
    {
        id: 'piedmont_alluvial_apron',
        name: 'Cliff Gullies & Alluvial Apron',
        shortBadge: 'ALLUVIAL',
        subtitle: 'Erodes upper catchment rills and deposits sorted alluvial sediment fans onto flat ledges & basal piedmont toes',
        params: {
            ...DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS,
            rainIntensity: 0.88,
            erosionStrength: 0.90,
            sedimentCapacity: 0.74,
            depositionRate: 0.88,
            evaporation: 0.18,
            headwaterFlow: 0.36,
            rillMeander: 0.70,
            rillConvergence: 0.82,
            edgeProtection: 0.70,
            dropletSizeMean: 2.25,
            dropletSizeSpread: 0.74,
            rainSlant: 0.12,
            rockHardnessType: 0,
            rockHardness: 0.40,
            hardnessVariation: 0.76,
            hardnessScale: 1.00,
            strataStrength: 0.90,
            strataFreq: 4.5,
            caprockHardness: 0.82
        }
    }
]);

export const ROCK2_WIND_EROSION_PRESETS = Object.freeze([
    {
        id: 'utah_yardang',
        name: 'Heterogeneous Sedimentary',
        shortBadge: 'SEDIMENT',
        subtitle: 'Non-uniform fluvial/aeolian beds with varied bed thicknesses, lateral pinch-outs, diagenetic lenses & polydisperse quartz sand',
        params: {
            ...DEFAULT_ROCK2_WIND_EROSION_PARAMS,
            windSpeed: 0.80,
            windAzimuth: 328,
            windShiftMode: 0,
            windShiftRange: 0,
            windErosionRate: 1.15,
            windAbrasion: 1.18,
            windStreamlining: 0.84,
            windFluting: 0.80,
            windCurtainHeight: 0.46,
            windDeposition: 0.42,
            particleSizeMean: 0.36,
            particleSizeSpread: 0.76,
            impactForceScale: 1.05,
            rockHardnessType: 0,
            rockHardness: 0.42,
            hardnessVariation: 0.82,
            hardnessScale: 1.00,
            strataStrength: 0.92,
            strataFreq: 5.5,
            caprockHardness: 0.78
        }
    },
    {
        id: 'noisy_breccia_tuff',
        name: 'Noisy Patchy Breccia / Tuff',
        shortBadge: 'NOISY ROCK',
        subtitle: 'Random 3D volcanic clasts & mineral cores in softer tuff matrix — zero periodic stripes, sculpted by heavy mixed grit',
        params: {
            ...DEFAULT_ROCK2_WIND_EROSION_PARAMS,
            windSpeed: 0.82,
            windAzimuth: 328,
            windShiftMode: 0,
            windShiftRange: 0,
            windErosionRate: 1.20,
            windAbrasion: 1.22,
            windStreamlining: 0.80,
            windFluting: 0.74,
            windCurtainHeight: 0.48,
            windDeposition: 0.32,
            particleSizeMean: 0.48,
            particleSizeSpread: 0.86,
            impactForceScale: 1.18,
            rockHardnessType: 1,
            rockHardness: 0.36,
            hardnessVariation: 0.90,
            hardnessScale: 0.95,
            strataStrength: 0.94,
            caprockHardness: 0.72,
            jointDensity: 0.58
        }
    },
    {
        id: 'concretionary_goblin',
        name: 'Concretionary Knots (Goblin)',
        shortBadge: 'CONCRETION',
        subtitle: 'Random 3D ironstone concretions resist sandblasting as protruding knobs while surrounding friable host sandstone recedes',
        params: {
            ...DEFAULT_ROCK2_WIND_EROSION_PARAMS,
            windSpeed: 0.80,
            windAzimuth: 328,
            windShiftMode: 0,
            windShiftRange: 0,
            windErosionRate: 1.22,
            windAbrasion: 1.24,
            windStreamlining: 0.82,
            windFluting: 0.66,
            windCurtainHeight: 0.44,
            windDeposition: 0.35,
            particleSizeMean: 0.42,
            particleSizeSpread: 0.80,
            impactForceScale: 1.12,
            rockHardnessType: 2,
            rockHardness: 0.34,
            hardnessVariation: 0.86,
            hardnessScale: 1.05,
            strataStrength: 0.94,
            caprockHardness: 0.76,
            jointDensity: 0.46
        }
    },
    {
        id: 'cross_bedded_navajo',
        name: 'Cross-Bedded Aeolian Foresets',
        shortBadge: 'CROSS-BED',
        subtitle: 'Stacked truncated dune foreset sets at random paleowind dips etched by fine-to-medium windblown quartz sand',
        params: {
            ...DEFAULT_ROCK2_WIND_EROSION_PARAMS,
            windSpeed: 0.78,
            windAzimuth: 328,
            windShiftMode: 0,
            windShiftRange: 0,
            windErosionRate: 1.16,
            windAbrasion: 1.18,
            windStreamlining: 0.86,
            windFluting: 0.78,
            windCurtainHeight: 0.50,
            windDeposition: 0.40,
            particleSizeMean: 0.28,
            particleSizeSpread: 0.64,
            impactForceScale: 0.98,
            rockHardnessType: 3,
            rockHardness: 0.40,
            hardnessVariation: 0.78,
            hardnessScale: 1.00,
            strataStrength: 0.92,
            strataFreq: 5.0,
            caprockHardness: 0.74
        }
    },
    {
        id: 'pedestal_mushroom',
        name: 'Caprock & Coarse Basal Grit',
        shortBadge: 'PEDESTAL',
        subtitle: 'Heavy coarse basal granules (0.66 mm) saltate low to undercut lenticular badlands mudstone beneath a 0.94 caprock shield',
        params: {
            ...DEFAULT_ROCK2_WIND_EROSION_PARAMS,
            windSpeed: 0.84,
            windAzimuth: 328,
            windShiftMode: 0,
            windShiftRange: 0,
            windErosionRate: 1.25,
            windAbrasion: 1.28,
            windSandSupply: 0.98,
            windCurtainHeight: 0.26,
            windFluting: 0.58,
            windDeposition: 0.30,
            edgeProtection: 0.66,
            particleSizeMean: 0.66,
            particleSizeSpread: 0.82,
            impactForceScale: 1.28,
            rockHardnessType: 5,
            rockHardness: 0.36,
            hardnessVariation: 0.84,
            hardnessScale: 1.00,
            strataStrength: 0.90,
            strataFreq: 5.5,
            caprockHardness: 0.94
        }
    },
    {
        id: 'hard_quartzite_seams',
        name: 'Jointed Granite & Quartz Veins',
        shortBadge: 'GRANITE',
        subtitle: 'Competent crystalline pluton & crosscutting quartz dikes bounce fine grains while coarse grit excavates weathered grus clefts',
        params: {
            ...DEFAULT_ROCK2_WIND_EROSION_PARAMS,
            windSpeed: 0.84,
            windAzimuth: 328,
            windShiftMode: 0,
            windShiftRange: 0,
            windErosionRate: 1.15,
            windAbrasion: 1.18,
            windStreamlining: 0.76,
            windCurtainHeight: 0.40,
            windFluting: 0.62,
            particleSizeMean: 0.62,
            particleSizeSpread: 0.85,
            impactForceScale: 1.25,
            rockHardnessType: 4,
            rockHardness: 0.62,
            hardnessVariation: 0.84,
            hardnessScale: 1.05,
            strataStrength: 0.88,
            strataFreq: 5.0,
            caprockHardness: 0.86,
            dipDeg: 22,
            jointDensity: 0.82
        }
    }
]);

export function getRock2SimLayerSpec(type)
{
    return ROCK2_SIM_LAYER_SPECS[type] || ROCK2_SIM_LAYER_SPECS['wind-erosion'];
}

let _nextRock2SimLayerUid = 1;

export function createRock2SimulationLayer(type = 'wind-erosion', overrides = {})
{
    const spec = getRock2SimLayerSpec(type);
    const id = overrides.id || `r2sim_${Date.now().toString(36)}_${(_nextRock2SimLayerUid++).toString(36)}`;
    const directParams = {};
    if (overrides && typeof overrides === 'object')
    {
        for (const k of Object.keys(spec.defaults))
        {
            if (overrides[k] !== undefined) directParams[k] = overrides[k];
        }
    }
    const params = {
        ...spec.defaults,
        ...directParams,
        ...(overrides.params || {})
    };
    if (spec.type === 'wind-erosion')
    {
        params.windShiftMode = windShiftModeCode(params.windShiftMode);
    }
    params.rockHardnessType = rockHardnessModeCode(params.rockHardnessType, 0);
    return {
        id,
        type: spec.type,
        name: overrides.name || spec.defaultName,
        enabled: overrides.enabled !== undefined ? !!overrides.enabled : true,
        solo: !!overrides.solo,
        params
    };
}

export function normalizeRock2SimulationStack(rawList)
{
    if (!Array.isArray(rawList)) return [];
    return rawList.map(item => createRock2SimulationLayer(item?.type || 'wind-erosion', item || {}));
}

export function getAuthoritativeRock2HydraulicLayer(simStack = [])
{
    if (!Array.isArray(simStack) || simStack.length === 0) return null;
    const hasSolo = simStack.some(l => l && l.enabled && l.solo);
    for (let i = simStack.length - 1; i >= 0; i--)
    {
        const l = simStack[i];
        if (!l || !l.enabled) continue;
        if (hasSolo && !l.solo) continue;
        if (l.type === 'hydraulic-erosion') return l;
    }
    return null;
}

export function getAuthoritativeRock2WindLayer(simStack = [])
{
    if (!Array.isArray(simStack) || simStack.length === 0) return null;
    const hasSolo = simStack.some(l => l && l.enabled && l.solo);
    // Match `5079e133`: topmost enabled `wind-erosion` layer drives the live wind season
    for (let i = simStack.length - 1; i >= 0; i--)
    {
        const l = simStack[i];
        if (!l || !l.enabled) continue;
        if (hasSolo && !l.solo) continue;
        if (l.type === 'wind-erosion') return l;
    }
    return null;
}

export function getAuthoritativeRock2HardnessLayer(simStack = [], preferredProcess = null)
{
    if (!Array.isArray(simStack) || simStack.length === 0) return null;
    if (preferredProcess === 'hydraulic')
    {
        const h = getAuthoritativeRock2HydraulicLayer(simStack);
        if (h) return h;
    }
    else if (preferredProcess === 'wind')
    {
        const w = getAuthoritativeRock2WindLayer(simStack);
        if (w) return w;
    }
    const hasSolo = simStack.some(l => l && l.enabled && l.solo);
    for (let i = simStack.length - 1; i >= 0; i--)
    {
        const l = simStack[i];
        if (!l || !l.enabled) continue;
        if (hasSolo && !l.solo) continue;
        if (l.type === 'hydraulic-erosion' || l.type === 'wind-erosion') return l;
    }
    return null;
}

export function computeRock2BaseSignature(doc)
{
    if (!doc) return 'empty';
    const layerPart = JSON.stringify((doc.layers || []).map(l => ({
        id: l.id,
        t: l.type,
        en: l.enabled,
        s: l.solo,
        op: l.combineOp,
        br: l.blendRadius,
        p: l.params,
        g: l.generator,
        dabs: l.sculptDabs?.length || 0
    })));
    const wthPart = JSON.stringify((doc.weatheringStack || []).map(w => ({
        id: w.id,
        t: w.type,
        en: w.enabled,
        s: w.solo,
        p: w.params
    })));
    const simCpl = doc.weatheringSim?.coupled ? JSON.stringify(doc.weatheringSim) : 'manual';
    return `${layerPart}||${wthPart}||${simCpl}`;
}

// =============================================================================
// 2. Real-Time 3D Pure-SDF Rock Simulation Controller (`Rock2RealtimeSimulator`)
// =============================================================================

export class Rock2RealtimeSimulator
{
    constructor(options = {})
    {
        this.targetResolution = clamp(options.resolution ?? 112, 48, 136);
        this.particlesPerStep = clamp(options.particlesPerStep ?? 180, 24, 512);
        this.stepsPerFrame = clamp(options.stepsPerFrame ?? 2, 1, 8);
        this.redistanceInterval = 8;

        // Live playback state matching `5079e133` `TerrainStackPipeline`
        this.liveSimRunning = false;
        this.simPlaybackMode = 'solo'; // 'solo' | 'all'
        this.simSoloProcess = 'hydraulic'; // 'hydraulic' | 'wind'
        this.simProcessEnabled = { hydraulic: true, wind: true };
        this.simAvailable = { hydraulic: false, wind: false };
        this.simAutoPaused = true;
        this.simPauseReason = 'Press Simulate to run a Rain or Wind season';

        // Persistent 3D SDF state + Live 3D Raindrop/Runoff & Saltating Sand Swarms (`5079e133` `PARTICLE_RENDER_VERT`)
        this.sdf = null;
        this.tool = null;
        this.particleSwarm = createLiveWindParticleSwarm(options.particleCount ?? 1800);
        this.rainSwarm = createLiveRainDropletSwarm(options.rainParticleCount ?? 2400);
        this.gpuVolData = null; // RGBA Float32Array: (d_sim, scaledDelta, exposureOrRunoff, rockHardness)
        this.gpuNeedsFullUpload = false;
        this.gpuDirtyZRange = null;

        this.baseSignature = '';
        this.baseStale = false;
        this.stepCount = 0;
        this.rainStepCount = 0;
        this.windStepCount = 0;
        this.lastStepMs = 0;

        // Live `5079e133` Hydraulic & Wind Telemetry
        this.liveParams = { ...DEFAULT_ROCK2_WIND_EROSION_PARAMS };
        this.liveRainParams = { ...DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS };
        this.currentAzimuthDeg = DEFAULT_ROCK2_WIND_EROSION_PARAMS.windAzimuth;
        this.directionSamplesDeg = [];
        this.directionSectorCounts = new Array(8).fill(0);
        this.directionSectorShares = new Array(8).fill(0);
        this.recentStreamlines = [];
        this.metrics = {
            erodedVolumeM3: 0,
            depositedVolumeM3: 0,
            maxCarveDepthM: 0,
            maxDepositDepthM: 0
        };

        // Live 3D rain/runoff & wind-sand particles ON by default during simulation (`5079e133` `PARTICLE_RENDER_VERT`),
        // plus optional non-destructive 60 FPS Rain Curtain preview & Wind Flow Debug arrows
        this.showParticles = true;
        this.showRainParticles = true;
        this.previewRainCurtain = false;
        this.showWindDebug = false;
        this.showStreamlines = false;
        this.showCompassRing = true;
    }

    get hasSimulatedChanges()
    {
        return Boolean(this.sdf && this.tool && this.stepCount > 0);
    }

    computeAvailability(simStack = [])
    {
        const hydLayer = getAuthoritativeRock2HydraulicLayer(simStack);
        const hp = hydLayer?.params || {};
        const hydAvail = Boolean(
            hydLayer &&
            numOr(hp.rainIntensity, DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS.rainIntensity) > 0.02 &&
            numOr(hp.erosionStrength, DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS.erosionStrength) > 0.005
        );

        const windLayer = getAuthoritativeRock2WindLayer(simStack);
        const wp = windLayer?.params || {};
        const windAvail = Boolean(
            windLayer &&
            numOr(wp.windSpeed, DEFAULT_ROCK2_WIND_EROSION_PARAMS.windSpeed) > 0.03 &&
            numOr(wp.windErosionRate, DEFAULT_ROCK2_WIND_EROSION_PARAMS.windErosionRate) > 0.001
        );
        this.simAvailable = { hydraulic: hydAvail, wind: windAvail };
        return this.simAvailable;
    }

    getSimulationControlState(simStack = [])
    {
        const avail = this.computeAvailability(simStack);
        const authWind = getAuthoritativeRock2WindLayer(simStack);
        const authHyd = getAuthoritativeRock2HydraulicLayer(simStack);
        const preferred = this.simPlaybackMode === 'solo' ? this.simSoloProcess : null;
        const authHard = getAuthoritativeRock2HardnessLayer(simStack, preferred);
        const src = authWind?.params || this.liveParams;
        const rainSrc = authHyd?.params || this.liveRainParams;
        const hardSrc = authHard?.params || rainSrc || src;
        const azNow = this.windStepCount > 0
            ? this.currentAzimuthDeg
            : effectiveWindAzimuthAtStep(src, 0);
        const compassNow = windCompassFromAzimuth(azNow);
        const compassPrev = windCompassFromAzimuth(src.windAzimuth ?? 35);

        return {
            running: Boolean(this.liveSimRunning),
            mode: this.simPlaybackMode,
            soloProcess: this.simSoloProcess,
            autoPaused: Boolean(this.simAutoPaused),
            pauseReason: this.simPauseReason || '',
            baseStale: Boolean(this.baseStale),
            stepCount: this.stepCount,
            rainStepCount: this.rainStepCount,
            windStepCount: this.windStepCount,
            lastStepMs: this.lastStepMs,
            currentAzimuthDeg: azNow,
            prevailingAzimuthDeg: numOr(src.windAzimuth, 35),
            compassNow,
            compassPrevailing: compassPrev,
            regimeLabel: describeWindRegime(src),
            shiftMode: normalizeWindShiftMode(src.windShiftMode),
            directionSamplesDeg: this.directionSamplesDeg,
            directionSectorCounts: this.directionSectorCounts,
            directionSectorShares: this.directionSectorShares,
            metrics: this.metrics,
            particleStats: this.particleSwarm?.stats || null,
            rainStats: this.rainSwarm?.stats || null,
            hardnessModeId: normalizeRockHardnessMode(hardSrc.rockHardnessType ?? 0),
            processes: ROCK2_SIM_PROCESS_DEFS.map(def => ({
                ...def,
                available: Boolean(avail[def.id]),
                enabled: this.simProcessEnabled[def.id] !== false,
                solo: def.id === this.simSoloProcess,
                playing: Boolean(this.liveSimRunning && avail[def.id] && (
                    this.simPlaybackMode === 'all'
                        ? this.simProcessEnabled[def.id] !== false
                        : def.id === this.simSoloProcess
                ))
            }))
        };
    }

    /**
     * Applies Hydraulic (Rain) & Wind Erosion settings to the live simulator WITHOUT
     * resetting accumulated 3D rock erosion — matching `5079e133`'s live stack workflow!
     */
    applyLiveSimStackParams(simStack = [], pauseOnEdit = false, reason = 'Simulation settings updated live')
    {
        const authHyd = getAuthoritativeRock2HydraulicLayer(simStack);
        const authWind = getAuthoritativeRock2WindLayer(simStack);
        const avail = this.computeAvailability(simStack);

        if (!authHyd && !authWind)
        {
            if (this.liveSimRunning)
            {
                this.liveSimRunning = false;
                this.simAutoPaused = true;
                this.simPauseReason = 'No active Simulation layers';
            }
            return false;
        }

        if (authHyd)
        {
            this.liveRainParams = {
                ...DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS,
                ...(authHyd.params || {})
            };
            this.liveRainParams.rockHardnessType = rockHardnessModeCode(this.liveRainParams.rockHardnessType, 0);
        }

        const prevPrevailing = this.liveParams.windAzimuth;
        if (authWind)
        {
            this.liveParams = {
                ...DEFAULT_ROCK2_WIND_EROSION_PARAMS,
                ...(authWind.params || {})
            };
            this.liveParams.windShiftMode = windShiftModeCode(this.liveParams.windShiftMode);
            this.liveParams.rockHardnessType = rockHardnessModeCode(this.liveParams.rockHardnessType, 0);
        }

        const preferred = this.simPlaybackMode === 'solo' ? this.simSoloProcess : null;
        const hardLayer = getAuthoritativeRock2HardnessLayer(simStack, preferred);
        const hp = hardLayer?.params || (authHyd ? this.liveRainParams : this.liveParams);

        if (this.tool && hp)
        {
            const h = this.tool.h;
            const windScale = authWind ? Math.max(this.liveParams.windErosionRate, this.liveParams.windAbrasion, 0.6) : 0.6;
            const rainScale = authHyd ? Math.max(this.liveRainParams.erosionStrength, this.liveRainParams.rainIntensity, 0.6) : 0.6;
            const scale = Math.max(windScale, rainScale);
            const depScale = Math.max(
                authWind ? this.liveParams.windDeposition : 0.0,
                authHyd ? this.liveRainParams.depositionRate : 0.0,
                0.2
            );
            this.tool.updateRockOptions({
                seed: hp.seed ?? 4029,
                rockHardnessType: rockHardnessModeCode(hp.rockHardnessType, 0),
                rockHardness: hp.rockHardness,
                hardnessVariation: hp.hardnessVariation,
                hardnessScale: hp.hardnessScale,
                strataStrength: hp.strataStrength ?? hp.cleavageStrength,
                strataFreq: hp.strataFreq,
                caprockHardness: hp.caprockHardness,
                dipDeg: hp.dipDeg,
                strikeDeg: hp.strikeDeg,
                jointDensity: hp.jointDensity,
                cleavageStrength: hp.strataStrength ?? hp.cleavageStrength,
                maxCarveDepth: Math.min(h * 5.2, 0.50 + 0.24 * scale),
                maxDepositDepth: h * (0.65 + 0.65 * depScale)
            });
            this._syncGpuSliceRange(0, this.tool.gz - 1);
            this.gpuDirtyZRange = { z0: 0, z1: this.tool.gz - 1 };
        }

        if (authWind && prevPrevailing !== this.liveParams.windAzimuth && this.directionSamplesDeg.length > 0)
        {
            const stats = computeWindDirectionSectorStats(this.directionSamplesDeg, this.liveParams.windAzimuth);
            this.directionSectorCounts = stats.counts;
            this.directionSectorShares = stats.shares;
        }
        this.currentAzimuthDeg = effectiveWindAzimuthAtStep(this.liveParams, this.windStepCount);

        if (this.liveSimRunning)
        {
            const canContinue = this.simPlaybackMode === 'all'
                ? (avail.hydraulic || avail.wind)
                : Boolean(avail[this.simSoloProcess]);
            if (!canContinue)
            {
                this.liveSimRunning = false;
                this.simAutoPaused = true;
                this.simPauseReason = 'Active simulation layer muted or disabled';
            }
            else if (pauseOnEdit)
            {
                this.liveSimRunning = false;
                this.simAutoPaused = true;
                this.simPauseReason = reason;
            }
        }
        return true;
    }

    applyLiveWindLayerParams(simStack = [], pauseOnEdit = false, reason = 'Wind settings updated live')
    {
        return this.applyLiveSimStackParams(simStack, pauseOnEdit, reason);
    }

    applyLiveHydraulicLayerParams(simStack = [], pauseOnEdit = false, reason = 'Rain settings updated live')
    {
        return this.applyLiveSimStackParams(simStack, pauseOnEdit, reason);
    }

    notifyUpstreamRockEdited(doc, compiledStack, simStack = [])
    {
        const nextSig = computeRock2BaseSignature(doc);
        if (nextSig === this.baseSignature) return false;

        if (this.liveSimRunning)
        {
            this.liveSimRunning = false;
            this.simAutoPaused = true;
            this.simPauseReason = 'Paused — base rock geometry changed';
        }

        this.clearSimulationState();
        this.baseSignature = nextSig;

        const authHyd = getAuthoritativeRock2HydraulicLayer(simStack);
        const authWind = getAuthoritativeRock2WindLayer(simStack);
        const hasBake = ((authHyd?.params?.bakeSteps || 0) > 0) || ((authWind?.params?.bakeSteps || 0) > 0);
        if (hasBake && compiledStack)
        {
            this.initializeFromCompiledStack(compiledStack, simStack, doc);
        }
        return true;
    }

    clearSimulationState()
    {
        this.sdf = null;
        this.tool = null;
        if (this.particleSwarm)
        {
            this.particleSwarm.initialized = false;
            this.particleSwarm.activeCount = 0;
        }
        if (this.rainSwarm)
        {
            this.rainSwarm.initialized = false;
            this.rainSwarm.activeCount = 0;
        }
        this.gpuVolData = null;
        this.gpuNeedsFullUpload = false;
        this.gpuDirtyZRange = null;
        this.stepCount = 0;
        this.rainStepCount = 0;
        this.windStepCount = 0;
        this.lastStepMs = 0;
        this.baseStale = false;
        this.directionSamplesDeg = [];
        this.directionSectorCounts = new Array(8).fill(0);
        this.directionSectorShares = new Array(8).fill(0);
        this.recentStreamlines = [];
        this.metrics = {
            erodedVolumeM3: 0,
            depositedVolumeM3: 0,
            maxCarveDepthM: 0,
            maxDepositDepthM: 0
        };
    }

    /**
     * Initializes the persistent 3D `SparseSdfBrickGrid` directly from the Pure-SDF
     * `compiledStack` (`0` Mesh -> SDF conversions!) and conditions the narrow band
     * with Godunov Eikonal redistancing so `values === baseValues` (`delta === 0`) at step 0.
     */
    initializeFromCompiledStack(compiledStack, simStack = [], doc = null, evalSdfFn = null)
    {
        if (!compiledStack) return false;
        const t0 = typeof performance !== 'undefined' ? performance.now() : Date.now();

        const { bounds, primitives } = compiledStack;
        const spanMax = Math.max(1.0, bounds.maxX - bounds.minX, bounds.maxY - bounds.minY, bounds.maxZ - bounds.minZ);
        const voxelSize = spanMax / this.targetResolution;
        const dispBound = voxelSize * 5.2;
        const wMargin = compiledStack.compiledWeathering?.activeCount > 0
            ? Math.max(compiledStack.compiledWeathering.maxBandIn || 0, compiledStack.compiledWeathering.maxBandOut || 0)
            : 0.0;
        const modMargin = (compiledStack.maxModifierDisplacement ?? 0.0) + wMargin + voxelSize * 2.8;

        const evalPoint = evalSdfFn || ((wx, wy, wz) => compiledStack.evalSdf
            ? compiledStack.evalSdf(wx, wy, wz)
            : 1e6);

        const sdf = evaluateSparseSdf(bounds, voxelSize, {
            positiveDisplacementBound: dispBound,
            negativeDisplacementBound: dispBound,
            fineDisplacementBound: dispBound,
            buildBrickContext(cx, cy, cz, cullRadius)
            {
                const margin = cullRadius + 0.55 + modMargin;
                for (let i = 0; i < primitives.length; i++)
                {
                    const b = primitives[i];
                    if (b.primOp <= -2.0) continue;
                    if (Math.hypot(cx - b.cx, cy - b.cy, cz - b.cz) - b.radius <= margin)
                    {
                        return true;
                    }
                }
                return null;
            },
            evalMacro(wx, wy, wz, active)
            {
                if (!active) return spanMax;
                return evalPoint(wx, wy, wz);
            },
            evalFine(_wx, _wy, _wz, dMacro, active)
            {
                return active ? dMacro : spanMax;
            }
        });

        sanitizeSparseSdfNaNs(sdf);

        const avail = this.computeAvailability(simStack);
        const authHyd = getAuthoritativeRock2HydraulicLayer(simStack);
        const authWind = getAuthoritativeRock2WindLayer(simStack);

        // Auto-select available solo process if current solo process isn't in `simStack`
        if (!avail[this.simSoloProcess])
        {
            if (avail.hydraulic && !avail.wind) this.simSoloProcess = 'hydraulic';
            else if (avail.wind && !avail.hydraulic) this.simSoloProcess = 'wind';
        }

        this.liveRainParams = {
            ...DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS,
            ...(authHyd?.params || {})
        };
        this.liveRainParams.rockHardnessType = rockHardnessModeCode(this.liveRainParams.rockHardnessType, 0);

        this.liveParams = {
            ...DEFAULT_ROCK2_WIND_EROSION_PARAMS,
            ...(authWind?.params || {})
        };
        this.liveParams.windShiftMode = windShiftModeCode(this.liveParams.windShiftMode);
        this.liveParams.rockHardnessType = rockHardnessModeCode(this.liveParams.rockHardnessType, 0);

        const preferred = this.simPlaybackMode === 'solo' ? this.simSoloProcess : null;
        const hardLayer = getAuthoritativeRock2HardnessLayer(simStack, preferred);
        const hp = hardLayer?.params || (authHyd ? this.liveRainParams : this.liveParams);

        const h = sdf.voxelSize;
        const windScale = authWind ? Math.max(this.liveParams.windErosionRate, this.liveParams.windAbrasion, 0.6) : 0.6;
        const rainScale = authHyd ? Math.max(this.liveRainParams.erosionStrength, this.liveRainParams.rainIntensity, 0.6) : 0.6;
        const scale = Math.max(windScale, rainScale);
        const depScale = Math.max(
            authWind ? this.liveParams.windDeposition : 0.0,
            authHyd ? this.liveRainParams.depositionRate : 0.0,
            0.2
        );

        const tool = createPersistentSdfProcessTool(sdf, {
            seed: hp.seed ?? 4029,
            rockHardnessType: rockHardnessModeCode(hp.rockHardnessType, 0),
            rockHardness: hp.rockHardness,
            hardnessVariation: hp.hardnessVariation,
            hardnessScale: hp.hardnessScale,
            strataStrength: hp.strataStrength ?? hp.cleavageStrength,
            strataFreq: hp.strataFreq,
            caprockHardness: hp.caprockHardness,
            dipDeg: hp.dipDeg,
            strikeDeg: hp.strikeDeg,
            jointDensity: hp.jointDensity,
            cleavageStrength: hp.strataStrength ?? hp.cleavageStrength,
            maxCarveDepth: Math.min(h * 5.2, 0.50 + 0.24 * scale),
            maxDepositDepth: h * (0.65 + 0.65 * depScale),
            evalMacroFallback: evalPoint
        });
        tool.bakeStructuralHardnessBand();

        this.sdf = sdf;
        this.tool = tool;
        if (this.particleSwarm)
        {
            this.particleSwarm.initialized = false;
            this.particleSwarm.activeCount = 0;
        }
        if (this.rainSwarm)
        {
            this.rainSwarm.initialized = false;
            this.rainSwarm.activeCount = 0;
        }
        this.stepCount = 0;
        this.rainStepCount = 0;
        this.windStepCount = 0;
        this.baseStale = false;
        if (doc) this.baseSignature = computeRock2BaseSignature(doc);
        this.directionSamplesDeg = [];
        this.directionSectorCounts = new Array(8).fill(0);
        this.directionSectorShares = new Array(8).fill(0);
        this.recentStreamlines = [];
        this.currentAzimuthDeg = effectiveWindAzimuthAtStep(this.liveParams, 0);
        this.metrics = {
            erodedVolumeM3: 0,
            depositedVolumeM3: 0,
            maxCarveDepthM: 0,
            maxDepositDepthM: 0
        };

        const totalVoxels = sdf.nx * sdf.ny * sdf.nz;
        this.gpuVolData = new Float32Array(totalVoxels * 4);
        this._syncGpuSliceRange(0, sdf.nz - 1);
        this.gpuNeedsFullUpload = true;
        this.gpuDirtyZRange = { z0: 0, z1: sdf.nz - 1 };

        // Execute pre-baked steps in composable stack order (`#01 -> Top`) when `bakeSteps > 0`
        const hasSolo = Array.isArray(simStack) && simStack.some(l => l && l.enabled && l.solo);
        for (const layer of (simStack || []))
        {
            if (!layer || !layer.enabled) continue;
            if (hasSolo && !layer.solo) continue;
            const bSteps = Math.max(0, Math.round(layer.params?.bakeSteps || 0));
            if (bSteps <= 0) continue;
            if (layer.type === 'hydraulic-erosion')
            {
                this.stepSimulation(bSteps, { processId: 'hydraulic', captureTrails: false });
            }
            else if (layer.type === 'wind-erosion')
            {
                this.stepSimulation(bSteps, { processId: 'wind', captureTrails: true });
            }
        }

        const t1 = typeof performance !== 'undefined' ? performance.now() : Date.now();
        this.lastStepMs = Number((t1 - t0).toFixed(2));
        return true;
    }

    resetToPristineBase(simStack = [])
    {
        this.liveSimRunning = false;
        this.simAutoPaused = true;
        this.simPauseReason = 'Reset to pristine rock';
        if (!this.sdf || !this.tool) return;

        this.tool.resetToBase();
        if (this.particleSwarm)
        {
            this.particleSwarm.initialized = false;
            this.particleSwarm.activeCount = 0;
        }
        if (this.rainSwarm)
        {
            this.rainSwarm.initialized = false;
            this.rainSwarm.activeCount = 0;
        }
        this.stepCount = 0;
        this.rainStepCount = 0;
        this.windStepCount = 0;
        this.directionSamplesDeg = [];
        this.directionSectorCounts = new Array(8).fill(0);
        this.directionSectorShares = new Array(8).fill(0);
        this.recentStreamlines = [];
        this.metrics = {
            erodedVolumeM3: 0,
            depositedVolumeM3: 0,
            maxCarveDepthM: 0,
            maxDepositDepthM: 0
        };
        this.applyLiveSimStackParams(simStack, false);
        this._syncGpuSliceRange(0, this.sdf.nz - 1);
        this.gpuNeedsFullUpload = true;
        this.gpuDirtyZRange = { z0: 0, z1: this.sdf.nz - 1 };

        const hasSolo = Array.isArray(simStack) && simStack.some(l => l && l.enabled && l.solo);
        for (const layer of (simStack || []))
        {
            if (!layer || !layer.enabled) continue;
            if (hasSolo && !layer.solo) continue;
            const bSteps = Math.max(0, Math.round(layer.params?.bakeSteps || 0));
            if (bSteps <= 0) continue;
            if (layer.type === 'hydraulic-erosion')
            {
                this.stepSimulation(bSteps, { processId: 'hydraulic', captureTrails: false });
            }
            else if (layer.type === 'wind-erosion')
            {
                this.stepSimulation(bSteps, { processId: 'wind', captureTrails: true });
            }
        }
    }

    startSeason(processId = 'hydraulic', compiledStack = null, simStack = [], doc = null, evalSdfFn = null)
    {
        if (processId === 'all')
        {
            this.simPlaybackMode = 'all';
        }
        else
        {
            this.simPlaybackMode = 'solo';
            this.simSoloProcess = processId;
        }
        const avail = this.computeAvailability(simStack);
        const canRun = processId === 'all'
            ? (avail.hydraulic || avail.wind)
            : Boolean(avail[processId]);
        if (!canRun)
        {
            this.liveSimRunning = false;
            this.simAutoPaused = true;
            this.simPauseReason = processId === 'hydraulic'
                ? 'Add or enable a Hydraulic (Rain) Erosion layer first'
                : 'Add or enable a Wind Erosion layer first';
            return false;
        }
        if (!this.sdf || !this.tool || this.baseStale)
        {
            this.initializeFromCompiledStack(compiledStack, simStack, doc, evalSdfFn);
        }
        else
        {
            this.applyLiveSimStackParams(simStack, false);
        }
        this.liveSimRunning = true;
        this.simAutoPaused = false;
        this.simPauseReason = '';
        return true;
    }

    pauseSeason(reason = 'Paused')
    {
        this.liveSimRunning = false;
        this.simAutoPaused = false;
        this.simPauseReason = reason;
    }

    toggleSeason(processId = 'hydraulic', compiledStack = null, simStack = [], doc = null, evalSdfFn = null)
    {
        const isSameTarget = processId === 'all'
            ? (this.simPlaybackMode === 'all')
            : (this.simPlaybackMode === 'solo' && this.simSoloProcess === processId);
        if (this.liveSimRunning && isSameTarget)
        {
            this.pauseSeason('Paused by user');
            return false;
        }
        return this.startSeason(processId, compiledStack, simStack, doc, evalSdfFn);
    }

    /**
     * Executes `count` real-time 3D Rain/Hydraulic & Wind Erosion weather substeps!
     */
    stepSimulation(count = 1, opts = {})
    {
        if (!this.sdf || !this.tool) return 0;
        const t0 = typeof performance !== 'undefined' ? performance.now() : Date.now();
        const nSteps = Math.max(1, Math.round(count));
        const pWind = this.liveParams;
        const pRain = this.liveRainParams;
        const captureTrails = opts.captureTrails !== false;

        const targetProc = opts.processId || (this.simPlaybackMode === 'all' ? 'all' : this.simSoloProcess);
        let runRain = targetProc === 'hydraulic' || (targetProc === 'all' && this.simAvailable.hydraulic && this.simProcessEnabled.hydraulic !== false);
        let runWind = targetProc === 'wind' || (targetProc === 'all' && this.simAvailable.wind && this.simProcessEnabled.wind !== false);

        // Fallback if called directly in headless/programmatic tests without `startSeason`
        if (!runRain && !runWind)
        {
            if (this.simAvailable.hydraulic) runRain = true;
            else if (this.simAvailable.wind) runWind = true;
            else if (targetProc === 'hydraulic') runRain = true;
            else runWind = true;
        }

        let stepped = 0;

        for (let s = 0; s < nSteps; s++)
        {
            if (runRain)
            {
                runRainStreamlineBatch(this.tool, {
                    ...pRain,
                    _rainSwarm: this.rainSwarm,
                    stepIndex: this.rainStepCount,
                    subSteps: opts.rainSubSteps ?? 3,
                    stepGain: opts.stepGain ?? 1.35
                });
                this.rainStepCount++;
            }

            if (runWind)
            {
                const stepIdx = this.windStepCount;
                const az = effectiveWindAzimuthAtStep(pWind, stepIdx);
                this.currentAzimuthDeg = az;

                const batch = runWindStreamlineBatch(this.tool, {
                    ...pWind,
                    _swarm: this.particleSwarm,
                    windAzimuthDeg: az,
                    stepIndex: stepIdx,
                    particles: opts.particlesPerStep ?? this.particlesPerStep,
                    subSteps: opts.subSteps ?? 2,
                    stepGain: opts.stepGain ?? 1.45,
                    captureTrails: captureTrails && (s === nSteps - 1),
                    maxCapturedTrails: 22
                });

                if (batch.streamlines && batch.streamlines.length > 0)
                {
                    this.recentStreamlines = batch.streamlines;
                }
                this.windStepCount++;

                this.directionSamplesDeg.push(az);
                if (this.directionSamplesDeg.length > 2880)
                {
                    this.directionSamplesDeg.shift();
                }
                const rel = ((az - numOr(pWind.windAzimuth, 35) + 540) % 360) - 180;
                let bestSector = 4, bestDist = 1e9;
                for (let k = 0; k < WIND_SECTOR_CENTERS_DEG.length; k++)
                {
                    let d = Math.abs(rel - WIND_SECTOR_CENTERS_DEG[k]);
                    if (d > 180) d = 360 - d;
                    if (d < bestDist) { bestDist = d; bestSector = k; }
                }
                this.directionSectorCounts[bestSector] += 1;
            }

            this.stepCount++;
            stepped++;
        }

        if (runWind)
        {
            const totalSamples = Math.max(1, this.directionSectorCounts.reduce((a, b) => a + b, 0));
            this.directionSectorShares = this.directionSectorCounts.map(c => c / totalSamples);
        }

        // Refresh volume/depth telemetry periodically without stalling 60 FPS
        if (opts.forceMetrics || (this.stepCount % 8 === 0) || nSteps >= 5)
        {
            this.metrics = this.tool.computeChangeMetrics();
        }

        const dirty = this.tool.consumeDirtyZRange();
        if (dirty)
        {
            this._syncGpuSliceRange(dirty.z0, dirty.z1);
            if (!this.gpuDirtyZRange)
            {
                this.gpuDirtyZRange = { z0: dirty.z0, z1: dirty.z1 };
            }
            else
            {
                this.gpuDirtyZRange.z0 = Math.min(this.gpuDirtyZRange.z0, dirty.z0);
                this.gpuDirtyZRange.z1 = Math.max(this.gpuDirtyZRange.z1, dirty.z1);
            }
        }

        const t1 = typeof performance !== 'undefined' ? performance.now() : Date.now();
        this.lastStepMs = Number((t1 - t0).toFixed(2));
        return stepped;
    }

    tickFrame(simStack = [])
    {
        if (!this.liveSimRunning || !this.sdf || !this.tool) return false;
        const avail = this.computeAvailability(simStack);
        const canRun = this.simPlaybackMode === 'all'
            ? (avail.hydraulic || avail.wind)
            : Boolean(avail[this.simSoloProcess]);
        if (!canRun)
        {
            this.pauseSeason('Active erosion layer rate or intensity is zero');
            return false;
        }
        return this.stepSimulation(this.stepsPerFrame, { captureTrails: true }) > 0;
    }

    /**
     * Advances the non-destructive 60 FPS 3D Rain & Surface-Runoff visual particle preview
     * (`erosionStrength = 0`, `depositionRate = 0`) when `previewRainCurtain` is active while
     * erosion carving is paused, so users can inspect falling drops, waterfall drips, and 3D
     * runoff streams live on the rock at any time.
     */
    tickRainPreviewFrame(compiledStack = null, simStack = [], doc = null)
    {
        if (!this.previewRainCurtain || this.liveSimRunning) return false;
        if ((!this.sdf || !this.tool || this.baseStale) && compiledStack)
        {
            this.initializeFromCompiledStack(compiledStack, simStack, doc);
        }
        if (!this.sdf || !this.tool) return false;
        const authHyd = getAuthoritativeRock2HydraulicLayer(simStack);
        const rainCfg = {
            ...DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS,
            ...(authHyd?.params || this.liveRainParams || {}),
            erosionStrength: 0,
            depositionRate: 0,
            subSteps: 2,
            stepGain: 0,
            stepIndex: (this._previewTickIdx = ((this._previewTickIdx || 0) + 1))
        };
        stepLiveRainDropletSwarm(this.rainSwarm, this.tool, rainCfg);
        return true;
    }

    _syncGpuSliceRange(z0, z1)
    {
        if (!this.sdf || !this.tool || !this.gpuVolData) return;
        const { nx, ny, nz, values } = this.sdf;
        const { baseValues, macroGradScale, exposureField, hardnessField } = this.tool;
        const za = clamp(z0, 0, nz - 1);
        const zb = clamp(z1, 0, nz - 1);
        const sliceStride = nx * ny;
        const startIdx = za * sliceStride;
        const endIdx = (zb + 1) * sliceStride;

        const out = this.gpuVolData;
        for (let i = startIdx; i < endIdx; i++)
        {
            const dSim = values[i];
            const rawDelta = dSim - baseValues[i];
            const gScale = macroGradScale ? macroGradScale[i] : 1.0;
            const ptr = i * 4;
            out[ptr]     = dSim;
            out[ptr + 1] = rawDelta * gScale; // scaled to local |∇dMacro| so GPU raymarch cuts exact meters!
            out[ptr + 2] = exposureField[i];
            out[ptr + 3] = hardnessField[i];
        }
    }

    consumeGpuUploadSlice()
    {
        if (!this.sdf || !this.gpuVolData) return null;
        if (this.gpuNeedsFullUpload)
        {
            this.gpuNeedsFullUpload = false;
            this.gpuDirtyZRange = null;
            return {
                full: true,
                nx: this.sdf.nx,
                ny: this.sdf.ny,
                nz: this.sdf.nz,
                bounds: this.sdf.bounds,
                voxelSize: this.sdf.voxelSize,
                z0: 0,
                zCount: this.sdf.nz,
                data: this.gpuVolData
            };
        }
        if (!this.gpuDirtyZRange) return null;
        const { z0, z1 } = this.gpuDirtyZRange;
        this.gpuDirtyZRange = null;
        const zCount = z1 - z0 + 1;
        const sliceFloats = this.sdf.nx * this.sdf.ny * 4;
        const sub = this.gpuVolData.subarray(z0 * sliceFloats, (z1 + 1) * sliceFloats);
        return {
            full: false,
            nx: this.sdf.nx,
            ny: this.sdf.ny,
            nz: this.sdf.nz,
            bounds: this.sdf.bounds,
            voxelSize: this.sdf.voxelSize,
            z0,
            zCount,
            data: sub
        };
    }

    /**
     * Trilinearly samples `(dSim, delta, exposure, hardness)` in world space for
     * CPU QEF Dual-Contour meshing (`.GLB` / `.OBJ` / `.STL`) and 3D Wind Debug arrows.
     */
    sampleWorld(wx, wy, wz, out = null)
    {
        if (!this.sdf || !this.tool) return null;
        const { nx, ny, nz, bounds, voxelSize, values } = this.sdf;
        const { baseValues, macroGradScale, exposureField, hardnessField } = this.tool;
        const invH = 1.0 / voxelSize;

        const fx = (wx - bounds.minX) * invH;
        const fy = (wy - bounds.minY) * invH;
        const fz = (wz - bounds.minZ) * invH;

        const cfx = clamp(fx, 0, nx - 1.0001);
        const cfy = clamp(fy, 0, ny - 1.0001);
        const cfz = clamp(fz, 0, nz - 1.0001);

        const ix = Math.floor(cfx), iy = Math.floor(cfy), iz = Math.floor(cfz);
        const tx = cfx - ix, ty = cfy - iy, tz = cfz - iz;
        const ox = 1 - tx, oy = 1 - ty, oz = 1 - tz;

        const nxy = nx * ny;
        const b000 = ix + nx * (iy + ny * iz);
        const b100 = b000 + 1;
        const b010 = b000 + nx;
        const b110 = b010 + 1;
        const b001 = b000 + nxy;
        const b101 = b001 + 1;
        const b011 = b001 + nx;
        const b111 = b011 + 1;

        const tri = arr =>
        {
            const c00 = arr[b000] * ox + arr[b100] * tx;
            const c10 = arr[b010] * ox + arr[b110] * tx;
            const c01 = arr[b001] * ox + arr[b101] * tx;
            const c11 = arr[b011] * ox + arr[b111] * tx;
            return (c00 * oy + c10 * ty) * oz + (c01 * oy + c11 * ty) * tz;
        };

        // Outside-box Euclidean distance extension so rays/queries outside bounds remain metric
        const overX = Math.max(0, bounds.minX - wx, wx - bounds.maxX);
        const overY = Math.max(0, bounds.minY - wy, wy - bounds.maxY);
        const overZ = Math.max(0, bounds.minZ - wz, wz - bounds.maxZ);
        const over = Math.hypot(overX, overY, overZ);

        const dSim = tri(values) + over;
        const dBase = tri(baseValues) + over;
        const rawDelta = over > 1e-4 ? 0 : (dSim - dBase);
        const gScale = macroGradScale ? tri(macroGradScale) : 1.0;
        const res = out || { dSim: 0, delta: 0, scaledDelta: 0, exposure: 0, hardness: 0.5 };
        res.dSim = dSim;
        res.delta = rawDelta;
        res.scaledDelta = rawDelta * gScale;
        res.exposure = tri(exposureField);
        res.hardness = tri(hardnessField);
        return res;
    }
}

export {
    ROCK_HARDNESS_MODES,
    WIND_SHIFT_MODES,
    WIND_SECTOR_CENTERS_DEG,
    WIND_SECTOR_LABELS_REL
};
