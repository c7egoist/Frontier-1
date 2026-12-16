/*==========================================================================================================================================
                                            WORKSPACEPRESETS.JS — Rock Studio 3.0
==========================================================================================================================================*/
// Studio 3.0 scenes composed ONLY from the workspace's native tools:
//
//   landform_primitive  canyons / flat_mesa / stepped_butte / slot_canyon
//   spline (grade)      cut-&-fill roads & animal trails (Y-gizmo graded)
//   spline (canyon)     native gorge carve        spline (river)  floor water
//   spline (arch3d)     volumetric rock bridge    spline (tunnel) volumetric bore
//   rock_formation      Pure-SDF fractured rocks (QEF) on the rim
//
// No custom terrain generators: every layer below is a plain
// CreateTerrainLayer() call the editor itself makes, so the resulting
// region behaves exactly like a hand-built stack (gizmo-editable knots,
// falloffs, erosion, export — all native).

import { CreateTerrainLayer } from '../TerrainLayerStack.js';
import { createPathNetwork, addPath, addTunnel, findConnections } from './PathNetwork.js';

export const ROCK_STUDIO_3_PRESETS = [
  { id: 'grand-staircase-canyon', name: 'Grand Staircase Canyon', badge: 'CANYON 3.0', desc: 'Native canyons landform + canyon/river splines + grade rim road & floor trail + arch3d bridge + SDF rim rocks.' },
  { id: 'mesa-tunnel-road', name: 'Mesa Tunnel Road', badge: 'TUNNEL 3.0', desc: 'Native flat_mesa landform with a grade tunnel road bored through it (volumetric tunnel spline) + SDF fin.' },
  { id: 'slot-canyon-tunnel', name: 'Slot Canyon + Tunnel', badge: '3D SLOT', desc: 'Native 3D overhanging slot_canyon landform + canyon spline + floor trail + headwall tunnel road & bore.' },
];

const NO_FALLOFF = { mode: 'none', distance: 120.0, edgeFloor: 1.0 };

/**
 * Build a Studio 3.0 preset from native layers only.
 * @param bounds region bounds {x,z,width,depth}
 * @param sampleH (x,z)=>surfaceY — the editor viewport sampler (workspace tool)
 */
