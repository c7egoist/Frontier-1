/*==========================================================================================================================================
                                         RENDERLANDFORMPROOFS.MJS — 12-LANDFORM 3D VISUAL PROOF GENERATOR
==========================================================================================================================================*/
/**
 * Renders genuine 3D perspective shaded visual proofs of ALL 12 Core Full-Scale Geological Landforms
 * directly from the real Pure-SDF engine (`WorldMask2D` + `EvaluateTerrainRegion` + `ExtractRegionTriangleMesh`)
 * using the exact same ACES filmic dark-studio lighting & normal model as `TerrainOceanViewport.js`.
 *
 * Outputs:
 *   - Experimental/TerrainWorldEditor/Proofs/01_mountains.png .. 12_hills.png (individual 640x400 renders)
 *   - Experimental/TerrainWorldEditor/Proofs/landforms_12_proof_sheet.png     (1920x1200 labeled 4x3 contact sheet)
 */

import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';

import { WorldMask2D } from './Engine/WorldMask2D.js';
import {
    CORE_12_LANDFORMS,
    CreateTerrainLayer,
    EvaluateTerrainRegion,
    ExtractRegionTriangleMesh
} from './Engine/TerrainLayerStack.js';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const OutDir = path.join(__dirname, 'Proofs');
fs.mkdirSync(OutDir, { recursive: true });

/*==========================================================================================================================================
                                             MINIMAL ZERO-DEP RGBA -> PNG ENCODER
==========================================================================================================================================*/
const CRC_TABLE = new Uint32Array(256);
for (let N = 0; N < 256; ++N)
{
    let C = N;
    for (let K = 0; K < 8; ++K) C = (C & 1) ? (0xedb88320 ^ (C >>> 1)) : (C >>> 1);
    CRC_TABLE[N] = C >>> 0;
}
function Crc32(Buf)
{
    let C = 0xffffffff;
    for (let I = 0; I < Buf.length; ++I) C = CRC_TABLE[(C ^ Buf[I]) & 0xff] ^ (C >>> 8);
    return (C ^ 0xffffffff) >>> 0;
}
function MakeChunk(Type, Data)
{
    const Len = Data.length;
    const Out = Buffer.alloc(12 + Len);
    Out.writeUInt32BE(Len, 0);
    Out.write(Type, 4, 4, 'ascii');
    Data.copy(Out, 8);
    Out.writeUInt32BE(Crc32(Out.subarray(4, 8 + Len)), 8 + Len);
    return Out;
}
function EncodePngRgba(Rgba, Width, Height)
{
    const Stride = Width * 4;
    const Raw = Buffer.alloc((Stride + 1) * Height);
    for (let Y = 0; Y < Height; ++Y)
    {
        const RowOff = Y * (Stride + 1);
        Raw[RowOff] = 0; // filter None
        const SrcOff = Y * Stride;
        for (let I = 0; I < Stride; ++I) Raw[RowOff + 1 + I] = Rgba[SrcOff + I];
    }
    const Ihdr = Buffer.alloc(13);
    Ihdr.writeUInt32BE(Width, 0);
    Ihdr.writeUInt32BE(Height, 4);
    Ihdr[8] = 8; // bit depth
    Ihdr[9] = 6; // RGBA
    const Idat = zlib.deflateSync(Raw, { level: 6 });
    return Buffer.concat([
        Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
        MakeChunk('IHDR', Ihdr),
        MakeChunk('IDAT', Idat),
        MakeChunk('IEND', Buffer.alloc(0))
    ]);
}

