// ---------------------------------------------------------------------------
// gui.js — parameter panel. Generative parameters rebuild the formation;
// material parameters update silk uniforms live; spider parameters re-spawn.
// ---------------------------------------------------------------------------
import GUI from 'lil-gui';
import { PARAM_DEFAULTS } from '../web/webSystem.js';

export function buildGUI(app) {
  const gui = new GUI({ title: 'Procedural Spider Web' });
  const p = app.params;

  const regen = () => app.scheduleRegen();

  const fGen = gui.addFolder('Generation');
  fGen.add(p, 'seed', 1, 99999, 1).name('Seed').onChange(regen);
  fGen.add(p, 'density', 0.2, 2.0, 0.01).name('Web density').onChange(regen);
  fGen.add(p, 'strandCount', 0.1, 3.0, 0.01).name('Strand count').onChange(regen);
  fGen.add(p, 'strandThickness', 0.3, 3.0, 0.01).name('Strand thickness').onChange(regen);
  fGen.add(p, 'thicknessVariation', 0, 1.5, 0.01).name('Thickness variation').onChange(regen);
  fGen.add(p, 'webScale', 0.5, 2.0, 0.01).name('Web scale').onChange(regen);

  const fSheet = gui.addFolder('Sheets & tears');
  fSheet.add(p, 'sheetDensity', 0.4, 1.8, 0.01).name('Sheet density').onChange(regen);
  fSheet.add(p, 'sheetLayers', 1, 6, 1).name('Overlapping layers').onChange(regen);
  fSheet.add(p, 'coverage', 0.15, 1.0, 0.01).name('Coverage (solidity)').onChange(regen);
  fSheet.add(p, 'tearAmount', 0, 1, 0.01).name('Holes & tears').onChange(regen);
  fSheet.add(p, 'sagging', 0, 2.0, 0.01).name('Sagging').onChange(regen);
  fSheet.add(p, 'tension', 0, 1, 0.01).name('Tension').onChange(regen);
  fSheet.add(p, 'fuzzDensity', 0, 2.5, 0.01).name('Matting fuzz').onChange(regen);
  fSheet.add(p, 'debrisAmount', 0, 3, 0.01).name('Caught debris').onChange(regen);

  const fAnchor = gui.addFolder('Anchors & funnels');
  fAnchor.add(p, 'anchorSpread', 0.3, 2.0, 0.01).name('Anchor spread').onChange(regen);
  fAnchor.add(p, 'irregularity', 0, 1.5, 0.01).name('Irregularity').onChange(regen);
  fAnchor.add(p, 'funnelCount', 0, 3, 1).name('Funnel count').onChange(regen);
  fAnchor.add(p, 'funnelDepth', 0.3, 2.2, 0.01).name('Funnel depth').onChange(regen);
  fAnchor.add(p, 'funnelOpening', 0.5, 1.6, 0.01).name('Funnel opening').onChange(regen);

  const fMat = gui.addFolder('Material');
  fMat.add(p, 'translucency', 0, 1.5, 0.01).name('Translucency').onChange(() => app.applyMaterial());
  fMat.add(p, 'silkOpacity', 0.2, 1.0, 0.01).name('Silk opacity').onChange(() => app.applyMaterial());

  const fSp = gui.addFolder('Spiders');
  fSp.add(p, 'spiderCount', 0, 8, 1).name('Count').onChange(() => app.respopulateSpiders());
  fSp.add(p, 'spiderSpeed', 0.1, 3.0, 0.05).name('Speed');

  const fCam = gui.addFolder('Camera');
  const camState = { preset: 'overview' };
  fCam.add(camState, 'preset', ['overview', 'funnel', 'top', 'drape', 'cavity', 'under'])
    .name('View').onChange((v) => app.setPreset(v));
  fCam.add({ randomizeSeed() { p.seed = Math.floor(Math.random() * 99999) + 1; regen(); } }, 'randomizeSeed')
    .name('🎲 Randomize seed');

  gui.open();
  return gui;
}
