import assert from 'node:assert/strict';
import { chromium } from 'playwright-core';
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:950},reducedMotion:'reduce'});page.setDefaultTimeout(60000);
try {
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=cube');
 await page.getByRole('tablist',{name:'Edit workspaces'}).getByRole('tab',{name:'UV',exact:true}).click();
 await page.getByRole('button',{name:'Show Outliner'}).click();
 const filter=page.getByRole('button',{name:'Filter outliner'});
 assert.equal(await page.locator('.uv-layer-bar').count(),0);
 assert(await page.locator('[data-outliner-row="cube"]').count());
 await filter.click();assert.equal(await page.getByRole('button',{name:'Filter by UV Objects'}).getAttribute('aria-pressed'),'true');
 await page.getByRole('button',{name:'Filter by UV Vehicles'}).click();
 assert.equal(await page.locator('[data-outliner-row="cube"]').count(),0);
 assert(await page.locator('[data-outliner-row="vehicle"]').count());
 await page.getByRole('button',{name:'Scene Outliner →'}).click();
 assert(await page.locator('[data-outliner-row="sun"]').count());
 await page.getByRole('button',{name:'← UV layers'}).click();
 assert.equal(await page.locator('[data-outliner-row="sun"]').count(),0);
 await page.getByRole('tablist',{name:'Edit workspaces'}).getByRole('tab',{name:'Foliage',exact:true}).click();
 await filter.click();assert.equal(await page.getByRole('button',{name:'Filter by Foliage plants'}).getAttribute('aria-pressed'),'true');
 await page.locator('.menu-dismiss').click({position:{x:5,y:5}});
 assert.equal(await page.locator('[data-outliner-row="sun"]').count(),0);
 await page.getByRole('button',{name:'Scene Outliner →'}).click();assert.equal(await page.locator('[data-outliner-row="sun"]').count(),1);
 console.log('PASS: workspace layer filter switches membership and full scene remains accessible.');
} finally {await browser.close();}
