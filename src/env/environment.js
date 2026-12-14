// ---------------------------------------------------------------------------
// environment.js — procedural rocky scene the webs live on:
//  * displaced ground with a jagged crater-hole (tunnel into darkness)
//  * rock wall with crevice niches + overhanging ledge
//  * noise-displaced boulders, a tapering branch with forks, grass tufts
// Also exposes pooled anchor candidates (with normals) that the web system
// samples from — webs attach to real surface geometry, never floating points.
// ---------------------------------------------------------------------------
import * as THREE from 'three';
import { Noise, RNG } from '../core/rng.js';
import { smoothstep, clamp } from '../core/utils.js';
import { makeRockSet, makeGroundSet, makeBarkSet } from './textures.js';

function makeGrid(width, depth, resX, resZ, fn) {
  // fn(x, z, u, v) -> { y, ao, hard? }  (positions built on XZ plane)
  const pos = [], uv = [], col = [], idx = [];
  const meta = [];
  for (let j = 0; j <= resZ; j++) {
    for (let i = 0; i <= resX; i++) {
      const u = i / resX, v = j / resZ;
      const x = (u - 0.5) * width, z = (v - 0.5) * depth;
      const r = fn(x, z, u, v);
      pos.push(x, r.y, z);
      uv.push(u * (width * 0.55), v * (depth * 0.55));
      const ao = r.ao ?? 1;
      col.push(ao, ao, ao);
      meta.push(r);
    }
  }
  const at = (i, j) => j * (resX + 1) + i;
  for (let j = 0; j < resZ; j++) {
    for (let i = 0; i < resX; i++) {
      const a = meta[at(i, j)], b = meta[at(i + 1, j)], c = meta[at(i + 1, j + 1)], d = meta[at(i, j + 1)];
      if (a.skip || b.skip || c.skip || d.skip) continue;
      const flip = (i + j) % 2 === 0;
      if (flip) idx.push(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i, j + 1));
      else idx.push(at(i, j), at(i + 1, j), at(i, j + 1), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1));
    }
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
  g.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));
  g.setAttribute('color', new THREE.Float32BufferAttribute(col, 3));
  g.setIndex(idx);
  g.computeVertexNormals();
  return g;
}

export class Environment {
  constructor(seed = 1) {
    this.seed = seed;
    this.noise = new Noise(seed);
    this.rng = new RNG(seed ^ 0xa11e);
    this.group = new THREE.Group();
    this.pools = { rim: [], boulder: [], branch: [], wall: [], ledge: [], ground: [] };
    this.crater = null;
    this.crevices = [];
    this.branchCurve = null;
    this._meshes = [];
  }

  build() {
    const N = this.noise;
    const rockSet = makeRockSet(this.seed);
    const groundSet = makeGroundSet(this.seed + 17);
    const barkSet = makeBarkSet(this.seed + 31);

    const rockMat = new THREE.MeshStandardMaterial({
      map: rockSet.map, normalMap: rockSet.normalMap,
      normalScale: new THREE.Vector2(0.85, 0.85),
      roughness: 0.94, metalness: 0.0, vertexColors: true,
    });
    const groundMat = new THREE.MeshStandardMaterial({
      map: groundSet.map, normalMap: groundSet.normalMap,
      normalScale: new THREE.Vector2(1.1, 1.1),
      roughness: 0.97, metalness: 0.0, vertexColors: true,
    });
    const barkMat = new THREE.MeshStandardMaterial({
      map: barkSet.map, normalMap: barkSet.normalMap,
      normalScale: new THREE.Vector2(1.2, 1.2),
      color: 0x59483a,
      roughness: 0.95, metalness: 0.0,
    });
    this.materials = { rockMat, groundMat, barkMat };

    this._buildGround();
    this._buildWall();
    this._buildBoulders(rockMat);
    this._buildBranch(barkMat);
    this._buildGrass();
    this._buildAnchorPools();

    for (const m of this._meshes) {
      m.castShadow = true;
      m.receiveShadow = true;
      this.group.add(m);
    }
    return this.group;
  }

