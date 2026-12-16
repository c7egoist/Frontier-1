# Rock Studio 3.0 — built with the workspace's own tools

Everything here is composed from the Terrain Editor's **native layers** —
the same landform primitives, splines and Pure-SDF rock layers you build
with by hand in the 3D Landscape / Rock Formation workspaces. No custom
terrain generators, no side demos.

## Run

```bash
python3 -m http.server 8000 --bind 0.0.0.0   # from repo root
# Terrain Editor (3D Landscape, Grand Canyon demo region is pre-built):
#   http://localhost:8000/Experimental/TerrainWorldEditor/index.html?ws=3d
# Studio 3.0 tab directly:
#   http://localhost:8000/Experimental/TerrainWorldEditor/index.html?ws=3d&itab=canyon3

node Experimental/TerrainWorldEditor/tests/rock-studio-3.test.mjs   # native-only verification
node Experimental/TerrainWorldEditor/TerrainWorldValidation.mjs     # full 45-suite regression
```

Open **Terrain 02 · Grand Canyon** in 3D Landscape (`2` key / region tabs):
the demo region now ships as a full native composition —
`canyons` landform + canyon/river splines + grade rim road & floor trail +
arch3d natural bridge + tunnel road & bore + three Pure-SDF rim rocks,
with road/trail/tunnel knot elevations graded (20% / 18% / 14%).

## The four systems, in native tools

| Request | Native workspace tool used |
|---|---|
| **Realistic canyons** | `landform_primitive` archetypes `canyons` (terraced strata biome), `flat_mesa`, `stepped_butte`, `slot_canyon` (true-3D overhang walls) + `canyon` spline carve + `river` spline in the floor |
| **Rock formations** | landform primitives above + `arch3d` spline spans (natural arch / rock bridge) + `rock_formation` Pure-SDF fractured layers (hoodoo tower, cracked monolith, desert fin, balanced rock…) |
| **Paths animals & players drive on** | `grade` splines — the workspace's cut-&-fill spline: knot elevations (Y-gizmo) flatten the ribbon. Tagged `pathKind` = `road` / `trail` / `tunnel-road` (metadata only) and exported as `frontier-pathnetwork@1` (centrelines, widths, grip, agent routes, junctions) |
| **Tunnels** | `tunnel` spline — the native volumetric bore (arched roof, flat floor). Paired with a `tunnel-road` grade spline on the same line; clearance = 1.38 × arch height (`amount`), portals recorded in the export |

## Studio 3.0 tab (`?itab=canyon3`)

- **Apply canyon presets** — appends native layer compositions to the active
  region (undoable, fully editable afterwards):
  *Grand Staircase Canyon*, *Mesa Tunnel Road*, *Slot Canyon + Tunnel*.
  (`Engine/RockStudio3/WorkspacePresets.js` — plain `CreateTerrainLayer` calls.)
- **Place formations** — flat mesa / stepped butte / 3D slot canyon /
  canyon basin (landforms), natural arch / rock bridge (arch3d spline),
  hoodoo tower / monolith / desert fin / balanced rock (SDF rock layers).
- **Add paths** — grade-spline road / animal trail / tunnel road, knot
  elevations flattened onto the sampled surface; live length + knot-grade
  list; **Export PathNetwork .JSON**.
- **Add tunnel bore** — tunnel spline through the region centre.

## Files

```
Engine/RockStudio3/
  WorkspacePresets.js   native-layer preset compositions (CreateTerrainLayer only)
  PathNetwork.js        metadata: measure/export native grade+tunnel splines (no terrain gen)
Engine/TerrainLayerStack.js
  spline defaults       pathKind/tunnelId metadata passthrough
  SeedThreeDemoTerrains Terrain 02 Grand Canyon = full Studio 3.0 native stack,
                        grades clamped from evaluated heights
TerrainWorldEditor.js   Studio 3.0 inspector tab (native calls only)
tests/rock-studio-3.test.mjs
  Whitelist-checks that every preset/demo layer is a native type+mode,
  evaluates+meshes the demo (incl. volumetric bricks), exports its network.
```

Utah Cliffs (`Experimental/UtahCliffs`, `python3 serve.py`) is the separate
playable proof of the same canyon/paths/tunnels/formations systems.
