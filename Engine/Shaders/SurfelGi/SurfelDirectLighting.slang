/*============================================================================================================================================
                                                        SURFELDIRECTLIGHTING.SLANG
============================================================================================================================================*/
// Pass 3: Single-Pass Deterministic 4-Tier Hybrid Direct Lighting (Zero ReSTIR-DI, Zero Reservoir Textures, Zero Light-Selection Noise!)
//   Tier 0 — Directional Sun (Dedicated CWBVH8 shadow ray -> outSunVisRaw RG16F; analytical Sun BRDF applied crisp in Resolve)
//   Tier 1 — Near-Field Hero Local Lights (Top-4 deterministic IES / LTC Area / Hero Emissive Clusters + deterministic CWBVH8 shadow rays)
//   Tier 2 — Mid/Far IES & Fixture Rigs (CubeGridPodAtlas baked RGBA32F octahedral tiles, continuous LOD 1..3, energy-conserving blend)
//   Tier 3 — Static Ambient Lights (StaticToroidalLightClipmap 2-cascade toroidal texture with CellError promotion; emissives in 3D Surfel GI)

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms>   uFrame;
[[vk::binding(1, 0)]]  StructuredBuffer<float4>                   CwbvhNodes;
[[vk::binding(2, 0)]]  StructuredBuffer<float4>                   CwbvhTris;
[[vk::binding(3, 0)]]  StructuredBuffer<GpuCwbvhTlasNode32>       TlasNodes;
[[vk::binding(4, 0)]]  StructuredBuffer<GpuCwbvhTlasInstance128>  TlasInstances;
[[vk::binding(5, 0)]]  StructuredBuffer<uint>                     TlasPrimIndices;
[[vk::binding(6, 0)]]  StructuredBuffer<GpuSurfelMaterial80>      Materials;
[[vk::binding(7, 0)]]  StructuredBuffer<GpuSurfelLuminaire64>     Luminaires;
[[vk::binding(8, 0)]]  StructuredBuffer<uint>                     LuminaireTierMeta; // bits0..7=PodIdx (0xFF=none), bit8=BakedStatic, bits16..31=PromoteCm
[[vk::binding(9, 0)]]  StructuredBuffer<GpuSurfelLightPod96>      LightPods;
[[vk::binding(10, 0)]] StructuredBuffer<float>                    IesProfiles;
[[vk::binding(11, 0)]] StructuredBuffer<uint>                     sBlueNoise;
[[vk::binding(12, 0)]] Texture2D<float4>                          tGBufPosMat;
[[vk::binding(13, 0)]] Texture2D<float4>                          tGBufNormDep;
[[vk::binding(14, 0)]] Texture2D<float4>                          tGBufGeomNorm;
[[vk::binding(15, 0)]] Texture2D<float4>                          tPodAtlas;
[[vk::binding(16, 0)]] Texture2D<float4>                          tStaticFineIrr;
[[vk::binding(17, 0)]] Texture2D<float4>                          tStaticFineDir;
[[vk::binding(18, 0)]] Texture2D<float4>                          tStaticCoarseIrr;
[[vk::binding(19, 0)]] Texture2D<float4>                          tStaticCoarseDir;
[[vk::binding(20, 0)]] RWTexture2D<float4>                        outRawLocalDiff; // (LocalDiffIrr.rgb, AvgLocalPenumbraM)
[[vk::binding(21, 0)]] RWTexture2D<float4>                        outRawLocalSpec; // (LocalDirectSpec.rgb, LocalScalarVis)
[[vk::binding(22, 0)]] RWTexture2D<float4>                        outSunVisRaw;    // (SunVis, SunBlockerDistM, AvgLocalPenumbraM, TierPromotedShare)

// Deterministic spatial-temporal low-discrepancy jitter (16-frame R2 + 64x64 Void-and-Cluster STBN -> 4x denser emitter stratification!)
float2 ComputeDeterministicShadowXi(uint2 Px, uint FrameIdx, uint RayOrdinal, bool LockDeterministicCenter, bool FastMotionCycle)
{
    if (LockDeterministicCenter)
    {
        return float2(0.5, 0.5);
    }
    uint CycleMask = FastMotionCycle ? 3u : 15u;
    uint Phase     = (FrameIdx & CycleMask) * 5u + (RayOrdinal & 7u);
    return SurfelSampleBlueNoise2D(sBlueNoise, Px, Phase);
}

