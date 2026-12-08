import * as THREE from 'three';
import { WORLD } from './species.js';

/* ---------------------------------------------------------------
   Behaviour simulation: boids schooling + species-specific
   instincts (anemone homing, surface cruising, solitary patrol)
   + cursor flee response + random dart bursts.
----------------------------------------------------------------*/

const UP = new THREE.Vector3(0, 1, 0);
const acc = new THREE.Vector3();
const wander = new THREE.Vector3();
const coh = new THREE.Vector3();
const ali = new THREE.Vector3();
const sep = new THREE.Vector3();
const tmp = new THREE.Vector3();
const tmp2 = new THREE.Vector3();
const zone = new THREE.Vector3();
const desired = new THREE.Vector3();

function angleLerp(a, b, k) {
  let d = ((b - a + Math.PI) % (Math.PI * 2)) - Math.PI;
  if (d < -Math.PI) d += Math.PI * 2;
  return a + d * k;
}

export class Simulation {
  constructor(fishes) {
    this.fishes = fishes;
    this.enabled = true;
    this.cursorRay = null;
    this.zones = new Map();

    for (const f of fishes) {
      const z = f.sp.zone;
      if (!this.zones.has(f.sp.id)) {
        this.zones.set(f.sp.id, new THREE.Vector3(z.x, z.y, z.z));
      }
      f.nbrR2 = Math.pow(Math.max(5.5, f.sp.shape.L * 2.6), 2);
      f.sepR2 = Math.pow(Math.max(1.7, f.sp.shape.L * 1.2), 2);
      f.agent = {
        vel: new THREE.Vector3()
          .set(Math.random() - 0.5, 0, Math.random() - 0.5)
          .normalize()
          .multiplyScalar(f.sp.swim.speed * 0.5),
        seed: Math.random() * 100,
        yaw: Math.random() * Math.PI * 2,
        prevYaw: 0,
        dart: 0,
        dartT: Math.random() * 3,
      };
      this.spawn(f);
    }
  }

  spawn(f) {
    const z = f.sp.zone;
    const r = (z.r || 4) * 0.75;
    const th = Math.random() * Math.PI * 2;
    const ph = Math.acos(2 * Math.random() - 1);
    f.group.position.set(
      z.x + Math.sin(ph) * Math.cos(th) * r,
      Math.min(WORLD.yMax - 1, Math.max(WORLD.yMin + 0.5, z.y + Math.cos(ph) * r * 0.5)),
      z.z + Math.sin(ph) * Math.sin(th) * r
    );
    f.agent.yaw = Math.random() * Math.PI * 2;
    f.group.rotation.y = f.agent.yaw;
  }

