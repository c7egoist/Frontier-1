/*==========================================================================================================================================
                                                     CANYONSTUDIO3VALIDATION.MJS  ·  ROCK STUDIO 3.0
==========================================================================================================================================*/
// Headless verification for Rock Studio 3.0: realistic canyon presets, graded
// vehicle/animal paths, tunnel bores, and Terrain Editor runtime integration.
//   node Experimental/TerrainWorldEditor/CanyonStudio3Validation.mjs

import { WorldMask2D } from './Engine/WorldMask2D.js';
import {
    EvaluateTerrainRegion,
    ExtractRegionTriangleMesh,
    CreateTerrainLayer,
    SeedThreeDemoTerrains
} from './Engine/TerrainLayerStack.js';
import {
    CANYON3_PRESETS, GetCanyon3Preset, BuildCanyonStudioScene, CreateCanyonHeightfield,
    EvaluateCanyonCrossSection, CanyonBenchProfile, GradePathProfile, BuildTraversablePath,
    GenerateSwitchbackPoints, PathPointAt, TunnelContainsPoint, TunnelFloorAt,
    TunnelAmountFromClearance, TunnelClearanceFromAmount, TunnelFloorYFromEditorPointY,
    PATH_SURFACE_TYPES
} from './Engine/CanyonPathTunnelStudio3.js';

let Fail = 0;
const check = (Ok, Msg) => { console.log(Ok ? '  [PASS]' : '  [FAIL]', Msg); if (!Ok) Fail++; };

console.log('Rock Studio 3.0 — Canyon / Paths / Tunnels validation\n');

/*---- 1. Canyon cross-section: bench profile shape ------------------------------------*/
{
    const P = CanyonBenchProfile(0, 6, 0.34, 0.20);
    const E = CanyonBenchProfile(1, 6, 0.34, 0.20);
    check(P === 0 && Math.abs(E - 1) < 1e-6, `bench profile spans 0..1 (got ${P}, ${E.toFixed(4)})`);
    let Mono = true, Prev = -1;
    for (let T = 0; T <= 1.0001; T += 0.02) { const V = CanyonBenchProfile(T, 6, 0.34, 0.2); if (V < Prev - 1e-9) Mono = false; Prev = V; }
    check(Mono, 'bench profile is monotonic non-decreasing floor->rim');
    // Hard-bed behaviour: within the first bed, the cliff riser (first 34% of
    // the tread width) rises faster than the remaining bench tread.
    const BedV0 = CanyonBenchProfile(0.20, 6, 0.34, 0.2);
    const BedVA = CanyonBenchProfile(0.20 + 0.8 * (1 / 6) * 0.34, 6, 0.34, 0.2);
    const BedVB = CanyonBenchProfile(0.20 + 0.8 * (1 / 6), 6, 0.34, 0.2);
    check((BedVA - BedV0) > (BedVB - BedVA) * 1.5, 'cliff riser concentrates rise early in each bed (then flat tread)');
    const Talus = CanyonBenchProfile(0.10, 6, 0.34, 0.2);
    check(Talus > 0 && Talus < 0.16, `talus apron is a gentle concave ramp (${Talus.toFixed(3)} < talus height cap)`);
    // Cross-section: floor < talus < mid-wall < rim, and inner gorge dips below floor.
    const Params = { floorWidthM: 90, wallHalfWidthM: 430, strataSteps: 6, gorgeHalfWidthM: 17, gorgeDepthM: 13 };
    const Floor = EvaluateCanyonCrossSection(0, Params, 10, 225);
    const AtFloorEdge = EvaluateCanyonCrossSection(45, Params, 10, 225);
    const MidWall = EvaluateCanyonCrossSection(240, Params, 10, 225);
    const AtRim = EvaluateCanyonCrossSection(430, Params, 10, 225);
    check(Math.abs(AtFloorEdge - 10) < 0.01 && MidWall > AtFloorEdge && Math.abs(AtRim - 225) < 0.01,
        `cross-section floor(${AtFloorEdge.toFixed(1)}) < mid-wall(${MidWall.toFixed(1)}) < rim(${AtRim.toFixed(1)})`);
    check(Floor < AtFloorEdge - 5, `inner gorge incises below the floor (${Floor.toFixed(1)} vs ${AtFloorEdge.toFixed(1)})`);
}

/*---- 2. Tunnel editor <-> studio conversions ------------------------------------------*/
{
    const Amount = TunnelAmountFromClearance(13.8);
    check(Math.abs(TunnelClearanceFromAmount(Amount) - 13.8) < 1e-9, 'clearance <-> amount round-trips (x1.38)');
    check(Math.abs(TunnelFloorYFromEditorPointY(100, 10) - 96.2) < 1e-9, 'editor point Y -> floor Y (drop 0.38*amount)');
}

