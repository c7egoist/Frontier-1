/*==========================================================================================================================================
                                                          PATHNETWORK.JS — Rock Studio 3.0
==========================================================================================================================================*/
// Metadata only — NO terrain generation. This module reads the workspace's
// own native spline layers (grade splines for roads/trails, tunnel splines
// for bores) and describes who may travel them:
//
//   • `road`        — grade spline vehicles drive (animals may cross)
//   • `trail`       — narrow grade spline herds walk (slow vehicles allowed)
//   • `tunnel-road` — grade spline passing through a volumetric tunnel bore
//
// The terrain itself is always built by the native tools (TerrainLayerStack
// grade cut-&-fill + the tunnel SDF bore); this file only measures length /
// grade from the spline knots, pairs tunnels to their road, and exports a
// `frontier-pathnetwork@1` JSON a game can load verbatim.

const ClampN = (V, Lo, Hi) => (V < Lo ? Lo : V > Hi ? Hi : V);
const Round2 = (V) => Math.round(V * 100) / 100;

export const PATH_KINDS = {
  road:          { label: 'Road (vehicles + animals)', designWidthM: 9.0, grip: 8.5, vehicleSpeedMps: 16, animalSpeedMps: 1.4, clearanceMinM: 4.2 },
  trail:         { label: 'Animal trail (herds + foot)', designWidthM: 3.2, grip: 6.0, vehicleSpeedMps: 6, animalSpeedMps: 1.35, clearanceMinM: 2.3 },
  'tunnel-road': { label: 'Tunnel road (vehicles + animals)', designWidthM: 8.0, grip: 9.5, vehicleSpeedMps: 12, animalSpeedMps: 1.3, clearanceMinM: 4.2 },
};

export const PATH_NETWORK_VERSION = 'frontier-pathnetwork@1';

/**
 * Clear height inside the workspace's native tunnel bore
 * (TerrainLayerStack.TunnelSegSdf3D): flat floor at centreY − 0.38·archH,
 * crown at centreY + archH ⇒ centreline clearance = 1.38 × archH.
 */
export function tunnelClearanceM(ArchHeightM) {
  return 1.38 * Math.max(0.5, ArchHeightM || 0);
}

export function createPathNetwork() {
  return { version: PATH_NETWORK_VERSION, name: 'Path Network', paths: {}, tunnels: {}, connections: [] };
}

function statsFor(Points) {
  let Len = 0, MaxGrade = 0, Gain = 0;
  for (let i = 1; i < Points.length; i++) {
    const d = Math.hypot(Points[i][0] - Points[i - 1][0], Points[i][1] - Points[i - 1][1]);
    Len += d;
    const dy = (Points[i][2] || 0) - (Points[i - 1][2] || 0);
    if (d > 0.01) MaxGrade = Math.max(MaxGrade, Math.abs(dy) / d);
    if (dy > 0) Gain += dy;
  }
  return { lengthM: Round2(Len), maxGrade: Round2(MaxGrade), elevationGainM: Round2(Gain) };
}

export function addPath(Net, Def) {
  const Kind = PATH_KINDS[Def.kind] ? Def.kind : 'trail';
  const Spec = PATH_KINDS[Kind];
  const Pts = (Def.points || []).map(p => [Number(p[0]) || 0, Number(p[1]) || 0, Number.isFinite(p[2]) ? Number(p[2]) : 0]);
  if (Pts.length < 2) throw new Error(`Path ${Def.id || '(unnamed)'} needs ≥ 2 points`);
  const Stats = statsFor(Pts);
  const Path = {
    id: Def.id || `path-${Object.keys(Net.paths).length + 1}`,
    name: Def.name || Kind,
    kind: Kind,
    surface: Def.surface || (Kind === 'tunnel-road' ? 'paved-tunnel' : Kind === 'road' ? 'dirt-road' : 'animal-trail'),
    widthM: Def.widthM ?? Spec.designWidthM,
    grip: Def.grip ?? Spec.grip,
    loop: !!Def.loop,
    tunnelId: Def.tunnelId || null,
    points: Pts.map(p => [Round2(p[0]), Round2(p[1]), Round2(p[2])]),
    ...Stats,
    vehicleSpeedMps: Spec.vehicleSpeedMps,
    animalSpeedMps: Spec.animalSpeedMps,
  };
  Net.paths[Path.id] = Path;
  return Path;
}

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
    halfWidthM: Round2(HalfW),
    archHeightM: Round2(ArchH),
    clearanceM: Round2(Clearance),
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

