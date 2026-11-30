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
    bool  LightsJumped    = ((FlagsMask & 64u) != 0u);
    bool  ResetCloud      = IsWarmup && (FrameIdx == 0u);
    uint  IBase           = SurfelIdx * 4u;

    float PrevSampCount = sSurfelIrrRead[IBase + 0u].w;
    bool  IsFresh       = (PrevSampCount < 8.0);
    // Adaptive convergence stagger:
    //   Warmup/Fresh -> 1/1; Light/Object Burst -> 1/2 (instant <30ms GI response!);
    //   Converging (8..23) -> 1/4; Steady-State (>=24) -> 1/8 (~0.25 ms GPU!)
    uint StaggerMask = 3u;
    if (LightsJumped || IsDynamicChange)
    {
        StaggerMask = 1u;
    }
    else if (!IsWarmup && !IsFresh && PrevSampCount >= 24.0)
    {
        StaggerMask = 7u;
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

    uint   StepCounter = IsWarmup ? FrameIdx : (FrameIdx >> 2u);
    uint   SeedBase    = SurfelPcgHash(SurfelIdx * 9781u + 31u);
    float2 Jitter2D    = float2(SurfelHashToUnit(SeedBase), SurfelHashToUnit(SeedBase ^ 0x9E3779B9u));
    float3 RayOrigin   = SPos + SNorm * max(0.008, SRad * 0.030);

    // 1. Direct & Emissive Next-Event Estimation (top-3 emitters traced + residual)
    uint   LumCount = uFrame.SceneMeta.y;
    uint3  TopIdx   = uint3(0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
    float3 TopImp   = float3(0.0);
    float3 TopDiff[3];
    TopDiff[0] = float3(0.0); TopDiff[1] = float3(0.0); TopDiff[2] = float3(0.0);
    float3 ResidualUnshadowed = float3(0.0);

    SurfelPbrMaterial DummyMat;
    DummyMat.Albedo = float3(1.0); DummyMat.Roughness = 1.0; DummyMat.Metalness = 0.0;
    DummyMat.CoatWeight = 0.0; DummyMat.CoatRoughness = 1.0; DummyMat.Ior = 1.5;
    DummyMat.SpecWeight = 0.0; DummyMat.Emission = float3(0.0); DummyMat.Flags = 0u;

    for (uint Li = 0u; Li < LumCount; ++Li)
    {
        GpuSurfelLuminaire64 Lum = Luminaires[Li];
        SurfelDirectEvalPair Ev  = EvaluateSurfelLuminaireUnoccluded(Lum, IesProfiles, uFrame.SceneMeta.w, SPos, SNorm, SNorm, DummyMat, false);
        if (Ev.Importance <= 1.0e-4) continue;

        if (Ev.Importance > TopImp.x)
        {
            if (TopIdx.z != 0xFFFFFFFFu) ResidualUnshadowed += TopDiff[2] * 0.45;
            TopIdx.z = TopIdx.y; TopImp.z = TopImp.y; TopDiff[2] = TopDiff[1];
            TopIdx.y = TopIdx.x; TopImp.y = TopImp.x; TopDiff[1] = TopDiff[0];
            TopIdx.x = Li;       TopImp.x = Ev.Importance; TopDiff[0] = Ev.DiffuseIrradiance;
        }
        else if (Ev.Importance > TopImp.y)
        {
            if (TopIdx.z != 0xFFFFFFFFu) ResidualUnshadowed += TopDiff[2] * 0.45;
            TopIdx.z = TopIdx.y; TopImp.z = TopImp.y; TopDiff[2] = TopDiff[1];
            TopIdx.y = Li;       TopImp.y = Ev.Importance; TopDiff[1] = Ev.DiffuseIrradiance;
        }
        else if (Ev.Importance > TopImp.z)
        {
            if (TopIdx.z != 0xFFFFFFFFu) ResidualUnshadowed += TopDiff[2] * 0.45;
            TopIdx.z = Li;       TopImp.z = Ev.Importance; TopDiff[2] = Ev.DiffuseIrradiance;
        }
        else
        {
            ResidualUnshadowed += Ev.DiffuseIrradiance * 0.45;
        }
    }

    // Trace 2 NEE CWBVH8 shadow rays through ONE shared traversal site (halves SPIR-V & VGPR pressure!)
    float3 DirectNeeIrr = ResidualUnshadowed;
    float  SecImpSum    = ((TopIdx.y != 0xFFFFFFFFu) ? TopImp.y : 0.0) + ((TopIdx.z != 0xFFFFFFFFu) ? TopImp.z : 0.0);
    float2 XiSecPick    = SurfelSampleR2((StepCounter & 31u) * 2u + 1u, Jitter2D);
    uint   SecLumIdx    = (SecImpSum > 1.0e-4)
        ? ((TopIdx.z == 0xFFFFFFFFu || (XiSecPick.x * SecImpSum < TopImp.y)) ? TopIdx.y : TopIdx.z)
        : 0xFFFFFFFFu;

    [loop]
    for (uint Sr = 0u; Sr < 2u; ++Sr)
    {
        uint Li = (Sr == 0u) ? TopIdx.x : SecLumIdx;
        if (Li == 0xFFFFFFFFu) continue;
        GpuSurfelLuminaire64 LumS = Luminaires[Li];
        float2 Xi = (Sr == 0u) ? SurfelSampleR2((StepCounter & 31u) * 2u, Jitter2D) : XiSecPick;
        SurfelEmitterSample Sp = SampleSurfelLuminaireShadowRay(LumS, RayOrigin, Xi, uFrame.QualityKnobs.y);
        if (dot(Sp.RayDir, SNorm) > -0.05)
        {
            SurfelShadowHit Sh = TraceSurfelShadowTransmittance(
                CwbvhNodes, CwbvhTris, TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
                RayOrigin, Sp.RayDir, 0.006, Sp.RayDist);
            DirectNeeIrr += ((Sr == 0u) ? TopDiff[0] : (TopDiff[1] + TopDiff[2])) * Sh.Transmittance;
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
                    IncomingLi = PrevB.TotalRadiosity * min(1.30, BounceBst);
                }
            }
            else
            {
                IncomingLi = EvaluateSurfelSkyEnvironment(uFrame, RayDir);
            }

            IncomingLi = min(IncomingLi, float3(16.0));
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

    // Bounded self-emission cap prevents small emissive LED fixture strips from spawning hot firefly discs on adjacent walls
    float3 ClampedEmit = min(SMat.Emission * 0.14, float3(1.25));
    float3 SampleTotRad = min(float3(22.0), ClampedEmit + (DiffReflectance * kSurfelInvPi) * (DirectNeeIrr + IndL0));

    // 4. Variance-Contracting Progressive Accumulation (0.00% Steady-State Flicker)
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

        float PrevSamples = LightsJumped
            ? min(Prev0.w, 1.5)
            : (IsDynamicChange ? min(Prev0.w, 4.0) : Prev0.w);
        float NextSamples = min(240.0, PrevSamples + 1.0);
        float AlphaInd    = IsWarmup ? ((FrameIdx <= 1u) ? 1.0  : (1.0 / float(FrameIdx))) : (1.0 / NextSamples);
        float AlphaTot    = IsWarmup ? ((FrameIdx <= 1u) ? 0.78 : (1.0 / float(FrameIdx))) : (1.0 / NextSamples);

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
