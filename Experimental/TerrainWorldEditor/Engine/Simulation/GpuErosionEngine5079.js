/**
 * WebGL2 GPGPU Multi-Process Terrain Simulation Engine (Ported 1:1 from `5079e13` `GpuErosionEngine`).
 *
 * Runs directly on the shared WebGL2 context of `TerrainOceanViewport` (or a standalone WebGL2 canvas):
 *   - Ping-pong RGBA32F terrainTex (bedrock, coarseSed, fineSed, water), fluxTex, snowTex, chemTex,
 *     frostTex, mineralTex, obstacleTex, velocityFieldTex, and 32,768 Lagrangian GPU particles.
 *   - Supports both `5079e13` procedural landscape presets (`terrainType 0..18`) AND direct upload
 *     from any authored `TerrainRegion` thin-slab SDF heightfield (`uploadRegionRuntime`).
 *   - Supports Simulation Seasons (`rain`, `snow`, `wind`, `rockfall`, `chemical` one-by-one or
 *     simultaneous), `SeasonalClimate`, `FrostWeathering` (8 cryo processes), `WindRegime`,
 *     16-bed `StratigraphicColumn`, and 6-DOF 3D SDF `RockCalvingSystem`.
 *   - Pure-SDF viewport renders directly from GPU textures with ZERO live polygon meshes;
 *     `readbackToRegionRuntime(region)` is called strictly on Bake / Mesh Export!
 */

import {
  DEFAULT_EROSION_PARAMS,
  EMITTER_MODES,
  EROSION_LANDSCAPES,
  getVegetationDefaultsForLandscape,
} from './ErosionPresets5079.js';
import {
  CHEM_WEATHER_FRAG,
  FROST_DAMAGE_FRAG,
  FULLSCREEN_VERT,
  GPU_UPLOAD_TERRAIN_FRAG,
  INIT_PARTICLES_FRAG,
  INIT_SNOW_FRAG,
  INIT_TERRAIN_FRAG,
  MINERAL_ACCUM_FRAG,
  PARTICLE_RENDER_FRAG,
  PARTICLE_RENDER_VERT,
  PARTICLE_SCATTER_FRAG,
  PARTICLE_SCATTER_VERT,
  PARTICLE_STEP_FRAG,
  PROCEDURAL_MODIFIER_FRAG,
  ROCK_IMPRINT_FRAG,
  ROCK_OBSTACLE_FRAG,
  ROCK_TERRAIN_COUPLE_FRAG,
  SIM_TELEMETRY_FRAG,
  SNOW_CRYO_FRAG,
  TERRAIN_INTEGRATE_FRAG,
  THERMAL_TALUS_FRAG,
  WATER_FLUX_FRAG,
} from './ErosionShaders5079.js';
import {
  createSnowEffectPreset,
  deriveSnowEffectWeights,
  normalizeFrostParams,
  normalizeSnowEffects,
  snowmeltCycleAtStep,
} from './FrostWeathering.js';
import { RockCalvingSystem } from './RockCalving5079.js';
import {
  climateDefaultsForLandscape,
  seasonalClimateAt,
} from './SeasonalClimate.js';
import {
  createStrataColumnPreset,
  normalizeStrataColumn,
  packStrataColumnUniforms,
} from './StratigraphicColumn.js';
import { effectiveWindAzimuthAtStep, windCyclesAtStep, windShiftOffsetDeg } from './WindRegime.js';

export const PART_TEX_W = 256;
export const PART_TEX_H = 128; // 32,768 GPU particle slots
export const MAX_GPU_PARTICLES = PART_TEX_W * PART_TEX_H;
const TELEMETRY_RES = 64;

export const TERRAIN_RESOLUTION_OPTIONS = Object.freeze([256, 512, 768, 1024, 2048, 4096]);

export const SIM_PROCESS_DEFS = Object.freeze([
  { id: 'hydraulic', flag: 'simHydraulicPlaying', label: 'Rain & Runoff', short: 'Rain', layerTypes: ['sim-hydraulic'] },
  { id: 'cryo', flag: 'simCryoPlaying', label: 'Snow & Frost', short: 'Snow', layerTypes: ['sim-cryo-frost'] },
  { id: 'wind', flag: 'simWindPlaying', label: 'Wind & Saltation', short: 'Wind', layerTypes: ['sim-wind'] },
  { id: 'rockfall', flag: 'simRockfallPlaying', label: 'Talus & Rockfall', short: 'Rockfall', layerTypes: ['sim-thermal-fracture', 'rock-placement'] },
  { id: 'chemical', flag: 'simChemicalPlaying', label: 'Chemical Weathering', short: 'Chemical', layerTypes: ['sim-chemical'] },
]);

export function normalizeTerrainResolution(value, fallback = 512) {
  const n = Number(value);
  if (TERRAIN_RESOLUTION_OPTIONS.includes(n)) return n;
  return TERRAIN_RESOLUTION_OPTIONS.includes(Number(fallback)) ? Number(fallback) : 512;
}

function compileShader(gl, type, source, label) {
  const sh = gl.createShader(type);
  gl.shaderSource(sh, source);
  gl.compileShader(sh);
  if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) {
    const log = gl.getShaderInfoLog(sh);
    gl.deleteShader(sh);
    throw new Error(`[GpuErosion5079 ${label}] Shader compile error:\n${log}`);
  }
  return sh;
}

function createProgram(gl, vsSrc, fsSrc, label) {
  const vs = compileShader(gl, gl.VERTEX_SHADER, vsSrc, `${label}:VS`);
  const fs = compileShader(gl, gl.FRAGMENT_SHADER, fsSrc, `${label}:FS`);
  const prog = gl.createProgram();
  gl.attachShader(prog, vs);
  gl.attachShader(prog, fs);
  gl.linkProgram(prog);
  gl.deleteShader(vs);
  gl.deleteShader(fs);
  if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) {
    const log = gl.getProgramInfoLog(prog);
    gl.deleteProgram(prog);
    throw new Error(`[GpuErosion5079 ${label}] Program link error:\n${log}`);
  }
  return prog;
}

function createDataTexture(gl, w, h, internalFormat, format, type, data = null, linear = false) {
  const tex = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, tex);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, linear ? gl.LINEAR : gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, linear ? gl.LINEAR : gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  gl.texImage2D(gl.TEXTURE_2D, 0, internalFormat, w, h, 0, format, type, data);
  gl.bindTexture(gl.TEXTURE_2D, null);
  return tex;
}

function createFbo(gl, textures) {
  const fbo = gl.createFramebuffer();
  gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
  const drawBuffers = [];
  for (let i = 0; i < textures.length; i++) {
    const att = gl.COLOR_ATTACHMENT0 + i;
    gl.framebufferTexture2D(gl.FRAMEBUFFER, att, gl.TEXTURE_2D, textures[i], 0);
    drawBuffers.push(att);
  }
  gl.drawBuffers(drawBuffers);
  const status = gl.checkFramebufferStatus(gl.FRAMEBUFFER);
  gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  if (status !== gl.FRAMEBUFFER_COMPLETE) {
    throw new Error(`[GpuErosion5079 FBO] Incomplete WebGL2 FBO: 0x${status.toString(16)}`);
  }
  return fbo;
}

export class GpuErosionEngine5079 {
  constructor(glOrCanvas, onTelemetry = null, options = {}) {
    if (onTelemetry && typeof onTelemetry === 'object') {
      options = onTelemetry;
      onTelemetry = typeof options.onTelemetry === 'function' ? options.onTelemetry : null;
    }
    this.onTelemetry = typeof onTelemetry === 'function' ? onTelemetry : null;
    if (glOrCanvas && typeof glOrCanvas.createTexture === 'function') {
      this.gl = glOrCanvas;
      this.canvas = glOrCanvas.canvas || null;
      this._ownsGl = false;
    } else if (glOrCanvas && typeof glOrCanvas.getContext === 'function') {
      this.canvas = glOrCanvas;
      this.gl = glOrCanvas.getContext('webgl2', {
        antialias: true,
        alpha: false,
        depth: true,
        powerPreference: 'high-performance',
        preserveDrawingBuffer: true,
      });
      this._ownsGl = true;
    } else {
      throw new Error('GpuErosionEngine5079 requires a WebGL2RenderingContext or Canvas.');
    }

    const gl = this.gl;
    if (!gl) throw new Error('WebGL2 is required for GpuErosionEngine5079.');
    const extColorFloat = gl.getExtension('EXT_color_buffer_float');
    if (!extColorFloat) throw new Error('EXT_color_buffer_float is required for float32 GPGPU erosion.');
    this.hasFloatBlend = Boolean(gl.getExtension('EXT_float_blend'));
    this.hasFloatLinear = Boolean(gl.getExtension('OES_texture_float_linear'));

    const maxTexSize = gl.getParameter(gl.MAX_TEXTURE_SIZE) || 4096;
    const requestedGridSize = Math.min(maxTexSize, normalizeTerrainResolution(options.gridSize ?? 512));
    this.gridRes = requestedGridSize;

    this.params = { ...DEFAULT_EROSION_PARAMS, gridSize: requestedGridSize };
    if (options.worldSpan > 0) this.params.worldSpan = options.worldSpan;
    this.params.snowEffects = createSnowEffectPreset(DEFAULT_EROSION_PARAMS.snowEffectPreset).effects;
    this.params.strataBeds = createStrataColumnPreset(DEFAULT_EROSION_PARAMS.strataColumnPreset);
    Object.assign(this.params, getVegetationDefaultsForLandscape(this.params.landscape));

    this._strataColumnCacheKey = '';
    this._strataColumnCache = null;

    this.playing = false;
    this.seasonMode = 'seasons'; // 'seasons' | 'simultaneous'
    this.activeSeason = 'all';   // 'hydraulic' | 'cryo' | 'wind' | 'rockfall' | 'chemical' | 'all'
    this.stepCount = 0;
    this.cryoStepCount = 0;
    this.climateElapsedYears = 0;
    this.climateRunStartYears = 0;
    this.climateRunActive = false;
    this.climateRunCompleted = false;
    this._seasonalClimateSuppressed = false;
    this.hasGpuSourceFromRegion = false;
    this.sourceBaseFloorY = 0;

    this.stormTarget = [0, 0];
    this.pointerWorldXZ = [0, 0];
    this.brushDown = false;

    this.rockCalving = new RockCalvingSystem();

    this.telemetry = {
      steps: 0,
      gridRes: this.gridRes,
      particles: this.params.particleCount,
      erodedVolumeM3: 0,
      coarseSedM3: 0,
      fineSedM3: 0,
      waterVolumeM3: 0,
      boulders: 0,
      climateYear: 1,
      climateSeason: 'Seasonal climate off',
      climateDate: '',
      climateElapsedYears: 0,
      climateTargetYears: 0,
      climateRunProgress: 0,
      climateRegime: '',
      climateTemperatureC: 0,
    };

    this._initPrograms();
    this._initBuffersAndTextures();
    this._initRockSdfTexture();
  }

  _initPrograms() {
    const gl = this.gl;
    this._programs = [];
    const mk = (vs, fs, label) => {
      const p = createProgram(gl, vs, fs, label);
      this._programs.push(p);
      return p;
    };
    this.progInitTerrain = mk(FULLSCREEN_VERT, INIT_TERRAIN_FRAG, 'InitTerrain');
    this.progProceduralMod = mk(FULLSCREEN_VERT, PROCEDURAL_MODIFIER_FRAG, 'ProceduralModifier');
    this.progUploadTerrain = mk(FULLSCREEN_VERT, GPU_UPLOAD_TERRAIN_FRAG, 'UploadTerrain');
    this.progInitSnow = mk(FULLSCREEN_VERT, INIT_SNOW_FRAG, 'InitSnow');
    this.progInitParticles = mk(FULLSCREEN_VERT, INIT_PARTICLES_FRAG, 'InitParticles');
    this.progParticleStep = mk(FULLSCREEN_VERT, PARTICLE_STEP_FRAG, 'ParticleStep');
    this.progParticleScatter = mk(PARTICLE_SCATTER_VERT, PARTICLE_SCATTER_FRAG, 'ParticleScatter');
    this.progWaterFlux = mk(FULLSCREEN_VERT, WATER_FLUX_FRAG, 'WaterFlux');
    this.progTerrainIntegrate = mk(FULLSCREEN_VERT, TERRAIN_INTEGRATE_FRAG, 'TerrainIntegrate');
    this.progSnowCryo = mk(FULLSCREEN_VERT, SNOW_CRYO_FRAG, 'SnowCryo');
    this.progFrostDamage = mk(FULLSCREEN_VERT, FROST_DAMAGE_FRAG, 'FrostDamage');
    this.progRockImprint = mk(FULLSCREEN_VERT, ROCK_IMPRINT_FRAG, 'RockImprint');
    this.progRockObstacle = mk(FULLSCREEN_VERT, ROCK_OBSTACLE_FRAG, 'RockObstacle');
    this.progRockCouple = mk(FULLSCREEN_VERT, ROCK_TERRAIN_COUPLE_FRAG, 'RockTerrainCouple');
    this.progChemWeather = mk(FULLSCREEN_VERT, CHEM_WEATHER_FRAG, 'ChemWeather');
    this.progMineralAccum = mk(FULLSCREEN_VERT, MINERAL_ACCUM_FRAG, 'MineralAccum');
    this.progThermalTalus = mk(FULLSCREEN_VERT, THERMAL_TALUS_FRAG, 'ThermalTalus');
    this.progParticleRender = mk(PARTICLE_RENDER_VERT, PARTICLE_RENDER_FRAG, 'ParticleRender');
    this.progTelemetry = mk(FULLSCREEN_VERT, SIM_TELEMETRY_FRAG, 'Telemetry');
  }

