// Rock Studio 3.0 — headless verification that the canyon scenes are built
// ONLY from the workspace's native layers:
//   node tests/rock-studio-3.test.mjs
// 1) The seeded Grand Canyon demo region (Terrain 02) is composed of native
//    landform_primitive / spline / rock_formation layers (canyons landform,
//    canyon+river splines, grade road/trail, arch3d bridge, tunnel bore).
// 2) Every Studio 3.0 preset layer is a native type/mode — whitelist check.
// 3) The region evaluates + meshes (incl. volumetric tunnel/arch bricks).
// 4) PathNetwork export reads the native grade/tunnel splines correctly.
import { WorldMask2D } from '../Engine/WorldMask2D.js';
import {
  SeedThreeDemoTerrains, EvaluateTerrainRegion, ExtractRegionTriangleMesh,
} from '../Engine/TerrainLayerStack.js';
import {
  createPathNetwork, addPath, addTunnel, agentRoutes, nearestPath,
  summarizePathNetwork, serializePathNetwork, parsePathNetwork,
  tunnelClearanceM, buildPathNetworkFromLayers,
} from '../Engine/RockStudio3/PathNetwork.js';
import {
  ROCK_STUDIO_3_PRESETS, buildRockStudio3Preset,
} from '../Engine/RockStudio3/WorkspacePresets.js';

let fail = 0;
const check = (ok, msg) => { console.log(ok ? 'OK  ' : 'BAD ', msg); if (!ok) fail++; };

// Native whitelist: the ONLY layer types / spline modes Studio 3.0 may emit.
const NATIVE_TYPES = new Set(['landform_primitive', 'spline', 'rock_formation', 'multifractal', 'ridged', 'voronoi', 'billow', 'terrace', 'sculpt']);
const NATIVE_SPLINE_MODES = new Set(['grade', 'arch3d', 'tunnel', 'ridge', 'canyon', 'river', 'lake']);
const CUSTOM_GARBAGE = new Set(['canyon_realistic', 'path', 'formation_heightfield']);

// ── 1) Seeded Grand Canyon demo = native composition ────────────────────────
{
  const world = new WorldMask2D();
  const { regions } = SeedThreeDemoTerrains(world);
  check(regions.length === 3, 'still exactly 3 demo regions');
  const Reg = regions.find(r => r.id === 'terrain-cliffs');
  check(!!Reg, 'Grand Canyon demo region exists');
  const modes = Reg.stack.map(l => l.type === 'spline' ? `spline:${l.splineMode}` : (l.type === 'landform_primitive' ? `landform:${l.archetype}` : l.type));
  console.log('   Terrain 02 stack:', modes.join(' | '));
  check(Reg.stack.some(l => l.type === 'landform_primitive' && l.archetype === 'canyons'), 'native canyons landform present');
  check(Reg.stack.some(l => l.splineMode === 'canyon'), 'native canyon spline present');
  check(Reg.stack.some(l => l.splineMode === 'river'), 'native river spline present');
  check(Reg.stack.filter(l => l.splineMode === 'grade').length >= 3, 'grade road + trail + tunnel road present');
  check(Reg.stack.some(l => l.splineMode === 'arch3d'), 'native arch3d bridge present');
  check(Reg.stack.some(l => l.splineMode === 'tunnel'), 'native tunnel bore present');
  check(Reg.stack.filter(l => l.type === 'rock_formation').length >= 3, 'Pure-SDF rock formations on the rim');
  check(Reg.stack.every(l => NATIVE_TYPES.has(l.type) && !CUSTOM_GARBAGE.has(l.splineMode || l.type)), 'demo stack is 100% native layers');

  EvaluateTerrainRegion(world, Reg);
  const Rt = Reg.runtime;
  check(Rt && Rt.hasLand && Number.isFinite(Rt.maxHeight) && Rt.maxHeight > 120, `region evaluates, relief ${Rt?.maxHeight?.toFixed(0)} m`);
  const mesh = ExtractRegionTriangleMesh(world, Reg);
  check(mesh.vertexCount > 5000, `meshes (${mesh.vertexCount} verts)`);
  check(mesh.volumetric3DBrickCount >= 1, 'tunnel/arch3d volumetric bricks meshed');

  // PathNetwork reads the demo's native grade/tunnel splines
  const Net = buildPathNetworkFromLayers(Reg.stack, Reg.name);
  const Sum = summarizePathNetwork(Net);
  console.log('   demo network:', JSON.stringify(Sum.paths), JSON.stringify(Sum.tunnels));
  check(Sum.pathCount >= 3, `demo paths exported (${Sum.pathCount})`);
  check(Sum.paths.some(p => p.kind === 'road') && Sum.paths.some(p => p.kind === 'trail'), 'road + animal trail exported');
  check(Sum.tunnelCount === 1 && Sum.tunnels[0].ok, 'spur tunnel bore paired with clearance OK');
}

