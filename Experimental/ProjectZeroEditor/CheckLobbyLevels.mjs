import { pickLevel } from './CheckLevelPickerHelpers.mjs';
import assert from 'node:assert/strict';
import {chromium} from 'playwright-core';
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:950},reducedMotion:'reduce'});page.setDefaultTimeout(60000);const errors=[];page.on('pageerror',e=>errors.push(e.stack));
try {
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=cube');
 const choice=page.getByLabel('Switch level'), canvas=page.locator('.viewport-3d-canvas');
 await choice.click(); assert.equal(await page.locator('.level-group').first().locator('[data-level-id]').count(),4); await choice.click();
 for(const [id,title,asset,min] of [['lobby-1','Cyclorama','studio-cyclorama',10],['lobby-2','Forest Stage','l2-forest-backdrop',9],['lobby-3','Racing Garage','l3-car-lift',10]]) {
  await pickLevel(page, id);await page.waitForFunction(id=>document.querySelector('.viewport-3d-canvas')?.dataset.lobby===id,id,{timeout:90000});
  assert(Number(await canvas.getAttribute('data-lobby-surfaces'))>=min);
  await page.locator(`[data-outliner-row="${asset}"] .row-name`).click();
  const panel=page.getByLabel(/ inspector$/).filter({has:page.getByText('Scene geometry')});await panel.waitFor();
  assert.match(await panel.innerText(),/TRIANGLES/);
  assert.match(await choice.innerText(),new RegExp(title));
  if(process.env.FRONTIER_PROOF_FOLDER) await page.screenshot({path:process.env.FRONTIER_PROOF_FOLDER+'/'+id+'.png',timeout:90000});
  if(id==='lobby-1') {await panel.getByRole('tab',{name:'Geometry'}).click();await page.getByLabel('Position X').fill('3.25');await page.waitForTimeout(500);}
 }
 await pickLevel(page, 'lobby-1');await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.lobby==='lobby-1',null,{timeout:90000});
 // Existing types use their existing inspectors, rather than replacement cards.
 await page.locator('[data-outliner-row="vehicle-hero"] .row-name').click();
 await page.locator('[data-vehicle-shown="controlled"]').waitFor();
 await page.locator('[data-outliner-row="light-10"] .row-name').click();
 await page.locator('[data-reference-kind="arealight"]').first().waitFor();
 await page.locator('[data-outliner-row="camera"] .row-name').click();
 await page.locator('[data-panel="camera"]').first().waitFor();
 await page.locator('[data-outliner-row="studio-cyclorama"] .row-name').click();await page.getByLabel(/ inspector$/).getByRole('tab',{name:'Geometry'}).click();assert.equal(await page.getByLabel('Position X').inputValue(),'3.25');
 await pickLevel(page, ''); await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.lobby==='');
 assert(await page.locator('[data-outliner-row="cube"]').count());
 await pickLevel(page, 'lobby-2');await page.reload();await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.lobby==='lobby-2',null,{timeout:90000});
 assert.deepEqual(errors,[]);console.log('PASS: three native lobby scene selections, inspector, isolation, edit retention, previous scene and reload.');
 if(process.env.FRONTIER_PROOF_FOLDER)await page.screenshot({path:process.env.FRONTIER_PROOF_FOLDER+'/lobby.png',timeout:90000});
} finally {await browser.close();}
