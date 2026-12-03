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
        float sd = roundedBoxSdf(vLocalPx, vHalfExtentPx, vShapeParams0.z);
        float outerOp = aaOpacity(sd);
        float gradT = 0.0;
        if (vShapeParams1.x > 0.5 && vShapeParams1.x < 1.5)
            gradT = clamp((vLocalPx.y + vHalfExtentPx.y) / max(2.0 * vHalfExtentPx.y, 1.0), 0.0, 1.0);
        else if (vShapeParams1.x >= 1.5 && vShapeParams1.x < 2.5)
            gradT = clamp((vLocalPx.x + vHalfExtentPx.x) / max(2.0 * vHalfExtentPx.x, 1.0), 0.0, 1.0);
        else if (vShapeParams1.x >= 2.5)
            gradT = clamp(length(vLocalPx / max(vHalfExtentPx, vec2(1.0))), 0.0, 1.0);

        vec4 fillCol = mix(vPrimaryRgba, vSecondaryRgba, gradT);
        if (vShapeParams0.w > 0.05)
        {
            float bm = clamp(0.5 + (sd + vShapeParams0.w) / max(fwidth(sd), 0.75), 0.0, 1.0);
            fillCol = mix(vPrimaryRgba, vSecondaryRgba, bm);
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
            float d0 = segmentDist(vLocalPx, vec2(cos(ea), sin(ea)) * inR, vec2(cos(ea), sin(ea)) * outR);
            float d1 = segmentDist(vLocalPx, vec2(cos(eb), sin(eb)) * inR, vec2(cos(eb), sin(eb)) * outR);
            sd = min(d0, d1) - 0.5;
        }
        float core = aaOpacity(sd);
        float halo = (vShapeParams1.z > 0.25 && sd > 0.0)
            ? exp(-sd / max(vShapeParams1.z * 0.42, 0.5)) * 0.38
            : 0.0;
        vec4 col = mix(vPrimaryRgba, vSecondaryRgba, prog);
        res = vec4(col.rgb, clamp(col.a * core + halo * col.a, 0.0, 1.0));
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
        vec2 unitRange = vec2(uDistanceRangePx) / vec2(textureSize(uTypefaceSheet, 0));
        vec2 screenTexSize = vec2(1.0) / max(fwidth(suv), vec2(1.0e-5));
        float screenPxRange = max(0.5 * dot(unitRange, screenTexSize), 1.0);
        float op = clamp(sig * screenPxRange + 0.5, 0.0, 1.0);
        float halo = 0.0;
        if (vShapeParams1.w > 0.02)
            halo = smoothstep(-0.42, 0.04, sig) * vShapeParams1.w * vSecondaryRgba.a;
        vec3 col = mix(vSecondaryRgba.rgb, vPrimaryRgba.rgb, op);
        res = vec4(col, clamp(vPrimaryRgba.a * op + halo * (1.0 - op), 0.0, 1.0));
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
        // Flip Y because WebGL FBO texture has v=0 at bottom
        vec3 camRgb = texture(uAuxCameraFeed, vec2(1.0 - nuv.x, 1.0 - nuv.y)).rgb;
        if (vShapeParams0.w > 0.5)
        {
            float leftRail  = abs(nuv.x - mix(0.18, 0.36, 1.0 - nuv.y)) - 0.006;
            float rightRail = abs(nuv.x - mix(0.82, 0.64, 1.0 - nuv.y)) - 0.006;
            float railMask  = clamp(1.0 - min(leftRail, rightRail) / 0.005, 0.0, 1.0) * step(0.40, nuv.y);
            vec3 railCol    = mix(vec3(0.24, 0.92, 0.56), vec3(1.0, 0.34, 0.28), clamp((nuv.y - 0.52) * 2.2, 0.0, 1.0));
            camRgb = mix(camRgb, railCol, railMask * 0.90);
        }
        res = vec4(camRgb * vPrimaryRgba.rgb, op * vPrimaryRgba.a);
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

    res.a *= scissorWeight;
    if (res.a <= 1.0e-4) discard;
    oFragColor = vec4(res.rgb * res.a, res.a);
}
`;
