//============================================================================================================================================
//                                                   EXPORTPARTICLESPACEPRESETS.MJS
//============================================================================================================================================
// Exports all 102 ParticleEditor Final presets from Experimental/FluidEditor/Engine/ParticleCore/presets.js
// into Frontier's pure-TOML .ParticleSpace files under EngineContent/Simulation/ParticlePresets/.

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { PE } from '../Experimental/FluidEditor/Engine/ParticleCore/pe.js';
import '../Experimental/FluidEditor/Engine/ParticleCore/presets.js';

const here = path.dirname(fileURLToPath(import.meta.url));
const repoRoot = path.resolve(here, '..');
const outDir = path.join(repoRoot, 'EngineContent', 'Simulation', 'ParticlePresets');
fs.mkdirSync(outDir, { recursive: true });

function escapeTomlString(str)
{
    return String(str ?? '')
        .replace(/\\/g, '\\\\')
        .replace(/"/g, '\\"')
        .replace(/\n/g, '\\n')
        .replace(/\r/g, '');
}

function formatScalar(val)
{
    if (typeof val === 'boolean') return val ? 'true' : 'false';
    if (typeof val === 'number')
    {
        if (!Number.isFinite(val)) return '0.0';
        return Number.isInteger(val) ? String(val) : String(Number(val.toPrecision(7)));
    }
    if (typeof val === 'string') return `"${escapeTomlString(val)}"`;
    if (Array.isArray(val)) return `[${val.map(formatScalar).join(', ')}]`;
    return '0';
}

const base = PE.baseParams();
let written = 0;

for (let i = 0; i < PE.Presets.length; i++)
{
    const preset = PE.Presets[i];
    const merged = Object.assign({}, base, preset.p || {});
    const ramp = PE.packColorRamp(merged);
    const cat = PE.vfxCategoryOf ? PE.vfxCategoryOf(preset) : (preset.vfxCategory || preset.group || 'other');
    const sublabel = PE.vfxSublabelOf ? PE.vfxSublabelOf(preset) : (preset.vfxSublabel || '');

    const lines = [];
    lines.push(`# ${preset.name} — Unified ParticleSpace Preset (${cat})`);
    lines.push('');
    lines.push('[Document]');
    lines.push('Format = "frontier-unified-particle-preset"');
    lines.push('Revision = 3');
    lines.push('');
    lines.push('[Preset]');
    lines.push(`Order = ${i + 1}`);
    lines.push(`Id = "${escapeTomlString(preset.id)}"`);
    lines.push(`Name = "${escapeTomlString(preset.name)}"`);
    lines.push(`Category = "${escapeTomlString(cat)}"`);
    lines.push(`Group = "${escapeTomlString(preset.group || '')}"`);
    lines.push(`Sublabel = "${escapeTomlString(sublabel)}"`);
    lines.push(`Summary = "${escapeTomlString(preset.blurb || '')}"`);
    lines.push('');
    lines.push('[Parameters]');

    const flatKeys = Object.keys(merged).sort();
    const nestedBlocks = [];
    for (const key of flatKeys)
    {
        const v = merged[key];
        if (v === undefined || v === null) continue;
        if (key === 'colorStops') continue; // Written cleanly under [ColourRamp]
        if (typeof v === 'object' && !Array.isArray(v))
        {
            nestedBlocks.push([key, v]);
            continue;
        }
        lines.push(`${key} = ${formatScalar(v)}`);
    }

    lines.push('');
    lines.push('[ColourRamp]');
    lines.push(`StopCount = ${ramp.count}`);
    lines.push(`ByCode = ${ramp.byCode}`);
    lines.push(`Min = ${formatScalar(ramp.min)}`);
    lines.push(`Max = ${formatScalar(ramp.max)}`);
    lines.push(`Repeat = ${formatScalar(ramp.repeat)}`);
    lines.push(`WrapCode = ${ramp.wrapCode}`);
    lines.push(`Phase = ${formatScalar(ramp.phase)}`);
    lines.push(`InterpCode = ${ramp.interpCode}`);
    lines.push(`Positions = [${ramp.stops.map((s) => formatScalar(s.pos)).join(', ')}]`);
    for (let s = 0; s < ramp.stops.length; s++)
    {
        lines.push(`Stop${s} = ${formatScalar(ramp.stops[s].color)}`);
    }

    for (const [blockName, obj] of nestedBlocks)
    {
        lines.push('');
        lines.push(`[Nested.${blockName}]`);
        for (const [k, v] of Object.entries(obj))
        {
            if (v === undefined || v === null) continue;
            lines.push(`${k} = ${formatScalar(v)}`);
        }
    }

    if (preset.windLink)
    {
        lines.push('');
        lines.push('[WindLink]');
        lines.push(`Index = ${preset.windLink.idx ?? 0}`);
        lines.push(`Local = ${preset.windLink.local ? 'true' : 'false'}`);
        if (preset.windLink.ch)
        {
            for (const [k, v] of Object.entries(preset.windLink.ch))
            {
                lines.push(`${k} = ${formatScalar(v)}`);
            }
        }
    }

    const filePath = path.join(outDir, `${preset.id}.ParticleSpace`);
    fs.writeFileSync(filePath, lines.join('\n') + '\n', 'utf8');
    written++;
}

console.log(`Exported ${written} unified .ParticleSpace presets to ${path.relative(repoRoot, outDir)}`);
