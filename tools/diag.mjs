import chromium from '@sparticuz/chromium';
import { chromium as pw } from 'playwright-core';
const execPath = await chromium.executablePath();
const browser = await pw.launch({
  executablePath: execPath, headless: true,
  env: { ...process.env, LD_LIBRARY_PATH: '/tmp/al2023/lib' },
  args: [...chromium.args, '--use-gl=angle', '--use-angle=swiftshader', '--enable-webgl', '--ignore-gpu-blocklist', '--enable-unsafe-swiftshader'],
});
const page = await browser.newPage({ viewport: { width: 1600, height: 900 } });
page.on('pageerror', (e) => console.log('[pageerror]', String(e).slice(0, 400)));
await page.goto('http://localhost:5173/?lite', { waitUntil: 'networkidle', timeout: 45000 });
await page.waitForTimeout(8000);
const diag = await page.evaluate(() => {
  const out = {};
  for (const id of ['btnLabels', 'btnOverview', 'btnPlay']) {
    const b = document.getElementById(id);
    const r = b.getBoundingClientRect();
    const cx = r.x + r.width / 2, cy = r.y + r.height / 2;
    const el = document.elementFromPoint(cx, cy);
    out[id] = {
      rect: [Math.round(r.x), Math.round(r.y), Math.round(r.width), Math.round(r.height)],
      topEl: el ? `${el.tagName}#${el.id}.${String(el.className).slice(0,40)}` : null,
      hitsSelf: el === b || b.contains(el),
      cls: b.className,
    };
  }
  return out;
});
console.log(JSON.stringify(diag, null, 2));
// real mouse click then report class
await page.click('#btnLabels');
await page.waitForTimeout(400);
console.log('after click:', await page.evaluate(() => document.getElementById('btnLabels').className));
// what does playwright think is at that point?
const box = await page.locator('#btnLabels').boundingBox();
console.log('bbox:', JSON.stringify(box));
await browser.close();
