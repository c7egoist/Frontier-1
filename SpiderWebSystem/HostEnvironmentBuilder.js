/*============================================================================================================================================
                                               HOSTENVIRONMENTBUILDER.JS
============================================================================================================================================*/
// Procedural 3D Host Environments Matching the 4 Reference Studies + Triangle Surface Collider for Web Raycasting.
// Material IDs:
//   0 = Earthen Soil / Rock   1 = Dark Cavern Slab   2 = Mossy Bark / Root   3 = Grass Blade
//   4 = Egg-Sac Dimpled Silk  5 = Hanging Cocoon Pod 6 = Arachnid Chitin

import {
    SeededRandom,
    fbm3D,
    noise3D,
    vAdd,
    vSub,
    vScale,
    vNorm,
    vCross,
    HostSurfaceCollider,
} from "./WebMathKernel.js";

export const HostSceneSpecs = {
    funnel_burrow: {
        id: "funnel_burrow",
        label: "1 · Funnel Burrow (Ref 1)",
        sunDir: [0.36, -0.58, 0.72],
        sunColor: [1.0, 0.96, 0.90],
        ambColor: [0.16, 0.20, 0.25],
        fogColor: [0.05, 0.06, 0.08],
        camPos: [0.0, -7.2, 2.5],
        camYaw: 1.57,
        camPitch: -0.22,
        funnelMouth: [0.0, 0.15, 0.42],
        funnelThroat: [0.18, 3.65, -0.55],
        funnelRadius: 1.35,
        sheetZones: [
            { center: [0.0, -0.35, 0.28], uAxis: [1, 0, 0], vAxis: [0, 0.85, 0.52], halfU: 4.8, halfV: 2.6, sag: 0.28, holes: 4 },
        ],
        drapeWalls: [
            { p0: [-4.2, -1.6, 2.2], p1: [4.2, -1.5, 2.1], p2: [-3.8, 0.9, 0.1], p3: [3.9, 0.8, 0.1], sag: 0.42 },
        ],
        cavityCenter: [0.0, 0.8, 0.2],
        spiderPos: [0.08, 0.78, -0.02],
        spiderScale: 0.55,
    },
    brood_canopy: {
        id: "brood_canopy",
        label: "2 · Brood Canopy & Cocoons (Ref 2)",
        sunDir: [-0.45, -0.40, 0.80],
        sunColor: [0.85, 0.93, 1.0],
        ambColor: [0.14, 0.18, 0.24],
        fogColor: [0.03, 0.04, 0.06],
        camPos: [0.2, -8.4, 2.1],
        camYaw: 1.55,
        camPitch: -0.08,
        funnelMouth: [-2.4, 1.6, 1.5],
        funnelThroat: [-3.2, 4.4, 1.8],
        funnelRadius: 1.05,
        sheetZones: [
            { center: [0.0, 0.0, 2.6], uAxis: [1, 0.06, 0], vAxis: [0, 0.95, 0.28], halfU: 5.5, halfV: 3.4, sag: 0.45, holes: 7 },
            { center: [0.2, 0.4, 0.7], uAxis: [1, -0.05, 0], vAxis: [0, 0.92, -0.32], halfU: 5.0, halfV: 3.0, sag: 0.36, holes: 6 },
        ],
        drapeWalls: [
            { p0: [-4.8, -1.8, 4.4], p1: [4.8, -1.5, 4.3], p2: [-4.2, 2.0, 0.4], p3: [4.3, 1.8, 0.5], sag: 0.65 },
            { p0: [-4.4, 1.4, 4.1], p1: [4.5, 1.6, 4.0], p2: [-4.0, -0.5, 0.3], p3: [4.1, -0.4, 0.4], sag: 0.55 },
        ],
        cavityCenter: [0.0, 0.2, 1.8],
        spiderPos: [-0.7, -0.4, 1.45],
        spiderScale: 0.85,
    },
    sunlit_cavern: {
        id: "sunlit_cavern",
        label: "3 · Sunlit Cavern & Egg Sacs (Ref 3)",
        sunDir: [0.44, -0.24, 0.86],
        sunColor: [1.0, 0.95, 0.82],
        ambColor: [0.10, 0.11, 0.14],
        fogColor: [0.025, 0.028, 0.032],
        camPos: [0.0, -9.5, 2.6],
        camYaw: 1.57,
        camPitch: -0.04,
        funnelMouth: [2.9, 1.4, 2.7],
        funnelThroat: [4.2, 3.8, 3.1],
        funnelRadius: 1.15,
        sheetZones: [
            { center: [-0.2, 0.2, 2.3], uAxis: [0.95, 0.12, -0.28], vAxis: [0, 0.92, 0.38], halfU: 4.8, halfV: 3.1, sag: 0.52, holes: 5 },
        ],
        drapeWalls: [
            { p0: [-3.9, -0.6, 5.2], p1: [4.1, 0.5, 5.4], p2: [-2.6, 0.3, 0.9], p3: [3.2, 0.8, 1.2], sag: 0.85 },
            { p0: [-2.8, 1.4, 4.8], p1: [3.8, 1.6, 4.9], p2: [-2.2, 1.5, 1.3], p3: [2.8, 1.7, 1.5], sag: 0.65 },
        ],
        cavityCenter: [0.3, 0.8, 2.5],
        spiderPos: [-2.25, -0.45, 1.48],
        spiderScale: 0.42,
    },
    sheet_hollow: {
        id: "sheet_hollow",
        label: "4 · Tarantula Sheet Hollow (Ref 4)",
        sunDir: [-0.32, -0.42, 0.85],
        sunColor: [0.92, 0.96, 1.0],
        ambColor: [0.11, 0.13, 0.16],
        fogColor: [0.02, 0.025, 0.035],
        camPos: [-0.3, -7.8, 2.6],
        camYaw: 1.55,
        camPitch: -0.24,
        funnelMouth: [-2.6, 1.2, 1.05],
        funnelThroat: [-4.5, 3.4, 0.65],
        funnelRadius: 1.25,
        sheetZones: [
            { center: [0.0, -0.2, 1.25], uAxis: [0.98, 0.18, -0.06], vAxis: [-0.15, 0.94, 0.28], halfU: 5.4, halfV: 3.3, sag: 0.34, holes: 9 },
            { center: [0.6, 0.6, 0.65], uAxis: [0.98, -0.10, 0.04], vAxis: [0.1, 0.95, 0.25], halfU: 4.8, halfV: 2.9, sag: 0.28, holes: 7 },
        ],
        drapeWalls: [
            { p0: [-4.6, -1.2, 2.8], p1: [4.2, -0.6, 2.4], p2: [-3.9, 1.8, 0.4], p3: [4.0, 1.6, 0.3], sag: 0.48 },
        ],
        cavityCenter: [-1.4, 0.8, 0.8],
        spiderPos: [1.15, -0.35, 1.15],
        spiderScale: 0.68,
    },
};