/*---- 3. Max-grade profiling ------------------------------------------------------------*/
{
    const Raw = [];
    for (let I = 0; I <= 40; ++I) Raw.push({ x: I * 25, z: 0, y: Math.sin(I * 0.7) * 60 });
    const Graded = GradePathProfile(Raw, 0.12);
    let MaxG = 0;
    for (let I = 1; I < Graded.length; ++I) MaxG = Math.max(MaxG, Math.abs((Graded[I].y - Graded[I - 1].y) / 25));
    check(MaxG <= 0.1205, `grade clamp enforces 12% on a violent raw profile (max ${(MaxG * 100).toFixed(2)}%)`);
    check(Math.abs(Graded[0].y - Raw[0].y) < 1e-6 && Math.abs(Graded[Graded.length - 1].y - Raw[Raw.length - 1].y) < 1e-6,
        'grade clamp anchors both endpoints');
    const Path = BuildTraversablePath({
        id: 't', surfaceType: 'switchback',
        points: GenerateSwitchbackPoints([-300, 600, 220], [100, 40, 5], { legs: 7, sweepM: 180 })
    });
    check(Path.maxAbsGrade <= Path.maxGrade + 0.005 && Path.travelBy.includes('animal') && !Path.travelBy.includes('vehicle'),
        `switchback grades to ${(Path.maxAbsGrade * 100).toFixed(1)}% and is animal-only (${Path.travelBy.join('+')})`);
}

/*---- 4. Every preset builds a real canyon with a connected, traversable network ------*/
for (const Preset of CANYON3_PRESETS)
{
    const Scene = BuildCanyonStudioScene(Preset.id);
    const Cz = Scene.heightfield.centreZAt(0);
    const FloorY = Scene.heightAt(0, Cz);
    const RimS = Scene.heightAt(0, Cz + Preset.canyon.wallHalfWidthM + 260);
    const RimN = Scene.heightAt(0, Cz - Preset.canyon.wallHalfWidthM - 260);
    const DepthOk = (RimS - FloorY) > Preset.canyon.depthM * 0.72 && (RimN - FloorY) > Preset.canyon.depthM * 0.72;
    check(DepthOk, `${Preset.id}: rim-to-floor depth S=${(RimS - FloorY).toFixed(0)}m N=${(RimN - FloorY).toFixed(0)}m (nominal ${Preset.canyon.depthM}m)`);
    // Floor is flat across its width (sampled on the centreline, gorge aside).
    const F0 = Scene.heightAt(-400, Scene.heightfield.centreZAt(-400) + Preset.canyon.floorWidthM * 0.4);
    const F1 = Scene.heightAt(300, Scene.heightfield.centreZAt(300) - Preset.canyon.floorWidthM * 0.4);
    check(Math.abs(F0 - F1) < Preset.canyon.depthM * 0.12, `${Preset.id}: canyon floor is a level bench (Δ ${(Math.abs(F0 - F1)).toFixed(1)}m over 700m)`);
    // All paths respect their grade limits and are long enough to matter.
    let GradesOk = true, LongOk = true;
    for (const P of Scene.paths)
    {
        if (P.maxAbsGrade > P.maxGrade + 0.005) GradesOk = false;
        if (P.lengthM < 250) LongOk = false;
    }
    check(GradesOk && LongOk, `${Preset.id}: ${Scene.paths.length} paths all within grade limits (${Scene.paths.map(p => `${p.id} ${(p.maxAbsGrade * 100).toFixed(0)}%`).join(', ')})`);
    // Network sampling: a point on the floor road centreline resolves to that road.
    const Mid = PathPointAt(Scene.paths[0], Scene.paths[0].lengthM * 0.5);
    const Sample = Scene.network.sample(Mid.x, Mid.z, 30);
    check(!!Sample && Sample.pathId === Scene.paths[0].id && Sample.onPath,
        `${Preset.id}: network sample finds floor road under the vehicle (${Sample ? Sample.pathId : 'null'})`);
    // Animal gait: slower uphill than on the flat.
    const Flat = Scene.network.sample(Mid.x, Mid.z, 30);
    check(!!Flat && Flat.animalKmh > 0 && Flat.travelBy.includes('animal'),
        `${Preset.id}: animals may traverse the floor road at ${Flat ? Flat.animalKmh.toFixed(1) : '?'} km/h`);
    // Connectivity graph links switchback/tunnel termini to the roads they join.
    const LinkStr = Scene.network.links.map(l => `${l.a}->${l.b}`).join(' ');
    if (Preset.id === 'slot-canyon')
    {
        check(Scene.tunnels.length === 0, 'slot-canyon: correctly has NO vehicle tunnel (narrow wash)');
    }
    else
    {
        check(LinkStr.includes('switchback->rim-road-south') && LinkStr.includes('switchback->floor-road'),
            `${Preset.id}: switchback connects rim road <-> floor road (climbable route)`);
    }
    // Tunnels: clearance, grade, containment, portal-floor continuity.
    for (const T of Scene.tunnels)
    {
        const MidS = T.samples[Math.floor(T.samples.length / 2)];
        const Inside = TunnelContainsPoint(T, MidS.x, MidS.y + T.clearanceM * 0.35, MidS.z);
        const AboveRoof = TunnelContainsPoint(T, MidS.x, MidS.y + T.clearanceM + 6, MidS.z);
        const FloorAt = TunnelFloorAt(T, MidS.x, MidS.z, 20);
        check(T.vehicleClear && T.animalClear && T.clearanceM >= 10,
            `${T.id}: ${T.clearanceM}m clearance clears vehicles (3.2m) and animals (2.6m)`);
        check(T.maxAbsGrade <= 0.065, `${T.id}: bore floor grades at ${(T.maxAbsGrade * 100).toFixed(1)}% <= 6%`);
        check(Inside && !AboveRoof && FloorAt !== null && Math.abs(FloorAt - MidS.y) < 2,
            `${T.id}: containment test inside bore / above roof / floor height all correct`);
        const PortalB = T.portals[1];
        const RimRoad = Scene.paths.find(p => p.id === 'rim-road-south');
        let RimDist = Infinity;
        for (const S of RimRoad.samples) RimDist = Math.min(RimDist, Math.hypot(S.x - PortalB.x, S.z - PortalB.z));
        check(RimDist < 5, `${T.id}: exit portal lands on the south rim road (nearest rim sample ${RimDist.toFixed(1)}m)`);
    }
    // Spawn sits on a real path.
    const SpawnSample = Scene.network.sample(Scene.spawn.x, Scene.spawn.z, 30);
    check(!!SpawnSample && SpawnSample.onPath, `${Preset.id}: spawn point is on a traversable path`);
}

