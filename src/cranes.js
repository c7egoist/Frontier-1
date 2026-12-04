// Overhead gantry system: wall rails, bridge girders, trolleys and the
// hoist rigging that holds each lift vessel at its dramatic angle.
import * as THREE from 'three';
import { instanced, merged, strut } from './helpers.js';
import { HALL } from './hall.js';

const RAIL_Y = 260;
const RAIL_X = 102;

export function buildCraneRails(M) {
  const g = new THREE.Group();
  g.name = 'crane-rails';
  const D = HALL.zMax - HALL.zMin;
  const zC = (HALL.zMax + HALL.zMin) / 2;

  const rails = [];
  const teeth = [];
  for (const s of [-1, 1]) {
    const rail = new THREE.BoxGeometry(2.2, 2.6, D - 10);
    rail.translate(s * RAIL_X, RAIL_Y, zC);
    rails.push(rail);
    for (let z = HALL.zMin + 10; z <= HALL.zMax - 10; z += 6) {
      teeth.push({ p: [s * RAIL_X, RAIL_Y - 1.6, z] });
    }
  }
  g.add(merged(rails, M.steelDark));
  g.add(instanced(new THREE.BoxGeometry(2.6, 0.8, 1.2), M.steelMachine, teeth));

  // rail support brackets back to the wall columns
  const brackets = [];
  for (let z = HALL.zMin + 12; z <= HALL.zMax - 6; z += 24) {
    for (const s of [-1, 1]) {
      brackets.push(strut(
        new THREE.Vector3(s * RAIL_X, RAIL_Y - 1, z),
        new THREE.Vector3(s * (HALL.xMax - 4), RAIL_Y - 14, z), 0.4, M.steelDark));
    }
  }
  for (const b of brackets) g.add(b);
  return g;
}

/**
 * Bridge crane + trolley + hoist rigging for one vessel.
 * `anchors` = world-space points on the vessel cradle (already computed).
 */
export function buildCraneFor(M, anchors) {
  const g = new THREE.Group();
  g.name = 'crane';

  const top = new THREE.Vector3();
  for (const a of anchors) top.add(a);
  top.multiplyScalar(1 / anchors.length);
  const trolley = new THREE.Vector3(top.x, RAIL_Y - 6.5, top.z);

  // bridge girder spanning the hall at this station
  const girders = [];
  const main = new THREE.BoxGeometry(RAIL_X * 2, 3.4, 2.6);
  main.translate(0, RAIL_Y - 2.2, trolley.z);
  girders.push(main);
  const lower = new THREE.BoxGeometry(RAIL_X * 2 - 6, 1.6, 1.8);
  lower.translate(0, RAIL_Y - 7.5, trolley.z);
  girders.push(lower);
  // lattice between chords
  const bays = 14;
  const bayW = (RAIL_X * 2 - 8) / bays;
  for (let i = 0; i <= bays; i++) {
    const x = -RAIL_X + 4 + i * bayW;
    const v = new THREE.BoxGeometry(0.7, 5.6, 0.7);
    v.translate(x, RAIL_Y - 4.9, trolley.z);
    girders.push(v);
    if (i < bays) {
      const l = Math.hypot(bayW, 5.0);
      const d = new THREE.BoxGeometry(l, 0.5, 0.5);
      const ang = Math.atan2(5.0, bayW) * (i % 2 === 0 ? 1 : -1);
      const m = new THREE.Matrix4().makeRotationZ(ang);
      m.setPosition(x + bayW / 2, RAIL_Y - 4.9, trolley.z);
      d.applyMatrix4(m);
      girders.push(d);
    }
  }
  g.add(merged(girders, M.steelMachine));

  // end trucks riding the rails
  for (const s of [-1, 1]) {
    const truck = new THREE.Mesh(new THREE.BoxGeometry(4.5, 3.6, 6.5), M.steelDark);
    truck.position.set(s * RAIL_X, RAIL_Y - 2.6, trolley.z);
    truck.castShadow = true;
    g.add(truck);
    const wheel = new THREE.CylinderGeometry(1.1, 1.1, 0.8, 24);
    wheel.rotateZ(Math.PI / 2);
    for (const dz of [-2, 2]) {
      const w = new THREE.Mesh(wheel, M.engine);
      w.position.set(s * RAIL_X, RAIL_Y - 0.9, trolley.z + dz);
      g.add(w);
    }
  }

  // trolley body + hoist drum
  const tBody = new THREE.Mesh(new THREE.BoxGeometry(7, 3.2, 5.5), M.steelMachine);
  tBody.position.copy(trolley);
  tBody.castShadow = true;
  g.add(tBody);
  const drum = new THREE.Mesh(new THREE.CylinderGeometry(1.3, 1.3, 4.6, 28), M.engine);
  drum.rotation.z = Math.PI / 2;
  drum.position.set(trolley.x, trolley.y - 2.2, trolley.z);
  g.add(drum);

  // hoist cables down to the cradle anchor plates (paired falls)
  for (const a of anchors) {
    const from = new THREE.Vector3(
      trolley.x + (a.x >= trolley.x ? 1.6 : -1.6),
      trolley.y - 1.4,
      trolley.z + (a.z >= trolley.z ? 0.9 : -0.9));
    g.add(strut(from, a, 0.11, M.cable, 8));
  }
  // tag lines stabilizing the swing
  for (const a of anchors) {
    const mid = new THREE.Vector3().lerpVectors(
      new THREE.Vector3(trolley.x, trolley.y - 2, trolley.z), a, 0.55);
    mid.y -= 2.2;
    const curve = new THREE.QuadraticBezierCurve3(
      new THREE.Vector3(trolley.x, trolley.y - 2, trolley.z), mid, a);
    const cableGeo = new THREE.TubeGeometry(curve, 16, 0.07, 6, false);
    g.add(new THREE.Mesh(cableGeo, M.cable));
  }

  return g;
}