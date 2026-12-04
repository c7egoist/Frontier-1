// Procedural canvas textures — panel lines, rivets, grime, decals.
// Everything is generated at runtime so the scene ships with zero binary assets.
import * as THREE from 'three';

function makeCanvas(w, h) {
  const c = document.createElement('canvas');
  c.width = w;
  c.height = h;
  return [c, c.getContext('2d')];
}

function rnd(a, b) { return a + Math.random() * (b - a); }

function toTexture(canvas, { srgb = true, repeat = [1, 1], aniso = 4 } = {}) {
  const t = new THREE.CanvasTexture(canvas);
  if (srgb) t.colorSpace = THREE.SRGBColorSpace;
  t.wrapS = t.wrapT = THREE.RepeatWrapping;
  t.repeat.set(repeat[0], repeat[1]);
  t.anisotropy = aniso;
  t.needsUpdate = true;
  return t;
}

// Vertical drips / soot streaks
function streaks(ctx, w, h, n, color, { minW = 3, maxW = 22, minH = 120, maxH = 720, alpha = 0.09 } = {}) {
  for (let i = 0; i < n; i++) {
    const x = rnd(0, w), y = rnd(-80, h);
    const ww = rnd(minW, maxW), hh = rnd(minH, maxH);
    const g = ctx.createLinearGradient(0, y, 0, y + hh);
    g.addColorStop(0, 'rgba(0,0,0,0)');
    g.addColorStop(0.25, color);
    g.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.globalAlpha = rnd(alpha * 0.35, alpha);
    ctx.fillStyle = g;
    ctx.fillRect(x, y, ww, hh);
  }
  ctx.globalAlpha = 1;
}

// Fine speckle noise
function speckle(ctx, w, h, n, alpha = 0.05) {
  for (let i = 0; i < n; i++) {
    const v = Math.random() > 0.5 ? 255 : 0;
    ctx.fillStyle = `rgba(${v},${v},${v},${rnd(alpha * 0.3, alpha)})`;
    ctx.fillRect(rnd(0, w), rnd(0, h), rnd(1, 3), rnd(1, 3));
  }
}

function rivetRow(ctx, y, w, { step = 36, r = 3.4, dark = 'rgba(0,0,0,0.55)', hi = 'rgba(255,255,255,0.16)' } = {}) {
  for (let x = step / 2; x < w; x += step) {
    ctx.fillStyle = dark;
    ctx.beginPath(); ctx.arc(x, y, r, 0, 7); ctx.fill();
    ctx.fillStyle = hi;
    ctx.beginPath(); ctx.arc(x - r * 0.3, y - r * 0.32, r * 0.55, 0, 7); ctx.fill();
  }
}

