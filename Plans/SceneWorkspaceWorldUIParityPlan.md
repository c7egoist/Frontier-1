# Scene Workspace · World Folder 1:1 UI Parity Plan (`07302227`)

Reference commit: `https://github.com/eosclient0005-crypto/Frontier-/commit/07302227e8eca10e4f962ea4bd7de2b388ee88c7`

## Governing Rules (Zero Shortcuts)
1. **Exact Visual & Metric Fidelity**: Every C++ inspector card, layout inset, typography weight, vector glyph, curve plot, gizmo, and baking state must match the Project Zero HTML reference (`Experimental/ProjectZeroEditor/`).
2. **Dual Render Verification**: Both the HTML UI (via headless Chromium against `Experimental/ProjectZeroEditor`) and the native C++ UI (via `StandaloneInspectorsValidation` software canvas rasterizer) are rendered at matching `340px` dock geometry and inspected side-by-side (`Exhibits/Images/*Comparison*.png`). Any visual discrepancy or glyph fallback is rewritten immediately.
3. **Live Shared-Variable Interactivity**: Controls bound to the same underlying variable across cards or tabs update simultaneously on the same frame, with explicit mode-exclusion rules enforced (`Real time` vs `Day cycle` vs `Manual direction`; `KelvinTemperature` vs `RgbTint`; `DayDurationHours` vs `CycleSpeedPreset`).
4. **True Sliding `PageCarousel`**: Tab navigation renders both outgoing and incoming pages simultaneously inside a horizontal clip (`0.32s` dual-page cubic-bezier slide, `±42%` travel, animated pill rail centering with `28px` edge fades, and horizontal swipe support).

---

## Phase 1 — Shared Inspector Chrome & Sliding `PageCarousel` [COMPLETED & VERIFIED]
- **Files**: `Engine/Components/Controls/InspectorSectionPrimitives.{h,cpp}`, `Engine/Editor/Inspectors/InspectorRegistry.{h,cpp}`, `Engine/Editor/Inspectors/InspectorInstanceRegister.h`, `Engine/GeometricRaster/Atmosphere/CelestialEphemerisSolver.h`
- **Deliverables**:
  - `30px` dock horizontal inset at `>= 336px` (`InnerWidth = 280px`), `#121212` dock surface, `#202020` `25px`-radius `.property-card` (`1px #ffffff08` border, `16px` vertical gap), `14px` Light card `h3` with `#dbbd85` vector mark glyphs (`Sun`, `Sparkles`, `CelestialOrbit`, `Bake`), `46px` Light `.metric` readouts, and word-wrapped paragraph notes (`ConstructWrappedParagraph`).
  - `InspectorPageCarouselState` + `ConstructPageStrip` + `ConstructCarouselPages`: `26×26` circular `‹` / `›` steppers, `#141416` capsule rail with active `#34343a` pill & `#ececef` circular index badge, smooth rail scroll with `28px` edge fade masks, `N / M` counter, `0.32s` dual-page horizontal slide (`cubic-bezier(0.22,0.8,0.24,1)` incoming over `cubic-bezier(0.4,0,0.6,1)` outgoing), horizontal pointer-drag swipe, and live repaint invalidation in `InspectorRegistry::QueryActiveSignature()`.
  - Shared Project Zero controls: `ConstructWorldPresenceQuickControls` (`.world-quick-presence` 4-column tap grid), `ConstructSelectFieldRow`, `ConstructInteractiveTagsCard`, `ConstructInteractiveNotesCard`, and interactive `ConstructLivePlot`.

---

