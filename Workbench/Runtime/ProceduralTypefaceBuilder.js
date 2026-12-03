/*============================================================================================================================================
                                                PROCEDURALTYPEFACEBUILDER.JS
============================================================================================================================================*/
// 🧩 Contiguous 96-byte (24-float) GPU primitive buffer & procedural 512x512 SDF/MSDF typeface sheet matching InstrumentPrimitiveBuffer.cpp

export const PrimitiveCategory = Object.freeze({
    RoundedBox:            0,
    SweptCircularArc:      1,
    PolarTickRing:         2,
    TaperedNeedle:         3,
    ChevronSignal:         4,
    QuadraticBezierCurve:  5,
    MsdfCharacter:         6,
    SegmentedMeter:        7,
    CollimatedReticle:     8,
    OscilloscopeStrip:     9,
    AuxiliaryCameraRegion: 10,
    ChassisThermalZone:    11,
});

export class InstrumentPrimitiveBuffer
{
    constructor(maxInstances = 2048)
    {
        this.maxInstances = maxInstances;
        this.floatData    = new Float32Array(maxInstances * 24);
        this.count        = 0;
        this.widthPx      = 1280;
        this.heightPx     = 720;
        this.clipStack    = [[0, 0, 1280, 720]];
    }

    configureSurface(widthPx, heightPx)
    {
        this.widthPx   = widthPx;
        this.heightPx  = heightPx;
        this.count     = 0;
        this.clipStack = [[0, 0, widthPx, heightPx]];
    }

    resetCycle()
    {
        this.count     = 0;
        this.clipStack = [[0, 0, this.widthPx, this.heightPx]];
    }

    pushClipRegion(minX, minY, maxX, maxY)
    {
        const cur = this.clipStack[this.clipStack.length - 1];
        this.clipStack.push([
            Math.max(cur[0], minX),
            Math.max(cur[1], minY),
            Math.min(cur[2], maxX),
            Math.min(cur[3], maxY),
        ]);
    }

    popClipRegion()
    {
        if (this.clipStack.length > 1) this.clipStack.pop();
    }

    appendRaw(
        cx, cy, hx, hy,
        pr, pg, pb, pa,
        sr, sg, sb, sa,
        p0x, p0y, p0z, p0w,
        p1x, p1y, p1z, p1w)
    {
        if (this.count >= this.maxInstances) return;
        const clip = this.clipStack[this.clipStack.length - 1];
        const base = this.count * 24;
        const d    = this.floatData;
        d[base + 0]  = cx;  d[base + 1]  = cy;  d[base + 2]  = hx;  d[base + 3]  = hy;
        d[base + 4]  = pr;  d[base + 5]  = pg;  d[base + 6]  = pb;  d[base + 7]  = pa;
        d[base + 8]  = sr;  d[base + 9]  = sg;  d[base + 10] = sb;  d[base + 11] = sa;
        d[base + 12] = p0x; d[base + 13] = p0y; d[base + 14] = p0z; d[base + 15] = p0w;
        d[base + 16] = p1x; d[base + 17] = p1y; d[base + 18] = p1z; d[base + 19] = p1w;
        d[base + 20] = clip[0]; d[base + 21] = clip[1]; d[base + 22] = clip[2]; d[base + 23] = clip[3];
        this.count++;
    }

