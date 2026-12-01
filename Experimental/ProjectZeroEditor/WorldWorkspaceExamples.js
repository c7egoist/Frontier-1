// One-time examples for the original showcase scene. References do not reparent
// existing actors, and the revision prevents deleted examples being resurrected.
export function SeedWorldWorkspaceExamples(Rows, Revision) {
  if (Revision >= 1 || !['showcase', 'cube', 'wind'].every(id => Rows.some(row => row.Id === id))) return Rows;
  const examples = [
    {Id:'workspace-example-fern', Name:'Fern', Panel:'fern', Icon:'asset-fern', Parent:null, Description:'Procedural fern · workspace example'},
    {Id:'workspace-example-heightfield', Name:'Heightfield', Panel:'landscape', Icon:'editor-cube', Parent:null, Description:'Procedural heightfield · browser preview'},
    {Id:'workspace-example-spline', Name:'Spline path', Panel:'spline', Icon:'editor-cube', Parent:null, Description:'Spline curve · browser preview'},
    ...[
      ['group-foliage-example','Foliage plants','foliage',['workspace-example-fern']],
      ['group-landscape-example','Landscape heightfields','landscape',['workspace-example-heightfield']],
      ['group-spline-example','Spline paths','spline',['workspace-example-spline']],
      ['group-forcefield-example','Wind fields','forcefield',['wind']],
    ].map(([Id,Name,Owner,Members]) => ({Id, Name, Panel:'group', Icon:'folder-generic', Parent:null, Description:'Workspace layer', WorkspaceLayerOwner:Owner, WorkspaceLayers:[Owner], WorkspaceMembers:Members})),
  ];
  const ids = new Set(Rows.map(row=>row.Id));
  return [...Rows, ...examples.filter(row=>!ids.has(row.Id))];
}