## Phase 2 — Sun (`env:sun`) 5-Tab Inspector 1:1 Parity [COMPLETED & VERIFIED]
- **Files**: `Engine/Editor/Inspectors/SolarInspector.{h,cpp}`, `Exhibits/StandaloneInspectorsValidation.cpp`
- **Side-by-Side Comparison Artifacts**: `Exhibits/Images/SunInspectorParity/01..06-*.png`
- **All 5 Tabs Verified 1:1 Against HTML Reference**:
  1. **Tab 1 — `Overview`**:
     - `.sun-ref-status` (`Above horizon | 34.4°` & `Day | 283° W`)
     - `.sun-ref-card` (`☼ Position` + `2 PROPS`, `Solar Orbit` + `15.50 h  283°`, interactive `360:280` isometric `SunGizmo` matching `environment-graphics.jsx` exact projection, `.sun-ref-lat` pill slider `-26.2°` synced live with Tab 4 `Latitude`)
     - `.sun-ref-facts` (`SUNRISE 05:43`, `SUNSET 18:08`, `DAYLIGHT 12.4 h` / `NOON ALT. 68.2°`, `PHASE Day`, `AIR MASS 1.77`)
     - Cardless `.direction-sliders` (`Azimuth`, `Elevation` — dragging enables `Manual direction` and clears `Real time` & `Day cycle`)
     - `Sunlight intensity` (`22.0 ×`, `"Sunlight intensity multiplier"`, interactive `0..300` `"Combined gain"` plot coupled to Tab 4 `Direct` & `Intensity`, `"0 ×"` / `"60 ×"` bounds)
     - 4-column `.world-quick-presence` (`Enabled`, mutually exclusive `Real time` / `Day cycle` / `Manual direction`)
     - Interactive `Tags` (`environment`, `sky`, `light`, `+ Add tag`) & `Notes` (`1 note`, `+ Add note`, editor)
  2. **Tab 2 — `Temperature`**:
     - `6500 K` metric, `Colour source` (`RGB tint` / `Blackbody (K)`), normalized `0..1` Planck spectrum (`380–780 nm`, `Relative power 0.906`), `1000..40000 K` `SunTemperatureControl` gradient pill (dragging switches to Kelvin while preserving `ManualRgbTint`), conditional RGB note, and dark-bezel `Sun Tint` (`#FFFFFF`, disabled in Kelvin mode).
  3. **Tab 3 — `Sun disc`**:
     - `0.53°` metric, borderless glowing `.solar-disc` directly on `#202020`, `Angular Diameter` (`0.53 deg`), `Appearance` (`Muted disc` / `Radiant glare veil`), and `Flare / glare` (`1 ×`).
  4. **Tab 4 — `Dynamic`**:
     - `Daylight cycle` (`15:30`, live running/stopped status caption, interactive 24-hour solar altitude curve synced with `Local Hours`)
     - `Dynamic settings` (`Day duration` <-> `Speed` `x1 / x8 / x30 / x100 / Custom` bidirectional sync, `Direct` synced with Tab 1 gain plot)
     - `Observer and date` (interactive 365-day `Noon elevation` curve synced with `Month` & `Day of Month`, `Latitude` synced with Tab 1, `Longitude`, `Day of Month`, `Month`, `Year`, `UTC offset`, read-only NOAA `Declination -4.49°` & `Equation of Time 11.30 min`)
  5. **Tab 5 — `Baking`**:
     - `BAKING` + `Engine bakes · the 3D viewport uses these` caption
     - Full 3-state `BakedMapCards` parity for both `Sun lighting bake` (`256 × 64` beam-over-fill LUT with `Now 34.4°` marker & `-12°..90°` ticks) and `Sun disk bake` (`192 × 192` angular sky+disc sprite with `-3°..3°` ticks):
       - **State 1 (Unbaked)**: `0` GPU uploads, disabled `Use baked image / UNAVAILABLE` tile + `Bake` + `Load image` + `Not baked · W × H`
       - **State 2 (Settings)**: `2×2` resolution preset grid (`default` amber highlight) + `RESOLUTION / FORMAT / TEXELS / SIZE / X / Y` metadata table + `Cancel` / `Bake`
       - **State 3 (Baked)**: `✓ Baked` badge + `↻` Rebake & `↓` Save buttons + axis-labeled LUT preview

---

