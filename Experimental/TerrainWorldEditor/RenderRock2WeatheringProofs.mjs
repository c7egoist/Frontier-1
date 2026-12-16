/*==========================================================================================================================================
                                            RENDERROCK2WEATHERINGPROOFS.MJS
===========================================================================================================================================*/
// Zero-dependency Node 3D perspective Z-buffer proof renderer for RockFormation 2.0's dedicated
// Weathering & Erosion Layer Stack (separate from Scene Outliner).
// Bakes QEF Dual-Contour meshes directly from `compileRock2Stack` + `bakeRock2StackQefMesh` and writes a
// labeled 3x2 visual contact sheet to `Experimental/TerrainWorldEditor/Proofs/rock2_weathering_proof_sheet.png`.

import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';
import {
    createDefaultRock2Document,
    createRock2Layer,
    getRock2WeatheringPreset,
    buildRock2WeatheringPresetLayers,
    createDefaultRock2WeatheringSim,
    stepRock2WeatheringSimulation,
    compileRock2Stack,
    bakeRock2StackQefMesh
} from './Engine/RockCliff/RockFormationStackEngine.js';

function crc32(buf)
{
    let c = 0xffffffff;
    for (let i = 0; i < buf.length; i++)
    {
        c ^= buf[i];
        for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xedb88320 & -(c & 1));
    }
    return (c ^ 0xffffffff) >>> 0;
}

function pngChunk(type, data)
{
    const len = Buffer.alloc(4);
    len.writeUInt32BE(data.length, 0);
    const t = Buffer.from(type, 'ascii');
    const crc = Buffer.alloc(4);
    crc.writeUInt32BE(crc32(Buffer.concat([t, data])), 0);
    return Buffer.concat([len, t, data, crc]);
}

function EncodePngRGBA(width, height, rgba)
{
    const raw = Buffer.alloc(height * (1 + width * 4));
    for (let y = 0; y < height; y++)
    {
        const rowOff = y * (1 + width * 4);
        raw[rowOff] = 0;
        raw.set(rgba.subarray(y * width * 4, (y + 1) * width * 4), rowOff + 1);
    }
    const ihdr = Buffer.alloc(13);
    ihdr.writeUInt32BE(width, 0);
    ihdr.writeUInt32BE(height, 4);
    ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    const idat = zlib.deflateSync(raw, { level: 6 });
    return Buffer.concat([
        Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
        pngChunk('IHDR', ihdr),
        pngChunk('IDAT', idat),
        pngChunk('IEND', Buffer.alloc(0))
    ]);
}

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const PROOFS_DIR = path.join(__dirname, 'Proofs');
fs.mkdirSync(PROOFS_DIR, { recursive: true });

