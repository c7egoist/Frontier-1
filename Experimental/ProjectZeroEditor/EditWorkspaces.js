// Workspace layers annotate scene rows; they never reparent or permanently hide them.
export const WorkspaceModes = [
  { Id: "scene", Label: "Scene", Tone: "#a9b4c4", Tools: [] },
  { Id: "foliage", Label: "Foliage", Tone: "#7ddc9d", Tools: ["Paint", "Erase", "Scatter", "Select"] },
  { Id: "hair", Label: "Hair & fur", Tone: "#daa5f4", Tools: ["Comb", "Length", "Density", "Smooth"] },
  { Id: "landscape", Label: "Landscape", Tone: "#e9ba78", Tools: ["Sculpt", "Flatten", "Smooth", "Paint"] },
  { Id: "spline", Label: "Spline", Tone: "#80c4f3", Tools: ["Draw", "Points", "Tangent", "Split"] },
  { Id: "forcefield", Label: "Force fields", Tone: "#e598a9", Tools: ["Create", "Shape", "Strength", "Falloff"] },
];
// Object tools have separate workspace memberships while editing a selected scene object.
export const ObjectWorkspaceModes = [
  { Id: "object-uv", Tool: "uv", Label: "UV", Tone: "#80c4f3" },
  { Id: "object-paint", Tool: "paint", Label: "Texture paint", Tone: "#e9a9cf" },
  { Id: "object-material", Tool: "material", Label: "Material", Tone: "#c8b3e5" },
  { Id: "object-bake", Tool: "bake", Label: "Baking", Tone: "#f0bf7b" },
  { Id: "object-fracture", Tool: "fracture", Label: "Fracture", Tone: "#edb38b" },
  { Id: "object-lod", Tool: "lod", Label: "Nanite", Tone: "#d2adf0" },
  { Id: "object-capture", Tool: "capture", Label: "Icon capture", Tone: "#a6c1dd" },
];

const Valid = new Set([...WorkspaceModes, ...ObjectWorkspaceModes].map((Mode) => Mode.Id));
const EnvironmentPanels = new Set(["atmosphere", "sun", "moon", "stars", "wind", "height-fog", "aerial-fog", "local-fog", "clouds", "local-cloud", "precipitation", "rainbow", "god-rays", "environment-light"]);
export const WorkspaceMode = (Id) => [...WorkspaceModes, ...ObjectWorkspaceModes].find((Mode) => Mode.Id === Id) || WorkspaceModes[0];
export function DirectLayers(Row) {
  if (Array.isArray(Row.WorkspaceLayers)) return Row.WorkspaceLayers.filter((Id) => Valid.has(Id) && Id !== "scene");
  const Name = `${Row.Panel || ""} ${Row.Name || ""}`.toLowerCase();
  return [
    ...(Row.Panel === "fern" || /foliage|plants?/.test(Name) ? ["foliage"] : []),
    ...(/landscape|terrain/.test(Name) ? ["landscape"] : []),
    ...(/spline/.test(Name) ? ["spline"] : []),
    ...(/force.?field/.test(Name) ? ["forcefield"] : []),
  ];
}
export function WorkspaceReason(Rows, Row, Id, ById = new Map(Rows.map((Each) => [Each.Id, Each]))) {
  if (Row.Id === "camera") return "context";
  // An owned layer is a real collection boundary: its children never leak into
  // another workspace merely because they are usually shared scene context.
  for (let Owner = Row, Trail = new Set(); Owner && !Trail.has(Owner.Id); Owner = ById.get(Owner.Parent)) {
    Trail.add(Owner.Id);
    if (Owner.WorkspaceLayerOwner && Owner.WorkspaceLayerOwner !== Id) return null;
  }
  let At = Row;
  const Seen = new Set();
  while (At && !Seen.has(At.Id)) {
    Seen.add(At.Id);
    if (At.Id === "world" || At.Id === "cameras" || (At.Panel === "camera" || EnvironmentPanels.has(At.Panel)) || /force.?field/i.test(`${At.Panel || ""} ${At.Name || ""}`)) return "context";
    if (DirectLayers(At).includes(Id)) return At.Id === Row.Id ? "direct" : "inherited";
    At = ById.get(At.Parent);
  }
  return null;
}
export function WorkspaceMembership(Rows, Id) {
  const ById = new Map(Rows.map((Row) => [Row.Id, Row]));
  if (Id === "scene") return new Set(ById.keys());
  const Members = new Set(Rows.filter((Row) => WorkspaceReason(Rows, Row, Id, ById)).map((Row) => Row.Id));
  // Retain the ancestry needed to navigate to members, without including their unrelated siblings.
  for (const Member of [...Members]) {
    let At = ById.get(Member);
    const Seen = new Set();
    while (At?.Parent && !Seen.has(At.Parent)) { Seen.add(At.Parent); Members.add(At.Parent); At = ById.get(At.Parent); }
  }
  return Members;
}

