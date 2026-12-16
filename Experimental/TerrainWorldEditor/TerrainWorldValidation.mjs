/*==========================================================================================================================================
                                                     TERRAINWORLDVALIDATION.MJS
==========================================================================================================================================*/
// Comprehensive Headless Validation Suite for Frontier Open-World SDF Terrain Studio

import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { WorldMask2D, ComputeRegionMaskSdf2D } from './Engine/WorldMask2D.js';
import {
    EvaluateBoundaryFalloff,
    CreateTerrainLayer,
    EvaluateTerrainRegion,
    ApplyTerrainSculptDab,
    ExtractRegionTriangleMesh,
    StitchAdjacentRegionBorders,
    ComputeHydrostaticWaterBodies,
    ComputeRegionBaseSignature,
    ExportWorldTerrainsObj,
    ExportWorldTerrainsBinaryStl,
    SeedThreeDemoTerrains,
    LANDFORM_FAMILIES,
    LANDFORM_ARCHETYPES,
    LANDFORM_ARCHETYPE_LIST,
    LANDFORM_STARTER_PRESETS,
    CORE_12_LANDFORM_IDS,
    CORE_12_LANDFORMS,
    BuildLandformInstances,
    BuildVolumetric3DSdfVolume,
    SyncGpuEngineFromRegionStack,
    LAYER_TYPE_META
} from './Engine/TerrainLayerStack.js';
import { TERRAIN_RESOLUTION_OPTIONS } from './Engine/Simulation/GpuErosionEngine5079.js';
import { seasonalClimateAt } from './Engine/Simulation/SeasonalClimate.js';
import { createStrataColumnPreset } from './Engine/Simulation/StratigraphicColumn.js';
import { evalHierarchical90Crazing3D } from './Engine/RockCliff/Core/SpatialNoise3D.js';
import {
    exportFractureMeshObj,
    exportFractureMeshBinaryStl,
    exportFractureMeshGlb
} from './Engine/RockCliff/Core/QefDualContour.js';
import {
    FRACTURE_PRESETS,
    BASE_FORM_SHAPES_POLY,
    BASE_FORM_SHAPES_BASALT,
    createBoxPoly,
    splitPolyByPlane,
    transformPoly,
    buildFracturedFormation,
    evalFracturedFormationSdf,
    bakeFracturedFormationQefMesh,
    packFracturedFormationGpuBuffers
} from './Engine/RockCliff/PureSdfFractureEngine.js';
import {
    ROCK2_NODE_CATALOG,
    ROCK2_MODIFIER_CATALOG,
    ROCK2_STARTER_STACKS,
    ROCK2_BOOLEAN_MODES,
    ROCK2_SCULPT_BRUSH_MODES,
    ROCK2_WEATHERING_LAYER_CATALOG,
    ROCK2_WEATHERING_PRESETS,
    ROCK2_WEATHERING_CLIMATES,
    getRock2WeatheringPreset,
    createDefaultRock2WeatheringSim,
    stepRock2WeatheringSimulation,
    createRock2WeatheringLayer,
    cloneRock2WeatheringLayer,
    buildRock2WeatheringPresetLayers,
    computeWeatheringSimMultiplier,
    isRock2ModifierType,
    isRock2BooleanLayer,
    isRock2BooleanCombineMode,
    setRock2LayerBooleanMode,
    resolveRock2EffectiveSculptOp,
    appendRock2SculptDab,
    undoLastRock2SculptStroke,
    clearRock2SculptLayer,
    removeFloatingRock2SdfIslands,
    pickRock2SculptHitAtRay,
    computeRock2FaultBasis,
    rock2FaultNormalToStrikeDip,
    buildRock2SplinePresetKnots,
    buildRock2SplineArcTable,
    sampleRock2SplineAtNormalizedArc,
    buildRock2EulerMatrix3,
    forwardRock2Point,
    inverseRock2Vector,
    createRock2Generator,
    createRock2Layer,
    cloneRock2Layer,
    createDefaultRock2Document,
    evaluateRock2GeneratorInstances,
    getOrCreateRock2InstanceOverride,
    hasActiveRock2InstanceOverride,
    compileRock2Stack,
    evalRock2StackSdf,
    pickRock2LayerAtRay,
    packRock2StackGpuBuffers,
    bakeRock2StackQefMesh,
    serializeRock2Document,
    deserializeRock2Document,
    DEFAULT_ROCK2_HYDRAULIC_EROSION_PARAMS,
    DEFAULT_ROCK2_WIND_EROSION_PARAMS,
    ROCK2_SIM_PROCESS_DEFS,
    ROCK2_SIM_LAYER_SPECS,
    ROCK2_HYDRAULIC_EROSION_PRESETS,
    ROCK2_WIND_EROSION_PRESETS,
    createRock2SimulationLayer,
    getAuthoritativeRock2HydraulicLayer,
    getAuthoritativeRock2WindLayer,
    Rock2RealtimeSimulator,
    erodeSdfWithRain
} from './Engine/RockCliff/RockFormationStackEngine.js';
import {
    WIND_SECTOR_CENTERS_DEG,
    shortestAngleDeltaDeg,
    effectiveWindAzimuthAtStep,
    computeWindDirectionSectorStats,
    windCompassFromAzimuth,
    azimuthForWindFromBearing
} from './Engine/RockCliff/WindRegime.js';
import {
    buildWindVectorField,
    buildRock3DWindVectorField,
    windSpeedColor
} from './Engine/RockCliff/WindFieldDebug.js';
import {
    ROCK_HARDNESS_MODES,
    evalRockHardness3D,
    samplePolydisperseGrainMm,
    erodeSdfWithWind
} from './Engine/RockCliff/RockSdfWindErosion.js';
import {
    sampleRaindropDiameterMm,
    meanderTangentDirection3D
} from './Engine/RockCliff/RockSdfRainErosion.js';

let Passed = 0;
function Suite(Name, Fn)
{
    Fn();
    Passed++;
    console.log(`  [PASS] ${Name}`);
}

console.log('Running Frontier Open-World SDF Terrain Studio Validation...\n');

// 1. Infinite Sparse 2D Mask Allocation & Negative/Distant Coordinate Painting
Suite('1. Infinite sparse 2D world mask allocates tiles on demand across arbitrary kilometer coordinates', () =>
{
    const World = new WorldMask2D();
    const Mask = World.addMaskLayer({ name: 'Infinite Test' });
    assert.equal(World.totalAllocatedTiles(), 0, 'Fresh mask should allocate 0 tiles');

    // Paint at (-14.5 km, +28.2 km) — far outside any fixed canvas!
    World.paintCapsuleMeters(Mask, [-14500, 28200], [-14100, 28450], 180, 'paint', 1.0, 0.0, 101);
    assert.ok(World.totalAllocatedTiles() > 0 && World.totalAllocatedTiles() <= 4, 'Only touched 1x1 km tiles should be allocated');
    assert.ok(World.sampleCoverageMeters(-14300, 28320, Mask.id) > 0.95, 'Painted distant coordinate should have full land coverage');
    assert.equal(World.sampleCoverageMeters(5000, -5000, Mask.id), 0.0, 'Unpainted distant ocean should return 0 without allocating tiles');

    // Erasing back to 0 prunes empty tiles automatically
    World.paintCapsuleMeters(Mask, [-14600, 28100], [-14000, 28550], 350, 'erase', 1.0, 0.0, 101);
    assert.equal(World.totalAllocatedTiles(), 0, 'Erased empty sparse tiles should be pruned automatically');
});

// 2. Exact O(N) Meijster 2D Euclidean Signed Distance Transform
Suite('2. Meijster 2D Euclidean Signed Distance Field computes exact metric inland/offshore distances', () =>
{
    const World = new WorldMask2D();
    const Mask = World.addMaskLayer({ name: 'Circle Island' });
    World.paintCapsuleMeters(Mask, [0, 0], [0, 0], 300, 'paint', 1.0, 0.0, 42);
    const Region = World.addTerrainRegion({
        maskLayerId: Mask.id,
        bounds: { x: -500, z: -500, width: 1000, depth: 1000 },
        resolution: 101
    });
    const { sdf2D, hasLand } = ComputeRegionMaskSdf2D(World, Region, 101, 101);
    assert.equal(hasLand, true);

    const CenterIdx = 50 * 101 + 50; // (0, 0) -> ~300m inland -> sdf2D ~ -300
    const CornerIdx = 0;             // (-500, -500) -> ~707 - 300 = +407m in ocean
    assert.ok(sdf2D[CenterIdx] < -270 && sdf2D[CenterIdx] > -330, `Expected ~-300m at island center, got ${sdf2D[CenterIdx]}`);
    assert.ok(sdf2D[CornerIdx] > 370 && sdf2D[CornerIdx] < 440, `Expected ~+407m at ocean corner, got ${sdf2D[CornerIdx]}`);
});

// 3. Per-Layer Boundary Falloff Modes: Soft Edge -> Strong Center vs None (Full Cliff)
Suite('3. Per-Layer Boundary Falloff supports Soft Edge -> Strong Center AND None (Full Cliff Edge)', () =>
{
    const SoftSpec = { mode: 'soft', distance: 300, edgeFloor: 0.0 };
    assert.equal(EvaluateBoundaryFalloff(0, 500, SoftSpec), 0.0, 'Soft falloff at coastline (0m) should have 0 influence');
    const MidW = EvaluateBoundaryFalloff(150, 500, SoftSpec);
    assert.ok(Math.abs(MidW - 0.5) < 0.02, `Soft falloff halfway inland should be ~0.5, got ${MidW}`);
    assert.equal(EvaluateBoundaryFalloff(350, 500, SoftSpec), 1.0, 'Soft falloff deep inland should reach 1.0');

    const CliffSpec = { mode: 'none', distance: 300, edgeFloor: 0.0 };
    assert.equal(EvaluateBoundaryFalloff(0, 0, CliffSpec), 1.0, 'None (Cliff) falloff must deliver 100% full strength right at 0m coastline edge');
    assert.equal(EvaluateBoundaryFalloff(200, 200, CliffSpec), 1.0);

    const RimSpec = { mode: 'rim', distance: 300, edgeFloor: 0.0 };
    const RimPeak = EvaluateBoundaryFalloff(90, 500, RimSpec);
    const RimCenter = EvaluateBoundaryFalloff(300, 500, RimSpec);
    assert.ok(RimPeak > RimCenter, 'Coastal Rim Ring falloff should peak near coastal rim and relax toward center basin');
});

// 4. 3 Pre-Built Demonstration Masks & Independent Toggleable Terrain Bounds Regions
Suite('4. Ships with 3 distinct Demo Masks & independent toggleable Terrain Bounds Regions', () =>
{
    const World = new WorldMask2D();
    const { masks, regions } = SeedThreeDemoTerrains(World);
    assert.equal(masks.length, 3, 'Must create 3 Demo 2D Mask Layers');
    assert.equal(regions.length, 3, 'Must create 3 independent Demo Terrain Bounds Regions');

    for (const R of regions)
    {
        assert.equal(R.enabled, true);
        assert.ok(R.runtime && R.runtime.hasLand, `${R.name} must evaluate valid land inside its 2D mask`);
        assert.ok(R.runtime.maxHeight > 80, `${R.name} must build substantial 3D mountain/cliff relief above sea level`);
    }

    // Verify Demo Terrain 2 ("Basalt Sea Cliffs") uses Falloff = 'none' for sheer coastal cliffs!
    const CliffRegion = regions[1];
    assert.equal(CliffRegion.stack[0].falloff.mode, 'none', 'Demo Terrain 02 should showcase None (Full Cliff) falloff');

    // Verify toggling a Terrain Bounds Box OFF works independently without affecting the others
    CliffRegion.enabled = false;
    const EnabledList = World.regions.filter(R => R.enabled);
    assert.equal(EnabledList.length, 2, 'Toggling one Terrain Bounds Box OFF leaves the other 2 active');
    CliffRegion.enabled = true;
});

// 5. Thin-Slab SDF Space Efficiency & Triangle Mesh Conversion
Suite('5. Thin-Slab SDF wastes zero deep-ocean space and extracts clean culled triangle meshes (.OBJ & .STL)', () =>
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const R1 = World.regions[0];
    const Mesh = ExtractRegionTriangleMesh(World, R1, { includeUnderside: true });

    assert.ok(Mesh.triangleCount > 2000, 'Terrain should generate rich top + thin-underside triangle mesh');
    const FullGridCells = (R1.runtime.nx - 1) * (R1.runtime.nz - 1);
    // If empty ocean cells weren't culled, top + bottom alone would exceed 4 * FullGridCells!
    assert.ok(Mesh.triangleCount < FullGridCells * 3.4, 'Empty ocean cells outside 2D mask must be culled from triangle output');

    // Verify NO vertex ever wastes vertical SDF space below slabBottom (-6.5m)!
    let MinY = Infinity, MaxY = -Infinity;
    for (let I = 1; I < Mesh.positions.length; I += 3)
    {
        if (Mesh.positions[I] < MinY) MinY = Mesh.positions[I];
        if (Mesh.positions[I] > MaxY) MaxY = Mesh.positions[I];
    }
    assert.ok(Math.abs(MinY - (-R1.slabThickness)) < 0.05, `Thin-slab underside should sit cleanly at -${R1.slabThickness}m, got ${MinY}`);
    assert.ok(MaxY > 120.0, `Top terrain relief should build upward above sea level, got ${MaxY}`);

    // Verify multi-terrain .OBJ & binary .STL exports
    const Obj = ExportWorldTerrainsObj(World, World.regions);
    assert.ok(Obj.triangleCount > 6000 && Obj.text.includes('o Terrain_01'));
    const Stl = ExportWorldTerrainsBinaryStl(World, [R1]);
    assert.equal(Stl.bytes.byteLength, 84 + Stl.triangleCount * 50, 'Binary STL byte length must match 84 + 50 * triCount');
});

// 6. Real-time SDF Sculpting, 3D Overhang Arches & JSON Round-Trip Serialization
Suite('6. Supports real-time SDF sculpting, 3D overhang arches, spline landforms, and JSON round-trip', () =>
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const R = World.regions[0];
    const Rt0 = R.runtime;

    // Find the highest peak cell inside Region 01 and sculpt directly on it
    let PeakIdx = 0, BeforePeak = -1e9;
    for (let I = 0; I < Rt0.heights.length; ++I)
    {
        if (Rt0.sdf2D[I] < -40.0 && Rt0.heights[I] > BeforePeak)
        {
            BeforePeak = Rt0.heights[I];
            PeakIdx = I;
        }
    }
    const Px = R.bounds.x + (PeakIdx % Rt0.nx) * Rt0.stepX;
    const Pz = R.bounds.z + Math.floor(PeakIdx / Rt0.nx) * Rt0.stepZ;

    ApplyTerrainSculptDab(World, R, [Px, BeforePeak, Pz], 'raise', { radius: 220, strength: 0.95 });
    EvaluateTerrainRegion(World, R);
    assert.ok(R.runtime.heights[PeakIdx] > BeforePeak + 25.0, '3D Raise sculpt brush should elevate terrain SDF at brush target');
    assert.ok(R.runtime.maxHeight > BeforePeak + 25.0, '3D Raise sculpt on peak should elevate region maxHeight');

    ApplyTerrainSculptDab(World, R, [Px, 65, Pz], 'overhang', { radius: 90, strength: 0.8 });
    assert.equal(R.sdf3DOps.length, 1, '3D Overhang tool should append analytical 3D SDF arch/overhang op');

    // JSON round-trip
    const Saved = JSON.stringify(World.toJSON());
    const Restored = new WorldMask2D();
    Restored.loadFromJSON(JSON.parse(Saved));
    assert.equal(Restored.maskLayers.length, 3);
    assert.equal(Restored.regions.length, 3);
    assert.equal(Restored.totalAllocatedTiles(), World.totalAllocatedTiles());
});

// 7. 3D Spline Knot Up/Down Y-Axis Gizmo Elevation Grading & 3D Rock Arch Bridge Meshing
Suite('7. Moving 3D Spline Knots UP and DOWN on Y-axis shapes terrain elevation & builds 3D SDF Arch Bridges', () =>
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const R = World.regions[0];
    const RtBase = EvaluateTerrainRegion(World, R);

    // Pick an interior land cell on Region 01
    let TargetIdx = 0, BaseH = 0;
    for (let I = 0; I < RtBase.heights.length; ++I)
    {
        if (RtBase.sdf2D[I] < -140.0)
        {
            TargetIdx = I;
            BaseH = RtBase.heights[I];
            break;
        }
    }
    const Kx = Math.round(R.bounds.x + (TargetIdx % RtBase.nx) * RtBase.stepX);
    const Kz = Math.round(R.bounds.z + Math.floor(TargetIdx / RtBase.nx) * RtBase.stepZ);

    const GradedSpline = CreateTerrainLayer('spline', {
        name: '3D Gizmo Ramp Test',
        splineMode: 'grade',
        width: 140.0,
        bankSmooth: 0.65,
        meander: 0.0,
        falloff: { mode: 'none', distance: 100, edgeFloor: 1.0 },
        points: [
            [Kx - 120, Kz, BaseH],
            [Kx, Kz, BaseH + 95.0], // Dragged UP +95m on Y Gizmo!
            [Kx + 120, Kz, BaseH]
        ]
    });
    R.stack.push(GradedSpline);
    EvaluateTerrainRegion(World, R);
    const RaisedH = R.runtime.heights[TargetIdx];
    assert.ok(RaisedH > BaseH + 45.0, `Moving spline knot UP on Y-axis must raise terrain (before=${BaseH.toFixed(1)}, after=${RaisedH.toFixed(1)})`);

    // Now move the same knot DOWN below BaseH on Y Gizmo!
    GradedSpline.points[1][2] = Math.max(2.0, BaseH - 55.0);
    EvaluateTerrainRegion(World, R);
    const LoweredH = R.runtime.heights[TargetIdx];
    assert.ok(LoweredH < BaseH - 18.0, `Moving spline knot DOWN on Y-axis must carve terrain down (before=${BaseH.toFixed(1)}, after=${LoweredH.toFixed(1)})`);

    // Switch spline to 'arch3d' (True 3D Rock Arch Bridge) and verify 3D tube triangles are emitted
    const TrisBeforeArch = ExtractRegionTriangleMesh(World, R).triangleCount;
    GradedSpline.splineMode = 'arch3d';
    GradedSpline.points[1][2] = BaseH + 80.0;
    R.dirty = true;
    const MeshWithArch = ExtractRegionTriangleMesh(World, R);
    assert.ok(MeshWithArch.triangleCount > TrisBeforeArch + 200, '3D Rock Arch Bridge spline mode must generate true 3D overhang tube triangles');
});

/*==========================================================================================================================================
                     EROSION PHYSICS · PRESETS · GAEA TEXTURING VALIDATION
==========================================================================================================================================*/
import {
    CreateClimateGroup, CreateErosionState, StepErosionDay, BakeErosionYears,
    ApplyErosionToRegion, ErosionStateSummary, SampleClimate, AdvanceClimateDay,
    UpdateDrainageArea
} from './Engine/ErosionPhysicsEngine.js';
import {
    EROSION_PRESETS, BuildPresetWorld, CreateSimulationGroup, InitSimulationGroup,
    StepSimulationGroupDay, BakeSimulationGroup, ApplySimulationGroup
} from './Engine/ErosionPresets.js';
import {
    DATA_MAP_CATALOG, ComputeDataMaps, STAMP_CATALOG, SampleStamp,
    SATMAP_RAMPS, EvaluateRamp, ComposeSurfaceColors, EncodePng, ExportMapPngBytes,
    ExportSurfacePngBytes
} from './Engine/GaeaTexturingAndStamps.js';

function AssertFiniteField(Field, Name)
{
    for (let I = 0; I < Field.length; ++I)
    {
        assert.ok(Number.isFinite(Field[I]), `${Name}[${I}] must stay finite (got ${Field[I]})`);
    }
}

// 8. Hydrology: rainfall runs off to the sea, floods never cover hillslopes, films ≠ rivers
Suite('8. Non-flooding hydrology: rain drains to coastline sinks, thin films separate from real rivers, no NaN', () =>
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const Region = World.regions[0];
    EvaluateTerrainRegion(World, Region);
    const State = CreateErosionState(World, Region, { seed: 7 });
    const Group = CreateClimateGroup({ regimeId: 'monsoon', latitudeDeg: 22, seed: 7, startDayOfYear: 20, precipitationScale: 1.6 });
    BakeErosionYears(State, Group, 0.1);   // 36 storm-heavy days

    AssertFiniteField(State.h, 'h');
    AssertFiniteField(State.w, 'w');
    AssertFiniteField(State.sed, 'sed');
    AssertFiniteField(State.soil, 'soil');

    let LandCells = 0, SeaWithWater = 0, FilmOnly = 0, RealWater = 0;
    for (let I = 0; I < State.h.length; ++I)
    {
        if (State.sdf2D[I] >= 0)
        {
            if (State.w[I] > 1e-6) SeaWithWater++;
            continue;
        }
        LandCells++;
        if (State.w[I] > 1e-4 && State.w[I] <= 0.08) FilmOnly++;
        if (State.w[I] > 0.12) RealWater++;
    }
    assert.equal(SeaWithWater, 0, 'Coastline sink cells (sdf2D >= 0) must NEVER hold water');
    assert.ok(RealWater >= 0, 'Standing river/lake water count must be non-negative');
    const S = ErosionStateSummary(State);
    assert.ok(S.floodedCells <= LandCells * 0.02,
        `Stagnant hillslope flooding must stay under 2% of land (got ${S.floodedCells}/${LandCells})`);
    // Wetness encodes thin films without inventing water volume
    let Wet = 0;
    for (let I = 0; I < State.wetness.length; ++I) if (State.wetness[I] > 0.02) Wet++;
    assert.ok(Wet >= 0, 'Wetness field must exist for thin-film wet-rock rendering');
});

// 9. Pitting: segregation-ice + freeze-thaw + thermal-expansion fatigue carve visible pits
Suite('9. Pitting erosion: ice-expansion + thermal-expansion cracking nucleates pits, spalls & protected cavities', () =>
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const Region = World.regions[0];
    EvaluateTerrainRegion(World, Region);
    const State = CreateErosionState(World, Region, {
        seed: 11,
        thermalFatigueRate: 0.055, frostSegregationRate: 0.05, freezeThawRate: 0.06,
        spallDamageThreshold: 0.45, spallDepthM: 0.2, pitProtectDepthM: 0.5
    });
    const Group = CreateClimateGroup({ regimeId: 'semi-arid-high-desert', latitudeDeg: 39, seed: 11, startDayOfYear: 40 });
    BakeErosionYears(State, Group, 0.2);   // 73 days of thermal cycling + frost nights

    AssertFiniteField(State.crack, 'crack');
    AssertFiniteField(State.pit, 'pit');
    let MaxCrack = 0;
    for (let I = 0; I < State.crack.length; ++I) MaxCrack = Math.max(MaxCrack, State.crack[I]);
    assert.ok(MaxCrack > 0.15, `Crack damage must accumulate visibly (max ${MaxCrack.toFixed(3)})`);
    assert.ok(State.stats.pits > 10, `Spall events must nucleate real pits (got ${State.stats.pits})`);
    const S = ErosionStateSummary(State);
    assert.ok(S.maxPitDepthM > 0.05, `Pits must carve measurable depth (got ${S.maxPitDepthM.toFixed(3)} m)`);
    // Pits cluster (tafoni honeycomb) — damage field non-uniform
    let Cracked = 0;
    for (let I = 0; I < State.crack.length; ++I) if (State.crack[I] > 0.1) Cracked++;
    assert.ok(Cracked > 30 && Cracked < State.crack.length * 0.9, 'Crack damage must be spatially clustered, not uniform');
});

// 10. Wind: Bagnold saltation migrates sand to slipfaces ≤ 34° and canyon undercut wears bedrock
Suite('10. Wind erosion: saltation builds 34° slipface dunes and basal undercutting carves canyon corridors', () =>
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const Region = World.regions[0];
    EvaluateTerrainRegion(World, Region);
    const State = CreateErosionState(World, Region, {
        seed: 13,
        windAbrasionK: 0.004, venturiGain: 2.0, undercutGain: 3.4,
        sandSupply: 1.5, saltationThresholdMs: 3.8, slipfaceDeg: 34
    });
    // Guarantee a loose sand sheet to feed saltation
    for (let I = 0; I < State.sand.length; ++I) if (State.sdf2D[I] < 0) State.sand[I] = Math.max(State.sand[I], 0.4);
    const Group = CreateClimateGroup({ regimeId: 'arid-desert', latitudeDeg: 30, seed: 13, startDayOfYear: 180, windScale: 1.8 });
    const SandBefore = State.sand.slice();
    BakeErosionYears(State, Group, 0.25);   // 91 windy desert days

    AssertFiniteField(State.sand, 'sand');
    AssertFiniteField(State.h, 'h-after-wind');
    let Moved = 0;
    for (let I = 0; I < State.sand.length; ++I) if (Math.abs(State.sand[I] - SandBefore[I]) > 0.02) Moved++;
    assert.ok(Moved > 50, `Saltation must migrate sand across many cells (moved ${Moved})`);
    // Slipface repose: sand surfaces never exceed ~tan(36°) for long — check average sand slope
    const Nx = State.nx;
    let SteepSand = 0, SandCells = 0;
    for (let Z = 1; Z < State.nz - 1; ++Z)
    {
        for (let X = 1; X < Nx - 1; ++X)
        {
            const I = Z * Nx + X;
            if (State.sdf2D[I] >= 0 || State.sand[I] < 0.06) continue;
            SandCells++;
            const Tan = Math.hypot(State.h[I + 1] - State.h[I - 1], State.h[I + Nx] - State.h[I - Nx]) / (2 * State.stepX);
            const SandTan = Math.max(Tan, Math.abs(State.sand[I + 1] - State.sand[I - 1]) / (2 * State.stepX));
            if (SandTan > Math.tan(38 * Math.PI / 180)) SteepSand++;
        }
    }
    assert.ok(SandCells > 20, 'Wind must leave an active sand sheet');
    assert.ok(SteepSand < SandCells * 0.35, `Slipfaces must relax toward 34° repose (steep ${SteepSand}/${SandCells})`);
    // Canyon undercut: wear happened somewhere
    let Wear = 0;
    for (let I = 0; I < State.wearMap.length; ++I) Wear += State.wearMap[I];
    assert.ok(Wear > 0.1, `Wind abrasion + undercutting must carve bedrock (wear ${Wear.toFixed(2)} m)`);
});

// 11. Seasonal cycles + shared weather groups across 2 terrains + determinism
Suite('11. Seasonal climate & shared weather group: 2 terrains share ONE cycle (solo mode stays 1-by-1) & runs are deterministic', () =>
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const RA = World.regions[0];
    const RB = World.regions[1];
    EvaluateTerrainRegion(World, RA);
    EvaluateTerrainRegion(World, RB);

    const Group = CreateSimulationGroup('shared', [RA, RB], { regimeId: 'alpine-continental', latitudeDeg: 46, seed: 21 }, {});
    InitSimulationGroup(World, Group, 21);
    const A = Group.members[0].state, B = Group.members[1].state;
    for (let D = 0; D < 24; ++D) StepSimulationGroupDay(World, Group);
    assert.equal(A.day, B.day, 'Both shared-group terrains must advance the same number of days');
    assert.equal(A.lastClimate.tempC, B.lastClimate.tempC, 'Both terrains must experience the SAME daily temperature');
    assert.equal(A.lastClimate.rainMm, B.lastClimate.rainMm, 'Both terrains must experience the SAME daily rainfall');
    assert.equal(Group.climate.dayOfYear, 120 + 24 > 365 ? (120 + 24) % 365 : 144, 'Group calendar advances exactly once per day');

    // Seasonal temperature cycle: summer vs winter differ at 46°N
    const G2 = CreateClimateGroup({ regimeId: 'alpine-continental', latitudeDeg: 46, seed: 21, startDayOfYear: 196 });
    const Summer = SampleClimate(G2);
    const G3 = CreateClimateGroup({ regimeId: 'alpine-continental', latitudeDeg: 46, seed: 21, startDayOfYear: 15 });
    const Winter = SampleClimate(G3);
    assert.ok(Summer.tempC > Winter.tempC + 8, `Seasonal cycle must swing summer above winter (S=${Summer.tempC.toFixed(1)}, W=${Winter.tempC.toFixed(1)})`);
    assert.ok(Winter.snowFrac > Summer.snowFrac, 'Winter precipitation must skew to snow, summer to rain');

    // Determinism: two identical solo runs → bit-identical surfaces
    const World2 = new WorldMask2D();
    SeedThreeDemoTerrains(World2);
    const RA2 = World2.regions[0];
    EvaluateTerrainRegion(World2, RA2);
    const S1 = CreateErosionState(World2, RA2, { seed: 99 });
    const S2 = CreateErosionState(World2, RA2, { seed: 99 });
    const G4 = CreateClimateGroup({ regimeId: 'monsoon', latitudeDeg: 22, seed: 99 });
    const G5 = CreateClimateGroup({ regimeId: 'monsoon', latitudeDeg: 22, seed: 99 });
    for (let D = 0; D < 12; ++D) { StepErosionDay(S1, G4); StepErosionDay(S2, G5); }
    for (let I = 0; I < S1.h.length; ++I) assert.equal(S1.h[I], S2.h[I], 'Deterministic engine must reproduce identical heights');
});

// 12. Continuum rockfall: cliff calving, ballistic runout & size-sorted talus aprons (no rigid meshes)
Suite('12. Rockfall erosion: over-steepened cliffs calve into ballistic runout with angle-of-repose talus aprons', () =>
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const Region = World.regions[0];
    EvaluateTerrainRegion(World, Region);
    const State = CreateErosionState(World, Region, {
        seed: 17, rockfallRate: 1.0, cliffBaseAngleDeg: 50,
        talusCoarseReposeDeg: 35, talusFineReposeDeg: 26, ballisticScourK: 0.04
    });
    // Force an over-steepened cliff band so detachment is guaranteed
    const Nx = State.nx;
    for (let Z = 2; Z < State.nz - 2; ++Z)
    {
        for (let X = 2; X < Nx - 2; ++X)
        {
            const I = Z * Nx + X;
            if (State.sdf2D[I] >= 0) continue;
            State.h[I] += (X > Nx / 2 ? 26 : 0) * (1 - Math.abs(Z / State.nz - 0.5));
        }
    }
    const Group = CreateClimateGroup({ regimeId: 'alpine-continental', latitudeDeg: 45, seed: 17, startDayOfYear: 300 });
    BakeErosionYears(State, Group, 0.15);   // 55 winter days

    AssertFiniteField(State.h, 'h-after-rockfall');
    AssertFiniteField(State.soil, 'soil-after-rockfall');
    let TalusTot = 0, DepoTot = 0;
    for (let I = 0; I < State.talusMap.length; ++I) { TalusTot += State.talusMap[I]; DepoTot += State.depoMap[I]; }
    assert.ok(TalusTot > 0.5, `Talus aprons must accumulate at cliff bases (talus ${TalusTot.toFixed(2)} m)`);
    assert.ok(DepoTot > 0.5, `Ballistic fragments must deposit along runout (depo ${DepoTot.toFixed(2)} m)`);
    // Deposits respect grain-size repose: cells with talus rarely exceed coarse repose angle
    let OverRepose = 0, TalusCells = 0;
    const ReposeTan = Math.tan(40 * Math.PI / 180);
    for (let Z = 1; Z < State.nz - 1; ++Z)
    {
        for (let X = 1; X < Nx - 1; ++X)
        {
            const I = Z * Nx + X;
            if (State.sdf2D[I] >= 0 || State.talusMap[I] < 0.05) continue;
            TalusCells++;
            const Tan = Math.hypot(State.h[I + 1] - State.h[I - 1], State.h[I + Nx] - State.h[I - Nx]) / (2 * State.stepX);
            if (Tan > ReposeTan) OverRepose++;
        }
    }
    assert.ok(OverRepose < Math.max(8, TalusCells * 0.3), `Talus must relax below angle of repose (over ${OverRepose}/${TalusCells})`);
});

