import chromium from '@sparticuz/chromium';
import puppeteer from 'puppeteer-core';
process.env.LD_LIBRARY_PATH = '/tmp/al2023/lib';
const browser = await puppeteer.launch({
  executablePath: await chromium.executablePath(),
  args: [...chromium.args, '--enable-unsafe-swiftshader', '--use-angle=swiftshader', '--no-sandbox'],
  headless: 'shell', defaultViewport: { width: 1400, height: 875 },
});
const page = await browser.newPage();
page.on('pageerror', (e) => console.log('[pageerror]', e.message));
await page.goto('http://localhost:4173/', { waitUntil: 'networkidle0', timeout: 90000 });
await page.waitForFunction(() => window.__APP && window.__APP.ready, { timeout: 90000, polling: 200 });
await new Promise(r => setTimeout(r, 6000));
await page.evaluate(() => {
  const { THREE, camera } = window.__DBG;
  camera.updateMatrixWorld(true);
  const proj = (v3) => {
    const p = new THREE.Vector3(...v3).project(camera);
    return { x: (p.x * 0.5 + 0.5) * innerWidth, y: (1 - (p.y * 0.5 + 0.5)) * innerHeight };
  };
  const marks = [];
  window.__APP.spiderManager.spiders.forEach((s, i) => {
    const p = proj(s.root.position.toArray());
    marks.push({ label: `S${i}:${s.kind}`, ...p });
  });
  const f1 = proj(window.__APP.webSystem.funnels[0].mouthCenter.toArray());
  marks.push({ label: 'F1', ...f1 });
  for (const m of marks) {
    const d = document.createElement('div');
    d.textContent = m.label;
    d.style.cssText = `position:fixed;left:${m.x - 20}px;top:${m.y - 10}px;z-index:99999;
      background:red;color:#fff;font:bold 16px monospace;padding:2px 6px;`;
    document.body.appendChild(d);
  }
  return marks;
});
await page.screenshot({ path: '/tmp/marked.png' });
console.log('saved');
await browser.close();
