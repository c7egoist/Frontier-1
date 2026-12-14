/*============================================================================================================================================
                                               PROCEDURALNODEGRAPH.JS
============================================================================================================================================*/
// Modular Procedural Spider-Web Generation System:
//   Node 1: SurfaceAnchorRaycastNode    - Raycasts host 3D geometry to discover real crevices, rims, tips & spans
//   Node 2: FunnelRetreatGeneratorNode  - Hyperbolic funnel retreat tunnel + radiating apron splines + spiral throat lining
//   Node 3: DenseSheetMeshNode          - Delaunay-triangulated multi-layer sheet webs with torn oval holes & surface drape
//   Node 4: DrapedCurtainSheetNode      - Gravity-catenary translucent silk curtains suspended across cavern walls/branches
//   Node 5: CavityTangleWebNode         - Opposing-ray crevice & cavity 3D volumetric silk tangle networks
//   Node 6: IrregularPolygonalWebNode   - Delaunay + Voronoi dual irregular polygonal web cells & Y-junction tension solver
//   Node 7: MultiLayerInstancerNode     - Procedural array layering, spline tube extrusion & dust/dew mote instancing

import {
    SeededRandom,
    clamp,
    lerp,
    smoothstep,
    fbm3D,
    noise3D,
    vAdd,
    vSub,
    vScale,
    vLerp,
    vDot,
    vCross,
    vLen,
    vDist,
    vNorm,
    computeDelaunayUV,
    sampleCatenaryCurve,
    evalCatmullRom,
} from "./WebMathKernel.js";

export function createDefaultPipelineNodes()
{
    return [
        {
            id: "surface_raycast",
            name: "Surface Anchor Raycaster",
            stage: "01 · Sampler",
            enabled: true,
            params: { rayCount: 180, maxReach: 9.5, adhesionOffset: 0.04 },
            stats: { items: 0, ms: 0 },
        },
        {
            id: "funnel_retreat",
            name: "Funnel Retreat Generator",
            stage: "02 · Funnel",
            enabled: true,
            params: { apronRadius: 2.8, throatDepth: 3.4, spiralRings: 18, radialGuides: 28, sag: 0.24 },
            stats: { items: 0, ms: 0 },
        },
        {
            id: "dense_sheet",
            name: "Dense Sheet & Torn Holes",
            stage: "03 · Sheet",
            enabled: true,
            params: { pointDensity: 120, holeCount: 6, holeSize: 0.58, drapeSag: 0.34, surfaceConform: 0.65 },
            stats: { items: 0, ms: 0 },
        },
        {
            id: "draped_curtain",
            name: "Draped Tension Curtains",
            stage: "04 · Drape",
            enabled: true,
            params: { subdivisionsU: 22, subdivisionsV: 16, curtainSag: 0.72, rippleAmp: 0.14, edgeFray: 0.42 },
            stats: { items: 0, ms: 0 },
        },
        {
            id: "cavity_tangle",
            name: "Cavity & Crevice Tangles",
            stage: "05 · Cavity",
            enabled: true,
            params: { probeCount: 110, maxGap: 3.2, bridgeStrands: 64, sag: 0.20 },
            stats: { items: 0, ms: 0 },
        },
        {
            id: "irregular_poly",
            name: "Irregular Voronoi Polygon Web",
            stage: "06 · Polygon",
            enabled: true,
            params: { cellSeeds: 78, pruneRate: 0.18, tensionJitter: 0.24, yForkDepth: 2 },
            stats: { items: 0, ms: 0 },
        },
        {
            id: "multilayer_instancer",
            name: "Multi-Layer Array & Strands",
            stage: "07 · Instance",
            enabled: true,
            params: { layerCount: 4, layerSpread: 0.24, strandGauge: 0.011, microFibers: 160, dewMotes: 280 },
            stats: { items: 0, ms: 0 },
        },
    ];
}

export const WebPresets = {
    funnel_burrow: {
        label: "Funnel Burrow System",
        sceneId: "funnel_burrow",
        overrides: {
            funnel_retreat: { enabled: true, apronRadius: 3.2, throatDepth: 3.6, spiralRings: 22, radialGuides: 32, sag: 0.22 },
            dense_sheet: { enabled: true, pointDensity: 130, holeCount: 4, holeSize: 0.45, drapeSag: 0.26, surfaceConform: 0.78 },
            draped_curtain: { enabled: true, subdivisionsU: 20, subdivisionsV: 14, curtainSag: 0.45, rippleAmp: 0.10, edgeFray: 0.35 },
            cavity_tangle: { enabled: true, probeCount: 95, maxGap: 2.8, bridgeStrands: 48, sag: 0.18 },
            irregular_poly: { enabled: true, cellSeeds: 64, pruneRate: 0.22, tensionJitter: 0.22, yForkDepth: 2 },
            multilayer_instancer: { enabled: true, layerCount: 3, layerSpread: 0.18, strandGauge: 0.010, microFibers: 150, dewMotes: 240 },
        },
    },
    brood_canopy: {
        label: "Multi-Layer Brood Canopy",
        sceneId: "brood_canopy",
        overrides: {
            funnel_retreat: { enabled: true, apronRadius: 2.1, throatDepth: 2.8, spiralRings: 14, radialGuides: 20, sag: 0.28 },
            dense_sheet: { enabled: true, pointDensity: 155, holeCount: 8, holeSize: 0.64, drapeSag: 0.40, surfaceConform: 0.42 },
            draped_curtain: { enabled: true, subdivisionsU: 24, subdivisionsV: 16, curtainSag: 0.70, rippleAmp: 0.18, edgeFray: 0.50 },
            cavity_tangle: { enabled: true, probeCount: 140, maxGap: 3.8, bridgeStrands: 92, sag: 0.26 },
            irregular_poly: { enabled: true, cellSeeds: 96, pruneRate: 0.14, tensionJitter: 0.28, yForkDepth: 2 },
            multilayer_instancer: { enabled: true, layerCount: 5, layerSpread: 0.28, strandGauge: 0.012, microFibers: 230, dewMotes: 340 },
        },
    },
    sunlit_cavern: {
        label: "Draped Sunlit Cavern",
        sceneId: "sunlit_cavern",
        overrides: {
            funnel_retreat: { enabled: true, apronRadius: 2.4, throatDepth: 2.9, spiralRings: 16, radialGuides: 24, sag: 0.30 },
            dense_sheet: { enabled: true, pointDensity: 115, holeCount: 5, holeSize: 0.52, drapeSag: 0.48, surfaceConform: 0.55 },
            draped_curtain: { enabled: true, subdivisionsU: 26, subdivisionsV: 18, curtainSag: 0.92, rippleAmp: 0.20, edgeFray: 0.56 },
            cavity_tangle: { enabled: true, probeCount: 115, maxGap: 3.5, bridgeStrands: 76, sag: 0.24 },
            irregular_poly: { enabled: true, cellSeeds: 84, pruneRate: 0.20, tensionJitter: 0.24, yForkDepth: 2 },
            multilayer_instancer: { enabled: true, layerCount: 4, layerSpread: 0.26, strandGauge: 0.011, microFibers: 180, dewMotes: 320 },
        },
    },
    sheet_hollow: {
        label: "Tarantula Sheet & Holes",
        sceneId: "sheet_hollow",
        overrides: {
            funnel_retreat: { enabled: true, apronRadius: 2.9, throatDepth: 3.2, spiralRings: 20, radialGuides: 28, sag: 0.20 },
            dense_sheet: { enabled: true, pointDensity: 165, holeCount: 9, holeSize: 0.72, drapeSag: 0.30, surfaceConform: 0.74 },
            draped_curtain: { enabled: true, subdivisionsU: 22, subdivisionsV: 15, curtainSag: 0.50, rippleAmp: 0.12, edgeFray: 0.40 },
            cavity_tangle: { enabled: true, probeCount: 120, maxGap: 3.0, bridgeStrands: 72, sag: 0.16 },
            irregular_poly: { enabled: true, cellSeeds: 80, pruneRate: 0.16, tensionJitter: 0.20, yForkDepth: 2 },
            multilayer_instancer: { enabled: true, layerCount: 5, layerSpread: 0.16, strandGauge: 0.011, microFibers: 210, dewMotes: 260 },
        },
    },
};

