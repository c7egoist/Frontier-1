/*============================================================================================================================================
                                               CONTROLVEHICLEVIEWPORT.JS
============================================================================================================================================*/
// Dedicated WebGL2 3D ControlVehicle mesh renderer (decodes ControlVehicleBody/Rim/Tyre.face) with internal X-Ray drivetrain,
// 3D-to-2D callout anchor projection, volumetric paint wave, and OS-tailored studio/radar floors.

const VehicleHeightRebase = 0.11285;
const VehicleGroundLift   = 0.53;
const RimToHubScale       = 0.34460 / 0.344818;
const BodyCreaseCosine    = Math.cos(38.0 * Math.PI / 180.0);

const AxleMounts = [
    { label: "FL", mount: [ 1.7274,  1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: false, front: true },
    { label: "FR", mount: [ 1.7274, -1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: true,  front: true },
    { label: "RL", mount: [-1.6686,  1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: false, front: false },
    { label: "RR", mount: [-1.6686, -1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: true,  front: false },
];

function decodeFaceArchive(bytes)
{
    const view = new DataView(bytes);
    const magic = String.fromCharCode(view.getUint8(0), view.getUint8(1), view.getUint8(2), view.getUint8(3));
    if (magic !== "FCT1") throw new Error(`Unexpected geometry magic: ${magic}`);
    const vertexCount = view.getUint32(4, true);
    const faceCount   = view.getUint32(8, true);
    const flags       = view.getUint32(12, true);
    let offset        = 48;

    const positions = new Float32Array(bytes, offset, vertexCount * 3).slice();
    offset += vertexCount * 12;
    const faces     = new Uint32Array(bytes, offset, faceCount * 3).slice();
    offset += faceCount * 12;
    const families  = new Uint32Array(bytes, offset, faceCount).slice();
    offset += faceCount * 4;

    let cornerNormals = null;
    if (flags & 1)
    {
        cornerNormals = new Float32Array(bytes, offset, faceCount * 9).slice();
    }
    return { vertexCount, faceCount, positions, faces, families, cornerNormals };
}

function deriveCreasedNormals(archive)
{
    const { vertexCount, faceCount, positions, faces } = archive;
    const faceNormals = new Float32Array(faceCount * 3);
    const incidence   = Array.from({ length: vertexCount }, () => []);
    for (let f = 0; f < faceCount; f++)
    {
        const a = faces[f * 3] * 3, b = faces[f * 3 + 1] * 3, c = faces[f * 3 + 2] * 3;
        const e1x = positions[b] - positions[a], e1y = positions[b + 1] - positions[a + 1], e1z = positions[b + 2] - positions[a + 2];
        const e2x = positions[c] - positions[a], e2y = positions[c + 1] - positions[a + 1], e2z = positions[c + 2] - positions[a + 2];
        faceNormals[f * 3]     = e1y * e2z - e1z * e2y;
        faceNormals[f * 3 + 1] = e1z * e2x - e1x * e2z;
        faceNormals[f * 3 + 2] = e1x * e2y - e1y * e2x;
        incidence[faces[f * 3]].push(f);
        incidence[faces[f * 3 + 1]].push(f);
        incidence[faces[f * 3 + 2]].push(f);
    }
    const out = new Float32Array(faceCount * 9);
    for (let f = 0; f < faceCount; f++)
    {
        const fx = faceNormals[f * 3], fy = faceNormals[f * 3 + 1], fz = faceNormals[f * 3 + 2];
        const fl = Math.hypot(fx, fy, fz) || 1.0;
        for (let c = 0; c < 3; c++)
        {
            let sx = 0, sy = 0, sz = 0;
            for (const adj of incidence[faces[f * 3 + c]])
            {
                const ax = faceNormals[adj * 3], ay = faceNormals[adj * 3 + 1], az = faceNormals[adj * 3 + 2];
                const al = Math.hypot(ax, ay, az) || 1.0;
                if ((ax * fx + ay * fy + az * fz) / (al * fl) < BodyCreaseCosine) continue;
                sx += ax; sy += ay; sz += az;
            }
            const sl = Math.hypot(sx, sy, sz) || 1.0;
            out[f * 9 + c * 3]     = sx / sl;
            out[f * 9 + c * 3 + 1] = sy / sl;
            out[f * 9 + c * 3 + 2] = sz / sl;
        }
    }
    return out;
}

function buildBodyVertices(archive)
{
    const normals = archive.cornerNormals || deriveCreasedNormals(archive);
    const out = new Float32Array(archive.faceCount * 3 * 7);
    const pos = archive.positions;
    const faces = archive.faces;
    const fam = archive.families;
    for (let f = 0; f < archive.faceCount; f++)
    {
        const fCode = fam[f];
        for (let c = 0; c < 3; c++)
        {
            const vi = faces[f * 3 + c];
            const dst = (f * 3 + c) * 7;
            out[dst + 0] = pos[vi * 3 + 0];
            out[dst + 1] = pos[vi * 3 + 1];
            out[dst + 2] = pos[vi * 3 + 2] - VehicleHeightRebase + VehicleGroundLift;
            out[dst + 3] = normals[f * 9 + c * 3 + 0];
            out[dst + 4] = normals[f * 9 + c * 3 + 1];
            out[dst + 5] = normals[f * 9 + c * 3 + 2];
            out[dst + 6] = fCode;
        }
    }
    return out;
}

function buildWheelVertices(rimArchive, tyreArchive, mirrorRight)
{
    const rimNorm = rimArchive.cornerNormals || deriveCreasedNormals(rimArchive);
    const tyreNorm = tyreArchive.cornerNormals || deriveCreasedNormals(tyreArchive);
    const totalVerts = (rimArchive.faceCount + tyreArchive.faceCount) * 3;
    const out = new Float32Array(totalVerts * 7);
    const ySign = mirrorRight ? -1.0 : 1.0;
    let cursor = 0;

    const appendPart = (arch, norms, scale, famOverride) => {
        for (let f = 0; f < arch.faceCount; f++)
        {
            const fCode = famOverride >= 0 ? famOverride : arch.families[f];
            const order = mirrorRight ? [0, 2, 1] : [0, 1, 2];
            for (const c of order)
            {
                const vi = arch.faces[f * 3 + c];
                out[cursor + 0] = arch.positions[vi * 3 + 0] * scale;
                out[cursor + 1] = arch.positions[vi * 3 + 1] * scale * ySign;
                out[cursor + 2] = arch.positions[vi * 3 + 2] * scale;
                out[cursor + 3] = norms[f * 9 + c * 3 + 0];
                out[cursor + 4] = norms[f * 9 + c * 3 + 1] * ySign;
                out[cursor + 5] = norms[f * 9 + c * 3 + 2];
                out[cursor + 6] = fCode;
                cursor += 7;
            }
        }
    };
    appendPart(rimArchive, rimNorm, RimToHubScale, 8);
    appendPart(tyreArchive, tyreNorm, 1.0, 10);
    return out;
}

function buildFloorVertices()
{
    const s = 22.0;
    const pts = [
        [-s, -s, 0], [ s, -s, 0], [ s,  s, 0],
        [-s, -s, 0], [ s,  s, 0], [-s,  s, 0],
    ];
    const out = new Float32Array(pts.length * 7);
    for (let i = 0; i < pts.length; i++)
    {
        out[i * 7 + 0] = pts[i][0];
        out[i * 7 + 1] = pts[i][1];
        out[i * 7 + 2] = pts[i][2];
        out[i * 7 + 3] = 0;
        out[i * 7 + 4] = 0;
        out[i * 7 + 5] = 1;
        out[i * 7 + 6] = 99;
    }
    return out;
}

function appendBoxMesh(arr, cx, cy, cz, hx, hy, hz, fam)
{
    const n = [[0, 0, 1], [0, 0, -1], [1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0]];
    const u = [[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [-1, 0, 0], [1, 0, 0]];
    const v = [[0, 1, 0], [0, 1, 0], [0, 0, 1], [0, 0, 1], [0, 0, 1], [0, 0, 1]];
    const s = [[hx, hy, hz], [hx, hy, hz], [hy, hz, hx], [hy, hz, hx], [hx, hz, hy], [hx, hz, hy]];
    for (let f = 0; f < 6; f++)
    {
        const pt = (su, sv) => [
            cx + n[f][0] * s[f][2] + u[f][0] * su * s[f][0] + v[f][0] * sv * s[f][1],
            cy + n[f][1] * s[f][2] + u[f][1] * su * s[f][0] + v[f][1] * sv * s[f][1],
            cz + n[f][2] * s[f][2] + u[f][2] * su * s[f][0] + v[f][2] * sv * s[f][1],
        ];
        const a = pt(-1, -1), b = pt(1, -1), c = pt(1, 1), d = pt(-1, 1);
        for (const p of [a, b, c, a, c, d])
        {
            arr.push(p[0], p[1], p[2], n[f][0], n[f][1], n[f][2], fam);
        }
    }
}

function buildXrayPowertrainAssembly()
{
    // Detailed internal structural chassis, 800V skateboard battery pack, front/rear inverters & wishbone suspension (1a277bc0 look)
    const arr = [];
    // Central high-voltage skateboard battery pack (fam 12 = emerald/cyan tech core)
    appendBoxMesh(arr, 0.03, 0.0, 0.45, 1.15, 0.64, 0.065, 12);
    // Longitudinal cell bank ribs (fam 14 = warm amber copper highlights)
    for (let r = -2; r <= 2; r++)
    {
        appendBoxMesh(arr, 0.03, r * 0.22, 0.525, 1.04, 0.035, 0.018, 14);
    }
    // Front & Rear Dual-Motor Drive Units
    appendBoxMesh(arr, 1.727, 0.0, 0.52, 0.24, 0.34, 0.16, 12);
    appendBoxMesh(arr, -1.668, 0.0, 0.52, 0.28, 0.38, 0.18, 12);
    // Axle half-shafts & coilover strut towers
    for (const ax of AxleMounts)
    {
        const yMid = ax.mount[1] * 0.52;
        appendBoxMesh(arr, ax.mount[0], yMid, ax.mount[2], 0.055, 0.44, 0.055, 12);
        appendBoxMesh(arr, ax.mount[0], ax.mount[1] * 0.80, ax.mount[2] + 0.22, 0.065, 0.065, 0.24, 14);
        // Brake rotor & caliper inside hub
        appendBoxMesh(arr, ax.mount[0], ax.mount[1] * 0.90, ax.mount[2], 0.16, 0.025, 0.16, 14);
    }
    return new Float32Array(arr);
}

function buildUnitBoxVertices(familyCode)
{
    const arr = [];
    appendBoxMesh(arr, 0, 0, 0, 0.5, 0.5, 0.5, familyCode);
    return new Float32Array(arr);
}

function mat4Identity()
{
    return new Float32Array([1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  0, 0, 0, 1]);
}

function mat4Multiply(a, b)
{
    const o = new Float32Array(16);
    for (let c = 0; c < 4; c++)
    {
        for (let r = 0; r < 4; r++)
        {
            o[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3];
        }
    }
    return o;
}

function mat4Translate(x, y, z)
{
    const m = mat4Identity();
    m[12] = x; m[13] = y; m[14] = z;
    return m;
}

function mat4Scale(sx, sy, sz)
{
    const m = mat4Identity();
    m[0] = sx; m[5] = sy; m[10] = sz;
    return m;
}

function mat4RotateZ(rad)
{
    const c = Math.cos(rad), s = Math.sin(rad);
    return new Float32Array([c, s, 0, 0,  -s, c, 0, 0,  0, 0, 1, 0,  0, 0, 0, 1]);
}

function mat4RotateY(rad)
{
    const c = Math.cos(rad), s = Math.sin(rad);
    return new Float32Array([c, 0, -s, 0,  0, 1, 0, 0,  s, 0, c, 0,  0, 0, 0, 1]);
}

function mat4RotateX(rad)
{
    const c = Math.cos(rad), s = Math.sin(rad);
    return new Float32Array([1, 0, 0, 0,  0, c, s, 0,  0, -s, c, 0,  0, 0, 0, 1]);
}

function mat4Perspective(fovRad, aspect, nearZ, farZ)
{
    const f = 1.0 / Math.tan(fovRad * 0.5);
    const nf = 1.0 / (nearZ - farZ);
    return new Float32Array([
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, (farZ + nearZ) * nf, -1,
        0, 0, 2 * farZ * nearZ * nf, 0,
    ]);
}

function cross3(a, b) { return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]; }
function normalize3(v) { const l = Math.hypot(v[0], v[1], v[2]) || 1.0; return [v[0] / l, v[1] / l, v[2] / l]; }

function mat4LookAt(eye, target, up)
{
    const f = normalize3([target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]]);
    const r = normalize3(cross3(f, up));
    const u = cross3(r, f);
    return new Float32Array([
        r[0], u[0], -f[0], 0,
        r[1], u[1], -f[1], 0,
        r[2], u[2], -f[2], 0,
        -(r[0] * eye[0] + r[1] * eye[1] + r[2] * eye[2]),
        -(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]),
         (f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2]),
        1,
    ]);
}

const VERTEX_SHADER = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in float aFamily;

uniform mat4 uViewProj;
uniform mat4 uModel;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out float vFamily;

void main()
{
    vec4 wp = uModel * vec4(aPosition, 1.0);
    vWorldPos = wp.xyz;
    vWorldNormal = normalize(mat3(uModel) * aNormal);
    vFamily = aFamily;
    gl_Position = uViewProj * wp;
}
`;

const FRAGMENT_SHADER = `#version 300 es
precision highp float;

in vec3 vWorldPos;
in vec3 vWorldNormal;
in float vFamily;

uniform vec3  uCameraPos;
uniform int   uLayerKind;       // 0 = Mesh, 1 = Floor
uniform int   uFloorStyle;      // 0 = Aero Tiled Radar, 1 = Monolith Studio, 2 = Terra Topo Disc
uniform int   uHeadlampMode;
uniform int   uAmberDrl;
uniform int   uWelcomeCarpet;
uniform vec3  uAccentRgb;
uniform vec3  uPrevPaintRgb;
uniform float uPrevRoughness;
uniform vec3  uNewPaintRgb;
uniform float uNewRoughness;
uniform vec3  uPaintWaveOrigin;
uniform float uPaintWaveRadius;
uniform float uPaintWaveActive;
uniform float uXrayActive;
uniform float uScanlineX;
uniform float uWheelGlowActive;
uniform float uWheelHighlightMask;
uniform float uDoorPulse;
uniform float uHonkPulse;
uniform float uTimeSec;

out vec4 oFragColor;

void main()
{
    vec3 N = normalize(vWorldNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);
    float ndv = clamp(dot(N, V), 0.0, 1.0);
    float fresnel = pow(1.0 - ndv, 3.2);

    if (uLayerKind == 1)
    {
        vec2 p = vWorldPos.xy;
        float radial = length(p);
        vec2 mounts[4];
        mounts[0] = vec2( 1.7274,  1.0475);
        mounts[1] = vec2( 1.7274, -1.0475);
        mounts[2] = vec2(-1.6686,  1.0475);
        mounts[3] = vec2(-1.6686, -1.0475);

        float carMask = smoothstep(2.85, 0.35, length(p * vec2(0.42, 0.94)));
        float wheelShadow = 0.0;
        vec3 wheelGroundGlow = vec3(0.0);
        for (int i = 0; i < 4; i++)
        {
            float d = length(p - mounts[i]);
            wheelShadow += smoothstep(0.68, 0.14, d) * 0.45;
            if (uWheelGlowActive > 0.5)
            {
                wheelGroundGlow += vec3(1.0, 0.62, 0.14) * exp(-d * 2.4) * 0.48;
            }
        }
        float shadow = clamp(carMask * 0.68 + wheelShadow, 0.0, 0.90);

        vec3 lightPool = vec3(0.0);
        if (uHeadlampMode > 0)
        {
            float fwd = max(0.0, p.x - 2.05);
            float spread = 0.55 + fwd * 0.42;
            float beam = smoothstep(spread, 0.08, abs(abs(p.y) - 0.68)) * exp(-fwd * 0.22) * step(2.0, p.x);
            float mult = (uHeadlampMode == 1) ? 0.50 : ((uHeadlampMode == 2) ? 0.92 : 1.45);
            vec3 bCol = (uHeadlampMode == 3) ? vec3(0.76, 0.94, 1.0) : vec3(0.98, 0.98, 1.0);
            lightPool += bCol * beam * mult * 0.60;
        }
        if (uWelcomeCarpet > 0)
        {
            float wing = smoothstep(1.42, 0.15, abs(p.x)) * smoothstep(2.55, 0.95, abs(p.y)) * step(0.95, abs(p.y));
            float stripe = 0.55 + 0.45 * cos(p.x * 16.0);
            lightPool += uAccentRgb * wing * stripe * 0.48;
        }

        if (uFloorStyle == 0)
        {
            // Aero HyperOS: Dark tiled studio slab (0f40180f) + Concentric radar rings (f4a32b90) + warm tyre reflections
            vec2 tileUv = fract(p * 0.85);
            float tileSeam = 1.0 - smoothstep(0.0, 0.018, min(min(tileUv.x, 1.0 - tileUv.x), min(tileUv.y, 1.0 - tileUv.y)));
            float dist = length(p * vec2(0.76, 1.0));
            float rings = 0.0;
            for (int r = 1; r <= 4; r++)
            {
                float rr = 2.05 + float(r) * 0.70;
                rings += (1.0 - smoothstep(0.014, 0.044, abs(dist - rr))) * (0.42 - float(r) * 0.07);
            }
            vec3 slab = mix(vec3(0.055, 0.058, 0.068), vec3(0.025, 0.027, 0.033), tileSeam * 0.75);
            vec3 col = slab * (1.0 - shadow * 0.78) + uAccentRgb * rings + wheelGroundGlow + lightPool;
            float fade = exp(-radial * 0.11);
            oFragColor = vec4(col * fade, clamp(fade * 0.94, 0.0, 1.0));
            return;
        }
        else if (uFloorStyle == 2)
        {
            // Terra Expedition: Elevated circular topo-compass disc (7beb2bfb) with glowing cyan cross-section laser line
            float discDist = length(p * vec2(0.84, 1.0));
            float discMask = 1.0 - smoothstep(3.32, 3.44, discDist);
            float rim = 1.0 - smoothstep(0.02, 0.09, abs(discDist - 3.24));
            float innerRing = 1.0 - smoothstep(0.015, 0.05, abs(discDist - 2.38));
            float topo = 1.0 - smoothstep(0.0, 0.04, abs(fract(sin(p.x * 1.15) * 0.45 + cos(p.y * 1.25) * 0.45 + radial * 0.75) - 0.5));
            float crossLine = (1.0 - smoothstep(0.01, 0.045, abs(p.x))) * discMask;
            vec3 discBase = vec3(0.042, 0.056, 0.062) * (1.0 - shadow * 0.65);
            vec3 col = discBase * discMask
                     + uAccentRgb * (rim * 0.90 + innerRing * 0.45 + topo * 0.22 * discMask)
                     + vec3(0.24, 0.94, 1.00) * crossLine * 0.85
                     + wheelGroundGlow * 0.65
                     + lightPool;
            float alpha = clamp(discMask * 0.92 + rim + length(lightPool), 0.0, 0.98);
            oFragColor = vec4(col, alpha);
            return;
        }
        else
        {
            // Monolith Studio: Architectural dark matte floor + subtle studio rim halo
            float halo = (1.0 - smoothstep(0.015, 0.06, abs(length(p * vec2(0.58, 0.92)) - 2.75))) * 0.28;
            vec3 col = vec3(0.04, 0.044, 0.052) * (1.0 - shadow * 0.85) + uAccentRgb * halo + lightPool;
            float alpha = clamp(shadow * 0.88 + halo + length(lightPool), 0.0, 0.94) * exp(-radial * 0.13);
            oFragColor = vec4(col, alpha);
            return;
        }
    }

    int fam = int(vFamily + 0.5);
    vec3 albedo = uNewPaintRgb;
    float rough = uNewRoughness;
    float paintWaveEdge = 0.0;

    if (fam == 6 || fam == 7 || fam == 9)
    {
        if (uPaintWaveActive > 0.5)
        {
            float distW = length(vWorldPos - uPaintWaveOrigin);
            float blend = 1.0 - smoothstep(uPaintWaveRadius - 0.22, uPaintWaveRadius + 0.14, distW);
            albedo = mix(uPrevPaintRgb, uNewPaintRgb, blend);
            rough  = mix(uPrevRoughness, uNewRoughness, blend);
            paintWaveEdge = exp(-pow((distW - uPaintWaveRadius) / 0.14, 2.0));
        }
    }
    else if (fam == 4) { albedo = vec3(0.05, 0.06, 0.08); rough = 0.08; }
    else if (fam == 5) { albedo = vec3(0.11, 0.12, 0.14); rough = 0.62; }
    else if (fam == 8) { albedo = vec3(0.74, 0.77, 0.82); rough = 0.16; }
    else if (fam == 10){ albedo = vec3(0.075, 0.078, 0.088); rough = 0.72; }
    else if (fam == 12){ albedo = vec3(0.14, 0.86, 0.62); rough = 0.20; } // X-Ray emerald drivetrain
    else if (fam == 13){ albedo = vec3(0.96, 0.60, 0.18); rough = 0.20; } // Door/latch beacon
    else if (fam == 14){ albedo = vec3(0.98, 0.58, 0.16); rough = 0.22; } // Amber suspension & battery ribs

    // Emissive lamps
    if (fam == 1 && vWorldPos.x > 1.35 && uHeadlampMode > 0)
    {
        vec3 hCol = (uHeadlampMode == 3) ? vec3(0.84, 0.96, 1.0) : vec3(1.0, 0.98, 0.94);
        float pwr = (uHeadlampMode == 1) ? 1.45 : ((uHeadlampMode == 2) ? 2.15 : 3.10);
        oFragColor = vec4(hCol * pwr * (1.0 + uHonkPulse * 0.9), 1.0);
        return;
    }
    if (fam == 2 && vWorldPos.x > 1.25 && uAmberDrl > 0)
    {
        oFragColor = vec4(vec3(1.0, 0.52, 0.12) * 1.95, 1.0);
        return;
    }
    if (fam == 3 && vWorldPos.x < -1.35)
    {
        oFragColor = vec4(vec3(1.0, 0.14, 0.18) * (1.65 + uDoorPulse * 0.75), 1.0);
        return;
    }

    vec3 Lkey = normalize(vec3(0.62, 0.48, 0.78));
    vec3 Lrim = normalize(vec3(-0.70, -0.58, 0.38));
    vec3 Hkey = normalize(Lkey + V);
    vec3 Hrim = normalize(Lrim + V);

    float ndlKey = max(dot(N, Lkey), 0.0);
    float ndlRim = max(dot(N, Lrim), 0.0);
    float ndlTop = max(N.z, 0.0);

    float specPow = mix(96.0, 14.0, rough);
    float spec1 = pow(max(dot(N, Hkey), 0.0), specPow) * mix(1.45, 0.35, rough);
    float spec2 = pow(max(dot(N, Hrim), 0.0), specPow * 0.7) * 0.48;
    vec3 R = reflect(-V, N);
    float softbox = smoothstep(0.42, 0.96, R.z) * (1.0 - rough * 0.7);
    vec3 envSky = mix(vec3(0.11, 0.13, 0.17), vec3(0.42, 0.48, 0.58), ndlTop * 0.75 + 0.25);

    vec3 lit = albedo * (envSky * 0.92 + vec3(1.0, 0.98, 0.95) * ndlKey * 0.88 + uAccentRgb * ndlRim * 0.38 + vec3(0.55, 0.66, 0.84) * ndlTop * 0.25)
             + vec3(0.95, 0.97, 1.0) * (spec1 + softbox * 0.82)
             + mix(vec3(0.82, 0.90, 1.0), uAccentRgb, 0.38) * (spec2 + fresnel * 0.72);

    if (paintWaveEdge > 0.01)
    {
        lit += mix(uNewPaintRgb * 1.45 + vec3(0.35), vec3(1.0), 0.4) * paintWaveEdge * 1.55;
    }

    // Glowing amber-gold tyres in X-Ray / TPMS / Aero look (0f40180f)
    if ((uWheelGlowActive > 0.5 || uWheelHighlightMask > 0.5) && (fam == 8 || fam == 10))
    {
        float pulse = 0.78 + 0.22 * sin(uTimeSec * 4.2);
        float mult = uWheelHighlightMask > 0.5 ? 1.25 : 0.72;
        lit += vec3(1.0, 0.66, 0.14) * (0.28 + fresnel * 1.15) * pulse * mult;
    }

    if (fam == 12)
    {
        lit = mix(vec3(0.12, 0.90, 0.62), vec3(0.24, 0.88, 1.00), 0.4 + 0.3 * sin(uTimeSec * 2.0)) * (0.85 + fresnel * 1.1);
    }
    if (fam == 14)
    {
        lit = vec3(0.98, 0.62, 0.16) * (0.85 + fresnel * 1.2);
    }
    if (fam == 13)
    {
        lit = uAccentRgb * (1.2 + fresnel * 1.2) * (0.65 + 0.35 * sin(uTimeSec * 4.5));
    }

    lit = lit / (vec3(1.0) + lit * 0.24);

    if (uXrayActive > 0.5 && (fam == 6 || fam == 7 || fam == 9 || fam == 4))
    {
        float scanBand = exp(-pow((vWorldPos.x - uScanlineX) / 0.09, 2.0));
        float gridX = 1.0 - smoothstep(0.0, 0.028, abs(fract(vWorldPos.x * 4.8) - 0.5));
        float gridY = 1.0 - smoothstep(0.0, 0.028, abs(fract(vWorldPos.y * 4.8) - 0.5));
        float wire = max(gridX, gridY);
        if (vWorldPos.x < uScanlineX)
        {
            float alpha = clamp(0.12 + fresnel * 0.52 + wire * 0.32, 0.10, 0.72);
            vec3 xrayCol = mix(lit * 0.32, vec3(0.20, 0.86, 1.0), 0.52 + wire * 0.38);
            xrayCol += vec3(0.35, 0.94, 1.0) * scanBand * 1.65;
            oFragColor = vec4(xrayCol * alpha, alpha);
            return;
        }
        lit += vec3(0.28, 0.90, 1.0) * scanBand * 1.45;
    }

    oFragColor = vec4(lit, 1.0);
}
`;

export class ControlVehicleViewport
{
    constructor(canvas)
    {
        this.canvas = canvas;
        this.gl = canvas.getContext("webgl2", { alpha: true, antialias: true, premultipliedAlpha: true });
        this.ready = false;
        this.meshes = {};
        this.camYaw = 0.62;
        this.camPitch = 0.24;
        this.camDist = 8.4;
        this.camTarget = [0.0, 0.0, 0.62];
        this.seededCamera = false;
        this.wheelSpinRad = 0.0;
        this.lastEye = [5, 4, 2];
        this.lastTarget = [0, 0, 0.6];
        this.lastFovRad = 0.42;
        this.lastAspect = 16 / 9;
        this.lastViewProj = mat4Identity();
        this.projectedAnchors = {};

        if (this.gl)
        {
            this.initializeGl();
            this.loadControlVehicleMeshes();
        }
    }

    compileShader(type, source)
    {
        const gl = this.gl;
        const sh = gl.createShader(type);
        gl.shaderSource(sh, source);
        gl.compileShader(sh);
        if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS))
        {
            console.error("ControlVehicleViewport shader error:", gl.getShaderInfoLog(sh));
        }
        return sh;
    }

    uploadBuffer(verts)
    {
        const gl = this.gl;
        const vao = gl.createVertexArray();
        const vbo = gl.createBuffer();
        gl.bindVertexArray(vao);
        gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
        gl.bufferData(gl.ARRAY_BUFFER, verts, gl.STATIC_DRAW);
        const stride = 7 * 4;
        gl.enableVertexAttribArray(0);
        gl.vertexAttribPointer(0, 3, gl.FLOAT, false, stride, 0);
        gl.enableVertexAttribArray(1);
        gl.vertexAttribPointer(1, 3, gl.FLOAT, false, stride, 12);
        gl.enableVertexAttribArray(2);
        gl.vertexAttribPointer(2, 1, gl.FLOAT, false, stride, 24);
        gl.bindVertexArray(null);
        return { vao, vertexCount: verts.length / 7 };
    }

    initializeGl()
    {
        const gl = this.gl;
        const vs = this.compileShader(gl.VERTEX_SHADER, VERTEX_SHADER);
        const fs = this.compileShader(gl.FRAGMENT_SHADER, FRAGMENT_SHADER);
        this.prog = gl.createProgram();
        gl.attachShader(this.prog, vs);
        gl.attachShader(this.prog, fs);
        gl.linkProgram(this.prog);

        this.meshes.floor = this.uploadBuffer(buildFloorVertices());
        this.meshes.xrayChassis = this.uploadBuffer(buildXrayPowertrainAssembly());
        this.meshes.beaconBox = this.uploadBuffer(buildUnitBoxVertices(13));
    }

    async loadControlVehicleMeshes()
    {
        try
        {
            const base = "./EngineContent/EnvironmentArchives/ControlVehicle";
            const [bodyBytes, rimBytes, tyreBytes] = await Promise.all([
                fetch(`${base}/ControlVehicleBody.face`).then((r) => r.arrayBuffer()),
                fetch(`${base}/ControlVehicleRim.face`).then((r) => r.arrayBuffer()),
                fetch(`${base}/ControlVehicleTyre.face`).then((r) => r.arrayBuffer()),
            ]);

            const bodyArch = decodeFaceArchive(bodyBytes);
            const rimArch  = decodeFaceArchive(rimBytes);
            const tyreArch = decodeFaceArchive(tyreBytes);

            this.meshes.body       = this.uploadBuffer(buildBodyVertices(bodyArch));
            this.meshes.wheelLeft  = this.uploadBuffer(buildWheelVertices(rimArch, tyreArch, false));
            this.meshes.wheelRight = this.uploadBuffer(buildWheelVertices(rimArch, tyreArch, true));
            this.ready = true;
        }
        catch (err)
        {
            console.error("Failed to decode ControlVehicle .face archives:", err);
        }
    }

    projectWorldToScreenNorm(wx, wy, wz)
    {
        const m = this.lastViewProj;
        const cx = m[0] * wx + m[4] * wy + m[8]  * wz + m[12];
        const cy = m[1] * wx + m[5] * wy + m[9]  * wz + m[13];
        const cw = m[3] * wx + m[7] * wy + m[11] * wz + m[15];
        if (Math.abs(cw) < 1e-4) return { x: 0.5, y: 0.5, visible: false };
        const ndcX = cx / cw;
        const ndcY = cy / cw;
        return {
            x: (ndcX * 0.5) + 0.5,
            y: 0.5 - (ndcY * 0.5),
            visible: ndcX > -1.05 && ndcX < 1.05 && ndcY > -1.05 && ndcY < 1.05,
        };
    }

    projectPointerToVehicle3D(normX, normY)
    {
        const eye = this.lastEye;
        const tgt = this.lastTarget;
        const fwd = normalize3([tgt[0] - eye[0], tgt[1] - eye[1], tgt[2] - eye[2]]);
        const right = normalize3(cross3(fwd, [0, 0, 1]));
        const up = cross3(right, fwd);
        const halfH = Math.tan(this.lastFovRad * 0.5);
        const halfW = halfH * this.lastAspect;
        const ndcX = (normX * 2.0) - 1.0;
        const ndcY = 1.0 - (normY * 2.0);
        const dir = normalize3([
            fwd[0] + right[0] * ndcX * halfW + up[0] * ndcY * halfH,
            fwd[1] + right[1] * ndcX * halfW + up[1] * ndcY * halfH,
            fwd[2] + right[2] * ndcX * halfW + up[2] * ndcY * halfH,
        ]);

        const bMin = [-2.4, -1.05, 0.25];
        const bMax = [ 2.4,  1.05, 1.48];
        let tNear = -1e9, tFar = 1e9;
        for (let k = 0; k < 3; k++)
        {
            const invD = Math.abs(dir[k]) > 1e-6 ? 1.0 / dir[k] : 1e6;
            let t0 = (bMin[k] - eye[k]) * invD;
            let t1 = (bMax[k] - eye[k]) * invD;
            if (t0 > t1) { const tmp = t0; t0 = t1; t1 = tmp; }
            tNear = Math.max(tNear, t0);
            tFar = Math.min(tFar, t1);
        }
        if (tNear <= tFar && tFar > 0.1)
        {
            const tHit = tNear > 0.1 ? tNear : tFar;
            return [
                Math.max(-2.35, Math.min(2.35, eye[0] + dir[0] * tHit)),
                Math.max(-1.05, Math.min(1.05, eye[1] + dir[1] * tHit)),
                Math.max(0.28, Math.min(1.44, eye[2] + dir[2] * tHit)),
            ];
        }
        return [0.35, 0.35, 0.92];
    }

    renderFrame(dtSec, kernel)
    {
        const gl = this.gl;
        if (!gl || !this.ready) return;

        const dpr = Math.min(2, window.devicePixelRatio || 1);
        const w = this.canvas.clientWidth || 1280;
        const h = this.canvas.clientHeight || 720;
        if (this.canvas.width !== Math.round(w * dpr) || this.canvas.height !== Math.round(h * dpr))
        {
            this.canvas.width = Math.round(w * dpr);
            this.canvas.height = Math.round(h * dpr);
        }

        const profile = kernel.getActiveProfile();
        const osId = profile.osId;
        const appId = kernel.activeAppId;

        let floorStyle = osId === "aero" ? 0 : (osId === "terra" ? 2 : 1);
        let goalYaw = 0.62 + kernel.orbitYawOffset;
        let goalPitch = 0.24 + kernel.orbitPitchOffset;
        let goalDist = 8.45 + kernel.orbitZoomOffset;
        let goalTarget = [0.0, 0.0, 0.62];
        let fovDeg = 23.0;

        if (kernel.lockMode === "screensaver")
        {
            goalYaw = (0.56 + kernel.elapsedSec * 0.12) % (Math.PI * 2.0);
            goalPitch = 0.22;
            goalDist = 8.35;
            goalTarget = [0.0, 0.0, 0.58];
            fovDeg = 22.5;
        }
        else if (appId === "home")
        {
            if (osId === "aero")
            {
                goalYaw = 0.68 + kernel.orbitYawOffset;
                goalPitch = 0.25 + kernel.orbitPitchOffset;
                goalDist = 8.35 + kernel.orbitZoomOffset;
                goalTarget = [0.06, -0.02, 0.60];
            }
            else if (osId === "monolith")
            {
                goalYaw = 0.44 + kernel.orbitYawOffset;
                goalPitch = 0.17 + kernel.orbitPitchOffset;
                goalDist = 8.75 + kernel.orbitZoomOffset;
                goalTarget = [-0.10, 0.08, 0.60];
            }
            else
            {
                goalYaw = 0.78 + kernel.orbitYawOffset;
                goalPitch = (kernel.overheadView ? 1.28 : 0.30) + kernel.orbitPitchOffset;
                goalDist = 8.65 + kernel.orbitZoomOffset;
                goalTarget = [0.0, 0.0, 0.56];
            }
        }
        else if (appId === "vehicle")
        {
            const tab = kernel.vehicleSubTab;
            if (tab === "suspension")
            {
                goalYaw = 1.38 + kernel.orbitYawOffset;
                goalPitch = 0.11 + kernel.orbitPitchOffset;
                goalDist = 8.65 + kernel.orbitZoomOffset;
                goalTarget = [0.42, -0.34, 0.54];
            }
            else if (tab === "xray")
            {
                goalYaw = (kernel.overheadView ? 1.56 : 0.76) + kernel.orbitYawOffset;
                goalPitch = (kernel.overheadView ? 1.32 : 0.34) + kernel.orbitPitchOffset;
                goalDist = 8.85 + kernel.orbitZoomOffset;
                goalTarget = [0.48, -0.32, 0.54];
            }
            else if (tab === "doors")
            {
                goalYaw = 0.84 + kernel.orbitYawOffset;
                goalPitch = 0.30 + kernel.orbitPitchOffset;
                goalDist = 8.90 + kernel.orbitZoomOffset;
                goalTarget = [0.46, -0.34, 0.55];
            }
            else
            {
                goalYaw = 0.64 + kernel.orbitYawOffset;
                goalPitch = 0.24 + kernel.orbitPitchOffset;
                goalDist = 8.80 + kernel.orbitZoomOffset;
                goalTarget = [0.46, -0.32, 0.56];
            }
        }

        goalPitch = Math.max(0.05, Math.min(1.46, goalPitch));
        goalDist = Math.max(5.8, Math.min(13.0, goalDist));

        if (!this.seededCamera)
        {
            this.camYaw = goalYaw;
            this.camPitch = goalPitch;
            this.camDist = goalDist;
            this.camTarget = [...goalTarget];
            this.seededCamera = true;
        }
        else
        {
            const b = Math.min(1.0, dtSec * 8.5);
            this.camYaw += (goalYaw - this.camYaw) * b;
            this.camPitch += (goalPitch - this.camPitch) * b;
            this.camDist += (goalDist - this.camDist) * b;
            this.camTarget[0] += (goalTarget[0] - this.camTarget[0]) * b;
            this.camTarget[1] += (goalTarget[1] - this.camTarget[1]) * b;
            this.camTarget[2] += (goalTarget[2] - this.camTarget[2]) * b;
        }

        const speedSign = kernel.gear === "R" ? -1.0 : 1.0;
        this.wheelSpinRad = (this.wheelSpinRad + (kernel.speedKph * 0.27778 / 0.36) * dtSec * speedSign) % (Math.PI * 2.0);

        const cp = Math.cos(this.camPitch), sp = Math.sin(this.camPitch);
        const cy = Math.cos(this.camYaw), sy = Math.sin(this.camYaw);
        const eye = [
            this.camTarget[0] + this.camDist * cp * cy,
            this.camTarget[1] + this.camDist * cp * sy,
            this.camTarget[2] + this.camDist * sp,
        ];
        const aspect = w / Math.max(1, h);
        const vp = mat4Multiply(
            mat4Perspective(fovDeg * Math.PI / 180.0, aspect, 0.25, 90.0),
            mat4LookAt(eye, this.camTarget, [0, 0, 1])
        );
        this.lastEye = eye;
        this.lastTarget = [...this.camTarget];
        this.lastFovRad = fovDeg * Math.PI / 180.0;
        this.lastAspect = aspect;
        this.lastViewProj = vp;

        // Compute projected screen anchors for floating 3D-tracked PSI / latch pins
        this.projectedAnchors = {};
        for (const ax of AxleMounts)
        {
            this.projectedAnchors[ax.label] = this.projectWorldToScreenNorm(ax.mount[0], ax.mount[1], ax.mount[2] + 0.14);
        }
        this.projectedAnchors.frunk = this.projectWorldToScreenNorm(1.88, 0.0, 1.05 + kernel.suspensionHeaveM);
        this.projectedAnchors.tailgate = this.projectWorldToScreenNorm(-1.92, 0.0, 1.18 + kernel.suspensionHeaveM);

        gl.viewport(0, 0, this.canvas.width, this.canvas.height);
        gl.clearColor(0, 0, 0, 0);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
        gl.enable(gl.DEPTH_TEST);
        gl.depthMask(true);

        gl.useProgram(this.prog);
        const uViewProj = gl.getUniformLocation(this.prog, "uViewProj");
        const uModel    = gl.getUniformLocation(this.prog, "uModel");
        const uCamPos   = gl.getUniformLocation(this.prog, "uCameraPos");
        const uLayer    = gl.getUniformLocation(this.prog, "uLayerKind");
        const uFloor    = gl.getUniformLocation(this.prog, "uFloorStyle");
        const uHead     = gl.getUniformLocation(this.prog, "uHeadlampMode");
        const uAmber    = gl.getUniformLocation(this.prog, "uAmberDrl");
        const uCarpet   = gl.getUniformLocation(this.prog, "uWelcomeCarpet");
        const uAccent   = gl.getUniformLocation(this.prog, "uAccentRgb");
        const uPrevCol  = gl.getUniformLocation(this.prog, "uPrevPaintRgb");
        const uPrevRgh  = gl.getUniformLocation(this.prog, "uPrevRoughness");
        const uNewCol   = gl.getUniformLocation(this.prog, "uNewPaintRgb");
        const uNewRgh   = gl.getUniformLocation(this.prog, "uNewRoughness");
        const uWaveOrg  = gl.getUniformLocation(this.prog, "uPaintWaveOrigin");
        const uWaveRad  = gl.getUniformLocation(this.prog, "uPaintWaveRadius");
        const uWaveAct  = gl.getUniformLocation(this.prog, "uPaintWaveActive");
        const uXrayAct  = gl.getUniformLocation(this.prog, "uXrayActive");
        const uScanX    = gl.getUniformLocation(this.prog, "uScanlineX");
        const uWheelGlw = gl.getUniformLocation(this.prog, "uWheelGlowActive");
        const uWheelHl  = gl.getUniformLocation(this.prog, "uWheelHighlightMask");
        const uDoorPls  = gl.getUniformLocation(this.prog, "uDoorPulse");
        const uHonkPls  = gl.getUniformLocation(this.prog, "uHonkPulse");
        const uTimeSec  = gl.getUniformLocation(this.prog, "uTimeSec");

        const accent = kernel.getActiveAccent();
        const newPaint = kernel.getActivePaint();
        const prevPreset = kernel.prevPaintIndex;
        const wheelGlow = (kernel.xrayEnabled || osId === "aero" || (appId === "vehicle" && kernel.vehicleSubTab === "xray")) ? 1.0 : 0.0;

        gl.uniformMatrix4fv(uViewProj, false, vp);
        gl.uniform3fv(uCamPos, eye);
        gl.uniform1i(uFloor, floorStyle);
        gl.uniform1i(uHead, kernel.headlampMode);
        gl.uniform1i(uAmber, kernel.amberDrl ? 1 : 0);
        gl.uniform1i(uCarpet, kernel.welcomeCarpet ? 1 : 0);
        gl.uniform3fv(uAccent, accent.rgb);
        gl.uniform3fv(uPrevCol, this._resolvePaintRgb(prevPreset));
        gl.uniform1f(uPrevRgh, this._resolvePaintRough(prevPreset));
        gl.uniform3fv(uNewCol, newPaint.rgb);
        gl.uniform1f(uNewRgh, newPaint.rough);
        gl.uniform3fv(uWaveOrg, kernel.paintWaveOrigin);
        gl.uniform1f(uWaveRad, kernel.paintWaveRadius);
        gl.uniform1f(uWaveAct, kernel.paintWaveActive ? 1.0 : 0.0);
        gl.uniform1f(uXrayAct, kernel.xrayEnabled ? 1.0 : 0.0);
        gl.uniform1f(uScanX, kernel.xrayCutawayX);
        gl.uniform1f(uWheelGlw, wheelGlow);
        gl.uniform1f(uDoorPls, (kernel.frunkOpen || kernel.tailgateOpen || !kernel.doorsLocked) ? 1.0 : 0.0);
        gl.uniform1f(uHonkPls, kernel.honkPulseSec > 0 ? 1.0 : 0.0);
        gl.uniform1f(uTimeSec, kernel.elapsedSec);

        // 1. Floor slab / radar / topo disc
        gl.enable(gl.BLEND);
        gl.blendFuncSeparate(gl.ONE, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
        gl.depthMask(false);
        gl.uniform1i(uLayer, 1);
        gl.uniformMatrix4fv(uModel, false, mat4Identity());
        gl.bindVertexArray(this.meshes.floor.vao);
        gl.drawArrays(gl.TRIANGLES, 0, this.meshes.floor.vertexCount);
        gl.depthMask(true);
        gl.disable(gl.BLEND);

        // 2. Internal X-Ray Powertrain, Battery & Suspension Assembly
        gl.uniform1i(uLayer, 0);
        gl.uniform1f(uWheelHl, 0.0);
        if (kernel.xrayEnabled || (appId === "vehicle" && kernel.vehicleSubTab === "suspension"))
        {
            const chassisM = mat4Translate(0.0, 0.0, kernel.suspensionHeaveM * 0.5);
            gl.uniformMatrix4fv(uModel, false, chassisM);
            gl.bindVertexArray(this.meshes.xrayChassis.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.xrayChassis.vertexCount);
        }

        // 3. Frunk / Tailgate Beacons
        if (kernel.frunkOpen)
        {
            const fM = mat4Multiply(mat4Translate(1.88, 0.0, 1.05 + kernel.suspensionHeaveM), mat4Scale(0.26, 0.68, 0.03));
            gl.uniformMatrix4fv(uModel, false, fM);
            gl.bindVertexArray(this.meshes.beaconBox.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.beaconBox.vertexCount);
        }
        if (kernel.tailgateOpen)
        {
            const tM = mat4Multiply(mat4Translate(-1.92, 0.0, 1.18 + kernel.suspensionHeaveM), mat4Scale(0.24, 0.74, 0.03));
            gl.uniformMatrix4fv(uModel, false, tM);
            gl.bindVertexArray(this.meshes.beaconBox.vao);
            gl.drawArrays(gl.TRIANGLES, 0, this.meshes.beaconBox.vertexCount);
        }

        // 4. Four ControlVehicle Wheels
        const frontRad = (kernel.frontSteerDeg ?? 0) * Math.PI / 180.0;
        const rearRad  = (kernel.rearSteerDeg ?? 0) * Math.PI / 180.0;
        for (let wi = 0; wi < AxleMounts.length; wi++)
        {
            const ax = AxleMounts[wi];
            const hl = (appId === "vehicle" && kernel.vehicleSubTab === "xray" && kernel.selectedTyreIndex === wi) ? 1.0 : 0.0;
            gl.uniform1f(uWheelHl, hl);
            let wm = mat4Translate(ax.mount[0], ax.mount[1], ax.mount[2]);
            if (ax.front && Math.abs(frontRad) > 1e-4) wm = mat4Multiply(wm, mat4RotateZ(frontRad));
            else if (!ax.front && Math.abs(rearRad) > 1e-4) wm = mat4Multiply(wm, mat4RotateZ(rearRad));
            wm = mat4Multiply(wm, mat4RotateY(this.wheelSpinRad));
            gl.uniformMatrix4fv(uModel, false, wm);
            const mesh = ax.mirror ? this.meshes.wheelRight : this.meshes.wheelLeft;
            gl.bindVertexArray(mesh.vao);
            gl.drawArrays(gl.TRIANGLES, 0, mesh.vertexCount);
        }
        gl.uniform1f(uWheelHl, 0.0);

        // 5. ControlVehicle Body Shell
        const pitchRad = (kernel.pitchDeg ?? 0) * Math.PI / 180.0 * 0.35;
        const rollRad  = (kernel.rollDeg ?? 0) * Math.PI / 180.0 * 0.35;
        let bodyM = mat4Translate(0.0, 0.0, kernel.suspensionHeaveM);
        bodyM = mat4Multiply(bodyM, mat4RotateY(pitchRad));
        bodyM = mat4Multiply(bodyM, mat4RotateX(rollRad));

        if (kernel.xrayEnabled)
        {
            gl.enable(gl.BLEND);
            gl.blendFuncSeparate(gl.ONE, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
            gl.depthMask(false);
        }
        gl.uniformMatrix4fv(uModel, false, bodyM);
        gl.bindVertexArray(this.meshes.body.vao);
        gl.drawArrays(gl.TRIANGLES, 0, this.meshes.body.vertexCount);
        if (kernel.xrayEnabled)
        {
            gl.depthMask(true);
            gl.disable(gl.BLEND);
        }
    }

    _resolvePaintRgb(idx)
    {
        const presets = [
            [0.11, 0.12, 0.15], [0.56, 0.60, 0.66], [0.85, 0.88, 0.92], [0.12, 0.25, 0.48],
            [0.76, 0.17, 0.14], [0.68, 0.36, 0.20], [0.22, 0.30, 0.26], [0.09, 0.30, 0.22],
        ];
        return presets[(idx ?? 0) % presets.length];
    }

    _resolvePaintRough(idx)
    {
        const roughs = [0.14, 0.16, 0.12, 0.14, 0.13, 0.34, 0.38, 0.14];
        return roughs[(idx ?? 0) % roughs.length];
    }
}
