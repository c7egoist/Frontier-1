import assert from 'node:assert/strict';
import { chromium } from 'playwright-core';

const url = process.env.FRONTIER_EDITOR_URL || 'http://127.0.0.1:8092/';
const browser = await chromium.launch({ executablePath: process.env.FRONTIER_BROWSER_EXECUTABLE || '/tmp/chromium', args: ['--no-sandbox', '--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
const page = await browser.newPage({ viewport: { width: 1500, height: 950 }, reducedMotion: 'reduce' });
page.setDefaultTimeout(30000);
try {
  await page.goto(url);
  await page.evaluate(() => localStorage.clear());
  await page.goto(url + '?inspect=cube');
  await page.getByLabel('Edit workspace').selectOption('object-uv');
  const layers = page.getByLabel('Active UV layer', { exact: true });
  assert.equal(await layers.count(), 0, 'layer controls are hidden by default');
  assert.equal(await page.locator('[data-outliner-row^="group-uv-demo"]').count(), 0);

  await page.getByRole('button', { name: 'Filter outliner' }).click();
  await page.getByRole('button', { name: 'Layers', exact: true }).click();
  await page.locator('.menu-dismiss').click({ position: { x: 5, y: 5 } });
  await layers.waitFor();
  assert(await page.locator('[data-outliner-row="cube"]').count());
  await layers.selectOption('group-uv-demo-vehicles');
  assert.equal(await page.locator('[data-outliner-row="cube"]').count(), 0, 'the active layer filters membership');

  await page.getByRole('button', { name: 'Filter outliner' }).click();
  await page.getByRole('button', { name: 'Clear filters' }).click();
  assert.equal(await layers.count(), 0);
  await page.getByLabel('Edit workspace').selectOption('foliage');
  assert.equal(await page.locator('.layer-bar, .uv-layer-bar').count(), 0);
  assert.equal(await page.locator('[data-outliner-row="sun"]').count(), 1, 'the unfiltered Outliner remains the full scene');
  console.log('PASS: UV named layer selector is opt-in and switches membership.');
} finally {
  await browser.close();
}
