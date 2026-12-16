/*==========================================================================================================================================
                                                          PATHNETWORK.JS — Rock Studio 3.0
==========================================================================================================================================*/
// The shared drivable/walkable path network for 3D Landscape.
//
// One network serves BOTH kinds of traveller the user asked for:
//   • players driving vehicles  — roads & tunnel-roads (and trails, slowly)
//   • animals on foot / hooves   — trails first, roads where trails end
//
// A path is a graded centreline (grade-limited so wheels and hooves can
// actually climb it) with a design width, a surface, a grip factor and a
// traveller speed. Tunnels are path segments with an arched bore: the
// network stores half-width, arch height, the resulting clear height and
// both portal points, so a game (or the Utah Cliffs playable demo, which
// ships the same data) can drive/walk straight through.
//
// JSON schema `frontier-pathnetwork@1` — export from the Terrain Editor
// (Studio 3.0 tab → Export PathNetwork) and load in-game verbatim.

import { resamplePolyline3D, gradeLimitPoints, polylineLength3D, maxGradeOf, Clamp3 } from './CanyonProfile.js';

export const PATH_KINDS = {
  road:         { label: 'Road (vehicles + animals)', designWidthM: 9.0, maxGrade: 0.30, grip: 8.5, vehicleSpeedMps: 16, animalSpeedMps: 1.4, clearanceMinM: 4.2 },
  trail:        { label: 'Animal trail (herds + foot)', designWidthM: 3.2, maxGrade: 0.24, grip: 6.0, vehicleSpeedMps: 6,  animalSpeedMps: 1.35, clearanceMinM: 2.3 },
  'tunnel-road':{ label: 'Tunnel road (vehicles + animals)', designWidthM: 8.0, maxGrade: 0.18, grip: 9.5, vehicleSpeedMps: 12, animalSpeedMps: 1.3, clearanceMinM: 4.2 },
};

export const PATH_NETWORK_VERSION = 'frontier-pathnetwork@1';

/**
 * Clear height inside the editor's arched tunnel bore
 * (TerrainLayerStack.TunnelSegSdf3D): flat floor at centreY − 0.38·archH,
 * elliptical crown at centreY + archH, so centreline clearance = 1.38·archH.
 */
export function tunnelClearanceM(ArchHeightM) {
  return 1.38 * Math.max(0.5, ArchHeightM || 0);
}
/** Height of the bore crown above the floor at a lateral offset from centre. */
export function tunnelHeightAtOffsetM(OffsetM, HalfWidthM, ArchHeightM) {
  const nx = Clamp3(Math.abs(OffsetM) / Math.max(1, HalfWidthM), 0, 1);
  const ny = Math.sqrt(Math.max(0, 1 - nx * nx));
  return tunnelClearanceM(ArchHeightM) * ny + 0.0; // floor is flat; crown lowers at edges
}

export function createPathNetwork() {
  return { version: PATH_NETWORK_VERSION, name: 'Path Network', paths: {}, tunnels: {}, connections: [] };
}

export function addPath(Net, Def) {
  const Kind = PATH_KINDS[Def.kind] ? Def.kind : 'trail';
  const Spec = PATH_KINDS[Kind];
  const RawPts = (Def.points || []).map(p => [Number(p[0]) || 0, Number(p[1]) || 0, Number.isFinite(p[2]) ? Number(p[2]) : 0]);
  if (RawPts.length < 2) throw new Error(`Path ${Def.id || '(unnamed)'} needs ≥ 2 points`);
  const Graded = gradeLimitPoints(resamplePolyline3D(RawPts, 3), Spec.maxGrade);
  const Length = polylineLength3D(Graded);
  const MaxGrade = maxGradeOf(Graded);
  const ElevationGain = Graded.reduce((s, p, i) => i ? s + Math.max(0, p[2] - Graded[i - 1][2]) : s, 0);
  const Path = {
    id: Def.id || `path-${Object.keys(Net.paths).length + 1}`,
    name: Def.name || Kind,
    kind: Kind,
    surface: Def.surface || (Kind === 'tunnel-road' ? 'paved-tunnel' : Kind === 'road' ? 'dirt-road' : 'animal-trail'),
    widthM: Def.widthM ?? Spec.designWidthM,
    grip: Def.grip ?? Spec.grip,
    loop: !!Def.loop,
    tunnelId: Def.tunnelId || null,
    points: Graded.map(p => [round2(p[0]), round2(p[1]), round2(p[2])]),
    lengthM: round2(Length),
    maxGrade: round2(MaxGrade),
    elevationGainM: round2(ElevationGain),
    gradeOk: MaxGrade <= Spec.maxGrade + 1e-6,
    vehicleSpeedMps: Spec.vehicleSpeedMps,
    animalSpeedMps: Spec.animalSpeedMps,
  };
  Net.paths[Path.id] = Path;
  return Path;
}

const round2 = (v) => Math.round(v * 100) / 100;

