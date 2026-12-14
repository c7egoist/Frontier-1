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
await page.evaluate(() => window.__APP.setPreset('overview'));
try { await page.waitForFunction(() => window.__APP.cameraState().t >= 1, { timeout: 90000, polling: 250 }); } catch {}
const out = await page.evaluate(() => {
  const { THREE, camera, renderer } = window.__DBG;
  camera.updateMatrixWorld(true);
  camera.updateProjectionMatrix();
  const proj = (v3) => {
    const p = new THREE.Vector3(...v3).project(camera);
    return { x: Math.round((p.x * 0.5 + 0.5) * 1400), y: Math.round((1 - (p.y * 0.5 + 0.5)) * 875), z: +p.z.toFixed(3) };
  };
  const w = window.__APP.webSystem;
  const sm = window.__APP.spiderManager.spiders.map((s) => ({
    kind: s.kind, root: s.root.position.toArray().map((v) => +v.toFixed(2)),
    px: proj(s.root.position.toArray()),
  }));
  return {
    camPos: camera.position.toArray().map((v) => +v.toFixed(2)),
    fov: camera.fov, aspect: +camera.aspect.toFixed(2),
    vp: renderer.getViewport(new THREE.Vector3()).toArray(),
    size: renderer.getSize(new THREE.Vector2()).toArray(),
    throat: proj([1.15, -0.5, 1.05]),
    craterRim: proj([1.15, 0.02, 2.0]),
    funnel2Mouth: w.funnels[1] ? proj(w.funnels[1].mouthCenter.toArray().map(v => +v.toFixed(2))) : null,
    funnel1Mouth: proj(w.funnels[0].mouthCenter.toArray().map(v => +v.toFixed(2))),
    ledge: proj([-4, 3.9, -3.4]),
    spiders: sm,
  };
});
console.log(JSON.stringify(out, null, 1));
await browser.close();
