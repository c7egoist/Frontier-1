// MEGA PLANT // NordexStahl — interactive 3D reconstruction of the concept art.
import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { GLTFExporter } from 'three/addons/exporters/GLTFExporter.js';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';

import { createMaterials } from './materials.js';
import { buildHall } from './hall.js';
import { buildCatwalks } from './catwalks.js';
import { buildCraneRails, buildCraneFor } from './cranes.js';
import { makeVessel } from './vessel.js';
import { buildGreebles } from './greebles.js';
import { createDust, createShaft, createOrb, createComposer } from './effects.js';

/* ------------------------------- renderer -------------------------------- */
const app = document.getElementById('app');
const renderer = new THREE.WebGLRenderer({ antialias: true, powerPreference: 'high-performance' });
renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
renderer.setSize(window.innerWidth, window.innerHeight);
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFSoftShadowMap;
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.18;
app.appendChild(renderer.domElement);

/* --------------------------------- scene --------------------------------- */
const scene = new THREE.Scene();
scene.background = new THREE.Color(0x0a141d);
scene.fog = new THREE.FogExp2(0x0a141d, 0.0034);

const camera = new THREE.PerspectiveCamera(55, window.innerWidth / window.innerHeight, 0.5, 1500);
camera.position.set(26, 13, 92);

/* --------------------------------- lights -------------------------------- */
scene.add(new THREE.HemisphereLight(0x35505f, 0x0a0d10, 0.6));

const key = new THREE.DirectionalLight(0xcfe2f2, 2.3);
key.position.set(150, 290, 150);
key.target.position.set(-20, 40, -80);
key.castShadow = true;
key.shadow.mapSize.set(2048, 2048);
Object.assign(key.shadow.camera, { left: -230, right: 230, top: 280, bottom: -80, near: 40, far: 950 });
key.shadow.camera.updateProjectionMatrix();
key.shadow.bias = -0.00035;
key.shadow.normalBias = 0.9;
scene.add(key, key.target);

const rim = new THREE.DirectionalLight(0x5f93b8, 0.85);
rim.position.set(-160, 210, -230);
scene.add(rim);

// flickering weld glow under the near vessel's tail
const weld = new THREE.PointLight(0xff4a26, 90, 95, 1.8);
weld.position.set(-17, 52, -22);
scene.add(weld);

/* -------------------------------- content -------------------------------- */
const aniso = Math.min(8, renderer.capabilities.getMaxAnisotropy());
const M = createMaterials(aniso);

const hall = buildHall(M);
scene.add(hall.group);
scene.add(buildCatwalks(M));
scene.add(buildCraneRails(M));
scene.add(buildGreebles(M));

/* ------------------------- the three lift vessels ------------------------ */
const vesselSpecs = [
  { r: 13, len: 150, pos: [-58, 124, 14], dir: [-0.45, 0.80, 0.40], yaw: 0.5 },
  { r: 12, len: 140, pos: [28, 140, -60], dir: [0.35, 0.88, -0.30], yaw: -0.4 },
  { r: 12, len: 140, pos: [74, 120, -150], dir: [0.30, 0.85, -0.42], yaw: -0.7 },
];

const craneGroup = new THREE.Group();
craneGroup.name = 'cranes';
scene.add(craneGroup);

const vessels = [];
for (const spec of vesselSpecs) {
  const v = makeVessel(M, { r: spec.r, len: spec.len });
  v.group.position.set(...spec.pos);
  v.group.quaternion.setFromUnitVectors(
    new THREE.Vector3(0, 1, 0), new THREE.Vector3(...spec.dir).normalize());
  v.group.rotateY(spec.yaw);
  scene.add(v.group);
  v.group.updateMatrixWorld(true);

  // world-space hoist points on top of the cradle's hanger plates
  const px = spec.r + 4.2;
  const py = v.cradleY + 10.2;
  const a1 = v.group.localToWorld(new THREE.Vector3(px, py, 0));
  const a2 = v.group.localToWorld(new THREE.Vector3(-px, py, 0));
  craneGroup.add(buildCraneFor(M, [a1, a2]));
  vessels.push(v);
}

