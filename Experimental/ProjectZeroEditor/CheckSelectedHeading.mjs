import assert from 'node:assert/strict';
import { chromium } from 'playwright-core';
import { pickLevel } from './CheckLevelPickerHelpers.mjs';
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1500,height:950},reducedMotion:'reduce'});page.setDefaultTimeout(60000);
const errors=[];page.on('pageerror',e=>errors.push(e.stack));
const title=page.locator('.workspace-document-heading > div:first-child > strong');
async function isTitle(name){await page.waitForFunction(name=>document.querySelector('.workspace-document-heading > div:first-child > strong')?.textContent===name,name);assert.equal(await title.getAttribute('title'),name);}
try {
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.goto(url+'?inspect=cube');
 await isTitle('Cube');
 await page.locator('[data-outliner-row="sphere"] .row-name').click();await isTitle('Sphere');
 await page.locator('[data-outliner-row="sphere"]').press('F2');await page.getByLabel('Rename object').fill('My sphere');await page.getByLabel('Rename object').press('Enter');await isTitle('My sphere');
 const workspace=page.getByLabel('Edit workspace');await workspace.selectOption('object-paint');await isTitle('My sphere');
 await page.getByRole('button',{name:'Create texture document'}).click();await page.getByRole('button',{name:'Paint layer channels'}).waitFor();await isTitle('My sphere');
 await workspace.selectOption('scene');await pickLevel(page,'lobby-1');await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.lobby==='lobby-1');
 assert.match(await page.getByRole('button',{name:'Switch level'}).innerText(),/Cyclorama/);
 await page.locator('[data-outliner-row="studio-cyclorama"] .row-name').click();
 const name=await page.locator('[data-outliner-row="studio-cyclorama"] .row-name').innerText();await isTitle(name);
 await page.waitForFunction(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1')||'{}').Selected==='studio-cyclorama');
 await page.goto(url);await isTitle(name);
 assert.deepEqual(errors,[]);console.log('PASS: workspace title follows selection, renames, paint workspace, level switching and reload.');
}finally{await browser.close();}
