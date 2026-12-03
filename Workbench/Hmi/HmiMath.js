/*============================================================================================================================================
                                                 HMIMATH.JS
============================================================================================================================================*/
// 🧩 Minimal column-major mat4 / vec3 helpers for the HMI vehicle viewport (perspective + orthographic
//    cameras, rigid model matrices, screen ray construction and Möller–Trumbore triangle picking).

export function mat4Identity()
{
    return new Float32Array([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]);
}

export function mat4Multiply(a, b)
{
    const out = new Float32Array(16);
    for (let c = 0; c < 4; c++)
    {
        for (let r = 0; r < 4; r++)
        {
            out[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3];
        }
    }
    return out;
}

export function mat4Translate(x, y, z)
{
    const m = mat4Identity();
    m[12] = x; m[13] = y; m[14] = z;
    return m;
}

export function mat4Scale(x, y, z)
{
    const m = mat4Identity();
    m[0] = x; m[5] = y; m[10] = z;
    return m;
}

export function mat4RotateX(radians)
{
    const m = mat4Identity(), c = Math.cos(radians), s = Math.sin(radians);
    m[5] = c; m[6] = s; m[9] = -s; m[10] = c;
    return m;
}

export function mat4RotateY(radians)
{
    const m = mat4Identity(), c = Math.cos(radians), s = Math.sin(radians);
    m[0] = c; m[2] = -s; m[8] = s; m[10] = c;
    return m;
}

export function mat4RotateZ(radians)
{
    const m = mat4Identity(), c = Math.cos(radians), s = Math.sin(radians);
    m[0] = c; m[1] = s; m[4] = -s; m[5] = c;
    return m;
}

export function mat4Perspective(fovYRadians, aspect, near, far)
{
    const f = 1 / Math.tan(fovYRadians / 2);
    const m = new Float32Array(16);
    m[0] = f / aspect; m[5] = f;
    m[10] = (far + near) / (near - far); m[11] = -1;
    m[14] = (2 * far * near) / (near - far);
    return m;
}

export function mat4Orthographic(left, right, bottom, top, near, far)
{
    const m = mat4Identity();
    m[0] = 2 / (right - left); m[5] = 2 / (top - bottom); m[10] = -2 / (far - near);
    m[12] = -(right + left) / (right - left); m[13] = -(top + bottom) / (top - bottom); m[14] = -(far + near) / (far - near);
    return m;
}

export function mat4LookAt(eye, target, up)
{
    const z = vec3Normalize(vec3Subtract(eye, target));
    const x = vec3Normalize(vec3Cross(up, z));
    const y = vec3Cross(z, x);
    return new Float32Array([
        x[0], y[0], z[0], 0,
        x[1], y[1], z[1], 0,
        x[2], y[2], z[2], 0,
        -vec3Dot(x, eye), -vec3Dot(y, eye), -vec3Dot(z, eye), 1,
    ]);
}

export function mat4Inverse(m)
{
    const out = new Float32Array(16);
    const a00 = m[0], a01 = m[1], a02 = m[2], a03 = m[3];
    const a10 = m[4], a11 = m[5], a12 = m[6], a13 = m[7];
    const a20 = m[8], a21 = m[9], a22 = m[10], a23 = m[11];
    const a30 = m[12], a31 = m[13], a32 = m[14], a33 = m[15];
    const b00 = a00 * a11 - a01 * a10, b01 = a00 * a12 - a02 * a10, b02 = a00 * a13 - a03 * a10;
    const b03 = a01 * a12 - a02 * a11, b04 = a01 * a13 - a03 * a11, b05 = a02 * a13 - a03 * a12;
    const b06 = a20 * a31 - a21 * a30, b07 = a20 * a32 - a22 * a30, b08 = a20 * a33 - a23 * a30;
    const b09 = a21 * a32 - a22 * a31, b10 = a21 * a33 - a23 * a31, b11 = a22 * a33 - a23 * a32;
    let det = b00 * b11 - b01 * b10 + b02 * b09 + b03 * b08 - b04 * b07 + b05 * b06;
    if (!det) return mat4Identity();
    det = 1 / det;
    out[0]  = (a11 * b11 - a12 * b10 + a13 * b09) * det;
    out[1]  = (a02 * b10 - a01 * b11 - a03 * b09) * det;
    out[2]  = (a31 * b05 - a32 * b04 + a33 * b03) * det;
    out[3]  = (a22 * b04 - a21 * b05 - a23 * b03) * det;
    out[4]  = (a12 * b08 - a10 * b11 - a13 * b07) * det;
    out[5]  = (a00 * b11 - a02 * b08 + a03 * b07) * det;
    out[6]  = (a32 * b02 - a30 * b05 - a33 * b01) * det;
    out[7]  = (a20 * b05 - a22 * b02 + a23 * b01) * det;
    out[8]  = (a10 * b10 - a11 * b08 + a13 * b06) * det;
    out[9]  = (a01 * b08 - a00 * b10 - a03 * b06) * det;
    out[10] = (a30 * b04 - a31 * b02 + a33 * b00) * det;
    out[11] = (a21 * b02 - a20 * b04 - a23 * b00) * det;
    out[12] = (a11 * b07 - a10 * b09 - a12 * b06) * det;
    out[13] = (a00 * b09 - a01 * b07 + a02 * b06) * det;
    out[14] = (a31 * b01 - a30 * b03 - a32 * b00) * det;
    out[15] = (a20 * b03 - a21 * b01 + a22 * b00) * det;
    return out;
}

export function mat4TransformPoint(m, p)
{
    const x = p[0], y = p[1], z = p[2];
    const w = m[3] * x + m[7] * y + m[11] * z + m[15];
    const iw = w ? 1 / w : 1;
    return [
        (m[0] * x + m[4] * y + m[8] * z + m[12]) * iw,
        (m[1] * x + m[5] * y + m[9] * z + m[13]) * iw,
        (m[2] * x + m[6] * y + m[10] * z + m[14]) * iw,
    ];
}

export function vec3Add(a, b) { return [a[0] + b[0], a[1] + b[1], a[2] + b[2]]; }
export function vec3Subtract(a, b) { return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]; }
export function vec3Scale(a, s) { return [a[0] * s, a[1] * s, a[2] * s]; }
export function vec3Dot(a, b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
export function vec3Length(a) { return Math.hypot(a[0], a[1], a[2]); }
export function vec3Normalize(a) { const l = vec3Length(a) || 1; return [a[0] / l, a[1] / l, a[2] / l]; }
export function vec3Cross(a, b) { return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]; }
export function vec3Lerp(a, b, t) { return [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t]; }

export function clamp01(t) { return t < 0 ? 0 : (t > 1 ? 1 : t); }

/** Ray/triangle intersection (Möller–Trumbore); returns distance along the ray or -1. */
export function intersectRayTriangle(origin, direction, a, b, c)
{
    const edge1 = vec3Subtract(b, a);
    const edge2 = vec3Subtract(c, a);
    const pvec  = vec3Cross(direction, edge2);
    const det   = vec3Dot(edge1, pvec);
    if (det > -1e-7 && det < 1e-7) return -1;
    const invDet = 1 / det;
    const tvec   = vec3Subtract(origin, a);
    const u      = vec3Dot(tvec, pvec) * invDet;
    if (u < 0 || u > 1) return -1;
    const qvec = vec3Cross(tvec, edge1);
    const v    = vec3Dot(direction, qvec) * invDet;
    if (v < 0 || u + v > 1) return -1;
    const t = vec3Dot(edge2, qvec) * invDet;
    return t > 1e-6 ? t : -1;
}
