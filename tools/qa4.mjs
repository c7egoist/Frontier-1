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
for (const id of ['angel', 'koi']) {
  await page.click(`.card[data-id="${id}"]`);
  await page.waitForTimeout(6500);
  await page.screenshot({ path: `shots/qa-${id}.png`, timeout: 120000 });
  console.log('saved', id);
  await page.click('#btnOverview');
  await page.waitForTimeout(3000);
}
await browser.close();
