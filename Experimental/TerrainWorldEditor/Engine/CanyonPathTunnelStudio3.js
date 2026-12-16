/*==========================================================================================================================================
                                                      CANYONPATHSTUDIO3.JS  ·  ROCK STUDIO 3.0
==========================================================================================================================================*/
// Rock Studio 3.0 — realistic canyons + drivable/walkable paths + tunnels.
//
// Pure, dependency-free, DOM-free engine shared by three runtimes:
//   1. The SDF Terrain Editor (TerrainWorldEditor) — authors canyon landform
//      layers, graded `path`/`trail` spline layers and volumetric `tunnel`
//      spline bores, and exports them (Region.runtime.traversablePaths /
//      .tunnels collected by TerrainLayerStack).
//   2. The playable CanyonStudio3D scene — builds a heightfield from the same
//      preset parameters and drives/walks agents on the same path network.
//   3. The C++ engine / animal-AI at export time — consumes the JSON-friendly
//      traversable-path + tunnel records produced here (samples with graded
//      elevation, grade %, width, surface, travel-by, speeds, portals).
//
// Geomorphology model (per preset): a meandering entrenched centreline, a
// flat canyon floor with an inner gorge + river, concave talus aprons at the
// angle of repose, then cliff-and-bench strata (hard beds = near-vertical
// risers occupying a small fraction of each bed, soft beds = sloping treads),
// fluted walls, side tributaries / amphitheatres, and a rim plateau with
// stratified mesas.  Paths are *graded*: their elevation profile is clamped
// to a maximum grade (vehicle roads 10-12%, animal trails up to ~30%) with a
// forward/backward slope-limiting pass, exactly like the Utah Cliffs routes.

const Clamp = (V, Lo, Hi) => (V < Lo ? Lo : V > Hi ? Hi : V);
const Mix = (A, B, T) => A + (B - A) * T;
const Smoothstep = (E0, E1, X) => { const T = Clamp((X - E0) / Math.max(1e-9, E1 - E0), 0, 1); return T * T * (3 - 2 * T); };
const Hypot2 = (Dx, Dz) => Math.hypot(Dx, Dz);

/*==========================================================================================================================================
                                        DETERMINISTIC VALUE NOISE (seeded, seamless enough for rim detail)
==========================================================================================================================================*/
function Hash2Ix(Ix, Iz, Seed)
{
    let H = (Ix * 374761393 + Iz * 668265263 + (Seed | 0) * 1274126177) | 0;
    H = Math.imul(H ^ (H >>> 13), 1274126177);
    return ((H ^ (H >>> 16)) >>> 0) / 4294967295;
}
function ValueNoise2D(X, Z, Seed)
{
    const Ix = Math.floor(X), Iz = Math.floor(Z);
    const Fx = X - Ix, Fz = Z - Iz;
    const Sx = Fx * Fx * (3 - 2 * Fx), Sz = Fz * Fz * (3 - 2 * Fz);
    const A = Hash2Ix(Ix, Iz, Seed), B = Hash2Ix(Ix + 1, Iz, Seed);
    const C = Hash2Ix(Ix, Iz + 1, Seed), D = Hash2Ix(Ix + 1, Iz + 1, Seed);
    return Mix(Mix(A, B, Sx), Mix(C, D, Sx), Sz); // [0,1]
}
export function FbmNoise2D(X, Z, Octaves = 4, Seed = 4029)
{
    let Amp = 0.5, Sum = 0, Norm = 0, F = 1;
    for (let O = 0; O < Octaves; ++O) { Sum += Amp * ValueNoise2D(X * F, Z * F, Seed + O * 101); Norm += Amp; Amp *= 0.5; F *= 2.03; }
    return Sum / Norm; // [0,1], mean ~0.5
}

/*==========================================================================================================================================
                                        PATH SURFACE TYPES — who/what can traverse, and how fast
==========================================================================================================================================*/
export const PATH_SURFACE_TYPES = {
    vehicle_road: {
        label: 'Vehicle Road · Dirt/Gravel', defaultWidthM: 7.0, maxGrade: 0.12,
        travelBy: ['vehicle', 'animal'], vehicleSpeedKmh: 55, animalWalkKmh: 5.0, animalTrotKmh: 11.0, grip: 0.85,
        color: [0.56, 0.43, 0.28]
    },
    two_track: {
        label: 'Two-Track · 4x4 / Animal', defaultWidthM: 4.2, maxGrade: 0.16,
        travelBy: ['vehicle', 'animal'], vehicleSpeedKmh: 32, animalWalkKmh: 5.0, animalTrotKmh: 10.0, grip: 0.75,
        color: [0.58, 0.47, 0.32]
    },
    animal_trail: {
        label: 'Animal Trail · Single Track', defaultWidthM: 1.9, maxGrade: 0.30,
        travelBy: ['animal', 'foot'], vehicleSpeedKmh: 0, animalWalkKmh: 4.6, animalTrotKmh: 9.5, grip: 0.65,
        color: [0.63, 0.55, 0.38]
    },
    switchback: {
        label: 'Switchback Climb · Animal/Hiker', defaultWidthM: 2.4, maxGrade: 0.24,
        travelBy: ['animal', 'foot'], vehicleSpeedKmh: 0, animalWalkKmh: 4.2, animalTrotKmh: 7.5, grip: 0.65,
        color: [0.60, 0.51, 0.34]
    },
    canyon_wash: {
        label: 'Canyon Wash Track', defaultWidthM: 5.5, maxGrade: 0.14,
        travelBy: ['vehicle', 'animal'], vehicleSpeedKmh: 28, animalWalkKmh: 5.0, animalTrotKmh: 10.0, grip: 0.8,
        color: [0.62, 0.52, 0.36]
    },
    tunnel_road: {
        label: 'Tunnel Road · Paved Bore Floor', defaultWidthM: 6.5, maxGrade: 0.06,
        travelBy: ['vehicle', 'animal'], vehicleSpeedKmh: 40, animalWalkKmh: 5.0, animalTrotKmh: 9.0, grip: 0.9,
        color: [0.30, 0.30, 0.32]
    }
};
export function GetPathSurfaceType(Id) { return PATH_SURFACE_TYPES[Id] || PATH_SURFACE_TYPES.vehicle_road; }

/** Animal gait speed (km/h) on a path sample: trots on the flat/favourable, walks up steep grades. */
export function AnimalSpeedKmhAt(SurfaceTypeId, Grade)
{
    const S = GetPathSurfaceType(SurfaceTypeId);
    const G = Math.abs(Grade || 0);
    const Trot = S.animalTrotKmh * Clamp(1.0 - Math.max(0, G - 0.06) * 2.6, 0.25, 1.0);
    const Walk = S.animalWalkKmh * Clamp(1.0 - Math.max(0, G - 0.12) * 1.8, 0.4, 1.0);
    return Grade > 0.09 ? Walk : Trot;
}

