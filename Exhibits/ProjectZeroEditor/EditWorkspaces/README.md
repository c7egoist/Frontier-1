# HTML edit workspaces and array modifier

- `foliage-toolbar.png`: animated workspace strip, with planned paint tools disabled.
- `foliage-layer-editor.png`: adding existing objects to the workspace layer.
- `array-modifier.png`: editable circular array component on a Showcase object.
- `circular-array-viewport.png`: the HTML three.js viewport with the array preview copies.
- `force-field.png`: the force-field authoring controls (preview marker, no force simulation).

These are screenshots of the HTML editor and its browser 3D preview, not native C++ or a Vulkan editor. Automated Chromium validation (`npm run test:workspaces`) covers copy counts and enable/disable, array math, layer filtering and isolation, adding a cube and vehicle, shared context, reload persistence, and creating/editing a force-field preview. Brushes and specialized editing tools are not implemented.
