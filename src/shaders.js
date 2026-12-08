import * as THREE from 'three';

/* ---------------------------------------------------------------
   Shared GLSL: procedural underwater caustics + fish body wave
----------------------------------------------------------------*/

export const CAUSTIC_GLSL = /* glsl */ `
float fishCaustics(vec2 p, float t){
  vec2 i = p;
  float c = 1.0;
  const float inten = 0.0045;
  for (int n = 0; n < 4; n++) {
    float tt = t * (1.0 - (3.5 / float(n + 1)));
    i = p + vec2(cos(tt - i.x) + sin(tt + i.y), sin(tt - i.y) + cos(tt + i.x));
    c += 1.0 / length(vec2(p.x / (sin(i.x + tt) / inten), p.y / (cos(i.y + tt) / inten)));
  }
  c /= 4.0;
  c = 1.17 - pow(c, 1.4);
  return clamp(pow(abs(c), 7.0), 0.0, 2.5);
}
`;

export const WAVE_GLSL = /* glsl */ `
uniform float uPhase;
uniform float uAmp;
uniform float uWaveLen;
uniform float uBodyLen;
uniform float uHeadZ;
uniform float uZOffset;

vec3 fishWavePos(vec3 p){
  float t = clamp((uHeadZ - (p.z + uZOffset)) / uBodyLen, 0.0, 1.45);
  float tb = min(t, 1.0);
  float env = pow(smoothstep(0.03, 1.0, tb), 1.5);
  env += 0.45 * smoothstep(1.0, 1.45, t);
  float ph = uPhase - t * uWaveLen;
  p.x += sin(ph) * uAmp * env;
  return p;
}

float fishWaveSlope(vec3 p){
  float t = clamp((uHeadZ - (p.z + uZOffset)) / uBodyLen, 0.0, 1.45);
  float tb = min(t, 1.0);
  float env = pow(smoothstep(0.03, 1.0, tb), 1.5);
  env += 0.45 * smoothstep(1.0, 1.45, t);
  float ph = uPhase - t * uWaveLen;
  return cos(ph) * uAmp * env * (uWaveLen / uBodyLen);
}
`;

/** Build the per-material uniform block. Entries passed in `shared`
 *  are the SAME objects across a fish's materials, so one write
 *  updates body, fins and pectorals together. */
export function makeUniforms(shared, zOffset = 0) {
  return { ...shared, uZOffset: { value: zOffset } };
}

export function makeSharedUniforms(bodyLen, waveLen, amp) {
  return {
    uPhase: { value: Math.random() * Math.PI * 2 },
    uAmp: { value: amp },
    uWaveLen: { value: waveLen },
    uBodyLen: { value: bodyLen },
    uHeadZ: { value: bodyLen * 0.5 },
    uTime: { value: 0 },
  };
}

/** Inject the travelling body wave into a standard/physical material. */
export function injectWave(shader, uniforms, { normals = true, varyings = true } = {}) {
  Object.assign(shader.uniforms, uniforms);

  const varyDecl = varyings ? 'varying vec3 vWPos;\nvarying vec3 vWNrm;\n' : '';

  shader.vertexShader = shader.vertexShader
    .replace('#include <common>', `#include <common>\n${WAVE_GLSL}\n${varyDecl}`)
    .replace(
      '#include <beginnormal_vertex>',
      normals
        ? /* glsl */ `#include <beginnormal_vertex>
        {
          float slope = fishWaveSlope(position);
          objectNormal = normalize(vec3(objectNormal.x, objectNormal.y, objectNormal.z - slope * objectNormal.x));
        }`
        : '#include <beginnormal_vertex>'
    )
    .replace(
      '#include <begin_vertex>',
      /* glsl */ `#include <begin_vertex>
      transformed = fishWavePos(position);
      ${varyings ? 'vWPos = (modelMatrix * vec4(transformed, 1.0)).xyz;\nvWNrm = normalize(mat3(modelMatrix) * objectNormal);' : ''}`
    );

  if (varyings) {
    shader.fragmentShader = shader.fragmentShader.replace(
      '#include <common>',
      '#include <common>\nvarying vec3 vWPos;\nvarying vec3 vWNrm;\n'
    );
  }
}

/** Project animated caustic light + a wet fresnel rim onto a lit material. */
export function injectAtmosphere(shader, uniforms, { rim = 0.3, caustic = 0.22, rimColor = 0x9fd8ff } = {}) {
  Object.assign(shader.uniforms, uniforms, {
    uRim: { value: rim },
    uCaustic: { value: caustic },
    uRimColor: { value: new THREE.Color(rimColor) },
  });

  shader.fragmentShader = shader.fragmentShader
    .replace(
      '#include <common>',
      /* glsl */ `#include <common>
      uniform float uTime;
      uniform float uRim;
      uniform float uCaustic;
      uniform vec3 uRimColor;
      ${CAUSTIC_GLSL}`
    )
    .replace(
      '#include <emissivemap_fragment>',
      /* glsl */ `#include <emissivemap_fragment>
      {
        float caus = fishCaustics(vWPos.xz * 0.32 + vec2(uTime * 0.07, uTime * 0.052), uTime * 0.55);
        float up = clamp(vWNrm.y * 0.65 + 0.5, 0.0, 1.0);
        totalEmissiveRadiance += vec3(0.45, 0.8, 1.0) * caus * uCaustic * up;
        vec3 V = normalize(vViewPosition);
        float fres = pow(1.0 - clamp(dot(normal, V), 0.0, 1.0), 3.0);
        totalEmissiveRadiance += uRimColor * fres * uRim;
      }`
    );
}

/** Shadow-caster twin of a waved material so swimming shadows bend too. */
export function makeWaveDepthMaterial(uniforms) {
  const depthMat = new THREE.MeshDepthMaterial({ depthPacking: THREE.RGBADepthPacking });
  depthMat.onBeforeCompile = (shader) => injectWave(shader, uniforms, { normals: false, varyings: false });
  depthMat.customProgramCacheKey = () => 'fish-wave-depth';
  return depthMat;
}