const FONT = {
    'A': ['01110','10001','10001','11111','10001','10001','10001'],
    'B': ['11110','10001','10001','11110','10001','10001','11110'],
    'C': ['01111','10000','10000','10000','10000','10000','01111'],
    'D': ['11110','10001','10001','10001','10001','10001','11110'],
    'E': ['11111','10000','10000','11110','10000','10000','11111'],
    'F': ['11111','10000','10000','11110','10000','10000','10000'],
    'G': ['01111','10000','10000','10111','10001','10001','01111'],
    'H': ['10001','10001','10001','11111','10001','10001','10001'],
    'I': ['01110','00100','00100','00100','00100','00100','01110'],
    'K': ['10001','10010','10100','11000','10100','10010','10001'],
    'L': ['10000','10000','10000','10000','10000','10000','11111'],
    'M': ['10001','11011','10101','10001','10001','10001','10001'],
    'N': ['10001','11001','10101','10011','10001','10001','10001'],
    'O': ['01110','10001','10001','10001','10001','10001','01110'],
    'P': ['11110','10001','10001','11110','10000','10000','10000'],
    'R': ['11110','10001','10001','11110','10100','10010','10001'],
    'S': ['01111','10000','10000','01110','00001','00001','11110'],
    'T': ['11111','00100','00100','00100','00100','00100','00100'],
    'U': ['10001','10001','10001','10001','10001','10001','01110'],
    'V': ['10001','10001','10001','10001','01010','01010','00100'],
    'W': ['10001','10001','10001','10001','10101','11011','10001'],
    'X': ['10001','01010','00100','00100','00100','01010','10001'],
    'Y': ['10001','01010','00100','00100','00100','00100','00100'],
    'Z': ['11111','00001','00010','00100','01000','10000','11111'],
    '0': ['01110','10011','10101','10101','11001','10001','01110'],
    '1': ['00100','01100','00100','00100','00100','00100','01110'],
    '2': ['01110','10001','00001','00110','01000','10000','11111'],
    '3': ['11110','00001','00001','01110','00001','00001','11110'],
    '4': ['00010','00110','01010','10010','11111','00010','00010'],
    '5': ['11111','10000','11110','00001','00001','10001','01110'],
    '6': ['01110','10000','11110','10001','10001','10001','01110'],
    '7': ['11111','00001','00010','00100','01000','01000','01000'],
    '8': ['01110','10001','10001','01110','10001','10001','01110'],
    '9': ['01110','10001','10001','01111','00001','00001','01110'],
    '-': ['00000','00000','00000','11111','00000','00000','00000'],
    '+': ['00000','00100','00100','11111','00100','00100','00000'],
    '&': ['01100','10010','10100','01000','10101','10010','01101'],
    '/': ['00001','00010','00010','00100','01000','01000','10000'],
    '.': ['00000','00000','00000','00000','00000','01100','01100'],
    ' ': ['00000','00000','00000','00000','00000','00000','00000']
};

function drawText(rgba, W, H, x0, y0, str, scale, col)
{
    const s = str.toUpperCase();
    let cx = x0;
    for (let i = 0; i < s.length; i++)
    {
        const g = FONT[s[i]] || FONT[' '];
        for (let r = 0; r < 7; r++)
        {
            for (let c = 0; c < 5; c++)
            {
                if (g[r][c] !== '1') continue;
                for (let sy = 0; sy < scale; sy++)
                {
                    for (let sx = 0; sx < scale; sx++)
                    {
                        const px = cx + c * scale + sx;
                        const py = y0 + r * scale + sy;
                        if (px < 0 || px >= W || py < 0 || py >= H) continue;
                        const idx = (py * W + px) * 4;
                        rgba[idx] = col[0]; rgba[idx + 1] = col[1]; rgba[idx + 2] = col[2]; rgba[idx + 3] = 255;
                    }
                }
            }
        }
        cx += 6 * scale;
    }
}

