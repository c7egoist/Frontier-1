// Vehicle.js — arcade control vehicle for cliff driving (stand-in for the
// C++ ControlVehicle rig). Bicycle-lite with forward/lateral velocity split,
// plus elevation physics: it rides the analytic surface, pitches/rolls with
// the terrain, loses power on steep climbs, and goes airborne off cliff
// edges (gravity + landing) so narrow necks punish careless lines.

import * as THREE from 'three';
import { surfaceAt, surfaceHeight, roadAt } from './Terrain.js';

export class Vehicle {
  constructor(scene, x, z, heading) {
    this.x = x; this.z = z; this.heading = heading;
    this.vx = 0; this.vz = 0; this.speed = 0;
    this.y = surfaceHeight(x, z); this.vy = 0; this.grounded = true;
    this.steerVis = 0; this.wheelSpin = 0;
    this.pitch = 0; this.roll = 0;
    this.mesh = buildCarMesh();
    scene.add(this.mesh);
    this.updateMesh();
  }

  forward() { return { x: Math.sin(this.heading), z: Math.cos(this.heading) }; }

  update(dt, input) {
    const fwd = this.forward();
    let vF = this.vx * fwd.x + this.vz * fwd.z;
    let vLx = this.vx - vF * fwd.x, vLz = this.vz - vF * fwd.z;

    // Slope along the nose: climbing steep rock bleeds power, descending feeds it.
    const ahead = surfaceAt(this.x + fwd.x * 2.2, this.z + fwd.z * 2.2, this.y);
    const behind = surfaceAt(this.x - fwd.x * 2.2, this.z - fwd.z * 2.2, this.y);
    const slope = (ahead - behind) / 4.4;

    const accel = 13.5 * (this.grounded ? Math.max(0.25, 1 - Math.max(0, slope) * 1.15) : 0.15);
    const brake = 24.0, maxF = 29.0, maxR = 9.0;
    if (input.throttle > 0) vF += accel * input.throttle * dt * (vF < 0 ? 2.2 : 1.0);
    if (input.brake > 0) {
      if (vF > 0.4) vF -= brake * input.brake * dt;
      else vF = Math.max(-maxR, vF - 7.5 * input.brake * dt);
    }
    if (this.grounded) vF -= slope * 9.5 * dt;               // gravity pull on grades
    vF -= vF * 0.20 * dt + Math.sign(vF) * 0.35 * dt;
    if (Math.abs(vF) < 0.12 && input.throttle === 0 && input.brake === 0) vF = 0;
    vF = Math.max(-maxR, Math.min(maxF, vF));

    const steerTarget = input.steer * 0.58 / (1.0 + Math.abs(vF) * 0.045);
    this.steerVis += (steerTarget - this.steerVis) * Math.min(1, dt * 9);
    if (Math.abs(vF) > 0.05 && this.grounded) {
      const yawRate = (vF / 2.55) * Math.tan(this.steerVis) * (input.handbrake ? 1.25 : 1.0);
      this.heading -= yawRate * dt;
    }
    // Studio 3.0: the path network surface drives grip — paved tunnel floors
    // bite hardest, animal trails are looser dirt.
    const surf = roadAt(this.x, this.z);
    const surfGrip = surf && surf.d <= surf.w / 2 + 1 ? surf.grip : 8.5;
    if (surf && surf.kind === 'tunnel-road' && Math.abs(vF) > 17) vF = Math.sign(vF) * 17; // bore speed advisory
    const latDecay = Math.exp(-(this.grounded ? (input.handbrake ? 4.2 : surfGrip) : 0.4) * dt);
    vLx *= latDecay; vLz *= latDecay;

    const nf = this.forward();
    this.vx = nf.x * vF + vLx;
    this.vz = nf.z * vF + vLz;
    this.x += this.vx * dt;
    this.z += this.vz * dt;
    this.speed = vF;

    // Elevation: ride the surface; leave it and gravity owns you.
    const ground = surfaceAt(this.x, this.z, this.y);
    if (this.y <= ground + 0.03 && this.vy <= 0.1) {
      this.y = ground; this.vy = 0; this.grounded = true;
    } else {
      this.grounded = false;
      this.vy -= 24 * dt;
      this.y += this.vy * dt;
      if (this.y <= ground) { this.y = ground; this.vy = 0; this.grounded = true; }
    }

    // Attitude from the surface under the four contact patches.
    const rx = -nf.z, rz = nf.x;
    const hF = surfaceAt(this.x + nf.x * 1.4, this.z + nf.z * 1.4, this.y);
    const hR = surfaceAt(this.x - nf.x * 1.4, this.z - nf.z * 1.4, this.y);
    const hL = surfaceAt(this.x - rx * 0.9, this.z - rz * 0.9, this.y);
    const hRt = surfaceAt(this.x + rx * 0.9, this.z + rz * 0.9, this.y);
    const k = Math.min(1, dt * (this.grounded ? 9 : 2.5));
    this.pitch += (THREE.MathUtils.clamp(Math.atan2(hR - hF, 2.8), -0.6, 0.6) - this.pitch) * k;
    this.roll += (THREE.MathUtils.clamp(Math.atan2(hRt - hL, 1.8), -0.6, 0.6) - this.roll) * k;

    this.wheelSpin += (vF / 0.34) * dt;
    this.updateMesh();
  }

