/*============================================================================================================================================
                                                LEVEL2SHIPGEOMETRY.JS
============================================================================================================================================*/
// 100% Procedural Collapsing Megaship Dreadnought, Sci-Fi Tunnels, Glass Viewports, Airlocks, Cargo, Asteroids & Earth Globe.

export const MatHullArmor      = 0;
export const MatTunnelWall     = 1;
export const MatFloorDeck      = 2;
export const MatSteelGirder    = 3;
export const MatGlowCyan       = 4;
export const MatGlowAmber      = 5;
export const MatGlowRed        = 6;
export const MatGlassWindow    = 7;
export const MatCargoPaint     = 8;
export const MatRacerPaint     = 9;
export const MatAsteroidRock   = 10;
export const MatExplosionFire  = 11;
export const MatEarthGlobe     = 12;
export const MatAirVentStream  = 13;

export const ShipSpec = {
    xMin: -460.0,
    xMax:  460.0,
    sectionCount: 10,
    sectionLength: 92.0,   // 10 articulated modules * 92m = 920m Megaship
    tunnelHalfW: 11.5,
    tunnelHeight: 11.0,
    cargoHalfW: 19.5,
    cargoHeight: 17.5,
    hullOuterHalfW: 24.0,
    hullOuterHeight: 22.0,
};

// Airlock stations along the central racing spine (x positions)
export const AirlockStations = [
    { id: "lock-0", x: -368.0, slotIdx: 0 },
    { id: "lock-1", x: -184.0, slotIdx: 3 },
    { id: "lock-2", x:   -2.0, slotIdx: 5 },
    { id: "lock-3", x:  182.0, slotIdx: 7 },
    { id: "lock-4", x:  366.0, slotIdx: 9 },
];

// Sections that periodically detach, drift & magnetically re-attach during collapse
export const DetachableSections = [3, 6];

// Breached cargo bays with hull openings (sucking air/cargo in Space mode!)
export const BreachedBays = [
    { section: 2, xMin: -276.0, xMax: -184.0, holeX: -230.0, holeY: 19.5, holeZ: 6.5 },
    { section: 8, xMin:  276.0, xMax:  368.0, holeX:  322.0, holeY: -19.5, holeZ: 7.0 },
];

function vSub(a, b) { return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]; }
function vCross(a, b) { return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]; }
function vLen(v) { return Math.hypot(v[0], v[1], v[2]); }
function vNorm(v) { const l = vLen(v); return l > 1e-8 ? [v[0] / l, v[1] / l, v[2] / l] : [0, 0, 1]; }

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

// Vertex layout: 16 floats (64 bytes): pos[3], normal[3], uv[2], matId(1), slotIdx(1), color[3], extra[3]
export class ShipMeshBuilder
{
    constructor()
    {
        this.verts = [];
        this.indices = [];
        this.vertCount = 0;
    }

    addVertex(pos, normal, uv, matId, slotIdx, color, extra = [0, 0, 0])
    {
        const idx = this.vertCount++;
        this.verts.push(
            pos[0], pos[1], pos[2],
            normal[0], normal[1], normal[2],
            uv[0], uv[1],
            matId, slotIdx,
            color[0], color[1], color[2],
            extra[0], extra[1], extra[2]
        );
        return idx;
    }

    addQuad(p0, p1, p2, p3, uv0, uv1, uv2, uv3, matId, slotIdx, color, extra = [0, 0, 0], flipNormal = false)
    {
        const n = vNorm(vCross(vSub(p1, p0), vSub(p2, p0)));
        const fn = flipNormal ? [-n[0], -n[1], -n[2]] : n;
        const i0 = this.addVertex(p0, fn, uv0, matId, slotIdx, color, extra);
        const i1 = this.addVertex(p1, fn, uv1, matId, slotIdx, color, extra);
        const i2 = this.addVertex(p2, fn, uv2, matId, slotIdx, color, extra);
        const i3 = this.addVertex(p3, fn, uv3, matId, slotIdx, color, extra);
        if (flipNormal)
        {
            this.indices.push(i0, i2, i1, i0, i3, i2);
        }
        else
        {
            this.indices.push(i0, i1, i2, i0, i2, i3);
        }
    }