/*==========================================================================================================================================
                                        CLIFF-BENCH STRATA PROFILE (talus apron + hard risers / soft treads)
==========================================================================================================================================*/
/**
 * Normalised canyon wall profile: t=0 at the floor edge, t=1 at the rim lip.
 *  - t in [0, talusFrac]: concave talus apron (angle-of-repose debris cone).
 *  - afterwards: `strataSteps` beds; within each bed the first `benchHardFrac`
 *    of the tread-width is a near-vertical cliff riser, the rest a gentle bench.
 */
export function CanyonBenchProfile(T, StrataSteps = 6, BenchHardFrac = 0.34, TalusFrac = 0.20)
{
    const t = Clamp(T, 0, 1);
    const Talus = Clamp(TalusFrac, 0.02, 0.5);
    const TalusH = 0.16;
    if (t <= Talus)
    {
        const U = t / Talus;
        return TalusH * Math.pow(Smoothstep(0, 1, U), 0.72); // concave-up debris apron
    }
    const U = (t - Talus) / (1 - Talus);
    const Steps = Math.max(1, Math.round(StrataSteps));
    const Hard = Clamp(BenchHardFrac, 0.08, 0.8);
    const Seg = U * Steps;
    const I = Math.min(Steps - 1, Math.floor(Seg));
    const F = Seg - I;
    // Within-bed shaping: most of the rise happens in the first `Hard` fraction
    // (the cliff riser); the remainder is a near-flat bench tread.
    const SteppedF = Smoothstep(0, Hard, F) * (1 - Hard) + F * Hard * 0.35;
    const Bed = (I + SteppedF) / Steps;
    const BedMax = (Steps - 1 + ((1 - Hard) + Hard * 0.35)) / Steps; // Bed value at U=1
    return Clamp(TalusH + (1 - TalusH) * (Bed / Math.max(1e-6, BedMax)), 0, 1);
}
/** Full cross-section height at horizontal distance `DistM` from the centreline. */
export function EvaluateCanyonCrossSection(DistM, Params, FloorY, RimY)
{
    const P = Params || {};
    const FloorHalf = Math.max(1.0, (P.floorWidthM ?? 80) * 0.5);
    const WallHalf = Math.max(FloorHalf + 8.0, P.wallHalfWidthM ?? 380);
    let H = RimY;
    if (DistM <= FloorHalf)
    {
        H = FloorY;
    }
    else if (DistM < WallHalf)
    {
        const T = (DistM - FloorHalf) / (WallHalf - FloorHalf);
        H = Mix(FloorY, RimY, CanyonBenchProfile(T, P.strataSteps ?? 6, P.benchHardFrac ?? 0.34, P.talusFrac ?? 0.20));
    }
    // Inner gorge: a narrower, deeper slot incised into the floor (river channel).
    const GorgeHalf = Math.max(1.5, P.gorgeHalfWidthM ?? 22);
    const GorgeDepth = Math.max(0, P.gorgeDepthM ?? 10);
    if (DistM < GorgeHalf && GorgeDepth > 0)
    {
        H -= GorgeDepth * (1.0 - Smoothstep(GorgeHalf * 0.25, GorgeHalf, DistM));
    }
    return H;
}

/*==========================================================================================================================================
                                        CATMULL-ROM RESAMPLING + MAX-GRADE PROFILE GRADING
==========================================================================================================================================*/
function Catmull1(V0, V1, V2, V3, T)
{
    const T2 = T * T, T3 = T2 * T;
    return 0.5 * ((2 * V1) + (-V0 + V2) * T + (2 * V0 - 5 * V1 + 4 * V2 - V3) * T2 + (-V0 + 3 * V1 - 3 * V2 + V3) * T3);
}
/** Resample [x,z,(y)] control points to ~SpacingM samples. Y may be undefined (filled by caller heightAt). */
export function ResamplePolyline(Points, SpacingM = 4.0)
{
    const Pts = (Points || []).filter(p => p && Number.isFinite(p[0]) && Number.isFinite(p[1]));
    if (Pts.length < 2) return Pts.map(p => ({ x: p[0], z: p[1], y: Number.isFinite(p[2]) ? p[2] : NaN }));
    const Out = [];
    const HasY = Pts.some(p => Number.isFinite(p[2]));
    for (let I = 0; I < Pts.length - 1; ++I)
    {
        const P0 = Pts[Math.max(0, I - 1)], P1 = Pts[I], P2 = Pts[I + 1], P3 = Pts[Math.min(Pts.length - 1, I + 2)];
        const SegLen = Hypot2(P2[0] - P1[0], P2[1] - P1[1]);
        const Steps = Math.max(1, Math.round(SegLen / Math.max(1.0, SpacingM)));
        for (let S = 0; S <= Steps; ++S)
        {
            if (I > 0 && S === 0) continue;
            const T = S / Steps;
            Out.push({
                x: Catmull1(P0[0], P1[0], P2[0], P3[0], T),
                z: Catmull1(P0[1], P1[1], P2[1], P3[1], T),
                y: HasY ? Catmull1(
                    Number.isFinite(P0[2]) ? P0[2] : P1[2], Number.isFinite(P1[2]) ? P1[2] : 0,
                    Number.isFinite(P2[2]) ? P2[2] : P1[2], Number.isFinite(P3[2]) ? P3[2] : P2[2], T) : NaN
            });
        }
    }
    return Out;
}
/**
 * Enforce a maximum grade on an elevation profile by iterative forward/backward
 * slope clamping + light smoothing (endpoints anchored to the authored profile).
 * Mutates copies; returns new samples with `.grade` (rise/run to next sample).
 */
