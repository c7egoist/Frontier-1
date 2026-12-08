import * as THREE from 'three';
import {
  buildBody,
  buildFins,
  buildPectoral,
  buildBarbels,
  eyeAnchor,
  buildEye,
  bodyHalfW,
  bodyBottomY,
  bodyZ,
  profile,
} from './fishGeometry.js';
import {
  makeSharedUniforms,
  makeUniforms,
  injectWave,
  injectAtmosphere,
  makeWaveDepthMaterial,
} from './shaders.js';

const barbelMat = new THREE.MeshStandardMaterial({
  color: 0xe8c9a2,
  roughness: 0.65,
  metalness: 0,
});

/** One individual: anatomy meshes + shared swim-wave uniforms. */
export class Fish {
  constructor(sp, index, assets) {
    this.sp = sp;
    this.index = index;
    this.id = `${sp.id}-${index}`;
    const L = sp.shape.L;
    this.L = L;
    this.speed01 = 0.3;
    this.phase = Math.random() * Math.PI * 2;
    this.flutPhase = Math.random() * Math.PI * 2;
    this.state = 'cruising';

    this.group = new THREE.Group();
    this.group.rotation.order = 'YXZ';

    // shared uniform objects → one write drives body + fins + pectorals
    const shared = makeSharedUniforms(L, sp.swim.waveLen, sp.swim.ampFrac * L);
    this.shared = shared;
    this.uBody = makeUniforms(shared, 0);
    this.uFin = makeUniforms(shared, 0);

    /* ------------------------------- body ------------------------------- */
    const bodyTex = assets.get(sp.tex);
    this.bodyMat = new THREE.MeshPhysicalMaterial({
      map: bodyTex,
      color: new THREE.Color(sp.tint || '#ffffff'),
      bumpMap: bodyTex,
      bumpScale: 0.45,
      roughness: 0.36,
      metalness: 0,
      clearcoat: 0.32,
      clearcoatRoughness: 0.36,
      envMapIntensity: 0.55,
    });
    const uBody = this.uBody;
    this.bodyMat.onBeforeCompile = (sh) => {
      injectWave(sh, uBody);
      injectAtmosphere(sh, uBody, { rim: 0.15, caustic: 0.08, rimColor: 0x9fd8ff });
    };
    this.bodyMat.customProgramCacheKey = () => 'fish-body';

    const bodyGeo = buildBody(sp.shape);
    this.body = new THREE.Mesh(bodyGeo, this.bodyMat);
    this.body.castShadow = true;
    this.body.receiveShadow = true;
    this.body.userData.fish = this;
    this.body.customDepthMaterial = makeWaveDepthMaterial(uBody);
    this.group.add(this.body);

    /* ------------------------------- fins ------------------------------- */
    const finTex = sp.finTex ? assets.get(sp.finTex) : null;
    if (finTex && sp.finUVSwap && !finTex.userData.swapped) {
      finTex.matrixAutoUpdate = false;
      finTex.matrix.set(0, 1, 0, 1, 0, 0, 0, 0, 1); // swap u/v for ray orientation
      finTex.userData.swapped = true;
    }

    const makeFinMat = (u) => {
      const m = new THREE.MeshStandardMaterial({
        map: finTex || null,
        color: finTex ? 0xffffff : new THREE.Color(sp.finTint || '#dddddd'),
        vertexColors: !!sp.vertexFins,
        transparent: true,
        opacity: 0.93,
        side: THREE.DoubleSide,
        roughness: 0.5,
        metalness: 0,
        envMapIntensity: 0.6,
      });
      m.onBeforeCompile = (sh) => {
        injectWave(sh, u);
        injectAtmosphere(sh, u, { rim: 0.26, caustic: 0.08, rimColor: 0xbfe8ff });
        sh.uniforms.uFinLift = { value: 0.45 };
        sh.fragmentShader = sh.fragmentShader
          .replace('#include <common>', '#include <common>\nuniform float uFinLift;')
          .replace(
            '#include <emissivemap_fragment>',
            '#include <emissivemap_fragment>\ntotalEmissiveRadiance += diffuseColor.rgb * uFinLift;'
          );
      };
      m.customProgramCacheKey = () => 'fish-fin';
      return m;
    };

    const finGeo = buildFins(sp.shape, sp.fins, {
      vertexFins: sp.vertexFins,
      tint: sp.finTint,
    });
    this.fins = new THREE.Mesh(finGeo, this.finMatCache || makeFinMat(this.uFin));
    this.fins.castShadow = true;
    this.fins.userData.fish = this;
    this.fins.customDepthMaterial = makeWaveDepthMaterial(this.uFin);
    this.group.add(this.fins);

    /* ----------------------------- pectorals ---------------------------- */
    const pecGeo = buildPectoral(sp.shape, sp.fins);
    const tP = sp.fins.pectoral.t;
    const hwP = bodyHalfW(sp.shape, tP);
    const hhP = profile(sp.shape.h)(tP) * L;
    const yC = (sp.shape.spine || 0) * Math.sin(Math.PI * tP) * L;
    const zP = bodyZ(sp.shape, tP);
    this.pectorals = [];
    for (const side of [1, -1]) {
      // pectoral geometry lives around its own root → tell the wave
      // shader where this root sits along the body axis
      const uP = makeUniforms(shared, zP);
      const mesh = new THREE.Mesh(pecGeo, makeFinMat(uP));
      mesh.position.set(side * hwP * 0.8, yC - hhP * 0.2, zP);
      mesh.rotation.order = 'YXZ';
      mesh.userData.fish = this;
      this.group.add(mesh);
      this.pectorals.push({ mesh, side });
    }

    /* -------------------------------- eyes ------------------------------ */
    const anchor = eyeAnchor(sp.shape, sp.eye);
    for (const side of [1, -1]) {
      const g = buildEye(sp.eye.iris, anchor.r);
      const out = anchor.out.clone();
      out.x *= side;
      const c = anchor.center.clone();
      c.x *= side;
      g.position.copy(c);
      g.quaternion.setFromUnitVectors(new THREE.Vector3(0, 0, 1), out.normalize());
      this.group.add(g);
    }

    /* ------------------------------ barbels ----------------------------- */
    if (sp.fins.barbels) {
      const tM = 0.02;
      for (const { geo, side } of buildBarbels(sp.shape)) {
        const m = new THREE.Mesh(geo, barbelMat);
        m.position.set(
          side * bodyHalfW(sp.shape, tM) * 0.5,
          bodyBottomY(sp.shape, tM) + 0.05 * L,
          bodyZ(sp.shape, tM) + 0.03 * L
        );
        m.rotation.z = side * 0.7;
        m.rotation.x = 0.15;
        this.group.add(m);
      }
    }

    this.pickMeshes = [this.body, this.fins];
  }

  /** Advance swim animation. `speed01` is 0 (hovering) … 1 (sprinting). */
  update(dt, time) {
    const sp = this.sp;
    const s = this.speed01;
    this.shared.uTime.value = time;

    if (dt > 0) {
      const hz = sp.swim.freq * (2 + s * 5); // tail-beat frequency scales with speed
      this.phase += dt * hz * Math.PI * 2;
      this.flutPhase += dt * sp.swim.flutter * (1.1 + s * 2.4) * Math.PI;
    }
    this.shared.uPhase.value = this.phase;
    this.shared.uAmp.value = sp.shape.L * sp.swim.ampFrac * (0.5 + s * 1.05);

    for (const p of this.pectorals) {
      p.mesh.rotation.y = -p.side * (0.3 + Math.sin(this.flutPhase) * 0.3 * (0.5 + s));
      p.mesh.rotation.x = -0.2 - Math.sin(this.flutPhase + 0.9) * 0.13 * (0.5 + s);
    }
  }
}
