import { pickLevel } from './CheckLevelPickerHelpers.mjs';
import assert from 'node:assert/strict';
import {chromium} from 'playwright-core';
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8092/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1400,height:900},reducedMotion:'reduce'});page.setDefaultTimeout(90000);const errors=[];page.on('pageerror',e=>errors.push(e.stack));
try{
 await page.goto(url);await page.evaluate(()=>localStorage.clear());await page.reload();await pickLevel(page, 'training-arena');await page.getByRole('button',{name:'Play mode'}).click();
 await page.waitForFunction(()=>document.querySelector('[data-drive-state]')?.dataset.driveState==='ready');
 const canvas=page.locator('.viewport-3d-canvas'),hud=page.getByLabel('Driving telemetry');await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.driveCameraMode==='chase');
 const rect=await canvas.boundingBox(),x=rect.x+rect.width*.7,y=rect.y+rect.height*.35;
 const yaw=Number(await canvas.getAttribute('data-drive-camera-yaw'));
 await page.mouse.move(x,y);await page.mouse.down();await page.mouse.move(x+220,y+120,{steps:8});await page.mouse.up();
 await page.waitForFunction(prev=>Math.abs(Number(document.querySelector('.viewport-3d-canvas')?.dataset.driveCameraYaw)-prev)>.5,yaw);
 assert(Number(await canvas.getAttribute('data-drive-camera-pitch'))>.7,'chase orbit can change pitch');
 await hud.getByRole('button',{name:/Free camera/}).click();await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.driveCameraMode==='free');
 const before=(await canvas.getAttribute('data-drive-camera-position')).split(',').map(Number),car=await canvas.getAttribute('data-drive-position');
 await page.keyboard.down('w');
 await page.waitForFunction(before=>{const p=document.querySelector('.viewport-3d-canvas').dataset.driveCameraPosition?.split(',').map(Number);return p&&Math.hypot(...p.map((v,i)=>v-before[i]))>.5;},before,{timeout:15000});await page.keyboard.up('w');
 const after=(await canvas.getAttribute('data-drive-camera-position')).split(',').map(Number);assert(Math.hypot(...after.map((v,i)=>v-before[i]))>.5,'W moves free camera');
 const carAfter=(await canvas.getAttribute('data-drive-position')).split(',').map(Number),carBefore=car.split(',').map(Number);assert(Math.hypot(...carAfter.map((v,i)=>v-carBefore[i]))<.5,'freecam input does not drive car');
 const pitch=Number(await canvas.getAttribute('data-drive-camera-pitch'));await page.mouse.move(x,y);await page.mouse.down();await page.mouse.move(x-250,y-150,{steps:8});await page.mouse.up();
 await page.waitForFunction(prev=>Math.abs(Number(document.querySelector('.viewport-3d-canvas').dataset.driveCameraPitch)-prev)>.3,pitch);
 await page.keyboard.press('F8');await page.waitForFunction(()=>document.querySelector('.viewport-3d-canvas')?.dataset.driveCameraMode==='chase');
 await page.getByRole('button',{name:'Pause mode'}).click();const pausedYaw=Number(await canvas.getAttribute('data-drive-camera-yaw'));await page.mouse.move(x,y);await page.mouse.down();await page.mouse.move(x+180,y,{steps:8});await page.mouse.up();await page.waitForFunction(prev=>Math.abs(Number(document.querySelector('.viewport-3d-canvas').dataset.driveCameraYaw)-prev)>.3,pausedYaw);
 assert.deepEqual(errors,[]);console.log('PASS: orbit, free look and flight, keyboard isolation, F8 and paused camera.');
}finally{await browser.close();}