export function GradePathProfile(Samples, MaxGrade = 0.12, Options = {})
{
    const N = Samples.length;
    if (N < 2) return Samples.map(s => ({ ...s, grade: 0 }));
    const MaxG = Math.max(0.005, Number(MaxGrade) || 0.12);
    const Y = Samples.map(s => Number(s.y) || 0);
    const Ds = [0];
    for (let I = 1; I < N; ++I) Ds.push(Math.max(0.35, Hypot2(Samples[I].x - Samples[I - 1].x, Samples[I].z - Samples[I - 1].z)));
    const AnchorStart = Y[0], AnchorEnd = Y[N - 1];
    const Smooth = Options.smoothing ?? 0.22;
    for (let Pass = 0; Pass < (Options.passes ?? 5); ++Pass)
    {
        Y[0] = AnchorStart;
        for (let I = 1; I < N; ++I) { const Lim = MaxG * Ds[I]; Y[I] = Clamp(Y[I], Y[I - 1] - Lim, Y[I - 1] + Lim); }
        Y[N - 1] = AnchorEnd;
        for (let I = N - 2; I >= 0; --I) { const Lim = MaxG * Ds[I + 1]; Y[I] = Clamp(Y[I], Y[I + 1] - Lim, Y[I + 1] + Lim); }
        if (Smooth > 0)
        {
            for (let I = 1; I < N - 1; ++I) Y[I] = Mix(Y[I], (Y[I - 1] + Y[I + 1]) * 0.5, Smooth);
        }
    }
    // Final hard clamp so the exported guarantee (max grade) always holds.
    Y[0] = AnchorStart;
    for (let I = 1; I < N; ++I) { const Lim = MaxG * Ds[I]; Y[I] = Clamp(Y[I], Y[I - 1] - Lim, Y[I - 1] + Lim); }
    return Samples.map((S, I) => ({
        ...S, y: Y[I],
        grade: I < N - 1 ? (Y[I + 1] - Y[I]) / Ds[I + 1] : (I > 0 ? (Y[I] - Y[I - 1]) / Ds[I] : 0)
    }));
}

/*==========================================================================================================================================
                                        TRAVERSABLE PATHS (player vehicle + animal agents)
==========================================================================================================================================*/
/**
 * Build one graded, traversable path record.
 * points: [[x,z]|[x,z,y]...] authored centreline. y from points wins; otherwise
 * heightAt(x,z) supplies the raw ground height which is then grade-clamped.
 */
export function BuildTraversablePath(Def, HeightAt = null)
{
    const SurfaceId = Def.surfaceType || Def.surface || 'vehicle_road';
    const Surf = GetPathSurfaceType(SurfaceId);
    const MaxGrade = Number(Def.maxGrade) > 0 ? Number(Def.maxGrade) : Surf.maxGrade;
    const WidthM = Number(Def.widthM) > 0 ? Number(Def.widthM) : Surf.defaultWidthM;
    let Raw = ResamplePolyline(Def.points || [], Def.sampleSpacingM ?? 4.0);
    if (Raw.length < 2) Raw = (Def.points || []).map(p => ({ x: p[0], z: p[1], y: Number.isFinite(p[2]) ? p[2] : NaN }));
    for (const S of Raw) if (!Number.isFinite(S.y)) S.y = HeightAt ? HeightAt(S.x, S.z) : 0;
    const Graded = GradePathProfile(Raw, MaxGrade);
    let LengthM = 0, MaxAbsGrade = 0, MinY = Infinity, MaxY = -Infinity;
    Graded.forEach((S, I) =>
    {
        if (I > 0) LengthM += Hypot2(S.x - Graded[I - 1].x, S.z - Graded[I - 1].z);
        S.distM = LengthM;
        MaxAbsGrade = Math.max(MaxAbsGrade, Math.abs(S.grade || 0));
        MinY = Math.min(MinY, S.y); MaxY = Math.max(MaxY, S.y);
    });
    const P0 = Graded[0], PN = Graded[Graded.length - 1];
    return {
        id: Def.id || SurfaceId, name: Def.name || Surf.label, surfaceType: SurfaceId,
        surfaceLabel: Surf.label, widthM: WidthM, maxGrade: MaxGrade,
        travelBy: Def.travelBy || Surf.travelBy.slice(),
        vehicleSpeedKmh: Surf.vehicleSpeedKmh, grip: Surf.grip,
        lengthM: LengthM, maxAbsGrade: MaxAbsGrade,
        minY: Number.isFinite(MinY) ? MinY : 0, maxY: Number.isFinite(MaxY) ? MaxY : 0,
        samples: Graded,
        start: P0 ? { x: P0.x, z: P0.z, y: P0.y } : null,
        end: PN ? { x: PN.x, z: PN.z, y: PN.y } : null,
        closed: !!Def.closed
    };
}
/** Point + tangent on a built path at arc distance `DistM` (for agents / ghosts). */
export function PathPointAt(Path, DistM)
{
    const S = Path.samples;
    if (!S.length) return { x: 0, z: 0, y: 0, tx: 0, tz: 1, grade: 0 };
    const D = Clamp(DistM, 0, Path.lengthM);
    let I = 0;
    while (I < S.length - 2 && S[I + 1].distM < D) ++I;
    const A = S[I], B = S[Math.min(S.length - 1, I + 1)];
    const Span = Math.max(1e-6, B.distM - A.distM);
    const T = Clamp((D - A.distM) / Span, 0, 1);
    let Tx = B.x - A.x, Tz = B.z - A.z;
    const Tl = Math.hypot(Tx, Tz) || 1; Tx /= Tl; Tz /= Tl;
    return { x: Mix(A.x, B.x, T), z: Mix(A.z, B.z, T), y: Mix(A.y, B.y, T), tx: Tx, tz: Tz, grade: Mix(A.grade || 0, B.grade || 0, T), distM: D };
}
/** Zig-zag switchback control points between a rim point A and a floor/valley point B. */
export function GenerateSwitchbackPoints(A, B, Options = {})
{
    const Legs = Math.max(2, Math.round(Options.legs ?? 7));
    const SweepM = Options.sweepM ?? 150;
    const Ax = A[0], Az = A[1], Bx = B[0], Bz = B[1];
    let Px = - (Bz - Az), Pz = (Bx - Ax);
    const Pl = Math.hypot(Px, Pz) || 1; Px /= Pl; Pz /= Pl;
    const Pts = [[Ax, Az]];
    if (A.length > 2 && Number.isFinite(A[2])) Pts[0].push(A[2]);
    for (let L = 1; L < Legs; ++L)
    {
        const T = L / Legs;
        const Side = (L % 2 === 0) ? 1 : -1;
        const Off = Side * SweepM * (0.32 + 0.18 * Math.sin(T * Math.PI));
        const X = Mix(Ax, Bx, T) + Px * Off, Z = Mix(Az, Bz, T) + Pz * Off;
        const Pt = [X, Z];
        // Interpolate authored Y if both ends carry one (grading pass will clamp anyway).
        if (Number.isFinite(A[2]) && Number.isFinite(B[2])) Pt.push(Mix(A[2], B[2], T));
        Pts.push(Pt);
    }
    const Last = [Bx, Bz];
    if (Number.isFinite(A[2]) && Number.isFinite(B[2])) Last.push(B[2]);
    Pts.push(Last);
    return Pts;
}

