// Translate a scene raycast into the painter bridge's hit. Geometry and the
// face index let a studio adapter resolve the actual scene object's UV topology
// instead of assuming Texture Studio's built-in teapot. Geometry belongs to the
// viewport and must not be retained after the scene is rebuilt.
export function ScenePaintHit(hit, workspaceId) {
  if (!hit?.uv || hit.object?.userData.componentId !== workspaceId || !hit.face) return null;
  return {
    Uv: hit.uv,
    Point: hit.point,
    Normal: hit.face.normal,
    FaceIndex: hit.faceIndex,
    Geometry: hit.object.geometry,
    LocalPoint: hit.object.worldToLocal(hit.point.clone()),
    Object: hit.object,
  };
}
