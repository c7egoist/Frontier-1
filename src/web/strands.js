// ---------------------------------------------------------------------------
// strands.js — builds individual silk strands as instanced tube segments.
// Three structural classes (matching real web anatomy):
//   * structural — load-bearing bridge lines between anchor points (thicker)
//   * fine       — scaffold/auxiliary threads tying the network together
//   * fuzz       — dense short fibres matting sheet surfaces (cottony density)
// Every strand is a sagging, noise-perturbed polyline with per-segment radius,
// tint and alpha variation; broken strands are emitted as truncated pieces.
// ---------------------------------------------------------------------------
import * as THREE from 'three';
import { RNG, Noise } from '../core/rng.js';

const GEOM_CACHE = new Map();
function segGeometry(radial) {
  if (!GEOM_CACHE.has(radial)) {
    const g = new THREE.CylinderGeometry(1, 1, 1, radial, 1, true);
    GEOM_CACHE.set(radial, g);
  }
  return GEOM_CACHE.get(radial);
}

export class StrandBuilder {
  constructor(seed) {
    this.rng = new RNG(seed ^ 0x5e11);
    this.noise = new Noise(seed ^ 0x5e11);
    this.buckets = {
      structural: { items: [], radial: 6 },
      fine: { items: [], radial: 4 },
      fuzz: { items: [], radial: 3 },
    };
  }

  /**
   * Add one strand from a polyline of points.
   * opts: { type, radius, alpha, tint:THREE.Color, jitter, taper }
   */
  addStrand(points, opts = {}) {
    const {
      type = 'fine', radius = 0.004, alpha = 0.75,
      tint = null, taper = 0.35, broken = 0,
    } = opts;
    const bucket = this.buckets[type];
    if (!bucket || points.length < 2) return;

    // occasionally emit only a middle portion (broken / loose thread)
    let segs = [];
    let lo = 0, hi = points.length - 1;
    if (broken > 0 && this.rng.chance(broken)) {
      lo = this.rng.int(0, Math.floor(points.length * 0.4));
      hi = this.rng.int(Math.ceil(points.length * 0.6), points.length - 1);
      if (hi - lo < 2) { lo = 0; hi = points.length - 1; }
    }
    const baseTint = tint || new THREE.Color(1, 1, 1);
    const grey = this.rng.range(0.7, 0.97);
    const warm = this.rng.range(-0.03, 0.05);
    const c = new THREE.Color(
      baseTint.r * grey * (1 + warm),
      baseTint.g * grey,
      baseTint.b * grey * (1 - warm * 0.6),
    );
    const rVar = 1 + this.rng.gauss() * 0.35;   // per-strand thickness variation
    const aVar = 0.75 + this.rng.range(0, 0.5);

    for (let i = lo; i < hi; i++) {
      const t0 = (i - lo) / Math.max(1, hi - lo - 1);
      const t1 = (i + 1 - lo) / Math.max(1, hi - lo - 1);
      // taper toward strand ends (attachment points thin out)
      const taperK0 = 1 - taper * Math.pow(1 - t0, 2);
      const taperK1 = 1 - taper * Math.pow(1 - t1, 2);
      const r0 = radius * rVar * taperK0 * (1 + this.rng.gauss() * 0.08);
      const r1 = radius * rVar * taperK1 * (1 + this.rng.gauss() * 0.08);
      bucket.items.push({
        a: points[i], b: points[i + 1],
        r: (r0 + r1) * 0.5,
        alpha: Math.min(1, alpha * aVar * (0.95 + 0.1 * Math.sin(t0 * 9.3))),
        color: c,
      });
    }
  }