/** Connect paths whose endpoints land within `TolM` of each other. */
export function findConnections(Net, TolM = 60) {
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
      at: [Round2((Ends[i].pt[0] + Ends[j].pt[0]) / 2), Round2((Ends[i].pt[1] + Ends[j].pt[1]) / 2)],
      gapM: Round2(d),
    });
  }
  Net.connections = Conns;
  return Conns;
}

/** Who travels where: animals prefer trails, vehicles roads/tunnel-roads. */
export function agentRoutes(Net) {
  const Routes = [];
  for (const P of Object.values(Net.paths)) {
    Routes.push({ agent: 'vehicle', pathId: P.id, kind: P.kind, speedMps: P.vehicleSpeedMps, lateralOffsetM: P.kind === 'trail' ? 0 : 1.2, throughTunnel: P.tunnelId || null });
    Routes.push({ agent: 'animal', pathId: P.id, kind: P.kind, speedMps: P.animalSpeedMps, lateralOffsetM: 0.9, throughTunnel: P.tunnelId || null });
  }
  return Routes;
}

/** Nearest path to a world point (raw segment distance). */
export function nearestPath(Net, X, Z) {
  let Best = null;
  for (const P of Object.values(Net.paths)) {
    for (let i = 1; i < P.points.length; i++) {
      const [ax, az] = P.points[i - 1], [bx, bz] = P.points[i];
      const dx = bx - ax, dz = bz - az, L2 = dx * dx + dz * dz;
      const tt = L2 ? ClampN(((X - ax) * dx + (Z - az) * dz) / L2, 0, 1) : 0;
      const d = Math.hypot(X - (ax + dx * tt), Z - (az + dz * tt));
      if (!Best || d < Best.distM) Best = { pathId: P.id, kind: P.kind, distM: Round2(d), widthM: P.widthM, grip: P.grip, surface: P.surface, onPath: d <= P.widthM / 2 };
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
    totalLengthM:Round2(Paths.reduce((s, p) => s + p.lengthM, 0)),
    roadLengthM:Round2(Paths.filter(p => p.kind !== 'trail').reduce((s, p) => s + p.lengthM, 0)),
    trailLengthM:Round2(Paths.filter(p => p.kind === 'trail').reduce((s, p) => s + p.lengthM, 0)),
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
    if (!PATH_KINDS[P.kind]) throw new Error(`Path ${P.id} has unknown kind ${P.kind}`);
    if (!Array.isArray(P.points) || P.points.length < 2) throw new Error(`Path ${P.id} has no centreline`);
  }
  return Net;
}

/**
 * Build the network from a region's NATIVE layer stack:
 *  - every `grade` spline with a pathKind (road/trail/tunnel-road) → path
 *  - every `tunnel` spline → bore paired to the nearest tunnel-road path
 * Hand-drawn editor paths export exactly like preset paths.
 */
export function buildPathNetworkFromLayers(Stack, RegionName = '') {
  const Net = createPathNetwork();
  if (RegionName) Net.name = RegionName;
  const IsPathSpline = (L) => L && L.enabled !== false && L.type === 'spline'
    && (L.splineMode === 'grade' || L.splineMode === 'path')
    && Array.isArray(L.points) && L.points.length >= 2;
  for (const L of (Stack || []).filter(IsPathSpline)) {
    const Kind = PATH_KINDS[L.pathKind] ? L.pathKind : 'road';
    try { addPath(Net, { id: L.id, name: L.name, kind: Kind, points: L.points, widthM: PATH_KINDS[Kind].designWidthM }); }
    catch (e) { /* skip degenerate paths */ }
  }
  const Tunnels = (Stack || []).filter(L => L && L.enabled !== false && L.type === 'spline' && L.splineMode === 'tunnel' && Array.isArray(L.points) && L.points.length >= 2);
  for (const L of Tunnels) {
    const HalfW = Math.max(5, (Number(L.width) || 34) * 0.5);
    const ArchH = Math.max(4, Number(L.amount) || 10);
    const Mid = L.points[Math.floor(L.points.length / 2)];
    let Best = null, BestD = 1e18;
    for (const P of Object.values(Net.paths)) {
      const pm = P.points[Math.floor(P.points.length / 2)];
      const d = Math.hypot(pm[0] - Mid[0], pm[1] - Mid[1]);
      if (d < BestD) { BestD = d; Best = P; }
    }
    if (Best) {
      try { addTunnel(Net, { id: L.tunnelId || `tunnel-${L.id}`, name: L.name, pathId: Best.id, halfWidthM: HalfW, archHeightM: ArchH }); }
      catch (e) { /* noop */ }
    }
  }
  findConnections(Net);
  return Net;
}
