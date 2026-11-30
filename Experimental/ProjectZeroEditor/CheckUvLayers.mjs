import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { chromium } from 'playwright-core';
import * as THREE from 'three';
import { CollectSceneUvs } from './SceneUv.js';
import { SeedUvLayers, UvLayerObjects } from './EditWorkspaces.js';

const Geometry = new THREE.BufferGeometry();
Geometry.setAttribute('position', new THREE.Float32BufferAttribute([0,0,0, 1,0,0, 0,1,0],3));
Geometry.setIndex([0,1,2]);
const Mesh = new THREE.Mesh(Geometry);
assert.equal(CollectSceneUvs(Mesh).Projected, 1, 'missing coordinates are explicitly projected');
Geometry.setAttribute('uv', new THREE.Float32BufferAttribute([0.1,0.2, 0.7,0.2, 0.1,0.8],2));
const Real = CollectSceneUvs(Mesh);
assert.equal(Real.Projected, 0);
assert(Math.abs(Real.Uvs[0] - 0.1) < 1e-6, 'actual UV attribute is preserved');
assert.equal(CollectSceneUvs(new THREE.Group()), null);
Geometry.dispose(); Mesh.material.dispose();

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
  assert.equal(await Page.getByRole('img',{name:'Live scene view'}).count(),0, 'the default scene outliner has no workspace scene preview');
  await Mode.selectOption('foliage');
  await Page.waitForFunction(() => +document.querySelector('[aria-label="Live scene view"]')?.dataset.frames > 0);
  await Mode.selectOption('scene');
  assert.equal(await Page.getByRole('img',{name:'Live scene view'}).count(),0);
  await Mode.selectOption('object-uv');
  await Page.waitForFunction(() => +document.querySelector('[aria-label="Live scene view"]')?.dataset.frames > 0);
  assert.deepEqual(await Layer.locator('option').allTextContents(), ['UV Objects','UV Vehicles']);
  for (const Id of ['camera','cube','sphere','cylinder','torus','cone']) assert.equal(await Row(Id).count(),1, Id);
  assert.equal(await Row('vehicle').count(),0);
  assert.equal(await Page.getByRole('button',{name:'Show Channels'}).count(),0);
  assert.equal(await Page.getByText('Material channels',{exact:true}).count(),0);
  for (const [Title, Names] of [['UV tools',['Select','Unwrap','Mark seam','Pack','Pin','Stitch','Mirror','Relax','Align']], ['3D viewport tools',['Select','Move','Rotate','Scale','Orbit']]]) {
    const Bar=Page.getByRole('toolbar',{name:Title});
    for (const Name of Names) {
      const Button=Bar.getByRole('button',{name:Name,exact:true}); assert(await Button.isDisabled());
      assert.match((await Button.getAttribute('title')) || (await Button.locator('..').getAttribute('title')),/planned tool/);
      assert.equal(await Button.evaluate((N)=>getComputedStyle(N).borderRadius),'50%');
    }
  }
  for (const Label of ['Viewport UV debug','2D UV debug']) {
    const Debug=Page.getByLabel(Label); for (const Name of ['Stretch','Angular distortion','Area distortion','Texel density','Overlapping UVs','Flipped faces']) assert(await Debug.locator('option',{hasText:Name}).isDisabled());
  }
  await Page.getByLabel('Viewport UV debug').selectOption('islands');
  assert.equal(await Page.getByLabel('Viewport UV debug').inputValue(),'islands');
  await Page.getByLabel('Viewport UV debug').selectOption('seams');
  const Canvas=Page.locator('.viewport-3d-canvas'), Sheet=Page.getByRole('region',{name:'UV layout workspace'});
  const [A,B,H3,HU]=await Promise.all([Canvas.boundingBox(),Sheet.boundingBox(),Page.getByRole('toolbar',{name:'3D viewport tools'}).boundingBox(),Page.getByRole('toolbar',{name:'UV tools'}).boundingBox()]);
  assert(A.x+A.width<=B.x+1, 'scene and UV sheet do not overlap');
  assert(H3.x < A.x+A.width && HU.x >= B.x && H3.y+H3.height <= A.y+1 && HU.y+HU.height <= B.y+1, 'each toolbar sits above its own view');
  if (Proof) await Page.screenshot({path:path.join(Proof,'uv-object-layer.png'),timeout:90000});
  await Row('sphere').locator('.row-name').click(); assert.match(await Page.locator('.ws-switcher').innerText(),/Sphere/);
  await Layer.selectOption({label:'UV Vehicles'});
  assert.equal(await Row('sphere').count(),0);
  for (const Id of ['camera','vehicle','offroad-vehicle','pickup-truck']) assert.equal(await Row(Id).count(),1, Id);
  for (const Id of ['vehicle','offroad-vehicle','pickup-truck']) {
    await Row(Id).locator('.row-name').click(); assert.equal(await Row(Id).getAttribute('aria-selected'),'true');
    await Page.locator('[data-scene-uv-parts]').waitFor();
    assert(+await Page.locator('[data-scene-uv-parts]').getAttribute('data-scene-uv-parts') > 0);
    assert.match(await Page.locator('.ws-pane-label').innerText(),/Scene mesh UVs/);
  }
  await Row('pickup-truck').getByLabel('Toggle Pickup Truck visibility').click();
  await Page.waitForFunction(() => !document.querySelector('.viewport-3d-canvas')?.dataset.vehicles?.includes('pickup-truck'));
  await Page.locator('[data-scene-uv-parts]').waitFor();
  await Row('pickup-truck').getByLabel('Toggle Pickup Truck visibility').click();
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
  // Real imported OBJ UVs survive the reader and are displayed without repacking;
  // an OBJ without UVs receives a labelled projection, not invented source UVs.
  await Page.evaluate(async () => {
    const DB = await new Promise((resolve, reject) => { const R=indexedDB.open('Frontier.ProjectZero.Assets',1); R.onupgradeneeded=()=>R.result.createObjectStore('Files'); R.onsuccess=()=>resolve(R.result); R.onerror=()=>reject(R.error); });
    await new Promise((resolve,reject)=>{ const T=DB.transaction('Files','readwrite'), Store=T.objectStore('Files');
      Store.put(new File(['v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0.1 0.2\nvt 0.7 0.2\nvt 0.1 0.8\nf 1/1 2/2 3/3\n'],'UvFixture.obj'),'uv-fixture');
      Store.put(new File(['v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n'],'NoUvFixture.obj'),'no-uv-fixture'); T.oncomplete=resolve; T.onerror=()=>reject(T.error); }); DB.close();
    const S=JSON.parse(localStorage.getItem('Frontier.ProjectZeroHtml.v1'));
    S.Rows.push({Id:'uv-fixture',Name:'UV fixture',Panel:'geometry',Icon:'editor-mesh',Parent:'showcase',Mesh:'uv-fixture',MeshName:'UvFixture.obj'}, {Id:'no-uv-fixture',Name:'No UV fixture',Panel:'geometry',Icon:'editor-mesh',Parent:'showcase',Mesh:'no-uv-fixture',MeshName:'NoUvFixture.obj'});
    S.Rows.find((R)=>R.Id==='group-uv-demo-objects').UvMembers.push('uv-fixture','no-uv-fixture');
    localStorage.setItem('Frontier.ProjectZeroHtml.v1',JSON.stringify(S));
  });
  await Page.reload(); await Mode.selectOption('object-uv'); await Layer.selectOption({label:'UV Objects'});
  await Row('uv-fixture').locator('.row-name').click();
  await Page.waitForFunction(()=>document.querySelector('[data-scene-uv-parts]')?.dataset.sceneUvProjected==='0',null,{timeout:90000});
  const Sample=JSON.parse(await Page.locator('[data-scene-uv-parts]').getAttribute('data-scene-uv-sample'));
  assert(Sample.every((Value,I)=>Math.abs(Value-[.1,.2,.7,.2,.1,.8][I])<1e-5), 'source OBJ corner UVs reach the 2D view');
  await Row('no-uv-fixture').locator('.row-name').click();
  await Page.waitForFunction(()=>+document.querySelector('[data-scene-uv-parts]')?.dataset.sceneUvProjected>0,null,{timeout:90000});
  assert.match(await Page.locator('.ws-pane-label').innerText(),/projected/);
  await Mode.selectOption('scene'); assert.equal(await Page.getByRole('img',{name:'Live scene view'}).count(),0);
  assert.deepEqual(Errors, []);
  console.log('PASS: UV layer selector, demo membership, scene outliner and creation, persistent membership, selection, isolation and separate view toolbars.');
} finally { await Browser.close(); }