//------------------------------------------------------------------------------------------------------------------------
//                                  SILK SHEET & RIBBON MESH ACCUMULATORS
//------------------------------------------------------------------------------------------------------------------------

class SilkSheetAccumulator
{
    constructor()
    {
        this.verts = [];   // 12 floats: pos(3), nrm(3), uv(2), opacity, edgeGlow, layerIdx, sheetKind
        this.indices = [];
    }

    addTriangle(p0, p1, p2, uv0, uv1, uv2, op0, op1, op2, eg0, eg1, eg2, layerIdx, sheetKind)
    {
        const n = vNorm(vCross(vSub(p1, p0), vSub(p2, p0)));
        const base = this.verts.length / 12;
        const pts = [p0, p1, p2];
        const uvs = [uv0, uv1, uv2];
        const ops = [op0, op1, op2];
        const egs = [eg0, eg1, eg2];
        for (let i = 0; i < 3; i++)
        {
            this.verts.push(
                pts[i][0], pts[i][1], pts[i][2],
                n[0], n[1], n[2],
                uvs[i][0], uvs[i][1],
                ops[i], egs[i], layerIdx, sheetKind
            );
        }
        this.indices.push(base, base + 1, base + 2);
    }

    finalize()
    {
        return {
            vertices: new Float32Array(this.verts),
            indices: new Uint32Array(this.indices),
            triCount: this.indices.length / 3,
        };
    }
}

class SilkStrandAccumulator
{
    constructor()
    {
        this.verts = [];   // 12 floats: pos(3), tan(3), alongU, acrossV, thickness, opacity, layerIdx, strandKind
        this.indices = [];
        this.polylines = []; // Retained for OBJ curve export & stats
    }

    // Extrudes a spline polyline into a cross-crossed dual-blade 3D silk ribbon so it catches anisotropic light from any angle!
    addSplineStrand(pts, thickness = 0.010, opacity = 0.78, layerIdx = 0, strandKind = 0)
    {
        if (pts.length < 2) return;
        this.polylines.push({ pts, thickness, opacity, layerIdx, strandKind });

        const totalSegs = pts.length - 1;
        for (const bladeAng of [0.0, Math.PI * 0.5])
        {
            const base = this.verts.length / 12;
            for (let i = 0; i < pts.length; i++)
            {
                const p = pts[i];
                const prev = pts[Math.max(0, i - 1)];
                const next = pts[Math.min(pts.length - 1, i + 1)];
                const tan = vNorm(vSub(next, prev));
                const refUp = Math.abs(tan[2]) < 0.92 ? [0, 0, 1] : [1, 0, 0];
                const b0 = vNorm(vCross(tan, refUp));
                const b1 = vNorm(vCross(tan, b0));
                const sideDir = vAdd(vScale(b0, Math.cos(bladeAng)), vScale(b1, Math.sin(bladeAng)));

                const alongU = i / totalSegs;
                const taper = 0.85 + 0.30 * Math.sin(alongU * Math.PI);
                const halfW = thickness * taper;

                const pL = vSub(p, vScale(sideDir, halfW));
                const pR = vAdd(p, vScale(sideDir, halfW));
                this.verts.push(
                    pL[0], pL[1], pL[2], tan[0], tan[1], tan[2], alongU, -1.0, thickness, opacity, layerIdx, strandKind,
                    pR[0], pR[1], pR[2], tan[0], tan[1], tan[2], alongU,  1.0, thickness, opacity, layerIdx, strandKind
                );
            }
            for (let i = 0; i < totalSegs; i++)
            {
                const a = base + i * 2;
                const b = a + 1;
                const c = a + 2;
                const d = a + 3;
                this.indices.push(a, b, c, b, d, c);
            }
        }
    }

