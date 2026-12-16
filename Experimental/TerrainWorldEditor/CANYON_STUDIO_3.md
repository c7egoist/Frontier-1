# Rock Studio 3.0 — Realistic Canyons, Drivable Paths & Tunnels

Built on the cloned Terrain Editor workspace (`Experimental/TerrainWorldEditor`,
from `egoistinbox-hue/Frontier@arena/f490d972-frontier`, commit `40ba7d78`).
The top nav's old **RockFormation 2.0** workspace is now **Rock Studio 3.0**,
and the **3D Landscape** workspace gains canyon/path/tunnel authoring.

## Run it

```bash
# from repo root — any static server works (ES modules need http, not file://)
python3 -m http.server 8124 --bind 0.0.0.0
# Editor:        http://localhost:8124/Experimental/TerrainWorldEditor/
# Playable scene:http://localhost:8124/Experimental/TerrainWorldEditor/CanyonStudio3D.html?preset=zion-canyon

node Experimental/TerrainWorldEditor/CanyonStudio3Validation.mjs        # Studio 3.0 (63 checks)
node Experimental/TerrainWorldEditor/TerrainWorldValidation.mjs         # original 45 suites (regression)
node Experimental/UtahCliffs/tests/logic.test.mjs                       # Utah routes (needs three in node_modules, see file header)
```

## In the editor (3D Landscape workspace)

1. **Canyon 3.0 stage bar** (under the 12-landform bar): pick a preset →
   **Build Canyon + Roads + Trail + Tunnel**. This stacks, in order:
   stratified `canyons`/`slot_canyon` landform (full-terrain, azimuth 0°) →
   canyon-floor **vehicle road** → riverbank **animal trail** (both auto-traced
   along the gorge bottom by a land-mask-aware valley trace) → south rim road →
   **switchback animal climb** → **tunnel bore** through the rim spur.
   Re-building replaces the previously tagged Studio 3.0 layers.
2. **Inspector → Canyon 3.0 tab**: live sliders for canyon depth / strata beds /
   floor width / meander / fluting / overhang, vehicle & trail corridor widths
   and max grades, tunnel width & clearance — all drive the built layers live,
   plus a readout of the exported traversable data (length, max %, widths).
3. **Quick-add / spline modes**: `Drivable Vehicle Path` (12% max grade, wide
   flat core, cut-&-fill to the clamped profile), `Animal Trail` (30%, gentle
   ground-hugging blend), `Tunnel Bore` (volumetric arched bore; knot Y is the
   centreline, floor = Y − 0.38·amount, crown = Y + amount), and an upgraded
   `Canyon` spline carve using the cliff-bench profile (talus apron → hard-bed
   risers → bench treads). Select any such spline → **Spline & Gizmo** tab shows
   its surface type, max grade, traversed width and travel-by info.
4. **Baked mesh / OBJ / STL export** includes dirt-road & pale-trail surface
   tinting carved into the heightfield, the tunnel floor ribbon (twin tyre
   bands) and sandstone portal pillars/lintel.
5. **▶ Drive Canyon 3.0** (top nav or stage bar) opens the playable scene
   with the same preset.

## Path & tunnel data contract (for C++ engine / animal AI)

`EvaluateTerrainRegion` now exports, on `Region.runtime`:

- **`traversablePaths`** — one record per `path`/`trail` spline layer:
  `{ id, name, surfaceType, widthM, maxGrade, maxAbsGrade, lengthM, travelBy,
    vehicleSpeedKmh, grip, minY, maxY, start, end, samples[] }` where each sample
  is `{ x, z, y, grade, distM }` with **y already grade-clamped** to `maxGrade`
  (forward/backward slope-limiting in `GradePathProfile`).
- **`tunnels`** — `{ id, name, widthM, clearanceM, lengthM, maxAbsGrade,
  floorPath, samples[], portals[2] }`; portals carry `floorY` + outward `yawRad`.
  `vehicleClear` (≥6 m) / `animalClear` (≥4 m) flags included.
- **`pathChannel` / `pathKind`** grids for surface tinting & queries
  (kind 1 = vehicle road, 2 = animal trail).

Surface catalogue (`PATH_SURFACE_TYPES` in `Engine/CanyonPathTunnelStudio3.js`):
`vehicle_road` 12% · `two_track` 16% · `animal_trail` 30% · `switchback` 24% ·
`canyon_wash` 14% · `tunnel_road` 6% — each with `travelBy`, speeds and grip.
Animal gait speed comes from `AnimalSpeedKmhAt(surface, grade)` (trot on the
flat, walk uphill). `CreatePathNetwork` adds nearest-path queries and an
endpoint connectivity graph (`links`: path endpoint → other path at `alongM`)
for navigation graphs.

## Canyon presets (shared editor ↔ playable scene)

| Preset | Canyon | Paths | Tunnel |
|---|---|---|---|
| `grand-canyon` | 215 m deep, 95 m floor, 6 strata, inner gorge + river, side tributary, temple mesas | floor road, river trail, S/N rim roads, switchback, lookout trail | 13 m clearance bore through south-rim spur |
| `slot-canyon` | 92 m deep, 9 m wash, fluted overhang walls | wash track + river trail (both in the slot) | none (correctly — too narrow) |
| `zion-canyon` | 262 m deep, 52 m floor, 7 strata, side canyon | as grand, longer switchbacks | 14 m spur tunnel |
| `box-mesa` | 152 m deep, headwall amphitheatre closes the east end | floor road ends at the headwall base | 13 m spur tunnel on the south rim road |

The playable scene (`CanyonStudio3D.html/.js`) builds the same preset as an
analytic heightfield (`CreateCanyonHeightfield`: centreline + talus/cliff-bench
cross-section + inner gorge + tributary + stratified mesas), carves the graded
path network into the drivable surface, adds a strata-banded tunnel ridge with
portal frames and ceiling lamps, scattered talus boulders, a player vehicle
(WASD, slope power loss, airborne off edges, tunnel-wall clamping, headlights)
and animal agents (deer/ram/goat) that walk trails, switchbacks and even the
tunnel walk at grade-derived gait speeds. Cameras: chase → animal → free orbit
(key `C`); minimap shows the whole path/tunnel network.

## Key files

- `Engine/CanyonPathTunnelStudio3.js` — pure engine: bench profile, canyon
  heightfield, path grading/network, tunnels, presets, JSON export
  (`ExportCanyonStudioSceneJson`).
- `Engine/TerrainLayerStack.js` — `path`/`trail` spline evaluation + grading,
  bench-profiled `canyon` spline, runtime `traversablePaths`/`tunnels`,
  mesh tinting, tunnel floor ribbon + portal frames.
- `TerrainWorldEditor.js` / `index.html` — stage bar, preset builder,
  Canyon 3.0 inspector tab, spline traversability card.
- `CanyonStudio3D.html/.js` — playable scene (reuses UtahCliffs' three.js).
- `CanyonStudio3Validation.mjs` — headless checks for all of the above.