  update(dt, time) {
    const fishes = this.fishes;

    for (let i = 0; i < fishes.length; i++) {
      const f = fishes[i];
      const sp = f.sp;
      const ai = sp.ai;
      const a = f.agent;
      const pos = f.group.position;
      const vel = a.vel;

      if (!this.enabled) {
        // AI off → coast to a gentle hover, keep swimming in place
        vel.multiplyScalar(Math.exp(-dt * 1.8));
        pos.addScaledVector(vel, dt);
        f.speed01 += (0.16 - f.speed01) * Math.min(1, dt * 2);
        f.update(dt, time);
        continue;
      }

      acc.set(0, 0, 0);

      /* ---- wander (smooth pseudo-noise heading) ---- */
      const w = a.seed;
      wander.set(
        Math.sin(time * 0.31 + w) * Math.cos(time * 0.17 + w * 1.7),
        Math.sin(time * 0.23 + w * 2.3) * 0.5,
        Math.cos(time * 0.27 + w * 0.6) * Math.sin(time * 0.13 + w * 0.9)
      );
      if (wander.lengthSq() > 1e-6) acc.addScaledVector(wander.normalize(), ai.wander);

      /* ---- schooling within species ---- */
      if (ai.school > 0) {
        coh.set(0, 0, 0);
        ali.set(0, 0, 0);
        sep.set(0, 0, 0);
        let n = 0;
        for (let j = 0; j < fishes.length; j++) {
          if (j === i) continue;
          const g = fishes[j];
          if (g.sp !== sp) continue;
          tmp.subVectors(g.group.position, pos);
          const d2 = tmp.lengthSq();
          if (d2 < f.nbrR2) {
            coh.add(tmp);
            ali.add(g.agent.vel);
            n++;
            if (d2 < f.sepR2) {
              const d = Math.sqrt(Math.max(d2, 1e-5));
              sep.addScaledVector(tmp, -1 / (d * d));
            }
          }
        }
        if (n > 0) {
          acc.addScaledVector(coh.multiplyScalar(1 / n), ai.cohesion * 0.5);
          acc.addScaledVector(ali.multiplyScalar(1 / n), ai.school * 0.55);
          acc.addScaledVector(sep, ai.sep * 1.7);
        }
      }

      /* ---- zone anchor / anemone homing ---- */
      const zc = this.zones.get(sp.id);
      tmp.subVectors(zc, pos);
      const dist = tmp.length();
      if (ai.home) {
        if (dist > ai.homeR) {
          acc.addScaledVector(tmp.normalize(), Math.min(3.5, (dist - ai.homeR) * 1.3));
        } else {
          // orbit the anemone
          tmp2.crossVectors(UP, tmp).normalize();
          acc.addScaledVector(tmp2, 0.55);
          acc.addScaledVector(tmp, 0.14 / Math.max(0.6, dist));
        }
      } else if (dist > 0.01) {
        acc.addScaledVector(tmp.normalize(), Math.min(1.0, dist * 0.12));
      }

      /* ---- preferred depth ---- */
      const yT =
        WORLD.yMin + 0.7 + ai.yPref * (WORLD.yMax - WORLD.yMin - 1.4);
      acc.y += (yT - pos.y) * 0.5;

      /* ---- soft walls ---- */
      const mx = WORLD.halfX - 2.4;
      const mz = WORLD.halfZ - 2.4;
      if (pos.x > mx) acc.x -= (pos.x - mx) * 2.6;
      else if (pos.x < -mx) acc.x += (-mx - pos.x) * 2.6;
      if (pos.z > mz) acc.z -= (pos.z - mz) * 2.6;
      else if (pos.z < -mz) acc.z += (-mz - pos.z) * 2.6;
      if (pos.y < WORLD.yMin + 0.5) acc.y += (WORLD.yMin + 0.5 - pos.y) * 4;
      if (pos.y > WORLD.yMax - 0.4) acc.y -= (pos.y - (WORLD.yMax - 0.4)) * 4;

      /* ---- cursor flee ---- */
      let fleeing = false;
      if (this.cursorRay) {
        tmp.subVectors(pos, this.cursorRay.origin);
        const tproj = Math.max(0, tmp.dot(this.cursorRay.direction));
        tmp2
          .copy(this.cursorRay.direction)
          .multiplyScalar(tproj)
          .add(this.cursorRay.origin);
        tmp.subVectors(pos, tmp2);
        const d = tmp.length();
        if (d < ai.fleeR) {
          const k = 1 - d / ai.fleeR;
          acc.addScaledVector(tmp.normalize(), k * 7.5);
          a.dart = Math.max(a.dart, k * 0.9);
          fleeing = true;
        }
      }

      /* ---- random dart bursts ---- */
      a.dartT -= dt;
      if (a.dartT <= dt) {
        if (Math.random() < Math.min(0.85, ai.dart)) {
          a.dart = 1;
          a.dartT = 0.4 + Math.random() * 0.5;
        } else {
          a.dartT = 1.2 + Math.random() * 3.2;
        }
      }
      a.dart = Math.max(0, a.dart - dt * 1.7);

      /* ---- integrate ---- */
      const maxSpeed = sp.swim.speed * (1 + a.dart * 1.55);
      if (acc.lengthSq() > 1e-6) {
        desired.copy(acc).normalize().multiplyScalar(maxSpeed);
      } else {
        desired.copy(vel);
      }
      vel.lerp(desired, 1 - Math.exp(-dt * 2.1));
      pos.addScaledVector(vel, dt);

      /* ---- orientation: yaw → pitch → banking roll ---- */
      const speed = vel.length();
      a.prevYaw = a.yaw;
      if (speed > 0.03) {
        const targetYaw = Math.atan2(vel.x, vel.z);
        const k = 1 - Math.exp(-dt * (2.4 + ai.school * 2.2));
        a.yaw = angleLerp(a.yaw, targetYaw, k);
      }
      const yawRate = ((a.yaw - a.prevYaw + Math.PI * 3) % (Math.PI * 2)) - Math.PI;
      const targetPitch =
        speed > 0.05
          ? -Math.asin(THREE.MathUtils.clamp(vel.y / Math.max(speed, 0.2), -0.45, 0.45)) * 0.65
          : 0;
      const targetRoll = THREE.MathUtils.clamp(-yawRate * speed * 6.5, -0.55, 0.55);

      const r = f.group.rotation;
      r.y = a.yaw;
      r.x += (targetPitch - r.x) * Math.min(1, dt * 3);
      r.z += (targetRoll - r.z) * Math.min(1, dt * 4.5);

      const target01 = THREE.MathUtils.clamp(speed / sp.swim.speed, 0, 1);
      f.speed01 += (target01 - f.speed01) * Math.min(1, dt * 3.5);

      f.state = fleeing
        ? 'fleeing'
        : a.dart > 0.35
          ? 'darting'
          : f.speed01 > 0.62
            ? 'cruising'
            : 'drifting';

      f.update(dt, time);
    }
  }
}
