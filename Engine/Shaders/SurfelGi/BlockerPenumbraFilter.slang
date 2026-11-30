/*============================================================================================================================================
                                                      BLOCKERPENUMBRAFILTER.SLANG
============================================================================================================================================*/
// Pass 4: Smooth Coplanar Penumbra Filter + Zero-Ghosting Reprojection (LightsJumped Flush + View-Angle Spec Reject) (@numthreads(8, 8, 1))
// Works seamlessly with 1-ray Luminaire ReSTIR-DI: smooths multi-light chromatic variance on Frame 0 with zero checker/block artifacts.

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms>   uFrame;
[[vk::binding(1, 0)]]  StructuredBuffer<GpuSurfelInstanceMotion32> InstMotion;
[[vk::binding(2, 0)]]  Texture2D<float4>                          tGBufPosMat;
[[vk::binding(3, 0)]]  Texture2D<float4>                          tGBufNormDep;
[[vk::binding(4, 0)]]  Texture2D<float4>                          tGBufGeomNorm;
[[vk::binding(5, 0)]]  Texture2D<float4>                          tPrevNormDep;
[[vk::binding(6, 0)]]  Texture2D<float4>                          tRawDiff;
[[vk::binding(7, 0)]]  Texture2D<float4>                          tRawSpec;
[[vk::binding(8, 0)]]  Texture2D<float4>                          tHistDiff;
[[vk::binding(9, 0)]]  Texture2D<float4>                          tHistSpec;
[[vk::binding(10, 0)]] RWTexture2D<float4>                        outFilteredDiff;
[[vk::binding(11, 0)]] RWTexture2D<float4>                        outFilteredSpec;

