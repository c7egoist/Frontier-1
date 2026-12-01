import React from "react";
import TransformPanel from "./TransformPanel.jsx";
import { NotesEditor } from "./NotesCards.jsx";
import "./ArrayModifier.css";

export const ForcefieldTemplate = { Id: "forcefield-template", Name: "Force Field", Panel: "forcefield", Icon: "wind", Parent: "world", Description: "Radial force field · authoring preview" };
export function ForcefieldSettings(Value = {}) {
  const Num = (N, Default, Min, Max) => Number.isFinite(+N) && N !== null && N !== "" ? Math.max(Min, Math.min(Max, +N)) : Default;
  return { Radius: Num(Value?.Radius, 2, 0.1, 100), Strength: Num(Value?.Strength, 1, -100, 100), Falloff: Num(Value?.Falloff, 1, 0, 8), Enabled: Value?.Enabled !== false };
}
export default function ForcefieldPanel({ Subject, Values, Change }) {
  const Field = ForcefieldSettings(Values.Forcefield);
  const Set = (Patch) => Change("Forcefield", { ...Field, ...Patch });
  return <div className="generic-inspector" data-panel="forcefield">
    <header className="inspector-heading"><div className="breadcrumbs">Inspector / World</div><h1>{Subject.Name}</h1><p className="eyebrow">Radial force field · HTML authoring preview</p></header>
    <section className="property-card array-card" data-card="Force field"><h3>Force field</h3>
      {[["Field radius", "Radius", 0.1, 100, 0.1], ["Field strength", "Strength", -100, 100, 0.1], ["Field falloff", "Falloff", 0, 8, 0.1]].map(([Label, Key, Min, Max, Step]) => <label className="array-field" key={Key}><span>{Label}</span><input type="number" aria-label={Label} value={Field[Key]} min={Min} max={Max} step={Step} onChange={(Event) => { if (Event.target.value !== "") Set({ [Key]: +Event.target.value }); }} /></label>)}
      <label className="array-check"><input type="checkbox" checked={Field.Enabled} onChange={(Event) => Set({ Enabled: Event.target.checked })} /> Enabled</label>
      <p className="card-foot">Preview marker only: it does not apply forces or affect physics, foliage or hair.</p>
    </section>
    <TransformPanel Values={Values} Change={Change} Rows={[["Position", "m", [0, 0, 0], -100000, 100000, 0.01]]} />
    <section className="property-card notes-card" data-card="Notes"><h3>Notes</h3><NotesEditor key={Subject.Id} Values={Values} Change={Change} /></section>
  </div>;
}