function acesk(v)
{
    const x = Math.max(0, v);
    return Math.min(1, (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

function renderMeshTile(mesh, bounds, W, H, label, camAngleDeg = 42, camPitchRatio = 0.34)
{
    const rgba = new Uint8Array(W * H * 4);
    const zbuf = new Float32Array(W * H).fill(1e9);

    // Dark obsidian studio backdrop gradient
    for (let y = 0; y < H; y++)
    {
        const t = y / (H - 1);
        const r = Math.round((0.065 + 0.055 * (1 - t)) * 255);
        const g = Math.round((0.072 + 0.060 * (1 - t)) * 255);
        const b = Math.round((0.088 + 0.068 * (1 - t)) * 255);
        for (let x = 0; x < W; x++)
        {
            const idx = (y * W + x) * 4;
            rgba[idx] = r; rgba[idx + 1] = g; rgba[idx + 2] = b; rgba[idx + 3] = 255;
        }
    }

    const cx = 0.5 * (bounds.minX + bounds.maxX);
    const cy = 0.48 * (bounds.minY + bounds.maxY);
    const cz = 0.5 * (bounds.minZ + bounds.maxZ);
    const span = Math.max(bounds.maxX - bounds.minX, bounds.maxY - bounds.minY, bounds.maxZ - bounds.minZ);
    const dist = span * 1.48;
    const az = camAngleDeg * Math.PI / 180;
    const camPos = [cx + dist * Math.sin(az), cy + dist * camPitchRatio, cz + dist * Math.cos(az)];

    const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
    const norm = v => { const l = Math.hypot(v[0], v[1], v[2]) || 1; return [v[0] / l, v[1] / l, v[2] / l]; };
    const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
    const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];

    const fwd = norm(sub([cx, cy, cz], camPos));
    const right = norm(cross(fwd, [0, 1, 0]));
    const up = cross(right, fwd);
    const fov = 36 * Math.PI / 180;
    const f = 0.5 * H / Math.tan(fov * 0.5);

    // Camera-keyed raking 3/4 studio key light so EVERY 360° angle reveals crisp relief & undercuts!
    const sunDir = norm([
        right[0] * 0.62 + up[0] * 0.68 - fwd[0] * 0.45,
        right[1] * 0.62 + up[1] * 0.68 - fwd[1] * 0.45,
        right[2] * 0.62 + up[2] * 0.68 - fwd[2] * 0.45
    ]);
    const fillDir = norm([
        -right[0] * 0.65 + up[0] * 0.30 - fwd[0] * 0.40,
        -right[1] * 0.65 + up[1] * 0.30 - fwd[1] * 0.40,
        -right[2] * 0.65 + up[2] * 0.30 - fwd[2] * 0.40
    ]);

    const pos = mesh.positions;
    const nrm = mesh.normals;
    const alb = mesh.albedos;
    const msk = mesh.colors;
    const ind = mesh.indices;

    for (let t = 0; t < ind.length; t += 3)
    {
        const i0 = ind[t], i1 = ind[t + 1], i2 = ind[t + 2];
        const v0 = [pos[i0 * 3], pos[i0 * 3 + 1], pos[i0 * 3 + 2]];
        const v1 = [pos[i1 * 3], pos[i1 * 3 + 1], pos[i1 * 3 + 2]];
        const v2 = [pos[i2 * 3], pos[i2 * 3 + 1], pos[i2 * 3 + 2]];

        const proj = v =>
        {
            const d = sub(v, camPos);
            const z = dot(d, fwd);
            if (z <= 0.1) return null;
            return [W * 0.5 + (dot(d, right) / z) * f, H * 0.52 - (dot(d, up) / z) * f, z];
        };

        const p0 = proj(v0), p1 = proj(v1), p2 = proj(v2);
        if (!p0 || !p1 || !p2) continue;

        const area = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0]);
        if (Math.abs(area) < 0.05) continue;

        const minX = Math.max(0, Math.floor(Math.min(p0[0], p1[0], p2[0])));
        const maxX = Math.min(W - 1, Math.ceil(Math.max(p0[0], p1[0], p2[0])));
        const minY = Math.max(0, Math.floor(Math.min(p0[1], p1[1], p2[1])));
        const maxY = Math.min(H - 1, Math.ceil(Math.max(p0[1], p1[1], p2[1])));

        const fn = norm(cross(sub(v1, v0), sub(v2, v0)));
        const n0 = [nrm[i0 * 3], nrm[i0 * 3 + 1], nrm[i0 * 3 + 2]];
        const n1 = [nrm[i1 * 3], nrm[i1 * 3 + 1], nrm[i1 * 3 + 2]];
        const n2 = [nrm[i2 * 3], nrm[i2 * 3 + 1], nrm[i2 * 3 + 2]];

        const invA = 1.0 / area;
        for (let py = minY; py <= maxY; py++)
        {
            for (let px = minX; px <= maxX; px++)
            {
                const sx = px + 0.5, sy = py + 0.5;
                const w0 = ((p1[0] - sx) * (p2[1] - sy) - (p1[1] - sy) * (p2[0] - sx)) * invA;
                const w1 = ((p2[0] - sx) * (p0[1] - sy) - (p2[1] - sy) * (p0[0] - sx)) * invA;
                const w2 = 1.0 - w0 - w1;
                if (w0 < -1e-4 || w1 < -1e-4 || w2 < -1e-4) continue;

                const z = w0 * p0[2] + w1 * p1[2] + w2 * p2[2];
                const pi = py * W + px;
                if (z >= zbuf[pi]) continue;
                zbuf[pi] = z;

                let nx = (w0 * n0[0] + w1 * n1[0] + w2 * n2[0]) * 0.68 + fn[0] * 0.32;
                let ny = (w0 * n0[1] + w1 * n1[1] + w2 * n2[1]) * 0.68 + fn[1] * 0.32;
                let nz = (w0 * n0[2] + w1 * n1[2] + w2 * n2[2]) * 0.68 + fn[2] * 0.32;
                const nl = Math.hypot(nx, ny, nz) || 1;
                nx /= nl; ny /= nl; nz /= nl;

                const ar = Math.pow(Math.max(0.01, w0 * alb[i0 * 3] + w1 * alb[i1 * 3] + w2 * alb[i2 * 3]), 2.15);
                const ag = Math.pow(Math.max(0.01, w0 * alb[i0 * 3 + 1] + w1 * alb[i1 * 3 + 1] + w2 * alb[i2 * 3 + 1]), 2.15);
                const ab = Math.pow(Math.max(0.01, w0 * alb[i0 * 3 + 2] + w1 * alb[i1 * 3 + 2] + w2 * alb[i2 * 3 + 2]), 2.15);
                const ao = msk ? (w0 * msk[i0 * 4] + w1 * msk[i1 * 4] + w2 * msk[i2 * 4]) : 0.85;

                const ndl = Math.max(0, nx * sunDir[0] + ny * sunDir[1] + nz * sunDir[2]);
                const ndf = Math.max(0, nx * fillDir[0] + ny * fillDir[1] + nz * fillDir[2]);
                const hemi = 0.5 + 0.5 * ny;

                const lr = ar * (0.20 * hemi * ao + 1.65 * ndl * (0.35 + 0.65 * ao) + 0.30 * ndf * ao);
                const lg = ag * (0.22 * hemi * ao + 1.56 * ndl * (0.35 + 0.65 * ao) + 0.32 * ndf * ao);
                const lb = ab * (0.26 * hemi * ao + 1.40 * ndl * (0.35 + 0.65 * ao) + 0.38 * ndf * ao);

                const idx = pi * 4;
                rgba[idx] = Math.round(Math.pow(acesk(lr * 1.05), 1 / 2.2) * 255);
                rgba[idx + 1] = Math.round(Math.pow(acesk(lg * 1.05), 1 / 2.2) * 255);
                rgba[idx + 2] = Math.round(Math.pow(acesk(lb * 1.05), 1 / 2.2) * 255);
                rgba[idx + 3] = 255;
            }
        }
    }

    // Label banner at bottom-left
    for (let y = H - 30; y < H; y++)
    {
        for (let x = 0; x < W; x++)
        {
            const idx = (y * W + x) * 4;
            rgba[idx] = Math.round(rgba[idx] * 0.32);
            rgba[idx + 1] = Math.round(rgba[idx + 1] * 0.32);
            rgba[idx + 2] = Math.round(rgba[idx + 2] * 0.32);
        }
    }
    drawText(rgba, W, H, 12, H - 22, label, 2, [239, 244, 207]);
    return rgba;
}

