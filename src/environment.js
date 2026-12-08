import * as THREE from 'three';
import { CAUSTIC_GLSL } from './shaders.js';
import { WORLD } from './species.js';

/* ---------------------------------------------------------------
   Underwater stage: gradient water dome, rippled sand with live
   caustics, god-ray shafts, rising bubbles, shimmering surface,
   rocks / sponges / anemone, pebbles, sun & fill lighting, IBL.
----------------------------------------------------------------*/

const NOISE_GLSL = /* glsl */ `
float hash21(vec2 p){ p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float vnoise(vec2 p){
  vec2 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  float a = hash21(i), b = hash21(i + vec2(1.0, 0.0));
  float c = hash21(i + vec2(0.0, 1.0)), d = hash21(i + vec2(1.0, 1.0));
  return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
`;

function hash3(x, y, z) {
  const s = Math.sin(x * 127.1 + y * 311.7 + z * 74.7) * 43758.5453;
  return s - Math.floor(s);
}
function vnoise3(x, y, z) {
  const xi = Math.floor(x), yi = Math.floor(y), zi = Math.floor(z);
  const xf = x - xi, yf = y - yi, zf = z - zi;
  const u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf), w = zf * zf * (3 - 2 * zf);
  const lerp = (a, b, t) => a + (b - a) * t;
  return lerp(
    lerp(lerp(hash3(xi, yi, zi), hash3(xi + 1, yi, zi), u), lerp(hash3(xi, yi + 1, zi), hash3(xi + 1, yi + 1, zi), u), v),
    lerp(lerp(hash3(xi, yi, zi + 1), hash3(xi + 1, yi, zi + 1), u), lerp(hash3(xi, yi + 1, zi + 1), hash3(xi + 1, yi + 1, zi + 1), u), v),
    w
  );
}

