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
page.on('console', (m) => { if (m.type() === 'error') console.log('[cerr]', m.text().slice(0, 300)); });
await page.goto('http://localhost:5173/?lite', { waitUntil: 'networkidle', timeout: 45000 });
await page.waitForTimeout(8000);
await page.click('.card[data-id="betta"]');
await page.waitForTimeout(7000);
await page.screenshot({ path: 'shots/qa-betta-close.png', timeout: 120000 });
console.log('saved qa-betta-close.png');
await browser.close();
