// Detail pass: pipe runs, cable trays, vents, crates, tanks, floor clutter.
import * as THREE from 'three';
import { instanced, merged, strut, tube } from './helpers.js';
import { HALL } from './hall.js';

export function buildGreebles(M) {
  const g = new THREE.Group();
  g.name = 'greebles';
  const D = HALL.zMax - HALL.zMin;
  const zC = (HALL.zMax + HALL.zMin) / 2;

  /* --------- parallel pipe runs along the right wall --------- */
  const pipeGeos = [];
  const pipeSpecs = [
    [107.5, 9, 1.5, M.pipe],
    [107.5, 12.4, 1.1, M.pipeRust],
    [107.5, 15.2, 0.8, M.pipe],
    [107.5, 18.6, 1.9, M.pipe],
  ];
  for (const [x, y, r, mat] of pipeSpecs) {
    const c = new THREE.CylinderGeometry(r, r, D - 30, 28);
    c.rotateX(Math.PI / 2);
    c.translate(x, y, zC);
    pipeGeos.push({ geo: c, mat });
    // flange rings sized to this pipe's radius
    const list = [];
    for (let z = HALL.zMin + 18; z <= HALL.zMax - 18; z += 15) {
      list.push({ p: [x, y, z], r: [Math.PI / 2, 0, 0], s: [r + 0.22, 1, r + 0.22] });
    }
    g.add(instanced(new THREE.CylinderGeometry(1, 1, 0.6, 24), M.steelDark, list));
  }
  // group pipe runs by material to keep draw calls low
  const byMat = new Map();
  for (const { geo, mat } of pipeGeos) {
    if (!byMat.has(mat)) byMat.set(mat, []);
    byMat.get(mat).push(geo);
  }
  for (const [mat, geos] of byMat) g.add(merged(geos, mat));

  /* ------------------- cable tray + conduits, left wall ------------------ */
  const tray = new THREE.Mesh(new THREE.BoxGeometry(1.6, 0.5, D - 40), M.steelDark);
  tray.position.set(-107, 180, zC);
  tray.castShadow = true;
  g.add(tray);
  const trayTeeth = [];
  for (let z = HALL.zMin + 14; z <= HALL.zMax - 14; z += 4) {
    trayTeeth.push({ p: [-107, 179.4, z] });
  }
  g.add(instanced(new THREE.BoxGeometry(1.9, 0.16, 0.5), M.steelMachine, trayTeeth));
  for (const dy of [-1.1, -1.7]) {
    const c = new THREE.CylinderGeometry(0.22, 0.22, D - 44, 10);
    c.rotateX(Math.PI / 2);
    const mesh = new THREE.Mesh(c, M.cable);
    mesh.position.set(-106.6, 180 + dy, zC);
    g.add(mesh);
  }

  /* ------------------- sagging power cables across the bay ---------------- */
  const cableSpecs = [
    [[-108, 226, -180], [-40, 208, -150], [30, 214, -120], [108, 230, -96]],
    [[-108, 236, -60], [-30, 216, -30], [50, 222, -10], [108, 238, 20]],
    [[-108, 210, -230], [-20, 194, -205], [60, 200, -190], [108, 214, -170]],
  ];
  for (const spec of cableSpecs) {
    g.add(tube(spec, 0.16, M.cable, { segments: 48, radial: 6 }));
  }

  /* ------------------------------ crates ------------------------------- */
  let seed = 31;
  const rand = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  const crateMat = M.steelMachine;
  const crateGeos = [];
  const crateSpots = [
    [-88, 40], [-80, 52], [-92, 58], [-70, -140], [-84, -150],
    [60, 70], [72, 64], [40, -230], [52, -236], [-30, 76], [96, 30],
  ];
  for (const [x, z] of crateSpots) {
    const w = 3 + rand() * 4.5;
    const h = 2.5 + rand() * 4;
    const d = 3 + rand() * 4;
    const b = new THREE.BoxGeometry(w, h, d);
    b.rotateY(rand() * Math.PI);
    b.translate(x, h / 2, z);
    crateGeos.push(b);
  }
  g.add(merged(crateGeos, crateMat));
  // hazard-edged crate accents
  const accentGeos = [];
  for (let i = 0; i < crateSpots.length; i += 3) {
    const [x, z] = crateSpots[i];
    const b = new THREE.BoxGeometry(4.6, 0.5, 4.6);
    b.translate(x, 0.25, z);
    accentGeos.push(b);
  }
  g.add(merged(accentGeos, M.hazard));

  /* --------------------------- floor tanks ------------------------------ */
  const tankGeos = [];
  const tankRings = [];
  for (const [x, z] of [[-95, -60], [-95, -74], [92, -190]]) {
    const t = new THREE.CylinderGeometry(3.4, 3.4, 13, 40);
    t.translate(x, 6.5, z);
    tankGeos.push(t);
    for (const y of [2.5, 6.5, 10.5]) {
      const ring = new THREE.TorusGeometry(3.5, 0.16, 8, 40);
      ring.rotateX(Math.PI / 2);
      ring.translate(x, y, z);
      tankRings.push(ring);
    }
  }
  g.add(merged(tankGeos, M.pipe));
  g.add(merged(tankRings, M.steelDark));

  /* ------------------------ wall vent stacks ---------------------------- */
  const vents = [];
  for (let i = 0; i < 10; i++) {
    const s = i % 2 === 0 ? -1 : 1;
    const z = HALL.zMin + 30 + i * 30;
    vents.push({ p: [s * (HALL.xMax - 2), 120 + (i % 3) * 34, z], r: [0, s > 0 ? -Math.PI / 2 : Math.PI / 2, 0] });
  }
  g.add(instanced(new THREE.BoxGeometry(4.5, 6, 1.6), M.steelDark, vents));
  const ventLouvers = [];
  for (const v of vents) {
    for (let k = 0; k < 4; k++) {
      ventLouvers.push({
        p: [v.p[0] * 0.985, v.p[1] - 2 + k * 1.4, v.p[2]],
        r: [0.5, v.r[1], 0],
      });
    }
  }
  g.add(instanced(new THREE.BoxGeometry(4.2, 0.5, 0.9), M.steelMachine, ventLouvers));

  /* ------------------- barrier bollards near walkway --------------------- */
  const bollards = [];
  for (let x = -95; x <= 95; x += 19) {
    bollards.push({ p: [x, 0.9, 50] });
    bollards.push({ p: [x + 9, 0.9, 66] });
  }
  g.add(instanced(new THREE.CylinderGeometry(0.35, 0.42, 1.8, 14), M.steelRed, bollards));

  return g;
}