// ── 2) Presets emit native layers only ──────────────────────────────────────
for (const Preset of ROCK_STUDIO_3_PRESETS) {
  const built = buildRockStudio3Preset(Preset.id, { bounds: { x: -600, z: -600, width: 1200, depth: 1200 }, sampleH: () => 40 });
  const bad = built.layers.filter(l => !NATIVE_TYPES.has(l.type) || (l.splineMode && !NATIVE_SPLINE_MODES.has(l.splineMode)) || CUSTOM_GARBAGE.has(l.splineMode || l.type));
  check(bad.length === 0, `${Preset.id}: ${built.layers.length} layers, all native (${bad.map(l => l.type + ':' + l.splineMode).join(',') || 'clean'})`);
  check(built.layers.some(l => l.type === 'landform_primitive'), `${Preset.id}: uses native landform primitives`);
  const Sum = summarizePathNetwork(built.pathNetwork);
  check(Sum.pathCount >= 1 && Sum.allGradesOk !== false, `${Preset.id}: path network (${Sum.pathCount} paths)`);
  if (Preset.id === 'grand-staircase-canyon') {
    check(built.layers.some(l => l.splineMode === 'arch3d') && built.layers.some(l => l.type === 'rock_formation'), 'grand canyon: arch3d bridge + SDF rocks');
  } else {
    check(Sum.tunnelCount === 1 && Sum.tunnels[0].ok, `${Preset.id}: tunnel road + bore with clearance`);
    check(built.layers.some(l => l.splineMode === 'tunnel'), `${Preset.id}: native tunnel spline layer`);
  }
}

// ── 3) PathNetwork units (metadata only) ────────────────────────────────────
{
  const Net = createPathNetwork();
  addPath(Net, { id: 'trail1', name: 'Wash Trail', kind: 'trail', points: [[0, 0, 0], [200, 60, 8], [400, 0, 2]] });
  const rp = addPath(Net, { id: 'tun', name: 'Tunnel Rd', kind: 'tunnel-road', points: [[400, 0, 2], [520, 0, 6]] });
  const tun = addTunnel(Net, { id: 't1', name: 'Test Tunnel', pathId: rp.id, halfWidthM: 13, archHeightM: 9 });
  check(Math.abs(tun.clearanceM - tunnelClearanceM(9)) < 0.01, 'clearance = 1.38 × arch height');
  check(tun.portalA[0] === 400 && tun.portalB[0] === 520, 'portals = path endpoints');
  check(agentRoutes(Net).some(r => r.agent === 'animal' && r.pathId === 'trail1'), 'animals routed on trail');
  check(agentRoutes(Net).some(r => r.agent === 'vehicle' && r.throughTunnel === 't1'), 'vehicles routed through tunnel');
  const near = nearestPath(Net, 200, 66);
  check(near && near.kind === 'trail' && near.distM < 12, 'nearestPath finds trail');
  const Back = parsePathNetwork(serializePathNetwork(Net));
  check(Object.keys(Back.paths).length === 2 && Back.tunnels.t1.pathId === 'tun', 'JSON round-trip');
}

console.log(fail ? `\n${fail} FAILURES` : '\nALL PASSED');
process.exit(fail ? 1 : 0);
