/*============================================================================================================================================
                                                 HMIVEHICLEGEOMETRY.JS
============================================================================================================================================*/
// 🧩 Builds family-tagged GPU buffers for the HMI viewport from the ControlVehicle FCT1 (.face) streams:
//    body (per-vertex material family), both wheel sides, a unique-edge list for the x-ray view and a
//    decimated point list for the LiDAR view. Coordinates stay in the loader's RH Z-up metric space.

import {
    AxleMounts,
    VehicleGroundLift,
    VehicleHeightRebase,
    RimToHubScale,
    decodeFaceArchive,
    deriveCreasedNormals,
} from "../Runtime/VehicleGeometryLoader.js";

export const BodyFamily = Object.freeze({
    Paint:      6,
    Glass:      7,
    Aero:       8,
    Canopy:     9,
    Trim:      12,
    Headlamp:  13,
    Taillamp:  14,
});

export const WheelPart = Object.freeze({ Tyre: 0, Rim: 1, Hub: 2 });

const BodyFloatsPerVertex   = 7; // position xyz + normal xyz + family
const WheelFloatsPerVertex  = 7; // position xyz + normal xyz + part

function computeBounds(positions, strideFloats, floatsPerVertex)
{
    const minimum = [Infinity, Infinity, Infinity];
    const maximum = [-Infinity, -Infinity, -Infinity];
    for (let v = 0; v < strideFloats / floatsPerVertex; v++)
    {
        for (let axis = 0; axis < 3; axis++)
        {
            const p = positions[v * floatsPerVertex + axis];
            if (p < minimum[axis]) minimum[axis] = p;
            if (p > maximum[axis]) maximum[axis] = p;
        }
    }
    return { minimum, maximum, centre: [(minimum[0] + maximum[0]) * 0.5, (minimum[1] + maximum[1]) * 0.5, (minimum[2] + maximum[2]) * 0.5] };
}

function buildBody(archive)
{
    const normals = deriveCreasedNormals(archive);
    const floats  = new Float32Array(archive.faceCount * 3 * BodyFloatsPerVertex);
    const zShift  = VehicleGroundLift - VehicleHeightRebase;
    let w = 0;
    for (let f = 0; f < archive.faceCount; f++)
    {
        const family = archive.families[f];
        for (let c = 0; c < 3; c++)
        {
            const vi = archive.faces[f * 3 + c] * 3;
            const ni = f * 9 + c * 3;
            floats[w++] = archive.positions[vi];
            floats[w++] = archive.positions[vi + 1];
            floats[w++] = archive.positions[vi + 2] + zShift;
            floats[w++] = normals[ni];
            floats[w++] = normals[ni + 1];
            floats[w++] = normals[ni + 2];
            floats[w++] = family;
        }
    }

    // Unique-edge list keyed by vertex-index pair so the x-ray view shows one line per mesh edge.
    const seen       = new Set();
    const edgePairs  = [];
    const edgeFamily = [];
    for (let f = 0; f < archive.faceCount; f++)
    {
        const family = archive.families[f];
        for (let c = 0; c < 3; c++)
        {
            const a = archive.faces[f * 3 + c];
            const b = archive.faces[f * 3 + ((c + 1) % 3)];
            const key = a < b ? a * 4294967296 + b : b * 4294967296 + a;
            if (seen.has(key)) continue;
            seen.add(key);
            edgePairs.push(a, b);
            edgeFamily.push(family);
        }
    }

    // Per-endpoint position + family so the x-ray shader can tint paint edges teal and the rest dimmer.
    const edgeVertices  = new Float32Array(edgePairs.length * 3);
    const edgeFamilies  = new Float32Array(edgePairs.length);
    for (let e = 0; e < edgePairs.length; e++)
    {
        const vi = edgePairs[e] * 3;
        edgeVertices[e * 3]     = archive.positions[vi];
        edgeVertices[e * 3 + 1] = archive.positions[vi + 1];
        edgeVertices[e * 3 + 2] = archive.positions[vi + 2] + zShift;
        edgeFamilies[e] = edgeFamily[e >> 1];
    }

    const vertexCount = archive.faceCount * 3;
    return {
        vertices: floats,
        vertexCount,
        edgeVertices,
        edgeVertexCount: edgePairs.length,
        edgeFamilies,
        positions: archive.positions,
        faces: archive.faces,
        faceCount: archive.faceCount,
        families: archive.families,
        bounds: computeBounds(floats, floats.length, BodyFloatsPerVertex),
    };
}