/*==========================================================================================================================================
                                        PATH NETWORK (nearest-path queries + endpoint connectivity)
==========================================================================================================================================*/
export function CreatePathNetwork(Paths)
{
    const Cell = 40;
    const Grid = new Map();
    const Key = (Cx, Cz) => `${Cx},${Cz}`;
    Paths.forEach((Path, Pi) =>
    {
        for (const S of Path.samples)
        {
            const K = Key(Math.floor(S.x / Cell), Math.floor(S.z / Cell));
            if (!Grid.has(K)) Grid.set(K, []);
            Grid.get(K).push({ pi: Pi, s: S });
        }
    });
    function QueryCandidates(X, Z, MaxDistM)
    {
        const Out = [];
        const R = Math.ceil(Math.max(40, MaxDistM) / Cell);
        const Cx = Math.floor(X / Cell), Cz = Math.floor(Z / Cell);
        for (let Gx = Cx - R; Gx <= Cx + R; ++Gx) for (let Gz = Cz - R; Gz <= Cz + R; ++Gz)
        {
            const Bucket = Grid.get(Key(Gx, Gz));
            if (Bucket) Out.push(...Bucket);
        }
        return Out;
    }
    // Connectivity graph for vehicle/animal navigation: every path endpoint is
    // tested against every other path's samples (T-junctions included), plus
    // endpoint-to-endpoint meetings. A downstream AI graph-walker transfers at
    // (pathId, alongM) when it reaches a linked endpoint.
    const Links = [];
    Paths.forEach((Path, I) =>
    {
        for (const [EndName, EP] of [['start', Path.start], ['end', Path.end]])
        {
            if (!EP) continue;
            Paths.forEach((Other, J) =>
            {
                if (I === J) return;
                let Best = null;
                for (const S of Other.samples)
                {
                    const D = Hypot2(EP.x - S.x, EP.z - S.z);
                    if (!Best || D < Best.d) Best = { d: D, alongM: S.distM };
                }
                if (Best && Best.d <= 24)
                {
                    Links.push({ a: Path.id, aEnd: EndName, b: Other.id, bAlongM: Math.round(Best.alongM), distM: Math.round(Best.d * 10) / 10 });
                }
            });
        }
    });
    return {
        paths: Paths, links: Links,
        /** Nearest path sample to (x,z) within MaxDistM, or null. */
        sample(X, Z, MaxDistM = 60)
        {
            let Best = null;
            for (const Cand of QueryCandidates(X, Z, MaxDistM))
            {
                const P = Paths[Cand.pi], S = Cand.s;
                const D = Hypot2(X - S.x, Z - S.z);
                if (D > MaxDistM) continue;
                if (!Best || D < Best.distM) Best = { path: P, sample: S, distM: D };
            }
            if (!Best) return null;
            const P = Best.path, S = Best.sample;
            return {
                pathId: P.id, pathName: P.name, surfaceType: P.surfaceType, widthM: P.widthM,
                distM: Best.distM, alongM: S.distM, y: S.y, grade: S.grade || 0,
                onPath: Best.distM <= P.widthM * 0.5 + 0.5,
                travelBy: P.travelBy,
                vehicleKmh: P.vehicleSpeedKmh,
                animalKmh: AnimalSpeedKmhAt(P.surfaceType, S.grade || 0)
            };
        },
        pathById(Id) { return Paths.find(p => p.id === Id) || null; }
    };
}

/*==========================================================================================================================================
                                        TUNNELS (portal-to-portal bored rock, flat graded floor)
==========================================================================================================================================*/
// Editor convention (TerrainLayerStack.TunnelSegSdf3D): a tunnel spline point's Y
// is the bore *centreline* height; floor = Y - amount*0.38, ceiling = Y + amount,
// so interior clearance = amount*1.38.  This module speaks in *floor* heights and
// converts both ways so authored tunnels line up with path floors exactly.
export const TUNNEL_EDITOR_FLOOR_DROP = 0.38;
export function TunnelAmountFromClearance(ClearanceM) { return Math.max(3, (Number(ClearanceM) || 12) / (1 + TUNNEL_EDITOR_FLOOR_DROP)); }
export function TunnelEditorPointY(FloorY, ClearanceM) { return FloorY + TunnelAmountFromClearance(ClearanceM) * TUNNEL_EDITOR_FLOOR_DROP; }
export function TunnelFloorYFromEditorPointY(PointY, AmountM) { return PointY - (Number(AmountM) || 0) * TUNNEL_EDITOR_FLOOR_DROP; }
export function TunnelClearanceFromAmount(AmountM) { return (Number(AmountM) || 0) * (1 + TUNNEL_EDITOR_FLOOR_DROP); }

/**
 * Build a tunnel record from portal-to-portal floor points [[x,z,floorY]...].
 * The floor profile is graded to tunnel_road max grade (6%). Portals inherit
 * the first/last floor samples; yaw faces outward along the bore tangent.
 */