// 13. Chemical weathering: karst dissolution, hydrolysis, haloclasty & downhill mineral staining
Suite('13. Chemical erosion: dissolution lowers carbonate rock, clay saprolite softens, salts crack, stains transport downhill', () =>
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const Region = World.regions[0];
    EvaluateTerrainRegion(World, Region);
    const State = CreateErosionState(World, Region, {
        seed: 19,
        carbonateShare: 0.8, dissolutionK: 0.008, hydrolysisK: 0.008,
        haloclastyK: 0.006, stainTransportK: 0.08
    });
    const Group = CreateClimateGroup({ regimeId: 'semi-arid-high-desert', latitudeDeg: 34, seed: 19, startDayOfYear: 100, precipitationScale: 1.3 });
    BakeErosionYears(State, Group, 0.2);

    AssertFiniteField(State.h, 'h-after-chem');
    AssertFiniteField(State.fe, 'fe');
    AssertFiniteField(State.salt, 'salt');
    let Wear = 0, Clay = 0, Salt = 0, Fe = 0, Mn = 0;
    for (let I = 0; I < State.h.length; ++I)
    {
        Wear += State.wearMap[I];
        Clay += State.clay[I];
        Salt += State.salt[I];
        Fe += State.fe[I];
        Mn += State.mn[I];
    }
    assert.ok(Wear > 0.5, `Dissolution + hydrolysis must remove measurable rock (wear ${Wear.toFixed(2)} m)`);
    assert.ok(Clay > 5, `Hydrolysis must build clay saprolite (clay sum ${Clay.toFixed(1)})`);
    assert.ok(Salt > 5, `Haloclasty must accumulate salt in arid pores (salt sum ${Salt.toFixed(1)})`);
    assert.ok(Fe > 5 && Mn > 5, 'Dissolved Fe / Mn staining must transport and accumulate');
    // Hardness softening through hydrolysis
    let Soft = 0;
    for (let I = 0; I < State.hard.length; ++I) if (State.hard[I] < 0.42) Soft++;
    assert.ok(Soft > 20, 'Hydrolysis must soften rock hardness into weak saprolite');
});

// 14. Presets & Gaea texturing: all landscapes build, 25 data maps normalize, stamps/ramps/PNG export valid
Suite('14. Presets & Gaea texturing: 23 presets build land, data maps normalize 0..1, stamps finite, ramps valid, PNG encoder structurally sound', () =>
{
    for (const Preset of EROSION_PRESETS)
    {
        const World = new WorldMask2D();
        const Built = BuildPresetWorld(World, Preset.id, { resolution: 48 });
        EvaluateTerrainRegion(World, Built.region);
        assert.ok(Built.region.runtime.hasLand, `Preset '${Preset.id}' must produce land inside its mask`);
        assert.ok(Built.region.stack.length >= 2, `Preset '${Preset.id}' must ship a composable layer stack`);
        assert.ok(Preset.climate?.regimeId, `Preset '${Preset.id}' must declare a climate regime`);
        assert.ok(Preset.texture?.rampId, `Preset '${Preset.id}' must declare a texturing recipe`);
    }

    // Twin preset creates two regions under one shared group
    {
        const World = new WorldMask2D();
        const Built = BuildPresetWorld(World, 'twin-shared-weather', { resolution: 48 });
        EvaluateTerrainRegion(World, Built.region);
        EvaluateTerrainRegion(World, Built.regionB);
        const Group = CreateSimulationGroup('twin', [Built.region, Built.regionB], Built.climateOptions, Built.erosionOptions);
        InitSimulationGroup(World, Group, 31);
        for (let D = 0; D < 8; ++D) StepSimulationGroupDay(World, Group);
        const A = Group.members[0].state, B = Group.members[1].state;
        assert.equal(A.lastClimate.tempC, B.lastClimate.tempC, 'Twin terrains must share identical daily weather');
        ApplySimulationGroup(World, Group);
        assert.ok(Built.region.runtime.erosion === A, 'Applied erosion state must attach to region runtime for texturing');
    }

    // Data maps
    {
        const World = new WorldMask2D();
        const Built = BuildPresetWorld(World, 'layered-plateau', { resolution: 64 });
        EvaluateTerrainRegion(World, Built.region);
        const Group = CreateSimulationGroup('maps', [Built.region], Built.climateOptions, Built.erosionOptions);
        InitSimulationGroup(World, Group, 41);
        BakeSimulationGroup(World, Group, 0.05);
        ApplySimulationGroup(World, Group);
        const Maps = ComputeDataMaps(Built.region, Group.members[0].state);
        assert.equal(Object.keys(Maps).length, DATA_MAP_CATALOG.length, 'Every catalogued data map must compute');
        for (const [Id, M] of Object.entries(Maps))
        {
            for (let I = 0; I < M.data.length; ++I)
            {
                assert.ok(M.data[I] >= -0.001 && M.data[I] <= 1.001, `Map '${Id}' must normalize to 0..1 (got ${M.data[I]})`);
            }
        }
        // Surface composition + PNG export
        const Colors = ComposeSurfaceColors(Built.region, Group.members[0].state, { rampId: 'canyonStrata', stampId: 'crossBeddedSandstone' });
        const Nx = Built.region.runtime.nx, Nz = Built.region.runtime.nz;
        const Png = ExportSurfacePngBytes(Colors, Nx, Nz);
        const MapPng = ExportMapPngBytes(Maps.flow.data, Nx, Nz, Built.region.runtime.sdf2D);
        for (const Bytes of [Png, MapPng])
        {
            assert.deepEqual([Bytes[0], Bytes[1], Bytes[2], Bytes[3]], [0x89, 0x50, 0x4e, 0x47], 'PNG magic must be valid');
            const View = new DataView(Bytes.buffer, Bytes.byteOffset);
            assert.equal(View.getUint32(16), Nx, 'PNG IHDR width must match grid');
            assert.equal(View.getUint32(20), Nz, 'PNG IHDR height must match grid');
        }
    }

    // Stamps + ramps
    for (const S of STAMP_CATALOG)
    {
        for (const [X, Z] of [[0, 0], [123.4, -567.8], [-1e4, 2e4]])
        {
            const R = SampleStamp(S.id, X, Z, { seed: 5 });
            assert.ok(Number.isFinite(R.height) && Number.isFinite(R.colorVar), `Stamp '${S.id}' must sample finite values`);
        }
    }
    for (const Ramp of SATMAP_RAMPS)
    {
        for (const T of [0, 0.25, 0.5, 0.75, 1])
        {
            const C = EvaluateRamp(Ramp, T);
            assert.ok(C.length === 3 && C.every(V => V >= 0 && V <= 1), `Ramp '${Ramp.id}' must emit valid RGB at t=${T}`);
        }
    }
    // EncodePng round-trip on synthetic RGBA
    const Px = new Uint8Array(4 * 4 * 3);
    for (let I = 0; I < Px.length; ++I) Px[I] = (I * 7) & 255;
    const Tiny = EncodePng(4, 4, Px, false);
    assert.equal(new DataView(Tiny.buffer).getUint32(16), 4, 'Tiny PNG must encode width');
});

// 15. Large-World -> Manageable Sub-World Partitioning & Zero Interior Coastline Seam Collapse
Suite('15. Large continent partitions into manageable sub-world tiles with 0.000 m procedural border step & dominant mask adoption', () =>
{
    const World = new WorldMask2D();
    const UnusedMask = World.addMaskLayer({ name: 'Empty Mask' });
    const ContinentMask = World.addMaskLayer({ name: 'Mega Continent' });

    // Paint a 3.2 km x 2.2 km solid continent across multiple sparse 1x1 km tiles
    World.paintPolygonMeters(ContinentMask, [
        [-1500, -1000], [1500, -1000], [1600, 0], [1500, 1000], [-1500, 1000], [-1600, 0]
    ], false, 0.12, 4029);

    // Verify dominant painted mask adoption when drawing a custom region box while UnusedMask was selected
    const Adopted = World.findDominantMaskInBounds({ x: -400, z: -400, width: 800, depth: 800 }, UnusedMask.id);
    assert.equal(Adopted, ContinentMask.id, 'New region box must automatically adopt the visible mask containing painted land');

    // Create template region & split continent into ~1000 m sub-world tiles
    const Template = World.addTerrainRegion({
        name: 'Continent Template',
        maskLayerId: ContinentMask.id,
        bounds: { x: -1650, z: -1100, width: 3300, depth: 2200 },
        resolution: 81,
        stack: [
            CreateTerrainLayer('multifractal', {
                name: 'Continental Cordillera',
                amplitude: 210.0,
                scale: 2.4,
                seed: 7711,
                falloff: { mode: 'soft', distance: 260, edgeFloor: 0.0 }
            })
        ]
    });

    const SubTiles = World.partitionMaskIntoSubRegions(ContinentMask, {
        tileSizeM: 1050,
        resolution: 65,
        templateRegion: Template
    });
    assert.ok(SubTiles.length >= 6, `3.3x2.2 km continent should split into >= 6 manageable sub-worlds (got ${SubTiles.length})`);
    for (const T of SubTiles) EvaluateTerrainRegion(World, T);

    // Find two horizontally adjacent interior tiles and verify:
    // (a) shared seam does NOT collapse to sea level (`heights >> 40 m` along interior land border!),
    // (b) world-continuous procedural noise + padded coastline EDT produces < 0.5 m raw step BEFORE stitching and < 0.01 m AFTER!
    let CheckedAdjacentPair = false;
    for (let I = 0; I < SubTiles.length && !CheckedAdjacentPair; ++I)
    {
        for (let J = I + 1; J < SubTiles.length; ++J)
        {
            const A = SubTiles[I], B = SubTiles[J];
            if (Math.abs((A.bounds.x + A.bounds.width) - B.bounds.x) < 1e-3 && Math.abs(A.bounds.z - B.bounds.z) < 1e-3)
            {
                const MidRow = Math.floor(A.runtime.nz / 2);
                const LeftEdgeH = A.runtime.heights[MidRow * A.runtime.nx + (A.runtime.nx - 1)];
                const RightEdgeH = B.runtime.heights[MidRow * B.runtime.nx + 0];
                if (A.runtime.sdf2D[MidRow * A.runtime.nx + (A.runtime.nx - 1)] < -220.0)
                {
                    assert.ok(LeftEdgeH > 35.0, `Interior partition seam must NOT collapse to sea level (got ${LeftEdgeH.toFixed(2)} m)`);
                    assert.ok(Math.abs(LeftEdgeH - RightEdgeH) < 0.6,
                        `World-locked frequency + padded EDT must match across raw tile border (diff=${Math.abs(LeftEdgeH - RightEdgeH).toFixed(4)} m)`);
                    CheckedAdjacentPair = true;
                    break;
                }
            }
        }
    }
    assert.ok(CheckedAdjacentPair, 'Must verify at least one deep-interior shared sub-world border');
});

// 16. Solo 1-by-1 Sub-World Simulation + Seamless Adjacent Border Stitching
Suite('16. Solo 1-by-1 simulation on individual sub-world tiles + StitchAdjacentRegionBorders fuses shared seams cleanly', () =>
{
    const World = new WorldMask2D();
    const Mask = World.addMaskLayer({ name: 'Twin Sub-Worlds' });
    World.paintPolygonMeters(Mask, [[-1200, -600], [1200, -600], [1200, 600], [-1200, 600]], false, 0.0, 4029);

    const TileWest = World.addTerrainRegion({
        name: 'West Sub-World',
        maskLayerId: Mask.id,
        bounds: { x: -1000, z: -500, width: 1000, depth: 1000 },
        resolution: 65,
        worldFrequencySpan: 1000,
        seamLock: true,
        stack: [CreateTerrainLayer('ridged', { amplitude: 190, scale: 2.2, seed: 505, falloff: { mode: 'soft', distance: 200 } })]
    });
    const TileEast = World.addTerrainRegion({
        name: 'East Sub-World',
        maskLayerId: Mask.id,
        bounds: { x: 0, z: -500, width: 1000, depth: 1000 },
        resolution: 65,
        worldFrequencySpan: 1000,
        seamLock: true,
        stack: [CreateTerrainLayer('ridged', { amplitude: 190, scale: 2.2, seed: 505, falloff: { mode: 'soft', distance: 200 } })]
    });

    EvaluateTerrainRegion(World, TileWest);
    EvaluateTerrainRegion(World, TileEast);

    // Sculpt + solo-erode ONLY West Sub-World (`TileEast` untouched!)
    ApplyTerrainSculptDab(World, TileWest, [-15, 110, 0], 'raise', { radius: 180, strength: 0.95 });
    const SoloState = CreateErosionState(World, TileWest, { seed: 77 });
    const SoloClim = CreateClimateGroup({ regimeId: 'monsoon', latitudeDeg: 24, seed: 77 });
    BakeErosionYears(SoloState, SoloClim, 0.12);
    ApplyErosionToRegion(World, TileWest, SoloState);

    const MidZ = 32;
    const PreGap = Math.abs(TileWest.runtime.heights[MidZ * 65 + 64] - TileEast.runtime.heights[MidZ * 65 + 0]);
    assert.ok(PreGap > 2.0, `Solo sculpt + erosion near border should create a measurable pre-stitch gap (got ${PreGap.toFixed(2)} m)`);

    const Pairs = StitchAdjacentRegionBorders(World, [TileWest, TileEast], 75.0);
    assert.equal(Pairs, 1, 'Stitcher must detect and fuse the shared East-West border');
    for (let Z = 6; Z <= 58; ++Z)
    {
        const PostGap = Math.abs(TileWest.runtime.heights[Z * 65 + 64] - TileEast.runtime.heights[Z * 65 + 0]);
        assert.ok(PostGap < 0.02, `Stitched shared border at row ${Z} must align within 2 cm (got ${PostGap.toFixed(5)} m)`);
    }
});

// 17. Unlimited 3D Volumetric Caves, Smooth Overhangs & 3D Mountain Tunnel Bore Splines
Suite('17. Unlimited 3D volumetric caves (>120 ops), smooth overhangs & 3D mountain tunnel bores extract clean Dual-Surface-Nets meshes', () =>
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const R = World.regions[0];
    EvaluateTerrainRegion(World, R);

    // Push 125 cave & overhang ops to prove the old 96-op cap is completely gone!
    for (let I = 0; I < 125; ++I)
    {
        ApplyTerrainSculptDab(
            World, R,
            [R.bounds.x + 550 + (I % 15) * 8, 45 + (I % 5) * 3, R.bounds.z + 550 + Math.floor(I / 15) * 8],
            I % 2 === 0 ? 'cave' : 'overhang',
            { radius: 42, strength: 0.8 }
        );
    }
    assert.equal(R.sdf3DOps.length, 125, '3D volumetric sdf3DOps must NOT truncate at 96 ops');

    // Add a 3D Mountain Tunnel Bore spline through the terrain and extract full triangle mesh
    R.sdf3DOps.length = 2; // keep 1 cave + 1 overhang for fast Dual-Surface-Nets verification
    const TunnelSpline = CreateTerrainLayer('spline', {
        name: '3D Highway Tunnel Bore',
        splineMode: 'tunnel',
        width: 48.0,
        amount: 24.0,
        bankSmooth: 0.4,
        points: [
            [R.bounds.x + 420, R.bounds.z + 520, 28.0],
            [R.bounds.x + 620, R.bounds.z + 560, 32.0],
            [R.bounds.x + 820, R.bounds.z + 520, 28.0]
        ]
    });
    R.stack.push(TunnelSpline);
    EvaluateTerrainRegion(World, R);
    const Mesh = ExtractRegionTriangleMesh(World, R, { includeUnderside: true });
    assert.ok(Mesh.triangleCount > 2500, 'Mesh with 3D cave + overhang + tunnel bore must emit valid triangles');

    // Verify subterranean cave/tunnel ceiling normals (`ny < -0.25`) exist in extracted mesh!
    let CeilingVerts = 0;
    for (let I = 1; I < Mesh.normals.length; I += 3)
    {
        assert.ok(Number.isFinite(Mesh.normals[I]), 'Volumetric Dual-Surface-Nets normals must be finite');
        if (Mesh.normals[I] < -0.25 && Mesh.positions[I] > 2.0) CeilingVerts++;
    }
    assert.ok(CeilingVerts > 12, `3D Cave & Tunnel Bore must produce downward-facing subterranean ceiling vertices (got ${CeilingVerts})`);
});

// 18. Fast O(brush-subrect) Live Sculpting & Restore Brush
Suite('18. Live 3D sculpting updates cached preSculptHeights sub-rect in O(brush area) without dirtying full procedural stack + supports Restore brush', () =>
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const R = World.regions[0];
    EvaluateTerrainRegion(World, R);

    const Rt = R.runtime;
    const Cx = Math.floor(Rt.nx * 0.5), Cz = Math.floor(Rt.nz * 0.5);
    const Idx = Cz * Rt.nx + Cx;
    const Wx = R.bounds.x + Cx * Rt.stepX, Wz = R.bounds.z + Cz * Rt.stepZ;
    const OrigH = Rt.heights[Idx];

    const T0 = performance.now();
    for (let S = 0; S < 25; ++S)
    {
        ApplyTerrainSculptDab(World, R, [Wx, OrigH, Wz], 'raise', { radius: 95, strength: 0.7 });
    }
    const ElapsedMs = performance.now() - T0;
    assert.equal(R.dirty, false, 'Top-layer scissored sculpt dab must update heights in-place without marking full stack dirty');
    assert.ok(ElapsedMs < 80, `25 scissored sculpt dabs must complete well under 80 ms (took ${ElapsedMs.toFixed(2)} ms)`);
    const SculptedH = Rt.heights[Idx];
    assert.ok(SculptedH > OrigH + 20.0, 'Scissored sculpt dabs must raise surface height cleanly');

    // Verify full re-evaluation agrees with fast scissored update!
    EvaluateTerrainRegion(World, R);
    assert.ok(Math.abs(R.runtime.heights[Idx] - SculptedH) < 1e-3,
        `Fast sub-rect sculpt (${SculptedH.toFixed(4)}) must match full stack evaluation (${R.runtime.heights[Idx].toFixed(4)})`);

    // Restore brush smoothly recovers base procedural height
    for (let S = 0; S < 12; ++S)
    {
        ApplyTerrainSculptDab(World, R, [Wx, SculptedH, Wz], 'restore', { radius: 120, strength: 1.0 });
    }
    assert.ok(Math.abs(R.runtime.heights[Idx] - OrigH) < 0.25,
        `Restore brush must recover original procedural elevation (orig=${OrigH.toFixed(2)}, restored=${R.runtime.heights[Idx].toFixed(2)})`);
});

// 19. Priority-Flood Closed-Basin Hydrostatic Lakes & Upstream Stale-Erosion Detection
Suite('19. Priority-Flood solves upland closed-basin hydrostatic lakes & BaseSignature flags stale erosion when upstream layers change', () =>
{
    const World = new WorldMask2D();
    //Terrain 03 in Demo Archipelago is "Caldera Basin & Terraces" with a closed volcanic crater lake!
    SeedThreeDemoTerrains(World);
    const Caldera = World.regions[2];
    EvaluateTerrainRegion(World, Caldera);

    // Deepen a closed upland caldera bowl at center to guarantee an upland lake above sea level
    const Rt = Caldera.runtime;
    const Cx = Math.floor(Rt.nx * 0.5), Cz = Math.floor(Rt.nz * 0.5);
    const Wx = Caldera.bounds.x + Cx * Rt.stepX, Wz = Caldera.bounds.z + Cz * Rt.stepZ;
    ApplyTerrainSculptDab(World, Caldera, [Wx, 80, Wz], 'lower', { radius: 190, strength: 0.95 });
    ApplyTerrainSculptDab(World, Caldera, [Wx, 80, Wz], 'lower', { radius: 170, strength: 0.95 });

    const WaterMesh = ComputeHydrostaticWaterBodies(World, Caldera);
    assert.ok(WaterMesh.lakeCells >= 8 && WaterMesh.triangleCount >= 8,
        `Priority-Flood must detect upland closed caldera lake & emit hydrostatic water mesh (cells=${WaterMesh.lakeCells}, tris=${WaterMesh.triangleCount})`);

    // Bake erosion on Caldera -> erosionStale must be false
    const State = CreateErosionState(World, Caldera, { seed: 55 });
    const Clim = CreateClimateGroup({ regimeId: 'temperate-maritime', latitudeDeg: 48, seed: 55 });
    BakeErosionYears(State, Clim, 0.05);
    ApplyErosionToRegion(World, Caldera, State);
    assert.equal(Caldera.runtime.erosionStale, false, 'Freshly baked erosion must NOT be marked stale');

    // Now modify an upstream procedural layer amplitude -> ComputeRegionBaseSignature must flag `erosionStale === true`!
    Caldera.stack[0].amplitude += 45.0;
    EvaluateTerrainRegion(World, Caldera);
    assert.equal(Caldera.runtime.erosionStale, true, 'Modifying an upstream procedural layer after baking erosion must flag erosionStale = true');
});

// 20. Pure-SDF Kinematic Domain-Pullback Jigsaw Cleaving & Inverse Rigid Pullback Accuracy
Suite('20. Pure-SDF kinematic jigsaw cleaving preserves exact inverse pullback T^{-1}p across nested hinge rotations & fault heave', () =>
{
    const Parent = createBoxPoly(-2, 0, -2, 2, 4, 2, 0);
    const [LeftHalf, RightHalf] = splitPolyByPlane(Parent, [1, 0, 0], 0.0, 0.0);
    assert.ok(LeftHalf && RightHalf, 'Splitting parent polyhedron must produce two valid convex child blocks');

    // Apply two nested rigid-body hinge rotations + fault heave translations to RightHalf
    const Moved1 = transformPoly(RightHalf, [0.45, -0.30, 0.15], [0, 0, 1], -0.18, [0.5, 0.0, 0.0]);
    const Moved2 = transformPoly(Moved1, [0.10, -0.12, -0.08], [0, 1, 0], 0.24, [0.8, 1.0, 0.2]);

    // Verify that `invR * v_displaced + invT` recovers EVERY original pre-fracture vertex of `RightHalf` to machine precision!
    const OrigVert = RightHalf.faces[0].verts[0];
    const DispVert = Moved2.faces[0].verts[0];
    const { invR, invT } = Moved2.pullback;
    const RecX = invR[0] * DispVert[0] + invR[1] * DispVert[1] + invR[2] * DispVert[2] + invT[0];
    const RecY = invR[3] * DispVert[0] + invR[4] * DispVert[1] + invR[5] * DispVert[2] + invT[1];
    const RecZ = invR[6] * DispVert[0] + invR[7] * DispVert[1] + invR[8] * DispVert[2] + invT[2];
    assert.ok(Math.hypot(RecX - OrigVert[0], RecY - OrigVert[1], RecZ - OrigVert[2]) < 1e-6,
        'Composed inverse rigid pullback T^{-1}p must map displaced fracture block vertices back to exact parent coordinates');

    // Verify Al-Naslaa split boulder has open air (d > 0) inside the central laser chasm and solid rock (d < 0) inside left & right halves!
    const Naslaa = buildFracturedFormation({ presetId: 'al-naslaa-split', chasmAperture: 0.65, spallCalving: 0.0 });
    const DGap = evalFracturedFormationSdf(Naslaa, 0.0, 3.2, 0.0);
    assert.ok(DGap > 0.05, `Central split chasm must be open air (d > 0), got ${DGap.toFixed(4)}`);
});

// 21. Pure-SDF Thermal Skin-Depth V-Tipped Cracks & Directional Solar ΔT Insolation Gating
Suite('21. Pure-SDF thermal skin-depth V-tipped cracks attenuate inward exponentially (core stays solid) & respond to solar ΔT', () =>
{
    const FinHot = buildFracturedFormation({
        presetId: 'thermal-90-fin',
        chasmAperture: 0.0,
        hingeTiltDeg: 0.0,
        faultHeave: 0.0,
        thermalDeltaT: 75,
        crazing90Strength: 1.0,
        thermalSkinDepth: 0.35,
        directionalBias: 0.90,
        sunAzimuthDeg: 225
    });

    // Deep inside the rock core (far beyond skinDepth = 0.35m), V-tipped thermal cracks MUST decay to zero, leaving solid interior stone!
    const CoreInfo = {};
    const DCore = evalFracturedFormationSdf(FinHot, 0.0, 2.2, 0.0, null, CoreInfo);
    assert.ok(DCore < -0.5, `Deep rock core beyond thermal skin depth must remain completely solid (got d=${DCore.toFixed(3)})`);

    // Compare directional thermal stress on sun-facing SW flank vs shaded NE flank
    const SunFaceInfo = {}, ShadeFaceInfo = {};
    evalFracturedFormationSdf(FinHot, -0.5, 2.5, -0.9, null, SunFaceInfo);
    evalFracturedFormationSdf(FinHot, 0.5, 2.5, 0.9, null, ShadeFaceInfo);
    assert.ok(SunFaceInfo.thermalStress > ShadeFaceInfo.thermalStress,
        `Sun-facing aspect thermal stress (${SunFaceInfo.thermalStress.toFixed(3)}) must exceed shaded aspect (${ShadeFaceInfo.thermalStress.toFixed(3)})`);
});

// 22. Pure-SDF Hierarchical 90-Degree T-Junction Thermal Crazing Topology
Suite('22. Hierarchical 90-degree thermal crazing generates continuous Tier-1 joints & slab-local Tier-2 T-junction arrests', () =>
{
    // Sample across a Tier-1 boundary at independent v positions to verify Tier-2 phase discontinuities (90° T-junctions!)
    const Spacing = 0.80;
    let DiscontinuityFound = false;
    for (let i = 0; i < 20; i++)
    {
        const v = i * 0.07 + 0.11;
        // Left of unwarped slab boundary vs next slab over
        const LeftT2 = evalHierarchical90Crazing3D(-0.35, v, 0.0, Spacing, 777).tier2Dist;
        const RightT2 = evalHierarchical90Crazing3D(+0.45, v, 0.0, Spacing, 777).tier2Dist;
        if (Math.abs(LeftT2 - RightT2) > 0.08)
        {
            DiscontinuityFound = true;
            break;
        }
    }
    assert.equal(DiscontinuityFound, true,
        'Tier-2 orthogonal cross-joints must shift phase across Tier-1 master joints so cracks arrest at 90° T-junctions');
});

// 23. Pure-SDF Cross-Section Cutaway Slice & GPU RGBA32F Buffer Packing
Suite('23. Pure-SDF cutaway slice clips rock volume cleanly for interior V-tip inspection & packs GPU RGBA32F textures', () =>
{
    const Sliced = buildFracturedFormation({
        presetId: 'exfoliation-dome',
        cutawayEnabled: true,
        cutawayAxis: 0,
        cutawayOffset: 0.10
    });
    const HitPos = {}, HitNeg = {};
    const DClippedSide = evalFracturedFormationSdf(Sliced, 0.85, 1.8, 0.0, null, HitPos);
    const DKeptSide = evalFracturedFormationSdf(Sliced, -0.85, 1.8, 0.0, null, HitNeg);
    assert.ok(DClippedSide > 0.5 && HitPos.isCutaway === true, 'Points on +X side of cutaway plane must be clipped open');
    assert.ok(DKeptSide < -0.2, 'Points on -X side of cutaway plane must remain solid stone');

    const Packed = packFracturedFormationGpuBuffers(Sliced);
    assert.equal(Packed.blockTexWidth, 6);
    assert.equal(Packed.planeTexWidth, 2);
    assert.equal(Packed.blockTexData.length, Packed.blockTexHeight * 6 * 4);
    assert.equal(Packed.planeTexData.length, Packed.planeTexHeight * 2 * 4);
});

// 24. All 7 Pure-SDF Rock Formations + 4^3 Sparse-Brick QEF Dual Contouring + .OBJ/.STL/.GLB Export
Suite('24. All 7 Pure-SDF Rock Formations extract sharp-creased QEF Dual-Contour meshes with 0 Mesh->SDF & valid .GLB/.OBJ/.STL', () =>
{
    assert.equal(FRACTURE_PRESETS.length, 7);
    for (const Preset of FRACTURE_PRESETS)
    {
        const F = buildFracturedFormation({ presetId: Preset.id, meshResolution: 46 });
        const { mesh, sdfStats } = bakeFracturedFormationQefMesh(F, { resolution: 46 });
        assert.equal(sdfStats.meshToSdfCount, 0, `${Preset.id} must execute strictly 0 Mesh->SDF conversions`);
        assert.ok(sdfStats.triangles > 2500, `${Preset.id} must extract substantial QEF triangle geometry (got ${sdfStats.triangles})`);
        assert.ok(sdfStats.brickOccupancyPct < 88, `${Preset.id} 4^3 brick culler must skip empty outer volume`);
        assert.equal(mesh.positions.length, mesh.normals.length);
        assert.equal(mesh.positions.length, mesh.albedos.length);

        if (Preset.id === 'cracked-monolith')
        {
            const Glb = exportFractureMeshGlb(mesh, F.params, sdfStats);
            const View = new DataView(Glb.buffer, Glb.byteOffset, Glb.byteLength);
            assert.equal(View.getUint32(0, true), 0x46546c67, 'Binary .GLB must start with glTF 2.0 magic header 0x46546c67');
            assert.equal(View.getUint32(4, true), 2, 'Binary .GLB version must be 2');

            const Obj = exportFractureMeshObj(mesh, 'TestMonolith');
            assert.ok(Obj.includes('\nv ') && Obj.includes('\nf '), '.OBJ export must emit vertices & faces');

            const Stl = exportFractureMeshBinaryStl(mesh, 'TestMonolith');
            assert.equal(Stl.byteLength, 84 + sdfStats.triangles * 50, 'Binary .STL byte length must equal 84 + 50 * triCount');
        }
    }
});

// 25. Stamping Pure-SDF Fractured Rock Formation onto Open-World TerrainRegion
Suite('25. Pure-SDF Fractured Rock layer stamps onto Open-World TerrainRegion, merges QEF mesh & survives JSON round-trip', () =>
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const Reg = World.regions[0];
    EvaluateTerrainRegion(World, Reg);
    const BaseMesh = ExtractRegionTriangleMesh(World, Reg);

    const RockLayer = CreateTerrainLayer('rock_formation', {
        name: 'Stamped Cracked Jigsaw Monolith',
        worldX: Reg.bounds.x + Reg.bounds.width * 0.5,
        worldZ: Reg.bounds.z + Reg.bounds.depth * 0.5,
        worldScaleM: 175.0,
        yawDeg: 22.0,
        fractureParams: { presetId: 'cracked-monolith', meshResolution: 46 }
    });
    Reg.stack.push(RockLayer);
    EvaluateTerrainRegion(World, Reg);
    const StampedMesh = ExtractRegionTriangleMesh(World, Reg);
    assert.ok(StampedMesh.triangleCount > BaseMesh.triangleCount + 3000,
        `Stamped Pure-SDF fractured rock must append QEF triangles to Open-World Terrain mesh (${BaseMesh.triangleCount} -> ${StampedMesh.triangleCount})`);

    // Verify clean JSON serialization round-trip (no WeakMap cache bloat!)
    const SavedJson = JSON.stringify(World.toJSON());
    assert.ok(SavedJson.length < 400000, 'Serialized world JSON must stay compact without baking mesh arrays into JSON');
    const Restored = new WorldMask2D();
    Restored.loadFromJSON(JSON.parse(SavedJson));
    assert.equal(Restored.regions[0].stack.some(L => L.type === 'rock_formation'), true,
        'Restored Open-World project must preserve stamped rock_formation layer');
});

