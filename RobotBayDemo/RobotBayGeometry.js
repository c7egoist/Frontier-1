/*============================================================================================================================================
                                                  ROBOTBAYGEOMETRY.JS
============================================================================================================================================*/
// FCT1 ControlVehicle (Real Families 6..15 + Hinged Openable Front Hood) + High-Detail 6-Axis Industrial Robot Castings

const VehicleHeightRebase  = 0.11285;
const VehicleGroundLift    = 0.53;
const RimToHubScale        = 0.34460 / 0.344818;
const BodyCreaseCosine     = Math.cos(38.0 * Math.PI / 180.0);
const CornerNormalsPresent = 1;

export const BayAxleMounts = [
    { label: "FL", mount: [ 1.7274,  1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: false },
    { label: "FR", mount: [ 1.7274, -1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: true  },
    { label: "RL", mount: [-1.6686,  1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: false },
    { label: "RR", mount: [-1.6686, -1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: true  },
];

export function decodeFaceArchive(bytes)
{
    const view  = new DataView(bytes);
    const magic = String.fromCharCode(view.getUint8(0), view.getUint8(1), view.getUint8(2), view.getUint8(3));
    if (magic !== "FCT1") throw new Error(`Unexpected FCT1 header: ${magic}`);
    const vertexCount = view.getUint32(4, true);
    const faceCount   = view.getUint32(8, true);
    const flags       = view.getUint32(12, true);
    let offset        = 48;

    const positions = new Float32Array(bytes, offset, vertexCount * 3).slice();
    offset += vertexCount * 12;
    const faces = new Uint32Array(bytes, offset, faceCount * 3).slice();
    offset += faceCount * 12;
    const families = new Uint32Array(bytes, offset, faceCount).slice();
    offset += faceCount * 4;
    const cornerNormals = (flags & CornerNormalsPresent)
        ? new Float32Array(bytes, offset, faceCount * 9).slice()
        : null;
    return { vertexCount, faceCount, positions, faces, families, cornerNormals };
}

function deriveCreasedNormals(archive)
{
    const { vertexCount, faceCount, positions, faces } = archive;
    const faceNormals = new Float32Array(faceCount * 3);
    const incidence = Array.from({ length: vertexCount }, () => []);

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

// Separates ControlVehicleBody.face into main body + hinged front hood panel (real families 6..15)
export function buildVehicleBodyWithHood(archive, openAngleRad = 0.68)
{
    const { faceCount, positions, faces, families, cornerNormals } = archive;
    const normals = cornerNormals ?? deriveCreasedNormals(archive);
    const bodyList = [];
    const hoodList = [];
    const lift = VehicleGroundLift - VehicleHeightRebase;
    const hinge = [1.45, 0.0, 1.14];
    const cosA = Math.cos(-openAngleRad), sinA = Math.sin(-openAngleRad); // Negative pitch around +Y lifts front nose (+X) up (+Z)

    for (let f = 0; f < faceCount; f++)
    {
        const fam = families[f];
        let col = [0.16, 0.18, 0.22, -2.0]; // Painted body (families 6, 7, 8)
        if (fam === 9)                col = [0.05, 0.07, 0.11, 0.06]; // Smoked glass greenhouse
        else if (fam === 12 || fam === 13) col = [0.95, 0.97, 1.00, -1.0]; // Front LED headlamps
        else if (fam === 14)          col = [0.95, 0.20, 0.16, -1.0]; // Rear tailbar
        else if (fam === 15)          col = [0.07, 0.075, 0.085, 0.60]; // Underbody / diffuser

        // Detect front hood triangles in family 6 so they hinge cleanly upward for R7 Engine Inspector
        let cx = 0, cy = 0, cz = 0;
        for (let c = 0; c < 3; c++)
        {
            const vi = faces[f * 3 + c];
            cx += positions[vi * 3];
            cy += positions[vi * 3 + 1];
            cz += positions[vi * 3 + 2] + lift;
        }
        cx /= 3; cy /= 3; cz /= 3;
        const isHood = (fam === 6 && cx > 1.45 && Math.abs(cy) < 0.78 && cz > 0.92);

        const dstList = isHood ? hoodList : bodyList;
        for (let c = 0; c < 3; c++)
        {
            const vi = faces[f * 3 + c];
            let px = positions[vi * 3];
            let py = positions[vi * 3 + 1];
            let pz = positions[vi * 3 + 2] + lift;
            let nx = normals[f * 9 + c * 3];
            let ny = normals[f * 9 + c * 3 + 1];
            let nz = normals[f * 9 + c * 3 + 2];

            if (isHood)
            {
                const rx = px - hinge[0], rz = pz - hinge[2];
                px = hinge[0] + rx * cosA + rz * sinA;
                pz = hinge[2] - rx * sinA + rz * cosA;
                const rnx = nx, rnz = nz;
                nx = rnx * cosA + rnz * sinA;
                nz = -rnx * sinA + rnz * cosA;
            }
            dstList.push(px, py, pz, nx, ny, nz, col[0], col[1], col[2], col[3]);
        }
    }

    // Add detailed 800V Twin-Motor Engine Bay Assembly under the opened front hood!
    const darkBay    = [0.06, 0.065, 0.075, 0.78];
    const alloyFin   = [0.68, 0.72, 0.78, 0.22];
    const copperBus  = [0.85, 0.48, 0.20, 0.16];
    const hvOrange   = [0.95, 0.42, 0.08, 0.30];
    const cyanGlow   = [0.18, 0.88, 0.98, -1.0];

    appendBox(bodyList, 2.08, 0.0, 0.84, 0.56, 0.62, 0.06, darkBay); // Engine bay tub floor
    appendBox(bodyList, 2.05, 0.0, 0.93, 0.34, 0.30, 0.08, [0.18, 0.20, 0.24, 0.28]); // Inverter main housing
    for (let fin = -0.22; fin <= 0.22; fin += 0.08)
    {
        appendBox(bodyList, 2.05, fin, 1.02, 0.28, 0.014, 0.025, alloyFin); // Machined cooling fins
    }
    appendCylinderSegment(bodyList, [1.80, -0.44, 0.94], [1.80, 0.44, 0.94], 0.065, 0.065, 12, copperBus); // Twin motor stator bar
    appendCylinderSegment(bodyList, [2.42, -0.34, 0.94], [2.42, 0.34, 0.94], 0.045, 0.045, 10, hvOrange);  // HV cable conduit
    appendBox(bodyList, 2.15,  0.38, 0.96, 0.14, 0.10, 0.05, [0.16, 0.34, 0.48, 0.26]); // Coolant reservoir
    appendBox(bodyList, 2.15, -0.38, 0.96, 0.14, 0.10, 0.05, [0.24, 0.26, 0.30, 0.28]); // Brake boost manifold
    appendBox(bodyList, 1.88,  0.00, 1.03, 0.05, 0.24, 0.015, cyanGlow); // Live 800V status strip
    // 800V Battery Terminal Test Posts (+ Red & - Black) at X=2.24, Y=+-0.22
    appendCylinderSegment(bodyList, [2.24,  0.22, 0.96], [2.24,  0.22, 1.06], 0.036, 0.030, 10, [0.95, 0.20, 0.18, -1.0]);
    appendCylinderSegment(bodyList, [2.24, -0.22, 0.96], [2.24, -0.22, 1.06], 0.036, 0.030, 10, [0.24, 0.92, 0.65, -1.0]);

    return {
        bodyVerts: new Float32Array(bodyList),
        hoodVerts: new Float32Array(hoodList),
    };
}

export function buildLocalWheelVerts(rimArchive, tyreArchive, mirror, rimRgb = [0.68, 0.72, 0.78], tyreRgb = [0.14, 0.12, 0.11])
{
    const rimCol  = [rimRgb[0],  rimRgb[1],  rimRgb[2],  0.16];
    const tyreCol = [tyreRgb[0], tyreRgb[1], tyreRgb[2], 0.76];

    const parts = [
        { archive: rimArchive, scale: RimToHubScale, color: rimCol },
        { archive: tyreArchive, scale: 1.0, color: tyreCol },
    ];
    let totalTris = 0;
    for (const p of parts) totalTris += p.archive.faceCount;
    const out = new Float32Array(totalTris * 3 * 10);
    let cursor = 0;
    const signY = mirror ? -1.0 : 1.0;

    for (const p of parts)
    {
        const { faceCount, positions, faces, cornerNormals } = p.archive;
        const normals = cornerNormals ?? deriveCreasedNormals(p.archive);
        for (let f = 0; f < faceCount; f++)
        {
            const order = mirror ? [0, 2, 1] : [0, 1, 2];
            for (const c of order)
            {
                const vIdx = faces[f * 3 + c];
                out[cursor++] = positions[vIdx * 3] * p.scale;
                out[cursor++] = positions[vIdx * 3 + 1] * p.scale * signY;
                out[cursor++] = positions[vIdx * 3 + 2] * p.scale;
                out[cursor++] = normals[f * 9 + c * 3];
                out[cursor++] = normals[f * 9 + c * 3 + 1] * signY;
                out[cursor++] = normals[f * 9 + c * 3 + 2];
                out[cursor++] = p.color[0];
                out[cursor++] = p.color[1];
                out[cursor++] = p.color[2];
                out[cursor++] = p.color[3];
            }
        }
    }
    return out;
}

function pushTri(arr, p0, p1, p2, n0, n1, n2, colRough)
{
    for (const [p, n] of [[p0, n0], [p1, n1], [p2, n2]])
    {
        arr.push(p[0], p[1], p[2], n[0], n[1], n[2], colRough[0], colRough[1], colRough[2], colRough[3]);
    }
}

export function appendBox(arr, cx, cy, cz, hx, hy, hz, colRough, rightAxis = [1, 0, 0], fwdAxis = [0, 1, 0], upAxis = [0, 0, 1])
{
    const faces = [
        { n: upAxis,   u: rightAxis, v: fwdAxis,   s: [hx, hy, hz] },
        { n: [-upAxis[0], -upAxis[1], -upAxis[2]], u: [-rightAxis[0], -rightAxis[1], -rightAxis[2]], v: fwdAxis, s: [hx, hy, hz] },
        { n: rightAxis, u: [-fwdAxis[0], -fwdAxis[1], -fwdAxis[2]], v: upAxis, s: [hy, hz, hx] },
        { n: [-rightAxis[0], -rightAxis[1], -rightAxis[2]], u: fwdAxis, v: upAxis, s: [hy, hz, hx] },
        { n: fwdAxis,  u: rightAxis, v: upAxis,    s: [hx, hz, hy] },
        { n: [-fwdAxis[0], -fwdAxis[1], -fwdAxis[2]], u: [-rightAxis[0], -rightAxis[1], -rightAxis[2]], v: upAxis, s: [hx, hz, hy] },
    ];
    for (const f of faces)
    {
        const pt = (su, sv) => [
            cx + f.n[0] * f.s[2] + f.u[0] * su * f.s[0] + f.v[0] * sv * f.s[1],
            cy + f.n[1] * f.s[2] + f.u[1] * su * f.s[0] + f.v[1] * sv * f.s[1],
            cz + f.n[2] * f.s[2] + f.u[2] * su * f.s[0] + f.v[2] * sv * f.s[1],
        ];
        const a = pt(-1, -1), b = pt(1, -1), c = pt(1, 1), d = pt(-1, 1);
        pushTri(arr, a, b, c, f.n, f.n, f.n, colRough);
        pushTri(arr, a, c, d, f.n, f.n, f.n, colRough);
    }
}

export function appendCylinderSegment(arr, pA, pB, rA, rB, sides, colRough)
{
    const dx = pB[0] - pA[0], dy = pB[1] - pA[1], dz = pB[2] - pA[2];
    const len = Math.hypot(dx, dy, dz);
    if (len < 1e-5) return;
    const axis = [dx / len, dy / len, dz / len];
    const ref = Math.abs(axis[2]) < 0.9 ? [0, 0, 1] : [1, 0, 0];
    const ux = axis[1] * ref[2] - axis[2] * ref[1];
    const uy = axis[2] * ref[0] - axis[0] * ref[2];
    const uz = axis[0] * ref[1] - axis[1] * ref[0];
    const ul = Math.hypot(ux, uy, uz) || 1.0;
    const u = [ux / ul, uy / ul, uz / ul];
    const v = [
        axis[1] * u[2] - axis[2] * u[1],
        axis[2] * u[0] - axis[0] * u[2],
        axis[0] * u[1] - axis[1] * u[0],
    ];

    for (let i = 0; i < sides; i++)
    {
        const a0 = (i / sides) * Math.PI * 2;
        const a1 = ((i + 1) / sides) * Math.PI * 2;
        const n0 = [Math.cos(a0) * u[0] + Math.sin(a0) * v[0], Math.cos(a0) * u[1] + Math.sin(a0) * v[1], Math.cos(a0) * u[2] + Math.sin(a0) * v[2]];
        const n1 = [Math.cos(a1) * u[0] + Math.sin(a1) * v[0], Math.cos(a1) * u[1] + Math.sin(a1) * v[1], Math.cos(a1) * u[2] + Math.sin(a1) * v[2]];

        const pA0 = [pA[0] + n0[0] * rA, pA[1] + n0[1] * rA, pA[2] + n0[2] * rA];
        const pA1 = [pA[0] + n1[0] * rA, pA[1] + n1[1] * rA, pA[2] + n1[2] * rA];
        const pB0 = [pB[0] + n0[0] * rB, pB[1] + n0[1] * rB, pB[2] + n0[2] * rB];
        const pB1 = [pB[0] + n1[0] * rB, pB[1] + n1[1] * rB, pB[2] + n1[2] * rB];

        pushTri(arr, pA0, pA1, pB1, n0, n1, n1, colRough);
        pushTri(arr, pA0, pB1, pB0, n0, n1, n0, colRough);
        const negAxis = [-axis[0], -axis[1], -axis[2]];
        pushTri(arr, pA, pA1, pA0, negAxis, negAxis, negAxis, colRough);
        pushTri(arr, pB, pB0, pB1, axis, axis, axis, colRough);
    }
}

export function buildStaticBayEnvironmentVerts()
{
    const v = [];
    const floorDark   = [0.068, 0.072, 0.085, 0.72];
    const floorBay    = [0.088, 0.094, 0.110, 0.58];
    const safetyAmber = [0.85, 0.58, 0.12, 0.35];
    const steelFrame  = [0.16, 0.18, 0.22, 0.32];
    const steelLight  = [0.34, 0.38, 0.44, 0.24];
    const cyanLed     = [0.18, 0.82, 0.96, -1.0];
    const emeraldLed  = [0.16, 0.88, 0.62, -1.0];

    // Expanded service bay floor & vehicle plinth matching full 6.22m x 2.50m car footprint
    appendBox(v, 0.2, 0.0, -0.05, 7.6, 5.2, 0.05, floorDark);
    appendBox(v, 0.0, 0.0, 0.008, 3.28, 1.38, 0.008, floorBay);

    // Safety exclusion perimeter lines around ControlVehicle
    appendBox(v, 0.0,  1.48, 0.012, 3.38, 0.032, 0.006, safetyAmber);
    appendBox(v, 0.0, -1.48, 0.012, 3.38, 0.032, 0.006, safetyAmber);
    appendBox(v,  3.38, 0.0, 0.012, 0.032, 1.48, 0.006, safetyAmber);
    appendBox(v, -3.38, 0.0, 0.012, 0.032, 1.48, 0.006, safetyAmber);

    // Heavy Bolted Pedestals for R1..R4 & R6
    const bases = [
        [ 1.73,  2.68],
        [-1.67, -2.68],
        [ 1.10, -2.68],
        [-1.65,  2.68],
        [ 0.05,  2.68],
    ];
    for (const [bx, by] of bases)
    {
        appendBox(v, bx, by, 0.03, 0.42, 0.42, 0.03, steelFrame);
        appendCylinderSegment(v, [bx, by, 0.06], [bx, by, 0.48], 0.28, 0.24, 16, steelFrame);
        appendCylinderSegment(v, [bx, by, 0.48], [bx, by, 0.56], 0.26, 0.26, 16, steelLight); // Slew ring collar
    }

    // Heavy Crane Tower Pedestal for R7 Humanoid Engine Inspector ([4.25, 0, 0])
    appendBox(v, 4.25, 0.0, 0.05, 0.48, 0.48, 0.05, steelFrame);
    appendCylinderSegment(v, [4.25, 0.0, 0.10], [4.25, 0.0, 2.25], 0.26, 0.21, 16, [0.22, 0.26, 0.32, 0.30]);

    // Overhead Dual-Beam Gantry Structure for R5 Paint Robot (Z = 3.25m, X = -3.75..+3.75, Y = +-3.20)
    for (const gx of [-3.75, 3.75])
    {
        for (const gy of [-3.20, 3.20])
        {
            appendBox(v, gx, gy, 1.62, 0.14, 0.14, 1.62, steelFrame);
            appendBox(v, gx, gy, 0.04, 0.26, 0.26, 0.04, steelLight);
        }
        appendBox(v, gx, 0.0, 3.24, 0.11, 3.24, 0.12, steelFrame);
    }
    appendBox(v, 0.0,  3.20, 3.24, 3.80, 0.10, 0.12, steelLight);
    appendBox(v, 0.0, -3.20, 3.24, 3.80, 0.10, 0.12, steelLight);

    // Dual-Lane Electronic Tyre Conveyor Tracks (FL at X=2.5..3.9, Y=2.22 & 3.04; RR at X=-2.5..-3.9, Y=-2.22 & -3.04)
    const rollerCol = [0.46, 0.50, 0.56, 0.24];
    const amberLed  = [0.96, 0.58, 0.14, -1.0];
    for (const [cx, yOut, yIn] of [[3.15, 2.22, 3.04], [-3.09, -2.22, -3.04]])
    {
        // Outbound Used-Tyre Conveyor Lane (amber rails)
        appendBox(v, cx, yOut, 0.08, 0.72, 0.22, 0.08, steelFrame);
        appendBox(v, cx, yOut + 0.20, 0.17, 0.70, 0.016, 0.014, amberLed);
        appendBox(v, cx, yOut - 0.20, 0.17, 0.70, 0.016, 0.014, amberLed);
        // Inbound Fresh-Tyre Electronic Lane (base frame; dynamic compound LED strips rendered in dynamic pass)
        appendBox(v, cx, yIn, 0.08, 0.72, 0.22, 0.08, steelFrame);
        for (let r = -0.56; r <= 0.56; r += 0.22)
        {
            appendCylinderSegment(v, [cx + r, yOut - 0.16, 0.155], [cx + r, yOut + 0.16, 0.155], 0.022, 0.022, 8, rollerCol);
            appendCylinderSegment(v, [cx + r, yIn  - 0.16, 0.155], [cx + r, yIn  + 0.16, 0.155], 0.022, 0.022, 8, rollerCol);
        }
    }

    // R7 Front Engine-Bay Parts Tray (Fresh Parts at [3.38, -0.56] & Used Bin at [3.38, +0.56])
    appendCylinderSegment(v, [3.38, -0.56, 0.0], [3.38, -0.56, 0.96], 0.08, 0.07, 10, steelFrame);
    appendBox(v, 3.38, -0.56, 0.98, 0.24, 0.24, 0.03, steelLight);
    appendBox(v, 3.38, -0.56, 1.01, 0.20, 0.015, 0.01, emeraldLed);
    appendCylinderSegment(v, [3.38,  0.56, 0.0], [3.38,  0.56, 0.96], 0.08, 0.07, 10, steelFrame);
    appendBox(v, 3.38,  0.56, 0.98, 0.24, 0.24, 0.03, [0.18, 0.15, 0.14, 0.40]);
    appendBox(v, 3.38,  0.56, 1.01, 0.20, 0.015, 0.01, amberLed);

    // Equipment Stations: TIG Welder Unit (R3), Dual EV/Fuel Dispenser (R4), Water Pump (R6)
    appendBox(v, 2.35, -2.68, 0.44, 0.26, 0.24, 0.44, [0.14, 0.26, 0.42, 0.38]);
    appendCylinderSegment(v, [2.35, -3.02, 0.0], [2.35, -3.02, 1.18], 0.11, 0.11, 12, [0.18, 0.32, 0.24, 0.32]);
    appendBox(v, -2.55, 2.68, 0.62, 0.28, 0.26, 0.62, [0.13, 0.16, 0.18, 0.32]);
    appendBox(v, -2.26, 2.68, 0.88, 0.015, 0.18, 0.09, [0.06, 0.08, 0.10, 0.22]); // Dispenser meter screen
    appendBox(v, 0.05, 3.22, 0.42, 0.28, 0.22, 0.42, [0.14, 0.22, 0.28, 0.32]);
    appendBox(v, 0.05, 2.99, 0.68, 0.18, 0.01, 0.03, cyanLed);

    return new Float32Array(v);
}

// Helper: Builds a detailed cast-industrial 6-axis pedestal robot from its true turret yaw + link joints
function appendIndustrialArmAssembly(v, r)
{
    const bx = r.basePos[0], by = r.basePos[1];
    const yaw = r.j1Yaw;
    const ux = Math.cos(yaw), uy = Math.sin(yaw);     // Turret forward axis
    const rx = -uy, ry = ux;                          // Turret lateral right axis

    const j0 = r.joints[0]; // Shoulder pivot
    const j1 = r.joints[1]; // Elbow pivot
    const j2 = r.joints[2]; // Wrist pivot
    const j3 = r.joints[3]; // Tool tip

    const castCol   = [r.brandCol[0], r.brandCol[1], r.brandCol[2], 0.28];
    const darkCast  = [0.13, 0.14, 0.17, 0.36];
    const chromeCol = [0.84, 0.87, 0.92, 0.12];
    const hoseCol   = [0.07, 0.075, 0.09, 0.78];

    // 1. Rotating J1 Turret Carousel + Counterweight Block + Side Servo Motor
    appendCylinderSegment(v, [bx, by, 0.56], [bx, by, 0.72], 0.23, 0.21, 16, castCol);
    // Dual shoulder clevis cheeks
    appendBox(v, j0[0] + rx * 0.14, j0[1] + ry * 0.14, j0[2] - 0.04, 0.13, 0.035, 0.14, castCol, [ux, uy, 0], [rx, ry, 0], [0, 0, 1]);
    appendBox(v, j0[0] - rx * 0.14, j0[1] - ry * 0.14, j0[2] - 0.04, 0.13, 0.035, 0.14, castCol, [ux, uy, 0], [rx, ry, 0], [0, 0, 1]);
    // Rear counterweight + J2 servo drum
    appendBox(v, bx - ux * 0.22, by - uy * 0.22, 0.68, 0.14, 0.18, 0.12, darkCast, [ux, uy, 0], [rx, ry, 0], [0, 0, 1]);
    appendCylinderSegment(v, [j0[0] - rx * 0.24, j0[1] - ry * 0.24, j0[2]], [j0[0] + rx * 0.24, j0[1] + ry * 0.24, j0[2]], 0.11, 0.11, 14, darkCast);

    // 2. Ribbed Dual-Beam Upper Arm + Twin Hydraulic Counterbalance Cylinders
    for (const side of [-1, 1])
    {
        const offX = rx * 0.08 * side, offY = ry * 0.08 * side;
        appendCylinderSegment(v, [j0[0] + offX, j0[1] + offY, j0[2]], [j1[0] + offX * 0.75, j1[1] + offY * 0.75, j1[2]], 0.062, 0.052, 10, castCol);
    }
    // Hydraulic cylinder housing + chrome piston rod parallel behind upper arm
    const cylAnchor = [bx - ux * 0.14, by - uy * 0.14, 0.76];
    const armMid    = [(j0[0] + j1[0]) * 0.5 - ux * 0.08, (j0[1] + j1[1]) * 0.5 - uy * 0.08, (j0[2] + j1[2]) * 0.5];
    const cylMid    = [(cylAnchor[0] + armMid[0]) * 0.5, (cylAnchor[1] + armMid[1]) * 0.5, (cylAnchor[2] + armMid[2]) * 0.5];
    appendCylinderSegment(v, cylAnchor, cylMid, 0.055, 0.055, 10, darkCast);
    appendCylinderSegment(v, cylMid, armMid, 0.026, 0.026, 10, chromeCol);

    // 3. Offset J3 Elbow Housing + Rear Motor Canister + Tapered Forearm
    appendCylinderSegment(v, [j1[0] - rx * 0.16, j1[1] - ry * 0.16, j1[2]], [j1[0] + rx * 0.16, j1[1] + ry * 0.16, j1[2]], 0.10, 0.10, 14, darkCast);
    const forearmDir = [j2[0] - j1[0], j2[1] - j1[1], j2[2] - j1[2]];
    const fl = Math.hypot(...forearmDir) || 1.0;
    const fux = forearmDir[0] / fl, fuy = forearmDir[1] / fl, fuz = forearmDir[2] / fl;
    appendCylinderSegment(v, [j1[0] - fux * 0.24, j1[1] - fuy * 0.24, j1[2] - fuz * 0.24], j1, 0.085, 0.095, 12, darkCast); // Rear elbow motor
    appendCylinderSegment(v, j1, j2, 0.082, 0.052, 12, castCol); // Tapered forearm tube

    // 4. Corrugated Dress-Pack Cable Conduit looping cleanly over elbow to wrist
    const pLoop1 = [j0[0] + rx * 0.14, j0[1] + ry * 0.14, j0[2] + 0.16];
    const pLoop2 = [j1[0] + rx * 0.13, j1[1] + ry * 0.13, j1[2] + 0.18];
    const pLoop3 = [j2[0] + rx * 0.08, j2[1] + ry * 0.08, j2[2] + 0.09];
    appendCylinderSegment(v, pLoop1, pLoop2, 0.026, 0.026, 8, hoseCol);
    appendCylinderSegment(v, pLoop2, pLoop3, 0.024, 0.024, 8, hoseCol);

    // 5. 3-Axis Articulated Wrist Collar
    appendCylinderSegment(v, [j2[0] - fux * 0.08, j2[1] - fuy * 0.08, j2[2] - fuz * 0.08], j2, 0.068, 0.068, 12, darkCast);
    const td = r.toolDir;
    appendCylinderSegment(v, j2, [j2[0] + td[0] * 0.08, j2[1] + td[1] * 0.08, j2[2] + td[2] * 0.08], 0.062, 0.054, 12, chromeCol);
}

export function buildDynamicRobotsVerts(kinematics)
{
    const v = [];
    const jointDark = [0.12, 0.13, 0.16, 0.35];
    const darkMetal = [0.22, 0.24, 0.28, 0.22];
    const chromeCol = [0.84, 0.87, 0.92, 0.14];
    const copperCol = [0.84, 0.48, 0.20, 0.18];

    // Electronic Tyre Track Active Compound LED Strips (change color with player's tyre choice!)
    const tyreSpec = kinematics.getSelectedTyreCompound();
    const trackLed = [tyreSpec.ledRgb[0], tyreSpec.ledRgb[1], tyreSpec.ledRgb[2], -1.0];
    for (const [cx, yIn] of [[3.15, 3.04], [-3.09, -3.04]])
    {
        appendBox(v, cx, yIn + 0.20, 0.17, 0.70, 0.018, 0.016, trackLed);
        appendBox(v, cx, yIn - 0.20, 0.17, 0.70, 0.018, 0.016, trackLed);
    }

    // R4 Dispenser Meter Status LED (Emerald for EV 800V, Amber for Fuel Pump)
    const r4Led = kinematics.r4Mode === "fuel" ? [0.98, 0.62, 0.16, -1.0] : [0.16, 0.92, 0.64, -1.0];
    appendBox(v, -2.25, 2.68, 0.88, 0.012, 0.15, 0.06, r4Led);

    // Hydraulic 4-Point Scissor Chassis Lift / Jack Machine under ControlVehicle!
    const liftZ = kinematics.vehicleLiftZ;
    const jackTopZ = 0.21 + liftZ;
    const liftLed = liftZ > 0.05 ? [0.98, 0.62, 0.14, -1.0] : [0.18, 0.88, 0.56, -1.0];
    // Floor base rails & recessed pit frame
    appendBox(v, 0.0,  0.54, 0.02, 1.32, 0.12, 0.02, jointDark);
    appendBox(v, 0.0, -0.54, 0.02, 1.32, 0.12, 0.02, jointDark);
    // Twin X-Scissor Articulated Lift Arms + Dual Chrome Hydraulic Pistons
    for (const sy of [-0.54, 0.54])
    {
        appendCylinderSegment(v, [-1.08, sy, 0.04], [1.08, sy, jackTopZ], 0.045, 0.045, 8, [0.88, 0.48, 0.12, 0.30]);
        appendCylinderSegment(v, [ 1.08, sy, 0.04], [-1.08, sy, jackTopZ], 0.045, 0.045, 8, [0.76, 0.40, 0.10, 0.32]);
        // Hydraulic cylinder barrel + telescoping chrome ram
        appendCylinderSegment(v, [-0.55, sy * 0.72, 0.04], [0.0, sy * 0.72, 0.14 + liftZ * 0.5], 0.058, 0.052, 10, jointDark);
        appendCylinderSegment(v, [0.0, sy * 0.72, 0.14 + liftZ * 0.5], [0.55, sy * 0.72, jackTopZ - 0.02], 0.032, 0.032, 10, chromeCol);
    }
    // Upper Lifting Carriage Frame + 4 Rubberized Chassis Jack Pads contacting rocker pinch-welds!
    appendBox(v, 0.0,  0.54, jackTopZ, 1.24, 0.10, 0.032, darkMetal);
    appendBox(v, 0.0, -0.54, jackTopZ, 1.24, 0.10, 0.032, darkMetal);
    appendBox(v, 0.0,  0.00, jackTopZ, 0.12, 0.60, 0.025, darkMetal);
    appendBox(v, 1.26, 0.00, jackTopZ, 0.02, 0.42, 0.020, liftLed);
    for (const [jx, jy] of [[1.12, 0.78], [1.12, -0.78], [-1.12, 0.78], [-1.12, -0.78]])
    {
        appendCylinderSegment(v, [jx, jy * 0.68, jackTopZ], [jx, jy, jackTopZ + 0.03], 0.045, 0.045, 8, darkMetal);
        appendBox(v, jx, jy, jackTopZ + 0.045, 0.11, 0.08, 0.022, [0.08, 0.085, 0.095, 0.85]); // Rubber chassis pad
    }

    // R7 Live Movable Engine Parts (Worn Part -> Used Bin; Gleaming New 800V Inverter -> Engine Bay)
    const op = kinematics.r7OldPartPos;
    appendBox(v, op[0], op[1], op[2], 0.16, 0.15, 0.055, [0.26, 0.22, 0.20, 0.75]);
    appendBox(v, op[0], op[1], op[2] + 0.06, 0.12, 0.11, 0.015, [0.88, 0.36, 0.18, 0.50]);

    const np = kinematics.r7NewPartPos;
    appendBox(v, np[0], np[1], np[2], 0.16, 0.15, 0.055, [0.78, 0.84, 0.90, 0.16]);
    appendBox(v, np[0], np[1], np[2] + 0.06, 0.12, 0.11, 0.015, [0.18, 0.92, 0.96, -1.0]);

    for (const r of kinematics.robots)
    {
        const j0 = r.joints[0], j1 = r.joints[1], j2 = r.joints[2], j3 = r.joints[3];
        const accentGlow = [r.accent[0], r.accent[1], r.accent[2], -1.0];

        if (r.type === "gantry")
        {
            // R5: Heavy I-Beam Cross-Bridge + Dual End-Trucks + 3-Stage Telescoping Square Mast + Rotating 2-Axis Paint Wrist
            appendBox(v, j0[0], 0.0, 3.16, 0.12, 3.22, 0.09, [0.22, 0.25, 0.30, 0.30]);
            appendBox(v, j0[0],  3.18, 3.18, 0.26, 0.12, 0.14, jointDark);
            appendBox(v, j0[0], -3.18, 3.18, 0.26, 0.12, 0.14, jointDark);

            // Motorized Y-Carriage
            appendBox(v, j1[0], j1[1], 3.10, 0.26, 0.26, 0.14, [0.82, 0.24, 0.34, 0.28]);
            // Stage 1 upper telescoping sleeve + Stage 2 chrome lower mast
            const mastMid = [j1[0], j1[1], (j1[2] + j2[2]) * 0.5];
            appendBox(v, j1[0], j1[1], (j1[2] + mastMid[2]) * 0.5, 0.10, 0.10, Math.abs(j1[2] - mastMid[2]) * 0.5 + 0.04, jointDark);
            appendCylinderSegment(v, mastMid, j2, 0.068, 0.056, 12, chromeCol);

            // 2-Axis Rotary Gimbal + HVLP Spray-Paint Atomizer + Paint Cup + Spray Fan Cone
            const td = r.toolDir;
            const nozzleTip = [j2[0] + td[0] * 0.24, j2[1] + td[1] * 0.24, j2[2] + td[2] * 0.24];
            appendCylinderSegment(v, [j2[0] - 0.07, j2[1], j2[2]], [j2[0] + 0.07, j2[1], j2[2]], 0.08, 0.08, 12, jointDark);
            appendCylinderSegment(v, j2, [j2[0] + td[0] * 0.14, j2[1] + td[1] * 0.14, j2[2] + td[2] * 0.14], 0.045, 0.036, 10, darkMetal);
            appendCylinderSegment(v, [j2[0] + td[0] * 0.14, j2[1] + td[1] * 0.14, j2[2] + td[2] * 0.14], nozzleTip, 0.030, 0.014, 10, copperCol);
            appendCylinderSegment(v, [j2[0] - 0.08, j2[1], j2[2] + 0.06], [j2[0] - 0.08, j2[1], j2[2] + 0.22], 0.055, 0.065, 10, [r.accent[0], r.accent[1], r.accent[2], 0.22]);

            if (r.toolPower > 0.4)
            {
                // Glowing spray-paint fan cone projecting toward car surface
                const fanEnd = [nozzleTip[0] + td[0] * 0.26, nozzleTip[1] + td[1] * 0.26, nozzleTip[2] + td[2] * 0.26];
                appendCylinderSegment(v, nozzleTip, fanEnd, 0.02, 0.11, 10, accentGlow);
            }
            continue;
        }

        if (r.type === "craneHumanoid")
        {
            // R7: Industrial Overhead Crane Boom + Luffing Hydraulic Piston + Suspended 2-Arm Humanoid Engine Inspector
            const craneCol = [0.88, 0.58, 0.12, 0.28];
            appendCylinderSegment(v, [4.25, 0, 2.25], [4.25, 0, 2.40], 0.22, 0.20, 14, jointDark);
            appendBox(v, (j0[0] + j1[0]) * 0.5, (j0[1] + j1[1]) * 0.5, (j0[2] + j1[2]) * 0.5, 0.42, 0.11, 0.11, craneCol, [j1[0] - j0[0], j1[1] - j0[1], j1[2] - j0[2]], [0, 1, 0], [0, 0, 1]);
            appendCylinderSegment(v, j0, j1, 0.11, 0.095, 12, craneCol);
            appendCylinderSegment(v, [4.25, 0, 1.85], [(j0[0] + j1[0]) * 0.5, (j0[1] + j1[1]) * 0.5, (j0[2] + j1[2]) * 0.5], 0.045, 0.028, 10, chromeCol); // Boom hydraulic ram
            appendCylinderSegment(v, j1, j2, 0.095, 0.078, 12, craneCol);
            appendCylinderSegment(v, j2, j3, 0.042, 0.032, 10, chromeCol); // Telescoping vertical suspension rod

            const h = r.humanoid;
            const tp = h.torsoPos;
            // Articulated Humanoid Torso + Shoulder Bar + Back Pack
            appendBox(v, tp[0], tp[1], tp[2] - 0.04, 0.13, 0.20, 0.22, [0.76, 0.80, 0.86, 0.24]);
            appendBox(v, tp[0] + 0.13, tp[1], tp[2] - 0.02, 0.06, 0.14, 0.16, jointDark); // Power/CPU backpack
            appendBox(v, tp[0] - 0.135, tp[1], tp[2] - 0.02, 0.015, 0.12, 0.06, [0.16, 0.90, 0.98, -1.0]); // Chest diagnostic display

            // Humanoid Camera Head + Dual Stereoscopic Lenses + Active LiDAR Scan Fan into Engine Bay
            const headPos = [tp[0] - 0.04, tp[1], tp[2] + 0.25];
            appendCylinderSegment(v, [tp[0] - 0.02, tp[1], tp[2] + 0.15], headPos, 0.045, 0.045, 10, darkMetal);
            appendBox(v, headPos[0], headPos[1], headPos[2], 0.095, 0.115, 0.085, jointDark);
            appendCylinderSegment(v, [headPos[0] - 0.08, headPos[1] + 0.05, headPos[2]], [headPos[0] - 0.14, headPos[1] + 0.05, headPos[2] - 0.04], 0.028, 0.028, 10, accentGlow);
            appendCylinderSegment(v, [headPos[0] - 0.08, headPos[1] - 0.05, headPos[2]], [headPos[0] - 0.14, headPos[1] - 0.05, headPos[2] - 0.04], 0.028, 0.028, 10, accentGlow);

            if (r.toolPower > 0.2)
            {
                // Visible scanning laser beam from camera head into active engine bay checkpoint!
                const st = h.scanTarget;
                appendCylinderSegment(v, [headPos[0] - 0.12, headPos[1], headPos[2] - 0.03], st, 0.014, 0.085, 8, [0.18, 0.95, 0.88, -1.0]);
            }

            // 2 Articulated Humanoid Arms with Shoulder Joints, Elbows & Phase-Specific Tools (Battery Probes / Part Grippers / Clean Wand)
            const phase = h.phaseKind || "battery";
            const armPairs = [
                { arm: h.leftArm,  isLeft: true },
                { arm: h.rightArm, isLeft: false },
            ];
            for (const { arm, isLeft } of armPairs)
            {
                appendCylinderSegment(v, [arm[0][0], arm[0][1] - 0.04, arm[0][2]], [arm[0][0], arm[0][1] + 0.04, arm[0][2]], 0.068, 0.068, 10, jointDark);
                appendCylinderSegment(v, arm[0], arm[1], 0.054, 0.044, 10, [0.76, 0.80, 0.86, 0.24]);
                appendCylinderSegment(v, [arm[1][0], arm[1][1] - 0.03, arm[1][2]], [arm[1][0], arm[1][1] + 0.03, arm[1][2]], 0.055, 0.055, 10, jointDark);
                appendCylinderSegment(v, arm[1], arm[2], 0.042, 0.032, 10, darkMetal);

                if (phase === "battery")
                {
                    // Red (+) & Black/Green (-) Multimeter Test Probes reaching directly onto 800V Battery Terminal Posts!
                    const probeCol = isLeft ? [0.96, 0.22, 0.18, -1.0] : [0.22, 0.94, 0.62, -1.0];
                    const tip = [2.24, isLeft ? 0.22 : -0.22, 1.07];
                    appendCylinderSegment(v, arm[2], [tip[0] + 0.05, tip[1], tip[2] + 0.08], 0.026, 0.020, 8, probeCol);
                    appendCylinderSegment(v, [tip[0] + 0.05, tip[1], tip[2] + 0.08], tip, 0.012, 0.006, 8, chromeCol);
                }
                else if (phase === "parts")
                {
                    // Twin Part-Gripper Claws clamping onto the engine inverter module
                    const clawTip = [arm[2][0] - 0.06, arm[2][1] + (isLeft ? -0.08 : 0.08), arm[2][2] - 0.14];
                    appendCylinderSegment(v, arm[2], clawTip, 0.028, 0.016, 8, [0.95, 0.65, 0.16, 0.26]);
                }
                else
                {
                    // High-Pressure Air / Vapor Cleaning Wand + Scrubber Brush
                    const wandTip = [arm[2][0] - 0.20, arm[2][1], arm[2][2] - 0.18];
                    const wandCol = isLeft ? [0.22, 0.88, 0.98, -1.0] : [0.85, 0.90, 0.96, 0.22];
                    appendCylinderSegment(v, arm[2], wandTip, 0.024, 0.014, 8, wandCol);
                }
            }
            continue;
        }

        // R1, R2, R3, R4, R6: Detailed 6-Axis Industrial Casting + Turret + Hydraulic Cylinders + Dress-Pack Hose
        appendIndustrialArmAssembly(v, r);

        const td = r.toolDir;
        const tTip = [j2[0] + td[0] * 0.28, j2[1] + td[1] * 0.28, j2[2] + td[2] * 0.28];

        if (r.id === "r1" || r.id === "r2")
        {
            // Pneumatic Impact Nut-Runner Drill + Spinning Hex Chuck + Gripper Claws
            const drillMid = [j2[0] + td[0] * 0.18, j2[1] + td[1] * 0.18, j2[2] + td[2] * 0.18];
            appendCylinderSegment(v, [j2[0] + td[0] * 0.05, j2[1] + td[1] * 0.05, j2[2] + td[2] * 0.05], drillMid, 0.082, 0.065, 14, [0.92, 0.56, 0.10, 0.28]);
            appendCylinderSegment(v, drillMid, tTip, 0.036, 0.032, 6, chromeCol);
            if (r.toolPower > 0.2)
            {
                appendCylinderSegment(v, [j2[0] + td[0] * 0.14, j2[1] + td[1] * 0.14, j2[2] + td[2] * 0.14], [j2[0] + td[0] * 0.16, j2[1] + td[1] * 0.16, j2[2] + td[2] * 0.16], 0.078, 0.078, 12, accentGlow);
            }
        }
        else if (r.id === "r3")
        {
            // TIG Arc Welding Torch Machine
            const neckMid = [j2[0] + td[0] * 0.16, j2[1] + td[1] * 0.16, j2[2] + td[2] * 0.16];
            appendCylinderSegment(v, [j2[0] + td[0] * 0.05, j2[1] + td[1] * 0.05, j2[2] + td[2] * 0.05], neckMid, 0.058, 0.042, 10, jointDark);
            appendCylinderSegment(v, neckMid, tTip, 0.028, 0.016, 10, copperCol);
            if (r.toolPower > 0.2)
            {
                appendCylinderSegment(v, tTip, [tTip[0] + td[0] * 0.05, tTip[1] + td[1] * 0.05, tTip[2] + td[2] * 0.05], 0.034, 0.010, 8, [0.55, 0.92, 1.0, -1.0]);
            }
        }
        else if (r.id === "r4")
        {
            const isFuel = kinematics.r4Mode === "fuel";
            const bodyEnd = [j2[0] + td[0] * 0.17, j2[1] + td[1] * 0.17, j2[2] + td[2] * 0.17];
            const housingCol = isFuel ? [0.85, 0.44, 0.10, 0.28] : [0.14, 0.28, 0.24, 0.28];
            const spoutCol   = isFuel ? copperCol : darkMetal;
            appendCylinderSegment(v, [j2[0] + td[0] * 0.05, j2[1] + td[1] * 0.05, j2[2] + td[2] * 0.05], bodyEnd, 0.072, 0.060, 12, housingCol);
            appendCylinderSegment(v, bodyEnd, tTip, isFuel ? 0.030 : 0.046, isFuel ? 0.022 : 0.040, 12, spoutCol);
            if (isFuel)
            {
                // Fuel pump trigger guard + hose arc
                appendBox(v, j2[0] + td[0] * 0.11, j2[1] + td[1] * 0.11, j2[2] + td[2] * 0.11 - 0.06, 0.06, 0.02, 0.04, jointDark);
            }
            if (r.toolPower > 0.1)
            {
                appendCylinderSegment(v, [j2[0] + td[0] * 0.13, j2[1] + td[1] * 0.13, j2[2] + td[2] * 0.13], [j2[0] + td[0] * 0.15, j2[1] + td[1] * 0.15, j2[2] + td[2] * 0.15], 0.072, 0.072, 12, accentGlow);
            }
        }
        else if (r.id === "r6")
        {
            // Rotary Orbital Polisher + High-Pressure Water Wash Jet
            const hub = [j2[0] + td[0] * 0.18, j2[1] + td[1] * 0.18, j2[2] + td[2] * 0.18];
            appendCylinderSegment(v, [j2[0] + td[0] * 0.05, j2[1] + td[1] * 0.05, j2[2] + td[2] * 0.05], hub, 0.068, 0.055, 12, [0.18, 0.42, 0.56, 0.26]);
            const discEnd = [hub[0] + td[0] * 0.045, hub[1] + td[1] * 0.045, hub[2] + td[2] * 0.045];
            appendCylinderSegment(v, hub, discEnd, 0.145, 0.145, 16, [0.92, 0.95, 0.98, 0.85]);
            appendCylinderSegment(v, [j2[0] + 0.08, j2[1], j2[2] + 0.05], [tTip[0] + 0.08, tTip[1], tTip[2] + 0.05], 0.018, 0.010, 8, accentGlow);
        }
    }

    return new Float32Array(v);
}
