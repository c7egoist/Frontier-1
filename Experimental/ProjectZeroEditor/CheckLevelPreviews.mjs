import assert from 'node:assert/strict';
import {chromium} from 'playwright-core';
const LevelPreviewKey=(project,id)=>`Frontier.LevelPreview.v1:${encodeURIComponent(project)}:${encodeURIComponent(id || 'scene')}`;
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:950},reducedMotion:'reduce'});page.setDefaultTimeout(60000);const errors=[];page.on('pageerror',e=>errors.push(e.stack));
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/';
const trigger=page.getByRole('button',{name:'Switch level'}), menu=page.getByRole('region',{name:'Available levels'});
try {
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=cube');
 await page.waitForFunction(()=>+document.querySelector('.viewport-3d-canvas')?.dataset.frames>0);
 await trigger.click();await menu.waitFor();
 assert.equal(await menu.locator('[data-level-id] .level-thumb img').count(),6,'built-in scenes have real preview images');
 assert.equal(await menu.locator('[data-level-id=scene] .level-image-source').textContent(),'Saved view');
 const image=await page.evaluate(key=>localStorage.getItem(key),LevelPreviewKey('default',''));assert(image?.startsWith('data:image/jpeg;base64,') && image.length>2000);
 const imagePixels=await page.evaluate(async src=>{const i=new Image();i.src=src;await i.decode();const c=document.createElement('canvas');c.width=48;c.height=27;const ctx=c.getContext('2d');ctx.drawImage(i,0,0,48,27);return new Set([...ctx.getImageData(0,0,48,27).data].filter((_,idx)=>idx%4!==3)).size},image);assert(imagePixels>20,'capture is not a blank image');
 await page.getByRole('button',{name:'Capture view'}).click();assert.match(await menu.getByRole('status').innerText(),/Preview updated/); const lastSceneImage=await page.evaluate(key=>localStorage.getItem(key),LevelPreviewKey('default','')); 
 await page.keyboard.press('Escape');await page.getByRole('tablist',{name:'Edit workspaces'}).getByRole('tab',{name:'Material',exact:true}).click();
 await page.locator('[data-layer-studio=material]').waitFor();await trigger.click();await page.getByRole('button',{name:'Capture view'}).click();assert.match(await menu.getByRole('status').innerText(),/Open the 3D scene view/);assert.equal(await page.evaluate(key=>localStorage.getItem(key),LevelPreviewKey('default','')),lastSceneImage);
 await page.keyboard.press('Escape');await page.getByRole('tablist',{name:'Edit workspaces'}).getByRole('tab',{name:'Scene',exact:true}).click();await page.waitForFunction(()=>+document.querySelector('.viewport-3d-canvas')?.dataset.frames>0);await trigger.click();
 await page.getByRole('button',{name:'New level'}).click();await page.getByLabel('New level name').fill('Screenshot test');await page.getByRole('button',{name:'Create level'}).click();
 const name=await trigger.locator('strong').innerText();assert.equal(name,'Screenshot test');await page.waitForFunction(()=>+document.querySelector('.viewport-3d-canvas')?.dataset.frames>0);
 await trigger.click();const custom=menu.locator('.level-item').filter({hasText:'Screenshot test'});await custom.waitFor();assert.equal(await custom.locator('img').count(),1);const id=await custom.getAttribute('data-level-id');assert(await page.evaluate(key=>!!localStorage.getItem(key),LevelPreviewKey('default',id)));
 await page.reload();await trigger.click();assert.equal(await menu.locator(`[data-level-id="${id}"] img`).count(),1);
 page.once('dialog',d=>d.accept());await menu.getByRole('button',{name:'Delete Screenshot test'}).click();assert.equal(await page.evaluate(key=>localStorage.getItem(key),LevelPreviewKey('default',id)),null);
 assert.deepEqual(errors,[]);console.log('PASS: scene screenshots, nonblank capture, saved custom preview, reload and deletion.');
} finally {await browser.close();}
