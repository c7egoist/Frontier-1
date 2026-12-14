// ---------------------------------------------------------------------------
// textures.js — all textures are generated procedurally at runtime (canvas):
// rock/ground/bark surface detail, silk-fibre alpha sheets, spider markings,
// caught debris. No external image assets are used anywhere.
// ---------------------------------------------------------------------------
import * as THREE from 'three';
import { Noise, RNG } from '../core/rng.js';

function makeCanvas(size) {
  const c = document.createElement('canvas');
  c.width = c.height = size;
  return c;
}

function fbmRGBA(size, seed, opts = {}) {
  const {
    scale = 6, octaves = 5, contrast = 1, ridge = 0, crackScale = 14, crackAmt = 0,
    tintA = [110, 104, 96], tintB = [72, 66, 60], jitter = 0.5,
  } = opts;
  const noise = new Noise(seed);
  const rng = new RNG(seed ^ 0x5bd1);
  const c = makeCanvas(size);
  const ctx = c.getContext('2d');
  const img = ctx.createImageData(size, size);
  const d = img.data;
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const u = x / size, v = y / size;
      // tileable-ish fbm by sampling on a torus
      const ang1 = u * Math.PI * 2, ang2 = v * Math.PI * 2;
      const R = scale / (Math.PI * 2);
      let n = noise.fbm3(Math.cos(ang1) * R, Math.sin(ang1) * R, v * scale, octaves) * 0.5 + 0.5;
      if (ridge > 0) {
        const r = noise.ridged2(u * crackScale, v * crackScale, 4);
        n = n * (1 - ridge) + r * ridge;
      }
      let crack = 0;
      if (crackAmt > 0) {
        const cv = noise.ridged2(u * crackScale * 1.7 + 31.7, v * crackScale * 1.7 + 11.3, 3);
        crack = Math.pow(Math.max(0, cv - 0.72) / 0.28, 1.5) * crackAmt;
      }
      n = Math.min(1, Math.max(0, (n - 0.5) * contrast + 0.5));
      const j = 1 + (noise.noise3(u * 40, v * 40, 5.5)) * jitter * 0.25;
      const t = n * j;
      const i = (y * size + x) * 4;
      d[i] = Math.min(255, (tintA[0] * t + tintB[0] * (1 - t)) * (1 - crack) + 18 * crack);
      d[i + 1] = Math.min(255, (tintA[1] * t + tintB[1] * (1 - t)) * (1 - crack) + 16 * crack);
      d[i + 2] = Math.min(255, (tintA[2] * t + tintB[2] * (1 - t)) * (1 - crack) + 14 * crack);
      d[i + 3] = 255;
    }
  }
  ctx.putImageData(img, 0, 0);
  return c;
}

function heightToNormal(src, strength = 2.2) {
  const size = src.width;
  const sctx = src.getContext('2d');
  const sd = sctx.getImageData(0, 0, size, size).data;
  const out = makeCanvas(size);
  const octx = out.getContext('2d');
  const od = octx.createImageData(size, size);
  const H = (x, y) => {
    x = (x + size) % size; y = (y + size) % size;
    return sd[(y * size + x) * 4] / 255;
  };
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const dx = (H(x + 1, y) - H(x - 1, y)) * strength;
      const dy = (H(x, y + 1) - H(x, y - 1)) * strength;
      const nx = -dx, ny = -dy, nz = 1;
      const len = Math.hypot(nx, ny, nz);
      const i = (y * size + x) * 4;
      od.data[i] = ((nx / len) * 0.5 + 0.5) * 255;
      od.data[i + 1] = ((ny / len) * 0.5 + 0.5) * 255;
      od.data[i + 2] = ((nz / len) * 0.5 + 0.5) * 255;
      od.data[i + 3] = 255;
    }
  }
  octx.putImageData(od, 0, 0);
  return out;
}

