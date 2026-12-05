# FERRO — Interactive Mega Plant

**Delivered:** [MegaPlant.html](../../MegaPlant.html), a **self-contained, offline-capable 3D factory** inspired by the three
supplied hangar references. Four connected elevations, 16 inspectable equipment groups, original industrial geometry,
working mechanical controls, **no people**. **71 / 71 browser checks passed.**

## Facility

| Level | Structural elevation | Main equipment / environment |
| :--- | ---: | :--- |
| 01 · Production hall | ±0 m | Three articulated heavy lifters, four robotic manipulators, two hydraulic presses, conveyor, autonomous cargo carts and maintenance bays. |
| 02 · Fabrication deck | +9 m | Three guarded machining cells, two additional robotic manipulators, roller conveyor and tool-handling equipment. |
| 03 · Engineering deck | +18 m | Eight pressure vessels and pump groups, distribution pipes, isolation valves, pressure dials, electrical equipment and a rear crosswalk. |
| 04 · Overhead gantry | +29 m | Elevated inspection walks, connected stairs and a twin-girder travelling crane with a transverse trolley and four-fall hoist. |

| Requested detail | Delivered geometry / behavior |
| :--- | :--- |
| Robots | Segmented armour, bolts, cooling grilles, rotary bearings, hydraulic cylinders, hose bundles and articulated grippers; six-second calibration cycle. |
| Machinery | Moving press rams, travelling conveyor cargo, rotating pump fans, moving machining heads and rotating cutters. |
| Crane | Separate rail travel, trolley traverse and hoist controls; connected ropes; automatic lift sequence with manual interruption. |
| Realistic industrial props | Pipe stillages with bolted flanges, cable reel, compressor, tooling benches, cabinets, racks, crates, drums, bollards and service connections. |
| Building | Structural steel, trusses, bracing, elevated decks, stairs, guardrails, removable roof, skylights, work luminaires and floor markings. |
| Materials / lighting | Worn metallic paint, rough steel, glazing, local environment reflections, directional PCF shadows, multisampled HDR colour, depth-based contact darkening, optical glare and atmospheric fog. |
| No people | No human figures or human geometry authored; reference photographs are not used as a fake viewport. |

## Open / Controls

**Open `MegaPlant.html` directly in a current WebGL 2 browser.** No server, CDN, internet connection or installation is
required for the delivered page. The same file is also available through the live factory preview on port **8081**.

| Control | Result |
| :--- | :--- |
| Level buttons / plan sectors / `1`–`4` | Travel between the four structural elevations. |
| Drag / right drag / scroll | Orbit / pan / zoom the real 3D camera. |
| Explore · `W A S D`, `Q / E`, `Shift`, `Esc` | Free flight, elevation, faster movement, return to orbit; touch movement buttons on mobile. |
| Click a machine / marker / Equipment directory | Inspect nominal specifications, focus the camera and operate the selected equipment. |
| Crane ranges / Run lift sequence | Move the crane's three mechanisms or run a complete coupler lift/traverse/lower cycle. Manual input interrupts the sequence. |
| Pause / `Space` | Freeze or resume machinery; camera inspection remains available. |
| Lighting / Section / Reset / `R` | Change shift lighting, remove the roof section, restore the current level's view. |
| Camera / Fullscreen / Help | Export the actual rendered PNG, request browser fullscreen, display navigation instructions. |

## Verification — 2026-12-03

