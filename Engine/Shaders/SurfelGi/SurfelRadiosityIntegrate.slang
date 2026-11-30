/*============================================================================================================================================
                                                    SURFELRADIOSITYINTEGRATE.SLANG
============================================================================================================================================*/
// Pass 2b: 3D World Surfel Multi-Bounce Radiosity + Coplanar Spatial Diffusion + Variance-Contracting SH1 Accumulation (@numthreads(64, 1, 1))
// 1:1 port of AutoSpace HTML SurfelRadiosityIntegrate.wgsl with CWBVH8 tracing & bounded zero-firefly self-emission clamp.

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms>   uFrame;
[[vk::binding(1, 0)]]  StructuredBuffer<float4>                   CwbvhNodes;
[[vk::binding(2, 0)]]  StructuredBuffer<float4>                   CwbvhTris;
[[vk::binding(3, 0)]]  StructuredBuffer<GpuCwbvhTriShading64>     CwbvhShading;
[[vk::binding(4, 0)]]  StructuredBuffer<GpuCwbvhTlasNode32>       TlasNodes;
[[vk::binding(5, 0)]]  StructuredBuffer<GpuCwbvhTlasInstance128>  TlasInstances;
[[vk::binding(6, 0)]]  StructuredBuffer<uint>                     TlasPrimIndices;
[[vk::binding(7, 0)]]  StructuredBuffer<GpuSurfelMaterial80>      Materials;
[[vk::binding(8, 0)]]  StructuredBuffer<GpuSurfelLuminaire64>     Luminaires;
[[vk::binding(9, 0)]]  StructuredBuffer<float>                    IesProfiles;
[[vk::binding(10, 0)]] StructuredBuffer<float4>                   sSurfelGeometry;
[[vk::binding(11, 0)]] StructuredBuffer<uint>                     sSurfelGrid;
[[vk::binding(12, 0)]] StructuredBuffer<float4>                   sSurfelIrrRead;
[[vk::binding(13, 0)]] RWStructuredBuffer<float4>                 sSurfelIrrWrite;

