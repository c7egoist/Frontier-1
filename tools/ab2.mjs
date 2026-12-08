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
const hide = (kind) => page.evaluate((k) => {
  window.__scene.traverse((o) => {
    const m = o.material;
    if (!m) return;
    if (k === 'shaft' && m.type === 'ShaderMaterial' && m.blending === 2) o.visible = false;
    if (k === 'surface' && o.geometry?.type === 'CircleGeometry') o.visible = false;
    if (k === 'sphere' && o.geometry?.type === 'SphereGeometry' && m.type === 'ShaderMaterial') o.visible = false;
  });
}, kind);
for (const k of ['shaft', 'surface', 'sphere']) {
  await hide(k);
  await page.waitForTimeout(2500);
  await page.screenshot({ path: `shots/ab-${k}.png`, timeout: 120000 });
  console.log('saved ab-' + k);
}
await browser.close();
