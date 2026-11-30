// GRIT source-only history, 984dfbb02de6355352da43c07cf8708f80b4acc1:
// TireSpecifications.h (editable spec-sheet defaults), VehicleSolver.cpp
// (pure/combined MF terms and steering), and drivetrain/axle specifications.
// The zero-camber force terms are used directly by the training tyre model.
// That model is not the original GRIT Chaos contact/slip solver.
const clamp=(v,lo,hi)=>Math.max(lo,Math.min(hi,v));
const magic=(b,c,d,e,s)=>{const x=b*s;return d*Math.sin(c*Math.atan(x-e*(x-Math.atan(x))));};

/** Zero-camber GRIT spec-sheet MF forces (N), with combined-slip weights. */
export function gritTireForces(loadN, slipRatio, slipAngle) {
 if(!Number.isFinite(loadN)||loadN<=0||!Number.isFinite(slipRatio)||!Number.isFinite(slipAngle))return [0,0];
 const fz=loadN/1000, df=(fz-5)/5;
 const k=clamp(slipRatio,-.92,1.5),a=clamp(slipAngle,-1.3,1.3);
 const peakX=(1.6-.03*df)*1.2*fz, peakY=(1.85-.06*df)*1.3*fz;
 const dx=peakX*Math.max(1-.08*Math.abs(df),.6),dy=peakY*Math.max(1-.12*Math.abs(df),.6);
 const cx=1.55*1.2,cy=1.45*1.3;
 const stiffnessX=Math.max(0,(18+20*df)*1.2*fz),stiffnessY=Math.max(0,(18+10*df)*1.3*fz);
 const bx=stiffnessX/Math.max(cx*dx,1e-8),by=stiffnessY/Math.max(cy*dy,1e-8);
 const ex=clamp((-.1-.15*df+.005*df*df)*1.2*(1-.03*Math.sign(k)),-1,1);
 const ey=clamp((-1.2-.5*df)*1.3*(1-.2*Math.sign(a)),-1,1);
 // Combined weights use the uncorrected peak terms, as in GRIT's solver.
 const ks=k/Math.max(stiffnessX,1e-8),as=Math.tan(a)/Math.max(stiffnessY,1e-8);
 const gx=Math.cos(Math.atan(12*as));
 const gy=Math.cos(.75*Math.atan(5*Math.cos(Math.atan(4*a))*ks*Math.hypot(ks,as)));
 return [magic(bx,cx,dx,ex,k)*gx*1000,magic(by,cy,dy,ey,a)*gy*1000];
}

// GRIT's speed-sensitive steering and rate limit, in normalized rack units.
export function gritSteering(current, target, speedMS, dt) {
 const t=clamp((Math.abs(speedMS)*3.6-30)/120,0,1),smooth=t*t*(3-2*t);
 const desired=clamp(target,-1,1)*(1-.6*smooth);
 const damping=.05+.20*clamp(Math.abs(speedMS)*3.6/150,0,1);
 const damped=current+(desired-current)*(1-damping);
 return current+clamp(damped-current,-(90/35)*dt,(90/35)*dt);
}
export function ackermannAngles(rack,wheelbase,halfTrack,maxAngle=35*Math.PI/180) {
 const angle=Math.abs(rack)*maxAngle;if(angle<1e-8)return [0,0];
 const radius=wheelbase/Math.tan(angle),inner=Math.atan(wheelbase/Math.max(radius-halfTrack,.001)),outer=Math.atan(wheelbase/(radius+halfTrack));
 // Local +X is screen/driver left; negative rack input turns left.
 return rack<0?[inner,outer]:[outer,inner];
}
export const GRIT_ENGINE_CURVE = [[800,234],[1000,270],[1500,322],[2000,374],[2500,408],[3000,442],[3500,463],[4000,483],[4500,496],[5000,509],[5400,517],[5800,520],[6200,518],[6500,515],[7000,505],[7500,490],[8000,468],[8500,442]];
