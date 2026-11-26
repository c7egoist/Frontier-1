import assert from 'node:assert/strict';
import { chromium } from 'playwright-core';
const URL=process.env.FRONTIER_EDITOR_URL || 'http://127.0.0.1:8093/';
const browser=await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE || '/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const page=await browser.newPage({viewport:{width:1100,height:900},reducedMotion:'reduce'}); page.setDefaultTimeout(30000);
const errors=[]; page.on('pageerror',e=>errors.push(e.stack));
try {
 await page.goto(URL); await page.evaluate(()=>localStorage.clear()); await page.goto(URL+'?inspect=cube');
 const mode=page.getByLabel('Edit workspace'); await mode.selectOption('object-uv');
 const uv=page.getByRole('toolbar',{name:'UV tools'}); await uv.waitFor();
 for(const name of ['Select','Box select','Lasso','Move','Rotate','Scale','Unwrap','Pack','Mark seam','Pin','Stitch','Mirror','Relax','Align']) assert(await uv.getByRole('button',{name,exact:true}).isDisabled());
 await uv.getByRole('button',{name:'More UV tools'}).click();
 const menu=page.locator('.workspace-tool-menu');
 for(const name of ['Circle select','Split islands','Seam brush','Vertex selection','Face selection','Smart UV project','Box projection','Stack islands','Equalize texel density']) assert(await menu.getByRole('menuitem',{name:new RegExp('^'+name+' Planned$')}).count(),name);
 await page.keyboard.press('Escape');
 await page.getByRole('toolbar',{name:'3D viewport tools'}).getByRole('button',{name:'More 3D viewport tools'}).click();
 assert(await menu.getByRole('menuitem',{name:'Seam brush Planned'}).count()); await page.keyboard.press('Escape');
 for(const width of [1100,950]) {
   await page.setViewportSize({width,height:900});
   for(const selector of ['.ew-tool-rail:not(.ew-leaving)', '.uv-view-tools']) {
     for(const node of await page.locator(selector).all()) {
       const data=await node.evaluate(n=>({overflow:getComputedStyle(n).overflowX,sw:n.scrollWidth,cw:n.clientWidth}));
       assert(!['auto','scroll'].includes(data.overflow),`${selector} should not scroll: ${JSON.stringify(data)}`);
       assert(data.sw <= data.cw+1,`${selector} must not clip tools: ${JSON.stringify(data)}`);
     }
   }
 }
 await page.getByRole('button',{name:'Split viewport'}).click(); assert.equal(await page.getByRole('region',{name:'UV layout workspace'}).count(),0);
 await mode.selectOption('scene'); await mode.selectOption('object-uv'); await page.getByRole('region',{name:'UV layout workspace'}).waitFor();
 await page.goto(URL+'?inspect=sun');
 const extra=page.getByRole('region',{name:'Additional Sun cards'}); await extra.waitFor();
 assert.equal(await page.getByText('Sun now',{exact:true}).count(),1); assert.equal(await page.getByText('Sun direction',{exact:true}).count(),1);
 for(const name of ['Sunrise','Sunset','Daylight','Noon alt.','Phase','Air mass']) assert.equal(await extra.getByText(name,{exact:true}).count(),1);
 for(const name of ['Shadows','GI','Flare']) assert(await extra.getByRole('button',{name:new RegExp(name)}).isDisabled());
 const visible=extra.getByRole('button',{name:/Visible/}); const initial=await visible.getAttribute('aria-pressed'); await visible.click(); assert.notEqual(await visible.getAttribute('aria-pressed'),initial); await visible.click();
 const lat=extra.getByLabel('Latitude'); await lat.fill('-10'); assert.match(await extra.locator('.sun-ref-lat output').innerText(),/-10\.0/);
 await extra.getByLabel('Colour Temperature').fill('5800'); assert.match(await extra.locator('.sun-ref-light strong').innerText(),/5800/);
 const orbit=extra.getByRole('img',{name:/Solar orbit:/}); const box=await orbit.boundingBox(); await page.mouse.move(box.x+box.width/2,box.y+box.height/2); await page.mouse.down(); await page.mouse.move(box.x+box.width/2+20,box.y+box.height/2-10); await page.mouse.up();
 await page.waitForFunction(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1')).Values.sun?.['Manual direction'] === true);
 assert.deepEqual(errors,[]); console.log('PASS: UV full tool menu, responsive non-scrolling trays, split recovery, duplicate live Sun cards.');
} finally { await browser.close(); }
