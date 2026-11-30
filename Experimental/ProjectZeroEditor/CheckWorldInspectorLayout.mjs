import assert from 'node:assert/strict';
import { chromium } from 'playwright-core';
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1400,height:950},reducedMotion:'reduce'});page.setDefaultTimeout(35000);
const errors=[];page.on('pageerror',e=>errors.push(e.stack));
const cases=[
 ['atmosphere',['Visible','Line at civil only','Orbital view'],['.mp-duo','.sk-hero','.mp-rail']],
 ['sun',['Enabled','Real time','Day cycle','Manual direction'],null],
 ['moon',['Visible','Follow Sky','Has atmosphere'],['.mp-duo','.mp-atlas','.mp-rail','.mp-metric']],
 ['stars',['Star field','Twinkle','Bright star catalogue','Milky Way','Zodiacal light'],['.mp-duo','.st-hero','.mp-rail']],
 ['wind',['Enabled','Air shear'],['.mp-duo','.wf-hero','.mp-rail']],
 ['height-fog',['Enabled'],['.mp-duo','.fg-vis','.mp-rail']],
 ['aerial-fog',['Enabled'],null],['local-fog',['Enabled'],null],
 ['clouds',['Enabled'],['.mp-duo','.cl-hero','.mp-rail']],
 ['local-cloud',['Enabled'],['.mp-duo','.cl-hero','.mp-rail']],
 ['precipitation',['Enabled','Follow Wind','Spawn from Clouds','Ground Collision'],null],
 ['rainbow',['Enabled',"Alexander's Band"],null],
 ['god-rays',['Enabled','Cloud interaction','Fog interaction'],null],
];
try {
 await page.goto(url,{waitUntil:'domcontentloaded'});await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=atmosphere',{waitUntil:'domcontentloaded'});
 for(const parent of ['atmosphere','sun','clouds']) { const row=page.locator(`[data-outliner-row="${parent}"]`);if(await row.getAttribute('aria-expanded')==='false') await row.locator('.row-disclosure').click(); }
 for(const [id,names,reference] of cases){
  console.log('Checking',id);
  await page.locator(`[data-outliner-row="${id}"] .row-name`).click();
  const panel=page.locator(`[data-panel="${id}"]`).first();await panel.waitFor();
  const quick=panel.locator('.world-quick-presence').first();await quick.waitFor();
  assert.deepEqual(await quick.locator('button').evaluateAll(ns=>ns.map(n=>n.getAttribute('aria-label'))),names,`${id} controls preserved`);
  assert.equal(await quick.locator('.quick-icon-seat').count(),names.length);
  assert(await quick.evaluate(n=>{const style=getComputedStyle(n.querySelector('button'));return style.borderRadius==='15px' && getComputedStyle(n.querySelector('.quick-icon-seat')).borderRadius==='50%'}),`${id} compact presence style`);
  const button=quick.locator('button:not(:disabled)').first(),before=await button.getAttribute('aria-pressed');await button.click();assert.notEqual(await button.getAttribute('aria-pressed'),before,`${id} toggle works`);await button.click();
  if(reference){
    const frame=page.frameLocator('iframe[title^="Reference inspector"]').first();const root=frame.locator('.mpanel').first();await root.waitFor();
    for(const selector of reference) assert.equal(await root.locator(`:scope > ${selector}`).count(),1,`${id}: retains ${selector}`);
    const order=await root.evaluate((n,selectors)=>selectors.map(s=>[...n.children].findIndex(c=>c.matches(s))),reference);
    assert.deepEqual(order,[...order].sort((a,b)=>a-b),`${id} status → visual → info: ${order}`);
    if(id==='wind') {
      const bounds=await frame.locator('#ReferenceMount').evaluate(n=>Object.fromEntries(['.mp-duo','.wf-hero','.wf-trace','.mp-rail'].map(s=>[s,[...n.querySelectorAll(s)].filter(e=>e.parentElement.classList.contains('mpanel')).map(e=>({top:e.getBoundingClientRect().top,bottom:e.getBoundingClientRect().bottom}))])));
      assert(Math.max(...bounds['.mp-duo'].map(r=>r.bottom)) <= Math.min(bounds['.wf-hero'][0].top,bounds['.wf-trace'][0].top)+1,'both wind status rows precede visuals');
      assert(Math.max(bounds['.wf-hero'][0].bottom,bounds['.wf-trace'][0].bottom) <= Math.min(...bounds['.mp-rail'].map(r=>r.top))+1,'wind metrics follow visuals');
    }
    assert(await quick.evaluate(n=>n.compareDocumentPosition(n.closest('[data-tab-page]')?.querySelector('.reference-inspector-copy')) & Node.DOCUMENT_POSITION_PRECEDING),`${id}: reference before controls`);
  }
  if(id==='sun') assert(await quick.evaluate(n=>n.compareDocumentPosition(n.closest('[data-tab-page]').querySelector('.sun-reference-cards')) & Node.DOCUMENT_POSITION_PRECEDING));
 }
 await page.locator('[data-outliner-row="showcase"] .row-disclosure').click();await page.locator('[data-outliner-row="cube"] .row-name').click();await page.locator('[data-panel="geometry"]').first().waitFor();assert.equal(await page.locator('.world-quick-presence').count(),0,'other inspectors unchanged');
 assert.deepEqual(errors,[]);console.log('PASS: World inspector card order, preserved reference content, presence-style controls and live toggles.');
} finally {await browser.close();}
