// ---------------------------------------------------------------------------
// webSystem.js — orchestrates the full procedural web generation pipeline:
//   anchors → funnels → sheets → structural graph → auxiliary strands →
//   surface fuzz → debris → spatial index (used by spider feet queries)
// Every stage is seeded and parameter-driven; changing seed/params yields
// substantially different formations.
// ---------------------------------------------------------------------------
import * as THREE from 'three';
import { RNG, Noise } from '../core/rng.js';
import { SpatialHash, clamp } from '../core/utils.js';
import { StrandBuilder } from './strands.js';
import { buildSheet, makeTriSampler } from './sheets.js';
import { buildFunnel } from './funnel.js';
import { makeStrandMaterial, makeSheetMaterial, silkUniforms } from './silkMaterial.js';

export const PARAM_DEFAULTS = {
  seed: 1337,
  density: 1.0,           // master multiplier on every strand class
  strandCount: 1.0,       // structural + auxiliary strand count
  strandThickness: 1.0,   // global radius scale
  thicknessVariation: 0.6,// per-strand radius spread
  sheetDensity: 1.0,      // grid resolution + fuzz density
  sheetLayers: 3,         // overlapping membrane layers per zone
  sagging: 0.65,          // catenary / membrane droop
  tension: 0.4,           // tautness (fights sag & wrinkling)
  anchorSpread: 1.0,      // connection radius between anchors
  irregularity: 0.75,     // organic distortion everywhere
  funnelCount: 2,         // 0..3 retreats
  funnelDepth: 1.0,       // retreat tube length
  funnelOpening: 1.0,     // mouth radius scale
  coverage: 0.74,         // sheet solidity (1 = no tears)
  tearAmount: 0.55,       // randomised holes & slits
  webScale: 1.0,          // overall span/size of formations
  translucency: 0.75,     // material backscatter
  silkOpacity: 1.0,       // global alpha
  fuzzDensity: 1.0,       // dense matting fibres
  debrisAmount: 1.0,      // caught leaf/husk fragments
  spiderCount: 3,
  spiderSpeed: 1.0,
};

const WHITE = new THREE.Color(1, 1, 1);

function orderAngular(points) {
  if (points.length < 3) return points;
  const C = new THREE.Vector3();
  for (const p of points) C.add(p);
  C.multiplyScalar(1 / points.length);
  const N = new THREE.Vector3();
  for (let i = 0; i < points.length; i++) {
    const a = points[i], b = points[(i + 1) % points.length];
    N.x += (a.y - b.y) * (a.z + b.z);
    N.y += (a.z - b.z) * (a.x + b.x);
    N.z += (a.x - b.x) * (a.y + b.y);
  }
  N.normalize();
  let U = new THREE.Vector3(0, 1, 0);
  if (Math.abs(U.dot(N)) > 0.95) U = new THREE.Vector3(1, 0, 0);
  U.addScaledVector(N, -U.dot(N)).normalize();
  const V = new THREE.Vector3().crossVectors(N, U);
  const keyed = points.map((p) => {
    const d = p.clone().sub(C);
    return { p, a: Math.atan2(d.dot(V), d.dot(U)) };
  });
  keyed.sort((x, y) => x.a - y.a);
  return keyed.map((k) => k.p);
}

export class WebSystem {
  constructor(env, fibreTex) {
    this.env = env;
    this.fibreTex = fibreTex;
    this.group = new THREE.Group();
    this.group.name = 'webs';
    this.hash = new SpatialHash(0.24);
    this.sheets = [];
    this.funnels = [];
    this.strandMat = makeStrandMaterial();
    this.sheetMat = makeSheetMaterial(fibreTex, { fibreScale: 5.5 });
    this.stats = {};
    this._debrisMat = null;
  }

  dispose() {
    const kill = (obj) => {
      obj.traverse((o) => {
        if (o.geometry) o.geometry.dispose();
      });
    };
    kill(this.group);
    this.group.clear();
    this.hash.clear();
    this.sheets = [];
    this.funnels = [];
  }

