/*============================================================================================================================================
                                                  WEBMATHKERNEL.JS
============================================================================================================================================*/
// Seeded PRNG, 3D Noise, Bowyer-Watson Delaunay Triangulation, Voronoi Dual Graph, Catenary Relaxation & Spatial Raycasting.

export class SeededRandom
{
    constructor(seed = 1337)
    {
        this.state = (seed >>> 0) || 1;
    }

    next()
    {
        let t = (this.state += 0x6D2B79F5);
        t = Math.imul(t ^ (t >>> 15), t | 1);
        t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296.0;
    }

    range(lo, hi)
    {
        return lo + (hi - lo) * this.next();
    }

    signed(scale = 1.0)
    {
        return (this.next() * 2.0 - 1.0) * scale;
    }

    pick(arr)
    {
        return arr[Math.floor(this.next() * arr.length)];
    }
}

export function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)); }
export function lerp(a, b, t) { return a + (b - a) * t; }
export function smoothstep(e0, e1, x) { const t = clamp((x - e0) / (e1 - e0), 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }

export function vAdd(a, b) { return [a[0] + b[0], a[1] + b[1], a[2] + b[2]]; }
export function vSub(a, b) { return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]; }
export function vScale(a, s) { return [a[0] * s, a[1] * s, a[2] * s]; }
export function vLerp(a, b, t) { return [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t]; }
export function vDot(a, b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
export function vCross(a, b)
{
    return [
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    ];
}
export function vLen(a) { return Math.hypot(a[0], a[1], a[2]); }
export function vDist(a, b) { return Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }
export function vNorm(a)
{
    const l = Math.hypot(a[0], a[1], a[2]);
    return l > 1e-7 ? [a[0] / l, a[1] / l, a[2] / l] : [0.0, 0.0, 1.0];
}

//------------------------------------------------------------------------------------------------------------------------
//                                     DETERMINISTIC 3D VALUE NOISE & FBM TURBULENCE
//------------------------------------------------------------------------------------------------------------------------

function hash3(ix, iy, iz)
{
    let h = Math.imul(ix, 374761393) ^ Math.imul(iy, 668265263) ^ Math.imul(iz, 1274126177);
    h = Math.imul(h ^ (h >>> 13), 1274126177);
    return ((h ^ (h >>> 16)) >>> 0) / 4294967295.0;
}

export function noise3D(x, y, z)
{
    const ix = Math.floor(x), iy = Math.floor(y), iz = Math.floor(z);
    const fx = x - ix, fy = y - iy, fz = z - iz;
    const ux = fx * fx * (3.0 - 2.0 * fx);
    const uy = fy * fy * (3.0 - 2.0 * fy);
    const uz = fz * fz * (3.0 - 2.0 * fz);

    const n000 = hash3(ix,     iy,     iz);
    const n100 = hash3(ix + 1, iy,     iz);
    const n010 = hash3(ix,     iy + 1, iz);
    const n110 = hash3(ix + 1, iy + 1, iz);
    const n001 = hash3(ix,     iy,     iz + 1);
    const n101 = hash3(ix + 1, iy,     iz + 1);
    const n011 = hash3(ix,     iy + 1, iz + 1);
    const n111 = hash3(ix + 1, iy + 1, iz + 1);

    const nx00 = n000 + (n100 - n000) * ux;
    const nx10 = n010 + (n110 - n010) * ux;
    const nx01 = n001 + (n101 - n001) * ux;
    const nx11 = n011 + (n111 - n011) * ux;
    const nxy0 = nx00 + (nx10 - nx00) * uy;
    const nxy1 = nx01 + (nx11 - nx01) * uy;
    return nxy0 + (nxy1 - nxy0) * uz;
}

export function fbm3D(x, y, z, octaves = 4)
{
    let sum = 0.0;
    let amp = 0.5;
    let freq = 1.0;
    for (let i = 0; i < octaves; i++)
    {
        sum += amp * noise3D(x * freq, y * freq, z * freq);
        freq *= 2.04;
        amp *= 0.5;
    }
    return sum;
}

//------------------------------------------------------------------------------------------------------------------------
//                                  BOWYER-WATSON DELAUNAY TRIANGULATION (2D PLANE)
//------------------------------------------------------------------------------------------------------------------------
// Takes points [{u, v, pos:[x,y,z], ...}] in local tangent UV space, returns { triangles: [[i,j,k],...], edges: [[i,j],...] }.

function circumcircleContains(ax, ay, bx, by, cx, cy, px, py)
{
    const d = 2.0 * (ax * (by - cy) + bx * (cy - ay) + cx * (ay - by));
    if (Math.abs(d) < 1e-10) return false;
    const a2 = ax * ax + ay * ay;
    const b2 = bx * bx + by * by;
    const c2 = cx * cx + cy * cy;
    const ux = (a2 * (by - cy) + b2 * (cy - ay) + c2 * (ay - by)) / d;
    const uy = (a2 * (cx - bx) + b2 * (ax - cx) + c2 * (bx - ax)) / d;
    const r2 = (ax - ux) * (ax - ux) + (ay - uy) * (ay - uy);
    const dist2 = (px - ux) * (px - ux) + (py - uy) * (py - uy);
    return dist2 <= r2 + 1e-9;
}

export function computeDelaunayUV(points)
{
    const n = points.length;
    if (n < 3) return { triangles: [], edges: [] };

    let minU = Infinity, minV = Infinity, maxU = -Infinity, maxV = -Infinity;
    for (const p of points)
    {
        if (p.u < minU) minU = p.u;
        if (p.v < minV) minV = p.v;
        if (p.u > maxU) maxU = p.u;
        if (p.v > maxV) maxV = p.v;
    }
    const span = Math.max(maxU - minU, maxV - minV, 1.0) * 10.0;
    const midU = (minU + maxU) * 0.5;
    const midV = (minV + maxV) * 0.5;

    const pts = points.map(p => [p.u, p.v]);
    const st0 = n;
    const st1 = n + 1;
    const st2 = n + 2;
    pts.push([midU - span, midV - span]);
    pts.push([midU + span, midV - span]);
    pts.push([midU, midV + span * 1.6]);

    let tris = [[st0, st1, st2]];

    for (let i = 0; i < n; i++)
    {
        const [pu, pv] = pts[i];
        const bad = [];
        const good = [];
        for (const tri of tris)
        {
            const a = pts[tri[0]], b = pts[tri[1]], c = pts[tri[2]];
            if (circumcircleContains(a[0], a[1], b[0], b[1], c[0], c[1], pu, pv))
            {
                bad.push(tri);
            }
            else
            {
                good.push(tri);
            }
        }

        const edgeCount = new Map();
        const addEdge = (u, v) => {
            const key = u < v ? `${u}_${v}` : `${v}_${u}`;
            edgeCount.set(key, { u: Math.min(u, v), v: Math.max(u, v), count: (edgeCount.get(key)?.count || 0) + 1 });
        };
        for (const tri of bad)
        {
            addEdge(tri[0], tri[1]);
            addEdge(tri[1], tri[2]);
            addEdge(tri[2], tri[0]);
        }

        tris = good;
        for (const e of edgeCount.values())
        {
            if (e.count === 1)
            {
                tris.push([e.u, e.v, i]);
            }
        }
    }

    const validTris = [];
    const edgeSet = new Map();
    for (const tri of tris)
    {
        if (tri[0] >= n || tri[1] >= n || tri[2] >= n) continue;
        // Enforce consistent winding
        const a = pts[tri[0]], b = pts[tri[1]], c = pts[tri[2]];
        const cross = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
        const ordered = cross >= 0 ? [tri[0], tri[1], tri[2]] : [tri[0], tri[2], tri[1]];
        validTris.push(ordered);

        for (let k = 0; k < 3; k++)
        {
            const u = ordered[k];
            const v = ordered[(k + 1) % 3];
            const key = u < v ? `${u}_${v}` : `${v}_${u}`;
            if (!edgeSet.has(key)) edgeSet.set(key, [Math.min(u, v), Math.max(u, v)]);
        }
    }

    return { triangles: validTris, edges: Array.from(edgeSet.values()) };
}

//------------------------------------------------------------------------------------------------------------------------
//                             CATENARY SPLINE RELAXATION & CUBIC CATMULL-ROM EVALUATION
//------------------------------------------------------------------------------------------------------------------------

export function sampleCatenaryCurve(p0, p1, sagAmount, steps = 8, noiseSeed = 0.0, turbAmp = 0.0)
{
    const pts = [];
    const span = vDist(p0, p1);
    const actualSag = sagAmount * (0.35 + 0.65 * Math.min(1.6, span * 0.28));
    for (let i = 0; i <= steps; i++)
    {
        const t = i / steps;
        const base = vLerp(p0, p1, t);
        const parabola = 4.0 * t * (1.0 - t);
        const midEnv = Math.sin(t * Math.PI);
        let nx = 0.0, ny = 0.0, nz = 0.0;
        if (turbAmp > 1e-5 && i > 0 && i < steps)
        {
            nx = (noise3D(base[0] * 1.4 + noiseSeed, base[1] * 1.4, base[2] * 1.4) - 0.5) * turbAmp * midEnv;
            ny = (noise3D(base[0] * 1.4, base[1] * 1.4 + noiseSeed + 7.3, base[2] * 1.4) - 0.5) * turbAmp * midEnv;
            nz = (noise3D(base[0] * 1.4, base[1] * 1.4, base[2] * 1.4 + noiseSeed + 19.1) - 0.5) * turbAmp * 0.5 * midEnv;
        }
        pts.push([
            base[0] + nx,
            base[1] + ny,
            base[2] - actualSag * parabola + nz,
        ]);
    }
    return pts;
}

export function evalCatmullRom(p0, p1, p2, p3, t)
{
    const t2 = t * t;
    const t3 = t2 * t;
    const out = [0, 0, 0];
    for (let k = 0; k < 3; k++)
    {
        out[k] = 0.5 * (
            (2.0 * p1[k]) +
            (-p0[k] + p2[k]) * t +
            (2.0 * p0[k] - 5.0 * p1[k] + 4.0 * p2[k] - p3[k]) * t2 +
            (-p0[k] + 3.0 * p1[k] - 3.0 * p2[k] + p3[k]) * t3
        );
    }
    return out;
}

//------------------------------------------------------------------------------------------------------------------------
//                                  HOST COLLISION MESH RAYCASTER (MOLLER-TRUMBORE)
//------------------------------------------------------------------------------------------------------------------------

export class HostSurfaceCollider
{
    constructor()
    {
        this.triangles = []; // { a, b, c, n, min, max, tag }
    }

    addIndexedMesh(positions, indices, tag = "rock", stride = 3)
    {
        for (let i = 0; i < indices.length; i += 3)
        {
            const ia = indices[i] * stride;
            const ib = indices[i + 1] * stride;
            const ic = indices[i + 2] * stride;
            const a = [positions[ia], positions[ia + 1], positions[ia + 2]];
            const b = [positions[ib], positions[ib + 1], positions[ib + 2]];
            const c = [positions[ic], positions[ic + 1], positions[ic + 2]];
            const e1 = vSub(b, a);
            const e2 = vSub(c, a);
            const n = vNorm(vCross(e1, e2));
            this.triangles.push({
                a, b, c, n, tag,
                min: [Math.min(a[0], b[0], c[0]), Math.min(a[1], b[1], c[1]), Math.min(a[2], b[2], c[2])],
                max: [Math.max(a[0], b[0], c[0]), Math.max(a[1], b[1], c[1]), Math.max(a[2], b[2], c[2])],
            });
        }
    }

    raycast(origin, dir, maxDist = 40.0)
    {
        const d = vNorm(dir);
        let bestT = maxDist;
        let bestHit = null;

        for (let i = 0; i < this.triangles.length; i++)
        {
            const tri = this.triangles[i];
            const e1 = vSub(tri.b, tri.a);
            const e2 = vSub(tri.c, tri.a);
            const pvec = vCross(d, e2);
            const det = vDot(e1, pvec);
            if (Math.abs(det) < 1e-7) continue;

            const invDet = 1.0 / det;
            const tvec = vSub(origin, tri.a);
            const u = vDot(tvec, pvec) * invDet;
            if (u < 0.0 || u > 1.0) continue;

            const qvec = vCross(tvec, e1);
            const v = vDot(d, qvec) * invDet;
            if (v < 0.0 || u + v > 1.0) continue;

            const t = vDot(e2, qvec) * invDet;
            if (t > 0.005 && t < bestT)
            {
                bestT = t;
                bestHit = {
                    dist: t,
                    point: vAdd(origin, vScale(d, t)),
                    normal: tri.n,
                    tag: tri.tag,
                };
            }
        }
        return bestHit;
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                           4x4 MATRIX UTILITIES
//------------------------------------------------------------------------------------------------------------------------

export function mat4Identity()
{
    return new Float32Array([1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]);
}

export function mat4Mul(a, b)
{
    const out = new Float32Array(16);
    for (let c = 0; c < 4; c++)
    {
        for (let r = 0; r < 4; r++)
        {
            out[c * 4 + r] =
                a[0 * 4 + r] * b[c * 4 + 0] +
                a[1 * 4 + r] * b[c * 4 + 1] +
                a[2 * 4 + r] * b[c * 4 + 2] +
                a[3 * 4 + r] * b[c * 4 + 3];
        }
    }
    return out;
}

export function mat4Perspective(fovRad, aspect, near, far)
{
    const f = 1.0 / Math.tan(fovRad * 0.5);
    const out = new Float32Array(16);
    out[0] = f / Math.max(aspect, 0.01);
    out[5] = f;
    out[10] = far / (near - far);
    out[11] = -1.0;
    out[14] = (far * near) / (near - far);
    return out;
}

export function mat4Ortho(l, r, b, t, n, f)
{
    const out = new Float32Array(16);
    out[0] = 2.0 / (r - l);
    out[5] = 2.0 / (t - b);
    out[10] = 1.0 / (n - f);
    out[12] = (l + r) / (l - r);
    out[13] = (b + t) / (b - t);
    out[14] = n / (n - f);
    out[15] = 1.0;
    return out;
}

export function mat4LookAt(eye, target, up)
{
    const zAxis = vNorm(vSub(eye, target));
    const xAxis = vNorm(vCross(up, zAxis));
    const yAxis = vCross(zAxis, xAxis);
    return new Float32Array([
        xAxis[0], yAxis[0], zAxis[0], 0.0,
        xAxis[1], yAxis[1], zAxis[1], 0.0,
        xAxis[2], yAxis[2], zAxis[2], 0.0,
        -vDot(xAxis, eye), -vDot(yAxis, eye), -vDot(zAxis, eye), 1.0,
    ]);
}

export function mat4Invert(m)
{
    const inv = new Float32Array(16);
    inv[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    inv[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    inv[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
    inv[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
    inv[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
    inv[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
    inv[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
    inv[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];
    let det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
    if (Math.abs(det) < 1e-10) return mat4Identity();
    det = 1.0 / det;
    for (let i = 0; i < 16; i++) inv[i] *= det;
    return inv;
}
