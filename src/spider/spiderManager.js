// ---------------------------------------------------------------------------
// spiderManager.js — places spiders onto real web geometry (funnel throats,
// sheet tops, undersides, strands) and drives their per-frame updates.
// ---------------------------------------------------------------------------
import * as THREE from 'three';
import { RNG } from '../core/rng.js';
import { Spider } from './spider.js';

export class SpiderManager {
  constructor(scene, webSystem, textures) {
    this.scene = scene;
    this.web = webSystem;
    this.textures = textures;
    this.group = new THREE.Group();
    this.group.name = 'spiders';
    scene.add(this.group);
    this.spiders = [];
    this.rng = new RNG(0xc0ffee);
  }

  clear() {
    for (const s of this.spiders) {
      this.group.remove(s.root);
      s.root.traverse((o) => {
        if (o.geometry) o.geometry.dispose();
      });
      if (s.mats) Object.values(s.mats).forEach((m) => m.dispose());
    }
    this.spiders = [];
  }

  /** (Re)spawn `count` spiders on the current web formation. */
  populate(count) {
    this.clear();
    const rng = this.rng;
    const web = this.web;
    if (!count || !(web.hash.segments.length + web.hash.tris.length)) return;

    const sheetSamplers = [];
    for (const s of web.sheets) sheetSamplers.push({ s, pick: pickFrom(s.tris) });
    const funnelSpots = [];
    for (const f of web.funnels) {
      // points on the lit upper throat (spiders sit near the mouth)
      const inside = f.tris.filter((t) => {
        const c = t.a.clone().add(t.b).add(t.c).multiplyScalar(1 / 3);
        const along = c.clone().sub(f.mouthCenter).dot(f.axis);
        return along > -0.12 && along < f.tubeLen * 0.5;
      });
      if (inside.length) funnelSpots.push({ f, tris: inside, pick: pickFrom(inside) });
      else funnelSpots.push({ f, tris: f.tris, pick: pickFrom(f.tris) });
    }

    const spawns = [];
    // 1) funnel dwellers (sit in/near retreat mouths)
    for (const fs of funnelSpots.slice(0, Math.min(1, count))) {
      const r = fs.pick(rng);
      spawns.push({ point: r.point, normal: r.normal, side: 1, kind: 'funnel' });
    }
    // 2) sheet walkers (top)
    while (spawns.length < Math.min(count, sheetSamplers.length ? count : 0) && sheetSamplers.length) {
      const ss = sheetSamplers[rng.int(0, sheetSamplers.length - 1)];
      const r = ss.pick(rng);
      spawns.push({ point: r.point.clone(), normal: r.normal.clone(), side: 1, kind: 'sheet' });
      break;
    }
    // 3) under-sheet hangers (prefer big drapes so contact is visible)
    if (count > spawns.length && sheetSamplers.length) {
      const bigOnes = sheetSamplers.filter((s) =>
        /drape|ledge|wall/.test(s.s.name));
      const pool = bigOnes.length ? bigOnes : sheetSamplers;
      const ss = pool[rng.int(0, pool.length - 1)];
      const r = ss.pick(rng);
      spawns.push({ point: r.point.clone(), normal: r.normal.clone(), side: -1, kind: 'under' });
    }
    // 4) strand walkers
    while (spawns.length < count) {
      const segs = web.hash.segments;
      if (!segs.length) break;
      const s = segs[rng.int(0, segs.length - 1)];
      const mid = new THREE.Vector3().addVectors(s.a, s.b).multiplyScalar(0.5);
      const q = web.hash.query(mid, 0.1);
      if (!q) continue;
      spawns.push({ point: q.point, normal: q.normal, side: 1, kind: 'strand' });
      if (spawns.length >= count) break;
      // alternate: one more sheet/under if available
      if (spawns.length < count && sheetSamplers.length && rng.chance(0.6)) {
        const ss = sheetSamplers[rng.int(0, sheetSamplers.length - 1)];
        const r = ss.pick(rng);
        spawns.push({
          point: r.point.clone(), normal: r.normal.clone(),
          side: rng.chance(0.45) ? -1 : 1, kind: 'sheet',
        });
      }
    }

    for (let i = 0; i < Math.min(count, spawns.length); i++) {
      const sp = spawns[i];
      const scale = rng.range(0.85, 1.22);
      const spider = new Spider({
        seed: (0x51de + i * 7919) >>> 0,
        scale,
        hash: web.hash,
        side: sp.side,
        speed: rng.range(0.75, 1.3),
        textures: this.textures,
      });
      spider.kind = sp.kind;
      // funnel dwellers patrol the lit upper throat, not the black depths
      if (sp.kind === 'funnel' && web.funnels.length) {
        const f = web.funnels[0];
        const maxY = f.mouthCenter.y + 0.1;
        const minY = f.mouthCenter.y - Math.min(0.75, f.tubeLen * 0.55);
        spider.boundsCheck = (p) => p.y > minY && p.y < maxY;
      }
      spider.spawn(sp.point, sp.normal);
      this.spiders.push(spider);
      this.group.add(spider.root);
    }
  }

  update(dt, speedMul = 1) {
    for (const s of this.spiders) s.update(dt, speedMul);
  }
}

function pickFrom(tris) {
  // area-weighted, cached
  const n = tris.length;
  const areas = new Float32Array(n);
  let total = 0;
  const ab = new THREE.Vector3(), ac = new THREE.Vector3();
  for (let i = 0; i < n; i++) {
    const t = tris[i];
    ab.subVectors(t.b, t.a); ac.subVectors(t.c, t.a);
    total += ab.cross(ac).length() * 0.5;
    areas[i] = total;
  }
  return (rng) => {
    const r = rng.next() * total;
    let lo = 0, hi = n - 1;
    while (lo < hi) { const mid = (lo + hi) >> 1; if (areas[mid] < r) lo = mid + 1; else hi = mid; }
    const t = tris[lo];
    let u = rng.next(), v = rng.next();
    if (u + v > 1) { u = 1 - u; v = 1 - v; }
    const point = new THREE.Vector3()
      .copy(t.a)
      .addScaledVector(new THREE.Vector3().subVectors(t.b, t.a), u)
      .addScaledVector(new THREE.Vector3().subVectors(t.c, t.a), v);
    const normal = t.n && t.n.lengthSq() > 0.4 ? t.n.clone()
      : new THREE.Vector3().subVectors(t.b, t.a).cross(new THREE.Vector3().subVectors(t.c, t.a)).normalize();
    return { point, normal };
  };
}