class HostMeshBuilder
{
    constructor()
    {
        this.verts = [];
        this.indices = [];
    }

    pushTri(p0, p1, p2, n0, n1, n2, matId, col)
    {
        const base = this.verts.length / 12;
        const pts = [p0, p1, p2];
        const nms = [n0, n1, n2];
        for (let i = 0; i < 3; i++)
        {
            this.verts.push(
                pts[i][0], pts[i][1], pts[i][2],
                nms[i][0], nms[i][1], nms[i][2],
                i === 1 ? 1.0 : 0.0, i === 2 ? 1.0 : 0.0,
                matId,
                col[0], col[1], col[2]
            );
        }
        this.indices.push(base, base + 1, base + 2);
    }

    addDisplacedSphere(center, rx, ry, rz, segU, segV, matId, col, noiseAmp = 0.22, noiseFreq = 1.6, seedOff = 0.0)
    {
        const ringVerts = [];
        for (let iv = 0; iv <= segV; iv++)
        {
            const phi = (iv / segV) * Math.PI;
            const sinP = Math.sin(phi);
            const cosP = Math.cos(phi);
            const row = [];
            for (let iu = 0; iu <= segU; iu++)
            {
                const th = (iu / segU) * Math.PI * 2.0;
                const dx = sinP * Math.cos(th);
                const dy = sinP * Math.sin(th);
                const dz = cosP;
                const n = fbm3D(dx * noiseFreq + seedOff, dy * noiseFreq + seedOff * 1.7, dz * noiseFreq, 3);
                const disp = 1.0 + (n - 0.45) * noiseAmp;
                const pos = [
                    center[0] + dx * rx * disp,
                    center[1] + dy * ry * disp,
                    center[2] + dz * rz * disp,
                ];
                row.push({ pos, nrm: vNorm([dx / rx, dy / ry, dz / rz]) });
            }
            ringVerts.push(row);
        }

        for (let iv = 0; iv < segV; iv++)
        {
            for (let iu = 0; iu < segU; iu++)
            {
                const a = ringVerts[iv][iu];
                const b = ringVerts[iv + 1][iu];
                const c = ringVerts[iv + 1][iu + 1];
                const d = ringVerts[iv][iu + 1];
                this.pushTri(a.pos, b.pos, c.pos, a.nrm, b.nrm, c.nrm, matId, col);
                this.pushTri(a.pos, c.pos, d.pos, a.nrm, c.nrm, d.nrm, matId, col);
            }
        }
    }

