import assert from 'node:assert/strict';
import { chromium } from 'playwright-core';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE || '/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:950},reducedMotion:'reduce'}); page.setDefaultTimeout(30000);
const errors=[];page.on('pageerror',e=>errors.push(e.stack));
try {
 const url=process.env.FRONTIER_EDITOR_URL || 'http://127.0.0.1:8093/';
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=cube');
 const mode=page.getByLabel('Edit workspace'); await mode.waitFor();
 assert(await mode.evaluate(n=>!!n.closest('.workspace-document-heading')),'workspace selector stays available with workspace controls');
 assert.equal(await page.locator('.viewport-action-row').getByLabel('Edit workspace').count(),0,'viewport header stays clear');
 for(const id of ['scene','foliage','object-uv','object-paint','object-bake']) {
   await mode.selectOption(id); const heading=page.locator(`[data-workspace-heading="${id}"]`);await heading.waitFor();
   const small=await heading.locator('small').first().boundingBox(), title=await heading.locator('strong').first().boundingBox();
   assert(small && title && small.y<title.y,`${id} category above title`);assert((await heading.locator('strong').first().innerText()).trim(),`${id} title`);
 }
 await mode.selectOption('object-paint');
 assert.equal(await page.locator('.paint-ui-switch').count(),0);assert.equal(await page.getByText('Studio UI · scene painting not connected').count(),0);
 assert.equal(await page.locator('.workspace-surface-header [data-tool-more]').count(),0);
 await page.getByRole('button',{name:'Create texture document'}).click();
 assert.equal(await page.locator('.alloy-family-tools button').count(),10);
 assert.equal(await page.locator('[data-workspace-heading=object-paint] strong').innerText(),'Cube');
 await page.setViewportSize({width:950,height:700});
 assert.equal(await page.locator('.alloy-family-tools').evaluate(n=>getComputedStyle(n).flexWrap),'wrap');
 assert.equal(await page.locator('.alloy-embed-toolbar').evaluate(n=>n.scrollWidth<=n.clientWidth+1),true);
 await mode.selectOption('object-uv');
 for(const name of ['3D viewport tools','UV tools']) assert.equal(await page.getByRole('toolbar',{name}).evaluate(n=>getComputedStyle(n).flexWrap),'wrap');
 assert.deepEqual(errors,[]);console.log('PASS: document headings, compact workspace selector, no paint switch row or More tools, wrapping paint and UV tools.');
} finally { await browser.close(); }
