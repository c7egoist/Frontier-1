import { WorldWorkspaceGeometry } from './WorldWorkspaceGeometry.js';
import React, { useEffect, useMemo } from 'react';
import * as THREE from 'three';
import ShaderViewport from './ShaderViewport.jsx';
import { Placements, VehiclePlacements, HiddenUp, ShapeGeometry } from './Viewport3D.jsx';
import { VehicleAsset } from './VehicleAssets.js';
import { LobbyMeshes } from './LobbyData.js';
import { FernGeometry } from './FernGeometry.js';
import { ConstructMeshGeometry, RetrieveMesh, useMeshRevision } from './ImportInstance.jsx';
import { ResolveMaterial } from './MaterialSpecification.js';
import { UnwrapGeometry } from './BoundSurface.js';
import { CheckerTexture } from './WorkspaceGeometry.js';

// A studio presentation of actual scene members, not the shader-ball fallback.
export default function LayerStudioViewport({CameraState, Rows, Values, Hidden, Members, Layer, Selected, Select, Mode, UvSkin, UvLook, UvUnwrap, UvChosen = [], OnUvPick, SceneBridge, ActiveLobby, SelectedModel, OnModelPick}) {
  const Revision = useMeshRevision();
  const Result = useMemo(() => {
    const group = new THREE.Group(), missing = [];
    const candidates = Placements(Rows, Values, Hidden).filter(item => Members.has(item.Row.Id));
    for (const {Row, Shape, Along, Position, Rotation, Scale} of candidates) {
      const own = Values[Row.Id] || {};
      const imported = Row.Mesh && RetrieveMesh(Row.Mesh, Row.MeshName);
      if (Row.Mesh && !imported) { missing.push(Row.Name); continue; }
      const read = (key, initial) => own[key] === undefined ? initial : own[key];
      if (Row.Id === Selected && SelectedModel) {
        const shapeData=ShapeGeometry(Shape, read), Lift=shapeData.Lift; shapeData.Geometry.dispose(); const marker=SelectedModel.clone(true);
        marker.traverse(part=>{ if(part.geometry) part.geometry=part.geometry.clone(); if(part.material) part.material=Array.isArray(part.material)?part.material.map(m=>m.clone()):part.material.clone(); if(part.isMesh && !part.userData.debug) part.userData.rowId=Row.Id; });
        marker.position.set(Along+Position[0],Lift*Scale[1]+Position[1],Position[2]); marker.rotation.set(...Rotation.map(n=>n*Math.PI/180)); marker.userData.rowId=Row.Id; group.add(marker); continue;
      }
      let {Geometry, Lift} = imported ? ConstructMeshGeometry(imported, read, true) : ShapeGeometry(Shape, read);
      if (Mode === 'uv' && Row.Id === Selected && UvUnwrap && !imported) {
        Geometry.dispose(); Geometry = UnwrapGeometry(UvUnwrap); Geometry.scale(...Scale.map(n => 1/(Math.abs(n)||1)));
        if (UvSkin === 'checker') { const tint=new Float32Array(UvUnwrap.Layout.triangleCount * 9).fill(1); for(const index of UvChosen) for(const tri of UvUnwrap.Layout.charts[index]?.triangles || []) for(let k=0;k<3;k++) tint.set([1,.72,.4],(tri*3+k)*3); Geometry.setAttribute('color',new THREE.BufferAttribute(tint,3)); }
      }
      const mat = ResolveMaterial(own), fill = mat.Channels.colour?.Fill;
      const surface = new THREE.MeshPhysicalMaterial({color:/^#[\da-f]{6}$/i.test(fill || '') ? fill : '#bcb1aa', roughness:Math.max(.04, Math.min(1, +mat.Channels.roughness?.Fill || .5)), metalness:Math.max(0, Math.min(1, +mat.Channels.metallic?.Fill || 0))});
      const canvas = Mode === 'uv' && UvSkin === 'checker' ? CheckerTexture(UvLook?.Cells || 8) : Mode === 'bake' && Row.Id === Selected ? SceneBridge?.current?.Showing : null;
      if (!canvas && mat.Channels.colour?.Source === 'Texture' && mat.Channels.colour.Texture?.Data) { surface.map = new THREE.TextureLoader().load(mat.Channels.colour.Texture.Data); surface.map.colorSpace=THREE.SRGBColorSpace; surface.color.set('#ffffff'); }
      if (Mode === 'uv' && Row.Id === Selected && UvSkin === 'checker' && UvUnwrap && !imported) surface.vertexColors=true;
      if (canvas) { surface.map = new THREE.CanvasTexture(canvas); surface.map.colorSpace = THREE.SRGBColorSpace; surface.color.set('#ffffff'); }
      const mesh = new THREE.Mesh(Geometry, surface); mesh.position.set(Along+Position[0], Lift*Scale[1]+Position[1], Position[2]); mesh.rotation.set(...Rotation.map(n=>n*Math.PI/180)); mesh.scale.set(...Scale); mesh.castShadow=mesh.receiveShadow=true; mesh.userData.rowId=Row.Id;
      if (Mode === 'uv' && Row.Id === Selected && UvUnwrap && UvLook?.Seams !== false && !imported) {
        const {Mesh, Layout} = UvUnwrap, coords=[];
        for(const slot of Layout.seams) { const triangle=(slot/3)|0, corner=slot%3; for(const k of [corner,(corner+1)%3]) { const at=Mesh.Indices[triangle*3+k]*3; for(let axis=0;axis<3;axis++) coords.push(Mesh.Positions[at+axis]/(Math.abs(Scale[axis])||1)); } }
        const lines=new THREE.BufferGeometry(); lines.setAttribute('position',new THREE.Float32BufferAttribute(coords,3));
        const seam=new THREE.LineSegments(lines,new THREE.LineBasicMaterial({color:'#ffb15a',depthTest:false})); seam.userData.debug=true; mesh.add(seam);
      }
      group.add(mesh);
    }
    for (const {Row, Model, Paint, At, Turn} of VehiclePlacements(Rows, Values, Hidden).filter(item=>Members.has(item.Row.Id) && !item.Row.Lobby)) {
      const vehicle=VehicleAsset(Model,Paint); vehicle.position.set(...At); vehicle.rotation.y=Turn;
      vehicle.traverse(part=>{if(part.isMesh) {part.userData.rowId=Row.Id; part.castShadow=true;}}); vehicle.userData.rowId=Row.Id; group.add(vehicle);
    }
    for (const mesh of LobbyMeshes(ActiveLobby, Rows, Values, row=>!Members.has(row.Id) || HiddenUp(Rows,Hidden,row))) {
      mesh.geometry=mesh.geometry.clone(); mesh.userData.rowId=mesh.userData.componentId; group.add(mesh);
    }
    for (const row of Rows.filter(row=>['landscape','spline'].includes(row.Panel) && Members.has(row.Id) && !HiddenUp(Rows,Hidden,row))) { const mesh=WorldWorkspaceGeometry(row, Values[row.Id]); if(mesh) {mesh.userData.rowId=row.Id; group.add(mesh);} }
    for (const row of Rows.filter(row=>row.Panel==='fern' && Members.has(row.Id) && !HiddenUp(Rows,Hidden,row))) {
      const own=Values[row.Id] || {}, plant=FernGeometry(own); const ferns=Rows.filter(r=>r.Panel==='fern'); const index=ferns.indexOf(row); const along=(row.Parent==='showcase' || row.ShowcaseOrigin) ? (Rows.filter(r=>r.Panel==='geometry' && (r.Parent==='showcase' || r.ShowcaseOrigin)).length-1)*1.8/2+(index+1)*1.8 : index*1.8; const pos=own.Position || (row.Id==='workspace-example-fern' ? [5,0,-1] : [0,0,0]); plant.position.set(along+pos[0],pos[1],pos[2]); plant.rotation.set(...(own.Rotation || [0,0,0]).map(n=>n*Math.PI/180)); plant.scale.fromArray(own.Scale || [1,1,1]); plant.userData.rowId=row.Id; plant.traverse(part=>{if(part.isMesh) part.userData.rowId=row.Id;}); group.add(plant);
    }
    const supported=new Set(group.children.map(mesh=>mesh.userData.rowId));
    const unsupported=Rows.filter(row=>Members.has(row.Id) && !HiddenUp(Rows,Hidden,row) && row.Preview && !supported.has(row.Id) && !missing.includes(row.Name)).map(row=>row.Name);
    return {group, ids:group.children.map(mesh=>mesh.userData.rowId), missing:[...missing,...unsupported]};
  }, [Rows, Values, Hidden, Members, Revision, Mode, Selected, UvSkin, UvLook?.Cells, UvLook?.Seams, UvUnwrap, UvChosen.join(','), SceneBridge?.current?.Showing, ActiveLobby, SelectedModel]);
  useEffect(()=>()=>{Result.group.traverse(obj=>{obj.geometry?.dispose(); if(obj.material) [].concat(obj.material).forEach(material=>{material.map?.dispose(); material.dispose();});});},[Result]);
  return <div className="layer-studio-view" data-layer-studio={Mode} data-layer-id={Layer?.Id || ''} data-skin={UvSkin || ''} data-bake-mode={SceneBridge?.current?.Mode || ''} data-layer-objects={JSON.stringify(Result.ids)}>
    {Result.ids.length ? <ShaderViewport CameraState={CameraState} Material={ResolveMaterial(Values[Selected] || {})} Eyebrow={`${Mode.toUpperCase()} / ACTIVE LAYER`} Title={Layer?.Name || 'Workspace layer'} Note={`${Result.ids.length} scene object${Result.ids.length === 1 ? '' : 's'} · click to select`} Model={Result.group} ModelKey={Result.ids.join(':')} Bound={{Name:Layer?.Name || 'Workspace layer'}} Pick={(hit,event)=>{const id=hit?.Part?.userData.rowId; if (id === Selected && OnModelPick) { let parent=hit.Part; while(parent.parent && parent.parent !== Result.group) parent=parent.parent; const point=parent.worldToLocal(Result.group.localToWorld(hit.Point.clone())); OnModelPick({...hit, Point:point},event); } else if (id === Selected && UvSkin === 'checker' && OnUvPick) OnUvPick(hit,event); else if(id) Select(id);}} /> : <div className="layer-studio-empty"><b>No previewable objects in this layer</b><p>Use the Layers filter in the Outliner to choose a layer and its members.</p></div>}
    {Mode === 'bake' && SceneBridge?.current?.Mode === 'map' && !SceneBridge.current.Showing && <div className="layer-studio-notice" role="status">Bake a map to preview it on the selected object.</div>}
    {Result.missing.length > 0 && <div className="layer-studio-notice" role="status">Preview unavailable or loading: {Result.missing.join(', ')}</div>}
  </div>;
}
