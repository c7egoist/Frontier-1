/* Full-quality render (bloom on, no ?lite) — proves the shipping experience. */
import chromium from '@sparticuz/chromium';
import { chromium as pw } from 'playwright-core';
const execPath = await chromium.executablePath();
const browser = await pw.launch({
  executablePath: execPath, headless: true,
  env: { ...process.env, LD_LIBRARY_PATH: '/tmp/al2023/lib' },
  args: [...chromium.args, '--use-gl=angle', '--use-angle=swiftshader', '--enable-webgl', '--ignore-gpu-blocklist', '--enable-unsafe-swiftshader'],
});
const page = await browser.newPage({ viewport: { width: 1600, height: 900 } });
page.on('pageerror', (e) => console.log('[pageerror]', String(e).slice(0, 500)));
await page.goto('http://localhost:5173/', { waitUntil: 'networkidle', timeout: 60000 });
await page.waitForTimeout(20000);
console.log('fps:', await page.evaluate(() => document.getElementById('chipFps')?.textContent));
await page.screenshot({ path: 'shots/full-quality.png', timeout: 180000 });
console.log('saved full-quality.png');
await browser.close();
