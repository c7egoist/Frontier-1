# Frontier Drive — Android Vehicle HMI

A touch-first, Android-style vehicle interface built around the repository's real WebGL2 `ControlVehicle` renderer. Home, Vehicle, and Configurator share the authentic **25,068-triangle Control Integrator**, its world renderer, instrument surfaces, and `VehicleDynamicsSimulator`; the remaining destinations are interactive on-device applications rather than static mockups.

## Run

From the repository root:

```bash
python3 ServeWorkbench.py 3000
```

Open `http://localhost:3000` in a WebGL2-capable browser. The server binds `0.0.0.0`, so the same command supports the Arena live preview. No package installation, external font service, CDN, or backend is required.

## Destinations and controls

| Destination | Functionality |
| :--- | :--- |
| **Home** | Vehicle overview, offline map, dual-zone climate summary, locks, media controls, and direct Drive/Configurator actions. Drag the vehicle to orbit it. |
| **Vehicle / Drive** | Live speed, gear, RPM, power, boost, acceleration, range, tire temperature and pressure. Select Touring/Sport/Track, auto cruise or **Manual WASD**, pause the simulator, and switch Exterior/Cockpit/Center HMI/AR HUD cameras. Manual driving uses WASD or arrow keys. |
| **Configurator** | Six paint finishes applied directly to the canonical body mesh, three packages, live pricing/specifications, orbit reset, garage save, and Drive handoff. |
| **Navigation** | Searchable destinations, saved places, route start/end, toll preference, and an offline Gauteng route map. |
| **Radio** | Five stations, previous/next, play state, progress, favorites, and shared volume. |
| **Climate** | Dual-zone temperatures, eight blower levels, seat heat, rear airflow, automatic climate, and reset. Settings feed the live vehicle configuration. |
| **Discover** | Four illustrated magazine stories with full readers and persistent bookmarks. |
| **Game Center** | Playable three-lane Apex Runner with touch/arrow/A-D steering, Space pause, collisions, increasing speed, scoring, and a persistent best score. Opening Drive destroys the game session. |
| **App Store** | Searchable catalog and persistent local install/open state. |
| **Chat** | Searchable contacts, local message composition, and quick replies. |
| **Profile & Settings** | Driver editing, appearance, brightness, connectivity state, safety/HUD preferences, sound, units, storage, and reset. |
| **System UI** | Searchable app drawer, quick settings, notifications, toasts, responsive dock, and modal dialogs. |

## Implementation

| Path | Responsibility |
| :--- | :--- |
| `index.html` | Android system shell and module bootstrap. |
| `Styles/AndroidHmi.css` | Dark landscape design system, touch targets, responsive layouts, and self-hosted icon mappings. |
| `Runtime/AndroidHmiController.js` | Routing, shared state, vehicle binding, application rendering, persistence, and interactions. |
| `Runtime/HmiContent.js` | Offline content, stations, applications, conversations, notifications, paints, and defaults. |
| `Runtime/ApexRunnerGame.js` | Canvas game loop, input, obstacles, collision, score, and local best score. |
| `Runtime/CockpitGpuWorkbenchApp.js` | Original WebGL2 renderer, adapted for HMI lifecycle, input gating, live body recoloring, and camera framing. |
| `Runtime/VehicleGeometryLoader.js` | Authentic FCT1 Control Integrator geometry loader. |
| `Runtime/VehicleDynamicsSimulator.js` | Live powertrain, telemetry, autopilot, and manual vehicle simulation. |
| `Assets/Magazine/` | Local editorial imagery derived from the supplied design references. |

Preferences use `frontier-hmi-state`; Apex Runner uses `frontier-apex-best`. Storage failures leave the current session usable. Hidden applications stop world rendering, and Drive is the only destination that captures driving keys.

## Offline behavior

This build is deliberately self-contained and labels its simulated services. Radio does not stream audio, navigation does not contact a map provider, app installation does not download or purchase software, chat does not transmit messages, connectivity controls do not scan devices, and the local profile is not an online account.

## Browser validation

Chromium/SwiftShader interaction checks completed at **1440×900** and **1280×720**:

- authentic vehicle initialization and real mesh recoloring across **2,334 body vertices**;
- navigation, radio, magazine, store, chat, climate, profile, settings, quick settings, and notifications;
- playable game scoring, steering, collision, persistent best score, and Drive lockout;
- real simulator manual throttle, pause/resume, and camera switching;
- all 13 destinations without console/page errors or horizontal document overflow.

Captured screens are in [`Exhibits/Images/AndroidVehicleHmi/`](../Exhibits/Images/AndroidVehicleHmi/). JavaScript modules pass `node --check`, and the patch passes `git diff --check`.

## Instrumentation renderer structure

| Subfolder | Contents |
| :--- | :--- |
| `Shaders/` | Instanced SDF/MSDF instrumentation and clearcoat world/diegetic/collimated surface projection GLSL ES 3.00. |
| `Units/` | `WindshieldOpticalHudEncoder`, `InstrumentClusterEncoder`, and `CenterConsoleHmiEncoder`. |
| `Styles/` & `Fonts/` | HMI design tokens and self-hosted Font Awesome Free solid assets. |
