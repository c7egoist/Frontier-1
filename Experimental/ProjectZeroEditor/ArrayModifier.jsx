import React from "react";
import { ArraySettings } from "./ArrayModifier.js";
import "./ArrayModifier.css";

export default function ArrayModifier({ Values, Change }) {
  const S = ArraySettings(Values.Array);
  const Set = (Patch) => Change("Array", { ...S, ...Patch });
  const Numeric = (Label, Value, Min, Max, Step, Update) => <label className="array-field"><span>{Label}</span><input type="number" aria-label={Label} value={Value} min={Min} max={Max} step={Step} onChange={(Event) => { if (Event.target.value !== "") Update(Number(Event.target.value)); }} /></label>;
  return <section className="pi-card array-card" data-card="Array modifier">
    <header className="pi-card-head"><h3>Array modifier</h3><span className="pi-card-aside">Preview instances</span></header>
    <div className="array-mode" role="radiogroup" aria-label="Array type">{[["linear", "Linear"], ["circular", "Circular"]].map(([Id, Label]) => <button key={Id} type="button" role="radio" aria-checked={S.Mode === Id} className={S.Mode === Id ? "active" : ""} onClick={() => Set({ Mode: Id })}>{Label}</button>)}</div>
    {Numeric("Array count", S.Count, 1, 64, 1, (Count) => Set({ Count }))}
    {S.Mode === "linear" ? <div className="array-axis">{["X", "Y", "Z"].map((Axis, Index) => Numeric(`Offset ${Axis}`, S.Offset[Index], -100, 100, 0.1, (N) => Set({ Offset: S.Offset.map((Old, I) => I === Index ? N : Old) })))}</div> : <>
      {Numeric("Array radius", S.Radius, 0, 100, 0.1, (Radius) => Set({ Radius }))}
      {Numeric("Arc angle", S.Angle, -360, 360, 1, (Angle) => Set({ Angle }))}
      <label className="array-check"><input type="checkbox" checked={S.Rotate} onChange={(Event) => Set({ Rotate: Event.target.checked })} /> Rotate copies around Y</label>
    </>}
    <p className="pi-footnote">Count includes the original. Copies share the source object and can be selected through it; they are not separate scene actors or native geometry.</p>
  </section>;
}
