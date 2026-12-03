/*============================================================================================================================================
                                                  ROBOTBAYGEOMETRY.JS
============================================================================================================================================*/
// FCT1 ControlVehicle loader + high-detail procedural geometry builders for the 5 industrial robots, drills, welder, refueler, painter & bay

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

export function buildVehicleBodyVerts(archive)
{
    const { faceCount, positions, faces, families, cornerNormals } = archive;
    const normals = cornerNormals ?? deriveCreasedNormals(archive);
    const out = new Float32Array(faceCount * 3 * 10);

    for (let f = 0; f < faceCount; f++)
    {
        const fam = families[f];
        // Tag paintable outer body panels with negative roughness marker (-2.0) so WGSL shader applies progressive R5 spray sweep
        let col = [0.16, 0.18, 0.22, -2.0];
        if (fam === 1) col = [0.06, 0.08, 0.12, 0.08];      // Smoked glass
        else if (fam === 2) col = [0.07, 0.075, 0.085, 0.55]; // Trim / diffuser
        else if (fam === 3) col = [0.95, 0.97, 1.00, -1.0];   // Headlamps (emissive)
        else if (fam === 4) col = [0.95, 0.20, 0.16, -1.0];   // Tail lamp bar (emissive)

        for (let c = 0; c < 3; c++)
        {
            const vIdx = faces[f * 3 + c];
            const dst = (f * 3 + c) * 10;
            out[dst]     = positions[vIdx * 3];
            out[dst + 1] = positions[vIdx * 3 + 1];
            out[dst + 2] = positions[vIdx * 3 + 2] - VehicleHeightRebase + VehicleGroundLift;
            out[dst + 3] = normals[f * 9 + c * 3];
            out[dst + 4] = normals[f * 9 + c * 3 + 1];
            out[dst + 5] = normals[f * 9 + c * 3 + 2];
            out[dst + 6] = col[0];
            out[dst + 7] = col[1];
            out[dst + 8] = col[2];
            out[dst + 9] = col[3];
        }
    }
    return out;
}