export function createEnvironment(scene, renderer) {
  const timeU = { value: 0 };
  const lite = new URLSearchParams(location.search).has('lite');

  /* ------------------------- water dome ------------------------- */
  const dome = new THREE.Mesh(
    new THREE.SphereGeometry(95, 40, 28),
    new THREE.ShaderMaterial({
      side: THREE.BackSide,
      depthWrite: false,
      fog: false,
      uniforms: { uTime: timeU },
      vertexShader: /* glsl */ `
        varying vec3 vDir;
        void main(){
          vDir = normalize(position);
          gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
        }`,
      fragmentShader: /* glsl */ `
        varying vec3 vDir;
        uniform float uTime;
        ${CAUSTIC_GLSL}
        void main(){
          float h = clamp(vDir.y * 0.5 + 0.5, 0.0, 1.0);
          vec3 deep = vec3(0.006, 0.045, 0.095);
          vec3 mid  = vec3(0.01, 0.1, 0.2);
          vec3 top  = vec3(0.05, 0.29, 0.46);
          vec3 col = mix(deep, mid, smoothstep(0.0, 0.5, h));
          col = mix(col, top, smoothstep(0.5, 1.0, h));
          float sun = pow(max(dot(normalize(vDir), normalize(vec3(0.4, 0.85, 0.3))), 0.0), 16.0);
          col += vec3(0.65, 0.92, 1.0) * sun * 0.55;
          float bands = fishCaustics(vDir.xz * 3.0 + vDir.y * 2.0, uTime * 0.3) * 0.05 * smoothstep(0.35, 1.0, h);
          col += vec3(0.45, 0.8, 1.0) * bands;
          gl_FragColor = vec4(col, 1.0);
        }`,
    })
  );
  dome.frustumCulled = false;
  scene.add(dome);

  /* --------------------------- seabed --------------------------- */
  const sandMat = new THREE.MeshStandardMaterial({
    color: 0x877b5c,
    roughness: 0.96,
    metalness: 0,
  });
  sandMat.onBeforeCompile = (sh) => {
    sh.uniforms.uTime = timeU;
    sh.vertexShader = sh.vertexShader
      .replace('#include <common>', '#include <common>\nvarying vec3 vWPosS;')
      .replace(
        '#include <begin_vertex>',
        '#include <begin_vertex>\nvWPosS = (modelMatrix * vec4(transformed, 1.0)).xyz;'
      );
    sh.fragmentShader = sh.fragmentShader
      .replace(
        '#include <common>',
        /* glsl */ `#include <common>
        uniform float uTime;
        varying vec3 vWPosS;
        ${NOISE_GLSL}
        ${CAUSTIC_GLSL}`
      )
      .replace(
        '#include <color_fragment>',
        /* glsl */ `#include <color_fragment>
        {
          vec2 wp = vWPosS.xz;
          float ripple = 0.5 + 0.5 * sin(wp.x * 1.15 + vnoise(wp * 0.22) * 5.5 + wp.y * 0.35);
          float grain = vnoise(wp * 5.5);
          diffuseColor.rgb *= 0.84 + 0.16 * ripple + 0.07 * grain;
          float caus = fishCaustics(wp * 0.3 + vec2(uTime * 0.055, uTime * 0.042), uTime * 0.5);
          diffuseColor.rgb += vec3(0.5, 0.85, 1.0) * caus * 0.17 * (0.45 + 0.55 * ripple);
        }`
      );
  };
  sandMat.customProgramCacheKey = () => 'sand-caustics';
  const sand = new THREE.Mesh(new THREE.PlaneGeometry(150, 150, 64, 64), sandMat);
  sand.rotation.x = -Math.PI / 2;
  sand.receiveShadow = true;
  scene.add(sand);

  /* --------------------------- lighting -------------------------- */
  const sun = new THREE.DirectionalLight(0xdaf5ff, 1.75);
  sun.position.set(10, 27, 7);
  sun.castShadow = true;
  sun.shadow.mapSize.set(lite ? 1024 : 2048, lite ? 1024 : 2048);
  sun.shadow.camera.left = -20;
  sun.shadow.camera.right = 20;
  sun.shadow.camera.top = 20;
  sun.shadow.camera.bottom = -20;
  sun.shadow.camera.near = 2;
  sun.shadow.camera.far = 70;
  sun.shadow.bias = -0.0004;
  sun.shadow.normalBias = 0.03;
  scene.add(sun);

  const fill = new THREE.DirectionalLight(0x2e7fb8, 0.32);
  fill.position.set(-9, 8, -11);
  scene.add(fill);

  const hemi = new THREE.HemisphereLight(0x86d9ff, 0x11301f, 0.5);
  scene.add(hemi);

  /* --------------------- image-based lighting --------------------- */
  {
    const envScene = new THREE.Scene();
    const grad = new THREE.Mesh(
      new THREE.SphereGeometry(50, 24, 16),
      new THREE.ShaderMaterial({
        side: THREE.BackSide,
        vertexShader: /* glsl */ `
          varying vec3 vDir;
          void main(){ vDir = normalize(position); gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`,
        fragmentShader: /* glsl */ `
          varying vec3 vDir;
          void main(){
            float h = clamp(vDir.y * 0.5 + 0.5, 0.0, 1.0);
            vec3 col = mix(vec3(0.01, 0.05, 0.09), vec3(0.16, 0.38, 0.55), pow(h, 1.4));
            float sun = pow(max(dot(vDir, normalize(vec3(0.4, 0.85, 0.3))), 0.0), 24.0);
            col += vec3(0.7, 0.75, 0.7) * sun;
            gl_FragColor = vec4(col, 1.0);
          }`,
      })
    );
    envScene.add(grad);
    const pmrem = new THREE.PMREMGenerator(renderer);
    scene.environment = pmrem.fromScene(envScene, 0.035).texture;
    pmrem.dispose();
  }

  /* -------------------------- god rays --------------------------- */
  const shaftGroup = new THREE.Group();
  const shaftMat = (phase, strength) =>
    new THREE.ShaderMaterial({
      transparent: true,
      depthWrite: false,
      side: THREE.DoubleSide,
      blending: THREE.AdditiveBlending,
      uniforms: { uTime: timeU, uPhase: { value: phase }, uStrength: { value: strength } },
      vertexShader: /* glsl */ `
        varying vec2 vUv;
        void main(){ vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`,
      fragmentShader: /* glsl */ `
        varying vec2 vUv;
        uniform float uTime, uPhase, uStrength;
        void main(){
          float edge = smoothstep(0.0, 0.4, vUv.x) * smoothstep(1.0, 0.6, vUv.x);
          float vert = smoothstep(0.0, 0.5, vUv.y) * (0.2 + 0.8 * vUv.y);
          float flick = 0.7 + 0.3 * sin(uTime * 0.6 + uPhase * 3.1);
          gl_FragColor = vec4(vec3(0.5, 0.84, 1.0), edge * vert * 0.2 * flick * uStrength);
        }`,
    });
  const shaftDefs = [
    [-6, 6, 0.14, 1.0],
    [3, -4, 0.1, 0.8],
    [8, 5, 0.12, 0.65],
    [-2, -8, 0.16, 0.75],
    [11, -1, 0.09, 0.6],
    [-10, -3, 0.13, 0.7],
  ];
  for (const [x, z, lean, str] of shaftDefs) {
    const w = 2.4 + Math.random() * 3;
    const m = new THREE.Mesh(new THREE.PlaneGeometry(w, 30), shaftMat(Math.random(), str));
    m.position.set(x, 9, z);
    m.rotation.y = Math.atan2(x, z) + Math.PI + (Math.random() - 0.5) * 0.7;
    m.rotation.z = lean * (x > 0 ? -1 : 1);
    shaftGroup.add(m);
  }
  scene.add(shaftGroup);

  /* ------------------------- water surface ----------------------- */
  const surface = new THREE.Mesh(
    new THREE.CircleGeometry(80, 64),
    new THREE.ShaderMaterial({
      transparent: true,
      depthWrite: false,
      side: THREE.FrontSide,
      fog: false,
      uniforms: { uTime: timeU },
      vertexShader: /* glsl */ `
        varying vec3 vW;
        void main(){
          vW = (modelMatrix * vec4(position, 1.0)).xyz;
          gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
        }`,
      fragmentShader: /* glsl */ `
        varying vec3 vW;
        uniform float uTime;
        ${CAUSTIC_GLSL}
        void main(){
          vec3 V = normalize(cameraPosition - vW);
          float zenith = clamp(V.y, 0.0, 1.0);
          float caus = fishCaustics(vW.xz * 0.2 + vec2(uTime * 0.05, uTime * 0.037), uTime * 0.45);
          /* Seen from below, the surface is mostly a dark mirror; only the
             overhead Snell window passes sunlight through. */
          float window = pow(zenith, 5.0);
          vec3 deep = vec3(0.012, 0.075, 0.145);
          vec3 bright = vec3(0.34, 0.68, 0.9);
          vec3 col = mix(deep, bright, window * 0.88 + caus * 0.22 * window);
          float sd = length(vW.xz - vec2(9.0, 6.0));
          col += vec3(0.75, 0.95, 1.0) * exp(-sd * sd * 0.0045) * window * (0.30 + caus * 0.55);
          float dist = length(vW.xz);
          float fade = 1.0 - smoothstep(26.0, 56.0, dist);
          gl_FragColor = vec4(col, (0.16 + 0.40 * window) * fade);
        }`,
    })
  );
  surface.rotation.x = Math.PI / 2;
  surface.position.y = WORLD.surfaceY;
  scene.add(surface);

  /* --------------------------- bubbles --------------------------- */
  const N_B = lite ? 160 : 420;
  const bPos = new Float32Array(N_B * 3);
  const bSpeed = new Float32Array(N_B);
  const bPhase = new Float32Array(N_B);
  const bSize = new Float32Array(N_B);
  for (let i = 0; i < N_B; i++) {
    bPos[i * 3] = (Math.random() - 0.5) * 32;
    bPos[i * 3 + 1] = Math.random() * WORLD.surfaceY;
    bPos[i * 3 + 2] = (Math.random() - 0.5) * 32;
    bSpeed[i] = 0.18 + Math.random() * 0.55;
    bPhase[i] = Math.random() * Math.PI * 2;
    bSize[i] = 2.2 + Math.random() * 5;
  }
  const bGeo = new THREE.BufferGeometry();
  bGeo.setAttribute('position', new THREE.BufferAttribute(bPos, 3));
  bGeo.setAttribute('aSpeed', new THREE.BufferAttribute(bSpeed, 1));
  bGeo.setAttribute('aPhase', new THREE.BufferAttribute(bPhase, 1));
  bGeo.setAttribute('aSize', new THREE.BufferAttribute(bSize, 1));
  const bubbles = new THREE.Points(
    bGeo,
    new THREE.ShaderMaterial({
      transparent: true,
      depthWrite: false,
      uniforms: { uTime: timeU },
      vertexShader: /* glsl */ `
        attribute float aSpeed, aPhase, aSize;
        uniform float uTime;
        varying float vA;
        void main(){
          vec3 p = position;
          p.y = mod(p.y + uTime * aSpeed, ${WORLD.surfaceY.toFixed(1)});
          p.x += sin(uTime * (0.5 + aSpeed) + aPhase) * 0.25;
          p.z += cos(uTime * 0.45 + aPhase * 1.7) * 0.25;
          vec4 mv = modelViewMatrix * vec4(p, 1.0);
          gl_PointSize = min(aSize * (48.0 / max(1.0, -mv.z)), 64.0);
          gl_Position = projectionMatrix * mv;
          vA = 0.55 + 0.45 * sin(aPhase * 3.0 + uTime * 0.5);
        }`,
      fragmentShader: /* glsl */ `
        varying float vA;
        void main(){
          vec2 d = gl_PointCoord - 0.5;
          float r = length(d);
          if (r > 0.5) discard;
          float body = smoothstep(0.5, 0.34, r);
          float rim = smoothstep(0.5, 0.44, r) - smoothstep(0.4, 0.3, r);
          vec3 col = vec3(0.78, 0.93, 1.0);
          gl_FragColor = vec4(col, (body * 0.1 + rim * 0.34) * (0.5 + vA * 0.4));
        }`,
    })
  );
  bubbles.frustumCulled = false;
  scene.add(bubbles);

  /* ---------------------------- rocks ---------------------------- */
  const rockGeoBase = new THREE.IcosahedronGeometry(1, 4);
  const makeRock = (scale, color, seed) => {
    const g = rockGeoBase.clone();
    const p = g.attributes.position;
    for (let i = 0; i < p.count; i++) {
      const x = p.getX(i), y = p.getY(i), z = p.getZ(i);
      const n = vnoise3(x * 1.7 + seed, y * 1.7 + seed * 2, z * 1.7 + seed * 3);
      const k = 0.72 + 0.55 * n;
      p.setXYZ(i, x * k, y * k * 0.78, z * k);
    }
    g.computeVertexNormals();
    const m = new THREE.Mesh(
      g,
      new THREE.MeshStandardMaterial({ color, roughness: 0.95, metalness: 0.02 })
    );
    m.scale.setScalar(scale);
    m.castShadow = true;
    m.receiveShadow = true;
    return m;
  };
  const rockDefs = [
    [-6.4, 5.4, 2.7, 0x4b5563],
    [-4.2, 6.9, 1.6, 0x55606e],
    [-8.1, 3.4, 1.9, 0x48545f],
    [3.2, -6.4, 2.3, 0x4f5a66],
    [8.2, -7.6, 1.7, 0x525e6a],
    [10.4, 4.2, 2.4, 0x4a5560],
    [-10.2, -4.4, 2.0, 0x505b66],
    [0.4, 9.4, 1.9, 0x4d5863],
    [12.2, -1.8, 1.5, 0x545f6b],
    [-2.4, -10.6, 2.4, 0x4b5561],
    [6.8, 8.8, 1.8, 0x515c67],
  ];
  rockDefs.forEach(([x, z, s, c], i) => {
    const r = makeRock(s, c, i * 7.31);
    r.position.set(x, s * 0.28, z);
    r.rotation.y = i * 1.7;
    scene.add(r);
  });

  /* ------------------- anemone (clownfish home) ------------------ */
  const anemonePos = new THREE.Vector3(-6.0, 1.85, 5.1);
  {
    const base = new THREE.Mesh(
      new THREE.SphereGeometry(1.5, 28, 18, 0, Math.PI * 2, 0, Math.PI / 2),
      new THREE.MeshStandardMaterial({ color: 0x8f7a58, roughness: 0.9 })
    );
    base.scale.y = 0.55;
    base.position.copy(anemonePos);
    base.castShadow = true;
    base.receiveShadow = true;
    scene.add(base);

    const T_N = 260;
    const tentGeo = new THREE.CapsuleGeometry(0.055, 0.72, 3, 7);
    const tentMat = new THREE.ShaderMaterial({
      uniforms: { uTime: timeU },
      vertexShader: /* glsl */ `
        uniform float uTime;
        varying float vY;
        varying vec3 vN;
        void main(){
          vec4 ip = instanceMatrix * vec4(position, 1.0);
          float ph = instanceMatrix[3][0] * 1.9 + instanceMatrix[3][2] * 1.4;
          float bend = pow(clamp((position.y + 0.42) / 0.86, 0.0, 1.0), 1.7);
          ip.x += sin(uTime * 1.15 + ph) * bend * 0.17;
          ip.z += cos(uTime * 0.95 + ph * 1.3) * bend * 0.15;
          ip.y += sin(uTime * 1.5 + ph) * bend * 0.05;
          vY = clamp((position.y + 0.44) / 0.9, 0.0, 1.0);
          vN = normalize(mat3(instanceMatrix) * normal);
          gl_Position = projectionMatrix * modelViewMatrix * ip;
        }`,
      fragmentShader: /* glsl */ `
        varying float vY;
        varying vec3 vN;
        void main(){
          vec3 base = vec3(0.78, 0.63, 0.45);
          vec3 tip = vec3(0.96, 0.9, 0.8);
          vec3 col = mix(base, tip, pow(vY, 1.5));
          float d = max(dot(normalize(vN), normalize(vec3(0.4, 0.85, 0.3))), 0.0);
          col *= 0.55 + 0.6 * d;
          gl_FragColor = vec4(col, 1.0);
        }`,
    });
    const tent = new THREE.InstancedMesh(tentGeo, tentMat, T_N);
    const m4 = new THREE.Matrix4();
    const q = new THREE.Quaternion();
    const up = new THREE.Vector3(0, 1, 0);
    const dir = new THREE.Vector3();
    const sc = new THREE.Vector3();
    for (let i = 0; i < T_N; i++) {
      const th = Math.random() * Math.PI * 2;
      const ph = Math.acos(2 * Math.random() - 1);
      dir.set(Math.sin(ph) * Math.cos(th), Math.abs(Math.cos(ph)) * 0.9 + 0.15, Math.sin(ph) * Math.sin(th)).normalize();
      const rr = 1.0 + Math.random() * 0.42;
      const s = 0.75 + Math.random() * 0.6;
      q.setFromUnitVectors(up, dir);
      sc.set(s, s, s);
      m4.compose(new THREE.Vector3(dir.x * rr, dir.y * rr * 0.6, dir.z * rr), q, sc);
      tent.setMatrixAt(i, m4);
    }
    tent.position.copy(anemonePos);
    tent.castShadow = true;
    scene.add(tent);
  }

  /* ----------------- sponges + brain coral ----------------------- */
  const spongeMat1 = new THREE.MeshStandardMaterial({ color: 0x7a5f9e, roughness: 0.85 });
  const spongeMat2 = new THREE.MeshStandardMaterial({ color: 0x9368b8, roughness: 0.85 });
  const spongeDefs = [
    [4.6, 6.6, 1.9, 0.26, 0],
    [5.3, 7.3, 1.3, 0.2, 1],
    [4.0, 7.5, 1.0, 0.17, 0],
    [-11.5, 6.5, 1.6, 0.22, 1],
    [-12.2, 5.8, 1.1, 0.16, 0],
    [9.8, -4.4, 1.5, 0.21, 1],
  ];
  for (const [x, z, h, r, mi] of spongeDefs) {
    const g = new THREE.CylinderGeometry(r * 0.7, r, h, 12, 1, true);
    const m = new THREE.Mesh(g, mi ? spongeMat2 : spongeMat1);
    m.position.set(x, h / 2 - 0.05, z);
    m.rotation.z = (Math.random() - 0.5) * 0.25;
    m.castShadow = true;
    scene.add(m);
  }
  {
    const brain = makeRock(1.15, 0x7f9457, 42.7);
    brain.position.set(-1.6, 0.5, -8.2);
    scene.add(brain);
  }

  /* --------------------------- pebbles --------------------------- */
  {
    const N = 90;
    const g = new THREE.SphereGeometry(0.14, 10, 8);
    const m = new THREE.MeshStandardMaterial({ color: 0xffffff, roughness: 1 });
    const inst = new THREE.InstancedMesh(g, m, N);
    const m4 = new THREE.Matrix4();
    const col = new THREE.Color();
    for (let i = 0; i < N; i++) {
      const x = (Math.random() - 0.5) * 30;
      const z = (Math.random() - 0.5) * 30;
      const s = 0.4 + Math.random() * 1.5;
      m4.makeScale(s, s * 0.7, s);
      m4.setPosition(x, 0.05 * s, z);
      inst.setMatrixAt(i, m4);
      col.setHSL(0.08 + Math.random() * 0.06, 0.18 + Math.random() * 0.2, 0.28 + Math.random() * 0.24);
      inst.setColorAt(i, col);
    }
    inst.receiveShadow = true;
    scene.add(inst);
  }

  /* --------------------------- backdrop -------------------------- */
  scene.fog = new THREE.FogExp2(0x0a3a56, 0.021);

  return {
    timeU,
    update(dt, time) {
      timeU.value = time;
    },
  };
}