function canvasTexture(c, { srgb = true, repeat = 1 } = {}) {
  const t = new THREE.CanvasTexture(c);
  t.wrapS = t.wrapT = THREE.RepeatWrapping;
  t.repeat.set(repeat, repeat);
  t.colorSpace = srgb ? THREE.SRGBColorSpace : THREE.NoColorSpace;
  t.anisotropy = 4;
  return t;
}

// --- rock -------------------------------------------------------------------
export function makeRockSet(seed) {
  const albedoC = fbmRGBA(512, seed, {
    scale: 5, octaves: 6, contrast: 1.12, ridge: 0.3, crackScale: 11, crackAmt: 0.7,
    tintA: [126, 119, 108], tintB: [70, 65, 58],
  });
  // second mottling pass
  const ctx = albedoC.getContext('2d');
  const noise = new Noise(seed ^ 77);
  const img = ctx.getImageData(0, 0, 512, 512);
  for (let y = 0; y < 512; y++) for (let x = 0; x < 512; x++) {
    const i = (y * 512 + x) * 4;
    const m = noise.fbm2(x / 512 * 9 + 40, y / 512 * 9, 4) * 0.5 + 0.5;
    const g = 0.84 + m * 0.32;
    img.data[i] *= g; img.data[i + 1] *= g * 0.985; img.data[i + 2] *= g * 0.96;
  }
  ctx.putImageData(img, 0, 0);
  return {
    map: canvasTexture(albedoC),
    normalMap: canvasTexture(heightToNormal(albedoC, 1.7), { srgb: false }),
  };
}

// --- ground (dirt / leaf litter) --------------------------------------------
export function makeGroundSet(seed) {
  const c = fbmRGBA(512, seed, {
    scale: 7, octaves: 6, contrast: 1.2, ridge: 0.5, crackScale: 20, crackAmt: 0.35,
    tintA: [98, 84, 64], tintB: [44, 37, 28],
  });
  const ctx = c.getContext('2d');
  const rng = new RNG(seed ^ 991);
  // scattered pebbles & flecks
  for (let i = 0; i < 420; i++) {
    const x = rng.range(0, 512), y = rng.range(0, 512), r = rng.range(1.5, 7);
    const v = rng.range(60, 165);
    ctx.beginPath();
    ctx.ellipse(x, y, r, r * rng.range(0.5, 1), rng.range(0, 6.3), 0, 6.3);
    ctx.fillStyle = `rgba(${v},${v * 0.94 | 0},${v * 0.82 | 0},${rng.range(0.25, 0.75)})`;
    ctx.fill();
  }
  // dark organic flecks
  for (let i = 0; i < 700; i++) {
    const x = rng.range(0, 512), y = rng.range(0, 512);
    ctx.fillStyle = `rgba(20,15,10,${rng.range(0.15, 0.5)})`;
    ctx.fillRect(x, y, rng.range(1, 4), rng.range(1, 3));
  }
  return {
    map: canvasTexture(c),
    normalMap: canvasTexture(heightToNormal(c, 1.4), { srgb: false }),
  };
}

// --- bark / branch ----------------------------------------------------------
export function makeBarkSet(seed) {
  const size = 512;
  const c = makeCanvas(size);
  const ctx = c.getContext('2d');
  const noise = new Noise(seed);
  const img = ctx.createImageData(size, size);
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    // fibres stretched along V (branch length)
    const n = noise.fbm3(x / size * 30, y / size * 3.5, 4.4, 5) * 0.5 + 0.5;
    const crack = Math.pow(Math.max(0, noise.ridged2(x / size * 9, y / size * 2.5, 4) - 0.72) / 0.28, 1.4);
    const t = Math.min(1, n + 0.15);
    const i = (y * size + x) * 4;
    const dark = 1 - Math.min(1, crack) * 0.8;
    img.data[i] = (74 * t + 34 * (1 - t)) * dark;
    img.data[i + 1] = (56 * t + 26 * (1 - t)) * dark;
    img.data[i + 2] = (40 * t + 18 * (1 - t)) * dark;
    img.data[i + 3] = 255;
  }
  ctx.putImageData(img, 0, 0);
  return {
    map: canvasTexture(c),
    normalMap: canvasTexture(heightToNormal(c, 3.4), { srgb: false }),
  };
}

