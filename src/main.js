// ---------------------------------------------------------------------------
// main.js — scene bootstrap: renderer, lighting, environment, web system,
// spiders, GUI, camera presets, render loop, debug hooks for headless QA.
// ---------------------------------------------------------------------------
import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { Environment } from './env/environment.js';
import { makeSilkFibreSet, makeSpiderTextures, makeDebrisTexture } from './env/textures.js';
import { WebSystem, PARAM_DEFAULTS } from './web/webSystem.js';
import { silkUniforms } from './web/silkMaterial.js';
import { SpiderManager } from './spider/spiderManager.js';
import { buildGUI } from './ui/gui.js';

const canvas = document.getElementById('view');

const renderer = new THREE.WebGLRenderer({
  canvas, antialias: true, powerPreference: 'high-performance',
});
renderer.setPixelRatio(Math.min(window.devicePixelRatio, 1.75));
renderer.setSize(window.innerWidth, window.innerHeight);
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFShadowMap;
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.22;

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x0b0d10);
scene.fog = new THREE.FogExp2(0x0d0f13, 0.017);

const camera = new THREE.PerspectiveCamera(50, window.innerWidth / window.innerHeight, 0.05, 80);
camera.position.set(5.9, 3.4, 7.2);

const controls = new OrbitControls(camera, canvas);
controls.target.set(0.7, 0.35, 0.55);
controls.enableDamping = true;
controls.dampingFactor = 0.06;
controls.maxPolarAngle = Math.PI * 0.92;
controls.minDistance = 0.4;
controls.maxDistance = 22;

// ------------------------------------------------------------------ lights
const sun = new THREE.DirectionalLight(0xfff1dc, 3.1);
sun.position.set(6.5, 9.5, 5.0);
sun.castShadow = true;
sun.shadow.mapSize.set(2048, 2048);
sun.shadow.camera.left = -9; sun.shadow.camera.right = 9;
sun.shadow.camera.top = 9; sun.shadow.camera.bottom = -9;
sun.shadow.camera.near = 1; sun.shadow.camera.far = 30;
sun.shadow.bias = -0.0004;
sun.shadow.normalBias = 0.025;
sun.shadow.radius = 4;
scene.add(sun);
scene.add(sun.target);

const hemi = new THREE.HemisphereLight(0xa8bede, 0x4a4034, 1.05);
scene.add(hemi);

const rim = new THREE.DirectionalLight(0xaec6f2, 1.35);
rim.position.set(-5, 4.5, -7);
scene.add(rim);

const fill = new THREE.AmbientLight(0x232833, 0.85);
scene.add(fill);

// ------------------------------------------------------------- environment
const SEED = 20260;
const env = new Environment(SEED);
scene.add(env.build());

// ------------------------------------------------------- procedural textures
const silkFibre = makeSilkFibreSet(SEED ^ 0x51);
const spiderTex = makeSpiderTextures(SEED ^ 0x57);
const debrisTex = makeDebrisTexture(SEED ^ 0x59);
const fibreTex = { alphaMap: silkFibre.alphaMap, map: silkFibre.map, debris: debrisTex };

// ------------------------------------------------------------- web system
const webSystem = new WebSystem(env, fibreTex);
scene.add(webSystem.group);

const spiderManager = new SpiderManager(scene, webSystem, spiderTex);

// -------------------------------------------------------------- app state
const params = Object.assign({}, PARAM_DEFAULTS);

