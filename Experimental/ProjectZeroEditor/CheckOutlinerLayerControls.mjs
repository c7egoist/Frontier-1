import assert from 'node:assert/strict';
import {chromium} from 'playwright-core';
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1200,height:850},reducedMotion:'reduce'});page.setDefaultTimeout(60000);const errors=[];page.on('pageerror',e=>errors.push(e.stack));
const tabs=page.getByRole('tablist',{name:'Edit workspaces'}), filter=page.getByRole('button',{name:'Filter outliner'});
try {
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=cube');
 await tabs.getByRole('tab',{name:'Foliage',exact:true}).click();
 assert.equal(await page.locator('.uv-layer-bar').count(),0,'no extra layer controls');
 assert.equal(await filter.getAttribute('aria-pressed'),'true');
 await filter.click();assert.equal(await page.getByRole('button',{name:'Filter by Foliage plants'}).getAttribute('aria-pressed'),'true');assert.equal(await page.getByRole('button',{name:'Lights',exact:true}).count(),0);await page.locator('.menu-dismiss').click({position:{x:5,y:5}});
 const search=page.getByLabel('Search outliner');await search.fill('fern');assert(await page.locator('[data-outliner-row=workspace-example-fern]').isVisible());await search.fill('no-match');assert.equal(await page.locator('[data-outliner-row=workspace-example-fern]').count(),0);await search.fill('');
 await page.getByRole('button',{name:'Switch level'}).click();await page.getByRole('button',{name:'New level'}).click();await page.getByLabel('New level name').fill('Layer filter test');await page.getByRole('button',{name:'Create level'}).click();
 await tabs.getByRole('tab',{name:'Force fields',exact:true}).click();await filter.click();assert(await page.getByText('No layers in this workspace').isVisible());assert.equal(await page.getByRole('button',{name:'Isolate workspace in viewport'}).count(),0);
 if(process.env.FRONTIER_PROOF_FOLDER)await page.screenshot({path:process.env.FRONTIER_PROOF_FOLDER+'/layer-filter-empty.png'});
 await page.getByRole('button',{name:'New Force fields layer'}).click();const name=page.getByLabel('Rename object');await name.fill('My fields');await name.press('Enter');await page.getByRole('button',{name:'← Force fields layers'}).last().click();
 await filter.click();assert.equal(await page.getByRole('button',{name:'Filter by My fields'}).getAttribute('aria-pressed'),'true');
 await page.getByRole('button',{name:'Edit active Force fields layer'}).click();await page.getByRole('dialog',{name:'Edit My fields objects'}).waitFor();await page.getByRole('button',{name:'Done',exact:true}).click();
 await filter.click();const isolate=page.getByRole('button',{name:'Isolate workspace in viewport'});assert.equal(await isolate.getAttribute('aria-pressed'),'false');await isolate.click();assert.equal(await isolate.getAttribute('aria-pressed'),'true');await isolate.click();
 if(process.env.FRONTIER_PROOF_FOLDER)await page.screenshot({path:process.env.FRONTIER_PROOF_FOLDER+'/layer-filter-active.png'});
 await page.locator('.menu-dismiss').click({position:{x:5,y:5}});await page.reload();await tabs.getByRole('tab',{name:'Force fields',exact:true}).click();await filter.click();assert.equal(await page.getByRole('button',{name:'Filter by My fields'}).getAttribute('aria-pressed'),'true');
 assert.deepEqual(errors,[]);console.log('PASS: layer-only Outliner filter, search, creation, membership editing, isolation and persistence.');
} finally {await browser.close();}
