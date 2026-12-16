/*==========================================================================================================================================
                                                        TERRAINLAYERSTACK.JS
==========================================================================================================================================*/
// Fast Composable SDF Terrain Layer Stack, Boundary Falloff Evaluators, Catmull-Rom Spline Landforms,
// Real-Time SDF Sculpting (2.5D + True 3D Overhang/Cave SDF), Thin-Slab Triangle Mesher, and 3 Demo Open-World Masks.

import { ComputeRegionMaskSdf2D, MakeTerrainUid } from './WorldMask2D.js';
import {
    GetPathSurfaceType,
    GradePathProfile,
    BuildTraversablePath,
    BuildTunnel,
    TunnelFloorYFromEditorPointY,
    TunnelClearanceFromAmount,
    TunnelAmountFromClearance
} from './TraversablePathTunnelRuntime.js';
import {
    createDefaultFractureParams,
    buildFracturedFormation,
    bakeFracturedFormationQefMesh
} from './RockCliff/PureSdfFractureEngine.js';
import { DEFAULT_EROSION_PARAMS } from './Simulation/ErosionPresets5079.js';
import { DEFAULT_FROST_PARAMS, createSnowEffectPreset } from './Simulation/FrostWeathering.js';
import { createStrataColumnPreset } from './Simulation/StratigraphicColumn.js';
import {
    LANDFORM_FAMILIES,
    LANDFORM_PLACEMENT_MODES,
    LANDFORM_ARCHETYPES,
    LANDFORM_ARCHETYPE_LIST,
    LANDFORM_STARTER_PRESETS,
    LANDFORM_BIOME_OPTIONS,
    CORE_12_LANDFORM_IDS,
    CORE_12_LANDFORMS,
    GetLandformArchetype,
    ResolveLandformBiome,
    CreateDefaultLandformParams,
    BuildLandformInstances,
    CombineLandformAtPoint,
    CollectLandformVolumetric3DEntries,
    EvalLandformVolumetricCavitySdf3D
} from './TerrainLandformPrimitives.js';

export {
    LANDFORM_FAMILIES,
    LANDFORM_PLACEMENT_MODES,
    LANDFORM_ARCHETYPES,
    LANDFORM_ARCHETYPE_LIST,
    LANDFORM_STARTER_PRESETS,
    LANDFORM_BIOME_OPTIONS,
    CORE_12_LANDFORM_IDS,
    CORE_12_LANDFORMS,
    GetLandformArchetype,
    ResolveLandformBiome,
    CreateDefaultLandformParams,
    BuildLandformInstances
};

const RockFormationQefCache = new WeakMap();

export const Clamp = (V, Lo, Hi) => (V < Lo ? Lo : V > Hi ? Hi : V);
export const Mix = (A, B, T) => A + (B - A) * T;
export const Smoothstep = (E0, E1, X) =>
{
    const Diff = E1 - E0;
    const Span = Math.abs(Diff) < 1e-6 ? (Diff < 0 ? -1e-6 : 1e-6) : Diff;
    const T = Clamp((X - E0) / Span, 0.0, 1.0);
    return T * T * (3.0 - 2.0 * T);
};

/*==========================================================================================================================================
                                            DETERMINISTIC SPATIAL NOISE & FRACTALS
==========================================================================================================================================*/
function Hash2(Ix, Iz, Seed)
{
    let H = Math.imul(Ix | 0, 374761393) ^ Math.imul(Iz | 0, 668265263) ^ Math.imul(Seed | 0, 1442695041);
    H = Math.imul(H ^ (H >>> 13), 1274126177);
    return ((H ^ (H >>> 16)) >>> 0) / 4294967295.0;
}

function GradNoise2D(X, Z, Seed = 4029)
{
    const X0 = Math.floor(X), Z0 = Math.floor(Z);
    const Fx = X - X0, Fz = Z - Z0;
    const Ux = Fx * Fx * Fx * (Fx * (Fx * 6.0 - 15.0) + 10.0);
    const Uz = Fz * Fz * Fz * (Fz * (Fz * 6.0 - 15.0) + 10.0);

    const DotGrad = (Gx, Gz, Dx, Dz) =>
    {
        const Angle = Hash2(Gx, Gz, Seed) * 6.28318530718;
        return Math.cos(Angle) * Dx + Math.sin(Angle) * Dz;
    };

    const N00 = DotGrad(X0, Z0, Fx, Fz);
    const N10 = DotGrad(X0 + 1, Z0, Fx - 1.0, Fz);
    const N01 = DotGrad(X0, Z0 + 1, Fx, Fz - 1.0);
    const N11 = DotGrad(X0 + 1, Z0 + 1, Fx - 1.0, Fz - 1.0);

    return Mix(Mix(N00, N10, Ux), Mix(N01, N11, Ux), Uz) * 0.7071 + 0.5;
}

export function Fbm2D(X, Z, Octaves = 5, Gain = 0.5, Lacunarity = 2.02, Seed = 4029)
{
    let Sum = 0.0, Amp = 0.5, Freq = 1.0, Norm = 0.0;
    for (let I = 0; I < Octaves; ++I)
    {
        Sum += Amp * GradNoise2D(X * Freq, Z * Freq, Seed + I * 131);
        Norm += Amp;
        Amp *= Gain;
        Freq *= Lacunarity;
    }
    return Clamp(Sum / Math.max(1e-6, Norm), 0.0, 1.0);
}

/**
 * Musgrave-inspired Hybrid Multifractal: smooth alluvial valleys with crisp craggy high peaks.
 */
export function HybridMultifractal2D(X, Z, Octaves = 6, Gain = 0.52, Offset = 0.25, Seed = 4029)
{
    let Signal = GradNoise2D(X, Z, Seed) + Offset;
    let Result = Signal;
    let Weight = Clamp(Signal * 0.85, 0.0, 1.0);
    let Freq = 2.03;
    let Amp = Gain;
    let Norm = 1.0 + Offset;

    for (let I = 1; I < Octaves; ++I)
    {
        Weight = Clamp(Weight, 0.0, 1.0);
        Signal = (GradNoise2D(X * Freq, Z * Freq, Seed + I * 173) + Offset) * Amp;
        Result += Weight * Signal;
        Weight *= Signal / Math.max(0.12, Amp) * 0.72;
        Norm += Amp * (1.0 + Offset) * 0.65;
        Freq *= 2.03;
        Amp *= Gain;
    }
    return Clamp((Result - Offset * 0.8) / Math.max(1e-4, Norm * 0.78), 0.0, 1.15);
}

/**
 * Ridged Multifractal: sharp tectonic arête ridges & hogback crests.
 */
export function RidgedMultifractal2D(X, Z, Octaves = 6, Gain = 0.55, Sharpness = 0.68, Seed = 4029)
{
    let Sum = 0.0, Weight = 1.0, Freq = 1.0, Amp = 0.5, Norm = 0.0;
    const Exp = Mix(1.1, 2.5, Clamp(Sharpness, 0.0, 1.0));
    for (let I = 0; I < Octaves; ++I)
    {
        const N = GradNoise2D(X * Freq, Z * Freq, Seed + I * 211) * 2.0 - 1.0;
        let Ridge = 1.0 - Math.abs(N);
        Ridge = Math.pow(Math.max(0.0, Ridge), Exp);
        Ridge *= Weight;
        Weight = Clamp(Ridge * 1.65, 0.0, 1.0);
        Sum += Ridge * Amp;
        Norm += Amp;
        Freq *= 2.07;
        Amp *= Gain;
    }
    return Clamp(Sum / Math.max(1e-5, Norm * 0.78), 0.0, 1.15);
}

/**
 * Voronoi / Cellular Landform: supports 0=Plateaus/Blocks, 1=Fracture Ridges (F2-F1), 2=Volcanic Craters, 3=Domes (1-F1).
 */
export function VoronoiCellular2D(X, Z, Variant = 0, Jitter = 0.82, Sharpness = 0.65, Seed = 4029)
{
    const Cx = Math.floor(X), Cz = Math.floor(Z);
    const Fx = X - Cx, Fz = Z - Cz;
    let D1 = 1e9, D2 = 1e9, CellVal = 0.5;

    for (let Dz = -1; Dz <= 1; ++Dz)
    {
        for (let Dx = -1; Dx <= 1; ++Dx)
        {
            const Nx = Cx + Dx, Nz = Cz + Dz;
            const Rx = (Hash2(Nx, Nz, Seed) - 0.5) * Jitter + 0.5;
            const Rz = (Hash2(Nx, Nz, Seed + 59) - 0.5) * Jitter + 0.5;
            const Dist = Math.hypot(Dx + Rx - Fx, Dz + Rz - Fz);
            if (Dist < D1)
            {
                D2 = D1;
                D1 = Dist;
                CellVal = Hash2(Nx, Nz, Seed + 199);
            }
            else if (Dist < D2)
            {
                D2 = Dist;
            }
        }
    }

    const Edge = Clamp(D2 - D1, 0.0, 1.0);
    if (Variant === 0)
    {
        // Stepped Basalt / Sedimentary Mesa Blocks with clean rim bevel
        const Rim = Smoothstep(0.02, Mix(0.28, 0.05, Sharpness), Edge);
        return (0.35 + 0.65 * CellVal) * Rim;
    }
    if (Variant === 1)
    {
        // Tectonic Polygonal Ridges (F2 - F1)
        return Math.pow(Clamp(1.0 - Edge * 1.45, 0.0, 1.0), Mix(1.0, 2.6, Sharpness));
    }
    if (Variant === 2)
    {
        // Caldera / Impact Crater Bowls
        const R = D1 * 1.65;
        const Bowl = -(1.0 - Smoothstep(0.0, 0.72, R)) * (1.0 - R * R * 0.75) * 0.65;
        const Rim = Math.exp(-Math.pow((R - 0.74) * 5.0, 2.0)) * 0.55;
        return Clamp(0.38 + Bowl + Rim, 0.0, 1.0);
    }
    return Math.pow(Clamp(1.0 - D1 * 1.15, 0.0, 1.0), Mix(0.7, 1.8, Sharpness));
}

/**
 * Billow / Folded Hills & Directional Dunes.
 */
export function BillowFolded2D(X, Z, Octaves = 5, DuneMix = 0.0, AzimuthRad = 0.4, Seed = 4029)
{
    let Sum = 0.0, Amp = 0.5, Freq = 1.0, Norm = 0.0;
    for (let I = 0; I < Octaves; ++I)
    {
        const N = Math.abs(GradNoise2D(X * Freq, Z * Freq, Seed + I * 89) * 2.0 - 1.0);
        Sum += N * Amp;
        Norm += Amp;
        Freq *= 2.02;
        Amp *= 0.5;
    }
    const Billow = Sum / Math.max(1e-5, Norm);
    if (DuneMix <= 0.01) return Billow;

    const Warp = GradNoise2D(X * 0.7, Z * 0.7, Seed + 503) - 0.5;
    const Phase = (((X * Math.cos(AzimuthRad) + Z * Math.sin(AzimuthRad)) * 1.8 + Warp * 0.9) % 1.0 + 1.0) % 1.0;
    const Dune = Smoothstep(0.0, 0.72, Phase) * (1.0 - Smoothstep(0.72, 0.97, Phase));
    return Mix(Billow, Dune, Clamp(DuneMix, 0.0, 1.0));
}

/*==========================================================================================================================================
                                      PER-LAYER EDGE -> CENTER BOUNDARY FALLOFF SYSTEM
==========================================================================================================================================*/
export const BOUNDARY_FALLOFF_MODES = [
    ['Soft Edge → Strong Center (Smooth)', 'soft'],
    ['None — Full Cliff at Edge', 'none'],
    ['Continental Power (Wide Plain → Peak)', 'continental'],
    ['Plateau Rim (Steep Escarpment)', 'plateau'],
    ['Coastal Rim Ring (Strong at Shore)', 'rim'],
    ['Bounds Box Feather (Rect Frame)', 'bounds'],
    ['Custom Curve Profile', 'custom']
];

export const COMBINE_MODES = [
    ['Add (Uplift)', 'add'],
    ['Subtract (Carve)', 'sub'],
    ['Smooth Union (Alluvial smin)', 'smin'],
    ['Smooth Subtract (Cirque / Canyon)', 'smax_sub'],
    ['Max (Bedrock Union)', 'max'],
    ['Min (Clip)', 'min'],
    ['Blend (Lerp Mask)', 'lerp'],
    ['Replace Base (=)', 'replace']
];

export const FALLOFF_CURVE_DEFAULT_POINTS = [
    [0.0, 0.0],
    [0.35, 0.28],
    [0.72, 0.84],
    [1.0, 1.0]
];

/**
 * Evaluates a layer's Boundary Falloff weight in [0..1] at a point given:
 * - `InlandDistM`: exact metric distance inland from the 2D mask coastline (`max(0, -sdf2D)`)
 * - `BoxEdgeDistM`: exact metric distance inward from the Terrain Bounds Box edges
 * - `FalloffSpec`: `{ mode, distance, edgeFloor, points }`
 */
export function EvaluateBoundaryFalloff(InlandDistM, BoxEdgeDistM, FalloffSpec)
{
    if (!FalloffSpec || FalloffSpec.mode === 'none')
    {
        return 1.0; // Full strength right to the cliff/coastline edge!
    }

    const Mode = FalloffSpec.mode || 'soft';
    const DistSpan = Math.max(4.0, Number(FalloffSpec.distance) || 260.0);
    const EdgeFloor = Clamp(Number(FalloffSpec.edgeFloor) || 0.0, 0.0, 1.0);
    const Metric = Mode === 'bounds' ? Math.max(0.0, BoxEdgeDistM) : Math.max(0.0, InlandDistM);
    const T = Clamp(Metric / DistSpan, 0.0, 1.0);

    let Shape = 1.0;
    switch (Mode)
    {
        case 'soft':
        case 'bounds':
            Shape = T * T * (3.0 - 2.0 * T);
            break;
        case 'continental':
            Shape = Math.pow(T, 2.25);
            break;
        case 'plateau':
            Shape = 1.0 - Math.pow(1.0 - T, 3.6);
            break;
        case 'rim':
        {
            // Rises quickly from shore to a coastal ridge crest at ~30% of falloff distance, then relaxes inland
            const Rise = Smoothstep(0.0, 0.28, T);
            const Decay = 1.0 - 0.72 * Smoothstep(0.32, 1.0, T);
            Shape = Rise * Decay;
            return Clamp(Mix(EdgeFloor, 1.0, Shape), 0.0, 1.0);
        }
        case 'custom':
        {
            const Pts = FalloffSpec.points || FALLOFF_CURVE_DEFAULT_POINTS;
            Shape = T;
            for (let I = 0; I < Pts.length - 1; ++I)
            {
                const P0 = Pts[I], P1 = Pts[I + 1];
                if (T <= P1[0] || I === Pts.length - 2)
                {
                    const Local = Clamp((T - P0[0]) / Math.max(1e-4, P1[0] - P0[0]), 0.0, 1.0);
                    const H = Local * Local * (3.0 - 2.0 * Local);
                    Shape = Mix(P0[1], P1[1], H);
                    break;
                }
            }
            return Clamp(Shape, 0.0, 1.0);
        }
        default:
            Shape = T;
            break;
    }

    return Clamp(EdgeFloor + (1.0 - EdgeFloor) * Shape, 0.0, 1.0);
}

/*==========================================================================================================================================
                                        COMPOSABLE LAYER STACK SPECIFICATION & FACTORY
==========================================================================================================================================*/
export const LAYER_TYPE_META = {
    landform_primitive: { label: 'SDF Basic Landform', badge: 'LANDFORM', glyph: 'Mountain', accent: '#eff4cf' },
    multifractal:   { label: 'Hybrid Multifractal', badge: 'FRACTAL', glyph: 'Mountain', accent: '#e8c27a' },
    ridged:         { label: 'Ridged Mountain Noise', badge: 'RIDGE', glyph: 'Activity', accent: '#f0935b' },
    voronoi:        { label: 'Voronoi / Mesa Blocks', badge: 'CELLULAR', glyph: 'Boxes', accent: '#5ac8fa' },
    billow:         { label: 'Billow Hills & Dunes', badge: 'FOLDED', glyph: 'Wind', accent: '#a3d977' },
    terrace:        { label: 'Terrace & Strata', badge: 'STRATA', glyph: 'Layers', accent: '#d6a2e8' },
    spline:         { label: 'Spline Landform', badge: 'SPLINE', glyph: 'Spline', accent: '#3ec46d' },
    sculpt:         { label: 'SDF Sculpt Layer', badge: 'SCULPT', glyph: 'Brush', accent: '#ff7b7b' },
    rock_formation: { label: 'Pure-SDF Fractured Rock', badge: 'SDF ROCK', glyph: 'Boxes', accent: '#eff4cf' },
    'stratigraphic-beds': { label: 'Stratigraphic Column (16 Beds)', badge: 'STRATA 3D', glyph: 'Layers', accent: '#e8d06a', isSimulation: true },
    'sim-hydraulic':      { label: 'Rain & Hydraulic Runoff', badge: 'SIM RAIN', glyph: 'Droplets', accent: '#38bdf8', isSimulation: true },
    'sim-cryo-frost':     { label: 'Snow, Glaciers & Frost', badge: 'SIM CRYO', glyph: 'Snowflake', accent: '#a8e6ff', isSimulation: true },
    'sim-wind':           { label: 'Wind & Aeolian Saltation', badge: 'SIM WIND', glyph: 'Wind', accent: '#5eead4', isSimulation: true },
    'sim-thermal-fracture': { label: 'Thermal Talus & Rockfall', badge: 'SIM TALUS', glyph: 'Triangle', accent: '#e08a5a', isSimulation: true },
    'sim-chemical':       { label: 'Chemical Weathering', badge: 'SIM CHEM', glyph: 'Flask', accent: '#e879f9', isSimulation: true },
    'rock-placement':     { label: '6-DOF SDF Boulders', badge: 'BOULDERS', glyph: 'Gem', accent: '#d6a05a', isSimulation: true }
};

export function CreateTerrainLayer(Type = 'multifractal', Overrides = {})
{
    const Meta = LAYER_TYPE_META[Type] || LAYER_TYPE_META.multifractal;
    const Base = {
        id: Overrides.id || MakeTerrainUid('lyr'),
        type: Type,
        name: Overrides.name || Meta.label,
        enabled: Overrides.enabled !== false,
        opacity: Overrides.opacity ?? 1.0,
        combine: Overrides.combine || 'add',
        seed: Overrides.seed ?? 4029,
        falloff: {
            mode: Overrides.falloff?.mode ?? 'soft',
            distance: Overrides.falloff?.distance ?? 280.0,
            edgeFloor: Overrides.falloff?.edgeFloor ?? 0.0,
            points: (Overrides.falloff?.points || FALLOFF_CURVE_DEFAULT_POINTS).map(P => P.slice())
        },
        // Optional elevation/slope range filter
        heightMask: {
            enabled: !!Overrides.heightMask?.enabled,
            minElev: Overrides.heightMask?.minElev ?? 0.0,
            maxElev: Overrides.heightMask?.maxElev ?? 300.0,
            minSlope: Overrides.heightMask?.minSlope ?? 0.0,
            maxSlope: Overrides.heightMask?.maxSlope ?? 90.0
        }
    };

    if (Type === 'landform_primitive')
    {
        const Spec = GetLandformArchetype(Overrides.archetype || 'stratovolcano');
        const Defaults = CreateDefaultLandformParams(Spec.id, Overrides);
        return {
            ...Base,
            name: Overrides.name || Spec.name,
            combine: Overrides.combine || Spec.defaultCombine || 'smin',
            ...Defaults
        };
    }

    if (Type === 'multifractal')
    {
        return {
            ...Base,
            amplitude: Overrides.amplitude ?? 185.0,
            scale: Overrides.scale ?? 2.2,
            octaves: Overrides.octaves ?? 6,
            gain: Overrides.gain ?? 0.52,
            warp: Overrides.warp ?? 0.32,
            valleyOffset: Overrides.valleyOffset ?? 0.24
        };
    }
    if (Type === 'ridged')
    {
        return {
            ...Base,
            amplitude: Overrides.amplitude ?? 135.0,
            scale: Overrides.scale ?? 2.6,
            octaves: Overrides.octaves ?? 6,
            sharpness: Overrides.sharpness ?? 0.72,
            azimuth: Overrides.azimuth ?? 32.0,
            warp: Overrides.warp ?? 0.38
        };
    }
    if (Type === 'voronoi')
    {
        return {
            ...Base,
            variant: Overrides.variant ?? 0, // 0=Mesa Blocks, 1=Polygonal Ridges, 2=Caldera Craters, 3=Domes
            amplitude: Overrides.amplitude ?? 140.0,
            scale: Overrides.scale ?? 3.1,
            jitter: Overrides.jitter ?? 0.82,
            sharpness: Overrides.sharpness ?? 0.74,
            warp: Overrides.warp ?? 0.22
        };
    }
    if (Type === 'billow')
    {
        return {
            ...Base,
            amplitude: Overrides.amplitude ?? 68.0,
            scale: Overrides.scale ?? 3.4,
            octaves: Overrides.octaves ?? 5,
            duneMix: Overrides.duneMix ?? 0.25,
            azimuth: Overrides.azimuth ?? 45.0
        };
    }
    if (Type === 'terrace')
    {
        return {
            ...Base,
            bedCount: Overrides.bedCount ?? 9,
            strength: Overrides.strength ?? 0.76,
            dipDeg: Overrides.dipDeg ?? 4.0,
            strikeDeg: Overrides.strikeDeg ?? 25.0
        };
    }
    if (Type === 'spline')
    {
        const Mode = Overrides.splineMode ?? 'grade';
        // Rock Studio 3.0 traversable defaults: vehicle roads are grade-clamped
        // to 12% with a wide flat core; animal trails to 30% and hug the ground.
        const SurfaceId = Overrides.surfaceType
            || (Mode === 'trail' ? 'animal_trail' : Mode === 'path' ? 'vehicle_road' : Mode === 'tunnel' ? 'tunnel_road' : 'vehicle_road');
        const Surf = GetPathSurfaceType(SurfaceId);
        const DefaultWidth = Mode === 'trail' ? 12.0 : Mode === 'path' ? 28.0 : Mode === 'tunnel' ? 38.0 : 105.0;
        return {
            ...Base,
            splineMode: Mode, // 'grade' | 'path' | 'trail' | 'arch3d' | 'tunnel' | 'ridge' | 'canyon' | 'river' | 'lake'
            width: Overrides.width ?? DefaultWidth,
            amount: Overrides.amount ?? 32.0, // Vertical offset, arch tube thickness, or tunnel arch height (m)
            bankSmooth: Overrides.bankSmooth ?? 0.62,
            meander: Overrides.meander ?? 0.14,
            // --- Rock Studio 3.0 path/tunnel/canyon data (exported for vehicle + animal runtimes) ---
            surfaceType: SurfaceId,
            maxGrade: Overrides.maxGrade ?? ((Mode === 'path' || Mode === 'tunnel') ? Surf.maxGrade : Mode === 'trail' ? 0.30 : 0.12),
            travelBy: Overrides.travelBy || null, // null -> surface-type default (vehicle+animal / animal+foot)
            pathWidthM: Overrides.pathWidthM ?? null, // traversed width; null -> derived from corridor width at export
            canyon3PresetId: Overrides.canyon3PresetId || null,
            points: (Overrides.points || []).map(P => P.slice())
        };
    }
    if (Type === 'rock_formation')
    {
        return {
            ...Base,
            worldX: Overrides.worldX ?? 0.0,
            worldZ: Overrides.worldZ ?? 0.0,
            worldScaleM: Overrides.worldScaleM ?? 165.0,
            yawDeg: Overrides.yawDeg ?? 0.0,
            embedDepthM: Overrides.embedDepthM ?? 8.0,
            fractureParams: {
                ...createDefaultFractureParams(Overrides.fractureParams?.presetId || 'cracked-monolith'),
                ...(Overrides.fractureParams || {})
            }
        };
    }
    if (Type === 'stratigraphic-beds')
    {
        return {
            ...Base,
            strataColumnEnabled: Overrides.strataColumnEnabled ?? true,
            strataColumnPreset: Overrides.strataColumnPreset ?? DEFAULT_EROSION_PARAMS.strataColumnPreset,
            strataColumnBaseM: Overrides.strataColumnBaseM ?? DEFAULT_EROSION_PARAMS.strataColumnBaseM,
            strataColumnColorStrength: Overrides.strataColumnColorStrength ?? DEFAULT_EROSION_PARAMS.strataColumnColorStrength,
            rockHardness: Overrides.rockHardness ?? DEFAULT_EROSION_PARAMS.rockHardness,
            strataStrength: Overrides.strataStrength ?? DEFAULT_EROSION_PARAMS.strataStrength,
            strataFreq: Overrides.strataFreq ?? DEFAULT_EROSION_PARAMS.strataFreq,
            strataDip: Overrides.strataDip ?? DEFAULT_EROSION_PARAMS.strataDip,
            strataStrike: Overrides.strataStrike ?? DEFAULT_EROSION_PARAMS.strataStrike,
            faultWeakness: Overrides.faultWeakness ?? DEFAULT_EROSION_PARAMS.faultWeakness,
            mineralIron: Overrides.mineralIron ?? DEFAULT_EROSION_PARAMS.mineralIron,
            mineralCopper: Overrides.mineralCopper ?? DEFAULT_EROSION_PARAMS.mineralCopper,
            mineralCarbonate: Overrides.mineralCarbonate ?? DEFAULT_EROSION_PARAMS.mineralCarbonate,
            mineralSalt: Overrides.mineralSalt ?? DEFAULT_EROSION_PARAMS.mineralSalt,
            mineralHorizon: Overrides.mineralHorizon ?? DEFAULT_EROSION_PARAMS.mineralHorizon,
            mineralHorizonWidth: Overrides.mineralHorizonWidth ?? DEFAULT_EROSION_PARAMS.mineralHorizonWidth,
            mineralBandStrength: Overrides.mineralBandStrength ?? DEFAULT_EROSION_PARAMS.mineralBandStrength,
            strataBeds: Array.isArray(Overrides.strataBeds)
                ? Overrides.strataBeds.map(b => ({ ...b }))
                : createStrataColumnPreset(Overrides.strataColumnPreset ?? DEFAULT_EROSION_PARAMS.strataColumnPreset)
        };
    }
    if (Type === 'sim-hydraulic')
    {
        return {
            ...Base,
            rainIntensity: Overrides.rainIntensity ?? DEFAULT_EROSION_PARAMS.rainIntensity,
            erosionStrength: Overrides.erosionStrength ?? DEFAULT_EROSION_PARAMS.erosionStrength,
            sedimentCapacity: Overrides.sedimentCapacity ?? DEFAULT_EROSION_PARAMS.sedimentCapacity,
            depositionRate: Overrides.depositionRate ?? DEFAULT_EROSION_PARAMS.depositionRate,
            evaporation: Overrides.evaporation ?? DEFAULT_EROSION_PARAMS.evaporation,
            particleInertia: Overrides.particleInertia ?? DEFAULT_EROSION_PARAMS.particleInertia,
            pipeFlowBlend: Overrides.pipeFlowBlend ?? DEFAULT_EROSION_PARAMS.pipeFlowBlend,
            emitterMode: Overrides.emitterMode ?? DEFAULT_EROSION_PARAMS.emitterMode,
            headwaterFlow: Overrides.headwaterFlow ?? 0.0,
            lakeRetention: Overrides.lakeRetention ?? 0.40
        };
    }
    if (Type === 'sim-cryo-frost')
    {
        const presetId = Overrides.snowEffectPreset ?? DEFAULT_EROSION_PARAMS.snowEffectPreset;
        return {
            ...Base,
            snowline: Overrides.snowline ?? DEFAULT_EROSION_PARAMS.snowline,
            snowfallRate: Overrides.snowfallRate ?? DEFAULT_EROSION_PARAMS.snowfallRate,
            glacierStrength: Overrides.glacierStrength ?? DEFAULT_EROSION_PARAMS.glacierStrength,
            iceMeltRate: Overrides.iceMeltRate ?? DEFAULT_EROSION_PARAMS.iceMeltRate,
            snowEffectPreset: presetId,
            snowEffects: Array.isArray(Overrides.snowEffects)
                ? Overrides.snowEffects.map(e => ({ ...e, params: { ...(e.params || {}) } }))
                : createSnowEffectPreset(presetId).effects,
            ...DEFAULT_FROST_PARAMS,
            ...(Overrides.frostParams || {})
        };
    }
    if (Type === 'sim-wind')
    {
        return {
            ...Base,
            windSpeed: Overrides.windSpeed ?? DEFAULT_EROSION_PARAMS.windSpeed,
            windAzimuth: Overrides.windAzimuth ?? DEFAULT_EROSION_PARAMS.windAzimuth,
            windShiftMode: Overrides.windShiftMode ?? DEFAULT_EROSION_PARAMS.windShiftMode,
            windShiftRange: Overrides.windShiftRange ?? DEFAULT_EROSION_PARAMS.windShiftRange,
            windShiftCycles: Overrides.windShiftCycles ?? DEFAULT_EROSION_PARAMS.windShiftCycles,
            windErosionRate: Overrides.windErosionRate ?? DEFAULT_EROSION_PARAMS.windErosionRate,
            windAbrasion: Overrides.windAbrasion ?? DEFAULT_EROSION_PARAMS.windAbrasion,
            windDeposition: Overrides.windDeposition ?? DEFAULT_EROSION_PARAMS.windDeposition,
            windTurbulence: Overrides.windTurbulence ?? DEFAULT_EROSION_PARAMS.windTurbulence,
            windSandSupply: Overrides.windSandSupply ?? DEFAULT_EROSION_PARAMS.windSandSupply,
            windCurtainHeight: Overrides.windCurtainHeight ?? DEFAULT_EROSION_PARAMS.windCurtainHeight,
            windFluting: Overrides.windFluting ?? DEFAULT_EROSION_PARAMS.windFluting,
            windStreamlining: Overrides.windStreamlining ?? DEFAULT_EROSION_PARAMS.windStreamlining,
            windDeflation: Overrides.windDeflation ?? DEFAULT_EROSION_PARAMS.windDeflation,
            dryAeolianMode: Overrides.dryAeolianMode ?? 0.0,
            showWindFieldDebug: Overrides.showWindFieldDebug ?? false
        };
    }
    if (Type === 'sim-thermal-fracture')
    {
        return {
            ...Base,
            talusAngle: Overrides.talusAngle ?? DEFAULT_EROSION_PARAMS.talusAngle,
            rockfallRate: Overrides.rockfallRate ?? DEFAULT_EROSION_PARAMS.rockfallRate,
            boulderDensity: Overrides.boulderDensity ?? DEFAULT_EROSION_PARAMS.boulderDensity
        };
    }
    if (Type === 'sim-chemical')
    {
        return {
            ...Base,
            chemRate: Overrides.chemRate ?? DEFAULT_EROSION_PARAMS.chemRate,
            chemRust: Overrides.chemRust ?? DEFAULT_EROSION_PARAMS.chemRust,
            chemHydrolysis: Overrides.chemHydrolysis ?? DEFAULT_EROSION_PARAMS.chemHydrolysis,
            chemDissolution: Overrides.chemDissolution ?? DEFAULT_EROSION_PARAMS.chemDissolution,
            chemSalt: Overrides.chemSalt ?? DEFAULT_EROSION_PARAMS.chemSalt,
            chemVarnish: Overrides.chemVarnish ?? DEFAULT_EROSION_PARAMS.chemVarnish,
            chemCopper: Overrides.chemCopper ?? DEFAULT_EROSION_PARAMS.chemCopper,
            chemicalWeathering: Overrides.chemicalWeathering ?? DEFAULT_EROSION_PARAMS.chemicalWeathering
        };
    }
    if (Type === 'rock-placement')
    {
        return {
            ...Base,
            boulderDensity: Overrides.boulderDensity ?? DEFAULT_EROSION_PARAMS.boulderDensity,
            showOutcrops: Overrides.showOutcrops ?? true,
            rockfallRate: Overrides.rockfallRate ?? DEFAULT_EROSION_PARAMS.rockfallRate
        };
    }
    // 'sculpt'
    return {
        ...Base,
        deltaRes: Overrides.deltaRes || 0,
        deltas: Overrides.deltas || null, // Float32Array(Nx * Nz)
        strokeCount: Overrides.strokeCount || 0
    };
}