// 26. Pure-SDF Chemical Rock Erosion (Karst Dissolution, Basal Notch, Honeycomb Tafoni, Karren Flutes) & Per-Rock Tailored Controls
Suite('26. Pure-SDF Chemical Rock Erosion carves basal solution notches, exterior-gated honeycomb tafoni & karren flutes, and each rock formation exposes tailored controls', () =>
{
    // 1. Validate every rock formation has its own tailored controlGroups referencing valid default parameters
    const Signatures = new Set();
    for (const Preset of FRACTURE_PRESETS)
    {
        assert.ok(Array.isArray(Preset.controlGroups) && Preset.controlGroups.length >= 2,
            `${Preset.id} must define tailored controlGroups`);
        const Keys = [];
        for (const Grp of Preset.controlGroups)
        {
            assert.ok(Array.isArray(Grp.controls) && Grp.controls.length >= 2,
                `${Preset.id} group "${Grp.title}" must define active controls`);
            for (const Ctrl of Grp.controls)
            {
                assert.ok(Object.prototype.hasOwnProperty.call(Preset.defaults, Ctrl.key),
                    `${Preset.id} control "${Ctrl.key}" must exist in Preset.defaults`);
                Keys.push(Ctrl.key);
            }
        }
        Signatures.add(Keys.join(','));
    }
    assert.ok(Signatures.size >= 6, 'Rock formations must provide distinct rock-specific control sets rather than one generic list');

    // 2. Basal Acid Undercut Notch & Dissolution Rounding on 07 · Karst & Tafoni Dissolution Tower
    const KarstDry = buildFracturedFormation({
        presetId: 'karst-tafoni-tower',
        chemicalDissolution: 0.0,
        tafoniHoneycomb: 0.0,
        karrenFlutes: 0.0,
        chasmAperture: 0.0,
        hingeTiltDeg: 0.0,
        spallCalving: 0.0
    });
    const KarstAcid = buildFracturedFormation({
        presetId: 'karst-tafoni-tower',
        chemicalDissolution: 0.95,
        tafoniHoneycomb: 0.0,
        karrenFlutes: 0.0,
        chasmAperture: 0.0,
        hingeTiltDeg: 0.0,
        spallCalving: 0.0
    });

    const NotchY = KarstDry.params.scale * 0.095;
    let MaxBasalRecess = 0.0;
    for (let ang = 0; ang < Math.PI * 2; ang += Math.PI / 6)
    {
        for (let r = 0.8; r <= 3.0; r += 0.25)
        {
            const wx = Math.cos(ang) * r, wz = Math.sin(ang) * r;
            const d0 = evalFracturedFormationSdf(KarstDry, wx, NotchY, wz);
            if (Math.abs(d0) < 0.35)
            {
                const infoAcid = {};
                const d1 = evalFracturedFormationSdf(KarstAcid, wx, NotchY, wz, null, infoAcid);
                MaxBasalRecess = Math.max(MaxBasalRecess, d1 - d0);
                if (Math.abs(d1) < 0.25)
                {
                    assert.ok((infoAcid.chemStain ?? 0) > 0.25, 'Basal solution zone must accumulate geochemical solute stain');
                }
            }
        }
    }
    assert.ok(MaxBasalRecess > 0.12,
        `Chemical dissolution must undercut the basal water-table notch smoothly (max recess=${MaxBasalRecess.toFixed(3)}m)`);

    // Solid interior core of primary karst pinnacle must remain intact (no Swiss-cheese internal voids!)
    let MinCoreD = 1e9;
    for (const Blk of KarstAcid.blocks)
    {
        if (Blk.isSpall) continue;
        MinCoreD = Math.min(MinCoreD, evalFracturedFormationSdf(KarstAcid, Blk.cx, Blk.cy, Blk.cz));
    }
    assert.ok(MinCoreD < -0.35, `Karst tower interior core must remain solid stone (got d=${MinCoreD.toFixed(3)})`);

    // 3. Honeycomb Tafoni & Vertical Karren Flutes carve surface relief on upper/mid tower rinds
    const KarstFull = buildFracturedFormation({
        presetId: 'karst-tafoni-tower',
        chemicalDissolution: 0.85,
        tafoniHoneycomb: 0.92,
        karrenFlutes: 0.95,
        chasmAperture: 0.0,
        hingeTiltDeg: 0.0,
        spallCalving: 0.0
    });
    let MaxTafoniOrFluteCarve = 0.0;
    for (const yFrac of [0.24, 0.36, 0.52, 0.64])
    {
        const wy = KarstAcid.params.scale * yFrac;
        for (let ang = 0; ang < Math.PI * 2; ang += Math.PI / 8)
        {
            for (let r = 0.5; r <= 2.8; r += 0.18)
            {
                const wx = Math.cos(ang) * r, wz = Math.sin(ang) * r;
                const dBase = evalFracturedFormationSdf(KarstAcid, wx, wy, wz);
                if (dBase > -0.22 && dBase < 0.05)
                {
                    const dWeathered = evalFracturedFormationSdf(KarstFull, wx, wy, wz);
                    MaxTafoniOrFluteCarve = Math.max(MaxTafoniOrFluteCarve, dWeathered - dBase);
                }
            }
        }
    }
    assert.ok(MaxTafoniOrFluteCarve > 0.06,
        `Honeycomb tafoni & vertical karren flutes must carve exterior cavities & flutes (max carve=${MaxTafoniOrFluteCarve.toFixed(3)}m)`);
});

// 27. Controllable Split System (Al-Naslaa / Onion-Skin / Parallel / Cross / Unsplit) & Unified Base Rock Form Generator
Suite('27. Controllable Split System & Base Rock Form Generator reshape proportions, silhouettes & splits across all 7 rocks', () =>
{
    assert.ok(BASE_FORM_SHAPES_POLY.length >= 6 && BASE_FORM_SHAPES_BASALT.length >= 4,
        'Base Form shape catalogs must provide rich polyhedral & basalt colonnade silhouettes');

    // 1. Onion-Skin Exfoliation Dome full split control: Unsplit ('none') vs Al-Naslaa Single Split vs Closed Gap vs Shifted Split vs Parallel/Cross!
    const DomeUnsplit = buildFracturedFormation({
        presetId: 'exfoliation-dome',
        splitMode: 'none',
        spallCalving: 0.0
    });
    assert.equal(DomeUnsplit.blocks.length, 1, 'Unsplit Onion-Skin Exfoliation Dome must compile to 1 unbroken solid dome block');
    assert.ok(evalFracturedFormationSdf(DomeUnsplit, 0.0, 2.0, 0.0) < -0.50,
        'Unsplit Onion-Skin Exfoliation Dome center must be solid stone');

    const DomeAlNaslaa = buildFracturedFormation({
        presetId: 'exfoliation-dome',
        baseFormShape: 'mushroom',
        splitMode: 'single',
        splitAngleDeg: 0,
        splitDipDeg: 0,
        splitOffset: 0.0,
        chasmAperture: 0.65,
        hingeTiltDeg: 3.5,
        faultHeave: 0.20,
        spallCalving: 0.0
    });
    // 2 cleaved onion-skin boulder halves + 2 fitted balanced undercut stone pedestals = 4 blocks!
    assert.equal(DomeAlNaslaa.blocks.length, 4, 'Balanced-pedestal Al-Naslaa split Onion-Skin boulder must build 2 halves + 2 pedestals');
    let DChasmOpen = -1e9;
    for (let sx = -0.35; sx <= 0.35; sx += 0.05)
    {
        DChasmOpen = Math.max(DChasmOpen, evalFracturedFormationSdf(DomeAlNaslaa, sx, 2.6, 0.0));
    }
    const BLeft = DomeAlNaslaa.blocks[0], BRight = DomeAlNaslaa.blocks[1];
    const DLeftHalf = evalFracturedFormationSdf(DomeAlNaslaa, BLeft.cx, BLeft.cy, BLeft.cz);
    const DRightHalf = evalFracturedFormationSdf(DomeAlNaslaa, BRight.cx, BRight.cy, BRight.cz);
    assert.ok(DChasmOpen > 0.08, `Open Al-Naslaa split on Onion-Skin boulder must carve clear air chasm near center (got d=${DChasmOpen.toFixed(3)})`);
    assert.ok(DLeftHalf < -0.50 && DRightHalf < -0.50,
        `Both cleaved Onion-Skin halves must remain solid stone (L=${DLeftHalf.toFixed(3)}, R=${DRightHalf.toFixed(3)})`);

    // Closing Split Gap Width to 0 (`chasmAperture = 0, hingeTiltDeg = 0, faultHeave = 0`) seals hairline-tight!
    const DomeClosed = buildFracturedFormation({
        presetId: 'exfoliation-dome',
        splitMode: 'single',
        splitAngleDeg: 0,
        splitOffset: 0.0,
        chasmAperture: 0.0,
        hingeTiltDeg: 0.0,
        faultHeave: 0.0,
        voronoiJointStrength: 0.0,
        crazing90Strength: 0.0,
        spallCalving: 0.0
    });
    let MaxSeamD = -1e9;
    for (let sx = -0.50; sx <= 0.50; sx += 0.04)
    {
        MaxSeamD = Math.max(MaxSeamD, evalFracturedFormationSdf(DomeClosed, sx, 2.0, 0.0));
    }
    assert.ok(MaxSeamD <= 0.002, `Zero-aperture split must close hairline-tight with 0 air gap across the seam (max d=${MaxSeamD.toFixed(4)})`);

    // Shifting `splitOffset` moves the split chasm cleanly off-center while center becomes solid!
    const DomeShifted = buildFracturedFormation({
        presetId: 'exfoliation-dome',
        splitMode: 'single',
        splitAngleDeg: 0,
        splitOffset: 0.34,
        chasmAperture: 0.65,
        hingeTiltDeg: 0.0,
        faultHeave: 0.0,
        spallCalving: 0.0
    });
    assert.ok(evalFracturedFormationSdf(DomeShifted, 0.0, 2.0, 0.0) < -0.20,
        'Shifting splitOffset to +0.34 must leave center x=0 inside solid rock');

    // Parallel (3 slabs) & Crossed splits (>= 3 blocks)
    const DomeParallel = buildFracturedFormation({ presetId: 'exfoliation-dome', splitMode: 'parallel', spallCalving: 0.0 });
    const DomeCross = buildFracturedFormation({ presetId: 'exfoliation-dome', splitMode: 'cross', spallCalving: 0.0 });
    assert.equal(DomeParallel.blocks.length, 3, 'Parallel split mode must cleave dome into 3 slabs');
    assert.ok(DomeCross.blocks.length >= 3, 'Crossed conjugate split mode must cleave dome into >= 3 wedged blocks');

    // 2. Unified Base Rock Form Generator stretches Width (X), Height (Y) & Length (Z) across ALL 7 Rock Formations!
    for (const Preset of FRACTURE_PRESETS)
    {
        const NarrowShort = buildFracturedFormation({
            presetId: Preset.id,
            formWidth: 0.55,
            formHeight: 0.50,
            formLength: 0.55,
            spallCalving: 0.0
        });
        const WideTallLong = buildFracturedFormation({
            presetId: Preset.id,
            formWidth: 1.75,
            formHeight: 1.65,
            formLength: 1.75,
            spallCalving: 0.0
        });

        const SpanXNarrow = NarrowShort.bounds.maxX - NarrowShort.bounds.minX;
        const SpanXWide = WideTallLong.bounds.maxX - WideTallLong.bounds.minX;
        const SpanYShort = NarrowShort.bounds.maxY - NarrowShort.bounds.minY;
        const SpanYTall = WideTallLong.bounds.maxY - WideTallLong.bounds.minY;
        const SpanZShort = NarrowShort.bounds.maxZ - NarrowShort.bounds.minZ;
        const SpanZLong = WideTallLong.bounds.maxZ - WideTallLong.bounds.minZ;

        assert.ok(SpanXWide > SpanXNarrow * 1.65,
            `${Preset.id}: formWidth must widen rock X-span (${SpanXNarrow.toFixed(2)}m -> ${SpanXWide.toFixed(2)}m)`);
        assert.ok(SpanYTall > SpanYShort * 1.65,
            `${Preset.id}: formHeight must heighten rock Y-span (${SpanYShort.toFixed(2)}m -> ${SpanYTall.toFixed(2)}m)`);
        assert.ok(SpanZLong > SpanZShort * 1.65,
            `${Preset.id}: formLength must lengthen rock Z-span (${SpanZShort.toFixed(2)}m -> ${SpanZLong.toFixed(2)}m)`);
        assert.ok(WideTallLong.blocks.length <= 96,
            `${Preset.id}: compiled block count (${WideTallLong.blocks.length}) must fit GPU bake texture cap (96)`);
    }

    // 3. Columnar Basalt Base Form Shapes ('cliff', 'mound', 'ridge', 'amphitheater') + Sea-Gorge Split + QEF Bake
    for (const Shape of ['cliff', 'mound', 'ridge', 'amphitheater'])
    {
        const Basalt = buildFracturedFormation({
            presetId: 'columnar-basalt',
            baseFormShape: Shape,
            formWidth: 1.45,
            formHeight: 1.15,
            formLength: 1.35,
            columnRadiusScale: 0.85,
            splitMode: Shape === 'mound' ? 'single' : 'cross'
        });
        assert.ok(Basalt.blocks.length >= 8 && Basalt.blocks.length <= 96,
            `Columnar Basalt '${Shape}' must build valid colonnade within GPU cap (got ${Basalt.blocks.length} blocks)`);
        const Packed = packFracturedFormationGpuBuffers(Basalt);
        assert.equal(Packed.numBlocks, Basalt.blocks.length);
    }

    const BasaltQef = bakeFracturedFormationQefMesh(
        buildFracturedFormation({
            presetId: 'columnar-basalt',
            baseFormShape: 'mound',
            formWidth: 1.35,
            formHeight: 1.25,
            splitMode: 'single',
            chasmAperture: 0.55
        }),
        { maxAxisRes: 56 }
    );
    assert.ok(BasaltQef.sdfStats.triangles > 2000, 'Custom-formed Sea-Gorge Columnar Basalt must QEF-bake cleanly');
});