    addBox(center, hx, hy, hz, matId, slotIdx, color, axX = [1, 0, 0], axY = [0, 1, 0], axZ = [0, 0, 1], extra = [0, 0, 0])
    {
        const p = (sx, sy, sz) => [
            center[0] + axX[0] * sx * hx + axY[0] * sy * hy + axZ[0] * sz * hz,
            center[1] + axX[1] * sx * hx + axY[1] * sy * hy + axZ[1] * sz * hz,
            center[2] + axX[2] * sx * hx + axY[2] * sy * hy + axZ[2] * sz * hz,
        ];
        this.addQuad(p(-1, -1,  1), p( 1, -1,  1), p( 1,  1,  1), p(-1,  1,  1), [0, 0], [1, 0], [1, 1], [0, 1], matId, slotIdx, color, extra);
        this.addQuad(p(-1,  1, -1), p( 1,  1, -1), p( 1, -1, -1), p(-1, -1, -1), [0, 0], [1, 0], [1, 1], [0, 1], matId, slotIdx, color, extra);
        this.addQuad(p( 1, -1, -1), p( 1,  1, -1), p( 1,  1,  1), p( 1, -1,  1), [0, 0], [1, 0], [1, 1], [0, 1], matId, slotIdx, color, extra);
        this.addQuad(p(-1,  1, -1), p(-1, -1, -1), p(-1, -1,  1), p(-1,  1,  1), [0, 0], [1, 0], [1, 1], [0, 1], matId, slotIdx, color, extra);
        this.addQuad(p(-1,  1, -1), p( 1,  1, -1), p( 1,  1,  1), p(-1,  1,  1), [0, 0], [1, 0], [1, 1], [0, 1], matId, slotIdx, color, extra);
        this.addQuad(p( 1, -1, -1), p(-1, -1, -1), p(-1, -1,  1), p( 1, -1,  1), [0, 0], [1, 0], [1, 1], [0, 1], matId, slotIdx, color, extra);
    }

    addPrismTube(pA, pB, rA, rB, sides, matId, slotIdx, color, extra = [0, 0, 0])
    {
        const dir = vNorm(vSub(pB, pA));
        const upRef = Math.abs(dir[2]) < 0.92 ? [0, 0, 1] : [1, 0, 0];
        const uAx = vNorm(vCross(upRef, dir));
        const vAx = vCross(dir, uAx);
        const ringA = [], ringB = [];
        for (let i = 0; i < sides; i++)
        {
            const a = (i / sides) * Math.PI * 2.0;
            const ca = Math.cos(a), sa = Math.sin(a);
            ringA.push([
                pA[0] + (uAx[0] * ca + vAx[0] * sa) * rA,
                pA[1] + (uAx[1] * ca + vAx[1] * sa) * rA,
                pA[2] + (uAx[2] * ca + vAx[2] * sa) * rA,
            ]);
            ringB.push([
                pB[0] + (uAx[0] * ca + vAx[0] * sa) * rB,
                pB[1] + (uAx[1] * ca + vAx[1] * sa) * rB,
                pB[2] + (uAx[2] * ca + vAx[2] * sa) * rB,
            ]);
        }
        for (let i = 0; i < sides; i++)
        {
            const j = (i + 1) % sides;
            this.addQuad(ringA[i], ringB[i], ringB[j], ringA[j], [0, i / sides], [1, i / sides], [1, j / sides], [0, j / sides], matId, slotIdx, color, extra);
        }
    }

