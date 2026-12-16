// main.js — Utah Cliffs bootstrap + game glue.
// Modules: Terrain (level design data, heightfield, low-poly modelling,
// bridge/arch), Vehicle (cliff-driving arcade rig). Follow the checkpoints:
// up Serpent Mesa, across the narrow necks, take the UPPER branch at the
// Y-junction over the bridge, descend, and come home under the Grand Arch.

import * as THREE from 'three';
import {
  MESAS, ROUTES, BRIDGE, GRAND_ARCH, CHECKPOINTS,
  buildTerrainMesh, buildArch, buildBridge, buildProps,
  buildTunnels, buildRockFormations, TUNNELS,
  surfaceHeight, zoneAt,
} from './Terrain.js';
import { Vehicle } from './Vehicle.js';
import { AnimalHerd } from './Animals.js';

const app = document.getElementById('app');
const renderer = new THREE.WebGLRenderer({ antialias: true });
renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
renderer.setSize(window.innerWidth, window.innerHeight);
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFSoftShadowMap;
app.appendChild(renderer.domElement);

const scene = new THREE.Scene();
scene.background = new THREE.Color(0xeaa06a);
scene.fog = new THREE.Fog(0xe8a068, 180, 720);
const camera = new THREE.PerspectiveCamera(62, window.innerWidth / window.innerHeight, 0.1, 1200);
camera.position.set(-280, 12, 290);

// Desert sun + sky bounce.
const sun = new THREE.DirectionalLight(0xffe3b3, 2.6);
sun.castShadow = true;
sun.shadow.mapSize.set(2048, 2048);
sun.shadow.camera.left = -130; sun.shadow.camera.right = 130;
sun.shadow.camera.top = 130; sun.shadow.camera.bottom = -130;
sun.shadow.camera.far = 420;
sun.shadow.bias = -0.0006;
scene.add(sun, sun.target);
scene.add(new THREE.HemisphereLight(0xffd9a8, 0x8a4b28, 0.85));

// ── Level ────────────────────────────────────────────────────────────────────
scene.add(buildTerrainMesh());
buildBridge(scene);
buildProps(scene);
buildRockFormations(scene);   // Studio 3.0: fin wall, balanced rock, mushroom, spires, slot walls
buildTunnels(scene);          // Studio 3.0: Serpent Tunnel bore + Canyon Mouth arch tunnel
const herd = new AnimalHerd(scene); // Studio 3.0: bison walking the trail network
const archMat = new THREE.MeshStandardMaterial({ color: 0xb4653a, flatShading: true, roughness: 0.96 });
const grandArch = buildArch(GRAND_ARCH, archMat);
grandArch.position.set(GRAND_ARCH.x, surfaceHeight(GRAND_ARCH.x, GRAND_ARCH.z) - 0.4, GRAND_ARCH.z);
grandArch.rotation.y = GRAND_ARCH.rotY;
scene.add(grandArch);
// Second, purely scenic arch on the Arch Mesa skyline.
const windowArch = buildArch({ w: 22, h: 12, depth: 6 }, archMat);
windowArch.position.set(150, surfaceHeight(150, -190), -190);
windowArch.rotation.y = 0.6;
scene.add(windowArch);

// Checkpoint beacon (glowing ring + light shaft at the active checkpoint).
const beacon = new THREE.Group();
const ring = new THREE.Mesh(
  new THREE.TorusGeometry(7, 0.35, 8, 28),
  new THREE.MeshBasicMaterial({ color: 0xffc46b }));
ring.rotation.x = Math.PI / 2;
const shaft = new THREE.Mesh(
  new THREE.CylinderGeometry(6.6, 6.6, 60, 18, 1, true),
  new THREE.MeshBasicMaterial({ color: 0xffb056, transparent: true, opacity: 0.13, side: THREE.DoubleSide, depthWrite: false }));
shaft.position.y = 30;
beacon.add(ring, shaft);
scene.add(beacon);

// Spawn faces the approach road (toward -x/+x run to Serpent Mesa).
const SPAWN = { x: -265, z: 265, heading: Math.atan2(85, -15) };
const car = new Vehicle(scene, SPAWN.x, SPAWN.z, SPAWN.heading);

// ── Input ────────────────────────────────────────────────────────────────────
const keys = {};
let freeCam = false;
const el = (id) => document.getElementById(id);
const hudZone = el('hudZone'), hudCp = el('hudCp'), hudNext = el('hudNext'), hudAlt = el('hudAlt'),
  hudSpeed = el('hudSpeed'), hudTime = el('hudTime'), hudBest = el('hudBest'),
  cpToast = el('cpToast'), banner = el('banner'), bannerText = el('bannerText'), designPanel = el('design');
