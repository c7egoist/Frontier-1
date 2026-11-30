import {THREE} from '../../Shared/Studio/Render.js';
import {CONTROL_VEHICLE_SOCKETS,CONTROL_STATIC_STRUT,controlSocketLocal} from './ControlVehicleSockets.js';
import {LobbyMaterialSlots} from '../LobbyData.js';

// The exported training coupe has wheel meshes baked into a single source mesh.
// Separate only the tyre/rim material triangles, preserving all other surfaces.
// Centers come from Frontier's assembled vehicle (not the missing GRIT asset).
const YAW=.98, COS=Math.cos(YAW), SIN=Math.sin(YAW);
const centers=CONTROL_VEHICLE_SOCKETS.axle.map(socket=>{const [x,y,z]=controlSocketLocal(socket);return new THREE.Vector3(COS*x-SIN*z,y,SIN*x+COS*z);});
const wheelAxis=new THREE.Vector3(COS,0,SIN),up=new THREE.Vector3(0,1,0);
function indexed(source, groups) {
 const result=new THREE.BufferGeometry();
 for(const name of Object.keys(source.attributes))result.setAttribute(name,source.getAttribute(name));
 let start=0;const all=[];groups.forEach((g,i)=>{result.addGroup(start,g.length,i);all.push(...g);start+=g.length;});
 result.setIndex(all);result.boundingBox=source.boundingBox;result.boundingSphere=source.boundingSphere;return result;
}
export function animateVehicleWheels(car,levelId='training-arena') {
 const source=car.geometry, slots=LobbyMaterialSlots(levelId,'vehicle-hero');
 const wheelGroups=new Set(slots.map((slot,i)=>/^(VehicleTireRubber|VehicleRimAlloy)$/.test(slot.name)?i:-1).filter(i=>i>=0));
 if(!wheelGroups.size || source.index)return null;
 const count=source.groups.length, body=Array.from({length:count},()=>[]), wheels=centers.map(()=>Array.from({length:count},()=>[]));
 const p=source.getAttribute('position');
 for(const group of source.groups)for(let i=group.start;i<group.start+group.count;i+=3){
  let dest=body;
  if(wheelGroups.has(group.materialIndex)){
   const x=(p.getX(i)+p.getX(i+1)+p.getX(i+2))/3,z=(p.getZ(i)+p.getZ(i+1)+p.getZ(i+2))/3;
   let closest=0,best=Infinity;centers.forEach((c,n)=>{const d=(c.x-x)**2+(c.z-z)**2;if(d<best){best=d;closest=n;}});dest=wheels[closest];
  }
  dest[group.materialIndex].push(i,i+1,i+2);
 }
 const bodyGeometry=indexed(source,body);car.geometry=bodyGeometry;
 const pivots=wheels.map((groups,i)=>{const geometry=indexed(source,groups),pivot=new THREE.Group(),wheel=new THREE.Mesh(geometry,car.material);pivot.position.copy(centers[i]);wheel.position.copy(centers[i]).multiplyScalar(-1);wheel.castShadow=car.castShadow;wheel.receiveShadow=car.receiveShadow;pivot.add(wheel);car.add(pivot);return {pivot,geometry};});
 return {car,count:pivots.length,update(wheelStates){pivots.forEach(({pivot},i)=>{const state=wheelStates[i];if(!state)return;pivot.position.y=centers[i].y+(CONTROL_STATIC_STRUT-state.suspension);pivot.quaternion.setFromAxisAngle(up,state.steer).multiply(new THREE.Quaternion().setFromAxisAngle(wheelAxis,state.rotation));});},dispose(){car.geometry=source;bodyGeometry.dispose();pivots.forEach(({pivot,geometry})=>{car.remove(pivot);geometry.dispose();});}};
}
