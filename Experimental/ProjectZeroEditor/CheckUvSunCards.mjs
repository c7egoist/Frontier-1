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
 for(const name of ['Select','Move','Rotate','Scale','Unwrap','Pack','Mark seam','Pin','Stitch','Mirror','Relax','Align']) assert(await uv.getByRole('button',{name,exact:true}).isDisabled());
 for(const name of ['Split islands','Seam brush','Stack islands','Equalize texel density']) assert(await uv.getByRole('button',{name,exact:true}).count(),name);
 for(const label of ['Select','Projection']) assert(await uv.getByRole('button',{name:`Choose ${label} tool`}).count());
 assert.equal(await uv.locator('[data-tool-more]').count(),0);
 const sceneTools=page.getByRole('toolbar',{name:'3D viewport tools'}); assert(await sceneTools.getByRole('button',{name:'Seam brush'}).count());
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
 assert.equal(await page.locator('[data-card="Sun now"]').count(),0); assert.equal(await page.locator('[data-card="Sun direction"]').count(),0);
 await page.getByLabel('Azimuth',{exact:true}).first().fill('120'); await page.getByLabel('Elevation',{exact:true}).first().fill('30');
 await page.waitForFunction(()=>{const v=JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1')).Values.sun;return v?.['Manual azimuth']===120 && v?.['Manual elevation']===30;});
 for(const name of ['Sunrise','Sunset','Daylight','Noon alt.','Phase','Air mass']) assert.equal(await extra.getByText(name,{exact:true}).count(),1);
 const quick=page.getByRole('region',{name:'Sun quick controls'}); const visible=quick.getByRole('button',{name:'Enabled'}); const initial=await visible.getAttribute('aria-pressed'); await visible.click(); assert.notEqual(await visible.getAttribute('aria-pressed'),initial); await visible.click();
 const lat=extra.getByLabel('Latitude'); await lat.fill('-10'); assert.match(await extra.locator('.sun-ref-lat output').innerText(),/-10\.0/);
 assert.equal(await extra.locator('.sun-ref-light').count(),0);
 const orbit=extra.getByRole('img',{name:/Solar orbit:/}); const box=await orbit.boundingBox(); await page.mouse.move(box.x+box.width/2,box.y+box.height/2); await page.mouse.down(); await page.mouse.move(box.x+box.width/2+20,box.y+box.height/2-10); await page.mouse.up();
 await page.waitForFunction(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1')).Values.sun?.['Manual direction'] === true);
 assert.deepEqual(errors,[]); console.log('PASS: UV full tool set, responsive non-scrolling trays, split recovery, preserved live Sun controls.');
} finally { await browser.close(); }
