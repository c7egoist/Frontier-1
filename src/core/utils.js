// ---------------------------------------------------------------------------
// utils.js — geometry math shared by web generation & spider locomotion:
// catenary curves, closest-point queries, spatial hash grid, mesh helpers.
// ---------------------------------------------------------------------------
import * as THREE from 'three';

// --- closest point on segment (capsule axis) --------------------------------
export function closestOnSegment(p, a, b, out = new THREE.Vector3()) {
  const abx = b.x - a.x, aby = b.y - a.y, abz = b.z - a.z;
  const apx = p.x - a.x, apy = p.y - a.y, apz = p.z - a.z;
  const len2 = abx * abx + aby * aby + abz * abz;
  let t = len2 > 1e-12 ? (apx * abx + apy * aby + apz * abz) / len2 : 0;
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  out.set(a.x + abx * t, a.y + aby * t, a.z + abz * t);
  return t;
}

export function distToSegment(p, a, b) {
  const c = closestOnSegment(p, a, b, _tmpV1);
  return c.distanceTo(p);
}

// --- closest point on triangle (Ericson, Real-Time Collision Detection) -----
const _ab = new THREE.Vector3(), _ac = new THREE.Vector3(), _ap = new THREE.Vector3();
const _bp = new THREE.Vector3(), _cp = new THREE.Vector3();
export function closestOnTriangle(p, a, b, c, out = new THREE.Vector3()) {
  _ab.subVectors(b, a); _ac.subVectors(c, a); _ap.subVectors(p, a);
  const d1 = _ab.dot(_ap), d2 = _ac.dot(_ap);
  if (d1 <= 0 && d2 <= 0) return out.copy(a);
  _bp.subVectors(p, b);
  const d3 = _ab.dot(_bp), d4 = _ac.dot(_bp);
  if (d3 >= 0 && d4 <= d3) return out.copy(b);
  const vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) {
    const v = d1 / (d1 - d3);
    return out.copy(a).addScaledVector(_ab, v);
  }
  _cp.subVectors(p, c);
  const d5 = _ab.dot(_cp), d6 = _ac.dot(_cp);
  if (d6 >= 0 && d5 <= d6) return out.copy(c);
  const vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) {
    const w = d2 / (d2 - d6);
    return out.copy(a).addScaledVector(_ac, w);
  }
  const va = d3 * d6 - d5 * d4;
  if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
    const w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
    return out.copy(b).addScaledVector(_cp.subVectors(c, b), w);
  }
  const denom = 1 / (va + vb + vc);
  const v = vb * denom, w = vc * denom;
  return out.copy(a).addScaledVector(_ab, v).addScaledVector(_ac, w);
}

const _tmpV1 = new THREE.Vector3();

// --- catenary-like sag between two points -----------------------------------
/**
 * Sample a sagging curve from a→b. sag = extra length ratio (0 = straight).
 * Returns array of Vector3 with `segments+1` points.
 */
export function saggingCurve(a, b, segments, sag, noise = null, noiseAmp = 0, noiseFreq = 1, out = []) {
  out.length = 0;
  const dir = new THREE.Vector3().subVectors(b, a);
  const dist = dir.length();
  const up = new THREE.Vector3(0, 1, 0);
  const side = new THREE.Vector3().crossVectors(dir, up);
  if (side.lengthSq() < 1e-8) side.set(1, 0, 0);
  side.normalize();
  const perp = new THREE.Vector3().crossVectors(side, dir).normalize();
  const mid = new THREE.Vector3().addVectors(a, b).multiplyScalar(0.5);
  for (let i = 0; i <= segments; i++) {
    const t = i / segments;
    const p = new THREE.Vector3().lerpVectors(a, b, t);
    // parabolic sag ≈ catenary for shallow spans
    const sagProfile = 4 * t * (1 - t);
    const elong = 1 + sag * 0.9;
    p.y -= sag * dist * sagProfile * 0.5;
    p.addScaledVector(side, sag * dist * 0.06 * Math.sin(t * Math.PI) * elong);
    if (noise) {
      const n = noise.fbm3(p.x * noiseFreq, p.y * noiseFreq, p.z * noiseFreq, 3);
      const n2 = noise.noise3(p.x * noiseFreq * 2.7 + 13.1, p.y * noiseFreq * 2.7, p.z * noiseFreq * 2.7);
      p.addScaledVector(side, (n * 0.7 + n2 * 0.3) * noiseAmp);
      p.addScaledVector(perp, noise.noise3(p.x * noiseFreq * 1.9, p.y * noiseFreq * 1.9 + 7.7, p.z * noiseFreq * 1.9) * noiseAmp * 0.7);
      p.y += noise.noise3(p.x * noiseFreq * 1.3 + 3.3, p.y * noiseFreq * 1.3, p.z * noiseFreq * 1.3 + 9.1) * noiseAmp * 0.5;
    }
    out.push(p);
  }
  return out;
}

