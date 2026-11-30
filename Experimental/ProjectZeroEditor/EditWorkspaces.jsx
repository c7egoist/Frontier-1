import WorkspaceToolGroup from "./WorkspaceToolGroup.jsx";
import React, { useEffect, useRef, useState } from "react";
import { createPortal } from "react-dom";
import { Leaf, Scissors, Mountain, Spline, Orbit, MousePointer2, Brush, Eraser, Grid2X2, Move, Wind, ChevronLeft, ChevronRight, Layers, LockKeyhole, Box, Paintbrush, Flame, ScanLine, Combine, RotateCw, Maximize, Pin, Link, Lasso, FlipHorizontal2, AlignHorizontalDistributeCenter, Waves, SquareDashedMousePointer, CircleDashed, Scissors as CutIcon } from "lucide-react";
import { WorkspaceModes, WorkspaceMode, ObjectWorkspaceModes, DirectLayers, WorkspaceReason } from "./EditWorkspaces.js";
import "./EditWorkspaces.css";

const Icons = { scene: MousePointer2, foliage: Leaf, hair: Scissors, landscape: Mountain, spline: Spline, forcefield: Orbit, "object-uv": Grid2X2, "object-paint": Paintbrush, "object-bake": Flame, "object-lod": Box };
const ToolIcons = { Paint: Brush, Erase: Eraser, Scatter: Grid2X2, Select: MousePointer2, Comb: Wind, Length: Move, Density: Grid2X2, Smooth: Brush, Sculpt: Mountain, Flatten: Move, Draw: Spline, Points: Grid2X2, Tangent: Move, Split: Scissors, Create: Orbit, Shape: Orbit, Strength: Wind, Falloff: Grid2X2, Move, Rotate: RotateCw, Scale: Maximize, Orbit: Orbit, Frame: Maximize, Inspect: ScanLine, Preview: Box, Analyze: Grid2X2, Level: Layers };

