//============================================================================================================================================
//                                                          PARTICLECATALOG.JS
//============================================================================================================================================
// Catalog wrapper around the latest ParticleEditor Final engine (Experimental/FluidEditor/Engine/ParticleCore/).
// Exposes all 102 Particle Studio presets across all 15 VFX categories (including spiderwebs, bokeh ribbons,
// cloth & rigging, foliage & flora, ferrofluid, fractures, motion grids, transitions, fireworks, black hole,
// heat shimmer, shields & tech, and the upgraded celebratory confetti cannon burst).

import { PE } from './ParticleCore/pe.js';
import './ParticleCore/presets.js';
import './ParticleCore/shaders.js';
import './ParticleCore/forcefields.js';
import './ParticleCore/engine.js';
import {
    OBJECT_SURFACES, OBJECT_STYLES, OBJECT_SAMPLE_MODES,
    ParseCustomMeshFile, RegisterCustomMesh, GetCustomMeshEntry,
} from './ParticleCore/ObjectSurfaceSampler.js';
import { FIREWORK_SHAPES } from './ParticleCore/FireworkPatterns.js';

export {
    PE, OBJECT_SURFACES, OBJECT_STYLES, OBJECT_SAMPLE_MODES,
    ParseCustomMeshFile, RegisterCustomMesh, GetCustomMeshEntry,
    FIREWORK_SHAPES,
};

export const MaximumParticleSystems = 32;

const clone = (value) => JSON.parse(JSON.stringify(value));

/** Linear RGBA 0..1 -> sRGB hex `#rrggbb`. */
export function linearToHex(rgba)
{
    if (!Array.isArray(rgba) || rgba.length < 3) return '#ffffff';
    const toByte = (c) =>
    {
        const clamped = Math.max(0, Math.min(1, Number(c) || 0));
        const srgb = clamped <= 0.0031308 ? clamped * 12.92 : 1.055 * Math.pow(clamped, 1 / 2.4) - 0.055;
        return Math.round(Math.max(0, Math.min(1, srgb)) * 255).toString(16).padStart(2, '0');
    };
    return `#${toByte(rgba[0])}${toByte(rgba[1])}${toByte(rgba[2])}`;
}

/** sRGB hex `#rrggbb` -> linear RGBA 0..1. */
export function hexToLinear(hex, alpha = 1)
{
    const rgba = PE.hexLinear(hex || '#ffffff');
    return [rgba[0], rgba[1], rgba[2], alpha];
}

// Upgraded Confetti Burst preset parameters: high-impulse celebratory cannon blast that brakes sharply via paper drag
// and flutters down in vibrant stepped multi-colour metallic slips.
const CONFETTI_BURST_UPGRADE = Object.freeze({
    name: 'Confetti burst & streamers',
    blurb: 'Explosive multi-colour confetti cannon burst with rapid aerodynamic braking, fluttering descent and wind drift.',
    p: Object.freeze({
        kind: 1,
        shape: 2,
        leafMode: 1,
        blend: 'alpha',
        capacity: 2600,
        rate: 16,
        emitShape: 2,
        radius: 0.2,
        origin: [0, 0.25, 0],
        dir: [0, 1, 0],
        spread: 0.62,
        speedMin: 5.5,
        speedMax: 13.5,
        drag: 2.45,
        gravity: 0.48,
        lifeMin: 4.5,
        lifeMax: 7.8,
        sizeStart: 0.125,
        sizeEnd: 0.105,
        sizeScale: 1.0,
        colA: [1.0, 0.03, 0.30, 1],
        colB: [1.0, 0.68, 0.04, 1],
        colC: [0.0, 0.78, 1.0, 1],
        colorBy: 'random',
        colorInterp: 'stepped',
        colorStops: ['#ff2e93', '#ffd43b', '#00e5ff', '#4cff72', '#ff6b35', '#a855f7', '#fff8e7'],
        windCoupling: 3.4,
        bounce: 0.22,
        flutter: 3.8,
        burstEvery: 2.8,
        burstCount: 620,
        burstAtOrigin: true,
    }),
});

function resolvePresetParams(preset)
{
    const base = clone(preset.p);
    if (preset.id === 'confetti')
    {
        return Object.assign(base, clone(CONFETTI_BURST_UPGRADE.p));
    }
    return base;
}

function previewPaletteOf(p)
{
    if (Array.isArray(p.colorStops) && p.colorStops.length >= 2)
    {
        return p.colorStops.slice(0, 6).map((s) => (typeof s === 'string' ? s : linearToHex(s.color || s)));
    }
    const cols = [];
    if (p.colA) cols.push(linearToHex(p.colA));
    if (p.colB) cols.push(linearToHex(p.colB));
    if (p.colC) cols.push(linearToHex(p.colC));
    return cols.length >= 2 ? cols : ['#38bdf8', '#ffffff'];
}

export const ParticleCategoryMeta = Object.freeze([...PE.VFX_CATEGORIES]);
export const ParticleCategories = Object.freeze(PE.VFX_CATEGORIES.map((c) => c.id));

export const ParticleTemplates = Object.freeze(
    PE.Presets.map((preset) =>
    {
        const resolved = resolvePresetParams(preset);
        const category = PE.vfxCategoryOf ? PE.vfxCategoryOf(preset) : (preset.group || 'Effects');
        const sublabel = PE.vfxSublabelOf ? PE.vfxSublabelOf(preset) : (preset.group || 'Particles');
        const name = preset.id === 'confetti' ? CONFETTI_BURST_UPGRADE.name : preset.name;
        const blurb = preset.id === 'confetti' ? CONFETTI_BURST_UPGRADE.blurb : (preset.blurb || '');
        return Object.freeze({
            Id: preset.id,
            Name: name,
            Category: category,
            Sublabel: sublabel,
            Group: preset.group || category,
            Summary: blurb,
            Palette: Object.freeze(previewPaletteOf(resolved)),
            WindLink: preset.wind ? clone(preset.wind) : null,
            Quarantined: PE.isQuarantined ? PE.isQuarantined(preset.id) : false,
            Defaults: Object.freeze(resolved),
        });
    }),
);

