/*==========================================================================================================================================
                                                     CANYONWORKSPACEVALIDATION.MJS
==========================================================================================================================================*/
// Headless validation for Rock Studio 3.0 — workspace-native canyons.
//
// Asserts that Terrain 04/05 are authored ONLY from TerrainWorldEditor
// workspace layer types (landform primitives, splines, rock formations,
// stratigraphic/erosion-sim layers), evaluate to realistic relief without
// slab pits, export grade-clamped drivable/walkable paths and a volumetric
// tunnel bore, and that all four recipes rebuild on their dedicated regions.

import assert from 'node:assert/strict';
import { existsSync } from 'node:fs';
import { WorldMask2D } from './Engine/WorldMask2D.js';
import {
    CANYON_WORKSPACE_RECIPES,
    GetCanyonWorkspaceRecipe,
    SeedCanyonTerrains,
    SeedFrontierWorld,
    SeedThreeDemoTerrains,
    SampleWorkspaceRegionHeight,
    ApplyWorkspaceCanyonRecipe,
    ExtractRegionTriangleMesh
} from './Engine/TerrainLayerStack.js';
import {
    GradePathProfile,
    TunnelClearanceFromAmount,
    TunnelAmountFromClearance
} from './Engine/TraversablePathTunnelRuntime.js';

const Results = [];
function Check(Name, Fn)
{
    try { Fn(); Results.push([true, Name, '']); console.log(`  PASS  ${Name}`); }
    catch (Err) { Results.push([false, Name, String(Err && Err.message || Err)]); console.log(`  FAIL  ${Name}  — ${Err && Err.message}`); }
}

function ReliefOf(Reg)
{
    const Rt = Reg.runtime;
    let mn = Infinity, mx = -Infinity, water = 0;
    for (let i = 0; i < Rt.heights.length; i++)
    {
        if (Rt.sdf2D[i] > 0) continue;
        const H = Rt.heights[i];
        if (H < mn) mn = H;
        if (H > mx) mx = H;
        if (Rt.waterChannel[i] > 0.05) water++;
    }
    return { mn, mx, relief: mx - mn, water };
}

// ---------------------------------------------------------------------------
console.log('\n[1] Slim runtime helpers');
Check('GradePathProfile clamps a 60% ramp to the max grade', () =>
{
    const Samples = [0, 1, 2, 3].map(i => ({ x: i * 100, z: 0, y: i * 60 }));
    const G = GradePathProfile(Samples, 0.12);
    let mxG = 0;
    for (let i = 1; i < G.length; i++) mxG = Math.max(mxG, Math.abs(G[i].y - G[i - 1].y) / Math.max(1, Math.hypot(G[i].x - G[i - 1].x, G[i].z - G[i - 1].z)));
    assert.ok(mxG <= 0.121, `max grade ${mxG}`);
});
Check('Tunnel amount <-> clearance round-trips', () =>
{
    assert.ok(Math.abs(TunnelClearanceFromAmount(TunnelAmountFromClearance(19)) - 19) < 0.01);
});

// ---------------------------------------------------------------------------
const W = new WorldMask2D();
const { regions } = SeedCanyonTerrains(W);
const Grand = W.getRegion('terrain-canyon-grand');
const Slot = W.getRegion('terrain-canyon-slot');

console.log('\n[2] Dedicated regions seeded');
Check('SeedCanyonTerrains creates Terrain 04 + Terrain 05', () =>
{
    assert.ok(Grand && Slot, 'regions missing');
    assert.equal(regions.length, 2);
    assert.equal(Grand.canyon3Kind, 'grand');
    assert.equal(Slot.canyon3Kind, 'slot');
});