export function WorkspaceToolbar({ Mode, SetMode, CreateForcefield, SwitchTarget }) {
  const AllModes = [...WorkspaceModes, ...ObjectWorkspaceModes];
  const Selected = AllModes.find((Each) => Each.Id === Mode) || WorkspaceModes[0];
  const Index = AllModes.indexOf(Selected);
  const [Direction, SetDirection] = useState("next");
  const [Leaving, SetLeaving] = useState(null);
  const Timer = useRef(null);
  useEffect(() => () => clearTimeout(Timer.current), []);
  const Pick = (Next) => {
    const Target = AllModes[(Next + AllModes.length) % AllModes.length];
    if (Target.Id === Selected.Id) return;
    SetDirection(Next < Index ? "previous" : "next");
    SetLeaving(Selected);
    clearTimeout(Timer.current);
    Timer.current = setTimeout(() => SetLeaving(null), 320);
    SetMode(Target.Id);
  };
  const ModeIcon = Icons[Selected.Id];
  const Rail = (Workspace) => {
    if (["uv", "paint", "bake"].includes(Workspace.Tool)) return <span className="ew-hint">{Workspace.Label} <small>· tools below</small></span>;
    const Tools = Workspace.Id === "scene" ? ["Select", "Move", "Rotate", "Scale", "Orbit", "Frame"] : Workspace.Tool === "lod" ? ["Select", "Level", "Preview", "Analyze"] : Workspace.Tools;
    return <>{Tools.map((Tool, Index) => { if (Workspace.Id === "scene" && Tool === "Move") return <WorkspaceToolGroup key="Transform" label="Transform" items={["Move", "Rotate", "Scale"].map(name => ({name, icon:ToolIcons[name], planned:true}))} />; if (Workspace.Id === "scene" && ["Rotate", "Scale"].includes(Tool)) return null; const ToolIcon = ToolIcons[Tool]; const Real = Workspace.Id === "forcefield" && Tool === "Create"; const Tip = Real ? "Add a radial force-field preview actor" : `${Tool} · planned tool`; return <span className="ew-tool-wrap" key={Tool} title={Tip}><button type="button" aria-label={Tool} style={{ "--tool-color": ["#75cafa", "#bfa0ff", "#ef9f9e", "#f1bf78", "#9de1ae"][Index % 5] }} disabled={!Real} onClick={Real ? CreateForcefield : undefined} title={Tip}><ToolIcon size={16} /></button></span>; })}<span className="ew-planned">{Workspace.Id === "forcefield" ? "PREVIEW ONLY" : "TOOLS PLANNED"}</span></>;
  };
  const Switch = <div className="ew-workspace-switcher" style={{ "--workspace-tone": Selected.Tone }}>
    <div className="ew-switch"><button type="button" aria-label="Previous workspace" onClick={() => Pick(Index - 1)}><ChevronLeft size={14} /></button>
      <div className="ew-animated" key={Selected.Id} data-direction={Direction}><span className="ew-mode-icon"><ModeIcon size={16} /></span><span className="ew-mode-copy"><small>EDIT WORKSPACE</small><b>{Selected.Label}</b></span></div>
      <button type="button" aria-label="Next workspace" onClick={() => Pick(Index + 1)}><ChevronRight size={14} /></button>
    </div>
    <label className="ew-select"><span>Workspace</span><select aria-label="Edit workspace" value={Selected.Id} onChange={(Event) => { const Next = AllModes.findIndex((Item) => Item.Id === Event.target.value); Pick(Next); }}><optgroup label="Scene workspaces">{WorkspaceModes.map((Item) => <option value={Item.Id} key={Item.Id}>{Item.Label}</option>)}</optgroup><optgroup label="Object workspaces">{ObjectWorkspaceModes.map((Item) => <option value={Item.Id} key={Item.Id}>{Item.Label}</option>)}</optgroup></select></label>
  </div>;
  return <>{SwitchTarget && createPortal(Switch, SwitchTarget)}
    {!["uv", "paint", "bake"].includes(Selected.Tool) && <div className="edit-workspace-toolbar" data-workspace-toolbar={Selected.Id} style={{ "--workspace-tone": Selected.Tone }}>
      <div className="ew-tool-window">
        {Leaving && !["uv", "paint", "bake"].includes(Leaving.Tool) && <div className="ew-tool-rail ew-leaving" aria-hidden="true" inert="" data-direction={Direction}>{Rail(Leaving)}</div>}
        <div className="ew-tool-rail" role="toolbar" aria-label={`${Selected.Label} tools`} key={`tools-${Selected.Id}`} data-direction={Direction}>{Rail(Selected)}</div>
      </div>
    </div>}
  </>;
}

