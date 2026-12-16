// Rock Studio 3.0 — headless verification (no browser needed):
//   node tests/rock-studio-3.test.mjs
// Covers: realistic canyon profiles (terraces/talus/slot), formation sampler,
// graded path network (roads/trails/tunnels, agents, export/import), the
// three one-click presets, and full TerrainLayerStack integration
// (canyon_realistic + path + formation_heightfield + tunnel volumetric bore
// evaluated on a real region and meshed).
import { WorldMask2D } from '../Engine/WorldMask2D.js';
import {
  SeedThreeDemoTerrains, EvaluateTerrainRegion, ExtractRegionTriangleMesh,
} from '../Engine/TerrainLayerStack.js';
import {
  terracedCanyonOffset, slotCanyonOffset, gradeLimitPoints, maxGradeOf,
} from '../Engine/CanyonPaths3/CanyonProfile.js';
import {
  createFormation, formationHeightAt, FORMATION_LIBRARY,
} from '../Engine/CanyonPaths3/RockFormations3.js';
import {
  createPathNetwork, addPath, addTunnel, agentRoutes, nearestPath,
  summarizePathNetwork, serializePathNetwork, parsePathNetwork,
  tunnelClearanceM, PATH_KINDS,
} from '../Engine/CanyonPaths3/PathNetwork.js';
import {
  ROCK_STUDIO_3_PRESETS, buildRockStudio3Preset, buildPathNetworkFromLayers,
} from '../Engine/CanyonPaths3/RealisticCanyonPresets.js';

let fail = 0;
const check = (ok, msg) => { console.log(ok ? 'OK  ' : 'BAD ', msg); if (!ok) fail++; };

// ── Canyon profiles ─────────────────────────────────────────────────────────
{
  const at = (d, o = {}) => terracedCanyonOffset({ dist: d, halfWidth: 200, depth: 100, ...o });
  check(Math.abs(at(0) + 100) < 0.01, 'grand canyon: flat wash floor at −depth');
  check(at(30) === -100, 'grand canyon: floor stays flat across the wash');
  check(at(60) > -100 && at(60) < -80, 'talus apron rises off the floor');
  check(at(200) === 0 && at(260) === 0, 'rim returns to plateau level');
  const wall = [70, 90, 110, 130, 150, 170, 190].map(d => at(d));
  check(wall.every((v, i) => i === 0 || v >= wall[i - 1] - 1e-9), 'terraced wall rises monotonically rimward');
  const steps = new Set(wall.map(v => Math.round(v / 5) * 5));
  check(steps.size >= 4, `strata ledges present (${steps.size} distinct bench heights)`);
  const slot = (d) => slotCanyonOffset({ dist: d, halfWidth: 32, depth: 60 });
  check(Math.abs(slot(0) + 60) < 0.01 && slot(6) < -30 && slot(12) < -18, 'slot canyon: hairline floor, steep walls');
  check(slot(32) > -12 && slot(45) === 0, 'slot canyon: lip flares to rim quickly');
}

// ── Formation sampler ───────────────────────────────────────────────────────
{
  const F = (type, x, z) => formationHeightAt(createFormation(type, { x: 0, z: 0 }), x, z);
  check(F('mesa', 0, 0) > 70, 'mesa plateau at full height');
  check(F('mesa', 600, 0) === 0, 'mesa ends at its footprint');
  check(F('butte', 0, 0) > F('butte', 110, 0) && F('butte', 110, 0) > 5, 'butte summit > flank > 0');
  check(F('hoodoo', 0, 0) > 55 && F('hoodoo', 40, 0) > 10, 'hoodoo tower stands with stepped profile');
  check(F('fin', 0, 0) > 40 && F('fin', 0, 70) < 3, 'fin wall: high crest, thin flanks');
  check(F('amphitheatre', 220, 0) > 40, 'amphitheatre back wall is tall');
  check(F('amphitheatre', -220, 0) < F('amphitheatre', 220, 0) * 0.3, 'amphitheatre mouth opens toward −X');
  check(FORMATION_LIBRARY.length >= 10, 'formation library has ≥10 types');
}