  // --- ground with crater hole ---------------------------------------------
  _buildGround() {
    const N = this.noise;
    const cx = 1.15, cz = 1.05;           // hole centre
    const R0 = 1.02;                       // base hole radius
    const depth = 1.75;                    // tunnel drop
    this.crater = {
      center: new THREE.Vector3(cx, 0, cz),
      radius: R0, depth, axis: new THREE.Vector3(0, -1, 0),
      rimY: 0,
    };
    // organic rim radius as function of angle
    const rimR = (th) => R0 * (1
      + 0.17 * N.noise2(Math.cos(th) * 1.9 + 5, Math.sin(th) * 1.9 + 5)
      + 0.08 * N.noise2(Math.cos(th) * 4.3, Math.sin(th) * 4.3 + 2));

    const geo = makeGrid(15, 13, 130, 114, (x, z) => {
      const dx = (x - cx) / 1.12, dz = z - cz;
      const d = Math.hypot(dx, dz);
      const th = Math.atan2(dz, dx);
      const Re = rimR(th);
      const t = d / Re;
      let y = N.fbm3(x * 0.5, 0.3, z * 0.5, 4) * 0.22
        + N.fbm3(x * 2.1, 7.7, z * 2.1, 3) * 0.06;
      let ao = 1;
      if (t > 1) {
        // gentle approach dip toward the rim
        const dip = 0.42 * (1 - smoothstep(1.0, 2.1, t));
        y -= dip;
        ao -= 0.25 * (1 - smoothstep(1.0, 2.3, t));
      } else {
        // steep tunnel wall plunging into darkness
        const wallT = smoothstep(0.68, 1.0, t);       // 0 at bottom, 1 at rim
        const rimY = -0.42 + N.fbm3(x * 0.5, 0.3, z * 0.5, 4) * 0.22 * 0.3;
        y = rimY - depth * Math.pow(wallT, 1.55);
        // jagged inner lip detail
        y += N.fbm3(x * 3.5, 11, z * 3.5, 3) * 0.07 * wallT;
        ao = 0.9 - 0.93 * smoothstep(rimY - 0.12, rimY - depth * 0.9, y);
        ao *= 0.35 + 0.65 * smoothstep(0.68, 0.95, t);
      }
      const skip = t < 0.68;   // void in the middle of the tunnel
      return { y, ao: clamp(ao, 0.03, 1), skip };
    });
    // vertex colours already written as AO
    const mesh = new THREE.Mesh(geo, this.materials.groundMat);
    mesh.name = 'ground';
    this.groundMesh = mesh;
    this._meshes.push(mesh);

    // abyss disc far below (reads as endless darkness)
    const abyss = new THREE.Mesh(
      new THREE.CircleGeometry(R0 * 0.85, 40),
      new THREE.MeshBasicMaterial({ color: 0x050505 })
    );
    abyss.rotation.x = -Math.PI / 2;
    abyss.position.set(cx, -depth - 0.32, cz);
    abyss.name = 'abyss';
    this._meshes.push(abyss);
  }