let regenTimer = 0;
const app = {
  params,
  webSystem,
  spiderManager,
  ready: false,
  scheduleRegen() {
    clearTimeout(regenTimer);
    regenTimer = setTimeout(() => app.regenerate(), 90);
  },
  regenerate() {
    const t0 = performance.now();
    const stats = webSystem.generate(params);
    spiderManager.populate(params.spiderCount);
    stats.genMs = Math.round(performance.now() - t0);
    app.applyMaterial();
    updateStats(stats);
    app.lastStats = stats;
    app.ready = true;
  },
  applyMaterial() {
    webSystem.applyMaterialParams(params);
  },
  respopulateSpiders() {
    spiderManager.populate(params.spiderCount);
  },
  setPreset(name) {
    let P = PRESETS[name];
    if (!P) return;
    let toP = new THREE.Vector3(...P.pos);
    let toT = new THREE.Vector3(...P.target);
    if (name === 'under') {
      // dynamically frame a spider hanging beneath a sheet
      const u = spiderManager.spiders.find((s) => s.kind === 'under')
        || spiderManager.spiders[0];
      if (u) {
        const p = u.root.position.clone();
        toT.copy(p).add(new THREE.Vector3(0, 0.1, 0));
        toP.copy(p).add(new THREE.Vector3(0.7, -0.75, 0.75));
      }
    }
    camTween = {
      t: 0,
      fromP: camera.position.clone(), fromT: controls.target.clone(),
      toP, toT,
    };
  },
  cameraState: () => ({ tweening: !!camTween, t: camTween ? camTween.t : 1 }),
  window,
};
window.__APP = app;
// debug handles for headless QA
window.__DBG = { THREE, scene, camera, renderer, controls, sun, hemi };

// ----------------------------------------------------------------- presets
const PRESETS = {
  overview: { pos: [5.9, 3.4, 7.2], target: [0.7, 0.35, 0.55] },
  funnel: { pos: [1.5, 2.7, 3.2], target: [1.15, -0.7, 1.03] },
  top: { pos: [1.15, 3.8, 1.45], target: [1.15, -0.6, 1.02] },
  drape: { pos: [-2.2, 2.7, 4.1], target: [-0.3, 1.2, 0.3] },
  cavity: { pos: [-1.6, 2.7, -1.4], target: [-2.1, 1.9, -5.0] },
  under: { pos: [1.4, 0.8, 4.0], target: [-0.5, 1.2, 0.2] },
};
let camTween = null;

// --------------------------------------------------------------------- GUI
buildGUI(app);

function updateStats(s) {
  const el = document.getElementById('hud');
  if (!el) return;
  const t = s.strands;
  el.innerHTML =
    `strands <b>${(t.structural + t.fine + t.fuzz).toLocaleString()}</b> ` +
    `(struct ${t.structural} · fine ${t.fine} · fuzz ${t.fuzz})<br>` +
    `sheets <b>${s.sheets}</b> · funnels <b>${s.funnels}</b> · anchors <b>${s.anchors}</b><br>` +
    `indexed: ${s.hashSegments} segments · ${s.hashTris} triangles<br>` +
    `generated in <b>${s.genMs} ms</b>`;
}

// -------------------------------------------------------------------- loop
const clock = new THREE.Clock();
let elapsed = 0;

function animate() {
  requestAnimationFrame(animate);
  const dt = Math.min(clock.getDelta(), 0.06);
  elapsed += dt;

  if (app.ready) spiderManager.update(dt, params.spiderSpeed);
  silkUniforms.uTime.value = elapsed;

  if (camTween) {
    camTween.t = Math.min(1, camTween.t + dt * 1.4);
    const k = camTween.t < 0.5 ? 2 * camTween.t * camTween.t : 1 - Math.pow(-2 * camTween.t + 2, 2) / 2;
    camera.position.lerpVectors(camTween.fromP, camTween.toP, k);
    controls.target.lerpVectors(camTween.fromT, camTween.toT, k);
    if (camTween.t >= 1) camTween = null;
  }

  controls.update();
  renderer.render(scene, camera);
}

window.addEventListener('resize', () => {
  camera.aspect = window.innerWidth / window.innerHeight;
  camera.updateProjectionMatrix();
  renderer.setSize(window.innerWidth, window.innerHeight);
});

// kick off
app.regenerate();
animate();

// signal for headless QA
requestAnimationFrame(() => requestAnimationFrame(() => { window.__APP.ready = true; }));
