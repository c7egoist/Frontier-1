// ControlVehicle socket coordinates in the model-origin frame (+X forward,
// +Y left, +Z up), from VehicleHmiPrototype/Source/VehicleSpecification.js:
// SultanAladin/Frontier branch arena/e9bd7db5-frontier, commit 6afb6f0… .
// The training mesh is the 0.78-scaled Racing Garage instance of that model.
export const CONTROL_VEHICLE_SOCKETS = Object.freeze({
 axle: Object.freeze([[1.7274,1.0475,.0914],[1.7274,-1.0475,.0914],[-1.6686,1.0475,.0914],[-1.6686,-1.0475,.0914]]),
 suspension: Object.freeze([[1.7274,1.0475,.6436],[1.7274,-1.0475,.6436],[-1.6686,1.0475,.6436],[-1.6686,-1.0475,.6436]]),
 rearWing: Object.freeze([-2.9822,0,.8367]),
 primaryPlate: Object.freeze([2.9842,0,.1006]),
 secondaryPlate: Object.freeze([-2.9906,0,.2628]),
});
export const CONTROL_SCALE=.78, CONTROL_TYRE_RADIUS=.50855, CONTROL_TYRE_WIDTH=.39580;
// Decoder's rebasing from authored Z to the resting, ground-based mesh.
export const CONTROL_GROUND_LIFT=.53-.11285;
export const CONTROL_STATIC_STRUT=(.6436-.0914)*CONTROL_SCALE;
// [authored forward,left,up] -> local driving [left,up,forward].
export function controlSocketLocal(socket) {return [socket[1]*CONTROL_SCALE,(socket[2]+CONTROL_GROUND_LIFT)*CONTROL_SCALE,socket[0]*CONTROL_SCALE];}
