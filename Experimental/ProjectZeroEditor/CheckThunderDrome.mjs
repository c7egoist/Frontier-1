import { pickLevel } from './CheckLevelPickerHelpers.mjs';
import assert from 'node:assert/strict';import {chromium} from 'playwright-core';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});const page=await browser.newPage({viewport:{width:1500,height:950},reducedMotion:'reduce'});page.setDefaultTimeout(90000);const errors=[];page.on('pageerror',e=>errors.push(e.stack));
try {
 await page.goto(process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/');await page.evaluate(()=>localStorage.clear());await page.reload();const choice=page.getByLabel('Switch level'),canvas=page.locator('.viewport-3d-canvas');
 await pickLevel(page, 'thunderdrome');await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.lobby==='thunderdrome');
 assert.equal(await page.locator('.workspace-document-heading strong').innerText(),'ThunderDrome Coupe');assert(await page.locator('[data-outliner-row="thunder-track"]').count());assert(await page.locator('[data-outliner-row="thunder-wall-outer"]').count());
 assert.equal(await canvas.getAttribute('data-sun-shadow-size'),'2048');
 await page.waitForFunction(()=>Number(document.querySelector('.viewport-3d-canvas')?.dataset.cameraDistance)>300);
 await page.waitForTimeout(1200);assert(Number(await canvas.getAttribute('data-camera-distance'))>300,'overview stays wide enough to show the circuit');
 if(process.env.FRONTIER_PROOF_FOLDER){await page.waitForTimeout(2000);await page.screenshot({path:process.env.FRONTIER_PROOF_FOLDER+'/thunderdrome.png',timeout:90000});}
 await page.getByRole('button',{name:'Play mode'}).click();const hud=page.getByLabel('Driving telemetry');await page.waitForFunction(()=>['ready','error'].includes(document.querySelector('[data-drive-state]')?.dataset.driveState));assert.equal(await hud.getAttribute('data-drive-state'),'ready',await hud.innerText());assert.match(await hud.innerText(),/THUNDERDROME/);
 await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.driveContacts==='4');assert.equal(await canvas.getAttribute('data-drive-visual-wheels'),'4');
 const start=(await canvas.getAttribute('data-drive-position')).split(',').map(Number);assert(Math.abs(start[0]+40)<1&&Math.abs(start[2]+45)<1);
 await page.keyboard.down('w');await page.waitForFunction(start=>{const p=document.querySelector('.viewport-3d-canvas')?.dataset.drivePosition?.split(',').map(Number);return p&&p[2]>start+3;},start[2],{timeout:30000});await page.keyboard.up('w');
 await hud.getByRole('button',{name:/Reset vehicle/}).click();await page.waitForFunction(()=>{const p=document.querySelector('.viewport-3d-canvas')?.dataset.drivePosition?.split(',').map(Number);return p&&Math.abs(p[0]+40)<1&&Math.abs(p[2]+45)<1;});
 await page.getByRole('button',{name:'Edit mode'}).click();await hud.waitFor({state:'detached'});await pickLevel(page, 'training-arena');await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.lobby==='training-arena');assert(await page.locator('[data-outliner-row="yard-hub"]').count());
 await page.getByRole('button',{name:'Play mode'}).click();await page.waitForFunction(()=>document.querySelector('[data-drive-state]')?.dataset.driveState==='ready');
 await pickLevel(page, 'thunderdrome');await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.lobby==='thunderdrome');await hud.waitFor({state:'detached'});
 await page.getByRole('button',{name:'Play mode'}).click();await page.waitForFunction(()=>document.querySelector('[data-drive-state]')?.dataset.driveState==='ready');await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.driveContacts==='4');
 const second=(await canvas.getAttribute('data-drive-position')).split(',').map(Number);assert(Math.abs(second[0]+40)<1&&Math.abs(second[2]+45)<1,'switching levels while driving builds a fresh world at the correct grid');
 assert.deepEqual(errors,[]);console.log('PASS: ThunderDrome selection, stadium, play, four contacts, wheels, reset, edit and live level switching.');
}finally{await browser.close();}