/*==========================================================================================================================================
                                        CATMULL-ROM 3D SPLINE DISTANCE & ELEVATION EVALUATOR
==========================================================================================================================================*/
function CatmullRomScalar(V0, V1, V2, V3, T)
{
    const T2 = T * T, T3 = T2 * T;
    return 0.5 * ((2 * V1) + (-V0 + V2) * T + (2 * V0 - 5 * V1 + 4 * V2 - V3) * T2 + (-V0 + 3 * V1 - 3 * V2 + V3) * T3);
}

export function SampleCatmullRomPolyline(ControlPoints, SubdivsPerSeg = 7)
{
    if (!ControlPoints || ControlPoints.length < 2) return ControlPoints || [];
    const N = ControlPoints.length;
    const Out = [];
    for (let I = 0; I < N - 1; ++I)
    {
        const P0 = ControlPoints[Math.max(0, I - 1)];
        const P1 = ControlPoints[I];
        const P2 = ControlPoints[I + 1];
        const P3 = ControlPoints[Math.min(N - 1, I + 2)];
        const HasY = Number.isFinite(P1[2]) && Number.isFinite(P2[2]);
        const Y0 = Number.isFinite(P0[2]) ? P0[2] : (P1[2] ?? 0);
        const Y1 = P1[2] ?? 0;
        const Y2 = P2[2] ?? 0;
        const Y3 = Number.isFinite(P3[2]) ? P3[2] : Y2;

        const Steps = (I === N - 2) ? SubdivsPerSeg : SubdivsPerSeg - 1;
        for (let S = 0; S <= Steps; ++S)
        {
            const T = S / SubdivsPerSeg;
            const X = CatmullRomScalar(P0[0], P1[0], P2[0], P3[0], T);
            const Z = CatmullRomScalar(P0[1], P1[1], P2[1], P3[1], T);
            if (HasY)
            {
                const Y = CatmullRomScalar(Y0, Y1, Y2, Y3, T);
                Out.push([X, Z, Y]);
            }
            else
            {
                Out.push([X, Z]);
            }
        }
    }
    return Out;
}

function PointToPolylineDist(Wx, Wz, Poly)
{
    let BestSq = 1e18;
    let BestAlong = 0.0;
    let BestY = undefined;
    const Segs = Poly.length - 1;
    if (Segs < 1) return { dist: 1e9, along: 0, elevY: undefined };

    for (let I = 0; I < Segs; ++I)
    {
        const Ax = Poly[I][0], Az = Poly[I][1];
        const Bx = Poly[I + 1][0], Bz = Poly[I + 1][1];
        const Ex = Bx - Ax, Ez = Bz - Az;
        const LenSq = Math.max(1e-5, Ex * Ex + Ez * Ez);
        const T = Clamp(((Wx - Ax) * Ex + (Wz - Az) * Ez) / LenSq, 0.0, 1.0);
        const Dx = Wx - (Ax + Ex * T), Dz = Wz - (Az + Ez * T);
        const DSq = Dx * Dx + Dz * Dz;
        if (DSq < BestSq)
        {
            BestSq = DSq;
            BestAlong = (I + T) / Segs;
            if (Poly[I][2] !== undefined && Poly[I + 1][2] !== undefined)
            {
                BestY = Mix(Poly[I][2], Poly[I + 1][2], T);
            }
        }
    }
    return { dist: Math.sqrt(BestSq), along: BestAlong, elevY: BestY };
}

/*==========================================================================================================================================
                                    TERRAIN REGION LAYER-STACK & THIN-SLAB SDF EVALUATOR
==========================================================================================================================================*/
/**
 * Evaluates a Terrain Region's 2D Mask SDF + Thin Base Slab + Composable Layer Stack + Falloff Heatmap!
 * Stores results in `Region.runtime` and marks `Region.dirty = false`.
 */
export function EvaluateTerrainRegion(World, Region, PreviewLayerIdForFalloff = null)
{
    const B = Region.bounds;
    const BaseRes = Clamp(Region.resolution | 0, 48, 256);
    const Aspect = B.width / Math.max(1.0, B.depth);
    const Nx = Aspect >= 1.0 ? BaseRes : Math.max(32, Math.round(BaseRes * Aspect));
    const Nz = Aspect >= 1.0 ? Math.max(32, Math.round(BaseRes / Aspect)) : BaseRes;
    const Count = Nx * Nz;
    const StepX = B.width / Math.max(1, Nx - 1);
    const StepZ = B.depth / Math.max(1, Nz - 1);

    // 1. Exact O(N) 2D Euclidean Signed Distance Field from the 2D Mask
    const { coverage: MaskCov, sdf2D: Sdf2D, hasLand: HasLand } = ComputeRegionMaskSdf2D(World, Region, Nx, Nz);

    const Heights = new Float32Array(Count);
    const FalloffPreview = new Float32Array(Count);
    const WaterChannel = new Float32Array(Count); // River/lake spline water tint mask
    // Rock Studio 3.0: drivable-path surface mask (1 = vehicle road, 2 = animal trail)
    const PathChannel = new Float32Array(Count);
    const PathKind = new Uint8Array(Count);
    const GradedPathPolys = new Map(); // layerId -> grade-clamped [x,z,y] polyline (path/trail layers)
    const SampleGridHeight = (Wx, Wz) =>
    {
        const Gx = Clamp(Math.round((Wx - B.x) / StepX), 0, Nx - 1);
        const Gz = Clamp(Math.round((Wz - B.z) / StepZ), 0, Nz - 1);
        return Heights[Gz * Nx + Gx] ?? 0;
    };

    const SeaLevel = World.seaLevel ?? 0.0;
    const SlabBottom = SeaLevel - Math.max(1.5, Number(Region.slabThickness) || 6.5);
    const BaseTop = SeaLevel + (Number(Region.baseElevation) ?? 3.0);
    const ShoreBevel = Math.max(0.0, Number(Region.shorelineBevel) ?? 16.0);

    if (!HasLand)
    {
        Heights.fill(SlabBottom);
        Region.runtime = {
            nx: Nx, nz: Nz, stepX: StepX, stepZ: StepZ,
            slabBottom: SlabBottom, baseTop: BaseTop,
            coverage: MaskCov, sdf2D: Sdf2D, heights: Heights,
            falloffMap: FalloffPreview, waterChannel: WaterChannel,
            pathChannel: PathChannel, pathKind: PathKind, traversablePaths: [], tunnels: [],
            hasLand: false, maxHeight: SlabBottom, landAreaKm2: 0
        };
        Region.dirty = false;
        return Region.runtime;
    }

    // 2. Initialize Thin Flat SDF Base Surface inside 2D Mask (zero wasted deep-underground bulk!)
    let LandCells = 0;
    for (let I = 0; I < Count; ++I)
    {
        const D2 = Sdf2D[I];
        if (D2 <= 0.0)
        {
            LandCells++;
            if (ShoreBevel > 0.5)
            {
                const ShoreT = Clamp(-D2 / ShoreBevel, 0.0, 1.0);
                const SmoothShore = ShoreT * ShoreT * (3.0 - 2.0 * ShoreT);
                Heights[I] = Mix(SeaLevel - 0.35, BaseTop, SmoothShore);
            }
            else
            {
                Heights[I] = BaseTop;
            }
        }
        else if (D2 <= Math.max(StepX, StepZ) * 1.6)
        {
            // Narrow coastal skirt tapering cleanly down to the thin slab floor
            const SkirtT = Clamp(D2 / (Math.max(StepX, StepZ) * 1.6), 0.0, 1.0);
            Heights[I] = Mix(SeaLevel - 0.35, SlabBottom, SkirtT);
        }
        else
        {
            Heights[I] = SlabBottom;
        }
    }

    // 3. Evaluate Composable Layer Stack bottom-to-top!
    const RefSpan = Region.worldFrequencySpan > 0
        ? Number(Region.worldFrequencySpan)
        : Math.max(400.0, Math.min(B.width, B.depth));

    // Identify top interactive sculpt layer so we can snapshot `preSculptHeights` for O(brush-rect) live sculpting!
    let TopLiveSculptIdx = -1;
    for (let SIdx = Region.stack.length - 1; SIdx >= 0; --SIdx)
    {
        const Cand = Region.stack[SIdx];
        if (Cand && Cand.enabled !== false && Cand.type === 'sculpt' && Cand.name !== 'Erosion Baked Surface')
        {
            TopLiveSculptIdx = SIdx;
            break;
        }
    }
    let PreSculptHeights = null;

    let DominantBiome = 'default';

    for (let LIdx = 0; LIdx < Region.stack.length; ++LIdx)
    {
        if (LIdx === TopLiveSculptIdx)
        {
            PreSculptHeights = new Float32Array(Heights);
        }
        const Layer = Region.stack[LIdx];
        const RecordFalloff = (Layer.id === PreviewLayerIdForFalloff) || (!PreviewLayerIdForFalloff && LIdx === Region.stack.length - 1);
        if (!Layer || Layer.enabled === false) continue;

        const Opacity = Clamp(Number(Layer.opacity) ?? 1.0, 0.0, 1.0);
        if (Opacity <= 1e-4 && !RecordFalloff) continue;

        const Type = Layer.type;
        if (Type === 'rock_formation' || Type === 'stratigraphic-beds' || Type.startsWith('sim-') || Type === 'rock-placement')
        {
            continue;
        }
        const Seed = (Layer.seed | 0) || 4029;
        const Combine = Layer.combine || 'add';

        // Precompute spline polyline & bounding box when evaluating a Spline Landform layer
        let Poly = null;
        let PolyBounds = null;
        if (Type === 'spline')
        {
            if (!Layer.points || Layer.points.length < 2) continue;
            // Ensure every spline control knot has an explicit 3D elevation Y [wx, wz, wy] so the 3D Gizmo can move it Up/Down!
            for (const Pt of Layer.points)
            {
                if (!Number.isFinite(Pt[2]))
                {
                    const Gx = Clamp(Math.round((Pt[0] - B.x) / StepX), 0, Nx - 1);
                    const Gz = Clamp(Math.round((Pt[1] - B.z) / StepZ), 0, Nz - 1);
                    Pt[2] = Math.round(Heights[Gz * Nx + Gx] * 10) / 10;
                }
            }
            // 'arch3d' & 'tunnel' are extracted as true 3D volumetric geometry (rock bridge & mountain tunnel bore)!
            if (Layer.splineMode === 'arch3d' || Layer.splineMode === 'tunnel') continue;

            Poly = SampleCatmullRomPolyline(Layer.points, 8);
            // Rock Studio 3.0: drivable paths get a max-grade-clamped elevation
            // profile (vehicle road 12%, animal trail 30% by default) so the
            // carved corridor is guaranteed traversable at any authored steepness.
            if (Layer.splineMode === 'path' || Layer.splineMode === 'trail')
            {
                const SurfDef = GetPathSurfaceType(Layer.surfaceType);
                const MaxG = Number(Layer.maxGrade) > 0 ? Number(Layer.maxGrade) : SurfDef.maxGrade;
                const Graded = GradePathProfile(
                    Poly.map(P => ({ x: P[0], z: P[1], y: Number.isFinite(P[2]) ? P[2] : SampleGridHeight(P[0], P[1]) })),
                    MaxG
                );
                Poly = Graded.map(S => [S.x, S.z, S.y]);
                GradedPathPolys.set(Layer.id, Poly);
            }
            const MaxReach = (Number(Layer.width) || 90.0) * 2.5 + 45.0;
            let PMinX = 1e9, PMinZ = 1e9, PMaxX = -1e9, PMaxZ = -1e9;
            for (const Pt of Poly)
            {
                if (Pt[0] < PMinX) PMinX = Pt[0];
                if (Pt[0] > PMaxX) PMaxX = Pt[0];
                if (Pt[1] < PMinZ) PMinZ = Pt[1];
                if (Pt[1] > PMaxZ) PMaxZ = Pt[1];
            }
            PolyBounds = [PMinX - MaxReach, PMinZ - MaxReach, PMaxX + MaxReach, PMaxZ + MaxReach];
        }

        // Precompute expanded instances & AABB for a Parametric SDF Basic Landform layer
        let LandformInstances = null;
        let LandformBox = null;
        if (Type === 'landform_primitive')
        {
            const ResolvedBiome = ResolveLandformBiome(Layer);
            if (ResolvedBiome && ResolvedBiome !== 'default') DominantBiome = ResolvedBiome;
            LandformInstances = BuildLandformInstances(Layer, B);
            if (!LandformInstances || LandformInstances.length === 0) continue;
            let MinX = 1e9, MinZ = 1e9, MaxX = -1e9, MaxZ = -1e9;
            for (const Inst of LandformInstances)
            {
                if (Inst.minX < MinX) MinX = Inst.minX;
                if (Inst.maxX > MaxX) MaxX = Inst.maxX;
                if (Inst.minZ < MinZ) MinZ = Inst.minZ;
                if (Inst.maxZ > MaxZ) MaxZ = Inst.maxZ;
            }
            LandformBox = [MinX, MinZ, MaxX, MaxZ];
        }

        // Ensure sculpt layer buffer matches grid resolution (bilinearly resampling if resolution changed)
        if (Type === 'sculpt')
        {
            EnsureSculptBufferMatches(Layer, Nx, Nz);
        }

        const AzRad = ((Number(Layer.azimuth) || 0.0) * Math.PI) / 180.0;
        const CosAz = Math.cos(AzRad), SinAz = Math.sin(AzRad);
        const DipRad = ((Number(Layer.dipDeg) || 0.0) * Math.PI) / 180.0;
        const StrikeRad = ((Number(Layer.strikeDeg) || 0.0) * Math.PI) / 180.0;
        const TanDip = Math.tan(DipRad);
        const DipDirX = -Math.sin(StrikeRad), DipDirZ = Math.cos(StrikeRad);

        for (let Z = 0; Z < Nz; ++Z)
        {
            const Wz = B.z + Z * StepZ;
            const BoxDz = Math.min(Wz - B.z, B.z + B.depth - Wz);
            const Row = Z * Nx;

            for (let X = 0; X < Nx; ++X)
            {
                const Idx = Row + X;
                const D2 = Sdf2D[Idx];
                if (D2 > StepX * 1.1) continue; // Outside 2D mask — zero wasted computation or ocean contamination!

                const Wx = B.x + X * StepX;
                const BoxEdgeDist = Math.min(BoxDz, Wx - B.x, B.x + B.width - Wx);
                const InlandDist = Math.max(0.0, -D2);

                const FallW = EvaluateBoundaryFalloff(InlandDist, BoxEdgeDist, Layer.falloff);
                if (RecordFalloff) FalloffPreview[Idx] = FallW;

                let MaskW = FallW * Opacity;
                if (MaskW <= 1e-4) continue;

                const CurH = Heights[Idx];
                if (Layer.heightMask?.enabled)
                {
                    const Hm = Layer.heightMask;
                    const EWeight = Smoothstep(Hm.minElev - 15.0, Hm.minElev + 5.0, CurH) *
                                    (1.0 - Smoothstep(Hm.maxElev - 5.0, Hm.maxElev + 15.0, CurH));
                    MaskW *= EWeight;
                    if (MaskW <= 1e-4) continue;
                }

                if (Type === 'sculpt')
                {
                    Heights[Idx] = Math.max(SlabBottom + 0.5, CurH + Layer.deltas[Idx] * MaskW);
                    continue;
                }

                if (Type === 'terrace')
                {
                    const Beds = Math.max(2.0, Number(Layer.bedCount) || 8.0);
                    const ReliefRef = Math.max(40.0, Number(Region.maxRelief) || 240.0);
                    const StratM = CurH + (Wx * DipDirX + Wz * DipDirZ) * TanDip;
                    const Ph = (StratM / ReliefRef) * Beds;
                    const Fl = Math.floor(Ph);
                    const Fr = Ph - Fl;
                    const SteppedFr = Mix(Fr, Smoothstep(0.16, 0.84, Fr), Clamp(Number(Layer.strength) || 0.75, 0.0, 0.98));
                    const TargetH = ((Fl + SteppedFr) / Beds) * ReliefRef - (Wx * DipDirX + Wz * DipDirZ) * TanDip;
                    Heights[Idx] = Math.max(SlabBottom + 0.5, Mix(CurH, TargetH, MaskW * Clamp(Number(Layer.strength) || 0.75, 0.0, 1.0)));
                    continue;
                }

                if (Type === 'spline')
                {
                    if (Wx < PolyBounds[0] || Wx > PolyBounds[2] || Wz < PolyBounds[1] || Wz > PolyBounds[3]) continue;
                    let Qx = Wx, Qz = Wz;
                    const Meander = Number(Layer.meander) || 0.0;
                    if (Meander > 0.01)
                    {
                        const Mw = (Number(Layer.width) || 80.0) * 0.45 * Meander;
                        Qx += (GradNoise2D(Wx * 0.004, Wz * 0.004, Seed) - 0.5) * Mw * 2.0;
                        Qz += (GradNoise2D(Wx * 0.004 + 13.7, Wz * 0.004 + 9.2, Seed + 41) - 0.5) * Mw * 2.0;
                    }
                    const { dist: SDist, along: AlongT, elevY: KnotElevY } = PointToPolylineDist(Qx, Qz, Poly);
                    const HalfW = Math.max(6.0, (Number(Layer.width) || 90.0) * 0.5);
                    if (SDist >= HalfW * 2.1) continue;

                    const Bank = Clamp(Number(Layer.bankSmooth) ?? 0.55, 0.05, 1.0);
                    const NormD = SDist / (HalfW * (1.0 + Bank));
                    if (NormD >= 1.0) continue;

                    const Profile = Math.pow(1.0 - Smoothstep(0.0, 1.0, NormD), Mix(2.2, 0.75, Bank));
                    const Amt = Number(Layer.amount) ?? 32.0;
                    const Mode = Layer.splineMode || 'grade';
                    const Has3DElev = Number.isFinite(KnotElevY);

                    if (Mode === 'path')
                    {
                        // Rock Studio 3.0 vehicle path: grade-clamped profile (precomputed
                        // above) carved with a wide flat core so vehicles drive the
                        // centreline; mask recorded for surface tint + runtime export.
                        const TargetY = Has3DElev ? KnotElevY : CurH;
                        const FlatCore = 1.0 - Smoothstep(0.42, 1.0, NormD);
                        const BlendW = Clamp(Mix(Profile, FlatCore, 0.78) * MaskW, 0.0, 1.0);
                        Heights[Idx] = Math.max(SlabBottom + 0.6, Mix(CurH, TargetY, BlendW));
                        if (SDist < HalfW)
                        {
                            PathChannel[Idx] = Math.max(PathChannel[Idx], (1.0 - SDist / HalfW) * MaskW);
                            PathKind[Idx] = 1;
                        }
                    }
                    else if (Mode === 'trail')
                    {
                        // Rock Studio 3.0 animal trail: narrower, gentler blend so it
                        // hugs the ground (hooves/goats), still grade-clamped above.
                        const TargetY = Has3DElev ? KnotElevY : CurH;
                        const BlendW = Clamp(Profile * MaskW * 0.72, 0.0, 1.0);
                        Heights[Idx] = Math.max(SlabBottom + 0.6, Mix(CurH, TargetY, BlendW));
                        if (SDist < HalfW)
                        {
                            PathChannel[Idx] = Math.max(PathChannel[Idx], (1.0 - SDist / HalfW) * MaskW);
                            PathKind[Idx] = 2;
                        }
                    }
                    else if (Mode === 'grade' || Mode === 'road')
                    {
                        // Direct 3D Elevation Cut & Fill: raising/lowering any knot on the Y-axis Gizmo pulls or carves the terrain right to KnotElevY!
                        const TargetY = Has3DElev ? KnotElevY : Mix(BaseTop + Amt * 0.8, BaseTop + 8.0, AlongT);
                        const FlatCore = 1.0 - Smoothstep(0.32, 1.0, NormD);
                        const BlendW = Clamp(Mix(Profile, FlatCore, 0.55) * MaskW, 0.0, 1.0);
                        Heights[Idx] = Math.max(SlabBottom + 0.6, Mix(CurH, TargetY, BlendW));
                    }
                    else if (Mode === 'ridge')
                    {
                        const RidgeTarget = Has3DElev ? (KnotElevY + Amt) : (CurH + Amt);
                        Heights[Idx] = Math.max(SlabBottom + 0.6, Mix(CurH, Math.max(CurH, RidgeTarget), Profile * MaskW));
                    }
                    else if (Mode === 'canyon')
                    {
                        const GorgeProfile = 1.0 - Smoothstep(0.18, 0.95, SDist / HalfW);
                        const FloorY = Has3DElev ? (KnotElevY - Amt) : (CurH - Amt);
                        Heights[Idx] = Math.max(SlabBottom + 0.6, Mix(CurH, FloorY, GorgeProfile * MaskW));
                    }
                    else if (Mode === 'river')
                    {
                        const BedBase = Has3DElev ? (KnotElevY - Amt * 0.35) : Mix(CurH * 0.55, SeaLevel + 0.6, AlongT);
                        const Carve = Math.min(CurH, BedBase) - 2.2 * Profile;
                        Heights[Idx] = Math.max(SlabBottom + 0.6, Mix(CurH, Carve, Profile * MaskW));
                        if (SDist < HalfW * 0.42) WaterChannel[Idx] = Math.max(WaterChannel[Idx], (1.0 - SDist / (HalfW * 0.42)) * MaskW);
                    }
                    else if (Mode === 'lake')
                    {
                        const BasinElev = Has3DElev ? KnotElevY : Math.max(SlabBottom + 1.0, SeaLevel + Amt * 0.25);
                        Heights[Idx] = Math.max(SlabBottom + 0.6, Mix(CurH, BasinElev - 6.0 * Profile, Profile * MaskW));
                        if (Profile > 0.35) WaterChannel[Idx] = Math.max(WaterChannel[Idx], Profile * MaskW);
                    }
                    continue;
                }

                if (Type === 'landform_primitive')
                {
                    if (Wx < LandformBox[0] || Wx > LandformBox[2] || Wz < LandformBox[1] || Wz > LandformBox[3]) continue;
                    const ShoreProtect = (Layer.falloff?.mode === 'none')
                        ? (D2 <= 0.0 ? 1.0 : 0.0)
                        : (ShoreBevel > 0.5 ? Smoothstep(0.0, Math.min(ShoreBevel, 22.0), InlandDist) : 1.0);
                    const Res = CombineLandformAtPoint(Layer, LandformInstances, Wx, Wz, CurH, BaseTop, SlabBottom, MaskW * ShoreProtect);
                    Heights[Idx] = Res.height;
                    if (Res.water > 0.01) WaterChannel[Idx] = Math.max(WaterChannel[Idx], Res.water);
                    continue;
                }

                if (Type === 'rock_formation')
                {
                    continue;
                }

                // Procedural Landform Generators (Multifractal, Ridged, Voronoi, Billow)
                const Scale = Math.max(0.2, Number(Layer.scale) || 2.2);
                let NxCoord = (Wx / RefSpan) * Scale;
                let NzCoord = (Wz / RefSpan) * Scale;

                const WarpAmt = Number(Layer.warp) || 0.0;
                if (WarpAmt > 0.005)
                {
                    const WpX = Fbm2D(NxCoord * 1.35 + 7.1, NzCoord * 1.35 + 3.4, 3, 0.5, 2.0, Seed + 701) - 0.5;
                    const WpZ = Fbm2D(NxCoord * 1.35 + 19.8, NzCoord * 1.35 + 11.2, 3, 0.5, 2.0, Seed + 809) - 0.5;
                    NxCoord += WpX * WarpAmt * 0.85;
                    NzCoord += WpZ * WarpAmt * 0.85;
                }

                let Signal = 0.0;
                if (Type === 'multifractal')
                {
                    Signal = HybridMultifractal2D(
                        NxCoord, NzCoord,
                        Clamp(Layer.octaves | 0, 2, 8),
                        Clamp(Number(Layer.gain) || 0.52, 0.2, 0.85),
                        Number(Layer.valleyOffset) ?? 0.24,
                        Seed
                    );
                }
                else if (Type === 'ridged')
                {
                    // Rotate coordinates slightly along strike azimuth for anisotropic mountain chains
                    const Rx = NxCoord * CosAz + NzCoord * SinAz;
                    const Rz = (-NxCoord * SinAz + NzCoord * CosAz) * 1.28;
                    Signal = RidgedMultifractal2D(
                        Rx, Rz,
                        Clamp(Layer.octaves | 0, 2, 8),
                        0.55,
                        Clamp(Number(Layer.sharpness) ?? 0.72, 0.0, 1.0),
                        Seed
                    );
                }
                else if (Type === 'voronoi')
                {
                    Signal = VoronoiCellular2D(
                        NxCoord, NzCoord,
                        Layer.variant | 0,
                        Clamp(Number(Layer.jitter) ?? 0.82, 0.0, 1.0),
                        Clamp(Number(Layer.sharpness) ?? 0.74, 0.0, 1.0),
                        Seed
                    );
                }
                else if (Type === 'billow')
                {
                    Signal = BillowFolded2D(
                        NxCoord, NzCoord,
                        Clamp(Layer.octaves | 0, 2, 7),
                        Clamp(Number(Layer.duneMix) ?? 0.2, 0.0, 1.0),
                        AzRad,
                        Seed
                    );
                }

                const Delta = Signal * (Number(Layer.amplitude) || 120.0);
                let TargetH = CurH + Delta;
                if (Combine === 'sub') TargetH = Math.max(SlabBottom + 0.5, CurH - Math.abs(Delta));
                else if (Combine === 'smin') TargetH = SdfSmoothMaxPoly(CurH, BaseTop + Delta, Math.max(4.0, Number(Layer.blendK) || 22.0));
                else if (Combine === 'smax_sub') TargetH = Math.max(SlabBottom + 0.5, SdfSmoothMinPoly(CurH, CurH - Math.abs(Delta), Math.max(4.0, Number(Layer.blendK) || 22.0)));
                else if (Combine === 'max') TargetH = Math.max(CurH, BaseTop + Delta);
                else if (Combine === 'min') TargetH = Math.min(CurH, BaseTop + Delta);
                else if (Combine === 'lerp') TargetH = BaseTop + Delta;

                // When Falloff == 'none' (Full Cliff Edge), maintain sharp vertical cliff wall right up to D2 == 0!
                const ShoreProtect = (Layer.falloff?.mode === 'none')
                    ? (D2 <= 0.0 ? 1.0 : 0.0)
                    : (ShoreBevel > 0.5 ? Smoothstep(0.0, Math.min(ShoreBevel, 22.0), InlandDist) : 1.0);

                Heights[Idx] = Math.max(SlabBottom + 0.5, Mix(CurH, TargetH, MaskW * ShoreProtect));
            }
        }
    }

    // If no interactive sculpt layer existed yet, snapshot final stack output as `preSculptHeights`
    if (!PreSculptHeights)
    {
        PreSculptHeights = new Float32Array(Heights);
    }

    // Compute peak height & land area telemetry
    let MaxHeight = SlabBottom;
    for (let I = 0; I < Count; ++I)
    {
        if (Sdf2D[I] <= 0.0 && Heights[I] > MaxHeight) MaxHeight = Heights[I];
    }
    const CellAreaM2 = StepX * StepZ;
    const LandAreaKm2 = (LandCells * CellAreaM2) / 1e6;
    const BaseSig = ComputeRegionBaseSignature(World, Region);

    // Rock Studio 3.0 export records: graded traversable paths (player vehicle
    // + animal agents) and tunnel bores with portal/clearance data, serialised
    // into project JSON and consumed by vehicle / animal-agent runtimes.
    const TraversablePaths = [];
    const Tunnels = [];
    for (const Layer of Region.stack)
    {
        if (!Layer || Layer.enabled === false || Layer.type !== 'spline' || !Layer.points || Layer.points.length < 2) continue;
        if (Layer.splineMode === 'path' || Layer.splineMode === 'trail')
        {
            const Poly = GradedPathPolys.get(Layer.id)
                || SampleCatmullRomPolyline(Layer.points, 8).map(P => [
                    P[0], P[1], Number.isFinite(P[2]) ? P[2] : SampleGridHeight(P[0], P[1])]);
            const IsTrail = Layer.splineMode === 'trail';
            TraversablePaths.push(BuildTraversablePath({
                id: Layer.id, name: Layer.name,
                surfaceType: Layer.surfaceType || (IsTrail ? 'animal_trail' : 'vehicle_road'),
                widthM: Number(Layer.pathWidthM) > 0 ? Number(Layer.pathWidthM)
                    : Math.max(1.6, (Number(Layer.width) || 28) * (IsTrail ? 0.45 : 0.62)),
                maxGrade: Number(Layer.maxGrade) > 0 ? Number(Layer.maxGrade) : undefined,
                travelBy: Layer.travelBy || undefined,
                sampleSpacingM: 6.0,
                points: Poly
            }));
        }
        else if (Layer.splineMode === 'tunnel')
        {
            const AmountM = Number(Layer.amount) || 18.0;
            Tunnels.push(BuildTunnel({
                id: Layer.id, name: Layer.name,
                widthM: Math.max(4, Number(Layer.width) || 38),
                clearanceM: TunnelClearanceFromAmount(AmountM),
                points: Layer.points.map(P => [
                    P[0], P[1],
                    TunnelFloorYFromEditorPointY(Number.isFinite(P[2]) ? P[2] : SampleGridHeight(P[0], P[1]), AmountM)
                ])
            }));
        }
    }

    const PrevRuntime = Region.runtime;
    Region.runtime = {
        nx: Nx, nz: Nz, stepX: StepX, stepZ: StepZ,
        slabBottom: SlabBottom, baseTop: BaseTop,
        coverage: MaskCov, sdf2D: Sdf2D, heights: Heights,
        preSculptHeights: PreSculptHeights,
        topSculptLayerId: TopLiveSculptIdx >= 0 ? Region.stack[TopLiveSculptIdx].id : null,
        baseSignature: BaseSig,
        erosionStale: !!(Region.erosionBaseSig && Region.erosionBaseSig !== BaseSig),
        falloffMap: FalloffPreview, waterChannel: WaterChannel,
        pathChannel: PathChannel, pathKind: PathKind,
        traversablePaths: TraversablePaths, tunnels: Tunnels,
        dominantBiome: DominantBiome,
        hasLand: true, maxHeight: MaxHeight, landAreaKm2: LandAreaKm2
    };
    // Preserve live erosion state + data-map lens across stack re-evaluations
    // (baked erosion persists via the 'Erosion Baked Surface' sculpt deltas).
    if (PrevRuntime && PrevRuntime.erosion) Region.runtime.erosion = PrevRuntime.erosion;
    if (PrevRuntime && PrevRuntime.mapLensData) Region.runtime.mapLensData = PrevRuntime.mapLensData;
    Region.dirty = false;
    return Region.runtime;
}

/**
 * Deterministic FNV-1a structural hash of a Region's upstream non-erosion layers & mask state
 * so editing base mountains/splines/masks immediately flags baked erosion as stale (`erosionStale: true`).
 */
