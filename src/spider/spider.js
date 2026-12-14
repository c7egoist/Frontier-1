// ---------------------------------------------------------------------------
// spider.js — procedural spider: body parts generated from primitives +
// procedural markings, 8 legs solved with analytic 3-link IK, and a gait
// controller that only ever plants feet on real web geometry (spatial-hash
// queries). If no silk is under a foot, the step is refused — spiders never
// walk on air. Supports walking on top of sheets/strands and hanging
// underneath them (side = ±1 relative to the web normal).
// ---------------------------------------------------------------------------
import * as THREE from 'three';
import { RNG, Noise } from '../core/rng.js';
import { clamp, smoothstep } from '../core/utils.js';

const UP = new THREE.Vector3(0, 1, 0);

function taperedCylinder(r0, r1, len, radial = 6) {
  const g = new THREE.CylinderGeometry(r1, r0, len, radial, 1, false);
  g.translate(0, len / 2, 0);
  return g;
}

export class Spider {
  /**
   * opts: { seed, scale, hash, side, speed, textures, materials }
   * side: +1 walks on top of web surfaces, -1 hangs underneath.
   */
  constructor(opts) {
    this.opts = opts;
    this.rng = new RNG(opts.seed ?? 1);
    this.noise = new Noise((opts.seed ?? 1) ^ 0x2a2a);
    this.hash = opts.hash;
    this.side = opts.side ?? 1;
    this.speed = opts.speed ?? 1;
    this.scale = opts.scale ?? 1;

    // leg proportions (femur, tibia, tarsus) — funnel-weaver-ish
    const S = this.scale;
    this.L1 = 0.135 * S;
    this.L2 = 0.130 * S;
    this.L3 = 0.085 * S;
    this.reach = (this.L1 + this.L2 + this.L3) * 0.985;
    this.standHeight = this.reach * 0.60;

    this._build();

    // gait state
    this.pos = new THREE.Vector3(0, -50, 0);      // feet-plane anchor (on web)
    this.heading = new THREE.Vector3(0, 0, 1);
    this.bodyUp = new THREE.Vector3(0, 1, 0);
    this.moving = true;
    this.idleTimer = this.rng.range(1, 4);
    this._moved = 0;
    this._groupMoved = [0, 0];
    this._groupSwing = [false, false];
    this._time = 0;
    this._homeBody = [];    // per-leg body-frame home offsets
    this._qBody = new THREE.Quaternion();
    this._basis = new THREE.Matrix4();
  }