## Phase 3 — World Folder Celestial & Sky Inspectors [COMPLETED & VERIFIED]
Following the Scene Workspace `World` Outliner hierarchy (`00-scene-workspace-sun.png`), apply the identical HTML capture -> C++ `ConstructCarouselPages` + `BakedMapCards` -> side-by-side PNG verification loop to:
1. **`Atmosphere` (`AtmosphereInspector.{h,cpp}`)** — **[COMPLETED & VERIFIED]** (`Exhibits/Images/AtmosphereInspectorParity/01..07-*.png`):
   - **Tab 1 — `Overview`**: `.mp-duo` (`Visibility 3.1 km` with `< 5 km` red alert / `>= 5 km` green eye badge + `Sky light 1.00 ×` synced with Tab 4), interactive `.sk-hero` Sky Study (`Turbidity` × `Rayleigh` 2D drag, illustrated Sun at `14°`, `.mp-cap` clarity caption), 4-pill `.mp-rail`, interactive `Planet & Atmosphere` schematic (`6371 km R`, `60 km top` quadratic Bézier limb + shell drag synced across Tab 3 & Tab 6), 3-cell `.world-quick-presence` (`Visible`, `Line at civil only`, `Orbital view`), `Tags` (`environment`, `sky`), and `Notes`.
   - **Tab 2 — `Scattering`**: `Atmospheric scattering` (`1.0 ×`, `380..780 nm` Rayleigh `λ⁻⁴` & Mie `λ⁻¹·³` with vector `λ` glyphs), `Aerosol haze` (`1.00 ×`, `0..10 path` transmission `13.534 %`, `Mie` + `Mie Anisotropy`), and `Ozone absorption` (`1.20 ×`, `380..780 nm` Chappuis band `44.399 %`).
   - **Tab 3 — `Density`**: `Density falloff` (`Rayleigh Scale H 8000 m`, `0..60,000 m` Molecules & Aerosols plot with thousands commas, `Mie Scale H 1200 m`) and `Planet and air` (`Atmosphere 60000 m`, `Planet radius 6371 km`, `Air Mass —` with vector spec-note glyph).
   - **Tab 4 — `Sky colour`**: `Sky Tint #FFFFFF`, `Sky Brightness`, `Horizon Glow`, `White Line`, and `Ground reflectance` (`Ground Albedo #796E60`).
   - **Tab 5 — `View`**: `Atmosphere from space` (`↗` focus button, 20-step single-scatter 3D globe raymarch, orbit pointer drag, `Animate orbit`, `Observer altitude`, `Preview sun angle`, `Limb thickness`) and `Wind binding` (`Wind source` 6-option selector).
   - **Tab 6 — `Baking`**: `BAKING` caption, 2-slot `Atmosphere bake` card (`Transmittance LUT` `256 × 64` + `Sky-view map` `1024 × 512` 3-state Unbaked `0`-upload / `2×2` Settings / Baked LUTs), and `Baked atmosphere` (`No native dome image loaded`, `Fetch Baked Dome`, `Dome Path` / `Sheet` / `Tier Samples`).
2. **`Rainbow` (`RainbowInspector.{h,cpp}`)** — **[COMPLETED & VERIFIED]** (`Exhibits/Images/RainbowInspectorParity/01..02-*.png`):
   - **Tab 1 — `Overview`**: `Optical preview` (`210px`, `#3a5468 -> #869997` sky gradient + CSS `radial-gradient` 42° spectral bow synced live with `Enabled` & `Intensity`), 2-cell `.world-quick-presence` (`Enabled`, `Alexander's Band`), interactive `Tags` (`environment`, `optics`), and `Notes`.
   - **Tab 2 — `Bow`**: `Bow response` (`Intensity 1 ×`, `Width 1 ×`, `Secondary 1`, `Minimum Path 250 m`).
   - **Tab 3 — `Baking`**: `Bake / image` card with vector `Bake` & `Load image` icons (`0` GPU uploads).
3. **`God Rays` (`GodRaysInspector.{h,cpp}`)** — **[COMPLETED & VERIFIED]** (`Exhibits/Images/GodRaysInspectorParity/01..02-*.png`):
   - **Header**: 2-line wrapped `.eyebrow` subtitle (`"Sun component · volumetric light shafts that clouds and fog occlude"`).
   - **Tab 1 — `Overview`**: 3-cell `.world-quick-presence` (`Enabled`, `Cloud interaction`, `Fog interaction`), interactive `Tags` (`environment`, `light`), and `Notes`.
   - **Tab 2 — `Settings`**: `Shafts` (`Intensity 1 ×`, `Anisotropy 0.76 g`, `Decay 0.95`, `Density 1 ×`), `March` (`Maximum distance 400 m`, `Steps 24`), and `Interaction` (`Shaft tint #FFF1D6`).