export function ComputeRegionBaseSignature(World, Region)
{
    let H = 2166136261 >>> 0;
    const MixStr = Str =>
    {
        for (let I = 0; I < Str.length; ++I)
        {
            H ^= Str.charCodeAt(I);
            H = Math.imul(H, 16777619) >>> 0;
        }
    };
    const B = Region.bounds;
    MixStr(`${B.x},${B.z},${B.width},${B.depth}|${Region.resolution}|${Region.baseElevation}|${Region.slabThickness}|${Region.shorelineBevel}|${Region.worldFrequencySpan || 0}|${World.seaLevel ?? 0}`);
    for (const M of World.maskLayers)
    {
        if (!Region.maskLayerId || Region.maskLayerId === 'all' || Region.maskLayerId === M.id)
        {
            MixStr(`|m:${M.id}:${M.visible ? 1 : 0}:${M.revision}`);
        }
    }
    for (const Lyr of Region.stack)
    {
        if (!Lyr || Lyr.name === 'Erosion Baked Surface' || Lyr.type === 'stratigraphic-beds' || Lyr.type?.startsWith('sim-') || Lyr.type === 'rock-placement') continue;
        MixStr(`|l:${Lyr.id}:${Lyr.type}:${Lyr.enabled ? 1 : 0}:${Lyr.opacity ?? 1}:${Lyr.combine || 'add'}:${Lyr.amplitude ?? 0}:${Lyr.scale ?? 0}:${Lyr.seed ?? 0}:${Lyr.octaves ?? 0}:${Lyr.gain ?? 0}:${Lyr.warp ?? 0}:${Lyr.sharpness ?? 0}:${Lyr.azimuth ?? 0}:${Lyr.variant ?? 0}:${Lyr.bedCount ?? 0}:${Lyr.strength ?? 0}:${Lyr.dipDeg ?? 0}:${Lyr.splineMode || ''}:${Lyr.width ?? 0}:${Lyr.amount ?? 0}:${Lyr.strokeCount ?? 0}:${Lyr.falloff?.mode || ''}:${Lyr.falloff?.distance ?? 0}:${Lyr.falloff?.edgeFloor ?? 0}`);
        if (Lyr.type === 'landform_primitive')
        {
            MixStr(`|lf:${Lyr.archetype}:${Lyr.coverageMode || ''}:${Lyr.biomeOverride || ''}:${Lyr.scaleFreq ?? 1.5}:${Lyr.placementMode}:${Lyr.centerX}:${Lyr.centerZ}:${Lyr.radiusM}:${Lyr.lengthM}:${Lyr.heightM}:${Lyr.azimuthDeg}:${Lyr.blendK}:${Lyr.detailRoughness}:${Lyr.profileCurve}:${Lyr.radialFlutes}:${Lyr.fluteDepth}:${Lyr.ridgeSharpness}:${Lyr.craterRadius}:${Lyr.craterDepth}:${Lyr.rimLipHeight}:${Lyr.resurgentDome}:${Lyr.breachAngleDeg}:${Lyr.asymmetry}:${Lyr.footprintPower}:${Lyr.cliffSteepness}:${Lyr.talusApron}:${Lyr.strataSteps}:${Lyr.dipTiltDeg}:${Lyr.flatFloor}:${Lyr.meanderAmp}:${Lyr.foldCount}:${Lyr.hornLength}:${Lyr.wallOverhang}:${Lyr.instanceCount}:${Lyr.arraySpacingM}:${Lyr.scatterSpreadM}:${Lyr.scaleFalloff}:${Lyr.lateralJitter}:${Lyr.sizeVariance}:${Lyr.angleJitter}`);
        }
        if (Array.isArray(Lyr.points))
        {
            for (const Pt of Lyr.points) MixStr(`(${Pt[0]},${Pt[1]},${Pt[2] ?? 0})`);
        }
    }
    return H.toString(16).padStart(8, '0');
}

function EnsureSculptBufferMatches(Layer, Nx, Nz)
{
    const TargetLen = Nx * Nz;
    if (Layer.deltas instanceof Float32Array && Layer.deltas.length === TargetLen && Layer.nx === Nx && Layer.nz === Nz)
    {
        return;
    }
    const Next = new Float32Array(TargetLen);
    if (Layer.deltas instanceof Float32Array && Layer.nx > 1 && Layer.nz > 1)
    {
        const OldNx = Layer.nx, OldNz = Layer.nz, Old = Layer.deltas;
        for (let Z = 0; Z < Nz; ++Z)
        {
            const V = (Z / (Nz - 1)) * (OldNz - 1);
            const Z0 = Math.floor(V), Z1 = Math.min(OldNz - 1, Z0 + 1), Tz = V - Z0;
            for (let X = 0; X < Nx; ++X)
            {
                const U = (X / (Nx - 1)) * (OldNx - 1);
                const X0 = Math.floor(U), X1 = Math.min(OldNx - 1, X0 + 1), Tx = U - X0;
                const C00 = Old[Z0 * OldNx + X0], C10 = Old[Z0 * OldNx + X1];
                const C01 = Old[Z1 * OldNx + X0], C11 = Old[Z1 * OldNx + X1];
                Next[Z * Nx + X] = Mix(Mix(C00, C10, Tx), Mix(C01, C11, Tx), Tz);
            }
        }
    }
    Layer.deltas = Next;
    Layer.nx = Nx;
    Layer.nz = Nz;
}

/*==========================================================================================================================================
                                     REAL-TIME TERRAIN SDF SCULPT BRUSH KERNEL
==========================================================================================================================================*/
/**
 * Applies a 3D terrain sculpt dab at world point (Wx, Wy, Wz) on `Region`:
 * - Automatically finds or creates the top `SDF Sculpt Layer` in `Region.stack`
 * - Supports `'raise'`, `'lower'`, `'smooth'`, `'flatten'`, `'pinch'`, plus true 3D SDF `'overhang'` & `'cave'`!
 */
export function ApplyTerrainSculptDab(World, Region, HitPos, Mode = 'raise', Settings = {})
{
    if (!Region || Region.locked) return false;
    if (!Region.runtime) EvaluateTerrainRegion(World, Region);
    const Rt = Region.runtime;
    if (!Rt || !Rt.hasLand) return false;

    const Radius = Clamp(Number(Settings.radius) || 85.0, 8.0, 900.0);
    const Strength = Clamp(Number(Settings.strength) ?? 0.65, 0.04, 1.0);
    const Invert = !!Settings.invert;

    // True 3D Volumetric SDF Overhang / Cave Carve operation (stored as analytical 3D SDF capsules — NO 96-op cap!)
    if (Mode === 'overhang' || Mode === 'cave')
    {
        const IsCave = (Mode === 'cave') !== Invert;
        const PrevPos = Settings.prevPos || HitPos;
        Region.sdf3DOps.push({
            ax: PrevPos[0], ay: PrevPos[1], az: PrevPos[2],
            bx: HitPos[0], by: HitPos[1], bz: HitPos[2],
            radius: Math.max(6.0, Radius * 0.44),
            blend: Math.max(2.5, Radius * 0.18),
            op: IsCave ? 'cave' : 'overhang'
        });
        Region.meshDirty = true;
        return true;
    }

    // Find active sculpt layer or create one at top of stack
    let SculptLayer = Region.stack.find(L => L.id === Settings.targetLayerId && L.type === 'sculpt');
    if (!SculptLayer)
    {
        for (let I = Region.stack.length - 1; I >= 0; --I)
        {
            if (Region.stack[I].type === 'sculpt' && Region.stack[I].enabled !== false && Region.stack[I].name !== 'Erosion Baked Surface')
            {
                SculptLayer = Region.stack[I];
                break;
            }
        }
    }
    let CreatedAtTop = false;
    if (!SculptLayer)
    {
        SculptLayer = CreateTerrainLayer('sculpt', {
            name: 'SDF Sculpt Edits',
            falloff: { mode: 'none', distance: 100 }
        });
        Region.stack.push(SculptLayer);
        CreatedAtTop = true;
    }
    EnsureSculptBufferMatches(SculptLayer, Rt.nx, Rt.nz);

    const B = Region.bounds;
    const Nx = Rt.nx, Nz = Rt.nz;
    const StepX = Rt.stepX, StepZ = Rt.stepZ;
    const X0 = Clamp(Math.floor((HitPos[0] - Radius - B.x) / StepX), 0, Nx - 1);
    const X1 = Clamp(Math.ceil((HitPos[0] + Radius - B.x) / StepX), 0, Nx - 1);
    const Z0 = Clamp(Math.floor((HitPos[2] - Radius - B.z) / StepZ), 0, Nz - 1);
    const Z1 = Clamp(Math.ceil((HitPos[2] + Radius - B.z) / StepZ), 0, Nz - 1);
    if (X1 < X0 || Z1 < Z0) return false;

    const EffectiveMode = (Mode === 'raise' && Invert) ? 'lower' : (Mode === 'lower' && Invert) ? 'raise' : Mode;
    const TargetFlattenH = Settings.flattenHeight ?? HitPos[1];
    const Deltas = SculptLayer.deltas;
    const Heights = Rt.heights;

    // Copy sub-window of current composite heights for smooth/pinch
    let CopyH = null;
    const SubW = X1 - X0 + 1, SubD = Z1 - Z0 + 1;
    if (EffectiveMode === 'smooth' || EffectiveMode === 'pinch')
    {
        CopyH = new Float32Array(SubW * SubD);
        for (let Z = Z0; Z <= Z1; ++Z)
        {
            for (let X = X0; X <= X1; ++X)
            {
                CopyH[(Z - Z0) * SubW + (X - X0)] = Heights[Z * Nx + X];
            }
        }
    }

    for (let Z = Z0; Z <= Z1; ++Z)
    {
        const Wz = B.z + Z * StepZ;
        for (let X = X0; X <= X1; ++X)
        {
            const Idx = Z * Nx + X;
            if (Rt.sdf2D[Idx] > StepX * 0.5) continue;

            const Wx = B.x + X * StepX;
            const Dist = Math.hypot(Wx - HitPos[0], Wz - HitPos[2]);
            if (Dist >= Radius) continue;

            const U = 1.0 - (Dist / Radius) * (Dist / Radius);
            const W = U * U * Strength;

            if (EffectiveMode === 'raise')
            {
                Deltas[Idx] += W * Radius * 0.22;
            }
            else if (EffectiveMode === 'lower')
            {
                Deltas[Idx] -= W * Radius * 0.22;
            }
            else if (EffectiveMode === 'flatten')
            {
                const Diff = TargetFlattenH - Heights[Idx];
                Deltas[Idx] += Diff * W * 0.55;
            }
            else if (EffectiveMode === 'smooth')
            {
                const Lx = X - X0, Lz = Z - Z0;
                const At = (Ax, Az) => CopyH[Clamp(Az, 0, SubD - 1) * SubW + Clamp(Ax, 0, SubW - 1)];
                const Avg = (At(Lx - 1, Lz) + At(Lx + 1, Lz) + At(Lx, Lz - 1) + At(Lx, Lz + 1)) * 0.25;
                Deltas[Idx] += (Avg - CopyH[Lz * SubW + Lx]) * W * 0.72;
            }
            else if (EffectiveMode === 'pinch')
            {
                const Crest = Math.pow(1.0 - Dist / Radius, 2.4) * Radius * 0.16 * Strength;
                Deltas[Idx] += Invert ? -Crest : Crest;
            }
            else if (EffectiveMode === 'restore')
            {
                Deltas[Idx] *= (1.0 - Clamp(W * 0.78, 0.0, 1.0));
            }
        }
    }

    SculptLayer.strokeCount = (SculptLayer.strokeCount || 0) + 1;

    // Fast O(brush-subrect) scissored update when sculpting the top active sculpt layer!
    const IsTopMostActive = Region.stack.slice(Region.stack.indexOf(SculptLayer) + 1).every(L => !L || L.enabled === false);
    if (IsTopMostActive && Rt.preSculptHeights && (CreatedAtTop || Rt.topSculptLayerId === SculptLayer.id))
    {
        if (CreatedAtTop) Rt.topSculptLayerId = SculptLayer.id;
        const Opac = Clamp(Number(SculptLayer.opacity) ?? 1.0, 0.0, 1.0);
        const ShoreBevel = Number(Region.shorelineBevel) ?? 18.0;
        for (let Z = Z0; Z <= Z1; ++Z)
        {
            const Wz = B.z + Z * StepZ;
            const BoxEdgeZ = Math.min(Wz - B.z, B.z + B.depth - Wz);
            for (let X = X0; X <= X1; ++X)
            {
                const Idx = Z * Nx + X;
                const D2 = Rt.sdf2D[Idx];
                if (D2 > StepX * 0.5) continue;
                const Wx = B.x + X * StepX;
                const BoxEdgeDist = Math.min(BoxEdgeZ, Wx - B.x, B.x + B.width - Wx);
                const InlandDist = Math.max(0.0, -D2);
                const FallW = EvaluateBoundaryFalloff(InlandDist, BoxEdgeDist, SculptLayer.falloff);
                const MaskW = FallW * Opac;
                const ShoreProtect = (SculptLayer.falloff?.mode === 'none')
                    ? (D2 <= 0.0 ? 1.0 : 0.0)
                    : (ShoreBevel > 0.5 ? Smoothstep(0.0, Math.min(ShoreBevel, 22.0), InlandDist) : 1.0);
                const BaseH = Rt.preSculptHeights[Idx];
                const TargetH = BaseH + Deltas[Idx];
                Heights[Idx] = Math.max(Rt.slabBottom + 0.5, Mix(BaseH, TargetH, MaskW * ShoreProtect));
                if (D2 <= 0.0 && Heights[Idx] > Rt.maxHeight) Rt.maxHeight = Heights[Idx];
            }
        }
        Rt.baseSignature = ComputeRegionBaseSignature(World, Region);
        Rt.erosionStale = !!(Region.erosionBaseSig && Region.erosionBaseSig !== Rt.baseSignature);
        Region.dirty = false;
        Region.meshDirty = true;
        return true;
    }

    Region.dirty = true;
    Region.meshDirty = true;
    return true;
}

/*==========================================================================================================================================
                     SPACE-EFFICIENT THIN-SLAB SDF -> WATERTIGHT TRIANGLE MESH EXTRACTOR (.OBJ / .STL / GPU)
==========================================================================================================================================*/
/**
 * Converts an evaluated Terrain Region's Thin-Slab SDF + 3D Overhang/Cave SDF into an indexed triangle mesh!
 * - Skips 100% of empty ocean cells outside the 2D mask (`sdf2D > skirtWidth`) -> zero wasted vertices!
 * - Builds both the top geological surface AND the thin flat underside slab (`y = slabBottom`) + watertight perimeter cliff skirt
 *   so toggling Ocean OFF reveals the exact thin flat SDF body requested!
 */
export function ExtractRegionTriangleMesh(World, Region, Options = {})
{
    const Rt = Region.dirty || !Region.runtime ? EvaluateTerrainRegion(World, Region, Options.previewFalloffLayerId) : Region.runtime;
    if (!Rt || !Rt.hasLand)
    {
        return {
            positions: new Float32Array(0),
            normals: new Float32Array(0),
            colors: new Float32Array(0),
            aux: new Float32Array(0), // [falloffWeight, slopeDegNorm]
            indices: new Uint32Array(0),
            vertexCount: 0,
            triangleCount: 0
        };
    }

    const B = Region.bounds;
    const Nx = Rt.nx, Nz = Rt.nz;
    const StepX = Rt.stepX, StepZ = Rt.stepZ;
    const SlabBottom = Rt.slabBottom;
    const SeaLevel = World.seaLevel ?? 0.0;
    const SkirtMaxD = Math.max(StepX, StepZ) * 1.55;
    const IncludeUnderside = Options.includeUnderside !== false;

    // Determine active vertices inside mask + skirt
    const TopVertIdx = new Int32Array(Nx * Nz);
    TopVertIdx.fill(-1);

    const PosList = [];
    const NormList = [];
    const ColList = [];
    const AuxList = [];
    const IdxList = [];

    for (let Z = 0; Z < Nz; ++Z)
    {
        const Wz = B.z + Z * StepZ;
        const Zm = Math.max(0, Z - 1), Zp = Math.min(Nz - 1, Z + 1);
        for (let X = 0; X < Nx; ++X)
        {
            const Cell = Z * Nx + X;
            const D2 = Rt.sdf2D[Cell];
            if (D2 > SkirtMaxD) continue;

            const Wx = B.x + X * StepX;
            const H = Rt.heights[Cell];

            const Xm = Math.max(0, X - 1), Xp = Math.min(Nx - 1, X + 1);
            const HL = Rt.heights[Z * Nx + Xm], HR = Rt.heights[Z * Nx + Xp];
            const HU = Rt.heights[Zm * Nx + X], HD = Rt.heights[Zp * Nx + X];
            const DhDx = (HR - HL) / ((Xp - Xm || 1) * StepX);
            const DhDz = (HD - HU) / ((Zp - Zm || 1) * StepZ);
            const InvLen = 1.0 / Math.hypot(DhDx, 1.0, DhDz);
            const NxVal = -DhDx * InvLen, NyVal = InvLen, NzVal = -DhDz * InvLen;
            const SlopeDeg = Math.acos(Clamp(NyVal, -1.0, 1.0)) * 57.2957795;
            // Local Laplacian curvature: > 0 concave valley/crevice, < 0 convex ridge/spine
            const Curvature = ((HL + HR + HU + HD) * 0.25 - H) / Math.max(2.0, StepX);

            const Litho = ComputeFlatLithologyColor(
                H, SeaLevel, SlopeDeg, Rt.waterChannel[Cell], D2, SlabBottom,
                Rt.dominantBiome || 'default', Curvature, Wx, Wz, Math.max(60.0, Rt.maxHeight - SeaLevel)
            );

            // ---- Erosion overlays (live simulated surface state) ----
            let CR = Litho[0], CG = Litho[1], CB = Litho[2];
            const Er = Rt.erosion;
            if (Er && Cell < Er.nx * Er.nz)
            {
                // Aeolian sand sheet
                const SandT = Clamp(Er.sand[Cell] / 0.6, 0, 1) * 0.85;
                CR = Mix(CR, 0.82, SandT); CG = Mix(CG, 0.68, SandT); CB = Mix(CB, 0.42, SandT);
                // Chemical staining (Fe rust / Cu patina / Mn varnish / salt crust)
                CR = Mix(CR, 0.55, Clamp(Er.fe[Cell], 0, 1) * 0.32); CG = Mix(CG, 0.26, Clamp(Er.fe[Cell], 0, 1) * 0.28); CB = Mix(CB, 0.16, Clamp(Er.fe[Cell], 0, 1) * 0.28);
                CR = Mix(CR, 0.22, Clamp(Er.cu[Cell], 0, 1) * 0.26); CG = Mix(CG, 0.58, Clamp(Er.cu[Cell], 0, 1) * 0.32); CB = Mix(CB, 0.48, Clamp(Er.cu[Cell], 0, 1) * 0.3);
                CR = Mix(CR, 0.24, Clamp(Er.mn[Cell], 0, 1) * 0.3); CG = Mix(CG, 0.2, Clamp(Er.mn[Cell], 0, 1) * 0.28); CB = Mix(CB, 0.26, Clamp(Er.mn[Cell], 0, 1) * 0.3);
                const SaltT = Clamp(Er.salt[Cell], 0, 1) * 0.5;
                CR = Mix(CR, 0.9, SaltT); CG = Mix(CG, 0.88, SaltT); CB = Mix(CB, 0.82, SaltT);
                // Snow / glacier ice
                const SnowT = Clamp(Er.snow[Cell] / 0.5, 0, 1);
                CR = Mix(CR, 0.86, SnowT); CG = Mix(CG, 0.88, SnowT); CB = Mix(CB, 0.94, SnowT);
                const IceT = Clamp(Er.ice[Cell] / 1.2, 0, 1) * 0.85;
                CR = Mix(CR, 0.55, IceT); CG = Mix(CG, 0.76, IceT); CB = Mix(CB, 0.9, IceT);
            }

            // ---- Rock Studio 3.0 drivable surface tint: dirt road / pale animal trail ----
            if (Rt.pathChannel && Cell < Rt.pathChannel.length && Rt.pathChannel[Cell] > 0.01)
            {
                const PCh = Clamp(Rt.pathChannel[Cell], 0, 1) * 0.88;
                const IsTrailPx = Rt.pathKind && Rt.pathKind[Cell] === 2;
                const DirtR = IsTrailPx ? 0.63 : 0.55, DirtG = IsTrailPx ? 0.55 : 0.42, DirtB = IsTrailPx ? 0.38 : 0.27;
                CR = Mix(CR, DirtR, PCh); CG = Mix(CG, DirtG, PCh); CB = Mix(CB, DirtB, PCh);
            }

            // ---- Data-map diagnostic lens: false-color turbo ramp per cell ----
            if (Rt.mapLensData && Cell < Rt.mapLensData.length)
            {
                const T = Clamp(Rt.mapLensData[Cell], 0, 1);
                CR = TurboRampJS(T, 0); CG = TurboRampJS(T, 1); CB = TurboRampJS(T, 2);
            }

            const VId = PosList.length / 3;
            TopVertIdx[Cell] = VId;
            PosList.push(Wx, H, Wz);
            NormList.push(NxVal, NyVal, NzVal);
            ColList.push(CR, CG, CB);
            // aux = [falloffWeight, slopeNorm, waterDepthM, wetness] — vec4!
            AuxList.push(
                Rt.falloffMap[Cell], Clamp(SlopeDeg / 90.0, 0.0, 1.0),
                Er && Cell < Er.w.length ? Clamp(Er.w[Cell], 0, 8) : 0,
                Er && Cell < Er.wetness.length ? Clamp(Er.wetness[Cell], 0, 1) : Rt.waterChannel[Cell] * 0.4
            );
        }
    }

    // Identify snapped 2D grid footprints of true 3D volumetric features (caves, smooth overhangs & 3D mountain tunnel bores)
    // so their overlapping 2.5D top surface quads are replaced cleanly by watertight 3D Dual-Surface-Nets patches!
    const VolBricks = BuildVolumetric3DBricks(Region, Rt);
    const SuppressTopQuad = VolBricks.length > 0 ? new Uint8Array((Nx - 1) * (Nz - 1)) : null;
    if (SuppressTopQuad)
    {
        for (const Brk of VolBricks)
        {
            for (let Z = Brk.gz0; Z < Brk.gz1; ++Z)
            {
                for (let X = Brk.gx0; X < Brk.gx1; ++X)
                {
                    SuppressTopQuad[Z * (Nx - 1) + X] = 1;
                }
            }
        }
    }

    // Emit top terrain triangles for active cells
    const CellActive = new Uint8Array((Nx - 1) * (Nz - 1));
    for (let Z = 0; Z < Nz - 1; ++Z)
    {
        for (let X = 0; X < Nx - 1; ++X)
        {
            const I00 = TopVertIdx[Z * Nx + X];
            const I10 = TopVertIdx[Z * Nx + (X + 1)];
            const I01 = TopVertIdx[(Z + 1) * Nx + X];
            const I11 = TopVertIdx[(Z + 1) * Nx + (X + 1)];
            if (I00 < 0 || I10 < 0 || I01 < 0 || I11 < 0) continue;

            const QIdx = Z * (Nx - 1) + X;
            CellActive[QIdx] = 1;
            if (SuppressTopQuad && SuppressTopQuad[QIdx]) continue;
            // Counter-clockwise upward-facing winding (+Y when X right, Z forward/south -> (00, 01, 11) & (00, 11, 10))
            IdxList.push(I00, I01, I11, I00, I11, I10);
        }
    }

    // Build thin flat underside slab & perimeter sidewall skirt so the SDF body is a clean thin closed wafer!
    if (IncludeUnderside && PosList.length > 0)
    {
        const BotVertIdx = new Int32Array(Nx * Nz);
        BotVertIdx.fill(-1);
        const GetBotVert = GridCell =>
        {
            if (BotVertIdx[GridCell] >= 0) return BotVertIdx[GridCell];
            const TopV = TopVertIdx[GridCell];
            const Wx = PosList[TopV * 3], Wz = PosList[TopV * 3 + 2];
            const BId = PosList.length / 3;
            BotVertIdx[GridCell] = BId;
            PosList.push(Wx, SlabBottom, Wz);
            NormList.push(0, -1, 0);
            ColList.push(0.055, 0.058, 0.064); // Clean dark basalt slab underside
            AuxList.push(0.0, 0.0, 0.0, 0.0);
            return BId;
        };

        const EmitSkirtQuad = (CellA, CellB, OutNx, OutNz) =>
        {
            const Ta = TopVertIdx[CellA], Tb = TopVertIdx[CellB];
            if (Ta < 0 || Tb < 0) return;
            const BaseV = PosList.length / 3;
            const Ax = PosList[Ta * 3], Ay = PosList[Ta * 3 + 1], Az = PosList[Ta * 3 + 2];
            const Bx = PosList[Tb * 3], By = PosList[Tb * 3 + 1], Bz = PosList[Tb * 3 + 2];
            PosList.push(
                Ax, Ay, Az,
                Bx, By, Bz,
                Bx, SlabBottom, Bz,
                Ax, SlabBottom, Az
            );
            for (let K = 0; K < 4; ++K)
            {
                NormList.push(OutNx, 0, OutNz);
                ColList.push(0.105, 0.098, 0.088);
                AuxList.push(0.0, 1.0, 0.0, 0.0);
            }
            IdxList.push(BaseV, BaseV + 3, BaseV + 2, BaseV, BaseV + 2, BaseV + 1);
        };

        for (let Z = 0; Z < Nz - 1; ++Z)
        {
            for (let X = 0; X < Nx - 1; ++X)
            {
                if (!CellActive[Z * (Nx - 1) + X]) continue;
                const C00 = Z * Nx + X;
                const C10 = Z * Nx + (X + 1);
                const C01 = (Z + 1) * Nx + X;
                const C11 = (Z + 1) * Nx + (X + 1);

                // Underside floor triangles (stride 2 interior decimation keeps thin underside featherlight!)
                const B00 = GetBotVert(C00), B10 = GetBotVert(C10);
                const B01 = GetBotVert(C01), B11 = GetBotVert(C11);
                IdxList.push(B00, B11, B01, B00, B10, B11);

                // Perimeter cliff walls wherever an active mask cell borders empty ocean or region edge
                if (Z === 0 || !CellActive[(Z - 1) * (Nx - 1) + X]) EmitSkirtQuad(C10, C00, 0, -1);
                if (Z === Nz - 2 || !CellActive[(Z + 1) * (Nx - 1) + X]) EmitSkirtQuad(C01, C11, 0, 1);
                if (X === 0 || !CellActive[Z * (Nx - 1) + (X - 1)]) EmitSkirtQuad(C00, C01, -1, 0);
                if (X === Nx - 2 || !CellActive[Z * (Nx - 1) + (X + 1)]) EmitSkirtQuad(C11, C10, 1, 0);
            }
        }
    }

    // Extract true 3D Volumetric SDF Caves, Smooth Overhangs & Mountain Tunnel Bores via Dual Surface Nets!
    if (VolBricks.length > 0)
    {
        AppendVolumetric3DBricksMesh(World, Region, Rt, VolBricks, PosList, NormList, ColList, AuxList, IdxList);
    }

    // Extract 3D Volumetric Spline Rock Bridges / Overhang Tubes ('arch3d' spline layers!)
    Append3DSplineTubeMeshes(Region, PosList, NormList, ColList, AuxList, IdxList);

    // Extract Pure-SDF Fractured Rock & Cliff Formations ('rock_formation' layers via QEF Dual Contouring!)
    AppendPureSdfRockFormationLayers(Region, Rt, PosList, NormList, ColList, AuxList, IdxList);

    return {
        positions: new Float32Array(PosList),
        normals: new Float32Array(NormList),
        colors: new Float32Array(ColList),
        aux: new Float32Array(AuxList),
        indices: new Uint32Array(IdxList),
        vertexCount: PosList.length / 3,
        triangleCount: IdxList.length / 3,
        volumetric3DBrickCount: VolBricks.length
    };
}

function AppendPureSdfRockFormationLayers(Region, Rt, PosList, NormList, ColList, AuxList, IdxList)
{
    if (!Region || !Region.stack || !Rt) return;
    const B = Region.bounds;

    for (const Layer of Region.stack)
    {
        if (!Layer || Layer.enabled === false || Layer.type !== 'rock_formation') continue;

        const Fp = Layer.fractureParams || createDefaultFractureParams('cracked-monolith');
        const CacheKey = JSON.stringify({ ...Fp, cutawayEnabled: false });
        let Cached = RockFormationQefCache.get(Layer);
        if (!Cached || Cached.key !== CacheKey)
        {
            const Formation = buildFracturedFormation({ ...Fp, cutawayEnabled: false });
            const Baked = bakeFracturedFormationQefMesh(Formation, { resolution: Clamp(Fp.meshResolution || 64, 42, 88) });
            Cached = { key: CacheKey, mesh: Baked.mesh, scale: Formation.params.scale };
            RockFormationQefCache.set(Layer, Cached);
        }

        const M = Cached.mesh;
        if (!M || !M.indices || M.indices.length === 0) continue;

        const Wx0 = Number.isFinite(Layer.worldX) ? Layer.worldX : (B.x + B.width * 0.5);
        const Wz0 = Number.isFinite(Layer.worldZ) ? Layer.worldZ : (B.z + B.depth * 0.5);
        const U = Clamp((Wx0 - B.x) / Math.max(1e-4, Rt.stepX), 0, Rt.nx - 1.001);
        const V = Clamp((Wz0 - B.z) / Math.max(1e-4, Rt.stepZ), 0, Rt.nz - 1.001);
        const Ix = Math.floor(U), Iz = Math.floor(V);
        const BaseTerrY = Rt.heights[Iz * Rt.nx + Ix] - (Number(Layer.embedDepthM) ?? 8.0);

        const ScaleMul = Math.max(12.0, Number(Layer.worldScaleM) || 165.0) / Math.max(0.5, Cached.scale);
        const YawRad = ((Number(Layer.yawDeg) || 0.0) * Math.PI) / 180.0;
        const Cy = Math.cos(YawRad), Sy = Math.sin(YawRad);

        const BaseVert = PosList.length / 3;
        const NumV = M.positions.length / 3;

        for (let I = 0; I < NumV; ++I)
        {
            const P3 = I * 3, C4 = I * 4;
            const Lx = M.positions[P3] * ScaleMul;
            const Ly = M.positions[P3 + 1] * ScaleMul;
            const Lz = M.positions[P3 + 2] * ScaleMul;

            const Rx = Lx * Cy + Lz * Sy;
            const Rz = -Lx * Sy + Lz * Cy;
            PosList.push(Wx0 + Rx, BaseTerrY + Ly, Wz0 + Rz);

            const Nx = M.normals[P3], Ny = M.normals[P3 + 1], Nz = M.normals[P3 + 2];
            NormList.push(Nx * Cy + Nz * Sy, Ny, -Nx * Sy + Nz * Cy);

            const Ao = M.colors ? M.colors[C4] : 0.85;
            // Convert sRGB-like rock albedo into TerrainOceanViewport's calibrated linear dark-studio space
            const CR = Math.pow(Clamp(M.albedos[P3], 0.02, 1.0), 1.8) * (0.35 + 0.65 * Ao) * 0.68;
            const CG = Math.pow(Clamp(M.albedos[P3 + 1], 0.02, 1.0), 1.8) * (0.35 + 0.65 * Ao) * 0.68;
            const CB = Math.pow(Clamp(M.albedos[P3 + 2], 0.02, 1.0), 1.8) * (0.35 + 0.65 * Ao) * 0.68;
            ColList.push(CR, CG, CB);

            const SlopeDeg = Math.acos(Clamp(Ny, -1.0, 1.0)) * 57.2957795;
            AuxList.push(1.0, Clamp(SlopeDeg / 90.0, 0.0, 1.0), 0.0, 0.0);
        }

        for (let I = 0; I < M.indices.length; ++I)
        {
            IdxList.push(BaseVert + M.indices[I]);
        }
    }
}

/**
 * Calibrated linear-space dark-studio geological lithology palette (rich, grounded, non-blinding!).
 */
/*==========================================================================================================================================
                                        TURBO FALSE-COLOR RAMP (data-map lens)
==========================================================================================================================================*/
export function TurboRampJS(T, Channel)
{
    const X = Clamp(T, 0, 1);
    // Compact turbo-like ramp: blue → cyan → green → yellow → red.
    const Stops = Channel === 0
        ? [[0, 0.05], [0.35, 0.08], [0.7, 0.58], [1, 0.62]]
        : Channel === 1
            ? [[0, 0.20], [0.35, 0.42], [0.7, 0.42], [1, 0.14]]
            : [[0, 0.42], [0.35, 0.28], [0.7, 0.10], [1, 0.09]];
    for (let S = 0; S < Stops.length - 1; ++S)
    {
        if (X >= Stops[S][0] && X <= Stops[S + 1][0])
        {
            const K = (X - Stops[S][0]) / Math.max(1e-9, Stops[S + 1][0] - Stops[S][0]);
            return Mix(Stops[S][1], Stops[S + 1][1], K);
        }
    }
    return Stops[Stops.length - 1][1];
}