// ── Path network: grades, agents, tunnels, export ───────────────────────────
{
  const Net = createPathNetwork();
  const steep = addPath(Net, { id: 'steep', name: 'Steep', kind: 'road', points: [[0, 0, 0], [100, 0, 90]] });
  check(steep.gradeOk && steep.maxGrade <= PATH_KINDS.road.maxGrade + 1e-9, 'grade limiter makes a cliff road drivable');
  addPath(Net, { id: 'trail1', name: 'Wash Trail', kind: 'trail', points: [[0, 0, 0], [200, 60, 8], [400, 0, 2]] });
  const rp = addPath(Net, { id: 'tun', name: 'Tunnel Rd', kind: 'tunnel-road', points: [[400, 0, 2], [520, 0, 6]] });
  const tun = addTunnel(Net, { id: 't1', name: 'Test Tunnel', pathId: rp.id, halfWidthM: 13, archHeightM: 9 });
  check(Math.abs(tun.clearanceM - tunnelClearanceM(9)) < 0.01 && tunnelClearanceM(9) > 12, 'tunnel clearance = 1.38 × arch height');
  check(tun.clearanceOkForVehicles, 'test tunnel clears vehicles');
  check(tun.portalA[0] === 400 && tun.portalB[0] === 520, 'tunnel portals are the path endpoints');
  const routes = agentRoutes(Net);
  check(routes.some(r => r.agent === 'animal' && r.pathId === 'trail1'), 'animals get a trail route');
  check(routes.some(r => r.agent === 'vehicle' && r.throughTunnel === 't1'), 'vehicles route through the tunnel');
  const near = nearestPath(Net, 200, 66);
  check(near && near.kind === 'trail' && near.distM < 12, 'nearestPath finds the trail at the wash');
  const Sum = summarizePathNetwork(Net);
  check(Sum.pathCount === 3 && Sum.tunnelCount === 1 && Sum.allGradesOk, 'network summary consistent');
  const Back = parsePathNetwork(serializePathNetwork(Net));
  check(Object.keys(Back.paths).length === 3 && Back.tunnels.t1.pathId === 'tun', 'JSON export/import round-trips');
  const graded = gradeLimitPoints([[0, 0, 0], [50, 0, 80], [100, 0, 0]], 0.2);
  check(maxGradeOf(graded) <= 0.201, 'gradeLimitPoints honours maxGrade both ways');
}

// ── Presets build valid layer stacks + networks ─────────────────────────────
for (const Preset of ROCK_STUDIO_3_PRESETS) {
  const built = buildRockStudio3Preset(Preset.id, { bounds: { x: -600, z: -600, width: 1200, depth: 1200 }, sampleH: () => 40 });
  check(built.layers.length >= 5, `${Preset.id}: ${built.layers.length} layers`);
  check(built.layers.some(l => l.splineMode === 'canyon_realistic' || l.splineMode === 'path'), `${Preset.id}: has canyon/path splines`);
  const Sum = summarizePathNetwork(built.pathNetwork);
  check(Sum.pathCount >= 2 && Sum.allGradesOk, `${Preset.id}: network has graded paths (${Sum.pathCount})`);
  if (Preset.id === 'grand-staircase-canyon') check(Sum.tunnelCount === 0 && built.layers.some(l => l.splineMode === 'arch3d'), 'grand canyon: natural bridge arch3d present');
  else check(Sum.tunnelCount === 1 && Sum.tunnels[0].ok, `${Preset.id}: drivable tunnel with clearance`);
  check(built.formations.length >= 2, `${Preset.id}: rock formations placed (${built.formations.length})`);
}

// ── Full integration: evaluate + mesh a real region with Studio 3.0 layers ──
{
  const world = new WorldMask2D();
  const { regions } = SeedThreeDemoTerrains(world);
  const Reg = regions[1];
  const built = buildRockStudio3Preset('mesa-tunnel-road', { bounds: Reg.bounds, sampleH: () => 30 });
  Reg.stack.push(...built.layers);
  EvaluateTerrainRegion(world, Reg);
  const Rt = Reg.runtime;
  check(Rt && Rt.hasLand, 'mesa-tunnel-road region evaluates');
  const pathCells = Rt.pathChannel ? [...Rt.pathChannel].filter(v => v > 0.05).length : 0;
  check(pathCells > 100, `path tread tint cells present (${pathCells})`);
  const mesh = ExtractRegionTriangleMesh(world, Reg);
  check(mesh.vertexCount > 1000 && mesh.triangleCount > 1000, 'region meshes to real geometry');
  check(mesh.volumetric3DBrickCount >= 1, 'tunnel bore becomes volumetric 3D mesh bricks');
  const Net = buildPathNetworkFromLayers(Reg.stack, Reg.name);
  const Sum = summarizePathNetwork(Net);
  check(Sum.pathCount >= 2 && Sum.tunnelCount === 1, `hand stacks export a network (${Sum.pathCount} paths, ${Sum.tunnelCount} tunnel)`);
}
{
  const world = new WorldMask2D();
  const { regions } = SeedThreeDemoTerrains(world);
  const Reg = regions[0];
  const built = buildRockStudio3Preset('grand-staircase-canyon', { bounds: Reg.bounds, sampleH: () => 50 });
  Reg.stack.push(...built.layers);
  EvaluateTerrainRegion(world, Reg);
  const Rt = Reg.runtime;
  check(Number.isFinite(Rt.maxHeight) && Rt.maxHeight > 100, `grand canyon region max relief ${Rt.maxHeight.toFixed(0)} m`);
  const hs = [...Rt.heights].filter(Number.isFinite);
  check(Math.max(...hs) - Math.min(...hs) > 80, 'canyon carve + formations create deep relief');
}

console.log(fail ? `\n${fail} FAILURES` : '\nALL PASSED');
process.exit(fail ? 1 : 0);
