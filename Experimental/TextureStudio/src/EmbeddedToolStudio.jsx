import React, { useEffect, useRef, useState } from 'react';
import { X, RotateCcw, Brush } from 'lucide-react';
import { DigitalBrushProperties, DigitalStrokePreview, DigitalChannelProperties } from './DigitalPaintMenu.jsx';
import { PaintToolProperties } from './PaintToolMenu.jsx';
import { DIGITAL_BRUSH_PRESETS, selectDigitalBrush } from './digitalBrush.js';
import { PAINT_TOOLS, paintTool, normalizePaintSettings } from './paintToolCatalogue.js';
import { Slider } from './MaterialControls.jsx';
import useDialogFocus from './useDialogFocus.js';
import './embeddedToolStudio.css';

const sections = ['Stroke path', 'Shape', 'Grain', 'Stroke dynamics', 'Colour dynamics', 'Pressure and surface'];
const titles = { paint:'Paint', erase:'Erase', fill:'Fill', stamp:'Stamp', text:'Text', gradient:'Gradient' };
export default function EmbeddedToolStudio({ tool, onClose, painting, layer, mask, ink, onInk, onPatch, disabled, instrument, instrumentProfiles, onInstrument, extra, onExtra }) {
  const ref = useRef(null), [section, setSection] = useState('Stroke path');
  useDialogFocus(!!tool, ref);
  useEffect(() => { if (tool) setSection('Stroke path'); }, [tool]);
  useEffect(() => {
    if (!tool) return;
    const key = (e) => { if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); onClose(); } };
    window.addEventListener('keydown', key, true); return () => window.removeEventListener('keydown', key, true);
  }, [tool, onClose]);
  if (!tool) return null;
  const isInstrument = tool.startsWith('family:'), family = tool.slice(7), isDigital = ['paint','erase','fill'].includes(tool);
  const name = isInstrument ? paintTool(instrument.toolId).label : titles[tool];
  const config = extra[tool], setExtra = (key, value) => onExtra(tool, { ...config, [key]:value });
  const slider = (key, label, min, max, step, percentage = false) => <Slider label={label} ariaLabel={`${titles[tool]} ${label}`} value={config[key]} min={min} max={max} step={step} percentage={percentage} onChange={v=>setExtra(key,v)} />;
  const list = isDigital ? (tool === 'fill' ? ['Fill', 'Channels'] : [...sections, 'Channels']) : isInstrument ? ['Instrument'] : ['Properties'];
  const selected = list.includes(section) ? section : list[0];
  return <div className="paint-menu-backdrop" onPointerDown={e=>{if(e.target===e.currentTarget) onClose();}}>
    <section ref={ref} role="dialog" aria-modal="true" aria-label={`${isInstrument ? 'Instrument' : titles[tool]} settings`} tabIndex={-1} className="embedded-tool-studio">
      <header className="ets-header"><div><small>TOOL STUDIO</small><h1>{name} <span>settings</span></h1></div><button type="button" aria-label="Close tool settings" onClick={onClose}><X size={19}/></button></header>
      <div className="ets-layout">
        <nav className="ets-nav" aria-label="Tool settings sections">{list.map(item=><button type="button" key={item} aria-pressed={selected===item} onClick={()=>setSection(item)}>{item}</button>)}</nav>
        <main className="ets-content">
          {isDigital ? <>
            <div className="ets-content-heading"><div><small>{titles[tool].toUpperCase()} / {selected.toUpperCase()}</small><h2>{selected}</h2></div><button type="button" title="Reset this tool's brush" onClick={()=>painting.changeBrush(selectDigitalBrush(painting.brush, painting.brush.preset), {discrete:true})}><RotateCcw size={14}/> Reset</button></div>
            {tool !== 'fill' && selected !== 'Channels' && <label className="ets-select">Brush preset<select aria-label={`${titles[tool]} brush preset`} value={painting.brush.preset} onChange={e=>painting.changeBrush(selectDigitalBrush(painting.brush,e.target.value),{discrete:true})}>{DIGITAL_BRUSH_PRESETS.map(p=><option key={p.id} value={p.id}>{p.name}</option>)}</select></label>}
            {selected === 'Channels' ? <DigitalChannelProperties layer={layer} brush={painting.brush} mask={mask} ink={ink} onInk={onInk} onChange={painting.changeBrush} onPatch={onPatch} disabled={disabled}/> : tool === 'fill' ? <div className="ets-extra">
              <label>Fill region<select aria-label="Fill region" value={painting.brush.fillScope} onChange={e=>painting.changeBrush({...painting.brush,fillScope:e.target.value},{discrete:true})}><option value="object">Hit mesh component</option><option value="island">UV island</option><option value="face">Face</option><option value="tile">UV tile</option></select></label>
              <Slider label="Opacity" ariaLabel="Fill opacity" value={painting.brush.opacity} min={0} max={1} step={0.01} percentage onChange={v=>painting.changeBrush({...painting.brush,opacity:v})} />
              <Slider label="Height to normal" ariaLabel="Fill height to normal" value={painting.brush.heightStrength} min={0} max={2} step={0.01} onChange={v=>painting.changeBrush({...painting.brush,heightStrength:v})} />
            </div> : <DigitalBrushProperties brush={painting.brush} onChange={painting.changeBrush} mask={mask} section={selected} />}
          </> : isInstrument ? <>
            <div className="ets-content-heading"><div><small>INSTRUMENT / CONFIGURATION</small><h2>Instrument properties</h2></div></div>
            <label className="ets-select">Instrument<select aria-label="Paint instrument" value={instrument.toolId} onChange={e=>onInstrument(instrumentProfiles[e.target.value] || normalizePaintSettings({toolId:e.target.value}))}>{PAINT_TOOLS.filter(t=>t.key===family).map(t=><option key={t.id} value={t.id}>{t.label}</option>)}</select></label>
            <PaintToolProperties settings={instrument} onChange={onInstrument}/>
          </> : <>
            <div className="ets-content-heading"><div><small>{titles[tool].toUpperCase()} / CONFIGURATION</small><h2>Properties</h2></div></div>
            <p className="ets-note">Configuration preview only. This tool does not yet place marks on the scene.</p>
            <div className="ets-extra">
              {tool==='stamp' && <>{slider('size','Size',1,512,1)}{slider('opacity','Opacity',0,1,0.01,true)}{slider('rotation','Rotation',0,360,1)}{slider('spacing','Spacing',0.05,2,0.01)}</>}
              {tool==='text' && <><label>Text<input aria-label="Text content" value={config.text} maxLength={200} onChange={e=>setExtra('text',e.target.value)}/></label><label>Typeface<select aria-label="Text typeface" value={config.font} onChange={e=>setExtra('font',e.target.value)}>{['Sans','Serif','Monospace'].map(n=><option key={n}>{n}</option>)}</select></label>{slider('size','Size',1,512,1)}<label>Colour<input type="color" aria-label="Text colour" value={config.color} onChange={e=>setExtra('color',e.target.value)}/></label>{slider('opacity','Opacity',0,1,0.01,true)}</>}
              {tool==='gradient' && <><label>Gradient type<select aria-label="Gradient type" value={config.type} onChange={e=>setExtra('type',e.target.value)}><option>Linear</option><option>Radial</option></select></label><label>Start colour<input type="color" aria-label="Gradient start colour" value={config.start} onChange={e=>setExtra('start',e.target.value)}/></label><label>End colour<input type="color" aria-label="Gradient end colour" value={config.end} onChange={e=>setExtra('end',e.target.value)}/></label>{slider('opacity','Opacity',0,1,0.01,true)}{slider('angle','Angle',0,360,1)}</>}
            </div>
          </>}
        </main>
        <aside className="ets-preview"><small>DRAWING PAD</small><h2>{isDigital ? 'Stroke preview' : 'Preview'}</h2>
          {isDigital ? <DigitalStrokePreview brush={painting.brush} mask={mask} ink={ink}/> : isInstrument ? <div className="ets-instrument-preview"><Brush size={28}/><p>{name}</p><small>Configuration only</small></div> : tool==='gradient' ? <div className="ets-sample" style={{background: config.type==='Radial' ? `radial-gradient(${config.start}, ${config.end})` : `linear-gradient(${config.angle}deg, ${config.start}, ${config.end})`, opacity:config.opacity}}/> : tool==='text' ? <div className="ets-text-preview" style={{fontFamily:config.font==='Sans'?'sans-serif':config.font.toLowerCase(), color:config.color, opacity:config.opacity, fontSize:Math.min(config.size,55)}}>{config.text}</div> : <div className="ets-stamp-preview" style={{opacity:config.opacity,transform:`rotate(${config.rotation}deg)`,fontSize:Math.min(config.size,100)}}>✦</div>}
          <p>{isDigital ? 'Preview uses the digital brush engine. Scene painting is not connected in this workspace.' : 'Preview and settings only; scene placement is not connected.'}</p>
        </aside>
      </div>
      <footer><span>Settings are saved in this texture draft.</span><button type="button" onClick={onClose}>Done</button></footer>
    </section>
  </div>;
}