  // --- back wall with crevices ---------------------------------------------
  _buildWall() {
    const N = this.noise;
    const crevices = [
      { x: -2.1, y: 2.0, w: 0.42, d: 1.05, seed: 3.7 },
      { x: 2.6, y: 1.2, w: 0.30, d: 0.75, seed: 9.2 },
      { x: 0.4, y: 3.6, w: 0.24, d: 0.55, seed: 14.8 },
    ];
    this.crevices = crevices.map((c) => ({
      center: new THREE.Vector3(c.x, c.y, -4.9),
      width: c.w, depth: c.d,
    }));
    // direct XY wall builder (vertical plane at z ≈ -5.15)
    const W = 15, H = 6.6, RX = 130, RY = 66;
    const pos = [], uv = [], col = [], idx = [];
    const meta = [];
    const at = (i, j) => j * (RX + 1) + i;
    for (let j = 0; j <= RY; j++) {
      for (let i = 0; i <= RX; i++) {
        const u = i / RX, v = j / RY;
        const x = (u - 0.5) * W, h = v * H;
        let z = N.fbm3(x * 0.5, h * 0.5, 3.3, 4) * 0.20
          + N.fbm3(x * 2.2, h * 2.2, 8.8, 3) * 0.08;   // bumps toward +z
        let recess = 0;
        for (const c of crevices) {
          const wob = 0.20 * N.noise2(h * 0.85 + c.seed, c.seed * 2.1);
          const halfW = c.w * (0.55 + 0.45 * (N.noise2(h * 1.6 + c.seed, 4.4) * 0.5 + 0.5));
          const taper = smoothstep(c.y - 1.7, c.y - 0.6, h) * (1 - smoothstep(c.y + 1.1, c.y + 2.3, h));
          const dd = Math.abs(x - c.x - wob);
          const r = Math.exp(-((dd / halfW) ** 2)) * c.d * clamp(taper, 0, 1);
          recess = Math.max(recess, r);
        }
        z -= recess;
        const lip = smoothstep(5.7, 6.55, h) * (0.55 + 0.2 * N.noise2(x * 0.9, 2.2));
        z += lip;
        let ao = 1 - 0.9 * smoothstep(0.08, 0.9, recess);
        ao *= 0.82 + 0.18 * smoothstep(0, 1.6, h);
        pos.push(x, h, -5.15 + z);
        uv.push(u * 22, v * 11);
        const a = clamp(ao, 0.04, 1);
        col.push(a, a, a);
        meta.push({ recess, lip, h });
      }
    }
    for (let j = 0; j < RY; j++) {
      for (let i = 0; i < RX; i++) {
        const flip = (i + j) % 2 === 0;
        if (flip) idx.push(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i, j + 1));
        else idx.push(at(i, j), at(i + 1, j), at(i, j + 1), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1));
      }
    }
    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
    geo.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));
    geo.setAttribute('color', new THREE.Float32BufferAttribute(col, 3));
    geo.setIndex(idx);
    geo.computeVertexNormals();
    // wall gets gentler bump mapping than boulders (reads as stone, not sponge)
    const wallMat = this.materials.rockMat.clone();
    wallMat.normalScale = new THREE.Vector2(0.28, 0.28);
    const mesh = new THREE.Mesh(geo, wallMat);
    mesh.name = 'wall';
    this.wallMesh = mesh;
    this._meshes.push(mesh);
  }

  _buildBoulders(rockMat) {
    const N = this.noise, rng = this.rng;
    const defs = [
      [2.75, 0.0, 0.15, 1.05], [0.15, 0, 2.75, 0.78], [-1.25, 0, 1.5, 0.6],
      [2.3, 0, 2.1, 0.62], [-3.7, 0, -4.3, 1.0], [1.9, 0, -4.5, 1.25],
      [-0.7, 0, -4.8, 0.72], [-4.9, 0, 1.7, 0.88], [4.7, 0, 3.3, 1.15],
      [4.1, 0, -2.0, 0.66], [-5.6, 0, -1.2, 0.8], [0.9, 0, -2.6, 0.5],
    ];
    const geos = [];
    defs.forEach((d, i) => {
      const [px, py, pz, r] = d;
      const g = new THREE.IcosahedronGeometry(r, 4);
      const p = g.attributes.position;
      const v = new THREE.Vector3();
      const seedOff = i * 13.7;
      for (let k = 0; k < p.count; k++) {
        v.fromBufferAttribute(p, k);
        const nrm = v.clone().normalize();
        const bump = N.fbm3(v.x * 1.6 + seedOff, v.y * 1.6, v.z * 1.6, 4) * 0.32
          + N.fbm3(v.x * 5.5, v.y * 5.5 + seedOff, v.z * 5.5, 3) * 0.07;
        v.addScaledVector(nrm, bump * r);
        v.y *= 0.82;                       // squat boulders
        p.setXYZ(k, v.x, v.y, v.z);
      }
      g.computeVertexNormals();
      g.computeBoundingBox();
      const minY = g.boundingBox.min.y;
      const yaw = rng.range(0, Math.PI * 2);
      const m = new THREE.Matrix4()
        .makeRotationY(yaw)
        .setPosition(px, py - minY + 0.02, pz);
      g.applyMatrix4(m);
      geos.push(g);
    });
    // manual merge (all Icosahedron → same attributes)
    const merged = mergeGeoms(geos);
    const mesh = new THREE.Mesh(merged, rockMat);
    mesh.name = 'boulders';
    this.boulderMesh = mesh;
    this._meshes.push(mesh);
  }

  // --- branch ---------------------------------------------------------------
  _buildBranch(barkMat) {
    const N = this.noise;
    const pts = [
      new THREE.Vector3(-6.6, 0.12, -2.9),
      new THREE.Vector3(-4.7, 0.62, -2.0),
      new THREE.Vector3(-2.7, 1.12, -0.7),
      new THREE.Vector3(-0.7, 1.38, 0.35),
      new THREE.Vector3(1.3, 1.12, 1.0),
      new THREE.Vector3(3.2, 0.6, 1.95),
      new THREE.Vector3(5.0, 0.16, 3.1),
    ];
    this.branchCurve = new THREE.CatmullRomCurve3(pts, false, 'catmullrom', 0.4);
    const geos = [];
    geos.push(this._tubeAlong(this.branchCurve, 46, (t) => (0.085 * (1 - t * 0.72)) ));
    // forks
    const f1a = 0.32, f2a = 0.58;
    const mk = (t0, dir, len) => {
      const base = this.branchCurve.getPoint(t0);
      const sub = new THREE.CatmullRomCurve3([
        base,
        base.clone().addScaledVector(dir, len * 0.5).add(new THREE.Vector3(0, len * 0.3, 0)),
        base.clone().addScaledVector(dir, len).add(new THREE.Vector3(0, len * 0.62, 0)),
      ]);
      geos.push(this._tubeAlong(sub, 16, (t) => 0.04 * (1 - t * 0.8) + 0.006));
      return sub;
    };
    this.fork1 = mk(f1a, new THREE.Vector3(-0.4, 0.55, 0.75).normalize(), 1.5);
    this.fork2 = mk(f2a, new THREE.Vector3(0.55, 0.5, -0.65).normalize(), 1.25);
    this.fork3 = mk(0.78, new THREE.Vector3(-0.3, 0.7, 0.6).normalize(), 0.9);
    const merged = mergeGeoms(geos);
    const mesh = new THREE.Mesh(merged, barkMat);
    mesh.name = 'branch';
    this.branchMesh = mesh;
    this._meshes.push(mesh);
  }

  _tubeAlong(curve, segs, radiusFn) {
    const N = this.noise;
    const frames = curve.computeFrenetFrames(segs, false);
    const pos = [], uv = [], idx = [];
    const RAD = 7;
    for (let i = 0; i <= segs; i++) {
      const t = i / segs;
      const p = curve.getPointAt(t);
      const Nrm = frames.normals[i], B = frames.binormals[i];
      const r = radiusFn(t);
      for (let j = 0; j <= RAD; j++) {
        const a = (j / RAD) * Math.PI * 2;
        const bark = 1 + N.fbm3(Math.cos(a) * 2 + t * 9, Math.sin(a) * 2, t * 22, 3) * 0.35;
        const rr = r * bark;
        const x = p.x + (Nrm.x * Math.cos(a) + B.x * Math.sin(a)) * rr;
        const y = p.y + (Nrm.y * Math.cos(a) + B.y * Math.sin(a)) * rr;
        const z = p.z + (Nrm.z * Math.cos(a) + B.z * Math.sin(a)) * rr;
        pos.push(x, y, z);
        uv.push(j / RAD, t * 8);
      }
    }
    for (let i = 0; i < segs; i++) {
      for (let j = 0; j < RAD; j++) {
        const a = i * (RAD + 1) + j, b = a + RAD + 1;
        idx.push(a, b, a + 1, b, b + 1, a + 1);
      }
    }
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
    g.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));
    g.setIndex(idx);
    g.computeVertexNormals();
    return g;
  }

  // --- grass tufts near the crater (ref-1 detail) ---------------------------
  _buildGrass() {
    const rng = new RNG(this.seed ^ 0x60);
    const N = this.noise;
    const bladeGeo = new THREE.PlaneGeometry(0.035, 1, 1, 4);
    bladeGeo.translate(0, 0.5, 0);
    // bend blades
    const p = bladeGeo.attributes.position;
    for (let i = 0; i < p.count; i++) {
      const y = p.getY(i);
      const bend = Math.pow(y, 1.7) * 0.35;
      p.setZ(i, p.getZ(i) + bend);
      p.setX(i, p.getX(i) * (1 - y * 0.75));
    }
    bladeGeo.computeVertexNormals();
    const mat = new THREE.MeshStandardMaterial({
      color: 0x5d6b38, roughness: 0.9, side: THREE.DoubleSide, alphaTest: 0.4,
      vertexColors: false,
    });
    const count = 70;
    const inst = new THREE.InstancedMesh(bladeGeo, mat, count);
    const m = new THREE.Matrix4(), q = new THREE.Quaternion(), s = new THREE.Vector3();
    const e = new THREE.Euler();
    for (let i = 0; i < count; i++) {
      // cluster around crater + a couple of tufts elsewhere
      const useCrater = i < 48;
      let x, z;
      if (useCrater) {
        const th = rng.range(0, Math.PI * 2);
        const rr = rng.range(1.25, 2.1);
        x = this.crater.center.x + Math.cos(th) * rr * 1.12;
        z = this.crater.center.z + Math.sin(th) * rr;
      } else {
        x = rng.range(-6, 6); z = rng.range(-4.5, 4.5);
      }
      const y = N.fbm3(x * 0.5, 0.3, z * 0.5, 4) * 0.22 - 0.02;
      e.set(rng.range(-0.2, 0.2), rng.range(0, Math.PI * 2), rng.range(-0.25, 0.25));
      q.setFromEuler(e);
      const h = rng.range(0.25, 0.75);
      s.set(rng.range(0.7, 1.5), h, 1);
      m.compose(new THREE.Vector3(x, y, z), q, s);
      inst.setMatrixAt(i, m);
    }
    inst.castShadow = true;
    inst.name = 'grass';
    this.grassMesh = inst;
    this._meshes.push(inst);
  }

  // --- anchor pools ---------------------------------------------------------
  _buildAnchorPools() {
    // Sample surface points from real geometry (area-weighted) and keep normals.
    const rng = new RNG(this.seed ^ 0xb00);
    const N = this.noise;
    const pushPool = (name, mesh, count, filter) => {
      const pool = this.pools[name];
      if (!mesh) return;
      const geo = mesh.geometry;
      const pos = geo.attributes.position;
      const nrm = geo.attributes.normal;
      const idx = geo.index;
      const triCount = idx ? idx.count / 3 : pos.count / 3;
      // cumulative area for weighted sampling
      const areas = new Float32Array(triCount);
      let total = 0;
      const va = new THREE.Vector3(), vb = new THREE.Vector3(), vc = new THREE.Vector3(), ab = new THREE.Vector3(), ac = new THREE.Vector3();
      const gi = (t, k) => idx ? idx.getX(t * 3 + k) : t * 3 + k;
      for (let t = 0; t < triCount; t++) {
        va.fromBufferAttribute(pos, gi(t, 0));
        vb.fromBufferAttribute(pos, gi(t, 1));
        vc.fromBufferAttribute(pos, gi(t, 2));
        ab.subVectors(vb, va); ac.subVectors(vc, va);
        const a = ab.cross(ac).length() * 0.5;
        total += a; areas[t] = total;
      }
      let attempts = 0;
      while (pool.length < count && attempts < count * 30) {
        attempts++;
        const r = rng.next() * total;
        // binary search
        let lo = 0, hi = triCount - 1;
        while (lo < hi) { const mid = (lo + hi) >> 1; if (areas[mid] < r) lo = mid + 1; else hi = mid; }
        const t = lo;
        let u = rng.next(), v = rng.next();
        if (u + v > 1) { u = 1 - u; v = 1 - v; }
        va.fromBufferAttribute(pos, gi(t, 0));
        vb.fromBufferAttribute(pos, gi(t, 1));
        vc.fromBufferAttribute(pos, gi(t, 2));
        const p = new THREE.Vector3()
          .copy(va).addScaledVector(vb.clone().sub(va), u)
          .addScaledVector(vc.clone().sub(va), v);
        const na = new THREE.Vector3().fromBufferAttribute(nrm, gi(t, 0));
        const nb = new THREE.Vector3().fromBufferAttribute(nrm, gi(t, 1));
        const nc = new THREE.Vector3().fromBufferAttribute(nrm, gi(t, 2));
        const n = new THREE.Vector3()
          .copy(na).addScaledVector(nb.clone().sub(na), u)
          .addScaledVector(nc.clone().sub(na), v).normalize();
        if (filter && !filter(p, n)) continue;
        pool.push({ p, n });
      }
    };

    // rim: ground around crater mouth (jagged, sloped)
    pushPool('rim', this.groundMesh, 420, (p) => {
      const dx = (p.x - this.crater.center.x) / 1.12, dz = p.z - this.crater.center.z;
      const d = Math.hypot(dx, dz);
      return d > this.crater.radius * 0.98 && d < this.crater.radius * 2.0 && p.y > -0.75;
    });
    pushPool('boulder', this.boulderMesh, 380, (p, n) => n.y > -0.15);
    pushPool('branch', this.branchMesh, 240, (p, n) => n.y > -0.55);
    pushPool('wall', this.wallMesh, 340, (p) => p.z > -5.6);
    pushPool('ledge', this.wallMesh, 130, (p) => p.y > 5.4);
    pushPool('ground', this.groundMesh, 300, (p) => {
      const dx = (p.x - this.crater.center.x) / 1.12, dz = p.z - this.crater.center.z;
      return Math.hypot(dx, dz) > this.crater.radius * 2.1;
    });
  }

  /** Weighted sample of anchor candidates from a named pool. */
  sample(rng, zone, count) {
    const pool = this.pools[zone] || [];
    const out = [];
    if (!pool.length) return out;
    for (let i = 0; i < count; i++) out.push(pool[rng.int(0, pool.length - 1)]);
    return out;
  }

  /** Point on a specific funnel/crevice placement. */
  getFunnelPlacements() {
    const c = this.crater;
    const out = [{
      kind: 'ground',
      center: new THREE.Vector3(c.center.x, -0.18, c.center.z),
      axis: new THREE.Vector3(0, -1, 0),
      radius: c.radius * 0.92,
      up: new THREE.Vector3(0, 1, 0),
    }];
    for (const cr of this.crevices) {
      out.push({
        kind: 'wall',
        center: new THREE.Vector3(cr.center.x, cr.center.y, -4.92),
        axis: new THREE.Vector3(0, 0, -1),
        radius: cr.width * 0.85,
        up: new THREE.Vector3(0, 1, 0),
      });
    }
    return out;
  }
}

