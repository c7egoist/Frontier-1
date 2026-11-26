import React, { useEffect, useRef, useState } from "react";
import { Leaf, Scissors, Mountain, Spline, Orbit, MousePointer2, Brush, Eraser, Grid2X2, Move, Wind, ChevronLeft, ChevronRight, Layers, LockKeyhole, Box, Paintbrush, Flame, ScanLine, Combine, RotateCw, Maximize, Pin, Link, Lasso, FlipHorizontal2, AlignHorizontalDistributeCenter, Waves, SquareDashedMousePointer, Scissors as CutIcon } from "lucide-react";
import { WorkspaceModes, WorkspaceMode, ObjectWorkspaceModes, DirectLayers, WorkspaceReason } from "./EditWorkspaces.js";
import "./EditWorkspaces.css";

const Icons = { scene: MousePointer2, foliage: Leaf, hair: Scissors, landscape: Mountain, spline: Spline, forcefield: Orbit, "object-uv": Grid2X2, "object-sdf": ScanLine, "object-paint": Paintbrush, "object-bake": Flame, "object-lod": Box };
const ToolIcons = { Paint: Brush, Erase: Eraser, Scatter: Grid2X2, Select: MousePointer2, Comb: Wind, Length: Move, Density: Grid2X2, Smooth: Brush, Sculpt: Mountain, Flatten: Move, Draw: Spline, Points: Grid2X2, Tangent: Move, Split: Scissors, Create: Orbit, Shape: Orbit, Strength: Wind, Falloff: Grid2X2 };

export function WorkspaceToolbar({ Mode, SetMode, CreateForcefield }) {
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
  const UvTools = [["Select", MousePointer2], ["Box select", SquareDashedMousePointer], ["Lasso", Lasso], ["Move", Move], ["Rotate", RotateCw], ["Scale", Maximize], ["Unwrap", Grid2X2], ["Pack", Combine], ["Mark seam", CutIcon], ["Pin", Pin], ["Stitch", Link], ["Mirror", FlipHorizontal2], ["Relax", Waves], ["Align", AlignHorizontalDistributeCenter]];
  const Rail = (Workspace) => Workspace.Tool === "uv" ? <>{UvTools.map(([Name, Glyph]) => <button type="button" key={Name} disabled title={`${Name} toolbar tool is planned; use the UV inspector and split view for existing operations`}><Glyph size={15}/><span>{Name}</span></button>)}</> : Workspace.Tool ? <span className="ew-hint">{Workspace.Label} · selected object <small>· browser authoring preview</small></span> : Workspace.Id === "scene" ? <span className="ew-hint"><MousePointer2 size={14} /> Scene selection active <small>· choose a workspace for specialized tools</small></span> : <>{Workspace.Tools.map((Tool) => { const ToolIcon = ToolIcons[Tool]; return <button type="button" key={Tool} disabled={!(Workspace.Id === "forcefield" && Tool === "Create")} onClick={Workspace.Id === "forcefield" && Tool === "Create" ? CreateForcefield : undefined} title={Workspace.Id === "forcefield" && Tool === "Create" ? "Add a radial force-field preview actor" : `${Tool} is planned, not connected yet`}><ToolIcon size={15} /><span>{Tool}</span></button>; })}<span className="ew-planned">{Workspace.Id === "forcefield" ? "PREVIEW ONLY" : "COMING LATER"}</span></>;
  return <div className="edit-workspace-toolbar" data-workspace-toolbar={Selected.Id} style={{ "--workspace-tone": Selected.Tone }}>
    <div className="ew-switch"><button type="button" aria-label="Previous workspace" onClick={() => Pick(Index - 1)}><ChevronLeft size={14} /></button>
      <div className="ew-animated" key={Selected.Id} data-direction={Direction}><span className="ew-mode-icon"><ModeIcon size={16} /></span><span className="ew-mode-copy"><small>EDIT WORKSPACE</small><b>{Selected.Label}</b></span></div>
      <button type="button" aria-label="Next workspace" onClick={() => Pick(Index + 1)}><ChevronRight size={14} /></button>
    </div>
    <label className="ew-select"><span>Workspace</span><select aria-label="Edit workspace" value={Selected.Id} onChange={(Event) => { const Next = AllModes.findIndex((Item) => Item.Id === Event.target.value); Pick(Next); }}><optgroup label="Scene workspaces">{WorkspaceModes.map((Item) => <option value={Item.Id} key={Item.Id}>{Item.Label}</option>)}</optgroup><optgroup label="Object workspaces">{ObjectWorkspaceModes.map((Item) => <option value={Item.Id} key={Item.Id}>{Item.Label}</option>)}</optgroup></select></label>
    <div className="ew-divider" />
    {Selected.Tool === "uv" && <span className="ew-planned" title="Toolbar buttons are placeholders; existing UV operations remain in the inspector">STUBS · SCROLL →</span>}
    <div className="ew-tool-window">
      {Leaving && <div className="ew-tool-rail ew-leaving" aria-hidden="true" inert="" data-direction={Direction}>{Rail(Leaving)}</div>}
      <div className="ew-tool-rail" role="toolbar" aria-label={`${Selected.Label} tools`} key={`tools-${Selected.Id}`} data-direction={Direction}>{Rail(Selected)}</div>
    </div>
  </div>;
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
    {Open && <div className="layer-modal-backdrop" onMouseDown={(Event) => { if (Event.target === Event.currentTarget) SetOpen(false); }} onKeyDown={(Event) => { if (Event.key === "Escape") SetOpen(false); }}>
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
    </div>}
  </>;
}