static const float2 kPoissonOuter8[8] = {
    float2(-0.92, -0.38), float2( 0.38, -0.92),
    float2( 0.92,  0.38), float2(-0.38,  0.92),
    float2(-0.71,  0.71), float2( 0.71, -0.71),
    float2(-0.20, -0.98), float2( 0.98, -0.20)
};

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
        outFilteredDiff[Px] = float4(0.0);
        outFilteredSpec[Px] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float4 PosMat   = tGBufPosMat.Load(int3(Px, 0));
    float4 GeomData = tGBufGeomNorm.Load(int3(Px, 0));
    float3 WorldPos = PosMat.xyz;
    uint   MetaWord = asuint(PosMat.w);
    uint   InstIdx  = MetaWord >> 16u;
    float3 ShadeN   = normalize(NormDep.xyz);
    float3 GeomN    = normalize(GeomData.xyz);
    float  Rough    = GeomData.w;

    float4 CenterRawDiff = tRawDiff.Load(int3(Px, 0));
    float4 CenterRawSpec = tRawSpec.Load(int3(Px, 0));

    // Single-pass 3x3 coplanar cross-bilateral filter + variance moments
    float  MaxPenumbra  = CenterRawDiff.w;
    float  MinVis3x3    = CenterRawSpec.w;
    float  MaxVis3x3    = CenterRawSpec.w;
    float3 InnerDiffAcc = float3(0.0);
    float3 InnerSpecAcc = float3(0.0);
    float  InnerVisAcc  = 0.0;
    float  InnerWeight  = 0.0;

    float3 Moment1Diff = CenterRawDiff.xyz;
    float3 Moment2Diff = CenterRawDiff.xyz * CenterRawDiff.xyz;
    float3 Moment1Spec = CenterRawSpec.xyz;
    float3 Moment2Spec = CenterRawSpec.xyz * CenterRawSpec.xyz;
    float  MWeight     = 1.0;

    float SpecRoughBlend = clamp(Rough * 2.5, 0.18, 1.0);
    int2  MaxCoord       = int2(Dims) - int2(1, 1);

    for (int Dy = -1; Dy <= 1; ++Dy)
    {
        for (int Dx = -1; Dx <= 1; ++Dx)
        {
            if (Dx == 0 && Dy == 0) continue;
            int2 QPx = Px + int2(Dx, Dy);
            if (QPx.x < 0 || QPx.y < 0 || QPx.x > MaxCoord.x || QPx.y > MaxCoord.y) continue;

            float4 QDiff = tRawDiff.Load(int3(QPx, 0));
            float4 QSpec = tRawSpec.Load(int3(QPx, 0));
            MaxPenumbra = max(MaxPenumbra, QDiff.w);
            MinVis3x3   = min(MinVis3x3, QSpec.w);
            MaxVis3x3   = max(MaxVis3x3, QSpec.w);

            float4 QNormDep = tGBufNormDep.Load(int3(QPx, 0));
            if (QNormDep.w <= 0.0 || QNormDep.w >= 1.0e5) continue;

            float4 QPosMat = tGBufPosMat.Load(int3(QPx, 0));
            float3 QGeom   = normalize(tGBufGeomNorm.Load(int3(QPx, 0)).xyz);
            float3 QShade  = normalize(QNormDep.xyz);

            float PlaneDist = abs(dot(QPosMat.xyz - WorldPos, GeomN));
            float WPlane    = exp(-PlaneDist * 38.0);
            float WNorm     = pow(max(0.0, dot(ShadeN, QShade)), 22.0) * pow(max(0.0, dot(GeomN, QGeom)), 14.0);
            float WEdge     = WPlane * WNorm;
            if (WEdge < 1.0e-3) continue;

            Moment1Diff += QDiff.xyz * WEdge;
            Moment2Diff += (QDiff.xyz * QDiff.xyz) * WEdge;
            Moment1Spec += QSpec.xyz * WEdge;
            Moment2Spec += (QSpec.xyz * QSpec.xyz) * WEdge;
            MWeight     += WEdge;

            float WDist = (abs(Dx) + abs(Dy) == 1) ? 0.72 : 0.48;
            float WK    = WEdge * WDist;
            InnerDiffAcc += QDiff.xyz * WK;
            InnerSpecAcc += QSpec.xyz * (WK * SpecRoughBlend);
            InnerVisAcc  += QSpec.w * WK;
            InnerWeight  += WK;
        }
    }

    float3 MeanDiff = Moment1Diff / MWeight;
    float3 StdDiff  = sqrt(max(float3(1.0e-4), Moment2Diff / MWeight - MeanDiff * MeanDiff));
    float3 MeanSpec = Moment1Spec / MWeight;
    float3 StdSpec  = sqrt(max(float3(1.0e-4), Moment2Spec / MWeight - MeanSpec * MeanSpec));

    uint FlagsMask      = uint(uFrame.SkyGroundAndFlags.w + 0.5);
    bool HasPrevHist    = ((FlagsMask & 8u) != 0u);
    bool IsDynamic      = ((FlagsMask & 16u) != 0u) || (uFrame.ClipmapMeta.w < -0.5);
    bool LumTopoChanged = ((FlagsMask & 64u) != 0u);
    bool LightsChanged  = ((FlagsMask & 128u) != 0u);
    bool GeomMoved      = ((FlagsMask & 256u) != 0u);
    bool AnyMove        = LumTopoChanged || LightsChanged || GeomMoved;

    float ProjScale     = float(Dims.y) / max(0.35, NormDep.w);
    float PixelPenumbra = clamp(MaxPenumbra * ProjScale * 0.25, 0.0, 4.5);
    float DiffVarLuma   = dot(StdDiff, float3(0.2126, 0.7152, 0.0722));
    bool  InPenumbra    = (PixelPenumbra > 0.08) || ((MaxVis3x3 - MinVis3x3) > 0.04);
    bool  NeedInner3x3  = InPenumbra || (DiffVarLuma > 0.012) || !HasPrevHist || AnyMove;
    bool  NeedOuterDisk = InPenumbra || (DiffVarLuma > 0.035) || !HasPrevHist || LumTopoChanged;

    // Smooth 3x3 inner blend handles multi-light ReSTIR-DI variance even in fully lit areas!
    float3 SpatialDiff = CenterRawDiff.xyz;
    float3 SpatialSpec = CenterRawSpec.xyz;
    float  SpatialVis  = CenterRawSpec.w;
    float  SWeight     = 1.0;

    if (NeedInner3x3)
    {
        SpatialDiff += InnerDiffAcc;
        SpatialSpec += InnerSpecAcc;
        SpatialVis  += InnerVisAcc;
        SWeight     += InnerWeight;
    }

    if (NeedOuterDisk)
    {
        // Smooth animated-angle 8-tap Poisson disk (tight 2.4px for Frame-0 ReSTIR smoothing, up to 6px in wide penumbrae!)
        uint  FrameIdx  = uFrame.ViewportAndFrame.z;
        float RotAng    = SurfelHashToUnit(SurfelPcgHash((Tid.x * 1664525u) ^ (Tid.y * 1013904223u) ^ (FrameIdx * 2246822519u))) * kSurfelTau;
        float CosR      = cos(RotAng);
        float SinR      = sin(RotAng);
        float OuterRad  = InPenumbra ? clamp(max(2.0, PixelPenumbra * 1.45), 2.0, 6.0) : 2.6;
        float InvTwoSig = 0.5 / (OuterRad * OuterRad * 0.65);

        for (uint K = 0u; K < 8u; ++K)
        {
            float2 POff = kPoissonOuter8[K];
            float2 Rot  = float2(POff.x * CosR - POff.y * SinR, POff.x * SinR + POff.y * CosR) * OuterRad;
            int2   QPx  = Px + int2(round(Rot));
            if (QPx.x < 0 || QPx.y < 0 || QPx.x > MaxCoord.x || QPx.y > MaxCoord.y) continue;

            float4 QNormDep = tGBufNormDep.Load(int3(QPx, 0));
            if (QNormDep.w <= 0.0 || QNormDep.w >= 1.0e5) continue;

            float4 QPosMat = tGBufPosMat.Load(int3(QPx, 0));
            float3 QGeom   = normalize(tGBufGeomNorm.Load(int3(QPx, 0)).xyz);
            float3 QShade  = normalize(QNormDep.xyz);

            float PlaneDist = abs(dot(QPosMat.xyz - WorldPos, GeomN));
            float WPlane    = exp(-PlaneDist * 38.0);
            float WNorm     = pow(max(0.0, dot(ShadeN, QShade)), 22.0) * pow(max(0.0, dot(GeomN, QGeom)), 14.0);
            float WEdge     = WPlane * WNorm;
            if (WEdge < 1.0e-3) continue;

            float4 QDiff = tRawDiff.Load(int3(QPx, 0));
            float4 QSpec = tRawSpec.Load(int3(QPx, 0));

            Moment1Diff += QDiff.xyz * WEdge;
            Moment2Diff += (QDiff.xyz * QDiff.xyz) * WEdge;
            Moment1Spec += QSpec.xyz * WEdge;
            Moment2Spec += (QSpec.xyz * QSpec.xyz) * WEdge;
            MWeight     += WEdge;

            float KDistSq = dot(Rot, Rot);
            float WKern   = exp(-KDistSq * InvTwoSig) * WEdge;
            SpatialDiff  += QDiff.xyz * WKern;
            SpatialVis   += QSpec.w * WKern;
            SpatialSpec  += QSpec.xyz * (WKern * SpecRoughBlend);
            SWeight      += WKern;
        }
        MeanDiff = Moment1Diff / MWeight;
        StdDiff  = sqrt(max(float3(1.0e-4), Moment2Diff / MWeight - MeanDiff * MeanDiff));
        MeanSpec = Moment1Spec / MWeight;
        StdSpec  = sqrt(max(float3(1.0e-4), Moment2Spec / MWeight - MeanSpec * MeanSpec));
    }

    SpatialDiff /= SWeight;
    SpatialVis  /= SWeight;
    float SpecNorm = 1.0 + (SWeight - 1.0) * SpecRoughBlend;
    SpatialSpec /= max(1.0, SpecNorm);

    float3 FinalDiff = SpatialDiff;
    float3 FinalSpec = SpatialSpec;
    float  FinalVis  = SpatialVis;
    float  HistAge   = 1.0;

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
                float3 AccHistD = float3(0.0);
                float3 AccHistS = float3(0.0);
                float  AccHistV = 0.0;
                float  AccAge   = 0.0;
                float  AccBilin = 0.0;

                for (int Oy = 0; Oy <= 1; ++Oy)
                {
                    for (int Ox = 0; Ox <= 1; ++Ox)
                    {
                        int2   Hp  = P0 + int2(Ox, Oy);
                        float4 Pnd = tPrevNormDep.Load(int3(Hp, 0));
                        if (Pnd.w > 0.0 && Pnd.w < 1.0e5)
                        {
                            float DepthErr = abs(Pnd.w - PrevClipW) / max(0.20, PrevClipW);
                            float NormSim  = dot(normalize(Pnd.xyz), ShadeN);
                            if (DepthErr < 0.045 && NormSim > 0.88)
                            {
                                float Bw = ((Ox == 1) ? FracUv.x : (1.0 - FracUv.x)) * ((Oy == 1) ? FracUv.y : (1.0 - FracUv.y));
                                float4 Hd = tHistDiff.Load(int3(Hp, 0));
                                float4 Hs = tHistSpec.Load(int3(Hp, 0));
                                AccHistD += Hd.xyz * Bw;
                                AccAge   += Hd.w * Bw;
                                AccHistS += Hs.xyz * Bw;
                                AccHistV += Hs.w * Bw;
                                AccBilin += Bw;
                            }
                        }
                    }
                }

                if (AccBilin > 0.15)
                {
                    float3 HistD   = AccHistD / AccBilin;
                    float3 HistS   = AccHistS / AccBilin;
                    float  HistV   = AccHistV / AccBilin;
                    float  PrevAge = max(1.0, AccAge / AccBilin);

                    float  SubpixelMove = length(PrevF - float2(Px));
                    float3 CurrViewDir  = normalize(uFrame.CamOriginTanX.xyz - WorldPos);
                    float3 PrevViewDir  = normalize(uFrame.PrevCamOriginTanX.xyz - PrevWorld);
                    float  ViewDelta    = 1.0 - saturate(dot(PrevViewDir, CurrViewDir));

                    float MaxAge   = LumTopoChanged ? 2.0 : (LightsChanged ? 3.0 : (GeomMoved ? 4.0 : (IsDynamic ? 6.0 : ((SubpixelMove > 0.35) ? 10.0 : 22.0))));
                    HistAge        = min(MaxAge, PrevAge + 1.0);
                    float AlphaMin = LumTopoChanged ? 0.55 : (LightsChanged ? 0.36 : (GeomMoved ? 0.28 : 0.05));
                    float Alpha    = max(AlphaMin, 1.0 / HistAge);

                    // Tighter variance bounds during motion & view rotation eliminate floor-light & specular ghosting without harsh resets!
                    float  GammaD    = LightsChanged ? 1.35 : ((GeomMoved || IsDynamic) ? 1.50 : lerp(2.6, 1.65, saturate(SubpixelMove)));
                    float  GammaS    = LightsChanged ? 1.15 : ((GeomMoved || IsDynamic) ? 1.25 : lerp(2.2, 1.10, saturate(SubpixelMove + ViewDelta * 30.0)));
                    float3 ClampedHD = clamp(HistD, max(float3(0.0), MeanDiff - StdDiff * GammaD), MeanDiff + StdDiff * GammaD);
                    float3 ClampedHS = clamp(HistS, max(float3(0.0), MeanSpec - StdSpec * GammaS), MeanSpec + StdSpec * GammaS);
                    float  ClampedHV = clamp(HistV, max(0.0, MinVis3x3 - 0.08), min(1.0, MaxVis3x3 + 0.08));

                    // Boost specular temporal alpha sharply under camera rotation on glossy floors/paint!
                    float SpecViewBoost = saturate(ViewDelta * (48.0 / max(0.08, Rough)) + SubpixelMove * 0.14);
                    float SpecAlpha     = clamp(max(Alpha * 1.35, SpecViewBoost), 0.08, 0.90);

                    FinalDiff = lerp(ClampedHD, SpatialDiff, Alpha);
                    FinalSpec = lerp(ClampedHS, SpatialSpec, SpecAlpha);
                    FinalVis  = lerp(ClampedHV, SpatialVis,  Alpha);
                }
            }
        }
    }

    outFilteredDiff[Px] = float4(FinalDiff, HistAge);
    outFilteredSpec[Px] = float4(FinalSpec, saturate(FinalVis));
}