export function ComputeFlatLithologyColor(
    HeightM, SeaLevelM, SlopeDeg, RiverWeight, Sdf2D, SlabBottom,
    BiomeId = 'default', Curvature = 0.0, WorldX = 0.0, WorldZ = 0.0, MaxRelH = 260.0
)
{
    const RelH = HeightM - SeaLevelM;
    if (HeightM <= SlabBottom + 0.4) return [0.065, 0.070, 0.078];

    const NormH = Clamp(RelH / Math.max(45.0, MaxRelH), 0.0, 1.0);
    // Subtle cavity/ridge curvature shading: darkens concave crevices/gullies, highlights convex arêtes/crests
    const CavAO = Clamp(1.0 - Curvature * 0.42, 0.72, 1.24);
    const RidgeHi = Smoothstep(-0.02, -0.22, Curvature);
    const Crevice = Smoothstep(0.02, 0.24, Curvature);

    // Clear turquoise river / valley stream / canyon water channel
    if (RiverWeight > 0.14)
    {
        const T = Clamp((RiverWeight - 0.14) / 0.65, 0.0, 1.0);
        return [Mix(0.11, 0.042, T), Mix(0.16, 0.175, T), Mix(0.15, 0.225, T)];
    }

    let R = 0.16, G = 0.16, B = 0.14;

    if (BiomeId === 'desert_dune')
    {
        // Sahara / Namib Golden Sand: pale reg interdune flats -> warm sunlit amber stoss -> rich burnt-apricot slipfaces
        const SlipT = Smoothstep(20.0, 36.0, SlopeDeg);
        const CrestT = Smoothstep(0.35, 0.92, NormH);
        R = Mix(0.28, 0.56, CrestT);
        G = Mix(0.22, 0.37, CrestT);
        B = Mix(0.14, 0.17, CrestT);
        // Shadowed warm burnt-ochre on steep 34° slipfaces + bright golden crest edge
        R = Mix(R, 0.44, SlipT * 0.65) + RidgeHi * 0.07;
        G = Mix(G, 0.24, SlipT * 0.65) + RidgeHi * 0.045;
        B = Mix(B, 0.10, SlipT * 0.65) + RidgeHi * 0.015;
    }
    else if (BiomeId === 'grand_canyon')
    {
        // Grand Canyon Geological Strata: dark Vishnu inner gorge -> vermilion Supai -> cream Coconino cliff -> terracotta rim
        const Band = Math.sin(RelH * 0.17 + Math.sin(WorldX * 0.004 + WorldZ * 0.003) * 0.8) * 0.5 + 0.5;
        const Band2 = Math.sin(RelH * 0.38) * 0.5 + 0.5;
        if (NormH < 0.22)
        {
            const T = NormH / 0.22;
            R = Mix(0.12, 0.26, T); G = Mix(0.095, 0.14, T); B = Mix(0.09, 0.10, T);
        }
        else if (NormH < 0.78)
        {
            const T = (NormH - 0.22) / 0.56;
            const BaseR = Mix(0.34, 0.44, Band) * (0.85 + 0.22 * Band2);
            const BaseG = Mix(0.14, 0.23, Band) * (0.82 + 0.25 * Band2);
            const BaseB = Mix(0.085, 0.14, Band) * (0.85 + 0.20 * Band2);
            // Pale Coconino sandstone band around upper-mid canyon wall
            const CreamBand = Math.exp(-Math.pow((T - 0.68) / 0.13, 2.0));
            R = Mix(BaseR, 0.52, CreamBand * 0.72);
            G = Mix(BaseG, 0.40, CreamBand * 0.72);
            B = Mix(BaseB, 0.27, CreamBand * 0.72);
        }
        else
        {
            // Arid Kaibab rim plateau with dusty sagebrush patches
            const T = Smoothstep(0.78, 0.96, NormH);
            const FlatT = 1.0 - Smoothstep(14.0, 32.0, SlopeDeg);
            R = Mix(0.38, 0.24, T * FlatT);
            G = Mix(0.22, 0.23, T * FlatT);
            B = Mix(0.14, 0.15, T * FlatT);
        }
        const CliffT = Smoothstep(32.0, 56.0, SlopeDeg);
        R = Mix(R, R * 0.86 + 0.05, CliffT);
        G = Mix(G, G * 0.78, CliffT);
        B = Mix(B, B * 0.76, CliffT);
    }
    else if (BiomeId === 'red_badlands')
    {
        // Painted Hills / South Dakota Badlands: crisp striated horizontal claystone bands (terracotta, ochre, buff ivory, dusty rose)
        const S1 = Math.sin(RelH * 0.24) * 0.5 + 0.5;
        const S2 = Math.sin(RelH * 0.52 + 1.3) * 0.5 + 0.5;
        // Dry braided alluvial wash floor at low NormH
        const WashT = 1.0 - Smoothstep(0.06, 0.18, NormH);
        // Alternating terracotta-red, burnt-ochre, and pale buff bentonite bands
        let BandR = Mix(0.38, 0.52, S1);
        let BandG = Mix(0.14, 0.34, S1);
        let BandB = Mix(0.09, 0.22, S1);
        const IvoryStripe = Smoothstep(0.76, 0.94, S2);
        BandR = Mix(BandR, 0.50, IvoryStripe * 0.62);
        BandG = Mix(BandG, 0.43, IvoryStripe * 0.62);
        BandB = Mix(BandB, 0.33, IvoryStripe * 0.62);
        // Dark ironstone rill crevices
        R = Mix(BandR, 0.28, WashT) * (1.0 - Crevice * 0.18);
        G = Mix(BandG, 0.23, WashT) * (1.0 - Crevice * 0.18);
        B = Mix(BandB, 0.17, WashT) * (1.0 - Crevice * 0.18);
    }
    else if (BiomeId === 'lush_grassland')
    {
        // Verdant Meadow & Prairie Steppe: deep emerald swales -> vibrant sunlit spring-green plains -> warm golden hilltop grass
        const SwaleT = Smoothstep(0.0, 0.45, NormH);
        const CrownT = Smoothstep(0.55, 0.95, NormH);
        R = Mix(0.068, 0.145, SwaleT);
        G = Mix(0.175, 0.265, SwaleT);
        B = Mix(0.062, 0.088, SwaleT);
        R = Mix(R, 0.225, CrownT * 0.65);
        G = Mix(G, 0.275, CrownT * 0.65);
        B = Mix(B, 0.105, CrownT * 0.65);
        const BankT = Smoothstep(20.0, 38.0, SlopeDeg);
        R = Mix(R, 0.21, BankT * 0.55); G = Mix(G, 0.18, BankT * 0.55); B = Mix(B, 0.12, BankT * 0.55);
    }
    else if (BiomeId === 'rolling_hills')
    {
        // Tuscan / Scottish Pastoral Hills: rich wooded valley hollows -> sunlit olive-emerald hillsides -> golden-ochre hill brows
        const T1 = Smoothstep(0.05, 0.58, NormH);
        const T2 = Smoothstep(0.58, 0.96, NormH);
        R = Mix(0.062, 0.135, T1);
        G = Mix(0.142, 0.225, T1);
        B = Mix(0.058, 0.082, T1);
        R = Mix(R, 0.255, T2 * 0.72);
        G = Mix(G, 0.250, T2 * 0.72);
        B = Mix(B, 0.118, T2 * 0.72);
        const OutcropT = Smoothstep(24.0, 44.0, SlopeDeg);
        R = Mix(R, 0.20, OutcropT * 0.60); G = Mix(G, 0.19, OutcropT * 0.60); B = Mix(B, 0.16, OutcropT * 0.60);
    }
    else if (BiomeId === 'granite_crags')
    {
        // Granite Tors & Alpine Scree: cool weathered charcoal/slate bedrock, pale sunlit quartz fracture edges & mossy joints
        const RockT = Smoothstep(0.10, 0.88, NormH);
        const SteepT = Smoothstep(20.0, 46.0, SlopeDeg);
        R = Mix(0.125, 0.235, RockT);
        G = Mix(0.132, 0.232, RockT);
        B = Mix(0.128, 0.242, RockT);
        // Moss/lichen in sheltered flat pockets; crisp pale granite on steep cleaved faces & ridge edges
        const MossT = (1.0 - SteepT) * (1.0 - Smoothstep(0.30, 0.75, NormH)) * 0.45;
        R = Mix(R, 0.105, MossT); G = Mix(G, 0.145, MossT); B = Mix(B, 0.088, MossT);
        R = Mix(R, 0.295, SteepT * 0.45) + RidgeHi * 0.08;
        G = Mix(G, 0.292, SteepT * 0.45) + RidgeHi * 0.08;
        B = Mix(B, 0.305, SteepT * 0.45) + RidgeHi * 0.085;
    }
    else if (BiomeId === 'impact_crater')
    {
        // Volcanic Basalt & Planetary Impact Breccia: dark basalt floor -> ochre-grey slumped walls -> pale bright rim & ejecta rays
        const FloorT = 1.0 - Smoothstep(0.18, 0.44, NormH);
        const RimT = Smoothstep(0.62, 0.94, NormH);
        const SteepT = Smoothstep(24.0, 48.0, SlopeDeg);
        R = Mix(0.175, 0.115, FloorT);
        G = Mix(0.165, 0.112, FloorT);
        B = Mix(0.155, 0.118, FloorT);
        // Bright overturned rim collar & ash rays
        R = Mix(R, 0.34, RimT * 0.78);
        G = Mix(G, 0.31, RimT * 0.78);
        B = Mix(B, 0.27, RimT * 0.78);
        // Exposed dark fractured scarp rock along slumped inner crater walls
        R = Mix(R, 0.135, SteepT * 0.55);
        G = Mix(G, 0.128, SteepT * 0.55);
        B = Mix(B, 0.122, SteepT * 0.55);
    }
    else if (BiomeId === 'coastal_cliff')
    {
        // Coastal Basalt & Sandstone Escarpment: wet shore/talus -> dark stratified cliff face -> emerald cliff-top plateau
        const SteepT = Smoothstep(24.0, 44.0, SlopeDeg);
        const Band = Math.sin(RelH * 0.22) * 0.5 + 0.5;
        if (RelH < 10.0 && SlopeDeg < 26.0)
        {
            const T = Smoothstep(-2.0, 10.0, RelH);
            R = Mix(0.10, 0.26, T); G = Mix(0.15, 0.23, T); B = Mix(0.15, 0.17, T);
        }
        else
        {
            // Grassy green highland plateau on top of cliff
            const TopT = Smoothstep(0.55, 0.88, NormH);
            R = Mix(0.14, 0.115, TopT); G = Mix(0.16, 0.205, TopT); B = Mix(0.11, 0.088, TopT);
            // Stratified dark slate & warm ochre cliff rock on vertical cliff risers
            const CliffR = Mix(0.125, 0.255, Band);
            const CliffG = Mix(0.118, 0.205, Band);
            const CliffB = Mix(0.115, 0.165, Band);
            R = Mix(R, CliffR, SteepT); G = Mix(G, CliffG, SteepT); B = Mix(B, CliffB, SteepT);
        }
    }
    else if (BiomeId === 'glacial_valley')
    {
        // Emerald Glacial Valley: lush valley meadow -> dark alpine pine walls -> rugged grey granite rim -> snow caps
        const T1 = Smoothstep(0.04, 0.35, NormH);
        const T2 = Smoothstep(0.35, 0.72, NormH);
        const SnowT = Smoothstep(0.76, 0.94, NormH) * (1.0 - Smoothstep(38.0, 58.0, SlopeDeg));
        R = Mix(0.085, 0.075, T1); G = Mix(0.225, 0.155, T1); B = Mix(0.078, 0.078, T1);
        R = Mix(R, 0.19, T2); G = Mix(G, 0.185, T2); B = Mix(B, 0.18, T2);
        const SteepT = Smoothstep(26.0, 48.0, SlopeDeg);
        R = Mix(R, 0.155, SteepT * 0.72); G = Mix(G, 0.152, SteepT * 0.72); B = Mix(B, 0.155, SteepT * 0.72);
        R = Mix(R, 0.56, SnowT); G = Mix(G, 0.59, SnowT); B = Mix(B, 0.64, SnowT);
    }
    else if (BiomeId === 'alpine_mountain' || BiomeId === 'alpine_peak' || BiomeId === 'alpine_ridge')
    {
        // Himalayan / Matterhorn Alpine: deep pine foothills -> subalpine tundra -> dark granite arêtes -> crisp glaciated snow!
        const SteepT = Smoothstep(28.0, 50.0, SlopeDeg);
        const MidT = Smoothstep(0.12, 0.52, NormH);
        const HighT = Smoothstep(0.50, 0.80, NormH);
        R = Mix(0.075, 0.155, MidT); G = Mix(0.135, 0.165, MidT); B = Mix(0.072, 0.115, MidT);
        R = Mix(R, 0.215, HighT); G = Mix(G, 0.212, HighT); B = Mix(B, 0.218, HighT);
        // Dark vertical granite/slate cliff faces on steep arête headwalls
        const RockR = BiomeId === 'alpine_ridge' ? 0.155 : 0.135;
        const RockG = BiomeId === 'alpine_ridge' ? 0.152 : 0.138;
        const RockB = BiomeId === 'alpine_ridge' ? 0.162 : 0.148;
        R = Mix(R, RockR, SteepT); G = Mix(G, RockG, SteepT); B = Mix(B, RockB, SteepT);
        // Crisp glaciated snowline (clings to upper ridges, gentler ledges & snow-flute couloirs!)
        const SnowElev = BiomeId === 'alpine_ridge' ? 0.66 : 0.56;
        const SnowSlopeHold = 1.0 - Smoothstep(38.0, 60.0, SlopeDeg - Crevice * 14.0);
        const SnowT = Smoothstep(SnowElev, SnowElev + 0.22, NormH) * SnowSlopeHold;
        R = Mix(R, 0.58, SnowT); G = Mix(G, 0.61, SnowT); B = Mix(B, 0.67, SnowT);
    }
    else
    {
        // Default grounded dark-studio elevation palette
        if (RelH < 4.5 && SlopeDeg < 25.0)
        {
            const BeachT = Smoothstep(-3.0, 4.5, RelH);
            return [Mix(0.09, 0.24, BeachT), Mix(0.13, 0.21, BeachT), Mix(0.13, 0.15, BeachT)];
        }
        if (RelH < 58.0)
        {
            const T = Smoothstep(4.5, 58.0, RelH);
            R = Mix(0.085, 0.125, T); G = Mix(0.145, 0.158, T); B = Mix(0.078, 0.088, T);
        }
        else if (RelH < 145.0)
        {
            const T = Smoothstep(58.0, 145.0, RelH);
            R = Mix(0.125, 0.195, T); G = Mix(0.158, 0.168, T); B = Mix(0.088, 0.122, T);
        }
        else if (RelH < 215.0)
        {
            const T = Smoothstep(145.0, 215.0, RelH);
            R = Mix(0.195, 0.245, T); G = Mix(0.168, 0.228, T); B = Mix(0.122, 0.212, T);
        }
        else
        {
            const T = Smoothstep(215.0, 275.0, RelH);
            R = Mix(0.245, 0.44, T); G = Mix(0.228, 0.45, T); B = Mix(0.212, 0.47, T);
        }
        const CliffT = Smoothstep(26.0, 45.0, SlopeDeg);
        const RockR = Sdf2D > -18.0 ? 0.135 : 0.168;
        const RockG = Sdf2D > -18.0 ? 0.125 : 0.148;
        const RockB = Sdf2D > -18.0 ? 0.118 : 0.132;
        R = Mix(R, RockR, CliffT); G = Mix(G, RockG, CliffT); B = Mix(B, RockB, CliffT);
    }

    return [Clamp(R * CavAO, 0.02, 0.88), Clamp(G * CavAO, 0.02, 0.88), Clamp(B * CavAO, 0.02, 0.92)];
}

function Append3DSplineTubeMeshes(Region, PosList, NormList, ColList, AuxList, IdxList)
{
    for (const Layer of Region.stack)
    {
        if (!Layer.enabled || Layer.type !== 'spline' || Layer.splineMode !== 'arch3d') continue;
        if (!Layer.points || Layer.points.length < 2) continue;

        const Poly = SampleCatmullRomPolyline(Layer.points, 10);
        if (Poly.length < 2) continue;

        const HalfW = Math.max(6.0, (Number(Layer.width) || 68.0) * 0.5);
        const HalfH = Math.max(4.0, (Number(Layer.amount) || 26.0) * 0.5);
        const Sides = 12;
        const Rings = Poly.length;
        const BaseV = PosList.length / 3;

        for (let I = 0; I < Rings; ++I)
        {
            const Cur = Poly[I];
            const Prev = Poly[Math.max(0, I - 1)];
            const Next = Poly[Math.min(Rings - 1, I + 1)];
            let Tx = Next[0] - Prev[0];
            let Ty = (Next[2] ?? 40) - (Prev[2] ?? 40);
            let Tz = Next[1] - Prev[1];
            const Tl = Math.hypot(Tx, Ty, Tz) || 1.0;
            Tx /= Tl; Ty /= Tl; Tz /= Tl;

            // Horizontal side vector = normalize(cross(WorldUp, Tangent))
            let Sx = Tz, Sy = 0.0, Sz = -Tx;
            const Sl = Math.hypot(Sx, Sz) || 1.0;
            Sx /= Sl; Sz /= Sl;

            // Local binormal up = cross(Tangent, Side)
            const Ux = Ty * Sz - Tz * Sy;
            const Uy = Tz * Sx - Tx * Sz;
            const Uz = Tx * Sy - Ty * Sx;

            const Taper = 0.72 + 0.28 * Math.sin((I / Math.max(1, Rings - 1)) * Math.PI);
            const Rx = HalfW * Taper;
            const Ry = HalfH * Taper;
            const Cy = Cur[2] ?? 45.0;

            for (let S = 0; S <= Sides; ++S)
            {
                const Ang = (S / Sides) * Math.PI * 2.0;
                const Ca = Math.cos(Ang), Sa = Math.sin(Ang);
                // Flat-topped bridge deck feel: slightly flatten top of arch rock
                const DeckSa = Sa > 0 ? Math.pow(Sa, 0.72) : Sa;
                const Px = Cur[0] + Sx * Ca * Rx + Ux * DeckSa * Ry;
                const Py = Cy     + Sy * Ca * Rx + Uy * DeckSa * Ry;
                const Pz = Cur[1] + Sz * Ca * Rx + Uz * DeckSa * Ry;

                let Nx = Sx * (Ca / Rx) + Ux * (Sa / Ry);
                let Ny = Sy * (Ca / Rx) + Uy * (Sa / Ry);
                let Nz = Sz * (Ca / Rx) + Uz * (Sa / Ry);
                const Nl = Math.hypot(Nx, Ny, Nz) || 1.0;
                Nx /= Nl; Ny /= Nl; Nz /= Nl;

                PosList.push(Px, Py, Pz);
                NormList.push(Nx, Ny, Nz);
                const TopTint = Clamp(Ny * 0.5 + 0.5, 0.0, 1.0);
                ColList.push(Mix(0.13, 0.18, TopTint), Mix(0.12, 0.17, TopTint), Mix(0.11, 0.14, TopTint));
                AuxList.push(1.0, Math.acos(Clamp(Ny, -1, 1)) / (Math.PI * 0.5), 0.0, 0.0);
            }
        }

        const Stride = Sides + 1;
        for (let I = 0; I < Rings - 1; ++I)
        {
            for (let S = 0; S < Sides; ++S)
            {
                const A = BaseV + I * Stride + S;
                const B = A + Stride;
                IdxList.push(A, B, B + 1, A, B + 1, A + 1);
            }
        }
    }
}

/*==========================================================================================================================================
             TRUE 3D VOLUMETRIC SDF DUAL-SURFACE-NETS EXTRACTOR (CAVES · SMOOTH OVERHANGS · MOUNTAIN TUNNEL BORES)
==========================================================================================================================================*/
function SdfSmoothMinPoly(A, B, K)
{
    if (K <= 1e-4) return Math.min(A, B);
    const H = Clamp(0.5 + (0.5 * (B - A)) / K, 0.0, 1.0);
    return Mix(B, A, H) - K * H * (1.0 - H);
}

function SdfSmoothMaxPoly(A, B, K)
{
    return -SdfSmoothMinPoly(-A, -B, K);
}

function CapsuleSdf3D(Px, Py, Pz, Ax, Ay, Az, Bx, By, Bz, Radius)
{
    const Bax = Bx - Ax, Bay = By - Ay, Baz = Bz - Az;
    const Pax = Px - Ax, Pay = Py - Ay, Paz = Pz - Az;
    const BaDot = Bax * Bax + Bay * Bay + Baz * Baz;
    const T = BaDot > 1e-6 ? Clamp((Pax * Bax + Pay * Bay + Paz * Baz) / BaDot, 0.0, 1.0) : 0.0;
    const Dx = Pax - Bax * T, Dy = Pay - Bay * T, Dz = Paz - Baz * T;
    return Math.hypot(Dx, Dy, Dz) - Radius;
}

/**
 * Arched flat-floor 3D tunnel bore SDF along segment A -> B:
 * flat highway/rail floor at `y = centerY - archH * 0.45`, arched ceiling up to `centerY + archH`.
 */
function TunnelSegSdf3D(Px, Py, Pz, Ax, Ay, Az, Bx, By, Bz, HalfWidth, ArchHeight)
{
    const Bax = Bx - Ax, Bay = By - Ay, Baz = Bz - Az;
    const Pax = Px - Ax, Pay = Py - Ay, Paz = Pz - Az;
    const BaDot = Bax * Bax + Bay * Bay + Baz * Baz;
    const T = BaDot > 1e-6 ? Clamp((Pax * Bax + Pay * Bay + Paz * Baz) / BaDot, 0.0, 1.0) : 0.0;
    const Cx = Ax + Bax * T, Cy = Ay + Bay * T, Cz = Az + Baz * T;
    const HorizDist = Math.hypot(Px - Cx, Pz - Cz);
    const RelY = Py - Cy;
    // Semi-elliptical arch cross-section combined with flat floor plane `FloorY = -ArchHeight * 0.38`
    const NormX = HorizDist / Math.max(2.0, HalfWidth);
    const NormY = Math.max(0.0, RelY) / Math.max(2.0, ArchHeight);
    const ArchD = (Math.hypot(NormX, NormY) - 1.0) * Math.min(HalfWidth, ArchHeight);
    const SideD = HorizDist - HalfWidth;
    const FloorD = (-ArchHeight * 0.38) - RelY;
    const RoofOrWall = RelY >= 0.0 ? ArchD : SideD;
    return Math.max(RoofOrWall, FloorD);
}

function BuildVolumetric3DBricks(Region, Rt)
{
    const Ops = Region.sdf3DOps || [];
    const TunnelLayers = (Region.stack || []).filter(
        L => L && L.enabled !== false && L.type === 'spline' && L.splineMode === 'tunnel' && L.points && L.points.length >= 2
    );
    const Landform3DEntries = CollectLandformVolumetric3DEntries(Region, Rt);
    if (Ops.length === 0 && TunnelLayers.length === 0 && Landform3DEntries.length === 0) return [];

    const B = Region.bounds;
    const Nx = Rt.nx, Nz = Rt.nz;
    const StepX = Rt.stepX, StepZ = Rt.stepZ;
    const MarginM = Math.max(StepX, StepZ) * 3.0;

    const PrimBoxes = [];
    for (const Op of Ops)
    {
        const R = (Number(Op.radius) || 24.0) + (Number(Op.blend) || 10.0) + MarginM;
        PrimBoxes.push({
            minX: Math.min(Op.ax, Op.bx) - R, maxX: Math.max(Op.ax, Op.bx) + R,
            minY: Math.min(Op.ay, Op.by) - R, maxY: Math.max(Op.ay, Op.by) + R,
            minZ: Math.min(Op.az, Op.bz) - R, maxZ: Math.max(Op.az, Op.bz) + R,
            ops: [Op], tunnelSegs: [], landform3D: []
        });
    }

    for (const Lyr of TunnelLayers)
    {
        const Poly = SampleCatmullRomPolyline(Lyr.points, 8);
        const HalfW = Math.max(6.0, (Number(Lyr.width) || 44.0) * 0.5);
        const ArchH = Math.max(6.0, Number(Lyr.amount) || 22.0);
        const Blend = Math.max(3.0, (Number(Lyr.bankSmooth) ?? 0.35) * 16.0);
        const Segs = [];
        let MinX = 1e9, MinY = 1e9, MinZ = 1e9, MaxX = -1e9, MaxY = -1e9, MaxZ = -1e9;
        for (let I = 0; I < Poly.length - 1; ++I)
        {
            const P0 = Poly[I], P1 = Poly[I + 1];
            const Y0 = Number.isFinite(P0[2]) ? P0[2] : 25.0;
            const Y1 = Number.isFinite(P1[2]) ? P1[2] : 25.0;
            Segs.push({ ax: P0[0], ay: Y0, az: P0[1], bx: P1[0], by: Y1, bz: P1[1], halfW: HalfW, archH: ArchH, blend: Blend });
            MinX = Math.min(MinX, P0[0], P1[0]); MaxX = Math.max(MaxX, P0[0], P1[0]);
            MinY = Math.min(MinY, Y0, Y1);       MaxY = Math.max(MaxY, Y0, Y1);
            MinZ = Math.min(MinZ, P0[1], P1[1]); MaxZ = Math.max(MaxZ, P0[1], P1[1]);
        }
        const PadXZ = HalfW + Blend + MarginM;
        const PadY = ArchH + Blend + MarginM;
        PrimBoxes.push({
            minX: MinX - PadXZ, maxX: MaxX + PadXZ,
            minY: MinY - PadY,  maxY: MaxY + PadY,
            minZ: MinZ - PadXZ, maxZ: MaxZ + PadXZ,
            ops: [], tunnelSegs: Segs, landform3D: []
        });
    }

    for (const Lf of Landform3DEntries)
    {
        PrimBoxes.push({
            minX: Lf.minX, maxX: Lf.maxX,
            minY: Lf.minY, maxY: Lf.maxY,
            minZ: Lf.minZ, maxZ: Lf.maxZ,
            ops: [], tunnelSegs: [], landform3D: [Lf]
        });
    }

    // Merge overlapping AABB clusters so neighboring cave/overhang/tunnel/landform volumes share one watertight Dual-Surface-Nets brick!
    let Merged = true;
    while (Merged && PrimBoxes.length > 1)
    {
        Merged = false;
        for (let I = 0; I < PrimBoxes.length && !Merged; ++I)
        {
            for (let J = I + 1; J < PrimBoxes.length; ++J)
            {
                const A = PrimBoxes[I], C = PrimBoxes[J];
                const Disjoint = A.maxX < C.minX || A.minX > C.maxX || A.maxZ < C.minZ || A.minZ > C.maxZ;
                if (!Disjoint)
                {
                    A.minX = Math.min(A.minX, C.minX); A.maxX = Math.max(A.maxX, C.maxX);
                    A.minY = Math.min(A.minY, C.minY); A.maxY = Math.max(A.maxY, C.maxY);
                    A.minZ = Math.min(A.minZ, C.minZ); A.maxZ = Math.max(A.maxZ, C.maxZ);
                    A.ops.push(...C.ops);
                    A.tunnelSegs.push(...C.tunnelSegs);
                    A.landform3D.push(...C.landform3D);
                    PrimBoxes.splice(J, 1);
                    Merged = true;
                    break;
                }
            }
        }
    }

    const OutBricks = [];
    for (const Box of PrimBoxes)
    {
        const Gx0 = Clamp(Math.floor((Box.minX - B.x) / StepX), 1, Nx - 3);
        const Gx1 = Clamp(Math.ceil((Box.maxX - B.x) / StepX), Gx0 + 2, Nx - 2);
        const Gz0 = Clamp(Math.floor((Box.minZ - B.z) / StepZ), 1, Nz - 3);
        const Gz1 = Clamp(Math.ceil((Box.maxZ - B.z) / StepZ), Gz0 + 2, Nz - 2);

        // Scan surface heights inside [Gx0..Gx1, Gz0..Gz1] to expand vertical bounds cleanly
        let SurfMinY = 1e9, SurfMaxY = -1e9, HasActiveLand = false;
        for (let Z = Gz0; Z <= Gz1; ++Z)
        {
            for (let X = Gx0; X <= Gx1; ++X)
            {
                const Idx = Z * Nx + X;
                if (Rt.sdf2D[Idx] <= Math.max(StepX, StepZ) * 1.55) HasActiveLand = true;
                const H = Rt.heights[Idx];
                if (H < SurfMinY) SurfMinY = H;
                if (H > SurfMaxY) SurfMaxY = H;
            }
        }
        if (!HasActiveLand) continue;

        OutBricks.push({
            gx0: Gx0, gx1: Gx1, gz0: Gz0, gz1: Gz1,
            wx0: B.x + Gx0 * StepX, wx1: B.x + Gx1 * StepX,
            wz0: B.z + Gz0 * StepZ, wz1: B.z + Gz1 * StepZ,
            wy0: Math.max(Rt.slabBottom - 2.0, Math.min(SurfMinY, Box.minY) - StepX * 2.0),
            wy1: Math.max(SurfMaxY, Box.maxY) + StepX * 2.0,
            ops: Box.ops,
            tunnelSegs: Box.tunnelSegs,
            landform3D: Box.landform3D
        });
    }
    return OutBricks;
}

/**
 * Pure-SDF 3D Volumetric Brick Texture Builder (Zero Triangle Meshes)
 * Builds a single WebGL2-ready R16F 3D SDF lattice for caves, tunnels, sandstone arches,
 * sea caves, and slot-canyon overhangs so the Pure-SDF raymarcher evaluates them natively.
 */
export function BuildVolumetric3DSdfVolume(Region, Rt)
{
    if (!Region || !Rt || !Rt.hasLand) return null;
    const Bricks = BuildVolumetric3DBricks(Region, Rt);
    if (!Bricks || Bricks.length === 0) return null;

    const B = Region.bounds;
    const Nx = Rt.nx, Nz = Rt.nz;
    const StepX = Rt.stepX, StepZ = Rt.stepZ;
    const SlabBottom = Rt.slabBottom;
    const SkirtMaxD = Math.max(StepX, StepZ) * 1.55;

    let Wx0 = 1e9, Wy0 = 1e9, Wz0 = 1e9;
    let Wx1 = -1e9, Wy1 = -1e9, Wz1 = -1e9;
    const AllOps = [], AllTunnels = [], AllLandforms = [];
    for (const Brk of Bricks)
    {
        Wx0 = Math.min(Wx0, Brk.wx0); Wx1 = Math.max(Wx1, Brk.wx1);
        Wy0 = Math.min(Wy0, Brk.wy0); Wy1 = Math.max(Wy1, Brk.wy1);
        Wz0 = Math.min(Wz0, Brk.wz0); Wz1 = Math.max(Wz1, Brk.wz1);
        if (Brk.ops) AllOps.push(...Brk.ops);
        if (Brk.tunnelSegs) AllTunnels.push(...Brk.tunnelSegs);
        if (Brk.landform3D) AllLandforms.push(...Brk.landform3D);
    }

    const SpanX = Math.max(4.0, Wx1 - Wx0);
    const SpanY = Math.max(8.0, Wy1 - Wy0);
    const SpanZ = Math.max(4.0, Wz1 - Wz0);
    const Pitch = Math.max(3.0, Math.min(StepX, StepZ) * 0.65);
    const Sx = Clamp(Math.round(SpanX / Pitch) + 1, 16, 72);
    const Sy = Clamp(Math.round(SpanY / Pitch) + 1, 12, 44);
    const Sz = Clamp(Math.round(SpanZ / Pitch) + 1, 16, 72);

    const SampleBilinear = (Arr, Wx, Wz) =>
    {
        const U = Clamp((Wx - B.x) / StepX, 0.0, Nx - 1.0001);
        const V = Clamp((Wz - B.z) / StepZ, 0.0, Nz - 1.0001);
        const X0 = Math.floor(U), Z0 = Math.floor(V);
        const Tx = U - X0, Tz = V - Z0;
        const I00 = Z0 * Nx + X0;
        return Mix(
            Mix(Arr[I00], Arr[I00 + 1], Tx),
            Mix(Arr[I00 + Nx], Arr[I00 + Nx + 1], Tx),
            Tz
        );
    };

    const EdgeCollarM = Math.max(StepX, StepZ) * 1.8;
    const Dx = SpanX / (Sx - 1), Dy = SpanY / (Sy - 1), Dz = SpanZ / (Sz - 1);
    const Field = new Float32Array(Sx * Sy * Sz);
    const SXY = Sx * Sy;

    for (let Z = 0; Z < Sz; ++Z)
    {
        const Pz = Wz0 + Z * Dz;
        for (let Y = 0; Y < Sy; ++Y)
        {
            const Py = Wy0 + Y * Dy;
            const Row = Z * SXY + Y * Sx;
            for (let X = 0; X < Sx; ++X)
            {
                const Px = Wx0 + X * Dx;
                const H = SampleBilinear(Rt.heights, Px, Pz);
                const D2 = SampleBilinear(Rt.sdf2D, Px, Pz);
                let D = Math.max(Py - H, (SlabBottom + 0.35) - Py, D2 - SkirtMaxD);
                const EdgeDist = Math.min(Px - Wx0, Wx1 - Px, Pz - Wz0, Wz1 - Pz);
                const CollarW = Smoothstep(0.0, EdgeCollarM, EdgeDist);
                if (CollarW > 1e-4)
                {
                    const BaseD = D;
                    for (let I = 0; I < AllOps.length; ++I)
                    {
                        const Op = AllOps[I];
                        const CapD = CapsuleSdf3D(Px, Py, Pz, Op.ax, Op.ay, Op.az, Op.bx, Op.by, Op.bz, Op.radius);
                        const K = Math.max(1.5, Op.blend || 8.0);
                        D = Op.op === 'cave' ? SdfSmoothMaxPoly(D, -CapD, K) : SdfSmoothMinPoly(D, CapD, K);
                    }
                    for (let I = 0; I < AllTunnels.length; ++I)
                    {
                        const Seg = AllTunnels[I];
                        const TunD = TunnelSegSdf3D(Px, Py, Pz, Seg.ax, Seg.ay, Seg.az, Seg.bx, Seg.by, Seg.bz, Seg.halfW, Seg.archH);
                        D = SdfSmoothMaxPoly(D, -TunD, Seg.blend);
                    }
                    for (let I = 0; I < AllLandforms.length; ++I)
                    {
                        const Entry = AllLandforms[I];
                        const CavD = EvalLandformVolumetricCavitySdf3D(Entry, Px, Py, Pz);
                        if (CavD < 1e4) D = SdfSmoothMaxPoly(D, -CavD, Entry.blend);
                    }
                    D = Math.max(D, (SlabBottom + 0.35) - Py);
                    D = Mix(BaseD, D, CollarW);
                }
                Field[Row + X] = D;
            }
        }
    }

    return {
        min: [Wx0, Wy0, Wz0],
        max: [Wx1, Wy1, Wz1],
        nx: Sx,
        ny: Sy,
        nz: Sz,
        data: Field
    };
}