// --- tiny geometry merger (position/normal/uv/color tolerant) ---------------
export function mergeGeoms(geos) {
  let vCount = 0, iCount = 0;
  const hasColor = geos[0].attributes.color != null;
  for (const g of geos) {
    vCount += g.attributes.position.count;
    iCount += g.index ? g.index.count : g.attributes.position.count;
  }
  const pos = new Float32Array(vCount * 3);
  const nrm = new Float32Array(vCount * 3);
  const uv = new Float32Array(vCount * 2);
  const col = hasColor ? new Float32Array(vCount * 3) : null;
  const index = new Uint32Array(iCount);
  let vo = 0, io = 0;
  for (const g of geos) {
    const p = g.attributes.position;
    const n = g.attributes.normal;
    const t = g.attributes.uv;
    const c = g.attributes.color;
    pos.set(p.array.subarray ? p.array.subarray(0, p.count * 3) : p.array, vo * 3);
    if (n) nrm.set(n.array.subarray(0, n.count * 3), vo * 3);
    if (t) uv.set(t.array.subarray(0, t.count * 2), vo * 2);
    if (c && col) col.set(c.array.subarray(0, c.count * 3), vo * 3);
    if (g.index) {
      for (let i = 0; i < g.index.count; i++) index[io + i] = g.index.getX(i) + vo;
      io += g.index.count;
    } else {
      for (let i = 0; i < p.count; i++) index[io + i] = i + vo;
      io += p.count;
    }
    vo += p.count;
  }
  const out = new THREE.BufferGeometry();
  out.setAttribute('position', new THREE.BufferAttribute(pos, 3));
  out.setAttribute('normal', new THREE.BufferAttribute(nrm, 3));
  out.setAttribute('uv', new THREE.BufferAttribute(uv, 2));
  if (col) out.setAttribute('color', new THREE.BufferAttribute(col, 3));
  out.setIndex(new THREE.BufferAttribute(index, 1));
  out.computeVertexNormals();
  return out;
}