  /** Rebuild the entire web formation for the given parameter set. */
  generate(params) {
    const p = Object.assign({}, PARAM_DEFAULTS, params);
    this.params = p;
    this.dispose();

    const rng = new RNG(p.seed);
    const noise = new Noise(p.seed ^ 0x9e37);
    const env = this.env;
    const dens = p.density;
    const scale = p.webScale;
    const invSag = 1 - 0.6 * p.tension;

    // ---------------------------------------------------------------- anchors
    const j = (n) => Math.max(2, Math.round(n * p.anchorSpread * (0.7 + 0.5 * dens)));
    const zones = {
      rim: env.sample(rng, 'rim', j(30)),
      boulder: env.sample(rng, 'boulder', j(24)),
      branch: env.sample(rng, 'branch', j(18)),
      wall: env.sample(rng, 'wall', j(20)),
      ledge: env.sample(rng, 'ledge', j(12)),
      ground: env.sample(rng, 'ground', j(14)),
    };

    const builder = new StrandBuilder(p.seed);
    const thMul = p.strandThickness;
    const strandAlpha = 1.0;

    // --------------------------------------------------------------- funnels
    const placements = env.getFunnelPlacements();
    const funnels = [];
    const nFunnels = Math.min(p.funnelCount, placements.length);
    for (let i = 0; i < nFunnels; i++) {
      const pl = placements[i];
      let f;
      if (pl.kind === 'ground') {
        const R = env.crater.radius;
        f = buildFunnel({
          mouthCenter: new THREE.Vector3(env.crater.center.x, -0.52, env.crater.center.z),
          axis: new THREE.Vector3(0, -1, 0),
          up: new THREE.Vector3(0, 0, 1),
          rMouth: R * 0.8 * p.funnelOpening,
          rFlare: R * 1.75 * scale * p.funnelOpening,
          flareLift: 0.52,
          tubeLen: 1.35 * p.funnelDepth,
          rEnd: 0.10,
          layers: Math.max(1, Math.min(2, p.sheetLayers - 1)),
          coverage: Math.max(p.coverage, 0.8),
          tearAmount: p.tearAmount * 0.7,
          irregularity: p.irregularity,
          seed: p.seed + 101 + i * 37,
          material: this.sheetMat,
          name: `funnel-${i}`,
          alphaBase: 1.0,
        });
      } else {
        const cr = env.crevices[i - 1] || env.crevices[0];
        const depthLift = 0.45 + cr.depth * 0.5;
        f = buildFunnel({
          mouthCenter: new THREE.Vector3(cr.center.x, cr.center.y, -5.15 - depthLift * 0.75),
          axis: new THREE.Vector3(0, 0, -1),
          up: new THREE.Vector3(0, 1, 0),
          rMouth: cr.width * 0.75 * p.funnelOpening,
          rFlare: cr.width * 2.8 * scale * p.funnelOpening,
          flareLift: depthLift,
          tubeLen: (0.85 + cr.depth * 0.4) * p.funnelDepth,
          rEnd: 0.07,
          layers: Math.max(1, Math.min(2, p.sheetLayers - 1)),
          coverage: Math.max(p.coverage, 0.78),
          tearAmount: p.tearAmount * 0.7,
          irregularity: p.irregularity,
          seed: p.seed + 311 + i * 53,
          material: this.sheetMat,
          name: `funnel-${i}`,
          alphaBase: 0.98,
        });
      }
      if (f) {
        funnels.push(f);
        this.group.add(f.group);
      }
    }
    this.funnels = funnels;

    // radial silk lines down each throat + spiral support hoops
    for (const f of funnels) {
      const A = f.axis;
      let U = new THREE.Vector3(0, 1, 0);
      if (Math.abs(U.dot(A)) > 0.95) U = new THREE.Vector3(1, 0, 0);
      U.addScaledVector(A, -U.dot(A)).normalize();
      const V = new THREE.Vector3().crossVectors(A, U).normalize();
      const nRad = Math.round((14 + 9 * dens) * clamp(p.funnelOpening, 0.6, 1.5));
      for (let k = 0; k < nRad; k++) {
        const th = (k / nRad) * Math.PI * 2 + rng.range(-0.14, 0.14);
        const pts = [];
        const steps = 22;
        for (let i = 0; i <= steps; i++) {
          const q = (i / steps) * 0.95;
          const pr = f.profile(q);
          const wob = noise.fbm3(Math.cos(th) * 2.2, Math.sin(th) * 2.2, q * 3.5 + k, 3) * 0.05 * pr.r;
          pts.push(f.mouthCenter.clone()
            .addScaledVector(A, pr.along)
            .addScaledVector(U, Math.cos(th) * (pr.r + wob))
            .addScaledVector(V, Math.sin(th) * (pr.r + wob)));
        }
        builder.addStrand(pts, {
          type: 'fine',
          radius: (0.0042 + rng.range(0, 0.003)) * thMul,
          alpha: 0.9,
          taper: 0.25,
        });
      }
      const nHoop = Math.round(4 + 4 * dens);
      for (let h = 0; h < nHoop; h++) {
        const q0 = 0.36 + (h / Math.max(1, nHoop)) * 0.55;
        const pts = [];
        const steps = 30;
        const th0 = rng.range(0, Math.PI * 2);
        for (let i = 0; i <= steps; i++) {
          const t = i / steps;
          const q = clamp(q0 + (t - 0.5) * 0.16 + noise.noise3(t * 3.3, h * 7.1, 2.2) * 0.05, 0.04, 0.96);
          const pr = f.profile(q);
          const th = th0 + t * Math.PI * 2 * 1.15 + noise.noise3(t * 4.4, h, 9.9) * 0.3;
          const wob = noise.noise3(Math.cos(th) * 2, Math.sin(th) * 2, q * 5 + h) * 0.09 * pr.r;
          pts.push(f.mouthCenter.clone()
            .addScaledVector(A, pr.along)
            .addScaledVector(U, Math.cos(th) * (pr.r + wob))
            .addScaledVector(V, Math.sin(th) * (pr.r + wob)));
        }
        builder.addStrand(pts, { type: 'fine', radius: 0.0036 * thMul, alpha: 0.85, taper: 0.3 });
      }
    }

    // ----------------------------------------------------------- sheet zones
    const sheetMat = this.sheetMat;
    const sheets = [];
    const addSheet = (name, boundary, extra = {}) => {
      if (boundary.length < 6) return null;
      const s = buildSheet({
        name,
        boundary,
        layers: Math.max(1, p.sheetLayers),
        seed: p.seed + sheets.length * 977 + 5,
        resTheta: Math.round(52 * clamp(p.sheetDensity, 0.6, 1.6)),
        resRadial: Math.round(22 * clamp(p.sheetDensity, 0.6, 1.6)),
        sag: p.sagging,
        tension: p.tension,
        irregularity: p.irregularity,
        coverage: p.coverage,
        tearAmount: p.tearAmount,
        layerSpacing: 0.05 + 0.03 * p.irregularity,
        material: sheetMat,
        alphaBase: 0.84,
        ...extra,
      });
      if (s) { sheets.push(s); this.group.add(s.group); }
      return s;
    };

    // (a) crater sheet — funnel pierces its centre; hugs the rim so the
    // throat stays visible while silk sheets out across the surrounding ground
    {
      const c = env.crater;
      const pts = zones.rim
        .filter((a) => a.p.distanceTo(c.center) < c.radius * 2.7)
        .map((a) => a.p.clone());
      if (pts.length >= 6) {
        // even out into a ring around the mouth
        const ring = pts.map((pnt) => {
          const dx = pnt.x - c.center.x, dz = pnt.z - c.center.z;
          const d = Math.hypot(dx, dz) || 1;
          const target = c.radius * (2.0 + 0.5 * noise.noise2(dx * 0.9, dz * 0.9)) * scale;
          return new THREE.Vector3(
            c.center.x + (dx / d) * target,
            pnt.y,
            c.center.z + (dz / d) * target,
          );
        });
        addSheet('crater-sheet', orderAngular(ring), {
          holeWorld: {
            center: new THREE.Vector3(c.center.x, -0.25, c.center.z),
            radius: c.radius * 1.18 * p.funnelOpening,
          },
          sag: p.sagging * 0.4,
          coverage: Math.min(1, p.coverage + 0.16),
          tearAmount: p.tearAmount * 0.7,
          layerSpacing: 0.038,
        });
      }
    }

    // (b) drape between branch and boulders (ref-4 style)
    // kept clear of the crater so the funnel stays visible from above
    {
      const cC = env.crater.center;
      const farFromCrater = (p, r) =>
        Math.hypot((p.x - cC.x) / 1.12, p.z - cC.z) > r;
      const bPts = zones.branch
        .filter((a) => a.p.x > -3.4 && a.p.x < 2.6 && farFromCrater(a.p, 1.9))
        .map((a) => a.p.clone());
      const boPts = zones.boulder
        .filter((a) => a.p.y > 0.35 && a.p.z > -2.5 && farFromCrater(a.p, 1.9))
        .map((a) => a.p.clone());
      const boundary = [];
      const take = (arr, n, pred) => {
        const filtered = arr.filter(pred || (() => true));
        const step = Math.max(1, Math.floor(filtered.length / n));
        for (let i = 0; i < filtered.length && boundary.length < 14; i += step) boundary.push(filtered[i]);
      };
      take(bPts, 5);
      take(boPts, 5, (a) => a.x > -1.5);
      if (boundary.length >= 6) addSheet('drape-sheet', orderAngular(boundary));
    }

    // (c) wall cavity sheet around crevice 0
    {
      const cr = env.crevices[0];
      const near = zones.wall
        .filter((a) => a.p.distanceTo(cr.center) < 1.75 * scale)
        .map((a) => a.p.clone());
      const extraLedge = zones.ledge
        .filter((a) => Math.abs(a.p.x - cr.center.x) < 1.4)
        .map((a) => a.p.clone());
      const boundary = [...near.slice(0, 9), ...extraLedge.slice(0, 3)];
      if (boundary.length >= 6) {
        addSheet('wall-sheet', orderAngular(boundary), {
          holeWorld: { center: cr.center.clone().add(new THREE.Vector3(0, 0, 0.15)), radius: cr.width * 1.05 },
        });
      }
    }

    // (d) overhead drape: ledge → branch → boulders
    if (dens > 0.55) {
      const boundary = [
        ...zones.ledge.filter((a) => a.p.x < 1.5).slice(0, 4).map((a) => a.p.clone()),
        ...zones.branch.filter((a) => a.p.x < -1).slice(0, 3).map((a) => a.p.clone()),
        ...zones.boulder.filter((a) => a.p.y > 0.5 && a.p.x < 0).slice(0, 3).map((a) => a.p.clone()),
      ];
      if (boundary.length >= 6) addSheet('ledge-drape', orderAngular(boundary), {
        sag: p.sagging * 1.35,
      });
    }

    // (e) extra ground → branch sheet for dense settings
    if (dens > 0.85) {
      const boundary = [
        ...zones.ground.filter((a) => a.p.x < -2 && a.p.z > -2).slice(0, 4).map((a) => a.p.clone()),
        ...zones.branch.filter((a) => a.p.x < -2).slice(0, 3).map((a) => a.p.clone()),
        ...zones.boulder.filter((a) => a.p.x < -3).slice(0, 3).map((a) => a.p.clone()),
      ];
      if (boundary.length >= 6) addSheet('side-sheet', orderAngular(boundary));
    }
    this.sheets = sheets;

    // ------------------------------------------- structural strand network
    network: {
      var anchors = [];
      for (const [zone, list] of Object.entries(zones)) {
        for (const a of list) anchors.push({ p: a.p, n: a.n, zone });
      }
      // funnel skirt rings act as anchors too
      for (const f of funnels) {
        for (let k = 0; k < 14; k++) {
          const th = (k / 14) * Math.PI * 2;
          const r = f.rFlare * (0.82 + 0.18 * noise.noise2(Math.cos(th) * 2, Math.sin(th) * 2));
          const U = f.axis.clone().cross(new THREE.Vector3(0, 1, 0)).normalize();
          if (U.lengthSq() < 0.5) U.set(1, 0, 0);
          const V = new THREE.Vector3().crossVectors(f.axis, U).normalize();
          const radial = new THREE.Vector3().addScaledVector(U, Math.cos(th) * r).addScaledVector(V, Math.sin(th) * r);
          const sk = f.mouthCenter.clone().add(radial).addScaledVector(f.axis, -f.flareLift);
          // project onto environment surface roughly (keep as-is; skirt is near surface)
          anchors.push({ p: sk, n: new THREE.Vector3(0, 1, 0), zone: 'funnel' });
        }
      }
      // sheet boundary loops → reinforced rim silk
      for (const s of sheets) {
        const b = s.boundary;
        for (let i = 0; i < b.length; i++) {
          const a1 = b[i], a2 = b[(i + 1) % b.length];
          if (a1.distanceTo(a2) > 0.02) {
            builder.addBridge(a1, a2, {
              type: 'structural',
              segments: Math.max(6, Math.round(a1.distanceTo(a2) * 10)),
              sag: p.sagging * 0.16 * invSag,
              wobble: 0.5 * p.irregularity,
              radius: 0.0075 * thMul * (0.7 + 0.6 * rng.next()),
              alpha: strandAlpha,
              taper: 0.15,
            });
          }
        }
      }

      // random geometric graph between anchors (distance-limited, degree-capped)
      const connR = 2.0 * scale * (0.75 + 0.5 * p.anchorSpread);
      const degree = new Uint8Array(anchors.length);
      const maxDeg = 5;
      const edges = [];
      for (let i = 0; i < anchors.length; i++) {
        if (degree[i] >= maxDeg) continue;
        // find nearby candidates
        const cand = [];
        for (let k = 0; k < anchors.length; k++) {
          if (k === i) continue;
          const d = anchors[i].p.distanceTo(anchors[k].p);
          if (d < connR && d > 0.12) cand.push({ k, d });
        }
        cand.sort((a, b) => a.d - b.d);
        const want = 2 + (rng.chance(0.4) ? 1 : 0);
        for (const c of cand) {
          if (degree[i] >= maxDeg || degree[c.k] >= maxDeg) continue;
          if (rng.chance(0.35) && c.d > connR * 0.6) continue;
          edges.push([i, c.k, c.d]);
          degree[i]++; degree[c.k]++;
          if (degree[i] >= maxDeg) break;
        }
      }
      // build strands for edges (structural for long, fine for short)
      for (const [i, k, d] of edges) {
        const long = d > 1.15;
        const type = long ? 'structural' : 'fine';
        const radius = (long ? 0.0085 : 0.0045) * thMul * (0.75 + rng.range(0, 0.55));
        const pts = builder.addBridge(anchors[i].p, anchors[k].p, {
          type,
          segments: Math.round(clamp(d * 9, 6, 26)),
          sag: (long ? p.sagging : p.sagging * 0.6) * (0.5 + 0.7 * rng.next()) * invSag,
          wobble: (0.35 + 0.65 * p.irregularity) * 0.9,
          wobbleFreq: 0.55 + rng.range(0, 1.1),
          radius,
          alpha: strandAlpha * rng.range(0.8, 1.0),
          taper: 0.3,
          broken: type === 'fine' ? 0.10 : 0.03,
        });
        // rope bundling: parallel strands on the longest spans
        if (long && rng.chance(0.55)) {
          const bundleN = 1 + (rng.chance(0.4) ? 1 : 0);
          for (let b = 0; b < bundleN; b++) {
            const off = new THREE.Vector3().subVectors(anchors[k].p, anchors[i].p)
              .cross(new THREE.Vector3(0, 1, 0)).normalize()
              .multiplyScalar(rng.range(-0.028, 0.028) * (1 + d * 0.1));
            const offPts = pts.map((pt) => pt.clone().add(off).add(
              new THREE.Vector3(rng.gauss() * 0.006, rng.gauss() * 0.006, rng.gauss() * 0.006)));
            builder.addStrand(offPts, {
              type: 'structural',
              radius: radius * rng.range(0.65, 0.95),
              alpha: strandAlpha * 0.9,
              taper: 0.3,
            });
          }
        }
      }
    }

    // --------------------------------------------------- auxiliary strands
    const auxPoints = [];
    for (const a of anchors) auxPoints.push(a.p);
    for (const s of sheets) {
      const step = Math.max(1, Math.floor(s.boundary.length / 10));
      for (let i = 0; i < s.boundary.length; i += step) auxPoints.push(s.boundary[i]);
    }
    // sample along structural strands? approximate with graph midpoints:
    {
      const nAux = Math.round(420 * dens * p.strandCount);
      for (let i = 0; i < nAux; i++) {
        const a = auxPoints[rng.int(0, auxPoints.length - 1)];
        const b = auxPoints[rng.int(0, auxPoints.length - 1)];
        const d = a.distanceTo(b);
        if (d < 0.3 || d > 2.4 * scale) continue;
        builder.addBridge(a, b, {
          type: 'fine',
          segments: Math.round(clamp(d * 8, 5, 20)),
          sag: p.sagging * rng.range(0.3, 0.9) * invSag,
          wobble: (0.5 + p.irregularity) * 1.1,
          wobbleFreq: rng.range(0.5, 1.5),
          radius: 0.0032 * thMul * (0.6 + rng.range(0, 0.8 * (1 + p.thicknessVariation))),
          alpha: strandAlpha * rng.range(0.6, 0.95),
          taper: 0.45,
          broken: 0.16,
        });
      }
      // short trip-lines: anchor → nearest strand midpoint
      const nTrip = Math.round(180 * dens * p.strandCount);
      for (let i = 0; i < nTrip; i++) {
        const a = auxPoints[rng.int(0, auxPoints.length - 1)];
        const b = auxPoints[rng.int(0, auxPoints.length - 1)];
        const d = a.distanceTo(b);
        if (d < 0.12 || d > 0.9) continue;
        builder.addBridge(a, b, {
          type: 'fine',
          segments: 5,
          sag: p.sagging * 0.5 * invSag,
          wobble: (1.2 * p.irregularity + 0.3) * 0.7,
          wobbleFreq: rng.range(0.5, 1.3),
          radius: 0.0026 * thMul,
          alpha: 0.62,
          taper: 0.6,
          broken: 0.22,
        });
      }
    }

    // ------------------------------------------------- fuzz matting on silk
    const fuzzCount = Math.round(540 * dens * p.sheetDensity * p.fuzzDensity);
    const surfPts = [];
    for (const s of sheets) surfPts.push(makeTriSampler(s.tris));
    for (const f of funnels) surfPts.push(makeTriSampler(f.tris));
    const P = new THREE.Vector3(), P2 = new THREE.Vector3(), Nn = new THREE.Vector3();
    for (let i = 0; i < fuzzCount && surfPts.length; i++) {
      const samp = surfPts[rng.int(0, surfPts.length - 1)];
      const r1 = samp(rng, P, Nn);
      if (!r1) continue;
      const spread = rng.range(0.05, 0.38) * (0.7 + 0.6 * p.sheetDensity);
      const r2 = samp(rng, P2, new THREE.Vector3());
      if (!r2) continue;
      if (P.distanceTo(P2) > spread) {
        // pull second point toward first (same local patch)
        P2.lerp(P, rng.range(0.35, 0.75));
      }
      const off = Nn.clone().multiplyScalar(rng.range(-0.015, 0.05));
      const a = P.clone().add(off);
      const b = P2.clone().add(Nn.clone().multiplyScalar(rng.range(-0.015, 0.05)));
      const mid = a.clone().lerp(b, 0.5).add(Nn.clone().multiplyScalar(rng.range(-0.03, 0.045)));
      builder.addStrand([a, mid, b], {
        type: 'fuzz',
        radius: 0.0017 * thMul * (0.6 + rng.range(0, 0.9 * (1 + p.thicknessVariation))),
        alpha: rng.range(0.35, 0.7),
        taper: 0.5,
      });
      // occasional second wisp
      if (rng.chance(0.45)) {
        const c = a.clone().add(new THREE.Vector3(rng.gauss() * 0.07, rng.gauss() * 0.05, rng.gauss() * 0.07));
        const d = c.clone().add(new THREE.Vector3(rng.gauss() * 0.09, rng.gauss() * 0.06, rng.gauss() * 0.09));
        builder.addStrand([a, c, d], {
          type: 'fuzz',
          radius: 0.0015 * thMul * (0.6 + rng.range(0, 0.8)),
          alpha: rng.range(0.3, 0.6),
          taper: 0.6,
        });
      }
    }

    // ------------------------------------------------------- build meshes
    const { group: strandGroup, counts } = builder.build(this.strandMat);
    this.group.add(strandGroup);

    // ------------------------------------------------------- debris in web
    const debrisN = Math.round(34 * dens * p.debrisAmount);
    if (debrisN > 0 && sheets.length) {
      const sheetSamplers = sheets.map((s) => makeTriSampler(s.tris));
      const dGeo = new THREE.PlaneGeometry(0.09, 0.06);
      const dMat = new THREE.MeshStandardMaterial({
        map: this.fibreTex.debris,
        transparent: false, alphaTest: 0.45,
        side: THREE.DoubleSide, roughness: 0.9,
        color: 0xffffff,
      });
      this._debrisMat = dMat;
      const inst = new THREE.InstancedMesh(dGeo, dMat, debrisN);
      const m = new THREE.Matrix4(), q = new THREE.Quaternion(), e = new THREE.Euler(), sc = new THREE.Vector3();
      for (let i = 0; i < debrisN; i++) {
        const r = sheetSamplers[rng.int(0, sheetSamplers.length - 1)];
        const res = r(rng, P, Nn);
        const ppos = res ? P.clone().add(Nn.clone().multiplyScalar(rng.range(0.005, 0.04))) : new THREE.Vector3(0, -10, 0);
        e.set(rng.range(0, 6.3), rng.range(0, 6.3), rng.range(0, 6.3));
        q.setFromEuler(e);
        const sz = rng.range(0.5, 1.6);
        sc.set(sz, sz, sz);
        m.compose(ppos, q, sc);
        inst.setMatrixAt(i, m);
      }
      inst.castShadow = true;
      inst.name = 'debris';
      this.group.add(inst);
    }

    // ------------------------------------------------------ spatial index
    this.hash.clear();
    // strands: iterate built buckets via rebuild from builder items
    for (const [name, bucket] of Object.entries(builder.buckets)) {
      if (name === 'fuzz') continue;    // fuzz is cosmetic; feet rest on real silk
      for (const it of bucket.items) this.hash.addSegment(it.a, it.b, Math.max(it.r, 0.004), 1);
    }
    for (const s of sheets) {
      for (const t of s.tris) this.hash.addTriangle(t.a, t.b, t.c, 2);
    }
    for (const f of funnels) {
      for (const t of f.tris) this.hash.addTriangle(t.a, t.b, t.c, 3);
    }

    this.stats = {
      strands: counts,
      sheets: sheets.length,
      funnels: funnels.length,
      anchors: Object.values(zones).reduce((a, l) => a + l.length, 0),
      hashSegments: this.hash.segments.length,
      hashTris: this.hash.tris.length,
    };
    return this.stats;
  }

  /** Live material tweaks (no regeneration). */
  applyMaterialParams(p) {
    silkUniforms.uTranslucency.value = p.translucency;
    silkUniforms.uOpacity.value = p.silkOpacity;
  }
}
