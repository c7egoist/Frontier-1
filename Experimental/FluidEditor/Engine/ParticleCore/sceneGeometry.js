//============================================================================================================================================
//                                                         SCENEGEOMETRY.JS
//============================================================================================================================================
// Extracted verbatim from Experimental/ParticleEditor/ParticleEditor.js (ConstructGeometry) so Fluid Studio renders
// the exact same procedural 3D meshes, Tesla/dielectric/plasma arcs, laser beams, rigging supports, fracture slabs,
// ferrofluid magnets, rally car, and effector backing surfaces as ParticleEditor Final.

import { PE } from './pe.js';
import './forcefields.js';
import { EvalCarPoseCPU, EvalFerroMagnetCPU } from './SoftwarePreviewEngine.js';
import { ResolveObjectMesh, RotateEulerXYZ } from './ObjectSurfaceSampler.js';

const FC = () => PE.Forces;
const Dot3 = (A, B) => A[0] * B[0] + A[1] * B[1] + A[2] * B[2];
const Subtract3 = (A, B) => [A[0] - B[0], A[1] - B[1], A[2] - B[2]];
const Cross3 = (A, B) => [A[1] * B[2] - A[2] * B[1], A[2] * B[0] - A[0] * B[2], A[0] * B[1] - A[1] * B[0]];
const Normalize3 = (A) => { const L = Math.hypot(A[0], A[1], A[2]) || 1; return [A[0] / L, A[1] / L, A[2] / L]; };
const Clamp = (V, Lo, Hi) => Math.min(Hi, Math.max(Lo, V));
const IsArcMode = (M) => M === 0 || M === 1 || M === 2 || M === 3;
const ClassifyEffect = (P) => ({
    UsesDirVector: !P?.transition && !(P?.gridMode > 0) && !(P?.webMode > 0) && !(P?.dynMode > 0) && !(P?.ferroMode > 0) && !(P?.crackMode > 0),
});
const DEFAULT_DOMAIN = { Minimum: [-6, 0, -6], Size: [12, 8, 12], Dimensions: [24, 12, 24] };