4. **`Moons` (`LunarInspector.{h,cpp}`)** — **[COMPLETED & VERIFIED]** (`Exhibits/Images/MoonInspectorParity/01..03-*.png`):
   - **6-Slot Multi-Moon Bank (`InspectorInstanceRegister`)**: Independent 6-slot `Luna` / `Ember` / `Ice` / `Rust` / `Chalk` / `Shard` lunar presets per Outliner instance with multi-slot `CombineIntoScene` emission (`MaximumLunarBodySlots`).
   - **Tab 1 — `Overview`**: `Moon slot` selector (`Moon 1`..`Moon 6`), `.mp-duo` (`Above horizon 28°`, `Moonlight 0.30 lx`), Selenographic `Atlas` (`SUB-EARTH` / `SUB-SOLAR` + interactive `GRID` / `LABELS` / `TERMINATOR` pills), 24h `Sky track` (`+28.0°`, `BEARING` stepper, `RISE 18:00` / `TRANSIT 00:00` / `SET 06:00`, scrubber), 4-stat `.mp-rail`, synodic `Illumination` (`86.4 %`), `<MoonReferenceCards>` (`Position` all-sky zenith chart with live Sun separation + `Texture (UV sphere)` wireframe orientation synced with `Roll` & `Pitch`), `Lunar phase` (`18.3 days`, 3D `LunarSurfaceAtlas` `PhaseGlobe`, `Phase`), 3-cell `.world-quick-presence` (`Visible`, `Follow Sky`, `Has atmosphere`), `Tags`, and `Notes`.
   - **Tab 2 — `Appearance`**: Horizontal scrolling 6-preset `Moon catalogue` (`Luna`..`Shard` rendered via `LunarSurfaceAtlas`), `Moonlight, size and atmosphere` (`1.60×` / `0.52°` / `None` or `1.00×`, starry night `MoonGlobe` with dashed `0.52°` reference ring & atmospheric limb scatter, `Bright`, `Glow`, `Size`, `"Natural size · 0.52°"`, `Has atmosphere`, `Atmosphere intensity`, `Thickness scale`, `Atmosphere tint #9FC4FF`).
   - **Tab 3 — `Position`**: `Lunar position` (interactive 3D spherical sky dial + `Azimuth` & `Elevation`, disabled when `Follow Sky` is active) and `Moon rotation` (`168×168` 3D `(Roll, Pitch)` `TurnGlobe` + `Roll`, `Pitch`, and `"Reset orientation"`).
5. **`Stars` (`StarfieldInspector.{h,cpp}`)** — **[COMPLETED & VERIFIED]** (`Exhibits/Images/StarsInspectorParity/01..03-*.png`):
   - **Tab 1 — `Overview`**: `.mp-duo` (`Naked eye 1,682`, `Full turn in 20 min`), interactive `.st-hero` dark-sky preview (`4,004 stars · 1.00 px · twinkle 0.45`, `MAG 6.4`, tilted Milky Way + dust lanes, pointer-drag `CelestialRotationDegrees`), 4-stat `.mp-rail`, 14px-inset `.inspector-inline-controls` (`Limiting magnitude`, `Brightness`, `Point Size`, `Celestial rotation`), 5-cell `.world-quick-presence` (`Star field`, `Twinkle`, `Bright star catalogue`, `Milky Way`, `Zodiacal light` OFF by default), `Tags`, and `Notes`.
   - **Tab 2 — `Motion`**: `Twinkle` (`30 %`, diffraction star + instantaneous `%`, `-4s / -2s / now` scintillation waveform, `Twinkle depth`, `Twinkle rate`) and `Celestial rotation` (`0°`, interactive `0° / 90° / 180° / 270°` circumpolar constellation dial + `Celestial rotation`).
   - **Tab 3 — `Renderer`**: `Renderer scale` (`Brightness`, `Point Size`, `Loaded —`, `Sidereal Time —` with spec-note icon) and `Zodiacal light` (synced `Zodiacal light` toggle + conditional `Zodiacal radiance`).
   - **Tab 4 — `Baking`**: `BAKING` / `Browser bake · the 3D viewport uses this` + 3-state `Star field bake` (`Star map`: Unbaked `0` GPU uploads; `2×2` `512×256`..`4096×2048` Bake settings with vector arrows; Baked equirectangular RA `0h..24h` × Dec `+90°..-90°` celestial map).

