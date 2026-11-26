# Workspace layers and the scene SDF preview

`uv-layer.png` shows a workspace-owned collection with two selected objects; `sdf-scene.png` shows the browser scene while the SDF workspace raymarches analytic primitives; other scene objects and lighting remain rasterized. The SDF inspector still contains the separate sparse-volume bake. `cine-settings.png` shows the Cine Camera's own settings after changing its renderer.

Run `npm run test:layers-sdf` against the Project Zero preview server. It checks independent UV/SDF layer membership, multi-select moves into a new layer and existing folder, delete/undo, preservation of Showcase placement, shader compilation, and per-camera settings/body icon changes. The scene raymarch is an HTML preview, not the native engine's SDF renderer; non-analytic scene assets are not converted to SDF.
