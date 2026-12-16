// Utah Cliffs — level design verification.
//   mkdir -p node_modules/three && cp vendor/three.module.min.js node_modules/three/
//   printf '{ "name":"three", "version":"0.160.0", "type":"module", "main":"three.module.min.js", "exports":{".":"./three.module.min.js"} }' > node_modules/three/package.json
//   node tests/logic.test.mjs
import {
  MESAS, ROUTES, BRIDGE, GRAND_ARCH, CHECKPOINTS, TUNNELS, FORMATIONS,
  surfaceHeight, surfaceAt, deckHeightAt, roadAt, mesaHeight,
  canyonAt, tunnelAt, tunnelClearanceM, serpentTunnelRuns,
} from '../src/Terrain.js';

let fail = 0;
const check = (ok, msg) => { console.log(ok ? 'OK  ' : 'BAD ', msg); if (!ok) fail++; };
const route = (id) => ROUTES.find((r) => r.id === id);
const near = (a, b, tol = 1.5) => Math.hypot(a[0] - b[0], a[1] - b[1]) <= tol;
const sampleLine = (pts, step = 2) => {
  const out = [];
  for (let i = 1; i < pts.length; i++) {
    const [ax, az] = pts[i - 1], [bx, bz] = pts[i];
    const n = Math.max(1, Math.ceil(Math.hypot(bx - ax, bz - az) / step));
    for (let s = 0; s < n; s++) out.push([ax + (bx - ax) * (s / n), az + (bz - az) * (s / n)]);
  }
  out.push(pts[pts.length - 1].slice(0, 2));
  return out;
};

// ── Topology: the design claims ──────────────────────────────────────────────
const J = [195, -95];
check(near(route('east-neck').pts.at(-1), J) && near(route('y-upper').pts[0], J) && near(route('y-lower').pts[0], J),
  'Y-JUNCTION: east-neck splits into y-upper + y-lower at Arch Mesa summit');
const HUB = [-10, -5];
check(['north-neck', 'west-neck', 'east-neck'].every((id) => route(id).pts.some((p) => near(p, HUB))),
  'TRIDENT HUB: all three neck cliffs meet at one connector');
for (const [neck, mesaId] of [['north-neck', 'serpent'], ['west-neck', 'sunrise'], ['east-neck', 'arch']]) {
  const m = MESAS.find((q) => q.id === mesaId);
  check(route(neck).pts.some((p) => Math.hypot(p[0] - m.x, p[1] - m.z) < 4), `${neck} connects hub to ${m.name}`);
}
check(['north-neck', 'west-neck', 'east-neck'].every((id) => route(id).width <= 6),
  'neck cliffs are NARROW (<= 6 m wide)');

// ── Mesas are real, tall, drivable plateaus ──────────────────────────────────
for (const m of MESAS.filter((q) => !q.deco)) {
  const h = surfaceHeight(m.x, m.z);
  check(h > m.h * 0.82 && h < m.h + 3.5, `${m.name} plateau at ${h.toFixed(1)} m (design ${m.h} m)`);
}
check(surfaceHeight(-150, 80) < 5, 'canyon floor stays low between cliffs');

// ── Every route is drivable: continuous, sane grades on the centreline ──────
for (const r of ROUTES) {
  const pts = sampleLine(r.pts.map(([x, z]) => [x, z]));
  let maxGrade = 0, onRoad = 0;
  for (let i = 0; i < pts.length; i++) {
    const [x, z] = pts[i];
    const road = roadAt(x, z);
    if (road && road.d <= road.w / 2 + 0.5) onRoad++;
    if (i) {
      const [px, pz] = pts[i - 1];
      const dh = Math.abs(surfaceHeight(x, z) - surfaceHeight(px, pz));
      maxGrade = Math.max(maxGrade, dh / Math.max(0.5, Math.hypot(x - px, z - pz)));
    }
  }
  check(onRoad / pts.length > 0.97, `${r.name}: centreline stays on its ribbon (${Math.round(100 * onRoad / pts.length)}%)`);
  check(maxGrade < 0.62, `${r.name}: max grade ${(maxGrade * 100).toFixed(0)}% is drivable`);
}

// ── The bridge: drive OVER it and UNDER it ───────────────────────────────────
const mx = (BRIDGE.ax + BRIDGE.bx) / 2, mz = (BRIDGE.az + BRIDGE.bz) / 2;
const deckH = deckHeightAt(mx, mz);
check(deckH > 30, `bridge deck at ${deckH.toFixed(1)} m`);
const underH = surfaceHeight(mx, mz);
check(underH < 12, `lower Y branch passes underneath at ${underH.toFixed(1)} m (clearance ${(deckH - underH).toFixed(1)} m)`);
check(Math.abs(surfaceAt(mx, mz, deckH) - deckH) < 0.01, 'surfaceAt picks the DECK when you are up high');
check(Math.abs(surfaceAt(mx, mz, underH) - underH) < 0.01, 'surfaceAt picks the LOWER ROAD when you are down low');
// Upper route continuity across the deck (approach -> deck -> perch top).
{
  const pts = [...sampleLine(route('y-upper').pts.map(([x, z]) => [x, z])),
    ...sampleLine([[BRIDGE.ax, BRIDGE.az], [BRIDGE.bx, BRIDGE.bz]]),
    ...sampleLine(route('perch-top').pts.map(([x, z]) => [x, z]))];
  let y = 30, maxStep = 0;
  for (const [x, z] of pts) {
    const g = surfaceAt(x, z, y);
    maxStep = Math.max(maxStep, Math.abs(g - y));
    y = g;
  }
  check(maxStep < 1.6, `upper branch + deck + perch is one continuous drive (max step ${maxStep.toFixed(2)} m)`);
}