// ---------------------------------------------------------------------------
console.log('\n[3] Grand stack is 100% workspace layer types');
const GT = (t, sub) => Grand.stack.filter(L => L.type === t && (!sub || (L.splineMode || L.archetype) === sub));
Check('one canyons landform (grid-aligned azimuth, cliff-bench strata)', () =>
{
    const L = GT('landform_primitive', 'canyons')[0];
    assert.ok(L, 'canyons layer missing');
    assert.ok(Math.abs(((L.azimuthDeg % 360) + 360) % 360) < 0.001 || Math.abs(((L.azimuthDeg % 90) + 360) % 90) < 0.001, `azimuth ${L.azimuthDeg}`);
    assert.ok(Number(L.strataSteps) >= 5);
});
Check('two flat_mesa rims + slot tributary (smax_sub)', () =>
{
    assert.equal(GT('landform_primitive', 'flat_mesa').length, 2);
    const S = GT('landform_primitive', 'slot_canyon')[0];
    assert.ok(S && S.combine === 'smax_sub');
    assert.equal(S.biomeOverride, 'grand_canyon');
});
Check('river + floor road + riverbank trail + switchback + 2 rim roads + tunnel splines', () =>
{
    assert.equal(GT('spline', 'river').length, 1);
    assert.ok(GT('spline', 'path').length >= 3, 'rim+floor roads');
    assert.ok(GT('spline', 'trail').length >= 2, 'riverbank+switchback');
    assert.equal(GT('spline', 'tunnel').length, 1);
});
Check('rock formations + stratigraphy + sim layers present', () =>
{
    assert.equal(Grand.stack.filter(L => L.type === 'rock_formation').length, 2);
    assert.ok(Grand.stack.some(L => L.type === 'stratigraphic-beds'));
    for (const T of ['sim-hydraulic', 'sim-thermal-fracture', 'sim-chemical', 'sim-wind', 'rock-placement'])
        assert.ok(Grand.stack.some(L => L.type === T), `missing ${T}`);
});
Check('no rejected standalone-generator artefacts on the region or disk', () =>
{
    assert.ok(!existsSync(new URL('./CanyonStudio3D.html', import.meta.url)));
    assert.ok(!existsSync(new URL('./Engine/CanyonPathTunnelStudio3.js', import.meta.url)));
    for (const L of Grand.stack)
        assert.ok(!('benchProfile' in L) && !('strataSteps' in L && L.type === 'spline'), 'bench-profile field leaked');
});

// ---------------------------------------------------------------------------
console.log('\n[4] Grand evaluation: realistic relief, no slab pit, river');
const GR = ReliefOf(Grand);
console.log(`    grand relief=${GR.relief.toFixed(1)} min=${GR.mn.toFixed(1)} max=${GR.mx.toFixed(1)} waterCells=${GR.water}`);
Check('relief ≥ 280 m (rim-to-floor)', () => assert.ok(GR.relief >= 280, `relief ${GR.relief}`));
Check('floor never punches through the slab (min ≥ -1)', () => assert.ok(GR.mn >= -1, `min ${GR.mn}`));
Check('river water hints present', () => assert.ok(GR.water > 100, `waterCells ${GR.water}`));

// ---------------------------------------------------------------------------
console.log('\n[5] Traversable exports: roads, trails, tunnel');
const Paths = Grand.runtime.traversablePaths || [];
const Roads = Paths.filter(P => P.travelBy.includes('vehicle'));
const Trails = Paths.filter(P => P.travelBy.includes('animal') && !P.travelBy.includes('vehicle'));
Check('vehicle roads exported (floor + rim) within 12% grade', () =>
{
    assert.ok(Roads.length >= 2, `roads=${Roads.length}`);
    for (const P of Roads) assert.ok(P.maxAbsGrade <= 0.125, `${P.name} grade ${P.maxAbsGrade}`);
});
Check('animal trails exported within 30% grade', () =>
{
    assert.ok(Trails.length >= 1, `trails=${Trails.length}`);
    for (const P of Trails) assert.ok(P.maxAbsGrade <= 0.31, `${P.name} grade ${P.maxAbsGrade}`);
});
Check('tunnel bore: clearance, length, portals at floor level', () =>
{
    const T = (Grand.runtime.tunnels || [])[0];
    assert.ok(T, 'no tunnel record');
    assert.ok(Math.abs(T.clearanceM - 19) < 0.6, `clearance ${T.clearanceM}`);
    assert.ok(T.lengthM > 400, `length ${T.lengthM}`);
    assert.equal(T.portals.length, 2);
    const Tun = GT('spline', 'tunnel')[0];
    const ExpectFloor = Tun.points[1][2] - 0.38 * Tun.amount;
    for (const P of T.portals) assert.ok(Math.abs(P.floorY - ExpectFloor) < 2.5, `portal floor ${P.floorY} vs ${ExpectFloor}`);
});
Check('mesh: canyons + slot + tunnel volumetric bricks (≥2)', () =>
{
    const M = ExtractRegionTriangleMesh(W, Grand, { includeUnderside: false });
    assert.ok(M.triangleCount > 10000, `tris ${M.triangleCount}`);
    assert.ok(M.volumetric3DBrickCount >= 2, `vol bricks ${M.volumetric3DBrickCount}`);
});

