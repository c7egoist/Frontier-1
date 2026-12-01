# ThunderDrome

Select **ThunderDrome** in the Level selector, then press **Play**. This is a
separate editable browser driving level: a 20 m wide oval with 120 m straights,
progressively banked turns, grid and start/finish gantry, inner and outer
collision walls, grandstands, floodlight towers and an infield race-control
building. The coupe starts on the west straight, aimed down the track.

Controls and camera match Vector Yard: W/S or arrows drive and brake/reverse,
A/D steer, Space is handbrake, R resets, drag orbits the chase camera, and F8
switches to/from free camera. Pause freezes physics; Edit restores the
browser-draft vehicle pose. Ground, track and barriers use their original
triangle meshes as static colliders. Visual kerbs, markings, wall trim and roof
lettering are non-colliding, so paint doesn't produce bumps. Geometry and
transforms can be edited in the Outliner; collider changes take effect when
Play starts again. Levels keep separate browser drafts.

ThunderDrome uses the same Pacejka/Jolt hybrid driving simulation as Vector
Yard; it is not the complete GRIT or VehicleHMI solver. There is no lap timer,
scoring, AI racing, race rules or functioning floodlight system. See
`../TrainingArena/README.md` for the physics and its limitations.

Regenerate with `python3 Experimental/ProjectZeroEditor/ThunderDrome/Generate.py`
and rebuild with `npm --prefix Experimental/ProjectZeroEditor run build`.
Run `test:thunderdrome` for track collision/bank and browser driving checks.
