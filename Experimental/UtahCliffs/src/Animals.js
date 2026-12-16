// Animals.js — Studio 3.0 trail herds. Low-poly bison that WALK the same
// path network the player drives: canyon-floor trail, canyon-rim trail and
// the Serpent summit trail. They follow the graded centreline at animal
// speed with a lateral offset, pitch/roll with the ground, trot their legs,
// and pause now and then to graze (deterministic per-animal rhythm).

import * as THREE from 'three';
import { ROUTES, surfaceHeight } from './Terrain.js';

function denseTrail(route, step = 2.5) {
  const out = [];
  for (let i = 1; i < route.pts.length; i++) {
    const [ax, az] = route.pts[i - 1], [bx, bz] = route.pts[i];
    const n = Math.max(1, Math.ceil(Math.hypot(bx - ax, bz - az) / step));
    for (let s = 0; s < n; s++) {
      const t = s / n;
      out.push([ax + (bx - ax) * t, az + (bz - az) * t]);
    }
  }
  out.push(route.pts[route.pts.length - 1].slice(0, 2));
  // Cumulative arc length.
  let acc = 0;
  return out.map((p, i) => {
    if (i) acc += Math.hypot(p[0] - out[i - 1][0], p[1] - out[i - 1][1]);
    return { x: p[0], z: p[1], s: acc };
  });
}

function pointAtS(pts, s) {
  s = Math.max(0, Math.min(pts[pts.length - 1].s, s));
  let lo = 0, hi = pts.length - 1;
  while (lo < hi) { const mid = (lo + hi) >> 1; if (pts[mid].s < s) lo = mid + 1; else hi = mid; }
  const i = Math.max(1, lo);
  const a = pts[i - 1], b = pts[i];
  const t = b.s > a.s ? (s - a.s) / (b.s - a.s) : 0;
  return {
    x: a.x + (b.x - a.x) * t, z: a.z + (b.z - a.z) * t,
    dx: b.x - a.x, dz: b.z - a.z,
  };
}

export class Bison {
  constructor(scene, routeId, { startS = 0, dir = 1, speed = 1.35, phase = 0, scale = 1 } = {}) {
    const route = ROUTES.find((r) => r.id === routeId);
    if (!route) throw new Error(`Bison: unknown route ${routeId}`);
    this.route = route;
    this.pts = denseTrail(route);
    this.length = this.pts[this.pts.length - 1].s;
    this.s = startS;
    this.dir = dir;
    this.speed = speed;
    this.phase = phase;
    this.grazing = false;
    this.legSwing = 0;
    this.mesh = buildBisonMesh();
    this.mesh.scale.setScalar(scale);
    scene.add(this.mesh);
    this.update(0, 0);
  }

  update(dt, t) {
    // Graze pauses: slow deterministic rhythm per animal.
    const grazeCycle = Math.sin(t * 0.21 + this.phase * 7.3);
    this.grazing = grazeCycle > 0.86;
    if (!this.grazing) {
      this.s += this.dir * this.speed * dt;
      this.legSwing += dt * this.speed * 4.4;
    }
    if (this.s >= this.length) { this.s = this.length; this.dir = -1; }
    if (this.s <= 0) { this.s = 0; this.dir = 1; }

    const p = pointAtS(this.pts, this.s);
    const len = Math.hypot(p.dx, p.dz) || 1;
    const fx = (p.dx / len) * this.dir, fz = (p.dz / len) * this.dir;
    // Walk the right-hand side of the trail, like a herd column.
    const ox = -fz * 0.9, oz = fx * 0.9;
    const x = p.x + ox, z = p.z + oz;
    const y = surfaceHeight(x, z);
    const ahead = surfaceHeight(x + fx * 1.6, z + fz * 1.6);
    const left = surfaceHeight(x - fz * 1.0, z + fx * 1.0);
    const right = surfaceHeight(x + fz * 1.0, z - fx * 1.0);

    this.mesh.position.set(x, y + 1.05, z);
    this.mesh.rotation.y = Math.atan2(-fx, -fz);
    this.mesh.rotation.x = Math.atan2(ahead - y, 1.6) * 0.85;
    this.mesh.rotation.z = THREE.MathUtils.clamp(Math.atan2(right - left, 2) * 0.7, -0.3, 0.3);

    const legs = this.mesh.userData.legs;
    const head = this.mesh.userData.head;
    if (legs) {
      const swing = this.grazing ? 0 : Math.sin(this.legSwing) * 0.55;
      legs[0].rotation.x = swing; legs[3].rotation.x = swing;
      legs[1].rotation.x = -swing; legs[2].rotation.x = -swing;
    }
    if (head) head.rotation.x += (((this.grazing ? 0.62 : 0.08) + Math.sin(t * 0.9 + this.phase * 9) * 0.05) - head.rotation.x) * Math.min(1, dt * 3 + 0.02);
    // Tail sway.
    const tail = this.mesh.userData.tail;
    if (tail) tail.rotation.z = Math.sin(t * 2.1 + this.phase * 5) * 0.35;
  }
}

