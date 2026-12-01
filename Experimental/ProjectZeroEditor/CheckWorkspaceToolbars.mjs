import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { chromium } from 'playwright-core';
const URL=process.env.FRONTIER_EDITOR_URL || 'http://127.0.0.1:8093/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE || '/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:950},reducedMotion:'reduce'});page.setDefaultTimeout(30000);
const errors=[];page.on('pageerror',e=>errors.push(e.stack));
const mode=page.getByLabel('Edit workspace');
try {
 await page.goto(URL);await page.evaluate(()=>localStorage.clear());await page.goto(URL+'?inspect=cube');await page.locator('.viewport-3d-canvas').waitFor();
 await page.locator('.viewport-3d-canvas').evaluate(n=>n.dataset.retained='yes');
 for(const id of ['scene','foliage','hair','landscape','spline','forcefield','object-lod']) {
  await mode.selectOption(id); const rail=page.locator(`[data-workspace-toolbar="${id}"] .ew-tool-rail:not(.ew-leaving)`);
  assert((await rail.locator('.ew-tool-wrap, .workspace-group-tool').count())>=4,`${id} tool buttons`);
  assert.equal(await rail.locator('.ew-tool-wrap button').first().evaluate(n=>getComputedStyle(n).borderRadius),'50%');
  await rail.locator('.ew-tool-wrap').first().click({button:'right'});
  const menu=page.locator('.workspace-tool-menu'); await menu.waitFor();
  assert.match(await menu.innerText(),/planned|selected workspace/i);
  await page.keyboard.press('Escape');assert.equal(await menu.count(),0);
  assert.equal(await rail.locator('[data-tool-more]').count(),0);
 }
 const viewport=page.locator('.viewport-3d-canvas');
 await viewport.click({button:'right',position:{x:70,y:70}}); await page.locator('.workspace-tool-menu').waitFor(); await page.keyboard.press('Escape');
 const rect=await viewport.boundingBox(); await page.mouse.move(rect.x+90,rect.y+90); await page.mouse.down({button:'right'}); await page.mouse.move(rect.x+120,rect.y+110,{steps:5}); await page.mouse.up({button:'right'});
 assert.equal(await page.locator('.workspace-tool-menu').count(),0,'right drag does not open a context menu');
 await mode.selectOption('object-uv');
 for(const label of ['3D viewport tools','UV tools']) {
  const rail=page.getByRole('toolbar',{name:label}); await rail.waitFor();
  await rail.getByRole('button',{name:'Move',exact:true}).click({button:'right',force:true});
  await page.getByRole('menu',{name:'Move tool context'}).waitFor(); await page.keyboard.press('Escape');
  assert.equal(await rail.locator('[data-tool-more]').count(),0);
 }
 await mode.selectOption('object-paint');
 await page.getByRole('button',{name:'Create texture document'}).click();
 const inspector=page.locator('.workspace-inspector-dock');await inspector.getByRole('tab',{name:'Inspector'}).waitFor();
 assert.equal(await inspector.getByRole('heading',{name:'Texture paint',exact:true}).count(),0,'no second inspector heading');
 const digital=page.getByRole('toolbar',{name:'Digital surface painting'});
 await digital.getByRole('button',{name:'Paint layer channels'}).click({button:'right'});
 await page.getByRole('dialog',{name:'Paint settings'}).waitFor();await page.getByRole('button',{name:'Close tool settings'}).click();
 await page.locator('.viewport-3d-canvas').click({button:'right',position:{x:70,y:70}}); await page.getByRole('menu',{name:'Paint layer channels tool context'}).waitFor(); await page.keyboard.press('Escape');
 assert.equal(await page.getByRole('button',{name:'More Texture Studio tools'}).count(),0);
 const families=page.getByRole('toolbar',{name:'Paint instrument families'}); assert.equal(await families.getByRole('button').count(),10);
 await families.getByRole('button',{name:'Sprays instruments'}).click();
 const catalogue=page.getByRole('dialog',{name:'Paint tool menu'}); await catalogue.waitFor(); assert.equal(await catalogue.getByRole('button',{name:/Sprays/}).getAttribute('aria-pressed'),'true');
 await catalogue.getByRole('button',{name:'Close paint tool menu'}).click();
 await families.getByRole('button',{name:'Pens instruments'}).click({button:'right'}); await page.getByRole('dialog',{name:'Instrument settings'}).waitFor(); await page.getByRole('button',{name:'Close tool settings'}).click();
 if(process.env.FRONTIER_PROOF_FOLDER){fs.mkdirSync(process.env.FRONTIER_PROOF_FOLDER,{recursive:true});await page.screenshot({path:path.join(process.env.FRONTIER_PROOF_FOLDER,'texture-workspace.png'),timeout:90000});}
 assert.equal(await page.getByRole('button',{name:'Scene painter',exact:true}).count(),0);
 await mode.selectOption('object-bake'); const bake=page.getByRole('toolbar',{name:'Baking tools'});
 await bake.getByRole('button',{name:'Orbit'}).click({button:'right',force:true});await page.getByRole('menu',{name:'Orbit tool context'}).waitFor();await page.keyboard.press('Escape');
 assert.equal(await page.getByRole('button',{name:'More Baking tools'}).count(),0);
 assert.equal(await page.locator('.viewport-3d-canvas').getAttribute('data-retained'),'yes');
 assert.deepEqual(errors,[]);console.log('PASS: unified tool trays, right-click menus, single texture inspector, persistent scene viewport.');
}finally{await browser.close()}
