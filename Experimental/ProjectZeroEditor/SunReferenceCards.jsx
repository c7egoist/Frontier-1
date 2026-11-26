import React from 'react';
import { SunGizmo } from '../FrontierEditor/environment-graphics.jsx';
import { SunDay, Clock } from './SunCards.jsx';
import './SunReferenceCards.css';

// A second, independent presentation of the Sun properties; it does not replace
// the existing Sun cards. Renderer-independent seats are deliberately disabled.
export default function SunReferenceCards({ V, Change, Hidden, ToggleHidden, Steer }) {
  const Day = SunDay(V), Alt = Day.Elevation, Az = Day.Azimuth;
  const Phase = Alt >= 0 ? 'Day' : Alt >= -6 ? 'Civil twilight' : Alt >= -12 ? 'Nautical twilight' : Alt >= -18 ? 'Astronomical twilight' : 'Night';
  const Compass = ['N','NE','E','SE','S','SW','W','NW'][Math.round(((Az % 360 + 360) % 360) / 45) % 8];
  const Air = Alt > 0 ? 1 / (Math.sin(Alt * Math.PI / 180) + .50572 * (Alt + 6.07995) ** -1.6364) : null;
  const Latitude = Number(V('Latitude') ?? 0), Temperature = Number(V('Temperature') ?? 6500);
  const Facts = [['Sunrise', Day.Rise == null ? '—' : Clock(Day.Rise)], ['Sunset', Day.Sunset == null ? '—' : Clock(Day.Sunset)], ['Daylight', `${Day.Length.toFixed(1)} h`], ['Noon alt.', `${Day.Peak.Elevation.toFixed(1)}°`], ['Phase', Phase], ['Air mass', Air == null ? '—' : Air.toFixed(2)]];
  return <section className="sun-reference-cards" aria-label="Additional Sun cards">
    <div className="sun-ref-status" aria-label="Sun status"><div><small>{Alt < 0 ? 'Below horizon' : 'Above horizon'}</small><strong>{Alt.toFixed(1)}°</strong></div><div><small>{Phase}</small><strong>{Az.toFixed(0)}°<em>{Compass}</em></strong></div></div>
    <div className="sun-ref-presence"><h4>PRESENCE · TAP A CELL TO SEAT / LIFT</h4><div>{[['Visible', !Hidden], ['Shadows', true], ['GI', false], ['Flare', false]].map(([Name, On]) => <button key={Name} type="button" aria-pressed={Name === 'Visible' ? On : undefined} disabled={Name !== 'Visible'} title={Name === 'Visible' ? 'Toggle Sun visibility' : Name === 'Shadows' ? 'Sun shadows are always enabled in this preview' : `${Name} is not controlled by this Sun card`} onClick={Name === 'Visible' ? ToggleHidden : undefined}><span>{On ? '✓' : '–'}</span><b>{Name}</b><small>{Name === 'Visible' ? On ? 'SEATED' : 'LIFTED' : Name === 'Shadows' ? 'ALWAYS ON' : 'NOT LINKED'}</small></button>)}</div></div>
    <div className="sun-ref-card"><header><b>☼ &nbsp; Position</b><small>2 PROPS</small></header><div className="sun-ref-position"><div><b>Solar Orbit</b><small>Drag the sun to steer its direction</small><small>EL {Alt.toFixed(1)}°<br/>AZ {Az.toFixed(0)}°</small></div><strong>{Day.Hours.toFixed(2)}<em> h</em> &nbsp; {Az.toFixed(0)}°</strong></div><SunGizmo azimuth={Az} elevation={Alt} onChange={(A,E)=>Steer({'Manual azimuth':A,'Manual elevation':E})}/><div className="sun-ref-lat"><label htmlFor="sun-reference-latitude">Latitude <small>Adjust observer latitude</small></label><output>{Latitude.toFixed(1)}°</output><input id="sun-reference-latitude" type="range" min="-90" max="90" step="0.1" value={Latitude} onChange={e=>Change('Latitude', Number(e.target.value))}/><small>{Math.abs(Latitude).toFixed(1)}° {Latitude < 0 ? 'S' : 'N'}</small></div></div>
    <div className="sun-ref-card sun-ref-light"><header><b>♧ &nbsp; Light</b><small>COLOUR</small></header><div><label htmlFor="sun-reference-temperature">Colour Temperature</label><strong>{Temperature.toFixed(0)}<em> K</em></strong></div><input id="sun-reference-temperature" type="range" min="1000" max="40000" step="50" value={Temperature} onChange={e=>Change('Temperature',Number(e.target.value))}/><div className="sun-ref-scale"><span>1000 warm</span><span>5800 sun</span><span>40000 cool</span></div><p>{V('Colour source') ? 'Temperature tint active' : 'Temperature stored · select Temperature as colour source to use it'}</p></div>
    <div className="sun-ref-facts" aria-label="Solar day facts">{Facts.map(([Name, Value])=><div key={Name}><small>{Name}</small><strong>{Value}</strong></div>)}</div>
  </section>;
}