    addIcoSphere(center, radius, matId, slotIdx, color, jitterRng = null, jitterAmp = 0.0)
    {
        const phi = (1.0 + Math.sqrt(5.0)) * 0.5;
        const baseV = [
            [-1,  phi, 0], [ 1,  phi, 0], [-1, -phi, 0], [ 1, -phi, 0],
            [ 0, -1,  phi], [ 0,  1,  phi], [ 0, -1, -phi], [ 0,  1, -phi],
            [ phi, 0, -1], [ phi, 0,  1], [-phi, 0, -1], [-phi, 0,  1],
        ].map(v => vNorm(v));

        const radii = baseV.map(() => radius * (1.0 + (jitterRng ? (jitterRng() - 0.5) * 2.0 * jitterAmp : 0.0)));
        const pts = baseV.map((v, i) => [
            center[0] + v[0] * radii[i],
            center[1] + v[1] * radii[i],
            center[2] + v[2] * radii[i],
        ]);

        const faces = [
            [0,11,5],[0,5,1],[0,1,7],[0,7,10],[0,10,11],
            [1,5,9],[5,11,4],[11,10,2],[10,7,6],[7,1,8],
            [3,9,4],[3,4,2],[3,2,6],[3,6,8],[3,8,9],
            [4,9,5],[2,4,11],[6,2,10],[8,6,7],[9,8,1],
        ];
        for (const [a, b, c] of faces)
        {
            const p0 = pts[a], p1 = pts[b], p2 = pts[c];
            const n = vNorm(vCross(vSub(p1, p0), vSub(p2, p0)));
            const i0 = this.addVertex(p0, n, [0, 0], matId, slotIdx, color);
            const i1 = this.addVertex(p1, n, [1, 0], matId, slotIdx, color);
            const i2 = this.addVertex(p2, n, [0.5, 1], matId, slotIdx, color);
            this.indices.push(i0, i1, i2);
        }
    }

