/*============================================================================================================================================
                                                LEVEL1BRIDGEGEOMETRY.JS
============================================================================================================================================*/
// 100% Procedural Giant Suspension Bridge, Articulated Truss-Deck Bays, Coastal Terrain, Tunnel, Foliage, Vehicles & Planes.

export const MatAsphalt          = 0;
export const MatTowerSteel       = 1;
export const MatCableSteel       = 2;
export const MatConcrete         = 3;
export const MatTrussSteel       = 4;
export const MatWater            = 5;
export const MatCliffGrass       = 6;
export const MatCliffRock        = 7;
export const MatFoliageLeaf      = 8;
export const MatFoliageBark      = 9;
export const MatLampGlow         = 10;
export const MatSignGreen        = 11;
export const MatVehiclePaint     = 12;
export const MatVehicleGlass     = 13;
export const MatHeadlightGlow    = 14;
export const MatTaillightGlow    = 15;
export const MatPlaneMetal       = 16;
export const MatPlaneTracer      = 17;
export const MatTunnelConcrete   = 18;

// Bridge Engineering Constants (1,280m Total Crossing, 520m Main Span, 158m Tall Towers, Double-Deck)
export const BridgeSpec = {
    xMin: -640.0,
    xMax:  640.0,
    anchorageX: 420.0,
    towerX: 260.0,
    deckHalfWidth: 11.4,       // Top Deck: 22.8m roadway width (6 lanes + shoulders + median)
    bottomHalfWidth: 9.4,      // Bottom Deck: 18.8m roadway width (4 lanes inside stiffening truss)
    bottomDeckDrop: 6.8,       // Vertical separation between Top Deck and Bottom Deck (5.6m+ clear headroom)
    walkwayOut: 14.0,          // Cantilevered outer walkways at +/- 14.0m
    trussY: 11.9,              // Main stiffening truss planes at +/- 11.9m
    trussDepth: 7.4,           // 7.4m deep Double-Deck Warren stiffening truss
    towerBaseZ: -24.0,         // Caisson footing depth
    towerTopZ: 134.0,          // Tower saddle apex (+134m above water)
    cableSpanSagZ: 49.0,       // Main cable mid-span lowest point
    anchorageCableZ: 34.0,     // Cable splay elevation at anchorages
    bayCount: 32,              // 32 articulated suspended deck bays (-420m .. +420m, 26.25m each)
    bayLength: 26.25,
    suspenderStep: 13.125,     // Twin suspenders every 13.125m (2 per bay)
};

export function evalDeckElevationZ(x)
{
    const ax = Math.abs(x);
    if (ax <= BridgeSpec.anchorageX)
    {
        // Graceful vertical camber peaking at +44.0m mid-span, +34.5m at anchorages
        const u = ax / BridgeSpec.anchorageX;
        return 34.5 + 9.5 * Math.cos(u * Math.PI * 0.5);
    }
    // Approach viaducts descend gently to coastal headlands (+28.0m)
    const t = Math.min(1.0, (ax - BridgeSpec.anchorageX) / 220.0);
    const smooth = t * t * (3.0 - 2.0 * t);
    return 34.5 - 6.5 * smooth;
}

export function evalBottomDeckElevationZ(x)
{
    return evalDeckElevationZ(x) - BridgeSpec.bottomDeckDrop;
}

export function evalDeckSlopeDx(x)
{
    const eps = 0.5;
    return (evalDeckElevationZ(x + eps) - evalDeckElevationZ(x - eps)) / (2.0 * eps);
}

export function evalMainCableZ(x)
{
    const ax = Math.abs(x);
    const tX = BridgeSpec.towerX;
    const aX = BridgeSpec.anchorageX;
    const topZ = BridgeSpec.towerTopZ - 1.8;
    const midZ = BridgeSpec.cableSpanSagZ;
    const ancZ = BridgeSpec.anchorageCableZ;

    if (ax <= tX)
    {
        // Classic parabolic catenary across 520m main span
        const u = ax / tX;
        return midZ + (topZ - midZ) * (u * u);
    }
    // Side spans drop from tower saddle toward anchorage splay with subtle catenary sag
    const u = Math.min(1.0, (ax - tX) / (aX - tX));
    const lin = topZ * (1.0 - u) + ancZ * u;
    const sideSag = 5.5 * Math.sin(u * Math.PI);
    return lin - sideSag;
}

export function evalBayIndexAtX(x)
{
    if (x < -BridgeSpec.anchorageX || x >= BridgeSpec.anchorageX) return 0; // static slot 0
    const idx = Math.floor((x + BridgeSpec.anchorageX) / BridgeSpec.bayLength);
    return Math.max(1, Math.min(BridgeSpec.bayCount, idx + 1)); // slots 1..32
}

// Inline Physical Inter-Deck Transfer Ramps (Boolean-Cutout Trench directly on the main roadway path at y = +/- 2.675m!)
export const RampCutInnerY = 0.70;
export const RampCutOuterY = 4.65;
export const RampLaneCenterY = 2.675;

export const BridgeTransferRamps = [
    { id: "west-eb-up",   xStart: -210.0, xEnd: -131.25, dir:  1, ySign: -1, fromDeck: "bottom", toDeck: "top",    baySlots: [9, 10, 11] },
    { id: "west-wb-down", xStart: -131.25, xEnd: -210.0, dir: -1, ySign:  1, fromDeck: "top",    toDeck: "bottom", baySlots: [11, 10, 9] },
    { id: "east-eb-down", xStart:  131.25, xEnd:  210.0, dir:  1, ySign: -1, fromDeck: "top",    toDeck: "bottom", baySlots: [22, 23, 24] },
    { id: "east-wb-up",   xStart:  210.0, xEnd:  131.25, dir: -1, ySign:  1, fromDeck: "bottom", toDeck: "top",    baySlots: [24, 23, 22] },
];

function smoothstep01(t)
{
    const c = Math.max(0.0, Math.min(1.0, t));
    return c * c * (3.0 - 2.0 * c);
}

export function evalTransferRampPoint(ramp, u)
{
    const cu = Math.max(0.0, Math.min(1.0, u));
    const x = ramp.xStart + (ramp.xEnd - ramp.xStart) * cu;
    const y = ramp.ySign * RampLaneCenterY;
    const zFrom = ramp.fromDeck === "bottom" ? evalBottomDeckElevationZ(x) : evalDeckElevationZ(x);
    const zTo = ramp.toDeck === "bottom" ? evalBottomDeckElevationZ(x) : evalDeckElevationZ(x);
    const tElev = smoothstep01(cu);
    const z = zFrom * (1.0 - tElev) + zTo * tElev;
    return { x, y, z };
}

// Vector math helpers
function vAdd(a, b) { return [a[0] + b[0], a[1] + b[1], a[2] + b[2]]; }
function vSub(a, b) { return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]; }
function vScale(v, s) { return [v[0] * s, v[1] * s, v[2] * s]; }
function vCross(a, b) { return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]; }
function vLen(v) { return Math.hypot(v[0], v[1], v[2]); }
function vNorm(v) { const l = vLen(v); return l > 1e-8 ? [v[0] / l, v[1] / l, v[2] / l] : [0, 0, 1]; }

// Deterministic PRNG for procedural variation (foliage, rocks, windows, rust)
function mulberry32(seed)
{
    let t = seed >>> 0;
    return function () {
        t += 0x6D2B79F5;
        let r = Math.imul(t ^ (t >>> 15), 1 | t);
        r ^= r + Math.imul(r ^ (r >>> 7), 61 | r);
        return ((r ^ (r >>> 14)) >>> 0) / 4294967296;
    };
}

//------------------------------------------------------------------------------------------------------------------------
//                                      STRIDED GPU MESH ACCUMULATOR (WITH BAY TRANSFORM SLOT)
//------------------------------------------------------------------------------------------------------------------------
// Vertex layout (16 floats = 64 bytes):
//   pos[3], normal[3], uv[2], matId(1), baySlot(1), color[3], extra[3] (halfW, crackSeed, foliageMask)

export class BridgeMeshBuilder
{
    constructor()
    {
        this.verts = [];
        this.indices = [];
        this.vCount = 0;
        this.triCount = 0;
    }

    pushVertex(pos, normal, uv, matId, baySlot, color, extra = [11.4, 0.0, 0.0])
    {
        const idx = this.vCount++;
        this.verts.push(
            pos[0], pos[1], pos[2],
            normal[0], normal[1], normal[2],
            uv[0], uv[1],
            matId, baySlot,
            color[0], color[1], color[2],
            extra[0], extra[1], extra[2]
        );
        return idx;
    }

    addQuad(p0, p1, p2, p3, uv0, uv1, uv2, uv3, matId, baySlot, color, extra = [11.4, 0.0, 0.0], smoothN = null)
    {
        const e1 = vSub(p1, p0);
        const e2 = vSub(p3, p0);
        const c = vCross(e1, e2);
        const l = vLen(c);
        if (l < 1e-7) return;
        const n = vScale(c, 1.0 / l);

        const i0 = this.pushVertex(p0, smoothN ? smoothN[0] : n, uv0, matId, baySlot, color, extra);
        const i1 = this.pushVertex(p1, smoothN ? smoothN[1] : n, uv1, matId, baySlot, color, extra);
        const i2 = this.pushVertex(p2, smoothN ? smoothN[2] : n, uv2, matId, baySlot, color, extra);
        const i3 = this.pushVertex(p3, smoothN ? smoothN[3] : n, uv3, matId, baySlot, color, extra);
        this.indices.push(i0, i1, i2, i0, i2, i3);
        this.triCount += 2;
    }

    addTri(p0, p1, p2, uv0, uv1, uv2, matId, baySlot, color, extra = [11.4, 0.0, 0.0])
    {
        const n = vNorm(vCross(vSub(p1, p0), vSub(p2, p0)));
        const i0 = this.pushVertex(p0, n, uv0, matId, baySlot, color, extra);
        const i1 = this.pushVertex(p1, n, uv1, matId, baySlot, color, extra);
        const i2 = this.pushVertex(p2, n, uv2, matId, baySlot, color, extra);
        this.indices.push(i0, i1, i2);
        this.triCount += 1;
    }

