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
 for(const id of ['scene','foliage','hair','landscape','spline','forcefield','object-sdf','object-lod']) {
  await mode.selectOption(id); const rail=page.locator(`[data-workspace-toolbar="${id}"] .ew-tool-rail:not(.ew-leaving)`);
  assert((await rail.locator('.ew-tool-wrap').count())>=4,`${id} tool buttons`);
  assert.equal(await rail.locator('.ew-tool-wrap button').first().evaluate(n=>getComputedStyle(n).borderRadius),'50%');
  await rail.locator('.ew-tool-wrap').first().click({button:'right'});
  const menu=page.locator('.workspace-tool-menu'); await menu.waitFor();
  assert.match(await menu.innerText(),/planned|selected workspace/i);
  await page.keyboard.press('Escape');assert.equal(await menu.count(),0);
  await rail.locator('[data-tool-more]').click(); await menu.waitFor(); assert((await menu.getByRole('menuitem').count())>=4);
  await menu.getByRole('menuitem').last().click(); assert.equal(await rail.locator('[data-context-selected]').count(),1); await page.keyboard.press('Escape');
 }
 await mode.selectOption('object-sdf');
 const sdfRail=page.locator('[data-workspace-toolbar="object-sdf"] .ew-tool-rail:not(.ew-leaving)');
 await sdfRail.locator('[data-tool-more]').click(); await page.getByRole('menuitem',{name:'Analyze Planned'}).click(); await page.keyboard.press('Escape');
 const viewport=page.locator('.viewport-3d-canvas');
 await viewport.click({button:'right',position:{x:70,y:70}}); await page.getByRole('menu',{name:'Analyze tool context'}).waitFor(); await page.keyboard.press('Escape');
 const rect=await viewport.boundingBox(); await page.mouse.move(rect.x+90,rect.y+90); await page.mouse.down({button:'right'}); await page.mouse.move(rect.x+120,rect.y+110,{steps:5}); await page.mouse.up({button:'right'});
 assert.equal(await page.locator('.workspace-tool-menu').count(),0,'right drag does not open a context menu');
 await mode.selectOption('object-uv');
 for(const label of ['3D viewport tools','UV tools']) {
  const rail=page.getByRole('toolbar',{name:label}); await rail.waitFor();
  await rail.getByRole('button',{name:'Move',exact:true}).click({button:'right',force:true});
  await page.getByRole('menu',{name:'Move tool context'}).waitFor(); await page.keyboard.press('Escape');
  await rail.locator('[data-tool-more]').click(); await page.locator('.workspace-tool-menu').waitFor(); await page.keyboard.press('Escape');
 }
 await mode.selectOption('object-paint');
 const inspector=page.locator('.workspace-inspector-dock');await inspector.getByRole('tab',{name:'Inspector'}).waitFor();
 assert.equal(await inspector.getByRole('heading',{name:'Texture paint',exact:true}).count(),0,'no second inspector heading');
 const digital=page.getByRole('toolbar',{name:'Digital surface painting'});
 await digital.getByRole('button',{name:'Paint layer channels'}).click({button:'right'});
 await page.getByRole('menu',{name:'Paint layer channels tool context'}).getByRole('menuitem',{name:/Open brush settings/}).click();
 await page.getByRole('dialog',{name:'Digital brush studio'}).waitFor();await page.getByRole('button',{name:'Close digital brush studio'}).click();
 await page.locator('.viewport-3d-canvas').click({button:'right',position:{x:70,y:70}}); await page.getByRole('menu',{name:'Paint layer channels tool context'}).waitFor(); await page.keyboard.press('Escape');
 await page.getByRole('button',{name:'More Texture Studio tools'}).click();await page.locator('.workspace-tool-menu').waitFor();await page.keyboard.press('Escape');
 if(process.env.FRONTIER_PROOF_FOLDER){fs.mkdirSync(process.env.FRONTIER_PROOF_FOLDER,{recursive:true});await page.screenshot({path:path.join(process.env.FRONTIER_PROOF_FOLDER,'texture-workspace.png'),timeout:90000});}
 await page.getByRole('button',{name:'Scene painter',exact:true}).click();
 const paint=page.getByRole('group',{name:'Paint tools'});await paint.getByRole('button',{name:'Brush',exact:true}).click({button:'right'});
 await page.getByRole('menu',{name:'Brush tool context'}).getByRole('menuitem',{name:/Open brush settings/}).click();
 await page.getByRole('dialog',{name:'Brush inspector'}).waitFor();await page.keyboard.press('Escape');
 await mode.selectOption('object-bake'); const bake=page.getByRole('toolbar',{name:'Baking tools'});
 await bake.getByRole('button',{name:'Orbit'}).click({button:'right',force:true});await page.getByRole('menu',{name:'Orbit tool context'}).waitFor();await page.keyboard.press('Escape');
 await page.getByRole('button',{name:'More Baking tools'}).click();await page.locator('.workspace-tool-menu').waitFor();await page.keyboard.press('Escape');
 assert.equal(await page.locator('.viewport-3d-canvas').getAttribute('data-retained'),'yes');
 assert.deepEqual(errors,[]);console.log('PASS: unified tool trays, right-click and more-tools menus, single texture inspector, persistent scene viewport.');
}finally{await browser.close()}