window.addEventListener('keydown', (e) => {
  keys[e.code] = true;
  if (e.code === 'KeyR') respawn();
  if (e.code === 'KeyF') freeCam = !freeCam;
  if (e.code === 'KeyM') designPanel.style.display = designPanel.style.display === 'none' ? '' : 'none';
  if (['ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight', 'Space'].includes(e.code)) e.preventDefault();
});
window.addEventListener('keyup', (e) => { keys[e.code] = false; });
window.addEventListener('resize', () => {
  camera.aspect = window.innerWidth / window.innerHeight;
  camera.updateProjectionMatrix();
  renderer.setSize(window.innerWidth, window.innerHeight);
});
const readInput = () => ({
  throttle: (keys.KeyW || keys.ArrowUp) ? 1 : 0,
  brake: (keys.KeyS || keys.ArrowDown) ? 1 : 0,
  steer: ((keys.KeyD || keys.ArrowRight) ? 1 : 0) - ((keys.KeyA || keys.ArrowLeft) ? 1 : 0),
  handbrake: !!keys.Space,
});

// ── Run state ────────────────────────────────────────────────────────────────
let cpIndex = 1;                     // CHECKPOINTS[0] is the start line
let lastCp = { ...SPAWN };
let runTime = 0, bestLap = null, finished = false;
let toastTimer = null;
try { bestLap = JSON.parse(localStorage.getItem('utah-best') || 'null'); } catch { bestLap = null; }

function toast(msg) {
  cpToast.textContent = msg;
  cpToast.style.display = 'block';
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => { cpToast.style.display = 'none'; }, 2600);
}
function respawn() {
  car.reset(lastCp.x, lastCp.z, lastCp.heading ?? car.heading);
  finished = false;
  banner.style.display = 'none';
}
const fmtTime = (s) => `${Math.floor(s / 60)}:${(s % 60).toFixed(1).padStart(4, '0')}`;

// ── Minimap ──────────────────────────────────────────────────────────────────
const mm = el('minimap').getContext('2d');
const W2M = (x, z) => [98 + x * 0.215, 98 + z * 0.215];
function drawMinimap() {
  mm.clearRect(0, 0, 196, 196);
  mm.fillStyle = '#241206';
  mm.fillRect(0, 0, 196, 196);
  for (const m of MESAS) {
    const [cx, cy] = W2M(m.x, m.z);
    mm.beginPath();
    mm.ellipse(cx, cy, m.rx * 0.215, m.rz * 0.215, 0, 0, Math.PI * 2);
    mm.fillStyle = m.deco ? '#4a2c17' : '#7a4423';
    mm.fill();
  }
  mm.lineCap = 'round';
  for (const r of ROUTES) {
    mm.beginPath();
    r.pts.forEach(([x, z], i) => { const [px, py] = W2M(x, z); i ? mm.lineTo(px, py) : mm.moveTo(px, py); });
    mm.strokeStyle = '#e8b06a';
    mm.lineWidth = Math.max(1.4, r.width * 0.215);
    mm.stroke();
  }
  // Studio 3.0 trails (green, dashed) under the roads.
  for (const r of ROUTES.filter((q) => q.kind === 'trail')) {
    mm.beginPath();
    r.pts.forEach(([x, z], i) => { const [px, py] = W2M(x, z); i ? mm.lineTo(px, py) : mm.moveTo(px, py); });
    mm.strokeStyle = '#7fae5a'; mm.lineWidth = 2; mm.setLineDash([4, 3]); mm.stroke(); mm.setLineDash([]);
  }
  // Studio 3.0 tunnels (dark bore on the route).
  for (const tun of TUNNELS) {
    const route = ROUTES.find((q) => q.id === tun.route);
    if (!route) continue;
    mm.beginPath();
    route.pts.forEach(([x, z], i) => { const [px, py] = W2M(x, z); i ? mm.lineTo(px, py) : mm.moveTo(px, py); });
    mm.strokeStyle = '#2a1408'; mm.lineWidth = 4.5; mm.stroke();
  }
  // Bridge deck.
  mm.beginPath();
  const [ax, ay] = W2M(BRIDGE.ax, BRIDGE.az), [bx, by] = W2M(BRIDGE.bx, BRIDGE.bz);
  mm.moveTo(ax, ay); mm.lineTo(bx, by);
  mm.strokeStyle = '#ffd9a8'; mm.lineWidth = 3; mm.stroke();
  // Checkpoints.
  CHECKPOINTS.forEach((cp, i) => {
    const [px, py] = W2M(cp.x, cp.z);
    mm.beginPath(); mm.arc(px, py, i === cpIndex ? 4 : 2.2, 0, Math.PI * 2);
    mm.fillStyle = i === cpIndex ? '#ffc46b' : i < cpIndex ? '#7fae5a' : '#8a6a4a';
    mm.fill();
  });
  // Car arrow.
  const [cx, cy] = W2M(car.x, car.z);
  const f = car.forward();
  mm.save();
  mm.translate(cx, cy);
  mm.rotate(Math.atan2(f.x, -f.z) + Math.PI);
  mm.beginPath(); mm.moveTo(0, -6); mm.lineTo(4, 5); mm.lineTo(-4, 5); mm.closePath();
  mm.fillStyle = '#fff';
  mm.fill();
  mm.restore();
}

