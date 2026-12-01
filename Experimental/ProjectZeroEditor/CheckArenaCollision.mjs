import assert from 'node:assert/strict';
import fs from 'node:fs';
import {gunzipSync} from 'node:zlib';
import * as THREE from 'three';
import {createTrainingPhysics} from './TrainingArena/DrivePhysics.js';
const root=new URL('./TrainingArena/',import.meta.url), data=JSON.parse(fs.readFileSync(new URL('training-arena.json',root))),bytes=gunzipSync(fs.readFileSync(new URL('training-arena.bin.gz',root)));
const meshes=data.rows.filter(row=>row.kind==='surface'&&row.id!=='vehicle-hero').map(row=>{
 const coords=new Float32Array(row.triangles*9);
 for(let i=0;i<row.triangles;i++)for(let c=0;c<3;c++)for(let k=0;k<3;k++)coords[i*9+c*3+k]=bytes.readFloatLE(row.offset+i*100+c*32+k*4);
 const geometry=new THREE.BufferGeometry();geometry.setAttribute('position',new THREE.BufferAttribute(coords,3));
 const mesh=new THREE.Mesh(geometry);mesh.position.fromArray(row.position);mesh.userData={lobbySurface:true,componentId:row.id};mesh.updateMatrixWorld(true);return mesh;
});
const drive=await createTrainingPhysics(meshes);
try {
 for(let i=0;i<240;i++)drive.step(1/120,{});assert.equal(drive.pose().contacts,4);
 for(let i=0;i<1200;i++)drive.step(1/120,{forward:true});
 const pose=drive.pose();console.log('Training bay collision:',pose);assert(pose.position[2]>30&&pose.position[2]<37,'car reaches but cannot pass through the actual parking barrier');assert(pose.speed<3,'car stops against training barrier');
 drive.reset();for(let i=0;i<240;i++)drive.step(1/120,{});assert(Math.hypot(drive.pose().position[0],drive.pose().position[2])<.1);
} finally {drive.dispose();}
console.log('PASS: real arena mesh collision, stable ground contact and reset.');