| Check | Observed result |
| :--- | :--- |
| Automated browser validation | **71 / 71 passed**, Chromium **158.0.8127.0**, WebGL 2 / SwiftShader. |
| Portable operation | Loaded via `file:` with networking disabled and normal browser origin security; **zero HTTP / HTTPS / CDN requests**. |
| Four level views | Each level reaches its prescribed camera position and selects the corresponding equipment; screenshots captured and visually inspected. |
| Mechanical controls | Verified actual joint angles, ram displacement, cargo translation, fan/cutter rotation, crane travel, trolley position, hoist position and rope endpoints. |
| Pause / sequence interruption | Stopped geometry holds position; resumed equipment moves; manual crane input cancels automatic motion and restores its control label. |
| Navigation | Orbit, zoom, free-flight movement/elevation, plan selection, number shortcuts, reset, direct 3D ray picking and fullscreen handling passed. |
| Mobile / short displays | 390 × 844 touch view, actual held-touch movement, inspector operation and level navigation passed; short-screen crane inspector remains scrollable with a reachable close control. |
| Image export | Actual 900 × 650 drawing-buffer PNG exported successfully. |
| Browser faults | **Zero JavaScript, shader compilation or missing-resource errors**. One optional `KHR_parallel_shader_compile` warning on software graphics; rendering and validation complete. |
| Source checks | JavaScript syntax checks, Python compilation, reproducible HTML build check and `git diff --check` passed. |
| Existing project isolation | No native engine, AutoSpace or fluid source changed. No Actions manually triggered. |

The initial validation caught a crane-inspector overlap on short displays; its height is now bounded, with scrolling and a
sticky caption. Validation also covers automatic crane readouts and manual sequence cancellation.

### Actual browser captures

![Live production hall](../../Exhibits/Images/MegaPlant/Production.png)

| View | Evidence |
| :--- | :--- |
| Production hall | [Production.png](../../Exhibits/Images/MegaPlant/Production.png) |
| Fabrication deck | [Fabrication.png](../../Exhibits/Images/MegaPlant/Fabrication.png) |
| Engineering deck | [Engineering.png](../../Exhibits/Images/MegaPlant/Engineering.png) |
| Overhead gantry / crane controls | [Gantry.png](../../Exhibits/Images/MegaPlant/Gantry.png) |
| Articulated calibration pose | [RobotCalibration.png](../../Exhibits/Images/MegaPlant/RobotCalibration.png) |
| Night shift | [NightShift.png](../../Exhibits/Images/MegaPlant/NightShift.png) |
| Mobile | [MobileProduction.png](../../Exhibits/Images/MegaPlant/MobileProduction.png) |
| Machine-readable results / HTML checksum | [Verification.json](../../Exhibits/Images/MegaPlant/Verification.json) |

## Source / Reproduction

| Responsibility | Existing / new location |
| :--- | :--- |
| Portable entry point | `MegaPlant.html` — approximately **1.37 MB**, including libraries, fonts and license notices. |
| Original geometry / materials | `Experimental/MegaPlant/PlantGeometry.js` |
| Navigation / equipment operation | `Experimental/MegaPlant/MegaPlant.js` |
| Lighting / HDR display | `Experimental/MegaPlant/PlantOptics.js` |
| Responsive appearance | `Experimental/MegaPlant/MegaPlant.css` |
| Reused resources | Existing Three.js r187 / OrbitControls in `Experimental/ParticleEditor/Vendor/`; existing local DM Sans / Chakra Petch fonts. MIT / OFL notices embedded in the standalone page. |
| Packaging / validation | `Automation/BuildMegaPlant.py`, `Automation/ValidateMegaPlant.mjs` |

```bash
# Rebuild the standalone page after editing its source. No npm dependency needed for packaging.
python3 Automation/BuildMegaPlant.py
python3 Automation/BuildMegaPlant.py --check

# Optional local preview using the existing repository server.
python3 ServeWorkbench.py 8081 MegaPlant.html

# Reproduce the headless Linux browser checks. Tooling stays in ignored Build/.
npm install --prefix Build/MegaPlantBrowser --no-audit --no-fund playwright@1.65.2 @sparticuz/chromium@158.0.0
node Automation/ValidateMegaPlant.mjs
```

## Scope Boundaries

- **Engineering-inspired visual environment, not fabrication-ready CAD.** Equipment capacities, pressures, speeds and
  positioning figures are nominal design-study specifications, not measured or certified ratings.
- Motion is **kinematic**, not a process, structural, rope-dynamics or industrial safety simulation. Free flight is an
  inspection camera without walking collisions.
- Rendering is live rasterized PBR, **not path tracing**. The original procedural scene is reference-inspired rather than a
  pixel-for-pixel recreation of the supplied images.
- Software graphics supplied the browser evidence. **Physical-GPU performance, other browser engines and real mobile
  hardware were not benchmarked or certified.**