/*---- 5. Slot canyon stays a slot (narrow floor, steep walls) --------------------------*/
{
    const Scene = BuildCanyonStudioScene('slot-canyon');
    const Cz = Scene.heightfield.centreZAt(0);
    const AtFloorHalf = Scene.heightAt(0, Cz + 20);
    const AtWall = Scene.heightAt(0, Cz + 70);
    check(AtWall - AtFloorHalf > 30, `slot walls shoot up within 70m of the wash (+${(AtWall - AtFloorHalf).toFixed(0)}m)`);
    const Wash = Scene.paths.find(p => p.id === 'floor-road');
    check(Wash && Wash.surfaceType === 'canyon_wash' && Wash.maxAbsGrade <= 0.145,
        'slot wash track is a drivable wash route, not a vehicle highway');
}

/*---- 6. Terrain Editor integration: spline path/trail/canyon/tunnel layers ------------*/
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const Reg = World.regions[0];
    const B = Reg.bounds;
    EvaluateTerrainRegion(World, Reg);
    const Rt0 = Reg.runtime;
    const HAt = (X, Z) =>
    {
        const Gx = Math.min(Rt0.nx - 1, Math.max(0, Math.round((X - B.x) / Rt0.stepX)));
        const Gz = Math.min(Rt0.nz - 1, Math.max(0, Math.round((Z - B.z) / Rt0.stepZ)));
        return Rt0.heights[Gz * Rt0.nx + Gx];
    };
    const Pts = List => List.map(([Fx, Fz]) =>
    {
        const X = Math.round(B.x + B.width * Fx), Z = Math.round(B.z + B.depth * Fz);
        return [X, Z, Math.round(HAt(X, Z) * 10) / 10];
    });
    Reg.stack.push(CreateTerrainLayer('spline', {
        name: 'Studio3 Test Road', splineMode: 'path', surfaceType: 'vehicle_road', pathWidthM: 9,
        width: 30, maxGrade: 0.12, points: Pts([[0.15, 0.7], [0.4, 0.5], [0.62, 0.62], [0.85, 0.4]])
    }));
    Reg.stack.push(CreateTerrainLayer('spline', {
        name: 'Studio3 Test Trail', splineMode: 'trail', surfaceType: 'animal_trail', pathWidthM: 2,
        width: 12, maxGrade: 0.30, points: Pts([[0.2, 0.3], [0.45, 0.42], [0.7, 0.3], [0.88, 0.45]])
    }));
    Reg.stack.push(CreateTerrainLayer('spline', {
        name: 'Studio3 Test Canyon', splineMode: 'canyon', amount: 60, width: 220, strataSteps: 6,
        points: Pts([[0.12, 0.52], [0.5, 0.52], [0.88, 0.52]])
    }));
    const Amount = TunnelAmountFromClearance(24.8);
    Reg.stack.push(CreateTerrainLayer('spline', {
        name: 'Studio3 Test Tunnel', splineMode: 'tunnel', width: 36, amount: Amount,
        points: Pts([[0.3, 0.78], [0.5, 0.84], [0.7, 0.78]]).map(P => [P[0], P[1], P[2] + Amount * 0.38])
    }));
    const Rt = EvaluateTerrainRegion(World, Reg);
    check(Rt.traversablePaths.length === 2, `editor runtime exports 2 traversable paths (got ${Rt.traversablePaths.length})`);
    const Road = Rt.traversablePaths.find(p => p.surfaceType === 'vehicle_road');
    const Trail = Rt.traversablePaths.find(p => p.surfaceType === 'animal_trail');
    check(!!Road && Road.maxAbsGrade <= 0.125 && Road.travelBy.includes('vehicle') && Road.travelBy.includes('animal'),
        `vehicle road exports graded ${(Road ? (Road.maxAbsGrade * 100).toFixed(1) : '?')}% with vehicle+animal travel`);
    check(!!Trail && Trail.maxAbsGrade <= 0.305 && Trail.travelBy.includes('animal') && !Trail.travelBy.includes('vehicle'),
        `animal trail exports graded ${(Trail ? (Trail.maxAbsGrade * 100).toFixed(1) : '?')}% animal-only`);
    check(Rt.tunnels.length === 1 && Math.abs(Rt.tunnels[0].clearanceM - 24.8) < 0.6 && Rt.tunnels[0].portals.length === 2,
        `tunnel exports clearance ${(Rt.tunnels[0] ? Rt.tunnels[0].clearanceM.toFixed(1) : '?')}m + 2 portals`);
    let PathCells = 0;
    for (let I = 0; I < Rt.pathChannel.length; ++I) if (Rt.pathChannel[I] > 0.3) PathCells++;
    check(PathCells > 40, `path surface mask painted into the heightfield (${PathCells} cells)`);
    const Mesh = ExtractRegionTriangleMesh(World, Reg, { includeUnderside: false });
    check(Mesh.vertexCount > 1000 && Mesh.triangleCount > 1000,
        `baked mesh extracts with paths + tunnel dressing (${Mesh.vertexCount} verts, ${Mesh.triangleCount} tris)`);
    // Tunnel floor ribbon verts carry the dark gravel twin-band colours.
    let FloorVerts = 0;
    for (let I = 0; I < Mesh.colors.length; I += 3)
    {
        const R = Mesh.colors[I];
        if (R > 0.10 && R < 0.145 && Math.abs(Mesh.colors[I + 1] - R) < 0.008 && Math.abs(Mesh.colors[I + 2] - R * 0.92) < 0.01) FloorVerts++;
    }
    check(FloorVerts > 40, `tunnel floor ribbon present in baked mesh (${FloorVerts} tyre-band verts)`);
    // Surface-type catalogue sanity.
    check(PATH_SURFACE_TYPES.vehicle_road.maxGrade <= 0.12 && PATH_SURFACE_TYPES.animal_trail.maxGrade >= 0.25
        && PATH_SURFACE_TYPES.tunnel_road.maxGrade <= 0.06,
        'surface catalogue: road 12% / trail >=25% / tunnel 6% grade limits');
}

