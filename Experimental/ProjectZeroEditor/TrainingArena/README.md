# Vector Yard driving arena

Select **Training · Vector Yard** in Level and press **Play**. W/S or Up/Down
accelerate and brake/reverse; A/D or Left/Right steer; Space applies the
handbrake; R or the HUD button resets the car. On-screen controls are also
available. Pause freezes the simulation, and Edit restores the authored scene.

In Play or Pause, drag to orbit the chase camera and use the wheel to zoom.
Select **Free camera** or press F8 to detach it: drag to look, use WASD or
arrows to fly, Q/E to descend/ascend, Shift for faster movement, and the wheel
to adjust flight speed. Vehicle controls are isolated while free camera is
active. Select **Chase** or press F8 again to follow the car.

The pad includes a slalom, ramp, gates, parking pocket and perimeter barrier.
Original obstacle geometry and edited transforms are captured as static Jolt
triangle colliders when Play begins; changes during Play take effect next run.
Tyre and rim triangles are temporarily separated so the visual wheels spin,
steer and follow suspension travel; Edit restores the unmodified mesh.
The pad and other arena surfaces receive directional sun shadows from the
vehicle and obstacles in both Edit and Play. The sun uses a 2048² shadow map
for this 130 m level; its limited resolution can soften small, distant shadows.

## ControlVehicle sockets and physics provenance

The historical [VehicleHMI prototype](https://github.com/SultanAladin/Frontier/tree/arena/e9bd7db5-frontier/Experimental/VehicleHmiPrototype/Source)
(branch `arena/e9bd7db5-frontier`, commit
`6afb6f00b5f25c45f7cda92c7da65b64845768f3`) records ControlVehicle socket
coordinates from `ControlVehicle.blend`. In its model-origin frame (+X forward,
+Y left, +Z up), `AxleMount_FL/FR/RL/RR` are `[1.7274, ±1.0475, .0914]`
front and `[-1.6686, ±1.0475, .0914]` rear; corresponding
`SuspensionMount_FL/FR/RL/RR` have the same X/Y and Z `.6436` metres. Plus Y
is left. The native `ControlVehicleSurfaceDecoder.cpp` also uses the axle
positions. `ControlVehicleSockets.js` preserves these source coordinates and
converts them into the training car's ground-based, 0.78-scaled frame; the
Jolt suspension attachment points and wheel visual pivots use them. The HMI
sheets also specify 1300 kg, tyre radius `.50855` m, width `.39580` m, and a
2 Hz / 0.6 damping-ratio strut. Tyre dimensions scale with the displayed car.
This establishes the Frontier ControlVehicle coordinates, not the transforms
of GRIT's unavailable Unreal asset.

**The full VehicleHMI solver is not integrated.** The demo has its own 480 Hz
custom vehicle dynamics, transient-slip MF6.1 tyres, suspension/carcass and
optional FEM/shell/XPBD tyre models, powertrain and aero; it handles a
particular analytic course and simplified obstacles, with Jolt providing a
collision proxy and loose bodies. Vector Yard instead uses authored and edited
triangle-mesh collision in Jolt. Directly swapping the HMI solver in without
adapting its coordinate systems, contact normals, suspension raycasts and
chassis collision would break those collisions. A faithful integration needs
that adapter and validation against HMI telemetry. The historical source
repository advertises no license; its solver source has not been copied here.

`DrivePhysics.js` uses Jolt for the chassis, collision contacts, suspension,
engine and automatic transmission, and applies **signed** Pacejka-derived tyre
forces directly at each wheel contact. Wheel angular speed receives the
opposite traction torque; rolling resistance and body drag oppose motion.
The zero-camber tyre force terms are adapted from the GRIT spec-sheet model in
`GritVehicleModel.js`. Unlike the previous implementation, Jolt's tangential
tyre constraint is disabled instead of using those forces as impulse caps.
Wheel contact and forces are updated in 1/480 s substeps (four per 1/120 s
simulation step).

This is still a **hybrid approximation**, not a port of the original GRIT or
HMI solver. It uses Jolt's linear suspension and drivetrain, a box chassis,
and a zero-camber tyre model; it lacks the full HMI carcass, thermal/wear,
self-aligning torque, progressive struts and aerodynamic downforce. The HMI's
1.35× normal-load combined-force cap, low-speed contact damping and relaxation
lengths are adapted for stability. A 0.5 m/s minimum relaxation speed prevents
stored slip from producing persistent forces at a standstill, and individual
normal loads are capped at 16 kN. The Jolt anti-roll bars use 8 kN/m rather
than HMI's 80 kN/m because the suspension solvers differ. The previous
side-slip steering intervention and Jolt's pitch/roll limit are disabled; the
speed-sensitive rack response and Ackermann geometry remain. These choices are
not validated telemetry or a claim of real-world accuracy. Checkpoints,
scoring and gamepad support are not implemented.

The WASM is embedded in the standalone editor. Simulation catch-up is capped
when the browser stalls, so slow devices may run slower than real time. The
renderer is Three.js, not Vulkan. Regenerate the arena with
`python3 Experimental/ProjectZeroEditor/TrainingArena/Generate.py`, then run
`npm --prefix Experimental/ProjectZeroEditor run build`. Relevant checks are
`test:grit-vehicle-model`, `test:pacejka-drive`, `test:drive-physics`, `test:arena-collision`,
`test:training-drive`, `test:drive-camera`, and `test:lobby-asset-editing`.