  // ------------------------------------------------------------------ model
  _build() {
    const rng = this.rng;
    const tex = this.opts.textures;
    const S = this.scale;
    this.root = new THREE.Group();
    this.root.name = 'spider';

    const bodyMat = new THREE.MeshPhysicalMaterial({
      map: tex.carapace, roughness: 0.62, metalness: 0.0,
      sheen: 0.55, sheenRoughness: 0.75, sheenColor: new THREE.Color(0x7a6248),
      color: 0xffffff,
    });
    const abdMat = new THREE.MeshPhysicalMaterial({
      map: tex.abdomen, roughness: 0.7, metalness: 0.0,
      sheen: 0.7, sheenRoughness: 0.8, sheenColor: new THREE.Color(0x8a7050),
    });
    const legMat = new THREE.MeshPhysicalMaterial({
      color: 0x35251b, roughness: 0.55, metalness: 0.05,
      sheen: 0.5, sheenRoughness: 0.6, sheenColor: new THREE.Color(0x6b5540),
    });
    const jointMat = new THREE.MeshStandardMaterial({ color: 0x4a3527, roughness: 0.5 });
    const eyeMat = new THREE.MeshPhysicalMaterial({
      color: 0x07070a, roughness: 0.08, metalness: 0.1, clearcoat: 1, clearcoatRoughness: 0.05,
    });
    this.mats = { bodyMat, abdMat, legMat, jointMat, eyeMat };

    // body: cephalothorax (front) + abdomen (rear), slight pitch
    this.ceph = new THREE.Group();
    const cephGeo = new THREE.SphereGeometry(0.075 * S, 20, 16);
    cephGeo.scale(1.0, 0.72, 1.12);
    const cephMesh = new THREE.Mesh(cephGeo, bodyMat);
    cephMesh.castShadow = true;
    this.ceph.add(cephMesh);

    // fovea dimple hint via small dark plate
    this.abdomen = new THREE.Group();
    const abdGeo = new THREE.SphereGeometry(0.095 * S, 20, 16);
    abdGeo.scale(1.0, 0.88, 1.3);
    const abdMesh = new THREE.Mesh(abdGeo, abdMat);
    abdMesh.castShadow = true;
    this.abdomen.add(abdMesh);
    this.abdomen.position.set(0, 0.012 * S, -0.115 * S);
    this.abdomen.rotation.x = 0.12;

    // spinnerets
    const spinGeo = new THREE.ConeGeometry(0.016 * S, 0.03 * S, 8);
    const spinnerets = new THREE.Mesh(spinGeo, jointMat);
    spinnerets.rotation.x = -Math.PI / 2 - 0.35;
    spinnerets.position.set(0, -0.005 * S, -0.24 * S);
    this.abdomen.add(spinnerets);

    // eyes: 8 in two rows on the front of the carapace
    const eyeRow = (y, z, xs, r) => {
      for (const x of xs) {
        const e = new THREE.Mesh(new THREE.SphereGeometry(r * S, 8, 8), eyeMat);
        e.position.set(x * S, y * S, z * S);
        this.ceph.add(e);
      }
    };
    eyeRow(0.012, 0.072, [-0.030, -0.011, 0.011, 0.030], 0.0085);
    eyeRow(0.030, 0.064, [-0.024, -0.008, 0.008, 0.024], 0.0105);

    // chelicerae + fangs
    for (const sx of [-1, 1]) {
      const ch = new THREE.Mesh(taperedCylinder(0.016 * S, 0.011 * S, 0.05 * S, 8), legMat);
      ch.position.set(sx * 0.018 * S, -0.02 * S, 0.062 * S);
      ch.rotation.x = 2.5;
      ch.rotation.z = sx * 0.2;
      this.ceph.add(ch);
      const fang = new THREE.Mesh(taperedCylinder(0.007 * S, 0.0015 * S, 0.032 * S, 6), jointMat);
      fang.position.set(sx * 0.022 * S, -0.05 * S, 0.075 * S);
      fang.rotation.x = 3.4;
      fang.rotation.z = sx * 0.35;
      this.ceph.add(fang);
    }

    // pedipalps (short, 2 segments, swaying)
    this.palps = [];
    for (const sx of [-1, 1]) {
      const p = this._makeLegChain(0.5, legMat, jointMat, S);
      p.hip.position.set(sx * 0.045 * S, -0.012 * S, 0.055 * S);
      const baseDir = new THREE.Vector3(sx * 0.8, -0.25, 0.55).normalize();
      p.baseQuat = new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(1, 0, 0), baseDir);
      p.hip.quaternion.copy(p.baseQuat);
      p.isPalp = true;
      this.palps.push(p);
      this.ceph.add(p.hip);
    }

    // legs
    this.legs = [];
    const attachAngles = [38, 78, 118, 150].map((d) => d * Math.PI / 180);
    const legLenScale = [1.0, 1.06, 1.0, 0.9];
    for (const side of [-1, 1]) {
      for (let i = 0; i < 4; i++) {
        const a = attachAngles[i];
        const dir = new THREE.Vector3(Math.sin(a) * side, 0, Math.cos(a));
        const chain = this._makeLegChain(legLenScale[i], legMat, jointMat, S);
        const attach = dir.clone().multiplyScalar(0.052 * S);
        attach.y = -0.004 * S;
        chain.hip.position.copy(attach);
        // leg-local basis: +X outward, +Y up, +Z perpendicular
        const X = dir.clone();
        const Y = new THREE.Vector3(0, 1, 0);
        const Z = new THREE.Vector3().crossVectors(X, Y).normalize();
        chain.baseQuat = new THREE.Quaternion().setFromRotationMatrix(
          new THREE.Matrix4().makeBasis(X, Y, Z));
        chain.hip.quaternion.copy(chain.baseQuat);
        chain.sideSign = side;
        chain.legIndex = this.legs.length;
        chain.group = this.legs.length % 2;   // alternating tetrapod
        // body-frame rest offset for foot home
        chain.homeOffset = dir.clone().multiplyScalar(0.16 * S * (1 + 0.12 * (i - 1.5)));
        chain.homeOffset.y = -this.standHeight;
        chain.homeOffset.z += (i < 2 ? 0.05 : -0.06) * S * (i === 0 || i === 3 ? 1.2 : 0.4);
        this.legs.push(chain);
        this.ceph.add(chain.hip);
      }
    }

