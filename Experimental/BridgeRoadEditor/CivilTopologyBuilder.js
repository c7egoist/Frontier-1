/*============================================================================================================================================
                                                CIVILTOPOLOGYBUILDER.JS
============================================================================================================================================*/
// Watertight All-Quad Civil Road, Merged T/X/Y Junction, 6-Type Bridge Superstructure, 6-Type Support Pier, & Terrain Builder.

import {
    clampScalar,
    lerpScalar,
    vec3Add,
    vec3Sub,
    vec3Scale,
    vec3Dot,
    vec3Cross,
    vec3Len,
    vec3Normalize,
    sampleSplineAlignment,
    interpolateSampleAtS,
    intersectSegments2D,
    pointToSegmentDist2D,
} from "./SplineAlignmentMath.js";

// Material IDs consumed by BridgeRoadGpuRenderer.js
export const MatAsphalt        = 0;
export const MatCurbConcrete   = 1;
export const MatSidewalk       = 2;
export const MatBridgeConcrete = 3;
export const MatStructuralSteel = 4;
export const MatCableSteel     = 5;
export const MatMedianBarrier  = 6;
export const MatTerrainGrass   = 7;
export const MatTerrainRock    = 8;
export const MatRiverWater     = 9;
export const MatJunctionAsphalt = 10;
export const MatLampEmissive   = 11;
export const MatExpansionJoint = 12;

export const BridgeTypeLabels = [
    { id: "none",         label: "Ground Road / Embankment" },
    { id: "box-girder",   label: "Box-Girder Viaduct" },
    { id: "cable-stayed", label: "Cable-Stayed (Pylon + Stays)" },
    { id: "suspension",   label: "Suspension (Catenary + Hangers)" },
    { id: "arch",         label: "Arch / Tied-Arch" },
    { id: "truss",        label: "Structural Truss (Warren / Pratt)" },
    { id: "cantilever",   label: "Cantilever Segmental Haunch" },
];

export const PierTypeLabels = [
    { id: "hammerhead",    label: "Hammerhead T-Pier" },
    { id: "portal",        label: "Portal Frame Bent" },
    { id: "v-strut",       label: "Sculptural V-Strut Pier" },
    { id: "twin-cylinder", label: "Twin Cylinder Columns" },
    { id: "tapered-hex",   label: "Tapered Hexagonal Pier" },
    { id: "abutment-wall", label: "Abutment Retaining Wall" },
];

export const CenterMarkingLabels = [
    { id: "double-yellow",     label: "Double Solid Yellow" },
    { id: "dashed-yellow",     label: "Dashed Yellow" },
    { id: "dashed-white",      label: "Dashed White (One-Way)" },
    { id: "passing-left",      label: "Passing Left (Solid + Dashed)" },
    { id: "passing-right",     label: "Passing Right (Dashed + Solid)" },
    { id: "solid-yellow",      label: "Single Solid Yellow" },
    { id: "two-way-left-turn", label: "Two-Way Left-Turn Lane (TWLTL)" },
    { id: "diagonal-hatch",    label: "Yellow Diagonal Hatched Median" },
    { id: "none",              label: "No Centerline" },
];

export const EdgeMarkingLabels = [
    { id: "solid-white",   label: "Solid White Edge" },
    { id: "rumble-white",  label: "Solid White + Milled Rumble Strip" },
    { id: "yellow-left",   label: "Yellow Left / White Right" },
    { id: "double-white",  label: "Double Solid White (Express)" },
    { id: "parking-ticks", label: "Dashed Edge + Parking Bays" },
    { id: "none",          label: "None" },
];

export const CrosswalkLabels = [
    { id: "zebra",      label: "Zebra Stripes + Stop Bar" },
    { id: "ladder",     label: "Continental Ladder + Stop Bar" },
    { id: "stopbar",    label: "Stop Bar Only" },
    { id: "yield",      label: "Yield Shark-Teeth" },
    { id: "ped-zigzag", label: "Zebra + Ped Zig-Zag Warning" },
    { id: "none",       label: "None" },
];

export const SpecialLaneLabels = [
    { id: "none",         label: "Standard Asphalt" },
    { id: "bike-green",   label: "Protected Bike Lane (Green + Symbols)" },
    { id: "bus-red",      label: "Transit Bus Lane (Red + Stencils)" },
    { id: "chevron",      label: "Gore / Shoulder Diagonal Chevrons" },
    { id: "hov-diamond",  label: "HOV Express Lane (White Diamonds)" },
    { id: "optical-bars", label: "Optical Speed Warning Bars" },
];

export const ArrowModeLabels = [
    { id: "two-way-lanes",  label: "Two-Way Directional Lane Arrows" },
    { id: "straight",       label: "Straight Ahead Arrows" },
    { id: "left",           label: "Left Turn Arrows" },
    { id: "right",          label: "Right Turn Arrows" },
    { id: "straight-left",  label: "Straight + Left Combo" },
    { id: "straight-right", label: "Straight + Right Combo" },
    { id: "none",           label: "No Pavement Arrows" },
];

export const JunctionMarkingLabels = [
    { id: "guide-ring", label: "Turning Guide Ring & Hub" },
    { id: "box-yellow", label: "Yellow Crosshatch Keep-Clear Box" },
    { id: "clean",      label: "Clean Asphalt" },
];

//------------------------------------------------------------------------------------------------------------------------
//                                              QUAD TOPOLOGY ACCUMULATOR
//------------------------------------------------------------------------------------------------------------------------
// Stores clean 4-vertex quads exclusively. Never produces overlapping triangles or degenerate slivers.

export class QuadAccumulator
{
    constructor()
    {
        this.positions = [];   // flat [x,y,z, ...]
        this.normals = [];     // flat [nx,ny,nz, ...]
        this.uvs = [];         // flat [s_meters, lat_meters, ...]
        this.quadCoords = [];  // flat [qx, qy, ...] in {0,1}^2 for true-quad wireframe rendering
        this.matIds = [];      // integer material ID per vertex
        this.markPack = [];    // 4-float packed per vertex: [centerMode, laneCount, approachDistM, packedFlags]
        this.extraPack = [];   // 2-float per vertex: [halfWidthM, spanSeed]
        this.colors = [];      // flat [r,g,b, ...]
        this.quads = [];       // array of [i0, i1, i2, i3]
        this.vertexCount = 0;

        // Topological audit counters
        this.junctionQuadCount = 0;
        this.roadQuadCount = 0;
        this.bridgeQuadCount = 0;
        this.supportQuadCount = 0;
        this.terrainQuadCount = 0;
    }

    pushVertex(pos, normal, uv, quadCoord, matId, mark4, colorRgb, halfWidthM = 4.25, spanSeed = 0.0)
    {
        const idx = this.vertexCount++;
        this.positions.push(pos[0], pos[1], pos[2]);
        this.normals.push(normal[0], normal[1], normal[2]);
        this.uvs.push(uv[0], uv[1]);
        this.quadCoords.push(quadCoord[0], quadCoord[1]);
        this.matIds.push(matId);
        this.markPack.push(mark4[0], mark4[1], mark4[2], mark4[3]);
        this.extraPack.push(halfWidthM, spanSeed);
        this.colors.push(colorRgb[0], colorRgb[1], colorRgb[2]);
        return idx;
    }

    // Adds one topological quad (v00 -> v10 -> v11 -> v01 CCW) with exact corner quadCoords
    addQuadFromSpec(p00, p10, p11, p01, uv00, uv10, uv11, uv01, matId, mark4, colorRgb, category = "road", smoothNormal = null, halfWidthM = 4.25)
    {
        const e1 = vec3Sub(p10, p00);
        const e2 = vec3Sub(p01, p00);
        let n = vec3Cross(e1, e2);
        const area = vec3Len(n);
        if (area < 1e-7) return null;
        n = vec3Scale(n, 1.0 / area);
        const n0 = smoothNormal ? smoothNormal[0] : n;
        const n1 = smoothNormal ? smoothNormal[1] : n;
        const n2 = smoothNormal ? smoothNormal[2] : n;
        const n3 = smoothNormal ? smoothNormal[3] : n;

        const i0 = this.pushVertex(p00, n0, uv00, [0.0, 0.0], matId, mark4, colorRgb, halfWidthM);
        const i1 = this.pushVertex(p10, n1, uv10, [1.0, 0.0], matId, mark4, colorRgb, halfWidthM);
        const i2 = this.pushVertex(p11, n2, uv11, [1.0, 1.0], matId, mark4, colorRgb, halfWidthM);
        const i3 = this.pushVertex(p01, n3, uv01, [0.0, 1.0], matId, mark4, colorRgb, halfWidthM);
        this.quads.push([i0, i1, i2, i3]);

        if (category === "junction") this.junctionQuadCount++;
        else if (category === "bridge") this.bridgeQuadCount++;
        else if (category === "support") this.supportQuadCount++;
        else if (category === "terrain") this.terrainQuadCount++;
        else this.roadQuadCount++;

        return [i0, i1, i2, i3];
    }

    // Adds a quad using pre-existing welded vertex indices (zero seams at shared edges!)
    addSharedQuad(i0, i1, i2, i3, category = "road")
    {
        this.quads.push([i0, i1, i2, i3]);
        if (category === "junction") this.junctionQuadCount++;
        else if (category === "bridge") this.bridgeQuadCount++;
        else if (category === "support") this.supportQuadCount++;
        else if (category === "terrain") this.terrainQuadCount++;
        else this.roadQuadCount++;
    }

    // Extrudes a closed quad tube/prism along a centerline point pair (used for steel cables, arches, truss chords, pier shafts)
    addBeamQuadPrism(aPos, bPos, radiusW, radiusH, sides, matId, colorRgb, category = "bridge")
    {
        const axis = vec3Sub(bPos, aPos);
        const len = vec3Len(axis);
        if (len < 1e-4) return;
        const fwd = vec3Scale(axis, 1.0 / len);
        let right = vec3Cross(fwd, [0.0, 0.0, 1.0]);
        if (vec3Len(right) < 1e-4) right = [1.0, 0.0, 0.0];
        right = vec3Normalize(right);
        const up = vec3Normalize(vec3Cross(right, fwd));

        const ringA = [];
        const ringB = [];
        const ringN = [];
        for (let s = 0; s < sides; s++)
        {
            const ang = (s / sides) * Math.PI * 2.0 + (sides === 4 ? Math.PI * 0.25 : 0.0);
            const cosA = Math.cos(ang);
            const sinA = Math.sin(ang);
            const off = vec3Add(vec3Scale(right, cosA * radiusW), vec3Scale(up, sinA * radiusH));
            const nrm = vec3Normalize(vec3Add(vec3Scale(right, cosA / Math.max(0.01, radiusW)), vec3Scale(up, sinA / Math.max(0.01, radiusH))));
            ringA.push(vec3Add(aPos, off));
            ringB.push(vec3Add(bPos, off));
            ringN.push(nrm);
        }

        const mark4 = [0, 0, 999, 0];
        for (let s = 0; s < sides; s++)
        {
            const sn = (s + 1) % sides;
            const nAvg = vec3Normalize(vec3Add(ringN[s], ringN[sn]));
            const smooth = sides >= 6 ? [ringN[s], ringN[sn], ringN[sn], ringN[s]] : [nAvg, nAvg, nAvg, nAvg];
            this.addQuadFromSpec(
                ringA[s], ringA[sn], ringB[sn], ringB[s],
                [0.0, s / sides], [0.0, (s + 1) / sides], [len, (s + 1) / sides], [len, s / sides],
                matId, mark4, colorRgb, category, smooth
            );
        }
    }

