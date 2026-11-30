import React, { useEffect, useLayoutEffect, useRef, useState } from 'react';
import { createPortal } from 'react-dom';
import { X } from 'lucide-react';

// The shared menu is intentionally separate from the tools' implementation:
// planned tools can be inspected without pretending they operate on the scene.
const Groups = '.ew-tool-rail:not(.ew-leaving), .uv-view-tools, .bake-scene-tools, .alloy-family-tools, [aria-label="Paint tools"], .digital-viewport-tools';
function groupFor(node) {
  if (!node?.closest) return null;
  const group = node.closest(Groups);
  if (group) return group;
  if (node.closest('.alloy-embed-toolbar')) return document.querySelector('.alloy-embed-toolbar .digital-viewport-tools');
  return null;
}
function buttons(group) {
  return group ? [...group.querySelectorAll('button[aria-label]:not([data-tool-more]):not(.workspace-group-expand)')].filter(b => b.getAttribute('aria-label') !== 'Digital brush settings') : [];
}
function nameOf(button) { return button?.getAttribute('aria-label') || button?.textContent.trim() || 'Select'; }
function planned(button) { return !button || button.disabled || button.getAttribute('aria-disabled') === 'true'; }
function mark(group, button) { for (const item of buttons(group)) item.toggleAttribute('data-context-selected', item === button); }

