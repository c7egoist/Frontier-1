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

  const env = scene.getObjectByName('ground')?.parent; // env group unnamed; hide known meshes
  const hideList = [];
  scene.traverse((o) => {
    if (o === scene) return;
    if (f.group === o || f.group.children.includes(o) || f.group.parent === o) return;
    // hide top-level & siblings
    hideList.push(o);
  });
  // simpler: hide everything except scene→(funnel group)
  scene.children.forEach((c) => { c.visible = false; });
  // webs group visible but only funnel child
  const webs = app.webSystem.group;
  scene.add(webs); // re-attach (it's already child of scene)
  webs.visible = true;
  webs.children.forEach((c) => { c.visible = (c === f.group); });
  f.group.visible = true;
  f.group.children.forEach((c) => { c.visible = true; });

  camera.position.set(1.15, 3.8, 1.45);
  camera.lookAt(1.15, -0.6, 1.05);
  camera.updateMatrixWorld();
  renderer.render(scene, camera);
  res.info = JSON.stringify(renderer.info.render);
  res.programs = renderer.info.programs.length;
  res.diagnostics = renderer.info.programs
    .filter((p) => p.diagnostics)
    .map((p) => ({ name: p.name, diag: p.diagnostics.fragmentShader?.log || p.diagnostics.vertexShader?.log }));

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
  res.mouthWall = readAt(1.15 + 0.65, -0.5, 1.05);
  res.skirt = readAt(1.15 + 1.3, -0.1, 1.05);
  res.throat = readAt(1.15, -1.2, 1.05);

  // restore
  scene.children.forEach((c) => { c.visible = true; });
  webs.children.forEach((c) => { c.visible = true; });
  return res;
});
console.log(JSON.stringify(out, null, 1));
await browser.close();
