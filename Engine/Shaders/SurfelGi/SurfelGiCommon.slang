/*============================================================================================================================================
                                                        SURFELGICOMMON.SLANG
============================================================================================================================================*/
// Frontier Adaptive 3D Surfel GI shared uniforms, CWBVH8 TLAS/BLAS traversal, Toroidal Clipmap SH1 cloud evaluation,
// 4-Tier Deterministic Hybrid Direct Lighting (Sun / Top-K / CubeGridPodAtlas / StaticToroidalClipmap), Karis GGX BRDF, and AgX Studio Neutral tonemapper.

#ifndef FRONTIER_SURFEL_GI_COMMON_SLANG
#define FRONTIER_SURFEL_GI_COMMON_SLANG

#include "../GeometricRaster/TinyBvh8Traversal.slang"

static const float kSurfelPi            = 3.14159265358979323846;
static const float kSurfelInvPi         = 0.31830988618379067154;
static const float kSurfelTau           = 6.28318530717958647692;
static const int   kSurfelClipmapLevels = 6;
static const int   kSurfelClipmapRes    = 32;
static const int   kSurfelClipmapMask   = 31;
static const uint  kSurfelCellsPerLevel = 32768u;

static const uint  kSurfelMatFlagThinGlass = 1u << 0u;
static const uint  kSurfelMatFlagSkyDome   = 1u << 1u;

// Exact 496-byte UBO (static_assert enforced in SurfelGiRenderPass.h, fits cleanly inside 512-byte dynamic ring slice)
struct GpuSurfelGiFrameUniforms
{
    float4 CamOriginTanX;        // [0]   xyz = CameraOrigin,  w = TanHalfFovX
    float4 CamRightTanY;         // [16]  xyz = CameraRight,   w = TanHalfFovY
    float4 CamUpNearZ;           // [32]  xyz = CameraUp,      w = NearZ
    float4 CamForwardFarZ;       // [48]  xyz = CameraForward, w = FarZ
    float4 PrevCamOriginTanX;    // [64]  xyz = PrevCamOrigin, w = PrevTanHalfFovX
    float4 PrevCamRightTanY;     // [80]  xyz = PrevCamRight,  w = PrevTanHalfFovY
    float4 PrevCamUpNearZ;       // [96]  xyz = PrevCamUp,     w = PrevNearZ
    float4 PrevCamForwardFarZ;   // [112] xyz = PrevCamForward,w = PrevFarZ
    uint4  ViewportAndFrame;     // [128] x = Width, y = Height, z = FrameIdx, w = RenderMode (0..8)
    uint4  SceneMeta;            // [144] x = TlasNodeCount, y = LumCount, z = SurfelCount (HighWater), w = IesCount
    uint4  GridAndVisMeta;       // [160] x = HeaderWordCount, y = VisBufferMode (0=CWBVH8,1=Phase7A,2=LegacyFlat), z = MatCount, w = InstCount
    float4 SkyTopAndExposure;    // [176] xyz = SkyZenithRgb, w = ExposureGain * 1.38
    float4 SkyGroundAndFlags;    // [192] xyz = SkyGroundRgb, w = FlagsMask (2=Refl,4=ContactRay,8=PrevHist,16=Dyn,32=Warmup,64=LumTopo,128=Lights,256=Geom,512=FullRefl,1024=CacheRefl,2048=SunMoved,4096=ShadowSettle)
    float4 QualityKnobs;         // [208] x = GiIntensity, y = ShadowSoftness, z = ReflectionStrength, w = SplitRatio
    float4 GiTraceKnobs;         // [224] x = RaysPerSurfel, y = MaxTraceDistM, z = DiffusionBlend, w = ContactRayRangeM
    float4 ClipmapMeta;          // [240] x = BaseCellSize (0.40), y = InvBaseCellSize (2.5), z = TimeSec, w = WarmupBounceFlag (>0.5 warmup, <-0.5 dynamic, 0 steady)
    float4 PostProcessParams;    // [256] x = Saturation, y = Contrast, z = Vignette, w = SkyFillGain
    int4   ClipmapOrigin[6];     // [272..367] 6 x int4 toroidal clipmap window cell origins
    float4 HiZGtaoParams;        // [368] x = Strength, y = SearchRadiusM, z = SliceCount, w = StepsPerSide
    uint4  DebugAndGtaoMeta;     // [384] x = DebugChannel (0=Lit,1..22=Modular,28=HiZGtaoVis,29=HiZGtaoBentN,30..37=Surfel1..8), y = GtaoEnabled, z = HiZMipCount, w = QualityTier
    uint4  SelectionOutlineMeta; // [400] x = SelectedInstanceIndex (0xFFFFFFFF => none), y = asuint(WidthPx), z = OutlineMinXY, w = OutlineMaxXY
    float4 SelectionOutlineColor;// [416] xyz = Selection outline sRGB/Linear color, w = UploadedPodCount
    float4 SunDirAndRadius;      // [432] xyz = Unit World DirectionToSun, w = SunAngularRadiusRadians
    float4 SunIrradianceAndMode; // [448] xyz = Linear SolarIrradiance, w = asfloat(PackedDirectMeta: bits0..1=Mode, bits4..11=PodCount, bit12=StaticClipmap, bit13=SunEnabled)
    float4 ClipmapFineParams;    // [464] xy = Snapped FineCenterWorldXY (Z-up horiz), z = FineHalfSpanM, w = asfloat(FineRes | (CoarseRes << 16))
    float4 ClipmapCoarseAndGate; // [480] xy = CoarseCenterWorldXY (Z-up horiz), z = CoarseHalfSpanM, w = StaticClipmapErrorGate
};

// Exact 96-byte Tier-2 Baked Cube-Grid Light Pod record (matching CubeGridPodAtlas.h bit-for-bit)
struct GpuSurfelLightPod96
{
    float4 CenterAndDiameter;    // xyz = FluxCentroidWorld (Z-up), w = BoundingDiameterM
    float4 RadiusAndPromote;     // x = InfluenceRadiusM, y = NearPromoteRadiusM, z = Lod2ApertureRadiusM, w = TotalFlux
    float4 Pole0AnchorAndRad;    // xyz = BimodalPole0 Anchor (Z-up), w = Pole0ApertureRadM
    float4 Pole1AnchorAndRad;    // xyz = BimodalPole1 Anchor (Z-up), w = Pole1ApertureRadM
    uint4  TilePack0;            // x = Lod2OriginX|(Lod2OriginY<<16), y = Lod2Res|(Lod3Res<<16), z = Lod3OriginX|(Lod3OriginY<<16), w = Flags (bit0=HasBimodal)
    uint4  TilePack1;            // x = Pole0OriginX|(Pole0OriginY<<16), y = Pole0Res, z = Pole1OriginX|(Pole1OriginY<<16), w = Pole1Res
};

// Exact 80-byte PBR Material record (5 x float4)
struct GpuSurfelMaterial80
{
    float4 AlbedoRoughness;      // xyz = Linear Albedo * BaseWeight, w = Roughness
    float4 MetalCoatSpecIor;     // x = Metalness, y = CoatWeight, z = CoatRoughness, w = IOR
    float4 EmissiveRadiancePad;  // xyz = Linear Emissive Radiance (EV100), w = SpecularWeight
    float4 TransmissionFlags;    // x = TransmissionWeight, y = asfloat(Flags), z = DiffuseRoughness, w = CoatIOR
    float4 ReservedPad;          // padding to 80 B
};

// Exact 64-byte Unified Luminaire record (4 x float4)
struct GpuSurfelLuminaire64
{
    float4 CenterAndCategory;    // xyz = Center (or DirToSun), w = Category (0=AreaQuad,1=IES,2=Tube,3=Sun,4=Point)
    float4 AxisUAndParamU;       // xyz = AxisU, w = ParamU
    float4 AxisVAndParamV;       // xyz = AxisV, w = ParamV
    float4 RadianceAndExtra;     // xyz = Radiance/Intensity, w = Extra (TwoSided / ProfileId)
};

// Exact 32-byte rigid-body motion record per ClusterInstance (Z-up yaw + translation)
struct GpuSurfelInstanceMotion32
{
    float4 CurrTransAndYaw;      // xyz = CurrTranslation, w = CurrYawRad
    float4 PrevTransAndYaw;      // xyz = PrevTranslation, w = PrevYawRad
};

struct SurfelPbrMaterial
{
    float3 Albedo;
    float  Roughness;
    float  Metalness;
    float  CoatWeight;
    float  CoatRoughness;
    float  Ior;
    float  SpecWeight;
    float3 Emission;
    uint   Flags;
};

SurfelPbrMaterial UnpackSurfelMaterial(StructuredBuffer<GpuSurfelMaterial80> Mats, uint MatSlot, uint MatCount)
{
    uint SafeSlot = (MatCount > 0u) ? min(MatSlot, MatCount - 1u) : 0u;
    GpuSurfelMaterial80 Raw = Mats[SafeSlot];
    SurfelPbrMaterial M;
    M.Albedo        = Raw.AlbedoRoughness.xyz;
    M.Roughness     = clamp(Raw.AlbedoRoughness.w, 0.03, 1.0);
    M.Metalness     = saturate(Raw.MetalCoatSpecIor.x);
    M.CoatWeight    = saturate(Raw.MetalCoatSpecIor.y);
    M.CoatRoughness = clamp(Raw.MetalCoatSpecIor.z, 0.02, 1.0);
    M.Ior           = max(1.01, Raw.MetalCoatSpecIor.w);
    M.SpecWeight    = max(0.0, Raw.EmissiveRadiancePad.w);
    M.Emission      = max(float3(0.0), Raw.EmissiveRadiancePad.xyz);
    M.Flags         = asuint(Raw.TransmissionFlags.y);
    return M;
}

uint SurfelPcgHash(uint V)
{
    uint State = V * 747796405u + 2891336453u;
    uint Word  = ((State >> ((State >> 28u) + 4u)) ^ State) * 277803737u;
    return (Word >> 22u) ^ Word;
}

float SurfelHashToUnit(uint H)
{
    return float(H & 0x00FFFFFFu) * (1.0 / 16777216.0);
}

float2 SurfelSampleR2(uint Index, float2 Seed)
{
    return frac(Seed + float2(0.7548776662, 0.5698402910) * float(Index + 1u));
}

float2 SurfelUnpackUnorm2x16(uint Packed)
{
    return float2(float(Packed & 0xFFFFu), float(Packed >> 16u)) * (1.0 / 65535.0);
}

uint SurfelPackUnorm2x16(float2 V)
{
    uint X = uint(clamp(V.x, 0.0, 1.0) * 65535.0 + 0.5);
    uint Y = uint(clamp(V.y, 0.0, 1.0) * 65535.0 + 0.5);
    return (X & 0xFFFFu) | ((Y & 0xFFFFu) << 16u);
}

float2 SurfelSampleBlueNoise2D(StructuredBuffer<uint> BlueNoise, uint2 Px, uint SampleOrdinal)
{
    // kSurfelBlueNoiseRanks stores 64x64 pixels (4096 uint32 words), each packing two 12-bit [0..4095] Void-and-Cluster ranks
    uint  Idx  = ((Px.y & 63u) << 6u) | (Px.x & 63u);
    uint  Word = BlueNoise[Idx];
    float B0   = (float(Word & 0xFFFFu) + 0.5) * (1.0 / 4096.0);
    float B1   = (float(Word >> 16u)    + 0.5) * (1.0 / 4096.0);
    return SurfelSampleR2(SampleOrdinal, float2(B0, B1));
}

void SurfelBuildOrthonormalBasis(float3 N, out float3 T, out float3 B)
{
    float3 Up = (abs(N.z) < 0.999) ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);
    T = normalize(cross(Up, N));
    B = cross(N, T);
}

float3 SurfelSampleCosineHemisphere(float2 Xi, float3 N)
{
    float Phi   = kSurfelTau * Xi.x;
    float CosTh = sqrt(max(0.0, 1.0 - Xi.y));
    float SinTh = sqrt(max(0.0, Xi.y));
    float3 T, B;
    SurfelBuildOrthonormalBasis(N, T, B);
    return normalize(T * (cos(Phi) * SinTh) + B * (sin(Phi) * SinTh) + N * CosTh);
}

float3 EvaluateSurfelSkyEnvironment(GpuSurfelGiFrameUniforms U, float3 Dir)
{
    float T = saturate(Dir.z * 0.5 + 0.5);
    float3 Horizon = lerp(U.SkyGroundAndFlags.xyz, U.SkyTopAndExposure.xyz, 0.55);
    float3 Sky = (Dir.z >= 0.0)
        ? lerp(Horizon, U.SkyTopAndExposure.xyz, pow(saturate(Dir.z), 0.65))
        : lerp(Horizon, U.SkyGroundAndFlags.xyz, pow(saturate(-Dir.z), 0.70));
    return max(float3(0.0), Sky * U.PostProcessParams.w);
}

// Reconstruct primary camera ray from pixel coordinate (exact Frontier Z-up camera convention)
float3 SurfelPrimaryCameraRay(GpuSurfelGiFrameUniforms U, uint2 Px)
{
    float2 Dims = float2(max(1u, U.ViewportAndFrame.x), max(1u, U.ViewportAndFrame.y));
    float  NdcX = ((float(Px.x) + 0.5) / Dims.x) * 2.0 - 1.0;
    float  NdcY = 1.0 - ((float(Px.y) + 0.5) / Dims.y) * 2.0;
    return normalize(
        U.CamForwardFarZ.xyz +
        U.CamRightTanY.xyz * (NdcX * U.CamOriginTanX.w) +
        U.CamUpNearZ.xyz   * (NdcY * U.CamRightTanY.w));
}

