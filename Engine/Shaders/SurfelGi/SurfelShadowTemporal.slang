/*============================================================================================================================================
                                                        SURFELSHADOWTEMPORAL.SLANG
============================================================================================================================================*/
// Pass 4b: Joint Temporal Reprojection + Instant Sun-Shadow Motion Reset + SVGF Moment/Variance Estimation (@numthreads(8, 8, 1))
//   - Reprojects Local Direct Diffuse/Specular, Dedicated SunVis, and Hi-Z GTAO using per-instance motion + plane-distance disocclusion
//   - Dedicated SunVis immunity: instant reset (Alpha=1.0) on Sun rotation, object drag, settle frames, or deterministic visibility flip
//     -> ZERO sun-shadow trailing on static floors!
//   - Preserves pristine temporal history in CurrHist* while seeding Step 0 of the 3-step SVGF A-Trous wavelet denoiser with variance!

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms>   uFrame;
[[vk::binding(1, 0)]]  StructuredBuffer<GpuSurfelInstanceMotion32> InstMotion;
[[vk::binding(2, 0)]]  Texture2D<float4>                          tGBufPosMat;
[[vk::binding(3, 0)]]  Texture2D<float4>                          tGBufNormDep;
[[vk::binding(4, 0)]]  Texture2D<float4>                          tGBufGeomNorm;
[[vk::binding(5, 0)]]  Texture2D<float4>                          tPrevNormDep;
[[vk::binding(6, 0)]]  Texture2D<float4>                          tRawLocalDiff;    // (LocalDiff.rgb, AvgPenumbraM)
[[vk::binding(7, 0)]]  Texture2D<float4>                          tRawLocalSpec;    // (LocalSpec.rgb, LocalScalarVis)
[[vk::binding(8, 0)]]  Texture2D<float4>                          tRawSunVis;       // (SunVisRaw, SunBlockerDistM, AvgLocalPenumbraM, TierPromotedShare)
[[vk::binding(9, 0)]]  Texture2D<float4>                          tRawGtao;         // (BentN.xyz, AoVis)
[[vk::binding(10, 0)]] Texture2D<float4>                          tPrevHistDiff;    // (LocalDiff.rgb, HistAge)
[[vk::binding(11, 0)]] Texture2D<float4>                          tPrevHistSpec;    // (LocalSpec.rgb, LocalScalarVis)
[[vk::binding(12, 0)]] Texture2D<float4>                          tPrevSunMoments;  // (SunVis, SunBlockerM, LumaM1, LumaM2)
[[vk::binding(13, 0)]] Texture2D<float4>                          tPrevGtaoHist;    // (BentN.xyz, AoVis)
[[vk::binding(14, 0)]] RWTexture2D<float4>                        outCurrHistDiff;  // Pristine temporal history (LocalDiff.rgb, HistAge)
[[vk::binding(15, 0)]] RWTexture2D<float4>                        outCurrHistSpec;  // Pristine temporal history (LocalSpec.rgb, LocalScalarVis)
[[vk::binding(16, 0)]] RWTexture2D<float4>                        outCurrSunMoments;// Pristine temporal history (SunVis, SunBlockerM, M1, M2)
[[vk::binding(17, 0)]] RWTexture2D<float4>                        outCurrGtaoHist;  // Pristine temporal history (BentN.xyz, AoVis)
[[vk::binding(18, 0)]] RWTexture2D<float4>                        outSvgfDiff0;     // SVGF Step 0 input (LocalDiff.rgb, LocalVariance)
[[vk::binding(19, 0)]] RWTexture2D<float4>                        outSvgfSun0;      // SVGF Step 0 input (SunVis, SunBlockerM, LocalPenumbraM, TierPromotedShare)

