/*==========================================================================================================================================
                                                    ROCKFORMATIONS3.JS — Rock Studio 3.0
==========================================================================================================================================*/
// Rock formation library for the 3D Landscape (Studio 3.0).
//
// Two families, matching how the editor actually builds geometry:
//   • HEIGHTFIELD formations (mesa, butte, hoodoo, spire, fin, amphitheatre)
//     — part of the terrain surface itself, evaluated by TerrainLayerStack
//     (`formation_heightfield` layers). Drive/walk ON them like any terrain.
//   • MESH formations (natural arch, rock bridge, balanced rock, mushroom)
//     — placed volumes: arches/bridges use the volumetric `arch3d` spline
//     bore/bridge tools, balanced/mushroom rocks use the Pure-SDF fractured
//     rock layers (`rock_formation`, QEF meshing). The playable Utah Cliffs
//     demo builds the same catalogue as low-poly meshes.
//
// Every formation is a placed instance: { type, x, z, radiusM, heightM,
// yawDeg, elongation, seed }. `formationHeightAt()` is the heightfield
// sampler (height ABOVE the formation base; 0 outside the footprint).

import { Clamp3, Mix3, Smoothstep3, Hash3, TerraceQuantize } from './CanyonProfile.js';

export const FORMATION_LIBRARY = [
  { id: 'mesa',         name: 'Mesa',             family: 'heightfield', desc: 'Flat-topped plateau, terraced strata cliffs. Roads can run across the top.', radiusM: 320, heightM: 85 },
  { id: 'butte',        name: 'Butte',            family: 'heightfield', desc: 'Steep-sided tower mesa — plateau shrinks to a summit cap.', radiusM: 150, heightM: 95 },
  { id: 'hoodoo',       name: 'Hoodoo',           family: 'heightfield', desc: 'Stepped, banded spire with a hard caprock — the Bryce silhouette.', radiusM: 55, heightM: 70 },
  { id: 'spire',        name: 'Spire / Pinnacle', family: 'heightfield', desc: 'Needle pinnacle cluster point — a single sharp rock tooth.', radiusM: 45, heightM: 80 },
  { id: 'fin',          name: 'Rock Fin / Wall',  family: 'heightfield', desc: 'Thin elongated wall — tunnel portals and slot-canyon jaws.', radiusM: 190, heightM: 55 },
  { id: 'amphitheatre', name: 'Amphitheatre',     family: 'heightfield', desc: 'Horseshoe cliff bowl opening one way — hoodoo amphitheatres.', radiusM: 260, heightM: 80 },
  { id: 'arch',         name: 'Natural Arch',     family: 'mesh', desc: 'Volumetric arch3d span: drive/walk UNDER the opening.', radiusM: 120, heightM: 45 },
  { id: 'bridge',       name: 'Rock Bridge',      family: 'mesh', desc: 'Volumetric arch3d deck: drive OVER it, pass under it.', radiusM: 150, heightM: 40 },
  { id: 'balanced',     name: 'Balanced Rock',    family: 'mesh', desc: 'Pure-SDF split boulder (Al-Naslaa-style) on fractured base.', radiusM: 60, heightM: 35 },
  { id: 'mushroom',     name: 'Mushroom Rock',    family: 'mesh', desc: 'Wind-undercut pedestal with caprock (karst/tafoni tower).', radiusM: 55, heightM: 45 },
];

export const FORMATION_DEFAULTS = {
  mesa:         { radiusM: 320, heightM: 85, elongation: 1.25 },
  butte:        { radiusM: 150, heightM: 95, elongation: 1.1 },
  hoodoo:       { radiusM: 55,  heightM: 70, elongation: 1.0 },
  spire:        { radiusM: 45,  heightM: 80, elongation: 1.0 },
  fin:          { radiusM: 190, heightM: 55, elongation: 2.6 },
  amphitheatre: { radiusM: 260, heightM: 80, elongation: 1.0 },
  arch:         { radiusM: 120, heightM: 45, elongation: 1.0 },
  bridge:       { radiusM: 150, heightM: 40, elongation: 1.4 },
  balanced:     { radiusM: 60,  heightM: 35, elongation: 1.0 },
  mushroom:     { radiusM: 55,  heightM: 45, elongation: 1.0 },
};