export const ParticleTemplateById = Object.freeze(
    Object.fromEntries(ParticleTemplates.map((template) => [template.Id, template])),
);

export const ParticleColorByModes = PE.COLOR_BY_MODES || [];
export const ParticleColorPalettes = PE.COLOR_PALETTES || [];

let NextParticleId = 1;
const uniqueParticleId = () => `particles-${(NextParticleId++).toString(36)}`;

/** Deep-merges partial parameter overrides onto a fresh clone of the preset's PE params. */
function mergeParams(base, patch)
{
    if (!patch || typeof patch !== 'object') return base;
    for (const [k, v] of Object.entries(patch))
    {
        if (v === undefined) continue;
        if (v && typeof v === 'object' && !Array.isArray(v) && base[k] && typeof base[k] === 'object' && !Array.isArray(base[k]))
        {
            mergeParams(base[k], v);
        }
        else
        {
            base[k] = clone(v);
        }
    }
    return base;
}

/**
 * Creates a live Particle Studio node for Fluid Studio scenes.
 * `node.Params` holds the exact PE parameter object consumed directly by ParticleCore's `PE.fillSys`,
 * `PE.Engine`, `SoftwarePreviewEngine`, and `constructParticleSceneGeometry`.
 */
export function createParticleSystem(templateId = 'sparks', overrides = {})
{
    const template = ParticleTemplateById[templateId] || ParticleTemplateById.sparks || ParticleTemplates[0];
    const params = clone(template.Defaults);

    if (overrides.Params) mergeParams(params, overrides.Params);
    if (Array.isArray(overrides.Origin) && overrides.Origin.length === 3) params.origin = [...overrides.Origin];
    else if (Array.isArray(overrides.Position) && overrides.Position.length === 3) params.origin = [...overrides.Position];
    if (Array.isArray(overrides.Direction) && overrides.Direction.length === 3) params.dir = [...overrides.Direction];

    const origin = Array.isArray(params.origin) ? [...params.origin] : [0, 0.5, 0];
    const dir = Array.isArray(params.dir) ? [...params.dir] : [0, 1, 0];

    // Keep default Effector A positioned right at the grid/object origin if the template's fallback effPos is far away
    if ((params.gridMode || 0) > 0 && !overrides.Params?.effPos)
    {
        const ep = Array.isArray(params.effPos) ? params.effPos : null;
        const dist = ep ? Math.hypot(ep[0] - origin[0], ep[1] - origin[1], ep[2] - origin[2]) : Infinity;
        if (!ep || dist > 2.2)
        {
            params.effPos = [origin[0] + 0.35, origin[1] + 0.35, origin[2] + 0.35];
        }
    }

    return {
        Id: uniqueParticleId(),
        Kind: 'Particles',
        Template: template.Id,
        Name: overrides.Name || template.Name,
        Enabled: overrides.Enabled !== undefined ? Boolean(overrides.Enabled) : true,
        Visible: overrides.Visible !== undefined ? Boolean(overrides.Visible) : true,
        Position: origin,
        Direction: dir,
        Count: Math.max(64, Math.floor(params.capacity || 64)),
        StartTime: Number(overrides.StartTime) || 0,
        Duration: Number(overrides.Duration) || 0,
        Fade: Number(overrides.Fade) || 0,
        Repeat: Number(overrides.Repeat) || 0,
        Tracks: Array.isArray(overrides.Tracks) ? clone(overrides.Tracks) : [],
        Params: params,
    };
}

/** Keeps summary mirror fields (`Position`, `Direction`, `Count`) synchronized with `node.Params`. */
export function syncParticleNode(node)
{
    if (!node || !node.Params) return node;
    const p = node.Params;
    if (!Array.isArray(p.origin)) p.origin = [0, 0.5, 0];
    if (!Array.isArray(p.dir)) p.dir = [0, 1, 0];
    node.Position = [Number(p.origin[0]) || 0, Number(p.origin[1]) || 0, Number(p.origin[2]) || 0];
    node.Direction = [Number(p.dir[0]) || 0, Number(p.dir[1]) || 1, Number(p.dir[2]) || 0];
    node.Count = Math.max(64, Math.floor(p.capacity || 64));
    return node;
}

/**
 * Default Particle Studio environment settings (wind scale, turbulence, ambient swirl, arrows,
 * interactive 3D physics ball, and unified ForceFieldCatalogue wind/force sources).
 */
export function createParticleEnvironment(overrides = {})
{
    const baseSources = (PE.Forces && PE.Forces.ConstructDefaultField)
        ? clone(PE.Forces.ConstructDefaultField().Sources).map((s) => ({ ...s, Enabled: false }))
        : [];
    const env = {
        WindScale: overrides.WindScale ?? 1.0,
        Turbulence: overrides.Turbulence ?? 0.35,
        Swirl: overrides.Swirl ?? 0.0,
        ShowWindArrows: Boolean(overrides.ShowWindArrows),
        ShowFloor: Boolean(overrides.ShowFloor),
        BallActive: Boolean(overrides.BallActive),
        Forces: Array.isArray(overrides.Forces) ? clone(overrides.Forces) : baseSources,
        Lightning: {
            auto: false,
            intervalMin: 1.5,
            intervalMax: 5.0,
            dispAmp: 1.1,
            branchChance: 0.25,
            web: false,
            ...(overrides.Lightning || {}),
        },
    };
    return env;
}
