import assert from 'node:assert/strict';
import * as THREE from 'three';
import {createTrainingPhysics} from './TrainingArena/DrivePhysics.js';
const floor=new THREE.Mesh(new THREE.BoxGeometry(1000,1,1000));floor.position.y=-.5;floor.userData={lobbySurface:true,componentId:'floor'};floor.updateMatrixWorld(true);
const drive=await createTrainingPhysics([floor]);
const step=(seconds,command={})=>{for(let n=0;n<Math.round(seconds*120);n++)drive.step(1/120,command);return drive.pose();};
const checkForces=p=>p.wheels.forEach(w=>{assert([w.load,w.forceLong,w.forceLat,w.slipRatio,w.slipAngle].every(Number.isFinite));assert(w.load>=0);assert(Math.hypot(w.forceLong,w.forceLat)<=1.35*w.load+1e-4,'resultant tyre force obeys available grip');if(!w.contact)assert.equal(w.load,0);});
try {
 let p=step(2);checkForces(p);assert.equal(p.contacts,4);const total=p.wheels.reduce((n,w)=>n+w.load,0);assert(total>11000&&total<14500,'suspension supports car weight');assert(p.speed<.1,'stable at rest');
 p=step(2,{forward:true});checkForces(p);assert(p.speed>20&&p.speed<80,'car accelerates to a plausible speed');assert(p.wheels[2].forceLong>0&&p.wheels[3].forceLong>0,'rear drive produces forward tyre forces');assert(Math.abs(p.position[0])<1,'straight-line acceleration does not veer');
 const initialSpeed=p.speed;p=step(.3,{brake:true});checkForces(p);assert(p.speed<initialSpeed,'braking decelerates');assert(p.wheels.some(w=>w.forceLong<0),'tyre contact force opposes forward travel');
 p=step(5,{brake:true});checkForces(p);assert(p.speed<.1,'brakes settle without oscillating');assert(p.wheels.every(w=>Math.abs(w.forceLong)<20),'stored slip decays after stopping');
 drive.reset();step(1.5);p=step(1.5,{reverse:true});checkForces(p);assert(p.position[2]<-2&&p.wheels.slice(2).some(w=>w.forceLong<0),'reverse produces backward tyre force');
 drive.reset();step(1.5);p=step(1.5,{forward:true,left:true});checkForces(p);assert(p.position[0]>1,'left turn');const left=Math.abs(p.position[0]);
 drive.reset();step(1.5);p=step(1.5,{forward:true,right:true});checkForces(p);assert(p.position[0]<-1,'right turn');assert(Math.abs(Math.abs(p.position[0])-left)<1,'left/right steering response is symmetric');
} finally {drive.dispose();}
const airborne=await createTrainingPhysics([floor],[0,8,0]);
try {airborne.step(1/120,{forward:true});const p=airborne.pose();checkForces(p);assert.equal(p.contacts,0);assert(p.wheels.every(w=>w.forceLong===0&&w.forceLat===0),'airborne wheels generate no ground traction');} finally {airborne.dispose();}
// Ground contact must use the actual ramp normal rather than a flat-floor
// force direction. Hold brakes after settling on a modest slope.
const ramp=new THREE.Mesh(new THREE.BoxGeometry(100,1,100));ramp.rotation.x=.12;ramp.position.y=-.5;ramp.userData={lobbySurface:true,componentId:'ramp'};ramp.updateMatrixWorld(true);
const hill=await createTrainingPhysics([ramp]);
try {for(let i=0;i<360;i++)hill.step(1/120,{brake:true});const p=hill.pose();checkForces(p);assert.equal(p.contacts,4);assert(p.wheels.every(w=>w.normal&&Math.abs(w.normal[2])>.08),'contact normals follow the sloped surface');assert(p.speed<2,'brakes hold on the ramp');} finally {hill.dispose();}
console.log('PASS: signed contact forces, static load, forward/reverse, braking, straight/turn symmetry, airborne traction and slope normals.');
