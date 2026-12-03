/*============================================================================================================================================
                                                SPLINEALIGNMENTMATH.JS
============================================================================================================================================*/
// Arc-length parameterized Centripetal Catmull-Rom spline math, curvature-adaptive sampling, superelevation banking, and crossing solver.

export const DegToRad = Math.PI / 180.0;
export const RadToDeg = 180.0 / Math.PI;

export function clampScalar(scalar, lo, hi)
{
    return Math.max(lo, Math.min(hi, scalar));
}

export function lerpScalar(a, b, t)
{
    return a + (b - a) * t;
}

export function vec3Add(a, b)
{
    return [a[0] + b[0], a[1] + b[1], a[2] + b[2]];
}

export function vec3Sub(a, b)
{
    return [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
}

export function vec3Scale(v, s)
{
    return [v[0] * s, v[1] * s, v[2] * s];
}

export function vec3Dot(a, b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

export function vec3Cross(a, b)
{
    return [
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    ];
}

export function vec3Len(v)
{
    return Math.hypot(v[0], v[1], v[2]);
}

export function vec3Normalize(v)
{
    const len = Math.hypot(v[0], v[1], v[2]);
    if (len < 1e-8) return [1.0, 0.0, 0.0];
    return [v[0] / len, v[1] / len, v[2] / len];
}

function catmullRomCentripetalPoint(p0, p1, p2, p3, u, alpha = 0.5)
{
    const dist = (a, b) => {
        const dx = b[0] - a[0];
        const dy = b[1] - a[1];
        const dz = b[2] - a[2];
        return Math.max(1e-4, Math.pow(dx * dx + dy * dy + dz * dz, alpha * 0.5));
    };

    const t0 = 0.0;
    const t1 = t0 + dist(p0, p1);
    const t2 = t1 + dist(p1, p2);
    const t3 = t2 + dist(p2, p3);

    const t = lerpScalar(t1, t2, clampScalar(u, 0.0, 1.0));

    const lerpVec = (va, vb, ta, tb) => {
        const w = (tb - ta) > 1e-6 ? (t - ta) / (tb - ta) : 0.0;
        return [
            va[0] + (vb[0] - va[0]) * w,
            va[1] + (vb[1] - va[1]) * w,
            va[2] + (vb[2] - va[2]) * w,
        ];
    };

    const a1 = lerpVec(p0, p1, t0, t1);
    const a2 = lerpVec(p1, p2, t1, t2);
    const a3 = lerpVec(p2, p3, t2, t3);

    const b1 = lerpVec(a1, a2, t0, t2);
    const b2 = lerpVec(a2, a3, t1, t3);

    return lerpVec(b1, b2, t1, t2);
}

function buildGhostEndpoint(anchor, neighbor)
{
    return [
        anchor[0] + (anchor[0] - neighbor[0]),
        anchor[1] + (anchor[1] - neighbor[1]),
        anchor[2] + (anchor[2] - neighbor[2]),
    ];
}

export function evaluateSplinePosition(points, globalU, tension = 0.5)
{
    const count = points.length;
    if (count === 0) return [0.0, 0.0, 0.0];
    if (count === 1) return [points[0].x, points[0].y, points[0].z];

    const uClamped = clampScalar(globalU, 0.0, 1.0);
    const segCount = count - 1;
    const scaled = uClamped * segCount;
    const segIdx = Math.min(segCount - 1, Math.floor(scaled));
    const localU = scaled - segIdx;

    const pt = (idx) => {
        if (idx < 0) return buildGhostEndpoint([points[0].x, points[0].y, points[0].z], [points[1].x, points[1].y, points[1].z]);
        if (idx >= count) return buildGhostEndpoint([points[count - 1].x, points[count - 1].y, points[count - 1].z], [points[count - 2].x, points[count - 2].y, points[count - 2].z]);
        return [points[idx].x, points[idx].y, points[idx].z];
    };

    const p0 = pt(segIdx - 1);
    const p1 = pt(segIdx);
    const p2 = pt(segIdx + 1);
    const p3 = pt(segIdx + 2);

    const alpha = clampScalar(tension, 0.05, 0.95);
    return catmullRomCentripetalPoint(p0, p1, p2, p3, localU, alpha);
}

export function evaluateSplineBankDeg(points, globalU)
{
    const count = points.length;
    if (count === 0) return 0.0;
    if (count === 1) return points[0].bankDeg || 0.0;
    const uClamped = clampScalar(globalU, 0.0, 1.0);
    const segCount = count - 1;
    const scaled = uClamped * segCount;
    const segIdx = Math.min(segCount - 1, Math.floor(scaled));
    const t = scaled - segIdx;
    const smoothT = t * t * (3.0 - 2.0 * t);
    return lerpScalar(points[segIdx].bankDeg || 0.0, points[segIdx + 1].bankDeg || 0.0, smoothT);
}

// Right-handed civil engineering basis: +X East, +Y North, +Z Up
export function computeCrossSectionBasis(forwardVec, bankDeg)
{
    const fwd = vec3Normalize(forwardVec);
    let right = vec3Cross(fwd, [0.0, 0.0, 1.0]);
    if (vec3Len(right) < 1e-5) right = [1.0, 0.0, 0.0];
    right = vec3Normalize(right);
    let up = vec3Normalize(vec3Cross(right, fwd));

    if (Math.abs(bankDeg) > 1e-4)
    {
        const rad = bankDeg * DegToRad;
        const c = Math.cos(rad);
        const s = Math.sin(rad);
        const bankedRight = vec3Add(vec3Scale(right, c), vec3Scale(up, s));
        const bankedUp = vec3Sub(vec3Scale(up, c), vec3Scale(right, s));
        right = vec3Normalize(bankedRight);
        up = vec3Normalize(bankedUp);
    }

    return { forward: fwd, right, up };
}

export function sampleSplineAlignment(splineSpec)
{
    const pts = splineSpec.points || [];
    if (pts.length < 2)
    {
        return { samples: [], totalLengthM: 0.0 };
    }

    const tension = splineSpec.tension ?? 0.5;
    const targetStepM = clampScalar(splineSpec.sampleStepM ?? 2.2, 0.8, 8.0);

    // First pass dense polyline for accurate arc-length & curvature estimation
    const denseCount = Math.max(48, (pts.length - 1) * 40);
    const densePos = [];
    const denseS = [0.0];
    for (let i = 0; i <= denseCount; i++)
    {
        const u = i / denseCount;
        const p = evaluateSplinePosition(pts, u, tension);
        densePos.push(p);
        if (i > 0)
        {
            denseS.push(denseS[i - 1] + vec3Len(vec3Sub(p, densePos[i - 1])));
        }
    }

    const totalLen = denseS[denseS.length - 1];
    if (totalLen < 0.25)
    {
        return { samples: [], totalLengthM: 0.0 };
    }

    const lookupUAtArcLength = (targetS) => {
        const sClamped = clampScalar(targetS, 0.0, totalLen);
        let lo = 0;
        let hi = denseS.length - 1;
        while (lo + 1 < hi)
        {
            const mid = (lo + hi) >> 1;
            if (denseS[mid] <= sClamped) lo = mid;
            else hi = mid;
        }
        const span = Math.max(1e-6, denseS[hi] - denseS[lo]);
        const frac = (sClamped - denseS[lo]) / span;
        return (lo + frac) / denseCount;
    };

    // Adaptive curvature-driven station spacing: denser on sharp curves, clean uniform spacing on straights
    const stationsS = [0.0];
    let curS = 0.0;
    while (curS < totalLen - 0.15)
    {
        const u0 = lookupUAtArcLength(Math.max(0.0, curS - 1.5));
        const u1 = lookupUAtArcLength(curS);
        const u2 = lookupUAtArcLength(Math.min(totalLen, curS + 1.5));
        const p0 = evaluateSplinePosition(pts, u0, tension);
        const p1 = evaluateSplinePosition(pts, u1, tension);
        const p2 = evaluateSplinePosition(pts, u2, tension);
        const d1 = vec3Normalize(vec3Sub(p1, p0));
        const d2 = vec3Normalize(vec3Sub(p2, p1));
        const turnCos = clampScalar(vec3Dot(d1, d2), -1.0, 1.0);
        const turnAngle = Math.acos(turnCos);
        const stepFactor = clampScalar(1.0 - turnAngle * 2.1, 0.35, 1.0);
        const stepM = Math.max(0.75, targetStepM * stepFactor);
        const nextS = curS + stepM;
        if (totalLen - nextS < stepM * 0.45)
        {
            stationsS.push(totalLen);
            break;
        }
        stationsS.push(nextS);
        curS = nextS;
    }
    if (stationsS[stationsS.length - 1] < totalLen - 1e-3)
    {
        stationsS.push(totalLen);
    }

    const samples = [];
    for (let i = 0; i < stationsS.length; i++)
    {
        const s = stationsS[i];
        const u = lookupUAtArcLength(s);
        const pos = evaluateSplinePosition(pts, u, tension);
        const uPrev = lookupUAtArcLength(Math.max(0.0, s - 0.45));
        const uNext = lookupUAtArcLength(Math.min(totalLen, s + 0.45));
        const pPrev = evaluateSplinePosition(pts, uPrev, tension);
        const pNext = evaluateSplinePosition(pts, uNext, tension);
        const fwd = vec3Normalize(vec3Sub(pNext, pPrev));
        const bankDeg = (splineSpec.autoBank ? 0.0 : 0.0) + evaluateSplineBankDeg(pts, u);
        const basis = computeCrossSectionBasis(fwd, bankDeg);
        const horizLen = Math.max(1e-4, Math.hypot(fwd[0], fwd[1]));
        const gradePct = (fwd[2] / horizLen) * 100.0;

        samples.push({
            index: i,
            u,
            s,
            pos,
            forward: basis.forward,
            right: basis.right,
            up: basis.up,
            gradePct,
            bankDeg,
        });
    }

    return { samples, totalLengthM: totalLen };
}

export function interpolateSampleAtS(samples, sTarget)
{
    if (!samples || samples.length === 0) return null;
    if (samples.length === 1) return samples[0];
    const maxS = samples[samples.length - 1].s;
    const s = clampScalar(sTarget, 0.0, maxS);
    let lo = 0;
    let hi = samples.length - 1;
    while (lo + 1 < hi)
    {
        const mid = (lo + hi) >> 1;
        if (samples[mid].s <= s) lo = mid;
        else hi = mid;
    }
    const a = samples[lo];
    const b = samples[hi];
    const denom = Math.max(1e-6, b.s - a.s);
    const t = clampScalar((s - a.s) / denom, 0.0, 1.0);
    const pos = [
        lerpScalar(a.pos[0], b.pos[0], t),
        lerpScalar(a.pos[1], b.pos[1], t),
        lerpScalar(a.pos[2], b.pos[2], t),
    ];
    const fwd = vec3Normalize([
        lerpScalar(a.forward[0], b.forward[0], t),
        lerpScalar(a.forward[1], b.forward[1], t),
        lerpScalar(a.forward[2], b.forward[2], t),
    ]);
    const bankDeg = lerpScalar(a.bankDeg, b.bankDeg, t);
    const basis = computeCrossSectionBasis(fwd, bankDeg);
    return {
        s,
        u: lerpScalar(a.u, b.u, t),
        pos,
        forward: basis.forward,
        right: basis.right,
        up: basis.up,
        gradePct: lerpScalar(a.gradePct, b.gradePct, t),
        bankDeg,
    };
}

// Exact 2D segment-segment crossing in XY ground projection
export function intersectSegments2D(ax, ay, bx, by, cx, cy, dx, dy)
{
    const rX = bx - ax;
    const rY = by - ay;
    const sX = dx - cx;
    const sY = dy - cy;
    const denom = rX * sY - rY * sX;
    if (Math.abs(denom) < 1e-6) return null;
    const qpx = cx - ax;
    const qpy = cy - ay;
    const t = (qpx * sY - qpy * sX) / denom;
    const u = (qpx * rY - qpy * rX) / denom;
    if (t >= -0.001 && t <= 1.001 && u >= -0.001 && u <= 1.001)
    {
        return {
            t: clampScalar(t, 0.0, 1.0),
            u: clampScalar(u, 0.0, 1.0),
            x: ax + rX * t,
            y: ay + rY * t,
        };
    }
    return null;
}

export function pointToSegmentDist2D(px, py, ax, ay, bx, by)
{
    const vx = bx - ax;
    const vy = by - ay;
    const wx = px - ax;
    const wy = py - ay;
    const lenSq = vx * vx + vy * vy;
    const t = lenSq > 1e-8 ? clampScalar((wx * vx + wy * vy) / lenSq, 0.0, 1.0) : 0.0;
    const cx = ax + vx * t;
    const cy = ay + vy * t;
    return { dist: Math.hypot(px - cx, py - cy), t, x: cx, y: cy };
}
