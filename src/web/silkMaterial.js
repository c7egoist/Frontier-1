// ---------------------------------------------------------------------------
// silkMaterial.js — physically-motivated spider silk shading:
//  * wrapped diffuse + sky/sun lighting (soft, fibre-like)
//  * Kajiya-Kay anisotropic specular along strand tangent (silk sheen)
//  * backscatter glow (light through thin silk) driven by `translucency`
//  * fresnel edge sheen, per-instance tint/alpha variation
//  * alpha-to-coverage instead of alpha blending → correct depth sorting for
//    thousands of overlapping translucent strands without z-artifacts.
// Shared uniform objects let GUI sliders update every silk surface live.
// ---------------------------------------------------------------------------
import * as THREE from 'three';

export const silkUniforms = {
  uSunDir: { value: new THREE.Vector3(0.45, 0.78, 0.42).normalize() },
  uSunColor: { value: new THREE.Color(1.0, 0.96, 0.87) },
  uSkyColor: { value: new THREE.Color(0.52, 0.60, 0.72) },
  uGroundColor: { value: new THREE.Color(0.30, 0.26, 0.21) },
  uTranslucency: { value: 0.75 },
  uOpacity: { value: 0.85 },
  uBrightness: { value: 1.0 },
  uFogColor: { value: new THREE.Color(0x0a0b0d) },
  uFogDensity: { value: 0.028 },
  uTime: { value: 0 },
};

const VERT = /* glsl */`
  attribute float aAlpha;
  attribute vec3 aTint;
  #ifdef SHEET
    attribute float aEdge;     // 1 = interior, →0 near torn edges
    attribute float aShade;    // baked fold/layer shading
    varying vec2 vUv;
  #endif
  varying vec3 vWorldPos;
  varying vec3 vNormal;
  varying vec3 vTangent;
  varying float vAlpha;
  varying vec3 vTint;
  #include <common>
  #include <fog_pars_vertex>

  void main() {
    #ifdef SHEET
      vUv = uv;
    #endif
    vec3 transformed = position;
    vec3 objNormal = normal;
    #ifdef USE_INSTANCING
      mat4 im = instanceMatrix;
      transformed = (im * vec4(transformed, 1.0)).xyz;
      objNormal = mat3(im) * objNormal;      // radial normals: scale-invariant
      vTangent = normalize(mat3(im) * vec3(0.0, 1.0, 0.0));
    #else
      vTangent = vec3(0.0, 1.0, 0.0);
    #endif
    vec4 worldPos = modelMatrix * vec4(transformed, 1.0);
    vWorldPos = worldPos.xyz;
    vNormal = normalize(mat3(modelMatrix) * objNormal);
    vAlpha = aAlpha;
    vTint = aTint;
    vec4 mvPosition = viewMatrix * worldPos;
    gl_Position = projectionMatrix * mvPosition;
    #include <fog_vertex>
  }
`;

