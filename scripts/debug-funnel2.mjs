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
await page.waitForFunction(() => window.__APP && window.__APP.ready, { timeout: 90000, polling: 200 });

const info = await page.evaluate(() => {
  const app = window.__APP;
  const f = app.webSystem.funnels[0];
  const mesh = f.group.children[0];
  const geo = mesh.geometry;
  const pos = geo.attributes.position;
  const nrm = geo.attributes.normal;
  const aShade = geo.attributes.aShade;
  const aAlpha = geo.attributes.aAlpha;
  geo.computeBoundingBox();
  // sample normals in the skirt (first rows)
  const cols = Math.round(Math.sqrt(pos.count)); // rough
  const samples = [];
  for (const idx of [10, 60, 130, 400, 1500]) {
    if (idx < pos.count) samples.push({
      idx,
      p: [pos.getX(idx).toFixed(2), pos.getY(idx).toFixed(2), pos.getZ(idx).toFixed(2)],
      n: [nrm.getX(idx).toFixed(2), nrm.getY(idx).toFixed(2), nrm.getZ(idx).toFixed(2)],
      shade: aShade ? +aShade.getX(idx).toFixed(3) : null,
      alpha: aAlpha ? +aAlpha.getX(idx).toFixed(3) : null,
    });
  }
  return {
    visible: mesh.visible, frustumCulled: mesh.frustumCulled,
    matType: mesh.material.type, defines: mesh.material.defines,
    alphaToCoverage: mesh.material.alphaToCoverage,
    side: mesh.material.side, transparent: mesh.material.transparent,
    bbox: [geo.boundingBox.min.toArray().map(v=>+v.toFixed(2)), geo.boundingBox.max.toArray().map(v=>+v.toFixed(2))],
    posCount: pos.count, indexCount: geo.index.count,
    samples,
    parentVisible: f.group.visible, groupVisible: app.webSystem.group.visible,
  };
});
console.log(JSON.stringify(info, null, 1));

// force MeshBasicMaterial red to test geometry visibility
await page.evaluate(() => {
  const app = window.__APP;
  const THREE = window.__T || null;
  app.webSystem.group.traverse((o) => { if (o.name) o.visible = o.name.startsWith('funnel-0'); });
  app.spiderManager.group.visible = false;
  const f = app.webSystem.funnels[0];
  for (const m of f.group.children) {
    // swap to built-in basic material via constructor from an existing one
    m.material = m.material.clone();
    m.material.fragmentShader = 'void main(){ gl_FragColor = vec4(1.0,0.2,0.1,1.0); }';
    m.material.vertexShader = `
      varying vec3 vp;
      void main(){
        vec3 transformed = position;
        #ifdef USE_INSTANCING
          transformed = (instanceMatrix * vec4(transformed,1.0)).xyz;
        #endif
        vec4 wp = modelMatrix * vec4(transformed,1.0);
        vp = wp.xyz;
        gl_Position = projectionMatrix * viewMatrix * wp;
      }`;
    m.material.uniforms = {};
    m.material.defines = {};
    m.material.alphaToCoverage = false;
    m.material.transparent = false;
    m.material.side = 2;
    m.material.needsUpdate = true;
  }
  document.querySelectorAll('.lil-gui, #hud, #title').forEach(el => el.style.display = 'none');
  window.__APP.setPreset('top');
});
await new Promise(r => setTimeout(r, 15000));
await page.screenshot({ path: '/tmp/funnel-red.png' });
console.log('saved red test');
await browser.close();