    addBox(center, hx, hy, hz, matId, baySlot, color, axisX = [1, 0, 0], axisY = [0, 1, 0], axisZ = [0, 0, 1], extra = [11.4, 0.0, 0.0])
    {
        const pt = (sx, sy, sz) => [
            center[0] + axisX[0] * sx * hx + axisY[0] * sy * hy + axisZ[0] * sz * hz,
            center[1] + axisX[1] * sx * hx + axisY[1] * sy * hy + axisZ[1] * sz * hz,
            center[2] + axisX[2] * sx * hx + axisY[2] * sy * hy + axisZ[2] * sz * hz,
        ];
        const v000 = pt(-1, -1, -1), v100 = pt(1, -1, -1), v110 = pt(1, 1, -1), v010 = pt(-1, 1, -1);
        const v001 = pt(-1, -1,  1), v101 = pt(1, -1,  1), v111 = pt(1, 1,  1), v011 = pt(-1, 1,  1);

        this.addQuad(v001, v101, v111, v011, [0, 0], [1, 0], [1, 1], [0, 1], matId, baySlot, color, extra); // +Z
        this.addQuad(v010, v110, v100, v000, [0, 0], [1, 0], [1, 1], [0, 1], matId, baySlot, color, extra); // -Z
        this.addQuad(v100, v110, v111, v101, [0, 0], [1, 0], [1, 1], [0, 1], matId, baySlot, color, extra); // +X
        this.addQuad(v010, v000, v001, v011, [0, 0], [1, 0], [1, 1], [0, 1], matId, baySlot, color, extra); // -X
        this.addQuad(v011, v111, v110, v010, [0, 0], [1, 0], [1, 1], [0, 1], matId, baySlot, color, extra); // +Y
        this.addQuad(v000, v100, v101, v001, [0, 0], [1, 0], [1, 1], [0, 1], matId, baySlot, color, extra); // -Y
    }

    addPrismTube(aPos, bPos, radA, radB, sides, matId, baySlot, color, extra = [11.4, 0.0, 0.0])
    {
        const axis = vSub(bPos, aPos);
        const len = vLen(axis);
        if (len < 1e-4) return;
        const fwd = vScale(axis, 1.0 / len);
        let right = vCross(fwd, [0, 0, 1]);
        if (vLen(right) < 1e-4) right = [1, 0, 0];
        right = vNorm(right);
        const up = vNorm(vCross(right, fwd));

        const rA = [], rB = [], rN = [];
        for (let s = 0; s < sides; s++)
        {
            const ang = (s / sides) * Math.PI * 2.0 + (sides === 4 ? Math.PI * 0.25 : 0.0);
            const ca = Math.cos(ang), sa = Math.sin(ang);
            const dir = vAdd(vScale(right, ca), vScale(up, sa));
            rA.push(vAdd(aPos, vScale(dir, radA)));
            rB.push(vAdd(bPos, vScale(dir, radB)));
            rN.push(dir);
        }

        for (let s = 0; s < sides; s++)
        {
            const sn = (s + 1) % sides;
            const smooth = sides >= 6 ? [rN[s], rN[sn], rN[sn], rN[s]] : null;
            this.addQuad(
                rA[s], rA[sn], rB[sn], rB[s],
                [0, s / sides], [0, (s + 1) / sides], [len, (s + 1) / sides], [len, s / sides],
                matId, baySlot, color, extra, smooth
            );
        }
    }

