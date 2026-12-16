/*==========================================================================================================================================
                                                 ROCKWEATHERINGSTACKENGINE.JS
===========================================================================================================================================*/
// Dedicated Pure-SDF Rock Surface Weathering & Erosion Layer Stack for RockFormation 2.0.
//
// ARCHITECTURAL SEPARATION (CRITICAL):
//   - Scene Outliner (`doc.layers`) = Macro Rock Geometry Objects, Placement Generators, Booleans, Structural Faults & Sculpting.
//   - Weathering & Erosion Layer Stack (`doc.weatheringStack` + `doc.weatheringSim`) = Ordered, non-destructive post-geometry
//     surface weathering & erosion passes (Onion-Skin Exfoliation, 3D Stress Cracks, Thermal 90° Crazing, Basic Weathering & Strata,
//     Chemical Dissolution & Basal Undercut, Honeycomb Tafoni Caves, Karren Rain Flutes & Summit Gnamma Pans) coupled with a
//     deterministic simulation-based erosion driver (`weatheringSim`) so future time-stepped physical rock erosion solvers plug into
//     the exact same ordered stack cleanly without ever polluting the Scene Outliner.

import {
    DEG2RAD,
    clamp,
    mix,
    smoothstep,
    smin,
    smax,
    chamferMax,
    chamferSub,
    scalarField3D,
    evalPlanarCleavage3D,
    evalHierarchical90Crazing3D
} from './Core/SpatialNoise3D.js';

let _weatheringLayerSeq = 1;

/*==========================================================================================================================================
                                         1. WEATHERING LAYER CATALOG & SIMULATION CLIMATES
===========================================================================================================================================*/

export const ROCK2_WEATHERING_TYPE_CODE = {
    onion_peel: 1,
    voronoi_cracks: 2,
    thermal_crazing: 3,
    basic_weathering: 4,
    chemical_dissolution: 5,
    tafoni_honeycomb: 6,
    karren_flutes: 7
};

export const ROCK2_WEATHERING_CLIMATES = {
    desert_thermal: {
        id: 'desert_thermal',
        label: 'Desert Thermal Shock',
        desc: 'Intense diurnal solar ΔT swings driving 90° crazing, exfoliation shells & wind-sheltered salt tafoni.',
        solarDeltaT: 62,
        moisture: 0.18,
        aciditySalt: 0.58,
        rates: {
            onion_peel: 1.15,
            voronoi_cracks: 1.05,
            thermal_crazing: 1.45,
            basic_weathering: 0.75,
            chemical_dissolution: 0.45,
            tafoni_honeycomb: 1.15,
            karren_flutes: 0.25
        }
    },
    arid_exfoliation: {
        id: 'arid_exfoliation',
        label: 'Granite Batholith Exfoliation',
        desc: 'Unloading pressure-release sheet joints peeling concentric granite onion shells & weathered outer husks.',
        solarDeltaT: 54,
        moisture: 0.28,
        aciditySalt: 0.32,
        rates: {
            onion_peel: 1.55,
            voronoi_cracks: 1.10,
            thermal_crazing: 0.90,
            basic_weathering: 0.85,
            chemical_dissolution: 0.50,
            tafoni_honeycomb: 0.55,
            karren_flutes: 0.55
        }
    },
    humid_karst: {
        id: 'humid_karst',
        label: 'Humid Karst Acid Rain',
        desc: 'Carbonic-acid rainfall carving deep vertical rillenkarren flutes, summit gnamma pans, grikes & basal notches.',
        solarDeltaT: 32,
        moisture: 0.92,
        aciditySalt: 0.88,
        rates: {
            onion_peel: 0.35,
            voronoi_cracks: 0.80,
            thermal_crazing: 0.45,
            basic_weathering: 0.95,
            chemical_dissolution: 1.55,
            tafoni_honeycomb: 1.20,
            karren_flutes: 1.60
        }
    },
    coastal_salt: {
        id: 'coastal_salt',
        label: 'Coastal Salt-Spray Tafoni',
        desc: 'Capillary salt crystallization excavating cavernous honeycomb tafoni & basal spray undercuts.',
        solarDeltaT: 36,
        moisture: 0.72,
        aciditySalt: 0.95,
        rates: {
            onion_peel: 0.65,
            voronoi_cracks: 0.75,
            thermal_crazing: 0.55,
            basic_weathering: 0.85,
            chemical_dissolution: 1.25,
            tafoni_honeycomb: 1.60,
            karren_flutes: 0.75
        }
    },
    alpine_freeze: {
        id: 'alpine_freeze',
        label: 'Alpine Freeze-Thaw Wedging',
        desc: 'Repeated ice-wedging opening deep jagged stress fissures, craggy frost spalls & snowmelt runnels.',
        solarDeltaT: 48,
        moisture: 0.68,
        aciditySalt: 0.42,
        rates: {
            onion_peel: 0.55,
            voronoi_cracks: 1.50,
            thermal_crazing: 1.10,
            basic_weathering: 1.15,
            chemical_dissolution: 0.70,
            tafoni_honeycomb: 0.35,
            karren_flutes: 1.05
        }
    }
};

export const ROCK2_WEATHERING_CLIMATE_OPTIONS = Object.values(ROCK2_WEATHERING_CLIMATES).map(c => [c.label, c.id]);

