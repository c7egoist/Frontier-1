import { moonPanel } from './moon.js';
import { skyPanel } from './sky.js';
import { starsPanel } from './stars.js';
import { sunPanel } from './sun.js';
import { windPanel } from './wind.js';
import { fogPanel } from './fog.js';
import { cloudsPanel } from './clouds.js';
import { lightPanel } from './lights.js';
import { advancedLightPanel } from './advancedLights.js';

export const CUSTOM_PANELS = {
  moon: { build: moonPanel, owns: ['Orbit', 'Appearance'] },
  sky: { build: skyPanel, owns: ['Scattering', 'Look', 'Rendering'] },
  stars: { build: starsPanel, owns: ['Field', 'Sphere'] },
  pointlight: { build: lightPanel, owns: ['Transform', 'Emission'] },
  spotlight: { build: lightPanel, owns: ['Transform', 'Cone'] },
  ieslight: { build: advancedLightPanel, owns: ['Transform', 'Photometry'] },
  arealight: { build: advancedLightPanel, owns: ['Transform', 'Emitter'] },
  tubelight: { build: advancedLightPanel, owns: ['Transform', 'Emitter'] },
  clouds: { build: cloudsPanel, owns: ['Layer', 'Motion & tint'] },
  sun: { build: sunPanel, owns: ['Orbit', 'Disc & light'] },
  wind: { build: windPanel, owns: ['Field'] },
  fog: { build: fogPanel, owns: ['Volumetrics'] },
};