/* ------------------------------- atmosphere ------------------------------ */
const dust = createDust(M.tx.glow);
scene.add(dust.points);

const shafts = [
  { x: 14, z: -36, tilt: 0.05 },
  { x: -34, z: -120, tilt: -0.04 },
  { x: 58, z: -170, tilt: 0.06 },
  { x: -6, z: -210, tilt: -0.03 },
];
for (const s of shafts) scene.add(createShaft(s));

const orb = createOrb(M.tx.glow);
scene.add(orb.group);

/* --------------------------------- post ---------------------------------- */
const { composer, bloom } = createComposer(renderer, scene, camera);

/* -------------------------------- controls ------------------------------- */
const controls = new OrbitControls(camera, renderer.domElement);
controls.target.set(-8, 78, -40);
controls.enableDamping = true;
controls.dampingFactor = 0.06;
controls.minDistance = 8;
controls.maxDistance = 430;
controls.minPolarAngle = 0.05;
controls.maxPolarAngle = 1.53;
controls.update();

/* ----------------------------- cinematic mode ---------------------------- */
const cineCurve = new THREE.CatmullRomCurve3([
  new THREE.Vector3(30, 14, 96),
  new THREE.Vector3(92, 34, 40),
  new THREE.Vector3(88, 96, -66),
  new THREE.Vector3(12, 152, -172),
  new THREE.Vector3(-76, 112, -142),
  new THREE.Vector3(-96, 42, -8),
  new THREE.Vector3(-46, 12, 74),
], true, 'catmullrom', 0.5);
const cineFocus = new THREE.Vector3(-5, 88, -50);
let cine = false;
let cineT = 0;
const cineTarget = new THREE.Vector3();

function setCine(on) {
  cine = on;
  controls.enabled = !on;
  document.getElementById('btn-cine').classList.toggle('active', on);
  if (!on) {
    controls.target.copy(cineTarget.lengthSq() > 0 ? cineTarget : cineFocus);
    controls.update();
  }
  toast(on ? 'Cinematic flight — drag to take control' : 'Free orbit');
}

/* ---------------------------------- UI ----------------------------------- */
const $ = (id) => document.getElementById(id);
let toastTimer = 0;
function toast(msg, ms = 2600) {
  const el = $('toast');
  el.textContent = msg;
  el.classList.add('show');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => el.classList.remove('show'), ms);
}

$('btn-cine').addEventListener('click', () => setCine(!cine));

$('sel-quality').addEventListener('change', (e) => applyQuality(e.target.value));

function applyQuality(q) {
  if (q === 'low') {
    renderer.setPixelRatio(0.75);
    renderer.shadowMap.enabled = false;
    bloom.enabled = false;
  } else if (q === 'med') {
    renderer.setPixelRatio(Math.min(window.devicePixelRatio, 1.25));
    renderer.shadowMap.enabled = true;
    setShadowRes(1024);
    bloom.enabled = true;
  } else {
    renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
    renderer.shadowMap.enabled = true;
    setShadowRes(2048);
    bloom.enabled = true;
  }
  composer.setPixelRatio(renderer.getPixelRatio());
  scene.traverse((o) => { if (o.material) o.material.needsUpdate = true; });
  onResize();
}

function setShadowRes(n) {
  if (key.shadow.map) { key.shadow.map.dispose(); key.shadow.map = null; }
  key.shadow.mapSize.set(n, n);
}

