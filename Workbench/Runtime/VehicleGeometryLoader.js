/*============================================================================================================================================
                                                 VEHICLEGEOMETRYLOADER.JS
============================================================================================================================================*/
// 🧩 Decodes ControlVehicle FCT1 (.face) streams + builds 3D cockpit binnacle, steering wheel & track gantries in RH Z-up coordinates

const VehicleHeightRebase  = 0.11285;
const VehicleGroundLift    = 0.53;
const RimToHubScale        = 0.34460 / 0.344818;
const BodyCreaseCosine     = Math.cos(38.0 * Math.PI / 180.0);
const CornerNormalsPresent = 1;

export const AxleMounts = [
    { label: "FL", mount: [ 1.7274,  1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: false, front: true },
    { label: "FR", mount: [ 1.7274, -1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: true,  front: true },
    { label: "RL", mount: [-1.6686,  1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: false, front: false },
    { label: "RR", mount: [-1.6686, -1.0475, 0.0914 - VehicleHeightRebase + VehicleGroundLift], mirror: true,  front: false },
];

function decodeFaceArchive(bytes)
{
    const view  = new DataView(bytes);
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
    if (flags & CornerNormalsPresent)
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

function pushTriangle(arr, p0, p1, p2, n0, n1, n2, colRough)
{
    for (const [p, n] of [[p0, n0], [p1, n1], [p2, n2]])
    {
        arr.push(p[0], p[1], p[2], n[0], n[1], n[2], colRough[0], colRough[1], colRough[2], colRough[3]);
    }
}

function appendBox(arr, cx, cy, cz, hx, hy, hz, colRough, rightAxis = [1, 0, 0], fwdAxis = [0, 1, 0], upAxis = [0, 0, 1])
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
        pushTriangle(arr, a, b, c, f.n, f.n, f.n, colRough);
        pushTriangle(arr, a, c, d, f.n, f.n, f.n, colRough);
    }
}

function buildCockpitInteriorVerts()
{
    const verts = [];
    const alcantara = [0.065, 0.070, 0.082, 0.72];
    const carbon    = [0.095, 0.105, 0.122, 0.28];
    const trim      = [0.18, 0.21, 0.25, 0.22];
    const accentLed = [0.18, 0.78, 0.56, -1.0];

    // Main Dashboard Deck across cabin (X = 0.62..1.18, Y = -0.76..0.76, Z = 0.96..1.08)
    appendBox(verts, 0.88, 0.0, 1.01, 0.28, 0.76, 0.055, alcantara, [1, 0, 0], [0, 1, 0], [0, 0, 1]);
    // Instrument Cluster Binnacle Hood behind steering wheel (Y = 0.34)
    appendBox(verts, 0.74, 0.34, 1.245, 0.09, 0.205, 0.014, alcantara, [1, 0, 0], [0, 1, 0], [0, 0, 1]);
    appendBox(verts, 0.74, 0.54, 1.155, 0.08, 0.014, 0.085, carbon);
    appendBox(verts, 0.74, 0.14, 1.155, 0.08, 0.014, 0.085, carbon);
    // Cluster Backing Bezel (just behind X = 0.72)
    appendBox(verts, 0.735, 0.34, 1.155, 0.010, 0.190, 0.076, trim, [0, -1, 0], [1, 0, 0], [0.20791, 0, 0.97815]);

    // Center Console Tunnel & Angled HMI Housing (around Center = 0.65, -0.07, 1.115)
    appendBox(verts, 0.35, 0.0, 0.78, 0.52, 0.16, 0.16, carbon);
    appendBox(verts, 0.665, -0.07, 1.115, 0.195, 0.012, 0.114, trim, [-0.34202, -0.93969, 0], [0.9304, -0.3386, -0.14], [0.13156, -0.04788, 0.99015]);

    // Right-Dash Panoramic Widget Display Housing & Forged-Carbon Riser Pedestal (around Center = 0.665, -0.465, 1.172)
    appendBox(verts, 0.692, -0.472, 1.084, 0.085, 0.026, 0.028, carbon, [-0.42262, -0.90631, 0], [0.90631, -0.42262, 0], [0, 0, 1]);
    appendBox(verts, 0.679, -0.471, 1.170, 0.184, 0.012, 0.106, trim, [-0.42262, -0.90631, 0], [0.8974, -0.4185, -0.14], [0.12689, -0.05917, 0.99015]);
    appendBox(verts, 0.686, -0.474, 1.280, 0.188, 0.024, 0.008, alcantara, [-0.42262, -0.90631, 0], [0.8974, -0.4185, -0.14], [0.12689, -0.05917, 0.99015]);

    // Ambient Emerald Cockpit Accent Strip along dash
    appendBox(verts, 0.64, -0.46, 1.068, 0.006, 0.22, 0.004, accentLed);

    // Left & Right A-Pillars framing the windshield
    const pillarUpL = [-0.52, -0.14, 0.84];
    const pLen = Math.hypot(...pillarUpL);
    const puL = pillarUpL.map(v => v / pLen);
    appendBox(verts, 0.76,  0.69, 1.33, 0.032, 0.028, 0.34, alcantara, [1, 0, 0], [0, 1, 0], puL);
    const puR = [-0.52 / pLen, 0.14 / pLen, 0.84 / pLen];
    appendBox(verts, 0.76, -0.69, 1.33, 0.032, 0.028, 0.34, alcantara, [1, 0, 0], [0, 1, 0], puR);

    // Steering Column Barrel
    appendBox(verts, 0.54, 0.34, 1.04, 0.13, 0.042, 0.042, carbon);

    return new Float32Array(verts);
}

function buildSteeringWheelVerts()
{
    // Built in local wheel space around origin: X = column axis (+X away from driver), Y = left, Z = up
    const verts = [];
    const gripCol   = [0.08, 0.09, 0.11, 0.55];
    const alloyCol  = [0.34, 0.38, 0.44, 0.22];
    const stripeCol = [0.24, 0.86, 0.56, -1.0];

    const segs = 36;
    const R    = 0.148;
    const tube = 0.0155;

    const ringPt = (ang) => {
        const y = Math.cos(ang) * R;
        let z   = Math.sin(ang) * R;
        if (z < -0.108) z = -0.108; // Flat-bottom GT rim!
        return [0.0, y, z];
    };

    for (let i = 0; i < segs; i++)
    {
        const a0 = (i / segs) * Math.PI * 2.0;
        const a1 = ((i + 1) / segs) * Math.PI * 2.0;
        const p0 = ringPt(a0);
        const p1 = ringPt(a1);
        const mid = [0.0, 0.5 * (p0[1] + p1[1]), 0.5 * (p0[2] + p1[2])];
        const dx = p1[1] - p0[1], dz = p1[2] - p0[2];
        const segLen = Math.hypot(dx, dz) * 0.56;
        const tang = [0, dx / Math.max(1e-5, Math.hypot(dx, dz)), dz / Math.max(1e-5, Math.hypot(dx, dz))];
        const rad  = [0, -tang[2], tang[1]];
        const isTopStripe = Math.abs(a0 - Math.PI * 0.5) < 0.11;
        appendBox(verts, mid[0], mid[1], mid[2], segLen, tube, tube, isTopStripe ? stripeCol : gripCol, tang, [1, 0, 0], rad);
    }

    // Center Hub + 3 Alloy Spokes
    appendBox(verts, 0.008, 0.0, -0.008, 0.018, 0.046, 0.044, alloyCol);
    appendBox(verts, 0.008,  0.082, -0.012, 0.008, 0.048, 0.013, alloyCol);
    appendBox(verts, 0.008, -0.082, -0.012, 0.008, 0.048, 0.013, alloyCol);
    appendBox(verts, 0.008,  0.0,   -0.066, 0.008, 0.015, 0.036, alloyCol);

    return new Float32Array(verts);
}

function buildTrackSceneryVerts()
{
    const verts = [];
    // Endless ground quad centered dynamically around vehicle X
    const S = 420.0;
    const n = [0, 0, 1];
    const c = [0.06, 0.07, 0.08, 0.85];
    pushTriangle(verts, [-S, -S, 0], [S, -S, 0], [S, S, 0], n, n, n, c);
    pushTriangle(verts, [-S, -S, 0], [S,  S, 0], [-S, S, 0], n, n, n, c);

    // Repeating overhead telemetry gantries & distance brake markers every 40m along X = -200..+360
    const gantryVerts = [];
    const steel = [0.16, 0.19, 0.24, 0.38];
    const lamp  = [0.26, 0.90, 0.72, -1.0];
    const brakeBoard = [0.92, 0.28, 0.24, -1.0];

    for (let x = -160.0; x <= 320.0; x += 40.0)
    {
        appendBox(gantryVerts, x,  8.6, 2.8, 0.18, 0.18, 2.8, steel);
        appendBox(gantryVerts, x, -8.6, 2.8, 0.18, 0.18, 2.8, steel);
        appendBox(gantryVerts, x,  0.0, 5.5, 0.16, 8.8,  0.16, steel);
        appendBox(gantryVerts, x,  0.0, 5.30, 0.08, 3.6, 0.05, lamp);
        appendBox(gantryVerts, x + 20.0,  8.3, 0.85, 0.06, 0.35, 0.55, brakeBoard);
        appendBox(gantryVerts, x + 20.0, -8.3, 0.85, 0.06, 0.35, 0.55, brakeBoard);
    }

    return {
        floorVerts:  new Float32Array(verts),
        gantryVerts: new Float32Array(gantryVerts),
    };
}

function buildFuelStationVerts()
{
    // Roadside Futuristic Fuel Oasis Canopy + Glowing Emerald Fascia + Dual Pump Islands (local origin on ground)
    const v = [];
    const darkMetal = [0.10, 0.12, 0.15, 0.30];
    const apron     = [0.08, 0.09, 0.11, 0.65];
    const emerald   = [0.22, 0.94, 0.66, -1.0];
    const warmPump  = [0.98, 0.78, 0.24, -1.0];

    // Pit-bay concrete apron
    appendBox(v, 0.0, 0.0, 0.02, 11.0, 4.2, 0.02, apron);
    // Overhead illuminated canopy roof (Z = 3.9m) + glowing fascia strips
    appendBox(v, 0.0, 0.0, 3.90, 8.5, 3.6, 0.22, darkMetal);
    appendBox(v, 0.0, 3.62, 3.90, 8.55, 0.05, 0.12, emerald);
    appendBox(v, -8.52, 0.0, 3.90, 0.05, 3.62, 0.12, emerald);
    appendBox(v,  8.52, 0.0, 3.90, 0.05, 3.62, 0.12, emerald);

    // 4 Support Columns + 2 Glowing Fuel Dispensers
    for (const sx of [-5.2, 5.2])
    {
        appendBox(v, sx,  1.6, 1.95, 0.22, 0.22, 1.95, darkMetal);
        appendBox(v, sx, -1.6, 1.95, 0.22, 0.22, 1.95, darkMetal);
        appendBox(v, sx,  0.0, 0.95, 0.45, 0.28, 0.95, darkMetal);
        appendBox(v, sx,  0.30, 1.25, 0.32, 0.03, 0.32, warmPump);
    }
    return new Float32Array(v);
}

function buildCrossingStagVerts()
{
    // Sculpted 3D Crossing Stag/Deer (+Y forward along its crossing direction, Z up)
    const v = [];
    const coat   = [0.68, 0.48, 0.26, 0.45];
    const antler = [0.94, 0.86, 0.64, -1.0];

    // Torso
    appendBox(v, 0.0, 0.0, 0.92, 0.24, 0.68, 0.24, coat);
    // Neck & Head (+Y direction)
    appendBox(v, 0.0, 0.62, 1.26, 0.13, 0.16, 0.30, coat, [1, 0, 0], [0, 0.92, -0.39], [0, 0.39, 0.92]);
    appendBox(v, 0.0, 0.82, 1.52, 0.12, 0.24, 0.12, coat);
    // Crown Antlers
    appendBox(v, -0.18, 0.72, 1.78, 0.03, 0.04, 0.24, antler, [0.94, 0, -0.34], [0, 1, 0], [0.34, 0, 0.94]);
    appendBox(v,  0.18, 0.72, 1.78, 0.03, 0.04, 0.24, antler, [0.94, 0,  0.34], [0, 1, 0], [-0.34, 0, 0.94]);
    appendBox(v, -0.26, 0.80, 1.88, 0.025, 0.14, 0.025, antler);
    appendBox(v,  0.26, 0.80, 1.88, 0.025, 0.14, 0.025, antler);
    // 4 Slender Legs
    for (const lx of [-0.15, 0.15])
    {
        for (const ly of [-0.46, 0.46])
        {
            appendBox(v, lx, ly, 0.44, 0.045, 0.055, 0.44, coat);
        }
    }
    return new Float32Array(v);
}

function resolveBodyMaterial(family)
{
    switch (family)
    {
        case 6:  return [0.12, 0.30, 0.26, 0.16]; // Metallic Emerald-Slate BodyCoat
        case 7:  return [0.06, 0.10, 0.14, 0.08]; // VehicleGlass
        case 8:  return [0.07, 0.08, 0.10, 0.55]; // Matte Aero Splitter/Diffuser
        case 9:  return [0.05, 0.07, 0.10, 0.10]; // CanopyGloss
        case 12: return [0.22, 0.25, 0.30, 0.25]; // Satin Trim
        case 13: return [0.92, 0.97, 1.00, -1.0]; // Headlight LED
        case 14: return [0.98, 0.16, 0.18, -1.0]; // Taillight LED
        default: return [0.14, 0.16, 0.19, 0.35];
    }
}

export async function loadControlVehicleGeometry()
{
    const [bodyBuf, rimBuf, tyreBuf] = await Promise.all([
        fetch("Content/Geometry/Vehicles/ControlVehicleBody.face").then(r => r.arrayBuffer()),
        fetch("Content/Geometry/Vehicles/ControlVehicleRim.face").then(r => r.arrayBuffer()),
        fetch("Content/Geometry/Vehicles/ControlVehicleTyre.face").then(r => r.arrayBuffer()),
    ]);

    const body = decodeFaceArchive(bodyBuf);
    const rim  = decodeFaceArchive(rimBuf);
    const tyre = decodeFaceArchive(tyreBuf);
    const bodyNormals = deriveCreasedNormals(body);

    const bodyOpaqueVerts = [];
    const bodyCanopyVerts = [];

    for (let f = 0; f < body.faceCount; f++)
    {
        const fam = body.families[f];
        const col = resolveBodyMaterial(fam);
        const dst = (fam === 7 || fam === 9) ? bodyCanopyVerts : bodyOpaqueVerts;
        for (let c = 0; c < 3; c++)
        {
            const vi = body.faces[f * 3 + c] * 3;
            const ni = f * 9 + c * 3;
            dst.push(
                body.positions[vi],
                body.positions[vi + 1],
                body.positions[vi + 2] - VehicleHeightRebase + VehicleGroundLift,
                bodyNormals[ni],
                bodyNormals[ni + 1],
                bodyNormals[ni + 2],
                col[0], col[1], col[2], col[3]
            );
        }
    }

    const buildWheelSideVerts = (mirror) => {
        const out = [];
        const order = mirror ? [0, 2, 1] : [0, 1, 2];
        const sign  = mirror ? -1.0 : 1.0;

        const appendPart = (arch, scale, colFn) => {
            for (let f = 0; f < arch.faceCount; f++)
            {
                const col = colFn(arch.families[f]);
                for (const c of order)
                {
                    const vi = arch.faces[f * 3 + c] * 3;
                    const ni = f * 9 + c * 3;
                    out.push(
                        arch.positions[vi] * scale,
                        arch.positions[vi + 1] * scale * sign,
                        arch.positions[vi + 2] * scale,
                        arch.cornerNormals[ni],
                        arch.cornerNormals[ni + 1] * sign,
                        arch.cornerNormals[ni + 2],
                        col[0], col[1], col[2], col[3]
                    );
                }
            }
        };

        appendPart(tyre, 1.0, () => [0.065, 0.070, 0.078, 0.78]);
        appendPart(rim, RimToHubScale, fam => fam === 10 ? [0.24, 0.84, 0.55, 0.22] : [0.52, 0.56, 0.62, 0.18]);
        return new Float32Array(out);
    };

    const track = buildTrackSceneryVerts();

    return {
        bodyOpaque:    new Float32Array(bodyOpaqueVerts),
        bodyCanopy:    new Float32Array(bodyCanopyVerts),
        wheelLeft:     buildWheelSideVerts(false),
        wheelRight:    buildWheelSideVerts(true),
        cockpitMesh:   buildCockpitInteriorVerts(),
        steeringWheel: buildSteeringWheelVerts(),
        trackFloor:    track.floorVerts,
        trackGantries: track.gantryVerts,
        fuelStation:   buildFuelStationVerts(),
        crossingStag:  buildCrossingStagVerts(),
        triangleTotal: body.faceCount + (rim.faceCount + tyre.faceCount) * 4,
    };
}