export function WorkspaceLayerBar({ Mode, Rows, PatchRow, Isolate, SetIsolate, ShowAll = false, SetShowAll = null }) {
  const [Open, SetOpen] = useState(false);
  const Selected = WorkspaceMode(Mode);
  const ById = new Map(Rows.map((Row) => [Row.Id, Row]));
  if (Selected.Id === "scene") return <div className="layer-bar"><Layers size={14} /><span>All scene layers</span><small>Full outliner</small></div>;
  return <>
    <div className="layer-bar" style={{ "--workspace-tone": Selected.Tone }}><Layers size={14} /><span>{Selected.Label} layer</span>
      {SetShowAll && <button type="button" className="layer-edit" aria-label="Show only this workspace layer" aria-pressed={!ShowAll} onClick={() => SetShowAll(!ShowAll)}>{ShowAll ? "All objects" : "Layer only"}</button>}
      <button type="button" className="layer-edit" onClick={() => SetOpen(true)} aria-label={`Edit ${Selected.Label} layer`}>Edit layer</button>
      <button type="button" className={"layer-isolate" + (Isolate ? " active" : "")} aria-label="Isolate workspace in viewport" aria-pressed={Isolate} onClick={() => SetIsolate(!Isolate)}>Isolate</button>
    </div>
    {Open && createPortal(<div className="layer-modal-backdrop" onMouseDown={(Event) => { if (Event.target === Event.currentTarget) SetOpen(false); }} onKeyDown={(Event) => { if (Event.key === "Escape") SetOpen(false); }}>
      <section className="layer-modal" role="dialog" aria-modal="true" aria-label={`${Selected.Label} layer objects`}>
        <header><div><small>WORKSPACE LAYER</small><h2>{Selected.Label}</h2></div><button type="button" autoFocus aria-label="Close layer editor" onClick={() => SetOpen(false)}>×</button></header>
        <p>Choose objects or folders to keep in this workspace. A folder includes its descendants. World, cameras and force fields stay as shared context.</p>
        <div className="layer-list">{Rows.filter((Row) => Row.Panel !== "object-component" && Row.Panel !== "vehicle-component" && (!Row.WorkspaceLayerOwner || Row.WorkspaceLayerOwner === Selected.Id)).map((Row) => {
          const Layers = DirectLayers(Row), Reason = WorkspaceReason(Rows, Row, Selected.Id, ById);
          const Shared = Reason === "context", Inherited = Reason === "inherited";
          let Owner = Row, Foreign = false; const Seen = new Set();
          while (Owner && !Seen.has(Owner.Id)) { Seen.add(Owner.Id); if (Owner.WorkspaceLayerOwner && Owner.WorkspaceLayerOwner !== Selected.Id) { Foreign = true; break; } Owner = ById.get(Owner.Parent); }
          return <label key={Row.Id} className="layer-list-row"><input type="checkbox" aria-label={`Include ${Row.Name} in ${Selected.Label} layer`} checked={!!Reason} disabled={Shared || Inherited || Foreign} onChange={(Event) => PatchRow(Row.Id, { WorkspaceLayers: Event.target.checked ? [...Layers, Selected.Id] : Layers.filter((Id) => Id !== Selected.Id) })} /><span><b>{Row.Name}</b><small>{Foreign ? "Owned by another workspace layer" : Shared ? "Shared context" : Inherited ? "Included through a folder" : Row.Panel === "group" ? "Folder · includes children" : Row.Description || Row.Panel}</small></span></label>;
        })}</div>
        <footer><LockKeyhole size={13} /> Layer membership is saved with the scene; it doesn't move objects. <button type="button" onClick={() => SetOpen(false)}>Done</button></footer>
      </section>
    </div>, document.body)}
  </>;
}

