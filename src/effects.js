// Atmosphere: dust motes, fake-volumetric light shafts, the floating orb,
// and the post-processing chain (MSAA → bloom → tone-mapped output).
import * as THREE from 'three';
import { EffectComposer } from 'three/addons/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/addons/postprocessing/RenderPass.js';
import { UnrealBloomPass } from 'three/addons/postprocessing/UnrealBloomPass.js';
import { OutputPass } from 'three/addons/postprocessing/OutputPass.js';

/* ------------------------------ dust motes ------------------------------- */
export function createDust(glowTex, count = 1600) {
  const pos = new Float32Array(count * 3);
  const speed = new Float32Array(count);
  for (let i = 0; i < count; i++) {
    pos[i * 3 + 0] = -105 + Math.random() * 210;
    pos[i * 3 + 1] = Math.random() * 285;
    pos[i * 3 + 2] = -255 + Math.random() * 340;
    speed[i] = 0.6 + Math.random() * 1.8;
  }
  const geo = new THREE.BufferGeometry();
  geo.setAttribute('position', new THREE.BufferAttribute(pos, 3));
  const mat = new THREE.PointsMaterial({
    size: 0.55,
    map: glowTex,
    color: 0x9fc8d8,
    transparent: true,
    opacity: 0.32,
    depthWrite: false,
    blending: THREE.AdditiveBlending,
    sizeAttenuation: true,
  });
  const points = new THREE.Points(geo, mat);
  points.userData.noExport = true;
  points.frustumCulled = false;

  return {
    points,
    update(dt, t) {
      const arr = geo.attributes.position.array;
      for (let i = 0; i < count; i++) {
        arr[i * 3 + 1] -= speed[i] * dt;
        arr[i * 3] += Math.sin(t * 0.3 + i) * 0.004;
        if (arr[i * 3 + 1] < 0) arr[i * 3 + 1] = 285;
      }
      geo.attributes.position.needsUpdate = true;
    },
  };
}

/* ---------------------------- light shafts ------------------------------- */
const shaftVert = /* glsl */`
  varying vec3 vN;
  varying vec3 vV;
  varying vec2 vUv;
  void main() {
    vUv = uv;
    vN = normalize(normalMatrix * normal);
    vec4 mv = modelViewMatrix * vec4(position, 1.0);
    vV = normalize(-mv.xyz);
    gl_Position = projectionMatrix * mv;
  }
`;
const shaftFrag = /* glsl */`
  uniform vec3 uColor;
  uniform float uIntensity;
  varying vec3 vN;
  varying vec3 vV;
  varying vec2 vUv;
  void main() {
    float facing = abs(dot(normalize(vN), normalize(vV)));
    float beam = pow(facing, 1.7);
    float grad = smoothstep(0.0, 0.30, vUv.y) * (0.30 + 0.70 * vUv.y);
    float a = beam * grad * uIntensity;
    gl_FragColor = vec4(uColor, a);
  }
`;

export function createShaft({ x, z, topR = 7, botR = 17, tilt = 0.05 }) {
  const h = 292;
  const geo = new THREE.CylinderGeometry(topR, botR, h, 48, 1, true);
  const mat = new THREE.ShaderMaterial({
    vertexShader: shaftVert,
    fragmentShader: shaftFrag,
    uniforms: {
      uColor: { value: new THREE.Color(0xbfdcf2) },
      uIntensity: { value: 0.16 },
    },
    transparent: true,
    depthWrite: false,
    blending: THREE.AdditiveBlending,
    side: THREE.DoubleSide,
  });
  const mesh = new THREE.Mesh(geo, mat);
  mesh.position.set(x, h / 2 + 4, z);
  mesh.rotation.z = tilt;
  mesh.rotation.x = -tilt * 0.6;
  mesh.userData.noExport = true;
  mesh.renderOrder = 5;
  return mesh;
}

/* ------------------------------ floating orb ----------------------------- */
export function createOrb(glowTex) {
  const g = new THREE.Group();
  const core = new THREE.Mesh(
    new THREE.IcosahedronGeometry(1.15, 3),
    new THREE.MeshStandardMaterial({
      color: 0x0a0a0a, emissive: 0xf4fbff, emissiveIntensity: 7, roughness: 0.3,
    }));
  g.add(core);

  const halo = new THREE.Sprite(new THREE.SpriteMaterial({
    map: glowTex, color: 0xd6ecff, transparent: true,
    blending: THREE.AdditiveBlending, depthWrite: false, opacity: 0.9,
  }));
  halo.scale.setScalar(15);
  halo.userData.noExport = true; // sprite halo — viewers can't use it, core sphere exports
  g.add(halo);

  const light = new THREE.PointLight(0xdceeff, 130, 130, 1.7);
  g.add(light);

  g.position.set(-6, 92, -28);
  g.userData.noExport = false;

  const base = g.position.clone();
  return {
    group: g,
    update(t) {
      g.position.y = base.y + Math.sin(t * 0.7) * 2.4;
      g.position.x = base.x + Math.sin(t * 0.23) * 3.2;
      g.position.z = base.z + Math.cos(t * 0.19) * 2.6;
      core.rotation.y = t * 0.6;
      core.rotation.x = t * 0.3;
      const pulse = 1 + Math.sin(t * 2.1) * 0.08;
      halo.scale.setScalar(15 * pulse);
      light.intensity = 130 * (1 + Math.sin(t * 2.1) * 0.15);
    },
  };
}

/* ----------------------------- post pipeline ----------------------------- */
export function createComposer(renderer, scene, camera) {
  const size = renderer.getDrawingBufferSize(new THREE.Vector2());
  const rt = new THREE.WebGLRenderTarget(size.x, size.y, {
    type: THREE.HalfFloatType,
    samples: 4,
  });
  const composer = new EffectComposer(renderer, rt);
  composer.addPass(new RenderPass(scene, camera));
  const bloom = new UnrealBloomPass(
    new THREE.Vector2(size.x, size.y), 0.55, 0.6, 0.85);
  composer.addPass(bloom);
  composer.addPass(new OutputPass());
  return { composer, bloom };
}