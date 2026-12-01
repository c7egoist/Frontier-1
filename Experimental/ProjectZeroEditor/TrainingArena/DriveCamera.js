import {THREE} from '../../Shared/Studio/Render.js';
const clamp=(x,a,b)=>Math.max(a,Math.min(b,x));
// Chase orbit and detached free-flight are separate from the editor camera.
// Capturing pointer events prevents the shared editor orbit rig from also moving.
export class DriveCamera {
 constructor(view,canvas,active){
  this.view=view;this.canvas=canvas;this.active=active;this.mode='chase';this.yawOffset=0;this.pitch=.32;this.distance=12;this.keys=new Set();this.drag=null;
  this.down=e=>{if(!this.active() || ![0,2].includes(e.button))return;e.preventDefault();e.stopImmediatePropagation();this.drag={id:e.pointerId,x:e.clientX,y:e.clientY};canvas.focus({preventScroll:true});canvas.setPointerCapture(e.pointerId);};
  this.move=e=>{if(!this.active()||!this.drag||this.drag.id!==e.pointerId)return;e.preventDefault();e.stopImmediatePropagation();const dx=e.clientX-this.drag.x,dy=e.clientY-this.drag.y;this.drag.x=e.clientX;this.drag.y=e.clientY;
   if(this.mode==='free'){this.yaw-=dx*.006;this.freePitch=clamp(this.freePitch+dy*.006,-Math.PI/2+.01,Math.PI/2-.01);}else{this.yawOffset-=dx*.006;this.pitch=clamp(this.pitch+dy*.006,-Math.PI/2+.01,Math.PI/2-.01);}};
  this.up=e=>{if(!this.drag||e.pointerId!==this.drag.id)return;e.stopImmediatePropagation();this.drag=null;};
  this.wheel=e=>{if(!this.active())return;e.preventDefault();e.stopImmediatePropagation();if(this.mode==='chase')this.distance=clamp(this.distance*Math.exp(e.deltaY*.001),2,45);else this.speed=clamp(this.speed*Math.exp(-e.deltaY*.001),1,60);};
  canvas.addEventListener('pointerdown',this.down,true);canvas.addEventListener('pointermove',this.move,true);canvas.addEventListener('pointerup',this.up,true);canvas.addEventListener('pointercancel',this.up,true);canvas.addEventListener('wheel',this.wheel,{capture:true,passive:false});this.speed=9;
 }
 setMode(mode){
  if(mode===this.mode)return;this.keys.clear();this.drag=null;
  if(mode==='free'){this.eye=this.view.camera.position.clone();this.yaw=this.view.rig.yaw;this.freePitch=this.view.rig.pitch;}
  this.mode=mode;
 }
 key(code,pressed){if(pressed)this.keys.add(code);else this.keys.delete(code);}
 clear(){this.keys.clear();this.drag=null;}
 update(pose,dt){
  if(!pose)return;const rig=this.view.rig;
  if(this.mode==='chase'){
   const q=new THREE.Quaternion(...pose.rotation),forward=new THREE.Vector3(0,0,1).applyQuaternion(q),yaw=Math.atan2(-forward.x,-forward.z)+this.yawOffset;
   rig.setNow({target:new THREE.Vector3(...pose.position).add(new THREE.Vector3(0,.55,0)),yaw,pitch:this.pitch,distance:this.distance,focal:28});
  }else{
   const cp=Math.cos(this.freePitch),out=new THREE.Vector3(Math.sin(this.yaw)*cp,Math.sin(this.freePitch),Math.cos(this.yaw)*cp),forward=out.clone().negate(),right=new THREE.Vector3().crossVectors(forward,new THREE.Vector3(0,1,0)).normalize(),move=new THREE.Vector3();
   if(this.keys.has('KeyW')||this.keys.has('ArrowUp'))move.add(forward);if(this.keys.has('KeyS')||this.keys.has('ArrowDown'))move.sub(forward);
   if(this.keys.has('KeyD')||this.keys.has('ArrowRight'))move.add(right);if(this.keys.has('KeyA')||this.keys.has('ArrowLeft'))move.sub(right);
   if(this.keys.has('KeyE'))move.y++;if(this.keys.has('KeyQ'))move.y--;
   if(move.lengthSq())this.eye.addScaledVector(move.normalize(),this.speed*(this.keys.has('ShiftLeft')||this.keys.has('ShiftRight')?3:1)*dt);
   rig.setNow({target:this.eye.clone().sub(out),yaw:this.yaw,pitch:this.freePitch,distance:1,focal:28});
  }
  this.canvas.dataset.driveCameraMode=this.mode;this.canvas.dataset.driveCameraPosition=this.view.camera.position.toArray().map(v=>v.toFixed(3)).join(',');this.canvas.dataset.driveCameraYaw=rig.yaw.toFixed(4);this.canvas.dataset.driveCameraPitch=rig.pitch.toFixed(4);
 }
 dispose(){const c=this.canvas;c.removeEventListener('pointerdown',this.down,true);c.removeEventListener('pointermove',this.move,true);c.removeEventListener('pointerup',this.up,true);c.removeEventListener('pointercancel',this.up,true);c.removeEventListener('wheel',this.wheel,true);this.clear();}
}
