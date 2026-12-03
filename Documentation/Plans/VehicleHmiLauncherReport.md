# Vehicle HMI Launcher Report

**TL;DR**: The browser workbench now includes a vehicle-focused, Android-inspired HMI with a 3D control vehicle, interactive vehicle controls, configurator and a collection of companion apps. Open `Workbench/Hmi/index.html` through the workbench server. This is a local demonstration, not a production vehicle interface.

| Area | Delivered |
| :--- | :--- |
| Launcher | Starfield home screen, app grid, dock, status bar, navigation, recent apps and local preferences. |
| Vehicle | WebGL2 control vehicle using existing geometry and the dynamics simulator, controls, telemetry, tyre readings, perception views and surround display. |
| Personalisation | Configurator changes vehicle appearance; profile, units, display, sound and assistance preferences persist locally. |
| Apps | Radio, local chat, editorial feed, Game Centre with Lane Dash and Reflex Brake, simulated App Store, navigation and an installable tyre log. |
| Integration | Root workbench link, reusable geometry loader exports and relative paths for the existing static server. |

## Use

Run `python3 ServeWorkbench.py 8080` from the repository root and open `/Workbench/Hmi/index.html`. A WebGL2-capable browser is required for the vehicle views. Keyboard, pointer and touch controls are provided where applicable. Install TPMS Log from the App Store to add it to the launcher.

## Boundaries

Vehicle data, assistance controls, navigation, destinations, radio audio, conversations, account and app installation are demonstrations. They do not connect to a real vehicle, radio broadcaster, messaging service, maps provider or app marketplace. Configuration prices are illustrative. Preferences and app data are stored in browser local storage; the reset option clears HMI-prefixed data.

## Verification

| Check | Result |
| :--- | :--- |
| JavaScript module imports and app registration | 🟢 All HMI modules imported in Node; 12 apps registered. |
| DOM smoke test | 🟢 All apps mounted in jsdom with stubbed canvases; controls were exercised. Browser-only reload and download APIs are not implemented by jsdom. |
| Shader validation | 🟢 Eight viewport shaders validated as GLSL ES 3.00 using glslangValidator. |
| Styles and serving | 🟢 Stylesheet parsed with PostCSS; static server returned HTTP 200 for the entry point and sampled modules, geometry, font and imagery. Relative module imports resolve. |
| Real browser and GPU | 🔴 Not verified in this environment; visual layout, WebGL rendering, interaction and performance require browser testing on target hardware. |

The design follows the supplied reference images: dark launcher with colourful icons, vehicle telemetry, cyan perception views, surround sensing, and a two-pane chat interface. Existing workbench vehicle geometry and simulation are reused rather than replacing the engine renderer.