// Project world point into previous frame pixel space & linear forward depth (clipW)
bool ProjectToPrevFrame(GpuSurfelGiFrameUniforms U, float3 PrevWorldPos, out float2 OutPrevPxF, out float OutPrevForwardDepth)
{
    float3 Rel  = PrevWorldPos - U.PrevCamOriginTanX.xyz;
    float  Vx   = dot(Rel, U.PrevCamRightTanY.xyz);
    float  Vy   = dot(Rel, U.PrevCamUpNearZ.xyz);
    float  Vz   = dot(Rel, U.PrevCamForwardFarZ.xyz);
    OutPrevForwardDepth = Vz;
    if (Vz <= 1.0e-4)
    {
        OutPrevPxF = float2(-10.0, -10.0);
        return false;
    }
    float NdcX =  Vx / (Vz * max(1.0e-5, U.PrevCamOriginTanX.w));
    float NdcY =  Vy / (Vz * max(1.0e-5, U.PrevCamRightTanY.w));
    float2 Uv  = float2(NdcX * 0.5 + 0.5, 0.5 - NdcY * 0.5);
    float2 Dims = float2(max(1u, U.ViewportAndFrame.x), max(1u, U.ViewportAndFrame.y));
    OutPrevPxF = Uv * Dims - float2(0.5, 0.5);
    return true;
}

float3 ComputeSurfelPrevWorldPos(
    StructuredBuffer<GpuSurfelInstanceMotion32> InstMotion,
    uint                                        InstCount,
    float3                                      WorldPos,
    uint                                        InstIdx)
{
    if (InstIdx >= InstCount)
    {
        return WorldPos;
    }
    GpuSurfelInstanceMotion32 M = InstMotion[InstIdx];
    float3 Delta = M.CurrTransAndYaw.xyz - M.PrevTransAndYaw.xyz;
    float  DYaw  = M.CurrTransAndYaw.w   - M.PrevTransAndYaw.w;
    if (abs(DYaw) < 1.0e-6)
    {
        return WorldPos - Delta;
    }
    // Undo current Z-up yaw around CurrTrans, reapply PrevYaw around PrevTrans
    float3 D    = WorldPos - M.CurrTransAndYaw.xyz;
    float  CurC = cos(M.CurrTransAndYaw.w);
    float  CurS = sin(M.CurrTransAndYaw.w);
    float  Lx   =  D.x * CurC + D.y * CurS;
    float  Ly   = -D.x * CurS + D.y * CurC;
    float  PrvC = cos(M.PrevTransAndYaw.w);
    float  PrvS = sin(M.PrevTransAndYaw.w);
    return float3(
        M.PrevTransAndYaw.x + Lx * PrvC - Ly * PrvS,
        M.PrevTransAndYaw.y + Lx * PrvS + Ly * PrvC,
        M.PrevTransAndYaw.z + D.z);
}

//------------------------------------------------------------------------------------------------------------------------
//                                        TWO-LEVEL CWBVH8 / HARDWARE RTX RAYTRACING
//------------------------------------------------------------------------------------------------------------------------

#ifdef FRONTIER_USE_HW_RAY_QUERY
typedef RaytracingAccelerationStructure SurfelAccelSlotType;
#else
typedef StructuredBuffer<float4> SurfelAccelSlotType;
#endif

struct SurfelRayHit
{
    bool   Hit;
    float  Distance;
    float3 WorldPos;
    float3 WorldNormal;
    float3 GeomNormal;
    uint   MatSlot;
    uint   InstIdx;
};

#ifdef FRONTIER_USE_HW_RAY_QUERY
float3 UnpackSurfelLocalOctNormal32(uint Packed)
{
    if (Packed == 0u)
    {
        return float3(0.0, 0.0, 1.0);
    }
    float Ox = float(Packed & 0xFFFFu) * (2.0 / 65535.0) - 1.0;
    float Oy = float((Packed >> 16u) & 0xFFFFu) * (2.0 / 65535.0) - 1.0;
    float3 N = float3(Ox, Oy, 1.0 - abs(Ox) - abs(Oy));
    if (N.z < 0.0)
    {
        float2 Folded = (1.0 - abs(N.yx)) * select(N.xy >= float2(0.0), float2(1.0), float2(-1.0));
        N.x = Folded.x;
        N.y = Folded.y;
    }
    return normalize(N);
}
#endif