/*==========================================================================================================================================
                                             TINY 5x7 BITMAP FONT FOR CRISP LABELS
==========================================================================================================================================*/
const FONT_5X7 = {
    '0': ['01110','10001','10011','10101','11001','10001','01110'],
    '1': ['00100','01100','00100','00100','00100','00100','01110'],
    '2': ['01110','10001','00001','00110','01000','10000','11111'],
    '3': ['11110','00001','00001','01110','00001','00001','11110'],
    '4': ['00010','00110','01010','10010','11111','00010','00010'],
    '5': ['11111','10000','11110','00001','00001','10001','01110'],
    '6': ['01110','10000','11110','10001','10001','10001','01110'],
    '7': ['11111','00001','00010','00100','01000','01000','01000'],
    '8': ['01110','10001','10001','01110','10001','10001','01110'],
    '9': ['01110','10001','10001','01111','00001','00010','01100'],
    'A': ['01110','10001','10001','11111','10001','10001','10001'],
    'B': ['11110','10001','10001','11110','10001','10001','11110'],
    'C': ['01110','10001','10000','10000','10000','10001','01110'],
    'D': ['11100','10010','10001','10001','10001','10010','11100'],
    'E': ['11111','10000','10000','11110','10000','10000','11111'],
    'F': ['11111','10000','10000','11110','10000','10000','10000'],
    'G': ['01110','10001','10000','10111','10001','10001','01110'],
    'H': ['10001','10001','10001','11111','10001','10001','10001'],
    'I': ['01110','00100','00100','00100','00100','00100','01110'],
    'J': ['00111','00010','00010','00010','00010','10010','01100'],
    'K': ['10001','10010','10100','11000','10100','10010','10001'],
    'L': ['10000','10000','10000','10000','10000','10000','11111'],
    'M': ['10001','11011','10101','10001','10001','10001','10001'],
    'N': ['10001','11001','10101','10011','10001','10001','10001'],
    'O': ['01110','10001','10001','10001','10001','10001','01110'],
    'P': ['11110','10001','10001','11110','10000','10000','10000'],
    'Q': ['01110','10001','10001','10001','10101','10010','01101'],
    'R': ['11110','10001','10001','11110','10100','10010','10001'],
    'S': ['01111','10000','10000','01110','00001','00001','11110'],
    'T': ['11111','00100','00100','00100','00100','00100','00100'],
    'U': ['10001','10001','10001','10001','10001','10001','01110'],
    'V': ['10001','10001','10001','10001','10001','01010','00100'],
    'W': ['10001','10001','10001','10001','10101','11011','10001'],
    'X': ['10001','10001','01010','00100','01010','10001','10001'],
    'Y': ['10001','10001','01010','00100','00100','00100','00100'],
    'Z': ['11111','00001','00010','00100','01000','10000','11111'],
    ' ': ['00000','00000','00000','00000','00000','00000','00000'],
    '.': ['00000','00000','00000','00000','00000','01100','01100'],
    '-': ['00000','00000','00000','11111','00000','00000','00000'],
    ':': ['00000','00100','00100','00000','00100','00100','00000'],
    '+': ['00000','00100','00100','11111','00100','00100','00000'],
    '(': ['00010','00100','01000','01000','01000','00100','00010'],
    ')': ['01000','00100','00010','00010','00010','00100','01000'],
    '/': ['00001','00010','00100','00100','01000','10000','00000'],
    '·': ['00000','00000','00100','00100','00000','00000','00000']
};

function DrawText(Buf, W, H, Text, StartX, StartY, Scale, R, G, B, A = 255)
{
    const Str = String(Text).toUpperCase();
    let CurX = StartX;
    for (let I = 0; I < Str.length; ++I)
    {
        const Glyph = FONT_5X7[Str[I]] || FONT_5X7[' '];
        for (let Gy = 0; Gy < 7; ++Gy)
        {
            const Row = Glyph[Gy];
            for (let Gx = 0; Gx < 5; ++Gx)
            {
                if (Row[Gx] !== '1') continue;
                for (let Sy = 0; Sy < Scale; ++Sy)
                {
                    const Py = StartY + Gy * Scale + Sy;
                    if (Py < 0 || Py >= H) continue;
                    for (let Sx = 0; Sx < Scale; ++Sx)
                    {
                        const Px = CurX + Gx * Scale + Sx;
                        if (Px < 0 || Px >= W) continue;
                        const Off = (Py * W + Px) * 4;
                        const Al = A / 255.0;
                        Buf[Off]     = Math.round(Buf[Off]     * (1 - Al) + R * Al);
                        Buf[Off + 1] = Math.round(Buf[Off + 1] * (1 - Al) + G * Al);
                        Buf[Off + 2] = Math.round(Buf[Off + 2] * (1 - Al) + B * Al);
                        Buf[Off + 3] = 255;
                    }
                }
            }
        }
        CurX += 6 * Scale;
    }
}