function AppendVolumetric3DBricksMesh(World, Region, Rt, Bricks, PosList, NormList, ColList, AuxList, IdxList)
{
    const B = Region.bounds;
    const Nx = Rt.nx, Nz = Rt.nz;
    const StepX = Rt.stepX, StepZ = Rt.stepZ;
    const SlabBottom = Rt.slabBottom;
    const SeaLevel = World.seaLevel ?? 0.0;
    const SkirtMaxD = Math.max(StepX, StepZ) * 1.55;

    const SampleBilinear = (Arr, Wx, Wz) =>
    {
        const U = Clamp((Wx - B.x) / StepX, 0.0, Nx - 1.0001);
        const V = Clamp((Wz - B.z) / StepZ, 0.0, Nz - 1.0001);
        const X0 = Math.floor(U), Z0 = Math.floor(V);
        const Tx = U - X0, Tz = V - Z0;
        const I00 = Z0 * Nx + X0;
        return Mix(
            Mix(Arr[I00], Arr[I00 + 1], Tx),
            Mix(Arr[I00 + Nx], Arr[I00 + Nx + 1], Tx),
            Tz
        );
    };

    for (const Brk of Bricks)
    {
        const SpanX = Brk.wx1 - Brk.wx0;
        const SpanY = Math.max(8.0, Brk.wy1 - Brk.wy0);
        const SpanZ = Brk.wz1 - Brk.wz0;

        // Choose crisp 3D Dual-Surface-Nets voxel pitch (~half terrain grid cell, capped at 56^3 per brick for instant live updates!)
        const TargetPitch = Math.max(2.6, Math.min(StepX, StepZ) * 0.58);
        const VxN = Clamp(Math.round(SpanX / TargetPitch), Brk.gx1 - Brk.gx0, 56);
        const VyN = Clamp(Math.round(SpanY / TargetPitch), 12, 52);
        const VzN = Clamp(Math.round(SpanZ / TargetPitch), Brk.gz1 - Brk.gz0, 56);

        const Dx = SpanX / VxN, Dy = SpanY / VyN, Dz = SpanZ / VzN;
        const EdgeCollarM = Math.max(StepX, StepZ) * 1.8;

        const EvalBrickSdf = (Px, Py, Pz) =>
        {
            const H = SampleBilinear(Rt.heights, Px, Pz);
            const D2 = SampleBilinear(Rt.sdf2D, Px, Pz);
            // Base Thin-Slab SDF: negative inside rock (`SlabBottom < Py < H` and `D2 < SkirtMaxD`)
            let D = Math.max(Py - H, (SlabBottom + 0.35) - Py, D2 - SkirtMaxD);

            // Smoothly attenuate 3D edits near the horizontal brick collar so the perimeter matches `Py - H` seamlessly!
            const EdgeDist = Math.min(Px - Brk.wx0, Brk.wx1 - Px, Pz - Brk.wz0, Brk.wz1 - Pz);
            const CollarW = Smoothstep(0.0, EdgeCollarM, EdgeDist);
            if (CollarW <= 1e-4) return D;

            const BaseD = D;
            for (let I = 0; I < Brk.ops.length; ++I)
            {
                const Op = Brk.ops[I];
                const CapD = CapsuleSdf3D(Px, Py, Pz, Op.ax, Op.ay, Op.az, Op.bx, Op.by, Op.bz, Op.radius);
                const K = Math.max(1.5, Op.blend || 8.0);
                if (Op.op === 'cave')
                {
                    D = SdfSmoothMaxPoly(D, -CapD, K);
                }
                else
                {
                    D = SdfSmoothMinPoly(D, CapD, K);
                }
            }
            for (let I = 0; I < Brk.tunnelSegs.length; ++I)
            {
                const Seg = Brk.tunnelSegs[I];
                const TunD = TunnelSegSdf3D(Px, Py, Pz, Seg.ax, Seg.ay, Seg.az, Seg.bx, Seg.by, Seg.bz, Seg.halfW, Seg.archH);
                D = SdfSmoothMaxPoly(D, -TunD, Seg.blend);
            }
            if (Brk.landform3D && Brk.landform3D.length > 0)
            {
                for (let I = 0; I < Brk.landform3D.length; ++I)
                {
                    const Entry = Brk.landform3D[I];
                    const CavD = EvalLandformVolumetricCavitySdf3D(Entry, Px, Py, Pz);
                    if (CavD < 1e4)
                    {
                        D = SdfSmoothMaxPoly(D, -CavD, Entry.blend);
                    }
                }
            }
            // Keep thin-slab underside floor intact
            D = Math.max(D, (SlabBottom + 0.35) - Py);
            return Mix(BaseD, D, CollarW);
        };

        // Sample SDF on (VxN + 1) x (VyN + 1) x (VzN + 1) lattice corners
        const SX = VxN + 1, SY = VyN + 1, SZ = VzN + 1;
        const SXY = SX * SY;
        const Field = new Float32Array(SX * SY * SZ);
        for (let Z = 0; Z < SZ; ++Z)
        {
            const Pz = Brk.wz0 + Z * Dz;
            for (let Y = 0; Y < SY; ++Y)
            {
                const Py = Brk.wy0 + Y * Dy;
                const Row = Z * SXY + Y * SX;
                for (let X = 0; X < SX; ++X)
                {
                    Field[Row + X] = EvalBrickSdf(Brk.wx0 + X * Dx, Py, Pz);
                }
            }
        }

        // Dual Surface Nets cell vertices (VxN x VyN x VzN)
        const EdgePairs = [
            [0, 1], [2, 3], [4, 5], [6, 7],
            [0, 2], [1, 3], [4, 6], [5, 7],
            [0, 4], [1, 5], [2, 6], [3, 7]
        ];
        const CornerOff = [
            [0, 0, 0], [1, 0, 0], [0, 1, 0], [1, 1, 0],
            [0, 0, 1], [1, 0, 1], [0, 1, 1], [1, 1, 1]
        ];
        const DualVertIdx = new Int32Array(VxN * VyN * VzN);
        DualVertIdx.fill(-1);
        const CornerD = new Float32Array(8);

        for (let Z = 0; Z < VzN; ++Z)
        {
            for (let Y = 0; Y < VyN; ++Y)
            {
                for (let X = 0; X < VxN; ++X)
                {
                    let NegMask = 0;
                    for (let C = 0; C < 8; ++C)
                    {
                        const Off = CornerOff[C];
                        const Val = Field[(Z + Off[2]) * SXY + (Y + Off[1]) * SX + (X + Off[0])];
                        CornerD[C] = Val;
                        if (Val < 0.0) NegMask |= (1 << C);
                    }
                    if (NegMask === 0 || NegMask === 255) continue;

                    let SumX = 0.0, SumY = 0.0, SumZ = 0.0, Crossings = 0;
                    for (let E = 0; E < 12; ++E)
                    {
                        const A = EdgePairs[E][0], BIdx = EdgePairs[E][1];
                        const Da = CornerD[A], Db = CornerD[BIdx];
                        if ((Da < 0.0) === (Db < 0.0)) continue;
                        const T = Da / (Da - Db);
                        const Oa = CornerOff[A], Ob = CornerOff[BIdx];
                        SumX += Oa[0] + (Ob[0] - Oa[0]) * T;
                        SumY += Oa[1] + (Ob[1] - Oa[1]) * T;
                        SumZ += Oa[2] + (Ob[2] - Oa[2]) * T;
                        Crossings++;
                    }
                    if (Crossings === 0) continue;

                    let Wx = Brk.wx0 + (X + SumX / Crossings) * Dx;
                    let Wy = Brk.wy0 + (Y + SumY / Crossings) * Dy;
                    let Wz = Brk.wz0 + (Z + SumZ / Crossings) * Dz;

                    // Snap outer perimeter dual cells onto exact brick border so they seal cleanly against the 2.5D terrain!
                    if (X === 0) Wx = Brk.wx0;
                    else if (X === VxN - 1) Wx = Brk.wx1;
                    if (Z === 0) Wz = Brk.wz0;
                    else if (Z === VzN - 1) Wz = Brk.wz1;
                    if (X === 0 || X === VxN - 1 || Z === 0 || Z === VzN - 1)
                    {
                        Wy = SampleBilinear(Rt.heights, Wx, Wz);
                    }

                    // Skip underside wafer floor cells (already emitted by Thin-Slab underside!)
                    if (Wy <= SlabBottom + 0.65) continue;

                    // Smooth central-difference 3D SDF gradient normal
                    const Eps = Math.max(0.8, TargetPitch * 0.45);
                    const Gx = EvalBrickSdf(Wx + Eps, Wy, Wz) - EvalBrickSdf(Wx - Eps, Wy, Wz);
                    const Gy = EvalBrickSdf(Wx, Wy + Eps, Wz) - EvalBrickSdf(Wx, Wy - Eps, Wz);
                    const Gz = EvalBrickSdf(Wx, Wy, Wz + Eps) - EvalBrickSdf(Wx, Wy, Wz - Eps);
                    const GLen = Math.hypot(Gx, Gy, Gz) || 1.0;
                    const NvX = Gx / GLen, NvY = Gy / GLen, NvZ = Gz / GLen;

                    const SlopeDeg = Math.acos(Clamp(NvY, -1.0, 1.0)) * 57.2957795;
                    const D2 = SampleBilinear(Rt.sdf2D, Wx, Wz);
                    const Wat = SampleBilinear(Rt.waterChannel, Wx, Wz);
                    let [CR, CG, CB] = ComputeFlatLithologyColor(
                        Wy, SeaLevel, Math.min(SlopeDeg, 88.0), Wat, D2, SlabBottom,
                        Rt.dominantBiome || 'default', 0.0, Wx, Wz, Math.max(60.0, Rt.maxHeight - SeaLevel)
                    );
                    // Subterranean cave ceiling / overhang underside rock darkening for crisp depth read!
                    if (NvY < 0.15)
                    {
                        const CaveShade = Clamp((0.15 - NvY) * 0.65, 0.0, 0.55);
                        CR = Mix(CR, 0.095, CaveShade);
                        CG = Mix(CG, 0.088, CaveShade);
                        CB = Mix(CB, 0.082, CaveShade);
                    }

                    const VId = PosList.length / 3;
                    DualVertIdx[(Z * VyN + Y) * VxN + X] = VId;
                    PosList.push(Wx, Wy, Wz);
                    NormList.push(NvX, NvY, NvZ);
                    ColList.push(CR, CG, CB);
                    AuxList.push(SampleBilinear(Rt.falloffMap, Wx, Wz), Clamp(SlopeDeg / 90.0, 0.0, 1.0), 0.0, Wat * 0.35);
                }
            }
        }

        const CellAt = (Cx, Cy, Cz) => DualVertIdx[(Cz * VyN + Cy) * VxN + Cx];
        const EmitQuad = (C00, C10, C11, C01, Flip) =>
        {
            if (C00 < 0 || C10 < 0 || C11 < 0 || C01 < 0) return;
            if (!Flip) IdxList.push(C00, C10, C11, C00, C11, C01);
            else       IdxList.push(C00, C11, C10, C00, C01, C11);
        };

        // Emit quads for sign-changing interior lattice edges (+X, +Y, +Z)
        for (let Z = 0; Z <= VzN; ++Z)
        {
            for (let Y = 0; Y <= VyN; ++Y)
            {
                for (let X = 0; X <= VxN; ++X)
                {
                    const D0 = Field[Z * SXY + Y * SX + X];
                    // +Y edge (X in 1..VxN-1, Z in 1..VzN-1, Y < VyN) -> upward (+Y) when D0 < 0 && D1 >= 0
                    if (Y < VyN && X > 0 && X < VxN && Z > 0 && Z < VzN)
                    {
                        const D1 = Field[Z * SXY + (Y + 1) * SX + X];
                        if ((D0 < 0.0) !== (D1 < 0.0))
                        {
                            EmitQuad(
                                CellAt(X - 1, Y, Z - 1), CellAt(X - 1, Y, Z),
                                CellAt(X, Y, Z),         CellAt(X, Y, Z - 1),
                                !(D0 < 0.0)
                            );
                        }
                    }
                    // +X edge -> +X normal when D0 < 0 && D1 >= 0
                    if (X < VxN && Y > 0 && Y < VyN && Z > 0 && Z < VzN)
                    {
                        const D1 = Field[Z * SXY + Y * SX + (X + 1)];
                        if ((D0 < 0.0) !== (D1 < 0.0))
                        {
                            EmitQuad(
                                CellAt(X, Y - 1, Z - 1), CellAt(X, Y, Z - 1),
                                CellAt(X, Y, Z),         CellAt(X, Y - 1, Z),
                                !(D0 < 0.0)
                            );
                        }
                    }
                    // +Z edge -> +Z normal when D0 < 0 && D1 >= 0
                    if (Z < VzN && X > 0 && X < VxN && Y > 0 && Y < VyN)
                    {
                        const D1 = Field[(Z + 1) * SXY + Y * SX + X];
                        if ((D0 < 0.0) !== (D1 < 0.0))
                        {
                            EmitQuad(
                                CellAt(X - 1, Y - 1, Z), CellAt(X, Y - 1, Z),
                                CellAt(X, Y, Z),         CellAt(X - 1, Y, Z),
                                !(D0 < 0.0)
                            );
                        }
                    }
                }
            }
        }
    }
}

/*==========================================================================================================================================
         SEAMLESS SUB-WORLD BORDER STITCHER + PRIORITY-FLOOD HYDROSTATIC WATER BODIES (LAKES & TRUNK RIVERS)
==========================================================================================================================================*/
/**
 * Smoothly fuses shared world-space borders of adjacent `TerrainRegion` sub-world tiles (`seamLock !== false`)
 * so even after solo 1-by-1 erosion or sculpting on individual sub-worlds, shared seams meet with 0.000 m step!
 */
export function StitchAdjacentRegionBorders(World, TargetRegions = null, BlendWidthM = 68.0)
{
    const Regions = (TargetRegions || World.regions).filter(R => R && R.enabled !== false && R.seamLock !== false);
    for (const R of Regions)
    {
        if (!R.runtime || R.dirty) EvaluateTerrainRegion(World, R);
    }

    const SampleRegionHeightAt = (Reg, Wx, Wz) =>
    {
        const Rt = Reg.runtime;
        const B = Reg.bounds;
        const U = Clamp((Wx - B.x) / Rt.stepX, 0.0, Rt.nx - 1.0001);
        const V = Clamp((Wz - B.z) / Rt.stepZ, 0.0, Rt.nz - 1.0001);
        const X0 = Math.floor(U), Z0 = Math.floor(V);
        const Tx = U - X0, Tz = V - Z0;
        const I00 = Z0 * Rt.nx + X0;
        return Mix(
            Mix(Rt.heights[I00], Rt.heights[I00 + 1], Tx),
            Mix(Rt.heights[I00 + Rt.nx], Rt.heights[I00 + Rt.nx + 1], Tx),
            Tz
        );
    };

    let StitchedPairs = 0;
    const Tol = 16.0;

    for (let I = 0; I < Regions.length; ++I)
    {
        for (let J = I + 1; J < Regions.length; ++J)
        {
            const A = Regions[I], C = Regions[J];
            if (!A.runtime?.hasLand || !C.runtime?.hasLand) continue;
            const Ba = A.bounds, Bc = C.bounds;

            // Check shared East-West vertical seam (`A` West of `C` or `C` West of `A`)
            const OverlapZ0 = Math.max(Ba.z, Bc.z), OverlapZ1 = Math.min(Ba.z + Ba.depth, Bc.z + Bc.depth);
            if (OverlapZ1 - OverlapZ0 > 20.0)
            {
                let Left = null, Right = null, SeamX = 0.0;
                if (Math.abs((Ba.x + Ba.width) - Bc.x) <= Tol) { Left = A; Right = C; SeamX = 0.5 * (Ba.x + Ba.width + Bc.x); }
                else if (Math.abs((Bc.x + Bc.width) - Ba.x) <= Tol) { Left = C; Right = A; SeamX = 0.5 * (Bc.x + Bc.width + Ba.x); }

                if (Left && Right)
                {
                    const Lr = Left.runtime, Rr = Right.runtime;
                    const Samples = Math.max(16, Math.ceil((OverlapZ1 - OverlapZ0) / Math.min(Lr.stepZ, Rr.stepZ)) + 1);
                    const SeamH = new Float32Array(Samples);
                    for (let S = 0; S < Samples; ++S)
                    {
                        const Wz = OverlapZ0 + (S / (Samples - 1)) * (OverlapZ1 - OverlapZ0);
                        SeamH[S] = 0.5 * (
                            SampleRegionHeightAt(Left, Left.bounds.x + Left.bounds.width, Wz) +
                            SampleRegionHeightAt(Right, Right.bounds.x, Wz)
                        );
                    }
                    const SampleSeamZ = Wz =>
                    {
                        const T = Clamp((Wz - OverlapZ0) / Math.max(1.0, OverlapZ1 - OverlapZ0), 0.0, 1.0) * (Samples - 1);
                        const K0 = Math.floor(T), K1 = Math.min(Samples - 1, K0 + 1);
                        return Mix(SeamH[K0], SeamH[K1], T - K0);
                    };

                    const BlendSide = (Reg, EdgeX) =>
                    {
                        const Rt = Reg.runtime, B = Reg.bounds;
                        for (let Z = 0; Z < Rt.nz; ++Z)
                        {
                            const Wz = B.z + Z * Rt.stepZ;
                            if (Wz < OverlapZ0 - Tol || Wz > OverlapZ1 + Tol) continue;
                            const ZFade = Smoothstep(0.0, 24.0, Math.min(Wz - OverlapZ0 + Tol, OverlapZ1 + Tol - Wz));
                            const TargetSeam = SampleSeamZ(Wz);
                            for (let X = 0; X < Rt.nx; ++X)
                            {
                                const Wx = B.x + X * Rt.stepX;
                                const Dist = Math.abs(Wx - EdgeX);
                                if (Dist > BlendWidthM) continue;
                                const Idx = Z * Rt.nx + X;
                                if (Rt.sdf2D[Idx] > Rt.stepX * 1.5) continue;
                                const W = (1.0 - Smoothstep(0.0, BlendWidthM, Dist)) * ZFade;
                                const Cur = Rt.heights[Idx];
                                // Add decayed seam correction `(TargetSeam - EdgeCur) * W` to preserve interior micro-relief!
                                const EdgeCur = SampleRegionHeightAt(Reg, EdgeX, Wz);
                                Rt.heights[Idx] = Cur + (TargetSeam - EdgeCur) * W;
                            }
                        }
                        Reg.meshDirty = true;
                    };
                    BlendSide(Left, Left.bounds.x + Left.bounds.width);
                    BlendSide(Right, Right.bounds.x);
                    StitchedPairs++;
                }
            }

            // Check shared North-South horizontal seam (`A` North of `C` or `C` North of `A`)
            const OverlapX0 = Math.max(Ba.x, Bc.x), OverlapX1 = Math.min(Ba.x + Ba.width, Bc.x + Bc.width);
            if (OverlapX1 - OverlapX0 > 20.0)
            {
                let TopR = null, BotR = null;
                if (Math.abs((Ba.z + Ba.depth) - Bc.z) <= Tol) { TopR = A; BotR = C; }
                else if (Math.abs((Bc.z + Bc.depth) - Ba.z) <= Tol) { TopR = C; BotR = A; }

                if (TopR && BotR)
                {
                    const Tr = TopR.runtime, Br = BotR.runtime;
                    const Samples = Math.max(16, Math.ceil((OverlapX1 - OverlapX0) / Math.min(Tr.stepX, Br.stepX)) + 1);
                    const SeamH = new Float32Array(Samples);
                    for (let S = 0; S < Samples; ++S)
                    {
                        const Wx = OverlapX0 + (S / (Samples - 1)) * (OverlapX1 - OverlapX0);
                        SeamH[S] = 0.5 * (
                            SampleRegionHeightAt(TopR, Wx, TopR.bounds.z + TopR.bounds.depth) +
                            SampleRegionHeightAt(BotR, Wx, BotR.bounds.z)
                        );
                    }
                    const SampleSeamX = Wx =>
                    {
                        const T = Clamp((Wx - OverlapX0) / Math.max(1.0, OverlapX1 - OverlapX0), 0.0, 1.0) * (Samples - 1);
                        const K0 = Math.floor(T), K1 = Math.min(Samples - 1, K0 + 1);
                        return Mix(SeamH[K0], SeamH[K1], T - K0);
                    };

                    const BlendSideZ = (Reg, EdgeZ) =>
                    {
                        const Rt = Reg.runtime, B = Reg.bounds;
                        for (let Z = 0; Z < Rt.nz; ++Z)
                        {
                            const Wz = B.z + Z * Rt.stepZ;
                            const Dist = Math.abs(Wz - EdgeZ);
                            if (Dist > BlendWidthM) continue;
                            const BaseW = 1.0 - Smoothstep(0.0, BlendWidthM, Dist);
                            for (let X = 0; X < Rt.nx; ++X)
                            {
                                const Wx = B.x + X * Rt.stepX;
                                if (Wx < OverlapX0 - Tol || Wx > OverlapX1 + Tol) continue;
                                const Idx = Z * Rt.nx + X;
                                if (Rt.sdf2D[Idx] > Rt.stepX * 1.5) continue;
                                const XFade = Smoothstep(0.0, 24.0, Math.min(Wx - OverlapX0 + Tol, OverlapX1 + Tol - Wx));
                                const TargetSeam = SampleSeamX(Wx);
                                const EdgeCur = SampleRegionHeightAt(Reg, Wx, EdgeZ);
                                Rt.heights[Idx] += (TargetSeam - EdgeCur) * BaseW * XFade;
                            }
                        }
                        Reg.meshDirty = true;
                    };
                    BlendSideZ(TopR, TopR.bounds.z + TopR.bounds.depth);
                    BlendSideZ(BotR, BotR.bounds.z);
                    StitchedPairs++;
                }
            }
        }
    }
    return StitchedPairs;
}

/**
 * Priority-Flood Closed-Basin Lake + Trunk River Water-Body Extractor (harvested & upgraded from `fe92aaa5`):
 * - Solves exact hydrostatic spill elevations for upland closed basins (caldera lakes, glacial tarns, dammed valleys).
 * - Combines closed lakes (`lakeDepth >= 0.45 m`) with simulated river channels (`Er.w >= 0.14 m` or river/lake splines).
 */
export function ComputeHydrostaticWaterBodies(World, Region)
{
    const Rt = Region?.runtime;
    if (!Rt || !Rt.hasLand)
    {
        return {
            positions: new Float32Array(0),
            aux: new Float32Array(0), // [depthM, isRiver]
            indices: new Uint32Array(0),
            vertexCount: 0,
            triangleCount: 0,
            lakeCells: 0,
            riverCells: 0
        };
    }

    const Nx = Rt.nx, Nz = Rt.nz, Count = Nx * Nz;
    const B = Region.bounds;
    const StepX = Rt.stepX, StepZ = Rt.stepZ;
    const SeaLevel = World.seaLevel ?? 0.0;
    const H = Rt.heights;
    const Sdf2D = Rt.sdf2D;

    // 1. O(N log N) Priority-Flood depression fill seeded from ocean / grid perimeter outlets
    const Filled = new Float32Array(Count);
    const Visited = new Uint8Array(Count);
    const HeapIdx = new Int32Array(Count + 4);
    const HeapVal = new Float32Array(Count + 4);
    let HeapSize = 0;

    const HeapPush = (Cell, Elev) =>
    {
        let I = ++HeapSize;
        while (I > 1)
        {
            const P = I >> 1;
            if (HeapVal[P] <= Elev) break;
            HeapIdx[I] = HeapIdx[P];
            HeapVal[I] = HeapVal[P];
            I = P;
        }
        HeapIdx[I] = Cell;
        HeapVal[I] = Elev;
    };

    const HeapPop = () =>
    {
        const Top = HeapIdx[1];
        const LastIdx = HeapIdx[HeapSize];
        const LastVal = HeapVal[HeapSize--];
        let I = 1;
        while ((I << 1) <= HeapSize)
        {
            let C = I << 1;
            if (C + 1 <= HeapSize && HeapVal[C + 1] < HeapVal[C]) C++;
            if (LastVal <= HeapVal[C]) break;
            HeapIdx[I] = HeapIdx[C];
            HeapVal[I] = HeapVal[C];
            I = C;
        }
        if (HeapSize >= 1) { HeapIdx[I] = LastIdx; HeapVal[I] = LastVal; }
        return Top;
    };

    for (let Z = 0; Z < Nz; ++Z)
    {
        for (let X = 0; X < Nx; ++X)
        {
            const I = Z * Nx + X;
            const IsBoundary = X === 0 || X === Nx - 1 || Z === 0 || Z === Nz - 1 || Sdf2D[I] > 0.0;
            if (IsBoundary)
            {
                Visited[I] = 1;
                const SeedH = Math.max(H[I], SeaLevel);
                Filled[I] = SeedH;
                HeapPush(I, SeedH);
            }
        }
    }

    const OffX = [-1, 1, 0, 0, -1, 1, -1, 1];
    const OffZ = [0, 0, -1, 1, -1, -1, 1, 1];
    while (HeapSize > 0)
    {
        const Cur = HeapPop();
        const CurFill = Filled[Cur];
        const Cx = Cur % Nx, Cz = (Cur / Nx) | 0;
        for (let K = 0; K < 8; ++K)
        {
            const Mx = Cx + OffX[K], Mz = Cz + OffZ[K];
            if (Mx < 0 || Mx >= Nx || Mz < 0 || Mz >= Nz) continue;
            const Nb = Mz * Nx + Mx;
            if (Visited[Nb]) continue;
            Visited[Nb] = 1;
            const NextFill = Math.max(H[Nb], CurFill);
            Filled[Nb] = NextFill;
            HeapPush(Nb, NextFill);
        }
    }

    // 2. Classify hydrostatic closed lakes (above sea level) & channeled rivers
    const WaterSurfY = new Float32Array(Count);
    const WaterDepth = new Float32Array(Count);
    const WaterKind = new Uint8Array(Count); // 0 = dry, 1 = lake, 2 = river
    const Er = Rt.erosion;
    let LakeCells = 0, RiverCells = 0;

    for (let I = 0; I < Count; ++I)
    {
        if (Sdf2D[I] > -StepX * 0.5) continue;
        const LakeD = Filled[I] - H[I];
        const SimW = (Er && I < Er.w.length) ? Er.w[I] : 0.0;
        const SplineW = Rt.waterChannel ? Rt.waterChannel[I] : 0.0;

        if (LakeD >= 0.45 && Filled[I] > SeaLevel + 0.6)
        {
            WaterKind[I] = 1;
            WaterSurfY[I] = Filled[I];
            WaterDepth[I] = LakeD;
            LakeCells++;
        }
        else if ((SimW >= 0.14 || SplineW >= 0.45) && H[I] > SeaLevel + 0.35)
        {
            const RivD = Math.max(SimW, SplineW * 1.15);
            WaterKind[I] = 2;
            WaterSurfY[I] = H[I] + Math.min(RivD, 2.8) * 0.35 + 0.16;
            WaterDepth[I] = RivD;
            RiverCells++;
        }
    }

    if (LakeCells + RiverCells < 4)
    {
        return {
            positions: new Float32Array(0),
            aux: new Float32Array(0),
            indices: new Uint32Array(0),
            vertexCount: 0,
            triangleCount: 0,
            lakeCells: LakeCells,
            riverCells: RiverCells
        };
    }

    // 3. Extract smooth inland water-surface mesh (with shoreline skirt pinch so water tucks cleanly into banks!)
    const VertMap = new Int32Array(Count);
    VertMap.fill(-1);
    const Pos = [];
    const Aux = [];
    const Idx = [];

    const GetVert = (X, Z) =>
    {
        const I = Z * Nx + X;
        if (VertMap[I] >= 0) return VertMap[I];
        const Kind = WaterKind[I];
        let Wy = Kind > 0 ? WaterSurfY[I] : H[I] - 0.12;
        if (Kind === 0)
        {
            // Bank vertex: average neighboring water surface slightly below bank height so water seals cleanly into terrain!
            let SumY = 0.0, Cnt = 0;
            for (let K = 0; K < 4; ++K)
            {
                const Mx = Clamp(X + OffX[K], 0, Nx - 1), Mz = Clamp(Z + OffZ[K], 0, Nz - 1);
                const Nb = Mz * Nx + Mx;
                if (WaterKind[Nb] > 0) { SumY += WaterSurfY[Nb]; Cnt++; }
            }
            if (Cnt > 0) Wy = SumY / Cnt - 0.05;
        }
        const VId = Pos.length / 3;
        VertMap[I] = VId;
        Pos.push(B.x + X * StepX, Wy, B.z + Z * StepZ);
        Aux.push(WaterDepth[I], Kind === 2 ? 1.0 : 0.0);
        return VId;
    };

    for (let Z = 0; Z < Nz - 1; ++Z)
    {
        for (let X = 0; X < Nx - 1; ++X)
        {
            const C00 = Z * Nx + X, C10 = C00 + 1, C01 = C00 + Nx, C11 = C01 + 1;
            const WetCount = (WaterKind[C00] > 0 ? 1 : 0) + (WaterKind[C10] > 0 ? 1 : 0) +
                             (WaterKind[C01] > 0 ? 1 : 0) + (WaterKind[C11] > 0 ? 1 : 0);
            if (WetCount < 3) continue;
            const V00 = GetVert(X, Z), V10 = GetVert(X + 1, Z), V01 = GetVert(X, Z + 1), V11 = GetVert(X + 1, Z + 1);
            Idx.push(V00, V01, V11, V00, V11, V10);
        }
    }

    return {
        positions: new Float32Array(Pos),
        aux: new Float32Array(Aux),
        indices: new Uint32Array(Idx),
        vertexCount: Pos.length / 3,
        triangleCount: Idx.length / 3,
        lakeCells: LakeCells,
        riverCells: RiverCells
    };
}

/*==========================================================================================================================================
                                         TRIANGLE MESH EXPORTERS (.OBJ & BINARY .STL)
==========================================================================================================================================*/
export function ExportWorldTerrainsObj(World, TargetRegions)
{
    const Lines = [
        `# Frontier · Open-World Thin-Slab SDF Terrain Export (.obj)`,
        `# Regions: ${TargetRegions.length} | Sea Level: ${(World.seaLevel ?? 0).toFixed(2)} m`
    ];
    let VertOffset = 1;
    let TotalTris = 0;

    for (const Region of TargetRegions)
    {
        if (!Region.enabled) continue;
        const Mesh = ExtractRegionTriangleMesh(World, Region, { includeUnderside: true });
        if (Mesh.triangleCount === 0) continue;

        Lines.push(`o ${Region.name.replace(/\s+/g, '_')}`);
        const P = Mesh.positions, N = Mesh.normals, C = Mesh.colors, Idx = Mesh.indices;
        for (let I = 0; I < Mesh.vertexCount; ++I)
        {
            const K = I * 3;
            Lines.push(`v ${P[K].toFixed(3)} ${P[K + 1].toFixed(3)} ${P[K + 2].toFixed(3)} ${C[K].toFixed(3)} ${C[K + 1].toFixed(3)} ${C[K + 2].toFixed(3)}`);
        }
        for (let I = 0; I < Mesh.vertexCount; ++I)
        {
            const K = I * 3;
            Lines.push(`vn ${N[K].toFixed(4)} ${N[K + 1].toFixed(4)} ${N[K + 2].toFixed(4)}`);
        }
        for (let T = 0; T < Idx.length; T += 3)
        {
            const A = Idx[T] + VertOffset, B = Idx[T + 1] + VertOffset, D = Idx[T + 2] + VertOffset;
            Lines.push(`f ${A}//${A} ${B}//${B} ${D}//${D}`);
        }
        VertOffset += Mesh.vertexCount;
        TotalTris += Mesh.triangleCount;
    }
    return { text: Lines.join('\n') + '\n', triangleCount: TotalTris };
}