    finalize()
    {
        return {
            vertices: new Float32Array(this.verts),
            indices: new Uint32Array(this.indices),
            strandCount: this.polylines.length,
            triCount: this.indices.length / 3,
        };
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                  PROCEDURAL NODE GRAPH EXECUTION ENGINE
//------------------------------------------------------------------------------------------------------------------------

export function executeProceduralWebGraph(hostEnv, nodes, seed = 1337)
{
    const t0 = performance.now();
    const rng = new SeededRandom(seed);
    const spec = hostEnv.spec;
    const collider = hostEnv.collider;

    const sheetAcc = new SilkSheetAccumulator();
    const strandAcc = new SilkStrandAccumulator();
    const anchors = [];
    const junctionPoints = [];
    const candidateStrands = []; // { pts, thickness, opacity, kind, layer }
    const motes = [];

    const getNode = (id) => nodes.find(n => n.id === id);

    // ── NODE 1: SURFACE ANCHOR RAYCASTER ─────────────────────────────────────────────────────────────────────────────
    const nRay = getNode("surface_raycast");
    if (nRay && nRay.enabled)
    {
        const sT = performance.now();
        const rayCount = Math.round(nRay.params.rayCount);
        const maxReach = nRay.params.maxReach;
        const offset = nRay.params.adhesionOffset;
        const origin = spec.cavityCenter;

        for (let i = 0; i < rayCount; i++)
        {
            // Fibonacci spherical distribution + downward bias to catch floor/rocks/walls
            const phi = Math.acos(1.0 - 2.0 * ((i + 0.5) / rayCount));
            const theta = Math.PI * (1.0 + Math.sqrt(5.0)) * i + rng.signed(0.25);
            const dir = vNorm([
                Math.sin(phi) * Math.cos(theta),
                Math.sin(phi) * Math.sin(theta),
                Math.cos(phi) - 0.18,
            ]);
            const hit = collider.raycast(origin, dir, maxReach);
            if (hit)
            {
                anchors.push({
                    pos: vAdd(hit.point, vScale(hit.normal, offset)),
                    normal: hit.normal,
                    dist: hit.dist,
                });
            }
        }
        // Include deterministic structural seed anchors (grass tips, cocoon tips, egg sacs, branch forks)
        for (const pt of hostEnv.anchorSeeds)
        {
            anchors.push({ pos: [...pt], normal: [0, 0, 1], dist: vDist(origin, pt) });
        }
        nRay.stats = { items: anchors.length, ms: +(performance.now() - sT).toFixed(2) };
    }

    // ── NODE 2: FUNNEL RETREAT GENERATOR (Ref 1) ─────────────────────────────────────────────────────────────────────
    const nFunnel = getNode("funnel_retreat");
    if (nFunnel && nFunnel.enabled)
    {
        const sT = performance.now();
        const mouth = spec.funnelMouth;
        const throat = spec.funnelThroat;
        const baseR = spec.funnelRadius;
        const apronR = nFunnel.params.apronRadius;
        const depthScale = nFunnel.params.throatDepth / 3.4;
        const rings = Math.round(nFunnel.params.spiralRings);
        const radialGuides = Math.round(nFunnel.params.radialGuides);
        const sag = nFunnel.params.sag;

        const axisDir = vNorm(vSub(throat, mouth));
        const actualThroat = vAdd(mouth, vScale(axisDir, vDist(mouth, throat) * depthScale));
        const refUp = Math.abs(axisDir[2]) < 0.92 ? [0, 0, 1] : [1, 0, 0];
        const right = vNorm(vCross(axisDir, refUp));
        const up = vNorm(vCross(right, axisDir));

        const segU = Math.max(18, radialGuides);
        const segV = rings;
        const grid = [];

        for (let iv = 0; iv <= segV; iv++)
        {
            // v=0 deep dark throat -> v=1 broad flaring apron mouth
            const tv = iv / segV;
            const flare = Math.pow(tv, 2.35);
            const rCur = lerp(baseR * 0.16, apronR, flare);
            const center = vLerp(actualThroat, mouth, Math.pow(tv, 0.85));
            const row = [];
            for (let iu = 0; iu <= segU; iu++)
            {
                const ang = (iu / segU) * Math.PI * 2.0;
                const lobe = 1.0 + 0.24 * Math.sin(ang * 3.0 + 0.7) + 0.18 * (fbm3D(Math.cos(ang) * 2.0, Math.sin(ang) * 2.0, tv * 3.0, 3) - 0.5);
                const ca = Math.cos(ang), sa = Math.sin(ang);
                const radialDir = vAdd(vScale(right, ca), vScale(up, sa));
                let p = vAdd(center, vScale(radialDir, rCur * lobe));

                // Apron rim settles toward surrounding rocks/soil via downward sag & raycast snap
                if (tv > 0.68)
                {
                    const apronT = (tv - 0.68) / 0.32;
                    p[2] -= sag * apronT * (0.4 + 0.6 * Math.max(0, -sa));
                    const downHit = collider.raycast(vAdd(p, [0, 0, 0.6]), [0, 0, -1], 2.2);
                    if (downHit && p[2] < downHit.point[2] + 0.15)
                    {
                        p[2] = lerp(p[2], downHit.point[2] + 0.06, apronT * 0.82);
                    }
                }
                row.push({ pos: p, tv, iu });
            }
            grid.push(row);
        }

        // Funnel sheet mesh (opacity peaks at dense silken lip tv~0.55, fades smoothly into dark inner throat & frayed outer apron)
        for (let iv = 0; iv < segV; iv++)
        {
            for (let iu = 0; iu < segU; iu++)
            {
                const a = grid[iv][iu];
                const b = grid[iv + 1][iu];
                const c = grid[iv + 1][iu + 1];
                const d = grid[iv][iu + 1];
                const opA = smoothstep(0.05, 0.45, a.tv) * (1.0 - smoothstep(0.84, 1.0, a.tv) * 0.45) * 0.82;
                const opB = smoothstep(0.05, 0.45, b.tv) * (1.0 - smoothstep(0.84, 1.0, b.tv) * 0.45) * 0.82;
                const opC = smoothstep(0.05, 0.45, c.tv) * (1.0 - smoothstep(0.84, 1.0, c.tv) * 0.45) * 0.82;
                const opD = smoothstep(0.05, 0.45, d.tv) * (1.0 - smoothstep(0.84, 1.0, d.tv) * 0.45) * 0.82;
                const egA = 1.0 - a.tv;
                const egB = 1.0 - b.tv;
                sheetAcc.addTriangle(a.pos, b.pos, c.pos, [iu / segU, a.tv], [iu / segU, b.tv], [(iu + 1) / segU, c.tv], opA, opB, opC, egA, egB, egB, 0, 1);
                sheetAcc.addTriangle(a.pos, c.pos, d.pos, [iu / segU, a.tv], [(iu + 1) / segU, c.tv], [(iu + 1) / segU, d.tv], opA, opC, opD, egA, egB, egA, 0, 1);
            }
        }

        // Radiating tensioned guy-lines from throat mouth outward to ground/rocks
        for (let g = 0; g < radialGuides; g++)
        {
            const iu = Math.floor((g / radialGuides) * segU);
            const pts = [];
            for (let iv = 2; iv <= segV; iv += 2)
            {
                pts.push(grid[iv][iu].pos);
            }
            // Extend guy-line to nearest surface anchor
            const lipPt = grid[segV][iu].pos;
            const outDir = vNorm(vSub(lipPt, mouth));
            const hit = collider.raycast(vAdd(lipPt, [0, 0, 0.15]), vNorm([outDir[0], outDir[1], outDir[2] - 0.25]), 4.2);
            if (hit)
            {
                const ext = sampleCatenaryCurve(lipPt, vAdd(hit.point, [0, 0, 0.03]), sag * 0.5, 4, g * 1.7, 0.06);
                pts.push(...ext.slice(1));
            }
            candidateStrands.push({ pts, thickness: 0.011, opacity: 0.84, kind: 1, layer: 0 });
        }

        // Concentric irregular silk spiral inside funnel mouth
        const spiralPts = [];
        const spiralTurns = Math.max(4, Math.floor(rings * 0.35));
        const spiralSteps = spiralTurns * 20;
        for (let s = 0; s <= spiralSteps; s++)
        {
            const frac = s / spiralSteps;
            const tv = lerp(0.18, 0.88, frac);
            const ivF = tv * segV;
            const iv0 = Math.min(segV - 1, Math.floor(ivF));
            const ft = ivF - iv0;
            const angIdx = ((s / 20.0) % 1.0) * segU;
            const iu0 = Math.floor(angIdx) % segU;
            const iu1 = (iu0 + 1) % segU;
            const fu = angIdx - Math.floor(angIdx);
            const p0 = vLerp(grid[iv0][iu0].pos, grid[iv0][iu1].pos, fu);
            const p1 = vLerp(grid[iv0 + 1][iu0].pos, grid[iv0 + 1][iu1].pos, fu);
            const p = vLerp(p0, p1, ft);
            p[2] += (noise3D(p[0] * 3.0, p[1] * 3.0, s * 0.2) - 0.5) * 0.04;
            spiralPts.push(p);
        }
        candidateStrands.push({ pts: spiralPts, thickness: 0.008, opacity: 0.72, kind: 1, layer: 1 });
        nFunnel.stats = { items: segU * segV * 2, ms: +(performance.now() - sT).toFixed(2) };
    }

    // ── NODE 3: DENSE SHEET MESH & TORN OVAL HOLES (Ref 2 & Ref 4) ───────────────────────────────────────────────────
    const nSheet = getNode("dense_sheet");
    if (nSheet && nSheet.enabled)
    {
        const sT = performance.now();
        let sheetTriCount = 0;
        const pointDensity = Math.round(nSheet.params.pointDensity);
        const holeCount = Math.round(nSheet.params.holeCount);
        const holeSize = nSheet.params.holeSize;
        const drapeSag = nSheet.params.drapeSag;
        const conform = nSheet.params.surfaceConform;

        spec.sheetZones.forEach((zone, zIdx) => {
            const uAxis = vNorm(zone.uAxis);
            const vAxis = vNorm(zone.vAxis);
            const nrmAxis = vNorm(vCross(uAxis, vAxis));

            // Generate non-uniform Poisson-jittered UV points across organic lobed domain
            const ptsUV = [];
            for (let i = 0; i < pointDensity; i++)
            {
                const u = rng.range(-zone.halfU, zone.halfU);
                const v = rng.range(-zone.halfV, zone.halfV);
                const ellip = (u / zone.halfU) ** 2 + (v / zone.halfV) ** 2;
                const edgeNoise = 0.78 + 0.34 * fbm3D(u * 0.65 + zIdx * 7.0, v * 0.65, seed * 0.01, 3);
                if (ellip > edgeNoise) continue;

                let p = vAdd(zone.center, vAdd(vScale(uAxis, u), vScale(vAxis, v)));
                // Natural gravity sag + organic undulation
                const centerWeight = Math.max(0.0, 1.0 - ellip);
                p[2] -= (drapeSag + zone.sag) * 0.5 * centerWeight;
                p[2] += (fbm3D(p[0] * 0.85, p[1] * 0.85, zIdx * 3.1, 3) - 0.5) * 0.42;

                // Conform sheet softly over host terrain ridges & burrow edges
                if (conform > 0.01)
                {
                    const hit = collider.raycast(vAdd(p, [0, 0, 1.8]), [0, 0, -1], 3.4);
                    if (hit && hit.point[2] > p[2] - 0.35)
                    {
                        p[2] = lerp(p[2], hit.point[2] + 0.07 + zIdx * 0.14, conform * 0.72);
                    }
                }
                ptsUV.push({ u, v, pos: p, edgeRatio: clamp(ellip / edgeNoise, 0.0, 1.0) });
            }

            // Generate anisotropic oval torn holes (matching Ref 4's distinctive torn openings!)
            const holes = [];
            const numHoles = Math.max(1, Math.round(holeCount * (zIdx === 0 ? 1.0 : 0.75)));
            for (let h = 0; h < numHoles; h++)
            {
                const hu = rng.range(-zone.halfU * 0.62, zone.halfU * 0.62);
                const hv = rng.range(-zone.halfV * 0.55, zone.halfV * 0.55);
                // Keep hole clear of funnel mouth center if close
                const hPos = vAdd(zone.center, vAdd(vScale(uAxis, hu), vScale(vAxis, hv)));
                if (vDist(hPos, spec.funnelMouth) < spec.funnelRadius * 0.85) continue;
                holes.push({
                    u: hu,
                    v: hv,
                    ru: rng.range(0.28, 0.68) * holeSize,
                    rv: rng.range(0.20, 0.52) * holeSize,
                    ang: rng.range(0, Math.PI),
                });
            }

            const { triangles, edges } = computeDelaunayUV(ptsUV);

            // Push Delaunay triangles that fall outside torn holes
            for (const tri of triangles)
            {
                const a = ptsUV[tri[0]], b = ptsUV[tri[1]], c = ptsUV[tri[2]];
                // Reject oversized boundary triangles
                if (vDist(a.pos, b.pos) > 2.3 || vDist(b.pos, c.pos) > 2.3 || vDist(c.pos, a.pos) > 2.3) continue;

                const cu = (a.u + b.u + c.u) / 3.0;
                const cv = (a.v + b.v + c.v) / 3.0;
                let insideHole = false;
                let minHoleDist = 9.0;
                for (const h of holes)
                {
                    const du = cu - h.u;
                    const dv = cv - h.v;
                    const ca = Math.cos(h.ang), sa = Math.sin(h.ang);
                    const ru = du * ca + dv * sa;
                    const rv = -du * sa + dv * ca;
                    const d = Math.sqrt((ru / h.ru) ** 2 + (rv / h.rv) ** 2);
                    if (d < 1.0) { insideHole = true; break; }
                    if (d < minHoleDist) minHoleDist = d;
                }
                if (insideHole) continue;

                const holeRimBoost = smoothstep(1.35, 1.0, minHoleDist);
                const opA = clamp((0.66 - a.edgeRatio * 0.36) + holeRimBoost * 0.24, 0.16, 0.90);
                const opB = clamp((0.66 - b.edgeRatio * 0.36) + holeRimBoost * 0.24, 0.16, 0.90);
                const opC = clamp((0.66 - c.edgeRatio * 0.36) + holeRimBoost * 0.24, 0.16, 0.90);
                sheetAcc.addTriangle(
                    a.pos, b.pos, c.pos,
                    [a.u * 0.35 + 0.5, a.v * 0.35 + 0.5],
                    [b.u * 0.35 + 0.5, b.v * 0.35 + 0.5],
                    [c.u * 0.35 + 0.5, c.v * 0.35 + 0.5],
                    opA, opB, opC,
                    holeRimBoost, holeRimBoost, holeRimBoost,
                    zIdx, 0
                );
                sheetTriCount++;
            }

            // Convert a stochastic subset of triangulation ridges into visible catenary silk seam lines
            for (const [ia, ib] of edges)
            {
                const pa = ptsUV[ia].pos, pb = ptsUV[ib].pos;
                if (vDist(pa, pb) > 2.2 || rng.next() > 0.42) continue;
                const pts = sampleCatenaryCurve(pa, pb, 0.05, 4, ia * 0.37, 0.04);
                candidateStrands.push({ pts, thickness: 0.007, opacity: 0.65, kind: 0, layer: zIdx });
                if (rng.next() < 0.25) junctionPoints.push(pa);
            }
        });
        nSheet.stats = { items: sheetTriCount, ms: +(performance.now() - sT).toFixed(2) };
    }

    // ── NODE 4: DRAPED TRANSLUCENT SILK CURTAINS (Ref 3 & Ref 4) ────────────────────────────────────────────────────
    const nDrape = getNode("draped_curtain");
    if (nDrape && nDrape.enabled)
    {
        const sT = performance.now();
        let drapeTriCount = 0;
        const nu = Math.round(nDrape.params.subdivisionsU);
        const nv = Math.round(nDrape.params.subdivisionsV);
        const sagScale = nDrape.params.curtainSag;
        const rippleAmp = nDrape.params.rippleAmp;
        const edgeFray = nDrape.params.edgeFray;

        spec.drapeWalls.forEach((dw, wIdx) => {
            const topPts = sampleCatenaryCurve(dw.p0, dw.p1, dw.sag * sagScale * 0.65, nu, wIdx * 9.1, 0.14);
            const botPts = sampleCatenaryCurve(dw.p2, dw.p3, dw.sag * sagScale * 0.42, nu, wIdx * 4.3, 0.12);

            const grid = [];
            for (let iv = 0; iv <= nv; iv++)
            {
                const tv = iv / nv;
                const row = [];
                for (let iu = 0; iu <= nu; iu++)
                {
                    const tu = iu / nu;
                    const base = vLerp(topPts[iu], botPts[iu], tv);
                    // Pinch waist inward (catenary curtain hourglass tension, just like Ref 3!)
                    const waist = Math.sin(tv * Math.PI);
                    const sagBelly = Math.sin(tu * Math.PI) * waist;
                    const rip = (fbm3D(tu * 4.5 + wIdx * 2.0, tv * 4.0, seed * 0.02, 3) - 0.5) * rippleAmp;
                    const p = [
                        base[0] + rip * 0.6,
                        base[1] + sagBelly * dw.sag * sagScale * 0.75 + rip,
                        base[2] - sagBelly * 0.25,
                    ];

                    // Organic scalloped frayed openings on lower & mid edges
                    const archCut = Math.sin(tu * Math.PI * 3.0 + wIdx) * 0.5 + 0.5;
                    const frayNoise = fbm3D(tu * 6.5 + wIdx * 5.0, tv * 5.5, 1.7, 3);
                    const cutMask = (tv > 0.74 && frayNoise < edgeFray * 0.85 * archCut) || (frayNoise < edgeFray * 0.44);
                    row.push({ pos: p, tu, tv, cut: cutMask, frayVal: frayNoise });
                }
                grid.push(row);
            }

            for (let iv = 0; iv < nv; iv++)
            {
                for (let iu = 0; iu < nu; iu++)
                {
                    const a = grid[iv][iu];
                    const b = grid[iv + 1][iu];
                    const c = grid[iv + 1][iu + 1];
                    const d = grid[iv][iu + 1];
                    if (a.cut && b.cut && c.cut) continue;

                    const edgeFactor = Math.max(Math.abs(a.tu - 0.5) * 2.0, a.tv);
                    const op = clamp(0.46 - edgeFactor * 0.16 + a.frayVal * 0.22, 0.14, 0.72);
                    const eg = smoothstep(0.35, 0.75, a.frayVal);
                    sheetAcc.addTriangle(a.pos, b.pos, c.pos, [a.tu, a.tv], [b.tu, b.tv], [c.tu, c.tv], op, op, op, eg, eg, eg, wIdx, 2);
                    sheetAcc.addTriangle(a.pos, c.pos, d.pos, [a.tu, a.tv], [c.tu, c.tv], [d.tu, d.tv], op, op, op, eg, eg, eg, wIdx, 2);
                    drapeTriCount += 2;
                }
            }

            // Thick anchor tension cables framing top, bottom, and diagonal ribs of the curtain
            candidateStrands.push({ pts: topPts, thickness: 0.015, opacity: 0.88, kind: 2, layer: wIdx });
            candidateStrands.push({ pts: botPts, thickness: 0.013, opacity: 0.82, kind: 2, layer: wIdx });
            for (let k = 1; k < 5; k++)
            {
                const iu = Math.floor((k / 5) * nu);
                const colPts = [];
                for (let iv = 0; iv <= nv; iv += 2) colPts.push(grid[iv][iu].pos);
                candidateStrands.push({ pts: colPts, thickness: 0.009, opacity: 0.74, kind: 2, layer: wIdx });
            }
        });
        nDrape.stats = { items: drapeTriCount, ms: +(performance.now() - sT).toFixed(2) };
    }

    // ── NODE 5: CAVITY & CREVICE TANGLE NETWORK (Ref 1 & Ref 3) ─────────────────────────────────────────────────────
    const nCavity = getNode("cavity_tangle");
    if (nCavity && nCavity.enabled)
    {
        const sT = performance.now();
        const probeCount = Math.round(nCavity.params.probeCount);
        const maxGap = nCavity.params.maxGap;
        const bridgeLimit = Math.round(nCavity.params.bridgeStrands);
        const sag = nCavity.params.sag;

        const cavityLinks = [];
        for (let i = 0; i < probeCount && cavityLinks.length < bridgeLimit; i++)
        {
            const probeOrigin = [
                spec.cavityCenter[0] + rng.signed(3.6),
                spec.cavityCenter[1] + rng.signed(2.6),
                spec.cavityCenter[2] + rng.range(-0.6, 2.2),
            ];
            const dir = vNorm([rng.signed(1.0), rng.signed(1.0), rng.signed(0.65)]);
            const hitA = collider.raycast(probeOrigin, dir, maxGap);
            const hitB = collider.raycast(probeOrigin, vScale(dir, -1.0), maxGap);
            if (hitA && hitB)
            {
                const gap = vDist(hitA.point, hitB.point);
                if (gap >= 0.38 && gap <= maxGap * 1.45)
                {
                    const pA = vAdd(hitA.point, vScale(hitA.normal, 0.03));
                    const pB = vAdd(hitB.point, vScale(hitB.normal, 0.03));
                    const pts = sampleCatenaryCurve(pA, pB, sag, 7, i * 2.3, 0.14);
                    candidateStrands.push({ pts, thickness: 0.008, opacity: 0.76, kind: 3, layer: 1 });
                    cavityLinks.push({ pA, pB, mid: pts[Math.floor(pts.length / 2)] });
                    junctionPoints.push(pts[Math.floor(pts.length / 2)]);
                }
            }
        }

        // Cross-link adjacent cavity strands so webs form tangled 3D pockets rather than isolated lines
        for (let i = 0; i < cavityLinks.length - 1; i++)
        {
            const d = vDist(cavityLinks[i].mid, cavityLinks[i + 1].mid);
            if (d < 2.1)
            {
                const crossPts = sampleCatenaryCurve(cavityLinks[i].mid, cavityLinks[i + 1].mid, sag * 0.6, 5, i * 4.1, 0.08);
                candidateStrands.push({ pts: crossPts, thickness: 0.0055, opacity: 0.64, kind: 3, layer: 2 });
            }
        }
        nCavity.stats = { items: cavityLinks.length, ms: +(performance.now() - sT).toFixed(2) };
    }

    // ── NODE 6: IRREGULAR POLYGONAL / VORONOI DUAL WEB NETWORK (Zero Repeating Pattern!) ─────────────────────────────
    const nPoly = getNode("irregular_poly");
    if (nPoly && nPoly.enabled && anchors.length >= 4)
    {
        const sT = performance.now();
        const cellSeeds = Math.round(nPoly.params.cellSeeds);
        const pruneRate = nPoly.params.pruneRate;
        const tensionJitter = nPoly.params.tensionJitter;
        const yForkDepth = Math.round(nPoly.params.yForkDepth);

        // Project a 3D irregular volumetric cloud around the main web span into a tilted tangent frame for Voronoi extraction
        const polyPts = [];
        for (let i = 0; i < cellSeeds; i++)
        {
            const u = rng.range(-4.2, 4.2);
            const v = rng.range(-2.6, 2.6);
            const warpZ = (fbm3D(u * 0.7, v * 0.7, seed * 0.05, 3) - 0.5) * 1.45;
            const pos = [
                spec.cavityCenter[0] + u,
                spec.cavityCenter[1] + v * 0.72,
                spec.cavityCenter[2] + 0.55 + warpZ,
            ];
            polyPts.push({ u, v, pos });
        }

        const { triangles, edges } = computeDelaunayUV(polyPts);

        // Compute circumcenters for Voronoi dual vertices (irregular polygonal cells: pentagons, hexagons, quads!)
        const circumcenters = triangles.map((tri) => {
            const A = polyPts[tri[0]], B = polyPts[tri[1]], C = polyPts[tri[2]];
            const ax = A.u, ay = A.v, bx = B.u, by = B.v, cx = C.u, cy = C.v;
            const d = 2.0 * (ax * (by - cy) + bx * (cy - ay) + cx * (ay - by));
            let u = (ax + bx + cx) / 3.0, v = (ay + by + cy) / 3.0;
            if (Math.abs(d) > 1e-5)
            {
                const a2 = ax * ax + ay * ay, b2 = bx * bx + by * by, c2 = cx * cx + cy * cy;
                u = (a2 * (by - cy) + b2 * (cy - ay) + c2 * (ay - by)) / d;
                v = (a2 * (cx - bx) + b2 * (ax - cx) + c2 * (bx - ax)) / d;
            }
            const avgPos = vScale(vAdd(vAdd(A.pos, B.pos), C.pos), 1.0 / 3.0);
            const jit = [
                avgPos[0] + (u - (ax + bx + cx) / 3.0) * 0.35 + rng.signed(tensionJitter * 0.25),
                avgPos[1] + (v - (ay + by + cy) / 3.0) * 0.35 + rng.signed(tensionJitter * 0.25),
                avgPos[2] + rng.signed(tensionJitter * 0.18),
            ];
            return jit;
        });

        // Build adjacency across triangles sharing an edge -> irregular Voronoi polygonal strands!
        const edgeToTris = new Map();
        triangles.forEach((tri, tIdx) => {
            for (let k = 0; k < 3; k++)
            {
                const a = tri[k], b = tri[(k + 1) % 3];
                const key = a < b ? `${a}_${b}` : `${b}_${a}`;
                if (!edgeToTris.has(key)) edgeToTris.set(key, []);
                edgeToTris.get(key).push(tIdx);
            }
        });

        let polyStrandCount = 0;
        for (const triList of edgeToTris.values())
        {
            if (triList.length === 2 && rng.next() > pruneRate)
            {
                const p0 = circumcenters[triList[0]];
                const p1 = circumcenters[triList[1]];
                const d = vDist(p0, p1);
                if (d > 0.08 && d < 2.2)
                {
                    const pts = sampleCatenaryCurve(p0, p1, 0.08, 5, polyStrandCount * 1.13, 0.05);
                    candidateStrands.push({ pts, thickness: 0.0075, opacity: 0.74, kind: 4, layer: 1 });
                    junctionPoints.push(p0);
                    polyStrandCount++;
                }
            }
        }

        // Add Delaunay tensioned frame + Y-junction anchor bifurcations to real host surface anchors
        for (const [ia, ib] of edges)
        {
            if (rng.next() < 0.62) continue;
            const pa = polyPts[ia].pos, pb = polyPts[ib].pos;
            if (vDist(pa, pb) > 2.6) continue;
            const pts = sampleCatenaryCurve(pa, pb, 0.11, 5, ia * 0.7, 0.06);
            candidateStrands.push({ pts, thickness: 0.0095, opacity: 0.80, kind: 4, layer: 0 });
            polyStrandCount++;
        }

        // Y-fork anchoring to nearby real raycasted rock/branch anchors & cocoons
        const targetPool = [...anchors.slice(0, 48).map(a => a.pos), ...hostEnv.cocoonTargets];
        for (let f = 0; f < Math.min(targetPool.length, 32 * yForkDepth); f++)
        {
            const tPos = targetPool[f % targetPool.length];
            const nearest = polyPts[Math.floor(rng.next() * polyPts.length)].pos;
            if (vDist(tPos, nearest) < 4.5)
            {
                const mid = vLerp(tPos, nearest, 0.5);
                const forkTarget = polyPts[Math.floor(rng.next() * polyPts.length)].pos;
                const s1 = sampleCatenaryCurve(tPos, mid, 0.06, 4, f * 1.1, 0.04);
                const s2 = sampleCatenaryCurve(mid, nearest, 0.06, 4, f * 2.2, 0.04);
                candidateStrands.push({ pts: s1, thickness: 0.011, opacity: 0.85, kind: 4, layer: 0 });
                candidateStrands.push({ pts: s2, thickness: 0.008, opacity: 0.76, kind: 4, layer: 1 });
                if (vDist(mid, forkTarget) < 3.4)
                {
                    const s3 = sampleCatenaryCurve(mid, forkTarget, 0.07, 4, f * 3.3, 0.04);
                    candidateStrands.push({ pts: s3, thickness: 0.007, opacity: 0.72, kind: 4, layer: 1 });
                }
                polyStrandCount += 2;
            }
        }
        nPoly.stats = { items: polyStrandCount, ms: +(performance.now() - sT).toFixed(2) };
    }

    // ── NODE 7: MULTI-LAYER ARRAY INSTANCER & MICRO-STRAND EXTRUSION ─────────────────────────────────────────────────
    const nMulti = getNode("multilayer_instancer");
    if (nMulti && nMulti.enabled)
    {
        const sT = performance.now();
        const layerCount = Math.round(nMulti.params.layerCount);
        const layerSpread = nMulti.params.layerSpread;
        const baseGauge = nMulti.params.strandGauge;
        const microCount = Math.round(nMulti.params.microFibers);
        const dewMotes = Math.round(nMulti.params.dewMotes);

        // 7A. Emit primary structural strands + offset depth-layer duplicates for multi-layered web depth
        for (const st of candidateStrands)
        {
            const smoothPts = [];
            if (st.pts.length >= 4)
            {
                for (let i = 0; i < st.pts.length - 1; i++)
                {
                    const p0 = st.pts[Math.max(0, i - 1)];
                    const p1 = st.pts[i];
                    const p2 = st.pts[i + 1];
                    const p3 = st.pts[Math.min(st.pts.length - 1, i + 2)];
                    smoothPts.push(p1);
                    smoothPts.push(evalCatmullRom(p0, p1, p2, p3, 0.5));
                }
                smoothPts.push(st.pts[st.pts.length - 1]);
            }
            else
            {
                smoothPts.push(...st.pts);
            }

            const gScale = baseGauge / 0.011;
            strandAcc.addSplineStrand(smoothPts, st.thickness * gScale, st.opacity, st.layer, st.kind);

            // Procedural Array Duplication across depth layers (only on secondary strands to avoid uniform doubling)
            const reps = Math.min(layerCount - 1, st.kind === 1 ? 1 : 2);
            for (let L = 1; L <= reps; L++)
            {
                if (rng.next() > 0.45) continue;
                const offZ = (L % 2 === 0 ? 1 : -1) * L * layerSpread * 0.42;
                const offX = rng.signed(layerSpread * 0.25);
                const offY = rng.signed(layerSpread * 0.25);
                const layerPts = smoothPts.map((p, idx) => [
                    p[0] + offX + (noise3D(p[0], idx, L) - 0.5) * 0.12,
                    p[1] + offY,
                    p[2] + offZ,
                ]);
                strandAcc.addSplineStrand(layerPts, st.thickness * gScale * 0.72, st.opacity * 0.65, L, st.kind);
            }
        }

        // 7B. Gossamer micro-fibers spanning between strand junctions & anchor points (irregular chaotic cross-threads)
        const pool = junctionPoints.length > 8 ? junctionPoints : anchors.map(a => a.pos);
        for (let m = 0; m < microCount && pool.length >= 2; m++)
        {
            const a = pool[Math.floor(rng.next() * pool.length)];
            const b = pool[Math.floor(rng.next() * pool.length)];
            const d = vDist(a, b);
            if (d < 0.12 || d > 3.2) continue;
            const L = m % Math.max(1, layerCount);
            const off = [rng.signed(0.08), rng.signed(0.08), rng.signed(layerSpread * 0.5)];
            const pts = sampleCatenaryCurve(vAdd(a, off), vAdd(b, off), 0.06, 4, m * 1.9, 0.04);
            strandAcc.addSplineStrand(pts, baseGauge * 0.52, 0.52, L, 5);
        }

        // 7C. Instanced silk-dust / dew motes along spline vertices
        for (let d = 0; d < dewMotes && strandAcc.polylines.length > 0; d++)
        {
            const pl = strandAcc.polylines[Math.floor(rng.next() * strandAcc.polylines.length)];
            const pt = pl.pts[Math.floor(rng.next() * pl.pts.length)];
            motes.push(pt[0], pt[1], pt[2], rng.range(0.012, 0.032));
        }

        nMulti.stats = { items: strandAcc.polylines.length + motes.length / 4, ms: +(performance.now() - sT).toFixed(2) };
    }

    const sheetMesh = sheetAcc.finalize();
    const strandMesh = strandAcc.finalize();
    const totalMs = +(performance.now() - t0).toFixed(2);

    return {
        seed,
        sceneId: spec.id,
        sheetMesh,
        strandMesh,
        polylines: strandAcc.polylines,
        anchors,
        motes: new Float32Array(motes),
        stats: {
            anchorCount: anchors.length,
            sheetTriangles: sheetMesh.triCount,
            strandCount: strandMesh.strandCount,
            strandTriangles: strandMesh.triCount,
            moteCount: motes.length / 4,
            totalMs,
        },
    };
}

//------------------------------------------------------------------------------------------------------------------------
//                           WAVEFRONT .OBJ (MESH + CURVES) & BLENDER GEOMETRY NODES EXPORTERS
//------------------------------------------------------------------------------------------------------------------------

export function exportWebAsObj(generated)
{
    const lines = [
        `# Procedural Spider Web System Export (Seed ${generated.seed}, Scene ${generated.sceneId})`,
        `# Sheet Triangles: ${generated.stats.sheetTriangles}, Silk Spline Strands: ${generated.stats.strandCount}`,
        "",
    ];

    let vCursor = 1;
    // 1. Continuous Sheet Web Mesh
    lines.push("o ProceduralSheetWebs");
    const sv = generated.sheetMesh.vertices;
    const si = generated.sheetMesh.indices;
    const sheetVertCount = sv.length / 12;
    for (let i = 0; i < sheetVertCount; i++)
    {
        const b = i * 12;
        lines.push(`v ${sv[b].toFixed(5)} ${sv[b + 1].toFixed(5)} ${sv[b + 2].toFixed(5)}`);
        lines.push(`vn ${sv[b + 3].toFixed(4)} ${sv[b + 4].toFixed(4)} ${sv[b + 5].toFixed(4)}`);
        lines.push(`vt ${sv[b + 6].toFixed(4)} ${sv[b + 7].toFixed(4)}`);
    }
    for (let i = 0; i < si.length; i += 3)
    {
        const a = vCursor + si[i];
        const b = vCursor + si[i + 1];
        const c = vCursor + si[i + 2];
        lines.push(`f ${a}/${a}/${a} ${b}/${b}/${b} ${c}/${c}/${c}`);
    }
    vCursor += sheetVertCount;

    // 2. Spline Curve Network Polylines
    lines.push("", "o ProceduralSilkStrands");
    for (const pl of generated.polylines)
    {
        const startIdx = vCursor;
        for (const p of pl.pts)
        {
            lines.push(`v ${p[0].toFixed(5)} ${p[1].toFixed(5)} ${p[2].toFixed(5)}`);
            vCursor++;
        }
        const indices = [];
        for (let k = startIdx; k < vCursor; k++) indices.push(k);
        lines.push(`l ${indices.join(" ")}`);
    }
    return lines.join("\n");
}

export function exportBlenderGeometryNodesScript(nodes, sceneId, seed)
{
    const getP = (id, key, def) => nodes.find(n => n.id === id)?.params?.[key] ?? def;
    return `# Procedural Spider Web Generation System - Blender 4.x Geometry Nodes Script
# Exported from Frontier Procedural Spider Web Studio (Scene: ${sceneId}, Seed: ${seed})
import bpy, bmesh, math, random
from mathutils import Vector, noise

random.seed(${seed})

def clear_spider_web_collection():
    if "ProceduralSpiderWeb" in bpy.data.collections:
        col = bpy.data.collections["ProceduralSpiderWeb"]
        for obj in list(col.objects):
            bpy.data.objects.remove(obj, do_unlink=True)
    else:
        col = bpy.data.collections.new("ProceduralSpiderWeb")
        bpy.context.scene.collection.children.link(col)
    return col

def build_silk_material():
    mat = bpy.data.materials.get("ProceduralSilkMat") or bpy.data.materials.new("ProceduralSilkMat")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = (0.86, 0.90, 0.96, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.24
    bsdf.inputs["Subsurface Weight"].default_value = 0.55
    bsdf.inputs["Alpha"].default_value = 0.62
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat

def build_web_geometry_nodes_group():
    ng = bpy.data.node_groups.get("SpiderWebGeneratorGN") or bpy.data.node_groups.new("SpiderWebGeneratorGN", "GeometryNodeTree")
    ng.nodes.clear()
    ng.interface.new_socket("Geometry", in_out="INPUT", socket_type="NodeSocketGeometry")
    ng.interface.new_socket("Geometry", in_out="OUTPUT", socket_type="NodeSocketGeometry")

    n_in = ng.nodes.new("NodeGroupInput")
    n_out = ng.nodes.new("NodeGroupOutput")
    n_grid = ng.nodes.new("GeometryNodeMeshGrid")
    n_grid.inputs["Size X"].default_value = 8.0
    n_grid.inputs["Size Y"].default_value = 5.5
    n_grid.inputs["Vertices X"].default_value = ${Math.round(getP("draped_curtain", "subdivisionsU", 22))}
    n_grid.inputs["Vertices Y"].default_value = ${Math.round(getP("draped_curtain", "subdivisionsV", 16))}

    n_noise = ng.nodes.new("ShaderNodeTexNoise")
    n_noise.inputs["Scale"].default_value = 2.4
    n_noise.inputs["Detail"].default_value = 6.0

    n_set_pos = ng.nodes.new("GeometryNodeSetPosition")
    n_scale = ng.nodes.new("ShaderNodeVectorMath")
    n_scale.operation = "SCALE"
    n_scale.inputs["Scale"].default_value = ${Number(getP("dense_sheet", "drapeSag", 0.34)).toFixed(3)}

    n_del = ng.nodes.new("GeometryNodeDeleteGeometry")
    n_cmp = ng.nodes.new("FunctionNodeCompare")
    n_cmp.operation = "LESS_THAN"
    n_cmp.inputs["B"].default_value = ${Number(getP("dense_sheet", "holeSize", 0.58) * 0.52).toFixed(3)}

    n_m2c = ng.nodes.new("GeometryNodeMeshToCurve")
    n_c2m = ng.nodes.new("GeometryNodeCurveToMesh")
    n_prof = ng.nodes.new("GeometryNodeCurvePrimitiveCircle")
    n_prof.inputs["Resolution"].default_value = 4
    n_prof.inputs["Radius"].default_value = ${Number(getP("multilayer_instancer", "strandGauge", 0.011)).toFixed(4)}

    n_join = ng.nodes.new("GeometryNodeJoinGeometry")

    ng.links.new(n_noise.outputs["Color"], n_scale.inputs[0])
    ng.links.new(n_grid.outputs["Mesh"], n_set_pos.inputs["Geometry"])
    ng.links.new(n_scale.outputs["Vector"], n_set_pos.inputs["Offset"])
    ng.links.new(n_noise.outputs["Fac"], n_cmp.inputs["A"])
    ng.links.new(n_set_pos.outputs["Geometry"], n_del.inputs["Geometry"])
    ng.links.new(n_cmp.outputs["Result"], n_del.inputs["Selection"])
    ng.links.new(n_del.outputs["Geometry"], n_m2c.inputs["Mesh"])
    ng.links.new(n_m2c.outputs["Curve"], n_c2m.inputs["Curve"])
    ng.links.new(n_prof.outputs["Curve"], n_c2m.inputs["Profile Curve"])
    ng.links.new(n_del.outputs["Geometry"], n_join.inputs["Geometry"])
    ng.links.new(n_c2m.outputs["Mesh"], n_join.inputs["Geometry"])
    ng.links.new(n_join.outputs["Geometry"], n_out.inputs["Geometry"])
    return ng

col = clear_spider_web_collection()
mat = build_silk_material()
mesh = bpy.data.meshes.new("SpiderWebHostProxy")
obj = bpy.data.objects.new("ProceduralSpiderWebSystem", mesh)
col.objects.link(obj)
obj.data.materials.append(mat)
mod = obj.modifiers.new("SpiderWebGN", "NODES")
mod.node_group = build_web_geometry_nodes_group()
print("Procedural Spider Web Geometry Nodes System created.")
`;
}