export function addTunnel(Net, Def) {
  const Path = Net.paths[Def.pathId];
  if (!Path) throw new Error(`Tunnel ${Def.id} references missing path ${Def.pathId}`);
  const HalfW = Def.halfWidthM ?? Math.max(5, (Def.widthM || Path.widthM) / 2 + 1.5);
  const ArchH = Def.archHeightM ?? 7;
  const Clearance = tunnelClearanceM(ArchH);
  const Tun = {
    id: Def.id || `tunnel-${Object.keys(Net.tunnels).length + 1}`,
    name: Def.name || 'Tunnel',
    pathId: Path.id,
    halfWidthM: round2(HalfW),
    archHeightM: round2(ArchH),
    clearanceM: round2(Clearance),
    clearanceOkForVehicles: Clearance >= PATH_KINDS['tunnel-road'].clearanceMinM,
    clearanceOkForAnimals: Clearance >= PATH_KINDS.trail.clearanceMinM,
    portalA: Path.points[0].slice(),
    portalB: Path.points[Path.points.length - 1].slice(),
    lining: Def.lining || 'cut-rock-arch',
  };
  Net.tunnels[Tun.id] = Tun;
  Path.tunnelId = Tun.id;
  Path.kind = 'tunnel-road';
  return Tun;
}

/** Connect paths whose endpoints land within `TolM` of each other (a graph). */
export function findConnections(Net, TolM = 35) {
  const Ends = [];
  for (const P of Object.values(Net.paths)) {
    Ends.push({ pathId: P.id, end: 'start', pt: P.points[0] });
    if (!P.loop) Ends.push({ pathId: P.id, end: 'finish', pt: P.points[P.points.length - 1] });
  }
  const Conns = [];
  for (let i = 0; i < Ends.length; i++) for (let j = i + 1; j < Ends.length; j++) {
    if (Ends[i].pathId === Ends[j].pathId) continue;
    const d = Math.hypot(Ends[i].pt[0] - Ends[j].pt[0], Ends[i].pt[1] - Ends[j].pt[1]);
    if (d <= TolM) Conns.push({
      a: { pathId: Ends[i].pathId, end: Ends[i].end },
      b: { pathId: Ends[j].pathId, end: Ends[j].end },
      at: [round2((Ends[i].pt[0] + Ends[j].pt[0]) / 2), round2((Ends[i].pt[1] + Ends[j].pt[1]) / 2)],
      gapM: round2(d),
    });
  }
  Net.connections = Conns;
  return Conns;
}

/** Who travels where: animals prefer trails, vehicles prefer roads/tunnels. */
export function agentRoutes(Net) {
  const Routes = [];
  for (const P of Object.values(Net.paths)) {
    Routes.push({
      agent: 'vehicle', pathId: P.id, kind: P.kind,
      speedMps: P.vehicleSpeedMps, lateralOffsetM: P.kind === 'trail' ? 0 : 1.2,
      throughTunnel: P.tunnelId || null,
    });
    if (P.kind === 'trail' || P.kind === 'tunnel-road' || P.kind === 'road') {
      Routes.push({
        agent: 'animal', pathId: P.id, kind: P.kind,
        speedMps: P.animalSpeedMps, lateralOffsetM: 0.9,
        throughTunnel: P.tunnelId || null,
      });
    }
  }
  return Routes;
}

/** Nearest path to a world point: { pathId, kind, distM, widthM, grip, onPath } */
export function nearestPath(Net, X, Z) {
  let Best = null;
  for (const P of Object.values(Net.paths)) {
    for (let i = 1; i < P.points.length; i++) {
      const [ax, az] = P.points[i - 1], [bx, bz] = P.points[i];
      const dx = bx - ax, dz = bz - az, L2 = dx * dx + dz * dz;
      const t = L2 ? Clamp3(((X - ax) * dx + (Z - az) * dz) / L2, 0, 1) : 0;
      const px = ax + dx * t, pz = az + dz * t;
      const d = Math.hypot(X - px, Z - pz);
      if (!Best || d < Best.distM) Best = { pathId: P.id, kind: P.kind, distM: round2(d), widthM: P.widthM, grip: P.grip, surface: P.surface, onPath: d <= P.widthM / 2 };
    }
  }
  return Best;
}

export function summarizePathNetwork(Net) {
  const Paths = Object.values(Net.paths || {});
  const Tunnels = Object.values(Net.tunnels || {});
  return {
    pathCount: Paths.length,
    tunnelCount: Tunnels.length,
    totalLengthM: round2(Paths.reduce((s, p) => s + p.lengthM, 0)),
    roadLengthM: round2(Paths.filter(p => p.kind !== 'trail').reduce((s, p) => s + p.lengthM, 0)),
    trailLengthM: round2(Paths.filter(p => p.kind === 'trail').reduce((s, p) => s + p.lengthM, 0)),
    allGradesOk: Paths.every(p => p.gradeOk),
    maxGrade: Paths.length ? Math.max(...Paths.map(p => p.maxGrade)) : 0,
    connections: (Net.connections || []).length,
    paths: Paths.map(p => ({ id: p.id, name: p.name, kind: p.kind, lengthM: p.lengthM, maxGrade: p.maxGrade, tunnelId: p.tunnelId })),
    tunnels: Tunnels.map(t => ({ id: t.id, name: t.name, pathId: t.pathId, clearanceM: t.clearanceM, ok: t.clearanceOkForVehicles })),
  };
}

export function serializePathNetwork(Net) {
  findConnections(Net);
  return JSON.stringify(Net, null, 2);
}

export function parsePathNetwork(JSONText) {
  const Net = JSON.parse(JSONText);
  if (Net.version !== PATH_NETWORK_VERSION) throw new Error(`Expected ${PATH_NETWORK_VERSION}, got ${Net.version}`);
  for (const P of Object.values(Net.paths || {})) {
    if (!PATH_KINDS[P.kind] && P.kind !== 'tunnel-road') throw new Error(`Path ${P.id} has unknown kind ${P.kind}`);
    if (!Array.isArray(P.points) || P.points.length < 2) throw new Error(`Path ${P.id} has no centreline`);
  }
  return Net;
}
