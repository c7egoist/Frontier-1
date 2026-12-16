/*==========================================================================================================================================
                                          REALISTICCANYONPRESETS.JS — Rock Studio 3.0
==========================================================================================================================================*/
// One-click Studio 3.0 scenes built with the editor's own tools:
//
//   • `canyon_realistic` splines — terraced cliff/bench strata walls, talus
//     aprons and a flat wash floor (CanyonProfile), with a graded river
//     spline sharing the centreline so water sits in the canyon floor.
//   • `formation_heightfield` layers — mesas/buttes/hoodoos/fins the canyon
//     cuts between, plus volumetric `arch3d` natural bridges over the gorge.
//   • `path` splines — a drivable ROAD on the rim and an ANIMAL TRAIL on the
//     canyon floor, both grade-limited, both flattened into the terrain.
//   • `tunnel` splines — true volumetric bores (arched roof, flat floor)
//     coaxial with a tunnel-road path, with portal/clearance metadata in
//     the exported PathNetwork.
//
// `buildRockStudio3Preset()` returns ready-to-push layers (via the editor's
// own CreateTerrainLayer) plus a frontier-pathnetwork@1 document describing
// exactly who may travel where. `buildPathNetworkFromLayers()` rebuilds that
// document from ANY region stack, so hand-drawn paths export the same way.

import { CreateTerrainLayer } from '../TerrainLayerStack.js';
import { createPathNetwork, addPath, addTunnel, findConnections, tunnelClearanceM } from './PathNetwork.js';
import { createFormation } from './RockFormations3.js';
import { CANYON_PROFILE_PRESETS } from './CanyonProfile.js';

export const ROCK_STUDIO_3_PRESETS = [
  { id: 'grand-staircase-canyon', name: 'Grand Staircase Canyon', badge: 'CANYON 3.0', desc: 'Terraced Grand-Canyon gorge: strata walls, talus, river floor, rim road, floor animal trail, natural bridge + mesa/hoodoo formations.' },
  { id: 'slot-canyon-tunnel', name: 'Slot Canyon + Headwall Tunnel', badge: 'SLOT 3.0', desc: 'Narrow slot canyon with a vehicle tunnel bored through the headwall mesa — path, portal and clearance included.' },
  { id: 'mesa-tunnel-road', name: 'Mesa Tunnel Road', badge: 'TUNNEL 3.0', desc: 'A drivable road that climbs to a mesa, dives through a rock tunnel bore and out the far portal; animal trail loops the rim.' },
];

const NO_FALLOFF = { mode: 'none', distance: 120.0, edgeFloor: 1.0 };

function pointAt(B, Fx, Fz, Dy, SampleH) {
  const X = Math.round(B.x + B.width * Fx);
  const Z = Math.round(B.z + B.depth * Fz);
  let Y = 0;
  try { Y = SampleH(X, Z) || 0; } catch (e) { Y = 0; }
  return [X, Z, Math.round((Y + Dy) * 10) / 10];
}

function splineLayer(Name, Mode, Points, Ovr = {}) {
  return CreateTerrainLayer('spline', {
    name: Name, splineMode: Mode, points: Points,
    falloff: NO_FALLOFF, seed: Ovr.seed ?? 8191,
    width: Ovr.width ?? 110, amount: Ovr.amount ?? 34,
    bankSmooth: Ovr.bankSmooth ?? 0.62, meander: Ovr.meander ?? 0.08,
    canyonProfile: Ovr.canyonProfile, strataSteps: Ovr.strataSteps,
    cliffCrispness: Ovr.cliffCrispness, talusFrac: Ovr.talusFrac, talusH: Ovr.talusH,
    floorHalfFrac: Ovr.floorHalfFrac, pathKind: Ovr.pathKind || null, tunnelId: Ovr.tunnelId || null,
  });
}

function formationLayer(F, Extra = {}) {
  return CreateTerrainLayer('formation_heightfield', {
    name: Extra.name || `Formation 3.0 · ${F.type}`,
    formationType: F.type, worldX: F.x, worldZ: F.z,
    radiusM: F.radiusM, heightM: F.heightM, yawDeg: F.yawDeg,
    elongation: F.elongation, seed: F.seed, falloff: NO_FALLOFF, ...Extra,
  });
}

