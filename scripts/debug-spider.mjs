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

// let spiders animate a while
await new Promise(r => setTimeout(r, 8000));

const info = await page.evaluate(() => {
  const { THREE, camera, controls } = window.__DBG;
  const spiders = window.__APP.spiderManager.spiders;
  const hash = window.__APP.webSystem.hash;
  const out = { spiders: [] };
  // pick the funnel spider (or first)
  const sp = spiders[0];
  const p = sp.root.position;
  camera.position.set(p.x + 0.85, p.y + 0.5, p.z + 0.95);
  controls.target.copy(p);
  controls.update();
  camera.lookAt(p);
  for (const s of spiders) {
    const feet = s.legs.map((l) => {
      if (!l.home) return null;
      const q = hash.query(l.home, 0.06);
      return { on: !!q, d: q ? +q.dist.toFixed(4) : null, type: q ? q.type : null };
    });
    out.spiders.push({
      kind: s.kind, side: s.side,
      pos: s.pos.toArray().map(v => +v.toFixed(2)),
      root: s.root.position.toArray().map(v => +v.toFixed(2)),
      feet,
      moving: s.idleTimer <= 0,
    });
  }
  return out;
});
console.log(JSON.stringify(info, null, 1));
await new Promise(r => setTimeout(r, 4000));
await page.screenshot({ path: '/tmp/spider-closeup.png' });
console.log('saved');
await browser.close();