const SHOWCASE = [
    { id: 'plain', label: '01 PLAIN OUTLINER BASE', tone: 'granite' },
    { id: 'cracked_monolith', label: '02 CRACKED MONOLITH', tone: 'granite' },
    { id: 'onion_exfoliation', label: '03 ONION-SKIN PEEL', tone: 'sandstone' },
    { id: 'thermal_90_fin', label: '04 THERMAL 90 CRAZING', tone: 'redrock' },
    { id: 'basic_weathering', label: '05 BASIC WEATHERING', tone: 'sandstone' },
    { id: 'karst_tafoni_karren', label: '06 KARST TAFONI + KARREN', tone: 'limestone' }
];

const TILE_W = 480, TILE_H = 340, COLS = 3, ROWS = 2, HDR = 44;
const SHEET_W = TILE_W * COLS, SHEET_H = HDR + TILE_H * ROWS;
const sheet = new Uint8Array(SHEET_W * SHEET_H * 4);
for (let i = 0; i < SHEET_W * SHEET_H; i++)
{
    sheet[i * 4] = 15; sheet[i * 4 + 1] = 17; sheet[i * 4 + 2] = 21; sheet[i * 4 + 3] = 255;
}
drawText(sheet, SHEET_W, SHEET_H, 18, 14, 'ROCKFORMATION 2.0 - DEDICATED WEATHERING & EROSION LAYER STACK (OUTLINER UNCHANGED)', 2, [252, 211, 77]);