    buildGpuBuffers()
    {
        const vertexData = new Float32Array(this.verts);
        const use32 = this.vertCount > 65535;
        const indices = use32 ? new Uint32Array(this.indices) : new Uint16Array(this.indices);
        return {
            vertexData,
            indices,
            indexFormat: use32 ? "uint32" : "uint16",
            vertexCount: this.vertCount,
            triangleCount: Math.floor(this.indices.length / 3),
        };
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                      1) SCI-FI OCTAGONAL SPACE TUNNELS, CARGO BAYS, BREACHES & EXTERIOR ARMOR HULL
//------------------------------------------------------------------------------------------------------------------------

function buildOctagonalCorridorSection(mb, glassMb, x0, x1, slotIdx, kind)
{
    const armorDark  = [0.16, 0.18, 0.22];
    const armorPlate = [0.26, 0.29, 0.34];
    const wallLight  = [0.38, 0.42, 0.48];
    const floorCol   = [0.14, 0.16, 0.19];
    const cyanGlow   = [0.12, 0.88, 1.00];
    const amberGlow  = [1.00, 0.58, 0.14];
    const redGlow    = [1.00, 0.22, 0.16];
    const glassCol   = [0.42, 0.78, 0.96];

    const isCargo = kind === "cargo" || kind === "breach";
    const isBreach = kind === "breach";
    const isHangar = kind === "hangar";
    const isShatter = kind === "shatter";

    const hw = isCargo ? ShipSpec.cargoHalfW : (isHangar ? 16.5 : ShipSpec.tunnelHalfW);
    const hh = isCargo ? ShipSpec.cargoHeight : (isHangar ? 14.5 : ShipSpec.tunnelHeight);
    const segs = 4;
    const len = (x1 - x0) / segs;

    for (let s = 0; s < segs; s++)
    {
        const sx0 = x0 + s * len;
        const sx1 = sx0 + len;
        const sxMid = 0.5 * (sx0 + sx1);

        // 1) Racing Deck Floor + Glowing Track Guide Rails (with breach gap in Shatter section!)
        const floorGap = isShatter && s === 2;
        if (!floorGap)
        {
            mb.addBox([sxMid, 0.0, -0.45], len * 0.5, hw, 0.45, MatFloorDeck, slotIdx, floorCol, [1,0,0], [0,1,0], [0,0,1], [hw, s, 0]);
            // Glowing cyan/amber racing guide rails along floor edges
            const railCol = isBreach || isShatter ? amberGlow : cyanGlow;
            const railMat = isBreach || isShatter ? MatGlowAmber : MatGlowCyan;
            mb.addBox([sxMid, -hw + 1.2, 0.05], len * 0.5, 0.18, 0.05, railMat, slotIdx, railCol);
            mb.addBox([sxMid,  hw - 1.2, 0.05], len * 0.5, 0.18, 0.05, railMat, slotIdx, railCol);
            mb.addBox([sxMid, 0.0, 0.04], len * 0.48, 0.22, 0.04, MatGlowCyan, slotIdx, cyanGlow);
        }
        else
        {
            // Shattered sub-frame girders over gap so racers jump across!
            mb.addBox([sxMid, -hw * 0.65, -0.55], len * 0.5, 1.4, 0.28, MatSteelGirder, slotIdx, armorPlate);
            mb.addBox([sxMid,  hw * 0.65, -0.55], len * 0.5, 1.4, 0.28, MatSteelGirder, slotIdx, armorPlate);
        }

        // 2) Chamfered Octagonal Tunnel Ceiling + Upper Angled Bulkheads
        const topW = hw * 0.62;
        // Ceiling spine
        mb.addBox([sxMid, 0.0, hh + 0.45], len * 0.5, topW, 0.45, MatTunnelWall, slotIdx, armorPlate);
        // Ceiling light bar
        mb.addBox([sxMid, 0.0, hh - 0.08], len * 0.42, 0.95, 0.10, isBreach ? MatGlowRed : MatGlowCyan, slotIdx, isBreach ? redGlow : cyanGlow);

        // Angled upper haunch walls (both port & starboard)
        for (const ySgn of [-1, 1])
        {
            const pLo = [sxMid, ySgn * hw, hh * 0.62];
            const pHi = [sxMid, ySgn * topW, hh];
            const mid = [sxMid, 0.5 * (pLo[1] + pHi[1]), 0.5 * (pLo[2] + pHi[2])];
            const dy = pHi[1] - pLo[1], dz = pHi[2] - pLo[2];
            const hLen = Math.hypot(dy, dz);
            const axY = vNorm([0, dy, dz]);
            const axZ = vCross([1, 0, 0], axY);
            mb.addBox(mid, len * 0.5, hLen * 0.52, 0.38, MatTunnelWall, slotIdx, armorDark, [1,0,0], axY, axZ);
        }

        // 3) Side Bulkhead Walls + Wide Panoramic Glass Viewport Windows!
        for (const ySgn of [-1, 1])
        {
            const wy = ySgn * (hw + 0.35);
            const wallH = hh * 0.62;

            // Leave dramatic ragged hull breach hole in Section 2 (starboard +Y) & Section 8 (port -Y)!
            const isHoleHere = isBreach && s === 1 && ((slotIdx === 2 && ySgn > 0) || (slotIdx === 8 && ySgn < 0));
            if (isHoleHere)
            {
                // Jagged torn bulkhead stubs framing the hull breach into space/atmosphere
                mb.addBox([sx0 + 1.8, wy, wallH * 0.5], 1.6, 0.48, wallH * 0.5, MatHullArmor, slotIdx, armorDark);
                mb.addBox([sx1 - 1.8, wy, wallH * 0.5], 1.6, 0.48, wallH * 0.5, MatHullArmor, slotIdx, armorDark);
                mb.addBox([sxMid, wy, 0.55], len * 0.5, 0.45, 0.55, MatHullArmor, slotIdx, armorDark);
                mb.addBox([sxMid, wy, wallH - 0.55], len * 0.5, 0.45, 0.55, MatGlowRed, slotIdx, redGlow);
            }
            else if (kind === "tunnel" || kind === "hangar" || isCargo)
            {
                // Lower armored wainscot + upper window header + thick glass viewport looking out at Earth/Space!
                const sillZ = 1.65;
                const headZ = wallH - 1.15;
                mb.addBox([sxMid, wy, sillZ * 0.5], len * 0.5, 0.42, sillZ * 0.5, MatTunnelWall, slotIdx, armorDark);
                mb.addBox([sxMid, wy, 0.5 * (headZ + wallH)], len * 0.5, 0.42, 0.5 * (wallH - headZ), MatTunnelWall, slotIdx, armorDark);
                // Vertical structural window mullions between bays
                mb.addBox([sx0 + 0.55, wy, wallH * 0.5], 0.55, 0.52, wallH * 0.5, MatHullArmor, slotIdx, wallLight);
                // Glowing cyan/amber interior rib accent
                mb.addBox([sx0 + 0.55, ySgn * (hw - 0.12), wallH * 0.5], 0.16, 0.12, wallH * 0.44, isCargo ? MatGlowAmber : MatGlowCyan, slotIdx, isCargo ? amberGlow : cyanGlow);

                // Panoramic Double-Sided Glass Viewport Pane (rendered in translucent Glass pass!)
                const gx0 = sx0 + 1.1, gx1 = sx1 - 0.1;
                glassMb.addQuad(
                    [gx0, wy, sillZ], [gx1, wy, sillZ], [gx1, wy, headZ], [gx0, wy, headZ],
                    [0, 0], [1, 0], [1, 1], [0, 1],
                    MatGlassWindow, slotIdx, glassCol, [slotIdx, s, 0], ySgn > 0
                );
            }
            else
            {
                // Solid armored spine bulkhead
                mb.addBox([sxMid, wy, wallH * 0.5], len * 0.5, 0.45, wallH * 0.5, MatTunnelWall, slotIdx, armorPlate);
            }
        }

        // 4) Heavy Ribbed Armor Frame Arches & Exterior Dreadnought Hull Fins (makes outside silhouette unmistakable!)
        mb.addBox([sx0 + 0.65, 0.0, hh + 1.4], 0.72, hw * 0.78, 0.65, MatHullArmor, slotIdx, armorPlate);
        mb.addBox([sx0 + 0.65, 0.0, -1.65], 0.72, hw + 1.8, 0.85, MatHullArmor, slotIdx, armorDark);
        for (const ySgn of [-1, 1])
        {
            // Exterior armored ribs, radiator fins & engine pods on hull flanks
            mb.addBox([sxMid, ySgn * (hw + 2.4), hh * 0.45], len * 0.46, 1.35, hh * 0.36, MatHullArmor, slotIdx, armorDark);
            mb.addBox([sxMid, ySgn * (hw + 3.8), hh * 0.50], len * 0.38, 0.32, 0.65, MatHullArmor, slotIdx, wallLight);
            if (s % 2 === 0)
            {
                mb.addBox([sxMid, ySgn * (hw + 3.85), hh * 0.82], 1.4, 0.18, 0.18, MatGlowCyan, slotIdx, cyanGlow);
            }
        }
    }

    // Stern Thruster Bells on Section 0 & Bow Escape Pod Bridge Spire on Section 9
    if (slotIdx === 0)
    {
        for (const ey of [-12.0, 0.0, 12.0])
        {
            mb.addPrismTube([x0 - 16.0, ey, 6.0], [x0 + 2.0, ey, 6.0], 4.8, 3.4, 10, MatHullArmor, slotIdx, armorDark);
            mb.addPrismTube([x0 - 16.2, ey, 6.0], [x0 - 14.5, ey, 6.0], 3.9, 3.6, 10, MatGlowCyan, slotIdx, cyanGlow);
        }
    }
    if (slotIdx === 9)
    {
        // Towering Bow Command Bridge & Escape Pod Launch Spine
        mb.addBox([x1 - 24.0, 0.0, hh + 8.5], 18.0, 10.5, 6.8, MatHullArmor, slotIdx, armorPlate);
        mb.addBox([x1 - 8.0, 0.0, hh + 8.5], 2.5, 8.2, 2.2, MatGlowCyan, slotIdx, cyanGlow);
        mb.addBox([x1 + 14.0, 0.0, 4.5], 14.0, 6.5, 5.2, MatHullArmor, slotIdx, armorDark);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                      2) DYNAMIC MESH ASSETS (AIRLOCK DOORS, RACERS, CARGO, SWING GIRDERS, ASTEROIDS, EARTH)
//------------------------------------------------------------------------------------------------------------------------

function buildAirlockLeafMesh()
{
    const mb = new ShipMeshBuilder();
    const steel = [0.28, 0.31, 0.36];
    const dark  = [0.14, 0.16, 0.19];
    const warn  = [1.0, 0.60, 0.12];
    // Single blast-door leaf (height 11.2m, width 6.2m, thickness 0.8m; origin at inner meeting seam)
    mb.addBox([0.0, 3.1, 5.5], 0.40, 3.1, 5.5, MatHullArmor, 0, steel);
    mb.addBox([0.0, 3.1, 5.5], 0.48, 2.6, 0.65, MatSteelGirder, 0, dark);
    mb.addBox([0.0, 0.16, 5.5], 0.46, 0.16, 5.2, MatGlowAmber, 0, warn);
    return mb.buildGpuBuffers();
}

function buildSciFiRacerMesh(paintCol)
{
    const mb = new ShipMeshBuilder();
    const darkTrim = [0.11, 0.12, 0.15];
    const glassCol = [0.12, 0.22, 0.34];
    const glowCyan = [0.15, 0.92, 1.0];
    const headCol  = [1.0, 0.97, 0.88];

    // Sleek futuristic magnetic-grip interceptor (+X forward, ~5.2m long)
    mb.addBox([0.0, 0.0, 0.56], 2.45, 1.06, 0.26, MatRacerPaint, 0, paintCol);
    mb.addBox([1.75, 0.0, 0.50], 0.85, 0.82, 0.16, MatRacerPaint, 0, paintCol); // Aero nose
    mb.addBox([-0.25, 0.0, 1.02], 1.15, 0.72, 0.24, MatRacerPaint, 0, glassCol); // Canopy
    mb.addBox([-2.25, 0.0, 1.18], 0.28, 1.14, 0.08, MatSteelGirder, 0, darkTrim); // Rear wing
    mb.addBox([2.55, -0.68, 0.52], 0.08, 0.20, 0.09, MatGlowCyan, 0, headCol);
    mb.addBox([2.55,  0.68, 0.52], 0.08, 0.20, 0.09, MatGlowCyan, 0, headCol);
    mb.addBox([-2.48, -0.62, 0.62], 0.12, 0.24, 0.14, MatGlowCyan, 0, glowCyan);
    mb.addBox([-2.48,  0.62, 0.62], 0.12, 0.24, 0.14, MatGlowCyan, 0, glowCyan);
    for (const wx of [1.45, -1.45])
    {
        for (const wy of [-1.02, 1.02])
        {
            mb.addPrismTube([wx, wy - 0.14, 0.34], [wx, wy + 0.14, 0.34], 0.34, 0.34, 8, MatFloorDeck, 0, darkTrim);
        }
    }
    return mb.buildGpuBuffers();
}

function buildCargoContainerMesh(paintCol)
{
    const mb = new ShipMeshBuilder();
    const frameCol = [0.22, 0.24, 0.28];
    mb.addBox([0.0, 0.0, 1.45], 2.75, 1.35, 1.42, MatCargoPaint, 0, paintCol);
    for (const rx of [-2.4, -0.8, 0.8, 2.4])
    {
        mb.addBox([rx, 0.0, 1.45], 0.12, 1.40, 1.48, MatSteelGirder, 0, frameCol);
    }
    mb.addBox([0.0, 0.0, 2.90], 2.55, 1.15, 0.08, MatGlowAmber, 0, [1.0, 0.64, 0.15]);
    return mb.buildGpuBuffers();
}

function buildSwingingGirderMesh()
{
    const mb = new ShipMeshBuilder();
    const steel = [0.46, 0.34, 0.20];
    const warn  = [1.0, 0.58, 0.12];
    // Hanging beam pivoted at origin (0,0,0), extending down -10.5m along -Z
    mb.addPrismTube([0.0, 0.0, 0.0], [0.0, 0.0, -10.2], 0.38, 0.32, 6, MatSteelGirder, 0, steel);
    mb.addBox([0.0, 0.0, -10.2], 1.25, 3.6, 0.65, MatSteelGirder, 0, steel);
    mb.addBox([0.0, 0.0, -10.2], 1.32, 0.45, 0.72, MatGlowAmber, 0, warn);
    return mb.buildGpuBuffers();
}

function buildAsteroidMesh(seed)
{
    const mb = new ShipMeshBuilder();
    const rng = mulberry32(seed);
    mb.addIcoSphere([0, 0, 0], 1.0, MatAsteroidRock, 0, [0.36, 0.33, 0.30], rng, 0.34);
    return mb.buildGpuBuffers();
}

function buildExplosionOrbMesh()
{
    const mb = new ShipMeshBuilder();
    const rng = mulberry32(9911);
    mb.addIcoSphere([0, 0, 0], 1.0, MatExplosionFire, 0, [1.0, 0.52, 0.12], rng, 0.28);
    return mb.buildGpuBuffers();
}

function buildAirVentStreamMesh()
{
    const mb = new ShipMeshBuilder();
    // Tapered decompression stream cone pointing +Y (length 18m)
    mb.addPrismTube([0, 0, 0], [0, 18.0, 0], 0.45, 3.4, 8, MatAirVentStream, 0, [0.76, 0.92, 1.0]);
    return mb.buildGpuBuffers();
}

function buildEarthGlobeMesh()
{
    const mb = new ShipMeshBuilder();
    // High-subdivision curved Earth horizon sphere (radius = 1800m, centered at [0, 0, -1980])
    const r = 1800.0;
    const cz = -1980.0;
    const segU = 36, segV = 18;
    for (let iv = 0; iv < segV; iv++)
    {
        const t0 = (iv / segV) * Math.PI * 0.42;
        const t1 = ((iv + 1) / segV) * Math.PI * 0.42;
        const z0 = cz + Math.cos(t0) * r, rad0 = Math.sin(t0) * r;
        const z1 = cz + Math.cos(t1) * r, rad1 = Math.sin(t1) * r;
        for (let iu = 0; iu < segU; iu++)
        {
            const a0 = (iu / segU) * Math.PI * 2.0;
            const a1 = ((iu + 1) / segU) * Math.PI * 2.0;
            const p00 = [Math.cos(a0) * rad0, Math.sin(a0) * rad0, z0];
            const p10 = [Math.cos(a1) * rad0, Math.sin(a1) * rad0, z0];
            const p11 = [Math.cos(a1) * rad1, Math.sin(a1) * rad1, z1];
            const p01 = [Math.cos(a0) * rad1, Math.sin(a0) * rad1, z1];
            mb.addQuad(p00, p01, p11, p10, [iu / segU, iv / segV], [iu / segU, (iv + 1) / segV], [(iu + 1) / segU, (iv + 1) / segV], [(iu + 1) / segU, iv / segV], MatEarthGlobe, 0, [0.12, 0.36, 0.72]);
        }
    }
    return mb.buildGpuBuffers();
}

export function buildLevel2MegashipScene()
{
    const shipMb = new ShipMeshBuilder();
    const glassMb = new ShipMeshBuilder();

    const sectionKinds = [
        "hangar",  // 0: Stern Reactor Hangar
        "tunnel",  // 1: Observation Tunnel A
        "breach",  // 2: Breached Cargo Bay Alpha (air pressure / asteroid impacts)
        "tunnel",  // 3: Detachable Spine Corridor B
        "cargo",   // 4: Mid-Ship Reactor Cargo Junction (swinging girders)
        "tunnel",  // 5: Panoramic Observation Tunnel C
        "cargo",   // 6: Detachable Heavy Cargo Hold Beta
        "tunnel",  // 7: Airlock Gauntlet Tunnel
        "breach",  // 8: Shattered Spine Breach & Gap Jump
        "hangar",  // 9: Bow Escape Pod Finish Hangar
    ];

    for (let s = 0; s < ShipSpec.sectionCount; s++)
    {
        const x0 = ShipSpec.xMin + s * ShipSpec.sectionLength;
        const x1 = x0 + ShipSpec.sectionLength;
        buildOctagonalCorridorSection(shipMb, glassMb, x0, x1, s, sectionKinds[s]);
    }

    const staticShipGpu = shipMb.buildGpuBuffers();
    const glassGpu = glassMb.buildGpuBuffers();

    return {
        staticShipGpu,
        glassGpu,
        earthMesh: buildEarthGlobeMesh(),
        airlockLeafMesh: buildAirlockLeafMesh(),
        racerMeshes: {
            racerCyan: buildSciFiRacerMesh([0.10, 0.78, 0.96]),
            racerRed:  buildSciFiRacerMesh([0.90, 0.22, 0.18]),
            racerGold: buildSciFiRacerMesh([0.92, 0.68, 0.16]),
            racerLime: buildSciFiRacerMesh([0.24, 0.84, 0.38]),
        },
        cargoMeshes: {
            cargoOrange: buildCargoContainerMesh([0.82, 0.36, 0.14]),
            cargoBlue:   buildCargoContainerMesh([0.18, 0.44, 0.72]),
        },
        swingGirderMesh: buildSwingingGirderMesh(),
        asteroidMesh: buildAsteroidMesh(7717),
        explosionMesh: buildExplosionOrbMesh(),
        airVentMesh: buildAirVentStreamMesh(),
        stats: {
            shipVertices: staticShipGpu.vertexCount + glassGpu.vertexCount,
            shipTriangles: staticShipGpu.triangleCount + glassGpu.triangleCount,
            sections: ShipSpec.sectionCount,
        },
    };
}
