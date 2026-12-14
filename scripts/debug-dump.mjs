import chromium from '@sparticuz/chromium';
import puppeteer from 'puppeteer-core';
process.env.LD_LIBRARY_PATH = '/tmp/al2023/lib';
const browser = await puppeteer.launch({
  executablePath: await chromium.executablePath(),
  args: [...chromium.args, '--enable-unsafe-swiftshader', '--use-angle=swiftshader', '--no-sandbox'],
  headless: 'shell', defaultViewport: { width: 800, height: 600 },
});
const page = await browser.newPage();
page.on('pageerror', (e) => console.log('[pageerror]', e.message));
await page.goto('http://localhost:4173/', { waitUntil: 'networkidle0', timeout: 90000 });
await page.waitForFunction(() => window.__APP && window.__APP.ready, { timeout: 90000, polling: 200 });
const dump = await page.evaluate(() => {
  const app = window.__APP;
  const ws = app.webSystem;
  const out = { funnels: [], sheets: [], spiders: [], groupNames: [] };
  ws.group.traverse((o) => { if (o.name) out.groupNames.push(o.name); });
  for (const f of ws.funnels) out.funnels.push({
    name: f.name, mouth: f.mouthCenter.toArray().map(v => +v.toFixed(2)),
    axis: f.axis.toArray(), tris: f.tris.length,
  });
  for (const s of ws.sheets) out.sheets.push({
    name: s.name, centroid: s.centroid.toArray().map(v => +v.toFixed(2)), tris: s.tris.length,
  });
  for (const sp of app.spiderManager.spiders) out.spiders.push({
    kind: sp.kind, side: sp.side, pos: sp.pos.toArray().map(v => +v.toFixed(2)),
    root: sp.root.position.toArray().map(v => +v.toFixed(2)),
    feet: sp.legs.filter(l => l.home).length,
  });
  return out;
});
console.log(JSON.stringify(dump, null, 1));
await browser.close();
