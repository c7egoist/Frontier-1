# AutoSpace lobby source transfer

The three snapshots come from `eosclient0005-crypto/Frontier-`, branch
`arena/1552dd30-frontier`, commit `a0ff5faa3996f16c6c7e8213c319572268396ac0`.
Their authoritative population functions are `Projects/AutoSpace/Source/Levels/Lobby1CycloramaLevel.cpp`,
`Lobby2ForestStageLevel.cpp`, and `Lobby3RacingGarageLevel.cpp`. These files and
`StudioProceduralSurface.cpp`, the ControlVehicle decoder and the three vehicle
facets are byte-identical in the current checkout. The current builder helper
adds mobility fields but has the same geometry/aim calculations.

`ExportAutoSpace.cpp` calls those functions and records their actual geometry,
material-slot assignments, authored corner normals, UVs, translations,
hierarchy, cameras, lights, emitter definitions and camera presets. The gzip
files contain 100 bytes per triangle: three corners of eight little-endian
float32 values (position, normal, UV), followed by one uint32 material slot.
The JSON files contain source metadata, material colours and transforms. They
are embedded in the standalone editor on build; no network request is required.

The browser is a **preview**, not the native engine: it uses Three.js materials
and approximate spotlights, not the native area/IES renderer, GI or reflection
pipeline. Native particle simulation and some light/camera controls are not
connected. Thus source geometry and placement are preserved, but rendering is
not pixel-identical to the source branch's Vulkan proofs. Edits are local browser
drafts and do not change native level files.

To regenerate with a built native engine, create a temporary root containing
`Experimental/Shared/Shapes/ControlVehicle{Body,Rim,Tyre}.face` copied from
`Experimental/Shared/Models/ControlVehicle{Body,Rim,Tyre}.facet` (the native
FCT1 decoder currently looks for `.face`). Compile this file together with
`StudioProceduralSurface.cpp`, `StudioLobbyWorldBuilder.cpp`, the three level
files and `LobbyPolicy.cpp`, linked to `FrontierEngine` with include paths for
the repository and `Projects/AutoSpace`. Run the exporter once for each integer
1–3: `export N TEMP_ROOT OUTPUT_PREFIX`, then gzip `OUTPUT_PREFIX.bin` and copy
it and `OUTPUT_PREFIX.json` into this folder. `CheckLobbyData.mjs` validates the
pack layout, material ranges, hierarchy and source triangle totals.