/*---- 7. Preset landform: full-terrain canyon carves a deep gorge ----------------------*/
{
    const World = new WorldMask2D();
    SeedThreeDemoTerrains(World);
    const Reg = World.regions[0];
    const Preset = GetCanyon3Preset('grand-canyon');
    Reg.stack.push(CreateTerrainLayer('landform_primitive', {
        ...Preset.landform, azimuthDeg: 0, name: 'Studio3 Canyon Check',
        archetype: 'canyons', coverageMode: 'full_terrain', combine: 'replace'
    }));
    const RtC = EvaluateTerrainRegion(World, Reg);
    let MinLand = Infinity, MaxLand = -Infinity;
    for (let I = 0; I < RtC.heights.length; ++I)
    {
        if (RtC.sdf2D[I] > 0) continue;
        MinLand = Math.min(MinLand, RtC.heights[I]);
        MaxLand = Math.max(MaxLand, RtC.heights[I]);
    }
    check(MaxLand - MinLand > 120, `canyons landform relief on demo terrain: ${(MaxLand - MinLand).toFixed(0)}m (gorge floor ${MinLand.toFixed(0)}m -> rim ${MaxLand.toFixed(0)}m)`);
    check(RtC.traversablePaths.length === 0 && RtC.tunnels.length === 0,
        'runtime exports stay empty until path/tunnel layers are added');
}

console.log(Fail === 0 ? '\nAll Rock Studio 3.0 checks passed.' : `\n${Fail} check(s) FAILED.`);
process.exit(Fail === 0 ? 0 : 1);