export function BuildTunnel(Def, HeightAt = null)
{
    const WidthM = Number(Def.widthM) > 0 ? Number(Def.widthM) : 7.0;
    const ClearanceM = Number(Def.clearanceM) > 0 ? Number(Def.clearanceM) : 12.0;
    const FloorPath = BuildTraversablePath({
        id: `${Def.id || 'tunnel'}-floor`, name: `${Def.name || 'Tunnel'} · Floor`,
        surfaceType: 'tunnel_road', widthM: WidthM,
        maxGrade: Def.maxGrade ?? PATH_SURFACE_TYPES.tunnel_road.maxGrade,
        points: Def.points, sampleSpacingM: Def.sampleSpacingM ?? 5.0
    }, HeightAt);
    const Samples = FloorPath.samples;
    const PortalAt = (Idx, Dir) =>
    {
        const A = Samples[Idx], B = Samples[Clamp(Idx + Dir, 0, Samples.length - 1)];
        let Tx = A.x - B.x, Tz = A.z - B.z; // outward
        const Tl = Math.hypot(Tx, Tz) || 1; Tx /= Tl; Tz /= Tl;
        return { x: A.x, z: A.z, floorY: A.y, yawRad: Math.atan2(Tx, Tz), tx: Tx, tz: Tz };
    };
    return {
        id: Def.id || 'tunnel', name: Def.name || 'Rock Tunnel',
        widthM: WidthM, clearanceM: ClearanceM,
        lengthM: FloorPath.lengthM, maxAbsGrade: FloorPath.maxAbsGrade,
        floorPath: FloorPath, samples: Samples,
        portals: Samples.length >= 2 ? [PortalAt(0, 1), PortalAt(Samples.length - 1, -1)] : [],
        // Vehicle (~3.2 m) and animal (~2.6 m) both clear a >= 6 m bore with margin.
        vehicleClear: ClearanceM >= 6.0, animalClear: ClearanceM >= 4.0
    };
}
/** Is world point (x,y,z) inside this tunnel bore? (segment-arch test, editor-parity) */
export function TunnelContainsPoint(Tunnel, X, Y, Z)
{
    const S = Tunnel.samples;
    if (!S || S.length < 2) return false;
    let Best = null;
    for (let I = 0; I < S.length - 1; ++I)
    {
        const A = S[I], B = S[I + 1];
        const Ex = B.x - A.x, Ez = B.z - A.z;
        const LenSq = Math.max(1e-6, Ex * Ex + Ez * Ez);
        const T = Clamp(((X - A.x) * Ex + (Z - A.z) * Ez) / LenSq, 0, 1);
        const Cx = A.x + Ex * T, Cz = A.z + Ez * T, Cy = Mix(A.y, B.y, T);
        const D = Hypot2(X - Cx, Z - Cz);
        if (!Best || D < Best.d) Best = { d: D, floorY: Cy };
    }
    if (!Best) return false;
    const HalfW = Tunnel.widthM * 0.5;
    const RelY = Y - Best.floorY;
    const NormX = Best.d / Math.max(1, HalfW);
    const NormY = Math.max(0, RelY) / Math.max(1, Tunnel.clearanceM);
    const InArch = Math.hypot(NormX, NormY) <= 1.0 && RelY >= -0.01;
    const InWall = RelY < 0 && NormX <= 1.0;
    return InArch || InWall;
}
/** Floor height of a tunnel at (x,z) via nearest floor sample (or null if far). */
export function TunnelFloorAt(Tunnel, X, Z, MaxDistM = 30)
{
    let Best = null;
    for (const S of Tunnel.samples)
    {
        const D = Hypot2(X - S.x, Z - S.z);
        if (!Best || D < Best.d) Best = { d: D, y: S.y };
    }
    return Best && Best.d <= MaxDistM ? Best.y : null;
}

/*==========================================================================================================================================
                                        CANYON HEIGHTFIELD (main canyon + side canyon + mesas)
==========================================================================================================================================*/
export function CanyonCentrelineZ(Preset, X)
{
    const C = Preset.canyon;
    const Amp = C.meanderAmpM ?? 150;
    const Freq = C.meanderFreq ?? 0.0045;
    const Phase = C.meanderPhase ?? 0.7;
    return Math.sin(X * Freq + Phase) * Amp + Math.sin(X * Freq * 2.17 - 1.3) * Amp * 0.22;
}
export function CreateCanyonHeightfield(Preset, Options = {})
{
    const Size = Number(Options.sizeM) || Preset.worldSizeM || 2200;
    const Half = Size * 0.5;
    const C = Preset.canyon;
    const Seed = Preset.seed ?? 7301;
    // Centreline polyline (west -> east) with downstream floor descent.
    // Finer steps for tight slot-canyon hairpins (chord error would put the
    // wash track samples up on the wall in bends).
    const LineStep = Preset.id === 'slot-canyon' ? 20 : 40;
    const Line = [];
    for (let X = -Half; X <= Half + 1; X += LineStep)
    {
        const T = (X + Half) / Size;
        Line.push({ x: X, z: CanyonCentrelineZ(Preset, X), floorY: (C.floorBaseY ?? 10) - T * (C.downstreamDropM ?? 12) });
    }
    function NearestOnLine(X, Z)
    {
        let Best = { d: Infinity, floorY: 0, px: X, pz: Z, side: 1 };
        for (let I = 0; I < Line.length - 1; ++I)
        {
            const A = Line[I], B = Line[I + 1];
            const Ex = B.x - A.x, Ez = B.z - A.z;
            const LenSq = Math.max(1e-9, Ex * Ex + Ez * Ez);
            const T = Clamp(((X - A.x) * Ex + (Z - A.z) * Ez) / LenSq, 0, 1);
            const Px = A.x + Ex * T, Pz = A.z + Ez * T;
            const D = Hypot2(X - Px, Z - Pz);
            if (D < Best.d) Best = { d: D, floorY: Mix(A.floorY, B.floorY, T), px: Px, pz: Pz, side: (Z - Pz) >= 0 ? 1 : -1 };
        }
        return Best;
    }
    function RimYAt(X, Z, FloorYRef)
    {
        const Undulation = (FbmNoise2D(X * 0.0016 + 3.1, Z * 0.0016 - 1.7, 4, Seed) - 0.5) * 2 * (C.rimNoiseM ?? 14);
        return FloorYRef + (C.depthM ?? 200) + Undulation;
    }
    // Optional side tributary: a polyline branching off the mainstem.
    // A null/undefined Z means "on the mainstem centreline at this X" (resolved here).
    const Branch = C.sideCanyon ? C.sideCanyon.line.map(p => ({ x: p[0], z: (p[1] === null || p[1] === undefined) ? CanyonCentrelineZ(Preset, p[0]) : p[1] })) : null;
    function DistToBranch(X, Z)
    {
        if (!Branch) return Infinity;
        let Best = Infinity;
        for (let I = 0; I < Branch.length - 1; ++I)
        {
            const A = Branch[I], B = Branch[I + 1];
            const Ex = B.x - A.x, Ez = B.z - A.z;
            const LenSq = Math.max(1e-9, Ex * Ex + Ez * Ez);
            const T = Clamp(((X - A.x) * Ex + (Z - A.z) * Ez) / LenSq, 0, 1);
            Best = Math.min(Best, Hypot2(X - (A.x + Ex * T), Z - (A.z + Ez * T)));
        }
        return Best;
    }
    function Sample(X, Z)
    {
        const Near = NearestOnLine(X, Z);
        const RimY = RimYAt(X, Z, Near.floorY);
        const Asym = C.asymmetry ?? 0.3;
        const WallHalfHere = (C.wallHalfWidthM ?? 380) * (Near.side > 0 ? (1 + Asym * 0.38) : (1 - Asym * 0.38));
        // Effective distance with wall fluting (vertical rills/cliff caves).
        const Flute = (C.fluteDepthM ?? 10) * (FbmNoise2D(X * 0.018, Z * 0.018 + 9.2, 3, Seed + 77) - 0.5) * 2;
        const FloorHalf = (C.floorWidthM ?? 80) * 0.5;
        const DEff = Math.max(0, Near.d + (Near.d > FloorHalf ? Flute * Smoothstep(FloorHalf, FloorHalf + WallHalfHere * 0.4, Near.d) : 0));
        let H = EvaluateCanyonCrossSection(DEff, { ...C, wallHalfWidthM: WallHalfHere }, Near.floorY, RimY);
        // Box-canyon headwall: within a radius of the headwall centre the
        // canyon floor rises in an amphitheatre back to rim height (closed end).
        if (C.headwallX !== undefined)
        {
            const Hx = C.headwallX, Hz = CanyonCentrelineZ(Preset, Hx);
            const DHead = Hypot2(X - Hx, Z - Hz);
            const HeadR = (C.wallHalfWidthM ?? 305) + (C.floorWidthM ?? 80) * 0.5 + 180;
            const THead = Clamp(1 - DHead / HeadR, 0, 1);
            H = Mix(H, RimY, Smoothstep(0.30, 0.92, THead));
        }
        // Side tributary carve (shallower, narrower copy of the profile).
        if (Branch)
        {
            const DB = DistToBranch(X, Z);
            if (DB < 260)
            {
                const BranchFloor = Near.floorY + 2;
                const BH = EvaluateCanyonCrossSection(DB, {
                    floorWidthM: C.sideCanyon.floorWidthM ?? 34, wallHalfWidthM: C.sideCanyon.wallHalfWidthM ?? 150,
                    strataSteps: C.sideCanyon.strataSteps ?? 4, gorgeHalfWidthM: 8, gorgeDepthM: 3
                }, BranchFloor, BranchFloor + (C.depthM ?? 200) * (C.sideCanyon.depthFrac ?? 0.45));
                H = Math.min(H, BH);
            }
        }
        // Rim plateau detail + stratified mesa buttes standing on the rim.
        if (Near.d > WallHalfHere)
        {
            H = RimY + (FbmNoise2D(X * 0.004, Z * 0.004, 4, Seed + 31) - 0.5) * 2 * (C.plateauNoiseM ?? 7);
        }
        for (const M of (Preset.mesas || []))
        {
            const Rx = (X - M.x) / Math.max(10, M.rx), Rz = (Z - M.z) / Math.max(10, M.rz);
            const R = Math.hypot(Rx, Rz);
            if (R < 1.15)
            {
                const LiftT = 1 - Smoothstep(0.68, 1.0, R);
                const Stepped = CanyonBenchProfile(1 - LiftT, M.strataSteps ?? 4, 0.4, 0.05);
                H = Math.max(H, RimYAt(X, Z, Near.floorY) + (M.h ?? 40) * Stepped);
            }
        }
        return H;
    }
    return {
        presetId: Preset.id, sizeM: Size, halfM: Half, centreline: Line,
        centreZAt: X => CanyonCentrelineZ(Preset, X),
        floorYAt: X => { const T = Clamp((X + Half) / Size, 0, 1); return (C.floorBaseY ?? 10) - T * (C.downstreamDropM ?? 12); },
        sample: Sample,
        rimYAt: (X, Z) => RimYAt(X, Z, NearFloorY(X)),
        waterYAt: X => { const T = Clamp((X + Half) / Size, 0, 1); return (C.floorBaseY ?? 10) - T * (C.downstreamDropM ?? 12) - ((C.gorgeDepthM ?? 10) * 0.55); }
    };
    function NearFloorY(X) { const T = Clamp((X + Half) / Size, 0, 1); return (C.floorBaseY ?? 10) - T * (C.downstreamDropM ?? 12); }
}