/**
 * Build a Studio 3.0 preset for a region.
 * @param Bounds region bounds {x,z,width,depth}
 * @param SampleH (x,z)=>surfaceY sampler (editor passes the 3D viewport sampler; tests pass a stub)
 */
export function buildRockStudio3Preset(PresetId, { bounds, sampleH = () => 0, seed = 8191 } = {}) {
  const B = bounds || { x: -500, z: -500, width: 1000, depth: 1000 };
  const Layers = [];
  const Formations = [];
  const Net = createPathNetwork();
  Net.name = ROCK_STUDIO_3_PRESETS.find(p => p.id === PresetId)?.name || PresetId;
  const P = (fx, fz, dy = 0) => pointAt(B, fx, fz, dy, sampleH);
  const at = (fx, fz) => [Math.round(B.x + B.width * fx), Math.round(B.z + B.depth * fz)];

  if (PresetId === 'grand-staircase-canyon') {
    // Main gorge: meandering W→E, rim knots sampled on the surface.
    const gorgePts = [P(0.04, 0.42, 14), P(0.28, 0.55, 12), P(0.52, 0.44, 12), P(0.74, 0.58, 12), P(0.97, 0.46, 14)];
    Layers.push(splineLayer('Realistic Canyon · Grand Staircase', 'canyon_realistic', gorgePts, {
      width: Math.min(B.width, B.depth) * 0.46, amount: 95, canyonProfile: 'grand',
      strataSteps: 7, cliffCrispness: 0.78, talusFrac: 0.15, talusH: 0.15, floorHalfFrac: 0.15, seed,
    }));
    // River sharing the floor centreline (graded).
    Layers.push(splineLayer('Canyon River (floor)', 'river',
      gorgePts.map(pt => [pt[0], pt[1], Math.round((pt[2] - 88) * 10) / 10]),
      { width: Math.min(B.width, B.depth) * 0.20, amount: 6, bankSmooth: 0.7, meander: 0.05, seed: seed + 7 }));
    // Rim road (vehicles) on the north rim + floor trail (animals) along the wash.
    const rimRoad = [P(0.05, 0.20, 4), P(0.30, 0.28, 4), P(0.55, 0.20, 4), P(0.80, 0.30, 4), P(0.96, 0.22, 4)];
    Layers.push(splineLayer('Rim Road — drivable', 'path', rimRoad, { width: 26, amount: 4, pathKind: 'road', seed: seed + 11 }));
    const floorTrail = gorgePts.map(pt => [pt[0], pt[1] + Math.round(B.depth * 0.035), Math.round((pt[2] - 90) * 10) / 10]);
    Layers.push(splineLayer('Canyon Floor Trail — animals', 'path', floorTrail, { width: 15, amount: 2, pathKind: 'trail', seed: seed + 13 }));
    // Natural rock bridge (volumetric arch3d) spanning the gorge mid-reach.
    const bx = 0.52, bzA = 0.30, bzB = 0.60;
    Layers.push(splineLayer('Natural Bridge (arch3d)', 'arch3d',
      [P(bx, bzA, 26), P(bx, (bzA + bzB) / 2, 34), P(bx, bzB, 26)],
      { width: 54, amount: 20, seed: seed + 17 }));
    // Formations the canyon wraps around.
    const mesaF = createFormation('mesa', { x: at(0.28, 0.78)[0], z: at(0.28, 0.78)[1], radiusM: Math.min(B.width, B.depth) * 0.20, heightM: 80, yawDeg: 12, seed });
    const butteF = createFormation('butte', { x: at(0.80, 0.82)[0], z: at(0.80, 0.82)[1], radiusM: Math.min(B.width, B.depth) * 0.11, heightM: 88, yawDeg: -20, seed: seed + 3 });
    const finF = createFormation('fin', { x: at(0.62, 0.16)[0], z: at(0.62, 0.16)[1], radiusM: Math.min(B.width, B.depth) * 0.15, heightM: 48, yawDeg: 38, seed: seed + 5 });
    Formations.push(mesaF, butteF, finF);
    for (const F of Formations) Layers.push(formationLayer(F));
    for (let i = 0; i < 3; i++) {
      const hf = createFormation('hoodoo', { x: at(0.16 + i * 0.07, 0.72)[0], z: at(0.16 + i * 0.07, 0.72)[1], radiusM: 42 + i * 6, heightM: 58 + i * 9, seed: seed + 21 + i });
      Formations.push(hf); Layers.push(formationLayer(hf));
    }
    addPath(Net, { id: 'rim-road', name: 'Rim Road', kind: 'road', points: rimRoad });
    addPath(Net, { id: 'floor-trail', name: 'Canyon Floor Animal Trail', kind: 'trail', points: floorTrail });
  }
  else if (PresetId === 'slot-canyon-tunnel') {
    const slotPts = [P(0.06, 0.78, 20), P(0.30, 0.62, 18), P(0.52, 0.66, 18), P(0.70, 0.52, 20)];
    Layers.push(splineLayer('Slot Canyon (realistic)', 'canyon_realistic', slotPts, {
      width: 64, amount: 62, canyonProfile: 'slot', strataSteps: 11, cliffCrispness: 0.55,
      talusFrac: 0.03, talusH: 0.04, floorHalfFrac: 0.05, seed: seed + 31,
    }));
    const slotTrail = slotPts.map(pt => [pt[0], pt[1], Math.round((pt[2] - 58) * 10) / 10]);
    Layers.push(splineLayer('Slot Floor Trail — animals', 'path', slotTrail, { width: 13, amount: 2, pathKind: 'trail', seed: seed + 33 }));
    // Headwall mesa the tunnel bores through (east end of the slot).
    const headF = createFormation('mesa', { x: at(0.84, 0.46)[0], z: at(0.84, 0.46)[1], radiusM: Math.min(B.width, B.depth) * 0.17, heightM: 105, elongation: 1.15, yawDeg: 65, seed: seed + 35 });
    Formations.push(headF); Layers.push(formationLayer(headF));
    const spireF = createFormation('spire', { x: at(0.38, 0.30)[0], z: at(0.38, 0.30)[1], radiusM: 60, heightM: 82, seed: seed + 37 });
    Formations.push(spireF); Layers.push(formationLayer(spireF));
    // Tunnel road: path through the mesa + coaxial volumetric bore.
    const tunPathPts = [P(0.68, 0.50, -52), P(0.78, 0.48, -46), P(0.88, 0.45, -40), P(0.97, 0.43, -34)];
    Layers.push(splineLayer('Tunnel Road — drivable', 'path', tunPathPts, { width: 24, amount: 3, pathKind: 'tunnel-road', tunnelId: 'headwall-tunnel', seed: seed + 39 }));
    const archH = 9;
    Layers.push(splineLayer('Headwall Tunnel Bore', 'tunnel',
      tunPathPts.map(pt => [pt[0], pt[1], Math.round((pt[2] + archH * 0.38) * 10) / 10]),
      { width: 26, amount: archH, tunnelId: 'headwall-tunnel', seed: seed + 41 }));
    addPath(Net, { id: 'slot-trail', name: 'Slot Canyon Animal Trail', kind: 'trail', points: slotTrail });
    const tp = addPath(Net, { id: 'headwall-tunnel-road', name: 'Headwall Tunnel Road', kind: 'tunnel-road', points: tunPathPts });
    addTunnel(Net, { id: 'headwall-tunnel', name: 'Headwall Tunnel', pathId: tp.id, halfWidthM: 13, archHeightM: archH, lining: 'cut-rock-arch' });
  }
  else if (PresetId === 'mesa-tunnel-road') {
    const mesaF = createFormation('mesa', { x: at(0.55, 0.50)[0], z: at(0.55, 0.50)[1], radiusM: Math.min(B.width, B.depth) * 0.30, heightM: 110, elongation: 1.35, yawDeg: 0, seed: seed + 51 });
    Formations.push(mesaF); Layers.push(formationLayer(mesaF));
    const roadPts = [P(0.04, 0.52, 2), P(0.24, 0.50, 6), P(0.42, 0.50, -18), P(0.58, 0.50, -16), P(0.74, 0.50, -10), P(0.95, 0.48, 3)];
    Layers.push(splineLayer('Mesa Tunnel Road — drivable', 'path', roadPts, { width: 28, amount: 3, pathKind: 'tunnel-road', tunnelId: 'mesa-tunnel', seed: seed + 53 }));
    const archH2 = 10;
    // Bore only the buried middle reach (portals where the road enters/exits the mesa).
    const borePts = roadPts.slice(2, 5).map(pt => [pt[0], pt[1], Math.round((pt[2] + archH2 * 0.38) * 10) / 10]);
    Layers.push(splineLayer('Mesa Tunnel Bore', 'tunnel', borePts, { width: 30, amount: archH2, tunnelId: 'mesa-tunnel', seed: seed + 57 }));
    // Animal rim trail looping the mesa top.
    const rimTrail = [P(0.30, 0.30, 34), P(0.55, 0.26, 38), P(0.80, 0.32, 34), P(0.82, 0.52, 30), P(0.55, 0.72, 36), P(0.30, 0.68, 32)];
    Layers.push(splineLayer('Mesa Rim Trail — animals', 'path', rimTrail, { width: 14, amount: 2, pathKind: 'trail', seed: seed + 59 }));
    const finF = createFormation('fin', { x: at(0.16, 0.74)[0], z: at(0.16, 0.74)[1], radiusM: Math.min(B.width, B.depth) * 0.13, heightM: 44, yawDeg: -32, seed: seed + 61 });
    Formations.push(finF); Layers.push(formationLayer(finF));
    const rp = addPath(Net, { id: 'mesa-tunnel-road', name: 'Mesa Tunnel Road', kind: 'tunnel-road', points: roadPts });
    addTunnel(Net, { id: 'mesa-tunnel', name: 'Mesa Tunnel', pathId: rp.id, halfWidthM: 15, archHeightM: archH2, lining: 'cut-rock-arch' });
    addPath(Net, { id: 'mesa-rim-trail', name: 'Mesa Rim Animal Trail', kind: 'trail', points: rimTrail, loop: true });
  }
  else {
    throw new Error(`Unknown Rock Studio 3.0 preset: ${PresetId}`);
  }

  findConnections(Net);
  return { presetId: PresetId, layers: Layers, formations: Formations, pathNetwork: Net };
}

