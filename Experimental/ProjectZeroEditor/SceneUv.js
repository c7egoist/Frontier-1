// Read the UV attributes of the actual meshes used in the scene preview. Some
// procedural editor assets have no UV attribute: use a labelled, per-part
// planar projection for those parts rather than claiming authored UVs exist.
export function ProjectedUv(Geometry) {
  const P = Geometry.getAttribute('position');
  if (!P?.count) return null;
  Geometry.computeBoundingBox();
  const B = Geometry.boundingBox, Size = [B.max.x-B.min.x,B.max.y-B.min.y,B.max.z-B.min.z];
  const Axes = [0,1,2].sort((A,B) => Size[B]-Size[A]).slice(0,2);
  const Min = [B.min.x,B.min.y,B.min.z], Get = [P.getX.bind(P),P.getY.bind(P),P.getZ.bind(P)];
  const Uv = new Float32Array(P.count * 2);
  for (let I=0; I<P.count; I++) for (let K=0; K<2; K++) Uv[I*2+K] = (Get[Axes[K]](I)-Min[Axes[K]]) / (Size[Axes[K]] || 1);
  return Uv;
}
export function CollectSceneUvs(Root, Limit = 40000) {
  if (!Root) return null;
  const Parts = []; let Total = 0, Projected = 0;
  Root.traverse((Mesh) => {
    if (!Mesh.isMesh || !Mesh.geometry?.getAttribute('position')) return;
    const G=Mesh.geometry, P=G.getAttribute('position'), Attribute=G.getAttribute('uv');
    const Projection = Attribute ? null : ProjectedUv(G);
    const Count = Math.floor((G.index?.count || P.count)/3);
    if (!Count) return;
    Parts.push({ G, Attribute, Projection, Count }); Total += Count; if (!Attribute) Projected += Count;
  });
  if (!Total) return null;
  const Step = Math.max(1, Math.ceil(Total / Limit)), Triangles = [], PartIds = [];
  let At=0;
  Parts.forEach(({G,Attribute,Projection,Count}, Part) => {
    for (let T=0; T<Count; T++,At++) {
      if (At % Step) continue;
      const Values=[];
      for (let C=0;C<3;C++) { const I=G.index ? G.index.getX(T*3+C) : T*3+C; Values.push(Attribute ? Attribute.getX(I) : Projection[I*2], Attribute ? Attribute.getY(I) : Projection[I*2+1]); }
      if (Values.every(Number.isFinite)) { Triangles.push(...Values); PartIds.push(Part); }
    }
  });
  return { Uvs: new Float32Array(Triangles), PartIds: new Uint32Array(PartIds), Total, Projected, Parts: Parts.length, Sampled: Step > 1 };
}
