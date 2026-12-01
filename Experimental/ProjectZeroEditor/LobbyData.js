// Native AutoSpace lobby geometry and placements, exported from the three
// BuildLobby*Level routines. These are scene assets, not a native renderer.
import { gunzipSync } from 'fflate';
import { MeshoptSimplifier } from 'meshoptimizer/simplifier';
import { THREE } from '../Shared/Studio/Render.js';
import L1 from './Lobby/lobby-1.json';
import L2 from './Lobby/lobby-2.json';
import L3 from './Lobby/lobby-3.json';
import B1 from './Lobby/lobby-1.bin.gz';
import B2 from './Lobby/lobby-2.bin.gz';
import B3 from './Lobby/lobby-3.bin.gz';
import Training from './TrainingArena/training-arena.json';
import TrainingBytes from './TrainingArena/training-arena.bin.gz';
import ThunderDrome from './ThunderDrome/thunderdrome.json';
import ThunderBytes from './ThunderDrome/thunderdrome.bin.gz';

export const LobbyChoices = [
  {Id:'lobby-1', Name:'Lobby 1 · Cyclorama', Data:L1, Bytes:B1},
  {Id:'lobby-2', Name:'Lobby 2 · Forest Stage', Data:L2, Bytes:B2},
  {Id:'lobby-3', Name:'Lobby 3 · Racing Garage', Data:L3, Bytes:B3},
  {Id:'training-arena', Name:'Training · Vector Yard', Data:Training, Bytes:TrainingBytes, Training:true, ShortName:'Vector Yard', InitialSelected:'yard-hub'},
  {Id:'thunderdrome', Name:'ThunderDrome', Data:ThunderDrome, Bytes:ThunderBytes, Training:true, ShortName:'ThunderDrome', InitialSelected:'vehicle-hero'},
];
export const LobbyOf = id => LobbyChoices.find(l => l.Id === id) || null;
const decoded = new Map(), geometry = new Map();
function bytes(lobby) {
  if (!decoded.has(lobby.Id)) {
    const raw=atob(lobby.Bytes); const compressed=new Uint8Array(raw.length);
    for(let i=0;i<raw.length;i++) compressed[i]=raw.charCodeAt(i);
    decoded.set(lobby.Id,gunzipSync(compressed));
  }
  return decoded.get(lobby.Id);
}
// Reorder triangles by native material slot to limit draw calls. All positions,
// per-corner normals, UVs and material assignments are unchanged.
function surface(lobby, source) {
  const key=lobby.Id+':'+source.id;
  if (geometry.has(key)) return geometry.get(key);
  const raw=bytes(lobby), view=new DataView(raw.buffer,raw.byteOffset,raw.byteLength);
  const buckets=new Map();
  for(let i=0;i<source.triangles;i++) {
    const base=source.offset+i*100, slot=view.getUint32(base+96,true);
    if(!buckets.has(slot)) buckets.set(slot,[]); buckets.get(slot).push(base);
  }
  const p=new Float32Array(source.triangles*9), n=new Float32Array(p.length), uv=new Float32Array(source.triangles*6);
  const mesh=new THREE.BufferGeometry(), slots=[]; let tri=0;
  for(const [slot, entries] of buckets) {
    mesh.addGroup(tri*3,entries.length*3,slots.length); slots.push(slot);
    for(const base of entries) { for(let corner=0;corner<3;corner++) {const at=base+corner*32, o=tri*9+corner*3, u=tri*6+corner*2; for(let k=0;k<3;k++) {p[o+k]=view.getFloat32(at+k*4,true);n[o+k]=view.getFloat32(at+12+k*4,true);} uv[u]=view.getFloat32(at+24,true); uv[u+1]=view.getFloat32(at+28,true);} tri++; }
  }
  mesh.setAttribute('position',new THREE.BufferAttribute(p,3));mesh.setAttribute('normal',new THREE.BufferAttribute(n,3));mesh.setAttribute('uv',new THREE.BufferAttribute(uv,2));mesh.computeBoundingSphere();
  const result={mesh,slots};geometry.set(key,result);return result;
}
const hex = rgb => '#'+rgb.map(value=>{const c=Math.max(0,Math.min(1,value));return Math.round(255*(c<=0.0031308?12.92*c:1.055*Math.pow(c,1/2.4)-0.055)).toString(16).padStart(2,'0');}).join('');
export function LobbyInitial(id) {
  const lobby=LobbyOf(id); if(!lobby) return null;
  const values={};
  const rows=lobby.Data.rows.map(source=>{
    let panel='lobby-asset', icon='editor-cube';
    if(source.kind==='group') {panel='group';icon='folder-generic';}
    else if(source.kind==='camera') {panel='camera';icon='camera';}
    else if(source.kind==='light') {panel='light';icon=source.form===3?'editor-dome-light':'editor-area-light';}
    else if(source.kind==='atmosphere') {panel='atmosphere';icon='sky-scattering';}
    else if(source.kind==='surface' && source.id.startsWith('vehicle-')) {panel='vehicle-asset';icon='asset-vehicle-controlled';}
    const row={Id:source.id,Name:source.name,Description:source.description,Panel:panel,Icon:icon,Parent:source.parent,Lobby:id,LobbyKind:source.kind,Preview:source.kind==='surface', ...(panel==='vehicle-asset'?{Model:'controlled'}:{}), ...(panel==='light'?{ReferenceType:source.form===3?'ieslight':'arealight'}:{})};
    if(source.position) values[source.id]={Position:source.position,Rotation:[0,0,0],Scale:[1,1,1]};
    if(panel==='vehicle-asset' && lobby.Data.materials[source.materialSlot]) values[source.id].Paint=hex(lobby.Data.materials[source.materialSlot].colour);
    if(source.kind==='camera') values[source.id]={...(values[source.id]||{}),'Focal Length':source.focal,'Sensor Width':source.sensor};
    if(source.kind==='light') values[source.id]={...(values[source.id]||{}), ReferenceInspector:{Properties:{pos:source.position,target:source.position.map((x,i)=>x+(source.direction?.[i]||0)),color:hex(source.colour.map(x=>Math.min(1,x/Math.max(...source.colour,1)))),range:source.range,cone:source.cone,lumens:Math.max(...source.colour,1)*100,multiplier:1,width:source.width||1,height:source.height||1}}};
    return row;
  });
  return {Rows:rows,Values:values,Hidden:{},Collapsed:{},Selected:lobby.InitialSelected||'vehicle-hero'};
}
export function LobbyGeometryInfo(id, sourceId) {
  const lobby=LobbyOf(id), source=lobby?.Data.rows.find(row=>row.id===sourceId && row.kind==='surface');
  if (!source) return null;
  const {mesh}=surface(lobby,source); if(!mesh.boundingBox)mesh.computeBoundingBox();
  return {positions:mesh.getAttribute('position'), normals:mesh.getAttribute('normal'), groups:mesh.groups, bounds:mesh.boundingBox};
}
// LODs are generated independently for each native material group, so a
// collapse cannot move a triangle into a different slot. Cache is browser-local.
const lodCache = new Map();
export async function LobbyPrepareLod(id, sourceId, ratio) {
  const lobby=LobbyOf(id), source=lobby?.Data.rows.find(r=>r.id===sourceId && r.kind==='surface');
  if(!source || ratio>=1) return null;
  const key=`${id}:${sourceId}:${ratio}`;
  if(lodCache.has(key)) return lodCache.get(key);
  await MeshoptSimplifier.ready;
  const {mesh}=surface(lobby,source), pos=mesh.getAttribute('position').array;
  // Original export has per-corner vertices. Weld positions for connectivity,
  // retaining original attributes of the first corner at each position.
  const unique=new Map(), remap=new Uint32Array(pos.length/3);
  for(let i=0;i<remap.length;i++) {const k=`${pos[i*3]},${pos[i*3+1]},${pos[i*3+2]}`; if(!unique.has(k))unique.set(k,i);remap[i]=unique.get(k);}
  const result=mesh.clone(); result.clearGroups(); const all=[];
  for(const group of mesh.groups) {
    const input=remap.slice(group.start,group.start+group.count);
    const target=Math.max(3,Math.floor(input.length*ratio/3)*3);
    let [indices]=MeshoptSimplifier.simplify(input,pos,3,target,.05,[]);
    // Faceted exports may have disconnected or open topology that defeats the
    // topology-preserving pass. Fall back per slot to the lossy spatial pass.
    if(indices.length > target*1.2 && input.length > 12) {
      const [fallback]=MeshoptSimplifier.simplifySloppy(input,pos,3,null,target,.05);
      if(fallback.length >= 3 && fallback.length < indices.length) indices=fallback;
    }
    result.addGroup(all.length,indices.length,group.materialIndex);for(const index of indices)all.push(index);
  }
  result.setIndex(new THREE.BufferAttribute(new Uint32Array(all),1));
  lodCache.set(key,result);return result;
}
export function LobbyLodInfo(id, sourceId, ratio) {
 const mesh=lodCache.get(`${id}:${sourceId}:${ratio}`);return mesh ? mesh.index.count/3 : null;
}
export function LobbyMaterialSlots(id, sourceId) {
 const lobby=LobbyOf(id),source=lobby?.Data.rows.find(r=>r.id===sourceId&&r.kind==='surface');
 if(!source)return [];return surface(lobby,source).slots.map(slot=>({id:slot,...lobby.Data.materials[slot],hex:hex(lobby.Data.materials[slot].colour)}));
}
export function LobbyMeshes(id, rows, values, isHidden) {
  const lobby=LobbyOf(id); if(!lobby)return [];
  const records=new Map(lobby.Data.rows.map(r=>[r.id,r]));
  return rows.filter(r=>r.Lobby===id&&r.LobbyKind==='surface'&&!isHidden(r)).map(row=>{
    const source=records.get(row.Id); if(!source)return null;
    const data=surface(lobby,source), own=values[row.Id]||{};
    const mats=data.slots.map(slot=>{const m=lobby.Data.materials[slot]||lobby.Data.materials[0], override=own.LobbyMaterials?.[slot]||{};const color=new THREE.Color().setRGB(...m.colour); if(override.colour)color.set(override.colour); if(row.Panel==='vehicle-asset' && own.Paint && slot===source.materialSlot) color.set(own.Paint);return new THREE.MeshStandardMaterial({color,roughness:Math.max(.04,override.roughness ?? m.roughness),metalness:override.metalness ?? m.metalness,side:THREE.DoubleSide,emissive:/EmissiveDiffuser/.test(m.name)?color:new THREE.Color(0),emissiveIntensity:/EmissiveDiffuser/.test(m.name)?.45:0});});
    const ratio=Number(own.LobbyLod ?? 1); const lod=lodCache.get(`${id}:${row.Id}:${ratio}`); const object=new THREE.Mesh(lod||data.mesh,mats);object.position.fromArray(own.Position||source.position);object.rotation.set(...(own.Rotation||[0,0,0]).map(v=>v*Math.PI/180));object.scale.fromArray(own.Scale||[1,1,1]);object.castShadow=source.shadows;object.receiveShadow=true;object.userData.componentId=row.Id;object.userData.lobbySurface=true;object.userData.physicsCollision=source.collision!==false;object.userData.collisionGeometry=data.mesh;return object;
  }).filter(Boolean);
}
export function LobbyLights(id, rows, values, isHidden) {
  const lobby=LobbyOf(id); if(!lobby)return [];
  const records=new Map(lobby.Data.rows.map(r=>[r.id,r]));
  return rows.filter(r=>r.Lobby===id&&r.LobbyKind==='light'&&!isHidden(r)).map(row=>{
    const s=records.get(row.Id), p=values[row.Id]?.ReferenceInspector?.Properties||{};const max=Math.max(...s.colour,1);const colour=new THREE.Color().setRGB(...s.colour.map(x=>x/max));
    if(p.color)colour.set(p.color);
    const baseline=max*100, lumens=Number.isFinite(+p.lumens)?Math.max(0,+p.lumens):baseline, multiplier=Number.isFinite(+p.multiplier)?Math.max(0,+p.multiplier):1;
    const light=new THREE.SpotLight(colour,Math.max(5,max*5)*(lumens/baseline)*multiplier,Number.isFinite(+p.range)?Math.max(0,+p.range):s.range,Math.min(1.45,(Number(p.cone ?? p.spread ?? s.cone)||100)*Math.PI/360),.4,1); light.position.fromArray(p.pos||s.position); const direction=s.direction||[0,-1,0];light.target.position.fromArray(p.target||light.position.toArray().map((v,i)=>v+direction[i]));
    const group=new THREE.Group();group.add(light,light.target);group.userData.componentId=row.Id; return group;
  });
}
