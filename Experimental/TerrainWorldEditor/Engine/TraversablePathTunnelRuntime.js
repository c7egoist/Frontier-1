/*==========================================================================================================================================
                                    TRAVERSABLEPATHANDTUNNELRUNTIME.JS  ·  ROCK STUDIO 3.0 RUNTIME RECORDS
==========================================================================================================================================*/
// Path/tunnel *runtime records* for the SDF Terrain Editor's existing spline
// system — NOT a terrain generator. Terrain itself is authored exclusively
// with the workspace's own tools (WorldMask2D masks, TerrainLayerStack layer
// types, TerrainLandformPrimitives archetypes, RockCliff formations); see
// SeedCanyonTerrains / ApplyWorkspaceCanyonRecipe in TerrainLayerStack.js.
//
// This module only supplies what the workspace spline evaluator needs:
//   * surface catalogue (vehicle road / two-track / animal trail / switchback
//     / canyon wash / tunnel road) with max grades, travel-by and speeds,
//   * GradePathProfile — forward/backward max-grade clamp used to carve
//     drivable `path` / walkable `trail` spline corridors into the heightfield,
//   * BuildTraversablePath / BuildTunnel — JSON-friendly runtime records
//     exported on Region.runtime for vehicle + animal-agent runtimes,
//   * tunnel-editor floor convention shared with the workspace's volumetric
//     tunnel SDF (floor = knotY - amount*0.38, crown = knotY + amount).

const Clamp = (V, Lo, Hi) => (V < Lo ? Lo : V > Hi ? Hi : V);
const Mix = (A, B, T) => A + (B - A) * T;
const Hypot2 = (Dx, Dz) => Math.hypot(Dx, Dz);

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
