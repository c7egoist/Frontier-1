import chromium from '@sparticuz/chromium';
import puppeteer from 'puppeteer-core';
process.env.LD_LIBRARY_PATH = '/tmp/al2023/lib';
const browser = await puppeteer.launch({
  executablePath: await chromium.executablePath(),
  args: [...chromium.args, '--enable-unsafe-swiftshader', '--use-angle=swiftshader', '--no-sandbox'],
  headless: 'shell', defaultViewport: { width: 1100, height: 780 },
});
const page = await browser.newPage();
page.on('pageerror', (e) => console.log('[pageerror]', e.message));
await page.goto('http://localhost:4173/', { waitUntil: 'networkidle0', timeout: 90000 });
await page.waitForFunction(() => window.__APP && window.__APP.ready, { timeout: 90000, polling: 200 });

const snap = () => page.evaluate(() => {
  const { THREE, camera, controls, renderer, scene } = window.__DBG;
  const hash = window.__APP.webSystem.hash;
  const spiders = window.__APP.spiderManager.spiders;
  // aim camera at the sheet spider
  const sp = spiders[1];
  const p = sp.root.position;
  camera.position.set(p.x + 1.1, p.y + 0.65, p.z + 1.2);
  controls.target.copy(p); controls.update();
  const rows = spiders.map((s) => ({
    kind: s.kind,
    pos: s.pos.toArray().map((v) => +v.toFixed(3)),
    heading: s.heading.toArray().map((v) => +v.toFixed(2)),
    idle: +s.idleTimer.toFixed(2),
    feetOn: s.legs.filter((l) => l.home && hash.query(l.home, 0.06)).length + '/' + s.legs.length,
  }));
  for (let i = 0; i < 2; i++) renderer.render(scene, camera);
  return rows;
});

const a = await snap();
// headless runs ~0.5 fps with dt capped — force the spiders into wandering
await page.evaluate(() => { window.__APP.spiderManager.spiders.forEach((s) => { s.idleTimer = -1; }); });
await new Promise(r => setTimeout(r, 25000));
await page.evaluate(() => { window.__APP.spiderManager.spiders.forEach((s) => { s.idleTimer = -1; }); });
await new Promise(r => setTimeout(r, 25000));
const b = await snap();
await page.screenshot({ path: '/tmp/motion-b.png' });
// displacement
const disp = a.map((ra, i) => {
  const rb = b[i];
  const d = Math.hypot(rb.pos[0]-ra.pos[0], rb.pos[1]-ra.pos[1], rb.pos[2]-ra.pos[2]);
  return { kind: ra.kind, moved: +d.toFixed(3), from: ra.pos, to: rb.pos, feetA: ra.feetOn, feetB: rb.feetOn, idleA: ra.idle, idleB: rb.idle };
});
console.log(JSON.stringify(disp, null, 1));
await browser.close();