const FRAG = /* glsl */`
  precision highp float;
  uniform vec3 uSunDir;
  uniform vec3 uSunColor;
  uniform vec3 uSkyColor;
  uniform vec3 uGroundColor;
  uniform float uTranslucency;
  uniform float uOpacity;
  uniform float uBrightness;
  uniform float uTime;
  #ifdef SHEET
    uniform sampler2D uFibre;
    uniform float uFibreScale;
    uniform float uHoles;
    varying vec2 vUv;
    varying float vEdge;
    varying float vShadeAttr;
    float edgeFade() { return clamp(vEdge, 0.0, 1.0); }
    float shadeTerm() { return vShadeAttr; }
  #endif
  varying vec3 vWorldPos;
  varying vec3 vNormal;
  varying vec3 vTangent;
  varying float vAlpha;
  varying vec3 vTint;
  #include <common>
  #include <fog_pars_fragment>

  float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
  }
  float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1,0)), f.x),
               mix(hash12(i + vec2(0,1)), hash12(i + vec2(1,1)), f.x), f.y);
  }

  void main() {
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;
    vec3 V = normalize(cameraPosition - vWorldPos);
    vec3 L = normalize(uSunDir);
    vec3 T = normalize(vTangent);

    // wrapped diffuse (sub-surface-ish soft falloff)
    float ndl = dot(N, L);
    float wrap = clamp((ndl + 0.72) / 1.72, 0.0, 1.0);
    vec3 hemi = mix(uGroundColor, uSkyColor, N.y * 0.5 + 0.5);
    vec3 base = vTint;
    // silk reads neutral-warm white: dial the sky-blue ambient back
    vec3 col = base * (hemi * 0.66 + uSunColor * wrap * 1.25 + vec3(0.17, 0.165, 0.16));

    // Kajiya-Kay anisotropic highlight along the fibre
    vec3 H = normalize(L + V);
    float TdH = dot(T, H);
    float sinTH = sqrt(max(0.0, 1.0 - TdH * TdH));
    float spec = pow(sinTH, 90.0) * 0.62 + pow(sinTH, 22.0) * 0.16;
    col += uSunColor * spec * (0.6 + 0.4 * wrap);

    // fresnel sheen on grazing angles (silk edge glow)
    float fres = pow(1.0 - abs(dot(N, V)), 2.6);
    col += mix(uSkyColor, vec3(1.0), 0.5) * fres * 0.30;

    // backscatter: light passing through the silk from behind
    float back = pow(clamp(dot(V, -L) * 0.5 + 0.5, 0.0, 1.0), 3.2);
    col += uSunColor * back * uTranslucency * 0.55 * (0.4 + 0.6 * fres);

    float alpha = vAlpha * uOpacity * (0.78 + 0.20 * fres + spec * 0.35);

    #ifdef SHEET
      // procedural fibre matting modulates opacity + tone (no image assets)
      vec2 fuv = vUv * uFibreScale;
      float fib = texture2D(uFibre, fuv).r;
      float fib2 = texture2D(uFibre, fuv * 2.7 + vec2(0.37, 0.11)).r;
      float matting = clamp(fib * 1.6 + fib2 * 0.9, 0.0, 1.5);
      // streaky thread density variation (fine grain + fibre-direction streaks)
      float streak = 0.70 + 0.42 * vnoise(vUv * vec2(96.0, 15.0))
                   + 0.24 * vnoise(vUv * vec2(22.0, 240.0));
      alpha *= (0.48 + 1.05 * matting) * streak;
      alpha *= edgeFade() * 1.12;
      // dense silk scatters → membranes read brighter than single strands;
      // shade floor keeps backlit membranes glowing instead of crushing black
      col *= (0.94 + 0.26 * matting) * max(shadeTerm(), 0.55) * 1.45;
      // extra transmission glow when the sun sits behind the membrane
      col += base * uSunColor * back * uTranslucency * 0.38;
      alpha = clamp(alpha, 0.0, 1.0);
    #endif

    col *= uBrightness;
    gl_FragColor = vec4(col, alpha);
    #include <fog_fragment>
  }
`;

function injectSheetVaryings(src) {
  return src
    .replace('varying vec3 vTint;', 'varying vec3 vTint;\n  varying float vEdge;\n  varying float vShadeAttr;')
    .replace('vTint = aTint;', 'vTint = aTint;\n    vEdge = aEdge;\n    vShadeAttr = aShade;');
}

/** Instanced strand material (thin tubes). */
export function makeStrandMaterial() {
  const m = new THREE.ShaderMaterial({
    uniforms: Object.assign({}, THREE.UniformsLib.fog, silkUniforms),
    vertexShader: VERT,
    fragmentShader: FRAG,
    transparent: false,
    depthWrite: true,
    side: THREE.FrontSide,
    fog: true,
  });
  m.alphaToCoverage = true;
  return m;
}

/** Sheet / funnel membrane material. */
export function makeSheetMaterial(fibreTex, opts = {}) {
  const uniforms = Object.assign({}, THREE.UniformsLib.fog, silkUniforms, {
    uFibre: { value: fibreTex },
    uFibreScale: { value: opts.fibreScale ?? 3.0 },
    uHoles: { value: 0 },
  });
  const m = new THREE.ShaderMaterial({
    uniforms,
    vertexShader: injectSheetVaryings(VERT),
    fragmentShader: FRAG,
    transparent: false,
    depthWrite: true,
    side: THREE.DoubleSide,
    fog: true,
  });
  m.defines = { SHEET: 1 };
  m.alphaToCoverage = true;
  return m;
}
