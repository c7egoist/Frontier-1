import assert from 'node:assert/strict';
import { chromium } from 'playwright-core';
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:1000},reducedMotion:'reduce'});page.setDefaultTimeout(30000);const errors=[];page.on('pageerror',e=>errors.push(e.stack));
const trigger=page.getByRole('button',{name:'Switch level'}), menu=page.getByRole('region',{name:'Available levels'});
try {
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=atmosphere');
 assert.equal(await page.title(),'Frontier Editor 1.0');assert(await page.getByRole('button',{name:'Frontier Editor 1.0 control center notch'}).isVisible());
 const legend=page.getByLabel('Outliner status legend');for(const severity of ['ok','info','caution','warning']) assert.match(await legend.locator('.'+severity).getAttribute('title'),/Example/);
 assert.equal(new Set(await legend.locator('.row-status').evaluateAll(nodes=>nodes.map(n=>getComputedStyle(n).color))).size,4);
 const card=page.getByLabel('Planet and atmosphere card');await card.waitFor();assert(await card.locator('svg circle').count()>5);
 const top=card.getByRole('slider',{name:'Atmosphere top'});await top.fill('80000');await page.waitForFunction(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1')).Values.atmosphere.Atmosphere===80000);
 await trigger.click();assert.equal(await menu.locator('.level-item-icon').count(),6);await menu.getByRole('button',{name:'New level',exact:true}).click();await menu.getByLabel('New level name').fill('My Test Level');await menu.getByRole('button',{name:'Create level',exact:true}).click();
 await page.waitForFunction(()=>document.querySelector('.level-trigger-copy strong')?.textContent==='My Test Level');
 const id=await page.evaluate(()=>JSON.parse(localStorage.getItem('Frontier.LevelCatalogue.v1:default')).custom[0].Id);
 await trigger.click();await menu.getByRole('button',{name:'Rename My Test Level'}).click();await menu.getByLabel('Rename level').fill('Renamed World');await menu.getByRole('button',{name:'Save name'}).click();assert.match(await trigger.innerText(),/Renamed World/);
 await page.reload();assert.match(await trigger.innerText(),/Renamed World/);await trigger.click();assert.equal(await menu.locator(`[data-level-id="${id}"]`).getAttribute('aria-current'),'true');
 await menu.locator('[data-level-id=scene]').click();await page.waitForFunction(()=>document.querySelector('.level-trigger-copy strong')?.textContent==='Original scene');
 await trigger.click();await menu.locator(`[data-level-id="${id}"]`).click();await page.waitForFunction(()=>document.querySelector('.level-trigger-copy strong')?.textContent==='Renamed World');
 await trigger.click();page.once('dialog',d=>d.dismiss());await menu.getByRole('button',{name:'Delete Renamed World'}).click();assert.equal(await menu.locator(`[data-level-id="${id}"]`).count(),1);
 page.once('dialog',d=>d.accept());await menu.getByRole('button',{name:'Delete Renamed World'}).click();await page.waitForFunction(()=>document.querySelector('.level-trigger-copy strong')?.textContent==='Original scene');assert.equal(await menu.locator(`[data-level-id="${id}"]`).count(),0);
 await menu.getByRole('button',{name:'Project Browser'}).click();const dialog=page.getByRole('dialog',{name:'Project Browser'});await dialog.getByRole('button',{name:'+ New Project'}).click();await dialog.getByLabel('Project name').fill('Isolation Test');await dialog.getByRole('button',{name:'Create & Open'}).click();
 await trigger.click();assert.equal(await menu.locator(`[data-level-id="${id}"]`).count(),0);await menu.getByRole('button',{name:'New level',exact:true}).click();await menu.getByLabel('New level name').fill('Other Project Level');await menu.getByRole('button',{name:'Create level',exact:true}).click();await page.waitForFunction(()=>document.querySelector('.level-trigger-copy strong')?.textContent==='Other Project Level');
 await trigger.click();await menu.getByRole('button',{name:'Project Browser'}).click();await dialog.locator('[data-project=default]').dblclick();await trigger.click();assert.equal(await menu.getByText('Other Project Level').count(),0);
 await menu.getByRole('button',{name:'Delete Lobby 1 · Cyclorama'}).click({trial:true});page.once('dialog',d=>d.accept());await menu.getByRole('button',{name:'Delete Lobby 1 · Cyclorama'}).click();assert.equal(await menu.getByText('Lobby 1 · Cyclorama').count(),0);await menu.getByRole('button',{name:'Restore removed built-in levels'}).click();assert.equal(await menu.getByText('Lobby 1 · Cyclorama').count(),1);
 assert.deepEqual(errors,[]);console.log('PASS: atmosphere controls, editor branding, distinct status examples, level creation, rename, delete, reload, project isolation and template restore.');
} finally {await browser.close();}