// 10x10 workgroup SRAM neighborhood (8x8 tile + 1-pixel border = 100 texels, 8.0 KB total):
// replaces 45 redundant Texture2D.Load calls per pixel with 8 cooperative loads and pre-normalizes normals!
groupshared float4 sTempPosMat[100];
groupshared float4 sTempNormDep[100];
groupshared float4 sTempRawDiff[100];
groupshared float4 sTempRawSpec[100];
groupshared float4 sTempRawSun[100];

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeEntry(
    uint3 Tid      : SV_DispatchThreadID,
    uint3 Gtid     : SV_GroupThreadID,
    uint3 Gid      : SV_GroupID,
    uint  GroupIdx : SV_GroupIndex)
{
    uint2 Dims       = uFrame.ViewportAndFrame.xy;
    int2  MaxCoord   = int2(max(1u, Dims.x) - 1u, max(1u, Dims.y) - 1u);
    int2  TileOrigin = int2(Gid.xy * 8u) - int2(1, 1);

    [unroll]
    for (uint LoadRound = 0u; LoadRound < 2u; ++LoadRound)
    {
        uint FlatIdx = GroupIdx + LoadRound * 64u;
        if (FlatIdx < 100u)
        {
            uint RowY  = FlatIdx / 10u;
            uint ColX  = FlatIdx - RowY * 10u;
            int2 LoadP = clamp(TileOrigin + int2(int(ColX), int(RowY)), int2(0, 0), MaxCoord);

            float4 RawNd = tGBufNormDep.Load(int3(LoadP, 0));
            if (RawNd.w > 0.0 && RawNd.w < 1.0e5)
            {
                float3 Nv  = RawNd.xyz;
                float  NSq = dot(Nv, Nv);
                RawNd.xyz  = (NSq > 1.0e-12) ? (Nv * rsqrt(NSq)) : float3(0.0, 0.0, 1.0);
                sTempPosMat[FlatIdx]  = tGBufPosMat.Load(int3(LoadP, 0));
                sTempNormDep[FlatIdx] = RawNd;
                sTempRawDiff[FlatIdx] = tRawLocalDiff.Load(int3(LoadP, 0));
                sTempRawSpec[FlatIdx] = tRawLocalSpec.Load(int3(LoadP, 0));
                sTempRawSun[FlatIdx]  = tRawSunVis.Load(int3(LoadP, 0));
            }
            else
            {
                sTempPosMat[FlatIdx]  = float4(0.0);
                sTempNormDep[FlatIdx] = float4(0.0, 0.0, 1.0, RawNd.w);
                sTempRawDiff[FlatIdx] = float4(0.0);
                sTempRawSpec[FlatIdx] = float4(0.0, 0.0, 0.0, 1.0);
                sTempRawSun[FlatIdx]  = float4(1.0, 0.0, 0.0, 0.0);
            }
        }
    }
    GroupMemoryBarrierWithGroupSync();

    if (Tid.x >= Dims.x || Tid.y >= Dims.y)
    {
        return;
    }

    int2   Px       = int2(Tid.xy);
    uint   CenterLi = (Gtid.y + 1u) * 10u + (Gtid.x + 1u);
    float4 NormDep  = sTempNormDep[CenterLi];
    if (NormDep.w <= 0.0 || NormDep.w >= 1.0e5)
    {
        outCurrHistDiff[Px]   = float4(0.0, 0.0, 0.0, 0.0);
        outCurrHistSpec[Px]   = float4(0.0, 0.0, 0.0, 1.0);
        outCurrSunMoments[Px] = float4(1.0, 0.0, 0.0, 0.0);
        outCurrGtaoHist[Px]   = float4(0.0, 0.0, 1.0, 1.0);
        outSvgfDiff0[Px]      = float4(0.0, 0.0, 0.0, 0.0);
        outSvgfSun0[Px]       = float4(1.0, 0.0, 0.0, 0.0);
        return;
    }

    float4 PosMat   = sTempPosMat[CenterLi];
    float4 GeomData = tGBufGeomNorm.Load(int3(Px, 0));
    float3 WorldPos = PosMat.xyz;
    uint   MetaWord = asuint(PosMat.w);
    uint   InstIdx  = MetaWord >> 16u;
    float3 ShadeN   = NormDep.xyz;
    float3 GeomN    = normalize(GeomData.xyz);

    float4 RawDiff  = sTempRawDiff[CenterLi];
    float4 RawSpec  = sTempRawSpec[CenterLi];
    float4 RawSun   = sTempRawSun[CenterLi];
    float4 RawGtao  = tRawGtao.Load(int3(Px, 0));

    float3 CurrDiff      = RawDiff.xyz;
    float3 CurrSpec      = RawSpec.xyz;
    float  CurrLocalVis  = RawSpec.w;
    float  CurrSunVis    = RawSun.x;
    float  CurrSunBlock  = RawSun.y;
    float  CurrLocalPen  = RawSun.z;
    float  CurrPromShare = RawSun.w;
    float3 CurrBentN     = (dot(RawGtao.xyz, RawGtao.xyz) > 1.0e-5) ? normalize(RawGtao.xyz) : ShadeN;
    float  CurrAo        = saturate(RawGtao.w);

    uint FlagsMask       = uint(uFrame.SkyGroundAndFlags.w + 0.5);
    bool HasPrevHist     = ((FlagsMask & 8u)    != 0u);
    bool IsDynamic       = ((FlagsMask & 16u)   != 0u);
    bool LumTopoChanged  = ((FlagsMask & 64u)   != 0u);
    bool LightsChanged   = ((FlagsMask & 128u)  != 0u);
    bool GeomMoved       = ((FlagsMask & 256u)  != 0u);
    bool SunMoved        = ((FlagsMask & 2048u) != 0u);
    bool ShadowSettle    = ((FlagsMask & 4096u) != 0u);
    bool AnyDynamic      = LumTopoChanged || LightsChanged || GeomMoved || SunMoved;

    // 3x3 edge-aware neighborhood statistics + contact-preserving blocker/penumbra dilation
    float3 DiffM1       = CurrDiff;
    float3 DiffM2       = CurrDiff * CurrDiff;
    float3 SpecM1       = CurrSpec;
    float3 SpecM2       = CurrSpec * CurrSpec;
    float  LumaM1S      = dot(CurrDiff, float3(0.2126, 0.7152, 0.0722));
    float  LumaM2S      = LumaM1S * LumaM1S;
    float  StatW        = 1.0;
    float  MinSunBlock  = (CurrSunBlock > 0.0) ? CurrSunBlock : 1.0e6;
    float  MaxSunBlock  = CurrSunBlock;
    float  MinLocalPen  = (CurrLocalPen > 0.0) ? CurrLocalPen : 1.0e6;
    float  MaxLocalPen  = CurrLocalPen;
    float  PlaneThresh  = max(0.03, NormDep.w * 0.025);

    [unroll]
    for (int Dy = -1; Dy <= 1; ++Dy)
    {
        [unroll]
        for (int Dx = -1; Dx <= 1; ++Dx)
        {
            if (Dx == 0 && Dy == 0) continue;
            uint   TapLi = uint((int(Gtid.y) + 1 + Dy) * 10 + (int(Gtid.x) + 1 + Dx));
            float4 Qnd   = sTempNormDep[TapLi];
            if (Qnd.w <= 0.0 || Qnd.w >= 1.0e5) continue;
            float3 QPos = sTempPosMat[TapLi].xyz;
            float  PlaneDist = abs(dot(QPos - WorldPos, GeomN));
            if (PlaneDist > PlaneThresh) continue;
            if (dot(Qnd.xyz, ShadeN) < 0.85) continue;

            float3 Qd   = sTempRawDiff[TapLi].xyz;
            float3 Qs   = sTempRawSpec[TapLi].xyz;
            float4 QSun = sTempRawSun[TapLi];
            float  Ql   = dot(Qd, float3(0.2126, 0.7152, 0.0722));
            DiffM1  += Qd;
            DiffM2  += Qd * Qd;
            SpecM1  += Qs;
            SpecM2  += Qs * Qs;
            LumaM1S += Ql;
            LumaM2S += Ql * Ql;
            StatW   += 1.0;

            if (QSun.y > 0.0)
            {
                MinSunBlock = min(MinSunBlock, QSun.y);
                MaxSunBlock = max(MaxSunBlock, QSun.y);
            }
            if (QSun.z > 0.0)
            {
                MinLocalPen = min(MinLocalPen, QSun.z);
                MaxLocalPen = max(MaxLocalPen, QSun.z);
            }
        }
    }

    // Contact-preserving 3x3 blocker dilation: sub-centimeter (<9 mm) contacts stay sharp,
    // while elevated blockers dilate outward into adjacent lit pixels so penumbras soften symmetrically!
    if (MaxSunBlock > 0.0)
    {
        CurrSunBlock = (MinSunBlock < 0.09) ? MinSunBlock : ((CurrSunBlock > 0.0) ? CurrSunBlock : MaxSunBlock);
    }
    float DilatedLocalPen = CurrLocalPen;
    if (MaxLocalPen > 0.0)
    {
        DilatedLocalPen = (MinLocalPen < 0.009) ? MinLocalPen : max(CurrLocalPen, MaxLocalPen * 0.94);
    }

    float3 DiffMean = DiffM1 / StatW;
    float3 DiffStd  = sqrt(max(float3(1.0e-5), DiffM2 / StatW - DiffMean * DiffMean));
    float3 SpecMean = SpecM1 / StatW;
    float3 SpecStd  = sqrt(max(float3(1.0e-5), SpecM2 / StatW - SpecMean * SpecMean));
    float  SpatialLumaVar = max(0.0, LumaM2S / StatW - (LumaM1S / StatW) * (LumaM1S / StatW));

    float3 OutDiff      = CurrDiff;
    float3 OutSpec      = CurrSpec;
    float  OutLocalVis  = CurrLocalVis;
    float  OutHistAge   = 1.0;
    float  OutSunVis    = CurrSunVis;
    float  OutSunBlock  = CurrSunBlock;
    float  OutLocalPen  = DilatedLocalPen;
    float  OutM1        = dot(CurrDiff, float3(0.2126, 0.7152, 0.0722));
    float  OutM2        = OutM1 * OutM1;
    float3 OutBentN     = CurrBentN;
    float  OutAo        = CurrAo;
    float  OutVariance  = SpatialLumaVar;

    if (HasPrevHist)
    {
        float3 PrevWorld = ComputeSurfelPrevWorldPos(InstMotion, uFrame.GridAndVisMeta.w, WorldPos, InstIdx);
        float2 PrevF;
        float  PrevClipW;
        if (ProjectToPrevFrame(uFrame, PrevWorld, PrevF, PrevClipW))
        {
            int2   P0     = int2(floor(PrevF));
            float2 FracUv = PrevF - float2(P0);
            if (P0.x >= 0 && P0.y >= 0 && P0.x + 1 < int(Dims.x) && P0.y + 1 < int(Dims.y))
            {
                float4 AccDiff    = float4(0.0);
                float4 AccSpec    = float4(0.0);
                float4 AccSunMom  = float4(0.0);
                float4 AccGtao    = float4(0.0);
                float  AccW       = 0.0;

                [unroll]
                for (int Oy = 0; Oy <= 1; ++Oy)
                {
                    [unroll]
                    for (int Ox = 0; Ox <= 1; ++Ox)
                    {
                        int2   Hp  = P0 + int2(Ox, Oy);
                        float4 Pnd = tPrevNormDep.Load(int3(Hp, 0));
                        if (Pnd.w > 0.0 && Pnd.w < 1.0e5)
                        {
                            float DepthErr = abs(Pnd.w - PrevClipW) / max(0.18, PrevClipW);
                            float NormSim  = dot(normalize(Pnd.xyz), ShadeN);
                            if (DepthErr < 0.045 && NormSim > 0.88)
                            {
                                float Bw = ((Ox == 1) ? FracUv.x : (1.0 - FracUv.x)) *
                                           ((Oy == 1) ? FracUv.y : (1.0 - FracUv.y));
                                AccDiff   += tPrevHistDiff.Load(int3(Hp, 0))   * Bw;
                                AccSpec   += tPrevHistSpec.Load(int3(Hp, 0))   * Bw;
                                AccSunMom += tPrevSunMoments.Load(int3(Hp, 0)) * Bw;
                                AccGtao   += tPrevGtaoHist.Load(int3(Hp, 0))   * Bw;
                                AccW      += Bw;
                            }
                        }
                    }
                }

                if (AccW > 0.15)
                {
                    float  InvW         = 1.0 / AccW;
                    float3 HistDiff     = AccDiff.xyz * InvW;
                    float  HistAge      = AccDiff.w   * InvW;
                    float3 HistSpec     = AccSpec.xyz * InvW;
                    float  HistLocVis   = AccSpec.w   * InvW;
                    float  HistSunVis   = AccSunMom.x * InvW;
                    float  HistSunBlock = AccSunMom.y * InvW;
                    float  HistM1       = AccSunMom.z * InvW;
                    float  HistM2       = AccSunMom.w * InvW;
                    float3 HistBentN    = AccGtao.xyz * InvW;
                    float  HistAo       = AccGtao.w   * InvW;

                    float SubpixelMove = length(PrevF - float2(Px));

                    //--------------------------------------------------------------------------------------------------
                    // 1. DEDICATED SUN VISIBILITY — INSTANT MOTION/DISOCCLUSION RESET (ZERO SUN SHADOW GHOSTING!)
                    //--------------------------------------------------------------------------------------------------
                    float SunVisDelta = abs(CurrSunVis - HistSunVis);
                    if (SunMoved || GeomMoved || SunVisDelta > 0.30)
                    {
                        // Deterministic Sun ray flipped or Sun/occluder moved -> lock 100% immediately!
                        OutSunVis   = CurrSunVis;
                        OutSunBlock = CurrSunBlock;
                    }
                    else if (ShadowSettle)
                    {
                        // 6-frame post-motion settle window -> rapid convergence, zero stuck residual ghost
                        OutSunVis   = lerp(HistSunVis,   CurrSunVis,   0.70);
                        OutSunBlock = lerp(HistSunBlock, CurrSunBlock, 0.70);
                    }
                    else
                    {
                        // Static steady state -> fast 5-frame penumbra smoothing (Alpha=0.20)
                        float SunAlpha = (SubpixelMove > 0.35) ? 0.35 : 0.20;
                        OutSunVis   = lerp(HistSunVis,   CurrSunVis,   SunAlpha);
                        OutSunBlock = (CurrSunBlock > 0.005) ? lerp(HistSunBlock, CurrSunBlock, 0.35) : (HistSunBlock * 0.65);
                    }

                    //--------------------------------------------------------------------------------------------------
                    // 2. LOCAL DIRECT DIFFUSE / SPECULAR + SVGF MOMENTS (Fast, Variance-Clamped)
                    //--------------------------------------------------------------------------------------------------
                    float GammaD = (AnyDynamic || ShadowSettle) ? 1.15 : lerp(2.0, 1.35, saturate(SubpixelMove));
                    float GammaS = (AnyDynamic || ShadowSettle) ? 1.05 : 1.50;
                    float3 ClampedDiff = clamp(HistDiff, max(float3(0.0), DiffMean - DiffStd * GammaD), DiffMean + DiffStd * GammaD);
                    float3 ClampedSpec = clamp(HistSpec, max(float3(0.0), SpecMean - SpecStd * GammaS), SpecMean + SpecStd * GammaS);

                    float MaxAge   = LumTopoChanged ? 2.0 : ((LightsChanged || GeomMoved) ? 3.0 : (ShadowSettle ? 4.0 : (IsDynamic ? 6.0 : 12.0)));
                    float NewAge   = min(HistAge + 1.0, MaxAge);
                    float AlphaMin = LumTopoChanged ? 0.65 : (LightsChanged ? 0.48 : (GeomMoved ? 0.42 : (ShadowSettle ? 0.32 : (IsDynamic ? 0.18 : 0.10))));
                    float Alpha    = max(AlphaMin, 1.0 / max(1.0, NewAge));
                    if (SubpixelMove > 0.35)
                    {
                        Alpha = max(Alpha, 0.22);
                    }

                    OutDiff     = lerp(ClampedDiff, CurrDiff, Alpha);
                    OutSpec     = lerp(ClampedSpec, CurrSpec, max(Alpha, 0.18));
                    OutLocalVis = lerp(HistLocVis,  CurrLocalVis, Alpha);
                    OutHistAge  = NewAge;

                    float CurrLuma = dot(CurrDiff, float3(0.2126, 0.7152, 0.0722));
                    float MomAlpha = max(Alpha, 0.20);
                    OutM1 = lerp(HistM1, CurrLuma,            MomAlpha);
                    OutM2 = lerp(HistM2, CurrLuma * CurrLuma, MomAlpha);
                    float TempVar = max(0.0, OutM2 - OutM1 * OutM1);
                    OutVariance   = (NewAge < 5.0) ? max(TempVar, SpatialLumaVar) : max(TempVar, SpatialLumaVar * 0.25);

                    //--------------------------------------------------------------------------------------------------
                    // 3. HI-Z GTAO TEMPORAL STABILIZATION (Feeds Joint SVGF A-Trous -> Zero Blue-Noise Stipple!)
                    //--------------------------------------------------------------------------------------------------
                    float AoAlpha = (GeomMoved || ShadowSettle) ? 0.38 : ((SubpixelMove > 0.35) ? 0.22 : 0.12);
                    OutAo    = lerp(HistAo, CurrAo, AoAlpha);
                    float3 BlendN = lerp(HistBentN, CurrBentN, AoAlpha);
                    OutBentN = (dot(BlendN, BlendN) > 1.0e-5) ? normalize(BlendN) : ShadeN;
                }
            }
        }
    }

    outCurrHistDiff[Px]   = float4(OutDiff, OutHistAge);
    outCurrHistSpec[Px]   = float4(OutSpec, OutLocalVis);
    outCurrSunMoments[Px] = float4(OutSunVis, OutSunBlock, OutM1, OutM2);
    outCurrGtaoHist[Px]   = float4(OutBentN, OutAo);
    outSvgfDiff0[Px]      = float4(OutDiff, OutVariance);
    outSvgfSun0[Px]       = float4(OutSunVis, OutSunBlock, OutLocalPen, CurrPromShare);
}