---

## Phase 4 — Post-Process & Camera Optical Effect Inspectors [COMPLETED & VERIFIED]
- **Files**: `Engine/Components/Controls/InspectorSectionPrimitives.{h,cpp}`, `Engine/Editor/Inspectors/{PostProcessInspector,LensFlareInspector,MotionBlurInspector,ExposureInspector,InspectorInstanceRegister,InspectorRegistry}.{h,cpp}`
- **Side-by-Side Comparison Artifacts**: `Exhibits/Images/{PostProcessInspectorParity,LensFlareInspectorParity,MotionBlurInspectorParity,ExposureInspectorParity}/`
1. **`Post Process` (`PostProcessInspector.{h,cpp}`, `?inspect=post`)** — **[COMPLETED & VERIFIED]**:
   - `.generic-inspector` `14px/16px` dock insets (`w = 312px`), `1/1 Overview` `PageCarousel`, `.post-intro` caption, `Exposure` (`EV Compensation` `-4..+4 EV`), `Tone mapping` (`Saturation`, `Contrast`), `Lens effects` (`Bloom Intensity`, `Vignette`), `Post Process components` (`9` interactive `.post-effect-link` rows with bespoke colored vector icons navigating Outliner selection directly to child effects), `Quick controls` (`1 / 1 on`), `Tags` (`post process`), and `Notes`.
2. **`Lens Flare` (`LensFlareInspector.{h,cpp}`, `?inspect=flare`, 4 Tabs)** — **[COMPLETED & VERIFIED]**:
   - **Tab 1 — `Overview`**: `Flare composite` (`1.00 ×` metric + interactive `(PreviewX, PreviewY)` sun drag over black composite with aperture-blade diffraction starburst, fanned ray pairs, horizontal anamorphic smear, chromatic lateral+radial halo ring, and polygonal `0/6/8`-side coated ghosts), 3-column `Quick controls` (`4 / 4 on`: `Enabled`, `Anamorphic`, `Streaks`, `Starburst`), `Flare source` (`Intensity`, `Type` + spec-note glyph, `Style`), `Tags` (`camera`, `optics`), and `Notes`.
   - **Tab 2 — `Optics`**: `Flare layers` (`Spread`, `Rotation`, `Ray pairs`, `Streak gain` — editing auto-selects `Custom layers`) and `Lens ghosts` (`6 elements`, `Ghosts`, `Ghost brightness`, `Ghost spacing`, `Ghost shape` `Round (0 sides) / Hexagon (6) / Octagon (8)`, `Aperture Blades`).
   - **Tab 3 — `Halo`**: `Halo & optical response` (`Halo Radius`, `Halo brightness`, `Halo width`, `Chromatic`) and `Rotation` (`Streak rotation`, `Halo rotation`, `Follow light` toggle + note).
   - **Tab 4 — `Baking`**: 3-state `Lens flare image` (`Flare atlas` `1024 × 512` `RGBA8 sRGB · 4 × 2 sprites`): `0` GPU uploads while Unbaked, single gold `default` preset + metadata table in `Bake settings`, and live `4 × 2` `Lights/Ghosts` sprite sheet + hover readout when Baked.
3. **`Motion Blur` (`MotionBlurInspector.{h,cpp}`, `?inspect=motion-blur`, 2 Tabs)** — **[COMPLETED & VERIFIED]**:
   - **Tab 1 — `Overview`**: `.effect-study` `Shutter study` (`1/48 s exposure` metric, interactive horizontal drag updating `Shutter angle 0..360°`, rotary shutter disc `180° open`, `FRAMES · 24 FPS` 3-frame strip, `4× ZOOM` object/camera motion schematic with sample dots & coral `Max blur` clamp line, 3 KPI tiles `EXPOSURE`, `STREAK · CAPPED` / `STREAK WIDTH`, `SAMPLES`), `Quick controls` (`3 / 3 on`: `Enabled`, `Object motion`, `Camera motion`), `Tags` (`camera`, `effect`), and `Notes`.
   - **Tab 2 — `Settings`**: `Shutter` (`Shutter angle`, `Reference rate` `24/30/60/120 fps`), `Quality` (`Max blur % width`, `Samples`), and `Preview` (`Preview speed`).
