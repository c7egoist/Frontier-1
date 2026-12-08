import chromium from '@sparticuz/chromium';
import { chromium as pw } from 'playwright-core';
const execPath = await chromium.executablePath();
const browser = await pw.launch({
  executablePath: execPath, headless: true,
  env: { ...process.env, LD_LIBRARY_PATH: '/tmp/al2023/lib' },
  args: [...chromium.args, '--use-gl=angle', '--use-angle=swiftshader', '--enable-webgl', '--ignore-gpu-blocklist', '--enable-unsafe-swiftshader'],
});
const page = await browser.newPage({ viewport: { width: 1600, height: 900 } });
page.on('pageerror', (e) => console.log('[pageerror]', String(e).slice(0, 500)));
await page.goto('http://localhost:5173/?lite', { waitUntil: 'networkidle', timeout: 45000 });
await page.waitForTimeout(8000);

// focus the betta via card → camera should glide close
await page.click('.card[data-id="betta"]');
await page.waitForTimeout(6500);
console.log('info cls:', await page.evaluate(() => document.getElementById('info').className));
await page.screenshot({ path: 'shots/qa-focus.png', timeout: 120000 });
console.log('saved qa-focus.png');

// release + labels
await page.click('#btnLabels');
await page.click('#btnOverview');
await page.waitForTimeout(5500);
const state = await page.evaluate(() => ({
  info: document.getElementById('info').className,
  labels: document.getElementById('labels')?.style.display,
  chip: document.querySelector('#labels div')?.style.opacity,
}));
console.log('state:', JSON.stringify(state));
await page.screenshot({ path: 'shots/qa-labels.png', timeout: 120000 });
console.log('saved qa-labels.png');
await browser.close();