/* ---------------------------------- HULL ---------------------------------- */
// Crimson pressure-hull plating for the lift vessels.
function hullCanvases() {
  const W = 1024, H = 2048;
  const [c, ctx] = makeCanvas(W, H);
  const [, bctx] = makeCanvas(W, H);
  // we need two canvases that stay in sync — draw base into both
  const b = document.createElement('canvas'); b.width = W; b.height = H;

  const g = ctx.createLinearGradient(0, 0, W, 0);
  g.addColorStop(0, '#6f0f1d');
  g.addColorStop(0.28, '#a11c2e');
  g.addColorStop(0.55, '#b32336');
  g.addColorStop(0.8, '#93182a');
  g.addColorStop(1, '#6f0f1d');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, W, H);

  // patchy repaint panels
  for (let i = 0; i < 90; i++) {
    const x = rnd(0, W), y = rnd(0, H), w = rnd(60, 240), h = rnd(50, 190);
    ctx.fillStyle = Math.random() > 0.5 ? `rgba(255,80,90,${rnd(0.02, 0.06)})` : `rgba(40,0,8,${rnd(0.03, 0.08)})`;
    ctx.fillRect(x, y, w, h);
  }

  // horizontal panel seams + rivets
  ctx.lineWidth = 4;
  for (let y = 0; y <= H; y += 146) {
    ctx.strokeStyle = 'rgba(20,0,5,0.5)';
    ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(W, y); ctx.stroke();
    ctx.strokeStyle = 'rgba(255,160,160,0.10)';
    ctx.beginPath(); ctx.moveTo(0, y + 4); ctx.lineTo(W, y + 4); ctx.stroke();
    rivetRow(ctx, y + 16, W);
  }
  // staggered vertical seams
  for (let row = 0; row * 146 < H; row++) {
    const y0 = row * 146;
    const off = (row % 2) * 128;
    for (let x = off; x <= W; x += 256) {
      ctx.strokeStyle = 'rgba(20,0,5,0.38)';
      ctx.lineWidth = 3;
      ctx.beginPath(); ctx.moveTo(x, y0); ctx.lineTo(x, y0 + 146); ctx.stroke();
    }
  }
  // wear
  streaks(ctx, W, H, 110, 'rgba(15,4,7,1)', { alpha: 0.12 });
  streaks(ctx, W, H, 40, 'rgba(255,190,180,1)', { alpha: 0.03, minW: 2, maxW: 8 });
  speckle(ctx, W, H, 2600, 0.05);

  // ---- bump companion (grayscale) ----
  bctx.fillStyle = '#8c8c8c';
  bctx.fillRect(0, 0, W, H);
  bctx.lineWidth = 5;
  for (let y = 0; y <= H; y += 146) {
    bctx.strokeStyle = '#2a2a2a';
    bctx.beginPath(); bctx.moveTo(0, y); bctx.lineTo(W, y); bctx.stroke();
  }
  for (let row = 0; row * 146 < H; row++) {
    const y0 = row * 146;
    const off = (row % 2) * 128;
    for (let x = off; x <= W; x += 256) {
      bctx.strokeStyle = '#3a3a3a';
      bctx.lineWidth = 3;
      bctx.beginPath(); bctx.moveTo(x, y0); bctx.lineTo(x, y0 + 146); bctx.stroke();
    }
  }
  for (let y = 16; y <= H; y += 146) {
    for (let x = 18; x < W; x += 36) {
      bctx.fillStyle = '#d8d8d8';
      bctx.beginPath(); bctx.arc(x, y, 3.2, 0, 7); bctx.fill();
    }
  }
  speckle(bctx, W, H, 3200, 0.10);

  return { color: c, bump: b };
}

/* ---------------------------------- STEEL --------------------------------- */
function steelCanvas() {
  const W = 1024, H = 1024;
  const [c, ctx] = makeCanvas(W, H);
  ctx.fillStyle = '#39424a';
  ctx.fillRect(0, 0, W, H);
  // large tonal blobs (painted steel variation)
  for (let i = 0; i < 46; i++) {
    const x = rnd(0, W), y = rnd(0, H), r = rnd(60, 300);
    const g = ctx.createRadialGradient(x, y, 0, x, y, r);
    const col = Math.random() > 0.5 ? '70,84,94' : '38,45,52';
    g.addColorStop(0, `rgba(${col},${rnd(0.10, 0.25)})`);
    g.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = g;
    ctx.fillRect(x - r, y - r, r * 2, r * 2);
  }
  // panel grid
  ctx.strokeStyle = 'rgba(10,13,16,0.6)';
  ctx.lineWidth = 5;
  for (let i = 0; i <= 4; i++) {
    ctx.beginPath(); ctx.moveTo(0, i * 256); ctx.lineTo(W, i * 256); ctx.stroke();
    ctx.beginPath(); ctx.moveTo(i * 256, 0); ctx.lineTo(i * 256, H); ctx.stroke();
  }
  ctx.strokeStyle = 'rgba(160,180,190,0.08)';
  ctx.lineWidth = 2;
  for (let i = 0; i <= 4; i++) {
    ctx.beginPath(); ctx.moveTo(0, i * 256 + 4); ctx.lineTo(W, i * 256 + 4); ctx.stroke();
  }
  for (let i = 0; i <= 4; i++) rivetRow(ctx, i * 256 + 18, W, { step: 42, r: 3 });
  // rust weeps
  streaks(ctx, W, H, 70, 'rgba(96,62,38,1)', { alpha: 0.14, maxW: 16 });
  streaks(ctx, W, H, 50, 'rgba(12,14,16,1)', { alpha: 0.12 });
  speckle(ctx, W, H, 3000, 0.06);
  return c;
}