function FillRectAlpha(Buf, W, H, X0, Y0, Rw, Rh, R, G, B, A)
{
    const Al = A / 255.0;
    const X1 = Math.min(W, X0 + Rw), Y1 = Math.min(H, Y0 + Rh);
    for (let Y = Math.max(0, Y0); Y < Y1; ++Y)
    {
        for (let X = Math.max(0, X0); X < X1; ++X)
        {
            const Off = (Y * W + X) * 4;
            Buf[Off]     = Math.round(Buf[Off]     * (1 - Al) + R * Al);
            Buf[Off + 1] = Math.round(Buf[Off + 1] * (1 - Al) + G * Al);
            Buf[Off + 2] = Math.round(Buf[Off + 2] * (1 - Al) + B * Al);
            Buf[Off + 3] = 255;
        }
    }
}

/*==========================================================================================================================================
                                    PERSPECTIVE 3D Z-BUFFER RENDERER (MATCHING TERRAINOCEANVIEWPORT)
==========================================================================================================================================*/
function AcesTone(X)
{
    const V = Math.max(0.0, X);
    const M = (V * (2.51 * V + 0.03)) / (V * (2.43 * V + 0.59) + 0.14);
    return Math.min(1.0, Math.max(0.0, M));
}
function LinearToSrgb8(X)
{
    return Math.round(Math.pow(AcesTone(X * 1.48), 1.0 / 2.2) * 255);
}