export function buildWheelVerts(rimArchive, tyreArchive, mount, mirror)
{
    const parts = [
        { archive: rimArchive, scale: RimToHubScale, color: [0.68, 0.72, 0.78, 0.18] },
        { archive: tyreArchive, scale: 1.0, color: [0.07, 0.075, 0.085, 0.82] },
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
                out[cursor++] = positions[vIdx * 3] * p.scale + mount[0];
                out[cursor++] = positions[vIdx * 3 + 1] * p.scale * signY + mount[1];
                out[cursor++] = positions[vIdx * 3 + 2] * p.scale + mount[2];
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

// Procedural geometry helpers (RH Z-up, 10 floats per vertex)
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
        // End caps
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

    // Main service bay slab & elevated car platform plate
    appendBox(v, 0.0, 0.0, -0.05, 6.2, 4.6, 0.05, floorDark);
    appendBox(v, 0.0, 0.0, 0.008, 2.58, 1.18, 0.008, floorBay);

    // Safety exclusion perimeter bars around ControlVehicle
    appendBox(v, 0.0,  1.28, 0.012, 2.65, 0.028, 0.006, safetyAmber);
    appendBox(v, 0.0, -1.28, 0.012, 2.65, 0.028, 0.006, safetyAmber);
    appendBox(v,  2.65, 0.0, 0.012, 0.028, 1.28, 0.006, safetyAmber);
    appendBox(v, -2.65, 0.0, 0.012, 0.028, 1.28, 0.006, safetyAmber);

    // 4 Heavy Pedestal Foundations for R1..R4
    const bases = [
        [ 1.73,  2.38],
        [-1.67, -2.38],
        [ 1.45, -2.38],
        [-1.52,  2.38],
    ];
    for (const [bx, by] of bases)
    {
        appendBox(v, bx, by, 0.04, 0.38, 0.38, 0.04, steelFrame);
        appendCylinderSegment(v, [bx, by, 0.08], [bx, by, 0.56], 0.24, 0.20, 14, steelFrame);
        appendCylinderSegment(v, [bx, by, 0.56], [bx, by, 0.72], 0.19, 0.16, 14, steelLight);
    }

    // Overhead Dual-Beam Gantry Structure for R5 Paint Robot (X = -2.85..+2.85, Y = +-2.80, Z = 2.75)
    for (const gx of [-2.85, 2.85])
    {
        for (const gy of [-2.85, 2.85])
        {
            appendBox(v, gx, gy, 1.40, 0.12, 0.12, 1.40, steelFrame);
            appendBox(v, gx, gy, 0.04, 0.24, 0.24, 0.04, steelLight);
        }
        appendBox(v, gx, 0.0, 2.84, 0.10, 2.88, 0.10, steelFrame);
    }
    // Longitudinal X gantry rails
    appendBox(v, 0.0,  2.85, 2.84, 2.90, 0.09, 0.10, steelLight);
    appendBox(v, 0.0, -2.85, 2.84, 2.90, 0.09, 0.10, steelLight);

    // Equipment Stations:
    // 1) Spare Tyre Racks near R1 & R2
    appendBox(v, 2.65, 2.38, 0.45, 0.26, 0.45, 0.45, steelFrame);
    appendCylinderSegment(v, [2.65, 2.15, 0.52], [2.65, 2.60, 0.52], 0.34, 0.34, 16, [0.08, 0.08, 0.09, 0.85]);
    appendBox(v, -2.55, -2.38, 0.45, 0.26, 0.45, 0.45, steelFrame);
    appendCylinderSegment(v, [-2.55, -2.15, 0.52], [-2.55, -2.60, 0.52], 0.34, 0.34, 16, [0.08, 0.08, 0.09, 0.85]);

    // 2) Arc Welding Power Supply & Argon Gas Bottle near R3
    appendBox(v, 2.38, -2.38, 0.44, 0.28, 0.24, 0.44, [0.14, 0.26, 0.42, 0.38]);
    appendCylinderSegment(v, [2.38, -2.74, 0.0], [2.38, -2.74, 1.18], 0.12, 0.12, 12, [0.18, 0.32, 0.24, 0.32]);
    appendBox(v, 2.38, -2.13, 0.72, 0.16, 0.01, 0.025, cyanLed);

    // 3) 800V Cryo-Cooled Refuel Cabinet near R4
    appendBox(v, -2.42, 2.38, 0.55, 0.28, 0.28, 0.55, [0.13, 0.16, 0.18, 0.32]);
    appendBox(v, -2.13, 2.38, 0.75, 0.01, 0.18, 0.04, emeraldLed);

    return new Float32Array(v);
}

// Builds dynamic per-frame vertex buffer for ALL 5 articulated robots & their specialized tool heads
export function buildDynamicRobotsVerts(kinematics)
{
    const v = [];
    const armCast   = [0.76, 0.79, 0.84, 0.30]; // Precision robotic white-silver aluminum
    const jointDark = [0.12, 0.13, 0.16, 0.35]; // Servo housing
    const darkMetal = [0.22, 0.24, 0.28, 0.22];
    const copperCol = [0.82, 0.46, 0.20, 0.18];

    for (const r of kinematics.robots)
    {
        const j0 = r.joints[0];
        const j1 = r.joints[1];
        const j2 = r.joints[2];
        const j3 = r.joints[3];
        const accentGlow = [r.accent[0], r.accent[1], r.accent[2], -1.0];

        if (r.type === "gantry")
        {
            // Moving overhead cross-bridge along X + carriage along Y + telescoping Z mast
            appendBox(v, j0[0], 0.0, 2.75, 0.10, 2.86, 0.08, [0.22, 0.25, 0.30, 0.30]);
            appendBox(v, j1[0], j1[1], 2.72, 0.22, 0.22, 0.12, jointDark);
            appendCylinderSegment(v, j1, j2, 0.095, 0.075, 12, armCast);
            appendCylinderSegment(v, j2, j3, 0.060, 0.042, 10, darkMetal);

            // R5 Equipment: HVLP Spray-Paint Atomizer Machine + Fluid Cup + Twin Fan Nozzles
            appendBox(v, j3[0], j3[1], j3[2] + 0.04, 0.08, 0.12, 0.06, darkMetal);
            appendCylinderSegment(v, [j3[0] - 0.09, j3[1], j3[2] + 0.08], [j3[0] - 0.09, j3[1], j3[2] + 0.22], 0.055, 0.065, 10, [r.accent[0], r.accent[1], r.accent[2], 0.22]);
            appendCylinderSegment(v, j3, [j3[0] + r.toolDir[0] * 0.14, j3[1] + r.toolDir[1] * 0.14, j3[2] + r.toolDir[2] * 0.14], 0.038, 0.018, 10, copperCol);
            if (r.toolPower > 0.1)
            {
                appendCylinderSegment(v, [j3[0], j3[1], j3[2] + 0.02], [j3[0], j3[1], j3[2] - 0.02], 0.05, 0.05, 10, accentGlow);
            }
            continue;
        }

        // Pedestal Arm Segments (Shoulder -> Elbow -> Wrist)
        appendCylinderSegment(v, j0, j1, 0.13, 0.10, 12, armCast);
        appendCylinderSegment(v, j1, j2, 0.10, 0.075, 12, armCast);
        appendCylinderSegment(v, j2, j3, 0.068, 0.052, 10, darkMetal);

        // Servo Collar Spheres/Cylinders at Elbow & Wrist
        appendCylinderSegment(v, [j1[0] - 0.09, j1[1], j1[2]], [j1[0] + 0.09, j1[1], j1[2]], 0.12, 0.12, 12, jointDark);
        appendCylinderSegment(v, [j2[0] - 0.06, j2[1], j2[2]], [j2[0] + 0.06, j2[1], j2[2]], 0.085, 0.085, 10, jointDark);

        const td = r.toolDir;
        const tTip = [j3[0] + td[0] * 0.24, j3[1] + td[1] * 0.24, j3[2] + td[2] * 0.24];

        if (r.id === "r1" || r.id === "r2")
        {
            // Pneumatic Impact Nut-Runner Drill Machine + Spinning Chuck
            appendCylinderSegment(v, j3, [j3[0] + td[0] * 0.16, j3[1] + td[1] * 0.16, j3[2] + td[2] * 0.16], 0.078, 0.062, 12, [0.92, 0.56, 0.10, 0.28]);
            // Spinning hexagonal impact socket chuck
            const chuckA = [j3[0] + td[0] * 0.16, j3[1] + td[1] * 0.16, j3[2] + td[2] * 0.16];
            appendCylinderSegment(v, chuckA, tTip, 0.036, 0.032, 6, [0.85, 0.88, 0.92, 0.16]);
            if (r.toolPower > 0.2)
            {
                appendCylinderSegment(v, [j3[0] + td[0] * 0.13, j3[1] + td[1] * 0.13, j3[2] + td[2] * 0.13], [j3[0] + td[0] * 0.15, j3[1] + td[1] * 0.15, j3[2] + td[2] * 0.15], 0.072, 0.072, 12, accentGlow);
            }
        }
        else if (r.id === "r3")
        {
            // TIG Arc Welding Torch Machine + Copper Goose-Neck + Glowing Plasma Tip
            appendCylinderSegment(v, j3, [j3[0] + td[0] * 0.14, j3[1] + td[1] * 0.14, j3[2] + td[2] * 0.14], 0.055, 0.042, 10, jointDark);
            appendCylinderSegment(v, [j3[0] + td[0] * 0.14, j3[1] + td[1] * 0.14, j3[2] + td[2] * 0.14], tTip, 0.028, 0.016, 10, copperCol);
            if (r.toolPower > 0.2)
            {
                appendCylinderSegment(v, tTip, [tTip[0] + td[0] * 0.045, tTip[1] + td[1] * 0.045, tTip[2] + td[2] * 0.045], 0.032, 0.012, 8, [0.55, 0.92, 1.0, -1.0]);
            }
        }
        else if (r.id === "r4")
        {
            // Liquid-Cooled 800V Refuel Coupling Nozzle Machine
            appendCylinderSegment(v, j3, [j3[0] + td[0] * 0.15, j3[1] + td[1] * 0.15, j3[2] + td[2] * 0.15], 0.068, 0.058, 12, [0.16, 0.22, 0.24, 0.28]);
            appendCylinderSegment(v, [j3[0] + td[0] * 0.15, j3[1] + td[1] * 0.15, j3[2] + td[2] * 0.15], tTip, 0.044, 0.038, 12, darkMetal);
            if (r.toolPower > 0.1)
            {
                appendCylinderSegment(v, [j3[0] + td[0] * 0.12, j3[1] + td[1] * 0.12, j3[2] + td[2] * 0.12], [j3[0] + td[0] * 0.14, j3[1] + td[1] * 0.14, j3[2] + td[2] * 0.14], 0.066, 0.066, 12, accentGlow);
            }
        }
    }

    return new Float32Array(v);
}