[shader("compute")]
[numthreads(64, 1, 1)]
void ComputeEntry(uint3 Tid : SV_DispatchThreadID)
{
    uint SurfelIdx   = Tid.x;
    uint SurfelCount = uFrame.SceneMeta.z;
    if (SurfelIdx >= SurfelCount)
    {
        return;
    }

    uint  FrameIdx        = uFrame.ViewportAndFrame.z;
    uint  FlagsMask       = uint(uFrame.SkyGroundAndFlags.w + 0.5);
    float ModeFlag        = uFrame.ClipmapMeta.w;
    bool  IsWarmup        = (ModeFlag > 0.5) || ((FlagsMask & 32u) != 0u);
    bool  IsDynamicChange = (ModeFlag < -0.5) || ((FlagsMask & 16u) != 0u);
    bool  LumTopoChanged  = ((FlagsMask & 64u) != 0u);
    bool  LightsChanged   = ((FlagsMask & 128u) != 0u);
    bool  GeomMoved       = ((FlagsMask & 256u) != 0u);
    bool  AnyMove         = LumTopoChanged || LightsChanged || GeomMoved;
    bool  ResetCloud      = IsWarmup && (FrameIdx == 0u);
    uint  IBase           = SurfelIdx * 4u;

    float PrevSampCount = sSurfelIrrRead[IBase + 0u].w;
    bool  IsFresh       = (PrevSampCount < 8.0);
    // Adaptive convergence stagger:
    //   Warmup/Fresh -> 1/1; Motion/Converging -> 1/4 (2x faster Pass 2b during drags, zero strobe!);
    //   Steady-State (>=24) -> 1/8 (~0.25 ms GPU)
    uint StaggerMask  = 3u;
    uint StaggerShift = 2u;
    if (!IsWarmup && !IsFresh && !AnyMove && !IsDynamicChange && PrevSampCount >= 24.0)
    {
        StaggerMask  = 7u;
        StaggerShift = 3u;
    }
    if (!IsWarmup && !IsFresh && ((SurfelIdx & StaggerMask) != (FrameIdx & StaggerMask)))
    {
        sSurfelIrrWrite[IBase + 0u] = sSurfelIrrRead[IBase + 0u];
        sSurfelIrrWrite[IBase + 1u] = sSurfelIrrRead[IBase + 1u];
        sSurfelIrrWrite[IBase + 2u] = sSurfelIrrRead[IBase + 2u];
        sSurfelIrrWrite[IBase + 3u] = sSurfelIrrRead[IBase + 3u];
        return;
    }

    uint   GBase = SurfelIdx * 3u;
    float4 G0    = sSurfelGeometry[GBase + 0u];
    float4 G1    = sSurfelGeometry[GBase + 1u];
    float4 G2    = sSurfelGeometry[GBase + 2u];

    float3 SPos = G0.xyz;
    float  SRad = G0.w;
    if (SRad <= 0.0)
    {
        sSurfelIrrWrite[IBase + 0u] = float4(0.0);
        sSurfelIrrWrite[IBase + 1u] = float4(0.0);
        sSurfelIrrWrite[IBase + 2u] = float4(0.0);
        sSurfelIrrWrite[IBase + 3u] = float4(0.0);
        return;
    }

    float3 SNorm           = normalize(G1.xyz);
    float3 DiffReflectance = G2.xyz;
    uint   MetaWord        = asuint(G2.w);
    uint   MatSlot         = MetaWord & 0x0FFFu;
    uint   SInst           = MetaWord >> 16u;
    SurfelPbrMaterial SMat = UnpackSurfelMaterial(Materials, MatSlot, uFrame.GridAndVisMeta.z);

    // Exact per-surfel monotonic step counter matching StaggerShift -> zero repeated R2 ray pairs!
    uint   StepCounter = IsWarmup ? FrameIdx : (FrameIdx >> StaggerShift);
    uint   SeedBase    = SurfelPcgHash(SurfelIdx * 9781u + 31u);
    float2 Jitter2D    = float2(SurfelHashToUnit(SeedBase), SurfelHashToUnit(SeedBase ^ 0x9E3779B9u));
    float3 RayOrigin   = SPos + SNorm * max(0.008, SRad * 0.030);

    // 1. Direct & Emissive Next-Event Estimation (deterministic Top-2 traced + 0.45 residual -> zero light-flip strobe!)
    uint   LumCount = uFrame.SceneMeta.y;
    uint2  TopIdx   = uint2(0xFFFFFFFFu, 0xFFFFFFFFu);
    float2 TopImp   = float2(0.0);
    float3 TopDiff[2];
    TopDiff[0] = float3(0.0); TopDiff[1] = float3(0.0);
    float3 ResidualUnshadowed = float3(0.0);

    for (uint Li = 0u; Li < LumCount; ++Li)
    {
        GpuSurfelLuminaire64 Lum = Luminaires[Li];
        float3 DiffIrr = EvaluateSurfelLuminaireDiffuse(Lum, IesProfiles, uFrame.SceneMeta.w, SPos, SNorm);
        float  Imp     = dot(DiffIrr, float3(0.2126, 0.7152, 0.0722));
        if (Imp <= 1.0e-4) continue;

        if (Imp > TopImp.x)
        {
            if (TopIdx.y != 0xFFFFFFFFu) ResidualUnshadowed += TopDiff[1] * 0.45;
            TopIdx.y = TopIdx.x; TopImp.y = TopImp.x; TopDiff[1] = TopDiff[0];
            TopIdx.x = Li;       TopImp.x = Imp;      TopDiff[0] = DiffIrr;
        }
        else if (Imp > TopImp.y)
        {
            if (TopIdx.y != 0xFFFFFFFFu) ResidualUnshadowed += TopDiff[1] * 0.45;
            TopIdx.y = Li;       TopImp.y = Imp;      TopDiff[1] = DiffIrr;
        }
        else
        {
            ResidualUnshadowed += DiffIrr * 0.45;
        }
    }

    // Trace deterministic Top-2 NEE CWBVH8 shadow rays through ONE shared traversal site
    float3 DirectNeeIrr = ResidualUnshadowed;
    [loop]
    for (uint Sr = 0u; Sr < 2u; ++Sr)
    {
        uint Li = (Sr == 0u) ? TopIdx.x : TopIdx.y;
        if (Li == 0xFFFFFFFFu) continue;
        GpuSurfelLuminaire64 LumS = Luminaires[Li];
        float2 Xi = SurfelSampleR2((StepCounter & 31u) * 2u + Sr, Jitter2D);
        SurfelEmitterSample Sp = SampleSurfelLuminaireShadowRay(LumS, RayOrigin, Xi, uFrame.QualityKnobs.y);
        if (dot(Sp.RayDir, SNorm) > -0.05)
        {
            SurfelShadowHit Sh = TraceSurfelShadowTransmittance(
                CwbvhNodes, CwbvhTris, TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
                RayOrigin, Sp.RayDir, 0.006, Sp.RayDist);
            DirectNeeIrr += TopDiff[Sr] * Sh.Transmittance;
        }
    }

    // 2. Cosine-Weighted Hemisphere CWBVH8 Multi-Bounce Indirect Rays -> SH1
    float3 IndL0  = float3(0.0);
    float3 IndL1x = float3(0.0);
    float3 IndL1y = float3(0.0);
    float3 IndL1z = float3(0.0);

    uint  CfgRays   = clamp(uint(uFrame.GiTraceKnobs.x + 0.5), 1u, 24u);
    uint  RayCount  = IsWarmup ? max(2u, CfgRays) : CfgRays;
    float MaxGiDist = clamp(uFrame.GiTraceKnobs.y, 4.0, 120.0);
    float DiffKnob  = clamp(uFrame.GiTraceKnobs.z, 0.0, 0.75);
    float InvRayW   = kSurfelPi / float(RayCount);
    float BounceBst = clamp(uFrame.QualityKnobs.x, 0.0, 2.5);

    if (!ResetCloud)
    {
        for (uint R = 0u; R < RayCount; ++R)
        {
            float2 Xi     = SurfelSampleR2((StepCounter & 63u) * RayCount + R, Jitter2D);
            float3 RayDir = SurfelSampleCosineHemisphere(Xi, SNorm);
            SurfelRayHit Hit = TraceSurfelClosestHit(
                CwbvhNodes, CwbvhTris, CwbvhShading,
                TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
                Materials, uFrame.GridAndVisMeta.z,
                RayOrigin, RayDir, 0.012, MaxGiDist, true);

            float3 IncomingLi = float3(0.0);
            if (Hit.Hit)
            {
                SurfelPbrMaterial HitMat = UnpackSurfelMaterial(Materials, Hit.MatSlot, uFrame.GridAndVisMeta.z);
                if ((HitMat.Flags & kSurfelMatFlagSkyDome) != 0u)
                {
                    IncomingLi = EvaluateSurfelSkyEnvironment(uFrame, RayDir);
                }
                else
                {
                    SurfelGatherResult PrevB = EvaluateWorldSurfelGi(
                        uFrame, sSurfelGeometry, sSurfelGrid, sSurfelIrrRead,
                        Hit.WorldPos, Hit.WorldNormal, Hit.GeomNormal, Hit.InstIdx, false);
                    // Triangle-exact bounded self-emission on genuine line-of-sight emissive hits (never smeared onto 62 cm surfels!)
                    float3 TriEmit = min(HitMat.Emission * 0.035, float3(0.24));
                    IncomingLi = PrevB.TotalRadiosity * min(1.30, BounceBst) + TriEmit;
                }
            }
            else
            {
                IncomingLi = EvaluateSurfelSkyEnvironment(uFrame, RayDir);
            }

            // Hue-preserving soft firefly knee (> 6.0) prevents single-ray emissive-surface spikes
            float LiLuma = dot(IncomingLi, float3(0.2126, 0.7152, 0.0722));
            if (LiLuma > 6.0)
            {
                IncomingLi *= (6.0 + log2(1.0 + (LiLuma - 6.0) * 0.25)) / LiLuma;
            }
            float3 WeightedIrr = IncomingLi * InvRayW;
            IndL0  += WeightedIrr;
            IndL1x += WeightedIrr * RayDir.x;
            IndL1y += WeightedIrr * RayDir.y;
            IndL1z += WeightedIrr * RayDir.z;
        }

        // 3. Coplanar Neighbor Surfel Diffusion (also active on warmup FrameIdx >= 2u so low-ray software warmups stay smooth!)
        if (DiffKnob > 0.005 && (!IsWarmup || (FrameIdx >= 2u)))
        {
            SurfelGatherResult Neigh = EvaluateWorldSurfelGi(
                uFrame, sSurfelGeometry, sSurfelGrid, sSurfelIrrRead,
                SPos, SNorm, SNorm, SInst, false);
            if (Neigh.ActiveCount >= 2u && Neigh.Coverage > 0.35)
            {
                float DiffBlend = IsWarmup ? min(0.55, DiffKnob * 1.25) : (DiffKnob * 0.75);
                IndL0 = lerp(IndL0, Neigh.Irradiance, DiffBlend);
            }
        }
    }

    // Do NOT smear coarse-surfel self-emission onto 0.31m surfels: high-flux emissive clusters (vehicle
    // headlights/taillights, orbs, fixtures) are already evaluated via exact oriented NEE luminaires and
    // triangle-exact hemisphere hits above — preventing giant red/white taillight/headlight bleed halos!
    float3 SampleTotRad = min(float3(22.0), (DiffReflectance * kSurfelInvPi) * (DirectNeeIrr + IndL0));

    // 4. Variance-Contracting Progressive Accumulation (Decoupled Indirect vs Direct+Total Alphas)
    if (ResetCloud)
    {
        sSurfelIrrWrite[IBase + 0u] = float4(0.0, 0.0, 0.0, 1.0);
        sSurfelIrrWrite[IBase + 1u] = float4(0.0, 0.0, 0.0, SampleTotRad.x);
        sSurfelIrrWrite[IBase + 2u] = float4(0.0, 0.0, 0.0, SampleTotRad.y);
        sSurfelIrrWrite[IBase + 3u] = float4(0.0, 0.0, 0.0, SampleTotRad.z);
    }
    else
    {
        float4 Prev0 = sSurfelIrrRead[IBase + 0u];
        float4 Prev1 = sSurfelIrrRead[IBase + 1u];
        float4 Prev2 = sSurfelIrrRead[IBase + 2u];
        float4 Prev3 = sSurfelIrrRead[IBase + 3u];
        float3 PrevTot = float3(Prev1.w, Prev2.w, Prev3.w);

        float SampleCap   = LumTopoChanged ? 4.0 : (LightsChanged ? 10.0 : (GeomMoved ? 14.0 : (IsDynamicChange ? 18.0 : 240.0)));
        float PrevSamples = min(Prev0.w, SampleCap);
        float NextSamples = min(240.0, PrevSamples + 1.0);
        float AlphaInd    = IsWarmup ? ((FrameIdx <= 1u) ? 1.0  : (1.0 / float(FrameIdx))) : (1.0 / NextSamples);
        float AlphaTot    = IsWarmup
            ? ((FrameIdx <= 1u) ? 1.0 : (1.0 / float(FrameIdx)))
            : max(AlphaInd, LumTopoChanged ? 0.55 : (LightsChanged ? 0.30 : (GeomMoved ? 0.22 : AlphaInd)));

        float3 Next0   = lerp(Prev0.xyz, IndL0,  AlphaInd);
        float3 NextX   = lerp(Prev1.xyz, IndL1x, AlphaInd);
        float3 NextY   = lerp(Prev2.xyz, IndL1y, AlphaInd);
        float3 NextZ   = lerp(Prev3.xyz, IndL1z, AlphaInd);
        float3 NextTot = lerp(PrevTot, SampleTotRad, AlphaTot);

        sSurfelIrrWrite[IBase + 0u] = float4(Next0, NextSamples);
        sSurfelIrrWrite[IBase + 1u] = float4(NextX, NextTot.x);
        sSurfelIrrWrite[IBase + 2u] = float4(NextY, NextTot.y);
        sSurfelIrrWrite[IBase + 3u] = float4(NextZ, NextTot.z);
    }
}
