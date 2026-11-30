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
[[vk::binding(14, 0)]] RWStructuredBuffer<float4>                 sSurfelMsme;       // P1: [0]=(ShortMean.rgb, Variance), [1]=(LongY, LongY2, Inconsistency, BlendDelay)
[[vk::binding(15, 0)]] RWStructuredBuffer<float4>                 sSurfelDepthAtlas; // P2: 4x4 MSM4 radial depth atlas (16 x float4 per surfel)
[[vk::binding(16, 0)]] RWStructuredBuffer<float>                  sSurfelGuide;      // P2: 6x6 guided hemisphere directional luminance weights (36 x float per surfel)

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
    uint  MBase           = SurfelIdx * 2u;

    float  PrevSampCount  = sSurfelIrrRead[IBase + 0u].w;
    float4 PrevMsme0      = ResetCloud ? float4(0.0, 0.0, 0.0, 0.05) : sSurfelMsme[MBase + 0u];
    float4 PrevMsme1      = ResetCloud ? float4(0.0, 0.0, 0.0, 0.0)  : sSurfelMsme[MBase + 1u];
    float  PrevVariance   = max(1.0e-5, PrevMsme0.w);
    float  PrevIncon      = saturate(PrevMsme1.z);
    bool   IsFresh        = (PrevSampCount < 8.0);
    bool   HighPriority   = (PrevVariance > 0.08) || (PrevIncon > 0.35);

    // P1 Variance-Driven Adaptive Cadence (SurfelPlus / GIBS 2):
    //   Warmup/Fresh -> 1/1; High-Variance or Locally Inconsistent -> 1/2;
    //   Motion/Converging -> 1/4; Converged Quiet Steady-State -> 1/8
    uint StaggerMask  = 3u;
    uint StaggerShift = 2u;
    if (HighPriority && !IsWarmup && !IsFresh)
    {
        StaggerMask  = 1u;
        StaggerShift = 1u;
    }
    else if (!IsWarmup && !IsFresh && !AnyMove && !IsDynamicChange && PrevSampCount >= 24.0 && PrevVariance < 0.025 && PrevIncon < 0.15)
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
    // P2: Per-surfel ray-bias error (EA GIBS2) stored in G1.w prevents both self-intersection acne & thin-ceiling leaks
    float  RayBias     = clamp((G1.w > 1.0e-4) ? G1.w : max(0.008, SRad * 0.030), 0.006, max(0.095, SRad * 0.30));
    float3 RayOrigin   = SPos + SNorm * RayBias;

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

    // 2. Cosine-Weighted Hemisphere CWBVH8 Multi-Bounce Indirect Rays -> SH1 (P1 Variance-Driven Ray Allocation!)
    float3 IndL0  = float3(0.0);
    float3 IndL1x = float3(0.0);
    float3 IndL1y = float3(0.0);
    float3 IndL1z = float3(0.0);

    uint  CfgRays   = clamp(uint(uFrame.GiTraceKnobs.x + 0.5), 1u, 24u);
    uint  RayCount  = CfgRays;
    if (IsWarmup)
    {
        RayCount = max(2u, CfgRays);
    }
    else if (HighPriority || IsFresh)
    {
        // High-variance / newly lit / locally inconsistent surfels receive +1..+2 extra rays for rapid convergence
        RayCount = min(CfgRays + ((PrevIncon > 0.55 || PrevVariance > 0.25) ? 2u : 1u), 8u);
    }
    else if (!AnyMove && PrevSampCount >= 64.0 && PrevVariance < 0.008 && PrevIncon < 0.08)
    {
        // Ultra-converged steady-state background surfels drop to 1 ray (net-zero ray budget overhead!)
        RayCount = 1u;
    }
    float MaxGiDist = clamp(uFrame.GiTraceKnobs.y, 4.0, 120.0);
    float DiffKnob  = clamp(uFrame.GiTraceKnobs.z, 0.0, 0.75);
    float InvRayW   = kSurfelPi / float(RayCount);
    float BounceBst = clamp(uFrame.QualityKnobs.x, 0.0, 2.5);

    if (!ResetCloud)
    {
        // P2 Age-Ramped 6x6 Guided Hemisphere Sampling (SurfelPlus '25 + Webgiya Jan '26)
        // Newborn/warmup surfels explore purely via cosine; mature surfels ramp guided exploitation up to 62%
        // (and automatically relax back to 15% exploration on sudden lighting shifts or high inconsistency!).
        uint  GBase36 = SurfelIdx * 36u;
        uint  DBase16 = SurfelIdx * 16u;
        float PGuide  = IsWarmup ? 0.0 : clamp((PrevSampCount - 3.0) * 0.055, 0.0, 0.62);
        if (LightsChanged || LumTopoChanged || PrevIncon > 0.45) { PGuide = min(PGuide, 0.15); }

        float TotalG = 0.0;
        if (PGuide > 0.01)
        {
            for (uint K = 0u; K < 36u; ++K) { TotalG += max(1.0e-4, sSurfelGuide[GBase36 + K]); }
        }

        bool GuidedActive = (PGuide > 0.01 && TotalG > 1.0e-4);

        float3 ST, SB;
        SurfelBuildOrthonormalBasis(SNorm, ST, SB);

        float ZMax   = max(SRad * 6.0, 2.5);
        float AlphaD = (PrevSampCount < 2.0) ? 0.55 : ((AnyMove || IsDynamicChange) ? 0.25 : max(0.06, 1.0 / (PrevSampCount * 0.5 + 2.0)));
        float AlphaG = (PrevSampCount < 3.0) ? 0.45 : ((AnyMove || PrevIncon > 0.40) ? 0.26 : 0.10);

        [loop]
        for (uint R = 0u; R < RayCount; ++R)
        {
            uint   SampleIdx = (StepCounter & 63u) * RayCount + R;
            float2 Xi        = SurfelSampleR2(SampleIdx, Jitter2D);
            float  UChoice   = frac(Xi.x * 13.0 + Xi.y * 7.0);

            float CosT, Phi;
            uint  GRow = 0u;
            uint  GCol = 0u;
            if (GuidedActive && UChoice < PGuide)
            {
                float TargetK = Xi.x * TotalG;
                float AccK    = 0.0;
                uint  PickK   = 35u;
                for (uint K = 0u; K < 36u; ++K)
                {
                    AccK += max(1.0e-4, sSurfelGuide[GBase36 + K]);
                    if (TargetK <= AccK) { PickK = K; break; }
                }
                GRow = PickK / 6u;
                GCol = PickK - GRow * 6u;
                CosT = saturate((float(GRow) + frac(Xi.x * 6.0)) / 6.0);
                Phi  = ((float(GCol) + Xi.y) / 6.0) * (2.0 * kSurfelPi);
            }
            else
            {
                CosT = sqrt(max(0.0, 1.0 - Xi.x));
                Phi  = 2.0 * kSurfelPi * Xi.y;
                GRow = min(5u, uint(CosT * 6.0));
                GCol = min(5u, uint(Xi.y * 6.0));
            }
            float  SinT     = sqrt(max(0.0, 1.0 - CosT * CosT));
            float3 LocalDir = float3(SinT * cos(Phi), SinT * sin(Phi), CosT);
            float3 RayDir   = normalize(ST * LocalDir.x + SB * LocalDir.y + SNorm * CosT);

            float CosTheta = max(CosT, 1.0e-4);
            float MisW     = 1.0;
            if (GuidedActive)
            {
                float PdfCos   = CosTheta / kSurfelPi;
                float PdfGuide = (18.0 * max(1.0e-4, sSurfelGuide[GBase36 + GRow * 6u + GCol])) / (TotalG * kSurfelPi);
                MisW = clamp(CosTheta / max(((1.0 - PGuide) * PdfCos + PGuide * PdfGuide) * kSurfelPi, 1.0e-3), 0.15, 3.5);
            }

            SurfelRayHit Hit = TraceSurfelClosestHit(
                CwbvhNodes, CwbvhTris, CwbvhShading,
                TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
                Materials, uFrame.GridAndVisMeta.z,
                RayOrigin, RayDir, 0.012, MaxGiDist, true);

            // P2: Update 4x4 Radial Depth Atlas MSM4 moments (E[z], E[z^2], E[z^3], E[z^4])
            float HitZ  = Hit.Hit ? saturate(Hit.Distance / ZMax) : 1.0;
            float HitZ2 = HitZ * HitZ;
            uint  DIdx  = DBase16 + SurfelLocalToCell4x4(LocalDir);
            sSurfelDepthAtlas[DIdx] = lerp(sSurfelDepthAtlas[DIdx], float4(HitZ, HitZ2, HitZ2 * HitZ, HitZ2 * HitZ2), AlphaD);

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
                        uFrame, sSurfelGeometry, sSurfelGrid, sSurfelIrrRead, sSurfelDepthAtlas,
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
                LiLuma = dot(IncomingLi, float3(0.2126, 0.7152, 0.0722));
            }

            // P2: Online EMA update of 6x6 directional guiding luminance table
            uint GCellIdx = GBase36 + GRow * 6u + GCol;
            sSurfelGuide[GCellIdx] = lerp(sSurfelGuide[GCellIdx], max(0.01, LiLuma * CosTheta), AlphaG);

            float3 WeightedIrr = IncomingLi * (InvRayW * MisW);
            IndL0  += WeightedIrr;
            IndL1x += WeightedIrr * RayDir.x;
            IndL1y += WeightedIrr * RayDir.y;
            IndL1z += WeightedIrr * RayDir.z;
        }

        // 3. P1 Full SH1 Cell-Local Coplanar Radiance Sharing (age/confidence-weighted across L0 + L1xyz!)
        //    Fresh/high-variance surfels inherit strongly from converged coplanar neighbors; mature surfels retain sharp contrast.
        if (DiffKnob > 0.005 && (!IsWarmup || (FrameIdx >= 2u)))
        {
            SurfelGatherResult Neigh = EvaluateWorldSurfelGi(
                uFrame, sSurfelGeometry, sSurfelGrid, sSurfelIrrRead, sSurfelDepthAtlas,
                SPos, SNorm, SNorm, SInst, false, false);
            if (Neigh.ActiveCount >= 2u && Neigh.Coverage > 0.35)
            {
                float Maturity  = saturate(PrevSampCount / 32.0);
                float DiffBlend = IsWarmup
                    ? min(0.55, DiffKnob * 1.25)
                    : lerp(min(0.62, DiffKnob * 1.15), DiffKnob * 0.48, Maturity);
                IndL0  = lerp(IndL0,  Neigh.ShL0,  DiffBlend);
                IndL1x = lerp(IndL1x, Neigh.ShL1x, DiffBlend * 0.80);
                IndL1y = lerp(IndL1y, Neigh.ShL1y, DiffBlend * 0.80);
                IndL1z = lerp(IndL1z, Neigh.ShL1z, DiffBlend * 0.80);
            }
        }
    }

    // Do NOT smear coarse-surfel self-emission onto 0.31m surfels: high-flux emissive clusters (vehicle
    // headlights/taillights, orbs, fixtures) are already evaluated via exact oriented NEE luminaires and
    // triangle-exact hemisphere hits above — preventing giant red/white taillight/headlight bleed halos!
    float3 SampleTotRad = min(float3(22.0), (DiffReflectance * kSurfelInvPi) * (DirectNeeIrr + IndL0));

    // 4. P1 Per-Surfel Multi-Scale Mean Estimator (MSME — EA SEED RTG Ch.25 / W298 / SurfelPlus / WebGIya)
    //    Tracks dual-timescale ShortMean vs LongMean + running Variance & Inconsistency for firefly immunity
    //    and rapid local adaptation to moving shadows/lights without disturbing converged quiet surfels.
    if (ResetCloud)
    {
        sSurfelIrrWrite[IBase + 0u] = float4(0.0, 0.0, 0.0, 1.0);
        sSurfelIrrWrite[IBase + 1u] = float4(0.0, 0.0, 0.0, SampleTotRad.x);
        sSurfelIrrWrite[IBase + 2u] = float4(0.0, 0.0, 0.0, SampleTotRad.y);
        sSurfelIrrWrite[IBase + 3u] = float4(0.0, 0.0, 0.0, SampleTotRad.z);
        sSurfelMsme[MBase + 0u]     = float4(0.0, 0.0, 0.0, 0.05);
        sSurfelMsme[MBase + 1u]     = float4(0.0, 0.0, 0.0, 0.0);
    }
    else
    {
        float4 Prev0   = sSurfelIrrRead[IBase + 0u];
        float4 Prev1   = sSurfelIrrRead[IBase + 1u];
        float4 Prev2   = sSurfelIrrRead[IBase + 2u];
        float4 Prev3   = sSurfelIrrRead[IBase + 3u];
        float3 PrevTot = float3(Prev1.w, Prev2.w, Prev3.w);

        float  LongY    = dot(Prev0.xyz, float3(0.2126, 0.7152, 0.0722));
        float3 ShortRgb = (Prev0.w <= 1.5) ? IndL0 : PrevMsme0.xyz;
        float  ShortY   = dot(ShortRgb,  float3(0.2126, 0.7152, 0.0722));
        float  SampY    = dot(IndL0,     float3(0.2126, 0.7152, 0.0722));

        // MSME hue-preserving firefly rejection on matured surfels (clamps isolated single-ray spikes without muting real changes)
        if (!IsWarmup && !LumTopoChanged && Prev0.w >= 8.0)
        {
            float MaxExpectedY = max(0.50, ShortY + 3.8 * sqrt(PrevVariance) + 0.35 * LongY);
            if (SampY > MaxExpectedY)
            {
                float SoftScale = (MaxExpectedY + log2(1.0 + (SampY - MaxExpectedY) * 0.35)) / max(1.0e-5, SampY);
                IndL0  *= SoftScale;
                IndL1x *= SoftScale;
                IndL1y *= SoftScale;
                IndL1z *= SoftScale;
                SampY   = dot(IndL0, float3(0.2126, 0.7152, 0.0722));
                SampleTotRad = min(float3(22.0), (DiffReflectance * kSurfelInvPi) * (DirectNeeIrr + IndL0));
            }
        }

        // Update ShortMean, LongMean moments, Variance & MSME Inconsistency
        float  AlphaShort = IsWarmup ? ((FrameIdx <= 1u) ? 1.0 : 0.45) : 0.24;
        float3 NextShort  = lerp(ShortRgb, IndL0, AlphaShort);
        float  NextShortY = dot(NextShort, float3(0.2126, 0.7152, 0.0722));
        float  DiffY      = SampY - LongY;
        float  NextVar    = clamp(lerp(PrevVariance, DiffY * DiffY, (Prev0.w < 6.0) ? 0.30 : 0.14), 1.0e-5, 16.0);
        float  NextLongY  = lerp(PrevMsme1.x, SampY, 0.08);
        float  NextLongY2 = lerp(PrevMsme1.y, SampY * SampY, 0.08);

        float  RelDev     = abs(NextShortY - LongY) / max(0.05, sqrt(NextVar) + 0.05 * max(NextShortY, LongY));
        float  RawIncon   = saturate((RelDev - 0.80) * 0.65);
        float  NextIncon  = IsWarmup ? 0.0 : saturate(lerp(PrevIncon, RawIncon, 0.28));
        float  BlendDelay = saturate(lerp(PrevMsme1.w, (NextIncon > 0.25) ? 1.0 : 0.0, 0.35));

        float SampleCap   = LumTopoChanged ? 4.0 : (LightsChanged ? 10.0 : (GeomMoved ? 14.0 : (IsDynamicChange ? 18.0 : 240.0)));
        float PrevSamples = min(Prev0.w, SampleCap);
        float NextSamples = min(240.0, PrevSamples + 1.0);
        float BaseAlpha   = IsWarmup ? ((FrameIdx <= 1u) ? 1.0 : (1.0 / float(FrameIdx))) : (1.0 / NextSamples);

        // Adaptive MSME blend: calm 1/240 when steady, surges smoothly up to 0.36 locally when Inconsistency spikes!
        float MsmeBoost   = IsWarmup ? 0.0 : (NextIncon * NextIncon * 0.34 * (0.55 + 0.45 * BlendDelay));
        float AlphaInd    = clamp(max(BaseAlpha, MsmeBoost), BaseAlpha, IsWarmup ? 1.0 : 0.45);
        float AlphaTot    = IsWarmup
            ? ((FrameIdx <= 1u) ? 1.0 : (1.0 / float(FrameIdx)))
            : max(max(AlphaInd, MsmeBoost * 1.15), LumTopoChanged ? 0.55 : (LightsChanged ? 0.30 : (GeomMoved ? 0.22 : AlphaInd)));

        // Gently relax effective sample counter on high local inconsistency so MSME converges rapidly then stabilizes again
        float EffectiveSamples = IsWarmup ? NextSamples : lerp(NextSamples, min(NextSamples, 12.0), NextIncon * 0.55);

        float3 Next0   = lerp(Prev0.xyz, IndL0,  AlphaInd);
        float3 NextX   = lerp(Prev1.xyz, IndL1x, AlphaInd);
        float3 NextY   = lerp(Prev2.xyz, IndL1y, AlphaInd);
        float3 NextZ   = lerp(Prev3.xyz, IndL1z, AlphaInd);
        float3 NextTot = lerp(PrevTot, SampleTotRad, AlphaTot);

        sSurfelIrrWrite[IBase + 0u] = float4(Next0, EffectiveSamples);
        sSurfelIrrWrite[IBase + 1u] = float4(NextX, NextTot.x);
        sSurfelIrrWrite[IBase + 2u] = float4(NextY, NextTot.y);
        sSurfelIrrWrite[IBase + 3u] = float4(NextZ, NextTot.z);
        sSurfelMsme[MBase + 0u]     = float4(NextShort, NextVar);
        sSurfelMsme[MBase + 1u]     = float4(NextLongY, NextLongY2, NextIncon, BlendDelay);
    }
}