function RenderMeshPerspective(Mesh, Width, Height, CamPos, Target, SunDir, Exposure = 1.12)
{
    const Rgba = new Uint8Array(Width * Height * 4);
    const ZBuf = new Float32Array(Width * Height);
    ZBuf.fill(1e9);

    // Camera basis
    let Fx = Target[0] - CamPos[0], Fy = Target[1] - CamPos[1], Fz = Target[2] - CamPos[2];
    const Fl = Math.hypot(Fx, Fy, Fz) || 1;
    Fx /= Fl; Fy /= Fl; Fz /= Fl;

    // Right = normalize(cross(Fwd, Up(0,1,0)))
    let Rx = -Fz, Ry = 0, Rz = Fx;
    const Rl = Math.hypot(Rx, Rz) || 1;
    Rx /= Rl; Rz /= Rl;

    // Up = cross(Right, Fwd)
    const Ux = Ry * Fz - Rz * Fy;
    const Uy = Rz * Fx - Rx * Fz;
    const Uz = Rx * Fy - Ry * Fx;

    const FovRad = 40 * Math.PI / 180;
    const TanHalf = Math.tan(FovRad * 0.5);
    const Aspect = Width / Height;
    const Sl = Math.hypot(SunDir[0], SunDir[1], SunDir[2]) || 1;
    const Sx = SunDir[0] / Sl, Sy = SunDir[1] / Sl, Sz = SunDir[2] / Sl;
    const Bdl = Math.hypot(-Sx, 0.25, -Sz) || 1;
    const Bx = -Sx / Bdl, By = 0.25 / Bdl, Bz = -Sz / Bdl;

    // 1. Background Studio Sky Gradient + Subtle Horizon Glow
    for (let Y = 0; Y < Height; ++Y)
    {
        const NdcY = 1.0 - (Y + 0.5) / Height * 2.0;
        const RdY = Fy + NdcY * TanHalf * Uy;
        const T = RdY >= 0 ? Math.pow(Math.min(1, RdY), 0.52) : Math.pow(Math.min(1, -RdY), 0.45);
        const Sr = RdY >= 0 ? (0.048 * (1 - T) + 0.015 * T) : (0.036 * (1 - T) + 0.008 * T);
        const Sg = RdY >= 0 ? (0.068 * (1 - T) + 0.024 * T) : (0.048 * (1 - T) + 0.012 * T);
        const Sb = RdY >= 0 ? (0.095 * (1 - T) + 0.040 * T) : (0.066 * (1 - T) + 0.018 * T);
        const C8R = LinearToSrgb8(Sr * Exposure);
        const C8G = LinearToSrgb8(Sg * Exposure);
        const C8B = LinearToSrgb8(Sb * Exposure);
        const RowOff = Y * Width * 4;
        for (let X = 0; X < Width; ++X)
        {
            const O = RowOff + X * 4;
            Rgba[O] = C8R; Rgba[O + 1] = C8G; Rgba[O + 2] = C8B; Rgba[O + 3] = 255;
        }
    }

    // 2. Transform vertices to screen space
    const Pos = Mesh.positions;
    const Norm = Mesh.normals;
    const Col = Mesh.colors;
    const Idx = Mesh.indices;
    const VCount = Pos.length / 3;
    const SxArr = new Float32Array(VCount);
    const SyArr = new Float32Array(VCount);
    const DepthArr = new Float32Array(VCount);

    const HalfW = Width * 0.5, HalfH = Height * 0.5;
    const ScaleX = HalfW / (Aspect * TanHalf);
    const ScaleY = HalfH / TanHalf;

    for (let I = 0; I < VCount; ++I)
    {
        const P3 = I * 3;
        const Dx = Pos[P3] - CamPos[0];
        const Dy = Pos[P3 + 1] - CamPos[1];
        const Dz = Pos[P3 + 2] - CamPos[2];
        const CamZ = Dx * Fx + Dy * Fy + Dz * Fz;
        DepthArr[I] = CamZ;
        if (CamZ > 1.0)
        {
            const CamX = Dx * Rx + Dy * Ry + Dz * Rz;
            const CamY = Dx * Ux + Dy * Uy + Dz * Uz;
            SxArr[I] = HalfW + (CamX / CamZ) * ScaleX;
            SyArr[I] = HalfH - (CamY / CamZ) * ScaleY;
        }
    }

    // 3. Rasterize triangles with exact TerrainOceanViewport micro-faceted ACES shading!
    for (let T = 0; T < Idx.length; T += 3)
    {
        const I0 = Idx[T], I1 = Idx[T + 1], I2 = Idx[T + 2];
        const Z0 = DepthArr[I0], Z1 = DepthArr[I1], Z2 = DepthArr[I2];
        if (Z0 <= 1.0 || Z1 <= 1.0 || Z2 <= 1.0) continue;

        const X0 = SxArr[I0], Y0 = SyArr[I0];
        const X1 = SxArr[I1], Y1 = SyArr[I1];
        const X2 = SxArr[I2], Y2 = SyArr[I2];

        const Area = (X1 - X0) * (Y2 - Y0) - (Y1 - Y0) * (X2 - X0);
        if (Math.abs(Area) < 0.01) continue;
        const InvArea = 1.0 / Area;

        const MinX = Math.max(0, Math.floor(Math.min(X0, X1, X2)));
        const MaxX = Math.min(Width - 1, Math.ceil(Math.max(X0, X1, X2)));
        const MinY = Math.max(0, Math.floor(Math.min(Y0, Y1, Y2)));
        const MaxY = Math.min(Height - 1, Math.ceil(Math.max(Y0, Y1, Y2)));
        if (MinX > MaxX || MinY > MaxY) continue;

        // Compute flat face normal for crisp TerrainOceanViewport micro-faceted mix(vNormal, faceN, 0.42)!
        const P0 = I0 * 3, P1 = I1 * 3, P2 = I2 * 3;
        const E1x = Pos[P1] - Pos[P0], E1y = Pos[P1 + 1] - Pos[P0 + 1], E1z = Pos[P1 + 2] - Pos[P0 + 2];
        const E2x = Pos[P2] - Pos[P0], E2y = Pos[P2 + 1] - Pos[P0 + 1], E2z = Pos[P2 + 2] - Pos[P0 + 2];
        let Fnx = E1y * E2z - E1z * E2y;
        let Fny = E1z * E2x - E1x * E2z;
        let Fnz = E1x * E2y - E1y * E2x;
        const Fnl = Math.hypot(Fnx, Fny, Fnz) || 1.0;
        Fnx /= Fnl; Fny /= Fnl; Fnz /= Fnl;
        if (Fnx * Norm[P0] + Fny * Norm[P0 + 1] + Fnz * Norm[P0 + 2] < 0)
        {
            Fnx = -Fnx; Fny = -Fny; Fnz = -Fnz;
        }

        const N0x = Norm[P0], N0y = Norm[P0 + 1], N0z = Norm[P0 + 2];
        const N1x = Norm[P1], N1y = Norm[P1 + 1], N1z = Norm[P1 + 2];
        const N2x = Norm[P2], N2y = Norm[P2 + 1], N2z = Norm[P2 + 2];
        const C0r = Col[P0], C0g = Col[P0 + 1], C0b = Col[P0 + 2];
        const C1r = Col[P1], C1g = Col[P1 + 1], C1b = Col[P1 + 2];
        const C2r = Col[P2], C2g = Col[P2 + 1], C2b = Col[P2 + 2];

        for (let Py = MinY; Py <= MaxY; ++Py)
        {
            const Pcy = Py + 0.5;
            const RowOff = Py * Width;
            for (let Px = MinX; Px <= MaxX; ++Px)
            {
                const Pcx = Px + 0.5;
                const W0 = ((X1 - Pcx) * (Y2 - Pcy) - (Y1 - Pcy) * (X2 - Pcx)) * InvArea;
                const W1 = ((X2 - Pcx) * (Y0 - Pcy) - (Y2 - Pcy) * (X0 - Pcx)) * InvArea;
                const W2 = 1.0 - W0 - W1;
                if (W0 < -1e-4 || W1 < -1e-4 || W2 < -1e-4) continue;

                const Depth = W0 * Z0 + W1 * Z1 + W2 * Z2;
                const ZIdx = RowOff + Px;
                if (Depth >= ZBuf[ZIdx]) continue;
                ZBuf[ZIdx] = Depth;

                // Interpolated + micro-faceted normal
                let Nx = (W0 * N0x + W1 * N1x + W2 * N2x) * 0.58 + Fnx * 0.42;
                let Ny = (W0 * N0y + W1 * N1y + W2 * N2y) * 0.58 + Fny * 0.42;
                let Nz = (W0 * N0z + W1 * N1z + W2 * N2z) * 0.58 + Fnz * 0.42;
                const Nl = Math.hypot(Nx, Ny, Nz) || 1.0;
                Nx /= Nl; Ny /= Nl; Nz /= Nl;

                const Ar = W0 * C0r + W1 * C1r + W2 * C2r;
                const Ag = W0 * C0g + W1 * C1g + W2 * C2g;
                const Ab = W0 * C0b + W1 * C1b + W2 * C2b;

                const Ndl = Math.max(0.0, Nx * Sx + Ny * Sy + Nz * Sz);
                const Rim = Math.max(0.0, Nx * Bx + Ny * By + Nz * Bz) * 0.18;
                const AmbT = Ny * 0.5 + 0.5;
                const AmbR = 0.075 * (1 - AmbT) + 0.21 * AmbT;
                const AmbG = 0.088 * (1 - AmbT) + 0.25 * AmbT;
                const AmbB = 0.115 * (1 - AmbT) + 0.32 * AmbT;
                const SlopeAO = 0.78 + 0.22 * Math.min(1.0, Math.max(0.0, Ny * 0.65 + 0.35));

                let Lr = Ar * (AmbR + 1.38 * Ndl + 0.38 * Rim) * SlopeAO;
                let Lg = Ag * (AmbG + 1.26 * Ndl + 0.46 * Rim) * SlopeAO;
                let Lb = Ab * (AmbB + 1.10 * Ndl + 0.58 * Rim) * SlopeAO;

                // Subtle atmospheric depth perspective haze
                const Fog = Math.min(0.42, Math.max(0.0, (Depth - 1450) / 2600));
                Lr = Lr * (1 - Fog) + 0.045 * Fog;
                Lg = Lg * (1 - Fog) + 0.064 * Fog;
                Lb = Lb * (1 - Fog) + 0.092 * Fog;

                const OutO = ZIdx * 4;
                Rgba[OutO]     = LinearToSrgb8(Lr * Exposure);
                Rgba[OutO + 1] = LinearToSrgb8(Lg * Exposure);
                Rgba[OutO + 2] = LinearToSrgb8(Lb * Exposure);
                Rgba[OutO + 3] = 255;
            }
        }
    }

    return Rgba;
}