/*==========================================================================================================================================
                                        ROCK STUDIO 3.0 PRESETS
==========================================================================================================================================*/
export const CANYON3_PRESETS = [
    {
        id: 'grand-canyon', name: 'Grand Canyon · Redwall Strata',
        desc: 'Entrenched meandering canyon, 6-tier cliff-bench strata, inner gorge + river, temple mesas. Rim road, floor road, switchback trail and a tunnel bored through the south-rim spur.',
        seed: 7301, worldSizeM: 2200,
        canyon: {
            depthM: 215, floorWidthM: 95, wallHalfWidthM: 430, strataSteps: 6, benchHardFrac: 0.34, talusFrac: 0.20,
            meanderAmpM: 175, meanderFreq: 0.0042, meanderPhase: 0.7, asymmetry: 0.42, fluteDepthM: 13,
            gorgeHalfWidthM: 17, gorgeDepthM: 13, riverWidthM: 17, floorBaseY: 10, downstreamDropM: 13,
            rimNoiseM: 13, plateauNoiseM: 7, sideCanyon: { line: [[-180, null], [-60, 430], [120, 720]], floorWidthM: 36, wallHalfWidthM: 155, depthFrac: 0.42, strataSteps: 4 }
        },
        landform: { archetype: 'canyons', heightM: 255, flatFloor: 0.24, meanderAmp: 0.42, strataSteps: 6, fluteDepth: 0.76, asymmetry: 0.58, wallOverhang: 0.52, radiusM: 760, scaleFreq: 1.35 },
        rock2StarterId: 'stack-cliff-outcrop',
        strataPalette: [[0.72, 0.47, 0.30], [0.80, 0.56, 0.34], [0.62, 0.38, 0.24], [0.84, 0.65, 0.42], [0.55, 0.33, 0.21], [0.76, 0.52, 0.30]],
        mesas: [{ x: -640, z: -640, rx: 230, rz: 150, h: 52, strataSteps: 5 }, { x: 780, z: -620, rx: 260, rz: 150, h: 44, strataSteps: 5 }],
        tunnel: { widthM: 9, clearanceM: 13 }
    },
    {
        id: 'slot-canyon', name: 'Slot Canyon · Navajo Overhang',
        desc: 'Narrow sinuous slot incised into a sandstone plateau: 8 m wash floor, fluted overhanging walls, dry wash track with animal trail. No vehicle tunnel — walls too close.',
        seed: 4102, worldSizeM: 2200,
        canyon: {
            depthM: 92, floorWidthM: 9, wallHalfWidthM: 78, strataSteps: 3, benchHardFrac: 0.55, talusFrac: 0.08,
            meanderAmpM: 270, meanderFreq: 0.0068, meanderPhase: 2.1, asymmetry: 0.18, fluteDepthM: 5,
            gorgeHalfWidthM: 4.5, gorgeDepthM: 3.5, riverWidthM: 3, floorBaseY: 16, downstreamDropM: 9,
            rimNoiseM: 6, plateauNoiseM: 5
        },
        landform: { archetype: 'slot_canyon', heightM: 95, flatFloor: 0.10, meanderAmp: 0.55, strataSteps: 3, fluteDepth: 0.9, asymmetry: 0.2, wallOverhang: 0.8, radiusM: 700, scaleFreq: 1.7 },
        rock2StarterId: 'stack-canyon-swall',
        strataPalette: [[0.78, 0.50, 0.28], [0.71, 0.42, 0.22], [0.83, 0.58, 0.33], [0.66, 0.38, 0.20]],
        mesas: [{ x: -520, z: -560, rx: 260, rz: 170, h: 34, strataSteps: 4 }],
        tunnel: null
    },
    {
        id: 'zion-canyon', name: 'Zion Canyon · Switchbacks + Tunnel',
        desc: 'Deep narrow canyon with a great switchback climb from floor to rim, towering stratified walls and a vehicle tunnel bored through the south-rim sandstone spur.',
        seed: 9021, worldSizeM: 2200,
        canyon: {
            depthM: 262, floorWidthM: 52, wallHalfWidthM: 360, strataSteps: 7, benchHardFrac: 0.30, talusFrac: 0.16,
            meanderAmpM: 135, meanderFreq: 0.0052, meanderPhase: 4.0, asymmetry: 0.3, fluteDepthM: 16,
            gorgeHalfWidthM: 12, gorgeDepthM: 9, riverWidthM: 12, floorBaseY: 8, downstreamDropM: 16,
            rimNoiseM: 17, plateauNoiseM: 9, sideCanyon: { line: [[260, null], [420, -380], [560, -700]], floorWidthM: 30, wallHalfWidthM: 130, depthFrac: 0.5, strataSteps: 5 }
        },
        landform: { archetype: 'canyons', heightM: 300, flatFloor: 0.16, meanderAmp: 0.30, strataSteps: 7, fluteDepth: 0.85, asymmetry: 0.4, wallOverhang: 0.62, radiusM: 740, scaleFreq: 1.45 },
        rock2StarterId: 'stack-canyon-swall',
        strataPalette: [[0.82, 0.60, 0.38], [0.74, 0.50, 0.30], [0.66, 0.40, 0.24], [0.86, 0.68, 0.44], [0.58, 0.36, 0.22], [0.79, 0.56, 0.33], [0.70, 0.46, 0.27]],
        mesas: [{ x: -700, z: 600, rx: 240, rz: 160, h: 48, strataSteps: 5 }],
        tunnel: { widthM: 9.5, clearanceM: 14 }
    },
    {
        id: 'box-mesa', name: 'Box Canyon · Mesa Neck Tunnel',
        desc: 'Box canyon closing in a headwall amphitheatre; the south rim road tunnels through a sandstone spur at the west end.',
        seed: 5150, worldSizeM: 2200,
        canyon: {
            depthM: 152, floorWidthM: 72, wallHalfWidthM: 305, strataSteps: 5, benchHardFrac: 0.38, talusFrac: 0.22,
            meanderAmpM: 110, meanderFreq: 0.0036, meanderPhase: 1.2, asymmetry: 0.25, fluteDepthM: 9,
            gorgeHalfWidthM: 14, gorgeDepthM: 8, riverWidthM: 9, floorBaseY: 12, downstreamDropM: 8,
            rimNoiseM: 10, plateauNoiseM: 6, headwallX: 640
        },
        landform: { archetype: 'canyons', heightM: 180, flatFloor: 0.28, meanderAmp: 0.24, strataSteps: 5, fluteDepth: 0.6, asymmetry: 0.3, wallOverhang: 0.4, radiusM: 720, scaleFreq: 1.2 },
        rock2StarterId: 'stack-cliff-outcrop',
        strataPalette: [[0.75, 0.50, 0.31], [0.81, 0.57, 0.35], [0.64, 0.40, 0.25], [0.84, 0.64, 0.41], [0.59, 0.36, 0.22]],
        mesas: [{ x: 520, z: -640, rx: 250, rz: 160, h: 42, strataSteps: 4 }],
        tunnel: { widthM: 9, clearanceM: 13 }
    }
];
export function GetCanyon3Preset(Id) { return CANYON3_PRESETS.find(p => p.id === Id) || CANYON3_PRESETS[0]; }

