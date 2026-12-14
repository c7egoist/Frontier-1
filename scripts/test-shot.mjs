import chromium from '@sparticuz/chromium';
import puppeteer from 'puppeteer-core';

const url = process.argv[2] || 'data:text/html,<canvas id=c></canvas><script>const gl=document.getElementById("c").getContext("webgl2");document.title=gl?"WEBGL2-OK":"NO-GL";</script>';
const out = process.argv[3] || '/tmp/test.png';

const execPath = await chromium.executablePath();
console.log('chromium at', execPath);
process.env.LD_LIBRARY_PATH = '/tmp/al2023/lib' + (process.env.LD_LIBRARY_PATH ? ':' + process.env.LD_LIBRARY_PATH : '');
const browser = await puppeteer.launch({
  executablePath: execPath,
  args: [...chromium.args, '--enable-unsafe-swiftshader', '--use-angle=swiftshader', '--no-sandbox'],
  headless: 'shell',
  defaultViewport: { width: 800, height: 600 },
});
const page = await browser.newPage();
page.on('console', (m) => console.log('[page]', m.type(), m.text()));
page.on('pageerror', (e) => console.log('[pageerror]', e.message));
await page.goto(url, { waitUntil: 'load', timeout: 60000 });
await new Promise((r) => setTimeout(r, 1500));
console.log('title:', await page.title());
await page.screenshot({ path: out });
console.log('saved', out);
await browser.close();
