/*============================================================================================================================================
                                                INSTRUMENTPRIMITIVESHADERS.JS
============================================================================================================================================*/
// 🧩 WebGL2 GLSL ES 3.00 instanced uber-primitive SDF/MSDF vertex & fragment shaders mirroring InstrumentPrimitiveRasterization.slang

export const InstrumentPrimitiveVertexGlsl = `#version 300 es
precision highp float;

// Per-instance 96-byte (6 x vec4) InstrumentPrimitiveEntry attributes
layout(location = 0) in vec4 aBoundsCenterHalf;
layout(location = 1) in vec4 aPrimaryRgba;
layout(location = 2) in vec4 aSecondaryRgba;
layout(location = 3) in vec4 aShapeParameters0;
layout(location = 4) in vec4 aShapeParameters1;
layout(location = 5) in vec4 aClipScissorRect;

uniform vec2 uSurfaceSizePx;
uniform float uElapsedSeconds;

out vec2 vSurfacePx;
out vec2 vLocalPx;
out vec2 vHalfExtentPx;
flat out vec4 vPrimaryRgba;
flat out vec4 vSecondaryRgba;
flat out vec4 vShapeParams0;
flat out vec4 vShapeParams1;
flat out vec4 vClipScissor;

void main()
{
    const vec2 kCorners[6] = vec2[6](
        vec2(-1.0, -1.0),
        vec2( 1.0, -1.0),
        vec2( 1.0,  1.0),
        vec2(-1.0, -1.0),
        vec2( 1.0,  1.0),
        vec2(-1.0,  1.0)
    );
    vec2 unitCorner = kCorners[gl_VertexID % 6];

    int category = int(aShapeParameters0.x + 0.5);
    float haloPad = (category == 0 || category == 1)
        ? max(0.0, (category == 0 ? aShapeParameters1.y : aShapeParameters1.z))
        : 6.0;
    float dilatePx = 3.0 + haloPad;

    vec2 centerPx = aBoundsCenterHalf.xy;
    vec2 halfExtent = aBoundsCenterHalf.zw;
    vec2 expandedHalf = halfExtent + vec2(dilatePx);

    float rotAngle = (category != 5 && category != 1 && category != 2 && category != 3)
        ? aShapeParameters0.y
        : 0.0;

    vec2 worldOffset = unitCorner * expandedHalf;
    if (abs(rotAngle) > 1.0e-4)
    {
        float c = cos(rotAngle);
        float s = sin(rotAngle);
        worldOffset = vec2(
            worldOffset.x * c - worldOffset.y * s,
            worldOffset.x * s + worldOffset.y * c
        );
    }

    vec2 surfacePx = centerPx + worldOffset;
    vec2 ndc = vec2(
        (surfacePx.x / max(uSurfaceSizePx.x, 1.0)) * 2.0 - 1.0,
        1.0 - (surfacePx.y / max(uSurfaceSizePx.y, 1.0)) * 2.0
    );

    gl_Position   = vec4(ndc, 0.0, 1.0);
    vSurfacePx    = surfacePx;
    vLocalPx      = unitCorner * expandedHalf;
    vHalfExtentPx = halfExtent;
    vPrimaryRgba  = aPrimaryRgba;
    vSecondaryRgba= aSecondaryRgba;
    vShapeParams0 = aShapeParameters0;
    vShapeParams1 = aShapeParameters1;
    vClipScissor  = aClipScissorRect;
}
`;