4. **`Exposure` (`ExposureInspector.{h,cpp}`, 2 Tabs)** — **[COMPLETED & VERIFIED]**:
   - **Tab 1 — `Overview`**: `.effect-study` `Exposure study` (`ACES Filmic`, `+0.00 EV` metric, interactive `-4..+4 EV` S-curve response plot + 9-stop meter + 7-zone tonal strip with crisp vector arrows, 3 KPI tiles `LINEAR GAIN`, `CONTRAST`, `SATURATION`), `Quick controls` (`Enabled`, `Reset 0 EV`), `Tags` (`post process`, `exposure`), and `Notes`.
   - **Tab 2 — `Settings`**: `Exposure` (`EV Compensation`, `Exposure Bias`) and `Tone & Lens` (`Saturation`, `Contrast`, `Vignette`), synced live to `ViewportDisplaySettings`.

---

## Phase 5 — World Folder Wind & Volumetric Fog Inspectors [COMPLETED & VERIFIED]
- **Files**: `Engine/Editor/Inspectors/{WindInspector,HeightFogInspector,AtmosphericFogInspector,LocalFogInspector,InspectorInstanceRegister}.{h,cpp}`, `Exhibits/StandaloneInspectorsValidation.cpp`
- **Side-by-Side Comparison Artifacts**: `Exhibits/Images/WindAndFogInspectorParity/`
1. **`Wind` (`WindInspector.{h,cpp}`, `?inspect=wind`, 2 Tabs)** — **[COMPLETED & VERIFIED]**:
   - **Tab 1 — `Overview`**: `.mp-duo` (`Gusting to` / `Lulling to` with `#89e0c4` wind-wave badge), interactive `560×336` `.wf-hero` advection preview (grid + 165 mint-teal curl-noise streaks + `N/E/S/W` compass ring + incoming rim bearing + live drag updating `BearingDegrees` & `SpeedMetersPerSecond` + Beaufort `FORCE 4` caption), `.wf-trace` `Anemometer` (`LAST 60 SECONDS`, `240`-sample trace, 2×3 `MEAN / GUST / LULL / FROM / FORCE / GUST FACTOR` grid), 4-pill `.mp-rail`, 2-cell `.world-quick-presence` (`Enabled`, `Air shear`), `Tags` (`environment`, `air`), and `Notes`.
   - **Tab 2 — `Air`**: `Atmospheric modifiers · native draft` (`Shear /km`, `Veer d/km`, `Turbulence`, `Steadiness`, `Force —` vector dash, and native mirror note).
2. **`Height Fog` (`HeightFogInspector.{h,cpp}`, `?inspect=height-fog`, 3 Tabs)** — **[COMPLETED & VERIFIED]**:
   - **Tab 1 — `Overview`**: `.mp-duo` (`Contrast at 50 m 37 %` + `WMO character Thick fog`), interactive `.fg-vis` `Visibility · CONTRAST TRANSMISSION · 0–400 M` (`98.9 m`, exp-squared curve + `2%` red threshold line + pointer drag updating `Density`), 4-pill `.mp-rail`, uncarded `.inspector-inline-controls` (`Density 1/m`, `Falloff Height m`), `Quick controls` (`Enabled`), `Tags` (`environment`, `fog`), and `Notes`.
   - **Tab 2 — `Density`**: `Density by altitude` (`0.0200 m⁻¹ datum density`, interactive `0–3 km` exponential falloff profile point updating shared `Density` & `Falloff Height`, `AT FALLOFF HEIGHT` / `AT 2× FALLOFF` tiles, `196 m` / `532 m` / `0.034 % of the light` readouts).
   - **Tab 3 — `Light`**: `Light in the fog` (`0.60 ×`, `TOWARDS THE SUN` / `AWAY FROM THE SUN` forward-glow horizon swatches, `Sun Scatter`, `Colour #FFFFFF`).
