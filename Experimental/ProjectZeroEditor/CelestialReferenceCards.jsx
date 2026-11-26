import React, { useEffect, useRef, useState } from 'react';
import { SunDay, SunView } from './SunCards.jsx';
import { Direction, KelvinTint, PaintSky, SkyMedium } from './SkyShader.js';
import './CelestialReferenceCards.css';

const clamp = (n, min, max) => Math.max(min, Math.min(max, n));
const radians = n => n * Math.PI / 180;
const wrap = n => (n % 360 + 360) % 360;

function PlanetCard({ V, Change }) {
  const radius = Number(V('Planet radius') ?? 6371), top = Number(V('Atmosphere') ?? 60000) / 1000;
  const drag = useRef(null);
  const start = (event, field, value) => { event.currentTarget.setPointerCapture(event.pointerId); drag.current = { field, value, y: event.clientY }; };
  const move = event => {
    if (!drag.current) return;
    const d = drag.current, delta = d.y - event.clientY;
    if (d.field === 'radius') Change('Planet radius', Math.round(clamp(d.value + delta * 45, 1000, 20000)));
    else Change('Atmosphere', Math.round(clamp((d.value + delta * .7) * 1000, 10000, 120000) / 500) * 500);
  };
  const horizon = Math.sqrt(2 * radius * .002 + .002 ** 2), dip = Math.acos(radius / (radius + .002)) * 180 / Math.PI;
  // The diagram deliberately exaggerates curvature and air thickness so both handles remain usable.
  const groundY = clamp(145 - (radius - 6371) / 400, 115, 158), topY = clamp(groundY - 20 - top * .42, 30, groundY - 20);
  return <section className="cel-ref-card planet-ref" aria-label="Planet and atmosphere card">
    <div className="cel-ref-head"><div><b>Planet &amp; Atmosphere</b><small>Drag the limb to resize the planet · drag the shell for atmosphere top</small></div><div className="cel-ref-values"><span>{radius.toFixed(0)}<small> km<br/>R</small></span><span>{top.toFixed(0)}<small> km<br/>top</small></span></div></div>
    <svg viewBox="0 0 320 180" className="cel-ref-planet" role="img" aria-label="Planet limb and atmosphere shell schematic, drag either line to adjust">
      <defs><linearGradient id="planet-air-reference" x2="0" y2="1"><stop stopColor="#5289b8" stopOpacity=".25"/><stop offset="1" stopColor="#5289b8" stopOpacity=".04"/></linearGradient></defs>
      <rect width="320" height="180" rx="13" fill="#252a2d"/><text x="14" y="18">{(radius/6371).toFixed(2)}× Earth · schematic</text>
      <path d={`M0 ${topY+70} Q160 ${topY-70} 320 ${topY+70} L320 180 H0Z`} fill="url(#planet-air-reference)"/>
      <path d={`M0 ${topY+70} Q160 ${topY-70} 320 ${topY+70}`} fill="none" stroke="#4bb4ff" strokeWidth="1.5" strokeDasharray="4 3"/>
      <path d={`M0 ${groundY+70} Q160 ${groundY-70} 320 ${groundY+70} L320 180 H0Z`} fill="#15191b" stroke="#e6edf1" strokeWidth="1.5"/>
      <path d={`M0 ${topY+70} Q160 ${topY-70} 320 ${topY+70}`} className="cel-ref-hit" onPointerDown={e=>start(e,'top',top)} onPointerMove={move} onPointerUp={()=>drag.current=null} onPointerCancel={()=>drag.current=null}/>
      <path d={`M0 ${groundY+70} Q160 ${groundY-70} 320 ${groundY+70}`} className="cel-ref-hit" onPointerDown={e=>start(e,'radius',radius)} onPointerMove={move} onPointerUp={()=>drag.current=null} onPointerCancel={()=>drag.current=null}/>
      <text x="14" y="159">R {radius.toFixed(0)} km · horizon {horizon.toFixed(1)} km · dip {dip.toFixed(2)}°</text>
      <text x="14" y="173">Horizon estimate at 2 m eye height</text>
    </svg>
    <label>Planet radius <output>{radius.toFixed(0)} km</output><input aria-label="Planet radius" type="range" min="1000" max="20000" step="1" value={radius} onChange={e=>Change('Planet radius',+e.target.value)}/></label>
    <label>Atmosphere top <output>{top.toFixed(1)} km</output><input aria-label="Atmosphere top" type="range" min="10000" max="120000" step="500" value={top*1000} onChange={e=>Change('Atmosphere',+e.target.value)}/></label>
  </section>;
}
function SkyCard({ V, Sun }) {
  const host=useRef(null), canvas=useRef(null), [size, resize]=useState([0,0]), [unsupported, setUnsupported]=useState(false);
  const medium=SkyMedium(V), day=SunDay(Sun || (()=>undefined));
  const key=JSON.stringify([medium,day.Elevation,day.Azimuth,day.Kelvin,size]);
  useEffect(()=>{const observer=new ResizeObserver(([entry])=>resize([Math.round(entry.contentRect.width),Math.round(entry.contentRect.height)])); observer.observe(host.current); return ()=>observer.disconnect();},[]);
  useEffect(()=>{
    if (!size[0] || !canvas.current) return;
    const frame=requestAnimationFrame(()=>{const target=canvas.current; if (!target) return; const scale=Math.min(1.5,devicePixelRatio||1); target.width=Math.round(size[0]*scale); target.height=Math.round(size[1]*scale); setUnsupported(!PaintSky(target,medium,{Sun:Direction(day.Elevation,day.Azimuth),Tint:KelvinTint(day.Kelvin)},SunView('sky',day,target.width/target.height))); target.dataset.painted=key;});
    return ()=>cancelAnimationFrame(frame);
  },[key]);
  const extinction=medium.Rayleigh[1]+medium.Mie*1.11+medium.Ozone[1], visibility=extinction>0?3.912/extinction/1000:Infinity;
  const metrics=[['Rayleigh',Number(V('Rayleigh')).toFixed(2)],['Turbidity','—'],['Mie',Number(V('Mie')).toFixed(2)],['Ozone',Number(V('Ozone')).toFixed(2)]];
  return <section className="cel-ref-sky" aria-label="Atmosphere sky summary card">
    <div className="cel-ref-sky-image" ref={host}><canvas ref={canvas} role="img" aria-label="Atmosphere sky preview"/>{unsupported && <p>Sky preview requires WebGL2.</p>}<div><b>Atmosphere sky</b><small>Live scattering preview · Sun direction</small></div></div>
    <div className="cel-ref-metrics">{metrics.map(([label,value])=><div key={label}><strong>{value}</strong><small>{label}</small></div>)}</div>
    <div className="cel-ref-mini"><div><small>Visibility estimate</small><strong>{Number.isFinite(visibility)?visibility.toFixed(1):'∞'} <em>km</em></strong></div><div><small>Sky brightness</small><strong>{Number(V('Sky Brightness')).toFixed(2)} <em>×</em></strong></div></div>
    <p>Visibility is a sea-level extinction estimate, not a fog distance. Turbidity is not an authored setting.</p>
  </section>;
}
export function AtmosphereReferenceCards({ V, Change, Sun }) { return <div className="cel-ref-set" aria-label="Additional Atmosphere cards"><PlanetCard V={V} Change={Change}/><SkyCard V={V} Sun={Sun}/></div>; }