export function createFormation(Type, Overrides = {}) {
  const D = FORMATION_DEFAULTS[Type] || FORMATION_DEFAULTS.mesa;
  return {
    type: Type,
    x: Overrides.x ?? 0, z: Overrides.z ?? 0,
    radiusM: Overrides.radiusM ?? D.radiusM,
    heightM: Overrides.heightM ?? D.heightM,
    yawDeg: Overrides.yawDeg ?? 0,
    elongation: Overrides.elongation ?? D.elongation,
    seed: Overrides.seed ?? 4029,
  };
}

function localFrame(F, X, Z) {
  const Yaw = (F.yawDeg || 0) * Math.PI / 180;
  const dx = X - (F.x || 0), dz = Z - (F.z || 0);
  const c = Math.cos(Yaw), s = Math.sin(Yaw);
  // Rotate world offset into formation-local space (length along local X).
  return { lx: dx * c - dz * s, lz: dx * s + dz * c };
}

/** Height [m] of a heightfield formation above its base at world (X,Z). 0 outside. */
export function formationHeightAt(F, X, Z) {
  if (!F || !F.type) return 0;
  const R = Math.max(4, F.radiusM || 100);
  const H = Math.max(1, F.heightM || 50);
  const Elong = Math.max(0.2, F.elongation || 1);
  const { lx, lz } = localFrame(F, X, Z);
  // Elliptical radius: elongation stretches the footprint along local X.
  const r = Math.hypot(lx / (R * Elong), lz / R);
  const seedJitter = (Hash3(Math.round(lx / 9), Math.round(lz / 9), (F.seed | 0) || 4029) - 0.5) * 0.05 * H;

  switch (F.type) {
    case 'mesa': {
      if (r >= 1.12) return 0;
      let t = Smoothstep3(1.08, 0.70, r); // note reversed edges → 1 inside
      if (r < 0.70) t = 1;
      t = TerraceQuantize(t, 6, 0.5);     // strata ledges on the cliff falloff
      return Math.max(0, H * t + seedJitter * t);
    }
    case 'butte': {
      if (r >= 0.95) return 0;
      let t = Smoothstep3(0.88, 0.52, r);
      if (r < 0.52) t = 1;
      t = TerraceQuantize(t, 5, 0.65);
      return Math.max(0, H * t + seedJitter * t);
    }
    case 'hoodoo': {
      if (r >= 1.0) return 0;
      // Stepped tower: radius quantised by height band gives the totem profile.
      let t = Math.pow(Clamp3(1 - r, 0, 1), 0.55);
      t = TerraceQuantize(t, 5, 0.8);
      // Caprock: the top band flares back out (hard protective slab).
      if (t > 0.86 && r < 0.62) t = Math.min(1, t + (0.62 - r) * 0.35);
      return Math.max(0, H * t + seedJitter * 0.4);
    }
    case 'spire': {
      if (r >= 1.0) return 0;
      const t = Math.pow(Clamp3(1 - r, 0, 1), 1.6);
      return Math.max(0, H * t + seedJitter);
    }
    case 'fin': {
      // Thin wall along local X, crest tapering at both ends.
      const endTaper = Smoothstep3(R * Elong, R * Elong * 0.55, Math.abs(lx));
      const wallT = Math.exp(-Math.pow(lz / (R * 0.14), 2));
      const crest = TerraceQuantize(0.72 + 0.28 * Math.sin(lx * 0.02 + (F.seed || 1)), 4, 0.4);
      return Math.max(0, H * wallT * endTaper * crest + seedJitter * wallT);
    }
    case 'amphitheatre': {
      if (r >= 1.15) return 0;
      // Horseshoe wall ring, open toward local −X (the mouth, angle ±π).
      const ang = Math.atan2(lz, lx);
      const mouthDist = Math.PI - Math.abs(ang); // 0 at −X axis → π at +X
      const openWedge = 1 - Smoothstep3(0.30, 0.95, mouthDist); // 1 inside the mouth
      // Wall band between r≈0.45..1.05; bowl floor inside rises gently.
      const wallBand = Smoothstep3(1.08, 0.80, r) * Smoothstep3(0.40, 0.62, r);
      const floorRise = Smoothstep3(0.05, 0.45, r) * 0.10;
      const t = Math.max(TerraceQuantize(wallBand, 6, 0.55), floorRise);
      return Math.max(0, H * t * (1 - openWedge * 0.94) + seedJitter * wallBand);
    }
    default:
      return 0; // mesh formations have no heightfield footprint
  }
}

export function isHeightfieldFormation(Type) {
  const L = FORMATION_LIBRARY.find(f => f.id === Type);
  return !!L && L.family === 'heightfield';
}
