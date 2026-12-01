import React, { useEffect, useId, useRef, useState } from "react";
import { Check, ChevronDown, Plus, Pencil, Trash2, RotateCcw, Camera, ArrowUpRight, ImageOff } from "lucide-react";
import { Icon } from "./Inspectors.jsx";
import { LobbyChoices } from "./LobbyData.js";
import { DefaultLevelPreviews, LevelPreviewKey, ReadLevelPreview } from "./LevelPreviewImages.js";
import "./LevelSwitcher.css";

const Descriptions = {
  "lobby-1": "Photographic cyclorama · studio lighting",
  "lobby-2": "Forest soundstage · rocks, ferns and wind",
  "lobby-3": "Racing garage · grandstands and pit equipment",
  "training-arena": "Driving practice · ramps, slalom and obstacles",
  thunderdrome: "Banked oval · starting grid and stadium",
};
export default function LevelSwitcher({ Project, CaptureScene, Active, Rows, Switch, OpenProjects, Catalogue, NameOf, Create, Rename, Delete, Restore }) {
  const [Open, SetOpen] = useState(false), [Editing, SetEditing] = useState(null), [Draft, SetDraft] = useState('');
  const [PreviewRevision, RefreshPreviews] = useState(0), [CaptureMessage, SetCaptureMessage] = useState('');
  const Root = useRef(null), Trigger = useRef(null), MenuId = useId();
  const Objects = Rows.filter(row => row.Preview || row.Panel === "geometry" || row.Panel === "vehicle-asset").length;
  const Vehicles = Rows.filter(row => row.Panel === "vehicle-asset").length;
  const Capture = (Notify = false) => {
    const image = CaptureScene?.current?.(Active);
    if (!image) { if (Notify) SetCaptureMessage('Open the 3D scene view to capture a preview.'); return false; }
    try { localStorage.setItem(LevelPreviewKey(Project, Active), image); RefreshPreviews(value=>value+1); if (Notify) SetCaptureMessage('Preview updated from the current scene view.'); return true; }
    catch { if (Notify) SetCaptureMessage('Preview could not be saved in browser storage.'); return false; }
  };
  const Toggle = () => { if (!Open) { SetCaptureMessage(''); Capture(); } SetOpen(!Open); };
  const Choose = Id => { if (Switch(Id) !== false) { SetOpen(false); SetEditing(null); Trigger.current?.focus(); } };
  useEffect(() => {
    if (!Open) return;
    const Outside = event => { if (!Root.current?.contains(event.target)) { SetOpen(false); SetEditing(null); } };
    const Escape = event => { if (event.key === "Escape") { event.preventDefault(); event.stopPropagation(); if (Editing) SetEditing(null); else { SetOpen(false); Trigger.current?.focus(); } } };
    document.addEventListener("pointerdown", Outside); document.addEventListener("keydown", Escape, true);
    return () => { document.removeEventListener("pointerdown", Outside); document.removeEventListener("keydown", Escape, true); };
  }, [Open, Editing]);
  const Form = () => <form className="level-edit" onSubmit={e => { e.preventDefault(); if ((Editing.type === 'create' ? Create(Draft) : Rename(Editing.id, Draft))) { SetEditing(null); if (Editing.type === 'create') SetOpen(false); } }}>
    <label>{Editing.type === 'create' ? 'New level name' : 'Rename level'}<input autoFocus aria-label={Editing.type === 'create' ? 'New level name' : 'Rename level'} value={Draft} maxLength={80} onChange={e=>SetDraft(e.target.value)} required /></label>
    <div><button type="button" onClick={()=>SetEditing(null)}>Cancel</button><button type="submit" disabled={!Draft.trim()}>{Editing.type === 'create' ? 'Create level' : 'Save name'}</button></div>
  </form>;
  const Item = (Id, Description, Kind) => {
    const Title = NameOf(Id), Saved = ReadLevelPreview(Project, Id), Image = Saved || DefaultLevelPreviews[Id];
    return <div className="level-item-row" key={Id || "scene"}>
      <button type="button" className="level-item" data-level-id={Id || "scene"} aria-current={Active === Id ? "true" : undefined} onClick={() => Choose(Id)}>
        <span className="level-thumb">{Image ? <img src={Image} alt="" /> : <span className="level-thumb-empty"><ImageOff size={17}/><span>No preview yet</span></span>}</span>
        <span className="level-item-copy"><span className="level-item-type">{Kind === 'Drivable' ? 'DRIVING' : Kind === 'Stage' ? 'STUDIO STAGE' : Kind === 'Custom' ? 'YOUR SCENE' : 'ORIGINAL SCENE'}</span><strong>{Title}</strong><small>{Description}</small><span className="level-image-source">{Saved ? 'Saved view' : Image ? 'Default view' : 'Open scene to capture'}</span></span>
        {Active === Id && <span className="level-current"><Check size={12}/> Current</span>}
      </button>
      <div className="level-actions"><button type="button" aria-label={`Rename ${Title}`} title="Rename level" onClick={()=>{SetEditing({type:'rename', id:Id}); SetDraft(Title);}}><Pencil size={14}/></button>
        {Id && <button type="button" aria-label={`Delete ${Title}`} title="Delete level" onClick={()=>{if (window.confirm(`Delete “${Title}” and its saved edits?${LobbyChoices.some(level=>level.Id===Id) ? ' The built-in template can be restored later.' : ' This cannot be undone.'}`)) Delete(Id);}}><Trash2 size={14}/></button>}
      </div>
    </div>;
  };
  const visible = LobbyChoices.filter(level=>!Catalogue.deleted.includes(level.Id));
  return <div className="level-switcher" ref={Root}>
    <button type="button" className="level-trigger" ref={Trigger} aria-label="Switch level" aria-expanded={Open} aria-controls={MenuId} onClick={Toggle}>
      <Icon Name="folder-scene" Size={18} /><span className="level-trigger-copy"><strong>{NameOf(Active)}</strong><small>{Vehicles} vehicle{Vehicles === 1 ? "" : "s"} · {Objects} object{Objects === 1 ? "" : "s"}</small></span><ChevronDown className={Open ? "open" : ""} size={11} strokeWidth={1.5} />
    </button>
    {Open && <section className="level-menu" id={MenuId} aria-label="Available levels" data-preview-revision={PreviewRevision}>
      <header><div><small>PROJECT / SCENES</small><b>Scene library</b><span>Choose a scene to continue editing</span></div><button type="button" className="level-create" aria-label="New level" onClick={()=>{SetEditing({type:'create'}); SetDraft('');}}><Plus size={15}/> New scene</button></header>
      <div className="level-preview-toolbar"><span><i/> {NameOf(Active)} <small>is open</small></span><button type="button" onClick={()=>Capture(true)} title="Save a screenshot of the current 3D scene view"><Camera size={14}/> Capture view</button></div>
      {CaptureMessage && <div className="level-capture-message" role="status">{CaptureMessage}</div>}
      {Editing && Form()}
      <div className="level-menu-scroll">
        {Catalogue.custom.length > 0 && <div className="level-group"><h3>Your scenes <span>{Catalogue.custom.length}</span></h3>{Catalogue.custom.map(level=>Item(level.Id, 'Custom scene · browser local', 'Custom'))}</div>}
        <div className="level-group"><h3>Studio stages</h3>{[...visible.filter(level=>!level.Training)].reverse().map(level=>Item(level.Id, Descriptions[level.Id], 'Stage'))}{Item('', 'Your original scene and edits', 'Scene')}</div>
        <div className="level-group"><h3>Driving &amp; simulation</h3>{visible.filter(level=>level.Training).map(level=>Item(level.Id, Descriptions[level.Id], 'Drivable'))}</div>
        {Catalogue.deleted.length > 0 && <div className="level-restore"><button type="button" onClick={Restore}><RotateCcw size={12}/> Restore removed built-in levels</button><small>Restores templates, not deleted edits</small></div>}
      </div>
      <footer><button type="button" aria-label="Project Browser" onClick={() => { SetOpen(false); OpenProjects(); }}>Project Browser <ArrowUpRight size={13}/></button><small>Saved in this browser</small></footer>
    </section>}
  </div>;
}