SurfelRayHit TraceSurfelClosestHit(
    SurfelAccelSlotType                      CwbvhNodes,
    StructuredBuffer<float4>                 CwbvhTris,
    StructuredBuffer<GpuCwbvhTriShading64>   CwbvhShading,
    StructuredBuffer<GpuCwbvhTlasNode32>     TlasNodes,
    StructuredBuffer<GpuCwbvhTlasInstance128> TlasInstances,
    StructuredBuffer<uint>                   TlasPrimIndices,
    uint                                     TlasNodeCount,
    StructuredBuffer<GpuSurfelMaterial80>    Materials,
    uint                                     MatCount,
    float3                                   Origin,
    float3                                   Dir,
    float                                    TMin,
    float                                    TMax,
    bool                                     SkipThinGlass)
{
    SurfelRayHit Best;
    Best.Hit         = false;
    Best.Distance    = TMax;
    Best.WorldPos    = Origin + Dir * TMax;
    Best.WorldNormal = float3(0.0, 0.0, 1.0);
    Best.GeomNormal  = float3(0.0, 0.0, 1.0);
    Best.MatSlot     = 0u;
    Best.InstIdx     = 0u;

    if (TlasNodeCount == 0u || TMax <= TMin)
    {
        return Best;
    }

#ifdef FRONTIER_USE_HW_RAY_QUERY
    RayDesc Desc;
    Desc.Origin    = Origin;
    Desc.Direction = Dir;
    Desc.TMin      = TMin;
    Desc.TMax      = TMax;

    bool   CommittedHit = false;
    float  CandT        = TMax;
    float2 Uv           = float2(0.0, 0.0);
    uint   HitInstSlot  = 0u;
    uint   LocalPrim    = 0u;

    if (!SkipThinGlass)
    {
        RayQuery<RAY_FLAG_FORCE_OPAQUE> Query;
        Query.TraceRayInline(CwbvhNodes, RAY_FLAG_FORCE_OPAQUE, 0x01u, Desc);
        while (Query.Proceed())
        {
        }
        if (Query.CommittedStatus() == COMMITTED_TRIANGLE_HIT)
        {
            CommittedHit = true;
            CandT        = Query.CommittedRayT();
            Uv           = Query.CommittedTriangleBarycentrics();
            HitInstSlot  = Query.CommittedInstanceID();
            LocalPrim    = Query.CommittedPrimitiveIndex();
        }
    }
    else
    {
        RayQuery<RAY_FLAG_NONE> Query;
        Query.TraceRayInline(CwbvhNodes, RAY_FLAG_NONE, 0x01u, Desc);
        while (Query.Proceed())
        {
            if (Query.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
            {
                uint CInst = Query.CandidateInstanceID();
                uint CPrim = Query.CandidatePrimitiveIndex();
                GpuCwbvhTlasInstance128 Inst = TlasInstances[CInst];
                GpuCwbvhTriShading64 Shade   = CwbvhShading[Inst.BlasOffsets.z + CPrim];
                uint RawMat   = Shade.MaterialClusterPack.x & 0xFFFFu;
                uint FinalMat = ((Inst.InstanceFlags.x & kCwbvhInstanceFlagOverrideMaterial) != 0u)
                    ? Inst.InstanceFlags.y
                    : ((RawMat != 0u) ? RawMat : Inst.InstanceFlags.y);
                SurfelPbrMaterial CandMat = UnpackSurfelMaterial(Materials, FinalMat, MatCount);
                if ((CandMat.Flags & kSurfelMatFlagThinGlass) == 0u)
                {
                    Query.CommitNonOpaqueTriangleHit();
                }
            }
        }
        if (Query.CommittedStatus() == COMMITTED_TRIANGLE_HIT)
        {
            CommittedHit = true;
            CandT        = Query.CommittedRayT();
            Uv           = Query.CommittedTriangleBarycentrics();
            HitInstSlot  = Query.CommittedInstanceID();
            LocalPrim    = Query.CommittedPrimitiveIndex();
        }
    }

    if (!CommittedHit)
    {
        return Best;
    }

    GpuCwbvhTlasInstance128 Inst = TlasInstances[HitInstSlot];
    GpuCwbvhTriShading64 Shade   = CwbvhShading[Inst.BlasOffsets.z + LocalPrim];
    uint RawMat   = Shade.MaterialClusterPack.x & 0xFFFFu;
    uint FinalMat = ((Inst.InstanceFlags.x & kCwbvhInstanceFlagOverrideMaterial) != 0u)
        ? Inst.InstanceFlags.y
        : ((RawMat != 0u) ? RawMat : Inst.InstanceFlags.y);

    float  W0           = max(0.0, 1.0 - Uv.x - Uv.y);
    float3 LocalSmoothN = Shade.Normal0AndMeta.xyz * W0 + Shade.Normal1AndUvA.xyz * Uv.x + Shade.Normal2AndUvB.xyz * Uv.y;
    float3 LocalGeomN   = UnpackSurfelLocalOctNormal32(Shade.MaterialClusterPack.z);

    float3 WorldGeomN = float3(
        Inst.WorldToLocalRow0.x * LocalGeomN.x + Inst.WorldToLocalRow1.x * LocalGeomN.y + Inst.WorldToLocalRow2.x * LocalGeomN.z,
        Inst.WorldToLocalRow0.y * LocalGeomN.x + Inst.WorldToLocalRow1.y * LocalGeomN.y + Inst.WorldToLocalRow2.y * LocalGeomN.z,
        Inst.WorldToLocalRow0.z * LocalGeomN.x + Inst.WorldToLocalRow1.z * LocalGeomN.y + Inst.WorldToLocalRow2.z * LocalGeomN.z);
    float3 WorldSmoothN = float3(
        Inst.WorldToLocalRow0.x * LocalSmoothN.x + Inst.WorldToLocalRow1.x * LocalSmoothN.y + Inst.WorldToLocalRow2.x * LocalSmoothN.z,
        Inst.WorldToLocalRow0.y * LocalSmoothN.x + Inst.WorldToLocalRow1.y * LocalSmoothN.y + Inst.WorldToLocalRow2.y * LocalSmoothN.z,
        Inst.WorldToLocalRow0.z * LocalSmoothN.x + Inst.WorldToLocalRow1.z * LocalSmoothN.y + Inst.WorldToLocalRow2.z * LocalSmoothN.z);

    WorldGeomN   = (dot(WorldGeomN, WorldGeomN) > 1.0e-12) ? normalize(WorldGeomN) : float3(0.0, 0.0, 1.0);
    WorldSmoothN = (dot(WorldSmoothN, WorldSmoothN) > 1.0e-12) ? normalize(WorldSmoothN) : WorldGeomN;

    if (dot(WorldGeomN, Dir) > 0.0)
    {
        WorldGeomN   = -WorldGeomN;
        WorldSmoothN = -WorldSmoothN;
    }
    if (dot(WorldSmoothN, WorldGeomN) < 0.0)
    {
        WorldSmoothN = WorldGeomN;
    }

    Best.Hit         = true;
    Best.Distance    = CandT;
    Best.WorldPos    = Origin + Dir * CandT;
    Best.WorldNormal = WorldSmoothN;
    Best.GeomNormal  = WorldGeomN;
    Best.MatSlot     = FinalMat;
    Best.InstIdx     = Inst.InstanceFlags.z;
    return Best;
#else
    float3 SafeD = select(abs(Dir) > float3(1.0e-10), Dir, float3(1.0e-10));
    float3 InvD  = 1.0 / SafeD;

    uint  TlasStack[32];
    float TlasNear[32];
    int   Sp = 0;
    TlasStack[0] = 0u;
    TlasNear[0]  = TMin;

    [loop]
    while (Sp >= 0)
    {
        uint  NodeIdx = TlasStack[Sp];
        float EntryT  = TlasNear[Sp];
        Sp -= 1;
        if (EntryT >= Best.Distance || NodeIdx >= TlasNodeCount)
        {
            continue;
        }

        GpuCwbvhTlasNode32 Node = TlasNodes[NodeIdx];
        uint PrimCount = asuint(Node.BoundsMaxCount.w);
        uint LeftFirst = asuint(Node.BoundsMinLeftFirst.w);

        if (PrimCount == 0u)
        {
            uint LeftIdx  = LeftFirst;
            uint RightIdx = LeftFirst + 1u;
            float TL = 1.0e30, TR = 1.0e30;
            bool HitL = (LeftIdx < TlasNodeCount) &&
                CwbvhIntersectAabbSlab(Origin, InvD, TlasNodes[LeftIdx].BoundsMinLeftFirst.xyz, TlasNodes[LeftIdx].BoundsMaxCount.xyz, TMin, Best.Distance, TL);
            bool HitR = (RightIdx < TlasNodeCount) &&
                CwbvhIntersectAabbSlab(Origin, InvD, TlasNodes[RightIdx].BoundsMinLeftFirst.xyz, TlasNodes[RightIdx].BoundsMaxCount.xyz, TMin, Best.Distance, TR);

            if (HitL && HitR)
            {
                if (TL <= TR)
                {
                    if (Sp < 30) { TlasStack[++Sp] = RightIdx; TlasNear[Sp] = TR; }
                    if (Sp < 30) { TlasStack[++Sp] = LeftIdx;  TlasNear[Sp] = TL; }
                }
                else
                {
                    if (Sp < 30) { TlasStack[++Sp] = LeftIdx;  TlasNear[Sp] = TL; }
                    if (Sp < 30) { TlasStack[++Sp] = RightIdx; TlasNear[Sp] = TR; }
                }
            }
            else if (HitL && Sp < 31)
            {
                TlasStack[++Sp] = LeftIdx;
                TlasNear[Sp]    = TL;
            }
            else if (HitR && Sp < 31)
            {
                TlasStack[++Sp] = RightIdx;
                TlasNear[Sp]    = TR;
            }
        }
        else
        {
            for (uint P = 0u; P < PrimCount; ++P)
            {
                uint InstSlot = TlasPrimIndices[LeftFirst + P];
                GpuCwbvhTlasInstance128 Inst = TlasInstances[InstSlot];
                if ((Inst.InstanceFlags.x & kCwbvhInstanceFlagVisible) == 0u)
                {
                    continue;
                }
                if (SkipThinGlass && ((Inst.InstanceFlags.x & kCwbvhInstanceFlagCastShadows) == 0u))
                {
                    // Skip thin-glass instances when requested (thin glass has CastShadows=false or thin-glass material flag)
                    SurfelPbrMaterial OvMat = UnpackSurfelMaterial(Materials, Inst.InstanceFlags.y, MatCount);
                    if ((OvMat.Flags & kSurfelMatFlagThinGlass) != 0u)
                    {
                        continue;
                    }
                }

                float3 LocalO = float3(
                    dot(Inst.WorldToLocalRow0.xyz, Origin) + Inst.WorldToLocalRow0.w,
                    dot(Inst.WorldToLocalRow1.xyz, Origin) + Inst.WorldToLocalRow1.w,
                    dot(Inst.WorldToLocalRow2.xyz, Origin) + Inst.WorldToLocalRow2.w);
                float3 LocalD = float3(
                    dot(Inst.WorldToLocalRow0.xyz, Dir),
                    dot(Inst.WorldToLocalRow1.xyz, Dir),
                    dot(Inst.WorldToLocalRow2.xyz, Dir));

                float2 Uv;
                uint   LocalPrim;
                float3 LocalGeomN;
                float  CandT = Best.Distance;
                bool HitBlas = TraverseSingleBlasCwbvh8(
                    CwbvhNodes, CwbvhTris,
                    Inst.BlasOffsets.x, Inst.BlasOffsets.y,
                    LocalO, LocalD, TMin, CandT, false,
                    Uv, LocalPrim, LocalGeomN);

                if (HitBlas && CandT < Best.Distance)
                {
                    GpuCwbvhTriShading64 Shade = CwbvhShading[Inst.BlasOffsets.z + LocalPrim];
                    uint RawMat = Shade.MaterialClusterPack.x & 0xFFFFu;
                    uint FinalMat = ((Inst.InstanceFlags.x & kCwbvhInstanceFlagOverrideMaterial) != 0u)
                        ? Inst.InstanceFlags.y
                        : ((RawMat != 0u) ? RawMat : Inst.InstanceFlags.y);

                    if (SkipThinGlass)
                    {
                        SurfelPbrMaterial CandMat = UnpackSurfelMaterial(Materials, FinalMat, MatCount);
                        if ((CandMat.Flags & kSurfelMatFlagThinGlass) != 0u)
                        {
                            continue;
                        }
                    }

                    // Exact CWBVH8 barycentrics: E1 = v2-v0 (V), E2 = v1-v0 (U), W0 = 1 - U - V
                    float W0 = max(0.0, 1.0 - Uv.x - Uv.y);
                    float3 LocalSmoothN = Shade.Normal0AndMeta.xyz * W0 + Shade.Normal1AndUvA.xyz * Uv.x + Shade.Normal2AndUvB.xyz * Uv.y;

                    // Transform normals by transpose(WorldToLocal) (= inverse-transpose of LocalToWorld)
                    float3 WorldGeomN = float3(
                        Inst.WorldToLocalRow0.x * LocalGeomN.x + Inst.WorldToLocalRow1.x * LocalGeomN.y + Inst.WorldToLocalRow2.x * LocalGeomN.z,
                        Inst.WorldToLocalRow0.y * LocalGeomN.x + Inst.WorldToLocalRow1.y * LocalGeomN.y + Inst.WorldToLocalRow2.y * LocalGeomN.z,
                        Inst.WorldToLocalRow0.z * LocalGeomN.x + Inst.WorldToLocalRow1.z * LocalGeomN.y + Inst.WorldToLocalRow2.z * LocalGeomN.z);
                    float3 WorldSmoothN = float3(
                        Inst.WorldToLocalRow0.x * LocalSmoothN.x + Inst.WorldToLocalRow1.x * LocalSmoothN.y + Inst.WorldToLocalRow2.x * LocalSmoothN.z,
                        Inst.WorldToLocalRow0.y * LocalSmoothN.x + Inst.WorldToLocalRow1.y * LocalSmoothN.y + Inst.WorldToLocalRow2.y * LocalSmoothN.z,
                        Inst.WorldToLocalRow0.z * LocalSmoothN.x + Inst.WorldToLocalRow1.z * LocalSmoothN.y + Inst.WorldToLocalRow2.z * LocalSmoothN.z);

                    WorldGeomN   = (dot(WorldGeomN, WorldGeomN) > 1.0e-12) ? normalize(WorldGeomN) : float3(0.0, 0.0, 1.0);
                    WorldSmoothN = (dot(WorldSmoothN, WorldSmoothN) > 1.0e-12) ? normalize(WorldSmoothN) : WorldGeomN;

                    if (dot(WorldGeomN, Dir) > 0.0)
                    {
                        WorldGeomN   = -WorldGeomN;
                        WorldSmoothN = -WorldSmoothN;
                    }
                    if (dot(WorldSmoothN, WorldGeomN) < 0.0)
                    {
                        WorldSmoothN = WorldGeomN;
                    }

                    Best.Hit         = true;
                    Best.Distance    = CandT;
                    Best.WorldPos    = Origin + Dir * CandT;
                    Best.WorldNormal = WorldSmoothN;
                    Best.GeomNormal  = WorldGeomN;
                    Best.MatSlot     = FinalMat;
                    Best.InstIdx     = Inst.InstanceFlags.z;
                }
            }
        }
    }
    return Best;
#endif
}

struct SurfelShadowHit
{
    float3 Transmittance;
    float  FirstBlockerT;
};

SurfelShadowHit TraceSurfelShadowTransmittance(
    SurfelAccelSlotType                      CwbvhNodes,
    StructuredBuffer<float4>                 CwbvhTris,
    StructuredBuffer<GpuCwbvhTlasNode32>     TlasNodes,
    StructuredBuffer<GpuCwbvhTlasInstance128> TlasInstances,
    StructuredBuffer<uint>                   TlasPrimIndices,
    uint                                     TlasNodeCount,
    float3                                   Origin,
    float3                                   Dir,
    float                                    TMin,
    float                                    TMax,
    bool                                     HeroGlassAndClosest)
{
    SurfelShadowHit Out;
    Out.Transmittance = float3(1.0, 1.0, 1.0);
    Out.FirstBlockerT = -1.0;

    if (TlasNodeCount == 0u || TMax <= TMin)
    {
        return Out;
    }

#ifdef FRONTIER_USE_HW_RAY_QUERY
    RayDesc Desc;
    Desc.Origin    = Origin;
    Desc.Direction = Dir;
    Desc.TMin      = TMin;
    Desc.TMax      = TMax;

    float3 GlassTransmit = float3(1.0, 1.0, 1.0);
    uint   GlassHits     = 0u;

    if (!HeroGlassAndClosest)
    {
        RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> Query;
        Query.TraceRayInline(CwbvhNodes, RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH, 0x02u, Desc);
        while (Query.Proceed())
        {
            if (Query.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
            {
                GpuCwbvhTlasInstance128 Inst = TlasInstances[Query.CandidateInstanceID()];
                if ((Inst.InstanceFlags.x & kCwbvhInstanceThinGlassShadowBit) == 0u)
                {
                    Query.CommitNonOpaqueTriangleHit();
                }
            }
        }
        if (Query.CommittedStatus() == COMMITTED_TRIANGLE_HIT)
        {
            Out.Transmittance = float3(0.0, 0.0, 0.0);
            Out.FirstBlockerT = max(TMin, Query.CommittedRayT());
        }
        return Out;
    }

    // Closest opaque blocker (for accurate PCSS penumbra sizing) + up to 4 automotive crown-glass pane attenuations
    RayQuery<RAY_FLAG_NONE> Query;
    Query.TraceRayInline(CwbvhNodes, RAY_FLAG_NONE, 0x02u | 0x04u, Desc);
    while (Query.Proceed())
    {
        if (Query.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
        {
            GpuCwbvhTlasInstance128 Inst = TlasInstances[Query.CandidateInstanceID()];
            if ((Inst.InstanceFlags.x & kCwbvhInstanceThinGlassShadowBit) != 0u)
            {
                if (GlassHits < 4u)
                {
                    GlassTransmit *= float3(0.72, 0.77, 0.81) * 0.88;
                    GlassHits     += 1u;
                }
            }
            else
            {
                Query.CommitNonOpaqueTriangleHit();
            }
        }
    }
    if (Query.CommittedStatus() == COMMITTED_TRIANGLE_HIT)
    {
        Out.Transmittance = float3(0.0, 0.0, 0.0);
        Out.FirstBlockerT = max(TMin, Query.CommittedRayT());
    }
    else if (GlassHits > 0u)
    {
        Out.Transmittance = GlassTransmit;
    }
    return Out;
#else
    float3 SafeD = select(abs(Dir) > float3(1.0e-10), Dir, float3(1.0e-10));
    float3 InvD  = 1.0 / SafeD;

    uint   TlasStack[16];
    float  TlasNear[16];
    int    Sp            = 0;
    float  ClosestMaxT   = TMax;
    float3 GlassTransmit = float3(1.0, 1.0, 1.0);
    uint   GlassHits     = 0u;
    bool   HitOpaque     = false;
    TlasStack[0] = 0u;
    TlasNear[0]  = TMin;

    [loop]
    while (Sp >= 0)
    {
        uint  NodeIdx   = TlasStack[Sp];
        float EntryT    = TlasNear[Sp];
        Sp -= 1;
        float PruneMaxT = HitOpaque ? min(ClosestMaxT, 0.40) : ClosestMaxT;
        if (EntryT >= PruneMaxT || NodeIdx >= TlasNodeCount)
        {
            continue;
        }

        GpuCwbvhTlasNode32 Node = TlasNodes[NodeIdx];
        uint PrimCount = asuint(Node.BoundsMaxCount.w);
        uint LeftFirst = asuint(Node.BoundsMinLeftFirst.w);

        if (PrimCount == 0u)
        {
            uint LeftIdx  = LeftFirst;
            uint RightIdx = LeftFirst + 1u;
            float TL = 1.0e30, TR = 1.0e30;
            bool HitL = (LeftIdx < TlasNodeCount) &&
                CwbvhIntersectAabbSlab(Origin, InvD, TlasNodes[LeftIdx].BoundsMinLeftFirst.xyz, TlasNodes[LeftIdx].BoundsMaxCount.xyz, TMin, PruneMaxT, TL);
            bool HitR = (RightIdx < TlasNodeCount) &&
                CwbvhIntersectAabbSlab(Origin, InvD, TlasNodes[RightIdx].BoundsMinLeftFirst.xyz, TlasNodes[RightIdx].BoundsMaxCount.xyz, TMin, PruneMaxT, TR);

            if (HitL && HitR)
            {
                if (TL <= TR)
                {
                    if (Sp < 14) { TlasStack[++Sp] = RightIdx; TlasNear[Sp] = TR; }
                    if (Sp < 14) { TlasStack[++Sp] = LeftIdx;  TlasNear[Sp] = TL; }
                }
                else
                {
                    if (Sp < 14) { TlasStack[++Sp] = LeftIdx;  TlasNear[Sp] = TL; }
                    if (Sp < 14) { TlasStack[++Sp] = RightIdx; TlasNear[Sp] = TR; }
                }
            }
            else if (HitL && Sp < 15) { TlasStack[++Sp] = LeftIdx;  TlasNear[Sp] = TL; }
            else if (HitR && Sp < 15) { TlasStack[++Sp] = RightIdx; TlasNear[Sp] = TR; }
        }
        else
        {
            for (uint P = 0u; P < PrimCount; ++P)
            {
                uint InstSlot        = TlasPrimIndices[LeftFirst + P];
                GpuCwbvhTlasInstance128 Inst = TlasInstances[InstSlot];
                uint InstanceBitmask = Inst.InstanceFlags.x;
                uint ShadowMask      = HeroGlassAndClosest
                    ? (kCwbvhInstanceFlagCastShadows | kCwbvhInstanceThinGlassShadowBit)
                    : kCwbvhInstanceFlagCastShadows;
                if ((InstanceBitmask & kCwbvhInstanceFlagVisible) == 0u || (InstanceBitmask & ShadowMask) == 0u)
                {
                    continue;
                }
                bool ForceGlass = HeroGlassAndClosest && ((InstanceBitmask & kCwbvhInstanceThinGlassShadowBit) != 0u);
                if (HitOpaque && ForceGlass)
                {
                    continue;
                }

                float3 LocalO = float3(
                    dot(Inst.WorldToLocalRow0.xyz, Origin) + Inst.WorldToLocalRow0.w,
                    dot(Inst.WorldToLocalRow1.xyz, Origin) + Inst.WorldToLocalRow1.w,
                    dot(Inst.WorldToLocalRow2.xyz, Origin) + Inst.WorldToLocalRow2.w);
                float3 LocalD = float3(
                    dot(Inst.WorldToLocalRow0.xyz, Dir),
                    dot(Inst.WorldToLocalRow1.xyz, Dir),
                    dot(Inst.WorldToLocalRow2.xyz, Dir));

                float HitT = HitOpaque ? min(ClosestMaxT, 0.40) : ClosestMaxT;
                if (IntersectBlasShadowTransmittanceCwbvh8(
                        CwbvhNodes, CwbvhTris,
                        Inst.BlasOffsets.x, Inst.BlasOffsets.y,
                        LocalO, LocalD, TMin, ForceGlass, HeroGlassAndClosest, HitT,
                        GlassTransmit, GlassHits))
                {
                    ClosestMaxT = min(ClosestMaxT, HitT);
                    HitOpaque   = true;
                    if (!HeroGlassAndClosest || ClosestMaxT <= 0.40)
                    {
                        Out.Transmittance = float3(0.0, 0.0, 0.0);
                        Out.FirstBlockerT = max(TMin, ClosestMaxT);
                        return Out;
                    }
                }
            }
        }
    }

    if (HitOpaque)
    {
        Out.Transmittance = float3(0.0, 0.0, 0.0);
        Out.FirstBlockerT = max(TMin, ClosestMaxT);
    }
    else if (GlassHits > 0u)
    {
        Out.Transmittance = GlassTransmit;
    }
    return Out;
#endif
}

// Fast AnyHit-only shadow query for diffuse surfel NEE integration (zero PCSS blocker/glass overhead!)
bool TraceSurfelShadowOccludedFast(
    SurfelAccelSlotType                      CwbvhNodes,
    StructuredBuffer<float4>                 CwbvhTris,
    StructuredBuffer<GpuCwbvhTlasNode32>     TlasNodes,
    StructuredBuffer<GpuCwbvhTlasInstance128> TlasInstances,
    StructuredBuffer<uint>                   TlasPrimIndices,
    uint                                     TlasNodeCount,
    float3                                   Origin,
    float3                                   Dir,
    float                                    TMin,
    float                                    TMax)
{
    if (TlasNodeCount == 0u || TMax <= TMin)
    {
        return false;
    }

#ifdef FRONTIER_USE_HW_RAY_QUERY
    RayDesc Desc;
    Desc.Origin    = Origin;
    Desc.Direction = Dir;
    Desc.TMin      = TMin;
    Desc.TMax      = TMax;

    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> Query;
    Query.TraceRayInline(CwbvhNodes, RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH, 0x02u, Desc);
    while (Query.Proceed())
    {
        if (Query.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
        {
            GpuCwbvhTlasInstance128 Inst = TlasInstances[Query.CandidateInstanceID()];
            if ((Inst.InstanceFlags.x & kCwbvhInstanceThinGlassShadowBit) == 0u)
            {
                Query.CommitNonOpaqueTriangleHit();
            }
        }
    }
    return (Query.CommittedStatus() == COMMITTED_TRIANGLE_HIT);
#else
    float3 SafeD = select(abs(Dir) > float3(1.0e-10), Dir, float3(1.0e-10));
    float3 InvD  = 1.0 / SafeD;

    uint  TlasStack[32];
    float TlasNear[32];
    int   Sp = 0;
    TlasStack[0] = 0u;
    TlasNear[0]  = TMin;

    [loop]
    while (Sp >= 0)
    {
        uint  NodeIdx = TlasStack[Sp];
        float EntryT  = TlasNear[Sp];
        Sp -= 1;
        if (EntryT >= TMax || NodeIdx >= TlasNodeCount) continue;

        GpuCwbvhTlasNode32 Node = TlasNodes[NodeIdx];
        uint PrimCount = asuint(Node.BoundsMaxCount.w);
        uint LeftFirst = asuint(Node.BoundsMinLeftFirst.w);

        if (PrimCount == 0u)
        {
            uint LeftIdx = LeftFirst, RightIdx = LeftFirst + 1u;
            float TL = 1.0e30, TR = 1.0e30;
            bool HitL = (LeftIdx < TlasNodeCount) &&
                CwbvhIntersectAabbSlab(Origin, InvD, TlasNodes[LeftIdx].BoundsMinLeftFirst.xyz, TlasNodes[LeftIdx].BoundsMaxCount.xyz, TMin, TMax, TL);
            bool HitR = (RightIdx < TlasNodeCount) &&
                CwbvhIntersectAabbSlab(Origin, InvD, TlasNodes[RightIdx].BoundsMinLeftFirst.xyz, TlasNodes[RightIdx].BoundsMaxCount.xyz, TMin, TMax, TR);
            if (HitL && HitR)
            {
                if (TL <= TR)
                {
                    if (Sp < 30) { TlasStack[++Sp] = RightIdx; TlasNear[Sp] = TR; }
                    if (Sp < 30) { TlasStack[++Sp] = LeftIdx;  TlasNear[Sp] = TL; }
                }
                else
                {
                    if (Sp < 30) { TlasStack[++Sp] = LeftIdx;  TlasNear[Sp] = TL; }
                    if (Sp < 30) { TlasStack[++Sp] = RightIdx; TlasNear[Sp] = TR; }
                }
            }
            else if (HitL && Sp < 31) { TlasStack[++Sp] = LeftIdx;  TlasNear[Sp] = TL; }
            else if (HitR && Sp < 31) { TlasStack[++Sp] = RightIdx; TlasNear[Sp] = TR; }
        }
        else
        {
            for (uint P = 0u; P < PrimCount; ++P)
            {
                GpuCwbvhTlasInstance128 Inst = TlasInstances[TlasPrimIndices[LeftFirst + P]];
                if ((Inst.InstanceFlags.x & (kCwbvhInstanceFlagVisible | kCwbvhInstanceFlagCastShadows)) !=
                    (kCwbvhInstanceFlagVisible | kCwbvhInstanceFlagCastShadows))
                {
                    continue;
                }
                float3 LocalO = float3(
                    dot(Inst.WorldToLocalRow0.xyz, Origin) + Inst.WorldToLocalRow0.w,
                    dot(Inst.WorldToLocalRow1.xyz, Origin) + Inst.WorldToLocalRow1.w,
                    dot(Inst.WorldToLocalRow2.xyz, Origin) + Inst.WorldToLocalRow2.w);
                float3 LocalD = float3(
                    dot(Inst.WorldToLocalRow0.xyz, Dir),
                    dot(Inst.WorldToLocalRow1.xyz, Dir),
                    dot(Inst.WorldToLocalRow2.xyz, Dir));

                float2 Uv;
                uint   Prim;
                float3 Gn;
                float  HitT = TMax;
                if (TraverseSingleBlasCwbvh8(CwbvhNodes, CwbvhTris, Inst.BlasOffsets.x, Inst.BlasOffsets.y, LocalO, LocalD, TMin, HitT, true, Uv, Prim, Gn))
                {
                    return true;
                }
            }
        }
    }
    return false;
#endif
}

//------------------------------------------------------------------------------------------------------------------------
//                           TOROIDAL CLIPMAP 3D SURFEL SH1 CLOUD EVALUATOR (1:1 HTML PORT)
//------------------------------------------------------------------------------------------------------------------------

struct SurfelGatherResult
{
    float3 Irradiance;     // Multi-bounce indirect directional SH1 irradiance
    float3 TotalRadiosity; // Pre-integrated shadowed direct + indirect outgoing radiance
    float3 ShL0;           // Normalized linear SH1 L0 band (reused for zero-cost rough specular!)
    float3 ShL1x;          // Normalized linear SH1 L1x band
    float3 ShL1y;          // Normalized linear SH1 L1y band
    float3 ShL1z;          // Normalized linear SH1 L1z band
    float  Coverage;
    uint   ActiveCount;
    float3 DiscVisColor;
};

// Jimenez SIGGRAPH 2016 GTAO multi-bounce colored AO approximation
float3 SurfelGtaoMultiBounce(float Visibility, float3 Albedo)
{
    float3 A =  2.0404 * Albedo - 0.3324;
    float3 B = -4.7951 * Albedo + 0.6417;
    float3 C =  2.7552 * Albedo + 0.6903;
    float  X = saturate(Visibility);
    return saturate(max(float3(X), ((X * A + B) * X + C) * X));
}

// Lagarde/Jimenez specular occlusion derived from diffuse AO & roughness
float SurfelSpecularOcclusion(float NDotV, float Ao, float Roughness)
{
    return saturate(pow(max(0.0, NDotV + Ao), exp2(-16.0 * Roughness - 1.0)) - 1.0 + Ao);
}

// Spherical-cap bent-normal cone visibility for unshadowed Tier-2 Pods & Tier-3 Static Clipmap
float EvaluateBentNormalConeVisibility(float3 ShadeN, float3 BentN, float Ao, float PromotedShare)
{
    float Share = saturate(PromotedShare);
    if (Share <= 1.0e-3)
    {
        return 1.0;
    }
    float CosAlign = saturate(dot(ShadeN, BentN));
    float ConeVis  = saturate(Ao * (0.45 + 0.55 * CosAlign));
    return lerp(1.0, lerp(0.28, 1.0, ConeVis), Share * 0.85);
}

float ReconstructGeomericsSh1Channel(float L0, float3 L1, float3 N)
{
    if (L0 <= 1.0e-6) return 0.0;
    float R1Len = length(L1);
    if (R1Len <= 1.0e-6) return L0;
    float3 R1Dir = L1 / R1Len;
    float  Q     = 0.5 * (1.0 + dot(R1Dir, N));
    float  Ratio = clamp(R1Len / L0, 0.0, 0.985);
    float  P     = 1.0 + 2.0 * Ratio;
    float  A     = (1.0 - Ratio) / (1.0 + Ratio);
    return L0 * (A + (1.0 - A) * (P + 1.0) * pow(saturate(Q), P));
}

float3 ReconstructSurfelDirectionalIrradiance(float3 L0, float3 L1x, float3 L1y, float3 L1z, float3 N)
{
    float3 Rx = float3(L1x.x, L1y.x, L1z.x);
    float3 Rg = float3(L1x.y, L1y.y, L1z.y);
    float3 Rb = float3(L1x.z, L1y.z, L1z.z);
    return float3(
        ReconstructGeomericsSh1Channel(L0.x, Rx, N),
        ReconstructGeomericsSh1Channel(L0.y, Rg, N),
        ReconstructGeomericsSh1Channel(L0.z, Rb, N));
}

float3 SurfelLodLevelColor(uint Level)
{
    float H = saturate(float(Level) / 7.0) * 0.80;
    float R = abs(H * 6.0 - 3.0) - 1.0;
    float G = 2.0 - abs(H * 6.0 - 2.0);
    float B = 2.0 - abs(H * 6.0 - 4.0);
    return clamp(float3(R, G, B), float3(0.10), float3(1.0));
}

float3 SurfelPaletteColor(uint Id)
{
    float H = frac(float(SurfelPcgHash(Id)) * (1.0 / 4294967296.0));
    float R = abs(H * 6.0 - 3.0) - 1.0;
    float G = 2.0 - abs(H * 6.0 - 2.0);
    float B = 2.0 - abs(H * 6.0 - 4.0);
    return clamp(float3(R, G, B), float3(0.18), float3(1.0));
}

struct SurfelClipmapCellRef
{
    uint CellIdx;
    int  Level;
    int3 Cell;
};

SurfelClipmapCellRef LocateSurfelClipmapCell(GpuSurfelGiFrameUniforms U, float3 P)
{
    SurfelClipmapCellRef Ref;
    Ref.CellIdx = 0u;
    Ref.Level   = -1;
    Ref.Cell    = int3(0, 0, 0);
    float InvCell = U.ClipmapMeta.y;
    for (int L = 0; L < kSurfelClipmapLevels; ++L)
    {
        int3 C   = int3(floor(P * InvCell));
        int3 Rel = C - U.ClipmapOrigin[L].xyz;
        if (all(Rel >= int3(0, 0, 0)) && all(Rel < int3(kSurfelClipmapRes, kSurfelClipmapRes, kSurfelClipmapRes)))
        {
            int3 Phys = C & int3(kSurfelClipmapMask, kSurfelClipmapMask, kSurfelClipmapMask);
            Ref.CellIdx = uint(L) * kSurfelCellsPerLevel + uint((Phys.z * kSurfelClipmapRes + Phys.y) * kSurfelClipmapRes + Phys.x);
            Ref.Level   = L;
            Ref.Cell    = C;
            return Ref;
        }
        InvCell *= 0.5;
    }
    return Ref;
}

// P2: Hemispherical Octahedral 4x4 Radial Depth Atlas index [0..15] from local (T, B, N) coords
uint SurfelLocalToCell4x4(float3 L)
{
    float  L1  = abs(L.x) + abs(L.y) + max(0.0, L.z);
    float2 Oct = (L.xy / max(L1, 1.0e-5)) * 0.5 + 0.5;
    return min(3u, uint(saturate(Oct.y) * 4.0)) * 4u + min(3u, uint(saturate(Oct.x) * 4.0));
}

uint SurfelHemiDirToCell4x4(float3 Dir, float3 SNorm)
{
    float3 T, B;
    SurfelBuildOrthonormalBasis(SNorm, T, B);
    return SurfelLocalToCell4x4(float3(dot(Dir, T), dot(Dir, B), max(0.0, dot(Dir, SNorm))));
}

// P2: 4-Moment Chebyshev/MSM4 Visibility Bound from 4x4 Radial Depth Atlas (eliminates wall/corner light leaks!)
float EvaluateSurfelMsm4Visibility(float4 M, float Dist, float RawRad)
{
    float Z = saturate((Dist - RawRad * 0.14) / max(RawRad * 6.0, 2.5));
    if (Z <= M.x || M.x <= 1.0e-4) return 1.0;
    float D2 = Z - M.x;
    float V2 = max(M.y - M.x * M.x, 3.0e-4);
    float D4 = max(0.0, Z * Z - M.y);
    float V4 = max(M.w - M.y * M.y, 1.5e-4);
    return lerp(0.08, 1.0, smoothstep(0.16, 1.0, min(V2 / (V2 + D2 * D2), V4 / (V4 + D4 * D4))));
}

#ifdef SURFEL_DEPTH_ATLAS_RW
typedef RWStructuredBuffer<float4> SurfelDepthAtlasBufferType;
#else
typedef StructuredBuffer<float4>   SurfelDepthAtlasBufferType;
#endif

SurfelGatherResult EvaluateWorldSurfelGi(
    GpuSurfelGiFrameUniforms     U,
    StructuredBuffer<float4>     SurfelGeometry,
    StructuredBuffer<uint>       SurfelGrid,
    StructuredBuffer<float4>     SurfelIrrRead,
    SurfelDepthAtlasBufferType   SurfelDepthAtlas,
    float3                       P,
    float3                       ShadingN,
    float3                       GeomN,
    uint                         ReceiverInst,
    bool                         ComputeDiscVis,
    bool                         CheckRadialDepth = true)
{
    uint HeaderWords = U.GridAndVisMeta.x;
    float3 QueryP    = P + GeomN * 0.010;

    // Linear SH1 accumulation + single Geomerics SH1 evaluation after the loop (6x-8x less bandwidth & ALU!)
    float3 AccL0        = float3(0.0);
    float3 AccL1x       = float3(0.0);
    float3 AccL1y       = float3(0.0);
    float3 AccL1z       = float3(0.0);
    float3 AccTotRad    = float3(0.0);
    float  AccWeight    = 0.0;
    uint   HitCount     = 0u;
    // Grazing fallback accumulator (used ONLY when zero strictly-coplanar surfels cover a thin/curved edge -> zero corner bleed + 0% miss!)
    float3 FbL0         = float3(0.0);
    float3 FbTotRad     = float3(0.0);
    float  FbWeight     = 0.0;
    uint   FbCount      = 0u;
    float  BestDiscDist = 1.0e9;
    float3 BestDiscCol  = float3(0.0);

    SurfelClipmapCellRef CRef = LocateSurfelClipmapCell(U, QueryP);
    if (CRef.Level >= 0 && HeaderWords > 0u)
    {
        uint Start    = SurfelGrid[CRef.CellIdx * 2u + 0u];
        uint RawCount = SurfelGrid[CRef.CellIdx * 2u + 1u];

        for (uint I = 0u; I < RawCount; ++I)
        {
            uint   SIdx  = SurfelGrid[HeaderWords + Start + I];
            uint   GBase = SIdx * 3u;

            // Deferred load 1: G0 (16 B) — reject ~75% of out-of-radius surfels before loading G1/G2/Irr!
            float4 G0     = SurfelGeometry[GBase + 0u];
            float  RawRad = G0.w;
            if (RawRad <= 0.0) continue;
            float  SRad   = RawRad * 1.10;
            float3 Delta  = P - G0.xyz;
            float  DistSq = dot(Delta, Delta);
            if (DistSq >= SRad * SRad) continue;

            // Deferred load 2: G1 (16 B) — strict coplanar gate blocks 90-deg corner bleed (e.g. taillight -> spoiler/trunk)
            float4 G1     = SurfelGeometry[GBase + 1u];
            float3 SNorm  = G1.xyz;
            float  NAlign = dot(GeomN, SNorm);
            if (NAlign <= -0.28) continue;

            float DNormRec = dot(Delta, GeomN);
            float DNormSrf = dot(Delta, SNorm);
            bool  StrictOk = (NAlign > 0.08) && (DNormSrf >= -0.28 * SRad) && (DNormRec <= 0.30 * SRad);
            if (!StrictOk && (AccWeight > 1.0e-4 || DNormSrf < -0.36 * SRad || DNormRec > 0.38 * SRad)) continue;

            float NormDist  = max(abs(DNormRec), abs(DNormSrf));
            float TanDistSq = max(0.0, DistSq - DNormSrf * DNormSrf);
            float NormSc    = NormDist * (StrictOk ? 2.85 : 2.45);
            float UEllipSq  = (TanDistSq + NormSc * NormSc) / max(1.0e-5, SRad * SRad);
            if (UEllipSq >= 1.0) continue;

            float UEllip = sqrt(UEllipSq);
            float OneMU  = 1.0 - UEllip;
            float WEllip = (OneMU * OneMU) * (1.0 + 2.0 * UEllip);
            float WNorm  = StrictOk ? smoothstep(0.08, 0.55, NAlign) : smoothstep(-0.28, 0.35, NAlign);
            float WPre   = WEllip * WNorm;
            if (WPre <= 1.0e-5) continue;

            // Deferred load 3: G2 (meta/instance) & SH1 Irradiance rows ONLY for contributing surfels
            float4 G2    = SurfelGeometry[GBase + 2u];
            uint   MetaW = asuint(G2.w);
            uint   SInst = MetaW >> 16u;
            float  WInst = (SInst == ReceiverInst) ? 1.0 : 0.20;

            // P2 4x4 Radial Depth Atlas visibility test (blocks light leaks across thin walls & 90-deg dividers!)
            float RadialVis = 1.0;
            if (CheckRadialDepth && DistSq > (RawRad * 0.35) * (RawRad * 0.35) && abs(DNormSrf) > RawRad * 0.04)
            {
                float Dist  = sqrt(DistSq);
                uint  Cell4 = SurfelHemiDirToCell4x4(Delta / max(Dist, 1.0e-5), SNorm);
                RadialVis   = EvaluateSurfelMsm4Visibility(SurfelDepthAtlas[SIdx * 16u + Cell4], Dist, RawRad);
            }

            float WBase = WPre * WInst * RadialVis;
            if (WBase <= 1.0e-5) continue;

            uint   IBase = SIdx * 4u;
            float4 Row0  = SurfelIrrRead[IBase + 0u];
            float4 Row1  = SurfelIrrRead[IBase + 1u];
            float4 Row2  = SurfelIrrRead[IBase + 2u];
            float4 Row3  = SurfelIrrRead[IBase + 3u];

            if (StrictOk)
            {
                // P1 Age/Confidence weighting: converged surfels lead smoothly while fresh surfels still cover zero-miss
                float W    = WBase * min(1.0, 0.28 + Row0.w * 0.09);
                AccL0     += Row0.xyz * W;
                AccL1x    += Row1.xyz * W;
                AccL1y    += Row2.xyz * W;
                AccL1z    += Row3.xyz * W;
                AccTotRad += float3(Row1.w, Row2.w, Row3.w) * W;
                AccWeight += W;
                HitCount  += 1u;
            }
            else
            {
                FbL0     += Row0.xyz * WBase;
                FbTotRad += float3(Row1.w, Row2.w, Row3.w) * WBase;
                FbWeight += WBase;
                FbCount  += 1u;
            }

            if (ComputeDiscVis)
            {
                float TanDist    = sqrt(TanDistSq);
                float DiscR      = max(0.03, RawRad * 0.52);
                float NormMetric = TanDist / DiscR + NormDist * 5.0 + (StrictOk ? 0.0 : 10.0);
                if (NormMetric < BestDiscDist)
                {
                    BestDiscDist = NormMetric;
                    bool   LodVis = (U.ViewportAndFrame.w == 8u) || (U.DebugAndGtaoMeta.x == 37u);
                    float  Ring   = StrictOk ? (smoothstep(0.80, 0.94, TanDist / DiscR) * (1.0 - smoothstep(0.95, 1.06, TanDist / DiscR))) : 0.0;
                    uint   LodLvl = (MetaW >> 12u) & 0xFu;
                    float3 Tint   = LodVis ? SurfelLodLevelColor(LodLvl) : SurfelPaletteColor(SIdx);
                    float3 RadLv  = LodVis ? float3(0.55) : max(float3(0.14), float3(Row1.w, Row2.w, Row3.w) * 1.15 + Row0.xyz * 0.38);
                    float3 LitD   = RadLv * lerp(float3(1.0), Tint, LodVis ? 0.85 : 0.48);
                    BestDiscCol   = lerp(LitD, Tint * 1.55, Ring * 0.88);
                }
            }
        }
    }

    if (AccWeight <= 1.0e-4 && FbWeight > 1.0e-4)
    {
        AccL0     = FbL0;
        AccTotRad = FbTotRad;
        AccWeight = FbWeight;
        HitCount  = FbCount;
    }

    SurfelGatherResult Res;
    float3 SkyRad      = EvaluateSurfelSkyEnvironment(U, ShadingN);
    float3 SkyFallback = SkyRad * kSurfelPi;
    if (AccWeight > 1.0e-4)
    {
        float  InvW    = 1.0 / AccWeight;
        float3 NormL0  = AccL0  * InvW;
        float3 NormL1x = AccL1x * InvW;
        float3 NormL1y = AccL1y * InvW;
        float3 NormL1z = AccL1z * InvW;
        float3 SurfIrr = ReconstructSurfelDirectionalIrradiance(NormL0, NormL1x, NormL1y, NormL1z, ShadingN);
        float3 SurfTot = AccTotRad * InvW;
        float  Conf    = saturate(AccWeight / 0.03);

        Res.Irradiance     = lerp(SkyFallback, SurfIrr, Conf);
        Res.TotalRadiosity = lerp(SkyRad,      SurfTot, Conf);
        Res.ShL0           = lerp(SkyFallback, NormL0,  Conf);
        Res.ShL1x          = NormL1x * Conf;
        Res.ShL1y          = NormL1y * Conf;
        Res.ShL1z          = NormL1z * Conf;
    }
    else
    {
        Res.Irradiance     = SkyFallback;
        Res.TotalRadiosity = SkyRad;
        Res.ShL0           = SkyFallback;
        Res.ShL1x          = float3(0.0);
        Res.ShL1y          = float3(0.0);
        Res.ShL1z          = float3(0.0);
    }
    Res.Coverage     = AccWeight;
    Res.ActiveCount  = HitCount;
    Res.DiscVisColor = (BestDiscDist < 1.15) ? BestDiscCol : (Res.TotalRadiosity * 0.45);
    return Res;
}

//------------------------------------------------------------------------------------------------------------------------
//                           UNIFIED LUMINAIRE EVALUATION + KARIS AREA GGX + AGX TONEMAP
//------------------------------------------------------------------------------------------------------------------------

// Frontier PhotometricGridStride layout: [Horizontal(0..31) * 128 + Vertical(0..127)]
float SampleSurfelIesCandela(StructuredBuffer<float> IesProfiles, uint IesCount, uint ProfileId, float ThetaRad, float PhiRad)
{
    if (IesCount == 0u) return 1.0;
    uint SafeProf = min(ProfileId, IesCount - 1u);
    uint Base     = SafeProf * 4096u;
    float Ft      = saturate(ThetaRad * kSurfelInvPi) * 127.0;
    float Fp      = frac(PhiRad / kSurfelTau) * 32.0;
    uint  T0      = min(127u, uint(floor(Ft)));
    uint  T1      = min(127u, T0 + 1u);
    uint  P0      = uint(floor(Fp)) & 31u;
    uint  P1      = (P0 + 1u) & 31u;
    float Wt      = Ft - float(T0);
    float Wp      = Fp - floor(Fp);

    float C00 = IesProfiles[Base + P0 * 128u + T0];
    float C10 = IesProfiles[Base + P1 * 128u + T0];
    float C01 = IesProfiles[Base + P0 * 128u + T1];
    float C11 = IesProfiles[Base + P1 * 128u + T1];
    return lerp(lerp(C00, C10, Wp), lerp(C01, C11, Wp), Wt);
}

float3 SurfelClippedEdgeFormFactor(float3 A, float3 B)
{
    float3 CrossProduct  = cross(A, B - A);
    float  SineSquared   = dot(CrossProduct, CrossProduct);
    float  CosineAngle   = dot(A, B);
    float  SineMagnitude = sqrt(max(1.0e-30, SineSquared));
    float  SeriesFactor  = 1.0 + SineSquared * ((1.0 / 6.0) + SineSquared * (3.0 / 40.0));
    float  ExactFactor   = (SineSquared > 1.0e-20) ? (atan2(SineMagnitude, CosineAngle) / SineMagnitude) : 0.0;
    float  EdgeScale     = (CosineAngle >= 0.0 && SineSquared < 1.0e-3) ? SeriesFactor : ExactFactor;
    return CrossProduct * EdgeScale;
}

void SurfelStreamClipEdge(
    float3       VA,
    float        DA,
    float3       VB,
    float        DB,
    inout float3 FirstDir,
    inout float3 PrevDir,
    inout float3 VecSum,
    inout uint   EmitCount)
{
    if (DA >= 0.0)
    {
        float3 CurDir = VA * rsqrt(max(1.0e-12, dot(VA, VA)));
        if (EmitCount == 0u) FirstDir = CurDir;
        else                 VecSum  += SurfelClippedEdgeFormFactor(PrevDir, CurDir);
        PrevDir    = CurDir;
        EmitCount += 1u;
    }
    if ((DA >= 0.0) != (DB >= 0.0))
    {
        float  T      = DA / (DA - DB);
        float3 HitV   = lerp(VA, VB, T);
        float3 HitDir = HitV * rsqrt(max(1.0e-12, dot(HitV, HitV)));
        if (EmitCount == 0u) FirstDir = HitDir;
        else                 VecSum  += SurfelClippedEdgeFormFactor(PrevDir, HitDir);
        PrevDir    = HitDir;
        EmitCount += 1u;
    }
}

// Zero-array streaming Lambertian polygon form-factor integration (0 bytes Private scratch memory)
float3 EvaluateSurfelAreaQuadIrradianceFast(float3 P, float3 N, GpuSurfelLuminaire64 Lum, float3 EmitN)
{
    float3 AxisU      = Lum.AxisUAndParamU.xyz;
    float3 AxisV      = Lum.AxisVAndParamV.xyz;
    float3 Center     = Lum.CenterAndCategory.xyz;
    float3 ToCenter   = Center - P;
    float  FacingDot  = dot(-ToCenter, EmitN);
    if (Lum.RadianceAndExtra.w < 0.5 && FacingDot <= 0.0)
    {
        return float3(0.0);
    }

    float3 P0 = (ToCenter - AxisU) - AxisV;
    float3 P1 = (ToCenter + AxisU) - AxisV;
    float3 P2 = (ToCenter + AxisU) + AxisV;
    float3 P3 = (ToCenter - AxisU) + AxisV;

    float D0 = dot(P0, N);
    float D1 = dot(P1, N);
    float D2 = dot(P2, N);
    float D3 = dot(P3, N);

    if (D0 <= 0.0 && D1 <= 0.0 && D2 <= 0.0 && D3 <= 0.0)
    {
        return float3(0.0);
    }

    float3 VecSum    = float3(0.0);
    float3 FirstDir  = float3(0.0);
    float3 PrevDir   = float3(0.0);
    uint   EmitCount = 0u;

    [loop]
    for (uint EdgeIdx = 0u; EdgeIdx < 4u; ++EdgeIdx)
    {
        float3 VA = (EdgeIdx == 0u) ? P0 : ((EdgeIdx == 1u) ? P1 : ((EdgeIdx == 2u) ? P2 : P3));
        float  DA = (EdgeIdx == 0u) ? D0 : ((EdgeIdx == 1u) ? D1 : ((EdgeIdx == 2u) ? D2 : D3));
        float3 VB = (EdgeIdx == 0u) ? P1 : ((EdgeIdx == 1u) ? P2 : ((EdgeIdx == 2u) ? P3 : P0));
        float  DB = (EdgeIdx == 0u) ? D1 : ((EdgeIdx == 1u) ? D2 : ((EdgeIdx == 2u) ? D3 : D0));
        SurfelStreamClipEdge(VA, DA, VB, DB, FirstDir, PrevDir, VecSum, EmitCount);
    }

    if (EmitCount < 3u)
    {
        return float3(0.0);
    }
    VecSum += SurfelClippedEdgeFormFactor(PrevDir, FirstDir);

    float OrientSign = (FacingDot >= 0.0) ? -1.0 : 1.0;
    float HalfForm   = max(0.0, dot(VecSum, N) * OrientSign * 0.5);
    return Lum.RadianceAndExtra.xyz * HalfForm;
}

float3 EvaluateSurfelAreaQuadIrradiance(float3 P, float3 N, GpuSurfelLuminaire64 Lum)
{
    float3 EmitN = normalize(cross(Lum.AxisUAndParamU.xyz, Lum.AxisVAndParamV.xyz));
    return EvaluateSurfelAreaQuadIrradianceFast(P, N, Lum, EmitN);
}

// Lean diffuse-only luminaire irradiance evaluator (used by SurfelRadiosity)
[noinline]
float3 EvaluateSurfelLuminaireDiffuse(
    GpuSurfelLuminaire64    Lum,
    StructuredBuffer<float> IesProfiles,
    uint                    IesCount,
    float3                  P,
    float3                  N)
{
    uint Category = uint(Lum.CenterAndCategory.w + 0.5);
    if (Category == 0u) // AreaQuad
    {
        float3 AxisU    = Lum.AxisUAndParamU.xyz;
        float3 AxisV    = Lum.AxisVAndParamV.xyz;
        float  HalfW    = Lum.AxisUAndParamU.w;
        float  HalfH    = Lum.AxisVAndParamV.w;
        float3 ToCenter = Lum.CenterAndCategory.xyz - P;
        if (dot(ToCenter, N) + (HalfW + HalfH) <= 0.0) return float3(0.0);
        float3 EmitN = normalize(cross(AxisU, AxisV));
        return EvaluateSurfelAreaQuadIrradianceFast(P, N, Lum, EmitN);
    }
    if (Category == 1u) // Photometric IES
    {
        float3 ToLamp = Lum.CenterAndCategory.xyz - P;
        float  Range  = Lum.AxisVAndParamV.w;
        float  RngSq  = Range * Range;
        float  DistSq = max(0.04, dot(ToLamp, ToLamp));
        if (DistSq >= RngSq) return float3(0.0);
        float  InvD     = rsqrt(DistSq);
        float3 LDir     = ToLamp * InvD;
        float  NDotL    = max(0.0, dot(N, LDir));
        if (NDotL <= 0.0) return float3(0.0);
        float3 OutDir   = -LDir;
        float3 BeamAxis = Lum.AxisVAndParamV.xyz;
        float  CosPolar = clamp(dot(OutDir, BeamAxis), -1.0, 1.0);
        if (CosPolar <= -0.05) return float3(0.0);
        float  Theta   = acos(CosPolar);
        float3 Bitan   = cross(BeamAxis, Lum.AxisUAndParamU.xyz);
        float  Phi     = atan2(dot(OutDir, Bitan), dot(OutDir, Lum.AxisUAndParamU.xyz));
        float  Candela = SampleSurfelIesCandela(IesProfiles, IesCount, uint(Lum.RadianceAndExtra.w + 0.5), Theta, (Phi >= 0.0) ? Phi : (Phi + kSurfelTau));
        float  R2      = DistSq / max(1.0e-4, RngSq);
        float  W1      = saturate(1.0 - R2 * R2);
        float  Win     = W1 * W1;
        return Lum.RadianceAndExtra.xyz * (Candela * Win * NDotL / DistSq);
    }
    if (Category == 3u) // Directional Sun
    {
        float3 LDir  = normalize(Lum.CenterAndCategory.xyz);
        float  NDotL = max(0.0, dot(N, LDir));
        return Lum.RadianceAndExtra.xyz * NDotL;
    }
    // Category 4: Point Light (or Category 2 emissive cluster proxy)
    float3 ToLamp = Lum.CenterAndCategory.xyz - P;
    float  Range  = max(0.5, Lum.AxisVAndParamV.w);
    float  RngSq  = Range * Range;
    float  DistSq = max(0.04, dot(ToLamp, ToLamp));
    if (DistSq >= RngSq) return float3(0.0);
    float  InvD  = rsqrt(DistSq);
    float3 LDir  = ToLamp * InvD;
    float  NDotL = max(0.0, dot(N, LDir));
    if (NDotL <= 0.0) return float3(0.0);
    float  R2    = DistSq / RngSq;
    float  W1    = saturate(1.0 - R2 * R2);
    float  Win   = W1 * W1;
    return Lum.RadianceAndExtra.xyz * (Win * NDotL / DistSq);
}

float SurfelD_GGX(float NDotH, float Alpha)
{
    float A2 = Alpha * Alpha;
    float D  = (NDotH * NDotH) * (A2 - 1.0) + 1.0;
    return A2 / max(1.0e-6, kSurfelPi * D * D);
}

float SurfelV_SmithGGXFast(float NDotV, float NDotL, float Alpha)
{
    float GgxV = NDotL * (NDotV * (1.0 - Alpha) + Alpha);
    float GgxL = NDotV * (NDotL * (1.0 - Alpha) + Alpha);
    return 0.5 / max(1.0e-5, GgxV + GgxL);
}

float3 SurfelF_Schlick(float CosTheta, float3 F0)
{
    float OneM = saturate(1.0 - CosTheta);
    float OneM2 = OneM * OneM;
    return F0 + (float3(1.0) - F0) * (OneM2 * OneM2 * OneM);
}

struct SurfelDirectEvalPair
{
    float3 DiffuseIrradiance;
    float3 SpecularRadiance;
    float  Importance;
};

SurfelDirectEvalPair EvaluateSurfelLuminaireUnoccluded(
    GpuSurfelLuminaire64    Lum,
    StructuredBuffer<float> IesProfiles,
    uint                    IesCount,
    float3                  P,
    float3                  N,
    float3                  V,
    SurfelPbrMaterial       Mat,
    bool                    ComputeSpec)
{
    SurfelDirectEvalPair Out;
    Out.DiffuseIrradiance = float3(0.0);
    Out.SpecularRadiance  = float3(0.0);
    Out.Importance        = 0.0;

    uint   Category = uint(Lum.CenterAndCategory.w + 0.5);
    float3 ReflDir  = reflect(-V, N);
    float3 SpecDir  = float3(0.0, 0.0, 1.0);
    float  SpecAngR = 0.02;
    float3 SpecLi   = float3(0.0);

    if (Category == 0u) // AreaQuad
    {
        float3 AxisU    = Lum.AxisUAndParamU.xyz;
        float3 AxisV    = Lum.AxisVAndParamV.xyz;
        float  HalfW    = Lum.AxisUAndParamU.w;
        float  HalfH    = Lum.AxisVAndParamV.w;
        float3 ToCenter = Lum.CenterAndCategory.xyz - P;
        if (dot(ToCenter, N) + (HalfW + HalfH) <= 0.0) return Out;
        float3 EmitN    = normalize(cross(AxisU, AxisV));
        if (Lum.RadianceAndExtra.w < 0.5 && dot(-ToCenter, EmitN) <= 0.0) return Out;

        Out.DiffuseIrradiance = EvaluateSurfelAreaQuadIrradianceFast(P, N, Lum, EmitN);
        if (ComputeSpec)
        {
            float3 UUnit = AxisU / max(1.0e-4, HalfW);
            float3 VUnit = AxisV / max(1.0e-4, HalfH);
            float  Denom = dot(ReflDir, EmitN);
            float3 Mrp   = Lum.CenterAndCategory.xyz;
            if (abs(Denom) > 1.0e-4)
            {
                float TPlane = dot(Lum.CenterAndCategory.xyz - P, EmitN) / Denom;
                float3 RefP  = (TPlane > 0.0) ? (P + ReflDir * TPlane - Lum.CenterAndCategory.xyz) : (P - Lum.CenterAndCategory.xyz);
                Mrp = Lum.CenterAndCategory.xyz + UUnit * clamp(dot(RefP, UUnit), -HalfW, HalfW) + VUnit * clamp(dot(RefP, VUnit), -HalfH, HalfH);
            }
            float3 ToMrp  = Mrp - P;
            float  DistSq = max(0.04, dot(ToMrp, ToMrp));
            SpecDir = ToMrp * rsqrt(DistSq);
            float EmitCos = (Lum.RadianceAndExtra.w > 0.5) ? abs(dot(-SpecDir, EmitN)) : max(0.0, dot(-SpecDir, EmitN));
            float SolidA  = clamp((4.0 * HalfW * HalfH * EmitCos) / DistSq, 0.0, 2.0);
            SpecLi   = Lum.RadianceAndExtra.xyz * SolidA;
            SpecAngR = clamp(sqrt(SolidA * kSurfelInvPi), 0.02, 0.85);
        }
    }
    else if (Category == 1u) // Photometric IES
    {
        float3 ToLamp  = Lum.CenterAndCategory.xyz - P;
        float  Range   = Lum.AxisVAndParamV.w;
        float  RngSq   = Range * Range;
        float  DistSq  = max(0.04, dot(ToLamp, ToLamp));
        if (DistSq < RngSq)
        {
            float  InvD     = rsqrt(DistSq);
            float3 LDir     = ToLamp * InvD;
            float3 OutDir   = -LDir;
            float3 BeamAxis = Lum.AxisVAndParamV.xyz;
            float  CosPolar = clamp(dot(OutDir, BeamAxis), -1.0, 1.0);
            if (CosPolar > -0.05)
            {
                float NDotL = max(0.0, dot(N, LDir));
                if (NDotL > 0.0)
                {
                    float  Theta   = acos(CosPolar);
                    float3 Bitan   = cross(BeamAxis, Lum.AxisUAndParamU.xyz);
                    float  Phi     = atan2(dot(OutDir, Bitan), dot(OutDir, Lum.AxisUAndParamU.xyz));
                    float  Candela = SampleSurfelIesCandela(IesProfiles, IesCount, uint(Lum.RadianceAndExtra.w + 0.5), Theta, (Phi >= 0.0) ? Phi : (Phi + kSurfelTau));
                    float  R2      = DistSq / max(1.0e-4, RngSq);
                    float  W1      = saturate(1.0 - R2 * R2);
                    float  Win     = W1 * W1;
                    float3 Li      = Lum.RadianceAndExtra.xyz * (Candela * Win / DistSq);
                    Out.DiffuseIrradiance = Li * NDotL;
                    if (ComputeSpec)
                    {
                        SpecDir  = LDir;
                        SpecLi   = Li;
                        SpecAngR = clamp(Lum.AxisUAndParamU.w * min(InvD, 1.0 / 0.35), 0.015, 0.35);
                    }
                }
            }
        }
    }
    else if (Category == 2u) // Cylindrical Tube / Linear Strip Batten
    {
        float3 HalfSeg  = Lum.AxisUAndParamU.xyz;
        float  TubeRad  = max(0.02, Lum.AxisUAndParamU.w);
        float  Range    = max(0.5,  Lum.AxisVAndParamV.w);
        float  RngSq    = Range * Range;
        float3 P0       = (Lum.CenterAndCategory.xyz - HalfSeg) - P;
        float3 P1       = (Lum.CenterAndCategory.xyz + HalfSeg) - P;
        float3 Seg      = P1 - P0;
        float  SegLenSq = max(1.0e-5, dot(Seg, Seg));

        // Diffuse representative point biased toward receiver normal + Karis closest-ray point for specular
        float  TDiff     = saturate(-dot(P0, Seg) / SegLenSq);
        float3 CloseDiff = P0 + Seg * TDiff;
        float  DistSq    = max(TubeRad * TubeRad, dot(CloseDiff, CloseDiff));
        if (DistSq < RngSq)
        {
            float  InvD  = rsqrt(DistSq);
            float3 LDir  = CloseDiff * InvD;
            float  NDotL = saturate(dot(N, LDir) * 0.88 + 0.12 * saturate(dot(N, normalize(P0 + P1))));
            if (NDotL > 0.0)
            {
                float  R2  = DistSq / RngSq;
                float  W1  = saturate(1.0 - R2 * R2);
                float  Win = W1 * W1;
                float  SegLen = sqrt(SegLenSq);
                float  LineFalloff = Win / max(0.04, DistSq + 0.35 * SegLen * sqrt(DistSq));
                float3 Li = Lum.RadianceAndExtra.xyz * LineFalloff;
                Out.DiffuseIrradiance = Li * NDotL;
                if (ComputeSpec)
                {
                    float  RoLd  = dot(ReflDir, Seg);
                    float  Denom = SegLenSq - RoLd * RoLd;
                    float  TSpec = (abs(Denom) > 1.0e-5)
                        ? saturate((dot(P0, ReflDir) * RoLd - dot(P0, Seg)) / Denom)
                        : TDiff;
                    float3 CloseSpec = P0 + Seg * TSpec;
                    float  SpecDSq   = max(TubeRad * TubeRad, dot(CloseSpec, CloseSpec));
                    float  InvSD     = rsqrt(SpecDSq);
                    SpecDir  = CloseSpec * InvSD;
                    SpecLi   = Lum.RadianceAndExtra.xyz * (Win / SpecDSq);
                    SpecAngR = clamp(TubeRad * min(InvSD, 4.0), 0.015, 0.45);
                }
            }
        }
    }
    else if (Category == 3u) // Directional Sun
    {
        float3 LDir  = normalize(Lum.CenterAndCategory.xyz);
        float  NDotL = max(0.0, dot(N, LDir));
        if (NDotL > 0.0)
        {
            Out.DiffuseIrradiance = Lum.RadianceAndExtra.xyz * NDotL;
            if (ComputeSpec)
            {
                SpecDir  = LDir;
                SpecLi   = Lum.RadianceAndExtra.xyz;
                SpecAngR = clamp(Lum.AxisUAndParamU.w, 0.005, 0.25);
            }
        }
    }
    else // Category 4: Point Light / Spherical Radiator
    {
        float3 ToLamp       = Lum.CenterAndCategory.xyz - P;
        float  Range        = max(0.5, Lum.AxisVAndParamV.w);
        float  RngSq        = Range * Range;
        float  OrbRad       = max(0.03, Lum.AxisUAndParamU.w);
        bool   SphericalOrb = (Lum.RadianceAndExtra.w > 0.5);
        float  RawDistSq    = dot(ToLamp, ToLamp);
        float  DistSq       = max(SphericalOrb ? (OrbRad * OrbRad * 1.08) : 0.04, RawDistSq);
        if (RawDistSq < RngSq && (!SphericalOrb || RawDistSq > OrbRad * OrbRad * 0.55))
        {
            float  InvD    = rsqrt(max(1.0e-5, RawDistSq));
            float3 LDir    = ToLamp * InvD;
            float  RawNdot = dot(N, LDir);
            float  NDotL   = max(0.0, RawNdot);
            if (SphericalOrb)
            {
                float DistM       = sqrt(max(1.0e-5, RawDistSq));
                float HorizonWrap = saturate((DistM * RawNdot + OrbRad) / max(1.0e-4, 2.0 * OrbRad));
                NDotL             = HorizonWrap * (NDotL + (1.0 - NDotL) * 0.25 * HorizonWrap * (OrbRad / max(DistM, OrbRad)));
            }
            if (NDotL > 0.0)
            {
                float  R2  = RawDistSq / RngSq;
                float  W1  = saturate(1.0 - R2 * R2);
                float  Win = W1 * W1;
                float3 Li  = Lum.RadianceAndExtra.xyz * (Win / DistSq);
                Out.DiffuseIrradiance = Li * NDotL;
                if (ComputeSpec)
                {
                    SpecDir  = LDir;
                    SpecLi   = Li;
                    SpecAngR = clamp(OrbRad * min(InvD, 4.0), 0.015, 0.45);
                }
            }
        }
    }

    if (ComputeSpec && max(SpecLi.x, max(SpecLi.y, SpecLi.z)) > 1.0e-5)
    {
        float NDotL = max(0.0, dot(N, SpecDir));
        float NDotV = max(1.0e-4, dot(N, V));
        if (NDotL > 0.0)
        {
            float3 H        = normalize(V + SpecDir);
            float  NDotH    = max(0.0, dot(N, H));
            float  VDotH    = max(0.0, dot(V, H));
            float  DielecF0 = pow((Mat.Ior - 1.0) / (Mat.Ior + 1.0), 2.0) * Mat.SpecWeight;
            float3 F0       = lerp(float3(DielecF0), Mat.Albedo, Mat.Metalness);

            float  Alpha    = max(0.035, Mat.Roughness * Mat.Roughness);
            float  AlphaP   = clamp(Alpha + SpecAngR * 0.55, 0.035, 1.0);
            float  AreaNorm = (Alpha * Alpha) / (AlphaP * AlphaP);
            float  D        = SurfelD_GGX(NDotH, AlphaP) * AreaNorm;
            float  Vis      = SurfelV_SmithGGXFast(NDotV, NDotL, Alpha);
            float3 F        = SurfelF_Schlick(VDotH, F0);
            float3 BrdfSpec = F * (D * Vis * NDotL);

            if (Mat.CoatWeight > 0.01)
            {
                float  AlphaC    = max(0.03, Mat.CoatRoughness * Mat.CoatRoughness);
                float  AlphaCP   = clamp(AlphaC + SpecAngR * 0.55, 0.03, 1.0);
                float  AreaNormC = (AlphaC * AlphaC) / (AlphaCP * AlphaCP);
                float  Dc        = SurfelD_GGX(NDotH, AlphaCP) * AreaNormC;
                float  Vc        = SurfelV_SmithGGXFast(NDotV, NDotL, AlphaC);
                float3 Fc        = SurfelF_Schlick(VDotH, float3(0.04)) * Mat.CoatWeight;
                BrdfSpec         = BrdfSpec * (float3(1.0) - Fc) + Fc * (Dc * Vc * NDotL);
            }
            Out.SpecularRadiance = min(float3(14.0), SpecLi * BrdfSpec);
        }
    }

    float LumaDiff = dot(Out.DiffuseIrradiance, float3(0.2126, 0.7152, 0.0722));
    // Rank shadow-casting luminaires strictly by view-independent physical incident irradiance (Li * NdotL).
    // Including view-dependent LumaSpec caused Top-4 shadow slot ownership to flip between lights at different
    // azimuths (e.g. 30 deg vs 120 deg) as the camera moved across glossy/metallic receivers.
    Out.Importance = LumaDiff;
    return Out;
}

struct SurfelEmitterSample
{
    float3 RayDir;
    float  RayDist;
    float  SourceRadius;
};

// Ureña et al. (EGSR 2013) constant-solid-angle spherical-rectangle sampler for close/grazing AreaQuad luminaires
float3 SampleSphericalRectangleSolidAngle(float3 Origin, float3 Center, float3 AxisU, float3 AxisV, float HalfW, float HalfH, float2 Xi)
{
    float3 Ex = AxisU / max(1.0e-4, HalfW);
    float3 Ey = AxisV / max(1.0e-4, HalfH);
    float3 Ez = normalize(cross(Ex, Ey));

    float3 S0 = (Center - AxisU - AxisV) - Origin;
    float  Z0 = dot(S0, Ez);
    if (Z0 > 0.0)
    {
        Ez = -Ez;
        Z0 = -Z0;
    }

    float WRect = 2.0 * HalfW;
    float HRect = 2.0 * HalfH;
    float DistC = length(Center - Origin);
    if (Z0 > -0.035 || (WRect + HRect) < DistC * 0.14)
    {
        return Center + AxisU * (Xi.x * 2.0 - 1.0) + AxisV * (Xi.y * 2.0 - 1.0);
    }

    float X0   = dot(S0, Ex);
    float Y0   = dot(S0, Ey);
    float X1   = X0 + WRect;
    float Y1   = Y0 + HRect;
    float Z0Sq = Z0 * Z0;

    float3 V00 = float3(X0, Y0, Z0);
    float3 V10 = float3(X1, Y0, Z0);
    float3 V11 = float3(X1, Y1, Z0);
    float3 V01 = float3(X0, Y1, Z0);

    float3 N0 = normalize(cross(V00, V10));
    float3 N1 = normalize(cross(V10, V11));
    float3 N2 = normalize(cross(V11, V01));
    float3 N3 = normalize(cross(V01, V00));

    float G0 = acos(clamp(-dot(N0, N1), -0.99999, 0.99999));
    float G1 = acos(clamp(-dot(N1, N2), -0.99999, 0.99999));
    float G2 = acos(clamp(-dot(N2, N3), -0.99999, 0.99999));
    float G3 = acos(clamp(-dot(N3, N0), -0.99999, 0.99999));

    float KSum       = G2 + G3 - kSurfelTau;
    float SolidAngle = G0 + G1 + KSum;
    if (SolidAngle <= 1.0e-3)
    {
        return Center + AxisU * (Xi.x * 2.0 - 1.0) + AxisV * (Xi.y * 2.0 - 1.0);
    }

    float B0   = N0.z;
    float B1   = N2.z;
    float Au   = Xi.x * SolidAngle - KSum;
    float SinA = sin(Au);
    float Fu   = (abs(SinA) > 1.0e-5) ? ((cos(Au) * B0 - B1) / SinA) : 0.0;
    float Cu   = clamp(rsqrt(Fu * Fu + B0 * B0) * ((Fu >= 0.0) ? 1.0 : -1.0), -0.99999, 0.99999);
    float Xu   = clamp(-(Cu * Z0) * rsqrt(max(1.0e-6, 1.0 - Cu * Cu)), X0, X1);

    float DLen = sqrt(Xu * Xu + Z0Sq);
    float H0   = Y0 * rsqrt(DLen * DLen + Y0 * Y0);
    float H1   = Y1 * rsqrt(DLen * DLen + Y1 * Y1);
    float Hv   = clamp(H0 + Xi.y * (H1 - H0), -0.99999, 0.99999);
    float Yv   = clamp((Hv * DLen) * rsqrt(max(1.0e-6, 1.0 - Hv * Hv)), Y0, Y1);

    return Origin + Ex * Xu + Ey * Yv + Ez * Z0;
}

SurfelEmitterSample SampleSurfelLuminaireShadowRay(GpuSurfelLuminaire64 Lum, float3 Origin, float2 Xi, float SoftnessScale)
{
    SurfelEmitterSample Out;
    uint  Cat = uint(Lum.CenterAndCategory.w + 0.5);
    float S   = clamp(SoftnessScale, 0.1, 2.5);

    if (Cat == 3u) // Directional Sun
    {
        float3 SunDir = normalize(Lum.CenterAndCategory.xyz);
        float  AngR   = clamp(Lum.AxisUAndParamU.w * S, 0.004, 0.30);
        float3 T, B;
        SurfelBuildOrthonormalBasis(SunDir, T, B);
        float R   = sqrt(Xi.x) * AngR;
        float Phi = kSurfelTau * Xi.y;
        Out.RayDir       = normalize(SunDir + (T * cos(Phi) + B * sin(Phi)) * R);
        Out.RayDist      = 250.0;
        Out.SourceRadius = AngR * 20.0;
        return Out;
    }

    float3 TargetPos = Lum.CenterAndCategory.xyz;
    float  SrcRad    = 0.15;
    if (Cat == 0u) // AreaQuad (Ureña solid-angle spherical rectangle sampling)
    {
        float  QuadScale = min(1.25, S);
        float  EffW      = max(0.01, Lum.AxisUAndParamU.w * QuadScale);
        float  EffH      = max(0.01, Lum.AxisVAndParamV.w * QuadScale);
        TargetPos = SampleSphericalRectangleSolidAngle(
            Origin,
            Lum.CenterAndCategory.xyz,
            Lum.AxisUAndParamU.xyz * QuadScale,
            Lum.AxisVAndParamV.xyz * QuadScale,
            EffW,
            EffH,
            Xi);
        SrcRad = length(float2(Lum.AxisUAndParamU.w, Lum.AxisVAndParamV.w)) * 0.5 * S;
    }
    else if (Cat == 1u) // IES
    {
        float3 T, B;
        SurfelBuildOrthonormalBasis(normalize(Lum.AxisVAndParamV.xyz), T, B);
        float R   = sqrt(Xi.x) * Lum.AxisUAndParamU.w * S;
        float Phi = kSurfelTau * Xi.y;
        TargetPos = Lum.CenterAndCategory.xyz + (T * cos(Phi) + B * sin(Phi)) * R;
        SrcRad    = Lum.AxisUAndParamU.w * S;
    }
    else if (Cat == 2u) // Cylindrical Tube / Linear Strip Batten (anisotropic axial + radial sampling)
    {
        float3 HalfSeg  = Lum.AxisUAndParamU.xyz * min(1.15, S);
        float  SegHalfL = length(HalfSeg);
        float  TubeRad  = max(0.015, Lum.AxisUAndParamU.w) * S;
        float3 AxisDir  = (SegHalfL > 1.0e-4) ? (HalfSeg / SegHalfL) : float3(1.0, 0.0, 0.0);
        float3 SpinePos = Lum.CenterAndCategory.xyz + HalfSeg * (Xi.x * 2.0 - 1.0);
        float3 ToSpine  = SpinePos - Origin;
        float3 ViewAxis = (dot(ToSpine, ToSpine) > 1.0e-6) ? normalize(ToSpine) : float3(0.0, 0.0, 1.0);
        float3 Ortho    = cross(AxisDir, ViewAxis);
        float  OrthoLen = length(Ortho);
        Ortho           = (OrthoLen > 1.0e-4) ? (Ortho / OrthoLen) : float3(0.0, 1.0, 0.0);
        TargetPos       = SpinePos + Ortho * ((Xi.y * 2.0 - 1.0) * TubeRad);
        float  SinAxial = sqrt(saturate(1.0 - pow(dot(AxisDir, ViewAxis), 2.0)));
        SrcRad          = max(TubeRad, SegHalfL * SinAxial * 0.65);
    }
    else // Point / Spherical Orb
    {
        float3 ToL         = Lum.CenterAndCategory.xyz - Origin;
        float  DistCenter2 = dot(ToL, ToL);
        float  DistCenter  = sqrt(max(1.0e-6, DistCenter2));
        float3 Dir         = (DistCenter2 > 1.0e-6) ? (ToL / DistCenter) : float3(0.0, 0.0, 1.0);
        float  OrbRad      = max(0.025, Lum.AxisUAndParamU.w);
        bool   Spherical   = (Lum.RadianceAndExtra.w > 0.5);
        float3 T, B;
        SurfelBuildOrthonormalBasis(Dir, T, B);
        if (Spherical && DistCenter > OrbRad * 1.04)
        {
            // Sample front spherical cap facing Origin and stop right before the physical CWBVH shell so CastShadows=true never self-occludes!
            float SinMax2  = saturate((OrbRad * OrbRad) / max(DistCenter2, OrbRad * OrbRad * 1.08));
            float CosMax   = sqrt(max(0.0, 1.0 - SinMax2));
            float CosTheta = lerp(1.0, CosMax, saturate(Xi.x * min(1.0, S)));
            float SinTheta = sqrt(max(0.0, 1.0 - CosTheta * CosTheta));
            float Phi      = kSurfelTau * Xi.y;
            Out.RayDir     = normalize(T * (SinTheta * cos(Phi)) + B * (SinTheta * sin(Phi)) + Dir * CosTheta);
            float BProj    = dot(ToL, Out.RayDir);
            float Disc     = max(0.0, BProj * BProj - (DistCenter2 - OrbRad * OrbRad));
            float ShellT   = BProj - sqrt(Disc);
            Out.RayDist      = max(0.015, ShellT - max(0.025, OrbRad * 0.14));
            Out.SourceRadius = OrbRad * S;
            return Out;
        }
        float R   = sqrt(Xi.x) * OrbRad * S;
        float Phi = kSurfelTau * Xi.y;
        TargetPos = Lum.CenterAndCategory.xyz + (T * cos(Phi) + B * sin(Phi)) * R;
        SrcRad    = OrbRad * S;
    }

    float3 ToS = TargetPos - Origin;
    float  Dist = length(ToS);
    Out.RayDir       = (Dist > 1.0e-4) ? (ToS / Dist) : float3(0.0, 0.0, 1.0);
    Out.RayDist      = max(0.015, Dist - 0.025);
    Out.SourceRadius = SrcRad;
    return Out;
}

// Shared Karis area-normalized GGX + Clearcoat specular evaluation helper for Tier 0 (Sun), Tier 2 (Pods), & Tier 3 (Clipmap)
float3 EvaluateSurfelKarisSpecular(
    float3            N,
    float3            V,
    float3            L,
    float3            SpecLi,
    float             SpecAngR,
    SurfelPbrMaterial Mat)
{
    float NDotL = max(0.0, dot(N, L));
    float NDotV = max(1.0e-4, dot(N, V));
    if (NDotL <= 0.0 || max(SpecLi.x, max(SpecLi.y, SpecLi.z)) <= 1.0e-5)
    {
        return float3(0.0);
    }

    float3 H        = normalize(V + L);
    float  NDotH    = max(0.0, dot(N, H));
    float  VDotH    = max(0.0, dot(V, H));
    float  DielecF0 = pow((Mat.Ior - 1.0) / (Mat.Ior + 1.0), 2.0) * Mat.SpecWeight;
    float3 F0       = lerp(float3(DielecF0), Mat.Albedo, Mat.Metalness);

    float  Alpha    = max(0.035, Mat.Roughness * Mat.Roughness);
    float  AlphaP   = clamp(Alpha + SpecAngR * 0.55, 0.035, 1.0);
    float  AreaNorm = (Alpha * Alpha) / (AlphaP * AlphaP);
    float  D        = SurfelD_GGX(NDotH, AlphaP) * AreaNorm;
    float  Vis      = SurfelV_SmithGGXFast(NDotV, NDotL, Alpha);
    float3 F        = SurfelF_Schlick(VDotH, F0);
    float3 BrdfSpec = F * (D * Vis * NDotL);

    if (Mat.CoatWeight > 0.01)
    {
        float  AlphaC    = max(0.03, Mat.CoatRoughness * Mat.CoatRoughness);
        float  AlphaCP   = clamp(AlphaC + SpecAngR * 0.55, 0.03, 1.0);
        float  AreaNormC = (AlphaC * AlphaC) / (AlphaCP * AlphaCP);
        float  Dc        = SurfelD_GGX(NDotH, AlphaCP) * AreaNormC;
        float  Vc        = SurfelV_SmithGGXFast(NDotV, NDotL, AlphaC);
        float3 Fc        = SurfelF_Schlick(VDotH, float3(0.04)) * Mat.CoatWeight;
        BrdfSpec         = BrdfSpec * (float3(1.0) - Fc) + Fc * (Dc * Vc * NDotL);
    }
    return min(float3(14.0), SpecLi * BrdfSpec);
}

// Tier 0 — Dedicated Analytical Directional Sun Evaluation (evaluated crisp at full-res in Resolve, multiplied by filtered SunVis!)
SurfelDirectEvalPair EvaluateSurfelTier0Sun(
    GpuSurfelGiFrameUniforms U,
    float3                   N,
    float3                   V,
    SurfelPbrMaterial        Mat,
    bool                     ComputeSpec)
{
    SurfelDirectEvalPair Out;
    Out.DiffuseIrradiance = float3(0.0);
    Out.SpecularRadiance  = float3(0.0);
    Out.Importance        = 0.0;

    uint PackedMeta = asuint(U.SunIrradianceAndMode.w);
    if ((PackedMeta & (1u << 13u)) == 0u)
    {
        return Out;
    }

    float3 SunDir = normalize(U.SunDirAndRadius.xyz);
    float  NDotL  = max(0.0, dot(N, SunDir));
    if (NDotL <= 0.0)
    {
        return Out;
    }

    float3 SunIrr = U.SunIrradianceAndMode.xyz;
    Out.DiffuseIrradiance = SunIrr * NDotL;
    if (ComputeSpec)
    {
        float SunAngR = clamp(U.SunDirAndRadius.w, 0.005, 0.25);
        Out.SpecularRadiance = EvaluateSurfelKarisSpecular(N, V, SunDir, SunIrr, SunAngR, Mat);
    }
    Out.Importance = dot(Out.DiffuseIrradiance, float3(0.2126, 0.7152, 0.0722))
                   + dot(Out.SpecularRadiance,  float3(0.2126, 0.7152, 0.0722)) * 0.85;
    return Out;
}

// Tier 2 — Exact -Y-pole Octahedral Directional Codec & Bleed-Free Integer Load (bit-exact with CubeGridPodAtlas.cpp)
float2 SurfelOctahedralEncodeMinusY(float3 UnitDir)
{
    float3 Q     = float3(UnitDir.x, -UnitDir.y, UnitDir.z);
    float  InvL1 = 1.0 / max(1.0e-6, abs(Q.x) + abs(Q.y) + abs(Q.z));
    float2 O     = Q.xz * InvL1;
    if (Q.y < 0.0)
    {
        float2 SignO = float2(O.x >= 0.0 ? 1.0 : -1.0, O.y >= 0.0 ? 1.0 : -1.0);
        O = (1.0 - abs(O.yx)) * SignO;
    }
    return O * 0.5 + 0.5;
}

float3 SampleSurfelPodOctahedralTile(
    Texture2D<float4> PodAtlasSheet,
    uint2             TileOriginPx,
    uint              TileResPx,
    float3            UnitRayFromLight)
{
    if (TileResPx == 0u) return float3(0.0);
    float2 Uv    = SurfelOctahedralEncodeMinusY(UnitRayFromLight);
    float  ResF  = float(TileResPx);
    float2 Coord = clamp(Uv * ResF - 0.5, 0.0, ResF - 1.0);
    uint2  P0    = uint2(floor(Coord));
    uint2  P1    = min(P0 + uint2(1, 1), uint2(TileResPx - 1, TileResPx - 1));
    float2 F     = Coord - float2(P0);

    float3 C00 = PodAtlasSheet.Load(int3(int2(TileOriginPx + uint2(P0.x, P0.y)), 0)).rgb;
    float3 C10 = PodAtlasSheet.Load(int3(int2(TileOriginPx + uint2(P1.x, P0.y)), 0)).rgb;
    float3 C01 = PodAtlasSheet.Load(int3(int2(TileOriginPx + uint2(P0.x, P1.y)), 0)).rgb;
    float3 C11 = PodAtlasSheet.Load(int3(int2(TileOriginPx + uint2(P1.x, P1.y)), 0)).rgb;

    return lerp(lerp(C00, C10, F.x), lerp(C01, C11, F.x), F.y);
}

// Tier 3 — Static 2-Cascade Toroidal Light Clipmap Lookup (Z-up horizontal WorldPos.xy mapped to toroidal cell grid)
int2 SurfelWrapToroidalCoord(int2 WorldCell, int Res)
{
    int2 M = WorldCell % Res;
    if (M.x < 0) M.x += Res;
    if (M.y < 0) M.y += Res;
    return M;
}

void SampleSurfelStaticClipmapZUp(
    Texture2D<float4>        FineIrrTex,
    Texture2D<float4>        FineDirTex,
    Texture2D<float4>        CoarseIrrTex,
    Texture2D<float4>        CoarseDirTex,
    GpuSurfelGiFrameUniforms U,
    float3                   WorldPos,
    float3                   ShadeN,
    float3                   ViewDir,
    SurfelPbrMaterial        Mat,
    out float3               OutDiffIrr,
    out float3               OutSpecRad,
    out float                OutCellError)
{
    OutDiffIrr   = float3(0.0);
    OutSpecRad   = float3(0.0);
    OutCellError = 0.0;

    float FineHalf       = max(0.5, U.ClipmapFineParams.z);
    float CoarseHalf     = max(1.0, U.ClipmapCoarseAndGate.z);
    uint  PackedClipRes  = asuint(U.ClipmapFineParams.w);
    int   FineRes        = max(1, int(PackedClipRes & 0xFFFFu));
    int   CoarseRes      = max(1, int(PackedClipRes >> 16u));

    float2 FineUv   = (WorldPos.xy - (U.ClipmapFineParams.xy - float2(FineHalf, FineHalf))) / (2.0 * FineHalf);
    float  EdgeDist = min(min(FineUv.x, 1.0 - FineUv.x), min(FineUv.y, 1.0 - FineUv.y));
    float  FineW    = smoothstep(0.0, 0.14, EdgeDist);

    float  CoarseCell  = (2.0 * CoarseHalf) / float(CoarseRes);
    int2   CoarseCoord = SurfelWrapToroidalCoord(int2(floor(WorldPos.xy / CoarseCell)), CoarseRes);
    float4 CIrr        = CoarseIrrTex.Load(int3(CoarseCoord, 0));
    float4 CDir        = CoarseDirTex.Load(int3(CoarseCoord, 0));

    float3 L0     = max(float3(0.0), CIrr.rgb);
    float  DirR   = saturate(CIrr.a);
    // Unswizzle Y-up (X, Y_up, Z) stored by StaticToroidalLightClipmap back into Z-up (X, Y_horiz, Z_up)
    float3 DomDir = normalize(float3(CDir.x, CDir.z, max(0.05, CDir.y)));
    OutCellError  = CDir.a;

    if (FineW > 0.001)
    {
        float  FineCell  = (2.0 * FineHalf) / float(FineRes);
        int2   FineCoord = SurfelWrapToroidalCoord(int2(floor(WorldPos.xy / FineCell)), FineRes);
        float4 FIrr      = FineIrrTex.Load(int3(FineCoord, 0));
        float4 FDir      = FineDirTex.Load(int3(FineCoord, 0));
        float3 FDomDir   = normalize(float3(FDir.x, FDir.z, max(0.05, FDir.y)));

        L0           = lerp(L0, max(float3(0.0), FIrr.rgb), FineW);
        DirR         = lerp(DirR, saturate(FIrr.a), FineW);
        DomDir       = normalize(lerp(DomDir, FDomDir, FineW));
        OutCellError = lerp(OutCellError, FDir.a, FineW);
    }

    float NDotL     = max(0.0, dot(ShadeN, DomDir));
    float NormalMod = lerp(1.0, max(0.16, NDotL / max(0.25, DomDir.z)), DirR * 0.85);
    OutDiffIrr      = L0 * NormalMod;
    OutSpecRad      = EvaluateSurfelKarisSpecular(ShadeN, ViewDir, DomDir, L0 * DirR, 0.25, Mat);
}

// AgX Studio Neutral Filmic Tone Curve
float3 SurfelAgxStudioNeutralTonemap(float3 HdrIn)
{
    // Note: WGSL mat3x3f(c0, c1, c2) is column-major! In Slang mul(row-major M, v): rows are transposed from WGSL columns.
    float3x3 M = float3x3(
        0.842479062253094, 0.0784335999999992, 0.0792237451477643,
        0.0423282422610123, 0.878468636469772, 0.0791661274605434,
        0.0423756549057051, 0.0784336,         0.879142973793104);
    float3x3 MInv = float3x3(
         1.19687900512017,  -0.0980208811401368, -0.0990297440797205,
        -0.0528968517574562, 1.15190312990417,   -0.0989611768448433,
        -0.0529716355144438,-0.0980434501171241,  1.15107367264116);

    float3 V = max(float3(1.0e-6), mul(M, HdrIn));
    V = saturate((log2(V) + 12.47393) / 16.5);
    float3 V2 = V * V;
    float3 V4 = V2 * V2;
    V = 15.5 * V4 * V2 - 40.14 * V4 * V + 31.96 * V4 - 6.868 * V2 * V + 0.4298 * V2 + 0.1191 * V - 0.00232;
    float3 LinOut = max(float3(0.0), mul(MInv, pow(max(float3(0.0), V), float3(2.2))));
    float  Luma   = dot(LinOut, float3(0.2126, 0.7152, 0.0722));
    return max(float3(0.0), lerp(float3(Luma), LinOut, 1.12));
}

float3 SurfelLinearToSrgb(float3 C)
{
    float3 Lo = C * 12.92;
    float3 Hi = 1.055 * pow(max(C, float3(0.0)), float3(1.0 / 2.4)) - 0.055;
    return select(C > float3(0.0031308), Hi, Lo);
}

#endif