    addTaperedTube(pathPts, radii, sides, matId, col, noiseAmp = 0.08)
    {
        if (pathPts.length < 2) return;
        const rings = [];
        for (let i = 0; i < pathPts.length; i++)
        {
            const p = pathPts[i];
            const prev = pathPts[Math.max(0, i - 1)];
            const next = pathPts[Math.min(pathPts.length - 1, i + 1)];
            const tan = vNorm(vSub(next, prev));
            const refUp = Math.abs(tan[2]) < 0.9 ? [0, 0, 1] : [1, 0, 0];
            const right = vNorm(vCross(tan, refUp));
            const up = vNorm(vCross(right, tan));
            const r = radii[i];
            const ring = [];
            for (let s = 0; s <= sides; s++)
            {
                const ang = (s / sides) * Math.PI * 2.0;
                const ca = Math.cos(ang), sa = Math.sin(ang);
                const dir = vAdd(vScale(right, ca), vScale(up, sa));
                const jit = 1.0 + (noise3D(p[0] * 2.0 + ca, p[1] * 2.0 + sa, p[2] * 2.0) - 0.5) * noiseAmp;
                ring.push({
                    pos: vAdd(p, vScale(dir, r * jit)),
                    nrm: dir,
                });
            }
            rings.push(ring);
        }
        for (let i = 0; i < rings.length - 1; i++)
        {
            for (let s = 0; s < sides; s++)
            {
                const a = rings[i][s];
                const b = rings[i + 1][s];
                const c = rings[i + 1][s + 1];
                const d = rings[i][s + 1];
                this.pushTri(a.pos, b.pos, c.pos, a.nrm, b.nrm, c.nrm, matId, col);
                this.pushTri(a.pos, c.pos, d.pos, a.nrm, c.nrm, d.nrm, matId, col);
            }
        }
    }

    addTerrainPatch(xMin, xMax, yMin, yMax, nx, ny, heightFn, matId, col)
    {
        const grid = [];
        for (let iy = 0; iy <= ny; iy++)
        {
            const row = [];
            const ty = iy / ny;
            const y = yMin + (yMax - yMin) * ty;
            for (let ix = 0; ix <= nx; ix++)
            {
                const tx = ix / nx;
                const x = xMin + (xMax - xMin) * tx;
                const z = heightFn(x, y);
                row.push([x, y, z]);
            }
            grid.push(row);
        }
        const eps = 0.08;
        for (let iy = 0; iy < ny; iy++)
        {
            for (let ix = 0; ix < nx; ix++)
            {
                const p00 = grid[iy][ix];
                const p10 = grid[iy][ix + 1];
                const p11 = grid[iy + 1][ix + 1];
                const p01 = grid[iy + 1][ix];
                const n00 = vNorm([heightFn(p00[0] - eps, p00[1]) - heightFn(p00[0] + eps, p00[1]), heightFn(p00[0], p00[1] - eps) - heightFn(p00[0], p00[1] + eps), 2 * eps]);
                const n10 = vNorm([heightFn(p10[0] - eps, p10[1]) - heightFn(p10[0] + eps, p10[1]), heightFn(p10[0], p10[1] - eps) - heightFn(p10[0], p10[1] + eps), 2 * eps]);
                const n11 = vNorm([heightFn(p11[0] - eps, p11[1]) - heightFn(p11[0] + eps, p11[1]), heightFn(p11[0], p11[1] - eps) - heightFn(p11[0], p11[1] + eps), 2 * eps]);
                const n01 = vNorm([heightFn(p01[0] - eps, p01[1]) - heightFn(p01[0] + eps, p01[1]), heightFn(p01[0], p01[1] - eps) - heightFn(p01[0], p01[1] + eps), 2 * eps]);
                this.pushTri(p00, p10, p11, n00, n10, n11, matId, col);
                this.pushTri(p00, p11, p01, n00, n11, n01, matId, col);
            }
        }
    }