3. **`Atmospheric Fog` (`AtmosphericFogInspector.{h,cpp}`, `?inspect=aerial-fog`, 2 Tabs)** — **[COMPLETED & VERIFIED]**:
   - **Tab 1 — `Overview`**: `FogOverviewStats` (`Visibility 4.0 km` with coral vector `△` + `Start 50 m` with cyan vector `◉` + estimate caption), `Aerial perspective` (`4.0 km`, 5-ridge atmospheric perspective preview + interactive `0..4,000 m` probe slider, `Density x`, `Start m`, vector `σ = 0.001 × density / m` note), `Quick controls` (`Enabled`), `Tags` (`environment`, `fog`), and `Notes`.
   - **Tab 2 — `Spectrum`**: `Spectral transmission` (`40 % aerosol`, interactive `380..780 nm` Rayleigh + Mie transmission plot `81.873 %` at `550 nm`, `Mie Blend`).
4. **`Local Fog` (`LocalFogInspector.{h,cpp}`, `?inspect=local-fog`, 3 Tabs)** — **[COMPLETED & VERIFIED]**:
   - **Tab 1 — `Overview`**: `FogOverviewStats` (`Visibility 711 m` + `Coverage 55%`), `Visibility through fog` (`LIVE AUTHORING PROBE` / `MEDIUM DISABLED`, `33.29 %`, interactive `0..2,000 m` `FogGraph` + `Distance · m` drag input + vector `σ = 0.01 × density × coverage / m` note), `Quick controls` (`Enabled`), `Tags` (`environment`, `fog`), and `Notes`.
   - **Tab 2 — `Medium`**: `Density x`, `Coverage`, `Feature Scale m`, `Anisotropy`, and live Henyey-Greenstein `.fog-beam-chamber` (`BEAM CHAMBER · LIVE`, `ANISOTROPY · 0.60`, `2% · 711 m`, `11% PHYSICAL AT 400 m`).
   - **Tab 3 — `Shape`**: `Fog volume shape` supporting all 8 `FogShapes` (`Box`, `Sphere`, `Ellipsoid`, `Diamond`, `Cylinder`, `Cone`, `Prism`, `Custom`) with exact isometric wireframes, interactive dimensions (`Width`, `Depth`, `Height`, `Radius`, `Sides`), `Transform · WORLD SPACE` (`Centre X/Y/Z` drag boxes + vector `↺ Centre` reset), and `Calculated world bounds` (`Min / Max / Size` table).

---

## Phase 6 — World Folder Weather & Collection Inspectors [COMPLETED & VERIFIED]
- **Files**: `Engine/Editor/Inspectors/{CloudInspector,LocalCloudInspector,PrecipitationInspector,FolderInspector,InspectorInstanceRegister,InspectorRegistry}.{h,cpp}`
1. **`Clouds` (`CloudInspector.{h,cpp}`, `?inspect=clouds`, 5 Tabs)** — **[COMPLETED & VERIFIED]**:
   - Full 5-tab `PageCarousel` (`Overview`, `Layer`, `Detail`, `Shading`, `Baking`), `.mp-duo` + altitude/coverage study + 4-stat `.mp-rail` + `.world-quick-presence` + `Tags` + `Notes`, and 4-slot 3-state `Cloud bake` (`Weather map`, `Base 3D noise`, `Detail 3D noise`, `Curl noise`) with `0` GPU uploads while Unbaked.
2. **`Local Cloud` (`LocalCloudInspector.{h,cpp}`, `?inspect=local-cloud`, 3 Tabs)** — **[COMPLETED & VERIFIED]**:
   - Full 3-tab `PageCarousel` (`Overview`, `Medium`, `Shape`), isometric `Box` / `Prism` volume preview, optical depth & Henyey-Greenstein scattering controls, `Transform · WORLD SPACE` with vector `↺ Centre` reset, `Calculated world bounds`, `Quick controls`, `Tags`, and `Notes`.
3. **`Precipitation` (`PrecipitationInspector.{h,cpp}`, `?inspect=rain`, 2 Tabs)** — **[COMPLETED & VERIFIED]**:
   - Full 2-tab `PageCarousel` (`Overview`, `Particles`), `Rain` / `Snow` / `Sleet` hydrometeor chamber study (`mm/h` rate, fall speed, wind tilt), `Quick controls`, `Tags`, and `Notes`.