// ── Grand Arch spans the home-run road ───────────────────────────────────────
{
  const road = roadAt(GRAND_ARCH.x, GRAND_ARCH.z);
  check(road && road.d < road.w / 2, 'Grand Arch stands astride the home-run road (you drive under it)');
}

// ── Checkpoints sit on drivable ground ───────────────────────────────────────
for (const cp of CHECKPOINTS) {
  const road = roadAt(cp.x, cp.z);
  check(road && road.d < cp.r, `checkpoint "${cp.name}" is reachable on a road`);
}

// ── Spawn ────────────────────────────────────────────────────────────────────
{
  const road = roadAt(-265, 265);
  check(road && road.d < road.w / 2, 'spawn is on the Canyon Approach road');
}

// ── Studio 3.0: realistic canyon (terraced walls, talus, wash floor) ────────
{
  const floorPt = [-60, 360];            // on the main canyon centreline
  const rimPt = [-60, 360 - 115];        // u≈1.2 — on the raised rim bench
  const floorH = surfaceHeight(...floorPt);
  const rimH = surfaceHeight(...rimPt);
  check(rimH - floorH > 7, `realistic canyon: rim bench ${rimH.toFixed(1)} m stands ${(rimH - floorH).toFixed(1)} m above the wash floor ${floorH.toFixed(1)} m`);
  check(canyonAt(...floorPt).inChannel, 'canyon centreline reads as wash channel');
  check(canyonAt(...rimPt).depthBelowRim < 0.5, 'rim point is at rim level (offset ≈ 0)');
  // Terraced wall: mid-wall height sits between floor and rim (ledges, not a ramp spike).
  const midH = surfaceHeight(-60, 360 - 62);
  check(midH > floorH + 1.5 && midH < rimH - 2, `terraced wall mid-height ${midH.toFixed(1)} m between floor and rim`);
  check(canyonAt(30, 240).inChannel, 'slot tributary channel climbs the Serpent flank');
}

// ── Studio 3.0: paths — roads vehicles drive, trails animals walk ───────────
{
  const trails = ROUTES.filter((r) => r.kind === 'trail');
  check(trails.length >= 3, `animal trail network present (${trails.length} trails)`);
  check(trails.every((r) => r.width <= 4), 'trails are narrow animal tread (≤ 4 m)');
  const tunRoad = ROUTES.find((r) => r.kind === 'tunnel-road');
  check(!!tunRoad, 'tunnel-road path exists for vehicles + animals');
  const floorTrail = trails.find((r) => r.id === 'canyon-floor-trail');
  const can = canyonAt(floorTrail.pts[2][0], floorTrail.pts[2][1]);
  check(can.inChannel || can.u < 1, 'canyon floor trail follows the wash');
  check(roadAt(-60, 345).kind === 'trail', 'path sampler reports trail kind/grip at the wash');
  check(roadAt(-30, 224).kind === 'tunnel-road', 'path sampler reports tunnel-road at the bore');
}

// ── Studio 3.0: tunnels — bore through the mesa + arch tunnel on approach ───
{
  for (const tun of TUNNELS) {
    check(tunnelClearanceM(tun) > 4.2, `${tun.name}: clearance ${tunnelClearanceM(tun).toFixed(1)} m fits vehicles`);
  }
  const runs = serpentTunnelRuns();
  check(runs.length >= 1 && runs[0].pts.length >= 3, 'Serpent Tunnel has a buried bore run inside the mesa');
  // Mid-bore point: mesa covers the road by >5 m, sampler says "inside the bore".
  const mid = runs[0].pts[Math.floor(runs[0].pts.length / 2)];
  check(mesaHeight(mid[0], mid[1]) - surfaceHeight(mid[0], mid[1]) > 4,
    `bore mid-point buried ${ (mesaHeight(mid[0], mid[1]) - surfaceHeight(mid[0], mid[1])).toFixed(1)} m under Serpent Mesa`);
  check(tunnelAt(mid[0], mid[1])?.id === 'serpent-tunnel', 'tunnelAt identifies the Serpent bore interior');
  check(tunnelAt(-183, 251)?.id === 'approach-tunnel', 'tunnelAt identifies the Canyon Mouth arch tunnel');
  // Drive the tunnel road end-to-end: continuous surface, no step > 1.6 m.
  const pts = sampleLine(route('serpent-tunnel').pts.map(([x, z]) => [x, z]));
  let y = surfaceHeight(pts[0][0], pts[0][1]), maxStep = 0;
  for (const [x, z] of pts) { const g = surfaceHeight(x, z); maxStep = Math.max(maxStep, Math.abs(g - y)); y = g; }
  check(maxStep < 1.6, `tunnel road is one continuous drive through the mesa (max step ${maxStep.toFixed(2)} m)`);
}

// ── Studio 3.0: rock formations stand clear of every path ───────────────────
for (const F of FORMATIONS) {
  const road = roadAt(F.x, F.z);
  check(!road || road.d > road.w / 2 + 2, `formation ${F.type} at (${F.x},${F.z}) is off the paths`);
}

console.log(fail ? `\n${fail} FAILURES` : '\nALL PASSED');
process.exit(fail ? 1 : 0);