function SkyPosition({ V, Change, Sun }) {
  const az=Number(V('Azimuth')), el=Number(V('Elevation')), follow=!!V('Follow Sky'), day=SunDay(Sun || (()=>undefined));
  const point=(a,e)=>{const r=clamp((90-e)/90,0,1.15)*86, t=radians(a); return [160+r*Math.sin(t),110-r*Math.cos(t)];};
  const [mx,my]=point(az,el), [sx,sy]=point(day.Azimuth,day.Elevation);
  const separation=Math.acos(clamp(Math.sin(radians(el))*Math.sin(radians(day.Elevation))+Math.cos(radians(el))*Math.cos(radians(day.Elevation))*Math.cos(radians(az-day.Azimuth)),-1,1))*180/Math.PI;
  const drag=useRef(false);
  const update=e=>{ if(follow)return; const box=e.currentTarget.getBoundingClientRect(), scale=Math.min(box.width/320,box.height/220), x=(e.clientX-box.left-(box.width-320*scale)/2)/scale-160,y=(e.clientY-box.top-(box.height-220*scale)/2)/scale-110; Change('Azimuth',Math.round(wrap(Math.atan2(x,-y)*180/Math.PI))); Change('Elevation',Math.round(clamp(90-Math.hypot(x,y)/86*90,-90,90))); };
  return <section className="cel-ref-card moon-ref" aria-label="Moon position card"><header><b>☼ &nbsp; Position</b><small>SKY POSITION</small></header><div className="cel-ref-head"><div><b>Sky Position</b><small>All-sky chart · centre = zenith, ring = horizon{follow ? ' · stored direction; Follow Sky is not solved in this preview' : ' · drag the moon'}</small></div><div className="cel-ref-values"><span>{el.toFixed(1)}°<small> alt</small></span><span>{az.toFixed(0)}°<small> az</small></span></div></div>
    <svg className="cel-ref-chart" viewBox="0 0 320 220" role="img" aria-label={`Moon sky chart, altitude ${el} degrees, azimuth ${az} degrees`} onPointerDown={e=>{if(!follow){e.currentTarget.setPointerCapture(e.pointerId);drag.current=true;update(e);}}} onPointerMove={e=>drag.current&&update(e)} onPointerUp={()=>drag.current=false} onPointerCancel={()=>drag.current=false}>
      <rect width="320" height="220" rx="14" fill="#25272a"/>{[29,57,86,103].map((r,i)=><circle key={r} cx="160" cy="110" r={r} fill="none" stroke="#ccd4df" strokeOpacity={i===2?.4:.12} strokeDasharray={i===3?'2 4':undefined}/>)}<path d="M57 110H263 M160 7V213 M87 37L233 183 M87 183L233 37" stroke="#cdd8e4" strokeOpacity=".1"/>
      <line x1={mx} y1={my} x2={sx} y2={sy} stroke="#c7d1e1" strokeOpacity=".35" strokeDasharray="3 4"/><circle cx={mx} cy={my} r="18" fill="#d3e4ff" opacity=".12"/><circle cx={mx} cy={my} r="10" fill="#e5eefb"/><circle cx={sx} cy={sy} r="5" fill="#ffd06b"/><text x={sx+8} y={sy+3}>Sun</text><text x="160" y="12" textAnchor="middle">N</text><text x="160" y="216" textAnchor="middle">S</text><text x="51" y="114">W</text><text x="264" y="114">E</text><text x="10" y="17">ALT {el.toFixed(1)}°</text><text x="10" y="32">AZ {az.toFixed(0)}°</text><text x="310" y="17" textAnchor="end">{el>=0?'RISEN':'BELOW HORIZON'}</text><text x="310" y="32" textAnchor="end">{separation.toFixed(0)}° from Sun</text>
    </svg>
    <label>Azimuth <output>{az.toFixed(0)}°</output><input aria-label="Moon chart azimuth" type="range" min="0" max="360" value={az} disabled={follow} onChange={e=>Change('Azimuth',+e.target.value)}/></label><label>Altitude <output>{el.toFixed(0)}°</output><input aria-label="Moon chart altitude" type="range" min="-90" max="90" value={el} disabled={follow} onChange={e=>Change('Elevation',+e.target.value)}/></label>
    <div className="cel-ref-unavailable"><div>Opposite the Sun <span>Not connected in this preview</span></div><button type="button" role="switch" aria-label="Opposite the Sun" aria-checked="false" disabled title="Not connected in this preview"><i /></button></div>
  </section>;
}
function TextureCard({ V, Change }) {
  const spin=Number(V('Roll')), tilt=Number(V('Pitch'));
  return <section className="cel-ref-card moon-ref" aria-label="Moon texture card"><header><b>◉ &nbsp; Texture <span>(UV sphere)</span></b><small>ORIENTATION</small></header><div className="cel-ref-head"><div><b>Spin &amp; Axial Tilt</b><small>Surface orientation of the selected moon</small></div><div className="cel-ref-values"><span>{spin.toFixed(0)}°<small> spin</small></span></div></div>
    <svg className="cel-ref-texture" viewBox="0 0 320 165" role="img" aria-label={`Moon texture orientation, roll ${spin} degrees, pitch ${tilt} degrees`}><g transform={`rotate(${tilt} 160 82)`}><circle cx="160" cy="82" r="58" fill="#2a2c2d" stroke="#9da2a5" strokeOpacity=".6"/><ellipse cx="160" cy="82" rx="23" ry="58" fill="none" stroke="#a4abad" strokeOpacity=".3"/><ellipse cx="160" cy="82" rx="58" ry="19" fill="none" stroke="#a4abad" strokeOpacity=".45"/><line x1="160" y1="5" x2="160" y2="159" stroke="#ddd" strokeDasharray="4 3"/><circle cx="160" cy="5" r="6" fill="#eee"/></g><path d={`M160 25 A58 58 0 ${spin>180?1:0} 1 ${160+58*Math.sin(radians(spin))} ${82-58*Math.cos(radians(spin))}`} fill="none" stroke="#efb46b" strokeWidth="2"/></svg>
    <label>Spin <output>{spin.toFixed(0)}°</output><input aria-label="Moon texture spin (roll)" type="range" min="0" max="360" value={spin} onChange={e=>Change('Roll',+e.target.value)}/></label><label>Axial tilt <output>{tilt.toFixed(0)}°</output><input aria-label="Moon texture axial tilt (pitch)" type="range" min="-180" max="180" value={tilt} onChange={e=>Change('Pitch',+e.target.value)}/></label><p>Spin and tilt edit the existing Roll and Pitch properties.</p>
  </section>;
}
export function MoonReferenceCards({ V, Change, Sun }) { return <div className="cel-ref-set" aria-label="Additional Moon cards"><SkyPosition V={V} Change={Change} Sun={Sun}/><TextureCard V={V} Change={Change}/></div>; }
