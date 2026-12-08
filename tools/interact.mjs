/* Interaction QA: card click → focus + info panel, then labels toggle. */
import chromium from '@sparticuz/chromium';
import { chromium as pw } from 'playwright-core';

const url = process.env.SHOT_URL || 'http://localhost:5173/?lite';
const execPath = await chromium.executablePath();
const browser = await pw.launch({
  executablePath: execPath,
  headless: true,
  env: { ...process.env, LD_LIBRARY_PATH: '/tmp/al2023/lib' },
  args: [
    ...chromium.args,
    '--use-gl=angle',
    '--use-angle=swiftshader',
    '--enable-webgl',
    '--ignore-gpu-blocklist',
    '--enable-unsafe-swiftshader',
  ],
});
const page = await browser.newPage({ viewport: { width: 1600, height: 900 } });
page.on('pageerror', (e) => console.log('[pageerror]', String(e).slice(0, 600)));
page.on('console', (m) => {
  if (m.type() === 'error') console.log('[console]', m.text().slice(0, 400));
});

await page.goto(url, { waitUntil: 'networkidle', timeout: 45000 }).catch((e) => console.log('goto:', e.message));
await page.waitForTimeout(8000);

// 1) click the Betta card → focus individual + info panel
await page.click('.card[data-id="betta"]');
await page.waitForTimeout(5000);
await page.screenshot({ path: 'shots/focus-betta.png', timeout: 120000 });
console.log('saved shots/focus-betta.png');
const follow = await page.evaluate(() => document.getElementById('infoFollow')?.textContent);
console.log('follow text:', follow);

// 2) labels on + overview
await page.click('#btnLabels');
console.log('labels cls:', await page.evaluate(() => document.getElementById('btnLabels').className));
await page.click('#btnOverview');
console.log('overview clicked, info cls:', await page.evaluate(() => document.getElementById('info').className));
console.log('labels container:', await page.evaluate(() => document.getElementById('labels')?.style.display));
await page.waitForTimeout(5000);
await page.screenshot({ path: 'shots/labels.png', timeout: 120000 });
console.log('saved shots/labels.png');

await browser.close();
