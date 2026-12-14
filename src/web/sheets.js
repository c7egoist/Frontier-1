// ---------------------------------------------------------------------------
// sheets.js — dense silk sheet generator.
// A sheet is a triangulated membrane spanning an ordered boundary loop of real
// surface anchor points: radial (polar) parameterisation + gravity sag along
// the in-plane down direction + fbm wrinkle/fold displacement + per-layer
// offsets → genuinely three-dimensional, overlapping, torn silk layers.
// ---------------------------------------------------------------------------
import * as THREE from 'three';
import { Noise, RNG } from '../core/rng.js';
import { smoothstep, clamp } from '../core/utils.js';

const WORLD_DOWN = new THREE.Vector3(0, -1, 0);

function sampleLoop(boundary, count) {
  // resample closed loop to `count` evenly spaced points (chord-length param)
  const n = boundary.length;
  const cum = [0];
  for (let i = 1; i <= n; i++) {
    cum.push(cum[i - 1] + boundary[i % n].distanceTo(boundary[i - 1]));
  }
  const total = cum[n];
  const out = [];
  for (let k = 0; k < count; k++) {
    const target = (k / count) * total;
    let lo = 0;
    while (lo < n && cum[lo + 1] < target) lo++;
    const seg = cum[lo + 1] - cum[lo] || 1;
    const t = (target - cum[lo]) / seg;
    out.push(new THREE.Vector3().lerpVectors(boundary[lo], boundary[(lo + 1) % n], t));
  }
  return out;
}