for (let idx = 0; idx < SHOWCASE.length; idx++)
{
    const item = SHOWCASE[idx];
    const doc = createDefaultRock2Document('stack-cliff-outcrop');
    doc.layers = [
        createRock2Layer('big_boulder', {
            name: 'Hero Monolith Boulder',
            params: { width: 5.4, height: 4.8, length: 5.0, stoneTone: item.tone, seed: 2104 }
        })
    ];
    const preset = getRock2WeatheringPreset(item.id);
    doc.weatheringPresetId = preset.id;
    doc.weatheringStack = buildRock2WeatheringPresetLayers(preset.id);
    doc.weatheringSim = createDefaultRock2WeatheringSim({
        climate: preset.climate,
        ...(preset.simOverrides || {})
    });
    stepRock2WeatheringSimulation(doc.weatheringSim, 0);

    const compiled = compileRock2Stack(doc);
    const { mesh, sdfStats } = bakeRock2StackQefMesh(compiled, { resolution: 84, taubinPasses: 1 });
    console.log(`[${idx + 1}/6] ${item.id.padEnd(20)} outliner=${doc.layers.length} wthLayers=${doc.weatheringStack.length} tris=${sdfStats.triangles} (${sdfStats.bakeMs}ms)`);

    const tile = renderMeshTile(mesh, compiled.bounds, TILE_W, TILE_H, item.label);
    const colIdx = idx % COLS;
    const rowIdx = Math.floor(idx / COLS);
    const ox = colIdx * TILE_W;
    const oy = HDR + rowIdx * TILE_H;
    for (let y = 0; y < TILE_H; y++)
    {
        const srcRow = y * TILE_W * 4;
        const dstRow = ((oy + y) * SHEET_W + ox) * 4;
        sheet.set(tile.subarray(srcRow, srcRow + TILE_W * 4), dstRow);
    }
}

const outPath = path.join(PROOFS_DIR, 'rock2_weathering_proof_sheet.png');
fs.writeFileSync(outPath, EncodePngRGBA(SHEET_W, SHEET_H, sheet));
console.log(`\nSaved 3x2 RockFormation 2.0 Weathering Proof Sheet -> ${outPath}`);

