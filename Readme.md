# Frontier-1

Continued from the Frontier "SDF Terrain Studio" work — cloned into this
repository from
[`egoistinbox-hue/Frontier` branch `arena/f490d972-frontier`](https://github.com/egoistinbox-hue/Frontier/tree/arena%2Ff490d972-frontier)
(commit `40ba7d7`).

**Rock Studio 3.0** extends the Terrain Editor workspace (3D Landscape +
Rock Formation) using **only the workspace's native tools** — landform
primitives, canyon/river/grade/arch3d/tunnel splines and Pure-SDF rock
layers — to build realistic canyons, rock formations, drivable/walkable
path networks (animals walk them, players drive them) and tunnels. No
separate terrain generators.

## What's here

| Path | What |
|---|---|
| `Experimental/TerrainWorldEditor/` | **SDF Terrain Studio** — 3D Landscape + Rock Formation workspaces with the **Studio 3.0** tab. The Grand Canyon demo region (Terrain 02) ships pre-composed from native layers. See `ROCK_STUDIO_3.md` in that folder. |
| `Experimental/UtahCliffs/` | Playable Utah cliffs (`python3 serve.py`, port 8126) with the generated canyon, Serpent Tunnel, trails/bison and rock formations. |

> **Provenance note:** the source branch is a ~619 MB / 3,955-file engine
> tree (mostly binary `.glb/.png/.bin/.solidarc` assets). This repo clones
> the complete Terrain Editor + Utah Cliffs source code and leaves the
> binary engine blobs upstream. To fetch the rest:
>
> ```bash
> git remote add source https://github.com/egoistinbox-hue/Frontier.git
> git fetch source arena/f490d972-frontier
> git checkout source/arena/f490d972-frontier -- Engine Content Automation
> ```

## Run it

```bash
python3 -m http.server 8000 --bind 0.0.0.0   # from repo root
```

- **Terrain Editor:** `http://localhost:8000/Experimental/TerrainWorldEditor/index.html?ws=3d`
  — open Terrain 02 · Grand Canyon (canyon, river, arch bridge, tunnel
  road + bore, rim rocks already composed), or use the **Studio 3.0**
  inspector tab (`&itab=canyon3`) to apply canyon presets, place
  formations, add grade-spline roads/trails/tunnels and export the
  PathNetwork JSON.

## Verify

```bash
node Experimental/TerrainWorldEditor/tests/rock-studio-3.test.mjs  # native-only whitelist + mesh + export
node Experimental/TerrainWorldEditor/TerrainWorldValidation.mjs    # 45/45 suites
```

Details: [`Experimental/TerrainWorldEditor/ROCK_STUDIO_3.md`](Experimental/TerrainWorldEditor/ROCK_STUDIO_3.md).
