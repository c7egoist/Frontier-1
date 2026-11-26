# Object workspaces in the viewport

Captured in the HTML Project Zero editor with Chromium/SwiftShader. `uv-editor.png` shows the unchanged Outliner, UV toolkit placeholder header, split checker-object / UV editor, and the UV inspector together. Other images show the split, toolbar, inspector, UV debug menu, embedded Texture paint and embedded Baking views.

Run `npm run test:object-workspaces` with `FRONTIER_EDITOR_URL` and Chromium configured. The browser test covers UV debug cycling, UV island edits, the switch enabling the unwrap for paint/baking, a texture fill and material apply, a UV-islands map bake, switching and retaining session data, selection following and no floating ShaderEditor. The UV header tool buttons are intentional stubs. The underlying inspector operations and island dragging already work.

These object workspaces currently support Showcase analytic primitives, not imported meshes. UV changes affect the isolated workspace preview and, when enabled, texture paint/baking; they do not replace the ordinary scene viewport's geometry UVs. Browser bakes and unapplied paint are session-only; an in-progress bake is cancelled if the workspace unmounts. Native editor and engine integration are not included.