const UvTools = [["Select", MousePointer2], ["Box select", SquareDashedMousePointer], ["Lasso", Lasso], ["Move", Move], ["Rotate", RotateCw], ["Scale", Maximize], ["Unwrap", Grid2X2], ["Pack", Combine], ["Mark seam", CutIcon], ["Pin", Pin], ["Stitch", Link], ["Mirror", FlipHorizontal2], ["Relax", Waves], ["Align", AlignHorizontalDistributeCenter], ["Circle select", CircleDashed], ["Split islands", CutIcon], ["Seam brush", Brush], ["Clear seam", Eraser], ["Unpin", Pin], ["Select linked", Link], ["Select all", SquareDashedMousePointer], ["Invert selection", SquareDashedMousePointer], ["Vertex selection", MousePointer2], ["Edge selection", Spline], ["Face selection", Box], ["Island selection", Grid2X2], ["UV selection", MousePointer2], ["Smart UV project", Grid2X2], ["Box projection", Box], ["Cylindrical projection", Orbit], ["Spherical projection", Orbit], ["Camera projection", ScanLine], ["Follow quads", Grid2X2], ["Stack islands", Layers], ["Unstack islands", Layers], ["Fill empty pockets", Combine], ["Equalize texel density", Grid2X2], ["Average island scale", Maximize], ["Rectify quads", Grid2X2], ["Undo", RotateCw], ["Redo", RotateCw]];
const SceneTools = [["Select", MousePointer2], ["Box select", SquareDashedMousePointer], ["Move", Move], ["Rotate", RotateCw], ["Scale", Maximize], ["Orbit", Orbit], ...UvTools.filter(([Name]) => !["Select", "Box select", "Move", "Rotate", "Scale"].includes(Name))];
export function UvViewHeaders({ Split, Mode, SetMode, Editable, Debug }) {
  const Colours = ['#75cafa','#bfa0ff','#ef9f9e','#f1bf78','#9de1ae','#84d6d0','#ed9bc0'];
  const Planned = <optgroup label="Planned debug views"><option disabled value="stretch">Stretch</option><option disabled value="angle">Angular distortion</option><option disabled value="area">Area distortion</option><option disabled value="density">Texel density</option><option disabled value="overlap">Overlapping UVs</option><option disabled value="flipped">Flipped faces</option><option disabled value="seams">Seams</option></optgroup>;
  const selection = ['Select','Box select','Lasso','Circle select','Vertex selection','Edge selection','Face selection','Island selection','UV selection','Select linked','Select all','Invert selection'];
  const projection = ['Smart UV project','Box projection','Cylindrical projection','Spherical projection','Camera projection','Follow quads'];
  const makeItems = (names) => names.map(name => { const entry=UvTools.find(([candidate])=>candidate===name); return {name,icon:entry?.[1] || MousePointer2,planned:true}; });
  const selectItems = [...makeItems(selection), {name:'Select loop',icon:Link,children:makeItems(['Edge loop','Ring loop'])}, ...makeItems(['Random selection'])];
  const Header = (Title, Tools, Label, IsScene) => <div className="uv-view-header"><div className="uv-view-tools" role="toolbar" aria-label={Label}>{Tools.map(([Name, Icon], Index) => {
    if (Name === 'Select') return <WorkspaceToolGroup key="selection" label="Select" items={selectItems}/>;
    if (selection.includes(Name)) return null;
    if (Name === 'Smart UV project') return <WorkspaceToolGroup key="projection" label="Projection" tone="#edc181" items={makeItems(projection)}/>;
    if (projection.includes(Name)) return null;
    return <span key={Name} title={`${Name} · planned tool`}><button type="button" aria-disabled="true" aria-label={Name} title={`${Name} · planned tool`} style={{'--tool-color':Colours[Index % Colours.length]}}><Icon size={16} /></button></span>;
  })}</div><label className="uv-debug"><span className="sr-only">{IsScene ? 'Viewport UV debug' : '2D UV debug'}</span><select aria-label={IsScene ? 'Viewport UV debug' : '2D UV debug'} value={IsScene ? Mode : 'layout'} onChange={IsScene ? (Event) => SetMode(Event.target.value) : undefined} title="UV debug views; planned views are disabled">{IsScene ? <><option value="checker">Checker</option><option value="islands">{Editable ? "Island colours" : "Original material"}</option><option value="seams">{Editable ? "Checker + seams" : "Checker · seams planned"}</option></> : <option value="layout">Layout</option>}{IsScene ? <optgroup label="Planned debug views"><option disabled value="stretch">Stretch</option><option disabled value="angle">Angular distortion</option><option disabled value="area">Area distortion</option><option disabled value="density">Texel density</option><option disabled value="overlap">Overlapping UVs</option><option disabled value="flipped">Flipped faces</option></optgroup> : Planned}</select></label>{IsScene && Debug}</div>;
  return <div className={'uv-view-headers' + (Split ? ' split' : '')}>{Header('3D VIEWPORT', SceneTools, '3D viewport tools', true)}{Split && Header('UV / UDIM EDITOR', UvTools, 'UV tools', false)}</div>;
}