    finalize()
    {
        return {
            vertices: new Float32Array(this.verts),
            indices: new Uint32Array(this.indices),
        };
    }
}

function addProceduralSpider(mb, pos, scale, facingYaw)
{
    const cy = Math.cos(facingYaw), sy = Math.sin(facingYaw);
    const xf = (lx, ly, lz) => [
        pos[0] + (lx * cy - ly * sy) * scale,
        pos[1] + (lx * sy + ly * cy) * scale,
        pos[2] + lz * scale,
    ];
    const chitinDark = [0.16, 0.11, 0.08];
    const chitinAmber = [0.46, 0.28, 0.14];

    // Cephalothorax + Abdomen
    mb.addDisplacedSphere(xf(0.0, 0.0, 0.24), 0.26 * scale, 0.34 * scale, 0.20 * scale, 10, 8, 6, chitinAmber, 0.12, 3.0, 1.0);
    mb.addDisplacedSphere(xf(0.0, 0.62, 0.34), 0.36 * scale, 0.50 * scale, 0.34 * scale, 12, 10, 6, chitinDark, 0.10, 3.2, 4.0);

    // 8 Articulated Legs (4 per side)
    const legAngles = [-0.85, -0.35, 0.15, 0.65];
    for (const side of [-1, 1])
    {
        for (let i = 0; i < 4; i++)
        {
            const a = legAngles[i];
            const root = xf(side * 0.18, -0.05 + i * 0.11, 0.22);
            const knee = xf(side * (0.68 + Math.cos(a) * 0.18), -0.15 + Math.sin(a) * 0.55, 0.66);
            const ankle = xf(side * (1.12 + Math.cos(a) * 0.14), -0.22 + Math.sin(a) * 0.95, 0.22);
            const foot = xf(side * (1.28 + Math.cos(a) * 0.10), -0.26 + Math.sin(a) * 1.10, -0.06);
            mb.addTaperedTube([root, knee, ankle, foot], [0.058 * scale, 0.044 * scale, 0.032 * scale, 0.016 * scale], 6, 6, chitinAmber, 0.06);
        }
    }
}

