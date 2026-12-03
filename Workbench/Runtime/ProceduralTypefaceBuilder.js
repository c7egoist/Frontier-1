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
    ComplicationGlyph:     12,
});

export class InstrumentPrimitiveBuffer
{
    constructor(maxInstances = 2048)
    {
        this.maxInstances          = maxInstances;
        this.floatData             = new Float32Array(maxInstances * 24);
        this.count                 = 0;
        this.widthPx               = 1280;
        this.heightPx              = 720;
        this.clipStack             = [[0, 0, 1280, 720]];
        this.bootOverlayStartIndex = -1;
    }

    configureSurface(widthPx, heightPx)
    {
        this.widthPx               = widthPx;
        this.heightPx              = heightPx;
        this.count                 = 0;
        this.clipStack             = [[0, 0, widthPx, heightPx]];
        this.bootOverlayStartIndex = -1;
    }

    resetCycle()
    {
        this.count                 = 0;
        this.clipStack             = [[0, 0, this.widthPx, this.heightPx]];
        this.bootOverlayStartIndex = -1;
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
    const code = rawChar.charCodeAt(0);

    if (code >= 16 && code <= 27)
    {
        let adv = 0.66;
        switch (code)
        {
            case 16: // Octagonal '0'
                line(0.33, 0.14, 0.67, 0.14); line(0.67, 0.14, 0.77, 0.24);
                line(0.77, 0.24, 0.77, 0.76); line(0.77, 0.76, 0.67, 0.86);
                line(0.67, 0.86, 0.33, 0.86); line(0.33, 0.86, 0.23, 0.76);
                line(0.23, 0.76, 0.23, 0.24); line(0.23, 0.24, 0.33, 0.14);
                break;
            case 17: // Motorsport '1'
                line(0.33, 0.15, 0.54, 0.15); line(0.54, 0.15, 0.54, 0.86);
                line(0.30, 0.86, 0.76, 0.86); adv = 0.62;
                break;
            case 18: // Octagonal '2'
                line(0.23, 0.25, 0.33, 0.14); line(0.33, 0.14, 0.67, 0.14);
                line(0.67, 0.14, 0.77, 0.24); line(0.77, 0.24, 0.77, 0.43);
                line(0.77, 0.43, 0.23, 0.75); line(0.23, 0.75, 0.23, 0.86);
                line(0.23, 0.86, 0.78, 0.86);
                break;
            case 19: // Octagonal '3'
                line(0.24, 0.23, 0.33, 0.14); line(0.33, 0.14, 0.67, 0.14);
                line(0.67, 0.14, 0.77, 0.24); line(0.77, 0.24, 0.77, 0.42);
                line(0.77, 0.42, 0.68, 0.50); line(0.38, 0.50, 0.68, 0.50);
                line(0.68, 0.50, 0.77, 0.58); line(0.77, 0.58, 0.77, 0.76);
                line(0.77, 0.76, 0.67, 0.86); line(0.67, 0.86, 0.33, 0.86);
                line(0.33, 0.86, 0.24, 0.77);
                break;
            case 20: // Motorsport '4'
                line(0.64, 0.86, 0.64, 0.14); line(0.64, 0.14, 0.21, 0.63);
                line(0.21, 0.63, 0.80, 0.63);
                break;
            case 21: // Chiseled '5'
                line(0.76, 0.14, 0.23, 0.14); line(0.23, 0.14, 0.23, 0.47);
                line(0.23, 0.47, 0.66, 0.47); line(0.66, 0.47, 0.77, 0.57);
                line(0.77, 0.57, 0.77, 0.75); line(0.77, 0.75, 0.66, 0.86);
                line(0.66, 0.86, 0.33, 0.86); line(0.33, 0.86, 0.23, 0.76);
                break;
            case 22: // Octagonal '6'
                line(0.74, 0.23, 0.65, 0.14); line(0.65, 0.14, 0.34, 0.14);
                line(0.34, 0.14, 0.23, 0.25); line(0.23, 0.25, 0.23, 0.75);
                line(0.23, 0.75, 0.34, 0.86); line(0.34, 0.86, 0.66, 0.86);
                line(0.66, 0.86, 0.77, 0.75); line(0.77, 0.75, 0.77, 0.57);
                line(0.77, 0.57, 0.66, 0.48); line(0.66, 0.48, 0.23, 0.48);
                break;
            case 23: // Motorsport '7'
                line(0.23, 0.22, 0.23, 0.14); line(0.23, 0.14, 0.78, 0.14);
                line(0.78, 0.14, 0.42, 0.86); adv = 0.64;
                break;
            case 24: // Octagonal '8'
                line(0.34, 0.14, 0.66, 0.14); line(0.66, 0.14, 0.75, 0.23);
                line(0.75, 0.23, 0.75, 0.41); line(0.75, 0.41, 0.66, 0.50);
                line(0.66, 0.50, 0.34, 0.50); line(0.34, 0.50, 0.25, 0.41);
                line(0.25, 0.41, 0.25, 0.23); line(0.25, 0.23, 0.34, 0.14);
                line(0.66, 0.50, 0.77, 0.60); line(0.77, 0.60, 0.77, 0.76);
                line(0.77, 0.76, 0.66, 0.86); line(0.66, 0.86, 0.34, 0.86);
                line(0.34, 0.86, 0.23, 0.76); line(0.23, 0.76, 0.23, 0.60);
                line(0.23, 0.60, 0.34, 0.50);
                break;
            case 25: // Octagonal '9'
                line(0.77, 0.50, 0.34, 0.50); line(0.34, 0.50, 0.23, 0.40);
                line(0.23, 0.40, 0.23, 0.24); line(0.23, 0.24, 0.34, 0.14);
                line(0.34, 0.14, 0.66, 0.14); line(0.66, 0.14, 0.77, 0.24);
                line(0.77, 0.24, 0.77, 0.75); line(0.77, 0.75, 0.66, 0.86);
                line(0.66, 0.86, 0.34, 0.86); line(0.34, 0.86, 0.25, 0.77);
                break;
            case 26: // Octagonal 'R'
                line(0.24, 0.86, 0.24, 0.14); line(0.24, 0.14, 0.65, 0.14);
                line(0.65, 0.14, 0.76, 0.24); line(0.76, 0.24, 0.76, 0.42);
                line(0.76, 0.42, 0.65, 0.52); line(0.65, 0.52, 0.24, 0.52);
                line(0.54, 0.52, 0.77, 0.86);
                break;
            case 27: // Octagonal 'N'
                line(0.23, 0.86, 0.23, 0.14); line(0.23, 0.14, 0.77, 0.86);
                line(0.77, 0.86, 0.77, 0.14);
                break;
        }
        return { strokes, advanceRatio: adv * 1.08 };
    }

    const lower = (rawChar >= "a" && rawChar <= "z");
    if (lower)
    {
        let lAdv = 0.60;
        switch (rawChar)
        {
            case "a": appendArc(strokes, 0.47, 0.59, 0.21, 0.18, 0, 360, 16); line(0.68, 0.40, 0.68, 0.77); lAdv = 0.63; break;
            case "b": line(0.28, 0.16, 0.28, 0.77); appendArc(strokes, 0.49, 0.59, 0.21, 0.18, 0, 360, 16); lAdv = 0.64; break;
            case "c": appendArc(strokes, 0.53, 0.59, 0.21, 0.18, 42, 318, 14); lAdv = 0.57; break;
            case "d": line(0.72, 0.16, 0.72, 0.77); appendArc(strokes, 0.51, 0.59, 0.21, 0.18, 0, 360, 16); lAdv = 0.64; break;
            case "e": appendArc(strokes, 0.50, 0.59, 0.22, 0.18, 32, 360, 15); line(0.28, 0.58, 0.72, 0.58); lAdv = 0.62; break;
            case "f": line(0.47, 0.26, 0.47, 0.77); appendArc(strokes, 0.60, 0.26, 0.13, 0.10, 180, 330, 8); line(0.31, 0.42, 0.64, 0.42); lAdv = 0.45; break;
            case "g": appendArc(strokes, 0.49, 0.56, 0.20, 0.16, 0, 360, 16); line(0.69, 0.40, 0.69, 0.75); appendArc(strokes, 0.49, 0.75, 0.20, 0.10, 0, 155, 10); lAdv = 0.63; break;
            case "h": line(0.28, 0.16, 0.28, 0.77); appendArc(strokes, 0.50, 0.53, 0.22, 0.13, 180, 360, 10); line(0.72, 0.53, 0.72, 0.77); lAdv = 0.63; break;
            case "i": line(0.50, 0.40, 0.50, 0.77); appendArc(strokes, 0.50, 0.24, 0.038, 0.038, 0, 360, 8); lAdv = 0.35; break;
            case "j": line(0.55, 0.40, 0.55, 0.75); appendArc(strokes, 0.43, 0.75, 0.12, 0.10, 0, 155, 8); appendArc(strokes, 0.55, 0.24, 0.038, 0.038, 0, 360, 8); lAdv = 0.37; break;
            case "k": line(0.29, 0.16, 0.29, 0.77); line(0.70, 0.41, 0.32, 0.60); line(0.45, 0.54, 0.72, 0.77); lAdv = 0.59; break;
            case "l": line(0.50, 0.16, 0.50, 0.77); lAdv = 0.34; break;
            case "m": line(0.16, 0.40, 0.16, 0.77); appendArc(strokes, 0.33, 0.51, 0.17, 0.11, 180, 360, 9); line(0.50, 0.51, 0.50, 0.77); appendArc(strokes, 0.67, 0.51, 0.17, 0.11, 180, 360, 9); line(0.84, 0.51, 0.84, 0.77); lAdv = 0.82; break;
            case "n": line(0.28, 0.40, 0.28, 0.77); appendArc(strokes, 0.50, 0.53, 0.22, 0.13, 180, 360, 10); line(0.72, 0.53, 0.72, 0.77); lAdv = 0.63; break;
            case "o": appendArc(strokes, 0.50, 0.59, 0.22, 0.18, 0, 360, 16); lAdv = 0.63; break;
            case "p": line(0.28, 0.40, 0.28, 0.85); appendArc(strokes, 0.49, 0.57, 0.21, 0.17, 0, 360, 16); lAdv = 0.64; break;
            case "q": line(0.72, 0.40, 0.72, 0.85); appendArc(strokes, 0.51, 0.57, 0.21, 0.17, 0, 360, 16); lAdv = 0.64; break;
            case "r": line(0.34, 0.40, 0.34, 0.77); appendArc(strokes, 0.53, 0.51, 0.19, 0.11, 180, 315, 9); lAdv = 0.46; break;
            case "s": appendArc(strokes, 0.50, 0.49, 0.19, 0.09, 145, 355, 10); line(0.33, 0.53, 0.67, 0.64); appendArc(strokes, 0.50, 0.68, 0.20, 0.09, -35, 170, 10); lAdv = 0.56; break;
            case "t": line(0.48, 0.23, 0.48, 0.69); appendArc(strokes, 0.57, 0.69, 0.09, 0.08, 45, 180, 7); line(0.31, 0.41, 0.67, 0.41); lAdv = 0.45; break;
            case "u": line(0.28, 0.40, 0.28, 0.64); appendArc(strokes, 0.50, 0.64, 0.22, 0.13, 0, 180, 10); line(0.72, 0.40, 0.72, 0.77); lAdv = 0.63; break;
            case "v": line(0.26, 0.40, 0.50, 0.77); line(0.50, 0.77, 0.74, 0.40); lAdv = 0.57; break;
            case "w": line(0.16, 0.40, 0.32, 0.77); line(0.32, 0.77, 0.50, 0.50); line(0.50, 0.50, 0.68, 0.77); line(0.68, 0.77, 0.84, 0.40); lAdv = 0.79; break;
            case "x": line(0.27, 0.40, 0.73, 0.77); line(0.73, 0.40, 0.27, 0.77); lAdv = 0.56; break;
            case "y": line(0.26, 0.40, 0.50, 0.74); line(0.74, 0.40, 0.41, 0.85); lAdv = 0.58; break;
            case "z": line(0.28, 0.41, 0.72, 0.41); line(0.72, 0.41, 0.28, 0.77); line(0.28, 0.77, 0.72, 0.77); lAdv = 0.56; break;
        }
        return { strokes, advanceRatio: lAdv * 1.08 };
    }

    const ch = rawChar;

    const L = 0.22, R = 0.78, M = 0.50, T = 0.14, B = 0.86, H = 0.50;
    let adv = 0.66;

    switch (ch)
    {
        case "0":
            appendArc(strokes, M, 0.34, 0.27, 0.20, 180, 360, 10);
            appendArc(strokes, M, 0.66, 0.27, 0.20, 0, 180, 10);
            line(0.23, 0.34, 0.23, 0.66);
            line(0.77, 0.34, 0.77, 0.66);
            adv = 0.64;
            break;
        case "1": line(0.33, 0.27, M, T); line(M, T, M, B); line(0.30, B, 0.70, B); adv = 0.56; break;
        case "2": appendArc(strokes, M, 0.33, 0.25, 0.19, 195, 395, 10); line(0.73, 0.43, L, B); line(L, B, 0.74, B); adv = 0.68; break;
        case "3": appendArc(strokes, 0.48, 0.32, 0.25, 0.18, 200, 450, 10); appendArc(strokes, 0.48, 0.68, 0.27, 0.18, 270, 520, 10); break;
        case "4": line(0.64, B, 0.64, T); line(0.64, T, 0.22, 0.62); line(0.22, 0.62, 0.76, 0.62); adv = 0.68; break;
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
        case ".": appendArc(strokes, M, 0.76, 0.045, 0.045, 0, 360, 6); adv = 0.32; break;
        case ",": appendArc(strokes, 0.52, 0.74, 0.035, 0.035, 0, 360, 6); line(0.54, 0.74, 0.45, 0.84); adv = 0.32; break;
        case "^": appendArc(strokes, 0.48, 0.25, 0.13, 0.13, 0, 360, 10); adv = 0.38; break;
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
        case "~": appendArc(strokes, 0.35, 0.52, 0.15, 0.08, 180, 360, 8); appendArc(strokes, 0.65, 0.52, 0.15, 0.08, 0, 180, 8); adv = 0.58; break;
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

export const CockpitFontPresets = [
    { id: "dm-sans-regular", label: "DM Sans Regular (Minimal)",  family: "DM Sans",      weight: "400", url: "./Workbench/Fonts/dm-sans-latin-400-normal.woff2" },
    { id: "dm-sans-light",   label: "DM Sans Light (Airy UI)",    family: "DM Sans",      weight: "300", url: "./Workbench/Fonts/dm-sans-latin-300-normal.woff2" },
    { id: "dm-sans",         label: "DM Sans Medium (Grotesque)", family: "DM Sans",      weight: "500", url: "./Workbench/Fonts/dm-sans-latin-500-normal.woff2" },
    { id: "poppins-regular", label: "Poppins Regular (Modern)",   family: "Poppins",      weight: "400", url: "./Workbench/Fonts/Poppins-Regular.ttf" },
    { id: "poppins-medium",  label: "Poppins Medium (Clean UI)",  family: "Poppins",      weight: "500", url: "./Workbench/Fonts/Poppins-Medium.ttf" },
    { id: "michroma",        label: "Michroma (Motorsport)",      family: "Michroma",     weight: "400", url: "./Workbench/Fonts/Michroma-Regular.ttf" },
    { id: "rajdhani",        label: "Rajdhani SemiBold (Tech)",   family: "Rajdhani",     weight: "600", url: "./Workbench/Fonts/Rajdhani-SemiBold.ttf" },
    { id: "chakra-petch",    label: "Chakra Petch (Chamfered)",   family: "Chakra Petch", weight: "600", url: "./Workbench/Fonts/ChakraPetch-SemiBold.ttf" },
    { id: "procedural",      label: "Frontier Geometric (SDF)",   family: null,           weight: "400", url: null },
];

function edt1d(f, d, v, z, n)
{
    v[0] = 0;
    z[0] = -1.0e20;
    z[1] =  1.0e20;
    let k = 0;
    for (let q = 1; q < n; q++)
    {
        let s = ((f[q] + q * q) - (f[v[k]] + v[k] * v[k])) / (2.0 * q - 2.0 * v[k]);
        while (s <= z[k])
        {
            k--;
            s = ((f[q] + q * q) - (f[v[k]] + v[k] * v[k])) / (2.0 * q - 2.0 * v[k]);
        }
        k++;
        v[k]     = q;
        z[k]     = s;
        z[k + 1] = 1.0e20;
    }
    k = 0;
    for (let q = 0; q < n; q++)
    {
        while (z[k + 1] < q) k++;
        const dx = q - v[k];
        d[q] = dx * dx + f[v[k]];
    }
}

function computeSignedEdt2d(alphaGrid, width, height)
{
    const INF    = 1.0e12;
    const total  = width * height;
    const outerG = new Float64Array(total);
    const innerG = new Float64Array(total);
    let anyInk   = false;

    for (let i = 0; i < total; i++)
    {
        const a = alphaGrid[i] / 255.0;
        if (a > 0.02) anyInk = true;
        if (a <= 0.0)
        {
            outerG[i] = INF;
            innerG[i] = 0.0;
        }
        else if (a >= 1.0)
        {
            outerG[i] = 0.0;
            innerG[i] = INF;
        }
        else
        {
            const dOut = Math.max(0.0, 0.5 - a);
            const dIn  = Math.max(0.0, a - 0.5);
            outerG[i] = dOut * dOut;
            innerG[i] = dIn * dIn;
        }
    }
    if (!anyInk) return null;

    const maxDim = Math.max(width, height);
    const f = new Float64Array(maxDim);
    const d = new Float64Array(maxDim);
    const v = new Int32Array(maxDim);
    const z = new Float64Array(maxDim + 1);

    const runPass2d = (grid) => {
        for (let x = 0; x < width; x++)
        {
            for (let y = 0; y < height; y++) f[y] = grid[y * width + x];
            edt1d(f, d, v, z, height);
            for (let y = 0; y < height; y++) grid[y * width + x] = d[y];
        }
        for (let y = 0; y < height; y++)
        {
            const rowOff = y * width;
            for (let x = 0; x < width; x++) f[x] = grid[rowOff + x];
            edt1d(f, d, v, z, width);
            for (let x = 0; x < width; x++) grid[rowOff + x] = Math.sqrt(d[x]);
        }
    };

    runPass2d(outerG);
    runPass2d(innerG);

    const signedPx = new Float32Array(total);
    for (let i = 0; i < total; i++)
    {
        signedPx[i] = innerG[i] - outerG[i];
    }
    return signedPx;
}

let customFontSequence = 1;
const loadedPresetKeys = new Set();

export class ProceduralTypefaceSheet
{
    static SheetWidthPx          = 1024;
    static SheetHeightPx         = 1024;
    static CustomSheetWidthPx    = 2048;
    static CustomSheetHeightPx   = 2048;
    static DistanceRangePx       = 16.0;
    static CustomDistanceRangePx = 12.0;

    constructor()
    {
        const defaultQuadRatio = 1.0 / 0.72;
        this.activeWidthPx     = 1024;
        this.activeHeightPx    = 1024;
        this.activeDistRangePx = 16.0;
        this.customActive      = false;
        this.activeFontId      = "procedural";
        this.activeFontLabel   = "Frontier Geometric (SDF)";
        this.activeCssFamily   = null;
        this.textureRevision   = 1;
        this.rgba8Texels       = new Uint8Array(1024 * 1024 * 4);
        this.metrics           = new Array(128).fill(null).map(() => ({
            uvMinX: 0,
            uvMinY: 0,
            uvMaxX: 0,
            uvMaxY: 0,
            advanceRatio: 0.36,
            quadWidthRatio: defaultQuadRatio,
            quadHeightRatio: defaultQuadRatio,
            populated: false,
        }));
        this.initialize();
    }

    initialize()
    {
        const gridCols         = 12;
        const cellPx           = 84;
        const padPx            = 6.0;
        const interiorPx       = cellPx - 2.0 * padPx; // 72.0
        const strokeHw         = 0.058;
        const W                = 1024;
        const distRangePx      = 16.0;
        const defaultQuadRatio = 1.0 / 0.72;

        this.activeWidthPx     = W;
        this.activeHeightPx    = W;
        this.activeDistRangePx = distRangePx;
        this.customActive      = false;
        this.activeFontId      = "procedural";
        this.activeFontLabel   = "Frontier Geometric (SDF)";
        this.activeCssFamily   = null;
        this.rgba8Texels       = new Uint8Array(W * W * 4);

        const rasterizeSlot = (code, ord) => {
            const col   = ord % gridCols;
            const row   = Math.floor(ord / gridCols);
            const baseX = 8 + col * cellPx;
            const baseY = 8 + row * cellPx;
            const { strokes, advanceRatio } = buildCharacterStrokes(String.fromCharCode(code));

            this.metrics[code] = {
                uvMinX: (baseX + padPx) / W,
                uvMinY: (baseY + padPx) / W,
                uvMaxX: (baseX + cellPx - padPx) / W,
                uvMaxY: (baseY + cellPx - padPx) / W,
                advanceRatio,
                quadWidthRatio: defaultQuadRatio,
                quadHeightRatio: defaultQuadRatio,
                populated: strokes.length > 0,
            };

            if (strokes.length === 0) return;

            for (let py = 0; py < cellPx; py++)
            {
                const ny = (py + 0.5 - padPx) / interiorPx;
                for (let px = 0; px < cellPx; px++)
                {
                    const nx = (px + 0.5 - padPx) / interiorPx;
                    let minDist = 10.0;
                    for (let s = 0; s < strokes.length; s++)
                    {
                        const seg = strokes[s];
                        const d = pointToSegmentDist(nx, ny, seg[0], seg[1], seg[2], seg[3]);
                        if (d < minDist) minDist = d;
                    }
                    const signedPx = (strokeHw - minDist) * interiorPx;
                    const enc = Math.max(0.0, Math.min(1.0, 0.5 + signedPx / distRangePx));
                    const q   = Math.round(enc * 255.0);
                    const idx = ((baseY + py) * W + (baseX + px)) * 4;
                    this.rgba8Texels[idx]     = q;
                    this.rgba8Texels[idx + 1] = q;
                    this.rgba8Texels[idx + 2] = q;
                    this.rgba8Texels[idx + 3] = 255;
                }
            }
        };

        for (let code = 32; code < 127; code++)
        {
            rasterizeSlot(code, code - 32);
        }
        for (let code = 16; code <= 27; code++)
        {
            rasterizeSlot(code, 96 + (code - 16));
        }
        this.textureRevision++;
    }

    bakeFromCanvasFont(fontFamily, fontWeight = "400", displayLabel = fontFamily, fontId = "custom")
    {
        if (typeof document === "undefined") return false;

        const W                = ProceduralTypefaceSheet.CustomSheetWidthPx;
        const distRangePx      = ProceduralTypefaceSheet.CustomDistanceRangePx;
        const gridCols         = 12;
        const cellPx           = 168;
        const padPx            = 12;
        const superSample      = 2;
        const subCellPx        = cellPx * superSample;                // 336
        const subInteriorPx    = (cellPx - 2 * padPx) * superSample;  // 288
        const targetCapSubPx   = subInteriorPx * 0.72;                // 207.36
        const defaultQuadRatio = 1.0 / 0.72;

        const scratch = document.createElement("canvas");
        scratch.width  = subCellPx;
        scratch.height = subCellPx;
        const ctx = scratch.getContext("2d", { willReadFrequently: true });
        if (!ctx) return false;

        const probePx = 220;
        ctx.font = `${fontWeight} ${probePx}px "${fontFamily}", sans-serif`;
        const hBox = ctx.measureText("H");
        const measuredCap = (hBox.actualBoundingBoxAscent && hBox.actualBoundingBoxAscent > 12)
            ? hBox.actualBoundingBoxAscent
            : (probePx * 0.72);
        const renderFontPx = probePx * (targetCapSubPx / measuredCap);
        const fontSpec     = `${fontWeight} ${renderFontPx.toFixed(2)}px "${fontFamily}", sans-serif`;
        const baselineY    = 0.5 * subCellPx + 0.5 * targetCapSubPx;

        const outRgba = new Uint8Array(W * W * 4);
        const alphaBuf = new Uint8Array(subCellPx * subCellPx);

        for (let code = 0; code < 128; code++)
        {
            this.metrics[code] = {
                uvMinX: 0,
                uvMinY: 0,
                uvMaxX: 0,
                uvMaxY: 0,
                advanceRatio: 0.34,
                quadWidthRatio: defaultQuadRatio,
                quadHeightRatio: defaultQuadRatio,
                populated: false,
            };
        }

        const bakeSlot = (code, ord, renderChar) => {
            const col   = ord % gridCols;
            const row   = Math.floor(ord / gridCols);
            const baseX = 16 + col * cellPx;
            const baseY = 16 + row * cellPx;

            ctx.setTransform(1, 0, 0, 1, 0, 0);
            ctx.clearRect(0, 0, subCellPx, subCellPx);
            ctx.font         = fontSpec;
            ctx.textBaseline = "alphabetic";
            ctx.textAlign    = "left";

            const m = ctx.measureText(renderChar);
            const advSubPx     = Math.max(8.0, m.width || (targetCapSubPx * 0.36));
            const advanceRatio = advSubPx / targetCapSubPx;

            if (code === 32)
            {
                this.metrics[code] = {
                    uvMinX: (baseX + padPx) / W,
                    uvMinY: (baseY + padPx) / W,
                    uvMaxX: (baseX + cellPx - padPx) / W,
                    uvMaxY: (baseY + cellPx - padPx) / W,
                    advanceRatio: Math.max(0.26, Math.min(0.70, advanceRatio)),
                    quadWidthRatio: defaultQuadRatio,
                    quadHeightRatio: defaultQuadRatio,
                    populated: false,
                };
                return;
            }

            const inkLeft   = -(m.actualBoundingBoxLeft ?? 0.0);
            const inkRight  = (m.actualBoundingBoxRight ?? advSubPx);
            const inkTop    = baselineY - (m.actualBoundingBoxAscent ?? targetCapSubPx);
            const inkBottom = baselineY + (m.actualBoundingBoxDescent ?? 0.0);
            const halfReach = Math.max(
                Math.abs(inkLeft - 0.5 * advSubPx),
                Math.abs(inkRight - 0.5 * advSubPx),
                0.5 * advSubPx
            ) + 12.0;
            const halfReachY = Math.max(
                Math.abs(inkTop - 0.5 * subCellPx),
                Math.abs(inkBottom - 0.5 * subCellPx),
                0.5 * targetCapSubPx
            ) + 14.0;
            const maxHalfSub = 0.5 * (subInteriorPx - 16.0);
            const aspectX    = Math.max(1.0, halfReach / maxHalfSub);
            const aspectY    = Math.max(1.0, halfReachY / maxHalfSub);

            ctx.save();
            ctx.translate(0.5 * subCellPx, 0.5 * subCellPx);
            ctx.scale(1.0 / aspectX, 1.0 / aspectY);
            ctx.fillStyle = "#ffffff";
            ctx.fillText(renderChar, -0.5 * advSubPx, 0.5 * targetCapSubPx);
            ctx.restore();

            const img = ctx.getImageData(0, 0, subCellPx, subCellPx).data;
            for (let p = 0, j = 3; p < alphaBuf.length; p++, j += 4)
            {
                alphaBuf[p] = img[j];
            }

            const signedSubPx = computeSignedEdt2d(alphaBuf, subCellPx, subCellPx);
            const populated   = (signedSubPx !== null);

            this.metrics[code] = {
                uvMinX: (baseX + padPx) / W,
                uvMinY: (baseY + padPx) / W,
                uvMaxX: (baseX + cellPx - padPx) / W,
                uvMaxY: (baseY + padPx + (cellPx - 2 * padPx)) / W,
                advanceRatio,
                quadWidthRatio: defaultQuadRatio * aspectX,
                quadHeightRatio: defaultQuadRatio * aspectY,
                populated,
            };

            if (!populated) return;

            for (let py = 0; py < cellPx; py++)
            {
                const sy0 = py * superSample;
                const sy1 = sy0 + 1;
                for (let px = 0; px < cellPx; px++)
                {
                    const sx0 = px * superSample;
                    const sx1 = sx0 + 1;
                    const avgSubDist = 0.25 * (
                        signedSubPx[sy0 * subCellPx + sx0] +
                        signedSubPx[sy0 * subCellPx + sx1] +
                        signedSubPx[sy1 * subCellPx + sx0] +
                        signedSubPx[sy1 * subCellPx + sx1]
                    );
                    const atlasDist = avgSubDist / superSample;
                    const enc = Math.max(0.0, Math.min(1.0, 0.5 + atlasDist / distRangePx));
                    const q   = Math.round(enc * 255.0);
                    const dst = ((baseY + py) * W + (baseX + px)) * 4;
                    outRgba[dst]     = q;
                    outRgba[dst + 1] = q;
                    outRgba[dst + 2] = q;
                    outRgba[dst + 3] = 255;
                }
            }
        };

        for (let code = 32; code < 127; code++)
        {
            const renderChar = (code === 94) ? "\u00B0" : String.fromCharCode(code);
            bakeSlot(code, code - 32, renderChar);
        }
        for (let code = 16; code <= 27; code++)
        {
            let mapped = "0";
            if (code >= 16 && code <= 25) mapped = String.fromCharCode(48 + (code - 16));
            else if (code === 26) mapped = "R";
            else if (code === 27) mapped = "N";
            bakeSlot(code, 96 + (code - 16), mapped);
        }

        this.rgba8Texels       = outRgba;
        this.activeWidthPx     = W;
        this.activeHeightPx    = W;
        this.activeDistRangePx = distRangePx;
        this.customActive      = true;
        this.activeFontId      = fontId;
        this.activeFontLabel   = displayLabel;
        this.activeCssFamily   = fontFamily;
        this.textureRevision++;
        return true;
    }

    async activatePreset(presetId)
    {
        const resolvedId = (presetId === "poppins") ? "poppins-regular" : presetId;
        const preset = CockpitFontPresets.find((p) => p.id === resolvedId) || CockpitFontPresets[0];
        if (!preset.family)
        {
            this.initialize();
            return { id: this.activeFontId, label: this.activeFontLabel, family: null };
        }

        if (typeof FontFace !== "undefined" && typeof document !== "undefined" && preset.url)
        {
            const cacheKey = `${preset.family}:${preset.weight}:${preset.url}`;
            if (!loadedPresetKeys.has(cacheKey))
            {
                const face = new FontFace(preset.family, `url("${preset.url}")`, { weight: preset.weight, style: "normal" });
                await face.load();
                document.fonts.add(face);
                loadedPresetKeys.add(cacheKey);
            }
            await document.fonts.load(`${preset.weight} 48px "${preset.family}"`);
        }

        this.bakeFromCanvasFont(preset.family, preset.weight, preset.label, preset.id);
        return { id: this.activeFontId, label: this.activeFontLabel, family: preset.family };
    }

    async loadCustomFontFile(fileOrName, optionalArrayBuffer = null)
    {
        if (typeof FontFace === "undefined" || typeof document === "undefined")
        {
            throw new Error("FontFace API requires a browser environment.");
        }

        let fileName = "CustomFont.ttf";
        let buffer   = optionalArrayBuffer;
        if (fileOrName && typeof fileOrName === "object" && typeof fileOrName.arrayBuffer === "function")
        {
            fileName = fileOrName.name || fileName;
            buffer   = await fileOrName.arrayBuffer();
        }
        else if (typeof fileOrName === "string")
        {
            fileName = fileOrName;
        }

        if (!buffer || buffer.byteLength < 64)
        {
            throw new Error("Selected font file is empty or unreadable.");
        }

        const cleanStem = fileName.replace(/\.(ttf|otf|woff2?|ttc)$/i, "").replace(/[_-]+/g, " ").trim() || "Custom Font";
        const uniqueFamily = `FrontierUserFont_${customFontSequence++}`;
        const face = new FontFace(uniqueFamily, buffer, { weight: "400", style: "normal" });
        await face.load();
        document.fonts.add(face);
        await document.fonts.load(`400 48px "${uniqueFamily}"`);

        this.bakeFromCanvasFont(uniqueFamily, "400", `${cleanStem} (File)`, "custom-file");
        return {
            id: this.activeFontId,
            label: this.activeFontLabel,
            family: uniqueFamily,
            fileName,
        };
    }

    metric(ch)
    {
        let code = ch.charCodeAt(0);
        if (code === 176) code = 94; // Map '°' (\u00B0) cleanly to degree slot '^'
        return (code >= 0 && code < 128) ? this.metrics[code] : this.metrics[32];
    }
}
