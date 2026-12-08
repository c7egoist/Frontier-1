import chromium from '@sparticuz/chromium';
import { chromium as pw } from 'playwright-core';
const execPath = await chromium.executablePath();
const browser = await pw.launch({
  executablePath: execPath, headless: true,
  env: { ...process.env, LD_LIBRARY_PATH: '/tmp/al2023/lib' },
  args: [...chromium.args, '--use-gl=angle', '--use-angle=swiftshader', '--enable-webgl', '--ignore-gpu-blocklist', '--enable-unsafe-swiftshader'],
});
const page = await browser.newPage({ viewport: { width: 1600, height: 900 } });
page.on('pageerror', (e) => console.log('[pageerror]', String(e).slice(0, 300)));
page.on('console', (m) => { if (m.type() === 'error') console.log('[cerr]', m.text().slice(0, 200)); });
await page.goto('http://localhost:5173/', { waitUntil: 'networkidle', timeout: 60000 });
const snap = async (t) => {
  const s = await page.evaluate(() => ({
    t: performance.now() | 0,
    info: document.getElementById('info').className,
    labelsBtn: document.getElementById('btnLabels').className,
    active: document.querySelector('.card.active')?.dataset.id ?? null,
    chip: document.querySelector('#labels div')?.style.opacity,
    cursor: document.elementFromPoint(780, 460)?.tagName ?? null,
  }));
  console.log(`t=${t}s`, JSON.stringify(s));
};
await page.waitForTimeout(4000); await snap(4);
await page.waitForTimeout(8000); await snap(12);
await page.waitForTimeout(13000); await snap(25);
await browser.close();
