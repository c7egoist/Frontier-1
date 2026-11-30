import assert from 'node:assert/strict';
import { chromium } from 'playwright-core';
const url=process.env.FRONTIER_EDITOR_URL || 'http://127.0.0.1:8093/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE || '/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1400,height:900},reducedMotion:'reduce'}); page.setDefaultTimeout(30000);
const errors=[];page.on('pageerror',e=>errors.push(e.stack));
try {
 await page.goto(url,{waitUntil:'domcontentloaded'}); await page.evaluate(()=>localStorage.clear()); await page.goto(url+'?inspect=cube',{waitUntil:'domcontentloaded'});
 const mode=page.getByLabel('Edit workspace'); await mode.selectOption('object-bake');
 const warning=page.locator('.outliner-bake-warning-icon'); await warning.waitFor();
 assert.match(await warning.getAttribute('aria-label'),/Cube.*UV islands overlap/);
 assert.equal(await warning.evaluate(n=>!!n.closest('[data-outliner-row="cube"]') && !n.closest('.workspace-surface-header')),true);
 assert.equal(await page.locator('.scene-bake-refusal, .outliner-bake-warning').count(),0);
 assert(await page.getByRole('button',{name:'Bake 5 maps'}).isDisabled());
 await page.locator('[data-outliner-row="sphere"] .row-name').click();
 await page.waitForFunction(()=>document.querySelector('.outliner-bake-warning-icon')?.getAttribute('aria-label')?.includes('Sphere'));
 assert.match(await warning.getAttribute('aria-label'),/UVs run outside/); assert(await page.getByRole('button',{name:'Bake 5 maps'}).isDisabled());
 await page.locator('[data-outliner-row="cube"] .row-name').click(); await warning.waitFor();
 await page.getByRole('button',{name:'Show Maps'}).click(); assert.equal(await warning.evaluate(n=>n.closest('.workspace-dock-page').getAttribute('aria-hidden')),'true');
 await page.getByRole('button',{name:'Show Outliner'}).click(); assert.equal(await warning.evaluate(n=>n.closest('.workspace-dock-page').getAttribute('aria-hidden')),'false');
 await warning.click(); assert.equal(await mode.inputValue(),'object-uv'); assert.equal(await warning.count(),0);
 await page.locator('.ws-panel').getByRole('switch',{name:'Use this layout for paint and baking'}).click();
 await mode.selectOption('object-bake'); await page.getByRole('button',{name:'Bake 5 maps'}).waitFor();
 assert(await page.getByRole('button',{name:'Bake 5 maps'}).isEnabled()); assert.equal(await warning.count(),0);
 await mode.selectOption('scene'); assert.equal(await warning.count(),0); assert.deepEqual(errors,[]);
 console.log('PASS: compact bake warning on Outliner row follows UV readiness and links to UV workspace.');
}finally{await browser.close();}