/*==========================================================================================================================================
                                             RENDER ALL 12 CORE LANDFORMS + CONTACT SHEET
==========================================================================================================================================*/
const TileW = 480, TileH = 300;
const Cols = 4, Rows = 3;
const HeaderH = 54;
const SheetW = TileW * Cols;
const SheetH = HeaderH + TileH * Rows;
const SheetRgba = new Uint8Array(SheetW * SheetH * 4);

// Dark studio background for contact sheet
FillRectAlpha(SheetRgba, SheetW, SheetH, 0, 0, SheetW, SheetH, 12, 13, 16, 255);
DrawText(SheetRgba, SheetW, SheetH, 'FRONTIER SDF TERRAIN STUDIO  -  12 FULL-SCALE PURE-SDF LANDFORM PROOFS', 24, 18, 2, 239, 244, 207, 255);

const SummaryRows = [];

for (let I = 0; I < CORE_12_LANDFORMS.length; ++I)
{
    const Spec = CORE_12_LANDFORMS[I];
    const T0 = Date.now();
    const World = new WorldMask2D();
    const Mask = World.addMaskLayer({ id: `mask-${Spec.id}`, name: Spec.name });
    // Full crisp square plateau mask spanning -740..+740 m
    World.paintPolygonMeters(Mask, [[-740, -740], [740, -740], [740, 740], [-740, 740]], false, 0.0, 101 + I * 37);

    const Layer = CreateTerrainLayer('landform_primitive', {
        name: Spec.name,
        archetype: Spec.id,
        coverageMode: 'full_terrain',
        combine: 'replace',
        azimuthDeg: Spec.id === 'cliffs' ? 18 : Spec.id === 'dunes' ? 32 : 24,
        seed: 2011 + I * 317,
        falloff: { mode: 'none', distance: 80, edgeFloor: 1.0 }
    });

    const Region = World.addTerrainRegion({
        id: `proof-${Spec.id}`,
        name: Spec.name,
        maskLayerId: Mask.id,
        bounds: { x: -750, z: -750, width: 1500, depth: 1500 },
        resolution: 184,
        baseElevation: 4.0,
        slabThickness: 28.0,
        shorelineBevel: 0.0,
        maxRelief: 360.0,
        stack: [Layer]
    });

    EvaluateTerrainRegion(World, Region);
    const Mesh = ExtractRegionTriangleMesh(World, Region, { includeUnderside: true });

    // Tailor camera elevation & sun grazing angle slightly per archetype so relief & silhouettes read at peak drama!
    const LowSun = (Spec.id === 'dunes' || Spec.id === 'grasslands' || Spec.id === 'hills' || Spec.id === 'craters');
    const CamPos = Spec.id === 'cliffs'
        ? [1180, 560, -1380]
        : Spec.id === 'canyons' || Spec.id === 'valleys'
            ? [1120, 780, 1260]
            : Spec.id === 'craters'
                ? [1080, 920, 1120]
                : [1220, 680, 1220];
    const Target = [0, Spec.id === 'grasslands' ? 28 : 85, 0];
    const SunDir = LowSun ? [-0.82, 0.34, 0.45] : [-0.68, 0.56, 0.48];

    const Img = RenderMeshPerspective(Mesh, TileW, TileH, CamPos, Target, SunDir, 1.15);

    // Crisp bottom label bar on each tile
    const NumStr = String(I + 1).padStart(2, '0');
    const Label = `${NumStr}  ${Spec.name}`;
    const Meta = `H:${Math.round(Region.runtime.maxHeight)}M  TRI:${Math.round(Mesh.triangleCount / 1000)}K${Mesh.volumetric3DBrickCount > 0 ? '  3D-OVH' : ''}`;
    FillRectAlpha(Img, TileW, TileH, 0, TileH - 34, TileW, 34, 10, 11, 14, 210);
    DrawText(Img, TileW, TileH, Label, 12, TileH - 25, 2, 239, 244, 207, 255);
    DrawText(Img, TileW, TileH, Meta, TileW - Meta.length * 6 - 10, TileH - 20, 1, 168, 178, 192, 255);

    // Save individual PNG proof
    const FileName = `${NumStr}_${Spec.id}.png`;
    fs.writeFileSync(path.join(OutDir, FileName), EncodePngRgba(Img, TileW, TileH));

    // Composite into 4x3 Contact Sheet
    const Col = I % Cols;
    const Row = Math.floor(I / Cols);
    const DstX0 = Col * TileW;
    const DstY0 = HeaderH + Row * TileH;
    for (let Y = 0; Y < TileH; ++Y)
    {
        const SrcOff = Y * TileW * 4;
        const DstOff = ((DstY0 + Y) * SheetW + DstX0) * 4;
        SheetRgba.set(Img.subarray(SrcOff, SrcOff + TileW * 4), DstOff);
    }

    const Elapsed = Date.now() - T0;
    SummaryRows.push({
        idx: NumStr, id: Spec.id, name: Spec.name,
        maxH: Math.round(Region.runtime.maxHeight),
        tris: Mesh.triangleCount,
        vol3D: Mesh.volumetric3DBrickCount,
        ms: Elapsed,
        file: FileName
    });
    console.log(`[${NumStr}/12] ${Spec.name.padEnd(15)} maxH=${String(Math.round(Region.runtime.maxHeight)).padStart(3)}m  tris=${String(Mesh.triangleCount).padStart(6)}  3D-bricks=${Mesh.volumetric3DBrickCount}  (${Elapsed}ms)`);
}

// Draw clean thin grid dividers on contact sheet
for (let C = 1; C < Cols; ++C) FillRectAlpha(SheetRgba, SheetW, SheetH, C * TileW - 1, HeaderH, 2, SheetH - HeaderH, 38, 42, 48, 255);
for (let R = 0; R < Rows; ++R) FillRectAlpha(SheetRgba, SheetW, SheetH, 0, HeaderH + R * TileH, SheetW, 2, 38, 42, 48, 255);

const SheetPath = path.join(OutDir, 'landforms_12_proof_sheet.png');
fs.writeFileSync(SheetPath, EncodePngRgba(SheetRgba, SheetW, SheetH));
console.log(`\nSaved 4x3 Visual Proof Sheet -> ${SheetPath}`);
