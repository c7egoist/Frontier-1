// Configuration drafts only: these tools do not yet paint on Project Zero's scene.
const number = (v, fallback, min, max) => Number.isFinite(Number(v)) ? Math.max(min, Math.min(max, Number(v))) : fallback;
const colour = (v, fallback) => /^#[0-9a-f]{6}$/i.test(v || '') ? v.toLowerCase() : fallback;
export function normalizeExtraPaintTools(raw = {}) {
  if (!raw || typeof raw !== 'object' || Array.isArray(raw)) raw = {};
  const stamp = raw.stamp || {}, text = raw.text || {}, gradient = raw.gradient || {};
  return {
    stamp: { size:number(stamp.size,64,1,512), opacity:number(stamp.opacity,1,0,1), rotation:number(stamp.rotation,0,0,360), spacing:number(stamp.spacing,0.2,0.05,2) },
    text: { text:typeof text.text === 'string' ? text.text.slice(0,200) : 'Text', font:['Sans','Serif','Monospace'].includes(text.font) ? text.font : 'Sans', size:number(text.size,48,1,512), color:colour(text.color,'#ffffff'), opacity:number(text.opacity,1,0,1) },
    gradient: { type:['Linear','Radial'].includes(gradient.type) ? gradient.type : 'Linear', start:colour(gradient.start,'#e6a976'), end:colour(gradient.end,'#3c547c'), opacity:number(gradient.opacity,1,0,1), angle:number(gradient.angle,0,0,360) }
  };
}