/* -------------------------------- CONCRETE -------------------------------- */
function concreteCanvas() {
  const W = 1024, H = 1024;
  const [c, ctx] = makeCanvas(W, H);
  ctx.fillStyle = '#24272b';
  ctx.fillRect(0, 0, W, H);
  for (let i = 0; i < 60; i++) {
    const x = rnd(0, W), y = rnd(0, H), r = rnd(40, 260);
    const g = ctx.createRadialGradient(x, y, 0, x, y, r);
    const col = Math.random() > 0.5 ? '46,50,55' : '20,22,25';
    g.addColorStop(0, `rgba(${col},${rnd(0.12, 0.3)})`);
    g.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = g;
    ctx.fillRect(x - r, y - r, r * 2, r * 2);
  }
  // expansion joints
  ctx.strokeStyle = 'rgba(8,9,11,0.85)';
  ctx.lineWidth = 6;
  for (let i = 0; i <= 2; i++) {
    ctx.beginPath(); ctx.moveTo(0, i * 512); ctx.lineTo(W, i * 512); ctx.stroke();
    ctx.beginPath(); ctx.moveTo(i * 512, 0); ctx.lineTo(i * 512, H); ctx.stroke();
  }
  // cracks
  ctx.strokeStyle = 'rgba(10,11,13,0.6)';
  ctx.lineWidth = 2;
  for (let i = 0; i < 14; i++) {
    let x = rnd(0, W), y = rnd(0, H);
    ctx.beginPath(); ctx.moveTo(x, y);
    for (let s = 0; s < 8; s++) {
      x += rnd(-46, 46); y += rnd(-46, 46);
      ctx.lineTo(x, y);
    }
    ctx.stroke();
  }
  // oil stains
  streaks(ctx, W, H, 40, 'rgba(6,7,9,1)', { alpha: 0.16, maxW: 60, maxH: 300, minH: 60 });
  speckle(ctx, W, H, 3600, 0.07);
  return c;
}

/* ---------------------------------- GRATE --------------------------------- */
function grateCanvas() {
  const S = 256;
  const [c, ctx] = makeCanvas(S, S);
  ctx.fillStyle = '#181c20';
  ctx.fillRect(0, 0, S, S);
  const cell = 32;
  for (let y = 0; y < S; y += cell) {
    for (let x = 0; x < S; x += cell) {
      ctx.fillStyle = '#04060a';
      ctx.fillRect(x + 5, y + 5, cell - 10, cell - 10);
      ctx.strokeStyle = 'rgba(150,170,185,0.20)';
      ctx.lineWidth = 2;
      ctx.beginPath();
      ctx.moveTo(x + 4, y + cell - 5); ctx.lineTo(x + 4, y + 4); ctx.lineTo(x + cell - 5, y + 4);
      ctx.stroke();
      ctx.strokeStyle = 'rgba(0,0,0,0.7)';
      ctx.beginPath();
      ctx.moveTo(x + cell - 4, y + 5); ctx.lineTo(x + cell - 4, y + cell - 4); ctx.lineTo(x + 5, y + cell - 4);
      ctx.stroke();
    }
  }
  speckle(ctx, S, S, 500, 0.08);
  return c;
}

/* --------------------------------- HAZARD --------------------------------- */
function hazardCanvas() {
  const S = 512;
  const [c, ctx] = makeCanvas(S, S);
  ctx.fillStyle = '#15171a';
  ctx.fillRect(0, 0, S, S);
  ctx.save();
  ctx.translate(S / 2, S / 2);
  ctx.rotate(-Math.PI / 4);
  ctx.translate(-S, -S);
  const band = 72;
  for (let i = 0; i < 40; i++) {
    ctx.fillStyle = i % 2 === 0 ? '#c9a51d' : '#15171a';
    ctx.fillRect(i * band, 0, band, S * 3);
  }
  ctx.restore();
  streaks(ctx, S, S, 40, 'rgba(10,10,12,1)', { alpha: 0.2, maxW: 14 });
  speckle(ctx, S, S, 1200, 0.09);
  return c;
}

/* ------------------------------- GLOW SPRITE ------------------------------ */
function glowCanvas() {
  const S = 256;
  const [c, ctx] = makeCanvas(S, S);
  const g = ctx.createRadialGradient(S / 2, S / 2, 0, S / 2, S / 2, S / 2);
  g.addColorStop(0, 'rgba(255,255,255,1)');
  g.addColorStop(0.25, 'rgba(220,240,255,0.55)');
  g.addColorStop(0.6, 'rgba(160,210,240,0.14)');
  g.addColorStop(1, 'rgba(120,180,220,0)');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, S, S);
  return c;
}

