// ---------------------------------------------------------------------------
// funnel.js — funnel-web retreat: a silk-lined tube whose broad, torn skirt
// flares across the surrounding surface and converges into a narrowing,
// progressively darker throat. Built as an irregular parametric grid
// (θ × profile) with organic dents, centreline wander and layered shells.
// Normals are oriented "out of the bell" so spiders can walk the inside.
// ---------------------------------------------------------------------------
import * as THREE from 'three';
import { Noise, RNG } from '../core/rng.js';
import { smoothstep, clamp } from '../core/utils.js';

export function buildFunnel(opts) {
  const {
    mouthCenter,
    axis,                       // unit, pointing INTO the retreat
    up = new THREE.Vector3(0, 1, 0),
    rMouth = 0.5,
    rFlare = 1.2,
    flareLift = 0.3,            // how far the attach ring sits against `axis`
    tubeLen = 1.1,
    rEnd = 0.09,
    layers = 2,
    coverage = 0.8,
    tearAmount = 0.5,
    irregularity = 0.7,
    seed = 1,
    material,
    name = 'funnel',
    resTheta = 64,
    resAxial = 26,
    shadeBase = 1.0,
    alphaBase = 0.85,
  } = opts;

  const noise = new Noise(seed);
  const rng = new RNG(seed ^ 0xf00);

  const A = axis.clone().normalize();
  // basis around axis
  let U = up.clone();
  if (Math.abs(U.dot(A)) > 0.95) U = new THREE.Vector3(1, 0, 0);
  U.addScaledVector(A, -U.dot(A)).normalize();
  const V = new THREE.Vector3().crossVectors(A, U).normalize();
  const radial = (th, r) => new THREE.Vector3()
    .addScaledVector(U, Math.cos(th) * r)
    .addScaledVector(V, Math.sin(th) * r);

  const QS = 0.32;   // fraction of profile devoted to the skirt
  const group = new THREE.Group();
  group.name = name;
  const allTris = [];

  for (let l = 0; l < layers; l++) {
    const lSeed = seed * 13 + l * 71;
    const ln = new Noise(lSeed);
    const lr = new RNG(lSeed ^ 0x33);
    const layerShrink = 1 - l * 0.065;
    const RT = resTheta, RA = resAxial;
    const cols = RT + 1, rows = RA + 1;
    const pos = new Float32Array(cols * rows * 3);
    const uv = new Float32Array(cols * rows * 2);
    const edge = new Float32Array(cols * rows).fill(1);
    const shade = new Float32Array(cols * rows);
    const alphaArr = new Float32Array(cols * rows).fill(alphaBase * (1 - l * 0.18));
    const qGrid = new Float32Array(cols * rows);

    const profile = (q, th) => {
      // returns { r, along } where along = distance along axis from mouthCenter
      if (q <= QS) {
        const s = q / QS;
        const sm = s * s * (3 - 2 * s);
        const r = (rFlare * layerShrink * (1 - sm) + rMouth * layerShrink * sm);
        const along = -flareLift * Math.pow(1 - s, 1.7);
        return { r, along, s };
      }
      const v = (q - QS) / (1 - QS);
      const r = (rMouth * layerShrink) * (1 - Math.pow(v, 0.72)) + rEnd * Math.pow(v, 0.72) * layerShrink;
      const along = tubeLen * Math.pow(v, 1.12);
      return { r, along, v };
    };

    for (let j = 0; j < rows; j++) {
      for (let i = 0; i < cols; i++) {
        const idx = j * cols + i;
        const th0 = (i / RT) * Math.PI * 2;
        const q0 = j / RA;
        qGrid[idx] = q0;

        // organic parameter jitter
        const th = th0 + irregularity * 0.10 * ln.noise2(th0 * 2.1 + l, q0 * 1.8)
          + (q0 > 0.02 && q0 < 0.98 ? lr.gauss() * 0.01 : 0);
        const q = clamp(q0 + irregularity * 0.045 * ln.noise2(th0 * 1.6 + 5, q0 * 2.6 + l), 0, 1);

        const pr = profile(q, th);
        let r = pr.r;
        // radial irregularity: dents & bulges (stronger on the skirt)
        const dent = ln.fbm3(Math.cos(th) * 2.3 + l * 4.1, Math.sin(th) * 2.3, q * 3.1, 4);
        const fine = ln.fbm3(Math.cos(th) * 6.5, Math.sin(th) * 6.5, q * 9 + l, 3);
        r *= 1 + irregularity * (0.14 * dent + 0.045 * fine) * (q < QS ? 1.25 : 0.75);

        const p = mouthCenter.clone()
          .addScaledVector(A, pr.along)
          .add(radial(th, r));

        // centreline wander inside the tube (organic crooked retreat)
        if (q > QS) {
          const v = (q - QS) / (1 - QS);
          const wob = 0.09 * v * v;
          p.addScaledVector(U, ln.noise3(v * 2.4 + l, 3.3, 7.7) * wob);
          p.addScaledVector(V, ln.noise3(9.1, v * 2.4 + l, 1.7) * wob);
        }
        // silk surface wrinkles
        const wr = ln.fbm3(p.x * 7.5, p.y * 7.5 + l * 3, p.z * 7.5, 3) * 0.018 * (1 + irregularity);
        const radialDir = p.clone().sub(mouthCenter).addScaledVector(A, -pr.along).normalize();
        p.addScaledVector(radialDir, wr);

        pos[idx * 3] = p.x; pos[idx * 3 + 1] = p.y; pos[idx * 3 + 2] = p.z;
        uv[idx * 2] = (i / RT) * 2.4;
        uv[idx * 2 + 1] = q * 3.0;

        // darkness deep in the retreat (mouth lining stays pale silk)
        const dark = smoothstep(QS + 0.10, 0.72, q);
        shade[idx] = shadeBase * (1 - 0.97 * dark) * (1 - 0.1 * l);
        // skirt slightly more transparent than tube lining
        alphaArr[idx] *= (q < QS ? 0.92 : 1.0);
      }
    }

    // --- triangulation with tears (skirt torn, tube mostly intact) -----------
    const kept = new Uint8Array(RT * RA);
    const touched = new Uint8Array(cols * rows);
    for (let j = 0; j < RA; j++) {
      for (let i = 0; i < RT; i++) {
        const thC = ((i + 0.5) / RT) * Math.PI * 2;
        const qC = (j + 0.5) / RA;
        let keep = true;
        if (qC < QS + 0.06) {
          const blob = ln.fbm3(Math.cos(thC) * 2.9 + l * 5.3, Math.sin(thC) * 2.9, qC * 4.6, 4) * 0.5 + 0.5;
          const slit = ln.fbm3(Math.cos(thC) * 8.5 + 17.3, Math.sin(thC) * 8.5, qC * 1.4, 3) * 0.5 + 0.5;
          const thKeep = coverage * 1.2 - tearAmount * 0.34 - smoothstep(QS - 0.1, QS + 0.06, qC) * 0.45;
          if (Math.max(blob, slit * 1.05 - 0.05) > thKeep) keep = false;
        } else if (qC > 0.965) {
          keep = false;   // open throat — retreat continues into darkness
        }
        kept[j * RT + i] = keep ? 1 : 0;
        if (!keep) {
          const i00 = j * cols + i, i10 = j * cols + i + 1;
          const i01 = (j + 1) * cols + i, i11 = (j + 1) * cols + i + 1;
          touched[i00] = touched[i10] = touched[i01] = touched[i11] = 1;
        }
      }
    }

    const index = [];
    for (let j = 0; j < RA; j++) {
      for (let i = 0; i < RT; i++) {
        if (!kept[j * RT + i]) continue;
        const i00 = j * cols + i, i10 = j * cols + i + 1;
        const i01 = (j + 1) * cols + i, i11 = (j + 1) * cols + i + 1;
        if ((i + j) % 2 === 0) index.push(i00, i10, i11, i00, i11, i01);
        else index.push(i00, i10, i01, i10, i11, i01);
      }
    }
    if (index.length < 3) continue;
    for (let v = 0; v < cols * rows; v++) if (touched[v]) edge[v] = 0.16;

    // --- orient normals out of the bell --------------------------------------
    {
      const P = pos;
      const probe = (j, i) => {
        const a = j * cols + i, b = j * cols + i + 1, c = (j + 1) * cols + i + 1;
        const va = new THREE.Vector3(P[a * 3], P[a * 3 + 1], P[a * 3 + 2]);
        const vb = new THREE.Vector3(P[b * 3], P[b * 3 + 1], P[b * 3 + 2]);
        const vc = new THREE.Vector3(P[c * 3], P[c * 3 + 1], P[c * 3 + 2]);
        return new THREE.Vector3().subVectors(vb, va).cross(new THREE.Vector3().subVectors(vc, va)).normalize();
      };
      const n = probe(Math.floor(RA * 0.12), Math.floor(RT * 0.1)); // skirt sample
      // skirt outward ≈ -axis (e.g. up for a ground funnel)
      if (n.dot(A) > 0) index.reverse();   // flip winding
    }

    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.BufferAttribute(pos, 3));
    geo.setAttribute('uv', new THREE.BufferAttribute(uv, 2));
    geo.setAttribute('aEdge', new THREE.BufferAttribute(edge, 1));
    geo.setAttribute('aShade', new THREE.BufferAttribute(shade, 1));
    geo.setAttribute('aAlpha', new THREE.BufferAttribute(alphaArr, 1));
    geo.setAttribute('aTint', new THREE.BufferAttribute(new Float32Array(cols * rows * 3).fill(1), 3));
    geo.setIndex(index);
    geo.computeVertexNormals();

    const P = geo.attributes.position.array;
    const NM = geo.attributes.normal.array;
    for (let t = 0; t < index.length; t += 3) {
      const a = index[t], b = index[t + 1], c = index[t + 2];
      allTris.push({
        a: new THREE.Vector3(P[a * 3], P[a * 3 + 1], P[a * 3 + 2]),
        b: new THREE.Vector3(P[b * 3], P[b * 3 + 1], P[b * 3 + 2]),
        c: new THREE.Vector3(P[c * 3], P[c * 3 + 1], P[c * 3 + 2]),
        n: new THREE.Vector3(NM[a * 3], NM[a * 3 + 1], NM[a * 3 + 2]),
        layer: l, tag: 'funnel',
      });
    }

    const mesh = new THREE.Mesh(geo, material);
    mesh.name = `${name}-L${l}`;
    mesh.castShadow = false;   // translucent lining — avoid solid shadow blanket
    mesh.receiveShadow = false;
    mesh.userData.funnel = name;
    group.add(mesh);
  }

  if (!group.children.length) return null;

  // analytic profile (noise-free) so the web system can lay strands that
  // follow the same funnel surface
  const profile = (q) => {
    if (q <= QS) {
      const s = q / QS;
      const sm = s * s * (3 - 2 * s);
      return {
        r: rFlare * (1 - sm) + rMouth * sm,
        along: -flareLift * Math.pow(1 - s, 1.7),
      };
    }
    const v = (q - QS) / (1 - QS);
    const r = rMouth * (1 - Math.pow(v, 0.72)) + rEnd * Math.pow(v, 0.72);
    return { r, along: tubeLen * Math.pow(v, 1.12) };
  };

  return {
    group,
    tris: allTris,
    mouthCenter: mouthCenter.clone(),
    axis: A.clone(),
    rMouth, rFlare, tubeLen, flareLift, rEnd, QS,
    profile,
    name,
  };
}