    // Adds a clean axis-aligned or oriented hexahedral box strictly from 6 quads (no overlapping faces)
    addOrientedBox(center, axisX, axisY, axisZ, halfX, halfY, halfZ, matId, colorRgb, category = "support")
    {
        const c = center;
        const dx = vec3Scale(axisX, halfX);
        const dy = vec3Scale(axisY, halfY);
        const dz = vec3Scale(axisZ, halfZ);

        const pt = (sx, sy, sz) => [
            c[0] + dx[0] * sx + dy[0] * sy + dz[0] * sz,
            c[1] + dx[1] * sx + dy[1] * sy + dz[1] * sz,
            c[2] + dx[2] * sx + dy[2] * sy + dz[2] * sz,
        ];

        const v000 = pt(-1, -1, -1);
        const v100 = pt( 1, -1, -1);
        const v110 = pt( 1,  1, -1);
        const v010 = pt(-1,  1, -1);
        const v001 = pt(-1, -1,  1);
        const v101 = pt( 1, -1,  1);
        const v111 = pt( 1,  1,  1);
        const v011 = pt(-1,  1,  1);

        const m = [0, 0, 999, 0];
        // +Z top
        this.addQuadFromSpec(v001, v101, v111, v011, [0, 0], [1, 0], [1, 1], [0, 1], matId, m, colorRgb, category);
        // -Z bottom
        this.addQuadFromSpec(v010, v110, v100, v000, [0, 0], [1, 0], [1, 1], [0, 1], matId, m, colorRgb, category);
        // +X front
        this.addQuadFromSpec(v100, v110, v111, v101, [0, 0], [1, 0], [1, 1], [0, 1], matId, m, colorRgb, category);
        // -X back
        this.addQuadFromSpec(v010, v000, v001, v011, [0, 0], [1, 0], [1, 1], [0, 1], matId, m, colorRgb, category);
        // +Y left
        this.addQuadFromSpec(v110, v010, v011, v111, [0, 0], [1, 0], [1, 1], [0, 1], matId, m, colorRgb, category);
        // -Y right
        this.addQuadFromSpec(v000, v100, v101, v001, [0, 0], [1, 0], [1, 1], [0, 1], matId, m, colorRgb, category);
    }

    // Converts quads into packed GPU Float32/Uint32 buffers
    // Stride = 20 floats (80 bytes, 16-byte WebGPU aligned) per vertex:
    //   0..2  pos (x,y,z)
    //   3..5  normal (nx,ny,nz)
    //   6..7  uv (s_meters, lat_meters)
    //   8..9  quadUv (0..1, 0..1)
    //   10    matId
    //   11..13 color (r,g,b)
    //   14..17 mark4 (centerCode, laneCount, approachDistM, packedFlags)
    //   18..19 extra2 (halfWidthM, spanSeed)
    buildGpuBuffers()
    {
        const floatsPerVert = 20;
        const vCount = this.vertexCount;
        const vertexData = new Float32Array(vCount * floatsPerVert);
        for (let i = 0; i < vCount; i++)
        {
            const b = i * floatsPerVert;
            const p3 = i * 3;
            const p2 = i * 2;
            const p4 = i * 4;
            vertexData[b + 0] = this.positions[p3 + 0];
            vertexData[b + 1] = this.positions[p3 + 1];
            vertexData[b + 2] = this.positions[p3 + 2];
            vertexData[b + 3] = this.normals[p3 + 0];
            vertexData[b + 4] = this.normals[p3 + 1];
            vertexData[b + 5] = this.normals[p3 + 2];
            vertexData[b + 6] = this.uvs[p2 + 0];
            vertexData[b + 7] = this.uvs[p2 + 1];
            vertexData[b + 8] = this.quadCoords[p2 + 0];
            vertexData[b + 9] = this.quadCoords[p2 + 1];
            vertexData[b + 10] = this.matIds[i];
            vertexData[b + 11] = this.colors[p3 + 0];
            vertexData[b + 12] = this.colors[p3 + 1];
            vertexData[b + 13] = this.colors[p3 + 2];
            vertexData[b + 14] = this.markPack[p4 + 0];
            vertexData[b + 15] = this.markPack[p4 + 1];
            vertexData[b + 16] = this.markPack[p4 + 2];
            vertexData[b + 17] = this.markPack[p4 + 3];
            vertexData[b + 18] = this.extraPack[p2 + 0];
            vertexData[b + 19] = this.extraPack[p2 + 1];
        }

        const qCount = this.quads.length;
        const indices = new Uint32Array(qCount * 6);
        for (let q = 0; q < qCount; q++)
        {
            const [i0, i1, i2, i3] = this.quads[q];
            const o = q * 6;
            indices[o + 0] = i0;
            indices[o + 1] = i1;
            indices[o + 2] = i2;
            indices[o + 3] = i0;
            indices[o + 4] = i2;
            indices[o + 5] = i3;
        }

        return {
            vertexData,
            indices,
            floatsPerVert,
            vertexCount: vCount,
            quadCount: qCount,
            triCount: qCount * 2,
            audit: {
                quadCount: qCount,
                triCount: qCount * 2,
                roadQuads: this.roadQuadCount,
                junctionQuads: this.junctionQuadCount,
                bridgeQuads: this.bridgeQuadCount,
                supportQuads: this.supportQuadCount,
                terrainQuads: this.terrainQuadCount,
            },
        };
    }

