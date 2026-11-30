import React, {useState} from 'react';
import TransformPanel from './TransformPanel.jsx';
import { Carousel } from './PrimitiveInspector.jsx';
import LobbyThumbnail from './LobbyThumbnail.jsx';
import { LobbyOf, LobbyGeometryInfo, LobbyMaterialSlots, LobbyPrepareLod, LobbyLodInfo } from './LobbyData.js';
import './LobbyAssetInspector.css';

// The same category carousel used by geometry inspectors. Each material slot
// edits the corresponding exported surface slot; drafts affect this preview.
export default function LobbyAssetInspector({Subject, Values, Change, Hidden, ToggleHidden}) {
 const [busy,setBusy]=useState(false),[error,setError]=useState('');
 const lobby=LobbyOf(Subject.Lobby),source=lobby?.Data.rows.find(r=>r.id===Subject.Id);
 if(!source)return null;
 const isSurface=source.kind==='surface', training=!!lobby.Training;
 const bounds=isSurface?LobbyGeometryInfo(Subject.Lobby,Subject.Id)?.bounds:null;
 const dims=bounds?[bounds.max.x-bounds.min.x,bounds.max.y-bounds.min.y,bounds.max.z-bounds.min.z]:null;
 const slots=isSurface?LobbyMaterialSlots(Subject.Lobby,Subject.Id):[], ratio=Number(Values.LobbyLod ?? 1);
 const update=(slot,key,value)=>Change('LobbyMaterials',{...(Values.LobbyMaterials||{}),[slot]:{...(Values.LobbyMaterials?.[slot]||{}),[key]:value}});
 const chooseLod=async next=>{setError('');setBusy(true);try {if(next<1)await LobbyPrepareLod(Subject.Lobby,Subject.Id,next);Change('LobbyLod',next);}catch(e){setError(String(e?.message||e));}finally{setBusy(false);}};
 const overview=<section className="lobby-asset-card">
   <header><div><small>{training?`${lobby.ShortName.toUpperCase()} · DRIVING ASSET`:'STUDIO ASSET'}</small><h2>{isSurface?'Scene geometry':'Particle emitter'}</h2></div><button type="button" aria-pressed={!Hidden} onClick={ToggleHidden}>{Hidden?'Show':'Hide'}</button></header>
   <div className="lobby-asset-visual">{isSurface?<LobbyThumbnail id={Subject.Lobby} subject={Subject.Id} size={120}/>:<div><strong>{source.count?.toLocaleString()}</strong><span>source particles</span></div>}</div>
   <div className="lobby-asset-facts"><div><small>{isSurface?'TRIANGLES':'SOURCE'}</small><b>{isSurface?source.triangles.toLocaleString():'AutoSpace'}</b></div><div><small>PLACEMENT</small><b>{(source.position||[0,0,0]).map(n=>Number(n).toFixed(2)).join(' / ')} m</b></div><div><small>{isSurface?'SHADOWS':'SIMULATION'}</small><b>{isSurface?(source.shadows?'Enabled':'Off'):'Not connected'}</b></div></div>
   {dims&&<div className="lobby-dimensions">SOURCE BOUNDS · {dims.map(n=>n.toFixed(2)).join(' × ')} m</div>}
   <p>{isSurface?'Edits are saved in this browser draft, not the native level.':'Native particle simulation is not connected in the browser.'}</p>
 </section>;
 const material=<><p className="lobby-card-note">Edit the native material slots on this object. Changes affect the browser preview.</p>{slots.map(slot=>{const current=Values.LobbyMaterials?.[slot.id]||{};return <section key={slot.id} className="lobby-material-slot"><h3>{slot.name} · slot {slot.id}</h3><label>Colour <input type="color" aria-label={`${slot.name} colour`} value={current.colour||slot.hex} onChange={e=>update(slot.id,'colour',e.target.value)}/></label>{[['roughness','Roughness'],['metalness','Metallic']].map(([key,label])=><label key={key}>{label}<input type="number" aria-label={`${slot.name} ${label}`} min="0" max="1" step="0.05" value={current[key]??slot[key]} onChange={e=>update(slot.id,key,Math.max(0,Math.min(1,Number(e.target.value))))}/></label>)}<button type="button" onClick={()=>{const next={...(Values.LobbyMaterials||{})};delete next[slot.id];Change('LobbyMaterials',next);}}>Reset slot</button></section>})}</>;
 const lod=<section className="lobby-asset-card"><header><div><small>PREVIEW DETAIL</small><h2>Geometry LOD</h2></div></header><p>Generate a simplified mesh for this object. Material groups are simplified independently. Faceted meshes may use a lossy spatial fallback and can lose detail; the target may not be reached. Collision uses the original mesh.</p><div className="lobby-lod-actions">{[[1,'Source'],[.5,'50%'],[.25,'25%']].map(([value,label])=><button key={value} type="button" disabled={busy} aria-pressed={ratio===value} onClick={()=>chooseLod(value)}>{label}</button>)}</div><p role="status">{busy?'Generating LOD…':ratio===1?`${source.triangles.toLocaleString()} source triangles`:`${LobbyLodInfo(Subject.Lobby,Subject.Id,ratio)?.toLocaleString() ?? 'Preparing'} triangles`}</p>{error&&<p role="alert">{error}</p>}</section>;
 return <div className="lobby-inspector primitive-inspector" aria-label={`${Subject.Name} inspector`}><header className="inspector-heading"><div className="breadcrumbs">Inspector / {lobby.Name} / Asset</div><h1>{Subject.Name}</h1><p>{Subject.Description}</p></header><Carousel key={Subject.Id} Summary={{Triangles:(source.triangles||0).toLocaleString(),Vertices:'—',Motion:'Static'}} Sections={isSurface?[["overview","Overview","overview","#7cb7ff"],["geometry","Geometry","geometry","#5fe0a0"],["material","Material","material","#ff7eb6"],["lod","LOD","lod","#edc181"]]:[["overview","Overview","overview","#7cb7ff"]]} Pages={{overview,geometry:<><TransformPanel Values={Values} Change={Change} Note="Changes this browser draft; native level files are unchanged."/><button className="lobby-reset-transform" type="button" onClick={()=>{Change('Position',source.position);Change('Rotation',[0,0,0]);Change('Scale',[1,1,1]);}}>Reset placement</button></>,material,lod}}/></div>;
}
