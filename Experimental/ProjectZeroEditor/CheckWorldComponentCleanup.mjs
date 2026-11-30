import assert from 'node:assert/strict';
import {chromium} from 'playwright-core';
import {OutlinerStatus} from './OutlinerStatus.js';
assert.equal(OutlinerStatus({Panel:'sun'}).Severity,'info');assert.equal(OutlinerStatus({Panel:'atmosphere'}).Severity,'caution');
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:1000},reducedMotion:'reduce'});page.setDefaultTimeout(30000);const errors=[];page.on('pageerror',e=>errors.push(e.stack));
try {
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=cube');await page.locator('[data-panel=geometry]').waitFor();
 assert.equal(await page.locator('.layer-bar,.uv-layer-bar').count(),0);
 const inspect=page.locator('[data-panel=geometry]');
 assert.equal(await inspect.getByRole('tab',{name:'Fracture',exact:true}).count(),0);assert.equal(await inspect.getByRole('tab',{name:'LOD',exact:true}).count(),0);
 for(const name of ['Collision','Fracture','LOD']) assert.equal(await inspect.locator(`.oc-link[data-component="${name}"]`).count(),1,name);
 await inspect.locator('.oc-link[data-component="Fracture"]').click();await page.locator('.oc-entry-page[data-entry="Fracture"] [data-card="Fracture"]').waitFor();assert.equal(await page.locator('[data-card="Fracture preview"]').count(),1);
 await page.locator('.oc-back').click();await page.locator('.oc-entry[data-component="LOD"] .oc-open').click();await page.locator('.oc-entry-page[data-entry="LOD"] [data-card="LOD preview"]').waitFor();
 await page.locator('.oc-back').click();await page.locator('.oc-entry[data-component="Collision"] .oc-open').click();await page.getByRole('button',{name:'Open Collision Fit'}).waitFor();
 await page.locator('.oc-back').click();await page.getByRole('button',{name:'Remove Fracture'}).click();await page.waitForFunction(()=>!JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1')).Rows.find(r=>r.Id==='cube').Components.some(c=>c.Component==='Fracture'));
 await page.reload();await page.getByRole('tab',{name:'Components',exact:true}).click();assert.equal(await page.locator('.oc-entry[data-component="Fracture"]').count(),0);await page.getByRole('button',{name:'+ Fracture'}).click();assert.equal(await page.locator('.oc-entry[data-component="Fracture"]').count(),1);
 // Status is always present without claiming unverified checks passed.
 for(const id of ['world','sun','atmosphere','camera','cube']) {const badge=page.locator(`[data-outliner-row="${id}"] .row-status`).first();await badge.waitFor();assert(await badge.getAttribute('title'));}
 await page.getByRole('button',{name:'Filter outliner'}).click();const examples=page.getByLabel('Outliner status examples');assert.equal(await examples.locator('.row-status').count(),4);for(const n of ['ok','info','caution','warning']) assert.match(await examples.locator('.'+n).getAttribute('title'),/Example/);
 await page.getByRole('button',{name:'Layers',exact:true}).click();await page.locator('.menu-dismiss').click({position:{x:5,y:5}});
 assert((await page.locator('[data-outliner-row^="group-uv-demo"]').count())>0,'layers visible only on filter');
 await page.getByRole('button',{name:'Filter outliner'}).click();await page.getByRole('button',{name:'Clear filters'}).click();assert.equal(await page.locator('[data-outliner-row^="group-uv-demo"]').count(),0,'layer rows hidden by default');
 for(const id of ['aerial-fog','local-fog']){await page.locator(`[data-outliner-row="${id}"] .row-name`).click();const panel=page.locator(`[data-panel="${id}"]`);const stat=panel.getByRole('region',{name:'Fog summary'});await stat.waitFor();assert.match(await stat.innerText(),/Visibility/);assert(await stat.evaluate(n=>n.compareDocumentPosition(n.nextElementSibling)&Node.DOCUMENT_POSITION_FOLLOWING));}
 await page.locator('[data-outliner-row="stars"] .row-name').click();const controls=page.getByLabel('Live sky star controls');await controls.waitFor();const canvas=page.locator('.viewport-3d-canvas');
 for(const [label,value,key] of [['Brightness','1.7','brightness'],['Point Size','1.5','size'],['Limiting magnitude','4','limit'],['Celestial rotation','90','rotation']]) {await controls.getByLabel(label,{exact:true}).fill(value);await page.waitForFunction(([key,value])=>JSON.parse(document.querySelector('.viewport-3d-canvas')?.dataset.starSettings||'{}')[key]===Number(value),[key,value]);}
 assert(await canvas.getAttribute('data-star-settings'));
 // A pre-revision-5 explicit stack is migrated once, including non-Showcase geometry.
 await page.evaluate(()=>{const key='Frontier.ProjectZeroHtml.v1',s=JSON.parse(localStorage.getItem(key));s.ComponentRevision=4;s.Rows.push({Id:'test-component-migration',Name:'Other geometry',Panel:'geometry',Icon:'editor-cube',Parent:null,Components:[{Component:'Collision',Enabled:true},{Component:'Mass',Enabled:false}]});s.Values['test-component-migration']={Fracture:{Enabled:true,Seed:42}};localStorage.setItem(key,JSON.stringify(s));});
 await page.goto(url+'?inspect=test-component-migration');await page.locator('[data-panel=geometry] .oc-link[data-component="Fracture"]').waitFor();
 assert.equal(await page.locator('[data-panel=geometry] .oc-link[data-component="LOD"]').count(),1);const migrated=await page.evaluate(()=>{const s=JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1'));return {row:s.Rows.find(r=>r.Id==='test-component-migration'),values:s.Values['test-component-migration']}});assert.deepEqual(migrated.row.Components.map(c=>c.Component),['Collision','Mass','Fracture','LOD']);assert.equal(migrated.row.Components[1].Enabled,false);assert.equal(migrated.values.Fracture.Seed,42);
 assert.deepEqual(errors,[]);console.log('PASS: geometry components, saved stack migration, Outliner status and opt-in layers, fog summaries and live sky star controls.');
}finally{await browser.close();}
