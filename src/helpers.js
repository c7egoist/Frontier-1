// Reusable high-detail construction helpers.
import * as THREE from 'three';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';

const _d = new THREE.Object3D();
const _q = new THREE.Quaternion();
const _m = new THREE.Matrix4();
const _v = new THREE.Vector3();

/** InstancedMesh from a transform list: [{p:[x,y,z], r:[rx,ry,rz], s, c?}] */
export function instanced(geo, mat, list) {
  const mesh = new THREE.InstancedMesh(geo, mat, list.length);
  for (let i = 0; i < list.length; i++) {
    const it = list[i];
    _d.position.fromArray(it.p || [0, 0, 0]);
    _d.rotation.set(...(it.r || [0, 0, 0]));
    const s = it.s ?? 1;
    if (Array.isArray(s)) _d.scale.fromArray(s);
    else _d.scale.setScalar(s);
    _d.updateMatrix();
    mesh.setMatrixAt(i, _d.matrix);
    if (it.c) mesh.setColorAt(i, new THREE.Color(it.c));
  }
  mesh.instanceMatrix.needsUpdate = true;
  if (mesh.instanceColor) mesh.instanceColor.needsUpdate = true;
  mesh.castShadow = true;
  mesh.receiveShadow = true;
  return mesh;
}

/** Merge an array of already-transformed geometries. */
export function merged(geos, mat, { shadow = true } = {}) {
  const mesh = new THREE.Mesh(mergeGeometries(geos, false), mat);
  mesh.castShadow = shadow;
  mesh.receiveShadow = shadow;
  return mesh;
}

/** Vertical cylinder strut between two world points. */
export function strut(from, to, r, mat, seg = 10) {
  const dir = new THREE.Vector3().subVectors(to, from);
  const len = dir.length();
  const mesh = new THREE.Mesh(new THREE.CylinderGeometry(r, r, len, seg), mat);
  mesh.position.copy(from).addScaledVector(dir, 0.5);
  mesh.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), dir.normalize());
  mesh.castShadow = true;
  return mesh;
}

/**
 * Railing along an arbitrary 3D segment: instanced stanchions + merged
 * top rail / mid rail / kick plate. `from`→`to` describe the TOP rail line.
 */
export function railing(from, to, { h = 1.12, postEvery = 2.4, mat } = {}) {
  const g = new THREE.Group();
  const dir = new THREE.Vector3().subVectors(to, from);
  const len = dir.length();
  if (len < 0.01) return g;

  const n = Math.max(2, Math.round(len / postEvery) + 1);
  const postGeo = new THREE.CylinderGeometry(0.055, 0.055, h, 10);
  const posts = new THREE.InstancedMesh(postGeo, mat, n);
  for (let i = 0; i < n; i++) {
    const p = new THREE.Vector3().lerpVectors(from, to, i / (n - 1));
    _d.position.set(p.x, p.y - h / 2 + 0.03, p.z);
    _d.rotation.set(0, 0, 0);
    _d.scale.setScalar(1);
    _d.updateMatrix();
    posts.setMatrixAt(i, _d.matrix);
  }
  posts.castShadow = true;
  g.add(posts);

  const q = new THREE.Quaternion().setFromUnitVectors(
    new THREE.Vector3(1, 0, 0), dir.clone().normalize());
  const mid = new THREE.Vector3().addVectors(from, to).multiplyScalar(0.5);
  const railGeos = [];
  const addRail = (th, td, yOff) => {
    const geo = new THREE.BoxGeometry(len, th, td);
    _m.compose(_v.set(mid.x, mid.y + yOff, mid.z), q, new THREE.Vector3(1, 1, 1));
    geo.applyMatrix4(_m);
    railGeos.push(geo);
  };
  addRail(0.09, 0.09, 0);          // top rail (on the line)
  addRail(0.07, 0.07, -h * 0.45);  // mid rail
  addRail(0.17, 0.05, -h + 0.10);  // kick plate
  const rails = merged(railGeos, mat);
  g.add(rails);
  return g;
}

/**
 * Grated walkway segment, centered at origin, running along X,
 * floor surface at y = 0.
 */
export function walkway({ len, width = 3, mats }) {
  const g = new THREE.Group();
  // per-length grate tiling so cells stay ~0.3 m on every walkway
  const gm = mats.grate.clone();
  gm.map = mats.grate.map.clone();
  gm.map.repeat.set(len / 2.4, width / 2.4);
  gm.map.needsUpdate = true;
  const floor = new THREE.Mesh(new THREE.BoxGeometry(len, 0.16, width), gm);
  floor.position.y = -0.08;
  floor.castShadow = true;
  floor.receiveShadow = true;
  g.add(floor);

  const strGeos = [];
  for (const s of [-1, 1]) {
    const b = new THREE.BoxGeometry(len, 0.55, 0.22);
    b.translate(0, -0.42, s * (width / 2 - 0.11));
    strGeos.push(b);
  }
  g.add(merged(strGeos, mats.steelDark));

  for (const s of [-1, 1]) {
    const z = s * (width / 2 - 0.06);
    g.add(railing(
      new THREE.Vector3(-len / 2, 0, z),
      new THREE.Vector3(len / 2, 0, z),
      { mat: mats.steelDark }));
  }
  return g;
}

