# Frontier — Zone 2: Utah Cliffs (HTML level prototype)

> **Studio 3.0 update:** this level is now the playable proof for the Terrain
> Editor's Rock Studio 3.0 systems — see the **Studio 3.0 additions** section
> below and `../TerrainWorldEditor/ROCK_STUDIO_3.md`.

A drivable Utah-desert cliff level, built with the same HTML-first workflow as
Deadwood. The playable route: climb **Serpent Mesa**, cross a **narrow neck
cliff** to the **Trident Hub**, out the West Neck to **Sunrise Mesa**, back,
then east to **Arch Mesa**, where the road splits at a **Y-junction** — take
the **upper** branch over a rock **bridge deck** to **Eagle Perch**, descend
to the canyon floor on the far side, and come home **under the Grand Arch**.
(The lower Y branch also drops under that same bridge — over and under are
both real.)

## Run

```bash
cd Experimental/UtahCliffs
python3 serve.py          # port 8126, caching disabled
node tests/logic.test.mjs # level-design verification (topology, drivability, Studio 3.0)
```

## Level design

**Pillar: you drive ON the cliffs, not between them.** The canyon floor is
the punishment, not the track — falling off a neck means a long drive to a
climb to get back up.

```
                 Twin Sentinels (deco)
        Sunrise Mesa ══╲                ╔═ Eagle Perch (37 m)
        (23 m)          ╲ West Neck    ╱  ║ over the BRIDGE
             ╲           ╲            ╱   ║
              ═══ Trident Hub ══ East Neck ═ Arch Mesa (30 m)
                    (24 m)              Y-JUNCTION ║
                   ╱                            ║ lower branch
            North Neck (5.5 m)                  ║ dives UNDER
                  ╱                             ║ the bridge
           Serpent Mesa (17 m)                  ▽
              ╱ switchback climb          canyon floor
        Canyon Mouth (start/finish) ══ under the GRAND ARCH ══╝
```

| Feature | Design intent |
|---|---|
| **Trident Hub + 3 narrow necks** | One small cliff-top hub joined to three mesas by 5.5–6 m wide neck cliffs, air on both sides. The "narrow cliff connecting 3 cliffs": a single choke point the whole level routes through, twice. |
| **Y-junction (Arch Mesa)** | The cliff road forks: upper branch climbs onto a rock **bridge deck** to Eagle Perch (37 m, the level's high point); lower branch switchbacks **underneath the same deck** (34 m of clearance) to the floor. Route choice with height as the reward. |
| **Serpent Climb / Perch Descent** | Switchback cliff roads carved into the mesa faces — the only ways up and down, so the floor is never a shortcut. |
| **Grand Arch** | Landmark + driving moment: the home-run road passes through a 34 m natural arch. A second scenic arch sits on the Arch Mesa skyline. |
| **Terraced strata cliffs** | Mesa profiles are quantised into ledges and coloured in sandstone strata bands (cream/rust/brown), so cliffs read as layered Utah rock, not cones. |
| **Hoodoos & deco buttes** | Stacked-cylinder hoodoo towers and three road-less mesas (The Watcher, Twin Sentinels, Far Butte) give the floor and skyline depth. |

## Low-poly modelling method

- **One analytic heightfield** `H(x,z) = max/mix(canyon floor dunes + terraced
  mesa plateaus, carved road ribbons)`. Roads *carve*: dead flat at design
  height across their width (checked: max grade ≤ ~20% everywhere, mesas
  never poke through), 9 m shoulder blending to natural ground — the shoulder
  is the causeway skirt above the canyon and the cut bench across a flank.
- **Terrain mesh**: 180×180 grid, deterministic XZ jitter, flat shading,
  per-vertex strata/slope/track colours. The visible surface *is* the
  drivable surface (`surfaceHeight`), so collision can never disagree with
  the visuals.
- **Bridge deck**: the single exception — flat-shaded box-segment deck on
  rock pillars with an arch beneath. `surfaceAt(x, z, refY)` picks the
  candidate (heightfield or deck) just below the vehicle's current height,
  which is exactly what lets you drive **over** and **under** it.
- **Arches**: extruded low-poly profiles with punched openings (7-segment
  arcs). **Hoodoos**: stacked shrinking cylinders with banded materials.
  **Boulders/shrubs**: detail-0 icosahedra and cones, scattered off-road by
  the same road-distance query the physics uses.

## Verified by tests (`tests/logic.test.mjs`)

Y-junction topology, hub↔3 mesas connectivity, neck widths ≤ 6 m, plateau
heights, every route centreline on-ribbon with drivable grades, bridge
over/under surface selection, upper-branch→deck→perch continuity, Grand Arch
astride the road, all 10 checkpoints reachable, spawn on-road.


## Studio 3.0 additions (canyon · formations · paths · tunnels)

- **Realistic canyon** — a meandering canyon is carved across the southern
  bench (`CANYON` in `src/Terrain.js`): raised rim bench, terraced
  cliff/bench strata walls, talus aprons and a pale dry-wash floor, with a
  narrow slot **tributary** climbing the Serpent Mesa flank. Roads crossing
  it stay drivable causeways (ribbons carve over the channel).
- **Serpent Tunnel** — a `tunnel-road` path runs straight through Serpent
  Mesa; where the mesa buries it (>5 m cover) an extruded arch-ring **tube
  with portals, marker stones and crown lamps** roofs the road ribbon
  (`buildTunnels`). Clearance 6.1 m. The switchback climb remains as the
  open-air alternative — tunnel or climb, your call.
- **Canyon Mouth arch tunnel** — the approach road passes through a short
  rock-fin bore (clearance 5.4 m) right at spawn.
- **Paths for animals and players** — every route now carries
  `kind/surface/grip`: roads (vehicles), the tunnel road (paved, best grip,
  bore speed advisory), and three narrow **animal trails** (canyon floor
  wash, canyon rim bench, Serpent summit). `roadAt()` reports kind/grip and
  the vehicle physics uses them.
- **Bison herds** (`src/Animals.js`) — seven low-poly bison walk the trail
  network at animal speed with lateral offset, slope pitch/roll, trot-leg
  swing and deterministic graze pauses. Green dashed trails on the minimap.
- **Rock formations** (`buildRockFormations`) — fin wall, balanced rock,
  mushroom rock, spire cluster, slot-canyon walls and a hoodoo cluster,
  all placed clear of every path (test-verified).

Verified by the Studio 3.0 block in `tests/logic.test.mjs`: canyon rim/floor
relief and terraced mid-wall, trail kinds + sampler reporting, tunnel
clearance/bore burial/end-to-end continuity, formation off-path checks.
