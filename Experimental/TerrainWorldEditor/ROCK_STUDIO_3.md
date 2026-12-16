# Rock Studio 3.0 — Realistic Canyons · Rock Formations · Paths · Tunnels

The Terrain Editor workspace (**3D Landscape** + **Rock Formation** studios)
gains a **Studio 3.0** inspector tab (`?ws=3d&itab=canyon3`) that turns the
existing spline/landform tools into finished, travelable places.

## Run

```bash
# from repo root — any static server works (ES modules need http, not file://)
python3 -m http.server 8000 --bind 0.0.0.0
# Terrain Editor:  http://localhost:8000/Experimental/TerrainWorldEditor/index.html?ws=3d&itab=canyon3
# Playable proof:  http://localhost:8000/Experimental/UtahCliffs/index.html

node Experimental/TerrainWorldEditor/tests/rock-studio-3.test.mjs   # Studio 3.0 tests
node Experimental/TerrainWorldEditor/TerrainWorldValidation.mjs     # full 45-suite regression
```

## What's new

### 1. Realistic canyons (`Engine/CanyonPaths3/CanyonProfile.js`)
`canyon_realistic` splines carve a true canyon cross-section instead of a
smooth bowl: flat wash floor → convex **talus apron** → **terraced
cliff/bench strata wall** (quantised ledges) → rim. Profiles:
`grand` (wide, 6–7 ledges), `redrock`, `box`, `badlands`, and `slot`
(hairline floor, near-vertical faceted walls). One-click scenes:

| Preset | Built from |
|---|---|
| **Grand Staircase Canyon** | `canyon_realistic` gorge + floor river + rim **road** + floor **animal trail** + `arch3d` natural bridge + mesa/butte/fin/hoodoo formations |
| **Slot Canyon + Headwall Tunnel** | `slot` canyon + floor trail + headwall mesa + **tunnel bore** with road |
| **Mesa Tunnel Road** | mesa formation + graded **tunnel road** + coaxial bore + rim animal trail |

Swap profile/steps/crispness per spline layer in the Spline & Gizmo tab
(`canyonProfile`, `strataSteps`, `cliffCrispness`, `talusFrac`, `talusH`,
`floorHalfFrac`).

### 2. Rock formations (`Engine/CanyonPaths3/RockFormations3.js`)
10-type library, placed from the Studio 3.0 tab at sensible spots:
- **Heightfield** (becomes terrain you can drive/walk on): mesa, butte,
  hoodoo, spire, fin wall, amphitheatre — `formation_heightfield` layers.
- **Mesh**: natural arch + rock bridge (`arch3d` volumetric spans — pass
  under/over), balanced rock + mushroom rock (Pure-SDF fractured layers).

### 3. Paths animals and players drive on (`Engine/CanyonPaths3/PathNetwork.js`)
`path` splines are dead-flat **grade-limited** ribbons (packed-earth tread
tint in the mesh) with a traveller identity (`pathKind`):
- `road` — vehicles at speed, herds may cross (grip 8.5)
- `trail` — narrow animal tread, slow vehicles allowed (grip 6.0)
- `tunnel-road` — paved bore floor (grip 9.5, bore speed advisory)

Every path is grade-checked (roads ≤ 30%, trails ≤ 24%, tunnel roads ≤ 18%);
the tab lists lengths/grades live. **Export PathNetwork .JSON** downloads a
`frontier-pathnetwork@1` document: centrelines, widths, surfaces, grips,
agent routes (who travels where, at what speed/offset), junction
connections, and tunnel records — load it in-game verbatim. The Utah Cliffs
demo ships the same idea as live data (`ROUTES` with `kind`).

### 4. Tunnels
`tunnel` splines bore a true volumetric arch (flat floor, elliptical crown)
through mesas in the raymarched SDF + watertight mesh. Pair a bore with a
`tunnel-road` path on the same line and the network records portals +
**clearance = 1.38 × arch height** (floor is at centreY − 0.38·archH, crown
at centreY + archH — see `TunnelSegSdf3D` in TerrainLayerStack). The tab
warns when clearance fails vehicles (aim ≥ 4.2 m) or animals (≥ 2.3 m).

## Architecture

```
Engine/CanyonPaths3/
  CanyonProfile.js          terraced/slot profiles, grade limiting, resampling (pure)
  RockFormations3.js        formation library + heightfield sampler (pure)
  PathNetwork.js            frontier-pathnetwork@1: paths, tunnels, agents, export (pure)
  RealisticCanyonPresets.js one-click scenes → editor layers + network
Engine/TerrainLayerStack.js canyon_realistic + path spline modes,
                            formation_heightfield evaluation, path tread tint
TerrainWorldEditor.js       Studio 3.0 inspector tab (presets/place/export)
```

## Utah Cliffs playable proof (`Experimental/UtahCliffs`)
The same four systems, drivable today:
- **Realistic canyon** carved across the southern bench (terraced walls,
  talus, wash) with a slot tributary up the Serpent flank.
- **Serpent Tunnel** — tube + portals bored through Serpent Mesa over the
  tunnel road (shortcut vs. the switchback climb), plus the **Canyon Mouth
  arch tunnel** on the approach. Clearances 6.1 m / 5.4 m, verified.
- **Paths**: all roads carry `kind/grip/surface`; three **animal trails**
  (canyon floor wash, canyon rim, Serpent summit). A **bison herd**
  (`src/Animals.js`) walks them at animal speed with graze pauses.
- **Formations**: fin wall, balanced rock, mushroom, spire cluster,
  slot-canyon walls, hoodoo cluster — all verified off-path.

```bash
cd Experimental/UtahCliffs && python3 serve.py     # or repo-root server above
node tests/logic.test.mjs                          # 60 original + Studio 3.0 checks
```
