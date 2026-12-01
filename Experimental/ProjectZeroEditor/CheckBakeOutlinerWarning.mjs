import assert from 'node:assert/strict';
import {chromium} from 'playwright-core';
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:1000},reducedMotion:'reduce'});page.setDefaultTimeout(30000);const errors=[];page.on('pageerror',e=>errors.push(e.stack));
const tabs=page.getByRole('tablist',{name:'Edit workspaces'});
try {
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=cube');
 await tabs.getByRole('tab',{name:'Baking',exact:true}).click();await page.getByRole('button',{name:'Show Outliner'}).click();
 const warning=page.locator('.outliner-bake-warning-icon');await warning.waitFor();assert.match(await warning.getAttribute('aria-label'),/Cube.*UV islands overlap/);assert(await page.getByRole('button',{name:'Bake 5 maps'}).isDisabled());
 await warning.click();assert.equal(await tabs.getByRole('tab',{name:'UV',exact:true}).getAttribute('aria-selected'),'true');
 await page.getByRole('button',{name:'Use for paint & bake'}).click();await page.waitForFunction(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1')).Values.cube['Unwrapped UVs']===true);
 await tabs.getByRole('tab',{name:'Baking',exact:true}).click();assert(await page.getByRole('button',{name:'Bake 5 maps'}).isEnabled());
 await page.locator('.workspace-channel-page .ao-stats button').nth(1).click();await page.getByRole('button',{name:'Show UV islands map'}).click();await page.getByRole('button',{name:'128²',exact:true}).click();await page.getByRole('button',{name:'Bake 1 map'}).click();await page.getByText(/Baked 1 map · 128²/).first().waitFor({timeout:90000});
 await page.getByRole('group',{name:'Bake view'}).getByRole('button',{name:'Map'}).click();await page.waitForFunction(()=>document.querySelector('[data-layer-studio=bake]')?.dataset.bakeMode==='map');
 await page.getByRole('group',{name:'Bake view'}).getByRole('button',{name:'Sheet'}).click();assert(await page.locator('.bake-sheet-overlay .bw-tile').isVisible());await page.locator('[data-layer-studio=bake]').waitFor({state:'detached'});await page.getByRole('group',{name:'Bake view'}).getByRole('button',{name:'Lit'}).click();await page.locator('[data-layer-studio=bake]').waitFor();await page.getByRole('button',{name:'Show Outliner'}).click();assert.equal(await warning.count(),0);assert.deepEqual(errors,[]);
 console.log('PASS: bake refusal, UV handoff, map bake and active-layer studio map preview.');
} finally {await browser.close();}