/*==========================================================================================================================================
                                        FULL SCENE BUILDER (canyon + path network + tunnels)
==========================================================================================================================================*/
/**
 * Build a complete Rock Studio 3.0 scene for a preset: analytic canyon
 * heightfield, graded vehicle/animal path network, and tunnel(s).
 * All path centreline Y values come from the heightfield then get grade-clamped.
 */
export function BuildCanyonStudioScene(PresetId = 'grand-canyon', Options = {})
{
    const Preset = GetCanyon3Preset(PresetId);
    const Size = Number(Options.sizeM) || Preset.worldSizeM || 2200;
    const Half = Size * 0.5;
    const HF = CreateCanyonHeightfield(Preset, { sizeM: Size });
    const HeightAt = (X, Z) => HF.sample(X, Z);
    const Wall = Preset.canyon.wallHalfWidthM;
    const FloorHalfW = Preset.canyon.floorWidthM * 0.5;
    const centreZ = HF.centreZAt;
    // Resolve the (possibly null) side-canyon join Z now that centreline exists.
    if (Preset.canyon.sideCanyon)
    {
        Preset.canyon.sideCanyon.line = Preset.canyon.sideCanyon.line.map(p => [p[0], p[1] === null ? centreZ(p[0]) : p[1]]);
    }
    const LinePoints = (X0, X1, Step, ZFn) =>
    {
        const Pts = [];
        for (let X = X0; X <= X1 + 1; X += Step) Pts.push([X, ZFn(X)]);
        if (Pts.length < 2 || Math.abs(Pts[Pts.length - 1][0] - X1) > 1) Pts.push([X1, ZFn(X1)]);
        return Pts;
    };
    const IsSlot = Preset.id === 'slot-canyon';
    // Floor tracks hug opposite banks; in a slot canyon both stay in the wash.
    const FloorOffsetM = IsSlot ? 1.2 : Math.min(FloorHalfW * 0.62, 30);
    const FloorEndX = Preset.canyon.headwallX !== undefined
        ? Math.min(Half - 90, Preset.canyon.headwallX - 250) : Half - 90;
    // Tunnel portals: BOTH portals sit on the south rim road, bored through the
    // sandstone spur/mesa that the road crosses (never across open canyon air).
    // Authored as explicit knots on the rim-road centreline so the navigation
    // graph links rim road <-> tunnel floor exactly at the portals.
    const TunnelTx = Preset.id === 'box-mesa' ? -680 : 380;
    const TunnelPA = Preset.tunnel ? [TunnelTx, centreZ(TunnelTx) + Wall + 170] : null;
    const TunnelPBx = TunnelTx + 340;
    const TunnelPB = Preset.tunnel ? [TunnelPBx, centreZ(TunnelPBx) + Wall + 170] : null;
    const InsertByX = (Pts, Pt) =>
    {
        if (!Pt) return Pts;
        const Out = Pts.slice();
        let I = 0; while (I < Out.length && Out[I][0] < Pt[0]) ++I;
        Out.splice(I, 0, Pt);
        return Out;
    };
    const PathDefs = [];
    // Canyon-floor wash/road (south of the river).
    // Tight slot-canyon hairpins need dense control points or the Catmull-Rom
    // resampling swings off the wash and up the wall in bends.
    const FloorStep = IsSlot ? 45 : 130;
    PathDefs.push({
        id: 'floor-road', name: IsSlot ? 'Slot Wash Track' : 'Canyon Floor Road',
        surfaceType: IsSlot ? 'canyon_wash' : 'vehicle_road', widthM: IsSlot ? 4.5 : 7.5,
        points: LinePoints(-Half + 90, FloorEndX, FloorStep, X => centreZ(X) + FloorOffsetM)
    });
    // Riverbank animal trail (north bank).
    PathDefs.push({
        id: 'river-trail', name: 'Riverbank Animal Trail', surfaceType: 'animal_trail', widthM: 2.0,
        points: LinePoints(-Half + 90, FloorEndX, FloorStep, X => centreZ(X) - FloorOffsetM)
    });
    if (!IsSlot)
    {
        // South rim vehicle road (tunnel portal A is an explicit knot on it).
        PathDefs.push({
            id: 'rim-road-south', name: 'South Rim Road', surfaceType: 'vehicle_road', widthM: 8.0,
            points: InsertByX(LinePoints(-Half + 90, Half - 90, 160, X => centreZ(X) + Wall + 170), TunnelPA)
        });
        // North rim two-track (east half).
        PathDefs.push({
            id: 'rim-road-north', name: 'North Rim Two-Track', surfaceType: 'two_track', widthM: 4.5,
            points: LinePoints(-160, Half - 90, 160, X => centreZ(X) - Wall - 170)
        });
        // Great switchback: rim road -> canyon floor (animal/hiker, the only sane climb).
        const RimPt = [-300, centreZ(-300) + Wall + 170];
        const FloorPt = [-60, centreZ(-60) + FloorOffsetM];
        PathDefs.push({
            id: 'switchback', name: 'Great Switchback Trail', surfaceType: 'switchback', widthM: 2.6,
            maxGrade: 0.24,
            points: GenerateSwitchbackPoints(RimPt, FloorPt, { legs: Preset.id === 'zion-canyon' ? 9 : 7, sweepM: Math.min(260, Wall * 0.62) })
        });
        // Rim lookout spur trail (animal) at the west end.
        PathDefs.push({
            id: 'lookout-trail', name: 'West Rim Lookout Trail', surfaceType: 'animal_trail', widthM: 1.9,
            points: [[-Half + 120, centreZ(-Half + 120) + Wall + 60], [-720, centreZ(-720) + Wall + 210], [-560, centreZ(-560) + Wall + 330]]
        });
    }
    const Paths = PathDefs.map(D => BuildTraversablePath(D, HeightAt));
    // Tunnels: portal A sits on the south rim road line, portal B on the north
    // two-track, bored through the rim spur / mesa neck between them.
    const Tunnels = [];
    if (Preset.tunnel)
    {
        const TunnelMidX = (TunnelPA[0] + TunnelPB[0]) * 0.5;
        const Tunnel = BuildTunnel({
            id: `${Preset.id}-tunnel`, name: `${Preset.name} Tunnel`,
            widthM: Preset.tunnel.widthM, clearanceM: Preset.tunnel.clearanceM,
            points: [TunnelPA, [TunnelMidX, centreZ(TunnelMidX) + Wall + 170], TunnelPB]
        }, HeightAt);
        Tunnels.push(Tunnel);
        Paths.push(Tunnel.floorPath); // tunnel floor is itself a traversable (vehicle+animal) path
    }
    const Network = CreatePathNetwork(Paths);
    const SpawnPath = Paths.find(p => p.id === 'floor-road') || Paths[0];
    const Checkpoints = [];
    if (SpawnPath)
    {
        for (const Frac of [0.02, 0.3, 0.55, 0.8, 0.98])
        {
            const P = PathPointAt(SpawnPath, SpawnPath.lengthM * Frac);
            Checkpoints.push({ name: `${SpawnPath.name} ${Math.round(Frac * 100)}%`, x: P.x, z: P.z, y: P.y });
        }
    }
    return {
        preset: Preset, presetId: Preset.id, sizeM: Size, halfM: Half,
        heightfield: HF, heightAt: HeightAt,
        paths: Paths, network: Network, tunnels: Tunnels,
        spawn: SpawnPath ? { ...SpawnPath.start, headingRad: Math.atan2(PathPointAt(SpawnPath, 20).tx, PathPointAt(SpawnPath, 20).tz) } : { x: 0, z: 0, y: 0, headingRad: 0 },
        checkpoints: Checkpoints
    };
}