// Also render a dedicated 2x2 360° Global Multi-Angle + Multi-Rock Onion-Skin Exfoliation Proof!
{
    const docDome = createDefaultRock2Document('stack-cliff-outcrop');
    docDome.layers = [
        createRock2Layer('smooth_rock', {
            name: 'Granite Exfoliation Dome',
            params: { width: 5.8, height: 4.9, length: 5.4, stoneTone: 'granite', seed: 4107 }
        })
    ];
    const preset = getRock2WeatheringPreset('onion_exfoliation');
    docDome.weatheringPresetId = preset.id;
    docDome.weatheringStack = buildRock2WeatheringPresetLayers(preset.id);
    docDome.weatheringSim = createDefaultRock2WeatheringSim({ climate: preset.climate, ...(preset.simOverrides || {}) });
    stepRock2WeatheringSimulation(docDome.weatheringSim, 0);

    const compDome = compileRock2Stack(docDome);
    const { mesh: meshDome, sdfStats: stDome } = bakeRock2StackQefMesh(compDome, { resolution: 92, taubinPasses: 1 });
    console.log(`[360 Dome] tris=${stDome.triangles} (${stDome.bakeMs}ms)`);

    // Multi-rock outcrop with 3 distinct granite boulders
    const docMulti = createDefaultRock2Document('stack-cliff-outcrop');
    docMulti.layers = [
        createRock2Layer('smooth_rock', {
            name: 'Main Dome',
            params: { width: 5.2, height: 4.5, length: 4.8, posX: -1.4, posY: 0, posZ: -0.4, stoneTone: 'granite', seed: 4107 }
        }),
        createRock2Layer('big_boulder', {
            name: 'Flank Boulder',
            combineMode: 'smooth_union',
            blendRadius: 0.35,
            params: { width: 3.8, height: 3.3, length: 3.6, posX: 2.3, posY: 0, posZ: 1.2, stoneTone: 'sandstone', seed: 2219 }
        }),
        createRock2Layer('smooth_rock', {
            name: 'Rear Tor',
            combineMode: 'union',
            params: { width: 3.4, height: 3.9, length: 3.2, posX: 1.1, posY: 0, posZ: -2.5, stoneTone: 'granite', seed: 5309 }
        })
    ];
    docMulti.weatheringPresetId = preset.id;
    docMulti.weatheringStack = buildRock2WeatheringPresetLayers(preset.id);
    docMulti.weatheringSim = createDefaultRock2WeatheringSim({ climate: preset.climate, ...(preset.simOverrides || {}) });
    stepRock2WeatheringSimulation(docMulti.weatheringSim, 0);

    const compMulti = compileRock2Stack(docMulti);
    const { mesh: meshMulti, sdfStats: stMulti } = bakeRock2StackQefMesh(compMulti, { resolution: 92, taubinPasses: 1 });
    console.log(`[360 Multi-Rock] tris=${stMulti.triangles} (${stMulti.bakeMs}ms)`);

    const OW = 520, OH = 380, OHDR = 44;
    const SW = OW * 2, SH = OHDR + OH * 2;
    const osheet = new Uint8Array(SW * SH * 4);
    for (let i = 0; i < SW * SH; i++)
    {
        osheet[i * 4] = 15; osheet[i * 4 + 1] = 17; osheet[i * 4 + 2] = 21; osheet[i * 4 + 3] = 255;
    }
    drawText(osheet, SW, SH, 18, 14, '360 GLOBAL ORGANIC ONION-SKIN EXFOLIATION - ALL SIDES + MULTI-ROCK', 2, [252, 211, 77]);

    const views = [
        { mesh: meshDome, bounds: compDome.bounds, az: 38, pitch: 0.34, label: '01 FRONT-RIGHT 38 DEG' },
        { mesh: meshDome, bounds: compDome.bounds, az: 218, pitch: 0.34, label: '02 BACK-LEFT 218 DEG 180 OPPOSITE' },
        { mesh: meshDome, bounds: compDome.bounds, az: 128, pitch: 0.42, label: '03 SIDE-CROWN 128 DEG' },
        { mesh: meshMulti, bounds: compMulti.bounds, az: 32, pitch: 0.38, label: '04 MULTI-ROCK 3-BOULDER OUTCROP' }
    ];

    for (let vi = 0; vi < views.length; vi++)
    {
        const v = views[vi];
        const tile = renderMeshTile(v.mesh, v.bounds, OW, OH, v.label, v.az, v.pitch);
        const cx = (vi % 2) * OW;
        const cy = OHDR + Math.floor(vi / 2) * OH;
        for (let y = 0; y < OH; y++)
        {
            osheet.set(tile.subarray(y * OW * 4, (y + 1) * OW * 4), ((cy + y) * SW + cx) * 4);
        }
    }

    const onionPath = path.join(PROOFS_DIR, 'rock2_onion_peel_360_proof.png');
    fs.writeFileSync(onionPath, EncodePngRGBA(SW, SH, osheet));
    console.log(`Saved 2x2 360° Onion-Skin Exfoliation Proof -> ${onionPath}`);
}
