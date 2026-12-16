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
const Failed = Results.filter(r => !r[0]);
console.log(`\n${Results.length - Failed.length}/${Results.length} checks passed`);
if (Failed.length)
{
    console.log('FAILURES:');
    for (const [, Name, Msg] of Failed) console.log(`  - ${Name}: ${Msg}`);
    process.exit(1);
}
console.log('CanyonWorkspaceValidation: ALL PASS');