export function ExportWorldTerrainsBinaryStl(World, TargetRegions)
{
    const Meshes = [];
    let TotalTris = 0;
    for (const Region of TargetRegions)
    {
        if (!Region.enabled) continue;
        const M = ExtractRegionTriangleMesh(World, Region, { includeUnderside: true });
        if (M.triangleCount > 0) { Meshes.push(M); TotalTris += M.triangleCount; }
    }

    const Buffer = new ArrayBuffer(84 + TotalTris * 50);
    const View = new DataView(Buffer);
    const Header = 'Frontier Open-World SDF Terrain Studio Binary STL';
    for (let I = 0; I < 80; ++I) View.setUint8(I, I < Header.length ? Header.charCodeAt(I) : 0x20);
    View.setUint32(80, TotalTris, true);

    let Off = 84;
    for (const M of Meshes)
    {
        const P = M.positions, Idx = M.indices;
        for (let T = 0; T < Idx.length; T += 3)
        {
            const I0 = Idx[T] * 3, I1 = Idx[T + 1] * 3, I2 = Idx[T + 2] * 3;
            const Ex1 = P[I1] - P[I0], Ey1 = P[I1 + 1] - P[I0 + 1], Ez1 = P[I1 + 2] - P[I0 + 2];
            const Ex2 = P[I2] - P[I0], Ey2 = P[I2 + 1] - P[I0 + 1], Ez2 = P[I2 + 2] - P[I0 + 2];
            const Nx = Ey1 * Ez2 - Ez1 * Ey2, Ny = Ez1 * Ex2 - Ex1 * Ez2, Nz = Ex1 * Ey2 - Ey1 * Ex2;
            const L = Math.hypot(Nx, Ny, Nz) || 1.0;

            View.setFloat32(Off, Nx / L, true);
            View.setFloat32(Off + 4, Ny / L, true);
            View.setFloat32(Off + 8, Nz / L, true);
            View.setFloat32(Off + 12, P[I0], true);
            View.setFloat32(Off + 16, P[I0 + 1], true);
            View.setFloat32(Off + 20, P[I0 + 2], true);
            View.setFloat32(Off + 24, P[I1], true);
            View.setFloat32(Off + 28, P[I1 + 1], true);
            View.setFloat32(Off + 32, P[I1 + 2], true);
            View.setFloat32(Off + 36, P[I2], true);
            View.setFloat32(Off + 40, P[I2 + 1], true);
            View.setFloat32(Off + 44, P[I2 + 2], true);
            View.setUint16(Off + 48, 0, true);
            Off += 50;
        }
    }
    return { bytes: new Uint8Array(Buffer), triangleCount: TotalTris };
}

/*==========================================================================================================================================
                              3 DEMONSTRATION 2D MASKS + INDEPENDENT TERRAIN BOUNDS REGIONS
==========================================================================================================================================*/
/**
 * Populates the studio with 3 contrasting Demonstration Masks & Independent Terrain Bounds Boxes:
 * 1. "Highland Massif" (NW Peninsula) — Soft Edge -> Strong Center Multifractal + Continental Ridges + River Spline
 * 2. "Basalt Sea Cliffs" (East Headland) — NONE (Full Cliff Edge) Falloff Voronoi Mesa + Stepped Terraces (sheer ocean cliffs!)
 * 3. "Caldera Atoll" (South Crescent) — Coastal Rim Ring Falloff + Folded Foothills + Canyon Breach Spline
 */
export function SeedThreeDemoTerrains(World)
{
    World.maskLayers = [];
    World.regions = [];
    World.seaLevel = 0.0;
    World.oceanVisible = true;

    // --- DEMO MASK 1: North-West Highland Peninsula ---
    const Mask1 = World.addMaskLayer({
        id: 'mask-highland',
        name: 'Mask 01 · Highland Peninsula',
        color: '#58b982'
    });
    World.paintPolygonMeters(Mask1, [
        [-1520, -980],
        [-780, -1140],
        [-210, -890],
        [-90, -420],
        [-380, -160],
        [-240, 180],
        [-680, 340],
        [-1320, 190],
        [-1640, -340]
    ], false, 0.34, 4029);
    // Carve an organic fjord bay on the eastern coast
    World.paintCapsuleMeters(Mask1, [-120, -250], [-490, -290], 135, 'erase', 1.0, 0.25, 4091);

    const Bounds1 = World.computeLayerPaintedBounds(Mask1, 95.0);
    const Region1 = World.addTerrainRegion({
        id: 'terrain-highland',
        name: 'Terrain 01 · Alpine Mountains',
        maskLayerId: Mask1.id,
        color: '#e8c27a',
        bounds: Bounds1,
        resolution: 148,
        baseElevation: 4.0,
        slabThickness: 6.5,
        shorelineBevel: 22.0,
        maxRelief: 280.0,
        stack: [
            CreateTerrainLayer('landform_primitive', {
                name: 'Himalayan Mountains Massif',
                archetype: 'mountains',
                coverageMode: 'full_terrain',
                combine: 'replace',
                heightM: 175.0,
                scaleFreq: 0.86,
                profileCurve: 1.48,
                ridgeSharpness: 0.55,
                fluteDepth: 0.42,
                asymmetry: 0.28,
                azimuthDeg: 24.0,
                detailRoughness: 0.24,
                seed: 4029,
                falloff: { mode: 'soft', distance: 260.0, edgeFloor: 0.04 }
            }),
            CreateTerrainLayer('spline', {
                name: 'Glacial River Valley',
                splineMode: 'river',
                width: 115.0,
                amount: 45.0,
                bankSmooth: 0.65,
                meander: 0.28,
                seed: 6007,
                falloff: { mode: 'none', distance: 120.0, edgeFloor: 1.0 },
                points: [
                    [-1180, -640],
                    [-920, -470],
                    [-680, -350],
                    [-430, -280]
                ]
            })
        ]
    });

    // --- DEMO MASK 2: East Grand Canyon Plateau (Falloff = NONE for sheer cliff-bench strata!) ---
    const Mask2 = World.addMaskLayer({
        id: 'mask-cliffs',
        name: 'Mask 02 · Grand Canyon Plateau',
        color: '#5ac8fa'
    });
    World.paintPolygonMeters(Mask2, [
        [340, -960],
        [1080, -1020],
        [1360, -560],
        [1240, 40],
        [680, 120],
        [290, -260],
        [420, -620]
    ], false, 0.22, 7331);
    World.paintCapsuleMeters(Mask2, [175, -450], [205, -420], 58, 'paint', 1.0, 0.25, 7399);
    World.paintCapsuleMeters(Mask2, [215, -120], [235, -95], 45, 'paint', 1.0, 0.20, 7411);

    const Bounds2 = World.computeLayerPaintedBounds(Mask2, 90.0);
    const Region2 = World.addTerrainRegion({
        id: 'terrain-cliffs',
        name: 'Terrain 02 · Grand Canyon',
        maskLayerId: Mask2.id,
        color: '#5ac8fa',
        bounds: Bounds2,
        resolution: 164,
        baseElevation: 8.0,
        slabThickness: 6.5,
        shorelineBevel: 0.0,
        maxRelief: 260.0,
        stack: [
            CreateTerrainLayer('landform_primitive', {
                name: 'Grand Canyon Strata Gorge',
                archetype: 'canyons',
                coverageMode: 'full_terrain',
                combine: 'replace',
                heightM: 245.0,
                scaleFreq: 1.35,
                flatFloor: 0.24,
                meanderAmp: 0.42,
                strataSteps: 6,
                fluteDepth: 0.76,
                asymmetry: 0.58,
                wallOverhang: 0.48,
                azimuthDeg: 28.0,
                detailRoughness: 0.46,
                seed: 8191,
                falloff: { mode: 'none', distance: 120.0, edgeFloor: 1.0 }
            })
        ]
    });

    // --- DEMO MASK 3: South Sahara Erg Dunes ---
    const Mask3 = World.addMaskLayer({
        id: 'mask-atoll',
        name: 'Mask 03 · Sahara Erg Basin',
        color: '#a3d977'
    });
    World.paintCapsuleMeters(Mask3, [-380, 740], [340, 780], 490, 'paint', 1.0, 0.32, 9103);
    World.paintCapsuleMeters(Mask3, [-20, 730], [260, 560], 225, 'erase', 1.0, 0.24, 9209);

    const Bounds3 = World.computeLayerPaintedBounds(Mask3, 90.0);
    const Region3 = World.addTerrainRegion({
        id: 'terrain-atoll',
        name: 'Terrain 03 · Sahara Dunes',
        maskLayerId: Mask3.id,
        color: '#3ec46d',
        bounds: Bounds3,
        resolution: 160,
        baseElevation: 3.0,
        slabThickness: 6.5,
        shorelineBevel: 24.0,
        maxRelief: 220.0,
        stack: [
            CreateTerrainLayer('landform_primitive', {
                name: 'Sahara Asymmetric Erg Dunes',
                archetype: 'dunes',
                coverageMode: 'full_terrain',
                combine: 'replace',
                heightM: 128.0,
                scaleFreq: 1.50,
                foldCount: 5,
                ridgeSharpness: 0.86,
                meanderAmp: 0.62,
                asymmetry: 0.74,
                fluteDepth: 0.42,
                azimuthDeg: 36.0,
                detailRoughness: 0.24,
                seed: 9413,
                falloff: { mode: 'soft', distance: 180.0, edgeFloor: 0.08 }
            }),
            CreateTerrainLayer('spline', {
                name: 'Oasis Wadi Channel',
                splineMode: 'canyon',
                width: 88.0,
                amount: 64.0,
                bankSmooth: 0.42,
                meander: 0.18,
                seed: 9619,
                falloff: { mode: 'none', distance: 100.0, edgeFloor: 1.0 },
                points: [
                    [-480, 920],
                    [-290, 820],
                    [-110, 745]
                ]
            })
        ]
    });

    EvaluateTerrainRegion(World, Region1);
    EvaluateTerrainRegion(World, Region2);
    EvaluateTerrainRegion(World, Region3);

    return { masks: [Mask1, Mask2, Mask3], regions: [Region1, Region2, Region3] };
}

/*==========================================================================================================================================
                             WORKSPACE CANYON TERRAINS — ROCK STUDIO 3.0 RECIPES (TERRAIN 04 / 05)
==========================================================================================================================================*/
/**
 * Dedicated canyon terrains built *entirely with the workspace's own tools*:
 *   - `WorldMask2D` painted plateau masks (paintPolygonMeters + computeLayerPaintedBounds)
 *   - `landform_primitive` layers using existing TerrainLandformPrimitives archetypes
 *     (`canyons` Core-12 cliff-bench strata, `flat_mesa`, `slot_canyon` 3D overhang)
 *   - workspace spline modes evaluated by EvaluateTerrainRegion
 *     (`river`, `path` / `trail` graded corridors, `tunnel` volumetric bore, `arch3d`)
 *   - `rock_formation` Pure-SDF fractured-rock layers (RockCliff QEF-preset formations)
 *   - `stratigraphic-beds` + `sim-*` / `rock-placement` simulation layers, synced to the
 *     GPU erosion engine by SyncGpuEngineFromRegionStack when the simulation runs.
 * Spline knots for river/roads/trails are traced from the *evaluated workspace
 * surface* (gorge-bottom / rim-lip scans over Region.runtime), exactly like an
 * artist stroking splines along the terrain in the 3D Landscape workspace — no
 * separate terrain generator is involved anywhere in this section.
 */
export const CANYON_WORKSPACE_RECIPES = {
    'grand-canyon': {
        id: 'grand-canyon', name: 'Grand Canyon', regionName: 'Grand Canyon',
        regionId: 'terrain-canyon-grand', maskId: 'mask-canyon-grand', kind: 'grand',
        canyon: { heightM: 255, scaleFreq: 1.35, flatFloor: 0.24, meanderAmp: 0.42, strataSteps: 6, fluteDepth: 0.76, asymmetry: 0.58, wallOverhang: 0.52, detailRoughness: 0.46, seed: 8191 },
        northMesa: { radiusM: 300, heightM: 292, seed: 7331 },
        tunnelMesa: { radiusM: 300, heightM: 312, seed: 8111 },
        slotTributary: true,
        rockFin: { presetId: 'thermal-90-fin', scaleM: 55, seed: 7331 },
        rockTwin: { presetId: 'al-naslaa-split', scaleM: 48, seed: 8111 },
        tunnel: { widthM: 38, clearanceM: 19 }
    },
    'zion-canyon': {
        id: 'zion-canyon', name: 'Zion Canyon', regionName: 'Zion Canyon',
        regionId: 'terrain-canyon-grand', maskId: 'mask-canyon-grand', kind: 'grand',
        canyon: { heightM: 302, scaleFreq: 1.50, flatFloor: 0.15, meanderAmp: 0.52, strataSteps: 7, fluteDepth: 0.82, asymmetry: 0.62, wallOverhang: 0.66, detailRoughness: 0.44, seed: 9211 },
        northMesa: { radiusM: 320, heightM: 330, seed: 7401 },
        tunnelMesa: { radiusM: 320, heightM: 345, seed: 8201 },
        slotTributary: true,
        rockFin: { presetId: 'karst-tafoni-tower', scaleM: 60, seed: 6408 },
        rockTwin: { presetId: 'frost-wedged-arete', scaleM: 50, seed: 5502 },
        tunnel: { widthM: 40, clearanceM: 21 }
    },
    'box-mesa': {
        id: 'box-mesa', name: 'Box Mesa Canyon', regionName: 'Box Mesa Canyon',
        regionId: 'terrain-canyon-grand', maskId: 'mask-canyon-grand', kind: 'grand',
        canyon: { heightM: 205, scaleFreq: 1.20, flatFloor: 0.34, meanderAmp: 0.16, strataSteps: 5, fluteDepth: 0.60, asymmetry: 0.40, wallOverhang: 0.35, detailRoughness: 0.38, seed: 7331 },
        northMesa: { radiusM: 340, heightM: 238, seed: 7507 },
        tunnelMesa: { radiusM: 340, heightM: 292, seed: 8307 },
        slotTributary: false,
        rockFin: { presetId: 'cracked-monolith', scaleM: 58, seed: 2188 },
        rockTwin: { presetId: 'thermal-90-fin', scaleM: 44, seed: 5190 },
        tunnel: { widthM: 38, clearanceM: 19 }
    },
    'frontier-world': {
        id: 'frontier-world', name: 'Frontier World · 3×3', regionName: 'Frontier World',
        regionId: 'frontier-r1c1', maskId: 'mask-frontier-r1c1', kind: 'world',
        canyon: { heightM: 255, strataSteps: 6, flatFloor: 0.24, meanderAmp: 0.42, fluteDepth: 0.76, wallOverhang: 0.52 },
        tunnel: { widthM: 38, clearanceM: 19 }
    },
    'slot-canyon': {
        id: 'slot-canyon', name: 'Slot Canyon', regionName: 'Slot Canyon',
        regionId: 'terrain-canyon-slot', maskId: 'mask-canyon-slot', kind: 'slot',
        canyon: { heightM: 178, strataSteps: 5, seed: 7331 },
        slot: { radiusM: 58, lengthM: 980, heightM: 165, flatFloor: 0.24, meanderAmp: 0.58, wallOverhang: 0.62, seed: 9103 },
        rockFin: { presetId: 'karst-tafoni-tower', scaleM: 52, seed: 6408 },
        rockTwin: { presetId: 'cracked-monolith', scaleM: 58, seed: 2188 }
    }
};

export function GetCanyonWorkspaceRecipe(RecipeId)
{
    return CANYON_WORKSPACE_RECIPES[RecipeId] || CANYON_WORKSPACE_RECIPES['grand-canyon'];
}

function CanyonRelief(Reg)
{
    const Rt = Reg && Reg.runtime;
    if (!Rt || !Rt.heights) return [0, 0];
    let Mn = Infinity, Mx = -Infinity;
    for (let I = 0; I < Rt.heights.length; ++I)
    {
        if (Rt.sdf2D && Rt.sdf2D[I] > 0) continue;
        if (Rt.heights[I] < Mn) Mn = Rt.heights[I];
        if (Rt.heights[I] > Mx) Mx = Rt.heights[I];
    }
    return [Number.isFinite(Mn) ? Mn : 0, Number.isFinite(Mx) ? Mx : 0];
}

/** Bilinear sample of a region's evaluated workspace heightfield. */
export function SampleWorkspaceRegionHeight(Reg, Wx, Wz)
{
    const Rt = Reg && Reg.runtime, B = Reg && Reg.bounds;
    if (!Rt || !Rt.heights || !B) return 0;
    const Fx = Clamp((Wx - B.x) / Math.max(1e-4, Rt.stepX), 0, Rt.nx - 1);
    const Fz = Clamp((Wz - B.z) / Math.max(1e-4, Rt.stepZ), 0, Rt.nz - 1);
    const X0 = Math.floor(Fx), Z0 = Math.floor(Fz);
    const X1 = Math.min(Rt.nx - 1, X0 + 1), Z1 = Math.min(Rt.nz - 1, Z0 + 1);
    const Tx = Fx - X0, Tz = Fz - Z0;
    const H00 = Rt.heights[Z0 * Rt.nx + X0], H10 = Rt.heights[Z0 * Rt.nx + X1];
    const H01 = Rt.heights[Z1 * Rt.nx + X0], H11 = Rt.heights[Z1 * Rt.nx + X1];
    return (H00 * (1 - Tx) + H10 * Tx) * (1 - Tz) + (H01 * (1 - Tx) + H11 * Tx) * Tz;
}

function CanyonIsLand(Reg, Wx, Wz)
{
    const Rt = Reg && Reg.runtime, B = Reg && Reg.bounds;
    if (!Rt || !Rt.sdf2D || !B) return true;
    const Gx = Clamp(Math.round((Wx - B.x) / Rt.stepX), 0, Rt.nx - 1);
    const Gz = Clamp(Math.round((Wz - B.z) / Rt.stepZ), 0, Rt.nz - 1);
    return Rt.sdf2D[Gz * Rt.nx + Gx] <= 0;
}

function CanyonEnsureLandNear(Reg, X, Z)
{
    if (CanyonIsLand(Reg, X, Z)) return [Math.round(X), Math.round(Z)];
    for (let R = 30; R <= 700; R += 30)
    {
        for (let A = 0; A < 12; ++A)
        {
            const T = (A / 12) * Math.PI * 2;
            const X2 = X + Math.cos(T) * R, Z2 = Z + Math.sin(T) * R;
            if (CanyonIsLand(Reg, X2, Z2)) return [Math.round(X2), Math.round(Z2)];
        }
    }
    return [Math.round(X), Math.round(Z)];
}

/**
 * Trace the gorge bottom of an evaluated `canyons` landform (azimuth 0°, so the
 * gorge runs west->east): seed at the centre column's lowest land cell, then walk
 * outward in both directions searching a local Z window with a max per-step drift.
 */
export function TraceWorkspaceCanyonValley(Reg, FxList = [0.06, 0.20, 0.34, 0.48, 0.62, 0.76, 0.90])
{
    const B = Reg.bounds;
    const SeedIdx = Math.floor(FxList.length / 2);
    const ValleyZ = new Array(FxList.length).fill(null);
    const WindowLowest = (X, CentreZ, HalfWinM) =>
    {
        let BestZ = null, BestY = Infinity;
        for (let DZ = -HalfWinM; DZ <= HalfWinM; DZ += 8)
        {
            const Z = Clamp(CentreZ + DZ, B.z + 16, B.z + B.depth - 16);
            if (!CanyonIsLand(Reg, X, Z)) continue;
            const Y = SampleWorkspaceRegionHeight(Reg, X, Z);
            if (Y < BestY) { BestY = Y; BestZ = Z; }
        }
        return BestZ;
    };
    const SeedX = B.x + B.width * FxList[SeedIdx];
    let SeedZ = B.z + B.depth * 0.5, SeedY = Infinity;
    for (let Fz = 0.05; Fz <= 0.951; Fz += 0.01)
    {
        const Z = B.z + B.depth * Fz;
        if (!CanyonIsLand(Reg, SeedX, Z)) continue;
        const Y = SampleWorkspaceRegionHeight(Reg, SeedX, Z);
        if (Y < SeedY) { SeedY = Y; SeedZ = Z; }
    }
    ValleyZ[SeedIdx] = SeedZ;
    const MaxStep = B.depth * 0.13;
    for (let I = SeedIdx + 1; I < FxList.length; ++I)
    {
        let Found = WindowLowest(B.x + B.width * FxList[I], ValleyZ[I - 1], B.depth * 0.20);
        if (Found === null) Found = ValleyZ[I - 1];
        ValleyZ[I] = Clamp(Found, ValleyZ[I - 1] - MaxStep, ValleyZ[I - 1] + MaxStep);
    }
    for (let I = SeedIdx - 1; I >= 0; --I)
    {
        let Found = WindowLowest(B.x + B.width * FxList[I], ValleyZ[I + 1], B.depth * 0.20);
        if (Found === null) Found = ValleyZ[I + 1];
        ValleyZ[I] = Clamp(Found, ValleyZ[I + 1] - MaxStep, ValleyZ[I + 1] + MaxStep);
    }
    return FxList.map((Fx, I) => [Math.round(B.x + B.width * Fx), Math.round(ValleyZ[I])]);
}

/** First land Z south/north of the valley reaching 93% of rim relief (the rim lip), else highest land found. */
function CanyonRimPoint(Reg, X, ValleyZ, FloorY, RimY, Dir)
{
    const B = Reg.bounds;
    const Threshold = FloorY + (RimY - FloorY) * 0.93;
    for (let D = 130; D <= B.depth * 0.47; D += 6)
    {
        const Z = ValleyZ + Dir * D;
        if (Z < B.z + 26 || Z > B.z + B.depth - 26) break;
        if (!CanyonIsLand(Reg, X, Z)) continue;
        if (SampleWorkspaceRegionHeight(Reg, X, Z) >= Threshold) return Math.round(Z);
    }
    let BestZ = null, BestY = -Infinity;
    for (let D = 130; D <= B.depth * 0.47; D += 6)
    {
        const Z = ValleyZ + Dir * D;
        if (Z < B.z + 26 || Z > B.z + B.depth - 26) break;
        if (!CanyonIsLand(Reg, X, Z)) continue;
        const Y = SampleWorkspaceRegionHeight(Reg, X, Z);
        if (Y > BestY) { BestY = Y; BestZ = Z; }
    }
    return Math.round(BestZ ?? Clamp(ValleyZ + Dir * B.depth * 0.30, B.z + 40, B.z + B.depth - 40));
}

/** Zig-zag switchback spline knots between a rim point and a valley point, Y sampled from the evaluated surface. */
function CanyonSwitchbackKnots(Reg, A, Bp, Legs = 7, SweepM = 95)
{
    const DirX = Bp[0] - A[0], DirZ = Bp[1] - A[1];
    const Len = Math.hypot(DirX, DirZ) || 1;
    const Px = -DirZ / Len, Pz = DirX / Len;
    const Pts = [];
    for (let I = 0; I <= Legs; ++I)
    {
        const T = I / Legs;
        const S = (I === 0 || I === Legs) ? 0 : (I % 2 === 0 ? -1 : 1) * SweepM;
        const X = A[0] + DirX * T + Px * S;
        const Z = A[1] + DirZ * T + Pz * S;
        Pts.push([Math.round(X), Math.round(Z), Math.round(SampleWorkspaceRegionHeight(Reg, X, Z) * 10) / 10]);
    }
    return Pts;
}

/** Existing workspace geology + erosion-simulation layers (synced to GpuErosionEngine5079 by SyncGpuEngineFromRegionStack). */
function CanyonSimLayers(Recipe, Tag, HydRain = 0.35, HydErosion = 0.7)
{
    return [
        Tag(CreateTerrainLayer('stratigraphic-beds', { name: 'Canyon Stratigraphic Column', strataColumnPreset: 'grand-canyon' })),
        Tag(CreateTerrainLayer('sim-hydraulic', { name: 'Flash Flood Hydraulics', rainIntensity: HydRain, erosionStrength: HydErosion, sedimentCapacity: 0.6 })),
        Tag(CreateTerrainLayer('sim-thermal-fracture', { name: 'Talus & Rockfall', talusAngle: 36, rockfallRate: 0.8, boulderDensity: 0.7 })),
        Tag(CreateTerrainLayer('sim-chemical', { name: 'Desert Varnish Weathering', chemRate: 0.2, chemRust: 0.6 })),
        Tag(CreateTerrainLayer('sim-wind', { name: 'Aeolian Saltation', windErosionRate: 0.3, windAbrasion: 0.45 })),
        Tag(CreateTerrainLayer('rock-placement', { name: '6-DOF Talus Boulders', boulderDensity: 0.65, showOutcrops: true }))
    ];
}

function ApplyGrandWorkspaceCanyonRecipe(World, Region, Recipe)
{
    const B = Region.bounds;
    const Tag = L => { L.canyon3PresetId = Recipe.id; return L; };
    const C = Recipe.canyon;

    // Stage 1: the Core-12 `canyons` landform alone — trace valley + rim from its evaluated surface.
    const CanyonLayer = Tag(CreateTerrainLayer('landform_primitive', {
        name: `${Recipe.name} · Canyons Landform`,
        archetype: 'canyons', coverageMode: 'full_terrain', combine: 'replace', azimuthDeg: 0,
        heightM: C.heightM, scaleFreq: C.scaleFreq, flatFloor: C.flatFloor, meanderAmp: C.meanderAmp,
        strataSteps: C.strataSteps, fluteDepth: C.fluteDepth, asymmetry: C.asymmetry, wallOverhang: C.wallOverhang,
        detailRoughness: C.detailRoughness, seed: C.seed,
        falloff: { mode: 'none', distance: 120, edgeFloor: 1 }
    }));
    Region.stack = [CanyonLayer];
    Region.sdf3DOps = [];
    EvaluateTerrainRegion(World, Region, CanyonLayer.id);
    const [FloorY0, RimY0] = CanyonRelief(Region);
    const Valley = TraceWorkspaceCanyonValley(Region);
    const ValleyDense = TraceWorkspaceCanyonValley(Region, [0.05, 0.125, 0.20, 0.275, 0.35, 0.425, 0.50, 0.575, 0.65, 0.725, 0.80, 0.875, 0.95]);
    const RimS = Valley.map(([X, Z]) => [X, CanyonRimPoint(Region, X, Z, FloorY0, RimY0, +1)]);
    const RimN = Valley.map(([X, Z]) => [X, CanyonRimPoint(Region, X, Z, FloorY0, RimY0, -1)]);

    const MesaC = CanyonEnsureLandNear(Region, Valley[1][0], Clamp(Valley[1][1] - 540, B.z + 220, B.z + B.depth - 220));
    const TunnelHillC = [Valley[5][0], RimS[5][1]];

    // Stage 2: rim mesa + tunnel mesa (flat_mesa cliff feet = crisp tunnel portals) + slot tributary.
    const Additions = [
        Tag(CreateTerrainLayer('landform_primitive', {
            name: 'North Rim Mesa', archetype: 'flat_mesa', combine: 'smin', biomeOverride: 'grand_canyon',
            centerX: MesaC[0], centerZ: MesaC[1],
            radiusM: Recipe.northMesa.radiusM, heightM: Recipe.northMesa.heightM,
            footprintPower: 3.6, cliffSteepness: 0.88, talusApron: 0.48, strataSteps: 5,
            detailRoughness: 0.22, blendK: 20, seed: Recipe.northMesa.seed,
            falloff: { mode: 'none', distance: 100, edgeFloor: 1 }
        }))
    ];
    if (Recipe.slotTributary)
    {
        Additions.push(Tag(CreateTerrainLayer('landform_primitive', {
            name: 'North Slot Tributary', archetype: 'slot_canyon', combine: 'smax_sub', biomeOverride: 'grand_canyon',
            centerX: Valley[1][0], centerZ: Math.round(Valley[1][1] - 560),
            radiusM: 42, lengthM: 400, heightM: 115, azimuthDeg: 90,
            flatFloor: 0.24, meanderAmp: 0.58, wallOverhang: 0.62,
            detailRoughness: 0.20, blendK: 10, seed: 9103,
            falloff: { mode: 'none', distance: 80, edgeFloor: 1 }
        })));
    }
    Additions.push(Tag(CreateTerrainLayer('landform_primitive', {
        name: 'Tunnel Mesa · South Rim', archetype: 'flat_mesa', combine: 'smin', biomeOverride: 'grand_canyon',
        centerX: TunnelHillC[0], centerZ: TunnelHillC[1],
        radiusM: Recipe.tunnelMesa.radiusM, heightM: Recipe.tunnelMesa.heightM,
        footprintPower: 3.4, cliffSteepness: 0.90, talusApron: 0.42, strataSteps: 6,
        detailRoughness: 0.22, blendK: 18, seed: Recipe.tunnelMesa.seed,
        falloff: { mode: 'none', distance: 100, edgeFloor: 1 }
    })));
    Region.stack = [CanyonLayer, ...Additions];
    EvaluateTerrainRegion(World, Region);

    // Stage 3: workspace splines traced on the stage-2 surface (XZ from the stage-1 trace).
    const H = (X, Z) => SampleWorkspaceRegionHeight(Region, X, Z);
    const Y10 = V => Math.round(V * 10) / 10;
    // Dense stations that landed under a stage-2 mesa foot are dropped: the
    // river/road/trail splines bridge the pinch at floor level instead of
    // spiking up the flank (which also avoids spline overshoot pits).
    const ValleyFloor = ValleyDense.filter(([X, Z]) => H(X, Z) <= FloorY0 + 45);
    const ValleyRun = ValleyFloor.length >= 4 ? ValleyFloor : ValleyDense;
    // Valley knots stay inside the floor band: the graded river/road/trail
    // carves target knotY-derived profiles.
    const WithY = List => List.map(([X, Z]) => [X, Z, Y10(Clamp(H(X, Z), 12.0, FloorY0 + 30))]);
    const OffZ = (List, Dz) => List.map(([X, Z]) => [X, Math.round(Clamp(Z + Dz, B.z + 24, B.z + B.depth - 24))]);

    const River = Tag(CreateTerrainLayer('spline', {
        name: 'Colorado River Alignment', splineMode: 'river', width: 95, amount: 14, bankSmooth: 0.5, meander: 0.05,
        seed: 6007, falloff: { mode: 'none', distance: 120, edgeFloor: 1 }, points: WithY(ValleyRun)
    }));
    const FloorRoad = Tag(CreateTerrainLayer('spline', {
        name: 'Canyon Floor Road · Vehicle', splineMode: 'path', surfaceType: 'vehicle_road',
        width: 30, pathWidthM: 9, maxGrade: 0.12,
        falloff: { mode: 'none', distance: 120, edgeFloor: 1 }, points: WithY(OffZ(ValleyRun, 26))
    }));
    const RiverTrail = Tag(CreateTerrainLayer('spline', {
        name: 'Riverbank Animal Trail', splineMode: 'trail', surfaceType: 'animal_trail',
        width: 12, pathWidthM: 2.2, maxGrade: 0.30,
        falloff: { mode: 'none', distance: 120, edgeFloor: 1 }, points: WithY(OffZ(ValleyRun, -26))
    }));
    const Switchback = Tag(CreateTerrainLayer('spline', {
        name: 'Great Switchback · Animal Climb', splineMode: 'trail', surfaceType: 'switchback',
        width: 12, pathWidthM: 2.6, maxGrade: 0.24,
        falloff: { mode: 'none', distance: 120, edgeFloor: 1 },
        points: CanyonSwitchbackKnots(Region, RimS[4], Valley[3])
    }));

    // Volumetric tunnel bore through the tunnel mesa, floor at plateau/rim-road height.
    const TunAmt = TunnelAmountFromClearance(Recipe.tunnel.clearanceM);
    const TunFloorY = Math.round(H(TunnelHillC[0] - 260, TunnelHillC[1]));
    const TunY = Y10(TunFloorY + TunAmt * 0.38);
    const Tunnel = Tag(CreateTerrainLayer('spline', {
        name: `${Recipe.name} Tunnel · Rim Mesa Bore`, splineMode: 'tunnel', surfaceType: 'tunnel_road',
        width: Recipe.tunnel.widthM, amount: TunAmt, maxGrade: 0.06,
        falloff: { mode: 'none', distance: 120, edgeFloor: 1 },
        points: [
            [TunnelHillC[0] - 275, TunnelHillC[1], TunY],
            [TunnelHillC[0], TunnelHillC[1], TunY],
            [TunnelHillC[0] + 275, TunnelHillC[1], TunY]
        ]
    }));
    const PortalW = [TunnelHillC[0] - 200, TunnelHillC[1], TunFloorY];
    const PortalE = [TunnelHillC[0] + 200, TunnelHillC[1], TunFloorY];
    const RimWest = Tag(CreateTerrainLayer('spline', {
        name: 'South Rim Road West · Vehicle', splineMode: 'path', surfaceType: 'vehicle_road',
        width: 30, pathWidthM: 9, maxGrade: 0.12,
        falloff: { mode: 'none', distance: 120, edgeFloor: 1 }, points: [...WithY(RimS.slice(0, 5)), PortalW]
    }));
    const EastPts = [PortalE, WithY([RimS[6]])[0]];
    for (const [ExtraX, ExtraZ] of [
        [Math.min(B.x + B.width - 70, RimS[6][0] + 150), RimS[6][1] + 140],
        [Math.min(B.x + B.width - 70, RimS[6][0] + 150), RimS[6][1] - 160],
        [Math.min(B.x + B.width - 70, RimS[6][0] + 60), RimS[6][1] + 60]
    ])
    {
        if (CanyonIsLand(Region, ExtraX, ExtraZ)) { EastPts.push([ExtraX, ExtraZ, Y10(H(ExtraX, ExtraZ))]); break; }
    }
    const RimEast = Tag(CreateTerrainLayer('spline', {
        name: 'South Rim Road East · Vehicle', splineMode: 'path', surfaceType: 'vehicle_road',
        width: 30, pathWidthM: 9, maxGrade: 0.12,
        falloff: { mode: 'none', distance: 120, edgeFloor: 1 }, points: EastPts
    }));

    // Pure-SDF fractured rock formations placed off the roads (gorge-wall fin + rim megaliths).
    const FinPos = CanyonEnsureLandNear(Region, Valley[2][0] + 30, Valley[2][1] - 115);
    const RockFin = Tag(CreateTerrainLayer('rock_formation', {
        name: 'Navajo Fin · Gorge Floor', worldX: FinPos[0], worldZ: FinPos[1],
        worldScaleM: Recipe.rockFin.scaleM, yawDeg: 35, embedDepthM: 10,
        fractureParams: { presetId: Recipe.rockFin.presetId, meshResolution: 52, seed: Recipe.rockFin.seed }
    }));
    const TwinPos = CanyonEnsureLandNear(Region, RimS[0][0] + 60, RimS[0][1] + 150);
    const RockTwin = Tag(CreateTerrainLayer('rock_formation', {
        name: 'Split Megaliths · West Rim', worldX: TwinPos[0], worldZ: TwinPos[1],
        worldScaleM: Recipe.rockTwin.scaleM, yawDeg: -20, embedDepthM: 8,
        fractureParams: { presetId: Recipe.rockTwin.presetId, meshResolution: 52, seed: Recipe.rockTwin.seed }
    }));

    Region.stack = [CanyonLayer, ...Additions, River, FloorRoad, RiverTrail, Switchback, RimWest, RimEast, Tunnel, RockFin, RockTwin, ...CanyonSimLayers(Recipe, Tag)];
    Region.name = `Terrain 04 · ${Recipe.regionName}`;
    EvaluateTerrainRegion(World, Region);
    return Region;
}

