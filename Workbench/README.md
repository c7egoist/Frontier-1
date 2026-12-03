# 🖥️ WebGL2 GPU Vehicle Instrumentation Workbench

> **Vehicle HMI launcher**: open [`Workbench/Hmi/index.html`](Hmi/index.html) for the Android-style vehicle HMI
> (home grid, 3D Vehicle app, Perception, Configurator, Radio, Chat, Feed, Game Centre, App Store, Profile, Settings,
> installable Nav + TPMS Log). It reuses this workbench's `VehicleGeometryLoader`, `VehicleDynamicsSimulator` and
> Font Awesome font. See `Documentation/Plans/VehicleHmiLauncherReport.md`.

> **TL;DR**: 1:1 browser-native WebGL2 mirror of the Vulkan `.slang` + C++20 vehicle instrumentation architecture, driving 4 persistent GPU FBOs onto the authentic `25,068`-triangle `ControlVehicle` cockpit + 3D AR world entities (Fuel Oasis, `75m` Lead Car, Oncoming Traffic, Crossing Stag) at 60+ FPS (`10` JS/CSS files).

---

## 🗂️ Structure

| Subfolder | Contents |
| :--- | :--- |
| `Shaders/` | `InstrumentPrimitiveShaders.js` (`96 B` instanced 12-category SDF/MSDF GLSL ES 3.00) & `CockpitWorldShaders.js` (3D clearcoat world + diegetic/collimated surface projection) |
| `Runtime/` | `ProceduralTypefaceBuilder.js`, `ModularGaugeComponents.js`, `VehicleGeometryLoader.js`, `VehicleDynamicsSimulator.js`, `CockpitGpuWorkbenchApp.js` |
| `Units/` | `WindshieldOpticalHudEncoder.js`, `InstrumentClusterEncoder.js`, `CenterConsoleHmiEncoder.js` |
| `Hmi/` | Android-style vehicle HMI launcher (`HmiLauncher.js`, `HmiKernel.js`, `HmiVehicleViewport.js`, `HmiApps/*.js`, `HmiStyles.css`) |
| `Styles/` & `Fonts/` | Frontier dark-glass tokens (`#050507` / `#181a1f` / `#3dd68c`) & self-hosted Font Awesome Free solid (`fa-solid-900.woff2`) |
