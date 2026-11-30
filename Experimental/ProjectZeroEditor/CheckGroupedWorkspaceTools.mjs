import assert from 'node:assert/strict';
import {chromium} from 'playwright-core';
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8093/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1200,height:900},reducedMotion:'reduce'}); page.setDefaultTimeout(45000);
const errors=[]; page.on('pageerror',e=>errors.push(e.stack));
try {
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=cube');
 const mode=page.getByLabel('Edit workspace');
 // Scene transform choices use the same menu via arrow and right click.
 const scene=page.getByRole('toolbar',{name:'Scene tools'});
 await scene.getByRole('button',{name:'Choose Transform tool'}).click();
 let menu=page.getByRole('menu',{name:'Transform tools'}); await menu.waitFor();
 assert.deepEqual(await menu.getByRole('menuitem').allTextContents(),['MovePlanned · chosen','RotatePlanned','ScalePlanned']);
 await menu.getByRole('menuitem',{name:'Rotate Planned'}).click();
 assert.equal(await scene.getByRole('button',{name:'Rotate',exact:true}).getAttribute('aria-disabled'),'true');
 await scene.getByRole('button',{name:'Rotate',exact:true}).click({button:'right',force:true}); await menu.waitFor(); await page.keyboard.press('Escape');
 // Ordinary tools in every workspace expose the menu directly, never a placeholder.
 for(const id of ['foliage','hair','landscape','spline','forcefield','object-lod']) {
  await mode.selectOption(id); const rail=page.locator(`[data-workspace-toolbar="${id}"] .ew-tool-rail:not(.ew-leaving)`);
  await rail.locator('.ew-tool-wrap').first().click({button:'right'});
  const context=page.locator('.workspace-tool-menu'); await context.waitFor();
  assert((await context.getByRole('menuitem').count())>=4,id);
  assert(!/tool settings will be available|scene operation is not connected/i.test(await context.innerText()));
  await page.keyboard.press('Escape');
 }
 await mode.selectOption('object-uv');
 for(const name of ['3D viewport tools','UV tools']) {
  const rail=page.getByRole('toolbar',{name});
  await rail.getByRole('button',{name:'Choose Select tool'}).click();
  menu=page.getByRole('menu',{name:'Select tools'}); await menu.waitFor();
  for(const item of ['Face selection','Island selection','Circle select','Random selection']) assert(await menu.getByRole('menuitem',{name:new RegExp(item)}).count());
  await menu.getByRole('menuitem',{name:/Select loop/}).click();
  await menu.getByRole('menuitem',{name:/Edge loop/}).waitFor();
  await menu.getByRole('menuitem',{name:/Ring loop/}).click();
  const active=rail.getByRole('button',{name:'Ring loop',exact:true}); assert.equal(await active.getAttribute('aria-disabled'),'true');
  await active.click({button:'right',force:true}); await menu.waitFor();
  await menu.getByRole('menuitem',{name:/Face selection/}).click();
  assert.equal(await rail.getByRole('button',{name:'Face selection'}).getAttribute('aria-disabled'),'true');
  await rail.getByRole('button',{name:'Choose Projection tool'}).click();
  menu=page.getByRole('menu',{name:'Projection tools'}); await menu.getByRole('menuitem',{name:/Box projection/}).click();
  await rail.getByRole('button',{name:'Box projection'}).click({button:'right',force:true}); await menu.waitFor(); await page.keyboard.press('Escape');
  await rail.getByRole('button',{name:'Move',exact:true}).click({button:'right',force:true});
  const context=page.getByRole('menu',{name:'Move tool context'}); await context.waitFor();
  assert(await context.getByRole('menuitem',{name:/Face selection variants/}).count()); await page.keyboard.press('Escape');
 }
 await mode.selectOption('object-paint'); await page.getByRole('button',{name:'Create texture document'}).click();
 await page.getByRole('button',{name:'Paint layer channels'}).click({button:'right'});
 await page.getByRole('dialog',{name:'Paint settings'}).waitFor(); await page.getByRole('button',{name:'Close tool settings'}).click();
 await mode.selectOption('object-bake'); await page.getByRole('toolbar',{name:'Baking tools'}).getByRole('button',{name:'Orbit'}).click({button:'right',force:true});
 const bake=page.getByRole('menu',{name:'Orbit tool context'});await bake.waitFor();assert.equal(await bake.getByRole('menuitem').count(),3);await page.keyboard.press('Escape');
 assert.deepEqual(errors,[]);console.log('PASS: grouped menus and right-click variants, direct workspace context lists, planned state, and preserved paint settings.');
} finally {await browser.close();}