export const ROCK2_WEATHERING_LAYER_CATALOG = [
    {
        type: 'onion_peel',
        name: 'Onion-Skin Exfoliation',
        shortBadge: 'ONION PEEL',
        accent: '#f59e0b',
        desc: 'Global 360° organic spheroidal granite/sandstone onion-skin sheets with asymmetric sinuous break scarps, polygonal plate joints & overhanging delamination undercuts.',
        defaults: {
            strength: 0.90,
            shellCount: 4,
            shellThickness: 0.022,
            spallCoverage: 0.68,
            plateCrackStrength: 0.42,
            undercutDepth: 1.15,
            coreFreshness: 0.78,
            basalHold: 0.18,
            seed: 4107,
            simDriven: true,
            simSensitivity: 0.75
        },
        controls: [
            { key: 'strength', label: 'Exfoliation Strength', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'shellCount', label: 'Concentric Shells', min: 2, max: 5, step: 1, decimals: 0, unit: '' },
            { key: 'shellThickness', label: 'Shell Sheet Thickness', min: 0.010, max: 0.055, step: 0.001, decimals: 3, unit: '×S' },
            { key: 'spallCoverage', label: 'Peel Coverage Radius', min: 0.25, max: 1.10, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'plateCrackStrength', label: 'Shell Plate Cracks', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'undercutDepth', label: 'Overhang Delamination', min: 0.0, max: 1.50, step: 0.02, decimals: 2, unit: '×' },
            { key: 'coreFreshness', label: 'Corestone Patina Contrast', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'basalHold', label: 'Basal Calyx Hold', min: 0.0, max: 1.50, step: 0.02, decimals: 2, unit: '×' }
        ]
    },
    {
        type: 'voronoi_cracks',
        name: '3D Stress Cracks',
        shortBadge: 'CRACKS',
        accent: '#ef4444',
        desc: 'Organic domain-warped 3D Voronoi fissures with pinch-and-swell rock bridges, finite V-tip skin depth & dendritic hairline splinters.',
        defaults: {
            strength: 0.68,
            crackScale: 1.15,
            skinDepth: 0.46,
            apertureScale: 1.0,
            warpAmount: 0.85,
            splinterStrength: 0.55,
            directionalBias: 0.45,
            grikeRound: 0.12,
            seed: 2219,
            simDriven: true,
            simSensitivity: 0.80
        },
        controls: [
            { key: 'strength', label: 'Fissure Strength', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'crackScale', label: 'Crack Density', min: 0.40, max: 2.60, step: 0.02, decimals: 2, unit: '×' },
            { key: 'skinDepth', label: 'V-Tip Skin Depth', min: 0.10, max: 1.15, step: 0.02, decimals: 2, unit: 'm' },
            { key: 'apertureScale', label: 'Crack Width', min: 0.35, max: 2.20, step: 0.02, decimals: 2, unit: '×' },
            { key: 'warpAmount', label: 'Organic Tortuosity', min: 0.0, max: 1.50, step: 0.02, decimals: 2, unit: 'w' },
            { key: 'splinterStrength', label: 'Dendritic Splinters', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'directionalBias', label: 'Solar ΔT Directionality', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'grikeRound', label: 'Weathered Lip Rounding', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' }
        ]
    },
    {
        type: 'thermal_crazing',
        name: 'Thermal 90° Crazing',
        shortBadge: 'THERMAL 90°',
        accent: '#fb923c',
        desc: 'Hierarchical orthogonal 90° T-junction thermal-shock cracks (Tier-1 master joints + arrested Tier-2 cross-cracks) gated by solar ΔT.',
        defaults: {
            strength: 0.78,
            spacing: 0.62,
            skinDepth: 0.52,
            apertureScale: 1.05,
            directionalBias: 0.62,
            tier2Weight: 0.95,
            grikeRound: 0.08,
            angleDeg: 22,
            seed: 3341,
            simDriven: true,
            simSensitivity: 0.85
        },
        controls: [
            { key: 'strength', label: 'Crazing Strength', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'spacing', label: 'Joint Grid Spacing', min: 0.22, max: 1.50, step: 0.02, decimals: 2, unit: 'm' },
            { key: 'skinDepth', label: 'Crack Skin Depth', min: 0.10, max: 1.15, step: 0.02, decimals: 2, unit: 'm' },
            { key: 'apertureScale', label: 'Aperture Width', min: 0.35, max: 2.20, step: 0.02, decimals: 2, unit: '×' },
            { key: 'directionalBias', label: 'Solar ΔT Sun Bias', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'tier2Weight', label: 'Tier-2 T-Junctions', min: 0.0, max: 1.50, step: 0.02, decimals: 2, unit: '×' },
            { key: 'grikeRound', label: 'Edge Erosion Softening', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'angleDeg', label: 'Joint Strike Angle', min: -90, max: 90, step: 1, decimals: 0, unit: '°' }
        ]
    },
    {
        type: 'basic_weathering',
        name: 'Basic Weathering & Strata',
        shortBadge: 'WEATHERING',
        accent: '#a3e635',
        desc: 'Sedimentary cross-bedding differential ledges, angular crag relief, granular stone roughness, edge rounding & weathered iron-ochre rind patina.',
        defaults: {
            strength: 0.65,
            strataStrength: 0.58,
            strataFreq: 5.2,
            cragRoughness: 0.48,
            microGrain: 0.42,
            edgeSoften: 0.25,
            strataTiltDeg: 6,
            patinaStrength: 0.55,
            seed: 5113,
            simDriven: true,
            simSensitivity: 0.60
        },
        controls: [
            { key: 'strength', label: 'Overall Weathering', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'strataStrength', label: 'Sedimentary Strata Ledges', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'strataFreq', label: 'Bedding Frequency', min: 1.5, max: 12.0, step: 0.1, decimals: 1, unit: '×' },
            { key: 'cragRoughness', label: 'Angular Crag Relief', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'microGrain', label: 'Surface Grain & Pitting', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'edgeSoften', label: 'Spheroidal Edge Rounding', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'strataTiltDeg', label: 'Bedding Dip Tilt', min: -35, max: 35, step: 1, decimals: 0, unit: '°' },
            { key: 'patinaStrength', label: 'Weathered Rind Patina', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' }
        ]
    },
    {
        type: 'chemical_dissolution',
        name: 'Chemical Dissolution',
        shortBadge: 'CHEMICAL',
        accent: '#38bdf8',
        desc: 'Carbonic/humic acid dissolution carving basal groundwater undercut notches, rounded karst corners, solution dimples & Liesegang solute stains.',
        defaults: {
            strength: 0.72,
            basalNotchDepth: 0.65,
            basalNotchHeight: 0.12,
            cornerRound: 0.55,
            solutionPitting: 0.42,
            stainStrength: 0.78,
            seed: 6203,
            simDriven: true,
            simSensitivity: 0.90
        },
        controls: [
            { key: 'strength', label: 'Dissolution Strength', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'basalNotchDepth', label: 'Basal Undercut Notch', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'basalNotchHeight', label: 'Water-Table Notch Height', min: 0.04, max: 0.32, step: 0.01, decimals: 2, unit: '×H' },
            { key: 'cornerRound', label: 'Acid Spheroidizing', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'solutionPitting', label: 'Dissolution Pitting', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'stainStrength', label: 'Solute / Iron Staining', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' }
        ]
    },
    {
        type: 'tafoni_honeycomb',
        name: 'Honeycomb Tafoni Caves',
        shortBadge: 'TAFONI',
        accent: '#e879f9',
        desc: 'Sheltered-zone & capillary height-gated 2-tier clustered ellipsoidal cavernous alveoli separated by thick rounded stone arches.',
        defaults: {
            strength: 0.80,
            cavityScale: 1.0,
            cavityDepth: 1.0,
            shelterBias: 0.75,
            heightMin: 0.05,
            heightMax: 0.82,
            tier2Weight: 0.75,
            ribThickness: 1.0,
            stainStrength: 0.72,
            seed: 7309,
            simDriven: true,
            simSensitivity: 0.85
        },
        controls: [
            { key: 'strength', label: 'Tafoni Strength', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'cavityScale', label: 'Alveoli Scale', min: 0.50, max: 2.20, step: 0.02, decimals: 2, unit: '×' },
            { key: 'cavityDepth', label: 'Cavern Depth', min: 0.25, max: 1.80, step: 0.02, decimals: 2, unit: '×' },
            { key: 'shelterBias', label: 'Overhang / Shelter Bias', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'heightMin', label: 'Capillary Base Height', min: 0.0, max: 0.40, step: 0.01, decimals: 2, unit: '×H' },
            { key: 'heightMax', label: 'Upper Zone Cutoff', min: 0.45, max: 1.0, step: 0.01, decimals: 2, unit: '×H' },
            { key: 'tier2Weight', label: 'Meso Honeycomb Tier', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'ribThickness', label: 'Stone Arch Thickness', min: 0.60, max: 1.80, step: 0.02, decimals: 2, unit: '×' },
            { key: 'stainStrength', label: 'Salt Crust Staining', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' }
        ]
    },
    {
        type: 'karren_flutes',
        name: 'Karren Rain Flutes',
        shortBadge: 'KARREN',
        accent: '#2dd4bf',
        desc: 'Upward-facing rainwater rillenkarren vertical solution organ-pipe flutes with cusped limestone crests & flat-floored summit gnamma pans.',
        defaults: {
            strength: 0.82,
            fluteFreq: 1.0,
            fluteDepth: 1.0,
            rainBias: 0.80,
            gnammaPans: 0.72,
            crestSharpness: 1.0,
            heightMin: 0.16,
            stainStrength: 0.55,
            seed: 8423,
            simDriven: true,
            simSensitivity: 0.90
        },
        controls: [
            { key: 'strength', label: 'Karren Flute Strength', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'fluteFreq', label: 'Flute Channel Density', min: 0.50, max: 2.20, step: 0.02, decimals: 2, unit: '×' },
            { key: 'fluteDepth', label: 'Solution Flute Depth', min: 0.25, max: 2.00, step: 0.02, decimals: 2, unit: '×' },
            { key: 'rainBias', label: 'Upward Rain Exposure', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'gnammaPans', label: 'Summit Gnamma Pans', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' },
            { key: 'crestSharpness', label: 'Cusped Crest Relief', min: 0.20, max: 1.50, step: 0.02, decimals: 2, unit: '×' },
            { key: 'heightMin', label: 'Lower Runoff Cutoff', min: 0.05, max: 0.50, step: 0.01, decimals: 2, unit: '×H' },
            { key: 'stainStrength', label: 'Runoff Darkening', min: 0.0, max: 1.0, step: 0.01, decimals: 2, unit: 'w' }
        ]
    }
];

export const ROCK2_WEATHERING_PRESETS = [
    {
        id: 'plain',
        name: 'Plain / Unweathered',
        shortBadge: 'PLAIN',
        subtitle: 'Clean plain-SDF rock maquette with empty Weathering & Erosion Layer Stack',
        climate: 'desert_thermal',
        simOverrides: { exposureYears: 0, solarDeltaT: 42, moisture: 0.30, aciditySalt: 0.30 },
        layers: []
    },
    {
        id: 'cracked_monolith',
        name: 'Cracked Monolith',
        shortBadge: 'CRACKS',
        subtitle: 'Rock Formation 1.0 Cracked Monolith: deep 3D Voronoi fissures, dendritic splinters & subtle surface weathering',
        climate: 'alpine_freeze',
        simOverrides: { exposureYears: 450, solarDeltaT: 44, moisture: 0.42, aciditySalt: 0.28 },
        layers: [
            { type: 'basic_weathering', name: 'Granite Surface Weathering', params: { strength: 0.44, strataStrength: 0.24, cragRoughness: 0.52, microGrain: 0.38, edgeSoften: 0.14, patinaStrength: 0.46 } },
            { type: 'voronoi_cracks', name: '3D Stress Fissures & Splinters', params: { strength: 0.84, crackScale: 1.15, skinDepth: 0.52, apertureScale: 1.18, warpAmount: 0.90, splinterStrength: 0.68, directionalBias: 0.45, grikeRound: 0.10 } }
        ]
    },
    {
        id: 'onion_exfoliation',
        name: 'Onion-Skin Exfoliation',
        shortBadge: 'ONION PEEL',
        subtitle: 'Global 360° organic multi-shell spheroidal granite exfoliation with stepped curved slabs, overhanging delamination seams & fresh corestone',
        climate: 'arid_exfoliation',
        simOverrides: { exposureYears: 800, solarDeltaT: 54, moisture: 0.26, aciditySalt: 0.30 },
        layers: [
            { type: 'onion_peel', name: '360° Organic Onion-Skin Shells', params: { strength: 0.94, shellCount: 4, shellThickness: 0.022, spallCoverage: 0.68, plateCrackStrength: 0.42, undercutDepth: 1.15, coreFreshness: 0.78, basalHold: 0.18 } },
            { type: 'basic_weathering', name: 'Granite Crystal Grain & Patina', params: { strength: 0.34, strataStrength: 0.10, cragRoughness: 0.28, microGrain: 0.52, edgeSoften: 0.10, patinaStrength: 0.42 } }
        ]
    },
    {
        id: 'thermal_90_fin',
        name: 'Thermal 90° Crazing',
        shortBadge: 'THERMAL 90°',
        subtitle: 'Rock Formation 1.0 Thermal Fin: directional solar ΔT orthogonal 90° T-junction cracks + red-sandstone cross-bedding',
        climate: 'desert_thermal',
        simOverrides: { exposureYears: 650, solarDeltaT: 66, moisture: 0.16, aciditySalt: 0.45 },
        layers: [
            { type: 'basic_weathering', name: 'Sandstone Cross-Bedding', params: { strength: 0.56, strataStrength: 0.76, strataFreq: 6.2, cragRoughness: 0.34, microGrain: 0.36, edgeSoften: 0.18, strataTiltDeg: 8, patinaStrength: 0.52 } },
            { type: 'thermal_crazing', name: '90° Solar Thermal Crazing', params: { strength: 0.92, spacing: 0.56, skinDepth: 0.58, apertureScale: 1.18, directionalBias: 0.68, tier2Weight: 1.12, grikeRound: 0.08, angleDeg: 22 } }
        ]
    },
    {
        id: 'al_naslaa_desert',
        name: 'Al-Naslaa Desert',
        shortBadge: 'DESERT',
        subtitle: 'Rock Formation 1.0 Al-Naslaa: sedimentary strata, rind onion peeling, sheltered tafoni caves & basal salt undercut',
        climate: 'desert_thermal',
        simOverrides: { exposureYears: 950, solarDeltaT: 52, moisture: 0.24, aciditySalt: 0.68 },
        layers: [
            { type: 'basic_weathering', name: 'Desert Cross-Bedding', params: { strength: 0.62, strataStrength: 0.82, strataFreq: 5.8, cragRoughness: 0.36, microGrain: 0.42, edgeSoften: 0.24, strataTiltDeg: 4, patinaStrength: 0.60 } },
            { type: 'onion_peel', name: 'Desert Rind Onion Peeling', params: { strength: 0.58, shellCount: 3, shellThickness: 0.015, spallCoverage: 0.62, plateCrackStrength: 0.64, undercutDepth: 0.85, coreFreshness: 0.62, basalHold: 0.75 } },
            { type: 'tafoni_honeycomb', name: 'Sheltered Tafoni Alcoves', params: { strength: 0.56, cavityScale: 1.05, cavityDepth: 0.85, shelterBias: 0.82, heightMin: 0.06, heightMax: 0.74, tier2Weight: 0.70, ribThickness: 1.08, stainStrength: 0.66 } },
            { type: 'chemical_dissolution', name: 'Basal Salt Undercut', params: { strength: 0.54, basalNotchDepth: 0.72, basalNotchHeight: 0.11, cornerRound: 0.38, solutionPitting: 0.32, stainStrength: 0.68 } }
        ]
    },
    {
        id: 'karst_tafoni_karren',
        name: 'Karst Tafoni & Karren',
        shortBadge: 'KARST',
        subtitle: 'Rock Formation 1.0 Karst Tower: acidic dissolution & basal notch, 2-tier honeycomb tafoni caves & vertical rain karren flutes',
        climate: 'humid_karst',
        simOverrides: { exposureYears: 1200, solarDeltaT: 34, moisture: 0.90, aciditySalt: 0.88 },
        layers: [
            { type: 'chemical_dissolution', name: 'Karst Acidic Dissolution', params: { strength: 0.85, basalNotchDepth: 0.78, basalNotchHeight: 0.13, cornerRound: 0.68, solutionPitting: 0.52, stainStrength: 0.80 } },
            { type: 'tafoni_honeycomb', name: 'Honeycomb Tafoni Caves', params: { strength: 0.88, cavityScale: 1.0, cavityDepth: 1.15, shelterBias: 0.78, heightMin: 0.05, heightMax: 0.84, tier2Weight: 0.84, ribThickness: 1.0, stainStrength: 0.76 } },
            { type: 'karren_flutes', name: 'Vertical Karren Rain Flutes', params: { strength: 0.90, fluteFreq: 1.08, fluteDepth: 1.18, rainBias: 0.82, gnammaPans: 0.80, crestSharpness: 1.10, heightMin: 0.15, stainStrength: 0.60 } }
        ]
    },
    {
        id: 'basic_weathering',
        name: 'Basic Weathering',
        shortBadge: 'BASIC',
        subtitle: 'Everyday natural rock weathering: strata ledges, edge rounding, surface micro-pitting & light hairline stress cracks',
        climate: 'arid_exfoliation',
        simOverrides: { exposureYears: 320, solarDeltaT: 40, moisture: 0.45, aciditySalt: 0.35 },
        layers: [
            { type: 'basic_weathering', name: 'Natural Strata & Rind Patina', params: { strength: 0.72, strataStrength: 0.62, strataFreq: 5.0, cragRoughness: 0.50, microGrain: 0.46, edgeSoften: 0.32, strataTiltDeg: 6, patinaStrength: 0.60 } },
            { type: 'voronoi_cracks', name: 'Subtle Weathering Hairlines', params: { strength: 0.42, crackScale: 1.25, skinDepth: 0.34, apertureScale: 0.78, warpAmount: 0.85, splinterStrength: 0.35, directionalBias: 0.35, grikeRound: 0.24 } }
        ]
    },
    {
        id: 'alpine_frost_wedged',
        name: 'Frost-Wedged Alpine',
        shortBadge: 'ALPINE',
        subtitle: 'Rock Formation 1.0 Frost-Wedged Arête: deep ice-wedged fissures, snowmelt solution runnels & acid lichen leaching',
        climate: 'alpine_freeze',
        simOverrides: { exposureYears: 750, solarDeltaT: 48, moisture: 0.72, aciditySalt: 0.44 },
        layers: [
            { type: 'basic_weathering', name: 'Craggy Alpine Rind', params: { strength: 0.58, strataStrength: 0.30, strataFreq: 4.5, cragRoughness: 0.76, microGrain: 0.52, edgeSoften: 0.10, strataTiltDeg: 14, patinaStrength: 0.58 } },
            { type: 'voronoi_cracks', name: 'Ice-Wedged Stress Fissures', params: { strength: 0.88, crackScale: 1.22, skinDepth: 0.60, apertureScale: 1.12, warpAmount: 0.96, splinterStrength: 0.75, directionalBias: 0.35, grikeRound: 0.14 } },
            { type: 'karren_flutes', name: 'Snowmelt Solution Runnels', params: { strength: 0.52, fluteFreq: 0.92, fluteDepth: 0.82, rainBias: 0.76, gnammaPans: 0.38, crestSharpness: 0.95, heightMin: 0.22, stainStrength: 0.50 } }
        ]
    }
];

/*==========================================================================================================================================
                                    2. LAYER / SIMULATION FACTORIES, PRESETS & SERIALIZATION
===========================================================================================================================================*/

export function getRock2WeatheringSpec(type)
{
    return ROCK2_WEATHERING_LAYER_CATALOG.find(c => c.type === type) || ROCK2_WEATHERING_LAYER_CATALOG[0];
}

export function getRock2WeatheringPreset(presetId)
{
    return ROCK2_WEATHERING_PRESETS.find(p => p.id === presetId) || ROCK2_WEATHERING_PRESETS[0];
}

export function createDefaultRock2WeatheringSim(overrides = {})
{
    return {
        coupled: true,
        climate: 'desert_thermal',
        exposureYears: 0,
        solarDeltaT: 48,
        moisture: 0.35,
        aciditySalt: 0.40,
        sunAzimuthDeg: 38,
        sunElevationDeg: 44,
        couplingBlend: 0.65,
        // Accumulated simulation-driver diagnostics (populated by stepRock2WeatheringSimulation)
        simStepCount: 0,
        thermalFatigueIndex: 0.0,
        chemicalFluxIndex: 0.0,
        saltStressIndex: 0.0,
        ...overrides
    };
}

/**
 * Deterministically advances the coupled rock weathering/erosion simulation driver by `deltaYears`.
 * Future full voxel/field rock erosion solvers hook into this exact driver & stack contract.
 */
export function stepRock2WeatheringSimulation(sim, deltaYears = 100)
{
    const s = sim || createDefaultRock2WeatheringSim();
    const climate = ROCK2_WEATHERING_CLIMATES[s.climate] || ROCK2_WEATHERING_CLIMATES.desert_thermal;
    const dt = Number(deltaYears) || 0;
    s.exposureYears = clamp((Number(s.exposureYears) || 0) + dt, 0, 5000);
    s.simStepCount = Math.max(0, (s.simStepCount | 0) + (dt > 0 ? 1 : 0));

    const ageNorm = clamp(s.exposureYears / 1200.0, 0.0, 2.5);
    const dTNorm = clamp((s.solarDeltaT ?? climate.solarDeltaT) / 60.0, 0.2, 1.8);
    const moist = clamp(s.moisture ?? climate.moisture, 0.0, 1.0);
    const acid = clamp(s.aciditySalt ?? climate.aciditySalt, 0.0, 1.0);

    s.thermalFatigueIndex = clamp(ageNorm * dTNorm * 0.85, 0.0, 2.0);
    s.chemicalFluxIndex = clamp(ageNorm * moist * (0.45 + 0.55 * acid) * 1.10, 0.0, 2.0);
    s.saltStressIndex = clamp(ageNorm * acid * (0.35 + 0.65 * (1.0 - moist * 0.35)) * 1.05, 0.0, 2.0);
    return s;
}

export function createRock2WeatheringLayer(type = 'basic_weathering', overrides = {})
{
    const spec = getRock2WeatheringSpec(type);
    const seq = _weatheringLayerSeq++;
    return {
        id: overrides.id || `r2_wth_${seq}_${Math.floor(1000 + Math.random() * 8999)}`,
        name: overrides.name || spec.name,
        type: spec.type,
        enabled: overrides.enabled !== undefined ? !!overrides.enabled : true,
        solo: !!overrides.solo,
        params: {
            ...spec.defaults,
            ...(overrides.params || {})
        }
    };
}

export function cloneRock2WeatheringLayer(layer)
{
    if (!layer) return createRock2WeatheringLayer('basic_weathering');
    const seq = _weatheringLayerSeq++;
    return {
        id: `r2_wth_${seq}_${Math.floor(1000 + Math.random() * 8999)}`,
        name: `${layer.name} Copy`,
        type: layer.type,
        enabled: !!layer.enabled,
        solo: false,
        params: JSON.parse(JSON.stringify(layer.params || {}))
    };
}

export function buildRock2WeatheringPresetLayers(presetId = 'plain')
{
    const preset = getRock2WeatheringPreset(presetId);
    return (preset.layers || []).map(l => createRock2WeatheringLayer(l.type, {
        name: l.name,
        enabled: true,
        params: { ...(l.params || {}) }
    }));
}

export function serializeRock2WeatheringStack(weatheringStack = [], weatheringSim = null)
{
    return {
        weatheringStack: (Array.isArray(weatheringStack) ? weatheringStack : []).map(w => ({
            id: w.id,
            name: w.name,
            type: w.type,
            enabled: !!w.enabled,
            solo: !!w.solo,
            params: JSON.parse(JSON.stringify(w.params || {}))
        })),
        weatheringSim: createDefaultRock2WeatheringSim(weatheringSim || {})
    };
}

export function deserializeRock2WeatheringStack(rawStack, rawSim)
{
    const stack = Array.isArray(rawStack)
        ? rawStack
            .filter(w => w && ROCK2_WEATHERING_TYPE_CODE[w.type])
            .map(w => createRock2WeatheringLayer(w.type, {
                id: w.id,
                name: w.name,
                enabled: w.enabled,
                solo: w.solo,
                params: w.params
            }))
        : [];
    const sim = createDefaultRock2WeatheringSim(rawSim && typeof rawSim === 'object' ? rawSim : {});
    stepRock2WeatheringSimulation(sim, 0);
    return { weatheringStack: stack, weatheringSim: sim };
}

/*==========================================================================================================================================
                                     3. WEATHERING STACK COMPILATION & SIMULATION COUPLING
===========================================================================================================================================*/

function computeSunDirFromSim(sim)
{
    const az = ((sim?.sunAzimuthDeg ?? 38) * DEG2RAD);
    const el = clamp((sim?.sunElevationDeg ?? 44), 5, 88) * DEG2RAD;
    const ce = Math.cos(el);
    const sx = Math.sin(az) * ce;
    const sy = Math.sin(el);
    const sz = Math.cos(az) * ce;
    const inv = 1.0 / Math.max(1e-6, Math.hypot(sx, sy, sz));
    return [sx * inv, sy * inv, sz * inv];
}

/**
 * Computes the deterministic simulation-coupling multiplier for a single weathering layer.
 * At `exposureYears === 0` (or when `coupled === false` or `layer.params.simDriven === false`),
 * multiplier = `1.0` so manual sliders behave 100% intuitively with zero surprise drift.
 * As `exposureYears` advances via simulation stepping, coupled layers intensify smoothly per climate!
 */
export function computeWeatheringSimMultiplier(layerType, layerParams, sim)
{
    if (!sim || !sim.coupled || layerParams?.simDriven === false) return 1.0;
    const years = Math.max(0, Number(sim.exposureYears ?? 0));
    if (years <= 1e-4) return 1.0;

    const climate = ROCK2_WEATHERING_CLIMATES[sim.climate] || ROCK2_WEATHERING_CLIMATES.desert_thermal;
    const climateRate = climate.rates?.[layerType] ?? 1.0;
    const sensitivity = clamp(layerParams?.simSensitivity ?? 0.75, 0.0, 1.5);
    const blend = clamp(sim.couplingBlend ?? 0.65, 0.0, 1.0);

    // Smooth saturating geological exposure curve (0 -> 0, 500yr -> ~0.35, 1500yr -> ~0.72, 4000yr -> ~1.08)
    const ageProgress = 1.25 * (1.0 - Math.exp(-years / 1150.0));
    const moisture = clamp(sim.moisture ?? climate.moisture, 0.0, 1.0);
    const acid = clamp(sim.aciditySalt ?? climate.aciditySalt, 0.0, 1.0);
    const dTNorm = clamp((sim.solarDeltaT ?? climate.solarDeltaT) / 50.0, 0.25, 1.8);

    let driver = 1.0;
    if (layerType === 'thermal_crazing' || layerType === 'voronoi_cracks' || layerType === 'onion_peel')
    {
        driver = 0.45 + 0.55 * dTNorm;
    }
    else if (layerType === 'chemical_dissolution' || layerType === 'karren_flutes')
    {
        driver = 0.30 + 0.70 * moisture * (0.45 + 0.55 * acid);
    }
    else if (layerType === 'tafoni_honeycomb')
    {
        driver = 0.35 + 0.65 * acid * (0.55 + 0.45 * dTNorm);
    }
    else
    {
        driver = 0.45 + 0.30 * dTNorm + 0.25 * moisture;
    }

    return clamp(1.0 + ageProgress * climateRate * driver * sensitivity * blend, 0.35, 2.35);
}

export function compileRock2WeatheringStack(weatheringStack = [], weatheringSim = null, stackBounds = null)
{
    const list = Array.isArray(weatheringStack) ? weatheringStack : [];
    const sim = createDefaultRock2WeatheringSim(weatheringSim || {});
    stepRock2WeatheringSimulation(sim, 0);

    const hasSolo = list.some(l => l && l.enabled && l.solo);
    const b = stackBounds || { minX: -3, minY: 0, minZ: -3, maxX: 3, maxY: 4, maxZ: 3, cx: 0, cy: 2, cz: 0 };
    const spanX = Math.max(0.8, (b.maxX - b.minX) || 6.0);
    const spanY = Math.max(0.8, (b.maxY - b.minY) || 4.0);
    const spanZ = Math.max(0.8, (b.maxZ - b.minZ) || 6.0);
    const scaleS = Math.max(2.2, Math.max(spanX, spanY, spanZ));
    const fw = clamp(spanX / scaleS, 0.35, 2.5);
    const fh = clamp(spanY / scaleS, 0.30, 2.5);
    const fl = clamp(spanZ / scaleS, 0.35, 2.5);
    const sunDir = computeSunDirFromSim(sim);
    const thermalNorm = clamp((sim.solarDeltaT ?? 48) / 60.0, 0.15, 1.85);

    const compiledLayers = [];
    let maxBandIn = 0.0;
    let maxBandOut = 0.0;
    let maxExpansion = 0.0;

    for (let i = 0; i < list.length; i++)
    {
        const lyr = list[i];
        if (!lyr || !lyr.enabled) continue;
        if (hasSolo && !lyr.solo) continue;

        const spec = getRock2WeatheringSpec(lyr.type);
        const typeCode = ROCK2_WEATHERING_TYPE_CODE[spec.type] || 0;
        if (!typeCode) continue;

        const p = { ...spec.defaults, ...(lyr.params || {}) };
        const baseStrength = clamp(Number(p.strength ?? spec.defaults.strength), 0.0, 1.0);
        if (baseStrength <= 1e-4) continue;

        const simMult = computeWeatheringSimMultiplier(spec.type, p, sim);
        const effStrength = clamp(baseStrength * (0.68 + 0.32 * simMult), 0.0, 1.35);
        const seedSalt = ((Number(p.seed ?? spec.defaults.seed) | 0) & 0x7fff);

        const compiled = {
            id: lyr.id,
            name: lyr.name,
            type: spec.type,
            typeCode,
            strength: effStrength,
            rawStrength: baseStrength,
            simMult,
            seedSalt,
            params: p,
            // Effective normalized parameters shared identically by CPU & GPU
            eff: {}
        };

        if (spec.type === 'onion_peel')
        {
            const shellCount = Math.round(clamp(Number(p.shellCount ?? 4), 2, 5));
            const shellThickness = clamp(Number(p.shellThickness ?? 0.022), 0.010, 0.055) * (0.85 + 0.15 * simMult);
            const spallCoverage = clamp(Number(p.spallCoverage ?? 0.68) * (0.85 + 0.15 * simMult), 0.20, 1.25);
            const plateCrackStrength = clamp(Number(p.plateCrackStrength ?? 0.42), 0.0, 1.0);
            const undercutDepth = clamp(Number(p.undercutDepth ?? 1.15) * (0.85 + 0.15 * simMult), 0.0, 1.75);
            const coreFreshness = clamp(Number(p.coreFreshness ?? 0.78), 0.0, 1.0);
            const basalHold = clamp(Number(p.basalHold ?? 0.18), 0.0, 1.50);
            compiled.eff = { shellCount, shellThickness, spallCoverage, plateCrackStrength, undercutDepth, coreFreshness, basalHold };
            maxBandIn = Math.max(maxBandIn, Math.min(scaleS, 6.2) * shellThickness * (shellCount + 1.4));
            maxBandOut = Math.max(maxBandOut, scaleS * 0.045);
        }
        else if (spec.type === 'voronoi_cracks')
        {
            const crackScale = clamp(Number(p.crackScale ?? 1.15), 0.40, 2.60);
            const skinDepth = clamp(Number(p.skinDepth ?? 0.46) * (0.80 + 0.20 * simMult), 0.08, 1.40);
            const apertureScale = clamp(Number(p.apertureScale ?? 1.0) * (0.78 + 0.22 * simMult), 0.30, 2.60);
            const warpAmount = clamp(Number(p.warpAmount ?? 0.85), 0.0, 1.50);
            const splinterStrength = clamp(Number(p.splinterStrength ?? 0.55), 0.0, 1.0);
            const directionalBias = clamp(Number(p.directionalBias ?? 0.45), 0.0, 1.0);
            const grikeRound = clamp(Number(p.grikeRound ?? 0.12), 0.0, 1.0);
            compiled.eff = { crackScale, skinDepth, apertureScale, warpAmount, splinterStrength, directionalBias, grikeRound, thermalNorm };
            maxBandIn = Math.max(maxBandIn, skinDepth * 1.45);
            maxBandOut = Math.max(maxBandOut, scaleS * 0.04);
        }
        else if (spec.type === 'thermal_crazing')
        {
            const spacing = clamp(Number(p.spacing ?? 0.62), 0.20, 1.60);
            const skinDepth = clamp(Number(p.skinDepth ?? 0.52) * (0.80 + 0.20 * simMult), 0.08, 1.40);
            const apertureScale = clamp(Number(p.apertureScale ?? 1.05) * (0.78 + 0.22 * simMult), 0.30, 2.60);
            const directionalBias = clamp(Number(p.directionalBias ?? 0.62), 0.0, 1.0);
            const tier2Weight = clamp(Number(p.tier2Weight ?? 0.95), 0.0, 1.50);
            const grikeRound = clamp(Number(p.grikeRound ?? 0.08), 0.0, 1.0);
            const angleRad = clamp(Number(p.angleDeg ?? 22), -90, 90) * DEG2RAD;
            compiled.eff = { spacing, skinDepth, apertureScale, directionalBias, tier2Weight, grikeRound, angleRad, thermalNorm };
            maxBandIn = Math.max(maxBandIn, skinDepth * 1.45);
            maxBandOut = Math.max(maxBandOut, scaleS * 0.04);
        }
        else if (spec.type === 'basic_weathering')
        {
            const strataStrength = clamp(Number(p.strataStrength ?? 0.58), 0.0, 1.0);
            const strataFreq = clamp(Number(p.strataFreq ?? 5.2), 1.5, 12.0);
            const cragRoughness = clamp(Number(p.cragRoughness ?? 0.48), 0.0, 1.0);
            const microGrain = clamp(Number(p.microGrain ?? 0.42), 0.0, 1.0);
            const edgeSoften = clamp(Number(p.edgeSoften ?? 0.25), 0.0, 1.0);
            const strataTiltRad = clamp(Number(p.strataTiltDeg ?? 6), -35, 35) * DEG2RAD;
            const patinaStrength = clamp(Number(p.patinaStrength ?? 0.55), 0.0, 1.0);
            compiled.eff = { strataStrength, strataFreq, cragRoughness, microGrain, edgeSoften, strataTiltRad, patinaStrength };
            const dispMax = scaleS * (0.022 * strataStrength + 0.024 * cragRoughness + 0.010 * microGrain) * effStrength;
            maxBandIn = Math.max(maxBandIn, Math.max(0.18, dispMax * 3.5));
            maxBandOut = Math.max(maxBandOut, Math.max(0.16, dispMax * 3.5));
            maxExpansion = Math.max(maxExpansion, dispMax * 1.4);
        }
        else if (spec.type === 'chemical_dissolution')
        {
            const basalNotchDepth = clamp(Number(p.basalNotchDepth ?? 0.65) * (0.82 + 0.18 * simMult), 0.0, 1.35);
            const basalNotchHeight = clamp(Number(p.basalNotchHeight ?? 0.12), 0.04, 0.34);
            const cornerRound = clamp(Number(p.cornerRound ?? 0.55), 0.0, 1.0);
            const solutionPitting = clamp(Number(p.solutionPitting ?? 0.42), 0.0, 1.0);
            const stainStrength = clamp(Number(p.stainStrength ?? 0.78), 0.0, 1.0);
            const moisture = clamp(sim.moisture ?? 0.35, 0.05, 1.0);
            const acidity = clamp(sim.aciditySalt ?? 0.40, 0.05, 1.0);
            compiled.eff = { basalNotchDepth, basalNotchHeight, cornerRound, solutionPitting, stainStrength, moisture, acidity };
            maxBandIn = Math.max(maxBandIn, scaleS * 0.14);
            maxBandOut = Math.max(maxBandOut, scaleS * 0.05);
        }
        else if (spec.type === 'tafoni_honeycomb')
        {
            const cavityScale = clamp(Number(p.cavityScale ?? 1.0), 0.45, 2.40);
            const cavityDepth = clamp(Number(p.cavityDepth ?? 1.0) * (0.82 + 0.18 * simMult), 0.20, 2.10);
            const shelterBias = clamp(Number(p.shelterBias ?? 0.75), 0.0, 1.0);
            const heightMin = clamp(Number(p.heightMin ?? 0.05), 0.0, 0.45);
            const heightMax = clamp(Number(p.heightMax ?? 0.82), Math.max(heightMin + 0.12, 0.45), 1.0);
            const tier2Weight = clamp(Number(p.tier2Weight ?? 0.75), 0.0, 1.0);
            const ribThickness = clamp(Number(p.ribThickness ?? 1.0), 0.55, 1.90);
            const stainStrength = clamp(Number(p.stainStrength ?? 0.72), 0.0, 1.0);
            compiled.eff = { cavityScale, cavityDepth, shelterBias, heightMin, heightMax, tier2Weight, ribThickness, stainStrength };
            maxBandIn = Math.max(maxBandIn, scaleS * 0.10 * cavityDepth);
            maxBandOut = Math.max(maxBandOut, scaleS * 0.045);
        }
        else if (spec.type === 'karren_flutes')
        {
            const fluteFreq = clamp(Number(p.fluteFreq ?? 1.0), 0.45, 2.40);
            const fluteDepth = clamp(Number(p.fluteDepth ?? 1.0) * (0.82 + 0.18 * simMult), 0.20, 2.20);
            const rainBias = clamp(Number(p.rainBias ?? 0.80), 0.0, 1.0);
            const gnammaPans = clamp(Number(p.gnammaPans ?? 0.72), 0.0, 1.0);
            const crestSharpness = clamp(Number(p.crestSharpness ?? 1.0), 0.20, 1.50);
            const heightMin = clamp(Number(p.heightMin ?? 0.16), 0.05, 0.50);
            const stainStrength = clamp(Number(p.stainStrength ?? 0.55), 0.0, 1.0);
            compiled.eff = { fluteFreq, fluteDepth, rainBias, gnammaPans, crestSharpness, heightMin, stainStrength };
            maxBandIn = Math.max(maxBandIn, scaleS * 0.095 * fluteDepth);
            maxBandOut = Math.max(maxBandOut, scaleS * 0.045);
        }

        compiledLayers.push(compiled);
    }

    return {
        activeCount: compiledLayers.length,
        hasSolo,
        layers: compiledLayers,
        sim,
        sunDir,
        scaleS,
        center: [b.cx ?? 0.5 * (b.minX + b.maxX), b.minY ?? 0.0, b.cz ?? 0.5 * (b.minZ + b.maxZ)],
        span: [spanX, spanY, spanZ],
        dims: [fw, fh, fl],
        maxBandIn: Math.max(0.16, maxBandIn),
        maxBandOut: Math.max(0.12, maxBandOut),
        maxExpansion
    };
}

/*==========================================================================================================================================
                                     4. PURE-SDF CPU EVALUATION FOR ALL 7 WEATHERING LAYERS
===========================================================================================================================================*/

/**
 * Evaluates a single compiled Weathering & Erosion Layer on top of running SDF `dIn` & color `col`
 * using the immutable macro reference distance `dMacro`, world position `(wx, wy, wz)`, and surface normal `(nx, ny, nz)`.
 */
export function evalRock2WeatheringLayerSdf(wLayer, dIn, col, dMacro, wx, wy, wz, nx, ny, nz, ctx, state)
{
    const S = ctx.scaleS;
    const cx = ctx.center[0], baseY = ctx.center[1], cz = ctx.center[2];
    const spanY = ctx.span[1];
    const fw = ctx.dims[0], fh = ctx.dims[1], fl = ctx.dims[2];
    const lx = wx - cx;
    const ly = wy - baseY;
    const lz = wz - cz;
    const yFrac = clamp(ly / Math.max(0.5, spanY), 0.0, 1.25);
    const salt = wLayer.seedSalt;
    const strength = wLayer.strength;
    const eff = wLayer.eff;
    const sunDir = ctx.sunDir;

    let d = dIn;

    // ---------------------------------------------------------------------------------------------------------
    // (1) Global 360° Organic Multi-Shell Spheroidal Onion-Skin Exfoliation (Lipschitz-1, pinhole-free)
    //     Works across ALL 360° sides of single boulders, cliffs, arches & multi-rock formations (ZERO 1-sided bullseyes!)
    // ---------------------------------------------------------------------------------------------------------
    if (wLayer.typeCode === 1)
    {
        const exfAct = smoothstep(0.02, 0.92, strength);
        if (exfAct > 0.005)
        {
            const effS = Math.min(S, 6.2);
            const nShells = eff.shellCount;
            const hShell = effS * eff.shellThickness * (0.76 + 0.24 * exfAct);
            const totalDepth = (nShells + 1.0) * hShell;
            if (dMacro > -totalDepth && dMacro < effS * 0.06)
            {
                // 360° global domain-warped multi-lobe C1-smooth organic peel field (|∇cutMask| <= 1.0 -> zero zipper artifacts!)
                const fWarp  = 0.85 / effS;
                const fMacro = 1.55 / effS;
                const fMeso  = 2.65 / effS;

                const dwx = effS * 0.22 * scalarField3D(lx * fWarp + 1.7, ly * fWarp - 2.3, lz * fWarp + 0.9, salt + 401);
                const dwy = effS * 0.22 * scalarField3D(lx * fWarp - 3.1, ly * fWarp + 1.4, lz * fWarp - 2.7, salt + 409);
                const dwz = effS * 0.22 * scalarField3D(lx * fWarp + 2.9, ly * fWarp + 3.5, lz * fWarp - 1.3, salt + 419);

                const px = lx + dwx;
                const py = ly + dwy;
                const pz = lz + dwz;

                const nMacro = scalarField3D(px * fMacro, py * fMacro * 0.94, pz * fMacro, salt + 431);
                const nMeso  = scalarField3D(px * fMeso + 4.3, py * fMeso * 0.96 - 1.9, pz * fMeso + 2.7, salt + 443);

                // Subtle optional ground-contact calyx hold (basalHold) without collapsing shells into a single bottom cup
                const basalHold = smoothstep(0.16, 0.0, yFrac) * 0.28 * eff.basalHold;
                const crownBoost = smoothstep(0.25, 0.90, yFrac) * 0.04;

                // Amplified C1-smooth multi-lobe field spans [-0.85, +0.85] across ALL 360° faces so all 4 nested shells step organically!
                const peelBase = (0.72 * nMacro + 0.28 * nMeso) * 1.42 + crownBoost - basalHold;
                const peelShift = mix(-0.34, 0.34, clamp((eff.spallCoverage - 0.25) / 0.90, 0.0, 1.0)) * exfAct;

                // Clean large-scale curved polygonal plate joints splitting intact outer shells into natural stone slabs
                let plateWallWorld = 1.0;
                let plateMask = 0.0;
                if (eff.plateCrackStrength > 0.02)
                {
                    const pScale = 1.85 / effS;
                    const pwx = 0.22 * scalarField3D(lx * pScale * 0.55, ly * pScale * 0.55, lz * pScale * 0.55, salt + 563);
                    const pwy = 0.20 * scalarField3D(lx * pScale * 0.55 - 2.7, ly * pScale * 0.55 + 4.1, lz * pScale * 0.55, salt + 569);
                    const pwz = 0.22 * scalarField3D(lx * pScale * 0.55 + 4.8, ly * pScale * 0.55, lz * pScale * 0.55 - 3.1, salt + 571);
                    const plateClv = evalPlanarCleavage3D(lx * pScale + pwx, ly * pScale + pwy, lz * pScale + pwz, 0.72, salt + 577);
                    plateWallWorld = plateClv.wallDist / pScale;
                    plateMask = smoothstep(-0.08, 0.42, scalarField3D(lx * pScale * 0.45, ly * pScale * 0.45, lz * pScale * 0.45, salt + 587)) * eff.plateCrackStrength;
                }

                // Per-shell independent smooth sinuous break contours (`cutMask > 0` = peeled off, `cutMask < 0` = intact sheet)
                // Thresholds calibrated to `peelBase` quantiles so ALL 4 curved stone shells + corestone windows are visible 360°!
                const metricScale = effS * 0.26;
                const cutMasks = new Array(nShells);
                let prevCut = -1e9;
                for (let k = 0; k < nShells; k++)
                {
                    const tFrac = nShells > 1 ? (k / (nShells - 1)) : 0.5;
                    const shFreq = 1.75 / effS;
                    const shMeander = 0.28 * scalarField3D(
                        px * shFreq + k * 4.7,
                        py * shFreq - k * 3.1,
                        pz * shFreq + k * 2.9,
                        salt + 503 + k * 19
                    );
                    const fanGap = 0.08 + 0.16 * (0.5 + 0.5 * scalarField3D(px * (1.35 / effS) - k * 3.7, py * (1.35 / effS) + k * 2.1, pz * (1.35 / effS), salt + 541 + k * 11));
                    const baseThresh = -0.44 + tFrac * (0.86 + 0.08 * exfAct);

                    let rawCut = (peelBase + peelShift + shMeander + baseThresh) * metricScale;
                    // Physical nesting: outer shell `k` always breaks back past supporting inner shell `k-1`
                    if (k > 0) rawCut = Math.max(prevCut + fanGap * metricScale * 0.28, rawCut);
                    cutMasks[k] = rawCut;
                    prevCut = rawCut;
                }

                // Start from smooth rounded Batholith Corestone (`nShells` deep)
                let dOnion = dMacro + nShells * hShell;
                let exposedTier = 1.0;
                let undercutDark = 0.0;
                let lipHalo = 0.0;
                let plateDark = 0.0;
                let onionAge = 0.12;
                const overhangSlope = 0.38 * eff.undercutDepth;

                for (let k = 0; k < nShells; k++)
                {
                    const surfOff = (nShells - 1 - k) * hShell;
                    const dSurf = dMacro + surfOff;
                    const cutM = cutMasks[k];

                    // Monotonic quadratic depth shear: outer rim fractures crisply, base recesses inward underneath
                    // Genuine overhanging curved granite lips with ZERO sub-voxel pinholes & Lipschitz <= 1.08!
                    const shearT = clamp(-dSurf / Math.max(hShell, 1e-4), 0.0, 1.15);
                    const cutOverhang = cutM + overhangSlope * hShell * (shearT * shearT);
                    let dSlab = smax(dSurf, cutOverhang, hShell * 0.14);

                    let localPlateDark = 0.0;
                    if (plateMask > 0.02 && cutM < effS * 0.04)
                    {
                        const rimFocus = smoothstep(-effS * 0.38, 0.0, cutM) * plateMask * (0.45 + 0.25 * (k / Math.max(1, nShells - 1)));
                        const plateAp = hShell * 0.16 * rimFocus;
                        if (plateAp > 0.002)
                        {
                            const cutPlate = Math.max(plateWallWorld - plateAp, (-dSurf) - hShell * 0.85);
                            const prevSlab = dSlab;
                            dSlab = chamferSub(dSlab, cutPlate, plateAp * 0.38);
                            if (dSlab > prevSlab + 0.0005)
                            {
                                localPlateDark = smoothstep(plateAp * 2.2, 0.0, Math.max(0.0, plateWallWorld - plateAp));
                            }
                        }
                    }

                    // Strictly localized seam crease darkening ONLY right inside the tucked basal corner of shell k!
                    const inBasalCrease = smoothstep(hShell * 0.95, 0.0, Math.abs(cutM))
                                        * smoothstep(hShell * 0.68, 0.0, Math.abs(dSurf + hShell * 0.88));
                    const onLipFace = smoothstep(hShell * 0.26, 0.0, Math.abs(cutOverhang - dSlab))
                                    * smoothstep(0.32, 0.95, shearT)
                                    * smoothstep(hShell * 1.15, 0.0, Math.abs(dSurf + hShell * 0.65));
                    const localSeamDark = clamp(Math.max(inBasalCrease * 0.92, onLipFace * 0.68) * (0.40 + 0.60 * clamp(eff.undercutDepth, 0.0, 1.5)), 0.0, 1.0);

                    const onLip = smoothstep(hShell * 1.15, 0.0, Math.abs(cutM)) * smoothstep(hShell * 0.45, -hShell * 0.35, dSurf);
                    const blend = smoothstep(0.016, -0.016, dSlab - dOnion);
                    if (dSlab < dOnion) dOnion = dSlab;
                    const tFresh = (nShells - 1 - k) / Math.max(1, nShells);
                    exposedTier = mix(exposedTier, tFresh, blend);
                    onionAge = mix(onionAge, (k + 0.35) / nShells, blend);
                    // Only apply seam darkening where this shell's basal crease actually meets the rendered surface!
                    undercutDark = Math.max(undercutDark, inBasalCrease * 0.88 + localSeamDark * blend);
                    plateDark = Math.max(plateDark, localPlateDark * blend);
                    lipHalo = Math.max(lipHalo, onLip * blend);
                }

                // Preserve any prior subtractive grooves from earlier layers in the Weathering Stack
                const priorCarve = Math.max(0.0, d - dMacro);
                d = dOnion + priorCarve;

                if (state) state.shellAge = Math.min(state.shellAge, mix(1.0, onionAge, exfAct));

                // Natural bright granite/sandstone tonal progression:
                // Aged weathered outer crust (warm lichen/iron taupe) -> warm buff mid-sheets -> bright fresh corestone + crisp dark overhang crease
                if (col && (eff.coreFreshness > 0.01 || undercutDark > 0.01 || plateDark > 0.01))
                {
                    const cf = eff.coreFreshness * exfAct;
                    const microMineral = 0.036 * scalarField3D(lx * (11.5 / effS), ly * (11.5 / effS), lz * (11.5 / effS), salt + 701);
                    const outerMask = (1.0 - exposedTier) * cf;
                    const innerMask = exposedTier * cf;
                    let r = col.r * (1.0 - 0.16 * outerMask) + innerMask * 0.12 - outerMask * 0.01 + lipHalo * 0.048 * cf + microMineral;
                    let g = col.g * (1.0 - 0.19 * outerMask) + innerMask * 0.10 - outerMask * 0.025 + lipHalo * 0.016 * cf + microMineral * 0.92;
                    let b = col.b * (1.0 - 0.24 * outerMask) + innerMask * 0.07 - outerMask * 0.045 - lipHalo * 0.018 * cf + microMineral * 0.85;

                    const creaseDk = clamp(Math.max(undercutDark * 0.62, plateDark * 0.56), 0.0, 0.72);
                    if (creaseDk > 0.01)
                    {
                        r *= (1.0 - creaseDk);
                        g *= (1.0 - creaseDk);
                        b *= (1.0 - creaseDk);
                    }
                    col.r = clamp(r, 0.03, 0.96);
                    col.g = clamp(g, 0.03, 0.94);
                    col.b = clamp(b, 0.03, 0.90);
                }
            }
        }
    }

    // ---------------------------------------------------------------------------------------------------------
    // (2) Organic Domain-Warped 3D Voronoi Stress Cracks & Dendritic Splinters
    // ---------------------------------------------------------------------------------------------------------
    else if (wLayer.typeCode === 2)
    {
        const ndots = Math.max(0.0, nx * sunDir[0] + ny * sunDir[1] + nz * sunDir[2]);
        const sunGate = clamp(Math.pow(ndots, 1.25) + 0.14, 0.0, 1.0);
        const insolFactor = mix(1.0, sunGate, eff.directionalBias) * eff.thermalNorm;
        const shellAge = state ? state.shellAge : 1.0;
        const tipDepth = eff.skinDepth * clamp(0.35 + 0.65 * insolFactor, 0.20, 1.40) * (0.35 + 0.65 * shellAge);

        if (dMacro > -(tipDepth + eff.skinDepth * 0.55) && dMacro < S * 0.045)
        {
            const vTaper = Math.max(0.0, 1.0 + Math.min(0.0, d) / Math.max(0.05, tipDepth)) * shellAge;
            const vorScale = (1.35 / S) * 4.0 * eff.crackScale;
            const vx = lx * vorScale;
            const vy = ly * vorScale * 0.86;
            const vz = lz * vorScale;

            const wA = eff.warpAmount;
            const wx0 = wA * (0.38 * scalarField3D(vx * 0.55, vy * 0.55, vz * 0.55, salt + 311) +
                              0.12 * (Math.abs(scalarField3D(vx * 2.15, vy * 2.15, vz * 2.15, salt + 317)) * 2.0 - 1.0));
            const wy0 = wA * (0.36 * scalarField3D(vx * 0.55 + 5.2, vy * 0.55 - 2.8, vz * 0.55, salt + 331) +
                              0.12 * (Math.abs(scalarField3D(vx * 2.15 - 3.4, vy * 2.15, vz * 2.15, salt + 337)) * 2.0 - 1.0));
            const wz0 = wA * (0.38 * scalarField3D(vx * 0.55 - 4.1, vy * 0.55 + 6.3, vz * 0.55, salt + 347) +
                              0.12 * (Math.abs(scalarField3D(vx * 2.15, vy * 2.15 + 4.1, vz * 2.15, salt + 353)) * 2.0 - 1.0));

            const clv = evalPlanarCleavage3D(vx + wx0, vy + wy0, vz + wz0, 0.78, salt + 307);
            const worldWallDist = clv.wallDist / vorScale;

            // Balanced pinch-and-swell rock bridges across all faces (never gating off entire top/side hemispheres!)
            const vorVit = scalarField3D(vx * 0.72 - 7.1, vy * 0.72 + 3.9, vz * 0.72, salt + 367);
            const openVor = 0.28 + 0.72 * smoothstep(-0.46, 0.34, vorVit);
            const vorBridge = openVor * Math.sqrt(openVor) *
                              (0.86 + 0.42 * Math.abs(scalarField3D(vx * 2.7, vy * 2.7, vz * 2.7, salt + 379)));

            const gFlare = 1.0 + 1.25 * eff.grikeRound * smoothstep(-S * 0.05, 0.0, d);
            const surfHalfAp = (0.015 + 0.036 * strength) * eff.apertureScale * (0.55 + 0.45 * insolFactor) * (S / 6.0) * vorBridge * gFlare;
            const prevD = d;

            if (surfHalfAp > 0.0012 && vTaper > 0.001)
            {
                const halfAp = surfHalfAp * vTaper;
                const cutVor = Math.max(worldWallDist - halfAp, (-dMacro) - tipDepth);
                d = eff.grikeRound > 0.15
                    ? smax(d, -cutVor, halfAp * (0.45 + 1.45 * eff.grikeRound))
                    : chamferSub(d, cutVor, halfAp * 0.36);
            }

            if (eff.splinterStrength > 0.02 && vTaper > 0.001)
            {
                const nearPrimary = smoothstep(0.44, 0.02, clv.wallDist) * smoothstep(0.10, 0.58, vorBridge);
                if (nearPrimary > 0.04)
                {
                    const subScale = 2.35;
                    const subClv = evalPlanarCleavage3D((vx + wx0 * 1.25) * subScale, (vy + wy0 * 1.25) * subScale, (vz + wz0 * 1.25) * subScale, 0.78, salt + 389);
                    const subWallWorld = subClv.wallDist / (vorScale * subScale);
                    const subHalfAp = (0.005 + 0.015 * strength) * eff.splinterStrength * eff.apertureScale * nearPrimary * vTaper * (S / 6.0);
                    if (subHalfAp > 0.0010)
                    {
                        const cutSub = Math.max(subWallWorld - subHalfAp, (-dMacro) - tipDepth * 0.58);
                        d = chamferSub(d, cutSub, subHalfAp * 0.34);
                    }
                }
            }

            if (col && d > prevD + 0.0008)
            {
                const grooveMask = clamp((d - prevD) / Math.max(0.015, surfHalfAp * 1.1), 0.0, 1.0);
                // Darken crevice shadow & expose slightly fresher mineral tone along fissure walls
                col.r = mix(col.r, col.r * 0.42 + 0.04, grooveMask * 0.85);
                col.g = mix(col.g, col.g * 0.40 + 0.03, grooveMask * 0.85);
                col.b = mix(col.b, col.b * 0.38 + 0.02, grooveMask * 0.85);
            }
        }
    }

    // ---------------------------------------------------------------------------------------------------------
    // (3) Hierarchical 90° T-Junction Thermal Crazing Cracks (Solar ΔT + Skin Depth V-Tips)
    // ---------------------------------------------------------------------------------------------------------
    else if (wLayer.typeCode === 3)
    {
        const ndots = Math.max(0.0, nx * sunDir[0] + ny * sunDir[1] + nz * sunDir[2]);
        const sunGate = clamp(Math.pow(ndots, 1.25) + 0.14, 0.0, 1.0);
        const insolFactor = mix(1.0, sunGate, eff.directionalBias) * eff.thermalNorm;
        const shellAge = state ? state.shellAge : 1.0;
        const tipDepth = eff.skinDepth * clamp(0.32 + 0.68 * insolFactor, 0.18, 1.40) * (0.35 + 0.65 * shellAge);

        if (insolFactor > 0.02 && dMacro > -(tipDepth + eff.skinDepth * 0.55) && dMacro < S * 0.045)
        {
            const ax = Math.abs(nx), ay = Math.abs(ny), az = Math.abs(nz);
            let u0, v0, w0;
            if (ay >= ax && ay >= az)      { u0 = lx; v0 = lz; w0 = ly; }
            else if (ax >= az)             { u0 = lz; v0 = ly; w0 = lx; }
            else                           { u0 = lx; v0 = ly; w0 = lz; }

            const ca = Math.cos(eff.angleRad), sa = Math.sin(eff.angleRad);
            const u = u0 * ca - v0 * sa;
            const v = u0 * sa + v0 * ca;

            const c90 = evalHierarchical90Crazing3D(u, v, w0, eff.spacing, salt + 211);
            const vTaper = Math.max(0.0, 1.0 + Math.min(0.0, d) / Math.max(0.05, tipDepth)) * shellAge;
            const gFlare = 1.0 + 1.25 * eff.grikeRound * smoothstep(-S * 0.05, 0.0, d);
            const surfHalfAp = eff.spacing * 0.072 * strength * eff.apertureScale * insolFactor * gFlare;
            const prevD = d;

            if (surfHalfAp > 0.0014 && vTaper > 0.001)
            {
                const ap1 = surfHalfAp * c90.mod1 * vTaper;
                const ap2 = surfHalfAp * c90.mod2 * eff.tier2Weight * vTaper;
                const cut1 = c90.tier1Dist - ap1;
                const cut2 = eff.tier2Weight > 0.01 ? (c90.tier2Dist * 1.12 - ap2) : 1e6;
                const cutOrganic = Math.min(cut1, cut2);
                const effAp = Math.max(ap1, ap2);
                const cut90 = Math.max(cutOrganic, (-dMacro) - tipDepth);
                d = eff.grikeRound > 0.15
                    ? smax(d, -cut90, effAp * (0.42 + 1.45 * eff.grikeRound))
                    : chamferSub(d, cut90, effAp * 0.35);
            }

            if (col && d > prevD + 0.0008)
            {
                const grooveMask = clamp((d - prevD) / Math.max(0.014, surfHalfAp * 1.15), 0.0, 1.0);
                col.r = mix(col.r, col.r * 0.46 + 0.03, grooveMask * 0.82);
                col.g = mix(col.g, col.g * 0.42 + 0.02, grooveMask * 0.82);
                col.b = mix(col.b, col.b * 0.38 + 0.01, grooveMask * 0.82);
            }
        }
    }

    // ---------------------------------------------------------------------------------------------------------
    // (4) Basic Rock Weathering: Sedimentary Cross-Bedding Ledges, Crag Relief, Grain & Rind Patina
    // ---------------------------------------------------------------------------------------------------------
    else if (wLayer.typeCode === 4)
    {
        const band = S * 0.14;
        if (Math.abs(dMacro) < band)
        {
            const env = smoothstep(band, 0.0, Math.abs(dMacro));
            const ct = Math.cos(eff.strataTiltRad), st = Math.sin(eff.strataTiltRad);
            const bedCoord = (ly * ct + lx * st) * (eff.strataFreq / S)
                           + 0.48 * scalarField3D(lx * (1.6 / S), ly * (2.2 / S), lz * (1.6 / S), salt + 149);
            // Asymmetric stepped sedimentary strata ledges (hard cap beds protruding, softer shale recessed)
            const s1 = Math.sin(bedCoord * 6.2831853);
            const s2 = Math.sin(bedCoord * 12.5663706 + 0.7);
            const strataWave = (s1 * 0.68 + s2 * 0.32);
            const strataDisp = S * 0.022 * eff.strataStrength * strataWave * (1.0 - 0.55 * Math.abs(ny));

            const cragN = Math.abs(scalarField3D(lx * (2.2 / S), ly * (2.2 / S), lz * (2.2 / S), salt + 113)) * 2.0 - 1.0;
            const cragDisp = S * 0.020 * eff.cragRoughness * cragN;

            const grainN = scalarField3D(lx * (5.6 / S), ly * (5.6 / S), lz * (5.6 / S), salt + 127);
            const grainDisp = S * 0.0085 * eff.microGrain * grainN;

            // Spheroidal edge softening slightly pulls sharp protruding ridges inward smoothly
            const softInward = S * 0.014 * eff.edgeSoften * Math.max(0.0, 0.5 + 0.5 * cragN);

            d += (strataDisp + cragDisp + grainDisp + softInward) * strength * env;

            if (col && eff.patinaStrength > 0.01)
            {
                const pW = clamp(eff.patinaStrength * strength * env, 0.0, 0.90);
                const bandTint = 0.5 + 0.5 * strataWave;
                const upWeath = smoothstep(-0.15, 0.75, ny);
                const ironN = 0.5 + 0.5 * scalarField3D(lx * (2.8 / S), ly * (2.0 / S), lz * (2.8 / S), salt + 173);
                // Warm ochre sedimentary streaks + subtle darker weathered upper rind
                const rT = clamp(col.r * (0.86 + 0.24 * bandTint) + 0.06 * ironN - 0.06 * upWeath, 0.04, 0.96);
                const gT = clamp(col.g * (0.84 + 0.20 * bandTint) + 0.02 * ironN - 0.04 * upWeath, 0.04, 0.96);
                const bT = clamp(col.b * (0.82 + 0.14 * bandTint) - 0.04 * ironN - 0.05 * upWeath, 0.04, 0.96);
                col.r = mix(col.r, rT, pW * 0.72);
                col.g = mix(col.g, gT, pW * 0.72);
                col.b = mix(col.b, bT, pW * 0.72);
            }
        }
    }

    // ---------------------------------------------------------------------------------------------------------
    // (5) Chemical Dissolution: Basal Groundwater Undercut Notch, Acid Rounding & Solute Pitting
    // ---------------------------------------------------------------------------------------------------------
    else if (wLayer.typeCode === 5)
    {
        if (dMacro > -S * 0.14 && dMacro < S * 0.05)
        {
            const env = smoothstep(S * 0.05, -S * 0.02, dMacro) * smoothstep(-S * 0.14, -S * 0.02, dMacro);
            let stain = 0.0;

            // (a) Basal groundwater/salt-wicking concave undercut notch near rock pedestal base
            if (eff.basalNotchDepth > 0.01 && yFrac < eff.basalNotchHeight * 2.8)
            {
                const yRel = (yFrac - eff.basalNotchHeight) / Math.max(0.035, eff.basalNotchHeight * 0.72);
                const notchBell = Math.exp(-yRel * yRel);
                const bedMod = 0.76 + 0.24 * Math.sin(ly * (11.0 / S) + 1.1 * scalarField3D(lx * (1.5 / S), ly * (1.5 / S), lz * (1.5 / S), salt + 701));
                const sideGate = smoothstep(0.85, 0.15, Math.abs(ny));
                const notchRecess = S * 0.068 * eff.basalNotchDepth * strength * notchBell * bedMod * sideGate;
                d += notchRecess;
                stain = Math.max(stain, clamp(notchBell * eff.basalNotchDepth * strength, 0.0, 1.0));
            }

            // (b) Carbonic-acid corner spheroidizing & smooth dissolution dimples
            if (eff.cornerRound > 0.01 || eff.solutionPitting > 0.01)
            {
                const pitN = scalarField3D(lx * (4.2 / S), ly * (4.2 / S), lz * (4.2 / S), salt + 713);
                const pitCup = smoothstep(0.05, 0.72, pitN) * eff.solutionPitting;
                const roundRecess = S * (0.018 * eff.cornerRound * (0.45 + 0.55 * Math.max(0.0, ny)) + 0.016 * pitCup) * strength * env;
                d += roundRecess;
                stain = Math.max(stain, pitCup * 0.65 * strength);
            }

            if (col && eff.stainStrength > 0.01 && stain > 0.01)
            {
                const sW = clamp(stain * eff.stainStrength * 0.78, 0.0, 0.88);
                // Warm rust-ochre Liesegang & mineral dissolution crust stain
                col.r = mix(col.r, clamp(col.r * 0.78 + 0.16, 0.0, 0.95), sW);
                col.g = mix(col.g, clamp(col.g * 0.64 + 0.06, 0.0, 0.85), sW);
                col.b = mix(col.b, clamp(col.b * 0.48 + 0.01, 0.0, 0.72), sW);
            }
        }
    }

    // ---------------------------------------------------------------------------------------------------------
    // (6) Pure-SDF Clustered 2-Tier Honeycomb Tafoni Caves (Smooth Ellipsoidal Bowls + Thick Rounded Stone Arches)
    // ---------------------------------------------------------------------------------------------------------
    else if (wLayer.typeCode === 6)
    {
        if (dMacro > -S * 0.095 * eff.cavityDepth && dMacro < S * 0.045)
        {
            const shelterGate = mix(1.0, smoothstep(0.65, -0.05, ny), eff.shelterBias);
            const heightZone = smoothstep(eff.heightMin - 0.04, eff.heightMin + 0.06, yFrac)
                             * smoothstep(eff.heightMax + 0.08, eff.heightMax - 0.14, yFrac);
            const patchN = scalarField3D(lx * (1.15 / S), ly * (1.55 / S), lz * (1.15 / S), salt + 719);
            const colonyGate = smoothstep(-0.22 + (1.0 - Math.min(1.0, strength)) * 0.34, 0.30, patchN) * shelterGate * heightZone;

            if (colonyGate > 0.02)
            {
                let chemStain = 0.0;
                const ts1 = (4.8 / S) * eff.cavityScale;
                const twx = 0.20 * scalarField3D(lx * ts1 * 0.5, ly * ts1 * 0.5, lz * ts1 * 0.5, salt + 727);
                const twz = 0.20 * scalarField3D(lx * ts1 * 0.5 + 3.9, ly * ts1 * 0.5 - 2.4, lz * ts1 * 0.5, salt + 731);
                const tc1 = evalPlanarCleavage3D(lx * ts1 + twx, ly * ts1 * 1.38, lz * ts1 + twz, 0.58, salt + 733);

                const cellAct1 = 0.72 + 0.28 * (0.5 + 0.5 * tc1.cellRand);
                const rPit1 = (0.43 * (0.62 + 0.38 * Math.min(1.0, strength)) * cellAct1 * (0.55 + 0.45 * colonyGate)) / ts1;
                const tRib1 = (0.105 * eff.ribThickness) / ts1;
                const maxDepth1 = S * (0.022 + 0.032 * Math.min(1.2, strength)) * eff.cavityDepth * colonyGate * cellAct1;

                const dBowl1 = smax(smax((tc1.f1 / ts1) - rPit1, tRib1 - (tc1.wallDist / ts1), 0.055), (-dMacro) - maxDepth1, 0.055);
                const prevD = d;
                d = smax(d, -dBowl1, 0.045 + 0.024 * Math.min(1.0, strength));
                if (d > prevD + 0.0015) chemStain = Math.max(chemStain, clamp((d - prevD) * 14.0, 0.0, 0.92));

                if (eff.tier2Weight > 0.02)
                {
                    const ts2 = (9.0 / S) * eff.cavityScale;
                    const tc2 = evalPlanarCleavage3D(lx * ts2 - twz, ly * ts2 * 1.32, lz * ts2 + twx, 0.58, salt + 751);
                    const cellAct2 = smoothstep(-0.30, 0.25, tc2.cellRand) * eff.tier2Weight;
                    if (cellAct2 > 0.02)
                    {
                        const rPit2 = (0.40 * (0.55 + 0.45 * Math.min(1.0, strength)) * cellAct2 * colonyGate) / ts2;
                        const tRib2 = (0.105 * eff.ribThickness) / ts2;
                        const maxDepth2 = S * (0.011 + 0.017 * Math.min(1.2, strength)) * eff.cavityDepth * colonyGate * cellAct2;
                        const dBowl2 = smax(smax((tc2.f1 / ts2) - rPit2, tRib2 - (tc2.wallDist / ts2), 0.032), (-dMacro) - maxDepth2, 0.032);
                        const prevD2 = d;
                        d = smax(d, -dBowl2, 0.026 + 0.014 * Math.min(1.0, strength));
                        if (d > prevD2 + 0.001) chemStain = Math.max(chemStain, clamp((d - prevD2) * 18.0, 0.0, 0.85));
                    }
                }

                if (col && eff.stainStrength > 0.01 && chemStain > 0.01)
                {
                    const sW = clamp(chemStain * eff.stainStrength * 0.78, 0.0, 0.85);
                    col.r = mix(col.r, col.r * 0.55 + 0.14, sW);
                    col.g = mix(col.g, col.g * 0.46 + 0.06, sW);
                    col.b = mix(col.b, col.b * 0.36 + 0.02, sW);
                }
            }
        }
    }

    // ---------------------------------------------------------------------------------------------------------
    // (7) Pure-SDF Rainwater Rillenkarren Vertical Solution Flutes & Summit Gnamma Pans
    // ---------------------------------------------------------------------------------------------------------
    else if (wLayer.typeCode === 7)
    {
        if (dMacro > -S * 0.090 * eff.fluteDepth && dMacro < S * 0.045)
        {
            const rainGate = mix(1.0, smoothstep(-0.12, 0.38, ny), eff.rainBias)
                           * smoothstep(eff.heightMin - 0.05, eff.heightMin + 0.16, yFrac);
            let stain = 0.0;
            let crestMask = 0.0;

            if (rainGate > 0.01)
            {
                const kw = S * 0.018;
                const kx = lx + kw * scalarField3D(lx * (1.6 / S), ly * (0.40 / S), lz * (1.6 / S), salt + 769);
                const kz = lz + kw * scalarField3D(lx * (1.6 / S) + 4.7, ly * (0.40 / S) - 2.3, lz * (1.6 / S), salt + 773);

                const fk1 = (10.2 / S) * eff.fluteFreq;
                const fk2 = (21.5 / S) * eff.fluteFreq;
                const u1 = Math.pow(smoothstep(0.02, 0.66, Math.abs(scalarField3D(kx * fk1, ly * fk1 * 0.05, kz * fk1, salt + 787))), 1.0 / Math.max(0.35, eff.crestSharpness));
                const u2 = smoothstep(0.02, 0.66, Math.abs(scalarField3D(kx * fk2 + 2.9, ly * fk2 * 0.05, kz * fk2 - 1.7, salt + 797)));

                const depthFade = smoothstep(-S * 0.075 * eff.fluteDepth, 0.0, dMacro);
                const fluteRecess = S * (0.034 * u1 + 0.014 * u2) * eff.fluteDepth * strength * rainGate * depthFade;
                d += fluteRecess;
                crestMask = (1.0 - u1) * rainGate * Math.min(1.0, strength);
                stain = Math.max(stain, u1 * rainGate * Math.min(1.0, strength) * 0.65);
            }

            if (eff.gnammaPans > 0.02)
            {
                const benchGate = smoothstep(0.72, 0.94, ny) * smoothstep(eff.heightMin + 0.08, eff.heightMin + 0.28, yFrac);
                if (benchGate > 0.01)
                {
                    const gs = (3.8 / S) * eff.fluteFreq;
                    const gc = evalPlanarCleavage3D(lx * gs, ly * gs * 0.35, lz * gs, 0.58, salt + 809);
                    const rPan = (0.38 * (0.60 + 0.40 * Math.min(1.0, strength)) * benchGate * eff.gnammaPans) / gs;
                    const panMaxD = S * 0.025 * eff.fluteDepth * strength * eff.gnammaPans * benchGate;
                    const dPan = smax(smax((gc.f1 / gs) - rPan, (0.11 / gs) - (gc.wallDist / gs), 0.04), (-dMacro) - panMaxD, 0.035);
                    d = smax(d, -dPan, 0.032);
                    if (-dPan > -0.01) stain = Math.max(stain, 0.70 * eff.gnammaPans * benchGate);
                }
            }

            if (col && (eff.stainStrength > 0.01 || crestMask > 0.02))
            {
                const sW = clamp(stain * eff.stainStrength * 0.62, 0.0, 0.72);
                col.r = mix(col.r, col.r * 0.64, sW);
                col.g = mix(col.g, col.g * 0.66, sW);
                col.b = mix(col.b, col.b * 0.68, sW);
                if (crestMask > 0.02)
                {
                    const cW = clamp(crestMask * 0.28, 0.0, 0.35);
                    col.r = mix(col.r, clamp(col.r + 0.14, 0.0, 0.98), cW);
                    col.g = mix(col.g, clamp(col.g + 0.14, 0.0, 0.98), cW);
                    col.b = mix(col.b, clamp(col.b + 0.13, 0.0, 0.98), cW);
                }
            }
        }
    }

    return d;
}

/**
 * Evaluates the full ordered Weathering & Erosion Layer Stack on top of macro geometry SDF `dMacro`.
 * Computes surface normal via 4-tap tetrahedron gradient ONLY when inside the active weathering shell band.
 */
export function evalRock2WeatheringStackSdf(compiledWeathering, evalMacroFn, dMacro, col, wx, wy, wz)
{
    if (!compiledWeathering || compiledWeathering.activeCount <= 0) return dMacro;
    if (dMacro > compiledWeathering.maxBandOut || dMacro < -compiledWeathering.maxBandIn) return dMacro;

    // 4-tap tetrahedral normal on macro geometry SDF (only evaluated inside the thin surface band!)
    const eps = Math.max(0.02, compiledWeathering.scaleS * 0.0045);
    const d1 = evalMacroFn(wx + eps, wy - eps, wz - eps);
    const d2 = evalMacroFn(wx - eps, wy - eps, wz + eps);
    const d3 = evalMacroFn(wx - eps, wy + eps, wz - eps);
    const d4 = evalMacroFn(wx + eps, wy + eps, wz + eps);
    let nx = d1 - d2 - d3 + d4;
    let ny = -d1 - d2 + d3 + d4;
    let nz = -d1 + d2 - d3 + d4;
    const nLen = Math.hypot(nx, ny, nz);
    if (nLen > 1e-6) { nx /= nLen; ny /= nLen; nz /= nLen; }
    else { nx = 0.0; ny = 1.0; nz = 0.0; }

    let d = dMacro;
    const state = { shellAge: 1.0 };
    const layers = compiledWeathering.layers;
    for (let i = 0; i < layers.length; i++)
    {
        d = evalRock2WeatheringLayerSdf(layers[i], d, col, dMacro, wx, wy, wz, nx, ny, nz, compiledWeathering, state);
    }
    return d;
}

/*==========================================================================================================================================
                                     5. GPU RGBA32F TEXTURE PACKING FOR 60 FPS VIEWPORT
===========================================================================================================================================*/

export function packRock2WeatheringGpuBuffers(compiledWeathering)
{
    if (!compiledWeathering || compiledWeathering.activeCount <= 0)
    {
        return {
            layerCount: 0,
            texWidth: 4,
            texHeight: 1,
            layerData: new Float32Array(16),
            scaleS: 6.0,
            center: [0, 0, 0],
            span: [6, 4, 6],
            dims: [1, 1, 1],
            sunDir: [0.45, 0.70, 0.55]
        };
    }

    const layers = compiledWeathering.layers;
    const count = layers.length;
    const texWidth = 4;
    const texHeight = Math.max(1, count);
    const data = new Float32Array(texWidth * texHeight * 4);

    for (let i = 0; i < count; i++)
    {
        const w = layers[i];
        const e = w.eff;
        const base = i * texWidth * 4;

        let pA = 0, pB = 0, pC = 0, pD = 0, pE = 0, pF = 0, pG = 0, extra = 0;
        if (w.typeCode === 1)
        {
            pA = e.shellCount;
            pB = e.shellThickness;
            pC = e.spallCoverage;
            pD = e.plateCrackStrength;
            pE = e.undercutDepth;
            pF = e.coreFreshness;
            pG = e.basalHold;
        }
        else if (w.typeCode === 2)
        {
            pA = e.crackScale;
            pB = e.skinDepth;
            pC = e.apertureScale;
            pD = e.warpAmount;
            pE = e.splinterStrength;
            pF = e.directionalBias;
            pG = e.grikeRound;
            extra = e.thermalNorm;
        }
        else if (w.typeCode === 3)
        {
            pA = e.spacing;
            pB = e.skinDepth;
            pC = e.apertureScale;
            pD = e.directionalBias;
            pE = e.tier2Weight;
            pF = e.grikeRound;
            pG = e.angleRad;
            extra = e.thermalNorm;
        }
        else if (w.typeCode === 4)
        {
            pA = e.strataStrength;
            pB = e.strataFreq;
            pC = e.cragRoughness;
            pD = e.microGrain;
            pE = e.edgeSoften;
            pF = e.strataTiltRad;
            pG = e.patinaStrength;
        }
        else if (w.typeCode === 5)
        {
            pA = e.basalNotchDepth;
            pB = e.basalNotchHeight;
            pC = e.cornerRound;
            pD = e.solutionPitting;
            pE = e.stainStrength;
            pF = e.moisture;
            pG = e.acidity;
        }
        else if (w.typeCode === 6)
        {
            pA = e.cavityScale;
            pB = e.cavityDepth;
            pC = e.shelterBias;
            pD = e.heightMin;
            pE = e.heightMax;
            pF = e.tier2Weight;
            pG = e.ribThickness;
            extra = e.stainStrength;
        }
        else if (w.typeCode === 7)
        {
            pA = e.fluteFreq;
            pB = e.fluteDepth;
            pC = e.rainBias;
            pD = e.gnammaPans;
            pE = e.crestSharpness;
            pF = e.heightMin;
            pG = e.stainStrength;
        }

        // Texel 0: (typeCode, strength, pA, pB)
        data[base + 0] = w.typeCode;
        data[base + 1] = w.strength;
        data[base + 2] = pA;
        data[base + 3] = pB;
        // Texel 1: (pC, pD, pE, pF)
        data[base + 4] = pC;
        data[base + 5] = pD;
        data[base + 6] = pE;
        data[base + 7] = pF;
        // Texel 2: (pG, seedSalt, simMult, extra)
        data[base + 8] = pG;
        data[base + 9] = w.seedSalt;
        data[base + 10] = w.simMult;
        data[base + 11] = extra;
        // Texel 3: reserved for future per-layer custom tints / sim field mask flags
        data[base + 12] = 0;
        data[base + 13] = 0;
        data[base + 14] = 0;
        data[base + 15] = 0;
    }

    return {
        layerCount: count,
        texWidth,
        texHeight,
        layerData: data,
        scaleS: compiledWeathering.scaleS,
        center: compiledWeathering.center,
        span: compiledWeathering.span,
        dims: compiledWeathering.dims,
        sunDir: compiledWeathering.sunDir
    };
}
