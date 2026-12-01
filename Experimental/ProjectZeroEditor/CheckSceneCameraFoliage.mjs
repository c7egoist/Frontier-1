import assert from 'node:assert/strict';
import { chromium } from 'playwright-core';
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:950},reducedMotion:'reduce'});page.setDefaultTimeout(60000);const errors=[];page.on('pageerror',e=>errors.push(e.stack));
const canvas=page.locator('.viewport-3d-canvas'), tabs=page.getByRole('tablist',{name:'Edit workspaces'}), trigger=page.getByRole('button',{name:'Switch level'});
const pose=async()=>JSON.parse(await canvas.getAttribute('data-camera-pose'));
const equalPose=(a,b,label)=>{for(const k of ['yaw','pitch','distance','focal']) assert(Math.abs(a[k]-b[k])<.025,`${label}: ${k} changed (${a[k]}, ${b[k]})`); for(let i=0;i<3;i++) assert(Math.abs(a.target[i]-b.target[i])<.025,`${label}: target changed`);};
try {
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=cube');await page.waitForFunction(()=>!!document.querySelector('.viewport-3d-canvas')?.dataset.cameraPose);
 // Deliberately choose a non-default view, then stop drag inertia.
 const box=await canvas.boundingBox();await page.mouse.move(box.x+box.width*.35,box.y+box.height*.4);await page.mouse.down();await page.mouse.move(box.x+box.width*.35+50,box.y+box.height*.4+18,{steps:5});await page.mouse.up();await page.mouse.click(box.x+5,box.y+5);await page.waitForTimeout(4000);
 let previous;
 for (const id of ['lobby-1','lobby-2','training-arena','scene']) {
   await trigger.click();previous=await pose();await page.locator(`[data-level-id="${id}"]`).click();
   await page.waitForFunction(id=>document.querySelector('.viewport-3d-canvas')?.dataset.lobby===(id==='scene'?'':id),id);
   await page.waitForTimeout(1000);equalPose(previous,await pose(),id);
 }
 // A newly created empty scene keeps the view as well.
 await trigger.click();previous=await pose();await page.getByRole('button',{name:'New level'}).click();await page.getByLabel('New level name').fill('Camera test');await page.getByRole('button',{name:'Create level'}).click();
 await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.lobby?.startsWith('level-'));await page.waitForTimeout(800);equalPose(previous,await pose(),'new scene');
 await trigger.click();previous=await pose();await page.locator('[data-level-id=scene]').click();await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.lobby==='');await page.waitForTimeout(800);equalPose(previous,await pose(),'return to original');
 // Old saved isolation values cannot cause unrelated scene objects to appear.
 await tabs.getByRole('tab',{name:'Foliage',exact:true}).click();
 await page.waitForFunction(()=>{const c=document.querySelector('.viewport-3d-canvas');return c?.dataset.ferns==='workspace-example-fern' && c.dataset.objects==='1' && c.dataset.vehicles==='' && c.dataset.worldExamples==='' && c.dataset.lights==='';});
 await page.getByRole('button',{name:'Filter outliner'}).click();assert(await page.getByText('Only the active foliage layer is shown').isVisible());await page.locator('.menu-dismiss').click({position:{x:5,y:5}});
 // An empty, newly selected collection does not fall back to the full scene.
 await page.getByRole('button',{name:'Add folder or layer'}).click();await page.getByRole('button',{name:'New Foliage layer'}).click();await page.getByLabel('Rename object').fill('Empty foliage');await page.getByLabel('Rename object').press('Enter');await page.getByRole('button',{name:'← Foliage layers'}).last().click();
 await page.waitForFunction(()=>{const c=document.querySelector('.viewport-3d-canvas');return c?.dataset.objects==='0' && c.dataset.ferns==='' && c.dataset.vehicles==='' && c.dataset.worldExamples==='';});
 await page.getByRole('button',{name:'Filter outliner'}).click();await page.getByRole('button',{name:'Filter by Foliage plants'}).click();await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.ferns==='workspace-example-fern');
 await tabs.getByRole('tab',{name:'Scene',exact:true}).click();await page.waitForFunction(()=>+document.querySelector('.viewport-3d-canvas')?.dataset.objects>1);
 // Switching scenes from an object workspace restores the same editor camera too.
 await page.locator('[data-outliner-row=cube]').click();const sceneBeforeStudio=await pose();
 await tabs.getByRole('tab',{name:'Material',exact:true}).click();await page.locator('[data-layer-studio=material] .sv-canvas').waitFor();
 await trigger.click();await page.locator('[data-level-id=lobby-3]').click();await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.lobby==='lobby-3');await page.waitForTimeout(800);equalPose(sceneBeforeStudio,await pose(),'switch from material workspace');
 assert.deepEqual(errors,[]);console.log('PASS: shared scene camera pose, custom scenes and foliage-only active layers.');
} finally {await browser.close();}
