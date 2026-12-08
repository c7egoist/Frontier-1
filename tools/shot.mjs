/* Headless screenshot helper: node tools/shot.mjs <outfile> [waitMs] [x,y,w,h] */
import chromium from '@sparticuz/chromium';
import { chromium as pw } from 'playwright-core';

const out = process.argv[2] || 'shot.png';
const waitMs = Number(process.argv[3] || 7000);
const url = process.env.SHOT_URL || 'http://localhost:5173/?lite';

const execPath = await chromium.executablePath();
const browser = await pw.launch({
  executablePath: execPath,
  headless: true,
  env: { ...process.env, LD_LIBRARY_PATH: '/tmp/al2023/lib' },
  args: [
    ...chromium.args,
    '--use-gl=angle',
    '--use-angle=swiftshader',
    '--enable-webgl',
    '--ignore-gpu-blocklist',
    '--enable-unsafe-swiftshader',
  ],
});
const page = await browser.newPage({ viewport: { width: 1600, height: 900 } });
page.on('console', (m) => {
  const t = m.type();
  if (t === 'error' || t === 'warning') console.log(`[page:${t}]`, m.text().slice(0, 500));
});
page.on('pageerror', (e) => console.log('[pageerror]', String(e).slice(0, 800)));
page.on('requestfailed', (r) => console.log('[reqfail]', r.url().slice(-80), r.failure()?.errorText));

await page.goto(url, { waitUntil: 'networkidle', timeout: 45000 }).catch((e) => console.log('goto:', e.message));
await page.waitForTimeout(waitMs);
const fps = await page.evaluate(() => document.getElementById('chipFps')?.textContent).catch(() => '?');
console.log('fps chip:', fps);
await page.screenshot({ path: out, timeout: 120000 });
console.log('saved', out);
await browser.close();
