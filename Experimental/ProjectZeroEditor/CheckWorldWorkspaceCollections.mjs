import assert from 'node:assert/strict';
import {chromium} from 'playwright-core';
import {SeedWorldWorkspaceExamples} from './WorldWorkspaceExamples.js';
const old=[{Id:'showcase'},{Id:'cube'},{Id:'wind'}];
const seeded=SeedWorldWorkspaceExamples(old,0);
assert.equal(seeded.find(r=>r.Id==='group-forcefield-example').WorkspaceMembers[0],'wind');
assert.equal(SeedWorldWorkspaceExamples(old,1),old);
assert.deepEqual(SeedWorldWorkspaceExamples([{Id:'camera'}],0),[{Id:'camera'}]);
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE || '/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:1000},reducedMotion:'reduce'});page.setDefaultTimeout(60000);const errors=[];page.on('pageerror',e=>errors.push(e.stack));
try {
 const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/'; await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=cube');
 const tabs=page.getByRole('tablist',{name:'Edit workspaces'}), canvas=page.locator('.viewport-3d-canvas');await canvas.waitFor();
 await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.worldExamples?.includes('workspace-example-heightfield'));
 assert.match(await canvas.getAttribute('data-ferns'),/workspace-example-fern/);
 const box=await canvas.boundingBox();await page.mouse.move(box.x+box.width*.35,box.y+box.height*.4);await page.mouse.down();await page.mouse.move(box.x+box.width*.35+75,box.y+box.height*.4+25,{steps:8});await page.mouse.up();
 await page.mouse.click(box.x+8,box.y+8); await page.evaluate(()=>window.originalSceneCanvas=document.querySelector('.viewport-3d-canvas'));
 for (const [tab,label,object] of [['Foliage','Foliage','workspace-example-fern'],['Landscape','Landscape','workspace-example-heightfield'],['Spline','Spline','workspace-example-spline'],['Force fields','Force fields','wind']]) {
   await tabs.getByRole('tab',{name:tab,exact:true}).click();
   await page.getByRole('button',{name:'Filter outliner'}).waitFor();
   assert(await page.locator(`[data-outliner-row="${object}"]`).isVisible());
   assert(await page.evaluate(()=>window.originalSceneCanvas===document.querySelector('.viewport-3d-canvas')),`${tab} replaced the scene camera`);
   await page.getByRole('button',{name:'Filter outliner'}).click();
   if(tab!=='Foliage') await page.getByRole('button',{name:'Isolate workspace in viewport'}).click();
   else assert(await page.getByText('Only the active foliage layer is shown').isVisible());
   await page.locator('.menu-dismiss').click({position:{x:5,y:5}});
   await page.waitForFunction(([field,id])=>document.querySelector('.viewport-3d-canvas')?.dataset[field]?.split(' ').includes(id), [tab==='Foliage'?'ferns':tab==='Force fields'?'windFields':'worldExamples',object]);
   if(tab==='Foliage') assert.equal(await canvas.getAttribute('data-world-examples'),'');
   if(tab==='Force fields') {assert.equal(await canvas.getAttribute('data-ferns'),'');assert.equal(await canvas.getAttribute('data-world-examples'),'');}
   if(tab!=='Foliage') { await page.getByRole('button',{name:'Filter outliner'}).click();await page.getByRole('button',{name:'Isolate workspace in viewport'}).click();await page.locator('.menu-dismiss').click({position:{x:5,y:5}}); }
 }
 // A second collection can be created and switched, populated by references, and persisted.
 await tabs.getByRole('tab',{name:'Foliage',exact:true}).click();await page.getByRole('button',{name:'Add folder or layer'}).click();await page.getByRole('button',{name:'New Foliage layer'}).click();
 const rename=page.getByLabel('Rename object');await rename.fill('Second plants');await rename.press('Enter');
 await page.getByRole('button',{name:'← Foliage layers'}).last().click();
 await page.getByRole('button',{name:'Filter outliner'}).click();assert.equal(await page.getByRole('button',{name:'Filter by Second plants'}).getAttribute('aria-pressed'),'true');
 await page.getByRole('button',{name:'Edit active Foliage layer'}).click();await page.getByLabel('Include Fern in Second plants').check();await page.getByRole('button',{name:'Done',exact:true}).click();
 assert(await page.locator('[data-outliner-row="workspace-example-fern"]').isVisible());
 await page.getByRole('button',{name:'Filter outliner'}).click();await page.getByRole('button',{name:'Filter by Foliage plants'}).click();await page.getByRole('button',{name:'Filter outliner'}).click();await page.getByRole('button',{name:'Filter by Second plants'}).click();
 await page.reload();await tabs.getByRole('tab',{name:'Foliage',exact:true}).click();await page.getByRole('button',{name:'Filter outliner'}).click();assert.equal(await page.getByRole('button',{name:'Filter by Second plants'}).getAttribute('aria-pressed'),'true');await page.locator('.menu-dismiss').click({position:{x:5,y:5}});assert(await page.locator('[data-outliner-row="workspace-example-fern"]').isVisible());
 // Object studio uses the current angle too and restoring Scene retains it.
 await page.getByRole('button',{name:'Scene Outliner →'}).click();await page.locator('[data-outliner-row=cube]').click();
 const sceneAngle=(await canvas.getAttribute('data-camera-angle')).split(',').map(Number);
 await tabs.getByRole('tab',{name:'Material',exact:true}).click();const studio=page.locator('[data-layer-studio=material] .sv-canvas');await studio.waitFor();await page.waitForFunction(()=>!!document.querySelector('[data-layer-studio=material] .sv-canvas')?.dataset.cameraAngle);
 const studioAngle=(await studio.getAttribute('data-camera-angle')).split(',').map(Number);assert(Math.abs(sceneAngle[0]-studioAngle[0])<.03 && Math.abs(sceneAngle[1]-studioAngle[1])<.03,'studio changed camera angle');
 await tabs.getByRole('tab',{name:'Scene',exact:true}).click();await canvas.waitFor();await page.waitForFunction(()=>!!document.querySelector('.viewport-3d-canvas')?.dataset.cameraAngle);const restored=(await canvas.getAttribute('data-camera-angle')).split(',').map(Number);assert(Math.abs(sceneAngle[0]-restored[0])<.03 && Math.abs(sceneAngle[1]-restored[1])<.03,'scene changed camera angle');
 await tabs.getByRole('tab',{name:'Force fields',exact:true}).click();
 // Future field types can be added to the chosen Force fields collection.
 await page.getByRole('toolbar',{name:'Force fields tools'}).getByRole('button',{name:'Create',exact:true}).click();
 await page.waitForFunction(()=>[...document.querySelectorAll('[data-outliner-row]')].some(row=>row.dataset.outlinerRow.startsWith('forcefield-')));
 await page.getByRole('button',{name:'Filter outliner'}).click();await page.getByRole('button',{name:'Isolate workspace in viewport'}).click();await page.locator('.menu-dismiss').click({position:{x:5,y:5}});
 await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.forcefields?.startsWith('forcefield-'));
 await page.getByRole('button',{name:'Filter outliner'}).click();await page.getByRole('button',{name:'Isolate workspace in viewport'}).click();await page.locator('.menu-dismiss').click({position:{x:5,y:5}});
 assert.deepEqual(errors,[]);console.log('PASS: world collections, isolation, example objects, persistence and camera angle continuity.');
} finally {await browser.close();}