export function buildSheet(opts) {
  const {
    boundary,
    layers = 3,
    seed = 1,
    resTheta = 56,
    resRadial = 24,
    sag = 0.6,
    tension = 0.4,
    irregularity = 0.7,
    coverage = 0.75,
    tearAmount = 0.55,
    layerSpacing = 0.05,
    holeWorld = null,      // {center:Vector3, radius} → forced opening
    name = 'sheet',
    fibreScale = 3.0,
    alphaBase = 0.8,
    shadeBase = 1.0,
  } = opts;

  if (!boundary || boundary.length < 6) return null;

  const noise = new Noise(seed);
  const rng = new RNG(seed ^ 0x1d5);
  const M = 128;
  const loop = sampleLoop(boundary, M);

  const C = new THREE.Vector3();
  for (const p of loop) C.add(p);
  C.multiplyScalar(1 / loop.length);

  // best-fit plane normal (Newell)
  const N = new THREE.Vector3();
  for (let i = 0; i < M; i++) {
    const a = loop[i], b = loop[(i + 1) % M];
    N.x += (a.y - b.y) * (a.z + b.z);
    N.y += (a.z - b.z) * (a.x + b.x);
    N.z += (a.x - b.x) * (a.y + b.y);
  }
  N.normalize();
  if (N.y < -0.4) N.negate();               // keep horizontal sheets up-facing

  // gravity direction for sag: in-plane component of world-down, blended with
  // out-of-plane billow for vertical sheets
  const inPlane = WORLD_DOWN.clone().addScaledVector(N, -WORLD_DOWN.dot(N));
  let sagDir;
  if (inPlane.lengthSq() > 0.09) {
    sagDir = inPlane.normalize().lerp(N.clone().negate(), 0.35).normalize();
  } else {
    sagDir = N.clone().negate();
  }

  let meanR = 0;
  const radii = loop.map((p) => { const r = p.distanceTo(C); meanR += r; return r; });
  meanR /= M;

  const layerGroup = new THREE.Group();
  layerGroup.name = name;
  const allTris = [];

  for (let l = 0; l < layers; l++) {
    const lSeed = seed * 7 + l * 1013;
    const lNoise = new Noise(lSeed);
    const lRng = new RNG(lSeed ^ 0x77);
    const layerT = layers > 1 ? l / (layers - 1) - 0.5 : 0;   // -0.5..0.5
    const offN = layerT * layerSpacing * (1.4 + 0.9 * lRng.next());
    const scaleJit = 1 + layerT * 0.055 * (0.5 + irregularity);

    const RT = resTheta, RR = resRadial;
    const cols = RT + 1, rows = RR + 1;
    const pos = new Float32Array(cols * rows * 3);
    const uv = new Float32Array(cols * rows * 2);
    const edge = new Float32Array(cols * rows);
    const shade = new Float32Array(cols * rows);
    const ttGrid = new Float32Array(cols * rows);
    const thGrid = new Float32Array(cols * rows);
    const keptQuad = new Uint8Array(RT * RR);
    const touchedByDel = new Uint8Array(cols * rows);

    const loopAt = (theta) => {
      let t = (theta / (Math.PI * 2)) % 1;
      if (t < 0) t += 1;
      const f = t * M;
      const i0 = Math.floor(f) % M;
      const i1 = (i0 + 1) % M;
      const fr = f - Math.floor(f);
      return new THREE.Vector3().lerpVectors(loop[i0], loop[i1], fr);
    };

    for (let j = 0; j < rows; j++) {
      for (let i = 0; i < cols; i++) {
        const idx = j * cols + i;
        const th0 = (i / RT) * Math.PI * 2;
        const tt0 = j / RR;
        // organic jitter of the parameterisation (irregular triangulation)
        const jTh = th0 + irregularity * 0.18 * lNoise.noise2(th0 * 1.9 + l, tt0 * 1.6)
          + (tt0 > 0.001 ? lRng.gauss() * 0.02 : 0);
        const jTt = clamp(tt0 * (1 + irregularity * 0.22 * lNoise.noise2(th0 * 1.4 + 9, tt0 * 2.1 + l))
          + (tt0 > 0 && tt0 < 1 ? lRng.gauss() * 0.011 : 0), 0, 1);
        thGrid[idx] = jTh; ttGrid[idx] = jTt;

        const B = loopAt(jTh);
        const p = new THREE.Vector3().lerpVectors(C, B, jTt);
        p.sub(C).multiplyScalar(scaleJit).add(C);

        // gravity sag (max at centre, zero at anchored edge)
        const sagLocal = sag * (0.55 + 0.75 * (lNoise.noise2(Math.cos(jTh) * 1.6, Math.sin(jTh) * 1.6) * 0.5 + 0.5));
        const sagAmt = sagLocal * meanR * 0.5 * (1 - 0.6 * tension) * (1 - jTt * jTt);
        p.addScaledVector(sagDir, sagAmt);

        // wrinkle / fold displacement along the sheet normal
        const wAmp = irregularity * (1 - 0.45 * tension) * (0.35 + 0.65 * jTt);
        const w = lNoise.fbm3(p.x * 2.4 + l * 3.1, p.y * 2.4, p.z * 2.4, 4) * 0.10 * wAmp
          + lNoise.fbm3(p.x * 6.8, p.y * 6.8 + l * 5.7, p.z * 6.8, 3) * 0.035 * wAmp
          + Math.sin(jTh * (3 + (l % 3)) + l * 2.1 + jTt * 4.2) * 0.03 * wAmp;
        p.addScaledVector(N, w);
        p.addScaledVector(N, offN);

        pos[idx * 3] = p.x; pos[idx * 3 + 1] = p.y; pos[idx * 3 + 2] = p.z;
        uv[idx * 2] = (i / RT) * 2.0;         // fibre texture wraps around
        uv[idx * 2 + 1] = jTt * 1.6;

        // shading: folds darker, deeper layers darker, edges near tear fade
        const foldShade = 0.78 + 0.22 * smoothstep(-0.05, 0.06, w);
        shade[idx] = shadeBase * foldShade * (1 - 0.13 * l) * (0.86 + 0.14 * jTt);
        edge[idx] = 1;
      }
    }

    // --- triangulation with noise-driven tears --------------------------------
    const centroid = new THREE.Vector3();
    const holeC = holeWorld ? holeWorld.center : null;
    const holeR = holeWorld ? holeWorld.radius : 0;
    const thKeep = coverage * 1.18 - tearAmount * 0.30; // higher = keep more
    for (let j = 0; j < RR; j++) {
      for (let i = 0; i < RT; i++) {
        const i00 = j * cols + i, i10 = j * cols + i + 1;
        const i01 = (j + 1) * cols + i, i11 = (j + 1) * cols + i + 1;
        // quad centroid for hole tests
        centroid.set(
          (pos[i00 * 3] + pos[i10 * 3] + pos[i01 * 3] + pos[i11 * 3]) * 0.25,
          (pos[i00 * 3 + 1] + pos[i10 * 3 + 1] + pos[i01 * 3 + 1] + pos[i11 * 3 + 1]) * 0.25,
          (pos[i00 * 3 + 2] + pos[i10 * 3 + 2] + pos[i01 * 3 + 2] + pos[i11 * 3 + 2]) * 0.25,
        );
        const thC = (thGrid[i00] + thGrid[i10]) * 0.5;
        let keep = true;
        // forced opening (funnel pass-through) with jagged rim
        if (holeC) {
          const dx = centroid.x - holeC.x, dz = centroid.z - holeC.z;
          const dy = (centroid.y - holeC.y) * 0.6;
          const d = Math.sqrt(dx * dx + dz * dz + dy * dy);
          const jag = 1 + 0.22 * lNoise.noise2(Math.cos(thC) * 3.1, Math.sin(thC) * 3.1);
          if (d < holeR * jag) keep = false;
        }
        if (keep) {
          // general tears: blobby holes + radial slits (fast in θ, slow in r)
          const blob = lNoise.fbm3(Math.cos(thC) * 4.3 + l * 7.7, Math.sin(thC) * 4.3, ttGrid[i00] * 5.2 + l, 4) * 0.5 + 0.5;
          const slit = lNoise.fbm3(Math.cos(thC) * 11.5 + 31.7, Math.sin(thC) * 11.5, ttGrid[i00] * 2.2 + l * 3.3, 3) * 0.5 + 0.5;
          const holeVal = Math.max(blob * 0.82 + 0.18 * (1 - ttGrid[i00]), slit * 1.06 - 0.06);
          if (holeVal > thKeep) keep = false;
        }
        keptQuad[j * RT + i] = keep ? 1 : 0;
        if (!keep) {
          touchedByDel[i00] = 1; touchedByDel[i10] = 1;
          touchedByDel[i01] = 1; touchedByDel[i11] = 1;
        }
      }
    }

    // torn-edge fade + index buffer
    const index = [];
    for (let j = 0; j < RR; j++) {
      for (let i = 0; i < RT; i++) {
        if (!keptQuad[j * RT + i]) continue;
        const i00 = j * cols + i, i10 = j * cols + i + 1;
        const i01 = (j + 1) * cols + i, i11 = (j + 1) * cols + i + 1;
        if ((i + j) % 2 === 0) {
          index.push(i00, i10, i11, i00, i11, i01);
        } else {
          index.push(i00, i10, i01, i10, i11, i01);
        }
      }
    }
    if (index.length === 0) continue;
    // two-ring fade: torn rims go wispy, second ring softens the transition
    const ring2 = new Uint8Array(cols * rows);
    for (let j = 0; j < rows; j++) {
      for (let i = 0; i < cols; i++) {
        const v = j * cols + i;
        if (!touchedByDel[v]) continue;
        if (i > 0) ring2[v - 1] = 1;
        if (i < cols - 1) ring2[v + 1] = 1;
        if (j > 0) ring2[v - cols] = 1;
        if (j < rows - 1) ring2[v + cols] = 1;
      }
    }
    for (let v = 0; v < cols * rows; v++) {
      if (touchedByDel[v]) edge[v] = 0.13;
      else if (ring2[v]) edge[v] = 0.48;
    }

    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.BufferAttribute(pos, 3));
    geo.setAttribute('uv', new THREE.BufferAttribute(uv, 2));
    geo.setAttribute('aEdge', new THREE.BufferAttribute(edge, 1));
    geo.setAttribute('aShade', new THREE.BufferAttribute(shade, 1));
    const layerAlpha = alphaBase * (1 - l * 0.14);
    geo.setAttribute('aAlpha', new THREE.BufferAttribute(new Float32Array(cols * rows).fill(layerAlpha), 1));
    geo.setAttribute('aTint', new THREE.BufferAttribute(new Float32Array(cols * rows * 3).fill(1), 3));
    geo.setIndex(index);
    geo.computeVertexNormals();

    // collect triangles for spatial index + sampling
    const P = geo.attributes.position.array;
    const NM = geo.attributes.normal.array;
    for (let t = 0; t < index.length; t += 3) {
      const a = index[t], b = index[t + 1], c = index[t + 2];
      allTris.push({
        a: new THREE.Vector3(P[a * 3], P[a * 3 + 1], P[a * 3 + 2]),
        b: new THREE.Vector3(P[b * 3], P[b * 3 + 1], P[b * 3 + 2]),
        c: new THREE.Vector3(P[c * 3], P[c * 3 + 1], P[c * 3 + 2]),
        n: new THREE.Vector3(NM[a * 3], NM[a * 3 + 1], NM[a * 3 + 2]),
        layer: l,
      });
    }

    const mesh = new THREE.Mesh(geo, opts.material);
    mesh.name = `${name}-L${l}`;
    // NB: translucent sheets must NOT cast depth shadows — the shadow pass
    // ignores alpha and would paint a solid black blanket over the ground.
    mesh.castShadow = false;
    mesh.receiveShadow = false;
    mesh.userData.sheet = name;
    layerGroup.add(mesh);
  }

  if (!layerGroup.children.length) return null;
  return {
    group: layerGroup,
    tris: allTris,
    centroid: C.clone(),
    normal: N.clone(),
    boundary: loop,
    name,
  };
}