// Exact 3D G-Buffer contact-tube check: seals the 4-18 mm CWBVH normal-offset gap under tyres, tripod feet,
// and panel seams while rejecting unrelated foreground silhouettes via 3D ray-to-surface perpendicular distance!
float EvaluateScreenContactVisibility(
    float3 WorldPos,
    float3 GeomN,
    float  ViewZ,
    float3 RayDir,
    float  MaxRayDist,
    out float OutContactDistM)
{
    OutContactDistM = -1.0;
    if (dot(RayDir, GeomN) <= 0.16 || ViewZ <= 0.05 || ViewZ >= 24.0)
    {
        return 1.0;
    }

    float ContactRange = min(MaxRayDist, clamp(0.012 + ViewZ * 0.0022, 0.014, 0.026));
    if (ContactRange <= 0.005)
    {
        return 1.0;
    }

    uint2  Dims       = uFrame.ViewportAndFrame.xy;
    float2 DimsF      = float2(max(1u, Dims.x), max(1u, Dims.y));
    float2 InvDimsF   = 1.0 / DimsF;
    float  TanX       = uFrame.CamOriginTanX.w;
    float  TanY       = uFrame.CamRightTanY.w;
    float  InvTanX    = 1.0 / max(1.0e-5, TanX);
    float  InvTanY    = 1.0 / max(1.0e-5, TanY);
    float  PixelSizeW = max(0.004, (2.0 * ViewZ * TanY) / max(1.0, DimsF.y));
    float  MaxPerpR   = max(0.007, PixelSizeW * 1.15);
    float  MaxPerpRSq = MaxPerpR * MaxPerpR;
    float3 CamO       = uFrame.CamOriginTanX.xyz;
    float3 CamF       = uFrame.CamForwardFarZ.xyz;
    float3 CamR       = uFrame.CamRightTanY.xyz;
    float3 CamU       = uFrame.CamUpNearZ.xyz;
    float3 BaseOrig   = WorldPos + GeomN * max(0.0012, ViewZ * 0.0003);
    float3 BaseRel    = BaseOrig - CamO;
    float  BaseVz     = dot(BaseRel, CamF);
    float  StepVz     = dot(RayDir,  CamF);
    float  BaseRx     = dot(BaseRel, CamR) * InvTanX;
    float  StepRx     = dot(RayDir,  CamR) * InvTanX;
    float  BaseUy     = dot(BaseRel, CamU) * InvTanY;
    float  StepUy     = dot(RayDir,  CamU) * InvTanY;

    [unroll]
    for (uint StepIdx = 0u; StepIdx < 4u; ++StepIdx)
    {
        float  FracT    = (float(StepIdx) + 0.5) * 0.25;
        float  StepDist = ContactRange * FracT;
        float  RayVz    = BaseVz + StepVz * StepDist;
        if (RayVz <= 1.0e-3) continue;

        float InvRayVz = 1.0 / RayVz;
        float NdcX     = (BaseRx + StepRx * StepDist) * InvRayVz;
        float NdcY     = (BaseUy + StepUy * StepDist) * InvRayVz;
        int2  SPx      = int2(floor(float2(NdcX * 0.5 + 0.5, 0.5 - NdcY * 0.5) * DimsF));
        if (SPx.x < 0 || SPx.y < 0 || SPx.x >= int(Dims.x) || SPx.y >= int(Dims.y)) continue;

        float SurfVz = tGBufNormDep.Load(int3(SPx, 0)).w;
        float Dz     = RayVz - SurfVz;
        if (Dz > 0.002 && Dz < ContactRange)
        {
            // Reconstruct exact 32-bit world position from SurfVz without a second random 128-bit tGBufPosMat gather!
            float2 SUv       = (float2(SPx) + 0.5) * InvDimsF;
            float  SNdcX     = SUv.x * 2.0 - 1.0;
            float  SNdcY     = 1.0 - SUv.y * 2.0;
            float3 SurfWorld = CamO + (CamF + CamR * (SNdcX * TanX) + CamU * (SNdcY * TanY)) * SurfVz;
            float3 ToSurf    = SurfWorld - BaseOrig;
            float  AlongRay  = dot(ToSurf, RayDir);
            if (AlongRay > 0.002 && AlongRay <= ContactRange && dot(SurfWorld - WorldPos, GeomN) > 0.0035)
            {
                float3 DiffP = SurfWorld - (BaseOrig + RayDir * AlongRay);
                if (dot(DiffP, DiffP) <= MaxPerpRSq)
                {
                    OutContactDistM = max(0.004, AlongRay);
                    return 0.12;
                }
            }
        }
    }
    return 1.0;
}

