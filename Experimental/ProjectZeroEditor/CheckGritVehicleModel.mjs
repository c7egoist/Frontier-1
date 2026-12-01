import assert from 'node:assert/strict';
import {gritTireForces,gritSteering,ackermannAngles,GRIT_ENGINE_CURVE} from './TrainingArena/GritVehicleModel.js';
const close=(actual,expected,tolerance=1e-5)=>assert(Math.abs(actual-expected)<tolerance,`${actual} != ${expected}`);
// Regression values for GRIT's zero-camber spec-sheet MF equations, with
// forces in Newtons and slip angle in radians. Both pure and combined slip.
for(const [load,k,a,fx,fy] of [[5000,.1,0,8187.273777,0],[5000,0,.1,0,9825.081383],[3500,.12,.08,4977.459181,5045.612243],[8000,.5,.3,7135.724170,11577.073831]]) {
 const result=gritTireForces(load,k,a);close(result[0],fx,.001);close(result[1],fy,.001);
}
assert.deepEqual(gritTireForces(0,.1,.2),[0,0]);assert.deepEqual(gritTireForces(NaN,.1,.2),[0,0]);
assert(gritTireForces(5000,-.1,0)[0]<0);assert(gritTireForces(5000,0,-.1)[1]<0);
for(const load of [100,1000,3500,5000,8000,20000])for(const k of [-1.5,0,.1,1.5])for(const a of [-1.3,0,.1,1.3])assert(gritTireForces(load,k,a).every(Number.isFinite));
const left=ackermannAngles(-.5,2.65,.817),right=ackermannAngles(.5,2.65,.817);assert(left[0]>left[1]);close(left[0],right[1]);close(left[1],right[0]);
close(gritSteering(0,1,0,.01),90/35*.01);let rack=0;for(let i=0;i<1000;i++)rack=gritSteering(rack,1,150/3.6,.01);close(rack,.4);
assert.deepEqual(GRIT_ENGINE_CURVE.find(([rpm])=>rpm===5800),[5800,520]);
console.log('PASS: GRIT-derived pure/combined MF reference values, finite forces, speed steering and Ackermann geometry.');
