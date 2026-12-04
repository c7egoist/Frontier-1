// Headless smoke test: stubs canvas/DOM, builds the entire scene graph in
// Node (no WebGL) and validates geometry, transforms and the GLB bake path.
// Usage: node scripts/smoke.mjs

/* ------------------------------ DOM stubs -------------------------------- */
function stubCtx() {
  const gradient = { addColorStop() {} };
  return new Proxy({}, {
    get(_t, prop) {
      if (prop === 'createLinearGradient' || prop === 'createRadialGradient' || prop === 'createPattern') {
        return () => gradient;
      }
      if (prop === 'measureText') return () => ({ width: 10 });
      if (prop === 'getImageData') return () => ({ data: new Uint8ClampedArray(4) });
      return (..._a) => undefined;
    },
    set() { return true; },
  });
}
const ctxStub = stubCtx();
globalThis.document = {
  createElement(tag) {
    if (tag === 'canvas') {
      return { width: 0, height: 0, style: {}, getContext: () => ctxStub };
    }
    return { style: {}, classList: { add() {}, remove() {}, toggle() {} }, addEventListener() {} };
  },
  getElementById: () => ({
    classList: { add() {}, remove() {}, toggle() {} },
    addEventListener() {},
    style: {},
    textContent: '',
    value: 'high',
    disabled: false,
  }),
};
globalThis.window = globalThis;
globalThis.self = globalThis;

/* ------------------------------ build scene ------------------------------ */
const THREE = await import('three');
const { createMaterials } = await import('../src/materials.js');
const { buildHall } = await import('../src/hall.js');
const { buildCatwalks } = await import('../src/catwalks.js');
const { buildCraneRails, buildCraneFor } = await import('../src/cranes.js');
const { makeVessel } = await import('../src/vessel.js');
const { buildGreebles } = await import('../src/greebles.js');
const { createDust, createShaft, createOrb } = await import('../src/effects.js');
const { mergeGeometries } = await import('three/addons/utils/BufferGeometryUtils.js');

const M = createMaterials(4);
const scene = new THREE.Scene();
scene.add(buildHall(M).group);
scene.add(buildCatwalks(M));
scene.add(buildCraneRails(M));
scene.add(buildGreebles(M));

const vesselSpecs = [
  { r: 13, len: 150, pos: [-58, 124, 14], dir: [-0.45, 0.80, 0.40], yaw: 0.5 },
  { r: 12, len: 140, pos: [28, 140, -60], dir: [0.35, 0.88, -0.30], yaw: -0.4 },
  { r: 12, len: 140, pos: [74, 120, -150], dir: [0.30, 0.85, -0.42], yaw: -0.7 },
];
const craneGroup = new THREE.Group();
scene.add(craneGroup);
for (const spec of vesselSpecs) {
  const v = makeVessel(M, { r: spec.r, len: spec.len });
  v.group.position.set(...spec.pos);
  v.group.quaternion.setFromUnitVectors(
    new THREE.Vector3(0, 1, 0), new THREE.Vector3(...spec.dir).normalize());
  v.group.rotateY(spec.yaw);
  scene.add(v.group);
  v.group.updateMatrixWorld(true);
  const px = spec.r + 4.2;
  const py = v.cradleY + 10.2;
  const a1 = v.group.localToWorld(new THREE.Vector3(px, py, 0));
  const a2 = v.group.localToWorld(new THREE.Vector3(-px, py, 0));
  craneGroup.add(buildCraneFor(M, [a1, a2]));
  console.log(`vessel r=${spec.r}: cradle anchors`,
    a1.toArray().map((n) => n.toFixed(1)).join(','), '|',
    a2.toArray().map((n) => n.toFixed(1)).join(','));
}
const dust = createDust(M.tx.glow);
scene.add(dust.points);
for (const s of [{ x: 14, z: -36 }, { x: -34, z: -120 }, { x: 58, z: -170 }, { x: -6, z: -210 }]) {
  scene.add(createShaft(s));
}
scene.add(createOrb(M.tx.glow).group);

/* ------------------------------ validation ------------------------------- */
let meshes = 0, instancedMeshes = 0, instances = 0, tris = 0, nan = 0;
const m4 = new THREE.Matrix4();
const v3 = new THREE.Vector3();
scene.traverse((o) => {
  if (o.isInstancedMesh) {
    instancedMeshes++;
    instances += o.count;
    for (let i = 0; i < o.count; i++) {
      o.getMatrixAt(i, m4);
      if (m4.elements.some((n) => !Number.isFinite(n))) nan++;
    }
  } else if (o.isMesh) {
    meshes++;
  }
  if (o.geometry) {
    const pos = o.geometry.attributes.position;
    if (pos) {
      if (o.isInstancedMesh) {
        tris += (o.geometry.index ? o.geometry.index.count : pos.count) / 3 * o.count;
      } else {
        tris += (o.geometry.index ? o.geometry.index.count : pos.count) / 3;
      }
      const step = Math.max(1, Math.floor(pos.count / 50));
      for (let i = 0; i < pos.count; i += step) {
        v3.fromBufferAttribute(pos, i);
        if (!Number.isFinite(v3.x + v3.y + v3.z)) nan++;
      }
    }
  }
});
console.log(`meshes=${meshes} instancedMeshes=${instancedMeshes} instances=${instances} ~triangles=${Math.round(tris)} NaN=${nan}`);

/* --------------------- export bake path (instanced→merged) ---------------- */
const clone = scene.clone(true);
const doomed = [];
clone.traverse((o) => { if (o.userData && o.userData.noExport) doomed.push(o); });
for (const o of doomed) o.parent && o.parent.remove(o);
const insts = [];
clone.traverse((o) => { if (o.isInstancedMesh) insts.push(o); });
let bakedTris = 0;
for (const im of insts) {
  const base = im.geometry.index ? im.geometry.toNonIndexed() : im.geometry;
  const geos = [];
  for (let i = 0; i < im.count; i++) {
    im.getMatrixAt(i, m4);
    geos.push(base.clone().applyMatrix4(m4));
  }
  const mergedGeo = mergeGeometries(geos, false);
  if (!mergedGeo) throw new Error('merge failed for an InstancedMesh');
  bakedTris += (mergedGeo.index ? mergedGeo.index.count : mergedGeo.attributes.position.count) / 3;
  const baked = new THREE.Mesh(mergedGeo, im.material);
  im.parent.add(baked);
  im.parent.remove(im);
}
console.log(`export bake: ${insts.length} instanced meshes → merged, +${Math.round(bakedTris)} tris, OK`);
if (nan > 0) { console.error('NaN detected in transforms/geometry'); process.exit(1); }
console.log('SMOKE OK');