/**
 * Rebuild a frontier-pathnetwork@1 document from a region's layer stack:
 * every `path` spline becomes a traveller route; every `tunnel` spline is
 * paired to the nearest tunnel-road path and becomes a bore record with
 * portals + clearance. Hand-drawn editor paths export exactly like presets.
 */
export function buildPathNetworkFromLayers(Stack, RegionName = '') {
  const Net = createPathNetwork();
  if (RegionName) Net.name = RegionName;
  const Paths = (Stack || []).filter(L => L && L.enabled !== false && L.type === 'spline' && L.splineMode === 'path' && Array.isArray(L.points) && L.points.length >= 2);
  const Tunnels = (Stack || []).filter(L => L && L.enabled !== false && L.type === 'spline' && L.splineMode === 'tunnel' && Array.isArray(L.points) && L.points.length >= 2);
  for (const L of Paths) {
    const Kind = L.pathKind || 'trail';
    try {
      addPath(Net, { id: L.id, name: L.name, kind: Kind, points: L.points, widthM: PATH_DESIGN_WIDTH(Kind, L) });
    } catch (e) { /* skip degenerate paths */ }
  }
  for (const L of Tunnels) {
    const HalfW = Math.max(5, (Number(L.width) || 34) * 0.5);
    const ArchH = Math.max(4, Number(L.amount) || 10);
    // Pair with the nearest path by centreline midpoint distance.
    const Mid = L.points[Math.floor(L.points.length / 2)];
    let Best = null, BestD = 1e18;
    for (const P of Object.values(Net.paths)) {
      const pm = P.points[Math.floor(P.points.length / 2)];
      const d = Math.hypot(pm[0] - Mid[0], pm[1] - Mid[1]);
      if (d < BestD) { BestD = d; Best = P; }
    }
    if (Best) {
      try { addTunnel(Net, { id: L.tunnelId || `tunnel-${L.id}`, name: L.name, pathId: Best.id, halfWidthM: HalfW, archHeightM: ArchH }); } catch (e) { /* noop */ }
    }
  }
  findConnections(Net);
  return Net;
}

function PATH_DESIGN_WIDTH(Kind, Layer) {
  // Editor spline `width` is the visible ribbon at editor scale; the network
  // stores the true drivable design width for vehicles/animals.
  if (Kind === 'trail') return 3.2;
  if (Kind === 'tunnel-road') return 8.0;
  return 9.0;
}

export { tunnelClearanceM, CANYON_PROFILE_PRESETS };