function ApplySlotWorkspaceCanyonRecipe(World, Region, Recipe)
{
    const B = Region.bounds;
    const Tag = L => { L.canyon3PresetId = Recipe.id; return L; };
    const Cx = B.x + B.width * 0.5, Cz = B.z + B.depth * 0.5;
    const S = Recipe.slot;

    const Plateau = Tag(CreateTerrainLayer('landform_primitive', {
        name: 'Slot Plateau · Flat Mesa', archetype: 'flat_mesa', coverageMode: 'full_terrain', combine: 'replace', biomeOverride: 'grand_canyon',
        centerX: Math.round(Cx), centerZ: Math.round(Cz),
        radiusM: Math.round(Math.max(B.width, B.depth) * 0.62), lengthM: Math.round(Math.max(B.width, B.depth) * 0.62),
        heightM: Recipe.canyon.heightM, footprintPower: 3.4, cliffSteepness: 0.88, talusApron: 0.35,
        strataSteps: Recipe.canyon.strataSteps, detailRoughness: 0.20, seed: Recipe.canyon.seed,
        falloff: { mode: 'none', distance: 100, edgeFloor: 1 }
    }));
    const SlotLayer = Tag(CreateTerrainLayer('landform_primitive', {
        name: 'Navajo Slot Canyon · 3D Overhang', archetype: 'slot_canyon', combine: 'smax_sub', biomeOverride: 'grand_canyon',
        centerX: Math.round(Cx), centerZ: Math.round(Cz),
        radiusM: S.radiusM, lengthM: S.lengthM, heightM: S.heightM, azimuthDeg: 90,
        flatFloor: S.flatFloor, meanderAmp: S.meanderAmp, wallOverhang: S.wallOverhang,
        detailRoughness: 0.20, blendK: 10, seed: S.seed,
        falloff: { mode: 'none', distance: 80, edgeFloor: 1 }
    }));
    Region.stack = [Plateau, SlotLayer];
    Region.sdf3DOps = [];
    EvaluateTerrainRegion(World, Region);

    // Trace the slot wash: lowest land per Z station within a window around the slot axis.
    const H = (X, Z) => SampleWorkspaceRegionHeight(Region, X, Z);
    const Y10 = V => Math.round(V * 10) / 10;
    const Stations = [];
    for (const Fz of [0.10, 0.20, 0.30, 0.40, 0.50, 0.60, 0.70, 0.80, 0.90])
    {
        const Z = Math.round(B.z + B.depth * Fz);
        let BestX = Math.round(Cx), BestY = Infinity;
        for (let DX = -150; DX <= 150; DX += 6)
        {
            const X = Math.round(Cx + DX);
            if (!CanyonIsLand(Region, X, Z)) continue;
            const Y = H(X, Z);
            if (Y < BestY) { BestY = Y; BestX = X; }
        }
        Stations.push([BestX, Z]);
    }
    const WithY = List => List.map(([X, Z]) => [X, Z, Y10(H(X, Z))]);
    const River = Tag(CreateTerrainLayer('spline', {
        name: 'Slot Wash River', splineMode: 'river', width: 58, amount: 10, bankSmooth: 0.45, meander: 0.04,
        seed: 6101, falloff: { mode: 'none', distance: 100, edgeFloor: 1 }, points: WithY(Stations)
    }));
    const TrailPts = Stations.map(([X, Z]) =>
    {
        const Off = 20;
        const YOff = H(X + Off, Z);
        const UseX = (YOff > H(X, Z) + 25) ? X + 8 : X + Off;
        return [UseX, Z, Y10(H(UseX, Z))];
    });
    const Trail = Tag(CreateTerrainLayer('spline', {
        name: 'Slot Floor Animal Trail', splineMode: 'trail', surfaceType: 'animal_trail',
        width: 10, pathWidthM: 1.9, maxGrade: 0.30,
        falloff: { mode: 'none', distance: 100, edgeFloor: 1 }, points: TrailPts
    }));
    const ArchStation = Stations[5];
    const RimYA = H(ArchStation[0] - 175, ArchStation[1]), RimYB = H(ArchStation[0] + 175, ArchStation[1]);
    const RimYM = Math.min(RimYA, RimYB);
    const Arch = Tag(CreateTerrainLayer('spline', {
        name: 'Natural Bridge Arch', splineMode: 'arch3d', width: 48, amount: 30, bankSmooth: 0.62, meander: 0.02,
        seed: 7103, falloff: { mode: 'none', distance: 100, edgeFloor: 1 },
        points: [
            [ArchStation[0] - 175, ArchStation[1], Y10(RimYA + 4)],
            [ArchStation[0], ArchStation[1], Y10(RimYM + 15)],
            [ArchStation[0] + 175, ArchStation[1], Y10(RimYB + 4)]
        ]
    }));
    const FinPos = CanyonEnsureLandNear(Region, Stations[1][0] - 95, Stations[1][1] - 40);
    const RockFin = Tag(CreateTerrainLayer('rock_formation', {
        name: 'Tafoni Tower · Slot Entrance', worldX: FinPos[0], worldZ: FinPos[1],
        worldScaleM: Recipe.rockFin.scaleM, yawDeg: 18, embedDepthM: 10,
        fractureParams: { presetId: Recipe.rockFin.presetId, meshResolution: 52, seed: Recipe.rockFin.seed }
    }));
    const TwinPos = CanyonEnsureLandNear(Region, Stations[Stations.length - 1][0] + 100, Stations[Stations.length - 1][1] + 30);
    const RockTwin = Tag(CreateTerrainLayer('rock_formation', {
        name: 'Split Megalith · Slot Exit', worldX: TwinPos[0], worldZ: TwinPos[1],
        worldScaleM: Recipe.rockTwin.scaleM, yawDeg: -30, embedDepthM: 8,
        fractureParams: { presetId: Recipe.rockTwin.presetId, meshResolution: 52, seed: Recipe.rockTwin.seed }
    }));

    Region.stack = [Plateau, SlotLayer, River, Trail, Arch, RockFin, RockTwin, ...CanyonSimLayers(Recipe, Tag, 0.55, 0.85)];
    Region.name = 'Terrain 05 · Slot Canyon';
    EvaluateTerrainRegion(World, Region);
    return Region;
}

/** (Re)builds a workspace canyon terrain's full layer stack from a recipe, in place. Returns the Region. */
export function ApplyWorkspaceCanyonRecipe(World, Region, RecipeId)
{
    const Recipe = GetCanyonWorkspaceRecipe(RecipeId);
    if (!Region) return null;
    Region.stack = [];
    Region.sdf3DOps = [];
    return Recipe.kind === 'slot'
        ? ApplySlotWorkspaceCanyonRecipe(World, Region, Recipe)
        : ApplyGrandWorkspaceCanyonRecipe(World, Region, Recipe);
}

/** Creates (or rebuilds) the dedicated Terrain 04/05 canyon region for a recipe, with its painted plateau mask. */
export function BuildWorkspaceCanyonRegion(World, RecipeId)
{
    const Recipe = GetCanyonWorkspaceRecipe(RecipeId);
    if (Recipe.kind === 'world')
    {
        const Seeded = SeedFrontierWorld(World);
        return Seeded.center;
    }
    let Mask = World.getMaskLayer(Recipe.maskId);
    if (!Mask)
    {
        Mask = World.addMaskLayer({ id: Recipe.maskId, name: Recipe.kind === 'slot' ? 'Mask 05 · Slot Plateau' : 'Mask 04 · Canyon Plateau', color: '#d8846f' });
        if (Recipe.kind === 'slot')
        {
            World.paintPolygonMeters(Mask, [[2650, 3790], [3117, 3983], [3440, 4450], [3117, 4917], [2650, 5110], [2183, 4917], [1860, 4450], [2183, 3983]], false, 0.12, 12101);
        }
        else
        {
            World.paintPolygonMeters(Mask, [[1950, 1650], [2750, 1550], [3700, 1750], [3850, 2550], [3750, 3350], [2400, 3450], [1950, 2800]], false, 0.16, 12001);
        }
    }
    let Region = World.getRegion(Recipe.regionId);
    if (!Region)
    {
        const Bounds = World.computeLayerPaintedBounds(Mask, 90.0);
        Region = World.addTerrainRegion({
            id: Recipe.regionId,
            name: Recipe.kind === 'slot' ? 'Terrain 05 · Slot Canyon' : `Terrain 04 · ${Recipe.regionName}`,
            maskLayerId: Mask.id,
            color: '#f08a5a',
            bounds: Bounds,
            resolution: Recipe.kind === 'slot' ? 224 : 256,
            baseElevation: Recipe.kind === 'slot' ? 6.0 : 8.0,
            slabThickness: 6.5,
            shorelineBevel: 0.0,
            maxRelief: Recipe.kind === 'slot' ? 260.0 : 340.0,
            stack: []
        });
    }
    Region.canyon3Kind = Recipe.kind;
    Region.canyon3PresetId = Recipe.id;
    return ApplyWorkspaceCanyonRecipe(World, Region, Recipe.id);
}

/** Seeds the two dedicated workspace canyon terrains (Terrain 04 Grand/Zion/Box plateau + Terrain 05 Slot Canyon). */
export function SeedCanyonTerrains(World)
{
    const Grand = BuildWorkspaceCanyonRegion(World, 'grand-canyon');
    const Slot = BuildWorkspaceCanyonRegion(World, 'slot-canyon');
    return { regions: [Grand, Slot] };
}


/*==========================================================================================================================================
                                    FRONTIER WORLD · FULL-SCALE CONTINUOUS LANDSCAPE + PATH NETWORK
==========================================================================================================================================*/
// A complete 3×3 sub-world (7.2 km × 7.2 km) of adjacent, seam-stitched
// TerrainRegions forming ONE continuous open landscape — alpine headwaters,
// highland passes, mesa country, river grasslands, the Grand Canyon tile
// (floor road + rim roads + switchback + volumetric tunnel), red desert,
// savanna shore, slot country and a dune erg. Tiles taper to saddle plains
// at their shared borders (workspace `bounds` falloff) and are blended with
// the workspace's own StitchAdjacentRegionBorders; the outer perimeter
// tapers through a long shoreline bevel into the ocean horizon — no square
// cut-off chunks, and the world extends by adding more tiles.
//
// On top of the terrain sits a procedural path-network generator: gates are
// found at the lowest passes on every shared border, destinations (summits,
// fords, portals, slot entries, the arch) are detected from the evaluated
// surface, and routes are walked over the heightfield with contour
// deflection + meander, then emitted as native workspace `path`/`trail`
// spline layers (grade-clamped in-evaluator, exported in
// Region.runtime.traversablePaths). Everything is authored with workspace
// layer types — no separate terrain generator anywhere.

export const FRONTIER_WORLD_ORIGIN = { x: -9600, z: -8400 };
export const FRONTIER_TILE_M = 2400;
export const FRONTIER_TILE_RES = 256;
export const FRONTIER_NETWORK_DEFAULTS = {
    pathCount: 44, branching: 55, widthScale: 100, complexity: 45,
    elevationLimit: 0, roughness: 25, connectivity: 100, altRoutes: true, seed: 20261216
};

const FRONTIER_TILE_KINDS = [
    ['alpine', 'highland', 'mesa-country'],
    ['grassland', 'canyon', 'desert'],
    ['savanna', 'slot-country', 'dunes']
];
const FRONTIER_TILE_LABELS = {
    'alpine': 'Alpine Headwaters', 'highland': 'Highland Passes', 'mesa-country': 'Mesa Country',
    'grassland': 'River Grasslands', 'canyon': 'Grand Canyon', 'desert': 'Red Desert',
    'savanna': 'Savanna Shores', 'slot-country': 'Slot Country', 'dunes': 'Dune Erg'
};
const FRONTIER_TILE_BASE = { alpine: 14, highland: 12, 'mesa-country': 10, grassland: 7, canyon: 8, desert: 8, savanna: 5, 'slot-country': 9, dunes: 6 };
const FRONTIER_TILE_RELIEF = { alpine: 340, highland: 320, 'mesa-country': 300, grassland: 170, canyon: 340, desert: 270, savanna: 150, 'slot-country': 290, dunes: 230 };

function FrontierRng(seed)
{
    let a = (seed >>> 0) || 1;
    return () =>
    {
        a = (a + 0x6D2B79F5) | 0;
        let t = Math.imul(a ^ (a >>> 15), 1 | a);
        t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) | 0;
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
}

const FrontierBoundsFalloff = (Distance = 650) => ({ mode: 'bounds', distance: Distance, edgeFloor: 0.0 });
const FrontierTileId = (Row, Col) => `frontier-r${Row}c${Col}`;
const FrontierTileAt = (Grid, Row, Col) => (Row >= 0 && Row < 3 && Col >= 0 && Col < 3) ? Grid[Row][Col] : null;

// ---------------------------------------------------------------------------
// Per-tile landform recipes (workspace archetypes, bounds-tapered)
// ---------------------------------------------------------------------------
function ApplyFrontierLandformTile(World, Region, Kind)
{
    const B = Region.bounds;
    const Cx = B.x + B.width * 0.5, Cz = B.z + B.depth * 0.5;
    const F = FrontierBoundsFalloff(650);
    const Layers = [];
    const Add = (Type, Opts) => { const L = CreateTerrainLayer(Type, Opts); L.frontierTileKind = Kind; Layers.push(L); return L; };
    const Base = (Archetype, Name, Extra = {}) => Add('landform_primitive', {
        name: Name, archetype: Archetype, coverageMode: 'full_terrain', combine: 'replace',
        falloff: F, ...Extra
    });
    const Placed = (Archetype, Name, X, Z, RadiusM, HeightM, Extra = {}) => Add('landform_primitive', {
        name: Name, archetype: Archetype, combine: 'smin', biomeOverride: Extra.biomeOverride || 'auto',
        centerX: Math.round(X), centerZ: Math.round(Z), radiusM: RadiusM, heightM: HeightM,
        falloff: FrontierBoundsFalloff(520), ...Extra
    });

    if (Kind === 'alpine')
    {
        Base('mountains', 'Alpine Massif', { heightM: 215, scaleFreq: 0.8, profileCurve: 1.45, ridgeSharpness: 0.6, fluteDepth: 0.4, asymmetry: 0.3, azimuthDeg: 24, detailRoughness: 0.26, seed: 5101 });
        Placed('peaks', 'Granite Peak', Cx - 430, Cz - 380, 430, 245, { seed: 5103 });
        Placed('peaks', 'Sister Peak', Cx + 540, Cz + 280, 380, 215, { seed: 5107 });
        Placed('alpine_horn', 'The Horn', Cx + 120, Cz - 620, 300, 205, { seed: 5111 });
    }
    else if (Kind === 'highland')
    {
        Base('ridges', 'Highland Ridge Chain', { heightM: 190, scaleFreq: 1.05, ridgeSharpness: 0.8, azimuthDeg: 68, detailRoughness: 0.3, seed: 5201 });
        Placed('alpine_horn', 'Sentinel Horn', Cx - 520, Cz - 300, 330, 225, { seed: 5203 });
        Placed('peaks', 'Pass Peak', Cx + 480, Cz + 360, 390, 210, { seed: 5207 });
        Placed('u_glacial_valley', 'Glacial U-Valley', Cx + 60, Cz - 80, 250, 55, { lengthM: 1300, azimuthDeg: 115, seed: 5211, combine: 'smax_sub' });
    }
    else if (Kind === 'mesa-country')
    {
        Base('flat_mesa', 'Mesa Plateau', { heightM: 160, footprintPower: 3.3, cliffSteepness: 0.88, talusApron: 0.5, strataSteps: 5, detailRoughness: 0.22, seed: 5301, biomeOverride: 'grand_canyon', centerX: Math.round(Cx), centerZ: Math.round(Cz), radiusM: 1500, lengthM: 1500 });
        Placed('stepped_butte', 'Monument Butte', Cx - 480, Cz + 420, 320, 190, { seed: 5303, biomeOverride: 'grand_canyon' });
        Placed('stepped_butte', 'Twin Buttes West', Cx - 700, Cz - 480, 260, 150, { seed: 5307, biomeOverride: 'grand_canyon' });
        Placed('tilted_cuesta', 'Tilted Cuesta', Cx + 560, Cz - 380, 360, 140, { seed: 5311, biomeOverride: 'grand_canyon' });
        Placed('slot_canyon', 'Mesa Slot Wash', Cx + 150, Cz + 150, 40, 80, { lengthM: 420, heightM: 80, azimuthDeg: 125, flatFloor: 0.24, meanderAmp: 0.5, wallOverhang: 0.6, seed: 5317, combine: 'smax_sub', biomeOverride: 'grand_canyon' });
    }
    else if (Kind === 'grassland')
    {
        Base('grasslands', 'River Grasslands', { heightM: 72, scaleFreq: 0.7, detailRoughness: 0.18, seed: 5401 });
        Placed('hills', 'Meadow Knolls', Cx - 520, Cz - 420, 380, 80, { seed: 5403 });
        Placed('hills', 'South Downs', Cx + 480, Cz + 460, 340, 70, { seed: 5407 });
        Placed('alluvial_bench', 'River Bench', Cx + 120, Cz + 120, 420, 42, { seed: 5411 });
    }
    else if (Kind === 'desert')
    {
        Base('badlands', 'Red Badlands', { heightM: 150, scaleFreq: 1.15, fluteDepth: 0.7, detailRoughness: 0.4, seed: 5501 });
        Placed('flat_mesa', 'Desert Mesa', Cx - 500, Cz - 520, 340, 175, { seed: 5503, biomeOverride: 'grand_canyon' });
        Placed('stepped_butte', 'Desert Butte', Cx + 520, Cz + 420, 300, 160, { seed: 5507, biomeOverride: 'grand_canyon' });
        Placed('slot_canyon', 'Desert Slot', Cx - 460, Cz - 490, 40, 30, { lengthM: 300, heightM: 30, azimuthDeg: 80, flatFloor: 0.22, meanderAmp: 0.55, wallOverhang: 0.6, seed: 5511, combine: 'smax_sub', biomeOverride: 'grand_canyon' });
    }
    else if (Kind === 'savanna')
    {
        Base('hills', 'Savanna Swells', { heightM: 58, scaleFreq: 0.75, detailRoughness: 0.2, seed: 5601 });
        Placed('grasslands', 'Lake Meadow', Cx - 200, Cz + 260, 520, 40, { seed: 5603 });
        Placed('alluvial_bench', 'East Bench', Cx + 620, Cz - 300, 360, 48, { seed: 5607 });
    }
    else if (Kind === 'dunes')
    {
        Base('dunes', 'Dune Erg', { heightM: 125, scaleFreq: 0.9, detailRoughness: 0.24, seed: 5701 });
        Placed('dunes', 'Star Dune Massif', Cx + 420, Cz - 380, 520, 150, { lengthM: 760, azimuthDeg: 40, seed: 5703 });
    }

    Region.stack = Layers;
    Region.sdf3DOps = [];
    EvaluateTerrainRegion(World, Region);
    return Region;
}

// ---------------------------------------------------------------------------
// Border gates: lowest crossings on every shared tile border
// ---------------------------------------------------------------------------
function FrontierBorderGates(Grid)
{
    const Gates = [];
    const H = (Reg, X, Z) => SampleWorkspaceRegionHeight(Reg, X, Z);
    const ScanBorder = (Fixed, From, To, AlongX, A, B) =>
    {
        const Pts = [];
        for (let T = From; T <= To; T += 20)
        {
            const Ha = AlongX ? H(A, Fixed - 40, T) : H(A, T, Fixed - 40);
            const Hb = AlongX ? H(B, Fixed + 40, T) : H(B, T, Fixed + 40);
            Pts.push([T, 0.5 * (Ha + Hb)]);
        }
        if (!Pts.length) return;
        let MinI = 0;
        for (let i = 1; i < Pts.length; i++) if (Pts[i][1] < Pts[MinI][1]) MinI = i;
        const At = (P) => AlongX ? [Fixed, P[0]] : [P[0], Fixed];
        Gates.push({ xz: At(Pts[MinI]), h: Pts[MinI][1], a: A, b: B });
        let AltI = -1;
        for (let i = 0; i < Pts.length; i++)
            if (Math.abs(Pts[i][0] - Pts[MinI][0]) > 780 && (AltI < 0 || Pts[i][1] < Pts[AltI][1])) AltI = i;
        if (AltI >= 0 && Pts[AltI][1] < Pts[MinI][1] + 40) Gates.push({ xz: At(Pts[AltI]), h: Pts[AltI][1], a: A, b: B });
    };
    for (let R = 0; R < 3; R++) for (let C = 0; C < 2; C++)
    {
        const A = Grid[R][C], B = Grid[R][C + 1];
        ScanBorder(A.bounds.x + A.bounds.width, A.bounds.z + 130, A.bounds.z + A.bounds.depth - 130, true, A, B);
    }
    for (let R = 0; R < 2; R++) for (let C = 0; C < 3; C++)
    {
        const A = Grid[R][C], B = Grid[R + 1][C];
        ScanBorder(A.bounds.z + A.bounds.depth, A.bounds.x + 130, A.bounds.x + A.bounds.width - 130, false, A, B);
    }
    return Gates;
}

function FrontierGateBetween(Gates, A, B)
{
    let Best = null, BestD = Infinity;
    for (const G of Gates)
    {
        if (!((G.a === A && G.b === B) || (G.a === B && G.b === A))) continue;
        const D = Math.hypot(G.xz[0] - (A.bounds.x + A.bounds.width * 0.5), G.xz[1] - (A.bounds.z + A.bounds.depth * 0.5));
        if (D < BestD) { BestD = D; Best = G; }
    }
    return Best;
}

// ---------------------------------------------------------------------------
// Contour-walking router: meanders, deflects off steep/elevated ground
// ---------------------------------------------------------------------------
function RouteFrontierWalker(Region, From, To, Opts = {})
{
    const B = Region.bounds;
    const Rng = FrontierRng(Opts.seed || 777);
    const Step = Opts.step || 34;
    const Limit = Opts.maxGrade || 0.16;
    const MeanderAmp = Opts.meanderAmp ?? 0.35;
    const MeanderFreq = Opts.meanderFreq || 0.0042;
    const Phase = Opts.phase || 0;
    const H = (X, Z) => SampleWorkspaceRegionHeight(Region, X, Z);
    const ClampPt = ([X, Z]) => [Clamp(X, B.x + 6, B.x + B.width - 6), Clamp(Z, B.z + 6, B.z + B.depth - 6)];
    let Cur = ClampPt([From[0], From[1]]);
    const ToC = ClampPt([To[0], To[1]]);
    const Pts = [[Cur[0], Cur[1]]];
    let Travel = 0, Guard = 0;
    while (Guard++ < 3200)
    {
        const Dx = ToC[0] - Cur[0], Dz = ToC[1] - Cur[1];
        const Rem = Math.hypot(Dx, Dz);
        if (Rem < Step * 1.35) { Pts.push([ToC[0], ToC[1]]); break; }
        const ToT = Math.atan2(Dz, Dx);
        const Hdg = ToT + Math.sin(Travel * MeanderFreq + Phase) * MeanderAmp;
        const Try = (A) => ClampPt([Cur[0] + Math.cos(A) * Step, Cur[1] + Math.sin(A) * Step]);
        let Cand = Try(Hdg);
        const HCur = H(Cur[0], Cur[1]);
        const Grade = (H(Cand[0], Cand[1]) - HCur) / Step;
        const ElevBad = (Opts.maxElevY || 0) > 0 && H(Cand[0], Cand[1]) > Opts.maxElevY && Rem > 240;
        if ((Math.abs(Grade) > Limit * 1.3 || ElevBad) && Rem > 260)
        {
            let Best = null, BestScore = Infinity;
            for (const Da of [0.9, -0.9, 1.7, -1.7, 2.6, -2.6])
            {
                const C2 = Try(ToT + Da);
                const G2 = (H(C2[0], C2[1]) - HCur) / Step;
                const Prog = Math.cos(Math.atan2(C2[1] - Cur[1], C2[0] - Cur[0]) - ToT);
                const EB = (Opts.maxElevY || 0) > 0 && H(C2[0], C2[1]) > Opts.maxElevY;
                const Score = Math.abs(G2) * 3 + (EB ? 9 : 0) + (Prog < 0.05 ? 7 * (0.05 - Prog) : 0)
                    + Math.hypot(ToC[0] - C2[0], ToC[1] - C2[1]) * 0.0004;
                if (Score < BestScore) { BestScore = Score; Best = C2; }
            }
            if (Best) Cand = Best;
        }
        Cur = Cand;
        Pts.push([Cur[0], Cur[1]]);
        Travel += Step;
    }
    if (Pts.length < 2 || Math.hypot(Pts[Pts.length - 1][0] - ToC[0], Pts[Pts.length - 1][1] - ToC[1]) > 1)
        Pts.push([ToC[0], ToC[1]]);
    // Resample to spacing, then apply seeded roughness jitter (interior only)
    const Spacing = Opts.spacing || 52;
    const Out = [Pts[0]];
    for (let i = 1; i < Pts.length - 1; i++)
    {
        const Last = Out[Out.length - 1];
        if (Math.hypot(Pts[i][0] - Last[0], Pts[i][1] - Last[1]) >= Spacing) Out.push(Pts[i]);
    }
    Out.push(Pts[Pts.length - 1]);
    const Rough = Opts.roughness || 0;
    if (Rough > 0)
    {
        for (let i = 1; i < Out.length - 1; i++)
        {
            const A = Out[i - 1], Bp = Out[i + 1];
            let Px = Bp[0] - A[0], Pz = Bp[1] - A[1];
            const M = Math.hypot(Px, Pz) || 1;
            Px /= M; Pz /= M;
            const J = (Rng() - 0.5) * 2 * Rough * 13;
            Out[i] = [Clamp(Out[i][0] - Pz * J, B.x + 8, B.x + B.width - 8), Clamp(Out[i][1] + Px * J, B.z + 8, B.z + B.depth - 8)];
        }
    }
    return Out;
}

function FrontierKnotYs(Region, PtsXZ, FloorMinY)
{
    return PtsXZ.map(([X, Z]) =>
    {
        const Y = Math.max(FloorMinY, SampleWorkspaceRegionHeight(Region, X, Z));
        return [Math.round(X), Math.round(Z), Math.round(Y * 10) / 10];
    });
}

// ---------------------------------------------------------------------------
// Rivers: chained across tiles through the border gates, flowing downhill
// ---------------------------------------------------------------------------
function FrontierRiverSegment(World, Region, FromXZ, ToXZ, Opts)
{
    const PtsXZ = RouteFrontierWalker(Region, FromXZ, ToXZ, {
        seed: Opts.seed, step: 85, spacing: 135, maxGrade: 0.4,
        meanderAmp: 0.5, meanderFreq: 0.0028, phase: Opts.seed % 7
    });
    const MinY = (Number(Region.baseElevation) || 6) + 5;
    const Pts = [];
    let PrevY = Infinity;
    for (const [X, Z] of PtsXZ)
    {
        let Y = Math.max(MinY, SampleWorkspaceRegionHeight(Region, X, Z));
        Y = Math.min(Y, PrevY + 5); // downstream-monotonic: the river only falls
        Y = Math.max(MinY, Y);
        PrevY = Y;
        Pts.push([Math.round(X), Math.round(Z), Math.round(Y * 10) / 10]);
    }
    const Layer = CreateTerrainLayer('spline', {
        name: Opts.name, splineMode: 'river', width: Opts.width || 95, amount: Opts.amount || 14,
        bankSmooth: 0.55, meander: 0.05, seed: Opts.seed,
        falloff: { mode: 'none', distance: 120, edgeFloor: 1 }, points: Pts
    });
    Layer.frontierRiver = true;
    Region.stack.push(Layer);
    return Layer;
}

function FrontierLowestInRect(Region, X0, X1, Z0, Z1)
{
    let Best = null, BestH = Infinity;
    for (let Z = Z0; Z <= Z1; Z += 24) for (let X = X0; X <= X1; X += 24)
    {
        const H = SampleWorkspaceRegionHeight(Region, X, Z);
        if (H < BestH) { BestH = H; Best = [X, Z]; }
    }
    return Best || [(X0 + X1) / 2, (Z0 + Z1) / 2];
}