// ── Main loop ────────────────────────────────────────────────────────────────
const clock = new THREE.Clock();
const camPos = new THREE.Vector3(SPAWN.x - 10, 10, SPAWN.z + 14);
let elapsed = 0;

function frame() {
  requestAnimationFrame(frame);
  const dt = Math.min(clock.getDelta(), 0.05);
  elapsed += dt;
  if (!finished) { car.update(dt, readInput()); runTime += dt; }
  herd.update(dt, elapsed);

  // Checkpoint progression.
  const cp = CHECKPOINTS[cpIndex];
  if (cp && !finished) {
    const d = Math.hypot(car.x - cp.x, car.z - cp.z);
    if (d < cp.r && Math.abs(car.y - surfaceHeight(cp.x, cp.z)) < 14) {
      lastCp = { x: car.x, z: car.z, heading: car.heading };
      toast(`CHECKPOINT ${cpIndex}/${CHECKPOINTS.length - 1} — ${cp.name}`);
      cpIndex++;
      if (cpIndex >= CHECKPOINTS.length) {
        finished = true;
        if (!bestLap || runTime < bestLap) {
          bestLap = runTime;
          try { localStorage.setItem('utah-best', JSON.stringify(bestLap)); } catch {}
        }
        bannerText.innerHTML = `Full cliff network in <b>${fmtTime(runTime)}</b> · Best <b>${fmtTime(bestLap)}</b><br>Press <b>R</b> to run it again.`;
        banner.style.display = 'block';
        cpIndex = 1; runTime = 0; lastCp = { ...SPAWN };
      }
    }
  }
  const active = CHECKPOINTS[Math.min(cpIndex, CHECKPOINTS.length - 1)];
  beacon.position.set(active.x, surfaceHeight(active.x, active.z) + 0.6, active.z);
  ring.rotation.z = elapsed * 0.8;
  beacon.visible = !finished;

  // Sun follows the car so shadows stay crisp everywhere.
  sun.position.set(car.x + 70, car.y + 110, car.z + 35);
  sun.target.position.set(car.x, car.y, car.z);

  // Camera.
  const fwd = car.forward();
  let desired, look;
  if (freeCam) {
    const a = elapsed * 0.12;
    desired = new THREE.Vector3(car.x + Math.sin(a) * 26, car.y + 13, car.z + Math.cos(a) * 26);
    look = new THREE.Vector3(car.x, car.y + 1.5, car.z);
  } else {
    desired = new THREE.Vector3(car.x - fwd.x * 9.5, car.y + 4.1 - Math.min(0, car.vy) * 0.12, car.z - fwd.z * 9.5);
    look = new THREE.Vector3(car.x + fwd.x * 8, car.y + 1.2, car.z + fwd.z * 8);
  }
  camPos.lerp(desired, 1 - Math.exp(-4.0 * dt));
  camera.position.copy(camPos);
  camera.lookAt(look);
  const targetFov = 62 + Math.min(10, Math.abs(car.speed) * 0.3);
  camera.fov += (targetFov - camera.fov) * Math.min(1, dt * 3);
  camera.updateProjectionMatrix();

  // HUD.
  hudZone.textContent = zoneAt(car.x, car.z);
  hudCp.textContent = `${Math.min(cpIndex, CHECKPOINTS.length - 1)} / ${CHECKPOINTS.length - 1}`;
  hudNext.textContent = active.name.split('·')[0].trim();
  hudAlt.textContent = `${Math.round(car.y)} m`;
  hudSpeed.textContent = `${Math.floor(Math.abs(car.speed) * 3.6)} km/h`;
  hudTime.textContent = fmtTime(runTime);
  hudBest.textContent = bestLap ? fmtTime(bestLap) : '—';
  drawMinimap();

  renderer.render(scene, camera);
}
frame();
