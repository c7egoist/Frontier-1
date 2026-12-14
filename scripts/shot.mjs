// Headless screenshot QA: loads the demo, waits for generation, captures PNGs.
// usage: node scripts/shot.mjs [--out path.png] [--preset overview] [--wait 6000]
//        [--set key=value ...] [--seed 4242] [--vp 1600x900]
import chromium from '@sparticuz/chromium';
import puppeteer from 'puppeteer-core';

const args = process.argv.slice(2);
const opt = { out: '/tmp/shot.png', preset: null, wait: 6000, set: [], seed: null, vp: '1400x850', url: 'http://localhost:4173/' };
for (let i = 0; i < args.length; i++) {
  const a = args[i];
  if (a === '--out') opt.out = args[++i];
  else if (a === '--preset') opt.preset = args[++i];
  else if (a === '--wait') opt.wait = Number(args[++i]);
  else if (a === '--set') opt.set.push(args[++i]);
  else if (a === '--seed') opt.seed = Number(args[++i]);
  else if (a === '--vp') opt.vp = args[++i];
  else if (a === '--url') opt.url = args[++i];
}

const [vw, vh] = opt.vp.split('x').map(Number);

process.env.LD_LIBRARY_PATH = '/tmp/al2023/lib' + (process.env.LD_LIBRARY_PATH ? ':' + process.env.LD_LIBRARY_PATH : '');
const execPath = await chromium.executablePath();
const browser = await puppeteer.launch({
  executablePath: execPath,
  args: [...chromium.args, '--enable-unsafe-swiftshader', '--use-angle=swiftshader',
    '--no-sandbox', '--disable-dev-shm-usage', '--hide-scrollbars'],
  headless: 'shell',
  defaultViewport: { width: vw, height: vh, deviceScaleFactor: 1 },
});
const page = await browser.newPage();
const logs = [];
page.on('console', (m) => logs.push(`[${m.type()}] ${m.text()}`));
page.on('pageerror', (e) => logs.push(`[pageerror] ${e.message}`));
page.on('requestfailed', (r) => logs.push(`[reqfail] ${r.url()} ${r.failure()?.errorText}`));

await page.goto(opt.url, { waitUntil: 'networkidle0', timeout: 90000 });

// wait for app ready + generation
await page.waitForFunction(() => window.__APP && window.__APP.ready, { timeout: 90000, polling: 200 });

// apply param overrides
if (opt.seed) {
  await page.evaluate((s) => { window.__APP.params.seed = s; window.__APP.regenerate(); }, opt.seed);
}
for (const kv of opt.set) {
  const eq = kv.indexOf('=');
  const k = kv.slice(0, eq);
  let v = kv.slice(eq + 1);
  v = isNaN(Number(v)) ? v : Number(v);
  await page.evaluate((kk, vv) => {
    window.__APP.params[kk] = vv;
    if (kk === 'spiderCount') window.__APP.respopulateSpiders();
    else if (kk === 'translucency' || kk === 'silkOpacity') window.__APP.applyMaterial();
    else window.__APP.regenerate();
  }, k, v);
}
if (opt.preset) {
  await page.evaluate((p) => window.__APP.setPreset(p), opt.preset);
  // software rendering runs at ~1-3 fps — wait until the tween actually finishes
  try {
    await page.waitForFunction(() => window.__APP.cameraState().t >= 1, { timeout: 90000, polling: 250 });
  } catch { console.log('camera tween timeout — continuing'); }
  await new Promise((r) => setTimeout(r, 800));
}

// let the software renderer produce frames & let spiders animate a bit
await new Promise((r) => setTimeout(r, opt.wait));

const stats = await page.evaluate(() => window.__APP.lastStats || null);
// force fresh frames synchronously — rAF may be throttled in headless
await page.evaluate(() => {
  const { renderer, scene, camera, controls } = window.__DBG;
  controls.update();
  for (let i = 0; i < 3; i++) renderer.render(scene, camera);
});
const cam = await page.evaluate(() => ({
  p: window.__DBG.camera.position.toArray().map((v) => +v.toFixed(2)),
  t: window.__DBG.controls.target.toArray().map((v) => +v.toFixed(2)),
  tween: window.__APP.cameraState(),
}));
await page.screenshot({ path: opt.out });
console.log('saved', opt.out, 'camera:', JSON.stringify(cam));
if (stats) console.log('stats:', JSON.stringify(stats));
const errs = logs.filter((l) => l.includes('error') || l.includes('pageerror') || l.includes('reqfail'));
if (errs.length) console.log('LOGS:\n' + errs.slice(0, 30).join('\n'));
else console.log('no page errors');
await browser.close();