function buildWheelSide(tyre, rim, mirror)
{
    const out   = [];
    const order = mirror ? [0, 2, 1] : [0, 1, 2];
    const sign  = mirror ? -1.0 : 1.0;
    const appendPart = (archive, scale, resolvePart) => {
        for (let f = 0; f < archive.faceCount; f++)
        {
            const part = resolvePart(archive.families[f]);
            for (const c of order)
            {
                const vi = archive.faces[f * 3 + c] * 3;
                const ni = f * 9 + c * 3;
                out.push(
                    archive.positions[vi] * scale,
                    archive.positions[vi + 1] * scale * sign,
                    archive.positions[vi + 2] * scale,
                    archive.cornerNormals[ni],
                    archive.cornerNormals[ni + 1] * sign,
                    archive.cornerNormals[ni + 2],
                    part,
                );
            }
        }
    };
    appendPart(tyre, 1.0, () => WheelPart.Tyre);
    appendPart(rim, RimToHubScale, (family) => (family === 10 ? WheelPart.Hub : WheelPart.Rim));
    const vertices = new Float32Array(out);
    return { vertices, vertexCount: vertices.length / WheelFloatsPerVertex, bounds: computeBounds(vertices, vertices.length, WheelFloatsPerVertex) };
}

function buildWheelEdges(archive, scale)
{
    const seen      = new Set();
    const vertices  = [];
    for (let f = 0; f < archive.faceCount; f++)
    {
        for (let c = 0; c < 3; c++)
        {
            const a = archive.faces[f * 3 + c];
            const b = archive.faces[f * 3 + ((c + 1) % 3)];
            const key = a < b ? a * 4294967296 + b : b * 4294967296 + a;
            if (seen.has(key)) continue;
            seen.add(key);
            vertices.push(archive.positions[a * 3] * scale, archive.positions[a * 3 + 1] * scale, archive.positions[a * 3 + 2] * scale);
            vertices.push(archive.positions[b * 3] * scale, archive.positions[b * 3 + 1] * scale, archive.positions[b * 3 + 2] * scale);
        }
    }
    return new Float32Array(vertices);
}

function buildLidarPoints(body, strideFaces)
{
    const points   = [];
    const zShift   = VehicleGroundLift - VehicleHeightRebase;
    for (let f = 0; f < body.faceCount; f += strideFaces)
    {
        const family = body.families[f];
        const a = body.faces[f * 3] * 3, b = body.faces[f * 3 + 1] * 3, c = body.faces[f * 3 + 2] * 3;
        // Face centroid plus a jittered sample per corner keeps the cloud dense on curved panels.
        points.push(
            (body.positions[a] + body.positions[b] + body.positions[c]) / 3,
            (body.positions[a + 1] + body.positions[b + 1] + body.positions[c + 1]) / 3,
            (body.positions[a + 2] + body.positions[b + 2] + body.positions[c + 2]) / 3 + zShift,
            family,
        );
    }
    return new Float32Array(points);
}

export async function loadVehicleGeometry(basePath = "../../")
{
    const [bodyBuffer, rimBuffer, tyreBuffer] = await Promise.all([
        fetch(`${basePath}Content/Geometry/Vehicles/ControlVehicleBody.face`).then((r) => { if (!r.ok) throw new Error(`Body stream ${r.status}`); return r.arrayBuffer(); }),
        fetch(`${basePath}Content/Geometry/Vehicles/ControlVehicleRim.face`).then((r) => { if (!r.ok) throw new Error(`Rim stream ${r.status}`); return r.arrayBuffer(); }),
        fetch(`${basePath}Content/Geometry/Vehicles/ControlVehicleTyre.face`).then((r) => { if (!r.ok) throw new Error(`Tyre stream ${r.status}`); return r.arrayBuffer(); }),
    ]);
    const body = decodeFaceArchive(bodyBuffer);
    const rim  = decodeFaceArchive(rimBuffer);
    const tyre = decodeFaceArchive(tyreBuffer);
    const bodyGeometry = buildBody(body);
    return {
        body: bodyGeometry,
        wheelLeft: buildWheelSide(tyre, rim, false),
        wheelRight: buildWheelSide(tyre, rim, true),
        wheelEdgeVertices: buildWheelEdges(tyre, 1.0),
        rimEdgeVertices: buildWheelEdges(rim, RimToHubScale),
        lidarPoints: buildLidarPoints(body, 1),
        axleMounts: AxleMounts,
        zShift: VehicleGroundLift - VehicleHeightRebase,
        faceCount: body.faceCount + (rim.faceCount + tyre.faceCount) * 4,
    };
}

let sharedGeometryPromise = null;

/** Decodes the ControlVehicle streams once per page; every viewport uploads its own GL buffers from the result. */
export function sharedVehicleGeometry(basePath = "../../")
{
    if (!sharedGeometryPromise) sharedGeometryPromise = loadVehicleGeometry(basePath);
    return sharedGeometryPromise;
}
