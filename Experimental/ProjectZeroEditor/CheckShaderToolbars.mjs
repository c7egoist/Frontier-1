import assert from 'node:assert/strict';
import { chromium } from 'playwright-core';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE || '/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1600,height:1000},reducedMotion:'reduce'});page.setDefaultTimeout(30000);const errors=[];page.on('pageerror',e=>errors.push(e.message));
try {
 await page.goto(process.env.FRONTIER_EDITOR_URL || 'http://127.0.0.1:8093/');await page.evaluate(()=>localStorage.clear());await page.goto((process.env.FRONTIER_EDITOR_URL || 'http://127.0.0.1:8093/')+'?inspect=cube');
 await page.getByRole('tab',{name:'Material',exact:true}).first().click();
 await page.getByRole('button',{name:'Expand ShaderEditor',exact:true}).click();
 const win=page.getByRole('dialog',{name:'ShaderEditor window',exact:true});await win.waitFor();
 for(const id of ['pattern','stamp','paint']) {
  const tab=win.locator(`.shader-studio-tabs [role="tab"]`).filter({hasText: id==='paint'?'Texture paint':id==='pattern'?'Pattern':'Stamp'});await tab.click();
  const studio=win.locator(`.surface-workspace[data-surface-workspace="${id}"]`);await studio.waitFor();
  if(id==='paint') assert.equal(await studio.getByRole('button',{name:'More tools'}).count(),0);
  const tool=studio.locator('.sfw-view-actions .sfw-view-family button.sfw-tool:not(:disabled)').first(); await tool.waitFor();
  assert.equal(await tool.evaluate(n=>getComputedStyle(n).borderRadius),'50%');
  assert(await tool.getAttribute('title')); await tool.click({button:'right'});
  await page.locator('.qm-card').waitFor();await page.keyboard.press('Escape');await page.locator('.qm-card').waitFor({state:'hidden'});
 }
 assert.deepEqual(errors,[]);console.log('PASS: ShaderEditor Pattern, Stamp, and Texture paint toolbar styling and tool context menus.');
}finally{await browser.close()}
