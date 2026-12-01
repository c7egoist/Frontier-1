import assert from 'node:assert/strict';
import { chromium } from 'playwright-core';
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8093/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:950},reducedMotion:'reduce'});page.setDefaultTimeout(30000);
const errors=[];page.on('pageerror',e=>errors.push(e.stack));
try {
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=cube');await page.locator('.viewport-3d-canvas').waitFor();
 const mode=page.getByLabel('Edit workspace'), strip=page.getByRole('toolbar',{name:'Workspace toolbar'}), debug=page.getByLabel('Workspace debug view');
 for(const id of ['scene','foliage','hair','landscape','spline','forcefield','object-lod','object-uv','object-paint','object-bake']) {
  await mode.selectOption(id);await debug.waitFor();
  assert(await debug.evaluate(n=>!!n.closest('.workspace-tool-strip')),`${id}: debug in strip`);
  assert.equal(await page.locator('.workspace-document-heading .workspace-debug-select').count(),0);
  assert.equal(await strip.evaluate(n=>getComputedStyle(n).borderRadius),'0px');
  if(!['object-paint','object-bake'].includes(id)) {
   const button=strip.locator('.ew-tool-rail:not(.ew-leaving) .ew-tool-wrap button, .uv-view-tools > button, .uv-view-tools > span > button').first();
   const style=await button.evaluate(n=>({w:n.getBoundingClientRect().width,h:n.getBoundingClientRect().height,r:getComputedStyle(n).borderRadius}));
   assert.equal(style.w,22,`${id}: compact width`);assert.equal(style.h,22);assert.equal(style.r,'50%');
  }
 }
 await mode.selectOption('object-paint');await page.getByRole('heading',{name:'No texture document'}).waitFor();assert(await debug.isVisible());assert.equal(await strip.getByRole('toolbar',{name:'Texture paint tools'}).count(),1);
 await page.getByRole('button',{name:'Create texture document'}).click();const family=strip.getByRole('toolbar',{name:'Paint instrument families'});await family.waitFor();
 assert.equal(await family.getByRole('button').first().evaluate(n=>n.getBoundingClientRect().width),22);
 await debug.selectOption('roughness');await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.workspaceDebug==='roughness');
 await page.locator('[data-outliner-row="camera"] .row-name').click();await debug.waitFor();assert(await debug.isVisible());
 await mode.selectOption('object-bake');assert(await debug.isVisible());
 await page.setViewportSize({width:700,height:900});await mode.selectOption('object-uv');assert(await debug.isVisible());
 assert(await debug.evaluate(n=>{const r=n.getBoundingClientRect();return r.left>=0&&r.right<=innerWidth}));
 assert.deepEqual(errors,[]);console.log('PASS: flat compact workspace toolbars and debug selector across modes, draft states, unsupported selections and narrow viewport.');
} finally {await browser.close();}