/* ------------------------------- GLB export ------------------------------ */
async function exportGLB() {
  const btn = $('btn-export');
  if (btn.disabled) return;
  btn.disabled = true;
  toast('Baking .glb — instancing is merged, may take a moment…', 30000);
  // let the toast paint before the heavy synchronous work
  await new Promise((r) => setTimeout(r, 60));
  try {
    const clone = scene.clone(true);

    // strip atmosphere-only objects
    const doomed = [];
    clone.traverse((o) => { if (o.userData && o.userData.noExport) doomed.push(o); });
    for (const o of doomed) o.parent && o.parent.remove(o);

    // bake InstancedMeshes into static geometry for maximum compatibility
    const insts = [];
    clone.traverse((o) => { if (o.isInstancedMesh) insts.push(o); });
    const m4 = new THREE.Matrix4();
    for (const im of insts) {
      const base = im.geometry.index ? im.geometry.toNonIndexed() : im.geometry;
      const geos = [];
      for (let i = 0; i < im.count; i++) {
        im.getMatrixAt(i, m4);
        geos.push(base.clone().applyMatrix4(m4));
      }
      const baked = new THREE.Mesh(mergeGeometries(geos, false), im.material);
      baked.castShadow = im.castShadow;
      baked.receiveShadow = im.receiveShadow;
      im.parent.add(baked);
      im.parent.remove(im);
    }

    const exporter = new GLTFExporter();
    exporter.parse(clone, (buf) => {
      const blob = new Blob([buf], { type: 'model/gltf-binary' });
      const a = document.createElement('a');
      a.href = URL.createObjectURL(blob);
      a.download = 'nordexstahl-mega-plant.glb';
      a.click();
      setTimeout(() => URL.revokeObjectURL(a.href), 5000);
      toast(`Exported nordexstahl-mega-plant.glb · ${(blob.size / 1048576).toFixed(1)} MB`);
      btn.disabled = false;
    }, (err) => {
      console.error(err);
      toast('Export failed — check console');
      btn.disabled = false;
    }, { binary: true });
  } catch (err) {
    console.error(err);
    toast('Export failed — check console');
    btn.disabled = false;
  }
}
$('btn-export').addEventListener('click', exportGLB);

window.addEventListener('keydown', (e) => {
  if (e.key === 'c' || e.key === 'C') setCine(!cine);
  if (e.key === 'e' || e.key === 'E') exportGLB();
});

// handing control back mid-flight
renderer.domElement.addEventListener('pointerdown', () => { if (cine) setCine(false); });

/* -------------------------------- resize --------------------------------- */
function onResize() {
  camera.aspect = window.innerWidth / window.innerHeight;
  camera.updateProjectionMatrix();
  renderer.setSize(window.innerWidth, window.innerHeight);
  composer.setSize(window.innerWidth, window.innerHeight);
}
window.addEventListener('resize', onResize);

/* ------------------------------ render loop ------------------------------ */
const clock = new THREE.Clock();
let firstFrame = true;
let fpsAcc = 0, fpsN = 0, fpsChecked = false;

renderer.setAnimationLoop(() => {
  const dt = Math.min(clock.getDelta(), 0.05);
  const t = clock.elapsedTime;

  if (cine) {
    cineT = (cineT + dt * 0.0085) % 1;
    camera.position.copy(cineCurve.getPoint(cineT));
    cineTarget.set(
      cineFocus.x + Math.sin(t * 0.10) * 26,
      cineFocus.y + Math.sin(t * 0.07) * 12,
      cineFocus.z + Math.cos(t * 0.08) * 20);
    camera.lookAt(cineTarget);
  } else {
    controls.update();
  }

  dust.update(dt, t);
  orb.update(t);
  hall.beaconMat.emissiveIntensity = 2.2 + Math.sin(t * 2.6) * 1.9;
  weld.intensity = 90 * (0.78 + 0.16 * Math.sin(t * 12.7) + 0.09 * Math.sin(t * 31.4));

  composer.render();

  if (firstFrame) {
    firstFrame = false;
    document.getElementById('loader').classList.add('done');
    toast('Drag to explore the mega plant', 3400);
  }

  // one-shot auto quality drop on weak GPUs
  if (!fpsChecked) {
    fpsAcc += dt; fpsN++;
    if (fpsAcc > 4) {
      const fps = fpsN / fpsAcc;
      fpsChecked = true;
      if (fps < 30 && $('sel-quality').value === 'high') {
        $('sel-quality').value = 'med';
        applyQuality('med');
        toast('Lowered quality for smoother framerate', 3400);
      }
    }
  }
});