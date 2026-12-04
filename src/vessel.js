// The hero asset: NordexStahl "titan-class" heavy lift vessel.
// Built along local +Y (tail at -L/2, nose at +L/2) with dense segments,
// lathe-profiled nose/engine bells, swept fins, panel-line hull, decals.
import * as THREE from 'three';
import { instanced, merged, strut } from './helpers.js';

export function makeVessel(M, { r = 13, len = 150, serial = true } = {}) {
  const g = new THREE.Group();
  g.name = 'lift-vessel';

  /* ------------------------------- hull ---------------------------------- */
  const hull = new THREE.Mesh(new THREE.CylinderGeometry(r, r, len, 96, 1, false), M.hull);
  hull.castShadow = true;
  hull.receiveShadow = true;
  g.add(hull);

  /* --------------------------- nose (ogive lathe) ------------------------ */
  const noseLen = r * 2.1;
  const pts = [];
  const N = 26;
  for (let i = 0; i <= N; i++) {
    const t = i / N;
    const rad = r * Math.sqrt(Math.max(0.0001, 1 - t * t * 0.94));
    pts.push(new THREE.Vector2(rad, t * noseLen));
  }
  const nose = new THREE.Mesh(new THREE.LatheGeometry(pts, 96), M.hullNose);
  nose.position.y = len / 2;
  nose.castShadow = true;
  g.add(nose);
  // tip probe
  const probe = new THREE.Mesh(new THREE.CylinderGeometry(r * 0.05, r * 0.14, r * 0.7, 24), M.hullDark);
  probe.position.y = len / 2 + noseLen + r * 0.28;
  g.add(probe);
  const tip = new THREE.Mesh(new THREE.SphereGeometry(r * 0.09, 20, 14), M.lampLens);
  tip.position.y = len / 2 + noseLen + r * 0.66;
  g.add(tip);

  /* ------------------------------ tail end ------------------------------- */
  const skirt = new THREE.Mesh(new THREE.CylinderGeometry(r, r * 1.16, 7, 96, 1, true), M.hullDark);
  skirt.position.y = -len / 2 - 3.5;
  skirt.castShadow = true;
  g.add(skirt);
  const tailPlate = new THREE.Mesh(new THREE.CircleGeometry(r * 1.16, 64), M.engine);
  tailPlate.rotation.x = Math.PI / 2;
  tailPlate.position.y = -len / 2 - 7;
  g.add(tailPlate);

  // engine bells — one center + three around, lathe nozzles
  const bellProfile = [];
  const bellPts = [
    [0.30, 0.0], [0.42, 0.35], [0.34, 1.1], [0.52, 2.4],
    [0.86, 3.9], [1.28, 5.2], [1.52, 6.1], [1.58, 6.6],
  ];
  for (const [px, py] of bellPts) bellProfile.push(new THREE.Vector2(px, py));
  const bellGeo = new THREE.LatheGeometry(bellProfile, 48);
  const bellInnerGeo = new THREE.LatheGeometry(
    bellProfile.map((p) => new THREE.Vector2(p.x * 0.86, p.y)), 48);

  const bells = new THREE.Group();
  const addBell = (scale, x, z) => {
    const outer = new THREE.Mesh(bellGeo, M.engine);
    outer.scale.setScalar(scale);
    outer.rotation.x = Math.PI; // point downward
    outer.position.set(x, -len / 2 - 6.4, z);
    outer.castShadow = true;
    bells.add(outer);
    const inner = new THREE.Mesh(bellInnerGeo, M.engineInner);
    inner.scale.setScalar(scale);
    inner.rotation.x = Math.PI;
    inner.position.set(x, -len / 2 - 6.4, z);
    bells.add(inner);
  };
  addBell(1.5, 0, 0);
  for (let i = 0; i < 3; i++) {
    const a = (i / 3) * Math.PI * 2 + 0.5;
    addBell(0.95, Math.cos(a) * r * 0.58, Math.sin(a) * r * 0.58);
  }
  g.add(bells);

  /* -------------------------------- fins --------------------------------- */
  const finShape = new THREE.Shape();
  finShape.moveTo(0, -9);
  finShape.lineTo(0, 9);
  finShape.quadraticCurveTo(r * 0.5, 7.5, r * 0.82, 2.5);
  finShape.lineTo(r * 0.82, -3.5);
  finShape.quadraticCurveTo(r * 0.45, -7.5, 0, -9);
  const finGeo = new THREE.ExtrudeGeometry(finShape, {
    depth: 1.1, bevelEnabled: true, bevelThickness: 0.3, bevelSize: 0.3,
    bevelSegments: 3, curveSegments: 20,
  });
  finGeo.translate(0, 0, -0.55);
  for (let i = 0; i < 4; i++) {
    const a = (i / 4) * Math.PI * 2 + Math.PI / 4;
    const holder = new THREE.Group();
    holder.rotation.y = a;
    const fin = new THREE.Mesh(finGeo, M.hull);
    fin.position.x = r - 0.6;
    fin.castShadow = true;
    holder.add(fin);
    holder.position.y = -len / 2 + 12;
    g.add(holder);
  }

  /* --------------------------- hull furniture ---------------------------- */
  // stiffener rings
  const ringYs = [-0.34, -0.12, 0.10, 0.30, 0.44];
  const rings = ringYs.map((f) => {
    const t = new THREE.TorusGeometry(r + 0.14, 0.3, 12, 96);
    t.rotateX(Math.PI / 2);
    t.translate(0, f * len, 0);
    return t;
  });
  g.add(merged(rings, M.hullDark));

  // black banding
  for (const f of [-0.26, 0.22]) {
    const band = new THREE.Mesh(new THREE.CylinderGeometry(r + 0.04, r + 0.04, 2.6, 96, 1, true), M.hullDark);
    band.position.y = f * len;
    g.add(band);
  }

  // external conduits running the length of the hull
  const conduits = [];
  for (const a of [0.5, 2.6, 4.6]) {
    const cx = Math.cos(a) * (r + 0.42);
    const cz = Math.sin(a) * (r + 0.42);
    const c = new THREE.CylinderGeometry(0.3, 0.3, len * 0.82, 12);
    c.translate(cx, 0, cz);
    conduits.push(c);
  }
  g.add(merged(conduits, M.pipe));

  // conduit clamps + hull greebles (instanced)
  const clamps = [];
  for (let y = -len * 0.38; y <= len * 0.38; y += 9) {
    for (const a of [0.5, 2.6, 4.6]) {
      clamps.push({
        p: [Math.cos(a) * (r + 0.28), y, Math.sin(a) * (r + 0.28)],
        r: [0, -a, 0],
      });
    }
  }
  g.add(instanced(new THREE.BoxGeometry(0.5, 0.9, 1.3), M.hullDark, clamps));

  const greebles = [];
  let seed = 7;
  const rand = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  for (let i = 0; i < 110; i++) {
    const a = rand() * Math.PI * 2;
    const y = (rand() - 0.5) * len * 0.86;
    if (Math.abs(y) < 8) continue;
    const s = 0.6 + rand() * 1.6;
    greebles.push({
      p: [Math.cos(a) * (r + 0.25), y, Math.sin(a) * (r + 0.25)],
      r: [0, -a + Math.PI / 2, 0],
      s: [s, 0.5 + rand(), 0.5 + rand() * 1.4],
    });
  }
  g.add(instanced(new THREE.BoxGeometry(1, 1, 1), M.hullDark, greebles));

  /* ------------------------------- decals -------------------------------- */
  const logoWrap = new THREE.Mesh(
    new THREE.CylinderGeometry(r + 0.07, r + 0.07, len * 0.20, 96, 1, true), M.decalLogo);
  logoWrap.position.y = len * 0.10;
  logoWrap.renderOrder = 2;
  g.add(logoWrap);

  if (serial) {
    const serialWrap = new THREE.Mesh(
      new THREE.CylinderGeometry(r + 0.07, r + 0.07, len * 0.085, 96, 1, true), M.decalSerial);
    serialWrap.position.y = len * 0.335;
    serialWrap.renderOrder = 2;
    g.add(serialWrap);
  }

  /* ------------------------------ cradle ring ---------------------------- */
  const cradleY = -len * 0.05;
  const cradle = new THREE.Group();
  const arc = new THREE.Mesh(
    new THREE.TorusGeometry(r + 0.9, 1.15, 14, 64, Math.PI * 1.35), M.steelMachine);
  arc.rotation.x = Math.PI / 2;
  arc.rotation.z = Math.PI * 0.82;
  arc.castShadow = true;
  cradle.add(arc);
  const beam = new THREE.Mesh(new THREE.BoxGeometry(r * 2 + 11, 1.7, 1.9), M.steelMachine);
  beam.castShadow = true;
  cradle.add(beam);
  for (const s of [-1, 1]) {
    const plate = new THREE.Mesh(new THREE.BoxGeometry(1.4, 11, 2.6), M.steelDark);
    plate.position.set(s * (r + 4.2), 5.2, 0);
    plate.castShadow = true;
    cradle.add(plate);
  }
  cradle.position.y = cradleY;
  g.add(cradle);

  // lifting lugs near the nose (secondary sling points)
  for (const s of [-1, 1]) {
    const lug = new THREE.Mesh(new THREE.TorusGeometry(1.4, 0.4, 10, 24, Math.PI), M.steelDark);
    lug.position.set(s * (r - 0.4), len * 0.30, 0);
    lug.rotation.z = s > 0 ? -Math.PI / 2 : Math.PI / 2;
    g.add(lug);
  }

  return { group: g, cradleY, radius: r, len };
}