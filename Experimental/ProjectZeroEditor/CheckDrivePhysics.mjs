import assert from 'node:assert/strict';
import * as THREE from 'three';
import {CONTROL_VEHICLE_SOCKETS,CONTROL_SCALE,CONTROL_STATIC_STRUT,controlSocketLocal} from './TrainingArena/ControlVehicleSockets.js';
import { createTrainingPhysics, freePhysicsMemory, GRIT_WHEEL_SOCKETS } from './TrainingArena/DrivePhysics.js';
assert.deepEqual(CONTROL_VEHICLE_SOCKETS.axle,[[1.7274,1.0475,.0914],[1.7274,-1.0475,.0914],[-1.6686,1.0475,.0914],[-1.6686,-1.0475,.0914]]);
assert.deepEqual(CONTROL_VEHICLE_SOCKETS.suspension.map(s=>s[2]),[.6436,.6436,.6436,.6436]);
assert(Math.abs(CONTROL_STATIC_STRUT-(.6436-.0914)*CONTROL_SCALE)<1e-12);
assert(Math.abs(controlSocketLocal(CONTROL_VEHICLE_SOCKETS.axle[0])[0]-1.0475*.78)<1e-12);
assert.deepEqual(GRIT_WHEEL_SOCKETS.map(w=>w.axle),['AxleMount_FL','AxleMount_FR','AxleMount_RL','AxleMount_RR']);
assert.deepEqual(GRIT_WHEEL_SOCKETS.map(w=>w.suspension),['SuspensionMount_FL','SuspensionMount_FR','SuspensionMount_RL','SuspensionMount_RR']);
const mesh=(id,size,position)=>{const m=new THREE.Mesh(new THREE.BoxGeometry(...size));m.position.set(...position);m.userData={componentId:id,lobbySurface:true};m.updateMatrixWorld(true);return m;};
const drive=await createTrainingPhysics([mesh('floor',[100,1,100],[0,-.5,0]),mesh('wall',[30,3,.4],[0,1.5,22])]);
try {
 for(let i=0;i<240;i++)drive.step(1/120,{});
 console.log('settled',drive.pose());assert.equal(drive.pose().contacts,4);assert(drive.pose().position[1]>.3);
 for(let i=0;i<1200;i++)drive.step(1/120,{forward:true});
 let p=drive.pose();console.log('wall impact pose',p);assert(p.position[2]<22,'chassis stopped at solid wall');assert(p.position[2]>5,'car reached wall');
 drive.reset();for(let i=0;i<180;i++)drive.step(1/120,{});
 for(let i=0;i<360;i++)drive.step(1/120,{reverse:true});
 p=drive.pose();console.log('reverse pose',p);assert(p.position[2]<-1,'reverse moves backwards');
 drive.reset();for(let i=0;i<180;i++)drive.step(1/120,{});
 for(let i=0;i<240;i++)drive.step(1/120,{forward:true,left:true});
 p=drive.pose();console.log('steering pose',p);assert(p.position[0]>1,'left turns towards chase-camera left');assert(p.contacts>=3,'sustained steering remains upright');
 assert(Math.abs(p.wheels[0].steer)>Math.abs(p.wheels[1].steer),'inside front wheel has larger Ackermann angle');
 assert(p.gear>0&&p.rpm>=700&&p.rpm<=7200,'automatic drivetrain has valid gear and RPM');
 drive.reset();for(let i=0;i<180;i++)drive.step(1/120,{});
 for(let i=0;i<180;i++)drive.step(1/120,{forward:true});
 const beforeBraking=drive.pose().speed;assert(beforeBraking>10,'car accelerates before brake test');
 for(let i=0;i<360;i++)drive.step(1/120,{brake:true});
 p=drive.pose();console.log('braking',beforeBraking,'to',p.speed);assert(p.speed<2,'service brakes stop the vehicle');
} finally {drive.dispose();}
console.log('PASS: signed tyre forces, Ackermann steering, drivetrain, braking, collision, reverse and reset.');

const before=await freePhysicsMemory();
for(let i=0;i<4;i++){const sim=await createTrainingPhysics([mesh('floor',[100,1,100],[0,-.5,0])]);for(let n=0;n<10;n++)sim.step(1/120,{});sim.dispose();}
const after=await freePhysicsMemory();assert(before-after<65536,`Jolt repeated world cleanup leaked ${before-after} bytes`);
console.log('PASS: repeated Jolt world teardown.');
