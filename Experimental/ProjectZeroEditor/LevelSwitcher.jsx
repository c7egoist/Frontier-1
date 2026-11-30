import React, { useEffect, useId, useRef, useState } from "react";
import { Check, ChevronDown, Plus, Pencil, Trash2, Box, Car, Folder, RotateCcw } from "lucide-react";
import { Icon } from "./Inspectors.jsx";
import { LobbyChoices } from "./LobbyData.js";
import "./LevelSwitcher.css";

const Descriptions = {
  "lobby-1": "Photographic cyclorama · studio lighting",
  "lobby-2": "Forest soundstage · rocks, ferns and wind",
  "lobby-3": "Racing garage · grandstands and pit equipment",
  "training-arena": "Driving practice · ramps, slalom and obstacles",
  thunderdrome: "Banked oval · starting grid and stadium",
};
export default function LevelSwitcher({ Active, Rows, Switch, OpenProjects, Catalogue, NameOf, Create, Rename, Delete, Restore }) {
  const [Open, SetOpen] = useState(false), [Editing, SetEditing] = useState(null), [Draft, SetDraft] = useState('');
  const Root = useRef(null), Trigger = useRef(null), MenuId = useId();
  const Objects = Rows.filter(row => row.Preview || row.Panel === "geometry" || row.Panel === "vehicle-asset").length;
  const Vehicles = Rows.filter(row => row.Panel === "vehicle-asset").length;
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
    const Title = NameOf(Id), Symbol = Kind === 'Drivable' ? Car : Kind === 'Scene' ? Folder : Box;
    return <div className="level-item-row" key={Id || "scene"}>
      <button type="button" className="level-item" data-level-id={Id || "scene"} aria-current={Active === Id ? "true" : undefined} onClick={() => Choose(Id)}>
        <span className={'level-item-icon '+Kind.toLowerCase()}><Symbol size={16}/></span>
        <span className="level-item-copy"><strong>{Title}</strong><small>{Description}</small></span>
        {Active === Id && <Check className="level-check" size={14} aria-label="Selected" />}
      </button>
      <div className="level-actions"><button type="button" aria-label={`Rename ${Title}`} title="Rename level" onClick={()=>{SetEditing({type:'rename', id:Id}); SetDraft(Title);}}><Pencil size={13}/></button>
        {Id && <button type="button" aria-label={`Delete ${Title}`} title="Delete level" onClick={()=>{if (window.confirm(`Delete “${Title}” and its saved edits?${LobbyChoices.some(level=>level.Id===Id) ? ' The built-in template can be restored later.' : ' This cannot be undone.'}`)) Delete(Id);}}><Trash2 size={13}/></button>}
      </div>
    </div>;
  };
  const visible = LobbyChoices.filter(level=>!Catalogue.deleted.includes(level.Id));
  return <div className="level-switcher" ref={Root}>
    <button type="button" className="level-trigger" ref={Trigger} aria-label="Switch level" aria-expanded={Open} aria-controls={MenuId} onClick={() => SetOpen(!Open)}>
      <Icon Name="folder-scene" Size={18} /><span className="level-trigger-copy"><strong>{NameOf(Active)}</strong><small>{Vehicles} vehicle{Vehicles === 1 ? "" : "s"} · {Objects} object{Objects === 1 ? "" : "s"}</small></span><ChevronDown className={Open ? "open" : ""} size={11} strokeWidth={1.5} />
    </button>
    {Open && <section className="level-menu" id={MenuId} aria-label="Available levels">
      <header><div><small>YOUR WORLD / LEVELS</small><b>Scene library</b><span>Each level saves its own edits</span></div><button type="button" className="level-create" aria-label="New level" onClick={()=>{SetEditing({type:'create'}); SetDraft('');}}><Plus size={15}/> New</button></header>
      {Editing && Form()}
      <div className="level-menu-scroll">
        {Catalogue.custom.length > 0 && <div className="level-group"><h3>YOUR LEVELS <span>{Catalogue.custom.length}</span></h3>{Catalogue.custom.map(level=>Item(level.Id, 'Custom level · browser local', 'Custom'))}</div>}
        <div className="level-group"><h3>STUDIO STAGES</h3>{[...visible.filter(level=>!level.Training)].reverse().map(level=>Item(level.Id, Descriptions[level.Id], 'Stage'))}{Item('', 'Your original scene and edits', 'Scene')}</div>
        <div className="level-group"><h3>INTERACTIVE &amp; SIMS</h3>{visible.filter(level=>level.Training).map(level=>Item(level.Id, Descriptions[level.Id], 'Drivable'))}</div>
        {Catalogue.deleted.length > 0 && <div className="level-restore"><button type="button" onClick={Restore}><RotateCcw size={12}/> Restore removed built-in levels</button><small>Restores templates, not deleted edits</small></div>}
      </div>
      <footer><button type="button" aria-label="Project Browser" onClick={() => { SetOpen(false); OpenProjects(); }}>Project Browser <span>↗</span></button><small>PROJECT LOCAL</small></footer>
    </section>}
  </div>;
}
