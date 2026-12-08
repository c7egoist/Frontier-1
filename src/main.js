import * as THREE from 'three';
import { OrbitControls } from 'three/examples/jsm/controls/OrbitControls.js';
import { EffectComposer } from 'three/examples/jsm/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/examples/jsm/postprocessing/RenderPass.js';
import { UnrealBloomPass } from 'three/examples/jsm/postprocessing/UnrealBloomPass.js';
import { OutputPass } from 'three/examples/jsm/postprocessing/OutputPass.js';
import { SPECIES, WORLD } from './species.js';
import { Fish } from './fish.js';
import { Simulation } from './behavior.js';
import { createEnvironment } from './environment.js';
import { initUI } from './ui.js';

/* ============================ renderer ============================ */
// ?lite = reduced quality for software-rendered / headless QA
export const LITE = new URLSearchParams(location.search).has('lite');

const canvas = document.getElementById('scene');
const renderer = new THREE.WebGLRenderer({
  canvas,
  antialias: !LITE,
  powerPreference: 'high-performance',
});
renderer.setPixelRatio(LITE ? 1 : Math.min(window.devicePixelRatio, 2));
renderer.setSize(window.innerWidth, window.innerHeight);
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFSoftShadowMap;
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 0.92;

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x05243a);

const camera = new THREE.PerspectiveCamera(
  48,
  window.innerWidth / window.innerHeight,
  0.1,
  260
);
camera.position.set(0.5, 7.5, 19);

const controls = new OrbitControls(camera, canvas);
controls.enableDamping = true;
controls.dampingFactor = 0.06;
controls.minDistance = 2.2;
controls.maxDistance = 48;
controls.maxPolarAngle = Math.PI * 0.495;
controls.target.set(0, 4.8, 0);

/* ========================= post-processing ======================== */
const composer = new EffectComposer(renderer);
composer.addPass(new RenderPass(scene, camera));
if (!LITE) {
  composer.addPass(
    new UnrealBloomPass(
      new THREE.Vector2(window.innerWidth, window.innerHeight),
      0.22,
      0.75,
      1.08
    )
  );
}
composer.addPass(new OutputPass());

/* ========================== app state ============================= */
window.__scene = scene;
window.__camera = camera;

const app = {
  paused: false,
  timeScale: 1,
  labelsOn: false,
  focus: null,
  hover: null,
  camAnim: null,
  ready: false,
};

const HOME_TARGET = new THREE.Vector3(0, 4.8, 0);
const OVERVIEW_POS = new THREE.Vector3(0.5, 7.5, 19);

let fishes = [];
let sim = null;
let env = null;
const pickList = [];

/* ============================= UI ================================= */
const ui = initUI({
  onSelect(id) {
    const f = fishes.find((x) => x.sp.id === id);
    if (f) focusOn(f);
  },
  onPause(p) {
    app.paused = p;
  },
  onBehavior(b) {
    app.behaviorOn = b;
    if (sim) sim.enabled = b;
  },
  onLabels(l) {
    app.labelsOn = l;
    ui.setLabels(l);
  },
  onOverview() {
    releaseFocus();
    app.camAnim = OVERVIEW_POS.clone();
  },
  onSpeed(v) {
    app.timeScale = v;
  },
  onRelease() {
    releaseFocus();
  },
});
ui.setLabels(false);

function focusOn(f) {
  app.focus = f;
  ui.setActive(f.sp.id);
  ui.showInfo(f.sp, `individual ${f.index + 1} · ${f.state}`);
  // cinematic glide to a close vantage point on the fish
  const L = f.sp.shape.L;
  const dist = THREE.MathUtils.clamp(L * 2.9 + 1.2, 4.6, 11.5);
  const dir = camera.position.clone().sub(f.group.position);
  if (dir.lengthSq() < 1e-4) dir.set(0, 0.3, 1);
  dir.normalize().multiplyScalar(dist);
  const dest = f.group.position.clone().add(dir);
  dest.y = Math.min(
    Math.max(dest.y, f.group.position.y + L * 0.6),
    WORLD.yMax + 2
  );
  app.camAnim = dest;
}
function releaseFocus() {
  app.focus = null;
  ui.setActive(null);
  ui.hideInfo();
}

/* ========================== textures ============================== */
const manager = new THREE.LoadingManager();
const loader = new THREE.TextureLoader(manager);
const assets = new Map();

const paths = [];
for (const sp of SPECIES) {
  if (sp.tex && !paths.includes(sp.tex)) paths.push(sp.tex);
  if (sp.finTex && !paths.includes(sp.finTex)) paths.push(sp.finTex);
}
manager.onProgress = (_url, loaded, total) => {
  ui.setLoad(Math.round((loaded / total) * 92), `texturing species ${loaded}/${total}…`);
};
manager.onLoad = () => {
  ui.setLoad(100, 'stocking the tank…');
  for (const tex of assets.values()) {
    tex.colorSpace = THREE.SRGBColorSpace;
    tex.anisotropy = Math.min(8, renderer.capabilities.getMaxAnisotropy());
  }
  // let the 100% bar breathe, then boot
  setTimeout(boot, 280);
};
manager.onError = (url) => {
  console.error('texture failed:', url);
};
for (const p of paths) {
  assets.set(p, loader.load(p));
}

