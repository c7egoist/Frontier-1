import assert from 'node:assert/strict';
import { chromium } from 'playwright-core';
import { CelestialReferenceValues, CelestialReferenceChanges } from './CelestialReferenceBindings.js';
assert.deepEqual(CelestialReferenceChanges('wind',{ReferenceInspector:{Properties:{speed:9}}},{speed:9}),{Speed:9},'legacy reference edits migrate without loss');
assert.equal(CelestialReferenceValues('moon',{'moon1:Phase':.3},1).phase,.3);
assert.deepEqual(CelestialReferenceChanges('moon',{'moon1:Phase':.3},{phase:.6},1),{'moon1:Phase':.6});
assert.deepEqual(CelestialReferenceChanges('moon',{'moon1:Phase':.3,'moon1:Follow Sky':true},{phase:.6},1),{});
const url=process.env.FRONTIER_EDITOR_URL||'http://127.0.0.1:8093/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE||'/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1300,height:900},reducedMotion:'reduce'});page.setDefaultTimeout(30000);
const errors=[];page.on('pageerror',e=>errors.push(e.stack));
const record=()=>page.evaluate(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1')));
async function open(id){await page.goto(url+'?inspect='+id); const frame=page.frameLocator('iframe[title^="Reference inspector"]'); await frame.locator('.mpanel').first().waitFor(); return frame;}
async function drag(node, dx=35, dy=5){await node.scrollIntoViewIfNeeded();const b=await node.boundingBox(); await page.mouse.move(b.x+b.width*.4,b.y+b.height*.5);await page.mouse.down();await page.mouse.move(b.x+b.width*.4+dx,b.y+b.height*.5+dy,{steps:3});await page.mouse.up();}
try{
 await page.goto(url);await page.evaluate(()=>localStorage.clear());
 let f=await open('moon');
 for(const css of ['.mp-rail','.mp-duo','.mp-metric','.mp-atlas','.mp-track2']) assert.equal(await f.locator(css).count(),1,`moon ${css}`);
 assert.equal(await f.locator('.mp-hero').count(),0);
 assert.equal(await page.locator('[data-card="Lunar phase"]').count(),1);assert.equal(await page.getByRole('region',{name:'Moon position card'}).count(),1);
 await drag(f.locator('.mp-atlas canvas'),40,0); await page.waitForFunction(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1'))?.Values?.moon?.['moon0:Phase']!==undefined);
 await page.waitForTimeout(800); const phase=(await record()).Values.moon['moon0:Phase']; assert.notEqual(phase,.62);
 assert.equal(await f.locator('.mp-track2 canvas').first().evaluate(n=>getComputedStyle(n).pointerEvents),'none');
 await page.getByLabel('Active moon instance').selectOption('1'); await f.locator('#ReferenceMount[data-reference-slot="1"]').waitFor(); await f.locator('.mp-atlas canvas').waitFor(); await drag(f.locator('.mp-atlas canvas'),-35,0);
 await page.waitForFunction(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1'))?.Values?.moon?.['moon1:Phase']!==undefined);
 assert.equal((await record()).Values.moon['moon0:Phase'],phase,'moon slot isolation');
 f=await open('stars'); for(const css of ['.st-hero','.mp-rail','.mp-duo']) assert.equal(await f.locator(css).count(),1,`stars ${css}`);
 assert.equal(await page.locator('[data-card="Star field"]').count(),0);
 await page.getByLabel('Limiting magnitude',{exact:true}).first().fill('4');
 await page.waitForFunction(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1'))?.Values?.stars?.['Limiting magnitude'] === 4);
 await drag(f.locator('.st-hero canvas')); await page.waitForFunction(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1'))?.Values?.stars?.['Celestial rotation']!==undefined);
 f=await open('height-fog'); for(const css of ['.mp-rail','.mp-duo','.fg-vis']) assert.equal(await f.locator(css).count(),1,`fog ${css}`);
 assert.equal(await page.locator('[data-card="Fog layer"]').count(),0);
 await page.getByLabel('Density value',{exact:true}).fill('0.05');
 await page.getByLabel('Falloff Height value',{exact:true}).fill('30');
 await page.waitForFunction(()=>{const v=JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1'))?.Values?.['height-fog']; return v?.Density === 0.05 && v?.['Falloff Height'] === 30;});
 await drag(f.locator('.fg-vis canvas')); await page.waitForFunction(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1'))?.Values?.['height-fog']?.Density !== undefined);
 f=await open('wind'); for(const css of ['.wf-hero','.mp-rail','.mp-duo']) assert.equal(await f.locator('.sheet').first().locator(css).count(),1,`wind ${css}`); assert.equal(await f.locator('.wf-trace').count(),1);
 assert.equal(await f.locator('.sheet').first().locator('.mp-rail').evaluate(n=>getComputedStyle(n).gridTemplateColumns.split(' ').length),4,'reference wind metrics retain four columns');
 await drag(f.locator('.wf-hero canvas')); await page.waitForFunction(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1'))?.Values?.wind?.Speed !== undefined);
 f=await open('atmosphere'); for(const css of ['.sk-hero','.mp-rail','.mp-duo']) assert.equal(await f.locator(css).count(),1,`atmosphere ${css}`);
 assert.equal(await page.getByRole('region',{name:'Planet and atmosphere card'}).count(),1); assert.equal(await page.locator('[data-card="Atmosphere overview"]').count(),0); assert.equal(await page.getByRole('region',{name:'Atmosphere sky summary card'}).count(),0);
 await drag(f.locator('.sk-hero canvas')); await page.waitForFunction(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1'))?.Values?.atmosphere?.Rayleigh!==undefined);
 assert.deepEqual(errors,[]);console.log('PASS: remaining reference cards, live shared controls, independent moon slots, existing cards and labeled reference models.');
}finally{await browser.close();}