    buildGpuBuffers()
    {
        const useU32 = this.vCount > 65535;
        return {
            vertexData: new Float32Array(this.verts),
            indices: useU32 ? new Uint32Array(this.indices) : new Uint16Array(this.indices),
            indexFormat: useU32 ? "uint32" : "uint16",
            vertexCount: this.vCount,
            triangleCount: this.triCount,
        };
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                          1) ART-DECO CELLULAR STEEL SUSPENSION TOWERS + CAISSON PIERS
//------------------------------------------------------------------------------------------------------------------------

function buildSuspensionTower(mb, towerX, towerSlot)
{
    const towerRed = [0.76, 0.24, 0.16];
    const towerDarkRed = [0.58, 0.17, 0.11];
    const concCol = [0.60, 0.61, 0.63];
    const caissonDark = [0.40, 0.42, 0.44];
    const steelDark = [0.24, 0.26, 0.29];
    const legY = BridgeSpec.trussY + 1.05; // 12.95m lateral center of tower shafts
    const deckZ = evalDeckElevationZ(towerX);

    // 1) Massive Marine Concrete Fender Caisson Pier with Icebreaker Cutwaters
    mb.addBox([towerX, 0.0, -7.0], 11.5, 22.0, 17.0, MatConcrete, 0, caissonDark);
    // Pointed upstream/downstream marine cutwater noses (+/- Y)
    for (const ySign of [-1, 1])
    {
        const baseY = ySign * 22.0;
        const tipY = ySign * 28.5;
        const zBot = -24.0;
        const zTop = 9.5;
        const pBL = [towerX - 11.5, baseY, zBot], pBR = [towerX + 11.5, baseY, zBot];
        const pTL = [towerX - 11.5, baseY, zTop], pTR = [towerX + 11.5, baseY, zTop];
        const pTipB = [towerX, tipY, zBot], pTipT = [towerX, tipY, zTop];
        if (ySign > 0)
        {
            mb.addQuad(pBL, pTipB, pTipT, pTL, [0, 0], [1, 0], [1, 1], [0, 1], MatConcrete, 0, concCol);
            mb.addQuad(pTipB, pBR, pTR, pTipT, [0, 0], [1, 0], [1, 1], [0, 1], MatConcrete, 0, concCol);
            mb.addTri(pTL, pTipT, pTR, [0, 0], [0.5, 1], [1, 0], MatConcrete, 0, concCol);
        }
        else
        {
            mb.addQuad(pTipB, pBL, pTL, pTipT, [0, 0], [1, 0], [1, 1], [0, 1], MatConcrete, 0, concCol);
            mb.addQuad(pBR, pTipB, pTipT, pTR, [0, 0], [1, 0], [1, 1], [0, 1], MatConcrete, 0, concCol);
            mb.addTri(pTipT, pTL, pTR, [0.5, 1], [0, 0], [1, 0], MatConcrete, 0, concCol);
        }
    }
    // Pier pedestals under the two steel shafts
    for (const sgn of [-1, 1])
    {
        mb.addBox([towerX, sgn * legY, 10.5], 6.4, 5.2, 2.0, MatConcrete, 0, concCol);
        // Marine red/green warning beacon
        mb.addBox([towerX, sgn * 25.5, 10.4], 0.45, 0.45, 0.85, MatLampGlow, 0, [1.0, 0.45, 0.18]);
    }

    // 2) Twin Stepped Art-Deco Cellular Steel Tower Legs (z = 12.5m to 134.0m)
    const tiers = [
        { z0: 12.5,  z1: 42.0,  hx: 4.5, hy: 3.6 },
        { z0: 42.0,  z1: 74.0,  hx: 3.9, hy: 3.1 },
        { z0: 74.0,  z1: 105.0, hx: 3.3, hy: 2.65 },
        { z0: 105.0, z1: 132.5, hx: 2.75, hy: 2.25 },
    ];
    for (const sgn of [-1, 1])
    {
        const cy = sgn * legY;
        for (const t of tiers)
        {
            const cz = 0.5 * (t.z0 + t.z1);
            const hz = 0.5 * (t.z1 - t.z0);
            mb.addBox([towerX, cy, cz], t.hx, t.hy, hz, MatTowerSteel, towerSlot, towerRed);
            // Architectural recessed fluted buttress ribs on outer X/Y faces
            mb.addBox([towerX, cy, cz], t.hx + 0.35, t.hy * 0.42, hz * 0.96, MatTowerSteel, towerSlot, towerDarkRed);
            mb.addBox([towerX, cy, cz], t.hx * 0.44, t.hy + 0.35, hz * 0.96, MatTowerSteel, towerSlot, towerDarkRed);
            // Horizontal collar plate at each setback
            mb.addBox([towerX, cy, t.z1], t.hx + 0.45, t.hy + 0.45, 0.45, MatTowerSteel, towerSlot, towerDarkRed);
        }

        // Forged Cast-Steel Cable Saddle on Tower Apex
        mb.addBox([towerX, cy, 133.6], 3.2, 1.9, 1.35, MatTowerSteel, towerSlot, steelDark);
        // Aviation Obstruction Red Beacon on Top
        mb.addPrismTube([towerX, cy, 134.8], [towerX, cy, 137.8], 0.14, 0.08, 6, MatTowerSteel, towerSlot, steelDark);
        mb.addBox([towerX, cy, 138.1], 0.34, 0.34, 0.34, MatLampGlow, towerSlot, [1.0, 0.22, 0.16]);
    }

    // 3) 6 Articulated Portal Cross-Struts + Diagonal X-Lattice Bracing (clears BOTH Top & Bottom Decks!)
    const struts = [
        { z: 18.0,  h: 2.4, xBrace: true },
        { z: deckZ - 9.0, h: 2.5, xBrace: false }, // Lower bearing cross-girder beneath Bottom Deck!
        { z: 58.0,  h: 2.8, xBrace: true },
        { z: 82.0,  h: 2.5, xBrace: true },
        { z: 106.0, h: 2.3, xBrace: true },
        { z: 127.0, h: 2.8, xBrace: false },
    ];

    for (const st of struts)
    {
        const spanY = legY - 2.2;
        mb.addBox([towerX, 0.0, st.z], 2.5, spanY, st.h * 0.5, MatTowerSteel, towerSlot, towerRed);
        mb.addBox([towerX, 0.0, st.z + st.h * 0.48], 2.9, spanY, 0.35, MatTowerSteel, towerSlot, towerDarkRed);
        mb.addBox([towerX, 0.0, st.z - st.h * 0.48], 2.9, spanY, 0.35, MatTowerSteel, towerSlot, towerDarkRed);
    }

    // Diagonal X-bracing bays between upper struts (above deck clearance z > deckZ + 11m)
    const braceIntervals = [
        [59.5, 80.5],
        [83.5, 104.5],
        [107.5, 125.5],
    ];
    for (const [zLo, zHi] of braceIntervals)
    {
        const yL = -legY + 2.6;
        const yR =  legY - 2.6;
        mb.addPrismTube([towerX, yL, zLo], [towerX, yR, zHi], 0.42, 0.42, 4, MatTowerSteel, towerSlot, towerDarkRed);
        mb.addPrismTube([towerX, yR, zLo], [towerX, yL, zHi], 0.42, 0.42, 4, MatTowerSteel, towerSlot, towerDarkRed);
        mb.addPrismTube([towerX, 0.0, zLo], [towerX, 0.0, zHi], 0.38, 0.38, 4, MatTowerSteel, towerSlot, towerRed);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                  2) CONCRETE GRAVITY ANCHORAGES + APPROACH VIADUCTS
//------------------------------------------------------------------------------------------------------------------------

function buildAnchoragesViaducts(mb)
{
    const concCol = [0.62, 0.63, 0.64];
    const concDark = [0.46, 0.47, 0.49];
    const steelCol = [0.34, 0.37, 0.41];
    const bhw = BridgeSpec.bottomHalfWidth;

    for (const xSign of [-1, 1])
    {
        const ax = xSign * BridgeSpec.anchorageX;

        // Brutalist Twin-Portal Gravity Anchorage (clears Top Deck AND Bottom Deck through center gallery!)
        mb.addBox([ax + xSign * 14.0, 0.0, 8.0], 18.0, 17.5, 17.5, MatConcrete, 0, concDark); // Lower foundation plinth below z=25.5m
        for (const ySgn of [-1, 1])
        {
            // Flanking cable-anchorage buttress walls outside Bottom Deck (|y| > 9.8m)
            mb.addBox([ax + xSign * 14.0, ySgn * 14.6, 22.0], 18.0, 4.6, 13.0, MatConcrete, 0, concCol);
            mb.addBox([ax + xSign * 22.0, ySgn * 16.0, 18.0], 12.0, 4.8, 12.0, MatConcrete, 0, concDark);
            const cy = ySgn * (BridgeSpec.trussY + 1.05);
            mb.addBox([ax + xSign * 2.0, cy, BridgeSpec.anchorageCableZ - 1.5], 5.5, 2.8, 3.2, MatConcrete, 0, concDark);
        }

        // Double-Deck Approach Viaduct Spans (from +/-420m out to +/-640m)
        const xStart = xSign > 0 ? ax : BridgeSpec.xMin;
        const xEnd   = xSign > 0 ? BridgeSpec.xMax : ax;
        const stepX = 11.0;
        const steps = Math.round((xEnd - xStart) / stepX);
        const hw = BridgeSpec.deckHalfWidth;
        const wOut = BridgeSpec.walkwayOut;

        for (let i = 0; i < steps; i++)
        {
            const x0 = xStart + i * stepX;
            const x1 = x0 + stepX;
            const z0 = evalDeckElevationZ(x0);
            const z1 = evalDeckElevationZ(x1);
            const bz0 = z0 - BridgeSpec.bottomDeckDrop;
            const bz1 = z1 - BridgeSpec.bottomDeckDrop;

            // TOP DECK Roadway asphalt slab
            mb.addQuad(
                [x0, -hw, z0], [x1, -hw, z1], [x1, hw, z1], [x0, hw, z0],
                [x0, -hw], [x1, -hw], [x1, hw], [x0, hw],
                MatAsphalt, 0, [0.13, 0.135, 0.145], [hw, 0.0, 0.0]
            );

            // BOTTOM DECK 4-Lane Roadway asphalt slab
            mb.addQuad(
                [x0, -bhw, bz0], [x1, -bhw, bz1], [x1, bhw, bz1], [x0, bhw, bz0],
                [x0, -bhw], [x1, -bhw], [x1, bhw], [x0, bhw],
                MatAsphalt, 0, [0.12, 0.125, 0.135], [bhw, 0.0, 0.0]
            );
            // Bottom deck concrete soffit + center Jersey median + side safety walls
            mb.addBox([0.5 * (x0 + x1), 0.0, 0.5 * (bz0 + bz1) - 0.85], stepX * 0.5, bhw + 0.8, 0.80, MatConcrete, 0, concDark);
            mb.addBox([0.5 * (x0 + x1), 0.0, 0.5 * (bz0 + bz1) + 0.42], stepX * 0.5, 0.30, 0.42, MatConcrete, 0, concCol);
            for (const sgn of [-1, 1])
            {
                mb.addBox([0.5 * (x0 + x1), sgn * (bhw + 0.28), 0.5 * (bz0 + bz1) + 0.55], stepX * 0.5, 0.28, 0.55, MatConcrete, 0, concDark);
                // Structural columns linking Top & Bottom Approach Viaducts
                if (i % 2 === 0)
                {
                    mb.addBox([x0, sgn * (bhw + 0.65), 0.5 * (z0 + bz0)], 0.45, 0.45, BridgeSpec.bottomDeckDrop * 0.5, MatConcrete, 0, concCol);
                }
            }

            // Outer concrete curbs & sidewalks on Top Deck
            for (const sgn of [-1, 1])
            {
                const yIn = sgn * hw;
                const yOut = sgn * wOut;
                if (sgn < 0)
                {
                    mb.addQuad([x0, yOut, z0 + 0.18], [x1, yOut, z1 + 0.18], [x1, yIn, z1 + 0.18], [x0, yIn, z0 + 0.18], [0, 0], [1, 0], [1, 1], [0, 1], MatConcrete, 0, concCol);
                    mb.addQuad([x0, yIn, z0 + 0.18], [x1, yIn, z1 + 0.18], [x1, yIn, z1], [x0, yIn, z0], [0, 0], [1, 0], [1, 1], [0, 1], MatConcrete, 0, concCol);
                }
                else
                {
                    mb.addQuad([x0, yIn, z0 + 0.18], [x1, yIn, z1 + 0.18], [x1, yOut, z1 + 0.18], [x0, yOut, z0 + 0.18], [0, 0], [1, 0], [1, 1], [0, 1], MatConcrete, 0, concCol);
                    mb.addQuad([x0, yIn, z0], [x1, yIn, z1], [x1, yIn, z1 + 0.18], [x0, yIn, z0 + 0.18], [0, 0], [1, 0], [1, 1], [0, 1], MatConcrete, 0, concCol);
                }
                // Parapet walls
                mb.addBox([0.5 * (x0 + x1), sgn * (wOut - 0.25), 0.5 * (z0 + z1) + 0.65], stepX * 0.5, 0.24, 0.52, MatConcrete, 0, concDark);
            }
            // Top deck thin girder edge fascia
            mb.addBox([0.5 * (x0 + x1), 0.0, 0.5 * (z0 + z1) - 0.52], stepX * 0.5, hw + 0.2, 0.48, MatConcrete, 0, concDark);
            // Top Center Jersey barrier
            mb.addBox([0.5 * (x0 + x1), 0.0, 0.5 * (z0 + z1) + 0.45], stepX * 0.5, 0.34, 0.45, MatConcrete, 0, concCol);
        }

        // Approach Viaduct Concrete Hammerhead Piers (below Bottom Deck!)
        for (let px = xStart + 44.0; px <= xEnd - 30.0; px += 48.0)
        {
            if (Math.abs(Math.abs(px) - BridgeSpec.anchorageX) < 35.0) continue;
            const pz = evalBottomDeckElevationZ(px) - 1.6;
            const groundZ = 4.0;
            const h = pz - groundZ;
            if (h > 2.0)
            {
                mb.addBox([px, 0.0, groundZ + h * 0.5], 1.8, 3.8, h * 0.5, MatConcrete, 0, concDark);
                mb.addBox([px, 0.0, pz - 0.8], 2.1, 10.6, 0.85, MatConcrete, 0, concCol);
            }
        }

        // Approach Highway Lamps every 33m (Top + Bottom Ceiling Strips)
        for (let lx = xStart + 20.0; lx <= xEnd - 15.0; lx += 33.0)
        {
            const lz = evalDeckElevationZ(lx);
            for (const sgn of [-1, 1])
            {
                const ly = sgn * (wOut - 0.45);
                mb.addPrismTube([lx, ly, lz + 0.2], [lx, ly, lz + 7.4], 0.12, 0.08, 6, MatTrussSteel, 0, steelCol);
                mb.addPrismTube([lx, ly, lz + 7.4], [lx, ly - sgn * 2.6, lz + 7.9], 0.08, 0.06, 4, MatTrussSteel, 0, steelCol);
                mb.addBox([lx, ly - sgn * 2.7, lz + 7.82], 0.45, 0.24, 0.09, MatLampGlow, 0, [1.0, 0.90, 0.65]);
                // Bottom deck overhead gallery light
                mb.addBox([lx, sgn * 4.5, lz - 1.15], 1.6, 0.22, 0.08, MatLampGlow, 0, [1.0, 0.88, 0.60]);
            }
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                          3) CATENARY MAIN CABLES, CABLE BANDS & TWIN SUSPENDER ROPES
//------------------------------------------------------------------------------------------------------------------------

function buildMainCablesSuspenders(mb, randomSeedFn)
{
    const cableCol = [0.68, 0.69, 0.71];
    const bandCol = [0.76, 0.24, 0.16];
    const hangerCol = [0.78, 0.79, 0.82];
    const cableY = BridgeSpec.trussY + 1.05;

    // Main cables segmented along X so every hanger station aligns cleanly
    const xStep = BridgeSpec.suspenderStep; // 13.125m
    const totalSteps = Math.round((BridgeSpec.anchorageX * 2.0) / xStep);

    for (const ySgn of [-1, 1])
    {
        const cy = ySgn * cableY;
        for (let i = 0; i < totalSteps; i++)
        {
            const x0 = -BridgeSpec.anchorageX + i * xStep;
            const x1 = x0 + xStep;
            const z0 = evalMainCableZ(x0);
            const z1 = evalMainCableZ(x1);

            // Attach cable segment near tower top to tower slot if adjacent, else static slot 0
            mb.addPrismTube([x0, cy, z0], [x1, cy, z1], 0.62, 0.62, 10, MatCableSteel, 0, cableCol);

            // Safety hand-rope 1.15m above main cable for inspection crew
            mb.addPrismTube([x0, cy, z0 + 1.25], [x1, cy, z1 + 1.25], 0.06, 0.06, 4, MatCableSteel, 0, hangerCol);
        }

        // Forged Cable Bands + Twin Vertical Suspender Ropes per station
        for (let i = 1; i < totalSteps; i++)
        {
            const sx = -BridgeSpec.anchorageX + i * xStep;
            if (Math.abs(Math.abs(sx) - BridgeSpec.towerX) < 4.5) continue;

            const cZ = evalMainCableZ(sx);
            const dZ = evalDeckElevationZ(sx);
            if (cZ - dZ < 1.2) continue;

            // Assign each suspender to the deck bay slot directly underneath it so if a bay drops, its suspenders react!
            const baySlot = evalBayIndexAtX(sx);

            // Forged steel cable-band clamp
            mb.addBox([sx, cy, cZ], 0.55, 0.74, 0.78, MatTowerSteel, 0, bandCol);
            // Hand-rope stanchion post
            mb.addPrismTube([sx, cy, cZ + 0.5], [sx, cy, cZ + 1.30], 0.05, 0.05, 4, MatCableSteel, 0, hangerCol);

            // Twin vertical wire-rope hangers anchoring into top chord of truss
            const trussTopZ = dZ + 0.35;
            const hangerTopZ = cZ - 0.55;
            if (hangerTopZ > trussTopZ + 0.4)
            {
                const crackJitter = (randomSeedFn() - 0.5) * 0.04;
                mb.addPrismTube([sx - 0.24, cy + crackJitter, hangerTopZ], [sx - 0.24, cy, trussTopZ], 0.085, 0.085, 6, MatCableSteel, baySlot, hangerCol);
                mb.addPrismTube([sx + 0.24, cy - crackJitter, hangerTopZ], [sx + 0.24, cy, trussTopZ], 0.085, 0.085, 6, MatCableSteel, baySlot, hangerCol);
            }
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                  4) ARTICULATED 32-BAY WARREN STIFFENING TRUSS, 6-LANE DECK, GANTRIES & WALKWAYS
//------------------------------------------------------------------------------------------------------------------------

function buildHighwayGantrySign(mb, xPos, baySlot, signTitleIdx)
{
    const zDeck = evalDeckElevationZ(xPos);
    const steelCol = [0.46, 0.48, 0.52];
    const greenBoard = [0.08, 0.42, 0.22];
    const whiteTrim = [0.90, 0.91, 0.92];
    const spanY = BridgeSpec.deckHalfWidth + 0.35;
    const beamZ = zDeck + 7.4;

    // Two outer tubular gantry legs + overhead lattice truss bridge
    mb.addPrismTube([xPos, -spanY, zDeck], [xPos, -spanY, beamZ + 0.6], 0.24, 0.20, 6, MatTrussSteel, baySlot, steelCol);
    mb.addPrismTube([xPos,  spanY, zDeck], [xPos,  spanY, beamZ + 0.6], 0.24, 0.20, 6, MatTrussSteel, baySlot, steelCol);
    mb.addBox([xPos, 0.0, beamZ + 0.45], 0.28, spanY, 0.14, MatTrussSteel, baySlot, steelCol);
    mb.addBox([xPos, 0.0, beamZ - 0.45], 0.28, spanY, 0.14, MatTrussSteel, baySlot, steelCol);

    // Overhead highway directional sign boards (both directions!)
    for (const boardY of [-5.8, 5.8])
    {
        mb.addBox([xPos - 0.32, boardY, beamZ], 0.08, 4.4, 1.35, MatSignGreen, baySlot, greenBoard, [1, 0, 0], [0, 1, 0], [0, 0, 1], [signTitleIdx, 0, 0]);
        mb.addBox([xPos + 0.32, boardY, beamZ], 0.08, 4.4, 1.35, MatSignGreen, baySlot, greenBoard, [1, 0, 0], [0, 1, 0], [0, 0, 1], [signTitleIdx, 0, 0]);
        mb.addBox([xPos, boardY, beamZ + 1.40], 0.35, 4.48, 0.06, MatSignGreen, baySlot, whiteTrim);
        mb.addBox([xPos, boardY, beamZ - 1.40], 0.35, 4.48, 0.06, MatSignGreen, baySlot, whiteTrim);
    }
}

function buildArticulatedDeckBays(mb, faultedBaySet)
{
    const trussCol = [0.72, 0.24, 0.17];
    const trussDark = [0.46, 0.16, 0.12];
    const steelUnder = [0.28, 0.31, 0.35];
    const concCol = [0.64, 0.65, 0.66];
    const jointSteel = [0.38, 0.40, 0.44];
    const hw = BridgeSpec.deckHalfWidth;
    const bhw = BridgeSpec.bottomHalfWidth;
    const bDrop = BridgeSpec.bottomDeckDrop;
    const tY = BridgeSpec.trussY;
    const wOut = BridgeSpec.walkwayOut;
    const tDepth = BridgeSpec.trussDepth;

    for (let b = 0; b < BridgeSpec.bayCount; b++)
    {
        const baySlot = b + 1;
        const xStart = -BridgeSpec.anchorageX + b * BridgeSpec.bayLength;
        const isFaulted = faultedBaySet.has(baySlot) ? 1.0 : 0.0;
        const extraTop = [hw, b * 1.37, isFaulted];
        const extraBot = [bhw, b * 1.37 + 0.5, isFaulted];

        // Boolean-Cutout Inline Ramp Bays: West (b=8..10 -> -210..-131.25) & East (b=21..23 -> +131.25..+210)
        const isRampBay = (b >= 8 && b <= 10) || (b >= 21 && b <= 23);

        // Transverse steel finger-plate expansion joint at each 26.25m bay boundary
        const jz = evalDeckElevationZ(xStart);
        mb.addBox([xStart, 0.0, jz + 0.02], 0.22, hw - 0.1, 0.04, MatTrussSteel, baySlot, jointSteel);
        mb.addBox([xStart, 0.0, jz - bDrop + 0.02], 0.22, bhw - 0.1, 0.04, MatTrussSteel, baySlot, jointSteel);

        // 4 longitudinal sub-segments per 26.25m bay for smooth camber & crisp Warren truss joints
        const subN = 4;
        const subLen = BridgeSpec.bayLength / subN;

        for (let s = 0; s < subN; s++)
        {
            const x0 = xStart + s * subLen;
            const x1 = x0 + subLen;
            const z0 = evalDeckElevationZ(x0);
            const z1 = evalDeckElevationZ(x1);
            const zMid = 0.5 * (z0 + z1);
            const bz0 = z0 - bDrop;
            const bz1 = z1 - bDrop;
            const bzMid = zMid - bDrop;
            const xMid = 0.5 * (x0 + x1);

            // 1A) TOP DECK 6-Lane Divided Asphalt Roadway (Boolean-split around inline ramp trenches!)
            if (!isRampBay)
            {
                mb.addQuad(
                    [x0, -hw, z0], [x1, -hw, z1], [x1, hw, z1], [x0, hw, z0],
                    [x0, -hw], [x1, -hw], [x1, hw], [x0, hw],
                    MatAsphalt, baySlot, [0.125, 0.13, 0.14], extraTop
                );
            }
            else
            {
                // Outer Eastbound carriageway [-hw, -4.72], Center median spine [-0.66, +0.66], Outer Westbound carriageway [+4.72, +hw]
                const cutOut = RampCutOuterY + 0.07; // 4.72m
                const cutIn  = RampCutInnerY - 0.04; // 0.66m
                mb.addQuad([x0, -hw, z0], [x1, -hw, z1], [x1, -cutOut, z1], [x0, -cutOut, z0], [x0, -hw], [x1, -hw], [x1, -cutOut], [x0, -cutOut], MatAsphalt, baySlot, [0.125, 0.13, 0.14], extraTop);
                mb.addQuad([x0, -cutIn, z0], [x1, -cutIn, z1], [x1, cutIn, z1], [x0, cutIn, z0], [x0, -cutIn], [x1, -cutIn], [x1, cutIn], [x0, cutIn], MatConcrete, baySlot, concCol, extraTop);
                mb.addQuad([x0, cutOut, z0], [x1, cutOut, z1], [x1, hw, z1], [x0, hw, z0], [x0, cutOut], [x1, cutOut], [x1, hw], [x0, hw], MatAsphalt, baySlot, [0.125, 0.13, 0.14], extraTop);
                // Parapet safety walls along the Boolean trench edges (separating Top-Deck through lanes from ramp opening)
                mb.addBox([xMid, -cutOut - 0.12, zMid + 0.44], subLen * 0.5, 0.16, 0.44, MatConcrete, baySlot, concCol, [1, 0, 0], [0, 1, 0], [0, 0, 1], extraTop);
                mb.addBox([xMid,  cutOut + 0.12, zMid + 0.44], subLen * 0.5, 0.16, 0.44, MatConcrete, baySlot, concCol, [1, 0, 0], [0, 1, 0], [0, 0, 1], extraTop);
            }

            // 1B) BOTTOM DECK 4-Lane Divided Steel-Gallery Roadway Quad Strip
            mb.addQuad(
                [x0, -bhw, bz0], [x1, -bhw, bz1], [x1, bhw, bz1], [x0, bhw, bz0],
                [x0, -bhw], [x1, -bhw], [x1, bhw], [x0, bhw],
                MatAsphalt, baySlot, [0.115, 0.12, 0.13], extraBot
            );
            // Bottom deck steel soffit pan & lower center Jersey barrier
            mb.addBox([xMid, 0.0, bzMid - 0.38], subLen * 0.5, bhw + 0.4, 0.34, MatTrussSteel, baySlot, steelUnder);
            mb.addBox([xMid, 0.0, bzMid + 0.40], subLen * 0.5, 0.30, 0.40, MatConcrete, baySlot, concCol, [1, 0, 0], [0, 1, 0], [0, 0, 1], extraBot);

            // 2) Top Deck Raised Jersey Center Median + Glare-Screen Fins
            mb.addBox([xMid, 0.0, zMid + 0.45], subLen * 0.5, 0.36, 0.45, MatConcrete, baySlot, concCol, [1, 0, 0], [0, 1, 0], [0, 0, 1], extraTop);
            if (s % 2 === 0)
            {
                mb.addBox([xMid, 0.0, zMid + 1.05], 0.45, 0.06, 0.24, MatTrussSteel, baySlot, steelUnder);
            }

            // 3) Transverse Floor Beams (Boolean-trimmed around inline ramp trenches!) + Lower Wind X-Bracing
            if (!isRampBay)
            {
                mb.addBox([x0, 0.0, z0 - 0.52], 0.28, tY + 0.3, 0.46, MatTrussSteel, baySlot, steelUnder);
            }
            else
            {
                const beamOuterW = (tY + 0.3 - 4.72) * 0.5;
                const beamOuterY = 4.72 + beamOuterW;
                mb.addBox([x0, -beamOuterY, z0 - 0.52], 0.28, beamOuterW, 0.46, MatTrussSteel, baySlot, steelUnder);
                mb.addBox([x0,  beamOuterY, z0 - 0.52], 0.28, beamOuterW, 0.46, MatTrussSteel, baySlot, steelUnder);
                mb.addBox([x0, 0.0, z0 - 0.52], 0.28, 0.65, 0.46, MatTrussSteel, baySlot, steelUnder);
            }
            mb.addBox([x0, 0.0, z0 - tDepth], 0.24, tY, 0.26, MatTrussSteel, baySlot, trussDark);
            mb.addPrismTube([x0, -tY, z0 - tDepth], [x1,  tY, z1 - tDepth], 0.14, 0.14, 4, MatTrussSteel, baySlot, steelUnder);
            mb.addPrismTube([x0,  tY, z0 - tDepth], [x1, -tY, z1 - tDepth], 0.14, 0.14, 4, MatTrussSteel, baySlot, steelUnder);

            // 4) Left & Right 7.4m-Deep Double-Deck Warren Stiffening Trusses + Sidewalks + Guardrails + Aerodynamic Fairings
            for (const ySgn of [-1, 1])
            {
                const ty = ySgn * tY;
                const yIn = ySgn * hw;
                const yOut = ySgn * wOut;

                // Top & bottom stiffening truss chords
                mb.addPrismTube([x0, ty, z0 + 0.15], [x1, ty, z1 + 0.15], 0.28, 0.28, 4, MatTrussSteel, baySlot, trussCol);
                mb.addPrismTube([x0, ty, z0 - tDepth], [x1, ty, z1 - tDepth], 0.28, 0.28, 4, MatTrussSteel, baySlot, trussDark);
                // Vertical post + Warren diagonal web strut + riveted gusset node plates
                mb.addPrismTube([x0, ty, z0 - tDepth], [x0, ty, z0 + 0.15], 0.18, 0.18, 4, MatTrussSteel, baySlot, trussCol);
                mb.addBox([x0, ty, z0 + 0.15], 0.48, 0.34, 0.36, MatTrussSteel, baySlot, trussDark);
                mb.addBox([x0, ty, z0 - tDepth], 0.48, 0.34, 0.36, MatTrussSteel, baySlot, trussDark);
                if (s % 2 === 0)
                {
                    mb.addPrismTube([x0, ty, z0 - tDepth], [x1, ty, z1 + 0.15], 0.19, 0.19, 4, MatTrussSteel, baySlot, trussCol);
                }
                else
                {
                    mb.addPrismTube([x0, ty, z0 + 0.15], [x1, ty, z1 - tDepth], 0.19, 0.19, 4, MatTrussSteel, baySlot, trussCol);
                }

                // Bottom deck inner steel crash guardrail + walkway lip
                mb.addBox([xMid, ySgn * (bhw + 0.25), bzMid + 0.48], subLen * 0.5, 0.22, 0.48, MatTrussSteel, baySlot, steelUnder);
                mb.addBox([xMid, ySgn * (bhw + 1.10), bzMid - 0.18], subLen * 0.5, 1.05, 0.18, MatTrussSteel, baySlot, trussDark);

                // Top deck curb + Cantilevered outer pedestrian walkway
                mb.addBox([xMid, yIn + ySgn * 0.22, zMid + 0.42], subLen * 0.5, 0.22, 0.42, MatConcrete, baySlot, concCol);
                if (ySgn < 0)
                {
                    mb.addQuad([x0, yOut, z0 + 0.12], [x1, yOut, z1 + 0.12], [x1, ty - 0.25, z1 + 0.12], [x0, ty - 0.25, z0 + 0.12], [0, 0], [1, 0], [1, 1], [0, 1], MatConcrete, baySlot, [0.56, 0.57, 0.59], extraTop);
                }
                else
                {
                    mb.addQuad([x0, ty + 0.25, z0 + 0.12], [x1, ty + 0.25, z1 + 0.12], [x1, yOut, z1 + 0.12], [x0, yOut, z0 + 0.12], [0, 0], [1, 0], [1, 1], [0, 1], MatConcrete, baySlot, [0.56, 0.57, 0.59], extraTop);
                }
                mb.addPrismTube([x0, ty, z0 - 1.4], [x0, yOut - ySgn * 0.15, z0 + 0.08], 0.11, 0.09, 4, MatTrussSteel, baySlot, steelUnder);
                mb.addPrismTube([x0, yOut, z0 + 1.25], [x1, yOut, z1 + 1.25], 0.07, 0.07, 4, MatTrussSteel, baySlot, trussCol);
                mb.addPrismTube([x0, yOut, z0 + 0.65], [x1, yOut, z1 + 0.65], 0.045, 0.045, 4, MatTrussSteel, baySlot, trussDark);
                mb.addPrismTube([x0, yOut, z0 + 0.12], [x0, yOut, z0 + 1.28], 0.055, 0.055, 4, MatTrussSteel, baySlot, trussCol);
            }
        }

        // Top Deck Highway Cobra-Head Streetlamps + Bottom Deck Ceiling Strip Lights every bay (26.25m)
        const lampX = xStart + BridgeSpec.bayLength * 0.5;
        const lampZ = evalDeckElevationZ(lampX);
        for (const ySgn of [-1, 1])
        {
            const ly = ySgn * (BridgeSpec.trussY + 0.55);
            mb.addPrismTube([lampX, ly, lampZ + 0.2], [lampX, ly, lampZ + 7.6], 0.12, 0.08, 6, MatTrussSteel, baySlot, steelUnder);
            mb.addPrismTube([lampX, ly, lampZ + 7.6], [lampX, ly - ySgn * 2.7, lampZ + 8.1], 0.08, 0.06, 4, MatTrussSteel, baySlot, steelUnder);
            mb.addBox([lampX, ly - ySgn * 2.8, lampZ + 8.02], 0.45, 0.24, 0.09, MatLampGlow, baySlot, [1.0, 0.90, 0.65]);

            // Bottom deck overhead ceiling fixtures (placed over continuous outer lane & outside ramp cutouts)
            const botLampY = isRampBay ? ySgn * 6.8 : ySgn * 4.5;
            mb.addBox([lampX, botLampY, lampZ - 1.12], 1.8, 0.24, 0.09, MatLampGlow, baySlot, [1.0, 0.88, 0.60]);
        }

        // Overhead Highway Directional Sign Gantries at key bays
        if (b === 3 || b === 15 || b === 28)
        {
            buildHighwayGantrySign(mb, xStart + 13.0, baySlot, b);
        }
    }
}

function buildTransferRamps(mb)
{
    const trussCol = [0.72, 0.24, 0.17];
    const steelCol = [0.28, 0.31, 0.35];
    const concCol  = [0.60, 0.62, 0.64];
    const cyanGlow = [0.16, 0.90, 1.00];
    const amberGlow = [1.0, 0.68, 0.12];
    const rampHalfW = 1.92;
    const segs = 24;

    for (const ramp of BridgeTransferRamps)
    {
        for (let i = 0; i < segs; i++)
        {
            const u0 = i / segs;
            const u1 = (i + 1) / segs;
            const p0 = evalTransferRampPoint(ramp, u0);
            const p1 = evalTransferRampPoint(ramp, u1);
            const baySlot = evalBayIndexAtX(0.5 * (p0.x + p1.x));

            const l0 = [p0.x, p0.y - rampHalfW, p0.z + 0.06];
            const r0 = [p0.x, p0.y + rampHalfW, p0.z + 0.06];
            const l1 = [p1.x, p1.y - rampHalfW, p1.z + 0.06];
            const r1 = [p1.x, p1.y + rampHalfW, p1.z + 0.06];

            if (ramp.dir > 0)
            {
                mb.addQuad(l0, l1, r1, r0, [p0.x, -rampHalfW], [p1.x, -rampHalfW], [p1.x, rampHalfW], [p0.x, rampHalfW], MatAsphalt, baySlot, [0.13, 0.14, 0.16], [rampHalfW, 0, 0]);
            }
            else
            {
                mb.addQuad(r0, r1, l1, l0, [p0.x, -rampHalfW], [p1.x, -rampHalfW], [p1.x, rampHalfW], [p0.x, rampHalfW], MatAsphalt, baySlot, [0.13, 0.14, 0.16], [rampHalfW, 0, 0]);
            }

            // Steel soffit box girder & concrete abutment piers down to Bottom Deck slab
            const cx = 0.5 * (p0.x + p1.x), cy = p0.y, cz = 0.5 * (p0.z + p1.z);
            const dx = p1.x - p0.x, dz = p1.z - p0.z;
            const segLen = Math.hypot(dx, dz);
            const fwd = vNorm([dx, 0.0, dz]);
            const right = vNorm(vCross(fwd, [0, 0, 1]));
            const up = vCross(right, fwd);
            mb.addBox([cx, cy, cz - 0.24], segLen * 0.52, rampHalfW + 0.06, 0.26, MatTrussSteel, baySlot, steelCol, fwd, right, up);

            // Side concrete curb rails along ramp edge
            for (const sgn of [-1, 1])
            {
                mb.addBox([cx, cy + sgn * (rampHalfW - 0.04), cz + 0.34], segLen * 0.52, 0.11, 0.30, MatConcrete, baySlot, concCol, fwd, right, up);
            }

            // Concrete pier walls grounding the elevated portion of the ramp to the Bottom Deck
            const bz = evalBottomDeckElevationZ(cx);
            const hAboveBot = cz - 0.30 - bz;
            if (hAboveBot > 0.65 && i % 3 === 0)
            {
                mb.addBox([cx, cy - rampHalfW + 0.18, bz + hAboveBot * 0.5], 0.38, 0.20, hAboveBot * 0.5, MatConcrete, baySlot, concCol);
                mb.addBox([cx, cy + rampHalfW - 0.18, bz + hAboveBot * 0.5], 0.38, 0.20, hAboveBot * 0.5, MatConcrete, baySlot, concCol);
            }
        }

        // Overhead Illuminated Directional Gantry Arches at Ramp Entry & Exit
        for (const [uArch, isEntry] of [[0.03, true], [0.97, false]])
        {
            const pa = evalTransferRampPoint(ramp, uArch);
            const baySlot = evalBayIndexAtX(pa.x);
            const glowCol = isEntry ? cyanGlow : amberGlow;
            mb.addPrismTube([pa.x, pa.y - rampHalfW, pa.z], [pa.x, pa.y - rampHalfW, pa.z + 3.4], 0.12, 0.12, 4, MatTrussSteel, baySlot, steelCol);
            mb.addPrismTube([pa.x, pa.y + rampHalfW, pa.z], [pa.x, pa.y + rampHalfW, pa.z + 3.4], 0.12, 0.12, 4, MatTrussSteel, baySlot, steelCol);
            mb.addBox([pa.x, pa.y, pa.z + 3.35], 0.18, rampHalfW + 0.1, 0.28, MatTrussSteel, baySlot, trussCol);
            mb.addBox([pa.x, pa.y, pa.z + 3.35], 0.22, rampHalfW * 0.72, 0.12, MatLampGlow, baySlot, glowCol);
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                  5) COASTAL HEADLANDS, STRAIT WATER & UNDERGROUND ESCAPE TUNNEL PORTAL
//------------------------------------------------------------------------------------------------------------------------

function buildCoastalTerrainTunnel(mb)
{
    const waterCol = [0.05, 0.16, 0.24];
    const grassCol = [0.18, 0.30, 0.16];
    const rockCol  = [0.36, 0.34, 0.32];
    const tunnelCol = [0.42, 0.43, 0.45];

    // 1) Ocean / Strait Water Plane (-900m .. +900m x, -650m .. +650m y) subdivided for smooth Fresnel & wave swells
    const nx = 48, ny = 32;
    const x0 = -900, x1 = 900, y0 = -650, y1 = 650;
    for (let ix = 0; ix < nx; ix++)
    {
        const wx0 = x0 + (ix / nx) * (x1 - x0);
        const wx1 = x0 + ((ix + 1) / nx) * (x1 - x0);
        for (let iy = 0; iy < ny; iy++)
        {
            const wy0 = y0 + (iy / ny) * (y1 - y0);
            const wy1 = y0 + ((iy + 1) / ny) * (y1 - y0);
            mb.addQuad(
                [wx0, wy0, 0.0], [wx1, wy0, 0.0], [wx1, wy1, 0.0], [wx0, wy1, 0.0],
                [wx0, wy0], [wx1, wy0], [wx1, wy1], [wx0, wy1],
                MatWater, 0, waterCol
            );
        }
    }

    // 2) Rugged Coastal Headlands & Cliffs flanking the strait (|x| > 410m)
    const evalTerrainZ = (tx, ty) => {
        const ax = Math.abs(tx);
        if (ax < 395.0) return -26.0;
        const shoreT = Math.min(1.0, (ax - 395.0) / 105.0);
        const smooth = shoreT * shoreT * (3.0 - 2.0 * shoreT);
        let h = -26.0 + 54.0 * smooth;
        // Cut roadway corridor notch for approach viaduct & lower underground tunnel portal!
        if (Math.abs(ty) < 20.0 && ax > 435.0)
        {
            const roadZ = evalDeckElevationZ(tx) - 2.6;
            h = Math.min(h, roadZ);
        }
        // Ridge undulations away from roadway
        const ridgeMask = Math.min(1.0, Math.max(0.0, (Math.abs(ty) - 24.0) / 35.0));
        const hills = (Math.sin(tx * 0.018) * 14.0 + Math.cos(ty * 0.024) * 16.0 + Math.sin((tx + ty) * 0.011) * 11.0) * ridgeMask;
        return h + Math.max(0.0, hills);
    };

    for (const sideSign of [-1, 1])
    {
        const gx0 = sideSign < 0 ? -820.0 : 395.0;
        const gx1 = sideSign < 0 ? -395.0 : 820.0;
        const cols = 18, rows = 28;
        const gy0 = -480.0, gy1 = 480.0;
        for (let ix = 0; ix < cols; ix++)
        {
            const tx0 = gx0 + (ix / cols) * (gx1 - gx0);
            const tx1 = gx0 + ((ix + 1) / cols) * (gx1 - gx0);
            for (let iy = 0; iy < rows; iy++)
            {
                const ty0 = gy0 + (iy / rows) * (gy1 - gy0);
                const ty1 = gy0 + ((iy + 1) / rows) * (gy1 - gy0);
                const z00 = evalTerrainZ(tx0, ty0);
                const z10 = evalTerrainZ(tx1, ty0);
                const z11 = evalTerrainZ(tx1, ty1);
                const z01 = evalTerrainZ(tx0, ty1);
                const avgZ = 0.25 * (z00 + z10 + z11 + z01);
                if (avgZ < -22.0) continue;
                const isCliff = Math.max(Math.abs(z10 - z00), Math.abs(z01 - z00)) > 4.2 || avgZ < 14.0;
                mb.addQuad(
                    [tx0, ty0, z00], [tx1, ty0, z10], [tx1, ty1, z11], [tx0, ty1, z01],
                    [tx0, ty0], [tx1, ty0], [tx1, ty1], [tx0, ty1],
                    isCliff ? MatCliffRock : MatCliffGrass, 0, isCliff ? rockCol : grassCol
                );
            }
        }
    }

    // 3) Underground Emergency / Bypass Tunnel Portals & Illuminated Tube beneath Approach Headlands
    for (const sideSign of [-1, 1])
    {
        const portalX = sideSign * 445.0;
        const innerX  = sideSign * 595.0;
        const roadZ   = 8.5; // Low-level bypass tunnel just above sea level!
        const tHalfW  = 9.2;
        const tHeight = 7.4;

        // Concrete horseshoe portal headwall & wingwalls
        mb.addBox([portalX, -tHalfW - 1.6, roadZ + tHeight * 0.55], 1.8, 1.8, tHeight * 0.65, MatTunnelConcrete, 0, tunnelCol);
        mb.addBox([portalX,  tHalfW + 1.6, roadZ + tHeight * 0.55], 1.8, 1.8, tHeight * 0.65, MatTunnelConcrete, 0, tunnelCol);
        mb.addBox([portalX, 0.0, roadZ + tHeight + 1.2], 2.0, tHalfW + 3.4, 1.6, MatTunnelConcrete, 0, tunnelCol);

        // Illuminated bypass ramp & tunnel deck
        const xA = sideSign < 0 ? innerX : portalX;
        const xB = sideSign < 0 ? portalX : innerX;
        mb.addQuad([xA, -tHalfW, roadZ], [xB, -tHalfW, roadZ], [xB, tHalfW, roadZ], [xA, tHalfW, roadZ], [xA, -tHalfW], [xB, -tHalfW], [xB, tHalfW], [xA, tHalfW], MatAsphalt, 0, [0.11, 0.12, 0.13], [tHalfW, 0, 0]);
        mb.addBox([0.5 * (xA + xB), 0.0, roadZ + tHeight], Math.abs(xB - xA) * 0.5, tHalfW + 0.8, 0.5, MatTunnelConcrete, 0, tunnelCol);

        // Glowing amber/white tunnel ceiling light strips
        for (let lx = xA + 12.0; lx <= xB - 12.0; lx += 16.0)
        {
            mb.addBox([lx, -4.0, roadZ + tHeight - 0.55], 1.8, 0.35, 0.14, MatLampGlow, 0, [1.0, 0.86, 0.55]);
            mb.addBox([lx,  4.0, roadZ + tHeight - 0.55], 1.8, 0.35, 0.14, MatLampGlow, 0, [1.0, 0.86, 0.55]);
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                  6) PROCEDURAL FOLIAGE (TREES, SHRUBS, HANGING VINES) FOR ABANDONED OVERGROWN MODE
//------------------------------------------------------------------------------------------------------------------------

function buildProceduralAbandonedFoliage(mb, rng)
{
    const barkCol = [0.26, 0.20, 0.15];
    const leafCols = [
        [0.14, 0.34, 0.14],
        [0.19, 0.42, 0.17],
        [0.24, 0.46, 0.16],
        [0.12, 0.28, 0.13],
    ];

    const addShrubCluster = (cx, cy, cz, radius, baySlot, heightScale = 1.0) => {
        const lobes = 4;
        for (let k = 0; k < lobes; k++)
        {
            const ang = (k / lobes) * Math.PI * 2.0 + rng() * 0.8;
            const d = radius * (0.25 + rng() * 0.35);
            const lx = cx + Math.cos(ang) * d;
            const ly = cy + Math.sin(ang) * d;
            const lz = cz + radius * (0.35 + rng() * 0.35) * heightScale;
            const lr = radius * (0.55 + rng() * 0.35);
            const col = leafCols[Math.floor(rng() * leafCols.length)];
            // 2-tier octagonal foliage crown
            mb.addPrismTube([lx, ly, lz - lr * 0.6], [lx, ly, lz + lr * 0.7], lr, lr * 0.35, 6, MatFoliageLeaf, baySlot, col);
        }
    };

    // Trees & shrubs sprouting from deck cracks, expansion joints, and cantilevered walkways across all 32 bays
    for (let b = 0; b < BridgeSpec.bayCount; b++)
    {
        const baySlot = b + 1;
        const xStart = -BridgeSpec.anchorageX + b * BridgeSpec.bayLength;
        const shrubCount = 4 + Math.floor(rng() * 4);

        for (let i = 0; i < shrubCount; i++)
        {
            const tx = xStart + 2.0 + rng() * (BridgeSpec.bayLength - 4.0);
            const tz = evalDeckElevationZ(tx);
            const sideChoice = rng();
            let ty = 0.0;
            if (sideChoice < 0.32) ty = (rng() - 0.5) * 2.2; // Center median overgrowth
            else if (sideChoice < 0.66) ty = -(BridgeSpec.deckHalfWidth - 0.8 + rng() * 3.0);
            else ty = (BridgeSpec.deckHalfWidth - 0.8 + rng() * 3.0);

            if (rng() < 0.34)
            {
                // Full procedural sapling/tree growing out of cracked asphalt!
                const treeH = 3.2 + rng() * 4.4;
                const leanX = (rng() - 0.5) * 1.1;
                const leanY = (rng() - 0.5) * 1.1;
                mb.addPrismTube([tx, ty, tz], [tx + leanX, ty + leanY, tz + treeH * 0.65], 0.22, 0.11, 5, MatFoliageBark, baySlot, barkCol);
                addShrubCluster(tx + leanX, ty + leanY, tz + treeH * 0.72, 1.55 + rng() * 1.1, baySlot, 1.15);
            }
            else
            {
                addShrubCluster(tx, ty, tz + 0.15, 0.85 + rng() * 0.85, baySlot, 0.85);
            }
        }

        // Hanging ivy & creeper vines draping down from the stiffening truss chords
        for (const ySgn of [-1, 1])
        {
            const vineCount = 2 + Math.floor(rng() * 3);
            for (let v = 0; v < vineCount; v++)
            {
                const vx = xStart + 2.0 + rng() * (BridgeSpec.bayLength - 4.0);
                const vz = evalDeckElevationZ(vx) + 0.1;
                const vy = ySgn * (BridgeSpec.trussY + 0.35);
                const dropLen = 3.5 + rng() * 7.5;
                const col = leafCols[Math.floor(rng() * leafCols.length)];
                mb.addPrismTube([vx, vy, vz], [vx + (rng() - 0.5) * 0.8, vy + ySgn * 0.25, vz - dropLen], 0.24, 0.08, 4, MatFoliageLeaf, baySlot, col);
            }
        }
    }

    // Vines climbing up the twin Steel Towers & Anchorages!
    for (const towerX of [-BridgeSpec.towerX, BridgeSpec.towerX])
    {
        for (const ySgn of [-1, 1])
        {
            const cy = ySgn * (BridgeSpec.trussY + 1.05);
            for (let k = 0; k < 10; k++)
            {
                const vz0 = 14.0 + rng() * 64.0;
                const vz1 = vz0 + 8.0 + rng() * 16.0;
                const ang = rng() * Math.PI * 2.0;
                const vx = towerX + Math.cos(ang) * 3.8;
                const vy = cy + Math.sin(ang) * 3.1;
                const col = leafCols[Math.floor(rng() * leafCols.length)];
                mb.addPrismTube([vx, vy, vz0], [vx + (rng() - 0.5) * 1.2, vy + (rng() - 0.5) * 1.2, vz1], 0.38, 0.14, 4, MatFoliageLeaf, 0, col);
            }
        }
    }

    // Coastal cliff pine trees along headlands
    for (const sideSign of [-1, 1])
    {
        for (let k = 0; k < 28; k++)
        {
            const tx = sideSign * (455.0 + rng() * 240.0);
            const ty = (rng() < 0.5 ? -1 : 1) * (28.0 + rng() * 220.0);
            const tz = 28.0 + rng() * 14.0;
            const th = 7.0 + rng() * 8.0;
            mb.addPrismTube([tx, ty, tz - 1.5], [tx, ty, tz + th * 0.55], 0.38, 0.16, 5, MatFoliageBark, 0, barkCol);
            addShrubCluster(tx, ty, tz + th * 0.62, 2.8 + rng() * 2.0, 0, 1.45);
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                      7) PROCEDURAL VEHICLES, KAMIKAZE PLANES & CARGO SHIPPING VESSEL
//------------------------------------------------------------------------------------------------------------------------

function buildProceduralVehicleMesh(kind = "sedan", paintColor = [0.82, 0.18, 0.16])
{
    const mb = new BridgeMeshBuilder();
    const darkTire = [0.07, 0.075, 0.085];
    const alloyRim = [0.76, 0.79, 0.84];
    const glassCol = [0.10, 0.16, 0.24];
    const headCol  = [1.0, 0.96, 0.86];
    const tailCol  = [1.0, 0.12, 0.08];
    const chromeCol = [0.68, 0.70, 0.74];
    const trimCol  = [0.14, 0.15, 0.17];

    const addWheel = (wx, wy, r, w) => {
        const yIn = wy > 0 ? wy - w : wy + w;
        const yOut = wy > 0 ? wy + w : wy - w;
        mb.addPrismTube([wx, yIn, r], [wx, yOut, r], r, r, 10, MatAsphalt, 0, darkTire);
        const rimOut = wy > 0 ? yOut + 0.015 : yOut - 0.015;
        mb.addPrismTube([wx, yOut, r], [wx, rimOut, r], r * 0.58, r * 0.58, 8, MatTrussSteel, 0, alloyRim);
    };

    if (kind === "semi")
    {
        // Articulated 18-Wheeler Cargo Truck (centered at local origin, +X forward, length ~11.6m)
        mb.addBox([2.85, 0.0, 1.32], 1.48, 1.18, 1.06, MatVehiclePaint, 0, paintColor); // Cab
        mb.addBox([4.05, 0.0, 0.92], 0.45, 1.16, 0.56, MatVehiclePaint, 0, paintColor); // Aero nose
        mb.addBox([4.42, 0.0, 0.86], 0.12, 0.84, 0.42, MatTrussSteel, 0, chromeCol);   // Chrome grille
        mb.addBox([4.46, 0.0, 0.42], 0.10, 1.22, 0.14, MatTrussSteel, 0, chromeCol);   // Bumper
        mb.addBox([3.72, 0.0, 1.72], 0.62, 1.04, 0.48, MatVehicleGlass, 0, glassCol);   // Windshield
        mb.addBox([2.55, 0.0, 2.52], 0.85, 1.12, 0.22, MatVehiclePaint, 0, paintColor); // Aero roof fairing
        // Ribbed shipping trailer
        mb.addBox([-1.95, 0.0, 2.22], 3.40, 1.25, 1.50, MatVehiclePaint, 0, [0.89, 0.90, 0.92]);
        mb.addBox([-1.95, 0.0, 0.64], 3.30, 1.08, 0.16, MatTrussSteel, 0, trimCol);
        for (let rx = -4.8; rx <= 0.8; rx += 0.92)
        {
            mb.addBox([rx, 0.0, 2.22], 0.08, 1.27, 1.46, MatTrussSteel, 0, [0.76, 0.78, 0.81]);
        }
        mb.addBox([4.48, -0.86, 0.68], 0.06, 0.22, 0.14, MatHeadlightGlow, 0, headCol);
        mb.addBox([4.48,  0.86, 0.68], 0.06, 0.22, 0.14, MatHeadlightGlow, 0, headCol);
        mb.addBox([-5.36, -0.92, 0.74], 0.06, 0.24, 0.16, MatTaillightGlow, 0, tailCol);
        mb.addBox([-5.36,  0.92, 0.74], 0.06, 0.24, 0.16, MatTaillightGlow, 0, tailCol);
        for (const wx of [3.35, 1.55, -3.45, -4.45])
        {
            addWheel(wx, -1.16, 0.48, 0.17);
            addWheel(wx,  1.16, 0.48, 0.17);
        }
    }
    else if (kind === "suv")
    {
        mb.addBox([0.0, 0.0, 0.50], 2.38, 1.00, 0.16, MatTrussSteel, 0, trimCol);       // Lower rocker skirt
        mb.addBox([-0.05, 0.0, 0.76], 2.28, 0.98, 0.34, MatVehiclePaint, 0, paintColor); // Main body
        mb.addBox([1.72, 0.0, 0.80], 0.65, 0.92, 0.22, MatVehiclePaint, 0, paintColor);  // Sculpted hood
        mb.addBox([2.34, 0.0, 0.66], 0.08, 0.58, 0.18, MatTrussSteel, 0, trimCol);      // Front grille
        mb.addBox([-0.32, 0.0, 1.32], 1.38, 0.86, 0.32, MatVehicleGlass, 0, glassCol);  // Greenhouse
        mb.addBox([-0.35, 0.0, 1.64], 1.24, 0.82, 0.06, MatVehiclePaint, 0, paintColor);// Roof
        mb.addBox([0.48, -1.04, 1.08], 0.08, 0.11, 0.06, MatVehiclePaint, 0, paintColor);// Mirrors
        mb.addBox([0.48,  1.04, 1.08], 0.08, 0.11, 0.06, MatVehiclePaint, 0, paintColor);
        mb.addBox([2.36, -0.72, 0.70], 0.06, 0.18, 0.11, MatHeadlightGlow, 0, headCol);
        mb.addBox([2.36,  0.72, 0.70], 0.06, 0.18, 0.11, MatHeadlightGlow, 0, headCol);
        mb.addBox([-2.34, -0.72, 0.78], 0.06, 0.20, 0.12, MatTaillightGlow, 0, tailCol);
        mb.addBox([-2.34,  0.72, 0.78], 0.06, 0.20, 0.12, MatTaillightGlow, 0, tailCol);
        for (const wx of [1.45, -1.45])
        {
            addWheel(wx, -0.94, 0.38, 0.14);
            addWheel(wx,  0.94, 0.38, 0.14);
        }
    }
    else
    {
        // Sculpted Sports Sedan / Coupe
        mb.addBox([0.0, 0.0, 0.38], 2.28, 0.96, 0.12, MatTrussSteel, 0, trimCol);       // Aero splitter & side skirts
        mb.addBox([0.0, 0.0, 0.60], 2.22, 0.94, 0.26, MatVehiclePaint, 0, paintColor);  // Lower beltline
        mb.addBox([1.58, 0.0, 0.66], 0.64, 0.88, 0.16, MatVehiclePaint, 0, paintColor); // Tapered hood
        mb.addBox([-0.18, 0.0, 1.04], 1.12, 0.80, 0.26, MatVehicleGlass, 0, glassCol);  // Fastback glass
        mb.addBox([-0.24, 0.0, 1.28], 0.84, 0.75, 0.05, MatVehiclePaint, 0, paintColor);// Roofline
        mb.addBox([-2.02, 0.0, 0.94], 0.16, 0.86, 0.04, MatTrussSteel, 0, trimCol);     // Rear lip spoiler
        mb.addBox([2.23, 0.0, 0.50], 0.06, 0.56, 0.14, MatTrussSteel, 0, trimCol);      // Front grille
        mb.addBox([0.42, -1.00, 0.86], 0.07, 0.10, 0.05, MatVehiclePaint, 0, paintColor);// Side mirrors
        mb.addBox([0.42,  1.00, 0.86], 0.07, 0.10, 0.05, MatVehiclePaint, 0, paintColor);
        mb.addBox([2.25, -0.68, 0.60], 0.06, 0.19, 0.09, MatHeadlightGlow, 0, headCol);
        mb.addBox([2.25,  0.68, 0.60], 0.06, 0.19, 0.09, MatHeadlightGlow, 0, headCol);
        mb.addBox([-2.24, -0.68, 0.66], 0.06, 0.22, 0.09, MatTaillightGlow, 0, tailCol);
        mb.addBox([-2.24,  0.68, 0.66], 0.06, 0.22, 0.09, MatTaillightGlow, 0, tailCol);
        for (const wx of [1.38, -1.38])
        {
            addWheel(wx, -0.90, 0.33, 0.12);
            addWheel(wx,  0.90, 0.33, 0.12);
        }
    }

    return mb.buildGpuBuffers();
}

function buildProceduralKamikazePlaneMesh()
{
    const mb = new BridgeMeshBuilder();
    const hullCol = [0.28, 0.31, 0.28];
    const wingCol = [0.34, 0.36, 0.33];
    const insigniaRed = [0.85, 0.16, 0.14];
    const canopyCol = [0.16, 0.24, 0.30];
    const noseGlow = [1.0, 0.55, 0.15];

    // Tapered fuselage (+X forward)
    mb.addPrismTube([-5.8, 0.0, 0.0], [1.8, 0.0, 0.0], 0.32, 0.72, 8, MatPlaneMetal, 0, hullCol);
    mb.addPrismTube([1.8, 0.0, 0.0], [4.6, 0.0, 0.0], 0.72, 0.28, 8, MatPlaneMetal, 0, hullCol);
    // Spinning prop spinner & exhaust glow
    mb.addBox([4.75, 0.0, 0.0], 0.28, 0.24, 0.24, MatPlaneTracer, 0, noseGlow);
    mb.addBox([4.52, 0.0, 0.0], 0.06, 2.2, 0.18, MatPlaneMetal, 0, [0.18, 0.18, 0.20]);
    // Cockpit canopy
    mb.addBox([0.2, 0.0, 0.68], 1.45, 0.42, 0.36, MatVehicleGlass, 0, canopyCol);
    // Swept main wings + wingtip red markings
    mb.addBox([0.4, 0.0, -0.08], 1.25, 6.4, 0.12, MatPlaneMetal, 0, wingCol);
    mb.addBox([0.4, -4.6, 0.05], 0.65, 0.65, 0.05, MatTaillightGlow, 0, insigniaRed);
    mb.addBox([0.4,  4.6, 0.05], 0.65, 0.65, 0.05, MatTaillightGlow, 0, insigniaRed);
    // Tail stabilizers + vertical fin
    mb.addBox([-4.9, 0.0, 0.08], 0.68, 2.25, 0.08, MatPlaneMetal, 0, wingCol);
    mb.addBox([-4.9, 0.0, 0.92], 0.75, 0.09, 0.92, MatPlaneMetal, 0, insigniaRed);

    return mb.buildGpuBuffers();
}

function buildCargoVesselMesh()
{
    const mb = new BridgeMeshBuilder();
    const hullDark = [0.16, 0.18, 0.21];
    const hullRed = [0.58, 0.16, 0.14];
    const deckCol = [0.46, 0.48, 0.50];
    const bridgeCol = [0.88, 0.89, 0.91];

    // 135m container vessel sailing along Y under the main span (+Y forward)
    mb.addBox([0.0, 0.0, 1.5], 11.5, 48.0, 2.2, MatTrussSteel, 0, hullRed);
    mb.addBox([0.0, 0.0, 5.2], 12.2, 50.0, 1.8, MatTrussSteel, 0, hullDark);
    // Bow taper (+Y)
    mb.addPrismTube([0.0, 48.0, 3.8], [0.0, 68.0, 5.6], 11.5, 1.2, 4, MatTrussSteel, 0, hullDark);
    // Aft superstructure bridge
    mb.addBox([0.0, -34.0, 13.5], 9.8, 7.5, 7.0, MatConcrete, 0, bridgeCol);
    mb.addBox([0.0, -30.0, 18.0], 11.4, 2.8, 1.4, MatVehicleGlass, 0, [0.15, 0.22, 0.28]);
    // Procedural shipping containers stacked on deck
    const contCols = [[0.78, 0.24, 0.18], [0.18, 0.44, 0.64], [0.22, 0.52, 0.30], [0.82, 0.62, 0.18]];
    for (let cy = -18.0; cy <= 32.0; cy += 13.5)
    {
        for (let cx = -7.2; cx <= 7.2; cx += 4.8)
        {
            const col = contCols[Math.abs(Math.round(cx + cy)) % contCols.length];
            mb.addBox([cx, cy, 9.6], 1.9, 5.8, 2.8, MatVehiclePaint, 0, col);
        }
    }
    mb.addBox([0.0, 0.0, 7.0], 11.8, 48.0, 0.25, MatConcrete, 0, deckCol);
    return mb.buildGpuBuffers();
}

//------------------------------------------------------------------------------------------------------------------------
//                                  MASTER BRIDGE SCENE GENERATOR (SHARED BY ALL MODES)
//------------------------------------------------------------------------------------------------------------------------

function buildConstructionPropMeshes()
{
    const orangeCol = [0.96, 0.36, 0.06];
    const whiteCol  = [0.94, 0.94, 0.93];
    const amberGlow = [1.0, 0.68, 0.12];
    const workLed   = [1.0, 0.93, 0.78];
    const steelCol  = [0.30, 0.33, 0.37];
    const yellowCat = [0.92, 0.68, 0.10];
    const tarpWhite = [0.85, 0.87, 0.89];
    const patchDark = [0.06, 0.065, 0.075];

    // 1) Dual-Collar Reflective Safety Traffic Cone
    const coneMb = new BridgeMeshBuilder();
    coneMb.addBox([0, 0, 0.04], 0.25, 0.25, 0.04, MatAsphalt, 0, [0.10, 0.10, 0.11]);
    coneMb.addPrismTube([0, 0, 0.06], [0, 0, 0.36], 0.18, 0.13, 8, MatVehiclePaint, 0, orangeCol);
    coneMb.addPrismTube([0, 0, 0.36], [0, 0, 0.50], 0.13, 0.105, 8, MatVehiclePaint, 0, whiteCol);
    coneMb.addPrismTube([0, 0, 0.50], [0, 0, 0.62], 0.105, 0.085, 8, MatVehiclePaint, 0, orangeCol);
    coneMb.addPrismTube([0, 0, 0.62], [0, 0, 0.74], 0.085, 0.062, 8, MatVehiclePaint, 0, whiteCol);
    coneMb.addPrismTube([0, 0, 0.74], [0, 0, 0.92], 0.062, 0.032, 8, MatVehiclePaint, 0, orangeCol);

    // 2) Orange/White Water-Filled Jersey Work Barrier with Reflective Top Marker
    const barMb = new BridgeMeshBuilder();
    barMb.addBox([0, 0, 0.44], 1.15, 0.28, 0.44, MatVehiclePaint, 0, orangeCol);
    barMb.addBox([0, 0, 0.70], 1.16, 0.22, 0.11, MatVehiclePaint, 0, whiteCol);
    barMb.addBox([0, 0, 0.92], 0.16, 0.08, 0.07, MatLampGlow, 0, amberGlow);

    // 3) Glowing Amber Arrow-Board Warning Trailer
    const trlMb = new BridgeMeshBuilder();
    trlMb.addBox([0, 0, 0.45], 1.25, 0.85, 0.14, MatTrussSteel, 0, [0.22, 0.24, 0.26]);
    trlMb.addPrismTube([-0.4, -0.95, 0.34], [-0.4, 0.95, 0.34], 0.34, 0.34, 10, MatAsphalt, 0, [0.08, 0.08, 0.09]);
    trlMb.addBox([0, 0, 2.05], 0.14, 1.35, 0.88, MatTrussSteel, 0, [0.14, 0.15, 0.17]);
    trlMb.addBox([0,  0.0, 2.05], 0.18, 0.95, 0.14, MatLampGlow, 0, amberGlow);
    trlMb.addBox([0, -0.35, 2.28], 0.18, 0.32, 0.12, MatLampGlow, 0, amberGlow);
    trlMb.addBox([0,  0.35, 1.82], 0.18, 0.32, 0.12, MatLampGlow, 0, amberGlow);

    // 4) Illuminated Roadwork Dome Shelter + Milled Asphalt Repair Patch + Generator Unit
    const domeMb = new BridgeMeshBuilder();
    domeMb.addBox([0, 0, 0.04], 4.6, 1.55, 0.04, MatAsphalt, 0, patchDark);
    // Internal diesel compressor / asphalt-milling rig + interior work light
    domeMb.addBox([-1.4, 0.0, 0.62], 1.15, 0.62, 0.56, MatVehiclePaint, 0, yellowCat);
    domeMb.addBox([-1.4, 0.0, 1.22], 0.85, 0.50, 0.08, MatTrussSteel, 0, steelCol);
    domeMb.addBox([1.5, 0.0, 0.42], 0.85, 0.65, 0.36, MatTrussSteel, 0, [0.22, 0.24, 0.27]);
    domeMb.addBox([0.0, 0.0, 2.22], 2.8, 0.18, 0.07, MatLampGlow, 0, workLed);

    const ribs = 6;
    const archPts = 8;
    const halfW = 1.50;
    const domeH = 2.52;
    for (let r = 0; r < ribs; r++)
    {
        const rx = -4.2 + (r / (ribs - 1)) * 8.4;
        for (let a = 0; a < archPts; a++)
        {
            const t0 = (a / archPts) * Math.PI;
            const t1 = ((a + 1) / archPts) * Math.PI;
            const y0 = -Math.cos(t0) * halfW, z0 = Math.sin(t0) * domeH;
            const y1 = -Math.cos(t1) * halfW, z1 = Math.sin(t1) * domeH;
            domeMb.addPrismTube([rx, y0, z0], [rx, y1, z1], 0.065, 0.065, 4, MatTrussSteel, 0, steelCol);
            if (r < ribs - 1)
            {
                const rxNext = -4.2 + ((r + 1) / (ribs - 1)) * 8.4;
                domeMb.addQuad([rx, y0, z0], [rxNext, y0, z0], [rxNext, y1, z1], [rx, y1, z1], [0, 0], [1, 0], [1, 1], [0, 1], MatConcrete, 0, tarpWhite);
                domeMb.addQuad([rxNext, y0, z0], [rx, y0, z0], [rx, y1, z1], [rxNext, y1, z1], [0, 0], [1, 0], [1, 1], [0, 1], MatConcrete, 0, tarpWhite);
            }
        }
    }
    domeMb.addBox([-2.8, 0, domeH + 0.16], 0.24, 0.24, 0.16, MatLampGlow, 0, amberGlow);
    domeMb.addBox([ 2.8, 0, domeH + 0.16], 0.24, 0.24, 0.16, MatLampGlow, 0, amberGlow);

    return {
        coneOrange: coneMb.buildGpuBuffers(),
        workBarrier: barMb.buildGpuBuffers(),
        arrowTrailer: trlMb.buildGpuBuffers(),
        workDome: domeMb.buildGpuBuffers(),
    };
}

export const FaultedBaySlotSet = new Set([6, 13, 16, 17, 25]); // Weak faulted deck sections in Abandoned mode

export function buildLevel1BridgeScene(options = {})
{
    const includeAbandonedFoliage = Boolean(options.abandonedMode);
    const rng = mulberry32(42197);

    const mb = new BridgeMeshBuilder();

    // 1) Twin 158m Stepped Cellular Steel Towers + Marine Caisson Piers (Bay slots 33, 34 so towers can sway slightly too!)
    buildSuspensionTower(mb, -BridgeSpec.towerX, 33);
    buildSuspensionTower(mb,  BridgeSpec.towerX, 34);

    // 2) Gravity Concrete Anchorages + Double-Deck Approach Viaducts
    buildAnchoragesViaducts(mb);

    // 3) Catenary Main Cables, Cable Bands & Twin Vertical Suspender Hangers
    buildMainCablesSuspenders(mb, rng);

    // 4) 32 Articulated Double-Deck Warren-Truss & Roadway Bays + Cantilevered Inter-Deck Transfer Ramps
    buildArticulatedDeckBays(mb, FaultedBaySlotSet);
    buildTransferRamps(mb);

    // 5) Coastal Strait Cliffs, Ocean Water & Underground Emergency Tunnel
    buildCoastalTerrainTunnel(mb);

    // 6) Procedural Trees, Shrubs & Hanging Vines when Abandoned Mode is active
    if (includeAbandonedFoliage)
    {
        buildProceduralAbandonedFoliage(mb, rng);
    }

    const staticBridgeGpu = mb.buildGpuBuffers();

    // Build reusable instanced/dynamic entity meshes
    const vehicleMeshes = {
        sedanPlayer: buildProceduralVehicleMesh("sedan", [0.10, 0.74, 0.92]),
        sedanRed:    buildProceduralVehicleMesh("sedan", [0.82, 0.18, 0.16]),
        sedanBlue:   buildProceduralVehicleMesh("sedan", [0.16, 0.42, 0.78]),
        sedanSilver: buildProceduralVehicleMesh("sedan", [0.76, 0.78, 0.81]),
        suvGold:     buildProceduralVehicleMesh("suv",   [0.86, 0.62, 0.16]),
        suvGreen:    buildProceduralVehicleMesh("suv",   [0.16, 0.44, 0.28]),
        semiWhite:   buildProceduralVehicleMesh("semi",  [0.24, 0.36, 0.62]),
    };
    const constructionMeshes = buildConstructionPropMeshes();
    const planeMesh = buildProceduralKamikazePlaneMesh();
    const vesselMesh = buildCargoVesselMesh();

    return {
        staticBridgeGpu,
        vehicleMeshes,
        constructionMeshes,
        planeMesh,
        vesselMesh,
        stats: {
            bridgeVertices: staticBridgeGpu.vertexCount,
            bridgeTriangles: staticBridgeGpu.triangleCount,
            articulatedBays: BridgeSpec.bayCount,
        },
    };
}
