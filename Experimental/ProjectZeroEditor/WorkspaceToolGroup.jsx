import React, { useEffect, useLayoutEffect, useRef, useState } from 'react';
import { createPortal } from 'react-dom';
import { ChevronDown, ChevronRight, ChevronLeft, Check } from 'lucide-react';

// These are tool choices, not implementations. Unconnected tools remain labelled
// planned even when chosen as the displayed variant in the toolbar.
export default function WorkspaceToolGroup({ label, items, tone = '#75cafa' }) {
  const first = items.find(item => !item.children);
  const [selected, setSelected] = useState(first);
  const [menu, setMenu] = useState(null);
  const panel = useRef(null), anchor = useRef(null);
  const open = (event) => {
    event.preventDefault(); event.stopPropagation();
    const rect = event.currentTarget.getBoundingClientRect();
    setMenu({ x: event.type === 'contextmenu' ? event.clientX : rect.left, y: event.type === 'contextmenu' ? event.clientY : rect.bottom + 5, branch: null });
  };
  useEffect(() => {
    if (!menu) return;
    const down = e => { if (!panel.current?.contains(e.target) && !anchor.current?.contains(e.target)) setMenu(null); };
    const key = e => { if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); if (menu.branch) setMenu(current => ({...current, branch:null})); else { setMenu(null); anchor.current?.querySelector('button')?.focus(); } } };
    document.addEventListener('pointerdown',down,true); document.addEventListener('keydown',key,true);
    return () => { document.removeEventListener('pointerdown',down,true); document.removeEventListener('keydown',key,true); };
  }, [menu]);
  useLayoutEffect(() => {
    if (!menu || !panel.current) return;
    const rect = panel.current.getBoundingClientRect();
    panel.current.style.left = Math.max(8,Math.min(menu.x,window.innerWidth-rect.width-8))+'px';
    panel.current.style.top = Math.max(8,Math.min(menu.y,window.innerHeight-rect.height-8))+'px';
    panel.current.querySelector('[role=menuitem]')?.focus();
  }, [menu]);
  const Icon = selected.icon;
  const entries = menu?.branch ? items.find(item => item.name === menu.branch)?.children || [] : items;
  return <span className="workspace-group-tool" data-tool-group ref={anchor} style={{'--tool-color':tone}} onContextMenu={open}>
    <button type="button" className="workspace-group-current" aria-label={selected.name} aria-disabled={selected.planned ? 'true' : undefined} title={`${selected.name}${selected.planned ? ' · planned tool' : ''}`} onClick={selected.run} onKeyDown={e=>{if(e.key==='ContextMenu'||(e.shiftKey&&e.key==='F10')) open(e);}}><Icon size={16}/></button>
    <button type="button" className="workspace-group-expand" aria-label={`Choose ${label} tool`} aria-haspopup="menu" aria-expanded={!!menu} onClick={open}><ChevronDown size={10}/></button>
    {menu && createPortal(<div className="workspace-tool-menu workspace-group-menu" role="menu" aria-label={`${label} tools`} ref={panel} data-tool-group-menu style={{left:menu.x,top:menu.y}}>
      <header>{menu.branch && <button type="button" aria-label={`Back to ${label} tools`} onClick={()=>setMenu(current=>({...current,branch:null}))}><ChevronLeft size={15}/></button>}<div><small>CHOOSE TOOL</small><strong>{menu.branch || label}</strong></div></header>
      <div className="workspace-context-list">{entries.map(item => { const EntryIcon = item.icon; return <button key={item.name} type="button" role="menuitem" aria-haspopup={item.children ? 'menu' : undefined} onClick={()=>{if(item.children) setMenu(current=>({...current,branch:item.name})); else {setSelected(item); if (!item.planned) item.run?.(); setMenu(null);}}}><span className="workspace-group-option"><EntryIcon size={14}/>{item.name}</span><small>{item.children ? <ChevronRight size={14}/> : item.planned ? (selected.name === item.name ? 'Planned · chosen' : 'Planned') : selected.name === item.name ? <Check size={13}/> : ''}</small></button>; })}</div>
      <p className="workspace-group-note">Planned choices do not perform an operation yet.</p>
    </div>,document.body)}
  </span>;
}