// --- silk fibre sheet detail ------------------------------------------------
// Dense overlapping micro-fibres: modulates sheet alpha & colour so sheets read
// as matted silk rather than flat plastic.
export function makeSilkFibreSet(seed) {
  const size = 512;
  const c = makeCanvas(size);
  const ctx = c.getContext('2d');
  ctx.fillStyle = '#000';
  ctx.fillRect(0, 0, size, size);
  const rng = new RNG(seed);
  ctx.lineCap = 'round';
  for (let i = 0; i < 4200; i++) {
    const x0 = rng.range(-40, size + 40), y0 = rng.range(-40, size + 40);
    const ang = rng.range(0, Math.PI * 2);
    // mostly long, gently curving fibres
    const len = rng.range(60, 420);
    const curve = rng.gauss() * 0.9;
    const w = rng.range(0.4, 1.6);
    const a = rng.range(0.05, 0.2);
    ctx.strokeStyle = `rgba(255,255,255,${a})`;
    ctx.lineWidth = w;
    ctx.beginPath();
    ctx.moveTo(x0, y0);
    const steps = 6;
    let px = x0, py = y0, pa = ang;
    for (let s = 1; s <= steps; s++) {
      pa += curve * 0.22 + rng.gauss() * 0.1;
      px += Math.cos(pa) * (len / steps);
      py += Math.sin(pa) * (len / steps);
      ctx.lineTo(px, py);
    }
    ctx.stroke();
  }
  // brighter matting core
  const noise = new Noise(seed ^ 5);
  const img = ctx.getImageData(0, 0, size, size);
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    const i = (y * size + x) * 4;
    const m = Math.max(0, noise.fbm2(x / size * 5, y / size * 5, 4)) * 90;
    img.data[i] = Math.min(255, img.data[i] + m);
    img.data[i + 1] = Math.min(255, img.data[i + 1] + m);
    img.data[i + 2] = Math.min(255, img.data[i + 2] + m);
  }
  ctx.putImageData(img, 0, 0);
  const alpha = canvasTexture(c, { srgb: false });
  const color = canvasTexture(c, { srgb: true });
  return { alphaMap: alpha, map: color };
}

