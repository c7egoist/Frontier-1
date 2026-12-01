import React from "react";
import ActionIcon, { QuickSymbol } from "./ActionIcon.jsx";

// Shared Overview tiles use the same visual language as the object cards.
export function QuickControls({ Tiles, Context = "", Note = null, Variant = "", Label = "" }) {
  const Live = Tiles.filter((Each) => !Each.Disabled);
  if (Variant === "world-presence") return <section className="quick-controls world-quick-presence" data-card="Quick controls" aria-label={`${Label || Context} quick controls`}>
    <h3>QUICK CONTROLS · TAP A CELL TO TOGGLE</h3>
    <div className="quick-grid">{Tiles.map((Each) => <button type="button" key={Each.Label} className={"quick-tile " + (Each.On ? "on" : "off")} disabled={Each.Disabled} title={Each.Label} onClick={Each.Action} aria-pressed={Each.Disabled ? undefined : !!Each.On} aria-label={Each.Label} data-quick-action={Each.Label}>
      <span className="quick-icon-seat" aria-hidden="true">{Each.On ? "✓" : "–"}</span>
      <span className="quick-label">{Each.Label}</span><small className="quick-status">{Each.Disabled ? "UNAVAILABLE" : Each.On ? "ON" : "OFF"}</small>
    </button>)}</div>
    {Note && <p className="card-foot">{Note}</p>}
  </section>;
  return <section className="property-card quick-controls" data-card="Quick controls">
    <h3><span>Quick controls</span><small className="quick-count"><b>{Live.filter((Each) => Each.On).length}</b> / {Live.length} on</small></h3>
    <div className="quick-grid">{Tiles.map((Each) => <button type="button" key={Each.Label} className={"quick-tile " + (Each.On ? "on" : "off")} disabled={Each.Disabled} title={Each.Disabled ? "Not connected in the HTML UI copy" : Each.Label} onClick={Each.Action} aria-pressed={Each.Disabled ? undefined : !!Each.On} aria-label={Each.Label} data-quick-action={Each.Label}>
      <span className="quick-icon-seat"><ActionIcon Name={QuickSymbol(Each.Label, Context, Each.Icon)} Size={17} /></span>
      <span className="quick-label">{Each.Label}</span>
      {Each.Disabled && <small className="quick-status">UNAVAILABLE</small>}
    </button>)}</div>
    {Note && <p className="card-foot">{Note}</p>}
  </section>;
}
