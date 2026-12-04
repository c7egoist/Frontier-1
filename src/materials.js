// Shared PBR material registry.
import * as THREE from 'three';
import { makeTextures } from './textures.js';

function rep(tex, x, y) {
  const c = tex.clone();
  c.repeat.set(x, y);
  c.needsUpdate = true;
  return c;
}

export function createMaterials(aniso = 4) {
  const tx = makeTextures(aniso);

  const std = (o) => new THREE.MeshStandardMaterial(o);

  const M = {
    tx,

    // Vessel hull — crimson plating with bump-mapped panel lines
    hull: std({
      map: rep(tx.hull, 2, 1),
      bumpMap: rep(tx.hullBump, 2, 1),
      bumpScale: 0.6,
      metalness: 0.42,
      roughness: 0.46,
    }),
    hullNose: std({
      map: rep(tx.hull, 1, 0.4),
      metalness: 0.45,
      roughness: 0.42,
    }),
    hullDark: std({ color: 0x14161a, metalness: 0.62, roughness: 0.55 }),
    engine: std({ color: 0x2b2e33, metalness: 0.92, roughness: 0.34 }),
    engineInner: std({ color: 0x0c0d10, metalness: 0.8, roughness: 0.5, side: THREE.BackSide }),

    // Structural steel — several tints/repeats of the same plating
    steelWall: std({ map: rep(tx.steel, 7, 4), metalness: 0.5, roughness: 0.62 }),
    steelCol: std({ map: rep(tx.steel, 1, 6), metalness: 0.55, roughness: 0.55 }),
    steelDark: std({ map: rep(tx.steel, 2, 2), color: 0x9aa2a8, metalness: 0.6, roughness: 0.5 }),
    steelMachine: std({ map: rep(tx.steel, 3, 1), color: 0xb8bec4, metalness: 0.55, roughness: 0.48 }),
    steelRed: std({ map: rep(tx.steel, 2, 1), color: 0xc25560, metalness: 0.45, roughness: 0.52 }),

    grate: std({ map: rep(tx.grate, 26, 2), metalness: 0.6, roughness: 0.55 }),
    concrete: std({ map: rep(tx.concrete, 9, 13), metalness: 0.12, roughness: 0.92 }),
    hazard: std({ map: tx.hazard, metalness: 0.35, roughness: 0.6 }),

    pipe: std({ color: 0x59616a, metalness: 0.85, roughness: 0.38 }),
    pipeRust: std({ map: rep(tx.steel, 4, 1), color: 0x8a6a4d, metalness: 0.6, roughness: 0.6 }),
    cable: std({ color: 0x0b0c0e, metalness: 0.2, roughness: 0.9 }),

    lampLens: std({ color: 0x0b0b0b, emissive: 0xffd9a3, emissiveIntensity: 4.2 }),
    beacon: std({ color: 0x1a0505, emissive: 0xff2222, emissiveIntensity: 3.0 }),
    skylight: new THREE.MeshBasicMaterial({ color: 0xd9edff, toneMapped: false }),
    stripLight: new THREE.MeshBasicMaterial({ color: 0x9fd4ff, toneMapped: false }),

    sign: std({ map: tx.sign, metalness: 0.3, roughness: 0.7 }),
  };

  // Decal materials (transparent hull wraps)
  M.decalLogo = std({
    map: tx.logo, transparent: true, depthWrite: false,
    metalness: 0.4, roughness: 0.5, polygonOffset: true, polygonOffsetFactor: -2,
  });
  M.decalSerial = std({
    map: tx.serial, transparent: true, depthWrite: false,
    metalness: 0.4, roughness: 0.5, polygonOffset: true, polygonOffsetFactor: -2,
  });

  return M;
}