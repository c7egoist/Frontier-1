// Terrain.js — "Utah Cliffs" level: level design data + low-poly modelling.
//
// DESIGN (see README.md for the full design doc):
//   Three drivable red-rock mesas joined by NARROW neck cliffs to a central
//   Trident Hub (the narrow 3-cliff connector). At Arch Mesa the cliff road
//   splits at a Y-JUNCTION: the UPPER branch crosses a rock bridge deck OVER
//   the LOWER branch, which dives underneath it, switchbacks to the canyon
//   floor and drives UNDER the Grand Arch on the way home.
//
// LOW-POLY MODELLING METHOD:
//   Studio 3.0 additions (same systems as the Terrain Editor's Rock Studio
//   3.0 tab): a REALISTIC CANYON (terraced strata walls + talus + wash floor
//   carved across the southern bench, with a slot tributary), ROCK
//   FORMATIONS (fin wall, balanced rock, mushroom, spires, slot walls),
//   shared PATHS (roads vehicles drive + narrow trails bison herds walk),
//   and TUNNELS — the Serpent Tunnel bores through Serpent Mesa itself and
//   the Canyon Mouth arch tunnel carries the approach road through a rock
//   fin. Tunnel floors are the road ribbons underneath real rock roofs.
//
//   One analytic heightfield H(x,z) = max(canyon floor + mesa plateaus,
//   road ribbons). The terrain mesh is a displaced, XZ-jittered grid with
//   flat shading and height/slope/road vertex colours (strata bands), so the
//   visible surface IS the drivable surface. The bridge deck is the single
//   exception: a separate flat-shaded rock deck with its own sampler, and the
//   vehicle picks the surface nearest its current height (drive over OR
//   under). Arches are extruded low-poly profiles; hoodoos are stacked
//   cylinders; boulders are detail-0 icosahedra. Everything flat-shaded.

import * as THREE from 'three';

