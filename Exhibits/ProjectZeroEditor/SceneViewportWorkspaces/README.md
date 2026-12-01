# Shared scene viewport workspaces

The Chromium browser test captures the UV split view and Texture paint after filling the selected object. The scene, camera and surrounding objects stay in the normal scene viewport; the inspector and left dock switch to workspace controls. The left dock can switch back to the ordinary Outliner. UV split adds a UV sheet beside the scene.

Run `npm run test:object-workspaces` with `FRONTIER_EDITOR_URL` and Chromium configured. The test checks viewport identity across workspaces, UV debug and layout, painting on the scene mesh, baking a map, in-session retention and selection following. These are browser previews for Showcase primitives only, not native engine operations. SDF/LOD analytical previews are available alongside the scene in split view; their data are not rendered as native scene effects.
