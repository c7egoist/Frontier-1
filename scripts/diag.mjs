import chromium from '@sparticuz/chromium';
import puppeteer from 'puppeteer-core';
process.env.LD_LIBRARY_PATH = '/tmp/al2023/lib';
const execPath = await chromium.executablePath();
const browser = await puppeteer.launch({
  executablePath: execPath,
  args: [...chromium.args, '--enable-unsafe-swiftshader', '--use-angle=swiftshader', '--no-sandbox'],
  headless: 'shell', defaultViewport: { width: 900, height: 600 },
});
const page = await browser.newPage();
const logs = [];
page.on('console', (m) => logs.push(`[${m.type()}] ${m.text()}`));
page.on('pageerror', (e) => logs.push(`[pageerror] ${e.message}\n${e.stack||''}`));
page.on('requestfailed', (r) => logs.push(`[reqfail] ${r.url()} ${r.failure()?.errorText}`));
await page.goto('http://localhost:4173/', { waitUntil: 'load', timeout: 60000 });
await new Promise((r) => setTimeout(r, 12000));
const state = await page.evaluate(() => ({
  app: !!window.__APP, ready: window.__APP?.ready, stats: window.__APP?.lastStats || null,
}));
console.log('STATE', JSON.stringify(state));
console.log(logs.slice(0, 40).join('\n'));
await browser.close();