// ── Seeded RNG (deterministic level) ─────────────────────────────────────────
export function makeRng(seed = 1337) {
  let a = seed >>> 0;
  return () => {
    a |= 0; a = (a + 0x6D2B79F5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}
const clamp = (v, a, b) => Math.max(a, Math.min(b, v));
const sstep = (t) => { t = clamp(t, 0, 1); return t * t * (3 - 2 * t); };
const lerp = (a, b, t) => a + (b - a) * t;

// ── Mesas (drivable cliff plateaus) ──────────────────────────────────────────
// h = plateau height [m]. rx/rz = ellipse radii. The cliff profile lives in
// mesaHeight(): plateau inside r<0.72, terraced cliff falloff to r=1.05.
export const MESAS = [
  { id: 'serpent', name: 'Serpent Mesa',  x: 30,   z: 215,  rx: 105, rz: 80, h: 17 },
  { id: 'hub',     name: 'Trident Hub',   x: -10,  z: -5,   rx: 46,  rz: 42, h: 24 },
  { id: 'sunrise', name: 'Sunrise Mesa',  x: -205, z: -150, rx: 100, rz: 78, h: 23 },
  { id: 'arch',    name: 'Arch Mesa',     x: 195,  z: -95,  rx: 92,  rz: 74, h: 30 },
  { id: 'perch',   name: 'Eagle Perch',   x: 335,  z: -235, rx: 55,  rz: 46, h: 37 },
  // Decorative (no roads — pure skyline):
  { id: 'deco1', name: 'The Watcher',  x: -335, z: 30,   rx: 70, rz: 55, h: 30, deco: true },
  { id: 'deco2', name: 'Twin Sentinels', x: 110, z: -310, rx: 85, rz: 60, h: 35, deco: true },
  { id: 'deco3', name: 'Far Butte',    x: 345,  z: 130,  rx: 75, rz: 60, h: 21, deco: true },
];

// ── Road network ─────────────────────────────────────────────────────────────
// Each route: polyline of [x, z, height] with a drivable width. Necks are
// deliberately narrow (5.5–6 m) with steep skirts; mesa/floor roads wider.
// Node heights match the mesa plateaus so cliff-top roads sit ON the cliffs.
export const ROUTES = [
  { id: 'approach', name: 'Canyon Approach', width: 10, pts: [[-265, 265, 2], [-180, 250, 2], [-95, 235, 3]] },
  { id: 'serpent-climb', name: 'Serpent Climb', width: 8, pts: [[-95, 235, 3], [-40, 200, 6], [-80, 172, 9], [-18, 158, 12], [22, 186, 15], [30, 215, 17]] },
  { id: 'north-neck', name: 'North Neck', width: 5.5, pts: [[30, 215, 17], [20, 150, 19], [5, 85, 21], [-5, 30, 23], [-10, -5, 24]] },
  { id: 'west-neck', name: 'West Neck', width: 5.5, pts: [[-10, -5, 24], [-80, -45, 23], [-140, -95, 23], [-205, -150, 23]] },
  { id: 'east-neck', name: 'East Neck', width: 6, pts: [[-10, -5, 24], [60, -30, 26], [125, -60, 28], [195, -95, 30]] },
  // Y-JUNCTION at Arch Mesa summit (195,-95): upper branch…
  { id: 'y-upper', name: 'Y-Upper · Bridge Run', width: 8, pts: [[195, -95, 30], [240, -125, 32], [262, -148, 33]] },
  { id: 'perch-top', name: 'Perch Top', width: 8, pts: [[322, -205, 36], [335, -235, 37]] },
  { id: 'perch-descent', name: 'Perch Descent', width: 8, pts: [[335, -235, 37], [375, -185, 28], [335, -140, 20], [380, -95, 12], [340, -45, 5], [300, -10, 3]] },
  // …lower branch: dives UNDER the bridge deck, switchbacks to the floor.
  { id: 'y-lower', name: 'Y-Lower · Underpass', width: 8, pts: [[195, -95, 30], [158, -128, 22], [205, -165, 14], [252, -186, 8], [298, -152, 4], [330, -90, 3], [312, -40, 3], [300, -10, 3]] },
  { id: 'home-run', name: 'Grand Arch Home Run', width: 10, pts: [[300, -10, 3], [200, 60, 2], [92, 108, 2], [-30, 170, 2], [-140, 215, 2], [-265, 265, 2]] },
  // ── Studio 3.0: tunnel road (the shortcut THROUGH Serpent Mesa) ──
  { id: 'serpent-tunnel', name: 'Serpent Tunnel Road', kind: 'tunnel-road', width: 8, pts: [[-95, 235, 3], [-55, 228, 6], [-15, 222, 10], [10, 218, 14], [30, 215, 17]] },
  // ── Studio 3.0: animal trails (narrow, gentle — herds walk these; vehicles may too) ──
  { id: 'canyon-floor-trail', name: 'Canyon Floor Trail', kind: 'trail', width: 3.2, pts: [[-400, 360, 1], [-220, 325, 1], [-60, 345, 1], [160, 310, 1], [400, 280, 1]] },
  { id: 'canyon-rim-trail', name: 'Canyon Rim Trail', kind: 'trail', width: 3.2, pts: [[-380, 300, 10], [-200, 268, 10], [0, 282, 10], [180, 248, 10], [360, 298, 10]] },
  { id: 'serpent-summit-trail', name: 'Serpent Summit Trail', kind: 'trail', width: 3.2, pts: [[38, 208, 17], [28, 150, 19], [14, 80, 21], [2, 20, 23], [-10, -5, 24]] },
];

// ── Studio 3.0: realistic canyon (terraced strata walls, talus, wash) ───────
// Main canyon meanders across the southern bench; a slot tributary climbs
// the Serpent Mesa flank. Rim bench is RAISED first, then the terraced
// channel is carved below it — a real incised canyon, not a painted stripe.
export const CANYON = {
  pts: [[-440, 385], [-260, 335], [-60, 360], [160, 320], [330, 285], [450, 330]],
  halfW: 95, rimH: 12, depth: 13.5, floorHalfFrac: 0.18, strataSteps: 5,
};
export const TRIBUTARY = {
  pts: [[-60, 360], [-22, 298], [28, 238], [52, 182]],
  halfW: 36, rimH: 6, depth: 11, floorHalfFrac: 0.10, strataSteps: 6,
};

function distToPolyline(x, z, pts) {
  let best = Infinity;
  for (let i = 1; i < pts.length; i++) {
    const [ax, az] = pts[i - 1], [bx, bz] = pts[i];
    const dx = bx - ax, dz = bz - az, L2 = dx * dx + dz * dz;
    const tt = L2 ? clamp(((x - ax) * dx + (z - az) * dz) / L2, 0, 1) : 0;
    best = Math.min(best, Math.hypot(x - (ax + dx * tt), z - (az + dz * tt)));
  }
  return best;
}

// Terraced wall offset ≤ 0 (rim 0 → floor −depth): flat wash, talus apron,
// then quantised cliff/bench strata ledges — the CanyonProfile algorithm.
function canyonWallOffset(d, spec) {
  const u = d / spec.halfW;
  if (u >= 1.18) return 0;
  const floorU = spec.floorHalfFrac;
  if (u <= floorU) return -spec.depth;
  const talusTopU = floorU + 0.15;
  if (u <= talusTopU) {
    const tt = (u - floorU) / (talusTopU - floorU);
    return -spec.depth + Math.pow(tt, 1.65) * 0.16 * spec.depth;
  }
  const tt = clamp((u - talusTopU) / (1 - talusTopU), 0, 1);
  const steps = spec.strataSteps;
  const q = Math.floor(tt * steps) / steps;
  const terr = tt * 0.35 + q * 0.65 + (tt - q) * 0.10;
  let off = -spec.depth + 0.16 * spec.depth + terr * spec.depth * 0.84;
  if (u > 1) off *= 1 - sstep((u - 1) / 0.18);
  return Math.max(-spec.depth, Math.min(0, off));
}

function applyCanyon(x, z, ground, spec) {
  const d = distToPolyline(x, z, spec.pts);
  const u = d / spec.halfW;
  if (u >= 1.7) return ground;
  const benchT = sstep(clamp((1.7 - u) / 0.7, 0, 1));       // raised rim bench
  const off = canyonWallOffset(d, spec);                    // ≤0 channel
  return Math.max(0.35, ground + spec.rimH * benchT + off);
}

// Nearest-canyon info for zone naming / colouring / tests.
export function canyonAt(x, z) {
  const dMain = distToPolyline(x, z, CANYON.pts);
  const dTrib = distToPolyline(x, z, TRIBUTARY.pts);
  const d = Math.min(dMain, dTrib);
  const spec = dMain <= dTrib ? CANYON : TRIBUTARY;
  const u = d / spec.halfW;
  return { dist: d, u, depthBelowRim: -canyonWallOffset(d, spec), inChannel: u < 0.55, spec: dMain <= dTrib ? 'main' : 'tributary' };
}

// The bridge deck: the ONE surface above the heightfield (upper Y branch
// crosses OVER the lower branch here). Lower road at the crossing is ~6 m,
// deck is ~34 m — a true overpass with rock pillars + arch beneath.
export const BRIDGE = { ax: 262, az: -148, bx: 322, bz: -205, ha: 33, hb: 36, width: 7.5 };

export const GRAND_ARCH = { x: 92, z: 108, rotY: 1.12, w: 34, h: 17, depth: 9 };

// Rally loop checkpoints (in driving order).
export const CHECKPOINTS = [
  { name: 'Start · Canyon Mouth', x: -265, z: 265, r: 18 },
  { name: 'Serpent Mesa Summit', x: 30, z: 215, r: 20 },
  { name: 'Trident Hub', x: -10, z: -5, r: 18 },
  { name: 'Sunrise Mesa · West Neck crossed', x: -205, z: -150, r: 20 },
  { name: 'Trident Hub · return over the neck', x: -10, z: -5, r: 18 },
  { name: 'Arch Mesa · THE Y-JUNCTION (take the UPPER branch)', x: 195, z: -95, r: 20 },
  { name: 'Eagle Perch · over the bridge', x: 335, z: -235, r: 22 },
  { name: 'Canyon Floor · descent complete', x: 300, z: -10, r: 20 },
  { name: 'Under the Grand Arch', x: 92, z: 108, r: 18 },
  { name: 'FINISH · Canyon Mouth', x: -265, z: 265, r: 22 },
];

// ── Road sub-segments + spatial hash (fast distance queries) ────────────────
const SUBS = [];
const CELL = 24;
const grid = new Map();
const gkey = (gx, gz) => gx * 4096 + gz;
function buildRoadIndex() {
  for (const route of ROUTES) {
    for (let i = 1; i < route.pts.length; i++) {
      const [ax, az, ha] = route.pts[i - 1], [bx, bz, hb] = route.pts[i];
      const len = Math.hypot(bx - ax, bz - az);
      const n = Math.max(1, Math.ceil(len / 7));
      for (let s = 0; s < n; s++) {
        const t0 = s / n, t1 = (s + 1) / n;
        const kind = route.kind || 'road';
        const sub = {
          ax: lerp(ax, bx, t0), az: lerp(az, bz, t0), bx: lerp(ax, bx, t1), bz: lerp(az, bz, t1),
          ha: lerp(ha, hb, t0), hb: lerp(ha, hb, t1), w: route.width, route: route.id,
          kind, surface: route.surface || (kind === 'trail' ? 'animal-trail' : kind === 'tunnel-road' ? 'paved-tunnel' : 'dirt-road'),
          grip: route.grip ?? (kind === 'trail' ? 6.0 : kind === 'tunnel-road' ? 9.5 : 8.5),
        };
        SUBS.push(sub);
        const minGx = Math.floor((Math.min(sub.ax, sub.bx) - 14) / CELL), maxGx = Math.floor((Math.max(sub.ax, sub.bx) + 14) / CELL);
        const minGz = Math.floor((Math.min(sub.az, sub.bz) - 14) / CELL), maxGz = Math.floor((Math.max(sub.az, sub.bz) + 14) / CELL);
        for (let gx = minGx; gx <= maxGx; gx++) for (let gz = minGz; gz <= maxGz; gz++) {
          const k = gkey(gx, gz);
          if (!grid.has(k)) grid.set(k, []);
          grid.get(k).push(sub);
        }
      }
    }
  }
}
buildRoadIndex();

function distToSub(x, z, s) {
  const dx = s.bx - s.ax, dz = s.bz - s.az;
  const L2 = dx * dx + dz * dz;
  let t = L2 ? ((x - s.ax) * dx + (z - s.az) * dz) / L2 : 0;
  t = clamp(t, 0, 1);
  const px = s.ax + dx * t, pz = s.az + dz * t;
  return { d: Math.hypot(x - px, z - pz), h: lerp(s.ha, s.hb, t), route: s.route, w: s.w, kind: s.kind, surface: s.surface, grip: s.grip };
}

// Nearest road ribbon: { d, h (centreline height), w, route } or null.
export function roadAt(x, z) {
  const bucket = grid.get(gkey(Math.floor(x / CELL), Math.floor(z / CELL)));
  if (!bucket) return null;
  let best = null;
  for (const s of bucket) {
    const r = distToSub(x, z, s);
    if (!best || r.d < best.d) best = r;
  }
  return best;
}

// ── Heightfield ──────────────────────────────────────────────────────────────
export function mesaHeight(x, z) {
  let h = 0;
  for (const m of MESAS) {
    const dx = (x - m.x) / m.rx, dz = (z - m.z) / m.rz;
    const r = Math.sqrt(dx * dx + dz * dz);
    if (r >= 1.12) continue;
    // Terraced cliff profile: smooth falloff, then quantise into ledges.
    let t = sstep((1.08 - r) / (1.08 - 0.70));
    const ledges = Math.floor(t * 6) / 6;
    t = t * 0.68 + ledges * 0.32;
    // Gentle plateau undulation so cliff tops aren't billiard tables.
    const top = 1 + 0.012 * Math.sin(x * 0.045 + m.x) * Math.cos(z * 0.05 + m.z);
    h = Math.max(h, m.h * t * top);
  }
  return h;
}

export function floorHeight(x, z) {
  return 1.6
    + 1.05 * Math.sin(x * 0.021 + 1.7) * Math.cos(z * 0.017)
    + 0.65 * Math.sin(x * 0.0085) * Math.sin(z * 0.011 + 2.0)
    + 0.3 * Math.sin(x * 0.06) * Math.sin(z * 0.055);
}

// Road ribbons CARVE the heightfield: dead flat across the drivable width
// (exactly the design height — mesas and dunes never poke through), then a
// 9 m shoulder blending back to natural ground. Where the ribbon runs above
// the canyon that shoulder becomes the steep rocky skirt of the causeway;
// where it crosses a mesa flank it becomes a cut bench. This is what makes
// cliff-top roads readable and drivable at speed.
export function surfaceHeight(x, z) {
  let ground = floorHeight(x, z) + mesaHeight(x, z);
  ground = applyCanyon(x, z, applyCanyon(x, z, ground, CANYON), TRIBUTARY);
  const road = roadAt(x, z);
  if (!road) return ground;
  const half = road.w / 2, skirt = 9;
  if (road.d <= half) return road.h;
  if (road.d >= half + skirt) return ground;
  return lerp(road.h, ground, sstep((road.d - half) / skirt));
}

// Bridge deck height at (x,z), or null when not over the deck footprint.
export function deckHeightAt(x, z) {
  const B = BRIDGE;
  const dx = B.bx - B.ax, dz = B.bz - B.az;
  const L2 = dx * dx + dz * dz;
  const t = clamp(((x - B.ax) * dx + (z - B.az) * dz) / L2, 0, 1);
  const px = B.ax + dx * t, pz = B.az + dz * t;
  if (Math.hypot(x - px, z - pz) > B.width / 2 + 0.4) return null;
  return lerp(B.ha, B.hb, t);
}

// THE surface sampler: picks the candidate (heightfield or bridge deck)
// nearest BELOW-ish the reference height — this is what lets you drive
// OVER the bridge on the deck and UNDER it on the lower Y branch.
export function surfaceAt(x, z, refY = 0) {
  const ground = surfaceHeight(x, z);
  const deck = deckHeightAt(x, z);
  if (deck === null) return ground;
  const candidates = [ground, deck];
  let best = -Infinity;
  for (const c of candidates) if (c <= refY + 1.15 && c > best) best = c;
  return best === -Infinity ? Math.min(ground, deck) : best;
}

// ── Studio 3.0: tunnels ──────────────────────────────────────────────────────
// A tunnel is a rock roof over a road ribbon: the heightfield trench (the
// road carve) IS the tunnel floor, an extruded arch-ring tube is the bore,
// and portal rings mark both ends. Clearance = inner opening crown height
// of buildArch's profile: springY (0.42h) + hole radius (0.27w).
export const TUNNELS = [
  { id: 'serpent-tunnel', name: 'Serpent Tunnel', route: 'serpent-tunnel', w: 11, h: 7.5 },
  { id: 'approach-tunnel', name: 'Canyon Mouth Arch Tunnel', route: 'approach', w: 10, h: 6.5,
    a: [-208, 257], b: [-158, 246], ha: 2, hb: 2.2 },
];
export function tunnelClearanceM(Tun) { return Tun.h * 0.42 + Tun.w * 0.27; }

// Dense centreline of a route [(x,z,h)…] at ~4 m spacing (for tube building).
function denseRoute(route, step = 4) {
  const out = [];
  for (let i = 1; i < route.pts.length; i++) {
    const [ax, az, ha] = route.pts[i - 1], [bx, bz, hb] = route.pts[i];
    const n = Math.max(1, Math.ceil(Math.hypot(bx - ax, bz - az) / step));
    for (let s = 0; s < n; s++) { const tt = s / n; out.push([lerp(ax, bx, tt), lerp(az, bz, tt), lerp(ha, hb, tt)]); }
  }
  out.push(route.pts[route.pts.length - 1].slice());
  return out;
}

// Sub-runs of the Serpent Tunnel road where the mesa buries it (cover > 5 m):
// these get rock tube + portals; the open trench either side stays daylight.
export function serpentTunnelRuns() {
  const route = ROUTES.find((r) => r.id === 'serpent-tunnel');
  const pts = denseRoute(route, 5);
  const runs = [];
  let cur = null;
  for (let i = 1; i < pts.length; i++) {
    const [ax, az, ha] = pts[i - 1], [bx, bz, hb] = pts[i];
    const mx = (ax + bx) / 2, mz = (az + bz) / 2, mh = (ha + hb) / 2;
    const buried = mesaHeight(mx, mz) - mh > 5.0;
    if (buried) {
      if (!cur) cur = { pts: [[ax, az, ha]] };
      cur.pts.push([bx, bz, hb]);
    } else if (cur) { runs.push(cur); cur = null; }
  }
  if (cur) runs.push(cur);
  return runs;
}

export function tunnelAt(x, z) {
  const road = roadAt(x, z);
  if (road && road.route === 'serpent-tunnel' && road.d <= road.w / 2 + 1 && mesaHeight(x, z) > road.h + 4.5) {
    return TUNNELS[0];
  }
  const T = TUNNELS[1];
  const d = distToPolyline(x, z, [T.a, T.b]);
  if (d <= T.w / 2 + 1) return T;
  return null;
}

// Zone naming for the HUD: mesa / road / canyon.
export function zoneAt(x, z) {
  const tun = tunnelAt(x, z);
  if (tun) return `${tun.name} · inside the bore`;
  const can = canyonAt(x, z);
  if (can.inChannel) return can.spec === 'tributary' ? 'Slot Tributary · wash floor' : 'Realistic Canyon · wash floor';
  if (can.u < 1.25 && surfaceHeight(x, z) > 7) return 'Canyon Rim · terraced bench';
  for (const m of MESAS) {
    const dx = (x - m.x) / m.rx, dz = (z - m.z) / m.rz;
    if (dx * dx + dz * dz < 0.85 && surfaceHeight(x, z) > m.h * 0.55) return m.name;
  }
  const road = roadAt(x, z);
  if (road && road.d <= road.w / 2 + 2) {
    const r = ROUTES.find((q) => q.id === road.route);
    if (r) return r.name;
  }
  if (deckHeightAt(x, z) !== null) return 'Bridge Deck';
  return 'Canyon Floor';
}

// ── Low-poly modelling ───────────────────────────────────────────────────────
const STRATA = [0x8f4326, 0xa85a34, 0xc17a45, 0xb4653a, 0xd9a05f, 0xe2b073];
function strataColor(h, out) {
  const band = Math.abs(Math.floor(h / 3.6)) % STRATA.length;
  out.setHex(STRATA[band]);
  return out;
}

export function buildTerrainMesh() {
  const SIZE = 900, SEG = 180;
  const geo = new THREE.PlaneGeometry(SIZE, SIZE, SEG, SEG);
  geo.rotateX(-Math.PI / 2);
  const pos = geo.attributes.position;
  const colors = new Float32Array(pos.count * 3);
  const rand = makeRng(42);
  const hash = (x, z) => {
    const s = Math.sin(x * 12.9898 + z * 78.233) * 43758.5453;
    return s - Math.floor(s);
  };
  const c = new THREE.Color(), sand = new THREE.Color(0xcf9459), track = new THREE.Color(0xdbb47e),
    trackEdge = new THREE.Color(0xc79a5e), steep = new THREE.Color(0x74401f),
    wash = new THREE.Color(0xe6c896), pave = new THREE.Color(0x8a7a68);
  for (let i = 0; i < pos.count; i++) {
    let x = pos.getX(i), z = pos.getZ(i);
    // Low-poly jitter (deterministic): crisp facets, no smooth CG look.
    if (Math.abs(x) < SIZE / 2 - 4 && Math.abs(z) < SIZE / 2 - 4) {
      x += (hash(x, z) - 0.5) * 2.4;
      z += (hash(z, x) - 0.5) * 2.4;
    }
    const h = surfaceHeight(x, z);
    pos.setXYZ(i, x, h, z);
    // Colour: strata bands by height, darkened on steep faces, sand floor,
    // packed-sand track where the road ribbon runs.
    strataColor(h, c);
    if (h < 4.5) c.lerp(sand, clamp(1 - h / 4.5, 0, 1) * 0.75);
    const road = roadAt(x, z);
    if (road) {
      const half = road.w / 2;
      if (road.kind === 'trail') {
        if (road.d <= half) c.lerp(track, 0.45);           // faint animal tread
      } else if (road.kind === 'tunnel-road') {
        if (road.d <= half) c.lerp(pave, 0.65); // paved tunnel floor
        else if (road.d <= half + 1.6) c.lerp(trackEdge, 0.5);
      } else {
        if (road.d <= half) c.lerp(track, 0.82);
        else if (road.d <= half + 1.6) c.lerp(trackEdge, 0.5);
      }
    }
    // Dry wash: pale sand ribbon along the canyon floor centreline.
    const can = canyonAt(x, z);
    if (can.u < (can.spec === 'main' ? 0.20 : 0.16)) c.lerp(wash, 0.55);
    const slope = Math.abs(surfaceHeight(x + 2.5, z) - h) + Math.abs(surfaceHeight(x, z + 2.5) - h);
    if (slope > 2.6) c.lerp(steep, clamp((slope - 2.6) / 5, 0, 0.55));
    const jitter = 0.94 + hash(x * 3.1, z * 2.7) * 0.12;
    colors[i * 3] = c.r * jitter; colors[i * 3 + 1] = c.g * jitter; colors[i * 3 + 2] = c.b * jitter;
  }
  geo.setAttribute('color', new THREE.BufferAttribute(colors, 3));
  const flat = geo.toNonIndexed();
  flat.computeVertexNormals();
  const mat = new THREE.MeshStandardMaterial({ vertexColors: true, flatShading: true, roughness: 0.96, metalness: 0.0 });
  const mesh = new THREE.Mesh(flat, mat);
  mesh.receiveShadow = true;
  mesh.castShadow = false;
  return mesh;
}

// Natural arch: extruded low-poly profile with a punched opening.
export function buildArch({ w, h, depth }, mat) {
  const s = new THREE.Shape();
  s.moveTo(-w / 2, 0); s.lineTo(-w / 2, h * 0.52); s.lineTo(-w * 0.30, h * 0.92);
  s.lineTo(-w * 0.10, h); s.lineTo(w * 0.10, h); s.lineTo(w * 0.30, h * 0.92);
  s.lineTo(w / 2, h * 0.52); s.lineTo(w / 2, 0); s.lineTo(-w / 2, 0);
  const hole = new THREE.Path();
  const hw = w * 0.27, springY = h * 0.42;
  hole.moveTo(-hw, 0); hole.lineTo(-hw, springY);
  hole.absarc(0, springY, hw, Math.PI, 0, true);
  hole.lineTo(hw, 0); hole.lineTo(-hw, 0);
  s.holes.push(hole);
  const geo = new THREE.ExtrudeGeometry(s, { depth, bevelEnabled: false, curveSegments: 7 });
  geo.translate(0, 0, -depth / 2);
  const flat = geo.index ? geo.toNonIndexed() : geo;
  flat.computeVertexNormals();
  const mesh = new THREE.Mesh(flat, mat);
  mesh.castShadow = true; mesh.receiveShadow = true;
  return mesh;
}

// Rock bridge: flat-shaded deck strip on pillars, with an arch under it
// where the lower Y branch passes beneath.
export function buildBridge(scene) {
  const rockMat = new THREE.MeshStandardMaterial({ color: 0xa85a34, flatShading: true, roughness: 0.95 });
  const darkMat = new THREE.MeshStandardMaterial({ color: 0x7c4023, flatShading: true, roughness: 0.97 });
  const B = BRIDGE;
  const dx = B.bx - B.ax, dz = B.bz - B.az;
  const len = Math.hypot(dx, dz), ang = Math.atan2(dx, dz);
  const group = new THREE.Group();
  // Deck: chunky segments following the run.
  const N = 9;
  for (let i = 0; i < N; i++) {
    const t0 = i / N, t1 = (i + 1) / N, tm = (t0 + t1) / 2;
    const segLen = len / N + 0.35;
    const seg = new THREE.Mesh(new THREE.BoxGeometry(B.width, 1.6, segLen), rockMat);
    seg.position.set(lerp(B.ax, B.bx, tm), lerp(B.ha, B.hb, tm) - 0.8, lerp(B.az, B.bz, tm));
    seg.rotation.y = ang;
    seg.rotation.x = -Math.atan2(B.hb - B.ha, len);
    seg.castShadow = true; seg.receiveShadow = true;
    group.add(seg);
    // Edge marker stones (read the drivable edge at speed).
    for (const side of [-1, 1]) {
      const stone = new THREE.Mesh(new THREE.BoxGeometry(0.7, 0.65, 0.7), darkMat);
      const px = lerp(B.ax, B.bx, tm) + Math.cos(ang) * side * (B.width / 2 - 0.35);
      const pz = lerp(B.az, B.bz, tm) - Math.sin(ang) * side * (B.width / 2 - 0.35);
      stone.position.set(px, lerp(B.ha, B.hb, tm) + 0.3, pz);
      stone.rotation.y = ang + tm * 3;
      stone.castShadow = true;
      group.add(stone);
    }
  }
  // Pillars down to the lower branch + a rock arch spanning it.
  for (const t of [0.16, 0.84]) {
    const px = lerp(B.ax, B.bx, t), pz = lerp(B.az, B.bz, t);
    const topY = lerp(B.ha, B.hb, t);
    const gY = surfaceHeight(px + 6, pz);
    const pillar = new THREE.Mesh(new THREE.BoxGeometry(4.2, topY - gY, 4.2), darkMat);
    pillar.position.set(px + 6, (topY + gY) / 2, pz);
    pillar.castShadow = true;
    group.add(pillar);
  }
  const under = buildArch({ w: 26, h: 15, depth: 6 }, darkMat);
  const mx = lerp(B.ax, B.bx, 0.5), mz = lerp(B.az, B.bz, 0.5);
  under.position.set(mx, surfaceHeight(mx, mz) - 0.5, mz);
  under.rotation.y = ang + Math.PI / 2 + Math.PI; // opening faces the lower road
  group.add(under);
  scene.add(group);
  return group;
}

// Hoodoos, boulders, junipers — deterministic scatter, kept off the roads.
export function buildProps(scene) {
  const rand = makeRng(2024);
  const rockMats = STRATA.map((hex) => new THREE.MeshStandardMaterial({ color: hex, flatShading: true, roughness: 0.97 }));
  const darkMat = new THREE.MeshStandardMaterial({ color: 0x6e3a1f, flatShading: true, roughness: 1 });
  const shrubMat = new THREE.MeshStandardMaterial({ color: 0x44512e, flatShading: true, roughness: 1 });

  // Hoodoo towers: stacked, shrinking cylinders with banded colours.
  const hoodooSpots = [[-120, 60], [-60, -120], [140, 160], [250, 40], [-280, -40], [60, -200], [-240, 120], [180, -240]];
  for (const [hx, hz] of hoodooSpots) {
    const layers = 3 + Math.floor(rand() * 3);
    let y = surfaceHeight(hx, hz), r = 3.2 + rand() * 2.2;
    for (let i = 0; i < layers; i++) {
      const lh = 2.6 + rand() * 2.6;
      const cyl = new THREE.Mesh(new THREE.CylinderGeometry(r * (0.72 + rand() * 0.2), r, lh, 7), rockMats[(i + Math.floor(rand() * 3)) % rockMats.length]);
      cyl.position.set(hx + (rand() - 0.5) * 1.2, y + lh / 2, hz + (rand() - 0.5) * 1.2);
      cyl.rotation.y = rand() * Math.PI;
      cyl.castShadow = true;
      scene.add(cyl);
      y += lh; r *= 0.78;
    }
    const cap = new THREE.Mesh(new THREE.CylinderGeometry(r * 1.25, r * 1.05, 1.4, 7), darkMat);
    cap.position.set(hx, y + 0.7, hz);
    cap.castShadow = true;
    scene.add(cap);
  }

  // Boulders + shrubs scattered on the floor / lower slopes.
  const rockGeo = new THREE.IcosahedronGeometry(1, 0);
  for (let i = 0; i < 90; i++) {
    const x = (rand() - 0.5) * 840, z = (rand() - 0.5) * 840;
    const road = roadAt(x, z);
    if (road && road.d < road.w / 2 + 6) continue;
    const h = surfaceHeight(x, z);
    if (h > 26) continue;
    if (i % 3 === 2) {
      const shrub = new THREE.Mesh(new THREE.ConeGeometry(1.1 + rand(), 1.6 + rand() * 1.4, 6), shrubMat);
      shrub.position.set(x, h + 0.7, z);
      shrub.castShadow = true;
      scene.add(shrub);
    } else {
      const rock = new THREE.Mesh(rockGeo, rockMats[Math.floor(rand() * rockMats.length)]);
      const s = 0.7 + rand() * 2.6;
      rock.scale.set(s, s * (0.6 + rand() * 0.5), s);
      rock.position.set(x, h + s * 0.25, z);
      rock.rotation.set(rand() * 3, rand() * 3, rand() * 3);
      rock.castShadow = true;
      scene.add(rock);
    }
  }
}

// ── Studio 3.0: tunnel construction (arch-ring tubes + portals over roads) ──
export function buildTunnels(scene) {
  const rockMat = new THREE.MeshStandardMaterial({ color: 0x9a5636, flatShading: true, roughness: 0.97 });
  const portalMat = new THREE.MeshStandardMaterial({ color: 0xb4653a, flatShading: true, roughness: 0.95 });
  const darkMat = new THREE.MeshStandardMaterial({ color: 0x6e3a1f, flatShading: true, roughness: 1 });
  const lampMat = new THREE.MeshStandardMaterial({ color: 0xffc46b, emissive: 0xff9a3c, emissiveIntensity: 1.6 });
  const group = new THREE.Group();
  const clearance = (tun) => tun.h * 0.42 + tun.w * 0.27;

  function tubeChunk(a, b, tun, mat, slab) {
    const [ax, az, ha] = a, [bx, bz, hb] = b;
    const len = Math.hypot(bx - ax, bz - az);
    const ang = Math.atan2(bx - ax, bz - az);
    const mx = (ax + bx) / 2, mz = (az + bz) / 2, mh = (ha + hb) / 2;
    const ring = buildArch({ w: tun.w, h: tun.h, depth: len + 0.9 }, mat);
    ring.position.set(mx, mh - 0.35, mz);
    ring.rotation.y = ang;
    ring.rotation.x = -Math.atan2(hb - ha, len);
    group.add(ring);
    if (slab) {
      const cap = new THREE.Mesh(new THREE.BoxGeometry(tun.w + 1.6, 1.3, len + 1.2), mat);
      cap.position.set(mx, mh + tun.h - 0.1, mz);
      cap.rotation.y = ang; cap.rotation.x = ring.rotation.x;
      cap.castShadow = true; cap.receiveShadow = true;
      group.add(cap);
    }
    return { ang, mh, mx, mz };
  }

  function portal(pt, dirPt, tun) {
    const ang = Math.atan2(dirPt[0] - pt[0], dirPt[1] - pt[1]);
    const ring = buildArch({ w: tun.w + 2.4, h: tun.h + 1.7, depth: 2.6 }, portalMat);
    ring.position.set(pt[0], pt[2] - 0.45, pt[1]);
    ring.rotation.y = ang;
    group.add(ring);
    // Marker stones + amber portal lamps (visible at speed, day or bore-dark).
    const px = Math.cos(ang), pz = -Math.sin(ang);
    for (const s of [-1, 1]) {
      const stone = new THREE.Mesh(new THREE.BoxGeometry(0.9, 1.1, 0.9), darkMat);
      stone.position.set(pt[0] + px * s * (tun.w / 2 + 0.8), pt[2] + 0.55, pt[1] + pz * s * (tun.w / 2 + 0.8));
      stone.castShadow = true;
      group.add(stone);
      const lamp = new THREE.Mesh(new THREE.BoxGeometry(0.42, 0.3, 0.42), lampMat);
      lamp.position.set(pt[0] + px * s * (tun.w / 2 - 0.4), pt[2] + tun.h * 0.52, pt[1] + pz * s * (tun.w / 2 - 0.4));
      group.add(lamp);
    }
  }

  // 1) Serpent Tunnel: tubes over the buried runs of the tunnel road.
  const tunS = TUNNELS[0];
  for (const run of serpentTunnelRuns()) {
    for (let i = 1; i < run.pts.length; i += 2) {
      const a = run.pts[i - 1], b = run.pts[Math.min(i + 1, run.pts.length - 1)];
      tubeChunk(a, b, tunS, rockMat, false);
      // Crown lamp inside the bore every other chunk.
      if ((i / 2) % 2 < 1) {
        const lamp = new THREE.Mesh(new THREE.BoxGeometry(0.55, 0.22, 0.55), lampMat);
        lamp.position.set((a[0] + b[0]) / 2, (a[2] + b[2]) / 2 + clearance(tunS) - 0.7, (a[1] + b[1]) / 2);
        group.add(lamp);
      }
      if (i + 1 >= run.pts.length - 1) break;
    }
    portal(run.pts[0], run.pts[1], tunS);
    portal(run.pts[run.pts.length - 1], run.pts[run.pts.length - 2], tunS);
  }

  // 2) Canyon Mouth arch tunnel: the approach road through a rock fin.
  const tunA = TUNNELS[1];
  const aPts = [];
  for (let i = 0; i <= 4; i++) {
    const tt = i / 4;
    const x = lerp(tunA.a[0], tunA.b[0], tt), z = lerp(tunA.a[1], tunA.b[1], tt);
    aPts.push([x, z, lerp(tunA.ha, tunA.hb, tt)]);
  }
  for (let i = 1; i < aPts.length; i++) tubeChunk(aPts[i - 1], aPts[i], tunA, rockMat, true);
  portal(aPts[0], aPts[1], tunA);
  portal(aPts[aPts.length - 1], aPts[aPts.length - 2], tunA);

  scene.add(group);
  return group;
}

// ── Studio 3.0: rock formations (low-poly placed meshes, kept off roads) ────
export const FORMATIONS = [
  { type: 'fin-wall', x: -150, z: -80, rotY: 0.8 },
  { type: 'balanced', x: 165, z: 205, rotY: 0.4 },
  { type: 'mushroom', x: -285, z: -175, rotY: 1.2 },
  { type: 'spires', x: 255, z: -315, rotY: 0.2 },
  { type: 'slot-walls', x: 105, z: -32, rotY: 0.5 },
  { type: 'hoodoos', x: -60, z: 300, rotY: 0.9 },
];

export function buildRockFormations(scene) {
  const mats = STRATA.map((hex) => new THREE.MeshStandardMaterial({ color: hex, flatShading: true, roughness: 0.97 }));
  const darkMat = new THREE.MeshStandardMaterial({ color: 0x6e3a1f, flatShading: true, roughness: 1 });
  const rand = makeRng(777);
  const group = new THREE.Group();

  for (const F of FORMATIONS) {
    const baseY = surfaceHeight(F.x, F.z);
    const g = new THREE.Group();
    g.position.set(F.x, baseY, F.z);
    g.rotation.y = F.rotY;

    if (F.type === 'fin-wall') {
      // Thin strata wall: chunky segments, crest rising then falling.
      for (let i = 0; i < 7; i++) {
        const hgt = 5.5 + Math.sin((i / 6) * Math.PI) * 5.5 + rand() * 0.8;
        const seg = new THREE.Mesh(new THREE.BoxGeometry(9.5, hgt, 2.4), mats[i % mats.length]);
        seg.position.set(-27 + i * 9, hgt / 2 - 0.4, (rand() - 0.5) * 0.7);
        seg.rotation.y = (rand() - 0.5) * 0.06;
        seg.castShadow = true; seg.receiveShadow = true;
        g.add(seg);
      }
    } else if (F.type === 'balanced') {
      const ped = new THREE.Mesh(new THREE.IcosahedronGeometry(1.5, 0), mats[1]);
      ped.scale.set(1.2, 1.5, 1.2); ped.position.y = 1.4;
      const boulder = new THREE.Mesh(new THREE.IcosahedronGeometry(2.7, 0), mats[3]);
      boulder.scale.set(1.35, 0.95, 1.1);
      boulder.position.set(0.8, 4.3, 0.3); boulder.rotation.set(0.4, 0.9, 0.25);
      ped.castShadow = boulder.castShadow = true;
      ped.receiveShadow = boulder.receiveShadow = true;
      g.add(ped, boulder);
    } else if (F.type === 'mushroom') {
      const stem = new THREE.Mesh(new THREE.CylinderGeometry(1.1, 1.9, 4.6, 7), mats[2]);
      stem.position.y = 2.3;
      const cap = new THREE.Mesh(new THREE.CylinderGeometry(3.6, 2.7, 1.7, 7), mats[4]);
      cap.position.y = 5.4;
      const slab = new THREE.Mesh(new THREE.BoxGeometry(4.4, 0.9, 3.4), darkMat);
      slab.position.y = 6.6; slab.rotation.y = 0.4;
      for (const m of [stem, cap, slab]) { m.castShadow = true; m.receiveShadow = true; g.add(m); }
    } else if (F.type === 'spires') {
      for (const [ox, oz, hh, rr] of [[0, 0, 13, 2.2], [6, 3, 9, 1.6], [-5, 4, 7, 1.4]]) {
        let y = 0, r = rr;
        for (let i = 0; i < 4; i++) {
          const lh = hh / 4;
          const seg = new THREE.Mesh(new THREE.CylinderGeometry(r * 0.72, r, lh, 7), mats[(i + 2) % mats.length]);
          seg.position.set(ox, y + lh / 2, oz);
          seg.rotation.y = rand() * 3;
          seg.castShadow = true;
          g.add(seg);
          y += lh; r *= 0.72;
        }
      }
    } else if (F.type === 'slot-walls') {
      for (const s of [-1, 1]) {
        const wall = new THREE.Mesh(new THREE.BoxGeometry(26, 8.5, 2.2), s < 0 ? mats[2] : mats[3]);
        wall.position.set(0, 3.9, s * 3.6);
        wall.rotation.y = s * 0.05;
        wall.castShadow = true; wall.receiveShadow = true;
        g.add(wall);
      }
    } else if (F.type === 'hoodoos') {
      for (const [ox, oz, hh] of [[0, 0, 11], [7, -4, 8], [-6, 3, 6.5]]) {
        let y = 0, r = 2.4;
        for (let i = 0; i < 4; i++) {
          const lh = hh / 4;
          const seg = new THREE.Mesh(new THREE.CylinderGeometry(r * 0.74, r, lh, 7), mats[(i + ox) % mats.length]);
          seg.position.set(ox, y + lh / 2, oz);
          seg.castShadow = true;
          g.add(seg);
          y += lh; r *= 0.75;
        }
        const cap = new THREE.Mesh(new THREE.CylinderGeometry(r * 1.7, r * 1.3, 1.2, 7), darkMat);
        cap.position.set(ox, y + 0.6, oz);
        cap.castShadow = true;
        g.add(cap);
      }
    }
    group.add(g);
  }
  scene.add(group);
  return group;
}