export function buildRockStudio3Preset(PresetId, { bounds, sampleH = () => 0, seed = 8191 } = {}) {
  const B = bounds || { x: -500, z: -500, width: 1000, depth: 1000 };
  const S = Math.min(B.width, B.depth);
  const Layers = [];
  const Net = createPathNetwork();
  Net.name = ROCK_STUDIO_3_PRESETS.find(p => p.id === PresetId)?.name || PresetId;

  const Pt = (fx, fz, dy = 0) => {
    const X = Math.round(B.x + B.width * fx), Z = Math.round(B.z + B.depth * fz);
    let Y = 0;
    try { Y = SampleHSafe(X, Z); } catch (e) { Y = 0; }
    return [X, Z, Math.round((Y + dy) * 10) / 10];
  };
  const SampleHSafe = (X, Z) => { const v = sampleH(X, Z); return Number.isFinite(v) ? v : 0; };
  const At = (fx, fz) => [Math.round(B.x + B.width * fx), Math.round(B.z + B.depth * fz)];

  const Spline = (Name, Mode, Points, Ovr = {}) => CreateTerrainLayer('spline', {
    name: Name, splineMode: Mode, points: Points, falloff: NO_FALLOFF,
    seed: Ovr.seed ?? seed, width: Ovr.width ?? 110, amount: Ovr.amount ?? 34,
    bankSmooth: Ovr.bankSmooth ?? 0.6, meander: Ovr.meander ?? 0.1,
    pathKind: Ovr.pathKind || null, tunnelId: Ovr.tunnelId || null,
  });
  const Landform = (Name, Archetype, Ovr = {}) => CreateTerrainLayer('landform_primitive', {
    name: Name, archetype: Archetype, falloff: NO_FALLOFF, seed: Ovr.seed ?? seed, ...Ovr,
  });
  const Rock = (PresetIdRock, Name, fx, fz, ScaleM, Yaw) => {
    const [wx, wz] = At(fx, fz);
    return CreateTerrainLayer('rock_formation', {
      name: Name, worldX: wx, worldZ: wz, worldScaleM: ScaleM, yawDeg: Yaw, embedDepthM: 9.0,
      fractureParams: { presetId: PresetIdRock, meshResolution: 64 },
    });
  };

  if (PresetId === 'grand-staircase-canyon') {
    // Native canyons landform (same params family as the Grand Canyon demo region)
    Layers.push(Landform('Grand Staircase Landform', 'canyons', {
      coverageMode: 'full_terrain', combine: 'replace',
      heightM: 245.0, scaleFreq: 1.35, flatFloor: 0.24, meanderAmp: 0.42,
      strataSteps: 6, fluteDepth: 0.76, asymmetry: 0.58, wallOverhang: 0.48,
      azimuthDeg: 28.0, detailRoughness: 0.46,
    }));
    const gorgePts = [Pt(0.04, 0.42, 12), Pt(0.28, 0.55, 10), Pt(0.52, 0.44, 10), Pt(0.74, 0.58, 10), Pt(0.97, 0.46, 12)];
    Layers.push(Spline('Canyon Gorge Line', 'canyon', gorgePts, { width: S * 0.30, amount: 78, bankSmooth: 0.42, meander: 0.30, seed: seed + 1 }));
    Layers.push(Spline('Gorge River', 'river', gorgePts.map(p => [p[0], p[1], Math.round((p[2] - 70) * 10) / 10]),
      { width: S * 0.12, amount: 8, bankSmooth: 0.65, meander: 0.24, seed: seed + 2 }));
    const rimRoad = [Pt(0.05, 0.18, 3), Pt(0.30, 0.26, 3), Pt(0.55, 0.18, 3), Pt(0.80, 0.28, 3), Pt(0.96, 0.20, 3)];
    Layers.push(Spline('Rim Road — drivable', 'grade', rimRoad, { width: 30, amount: 34, bankSmooth: 0.55, pathKind: 'road', seed: seed + 3 }));
    const floorTrail = gorgePts.map(p => [p[0], p[1] + Math.round(B.depth * 0.04), Math.round((p[2] - 72) * 10) / 10]);
    Layers.push(Spline('Gorge Floor Trail — animals', 'grade', floorTrail, { width: 16, amount: 20, bankSmooth: 0.5, pathKind: 'trail', seed: seed + 4 }));
    Layers.push(Spline('Natural Bridge', 'arch3d', [Pt(0.52, 0.28, 20), Pt(0.52, 0.44, 30), Pt(0.52, 0.60, 20)],
      { width: 56, amount: 22, bankSmooth: 0.4, seed: seed + 5 }));
    Layers.push(Rock('karst-tafoni-tower', 'SDF Hoodoo Tower', 0.20, 0.72, 165, 24));
    Layers.push(Rock('cracked-monolith', 'SDF Cracked Monolith', 0.82, 0.76, 185, -14));
    Layers.push(Rock('thermal-90-fin', 'SDF Desert Fin', 0.64, 0.16, 150, 38));
    addPath(Net, { id: 'rim-road', name: 'Rim Road', kind: 'road', points: rimRoad });
    addPath(Net, { id: 'floor-trail', name: 'Gorge Floor Animal Trail', kind: 'trail', points: floorTrail });
  }
  else if (PresetId === 'mesa-tunnel-road') {
    Layers.push(Landform('Flat-Topped Mesa', 'flat_mesa', {
      combine: 'smin', centerX: At(0.55, 0.50)[0], centerZ: At(0.55, 0.50)[1],
      radiusM: Math.round(S * 0.30), heightM: 165,
      footprintPower: 3.6, cliffSteepness: 0.88, talusApron: 0.48, strataSteps: 5, detailRoughness: 0.22, blendK: 20,
    }));
    Layers.push(Landform('Stepped Butte', 'stepped_butte', {
      combine: 'smin', centerX: At(0.18, 0.74)[0], centerZ: At(0.18, 0.74)[1],
      radiusM: Math.round(S * 0.15), heightM: 140,
      footprintPower: 2.6, cliffSteepness: 0.86, talusApron: 0.62, strataSteps: 6, detailRoughness: 0.22, blendK: 18,
    }));
    // Tunnel road: west low → bore floor under the mesa → east low (grade spline elevations)
    const baseY = SampleHSafe(...At(0.05, 0.52));
    const roadPts = [
      Pt(0.05, 0.52, 2),
      [At(0.26, 0.51)[0], At(0.26, 0.51)[1], Math.round((baseY + 30) * 10) / 10],
      [At(0.45, 0.50)[0], At(0.45, 0.50)[1], Math.round((baseY + 52) * 10) / 10],
      [At(0.64, 0.50)[0], At(0.64, 0.50)[1], Math.round((baseY + 52) * 10) / 10],
      [At(0.80, 0.50)[0], At(0.80, 0.50)[1], Math.round((baseY + 30) * 10) / 10],
      Pt(0.96, 0.48, 3),
    ];
    Layers.push(Spline('Mesa Tunnel Road — drivable', 'grade', roadPts,
      { width: 28, amount: 34, bankSmooth: 0.5, pathKind: 'tunnel-road', tunnelId: 'mesa-tunnel', seed: seed + 11 }));
    const archH = 10;
    const borePts = roadPts.slice(2, 5).map(p => [p[0], p[1], Math.round((p[2] + archH * 0.38) * 10) / 10]);
    Layers.push(Spline('Mesa Tunnel Bore', 'tunnel', borePts,
      { width: 30, amount: archH, bankSmooth: 0.35, tunnelId: 'mesa-tunnel', seed: seed + 12 }));
    Layers.push(Rock('thermal-90-fin', 'SDF Desert Fin', 0.38, 0.24, 155, 30));
    Layers.push(Rock('al-naslaa-split', 'SDF Balanced Rock', 0.84, 0.72, 120, 12));
    const rp = addPath(Net, { id: 'mesa-tunnel-road', name: 'Mesa Tunnel Road', kind: 'tunnel-road', points: roadPts });
    addTunnel(Net, { id: 'mesa-tunnel', name: 'Mesa Tunnel', pathId: rp.id, halfWidthM: 15, archHeightM: archH });
  }
  else if (PresetId === 'slot-canyon-tunnel') {
    Layers.push(Landform('Headwall Mesa', 'flat_mesa', {
      combine: 'smin', centerX: At(0.84, 0.46)[0], centerZ: At(0.84, 0.46)[1],
      radiusM: Math.round(S * 0.17), heightM: 150,
      footprintPower: 3.4, cliffSteepness: 0.88, talusApron: 0.5, strataSteps: 5, detailRoughness: 0.22, blendK: 20,
    }));
    // Native 3D overhanging slot canyon landform (volumetric SDF walls)
    Layers.push(Landform('3D Overhanging Slot Canyon', 'slot_canyon', {
      combine: 'smax_sub', centerX: At(0.36, 0.62)[0], centerZ: At(0.36, 0.62)[1],
      radiusM: Math.round(S * 0.055), lengthM: Math.round(S * 0.42), heightM: 120,
      azimuthDeg: 38, flatFloor: 0.20, meanderAmp: 0.62, wallOverhang: 0.68, detailRoughness: 0.20, blendK: 10,
    }));
    const slotPts = [Pt(0.08, 0.80, 16), Pt(0.30, 0.64, 12), Pt(0.52, 0.68, 12), Pt(0.68, 0.54, 14)];
    Layers.push(Spline('Slot Canyon Line', 'canyon', slotPts, { width: 56, amount: 66, bankSmooth: 0.35, meander: 0.22, seed: seed + 21 }));
    const slotTrail = slotPts.map(p => [p[0], p[1], Math.round((p[2] - 60) * 10) / 10]);
    Layers.push(Spline('Slot Floor Trail — animals', 'grade', slotTrail, { width: 15, amount: 20, bankSmooth: 0.5, pathKind: 'trail', seed: seed + 22 }));
    const baseY = SampleHSafe(...At(0.68, 0.50));
    const tunRoad = [
      Pt(0.66, 0.52, -44),
      [At(0.78, 0.49)[0], At(0.78, 0.49)[1], Math.round((baseY + 8) * 10) / 10],
      [At(0.90, 0.46)[0], At(0.90, 0.46)[1], Math.round((baseY + 14) * 10) / 10],
      Pt(0.98, 0.44, -30),
    ];
    Layers.push(Spline('Headwall Tunnel Road — drivable', 'grade', tunRoad,
      { width: 26, amount: 30, bankSmooth: 0.5, pathKind: 'tunnel-road', tunnelId: 'headwall-tunnel', seed: seed + 23 }));
    const archH = 9;
    Layers.push(Spline('Headwall Tunnel Bore', 'tunnel',
      tunRoad.slice(1, 3).map(p => [p[0], p[1], Math.round((p[2] + archH * 0.38) * 10) / 10]),
      { width: 28, amount: archH, bankSmooth: 0.35, tunnelId: 'headwall-tunnel', seed: seed + 24 }));
    Layers.push(Rock('karst-tafoni-tower', 'SDF Hoodoo Tower', 0.30, 0.30, 150, 40));
    Layers.push(Rock('frost-wedged-arete', 'SDF Rock Arête', 0.58, 0.22, 140, -25));
    const tp = addPath(Net, { id: 'headwall-tunnel-road', name: 'Headwall Tunnel Road', kind: 'tunnel-road', points: tunRoad });
    addTunnel(Net, { id: 'headwall-tunnel', name: 'Headwall Tunnel', pathId: tp.id, halfWidthM: 14, archHeightM: archH });
    addPath(Net, { id: 'slot-trail', name: 'Slot Canyon Animal Trail', kind: 'trail', points: slotTrail });
  }
  else {
    throw new Error(`Unknown Rock Studio 3.0 preset: ${PresetId}`);
  }

  findConnections(Net);
  return { presetId: PresetId, layers: Layers, pathNetwork: Net };
}