    // Exports true 4-vertex quads (.OBJ) — inspectable in Blender with zero triangles
    exportObjString()
    {
        const lines = [
            "# Frontier Project-Zero Civil Bridge & Road Generator",
            `# Clean All-Quad Export: ${this.vertexCount} vertices, ${this.quads.length} quads`,
            "o CivilRoadBridgeNetwork",
        ];
        for (let i = 0; i < this.vertexCount; i++)
        {
            const p = i * 3;
            lines.push(`v ${this.positions[p].toFixed(4)} ${this.positions[p + 2].toFixed(4)} ${(-this.positions[p + 1]).toFixed(4)}`);
        }
        for (let i = 0; i < this.vertexCount; i++)
        {
            const u = i * 2;
            lines.push(`vt ${this.uvs[u].toFixed(4)} ${this.uvs[u + 1].toFixed(4)}`);
        }
        for (let i = 0; i < this.vertexCount; i++)
        {
            const p = i * 3;
            lines.push(`vn ${this.normals[p].toFixed(4)} ${this.normals[p + 2].toFixed(4)} ${(-this.normals[p + 1]).toFixed(4)}`);
        }
        for (let q = 0; q < this.quads.length; q++)
        {
            const [a, b, c, d] = this.quads[q];
            const va = a + 1, vb = b + 1, vc = c + 1, vd = d + 1;
            lines.push(`f ${va}/${va}/${va} ${vb}/${vb}/${vb} ${vc}/${vc}/${vc} ${vd}/${vd}/${vd}`);
        }
        return lines.join("\n");
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                        MARKING PARAMETER PACKER
//------------------------------------------------------------------------------------------------------------------------

function encodeMarkingPack(roadSpec, approachDistM = 999.0, junctionOverride = null)
{
    const centerMap = {
        "none": 0,
        "double-yellow": 1,
        "dashed-yellow": 2,
        "dashed-white": 3,
        "passing-left": 4,
        "passing-right": 5,
        "solid-yellow": 6,
        "two-way-left-turn": 7,
        "diagonal-hatch": 8,
    };
    const edgeMap = {
        "none": 0,
        "solid-white": 1,
        "rumble-white": 2,
        "yellow-left": 3,
        "double-white": 4,
        "parking-ticks": 5,
    };
    const crossMap = {
        "none": 0,
        "zebra": 1,
        "ladder": 2,
        "stopbar": 3,
        "yield": 4,
        "ped-zigzag": 5,
    };
    const specialMap = {
        "none": 0,
        "bike-green": 1,
        "bus-red": 2,
        "chevron": 3,
        "hov-diamond": 4,
        "optical-bars": 5,
    };
    const arrowMap = {
        "none": 0,
        "straight": 1,
        "left": 2,
        "right": 3,
        "straight-left": 4,
        "straight-right": 5,
        "two-way-lanes": 6,
    };
    const juncMap = {
        "clean": 0,
        "guide-ring": 1,
        "box-yellow": 2,
    };

    const centerCode = centerMap[roadSpec.centerMarking || "double-yellow"] ?? 1;
    const lanes = clampScalar(Math.round(roadSpec.laneCount || 2), 1, 6);
    const edgeCode = edgeMap[roadSpec.edgeMarking || "solid-white"] ?? 1;
    const crossCode = crossMap[roadSpec.crosswalkType || "zebra"] ?? 1;
    const specialCode = specialMap[roadSpec.specialLane || "none"] ?? 0;

    let arrowMode = roadSpec.arrowMode;
    if (!arrowMode) arrowMode = roadSpec.turnArrows ? "two-way-lanes" : "none";
    const arrowCode = arrowMap[arrowMode] ?? 0;
    const periodicBit = (roadSpec.periodicArrows ?? true) && arrowCode > 0 ? 1 : 0;
    const juncStyle = junctionOverride ?? roadSpec.junctionMarking ?? "guide-ring";
    const juncCode = juncMap[juncStyle] ?? 1;

    // Pack discrete flags cleanly into integer mantissa (< 32768, 100% exact in Float32)
    const packedFlags = edgeCode + crossCode * 8 + specialCode * 64 + arrowCode * 512 + periodicBit * 4096 + juncCode * 8192;
    return [centerCode, lanes, approachDistM, packedFlags];
}

//------------------------------------------------------------------------------------------------------------------------
//                                  SPLINE CROSSING & MERGED JUNCTION SOLVER
//------------------------------------------------------------------------------------------------------------------------
// Detects:
//   (1) Same-grade crossings / T-snaps / X-crossings (|dZ| < 1.35 m) -> cluster into Merged Quad Junctions!
//   (2) Grade-separated crossings (|dZ| >= 1.35 m) -> register overhead clearance zones so piers avoid lower roadways!

function analyzeNetworkCrossings(sampledSpans)
{
    const rawSameGradeNodes = [];
    const flyoverClearanceZones = [];

    for (let aIdx = 0; aIdx < sampledSpans.length; aIdx++)
    {
        const spanA = sampledSpans[aIdx];
        if (!spanA.spec.visible) continue;
        const ptsA = spanA.alignment.samples;

        // Check endpoint proximity to another span's interior or endpoint (T-junctions / Y-junctions)
        for (let bIdx = aIdx + 1; bIdx < sampledSpans.length; bIdx++)
        {
            const spanB = sampledSpans[bIdx];
            if (!spanB.spec.visible) continue;
            const ptsB = spanB.alignment.samples;

            // 1) Segment-segment crossings
            for (let i = 0; i < ptsA.length - 1; i++)
            {
                const a0 = ptsA[i];
                const a1 = ptsA[i + 1];
                for (let j = 0; j < ptsB.length - 1; j++)
                {
                    const b0 = ptsB[j];
                    const b1 = ptsB[j + 1];
                    const hit = intersectSegments2D(a0.pos[0], a0.pos[1], a1.pos[0], a1.pos[1], b0.pos[0], b0.pos[1], b1.pos[0], b1.pos[1]);
                    if (!hit) continue;

                    const sA = lerpScalar(a0.s, a1.s, hit.t);
                    const sB = lerpScalar(b0.s, b1.s, hit.u);
                    const zA = lerpScalar(a0.pos[2], a1.pos[2], hit.t);
                    const zB = lerpScalar(b0.pos[2], b1.pos[2], hit.u);
                    const dz = Math.abs(zA - zB);

                    if (dz < 1.35)
                    {
                        rawSameGradeNodes.push({
                            x: hit.x,
                            y: hit.y,
                            z: 0.5 * (zA + zB),
                            hits: [
                                { spanIdx: aIdx, s: sA },
                                { spanIdx: bIdx, s: sB },
                            ],
                        });
                    }
                    else
                    {
                        // Grade-separated bridge flyover: record clearance box for the upper bridge
                        const upperIdx = zA > zB ? aIdx : bIdx;
                        const lowerIdx = zA > zB ? bIdx : aIdx;
                        const lowerWidth = sampledSpans[lowerIdx].spec.roadWidthM || 9.0;
                        flyoverClearanceZones.push({
                            upperSpanIdx: upperIdx,
                            lowerSpanIdx: lowerIdx,
                            x: hit.x,
                            y: hit.y,
                            clearanceRadiusM: lowerWidth * 0.72 + 2.8,
                        });
                    }
                }
            }

            // 2) Endpoint-to-span T-junction snapping (if an endpoint of A ends within 3.2m of B at same elevation)
            const checkEndpointSnap = (endSpanIdx, endS, endPos, hostSpanIdx, hostSamples) => {
                let bestDist = 3.2;
                let bestS = -1;
                let bestZ = endPos[2];
                let bestXY = null;
                for (let j = 0; j < hostSamples.length - 1; j++)
                {
                    const p0 = hostSamples[j];
                    const p1 = hostSamples[j + 1];
                    const d = pointToSegmentDist2D(endPos[0], endPos[1], p0.pos[0], p0.pos[1], p1.pos[0], p1.pos[1]);
                    if (d.dist < bestDist)
                    {
                        const zHost = lerpScalar(p0.pos[2], p1.pos[2], d.t);
                        if (Math.abs(zHost - endPos[2]) < 1.35)
                        {
                            bestDist = d.dist;
                            bestS = lerpScalar(p0.s, p1.s, d.t);
                            bestZ = 0.5 * (zHost + endPos[2]);
                            bestXY = [d.x, d.y];
                        }
                    }
                }
                if (bestS >= 0 && bestXY)
                {
                    rawSameGradeNodes.push({
                        x: bestXY[0],
                        y: bestXY[1],
                        z: bestZ,
                        hits: [
                            { spanIdx: endSpanIdx, s: endS },
                            { spanIdx: hostSpanIdx, s: bestS },
                        ],
                    });
                }
            };

            if (ptsA.length >= 2 && ptsB.length >= 2)
            {
                checkEndpointSnap(aIdx, 0.0, ptsA[0].pos, bIdx, ptsB);
                checkEndpointSnap(aIdx, spanA.alignment.totalLengthM, ptsA[ptsA.length - 1].pos, bIdx, ptsB);
                checkEndpointSnap(bIdx, 0.0, ptsB[0].pos, aIdx, ptsA);
                checkEndpointSnap(bIdx, spanB.alignment.totalLengthM, ptsB[ptsB.length - 1].pos, aIdx, ptsA);
            }
        }
    }

    // Cluster nearby same-grade intersections within 8m into unified N-way junctions
    const mergedJunctions = [];
    for (const node of rawSameGradeNodes)
    {
        let cluster = null;
        for (const jn of mergedJunctions)
        {
            if (Math.hypot(jn.x - node.x, jn.y - node.y) < 8.0)
            {
                cluster = jn;
                break;
            }
        }
        if (!cluster)
        {
            cluster = {
                id: `junction-${mergedJunctions.length}`,
                x: node.x,
                y: node.y,
                z: node.z,
                spanHits: new Map(),
                sampleCount: 0,
            };
            mergedJunctions.push(cluster);
        }
        cluster.sampleCount++;
        for (const h of node.hits)
        {
            if (!cluster.spanHits.has(h.spanIdx))
            {
                cluster.spanHits.set(h.spanIdx, h.s);
            }
        }
    }

    return { mergedJunctions, flyoverClearanceZones };
}

//------------------------------------------------------------------------------------------------------------------------
//                          COONS-PATCH M x M ALL-QUAD JUNCTION MERGER (ZERO OVERLAPS)
//------------------------------------------------------------------------------------------------------------------------

function evalQuadraticBezier(p0, p1, p2, t)
{
    const u = 1.0 - t;
    return [
        u * u * p0[0] + 2 * u * t * p1[0] + t * t * p2[0],
        u * u * p0[1] + 2 * u * t * p1[1] + t * t * p2[1],
        u * u * p0[2] + 2 * u * t * p1[2] + t * t * p2[2],
    ];
}

function buildMergedJunctionTopology(acc, junction, sampledSpans, quadHalfDivs = 4)
{
    const arms = [];
    const M = quadHalfDivs; // Half-roadway quad count; total road width = 2*M quads!

    for (const [spanIdx, sCenter] of junction.spanHits.entries())
    {
        const span = sampledSpans[spanIdx];
        const totalL = span.alignment.totalLengthM;
        const centerSample = interpolateSampleAtS(span.alignment.samples, sCenter);
        if (!centerSample) continue;

        // Determine outgoing directions from the junction along this spline
        const hasBackward = sCenter > 3.5;
        const hasForward = (totalL - sCenter) > 3.5;

        if (hasBackward)
        {
            const dir = vec3Scale(centerSample.forward, -1.0);
            arms.push({
                spanIdx,
                directionSign: -1,
                sCenter,
                angle: Math.atan2(dir[1], dir[0]),
                outDir: dir,
                // When looking OUT from junction center along -forward, right-hand edge of arm is -right!
                rightEdgeDir: vec3Scale(centerSample.right, -1.0),
                spec: span.spec,
                trimDistM: 0.0,
            });
        }
        if (hasForward)
        {
            const dir = centerSample.forward;
            arms.push({
                spanIdx,
                directionSign: 1,
                sCenter,
                angle: Math.atan2(dir[1], dir[0]),
                outDir: dir,
                rightEdgeDir: centerSample.right,
                spec: span.spec,
                trimDistM: 0.0,
            });
        }
    }

    if (arms.length < 3) return null; // Not a valid T/X/Y junction

    // Sort arms strictly counter-clockwise by outgoing XY angle
    arms.sort((a, b) => a.angle - b.angle);

    const k = arms.length;
    const filletRadiusM = 4.2;

    // Step 1: Compute exact corner miter intersections & trim setback per arm so NO arm overlaps!
    const corners = [];
    for (let i = 0; i < k; i++)
    {
        const armA = arms[i];
        const armB = arms[(i + 1) % k];

        const wA = (armA.spec.roadWidthM || 8.5) * 0.5 + (armA.spec.sidewalkWidthM || 1.4);
        const wB = (armB.spec.roadWidthM || 8.5) * 0.5 + (armB.spec.sidewalkWidthM || 1.4);

        const dA = [armA.outDir[0], armA.outDir[1]];
        const dB = [armB.outDir[0], armB.outDir[1]];
        const nA = [armA.rightEdgeDir[0], armA.rightEdgeDir[1]];   // Left side of sector = right edge of armA looking outward
        const nB = [-armB.rightEdgeDir[0], -armB.rightEdgeDir[1]]; // Right side of sector = left edge of armB looking outward

        let dTheta = armB.angle - armA.angle;
        if (dTheta <= 0) dTheta += Math.PI * 2.0;

        // Compute miter intersection of armA's right outer line & armB's left outer line
        const sinT = dA[0] * dB[1] - dA[1] * dB[0];
        let trimA = wB / Math.max(0.35, Math.abs(sinT)) + filletRadiusM * 0.55;
        let trimB = wA / Math.max(0.35, Math.abs(sinT)) + filletRadiusM * 0.55;

        if (Math.abs(dTheta - Math.PI) < 0.25)
        {
            // Straight-through side of a T-junction! Trim aligns cleanly across the stem width
            trimA = wB + 2.4;
            trimB = wA + 2.4;
        }

        trimA = clampScalar(trimA, 4.5, 22.0);
        trimB = clampScalar(trimB, 4.5, 22.0);

        armA.trimDistM = Math.max(armA.trimDistM, trimA);
        armB.trimDistM = Math.max(armB.trimDistM, trimB);
        corners.push({ dTheta, wA, wB, nA, nB });
    }

    // Step 2: Evaluate exact trimmed cross-sections along each spline arm (0..2M points across asphalt)
    const centerPos = [junction.x, junction.y, junction.z];
    const centerNormal = [0.0, 0.0, 1.0];

    let maxArmHalfW = 4.5;
    let juncStyleSpec = arms[0].spec;
    for (const arm of arms)
    {
        const hw = (arm.spec.roadWidthM || 8.5) * 0.5;
        if (hw > maxArmHalfW) maxArmHalfW = hw;
        if (arm.spec.junctionMarking === "box-yellow") juncStyleSpec = arm.spec;
    }
    const juncMark4 = encodeMarkingPack(juncStyleSpec, 0.0);

    for (const arm of arms)
    {
        const span = sampledSpans[arm.spanIdx];
        const sTrim = clampScalar(
            arm.sCenter + arm.directionSign * arm.trimDistM,
            0.0,
            span.alignment.totalLengthM
        );
        arm.sTrim = sTrim;

        // Register trim interval on the span so the road extruder skips [sCenter .. sTrim] cleanly!
        span.trimIntervals.push([
            Math.min(arm.sCenter, sTrim),
            Math.max(arm.sCenter, sTrim),
            sTrim,
            arm.directionSign,
        ]);

        const smp = interpolateSampleAtS(span.alignment.samples, sTrim);
        arm.trimSample = smp;

        const halfW = (arm.spec.roadWidthM || 8.5) * 0.5;
        const swW = arm.spec.sidewalkWidthM || 0.0;
        const curbH = swW > 0.05 ? (arm.spec.curbHeightM ?? 0.16) : 0.0;

        // 2M+1 points from arm's LEFT asphalt edge (-halfW outward) to RIGHT asphalt edge (+halfW outward)
        // Looking outward from junction along arm.outDir: rightEdgeDir is +right
        arm.asphaltPts = [];
        arm.asphaltVerts = [];
        for (let m = 0; m <= 2 * M; m++)
        {
            const frac = (m / (2 * M)) * 2.0 - 1.0; // -1 (left edge) .. +1 (right edge)
            const lat = frac * halfW;
            const crownZ = (1.0 - frac * frac) * 0.04;
            const p = vec3Add(
                vec3Add(smp.pos, vec3Scale(arm.rightEdgeDir, lat)),
                vec3Scale(smp.up, crownZ)
            );
            arm.asphaltPts.push(p);
            const vIdx = acc.pushVertex(
                p,
                smp.up,
                [p[0] - centerPos[0], p[1] - centerPos[1]],
                [0.5, 0.5],
                MatJunctionAsphalt,
                juncMark4,
                [0.14, 0.15, 0.16],
                maxArmHalfW
            );
            arm.asphaltVerts.push(vIdx);
        }

        // Curb & Sidewalk boundary points for arm's left (-1) and right (+1)
        arm.leftCurbTop = vec3Add(arm.asphaltPts[0], vec3Scale(smp.up, curbH));
        arm.leftWalkOut = vec3Add(arm.leftCurbTop, vec3Scale(arm.rightEdgeDir, -swW));
        arm.rightCurbTop = vec3Add(arm.asphaltPts[2 * M], vec3Scale(smp.up, curbH));
        arm.rightWalkOut = vec3Add(arm.rightCurbTop, vec3Scale(arm.rightEdgeDir, swW));
        arm.curbH = curbH;
        arm.swW = swW;
    }

    // Center vertex welded across all 2*k Coons patches!
    const centerVert = acc.pushVertex(
        centerPos,
        centerNormal,
        [0.0, 0.0],
        [0.0, 0.0],
        MatJunctionAsphalt,
        juncMark4,
        [0.14, 0.15, 0.16],
        maxArmHalfW
    );

    // Step 3: Build smooth Quadratic Bezier Fillet Curve between arm[i].ccwEdge (m=0) and arm[i+1].cwEdge (m=2M)
    // Because arms are sorted CCW (+X -> +Y), armA's CCW edge (-rightEdgeDir, m=0) faces armB,
    // and armB's CW edge (+rightEdgeDir, m=2M) faces armA!
    for (let i = 0; i < k; i++)
    {
        const armA = arms[i];
        const armB = arms[(i + 1) % k];

        const pStart = armA.asphaltPts[0];       // Arm A CCW asphalt edge (faces Arm B)
        const pEnd   = armB.asphaltPts[2 * M];   // Arm B CW asphalt edge (faces Arm A)

        // Tangent control point from intersecting inward-directed edge rays
        const dA = [-armA.outDir[0], -armA.outDir[1]];
        const dB = [-armB.outDir[0], -armB.outDir[1]];
        const det = dA[0] * (-dB[1]) - dA[1] * (-dB[0]);
        let pCtrl;
        if (Math.abs(det) > 0.18)
        {
            const dx = pEnd[0] - pStart[0];
            const dy = pEnd[1] - pStart[1];
            const tHit = clampScalar((dx * (-dB[1]) - dy * (-dB[0])) / det, 1.0, 18.0);
            pCtrl = [
                pStart[0] + dA[0] * tHit,
                pStart[1] + dA[1] * tHit,
                0.5 * (pStart[2] + pEnd[2]),
            ];
        }
        else
        {
            pCtrl = vec3Scale(vec3Add(pStart, pEnd), 0.5);
        }

        // Sample the fillet arc into 2*M segments (2M+1 points) from ArmA CCW edge to ArmB CW edge
        const filletPts = [];
        for (let s = 0; s <= 2 * M; s++)
        {
            const t = s / (2 * M);
            filletPts.push(evalQuadraticBezier(pStart, pCtrl, pEnd, t));
        }

        const buildCoonsPatch = (uEdge0, vEdge1, uEdge1, vEdge0, cornerVerts) => {
            const gridVerts = Array.from({ length: M + 1 }, () => new Array(M + 1));

            for (let iu = 0; iu <= M; iu++)
            {
                const u = iu / M;
                for (let jv = 0; jv <= M; jv++)
                {
                    if (cornerVerts[iu] && cornerVerts[iu][jv] !== undefined)
                    {
                        gridVerts[iu][jv] = cornerVerts[iu][jv];
                        continue;
                    }
                    const v = jv / M;

                    const pU0 = uEdge0[iu];
                    const pU1 = uEdge1[iu];
                    const pV0 = vEdge0[jv];
                    const pV1 = vEdge1[jv];

                    const c00 = uEdge0[0];
                    const c10 = uEdge0[M];
                    const c01 = uEdge1[0];
                    const c11 = uEdge1[M];

                    const p = [0, 0, 0];
                    for (let d = 0; d < 3; d++)
                    {
                        const lU = (1 - v) * pU0[d] + v * pU1[d];
                        const lV = (1 - u) * pV0[d] + u * pV1[d];
                        const bC = (1 - u) * (1 - v) * c00[d] + u * (1 - v) * c10[d] + (1 - u) * v * c01[d] + u * v * c11[d];
                        p[d] = lU + lV - bC;
                    }

                    gridVerts[iu][jv] = acc.pushVertex(
                        p,
                        [0.0, 0.0, 1.0],
                        [p[0] - centerPos[0], p[1] - centerPos[1]],
                        [u, v],
                        MatJunctionAsphalt,
                        juncMark4,
                        [0.14, 0.15, 0.16],
                        maxArmHalfW
                    );
                }
            }

            for (let iu = 0; iu < M; iu++)
            {
                for (let jv = 0; jv < M; jv++)
                {
                    acc.addSharedQuad(
                        gridVerts[iu][jv],
                        gridVerts[iu + 1][jv],
                        gridVerts[iu + 1][jv + 1],
                        gridVerts[iu][jv + 1],
                        "junction"
                    );
                }
            }
        };

        const armACenter = armA.asphaltPts[M];
        const armBCenter = armB.asphaltPts[M];
        const filletMid = filletPts[M];

        const rayAC = [];
        const rayFM = [];
        const rayBC = [];
        for (let m = 0; m <= M; m++)
        {
            const t = m / M;
            rayAC.push([lerpScalar(centerPos[0], armACenter[0], t), lerpScalar(centerPos[1], armACenter[1], t), lerpScalar(centerPos[2], armACenter[2], t)]);
            rayFM.push([lerpScalar(centerPos[0], filletMid[0], t), lerpScalar(centerPos[1], filletMid[1], t), lerpScalar(centerPos[2], filletMid[2], t)]);
            rayBC.push([lerpScalar(centerPos[0], armBCenter[0], t), lerpScalar(centerPos[1], armBCenter[1], t), lerpScalar(centerPos[2], armBCenter[2], t)]);
        }

        const rayFMVerts = [centerVert];
        for (let m = 1; m <= M; m++)
        {
            rayFMVerts.push(acc.pushVertex(
                rayFM[m],
                [0, 0, 1],
                [rayFM[m][0] - centerPos[0], rayFM[m][1] - centerPos[1]],
                [0, m / M],
                MatJunctionAsphalt,
                juncMark4,
                [0.14, 0.15, 0.16],
                maxArmHalfW
            ));
        }

        if (!armA.centerRayVerts)
        {
            armA.centerRayVerts = [centerVert];
            for (let m = 1; m < M; m++)
            {
                const t = m / M;
                const p = [lerpScalar(centerPos[0], armACenter[0], t), lerpScalar(centerPos[1], armACenter[1], t), lerpScalar(centerPos[2], armACenter[2], t)];
                armA.centerRayVerts.push(acc.pushVertex(
                    p,
                    [0, 0, 1],
                    [p[0] - centerPos[0], p[1] - centerPos[1]],
                    [t, 0],
                    MatJunctionAsphalt,
                    juncMark4,
                    [0.14, 0.15, 0.16],
                    maxArmHalfW
                ));
            }
            armA.centerRayVerts.push(armA.asphaltVerts[M]);
        }

        if (!armB.centerRayVerts)
        {
            armB.centerRayVerts = [centerVert];
            for (let m = 1; m < M; m++)
            {
                const t = m / M;
                const p = [lerpScalar(centerPos[0], armBCenter[0], t), lerpScalar(centerPos[1], armBCenter[1], t), lerpScalar(centerPos[2], armBCenter[2], t)];
                armB.centerRayVerts.push(acc.pushVertex(
                    p,
                    [0, 0, 1],
                    [p[0] - centerPos[0], p[1] - centerPos[1]],
                    [t, 0],
                    MatJunctionAsphalt,
                    juncMark4,
                    [0.14, 0.15, 0.16],
                    maxArmHalfW
                ));
            }
            armB.centerRayVerts.push(armB.asphaltVerts[M]);
        }

        // Patch A: u: C -> ArmACenter, v: C -> FilletMid (CCW around +Z!)
        // At u=M: ArmACenter (m=M) -> ArmA.CCWEdge (m=0)
        // At v=M: FilletMid -> ArmA.CCWEdge
        const armALeftHalfPts = armA.asphaltPts.slice(0, M + 1).reverse();
        const armALeftHalfVerts = armA.asphaltVerts.slice(0, M + 1).reverse();
        const cornerMapA = Array.from({ length: M + 1 }, () => ({}));
        for (let m = 0; m <= M; m++)
        {
            cornerMapA[m][0] = armA.centerRayVerts[m];
            cornerMapA[M][m] = armALeftHalfVerts[m];
            cornerMapA[0][m] = rayFMVerts[m];
        }
        buildCoonsPatch(
            rayAC,
            armALeftHalfPts,
            filletPts.slice(0, M + 1).reverse(),
            rayFM,
            cornerMapA
        );

        // Patch B: u: C -> FilletMid, v: C -> ArmBCenter (CCW around +Z!)
        // At u=M: FilletMid -> ArmB.CWEdge (filletPts[M..2M])
        // At v=M: ArmBCenter (m=M) -> ArmB.CWEdge (m=2M)
        const armBRightHalfPts = armB.asphaltPts.slice(M, 2 * M + 1);
        const armBRightHalfVerts = armB.asphaltVerts.slice(M, 2 * M + 1);
        const cornerMapB = Array.from({ length: M + 1 }, () => ({}));
        for (let m = 0; m <= M; m++)
        {
            cornerMapB[m][0] = rayFMVerts[m];
            cornerMapB[0][m] = armB.centerRayVerts[m];
            cornerMapB[m][M] = armBRightHalfVerts[m];
        }
        buildCoonsPatch(
            rayFM,
            filletPts.slice(M, 2 * M + 1),
            armBRightHalfPts,
            rayBC,
            cornerMapB
        );

        // Continuous Filleted Curb + Sidewalk Strip around the corner fillet!
        const curbH = 0.5 * (armA.curbH + armB.curbH);
        const swW = 0.5 * (armA.swW + armB.swW);
        if (curbH > 0.02 || swW > 0.05)
        {
            const curbRing = [];
            for (let s = 0; s <= 2 * M; s++)
            {
                const p0 = filletPts[s];
                const pPrev = filletPts[Math.max(0, s - 1)];
                const pNext = filletPts[Math.min(2 * M, s + 1)];
                const tang = vec3Normalize(vec3Sub(pNext, pPrev));
                let outN = [tang[1], -tang[0], 0.0];
                if (vec3Dot(outN, vec3Sub(p0, centerPos)) < 0.0) outN = vec3Scale(outN, -1.0);
                outN = vec3Normalize(outN);

                const pCurbTop = [p0[0], p0[1], p0[2] + curbH];
                const pWalkOut = vec3Add(pCurbTop, vec3Scale(outN, Math.max(0.22, swW)));
                const pOuterDrop = [pWalkOut[0], pWalkOut[1], p0[2] - 0.18];
                curbRing.push({ p0, pCurbTop, pWalkOut, pOuterDrop, sCoord: s / (2 * M) });
            }

            const m0 = [0, 0, 999, 0];
            for (let s = 0; s < 2 * M; s++)
            {
                const a = curbRing[s];
                const b = curbRing[s + 1];
                // Fillet runs CCW around junction center, so outN is +right of tang; a -> b -> bCurbTop -> aCurbTop faces inward (-outN) toward asphalt!
                acc.addQuadFromSpec(a.p0, b.p0, b.pCurbTop, a.pCurbTop, [a.sCoord, 0], [b.sCoord, 0], [b.sCoord, 1], [a.sCoord, 1], MatCurbConcrete, m0, [0.68, 0.69, 0.70], "junction");
                acc.addQuadFromSpec(a.pCurbTop, b.pCurbTop, b.pWalkOut, a.pWalkOut, [a.sCoord, 0], [b.sCoord, 0], [b.sCoord, 1], [a.sCoord, 1], MatSidewalk, m0, [0.60, 0.61, 0.62], "junction");
                acc.addQuadFromSpec(a.pWalkOut, b.pWalkOut, b.pOuterDrop, a.pOuterDrop, [a.sCoord, 0], [b.sCoord, 0], [b.sCoord, 1], [a.sCoord, 1], MatCurbConcrete, m0, [0.48, 0.49, 0.50], "junction");
            }
        }
    }

    return {
        id: junction.id,
        center: centerPos,
        armCount: k,
        kind: k === 3 ? "T-Junction (Merged Quads)" : k === 4 ? "X-Intersection (Merged Quads)" : `${k}-Way Merged Junction`,
        arms: arms.map((a) => ({ spanIdx: a.spanIdx, sTrim: a.sTrim, trimDistM: a.trimDistM })),
    };
}

//------------------------------------------------------------------------------------------------------------------------
//                                  ROAD CROSS-SECTION EXTRUDER & BRIDGE SUPERSTRUCTURES
//------------------------------------------------------------------------------------------------------------------------

function splitIntervalByTrims(totalLen, trimIntervals)
{
    if (!trimIntervals || trimIntervals.length === 0)
    {
        return [{ sStart: 0.0, sEnd: totalLen, trimStart: false, trimEnd: false }];
    }
    const sorted = [...trimIntervals].sort((a, b) => a[0] - b[0]);
    const active = [];
    let cursor = 0.0;
    for (const [lo, hi] of sorted)
    {
        if (lo > cursor + 0.25)
        {
            active.push({ sStart: cursor, sEnd: lo, trimStart: cursor > 0.1, trimEnd: true });
        }
        cursor = Math.max(cursor, hi);
    }
    if (cursor < totalLen - 0.25)
    {
        active.push({ sStart: cursor, sEnd: totalLen, trimStart: cursor > 0.1, trimEnd: false });
    }
    return active;
}

function buildRoadRibbonSegment(acc, span, sStart, sEnd, trimStart, trimEnd, quadHalfDivs = 4)
{
    const spec = span.spec;
    const samples = span.alignment.samples;
    const M = quadHalfDivs;
    const halfW = (spec.roadWidthM || 8.5) * 0.5;
    const swW = spec.sidewalkWidthM || 0.0;
    const curbH = swW > 0.05 ? (spec.curbHeightM ?? 0.16) : 0.0;
    const deckDepth = spec.bridgeType === "none" ? 0.35 : (spec.deckDepthM ?? 1.45);
    const hasSidewalk = swW > 0.05;
    const barrierMode = spec.barrierType || (spec.bridgeType !== "none" ? "jersey" : "none");

    // Collect station list strictly in [sStart, sEnd]
    const segSamples = [interpolateSampleAtS(samples, sStart)];
    for (const smp of samples)
    {
        if (smp.s > sStart + 0.12 && smp.s < sEnd - 0.12) segSamples.push(smp);
    }
    segSamples.push(interpolateSampleAtS(samples, sEnd));

    const rings = [];
    for (let i = 0; i < segSamples.length; i++)
    {
        const smp = segSamples[i];
        const distFromTrimStart = trimStart ? (smp.s - sStart) : 999.0;
        const distFromTrimEnd = trimEnd ? (sEnd - smp.s) : 999.0;
        const approachDist = Math.min(distFromTrimStart, distFromTrimEnd);

        const mark4 = encodeMarkingPack(spec, approachDist);
        const asphaltVerts = [];
        const asphaltPts = [];

        for (let m = 0; m <= 2 * M; m++)
        {
            const frac = (m / (2 * M)) * 2.0 - 1.0;
            const lat = frac * halfW;
            const crownZ = (1.0 - frac * frac) * 0.04;
            const p = vec3Add(vec3Add(smp.pos, vec3Scale(smp.right, lat)), vec3Scale(smp.up, crownZ));
            asphaltPts.push(p);
            asphaltVerts.push(acc.pushVertex(
                p,
                smp.up,
                [smp.s, lat],
                [m / (2 * M), (i % 2)],
                MatAsphalt,
                mark4,
                [0.14, 0.15, 0.16],
                halfW
            ));
        }

        // Outer structural deck/curb/sidewalk profile coordinates
        const edgeL = asphaltPts[0];
        const edgeR = asphaltPts[2 * M];
        const totalHalfOut = halfW + (hasSidewalk ? swW : 0.35);

        const curbTopL = vec3Add(edgeL, vec3Scale(smp.up, curbH));
        const walkOutL = vec3Add(curbTopL, vec3Scale(smp.right, -(hasSidewalk ? swW : 0.35)));
        const curbTopR = vec3Add(edgeR, vec3Scale(smp.up, curbH));
        const walkOutR = vec3Add(curbTopR, vec3Scale(smp.right, (hasSidewalk ? swW : 0.35)));

        // Variable haunch depth for Cantilever Segmental bridges
        let localDepth = deckDepth;
        if (spec.bridgeType === "cantilever")
        {
            const pierStep = spec.pierSpacingM || 42.0;
            const localPhase = ((smp.s % pierStep) / pierStep);
            const midBell = Math.sin(localPhase * Math.PI);
            localDepth = deckDepth * (0.62 + 0.95 * Math.pow(1.0 - midBell, 1.55));
        }

        const soffitHalf = Math.max(halfW * 0.62, totalHalfOut - (spec.bridgeType === "box-girder" || spec.bridgeType === "cantilever" ? 1.55 : 0.65));
        const soffitL = vec3Add(vec3Add(smp.pos, vec3Scale(smp.right, -soffitHalf)), vec3Scale(smp.up, -localDepth));
        const soffitR = vec3Add(vec3Add(smp.pos, vec3Scale(smp.right, soffitHalf)), vec3Scale(smp.up, -localDepth));
        const lipL = vec3Add(walkOutL, vec3Scale(smp.up, -0.24));
        const lipR = vec3Add(walkOutR, vec3Scale(smp.up, -0.24));

        rings.push({
            smp,
            asphaltPts,
            asphaltVerts,
            edgeL,
            edgeR,
            curbTopL,
            walkOutL,
            curbTopR,
            walkOutR,
            soffitL,
            soffitR,
            lipL,
            lipR,
            totalHalfOut,
            localDepth,
        });
    }

    const concreteColor = [0.64, 0.65, 0.66];
    const steelColor = [0.42, 0.45, 0.49];
    const m0 = [0, 0, 999, 0];
    const isSteelDeck = spec.bridgeType === "cable-stayed" || spec.bridgeType === "suspension" || spec.bridgeType === "truss";
    const deckMat = isSteelDeck ? MatStructuralSteel : MatBridgeConcrete;
    const deckCol = isSteelDeck ? steelColor : concreteColor;

    for (let i = 0; i < rings.length - 1; i++)
    {
        const A = rings[i];
        const B = rings[i + 1];
        const s0 = A.smp.s;
        const s1 = B.smp.s;

        // 1) 2M welded road asphalt quads (forward x right = +Z upward)
        for (let m = 0; m < 2 * M; m++)
        {
            acc.addSharedQuad(
                A.asphaltVerts[m],
                B.asphaltVerts[m],
                B.asphaltVerts[m + 1],
                A.asphaltVerts[m + 1],
                "road"
            );
        }

        // 2) Left & Right Curbs + Sidewalks / Shoulders (outward normals)
        if (hasSidewalk)
        {
            acc.addQuadFromSpec(A.curbTopL, B.curbTopL, B.edgeL, A.edgeL, [s0, 0], [s1, 0], [s1, 1], [s0, 1], MatCurbConcrete, m0, [0.68, 0.69, 0.70], "road");
            acc.addQuadFromSpec(A.walkOutL, B.walkOutL, B.curbTopL, A.curbTopL, [s0, 0], [s1, 0], [s1, 1], [s0, 1], MatSidewalk, m0, [0.58, 0.59, 0.60], "road");
            acc.addQuadFromSpec(A.edgeR, B.edgeR, B.curbTopR, A.curbTopR, [s0, 0], [s1, 0], [s1, 1], [s0, 1], MatCurbConcrete, m0, [0.68, 0.69, 0.70], "road");
            acc.addQuadFromSpec(A.curbTopR, B.curbTopR, B.walkOutR, A.walkOutR, [s0, 0], [s1, 0], [s1, 1], [s0, 1], MatSidewalk, m0, [0.58, 0.59, 0.60], "road");
        }
        else
        {
            acc.addQuadFromSpec(A.walkOutL, B.walkOutL, B.edgeL, A.edgeL, [s0, 0], [s1, 0], [s1, 1], [s0, 1], MatCurbConcrete, m0, [0.50, 0.51, 0.52], "road");
            acc.addQuadFromSpec(A.edgeR, B.edgeR, B.walkOutR, A.walkOutR, [s0, 0], [s1, 0], [s1, 1], [s0, 1], MatCurbConcrete, m0, [0.50, 0.51, 0.52], "road");
        }

        // 3) Outer Deck Facade + Sloped Box-Girder Webs + Underside Soffit (all watertight quads!)
        acc.addQuadFromSpec(A.lipL, B.lipL, B.walkOutL, A.walkOutL, [s0, 0], [s1, 0], [s1, 1], [s0, 1], deckMat, m0, deckCol, "bridge");
        acc.addQuadFromSpec(A.soffitL, B.soffitL, B.lipL, A.lipL, [s0, 0], [s1, 0], [s1, 1], [s0, 1], deckMat, m0, deckCol, "bridge");
        acc.addQuadFromSpec(A.walkOutR, B.walkOutR, B.lipR, A.lipR, [s0, 0], [s1, 0], [s1, 1], [s0, 1], deckMat, m0, deckCol, "bridge");
        acc.addQuadFromSpec(A.lipR, B.lipR, B.soffitR, A.soffitR, [s0, 0], [s1, 0], [s1, 1], [s0, 1], deckMat, m0, deckCol, "bridge");
        acc.addQuadFromSpec(A.soffitR, B.soffitR, B.soffitL, A.soffitL, [s0, 0], [s1, 0], [s1, 1], [s0, 1], deckMat, m0, [deckCol[0] * 0.85, deckCol[1] * 0.85, deckCol[2] * 0.85], "bridge");

        // 4) Jersey Barriers / Parapets or Guardrails
        if (barrierMode === "jersey" || barrierMode === "steel-rail")
        {
            const bH = barrierMode === "jersey" ? 0.88 : 0.72;
            const bW = barrierMode === "jersey" ? 0.38 : 0.18;
            const bMat = barrierMode === "jersey" ? MatMedianBarrier : MatStructuralSteel;
            const bCol = barrierMode === "jersey" ? [0.72, 0.73, 0.74] : [0.55, 0.58, 0.62];

            for (const sideSign of [-1, 1])
            {
                const baseA = sideSign < 0 ? A.walkOutL : A.walkOutR;
                const baseB = sideSign < 0 ? B.walkOutL : B.walkOutR;
                const inA = vec3Scale(A.smp.right, -sideSign * bW);
                const inB = vec3Scale(B.smp.right, -sideSign * bW);
                const topOffA = vec3Scale(A.smp.up, bH);
                const topOffB = vec3Scale(B.smp.up, bH);

                const aOut = baseA;
                const aIn = vec3Add(baseA, inA);
                const aTopOut = vec3Add(baseA, topOffA);
                const aTopIn = vec3Add(aIn, topOffA);

                const bOut = baseB;
                const bIn = vec3Add(baseB, inB);
                const bTopOut = vec3Add(baseB, topOffB);
                const bTopIn = vec3Add(bIn, topOffB);

                if (sideSign < 0)
                {
                    acc.addQuadFromSpec(aOut, bOut, bTopOut, aTopOut, [s0, 0], [s1, 0], [s1, 1], [s0, 1], bMat, m0, bCol, "bridge");
                    acc.addQuadFromSpec(aTopOut, bTopOut, bTopIn, aTopIn, [s0, 0], [s1, 0], [s1, 1], [s0, 1], bMat, m0, bCol, "bridge");
                    acc.addQuadFromSpec(aTopIn, bTopIn, bIn, aIn, [s0, 0], [s1, 0], [s1, 1], [s0, 1], bMat, m0, bCol, "bridge");
                }
                else
                {
                    acc.addQuadFromSpec(aIn, bIn, bTopIn, aTopIn, [s0, 0], [s1, 0], [s1, 1], [s0, 1], bMat, m0, bCol, "bridge");
                    acc.addQuadFromSpec(aTopIn, bTopIn, bTopOut, aTopOut, [s0, 0], [s1, 0], [s1, 1], [s0, 1], bMat, m0, bCol, "bridge");
                    acc.addQuadFromSpec(aTopOut, bTopOut, bOut, aOut, [s0, 0], [s1, 0], [s1, 1], [s0, 1], bMat, m0, bCol, "bridge");
                }
            }
        }

        // 5) Raised Center Median Jersey Barrier if enabled
        if (spec.medianType === "jersey")
        {
            const mH = 0.85;
            const mW = 0.28;
            const cA = A.asphaltPts[M];
            const cB = B.asphaltPts[M];
            const aL = vec3Add(cA, vec3Scale(A.smp.right, -mW));
            const aR = vec3Add(cA, vec3Scale(A.smp.right,  mW));
            const bL = vec3Add(cB, vec3Scale(B.smp.right, -mW));
            const bR = vec3Add(cB, vec3Scale(B.smp.right,  mW));
            const aTL = vec3Add(cA, vec3Add(vec3Scale(A.smp.right, -mW * 0.55), vec3Scale(A.smp.up, mH)));
            const aTR = vec3Add(cA, vec3Add(vec3Scale(A.smp.right,  mW * 0.55), vec3Scale(A.smp.up, mH)));
            const bTL = vec3Add(cB, vec3Add(vec3Scale(B.smp.right, -mW * 0.55), vec3Scale(B.smp.up, mH)));
            const bTR = vec3Add(cB, vec3Add(vec3Scale(B.smp.right,  mW * 0.55), vec3Scale(B.smp.up, mH)));

            const mCol = [0.74, 0.74, 0.75];
            acc.addQuadFromSpec(aL, bL, bTL, aTL, [s0, 0], [s1, 0], [s1, 1], [s0, 1], MatMedianBarrier, m0, mCol, "road");
            acc.addQuadFromSpec(aTL, bTL, bTR, aTR, [s0, 0], [s1, 0], [s1, 1], [s0, 1], MatMedianBarrier, m0, mCol, "road");
            acc.addQuadFromSpec(aTR, bTR, bR, aR, [s0, 0], [s1, 0], [s1, 1], [s0, 1], MatMedianBarrier, m0, mCol, "road");
        }
    }

    // 6) Streetlights along outer curb every 28m
    if (spec.streetlights)
    {
        const lampStep = 28.0;
        for (let s = sStart + 10.0; s < sEnd - 8.0; s += lampStep)
        {
            const smp = interpolateSampleAtS(samples, s);
            const side = (Math.floor(s / lampStep) % 2 === 0) ? 1 : -1;
            const lat = side * (halfW + (hasSidewalk ? swW * 0.68 : 0.45));
            const base = vec3Add(smp.pos, vec3Scale(smp.right, lat));
            const top = vec3Add(base, [0.0, 0.0, 6.2]);
            const armTip = vec3Add(top, vec3Scale(smp.right, -side * 2.1));
            acc.addBeamQuadPrism(base, top, 0.10, 0.10, 6, MatStructuralSteel, [0.30, 0.33, 0.37], "support");
            acc.addBeamQuadPrism(top, armTip, 0.06, 0.06, 4, MatStructuralSteel, [0.30, 0.33, 0.37], "support");
            acc.addOrientedBox(
                vec3Add(armTip, [0, 0, -0.06]),
                smp.forward, smp.right, [0, 0, 1],
                0.28, 0.14, 0.05, MatLampEmissive, [1.0, 0.90, 0.65], "support"
            );
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                  6-FAMILY COLUMN / PIER SUPPORT GENERATOR
//------------------------------------------------------------------------------------------------------------------------

function buildSupportPier(acc, smp, deckWidthM, deckDepthM, groundZ, pierType, isCollisionShifted = false)
{
    const soffitZ = smp.pos[2] - deckDepthM;
    const heightM = soffitZ - groundZ;
    if (heightM < 0.85) return;

    const concrete = [0.62, 0.63, 0.65];
    const darkConc = [0.46, 0.47, 0.49];
    const bearingCol = [0.22, 0.23, 0.25];
    const fwd = vec3Normalize([smp.forward[0], smp.forward[1], 0.0]);
    const right = vec3Normalize([smp.right[0], smp.right[1], 0.0]);
    const up = [0.0, 0.0, 1.0];

    const centerXY = [smp.pos[0], smp.pos[1]];
    const capW = deckWidthM * 0.42;

    if (pierType === "abutment-wall")
    {
        const wallZ = groundZ + heightM * 0.5;
        acc.addOrientedBox([centerXY[0], centerXY[1], wallZ], fwd, right, up, 0.9, deckWidthM * 0.52, heightM * 0.5, MatBridgeConcrete, concrete, "support");
        // 45-degree flared retaining wingwalls
        for (const sgn of [-1, 1])
        {
            const wingDir = vec3Normalize(vec3Add(vec3Scale(fwd, -0.7), vec3Scale(right, sgn * 0.7)));
            const wingPerp = [-wingDir[1], wingDir[0], 0];
            const wingCenter = vec3Add([centerXY[0], centerXY[1], groundZ + heightM * 0.4], vec3Add(vec3Scale(right, sgn * (deckWidthM * 0.52)), vec3Scale(wingDir, 2.2)));
            acc.addOrientedBox(wingCenter, wingDir, wingPerp, up, 2.3, 0.35, heightM * 0.42, MatBridgeConcrete, darkConc, "support");
        }
        return;
    }

    if (pierType === "portal" || isCollisionShifted)
    {
        const spanHalf = isCollisionShifted ? deckWidthM * 0.72 + 2.5 : capW * 0.92;
        const colR = clampScalar(heightM * 0.055, 0.45, 1.15);
        for (const sgn of [-1, 1])
        {
            const cPos = vec3Add([centerXY[0], centerXY[1], 0], vec3Scale(right, sgn * spanHalf));
            acc.addBeamQuadPrism([cPos[0], cPos[1], groundZ - 0.6], [cPos[0], cPos[1], soffitZ - 0.9], colR, colR, 8, MatBridgeConcrete, concrete, "support");
            acc.addOrientedBox([cPos[0], cPos[1], groundZ + 0.35], fwd, right, up, colR * 1.6, colR * 1.6, 0.45, MatBridgeConcrete, darkConc, "support");
        }
        // Crosshead cap beam
        acc.addOrientedBox([centerXY[0], centerXY[1], soffitZ - 0.62], fwd, right, up, 1.05, spanHalf + colR * 1.2, 0.55, MatBridgeConcrete, concrete, "support");
        // Elastomeric bearing pads
        for (const sgn of [-1, 1])
        {
            const bPos = vec3Add([centerXY[0], centerXY[1], soffitZ - 0.06], vec3Scale(right, sgn * deckWidthM * 0.28));
            acc.addOrientedBox(bPos, fwd, right, up, 0.45, 0.55, 0.12, MatStructuralSteel, bearingCol, "support");
        }
        return;
    }

    if (pierType === "v-strut")
    {
        const basePos = [centerXY[0], centerXY[1], groundZ];
        acc.addOrientedBox([centerXY[0], centerXY[1], groundZ + 0.4], fwd, right, up, 1.6, 2.8, 0.55, MatBridgeConcrete, darkConc, "support");
        for (const sgn of [-1, 1])
        {
            const topArm = vec3Add([centerXY[0], centerXY[1], soffitZ - 0.45], vec3Scale(right, sgn * capW * 0.85));
            acc.addBeamQuadPrism([basePos[0], basePos[1], groundZ + 0.5], topArm, 0.68, 0.58, 4, MatBridgeConcrete, concrete, "support");
        }
        acc.addOrientedBox([centerXY[0], centerXY[1], soffitZ - 0.35], fwd, right, up, 0.95, capW, 0.35, MatBridgeConcrete, concrete, "support");
        return;
    }

    if (pierType === "twin-cylinder")
    {
        const colR = clampScalar(heightM * 0.05, 0.48, 1.05);
        for (const sgn of [-1, 1])
        {
            const cPos = vec3Add([centerXY[0], centerXY[1], 0], vec3Scale(right, sgn * capW * 0.62));
            acc.addBeamQuadPrism([cPos[0], cPos[1], groundZ - 0.5], [cPos[0], cPos[1], soffitZ - 0.7], colR, colR, 8, MatBridgeConcrete, concrete, "support");
            acc.addOrientedBox([cPos[0], cPos[1], groundZ + 0.3], fwd, right, up, colR * 1.4, colR * 1.4, 0.4, MatBridgeConcrete, darkConc, "support");
        }
        acc.addOrientedBox([centerXY[0], centerXY[1], soffitZ - 0.42], fwd, right, up, 0.95, capW, 0.42, MatBridgeConcrete, concrete, "support");
        return;
    }

    if (pierType === "tapered-hex")
    {
        const baseR = clampScalar(heightM * 0.08, 0.75, 1.65);
        acc.addOrientedBox([centerXY[0], centerXY[1], groundZ + 0.4], fwd, right, up, baseR * 1.5, baseR * 2.1, 0.5, MatBridgeConcrete, darkConc, "support");
        acc.addBeamQuadPrism([centerXY[0], centerXY[1], groundZ + 0.5], [centerXY[0], centerXY[1], soffitZ - 0.9], baseR * 0.72, baseR * 1.05, 6, MatBridgeConcrete, concrete, "support");
        acc.addOrientedBox([centerXY[0], centerXY[1], soffitZ - 0.55], fwd, right, up, 1.15, capW * 0.95, 0.55, MatBridgeConcrete, concrete, "support");
        return;
    }

    // Default: "hammerhead" T-Pier
    const shaftW = clampScalar(heightM * 0.075, 0.75, 1.55);
    acc.addOrientedBox([centerXY[0], centerXY[1], groundZ + 0.45], fwd, right, up, shaftW * 1.6, shaftW * 2.2, 0.55, MatBridgeConcrete, darkConc, "support");
    acc.addOrientedBox([centerXY[0], centerXY[1], groundZ + heightM * 0.45], fwd, right, up, shaftW * 0.9, shaftW * 1.25, heightM * 0.45, MatBridgeConcrete, concrete, "support");
    acc.addOrientedBox([centerXY[0], centerXY[1], soffitZ - 0.65], fwd, right, up, 1.12, capW, 0.65, MatBridgeConcrete, concrete, "support");
    for (const sgn of [-1, 1])
    {
        const bPos = vec3Add([centerXY[0], centerXY[1], soffitZ - 0.05], vec3Scale(right, sgn * capW * 0.6));
        acc.addOrientedBox(bPos, fwd, right, up, 0.45, 0.55, 0.10, MatStructuralSteel, bearingCol, "support");
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                          6-TYPE BRIDGE SUPERSTRUCTURE GENERATOR (CABLES, ARCHES, TRUSSES, TOWERS)
//------------------------------------------------------------------------------------------------------------------------

function buildBridgeSuperstructure(acc, span, terrainHeightAtXY, flyoverClearanceZones, spanIdx)
{
    const spec = span.spec;
    const bridgeType = spec.bridgeType || "none";
    if (bridgeType === "none") return;

    const samples = span.alignment.samples;
    const totalL = span.alignment.totalLengthM;
    if (totalL < 8.0) return;

    const deckW = (spec.roadWidthM || 8.5) + (spec.sidewalkWidthM || 0.0) * 2.0 + 0.7;
    const deckDepth = spec.deckDepthM ?? 1.45;
    const towerH = spec.towerHeightM ?? 28.0;
    const pierStep = clampScalar(spec.pierSpacingM ?? 42.0, 18.0, 95.0);
    const pierType = spec.pierType || "hammerhead";

    // Abutment walls at elevated endpoints if not merged into a ground junction
    const startTrimmed = span.trimIntervals.some((iv) => iv[0] < 1.0);
    const endTrimmed = span.trimIntervals.some((iv) => iv[1] > totalL - 1.0);
    if (!startTrimmed)
    {
        const s0 = samples[0];
        buildSupportPier(acc, s0, deckW, deckDepth, terrainHeightAtXY(s0.pos[0], s0.pos[1]), "abutment-wall", false);
    }
    if (!endTrimmed)
    {
        const sN = samples[samples.length - 1];
        buildSupportPier(acc, sN, deckW, deckDepth, terrainHeightAtXY(sN.pos[0], sN.pos[1]), "abutment-wall", false);
    }

    // Place intermediate support piers with automatic flyover clearance avoidance!
    const pierStations = [];
    if (bridgeType === "cable-stayed" || bridgeType === "suspension")
    {
        // Place major pylon towers at 26% and 74% (or 1 central tower if short)
        const towerList = totalL > 75.0 ? [totalL * 0.28, totalL * 0.72] : [totalL * 0.5];
        for (const sT of towerList) pierStations.push({ s: sT, isMainTower: true });
    }
    else
    {
        for (let s = pierStep; s < totalL - pierStep * 0.45; s += pierStep)
        {
            pierStations.push({ s, isMainTower: false });
        }
    }

    for (const ps of pierStations)
    {
        let smp = interpolateSampleAtS(samples, ps.s);
        let shiftPortal = false;
        for (const cz of flyoverClearanceZones)
        {
            if (cz.upperSpanIdx !== spanIdx) continue;
            const d = Math.hypot(smp.pos[0] - cz.x, smp.pos[1] - cz.y);
            if (d < cz.clearanceRadiusM)
            {
                shiftPortal = true;
            }
        }
        const gZ = terrainHeightAtXY(smp.pos[0], smp.pos[1]);
        buildSupportPier(acc, smp, deckW, deckDepth, gZ, pierType, shiftPortal);
    }

    const pylonCol = [0.76, 0.77, 0.79];
    const steelCol = [0.36, 0.40, 0.45];
    const cableCol = [0.80, 0.83, 0.88];
    const halfSpanOut = deckW * 0.5 + 0.15;

    //----------------------------------------------------------------------------------------------------
    // ARCHETYPES 2 & 3: CABLE-STAYED & SUSPENSION TOWERS + CABLES
    //----------------------------------------------------------------------------------------------------
    if (bridgeType === "cable-stayed")
    {
        const stayPlanes = spec.cableLayout === "harp" ? "harp" : "fan";
        const towerStations = totalL > 75.0 ? [totalL * 0.28, totalL * 0.72] : [totalL * 0.5];

        for (const sT of towerStations)
        {
            const tSmp = interpolateSampleAtS(samples, sT);
            const gZ = terrainHeightAtXY(tSmp.pos[0], tSmp.pos[1]);
            const topZ = tSmp.pos[2] + towerH;
            const legBotL = vec3Add([tSmp.pos[0], tSmp.pos[1], Math.min(gZ, tSmp.pos[2] - 4.0)], vec3Scale(tSmp.right, -halfSpanOut * 1.05));
            const legBotR = vec3Add([tSmp.pos[0], tSmp.pos[1], Math.min(gZ, tSmp.pos[2] - 4.0)], vec3Scale(tSmp.right,  halfSpanOut * 1.05));
            const legTopL = vec3Add([tSmp.pos[0], tSmp.pos[1], topZ], vec3Scale(tSmp.right, -halfSpanOut * 0.35));
            const legTopR = vec3Add([tSmp.pos[0], tSmp.pos[1], topZ], vec3Scale(tSmp.right,  halfSpanOut * 0.35));

            // A-Frame / Diamond Concrete Pylon Legs + Upper & Deck Crossbeams
            acc.addBeamQuadPrism(legBotL, legTopL, 0.78, 0.95, 4, MatBridgeConcrete, pylonCol, "bridge");
            acc.addBeamQuadPrism(legBotR, legTopR, 0.78, 0.95, 4, MatBridgeConcrete, pylonCol, "bridge");
            acc.addBeamQuadPrism(legTopL, legTopR, 0.65, 0.85, 4, MatBridgeConcrete, pylonCol, "bridge");
            const midBeamL = vec3Add([tSmp.pos[0], tSmp.pos[1], tSmp.pos[2] + towerH * 0.45], vec3Scale(tSmp.right, -halfSpanOut * 0.72));
            const midBeamR = vec3Add([tSmp.pos[0], tSmp.pos[1], tSmp.pos[2] + towerH * 0.45], vec3Scale(tSmp.right,  halfSpanOut * 0.72));
            acc.addBeamQuadPrism(midBeamL, midBeamR, 0.52, 0.68, 4, MatBridgeConcrete, pylonCol, "bridge");

            // Stay Cables fanning out in both directions along spline
            const reachM = Math.min(totalL * 0.34, towerH * 1.75);
            const cableCount = clampScalar(Math.round(spec.bayCount || 8), 4, 14);
            for (const dirSign of [-1, 1])
            {
                for (let c = 1; c <= cableCount; c++)
                {
                    const frac = c / cableCount;
                    const sAnchor = clampScalar(sT + dirSign * frac * reachM, 1.5, totalL - 1.5);
                    const dSmp = interpolateSampleAtS(samples, sAnchor);
                    const pylonFrac = stayPlanes === "harp" ? (0.35 + frac * 0.62) : (0.78 + frac * 0.20);
                    const zPylon = lerpScalar(tSmp.pos[2], topZ - 0.8, pylonFrac);

                    for (const side of [-1, 1])
                    {
                        const pTower = [
                            lerpScalar(legBotL[0], legTopL[0], side < 0 ? pylonFrac : 0) + (side > 0 ? lerpScalar(legBotR[0], legTopR[0], pylonFrac) : 0),
                            lerpScalar(legBotL[1], legTopL[1], side < 0 ? pylonFrac : 0) + (side > 0 ? lerpScalar(legBotR[1], legTopR[1], pylonFrac) : 0),
                            zPylon,
                        ];
                        // Corrected clean interpolation per leg:
                        const bPt = side < 0 ? legBotL : legBotR;
                        const tPt = side < 0 ? legTopL : legTopR;
                        const anchorTop = [
                            lerpScalar(tSmp.pos[0] + tSmp.right[0] * side * halfSpanOut * 0.9, tPt[0], pylonFrac),
                            lerpScalar(tSmp.pos[1] + tSmp.right[1] * side * halfSpanOut * 0.9, tPt[1], pylonFrac),
                            zPylon,
                        ];
                        const anchorDeck = vec3Add(dSmp.pos, vec3Scale(dSmp.right, side * (halfSpanOut - 0.25)));
                        acc.addBeamQuadPrism(anchorTop, anchorDeck, 0.055, 0.055, 4, MatCableSteel, cableCol, "bridge");
                    }
                }
            }
        }
    }
    else if (bridgeType === "suspension")
    {
        const sTowerA = totalL * 0.24;
        const sTowerB = totalL * 0.76;
        const tSmpA = interpolateSampleAtS(samples, sTowerA);
        const tSmpB = interpolateSampleAtS(samples, sTowerB);

        // Build twin Portal Suspension Towers
        for (const tSmp of [tSmpA, tSmpB])
        {
            const gZ = terrainHeightAtXY(tSmp.pos[0], tSmp.pos[1]);
            const topZ = tSmp.pos[2] + towerH;
            for (const side of [-1, 1])
            {
                const pBot = vec3Add([tSmp.pos[0], tSmp.pos[1], gZ - 0.5], vec3Scale(tSmp.right, side * halfSpanOut));
                const pTop = vec3Add([tSmp.pos[0], tSmp.pos[1], topZ], vec3Scale(tSmp.right, side * halfSpanOut));
                acc.addBeamQuadPrism(pBot, pTop, 0.85, 0.95, 4, MatStructuralSteel, steelCol, "bridge");
            }
            // Top & mid portal struts
            for (const zFrac of [0.55, 0.94])
            {
                const zB = tSmp.pos[2] + towerH * zFrac;
                const pL = vec3Add([tSmp.pos[0], tSmp.pos[1], zB], vec3Scale(tSmp.right, -halfSpanOut));
                const pR = vec3Add([tSmp.pos[0], tSmp.pos[1], zB], vec3Scale(tSmp.right,  halfSpanOut));
                acc.addBeamQuadPrism(pL, pR, 0.55, 0.75, 4, MatStructuralSteel, steelCol, "bridge");
            }
        }

        // Catenary Main Cables + Vertical Hanger Ropes across 3 zones: [0..sA], [sA..sB], [sB..totalL]
        const hangerSegs = clampScalar(Math.round((spec.bayCount || 12) * 2), 12, 36);
        const sStart = 1.5;
        const sEnd = totalL - 1.5;

        const evalCableZ = (s) => {
            const topZA = tSmpA.pos[2] + towerH;
            const topZB = tSmpB.pos[2] + towerH;
            const dSmp = interpolateSampleAtS(samples, s);
            if (s < sTowerA)
            {
                const u = clampScalar((s - sStart) / Math.max(1.0, sTowerA - sStart), 0.0, 1.0);
                return lerpScalar(dSmp.pos[2] + 1.2, topZA, u * u * 0.65 + u * 0.35);
            }
            if (s > sTowerB)
            {
                const u = clampScalar((sEnd - s) / Math.max(1.0, sEnd - sTowerB), 0.0, 1.0);
                return lerpScalar(dSmp.pos[2] + 1.2, topZB, u * u * 0.65 + u * 0.35);
            }
            const u = (s - sTowerA) / Math.max(1.0, sTowerB - sTowerA);
            const sag = 4.0 * u * (1.0 - u) * (towerH - 2.6);
            return lerpScalar(topZA, topZB, u) - sag;
        };

        for (const side of [-1, 1])
        {
            let prevCablePt = null;
            for (let i = 0; i <= hangerSegs; i++)
            {
                const s = lerpScalar(sStart, sEnd, i / hangerSegs);
                const dSmp = interpolateSampleAtS(samples, s);
                const cZ = evalCableZ(s);
                const deckEdge = vec3Add(dSmp.pos, vec3Scale(dSmp.right, side * halfSpanOut));
                const cablePt = [deckEdge[0], deckEdge[1], cZ];

                if (prevCablePt)
                {
                    acc.addBeamQuadPrism(prevCablePt, cablePt, 0.16, 0.16, 6, MatCableSteel, cableCol, "bridge");
                }
                if (i > 0 && i < hangerSegs && (cZ - deckEdge[2]) > 1.5)
                {
                    acc.addBeamQuadPrism(cablePt, deckEdge, 0.045, 0.045, 4, MatCableSteel, cableCol, "bridge");
                }
                prevCablePt = cablePt;
            }
        }
    }
    //----------------------------------------------------------------------------------------------------
    // ARCHETYPE 4: PARABOLIC ARCH / TIED-ARCH (BOWSTRING)
    //----------------------------------------------------------------------------------------------------
    else if (bridgeType === "arch")
    {
        const archSegments = clampScalar(Math.round((spec.bayCount || 10) * 2), 10, 32);
        const archHeight = clampScalar(towerH * 0.75, 8.0, 38.0);
        const isUnderDeck = spec.archPlacement === "deck";
        const s0 = 2.0;
        const s1 = totalL - 2.0;

        let prevL = null;
        let prevR = null;
        for (let i = 0; i <= archSegments; i++)
        {
            const u = i / archSegments;
            const s = lerpScalar(s0, s1, u);
            const smp = interpolateSampleAtS(samples, s);
            const para = 4.0 * u * (1.0 - u);
            const archZ = isUnderDeck
                ? smp.pos[2] - deckDepth - archHeight * (1.0 - para)
                : smp.pos[2] + archHeight * para;

            const pL = vec3Add([smp.pos[0], smp.pos[1], archZ], vec3Scale(smp.right, -halfSpanOut));
            const pR = vec3Add([smp.pos[0], smp.pos[1], archZ], vec3Scale(smp.right,  halfSpanOut));

            if (prevL && prevR)
            {
                acc.addBeamQuadPrism(prevL, pL, 0.42, 0.55, 4, MatStructuralSteel, steelCol, "bridge");
                acc.addBeamQuadPrism(prevR, pR, 0.42, 0.55, 4, MatStructuralSteel, steelCol, "bridge");
                // Overhead lateral bracing strut between twin arch ribs
                if (i % 2 === 0 && (!isUnderDeck ? archZ - smp.pos[2] > 4.6 : true))
                {
                    acc.addBeamQuadPrism(pL, pR, 0.22, 0.22, 4, MatStructuralSteel, steelCol, "bridge");
                }
            }

            // Vertical hangers (tied-arch) or spandrel columns (deck arch)
            if (i > 0 && i < archSegments)
            {
                const dL = vec3Add(smp.pos, vec3Scale(smp.right, -halfSpanOut));
                const dR = vec3Add(smp.pos, vec3Scale(smp.right,  halfSpanOut));
                const colR = isUnderDeck ? 0.28 : 0.06;
                const matH = isUnderDeck ? MatBridgeConcrete : MatCableSteel;
                const colH = isUnderDeck ? pylonCol : cableCol;
                acc.addBeamQuadPrism(pL, dL, colR, colR, 4, matH, colH, "bridge");
                acc.addBeamQuadPrism(pR, dR, colR, colR, 4, matH, colH, "bridge");
            }

            prevL = pL;
            prevR = pR;
        }
    }
    //----------------------------------------------------------------------------------------------------
    // ARCHETYPE 5: STRUCTURAL WARREN / PRATT STEEL TRUSS
    //----------------------------------------------------------------------------------------------------
    else if (bridgeType === "truss")
    {
        const bays = clampScalar(Math.round(totalL / 8.5), 6, 30);
        const trussH = clampScalar(towerH * 0.34, 4.8, 12.5);
        const isPratt = spec.trussPattern === "pratt";
        const s0 = 1.5;
        const s1 = totalL - 1.5;

        const botL = [], botR = [], topL = [], topR = [];
        for (let i = 0; i <= bays; i++)
        {
            const u = i / bays;
            const s = lerpScalar(s0, s1, u);
            const smp = interpolateSampleAtS(samples, s);
            const bL = vec3Add(smp.pos, vec3Scale(smp.right, -halfSpanOut));
            const bR = vec3Add(smp.pos, vec3Scale(smp.right,  halfSpanOut));
            const tL = vec3Add(bL, [0, 0, trussH]);
            const tR = vec3Add(bR, [0, 0, trussH]);
            botL.push(bL); botR.push(bR);
            topL.push(tL); topR.push(tR);
        }

        for (let i = 0; i < bays; i++)
        {
            // Bottom & Top Chords
            acc.addBeamQuadPrism(botL[i], botL[i + 1], 0.24, 0.24, 4, MatStructuralSteel, steelCol, "bridge");
            acc.addBeamQuadPrism(botR[i], botR[i + 1], 0.24, 0.24, 4, MatStructuralSteel, steelCol, "bridge");
            acc.addBeamQuadPrism(topL[i], topL[i + 1], 0.26, 0.26, 4, MatStructuralSteel, steelCol, "bridge");
            acc.addBeamQuadPrism(topR[i], topR[i + 1], 0.26, 0.26, 4, MatStructuralSteel, steelCol, "bridge");

            // Vertical posts & Overhead portal struts
            acc.addBeamQuadPrism(botL[i], topL[i], 0.20, 0.20, 4, MatStructuralSteel, steelCol, "bridge");
            acc.addBeamQuadPrism(botR[i], topR[i], 0.20, 0.20, 4, MatStructuralSteel, steelCol, "bridge");
            acc.addBeamQuadPrism(topL[i], topR[i], 0.18, 0.18, 4, MatStructuralSteel, steelCol, "bridge");

            // Upper X wind-bracing
            acc.addBeamQuadPrism(topL[i], topR[i + 1], 0.10, 0.10, 4, MatStructuralSteel, steelCol, "bridge");
            acc.addBeamQuadPrism(topR[i], topL[i + 1], 0.10, 0.10, 4, MatStructuralSteel, steelCol, "bridge");

            // Warren alternating or Pratt symmetric tension diagonals
            const diagUp = isPratt ? (i < bays * 0.5) : (i % 2 === 0);
            if (diagUp)
            {
                acc.addBeamQuadPrism(botL[i], topL[i + 1], 0.18, 0.18, 4, MatStructuralSteel, steelCol, "bridge");
                acc.addBeamQuadPrism(botR[i], topR[i + 1], 0.18, 0.18, 4, MatStructuralSteel, steelCol, "bridge");
            }
            else
            {
                acc.addBeamQuadPrism(topL[i], botL[i + 1], 0.18, 0.18, 4, MatStructuralSteel, steelCol, "bridge");
                acc.addBeamQuadPrism(topR[i], botR[i + 1], 0.18, 0.18, 4, MatStructuralSteel, steelCol, "bridge");
            }
        }
        acc.addBeamQuadPrism(botL[bays], topL[bays], 0.20, 0.20, 4, MatStructuralSteel, steelCol, "bridge");
        acc.addBeamQuadPrism(botR[bays], topR[bays], 0.20, 0.20, 4, MatStructuralSteel, steelCol, "bridge");
        acc.addBeamQuadPrism(topL[bays], topR[bays], 0.18, 0.18, 4, MatStructuralSteel, steelCol, "bridge");
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                  TERRAIN VALLEY, EMBANKMENTS & RIVER CHANNEL BUILDER
//------------------------------------------------------------------------------------------------------------------------

function buildTerrainValleyRiver(acc, sampledSpans, sceneSpec)
{
    const terrainSizeM = 240.0;
    const gridN = 64;
    const stepM = terrainSizeM / gridN;
    const half = terrainSizeM * 0.5;
    const riverOn = sceneSpec.riverEnabled !== false;
    const riverCenterX = sceneSpec.riverCenterX ?? 0.0;
    const riverHalfW = sceneSpec.riverWidthM ?? 28.0;
    const waterLevelZ = sceneSpec.waterLevelZ ?? -4.8;

    // Terrain height query that smoothly conforms embankments under ground-level roads while carving gorge under bridges!
    const evalTerrainZ = (wx, wy) => {
        // Base rolling valley hills + river gorge channel along X = riverCenterX
        let hill = Math.sin(wx * 0.028) * Math.cos(wy * 0.026) * 2.2 + Math.sin((wx + wy) * 0.015) * 1.4;
        if (riverOn)
        {
            const meander = Math.sin(wy * 0.022) * 14.0;
            const distRiver = Math.abs(wx - (riverCenterX + meander));
            const gorgeFactor = clampScalar((distRiver - riverHalfW * 0.45) / (riverHalfW * 1.1), 0.0, 1.0);
            const smoothGorge = gorgeFactor * gorgeFactor * (3.0 - 2.0 * gorgeFactor);
            hill = lerpScalar(-7.8, hill, smoothGorge);
        }

        // Smooth embankment grading near ground roads (never poke through road deck!)
        let roadFlattenWeight = 0.0;
        let targetEmbankmentZ = hill;
        let minBridgeClearance = 999.0;

        for (const span of sampledSpans)
        {
            if (!span.spec.visible) continue;
            const samples = span.alignment.samples;
            const halfRoad = (span.spec.roadWidthM || 8.5) * 0.5 + (span.spec.sidewalkWidthM || 0.0) + 1.2;

            for (let i = 0; i < samples.length - 1; i += 2)
            {
                const a = samples[i];
                const b = samples[Math.min(samples.length - 1, i + 2)];
                const d = pointToSegmentDist2D(wx, wy, a.pos[0], a.pos[1], b.pos[0], b.pos[1]);
                if (d.dist < halfRoad + 14.0)
                {
                    const roadZ = lerpScalar(a.pos[2], b.pos[2], d.t);
                    const deckFloorZ = roadZ - (span.spec.bridgeType === "none" ? 0.38 : 1.8);
                    if (span.spec.bridgeType === "none" || roadZ < 2.2)
                    {
                        const w = clampScalar(1.0 - (d.dist - halfRoad) / 14.0, 0.0, 1.0);
                        const smoothW = w * w * (3.0 - 2.0 * w);
                        if (smoothW > roadFlattenWeight)
                        {
                            roadFlattenWeight = smoothW;
                            targetEmbankmentZ = deckFloorZ;
                        }
                    }
                    else
                    {
                        minBridgeClearance = Math.min(minBridgeClearance, deckFloorZ);
                    }
                }
            }
        }

        let finalZ = lerpScalar(hill, targetEmbankmentZ, roadFlattenWeight);
        if (minBridgeClearance < 900.0 && finalZ > minBridgeClearance - 1.2)
        {
            finalZ = minBridgeClearance - 1.2;
        }
        return finalZ;
    };

    const zGrid = Array.from({ length: gridN + 1 }, () => new Float32Array(gridN + 1));
    const vertGrid = Array.from({ length: gridN + 1 }, () => new Int32Array(gridN + 1));

    for (let ix = 0; ix <= gridN; ix++)
    {
        const wx = -half + ix * stepM;
        for (let iy = 0; iy <= gridN; iy++)
        {
            const wy = -half + iy * stepM;
            zGrid[ix][iy] = evalTerrainZ(wx, wy);
        }
    }

    const m0 = [0, 0, 999, 0];
    for (let ix = 0; ix <= gridN; ix++)
    {
        const wx = -half + ix * stepM;
        for (let iy = 0; iy <= gridN; iy++)
        {
            const wy = -half + iy * stepM;
            const zL = zGrid[Math.max(0, ix - 1)][iy];
            const zR = zGrid[Math.min(gridN, ix + 1)][iy];
            const zD = zGrid[ix][Math.max(0, iy - 1)];
            const zU = zGrid[ix][Math.min(gridN, iy + 1)];
            const n = vec3Normalize([zL - zR, zD - zU, 2.0 * stepM]);
            const slope = 1.0 - n[2];
            const isRock = slope > 0.14 || zGrid[ix][iy] < waterLevelZ + 0.8;
            const col = isRock ? [0.34, 0.33, 0.31] : [0.22, 0.30, 0.19];
            vertGrid[ix][iy] = acc.pushVertex(
                [wx, wy, zGrid[ix][iy]],
                n,
                [wx * 0.1, wy * 0.1],
                [ix / gridN, iy / gridN],
                isRock ? MatTerrainRock : MatTerrainGrass,
                m0,
                col
            );
        }
    }

    for (let ix = 0; ix < gridN; ix++)
    {
        for (let iy = 0; iy < gridN; iy++)
        {
            acc.addSharedQuad(
                vertGrid[ix][iy],
                vertGrid[ix + 1][iy],
                vertGrid[ix + 1][iy + 1],
                vertGrid[ix][iy + 1],
                "terrain"
            );
        }
    }

    if (riverOn)
    {
        // Clean subdivided water quad plane inside river channel
        const wSteps = 24;
        const wVerts = Array.from({ length: wSteps + 1 }, () => new Int32Array(wSteps + 1));
        for (let ix = 0; ix <= wSteps; ix++)
        {
            const wx = lerpScalar(-half * 0.8, half * 0.8, ix / wSteps);
            for (let iy = 0; iy <= wSteps; iy++)
            {
                const wy = lerpScalar(-half, half, iy / wSteps);
                wVerts[ix][iy] = acc.pushVertex(
                    [wx, wy, waterLevelZ],
                    [0, 0, 1],
                    [wx * 0.05, wy * 0.05],
                    [ix / wSteps, iy / wSteps],
                    MatRiverWater,
                    m0,
                    [0.08, 0.22, 0.30]
                );
            }
        }
        for (let ix = 0; ix < wSteps; ix++)
        {
            for (let iy = 0; iy < wSteps; iy++)
            {
                acc.addSharedQuad(wVerts[ix][iy], wVerts[ix + 1][iy], wVerts[ix + 1][iy + 1], wVerts[ix][iy + 1], "terrain");
            }
        }
    }

    return evalTerrainZ;
}

//------------------------------------------------------------------------------------------------------------------------
//                                      MASTER SCENE TOPOLOGY COMPILER
//------------------------------------------------------------------------------------------------------------------------

export function buildCivilSceneGeometry(sceneSpec)
{
    const acc = new QuadAccumulator();
    const spans = sceneSpec.spans || [];

    // 1. Sample every visible spline alignment
    const sampledSpans = spans.map((spec) => ({
        spec,
        alignment: sampleSplineAlignment(spec),
        trimIntervals: [],
    }));

    // 2. Analyze crossings -> same-grade Merged Quad Junctions vs grade-separated Bridge Flyovers
    const { mergedJunctions, flyoverClearanceZones } = analyzeNetworkCrossings(sampledSpans);

    // 3. Build Terrain + River Gorge first so we get accurate groundZ function for piers
    const terrainHeightAtXY = sceneSpec.terrainEnabled !== false
        ? buildTerrainValleyRiver(acc, sampledSpans, sceneSpec)
        : () => 0.0;

    // 4. Construct Merged All-Quad Junction Patches (records trimIntervals onto each participating span!)
    const builtJunctions = [];
    for (const jn of mergedJunctions)
    {
        const res = buildMergedJunctionTopology(acc, jn, sampledSpans, 4);
        if (res) builtJunctions.push(res);
    }

    // 5. Extrude trimmed Road & Bridge Deck Ribbons + Superstructures + Collision-Aware Support Piers
    for (let sIdx = 0; sIdx < sampledSpans.length; sIdx++)
    {
        const span = sampledSpans[sIdx];
        if (!span.spec.visible || span.alignment.samples.length < 2) continue;

        const segments = splitIntervalByTrims(span.alignment.totalLengthM, span.trimIntervals);
        for (const seg of segments)
        {
            buildRoadRibbonSegment(acc, span, seg.sStart, seg.sEnd, seg.trimStart, seg.trimEnd, 4);
        }

        buildBridgeSuperstructure(acc, span, terrainHeightAtXY, flyoverClearanceZones, sIdx);
    }

    const gpu = acc.buildGpuBuffers();
    return {
        gpu,
        sampledSpans,
        builtJunctions,
        flyoverClearanceZones,
        exportObj: () => acc.exportObjString(),
    };
}