// Evaluates one baked Tier-2 Cube-Grid Pod (LOD 1 bimodal 2-pole or LOD 2/3 single octahedral tile read)
void EvaluateTier2BakedPod(
    GpuSurfelLightPod96 Pod,
    float3              WorldPos,
    float3              ShadeN,
    float3              ViewDir,
    SurfelPbrMaterial   Mat,
    float               PodWeight,
    out float3          OutDiff,
    out float3          OutSpec)
{
    OutDiff = float3(0.0);
    OutSpec = float3(0.0);

    float3 ToCenter = Pod.CenterAndDiameter.xyz - WorldPos;
    float  DistSq   = max(0.04, dot(ToCenter, ToCenter));
    float  InfR     = max(0.5, Pod.RadiusAndPromote.x);
    float  InfSq    = InfR * InfR;
    if (DistSq >= InfSq)
    {
        return;
    }

    float Dist    = sqrt(DistSq);
    float R2      = DistSq / InfSq;
    float W1      = saturate(1.0 - R2 * R2);
    float Win     = W1 * W1;
    bool  Bimodal = ((Pod.TilePack0.w & 1u) != 0u);

    // Continuous Nanite-style Pod LOD: LOD 1 bimodal (preserves dual-headlamp gap) at mid-range, LOD 2/3 single tile far away
    float NearPromote = max(1.0, Pod.RadiusAndPromote.y);
    bool  UseBimodal  = Bimodal && (Dist < NearPromote * 2.2) && (Pod.TilePack1.y > 0u) && (Pod.TilePack1.w > 0u);

    if (UseBimodal)
    {
        [unroll]
        for (uint P = 0u; P < 2u; ++P)
        {
            float4 AnchorRad = (P == 0u) ? Pod.Pole0AnchorAndRad : Pod.Pole1AnchorAndRad;
            uint   OrigPack  = (P == 0u) ? Pod.TilePack1.x : Pod.TilePack1.z;
            uint   TileRes   = (P == 0u) ? Pod.TilePack1.y : Pod.TilePack1.w;
            uint2  TileOrig  = uint2(OrigPack & 0xFFFFu, OrigPack >> 16u);

            float3 ToPole = AnchorRad.xyz - WorldPos;
            float  PDistSq = max(0.04, dot(ToPole, ToPole));
            float  InvPD   = rsqrt(PDistSq);
            float3 LDir    = ToPole * InvPD;
            float  NDotL   = max(0.0, dot(ShadeN, LDir));
            if (NDotL <= 0.0) continue;

            float3 Candela = SampleSurfelPodOctahedralTile(tPodAtlas, TileOrig, TileRes, -LDir);
            float3 Li      = Candela * (Win / PDistSq) * PodWeight;
            OutDiff += Li * NDotL;
            float  AngR = clamp(max(0.04, AnchorRad.w) * min(InvPD, 4.0), 0.015, 0.45);
            OutSpec += EvaluateSurfelKarisSpecular(ShadeN, ViewDir, LDir, Li, AngR, Mat);
        }
    }
    else
    {
        float  InvD    = 1.0 / Dist;
        float3 LDir    = ToCenter * InvD;
        float  NDotL   = max(0.0, dot(ShadeN, LDir));
        if (NDotL <= 0.0) return;

        bool   UseUltraFar = (Dist > NearPromote * 4.5) && ((Pod.TilePack0.y >> 16u) > 0u);
        uint   OrigPack    = UseUltraFar ? Pod.TilePack0.z : Pod.TilePack0.x;
        uint   TileRes     = UseUltraFar ? (Pod.TilePack0.y >> 16u) : (Pod.TilePack0.y & 0xFFFFu);
        uint2  TileOrig    = uint2(OrigPack & 0xFFFFu, OrigPack >> 16u);

        float3 Candela = SampleSurfelPodOctahedralTile(tPodAtlas, TileOrig, TileRes, -LDir);
        float3 Li      = Candela * (Win / DistSq) * PodWeight;
        OutDiff = Li * NDotL;
        float  AngR = clamp(max(0.06, Pod.RadiusAndPromote.z) * min(InvD, 3.0), 0.02, 0.50);
        OutSpec = EvaluateSurfelKarisSpecular(ShadeN, ViewDir, LDir, Li, AngR, Mat);
    }
}

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeEntry(uint3 Tid : SV_DispatchThreadID)
{
    uint2 Dims = uFrame.ViewportAndFrame.xy;
    if (Tid.x >= Dims.x || Tid.y >= Dims.y)
    {
        return;
    }

    int2   Px      = int2(Tid.xy);
    float4 NormDep = tGBufNormDep.Load(int3(Px, 0));
    if (NormDep.w <= 0.0 || NormDep.w >= 1.0e5)
    {
        outRawLocalDiff[Px] = float4(0.0, 0.0, 0.0, 0.0);
        outRawLocalSpec[Px] = float4(0.0, 0.0, 0.0, 1.0);
        outSunVisRaw[Px]    = float4(1.0, 0.0, 0.0, 0.0);
        return;
    }

    float4 PosMat   = tGBufPosMat.Load(int3(Px, 0));
    float4 GeomData = tGBufGeomNorm.Load(int3(Px, 0));
    float3 WorldPos = PosMat.xyz;
    uint   MetaWord = asuint(PosMat.w);
    uint   MatSlot  = MetaWord & 0xFFFFu;
    SurfelPbrMaterial Mat = UnpackSurfelMaterial(Materials, MatSlot, uFrame.GridAndVisMeta.z);

    if ((Mat.Flags & kSurfelMatFlagSkyDome) != 0u)
    {
        outRawLocalDiff[Px] = float4(0.0, 0.0, 0.0, 0.0);
        outRawLocalSpec[Px] = float4(0.0, 0.0, 0.0, 1.0);
        outSunVisRaw[Px]    = float4(1.0, 0.0, 0.0, 0.0);
        return;
    }

    float3 ShadeN  = normalize(NormDep.xyz);
    float3 GeomN   = normalize(GeomData.xyz);
    float3 ViewDir = normalize(uFrame.CamOriginTanX.xyz - WorldPos);

    uint   FrameIdx      = uFrame.ViewportAndFrame.z;
    uint   FlagsMask     = uint(uFrame.SkyGroundAndFlags.w + 0.5);
    bool   LightsChanged = ((FlagsMask & 128u)  != 0u);
    bool   SunMoved      = ((FlagsMask & 2048u) != 0u);
    bool   GeomMoved     = ((FlagsMask & 256u)  != 0u);
    bool   ShadowSettle  = ((FlagsMask & 4096u) != 0u);
    bool   MotionActive  = GeomMoved || LightsChanged || ShadowSettle;
    float  SoftnessScale = clamp(uFrame.QualityKnobs.y, 0.1, 2.5);
    float3 ShadowOrig    = WorldPos + GeomN * clamp(0.0025 + NormDep.w * 0.0005, 0.002, 0.015);

    uint   PackedMeta          = asuint(uFrame.SunIrradianceAndMode.w);
    uint   DirectMode          = PackedMeta & 3u;           // 0=HybridFourTier, 1=ExactDirectAll, 2=SunAndAnalytical
    uint   ActivePodCount      = (PackedMeta >> 4u) & 0xFFu;
    bool   StaticClipmapActive = ((PackedMeta & (1u << 12u)) != 0u) && (DirectMode != 1u);
    bool   SunEnabled          = ((PackedMeta & (1u << 13u)) != 0u);
    bool   EnablePodTier       = (ActivePodCount > 0u) && (DirectMode != 1u);
    bool   TraceLocalShadows   = (DirectMode != 2u);
    uint   LocalRayBudget      = clamp((PackedMeta >> 16u) & 0xFu, 1u, 4u);

    //==================================================================================================================
    // TIER 0: DEDICATED DIRECTIONAL SUN SHADOW RAY (100% Independent of Local Lights — Zero Trailing!)
    //==================================================================================================================
    float SunVisRaw        = 1.0;
    float SunBlockerDistM  = 0.0;
    if (SunEnabled)
    {
        float3 SunDir = normalize(uFrame.SunDirAndRadius.xyz);
        if (dot(SunDir, GeomN) <= -0.02 || dot(SunDir, ShadeN) <= 0.0)
        {
            SunVisRaw       = 0.0;
            SunBlockerDistM = 0.02;
        }
        else
        {
            // Lock to sharp deterministic sun center ray while Sun/objects are moving -> instant zero-ghost response!
            // When static, periodic 16-frame R2 disk jitter yields physically accurate contact-hardening penumbras via SVGF!
            bool   LockSunCenter = SunMoved || GeomMoved || ShadowSettle;
            float2 XiSun         = ComputeDeterministicShadowXi(Tid.xy, FrameIdx, 0u, LockSunCenter, false);
            float  AngR          = clamp(uFrame.SunDirAndRadius.w * SoftnessScale, 0.004, 0.25);
            float3 SunRayDir     = SunDir;
            if (!LockSunCenter && AngR > 0.005)
            {
                float3 T, B;
                SurfelBuildOrthonormalBasis(SunDir, T, B);
                float R   = sqrt(XiSun.x) * AngR;
                float Phi = kSurfelTau * XiSun.y;
                SunRayDir = normalize(SunDir + (T * cos(Phi) + B * sin(Phi)) * R);
            }
            SurfelShadowHit SunTr = TraceSurfelShadowTransmittance(
                CwbvhNodes, CwbvhTris, TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
                ShadowOrig, SunRayDir, 0.004, 250.0, true);
            SunVisRaw = dot(SunTr.Transmittance, float3(0.2126, 0.7152, 0.0722));
            if (SunTr.FirstBlockerT >= 0.0)
            {
                SunBlockerDistM = clamp(SunTr.FirstBlockerT, 0.01, 64.0);
            }
            else if (SunVisRaw > 0.01)
            {
                float ContactT = -1.0;
                float ContactV = EvaluateScreenContactVisibility(WorldPos, GeomN, NormDep.w, SunRayDir, 0.026, ContactT);
                if (ContactV < 0.5)
                {
                    SunVisRaw       *= ContactV;
                    SunBlockerDistM  = clamp(ContactT, 0.006, 0.03);
                }
                else
                {
                    SunBlockerDistM = 0.0;
                }
            }
        }
    }

    //==================================================================================================================
    // TIER 3 PRE-SAMPLE: STATIC TOROIDAL LIGHT CLIPMAP (Error-Guided Promotion Gate)
    //==================================================================================================================
    float3 StaticClipDiff  = float3(0.0);
    float3 StaticClipSpec  = float3(0.0);
    float  StaticCellError = 0.0;
    float  StaticPromoteW  = 1.0; // Default 1.0 when clipmap inactive -> all static lights go through Tier 1
    if (StaticClipmapActive)
    {
        SampleSurfelStaticClipmapZUp(
            tStaticFineIrr, tStaticFineDir, tStaticCoarseIrr, tStaticCoarseDir,
            uFrame, WorldPos, ShadeN, ViewDir, Mat,
            StaticClipDiff, StaticClipSpec, StaticCellError);
        float ErrGate  = max(0.02, uFrame.ClipmapCoarseAndGate.w);
        StaticPromoteW = smoothstep(ErrGate * 0.65, ErrGate * 1.45, StaticCellError);
    }

    //==================================================================================================================
    // TIER 1: NEAR-FIELD HERO LOCAL LIGHTS (Deterministic Top-4 Sort + Deterministic CWBVH8 Shadow Rays)
    //==================================================================================================================
    uint   LumCount = uFrame.SceneMeta.y;
    uint   TopIdx[4]  = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
    float  TopImp[4]  = { 0.0, 0.0, 0.0, 0.0 };
    float3 TopDiff[4] = { float3(0.0), float3(0.0), float3(0.0), float3(0.0) };
    float3 TopSpec[4] = { float3(0.0), float3(0.0), float3(0.0), float3(0.0) };

    float3 ResidualDiff = float3(0.0);
    float3 ResidualSpec = float3(0.0);

    for (uint Li = 0u; Li < LumCount; ++Li)
    {
        GpuSurfelLuminaire64 Lum = Luminaires[Li];
        uint Cat = uint(Lum.CenterAndCategory.w + 0.5);
        // Tier 0 handles Directional Sun exclusively — never duplicate inside local luminaire loop!
        if (Cat == 3u) continue;

        // Tier 2 / Tier 3 energy-conserving ownership weight
        uint  TierMeta  = LuminaireTierMeta[Li];
        uint  PodIdx    = TierMeta & 0xFFu;
        bool  IsStatic  = ((TierMeta & 0x100u) != 0u);
        float NearScale = 1.0;

        if (EnablePodTier && PodIdx < ActivePodCount)
        {
            GpuSurfelLightPod96 Pod = LightPods[PodIdx];
            float DistToPod  = length(Pod.CenterAndDiameter.xyz - WorldPos);
            float PromoteRad = max(1.0, Pod.RadiusAndPromote.y);
            NearScale = 1.0 - smoothstep(PromoteRad * 0.85, PromoteRad * 1.15, DistToPod);
            if (NearScale <= 0.001) continue; // Fully handled by Tier 2 baked Pod texture read!
        }
        else if (StaticClipmapActive && IsStatic)
        {
            float PromoteM  = max(1.5, float(TierMeta >> 16u) * 0.01);
            float DistL     = length(Lum.CenterAndCategory.xyz - WorldPos);
            float DistNearW = 1.0 - smoothstep(PromoteM * 0.85, PromoteM * 1.15, DistL);
            NearScale = max(StaticPromoteW, DistNearW);
            if (NearScale <= 0.001) continue; // Fully handled by Tier 3 Static Toroidal Clipmap!
        }

        SurfelDirectEvalPair Ev = EvaluateSurfelLuminaireUnoccluded(Lum, IesProfiles, uFrame.SceneMeta.w, WorldPos, ShadeN, ViewDir, Mat, true);
        if (Ev.Importance <= 1.0e-5) continue;

        float3 DiffW = Ev.DiffuseIrradiance * NearScale;
        float3 SpecW = Ev.SpecularRadiance  * NearScale;
        float  ImpW  = Ev.Importance        * NearScale;

        // Deterministic Top-4 insertion sort (zero random selection!)
        if (ImpW > TopImp[0])
        {
            if (TopIdx[3] != 0xFFFFFFFFu) { ResidualDiff += TopDiff[3]; ResidualSpec += TopSpec[3]; }
            TopIdx[3] = TopIdx[2]; TopImp[3] = TopImp[2]; TopDiff[3] = TopDiff[2]; TopSpec[3] = TopSpec[2];
            TopIdx[2] = TopIdx[1]; TopImp[2] = TopImp[1]; TopDiff[2] = TopDiff[1]; TopSpec[2] = TopSpec[1];
            TopIdx[1] = TopIdx[0]; TopImp[1] = TopImp[0]; TopDiff[1] = TopDiff[0]; TopSpec[1] = TopSpec[0];
            TopIdx[0] = Li;        TopImp[0] = ImpW;      TopDiff[0] = DiffW;      TopSpec[0] = SpecW;
        }
        else if (ImpW > TopImp[1])
        {
            if (TopIdx[3] != 0xFFFFFFFFu) { ResidualDiff += TopDiff[3]; ResidualSpec += TopSpec[3]; }
            TopIdx[3] = TopIdx[2]; TopImp[3] = TopImp[2]; TopDiff[3] = TopDiff[2]; TopSpec[3] = TopSpec[2];
            TopIdx[2] = TopIdx[1]; TopImp[2] = TopImp[1]; TopDiff[2] = TopDiff[1]; TopSpec[2] = TopSpec[1];
            TopIdx[1] = Li;        TopImp[1] = ImpW;      TopDiff[1] = DiffW;      TopSpec[1] = SpecW;
        }
        else if (ImpW > TopImp[2])
        {
            if (TopIdx[3] != 0xFFFFFFFFu) { ResidualDiff += TopDiff[3]; ResidualSpec += TopSpec[3]; }
            TopIdx[3] = TopIdx[2]; TopImp[3] = TopImp[2]; TopDiff[3] = TopDiff[2]; TopSpec[3] = TopSpec[2];
            TopIdx[2] = Li;        TopImp[2] = ImpW;      TopDiff[2] = DiffW;      TopSpec[2] = SpecW;
        }
        else if (ImpW > TopImp[3])
        {
            if (TopIdx[3] != 0xFFFFFFFFu) { ResidualDiff += TopDiff[3]; ResidualSpec += TopSpec[3]; }
            TopIdx[3] = Li;        TopImp[3] = ImpW;      TopDiff[3] = DiffW;      TopSpec[3] = SpecW;
        }
        else
        {
            ResidualDiff += DiffW;
            ResidualSpec += SpecW;
        }
    }

    // Deterministic CWBVH8 Shadow Ray Evaluation on Top-K Near Lights (zero stochastic light-choice flicker!)
    float3 ShadowedLocalDiff = float3(0.0);
    float3 ShadowedLocalSpec = float3(0.0);
    float  UnoccludedLumaSum = 0.0;
    float  ShadowedLumaSum   = 0.0;
    float  PenumbraWidthSum  = 0.0;
    float  BlockerWeightSum  = 0.0;

    // Keep physical area/orb/tube penumbra sampling active continuously (including gizmo/vehicle motion, smoothed by blocker-guided SVGF!)
    bool   LockLocalCenter = false;
    float3 KeyVis          = float3(1.0);

    [loop]
    for (uint Slot = 0u; Slot < 4u; ++Slot)
    {
        uint Li = TopIdx[Slot];
        if (Li == 0xFFFFFFFFu) continue;

        float3 Vis = float3(1.0);
        // Trace exact deterministic shadow ray for every slot within LocalRayBudget (skipping negligible <4% tail lights)
        bool ShouldTrace = TraceLocalShadows &&
                           (Slot < LocalRayBudget) &&
                           (Slot == 0u || TopImp[Slot] > TopImp[0] * 0.04);

        if (ShouldTrace)
        {
            GpuSurfelLuminaire64 LumS = Luminaires[Li];
            float2 Xi = ComputeDeterministicShadowXi(Tid.xy, FrameIdx, Slot + 1u, LockLocalCenter, MotionActive);
            SurfelEmitterSample Sp = SampleSurfelLuminaireShadowRay(LumS, ShadowOrig, Xi, SoftnessScale);
            if (dot(Sp.RayDir, GeomN) <= -0.08)
            {
                Vis = float3(0.0);
            }
            else
            {
                // Hero local key light (Slot 0) evaluates ThinGlass transmittance + closest blocker <= 0.50 m + screen contact;
                // secondary local fill lights (Slots 1..3) terminate on first AnyHit while still recording FirstBlockerT for PCSS Wp!
                bool HeroSlot = (Slot == 0u);
                SurfelShadowHit Tr = TraceSurfelShadowTransmittance(
                    CwbvhNodes, CwbvhTris, TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
                    ShadowOrig, Sp.RayDir, 0.004, Sp.RayDist, HeroSlot);
                Vis            = Tr.Transmittance;
                float BlockerT = Tr.FirstBlockerT;
                if (HeroSlot && BlockerT < 0.0 && dot(Vis, float3(0.3333)) > 0.25)
                {
                    float ContactT = -1.0;
                    float ContactV = EvaluateScreenContactVisibility(WorldPos, GeomN, NormDep.w, Sp.RayDir, Sp.RayDist, ContactT);
                    if (ContactV < 0.5)
                    {
                        Vis      *= ContactV;
                        BlockerT  = ContactT;
                    }
                }
                if (BlockerT >= 0.0)
                {
                    // Exact PCSS receiver-to-blocker ratio: 0 m penumbra at contact (BlockerT -> Sp.RayDist), wide penumbra near emitter!
                    // Note: shadow ray travels FROM receiver (Origin, T=0) TO emitter (T=Sp.RayDist), so BlockerT IS receiver-to-blocker distance!
                    float RecvToBlocker = clamp(BlockerT, 0.005, Sp.RayDist);
                    float LightToBlock  = max(0.08, Sp.RayDist - RecvToBlocker);
                    float Wp = clamp((RecvToBlocker / LightToBlock) * Sp.SourceRadius * 1.15, 0.002, 1.5);
                    PenumbraWidthSum += Wp * TopImp[Slot];
                    BlockerWeightSum += TopImp[Slot];
                }
            }
            if (Slot == 0u) KeyVis = Vis;
        }
        else if (TraceLocalShadows && Slot > 0u)
        {
            // Untraced low-energy slot (#3/#4 when budget == 2): conservatively share gentle local occlusion
            Vis = lerp(float3(0.35), float3(1.0), KeyVis);
        }

        float3 D = TopDiff[Slot] * Vis;
        ShadowedLocalDiff += D;
        ShadowedLocalSpec += TopSpec[Slot] * Vis;
        UnoccludedLumaSum += dot(TopDiff[Slot], float3(0.2126, 0.7152, 0.0722));
        ShadowedLumaSum   += dot(D,             float3(0.2126, 0.7152, 0.0722));
    }

    float LocalScalarVis = (UnoccludedLumaSum > 1.0e-4) ? saturate(ShadowedLumaSum / max(1.0e-4, UnoccludedLumaSum)) : 1.0;
    float ResidScale     = lerp(0.30, 1.0, LocalScalarVis);
    ShadowedLocalDiff += ResidualDiff * ResidScale;
    ShadowedLocalSpec += ResidualSpec * ResidScale;

    float Tier1ShadowedLuma = dot(ShadowedLocalDiff, float3(0.2126, 0.7152, 0.0722));
    float PromotedLuma      = 0.0;

    //==================================================================================================================
    // TIER 2: MID/FAR BAKED OCTAHEDRAL LIGHT PODS (CubeGridPodAtlas — 1-2 Bleed-Free Texture Loads!)
    //==================================================================================================================
    if (EnablePodTier)
    {
        for (uint Pi = 0u; Pi < ActivePodCount; ++Pi)
        {
            GpuSurfelLightPod96 Pod = LightPods[Pi];
            float DistToPod  = length(Pod.CenterAndDiameter.xyz - WorldPos);
            float PromoteRad = max(1.0, Pod.RadiusAndPromote.y);
            if (DistToPod >= Pod.RadiusAndPromote.x) continue;

            float PodWeight = smoothstep(PromoteRad * 0.85, PromoteRad * 1.15, DistToPod);
            if (PodWeight <= 0.001) continue; // Fully handled by Tier 1 near-field!

            float3 PodDiff, PodSpec;
            EvaluateTier2BakedPod(Pod, WorldPos, ShadeN, ViewDir, Mat, PodWeight, PodDiff, PodSpec);
            ShadowedLocalDiff += PodDiff;
            ShadowedLocalSpec += PodSpec;
            PromotedLuma      += dot(PodDiff, float3(0.2126, 0.7152, 0.0722));
        }
    }

    //==================================================================================================================
    // TIER 3: STATIC 2-CASCADE TOROIDAL LIGHT CLIPMAP (Energy-Conserving 1 - StaticPromoteW Blend)
    //==================================================================================================================
    if (StaticClipmapActive && (1.0 - StaticPromoteW) > 0.001)
    {
        float ClipW = 1.0 - StaticPromoteW;
        ShadowedLocalDiff += StaticClipDiff * ClipW;
        ShadowedLocalSpec += StaticClipSpec * ClipW;
        PromotedLuma      += dot(StaticClipDiff * ClipW, float3(0.2126, 0.7152, 0.0722));
    }

    float AvgWorldPenumbra  = (BlockerWeightSum > 1.0e-5) ? (PenumbraWidthSum / BlockerWeightSum) : 0.0;
    float TotalLocalLuma    = Tier1ShadowedLuma + PromotedLuma;
    float TierPromotedShare = (TotalLocalLuma > 1.0e-5) ? saturate(PromotedLuma / TotalLocalLuma) : 0.0;

    outRawLocalDiff[Px] = float4(min(ShadowedLocalDiff, float3(64.0)), AvgWorldPenumbra);
    outRawLocalSpec[Px] = float4(min(ShadowedLocalSpec, float3(64.0)), LocalScalarVis);
    outSunVisRaw[Px]    = float4(saturate(SunVisRaw), SunBlockerDistM, AvgWorldPenumbra, TierPromotedShare);
}