export function UvLayerBar({ LayerList, Active, SetActive, Rows, Members, PatchRow, Isolate, SetIsolate, Mode = "object-uv" }) {
  const [Open, SetOpen] = useState(false);
  const Label = WorkspaceMode(Mode).Label;
  const Field = Mode === "object-uv" ? "UvMembers" : "WorkspaceMembers";
  const ExplicitMembers = Array.isArray(Active?.[Field]) ? Active[Field] : [];
  const List = Rows.filter((Row) => Row.Panel !== 'group' && Row.Panel !== 'object-component' && Row.Panel !== 'vehicle-component' && Row.Id !== 'camera');
  return <>
    <div className="uv-layer-bar"><div className="uv-layer-label"><Layers size={14}/><span>{Label.toUpperCase()} LAYER</span></div>
      <select aria-label={`Active ${Label} layer`} value={Active?.Id || ''} onChange={(Event) => SetActive(Event.target.value)}>{!LayerList.length && <option value="">No {Label} layers</option>}{LayerList.map((Layer) => <option key={Layer.Id} value={Layer.Id}>{Layer.Name}</option>)}</select>
      <button type="button" disabled={!Active} onClick={() => SetOpen(true)} aria-label={`Edit active ${Label} layer`}>Edit objects</button>
      <button type="button" className={Isolate ? 'active' : ''} aria-label="Isolate workspace in viewport" aria-pressed={Isolate} onClick={() => SetIsolate(!Isolate)}>Isolate</button>
    </div>
    {Open && Active && createPortal(<div className="layer-modal-backdrop" onMouseDown={(Event) => { if (Event.target === Event.currentTarget) SetOpen(false); }} onKeyDown={(Event) => { if (Event.key === 'Escape') SetOpen(false); }}>
      <section className="layer-modal" role="dialog" aria-modal="true" aria-label={`Edit ${Active.Name} objects`}><header><div><small>{Label.toUpperCase()} LAYER</small><h2>{Active.Name}</h2></div><button type="button" autoFocus aria-label="Close layer editor" onClick={() => SetOpen(false)}>×</button></header>
        <p>Choose scene objects for this {Label} layer. Membership does not move them in the scene. Objects inside this layer's folder are included automatically.</p>
        <div className="layer-list">{List.map((Row) => { const Explicit = ExplicitMembers.includes(Row.Id); const Inherited = Members.has(Row.Id) && !Explicit; return <label key={Row.Id} className="layer-list-row"><input type="checkbox" aria-label={`Include ${Row.Name} in ${Active.Name}`} checked={Members.has(Row.Id)} disabled={Inherited} onChange={(Event) => PatchRow(Active.Id, { [Field]: Event.target.checked ? [...ExplicitMembers, Row.Id] : ExplicitMembers.filter((Id) => Id !== Row.Id) })} /><span><b>{Row.Name}</b><small>{Inherited ? 'Included through a folder' : Row.Description || Row.Panel}</small></span></label>; })}</div>
        <footer><LockKeyhole size={13}/> Saved with the scene <button type="button" onClick={() => SetOpen(false)}>Done</button></footer>
      </section></div>, document.body)}
  </>;
}

// Keep the workspace toolbar legible when a selected scene item is not yet
// supported by the in-scene paint/bake engines. These controls never pretend to work.
export function SurfaceUnavailableTools({ Tool, Reason = "select a supported primitive" }) {
  const PaintTools = [["Brush", Brush], ["Eraser", Eraser], ["Soften", Waves], ["Fill", Paintbrush], ["Pick", MousePointer2]];
  const BakeTools = [["Select", MousePointer2], ["Orbit", Orbit], ["Frame", Maximize]];
  const Label = Tool === "paint" ? "Texture paint tools" : "Baking tools";
  const Tones = ["#75cafa", "#bfa0ff", "#ef9f9e", "#f1bf78", "#9de1ae"];
  return <div className="uv-view-headers"><div className="uv-view-header"><div className="uv-view-tools" role="toolbar" aria-label={Label}>{(Tool === "paint" ? PaintTools : BakeTools).map(([Name, Icon], Index) => <button key={Name} type="button" aria-disabled="true" aria-label={Name} title={`${Name} · ${Reason}`} style={{ "--tool-color": Tones[Index % Tones.length] }}><Icon size={16}/></button>)}</div></div></div>;
}