// --- spatial hash grid for web geometry queries -----------------------------
export class SpatialHash {
  constructor(cell = 0.25) {
    this.cell = cell;
    this.map = new Map();
    this.segments = [];   // {a, b, r, tag}
    this.tris = [];       // {a, b, c, n, tag}
  }
  _key(x, y, z) {
    const c = this.cell;
    return `${Math.floor(x / c)},${Math.floor(y / c)},${Math.floor(z / c)}`;
  }
  _cellsForBox(min, max) {
    const c = this.cell;
    const out = [];
    for (let x = Math.floor(min.x / c); x <= Math.floor(max.x / c); x++)
      for (let y = Math.floor(min.y / c); y <= Math.floor(max.y / c); y++)
        for (let z = Math.floor(min.z / c); z <= Math.floor(max.z / c); z++)
          out.push(`${x},${y},${z}`);
    return out;
  }
  addSegment(a, b, r = 0.01, tag = 0) {
    const idx = this.segments.length;
    this.segments.push({ a: a.clone(), b: b.clone(), r, tag });
    const min = new THREE.Vector3(Math.min(a.x, b.x) - r, Math.min(a.y, b.y) - r, Math.min(a.z, b.z) - r);
    const max = new THREE.Vector3(Math.max(a.x, b.x) + r, Math.max(a.y, b.y) + r, Math.max(a.z, b.z) + r);
    for (const k of this._cellsForBox(min, max)) {
      let arr = this.map.get(k);
      if (!arr) { arr = { s: [], t: [] }; this.map.set(k, arr); }
      arr.s.push(idx);
    }
  }
  addTriangle(a, b, c, tag = 0) {
    const idx = this.tris.length;
    const n = new THREE.Vector3().subVectors(b, a).cross(new THREE.Vector3().subVectors(c, a)).normalize();
    this.tris.push({ a: a.clone(), b: b.clone(), c: c.clone(), n, tag });
    const min = new THREE.Vector3(
      Math.min(a.x, b.x, c.x), Math.min(a.y, b.y, c.y), Math.min(a.z, b.z, c.z));
    const max = new THREE.Vector3(
      Math.max(a.x, b.x, c.x), Math.max(a.y, b.y, c.y), Math.max(a.z, b.z, c.z));
    for (const k of this._cellsForBox(min, max)) {
      let arr = this.map.get(k);
      if (!arr) { arr = { s: [], t: [] }; this.map.set(k, arr); }
      arr.t.push(idx);
    }
  }

  /**
   * Nearest web geometry to point p within maxDist.
   * Returns { point, normal, dist, type:'strand'|'sheet', tangent? } or null.
   * `preferSide`: for strands, flip normal to align with given direction.
   */
  query(p, maxDist = 0.25, out = {}) {
    const c = this.cell;
    const r = Math.max(maxDist, c);
    const minK = [Math.floor((p.x - r) / c), Math.floor((p.y - r) / c), Math.floor((p.z - r) / c)];
    const maxK = [Math.floor((p.x + r) / c), Math.floor((p.y + r) / c), Math.floor((p.z + r) / c)];
    let best = null, bestD = maxDist;
    const cand = new THREE.Vector3();
    const seenS = _seenS, seenT = _seenT;
    seenS.clear(); seenT.clear();
    for (let x = minK[0]; x <= maxK[0]; x++)
      for (let y = minK[1]; y <= maxK[1]; y++)
        for (let z = minK[2]; z <= maxK[2]; z++) {
          const arr = this.map.get(`${x},${y},${z}`);
          if (!arr) continue;
          for (const si of arr.s) {
            if (seenS.has(si)) continue; seenS.add(si);
            const s = this.segments[si];
            closestOnSegment(p, s.a, s.b, cand);
            const d = cand.distanceTo(p) - s.r;
            if (d < bestD) {
              bestD = d;
              const tangent = new THREE.Vector3().subVectors(s.b, s.a).normalize();
              const up = new THREE.Vector3(0, 1, 0);
              const n = new THREE.Vector3().crossVectors(tangent, up);
              if (n.lengthSq() < 1e-6) n.set(1, 0, 0);
              n.normalize();
              // orient normal upward-ish
              if (n.y < 0) n.negate();
              best = { point: cand.clone(), normal: n, dist: d, type: 'strand', tangent, tag: s.tag };
            }
          }
          for (const ti of arr.t) {
            if (seenT.has(ti)) continue; seenT.add(ti);
            const t = this.tris[ti];
            closestOnTriangle(p, t.a, t.b, t.c, cand);
            const d = cand.distanceTo(p);
            if (d < bestD) {
              bestD = d;
              best = { point: cand.clone(), normal: t.n.clone(), dist: d, type: 'sheet', tag: t.tag };
            }
          }
        }
    return best;
  }

  clear() {
    this.map.clear();
    this.segments.length = 0;
    this.tris.length = 0;
  }
}
const _seenS = new Set(), _seenT = new Set();

// --- misc -------------------------------------------------------------------
export function smoothstep(e0, e1, x) {
  const t = Math.min(1, Math.max(0, (x - e0) / (e1 - e0)));
  return t * t * (3 - 2 * t);
}

export function clamp(x, a, b) { return x < a ? a : x > b ? b : x; }
export function lerp(a, b, t) { return a + (b - a) * t; }

/** Dispose a mesh's geometry (materials are shared → left alone). */
export function disposeObject(obj) {
  obj.traverse((o) => {
    if (o.geometry) o.geometry.dispose();
  });
}