/* ------------------------------ HULL DECALS ------------------------------- */
function drawLogoMark(ctx, x, y, s) {
  ctx.save();
  ctx.translate(x, y);
  ctx.strokeStyle = 'rgba(242,246,248,0.95)';
  ctx.lineWidth = s * 0.09;
  const r = s * 0.16;
  ctx.beginPath();
  ctx.roundRect(-s / 2, -s / 2, s, s, r);
  ctx.stroke();
  ctx.fillStyle = 'rgba(242,246,248,0.95)';
  ctx.font = `900 ${s * 0.74}px "Arial Black", Arial, sans-serif`;
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  ctx.fillText('S', 0, s * 0.05);
  ctx.restore();
}

function logoCanvas() {
  const W = 2048, H = 1024;
  const [c, ctx] = makeCanvas(W, H);
  // drawn four times around the circumference so it reads from any angle
  for (const cx of [W * 0.125, W * 0.375, W * 0.625, W * 0.875]) {
    drawLogoMark(ctx, cx, H * 0.34, 190);
    ctx.fillStyle = 'rgba(242,246,248,0.95)';
    ctx.font = '900 104px "Arial Black", Arial, sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText('NordexStahl', cx, H * 0.60);
    ctx.font = '600 38px Arial, sans-serif';
    ctx.fillStyle = 'rgba(242,246,248,0.65)';
    ctx.fillText('H E A V Y   L I F T   D I V I S I O N', cx, H * 0.72);
    // small stencil blocks
    ctx.fillStyle = 'rgba(242,246,248,0.5)';
    for (let i = 0; i < 4; i++) ctx.fillRect(cx - 128 + i * 70, H * 0.80, 48, 16);
  }
  return c;
}

function serialCanvas() {
  const W = 2048, H = 512;
  const [c, ctx] = makeCanvas(W, H);
  for (const cx of [W * 0.25, W * 0.75]) {
    ctx.fillStyle = 'rgba(245,248,250,0.92)';
    ctx.font = '900 240px "Arial Black", Arial, sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText('124.12', cx, H * 0.42);
    ctx.font = '700 54px Arial, sans-serif';
    ctx.fillStyle = 'rgba(245,248,250,0.6)';
    ctx.fillText('TITAN-CLASS  ·  NS-HEAVY  ·  MAX LOAD 9 400 t', cx, H * 0.78);
  }
  return c;
}

function signCanvas() {
  const W = 1024, H = 256;
  const [c, ctx] = makeCanvas(W, H);
  ctx.fillStyle = '#0e1319';
  ctx.fillRect(0, 0, W, H);
  // hazard border strips
  const hz = hazardCanvas();
  ctx.save();
  ctx.beginPath(); ctx.rect(0, 0, W, 26); ctx.clip();
  ctx.drawImage(hz, 0, -140, W, 512);
  ctx.restore();
  ctx.save();
  ctx.beginPath(); ctx.rect(0, H - 26, W, 26); ctx.clip();
  ctx.drawImage(hz, 0, -140, W, 512);
  ctx.restore();
  ctx.fillStyle = '#d8b41a';
  ctx.font = '900 84px "Arial Black", Arial, sans-serif';
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  ctx.fillText('SECTOR 07 · CARGO INTAKE', W / 2, H * 0.42);
  ctx.fillStyle = 'rgba(200,220,230,0.55)';
  ctx.font = '600 34px Arial, sans-serif';
  ctx.fillText('NORDEXSTAHL MEGA PLANT — AUTHORIZED CARGO ONLY', W / 2, H * 0.74);
  speckle(ctx, W, H, 600, 0.1);
  return c;
}

/* --------------------------------- EXPORT --------------------------------- */
export function makeTextures(aniso = 4) {
  const hull = hullCanvases();
  const steel = steelCanvas();
  const t = {
    hull: toTexture(hull.color, { aniso }),
    hullBump: toTexture(hull.bump, { srgb: false, aniso }),
    steel: toTexture(steel, { aniso }),
    concrete: toTexture(concreteCanvas(), { aniso }),
    grate: toTexture(grateCanvas(), { aniso }),
    hazard: toTexture(hazardCanvas(), { aniso }),
    glow: toTexture(glowCanvas(), { aniso: 1 }),
    logo: toTexture(logoCanvas(), { aniso }),
    serial: toTexture(serialCanvas(), { aniso }),
    sign: toTexture(signCanvas(), { aniso }),
  };
  t.glow.wrapS = t.glow.wrapT = THREE.ClampToEdgeWrapping;
  return t;
}