/*==========================================================================================================================================
                                        EDITOR EXPORT RECORDS (JSON for C++ engine / animal AI)
==========================================================================================================================================*/
/** Serialisable scene summary: canyon params + graded paths + tunnel portals. */
export function ExportCanyonStudioSceneJson(Scene)
{
    return {
        format: 'frontier-rock-studio-3.0', presetId: Scene.presetId, worldSizeM: Scene.sizeM,
        canyon: Scene.preset.canyon, landform: Scene.preset.landform,
        paths: Scene.paths.map(p => ({
            id: p.id, name: p.name, surfaceType: p.surfaceType, widthM: p.widthM,
            maxGrade: p.maxGrade, maxAbsGrade: p.maxAbsGrade, lengthM: p.lengthM,
            travelBy: p.travelBy, vehicleSpeedKmh: p.vehicleSpeedKmh,
            minY: p.minY, maxY: p.maxY, start: p.start, end: p.end,
            samples: p.samples.map(s => [s.x, s.z, s.y, s.grade])
        })),
        tunnels: Scene.tunnels.map(t => ({
            id: t.id, name: t.name, widthM: t.widthM, clearanceM: t.clearanceM, lengthM: t.lengthM,
            vehicleClear: t.vehicleClear, animalClear: t.animalClear, portals: t.portals
        })),
        links: Scene.network.links, checkpoints: Scene.checkpoints
    };
}