/* ============================ boot ================================ */
function boot() {
  env = createEnvironment(scene, renderer);

  for (const sp of SPECIES) {
    for (let i = 0; i < sp.count; i++) {
      const f = new Fish(sp, i, assets);
      scene.add(f.group);
      fishes.push(f);
      pickList.push(...f.pickMeshes);
    }
  }

  sim = new Simulation(fishes);
  ui.setCount(fishes.length);
  app.ready = true;
  ui.hideLoader();
  requestAnimationFrame(tick);
}

/* ========================= interaction ============================ */
const raycaster = new THREE.Raycaster();
const pointer = new THREE.Vector2(-2, -2);
let pointerPx = { x: 0, y: 0 };
let downPx = null;
let hoverFrame = 0;

canvas.addEventListener('pointermove', (e) => {
  pointer.x = (e.clientX / window.innerWidth) * 2 - 1;
  pointer.y = -(e.clientY / window.innerHeight) * 2 + 1;
  pointerPx = { x: e.clientX, y: e.clientY };
  raycaster.setFromCamera(pointer, camera);
  if (sim) sim.cursorRay = raycaster.ray;
});
canvas.addEventListener('pointerleave', () => {
  if (sim) sim.cursorRay = null;
  app.hover = null;
  ui.hideTip();
});
canvas.addEventListener('pointerdown', (e) => {
  downPx = { x: e.clientX, y: e.clientY };
});
controls.addEventListener('start', () => {
  app.camAnim = null; // user grabbed the camera mid-glide
});
canvas.addEventListener('pointerup', (e) => {
  if (!downPx) return;
  const moved = Math.hypot(e.clientX - downPx.x, e.clientY - downPx.y);
  downPx = null;
  if (moved > 6) return; // was an orbit drag, not a click
  if (app.hover) focusOn(app.hover);
});
document.getElementById('infoClose'); // wired inside ui.js

function updateHover() {
  if (pointer.x < -1.5) return;
  raycaster.setFromCamera(pointer, camera);
  const hits = raycaster.intersectObjects(pickList, false);
  const f = hits.length ? hits[0].object.userData.fish : null;
  if (f !== app.hover) {
    app.hover = f;
    if (f) {
      ui.showTip(
        pointerPx.x,
        pointerPx.y,
        `${f.sp.name}<i>${f.state}</i>`
      );
      canvas.style.cursor = 'pointer';
    } else {
      ui.hideTip();
      canvas.style.cursor = '';
    }
  } else if (f) {
    ui.showTip(pointerPx.x, pointerPx.y, `${f.sp.name}<i>${f.state}</i>`);
  }
}

/* ============================ loop ================================ */
const clock = new THREE.Clock();
let simTime = 0;
let frames = 0;
let fpsAcc = 0;
const followTmp = new THREE.Vector3();

function tick() {
  requestAnimationFrame(tick);
  const rawDt = Math.min(clock.getDelta(), 0.05);
  const wall = clock.elapsedTime;
  const dt = app.paused ? 0 : rawDt * app.timeScale;
  simTime += dt;

  if (sim) sim.update(dt, simTime);
  if (env) env.update(rawDt, wall);

  /* camera follow / overview glide */
  if (app.focus) {
    followTmp.copy(app.focus.group.position);
    followTmp.y += 0.3;
    const before = controls.target.clone();
    controls.target.lerp(followTmp, 1 - Math.exp(-4 * rawDt));
    if (!app.camAnim) {
      // keep the user's orbit offset while the fish swims
      camera.position.add(controls.target.clone().sub(before));
    }
  } else {
    controls.target.lerp(HOME_TARGET, 1 - Math.exp(-1.6 * rawDt));
  }
  if (app.camAnim) {
    camera.position.lerp(app.camAnim, 1 - Math.exp(-2.6 * rawDt));
    if (camera.position.distanceTo(app.camAnim) < 0.15) app.camAnim = null;
  }
  controls.update();

  /* hover pick (every 3rd frame) */
  if (app.ready && ++hoverFrame % 3 === 0) updateHover();

  /* labels + follow text */
  if (app.labelsOn) ui.updateLabels(camera, fishes, window.innerWidth, window.innerHeight);
  if (app.focus && frames % 20 === 0) {
    ui.updateFollow(`individual ${app.focus.index + 1} · ${app.focus.state}`);
  }

  composer.render();

  /* fps chip */
  frames++;
  fpsAcc += rawDt;
  if (fpsAcc >= 0.5) {
    ui.setFps(String(Math.round(frames / fpsAcc)));
    frames = 0;
    fpsAcc = 0;
  }
}

/* =========================== resize =============================== */
window.addEventListener('resize', () => {
  const w = window.innerWidth;
  const h = window.innerHeight;
  camera.aspect = w / h;
  camera.updateProjectionMatrix();
  renderer.setSize(w, h);
  composer.setSize(w, h);
});