export default function WorkspaceToolContext({ Mode, StudioPaint, ScenePainter }) {
  const [menu, setMenu] = useState(null), [selected, setSelected] = useState({});
  const box = useRef(null), press = useRef(null), latest = useRef(null);
  latest.current = { Mode, StudioPaint, ScenePainter, selected, menu };
  useEffect(() => { setMenu(null); }, [Mode, StudioPaint, ScenePainter]);
  useEffect(() => {
    const fromViewport = (target) => target.closest?.('.scene-image .viewport-3d-canvas, .scene-uv-sheet');
    const defaultGroup = (target) => {
      if (target.closest?.('.scene-uv-sheet')) return document.querySelector('[aria-label="UV tools"]');
      if (latest.current.StudioPaint) return document.querySelector('.alloy-embed-toolbar .digital-viewport-tools');
      if (latest.current.Mode === 'object-uv') return document.querySelector('[aria-label="3D viewport tools"]');
      if (latest.current.Mode === 'object-bake') return document.querySelector('.bake-scene-tools');
      return document.querySelector('.edit-workspace-toolbar .ew-tool-rail:not(.ew-leaving)');
    };
    const open = (target, x, y, more = false) => {
      let group = groupFor(target);
      if (!group && fromViewport(target)) {
        // The existing scene painter already opens its real, tool-specific inspector here.
        if (latest.current.ScenePainter) return;
        group = defaultGroup(target);
      }
      if (!group) return;
      const list = buttons(group);
      if (!list.length) return;
      const hit = target.closest?.('button:not([data-tool-more])') || target.closest?.('.ew-tool-wrap, .uv-view-tools > span')?.querySelector('button');
      const id = `${latest.current.Mode}:${group.getAttribute('aria-label') || 'tools'}`;
      const active = list.find(b => b.getAttribute('aria-pressed') === 'true') || list.find(b => nameOf(b) === latest.current.selected[id]) || list[0];
      const chosen = hit && list.includes(hit) ? hit : active;
      // Selecting a real toggle tool on right-click makes the menu match the tool in use.
      if (hit === chosen && !planned(chosen) && chosen.getAttribute('aria-pressed') === 'false') chosen.click();
      mark(group, chosen);
      setSelected(old => ({...old, [id]: nameOf(chosen)}));
      setMenu({ x, y, id, name: nameOf(chosen), isPlanned: planned(chosen), group, chosen, more });
    };
    const down = e => { if (e.button === 2) press.current = { x:e.clientX, y:e.clientY, held:true, moved:false, pending:null }; else if (!box.current?.contains(e.target)) setMenu(null); };
    const move = e => { if (press.current?.held && Math.hypot(e.clientX-press.current.x, e.clientY-press.current.y) > 5) press.current.moved = true; };
    const up = () => { const p=press.current; if (!p) return; p.held=false; if (p.pending && !p.moved) open(p.pending.target,p.pending.x,p.pending.y); p.pending=null; };
    const context = e => {
      if (e.target.closest?.("[data-custom-tool-settings], [data-tool-group], [data-tool-group-menu]")) return;
      if (!groupFor(e.target) && !fromViewport(e.target)) return;
      if (fromViewport(e.target) && latest.current.ScenePainter) return;
      e.preventDefault(); e.stopPropagation();
      const p=press.current;
      if (p?.held) p.pending={target:e.target,x:e.clientX,y:e.clientY};
      else if (!p?.moved) open(e.target,e.clientX,e.clientY);
      if (p && !p.held) press.current=null;
    };
    const click = e => {
      const more=e.target.closest?.('[data-tool-more]');
      if (more) { const rect=more.getBoundingClientRect(); open(more,rect.left,rect.bottom+6,true); return; }
      if (e.target.closest?.('[data-tool-group], [data-tool-group-menu]')) return;
      const group=groupFor(e.target), button=e.target.closest?.('button');
      if (group && button && buttons(group).includes(button)) {
        const id=`${latest.current.Mode}:${group.getAttribute('aria-label') || 'tools'}`;
        mark(group,button);
        setSelected(old=>({...old,[id]:nameOf(button)}));
      }
    };
    const key = e => {
      if (e.target.closest?.("[data-custom-tool-settings], [data-tool-group], [data-tool-group-menu]")) return;
      if (e.key === 'Escape' && latest.current.menu) { e.preventDefault(); e.stopPropagation(); setMenu(null); return; }
      if ((e.key === 'ContextMenu' || (e.shiftKey && e.key === 'F10')) && groupFor(e.target)) {
        e.preventDefault(); e.stopPropagation(); const rect=e.target.getBoundingClientRect(); open(e.target,rect.left,rect.bottom+6);
      }
    };
    document.addEventListener('pointerdown',down,true); document.addEventListener('pointermove',move,true); document.addEventListener('pointerup',up,true);
    document.addEventListener('contextmenu',context); document.addEventListener('click',click); document.addEventListener('keydown',key,true);
    return () => { document.removeEventListener('pointerdown',down,true); document.removeEventListener('pointermove',move,true); document.removeEventListener('pointerup',up,true); document.removeEventListener('contextmenu',context); document.removeEventListener('click',click); document.removeEventListener('keydown',key,true); };
  }, []);
  useLayoutEffect(() => {
    if (!menu || !box.current) return;
    const rect = box.current.getBoundingClientRect();
    box.current.style.left = Math.max(8, Math.min(menu.x, window.innerWidth - rect.width - 8)) + 'px';
    box.current.style.top = Math.max(8, Math.min(menu.y, window.innerHeight - rect.height - 8)) + 'px';
  }, [menu]);
  if (!menu) return null;
  const toolButtons = buttons(menu.group);
  const settings = Mode === "object-paint" && StudioPaint ? menu.chosen?.closest?.("[data-custom-tool-settings]") : null;
  return createPortal(<div ref={box} className="workspace-tool-menu" role="menu" aria-label={`${menu.name} tool context`} style={{left:Math.max(8,Math.min(menu.x,window.innerWidth-260)),top:Math.max(8,Math.min(menu.y,window.innerHeight-300))}}>
    <header><div><small>WORKSPACE TOOLS</small><strong>{menu.group.getAttribute('aria-label') || 'Tools'}</strong></div><button type="button" aria-label="Close tool menu" onClick={()=>setMenu(null)}><X size={14}/></button></header>
    {settings && <button type="button" role="menuitem" className="workspace-context-action" onClick={()=>{ setMenu(null); settings.dispatchEvent(new MouseEvent('contextmenu', {bubbles:true, cancelable:true})); }}>{menu.name} settings <span>↗</span></button>}
    <div className="workspace-context-list">{toolButtons.map((button,i)=>{
      const group=button.closest('[data-tool-group]'); const unavailable=planned(button);
      return <button key={i} role="menuitem" type="button" disabled={unavailable && !group} onClick={()=>{
        if (group) { setMenu(null); group.querySelector('.workspace-group-expand')?.click(); return; }
        if (unavailable) return;
        mark(menu.group,button); setSelected(old=>({...old,[menu.id]:nameOf(button)}));
        button.click(); setMenu(null);
      }}><span>{group ? `${nameOf(button)} variants` : nameOf(button)}</span><small>{group ? '›' : unavailable ? 'Planned' : button.getAttribute('aria-pressed') === 'true' ? 'Selected' : ''}</small></button>;
    })}</div>

  </div>,document.body);
}