export function buildHostEnvironment(sceneId = "funnel_burrow", seed = 1337, showOrganics = true)
{
    const spec = HostSceneSpecs[sceneId] || HostSceneSpecs.funnel_burrow;
    const rng = new SeededRandom(seed);
    const mb = new HostMeshBuilder();
    const collider = new HostSurfaceCollider();
    const anchorSeeds = [];
    const cocoonTargets = [];

    if (sceneId === "funnel_burrow")
    {
        // Earthen slope with recessed circular-oval burrow mouth (Ref 1)
        mb.addTerrainPatch(-6.5, 6.5, -5.0, 5.0, 44, 36, (x, y) => {
            const slope = Math.max(0.0, y + 0.8) * 0.34;
            const dBurrow = Math.hypot(x * 0.85, (y - 0.6) * 0.95);
            const burrowPit = -1.65 * Math.exp(-(dBurrow * dBurrow) / 1.45);
            const rough = (fbm3D(x * 0.7, y * 0.7, 1.3, 4) - 0.5) * 0.55;
            return slope + burrowPit + rough;
        }, 0, [0.56, 0.50, 0.43]);

        // Surrounding earthen rim rocks & pebbles
        const rockPositions = [
            [-2.4, 0.2, 0.5, 1.4, 1.1, 0.85], [2.6, 0.4, 0.65, 1.5, 1.2, 0.9],
            [-3.5, -1.8, 0.15, 1.2, 1.0, 0.65], [3.3, -1.6, 0.2, 1.3, 0.9, 0.6],
            [-1.6, 2.2, 1.3, 1.6, 1.4, 1.1], [1.7, 2.4, 1.35, 1.5, 1.3, 1.05],
        ];
        rockPositions.forEach((rk, i) => {
            mb.addDisplacedSphere([rk[0], rk[1], rk[2]], rk[3], rk[4], rk[5], 12, 10, 0, [0.52, 0.47, 0.40], 0.34, 1.8, i * 3.1);
            anchorSeeds.push([rk[0], rk[1], rk[2] + rk[5] * 0.8]);
        });

        // Grass blade tufts on left bank (Ref 1)
        for (let g = 0; g < 16; g++)
        {
            const gx = -3.8 + rng.range(-0.6, 1.2);
            const gy = 0.2 + rng.range(-1.4, 1.6);
            const gz = 0.25 + Math.max(0.0, gy) * 0.3;
            const leanX = rng.range(0.4, 1.1);
            const leanY = rng.range(-0.5, 0.4);
            const pts = [
                [gx, gy, gz],
                [gx + leanX * 0.4, gy + leanY * 0.4, gz + 0.9],
                [gx + leanX * 0.85, gy + leanY * 0.85, gz + 1.75],
                [gx + leanX * 1.25, gy + leanY * 1.2, gz + 2.25],
            ];
            mb.addTaperedTube(pts, [0.055, 0.042, 0.024, 0.008], 4, 3, [0.36, 0.56, 0.22], 0.02);
            anchorSeeds.push(pts[2]);
        }
    }
    else if (sceneId === "brood_canopy")
    {
        // Floor rocks & gnarled root branches (Ref 2)
        mb.addTerrainPatch(-7.0, 7.0, -5.5, 5.5, 36, 30, (x, y) => {
            return (fbm3D(x * 0.6, y * 0.6, 2.2, 4) - 0.5) * 0.8 - 0.3;
        }, 1, [0.22, 0.24, 0.27]);

        // Twisted canopy branches & root pillars creating multi-layer web anchor framework
        const branches = [
            [[-5.2, -2.0, 0.0], [-4.2, -0.8, 2.4], [-2.5, 0.2, 4.1], [0.0, 0.8, 4.7], [2.8, 0.4, 4.2], [4.9, -0.6, 1.8]],
            [[-4.8, 1.8, 0.2], [-3.1, 2.1, 2.8], [-0.8, 2.5, 4.2], [1.9, 2.3, 3.8], [4.5, 1.9, 1.2]],
            [[-4.5, -2.2, 3.6], [-2.0, -1.9, 3.2], [0.5, -1.6, 3.8], [3.2, -1.9, 3.4], [5.1, -1.5, 2.9]],
            [[-4.4, 0.1, 0.2], [-3.8, 0.2, 1.4], [-2.9, 0.5, 2.2]],
            [[4.4, 0.2, 0.1], [3.7, 0.3, 1.5], [2.8, 0.6, 2.4]],
        ];
        branches.forEach((pts) => {
            const radii = pts.map((_, idx) => 0.36 - idx * 0.035);
            mb.addTaperedTube(pts, radii, 8, 2, [0.20, 0.18, 0.16], 0.24);
            pts.forEach(p => anchorSeeds.push(p));
        });

        // Hanging silk-wrapped cocoon pods (Ref 2)
        if (showOrganics)
        {
            const cocoons = [
                [-2.4, -0.6, 2.8, 0.32, 0.95], [-1.3, 0.4, 3.1, 0.36, 1.05],
                [0.2, -0.8, 2.6, 0.30, 0.92],  [1.4, 0.6, 2.9, 0.34, 1.02],
                [2.5, -0.3, 3.2, 0.33, 0.96],  [-0.5, 1.4, 2.5, 0.28, 0.88],
                [0.8, 1.3, 2.4, 0.31, 0.90],   [-2.8, 1.1, 2.3, 0.27, 0.82],
            ];
            cocoons.forEach((c, i) => {
                mb.addDisplacedSphere([c[0], c[1], c[2]], c[3], c[3] * 0.9, c[4], 10, 10, 5, [0.78, 0.82, 0.88], 0.22, 2.8, i * 4.2);
                cocoonTargets.push([c[0], c[1], c[2] + c[4] * 0.85]);
                cocoonTargets.push([c[0], c[1], c[2] - c[4] * 0.85]);
            });
        }
    }
    else if (sceneId === "sunlit_cavern")
    {
        // Jagged cavern floor + dark pebble piles (Ref 3)
        mb.addTerrainPatch(-7.5, 7.5, -6.0, 6.0, 38, 32, (x, y) => {
            return (fbm3D(x * 0.55, y * 0.55, 3.7, 4) - 0.5) * 0.95 - 0.15;
        }, 1, [0.14, 0.15, 0.17]);

        // Jagged diagonal ceiling cliff slabs framing sunlit shaft (Ref 3)
        const cliffs = [
            [-4.2, 0.2, 5.4, 2.6, 1.9, 1.8], [-2.1, 0.6, 5.9, 2.1, 1.7, 1.6],
            [4.5, 0.8, 4.6, 2.4, 2.1, 2.4],  [4.8, 1.2, 2.1, 2.2, 2.0, 2.1],
            [-4.6, 0.4, 2.3, 2.0, 1.8, 2.0], [2.4, 2.4, 1.5, 1.8, 1.5, 1.5],
        ];
        cliffs.forEach((rk, i) => {
            mb.addDisplacedSphere([rk[0], rk[1], rk[2]], rk[3], rk[4], rk[5], 10, 8, 1, [0.18, 0.19, 0.21], 0.46, 1.5, i * 2.7);
            anchorSeeds.push([rk[0] * 0.75, rk[1], rk[2] - rk[5] * 0.3]);
        });

        // Dimpled Egg-Sac Mound on lower-left + dark stone cluster on right (Ref 3)
        if (showOrganics)
        {
            const eggSacs = [
                [-2.2, -0.5, 0.85, 0.72], [-1.5, -0.2, 0.68, 0.54], [-2.8, -0.1, 0.62, 0.50],
                [-2.3, 0.2, 0.48, 0.42],  [-1.9, -1.0, 0.52, 0.44], [-2.9, -0.8, 0.50, 0.42],
            ];
            eggSacs.forEach((es, i) => {
                mb.addDisplacedSphere([es[0], es[1], es[2]], es[3], es[3] * 0.95, es[3] * 0.92, 14, 12, 4, [0.88, 0.87, 0.84], 0.14, 6.5, i * 5.0);
                anchorSeeds.push([es[0], es[1], es[2] + es[3] * 0.7]);
            });
        }
        for (let p = 0; p < 12; p++)
        {
            const px = 1.6 + (p % 4) * 0.85 + rng.signed(0.2);
            const py = -1.2 + Math.floor(p / 4) * 0.9 + rng.signed(0.2);
            const r = 0.42 + (p % 3) * 0.16;
            mb.addDisplacedSphere([px, py, 0.35 + (p % 2) * 0.3], r, r * 0.85, r * 0.75, 10, 8, 1, [0.16, 0.17, 0.19], 0.22, 2.4, p);
            anchorSeeds.push([px, py, 0.8]);
        }
    }
    else
    {
        // Tarantula Sheet Hollow (Ref 4): Mossy bark & sunken dark crevices
        mb.addTerrainPatch(-7.0, 7.0, -5.5, 5.5, 40, 32, (x, y) => {
            const ridge = Math.sin(x * 0.65) * 0.55 + Math.cos(y * 0.8) * 0.35;
            const hollow = -1.1 * Math.exp(-((x + 2.2) ** 2 + (y - 1.1) ** 2) / 2.2);
            return ridge + hollow + (fbm3D(x * 0.8, y * 0.8, 5.1, 4) - 0.5) * 0.65;
        }, 2, [0.26, 0.22, 0.18]);

        const barkRoots = [
            [[-5.0, -2.0, 0.4], [-3.2, -1.1, 1.5], [-1.0, -0.4, 1.8], [1.4, -0.8, 1.4], [4.2, -1.2, 2.0]],
            [[-4.8, 1.8, 0.9], [-2.5, 1.9, 1.9], [0.4, 2.1, 2.2], [3.2, 1.7, 1.8], [5.0, 1.4, 1.2]],
            [[-3.8, -0.4, 2.6], [-2.2, 0.2, 2.4], [0.2, 0.6, 2.2]],
        ];
        barkRoots.forEach((pts) => {
            mb.addTaperedTube(pts, pts.map((_, idx) => 0.45 - idx * 0.04), 8, 2, [0.24, 0.21, 0.18], 0.28);
            pts.forEach(p => anchorSeeds.push(p));
        });
    }

    if (showOrganics && spec.spiderPos)
    {
        addProceduralSpider(mb, spec.spiderPos, spec.spiderScale, sceneId === "sunlit_cavern" ? 0.6 : -0.4);
    }

    const mesh = mb.finalize();
    collider.addIndexedMesh(mesh.vertices, mesh.indices, "host", 12);

    return {
        spec,
        mesh,
        collider,
        anchorSeeds,
        cocoonTargets,
    };
}