/** Area-weighted sampler over a triangle list (areas computed once). */
export function makeTriSampler(tris) {
  const n = tris.length;
  const areas = new Float32Array(n);
  let total = 0;
  const ab = new THREE.Vector3(), ac = new THREE.Vector3();
  for (let i = 0; i < n; i++) {
    const t = tris[i];
    ab.subVectors(t.b, t.a); ac.subVectors(t.c, t.a);
    const a = ab.cross(ac).length() * 0.5;
    total += a; areas[i] = total;
  }
  return function sample(rng, out = new THREE.Vector3(), outN = new THREE.Vector3()) {
    if (!n || total <= 0) return null;
    const r = rng.next() * total;
    let lo = 0, hi = n - 1;
    while (lo < hi) { const mid = (lo + hi) >> 1; if (areas[mid] < r) lo = mid + 1; else hi = mid; }
    const t = tris[lo];
    let u = rng.next(), v = rng.next();
    if (u + v > 1) { u = 1 - u; v = 1 - v; }
    out.copy(t.a)
      .addScaledVector(ab.subVectors(t.b, t.a), u)
      .addScaledVector(ac.subVectors(t.c, t.a), v);
    outN.copy(t.n);
    if (outN.lengthSq() < 0.5) {
      outN.subVectors(t.b, t.a).cross(new THREE.Vector3().subVectors(t.c, t.a)).normalize();
    }
    return { point: out, normal: outN, tri: t };
  };
}
