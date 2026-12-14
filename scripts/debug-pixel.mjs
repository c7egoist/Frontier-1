import chromium from '@sparticuz/chromium';
import puppeteer from 'puppeteer-core';
process.env.LD_LIBRARY_PATH = '/tmp/al2023/lib';
const browser = await puppeteer.launch({
  executablePath: await chromium.executablePath(),
  args: [...chromium.args, '--enable-unsafe-swiftshader', '--use-angle=swiftshader', '--no-sandbox'],
  headless: 'shell', defaultViewport: { width: 1000, height: 700 },
});
const page = await browser.newPage();
page.on('pageerror', (e) => console.log('[pageerror]', e.message));
page.on('console', (m) => console.log('[pg]', m.text()));
await page.goto('http://localhost:4173/', { waitUntil: 'networkidle0', timeout: 90000 });
await page.waitForFunction(() => window.__APP && window.__DBG, { timeout: 90000, polling: 200 });

const out = await page.evaluate(() => {
  const { THREE, scene, camera, renderer } = window.__DBG;
  const app = window.__APP;
  const f = app.webSystem.funnels[0];
  const res = {};

  // --- test A: only funnel visible, render, sample pixels ------------------
  const prevVisible = [];
  scene.traverse((o) => { prevVisible.push([o, o.visible]); });
  scene.traverse((o) => { o.visible = false; });
  f.group.visible = true;
  f.group.children.forEach((m) => { m.visible = true; });
  camera.position.set(1.15, 3.8, 1.45);
  camera.lookAt(1.15, -0.6, 1.05);
  camera.updateMatrixWorld();
  renderer.render(scene, camera);
  res.info1 = JSON.stringify(renderer.info.render);

  const gl = renderer.getContext();
  const cw = renderer.domElement.width, ch = renderer.domElement.height;
  const readAt = (wx, wy, wz) => {
    const v = new THREE.Vector3(wx, wy, wz).project(camera);
    const x = Math.round((v.x * 0.5 + 0.5) * cw);
    const y = Math.round((v.y * 0.5 + 0.5) * ch);
    const px = new Uint8Array(4);
    gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, px);
    return { x, y, rgba: Array.from(px) };
  };
  // funnel mouth wall (right side of tube), skirt, throat centre
  res.mouthWall = readAt(1.15 + 0.7, -0.5, 1.05);
  res.skirt = readAt(1.15 + 1.3, -0.15, 1.05);
  res.throat = readAt(1.15, -1.0, 1.05);

  // --- test B: also make sure ground hidden didn't matter ------------------
  res.funnelChildren = f.group.children.map((c) => ({
    name: c.name, visible: c.visible, mat: c.material.type,
    atc: c.material.alphaToCoverage, side: c.material.side,
    progOK: !!c.material.program,
  }));

  // restore
  prevVisible.forEach(([o, v]) => { o.visible = v; });
  return res;
});
console.log(JSON.stringify(out, null, 1));
await browser.close();