/**
 * Stair flight from (0,0,0) rising toward +X. Returns group; place/rotate
 * the group to taste.
 */
export function stairs({ rise, run, width = 2.6, steps, mats }) {
  const g = new THREE.Group();
  const n = steps || Math.max(4, Math.round(rise / 0.24));
  const tread = run / n;
  const riser = rise / n;

  const stepGeo = new THREE.BoxGeometry(width, 0.1, tread * 1.18);
  const inst = new THREE.InstancedMesh(stepGeo, mats.steelDark, n);
  for (let i = 0; i < n; i++) {
    _d.position.set(i * tread + tread / 2, i * riser + riser / 2, 0);
    _d.rotation.set(0, 0, 0);
    _d.scale.setScalar(1);
    _d.updateMatrix();
    inst.setMatrixAt(i, _d.matrix);
  }
  inst.castShadow = true;
  inst.receiveShadow = true;
  g.add(inst);

  // sloped stringers
  const slopeLen = Math.hypot(rise, run) + 0.9;
  const ang = Math.atan2(rise, run);
  const strGeos = [];
  for (const s of [-1, 1]) {
    const b = new THREE.BoxGeometry(slopeLen, 0.5, 0.18);
    _m.compose(
      _v.set(run / 2, rise / 2 - 0.45, s * (width / 2 - 0.09)),
      _q.setFromEuler(new THREE.Euler(0, 0, ang)),
      new THREE.Vector3(1, 1, 1));
    b.applyMatrix4(_m);
    strGeos.push(b);
  }
  g.add(merged(strGeos, mats.steelDark));

  for (const s of [-1, 1]) {
    const z = s * (width / 2 - 0.05);
    g.add(railing(
      new THREE.Vector3(0, 0.95, z),
      new THREE.Vector3(run, rise + 0.95, z),
      { mat: mats.steelDark }));
  }
  return g;
}

/** I-beam column (flanges face ±X), built from merged boxes, origin at base. */
export function ibeamColumnGeo(h) {
  const parts = [];
  const web = new THREE.BoxGeometry(0.5, h, 2.1);
  web.translate(0, h / 2, 0);
  parts.push(web);
  for (const s of [-1, 1]) {
    const f = new THREE.BoxGeometry(2.3, h, 0.55);
    f.translate(s * 0.9, h / 2, 0);
    parts.push(f);
  }
  return mergeGeometries(parts, false);
}

/** Roof truss geometry spanning X, origin at mid-span, base y=0. */
export function trussGeo(span = 224, h = 16, bays = 16) {
  const parts = [];
  const bay = span / bays;
  const top = new THREE.BoxGeometry(span, 1.1, 1.1);
  top.translate(0, h, 0);
  parts.push(top);
  const bot = new THREE.BoxGeometry(span, 1.1, 1.1);
  parts.push(bot);
  for (let i = 0; i <= bays; i++) {
    const v = new THREE.BoxGeometry(0.7, h, 0.7);
    v.translate(-span / 2 + i * bay, h / 2, 0);
    parts.push(v);
  }
  for (let i = 0; i < bays; i++) {
    const x0 = -span / 2 + i * bay;
    const l = Math.hypot(bay, h * 0.92);
    const dg = new THREE.BoxGeometry(l, 0.55, 0.55);
    const ang = Math.atan2(h * 0.92, bay) * (i % 2 === 0 ? 1 : -1);
    _m.compose(
      _v.set(x0 + bay / 2, h / 2, 0),
      _q.setFromEuler(new THREE.Euler(0, 0, ang)),
      new THREE.Vector3(1, 1, 1));
    dg.applyMatrix4(_m);
    parts.push(dg);
  }
  return mergeGeometries(parts, false);
}

/** Smooth tube along a catmull-rom curve (cables, pipes with sag). */
export function tube(points, r, mat, { segments = 32, radial = 8 } = {}) {
  const curve = new THREE.CatmullRomCurve3(points.map((p) => new THREE.Vector3(...p)));
  const mesh = new THREE.Mesh(new THREE.TubeGeometry(curve, segments, r, radial, false), mat);
  mesh.castShadow = true;
  return mesh;
}