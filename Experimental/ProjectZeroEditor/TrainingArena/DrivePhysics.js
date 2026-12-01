// Signed Pacejka tyre forces on a Jolt suspension/chassis and drivetrain.
// This is not the original GRIT or VehicleHMI solver; see README.md.
import initJolt from 'jolt-physics';
import {CONTROL_VEHICLE_SOCKETS,CONTROL_SCALE,CONTROL_TYRE_RADIUS,CONTROL_TYRE_WIDTH,CONTROL_STATIC_STRUT,controlSocketLocal} from './ControlVehicleSockets.js';
import {gritTireForces, gritSteering, ackermannAngles, GRIT_ENGINE_CURVE} from './GritVehicleModel.js';
let modulePromise;
const init = () => modulePromise ||= initJolt();
export async function freePhysicsMemory(){const J=await init();return J.JoltInterface.prototype.sGetFreeMemory();}
const clamp=(v,a,b)=>Math.max(a,Math.min(b,v));
// Frontier's assembled car is scaled by 0.78 in the source garage export.
// HMI/ControlVehicle sockets; this does not establish the Unreal GRIT asset's transforms.
const HALF_TRACK=CONTROL_VEHICLE_SOCKETS.axle[0][1]*CONTROL_SCALE, FRONT_AXLE=CONTROL_VEHICLE_SOCKETS.axle[0][0]*CONTROL_SCALE, REAR_AXLE=CONTROL_VEHICLE_SOCKETS.axle[2][0]*CONTROL_SCALE;
const REST_BODY_HEIGHT=1.08, MODEL_COM_HEIGHT=.53*CONTROL_SCALE;
export const GRIT_WHEEL_SOCKETS = Object.freeze([
  {axle:'AxleMount_FL', suspension:'SuspensionMount_FL'},
  {axle:'AxleMount_FR', suspension:'SuspensionMount_FR'},
  {axle:'AxleMount_RL', suspension:'SuspensionMount_RL'},
  {axle:'AxleMount_RR', suspension:'SuspensionMount_RR'},
]);
export async function createTrainingPhysics(meshes, spawn=[0,0,0]) {
 const J=await init(), settings=new J.JoltSettings();
 const pairs=new J.ObjectLayerPairFilterTable(2);pairs.EnableCollision(0,1);pairs.EnableCollision(1,1);
 const broad=new J.BroadPhaseLayerInterfaceTable(2,2), b0=new J.BroadPhaseLayer(0), b1=new J.BroadPhaseLayer(1);
 broad.MapObjectToBroadPhaseLayer(0,b0);broad.MapObjectToBroadPhaseLayer(1,b1);J.destroy(b0);J.destroy(b1);
 settings.mObjectLayerPairFilter=pairs;settings.mBroadPhaseLayerInterface=broad;settings.mObjectVsBroadPhaseLayerFilter=new J.ObjectVsBroadPhaseLayerFilterTable(broad,2,pairs,2);
 const jolt=new J.JoltInterface(settings);J.destroy(settings);const system=jolt.GetPhysicsSystem(), bodies=system.GetBodyInterface(), staticIds=[];
 // Use the exact visible obstacle triangles at their edited world transforms.
 for(const mesh of meshes) {
  if(!mesh.userData.lobbySurface || mesh.userData.physicsCollision===false || ['vehicle-hero','yard-hub','yard-guides'].includes(mesh.userData.componentId))continue;
  mesh.updateMatrixWorld(true);const collision=mesh.userData.collisionGeometry||mesh.geometry, position=collision.getAttribute('position'), index=collision.index, count=index?index.count:position.count, list=new J.TriangleList();list.reserve(count/3);
  const point=mesh.position.clone();
  for(let i=0;i<count;i+=3) {
   const v=[];for(let k=0;k<3;k++){point.fromBufferAttribute(position,index?index.getX(i+k):i+k).applyMatrix4(mesh.matrixWorld);v.push(new J.Vec3(point.x,point.y,point.z));}
   const tri=new J.Triangle(v[0],v[1],v[2]);list.push_back(tri);J.destroy(tri);v.forEach(p=>J.destroy(p));
  }
  const shapeSettings=new J.MeshShapeSettings(list);J.destroy(list);shapeSettings.Sanitize();const result=shapeSettings.Create();
  if(result.HasError())throw new Error(`Collision mesh ${mesh.userData.componentId}: ${result.GetError().c_str()}`);
  const shape=result.Get(), pos=new J.RVec3(0,0,0), quat=new J.Quat(0,0,0,1);
  const create=new J.BodyCreationSettings(shape,pos,quat,J.EMotionType_Static,0),body=bodies.CreateBody(create);
  body.SetFriction(1); bodies.AddBody(body.GetID(),J.EActivation_DontActivate);staticIds.push(body.GetID());
  J.destroy(create);J.destroy(pos);J.destroy(quat);J.destroy(shapeSettings);
 }
 // Local +Z is forward. The source vehicle mesh has a baked yaw, corrected by the renderer.
 const halfExtents=new J.Vec3(.84,.28,2.0), box=new J.BoxShapeSettings(halfExtents);J.destroy(halfExtents);
 const centerOffset=new J.Vec3(0,MODEL_COM_HEIGHT-REST_BODY_HEIGHT,0), shapeSettings=new J.OffsetCenterOfMassShapeSettings(centerOffset,box);J.destroy(centerOffset);
 const shape=shapeSettings.Create().Get(), start=new J.RVec3(spawn[0],spawn[1]+1.0,spawn[2]),rotation=new J.Quat(0,0,0,1);
 const bodySettings=new J.BodyCreationSettings(shape,start,rotation,J.EMotionType_Dynamic,1);
 bodySettings.mLinearDamping=0;bodySettings.mOverrideMassProperties=J.EOverrideMassProperties_CalculateInertia;bodySettings.mMassPropertiesOverride.mMass=1300;
 const body=bodies.CreateBody(bodySettings);body.SetAllowSleeping(false);bodies.AddBody(body.GetID(),J.EActivation_Activate);
 J.destroy(bodySettings);J.destroy(start);J.destroy(rotation);J.destroy(shapeSettings);
 const spec=new J.VehicleConstraintSettings();spec.mMaxPitchRollAngle=Math.PI;spec.mWheels.clear();
 for(let i=0;i<4;i++){
  const w=new J.WheelSettingsWV(), mount=controlSocketLocal(CONTROL_VEHICLE_SOCKETS.suspension[i]), wheelPosition=new J.Vec3(mount[0],mount[1]-REST_BODY_HEIGHT,mount[2]);w.mPosition=wheelPosition;J.destroy(wheelPosition);
  w.mRadius=CONTROL_TYRE_RADIUS*CONTROL_SCALE;w.mWidth=CONTROL_TYRE_WIDTH*CONTROL_SCALE;
  w.mSuspensionMinLength=CONTROL_STATIC_STRUT-.02*CONTROL_SCALE;w.mSuspensionMaxLength=CONTROL_STATIC_STRUT+.08*CONTROL_SCALE;
  // HMI default strut; Jolt uses linear rather than its progressive spring.
  w.mSuspensionSpring.mFrequency=2;w.mSuspensionSpring.mDamping=.6;
  w.mMaxSteerAngle=i<2?35*Math.PI/180:0;w.mMaxHandBrakeTorque=i<2?0:3000;
  // GRIT hydraulic piston-area/cold-friction brake torque, front / rear GT3 preset.
  w.mMaxBrakeTorque=2*.42*(i<2?12e6:8e6)*Math.PI*.022**2*(i<2?6:4)*((i<2?.205:.195)+.09)/2;
  w.mInertia=1.2;
  // Let contact surface friction be provided separately from the MF cap.
  w.mLongitudinalFriction.Clear();w.mLongitudinalFriction.AddPoint(0,1);w.mLongitudinalFriction.AddPoint(10,1);
  w.mLateralFriction.Clear();w.mLateralFriction.AddPoint(0,1);w.mLateralFriction.AddPoint(90,1);
  spec.mWheels.push_back(w);
 }
 spec.mAntiRollBars.clear();
 // HMI solves its 80 kN/m bars together with its strut and carcass stacks.
 // Jolt's constraint needs lower stiffness for this scaled preview chassis.
 for(const [left,right,stiffness] of [[0,1,8000],[2,3,8000]]) {const bar=new J.VehicleAntiRollBar();bar.mLeftWheel=left;bar.mRightWheel=right;bar.mStiffness=stiffness;spec.mAntiRollBars.push_back(bar);J.destroy(bar);}
 const cfg=new J.WheeledVehicleControllerSettings();
 // Jolt's normalized curve is indexed by RPM / max RPM.
 cfg.mEngine.mMaxTorque=520;cfg.mEngine.mMinRPM=700;cfg.mEngine.mMaxRPM=7200;cfg.mEngine.mInertia=.38;
 cfg.mEngine.mNormalizedTorque.Clear();for(const [rpm,torque] of GRIT_ENGINE_CURVE)cfg.mEngine.mNormalizedTorque.AddPoint(rpm/7200,torque/520);
 cfg.mTransmission.mClutchStrength=10;cfg.mTransmission.mGearRatios.clear();for(const ratio of [4.2,3.1,2.5,1.9,1.5,1.2])cfg.mTransmission.mGearRatios.push_back(ratio);
 cfg.mTransmission.mReverseGearRatios.clear();cfg.mTransmission.mReverseGearRatios.push_back(-3.8);cfg.mTransmission.mReverseGearRatios.push_back(-2.0);
 cfg.mTransmission.mSwitchTime=.02;cfg.mTransmission.mShiftUpRPM=6800;cfg.mTransmission.mShiftDownRPM=2200;cfg.mDifferentials.clear();
 const differential=new J.VehicleDifferentialSettings();differential.mLeftWheel=2;differential.mRightWheel=3;differential.mLimitedSlipRatio=1.4;differential.mDifferentialRatio=3.55;cfg.mDifferentials.push_back(differential);J.destroy(differential);spec.mController=cfg;
 const constraint=new J.VehicleConstraint(body,spec),tester=new J.VehicleCollisionTesterCastSphere(1,.13);constraint.SetVehicleCollisionTester(tester);system.AddConstraint(constraint);
 const controller=J.castObject(constraint.GetController(),J.WheeledVehicleController),callbacks=new J.WheeledVehicleControllerCallbacksJS();
 callbacks.OnTireMaxImpulseCallback=(_wheel,result)=>{
  const out=J.wrapPointer(result,J.TireMaxImpulseCallbackResult);
  // Direct Pacejka forces below replace Jolt's tangential tyre constraints.
  out.mLongitudinalImpulse=0;out.mLateralImpulse=0;
 };callbacks.SetWheeledVehicleController(controller);
 const listener=new J.VehicleConstraintStepListener(constraint);system.AddStepListener(listener);J.destroy(spec);
 let direction=1, resetHold=0, steering=0, brakePressure=0;
 const slips=Array.from({length:4},()=>({long:0,lat:0,load:0,fx:0,fy:0}));
 const wheelRadius=CONTROL_TYRE_RADIUS*CONTROL_SCALE, wheelInertia=1.2;
 // Apply signed Pacejka forces at the contact patch, and the equal/opposite
 // torque to wheel spin. Jolt supplies normal suspension impulses, contact
 // points/normals, chassis collision, and the engine/transmission.
 function applyTyres(dt) {
  for(let i=0;i<4;i++) {
   const wheel=constraint.GetWheel(i), tyre=slips[i];
   if(!wheel.HasContact()) {tyre.long=tyre.lat=tyre.load=tyre.fx=tyre.fy=0;continue;}
   const point=wheel.GetContactPosition(),ground=wheel.GetContactPointVelocity(),velocity=bodies.GetPointVelocity(body.GetID(),point);
   const lon=wheel.GetContactLongitudinal(),lat=wheel.GetContactLateral();
   const vx=(velocity.GetX()-ground.GetX())*lon.GetX()+(velocity.GetY()-ground.GetY())*lon.GetY()+(velocity.GetZ()-ground.GetZ())*lon.GetZ();
   const vy=(velocity.GetX()-ground.GetX())*lat.GetX()+(velocity.GetY()-ground.GetY())*lat.GetY()+(velocity.GetZ()-ground.GetZ())*lat.GetZ();
   const load=clamp(wheel.GetSuspensionLambda()/dt,0,16000),omega=wheel.GetAngularVelocity(),slipSpeed=vx-omega*wheelRadius;
   // Backward-Euler contact relaxation, using the HMI's reference lengths.
   // The load dependence keeps the tyre responsive at light normal loads.
   const ratio=Math.max(load/5000,.05),sx=.052*Math.pow(ratio,.4),sy=.048*Math.pow(ratio,.45);
   // A small relaxation velocity regularises the standstill singularity and
   // lets stored tread deflection dissipate rather than pushing forever.
   const relaxSpeed=Math.max(Math.abs(vx),.5);
   tyre.long=clamp((tyre.long-slipSpeed*dt/sx)/(1+relaxSpeed*dt/sx),-1.5,1.5);
   tyre.lat=clamp((tyre.lat-vy*dt/sy)/(1+relaxSpeed*dt/sy),-1.3,1.3);
   let [fx,fy]=gritTireForces(load,tyre.long,tyre.lat);
   // Low-speed tread damping fades out as the tyre begins rolling; this avoids
   // the singular slip-ratio calculation at rest, not a propulsion force.
   const fade=Math.max(0,1-Math.abs(vx)/6);
   fx-=1400*slipSpeed*fade;fy-=1600*vy*fade;
   const limit=1.35*load,magnitude=Math.hypot(fx,fy);
   if(magnitude>limit&&magnitude>0){fx*=limit/magnitude;fy*=limit/magnitude;}
   tyre.load=load;tyre.fx=fx;tyre.fy=fy;
   const force=new J.Vec3(lon.GetX()*fx+lat.GetX()*fy,lon.GetY()*fx+lat.GetY()*fy,lon.GetZ()*fx+lat.GetZ()*fy);
   body.AddForce(force,point);J.destroy(force);
   const reacted=omega-fx*wheelRadius*dt/wheelInertia;
   const rolling=.015*load*wheelRadius*dt/wheelInertia;
   wheel.SetAngularVelocity(Math.sign(reacted)*Math.max(0,Math.abs(reacted)-rolling));
  }
 }
 function reset(){
  const p=new J.RVec3(spawn[0],spawn[1]+1.0,spawn[2]),q=new J.Quat(0,0,0,1),zero=new J.Vec3(0,0,0);
  bodies.SetPositionRotationAndVelocity(body.GetID(),p,q,zero,zero);bodies.ActivateBody(body.GetID());J.destroy(p);J.destroy(q);J.destroy(zero);
  for(let i=0;i<4;i++){constraint.GetWheel(i).SetAngularVelocity(0);Object.assign(slips[i],{long:0,lat:0,load:0,fx:0,fy:0});}controller.SetDriverInput(0,0,1,0);controller.GetEngine().SetCurrentRPM(700);controller.GetTransmission().Set(0,0);direction=1;resetHold=30;steering=0;brakePressure=1;
 }
 function step(dt,input) {
  let forward=(input.forward?1:0)-(input.reverse?1:0),brake=input.brake?1:0;
  if(resetHold>0){resetHold--;forward=0;brake=1;}
  const q=body.GetRotation(),v=body.GetLinearVelocity();
  // Transform world velocity into car forward (rotation of local +Z).
  const x=q.GetX(),y=q.GetY(),z=q.GetZ(),w=q.GetW();const speed=v.GetX()*2*(x*z+w*y)+v.GetY()*2*(y*z-w*x)+v.GetZ()*(1-2*(x*x+y*y));
  if(forward && forward!==direction){if(Math.abs(speed)>.5){forward=0;brake=1;} else direction=forward;}
  // Progressive, speed-sensitive steering prevents instantaneous full-lock at speed.
  // The chase camera looks along local +Z, so screen-left is local +X.
  const desired=(input.right?1:0)-(input.left?1:0);
  steering=gritSteering(steering,desired,speed,dt);
  // Jolt uses one input for both wheels. Per-wheel maximums give it the GRIT
  // front Ackermann angles while keeping Jolt's collision/constraint handling.
  const angles=ackermannAngles(steering,FRONT_AXLE-REAR_AXLE,HALF_TRACK);
  for(let i=0;i<2;i++)J.castObject(constraint.GetWheel(i).GetSettings(),J.WheelSettingsWV).mMaxSteerAngle=Math.abs(steering)>1e-8?angles[i]/Math.abs(steering):35*Math.PI/180;
  // Approximate GRIT hydraulic response with the front circuit's pressure
  // rise/fall rates; Jolt exposes only one service-brake input for all wheels.
  brakePressure+=clamp(brake-brakePressure,-(80/12)*dt,(50/12)*dt);
  controller.SetDriverInput(forward,steering,brakePressure,input.handbrake?1:0);
  // Body drag: rho 1.225 kg/m³, Cd .32, frontal area 2.1 m².
  // Downforce and a full aerodynamic package are not modelled.
  // Integrate the tyre and rigid body together at 480 Hz, including ground
  // contact refresh each substep instead of applying stale forces at 120 Hz.
  const substeps=Math.max(1,Math.ceil(dt*480-1e-6)),subdt=dt/substeps;
  for(let i=0;i<substeps;i++){
   const current=body.GetLinearVelocity(),magnitude=Math.hypot(current.GetX(),current.GetY(),current.GetZ());
   if(magnitude>1e-5){const factor=-.5*1.225*.32*2.1*magnitude,force=new J.Vec3(current.GetX()*factor,current.GetY()*factor,current.GetZ()*factor);body.AddForce(force);J.destroy(force);}
   applyTyres(subdt);jolt.Step(subdt,1);
  }
 }
 function pose(){const p=body.GetPosition(),q=body.GetRotation(),v=body.GetLinearVelocity();return {position:[p.GetX(),p.GetY(),p.GetZ()],rotation:[q.GetX(),q.GetY(),q.GetZ(),q.GetW()],speed:Math.hypot(v.GetX(),v.GetY(),v.GetZ())*3.6,contacts:[0,1,2,3].filter(i=>constraint.GetWheel(i).HasContact()).length,rpm:controller.GetEngine().GetCurrentRPM(),gear:controller.GetTransmission().GetCurrentGear(),wheels:[0,1,2,3].map(i=>{const wheel=constraint.GetWheel(i),contact=wheel.HasContact(),normal=contact?wheel.GetContactNormal():null;return {socket:GRIT_WHEEL_SOCKETS[i].axle,steer:wheel.GetSteerAngle(),rotation:wheel.GetRotationAngle(),suspension:wheel.GetSuspensionLength(),contact,normal:normal?[normal.GetX(),normal.GetY(),normal.GetZ()]:null,slipRatio:slips[i].long,slipAngle:slips[i].lat,load:slips[i].load,forceLong:slips[i].fx,forceLat:slips[i].fy};})};}
 function dispose(){system.RemoveStepListener(listener);J.destroy(listener);system.RemoveConstraint(constraint);J.destroy(callbacks);bodies.RemoveBody(body.GetID());bodies.DestroyBody(body.GetID());for(const id of staticIds){bodies.RemoveBody(id);bodies.DestroyBody(id);}J.destroy(jolt);}
 return {step,pose,reset,dispose, _refs:[constraint,tester,callbacks]};
}
