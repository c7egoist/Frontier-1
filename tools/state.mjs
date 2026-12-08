import chromium from '@sparticuz/chromium';
import { chromium as pw } from 'playwright-core';
const execPath = await chromium.executablePath();
const browser = await pw.launch({
  executablePath: execPath, headless: true,
  env: { ...process.env, LD_LIBRARY_PATH: '/tmp/al2023/lib' },
  args: [...chromium.args, '--use-gl=angle', '--use-angle=swiftshader', '--enable-webgl', '--ignore-gpu-blocklist', '--enable-unsafe-swiftshader'],
});
const page = await browser.newPage({ viewport: { width: 1600, height: 900 } });
await page.goto('http://localhost:5173/?lite', { waitUntil: 'networkidle', timeout: 45000 });
await page.waitForTimeout(7000);
console.log('fresh:', JSON.stringify(await page.evaluate(() => ({
  labelsBtn: document.getElementById('btnLabels').className,
  behaviorBtn: document.getElementById('btnBehavior').className,
  chip0: document.querySelector('#labels div')?.style.opacity,
  container: document.getElementById('labels')?.style.display,
}))));
await page.click('.card[data-id="clownfish"]');
await page.waitForTimeout(1500);
console.log('after card click:', JSON.stringify(await page.evaluate(() => ({
  labelsBtn: document.getElementById('btnLabels').className,
  chip0: document.querySelector('#labels div')?.style.opacity,
}))));
await browser.close();
