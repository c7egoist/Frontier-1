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
];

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
        const sub = {
          ax: lerp(ax, bx, t0), az: lerp(az, bz, t0), bx: lerp(ax, bx, t1), bz: lerp(az, bz, t1),
          ha: lerp(ha, hb, t0), hb: lerp(ha, hb, t1), w: route.width, route: route.id,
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
  return { d: Math.hypot(x - px, z - pz), h: lerp(s.ha, s.hb, t), route: s.route, w: s.w };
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
  const ground = floorHeight(x, z) + mesaHeight(x, z);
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

// Zone naming for the HUD: mesa / road / canyon.
export function zoneAt(x, z) {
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
    trackEdge = new THREE.Color(0xc79a5e), steep = new THREE.Color(0x74401f);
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
      if (road.d <= half) c.lerp(track, 0.82);
      else if (road.d <= half + 1.6) c.lerp(trackEdge, 0.5);
    }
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