  reset(x, z, heading) {
    this.x = x; this.z = z; this.heading = heading;
    this.vx = 0; this.vz = 0; this.speed = 0; this.vy = 0;
    this.y = surfaceHeight(x, z);
    this.pitch = 0; this.roll = 0;
    this.updateMesh();
  }

  updateMesh() {
    this.mesh.position.set(this.x, this.y, this.z);
    const f0 = this.forward();
    this.mesh.rotation.y = Math.atan2(-f0.x, -f0.z);
    this.mesh.rotation.x = this.pitch;
    const w = this.mesh.userData.wheels;
    if (w) {
      for (const wheel of w) wheel.rotation.x = this.wheelSpin;
      if (w[0]) w[0].parent.rotation.y = this.steerVis * 0.9;
      if (w[1]) w[1].parent.rotation.y = this.steerVis * 0.9;
    }
    const fwd = this.forward();
    const latV = this.vx * fwd.z - this.vz * fwd.x;
    this.mesh.rotation.z = THREE.MathUtils.clamp(latV * 0.012, -0.06, 0.06) + this.roll;
  }
}

function buildCarMesh() {
  const car = new THREE.Group();
  const paint = new THREE.MeshStandardMaterial({ color: 0xd8542e, metalness: 0.55, roughness: 0.35, flatShading: true });
  const dark = new THREE.MeshStandardMaterial({ color: 0x17181c, metalness: 0.3, roughness: 0.7, flatShading: true });
  const glass = new THREE.MeshStandardMaterial({ color: 0x1c2733, metalness: 0.9, roughness: 0.12, flatShading: true });

  const body = new THREE.Mesh(new THREE.BoxGeometry(1.78, 0.52, 4.15), paint);
  body.position.y = 0.55; body.castShadow = true; car.add(body);
  const nose = new THREE.Mesh(new THREE.BoxGeometry(1.7, 0.34, 0.9), paint);
  nose.position.set(0, 0.46, -1.95); nose.castShadow = true; car.add(nose);
  const cabin = new THREE.Mesh(new THREE.BoxGeometry(1.52, 0.48, 1.9), glass);
  cabin.position.set(0, 1.0, 0.25); cabin.castShadow = true; car.add(cabin);
  const stripe = new THREE.Mesh(new THREE.BoxGeometry(0.5, 0.06, 4.2), dark);
  stripe.position.set(0, 0.84, 0); car.add(stripe);
  const wing = new THREE.Mesh(new THREE.BoxGeometry(1.8, 0.07, 0.42), dark);
  wing.position.set(0, 1.02, 2.0); car.add(wing);
  const splitter = new THREE.Mesh(new THREE.BoxGeometry(1.86, 0.1, 0.5), dark);
  splitter.position.set(0, 0.18, -2.2); car.add(splitter);
  const lensF = new THREE.Mesh(new THREE.BoxGeometry(1.5, 0.12, 0.06),
    new THREE.MeshStandardMaterial({ color: 0xdfe8ff, emissive: 0x445577, emissiveIntensity: 0.6 }));
  lensF.position.set(0, 0.62, -2.36); car.add(lensF);
  const lensR = new THREE.Mesh(new THREE.BoxGeometry(1.55, 0.11, 0.06),
    new THREE.MeshStandardMaterial({ color: 0x550000, emissive: 0x881111, emissiveIntensity: 0.7 }));
  lensR.position.set(0, 0.66, 2.09); car.add(lensR);

  const wheelGeo = new THREE.CylinderGeometry(0.34, 0.34, 0.26, 14);
  wheelGeo.rotateZ(Math.PI / 2);
  const tyreMat = new THREE.MeshStandardMaterial({ color: 0x0c0c0e, roughness: 0.95 });
  const wheels = [];
  for (const [wx, wz] of [[-0.82, -1.38], [0.82, -1.38], [-0.82, 1.38], [0.82, 1.38]]) {
    const pivot = new THREE.Group();
    pivot.position.set(wx, 0.34, wz);
    const wheel = new THREE.Mesh(wheelGeo, tyreMat);
    wheel.castShadow = true;
    pivot.add(wheel);
    car.add(pivot);
    wheels.push(wheel);
  }
  car.userData.wheels = wheels;
  return car;
}