    this.root.add(this.ceph);
    this.root.add(this.abdomen);
    this.root.scale.setScalar(1);
  }

  _makeLegChain(lenScale, legMat, jointMat, S) {
    const L1 = this.L1 * lenScale, L2 = this.L2 * lenScale, L3 = this.L3 * lenScale;
    const hip = new THREE.Object3D();
    // coxa ball
    const coxa = new THREE.Mesh(new THREE.SphereGeometry(0.017 * S, 8, 8), jointMat);
    coxa.castShadow = true;
    hip.add(coxa);

    const femurGeo = taperedCylinder(0.014 * S, 0.0095 * S, L1, 6);
    const femur = new THREE.Mesh(femurGeo, legMat);
    femur.castShadow = true;
    hip.add(femur);

    const knee = new THREE.Object3D();
    knee.position.y = L1;
    hip.add(knee);
    const kneeBall = new THREE.Mesh(new THREE.SphereGeometry(0.0105 * S, 7, 7), jointMat);
    knee.add(kneeBall);
    const tibia = new THREE.Mesh(taperedCylinder(0.009 * S, 0.006 * S, L2, 6), legMat);
    tibia.castShadow = true;
    knee.add(tibia);

    const ankle = new THREE.Object3D();
    ankle.position.y = L2;
    knee.add(ankle);
    const ankleBall = new THREE.Mesh(new THREE.SphereGeometry(0.0065 * S, 6, 6), jointMat);
    ankle.add(ankleBall);
    const tarsus = new THREE.Mesh(taperedCylinder(0.0055 * S, 0.0022 * S, L3, 5), legMat);
    tarsus.castShadow = true;
    ankle.add(tarsus);

    return { hip, knee, ankle, L1, L2, L3, femur, tibia, tarsus, lenScale };
  }

  // ------------------------------------------------------------- spawn/pose
  /** Place spider on web geometry: anchor point, its normal, walk side. */
  spawn(point, normal, headingDir = null) {
    this.pos.copy(point);
    this.bodyUp.copy(normal).multiplyScalar(this.side).normalize();
    if (headingDir) this.heading.copy(headingDir);
    else {
      // heading tangent to surface, downhill-ish
      const t = new THREE.Vector3().crossVectors(this.bodyUp, UP);
      if (t.lengthSq() < 1e-5) t.set(1, 0, 0);
      this.heading.copy(t.normalize());
    }
    this._moved = 0;
    this._groupMoved = [0, 0];
    this._groupSwing = [false, false];
    for (const leg of this.legs) {
      leg.swing = null;
      leg.home = null;
    }
    this._updateBodyTransform(0);
    // settle feet immediately (place, don't animate)
    for (const leg of this.legs) {
      const cand = this._footWorldTarget(leg);
      const snap = this._snapFoot(cand, 0.4 * this.scale);
      if (snap) leg.home = snap.clone();
      leg.swing = null;
    }
    this._updateLegs(0);
  }

  _bodyMatrix() {
    const fwd = this.heading.clone().projectOnPlane(this.bodyUp).normalize();
    if (fwd.lengthSq() < 1e-6) fwd.set(1, 0, 0).projectOnPlane(this.bodyUp).normalize();
    const right = new THREE.Vector3().crossVectors(fwd, this.bodyUp).normalize();
    // recompute fwd for orthonormality
    const fwd2 = new THREE.Vector3().crossVectors(this.bodyUp, right).normalize();
    this._basis.makeBasis(right, this.bodyUp, fwd2);
    this._qBody.setFromRotationMatrix(this._basis);
    return { fwd: fwd2, right };
  }

  _updateBodyTransform(dt) {
    const { fwd } = this._bodyMatrix();
    const targetPos = this.pos.clone().addScaledVector(this.bodyUp, this.standHeight);
    if (dt > 0) this.root.position.lerp(targetPos, Math.min(1, dt * 12));
    else this.root.position.copy(targetPos);
    this.root.quaternion.slerp(this._qBody, dt > 0 ? Math.min(1, dt * 10) : 1);

    // idle micro-motion: abdomen bob & body sway
    const t = this._time;
    const breathe = 1 + Math.sin(t * 3.1) * 0.012;
    this.abdomen.scale.set(breathe, breathe, breathe);
    this.abdomen.position.y = (0.012 + Math.sin(t * 2.2 + 1) * 0.004) * this.scale;
    this.ceph.rotation.z = Math.sin(t * 1.7) * 0.02;
    this.ceph.rotation.x = Math.sin(t * 1.3 + 2) * 0.015;
    // pedipalps twitch
    for (let i = 0; i < this.palps.length; i++) {
      const p = this.palps[i];
      const ph = Math.sin(t * 4.5 + i * 2.4) * 0.35 + 0.45;
      p.hip.quaternion.copy(p.baseQuat);
      p.hip.rotateX(-0.7 - ph * 0.5);
      p.hip.rotateZ((i === 0 ? -1 : 1) * (0.5 + ph * 0.3));
    }
  }

  // ------------------------------------------------------------------ gait
  _footWorldTarget(leg) {
    // desired foot position from current body pose (body-frame home offset)
    const off = leg.homeOffset.clone().applyQuaternion(this._qBody);
    return this.root.position.clone().add(off);
  }

  _snapFoot(p, maxDist = 0.30) {
    const q = this.hash.query(p, maxDist);
    if (!q) return null;
    return q.point;
  }

  _tryStepGroup(g, force = false) {
    if (this._groupSwing[g]) return;
    let started = false;
    for (const leg of this.legs) {
      if (leg.group !== g) continue;
      const hipPos = leg.hip.getWorldPosition(new THREE.Vector3());
      let need = false;
      if (!leg.home) need = true;
      else {
        const d = hipPos.distanceTo(leg.home);
        need = d > this.reach * (force ? 0.5 : 0.74);
      }
      if (!need && !force) continue;
      // candidate foot position: body-frame home, snapped onto silk
      const cand = this._footWorldTarget(leg);
      const snap = this._snapFoot(cand, 0.34 * this.scale);
      if (!snap) continue;   // no silk there → do not step (never walk on air)
      if (leg.home && leg.home.distanceTo(snap) < 0.004) continue;
      if (leg.home == null) { leg.home = snap.clone(); continue; }
      leg.swing = {
        t: 0,
        dur: 0.10 + this.rng.range(0, 0.09),
        from: leg.home.clone(),
        to: snap.clone(),
        lift: (0.05 + this.rng.range(0, 0.035)) * this.scale,
      };
      started = true;
    }
    if (started) this._groupSwing[g] = true;
  }

  _updateLegs(dt) {
    let anySwing = [false, false];
    const q = new THREE.Quaternion();
    const inv = new THREE.Quaternion();
    const T = new THREE.Vector3();
    const tmp = new THREE.Vector3();

    for (const leg of this.legs) {
      const hipWorld = leg.hip.getWorldPosition(new THREE.Vector3());

      if (leg.swing) {
        leg.swing.t += dt / leg.swing.dur;
        const k = clamp(leg.swing.t, 0, 1);
        const e = k < 0.5 ? 2 * k * k : 1 - Math.pow(-2 * k + 2, 2) / 2;  // ease
        const p = new THREE.Vector3().lerpVectors(leg.swing.from, leg.swing.to, e);
        p.addScaledVector(this.bodyUp, Math.sin(Math.PI * k) * leg.swing.lift);
        if (k >= 1) { leg.home = leg.swing.to.clone(); leg.swing = null; }
        else { leg.home = p; anySwing[leg.group] = true; }
      }
      if (!leg.home) continue;

      // solve IK toward planted/swing foot
      T.copy(leg.home);
      // → hip-parent (ceph) space
      const cephInv = new THREE.Quaternion();
      this.ceph.getWorldQuaternion(cephInv).invert();
      const cephPos = this.ceph.getWorldPosition(new THREE.Vector3());
      T.sub(cephPos).applyQuaternion(cephInv);
      T.sub(leg.hip.position);
      // → leg base frame
      inv.copy(leg.baseQuat).invert();
      T.applyQuaternion(inv);
      this._solve(leg, T, tmp, q);
      // apply: hip orientation = baseQuat * solved
      leg.hip.quaternion.copy(leg.baseQuat).multiply(q);
    }
    this._groupSwing[0] = anySwing[0];
    this._groupSwing[1] = anySwing[1];
  }

  /** Analytic 3-link planar IK; qOut = hip rotation relative to base frame. */
  _solve(leg, T, tmp, qOut) {
    const { L1, L2, L3 } = leg;
    const d = T.length();
    if (d < 1e-5) { qOut.identity(); return; }
    const e1 = T.clone().multiplyScalar(1 / d);            // unit hip→foot
    // bend plane: spanned by e1 and leg-local up (+Y)
    const upL = new THREE.Vector3(0, 1, 0);
    let e2 = upL.clone().addScaledVector(e1, -upL.dot(e1));
    if (e2.lengthSq() < 1e-6) e2.set(1, 0, 0).addScaledVector(e1, -e1.x);
    e2.normalize();

    const maxD = (L1 + L2 + L3) * 0.995;
    const dC = Math.min(d, maxD);
    const foot = e1.clone().multiplyScalar(dC);            // clamped target

    // virtual target for the (femur+tibia) sub-chain: strip the tarsus
    const a = clamp(dC - L3, Math.abs(L1 - L2) + 0.012, L1 + L2 - 1e-4);
    const cosT1 = clamp((L1 * L1 + a * a - L2 * L2) / (2 * L1 * a), -1, 1);
    const th1 = Math.acos(cosT1);

    const dirK = e1.clone().multiplyScalar(Math.cos(th1))
      .addScaledVector(e2, Math.sin(th1));                 // unit
    const K = dirK.clone().multiplyScalar(L1);             // knee position
    const F = e1.clone().multiplyScalar(a);                // tibia end

    const fDir = dirK;                                     // femur direction (unit)
    const tDir = new THREE.Vector3().subVectors(F, K).normalize();
    const tsDir = new THREE.Vector3().subVectors(foot, F).normalize();

    // leg-local basis with Y = femur, X = up-side within the bend plane
    let Xh = e2.clone().addScaledVector(fDir, -e2.dot(fDir));
    if (Xh.lengthSq() < 1e-8) Xh.set(1, 0, 0);
    Xh.normalize();
    const Zh = new THREE.Vector3().crossVectors(Xh, fDir).normalize();

    // femur: map +Y → fDir, +X → Xh
    qOut.setFromRotationMatrix(new THREE.Matrix4().makeBasis(Xh, fDir, Zh));

    // knee bend about local Z (in-plane)
    const tx = tDir.dot(Xh), ty = tDir.dot(fDir);
    const g1 = Math.atan2(-tx, ty);
    leg.knee.rotation.set(0, 0, g1);

    // tarsus expressed in the ankle frame (knee already rotated by g1)
    const cs = Math.cos(g1), sn = Math.sin(g1);
    const sx0 = tsDir.dot(Xh), sy0 = tsDir.dot(fDir);
    const sx = sx0 * cs + sy0 * sn;
    const sy = -sx0 * sn + sy0 * cs;
    const g2 = Math.atan2(-sx, sy);
    leg.ankle.rotation.set(0, 0, g2);
  }

  // ---------------------------------------------------------------- update
  update(dt, speedMul = 1) {
    dt = Math.min(dt, 0.05);
    this._time += dt;
    const spd = this.speed * speedMul;

    // --- wander: pick a direction, walk only where silk exists --------------
    if (this.idleTimer > 0) {
      this.idleTimer -= dt;
    } else {
      // occasional pauses
      if (this.rng.chance(dt * 0.25)) this.idleTimer = this.rng.range(0.5, 2.2);
    }
    const wantMove = this.idleTimer <= 0;

    if (wantMove) {
      // heading wanders slowly + noise
      const wob = this.noise.noise3(this._time * 0.35, this.opts.seed ?? 0, 0) * 1.4;
      const up = this.bodyUp;
      const fwd = this.heading.clone().projectOnPlane(up).normalize();
      const rot = new THREE.Quaternion().setFromAxisAngle(up, wob * dt * 1.4);
      fwd.applyQuaternion(rot);

      const stepLen = 0.26 * this.scale * spd * dt;
      const candPos = this.pos.clone().addScaledVector(fwd, stepLen);

      const q = this.hash.query(candPos, 0.30 * this.scale);
      if (q) {
        // verify stance legs can reach the new body position
        const newUp = q.normal.clone().multiplyScalar(this.side).normalize();
        const newAnchor = q.point;
        let ok = !this.boundsCheck || this.boundsCheck(newAnchor);
        const testBodyPos = newAnchor.clone().addScaledVector(newUp, this.standHeight);
        for (const leg of this.legs) {
          if (!leg.home || leg.swing) continue;
          // approximate hip position: body pos + offset rotated by heading basis
          const off = leg.homeOffset.clone();
          // rotate by current body quaternion (close enough for stretch test)
          off.applyQuaternion(this._qBody);
          const hipApprox = this.root.position.clone().add(off);
          const hipNew = hipApprox.clone().sub(this.root.position).add(testBodyPos);
          if (hipNew.distanceTo(leg.home) > this.reach * 0.97) { ok = false; break; }
        }
        if (ok) {
          this.pos.copy(newAnchor);
          this.bodyUp.lerp(newUp, Math.min(1, dt * 6)).normalize();
          this.heading.lerp(fwd, Math.min(1, dt * 4)).normalize();
          this.heading.projectOnPlane(this.bodyUp).normalize();
          this._moved += stepLen;
          this._groupMoved[0] += stepLen;
          this._groupMoved[1] += stepLen;
        } else {
          // blocked: try to step the legs that are over-stretched first
          this._tryStepGroup(0);
          this._tryStepGroup(1);
        }
      } else {
        // no silk ahead (or out of allowed region) — turn rather than walk into air
        const sign = this.rng.sign();
        const axis = this.bodyUp;
        this.heading.applyQuaternion(new THREE.Quaternion().setFromAxisAngle(axis, sign * dt * 2.6));
        this.heading.projectOnPlane(this.bodyUp).normalize();
        this.idleTimer = Math.max(this.idleTimer, 0.15);
      }
    }

    // gait triggers: stride distance + over-stretch recovery
    for (const g of [0, 1]) {
      if (this._groupSwing[g]) continue;
      let trigger = this._groupMoved[g] > 0.17 * this.scale * (0.6 + 0.8 * spd);
      if (!trigger) {
        const hp = new THREE.Vector3();
        for (const leg of this.legs) {
          if (leg.group !== g || !leg.home || leg.swing) continue;
          leg.hip.getWorldPosition(hp);
          if (hp.distanceTo(leg.home) > this.reach * 0.82) { trigger = true; break; }
        }
      }
      if (trigger) {
        this._tryStepGroup(g);
        this._groupMoved[g] = 0;
      }
    }

    // ensure every leg eventually has a home (e.g. after teleports/regeneration)
    if (this.rng.chance(dt * 2)) {
      this._tryStepGroup(this._time % 2 < 1 ? 0 : 1);
    }

    this._updateBodyTransform(dt);
    this._updateLegs(dt);
  }
}
