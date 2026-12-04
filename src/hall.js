// The mega-plant shell: floor, walls, columns, roof trusses, gate, lamps,
// machinery bases and floor markings. Static geometry — merged/instanced hard.
import * as THREE from 'three';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';
import { instanced, merged, ibeamColumnGeo, trussGeo, strut } from './helpers.js';

export const HALL = {
  xMin: -112, xMax: 112,
  zMin: -262, zMax: 92,
  height: 300,
};

export function buildHall(M) {
  const g = new THREE.Group();
  g.name = 'hall';

  const W = HALL.xMax - HALL.xMin;          // 224
  const D = HALL.zMax - HALL.zMin;          // 354
  const zC = (HALL.zMax + HALL.zMin) / 2;   // -85

  /* ------------------------------- floor -------------------------------- */
  const floor = new THREE.Mesh(new THREE.BoxGeometry(W + 16, 2, D + 16), M.concrete);
  floor.position.set(0, -1, zC);
  floor.receiveShadow = true;
  g.add(floor);

  // painted hazard perimeter around the vessel drop zone
  const dropZone = new THREE.Mesh(new THREE.PlaneGeometry(150, 210), M.hazard.clone());
  dropZone.material.map = M.hazard.map.clone();
  dropZone.material.map.repeat.set(14, 20);
  dropZone.material.map.needsUpdate = true;
  dropZone.rotation.x = -Math.PI / 2;
  dropZone.position.set(10, 0.03, -80);
  dropZone.receiveShadow = true;
  g.add(dropZone);
  // inner (dark) part of the drop zone so the hazard reads as a border
  const dropInner = new THREE.Mesh(new THREE.PlaneGeometry(136, 196), M.concrete.clone());
  dropInner.material.map = M.concrete.map.clone();
  dropInner.material.map.repeat.set(6, 8);
  dropInner.material.map.needsUpdate = true;
  dropInner.rotation.x = -Math.PI / 2;
  dropInner.position.set(10, 0.05, -80);
  dropInner.receiveShadow = true;
  g.add(dropInner);

  // yellow guide lines
  const lineMat = new THREE.MeshStandardMaterial({ color: 0x9c8a20, roughness: 0.8, metalness: 0.1 });
  for (const x of [-38, 58]) {
    const line = new THREE.Mesh(new THREE.PlaneGeometry(0.5, 330), lineMat);
    line.rotation.x = -Math.PI / 2;
    line.position.set(x, 0.07, zC);
    g.add(line);
  }

  /* ------------------------------- walls -------------------------------- */
  for (const s of [-1, 1]) {
    const wall = new THREE.Mesh(new THREE.BoxGeometry(4, HALL.height, D + 8), M.steelWall);
    wall.position.set(s * (HALL.xMax + 2), HALL.height / 2, zC);
    wall.receiveShadow = true;
    wall.castShadow = true;
    g.add(wall);

    // vertical ribs
    const ribs = [];
    for (let z = HALL.zMin + 6; z <= HALL.zMax - 6; z += 8) {
      ribs.push({ p: [s * (HALL.xMax - 0.4), HALL.height / 2, z] });
    }
    g.add(instanced(new THREE.BoxGeometry(0.9, HALL.height, 1.1), M.steelDark, ribs));

    // horizontal girders
    const girts = [];
    for (const y of [24, 64, 104, 144, 184, 224, 264]) {
      girts.push({ p: [s * (HALL.xMax - 0.7), y, zC], s: [1, 1, 1] });
    }
    g.add(instanced(new THREE.BoxGeometry(1.5, 1.8, D), M.steelDark, girts));

    // I-beam columns
    const colGeo = ibeamColumnGeo(HALL.height);
    const cols = [];
    for (let z = HALL.zMin + 12; z <= HALL.zMax - 6; z += 24) {
      cols.push({ p: [s * (HALL.xMax - 4), 0, z] });
    }
    g.add(instanced(colGeo, M.steelCol, cols));
  }

  /* ------------------------------ back wall ------------------------------ */
  const back = new THREE.Mesh(new THREE.BoxGeometry(W + 16, HALL.height, 6), M.steelWall);
  back.position.set(0, HALL.height / 2, HALL.zMin - 3);
  back.receiveShadow = true;
  g.add(back);

  // massive cargo gate
  const gate = new THREE.Mesh(new THREE.BoxGeometry(92, 132, 3), M.steelMachine);
  gate.position.set(0, 66, HALL.zMin + 1);
  gate.castShadow = true;
  gate.receiveShadow = true;
  g.add(gate);
  // gate ribs
  const gateRibs = [];
  for (let i = 0; i < 6; i++) {
    gateRibs.push({ p: [0, 12 + i * 21, HALL.zMin + 2.8], s: [1, 1, 1] });
  }
  g.add(instanced(new THREE.BoxGeometry(90, 3, 1.4), M.steelDark, gateRibs));
  // hazard frame
  const frameGeos = [
    (() => { const b = new THREE.BoxGeometry(100, 6, 4); b.translate(0, 136, HALL.zMin + 1.5); return b; })(),
    (() => { const b = new THREE.BoxGeometry(6, 140, 4); b.translate(-48, 66, HALL.zMin + 1.5); return b; })(),
    (() => { const b = new THREE.BoxGeometry(6, 140, 4); b.translate(48, 66, HALL.zMin + 1.5); return b; })(),
  ];
  g.add(merged(frameGeos, M.hazard));

  // sector sign
  const sign = new THREE.Mesh(new THREE.PlaneGeometry(64, 16), M.sign);
  sign.position.set(0, 152, HALL.zMin + 2.2);
  g.add(sign);

  // pulsing warning beacon
  const beaconMat = M.beacon;
  const beacon = new THREE.Mesh(new THREE.SphereGeometry(1.6, 24, 18), beaconMat);
  beacon.position.set(0, 142, HALL.zMin + 3.4);
  g.add(beacon);
  const beaconCage = new THREE.Mesh(new THREE.TorusGeometry(2.1, 0.25, 10, 28), M.steelDark);
  beaconCage.position.copy(beacon.position);
  g.add(beaconCage);

  /* -------------------------------- roof --------------------------------- */
  const roof = new THREE.Mesh(new THREE.BoxGeometry(W + 16, 2, D + 16), M.steelDark);
  roof.position.set(0, HALL.height + 1, zC);
  g.add(roof);

  const truss = trussGeo(W - 8, 16, 16);
  const trusses = [];
  for (let z = HALL.zMin + 14; z <= HALL.zMax - 8; z += 28) {
    trusses.push({ p: [0, HALL.height - 18, z] });
  }
  g.add(instanced(truss, M.steelDark, trusses));

  // purlins running the length of the hall
  const purlins = [];
  for (let x = -100; x <= 100; x += 20) {
    purlins.push({ p: [x, HALL.height - 2.5, zC] });
  }
  g.add(instanced(new THREE.BoxGeometry(0.9, 0.9, D), M.steelDark, purlins));

  // glowing skylights (light-shaft sources)
  const skyGeo = new THREE.PlaneGeometry(20, 34);
  for (const [x, z] of [[14, -36], [-34, -120], [58, -170], [-6, -210]]) {
    const sky = new THREE.Mesh(skyGeo, M.skylight);
    sky.rotation.x = Math.PI / 2;
    sky.position.set(x, HALL.height - 1.15, z);
    g.add(sky);
    // raised frame block — its underside reads as a border around the panel
    const frame = new THREE.Mesh(new THREE.BoxGeometry(23, 1.6, 37), M.steelDark);
    frame.position.set(x, HALL.height - 0.2, z);
    g.add(frame);
  }

  /* ------------------------------ wall lamps ----------------------------- */
  const lampHousings = [];
  const lampLenses = [];
  const lampLights = [];
  let li = 0;
  for (let z = HALL.zMin + 24; z <= HALL.zMax - 18; z += 36) {
    for (const s of [-1, 1]) {
      const y = 30 + ((li % 2) * 40);
      const x = s * (HALL.xMax - 1.6);
      lampHousings.push({ p: [x, y, z] });
      lampLenses.push({ p: [x - s * 0.55, y, z], r: [0, s * Math.PI / 2, 0] });
      if ((li % 3) === 0) lampLights.push([x - s * 3, y - 2, z]);
      li++;
    }
  }
  g.add(instanced(new THREE.BoxGeometry(1.8, 1.2, 1.0), M.steelDark, lampHousings));
  M.lampLens.side = THREE.DoubleSide;
  g.add(instanced(new THREE.PlaneGeometry(1.4, 0.8), M.lampLens, lampLenses));
  for (const [x, y, z] of lampLights.slice(0, 5)) {
    const pl = new THREE.PointLight(0xffc27d, 26, 70, 1.9);
    pl.position.set(x, y, z);
    g.add(pl);
  }

  /* --------------------------- machinery bases --------------------------- */
  const machine = (x, z, ry) => {
    const mg = new THREE.Group();
    const parts = [];
    const base = new THREE.BoxGeometry(18, 3.4, 11); base.translate(0, 1.7, 0); parts.push(base);
    const drum = new THREE.CylinderGeometry(4.2, 4.2, 15, 48); drum.rotateZ(Math.PI / 2); drum.translate(0, 7.6, 0); parts.push(drum);
    const vcol = new THREE.CylinderGeometry(2.4, 2.8, 9, 36); vcol.translate(-6, 7.5, 0); parts.push(vcol);
    const vcol2 = new THREE.CylinderGeometry(1.6, 1.9, 12, 32); vcol2.translate(6.4, 9, 0); parts.push(vcol2);
    const housing = new THREE.Mesh(mergeGeometries(parts, false), M.steelMachine);
    housing.castShadow = housing.receiveShadow = true;
    mg.add(housing);
    const accent = new THREE.Mesh(new THREE.BoxGeometry(18.4, 1.0, 11.4), M.steelRed);
    accent.position.y = 3.6;
    mg.add(accent);
    // pipes off the machine
    mg.add(strut(new THREE.Vector3(7, 12, 0), new THREE.Vector3(7, 26, -6), 0.5, M.pipe));
    mg.add(strut(new THREE.Vector3(-6, 12, 0), new THREE.Vector3(-9, 22, 5), 0.4, M.pipeRust));
    // gauge cluster
    const gauge = new THREE.Mesh(new THREE.CylinderGeometry(0.9, 0.9, 0.4, 20), M.lampLens);
    gauge.rotation.x = Math.PI / 2;
    gauge.position.set(2, 8.5, 4.4);
    mg.add(gauge);
    mg.position.set(x, 0, z);
    mg.rotation.y = ry;
    return mg;
  };
  g.add(machine(74, -18, -0.4));
  g.add(machine(82, -104, 0.5));

  /* ------------------------- giant vertical risers ----------------------- */
  for (const [x, z] of [[-104, -150], [104, -52], [-104, -40]]) {
    const s = Math.sign(x);
    const pipe = new THREE.Mesh(new THREE.CylinderGeometry(2.6, 2.6, 268, 40), M.pipeRust);
    pipe.position.set(x, 134, z);
    pipe.castShadow = true;
    g.add(pipe);
    // flange rings
    const rings = [];
    for (let y = 14; y < 260; y += 26) rings.push({ p: [x, y, z] });
    g.add(instanced(new THREE.CylinderGeometry(3.0, 3.0, 1.0, 40), M.steelDark, rings));
    // wall ties
    for (const y of [40, 120, 200]) {
      g.add(strut(new THREE.Vector3(x, y, z), new THREE.Vector3(s * (HALL.xMax - 1), y, z), 0.35, M.steelDark));
    }
  }

  return { group: g, beaconMat };
}