// --- spider markings ---------------------------------------------------------
export function makeSpiderTextures(seed) {
  const rng = new RNG(seed);
  // abdomen: mottled base with dark chevron "folium" & pale speckles
  const abd = makeCanvas(256);
  {
    const ctx = abd.getContext('2d');
    const noise = new Noise(seed ^ 3);
    const img = ctx.createImageData(256, 256);
    for (let y = 0; y < 256; y++) for (let x = 0; x < 256; x++) {
      const u = x / 256, v = y / 256;
      const base = noise.fbm3(u * 8, v * 8, 2.5, 5) * 0.5 + 0.5;
      let r = 62 + base * 66, g = 46 + base * 50, b = 34 + base * 36;
      // chevrons across the dorsal side
      const cy = Math.abs(Math.sin((v * 7.5 + Math.sin(u * 6.28) * 0.4) * Math.PI));
      const chev = Math.pow(Math.max(0, cy - 0.55) / 0.45, 2) * (v > 0.15 && v < 0.92 ? 1 : 0);
      const dark = chev * (0.5 + 0.5 * noise.noise2(u * 20, v * 20));
      r *= 1 - dark * 0.62; g *= 1 - dark * 0.62; b *= 1 - dark * 0.58;
      // pale cardiac mark
      const dc = Math.hypot((u - 0.5) * 2.4, (v - 0.32) * 1.5);
      if (dc < 0.4) { const k = 1 - dc / 0.4; r += 44 * k; g += 36 * k; b += 26 * k; }
      const i = (y * 256 + x) * 4;
      img.data[i] = Math.min(255, r); img.data[i + 1] = Math.min(255, g);
      img.data[i + 2] = Math.min(255, b); img.data[i + 3] = 255;
    }
    ctx.putImageData(img, 0, 0);
    // fine hair strokes
    for (let i = 0; i < 900; i++) {
      const x = rng.range(0, 256), y = rng.range(0, 256);
      ctx.strokeStyle = `rgba(20,14,9,${rng.range(0.1, 0.4)})`;
      ctx.lineWidth = rng.range(0.4, 1);
      ctx.beginPath(); ctx.moveTo(x, y);
      ctx.lineTo(x + rng.gauss() * 6, y + rng.gauss() * 6);
      ctx.stroke();
    }
  }
  // carapace: radial dark bands from fovea
  const carp = makeCanvas(256);
  {
    const ctx = carp.getContext('2d');
    const noise = new Noise(seed ^ 9);
    const img = ctx.createImageData(256, 256);
    for (let y = 0; y < 256; y++) for (let x = 0; x < 256; x++) {
      const u = x / 256 - 0.5, v = y / 256 - 0.5;
      const ang = Math.atan2(v, u);
      const rad = Math.hypot(u, v);
      const bands = Math.sin(ang * 7 + noise.noise2(u * 6, v * 6) * 2.4) * 0.5 + 0.5;
      const m = noise.fbm3(u * 14, v * 14, 6.5, 4) * 0.5 + 0.5;
      let r = 54 + bands * 44 * (1 - rad) + m * 34;
      let g = 40 + bands * 32 * (1 - rad) + m * 26;
      let b = 30 + bands * 22 * (1 - rad) + m * 20;
      const i = (y * 256 + x) * 4;
      img.data[i] = r; img.data[i + 1] = g; img.data[i + 2] = b; img.data[i + 3] = 255;
    }
    ctx.putImageData(img, 0, 0);
  }
  return {
    abdomen: canvasTexture(abd),
    carapace: canvasTexture(carp),
    abdomenRough: null,
  };
}

// --- debris (caught leaf fragments / husks) ----------------------------------
export function makeDebrisTexture(seed) {
  const c = makeCanvas(128);
  const ctx = c.getContext('2d');
  ctx.clearRect(0, 0, 128, 128);
  const rng = new RNG(seed);
  // torn leaf / husk silhouette
  ctx.translate(64, 64);
  ctx.beginPath();
  const n = 14;
  for (let i = 0; i <= n; i++) {
    const a = (i / n) * Math.PI * 2;
    const r = 40 * (0.55 + 0.45 * Math.abs(Math.sin(a * 2.3 + rng.range(-0.4, 0.4))));
    const x = Math.cos(a) * r * 1.15, y = Math.sin(a) * r * 0.72;
    i === 0 ? ctx.moveTo(x, y) : ctx.lineTo(x, y);
  }
  ctx.closePath();
  const g = ctx.createLinearGradient(-40, -30, 40, 30);
  g.addColorStop(0, 'rgb(96,78,44)');
  g.addColorStop(0.5, 'rgb(70,56,32)');
  g.addColorStop(1, 'rgb(48,38,22)');
  ctx.fillStyle = g;
  ctx.fill();
  ctx.strokeStyle = 'rgba(30,24,14,0.8)';
  ctx.lineWidth = 2;
  ctx.stroke();
  // veins
  for (let i = 0; i < 7; i++) {
    ctx.strokeStyle = `rgba(38,30,16,${rng.range(0.3, 0.7)})`;
    ctx.lineWidth = rng.range(0.6, 1.4);
    ctx.beginPath();
    ctx.moveTo(-38, rng.range(-8, 8));
    ctx.quadraticCurveTo(0, rng.range(-24, 24), 38, rng.range(-10, 10));
    ctx.stroke();
  }
  return canvasTexture(c);
}