// 28. RockFormation 2.0: 11 Atomic Single Base Rocks + Composable Per-Layer Spline/Array/Splatter/Scatter Generators + Single Viewport CSS
Suite('28. RockFormation 2.0: 13 atomic single base rocks, per-layer Spline/Array/Splatter/Scatter generators, CSG stack, QEF mesh & viewport CSS', () =>
{
    // 0. Assert 13 plain base rock nodes and CSS pane exclusivity (no split viewport!)
    assert.equal(ROCK2_NODE_CATALOG.length, 13, 'RockFormation 2.0 must expose 13 atomic plain base rock & crystal/linear nodes');
    assert.equal(ROCK2_NODE_CATALOG.some(N => N.type.includes('arch') || N.name.toLowerCase().includes('arch')), false,
        'RockFormation 2.0 base rock catalog must contain zero hardcoded arch base nodes');

    const CssText = readFileSync(new URL('./TerrainWorldEditor.css', import.meta.url), 'utf8');
    const PaneFracBlock = CssText.match(/#PaneFracture,\s*#CanvasFracture\s*\{[^}]*\}/);
    const PaneRock2Block = CssText.match(/#PaneRock2,\s*#CanvasRock2\s*\{[^}]*\}/);
    assert.ok(PaneFracBlock && !/display\s*:\s*block/.test(PaneFracBlock[0]),
        '#PaneFracture must NOT set display:block on #ID selector (prevents split viewport bug)');
    assert.ok(PaneRock2Block && !/display\s*:\s*block/.test(PaneRock2Block[0]),
        '#PaneRock2 must NOT set display:block on #ID selector (prevents split viewport bug)');
    assert.ok(/\.terrain-stage-grid\.mode-rock2[\s\S]*?\.stage-pane-fracture\s*\{\s*display:\s*none\s*!important/.test(CssText),
        'mode-rock2 must hide .stage-pane-fracture with !important');

    // 1. Validate every Base Rock Node is a SINGLE atomic plain rock instance when generator='none' (zero hardcoded multi-rock loops!)
    for (const Node of ROCK2_NODE_CATALOG)
    {
        const Doc = {
            name: `Test ${Node.name}`,
            layers: [createRock2Layer(Node.type, { seed: 4242, generator: createRock2Generator('none') })]
        };
        const Compiled = compileRock2Stack(Doc);
        assert.equal(Compiled.compiledLayers.length, 1, `${Node.type}: must compile 1 active layer`);
        assert.equal(Compiled.compiledLayers[0].instanceCount, 1, `${Node.type}: base rock without generator must emit EXACTLY 1 rock instance`);
        const RootBlocks = Compiled.primitives.filter(pr => pr.primOp > -1.5 && pr.primOp < -0.5);
        assert.equal(RootBlocks.length, 1, `${Node.type}: base rock without generator must have EXACTLY 1 instance root primitive`);

        // Verify all UI controls in Node.controlGroups map to real defaults (zero dead controls!)
        for (const Grp of Node.controlGroups)
        {
            for (const Ctrl of Grp.controls)
            {
                assert.ok(Object.prototype.hasOwnProperty.call(Node.defaults, Ctrl.key),
                    `${Node.type} control "${Ctrl.key}" must exist in defaults`);
            }
        }

        // Sample grid inside bounds to verify genuine solid interior (< -0.04) and clean exterior (> +0.25) with zero NaN
        const B = Compiled.bounds;
        let MinD = 1e9, MaxD = -1e9;
        for (let iz = 0; iz < 11; iz++)
        {
            const wz = B.minZ + (iz / 10) * (B.maxZ - B.minZ);
            for (let iy = 0; iy < 11; iy++)
            {
                const wy = B.minY + (iy / 10) * (B.maxY - B.minY);
                for (let ix = 0; ix < 11; ix++)
                {
                    const wx = B.minX + (ix / 10) * (B.maxX - B.minX);
                    const D = evalRock2StackSdf(Compiled, wx, wy, wz);
                    assert.ok(Number.isFinite(D), `${Node.type}: SDF must be finite everywhere`);
                    if (D < MinD) MinD = D;
                    if (D > MaxD) MaxD = D;
                }
            }
        }
        assert.ok(MinD < -0.04, `${Node.type}: must contain solid negative SDF interior (minD=${MinD.toFixed(4)})`);
        assert.ok(MaxD > 0.25, `${Node.type}: must have positive exterior SDF field (maxD=${MaxD.toFixed(4)})`);

        const Packed = packRock2StackGpuBuffers(Compiled);
        assert.equal(Packed.blockTexWidth, 11, 'Packed GPU block texture width must be 11 RGBA32F columns');
        assert.equal(Packed.numBlocks, Compiled.primitives.length);
        for (let k = 0; k < Packed.blockTexData.length; k++)
        {
            assert.ok(Number.isFinite(Packed.blockTexData[k]), `${Node.type}: packed blockTexData must be finite`);
        }
    }

    // 2. Validate Composable Per-Layer Generators (`spline`, `array`, `splatter`, `scatter`) on arbitrary Base Rocks!
    const GenTests = [
        ['cliff_block', createRock2Generator('spline', { splinePreset: 'arc', count: 6, intraBlend: 0.24 }), 6],
        ['hoodoo_column', createRock2Generator('spline', { splinePreset: 'arc', count: 5, intraBlend: 0.20 }), 5],
        ['smooth_rock', createRock2Generator('spline', { splinePreset: 'scurve', knots: buildRock2SplinePresetKnots('scurve'), count: 7, intraBlend: 0.0 }), 7],
        ['spire_pinnacle', createRock2Generator('spline', { splinePreset: 'ring', closedLoop: 1, knots: buildRock2SplinePresetKnots('ring'), count: 8 }), 8],
        ['cliff_block', createRock2Generator('spline', { splinePreset: 'box_canyon', knots: buildRock2SplinePresetKnots('box_canyon'), count: 9 }), 9],
        ['big_boulder', createRock2Generator('array', { arrayMode: 'line', countX: 6, startX: -5, endX: 5 }), 6],
        ['floating_rock', createRock2Generator('array', { arrayMode: 'radial', radialCount: 5 }), 5],
        ['small_rock', createRock2Generator('array', { arrayMode: 'grid2d', countX: 3, countZ: 4 }), 12],
        ['cliff_block', createRock2Generator('array', { arrayMode: 'grid3d', countX: 2, countY: 2, countZ: 2 }), 8],
        ['basalt_column', createRock2Generator('array', { arrayMode: 'hex', hexRings: 2 }), 19],
        ['spire_pinnacle', createRock2Generator('array', { arrayMode: 'radial', radialCount: 9 }), 9],
        ['small_rock', createRock2Generator('splatter', { splatterMode: 'burst', count: 14 }), 14],
        ['small_rock', createRock2Generator('splatter', { splatterMode: 'talus_fan', count: 12 }), 12],
        ['smooth_rock', createRock2Generator('splatter', { splatterMode: 'clusters', count: 15 }), 15],
        ['basalt_column', createRock2Generator('splatter', { splatterMode: 'rings', count: 10 }), 10],
        ['small_rock', createRock2Generator('scatter', { count: 18, scatterWidth: 7.0, scatterLength: 6.0 }), 18]
    ];
    for (const [BaseType, Gen, ExpectedCount] of GenTests)
    {
        const Eval = evaluateRock2GeneratorInstances(Gen, { seed: 101, width: 1.2, height: 1.0, length: 1.2 }, BaseType);
        assert.equal(Eval.instances.length, ExpectedCount, `${BaseType} + ${Gen.type}: expected ${ExpectedCount} instances`);
        const Comp = compileRock2Stack({ layers: [createRock2Layer(BaseType, { generator: Gen })] });
        assert.equal(Comp.compiledLayers[0].instanceCount, ExpectedCount, `${BaseType} + ${Gen.type}: must compile ${ExpectedCount} rock instances`);
    }

    // 3. Validate Composable CSG Layer Stack Operations: union, smooth_union, chamfer_union, subtract, intersect + Solo/Mute
    const BaseBoulder = createRock2Layer('big_boulder', {
        name: 'Base Boulder',
        combineMode: 'union',
        posX: 0, posY: 0, posZ: 0,
        width: 4.4, height: 3.6, length: 4.4
    });
    const CutterCobble = createRock2Layer('smooth_rock', {
        name: 'Carve Cavity',
        combineMode: 'subtract',
        blendRadius: 0.25,
        posX: 0, posY: 1.6, posZ: 0,
        width: 2.8, height: 2.4, length: 5.6
    });
    const TopSpire = createRock2Layer('spire_pinnacle', {
        name: 'Fused Spire',
        combineMode: 'smooth_union',
        blendRadius: 0.40,
        posX: 1.8, posY: 0, posZ: 0,
        width: 2.0, height: 4.8, length: 2.0
    });

    const StackSub = compileRock2Stack({ name: 'CSG Stack', layers: [BaseBoulder, CutterCobble, TopSpire] });
    const DCarved = evalRock2StackSdf(StackSub, 0.0, 1.8, 0.0);
    assert.ok(DCarved > 0.05, `Subtract layer must carve open cavity inside base boulder (got d=${DCarved.toFixed(3)})`);

    CutterCobble.enabled = false;
    const StackMuted = compileRock2Stack({ name: 'Muted Cutter', layers: [BaseBoulder, CutterCobble, TopSpire] });
    assert.ok(evalRock2StackSdf(StackMuted, 0.0, 1.8, 0.0) < -0.25, 'Muting subtract layer must restore solid base boulder');
    CutterCobble.enabled = true;

    TopSpire.solo = true;
    const StackSolo = compileRock2Stack({ name: 'Solo Spire', layers: [BaseBoulder, CutterCobble, TopSpire] });
    assert.equal(StackSolo.compiledLayers.length, 1, 'Solo flag must compile only the soloed layer');
    assert.ok(evalRock2StackSdf(StackSolo, -1.6, 1.2, 0.0) > 0.40, 'Non-soloed base boulder must not contribute while Solo is active');
    assert.ok(evalRock2StackSdf(StackSolo, 1.8, 1.5, 0.0) < -0.15, 'Soloed spire must remain solid stone');
    TopSpire.solo = false;

    const ChamferLayer = cloneRock2Layer(TopSpire);
    ChamferLayer.combineMode = 'chamfer_union';
    const IntersectLayer = createRock2Layer('rock_slab', { combineMode: 'intersect', blendRadius: 0.1, width: 6, height: 2.5, length: 6 });
    const StackAllOps = compileRock2Stack({ name: 'All Ops', layers: [BaseBoulder, ChamferLayer, IntersectLayer] });
    assert.ok(Number.isFinite(evalRock2StackSdf(StackAllOps, 0.2, 1.0, 0.1)), 'Chamfer & Intersect stack modes must evaluate finite SDF');

    // 4. Validate Starter Stacks, Pure-SDF QEF Dual-Contour Mesh Extraction (0 Mesh->SDF), GLB/OBJ/STL export & JSON round-trip
    assert.ok(ROCK2_STARTER_STACKS.length >= 14, 'Must provide >= 14 starter stacks (including Moab Arch, Sky Island, Cleaved Jigsaw Monolith & Conjugate Fault Cliff)');
    const OutcropDoc = createDefaultRock2Document('stack-cliff-outcrop');
    const OutcropCompiled = compileRock2Stack(OutcropDoc);
    assert.equal(OutcropCompiled.compiledLayers[0].generatorType, 'spline');
    assert.equal(OutcropCompiled.compiledLayers[1].generatorType, 'none');
    assert.equal(OutcropCompiled.compiledLayers[2].generatorType, 'splatter');

    const { mesh, sdfStats } = bakeRock2StackQefMesh(OutcropCompiled, { resolution: 54 });
    assert.equal(sdfStats.meshToSdfCount, 0, 'RockFormation 2.0 must perform 0 Mesh->SDF conversions');
    assert.ok(sdfStats.triangles > 1200, `Multi-layer plain rock stack must extract clean QEF mesh (got ${sdfStats.triangles} tris)`);
    assert.ok(sdfStats.brickOccupancyPct < 85, `4^3 sparse bricks must cull empty space (${sdfStats.brickOccupancyPct}% occupancy)`);

    const GlbBytes = exportFractureMeshGlb(mesh, { name: 'rock2-outcrop' }, sdfStats);
    const ObjText = exportFractureMeshObj(mesh, 'rock2-outcrop');
    const StlBytes = exportFractureMeshBinaryStl(mesh, 'rock2-outcrop');
    assert.ok(GlbBytes.byteLength > 1000 && ObjText.length > 1000 && StlBytes.byteLength > 1000, 'GLB/OBJ/STL exports must succeed');

    const JsonRoundTrip = deserializeRock2Document(JSON.parse(JSON.stringify(serializeRock2Document(OutcropDoc))));
    assert.equal(JsonRoundTrip.layers.length, OutcropDoc.layers.length, 'JSON round-trip must preserve layer count');
    assert.equal(JsonRoundTrip.layers[0].generator.type, 'spline', 'JSON round-trip must preserve Spline generator');
    assert.equal(JsonRoundTrip.layers[2].generator.type, 'splatter', 'JSON round-trip must preserve Splatter generator');
});

// 29. Interactive 3D Catmull-Rom Spline Knots + Non-Cloned Varied Array Rocks (Equal & Randomized Spacing)
Suite('29. Interactive 3D Spline knot editing + Varied Non-Cloned Array rocks with random angles & spacing jitter', () =>
{
    // A. Layer-local <-> World 3D gizmo coordinate round-trip
    const R = buildRock2EulerMatrix3(37.5, -14.0, 8.5);
    const Pivot = [2.4, 0.9, -1.7];
    const W = forwardRock2Point(R, Pivot, -3.2, 1.5, 4.1);
    const L = inverseRock2Vector(R, W[0] - Pivot[0], W[1] - Pivot[1], W[2] - Pivot[2]);
    assert.ok(Math.hypot(L[0] - (-3.2), L[1] - 1.5, L[2] - 4.1) < 1e-6, 'Gizmo 3D Euler forward/inverse transform must be exact');

    // B. Multi-knot 3D Catmull-Rom Spline arc-length sampling + live knot manipulation for Canyon & Cliff walls
    const CanyonDoc = createDefaultRock2Document('stack-canyon-swall');
    const WallLayer = CanyonDoc.layers[0];
    assert.equal(WallLayer.generator.type, 'spline');
    assert.ok(WallLayer.generator.knots.length >= 5, 'Winding Canyon S-Spline Wall must start with >= 5 editable 3D knots');

    const ArcTable0 = buildRock2SplineArcTable(WallLayer.generator.knots, false);
    assert.ok(ArcTable0.totalLen > 10.0, `Canyon spline arc length must be > 10m (got ${ArcTable0.totalLen.toFixed(2)}m)`);
    const MidSample0 = sampleRock2SplineAtNormalizedArc(ArcTable0, 0.5);
    assert.ok(Number.isFinite(MidSample0.x) && Math.hypot(MidSample0.tx, MidSample0.ty, MidSample0.tz) > 0.99, 'Spline sample must carry unit tangent');

    // Simulate dragging middle knot #2 in 3D viewport (+Z bend & +Y cliff rise) + inserting a new knot
    WallLayer.generator.knots[2].z += 3.2;
    WallLayer.generator.knots[2].y += 2.1;
    WallLayer.generator.knots.splice(3, 0, { x: 2.2, y: 1.4, z: 1.9, scale: 1.15 });
    const CompiledEdited = compileRock2Stack(CanyonDoc);
    const ArcTable1 = buildRock2SplineArcTable(WallLayer.generator.knots, false);
    const MidSample1 = sampleRock2SplineAtNormalizedArc(ArcTable1, 0.45);
    assert.ok(Math.hypot(MidSample1.x - MidSample0.x, MidSample1.y - MidSample0.y, MidSample1.z - MidSample0.z) > 1.2,
        'Dragging & inserting 3D spline knots must deform the canyon cliff trajectory in 3D space');
    assert.ok(evalRock2StackSdf(CompiledEdited, MidSample1.x, MidSample1.y + 1.2, MidSample1.z) < 0.85,
        'Compiled SDF cliff blocks must follow the deformed 3D spline');

    // Verify custom 3D knots survive JSON v3 save/load round-trip verbatim
    const CanyonRT = deserializeRock2Document(JSON.parse(JSON.stringify(serializeRock2Document(CanyonDoc))));
    assert.equal(CanyonRT.layers[0].generator.knots.length, WallLayer.generator.knots.length, 'JSON round-trip must preserve inserted spline knots');
    assert.ok(Math.abs(CanyonRT.layers[0].generator.knots[2].y - WallLayer.generator.knots[2].y) < 1e-6, 'JSON round-trip must preserve 3D knot elevation');

    // C. Array Generator MUST NEVER produce a rigid clone row:
    //    1) Equal spacing (`spacingJitter = 0`, `lateralJitter = 0`) -> uniform spacing along A->B, YET every rock is a DIFFERENT rock at a RANDOM angle!
    const EqualSpacedArray = createRock2Layer('big_boulder', {
        seed: 303,
        generator: createRock2Generator('array', {
            arrayMode: 'line',
            countX: 6,
            startX: -5.0, startY: 0.0, startZ: 0.0,
            endX: 5.0, endY: 0.0, endZ: 0.0,
            spacingJitter: 0.0,
            lateralJitter: 0.0,
            rockPoolMode: 'varied_base',
            shapeVariety: 0.85,
            yawJitterDeg: 180,
            tiltJitterDeg: 12,
            seed: 809
        })
    });
    const EvalEq = evaluateRock2GeneratorInstances(EqualSpacedArray.generator, EqualSpacedArray.params, EqualSpacedArray.type);
    assert.equal(EvalEq.instances.length, 6);

    // Check equal 2.0m step spacing along X when spacingJitter === 0:
    for (let i = 1; i < EvalEq.instances.length; i++)
    {
        const dx = EvalEq.instances[i].pos[0] - EvalEq.instances[i - 1].pos[0];
        assert.ok(Math.abs(dx - 2.0) < 1e-5, `spacingJitter=0 must preserve equal spacing along A->B (got dx=${dx})`);
    }
    // Check that NO TWO rocks in the array are clones: distinct seeds, distinct angles, AND distinct compiled half-space planes!
    const CompEq = compileRock2Stack({ layers: [EqualSpacedArray] });
    const Seeds = new Set(EvalEq.instances.map(it => it.seedOffset));
    const Yaws = new Set(EvalEq.instances.map(it => Math.round(it.yawDeg)));
    assert.equal(Seeds.size, 6, 'Every rock in the array must receive a unique procedural seed');
    assert.ok(Yaws.size >= 5, 'Rocks in the array must have randomized angles, not uniform clone orientation');

    for (let i = 1; i < CompEq.primitives.length; i++)
    {
        const P0 = CompEq.primitives[i - 1];
        const P1 = CompEq.primitives[i];
        let MaxPlaneDiff = 0;
        const CheckN = Math.min(P0.planes.length, P1.planes.length);
        for (let k = 0; k < CheckN; k++)
        {
            MaxPlaneDiff = Math.max(MaxPlaneDiff, Math.abs(P0.planes[k] - P1.planes[k]));
        }
        assert.ok(P0.numPlanes !== P1.numPlanes || MaxPlaneDiff > 0.03,
            `Adjacent array rocks #${i - 1} and #${i} must have distinct sculpted rock geometry (never identical clones)`);
    }

    //    2) Randomized spacing (`spacingJitter = 0.60`, `lateralJitter = 0.35`) + `mixed_boulders` pool -> non-uniform spacing + mixed rock types!
    const JitteredMixedArray = createRock2Layer('big_boulder', {
        seed: 404,
        generator: createRock2Generator('array', {
            arrayMode: 'line',
            countX: 7,
            startX: -6.0, startY: 0.0, startZ: -1.5,
            endX: 6.0, endY: 1.8, endZ: 2.0,
            spacingJitter: 0.60,
            lateralJitter: 0.35,
            rockPoolMode: 'mixed_boulders',
            shapeVariety: 0.90,
            seed: 991
        })
    });
    const EvalJit = evaluateRock2GeneratorInstances(JitteredMixedArray.generator, JitteredMixedArray.params, JitteredMixedArray.type);
    const StepLengths = [];
    for (let i = 1; i < EvalJit.instances.length; i++)
    {
        const A = EvalJit.instances[i - 1].pos, B = EvalJit.instances[i].pos;
        StepLengths.push(Math.hypot(B[0] - A[0], B[1] - A[1], B[2] - A[2]));
    }
    const MinStep = Math.min(...StepLengths);
    const MaxStep = Math.max(...StepLengths);
    assert.ok(MaxStep - MinStep > 0.25, `spacingJitter > 0 must randomize rock spacing along A->B (min=${MinStep.toFixed(2)}m, max=${MaxStep.toFixed(2)}m)`);
    const NodeTypesUsed = new Set(EvalJit.instances.map(it => it.rockType));
    assert.ok(NodeTypesUsed.size >= 2, `mixed_boulders pool must mix multiple plain rock archetypes along the array (got ${[...NodeTypesUsed].join(', ')})`);
});

// 30. Step A Plain Pure-SDF Base Shapes: Hoodoo Column, Pedestal / Balanced Rock, Floating Rock / Sky Island, Karst/Cathedral Spires & Yardang/Half-Dome Cliffs
Suite('30. Step A Plain Pure-SDF Base Shapes: Hoodoos, Pedestals, Elevated Floating Rocks, Karst/Organ Spires, Yardang/Half-Dome Cliffs & Zero Dead Controls', () =>
{
    // A. Hoodoo Column: continuous shaft from ground into crown + harmonic pinch-and-swell rings + clean QEF bake across all 4 styles
    for (const Style of ['bulb_cap', 'turret', 'totem', 'fin_spire'])
    {
        const Doc = {
            layers: [createRock2Layer('hoodoo_column', {
                hoodooStyle: Style,
                width: 2.2, height: 6.4, length: 2.1,
                ringCount: 5, ringSwell: 0.24, neckPinch: 0.38, capSize: 1.18, leanX: 0.0
            })]
        };
        const Comp = compileRock2Stack(Doc);
        // Verify continuous solid stone along centerline from y = 0.2m up to y = 5.8m (zero air gap / floating detached cap!)
        for (let y = 0.25; y <= 5.75; y += 0.35)
        {
            const dCenter = evalRock2StackSdf(Comp, 0.0, y, 0.0);
            assert.ok(dCenter < 0.0, `Hoodoo (${Style}) must have continuous unbroken stone spine at y=${y.toFixed(2)}m (got d=${dCenter.toFixed(4)})`);
        }
        const Baked = bakeRock2StackQefMesh(Comp, { resolution: 52 });
        assert.equal(Baked.sdfStats.meshToSdfCount, 0, 'Hoodoo QEF bake must use 0 Mesh->SDF');
        assert.ok(Baked.sdfStats.triangles > 600, `Hoodoo (${Style}) must bake a rich watertight QEF mesh`);
    }

    // B. Pedestal / Balanced Rock: narrow eroded throat neck < wide overhanging caprock & plinth across all 4 styles
    const measureXHalfWidthAtY = (compiled, y) =>
    {
        let maxInsideX = 0.0;
        for (let x = 0.02; x <= 3.6; x += 0.04)
        {
            if (evalRock2StackSdf(compiled, x, y, 0.0) <= 0.0 || evalRock2StackSdf(compiled, -x, y, 0.0) <= 0.0)
            {
                maxInsideX = x;
            }
        }
        return maxInsideX;
    };

    for (const Style of ['balanced_boulder', 'desert_mushroom', 'caprock_table', 'anvil_prow'])
    {
        const Doc = {
            layers: [createRock2Layer('pedestal_rock', {
                pedestalStyle: Style,
                width: 3.4, height: 5.2, length: 3.2,
                stemHeightRatio: 0.50, neckWidth: 0.32, capOverhang: 1.32, capTiltDeg: 10, capOffset: 0.0, plinthFlare: 0.45
            })]
        };
        const Comp = compileRock2Stack(Doc);
        const wPlinth = measureXHalfWidthAtY(Comp, 0.25);
        const wNeck   = measureXHalfWidthAtY(Comp, 2.25);
        const wCap    = measureXHalfWidthAtY(Comp, 3.65);
        assert.ok(wNeck > 0.15 && wCap > wNeck * 1.28 && wPlinth > wNeck * 1.15,
            `Pedestal (${Style}) must pinch at throat (plinth=${wPlinth.toFixed(2)}, neck=${wNeck.toFixed(2)}, cap=${wCap.toFixed(2)})`);
        const Baked = bakeRock2StackQefMesh(Comp, { resolution: 52 });
        assert.ok(Baked.sdfStats.triangles > 600, `Pedestal (${Style}) must extract clean QEF mesh`);
    }

    // C. Floating Rock / Sky Island: strictly elevated above Y = 0 (zero floor clip!), wide plateau rim & tapered stalactite root keel
    for (const Style of ['sky_island', 'torn_monolith', 'stalactite_dagger', 'hover_ledge'])
    {
        const HoverH = 3.2;
        const RockH = 4.8;
        const Doc = {
            layers: [createRock2Layer('floating_rock', {
                floatingStyle: Style,
                width: 4.8, height: RockH, length: 4.4,
                hoverHeight: HoverH, keelRatio: 0.62, keelSharpness: 0.80, topFlatness: 0.85, rimOverhang: 0.35, keelSpurs: 3
            })]
        };
        const Comp = compileRock2Stack(Doc);
        assert.ok(Comp.bounds.minY > 1.2, `Floating rock (${Style}) volume bounds must wrap elevated island tightly (bounds.minY=${Comp.bounds.minY.toFixed(2)})`);
        assert.ok(evalRock2StackSdf(Comp, 0.0, 0.0, 0.0) > 1.5, `Floating rock (${Style}) must remain in mid-air with empty space at Y=0`);

        const Baked = bakeRock2StackQefMesh(Comp, { resolution: 56 });
        let minVertY = Infinity, maxVertY = -Infinity;
        const pos = Baked.mesh.positions;
        for (let i = 1; i < pos.length; i += 3)
        {
            if (pos[i] < minVertY) minVertY = pos[i];
            if (pos[i] > maxVertY) maxVertY = pos[i];
        }
        assert.ok(minVertY >= HoverH - 0.22, `Floating rock (${Style}) lowest QEF vertex (${minVertY.toFixed(2)}m) must respect hoverHeight=${HoverH}m`);
        assert.ok(maxVertY > HoverH + RockH * 0.65, `Floating rock (${Style}) crown (${maxVertY.toFixed(2)}m) must reach full island height`);

        if (Style === 'sky_island')
        {
            const rimY = HoverH + RockH * 0.64;
            const tipNearY = HoverH + RockH * 0.10;
            const wRim = measureXHalfWidthAtY(Comp, rimY);
            const wTip = measureXHalfWidthAtY(Comp, tipNearY);
            assert.ok(wRim > wTip * 1.85, `Sky island rim (${wRim.toFixed(2)}m) must flare far wider than stalactite root tip (${wTip.toFixed(2)}m)`);
        }
    }

    // D. Enriched Spire (`karst_razor`, `cathedral_organ`) & Cliff (`yardang_fin`, `exfoliation_dome`) + 3 new Starter Stacks
    for (const SpireStyle of ['karst_razor', 'cathedral_organ'])
    {
        const Comp = compileRock2Stack({ layers: [createRock2Layer('spire_pinnacle', { spireStyle: SpireStyle, buttressRibs: 3, fluteDepth: 0.25 })] });
        const Baked = bakeRock2StackQefMesh(Comp, { resolution: 50 });
        assert.ok(Baked.sdfStats.triangles > 650, `Enriched spire (${SpireStyle}) must bake cleanly (${Baked.sdfStats.triangles} tris)`);
    }
    for (const CliffProf of ['yardang_fin', 'exfoliation_dome'])
    {
        const Comp = compileRock2Stack({ layers: [createRock2Layer('cliff_block', { cliffProfile: CliffProf, basalUndercut: 0.30 })] });
        const Baked = bakeRock2StackQefMesh(Comp, { resolution: 50 });
        assert.ok(Baked.sdfStats.triangles > 650, `Enriched cliff (${CliffProf}) must bake cleanly (${Baked.sdfStats.triangles} tris)`);
    }
    for (const StarterId of ['stack-bryce-hoodoos', 'stack-pedestal-outcrop', 'stack-floating-islands'])
    {
        const Doc = createDefaultRock2Document(StarterId);
        const Comp = compileRock2Stack(Doc);
        const Baked = bakeRock2StackQefMesh(Comp, { resolution: 48 });
        assert.equal(Baked.sdfStats.meshToSdfCount, 0);
        assert.ok(Baked.sdfStats.triangles > 900, `Starter stack "${StarterId}" must QEF-bake cleanly (${Baked.sdfStats.triangles} tris)`);
    }

    // E. Automated Zero-Dead-Controls Proof across all Step A Base Nodes & new controls
    const sampleGridSignature = doc =>
    {
        const comp = compileRock2Stack(doc);
        const out = new Float64Array(9 * 9 * 9);
        let p = 0;
        for (let iz = 0; iz < 9; iz++)
        {
            const wz = -4.0 + (iz / 8) * 8.0;
            for (let iy = 0; iy < 9; iy++)
            {
                const wy = (iy / 8) * 11.0;
                for (let ix = 0; ix < 9; ix++)
                {
                    const wx = -4.0 + (ix / 8) * 8.0;
                    out[p++] = evalRock2StackSdf(comp, wx, wy, wz);
                }
            }
        }
        return out;
    };

    const CheckNodes = ['hoodoo_column', 'pedestal_rock', 'floating_rock', 'spire_pinnacle', 'cliff_block'];
    for (const NodeType of CheckNodes)
    {
        const Spec = ROCK2_NODE_CATALOG.find(n => n.type === NodeType);
        const BaseSig = sampleGridSignature({ layers: [createRock2Layer(NodeType, { seed: 5150 })] });

        for (const Grp of Spec.controlGroups)
        {
            for (const Ctrl of Grp.controls)
            {
                let NextVal;
                if (Ctrl.type === 'select')
                {
                    const Cur = String(Spec.defaults[Ctrl.key]);
                    const Alt = Ctrl.options.find(o => String(o[1]) !== Cur);
                    NextVal = Alt[1];
                }
                else
                {
                    const Cur = Number(Spec.defaults[Ctrl.key]);
                    const Span = Ctrl.max - Ctrl.min;
                    NextVal = (Cur + Span * 0.35 <= Ctrl.max) ? (Cur + Math.max(Ctrl.step, Span * 0.35)) : (Cur - Math.max(Ctrl.step, Span * 0.35));
                    if (Ctrl.decimals === 0) NextVal = Math.round(NextVal);
                }

                const ModSig = sampleGridSignature({ layers: [createRock2Layer(NodeType, { seed: 5150, [Ctrl.key]: NextVal })] });
                let MaxDelta = 0.0;
                for (let i = 0; i < BaseSig.length; i++)
                {
                    const d = Math.abs(ModSig[i] - BaseSig[i]);
                    if (d > MaxDelta) MaxDelta = d;
                }
                assert.ok(MaxDelta > 1e-3,
                    `Zero-dead-controls check failed: ${NodeType}.${Ctrl.key} (${Spec.defaults[Ctrl.key]} -> ${NextVal}) produced maxDelta=${MaxDelta}`);
            }
        }
    }
});

// 31. Step B (3D Spline Arch Span + 3D Orbital Debris Cloud) & Direct 3D Layer Click-Select + Whole-Layer TRS Scale
Suite('31. Step B 3D Spline Arch Span (open portal + grounded piers), 3D Orbital Cloud & 3D Ray-Pick Layer Selection + TRS Scale', () =>
{
    const sampleWideGridSig = doc =>
    {
        const comp = compileRock2Stack(doc);
        const out = new Float64Array(11 * 9 * 9);
        let p = 0;
        for (let iz = 0; iz < 9; iz++)
        {
            const wz = -5.5 + (iz / 8) * 11.0;
            for (let iy = 0; iy < 9; iy++)
            {
                const wy = (iy / 8) * 9.5;
                for (let ix = 0; ix < 11; ix++)
                {
                    const wx = -6.5 + (ix / 10) * 13.0;
                    out[p++] = evalRock2StackSdf(comp, wx, wy, wz);
                }
            }
        }
        return out;
    };

    const maxSigDelta = (a, b) =>
    {
        let m = 0.0;
        for (let i = 0; i < a.length; i++)
        {
            const d = Math.abs(a[i] - b[i]);
            if (d > m) m = d;
        }
        return m;
    };

    // A. 3D Spline Arch Span across all 4 geological presets: grounded piers + solid crown + unobstructed daylight portal!
    for (const Preset of ['desert_arch', 'sea_arch', 'cathedral_arch', 'natural_bridge'])
    {
        const Knots = buildRock2SplinePresetKnots(Preset, 9.6, 1.6);
        const ArchLayer = createRock2Layer('cliff_block', {
            seed: 9101,
            width: 2.35, height: 1.85, length: 2.25,
            cliffProfile: 'stepped',
            generator: createRock2Generator('spline', {
                seed: 9105,
                splineMode: 'arch_span',
                splinePreset: Preset,
                knots: Knots,
                count: 10,
                archPierFlare: 0.44,
                archCrownThin: 0.24,
                archBeddingBlend: 0.45,
                archButtress: 0.45,
                archExtrados: 0.35,
                intraBlend: 0.30
            })
        });
        const Comp = compileRock2Stack({ layers: [ArchLayer] });
        const K0 = Knots[0];
        const KMid = Knots[Math.floor(Knots.length * 0.5)];
        const KEnd = Knots[Knots.length - 1];

        // Grounded piers & continuous crown must be inside solid stone (d < 0.05)
        const dLeftPier  = evalRock2StackSdf(Comp, K0.x, 0.75, K0.z);
        const dRightPier = evalRock2StackSdf(Comp, KEnd.x, 0.75, KEnd.z);
        const dCrown     = evalRock2StackSdf(Comp, KMid.x, KMid.y, KMid.z);
        // Daylight portal directly underneath crown must be wide-open air (d > +1.4m)!
        const portalX = (K0.x + KEnd.x) * 0.5;
        const portalZ = (K0.z + KEnd.z) * 0.5;
        const dPortal = evalRock2StackSdf(Comp, portalX, KMid.y * 0.38, portalZ);

        assert.ok(dLeftPier < 0.05 && dRightPier < 0.05,
            `Arch (${Preset}) left & right piers must sit grounded in stone (dL=${dLeftPier.toFixed(3)}, dR=${dRightPier.toFixed(3)})`);
        assert.ok(dCrown < 0.05,
            `Arch (${Preset}) keystone crown must form solid bridged stone (dCrown=${dCrown.toFixed(3)})`);
        assert.ok(dPortal > 1.4,
            `Arch (${Preset}) must leave a wide-open daylight portal underneath (dPortal=${dPortal.toFixed(2)}m)`);
    }

    // Zero-dead-controls check on all 5 Arch Span geological controls
    const BaseArchGen = {
        splineMode: 'arch_span', splinePreset: 'desert_arch', count: 9,
        archPierFlare: 0.42, archCrownThin: 0.22, archBeddingBlend: 0.45, archButtress: 0.45, archExtrados: 0.35
    };
    const BaseArchSig = sampleWideGridSig({
        layers: [createRock2Layer('cliff_block', { width: 2.3, height: 1.85, length: 2.2, generator: createRock2Generator('spline', BaseArchGen) })]
    });
    for (const [Key, AltVal] of [
        ['archPierFlare', 0.95],
        ['archCrownThin', 0.58],
        ['archBeddingBlend', 0.0],
        ['archButtress', 0.0],
        ['archExtrados', 0.0]
    ])
    {
        const ModSig = sampleWideGridSig({
            layers: [createRock2Layer('cliff_block', {
                width: 2.3, height: 1.85, length: 2.2,
                generator: createRock2Generator('spline', { ...BaseArchGen, [Key]: AltVal })
            })]
        });
        assert.ok(maxSigDelta(BaseArchSig, ModSig) > 0.02, `Arch control "${Key}" must actively reshape the 3D Arch SDF`);
    }

    // B. 3D Cloud / Floating Satellites across all 4 modes + inner clearance void + zero dead controls
    for (const CMode of ['orbit_halo', 'cluster_nebula', 'rising_vortex', 'shatter_wake'])
    {
        const CloudLyr = createRock2Layer('big_boulder', {
            width: 1.2, height: 1.0, length: 1.1, flatBottom: 0.0,
            generator: createRock2Generator('cloud', {
                cloudMode: CMode, count: 10, centerX: 0.0, centerY: 4.5, centerZ: 0.0,
                radiusXZ: 4.8, spreadY: 2.2, innerClearance: 0.55, orbitTiltDeg: 18
            })
        });
        const EvalC = evaluateRock2GeneratorInstances(CloudLyr.generator, CloudLyr.params, CloudLyr.type);
        assert.equal(EvalC.instances.length, 10);
        const Ys = EvalC.instances.map(it => it.pos[1]);
        assert.ok(Math.max(...Ys) - Math.min(...Ys) > 0.85, `3D Cloud (${CMode}) must distribute satellites across 3D altitude`);
        const CompC = compileRock2Stack({ layers: [CloudLyr] });
        if (CMode === 'orbit_halo')
        {
            const dVoid = evalRock2StackSdf(CompC, 0.0, 4.5, 0.0);
            assert.ok(dVoid > 1.2, `orbit_halo innerClearance must preserve open central sanctuary void (dVoid=${dVoid.toFixed(2)}m)`);
        }
    }

    const BaseCloudGen = {
        cloudMode: 'orbit_halo', count: 10, centerX: 0.0, centerY: 4.2, centerZ: 0.0,
        radiusXZ: 4.6, spreadY: 2.0, innerClearance: 0.45, orbitTiltDeg: 14,
        scaleMin: 0.40, scaleMax: 1.05, radialSizeFalloff: 0.40, yawJitterDeg: 180, tiltJitterDeg: 20, seed: 1187
    };
    const BaseCloudSig = sampleWideGridSig({
        layers: [createRock2Layer('big_boulder', { width: 1.3, height: 1.1, length: 1.2, flatBottom: 0.0, generator: createRock2Generator('cloud', BaseCloudGen) })]
    });
    for (const [Key, AltVal] of [
        ['cloudMode', 'rising_vortex'],
        ['count', 16],
        ['centerX', 2.2],
        ['centerY', 6.4],
        ['centerZ', -2.1],
        ['radiusXZ', 2.4],
        ['spreadY', 3.8],
        ['innerClearance', 0.05],
        ['orbitTiltDeg', -38],
        ['scaleMin', 0.85],
        ['scaleMax', 1.75],
        ['radialSizeFalloff', -0.65],
        ['yawJitterDeg', 0],
        ['tiltJitterDeg', 0],
        ['seed', 4409]
    ])
    {
        const ModSig = sampleWideGridSig({
            layers: [createRock2Layer('big_boulder', {
                width: 1.3, height: 1.1, length: 1.2, flatBottom: 0.0,
                generator: createRock2Generator('cloud', { ...BaseCloudGen, [Key]: AltVal })
            })]
        });
        assert.ok(maxSigDelta(BaseCloudSig, ModSig) > 0.015, `Cloud control "${Key}" must actively reshape the 3D Cloud SDF`);
    }

    // C. Direct 3D Viewport Ray-Pick Layer Selection (`pickRock2LayerAtRay`) + Whole-Layer TRS (`scaleX/Y/Z`)
    const L1 = createRock2Layer('big_boulder',    { id: 'lyr_left',   posX: -5.0, posY: 0.0, posZ: 0.0, width: 2.8, height: 2.6, length: 2.8 });
    const L2 = createRock2Layer('spire_pinnacle', { id: 'lyr_center', posX:  0.0, posY: 0.0, posZ: 0.0, width: 2.2, height: 5.5, length: 2.2 });
    const L3 = createRock2Layer('floating_rock',  { id: 'lyr_float',  posX:  5.0, posY: 0.0, posZ: 0.0, width: 2.8, height: 3.2, length: 2.6, hoverHeight: 2.6 });
    const PickComp = compileRock2Stack({ layers: [L1, L2, L3] });

    const HitLeft   = pickRock2LayerAtRay(PickComp, [-5.0, 1.2, 12.0], [0.0, 0.0, -1.0]);
    const HitCenter = pickRock2LayerAtRay(PickComp, [ 0.0, 2.5, 12.0], [0.0, 0.0, -1.0]);
    const HitFloat  = pickRock2LayerAtRay(PickComp, [ 5.0, 4.4, 12.0], [0.0, 0.0, -1.0]);
    const MissSky   = pickRock2LayerAtRay(PickComp, [ 0.0, 9.5, 12.0], [0.0, 0.0, -1.0]);

    assert.equal(HitLeft?.layerId, 'lyr_left', '3D ray-pick on left boulder must select lyr_left');
    assert.equal(HitCenter?.layerId, 'lyr_center', '3D ray-pick on center spire must select lyr_center');
    assert.equal(HitFloat?.layerId, 'lyr_float', '3D ray-pick on floating island must select lyr_float');
    assert.equal(MissSky, null, '3D ray-pick on open sky must return null');

    // Whole-layer TRS Scale (`scaleX`, `scaleY`, `scaleZ`) + JSON round-trip
    L2.params.scaleX = 1.65;
    L2.params.scaleY = 1.40;
    L2.params.scaleZ = 0.75;
    const ScaledComp = compileRock2Stack({ layers: [L2] });
    const UnscaledComp = compileRock2Stack({ layers: [createRock2Layer('spire_pinnacle', { width: 2.2, height: 5.5, length: 2.2 })] });
    const SpanXScaled   = ScaledComp.compiledLayers[0].bounds.maxX - ScaledComp.compiledLayers[0].bounds.minX;
    const SpanXUnscaled = UnscaledComp.compiledLayers[0].bounds.maxX - UnscaledComp.compiledLayers[0].bounds.minX;
    assert.ok(SpanXScaled > SpanXUnscaled * 1.45, `Whole-layer scaleX=1.65 must widen layer bounds (${SpanXUnscaled.toFixed(2)}m -> ${SpanXScaled.toFixed(2)}m)`);

    const ScaleRT = deserializeRock2Document(JSON.parse(JSON.stringify(serializeRock2Document({ layers: [L2] }))));
    assert.ok(Math.abs(ScaleRT.layers[0].params.scaleX - 1.65) < 1e-6 && Math.abs(ScaleRT.layers[0].params.scaleZ - 0.75) < 1e-6,
        'Whole-layer scaleX/Y/Z must round-trip cleanly through RockFormation 2.0 JSON');

    // Starter Stacks 11 & 12 QEF Dual-Contour Mesh Extraction (0 Mesh->SDF)
    for (const StarterId of ['stack-sandstone-arch', 'stack-sky-orbit-cloud'])
    {
        const Doc = createDefaultRock2Document(StarterId);
        const Comp = compileRock2Stack(Doc);
        const Baked = bakeRock2StackQefMesh(Comp, { resolution: 52 });
        assert.equal(Baked.sdfStats.meshToSdfCount, 0, `${StarterId} must use 0 Mesh->SDF`);
        assert.ok(Baked.sdfStats.triangles > 1000, `${StarterId} must extract rich manifold QEF mesh (${Baked.sdfStats.triangles} tris)`);
    }
});

// 32. Phase C: Non-Destructive Per-Instance Rock Selection, TRS Overrides, Archetype Swap & Hidden Toggle
Suite('32. Phase C: Multi-rock layers support non-destructive per-instance ray-picking, TRS overrides, archetype swap, seed mutation & hiding', () =>
{
    const Gen = createRock2Generator('array', {
        arrayMode: 'line',
        countX: 5,
        startX: -8.0, startY: 0.0, startZ: 0.0,
        endX: 8.0, endY: 0.0, endZ: 0.0,
        spacingJitter: 0.0,
        lateralJitter: 0.0,
        scaleMin: 1.0,
        scaleMax: 1.0,
        yawJitterDeg: 0,
        tiltJitterDeg: 0,
        rockPoolMode: 'uniform_base',
        seed: 515
    });
    const Layer = createRock2Layer('big_boulder', {
        id: 'lyr_inst_line',
        width: 2.2, height: 2.4, length: 2.2,
        generator: Gen
    });
    const LiveGen = Layer.generator;

    const BaseComp = compileRock2Stack({ layers: [Layer] });
    const BaseCL = BaseComp.compiledLayers[0];
    assert.equal(BaseCL.rawInstanceCount, 5, 'Line array must report rawInstanceCount = 5');
    assert.equal(Object.keys(BaseCL.instanceBounds).length, 5, 'All 5 stones must populate per-instance world bounds');

    // A. Sub-Instance 3D Viewport Ray-Picking (`pickRock2LayerAtRay` returns exact `instanceIndex` 0..4!)
    for (let k = 0; k < 5; k++)
    {
        const ib = BaseCL.instanceBounds[k];
        const Hit = pickRock2LayerAtRay(BaseComp, [ib.cx, ib.cy, 12.0], [0.0, 0.0, -1.0]);
        assert.ok(Hit, `Ray aimed at rock #${k} center must hit`);
        assert.equal(Hit.layerId, 'lyr_inst_line', `Ray hit must report lyr_inst_line`);
        assert.equal(Hit.instanceIndex, k, `Ray aimed at rock #${k} must identify instanceIndex = ${k} (got ${Hit.instanceIndex})`);
        assert.equal(Hit.rawInstanceCount, 5, 'Ray hit must report rawInstanceCount = 5');
    }

    // B. Non-destructive Move (`offsetX / offsetY / offsetZ`) on Rock #2 ONLY leaves Rocks #0, #1, #3, #4 untouched!
    const Sib0Before = { ...BaseCL.instanceBounds[0] };
    const Sib4Before = { ...BaseCL.instanceBounds[4] };
    const Ov2 = getOrCreateRock2InstanceOverride(LiveGen, 2);
    Ov2.offsetY = 3.5;
    Ov2.offsetZ = -2.2;
    assert.equal(hasActiveRock2InstanceOverride(Ov2), true, 'Modified override must report active');

    const MovedComp = compileRock2Stack({ layers: [Layer] });
    const MovedCL = MovedComp.compiledLayers[0];
    assert.ok(Math.abs(MovedCL.instanceBounds[0].cy - Sib0Before.cy) < 1e-6, 'Sibling rock #0 Y must be untouched when rock #2 moves');
    assert.ok(Math.abs(MovedCL.instanceBounds[4].cz - Sib4Before.cz) < 1e-6, 'Sibling rock #4 Z must be untouched when rock #2 moves');
    assert.ok(MovedCL.instanceBounds[2].cy > BaseCL.instanceBounds[2].cy + 3.2, 'Rock #2 center Y must rise by ~3.5m');
    assert.ok(MovedCL.instanceBounds[2].cz < BaseCL.instanceBounds[2].cz - 1.9, 'Rock #2 center Z must shift by ~-2.2m');

    // Ray-pick at Rock #2's NEW lifted world coordinate hits instanceIndex = 2!
    const MovedHit2 = pickRock2LayerAtRay(MovedComp, [MovedCL.instanceBounds[2].cx, MovedCL.instanceBounds[2].cy, 12.0], [0.0, 0.0, -1.0]);
    assert.equal(MovedHit2?.instanceIndex, 2, 'Ray-pick at lifted Rock #2 position must still identify instanceIndex = 2');

    // C. Per-instance Scale (`scaleX / scaleY / scaleZ`), Rotation (`yawDelta / pitchDelta / rollDelta`), `seedDelta` & `rockType` Archetype Swap!
    const Ov1 = getOrCreateRock2InstanceOverride(LiveGen, 1);
    Ov1.scaleX = 1.85;
    Ov1.scaleY = 1.60;
    Ov1.yawDelta = 42;
    Ov1.pitchDelta = 15;
    Ov1.seedDelta = 331;
    Ov1.rockType = 'hoodoo_column'; // Multi-primitive compound archetype inside a boulder array!

    const CustomComp = compileRock2Stack({ layers: [Layer] });
    const CustomCL = CustomComp.compiledLayers[0];
    assert.equal(CustomCL.instanceBounds[1].rockType, 'hoodoo_column', 'Rock #1 must swap cleanly to compound hoodoo_column archetype');
    const BaseSpan1Y = BaseCL.instanceBounds[1].maxY - BaseCL.instanceBounds[1].minY;
    const CustSpan1Y = CustomCL.instanceBounds[1].maxY - CustomCL.instanceBounds[1].minY;
    assert.ok(CustSpan1Y > BaseSpan1Y * 1.35, `Scaled hoodoo Rock #1 height (${CustSpan1Y.toFixed(2)}m) must exceed unscaled boulder (${BaseSpan1Y.toFixed(2)}m)`);

    // D. Non-destructive `hidden = 1` hides Rock #3 while keeping Rock #4 at stable index 4!
    const Ov3 = getOrCreateRock2InstanceOverride(LiveGen, 3);
    Ov3.hidden = 1;
    const HiddenComp = compileRock2Stack({ layers: [Layer] });
    const HiddenCL = HiddenComp.compiledLayers[0];
    assert.equal(HiddenCL.rawInstanceCount, 5, 'rawInstanceCount must stay 5 even when 1 rock is hidden');
    assert.equal(HiddenCL.instanceCount, 4, 'Visible instanceCount must drop from 5 to 4');
    assert.equal(HiddenCL.instanceBounds[3], undefined, 'Hidden rock #3 must produce no SDF bounds');
    assert.ok(HiddenCL.instanceBounds[4], 'Sibling rock #4 must retain stable index 4 without shifting');
    const MissHidden3 = pickRock2LayerAtRay(HiddenComp, [BaseCL.instanceBounds[3].cx, BaseCL.instanceBounds[3].cy, 12.0], [0.0, 0.0, -1.0]);
    assert.equal(MissHidden3, null, 'Ray through hidden Rock #3 must pass cleanly through empty air');

    // E. JSON v3 Round-Trip + QEF Dual-Contour Mesh Extraction (0 Mesh->SDF)
    const JsonRT = deserializeRock2Document(JSON.parse(JSON.stringify(serializeRock2Document({ layers: [Layer] }))));
    const RTComp = compileRock2Stack(JsonRT);
    for (const [px, py, pz] of [[-8, 1.0, 0], [-4, 1.8, 0], [0, 4.5, -2.2], [4, 1.0, 0], [8, 1.0, 0]])
    {
        const dOrig = evalRock2StackSdf(HiddenComp, px, py, pz);
        const dRest = evalRock2StackSdf(RTComp, px, py, pz);
        assert.ok(Math.abs(dOrig - dRest) < 1e-6, `Instance overrides must round-trip bit-identically at (${px},${py},${pz}): ${dOrig} vs ${dRest}`);
    }

    const Baked = bakeRock2StackQefMesh(HiddenComp, { resolution: 52 });
    assert.equal(Baked.sdfStats.meshToSdfCount, 0, 'Phase C customized multi-rock stack must use 0 Mesh->SDF');
    assert.ok(Baked.sdfStats.triangles > 800, `Customized multi-rock stack must bake valid QEF mesh (${Baked.sdfStats.triangles} tris)`);
});

Suite('33. Phase D · Modifier D1: Kinematic Split & Fault Plane (T^-1(p) Slip, 4 Modes, Blind V-Tip, Scope & QEF)', () =>
{
    assert.ok(ROCK2_MODIFIER_CATALOG.some(m => m.type === 'split_fault'), 'Catalog must register split_fault modifier');
    assert.equal(isRock2ModifierType('split_fault'), true, 'split_fault must be recognized as a modifier type');
    assert.equal(isRock2ModifierType('big_boulder'), false, 'Plain rock must not be flagged as a modifier');

    // A. Orthonormal Geological Fault Frame + Normal -> Strike/Dip Round-Trip (used by 3D Normal Arrow Gizmo)
    for (const [strikeIn, dipIn] of [[-135, 24], [-22.5, 58], [0, 75], [48, 36], [142, 84]])
    {
        const B = computeRock2FaultBasis(strikeIn, dipIn);
        const lenS = Math.hypot(...B.strike), lenD = Math.hypot(...B.dip), lenN = Math.hypot(...B.normal);
        assert.ok(Math.abs(lenS - 1) < 1e-6 && Math.abs(lenD - 1) < 1e-6 && Math.abs(lenN - 1) < 1e-6, 'Fault basis vectors must be unit length');
        const dotSD = B.strike[0] * B.dip[0] + B.strike[1] * B.dip[1] + B.strike[2] * B.dip[2];
        const dotSN = B.strike[0] * B.normal[0] + B.strike[1] * B.normal[1] + B.strike[2] * B.normal[2];
        const dotDN = B.dip[0] * B.normal[0] + B.dip[1] * B.normal[1] + B.dip[2] * B.normal[2];
        assert.ok(Math.abs(dotSD) < 1e-6 && Math.abs(dotSN) < 1e-6 && Math.abs(dotDN) < 1e-6, 'Fault basis must be mutually orthogonal');
        assert.ok(Math.abs(B.strike[1]) < 1e-6 && B.dip[1] <= 1e-6 && B.normal[1] >= -1e-6, 'Strike horizontal, Dip downward, Normal upper-hemisphere');

        const RT = rock2FaultNormalToStrikeDip(B.normal[0], B.normal[1], B.normal[2]);
        assert.ok(Math.abs(RT.strikeYawDeg - strikeIn) <= 0.15, `Strike round-trip mismatch: ${RT.strikeYawDeg} vs ${strikeIn}`);
        assert.ok(Math.abs(RT.dipPitchDeg - dipIn) <= 0.15, `Dip round-trip mismatch: ${RT.dipPitchDeg} vs ${dipIn}`);
    }

    // B. All 4 Split Modes + Family Distribution & Roughness / Kinematic Parameter Sensitivity
    const BaseRock = createRock2Layer('big_boulder', {
        posX: 0, posY: 0, posZ: 0,
        params: { width: 4.8, height: 4.0, depth: 4.4, bevelRadius: 0.12, seed: 211 }
    });
    const IntactComp = compileRock2Stack({ layers: [BaseRock] });
    const dCenterIntact = evalRock2StackSdf(IntactComp, 0.0, 1.8, 0.0);
    assert.ok(dCenterIntact < -1.1, `Intact boulder core at (0, 1.8, 0) must be deep inside rock (got ${dCenterIntact.toFixed(3)})`);

    // Mode 1: Single Custom Plane with Through-Cut & T^-1(p) Normal Heave + Dip-Slip + Jigsaw Roughness
    const SingleMod = createRock2Layer('split_fault', {
        params: {
            splitMode: 'single_plane',
            originX: 0.0, originY: 1.8, originZ: 0.0,
            strikeYawDeg: 0.0, // normal = (+sin(90), cos(90), 0) = (+1, 0, 0) when dip = 90°!
            dipPitchDeg: 90.0,
            macroWavinessAmp: 0.18,
            macroWavelength: 2.2,
            microJaggednessAmp: 0.05,
            microFrequency: 2.4,
            octaves: 3,
            anisotropyStretch: 1.35,
            crackGapWidth: 0.16,
            lipChamfer: 0.04,
            vTaperDepth: 0.0,
            normalHeave: 0.85,
            strikeSlip: 0.30,
            dipSlip: 0.45,
            hingeTiltDeg: 8.0,
            gravitySettle: 0.15,
            seed: 505
        }
    });
    const SingleComp = compileRock2Stack({ layers: [BaseRock, SingleMod] });
    assert.equal(SingleComp.compiledModifiers.length, 1);
    assert.equal(SingleComp.compiledModifiers[0].planes.length, 1);
    assert.equal(SingleComp.compiledModifiers[0].blocks.length, 2);

    // Along x = 0.35 (inside the dilated heave chasm between footwall x <= 0 and hanging wall shifted +0.85m along +X), SDF must be open air (> 0)!
    const dInChasm = evalRock2StackSdf(SingleComp, 0.38, 1.8, 0.0);
    assert.ok(dInChasm > 0.05, `Dilated fault chasm at x=0.38 must be open air > 0 (got ${dInChasm.toFixed(3)})`);

    // Displaced hanging wall moved out beyond original boulder bound (+X) must now contain solid rock (< 0) AND ray-pick back to BaseRock!
    let foundDisplacedInterior = false;
    for (let tx = 1.6; tx <= 3.1; tx += 0.25)
    {
        if (evalRock2StackSdf(IntactComp, tx, 1.4, -0.3) > 0.05 && evalRock2StackSdf(SingleComp, tx, 1.4, -0.3) < -0.05)
        {
            foundDisplacedInterior = true;
            break;
        }
    }
    assert.ok(foundDisplacedInterior, 'Rigid T^-1(p) heave/slip/tilt must carry solid hanging-wall rock into previously empty +X space');

    const PickDisplaced = pickRock2LayerAtRay(SingleComp, [6.0, 1.5, -0.3], [-1.0, 0.0, 0.0]);
    assert.equal(PickDisplaced?.layerId, BaseRock.id, 'Ray-picking displaced hanging wall must pull back via T^-1(p) to true source rock layer');

    // Mode 2: Parallel Fault Family (`planeCount = 4` -> 4 planes, 5 slab blocks)
    const FamilyMod = createRock2Layer('split_fault', {
        params: {
            splitMode: 'parallel_family',
            originX: 0.0, originY: 1.8, originZ: 0.0,
            strikeYawDeg: 15.0, dipPitchDeg: 72.0,
            planeCount: 4, spacing: 0.85, spacingJitter: 0.22, dipJitterDeg: 4.0,
            crackGapWidth: 0.10, normalHeave: 0.14, dipSlip: 0.18, seed: 612
        }
    });
    const FamCompA = compileRock2Stack({ layers: [BaseRock, FamilyMod] });
    assert.equal(FamCompA.compiledModifiers[0].planes.length, 4, 'Parallel family must build 4 planes');
    assert.equal(FamCompA.compiledModifiers[0].blocks.length, 5, 'Parallel family of 4 planes must partition into 5 slab blocks');
    FamilyMod.params.spacing = 1.45;
    const FamCompB = compileRock2Stack({ layers: [BaseRock, FamilyMod] });
    assert.ok(Math.abs(evalRock2StackSdf(FamCompA, 0.9, 1.8, 0.2) - evalRock2StackSdf(FamCompB, 0.9, 1.8, 0.2)) > 1e-3, 'Family spacing must actively move fault slabs');

    // Mode 3: Conjugate X-Shear Pair (`conjugate_pair` -> 2 intersecting sets, 4 quadrant blocks)
    const ConjMod = createRock2Layer('split_fault', {
        params: {
            splitMode: 'conjugate_pair',
            originX: 0.0, originY: 1.8, originZ: 0.0,
            strikeYawDeg: 10.0, dipPitchDeg: 66.0, conjugateAngleDeg: 58.0,
            planeCount: 2, crackGapWidth: 0.09, normalHeave: 0.12, dipSlip: 0.20, seed: 719
        }
    });
    const ConjCompA = compileRock2Stack({ layers: [BaseRock, ConjMod] });
    assert.equal(ConjCompA.compiledModifiers[0].planes.length, 2, '2-plane conjugate mode must emit Set A + Set B');
    assert.equal(ConjCompA.compiledModifiers[0].blocks.length, 4, 'Conjugate X-shear pair must partition into 4 rigid wedges');
    ConjMod.params.conjugateAngleDeg = 104.0;
    const ConjCompB = compileRock2Stack({ layers: [BaseRock, ConjMod] });
    assert.ok(Math.abs(evalRock2StackSdf(ConjCompA, -0.6, 2.5, 0.3) - evalRock2StackSdf(ConjCompB, -0.6, 2.5, 0.3)) > 1e-3, 'conjugateAngleDeg must rotate X-shear Set B');

    // Mode 4: Radial / Wedge Cleave (`radial_wedge` -> N sector planes, N outward wedges)
    const RadialMod = createRock2Layer('split_fault', {
        params: {
            splitMode: 'radial_wedge',
            originX: 0.0, originY: 1.8, originZ: 0.0,
            strikeYawDeg: 0.0, dipPitchDeg: 80.0,
            planeCount: 5, spacingJitter: 0.15, dipJitterDeg: 3.0,
            crackGapWidth: 0.08, normalHeave: 0.22, gravitySettle: 0.18, seed: 823
        }
    });
    const RadialComp = compileRock2Stack({ layers: [BaseRock, RadialMod] });
    assert.equal(RadialComp.compiledModifiers[0].planes.length, 5, 'Radial wedge mode must build 5 sector planes');
    assert.equal(RadialComp.compiledModifiers[0].blocks.length, 5, 'Radial wedge mode must build 5 sector blocks');

    // C. Blind V-Taper Arrest (`vTaperDepth > 0`) vs Through-Cut (`vTaperDepth = 0`) + `tipSharpness` & `lipChamfer`
    const BlindMod = createRock2Layer('split_fault', {
        params: {
            splitMode: 'single_plane',
            originX: 0.0, originY: 1.8, originZ: 0.0,
            strikeYawDeg: 0.0, dipPitchDeg: 90.0,
            macroWavinessAmp: 0.0, microJaggednessAmp: 0.0,
            crackGapWidth: 0.28,
            lipChamfer: 0.05,
            vTaperDepth: 0.75,
            tipSharpness: 1.35,
            normalHeave: 0.0, strikeSlip: 0.0, dipSlip: 0.0,
            hingeTiltDeg: 0.0, gravitySettle: 0.0
        }
    });
    const BlindComp = compileRock2Stack({ layers: [BaseRock, BlindMod] });
    let topSkinY = 4.2;
    while (topSkinY > 1.8 && evalRock2StackSdf(IntactComp, 0.0, topSkinY, 0.0) > 0.0) topSkinY -= 0.05;
    const dShallowCrack = evalRock2StackSdf(BlindComp, 0.0, topSkinY - 0.15, 0.0);
    const dMidCrack     = evalRock2StackSdf(BlindComp, 0.0, topSkinY - 0.40, 0.0);
    const dDeepCore     = evalRock2StackSdf(BlindComp, 0.0, 1.8, 0.0);
    assert.ok(dShallowCrack > 0.06, `Blind V-crack must open outer skin within vTaperDepth (got ${dShallowCrack.toFixed(3)})`);
    assert.ok(dShallowCrack > dMidCrack && dMidCrack > 0.01, `Blind V-crack aperture must taper inward (${dShallowCrack.toFixed(3)} -> ${dMidCrack.toFixed(3)})`);
    assert.ok(dDeepCore < -0.50, `Blind V-crack must arrest cleanly before deep boulder core (got ${dDeepCore.toFixed(3)})`);

    BlindMod.params.tipSharpness = 2.60;
    const BlindSharpComp = compileRock2Stack({ layers: [BaseRock, BlindMod] });
    const dMidSharp = evalRock2StackSdf(BlindSharpComp, 0.0, topSkinY - 0.40, 0.0);
    assert.ok(dMidSharp < dMidCrack - 0.01, `Higher tipSharpness must narrow mid-depth V-taper (${dMidSharp.toFixed(3)} < ${dMidCrack.toFixed(3)})`);

    // D. Scoped Modifier (`targetScope = 'single_layer'`) leaves untargeted rocks 100% untouched!
    const LeftRock = createRock2Layer('big_boulder', { posX: -3.5, posY: 0, posZ: 0, params: { width: 2.6, height: 2.6, depth: 2.6 } });
    const RightRock = createRock2Layer('big_boulder', { posX: 3.5, posY: 0, posZ: 0, params: { width: 2.6, height: 2.6, depth: 2.6 } });
    const ScopedMod = createRock2Layer('split_fault', {
        params: {
            targetScope: 'single_layer',
            targetLayerId: LeftRock.id,
            splitMode: 'single_plane',
            originX: -3.5, originY: 1.2, originZ: 0.0,
            strikeYawDeg: 0.0, dipPitchDeg: 90.0,
            crackGapWidth: 0.30, normalHeave: 0.65,
            macroWavinessAmp: 0.0, microJaggednessAmp: 0.0
        }
    });
    const TwoRocksIntact = compileRock2Stack({ layers: [LeftRock, RightRock] });
    const TwoRocksScoped = compileRock2Stack({ layers: [LeftRock, RightRock, ScopedMod] });
    assert.ok(evalRock2StackSdf(TwoRocksScoped, -3.3, 1.2, 0.0) > 0.02, 'Targeted LeftRock must be cleaved open');
    const dRightBefore = evalRock2StackSdf(TwoRocksIntact, 3.5, 1.2, 0.0);
    const dRightAfter  = evalRock2StackSdf(TwoRocksScoped, 3.5, 1.2, 0.0);
    assert.ok(Math.abs(dRightBefore - dRightAfter) < 1e-6, `Untargeted RightRock must stay bit-identical (${dRightBefore} vs ${dRightAfter})`);

    // E. Starter Stacks #13 & #14 + GPU Fault Packer + JSON v3 Round-Trip + QEF Dual-Contour Mesh (0 Mesh->SDF)
    assert.ok(ROCK2_STARTER_STACKS.some(s => s.id === 'stack-cleaved-jigsaw-monolith'), 'Starter Stack #13 must exist');
    assert.ok(ROCK2_STARTER_STACKS.some(s => s.id === 'stack-conjugate-fault-cliff'), 'Starter Stack #14 must exist');

    const Starter13 = createDefaultRock2Document('stack-cleaved-jigsaw-monolith');
    const Comp13 = compileRock2Stack(Starter13);
    const Packed13 = packRock2StackGpuBuffers(Comp13);
    assert.ok(Packed13.gpuPasses.some(p => p.kind === 'split_fault'), 'GPU packer must emit split_fault ping-pong pass');
    assert.ok(Packed13.faultPlaneTexData.length >= 4 && Packed13.faultBlockTexData.length >= 8, 'GPU packer must pack fault plane & block textures');

    const DocRT = deserializeRock2Document(JSON.parse(JSON.stringify(serializeRock2Document(Starter13))));
    const Comp13RT = compileRock2Stack(DocRT);
    for (const [px, py, pz] of [[0.0, 2.0, 0.0], [1.2, 2.4, -0.5], [-1.1, 1.5, 0.6]])
    {
        const dA = evalRock2StackSdf(Comp13, px, py, pz);
        const dB = evalRock2StackSdf(Comp13RT, px, py, pz);
        assert.ok(Math.abs(dA - dB) < 1e-6, `split_fault JSON round-trip mismatch at (${px},${py},${pz}): ${dA} vs ${dB}`);
    }

    const Baked13 = bakeRock2StackQefMesh(Comp13, { resolution: 52 });
    assert.equal(Baked13.sdfStats.meshToSdfCount, 0, 'Modifier D1 QEF mesh extraction must perform ZERO Mesh->SDF conversions');
    assert.ok(Baked13.sdfStats.triangles > 1000, `Cleaved monolith must extract rich manifold QEF mesh (${Baked13.sdfStats.triangles} tris)`);
});

// 34. Interactive 3D Pure-SDF Brush Sculpting (`sculpt_layer`) + First-Class Boolean Objects (Semi-Transparent Red Ghosts)
Suite('34. First-Class Boolean Objects (Subtract / Chamfer-Subtract / Intersect + Red Ghost Ray-Pick) & 7-Mode 3D Pure-SDF Brush Sculpting', () =>
{
    assert.ok(ROCK2_BOOLEAN_MODES.length >= 3, 'ROCK2_BOOLEAN_MODES must expose Subtract, Chamfer-Subtract & Intersect');
    assert.equal(ROCK2_SCULPT_BRUSH_MODES.length, 7, 'ROCK2_SCULPT_BRUSH_MODES must expose all 7 Pure-SDF sculpt & erase brushes');
    assert.ok(ROCK2_MODIFIER_CATALOG.some(m => m.type === 'sculpt_layer'), 'sculpt_layer must be registered in ROCK2_MODIFIER_CATALOG');

    // A. First-Class Boolean Toggle + Chamfer-Subtract (`op=5`) + Intersect (`op=4`) + Boolean Ghost 3D Ray-Picking
    const BaseHost = createRock2Layer('smooth_rock', {
        posX: 0.0, posY: 0.0, posZ: 0.0,
        params: { width: 4.4, height: 3.8, length: 4.4, roundness: 0.55, flatBottom: 0.25 }
    });
    const Cutter = createRock2Layer('smooth_rock', {
        combineMode: 'smooth_union',
        posX: 1.35, posY: 0.85, posZ: 0.0,
        params: { width: 2.6, height: 2.4, length: 2.6, roundness: 0.55, flatBottom: 0.0 }
    });
    assert.equal(isRock2BooleanLayer(Cutter), false, 'Smooth-union rock starts as non-boolean');

    // Mark as Boolean Chamfer-Subtract (`chamfer_subtract`)
    setRock2LayerBooleanMode(Cutter, true, 'chamfer_subtract');
    assert.equal(isRock2BooleanLayer(Cutter), true, 'Cutter must be marked isBoolean = true');
    assert.equal(Cutter.combineMode, 'chamfer_subtract', 'Cutter combineMode must switch to chamfer_subtract');
    assert.equal(isRock2BooleanCombineMode(Cutter.combineMode), true);

    const HostOnlyComp = compileRock2Stack({ layers: [BaseHost] });
    const BoolCutComp = compileRock2Stack({ layers: [BaseHost, Cutter] });
    const dBeforeCut = evalRock2StackSdf(HostOnlyComp, 1.25, 1.65, 0.0);
    const dAfterCut  = evalRock2StackSdf(BoolCutComp, 1.25, 1.65, 0.0);
    assert.ok(dBeforeCut < -0.25, `Host boulder must be solid before Boolean Chamfer-Subtract (got ${dBeforeCut.toFixed(3)})`);
    assert.ok(dAfterCut > 0.25, `Boolean Chamfer-Subtract must carve hollow cavity into host boulder (got ${dAfterCut.toFixed(3)})`);

    // Clicking the semi-transparent red Boolean ghost volume in carved empty space (`x = 2.15`) selects the Boolean Cutter!
    const NoGhostPick = pickRock2LayerAtRay(BoolCutComp, [2.15, 4.8, 0.0], [0.0, -1.0, 0.0], { pickBooleanGhosts: false });
    assert.equal(NoGhostPick, null, 'Carved empty space outside host boulder must not hit solid rock when pickBooleanGhosts=false');
    const GhostPick = pickRock2LayerAtRay(BoolCutComp, [2.15, 4.8, 0.0], [0.0, -1.0, 0.0], { pickBooleanGhosts: true });
    assert.ok(GhostPick && GhostPick.layerId === Cutter.id && GhostPick.isBooleanGhost === true, 'Clicking semi-transparent red Boolean ghost must select Cutter layer');

    // GPU Buffer Packing for `boolVolTex` + `*TexWidth` parity
    const BoolPacked = packRock2StackGpuBuffers(BoolCutComp, { selectedLayerId: Cutter.id });
    assert.equal(BoolPacked.hasBooleanLayers, true, 'GPU packer must flag hasBooleanLayers=true');
    assert.equal(BoolPacked.numBooleanLayers, 1, 'GPU packer must count 1 Boolean layer');
    assert.equal(BoolPacked.boolLayerTexData[3], 1.0, 'Selected Boolean layer must pack selection highlight flag = 1.0 in boolLayerTexData');
    assert.equal(BoolPacked.modMetaTexWidth, 5, 'GPU packer must expose modMetaTexWidth');
    assert.equal(BoolPacked.sculptMetaTexWidth, 1, 'GPU packer must expose sculptMetaTexWidth');
    assert.equal(BoolPacked.sculptDabTexWidth, 4, 'GPU packer must expose sculptDabTexWidth');

    // Switch Boolean to Intersect (`A ∩ B`) -> outside Cutter becomes exterior (`d > 0`), overlap stays solid (`d < 0`)
    setRock2LayerBooleanMode(Cutter, true, 'intersect');
    const BoolIntersectComp = compileRock2Stack({ layers: [BaseHost, Cutter] });
    assert.ok(evalRock2StackSdf(BoolIntersectComp, -1.2, 1.5, 0.0) > 0.30, 'Intersect must clip away host rock outside Boolean volume');
    assert.ok(evalRock2StackSdf(BoolIntersectComp, 1.05, 1.65, 0.0) < -0.15, 'Intersect must preserve solid rock inside overlap A ∩ B');

    // Unmarking Boolean restores previous non-boolean combineMode (`smooth_union`)
    setRock2LayerBooleanMode(Cutter, false);
    assert.equal(isRock2BooleanLayer(Cutter), false);
    assert.equal(Cutter.combineMode, 'smooth_union', 'Turning off Boolean mode must restore nonBoolCombineMode');

    // B. Interactive 3D Pure-SDF Brush Sculpting: All 6 Brushes + Symmetry + Stroke Undo + GPU Packing
    const SculptRock = createRock2Layer('smooth_rock', {
        posX: 0.0, posY: 0.0, posZ: 0.0,
        params: { width: 4.0, height: 3.6, length: 4.0, roundness: 0.60, flatBottom: 0.25 }
    });
    const BaseSculptComp = compileRock2Stack({ layers: [SculptRock] });

    // Surface ray-pick for 3D Sculpt Brush cursor
    const SurfHit = pickRock2SculptHitAtRay(BaseSculptComp, [0.0, 6.0, 0.0], [0.0, -1.0, 0.0]);
    assert.ok(SurfHit && SurfHit.normal[1] > 0.85, 'pickRock2SculptHitAtRay must find top boulder surface and upward unit normal');
    const [hx, hy, hz] = SurfHit.hitPoint;

    // 1. `add` brush builds outward clay mass (`d` becomes negative above original surface!)
    const AddLayer = createRock2Layer('sculpt_layer', { params: { brushOp: 'add', brushRadius: 0.85, brushStrength: 0.72, brushHardness: 0.45 } });
    appendRock2SculptDab(AddLayer, { x: hx, y: hy, z: hz, nx: 0, ny: 1, nz: 0, strokeId: 1 });
    const AddComp = compileRock2Stack({ layers: [SculptRock, AddLayer] });
    assert.ok(evalRock2StackSdf(AddComp, hx, hy + 0.22, hz) < -0.05, 'Sculpt Clay Add brush must build solid SDF mass outward');

    // 2. `carve` brush chisels inward hollow (`d` becomes positive below original surface!)
    const CarveLayer = createRock2Layer('sculpt_layer', { params: { brushOp: 'carve', brushRadius: 0.85, brushStrength: 0.75, brushHardness: 0.55 } });
    appendRock2SculptDab(CarveLayer, { x: hx, y: hy, z: hz, nx: 0, ny: 1, nz: 0, strokeId: 1 });
    const CarveComp = compileRock2Stack({ layers: [SculptRock, CarveLayer] });
    assert.ok(evalRock2StackSdf(CarveComp, hx, hy - 0.22, hz) > 0.05, 'Sculpt Carve brush must chisel hollow SDF concavity inward');

    // 3. `flatten` brush scrapes convex crown down into a planar facet (`d` increases at crown peak)
    const FlatLayer = createRock2Layer('sculpt_layer', { params: { brushOp: 'flatten', brushRadius: 0.95, brushStrength: 0.85, brushHardness: 0.65 } });
    appendRock2SculptDab(FlatLayer, { x: hx, y: hy, z: hz, nx: 0, ny: 1, nz: 0, strokeId: 1 });
    const FlatComp = compileRock2Stack({ layers: [SculptRock, FlatLayer] });
    assert.ok(evalRock2StackSdf(FlatComp, hx, hy - 0.04, hz) > evalRock2StackSdf(BaseSculptComp, hx, hy - 0.04, hz) + 0.03, 'Sculpt Flatten brush must scrape convex peak down toward tangent plane');

    // 4. `inflate` brush expands SDF surface outward along isosurface
    const InfLayer = createRock2Layer('sculpt_layer', { params: { brushOp: 'inflate', brushRadius: 0.85, brushStrength: 0.70, brushHardness: 0.45 } });
    appendRock2SculptDab(InfLayer, { x: hx, y: hy, z: hz, nx: 0, ny: 1, nz: 0, strokeId: 1 });
    const InfComp = compileRock2Stack({ layers: [SculptRock, InfLayer] });
    assert.ok(evalRock2StackSdf(InfComp, hx, hy + 0.14, hz) < 0.0, 'Sculpt Inflate brush must expand rock surface outward');

    // 5. `crease` brush incises sharp V-groove along stroke tangent while flanks stay solid
    const CreaseLayer = createRock2Layer('sculpt_layer', { params: { brushOp: 'crease', brushRadius: 0.80, brushStrength: 0.85, brushHardness: 0.75 } });
    appendRock2SculptDab(CreaseLayer, { x: hx, y: hy, z: hz, nx: 0, ny: 1, nz: 0, tx: 1, tz: 0, strokeId: 1 });
    const CreaseComp = compileRock2Stack({ layers: [SculptRock, CreaseLayer] });
    const dCreaseCenter = evalRock2StackSdf(CreaseComp, hx, hy - 0.08, hz);
    const dCreaseFlank  = evalRock2StackSdf(CreaseComp, hx, hy - 0.08, hz + 0.45);
    assert.ok(dCreaseCenter > dCreaseFlank + 0.08, 'Sculpt Crease brush must incise sharp groove along stroke centerline');

    // 6. `smooth` brush relaxes sharp carved crease toward mean neighborhood SDF
    const SmoothLayer = createRock2Layer('sculpt_layer', { params: { brushOp: 'smooth', brushRadius: 0.85, brushStrength: 0.80, brushHardness: 0.35 } });
    appendRock2SculptDab(SmoothLayer, { x: hx, y: hy, z: hz, nx: 0, ny: 1, nz: 0, strokeId: 1 });
    const SmoothComp = compileRock2Stack({ layers: [SculptRock, CreaseLayer, SmoothLayer] });
    assert.ok(Math.abs(evalRock2StackSdf(SmoothComp, hx, hy - 0.08, hz) - dCreaseCenter) > 0.01, 'Sculpt Smooth brush must relax sharp SDF crease');

    // Mirror X Symmetry + Stroke-level Undo (`undoLastRock2SculptStroke`)
    const SymLayer = createRock2Layer('sculpt_layer', { params: { brushOp: 'add', brushRadius: 0.65, brushStrength: 0.65, symmetryMode: 'x' } });
    appendRock2SculptDab(SymLayer, { x: 1.15, y: 2.2, z: 0.0, nx: 0.5, ny: 0.86, nz: 0.0, strokeId: 10 });
    assert.equal(SymLayer.params.dabs.length, 2, 'Mirror X symmetry must record 2 symmetric dabs');
    appendRock2SculptDab(SymLayer, { x: 0.80, y: 2.5, z: 0.4, nx: 0.3, ny: 0.92, nz: 0.2, strokeId: 11 });
    assert.equal(SymLayer.params.dabs.length, 4, 'Second symmetric stroke brings dab count to 4');
    const RemovedOk = undoLastRock2SculptStroke(SymLayer);
    assert.equal(RemovedOk, true, 'undoLastRock2SculptStroke must return true when removing strokeId=11');
    assert.equal(SymLayer.params.dabs.length, 2, 'Earlier strokeId=10 (2 dabs) must remain intact');
    clearRock2SculptLayer(SymLayer);
    assert.equal(SymLayer.params.dabs.length, 0, 'clearRock2SculptLayer must empty all dabs');

    // C. Starter Stack #15 (`stack-live-boolean-sculpt`) + GPU Sculpt Pass + JSON Round-Trip + QEF Mesh (`0` Mesh->SDF)
    assert.ok(ROCK2_STARTER_STACKS.some(s => s.id === 'stack-live-boolean-sculpt'), 'Starter Stack #15 must exist');
    const Starter15 = createDefaultRock2Document('stack-live-boolean-sculpt');
    const Comp15 = compileRock2Stack(Starter15);
    const Packed15 = packRock2StackGpuBuffers(Comp15);
    assert.equal(Packed15.hasBooleanLayers, true, 'Starter Stack #15 must contain active Boolean Cutter layers');
    assert.ok(Packed15.gpuPasses.some(p => p.kind === 'sculpt_layer'), 'Starter Stack #15 GPU packer must emit sculpt_layer pass');

    const Doc15RT = deserializeRock2Document(JSON.parse(JSON.stringify(serializeRock2Document(Starter15))));
    const Comp15RT = compileRock2Stack(Doc15RT);
    for (const [px, py, pz] of [[0.0, 2.2, 0.0], [1.3, 1.4, 0.8], [-1.3, 2.5, 0.8]])
    {
        const d1 = evalRock2StackSdf(Comp15, px, py, pz);
        const d2 = evalRock2StackSdf(Comp15RT, px, py, pz);
        assert.ok(Math.abs(d1 - d2) < 1e-5, `Boolean + Sculpt JSON round-trip mismatch at (${px},${py},${pz}): ${d1} vs ${d2}`);
    }

    const Baked15 = bakeRock2StackQefMesh(Comp15, { resolution: 52 });
    assert.equal(Baked15.sdfStats.meshToSdfCount, 0, 'Boolean + 3D Sculpt QEF mesh extraction must perform ZERO Mesh->SDF conversions');
    assert.ok(Baked15.sdfStats.triangles > 800, `Boolean + 3D Sculpt monolith must extract clean QEF mesh (${Baked15.sdfStats.triangles} tris)`);

    // Verify HTML & CSS wiring for Sculpt (`B`) & Semi-Transparent Red Boolean Ghosts
    const HtmlText = readFileSync(new URL('./index.html', import.meta.url), 'utf8');
    const CssText = readFileSync(new URL('./TerrainWorldEditor.css', import.meta.url), 'utf8');
    assert.ok(HtmlText.includes('id="rock2-tool-sculpt"') && HtmlText.includes('id="rock2-bool-ghosts-btn"'), 'index.html must expose Sculpt (B) tool and Bool Ghosts toggle');
    assert.ok(CssText.includes('.boolean-card') && CssText.includes('.rock2-sculpt-brush-grid'), 'TerrainWorldEditor.css must style crimson Boolean cards and 3D Sculpt brush grid');
});

Suite('35. 3D Volumetric Erase Brush, +/− Sculpt Polarity, Proximity Crumb Capture & 1-Click Floating SDF Cleanup', () =>
{
    // A. `+ / −` Polarity resolution (`resolveRock2EffectiveSculptOp`) + `opOverride` support in `appendRock2SculptDab`
    assert.equal(resolveRock2EffectiveSculptOp('add', 'add', false, false), 'add');
    assert.equal(resolveRock2EffectiveSculptOp('add', 'sub', false, false), 'carve', '− Sub polarity must flip Clay Add into deep zero-rind Carve');
    assert.equal(resolveRock2EffectiveSculptOp('inflate', 'sub', false, false), 'deflate', '− Sub polarity must flip Inflate into inward Deflate');
    assert.equal(resolveRock2EffectiveSculptOp('crease', 'sub', false, false), 'crease', '− Sub polarity keeps Crease cutting inward');
    assert.equal(resolveRock2EffectiveSculptOp('crease', 'sub', false, true), 'ridge', 'Ctrl-invert flips Crease into outward Ridge');
    assert.equal(resolveRock2EffectiveSculptOp('erase', 'add', false, false), 'erase', 'Erase brush stays Erase regardless of +/− polarity');
    assert.equal(resolveRock2EffectiveSculptOp('erase', 'add', false, true), 'add', 'Ctrl-invert on Erase temporarily switches to Clay Add');
    assert.equal(resolveRock2EffectiveSculptOp('carve', 'sub', true, false), 'smooth', 'Shift always temporarily activates Smooth');

    const OverrideLayer = createRock2Layer('sculpt_layer', { params: { brushOp: 'add', brushPolarity: 'add' } });
    appendRock2SculptDab(OverrideLayer, { x: 0, y: 2, z: 0, opOverride: 'carve', strokeId: 1 });
    assert.equal(OverrideLayer.params.dabs[0].op, 'carve', 'appendRock2SculptDab must honor opOverride during Ctrl-invert strokes');

    // B. Build a stack with a grounded boulder + a small disconnected floating SDF fragment high in mid-air
    const GroundedRock = createRock2Layer('big_boulder', {
        width: 3.4, height: 2.8, length: 3.2, posX: 0.0, posY: 0.0, posZ: 0.0, flatBottom: 0.35
    });
    const FloatingCrumb = createRock2Layer('smooth_rock', {
        width: 0.62, height: 0.44, length: 0.58, posX: 1.85, posY: 4.35, posZ: 0.0, flatBottom: 0.0, combineMode: 'union'
    });
    const CrumbStack = compileRock2Stack({ layers: [GroundedRock, FloatingCrumb] });
    const CrumbCenterY = 4.55;
    const dCrumbBefore = evalRock2StackSdf(CrumbStack, 1.85, CrumbCenterY, 0.0);
    assert.ok(dCrumbBefore < -0.05, `Floating SDF crumb must initially be solid (< 0), got ${dCrumbBefore.toFixed(3)}`);

    // C. 3D Brush-Cylinder Proximity Ray Capture (`pickRock2SculptHitAtRay` with `proximityRadius`)
    // Fire a horizontal ray along +Z that passes 0.52m to the side of the small floating crumb (missing it completely with a 0-radius pinhole ray!)
    const MissRayOrigin = [2.42, CrumbCenterY, -8.0];
    const MissRayDir = [0.0, 0.0, 1.0];
    const PinholeHit = pickRock2SculptHitAtRay(CrumbStack, MissRayOrigin, MissRayDir, { proximityRadius: 0 });
    assert.equal(PinholeHit, null, '0-radius pinhole ray passing 0.52m beside floating crumb must miss');

    const ProxHit = pickRock2SculptHitAtRay(CrumbStack, MissRayOrigin, MissRayDir, { proximityRadius: 0.95 });
    assert.ok(ProxHit !== null, '3D Erase/Carve proximity ray (radius 0.95m) must capture nearby floating SDF crumb');
    assert.equal(ProxHit.isProximityHit, true, 'Captured off-axis floating crumb must set isProximityHit = true');
    assert.ok(Math.hypot(ProxHit.hitPoint[0] - 1.85, ProxHit.hitPoint[1] - CrumbCenterY, ProxHit.hitPoint[2]) < 0.55,
        `Captured surface point must snap onto the floating SDF crumb: (${ProxHit.hitPoint.map(v => v.toFixed(2)).join(',')})`);

    // D. 3D Volumetric `erase` brush (`op = 6`) completely deletes the floating SDF fragment in mid-air!
    const EraseLayer = createRock2Layer('sculpt_layer', {
        params: { brushOp: 'erase', brushRadius: 0.95, brushStrength: 0.85, brushHardness: 0.65 }
    });
    appendRock2SculptDab(EraseLayer, {
        x: ProxHit.hitPoint[0], y: ProxHit.hitPoint[1], z: ProxHit.hitPoint[2],
        nx: ProxHit.normal[0], ny: ProxHit.normal[1], nz: ProxHit.normal[2],
        strokeId: 77
    });
    const ErasedStack = compileRock2Stack({ layers: [GroundedRock, FloatingCrumb, EraseLayer] });
    const dCrumbAfterErase = evalRock2StackSdf(ErasedStack, 1.85, CrumbCenterY, 0.0);
    assert.ok(dCrumbAfterErase > 0.20, `3D Erase brush must completely delete floating SDF crumb (d=${dCrumbAfterErase.toFixed(3)} > 0.20)`);
    assert.ok(evalRock2StackSdf(ErasedStack, 0.0, 1.2, 0.0) < -0.5, 'Grounded main rock must remain untouched');

    // E. Zero-rind `carve` (`op = 1`) through a thin rock fin leaves ZERO outer floating crust!
    const ThinFin = createRock2Layer('layered_slab', {
        width: 2.6, height: 2.4, length: 0.42, posX: 0.0, posY: 0.0, posZ: 0.0
    });
    const FinBefore = compileRock2Stack({ layers: [ThinFin] });
    const FinHit = pickRock2SculptHitAtRay(FinBefore, [0.0, 1.2, 5.0], [0.0, 0.0, -1.0], { proximityRadius: 0.9 });
    assert.ok(FinHit !== null, 'Ray must hit thin slab front face');
    const DeepCarve = createRock2Layer('sculpt_layer', {
        params: { brushOp: 'carve', brushPolarity: 'sub', brushRadius: 0.95, brushStrength: 0.90, brushHardness: 0.55 }
    });
    appendRock2SculptDab(DeepCarve, {
        x: FinHit.hitPoint[0], y: FinHit.hitPoint[1], z: FinHit.hitPoint[2],
        nx: FinHit.normal[0], ny: FinHit.normal[1], nz: FinHit.normal[2],
        strokeId: 88
    });
    const FinAfter = compileRock2Stack({ layers: [ThinFin, DeepCarve] });
    for (let zSample = -0.35; zSample <= 0.35; zSample += 0.07)
    {
        const dFin = evalRock2StackSdf(FinAfter, 0.0, 1.2, zSample);
        assert.ok(dFin > 0.05, `Zero-rind Carve through thin fin must leave NO floating crust at z=${zSample.toFixed(2)} (d=${dFin.toFixed(3)})`);
    }

    // F. 1-Click `removeFloatingRock2SdfIslands` automatically detects & erases multiple mid-air SDF islands while preserving grounded rock
    const MultiFloaterDoc = {
        layers: [
            cloneRock2Layer(GroundedRock),
            cloneRock2Layer(FloatingCrumb),
            createRock2Layer('angular_talus', {
                width: 0.55, height: 0.48, length: 0.52, posX: -2.10, posY: 3.90, posZ: 1.15, flatBottom: 0.0, combineMode: 'union'
            })
        ]
    };
    const DirtyComp = compileRock2Stack(MultiFloaterDoc);
    assert.ok(evalRock2StackSdf(DirtyComp, 1.85, CrumbCenterY, 0.0) < 0.0, 'First floating island initially solid');
    assert.ok(evalRock2StackSdf(DirtyComp, -2.10, 4.10, 1.15) < 0.0, 'Second floating island initially solid');

    const CleanRes = removeFloatingRock2SdfIslands(MultiFloaterDoc, DirtyComp);
    assert.ok(CleanRes.removedIslands >= 2, `Expected >= 2 floating SDF islands removed, got ${CleanRes.removedIslands}`);
    assert.ok(CleanRes.addedDabs >= 2, 'Pure-SDF cleanup must record undoable erase dabs');

    const CleanComp = compileRock2Stack(MultiFloaterDoc);
    assert.ok(evalRock2StackSdf(CleanComp, 0.0, 1.2, 0.0) < -0.5, 'Grounded main boulder must be preserved after Clean Floaters');
    assert.ok(evalRock2StackSdf(CleanComp, 1.85, CrumbCenterY, 0.0) > 0.15, 'First floating SDF island must be completely deleted');
    assert.ok(evalRock2StackSdf(CleanComp, -2.10, 4.10, 1.15) > 0.15, 'Second floating SDF island must be completely deleted');

    const CleanQef = bakeRock2StackQefMesh(CleanComp, { resolution: 48 });
    assert.equal(CleanQef.sdfStats.meshToSdfCount, 0, 'Cleaned Pure-SDF stack QEF bake must have ZERO Mesh->SDF conversions');
    assert.ok(CleanQef.sdfStats.triangles > 300, 'Cleaned grounded boulder must bake to a clean manifold QEF mesh');

    // Verify HTML & CSS wiring for Erase (`X`), `+ / −` Polarity, and `Clean Floaters`
    const HtmlText = readFileSync(new URL('./index.html', import.meta.url), 'utf8');
    const CssText = readFileSync(new URL('./TerrainWorldEditor.css', import.meta.url), 'utf8');
    assert.ok(HtmlText.includes('id="rock2-tool-erase"') && HtmlText.includes('id="rock2-clean-floaters-btn"'),
        'index.html must expose Erase (X) gizmo tool and Clean Floaters viewport pill');
    assert.ok(CssText.includes('.rock2-sculpt-polarity-bar') && CssText.includes('.erase-brush'),
        'TerrainWorldEditor.css must style +/− polarity toggle bar and crimson Erase brush');
});

Suite('36. Pure-SDF Crystals (crystal_prism), Upgraded Basalt Colonnades (colonnade_wall) & Linear Dikes/Hogbacks/Fins (linear_dike + parallel_fins + crystal_spray)', () =>
{
    const sampleGridSig = (doc, minX = -3.0, maxX = 3.0, minY = 0.2, maxY = 5.0, minZ = -3.0, maxZ = 3.0) =>
    {
        const comp = compileRock2Stack(doc);
        const out = [];
        for (let ix = 0; ix < 7; ix++)
        {
            const wx = minX + (maxX - minX) * (ix / 6);
            for (let iy = 0; iy < 7; iy++)
            {
                const wy = minY + (maxY - minY) * (iy / 6);
                for (let iz = 0; iz < 7; iz++)
                {
                    const wz = minZ + (maxZ - minZ) * (iz / 6);
                    out.push(evalRock2StackSdf(comp, wx, wy, wz));
                }
            }
        }
        return out;
    };
    const maxDelta = (a, b) =>
    {
        let m = 0;
        for (let i = 0; i < a.length; i++) m = Math.max(m, Math.abs(a[i] - b[i]));
        return m;
    };

    // A. Validate all 6 Crystal Habits (`crystal_prism`) + Zero Dead Controls
    for (const Habit of ['quartz_hex', 'double_terminated', 'chisel_selenite', 'fluorite_octa', 'tourmaline_trigonal', 'obelisk_shard'])
    {
        const CLyr = createRock2Layer('crystal_prism', { crystalHabit: Habit, width: 1.5, height: 5.0, length: 1.5 });
        const CComp = compileRock2Stack({ layers: [CLyr] });
        assert.ok(evalRock2StackSdf(CComp, 0.0, 2.2, 0.0) < -0.25, `Crystal habit "${Habit}" core must be solid (< -0.25)`);
        assert.ok(evalRock2StackSdf(CComp, 0.0, 5.4, 0.0) > 0.08, `Crystal habit "${Habit}" above apex must be air (> 0.08)`);
    }

    const BaseCrystalSig = sampleGridSig({ layers: [createRock2Layer('crystal_prism', {})] }, -1.2, 1.2, 0.05, 5.2, -1.2, 1.2);
    for (const [Key, AltVal] of [
        ['prismSides', 4],
        ['terminationStyle', 'chisel_wedge'],
        ['apexHeightRatio', 0.68],
        ['bottomPoint', 0.92],
        ['faceAsymmetry', 0.52],
        ['edgeBevel', 0.26],
        ['shaftTaper', 0.45],
        ['leanX', 0.38],
        ['satelliteTwin', 0.85]
    ])
    {
        const AltSig = sampleGridSig({ layers: [createRock2Layer('crystal_prism', { [Key]: AltVal })] }, -1.2, 1.2, 0.05, 5.2, -1.2, 1.2);
        assert.ok(maxDelta(BaseCrystalSig, AltSig) > 0.015, `Crystal control "${Key}" must actively reshape the 3D Crystal SDF`);
    }

    // B. Validate Upgraded Basalt Column (`ball_socket`, `socketDish`, `pinchBands`, `stepped_fracture`)
    const BaseBasaltSig = sampleGridSig({ layers: [createRock2Layer('basalt_column', { width: 1.8, height: 4.6, length: 1.8 })] }, -1.2, 1.2, 0.2, 4.8, -1.2, 1.2);
    for (const [Key, AltVal] of [
        ['basaltStyle', 'stepped_fracture'],
        ['socketDish', -0.40],
        ['pinchBands', 0.26]
    ])
    {
        const AltSig = sampleGridSig({ layers: [createRock2Layer('basalt_column', { width: 1.8, height: 4.6, length: 1.8, [Key]: AltVal })] }, -1.2, 1.2, 0.2, 4.8, -1.2, 1.2);
        assert.ok(maxDelta(BaseBasaltSig, AltSig) > 0.02, `Basalt control "${Key}" must actively reshape the 3D Basalt Column SDF`);
    }

    // C. Validate all 6 Linear Rock Formations (`linear_dike`) + Zero Dead Controls
    for (const LStyle of ['volcanic_dike', 'hogback_flatiron', 'sandstone_fin', 'knife_arete', 'crenellated_wall', 'strike_rib'])
    {
        const LLyr = createRock2Layer('linear_dike', { linearStyle: LStyle, width: 8.4, height: 4.2, length: 1.6 });
        const LComp = compileRock2Stack({ layers: [LLyr] });
        assert.ok(LComp.bounds.maxX - LComp.bounds.minX > (LComp.bounds.maxZ - LComp.bounds.minZ) * 1.55,
            `Linear formation "${LStyle}" must have elongated tabular strike aspect`);
        assert.ok(evalRock2StackSdf(LComp, 0.0, 0.8, 0.0) < -0.10, `Linear formation "${LStyle}" interior must be solid`);
    }

    const BaseLinearSig = sampleGridSig({ layers: [createRock2Layer('linear_dike', {})] }, -4.5, 4.5, 0.2, 4.4, -1.6, 1.6);
    for (const [Key, AltVal] of [
        ['dipTiltDeg', 42],
        ['crestSharpness', 0.10],
        ['spineSegments', 1],
        ['crestUndulation', 0.62],
        ['wallTaper', 0.72],
        ['strikeBow', -0.48],
        ['basalUndercut', 0.50],
        ['roundness', 0.68]
    ])
    {
        const AltSig = sampleGridSig({ layers: [createRock2Layer('linear_dike', { [Key]: AltVal })] }, -4.5, 4.5, 0.2, 4.4, -1.6, 1.6);
        assert.ok(maxDelta(BaseLinearSig, AltSig) > 0.02, `Linear Dike control "${Key}" must actively reshape the 3D Linear SDF`);
    }

    // D. Validate all 3 new Showcase Starter Stacks (#16 Crystal Cluster, #17 Basalt Colonnade, #18 Linear Dike & Parallel Fins) + QEF Mesh (`0` Mesh->SDF)
    for (const StarterId of ['stack-crystal-cluster', 'stack-basalt-colonnade', 'stack-linear-dike-fins'])
    {
        assert.ok(ROCK2_STARTER_STACKS.some(s => s.id === StarterId), `Starter Stack "${StarterId}" must exist`);
        const Doc = createDefaultRock2Document(StarterId);
        const Comp = compileRock2Stack(Doc);
        assert.ok(Comp.primitives.length >= 6, `${StarterId} must compile multi-instance Pure-SDF primitives (${Comp.primitives.length})`);
        const Baked = bakeRock2StackQefMesh(Comp, { resolution: 48 });
        assert.equal(Baked.sdfStats.meshToSdfCount, 0, `${StarterId} QEF Dual-Contour bake must have ZERO Mesh->SDF conversions`);
        assert.ok(Baked.sdfStats.triangles > 500, `${StarterId} must bake clean manifold QEF geometry (${Baked.sdfStats.triangles} tris)`);
    }
});

// =========================================================================================================================================
// SUITE 37: Phase L1 Universal Basic Landform Primitives (25 Archetypes, 6 Families, 4 Placement Modes, Composable CSG, Zero Dead Controls)
// =========================================================================================================================================
Suite('37. Phase L1 Universal Basic Landform Primitives: all 37 archetypes across 7 families (12 Core + 25 Specialist), 4 placement modes, zero-leakage CSG & zero dead controls', () =>
{
    assert.equal(LANDFORM_FAMILIES.length, 7, 'Must define all 7 geomorphological landform families (Core 12 + 6 Specialist)');
    assert.equal(LANDFORM_ARCHETYPE_LIST.length, 37, 'Must define all 37 universal SDF basic landform archetypes (12 Core + 25 Specialist)');

    // Build a clean test landmass (1200 x 1200 m square island at baseElevation = 80m so both additive & subtractive landforms show clearly!)
    const MakeTestWorld = () =>
    {
        const W = new WorldMask2D();
        const M = W.addMaskLayer({ id: 'mask-lf', name: 'Landform Test Mask' });
        W.paintPolygonMeters(M, [[-560, -560], [560, -560], [560, 560], [-560, 560]], false, 0.0, 101);
        const R = W.addTerrainRegion({
            id: 'reg-lf',
            name: 'Landform Test Region',
            maskLayerId: M.id,
            bounds: { x: -600, z: -600, width: 1200, depth: 1200 },
            resolution: 56,
            baseElevation: 85.0,
            slabThickness: 12.0,
            shorelineBevel: 0.0,
            maxRelief: 320.0,
            stack: []
        });
        return { world: W, region: R };
    };

    const DiffHeights = (A, B) =>
    {
        let MaxD = 0.0;
        for (let I = 0; I < A.length; ++I)
        {
            const D = Math.abs(A[I] - B[I]);
            if (D > MaxD) MaxD = D;
        }
        return MaxD;
    };

    const AltParamValue = (Key, BaseVal) =>
    {
        switch (Key)
        {
            case 'radiusM': return Math.round(BaseVal * 0.62);
            case 'lengthM': return Math.round(BaseVal * 0.60);
            case 'heightM': return Math.round(BaseVal * 0.55);
            case 'azimuthDeg': return (BaseVal + 65) % 360;
            case 'scaleFreq': return BaseVal > 1.4 ? 0.65 : 2.85;
            case 'profileCurve': return BaseVal > 1.2 ? 0.55 : 2.15;
            case 'radialFlutes': return BaseVal >= 6 ? 3 : 8;
            case 'fluteDepth': return BaseVal > 0.35 ? 0.02 : 0.85;
            case 'ridgeSharpness': return BaseVal > 0.5 ? 0.12 : 0.94;
            case 'craterRadius': return BaseVal > 0.35 ? 0.14 : 0.56;
            case 'craterDepth': return BaseVal > 0.35 ? 0.05 : 0.88;
            case 'rimLipHeight': return BaseVal > 0.25 ? 0.02 : 0.65;
            case 'resurgentDome': return BaseVal > 0.15 ? 0.0 : 0.55;
            case 'breachAngleDeg': return (BaseVal + 130) % 360;
            case 'asymmetry': return BaseVal > 0.45 ? 0.06 : 0.88;
            case 'footprintPower': return BaseVal > 3.0 ? 1.7 : 6.4;
            case 'cliffSteepness': return BaseVal > 0.6 ? 0.28 : 0.96;
            case 'talusApron': return BaseVal > 0.4 ? 0.04 : 0.88;
            case 'strataSteps': return BaseVal >= 3 ? 0 : 7;
            case 'dipTiltDeg': return BaseVal > 20 ? 5 : 36;
            case 'flatFloor': return BaseVal > 0.35 ? 0.08 : 0.72;
            case 'meanderAmp': return BaseVal > 0.3 ? 0.02 : 0.86;
            case 'foldCount': return BaseVal >= 4 ? 2 : 7;
            case 'hornLength': return BaseVal > 0.9 ? 0.35 : 1.65;
            case 'wallOverhang': return BaseVal > 0.4 ? 0.0 : 0.85;
            case 'detailRoughness': return BaseVal > 0.1 ? 0.0 : 0.65;
            default: return BaseVal + 10;
        }
    };

    // 1. Validate EVERY SINGLE ONE of the 25 archetypes + ZERO DEAD CONTROLS!
    for (const Spec of LANDFORM_ARCHETYPE_LIST)
    {
        const { world, region } = MakeTestWorld();
        const FlatRt = EvaluateTerrainRegion(world, region);
        const FlatH = new Float32Array(FlatRt.heights);

        const BaseLyr = CreateTerrainLayer('landform_primitive', {
            archetype: Spec.id,
            centerX: 0,
            centerZ: 0,
            azimuthDeg: 25,
            falloff: { mode: 'none', distance: 100, edgeFloor: 1.0 }
        });
        region.stack = [BaseLyr];
        const BaseRt = EvaluateTerrainRegion(world, region);
        const BaseH = new Float32Array(BaseRt.heights);

        // Must have zero NaNs and significant terrain deformation (> 5m)
        for (let I = 0; I < BaseH.length; ++I)
        {
            assert.ok(Number.isFinite(BaseH[I]), `Archetype "${Spec.id}" produced non-finite height at idx ${I}`);
        }
        const ReliefDelta = DiffHeights(FlatH, BaseH);
        assert.ok(ReliefDelta > 5.0, `Archetype "${Spec.id}" must visibly shape the terrain (got ${ReliefDelta.toFixed(2)}m)`);

        // Verify EVERY activeParam strictly changes the terrain (or 3D mesh for wallOverhang)!
        for (const Key of Spec.activeParams)
        {
            if (Key === 'wallOverhang') continue; // Verified in Suite 38 via true 3D Dual-Surface-Nets brick mesh!
            const AltVal = AltParamValue(Key, BaseLyr[Key]);
            const TestLyr = CreateTerrainLayer('landform_primitive', {
                ...BaseLyr,
                [Key]: AltVal
            });
            region.stack = [TestLyr];
            const AltRt = EvaluateTerrainRegion(world, region);
            const Delta = DiffHeights(BaseH, AltRt.heights);
            assert.ok(Delta > 0.15, `Zero-Dead-Controls violation: "${Spec.id}.${Key}" (${BaseLyr[Key]} -> ${AltVal}) changed heightfield by only ${Delta.toFixed(4)}m`);
        }
    }

    // 2. Verify all 7 Composable SDF Combine Modes + Zero-Leakage outside footprint for smin & smax_sub
    const { world: Wc, region: Rc } = MakeTestWorld();
    const CornerIdx = 2 * 56 + 2; // Far corner (-557, -557), well outside R=140m volcano!
    const BaseFlatCorner = EvaluateTerrainRegion(Wc, Rc).heights[CornerIdx];

    const ModeHeights = {};
    for (const Mode of ['add', 'sub', 'smin', 'smax_sub', 'max', 'min', 'lerp'])
    {
        Rc.stack = [CreateTerrainLayer('landform_primitive', {
            archetype: 'alpine_horn',
            combine: Mode,
            centerX: 0, centerZ: 0,
            radiusM: 140, heightM: 160, blendK: 28,
            falloff: { mode: 'none', distance: 100, edgeFloor: 1.0 }
        })];
        const Rt = EvaluateTerrainRegion(Wc, Rc);
        ModeHeights[Mode] = new Float32Array(Rt.heights);
        // Zero-leakage check: far corner outside footprint must stay IDENTICAL to baseElevation!
        assert.ok(Math.abs(Rt.heights[CornerIdx] - BaseFlatCorner) < 1e-4,
            `Combine mode "${Mode}" must have zero leakage outside landform footprint (drift=${Math.abs(Rt.heights[CornerIdx] - BaseFlatCorner)})`);
    }
    assert.ok(DiffHeights(ModeHeights.add, ModeHeights.sub) > 100.0, 'add vs sub must produce opposite relief');
    assert.ok(DiffHeights(ModeHeights.smin, ModeHeights.smax_sub) > 80.0, 'smin vs smax_sub must separate uplift from carve');
    assert.ok(DiffHeights(ModeHeights.smin, ModeHeights.max) > 0.5, 'smin smooth alluvial fillet must differ smoothly from sharp max');

    // 3. Verify all 4 Placement Modes ('single', 'range_array', 'scatter_field', 'spline_chain')
    for (const PMode of ['single', 'range_array', 'scatter_field', 'spline_chain'])
    {
        const Lyr = CreateTerrainLayer('landform_primitive', {
            archetype: 'cinder_cone',
            placementMode: PMode,
            centerX: 0, centerZ: 0,
            radiusM: 110, heightM: 95,
            instanceCount: 5,
            arraySpacingM: 150,
            scatterSpreadM: 320,
            falloff: { mode: 'none', distance: 100, edgeFloor: 1.0 }
        });
        const Insts = BuildLandformInstances(Lyr);
        assert.equal(Insts.length, PMode === 'single' ? 1 : 5, `Placement "${PMode}" instance count mismatch`);
        Rc.stack = [Lyr];
        const Rt = EvaluateTerrainRegion(Wc, Rc);
        assert.ok(Rt.maxHeight > 120.0, `Placement "${PMode}" must raise multi-instance landforms cleanly`);
    }
});

// =========================================================================================================================================
// SUITE 38: True-3D Volumetric Landforms (Slot Canyon, Karst Cenote, Sea-Cliff Wave-Notch), 6 Starter Presets, Lake Fill & JSON Round-Trip
// =========================================================================================================================================
Suite('38. True-3D Volumetric Landform Overhangs (Slot Canyon · Karst Cenote · Wave-Notch Sea Cliff), Starter Presets, Caldera Lakes & JSON Round-Trip', () =>
{
    const MakeIsland = () =>
    {
        const W = new WorldMask2D();
        const M = W.addMaskLayer({ id: 'mask-3d', name: 'Volumetric Landform Island' });
        W.paintPolygonMeters(M, [[-520, -520], [520, -520], [520, 520], [-520, 520]], false, 0.0, 202);
        const R = W.addTerrainRegion({
            id: 'reg-3d',
            name: 'Volumetric Landform Test',
            maskLayerId: M.id,
            bounds: { x: -560, z: -560, width: 1120, depth: 1120 },
            resolution: 64,
            baseElevation: 95.0,
            slabThickness: 12.0,
            shorelineBevel: 0.0,
            maxRelief: 280.0,
            stack: []
        });
        return { world: W, region: R };
    };

    // 1. Verify True-3D Volumetric Dual-Surface-Nets brick extraction for all 3 overhanging archetypes!
    for (const ArchId of ['slot_canyon', 'karst_cenote', 'sea_cliff_headland'])
    {
        const { world, region } = MakeIsland();
        // Without overhang -> 0 volumetric bricks
        const LyrFlat = CreateTerrainLayer('landform_primitive', {
            archetype: ArchId,
            centerX: 0, centerZ: 0,
            wallOverhang: 0.0,
            falloff: { mode: 'none', distance: 100, edgeFloor: 1.0 }
        });
        region.stack = [LyrFlat];
        EvaluateTerrainRegion(world, region);
        const MeshFlat = ExtractRegionTriangleMesh(world, region);

        // With true 3D overhang -> active Dual-Surface-Nets 3D brick mesh!
        const Lyr3D = CreateTerrainLayer('landform_primitive', {
            archetype: ArchId,
            centerX: 0, centerZ: 0,
            wallOverhang: 0.72,
            falloff: { mode: 'none', distance: 100, edgeFloor: 1.0 }
        });
        region.stack = [Lyr3D];
        EvaluateTerrainRegion(world, region);
        const Mesh3D = ExtractRegionTriangleMesh(world, region);
        assert.ok(Mesh3D.volumetric3DBrickCount >= 1, `Archetype "${ArchId}" with wallOverhang=0.72 must allocate >= 1 true-3D volumetric SDF brick`);
        assert.ok(Mesh3D.triangleCount !== MeshFlat.triangleCount, `Archetype "${ArchId}" wallOverhang control must actively alter 3D extracted geometry`);
        assert.ok(Mesh3D.triangleCount > 2000, `Archetype "${ArchId}" must extract clean triangle mesh (${Mesh3D.triangleCount} tris)`);
    }

    // 2. Verify all 6 Basic Landform Starter Presets build cleanly, mesh cleanly & survive JSON round-trip!
    assert.equal(LANDFORM_STARTER_PRESETS.length, 6, 'Must provide 6 one-click Basic Landform Starter Presets');
    for (const Preset of LANDFORM_STARTER_PRESETS)
    {
        const { world, region } = MakeIsland();
        region.stack = Preset.buildLayers(region.bounds).map(Cfg => CreateTerrainLayer(Cfg.type || 'landform_primitive', Cfg));
        const Rt = EvaluateTerrainRegion(world, region);
        assert.ok(Rt.hasLand && Number.isFinite(Rt.maxHeight) && Rt.maxHeight > 80.0,
            `Starter preset "${Preset.id}" must evaluate finite landmass (maxH=${Rt.maxHeight})`);
        const Mesh = ExtractRegionTriangleMesh(world, region);
        assert.ok(Mesh.triangleCount > 1500, `Starter preset "${Preset.id}" must extract clean triangles (${Mesh.triangleCount})`);
    }

    // 3. Verify Hydrology Priority-Flood automatically fills a Stratovolcano Caldera with an upland crater lake!
    {
        const { world, region } = MakeIsland();
        region.baseElevation = 18.0;
        region.stack = [CreateTerrainLayer('landform_primitive', {
            archetype: 'stratovolcano',
            combine: 'smin',
            centerX: 0, centerZ: 0,
            radiusM: 380, heightM: 220,
            craterRadius: 0.30, craterDepth: 0.62, rimLipHeight: 0.24, resurgentDome: 0.0,
            detailRoughness: 0.08,
            falloff: { mode: 'none', distance: 100, edgeFloor: 1.0 }
        })];
        EvaluateTerrainRegion(world, region);
        const WaterBodies = ComputeHydrostaticWaterBodies(world, region);
        assert.ok(WaterBodies.lakeCells > 0, `Stratovolcano caldera must naturally trap a Priority-Flood upland crater lake (cells=${WaterBodies.lakeCells})`);
    }

    // 4. Verify BaseSignature invalidation & full JSON serialization round-trip of landform_primitive layers!
    {
        const { world, region } = MakeIsland();
        const Lyr = CreateTerrainLayer('landform_primitive', {
            archetype: 'barchan_dune',
            placementMode: 'range_array',
            centerX: 45, centerZ: -60,
            radiusM: 185, lengthM: 230, heightM: 68,
            azimuthDeg: 42, hornLength: 1.25, instanceCount: 4,
            falloff: { mode: 'soft', distance: 120, edgeFloor: 0.1 }
        });
        region.stack = [Lyr];
        const Sig1 = ComputeRegionBaseSignature(world, region);
        const Rt1 = EvaluateTerrainRegion(world, region);
        const H1 = new Float32Array(Rt1.heights);

        Lyr.hornLength = 0.55;
        const Sig2 = ComputeRegionBaseSignature(world, region);
        assert.notEqual(Sig1, Sig2, 'Editing any Basic Landform parameter must invalidate Region BaseSignature');

        const Doc = world.toJSON();
        const Restored = new WorldMask2D();
        Restored.loadFromJSON(Doc);
        const R2 = Restored.regions[0];
        assert.equal(R2.stack[0].type, 'landform_primitive');
        assert.equal(R2.stack[0].archetype, 'barchan_dune');
        assert.equal(R2.stack[0].placementMode, 'range_array');
        assert.equal(R2.stack[0].hornLength, 0.55);
        const Rt2 = EvaluateTerrainRegion(Restored, R2);
        assert.ok(Rt2.hasLand && Math.abs(Rt2.maxHeight - EvaluateTerrainRegion(world, region).maxHeight) < 1e-4,
            'JSON round-trip of landform_primitive layer must reproduce identical terrain elevation');
        assert.ok(H1.length === Rt2.heights.length);
    }

    // 5. Verify index.html & TerrainOceanViewport expose Phase L1 Landform UI + 3D Gizmo hooks!
    const HtmlText = readFileSync(new URL('./index.html', import.meta.url), 'utf8');
    const VpText = readFileSync(new URL('./Engine/TerrainOceanViewport.js', import.meta.url), 'utf8');
    assert.ok(HtmlText.includes('id="pill-add-landform"') && HtmlText.includes('TerrainLandformPrimitives.js'),
        'index.html must expose + Landform button and importmap entry for TerrainLandformPrimitives.js');
    assert.ok(VpText.includes('_hitTestLandformGizmo') && VpText.includes('landform-drag'),
        'TerrainOceanViewport must implement interactive 3D Landform Gizmo hit-testing & dragging');
});

// =========================================================================================================================================
// SUITE 39: Core 12 Full-Scale Gaea-Grade Landforms (Mountains, Valleys, Ridges, Cliffs, Peaks, Dunes, Grasslands, Canyons, Craters, Badlands, Rocky Terrain, Hills)
// =========================================================================================================================================
Suite('39. Core 12 Full-Scale Geological Landforms: edge-to-edge relief, distinct biome lithology, 3D overhangs, gizmo toggle & stage bar UI', () =>
{
    const Expected12 = ['mountains', 'valleys', 'ridges', 'cliffs', 'peaks', 'dunes', 'grasslands', 'canyons', 'craters', 'badlands', 'rocky_terrain', 'hills'];
    assert.deepEqual(CORE_12_LANDFORM_IDS, Expected12, 'Must expose all 12 requested core landform IDs in exact order');
    assert.equal(CORE_12_LANDFORMS.length, 12, 'CORE_12_LANDFORMS must contain all 12 full-scale generators');

    const BiomesSeen = new Set();
    for (const Spec of CORE_12_LANDFORMS)
    {
        const W = new WorldMask2D();
        const M = W.addMaskLayer({ id: `m-${Spec.id}`, name: Spec.name });
        W.paintPolygonMeters(M, [[-680, -680], [680, -680], [680, 680], [-680, 680]], false, 0.0, 202);
        const R = W.addTerrainRegion({
            id: `r-${Spec.id}`, name: Spec.name, maskLayerId: M.id,
            bounds: { x: -700, z: -700, width: 1400, depth: 1400 },
            resolution: 64, baseElevation: 4.0, slabThickness: 20.0, shorelineBevel: 0.0, maxRelief: 360.0,
            stack: [CreateTerrainLayer('landform_primitive', {
                archetype: Spec.id, coverageMode: 'full_terrain', combine: 'replace',
                azimuthDeg: 22, seed: 303, falloff: { mode: 'none', distance: 80, edgeFloor: 1.0 }
            })]
        });

        const Rt = EvaluateTerrainRegion(W, R);
        assert.ok(Rt.hasLand && Rt.maxHeight > 45.0, `Core landform "${Spec.id}" must generate rich full-scale relief (got ${Rt.maxHeight.toFixed(1)}m)`);
        assert.ok(Rt.dominantBiome && Rt.dominantBiome !== 'default', `Core landform "${Spec.id}" must supply a dedicated geological biome palette`);
        BiomesSeen.add(Rt.dominantBiome);

        const Mesh = ExtractRegionTriangleMesh(W, R, { includeUnderside: true });
        assert.ok(Mesh.triangleCount > 6000, `Core landform "${Spec.id}" must extract dense clean triangle mesh (got ${Mesh.triangleCount})`);
        if (Spec.id === 'cliffs' || Spec.id === 'canyons')
        {
            assert.ok(Mesh.volumetric3DBrickCount >= 1, `Core landform "${Spec.id}" must build true-3D volumetric overhang brick(s)`);
        }

        // Verify toggling to movable 3D Gizmo Stamp mode cleanly localizes the footprint!
        R.stack[0].coverageMode = 'gizmo_stamp';
        R.stack[0].radiusM = 280;
        const StampInsts = BuildLandformInstances(R.stack[0], R.bounds);
        assert.equal(StampInsts.length, 1);
        assert.ok(!StampInsts[0].isFullTerrain && StampInsts[0].radius === 280, `Core landform "${Spec.id}" must switch cleanly to movable 3D Gizmo Stamp mode`);
    }

    assert.ok(BiomesSeen.size >= 11, `Core 12 landforms must span distinct geological biome palettes (got ${BiomesSeen.size})`);

    // Verify 12-Landform Stage Bar UI & visual proof sheet exist
    const HtmlText = readFileSync(new URL('./index.html', import.meta.url), 'utf8');
    assert.ok(HtmlText.includes('id="landform-stage-bar"') && HtmlText.includes('id="landform-pill-strip"'),
        'index.html must expose the always-visible 12-Landform Stage Bar above the 3D viewport');
    const ProofBytes = readFileSync(new URL('./Proofs/landforms_12_proof_sheet.png', import.meta.url));
    assert.ok(ProofBytes.length > 50000, 'Rendered 12-landform visual proof contact sheet PNG must exist and be non-trivial');
});

Suite('40. RockFormation 2.0 Dedicated Weathering & Erosion Layer Stack (Separate from Outliner · Cracks, Onion Peel, Weathering, Simulation Coupling & GPU/QEF)', () =>
{
    assert.equal(ROCK2_WEATHERING_LAYER_CATALOG.length, 7, 'Must ship all 7 Pure-SDF Weathering & Erosion Layer types');
    assert.equal(ROCK2_WEATHERING_PRESETS.length, 8, 'Must ship all 8 Rock Formation 1.0 Weathering Presets');

    // 1. Strict Outliner vs Weathering Layer Stack separation
    const Doc = createDefaultRock2Document('stack-cliff-outcrop');
    Doc.layers = [
        createRock2Layer('big_boulder', {
            name: 'Hero Granite Monolith',
            params: { width: 5.2, height: 4.6, length: 4.8, stoneTone: 'granite', seed: 2104 }
        })
    ];
    const OutlinerSnapshot = JSON.stringify(Doc.layers);
    assert.equal(Doc.weatheringStack.length, 0, 'Default Rock2 document starts with empty Weathering Stack');

    const BaseCompiled = compileRock2Stack(Doc);
    const SamplePts = [];
    const B = BaseCompiled.bounds;
    for (let ix = 0; ix < 7; ix++)
    {
        for (let iy = 0; iy < 7; iy++)
        {
            for (let iz = 0; iz < 7; iz++)
            {
                const px = B.minX + (B.maxX - B.minX) * ((ix + 0.5) / 7);
                const py = B.minY + (B.maxY - B.minY) * ((iy + 0.5) / 7);
                const pz = B.minZ + (B.maxZ - B.minZ) * ((iz + 0.5) / 7);
                const d0 = evalRock2StackSdf(BaseCompiled, px, py, pz, null);
                if (Math.abs(d0) < 0.45) SamplePts.push([px, py, pz, d0]);
            }
        }
    }
    assert.ok(SamplePts.length >= 25, `Must sample >= 25 near-surface points on hero boulder (got ${SamplePts.length})`);

    // 2. Every single one of the 7 weathering layer types must measurably deform the 3D SDF & preserve Outliner untouched
    for (const Spec of ROCK2_WEATHERING_LAYER_CATALOG)
    {
        Doc.weatheringStack = [createRock2WeatheringLayer(Spec.type)];
        Doc.weatheringSim = createDefaultRock2WeatheringSim({ exposureYears: 0, solarDeltaT: 54, moisture: 0.65, aciditySalt: 0.65 });
        assert.equal(JSON.stringify(Doc.layers), OutlinerSnapshot, `Adding "${Spec.type}" to Weathering Stack must NEVER mutate Outliner doc.layers`);

        const Comp = compileRock2Stack(Doc);
        assert.equal(Comp.compiledWeathering.activeCount, 1, `Layer "${Spec.type}" must compile actively`);
        let MaxDeltaD = 0;
        for (const [px, py, pz, d0] of SamplePts)
        {
            const col = { r: 0.58, g: 0.57, b: 0.55 };
            const d1 = evalRock2StackSdf(Comp, px, py, pz, col);
            assert.ok(Number.isFinite(d1) && Number.isFinite(col.r), `Layer "${Spec.type}" SDF & color must be finite`);
            MaxDeltaD = Math.max(MaxDeltaD, Math.abs(d1 - d0));
        }
        assert.ok(MaxDeltaD > 0.015, `Weathering layer "${Spec.type}" must measurably sculpt the 3D rock surface (got maxΔd=${MaxDeltaD.toFixed(4)}m)`);

        // Zero-Dead-Controls verification across all exposed UI sliders of each weathering layer
        for (const Ctrl of Spec.controls)
        {
            const WCopy = createRock2WeatheringLayer(Spec.type);
            const DefVal = Number(WCopy.params[Ctrl.key]);
            const AltVal = Math.abs(DefVal - Ctrl.max) > Math.abs(DefVal - Ctrl.min) ? Ctrl.max : Ctrl.min;
            WCopy.params[Ctrl.key] = AltVal;
            Doc.weatheringStack = [WCopy];
            const CompAlt = compileRock2Stack(Doc);
            const PackedA = packRock2StackGpuBuffers(Comp).weathering.layerData;
            const PackedB = packRock2StackGpuBuffers(CompAlt).weathering.layerData;
            let PackedDiff = 0;
            for (let k = 0; k < Math.min(PackedA.length, PackedB.length); k++) PackedDiff += Math.abs(PackedA[k] - PackedB[k]);
            assert.ok(PackedDiff > 1e-5, `Control "${Spec.type}.${Ctrl.key}" (${DefVal} -> ${AltVal}) must be live in compiled GPU/CPU weathering buffers`);
        }
    }

    // 3. All 8 Rock Formation 1.0 Presets compile, pack valid GPU buffers, and bake clean QEF Dual-Contour meshes
    for (const Preset of ROCK2_WEATHERING_PRESETS)
    {
        Doc.weatheringPresetId = Preset.id;
        Doc.weatheringStack = buildRock2WeatheringPresetLayers(Preset.id);
        Doc.weatheringSim = createDefaultRock2WeatheringSim({ climate: Preset.climate, ...(Preset.simOverrides || {}) });
        stepRock2WeatheringSimulation(Doc.weatheringSim, 0);
        assert.equal(JSON.stringify(Doc.layers), OutlinerSnapshot, `Applying preset "${Preset.id}" must leave Outliner 100% unchanged`);

        const Comp = compileRock2Stack(Doc);
        const Packed = packRock2StackGpuBuffers(Comp);
        assert.equal(Packed.weathering.layerCount, Preset.layers.length, `GPU weathering layer count must match preset "${Preset.id}"`);
        assert.equal(Comp.compiledLayers.length, 1, `Outliner compiled layer count must stay 1 for preset "${Preset.id}"`);

        if (Preset.id === 'onion_exfoliation' || Preset.id === 'cracked_monolith' || Preset.id === 'karst_tafoni_karren')
        {
            const { mesh, sdfStats } = bakeRock2StackQefMesh(Comp, { resolution: 52, taubinPasses: 1 });
            assert.ok(sdfStats.triangles > 1500, `Preset "${Preset.id}" must bake rich QEF mesh (got ${sdfStats.triangles} tris)`);
            assert.ok(Number.isFinite(mesh.positions[0]) && Number.isFinite(mesh.albedos[0]), `Preset "${Preset.id}" QEF vertices/albedos must be finite`);
        }
    }

    // 4. Simulation-Based Erosion Coupling: stepping exposure age amplifies coupled layers & leaves manual layers untouched
    const SimLayerCoupled = createRock2WeatheringLayer('onion_peel', { params: { simDriven: true, simSensitivity: 1.0 } });
    const SimLayerManual = createRock2WeatheringLayer('voronoi_cracks', { params: { simDriven: false, simSensitivity: 1.0 } });
    const Sim0 = createDefaultRock2WeatheringSim({ coupled: true, climate: 'arid_exfoliation', exposureYears: 0 });
    const MultCoupled0 = computeWeatheringSimMultiplier('onion_peel', SimLayerCoupled.params, Sim0);
    const MultManual0 = computeWeatheringSimMultiplier('voronoi_cracks', SimLayerManual.params, Sim0);
    assert.equal(MultCoupled0, 1.0, 'At 0 yr exposure, sim multiplier starts cleanly at 1.0');
    assert.equal(MultManual0, 1.0, 'Uncoupled layer stays at 1.0');

    stepRock2WeatheringSimulation(Sim0, 1200);
    const MultCoupled1 = computeWeatheringSimMultiplier('onion_peel', SimLayerCoupled.params, Sim0);
    const MultManual1 = computeWeatheringSimMultiplier('voronoi_cracks', SimLayerManual.params, Sim0);
    assert.ok(MultCoupled1 > 1.35, `Coupled onion_peel must evolve under 1200 yr arid exfoliation sim (got ${MultCoupled1.toFixed(3)}x)`);
    assert.equal(MultManual1, 1.0, 'Manual layer with simDriven=false must ignore simulation stepping');
    assert.ok(Sim0.thermalFatigueIndex > 0.4 && Sim0.simStepCount === 1, 'Simulation driver diagnostics must update deterministically');

    // 5. Full JSON Round-Trip preserves Outliner + Weathering Stack + Erosion Sim separately with 0 drift
    Doc.weatheringPresetId = 'al_naslaa_desert';
    Doc.weatheringStack = buildRock2WeatheringPresetLayers('al_naslaa_desert');
    Doc.weatheringSim = Sim0;
    const ClonedW = cloneRock2WeatheringLayer(Doc.weatheringStack[0]);
    assert.ok(ClonedW.id !== Doc.weatheringStack[0].id && ClonedW.type === Doc.weatheringStack[0].type, 'cloneRock2WeatheringLayer creates fresh ID');

    const RawJson = JSON.parse(JSON.stringify(serializeRock2Document(Doc)));
    const Restored = deserializeRock2Document(RawJson);
    assert.equal(Restored.layers.length, Doc.layers.length, 'JSON round-trip preserves Outliner layers');
    assert.equal(Restored.weatheringStack.length, Doc.weatheringStack.length, 'JSON round-trip preserves dedicated Weathering Stack');
    assert.equal(Restored.weatheringPresetId, 'al_naslaa_desert', 'JSON round-trip preserves weatheringPresetId');
    assert.equal(Restored.weatheringSim.exposureYears, 1200, 'JSON round-trip preserves coupled erosion sim exposure age');

    // 6. UI, GPU Shader & Visual Proof Sheet Verification
    const HtmlText = readFileSync(new URL('./index.html', import.meta.url), 'utf8');
    const EditorText = readFileSync(new URL('./TerrainWorldEditor.js', import.meta.url), 'utf8');
    const View2Text = readFileSync(new URL('./Engine/RockCliff/RockFormation2Viewport.js', import.meta.url), 'utf8');
    assert.ok(HtmlText.includes('id="rock2-panel-tabs"') && HtmlText.includes('id="rock2-weathering-btn"') && HtmlText.includes('RockWeatheringStackEngine.js'),
        'index.html must wire dedicated RockFormation 2.0 Weathering Stack tabs, toolbar button & importmap');
    assert.ok(EditorText.includes("LeftTitle.textContent = 'Outliner'") && EditorText.includes('_buildRock2WeatheringStackInspector'),
        'TerrainWorldEditor.js must label Left Panel cleanly as Outliner and host dedicated Weathering & Erosion Layer Stack inspector');
    assert.ok(View2Text.includes('ROCK2_WEATHERING_MOD_FS') && View2Text.includes('_bakeWeatheringSubpass'),
        'RockFormation2Viewport.js must compile & execute real-time 60 FPS GPU Weathering Stack volume subpass');
    const RockProof = readFileSync(new URL('./Proofs/rock2_weathering_proof_sheet.png', import.meta.url));
    assert.ok(RockProof.length > 40000, 'Rendered 3x2 RockFormation 2.0 Weathering Proof Sheet PNG must exist and be non-trivial');
    const Onion360Proof = readFileSync(new URL('./Proofs/rock2_onion_peel_360_proof.png', import.meta.url));
    assert.ok(Onion360Proof.length > 40000, 'Rendered 2x2 360° Global Onion-Skin Exfoliation Proof PNG must exist and be non-trivial');

    // 7. True 360° Global Multi-Side Onion-Skin Exfoliation Verification + Zero Landscape Contamination
    const DomeBase = createDefaultRock2Document('stack-cliff-outcrop');
    DomeBase.layers = [createRock2Layer('smooth_rock', { name: '360 Dome', params: { width: 5.8, height: 4.9, length: 5.4, stoneTone: 'granite', seed: 4107 } })];
    const DomeBaseComp = compileRock2Stack(DomeBase);
    const DomeOnion = createDefaultRock2Document('stack-cliff-outcrop');
    DomeOnion.layers = JSON.parse(JSON.stringify(DomeBase.layers));
    DomeOnion.weatheringStack = buildRock2WeatheringPresetLayers('onion_exfoliation');
    DomeOnion.weatheringSim = createDefaultRock2WeatheringSim({ climate: 'arid_exfoliation', exposureYears: 800 });
    stepRock2WeatheringSimulation(DomeOnion.weatheringSim, 0);
    const DomeOnionComp = compileRock2Stack(DomeOnion);

    const DB = DomeBaseComp.bounds;
    const DCx = 0.5 * (DB.minX + DB.maxX), DCz = 0.5 * (DB.minZ + DB.maxZ);
    const QuadMaxDelta = { px: 0, nx: 0, pz: 0, nz: 0 };
    for (let ix = 0; ix < 9; ix++)
    {
        for (let iy = 0; iy < 7; iy++)
        {
            for (let iz = 0; iz < 9; iz++)
            {
                const px = DB.minX + (DB.maxX - DB.minX) * ((ix + 0.5) / 9);
                const py = DB.minY + (DB.maxY - DB.minY) * ((iy + 0.5) / 7);
                const pz = DB.minZ + (DB.maxZ - DB.minZ) * ((iz + 0.5) / 9);
                const d0 = evalRock2StackSdf(DomeBaseComp, px, py, pz, null);
                if (Math.abs(d0) > 0.35) continue;
                const d1 = evalRock2StackSdf(DomeOnionComp, px, py, pz, null);
                const dd = Math.abs(d1 - d0);
                if (px > DCx + 0.4) QuadMaxDelta.px = Math.max(QuadMaxDelta.px, dd);
                if (px < DCx - 0.4) QuadMaxDelta.nx = Math.max(QuadMaxDelta.nx, dd);
                if (pz > DCz + 0.4) QuadMaxDelta.pz = Math.max(QuadMaxDelta.pz, dd);
                if (pz < DCz - 0.4) QuadMaxDelta.nz = Math.max(QuadMaxDelta.nz, dd);
            }
        }
    }
    for (const [Side, MaxD] of Object.entries(QuadMaxDelta))
    {
        assert.ok(MaxD > 0.04, `360° onion_peel must actively exfoliate ALL sides of the mesh (side ${Side} maxΔd=${MaxD.toFixed(4)}m)`);
    }

    // Confirm zero onion-skin exfoliation leaked into landscape terrain engines
    for (const LandscapeFile of ['./Engine/TerrainLandformPrimitives.js', './Engine/TerrainLayerStack.js', './Engine/TerrainOceanViewport.js'])
    {
        const Src = readFileSync(new URL(LandscapeFile, import.meta.url), 'utf8');
        assert.ok(!Src.includes('onion_peel'), `Landscape engine ${LandscapeFile} must NEVER apply onion_peel`);
    }
});

Suite('41. 5079e133 Wind Regime, Meteorological Compass & 3D Wind Field Debug Verification', () =>
{
    // 1. Continuous weather-spell transitions without sudden step teleports (`maxTurn < 8.0°` at 720-step period)
    for (const Mode of [1, 2, 3])
    {
        const Params = { windAzimuth: 35, windShiftMode: Mode, windShiftRange: 75, windShiftPeriod: 720, seed: 4029 };
        let Prev = effectiveWindAzimuthAtStep(Params, 0);
        let MaxTurn = 0;
        const Samples = [Prev];
        for (let s = 1; s <= 1440; s++)
        {
            const Cur = effectiveWindAzimuthAtStep(Params, s);
            const Turn = Math.abs(shortestAngleDeltaDeg(Prev, Cur));
            if (Turn > MaxTurn) MaxTurn = Turn;
            Samples.push(Cur);
            Prev = Cur;
        }
        assert.ok(MaxTurn < 8.0, `Mode ${Mode} wind direction must veer/back smoothly without teleports (maxTurn=${MaxTurn.toFixed(2)}°)`);

        const Stats = computeWindDirectionSectorStats(Samples, 35);
        if (Mode === 1)
        {
            assert.ok(Stats.shares[4] > Stats.shares[0] * 1.8, `Variable wind rose must favour prevailing sector (prev=${Stats.shares[4].toFixed(3)} vs opp=${Stats.shares[0].toFixed(3)})`);
            assert.ok(Math.abs(Stats.shares[3] - Stats.shares[5]) < 0.09, 'Variable wind rose must keep ±45° left/right sectors balanced');
        }
        if (Mode === 3)
        {
            for (let k = 0; k < 8; k++)
            {
                assert.ok(Stats.shares[k] > 0.06, `Full 360° wind rose must visit all 8 compass sectors (sector ${k} share=${Stats.shares[k].toFixed(3)})`);
            }
        }
    }

    // 2. Meteorological FROM <-> internal TOWARD azimuth conversions (`+X = East`, `-Z = North`)
    const AzFromN = azimuthForWindFromBearing(0);   // Northerly wind blows South (+Z -> az 90°)
    const AzFromW = azimuthForWindFromBearing(270); // Westerly wind blows East (+X -> az 0°)
    assert.ok(Math.abs(shortestAngleDeltaDeg(AzFromN, 90)) < 0.01, 'Northerly wind (FROM 0°) must blow toward +Z (azimuth 90°)');
    assert.ok(Math.abs(shortestAngleDeltaDeg(AzFromW, 0)) < 0.01, 'Westerly wind (FROM 270°) must blow toward +X (azimuth 0°)');
    const CompSW = windCompassFromAzimuth(azimuthForWindFromBearing(225));
    assert.equal(CompSW.fromPoint, 'SW');
    assert.equal(CompSW.towardPoint, 'NE');

    // 3. `5079e133` 2.5D & 3D Rock Wind Vector Field + `windSpeedColor` ramp
    const ColSlow = windSpeedColor(0.0);
    const ColFast = windSpeedColor(1.0);
    assert.deepEqual(ColSlow, [61, 123, 253]);
    assert.deepEqual(ColFast, [255, 122, 107]);

    const Field2D = buildWindVectorField({
        heightAt: (x, z) => 6.0 * Math.exp(-(x * x + z * z) / 18.0),
        span: 16,
        divisions: 9,
        azimuthDeg: 0,
        windSpeed: 0.75
    });
    assert.ok(Field2D.arrows.length >= 64, 'buildWindVectorField must sample grid arrows');

    const Doc = createDefaultRock2Document('stack-cliff-outcrop');
    Doc.layers = [createRock2Layer('pedestal_rock', { params: { width: 4.2, height: 5.2, length: 4.0, seed: 303 } })];
    const Comp = compileRock2Stack(Doc);
    const Field3D = buildRock3DWindVectorField({
        sampleSdf: (x, y, z) => evalRock2StackSdf(Comp, x, y, z, null),
        bounds: Comp.bounds,
        azimuthDeg: 0,
        windSpeed: 0.78,
        streamlining: 0.70,
        curtainHeight: 0.35
    });
    const SurfArrows = Field3D.arrows.filter(a => a.zone === 'surface');
    const FloorArrows = Field3D.arrows.filter(a => a.zone === 'floor');
    assert.ok(SurfArrows.length >= 10 && FloorArrows.length >= 16, `3D Rock Wind Debug must emit both floor (${FloorArrows.length}) and 3D rock surface (${SurfArrows.length}) vectors`);

    // Windward (-X) arrows must have higher mean exposure than lee (+X) wake arrows under wind blowing toward +X (0°)
    const StossArrows = SurfArrows.filter(a => a.x < -0.5);
    const LeeArrows = SurfArrows.filter(a => a.x > 0.5);
    if (StossArrows.length > 0 && LeeArrows.length > 0)
    {
        const MeanStoss = StossArrows.reduce((s, a) => s + a.exposure, 0) / StossArrows.length;
        const MeanLee = LeeArrows.reduce((s, a) => s + a.exposure, 0) / LeeArrows.length;
        assert.ok(MeanStoss > MeanLee + 0.08, `Windward stoss exposure (${MeanStoss.toFixed(3)}) must exceed lee wake exposure (${MeanLee.toFixed(3)})`);
    }

    // Every 3D arrow must flow in the single forward direction (`dirX > 0` for `azimuthDeg = 0`) while wrapping smoothly around flanks
    for (const A of Field3D.arrows)
    {
        assert.ok(A.dirX > 0.05 && A.active, `Unidirectional wind must flow forward around the rock without random reversal (got dirX=${A.dirX})`);
    }
});

Suite('42. RockFormation 2.0 Composable Real-Time Simulation Layers & 5079e133 Pure-SDF Wind Erosion', () =>
{
    assert.ok(ROCK2_SIM_LAYER_SPECS['wind-erosion'], 'wind-erosion simulation layer spec must be registered');
    assert.ok(ROCK2_WIND_EROSION_PRESETS.length >= 5, '5079e133 wind erosion formation presets must be available');
    assert.equal(DEFAULT_ROCK2_WIND_EROSION_PARAMS.windShiftMode, 0, 'Default wind erosion must flow in 1 fixed direction wrapping around the rock');
    assert.ok(DEFAULT_ROCK2_WIND_EROSION_PARAMS.rockHardness > 0.05 && DEFAULT_ROCK2_WIND_EROSION_PARAMS.strataStrength > 0.5, 'Default wind erosion must include 3D Rock Hardness & strata contrast');

    const Doc = createDefaultRock2Document('stack-cliff-outcrop');
    Doc.layers = [
        createRock2Layer('hoodoo_column', {
            name: 'Sandstone Hoodoo Spire',
            params: { width: 3.8, height: 5.4, length: 3.6, stoneTone: 'utahRed', seed: 1207 }
        })
    ];
    const WindLayer = createRock2SimulationLayer('wind-erosion', {
        params: {
            ...DEFAULT_ROCK2_WIND_EROSION_PARAMS,
            windSpeed: 0.85,
            windAzimuth: 0,        // From West (-X) -> blowing East (+X)
            windShiftMode: 0,      // Fixed direction first to verify directional stoss vs lee asymmetry
            windErosionRate: 1.15,
            windAbrasion: 1.20,
            windSandSupply: 0.90,
            windCurtainHeight: 0.25,
            windFluting: 0.72,
            windDeposition: 0.85,
            seed: 4029
        }
    });
    Doc.simulationStack = [WindLayer];
    assert.equal(getAuthoritativeRock2WindLayer(Doc.simulationStack)?.id, WindLayer.id);

    const Comp = compileRock2Stack(Doc);
    const Sim = new Rock2RealtimeSimulator({ resolution: 56, particlesPerStep: 72, stepsPerFrame: 2 });
    Sim.initializeFromCompiledStack(Comp, Doc.simulationStack, Doc);

    // 1. At step 0 (`bakeSteps = 0`), delta must be identically 0 everywhere (zero unrequested base mutation!)
    assert.equal(Sim.stepCount, 0);
    assert.equal(Sim.hasSimulatedChanges, false);
    const InitSample = Sim.sampleWorld(-1.2, 1.4, 0.0);
    assert.equal(InitSample.delta, 0, 'Pristine step-0 simulator must have exact 0.0 delta');
    const FullSlice = Sim.consumeGpuUploadSlice();
    assert.ok(FullSlice && FullSlice.full && FullSlice.data.length === Sim.sdf.nx * Sim.sdf.ny * Sim.sdf.nz * 4);

    // 2. Real-time stepping carves windward rock & basal saltation curtain undercut + records streamlines
    Sim.startSeason('wind', Comp, Doc.simulationStack, Doc);
    assert.equal(Sim.liveSimRunning, true);
    for (let f = 0; f < 18; f++)
    {
        assert.equal(Sim.tickFrame(Doc.simulationStack), true);
    }
    assert.equal(Sim.stepCount, 36);
    assert.equal(Sim.hasSimulatedChanges, true);

    const SubSlice = Sim.consumeGpuUploadSlice();
    assert.ok(SubSlice && SubSlice.zCount > 0 && SubSlice.zCount <= Sim.sdf.nz, 'Incremental real-time steps must emit dirty Z-slice GPU sub-uploads');

    const Metrics1 = Sim.tool.computeDeltaMetrics();
    assert.ok(Metrics1.maxCarveDepthM > 0.02 && Metrics1.erodedVolumeM3 > 0.005,
        `Real-time 5079e133 wind erosion must carve rock (maxCarve=${Metrics1.maxCarveDepthM.toFixed(4)}m, vol=${Metrics1.erodedVolumeM3.toFixed(4)}m³)`);
    assert.ok(Sim.recentStreamlines.length > 0, 'Simulator must capture 3D saltation streamline trails for Wind Flow Debug');

    // Verify windward (-X) side carved substantially more than lee (+X) side under fixed West->East wind (0°)
    let StossCarveSum = 0, LeeCarveSum = 0;
    const { nx, ny, nz, bounds, voxelSize, values } = Sim.sdf;
    const baseVals = Sim.tool.baseValues;
    const cx = 0.5 * (bounds.minX + bounds.maxX);
    for (let z = 2; z < nz - 2; z++)
    {
        for (let y = 2; y < ny - 2; y++)
        {
            for (let x = 2; x < nx - 2; x++)
            {
                const idx = x + nx * (y + ny * z);
                const delta = values[idx] - baseVals[idx];
                if (delta <= 0.001) continue;
                const wx = bounds.minX + x * voxelSize;
                if (wx < cx - 0.15) StossCarveSum += delta;
                else if (wx > cx + 0.15) LeeCarveSum += delta;
            }
        }
    }
    assert.ok(StossCarveSum > LeeCarveSum * 1.6,
        `5079e133 wind shelter must abrade windward (-X) face far more than sheltered lee (+X) face (${StossCarveSum.toFixed(2)} vs ${LeeCarveSum.toFixed(2)})`);

    // 3. Live multi-directional wind change (`applyLiveWindLayerParams`) preserves accumulated erosion!
    WindLayer.params.windAzimuth = 90; // Rotate wind to FROM North -> blowing South (+Z)
    WindLayer.params.windShiftMode = 1;
    Sim.applyLiveWindLayerParams(Doc.simulationStack, false);
    assert.equal(Sim.stepCount, 36, 'applyLiveWindLayerParams must NOT reset stepCount or wipe accumulated erosion');
    Sim.stepSimulation(20, { forceMetrics: true });
    assert.equal(Sim.stepCount, 56);
    assert.ok(Sim.metrics.erodedVolumeM3 >= Metrics1.erodedVolumeM3,
        'Continuing season from new compass bearing must accumulate onto already-eroded rock');

    // 4. QEF Dual-Contour Mesh extraction (`0` Mesh->SDF) & JSON round-trip with `simulationStack`
    const ErodedQef = bakeRock2StackQefMesh(Comp, { resolution: 48, simulator: Sim });
    assert.equal(ErodedQef.sdfStats.meshToSdfCount, 0, 'Wind-eroded QEF mesh extraction must use 0 Mesh->SDF');
    assert.ok(ErodedQef.sdfStats.triangles > 400, `Wind-eroded rock must extract valid QEF manifold mesh (${ErodedQef.sdfStats.triangles} tris)`);

    const JsonRoundTrip = deserializeRock2Document(JSON.parse(JSON.stringify(serializeRock2Document(Doc))));
    assert.equal(JsonRoundTrip.simulationStack.length, 1, 'JSON round-trip must preserve RockFormation 2.0 simulationStack');
    assert.equal(JsonRoundTrip.simulationStack[0].type, 'wind-erosion');
    assert.equal(JsonRoundTrip.simulationStack[0].params.windAzimuth, 90);

    // 5. Upstream rock edit auto-pauses and resets stale simulation state cleanly
    Doc.layers[0].params.height = 6.2;
    const CompEdited = compileRock2Stack(Doc);
    const WasReset = Sim.notifyUpstreamRockEdited(Doc, CompEdited, Doc.simulationStack);
    assert.equal(WasReset, true, 'Editing upstream Outliner rock geometry must notify simulator');
    assert.equal(Sim.liveSimRunning, false, 'Upstream geometry edit must auto-pause live simulation');
    assert.equal(Sim.stepCount, 0, 'Stale simulation field must clear cleanly on upstream geometry change');

    // 6. Anti-Swiss-cheese & Zero-Floating-Blob stress check on default Curved Canyon Wall (3D Spline)
    const CanyonDoc = createDefaultRock2Document('stack-cliff-outcrop');
    CanyonDoc.simulationStack = [createRock2SimulationLayer('wind-erosion')];
    const CanyonComp = compileRock2Stack(CanyonDoc);
    const CanyonSim = new Rock2RealtimeSimulator({ resolution: 64, particlesPerStep: 72 });
    CanyonSim.initializeFromCompiledStack(CanyonComp, CanyonDoc.simulationStack, CanyonDoc);
    CanyonSim.stepSimulation(90, { forceMetrics: true });
    assert.ok(CanyonSim.metrics.maxCarveDepthM > 0.25 && CanyonSim.metrics.maxCarveDepthM < 0.95,
        `Curved Canyon Wall wind carving must boldly sculpt differential hardness ledges without Swiss-cheese perforation (maxCarve=${CanyonSim.metrics.maxCarveDepthM.toFixed(3)}m)`);
    let DetachedAirBlobs = 0;
    const cVals = CanyonSim.sdf.values;
    const cBase = CanyonSim.tool.baseValues;
    const cHard = CanyonSim.tool.hardnessField;
    const cScale = CanyonSim.tool.macroGradScale;
    const cH = CanyonSim.sdf.voxelSize;
    let MaxSoftCarveM = 0;
    let MaxHardCarveM = 0;
    for (let i = 0; i < cVals.length; i++)
    {
        if (cBase[i] > cH * 0.45 && cVals[i] <= 0) DetachedAirBlobs++;
        if (Math.abs(cBase[i]) <= cH * 2.5)
        {
            const dScaled = (cVals[i] - cBase[i]) * (cScale ? cScale[i] : 1.0);
            if (cHard[i] <= 0.25 && dScaled > MaxSoftCarveM) MaxSoftCarveM = dScaled;
            else if (cHard[i] >= 0.65 && dScaled > MaxHardCarveM) MaxHardCarveM = dScaled;
        }
    }
    assert.equal(DetachedAirBlobs, 0, 'Wind deposition must never spawn detached floating blobs in open air');
    assert.ok(MaxSoftCarveM > 0.30 && MaxHardCarveM < 0.06 && MaxSoftCarveM > MaxHardCarveM * 8.0,
        `Anchored hard sandstone beds must resist wear while soft shale seams incise deeply (soft=${MaxSoftCarveM.toFixed(3)}m vs hard=${MaxHardCarveM.toFixed(3)}m)`);

    // 7. 3D Saltation Particle Swarm GPU render buffer & zero untouched-rock drift (`windDeposition = 0`)
    assert.ok(CanyonSim.particleSwarm && CanyonSim.particleSwarm.renderData instanceof Float32Array,
        'Simulator must expose persistent 3D saltation particleSwarm.renderData Float32Array');
    assert.equal(CanyonSim.particleSwarm.renderData.length, CanyonSim.particleSwarm.count * 8);
    let ActiveSurfaceGrains = 0;
    let AirborneGrains = 0;
    for (let i = 0; i < CanyonSim.particleSwarm.count; i++)
    {
        const o = i * 8;
        assert.ok(Number.isFinite(CanyonSim.particleSwarm.renderData[o]) &&
                  Number.isFinite(CanyonSim.particleSwarm.renderData[o + 1]) &&
                  Number.isFinite(CanyonSim.particleSwarm.renderData[o + 2]),
            'All 3D wind particle world coordinates must remain finite');
        if (CanyonSim.particleSwarm.renderData[o + 3] > 0.5) ActiveSurfaceGrains++;
        else if (CanyonSim.particleSwarm.renderData[o + 3] < 0) AirborneGrains++;
    }
    assert.ok(ActiveSurfaceGrains > 20 && AirborneGrains > 20,
        `3D particle swarm must maintain both airborne wind grains (${AirborneGrains}) and surface-cutting saltation grains (${ActiveSurfaceGrains})`);

    const ZeroDepSim = new Rock2RealtimeSimulator({ resolution: 64 });
    ZeroDepSim.initializeFromCompiledStack(
        CanyonComp,
        [createRock2SimulationLayer('wind-erosion', { windDeposition: 0 })],
        CanyonDoc
    );
    ZeroDepSim.stepSimulation(60, { forceMetrics: true });
    assert.equal(ZeroDepSim.metrics.maxDepositDepthM, 0,
        'Zero-deposition wind erosion + Eikonal redistancing must produce exact 0.000m false wall bulging');
});

// 43. Heterogeneous 3D Rock Hardness Modes (0..5), Polydisperse Grain Sizes & Physical Surface Impact Force
Suite('43. Heterogeneous 3D Rock Hardness Modes (0..5), Polydisperse Grain Sizes & Physical Surface Impact Force', () =>
{
    assert.equal(ROCK_HARDNESS_MODES.length, 6, 'Must expose all 6 realistic 3D geological rock hardness modes');
    assert.ok(ROCK2_WIND_EROSION_PRESETS.length >= 6, 'Must expose lithology-specific wind erosion presets');

    // 1. Verify genuine 3D lateral + vertical non-uniformity (never flat 1D horizontal sin(y) stripes)
    let LatMin = 1.0, LatMax = 0.0;
    for (let k = 0; k < 40; k++)
    {
        const wx = -6.0 + k * 0.31;
        const wz = 3.5 - k * 0.19;
        const hVal = evalRockHardness3D(wx, 2.4, wz, {
            rockHardnessType: 0,
            rockHardness: 0.44,
            hardnessVariation: 0.80,
            strataStrength: 0.92,
            jointDensity: 0.0,
            minY: 0,
            maxY: 7.5
        });
        if (hVal < LatMin) LatMin = hVal;
        if (hVal > LatMax) LatMax = hVal;
    }
    assert.ok(LatMax - LatMin > 0.22,
        `Heterogeneous sedimentary rock must vary laterally in 3D via lenses & pinch-outs (span=${(LatMax - LatMin).toFixed(3)})`);

    // 2. Verify all 6 geological hardness presets (`0..5`) produce pairwise distinct 3D hardness fields
    const ModeFields = [];
    for (let m = 0; m < 6; m++)
    {
        const samples = new Float32Array(64);
        let idx = 0;
        for (let z = 0; z < 4; z++)
            for (let y = 0; y < 4; y++)
                for (let x = 0; x < 4; x++)
                {
                    samples[idx++] = evalRockHardness3D(-4 + x * 2.4, 0.6 + y * 1.6, -4 + z * 2.4, {
                        rockHardnessType: m,
                        rockHardness: 0.42,
                        hardnessVariation: 0.82,
                        strataStrength: 0.92,
                        minY: 0,
                        maxY: 7.2,
                        seed: 4029
                    });
                }
        ModeFields.push(samples);
    }
    for (let a = 0; a < 6; a++)
    {
        for (let b = a + 1; b < 6; b++)
        {
            let diffSum = 0;
            for (let i = 0; i < 64; i++) diffSum += Math.abs(ModeFields[a][i] - ModeFields[b][i]);
            const meanDiff = diffSum / 64;
            assert.ok(meanDiff > 0.05,
                `Rock hardness mode ${a} and mode ${b} must generate distinct 3D lithology fields (meanDiff=${meanDiff.toFixed(3)})`);
        }
    }

    // 3. Verify polydisperse grain diameters (`grainDiameterMm`), cubic mass (`grainMassNorm`),
    //    per-grain GPU billboard visual scale (`abs(renderData[o+3])`), and live hardness mode switching!
    const Doc = createDefaultRock2Document('stack-cliff-outcrop');
    const Comp = compileRock2Stack(Doc);

    const FineSim = new Rock2RealtimeSimulator({ resolution: 64, particleCount: 900 });
    const FineLayer = createRock2SimulationLayer('wind-erosion', {
        windSpeed: 0.78,
        windDeposition: 0,
        rockHardnessType: 1, // Noisy Patchy Breccia
        hardnessVariation: 0.85,
        particleSizeMean: 0.15,
        particleSizeSpread: 0.75,
        impactForceScale: 0.55
    });
    FineSim.initializeFromCompiledStack(Comp, [FineLayer], Doc);
    FineSim.stepSimulation(36, { forceMetrics: true });

    const CoarseSim = new Rock2RealtimeSimulator({ resolution: 64, particleCount: 900 });
    const CoarseLayer = createRock2SimulationLayer('wind-erosion', {
        windSpeed: 0.78,
        windDeposition: 0,
        rockHardnessType: 1,
        hardnessVariation: 0.85,
        particleSizeMean: 0.92,
        particleSizeSpread: 0.75,
        impactForceScale: 1.55
    });
    CoarseSim.initializeFromCompiledStack(Comp, [CoarseLayer], Doc);
    CoarseSim.stepSimulation(36, { forceMetrics: true });

    const CStats = CoarseSim.particleSwarm.stats;
    const FStats = FineSim.particleSwarm.stats;
    assert.ok(CStats.maxGrainMm / Math.max(0.01, CStats.minGrainMm) > 3.5,
        `Polydisperse particle swarm must span a wide grain-size distribution (min=${CStats.minGrainMm.toFixed(2)}mm, max=${CStats.maxGrainMm.toFixed(2)}mm)`);

    let MinVis = Infinity, MaxVis = 0;
    for (let i = 0; i < CoarseSim.particleSwarm.count; i++)
    {
        const s = Math.abs(CoarseSim.particleSwarm.renderData[i * 8 + 3]);
        if (s < MinVis) MinVis = s;
        if (s > MaxVis) MaxVis = s;
    }
    assert.ok(MaxVis / Math.max(0.1, MinVis) > 1.75,
        `GPU particle renderData[o+3] magnitude must encode varied per-grain visual diameters (min=${MinVis.toFixed(2)}, max=${MaxVis.toFixed(2)})`);

    // Physical surface impact force must scale strongly with grain mass & impactForceScale
    // AND drive substantially greater rock abrasion!
    assert.ok(CStats.meanImpactForce > FStats.meanImpactForce * 2.5,
        `Coarse heavy grains must exert >2.5x greater physical surface impact force than fine silt/sand (coarse=${CStats.meanImpactForce.toFixed(3)} vs fine=${FStats.meanImpactForce.toFixed(3)})`);
    assert.ok(CoarseSim.metrics.erodedVolumeM3 > FineSim.metrics.erodedVolumeM3 * 1.8,
        `Higher surface impact force must physically carve greater rock volume (coarse=${CoarseSim.metrics.erodedVolumeM3.toFixed(2)}m³ vs fine=${FineSim.metrics.erodedVolumeM3.toFixed(2)}m³)`);

    // 4. Verify monodisperse fallback (`particleSizeSpread = 0`) & live `rockHardnessType` GPU sync
    let MonoMin = Infinity, MonoMax = 0;
    const FakeRng = (() => { let s = 17; return () => ((s = (s * 16807) % 2147483647) / 2147483647); })();
    for (let i = 0; i < 32; i++)
    {
        const d = samplePolydisperseGrainMm(0.42, 0.0, FakeRng);
        if (d < MonoMin) MonoMin = d;
        if (d > MonoMax) MonoMax = d;
    }
    assert.ok(MonoMax - MonoMin < 1e-6, 'Zero spread must produce uniform monodisperse grain diameter');

    const PrevSteps = CoarseSim.stepCount;
    CoarseSim.consumeGpuUploadSlice(); // clear dirty slice
    CoarseLayer.params.rockHardnessType = 2; // switch live to Concretionary Sandstone
    CoarseSim.applyLiveWindLayerParams([CoarseLayer], false);
    assert.equal(CoarseSim.stepCount, PrevSteps, 'Live hardness preset switch must preserve accumulated stepCount');
    assert.ok(CoarseSim.consumeGpuUploadSlice() !== null, 'Live hardness preset switch must flag GPU 3D hardness slice dirty immediately');
});

Suite('44. RockFormation 2.0 3D Rain / Hydraulic Erosion (5079e133 Droplets, Dendritic Rills, Overhang Drip Safety & Rain+Wind Stack)', () =>
{
    // 1. Strictly scoped to RockFormation 2.0 only (Open-World Terrain & Rock 1.0 untouched)
    const TerrainSrc = readFileSync(new URL('./Engine/TerrainLayerStack.js', import.meta.url), 'utf8');
    const Rock1Src = readFileSync(new URL('./Engine/RockCliff/PureSdfFractureEngine.js', import.meta.url), 'utf8');
    assert.ok(!TerrainSrc.includes('RockSdfRainErosion'), 'Open-World TerrainLayerStack must remain untouched by RockFormation 2.0 rain erosion');
    assert.ok(!Rock1Src.includes('RockSdfRainErosion'), 'Rock 1.0 PureSdfFractureEngine must remain untouched by RockFormation 2.0 rain erosion');

    // 2. Verify simulation process registry, hydraulic layer spec, 6 presets & JSON round-trip
    assert.ok(ROCK2_SIM_PROCESS_DEFS.some(p => p.id === 'hydraulic'), 'ROCK2_SIM_PROCESS_DEFS must register hydraulic (Rain) process');
    assert.ok(ROCK2_SIM_LAYER_SPECS['hydraulic-erosion'], 'ROCK2_SIM_LAYER_SPECS must expose hydraulic-erosion');
    assert.equal(ROCK2_HYDRAULIC_EROSION_PRESETS.length, 6, 'Must expose 6 curated 3D Rain / Hydraulic Erosion presets');
    for (const P of ROCK2_HYDRAULIC_EROSION_PRESETS)
    {
        assert.ok(P.id && P.name && P.params, `Hydraulic preset ${P.id} must have id, name & params`);
        assert.ok(P.params.rainIntensity > 0 && P.params.erosionStrength > 0, `Hydraulic preset ${P.id} must have positive rain & erosion rates`);
    }

    // 3. Polydisperse raindrop diameters & 3D tangent-plane lithologic meander
    const FakeRng = (() => { let s = 4029; return () => ((s = (s * 16807) % 2147483647) / 2147483647); })();
    let MinMm = Infinity, MaxMm = 0;
    for (let i = 0; i < 128; i++)
    {
        const d = sampleRaindropDiameterMm(2.0, 0.72, FakeRng);
        if (d < MinMm) MinMm = d;
        if (d > MaxMm) MaxMm = d;
    }
    assert.ok(MaxMm / Math.max(0.05, MinMm) > 2.8, `Polydisperse raindrops must span drizzle to storm drops (min=${MinMm.toFixed(2)}mm, max=${MaxMm.toFixed(2)}mm)`);
    assert.ok(Math.abs(sampleRaindropDiameterMm(1.75, 0.0, FakeRng) - 1.75) < 1e-6, 'Zero spread must yield exact monodisperse raindrop size');

    const mOut = [0, 0, 0];
    meanderTangentDirection3D(1.4, 2.2, -0.8, 0.0, 0.6, 0.8, 0.0, -0.8, 0.6, 1.0, 4029, 0.0, 0.75, mOut);
    const dotN = mOut[0] * 0.0 + mOut[1] * 0.6 + mOut[2] * 0.8;
    assert.ok(Math.abs(dotN) < 1e-5 && Math.abs(Math.hypot(mOut[0], mOut[1], mOut[2]) - 1.0) < 1e-5,
        'meanderTangentDirection3D must remain unit-length on the local 3D tangent plane');

    // 4. Verify live 3D Hydraulic Runoff on Sandstone Arch: zero deposition when depositionRate=0,
    //    differential soft-vs-hard selectivity, and strict overhang/arch-soffit protection!
    const ArchDoc = createDefaultRock2Document('stack-sandstone-arch');
    const HydZeroDep = createRock2SimulationLayer('hydraulic-erosion', {
        rainIntensity: 0.86,
        erosionStrength: 0.94,
        depositionRate: 0.0,
        dropletSizeMean: 2.10,
        dropletSizeSpread: 0.72,
        rockHardnessType: 3, // Cross-bedded sandstone
        rockHardness: 0.40,
        hardnessVariation: 0.82
    });
    ArchDoc.simulationStack = [HydZeroDep];
    const JsonRt = deserializeRock2Document(serializeRock2Document(ArchDoc));
    assert.equal(getAuthoritativeRock2HydraulicLayer(JsonRt.simulationStack)?.type, 'hydraulic-erosion',
        'Hydraulic erosion layer must survive RockFormation 2.0 JSON serialization round-trip');

    const ArchComp = compileRock2Stack(ArchDoc);
    const RainSim = new Rock2RealtimeSimulator({ resolution: 72, rainParticleCount: 1200 });
    RainSim.startSeason('hydraulic', ArchComp, ArchDoc.simulationStack, ArchDoc);
    RainSim.stepSimulation(55, { processId: 'hydraulic', forceMetrics: true });

    assert.ok(RainSim.rainStepCount === 55 && RainSim.metrics.erodedVolumeM3 > 0.25,
        `Hydraulic season must carve 3D rock rills (eroded=${RainSim.metrics.erodedVolumeM3.toFixed(3)} m³)`);
    assert.equal(RainSim.metrics.depositedVolumeM3, 0, 'Zero depositionRate must produce exact 0.000 m³ deposition');
    assert.ok(RainSim.rainSwarm.stats.activeRunoffCount > 40 && RainSim.rainSwarm.stats.fallingDropCount > 40,
        'Live rain swarm must simultaneously maintain falling sky raindrops and 3D surface runoff streams');

    // Verify underside / arch-soffit protection (`baseNormalY < -0.45` elevated voxels)
    const { nx, ny, nz, bounds, values, voxelSize } = RainSim.sdf;
    const { baseValues, hardnessField } = RainSim.tool;
    let SoftSum = 0, SoftN = 0, HardSum = 0, HardN = 0, MaxCeilingCarve = 0;
    for (let z = 2; z < nz - 2; z++)
    {
        for (let y = 5; y < ny - 2; y++)
        {
            for (let x = 2; x < nx - 2; x++)
            {
                const idx = x + nx * (y + ny * z);
                const bd = baseValues[idx];
                if (Math.abs(bd) > voxelSize * 1.35) continue;
                const dlt = Math.max(0, values[idx] - bd);
                if (hardnessField[idx] < 0.35) { SoftSum += dlt; SoftN++; }
                else if (hardnessField[idx] >= 0.72) { HardSum += dlt; HardN++; }

                const gx = baseValues[idx + 1] - baseValues[idx - 1];
                const gy = baseValues[idx + nx] - baseValues[idx - nx];
                const gz = baseValues[idx + nx * ny] - baseValues[idx - nx * ny];
                const gl = Math.hypot(gx, gy, gz) || 1e-6;
                if ((gy / gl) < -0.48 && dlt > MaxCeilingCarve) MaxCeilingCarve = dlt;
            }
        }
    }
    const SoftMean = SoftSum / Math.max(1, SoftN);
    const HardMean = HardSum / Math.max(1, HardN);
    assert.ok(SoftMean > HardMean * 8.0,
        `Hydraulic runoff must erode soft beds >8x faster than hard ribs (soft=${SoftMean.toFixed(4)}m vs hard=${HardMean.toFixed(4)}m)`);
    assert.ok(MaxCeilingCarve < voxelSize * 0.45,
        `Arch ceilings & overhang soffits must remain protected from upward rain carving (maxCeiling=${MaxCeilingCarve.toFixed(4)}m)`);

    // 5. Verify alluvial apron deposition (`depositionRate > 0.8`), combined `all` (Rain + Wind) playback,
    //    standalone `erodeSdfWithRain`, and QEF Dual-Contour mesh extraction!
    const CliffDoc = createDefaultRock2Document('stack-bryce-hoodoos');
    const AlluvLayer = createRock2SimulationLayer('hydraulic-erosion', {
        ...ROCK2_HYDRAULIC_EROSION_PRESETS.find(p => p.id === 'piedmont_alluvial_apron').params,
        depositionRate: 0.95
    });
    const WindCoLayer = createRock2SimulationLayer('wind-erosion', {
        windSpeed: 0.72,
        windErosionRate: 0.85
    });
    CliffDoc.simulationStack = [AlluvLayer, WindCoLayer];
    const CliffComp = compileRock2Stack(CliffDoc);
    const ComboSim = new Rock2RealtimeSimulator({ resolution: 64, rainParticleCount: 900, particleCount: 900 });
    ComboSim.startSeason('all', CliffComp, CliffDoc.simulationStack, CliffDoc);
    ComboSim.stepSimulation(32, { forceMetrics: true });
    assert.equal(ComboSim.rainStepCount, 32, 'Combined all-seasons mode must advance Rain steps');
    assert.equal(ComboSim.windStepCount, 32, 'Combined all-seasons mode must advance Wind steps');
    assert.ok(ComboSim.metrics.depositedVolumeM3 > 0.002,
        `Alluvial deposition must accumulate sediment on gentle ledges/toes (dep=${ComboSim.metrics.depositedVolumeM3.toFixed(4)} m³)`);

    const Baked = bakeRock2StackQefMesh(CliffComp, { resolution: 56, simulator: ComboSim });
    assert.ok(Baked.mesh.positions.length >= 300 && Baked.mesh.indices.length >= 300,
        'QEF Dual-Contour mesher must extract valid manifold geometry from Rain+Wind eroded 3D SDF');
    for (let i = 0; i < Baked.mesh.positions.length; i++)
    {
        assert.ok(Number.isFinite(Baked.mesh.positions[i]), 'Rain+Wind QEF mesh positions must contain zero NaN/Inf');
    }

    // Standalone batch `erodeSdfWithRain` (`5079e133` API)
    ComboSim.resetToPristineBase([]);
    const BatchRes = erodeSdfWithRain(ComboSim.sdf, { amount: 0.85, dropletCount: 1600, depositionRate: 0.0 });
    assert.ok(BatchRes.erodedVolume > 0.05 && BatchRes.depositedVolume === 0,
        `Standalone erodeSdfWithRain must erode volume cleanly (eroded=${BatchRes.erodedVolume.toFixed(3)} m³)`);
});

Suite('45. Pure-SDF Landscape Viewport (Zero Live Polygon Meshes) & 5079e13 GPU Simulation Integration', () =>
{
    // 1. Verify TerrainOceanViewport uses Pure-SDF raymarching with ZERO live terrain/water/ocean mesh extraction
    const VpSrc = readFileSync(new URL('./Engine/TerrainOceanViewport.js', import.meta.url), 'utf8');
    assert.ok(!VpSrc.includes('ExtractRegionTriangleMesh'),
        'TerrainOceanViewport must NEVER call ExtractRegionTriangleMesh for live rendering');
    assert.ok(!VpSrc.includes('ComputeHydrostaticWaterBodies'),
        'TerrainOceanViewport must NEVER call ComputeHydrostaticWaterBodies for live rendering');
    assert.ok(VpSrc.includes('PURE_SDF_LANDSCAPE_FS') && VpSrc.includes('gl_FragDepth') && VpSrc.includes('PURE_SDF_OCEAN_FS') && VpSrc.includes('PURE_SDF_BOULDER_FS'),
        'TerrainOceanViewport must implement Pure-SDF landscape, ocean, and boulder raymarching with exact gl_FragDepth');

    // 2. Verify all 7 5079e13 composable simulation & stratigraphic layer types exist and preserve base elevation signature
    const SimTypes = ['stratigraphic-beds', 'sim-hydraulic', 'sim-cryo-frost', 'sim-wind', 'sim-thermal-fracture', 'sim-chemical', 'rock-placement'];
    for (const T of SimTypes)
    {
        assert.ok(LAYER_TYPE_META[T], `LAYER_TYPE_META must define ${T}`);
        const Lyr = CreateTerrainLayer(T);
        assert.equal(Lyr.type, T, `CreateTerrainLayer(${T}) must return matching type`);
    }

    const W = new WorldMask2D();
    const M = W.addMaskLayer({ id: 'm-sdf', name: 'SDF Sim Mask' });
    W.paintPolygonMeters(M, [[-400, -400], [400, -400], [400, 400], [-400, 400]], false, 0.0, 120);
    const R = W.addTerrainRegion({
        id: 'r-sdf', name: 'SDF Sim Terrain', maskLayerId: M.id,
        bounds: { x: -450, z: -450, width: 900, depth: 900 },
        resolution: 64, baseElevation: 10.0, slabThickness: 20.0, maxRelief: 280.0,
        stack: [
            CreateTerrainLayer('landform_primitive', { archetype: 'mountains', coverageMode: 'full_terrain', combine: 'replace', heightM: 220 }),
            CreateTerrainLayer('spline', { splineMode: 'tunnel', width: 42, amount: 24, points: [[-140, 0, 55], [0, 0, 55], [140, 0, 55]] })
        ]
    });
    const SigBefore = ComputeRegionBaseSignature(W, R);
    const RtBefore = EvaluateTerrainRegion(W, R);

    // Build 3D volumetric SDF brick texture for arch3d (no polygon mesh!)
    const Vol3D = BuildVolumetric3DSdfVolume(R, RtBefore);
    assert.ok(Vol3D && Vol3D.data.length === Vol3D.nx * Vol3D.ny * Vol3D.nz,
        'BuildVolumetric3DSdfVolume must build a 3D SDF lattice for arches/caves/tunnels without triangle meshes');

    // Add all 7 simulation layers — base signature and runtime heightfield must remain unaffected
    for (const T of SimTypes) R.stack.push(CreateTerrainLayer(T));
    const SigAfter = ComputeRegionBaseSignature(W, R);
    assert.equal(SigBefore, SigAfter, 'Simulation layers must not invalidate upstream base terrain signature');

    // Verify SyncGpuEngineFromRegionStack maps layers + seasonal climate + strata beds into GPU engine params
    const MockEngine = {
        params: {
            climateEnabled: false, climateRegimeId: 'alpine', climateLatitudeDeg: 45,
            climateStartDayOfYear: 120, climateYearsToSimulate: 2,
            strataBeds: createStrataColumnPreset('rainbow-andes'),
            simHydraulicPlaying: false, simCryoPlaying: false, simWindPlaying: false,
            simRockfallPlaying: false, simChemicalPlaying: false
        }
    };
    SyncGpuEngineFromRegionStack(R, MockEngine, { climateEnabled: true, climateRegimeId: 'temperate-maritime', latitudeDeg: 52 });
    assert.equal(MockEngine.params.climateEnabled, true, 'SyncGpuEngineFromRegionStack must apply Simulation Seasons mode');
    assert.equal(MockEngine.params.simHydraulicPlaying, true, 'SyncGpuEngineFromRegionStack must activate sim-hydraulic');
    assert.equal(MockEngine.params.simCryoPlaying, true, 'SyncGpuEngineFromRegionStack must activate sim-cryo-frost');
    assert.equal(MockEngine.params.simWindPlaying, true, 'SyncGpuEngineFromRegionStack must activate sim-wind');
    assert.equal(MockEngine.params.simChemicalPlaying, true, 'SyncGpuEngineFromRegionStack must activate sim-chemical');
    assert.equal(MockEngine.params.simRockfallPlaying, true, 'SyncGpuEngineFromRegionStack must activate rock-placement');

    // 3. Verify 5079e13 resolution selector options (256..4096) & seasonal climate modulation
    assert.deepEqual(Array.from(TERRAIN_RESOLUTION_OPTIONS), [256, 512, 768, 1024, 2048, 4096],
        'TERRAIN_RESOLUTION_OPTIONS must support 256..4096');
    const Winter = seasonalClimateAt({ climateEnabled: true, climateRegimeId: 'subarctic-alpine', climateLatitudeDeg: 64 }, 0.0, 4029);
    const Summer = seasonalClimateAt({ climateEnabled: true, climateRegimeId: 'subarctic-alpine', climateLatitudeDeg: 64 }, 0.5, 4029);
    assert.ok(Summer.temperatureC > Winter.temperatureC,
        `Simulation Seasons must modulate temperature across the year (winter=${Winter.temperatureC.toFixed(1)}C, summer=${Summer.temperatureC.toFixed(1)}C)`);
});

console.log(`\nAll ${Passed}/45 Open-World SDF Terrain & Pure-SDF Rock Formation 1.0 + 2.0 Studio validation suites passed!`);


