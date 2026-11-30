import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { chromium } from 'playwright-core';
const URL=process.env.FRONTIER_EDITOR_URL || 'http://127.0.0.1:8093/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE || '/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:950},reducedMotion:'reduce'}); page.setDefaultTimeout(30000);
const errors=[]; page.on('pageerror',e=>errors.push(e.stack));
const mode=page.getByLabel('Edit workspace'), canvas=page.locator('.viewport-3d-canvas');
const stack=page.getByRole('complementary',{name:'Layer stack'});
try {
 await page.goto(URL); await page.evaluate(()=>localStorage.clear()); await page.goto(URL+'?inspect=cube');
 await canvas.waitFor(); await canvas.evaluate(n=>n.dataset.sameCanvas='yes');
 await mode.selectOption('object-paint');
 await page.getByRole('button',{name:'Create texture document'}).click();
 await page.locator('[data-workspace-heading=object-paint]').waitFor();
 assert.equal(await canvas.getAttribute('data-same-canvas'),'yes');
 await page.getByRole('button',{name:'Show LayerStack'}).click();
 await stack.waitFor(); await page.getByText('Studio layer draft only',{exact:false}).waitFor();
 const box=await stack.boundingBox(); assert(box.x >= 0 && box.x < 100, 'studio layer stack is in visible left dock');
 const toolbar=page.getByRole('toolbar',{name:'Digital surface painting'});
 for (const label of ['Paint layer channels','Erase layer channels','Fill layer channels']) {
   const button=toolbar.getByRole('button',{name:label}); assert(await button.getAttribute('title')); assert.equal(await button.evaluate(n=>getComputedStyle(n).borderRadius),'50%');
 }
 await toolbar.getByRole('button',{name:'Paint layer channels'}).click({button:'right'});
 await page.getByRole('dialog',{name:'Paint settings'}).waitFor();
 await page.getByRole('button',{name:'Close tool settings'}).click();
 await stack.getByRole('button',{name:'Add layer folder'}).click();
 await page.getByLabel('Layer name',{exact:true}).fill('Custom studio folder');
 await page.getByLabel('Layer name',{exact:true}).blur();
 await stack.getByRole('button',{name:'Select Custom studio folder'}).waitFor();
 await page.waitForFunction(()=>Object.keys(localStorage).some(k=>k.includes('TextureStudioDraft') && !k.endsWith(':authoring') && localStorage.getItem(k).includes('Custom studio folder')));
 if(process.env.FRONTIER_PROOF_FOLDER) { fs.mkdirSync(process.env.FRONTIER_PROOF_FOLDER,{recursive:true}); await page.screenshot({path:path.join(process.env.FRONTIER_PROOF_FOLDER,'texture-studio-in-project-zero.png'),timeout:90000}); }
 const downloadEvent=page.waitForEvent('download');
 await page.getByRole('button',{name:'Save studio draft'}).click();
 const file=JSON.parse(fs.readFileSync(await (await downloadEvent).path(),'utf8'));
 assert(file.layers.some(l=>l.name==='Custom studio folder'));
 await stack.getByRole('button',{name:'Delete layer'}).click();
 assert.equal(await stack.getByRole('button',{name:'Select Custom studio folder'}).count(),0);
 await page.getByLabel('Open texture layer JSON').setInputFiles({name:'studio.texture.json',mimeType:'application/json',buffer:Buffer.from(JSON.stringify(file))});
 await stack.getByRole('button',{name:'Select Custom studio folder'}).waitFor();
 const key=await page.evaluate(()=>Object.keys(localStorage).find(k=>k.includes('TextureStudioDraft')&&!k.endsWith(':authoring')));
 const saved=JSON.parse(await page.evaluate(k=>localStorage.getItem(k),key)); assert(saved.layers.some(l=>l.name==='Custom studio folder'));
 await page.getByRole('button',{name:'Show Outliner'}).click();
 await page.locator('[data-outliner-row="sphere"] .row-name').click();
 await page.getByRole('button',{name:'Create texture document'}).click();
 await page.getByRole('button',{name:'Show LayerStack'}).click();
 assert.equal(await stack.getByRole('button',{name:'Select Custom studio folder'}).count(),0,'drafts are independent per object');
 await page.getByRole('button',{name:'Show Outliner'}).click(); await page.locator('[data-outliner-row="cube"] .row-name').click();
 await page.getByRole('button',{name:'Show LayerStack'}).click(); await stack.getByRole('button',{name:'Select Custom studio folder'}).waitFor();
 await page.reload(); await mode.selectOption('object-paint'); await page.getByRole('button',{name:'Show LayerStack'}).click();
 await stack.getByRole('button',{name:'Select Custom studio folder'}).waitFor();
 assert.equal(await page.getByRole('button',{name:'Scene painter',exact:true}).count(),0);
 await page.getByRole('button',{name:'Paint layer channels'}).waitFor();
 assert.deepEqual(errors,[]);
 console.log('PASS: actual Texture Studio layer and inspector UI in editor docks, brush menu, per-object draft persistence, shared scene viewport.');
} finally {await browser.close()}
