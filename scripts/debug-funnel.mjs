import chromium from '@sparticuz/chromium';
import puppeteer from 'puppeteer-core';
process.env.LD_LIBRARY_PATH = '/tmp/al2023/lib';
const browser = await puppeteer.launch({
  executablePath: await chromium.executablePath(),
  args: [...chromium.args, '--enable-unsafe-swiftshader', '--use-angle=swiftshader', '--no-sandbox'],
  headless: 'shell', defaultViewport: { width: 1100, height: 750 },
});
const page = await browser.newPage();
page.on('pageerror', (e) => console.log('[pageerror]', e.message));
page.on('console', (m) => { if (m.type() === 'error') console.log('[console]', m.text()); });
await page.goto('http://localhost:4173/', { waitUntil: 'networkidle0', timeout: 90000 });
await page.waitForFunction(() => window.__APP && window.__APP.ready, { timeout: 90000, polling: 200 });
await page.evaluate(() => {
  const app = window.__APP;
  // isolate funnel-0
  app.spiderManager.group.visible = false;
  app.webSystem.group.traverse((o) => {
    if (o.name && !o.name.startsWith('funnel-0')) o.visible = false;
  });
  // hide environment & GUI
  document.querySelectorAll('.lil-gui, #hud, #title').forEach(el => el.style.display = 'none');
  // camera looking into the funnel from above at an angle
  const cam = app.camera ?? null;
});
// use preset 'top' then nudge closer
await page.evaluate(() => { window.__APP.setPreset('top'); });
await new Promise(r => setTimeout(r, 15000));
await page.evaluate(() => {
  const T = window.__THREE_CAM;
});
await new Promise(r => setTimeout(r, 3000));
await page.screenshot({ path: '/tmp/funnel-only.png' });
console.log('saved /tmp/funnel-only.png');
await browser.close();