export const InstrumentPrimitiveFragmentGlsl = `#version 300 es
precision highp float;

in vec2 vSurfacePx;
in vec2 vLocalPx;
in vec2 vHalfExtentPx;
flat in vec4 vPrimaryRgba;
flat in vec4 vSecondaryRgba;
flat in vec4 vShapeParams0;
flat in vec4 vShapeParams1;
flat in vec4 vClipScissor;

uniform sampler2D uTypefaceSheet;
uniform sampler2D uWaveformStrip;
uniform sampler2D uAuxCameraFeed;
uniform float uDistanceRangePx;

out vec4 oFragColor;

const float kPi    = 3.14159265359;
const float kTwoPi = 6.28318530718;

float wrapAngleSigned(float r)
{
    return r - kTwoPi * floor((r + kPi) / kTwoPi);
}

float aaOpacity(float sd)
{
    float fw = max(fwidth(sd), 0.70);
    return clamp(0.5 - sd / fw, 0.0, 1.0);
}

float roundedBoxSdf(vec2 p, vec2 b, float r)
{
    float cr = min(r, min(b.x, b.y));
    vec2 q = abs(p) - (b - vec2(cr));
    return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - cr;
}

float segmentDist(vec2 p, vec2 a, vec2 b)
{
    vec2 pa = p - a;
    vec2 ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1.0e-6), 0.0, 1.0);
    return length(pa - ba * h);
}

float regularOctagonSdf(vec2 pos, float r)
{
    const vec3 k = vec3(-0.9238795325, 0.3826834323, 0.4142135623);
    vec2 p = abs(pos);
    p -= 2.0 * min(dot(vec2( k.x, k.y), p), 0.0) * vec2( k.x, k.y);
    p -= 2.0 * min(dot(vec2(-k.x, k.y), p), 0.0) * vec2(-k.x, k.y);
    p -= vec2(clamp(p.x, -k.z * r, k.z * r), r);
    return length(p) * sign(p.y);
}

float eqTriangleUpSdf(vec2 pos, float r)
{
    const float k = 1.7320508;
    vec2 p = vec2(abs(pos.x) - r, -pos.y + r / k);
    if (p.x + k * p.y > 0.0) p = vec2(p.x - k * p.y, -k * p.x - p.y) * 0.5;
    p.x -= clamp(p.x, -2.0 * r, 0.0);
    return -length(p) * sign(p.y);
}

float unevenDropSdf(vec2 pos, float r1, float r2, float h)
{
    vec2 p = vec2(abs(pos.x), -pos.y);
    float b = (r1 - r2) / max(h, 1.0e-4);
    float a = sqrt(max(0.0, 1.0 - b * b));
    float k = dot(p, vec2(-b, a));
    if (k < 0.0) return length(p) - r1;
    if (k > a * h) return length(p - vec2(0.0, h)) - r2;
    return dot(p, vec2(a, b)) - r1;
}

float lightningPolygonSdf(vec2 pos)
{
    const vec2 v[6] = vec2[6](
        vec2( 0.16, -0.84),
        vec2(-0.54,  0.08),
        vec2(-0.04,  0.08),
        vec2(-0.18,  0.86),
        vec2( 0.54, -0.06),
        vec2( 0.06, -0.06)
    );
    float d = dot(pos - v[0], pos - v[0]);
    float s = 1.0;
    for (int i = 0; i < 6; i++)
    {
        int j = (i + 5) % 6;
        vec2 e = v[j] - v[i];
        vec2 w = pos - v[i];
        vec2 b = w - e * clamp(dot(w, e) / max(dot(e, e), 1.0e-6), 0.0, 1.0);
        d = min(d, dot(b, b));
        bvec3 c = bvec3(pos.y >= v[i].y, pos.y < v[j].y, e.x * w.y > e.y * w.x);
        if (all(c) || all(not(c))) s = -s;
    }
    return s * sqrt(d);
}

float croppedLightningBoltSdf(vec2 pixelPos, vec2 cardHalfExt)
{
    const vec2 nv[7] = vec2[7](
        vec2( 0.52, -1.08),
        vec2( 1.28, -1.08),
        vec2( 0.62, -0.10),
        vec2( 1.26, -0.10),
        vec2(-0.06,  1.12),
        vec2( 0.28,  0.16),
        vec2(-0.16,  0.16)
    );
    vec2 v0 = nv[0] * cardHalfExt;
    float d = dot(pixelPos - v0, pixelPos - v0);
    float s = 1.0;
    for (int i = 0; i < 7; i++)
    {
        int j = (i + 6) % 7;
        vec2 vi = nv[i] * cardHalfExt;
        vec2 vj = nv[j] * cardHalfExt;
        vec2 e  = vj - vi;
        vec2 w  = pixelPos - vi;
        vec2 b  = w - e * clamp(dot(w, e) / max(dot(e, e), 1.0e-6), 0.0, 1.0);
        d = min(d, dot(b, b));
        bvec3 c = bvec3(pixelPos.y >= vi.y, pixelPos.y < vj.y, e.x * w.y > e.y * w.x);
        if (all(c) || all(not(c))) s = -s;
    }
    return s * sqrt(d) - min(cardHalfExt.x, cardHalfExt.y) * 0.032;
}

float arcStrokeSdf(vec2 p, float arcRad, float midAngle, float halfSpan, float halfWidth)
{
    float relA = abs(wrapAngleSigned(atan(p.y, p.x) - midAngle));
    if (relA <= halfSpan)
    {
        return abs(length(p) - arcRad) - halfWidth;
    }
    vec2 capA = vec2(cos(midAngle - halfSpan), sin(midAngle - halfSpan)) * arcRad;
    vec2 capB = vec2(cos(midAngle + halfSpan), sin(midAngle + halfSpan)) * arcRad;
    return min(length(p - capA), length(p - capB)) - halfWidth;
}

float fiveVertPolySdf(vec2 p, vec2 v0, vec2 v1, vec2 v2, vec2 v3, vec2 v4)
{
    vec2 v[5] = vec2[5](v0, v1, v2, v3, v4);
    float d = dot(p - v[0], p - v[0]);
    float s = 1.0;
    for (int i = 0; i < 5; i++)
    {
        int j = (i + 4) % 5;
        vec2 e = v[j] - v[i];
        vec2 w = p - v[i];
        vec2 b = w - e * clamp(dot(w, e) / max(dot(e, e), 1.0e-6), 0.0, 1.0);
        d = min(d, dot(b, b));
        bvec3 c = bvec3(p.y >= v[i].y, p.y < v[j].y, e.x * w.y > e.y * w.x);
        if (all(c) || all(not(c))) s = -s;
    }
    return s * sqrt(d);
}

float telltalePictogramSdf(int kind, vec2 p, float subMode)
{
    const float w = 0.070;
    if (kind == 0)
    {
        float d = min(abs(length(p) - 0.56) - w, min(arcStrokeSdf(p, 0.78, 0.0, 0.66, w), arcStrokeSdf(p, 0.78, kPi, 0.66, w)));
        if (subMode > 1.5 && subMode < 2.5)
        {
            d = min(d, min(segmentDist(p, vec2(0.0, -0.26), vec2(0.0, 0.06)) - w * 1.15, length(p - vec2(0.0, 0.25)) - w * 1.25));
        }
        else if (subMode >= 2.5)
        {
            float ped  = segmentDist(p, vec2(-0.28, 0.06), vec2(-0.10, 0.28)) - w * 0.95;
            float sole = segmentDist(p, vec2(-0.14, 0.14), vec2( 0.28, -0.16)) - w * 1.25;
            float ank  = segmentDist(p, vec2( 0.18, -0.10), vec2( 0.26, -0.32)) - w * 1.15;
            d = min(d, min(ped, min(sole, ank)));
        }
        return d;
    }
    if (kind == 1)
    {
        float d = abs(length(p) - 0.54) - w;
        for (int k = -1; k <= 1; k++)
        {
            float off = float(k) * 0.50;
            d = min(d, arcStrokeSdf(p, 0.78, off,       0.14, w));
            d = min(d, arcStrokeSdf(p, 0.78, kPi + off, 0.14, w));
        }
        return d;
    }
    if (kind == 2)
    {
        float head    = length(p - vec2(0.0, -0.60)) - 0.18;
        float shld    = roundedBoxSdf(p - vec2(0.0, -0.10), vec2(0.32, 0.24), 0.12);
        float legs    = roundedBoxSdf(p - vec2(0.0,  0.46), vec2(0.22, 0.22), 0.06);
        float beltGap = segmentDist(p, vec2(-0.56, -0.44), vec2(0.54, 0.26)) - 0.125;
        float lapGap  = abs(p.y - 0.20) - 0.095;
        float body    = max(min(head, min(shld, legs)), -min(beltGap, lapGap));
        float strapA  = segmentDist(p, vec2(-0.54, -0.42), vec2(0.52, 0.24)) - 0.052;
        float lapB    = segmentDist(p, vec2(-0.46,  0.20), vec2(0.46, 0.20)) - 0.050;
        return min(body, min(strapA, lapB));
    }
    if (kind == 3)
    {
        float box   = abs(roundedBoxSdf(p - vec2(0.0, 0.10), vec2(0.76, 0.46), 0.05)) - w * 0.92;
        float postL = roundedBoxSdf(p - vec2(-0.42, -0.44), vec2(0.13, 0.08), 0.02);
        float postR = roundedBoxSdf(p - vec2( 0.42, -0.44), vec2(0.13, 0.08), 0.02);
        float minB  = segmentDist(p, vec2(-0.52, 0.08), vec2(-0.24, 0.08)) - w * 0.85;
        float plsH  = segmentDist(p, vec2( 0.24, 0.08), vec2( 0.52, 0.08)) - w * 0.85;
        float plsV  = segmentDist(p, vec2( 0.38, -0.06), vec2(0.38, 0.22)) - w * 0.85;
        return min(min(box, min(postL, postR)), min(minB, min(plsH, plsV)));
    }
    if (kind == 4)
    {
        float hull  = abs(roundedBoxSdf(p, vec2(0.38, 0.72), 0.16)) - w * 0.92;
        float cabin = abs(roundedBoxSdf(p - vec2(0.0, 0.04), vec2(0.25, 0.34), 0.08)) - w * 0.72;
        float doorL = segmentDist(p, vec2(-0.38, -0.22), vec2(-0.78, 0.18)) - w * 0.95;
        float doorR = segmentDist(p, vec2( 0.38, -0.22), vec2( 0.78, 0.18)) - w * 0.95;
        return min(min(hull, cabin), min(doorL, doorR));
    }
    if (kind == 5)
    {
        float canPoly = fiveVertPolySdf(p, vec2(-0.46, -0.06), vec2(0.06, -0.06), vec2(0.82, -0.20), vec2(0.24, 0.34), vec2(-0.46, 0.34));
        float canBody = (subMode >= 0.5) ? canPoly : (abs(canPoly) - w * 0.88);
        float capS    = segmentDist(p, vec2(-0.18, -0.06), vec2(-0.18, -0.22)) - w * 0.85;
        float capT    = segmentDist(p, vec2(-0.33, -0.22), vec2(-0.03, -0.22)) - w * 0.85;
        float hndA    = segmentDist(p, vec2(-0.46, -0.04), vec2(-0.76, -0.14)) - w * 0.82;
        float hndB    = segmentDist(p, vec2(-0.76, -0.14), vec2(-0.70,  0.16)) - w * 0.82;
        float hndC    = segmentDist(p, vec2(-0.70,  0.16), vec2(-0.46,  0.16)) - w * 0.82;
        float drop    = unevenDropSdf(p - vec2(0.80, 0.20), 0.105, 0.020, 0.20);
        return min(min(canBody, drop), min(min(capS, capT), min(hndA, min(hndB, hndC))));
    }
    if (kind == 6)
    {
        float stem  = segmentDist(p, vec2(0.0, -0.74), vec2(0.0, 0.16)) - w * 0.92;
        float bulb  = length(p - vec2(0.0, 0.18)) - 0.15;
        float tick1 = segmentDist(p, vec2(0.0, -0.62), vec2(0.28, -0.62)) - w * 0.78;
        float tick2 = segmentDist(p, vec2(0.0, -0.42), vec2(0.28, -0.42)) - w * 0.78;
        float tick3 = segmentDist(p, vec2(0.0, -0.22), vec2(0.28, -0.22)) - w * 0.78;
        float wave1 = (abs(p.x) <= 0.74) ? (abs(p.y - (0.52 + 0.065 * sin(p.x * 8.5))) - w * 0.82) : 1.0;
        float wave2 = (abs(p.x) >= 0.25 && abs(p.x) <= 0.74) ? (abs(p.y - (0.24 + 0.065 * sin(p.x * 8.5))) - w * 0.82) : 1.0;
        return min(min(min(stem, bulb), min(tick1, min(tick2, tick3))), min(wave1, wave2));
    }
    if (kind == 7)
    {
        float ang   = atan(p.y, p.x);
        float tooth = clamp(cos(ang * 12.0) * 2.4, -1.0, 1.0);
        float gear  = abs(length(p) - (0.68 + 0.075 * tooth)) - w * 0.90;
        float stem  = segmentDist(p, vec2(0.0, -0.30), vec2(0.0, 0.06)) - w * 1.15;
        float dotD  = length(p - vec2(0.0, 0.26)) - w * 1.25;
        return min(gear, min(stem, dotD));
    }
    if (kind == 8)
    {
        vec2  c    = vec2(-0.18, 0.02);
        float rim  = abs(length(p - c) - 0.58) - w * 0.92;
        float ctr  = abs(length(p - c) - 0.18) - w * 0.82;
        float spkL = segmentDist(p, c + vec2(-0.58, 0.0), c + vec2(-0.18, 0.0)) - w * 0.82;
        float spkR = segmentDist(p, c + vec2( 0.18, 0.0), c + vec2( 0.58, 0.0)) - w * 0.82;
        float spkB = segmentDist(p, c + vec2( 0.0, 0.18), c + vec2( 0.0, 0.58)) - w * 0.82;
        float stem = segmentDist(p, vec2(0.64, -0.38), vec2(0.64, 0.10)) - w * 1.15;
        float dotD = length(p - vec2(0.64, 0.34)) - w * 1.25;
        return min(min(min(rim, ctr), min(spkL, min(spkR, spkB))), min(stem, dotD));
    }
    if (kind == 9)
    {
        float shell = abs(roundedBoxSdf(p - vec2(0.0, -0.10), vec2(0.66, 0.32), 0.18)) - w * 0.92;
        float inner = segmentDist(p, vec2(-0.44, -0.38), vec2(-0.44, 0.18)) - w * 0.75;
        float arm   = segmentDist(p, vec2(-0.22,  0.28), vec2( 0.18, 0.66)) - w * 1.05;
        return min(shell, min(inner, arm));
    }
    if (kind == 10)
    {
        float whF   = abs(length(p - vec2(-0.44, 0.26)) - 0.16) - w * 0.85;
        float whR   = abs(length(p - vec2( 0.44, 0.26)) - 0.16) - w * 0.85;
        float sill  = segmentDist(p, vec2(-0.26, 0.26), vec2( 0.26, 0.26)) - w * 0.85;
        float nose  = min(segmentDist(p, vec2(-0.76, 0.24), vec2(-0.62, 0.24)), segmentDist(p, vec2(-0.76, 0.24), vec2(-0.74, 0.04))) - w * 0.85;
        float tail  = min(segmentDist(p, vec2( 0.62, 0.24), vec2( 0.76, 0.24)), segmentDist(p, vec2( 0.76, 0.24), vec2( 0.74, 0.04))) - w * 0.85;
        float roof  = min(segmentDist(p, vec2(-0.32, 0.02), vec2(-0.14, -0.24)),
                      min(segmentDist(p, vec2(-0.14, -0.24), vec2(0.22, -0.24)),
                          segmentDist(p, vec2( 0.22, -0.24), vec2(0.40,  0.02)))) - w * 0.85;
        float hood  = (subMode < 0.5)
            ? (segmentDist(p, vec2(-0.32, 0.02), vec2(-0.72, -0.28)) - w * 0.95)
            : (segmentDist(p, vec2(-0.74, 0.04), vec2(-0.32,  0.02)) - w * 0.85);
        float trunk = (subMode >= 0.5)
            ? (segmentDist(p, vec2( 0.40, 0.02), vec2( 0.72, -0.28)) - w * 0.95)
            : (segmentDist(p, vec2( 0.40, 0.02), vec2( 0.74,  0.04)) - w * 0.85);
        return min(min(min(whF, whR), min(sill, roof)), min(min(nose, tail), min(hood, trunk)));
    }
    if (kind == 11 || kind == 12)
    {
        vec2  q     = (kind == 11 && subMode >= 0.5) ? (p - vec2(0.0, -0.24)) : p;
        float k     = (kind == 11 && subMode >= 0.5) ? 0.74 : 0.92;
        vec2  c     = q / k;
        float body  = roundedBoxSdf(c - vec2(0.0, 0.10), vec2(0.68, 0.22), 0.10);
        float cabW  = clamp(0.46 - (c.y + 0.22) * 0.30, 0.28, 0.56);
        float cabin = roundedBoxSdf(c - vec2(0.0, -0.22), vec2(cabW, 0.20), 0.08);
        float tires = roundedBoxSdf(vec2(abs(c.x) - 0.52, c.y - 0.36), vec2(0.13, 0.14), 0.04);
        float hull  = min(body, min(cabin, tires));
        if (kind == 12)
        {
            float bolt = lightningPolygonSdf((c - vec2(0.0, -0.02)) / 0.46) * 0.46;
            return max(hull, -bolt) * k;
        }
        float winW  = clamp(0.35 - (c.y + 0.22) * 0.22, 0.20, 0.44);
        float win   = roundedBoxSdf(c - vec2(0.0, -0.22), vec2(winW, 0.11), 0.04);
        float lamps = length(vec2(abs(c.x) - 0.44, c.y - 0.08)) - 0.085;
        float carD  = max(hull, -min(win, lamps)) * k;
        if (subMode >= 0.5)
        {
            float sx   = 0.13 * sin((p.y - 0.16) * 9.5);
            float skid = (p.y >= 0.16 && p.y <= 0.74) ? (min(abs(p.x - (-0.34 + sx)), abs(p.x - (0.34 + sx))) - w * 0.92) : 1.0;
            return min(carD, skid);
        }
        return carD;
    }
    if (kind == 13)
    {
        float sideR = arcStrokeSdf(p, 0.68, 0.0, 0.72, w * 0.92);
        float sideL = arcStrokeSdf(p, 0.68, kPi, 0.72, w * 0.92);
        float bot   = segmentDist(p, vec2(-0.46,  0.52), vec2( 0.46,  0.52)) - w * 0.92;
        float lipL  = segmentDist(p, vec2(-0.50, -0.46), vec2(-0.32, -0.46)) - w * 0.92;
        float lipR  = segmentDist(p, vec2( 0.32, -0.46), vec2( 0.50, -0.46)) - w * 0.92;
        float d     = min(min(sideR, sideL), min(bot, min(lipL, lipR)));
        for (int k = -2; k <= 2; k++)
        {
            float cx = float(k) * 0.19;
            d = min(d, segmentDist(p, vec2(cx, 0.52), vec2(cx, 0.64)) - w * 0.75);
        }
        if (subMode >= 0.5)
        {
            d = min(d, min(segmentDist(p, vec2(0.0, -0.30), vec2(0.0, 0.08)) - w * 1.15, length(p - vec2(0.0, 0.30)) - w * 1.25));
        }
        return d;
    }
    if (kind == 14)
    {
        vec2  q    = (subMode >= 1.5) ? vec2(-p.x, p.y) : p;
        float lens = segmentDist(q, vec2(0.06, -0.46), vec2(0.06, 0.46)) - w * 0.90;
        vec2  e    = vec2((q.x - 0.06) * 0.76, q.y);
        float dome = arcStrokeSdf(e, 0.46, 0.0, 1.5708, w * 0.85) / 0.88;
        float d    = min(lens, dome);
        if (subMode < 0.5)
        {
            for (int k = -2; k <= 2; k++)
            {
                float ry = float(k) * 0.19;
                d = min(d, segmentDist(q, vec2(-0.74, ry), vec2(-0.12, ry)) - w * 0.80);
            }
        }
        else
        {
            for (int k = -1; k <= 1; k++)
            {
                float ry = float(k) * 0.27;
                d = min(d, segmentDist(q, vec2(-0.74, ry + 0.16), vec2(-0.12, ry)) - w * 0.82);
            }
            float fogW = (abs(q.y) <= 0.54) ? (abs(q.x - (-0.42 + 0.075 * sin(q.y * 8.5))) - w * 0.82) : 1.0;
            d = min(d, fogW);
        }
        return d;
    }
    if (kind == 15)
    {
        float globe = abs(length(p - vec2(0.0, 0.04)) - 0.38) - w * 0.88;
        float cap   = abs(roundedBoxSdf(p - vec2(0.0, -0.44), vec2(0.18, 0.12), 0.03)) - w * 0.82;
        float stem  = segmentDist(p, vec2(0.0, -0.14), vec2(0.0, 0.08)) - w * 1.05;
        float dotD  = length(p - vec2(0.0, 0.24)) - w * 1.15;
        float d     = min(min(globe, cap), min(stem, dotD));
        for (int k = 0; k < 7; k++)
        {
            float a = -0.52 + float(k) * 0.698;
            vec2  u = vec2(cos(a), sin(a));
            d = min(d, segmentDist(p - vec2(0.0, 0.04), u * 0.50, u * 0.68) - w * 0.75);
        }
        return d;
    }
    if (kind == 16)
    {
        float blk   = abs(roundedBoxSdf(p - vec2(0.02, 0.08), vec2(0.40, 0.28), 0.06)) - w * 0.88;
        float sump  = segmentDist(p, vec2(-0.18, 0.46), vec2(0.28, 0.46)) - w * 0.85;
        float sumpL = segmentDist(p, vec2(-0.18, 0.36), vec2(-0.18, 0.46)) - w * 0.85;
        float sumpR = segmentDist(p, vec2( 0.28, 0.36), vec2( 0.28, 0.46)) - w * 0.85;
        float topS  = segmentDist(p, vec2( 0.0, -0.20), vec2( 0.0, -0.38)) - w * 0.85;
        float topB  = segmentDist(p, vec2(-0.24, -0.38), vec2(0.24, -0.38)) - w * 0.85;
        float fanS  = segmentDist(p, vec2(-0.38, 0.06), vec2(-0.58, 0.06)) - w * 0.85;
        float fanB  = segmentDist(p, vec2(-0.58, -0.20), vec2(-0.58, 0.32)) - w * 0.85;
        float snout = abs(roundedBoxSdf(p - vec2(0.54, 0.10), vec2(0.12, 0.18), 0.03)) - w * 0.85;
        return min(min(min(blk, snout), min(sump, min(sumpL, sumpR))), min(min(topS, topB), min(fanS, fanB)));
    }
    if (kind == 17)
    {
        float loopL = abs(length(p - vec2(-0.18, 0.10)) - 0.21) - w * 0.88;
        float loopR = abs(length(p - vec2( 0.18, 0.10)) - 0.21) - w * 0.88;
        float topB  = segmentDist(p, vec2(-0.46, -0.11), vec2(0.46, -0.11)) - w * 0.88;
        float armL  = arcStrokeSdf(p - vec2(-0.46, 0.14), 0.25, -2.30, 0.78, w * 0.88);
        float armR  = arcStrokeSdf(p - vec2( 0.46, 0.14), 0.25, -0.84, 0.78, w * 0.88);
        return min(min(loopL, loopR), min(topB, min(armL, armR)));
    }
    if (kind == 18)
    {
        float can   = abs(roundedBoxSdf(p, vec2(0.46, 0.34), 0.08)) - w * 0.88;
        float pipeL = segmentDist(p, vec2(-0.78, -0.12), vec2(-0.46, -0.12)) - w * 0.88;
        float pipeR = segmentDist(p, vec2( 0.46,  0.12), vec2( 0.76,  0.12)) - w * 0.88;
        float d     = min(can, min(pipeL, pipeR));
        for (int ix = -1; ix <= 1; ix++)
        {
            for (int iy = -1; iy <= 1; iy++)
            {
                d = min(d, length(p - vec2(float(ix) * 0.22, float(iy) * 0.16)) - 0.048);
            }
        }
        return d;
    }
    if (kind == 19)
    {
        float bag   = length(p - vec2(-0.24, -0.30)) - 0.26;
        float head  = length(p - vec2( 0.24, -0.44)) - 0.14;
        float torso = segmentDist(p, vec2( 0.22, -0.22), vec2( 0.06,  0.16)) - w * 1.35;
        float lap   = segmentDist(p, vec2( 0.06,  0.16), vec2(-0.32,  0.16)) - w * 1.25;
        float shin  = segmentDist(p, vec2(-0.32,  0.16), vec2(-0.52,  0.54)) - w * 1.20;
        float seat  = segmentDist(p, vec2( 0.42, -0.26), vec2( 0.22,  0.38)) - w * 0.90;
        return min(min(bag, head), min(min(torso, lap), min(shin, seat)));
    }
    if (kind == 20)
    {
        vec2  c     = vec2(0.0, 0.48);
        float arcO  = arcStrokeSdf(p - c, 0.92, -1.5708, 0.66, w * 0.82);
        float arcI  = arcStrokeSdf(p - c, 0.40, -1.5708, 0.66, w * 0.82);
        float edgeL = segmentDist(p - c, vec2(-0.25, -0.31), vec2(-0.56, -0.73)) - w * 0.82;
        float edgeR = segmentDist(p - c, vec2( 0.25, -0.31), vec2( 0.56, -0.73)) - w * 0.82;
        float jet   = segmentDist(p, vec2(0.0, 0.42), vec2(0.0, -0.58)) - w * 0.78;
        float sprL  = arcStrokeSdf(p - vec2(-0.28, -0.36), 0.28, -0.95, 1.05, w * 0.78);
        float sprR  = arcStrokeSdf(p - vec2( 0.28, -0.36), 0.28, -2.19, 1.05, w * 0.78);
        return min(min(min(arcO, arcI), min(edgeL, edgeR)), min(jet, min(sprL, sprR)));
    }
    if (kind == 21)
    {
        vec2  c     = (subMode >= 0.5) ? (p - vec2(0.10, 0.0)) : p;
        float boxR  = roundedBoxSdf(c - vec2(-0.10, 0.02), vec2(0.28, 0.52), 0.06);
        float winR  = roundedBoxSdf(c - vec2(-0.10, -0.24), vec2(0.17, 0.15), 0.03);
        float base  = roundedBoxSdf(c - vec2(-0.10, 0.56), vec2(0.36, 0.05), 0.02);
        float cabD  = (subMode >= 0.5) ? min(max(boxR, -winR), base) : min(min(abs(boxR) - w * 0.85, abs(winR) - w * 0.75), base);
        float hoseA = segmentDist(c, vec2(0.18, -0.02), vec2(0.42,  0.08)) - w * 0.82;
        float hoseB = segmentDist(c, vec2(0.42,  0.08), vec2(0.42,  0.42)) - w * 0.82;
        float hoseC = segmentDist(c, vec2(0.42,  0.42), vec2(0.26,  0.42)) - w * 0.82;
        float nozz  = segmentDist(c, vec2(0.24, -0.34), vec2(0.42, -0.18)) - w * 0.85;
        float d     = min(cabD, min(min(hoseA, hoseB), min(hoseC, nozz)));
        if (subMode >= 0.5)
        {
            vec2  t   = p - vec2(-0.56, 0.04);
            float arr = fiveVertPolySdf(t, vec2(-0.20, 0.0), vec2(0.06, -0.18), vec2(0.06, 0.18), vec2(0.06, 0.18), vec2(-0.20, 0.0));
            d = min(d, arr);
        }
        return d;
    }
    if (kind == 22)
    {
        float laneL = segmentDist(p, vec2(-0.68, 0.54), vec2(-0.30, -0.52)) - w * 1.05;
        float laneR = segmentDist(p, vec2( 0.68, 0.54), vec2( 0.30, -0.52)) - w * 1.05;
        float d1    = segmentDist(p, vec2(0.0, -0.50), vec2(0.0, -0.28)) - w * 0.90;
        float d2    = segmentDist(p, vec2(0.0, -0.10), vec2(0.0,  0.14)) - w * 0.90;
        float d3    = segmentDist(p, vec2(0.0,  0.32), vec2(0.0,  0.56)) - w * 0.90;
        return min(min(laneL, laneR), min(d1, min(d2, d3)));
    }
    if (kind == 23)
    {
        vec2  q     = vec2(abs(p.x) - 0.46, p.y);
        float shaft = roundedBoxSdf(q - vec2(-0.13, 0.0), vec2(0.16, 0.14), 0.01);
        float head  = fiveVertPolySdf(q, vec2(0.0, -0.32), vec2(0.34, 0.0), vec2(0.0, 0.32), vec2(0.0, 0.14), vec2(0.0, -0.14));
        return abs(min(shaft, head)) - w * 0.78;
    }
    if (subMode < 0.5)
    {
        vec2  c    = vec2(0.06, 0.08);
        float dial = arcStrokeSdf(p - c, 0.58, -1.5708, 2.25, w * 0.90);
        float need = segmentDist(p, c, c + vec2(-0.32, -0.32)) - w * 0.95;
        float arrS = segmentDist(p, vec2(-0.72, -0.72), vec2(-0.42, -0.42)) - w * 0.95;
        float arrA = segmentDist(p, vec2(-0.42, -0.42), vec2(-0.62, -0.42)) - w * 0.85;
        float arrB = segmentDist(p, vec2(-0.42, -0.42), vec2(-0.42, -0.62)) - w * 0.85;
        return min(min(dial, need), min(arrS, min(arrA, arrB)));
    }
    float ramp  = segmentDist(p, vec2(-0.74, 0.18), vec2(0.68, 0.68)) - w * 0.90;
    vec2  r     = p - vec2(0.02, 0.14);
    vec2  cr    = vec2(r.x * 0.94 + r.y * 0.34, -r.x * 0.34 + r.y * 0.94);
    float carB  = abs(roundedBoxSdf(cr, vec2(0.38, 0.13), 0.06)) - w * 0.80;
    float carT  = abs(roundedBoxSdf(cr - vec2(0.0, -0.16), vec2(0.22, 0.10), 0.05)) - w * 0.75;
    float dialH = arcStrokeSdf(p - vec2(-0.46, -0.44), 0.24, -1.5708, 2.10, w * 0.75);
    return min(min(ramp, dialH), min(carB, carT));
}

vec2 evaluateMandalaFiligree(vec2 localPos, float innerR, float outerR)
{
    float spanR = max(outerR - innerR, 1.0);
    float rad   = length(localPos);
    float ur    = clamp((rad - innerR) / spanR, 0.0, 1.0);
    float theta = atan(localPos.y, localPos.x);
    const float halfPi = 1.57079632679;

    float ringDist = min(
        min(abs(ur - 0.018), abs(ur - 0.048)),
        min(min(abs(ur - 0.258), abs(ur - 0.288)), abs(ur - 0.982))) * spanR;
    float lineMask = clamp(1.15 - ringDist, 0.0, 1.0);

    if (ur > 0.048 && ur < 0.258)
    {
        float scrollCoord = (theta + halfPi) * (28.0 / kTwoPi);
        float scrollIdx   = floor(scrollCoord);
        float su          = (scrollCoord - scrollIdx) - 0.5;
        float sv          = (ur - 0.153) / 0.105;
        float chiral      = (mod(abs(scrollIdx), 2.0) < 1.0) ? 1.0 : -1.0;

        vec2  eyeVec = vec2(su * 1.65, sv * 0.88 + 0.08);
        float rho    = length(eyeVec);
        float phi    = atan(eyeVec.y, eyeVec.x * chiral);
        float coil   = abs(fract(rho * 2.35 - phi / kTwoPi) - 0.5) * 2.0;
        float coilPx = (1.0 - coil) * 3.4;
        float sMask  = clamp(1.10 - coilPx, 0.0, 1.0) * smoothstep(1.18, 0.82, rho);
        float stemPx = abs(abs(su) - 0.48) * (rad * kTwoPi / 28.0);
        lineMask = max(lineMask, max(sMask, clamp(0.95 - stemPx, 0.0, 1.0) * 0.75));
    }

    float sectorCoord   = (theta + halfPi) * (14.0 / kTwoPi) + 0.5;
    float asVal         = abs(fract(sectorCoord) - 0.5) * 2.0;
    float sectorWidthPx = max(rad * (kTwoPi / 14.0) * 0.5, 4.0);

    if (ur >= 0.288 && ur <= 0.982)
    {
        float archOuter = 0.915 - 0.627 * pow(max(asVal, 1.0e-4), 0.88);
        float archMid   = 0.815 - 0.527 * pow(max(asVal, 1.0e-4), 0.88);
        float archInner = 0.665 - 0.377 * pow(max(asVal, 1.0e-4), 0.90);

        float dOuter = abs(ur - archOuter) * spanR * 0.72;
        float dMid   = abs(ur - archMid)   * spanR * 0.72;
        float dInner = abs(ur - archInner) * spanR * 0.72;
        float aStroke = clamp(1.15 - min(dOuter, min(dMid, dInner)), 0.0, 1.0);

        if (ur < archOuter && ur > archMid)
        {
            float rungWave = abs(fract((ur + asVal * 0.35) * 24.0) - 0.5) * 2.0;
            aStroke = max(aStroke, clamp((rungWave - 0.66) * 3.0, 0.0, 1.0) * 0.78);
        }
        if (ur < archMid && ur > archInner && asVal < 0.42)
        {
            vec2 heartP = vec2((asVal - 0.14) * 3.2, (ur - (archInner + 0.07)) * 9.5);
            float heartR = abs(length(heartP) - 0.42) * 5.2;
            aStroke = max(aStroke, clamp(1.10 - heartR, 0.0, 1.0) * 0.90);
        }
        if (ur < archInner)
        {
            float spinePx = asVal * sectorWidthPx;
            float ribWave = abs(fract((ur - asVal * 0.22) * 30.0) - 0.5) * 2.0;
            aStroke = max(aStroke, clamp(0.95 - spinePx, 0.0, 1.0) * 0.85);
            aStroke = max(aStroke, clamp((ribWave - 0.68) * 3.2, 0.0, 1.0) * 0.72);
        }

        float bs       = 1.0 - asVal;
        float spireOut = 0.835 - 0.547 * pow(max(bs, 1.0e-4), 0.90);
        float spireIn  = 0.725 - 0.437 * pow(max(bs, 1.0e-4), 0.90);
        if (ur > archOuter)
        {
            float dSpire = min(abs(ur - spireOut), abs(ur - spireIn)) * spanR * 0.74;
            aStroke = max(aStroke, clamp(1.10 - dSpire, 0.0, 1.0));
            float rayWave = abs(fract(asVal * 7.0) - 0.5) * 2.0;
            float valSpine = bs * sectorWidthPx;
            aStroke = max(aStroke, clamp(0.95 - valSpine, 0.0, 1.0) * step(ur, spireOut));
            aStroke = max(aStroke, clamp((rayWave - 0.68) * 3.0, 0.0, 1.0) * 0.68);
        }
        lineMask = max(lineMask, aStroke);
    }

    float pipDx = asVal * sectorWidthPx;
    float pipDy = abs(ur - 0.942) * spanR;
    float diamondPip = clamp(0.85 - ((pipDx + pipDy * 0.85) - 3.4), 0.0, 1.0);
    return vec2(clamp(lineMask, 0.0, 1.0), diamondPip);
}

vec2 quadraticBezierSdfAndT(vec2 pos, vec2 A, vec2 B, vec2 C)
{
    vec2 a = B - A;
    vec2 b = A - 2.0 * B + C;
    vec2 c = a * 2.0;
    vec2 d = A - pos;
    float bb = dot(b, b);
    if (bb < 1.0e-5)
    {
        vec2 ac = C - A;
        float tLin = clamp(dot(pos - A, ac) / max(dot(ac, ac), 1.0e-5), 0.0, 1.0);
        return vec2(length((A + ac * tLin) - pos), tLin);
    }
    float kk = 1.0 / bb;
    float kx = kk * dot(a, b);
    float ky = kk * (2.0 * dot(a, a) + dot(d, b)) / 3.0;
    float kz = kk * dot(d, a);

    float p  = ky - kx * kx;
    float p3 = p * p * p;
    float q  = kx * (2.0 * kx * kx - 3.0 * ky) + kz;
    float h  = q * q + 4.0 * p3;

    float bestDist = 1.0e9;
    float bestT = 0.0;
    if (h >= 0.0)
    {
        float sh = sqrt(h);
        vec2 x = (vec2(sh, -sh) - q) * 0.5;
        vec2 uv = sign(x) * pow(abs(x), vec2(1.0 / 3.0));
        float t = clamp(uv.x + uv.y - kx, 0.0, 1.0);
        vec2 qPos = d + (c + b * t) * t;
        bestDist = length(qPos);
        bestT = t;
    }
    else
    {
        float z = sqrt(-p);
        float v = acos(clamp(q / (p * z * 2.0), -1.0, 1.0)) / 3.0;
        float m = cos(v);
        float n = sin(v) * 1.732050808;
        vec3 tCand = clamp(vec3(m + m, -n - m, n - m) * z - kx, vec3(0.0), vec3(1.0));
        vec2 q0 = d + (c + b * tCand.x) * tCand.x;
        vec2 q1 = d + (c + b * tCand.y) * tCand.y;
        float d0 = dot(q0, q0);
        float d1 = dot(q1, q1);
        if (d0 < d1) { bestDist = sqrt(d0); bestT = tCand.x; }
        else         { bestDist = sqrt(d1); bestT = tCand.y; }
    }
    return vec2(bestDist, bestT);
}

void main()
{
    float clipDist = max(
        max(vClipScissor.x - vSurfacePx.x, vSurfacePx.x - vClipScissor.z),
        max(vClipScissor.y - vSurfacePx.y, vSurfacePx.y - vClipScissor.w)
    );
    float scissorWeight = clamp(0.5 - clipDist, 0.0, 1.0);
    if (scissorWeight <= 1.0e-4) discard;

    int cat = int(vShapeParams0.x + 0.5);
    vec4 res = vec4(0.0);

    if (cat == 0)
    {
        float sd;
        if (vShapeParams1.w >= 0.5)
        {
            float ch = min(vShapeParams0.z, min(vHalfExtentPx.x, vHalfExtentPx.y));
            vec2 ap = abs(vLocalPx);
            float boxD = max(ap.x - vHalfExtentPx.x, ap.y - vHalfExtentPx.y);
            float bevD = ((ap.x - vHalfExtentPx.x) + (ap.y - vHalfExtentPx.y) + ch) * 0.70710678;
            sd = (ch > 0.01) ? max(boxD, bevD) : boxD;
        }
        else
        {
            sd = roundedBoxSdf(vLocalPx, vHalfExtentPx, vShapeParams0.z);
        }
        float outerOp = aaOpacity(sd);
        float gradT = 0.0;
        if (vShapeParams1.x > 0.5 && vShapeParams1.x < 1.5)
            gradT = clamp((vLocalPx.y + vHalfExtentPx.y) / max(2.0 * vHalfExtentPx.y, 1.0), 0.0, 1.0);
        else if (vShapeParams1.x >= 1.5 && vShapeParams1.x < 2.5)
            gradT = clamp((vLocalPx.x + vHalfExtentPx.x) / max(2.0 * vHalfExtentPx.x, 1.0), 0.0, 1.0);
        else if (vShapeParams1.x >= 2.5)
            gradT = clamp(length(vLocalPx / max(vHalfExtentPx, vec2(1.0))), 0.0, 1.0);

        vec4 interiorCol = (vShapeParams0.w > 0.05) ? vPrimaryRgba : mix(vPrimaryRgba, vSecondaryRgba, gradT);
        if (vShapeParams1.z > 1.25)
        {
            float pitch = vShapeParams1.z;
            vec2 gridCell = fract((vSurfacePx + vec2(512.0)) / pitch) - vec2(0.5);
            float dotDist = length(gridCell) * pitch - (pitch * 0.28);
            float dotMask = clamp(0.5 - dotDist / 0.80, 0.0, 1.0);
            vec4 baseDark = vec4(interiorCol.rgb * 0.14, interiorCol.a * 0.92);
            interiorCol = mix(baseDark, interiorCol, dotMask);
        }

        vec4 fillCol = interiorCol;
        if (vShapeParams0.w > 0.05)
        {
            float bm = clamp(0.5 + (sd + vShapeParams0.w) / max(fwidth(sd), 0.75), 0.0, 1.0);
            fillCol = mix(interiorCol, vSecondaryRgba, bm);
        }
        float halo = 0.0;
        if (vShapeParams1.y > 0.25 && sd > 0.0)
            halo = exp(-sd / max(vShapeParams1.y * 0.45, 0.5)) * 0.36 * vPrimaryRgba.a;

        res = vec4(fillCol.rgb, clamp(fillCol.a * outerOp + halo, 0.0, 1.0));
    }
    else if (cat == 1)
    {
        float inR = vShapeParams0.z;
        float outR = vShapeParams0.w;
        float meanR = 0.5 * (inR + outR);
        float halfW = max(0.5, 0.5 * (outR - inR));
        float startA = vShapeParams1.x;
        float sweepA = vShapeParams1.y;
        float absSw = clamp(abs(sweepA), 1.0e-4, 6.2830);
        float relMid = wrapAngleSigned(atan(vLocalPx.y, vLocalPx.x) - (startA + 0.5 * sweepA));
        float prog = clamp((sweepA >= 0.0 ? (relMid + 0.5 * absSw) : (0.5 * absSw - relMid)) / absSw, 0.0, 1.0);

        float sd;
        if (abs(relMid) <= 0.5 * absSw)
        {
            sd = abs(length(vLocalPx) - meanR) - halfW;
        }
        else
        {
            float ea = startA;
            float eb = startA + sweepA;
            if (vShapeParams1.w >= 0.5)
            {
                float c0 = length(vLocalPx - vec2(cos(ea), sin(ea)) * meanR);
                float c1 = length(vLocalPx - vec2(cos(eb), sin(eb)) * meanR);
                sd = min(c0, c1) - halfW;
            }
            else
            {
                float d0 = segmentDist(vLocalPx, vec2(cos(ea), sin(ea)) * inR, vec2(cos(ea), sin(ea)) * outR);
                float d1 = segmentDist(vLocalPx, vec2(cos(eb), sin(eb)) * inR, vec2(cos(eb), sin(eb)) * outR);
                sd = min(d0, d1) - 0.5;
            }
        }
        float core = aaOpacity(sd);
        if (vShapeParams0.y >= 0.5)
        {
            vec2 mf = evaluateMandalaFiligree(vLocalPx, inR, outR);
            if (vShapeParams0.y < 1.5)
            {
                float endFade = smoothstep(0.0, 0.13, min(prog, 1.0 - prog));
                vec3 baseDark = vec3(0.032, 0.038, 0.056);
                vec3 lineTint = mix(vPrimaryRgba.rgb, vSecondaryRgba.rgb, mf.x);
                vec3 mixedRgb = mix(baseDark, lineTint, mf.x * 0.92);
                mixedRgb      = mix(mixedRgb, vec3(0.74, 0.59, 0.38), mf.y * 0.90);
                res = vec4(mixedRgb, core * endFade * vPrimaryRgba.a);
            }
            else
            {
                float startFade = smoothstep(0.0, 0.16, prog * max(absSw / 4.468, 0.20));
                float nGlow     = pow(prog, 2.2);
                vec3 darkVoid   = vec3(0.045, 0.036, 0.030) + vec3(0.10, 0.07, 0.04) * nGlow;
                vec3 goldStroke = mix(vPrimaryRgba.rgb, vSecondaryRgba.rgb, clamp(0.25 + 0.75 * nGlow, 0.0, 1.0));
                vec3 mixedRgb   = mix(darkVoid, goldStroke, mf.x);
                mixedRgb        = mix(mixedRgb, vec3(1.0, 0.95, 0.84), mf.y);
                res = vec4(mixedRgb, core * startFade * vPrimaryRgba.a);
            }
        }
        else
        {
            float halo = (vShapeParams1.z > 0.25 && sd > 0.0)
                ? exp(-sd / max(vShapeParams1.z * 0.42, 0.5)) * 0.38
                : 0.0;
            vec4 col = mix(vPrimaryRgba, vSecondaryRgba, prog);
            res = vec4(col.rgb, clamp(col.a * core + halo * col.a, 0.0, 1.0));
        }
    }
    else if (cat == 2)
    {
        float majIn = vShapeParams0.z;
        float outR  = vShapeParams0.w;
        float startA= vShapeParams1.x;
        float sweepA= vShapeParams1.y;
        float tCnt  = max(2.0, vShapeParams1.z);
        float stride= max(1.0, floor(vShapeParams1.w));
        float redF  = fract(vShapeParams1.w);
        float absSw = max(abs(sweepA), 1.0e-4);
        float relMid= wrapAngleSigned(atan(vLocalPx.y, vLocalPx.x) - (startA + 0.5 * sweepA));
        float normU = (sweepA >= 0.0 ? (relMid + 0.5 * absSw) : (0.5 * absSw - relMid)) / absSw;
        float nearI = clamp(round(normU * (tCnt - 1.0)), 0.0, tCnt - 1.0);
        float tFrac = nearI / (tCnt - 1.0);
        float tAng  = startA + sweepA * tFrac;
        bool isMaj  = abs(nearI - stride * round(nearI / stride)) < 0.25;
        float inR   = isMaj ? majIn : mix(outR, majIn, 0.52);
        float hw    = isMaj ? vShapeParams0.y : (vShapeParams0.y * 0.56);
        vec2 dir    = vec2(cos(tAng), sin(tAng));
        float proj  = clamp(dot(vLocalPx, dir), inR, outR);
        float sd    = length(vLocalPx - dir * proj) - hw;
        vec4 col    = (tFrac >= redF - 1.0e-3) ? vSecondaryRgba : vPrimaryRgba;
        if (!isMaj && tFrac < redF) col.a *= 0.65;
        res = vec4(col.rgb, col.a * aaOpacity(sd));
    }
    else if (cat == 3)
    {
        float ang   = vShapeParams0.y;
        float rootW = vShapeParams0.z;
        float tipR  = vShapeParams0.w;
        float inR   = vShapeParams1.z;
        float tipW  = max(0.6, vShapeParams1.w);
        vec2 dir    = vec2(cos(ang), sin(ang));
        float along = clamp(dot(vLocalPx, dir), inR, tipR);
        float hw    = mix(rootW, tipW, clamp((along - inR) / max(tipR - inR, 1.0), 0.0, 1.0));
        float sd    = length(vLocalPx - dir * along) - hw;
        float core  = aaOpacity(sd);
        float halo  = (sd > 0.0) ? exp(-sd * 0.35) * 0.42 * vPrimaryRgba.a : 0.0;
        res = vec4(vPrimaryRgba.rgb, clamp(core * vPrimaryRgba.a + halo, 0.0, 1.0));
    }
    else if (cat == 4)
    {
        float arm = vShapeParams0.z;
        float hw  = vShapeParams0.w;
        float apx = vShapeParams1.x;
        float sd  = segmentDist(vec2(vLocalPx.x, abs(vLocalPx.y)), vec2(-apx, arm), vec2(apx, 0.0)) - hw;
        float op  = aaOpacity(sd);
        float halo= (vShapeParams1.y > 0.25 && sd > 0.0)
            ? exp(-sd / max(vShapeParams1.y * 0.42, 0.5)) * 0.40 * vPrimaryRgba.a
            : 0.0;
        res = vec4(vPrimaryRgba.rgb, clamp(op * vPrimaryRgba.a + halo, 0.0, 1.0));
    }
    else if (cat == 5)
    {
        vec2 A = vec2(vShapeParams0.y, vShapeParams0.z);
        vec2 B = vShapeParams1.xy;
        vec2 C = vShapeParams1.zw;
        vec2 bt = quadraticBezierSdfAndT(vLocalPx, A, B, C);
        float sd = bt.x - vShapeParams0.w;
        float op = aaOpacity(sd);
        float halo = (sd > 0.0) ? exp(-sd * 0.38) * 0.32 : 0.0;
        vec4 col = mix(vPrimaryRgba, vSecondaryRgba, bt.y);
        res = vec4(col.rgb, clamp(col.a * (op + halo), 0.0, 1.0));
    }
    else if (cat == 6)
    {
        vec2 quv = clamp((vLocalPx + vHalfExtentPx) / max(2.0 * vHalfExtentPx, vec2(1.0e-3)), vec2(0.0), vec2(1.0));
        vec2 suv = mix(vShapeParams0.zw, vShapeParams1.xy, quv);
        vec3 msdf = texture(uTypefaceSheet, suv).rgb;
        float sig = max(min(msdf.r, msdf.g), min(max(msdf.r, msdf.g), msdf.b)) - 0.5 + vShapeParams1.z;
        vec2 unitRange = vec2(max(uDistanceRangePx, 1.0)) / vec2(textureSize(uTypefaceSheet, 0));
        vec2 dxUv = dFdx(suv);
        vec2 dyUv = dFdy(suv);
        vec2 uvPerPx = max(vec2(length(vec2(dxUv.x, dyUv.x)), length(vec2(dxUv.y, dyUv.y))), vec2(1.0e-6));
        vec2 screenTexSize = vec2(1.0) / uvPerPx;
        float screenPxRange = max(0.5 * dot(unitRange, screenTexSize), 1.0);
        float screenPxDist = sig * screenPxRange;
        float op = clamp(screenPxDist + 0.5, 0.0, 1.0);
        float coreA = vPrimaryRgba.a * op;
        float haloA = 0.0;
        if (vShapeParams1.w > 0.02 && screenPxDist < 0.5)
            haloA = exp(min(screenPxDist, 0.0) * 0.42) * vShapeParams1.w * vSecondaryRgba.a * (1.0 - op);
        float outA = clamp(coreA + haloA, 0.0, 1.0);
        vec3 col = (haloA > 1.0e-4)
            ? (vPrimaryRgba.rgb * coreA + vSecondaryRgba.rgb * haloA) / max(coreA + haloA, 1.0e-4)
            : vPrimaryRgba.rgb;
        res = vec4(col, outA);
    }
    else if (cat == 7)
    {
        float segs  = max(1.0, round(vShapeParams0.z));
        float ratio = clamp(vShapeParams0.w, 0.0, 1.0);
        float gap   = vShapeParams1.x;
        bool vert   = (vShapeParams1.z >= 0.5);
        vec2 norm   = clamp((vLocalPx + vHalfExtentPx) / max(2.0 * vHalfExtentPx, vec2(1.0)), vec2(0.0), vec2(0.9999));
        float axisC = vert ? (1.0 - norm.y) : norm.x;
        float span  = vert ? (2.0 * vHalfExtentPx.y) : (2.0 * vHalfExtentPx.x);
        float pitch = span / segs;
        float idx   = floor(axisC * segs);
        float ctr   = vert ? (0.5 * span - (idx + 0.5) * pitch) : (-0.5 * span + (idx + 0.5) * pitch);
        float locA  = (vert ? vLocalPx.y : vLocalPx.x) - ctr;
        float chalf = max(0.8, 0.5 * pitch - 0.5 * gap);
        vec2 cellP  = vert ? vec2(vLocalPx.x, locA) : vec2(locA, vLocalPx.y);
        vec2 cellH  = vert ? vec2(vHalfExtentPx.x, chalf) : vec2(chalf, vHalfExtentPx.y);
        float sd    = roundedBoxSdf(cellP, cellH, vShapeParams1.y);
        float op    = aaOpacity(sd);
        bool lit    = (idx < round(ratio * segs));
        vec4 col    = lit ? mix(vPrimaryRgba, vSecondaryRgba, (idx + 0.5) / segs) : vec4(vPrimaryRgba.rgb * 0.18, 0.30);
        res = vec4(col.rgb, col.a * op);
    }
    else if (cat == 8)
    {
        float outR = vShapeParams0.z;
        float hw   = vShapeParams0.w;
        float rlen = length(vLocalPx);
        float ring = min(abs(rlen - outR) - hw, abs(rlen - outR * 0.52) - hw * 0.75);
        float ch   = min(abs(vLocalPx.x) - hw * 0.65, abs(vLocalPx.y) - hw * 0.65);
        float gridS= min(ring, max(ch, rlen - outR * 1.08));
        float dotD = length(vLocalPx - vShapeParams1.xy) - vShapeParams1.z;
        float ga   = aaOpacity(gridS) * vPrimaryRgba.a;
        float da   = aaOpacity(dotD) * vSecondaryRgba.a;
        float halo = (dotD > 0.0) ? exp(-dotD * 0.30) * 0.45 * vSecondaryRgba.a : 0.0;
        vec3 col   = mix(vPrimaryRgba.rgb, vSecondaryRgba.rgb, clamp((da + halo) / max(ga + da + halo, 1.0e-4), 0.0, 1.0));
        res = vec4(col, clamp(max(ga, da + halo), 0.0, 1.0));
    }
    else if (cat == 9)
    {
        float nu  = clamp((vLocalPx.x + vHalfExtentPx.x) / max(2.0 * vHalfExtentPx.x, 1.0), 0.0, 1.0);
        float smp = texture(uWaveformStrip, vec2(nu, vShapeParams0.z)).r;
        float wy  = mix(vHalfExtentPx.y * 0.82, -vHalfExtentPx.y * 0.82, smp);
        float sd  = abs(vLocalPx.y - wy) - vShapeParams0.w;
        float la  = aaOpacity(sd);
        float fill= (vLocalPx.y >= wy)
            ? vShapeParams1.x * (1.0 - clamp((vLocalPx.y - wy) / max(2.0 * vHalfExtentPx.y, 1.0), 0.0, 1.0))
            : 0.0;
        vec4 col = mix(vPrimaryRgba, vSecondaryRgba, smp);
        res = vec4(col.rgb, clamp(max(la * col.a, fill * col.a), 0.0, 1.0));
    }
    else if (cat == 10)
    {
        float sd = roundedBoxSdf(vLocalPx, vHalfExtentPx, vShapeParams0.z);
        float op = aaOpacity(sd);
        vec2 nuv = clamp((vLocalPx + vHalfExtentPx) / max(2.0 * vHalfExtentPx, vec2(1.0)), vec2(0.0), vec2(1.0));
        float sampleU = (vShapeParams1.y > 0.5) ? nuv.x : (1.0 - nuv.x);
        // Flip Y because WebGL FBO texture has v=0 at bottom
        vec4 camTexel = texture(uAuxCameraFeed, vec2(sampleU, 1.0 - nuv.y));
        if (vShapeParams1.x > 0.5)
        {
            vec2  edgeUv       = abs(nuv - vec2(0.5)) * 2.0;
            float stageFeather = (1.0 - smoothstep(0.76, 0.99, edgeUv.x)) * (1.0 - smoothstep(0.74, 0.99, edgeUv.y));
            vec3  straightRgb  = (camTexel.a > 1.0e-3) ? min(camTexel.rgb / camTexel.a, vec3(1.0)) : vec3(0.0);
            res = vec4(straightRgb * vPrimaryRgba.rgb, op * vPrimaryRgba.a * camTexel.a * stageFeather);
        }
        else
        {
            vec3 camRgb = camTexel.rgb;
            if (vShapeParams0.w > 0.5 && vShapeParams1.y < 0.5)
            {
                float leftRail  = abs(nuv.x - mix(0.18, 0.36, 1.0 - nuv.y)) - 0.006;
                float rightRail = abs(nuv.x - mix(0.82, 0.64, 1.0 - nuv.y)) - 0.006;
                float railMask  = clamp(1.0 - min(leftRail, rightRail) / 0.005, 0.0, 1.0) * step(0.40, nuv.y);
                vec3 railCol    = mix(vec3(0.24, 0.92, 0.56), vec3(1.0, 0.34, 0.28), clamp((nuv.y - 0.52) * 2.2, 0.0, 1.0));
                camRgb = mix(camRgb, railCol, railMask * 0.90);
            }
            else if (vShapeParams0.w > 0.001)
            {
                vec2 cuv = nuv * 2.0 - 1.0;
                camRgb *= (1.0 - vShapeParams0.w * dot(cuv, cuv) * 0.24);
            }
            res = vec4(camRgb * vPrimaryRgba.rgb, op * vPrimaryRgba.a);
        }
    }
    else if (cat == 11)
    {
        float ny = vLocalPx.y / max(vHalfExtentPx.y, 1.0);
        float taper = 0.74 - 0.12 * ny * ny + 0.08 * sin(ny * 2.6);
        float bd = roundedBoxSdf(vLocalPx, vec2(vHalfExtentPx.x * taper, vHalfExtentPx.y * 0.94), min(vHalfExtentPx.x, vHalfExtentPx.y) * 0.34);
        float fill = aaOpacity(bd);
        float brd = clamp(1.0 - abs(bd) / 1.6, 0.0, 1.0);
        vec3 col = mix(vPrimaryRgba.rgb, vSecondaryRgba.rgb, brd);
        res = vec4(col, clamp(fill * vPrimaryRgba.a + brd * vSecondaryRgba.a, 0.0, 1.0));
    }
    else if (cat == 12)
    {
        int variant  = int(vShapeParams0.z + 0.5);
        float paramA = vShapeParams0.w;
        float paramB = vShapeParams1.x;
        float paramC = vShapeParams1.y;
        float rad    = max(min(vHalfExtentPx.x, vHalfExtentPx.y), 1.0);

        if (variant == 0)
        {
            float cr     = rad * 0.14;
            float outerD = regularOctagonSdf(vLocalPx, rad * 0.92 - cr) - cr;
            float innerD = regularOctagonSdf(vLocalPx, rad * 0.72 - cr * 0.8) - cr * 0.8;
            float outerM = aaOpacity(outerD);
            float innerM = aaOpacity(innerD);
            float bevel  = clamp(1.0 - abs(innerD) / 1.6, 0.0, 1.0) * 0.25;
            vec3 col     = mix(vPrimaryRgba.rgb, vSecondaryRgba.rgb, innerM) + vec3(bevel, bevel * 0.6, bevel * 0.5);
            res = vec4(col, outerM * vPrimaryRgba.a);
        }
        else if (variant == 1)
        {
            float sphereD = length(vLocalPx) - rad * 0.96;
            float sphereM = aaOpacity(sphereD);
            vec2 normP    = vLocalPx / (rad * 0.96);
            float fill01  = clamp(paramA, 0.04, 0.96);
            float phase   = paramB;
            float baseY   = (0.86 - 1.72 * fill01) * (rad * 0.96);
            float waveB   = baseY + sin(normP.x * 3.4 - phase * 1.15 + 0.9) * (rad * 0.055);
            float waveF   = baseY + sin(normP.x * 3.1 + phase) * (rad * 0.065);

            vec3 glassCol = mix(vec3(0.075, 0.105, 0.145), vec3(0.115, 0.160, 0.215), clamp(0.5 - 0.5 * normP.y, 0.0, 1.0));
            float backM   = clamp(0.5 + (vLocalPx.y - waveB) / 1.3, 0.0, 1.0);
            float frontM  = clamp(0.5 + (vLocalPx.y - waveF) / 1.3, 0.0, 1.0);
            float depthT  = clamp((vLocalPx.y - waveF) / max(rad * 1.1, 1.0), 0.0, 1.0);

            vec3 col = mix(glassCol, vec3(0.28, 0.68, 0.88), backM * 0.58);
            col      = mix(col, mix(vec3(0.15, 0.50, 0.72), vec3(0.06, 0.20, 0.32), depthT), frontM * 0.92);
            float men = exp(-abs(vLocalPx.y - waveF) * 0.65) * 0.42;
            float rim = clamp(1.0 - abs(sphereD + 1.1) / 1.6, 0.0, 1.0) * (0.22 + 0.14 * max(0.0, -normP.y));
            col += vec3(0.45, 0.85, 1.0) * men + vec3(0.55, 0.75, 0.92) * rim;
            res = vec4(col, sphereM * vPrimaryRgba.a);
        }
        else if (variant == 2)
        {
            vec2 shifted = vLocalPx - vec2(0.0, rad * 0.24);
            float dropD  = unevenDropSdf(shifted, rad * 0.48, rad * 0.055, rad * 0.84);
            float spec   = clamp(1.0 - length((vLocalPx - vec2(-rad * 0.14, rad * 0.20)) / (rad * 0.22)), 0.0, 1.0) * 0.22;
            res = vec4(clamp(vPrimaryRgba.rgb + spec, 0.0, 1.0), aaOpacity(dropD) * vPrimaryRgba.a);
        }
        else if (variant == 3)
        {
            float dialD  = length(vLocalPx) - rad * 0.96;
            float dialM  = aaOpacity(dialD);
            vec2 origin  = vec2(0.0, rad * 0.48);
            vec2 rel     = vLocalPx - origin;
            float distO  = length(rel);
            float ang    = wrapAngleSigned(atan(rel.x, -rel.y) - paramA);
            float halfB  = 0.56;

            vec3 col     = vec3(0.082, 0.096, 0.110);
            float r1     = clamp(1.15 - abs(distO - rad * 0.46), 0.0, 1.0);
            float r2     = clamp(1.15 - abs(distO - rad * 0.88), 0.0, 1.0);
            float r3     = clamp(1.15 - abs(distO - rad * 1.30), 0.0, 1.0);
            float ringM  = max(max(r1, r2), r3);
            col = mix(col, vec3(0.19, 0.22, 0.25), ringM * step(rad * 0.20, distO));

            float fanAng = clamp((halfB - abs(ang)) / 0.055, 0.0, 1.0);
            float fanRad = clamp((distO - rad * 0.16) / (rad * 0.08), 0.0, 1.0) * clamp((rad * 1.34 - distO) / (rad * 0.08), 0.0, 1.0);
            float fanM   = fanAng * fanRad;
            vec3 greenG  = vec3(0.22, 0.86, 0.36);
            col = mix(col, greenG * mix(0.32, 0.78, clamp(distO / (rad * 1.28), 0.0, 1.0)), fanM * 0.62);
            col += greenG * (ringM * fanM * 0.52);

            if (paramB > 0.5)
            {
                vec2 blipP = origin + vec2(sin(paramA + 0.12), -cos(paramA + 0.12)) * (rad * 0.88);
                col = mix(col, vec3(0.75, 1.0, 0.80), aaOpacity(length(vLocalPx - blipP) - rad * 0.075));
            }

            float bullOut  = aaOpacity(abs(distO - rad * 0.125) - rad * 0.022);
            float bullGap  = aaOpacity(distO - rad * 0.10);
            float bullCore = aaOpacity(distO - rad * 0.055);
            col = mix(col, vec3(0.06, 0.08, 0.09), bullGap);
            col = mix(col, vec3(0.34, 0.94, 0.46), max(bullOut, bullCore));
            col += vec3(clamp(1.0 - abs(dialD + 0.8) / 1.4, 0.0, 1.0) * 0.18);
            res = vec4(col, dialM * vPrimaryRgba.a);
        }
        else if (variant == 4)
        {
            float outerD = length(vLocalPx) - rad * 0.96;
            float wellD  = length(vLocalPx) - rad * 0.80;
            float vig    = clamp(length(vLocalPx) / (rad * 0.80), 0.0, 1.0);
            vec3 col     = mix(vec3(0.11, 0.63, 1.00), mix(vec3(0.04, 0.43, 0.90), vec3(0.02, 0.30, 0.72), vig * vig), aaOpacity(wellD));

            vec2 bubP    = vLocalPx - vec2(0.0, -rad * 0.04);
            float bodyD  = roundedBoxSdf(bubP, vec2(rad * 0.43, rad * 0.33), rad * 0.14);
            float tailD  = segmentDist(vLocalPx, vec2(-rad * 0.15, rad * 0.20), vec2(-rad * 0.25, rad * 0.40)) - rad * 0.065;
            float bubD   = min(bodyD, tailD);

            float carveD = 1.0e4;
            if (paramA < 0.5)
            {
                carveD = min(
                    segmentDist(bubP, vec2(-rad * 0.15, 0.0), vec2(rad * 0.15, 0.0)) - rad * 0.046,
                    segmentDist(bubP, vec2(0.0, -rad * 0.15), vec2(0.0, rad * 0.15)) - rad * 0.046);
            }
            else
            {
                float w1 = segmentDist(bubP, vec2(-rad * 0.16, -rad * 0.09), vec2(-rad * 0.16, rad * 0.09)) - rad * 0.036;
                float w2 = segmentDist(bubP, vec2( 0.0,        -rad * 0.16), vec2( 0.0,        rad * 0.16)) - rad * 0.036;
                float w3 = segmentDist(bubP, vec2( rad * 0.16, -rad * 0.11), vec2( rad * 0.16, rad * 0.11)) - rad * 0.036;
                carveD = min(min(w1, w2), w3);
            }
            col = mix(col, vec3(0.98, 0.99, 1.00), aaOpacity(max(bubD, -carveD)));
            res = vec4(col, aaOpacity(outerD) * vPrimaryRgba.a);
        }
        else if (variant == 5)
        {
            float outerD = length(vLocalPx) - rad * 0.96;
            float innerD = length(vLocalPx) - rad * 0.81;
            vec3 col     = mix(vec3(0.98, 0.18, 0.18), mix(vec3(0.28, 0.07, 0.08), vec3(0.11, 0.03, 0.04), clamp(length(vLocalPx) / (rad * 0.81), 0.0, 1.0)), aaOpacity(innerD));

            vec2 triP    = vLocalPx - vec2(rad * 0.24, rad * 0.24);
            float triD   = eqTriangleUpSdf(triP, rad * 0.27) - rad * 0.048;

            vec2 camP    = vLocalPx - vec2(-rad * 0.10, -rad * 0.08);
            float camL   = length(camP);
            float lensR  = abs(camL - rad * 0.31) - rad * 0.052;
            float lensC  = camL - rad * 0.135;
            float stemD  = segmentDist(vLocalPx, vec2(-rad * 0.10, rad * 0.23), vec2(-rad * 0.10, rad * 0.39)) - rad * 0.042;
            float footD  = segmentDist(vLocalPx, vec2(-rad * 0.28, rad * 0.39), vec2(rad * 0.06, rad * 0.39)) - rad * 0.042;
            float sensD  = max(min(min(lensR, lensC), min(stemD, footD)), -(triD - rad * 0.065));
            col = mix(col, vec3(0.76, 0.78, 0.82), aaOpacity(sensD));

            float bangS  = segmentDist(triP, vec2(0.0, -rad * 0.11), vec2(0.0, rad * 0.04)) - rad * 0.028;
            float bangD  = length(triP - vec2(0.0, rad * 0.125)) - rad * 0.030;
            col = mix(col, vec3(0.99, 0.99, 1.00), aaOpacity(max(triD, -min(bangS, bangD))));
            res = vec4(col, aaOpacity(outerD) * vPrimaryRgba.a);
        }
        else if (variant == 6)
        {
            vec2 normP   = vLocalPx / rad;
            float polyD  = lightningPolygonSdf(normP) * rad - rad * 0.022;
            float mask   = aaOpacity(polyD);
            float edgeF  = smoothstep(0.98, 0.35, length(normP));
            float bloom  = exp(-length(normP - vec2(0.04, 0.08)) * 2.1) * 0.38 * edgeF;
            float split  = clamp((normP.y + normP.x * 0.18 + 0.02) * 14.0, 0.0, 1.0);
            vec3 boltCol = mix(vec3(0.46, 0.34, 0.23), mix(vec3(1.00, 0.72, 0.20), vec3(0.95, 0.48, 0.08), clamp((normP.y + 0.1) * 0.95, 0.0, 1.0)), split);
            res = vec4(mix(vec3(0.95, 0.56, 0.14), boltCol, mask), clamp(max(mask, bloom), 0.0, 1.0) * vPrimaryRgba.a);
        }
        else if (variant == 7)
        {
            float lh    = max(2.0, paramA);
            float rh    = max(2.0, paramB);
            float nx    = clamp((vLocalPx.x + vHalfExtentPx.x) / max(2.0 * vHalfExtentPx.x, 1.0), 0.0, 1.0);
            float curH  = mix(lh, rh, nx);
            float cr    = min(min(lh, rh) * 0.55, 5.5);
            float shiftY= max(lh, rh) - curH;
            vec2 adjP   = vec2(abs(vLocalPx.x) - (vHalfExtentPx.x - cr), abs(vLocalPx.y - shiftY) - (curH - cr));
            float trapD = length(max(adjP, vec2(0.0))) + min(max(adjP.x, adjP.y), 0.0) - cr;
            res = vec4(mix(vPrimaryRgba.rgb, vSecondaryRgba.rgb, nx), aaOpacity(trapD) * vPrimaryRgba.a);
        }
        else if (variant == 8)
        {
            float cr     = vHalfExtentPx.y;
            float trackD = roundedBoxSdf(vLocalPx, vHalfExtentPx, cr);
            float nx     = clamp((vLocalPx.x + vHalfExtentPx.x) / max(2.0 * vHalfExtentPx.x, 1.0), 0.0, 1.0);
            float fill01 = clamp(paramA, 0.04, 0.96);
            vec3 col     = vec3(0.165, 0.165, 0.205);
            if (paramB < 0.5)
            {
                float zone   = smoothstep(0.44, 0.46, nx) * (1.0 - smoothstep(0.93, 0.95, nx));
                float stripe = smoothstep(0.15, 0.55, sin((vLocalPx.x + vLocalPx.y) * 1.15));
                col = mix(col, vec3(0.32, 0.27, 0.46), zone * stripe * 0.85);
                vec2 knobP   = vec2(mix(-vHalfExtentPx.x + cr, vHalfExtentPx.x - cr, fill01), 0.0);
                float kd     = length(vLocalPx - knobP);
                col += vec3(0.58, 0.46, 0.95) * exp(-kd * 0.22) * 0.55;
                col  = mix(col, vec3(0.12, 0.11, 0.16), aaOpacity(kd - cr * 0.42));
                col  = mix(col, vec3(0.95, 0.92, 1.00), aaOpacity(abs(kd - cr * 0.68) - 1.6));
            }
            else
            {
                float fw    = max(cr, vHalfExtentPx.x * fill01);
                float fillD = roundedBoxSdf(vLocalPx - vec2(-vHalfExtentPx.x + fw, 0.0), vec2(fw, vHalfExtentPx.y), cr);
                float gt    = clamp(nx / max(fill01, 0.05), 0.0, 1.0);
                vec3 gradC  = (gt < 0.5)
                    ? mix(vec3(0.16, 0.64, 0.98), vec3(0.18, 0.86, 0.78), gt * 2.0)
                    : mix(vec3(0.18, 0.86, 0.78), vec3(0.34, 0.92, 0.62), (gt - 0.5) * 2.0);
                col = mix(col, gradC, aaOpacity(fillD));
            }
            res = vec4(col, aaOpacity(trackD) * vPrimaryRgba.a);
        }
        else if (variant == 9)
        {
            vec2 normP = vLocalPx / rad;
            float minD = 1.0e4;
            if (abs(normP.y) <= 0.78)
            {
                for (int k = -1; k <= 1; k++)
                {
                    float wx = float(k) * 0.42 + sin(normP.y * 4.2 + 0.4) * 0.11;
                    minD = min(minD, abs(normP.x - wx) * rad / 1.12 - rad * 0.075);
                }
            }
            else
            {
                float cy = clamp(normP.y, -0.78, 0.78);
                for (int k = -1; k <= 1; k++)
                {
                    float wx = float(k) * 0.42 + sin(cy * 4.2 + 0.4) * 0.11;
                    minD = min(minD, length(vLocalPx - vec2(wx, cy) * rad) - rad * 0.075);
                }
            }
            res = vec4(vPrimaryRgba.rgb, aaOpacity(minD) * vPrimaryRgba.a);
        }
        else if (variant == 10)
        {
            float ringD = abs(length(vLocalPx) - rad * 0.78) - rad * 0.11;
            float needD = segmentDist(vLocalPx, vec2(0.0, rad * 0.08), vec2(-rad * 0.42, -rad * 0.36)) - rad * 0.10;
            float hubD  = length(vLocalPx - vec2(0.0, rad * 0.08)) - rad * 0.16;
            res = vec4(vPrimaryRgba.rgb, aaOpacity(min(min(ringD, needD), hubD)) * vPrimaryRgba.a);
        }
        else if (variant == 11)
        {
            vec2 rotP   = vec2(vLocalPx.x + vLocalPx.y, vLocalPx.y - vLocalPx.x) * 0.70710678;
            float diamD = abs(roundedBoxSdf(rotP, vec2(rad * 0.56), rad * 0.18)) - rad * 0.095;
            float coreD = length(vLocalPx) - rad * 0.17;
            float nL    = length(abs(vLocalPx) - vec2(rad * 0.72, 0.0)) - rad * 0.10;
            float nV    = length(abs(vLocalPx) - vec2(0.0, rad * 0.72)) - rad * 0.10;
            res = vec4(vPrimaryRgba.rgb, aaOpacity(min(min(diamD, coreD), min(nL, nV))) * vPrimaryRgba.a);
        }
        else if (variant == 12)
        {
            float fuseD = segmentDist(vLocalPx, vec2(0.0, -rad * 0.68), vec2(0.0, rad * 0.62)) - rad * 0.11;
            float wingL = segmentDist(vLocalPx, vec2(0.0, -rad * 0.12), vec2(-rad * 0.64, rad * 0.20)) - rad * 0.085;
            float wingR = segmentDist(vLocalPx, vec2(0.0, -rad * 0.12), vec2( rad * 0.64, rad * 0.20)) - rad * 0.085;
            float tailL = segmentDist(vLocalPx, vec2(0.0,  rad * 0.46), vec2(-rad * 0.30, rad * 0.64)) - rad * 0.075;
            float tailR = segmentDist(vLocalPx, vec2(0.0,  rad * 0.46), vec2( rad * 0.30, rad * 0.64)) - rad * 0.075;
            float shD   = min(fuseD, min(min(wingL, wingR), min(tailL, tailR)));
            res = vec4(vPrimaryRgba.rgb, aaOpacity(paramA > 0.5 ? shD : (abs(shD) - rad * 0.038)) * vPrimaryRgba.a);
        }
        else if (variant == 13)
        {
            float rL = segmentDist(vLocalPx, vec2(0.0, -rad * 0.72), vec2(-rad * 0.68, -rad * 0.12)) - rad * 0.068;
            float rR = segmentDist(vLocalPx, vec2(0.0, -rad * 0.72), vec2( rad * 0.68, -rad * 0.12)) - rad * 0.068;
            float wL = segmentDist(vLocalPx, vec2(-rad * 0.68, -rad * 0.12), vec2(-rad * 0.68, rad * 0.68)) - rad * 0.068;
            float wR = segmentDist(vLocalPx, vec2( rad * 0.68, -rad * 0.12), vec2( rad * 0.68, rad * 0.68)) - rad * 0.068;
            float bs = segmentDist(vLocalPx, vec2(-rad * 0.68, rad * 0.68), vec2( rad * 0.68, rad * 0.68)) - rad * 0.068;
            float sl = segmentDist(vLocalPx, vec2(-rad * 0.24, rad * 0.40), vec2( rad * 0.24, rad * 0.40)) - rad * 0.068;
            res = vec4(vPrimaryRgba.rgb, aaOpacity(min(min(min(rL, rR), min(wL, wR)), min(bs, sl))) * vPrimaryRgba.a);
        }
        else if (variant == 14)
        {
            float boxD = roundedBoxSdf(vLocalPx, vec2(rad * 0.74), rad * 0.28);
            float b1   = segmentDist(vLocalPx, vec2(-rad * 0.30,  rad * 0.04), vec2(-rad * 0.30, rad * 0.34)) - rad * 0.072;
            float b2   = segmentDist(vLocalPx, vec2( 0.0,        -rad * 0.28), vec2( 0.0,        rad * 0.34)) - rad * 0.072;
            float b3   = segmentDist(vLocalPx, vec2( rad * 0.30, -rad * 0.08), vec2( rad * 0.30, rad * 0.34)) - rad * 0.072;
            res = vec4(vPrimaryRgba.rgb, aaOpacity(max(boxD, -min(min(b1, b2), b3))) * vPrimaryRgba.a);
        }
        else if (variant == 15)
        {
            vec2 pillH  = vHalfExtentPx * 0.80;
            float pillR = pillH.y;
            float pillD = roundedBoxSdf(vLocalPx, pillH, pillR);
            float pillM = aaOpacity(pillD);
            float bloom = exp(-max(0.0, pillD) * 0.16) * 0.48;
            vec2 normP  = vLocalPx / max(pillH, vec2(1.0));
            vec3 orbCol = (normP.y < 0.15)
                ? mix(vec3(0.68, 0.52, 1.00), vec3(0.48, 0.26, 0.96), clamp((normP.y + 1.0) / 1.15, 0.0, 1.0))
                : mix(vec3(0.48, 0.26, 0.96), vec3(0.94, 0.44, 0.56), clamp((normP.y - 0.15) / 0.85, 0.0, 1.0));
            orbCol += vec3(0.85, 0.78, 1.00) * clamp(1.0 - abs(pillD + 1.0) / 1.5, 0.0, 1.0) * mix(0.55, 0.18, clamp(normP.y * 0.5 + 0.5, 0.0, 1.0));

            float mOut  = length(vLocalPx - vec2(-pillR * 0.04, 0.0)) - pillR * 0.38;
            float mCut  = length(vLocalPx - vec2( pillR * 0.16, -pillR * 0.12)) - pillR * 0.33;
            orbCol = mix(orbCol, vec3(1.0), aaOpacity(max(mOut, -mCut)));
            vec3 bCol = mix(vec3(0.55, 0.32, 0.98), vec3(0.96, 0.46, 0.42), clamp(normP.y * 0.5 + 0.5, 0.0, 1.0));
            res = vec4(mix(bCol, orbCol, pillM), clamp(max(pillM, bloom), 0.0, 1.0) * vPrimaryRgba.a);
        }
        else if (variant == 16)
        {
            float outR = abs(length(vLocalPx) - rad * 0.74) - rad * 0.062;
            float hdR  = abs(length(vLocalPx - vec2(0.0, -rad * 0.16)) - rad * 0.21) - rad * 0.058;
            float shR  = max(abs(length(vLocalPx - vec2(0.0, rad * 0.68)) - rad * 0.46) - rad * 0.058, length(vLocalPx) - rad * 0.74);
            res = vec4(vPrimaryRgba.rgb, aaOpacity(min(min(outR, hdR), shR)) * vPrimaryRgba.a);
        }
        else if (variant == 17)
        {
            float outA = aaOpacity(length(vLocalPx) - rad * 0.095);
            vec2 absP  = abs(vLocalPx);
            float pixR = length(vLocalPx);
            float angX = atan(absP.y, max(absP.x, 1.0e-4));
            for (int k = 1; k <= 4; k++)
            {
                float wr   = rad * (0.22 * float(k));
                float maxA = 0.54 + 0.045 * float(k);
                float ad   = (angX <= maxA) ? abs(pixR - wr) : length(absP - vec2(cos(maxA), sin(maxA)) * wr);
                outA = max(outA, aaOpacity(ad - rad * 0.056) * mix(1.0, 0.32, float(k - 1) / 3.0));
            }
            res = vec4(vPrimaryRgba.rgb, outA * vPrimaryRgba.a);
        }
        else if (variant == 18)
        {
            if (paramA < 0.5)
            {
                float dialD = length(vLocalPx) - rad * 0.96;
                vec2 glowOff = (vLocalPx - vec2(0.0, rad * 0.34)) / max(rad, 1.0);
                float glowT = exp(-dot(glowOff, glowOff) * 1.65);
                vec3 col = mix(vec3(0.028, 0.020, 0.024), vec3(0.38, 0.068, 0.074), glowT);
                res = vec4(col, aaOpacity(dialD) * glowT * vPrimaryRgba.a);
            }
            else
            {
                float scaleR = rad * 1.28;
                vec2 p = vec2(abs(vLocalPx.x) / scaleR, -vLocalPx.y / scaleR + 0.50);
                float heartD = 0.0;
                if (p.y + p.x > 1.0)
                {
                    vec2 dp = p - vec2(0.25, 0.75);
                    heartD = (sqrt(dot(dp, dp)) - 0.35355339) * scaleR;
                }
                else
                {
                    vec2 dp1 = p - vec2(0.0, 1.0);
                    float m  = 0.5 * max(p.x + p.y, 0.0);
                    vec2 dp2 = p - vec2(m, m);
                    float pol = (p.x - p.y >= 0.0) ? 1.0 : -1.0;
                    heartD = sqrt(min(dot(dp1, dp1), dot(dp2, dp2))) * pol * scaleR;
                }
                float strokeD = abs(heartD + rad * 0.04) - rad * 0.088;
                res = vec4(vPrimaryRgba.rgb, aaOpacity(strokeD) * vPrimaryRgba.a);
            }
        }
        else if (variant == 19)
        {
            float outRingD = abs(length(vLocalPx) - rad * 0.94) - rad * 0.032;
            float discD    = length(vLocalPx) - rad * 0.84;
            float cwAng    = atan(vLocalPx.x, -vLocalPx.y);
            if (cwAng < 0.0) cwAng += kTwoPi;
            float sweepRad = clamp(paramA, 0.05, 0.98) * kTwoPi;

            float seg0     = segmentDist(vLocalPx, vec2(0.0), vec2(0.0, -rad * 0.84));
            float seg1     = segmentDist(vLocalPx, vec2(0.0), vec2(sin(sweepRad), -cos(sweepRad)) * (rad * 0.84));
            float edgeDist = min(seg0, seg1);
            float sectorSd = max(discD, (cwAng <= sweepRad) ? -edgeDist : edgeDist);

            vec3 col     = vec3(0.055, 0.034, 0.110);
            float angT   = clamp(cwAng / max(sweepRad, 0.01), 0.0, 1.0);
            float radT   = clamp(length(vLocalPx) / max(rad * 0.84, 1.0), 0.0, 1.0);
            vec3 pieCol  = mix(vec3(0.70, 0.54, 1.00), vec3(0.35, 0.19, 0.72), clamp(angT * 0.72 + radT * 0.28, 0.0, 1.0));
            pieCol      += vec3(0.28, 0.22, 0.40) * clamp(1.2 - seg0, 0.0, 1.0) * step(vLocalPx.y, 0.0) * 0.35;

            col = mix(col, pieCol, aaOpacity(sectorSd));
            col = mix(col, vec3(0.62, 0.38, 0.99), aaOpacity(outRingD));
            res = vec4(col, clamp(max(aaOpacity(discD), aaOpacity(outRingD)), 0.0, 1.0) * vPrimaryRgba.a);
        }
        else if (variant == 20)
        {
            float startA = 2.4783675;
            float sweepA = 4.4680429;
            float inR    = rad * 0.74;
            float outR   = rad * 0.94;
            float meanR  = 0.5 * (inR + outR);
            float halfW  = 0.5 * (outR - inR);
            float relMid = wrapAngleSigned(atan(vLocalPx.y, vLocalPx.x) - (startA + 0.5 * sweepA));
            float prog   = clamp((relMid + 0.5 * sweepA) / sweepA, 0.0, 1.0);
            float arcSd  = (abs(relMid) <= 0.5 * sweepA)
                ? (abs(length(vLocalPx) - meanR) - halfW)
                : (min(length(vLocalPx - vec2(cos(startA), sin(startA)) * meanR),
                       length(vLocalPx - vec2(cos(startA + sweepA), sin(startA + sweepA)) * meanR)) - halfW);

            vec3 s0  = vec3(0.20, 0.84, 0.97);
            vec3 s1  = vec3(0.74, 0.52, 0.88);
            vec3 s2  = vec3(0.98, 0.18, 0.35);
            vec3 col = (prog < 0.5) ? mix(s0, s1, prog * 2.0) : mix(s1, s2, (prog - 0.5) * 2.0);

            float dotAng = startA + sweepA * clamp(paramA, 0.04, 0.94);
            float dotD   = length(vLocalPx - vec2(cos(dotAng), sin(dotAng)) * meanR);
            float beadD  = dotD - halfW * 0.92;
            float finalD = min(max(arcSd, -(dotD - (halfW + 2.4))), beadD);
            col = mix(col, s0, aaOpacity(beadD) * 0.65);
            res = vec4(col, aaOpacity(finalD) * vPrimaryRgba.a);
        }
        else if (variant == 21)
        {
            float cubeR = rad * 0.78;
            float apoth = cubeR * 0.8660254;
            vec2  q     = abs(vLocalPx);
            float hexD  = max(q.x - apoth, q.x * 0.5 + q.y * 0.8660254 - apoth);
            float sw    = rad * 0.055;
            float sB    = segmentDist(vLocalPx, vec2(0.0), vec2(0.0, cubeR)) - sw;
            float sL    = segmentDist(vLocalPx, vec2(0.0), vec2(-apoth, -0.5 * cubeR)) - sw;
            float sR    = segmentDist(vLocalPx, vec2(0.0), vec2( apoth, -0.5 * cubeR)) - sw;
            float tT    = segmentDist(vLocalPx, vec2(-0.48 * apoth, -0.74 * cubeR), vec2(0.48 * apoth, -0.24 * cubeR)) - sw * 0.88;
            float tD    = segmentDist(vLocalPx, vec2( 0.48 * apoth, -0.24 * cubeR), vec2(0.48 * apoth,  0.02 * cubeR)) - sw * 0.85;
            float finalD= max(hexD, -min(min(sB, min(sL, sR)), min(tT, tD)));
            vec3  col   = (vLocalPx.y < -abs(vLocalPx.x) * 0.57735)
                ? vec3(0.99, 0.99, 1.00)
                : ((vLocalPx.x < 0.0) ? vec3(0.94, 0.95, 0.99) : vec3(0.85, 0.87, 0.93));
            res = vec4(col, aaOpacity(finalD) * vPrimaryRgba.a);
        }
        else if (variant == 22)
        {
            if (paramA < 0.5)
            {
                float circD = length(vLocalPx - vec2(0.0, -rad * 0.04)) - rad * 0.86;
                float boxD  = roundedBoxSdf(vLocalPx - vec2(0.0, rad * 0.38), vec2(rad * 0.88, rad * 0.50), rad * 0.22);
                float bowlD = max(circD, boxD);
                float lipD  = roundedBoxSdf(vLocalPx - vec2(0.0, -rad * 0.21), vec2(rad * 0.62, rad * 0.028), rad * 0.028);
                float bowlM = aaOpacity(bowlD);
                float lipM  = aaOpacity(lipD) * (1.0 - bowlM);
                float gradY = clamp((vLocalPx.y + rad * 0.12) / max(rad * 0.95, 1.0), 0.0, 1.0);
                vec3  bowlC = mix(vec3(0.99, 0.66, 0.13), vec3(0.86, 0.49, 0.04), gradY);
                res = vec4(mix(vec3(0.56, 0.36, 0.08), bowlC, bowlM), clamp(bowlM + lipM * 0.85, 0.0, 1.0) * vPrimaryRgba.a);
            }
            else
            {
                float headD = length(vLocalPx - vec2(0.0, -rad * 0.34)) - rad * 0.25;
                float bodyD = max(length(vLocalPx - vec2(0.0, rad * 0.54)) - rad * 0.52, vLocalPx.y - rad * 0.52);
                res = vec4(vPrimaryRgba.rgb, aaOpacity(min(headD, bodyD)) * vPrimaryRgba.a);
            }
        }
        else if (variant == 23)
        {
            vec2  p      = vLocalPx;
            float ski1   = segmentDist(p, vec2(-rad * 0.62, -rad * 0.08), vec2(rad * 0.20, rad * 0.74)) - rad * 0.045;
            float ski2   = segmentDist(p, vec2(-rad * 0.72,  rad * 0.06), vec2(rad * 0.08, rad * 0.84)) - rad * 0.042;
            float pole   = segmentDist(p, vec2( rad * 0.46, -rad * 0.14), vec2(rad * 0.46, rad * 0.54)) - rad * 0.038;
            float torso  = segmentDist(p, vec2(-rad * 0.10, -rad * 0.30), vec2(rad * 0.22, -rad * 0.16)) - rad * 0.095;
            float leg    = segmentDist(p, vec2(-rad * 0.06, -rad * 0.20), vec2(-rad * 0.18, rad * 0.24)) - rad * 0.075;
            float calf   = segmentDist(p, vec2(-rad * 0.18,  rad * 0.24), vec2(rad * 0.02, rad * 0.46)) - rad * 0.068;
            float arm    = segmentDist(p, vec2( rad * 0.12, -rad * 0.24), vec2(rad * 0.46, -rad * 0.14)) - rad * 0.055;
            float scarf  = segmentDist(p, vec2(-rad * 0.10, -rad * 0.32), vec2(-rad * 0.44, -rad * 0.34)) - rad * 0.050;
            float head   = length(p - vec2(rad * 0.24, -rad * 0.44)) - rad * 0.125;
            float equipM = aaOpacity(min(min(ski1, ski2), pole));
            float bodyM  = aaOpacity(min(min(min(torso, leg), min(calf, arm)), min(scarf, head)));
            res = vec4(mix(vec3(0.36, 0.86, 0.98), vec3(0.92, 0.98, 1.00), bodyM), clamp(max(equipM, bodyM), 0.0, 1.0) * vPrimaryRgba.a);
        }
        else if (variant == 24)
        {
            vec2  relP     = vLocalPx - vec2(0.0, -rad * 0.04);
            float rx       = rad * 0.84;
            float ryTop    = rad * 0.15;
            vec2  glowNorm = (vLocalPx - vec2(0.0, -rad * 0.10)) / vec2(rad * 0.44, rad * 0.34);
            float edgeFade = smoothstep(0.98, 0.32, length(vLocalPx) / max(rad, 1.0));
            float coreGlow = exp(-dot(glowNorm, glowNorm) * 1.15) * edgeFade;

            float sphereD  = length(relP) - rx;
            float inBowl   = aaOpacity(max(sphereD, -relP.y - ryTop * 0.2));
            float outerArc = aaOpacity(abs(sphereD) - rad * 0.032) * step(0.0, relP.y);
            float topRimM  = aaOpacity(abs(length(relP / vec2(rx, ryTop)) - 1.0) * ryTop * 1.35 - rad * 0.030);
            float lat1     = abs(length(relP / vec2(rx * 0.96, rx * 0.46)) - 1.0) * (rx * 0.46) - rad * 0.024;
            float lat2     = abs(length(relP / vec2(rx * 0.88, rx * 0.72)) - 1.0) * (rx * 0.72) - rad * 0.024;
            float latM     = max(aaOpacity(lat1), aaOpacity(lat2)) * step(0.0, relP.y) * inBowl;

            vec3  col      = vec3(0.24, 0.03, 0.06) * inBowl;
            col           += mix(vec3(0.68, 0.10, 0.18), vec3(1.00, 0.38, 0.48), coreGlow) * coreGlow * 0.92;
            vec3  wireTint = (relP.y >= 0.0) ? vec3(0.86, 0.22, 0.28) : vec3(0.52, 0.12, 0.16);
            float wireM    = max(topRimM, max(outerArc * 0.85, latM * 0.65));
            col            = mix(col, wireTint + vec3(0.14, 0.12, 0.12) * coreGlow, wireM);
            res            = vec4(col, clamp(max(max(inBowl * 0.78, wireM), coreGlow * 0.90), 0.0, 1.0) * vPrimaryRgba.a);
        }
        else if (variant == 25)
        {
            vec2  triP   = vLocalPx - vec2(0.0, rad * 0.22);
            float triD   = eqTriangleUpSdf(triP, rad * 0.68) - rad * 0.13;
            float stemD  = segmentDist(triP, vec2(0.0, -rad * 0.30), vec2(0.0, rad * 0.06)) - rad * 0.068;
            float dotD   = length(triP - vec2(0.0, rad * 0.26)) - rad * 0.074;
            res          = vec4(vPrimaryRgba.rgb, aaOpacity(max(triD, -min(stemD, dotD))) * vPrimaryRgba.a);
        }
        else if (variant == 26)
        {
            float circD  = length(vLocalPx) - rad * 0.86;
            float stemD  = segmentDist(vLocalPx, vec2(0.0, -rad * 0.42), vec2(0.0, rad * 0.44)) - rad * 0.105;
            float wingL  = segmentDist(vLocalPx, vec2(0.0, -rad * 0.44), vec2(-rad * 0.36, -rad * 0.06)) - rad * 0.105;
            float wingR  = segmentDist(vLocalPx, vec2(0.0, -rad * 0.44), vec2( rad * 0.36, -rad * 0.06)) - rad * 0.105;
            res          = vec4(vPrimaryRgba.rgb, aaOpacity(max(circD, -min(stemD, min(wingL, wingR)))) * vPrimaryRgba.a);
        }
        else if (variant == 27)
        {
            float cornerR  = (paramC > 0.5) ? paramC : (min(vHalfExtentPx.x, vHalfExtentPx.y) * 0.24);
            float cardSd   = roundedBoxSdf(vLocalPx, vHalfExtentPx, cornerR);
            float cardMask = aaOpacity(cardSd);
            if (cardMask > 0.0)
            {
                vec3 col = vSecondaryRgba.rgb;
                if (vSecondaryRgba.a > 0.5)
                {
                    float gridStep = max(vHalfExtentPx.y * 0.38, 12.0);
                    float gridLine = abs(fract((vLocalPx.y + vHalfExtentPx.y) / gridStep + 0.5) - 0.5) * gridStep;
                    col += vec3(0.025, 0.028, 0.030) * clamp(1.1 - gridLine, 0.0, 1.0);
                }

                float charge01 = clamp(paramA, 0.04, 0.98);
                float waveBase = mix(0.68, -0.66, charge01) * vHalfExtentPx.y;
                float waveY    = waveBase + sin(vLocalPx.x / max(vHalfExtentPx.x * 0.28, 1.0) + paramB) * (vHalfExtentPx.y * 0.088);
                float boltSd   = croppedLightningBoltSdf(vLocalPx, vHalfExtentPx);
                float boltMask = aaOpacity(boltSd);
                float liqMask  = clamp(0.5 - (waveY - vLocalPx.y) / 1.25, 0.0, 1.0);

                vec3  darkBolt = vec3(0.25, 0.26, 0.28) * (0.92 + 0.08 * clamp(-vLocalPx.y / max(vHalfExtentPx.y, 1.0), 0.0, 1.0));
                vec3  litBolt  = vPrimaryRgba.rgb;
                float crest    = exp(-abs(vLocalPx.y - waveY) / max(vHalfExtentPx.y * 0.035, 1.0));
                litBolt        = mix(litBolt, min(litBolt + vec3(0.20, 0.20, 0.18), vec3(1.0)), crest * 0.42);
                vec3  boltCol  = mix(darkBolt, litBolt, liqMask);

                float chargeZ  = smoothstep(waveY - vHalfExtentPx.y * 0.14, waveY + vHalfExtentPx.y * 0.22, vLocalPx.y);
                float ambient  = exp(-max(boltSd, 0.0) / max(vHalfExtentPx.x * 0.22, 1.0)) * chargeZ * 0.28;
                col           += vPrimaryRgba.rgb * ambient * (1.0 - boltMask);
                col            = mix(col, boltCol, boltMask);

                float rimMask  = aaOpacity(abs(cardSd + 0.75) - 0.75);
                col           += vec3(0.08, 0.09, 0.10) * rimMask * 0.55;
                res            = vec4(col, cardMask * vPrimaryRgba.a);
            }
        }
        else if (variant == 28)
        {
            int   kind      = int(clamp(floor(paramB + 0.5), 0.0, 24.0));
            float scalePx   = max(rad * 0.62, 1.0);
            float sdPx      = telltalePictogramSdf(kind, vLocalPx / scalePx, paramC) * scalePx;
            float coreMask  = aaOpacity(sdPx);
            float glowInt   = clamp(paramA, 0.0, 1.30);
            float quadAtten = smoothstep(0.98, 0.34, length(vLocalPx) / max(rad, 1.0));
            float haloAlpha = exp(-max(sdPx, 0.0) / max(rad * 0.25, 1.0)) * 0.70 * glowInt * quadAtten;
            vec3  coreCol   = mix(vPrimaryRgba.rgb, vec3(1.0, 0.98, 0.94), coreMask * clamp(glowInt, 0.0, 1.0) * 0.30);
            res             = vec4(coreCol, clamp(max(coreMask, haloAlpha), 0.0, 1.0) * vPrimaryRgba.a);
        }
    }

    res.a *= scissorWeight;
    if (res.a <= 1.0e-4) discard;
    oFragColor = vec4(res.rgb * res.a, res.a);
}
`;
