// Catwalk / gantry walkway network: wall runs, crossing bridges, stair towers.
import * as THREE from 'three';
import { walkway, stairs, railing, strut, instanced } from './helpers.js';

function place(group, x, y, z, ry = 0) {
  group.position.set(x, y, z);
  group.rotation.y = ry;
  return group;
}

export function buildCatwalks(M) {
  const g = new THREE.Group();
  g.name = 'catwalks';

  // --- main foreground walkway (the one in the concept art, low & long) ---
  g.add(place(walkway({ len: 236, width: 3.6, mats: M }), 0, 7, 58));
  // support columns + diagonal braces under it
  const cols = [];
  for (let x = -100; x <= 100; x += 25) {
    cols.push({ p: [x, 3.4, 58] });
    g.add(strut(new THREE.Vector3(x, 6.6, 58), new THREE.Vector3(x + 6, 0, 66), 0.28, M.steelDark));
    g.add(strut(new THREE.Vector3(x, 6.6, 58), new THREE.Vector3(x - 6, 0, 50), 0.28, M.steelDark));
  }
  g.add(instanced(new THREE.CylinderGeometry(0.42, 0.5, 6.8, 14), M.steelDark, cols));

  // --- wall runs (rotated 90°: length along Z) ---
  g.add(place(walkway({ len: 330, width: 3.0, mats: M }), -101, 22, -80, Math.PI / 2));
  g.add(place(walkway({ len: 330, width: 3.0, mats: M }), 101, 34, -80, Math.PI / 2));
  g.add(place(walkway({ len: 250, width: 2.6, mats: M }), 101, 78, -110, Math.PI / 2));
  g.add(place(walkway({ len: 200, width: 2.6, mats: M }), -101, 96, -140, Math.PI / 2));

  // --- crossing bridges at mid height ---
  g.add(place(walkway({ len: 208, width: 3.2, mats: M }), 0, 46, -30));
  g.add(place(walkway({ len: 190, width: 2.8, mats: M }), 10, 118, -160));
  // bridge support columns
  for (const [x, z, top] of [[-70, -30, 46], [70, -30, 46], [-60, -160, 118], [80, -160, 118]]) {
    g.add(strut(new THREE.Vector3(x, 0, z), new THREE.Vector3(x, top - 0.5, z), 0.55, M.steelDark, 12));
  }

  // --- stair flights connecting levels (each flight lands on a deck) ---
  // floor → left wall walkway (22 m)
  const s1 = stairs({ rise: 22, run: 30, width: 2.6, mats: M });
  s1.position.set(-95, 0, 40);
  s1.rotation.y = Math.PI / 2 + 0.25;
  g.add(s1);
  // floor → mid landing (17 m), hugging the right wall
  const s2 = stairs({ rise: 17, run: 24, width: 2.6, mats: M });
  s2.position.set(95, 0, 10);
  s2.rotation.y = Math.PI / 2 + 0.1;
  g.add(s2);
  const lm = M.grate.clone();
  lm.map = M.grate.map.clone();
  lm.map.repeat.set(2, 2);
  lm.map.needsUpdate = true;
  const landing = new THREE.Mesh(new THREE.BoxGeometry(4.6, 0.3, 4.6), lm);
  landing.position.set(92, 16.85, -16);
  landing.castShadow = landing.receiveShadow = true;
  g.add(landing);
  g.add(railing(
    new THREE.Vector3(89.7, 18, -18.3), new THREE.Vector3(89.7, 18, -13.7), { mat: M.steelDark }));
  g.add(railing(
    new THREE.Vector3(89.7, 18, -18.3), new THREE.Vector3(94.3, 18, -18.3), { mat: M.steelDark }));
  // landing → right wall walkway (17 m)
  const s3 = stairs({ rise: 17, run: 24, width: 2.6, mats: M });
  s3.position.set(94, 17, -18);
  s3.rotation.y = -1.21;
  g.add(s3);
  // right walkway → upper walkway (44 m), straight wall run
  const s4 = stairs({ rise: 44, run: 40, width: 2.6, mats: M });
  s4.position.set(100.8, 34, -58);
  s4.rotation.y = Math.PI / 2;
  g.add(s4);
  // foreground walkway → mid bridge (39 m, long access run)
  const s5 = stairs({ rise: 39, run: 86, width: 2.6, mats: M });
  s5.position.set(-52, 7, 57);
  s5.rotation.y = Math.PI / 2 - 0.12;
  g.add(s5);

  // --- short service stubs off the walls ---
  g.add(place(walkway({ len: 26, width: 2.2, mats: M }), -88, 60, -20, 0.5));
  g.add(place(walkway({ len: 22, width: 2.2, mats: M }), 88, 96, -190, -0.4));

  return g;
}