// Named UV layers are normal workspace-owned collection rows. The optional
// UvMembers references let a layer group objects without moving their scene
// hierarchy; physically nested objects also remain members of the layer.
export function UvLayerObjects(Rows, Layer) {
  if (!Layer) return new Set();
  const ById = new Map(Rows.map((Row) => [Row.Id, Row]));
  const Explicit = new Set(Array.isArray(Layer.UvMembers) ? Layer.UvMembers : []);
  return new Set(Rows.filter((Row) => {
    const Seen = new Set();
    for (let At = Row; At && !Seen.has(At.Id); At = ById.get(At.Parent)) {
      Seen.add(At.Id);
      if (At.Id === Layer.Id || Explicit.has(At.Id)) return true;
    }
    return false;
  }).map((Row) => Row.Id));
}

export function SeedUvLayers(Rows, Revision) {
  if (Revision >= 1) return Rows;
  const Has = new Set(Rows.map((Row) => Row.Id));
  const Demos = [
    { Id: "group-uv-demo-objects", Name: "UV Objects", Members: ["cube", "sphere", "cylinder", "torus", "cone"] },
    { Id: "group-uv-demo-vehicles", Name: "UV Vehicles", Members: ["vehicle", "offroad-vehicle", "pickup-truck"] },
  ];
  return [...Rows, ...Demos.filter((Demo) => !Has.has(Demo.Id) && Demo.Members.some((Id) => Has.has(Id))).map((Demo) => ({
    Id: Demo.Id, Name: Demo.Name, Panel: "group", Icon: "folder-generic", Parent: null,
    Description: "UV workspace layer", WorkspaceLayerOwner: "object-uv", WorkspaceLayers: ["object-uv"], UvMembers: Demo.Members.filter((Id) => Has.has(Id)),
  }))];
}

// Surface-workspace layers, like UV layers, reference scene objects rather than
// stealing them from another workspace's collection. Physical descendants of a
// layer remain members too. UvMembers stays supported for existing scenes.
export function NamedLayerObjects(Rows, Layer) {
  if (!Layer) return new Set();
  return UvLayerObjects(Rows, { ...Layer, UvMembers: Layer.WorkspaceLayerOwner === 'object-uv' ? Layer.UvMembers : Layer.WorkspaceMembers });
}
export function SeedSurfaceLayers(Rows, Revision) {
  if (Revision >= 2) return Rows;
  const Has = new Set(Rows.map((Row) => Row.Id));
  const Members = ['cube','sphere','cylinder','torus','cone'].filter((Id) => Has.has(Id));
  if (!Members.length) return Rows;
  const Defaults = [
    ...(Revision >= 1 ? [] : [
      { Id:'group-paint-demo-objects', Name:'Texture Paint Objects', WorkspaceLayerOwner:'object-paint' },
      { Id:'group-bake-demo-objects', Name:'Baking Objects', WorkspaceLayerOwner:'object-bake' },
    ]),
    { Id:'group-material-demo-objects', Name:'Material Objects', WorkspaceLayerOwner:'object-material' },
  ];
  return [...Rows, ...Defaults.filter((Layer) => !Has.has(Layer.Id)).map((Layer) => ({ ...Layer, Panel:'group', Icon:'folder-generic', Parent:null, Description:'Workspace layer', WorkspaceLayers:[Layer.WorkspaceLayerOwner], WorkspaceMembers:Members.slice() }))];
}