export function constructParticleSceneGeometry(Scene, Selected = null, Domain = DEFAULT_DOMAIN)
{
    const Out = [];
    const Mesh = [];
    const ArcSegs = [];
    const ArcFlashes = [];
    const Line = (A, B, Col) => Out.push(A[0], A[1], A[2], ...Col, B[0], B[1], B[2], ...Col);
    const Tri = (P0, P1, P2, N, Col) =>
    {
        Mesh.push(P0[0], P0[1], P0[2], N[0], N[1], N[2], ...Col);
        Mesh.push(P1[0], P1[1], P1[2], N[0], N[1], N[2], ...Col);
        Mesh.push(P2[0], P2[1], P2[2], N[0], N[1], N[2], ...Col);
    };
    const Face = (A, B, C, Col) =>
    {
        const N = Normalize3(Cross3(Subtract3(B, A), Subtract3(C, A)));
        Tri(A, B, C, N, Col);
    };
    const QuadMesh = (A, B, C, D, N, Col) =>
    {
        Tri(A, B, C, N, Col);
        Tri(A, C, D, N, Col);
    };
    const OctahedronBeacon = (C, R, Col) =>
    {
        const Top = [C[0], C[1] + R * 1.15, C[2]], Bot = [C[0], C[1] - R * 1.15, C[2]];
        const Px = [C[0] + R, C[1], C[2]], Nx = [C[0] - R, C[1], C[2]];
        const Pz = [C[0], C[1], C[2] + R], Nz = [C[0], C[1], C[2] - R];
        Face(Top, Px, Nz, Col); Face(Top, Nz, Nx, Col); Face(Top, Nx, Pz, Col); Face(Top, Pz, Px, Col);
        Face(Bot, Nz, Px, Col); Face(Bot, Nx, Nz, Col); Face(Bot, Pz, Nx, Col); Face(Bot, Px, Pz, Col);
    };
    const Orthonormal = Axis =>
    {
        const F = Normalize3(Axis);
        const UpRef = Math.abs(F[1]) > 0.9 ? [0, 0, 1] : [0, 1, 0];
        const U = Normalize3(Cross3(UpRef, F));
        const V = Normalize3(Cross3(F, U));
        return [U, V, F];
    };
    const Cross = (C, S, Col) =>
    {
        Line([C[0] - S, C[1], C[2]], [C[0] + S, C[1], C[2]], Col);
        Line([C[0], C[1] - S, C[2]], [C[0], C[1] + S, C[2]], Col);
        Line([C[0], C[1], C[2] - S], [C[0], C[1], C[2] + S], Col);
    };
    const RingXZ = (Cx, Cy, Cz, R, Segs, Col) =>
    {
        for (let I = 0; I < Segs; I++)
        {
            const A0 = (I / Segs) * Math.PI * 2, A1 = ((I + 1) / Segs) * Math.PI * 2;
            Line([Cx + Math.cos(A0) * R, Cy, Cz + Math.sin(A0) * R], [Cx + Math.cos(A1) * R, Cy, Cz + Math.sin(A1) * R], Col);
        }
    };
    const Box = (Lo, Hi, Col) =>
    {
        const Pts = [
            [Lo[0], Lo[1], Lo[2]], [Hi[0], Lo[1], Lo[2]], [Hi[0], Lo[1], Hi[2]], [Lo[0], Lo[1], Hi[2]],
            [Lo[0], Hi[1], Lo[2]], [Hi[0], Hi[1], Lo[2]], [Hi[0], Hi[1], Hi[2]], [Lo[0], Hi[1], Hi[2]]
        ];
        for (const [A, B] of [[0, 1], [1, 2], [2, 3], [3, 0], [4, 5], [5, 6], [6, 7], [7, 4], [0, 4], [1, 5], [2, 6], [3, 7]]) Line(Pts[A], Pts[B], Col);
    };
    const HexToRgb01 = Hex =>
    {
        const Clean = (Hex || '#78d2c6').replace('#', '');
        const Num = parseInt(Clean.length === 6 ? Clean : '78d2c6', 16);
        return [((Num >> 16) & 255) / 255, ((Num >> 8) & 255) / 255, (Num & 255) / 255];
    };

    if (Scene.Wind.showDomain)
        Box(Domain.Minimum, [Domain.Minimum[0] + Domain.Size[0], Domain.Minimum[1] + Domain.Size[1], Domain.Minimum[2] + Domain.Size[2]], [0.68, 0.31, 0.19, 0.72]);

    // 1. Minimal Emitter Origin Markers (no bulky cone meshes)
    for (const E of Scene.Effects)
    {
        if (!E.P.visible) continue;
        const P = E.P, O = P.origin, Chosen = Selected === E.Token;
        Cross(O, Chosen ? 0.14 : 0.08, Chosen ? [0.95, 0.78, 0.35, 0.92] : [0.65, 0.70, 0.78, 0.45]);
        if (P.curlMode === 3 && (P.pulseMode || 0) > 0 && P.showObject !== false)
        {
            const Ex = Math.max(0.45, P.boxHalf?.[0] || 1.65), Ey = Math.max(0.45, P.boxHalf?.[1] || 1.65), Ez = Math.max(0.45, P.boxHalf?.[2] || 1.65);
            const ObjSh = P.objectShape ?? 0;
            const EdgeCol = Chosen ? [0.42, 0.88, 0.94, 0.42] : [0.22, 0.52, 0.58, 0.24];
            const CoreCol = [0.06, 0.09, 0.12, 0.72];
            if (ObjSh === 1)
            {
                const RCore = Math.max(0.35, Ex) * 0.96;
                const Lats = 8, Lons = 14;
                for (let Ia = 0; Ia < Lats; Ia++)
                {
                    const P0 = -Math.PI * 0.5 + (Ia / Lats) * Math.PI, P1 = -Math.PI * 0.5 + ((Ia + 1) / Lats) * Math.PI;
                    const Y0 = Math.sin(P0) * RCore, R0 = Math.cos(P0) * RCore;
                    const Y1 = Math.sin(P1) * RCore, R1 = Math.cos(P1) * RCore;
                    const Shade = Ia % 2 === 0 ? CoreCol : [CoreCol[0] * 0.85, CoreCol[1] * 0.85, CoreCol[2] * 0.9, CoreCol[3]];
                    for (let Io = 0; Io < Lons; Io++)
                    {
                        const T0 = (Io / Lons) * Math.PI * 2, T1 = ((Io + 1) / Lons) * Math.PI * 2;
                        const A00 = [O[0] + Math.cos(T0) * R0, O[1] + Y0, O[2] + Math.sin(T0) * R0];
                        const A10 = [O[0] + Math.cos(T1) * R0, O[1] + Y0, O[2] + Math.sin(T1) * R0];
                        const A01 = [O[0] + Math.cos(T0) * R1, O[1] + Y1, O[2] + Math.sin(T0) * R1];
                        const A11 = [O[0] + Math.cos(T1) * R1, O[1] + Y1, O[2] + Math.sin(T1) * R1];
                        if (Ia > 0) Face(A00, A10, A11, Shade);
                        if (Ia < Lats - 1) Face(A00, A11, A01, Shade);
                    }
                }
                RingXZ(O[0], O[1], O[2], RCore * 1.01, 28, EdgeCol);
                const CrownY = (P.pulseAxis ?? 1) === 1 ? (O[1] + RCore * 0.92) : O[1];
                RingXZ(O[0], CrownY, O[2], RCore * 0.42, 20, [0.65, 0.96, 1.0, 0.72]);
            }
            else if (ObjSh === 2)
            {
                const Rc = Math.max(0.35, Ex) * 0.96;
                RingXZ(O[0], O[1] - Ey, O[2], Rc, 28, EdgeCol);
                RingXZ(O[0], O[1] + Ey, O[2], Rc, 28, [0.65, 0.96, 1.0, 0.72]);
                for (let I = 0; I < 10; I++)
                {
                    const A = (I / 10) * Math.PI * 2;
                    Line([O[0] + Math.cos(A) * Rc, O[1] - Ey, O[2] + Math.sin(A) * Rc], [O[0] + Math.cos(A) * Rc, O[1] + Ey, O[2] + Math.sin(A) * Rc], EdgeCol);
                }
            }
            else
            {
                const Lo = [O[0] - Ex * 0.96, O[1] - Ey * 0.96, O[2] - Ez * 0.96], Hi = [O[0] + Ex * 0.96, O[1] + Ey * 0.96, O[2] + Ez * 0.96];
                Box(Lo, Hi, EdgeCol);
                const C000 = [Lo[0], Lo[1], Lo[2]], C100 = [Hi[0], Lo[1], Lo[2]], C110 = [Hi[0], Hi[1], Lo[2]], C010 = [Lo[0], Hi[1], Lo[2]];
                const C001 = [Lo[0], Lo[1], Hi[2]], C101 = [Hi[0], Lo[1], Hi[2]], C111 = [Hi[0], Hi[1], Hi[2]], C011 = [Lo[0], Hi[1], Hi[2]];
                Face(C000, C100, C110, CoreCol); Face(C000, C110, C010, CoreCol);
                Face(C001, C111, C101, CoreCol); Face(C001, C011, C111, CoreCol);
                Face(C010, C110, C111, CoreCol); Face(C010, C111, C011, CoreCol);
            }
        }
        if (!Chosen) continue;
        {
            RingXZ(O[0], O[1], O[2], 0.22, 24, [0.95, 0.78, 0.35, 0.75]);
            if (ClassifyEffect(P).UsesDirVector)
            {
                const RawDir = P.dir || [0, 1, 0];
                const DirMag = Math.hypot(RawDir[0], RawDir[1], RawDir[2]);
                if (DirMag > 1e-4)
                {
                    const Dir = [RawDir[0] / DirMag, RawDir[1] / DirMag, RawDir[2] / DirMag];
                    Line(O, [O[0] + Dir[0] * 0.45, O[1] + Dir[1] * 0.45, O[2] + Dir[2] * 0.45], [0.95, 0.78, 0.35, 0.85]);
                }
            }
        }
    }

    // 1b. Dual-Sphere Dielectric Spark Arc (Instantaneous Plasma Breakdown + Optional Loop + Metallic Spheres)
    const DrawElectrodeSphere = (Ctr, Rad, BaseCol, RingCol, Lit) =>
    {
        const Lats = 16, Lons = 28;
        for (let Ia = 0; Ia < Lats; Ia++)
        {
            const P0 = -Math.PI * 0.5 + (Ia / Lats) * Math.PI, P1 = -Math.PI * 0.5 + ((Ia + 1) / Lats) * Math.PI;
            const Y0 = Math.sin(P0) * Rad, R0 = Math.cos(P0) * Rad;
            const Y1 = Math.sin(P1) * Rad, R1 = Math.cos(P1) * Rad;
            const Spec = Math.max(0, Math.sin((Ia / Lats) * Math.PI) * 0.35 + (Ia > Lats * 0.62 ? 0.25 : 0));
            const Shade = [
                Math.min(1, BaseCol[0] + Spec * 0.24),
                Math.min(1, BaseCol[1] + Spec * 0.28),
                Math.min(1, BaseCol[2] + Spec * 0.36),
                BaseCol[3]
            ];
            for (let Io = 0; Io < Lons; Io++)
            {
                const T0 = (Io / Lons) * Math.PI * 2, T1 = ((Io + 1) / Lons) * Math.PI * 2;
                const A00 = [Ctr[0] + Math.cos(T0) * R0, Ctr[1] + Y0, Ctr[2] + Math.sin(T0) * R0];
                const A10 = [Ctr[0] + Math.cos(T1) * R0, Ctr[1] + Y0, Ctr[2] + Math.sin(T1) * R0];
                const A01 = [Ctr[0] + Math.cos(T0) * R1, Ctr[1] + Y1, Ctr[2] + Math.sin(T0) * R1];
                const A11 = [Ctr[0] + Math.cos(T1) * R1, Ctr[1] + Y1, Ctr[2] + Math.sin(T1) * R1];
                if (Ia > 0) Face(A00, A10, A11, Shade);
                if (Ia < Lats - 1) Face(A00, A11, A01, Shade);
            }
        }
        const RingSegs = 32;
        const RingGlow = Lit ? [0.98, 0.84, 0.38, 0.92] : [RingCol[0], RingCol[1], RingCol[2], RingCol[3] * 0.62];
        RingXZ(Ctr[0], Ctr[1], Ctr[2], Rad * 1.015, RingSegs, RingGlow);
        RingXZ(Ctr[0], 0.02, Ctr[2], Math.max(0.14, Rad * 0.62), 20, [RingGlow[0], RingGlow[1], RingGlow[2], Lit ? 0.45 : 0.16]);
    };
    const ArcHash = (N, S) =>
    {
        const X = Math.sin(N * 127.1 + S * 311.7) * 43758.5453123;
        return X - Math.floor(X);
    };
    const PushArcSeg = (A, B, Wa, Wb, Col, Inten) =>
    {
        ArcSegs.push(A[0], A[1], A[2], Wa, B[0], B[1], B[2], Wb, Col[0], Col[1], Col[2], Inten);
    };
    const PushArcFlash = (Pos, Rad, Col, Inten) =>
    {
        ArcFlashes.push(Pos[0], Pos[1], Pos[2], Rad, Col[0], Col[1], Col[2], Inten);
    };
    const SubdivideSpark = (A, B, UDir, VDir, Amp, BaseW, Depth, SeedBase, CoolCol, Inten, ThermalUp, ForkQuota, MainChain) =>
    {
        const Steps = 1 << Depth;
        const Pts = new Array(Steps + 1);
        Pts[0] = [A[0], A[1], A[2]];
        Pts[Steps] = [B[0], B[1], B[2]];
        let Stride = Steps;
        let Scale = Amp;
        let Rng = 1;
        for (let D = 0; D < Depth; D++)
        {
            const Half = Stride >> 1;
            for (let I = 0; I < Steps; I += Stride)
            {
                const P0 = Pts[I], P1 = Pts[I + Stride];
                const Mx = (P0[0] + P1[0]) * 0.5, My = (P0[1] + P1[1]) * 0.5, Mz = (P0[2] + P1[2]) * 0.5;
                // Skewed sharp dielectric step offsets (avoid smooth uniform sine curves)
                const R1 = ArcHash(SeedBase + Rng * 1.73, 11.3) - 0.5;
                const R2 = ArcHash(SeedBase + Rng * 2.41, 23.7) - 0.5;
                const Kink = 0.65 + ArcHash(SeedBase + Rng * 3.19, 37.1) * 0.85;
                const Du = R1 * Scale * Kink, Dv = R2 * Scale * Kink;
                const MidT = (I + Half) / Steps;
                const Lift = Math.sin(Math.PI * MidT) * (ThermalUp / Depth);
                Pts[I + Half] = [
                    Mx + UDir[0] * Du + VDir[0] * Dv,
                    My + UDir[1] * Du + VDir[1] * Dv + Lift,
                    Mz + UDir[2] * Du + VDir[2] * Dv
                ];
                Rng++;
            }
            Stride = Half;
            Scale *= 0.54;
        }
        for (let I = 0; I < Steps; I++)
        {
            const T0 = I / Steps, T1 = (I + 1) / Steps;
            const Taper0 = MainChain ? (0.85 + 0.30 * Math.sin(Math.PI * T0)) : Math.max(0.18, 1.0 - T0 * 0.82);
            const Taper1 = MainChain ? (0.85 + 0.30 * Math.sin(Math.PI * T1)) : Math.max(0.16, 1.0 - T1 * 0.84);
            const SegFade = MainChain ? 1.0 : Math.max(0.14, 1.0 - T0 * 0.78);
            PushArcSeg(Pts[I], Pts[I + 1], BaseW * Taper0, BaseW * Taper1, CoolCol, Inten * SegFade);
        }
        // Spawn sharp acute-angle dielectric leader branches off interior knees
        if (ForkQuota > 0 && Steps >= 8)
        {
            const GapVec = Normalize3([B[0] - A[0], B[1] - A[1], B[2] - A[2]]);
            const SpanTotal = Math.hypot(B[0] - A[0], B[1] - A[1], B[2] - A[2]);
            for (let F = 0; F < ForkQuota; F++)
            {
                const Ratio = 0.18 + ((F + 0.45 * ArcHash(SeedBase, 71 + F)) / ForkQuota) * 0.64;
                const Idx = Math.max(2, Math.min(Steps - 2, Math.floor(Ratio * Steps)));
                const Root = Pts[Idx];
                const SideSign = (ArcHash(SeedBase, 91 + F) > 0.5 ? 1 : -1) * (0.48 + ArcHash(SeedBase, 95 + F) * 0.62);
                const VertSign = (ArcHash(SeedBase, 103 + F) - 0.44) * 0.85;
                const FDir = Normalize3([
                    GapVec[0] * 0.78 + UDir[0] * SideSign + VDir[0] * VertSign,
                    GapVec[1] * 0.78 + UDir[1] * SideSign + VDir[1] * VertSign,
                    GapVec[2] * 0.78 + UDir[2] * SideSign + VDir[2] * VertSign
                ]);
                const FLen = Math.min(1.6, SpanTotal * (0.20 + ArcHash(SeedBase, 113 + F) * 0.24));
                const Tip = [Root[0] + FDir[0] * FLen, Root[1] + FDir[1] * FLen, Root[2] + FDir[2] * FLen];
                const [FU, FV] = Orthonormal(FDir);
                SubdivideSpark(Root, Tip, FU, FV, FLen * 0.24, BaseW * 0.52, Math.max(2, Depth - 2), SeedBase + 409 + F * 67, CoolCol, Inten * 0.68, ThermalUp * 0.25, F % 2 === 0 && Depth >= 5 ? 1 : 0, false);
            }
        }
        return Pts;
    };
    for (const E of Scene.Effects)
    {
        if (!E.P.visible) continue;
        const P = E.P;
        if (!IsArcMode(P.arcMode)) continue;
        if (P.arcMode >= 2)
        {
            // Dynamic Plasma Cage Web (2) & Volumetric Lightning Storm Web (3) with Ball Capture
            const Org = P.origin;
            const CageR = Math.max(0.5, P.radius ?? 2.2);
            const StrikeAge = Scene.Time - (E.ArcStrikeAt ?? -99);
            const HoldDur = Math.max(0.10, P.arcHold ?? 0.22);
            const Envelope = (StrikeAge >= 0 && StrikeAge <= HoldDur)
                ? Math.max(0.45, Math.pow(1.0 - StrikeAge / HoldDur, 0.85))
                : 0.42;
            const BaseSeed = (E.ArcSeed ?? (E.Number * 97)) + Math.floor(Scene.Time * 11.0) * 13.7;
            const ColCage = P.arcMode === 2 ? [0.52, 0.68, 1.0] : [0.46, 0.82, 1.0];
            const Nodes = [];
            if (P.arcMode === 2)
            {
                const YB = Org[1] + Math.max(0.45, CageR * 0.45);
                const RingsN = 8;
                const Rot = Scene.Time * 0.16;
                Nodes.push([Org[0], Org[1] + 0.1, Org[2]]);
                for (let N = 0; N < RingsN; N++)
                {
                    const Ang = (N / RingsN) * Math.PI * 2 + Rot;
                    const PNode = [Org[0] + Math.cos(Ang) * CageR, YB + Math.sin(Ang * 2.0 + Scene.Time * 1.4) * 0.22, Org[2] + Math.sin(Ang) * CageR];
                    Nodes.push(PNode);
                    DrawElectrodeSphere(PNode, 0.11, [0.16, 0.20, 0.28, 0.96], [0.48, 0.84, 1.0, 0.92], false);
                    Line([PNode[0], 0.01, PNode[2]], PNode, [0.22, 0.26, 0.34, 0.72]);
                    if (N > 0) Line(Nodes[N], PNode, [0.28, 0.32, 0.40, 0.75]);
                }
                Line(Nodes[Nodes.length - 1], Nodes[1], [0.28, 0.32, 0.40, 0.75]);
                DrawElectrodeSphere(Nodes[0], 0.26, [0.35, 0.62, 1.0, 0.96], [0.75, 0.92, 1.0, 0.98], Selected === E.Token);
                PushArcFlash(Nodes[0], 0.42, [0.58, 0.88, 1.0], 1.15 * Envelope);
            }
            else
            {
                const Ex = Math.max(0.8, P.boxHalf?.[0] || 2.8);
                const Ey = Math.max(0.5, P.boxHalf?.[1] || 1.6);
                const Ez = Math.max(0.8, P.boxHalf?.[2] || 2.8);
                for (let N = 0; N < 9; N++)
                {
                    const Ph = Scene.Time * 0.55 + N * 1.73;
                    const PNode = [
                        Org[0] + Math.sin(Ph * 0.9 + N) * Ex * 0.85,
                        Math.max(0.32, Org[1] + Math.cos(Ph * 1.15 + N * 2.1) * Ey * 0.78),
                        Org[2] + Math.cos(Ph * 0.75 - N * 1.3) * Ez * 0.85
                    ];
                    Nodes.push(PNode);
                    DrawElectrodeSphere(PNode, 0.085, [0.22, 0.28, 0.36, 0.96], [0.52, 0.90, 1.0, 0.95], false);
                }
            }
            const Jitter = P.arcJitter ?? 0.64;
            const LinkCount = P.arcMode === 2 ? 9 : 11;
            for (let L = 0; L < LinkCount; L++)
            {
                const Ia = P.arcMode === 2 ? (L % 2 === 0 ? 0 : 1 + (L % (Nodes.length - 1))) : (L % Nodes.length);
                const Ib = P.arcMode === 2 ? (1 + ((L * 3 + Math.floor(ArcHash(BaseSeed, L) * 3)) % (Nodes.length - 1))) : ((L + 2 + Math.floor(ArcHash(BaseSeed, L * 3) * 3)) % Nodes.length);
                if (Ia === Ib) continue;
                const A = Nodes[Ia], B = Nodes[Ib];
                const DVec = Subtract3(B, A);
                const Span = Math.hypot(DVec[0], DVec[1], DVec[2]) || 0.2;
                const DirN = [DVec[0] / Span, DVec[1] / Span, DVec[2] / Span];
                const [SU, SV] = Orthonormal(DirN);
                SubdivideSpark(A, B, SU, SV, Math.min(0.75, Span * 0.22) * Jitter, 0.024, 4, BaseSeed + L * 31.7, ColCage, 1.45 * Envelope, 0.08, L % 2 === 0 ? 2 : 1, true);
                PushArcFlash(A, 0.16, ColCage, 0.95 * Envelope);
                PushArcFlash(B, 0.18, ColCage, 1.05 * Envelope);
            }
            if (Scene.Ball.Active)
            {
                const B = Scene.Ball;
                const DistToCage = Math.hypot(B.Pos[0] - Org[0], B.Pos[1] - Org[1], B.Pos[2] - Org[2]);
                if (DistToCage < CageR + 2.8)
                {
                    const CapN = Math.min(3, Nodes.length);
                    for (let C = 0; C < CapN; C++)
                    {
                        const SrcN = Nodes[(C * 3) % Nodes.length];
                        const DV = Subtract3(B.Pos, SrcN);
                        const Sp = Math.hypot(DV[0], DV[1], DV[2]) || 0.2;
                        const DN = [DV[0] / Sp, DV[1] / Sp, DV[2] / Sp];
                        const [SU, SV] = Orthonormal(DN);
                        const HitPt = [B.Pos[0] - DN[0] * B.Radius, B.Pos[1] - DN[1] * B.Radius, B.Pos[2] - DN[2] * B.Radius];
                        SubdivideSpark(SrcN, HitPt, SU, SV, Math.min(0.65, Sp * 0.24) * Jitter, 0.032, 4, BaseSeed + 901 + C * 47, [0.78, 0.72, 1.0], 2.1, 0.12, 3, true);
                        PushArcFlash(HitPt, 0.28, [0.82, 0.85, 1.0], 1.8);
                    }
                }
            }
            continue;
        }
        const IsStatic = P.arcMode === 1;
        const PosA = P.origin;
        const PosB = P.targetPos || [PosA[0] + 4, PosA[1], PosA[2]];
        const RadA = Math.max(0.08, P.radius ?? 0.45);
        const RadB = Math.max(0.08, P.targetRadius ?? 0.45);
        const ChosenFx = Selected === E.Token;
        const HoverA = Scene.ArcHover?.EffectToken === E.Token && Scene.ArcHover?.Which === 'origin';
        const HoverB = Scene.ArcHover?.EffectToken === E.Token && Scene.ArcHover?.Which === 'targetPos';
        const DragA = Scene.ArcDragging?.EffectToken === E.Token && Scene.ArcDragging?.Which === 'origin';
        const DragB = Scene.ArcDragging?.EffectToken === E.Token && Scene.ArcDragging?.Which === 'targetPos';

        if (P.showElectrodes !== false)
        {
            const ColA_Sphere = [0.16, 0.20, 0.26, 0.94];
            const ColB_Sphere = [0.20, 0.19, 0.28, 0.94];
            DrawElectrodeSphere(PosA, RadA, ColA_Sphere, IsStatic ? [0.42, 0.88, 1.0, 0.9] : [0.46, 0.80, 1.0, 0.9], ChosenFx || HoverA || DragA);
            DrawElectrodeSphere(PosB, RadB, ColB_Sphere, IsStatic ? [0.76, 0.56, 1.0, 0.9] : [0.60, 0.72, 1.0, 0.9], ChosenFx || HoverB || DragB);
        }

        const Delta = [PosB[0] - PosA[0], PosB[1] - PosA[1], PosB[2] - PosA[2]];
        const CenterDist = Math.hypot(Delta[0], Delta[1], Delta[2]) || 0.001;
        const Dir = [Delta[0] / CenterDist, Delta[1] / CenterDist, Delta[2] / CenterDist];
        const [SideU, UpPerp] = Orthonormal(Dir);

        // Compute realistic instantaneous discharge window [0 .. arcHold]
        const StrikeAge = Scene.Time - (E.ArcStrikeAt ?? -99);
        const HoldDur = Math.max(0.08, P.arcHold ?? (IsStatic ? 0.24 : 0.30));
        const ActiveStrike = StrikeAge >= 0 && StrikeAge <= HoldDur;

        // Subtle electrode rim corona strictly ON Sphere A/B when idle in static mode
        if (!ActiveStrike)
        {
            if (IsStatic)
            {
                const IdleFlicker = 0.22 + 0.16 * Math.sin(Scene.Time * 31.0 + E.Number);
                PushArcFlash([PosA[0] + Dir[0] * RadA, PosA[1] + Dir[1] * RadA, PosA[2] + Dir[2] * RadA], 0.16, [0.45, 0.82, 1.0], IdleFlicker * 0.75);
                PushArcFlash([PosB[0] - Dir[0] * RadB, PosB[1] - Dir[1] * RadB, PosB[2] - Dir[2] * RadB], 0.16, [0.68, 0.60, 1.0], IdleFlicker * 0.75);
            }
            continue;
        }

        const UAge = StrikeAge / HoldDur;
        const Snap = Math.min(1, StrikeAge / 0.012);
        const Decay = Math.pow(Math.max(0, 1.0 - UAge), IsStatic ? 1.25 : 1.45);
        const Restrike1 = Math.exp(-Math.pow((UAge - 0.38) / 0.055, 2)) * 0.62;
        const Restrike2 = Math.exp(-Math.pow((UAge - 0.70) / 0.045, 2)) * 0.34;
        const Envelope = Snap * Math.min(1.25, Decay * 1.15 + Restrike1 + Restrike2);
        if (Envelope <= 0.02) continue;

        // Temperature-mapped air-plasma cooling: blinding blue-white -> sapphire cyan -> violet afterglow
        const CoolCol = IsStatic
            ? [0.42 + 0.45 * Decay, 0.56 + 0.40 * Decay, 1.0]
            : [0.36 + 0.58 * Decay, 0.58 + 0.40 * Decay, 1.0];

        const ArchBow = P.arcBow ?? (IsStatic ? 0.32 : 0.14);
        const ArcCount = Math.max(1, Math.min(6, Math.round(P.arcCount ?? (IsStatic ? 3 : 1))));
        const Jitter = P.arcJitter ?? (IsStatic ? 0.42 : 0.62);
        const BaseSeed = (E.ArcSeed ?? (E.Number * 97)) + Math.floor(UAge * 2.6) * 7.13;

        for (let K = 0; K < ArcCount; K++)
        {
            const KSeed = BaseSeed + K * 43.17;
            const Lx = (ArcHash(KSeed, 1.1) - 0.5) * 0.54;
            const Ly = (ArcHash(KSeed, 2.2) - 0.5) * 0.44 + (ArchBow > 0 ? 0.10 : -0.10);
            const Rx = (ArcHash(KSeed, 3.3) - 0.5) * 0.52;
            const Ry = (ArcHash(KSeed, 4.4) - 0.5) * 0.42 + (ArchBow > 0 ? 0.10 : -0.10);
            const CapA = Normalize3([Dir[0] + SideU[0] * Lx + UpPerp[0] * Ly, Dir[1] + SideU[1] * Lx + UpPerp[1] * Ly, Dir[2] + SideU[2] * Lx + UpPerp[2] * Ly]);
            const CapB = Normalize3([-Dir[0] + SideU[0] * Rx + UpPerp[0] * Ry, -Dir[1] + SideU[1] * Rx + UpPerp[1] * Ry, -Dir[2] + SideU[2] * Rx + UpPerp[2] * Ry]);
            const StartPt = [PosA[0] + CapA[0] * RadA, PosA[1] + CapA[1] * RadA, PosA[2] + CapA[2] * RadA];
            const EndPt = [PosB[0] + CapB[0] * RadB, PosB[1] + CapB[1] * RadB, PosB[2] + CapB[2] * RadB];
            const SpanGap = Math.max(0.25, Math.hypot(EndPt[0] - StartPt[0], EndPt[1] - StartPt[1], EndPt[2] - StartPt[2]));
            const Amp = Math.min(1.15, SpanGap * 0.21) * Jitter * (K === 0 ? 1.0 : 0.85);
            const BaseW = (K === 0 ? 0.036 : 0.022) * (0.65 + 0.55 * Envelope);
            const BoltInten = (K === 0 ? 1.85 : 1.05) * Envelope;
            const ThermalLift = ArchBow + StrikeAge * 0.55;
            const Depth = IsStatic ? 4 : 5;
            const Forks = K === 0 ? (IsStatic ? 2 : 4) : (IsStatic ? 1 : 2);

            SubdivideSpark(StartPt, EndPt, SideU, UpPerp, Amp, BaseW, Depth, KSeed, CoolCol, BoltInten, ThermalLift, Forks, true);

            // Bright cathode spot & electrode impact corona strictly at Sphere A and Sphere B surface contacts
            PushArcFlash(StartPt, (K === 0 ? 0.24 : 0.14) * (0.55 + 0.65 * Envelope), CoolCol, (K === 0 ? 1.55 : 0.85) * Envelope);
            PushArcFlash(EndPt, (K === 0 ? 0.30 : 0.17) * (0.55 + 0.70 * Envelope), CoolCol, (K === 0 ? 1.85 : 0.95) * Envelope);
        }
    }

    // 1c. Continuous Coherent Laser & Plasma Beams (placeable Muzzle + Target, axial plasma wave & impact flares)
    for (const E of Scene.Effects)
    {
        if (!E.P.visible) continue;
        const P = E.P;
        if ((P.beamMode || 0) <= 0) continue;
        const PosA = P.origin;
        const PosB = P.targetPos || [PosA[0] + 4.8, PosA[1] - 0.8, PosA[2]];
        const Delta = [PosB[0] - PosA[0], PosB[1] - PosA[1], PosB[2] - PosA[2]];
        const Span = Math.hypot(Delta[0], Delta[1], Delta[2]) || 0.001;
        const Dir = [Delta[0] / Span, Delta[1] / Span, Delta[2] / Span];
        const [SideU, UpPerp] = Orthonormal(Dir);
        const BeamW = Math.max(0.012, P.beamWidth ?? 0.048);
        const PulseSpd = P.beamPulse ?? 6.0;
        const ColCore = (PE.evalColorRampAt && PE.getColorStops) ? PE.evalColorRampAt(PE.getColorStops(P), 0.5, P) : (P.colC || [0.35, 0.92, 1.0, 1.0]);
        const ChosenFx = Selected === E.Token;

        if (P.showElectrodes !== false)
        {
            const RingColA = ChosenFx ? [1.0, 0.85, 0.36, 0.96] : [0.38, 0.92, 1.0, 0.86];
            const RingColB = ChosenFx ? [1.0, 0.85, 0.36, 0.96] : [0.95, 0.56, 0.32, 0.88];
            RingXZ(PosA[0], PosA[1], PosA[2], Math.max(0.14, P.radius ?? 0.22), 20, RingColA);
            RingXZ(PosB[0], PosB[1], PosB[2], Math.max(0.14, P.targetRadius ?? 0.26), 20, RingColB);
            Line(PosA, [PosA[0], 0.02, PosA[2]], [RingColA[0], RingColA[1], RingColA[2], 0.28]);
            Line(PosB, [PosB[0], 0.02, PosB[2]], [RingColB[0], RingColB[1], RingColB[2], 0.28]);
        }

        const Steps = 24;
        for (let S = 0; S < Steps; S++)
        {
            const U0 = S / Steps, U1 = (S + 1) / Steps;
            const Wave0 = 0.84 + 0.32 * Math.sin(U0 * 14.0 - Scene.Time * PulseSpd * 3.0);
            const Wave1 = 0.84 + 0.32 * Math.sin(U1 * 14.0 - Scene.Time * PulseSpd * 3.0);
            const A0 = [PosA[0] + Delta[0] * U0, PosA[1] + Delta[1] * U0, PosA[2] + Delta[2] * U0];
            const A1 = [PosA[0] + Delta[0] * U1, PosA[1] + Delta[1] * U1, PosA[2] + Delta[2] * U1];
            PushArcSeg(A0, A1, BeamW * Wave0, BeamW * Wave1, ColCore, 1.85);

            // Helical plasma containment rib spiralling tightly around beam core
            const Ph0 = U0 * 12.0 - Scene.Time * PulseSpd * 4.2;
            const Ph1 = U1 * 12.0 - Scene.Time * PulseSpd * 4.2;
            const Rw = BeamW * 1.65;
            const H0 = [A0[0] + (SideU[0] * Math.cos(Ph0) + UpPerp[0] * Math.sin(Ph0)) * Rw, A0[1] + (SideU[1] * Math.cos(Ph0) + UpPerp[1] * Math.sin(Ph0)) * Rw, A0[2] + (SideU[2] * Math.cos(Ph0) + UpPerp[2] * Math.sin(Ph0)) * Rw];
            const H1 = [A1[0] + (SideU[0] * Math.cos(Ph1) + UpPerp[0] * Math.sin(Ph1)) * Rw, A1[1] + (SideU[1] * Math.cos(Ph1) + UpPerp[1] * Math.sin(Ph1)) * Rw, A1[2] + (SideU[2] * Math.cos(Ph1) + UpPerp[2] * Math.sin(Ph1)) * Rw];
            PushArcSeg(H0, H1, BeamW * 0.42, BeamW * 0.42, ColCore, 0.92);
        }

        const Flick = 0.92 + 0.18 * Math.sin(Scene.Time * 37.0 + E.Number);
        PushArcFlash(PosA, Math.max(0.24, BeamW * 6.5), ColCore, 1.45 * Flick);
        PushArcFlash(PosB, Math.max(0.32, BeamW * 8.5), [1.0, 0.78, 0.48], 1.75 * Flick);
    }
    const PoleTypes = new Set(['Attractor', 'Repulsor', 'Gravity', 'Blast', 'Magnetic']);
    for (const Src of Scene.FieldScene.Sources)
    {
        const Meta = FC().TypeById[Src.Type];
        if (!Meta || !Src.Enabled) continue;
        const SelectedSrc = Selected === ('src:' + Src.Token);
        const Rgb = Src.UseFormula ? [1.0, 0.71, 0.33] : HexToRgb01(Meta.Colour);
        const P = Src.Centre, R = Math.max(0.2, Src.Radius || 3);

        if (Src.Type === 'WindGenerator')
        {
            const Turn = ((Src.Bearing || 0) * Math.PI) / 180;
            const Fwd = [Math.sin(Turn), 0, -Math.cos(Turn)];
            const Right = [Math.cos(Turn), 0, Math.sin(Turn)];
            const Up = [0, 1, 0];
            const HubY = P[1] < 0.35 ? 1.02 : P[1];
            const Hub = [P[0], HubY, P[2]];
            const LocalPt = (Lx, Ly, Lz) => [
                Hub[0] + Right[0] * Lx + Up[0] * Ly + Fwd[0] * Lz,
                Hub[1] + Right[1] * Lx + Up[1] * Ly + Fwd[1] * Lz,
                Hub[2] + Right[2] * Lx + Up[2] * Ly + Fwd[2] * Lz
            ];

            // Sleek 32-segment chamfered airfoil shroud ring (no blocky cylinder or plume cone)
            const Segs = 32;
            const ShroudProfile = [
                [0.37, -0.09], [0.40, -0.05], [0.405, 0.04], [0.38, 0.11],
                [0.355, 0.11], [0.35, 0.0], [0.355, -0.09], [0.37, -0.09]
            ];
            const ShroudCol = SelectedSrc ? [0.30, 0.40, 0.48, 0.94] : [0.22, 0.27, 0.33, 0.92];
            const RimCol = SelectedSrc ? [0.96, 0.78, 0.36, 0.95] : [0.46, 0.80, 0.78, 0.88];
            for (let S = 0; S < Segs; S++)
            {
                const A0 = (S / Segs) * Math.PI * 2, A1 = ((S + 1) / Segs) * Math.PI * 2;
                const C0 = Math.cos(A0), S0 = Math.sin(A0), C1 = Math.cos(A1), S1 = Math.sin(A1);
                for (let K = 0; K < ShroudProfile.length - 1; K++)
                {
                    const [R0, Z0] = ShroudProfile[K], [R1, Z1] = ShroudProfile[K + 1];
                    const Q0 = LocalPt(C0 * R0, S0 * R0, Z0), Q1 = LocalPt(C1 * R0, S1 * R0, Z0);
                    const Q2 = LocalPt(C1 * R1, S1 * R1, Z1), Q3 = LocalPt(C0 * R1, S0 * R1, Z1);
                    const Col = (K === 2 || K === 3) ? RimCol : ShroudCol;
                    Face(Q0, Q1, Q2, Col); Face(Q0, Q2, Q3, Col);
                }
            }

            // Smooth parabolic nose spinner + 7 curved swept scimitar rotor blades
            const SpinSegs = 16;
            const SpinProf = [[0.088, -0.04], [0.082, 0.03], [0.052, 0.095], [0.008, 0.135]];
            const HubCol = [0.56, 0.62, 0.68, 0.96];
            for (let S = 0; S < SpinSegs; S++)
            {
                const A0 = (S / SpinSegs) * Math.PI * 2, A1 = ((S + 1) / SpinSegs) * Math.PI * 2;
                const C0 = Math.cos(A0), S0 = Math.sin(A0), C1 = Math.cos(A1), S1 = Math.sin(A1);
                for (let K = 0; K < SpinProf.length - 1; K++)
                {
                    const [R0, Z0] = SpinProf[K], [R1, Z1] = SpinProf[K + 1];
                    const Q0 = LocalPt(C0 * R0, S0 * R0, Z0), Q1 = LocalPt(C1 * R0, S1 * R0, Z0);
                    const Q2 = LocalPt(C1 * R1, S1 * R1, Z1), Q3 = LocalPt(C0 * R1, S0 * R1, Z1);
                    Face(Q0, Q1, Q2, HubCol); Face(Q0, Q2, Q3, HubCol);
                }
            }
            const BladeSpin = Scene.Time * (2.6 + Math.abs(Src.Strength || 6) * 0.72);
            const BladeCol = [0.76, 0.82, 0.86, 0.95];
            const Stations = [
                { r: 0.085, wLead: -0.022, wTrail: 0.028, zLead: 0.028, zTrail: -0.018, sweep: 0.0 },
                { r: 0.185, wLead: -0.036, wTrail: 0.042, zLead: 0.024, zTrail: -0.022, sweep: 0.14 },
                { r: 0.275, wLead: -0.030, wTrail: 0.034, zLead: 0.018, zTrail: -0.018, sweep: 0.28 },
                { r: 0.340, wLead: -0.014, wTrail: 0.016, zLead: 0.010, zTrail: -0.010, sweep: 0.38 }
            ];
            for (let B = 0; B < 7; B++)
            {
                const BaseAng = BladeSpin + (B * Math.PI * 2) / 7;
                const RingPts = Stations.map(St =>
                {
                    const A = BaseAng + St.sweep;
                    const Ca = Math.cos(A), Sa = Math.sin(A);
                    const Tx = -Sa, Ty = Ca;
                    const Cx = Ca * St.r, Cy = Sa * St.r;
                    return [
                        LocalPt(Cx + Tx * St.wLead, Cy + Ty * St.wLead, St.zLead),
                        LocalPt(Cx + Tx * St.wTrail, Cy + Ty * St.wTrail, St.zTrail)
                    ];
                });
                for (let K = 0; K < RingPts.length - 1; K++)
                {
                    const [L0, T0] = RingPts[K], [L1, T1] = RingPts[K + 1];
                    Face(L0, L1, T1, BladeCol); Face(L0, T1, T0, BladeCol);
                }
            }

            // Slim architectural hairline floor strut + base ring
            Line([P[0], 0.02, P[2]], [P[0], HubY - 0.38, P[2]], [0.46, 0.52, 0.60, SelectedSrc ? 0.85 : 0.45]);
            RingXZ(P[0], 0.03, P[2], 0.24, 24, SelectedSrc ? [0.96, 0.78, 0.36, 0.85] : [0.46, 0.52, 0.60, 0.38]);
        }
        else if (PoleTypes.has(Src.Type))
        {
            // Pole sources use crisp 2D circle-with-(+/−) badges rendered in RenderSourceDebugMarkers(); keep 3D clean
            if (SelectedSrc)
            {
                const Y0 = Math.max(0.04, P[1]);
                RingXZ(P[0], Y0, P[2], 0.32, 28, [1.0, 0.74, 0.32, 0.88]);
                if (P[1] > 0.2) Line([P[0], 0.03, P[2]], P, [...Rgb, 0.48]);
            }
        }
        else
        {
            const BeaconPos = [P[0], Math.max(0.18, P[1]), P[2]];
            OctahedronBeacon(BeaconPos, SelectedSrc ? 0.16 : 0.11, [...Rgb, 0.90]);
            if (SelectedSrc)
            {
                RingXZ(BeaconPos[0], Math.max(0.04, P[1]), BeaconPos[2], 0.30, 28, [1.0, 0.71, 0.33, 0.88]);
                if (Meta.Bearings?.length)
                {
                    const Key = Meta.Bearings[0][0];
                    const Rad = ((Src[Key] || 0) * Math.PI) / 180;
                    const Tip = [P[0] + Math.sin(Rad) * Math.min(R * 0.5, 1.4), BeaconPos[1], P[2] - Math.cos(Rad) * Math.min(R * 0.5, 1.4)];
                    Line(BeaconPos, Tip, [1.0, 0.71, 0.33, 0.85]);
                }
            }
        }

        if (Scene.Overlay.Bounds)
        {
            const BoundCol = [...Rgb, SelectedSrc ? 0.65 : 0.22];
            if (Src.Reach === 'Sphere' || Src.Reach === 'Column')
            {
                RingXZ(P[0], Math.max(0.04, P[1]), P[2], R, 40, BoundCol);
            }
            else
            {
                const Ext = FC().ResolveBoxExtents(Src);
                const Rad = ((Src.Bearing || 0) * Math.PI) / 180;
                const Rot = (Lx, Lz) => [P[0] + Lx * Math.cos(Rad) - (Lz - Ext.OffsetZ) * Math.sin(Rad), P[2] + Lx * Math.sin(Rad) + (Lz - Ext.OffsetZ) * Math.cos(Rad)];
                const C0 = Rot(-Ext.HalfX, -Ext.HalfZ), C1 = Rot(Ext.HalfX, -Ext.HalfZ), C2 = Rot(Ext.HalfX, Ext.HalfZ), C3 = Rot(-Ext.HalfX, Ext.HalfZ);
                const Y0 = Math.max(0.04, P[1]);
                for (const [A, B] of [[C0, C1], [C1, C2], [C2, C3], [C3, C0]]) Line([A[0], Y0, A[1]], [B[0], Y0, B[1]], BoundCol);
            }
        }
    }

    // 3. Volumetric 3D Bidirectional RK4 Streamlines (VectorFieldVisualizer Dual-Crossed 3D Ribbons + Arrowheads, Engineering palette, zero glow)
    if (Scene.Overlay.Enabled && Scene.Overlay.Streamlines3D && Scene.PreparedField)
    {
        const Chan = Scene.Overlay.Contribution === 'Damp' ? 'Flow' : Scene.Overlay.Contribution;
        const SliceY = Scene.FieldScene.Visualization.SliceHeight ?? 1.5;
        const Solo = Scene.FieldScene.Visualization.Solo || '';
        const HasDynamic = Scene.FieldScene.Sources.some(S => S.Enabled && S.Activation !== 'Always');
        const TimeBucket = HasDynamic ? Math.round(Scene.Time * 6) : 0;
        const SrcSig = Scene.FieldScene.Sources.map(S => `${S.Token}:${S.Enabled}:${S.Type}:${S.Strength}:${S.Swirl}:${S.Bearing}:${S.Centre.join(',')}:${S.Radius}:${S.UseFormula}:${S.FormulaCode}`).join('|');
        const StreamKey = `${Chan}:${SliceY.toFixed(2)}:${Solo}:${Scene.Wind.windScale.toFixed(2)}:${TimeBucket}:${SrcSig}`;

        if (Stream3DCache.Key !== StreamKey)
        {
            const VBuf = [0, 0, 0];
            const StepSize = 0.24, HalfSteps = 13;
            const EngStops = [[15, 28, 38], [46, 110, 125], [89, 166, 110], [212, 181, 102], [232, 107, 79]];
            const EngRgb = Mag =>
            {
                const T = Math.max(0.22, Clamp(Mag / 14, 0, 1)) * (EngStops.length - 1);
                const I = Math.min(EngStops.length - 2, Math.floor(T)), F = T - I;
                const A = EngStops[I], B = EngStops[I + 1];
                return [(A[0] + (B[0] - A[0]) * F) / 255, (A[1] + (B[1] - A[1]) * F) / 255, (A[2] + (B[2] - A[2]) * F) / 255];
            };
            const SampleUnit = (Px, Py, Pz) =>
            {
                VBuf[0] = VBuf[1] = VBuf[2] = 0;
                FC().EvaluatePrepared(Scene.FieldScene, Scene.PreparedField, Chan, Px, Py, Pz, 0.5, VBuf, Scene.FieldScene.Visualization.Solo, 'Particles');
                const Gain = Chan === 'Flow' ? (Scene.Wind?.windScale ?? 1) : 1;
                VBuf[0] *= Gain; VBuf[1] *= Gain; VBuf[2] *= Gain;
                const M = Math.hypot(VBuf[0], VBuf[1], VBuf[2]);
                return M >= 0.12 ? [VBuf[0] / M, VBuf[1] / M, VBuf[2] / M, M] : null;
            };
            const TraceDir = (Sx, Sy, Sz, Sign) =>
            {
                const Pts = [];
                let X = Sx, Y = Sy, Z = Sz, PrevDx = 0, PrevDy = 0, PrevDz = 0;
                for (let S = 0; S < HalfSteps; S++)
                {
                    const K1 = SampleUnit(X, Y, Z); if (!K1) break;
                    const Ds = Sign * StepSize, Half = Ds * 0.5;
                    const K2 = SampleUnit(X + K1[0] * Half, Y + K1[1] * Half, Z + K1[2] * Half); if (!K2) break;
                    const K3 = SampleUnit(X + K2[0] * Half, Y + K2[1] * Half, Z + K2[2] * Half); if (!K3) break;
                    const K4 = SampleUnit(X + K3[0] * Ds, Y + K3[1] * Ds, Z + K3[2] * Ds); if (!K4) break;
                    const Dx = (K1[0] + 2 * K2[0] + 2 * K3[0] + K4[0]) / 6;
                    const Dy = (K1[1] + 2 * K2[1] + 2 * K3[1] + K4[1]) / 6;
                    const Dz = (K1[2] + 2 * K2[2] + 2 * K3[2] + K4[2]) / 6;
                    if (Math.hypot(Dx, Dy, Dz) < 0.25) break;
                    if (S > 2 && (Dx * PrevDx + Dy * PrevDy + Dz * PrevDz) < -0.35) break;
                    PrevDx = Dx; PrevDy = Dy; PrevDz = Dz;
                    const Nx = X + Dx * Ds, Ny = Clamp(Y + Dy * Ds, 0.08, 7.6), Nz = Z + Dz * Ds;
                    if (Math.abs(Nx) > 5.8 || Math.abs(Nz) > 5.8) break;
                    X = Nx; Y = Ny; Z = Nz;
                    Pts.push([X, Y, Z, K2[3]]);
                }
                return Pts;
            };

            const Seeds = [];
            const Seen = new Set();
            const PushSeed = (X, Y, Z, Force = false) =>
            {
                if (Math.abs(X) > 5.6 || Math.abs(Z) > 5.6 || Y < 0.25 || Y > 7.4) return;
                const Key = `${Math.round(X / 1.15)},${Math.round(Y / 1.15)},${Math.round(Z / 1.15)}`;
                if (!Force && Seen.has(Key)) return;
                Seen.add(Key);
                Seeds.push([X, Y, Z]);
            };

            for (const Src of Scene.FieldScene.Sources)
            {
                if (!Src.Enabled || (Solo && Src.Token !== Solo)) continue;
                const RingR = Clamp((Src.Radius || 2.5) * 0.44, 0.55, 2.2);
                const Cy = Clamp(Src.Centre[1] < 0.35 ? SliceY : Src.Centre[1], 0.45, 5.8);
                for (let K = 0; K < 6; K++)
                {
                    const A = (K / 6) * Math.PI * 2 + 0.2;
                    PushSeed(Src.Centre[0] + Math.cos(A) * RingR, Cy, Src.Centre[2] + Math.sin(A) * RingR, true);
                }
                const UpY = Clamp(Cy + RingR * Math.sin(0.68), 0.6, 6.8), UpR = RingR * Math.cos(0.68);
                for (let K = 0; K < 4; K++)
                {
                    const A = (K / 4) * Math.PI * 2 + 0.5;
                    PushSeed(Src.Centre[0] + Math.cos(A) * UpR, UpY, Src.Centre[2] + Math.sin(A) * UpR, true);
                }
            }
            const StrataY = [SliceY, Clamp(SliceY + 1.6, 0.5, 5.8), Clamp(SliceY + 3.2, 0.8, 6.8)];
            const GridCoords = [-4.4, -2.2, 0.0, 2.2, 4.4];
            for (let Li = 0; Li < StrataY.length && Seeds.length < 76; Li++)
            {
                const Sy = StrataY[Li];
                for (let RIdx = 0; RIdx < GridCoords.length && Seeds.length < 76; RIdx++)
                {
                    const Stag = (RIdx % 2) * 0.9 + Li * 0.45;
                    for (const Sx of GridCoords)
                    {
                        if (Seeds.length >= 76) break;
                        PushSeed(Sx + (Stag - 0.9) * 0.45, Sy, GridCoords[RIdx]);
                    }
                }
            }

            const Built = [];
            const PushTri = (P0, P1, P2, N, Col) =>
            {
                Built.push(P0[0], P0[1], P0[2], N[0], N[1], N[2], ...Col);
                Built.push(P1[0], P1[1], P1[2], N[0], N[1], N[2], ...Col);
                Built.push(P2[0], P2[1], P2[2], N[0], N[1], N[2], ...Col);
            };
            const PushQuad = (A0, B0, A1, B1, N, Col) =>
            {
                PushTri(A0, B0, A1, N, Col);
                PushTri(B0, B1, A1, N, Col);
            };

            const HalfWidth = 0.015;
            for (const [Sx, Sy, Sz] of Seeds)
            {
                const Seed = SampleUnit(Sx, Sy, Sz);
                if (!Seed) continue;
                const Back = TraceDir(Sx, Sy, Sz, -1).reverse();
                const Fwd = TraceDir(Sx, Sy, Sz, 1);
                const Curve = [...Back, [Sx, Sy, Sz, Seed[3]], ...Fwd];
                if (Curve.length < 4) continue;

                const L1 = [], R1 = [], L2 = [], R2 = [], Cols = [], Frames = [];
                for (let I = 0; I < Curve.length; I++)
                {
                    const P = Curve[I];
                    const Prev = Curve[Math.max(0, I - 1)];
                    const Next = Curve[Math.min(Curve.length - 1, I + 1)];
                    const Tan = Normalize3([Next[0] - Prev[0], Next[1] - Prev[1], Next[2] - Prev[2]]);
                    const [Side, Norm] = Orthonormal(Tan);
                    const Pr = I / (Curve.length - 1);
                    const W = HalfWidth * (0.58 + 0.42 * Math.sin(Pr * Math.PI));
                    L1.push([P[0] - Side[0] * W, P[1] - Side[1] * W, P[2] - Side[2] * W]);
                    R1.push([P[0] + Side[0] * W, P[1] + Side[1] * W, P[2] + Side[2] * W]);
                    L2.push([P[0] - Norm[0] * W, P[1] - Norm[1] * W, P[2] - Norm[2] * W]);
                    R2.push([P[0] + Norm[0] * W, P[1] + Norm[1] * W, P[2] + Norm[2] * W]);
                    Cols.push([...EngRgb(P[3]), 0.86]);
                    Frames.push([Tan, Side, Norm]);
                }

                for (let I = 0; I < Curve.length - 1; I++)
                {
                    const [Tan, Side, Norm] = Frames[I];
                    const Col = Cols[I];
                    PushQuad(L1[I], R1[I], L1[I + 1], R1[I + 1], Norm, Col);
                    PushQuad(L2[I], R2[I], L2[I + 1], R2[I + 1], Side, Col);

                    if (I > 2 && I < Curve.length - 3 && I % 9 === 4)
                    {
                        const P = Curve[I];
                        const TipW = HalfWidth * 3.1, TipL = HalfWidth * 5.6;
                        const Tip = [P[0] + Tan[0] * TipL * 0.78, P[1] + Tan[1] * TipL * 0.78, P[2] + Tan[2] * TipL * 0.78];
                        const Bx = P[0] - Tan[0] * TipL * 0.35, By = P[1] - Tan[1] * TipL * 0.35, Bz = P[2] - Tan[2] * TipL * 0.35;
                        const ACol = [Math.min(1, Col[0] + 0.14), Math.min(1, Col[1] + 0.14), Math.min(1, Col[2] + 0.14), 0.94];
                        PushTri([Bx - Side[0] * TipW, By - Side[1] * TipW, Bz - Side[2] * TipW], [Bx + Side[0] * TipW, By + Side[1] * TipW, Bz + Side[2] * TipW], Tip, Norm, ACol);
                        PushTri([Bx - Norm[0] * TipW, By - Norm[1] * TipW, Bz - Norm[2] * TipW], [Bx + Norm[0] * TipW, By + Norm[1] * TipW, Bz + Norm[2] * TipW], Tip, Side, ACol);
                    }
                }
            }
            Stream3DCache = { Key: StreamKey, Mesh: Built };
        }
        for (let I = 0; I < Stream3DCache.Mesh.length; I++) Mesh.push(Stream3DCache.Mesh[I]);
    }

    // 4. Placed 3D Meteorological Cup Anemometer & Wind Vane Station
    if (Scene.ProbeEnabled)
    {
        const [Px, Py, Pz] = Scene.Probe;
        const Prep = Scene.PreparedField || FC().Prepare(Scene.FieldScene, Scene.Time);
        const Vz = Scene.FieldScene.Visualization;
        const ProbeAll = FC().EvaluateAllPrepared(Scene.FieldScene, Prep, Px, Py, Pz, 0.5, Vz.Solo, 'Particles');
        const ActiveProbe = Scene.AnemometerDragging || Scene.AnemometerHover || Scene.AnemometerPlacing;
        const MastCol = ActiveProbe ? [0.64, 0.94, 0.84, 0.98] : [0.40, 0.46, 0.54, 0.96];
        const HousingCol = [0.22, 0.27, 0.33, 0.96];
        const AccentCol = ActiveProbe ? [0.98, 0.80, 0.38, 0.98] : [0.46, 0.84, 0.74, 0.95];
        const CupCol = [0.84, 0.89, 0.93, 0.97];

        const CylinderY = (Cx, Y0, Y1, Cz, R0, R1, Segs, Col) =>
        {
            for (let I = 0; I < Segs; I++)
            {
                const A0 = (I / Segs) * Math.PI * 2, A1 = ((I + 1) / Segs) * Math.PI * 2;
                const C0 = Math.cos(A0), S0 = Math.sin(A0), C1 = Math.cos(A1), S1 = Math.sin(A1);
                const P00 = [Cx + C0 * R0, Y0, Cz + S0 * R0], P10 = [Cx + C1 * R0, Y0, Cz + S1 * R0];
                const P01 = [Cx + C0 * R1, Y1, Cz + S0 * R1], P11 = [Cx + C1 * R1, Y1, Cz + S1 * R1];
                Face(P00, P10, P11, Col); Face(P00, P11, P01, Col);
            }
        };

        // Tripod ground feet & slim tapered mast
        const FootR = 0.16;
        RingXZ(Px, 0.025, Pz, FootR, 24, [0.48, 0.84, 0.74, ActiveProbe ? 0.85 : 0.42]);
        for (let T = 0; T < 3; T++)
        {
            const A = (T * Math.PI * 2) / 3 + 0.35;
            Line([Px + Math.cos(A) * FootR, 0.025, Pz + Math.sin(A) * FootR], [Px, Math.min(Py * 0.28, 0.24), Pz], [0.44, 0.50, 0.58, 0.88]);
        }
        if (Py > 0.12) CylinderY(Px, 0.025, Py - 0.04, Pz, 0.020, 0.013, 8, MastCol);

        // Anemometer sensor housing hub & accent collar
        CylinderY(Px, Py - 0.045, Py + 0.045, Pz, 0.036, 0.034, 12, HousingCol);
        CylinderY(Px, Py + 0.028, Py + 0.048, Pz, 0.039, 0.039, 12, AccentCol);
        CylinderY(Px, Py + 0.048, Py + 0.095, Pz, 0.014, 0.010, 8, CupCol);

        // 3-Cup Meteorological Rotor with 3D conical cups
        const RotorTheta = Scene.Time * (1.2 + ProbeAll.FlowMag * 1.45);
        const ArmR = 0.165, RotorY = Py + 0.082;
        for (let K = 0; K < 3; K++)
        {
            const Ang = RotorTheta + (K * Math.PI * 2) / 3;
            const Ca = Math.cos(Ang), Sa = Math.sin(Ang);
            const Tx = Px + Ca * ArmR, Tz = Pz + Sa * ArmR;
            Line([Px, RotorY, Pz], [Tx, RotorY, Tz], CupCol);
            // Tangential cup axis
            const Ax = -Sa, Az = Ca;
            const Up = [0, 1, 0];
            const Rad = [Ca, 0, Sa];
            const CupR = 0.034, CupD = 0.046;
            const RimC = [Tx + Ax * 0.012, RotorY, Tz + Az * 0.012];
            const Apex = [Tx - Ax * CupD, RotorY, Tz - Az * CupD];
            for (let S = 0; S < 6; S++)
            {
                const B0 = (S / 6) * Math.PI * 2, B1 = ((S + 1) / 6) * Math.PI * 2;
                const R0 = [
                    RimC[0] + (Rad[0] * Math.cos(B0) + Up[0] * Math.sin(B0)) * CupR,
                    RimC[1] + (Rad[1] * Math.cos(B0) + Up[1] * Math.sin(B0)) * CupR,
                    RimC[2] + (Rad[2] * Math.cos(B0) + Up[2] * Math.sin(B0)) * CupR
                ];
                const R1 = [
                    RimC[0] + (Rad[0] * Math.cos(B1) + Up[0] * Math.sin(B1)) * CupR,
                    RimC[1] + (Rad[1] * Math.cos(B1) + Up[1] * Math.sin(B1)) * CupR,
                    RimC[2] + (Rad[2] * Math.cos(B1) + Up[2] * Math.sin(B1)) * CupR
                ];
                Face(R0, R1, Apex, S % 2 ? AccentCol : CupCol);
            }
        }

        // Aerodynamic Wind Vane Boom & Swept Delta Tail Fin
        const Horiz = Math.hypot(ProbeAll.Velocity[0], ProbeAll.Velocity[2]);
        const Dx = Horiz > 0.05 ? ProbeAll.Velocity[0] / Horiz : 1;
        const Dz = Horiz > 0.05 ? ProbeAll.Velocity[2] / Horiz : 0;
        const Rx = -Dz, Rz = Dx;
        const VaneY = Py - 0.025;
        const Nose = [Px + Dx * 0.16, VaneY, Pz + Dz * 0.16];
        const TailEnd = [Px - Dx * 0.21, VaneY, Pz - Dz * 0.21];
        Line(TailEnd, Nose, [0.76, 0.82, 0.88, 0.96]);
        // Forward counterweight pointer cone
        const NBase = [Px + Dx * 0.10, VaneY, Pz + Dz * 0.10];
        const N0 = [NBase[0] + Rx * 0.018, VaneY, NBase[2] + Rz * 0.018];
        const N1 = [NBase[0] - Rx * 0.018, VaneY, NBase[2] - Rz * 0.018];
        const N2 = [NBase[0], VaneY + 0.018, NBase[2]];
        const N3 = [NBase[0], VaneY - 0.018, NBase[2]];
        Face(N0, N2, Nose, [0.95, 0.78, 0.36, 0.98]);
        Face(N2, N1, Nose, [0.95, 0.78, 0.36, 0.98]);
        Face(N1, N3, Nose, [0.95, 0.78, 0.36, 0.98]);
        Face(N3, N0, Nose, [0.95, 0.78, 0.36, 0.98]);
        // Swept tail fin
        const F0 = [Px - Dx * 0.08, VaneY, Pz - Dz * 0.08];
        const F1 = [Px - Dx * 0.20, VaneY, Pz - Dz * 0.20];
        const F2 = [Px - Dx * 0.23, VaneY + 0.085, Pz - Dz * 0.23];
        const F3 = [Px - Dx * 0.13, VaneY + 0.068, Pz - Dz * 0.13];
        Face(F0, F1, F2, AccentCol);
        Face(F0, F2, F3, AccentCol);
    }

    // 5. Physical Rigging Supports (Flagpole, Ship Mast & Spars, Cable Stanchions) + Interactive 3D Projectile Ball
    const DrawCylinderPillar = (Bx, By, Bz, Tx, Ty, Tz, Rad, Col) =>
    {
        const Sides = 10;
        for (let K = 0; K < Sides; K++)
        {
            const A0 = (K / Sides) * Math.PI * 2, A1 = ((K + 1) / Sides) * Math.PI * 2;
            const B0 = [Bx + Math.cos(A0) * Rad, By, Bz + Math.sin(A0) * Rad];
            const B1 = [Bx + Math.cos(A1) * Rad, By, Bz + Math.sin(A1) * Rad];
            const T0 = [Tx + Math.cos(A0) * Rad * 0.78, Ty, Tz + Math.sin(A0) * Rad * 0.78];
            const T1 = [Tx + Math.cos(A1) * Rad * 0.78, Ty, Tz + Math.sin(A1) * Rad * 0.78];
            const Lit = 0.78 + 0.22 * Math.cos(A0 - 0.8);
            const C = [Col[0] * Lit, Col[1] * Lit, Col[2] * Lit, Col[3]];
            Face(B0, B1, T1, C); Face(B0, T1, T0, C);
        }
    };
    for (const E of Scene.Effects)
    {
        if (!E.P.visible) continue;
        const P = E.P;
        const Dyn = Math.max(0, Math.min(9, P.dynMode | 0));
        if (Dyn === 9)
        {
            const O = P.origin;
            const ReefCol = [0.16, 0.12, 0.18, 0.96];
            for (let C = 0; C < 3; C++)
            {
                const Cx = O[0] + (C - 1) * 0.88, Cz = O[2] + (C === 1 ? 0.35 : -0.25);
                const Rad = C === 1 ? 0.56 : 0.42;
                DrawElectrodeSphere([Cx, 0.04, Cz], Rad, ReefCol, [0.35, 0.25, 0.42, 0.35], false);
            }
        }
        if ((P.mudSplashMode || 0) > 0 && P.showObject !== false)
        {
            const O = P.origin;
            const MM = Math.max(1, Math.min(3, P.mudSplashMode | 0));
            const PoolR = MM === 2 ? Math.max(1.8, (P.carTrackRadius || 3.2) * 1.15) : Math.max(1.0, P.radius || 2.8);
            const PuddleCol = MM === 1 ? [0.05, 0.08, 0.12, 0.82] : [0.075, 0.052, 0.032, 0.86];
            const RimCol = MM === 1 ? [0.16, 0.24, 0.30, 0.28] : [0.22, 0.16, 0.10, 0.30];
            const Segs = 32;
            for (let S = 0; S < Segs; S++)
            {
                const A0 = (S / Segs) * Math.PI * 2, A1 = ((S + 1) / Segs) * Math.PI * 2;
                const P0 = [O[0] + Math.cos(A0) * PoolR, 0.011, O[2] + Math.sin(A0) * PoolR * 0.78];
                const P1 = [O[0] + Math.cos(A1) * PoolR, 0.011, O[2] + Math.sin(A1) * PoolR * 0.78];
                Face([O[0], 0.011, O[2]], P0, P1, PuddleCol);
                Line([P0[0], 0.013, P0[2]], [P1[0], 0.013, P1[2]], RimCol);
            }
            if (MM === 2)
            {
                const CP = EvalCarPoseCPU(Scene.Time, O, P.carTrackRadius || 3.2, P.carSpeed || 2.8);
                const Fw = CP.fwd, Rt = CP.right, P0 = CP.pos;
                const CarW = 0.66, CarL = 1.12;
                const BoxPt = (Lx, Ly, Lz) => [
                    P0[0] + Fw[0] * Lx + Rt[0] * Lz,
                    Ly,
                    P0[2] + Fw[2] * Lx + Rt[2] * Lz
                ];
                const DrawBox = (X0, X1, Y0, Y1, Z0, Z1, Col) =>
                {
                    const B00 = BoxPt(X0, Y0, Z0), B10 = BoxPt(X1, Y0, Z0), B11 = BoxPt(X1, Y0, Z1), B01 = BoxPt(X0, Y0, Z1);
                    const T00 = BoxPt(X0, Y1, Z0), T10 = BoxPt(X1, Y1, Z0), T11 = BoxPt(X1, Y1, Z1), T01 = BoxPt(X0, Y1, Z1);
                    Face(T00, T10, T11, Col); Face(T00, T11, T01, Col);
                    Face(B00, B10, T10, Col); Face(B00, T10, T00, Col);
                    Face(B01, B11, T11, Col); Face(B01, T11, T01, Col);
                    Face(B10, B11, T11, Col); Face(B10, T11, T10, Col);
                    Face(B00, B01, T01, Col); Face(B00, T01, T00, Col);
                };
                // Sleek matte slate-blue rally car body + dark cabin + glowing head/tail lights + 4 wheels
                DrawBox(-CarL, CarL, 0.16, 0.48, -CarW, CarW, [0.16, 0.24, 0.34, 0.98]);
                DrawBox(-CarL * 0.52, CarL * 0.32, 0.48, 0.78, -CarW * 0.78, CarW * 0.78, [0.07, 0.10, 0.15, 0.98]);
                for (const W of CP.wheels)
                {
                    DrawElectrodeSphere([W[0], 0.19, W[2]], 0.19, [0.06, 0.06, 0.07, 0.99], [0.46, 0.50, 0.56, 0.55], false);
                }
                for (const Sz of [-0.42, 0.42])
                {
                    const HL = BoxPt(CarL + 0.02, 0.33, Sz);
                    const TL = BoxPt(-CarL - 0.02, 0.35, Sz);
                    DrawElectrodeSphere(HL, 0.08, [1.0, 0.94, 0.72, 0.98], [1.0, 0.98, 0.85, 0.95], false);
                    DrawElectrodeSphere(TL, 0.07, [0.98, 0.22, 0.16, 0.98], [1.0, 0.38, 0.24, 0.92], false);
                    PushArcFlash(HL, 0.18, [1.0, 0.92, 0.65], 0.95);
                }
            }
        }
        if ((P.ferroMode || 0) > 0 && P.showObject !== false)
        {
            const O = P.origin;
            const FM = Math.max(1, Math.min(2, P.ferroMode | 0));
            const DishR = Math.max(0.8, P.radius || 2.05);
            if (FM === 1)
            {
                // Brushed machined-steel dish lip + glossy liquid-chrome ferrofluid pool base
                const Segs = 36;
                const RimOuter = DishR * 1.07;
                for (let S = 0; S < Segs; S++)
                {
                    const A0 = (S / Segs) * Math.PI * 2, A1 = ((S + 1) / Segs) * Math.PI * 2;
                    const C0 = Math.cos(A0), S0 = Math.sin(A0), C1 = Math.cos(A1), S1 = Math.sin(A1);
                    const Sheen = 0.5 + 0.5 * Math.cos(A0 - 0.85);
                    const PoolCol = [0.014 + 0.024 * Sheen, 0.018 + 0.032 * Sheen, 0.028 + 0.048 * Sheen, 0.99];
                    Face([O[0], O[1] + 0.018, O[2]], [O[0] + C0 * DishR, O[1] + 0.014, O[2] + S0 * DishR], [O[0] + C1 * DishR, O[1] + 0.014, O[2] + S1 * DishR], PoolCol);
                    // Metallic raised brushed-steel laboratory petri dish bezel wall
                    const RimCol = [0.24 + 0.22 * Sheen, 0.27 + 0.24 * Sheen, 0.32 + 0.26 * Sheen, 0.98];
                    Face([O[0] + C0 * DishR, O[1] + 0.014, O[2] + S0 * DishR], [O[0] + C0 * RimOuter, O[1] + 0.056, O[2] + S0 * RimOuter], [O[0] + C1 * RimOuter, O[1] + 0.056, O[2] + S1 * RimOuter], RimCol);
                    Face([O[0] + C0 * DishR, O[1] + 0.014, O[2] + S0 * DishR], [O[0] + C1 * RimOuter, O[1] + 0.056, O[2] + S1 * RimOuter], [O[0] + C1 * DishR, O[1] + 0.014, O[2] + S1 * DishR], RimCol);
                }
                RingXZ(O[0], O[1] + 0.058, O[2], RimOuter, 36, [0.76, 0.84, 0.94, 0.72]);
            }
            else
            {
                // Levitated deep obsidian ferrofluid core sphere (clean glossy silhouette, zero wireframe lines!)
                DrawElectrodeSphere(O, DishR * 0.62, [0.015, 0.020, 0.030, 0.99], [0.0, 0.0, 0.0, 0.0], false);
            }
            const Mag = EvalFerroMagnetCPU(Scene.Time, O, DishR, P.ferroMagnetSpeed ?? 1.35, FM, P);
            DrawElectrodeSphere(Mag, 0.17, [0.72, 0.78, 0.86, 0.98], P.ferroMagnetFree ? [0.95, 0.36, 0.32, 0.85] : [0.55, 0.72, 0.94, 0.55], Selected === E.Token);
        }
        if ((P.crackMode || 0) > 0 && P.showObject !== false)
        {
            const O = P.origin;
            const CM = Math.max(1, Math.min(2, P.crackMode | 0));
            const Ex = Math.max(1.2, P.boxHalf?.[0] || 2.35);
            const Ey = Math.max(0.08, P.boxHalf?.[1] || 0.14);
            const Ez = Math.max(1.2, P.boxHalf?.[2] || 2.35);
            const TopY = O[1] + Ey;
            const BotY = Math.max(0.004, O[1]);
            const HasHit = E.CrackHit && (Scene.Time - E.CrackHit.t) >= 0 && (Scene.Time - E.CrackHit.t) < 6.0;
            const CycleLen = 4.8;
            const TSince = HasHit ? Math.max(0, Scene.Time - E.CrackHit.t) : (Scene.Time % CycleLen);
            const HitX = HasHit ? E.CrackHit.x : O[0];
            const HitZ = HasHit ? E.CrackHit.z : O[2];
            const CSpd = Math.max(0.25, P.crackSpeed ?? 2.8);
            const Freq = Math.max(0.3, P.curlFreq ?? 1.15);
            const MaxR = Math.hypot(Ex, Ez) * 0.94;
            const WaveR = Math.min(MaxR, TSince * CSpd);

            // 1) Continuous Solid 3D Glacial Ice Sheet (Mode 1) or Dark Volcanic Basalt Slab (Mode 2)
            const SurfCol = CM === 1 ? [0.46, 0.78, 0.92, 0.88] : [0.16, 0.14, 0.13, 0.98];
            const SubCol = CM === 1 ? [0.10, 0.30, 0.48, 0.96] : [0.09, 0.08, 0.075, 0.99];
            const WallCol = CM === 1 ? [0.28, 0.60, 0.80, 0.94] : [0.12, 0.10, 0.095, 0.99];
            const X0 = O[0] - Ex, X1 = O[0] + Ex, Z0 = O[2] - Ez, Z1 = O[2] + Ez;
            // Deep under-ice / sub-crust backing + continuous top slab surface
            Face([X0, BotY, Z0], [X1, BotY, Z0], [X1, BotY, Z1], SubCol);
            Face([X0, BotY, Z0], [X1, BotY, Z1], [X0, BotY, Z1], SubCol);
            Face([X0, TopY, Z0], [X1, TopY, Z0], [X1, TopY, Z1], SurfCol);
            Face([X0, TopY, Z0], [X1, TopY, Z1], [X0, TopY, Z1], SurfCol);
            // 4 beveled 3D thickness side walls of the ice / basalt sheet
            Face([X0, BotY, Z1], [X1, BotY, Z1], [X1, TopY, Z1], WallCol);
            Face([X0, BotY, Z1], [X1, TopY, Z1], [X0, TopY, Z1], WallCol);
            Face([X1, BotY, Z0], [X0, BotY, Z0], [X0, TopY, Z0], WallCol);
            Face([X1, BotY, Z0], [X0, TopY, Z0], [X1, TopY, Z0], WallCol);
            Face([X1, BotY, Z1], [X1, BotY, Z0], [X1, TopY, Z0], WallCol);
            Face([X1, BotY, Z1], [X1, TopY, Z0], [X1, TopY, Z1], WallCol);
            Face([X0, BotY, Z0], [X0, BotY, Z1], [X0, TopY, Z1], WallCol);
            Face([X0, BotY, Z0], [X0, TopY, Z1], [X0, TopY, Z0], WallCol);
            // Crisp frozen rim highlight around sheet edge
            const RimEdge = CM === 1 ? [0.84, 0.97, 1.0, 0.72] : [0.34, 0.28, 0.24, 0.55];
            Line([X0, TopY + 0.004, Z0], [X1, TopY + 0.004, Z0], RimEdge);
            Line([X1, TopY + 0.004, Z0], [X1, TopY + 0.004, Z1], RimEdge);
            Line([X1, TopY + 0.004, Z1], [X0, TopY + 0.004, Z1], RimEdge);
            Line([X0, TopY + 0.004, Z1], [X0, TopY + 0.004, Z0], RimEdge);

            // 2) Deterministic Real-Time Propagating 3D Branching Fracture Network (identical math to WGSL & CPU shards!)
            const CrackHash = (S, K) => {
                const V = Math.sin(S * 12.9898 + K * 78.233) * 43758.5453;
                return V - Math.floor(V);
            };
            const ClampToBox = (Px, Pz) => [Math.max(X0 + 0.02, Math.min(X1 - 0.02, Px)), Math.max(Z0 + 0.02, Math.min(Z1 - 0.02, Pz))];
            const EvalBranchPt = (Arm, IsFork, Dist) => {
                const BaseAng = (Arm / 8) * Math.PI * 2 + (CrackHash(Arm * 19 + 3, 1) - 0.5) * 0.42;
                const U = Math.max(0, Math.min(1, Dist / Math.max(0.35, MaxR)));
                const Seg = Math.floor(U * 5);
                const Zig = (CrackHash(Arm * 31 + Seg * 7, 2) - 0.5) * 0.34 * Math.sin(U * Math.PI) + Math.sin(U * 11.5 * Freq + Arm * 2.1) * 0.08;
                if (!IsFork)
                {
                    const Ang = BaseAng + Zig;
                    return [HitX + Math.cos(Ang) * Dist, HitZ + Math.sin(Ang) * Dist];
                }
                const ForkStart = MaxR * (0.24 + 0.38 * CrackHash(Arm * 29 + 5, 3));
                const FSign = (Arm % 2 === 0) ? 1 : -1;
                const ForkAng = BaseAng + FSign * (0.52 + 0.38 * CrackHash(Arm * 41 + 7, 4));
                const TrunkR = Math.min(Dist, ForkStart);
                const TrunkZig = (CrackHash(Arm * 31 + Math.floor((TrunkR / Math.max(0.35, MaxR)) * 5) * 7, 2) - 0.5) * 0.30;
                const Jx = HitX + Math.cos(BaseAng + TrunkZig) * TrunkR;
                const Jz = HitZ + Math.sin(BaseAng + TrunkZig) * TrunkR;
                const BDist = Math.max(0, Dist - ForkStart);
                return [Jx + Math.cos(ForkAng) * BDist, Jz + Math.sin(ForkAng) * BDist];
            };
            const DrawCrackSegment = (P0, P1, W0, W1, DepthFrac, IsPrimary) => {
                const Dx = P1[0] - P0[0], Dz = P1[1] - P0[1];
                const Len = Math.hypot(Dx, Dz);
                if (Len < 1e-4) return;
                const Nx = -Dz / Len, Nz = Dx / Len;
                const YSurf = TopY + 0.008;
                const YDeep = TopY + 0.004;
                // Wide dark-sapphire internal ice cleavage plane (Mode 1) or incandescent glowing lava fissure (Mode 2)
                const CoreCol = CM === 1
                    ? [0.03, 0.14, 0.28, 0.98]
                    : [1.0, 0.44 + 0.28 * DepthFrac, 0.08 + 0.18 * DepthFrac, 0.99];
                const LipCol = CM === 1
                    ? [0.88, 0.98, 1.0, 0.95]
                    : [0.98, 0.62, 0.18, 0.92];
                const ShelfCol = CM === 1
                    ? [0.68, 0.92, 1.0, 0.52]
                    : [0.55, 0.16, 0.04, 0.72];
                // Outer internal subsurface cleavage bevel (gives real 3D cracked ice thickness refraction!)
                const Sw0 = W0 * 2.4, Sw1 = W1 * 2.4;
                Face([P0[0] - Nx * Sw0, YDeep, P0[1] - Nz * Sw0], [P0[0] + Nx * Sw0, YDeep, P0[1] + Nz * Sw0], [P1[0] + Nx * Sw1, YDeep, P1[1] + Nz * Sw1], ShelfCol);
                Face([P0[0] - Nx * Sw0, YDeep, P0[1] - Nz * Sw0], [P1[0] + Nx * Sw1, YDeep, P1[1] + Nz * Sw1], [P1[0] - Nx * Sw1, YDeep, P1[1] - Nz * Sw1], ShelfCol);
                // Core fissure ribbon
                Face([P0[0] - Nx * W0, YSurf, P0[1] - Nz * W0], [P0[0] + Nx * W0, YSurf, P0[1] + Nz * W0], [P1[0] + Nx * W1, YSurf, P1[1] + Nz * W1], CoreCol);
                Face([P0[0] - Nx * W0, YSurf, P0[1] - Nz * W0], [P1[0] + Nx * W1, YSurf, P1[1] + Nz * W1], [P1[0] - Nx * W1, YSurf, P1[1] - Nz * W1], CoreCol);
                // Crisp fractured crystal / scorched edge lines on both sides of the crack
                Line([P0[0] - Nx * W0, YSurf + 0.005, P0[1] - Nz * W0], [P1[0] - Nx * W1, YSurf + 0.005, P1[1] - Nz * W1], LipCol);
                Line([P0[0] + Nx * W0, YSurf + 0.005, P0[1] + Nz * W0], [P1[0] + Nx * W1, YSurf + 0.005, P1[1] + Nz * W1], LipCol);
                if (IsPrimary && CM === 1)
                {
                    // Sub-surface oblique ice cleavage gleam offset slightly beneath the top crack line
                    Line([P0[0] + Nx * (W0 * 1.9), YSurf + 0.002, P0[1] + Nz * (W0 * 1.9)], [P1[0] + Nx * (W1 * 1.9), YSurf + 0.002, P1[1] + Nz * (W1 * 1.9)], [0.95, 0.99, 1.0, 0.65]);
                }
            };

            if (WaveR > 0.04)
            {
                const Steps = 10;
                const BaseW = (CM === 1 ? 0.048 : 0.072) * (0.65 + 0.65 * Math.min(1, P.crackDepth ?? 0.55));
                for (let Arm = 0; Arm < 8; Arm++)
                {
                    let Prev = ClampToBox(HitX, HitZ);
                    for (let S = 1; S <= Steps; S++)
                    {
                        const D1 = (S / Steps) * WaveR;
                        const RawPt = EvalBranchPt(Arm, false, D1);
                        const Cur = ClampToBox(RawPt[0], RawPt[1]);
                        const F0 = 1 - ((S - 1) / Steps) * 0.86;
                        const F1 = 1 - (S / Steps) * 0.86;
                        DrawCrackSegment(Prev, Cur, BaseW * F0, BaseW * F1, F0, true);
                        Prev = Cur;
                        if (Math.abs(RawPt[0] - O[0]) > Ex || Math.abs(RawPt[1] - O[2]) > Ez) break;
                    }
                    // Advancing crack tip flash!
                    if (WaveR < MaxR * 0.96 && WaveR > 0.12)
                    {
                        PushArcFlash([Prev[0], TopY + 0.04, Prev[1]], CM === 1 ? 0.14 : 0.22, CM === 1 ? [0.85, 0.98, 1.0] : [1.0, 0.62, 0.18], 0.85);
                    }
                    // Secondary crystalline angled fork branch
                    const ForkStart = MaxR * (0.24 + 0.38 * CrackHash(Arm * 29 + 5, 3));
                    if (WaveR > ForkStart + 0.05)
                    {
                        const FSteps = 5;
                        const FMax = Math.min(MaxR - ForkStart, WaveR - ForkStart);
                        let FPrev = ClampToBox(...EvalBranchPt(Arm, true, ForkStart));
                        for (let K = 1; K <= FSteps; K++)
                        {
                            const FD = ForkStart + (K / FSteps) * FMax;
                            const RawF = EvalBranchPt(Arm, true, FD);
                            const FCur = ClampToBox(RawF[0], RawF[1]);
                            const FF0 = (1 - (K - 1) / FSteps) * 0.62;
                            const FF1 = (1 - K / FSteps) * 0.62;
                            DrawCrackSegment(FPrev, FCur, BaseW * FF0, BaseW * FF1, FF0, false);
                            FPrev = FCur;
                            if (Math.abs(RawF[0] - O[0]) > Ex || Math.abs(RawF[1] - O[2]) > Ez) break;
                        }
                    }
                    // Tertiary fine spiderweb stress hairline linking adjacent arms near epicenter
                    if (WaveR > 0.42)
                    {
                        const RingR = Math.min(WaveR * 0.52, MaxR * (0.28 + 0.24 * CrackHash(Arm * 13 + 9, 5)));
                        const A0Pt = ClampToBox(...EvalBranchPt(Arm, false, RingR));
                        const A1Pt = ClampToBox(...EvalBranchPt((Arm + 1) % 8, false, RingR * (0.86 + 0.28 * CrackHash(Arm * 17, 6))));
                        DrawCrackSegment(A0Pt, A1Pt, BaseW * 0.28, BaseW * 0.24, 0.35, false);
                    }
                }
                // Epicenter impact shatter core flash
                PushArcFlash([HitX, TopY + 0.06, HitZ], CM === 1 ? 0.32 : 0.48, CM === 1 ? [0.78, 0.96, 1.0] : [1.0, 0.48, 0.12], Math.max(0.25, 0.95 - TSince * 0.22));
            }
        }
        if ((P.flareMode || 0) > 0 && P.showObject !== false)
        {
            // Military Aircraft Countermeasure Twin-Pod Dispenser Silhouette (C-130 / Jet Belly & Swept Wings)
            const O = P.origin;
            const FusCol = [0.22, 0.26, 0.31, 0.96];
            const PodCol = [0.36, 0.40, 0.46, 0.98];
            const TrimCol = [0.72, 0.78, 0.86, 0.88];
            // Fuselage centerline pod + swept wings
            DrawCylinderPillar(O[0] - 0.95, O[1] + 0.06, O[2], O[0] + 1.05, O[1] + 0.06, O[2], 0.14, FusCol);
            DrawCylinderPillar(O[0] - 0.15, O[1] + 0.05, O[2] - 1.45, O[0] - 0.15, O[1] + 0.05, O[2] + 1.45, 0.065, FusCol);
            // Left & right IR flare dispenser pods
            DrawCylinderPillar(O[0] - 0.32, O[1] - 0.05, O[2] - 0.52, O[0] + 0.12, O[1] - 0.05, O[2] - 0.52, 0.075, PodCol);
            DrawCylinderPillar(O[0] - 0.32, O[1] - 0.05, O[2] + 0.52, O[0] + 0.12, O[1] - 0.05, O[2] + 0.52, 0.075, PodCol);
            Line([O[0] + 1.05, O[1] + 0.06, O[2]], [O[0] - 0.35, O[1] + 0.05, O[2] - 1.45], TrimCol);
            Line([O[0] + 1.05, O[1] + 0.06, O[2]], [O[0] - 0.35, O[1] + 0.05, O[2] + 1.45], TrimCol);
            // Rhythmic ejector flash on alternating pods
            const SalvoP = Math.max(2.2, P.burstEvery || 2.2);
            const FlashGate = (Scene.Time % (SalvoP + 2.8)) < SalvoP;
            if (FlashGate)
            {
                const Side = (Math.floor(Scene.Time * 6.5) % 2 === 0) ? 1 : -1;
                PushArcFlash([O[0] - 0.12, O[1] - 0.06, O[2] + Side * 0.54], 0.24, [1.0, 0.88, 0.55], 0.72);
            }
        }
        if ((P.fireworkMode || 0) > 0 && P.showObject !== false)
        {
            // Professional 5-Tube Pyrotechnic Mortar Launch Rack on the ground
            const O = P.origin;
            const BaseY = Math.max(0.02, O[1]);
            const WoodCol = [0.34, 0.23, 0.14, 0.96];
            const TubeCol = [0.20, 0.24, 0.30, 0.98];
            const RimCol = [0.76, 0.80, 0.86, 0.85];
            DrawCylinderPillar(O[0] - 1.02, BaseY + 0.05, O[2] - 0.14, O[0] + 1.02, BaseY + 0.05, O[2] - 0.14, 0.045, WoodCol);
            DrawCylinderPillar(O[0] - 1.02, BaseY + 0.05, O[2] + 0.14, O[0] + 1.02, BaseY + 0.05, O[2] + 0.14, 0.045, WoodCol);
            DrawCylinderPillar(O[0] - 1.02, BaseY + 0.26, O[2] - 0.12, O[0] + 1.02, BaseY + 0.26, O[2] - 0.12, 0.030, WoodCol);
            DrawCylinderPillar(O[0] - 1.02, BaseY + 0.26, O[2] + 0.12, O[0] + 1.02, BaseY + 0.26, O[2] + 0.12, 0.030, WoodCol);
            const Cycle = Math.max(2.2, P.burstEvery || 3.1);
            const ShellId = Math.floor(Scene.Time / Cycle);
            const LocT = Scene.Time - ShellId * Cycle;
            const ActiveTube = ShellId % 5;
            for (let T = 0; T < 5; T++)
            {
                const Tx = O[0] + (T - 2) * 0.42;
                const Fan = (T - 2) * 0.05;
                DrawCylinderPillar(Tx, BaseY + 0.02, O[2], Tx + Fan, BaseY + 0.44, O[2], 0.068, TubeCol);
                RingXZ(Tx + Fan, BaseY + 0.44, O[2], 0.072, 14, RimCol);
                if (T === ActiveTube && LocT < 0.16)
                {
                    PushArcFlash([Tx + Fan, BaseY + 0.48, O[2]], 0.34 * (1 - LocT / 0.16), [1.0, 0.88, 0.46], 0.92);
                }
            }
        }
        if (P.shape === 19 && P.showObject !== false)
        {
            // High-pressure misting waterfall/aerosol spray nozzle manifold bar
            const O = P.origin;
            const R = Math.max(0.4, P.radius || 0.95);
            DrawCylinderPillar(O[0] + 0.06, O[1], O[2] - R, O[0] + 0.06, O[1], O[2] + R, 0.042, [0.46, 0.56, 0.64, 0.95]);
            DrawCylinderPillar(O[0] + 0.08, 0.0, O[2] - R * 0.82, O[0] + 0.08, O[1], O[2] - R * 0.82, 0.028, [0.30, 0.38, 0.44, 0.88]);
            DrawCylinderPillar(O[0] + 0.08, 0.0, O[2] + R * 0.82, O[0] + 0.08, O[1], O[2] + R * 0.82, 0.028, [0.30, 0.38, 0.44, 0.88]);
            for (let N = -2; N <= 2; N++)
            {
                const Nz = O[2] + (N / 2) * R * 0.78;
                RingXZ(O[0] - 0.02, O[1], Nz, 0.042, 10, [0.76, 0.94, 1.0, 0.82]);
            }
        }
        if ((P.beadsMode || 0) > 0 && P.showObject !== false)
        {
            const O = P.origin;
            const BM = Math.max(1, Math.min(3, P.beadsMode | 0));
            const DropH = Math.max(0.85, P.dynHeight || 3.0);
            const YTop = O[1] + DropH;
            if (BM === 2)
            {
                const CrownR = Math.max(0.32, P.radius || 0.56);
                RingXZ(O[0], YTop, O[2], CrownR, 28, [0.85, 0.68, 0.34, 0.92]);
                RingXZ(O[0], YTop + 0.16, O[2], CrownR * 0.22, 16, [0.92, 0.78, 0.44, 0.85]);
                Line([O[0], YTop + 0.32, O[2]], [O[0], YTop, O[2]], [0.88, 0.74, 0.44, 0.9]);
            }
            else
            {
                const Ex = Math.max(0.45, P.boxHalf?.[0] || 2.0);
                DrawCylinderPillar(O[0] - Ex * 1.08, YTop, O[2], O[0] + Ex * 1.08, YTop, O[2], 0.048, [0.36, 0.24, 0.16, 0.95]);
                DrawCylinderPillar(O[0] - Ex * 1.06, 0.0, O[2], O[0] - Ex * 1.06, YTop, O[2], 0.036, [0.28, 0.19, 0.13, 0.82]);
                DrawCylinderPillar(O[0] + Ex * 1.06, 0.0, O[2], O[0] + Ex * 1.06, YTop, O[2], 0.036, [0.28, 0.19, 0.13, 0.82]);
            }
        }
        if (Dyn === 3)
        {
            const Ex = Math.max(0.5, P.boxHalf?.[0] || 1.8);
            const Ey = Math.max(0.5, P.boxHalf?.[1] || 1.2);
            const DynH = Math.max(0.5, P.dynHeight ?? 3.6);
            const YTop = P.origin[1] + DynH;
            if ((P.dynSub || 0) > 0.5)
            {
                // Square-rigged Ship Mast + Yardarm + Boom matching WGSL evalDynStrand
                const SH = Math.max(0.8, Ey * 1.85);
                const YBot = Math.max(0.45, YTop - SH);
                const Mx = P.origin[0], Mz = P.origin[2] - 0.14;
                const TopY = YTop + 0.25;
                DrawCylinderPillar(Mx, 0.0, Mz, Mx, TopY, Mz, 0.068, [0.46, 0.32, 0.20, 0.96]);
                RingXZ(Mx, 0.02, Mz, 0.22, 20, [0.56, 0.42, 0.28, 0.65]);
                Line([P.origin[0] - Ex * 0.96, YTop, P.origin[2]], [P.origin[0] + Ex * 0.96, YTop, P.origin[2]], [0.56, 0.40, 0.26, 0.95]);
                Line([P.origin[0] - Ex * 1.12, YBot, P.origin[2]], [P.origin[0] + Ex * 1.12, YBot, P.origin[2]], [0.56, 0.40, 0.26, 0.88]);
                Line([Mx, TopY - 0.05, Mz], [P.origin[0] - Ex * 0.90, YTop, P.origin[2]], [0.70, 0.64, 0.52, 0.72]);
                Line([Mx, TopY - 0.05, Mz], [P.origin[0] + Ex * 0.90, YTop, P.origin[2]], [0.70, 0.64, 0.52, 0.72]);
            }
            else
            {
                // Flagpole at x = origin.x - ext.x matching WGSL evalDynStrand
                const Mx = P.origin[0] - Ex, Mz = P.origin[2];
                const TopY = YTop + 0.16;
                DrawCylinderPillar(Mx, 0.0, Mz, Mx, TopY, Mz, 0.048, [0.58, 0.62, 0.68, 0.96]);
                DrawElectrodeSphere([Mx, TopY + 0.05, Mz], 0.075, [0.92, 0.74, 0.28, 0.98], [0.98, 0.86, 0.45, 0.9], false);
                RingXZ(Mx, 0.02, Mz, 0.16, 20, [0.65, 0.70, 0.76, 0.65]);
            }
        }
        else if (Dyn === 1)
        {
            const Ex = Math.max(0.5, P.boxHalf?.[0] || 2.4);
            const Ez = Math.max(0.5, P.boxHalf?.[2] || 1.4);
            const DynH = Math.max(0.8, P.dynHeight ?? 3.1);
            const Py = P.origin[1] + DynH * 1.02;
            for (const Sx of [-1, 1])
            {
                for (const Sz of [-1, 1])
                {
                    const Px = P.origin[0] + Sx * Ex * 1.04;
                    const Pz = P.origin[2] + Sz * Ez;
                    DrawCylinderPillar(Px, 0.0, Pz, Px, Py, Pz, 0.05, [0.34, 0.37, 0.42, 0.94]);
                }
                Line([P.origin[0] + Sx * Ex * 1.04, Py * 0.96, P.origin[2] - Ez], [P.origin[0] + Sx * Ex * 1.04, Py * 0.96, P.origin[2] + Ez], [0.46, 0.52, 0.58, 0.86]);
            }
        }
        if ((P.gridMode || 0) > 0 && P.showObject !== false)
        {
            const Surf = Math.max(0, Math.min(16, Math.round(P.gridSurface ?? 0)));
            const O = P.origin;
            const Ex = Math.max(0.35, P.boxHalf?.[0] || 1.7), Ey = Math.max(0.35, P.boxHalf?.[1] || 1.7), Ez = Math.max(0.35, P.boxHalf?.[2] || 1.7);
            const Sc = Math.max(0.35, P.radius || Ex);
            if (Surf >= 6)
            {
                const Style = Math.round(P.objStyle ?? 0);
                if (Style !== 3)
                {
                    const MeshObj = ResolveObjectMesh(P);
                    if (MeshObj?.tris?.length)
                    {
                        const Rot = P.objRot || [0, 0, 0];
                        const InnerSc = Sc * 0.972;
                        const Xform = V => {
                            const R = RotateEulerXYZ(V, Rot);
                            return [O[0] + R[0] * InnerSc, O[1] + R[1] * InnerSc, O[2] + R[2] * InnerSc];
                        };
                        const MaxFaces = Style === 2 ? 420 : 1800;
                        const Step = Math.max(1, Math.ceil(MeshObj.tris.length / MaxFaces));
                        const BaseCol = Style === 1 ? [0.68, 0.72, 0.78, 0.96] : [0.04, 0.046, 0.06, 0.98];
                        const WireCol = Selected === E.Token ? [0.46, 0.86, 0.62, 0.42] : [0.45, 0.56, 0.68, 0.28];
                        for (let Ti = 0; Ti < MeshObj.tris.length; Ti += Step)
                        {
                            const T = MeshObj.tris[Ti];
                            const A = Xform(T.a), B = Xform(T.b), C3 = Xform(T.c);
                            if (Style === 2)
                            {
                                Line(A, B, WireCol); Line(B, C3, WireCol); Line(C3, A, WireCol);
                            }
                            else
                            {
                                Face(A, B, C3, BaseCol);
                            }
                        }
                    }
                }
            }
            else if (Surf === 2)
            {
                DrawElectrodeSphere(O, Sc * 0.985, [0.04, 0.045, 0.055, 0.99], [0.22, 0.24, 0.28, 0.35], false);
            }
            else if (Surf === 3)
            {
                // Sculpted obsidian forearm + palm + 5 curved fingers matching shaders.js evalHandTube (0.975x inner skin) + glossy chrome sphere
                const HandSegs = [
                    { p0: [0, 1.15, -0.14], p1: [0, 0.72, -0.06], p2: [0, 0.28, -0.01], rx0: 0.273, rx1: 0.234, rz0: 0.205, rz1: 0.136, palm: false, cap: false },
                    { p0: [0, 0.30, -0.01], p1: [-0.01, 0, 0.03], p2: [-0.01, -0.34, 0.05], rx0: 0.263, rx1: 0.332, rz0: 0.136, rz1: 0.112, palm: true, cap: false },
                    { p0: [-0.22, 0.04, 0.04], p1: [-0.44, -0.36, 0.14], p2: [-0.33, -0.82, 0.25], rx0: 0.112, rx1: 0.063, rz0: 0.102, rz1: 0.058, palm: false, cap: true },
                    { p0: [-0.21, -0.30, 0.04], p1: [-0.26, -0.66, 0.17], p2: [-0.18, -0.94, 0.26], rx0: 0.078, rx1: 0.052, rz0: 0.073, rz1: 0.049, palm: false, cap: true },
                    { p0: [-0.05, -0.33, 0.04], p1: [-0.06, -0.72, 0.16], p2: [-0.02, -0.95, 0.23], rx0: 0.080, rx1: 0.054, rz0: 0.075, rz1: 0.051, palm: false, cap: true },
                    { p0: [0.11, -0.32, 0.03], p1: [0.12, -0.68, 0.13], p2: [0.12, -0.87, 0.17], rx0: 0.074, rx1: 0.050, rz0: 0.069, rz1: 0.047, palm: false, cap: true },
                    { p0: [0.25, -0.28, 0.01], p1: [0.28, -0.56, 0.08], p2: [0.25, -0.74, 0.12], rx0: 0.064, rx1: 0.044, rz0: 0.060, rz1: 0.041, palm: false, cap: true }
                ];
                const SkinCol = [0.042, 0.045, 0.054, 0.99];
                for (const Hs of HandSegs)
                {
                    const Rings = 8, Sides = 14;
                    const RingPts = [];
                    for (let R = 0; R <= Rings; R++)
                    {
                        const T = R / Rings, IT = 1 - T;
                        const C = [0, 1, 2].map(K => Hs.p0[K] * IT * IT + Hs.p1[K] * 2 * IT * T + Hs.p2[K] * T * T);
                        const Dc = [0, 1, 2].map(K => (Hs.p1[K] - Hs.p0[K]) * 2 * IT + (Hs.p2[K] - Hs.p1[K]) * 2 * T);
                        const Tang = Normalize3([Dc[0], Dc[1] - 0.001, Dc[2]]);
                        const UAx = Normalize3(Cross3(Tang, [0, 0, 1]));
                        const WAx = Normalize3(Cross3(UAx, Tang));
                        let Rx = Hs.palm ? (0.254 + (0.342 - 0.254) * Math.sin(Math.min(Math.PI, T * 2.2))) : (Hs.rx0 + (Hs.rx1 - Hs.rx0) * T);
                        let Rz = Hs.rz0 + (Hs.rz1 - Hs.rz0) * T;
                        let CapLift = 0;
                        if (Hs.cap && T > 0.88)
                        {
                            const AngC = ((T - 0.88) / 0.12) * 1.38;
                            Rx *= Math.cos(AngC); Rz *= Math.cos(AngC); CapLift = Math.sin(AngC) * Hs.rx1;
                        }
                        const Row = [];
                        for (let S = 0; S < Sides; S++)
                        {
                            const Phi = (S / Sides) * Math.PI * 2;
                            const Cp = Math.cos(Phi), Sp = Math.sin(Phi);
                            Row.push([
                                O[0] + (C[0] + Tang[0] * CapLift + UAx[0] * (Rx * Cp) + WAx[0] * (Rz * Sp)) * Sc,
                                O[1] + (C[1] + Tang[1] * CapLift + UAx[1] * (Rx * Cp) + WAx[1] * (Rz * Sp)) * Sc,
                                O[2] + (C[2] + Tang[2] * CapLift + UAx[2] * (Rx * Cp) + WAx[2] * (Rz * Sp)) * Sc
                            ]);
                        }
                        RingPts.push(Row);
                    }
                    for (let R = 0; R < Rings; R++)
                    {
                        for (let S = 0; S < Sides; S++)
                        {
                            const Sn = (S + 1) % Sides;
                            Face(RingPts[R][S], RingPts[R][Sn], RingPts[R + 1][Sn], SkinCol);
                            Face(RingPts[R][S], RingPts[R + 1][Sn], RingPts[R + 1][S], SkinCol);
                        }
                    }
                }
                // Glossy chrome sphere cradled by the downward-cupped obsidian fingers
                DrawElectrodeSphere([O[0] - 0.04 * Sc, O[1] - 0.64 * Sc, O[2] - 0.02 * Sc], 0.31 * Sc, [0.36, 0.41, 0.48, 0.99], [0.88, 0.94, 1.0, 0.72], true);
            }
            else if (Surf === 4)
            {
                const Rmaj = Sc, rmin = Rmaj * 0.365, SegU = 28, SegV = 14;
                const TCol = [0.045, 0.05, 0.06, 0.98];
                for (let Iu = 0; Iu < SegU; Iu++)
                {
                    const P0 = (Iu / SegU) * Math.PI * 2, P1 = ((Iu + 1) / SegU) * Math.PI * 2;
                    for (let Iv = 0; Iv < SegV; Iv++)
                    {
                        const T0 = (Iv / SegV) * Math.PI * 2, T1 = ((Iv + 1) / SegV) * Math.PI * 2;
                        const Pt = (Ph, Th) => {
                            const Rad = Rmaj + rmin * Math.cos(Th);
                            return [O[0] + Math.cos(Ph) * Rad, O[1] + Math.sin(Th) * rmin, O[2] + Math.sin(Ph) * Rad];
                        };
                        const A = Pt(P0, T0), B = Pt(P1, T0), C = Pt(P1, T1), D = Pt(P0, T1);
                        Face(A, B, C, TCol); Face(A, C, D, TCol);
                    }
                }
            }
            else if (Surf === 0 || Surf === 1)
            {
                const Slate = [0.038, 0.042, 0.050, 0.88];
                if (Surf === 0)
                {
                    const Y0 = O[1] - 0.012;
                    const A = [O[0] - Ex, Y0, O[2] - Ez], B = [O[0] + Ex, Y0, O[2] - Ez], C = [O[0] + Ex, Y0, O[2] + Ez], D = [O[0] - Ex, Y0, O[2] + Ez];
                    Face(A, B, C, Slate); Face(A, C, D, Slate);
                }
                else
                {
                    const Z0 = O[2] - 0.015;
                    const A = [O[0] - Ex, O[1] - Ey, Z0], B = [O[0] + Ex, O[1] - Ey, Z0], C = [O[0] + Ex, O[1] + Ey, Z0], D = [O[0] - Ex, O[1] + Ey, Z0];
                    Face(A, B, C, Slate); Face(A, C, D, Slate);
                }
            }
        }
    }
    if (Scene.Ball.Active)
    {
        const B = Scene.Ball;
        DrawElectrodeSphere(B.Pos, B.Radius, [0.88, 0.38, 0.12, 0.98], [1.0, 0.84, 0.42, 0.98], true);
        if (B.Pos[1] > 0.02 && B.Pos[1] < 5.5)
        {
            const ShR = Math.max(0.16, B.Radius * (0.85 + B.Pos[1] * 0.08));
            RingXZ(B.Pos[0], 0.02, B.Pos[2], ShR, 24, [0.95, 0.62, 0.26, Math.max(0.18, 0.65 - B.Pos[1] * 0.1)]);
        }
    }

    return { Lines: new Float32Array(Out), Meshes: new Float32Array(Mesh), ArcSegs, ArcFlashes };
}