  /** Convenience: add a strand as gently wavy, sagging polyline between points. */
  addBridge(a, b, opts = {}) {
    const {
      segments = 14, sag = 0.12, wobble = 0.02, wobbleFreq = 1.0,
    } = opts;
    const pts = [];
    const dir = new THREE.Vector3().subVectors(b, a);
    const dist = dir.length();
    const up = new THREE.Vector3(0, 1, 0);
    let side = new THREE.Vector3().crossVectors(dir, up);
    if (side.lengthSq() < 1e-8) side.set(1, 0, 0);
    side.normalize();
    const perp = new THREE.Vector3().crossVectors(side, dir).normalize();
    const N = this.noise;
    const off = this.rng.range(0, 40);
    // lateral sway budget: gentle curves, never zigzags
    const amp = Math.min(wobble * dist * 0.10, 0.06);
    for (let i = 0; i <= segments; i++) {
      const t = i / segments;
      const p = new THREE.Vector3().lerpVectors(a, b, t);
      const prof = 4 * t * (1 - t);
      p.y -= sag * dist * prof * 0.5;
      const n1 = N.fbm3(t * wobbleFreq + off, off * 0.7, 3.1, 2);
      const n2 = N.noise3(t * wobbleFreq * 1.9 + off, 11.7, off);
      const sway = Math.sin(t * Math.PI * 2 + off) * 0.4;
      p.addScaledVector(side, (n1 * 0.7 + n2 * 0.3 + sway) * amp);
      p.addScaledVector(perp, N.noise3(t * wobbleFreq * 1.3, off + 5.2, 2.4) * amp * 0.65);
      pts.push(p);
    }
    this.addStrand(pts, opts);
    return pts;
  }

  /** Build InstancedMesh group. Returns { group, counts }. */
  build(material) {
    const group = new THREE.Group();
    const counts = {};
    const m = new THREE.Matrix4();
    const q = new THREE.Quaternion();
    const up = new THREE.Vector3(0, 1, 0);
    const dir = new THREE.Vector3();
    const mid = new THREE.Vector3();
    const scale = new THREE.Vector3();
    for (const [name, bucket] of Object.entries(this.buckets)) {
      const items = bucket.items;
      counts[name] = items.length;
      if (!items.length) continue;
      const geo = new THREE.InstancedBufferGeometry();
      const src = segGeometry(bucket.radial);
      geo.index = src.index;
      geo.attributes.position = src.attributes.position;
      geo.attributes.normal = src.attributes.normal;
      geo.attributes.uv = src.attributes.uv;

      const mesh = new THREE.InstancedMesh(geo, material, items.length);
      geo.instanceCount = items.length;
      const alpha = new Float32Array(items.length);
      const tints = new Float32Array(items.length * 3);
      for (let i = 0; i < items.length; i++) {
        const it = items[i];
        dir.subVectors(it.b, it.a);
        const len = dir.length();
        if (len < 1e-6) { m.makeScale(0, 0, 0); mesh.setMatrixAt(i, m); continue; }
        dir.multiplyScalar(1 / len);
        mid.addVectors(it.a, it.b).multiplyScalar(0.5);
        q.setFromUnitVectors(up, dir);
        // slight overlap closes the nick-gaps at segment joints
        scale.set(it.r, len + it.r * 1.4, it.r);
        m.compose(mid, q, scale);
        mesh.setMatrixAt(i, m);
        alpha[i] = it.alpha;
        tints[i * 3] = it.color.r;
        tints[i * 3 + 1] = it.color.g;
        tints[i * 3 + 2] = it.color.b;
      }
      geo.setAttribute('aAlpha', new THREE.InstancedBufferAttribute(alpha, 1));
      geo.setAttribute('aTint', new THREE.InstancedBufferAttribute(tints, 3));
      mesh.instanceMatrix.needsUpdate = true;
      // fuzz is sub-pixel cosmetic fibre — not worth a shadow-pass draw
      mesh.castShadow = name !== 'fuzz';
      mesh.receiveShadow = false;
      mesh.frustumCulled = false;
      mesh.name = `strands-${name}`;
      mesh.userData.bucket = name;
      group.add(mesh);
    }
    return { group, counts };
  }
}