    activeSubarray()
    {
        return this.floatData.subarray(0, this.count * 24);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                      PROCEDURAL 512x512 GEOMETRIC SDF TYPEFACE
//------------------------------------------------------------------------------------------------------------------------

function pointToSegmentDist(px, py, ax, ay, bx, by)
{
    const dx = bx - ax;
    const dy = by - ay;
    const t  = Math.max(0.0, Math.min(1.0, ((px - ax) * dx + (py - ay) * dy) / Math.max(dx * dx + dy * dy, 1.0e-6)));
    return Math.hypot((px - ax) - dx * t, (py - ay) - dy * t);
}

function appendArc(out, cx, cy, rx, ry, degStart, degEnd, steps = 10)
{
    const r0 = degStart * (Math.PI / 180.0);
    const r1 = degEnd * (Math.PI / 180.0);
    let px = cx + Math.cos(r0) * rx;
    let py = cy + Math.sin(r0) * ry;
    for (let i = 1; i <= steps; i++)
    {
        const t  = i / steps;
        const a  = r0 + (r1 - r0) * t;
        const nx = cx + Math.cos(a) * rx;
        const ny = cy + Math.sin(a) * ry;
        out.push([px, py, nx, ny]);
        px = nx;
        py = ny;
    }
}

function buildCharacterStrokes(rawChar)
{
    const strokes = [];
    const line = (ax, ay, bx, by) => strokes.push([ax, ay, bx, by]);
    const lower = (rawChar >= "a" && rawChar <= "z");
    const ch = lower ? rawChar.toUpperCase() : rawChar;

    const L = 0.22, R = 0.78, M = 0.50, T = 0.14, B = 0.86, H = 0.50;
    let adv = 0.66;

    switch (ch)
    {
        case "0": appendArc(strokes, M, H, 0.27, 0.36, 0, 360, 16); line(0.33, 0.72, 0.67, 0.28); break;
        case "1": line(0.33, 0.27, M, T); line(M, T, M, B); line(0.30, B, 0.70, B); adv = 0.56; break;
        case "2": appendArc(strokes, M, 0.33, 0.26, 0.19, 195, 395, 10); line(0.73, 0.43, L, B); line(L, B, R, B); break;
        case "3": appendArc(strokes, 0.48, 0.32, 0.25, 0.18, 200, 450, 10); appendArc(strokes, 0.48, 0.68, 0.27, 0.18, 270, 520, 10); break;
        case "4": line(0.64, B, 0.64, T); line(0.64, T, 0.20, 0.62); line(0.20, 0.62, 0.80, 0.62); break;
        case "5": line(0.74, T, 0.26, T); line(0.26, T, 0.24, 0.47); appendArc(strokes, 0.48, 0.65, 0.27, 0.21, 235, 505, 12); break;
        case "6": appendArc(strokes, M, 0.64, 0.26, 0.22, 0, 360, 14); appendArc(strokes, 0.52, 0.46, 0.28, 0.32, 175, 295, 8); break;
        case "7": line(L, T, R, T); line(R, T, 0.40, B); break;
        case "8": appendArc(strokes, M, 0.32, 0.23, 0.18, 0, 360, 12); appendArc(strokes, M, 0.67, 0.26, 0.19, 0, 360, 14); break;
        case "9": appendArc(strokes, M, 0.36, 0.26, 0.22, 0, 360, 14); appendArc(strokes, 0.48, 0.54, 0.28, 0.32, -5, 115, 8); break;
        case "A": line(0.20, B, M, T); line(M, T, 0.80, B); line(0.31, 0.63, 0.69, 0.63); break;
        case "B": line(0.24, T, 0.24, B); line(0.24, T, 0.52, T); line(0.24, H, 0.54, H); line(0.24, B, 0.54, B); appendArc(strokes, 0.52, 0.32, 0.22, 0.18, -90, 90, 8); appendArc(strokes, 0.54, 0.68, 0.23, 0.18, -90, 90, 8); break;
        case "C": appendArc(strokes, 0.53, H, 0.28, 0.36, 42, 318, 14); break;
        case "D": line(0.24, T, 0.24, B); line(0.24, T, 0.48, T); line(0.24, B, 0.48, B); appendArc(strokes, 0.48, H, 0.28, 0.36, -90, 90, 12); break;
        case "E": line(0.25, T, 0.25, B); line(0.25, T, 0.75, T); line(0.25, H, 0.66, H); line(0.25, B, 0.76, B); adv = 0.62; break;
        case "F": line(0.26, T, 0.26, B); line(0.26, T, 0.76, T); line(0.26, H, 0.66, H); adv = 0.58; break;
        case "G": appendArc(strokes, 0.52, H, 0.28, 0.36, 38, 330, 14); line(0.52, 0.52, 0.78, 0.52); line(0.78, 0.52, 0.78, 0.74); break;
        case "H": line(0.24, T, 0.24, B); line(0.76, T, 0.76, B); line(0.24, H, 0.76, H); break;
        case "I": line(M, T, M, B); line(0.34, T, 0.66, T); line(0.34, B, 0.66, B); adv = 0.44; break;
        case "J": line(0.68, T, 0.68, 0.66); appendArc(strokes, 0.46, 0.66, 0.22, 0.20, 0, 165, 9); adv = 0.56; break;
        case "K": line(0.25, T, 0.25, B); line(0.75, T, 0.28, 0.53); line(0.42, 0.43, 0.77, B); break;
        case "L": line(0.26, T, 0.26, B); line(0.26, B, 0.75, B); adv = 0.58; break;
        case "M": line(0.18, B, 0.18, T); line(0.18, T, M, 0.60); line(M, 0.60, 0.82, T); line(0.82, T, 0.82, B); adv = 0.76; break;
        case "N": line(0.23, B, 0.23, T); line(0.23, T, 0.77, B); line(0.77, B, 0.77, T); break;
        case "O": appendArc(strokes, M, H, 0.28, 0.36, 0, 360, 16); adv = 0.68; break;
        case "P": line(0.25, T, 0.25, B); line(0.25, T, 0.53, T); line(0.25, 0.53, 0.53, 0.53); appendArc(strokes, 0.53, 0.335, 0.23, 0.195, -90, 90, 9); adv = 0.62; break;
        case "Q": appendArc(strokes, M, H, 0.28, 0.36, 0, 360, 16); line(0.56, 0.64, 0.80, 0.88); adv = 0.70; break;
        case "R": line(0.25, T, 0.25, B); line(0.25, T, 0.53, T); line(0.25, 0.52, 0.53, 0.52); appendArc(strokes, 0.53, 0.33, 0.23, 0.19, -90, 90, 9); line(0.52, 0.52, 0.77, B); break;
        case "S": appendArc(strokes, M, 0.33, 0.25, 0.18, 145, 390, 10); appendArc(strokes, M, 0.67, 0.26, 0.19, -35, 205, 10); line(0.32, 0.44, 0.68, 0.56); adv = 0.62; break;
        case "T": line(0.20, T, 0.80, T); line(M, T, M, B); adv = 0.60; break;
        case "U": line(0.24, T, 0.24, 0.62); line(0.76, T, 0.76, 0.62); appendArc(strokes, M, 0.62, 0.26, 0.24, 0, 180, 10); break;
        case "V": line(0.20, T, M, B); line(M, B, 0.80, T); break;
        case "W": line(0.14, T, 0.30, B); line(0.30, B, M, 0.42); line(M, 0.42, 0.70, B); line(0.70, B, 0.86, T); adv = 0.78; break;
        case "X": line(0.22, T, 0.78, B); line(0.78, T, 0.22, B); break;
        case "Y": line(0.20, T, M, 0.52); line(0.80, T, M, 0.52); line(M, 0.52, M, B); break;
        case "Z": line(0.22, T, 0.78, T); line(0.78, T, 0.22, B); line(0.22, B, 0.78, B); break;
        case ".": appendArc(strokes, M, 0.80, 0.045, 0.045, 0, 360, 6); adv = 0.32; break;
        case ":": appendArc(strokes, M, 0.38, 0.04, 0.04, 0, 360, 6); appendArc(strokes, M, 0.76, 0.04, 0.04, 0, 360, 6); adv = 0.34; break;
        case "-": line(0.26, 0.52, 0.74, 0.52); adv = 0.50; break;
        case "+": line(0.24, 0.50, 0.76, 0.50); line(0.50, 0.24, 0.50, 0.76); adv = 0.58; break;
        case "/": line(0.72, 0.14, 0.28, 0.86); adv = 0.46; break;
        case "%": line(0.76, 0.16, 0.24, 0.84); appendArc(strokes, 0.31, 0.28, 0.10, 0.10, 0, 360, 8); appendArc(strokes, 0.69, 0.72, 0.10, 0.10, 0, 360, 8); adv = 0.68; break;
        case "|": line(0.50, 0.10, 0.50, 0.90); adv = 0.34; break;
        case "<": line(0.68, 0.22, 0.28, 0.50); line(0.28, 0.50, 0.68, 0.78); adv = 0.54; break;
        case ">": line(0.32, 0.22, 0.72, 0.50); line(0.72, 0.50, 0.32, 0.78); adv = 0.54; break;
        case "(": appendArc(strokes, 0.62, 0.50, 0.22, 0.38, 115, 245, 10); adv = 0.38; break;
        case ")": appendArc(strokes, 0.38, 0.50, 0.22, 0.38, -65, 65, 10); adv = 0.38; break;
        case "&":
            appendArc(strokes, 0.46, 0.30, 0.16, 0.15, -45, 255, 10);
            appendArc(strokes, 0.46, 0.66, 0.22, 0.20, 25, 315, 12);
            line(0.32, 0.42, 0.78, 0.86);
            line(0.76, 0.56, 0.58, 0.82);
            adv = 0.66;
            break;
        case "!":
            line(0.50, 0.14, 0.50, 0.62);
            appendArc(strokes, 0.50, 0.80, 0.045, 0.045, 0, 360, 6);
            adv = 0.34;
            break;
        default: adv = 0.34; break;
    }

    if (lower)
    {
        for (const s of strokes)
        {
            s[1] = 0.86 - (0.86 - s[1]) * 0.76;
            s[3] = 0.86 - (0.86 - s[3]) * 0.76;
            s[0] = 0.50 + (s[0] - 0.50) * 0.88;
            s[2] = 0.50 + (s[2] - 0.50) * 0.88;
        }
        adv *= 0.88;
    }

    return { strokes, advanceRatio: adv * 1.08 };
}

export class ProceduralTypefaceSheet
{
    static SheetWidthPx    = 512;
    static SheetHeightPx   = 512;
    static DistanceRangePx = 8.0;

    constructor()
    {
        this.rgba8Texels = new Uint8Array(512 * 512 * 4);
        this.metrics     = new Array(128).fill(null).map(() => ({
            uvMinX: 0, uvMinY: 0, uvMaxX: 0, uvMaxY: 0, advanceRatio: 0.36, populated: false,
        }));
        this.initialize();
    }

    initialize()
    {
        const gridCols = 12;
        const cellPx   = 42;
        const strokeHw = 0.058;
        const W        = 512;

        for (let code = 32; code < 127; code++)
        {
            const ord   = code - 32;
            const col   = ord % gridCols;
            const row   = Math.floor(ord / gridCols);
            const baseX = 4 + col * cellPx;
            const baseY = 4 + row * cellPx;
            const { strokes, advanceRatio } = buildCharacterStrokes(String.fromCharCode(code));

            this.metrics[code] = {
                uvMinX: (baseX + 3.0) / W,
                uvMinY: (baseY + 3.0) / W,
                uvMaxX: (baseX + cellPx - 3.0) / W,
                uvMaxY: (baseY + cellPx - 3.0) / W,
                advanceRatio,
                populated: strokes.length > 0,
            };

            if (strokes.length === 0) continue;

            for (let py = 0; py < cellPx; py++)
            {
                const ny = (py + 0.5 - 3.0) / (cellPx - 6.0);
                for (let px = 0; px < cellPx; px++)
                {
                    const nx = (px + 0.5 - 3.0) / (cellPx - 6.0);
                    let minDist = 10.0;
                    for (let s = 0; s < strokes.length; s++)
                    {
                        const seg = strokes[s];
                        const d = pointToSegmentDist(nx, ny, seg[0], seg[1], seg[2], seg[3]);
                        if (d < minDist) minDist = d;
                    }
                    const signedPx = (strokeHw - minDist) * (cellPx - 6.0);
                    const enc = Math.max(0.0, Math.min(1.0, 0.5 + signedPx / ProceduralTypefaceSheet.DistanceRangePx));
                    const q   = Math.round(enc * 255.0);
                    const idx = ((baseY + py) * W + (baseX + px)) * 4;
                    this.rgba8Texels[idx]     = q;
                    this.rgba8Texels[idx + 1] = q;
                    this.rgba8Texels[idx + 2] = q;
                    this.rgba8Texels[idx + 3] = 255;
                }
            }
        }
    }

    metric(ch)
    {
        const code = ch.charCodeAt(0);
        return (code >= 0 && code < 128) ? this.metrics[code] : this.metrics[32];
    }
}