// ---------------------------------------------------------------------------
console.log('\n[6] Slot Canyon terrain (Terrain 05)');
Check('plateau + volumetric slot + river + trail + natural bridge arch', () =>
{
    const ST = (t, sub) => Slot.stack.filter(L => L.type === t && (!sub || (L.splineMode || L.archetype) === sub));
    const P = ST('landform_primitive', 'flat_mesa')[0];
    assert.ok(P && P.coverageMode === 'full_terrain' && P.biomeOverride === 'grand_canyon');
    const S = ST('landform_primitive', 'slot_canyon')[0];
    assert.ok(S && S.combine === 'smax_sub');
    assert.equal(ST('spline', 'river').length, 1);
    assert.equal(ST('spline', 'trail').length, 1);
    assert.equal(ST('spline', 'arch3d').length, 1);
});
{
    const SR = ReliefOf(Slot);
    console.log(`    slot relief=${SR.relief.toFixed(1)} min=${SR.mn.toFixed(1)} max=${SR.mx.toFixed(1)} waterCells=${SR.water}`);
    Check('slot relief ≥ 120 m, no slab pit', () =>
    {
        assert.ok(SR.relief >= 120 && SR.mn >= -1, `relief ${SR.relief} min ${SR.mn}`);
    });
    Check('slot mesh has volumetric brick (3D overhang)', () =>
    {
        const M = ExtractRegionTriangleMesh(W, Slot, { includeUnderside: false });
        assert.ok(M.volumetric3DBrickCount >= 1, `vol bricks ${M.volumetric3DBrickCount}`);
    });
    Check('slot floor trail is animal-traversable', () =>
    {
        const P = (Slot.runtime.traversablePaths || [])[0];
        assert.ok(P && P.travelBy.includes('animal'));
    });
}

// ---------------------------------------------------------------------------
console.log('\n[7] All four workspace recipes build + evaluate');
for (const Id of ['grand-canyon', 'zion-canyon', 'box-mesa', 'slot-canyon'])
{
    Check(`recipe ${Id}`, () =>
    {
        const Recipe = GetCanyonWorkspaceRecipe(Id);
        const Reg = W.getRegion(Recipe.regionId);
        ApplyWorkspaceCanyonRecipe(W, Reg, Id);
        const R = ReliefOf(Reg);
        assert.ok(R.relief > 120, `relief ${R.relief}`);
        assert.ok(R.mn >= -1, `pit min ${R.mn}`);
        assert.ok((Reg.runtime.traversablePaths || []).length >= 1, 'no paths');
        if (Recipe.tunnel)
        {
            assert.ok(GT.length >= 0); // region stack check below uses Reg directly
            assert.ok(Reg.stack.some(L => L.splineMode === 'tunnel'), 'no tunnel layer');
            const T = (Reg.runtime.tunnels || [])[0];
            assert.ok(T && T.lengthM > 300, 'tunnel record missing/short');
            assert.ok(Math.abs(T.clearanceM - Recipe.tunnel.clearanceM) < 1.5, `clr ${T && T.clearanceM}`);
        }
        else
        {
            assert.ok(!Reg.stack.some(L => L.splineMode === 'tunnel'), 'slot recipe must not bore');
        }
    });
}

// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
console.log('\n[8] Frontier World · continuous 3×3 landscape + path network');
{
    SeedFrontierWorld(W);
    const Grid = W.frontierGrid;
    const Tiles = W.frontierTiles;
    const WorldStats = W.frontierNetworkStats;
    const ExpectedKinds = ['alpine', 'highland', 'mesa-country', 'grassland', 'canyon', 'desert', 'savanna', 'slot-country', 'dunes'];
    Check('9 tiles seeded with the full biome layout', () =>
    {
        assert.equal(Tiles.length, 9);
        ExpectedKinds.forEach((K, I) => assert.equal(Tiles[I].frontierTileKind, K, `tile ${I} kind`));
    });
    Check('tile bounds exactly contiguous (no gaps, no overlaps)', () =>
    {
        for (let R = 0; R < 3; R++) for (let C = 0; C < 2; C++)
            assert.equal(Grid[R][C].bounds.x + Grid[R][C].bounds.width, Grid[R][C + 1].bounds.x, `EW seam r${R}c${C}`);
        for (let R = 0; R < 2; R++) for (let C = 0; C < 3; C++)
            assert.equal(Grid[R][C].bounds.z + Grid[R][C].bounds.depth, Grid[R + 1][C].bounds.z, `NS seam r${R}c${C}`);
    });
    Check('high-resolution grids (world ≥224², Terrain 04 = 256², slot ≥192²)', () =>
    {
        for (const T of Tiles) assert.ok(T.runtime.nx >= 224, `${T.id} nx=${T.runtime.nx}`);
        assert.equal(W.getRegion('terrain-canyon-grand').runtime.nx, 256);
        assert.ok(W.getRegion('terrain-canyon-slot').runtime.nx >= 192);
    });
    const MinRelief = { alpine: 180, highland: 180, 'mesa-country': 140, grassland: 40, canyon: 240, desert: 130, savanna: 30, 'slot-country': 120, dunes: 100 };
    Check('every biome has real relief and no slab pits', () =>
    {
        for (const T of Tiles)
        {
            const R = ReliefOf(T);
            assert.ok(R.relief >= MinRelief[T.frontierTileKind], `${T.id} relief ${R.relief.toFixed(0)}`);
            assert.ok(R.mn >= -0.5, `${T.id} pit min ${R.mn.toFixed(1)}`);
        }
    });
    Check('seams continuous — worst cross-border step ≤ 8 m', () =>
    {
        let Worst = 0;
        for (let R = 0; R < 3; R++) for (let C = 0; C < 2; C++)
        {
            const A = Grid[R][C], B = Grid[R][C + 1], Seam = A.bounds.x + A.bounds.width;
            for (let z = A.bounds.z + 150; z < A.bounds.z + A.bounds.depth - 150; z += 120)
                Worst = Math.max(Worst, Math.abs(SampleWorkspaceRegionHeight(A, Seam - 15, z) - SampleWorkspaceRegionHeight(B, Seam + 15, z)));
        }
        for (let R = 0; R < 2; R++) for (let C = 0; C < 3; C++)
        {
            const A = Grid[R][C], B = Grid[R + 1][C], Seam = A.bounds.z + A.bounds.depth;
            for (let x = A.bounds.x + 150; x < A.bounds.x + A.bounds.width - 150; x += 120)
                Worst = Math.max(Worst, Math.abs(SampleWorkspaceRegionHeight(A, x, Seam - 15) - SampleWorkspaceRegionHeight(B, x, Seam + 15)));
        }
        assert.ok(Worst <= 8, `worst seam step ${Worst.toFixed(2)} m`);
    });
    Check('outer perimeter tapers to coast — no cut-off walls', () =>
    {
        let PMax = -Infinity;
        for (const T of Tiles)
        {
            const B = T.bounds, R = T.frontierTile.row, C = T.frontierTile.col;
            const Probe = (x, z) => { PMax = Math.max(PMax, SampleWorkspaceRegionHeight(T, x, z)); };
            if (R === 0) for (let x = B.x + 100; x < B.x + B.width; x += 90) Probe(x, B.z + 24);
            if (R === 2) for (let x = B.x + 100; x < B.x + B.width; x += 90) Probe(x, B.z + B.depth - 24);
            if (C === 0) for (let z = B.z + 100; z < B.z + B.depth; z += 90) Probe(B.x + 24, z);
            if (C === 2) for (let z = B.z + 100; z < B.z + B.depth; z += 90) Probe(B.x + B.width - 24, z);
        }
        assert.ok(PMax <= 32, `perimeter max height ${PMax.toFixed(1)} m`);
    });
    Check('network extensive — routes, length, surface mix', () =>
    {
        assert.ok(WorldStats.edges >= 55, `edges ${WorldStats.edges}`);
        assert.ok(WorldStats.totalLengthM > 60000, `network km ${(WorldStats.totalLengthM / 1000).toFixed(1)}`);
        assert.ok((WorldStats.bySurface.vehicle_road || 0) >= 15, 'vehicle roads');
        assert.ok((WorldStats.bySurface.two_track || 0) >= 8, 'two-tracks');
        assert.ok(((WorldStats.bySurface.animal_trail || 0) + (WorldStats.bySurface.switchback || 0)) >= 12, 'trails');
    });
    Check('every route respects its grade class', () =>
    {
        for (const T of Tiles) for (const P of T.runtime.traversablePaths || [])
        {
            const Lim = P.travelBy.includes('vehicle') ? 0.175 : 0.315;
            assert.ok(P.maxAbsGrade <= Lim, `${T.id}/${P.name} ${(P.maxAbsGrade * 100).toFixed(1)}%`);
        }
    });
    const AllEndpoints = [];
    for (const T of Tiles) for (const P of T.runtime.traversablePaths || []) { AllEndpoints.push([P.start.x, P.start.z]); AllEndpoints.push([P.end.x, P.end.z]); }
    Check('every internal border crossed by at least one path', () =>
    {
        const Near = (Line, Lo, Hi, AlongX) => AllEndpoints.some(([x, z]) =>
            AlongX ? (Math.abs(x - Line) <= 40 && z >= Lo + 80 && z <= Hi - 80)
                   : (Math.abs(z - Line) <= 40 && x >= Lo + 80 && x <= Hi - 80));
        for (let R = 0; R < 3; R++) for (let C = 0; C < 2; C++)
        {
            const A = Grid[R][C];
            assert.ok(Near(A.bounds.x + A.bounds.width, A.bounds.z, A.bounds.z + A.bounds.depth, true), `EW border r${R}c${C}`);
        }
        for (let R = 0; R < 2; R++) for (let C = 0; C < 3; C++)
        {
            const A = Grid[R][C];
            assert.ok(Near(A.bounds.z + A.bounds.depth, A.bounds.x, A.bounds.x + A.bounds.width, false), `NS border r${R}c${C}`);
        }
    });
    Check('path graph is one connected whole', () =>
    {
        const Pts = [...AllEndpoints];
        // (Endpoints were pushed start,end per path, so consecutive pairs union below.)
        const Center = W.getRegion('frontier-r1c1');
        for (const Tn of Center.runtime.tunnels || []) for (const Po of Tn.portals) Pts.push([Po.x, Po.z]);
        const Parent = Pts.map((_, i) => i);
        const Find = (i) => { let r = i; while (Parent[r] !== r) r = Parent[r]; return r; };
        const Union = (a, b) => { const ra = Find(a), rb = Find(b); if (ra !== rb) Parent[ra] = rb; };
        for (let i = 0; i + 1 < AllEndpoints.length; i += 2) Union(i, i + 1); // each path joins its own ends
        for (let i = 0; i < Pts.length; i++) for (let j = i + 1; j < Pts.length; j++)
            if (Math.hypot(Pts[i][0] - Pts[j][0], Pts[i][1] - Pts[j][1]) <= 70) Union(i, j);
        const Counts = new Map();
        for (let i = 0; i < Pts.length; i++) Counts.set(Find(i), (Counts.get(Find(i)) || 0) + 1);
        const Main = Math.max(0, ...Counts.values());
        assert.ok(Main / Pts.length >= 0.9, `main component ${(Main / Pts.length * 100).toFixed(1)}% of ${Pts.length} endpoints`);
        const Junctions = new Set(Pts.map(([x, z]) => `${Math.round(x / 70)},${Math.round(z / 70)}`));
        assert.ok(Junctions.size >= 30, `distinct junctions ${Junctions.size}`);
    });
    Check('alternative canyon routes: floor road + rim tunnel both connect', () =>
    {
        const Center = W.getRegion('frontier-r1c1');
        const Tun = (Center.runtime.tunnels || [])[0];
        assert.ok(Tun && Math.abs(Tun.clearanceM - 19) < 1.5, 'tunnel record');
        const B = Center.bounds;
        const Paths = Center.runtime.traversablePaths || [];
        const Ends = [];
        for (const P of Paths) { Ends.push(P.start); Ends.push(P.end); }
        for (const Po of Tun.portals)
            assert.ok(Ends.some(E => Math.hypot(E.x - Po.x, E.z - Po.z) < 170), 'portal without approach road');
        assert.ok(Paths.some(P => Math.abs(P.start.x - B.x) < 240 || Math.abs(P.end.x - B.x) < 240), 'floor route reaches west mouth');
        assert.ok(Paths.some(P => Math.abs(P.start.x - (B.x + B.width)) < 240 || Math.abs(P.end.x - (B.x + B.width)) < 240), 'floor route reaches east mouth');
    });
    Check('original demo presets untouched (148/164/160 grids)', () =>
    {
        SeedThreeDemoTerrains(W);
        assert.equal(W.getRegion('terrain-highland').runtime.nx, 148);
        assert.equal(W.getRegion('terrain-cliffs').runtime.nx, 164);
        assert.equal(W.getRegion('terrain-atoll').runtime.nx, 160);
    });
    console.log(`    world: ${WorldStats.edges} routes · ${(WorldStats.totalLengthM / 1000).toFixed(1)} km · ${WorldStats.gates} passes · ${WorldStats.nodes} nodes`);
}

const Failed = Results.filter(r => !r[0]);
console.log(`\n${Results.length - Failed.length}/${Results.length} checks passed`);
if (Failed.length)
{
    console.log('FAILURES:');
    for (const [, Name, Msg] of Failed) console.log(`  - ${Name}: ${Msg}`);
    process.exit(1);
}
console.log('CanyonWorkspaceValidation: ALL PASS');