function BuildFrontierRivers(World, Grid, Gates)
{
    const T = (R, C) => FrontierTileAt(Grid, R, C);
    const GateXZ = (A, B) => { const G = FrontierGateBetween(Gates, A, B); return G ? G.xz : null; };
    // Main river: alpine headwaters -> grasslands -> Grand Canyon -> red desert
    {
        const Alp = T(0, 0), Gra = T(1, 0), Can = T(1, 1), Des = T(1, 2);
        const B = Alp.bounds;
        const Source = FrontierLowestInRect(Alp, B.x + 500, B.x + 900, B.z + 400, B.z + 800);
        const G1 = GateXZ(Alp, Gra), G2 = GateXZ(Gra, Can), G3 = GateXZ(Can, Des);
        if (G1) FrontierRiverSegment(World, Alp, Source, G1, { name: 'Alpine Headwater River', seed: 6101, width: 85, amount: 14 });
        if (G1 && G2) FrontierRiverSegment(World, Gra, G1, G2, { name: 'Grassland River', seed: 6107, width: 100, amount: 14 });
        const CanRiver = Can.stack.find(L => L.splineMode === 'river');
        if (G2 && CanRiver)
        {
            FrontierRiverSegment(World, Can, G2, [CanRiver.points[0][0], CanRiver.points[0][1]],
                { name: 'Colorado River · West Approach', seed: 6113, width: 95, amount: 12 });
        }
        if (G3 && CanRiver)
        {
            const Last = CanRiver.points[CanRiver.points.length - 1];
            FrontierRiverSegment(World, Can, [Last[0], Last[1]], G3,
                { name: 'Colorado River · East Approach', seed: 6119, width: 95, amount: 12 });
        }
        if (G3)
        {
            const DB = Des.bounds;
            const Sink = FrontierLowestInRect(Des, DB.x + DB.width - 320, DB.x + DB.width - 60, DB.z + 700, DB.z + 1700);
            FrontierRiverSegment(World, Des, G3, Sink, { name: 'Desert Wash', seed: 6123, width: 72, amount: 9 });
        }
    }
    // Savanna feeder into its lake
    {
        const Sav = T(2, 0), Gra = T(1, 0);
        const G = GateXZ(Gra, Sav);
        const B = Sav.bounds;
        const LakeC = FrontierLowestInRect(Sav, B.x + 800, B.x + 1500, B.z + 1000, B.z + 1600);
        if (G) FrontierRiverSegment(World, Sav, G, LakeC, { name: 'Savanna Feeder Stream', seed: 6131, width: 62, amount: 10 });
        const LakeY = Math.max((Number(Sav.baseElevation) || 5) + 4, SampleWorkspaceRegionHeight(Sav, LakeC[0], LakeC[1]));
        const Lake = CreateTerrainLayer('spline', {
            name: 'Frontier Lake', splineMode: 'lake', width: 520, amount: 26, bankSmooth: 0.6, meander: 0.02, seed: 6137,
            falloff: { mode: 'none', distance: 120, edgeFloor: 1 },
            points: [[Math.round(LakeC[0]), Math.round(LakeC[1]), Math.round(LakeY * 10) / 10],
                     [Math.round(LakeC[0]) + 24, Math.round(LakeC[1]), Math.round(LakeY * 10) / 10]]
        });
        Lake.frontierRiver = true;
        Sav.stack.push(Lake);
    }
}

// ---------------------------------------------------------------------------
// Procedural path network: destinations + gates -> spanning routes + loops
// ---------------------------------------------------------------------------
const FRONTIER_SURFACE_DEFS = {
    vehicle_road: { mode: 'path', width: 30, pathWidthM: 9, maxGrade: 0.12 },
    two_track: { mode: 'path', width: 22, pathWidthM: 6, maxGrade: 0.16 },
    canyon_wash: { mode: 'path', width: 20, pathWidthM: 5.5, maxGrade: 0.14 },
    animal_trail: { mode: 'trail', width: 12, pathWidthM: 2.2, maxGrade: 0.30 },
    switchback: { mode: 'trail', width: 14, pathWidthM: 2.4, maxGrade: 0.24 }
};

function FrontierTileSummit(Region)
{
    const Rt = Region.runtime, B = Region.bounds;
    if (!Rt || !Rt.heights) return [B.x + B.width / 2, B.z + B.depth / 2];
    const Margin = 260;
    let BestI = -1, BestH = -Infinity;
    for (let gz = 0; gz < Rt.nz; gz += 3)
    {
        const Wz = B.z + gz * Rt.stepZ;
        if (Wz < B.z + Margin || Wz > B.z + B.depth - Margin) continue;
        for (let gx = 0; gx < Rt.nx; gx += 3)
        {
            const Wx = B.x + gx * Rt.stepX;
            if (Wx < B.x + Margin || Wx > B.x + B.width - Margin) continue;
            const Idx = gz * Rt.nx + gx;
            if (Rt.sdf2D[Idx] > 0) continue;
            if (Rt.heights[Idx] > BestH) { BestH = Rt.heights[Idx]; BestI = Idx; }
        }
    }
    if (BestI < 0) return [B.x + B.width / 2, B.z + B.depth / 2];
    return [Math.round(B.x + (BestI % Rt.nx) * Rt.stepX), Math.round(B.z + Math.floor(BestI / Rt.nx) * Rt.stepZ)];
}

export function BuildFrontierPathNetwork(World, ControlsIn = {})
{
    const Tiles = World.frontierTiles;
    const Grid = World.frontierGrid;
    if (!Tiles || !Tiles.length || !Grid) return null;
    const C = { ...FRONTIER_NETWORK_DEFAULTS, ...(ControlsIn || {}) };
    const Rng = FrontierRng(C.seed || 20261216);

    // Strip previous network, re-evaluate clean terrain, re-find gates
    for (const T of Tiles)
    {
        T.stack = T.stack.filter(L => !L.frontierNetwork);
        EvaluateTerrainRegion(World, T);
    }
    const Gates = FrontierBorderGates(Grid);
    const GateByPair = new Map();
    for (const G of Gates)
    {
        const Key = [G.a.id, G.b.id].sort().join('|');
        if (!GateByPair.has(Key)) GateByPair.set(Key, []);
        GateByPair.get(Key).push(G);
    }

    // --- Nodes ----------------------------------------------------------------
    const Nodes = new Map();
    const AddNode = (Id, X, Z, Tile, Kind, Label) =>
    {
        if (!Nodes.has(Id)) Nodes.set(Id, { id: Id, x: X, z: Z, tile: Tile, kind: Kind, label: Label });
        return Nodes.get(Id);
    };
    Gates.forEach((G, I) => AddNode(`gate:${I}`, G.xz[0], G.xz[1], G.a, 'gate', 'Border Pass'));
    const HubOf = new Map();
    for (const T of Tiles)
    {
        const Kind = T.frontierTileKind || '';
        const River = T.stack.find(L => L.splineMode === 'river' && L.points && L.points.length > 2);
        if (River)
        {
            const Mid = River.points[Math.floor(River.points.length / 2)];
            AddNode(`${T.id}:ford`, Mid[0], Mid[1], T, 'ford', 'River Ford');
        }
        else
        {
            const B = T.bounds;
            const Low = FrontierLowestInRect(T, B.x + 500, B.x + B.width - 500, B.z + 500, B.z + B.depth - 500);
            AddNode(`${T.id}:ford`, Low[0], Low[1], T, 'hub', 'Valley Hub');
        }
        HubOf.set(T.id, Nodes.get(`${T.id}:ford`));
        const Sum = FrontierTileSummit(T);
        const SummitLabel = { alpine: 'Alpine Summit', highland: 'Highland Summit', 'mesa-country': 'Mesa Top', canyon: 'Rim Overlook', desert: 'Desert Mesa Top', dunes: 'Star Dune Crest', 'slot-country': 'Slot Rim Overlook', grassland: 'Downs Summit', savanna: 'Savanna Kopje' }[Kind] || 'Summit';
        AddNode(`${T.id}:summit`, Sum[0], Sum[1], T, 'summit', SummitLabel);
        if (Kind === 'canyon')
        {
            const Tun = T.stack.find(L => L.splineMode === 'tunnel');
            if (Tun && Tun.points && Tun.points.length >= 2)
            {
                AddNode('canyon:portalW', Tun.points[0][0], Tun.points[0][1], T, 'portal', 'Tunnel West Portal');
                AddNode('canyon:portalE', Tun.points[Tun.points.length - 1][0], Tun.points[Tun.points.length - 1][1], T, 'portal', 'Tunnel East Portal');
            }
        }
        if (Kind === 'slot-country')
        {
            const RiverS = T.stack.find(L => L.splineMode === 'river' && L.points && L.points.length > 2);
            if (RiverS)
            {
                AddNode('slot:entrance', RiverS.points[0][0], RiverS.points[0][1], T, 'slot', 'Slot Entrance');
                AddNode('slot:exit', RiverS.points[RiverS.points.length - 1][0], RiverS.points[RiverS.points.length - 1][1], T, 'slot', 'Slot Exit');
            }
            const Arch = T.stack.find(L => L.splineMode === 'arch3d' && L.points && L.points.length > 1);
            if (Arch)
            {
                const Mid = Arch.points[Math.floor(Arch.points.length / 2)];
                AddNode('slot:arch', Mid[0], Mid[1], T, 'arch', 'Natural Bridge Arch');
            }
        }
        if (Kind === 'savanna')
        {
            const Lake = T.stack.find(L => L.splineMode === 'lake' && L.points && L.points.length);
            if (Lake) AddNode(`${T.id}:shore`, Lake.points[0][0], Lake.points[0][1], T, 'shore', 'Lakeshore');
        }
    }

    // --- Union-Find + edge routing ---------------------------------------------
    const Parent = new Map();
    const Find = (Id) => { let R = Id; while (Parent.get(R) !== R) R = Parent.get(R); return R; };
    for (const Id of Nodes.keys()) Parent.set(Id, Id);
    const Union = (A, B) => { const Ra = Find(A), Rb = Find(B); if (Ra !== Rb) Parent.set(Ra, Rb); };

    // Tile adjacency path (BFS over gates) for cross-tile edges
    const TileNeighbors = new Map();
    for (const T of Tiles) TileNeighbors.set(T.id, []);
    Gates.forEach((G, I) =>
    {
        TileNeighbors.get(G.a.id).push({ to: G.b.id, gate: I });
        TileNeighbors.get(G.b.id).push({ to: G.a.id, gate: I });
    });
    const RouteTiles = (FromTileId, ToTileId) =>
    {
        if (FromTileId === ToTileId) return [FromTileId];
        const Prev = new Map([[FromTileId, null]]);
        const Queue = [FromTileId];
        while (Queue.length)
        {
            const Cur = Queue.shift();
            if (Cur === ToTileId) break;
            for (const Nb of TileNeighbors.get(Cur) || [])
                if (!Prev.has(Nb.to)) { Prev.set(Nb.to, Cur); Queue.push(Nb.to); }
        }
        if (!Prev.has(ToTileId)) return null;
        const Path = [];
        let Cur = ToTileId;
        while (Cur) { Path.unshift(Cur); Cur = Prev.get(Cur); }
        return Path;
    };
    const GateBetweenTiles = (AId, BId, NearXZ) =>
    {
        const Key = [AId, BId].sort().join('|');
        const List = GateByPair.get(Key) || [];
        let Best = null, BestD = Infinity;
        for (const G of List)
        {
            const D = Math.hypot(G.xz[0] - NearXZ[0], G.xz[1] - NearXZ[1]);
            if (D < BestD) { BestD = D; Best = G; }
        }
        return Best;
    };

    const ComplexityScale = 0.25 + (C.complexity / 100) * 1.5;
    const WidthScale = (C.widthScale || 100) / 100;
    const Stats = { edges: 0, segments: 0, nodes: Nodes.size, gates: Gates.length, bySurface: {}, totalLengthM: 0 };
    const EdgeKeys = new Set();
    let EdgeSeq = 0;

    function RouteAndEmit(A, B)
    {
        const Key = [A.id, B.id].sort().join('|');
        if (EdgeKeys.has(Key)) return false;
        EdgeKeys.add(Key);
        const TrailKind = (A.kind === 'summit' || B.kind === 'summit' || A.kind === 'arch' || B.kind === 'arch' || A.kind === 'shore' || B.kind === 'shore')
            || ((A.kind === 'slot' || B.kind === 'slot') && A.tile === B.tile);
        const WalkOpts = {
            seed: (C.seed || 1) + EdgeSeq * 131,
            phase: Rng() * Math.PI * 2,
            maxGrade: TrailKind ? 0.3 : 0.16,
            meanderAmp: (TrailKind ? 0.55 : 0.34) * ComplexityScale,
            meanderFreq: TrailKind ? 0.006 : 0.0042,
            roughness: (C.roughness || 0) / 100,
            maxElevY: TrailKind ? 0 : (C.elevationLimit || 0)
        };
        // Segment route: A -> [border gates...] -> B, one walker run per tile
        const TilePath = RouteTiles(A.tile.id, B.tile.id);
        if (!TilePath) return false;
        const Segments = [];
        {
            let Cursor = [A.x, A.z];
            for (let i = 0; i < TilePath.length - 1; i++)
            {
                const G = GateBetweenTiles(TilePath[i], TilePath[i + 1], Cursor);
                if (!G) return false;
                Segments.push({ tile: Tiles.find(T => T.id === TilePath[i]), from: Cursor, to: G.xz });
                Cursor = G.xz;
            }
            Segments.push({ tile: B.tile, from: Cursor, to: [B.x, B.z] });
        }
        // Classify + emit per tile segment
        let TotalLen = 0, TotalRise = 0;
        const Emitter = [];
        for (const Seg of Segments)
        {
            if (!Seg.tile) continue;
            const Pts = RouteFrontierWalker(Seg.tile, Seg.from, Seg.to, WalkOpts);
            if (Pts.length < 2) continue;
            let Len = 0;
            for (let i = 1; i < Pts.length; i++) Len += Math.hypot(Pts[i][0] - Pts[i - 1][0], Pts[i][1] - Pts[i - 1][1]);
            if (Len < 30) continue;
            const H0 = SampleWorkspaceRegionHeight(Seg.tile, Pts[0][0], Pts[0][1]);
            const H1 = SampleWorkspaceRegionHeight(Seg.tile, Pts[Pts.length - 1][0], Pts[Pts.length - 1][1]);
            TotalLen += Len; TotalRise = Math.max(TotalRise, Math.abs(H1 - H0));
            Emitter.push({ tile: Seg.tile, pts: Pts });
        }
        if (!Emitter.length) return false;
        let Surface;
        if (TrailKind)
        {
            const AvgGrade = TotalLen > 0 ? TotalRise / TotalLen : 0;
            Surface = (A.kind === 'summit' || B.kind === 'summit') && AvgGrade > 0.13 ? 'switchback' : 'animal_trail';
        }
        else if (A.tile.frontierTileKind === 'dunes' || A.tile.frontierTileKind === 'desert'
            || B.tile.frontierTileKind === 'dunes' || B.tile.frontierTileKind === 'desert')
            Surface = TotalLen > 1500 ? 'two_track' : 'vehicle_road';
        else Surface = TotalLen > 1900 ? 'two_track' : 'vehicle_road';
        if (A.kind === 'portal' || B.kind === 'portal') Surface = 'vehicle_road';
        const Def = FRONTIER_SURFACE_DEFS[Surface];
        EdgeSeq++;
        for (const Em of Emitter)
        {
            const Layer = CreateTerrainLayer('spline', {
                name: `Net · ${A.label} → ${B.label}`,
                splineMode: Def.mode, surfaceType: Surface,
                width: Math.round(Def.width * WidthScale), pathWidthM: +(Def.pathWidthM * WidthScale).toFixed(1),
                maxGrade: Def.maxGrade, meander: 0.04, bankSmooth: 0.62,
                seed: (C.seed || 1) + EdgeSeq * 977,
                falloff: { mode: 'none', distance: 120, edgeFloor: 1 },
                points: FrontierKnotYs(Em.tile, Em.pts, (Number(Em.tile.baseElevation) || 6) + 2)
            });
            Layer.frontierNetwork = true;
            Layer.frontierEdgeId = EdgeSeq;
            Em.tile.stack.push(Layer);
            Stats.segments++;
        }
        Stats.edges++;
        Stats.totalLengthM += TotalLen;
        Stats.bySurface[Surface] = (Stats.bySurface[Surface] || 0) + 1;
        Union(A.id, B.id);
        return true;
    }

    // Slot tile: hub at the slot entrance (the mid-slot ford is a destination,
    // not a junction), plus explicit through-slot + arch trails.
    if (Nodes.has('slot:entrance'))
    {
        const SlotTile = Nodes.get('slot:entrance').tile;
        HubOf.set(SlotTile.id, Nodes.get('slot:entrance'));
    }
    const NodeList = [...Nodes.values()];
    const Dist2 = (A, B) => Math.hypot(A.x - B.x, A.z - B.z);

    // 1) Gate connectors: every pass links both neighbouring valley hubs
    const GateNodes = NodeList.filter(N => N.kind === 'gate');
    Gates.forEach((G, GI) =>
    {
        const GN = Nodes.get(`gate:${GI}`);
        const HubA = HubOf.get(G.a.id), HubB = HubOf.get(G.b.id);
        if (HubA) RouteAndEmit(GN, HubA);
        if (HubB) RouteAndEmit(GN, HubB);
    });

    // 2) Spanning completion: nearest cross-component links until connectivity target
    const AllPairs = [];
    for (let i = 0; i < NodeList.length; i++) for (let j = i + 1; j < NodeList.length; j++)
        AllPairs.push([Dist2(NodeList[i], NodeList[j]), NodeList[i], NodeList[j]]);
    AllPairs.sort((P, Q) => P[0] - Q[0]);
    const MainComponentSize = () =>
    {
        const Counts = new Map();
        for (const N of NodeList) Counts.set(Find(N.id), (Counts.get(Find(N.id)) || 0) + 1);
        return Math.max(0, ...Counts.values());
    };
    for (const [, A, B] of AllPairs)
    {
        if (MainComponentSize() / NodeList.length >= (C.connectivity || 100) / 100) break;
        if (Find(A.id) !== Find(B.id)) RouteAndEmit(A, B);
    }

    // 3) Appliance spokes: every remaining destination reaches its tile hub
    for (const N of NodeList)
    {
        if (N.kind === 'gate' || N.kind === 'hub' || N.kind === 'ford') continue;
        const Hub = HubOf.get(N.tile.id);
        if (Hub && Hub.id !== N.id) RouteAndEmit(N, Hub);
    }

    if (Nodes.has('slot:entrance') && Nodes.has('slot:exit')) RouteAndEmit(Nodes.get('slot:entrance'), Nodes.get('slot:exit'));
    if (Nodes.has('slot:entrance') && Nodes.has('slot:arch')) RouteAndEmit(Nodes.get('slot:entrance'), Nodes.get('slot:arch'));

    // 4) Alternative routes / loops until the Path Count target
    if (C.altRoutes)
    {
        for (const [, A, B] of AllPairs)
        {
            if (Stats.edges >= (C.pathCount || 44)) break;
            if (Find(A.id) === Find(B.id) && Rng() > (C.branching || 55) / 100 + 0.25) continue;
            RouteAndEmit(A, B);
        }
    }

    // Final evaluation + workspace border stitching
    for (const T of Tiles) { EvaluateTerrainRegion(World, T); T.meshDirty = true; }
    StitchAdjacentRegionBorders(World, Tiles);
    World.frontierNetworkStats = Stats;
    for (const T of Tiles)
    {
        const Net = T.stack.filter(L => L.frontierNetwork).length;
        T.frontierNetworkStats = { segments: Net, paths: (T.runtime.traversablePaths || []).length };
    }
    return Stats;
}

// ---------------------------------------------------------------------------
// Seed / rebuild the whole Frontier World (tiles + rivers + network)
// ---------------------------------------------------------------------------
export function SeedFrontierWorld(World, ControlsIn = null)
{
    const Grid = [];
    const Tiles = [];
    for (let R = 0; R < 3; R++)
    {
        Grid.push([]);
        for (let C = 0; C < 3; C++)
        {
            const Kind = FRONTIER_TILE_KINDS[R][C];
            const Id = FrontierTileId(R, C);
            const Tx = FRONTIER_WORLD_ORIGIN.x + C * FRONTIER_TILE_M;
            const Tz = FRONTIER_WORLD_ORIGIN.z + R * FRONTIER_TILE_M;
            const MaskId = `mask-${Id}`;
            let Mask = World.getMaskLayer(MaskId);
            if (!Mask)
            {
                Mask = World.addMaskLayer({ id: MaskId, name: `Mask · Frontier ${FRONTIER_TILE_LABELS[Kind]}`, color: '#d8b26a' });
                const X0 = Tx - (C > 0 ? 170 : 140), X1 = Tx + FRONTIER_TILE_M + (C < 2 ? 170 : 140);
                const Z0 = Tz - (R > 0 ? 170 : 140), Z1 = Tz + FRONTIER_TILE_M + (R < 2 ? 170 : 140);
                World.paintPolygonMeters(Mask, [[X0, Z0], [X1, Z0], [X1, Z1], [X0, Z1]], false, 0.04, 13000 + R * 10 + C);
            }
            let Region = World.getRegion(Id);
            if (!Region)
            {
                Region = World.addTerrainRegion({
                    id: Id,
                    name: `Frontier ${R + 1}${C + 1} · ${FRONTIER_TILE_LABELS[Kind]}`,
                    maskLayerId: Mask.id,
                    color: '#e0a458',
                    bounds: { x: Tx, z: Tz, width: FRONTIER_TILE_M, depth: FRONTIER_TILE_M },
                    resolution: FRONTIER_TILE_RES,
                    baseElevation: FRONTIER_TILE_BASE[Kind],
                    slabThickness: 6.5,
                    shorelineBevel: 60.0,
                    maxRelief: FRONTIER_TILE_RELIEF[Kind],
                    stack: []
                });
            }
            Region.frontierTile = { row: R, col: C, kind: Kind, tileId: Id };
            Region.frontierTileKind = Kind;
            Grid[R].push(Region);
            Tiles.push(Region);
        }
    }
    World.frontierGrid = Grid;
    World.frontierTiles = Tiles;

    // Landform stage: dedicated canyon/slot builders on their tiles, workspace
    // archetype recipes elsewhere. Canyon/slot landforms get bounds taper so
    // the gorge/slot mouths open into saddle passes at the tile borders.
    for (const T of Tiles)
    {
        const Kind = T.frontierTileKind;
        if (Kind === 'canyon')
        {
            ApplyWorkspaceCanyonRecipe(World, T, 'grand-canyon');
            for (const L of T.stack) if (L.type === 'landform_primitive') L.falloff = FrontierBoundsFalloff(650);
        }
        else if (Kind === 'slot-country')
        {
            ApplyWorkspaceCanyonRecipe(World, T, 'slot-canyon');
            for (const L of T.stack) if (L.type === 'landform_primitive') L.falloff = FrontierBoundsFalloff(650);
        }
        else ApplyFrontierLandformTile(World, T, Kind);
        EvaluateTerrainRegion(World, T);
    }

    // Rivers chained through the border gates, then stitch the sub-world
    const Gates = FrontierBorderGates(Grid);
    BuildFrontierRivers(World, Grid, Gates);
    for (const T of Tiles) EvaluateTerrainRegion(World, T);
    StitchAdjacentRegionBorders(World, Tiles);

    // Procedural path network (evaluates + stitches again internally)
    const Stats = BuildFrontierPathNetwork(World, ControlsIn || FRONTIER_NETWORK_DEFAULTS);
    const Center = FrontierTileAt(Grid, 1, 1);
    return { tiles: Tiles, grid: Grid, center: Center, gates: Gates, stats: Stats };
}
/**
 * Synchronizes a `GpuErosionEngine5079` instance from a `TerrainRegion`'s composable
 * simulation & stratigraphic stack layers plus studio seasonal climate controls.
 */
export function SyncGpuEngineFromRegionStack(Region, GpuEngine, GlobalSimConfig = {}, Options = {})
{
    if (!Region || !GpuEngine) return;
    const P = GpuEngine.params;
    const Stack = Array.isArray(Region.stack) ? Region.stack : [];

    // 1. Seasonal climate & global studio config
    if (GlobalSimConfig.climateEnabled !== undefined) P.climateEnabled = !!GlobalSimConfig.climateEnabled;
    if (GlobalSimConfig.climateRegimeId) P.climateRegimeId = GlobalSimConfig.climateRegimeId;
    if (Number.isFinite(GlobalSimConfig.latitudeDeg)) P.climateLatitudeDeg = GlobalSimConfig.latitudeDeg;
    if (Number.isFinite(GlobalSimConfig.startDay)) P.climateStartDayOfYear = GlobalSimConfig.startDay;
    if (Number.isFinite(GlobalSimConfig.climateYearsToSimulate)) P.climateYearsToSimulate = GlobalSimConfig.climateYearsToSimulate;
    if (Number.isFinite(GlobalSimConfig.materialTheme)) P.materialTheme = GlobalSimConfig.materialTheme;
    if (Number.isFinite(GlobalSimConfig.fabricMode)) P.fabricMode = GlobalSimConfig.fabricMode;
    if (GlobalSimConfig.showParticles !== undefined) P.showParticles = !!GlobalSimConfig.showParticles;
    if (GlobalSimConfig.showOutcrops !== undefined) P.showOutcrops = !!GlobalSimConfig.showOutcrops;
    if (Number.isFinite(GlobalSimConfig.particleCount)) P.particleCount = GlobalSimConfig.particleCount;

    // Track whether the region has authored composable simulation layers
    const HasLayer = (t) => Stack.some(L => L && L.type === t);
    const ActiveLayers = (t) => Stack.filter(L => L && L.enabled !== false && L.type === t);

    // 2. Stratigraphic Column & Mineral Horizons
    const StrataLayers = ActiveLayers('stratigraphic-beds');
    if (HasLayer('stratigraphic-beds'))
    {
        P.strataLayerEnabled = StrataLayers.length > 0;
        const TopStrata = StrataLayers[StrataLayers.length - 1];
        if (TopStrata)
        {
            P.strataColumnEnabled = TopStrata.strataColumnEnabled !== false;
            P.strataColumnPreset = TopStrata.strataColumnPreset || P.strataColumnPreset;
            P.strataColumnBaseM = TopStrata.strataColumnBaseM ?? P.strataColumnBaseM;
            P.strataColumnColorStrength = TopStrata.strataColumnColorStrength ?? P.strataColumnColorStrength;
            P.rockHardness = TopStrata.rockHardness ?? P.rockHardness;
            P.strataStrength = TopStrata.strataStrength ?? P.strataStrength;
            P.strataFreq = TopStrata.strataFreq ?? P.strataFreq;
            P.strataDip = TopStrata.strataDip ?? P.strataDip;
            P.strataStrike = TopStrata.strataStrike ?? P.strataStrike;
            P.faultWeakness = TopStrata.faultWeakness ?? P.faultWeakness;
            P.mineralIron = TopStrata.mineralIron ?? P.mineralIron;
            P.mineralCopper = TopStrata.mineralCopper ?? P.mineralCopper;
            P.mineralCarbonate = TopStrata.mineralCarbonate ?? P.mineralCarbonate;
            P.mineralSalt = TopStrata.mineralSalt ?? P.mineralSalt;
            P.mineralHorizon = TopStrata.mineralHorizon ?? P.mineralHorizon;
            P.mineralHorizonWidth = TopStrata.mineralHorizonWidth ?? P.mineralHorizonWidth;
            P.mineralBandStrength = TopStrata.mineralBandStrength ?? P.mineralBandStrength;
            if (Array.isArray(TopStrata.strataBeds)) P.strataBeds = TopStrata.strataBeds;
        }
        if (Options.reseedMinerals && typeof GpuEngine._clearMineralField === 'function')
        {
            GpuEngine._clearMineralField();
            for (const SL of StrataLayers)
            {
                const StrikeRad = ((SL.strataStrike ?? 0) * Math.PI) / 180;
                const DipRad = ((SL.strataDip ?? 0) * Math.PI) / 180;
                GpuEngine._accumulateMineralStrata(
                    { iron: SL.mineralIron, copper: SL.mineralCopper, carbonate: SL.mineralCarbonate, salt: SL.mineralSalt },
                    { horizon: SL.mineralHorizon, horizonWidth: SL.mineralHorizonWidth, bandStrength: SL.mineralBandStrength, opacity: SL.opacity ?? 1.0 },
                    [SL.rockHardness ?? 0.55, SL.strataStrength ?? 0.65, SL.strataFreq ?? 9.0, SL.faultWeakness ?? 0.55],
                    [Math.sin(StrikeRad), Math.cos(StrikeRad), Math.tan(DipRad), Math.max(40, P.relief || 160)],
                    SL.seed ?? P.seed
                );
            }
        }
    }

    // 3. Hydraulic Rain & Runoff Layer
    const HydLayers = ActiveLayers('sim-hydraulic');
    if (HasLayer('sim-hydraulic'))
    {
        if (HydLayers.length === 0) P.simHydraulicPlaying = false;
        else
        {
            P.simHydraulicPlaying = true;
            const L = HydLayers[HydLayers.length - 1];
            for (const K of ['rainIntensity', 'erosionStrength', 'sedimentCapacity', 'depositionRate', 'evaporation', 'particleInertia', 'pipeFlowBlend', 'emitterMode', 'headwaterFlow', 'lakeRetention', 'particleCount'])
            {
                if (L[K] !== undefined) P[K] = L[K];
            }
            if (L.erosionRate !== undefined && L.erosionStrength === undefined) P.erosionStrength = L.erosionRate;
            if (L.sedimentCarry !== undefined && L.sedimentCapacity === undefined) P.sedimentCapacity = L.sedimentCarry;
        }
    }

    // 4. Cryo / Snow / Frost Layer
    const CryoLayers = ActiveLayers('sim-cryo-frost');
    if (HasLayer('sim-cryo-frost'))
    {
        if (CryoLayers.length === 0) P.simCryoPlaying = false;
        else
        {
            P.simCryoPlaying = true;
            const L = CryoLayers[CryoLayers.length - 1];
            for (const K of ['snowline', 'snowfallRate', 'glacierStrength', 'iceMeltRate', 'snowEffectPreset', 'snowEffects', ...Object.keys(DEFAULT_FROST_PARAMS)])
            {
                if (L[K] !== undefined) P[K] = L[K];
            }
        }
    }

    // 5. Wind Erosion & Saltation Layer
    const WindLayers = ActiveLayers('sim-wind');
    if (HasLayer('sim-wind'))
    {
        if (WindLayers.length === 0) P.simWindPlaying = false;
        else
        {
            P.simWindPlaying = true;
            const L = WindLayers[WindLayers.length - 1];
            for (const K of ['windSpeed', 'windAzimuth', 'windShiftMode', 'windShiftRange', 'windShiftCycles', 'windErosionRate', 'windAbrasion', 'windDeposition', 'windTurbulence', 'windSandSupply', 'windCurtainHeight', 'windFluting', 'windStreamlining', 'windDeflation', 'dryAeolianMode'])
            {
                if (L[K] !== undefined) P[K] = L[K];
            }
        }
    }

    // 6. Thermal Talus & Rockfall Layer
    const TalusLayers = ActiveLayers('sim-thermal-fracture');
    if (HasLayer('sim-thermal-fracture'))
    {
        if (TalusLayers.length === 0) P.simRockfallPlaying = false;
        else
        {
            P.simRockfallPlaying = true;
            const L = TalusLayers[TalusLayers.length - 1];
            for (const K of ['talusAngle', 'rockfallRate', 'boulderDensity', 'faultWeakness'])
            {
                if (L[K] !== undefined) P[K] = L[K];
            }
        }
    }

    // 7. Chemical Weathering Layer
    const ChemLayers = ActiveLayers('sim-chemical');
    if (HasLayer('sim-chemical'))
    {
        if (ChemLayers.length === 0) P.simChemicalPlaying = false;
        else
        {
            P.simChemicalPlaying = true;
            const L = ChemLayers[ChemLayers.length - 1];
            for (const K of ['chemRate', 'chemRust', 'chemHydrolysis', 'chemDissolution', 'chemSalt', 'chemVarnish', 'chemCopper', 'chemicalWeathering'])
            {
                if (L[K] !== undefined) P[K] = L[K];
            }
        }
    }

    // 8. 6-DOF SDF Boulder Placement Layer
    const RockLayers = ActiveLayers('rock-placement');
    if (HasLayer('rock-placement'))
    {
        if (RockLayers.length === 0) P.showOutcrops = false;
        else
        {
            const L = RockLayers[RockLayers.length - 1];
            P.showOutcrops = L.showOutcrops !== false;
            if (L.boulderDensity !== undefined) P.boulderDensity = L.boulderDensity;
            if (L.rockfallRate !== undefined) P.rockfallRate = L.rockfallRate;
        }
    }
}