export class AnimalHerd {
  constructor(scene) {
    this.animals = [
      // Canyon floor wash trail — the big herd column.
      new Bison(scene, 'canyon-floor-trail', { startS: 420, speed: 1.35, phase: 0, scale: 1.05 }),
      new Bison(scene, 'canyon-floor-trail', { startS: 452, speed: 1.3, phase: 1, scale: 0.95 }),
      new Bison(scene, 'canyon-floor-trail', { startS: 392, speed: 1.4, phase: 2, scale: 0.8 }),
      // Rim trail above the terraces.
      new Bison(scene, 'canyon-rim-trail', { startS: 300, dir: -1, speed: 1.25, phase: 3 }),
      new Bison(scene, 'canyon-rim-trail', { startS: 340, dir: -1, speed: 1.2, phase: 4, scale: 0.9 }),
      // Summit trail up to the Trident Hub.
      new Bison(scene, 'serpent-summit-trail', { startS: 120, speed: 1.15, phase: 5 }),
      new Bison(scene, 'serpent-summit-trail', { startS: 150, speed: 1.1, phase: 6, scale: 0.85 }),
    ];
  }
  update(dt, t) { for (const a of this.animals) a.update(dt, t); }
}

function buildBisonMesh() {
  const g = new THREE.Group();
  const hide = new THREE.MeshStandardMaterial({ color: 0x6b4426, flatShading: true, roughness: 1 });
  const dark = new THREE.MeshStandardMaterial({ color: 0x42301e, flatShading: true, roughness: 1 });
  const hornMat = new THREE.MeshStandardMaterial({ color: 0xd8c9a8, flatShading: true, roughness: 0.8 });

  // Body: barrel + shoulder hump (the bison silhouette).
  const body = new THREE.Mesh(new THREE.SphereGeometry(1.05, 10, 8), hide);
  body.scale.set(0.92, 0.95, 1.55);
  body.position.y = 0.35;
  const hump = new THREE.Mesh(new THREE.SphereGeometry(0.82, 9, 7), dark);
  hump.scale.set(0.95, 0.9, 1.1);
  hump.position.set(0, 0.78, -0.85);
  const rump = new THREE.Mesh(new THREE.SphereGeometry(0.78, 9, 7), hide);
  rump.scale.set(0.9, 0.85, 1.05);
  rump.position.set(0, 0.42, 1.15);
  for (const m of [body, hump, rump]) { m.castShadow = true; g.add(m); }

  // Head group (pivots at the neck so grazing lowers it naturally).
  const head = new THREE.Group();
  head.position.set(0, 0.62, -1.75);
  const skull = new THREE.Mesh(new THREE.BoxGeometry(0.78, 0.85, 0.95), dark);
  skull.position.set(0, -0.18, -0.35); skull.castShadow = true;
  const muzzle = new THREE.Mesh(new THREE.BoxGeometry(0.58, 0.5, 0.55), hide);
  muzzle.position.set(0, -0.38, -0.9); muzzle.castShadow = true;
  head.add(skull, muzzle);
  for (const s of [-1, 1]) {
    const horn = new THREE.Mesh(new THREE.ConeGeometry(0.11, 0.55, 6), hornMat);
    horn.position.set(s * 0.5, 0.05, -0.3);
    horn.rotation.z = s * -1.15;
    head.add(horn);
    const ear = new THREE.Mesh(new THREE.BoxGeometry(0.3, 0.12, 0.2), dark);
    ear.position.set(s * 0.52, -0.12, -0.15);
    head.add(ear);
  }
  g.add(head);

  // Beard + tail.
  const beard = new THREE.Mesh(new THREE.ConeGeometry(0.2, 0.6, 6), dark);
  beard.position.set(0, -0.75, -1.35); beard.rotation.x = Math.PI;
  g.add(beard);
  const tail = new THREE.Group();
  tail.position.set(0, 0.75, 2.0);
  const tailMesh = new THREE.Mesh(new THREE.CylinderGeometry(0.06, 0.1, 1.1, 5), dark);
  tailMesh.position.y = -0.55;
  const tuft = new THREE.Mesh(new THREE.ConeGeometry(0.16, 0.4, 6), dark);
  tuft.position.y = -1.2; tuft.rotation.x = Math.PI;
  tail.add(tailMesh, tuft);
  g.add(tail);

  // Legs on hip pivots for the trot swing.
  const legs = [];
  for (const [lx, lz] of [[-0.55, -1.05], [0.55, -1.05], [-0.55, 1.15], [0.55, 1.15]]) {
    const pivot = new THREE.Group();
    pivot.position.set(lx, -0.25, lz);
    const leg = new THREE.Mesh(new THREE.CylinderGeometry(0.16, 0.12, 1.15, 6), dark);
    leg.position.y = -0.55;
    leg.castShadow = true;
    pivot.add(leg);
    g.add(pivot);
    legs.push(pivot);
  }
  g.userData.legs = legs;
  g.userData.head = head;
  g.userData.tail = tail;
  return g;
}
