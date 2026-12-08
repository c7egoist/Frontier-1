import chromium from '@sparticuz/chromium';
import { chromium as pw } from 'playwright-core';
const execPath = await chromium.executablePath();
const browser = await pw.launch({
  executablePath: execPath, headless: true,
  env: { ...process.env, LD_LIBRARY_PATH: '/tmp/al2023/lib' },
  args: [...chromium.args, '--use-gl=angle', '--use-angle=swiftshader', '--enable-webgl', '--ignore-gpu-blocklist', '--enable-unsafe-swiftshader'],
});
const page = await browser.newPage({ viewport: { width: 1600, height: 900 } });
const bad = [];
page.on('requestfailed', (r) => bad.push('FAILED ' + r.url()));
page.on('response', (r) => { if (r.status() >= 400) bad.push(r.status() + ' ' + r.url()); });
page.on('pageerror', (e) => bad.push('JS ' + String(e).slice(0, 200)));
await page.goto('http://localhost:5173/?lite', { waitUntil: 'networkidle', timeout: 45000 });
await page.waitForTimeout(9000);
const st = await page.evaluate(() => ({
  fish: document.querySelectorAll('.card').length,
  individuals: document.querySelector('#chipFish')?.textContent,
  fps: document.querySelector('#chipFps')?.textContent,
}));
console.log('state:', JSON.stringify(st));
console.log('errors:', bad.length ? bad : 'none');
await page.screenshot({ path: 'shots/textures-jpg.png', timeout: 120000 });
await browser.close();
