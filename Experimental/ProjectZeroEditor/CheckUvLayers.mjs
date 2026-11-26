import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { chromium } from 'playwright-core';
import { SeedUvLayers, UvLayerObjects } from './EditWorkspaces.js';

const Example = [{Id:'cube',Panel:'geometry',Parent:'folder'}, {Id:'folder',Panel:'group'}, {Id:'vehicle',Panel:'vehicle-asset'}, {Id:'other',Panel:'geometry',Parent:'uv'}, {Id:'uv',Panel:'group',WorkspaceLayerOwner:'object-uv',UvMembers:['folder']}];
const Seed = SeedUvLayers(Example, 0);
assert.deepEqual(Seed.filter(R=>R.Id.startsWith('group-uv-demo')).map(R=>R.Name), ['UV Objects','UV Vehicles']);
assert.equal(SeedUvLayers(Example, 1), Example, 'deleted demo layers must not be re-created');
const Members = UvLayerObjects(Example, Example[4]);
assert(Members.has('cube') && Members.has('other') && !Members.has('vehicle'));

const URL = process.env.FRONTIER_EDITOR_URL || 'http://127.0.0.1:8093/';
const Proof = process.env.FRONTIER_PROOF_FOLDER;
if (Proof) fs.mkdirSync(Proof,{recursive:true});
const Browser = await chromium.launch({executablePath:process.env.FRONTIER_BROWSER_EXECUTABLE || '/tmp/chromium',args:['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const Page = await Browser.newPage({ viewport:{width:1400,height:900}, reducedMotion:'reduce' });
Page.setDefaultTimeout(30000);
const Errors = []; Page.on('pageerror', (E) => Errors.push(E.stack));
const Mode = Page.getByLabel('Edit workspace');
const Layer = Page.getByLabel('Active UV layer',{exact:true});
const Row = (Id) => Page.locator(`[data-outliner-row="${Id}"]`);
try {
  await Page.goto(URL); await Page.evaluate(() => localStorage.clear()); await Page.goto(URL+'?inspect=cube');
  await Mode.selectOption('object-uv');
  assert.deepEqual(await Layer.locator('option').allTextContents(), ['UV Objects','UV Vehicles']);
  for (const Id of ['camera','cube','sphere','cylinder','torus','cone']) assert.equal(await Row(Id).count(),1, Id);
  assert.equal(await Row('vehicle').count(),0);
  assert.equal(await Page.getByRole('button',{name:'Show Channels'}).count(),0);
  assert.equal(await Page.getByText('Material channels',{exact:true}).count(),0);
  for (const [Title, Names] of [['UV tools',['Select','Unwrap','Mark seam','Pack','Pin','Stitch','Mirror','Relax','Align']], ['3D viewport tools',['Select','Box select','Move','Rotate','Scale','Orbit']]]) {
    const Bar=Page.getByRole('toolbar',{name:Title});
    for (const Name of Names) assert(await Bar.getByRole('button',{name:Name,exact:true}).isDisabled());
  }
  const Canvas=Page.locator('.viewport-3d-canvas'), Sheet=Page.getByRole('region',{name:'UV layout workspace'});
  const [A,B,H3,HU]=await Promise.all([Canvas.boundingBox(),Sheet.boundingBox(),Page.getByRole('toolbar',{name:'3D viewport tools'}).boundingBox(),Page.getByRole('toolbar',{name:'UV tools'}).boundingBox()]);
  assert(A.x+A.width<=B.x+1, 'scene and UV sheet do not overlap');
  assert(H3.x < A.x+A.width && HU.x >= B.x && H3.y+H3.height <= A.y+1 && HU.y+HU.height <= B.y+1, 'each toolbar sits above its own view');
  if (Proof) await Page.screenshot({path:path.join(Proof,'uv-object-layer.png'),timeout:90000});
  await Row('sphere').locator('.row-name').click(); assert.match(await Page.locator('.ws-switcher').innerText(),/Sphere/);
  await Layer.selectOption({label:'UV Vehicles'});
  assert.equal(await Row('sphere').count(),0);
  for (const Id of ['camera','vehicle','offroad-vehicle','pickup-truck']) assert.equal(await Row(Id).count(),1, Id);
  for (const Id of ['vehicle','offroad-vehicle','pickup-truck']) { await Row(Id).locator('.row-name').click(); assert.equal(await Row(Id).getAttribute('aria-selected'),'true'); await Page.locator('.uv-sheet-empty').waitFor(); }
  if (Proof) await Page.screenshot({path:path.join(Proof,'uv-vehicle-layer.png'),timeout:90000});
  await Page.getByRole('button',{name:'Edit active UV layer'}).click();
  await Page.getByLabel('Include Cube in UV Vehicles',{exact:true}).check();
  await Page.getByRole('dialog',{name:'Edit UV Vehicles objects'}).getByRole('button',{name:'Done'}).click();
  assert.equal(await Row('cube').count(),1);
  await Page.getByRole('button',{name:'Isolate workspace in viewport'}).click();
  assert.equal(await Row('camera').count(),1);
  await Page.waitForFunction(() => {
    const N = document.querySelector('.viewport-3d-canvas');
    const C = JSON.parse(N?.dataset.centres || '{}');
    return !!C.cube && !C.sphere && N.dataset.vehicles?.includes('pickup-truck');
  }, null, { timeout: 90000 });
  await Page.getByRole('button',{name:'Isolate workspace in viewport'}).click();
  await Page.getByRole('button',{name:'Scene Outliner →'}).click();
  await Page.getByRole('button',{name:'Add folder or layer'}).click();
  await Page.getByRole('button',{name:'New UV layer',exact:true}).click();
  await Page.getByLabel('Rename object').fill('UV Custom'); await Page.getByLabel('Rename object').press('Enter');
  await Page.getByRole('button',{name:'← UV layers'}).click();
  assert.equal(await Layer.inputValue() !== '',true);
  assert.equal(await Layer.locator('option:checked').textContent(),'UV Custom');
  await Page.getByRole('button',{name:'Edit active UV layer'}).click();
  await Page.getByLabel('Include Cone in UV Custom',{exact:true}).check();
  await Page.getByRole('dialog',{name:'Edit UV Custom objects'}).getByRole('button',{name:'Done'}).click();
  assert.equal(await Row('cone').count(),1); assert.equal(await Row('sphere').count(),0);
  await Row('cone').locator('.row-name').click(); await Page.getByRole('img',{name:'UV layout',exact:true}).waitFor();
  await Page.waitForFunction(()=>JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1')).Rows.some((R)=>R.Name==='UV Custom' && R.UvMembers?.includes('cone')));
  await Page.reload(); await Mode.selectOption('object-uv');
  assert.equal(await Layer.locator('option:checked').textContent(),'UV Custom');
  assert.equal(await Row('cone').count(),1);
  await Layer.selectOption({label:'UV Vehicles'}); assert.equal(await Row('cube').count(),1, 'membership persists across reload');
  assert.deepEqual(Errors, []);
  console.log('PASS: UV layer selector, demo membership, scene outliner and creation, persistent membership, selection, isolation and separate view toolbars.');
} finally { await Browser.close(); }
