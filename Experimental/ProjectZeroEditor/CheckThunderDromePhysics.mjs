import assert from 'node:assert/strict';import fs from 'node:fs';import {gunzipSync} from 'node:zlib';import * as THREE from 'three';
import {createTrainingPhysics} from './TrainingArena/DrivePhysics.js';
const root=new URL('./ThunderDrome/',import.meta.url),data=JSON.parse(fs.readFileSync(new URL('thunderdrome.json',root))),bytes=gunzipSync(fs.readFileSync(new URL('thunderdrome.bin.gz',root)));
const ids=new Set(data.rows.map(r=>r.id));assert.equal(ids.size,data.rows.length);assert(data.rows.every(r=>r.parent===null||ids.has(r.parent)));
let end=0;for(const row of data.rows.filter(r=>r.kind==='surface')){assert.equal(row.offset,end);end+=row.triangles*100;assert(row.materialSlot<data.materials.length);}assert.equal(end,bytes.length,'packed mesh is complete');
const meshes=data.rows.filter(r=>r.kind==='surface'&&r.id!=='vehicle-hero'&&r.collision!==false).map(row=>{
 const p=new Float32Array(row.triangles*9);for(let i=0;i<row.triangles;i++)for(let c=0;c<3;c++)for(let k=0;k<3;k++)p[i*9+c*3+k]=bytes.readFloatLE(row.offset+i*100+c*32+k*4);
 const g=new THREE.BufferGeometry();g.setAttribute('position',new THREE.BufferAttribute(p,3));const m=new THREE.Mesh(g);m.position.fromArray(row.position);m.userData={lobbySurface:true,componentId:row.id};m.updateMatrixWorld(true);return m;
});
const drive=await createTrainingPhysics(meshes,[-40,0,-45]);
try {for(let i=0;i<240;i++)drive.step(1/120,{});let p=drive.pose();assert.equal(p.contacts,4,'grid is supported by the track');
 let furthest=0;
 for(let i=0;i<1800;i++){drive.step(1/120,{forward:true});if(i%12===0){p=drive.pose();furthest=Math.max(furthest,p.position[2]);const r=Math.hypot(p.position[0],Math.max(0,Math.abs(p.position[2])-60));assert(r<54,`car escaped the collision wall: ${r}`);}}
 assert(furthest>90,'car reached the banked end and outer barrier');

 drive.reset();for(let i=0;i<240;i++)drive.step(1/120,{});p=drive.pose();assert(Math.hypot(p.position[0]+40,p.position[2]+45)<.2,'reset returns to the grid');
}finally{drive.dispose();}
const bank=await createTrainingPhysics(meshes,[0,2,100]);
try {for(let i=0;i<360;i++)bank.step(1/120,{brake:true});let p=bank.pose();console.log('Bank contact',p.position,p.contacts,p.wheels.map(w=>w.normal));assert(p.contacts>=3,'wheels contact banked surface');assert(p.wheels.some(w=>w.normal&&Math.abs(w.normal[2])>.04),'bank uses sloped collision normals');}finally{bank.dispose();}
console.log('PASS: grid, outer-wall collision, reset and banked contact normals.');