4. **`Folder` (`FolderInspector.{h,cpp}`, `1/1 Overview`)** — **[COMPLETED & VERIFIED]**:
   - `1/1 Overview` `PageCarousel`, `Summary` (`ITEMS` / `VISIBLE` / `SUBFOLDERS`), `Contents` list with colored category glyphs & per-row eye toggles, `Quick controls` (`Show all` / `Hide all`), `Tags`, and `Notes`.

---

## Phase 7 — Environment IBL, Camera & Camera Settings Inspectors [COMPLETED & VERIFIED]
- **Files**: `Engine/Editor/Inspectors/{EnvironmentLightInspector,CameraInspector,CameraSettingsInspector,InspectorInstanceRegister,InspectorRegistry}.{h,cpp}`
1. **`Environment Light` (`EnvironmentLightInspector.{h,cpp}`, `?inspect=environment-light`, 3 Tabs)** — **[COMPLETED & VERIFIED]**:
   - Full 3-tab `PageCarousel` (`Overview`, `Sky & Ground`, `Baking`), lat-long sky/horizon/ground radiance study, 5-cell `Quick controls` (`Enabled`, `Diffuse IBL`, `Specular IBL`, `Ambient bounce`, `Lock to sun`), and 3-slot 3-state `Environment bake` (`Irradiance cubemap`, `Prefiltered specular`, `Split-sum BRDF LUT`).
2. **`Camera` (`CameraInspector.{h,cpp}`, `?inspect=editor-camera` 5 Tabs / placed cameras 6 Tabs)** — **[COMPLETED & VERIFIED]**:
   - `Editor Camera` (`Overview`, `Optics`, `Rig`, `Sensor`, `Effects`) + placed cameras (`+ Transform`), `Framing & lens` focal/FOV wedge study, `Perspective` / `Orthographic` projection, `Orbit` / `Fly` rig controls, sensor gate & DOF, linked `Camera Settings` / `Motion Blur` / `Lens Flare` navigation cards, `Quick controls`, `Tags`, and `Notes`.
3. **`Camera Settings` (`CameraSettingsInspector.{h,cpp}`, `?inspect=editor-camera-settings`, 5 Tabs)** — **[COMPLETED & VERIFIED]**:
   - Top owner banner (`Render pipeline for Editor Camera` -> `Inspect camera`), 5-tab `PageCarousel` (`Overview`, `Shadows`, `Lighting`, `AO`, `Output`), `Active pipeline` 4-tile summary + stage pills, `Cascaded shadow maps` (`1..4` cascades, `512..4096`), `Direct & image-based` lighting, `Ambient occlusion` (`GTAO` / `SSAO` / `Bent`), `Tone, bloom & output` (`ACES` / `AgX` / `Reinhard` / `Linear`), `Quick controls` (`5 / 5 on`), and `Notes`.

---

## Phase 8 — Direct Luminaire Inspectors (`Lights` Folder) [COMPLETED & VERIFIED]
- **Files**: `Engine/Editor/Inspectors/{LightInspectorShared.h,PointLightInspector,SpotLightInspector,IesLightInspector,AreaLightInspector,TubeLightInspector,LedLightInspector,LedStripInspector,InspectorInstanceRegister,InspectorRegistry}.{h,cpp}`
- All **7 direct luminaire inspectors** (`PointLight`, `SpotLight`, `IesLight`, `AreaLight`, `TubeLight`, `LedLight`, `LedStrip`) upgraded to `14px` dock inset (`w = 312px`), `0.32s` dual-page `PageCarousel` (`Overview` | `Source`), inline `Source & colour` / `Driver & colour` / `Output per metre` controls + `Emission tint` inside the Overview hero study card, `Scene participation` (`FLAGS`), `Quick controls` (`Visible`), `Tags` (`lighting`), `Notes`, complete Tab 2 optical curves (`8` LM-63 presets + `Output shaping` on `IES`), and interactive `Transform · WORLD SPACE` with vector-icon `[↺ Position] [↺ Rotation] [↺ Scale]` resets.
- **Scope note**: Geometry, UV, Material, and Icon Capture inspectors (`AnalyticPrimitiveInspector`, `NativeGeometryInspector`, `ImportedGeometryInspector`, `ProceduralGeometryInspector`, `GeometryInspectorShared`) remain intentionally untouched per explicit user constraint.

