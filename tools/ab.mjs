import chromium from '@sparticuz/chromium';
import { chromium as pw } from 'playwright-core';
const execPath = await chromium.executablePath();
const browser = await pw.launch({
  executablePath: execPath, headless: true,
  env: { ...process.env, LD_LIBRARY_PATH: '/tmp/al2023/lib' },
  args: [...chromium.args, '--use-gl=angle', '--use-angle=swiftshader', '--enable-webgl', '--ignore-gpu-blocklist', '--enable-unsafe-swiftshader'],
});
const page = await browser.newPage({ viewport: { width: 1600, height: 900 } });
await page.goto('http://localhost:5173/?lite', { waitUntil: 'networkidle', timeout: 45000 });
await page.waitForTimeout(7000);
const inv = await page.evaluate(() => {
  const out = [];
  window.__scene.traverse((o) => {
    if (o.isMesh || o.isPoints || o.isInstancedMesh) {
      const m = o.material;
      out.push({
        type: o.geometry?.type,
        mat: m?.type,
        add: !!m?.blending && m.blending !== 1,
        transparent: !!m?.transparent,
        side: m?.side,
        y: +o.position.y.toFixed(1),
        scale: o.scale.x.toFixed(1),
        visible: o.visible,
      });
    }
  });
  return out;
});
const counts = {};
for (const o of inv) { const k = `${o.type}|${o.mat}|add=${o.add}`; counts[k] = (counts[k] || 0) + 1; }
console.log(Object.entries(counts).map(([k, v]) => `${v}× ${k}`).join('\n'));
await browser.close();