  _initBuffersAndTextures() {
    const gl = this.gl;
    const R = this.gridRes;
    this._textures = [];
    this._fbos = [];

    const mkTex = (w, h, intFmt, fmt, type, data = null, linear = false) => {
      const t = createDataTexture(gl, w, h, intFmt, fmt, type, data, linear);
      this._textures.push(t);
      return t;
    };
    const mkFbo = (texList) => {
      const f = createFbo(gl, texList);
      this._fbos.push(f);
      return f;
    };

    this.emptyVao = gl.createVertexArray();

    // High-resolution (>1024) uses RGBA16F for aux maps to keep 2K/4K within browser VRAM budgets,
    // while keeping primary terrainTex at full RGBA32F precision!
    const useHalfAux = R > 1024;
    const auxInt = useHalfAux ? gl.RGBA16F : gl.RGBA32F;
    const auxType = useHalfAux ? gl.HALF_FLOAT : gl.FLOAT;

    this.terrainTex = [
      mkTex(R, R, gl.RGBA32F, gl.RGBA, gl.FLOAT),
      mkTex(R, R, gl.RGBA32F, gl.RGBA, gl.FLOAT),
    ];
    this.terrainIdx = 0;

    this.initialTerrainTex = mkTex(R, R, gl.RGBA32F, gl.RGBA, gl.FLOAT);
    this.fboInitialTerrain = mkFbo([this.initialTerrainTex]);

    this.fluxTex = [
      mkTex(R, R, auxInt, gl.RGBA, auxType),
      mkTex(R, R, auxInt, gl.RGBA, auxType),
    ];
    this.fluxIdx = 0;
    this.fboFlux = [mkFbo([this.fluxTex[0]]), mkFbo([this.fluxTex[1]])];

    this.velocityFieldTex = mkTex(R, R, auxInt, gl.RGBA, auxType);

    this.snowTex = [
      mkTex(R, R, auxInt, gl.RGBA, auxType),
      mkTex(R, R, auxInt, gl.RGBA, auxType),
    ];
    this.snowIdx = 0;
    this.fboSnowClear = [mkFbo([this.snowTex[0]]), mkFbo([this.snowTex[1]])];

    this.chemTex = [
      mkTex(R, R, auxInt, gl.RGBA, auxType),
      mkTex(R, R, auxInt, gl.RGBA, auxType),
    ];
    this.chemIdx = 0;
    this.fboChem = [mkFbo([this.chemTex[0]]), mkFbo([this.chemTex[1]])];

    this.frostTex = [
      mkTex(R, R, auxInt, gl.RGBA, auxType),
      mkTex(R, R, auxInt, gl.RGBA, auxType),
    ];
    this.frostIdx = 0;
    this.fboFrost = [mkFbo([this.frostTex[0]]), mkFbo([this.frostTex[1]])];

    this.mineralTex = [
      mkTex(R, R, auxInt, gl.RGBA, auxType),
      mkTex(R, R, auxInt, gl.RGBA, auxType),
    ];
    this.mineralIdx = 0;
    this.fboMineral = [mkFbo([this.mineralTex[0]]), mkFbo([this.mineralTex[1]])];

    this.obstacleTex = [
      mkTex(R, R, auxInt, gl.RGBA, auxType),
      mkTex(R, R, auxInt, gl.RGBA, auxType),
    ];
    this.obstacleIdx = 0;
    this.fboRockObstacle = [mkFbo([this.obstacleTex[0]]), mkFbo([this.obstacleTex[1]])];

    for (let i = 0; i < 2; i++) {
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboChem[i]);
      gl.clearColor(0, 0, 0, 0);
      gl.clear(gl.COLOR_BUFFER_BIT);
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboFrost[i]);
      gl.clearColor(0, 0.05, 0, 0);
      gl.clear(gl.COLOR_BUFFER_BIT);
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboMineral[i]);
      gl.clearColor(0, 0, 0, 0);
      gl.clear(gl.COLOR_BUFFER_BIT);
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboRockObstacle[i]);
      gl.clearColor(-1000, 0, 0, 0);
      gl.clear(gl.COLOR_BUFFER_BIT);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);

    this.fboTerrainSingle = [mkFbo([this.terrainTex[0]]), mkFbo([this.terrainTex[1]])];
    this.fboTerrainIntegrate = [
      mkFbo([this.terrainTex[0], this.velocityFieldTex]),
      mkFbo([this.terrainTex[1], this.velocityFieldTex]),
    ];

    const scatterInternal = (this.hasFloatBlend && !useHalfAux) ? gl.RGBA32F : gl.RGBA16F;
    const scatterType = (this.hasFloatBlend && !useHalfAux) ? gl.FLOAT : gl.HALF_FLOAT;
    this.deltaTex = mkTex(R, R, scatterInternal, gl.RGBA, scatterType);
    this.snowDeltaTex = mkTex(R, R, scatterInternal, gl.RGBA, scatterType);
    this.fboDelta = mkFbo([this.deltaTex, this.snowDeltaTex]);

    this.partPosAge = [
      mkTex(PART_TEX_W, PART_TEX_H, gl.RGBA32F, gl.RGBA, gl.FLOAT),
      mkTex(PART_TEX_W, PART_TEX_H, gl.RGBA32F, gl.RGBA, gl.FLOAT),
    ];
    this.partVelWater = [
      mkTex(PART_TEX_W, PART_TEX_H, gl.RGBA32F, gl.RGBA, gl.FLOAT),
      mkTex(PART_TEX_W, PART_TEX_H, gl.RGBA32F, gl.RGBA, gl.FLOAT),
    ];
    this.partSediment = [
      mkTex(PART_TEX_W, PART_TEX_H, gl.RGBA32F, gl.RGBA, gl.FLOAT),
      mkTex(PART_TEX_W, PART_TEX_H, gl.RGBA32F, gl.RGBA, gl.FLOAT),
    ];
    this.partExchange = mkTex(PART_TEX_W, PART_TEX_H, gl.RGBA32F, gl.RGBA, gl.FLOAT);
    this.partExchange2 = mkTex(PART_TEX_W, PART_TEX_H, gl.RGBA32F, gl.RGBA, gl.FLOAT);
    this.partIdx = 0;

    this.fboInitParticles = [
      mkFbo([this.partPosAge[0], this.partVelWater[0], this.partSediment[0]]),
      mkFbo([this.partPosAge[1], this.partVelWater[1], this.partSediment[1]]),
    ];
    this.fboStepParticles = [
      mkFbo([this.partPosAge[0], this.partVelWater[0], this.partSediment[0], this.partExchange, this.partExchange2]),
      mkFbo([this.partPosAge[1], this.partVelWater[1], this.partSediment[1], this.partExchange, this.partExchange2]),
    ];

    this.telemetryTex = mkTex(TELEMETRY_RES, TELEMETRY_RES, gl.RGBA32F, gl.RGBA, gl.FLOAT);
    this.fboTelemetry = mkFbo([this.telemetryTex]);
    this.telemetryBuf = new Float32Array(TELEMETRY_RES * TELEMETRY_RES * 4);
    this.initialSnap64 = new Float32Array(TELEMETRY_RES * TELEMETRY_RES * 4);
    this.snowSnap64 = new Float32Array(TELEMETRY_RES * TELEMETRY_RES * 4);
    this.frostSnap64 = new Float32Array(TELEMETRY_RES * TELEMETRY_RES * 4);
    this._imprintA = new Float32Array(24 * 4);
    this._imprintB = new Float32Array(24 * 4);
    this._coupleA = new Float32Array(24 * 4);
    this._coupleB = new Float32Array(24 * 4);
    this._obstA = new Float32Array(24 * 4);
    this._obstB = new Float32Array(24 * 4);
    this._obstBuiltStep = -999;
  }

  _initRockSdfTexture() {
    const gl = this.gl;
    const atlas = this.rockCalving.atlas;
    this.rockSdfTex = createDataTexture(
      gl,
      atlas.sdfTexWidth,
      atlas.sdfTexHeight,
      gl.RGBA32F,
      gl.RGBA,
      gl.FLOAT,
      atlas.sdfTexData
    );
    this._textures.push(this.rockSdfTex);
  }

  dispose() {
    const gl = this.gl;
    if (!gl) return;
    for (const p of this._programs || []) gl.deleteProgram(p);
    for (const t of this._textures || []) gl.deleteTexture(t);
    for (const f of this._fbos || []) gl.deleteFramebuffer(f);
    if (this.emptyVao) gl.deleteVertexArray(this.emptyVao);
    this._programs = [];
    this._textures = [];
    this._fbos = [];
    this.emptyVao = null;
  }

  _bindTex(prog, name, tex, unit) {
    const gl = this.gl;
    gl.activeTexture(gl.TEXTURE0 + unit);
    gl.bindTexture(gl.TEXTURE_2D, tex);
    const loc = gl.getUniformLocation(prog, name);
    if (loc) gl.uniform1i(loc, unit);
  }

  _themeCode() {
    const t = Number(this.params.materialTheme);
    return Number.isFinite(t) ? Math.max(0, Math.min(9, Math.round(t))) : 0;
  }

  _getHardnessUniforms() {
    const p = this.params;
    const strikeRad = ((p.strataStrike || 0) * Math.PI) / 180;
    const dipRad = ((p.strataDip || 0) * Math.PI) / 180;
    const strataStr = p.strataLayerEnabled === false ? 0.0 : (p.strataStrength ?? 0.65);
    return {
      hardnessVec: [p.rockHardness ?? 0.55, strataStr, p.strataFreq ?? 9.0, p.faultWeakness ?? 0.55],
      strataVec: [Math.sin(strikeRad), Math.cos(strikeRad), Math.tan(dipRad), Math.max(40, p.relief || 160)],
    };
  }

  _getStrataColumnUniforms() {
    const p = this.params;
    const beds = normalizeStrataColumn(p.strataBeds, p.strataColumnPreset || DEFAULT_EROSION_PARAMS.strataColumnPreset);
    const enabled = p.strataLayerEnabled !== false && p.strataColumnEnabled === true;
    const key = JSON.stringify({
      enabled,
      preset: p.strataColumnPreset,
      base: p.strataColumnBaseM,
      color: p.strataColumnColorStrength,
      beds,
    });
    if (key !== this._strataColumnCacheKey || !this._strataColumnCache) {
      this._strataColumnCacheKey = key;
      this._strataColumnCache = packStrataColumnUniforms(beds, {
        enabled,
        presetId: p.strataColumnPreset,
        baseM: p.strataColumnBaseM ?? DEFAULT_EROSION_PARAMS.strataColumnBaseM,
        colorStrength: p.strataColumnColorStrength ?? DEFAULT_EROSION_PARAMS.strataColumnColorStrength,
      });
    }
    return this._strataColumnCache;
  }

  _bindStrataColumnUniforms(program) {
    if (!program) return;
    const gl = this.gl;
    const packed = this._getStrataColumnUniforms();
    gl.uniform4fv(gl.getUniformLocation(program, 'uStrataColumnMeta'), packed.meta);
    gl.uniform4fv(gl.getUniformLocation(program, 'uStrataBedsA[0]'), packed.bedsA);
    gl.uniform4fv(gl.getUniformLocation(program, 'uStrataBedsB[0]'), packed.bedsB);
    gl.uniform4fv(gl.getUniformLocation(program, 'uStrataBedsC[0]'), packed.bedsC);
  }

  _getSeasonalClimate(elapsedYears = this.climateElapsedYears || 0) {
    const state = seasonalClimateAt(this.params, elapsedYears, this.params.seed);
    if (!state.enabled || !this._seasonalClimateSuppressed) return state;
    return {
      ...state,
      enabled: false,
      suppressedForBake: true,
      seasonName: 'Stack bake · annual neutral',
      warmth: 0,
      astronomicalWarmth: 0,
      temperatureAnomalyC: 0,
      temperatureAmplitudeScale: 1,
      precipitationMultiplier: 1,
      rainMultiplier: 1,
      snowMultiplier: 1,
      meltMultiplier: 1,
      frostMultiplier: 1,
      moistureMultiplier: 1,
      evaporationMultiplier: 1,
      windMultiplier: 1,
      lowElevationRetention: 0.34,
      stormPulse: false,
    };
  }

  getSeasonalClimateRunState(state = this._getSeasonalClimate()) {
    const targetYears = Math.max(0, Number(state.params.climateYearsToSimulate) || 0);
    const runStartYears = Math.max(0, Number(this.climateRunStartYears) || 0);
    const runElapsedYears = Math.max(0, state.elapsedYears - runStartYears);
    const complete = state.enabled && targetYears > 0 && (this.climateRunCompleted || runElapsedYears >= targetYears - 1e-9);
    return {
      enabled: state.enabled,
      elapsedYears: state.elapsedYears,
      runStartYears,
      runElapsedYears,
      targetYears,
      targetElapsedYears: targetYears > 0 ? runStartYears + targetYears : Infinity,
      remainingYears: targetYears > 0 ? Math.max(0, targetYears - runElapsedYears) : Infinity,
      progress: targetYears > 0 ? Math.max(0, Math.min(1, runElapsedYears / targetYears)) : 0,
      active: Boolean(state.enabled && this.climateRunActive && !complete),
      complete,
    };
  }

  getSeasonalClimateState() {
    const climate = this._getSeasonalClimate();
    return { climate, run: this.getSeasonalClimateRunState(climate) };
  }

  resetSeasonalClimateClock() {
    this.climateElapsedYears = 0;
    this.climateRunStartYears = 0;
    this.climateRunActive = false;
    this.climateRunCompleted = false;
    this._syncSeasonalClimateTelemetry();
    return this.getSeasonalClimateState();
  }

  beginSeasonalClimateRun() {
    const state = this._getSeasonalClimate();
    if (!state.enabled) {
      this.climateRunActive = false;
      return this.getSeasonalClimateState();
    }
    const run = this.getSeasonalClimateRunState(state);
    if (!this.climateRunActive || run.complete) {
      this.climateRunStartYears = state.elapsedYears;
      this.climateRunCompleted = false;
    }
    this.climateRunActive = true;
    this._syncSeasonalClimateTelemetry(state);
    return this.getSeasonalClimateState();
  }

  _advanceSeasonalClimateClock() {
    const before = this._getSeasonalClimate();
    if (!before.enabled) return { climate: before, completedNow: false };
    if (!this.climateRunActive) {
      const run = this.getSeasonalClimateRunState(before);
      if (run.complete) return { climate: before, completedNow: false };
      this.climateRunActive = true;
    }
    const stepsPerYear = Math.max(1, before.params.climateStepsPerYear || 240);
    this.climateElapsedYears = Math.max(0, (this.climateElapsedYears || 0) + 1 / stepsPerYear);
    const climate = this._getSeasonalClimate();
    const run = this.getSeasonalClimateRunState(climate);
    const completedNow = Boolean(run.complete && !this.climateRunCompleted);
    if (run.complete) {
      this.climateRunCompleted = true;
      this.climateRunActive = false;
    }
    return { climate, run, completedNow };
  }

  _syncSeasonalClimateTelemetry(state = this._getSeasonalClimate()) {
    if (!this.telemetry) return state;
    const run = this.getSeasonalClimateRunState(state);
    this.telemetry.climateYear = state.year;
    this.telemetry.climateSeason = state.seasonName;
    this.telemetry.climateDate = `${state.monthName} ${state.dayOfMonth}`;
    this.telemetry.climateElapsedYears = state.elapsedYears;
    this.telemetry.climateRunElapsedYears = run.runElapsedYears;
    this.telemetry.climateTargetYears = run.targetYears;
    this.telemetry.climateRunProgress = run.progress;
    this.telemetry.climateRunComplete = run.complete;
    this.telemetry.climateRegime = state.regime.label;
    this.telemetry.climateLatitudeDeg = state.params.climateLatitudeDeg;
    this.telemetry.climateTemperatureC = state.temperatureC;
    return state;
  }

  setSimulationSeason(seasonId = 'all', mode = this.seasonMode) {
    this.seasonMode = mode === 'simultaneous' ? 'simultaneous' : 'seasons';
    this.activeSeason = seasonId;
    const p = this.params;
    if (seasonId === 'all' || this.seasonMode === 'simultaneous') {
      p.simHydraulicPlaying = true;
      p.simCryoPlaying = true;
      p.simWindPlaying = true;
      p.simRockfallPlaying = true;
      p.simChemicalPlaying = true;
    } else {
      p.simHydraulicPlaying = seasonId === 'hydraulic';
      p.simCryoPlaying = seasonId === 'cryo';
      p.simWindPlaying = seasonId === 'wind';
      p.simRockfallPlaying = seasonId === 'rockfall';
      p.simChemicalPlaying = seasonId === 'chemical';
    }
  }

  _getFrostUniforms() {
    const p = this.params;
    const frost = normalizeFrostParams(p);
    const derived = deriveSnowEffectWeights(normalizeSnowEffects(p.snowEffects, p.snowEffectPreset));
    const w = derived.weights;
    const ep = derived.params;
    const cryoPlaying = p.simCryoPlaying !== false;
    const seasonalClimate = this._getSeasonalClimate();
    const meltCycle = snowmeltCycleAtStep(derived, this.cryoStepCount || 0, seasonalClimate);
    const seasonalFrostYears = seasonalClimate.enabled
      ? Math.max(0, Math.min(12, frost.frostYearsPerStep * (0.30 + 0.70 * seasonalClimate.frostMultiplier)))
      : frost.frostYearsPerStep;
    const seasonalFrostMoisture = seasonalClimate.enabled
      ? Math.max(0, Math.min(1, frost.frostMoisture * seasonalClimate.moistureMultiplier))
      : frost.frostMoisture;
    const seasonalFrostMean = seasonalClimate.enabled
      ? frost.frostMeanTempC + seasonalClimate.temperatureAnomalyC
      : frost.frostMeanTempC;
    const seasonalFrostAmplitude = seasonalClimate.enabled
      ? frost.frostSeasonalAmplitudeC * seasonalClimate.temperatureAmplitudeScale
      : frost.frostSeasonalAmplitudeC;
    const active = cryoPlaying && derived.anyDamage;
    const sunAz = ((Number(p.sunAzimuth) || 0) * Math.PI) / 180;
    const sunEl = ((Number(p.sunElevation) || 28) * Math.PI) / 180;
    const sunHoriz = Math.max(0.12, Math.cos(sunEl));
    return {
      frost,
      derived,
      seasonalClimate,
      meltCycle,
      meltCycleVec: meltCycle.vec,
      active,
      anyWeathering: cryoPlaying && derived.anyWeathering,
      anyTransport: cryoPlaying && derived.anyTransport,
      domain: [this.gridRes, p.worldSpan / this.gridRes, p.worldSpan, this.stepCount || 0],
      climateA: [seasonalFrostMean, seasonalFrostAmplitude, seasonalFrostYears, frost.frostCrackDepthM],
      climateB: [frost.frostThermalDiffusivity, seasonalFrostMoisture, frost.frostSaturationPeak, frost.frostSnowInsulationM],
      effectsA: [w.segregation, w.volumetric, w.nivation, w.legacy],
      effectsB: [w.frostCreep, w.avalanche, w.glacierPlucking, active ? 1 : 0],
      release: [frost.frostDamageThreshold, frost.frostVisibleCrackMm, frost.frostPitDepthM, frost.frostPitScaleCells],
      effectParamsA: [ep.windowLowC, ep.windowHighC, ep.gradientSensitivity, ep.cycleSensitivity],
      effectParamsB: [ep.saturationFloor, ep.diurnalAmplitudeC, ep.optimalSnowDepthM, ep.snowDepthWidthM],
      effectParamsC: [frost.frostInitialDamage, 0, frost.frostDebrisRetention, ep.depthScale],
      sun: [Math.cos(sunAz) * sunHoriz, Math.sin(sunAz) * sunHoriz, Math.max(0, Math.sin(sunEl)), 0],
      integrateA: [cryoPlaying ? w.legacy : 0, cryoPlaying ? w.avalanche : 0, cryoPlaying ? w.glacierPlucking : 0, active ? 1 : 0],
      integrateB: [frost.frostDebrisRetention, ep.avalancheSlope, ep.avalancheScour, ep.legacyRetention],
      integrateC: [ep.glacierPlucking, ep.glacierAbrasion, ep.jointSensitivity, ep.legacyMarginRate],
      integrateD: [cryoPlaying ? w.snowmelt : 0, ep.runoffErosion, ep.sedimentCapacity, ep.infiltration],
      talusA: [p.simRockfallPlaying === false ? 0 : 1, cryoPlaying ? w.frostCreep : 0, cryoPlaying ? w.avalanche : 0, cryoPlaying ? w.glacierPlucking : 0],
      talusB: [ep.creepRate, ep.creepMinSlope, ep.coarseMobility, ep.avalancheEntrainment],
      talusC: [seasonalFrostYears, ep.avalancheSlope, ep.meltwashExport, cryoPlaying && derived.anyTransport ? 1 : 0],
      talusD: [cryoPlaying ? w.snowmelt : 0, ep.sedimentCapacity, ep.runoffErosion, meltCycle.meltMultiplier],
    };
  }

  _getSpeciesVisUniform() {
    const p = this.params;
    const seasonalClimate = this._getSeasonalClimate();
    const snowDerived = deriveSnowEffectWeights(normalizeSnowEffects(p.snowEffects, p.snowEffectPreset));
    const meltCycle = snowmeltCycleAtStep(snowDerived, this.cryoStepCount || 0, seasonalClimate);
    const rainWeather = !seasonalClimate.enabled
      || (Number(p.rainIntensity) || 0) * seasonalClimate.rainMultiplier >= 0.12;
    const snowRate = Math.max(0, Math.min(1, Number(p.snowfallRate) || 0));
    const snowWeather = seasonalClimate.enabled
      ? snowRate * meltCycle.snowfallMultiplier >= 0.05
      : snowRate * meltCycle.snowfallMultiplier > 0.001;
    return [
      p.showRain === false || p.simHydraulicPlaying === false || !rainWeather ? 0.0 : 1.0,
      p.showSnow === false || p.simCryoPlaying === false || !snowWeather ? 0.0 : 1.0,
      p.simWindPlaying === false ? 0.0 : 1.0,
      p.simRockfallPlaying === false ? 0.0 : 1.0,
    ];
  }

  _getClimateUniforms() {
    const p = this.params;
    const clamp01 = (v) => Math.max(0, Math.min(1, Number(v) || 0));
    const snowPossible = clamp01(p.snowfallRate) * (1.0 - 0.65 * clamp01((p.snowline - 0.25) / 0.85));

    let rain = 1, snow = 0, wind = 0, rock = 0;
    if (p.emitterMode === 'glacial-blizzard') {
      rain = 0.20 + 0.25 * (1.0 - snowPossible);
      snow = 0.95 + 0.45 * snowPossible;
      wind = 0.22 + 0.30 * clamp01(p.windSpeed);
      rock = 0.05 + 0.14 * clamp01(p.rockfallRate);
    } else if (p.emitterMode === 'aeolian-wind') {
      rain = (p.dryAeolianMode || 0) > 0.35 ? 0.0 : 0.05;
      snow = 0.05 * snowPossible;
      wind = 1.05 + 0.45 * clamp01(p.windSpeed);
      rock = (p.rockfallRate || 0) > 0.28 ? (0.06 + 0.20 * clamp01(p.rockfallRate)) : 0.0;
    } else if (p.emitterMode === 'rockfall-avalanche') {
      rain = (p.dryAeolianMode || 0) > 0.5 ? 0.0 : 0.05;
      snow = 0.03 * snowPossible;
      wind = p.windSpeed > 0.02 ? 0.10 : 0.0;
      rock = 1.00 + 0.65 * clamp01(p.rockfallRate);
    } else if (p.emitterMode === 'storm-cell') {
      rain = 0.90;
      snow = 0.12 * snowPossible;
      wind = 0.14;
      rock = 0.03;
    } else if (p.emitterMode === 'sky-rain') {
      rain = 1.0;
      snow = 0.0;
      wind = 0.0;
      rock = 0.0;
    } else {
      rain = 0.58;
      snow = 0.60 * snowPossible;
      wind = 0.22 + 0.34 * clamp01(p.windSpeed);
      rock = 0.14 + 0.30 * clamp01(p.rockfallRate);
    }

    if (p.simWindPlaying !== false && (p.windSpeed ?? 0) > 0.03) {
      wind = Math.max(wind, 0.18 + 0.55 * clamp01(p.windSpeed) * (0.45 + 0.55 * clamp01(p.windSandSupply ?? DEFAULT_EROSION_PARAMS.windSandSupply)));
    }
    if (p.simCryoPlaying !== false && clamp01(p.snowfallRate) > 0.001) {
      const snowFloor = p.simHydraulicPlaying === false
        ? 0.85
        : 0.48 + 0.44 * clamp01(p.snowfallRate);
      snow = Math.max(snow, snowFloor);
    }

    if (p.simHydraulicPlaying === false) rain = 0.0;
    if (p.simCryoPlaying === false) snow = 0.0;
    if (p.simWindPlaying === false) wind = 0.0;
    if (p.simRockfallPlaying === false) rock = 0.0;
    if (clamp01(p.snowfallRate) <= 0.001) snow = 0.0;

    const seasonalClimate = this._getSeasonalClimate();
    const snowDerived = deriveSnowEffectWeights(normalizeSnowEffects(p.snowEffects, p.snowEffectPreset));
    const meltCycle = snowmeltCycleAtStep(snowDerived, this.cryoStepCount || 0, seasonalClimate);
    if (p.simCryoPlaying !== false) snow *= meltCycle.snowfallMultiplier;
    if (seasonalClimate.enabled) {
      if (p.simHydraulicPlaying !== false) rain *= seasonalClimate.rainMultiplier;
      if (p.simWindPlaying !== false) wind *= 0.35 + 0.65 * seasonalClimate.windMultiplier;
      if ((Number(p.rainIntensity) || 0) * seasonalClimate.rainMultiplier < 0.12) rain = 0.0;
      if (clamp01(p.snowfallRate) * meltCycle.snowfallMultiplier < 0.05) snow = 0.0;
    }

    const rawSum = rain + snow + wind + rock;
    const sum = Math.max(1e-4, rawSum);
    const windCycles = windCyclesAtStep(p, this.stepCount || 0);
    const effectiveWindAzimuth = effectiveWindAzimuthAtStep(p, this.stepCount || 0);
    const azRad = (effectiveWindAzimuth * Math.PI) / 180;
    const activeWind = p.simWindPlaying === false
      ? 0.0
      : clamp01(clamp01(p.windSpeed) * (seasonalClimate.enabled ? 0.45 + 0.55 * seasonalClimate.windMultiplier : 1));
    const windMag = 0.35 + 0.65 * activeWind;
    let activeSnow = p.simCryoPlaying === false ? 0.0 : clamp01(clamp01(p.snowfallRate) * meltCycle.snowfallMultiplier);
    if (seasonalClimate.enabled && activeSnow < 0.004) activeSnow = 0.0;
    const effectiveRainIntensity = p.simHydraulicPlaying === false
      ? 0.0
      : Math.max(0, Math.min(4, (Number(p.rainIntensity) || 0) * (seasonalClimate.enabled ? seasonalClimate.rainMultiplier : 1)));
    const effectiveEvaporation = (p.simHydraulicPlaying === false && p.simCryoPlaying === false)
      ? 0.0
      : Math.max(0, Math.min(1, (Number(p.evaporation) || 0) * (seasonalClimate.enabled ? seasonalClimate.evaporationMultiplier : 1)));

    return {
      anySimActive: rawSum > 1e-4 || p.simHydraulicPlaying !== false || p.simCryoPlaying !== false || p.simWindPlaying !== false || p.simRockfallPlaying !== false || p.simChemicalPlaying !== false,
      anyParticleSpecies: rawSum > 1e-4,
      speciesVec: rawSum > 1e-4 ? [rain / sum, snow / sum, wind / sum, rock / sum] : [0, 0, 0, 0],
      snowVec: [p.snowline, activeSnow, p.simCryoPlaying === false ? 0.0 : clamp01(p.glacierStrength), 0.35 + 0.9 * activeSnow],
      seasonalClimate,
      effectiveRainIntensity,
      effectiveEvaporation,
      effectiveWindSpeed: activeWind,
      meltCycle,
      meltCycleVec: meltCycle.vec,
      windVec: [Math.cos(azRad) * windMag, Math.sin(azRad) * windMag, p.simWindPlaying === false ? 0.0 : (0.25 + 0.95 * activeWind), 0.35 + 0.65 * activeWind],
      windAzimuthDeg: effectiveWindAzimuth,
      windShiftOffsetDeg: windShiftOffsetDeg(p, windCycles),
      windCycles,
      materialTheme: this._themeCode(),
    };
  }

  _getWindErosionUniforms() {
    const p = this.params;
    const clamp = (v, lo, hi, fb) => {
      const n = Number(v ?? fb);
      return Number.isFinite(n) ? Math.max(lo, Math.min(hi, n)) : fb;
    };
    const active = p.simWindPlaying === false ? 0.0 : 1.0;
    const gustiness = clamp(p.windGustiness, 0, 1, DEFAULT_EROSION_PARAMS.windGustiness);
    const gustPhase = 1.0 + gustiness * 0.38 * Math.sin((this.stepCount || 0) * 0.17 + (p.seed || 0) * 0.001);
    const seasonalClimate = this._getSeasonalClimate();
    const seasonalWind = seasonalClimate.enabled
      ? Math.max(0.12, Math.min(1.65, 0.45 + 0.55 * seasonalClimate.windMultiplier))
      : 1;
    const abrasion = active
      * clamp(p.windErosionRate, 0, 1.5, DEFAULT_EROSION_PARAMS.windErosionRate)
      * clamp(p.windAbrasion, 0, 1.5, DEFAULT_EROSION_PARAMS.windAbrasion)
      * gustPhase
      * seasonalWind;
    return {
      a: [
        Math.max(0, Math.min(2.4, abrasion)),
        clamp(p.windDeposition, 0, 1.5, DEFAULT_EROSION_PARAMS.windDeposition),
        clamp(p.windTurbulence, 0, 1, DEFAULT_EROSION_PARAMS.windTurbulence),
        clamp(p.windCurtainHeight, 0.03, 1, DEFAULT_EROSION_PARAMS.windCurtainHeight),
      ],
      b: [
        clamp(p.windSandSupply, 0, 1.2, DEFAULT_EROSION_PARAMS.windSandSupply),
        clamp(p.windFluting, 0, 1, DEFAULT_EROSION_PARAMS.windFluting),
        clamp(p.windStreamlining, 0, 1, DEFAULT_EROSION_PARAMS.windStreamlining),
        clamp(p.windDeflation, 0, 1.5, DEFAULT_EROSION_PARAMS.windDeflation),
      ],
    };
  }

  _chemRates() {
    const p = this.params;
    const rate = (value, fallback) => {
      const n = Number(value ?? fallback);
      return Number.isFinite(n) ? Math.max(0, n) : 0;
    };
    const master = this._themeCode() === 7 ? 0 : rate(p.chemRate, DEFAULT_EROSION_PARAMS.chemRate);
    const seasonalClimate = this._getSeasonalClimate();
    const wetScale = seasonalClimate.enabled
      ? Math.max(0.12, Math.min(1.8, 0.35 + 0.65 * seasonalClimate.moistureMultiplier))
      : 1;
    const dryScale = seasonalClimate.enabled
      ? Math.max(0.18, Math.min(2.2, 0.45 + 0.55 * seasonalClimate.evaporationMultiplier))
      : 1;
    return {
      master,
      rust: master * rate(p.chemRust, DEFAULT_EROSION_PARAMS.chemRust) * wetScale,
      hydrolysis: master * rate(p.chemHydrolysis, DEFAULT_EROSION_PARAMS.chemHydrolysis) * wetScale,
      dissolution: master * rate(p.chemDissolution, DEFAULT_EROSION_PARAMS.chemDissolution) * wetScale,
      salt: master * rate(p.chemSalt, DEFAULT_EROSION_PARAMS.chemSalt) * dryScale,
      varnish: master * rate(p.chemVarnish, DEFAULT_EROSION_PARAMS.chemVarnish) * dryScale,
      copper: master * rate(p.chemCopper, DEFAULT_EROSION_PARAMS.chemCopper) * wetScale,
    };
  }

  applyLandscapePreset(landscapeId) {
    const preset = EROSION_LANDSCAPES[landscapeId] || EROSION_LANDSCAPES['icelandic-highlands'];
    const keep = {
      seed: this.params.seed,
      particleCount: this.params.particleCount,
      substepsPerFrame: this.params.substepsPerFrame,
      showParticles: this.params.showParticles,
      showWater: preset.defaults.showWater !== undefined ? preset.defaults.showWater : true,
      showOutcrops: this.params.showOutcrops,
      simHydraulicPlaying: this.params.simHydraulicPlaying,
      simCryoPlaying: this.params.simCryoPlaying,
      simWindPlaying: this.params.simWindPlaying,
      simRockfallPlaying: this.params.simRockfallPlaying,
      simChemicalPlaying: this.params.simChemicalPlaying,
    };
    const vegDefaults = getVegetationDefaultsForLandscape(preset.id);
    Object.assign(this.params, DEFAULT_EROSION_PARAMS, vegDefaults, preset.defaults, keep);
    Object.assign(this.params, climateDefaultsForLandscape(preset.id));
    this.params.snowEffects = createSnowEffectPreset(DEFAULT_EROSION_PARAMS.snowEffectPreset).effects;
    this.params.strataBeds = createStrataColumnPreset(DEFAULT_EROSION_PARAMS.strataColumnPreset);
    this.params.materialTheme = preset.defaults.materialTheme ?? preset.materialTheme ?? 0;
    this.params.fabricMode = preset.defaults.fabricMode ?? preset.fabricMode ?? 0;
    this.params.landscape = preset.id;
    this.hasGpuSourceFromRegion = false;
    this.resetSimulation();
  }

  /**
   * Initializes the GPU simulation directly from a `TerrainRegion`'s Thin-Slab SDF heightfield
   * (`Region.runtime`), preserving the user's authored 2D mask, landforms, splines, and sculpt!
   */
  uploadFromRegionRuntime(region, options = {}) {
    if (!region?.runtime?.heights) return false;
    const gl = this.gl;
    const R = this.gridRes;
    const Rt = region.runtime;
    const Nx = Rt.nx, Nz = Rt.nz;
    const p = this.params;
    p.worldSpan = region.bounds.width || region.bounds.sizeX || p.worldSpan;

    // Normalize relative to baseFloorY / slabBottom so bedrock >= 0 inside the GPU solver
    const baseY = Number.isFinite(Rt.baseFloorY)
      ? Rt.baseFloorY
      : (Number.isFinite(Rt.slabBottom) ? Rt.slabBottom : (region.baseFloorY ?? -18));
    this.sourceBaseFloorY = baseY;
    let maxH = 20.0;
    const srcRgba = new Float32Array(Nx * Nz * 4);
    for (let i = 0; i < Nx * Nz; i++) {
      const hTotal = Math.max(0, Rt.heights[i] - baseY);
      const sed = Rt.sediment ? Math.max(0, Rt.sediment[i]) : 0;
      const bed = Rt.bedrock ? Math.max(0, Rt.bedrock[i] - baseY) : Math.max(0, hTotal - sed);
      const wat = Rt.water ? Math.max(0, Rt.water[i]) : (Rt.waterChannel ? Math.max(0, Rt.waterChannel[i] - 0.22) * 1.4 : 0);
      const mask = Rt.mask ? Rt.mask[i] : 1.0;
      const coarse = sed * 0.55 * mask;
      const fine = sed * 0.45 * mask;
      srcRgba[i * 4] = Math.max(0, bed * mask);
      srcRgba[i * 4 + 1] = coarse;
      srcRgba[i * 4 + 2] = fine;
      srcRgba[i * 4 + 3] = wat * mask;
      if (srcRgba[i * 4] + sed > maxH) maxH = srcRgba[i * 4] + sed;
    }
    p.relief = Math.max(40, maxH);

    const srcTex = createDataTexture(gl, Nx, Nz, gl.RGBA32F, gl.RGBA, gl.FLOAT, srcRgba, false);
    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.BLEND);
    gl.bindVertexArray(this.emptyVao);
    gl.viewport(0, 0, R, R);

    gl.useProgram(this.progUploadTerrain);
    this._bindTex(this.progUploadTerrain, 'uSourceTex', srcTex, 0);
    gl.uniform4f(gl.getUniformLocation(this.progUploadTerrain, 'uSourceParams'), Nx, Nz, R, 0.0);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboTerrainSingle[0]);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    this.terrainIdx = 0;

    gl.deleteTexture(srcTex);

    // Copy into initialTerrainTex for telemetry / cut-fill / reset reference
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, this.fboTerrainSingle[0]);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, this.fboInitialTerrain);
    gl.blitFramebuffer(0, 0, R, R, 0, 0, R, R, gl.COLOR_BUFFER_BIT, gl.NEAREST);
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, null);

    this.hasGpuSourceFromRegion = true;
    this._postResetInit(options.keepPlaying === true);
    return true;
  }

  resetSimulation() {
    const gl = this.gl;
    const R = this.gridRes;
    const p = this.params;
    this.resetSeasonalClimateClock();
    const preset = EROSION_LANDSCAPES[p.landscape] || EROSION_LANDSCAPES['icelandic-highlands'];

    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.BLEND);
    gl.bindVertexArray(this.emptyVao);

    gl.useProgram(this.progInitTerrain);
    gl.uniform4f(
      gl.getUniformLocation(this.progInitTerrain, 'uInitParams'),
      p.relief,
      p.roughness,
      preset.terrainType,
      p.seed
    );
    gl.uniform1f(gl.getUniformLocation(this.progInitTerrain, 'uWorldSpan'), p.worldSpan);
    gl.viewport(0, 0, R, R);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboTerrainSingle[0]);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    this.terrainIdx = 0;
    this.sourceBaseFloorY = 0;

    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, this.fboTerrainSingle[0]);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, this.fboInitialTerrain);
    gl.blitFramebuffer(0, 0, R, R, 0, 0, R, R, gl.COLOR_BUFFER_BIT, gl.NEAREST);
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, null);

    this._postResetInit(false);
  }

  _postResetInit(keepPlaying = false) {
    const gl = this.gl;
    const R = this.gridRes;
    const p = this.params;
    const { strataVec } = this._getHardnessUniforms();
    const cellSize = p.worldSpan / R;

    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.BLEND);
    gl.bindVertexArray(this.emptyVao);

    for (let i = 0; i < 2; i++) {
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboFlux[i]);
      gl.clearColor(0, 0, 0, 0);
      gl.clear(gl.COLOR_BUFFER_BIT);
    }
    this.fluxIdx = 0;

    gl.viewport(0, 0, R, R);
    gl.useProgram(this.progInitSnow);
    this._bindTex(this.progInitSnow, 'uTerrainTex', this.terrainTex[this.terrainIdx], 0);
    gl.uniform4f(gl.getUniformLocation(this.progInitSnow, 'uCryoParams'), R, cellSize, 0.085, p.worldSpan);
    gl.uniform4fv(gl.getUniformLocation(this.progInitSnow, 'uClimate'), [p.snowline, Math.max(0, Math.min(1, p.snowfallRate || 0)), Math.max(0, Math.min(1, p.glacierStrength || 0)), 0.8]);
    gl.uniform4fv(gl.getUniformLocation(this.progInitSnow, 'uStrataOrient'), strataVec);
    gl.uniform1f(gl.getUniformLocation(this.progInitSnow, 'uSeed'), p.seed);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboSnowClear[0]);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboSnowClear[1]);
    gl.clearColor(0, 0, 0, 0);
    gl.clear(gl.COLOR_BUFFER_BIT);
    this.snowIdx = 0;

    this.seedDefaultMineralField();
    this.seedChemicalWeathering();
    this.seedFrostWeathering();

    const emitter = EMITTER_MODES[p.emitterMode] || EMITTER_MODES['sky-rain'];
    gl.viewport(0, 0, PART_TEX_W, PART_TEX_H);
    gl.useProgram(this.progInitParticles);
    gl.uniform4f(
      gl.getUniformLocation(this.progInitParticles, 'uSpawnBox'),
      p.worldSpan,
      p.cloudHeight,
      p.seed,
      emitter.code
    );
    gl.uniform4fv(gl.getUniformLocation(this.progInitParticles, 'uSpeciesMix'), this._getClimateUniforms().speciesVec);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboInitParticles[0]);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    this.partIdx = 0;

    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboTelemetry);
    gl.viewport(0, 0, TELEMETRY_RES, TELEMETRY_RES);
    gl.useProgram(this.progTelemetry);
    this._bindTex(this.progTelemetry, 'uTerrainTex', this.terrainTex[this.terrainIdx], 0);
    gl.uniform1f(gl.getUniformLocation(this.progTelemetry, 'uGridRes'), R);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.readPixels(0, 0, TELEMETRY_RES, TELEMETRY_RES, gl.RGBA, gl.FLOAT, this.initialSnap64);
    this._readSnowSnapshot64();
    this._readFrostSnapshot64();

    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.bindVertexArray(null);

    this.rockCalving.updateTerrainSnapshot(this.initialSnap64, TELEMETRY_RES, p.worldSpan, this.snowSnap64, this.frostSnap64);
    this.rockCalving.seedForLandscape(p);

    let initWaterSum = 0;
    for (let i = 0; i < this.initialSnap64.length; i += 4) initWaterSum += this.initialSnap64[i + 3];
    const cellAreaSample = (p.worldSpan * p.worldSpan) / (TELEMETRY_RES * TELEMETRY_RES);

    this.stepCount = 0;
    this.cryoStepCount = 0;
    if (!keepPlaying) this.playing = false;
    this._obstBuiltStep = -999;
    this.telemetry.steps = 0;
    this.telemetry.gridRes = R;
    this.telemetry.erodedVolumeM3 = 0;
    this.telemetry.coarseSedM3 = 0;
    this.telemetry.fineSedM3 = 0;
    this.telemetry.waterVolumeM3 = Math.round(initWaterSum * cellAreaSample);
    this.telemetry.boulders = this.rockCalving.rocks.length;
    this.telemetry.particles = p.particleCount;
    this._syncSeasonalClimateTelemetry();
    if (this.onTelemetry) this.onTelemetry(this.telemetry);
  }

  _clearMineralField() {
    const gl = this.gl;
    gl.viewport(0, 0, this.gridRes, this.gridRes);
    for (let i = 0; i < 2; i++) {
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboMineral[i]);
      gl.clearColor(0, 0, 0, 0);
      gl.clear(gl.COLOR_BUFFER_BIT);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    this.mineralIdx = 0;
    this.params.mineralFieldActive = 0.0;
  }

  _accumulateMineralStrata(comp = {}, band = {}, hardnessVec = null, strataVec = null, seed = null) {
    const gl = this.gl;
    const R = this.gridRes;
    const p = this.params;
    const hu = this._getHardnessUniforms();
    const hv = hardnessVec || hu.hardnessVec;
    const sv = strataVec || hu.strataVec;
    const clamp01 = (v, fb) => {
      const n = Number(v ?? fb);
      return Number.isFinite(n) ? Math.max(0, Math.min(1, n)) : 0;
    };
    const next = 1 - this.mineralIdx;
    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.BLEND);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboMineral[next]);
    gl.viewport(0, 0, R, R);
    gl.useProgram(this.progMineralAccum);
    gl.bindVertexArray(this.emptyVao);
    this._bindTex(this.progMineralAccum, 'uTerrainTex', this.terrainTex[this.terrainIdx], 0);
    this._bindTex(this.progMineralAccum, 'uMineralTex', this.mineralTex[this.mineralIdx], 1);
    gl.uniform4f(
      gl.getUniformLocation(this.progMineralAccum, 'uMineralComp'),
      clamp01(comp.iron, p.mineralIron ?? DEFAULT_EROSION_PARAMS.mineralIron),
      clamp01(comp.copper, p.mineralCopper ?? DEFAULT_EROSION_PARAMS.mineralCopper),
      clamp01(comp.carbonate, p.mineralCarbonate ?? DEFAULT_EROSION_PARAMS.mineralCarbonate),
      clamp01(comp.salt, p.mineralSalt ?? DEFAULT_EROSION_PARAMS.mineralSalt)
    );
    gl.uniform4f(
      gl.getUniformLocation(this.progMineralAccum, 'uMineralBand'),
      clamp01(band.horizon, p.mineralHorizon ?? DEFAULT_EROSION_PARAMS.mineralHorizon),
      Math.max(0.03, Number(band.horizonWidth ?? p.mineralHorizonWidth ?? DEFAULT_EROSION_PARAMS.mineralHorizonWidth) || 0.55),
      clamp01(band.bandStrength, p.mineralBandStrength ?? DEFAULT_EROSION_PARAMS.mineralBandStrength),
      clamp01(band.opacity, 1.0)
    );
    gl.uniform4fv(gl.getUniformLocation(this.progMineralAccum, 'uHardnessParams'), hv);
    gl.uniform4fv(gl.getUniformLocation(this.progMineralAccum, 'uStrataOrient'), sv);
    this._bindStrataColumnUniforms(this.progMineralAccum);
    gl.uniform4f(gl.getUniformLocation(this.progMineralAccum, 'uMineralDomain'), R, p.worldSpan, seed ?? p.seed, 0);
    gl.uniform1f(gl.getUniformLocation(this.progMineralAccum, 'uSeed'), seed ?? p.seed);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    this.mineralIdx = next;
    this.params.mineralFieldActive = 1.0;
  }

  seedDefaultMineralField() {
    this._clearMineralField();
    if (this._themeCode() === 7) return;
    this._accumulateMineralStrata({}, {}, null, null, this.params.seed);
  }

  _clearChemicalWeathering() {
    const gl = this.gl;
    gl.viewport(0, 0, this.gridRes, this.gridRes);
    for (let i = 0; i < 2; i++) {
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboChem[i]);
      gl.clearColor(0, 0, 0, 0);
      gl.clear(gl.COLOR_BUFFER_BIT);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    this.chemIdx = 0;
  }

  _runChemPass(dtChem, flowScale = 1.0) {
    const rates = this._chemRates();
    if (rates.master <= 0.0001) return;
    const gl = this.gl;
    const R = this.gridRes;
    const p = this.params;
    const cellSize = p.worldSpan / R;
    const { hardnessVec, strataVec } = this._getHardnessUniforms();
    const climate = this._getClimateUniforms();
    const rainWet = p.simHydraulicPlaying === false
      ? 0.0
      : Math.max(0, Math.min(1.5, p.rainIntensity ?? DEFAULT_EROSION_PARAMS.rainIntensity));
    const nextChem = 1 - this.chemIdx;

    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.BLEND);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboChem[nextChem]);
    gl.viewport(0, 0, R, R);
    gl.useProgram(this.progChemWeather);
    gl.bindVertexArray(this.emptyVao);

    this._bindTex(this.progChemWeather, 'uTerrainTex', this.terrainTex[this.terrainIdx], 0);
    this._bindTex(this.progChemWeather, 'uChemTex', this.chemTex[this.chemIdx], 1);
    this._bindTex(this.progChemWeather, 'uSnowTex', this.snowTex[this.snowIdx], 2);
    this._bindTex(this.progChemWeather, 'uVelocityFieldTex', this.velocityFieldTex, 3);
    this._bindTex(this.progChemWeather, 'uMineralTex', this.mineralTex[this.mineralIdx], 4);

    gl.uniform4f(gl.getUniformLocation(this.progChemWeather, 'uChemDomain'), R, cellSize, dtChem, p.worldSpan);
    gl.uniform4f(gl.getUniformLocation(this.progChemWeather, 'uChemRates'), rates.rust, rates.hydrolysis, rates.salt, rates.varnish);
    gl.uniform4f(gl.getUniformLocation(this.progChemWeather, 'uChemEnv'), rates.copper, rainWet, p.evaporation ?? DEFAULT_EROSION_PARAMS.evaporation, p.dryAeolianMode ?? 0.0);
    gl.uniform4fv(gl.getUniformLocation(this.progChemWeather, 'uHardnessParams'), hardnessVec);
    gl.uniform4fv(gl.getUniformLocation(this.progChemWeather, 'uStrataOrient'), strataVec);
    this._bindStrataColumnUniforms(this.progChemWeather);
    gl.uniform4fv(gl.getUniformLocation(this.progChemWeather, 'uClimate'), climate.snowVec);
    gl.uniform1f(gl.getUniformLocation(this.progChemWeather, 'uSeed'), p.seed);
    gl.uniform1f(gl.getUniformLocation(this.progChemWeather, 'uChemFlowScale'), flowScale);
    gl.uniform1f(gl.getUniformLocation(this.progChemWeather, 'uMineralFieldActive'), p.mineralFieldActive ?? 0.0);

    gl.drawArrays(gl.TRIANGLES, 0, 3);
    this.chemIdx = nextChem;
  }

  seedChemicalWeathering() {
    this._clearChemicalWeathering();
    if (this.params.simChemicalPlaying === false) return;
    for (let i = 0; i < 3; i++) this._runChemPass(100.0, 0.0);
  }

  _clearFrostWeathering() {
    const gl = this.gl;
    gl.viewport(0, 0, this.gridRes, this.gridRes);
    for (let i = 0; i < 2; i++) {
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboFrost[i]);
      gl.clearColor(0, 0.05, 0, 0);
      gl.clear(gl.COLOR_BUFFER_BIT);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    this.frostIdx = 0;
  }

  _runFrostPass(initialise = false) {
    const frostU = this._getFrostUniforms();
    if (!initialise && !frostU.active) return false;
    const gl = this.gl;
    const R = this.gridRes;
    const p = this.params;
    const { hardnessVec, strataVec } = this._getHardnessUniforms();
    const climate = this._getClimateUniforms();
    const next = 1 - this.frostIdx;
    const prev = this.frostIdx;

    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.BLEND);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboFrost[next]);
    gl.viewport(0, 0, R, R);
    gl.useProgram(this.progFrostDamage);
    gl.bindVertexArray(this.emptyVao);
    this._bindTex(this.progFrostDamage, 'uTerrainTex', this.terrainTex[this.terrainIdx], 0);
    this._bindTex(this.progFrostDamage, 'uSnowTex', this.snowTex[this.snowIdx], 1);
    this._bindTex(this.progFrostDamage, 'uFrostTex', this.frostTex[prev], 2);
    this._bindTex(this.progFrostDamage, 'uChemTex', this.chemTex[this.chemIdx], 3);
    gl.uniform4fv(gl.getUniformLocation(this.progFrostDamage, 'uFrostDomain'), frostU.domain);
    gl.uniform4fv(gl.getUniformLocation(this.progFrostDamage, 'uFrostClimateA'), frostU.climateA);
    gl.uniform4fv(gl.getUniformLocation(this.progFrostDamage, 'uFrostClimateB'), frostU.climateB);
    gl.uniform4fv(gl.getUniformLocation(this.progFrostDamage, 'uFrostEffectsA'), frostU.effectsA);
    gl.uniform4fv(gl.getUniformLocation(this.progFrostDamage, 'uFrostEffectsB'), frostU.effectsB);
    gl.uniform4fv(gl.getUniformLocation(this.progFrostDamage, 'uFrostRelease'), frostU.release);
    gl.uniform4fv(gl.getUniformLocation(this.progFrostDamage, 'uFrostEffectParamsA'), frostU.effectParamsA);
    gl.uniform4fv(gl.getUniformLocation(this.progFrostDamage, 'uFrostEffectParamsB'), frostU.effectParamsB);
    const paramsC = [...frostU.effectParamsC];
    paramsC[1] = initialise ? 1 : 0;
    gl.uniform4fv(gl.getUniformLocation(this.progFrostDamage, 'uFrostEffectParamsC'), paramsC);
    gl.uniform4fv(gl.getUniformLocation(this.progFrostDamage, 'uFrostSun'), frostU.sun);
    gl.uniform4fv(gl.getUniformLocation(this.progFrostDamage, 'uClimate'), climate.snowVec);
    gl.uniform4fv(gl.getUniformLocation(this.progFrostDamage, 'uHardnessParams'), hardnessVec);
    gl.uniform4fv(gl.getUniformLocation(this.progFrostDamage, 'uStrataOrient'), strataVec);
    this._bindStrataColumnUniforms(this.progFrostDamage);
    gl.uniform1f(gl.getUniformLocation(this.progFrostDamage, 'uSeed'), p.seed);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    this.frostIdx = next;
    return true;
  }

  seedFrostWeathering() {
    this._clearFrostWeathering();
    const frostU = this._getFrostUniforms();
    if (!frostU.derived.anyDamage || frostU.frost.frostInitialDamage <= 0.0005) return;
    this._runFrostPass(true);
  }

  _readSnowSnapshot64() {
    const gl = this.gl;
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboTelemetry);
    gl.viewport(0, 0, TELEMETRY_RES, TELEMETRY_RES);
    gl.useProgram(this.progTelemetry);
    gl.bindVertexArray(this.emptyVao);
    this._bindTex(this.progTelemetry, 'uTerrainTex', this.snowTex[this.snowIdx], 0);
    gl.uniform1f(gl.getUniformLocation(this.progTelemetry, 'uGridRes'), this.gridRes);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.readPixels(0, 0, TELEMETRY_RES, TELEMETRY_RES, gl.RGBA, gl.FLOAT, this.snowSnap64);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  }

  _readFrostSnapshot64() {
    const gl = this.gl;
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboTelemetry);
    gl.viewport(0, 0, TELEMETRY_RES, TELEMETRY_RES);
    gl.useProgram(this.progTelemetry);
    gl.bindVertexArray(this.emptyVao);
    this._bindTex(this.progTelemetry, 'uTerrainTex', this.frostTex[this.frostIdx], 0);
    gl.uniform1f(gl.getUniformLocation(this.progTelemetry, 'uGridRes'), this.gridRes);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.readPixels(0, 0, TELEMETRY_RES, TELEMETRY_RES, gl.RGBA, gl.FLOAT, this.frostSnap64);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  }

  _ensureRockObstacles() {
    if (!this.rockCalving.obstaclesDirty) return;
    if (this.stepCount - this._obstBuiltStep < 6) return;
    const gl = this.gl;
    const R = this.gridRes;
    const cellSize = this.params.worldSpan / R;
    const stamps = this.rockCalving.getObstacleStamps();

    gl.disable(gl.BLEND);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboRockObstacle[0]);
    gl.viewport(0, 0, R, R);
    gl.clearColor(-1000, 0, 0, 0);
    gl.clear(gl.COLOR_BUFFER_BIT);
    let idx = 0;

    if (stamps.length > 0) {
      gl.useProgram(this.progRockObstacle);
      gl.bindVertexArray(this.emptyVao);
      const A = this._obstA;
      const B = this._obstB;
      for (let b = 0; b < stamps.length; b += 24) {
        const n = Math.min(24, stamps.length - b);
        A.fill(0);
        B.fill(0);
        for (let i = 0; i < n; i++) {
          const s = stamps[b + i];
          A[i * 4] = s.x; A[i * 4 + 1] = s.z; A[i * 4 + 2] = s.Rh; A[i * 4 + 3] = s.cy;
          B[i * 4] = s.Rv;
        }
        const next = 1 - idx;
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboRockObstacle[next]);
        gl.viewport(0, 0, R, R);
        this._bindTex(this.progRockObstacle, 'uObstacleTex', this.obstacleTex[idx], 0);
        gl.uniform4f(gl.getUniformLocation(this.progRockObstacle, 'uObstacleDomain'), this.params.worldSpan, cellSize, n, 0);
        gl.uniform4fv(gl.getUniformLocation(this.progRockObstacle, 'uObstacleA[0]'), A);
        gl.uniform4fv(gl.getUniformLocation(this.progRockObstacle, 'uObstacleB[0]'), B);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
        idx = next;
      }
    }
    this.obstacleIdx = idx;
    this.rockCalving.obstaclesDirty = false;
    this._obstBuiltStep = this.stepCount;
  }

  _applyRockTerrainCoupling(R, cellSize) {
    const gl = this.gl;
    for (let pass = 0; pass < 3; pass++) {
      const events = this.rockCalving.consumeTerrainEvents(24);
      if (!events || events.length === 0) return;
      const A = this._coupleA;
      const B = this._coupleB;
      A.fill(0);
      B.fill(0);
      for (let i = 0; i < events.length; i++) {
        const ev = events[i];
        A[i * 4] = ev.x;
        A[i * 4 + 1] = ev.z;
        A[i * 4 + 2] = ev.radius;
        A[i * 4 + 3] = ev.cutDepth;
        B[i * 4] = ev.coarseGain;
        B[i * 4 + 1] = ev.fineGain;
        B[i * 4 + 2] = ev.rimRatio ?? 1.5;
        B[i * 4 + 3] = ev.kind ?? 0;
      }
      const nextTerr = 1 - this.terrainIdx;
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboTerrainSingle[nextTerr]);
      gl.viewport(0, 0, R, R);
      gl.useProgram(this.progRockCouple);
      gl.bindVertexArray(this.emptyVao);
      this._bindTex(this.progRockCouple, 'uTerrainTex', this.terrainTex[this.terrainIdx], 0);
      gl.uniform4f(gl.getUniformLocation(this.progRockCouple, 'uRockCoupleDomain'), this.params.worldSpan, cellSize, events.length, 0);
      gl.uniform4fv(gl.getUniformLocation(this.progRockCouple, 'uRockCoupleA[0]'), A);
      gl.uniform4fv(gl.getUniformLocation(this.progRockCouple, 'uRockCoupleB[0]'), B);
      gl.drawArrays(gl.TRIANGLES, 0, 3);
      this.terrainIdx = nextTerr;
    }
  }

  _applyRockImprints(R, cellSize) {
    const gl = this.gl;
    for (let pass = 0; pass < 3; pass++) {
      const stamps = this.rockCalving.consumeImprints(24);
      if (!stamps || stamps.length === 0) return;
      const A = this._imprintA;
      const B = this._imprintB;
      A.fill(0);
      B.fill(0);
      for (let i = 0; i < stamps.length; i++) {
        const s = stamps[i];
        A[i * 4] = s.x; A[i * 4 + 1] = s.z; A[i * 4 + 2] = s.a; A[i * 4 + 3] = s.rimH;
        B[i * 4] = s.rimW; B[i * 4 + 1] = s.compactSnow;
      }
      const nextSnow = 1 - this.snowIdx;
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboSnowClear[nextSnow]);
      gl.viewport(0, 0, R, R);
      gl.useProgram(this.progRockImprint);
      gl.bindVertexArray(this.emptyVao);
      this._bindTex(this.progRockImprint, 'uSnowTex', this.snowTex[this.snowIdx], 0);
      gl.uniform4f(gl.getUniformLocation(this.progRockImprint, 'uImprintDomain'), this.params.worldSpan, cellSize, stamps.length, 0);
      gl.uniform4fv(gl.getUniformLocation(this.progRockImprint, 'uImprintA[0]'), A);
      gl.uniform4fv(gl.getUniformLocation(this.progRockImprint, 'uImprintB[0]'), B);
      gl.drawArrays(gl.TRIANGLES, 0, 3);
      this.snowIdx = nextSnow;
    }
  }

  triggerBoulderCalving(count = 16) {
    const spawned = this.rockCalving.calveCliffBoulders(count);
    this.rockCalving._rebuildInstanceBuckets();
    this.telemetry.boulders = this.rockCalving.rocks.length;
    if (this.onTelemetry) this.onTelemetry(this.telemetry);
    return spawned;
  }

  step(count = 1, opts = {}) {
    return this.stepSimulation(count, opts);
  }

  setResolution(newRes) {
    const gl = this.gl;
    const maxTexSize = gl.getParameter(gl.MAX_TEXTURE_SIZE) || 4096;
    const nextRes = Math.min(maxTexSize, normalizeTerrainResolution(newRes, this.gridRes || 512));
    if (nextRes === this.gridRes) return nextRes;
    if (this._fbos) {
      for (const f of this._fbos) gl.deleteFramebuffer(f);
      this._fbos = [];
    }
    if (this._textures) {
      for (const t of this._textures) gl.deleteTexture(t);
      this._textures = [];
    }
    if (this.emptyVao) {
      gl.deleteVertexArray(this.emptyVao);
      this.emptyVao = null;
    }
    this.gridRes = nextRes;
    this.params.gridSize = nextRes;
    this.telemetry.gridRes = nextRes;
    this.stepCount = 0;
    this.hasGpuSourceFromRegion = false;
    this._initBuffersAndTextures();
    return nextRes;
  }

  stepSimulation(count = 1, opts = {}) {
    const gl = this.gl;
    const R = this.gridRes;
    const p = this.params;
    const dt = 0.085;
    const cellSize = p.worldSpan / R;
    const activeCount = Math.min(MAX_GPU_PARTICLES, Math.max(1024, Math.floor(p.particleCount)));
    const emitter = EMITTER_MODES[p.emitterMode] || EMITTER_MODES['sky-rain'];
    const suppressSeasonalClimate = opts.skipTelemetry === true || opts.suppressSeasonalClimate === true;
    const previousSeasonalSuppressed = this._seasonalClimateSuppressed;
    this._seasonalClimateSuppressed = suppressSeasonalClimate;
    let seasonalRunCompleted = false;
    const { hardnessVec, strataVec } = this._getHardnessUniforms();
    const chemRates = this._chemRates();

    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.CULL_FACE);

    for (let s = 0; s < count; s++) {
      this.stepCount++;
      if (p.simCryoPlaying !== false) this.cryoStepCount = (this.cryoStepCount || 0) + 1;
      const climate = this._getClimateUniforms();
      const windErosion = this._getWindErosionUniforms();
      const frostU = this._getFrostUniforms();
      this._ensureRockObstacles();
      const prevP = this.partIdx;
      const nextP = 1 - prevP;

      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboDelta);
      gl.viewport(0, 0, R, R);
      gl.clearColor(0, 0, 0, 0);
      gl.clear(gl.COLOR_BUFFER_BIT);

      if (climate.anyParticleSpecies) {
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboStepParticles[nextP]);
        gl.viewport(0, 0, PART_TEX_W, PART_TEX_H);
        gl.disable(gl.BLEND);
        gl.useProgram(this.progParticleStep);
        gl.bindVertexArray(this.emptyVao);

        this._bindTex(this.progParticleStep, 'uTerrainTex', this.terrainTex[this.terrainIdx], 0);
        this._bindTex(this.progParticleStep, 'uPosAgeTex', this.partPosAge[prevP], 1);
        this._bindTex(this.progParticleStep, 'uVelWaterTex', this.partVelWater[prevP], 2);
        this._bindTex(this.progParticleStep, 'uSedimentTex', this.partSediment[prevP], 3);
        this._bindTex(this.progParticleStep, 'uVelocityFieldTex', this.velocityFieldTex, 4);
        this._bindTex(this.progParticleStep, 'uSnowTex', this.snowTex[this.snowIdx], 5);
        this._bindTex(this.progParticleStep, 'uRockObstacleTex', this.obstacleTex[this.obstacleIdx], 6);

        gl.uniform4f(gl.getUniformLocation(this.progParticleStep, 'uDomain'), p.worldSpan, R, dt, this.stepCount);
        gl.uniform4f(gl.getUniformLocation(this.progParticleStep, 'uRainEmitter'), p.cloudHeight, climate.effectiveRainIntensity, emitter.code, activeCount);
        gl.uniform4f(gl.getUniformLocation(this.progParticleStep, 'uStormTarget'), this.stormTarget[0], this.stormTarget[1], Math.max(24.0, p.brushRadius * 1.8), 0.35);
        gl.uniform4f(gl.getUniformLocation(this.progParticleStep, 'uHydraulics'), p.simHydraulicPlaying === false ? 0.0 : p.erosionStrength, p.sedimentCapacity, p.depositionRate, p.particleInertia);
        gl.uniform4f(gl.getUniformLocation(this.progParticleStep, 'uLifeEvap'), climate.effectiveEvaporation, p.gravity, 38.0, p.simHydraulicPlaying === false ? 0.0 : p.pipeFlowBlend);
        gl.uniform4fv(gl.getUniformLocation(this.progParticleStep, 'uHardnessParams'), hardnessVec);
        gl.uniform4fv(gl.getUniformLocation(this.progParticleStep, 'uStrataOrient'), strataVec);
        this._bindStrataColumnUniforms(this.progParticleStep);
        gl.uniform4fv(gl.getUniformLocation(this.progParticleStep, 'uSpeciesMix'), climate.speciesVec);
        gl.uniform4fv(gl.getUniformLocation(this.progParticleStep, 'uSnowParams'), climate.snowVec);
        gl.uniform4fv(gl.getUniformLocation(this.progParticleStep, 'uWindParams'), climate.windVec);
        gl.uniform4fv(gl.getUniformLocation(this.progParticleStep, 'uWindErodeA'), windErosion.a);
        gl.uniform4fv(gl.getUniformLocation(this.progParticleStep, 'uWindErodeB'), windErosion.b);
        gl.uniform1f(gl.getUniformLocation(this.progParticleStep, 'uDryAeolian'), p.dryAeolianMode || 0.0);
        gl.uniform1f(gl.getUniformLocation(this.progParticleStep, 'uSeed'), p.seed);

        gl.drawArrays(gl.TRIANGLES, 0, 3);
        this.partIdx = nextP;

        gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboDelta);
        gl.viewport(0, 0, R, R);
        gl.enable(gl.BLEND);
        gl.blendFunc(gl.ONE, gl.ONE);
        gl.useProgram(this.progParticleScatter);
        this._bindTex(this.progParticleScatter, 'uPrevPosAgeTex', this.partPosAge[prevP], 0);
        this._bindTex(this.progParticleScatter, 'uNextPosAgeTex', this.partPosAge[nextP], 1);
        this._bindTex(this.progParticleScatter, 'uExchangeTex', this.partExchange, 2);
        this._bindTex(this.progParticleScatter, 'uExchange2Tex', this.partExchange2, 3);
        gl.uniform2f(gl.getUniformLocation(this.progParticleScatter, 'uDomainAndRes'), p.worldSpan, R);
        gl.drawArrays(gl.POINTS, 0, activeCount);
        gl.disable(gl.BLEND);
      }

      if (p.simHydraulicPlaying !== false || p.simCryoPlaying !== false || p.simChemicalPlaying !== false) {
        const nextFlux = 1 - this.fluxIdx;
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboFlux[nextFlux]);
        gl.viewport(0, 0, R, R);
        gl.useProgram(this.progWaterFlux);
        gl.bindVertexArray(this.emptyVao);
        this._bindTex(this.progWaterFlux, 'uTerrainTex', this.terrainTex[this.terrainIdx], 0);
        this._bindTex(this.progWaterFlux, 'uFluxTex', this.fluxTex[this.fluxIdx], 1);
        this._bindTex(this.progWaterFlux, 'uRockObstacleTex', this.obstacleTex[this.obstacleIdx], 2);
        gl.uniform4f(gl.getUniformLocation(this.progWaterFlux, 'uPipeParams'), R, cellSize, dt, p.gravity);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
        this.fluxIdx = nextFlux;
      }

      if (frostU.active) this._runFrostPass(false);

      const nextTerr = 1 - this.terrainIdx;
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboTerrainIntegrate[nextTerr]);
      gl.viewport(0, 0, R, R);
      gl.useProgram(this.progTerrainIntegrate);
      gl.bindVertexArray(this.emptyVao);

      this._bindTex(this.progTerrainIntegrate, 'uTerrainTex', this.terrainTex[this.terrainIdx], 0);
      this._bindTex(this.progTerrainIntegrate, 'uDeltaTex', this.deltaTex, 1);
      this._bindTex(this.progTerrainIntegrate, 'uFluxTex', this.fluxTex[this.fluxIdx], 2);
      this._bindTex(this.progTerrainIntegrate, 'uSnowTex', this.snowTex[this.snowIdx], 3);
      this._bindTex(this.progTerrainIntegrate, 'uRockObstacleTex', this.obstacleTex[this.obstacleIdx], 4);
      this._bindTex(this.progTerrainIntegrate, 'uChemTex', this.chemTex[this.chemIdx], 5);
      this._bindTex(this.progTerrainIntegrate, 'uFrostTex', this.frostTex[this.frostIdx], 6);

      gl.uniform4f(gl.getUniformLocation(this.progTerrainIntegrate, 'uIntParams'), R, cellSize, dt, climate.effectiveEvaporation);
      gl.uniform4f(gl.getUniformLocation(this.progTerrainIntegrate, 'uPipeErode'), p.simHydraulicPlaying === false ? 0.0 : p.pipeFlowBlend, p.erosionStrength, p.rockHardness, p.worldSpan);
      gl.uniform4fv(gl.getUniformLocation(this.progTerrainIntegrate, 'uHardnessParams'), hardnessVec);
      gl.uniform4fv(gl.getUniformLocation(this.progTerrainIntegrate, 'uStrataOrient'), strataVec);
      this._bindStrataColumnUniforms(this.progTerrainIntegrate);
      gl.uniform4fv(gl.getUniformLocation(this.progTerrainIntegrate, 'uClimate'), climate.snowVec);
      gl.uniform4fv(gl.getUniformLocation(this.progTerrainIntegrate, 'uFrostIntA'), frostU.integrateA);
      gl.uniform4fv(gl.getUniformLocation(this.progTerrainIntegrate, 'uFrostIntB'), frostU.integrateB);
      gl.uniform4fv(gl.getUniformLocation(this.progTerrainIntegrate, 'uFrostIntC'), frostU.integrateC);
      gl.uniform4fv(gl.getUniformLocation(this.progTerrainIntegrate, 'uFrostIntD'), frostU.integrateD);
      const riverSpring = p.simHydraulicPlaying === false
        ? 0.0
        : (p.oasisSpring ? -Math.max(0.05, p.headwaterFlow ?? 0.65) : (p.headwaterFlow ?? 0.0));
      gl.uniform4f(gl.getUniformLocation(this.progTerrainIntegrate, 'uHydrology'), p.simCryoPlaying === false ? 0.0 : (p.iceMeltRate ?? 0.22), riverSpring, p.lakeRetention ?? 0.40, p.dryAeolianMode ?? 0.0);
      gl.uniform4f(gl.getUniformLocation(this.progTerrainIntegrate, 'uWindField'), climate.windVec[0], climate.windVec[1], climate.effectiveWindSpeed, p.erosionStrength ?? 0.70);
      gl.uniform4fv(gl.getUniformLocation(this.progTerrainIntegrate, 'uWindErodeA'), windErosion.a);
      gl.uniform4fv(gl.getUniformLocation(this.progTerrainIntegrate, 'uWindErodeB'), windErosion.b);
      gl.uniform2f(gl.getUniformLocation(this.progTerrainIntegrate, 'uWindPhase'), this.stepCount || 0, climate.windCycles || 0);

      const chemOn = p.simChemicalPlaying === false ? 0.0 : 1.0;
      gl.uniform4f(gl.getUniformLocation(this.progTerrainIntegrate, 'uChemInt'), chemOn * chemRates.dissolution, chemOn * chemRates.salt, chemOn * chemRates.hydrolysis, chemOn * chemRates.master);
      gl.uniform4f(gl.getUniformLocation(this.progTerrainIntegrate, 'uBrush'), this.pointerWorldXZ[0], this.pointerWorldXZ[1], p.brushRadius, 0);
      gl.uniform1f(gl.getUniformLocation(this.progTerrainIntegrate, 'uBrushStrength'), p.brushStrength);
      gl.uniform1f(gl.getUniformLocation(this.progTerrainIntegrate, 'uSeed'), p.seed);
      gl.drawArrays(gl.TRIANGLES, 0, 3);
      this.terrainIdx = nextTerr;

      if (p.simRockfallPlaying !== false || frostU.anyTransport) {
        const nextTalus = 1 - this.terrainIdx;
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboTerrainSingle[nextTalus]);
        gl.viewport(0, 0, R, R);
        gl.useProgram(this.progThermalTalus);
        this._bindTex(this.progThermalTalus, 'uTerrainTex', this.terrainTex[this.terrainIdx], 0);
        this._bindTex(this.progThermalTalus, 'uRockObstacleTex', this.obstacleTex[this.obstacleIdx], 1);
        this._bindTex(this.progThermalTalus, 'uSnowTex', this.snowTex[this.snowIdx], 2);
        this._bindTex(this.progThermalTalus, 'uFrostTex', this.frostTex[this.frostIdx], 3);
        gl.uniform4f(gl.getUniformLocation(this.progThermalTalus, 'uTalusParams'), R, cellSize, p.talusAngle, p.worldSpan);
        gl.uniform4fv(gl.getUniformLocation(this.progThermalTalus, 'uHardnessParams'), hardnessVec);
        gl.uniform4fv(gl.getUniformLocation(this.progThermalTalus, 'uStrataOrient'), strataVec);
        this._bindStrataColumnUniforms(this.progThermalTalus);
        gl.uniform4fv(gl.getUniformLocation(this.progThermalTalus, 'uFrostTalusA'), frostU.talusA);
        gl.uniform4fv(gl.getUniformLocation(this.progThermalTalus, 'uFrostTalusB'), frostU.talusB);
        gl.uniform4fv(gl.getUniformLocation(this.progThermalTalus, 'uFrostTalusC'), frostU.talusC);
        gl.uniform4fv(gl.getUniformLocation(this.progThermalTalus, 'uFrostTalusD'), frostU.talusD);
        gl.uniform1f(gl.getUniformLocation(this.progThermalTalus, 'uDryAeolian'), p.dryAeolianMode || 0.0);
        gl.uniform1f(gl.getUniformLocation(this.progThermalTalus, 'uSeed'), p.seed);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
        this.terrainIdx = nextTalus;
      }

      if (p.simRockfallPlaying !== false) this._applyRockTerrainCoupling(R, cellSize);

      if (p.simCryoPlaying !== false) {
        const nextSnow = 1 - this.snowIdx;
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboSnowClear[nextSnow]);
        gl.viewport(0, 0, R, R);
        gl.useProgram(this.progSnowCryo);
        const sunAzRad = ((p.sunAzimuth ?? 132) * Math.PI) / 180;
        const sunElRad = ((p.sunElevation ?? 38) * Math.PI) / 180;
        this._bindTex(this.progSnowCryo, 'uTerrainTex', this.terrainTex[this.terrainIdx], 0);
        this._bindTex(this.progSnowCryo, 'uSnowTex', this.snowTex[this.snowIdx], 1);
        this._bindTex(this.progSnowCryo, 'uSnowDeltaTex', this.snowDeltaTex, 2);
        this._bindTex(this.progSnowCryo, 'uRockObstacleTex', this.obstacleTex[this.obstacleIdx], 3);
        gl.uniform4f(gl.getUniformLocation(this.progSnowCryo, 'uCryoParams'), R, cellSize, dt, p.worldSpan);
        gl.uniform4fv(gl.getUniformLocation(this.progSnowCryo, 'uClimate'), climate.snowVec);
        gl.uniform4fv(gl.getUniformLocation(this.progSnowCryo, 'uMeltCycle'), climate.meltCycleVec);
        gl.uniform4fv(gl.getUniformLocation(this.progSnowCryo, 'uStrataOrient'), strataVec);
        gl.uniform4f(gl.getUniformLocation(this.progSnowCryo, 'uWindCryo'), climate.windVec[0], climate.windVec[1], climate.effectiveWindSpeed, this.stepCount * dt);
        gl.uniform3fv(gl.getUniformLocation(this.progSnowCryo, 'uSunDir'), [Math.cos(sunElRad) * Math.sin(sunAzRad), Math.sin(sunElRad), Math.cos(sunElRad) * Math.cos(sunAzRad)]);
        gl.uniform1f(gl.getUniformLocation(this.progSnowCryo, 'uIceMeltRate'), p.iceMeltRate ?? 0.22);
        gl.uniform1f(gl.getUniformLocation(this.progSnowCryo, 'uSeed'), p.seed);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
        this.snowIdx = nextSnow;
      }

      this._applyRockImprints(R, cellSize);
      if (p.simChemicalPlaying !== false) this._runChemPass(dt, 1.0);

      if (!suppressSeasonalClimate) {
        const advanced = this._advanceSeasonalClimateClock();
        if (advanced.completedNow) {
          seasonalRunCompleted = true;
          break;
        }
      }
    }

    this._seasonalClimateSuppressed = previousSeasonalSuppressed;
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.bindVertexArray(null);

    if (opts.skipTelemetry) return { seasonalRunCompleted };
    if (seasonalRunCompleted) this.playing = false;
    if (this.stepCount % 16 === 0 || count >= 8 || seasonalRunCompleted) {
      this._sampleTelemetry();
    } else {
      this.telemetry.steps = this.stepCount;
      this.telemetry.particles = activeCount;
      this._syncSeasonalClimateTelemetry();
      if (this.onTelemetry) this.onTelemetry(this.telemetry);
    }
    return { seasonalRunCompleted };
  }

  _sampleTelemetry() {
    const gl = this.gl;
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboTelemetry);
    gl.viewport(0, 0, TELEMETRY_RES, TELEMETRY_RES);
    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.BLEND);
    gl.useProgram(this.progTelemetry);
    gl.bindVertexArray(this.emptyVao);
    this._bindTex(this.progTelemetry, 'uTerrainTex', this.terrainTex[this.terrainIdx], 0);
    gl.uniform1f(gl.getUniformLocation(this.progTelemetry, 'uGridRes'), this.gridRes);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.readPixels(0, 0, TELEMETRY_RES, TELEMETRY_RES, gl.RGBA, gl.FLOAT, this.telemetryBuf);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);

    let sumEroded = 0, sumCoarse = 0, sumFine = 0, sumWater = 0;
    const buf = this.telemetryBuf;
    const ini = this.initialSnap64;
    for (let i = 0; i < buf.length; i += 4) {
      sumEroded += Math.max(0, ini[i] - buf[i]);
      sumCoarse += Math.max(0, buf[i + 1] - ini[i + 1]);
      sumFine += Math.max(0, buf[i + 2] - ini[i + 2]);
      sumWater += buf[i + 3];
    }

    this._readSnowSnapshot64();
    this._readFrostSnapshot64();
    this.rockCalving.updateTerrainSnapshot(buf, TELEMETRY_RES, this.params.worldSpan, this.snowSnap64, this.frostSnap64);
    if (this.playing && this.params.showOutcrops !== false) {
      if (this.params.simRockfallPlaying !== false && (this.params.rockfallRate || 0) > 0.14 && (this.params.boulderDensity ?? 0.65) > 0.04) {
        if (this.stepCount % 72 === 0) {
          this.rockCalving.calveCliffBoulders(Math.max(1, Math.round((this.params.rockfallRate || 0.35) * 4)));
        }
      }
      this.rockCalving.weatherBoulders(0.18, {
        rain: this.params.simHydraulicPlaying === false ? 0 : (this.params.rainIntensity ?? 0.5),
        frost: this.params.simCryoPlaying === false ? 0 : 0.65,
        wind: this.params.simWindPlaying === false ? 0 : (this.params.windSpeed ?? 0) * (this.params.windErosionRate ?? 0.5),
        chem: this.params.simChemicalPlaying === false ? 0 : (this.params.chemRate ?? 0.35),
      });
    }

    const cellAreaSample = (this.params.worldSpan * this.params.worldSpan) / (TELEMETRY_RES * TELEMETRY_RES);
    this.telemetry.steps = this.stepCount;
    this.telemetry.gridRes = this.gridRes;
    this.telemetry.particles = this.params.particleCount;
    this.telemetry.erodedVolumeM3 = Math.round(sumEroded * cellAreaSample);
    this.telemetry.coarseSedM3 = Math.round(sumCoarse * cellAreaSample);
    this.telemetry.fineSedM3 = Math.round(sumFine * cellAreaSample);
    this.telemetry.waterVolumeM3 = Math.round(sumWater * cellAreaSample);
    this.telemetry.boulders = this.rockCalving.rocks.length;
    this._syncSeasonalClimateTelemetry();
    if (this.onTelemetry) this.onTelemetry(this.telemetry);
  }

  stepBoulderPhysics(dtSec) {
    if (this.playing && this.params.simRockfallPlaying !== false && this.params.showOutcrops !== false) {
      this.rockCalving.stepPhysics(dtSec, false);
    }
  }

  /**
   * Renders live 3D GPU raindrops, snowflakes, saltating wind grains & rockfall particles
   * translated to the region's world center & base floor. Zero triangle terrain mesh!
   */
  renderParticles(viewProj, eye, regionCenterXZ = [0, 0], baseFloorY = 0) {
    const p = this.params;
    const climate = this._getClimateUniforms();
    if (!p.showParticles || (p.particleOpacity ?? 0.85) <= 0.01 || !climate.anyParticleSpecies) return;
    const gl = this.gl;
    const activeCount = Math.min(MAX_GPU_PARTICLES, Math.max(1024, Math.floor(p.particleCount)));

    gl.disable(gl.CULL_FACE);
    gl.depthMask(false);
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);

    gl.useProgram(this.progParticleRender);
    gl.bindVertexArray(this.emptyVao);

    this._bindTex(this.progParticleRender, 'uPosAgeTex', this.partPosAge[this.partIdx], 0);
    this._bindTex(this.progParticleRender, 'uVelWaterTex', this.partVelWater[this.partIdx], 1);
    this._bindTex(this.progParticleRender, 'uSedimentTex', this.partSediment[this.partIdx], 2);
    this._bindTex(this.progParticleRender, 'uTerrainTex', this.terrainTex[this.terrainIdx], 3);

    // Shift camera into region-local coordinates so particles align with region CenterX/Z and BaseFloorY
    const localEye = [eye[0] - regionCenterXZ[0], eye[1] - baseFloorY, eye[2] - regionCenterXZ[1]];
    // Build translated viewProj = viewProj * Translate(regionCenterXZ[0], baseFloorY, regionCenterXZ[1])
    const m = new Float32Array(viewProj);
    const tx = regionCenterXZ[0], ty = baseFloorY, tz = regionCenterXZ[1];
    m[12] += viewProj[0] * tx + viewProj[4] * ty + viewProj[8] * tz;
    m[13] += viewProj[1] * tx + viewProj[5] * ty + viewProj[9] * tz;
    m[14] += viewProj[2] * tx + viewProj[6] * ty + viewProj[10] * tz;
    m[15] += viewProj[3] * tx + viewProj[7] * ty + viewProj[11] * tz;

    gl.uniformMatrix4fv(gl.getUniformLocation(this.progParticleRender, 'uViewProj'), false, m);
    gl.uniform3fv(gl.getUniformLocation(this.progParticleRender, 'uCameraPos'), localEye);
    gl.uniform4fv(gl.getUniformLocation(this.progParticleRender, 'uSpeciesVis'), this._getSpeciesVisUniform());
    gl.uniform4f(gl.getUniformLocation(this.progParticleRender, 'uPartVis'), p.worldSpan, this.gridRes, p.particleOpacity ?? 0.85, activeCount);

    gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, activeCount);

    gl.disable(gl.BLEND);
    gl.depthMask(true);
    gl.bindVertexArray(null);
  }

  /**
   * Readback GPU float32 terrain + cryosphere + chemistry back into `Region.runtime`
   * ONLY when the user finishes simulating and wants to bake / export to mesh (.OBJ/.STL/.GLB).
   */
  readbackToRegionRuntime(region) {
    if (!region?.runtime?.heights) return null;
    const gl = this.gl;
    const R = this.gridRes;
    const rawTerr = new Float32Array(R * R * 4);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboTerrainSingle[this.terrainIdx]);
    gl.readPixels(0, 0, R, R, gl.RGBA, gl.FLOAT, rawTerr);

    const rawSnow = new Float32Array(R * R * 4);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboSnowClear[this.snowIdx]);
    gl.readPixels(0, 0, R, R, gl.RGBA, gl.FLOAT, rawSnow);

    const rawChem = new Float32Array(R * R * 4);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fboChem[this.chemIdx]);
    gl.readPixels(0, 0, R, R, gl.RGBA, gl.FLOAT, rawChem);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);

    const Rt = region.runtime;
    const Nx = Rt.nx, Nz = Rt.nz;
    const baseY = this.hasGpuSourceFromRegion ? this.sourceBaseFloorY : (Rt.baseFloorY ?? -18);
    Rt.baseFloorY = baseY;
    if (!Rt.bedrock || Rt.bedrock.length !== Nx * Nz) Rt.bedrock = new Float32Array(Nx * Nz);
    if (!Rt.sediment || Rt.sediment.length !== Nx * Nz) Rt.sediment = new Float32Array(Nx * Nz);
    if (!Rt.water || Rt.water.length !== Nx * Nz) Rt.water = new Float32Array(Nx * Nz);
    if (!Rt.snow || Rt.snow.length !== Nx * Nz) Rt.snow = new Float32Array(Nx * Nz);
    if (!Rt.chemRust || Rt.chemRust.length !== Nx * Nz) Rt.chemRust = new Float32Array(Nx * Nz);

    const sampleBilinear = (arr, u, v, ch) => {
      const fx = Math.max(0, Math.min(R - 1.001, u * (R - 1)));
      const fz = Math.max(0, Math.min(R - 1.001, v * (R - 1)));
      const x0 = Math.floor(fx), z0 = Math.floor(fz);
      const x1 = Math.min(R - 1, x0 + 1), z1 = Math.min(R - 1, z0 + 1);
      const tx = fx - x0, tz = fz - z0;
      const v00 = arr[(z0 * R + x0) * 4 + ch];
      const v10 = arr[(z0 * R + x1) * 4 + ch];
      const v01 = arr[(z1 * R + x0) * 4 + ch];
      const v11 = arr[(z1 * R + x1) * 4 + ch];
      return (v00 * (1 - tx) + v10 * tx) * (1 - tz) + (v01 * (1 - tx) + v11 * tx) * tz;
    };

    for (let z = 0; z < Nz; z++) {
      const v = z / Math.max(1, Nz - 1);
      for (let x = 0; x < Nx; x++) {
        const u = x / Math.max(1, Nx - 1);
        const i = z * Nx + x;
        const bed = sampleBilinear(rawTerr, u, v, 0);
        const coarse = sampleBilinear(rawTerr, u, v, 1);
        const fine = sampleBilinear(rawTerr, u, v, 2);
        const wat = sampleBilinear(rawTerr, u, v, 3);
        const snw = sampleBilinear(rawSnow, u, v, 0) + sampleBilinear(rawSnow, u, v, 1);
        const rust = sampleBilinear(rawChem, u, v, 0);
        const mask = Rt.mask ? Rt.mask[i] : 1.0;

        Rt.bedrock[i] = baseY + bed;
        Rt.sediment[i] = coarse + fine;
        Rt.heights[i] = baseY + bed + coarse + fine + snw;
        Rt.water[i] = wat * mask;
        Rt.snow[i] = snw * mask;
        Rt.chemRust[i] = rust;
      }
    }

    region.gpuSimBaked = true;
    region.meshDirty = true;
    return Rt;
  }
}
