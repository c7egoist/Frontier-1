// Rebuild bundled level-preview photographs from the actual browser viewport.
import {chromium} from 'playwright-core';
import {mkdir} from 'node:fs/promises';
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:950},reducedMotion:'reduce',deviceScaleFactor:1}); page.setDefaultTimeout(90000);
try {
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=cube');
 await mkdir(new URL('./LevelPreviews/',import.meta.url),{recursive:true});
 for (const id of ['scene','lobby-1','lobby-2','lobby-3','training-arena','thunderdrome']) {
   if(id!=='scene') {await page.getByRole('button',{name:'Switch level'}).click();await page.locator(`[data-level-id="${id}"]`).click();}
   await page.waitForFunction(expected=>document.querySelector('.viewport-3d-canvas')?.dataset.lobby===expected,id==='scene'?'':id);
   await page.locator('[data-outliner-row=camera]').click();
   const canvas=page.locator('.viewport-3d-canvas'); const box=await canvas.boundingBox();
   if (id.startsWith('lobby-')) { await page.mouse.move(box.x+box.width/2,box.y+box.height/2); await page.mouse.wheel(0,300); }
   await page.waitForTimeout(3500);
   await page.locator('.viewport-3d-canvas').screenshot({path:new URL(`./LevelPreviews/${id}.jpg`,import.meta.url).pathname,type:'jpeg',quality:75});
   console.log('Captured',id);
 }
} finally {await browser.close()}
