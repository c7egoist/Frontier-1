import Native from './NativePanels.json' with { type: 'json' };

// Direct equivalents only. Other source-specific quantities remain in the
// isolated reference draft instead of silently altering unrelated engine fields.
const Maps = {
  moon: { Phase:'phase', Azimuth:'azimuth', Elevation:'elevation', Size:'angular', Bright:'brightness' },
  atmosphere: { Rayleigh:'rayleigh', Mie:'mie', Ozone:'ozone', 'Mie Anisotropy':'mieG', 'Sky Brightness':'intensity' },
  stars: { Brightness:'brightness', 'Point Size':'size', 'Celestial rotation':'rotation', 'Milky Way':'milkyway' },
  wind: { Speed:'speed', Bearing:'direction', Gust:'gust', Turbulence:'turbulence' },
};
function defaultOf(panel, name) {
  if (panel === 'stars' && name === 'Milky Way') return true;
  return Native.Panels[panel]?.find(f=>f.Label===name)?.Default;
}
const prefixOf = (panel, slot) => panel === 'moon' ? `moon${slot}:` : '';
export function CelestialReferenceValues(panel, values = {}, slot = 0) {
  const mapping=Maps[panel]; if (!mapping) return {};
  const prefix=prefixOf(panel,slot), draft=panel==='moon' ? values.MoonReferenceProperties?.[slot] : values.ReferenceInspector?.Properties;
  return Object.fromEntries(Object.entries(mapping).map(([name,key])=>[key,values[prefix+name] ?? draft?.[key] ?? defaultOf(panel,name)]).filter(([,v])=>v!==undefined));
}
export function CelestialReferenceChanges(panel, values = {}, props = {}, slot = 0) {
  const mapping=Maps[panel]; if(!mapping)return {};
  const old=CelestialReferenceValues(panel,values,slot), prefix=prefixOf(panel,slot), result={};
  const draft=panel==='moon' ? values.MoonReferenceProperties?.[slot] : values.ReferenceInspector?.Properties;
  for(const [name,key] of Object.entries(mapping))
    if(!(panel === 'moon' && name === 'Phase' && values[prefix+'Follow Sky']) && props[key] !== undefined &&
      (props[key] !== old[key] || (values[prefix+name] === undefined && draft?.[key] !== undefined))) result[prefix+name]=props[key];
  return result;
}
export function WithoutCelestialDuplicates(panel, props = {}) {
  const result={...props}; for(const key of Object.values(Maps[panel] || {})) delete result[key]; return result;
}
