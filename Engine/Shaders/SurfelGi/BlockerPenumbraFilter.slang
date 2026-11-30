/*============================================================================================================================================
                                                      BLOCKERPENUMBRAFILTER.SLANG
============================================================================================================================================*/
// Pass 4: Contact-Hardening 5x5 Coplanar Penumbra Filter + Clip-W Motion-Vector Temporal Reprojection (@numthreads(8, 8, 1))
// 1:1 port of AutoSpace HTML BlockerPenumbraFilter.wgsl.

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

    // Single-pass 3x3 penumbra detection + moments + inner edge-stopping filter (eliminates duplicate 3x3 pre-pass!)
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

    float SpecRoughBlend = clamp(Rough * 2.5, 0.20, 1.0);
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
            float WPlane    = exp(-PlaneDist * 36.0);
            float WNorm     = pow(max(0.0, dot(ShadeN, QShade)), 20.0) * pow(max(0.0, dot(GeomN, QGeom)), 14.0);
            float WEdge     = WPlane * WNorm;
            if (WEdge < 1.0e-3) continue;

            Moment1Diff += QDiff.xyz * WEdge;
            Moment2Diff += (QDiff.xyz * QDiff.xyz) * WEdge;
            Moment1Spec += QSpec.xyz * WEdge;
            Moment2Spec += (QSpec.xyz * QSpec.xyz) * WEdge;
            MWeight     += WEdge;

            float WDist = (abs(Dx) + abs(Dy) == 1) ? 0.65 : 0.42;
            float WK    = WEdge * WDist;
            InnerDiffAcc += QDiff.xyz * WK;
            InnerSpecAcc += QSpec.xyz * (WK * SpecRoughBlend);
            InnerVisAcc  += QSpec.w * WK;
            InnerWeight  += WK;
        }
    }

    float ProjScale     = float(Dims.y) / max(0.35, NormDep.w);
    float PixelPenumbra = clamp(MaxPenumbra * ProjScale * 0.25, 0.0, 4.5);
    bool  InPenumbra    = (PixelPenumbra > 0.08) || ((MaxVis3x3 - MinVis3x3) > 0.04);

    float3 SpatialDiff = CenterRawDiff.xyz;
    float3 SpatialSpec = CenterRawSpec.xyz;
    float  SpatialVis  = CenterRawSpec.w;
    float  SWeight     = 1.0;

    if (InPenumbra)
    {
        SpatialDiff += InnerDiffAcc;
        SpatialSpec += InnerSpecAcc;
        SpatialVis  += InnerVisAcc;
        SWeight     += InnerWeight;

        // 8-tap strided outer penumbra ring (2x fewer texture loads than dense 16-tap outer box!)
        int StepPx = max(1, int(round(max(1.0, PixelPenumbra * 0.60))));
        static const int2 OuterRing[8] = {
            int2(-2,  0), int2( 2,  0), int2( 0, -2), int2( 0,  2),
            int2(-2, -2), int2( 2, -2), int2(-2,  2), int2( 2,  2)
        };
        float InvTwoSigmaSq = 0.5 / (max(0.85, PixelPenumbra) * max(0.85, PixelPenumbra));

        for (uint K = 0u; K < 8u; ++K)
        {
            int2 D   = OuterRing[K];
            int2 QPx = Px + D * StepPx;
            if (QPx.x < 0 || QPx.y < 0 || QPx.x > MaxCoord.x || QPx.y > MaxCoord.y) continue;

            float4 QNormDep = tGBufNormDep.Load(int3(QPx, 0));
            if (QNormDep.w <= 0.0 || QNormDep.w >= 1.0e5) continue;

            float4 QPosMat = tGBufPosMat.Load(int3(QPx, 0));
            float3 QGeom   = normalize(tGBufGeomNorm.Load(int3(QPx, 0)).xyz);
            float3 QShade  = normalize(QNormDep.xyz);

            float PlaneDist = abs(dot(QPosMat.xyz - WorldPos, GeomN));
            float WPlane    = exp(-PlaneDist * 36.0);
            float WNorm     = pow(max(0.0, dot(ShadeN, QShade)), 20.0) * pow(max(0.0, dot(GeomN, QGeom)), 14.0);
            float WEdge     = WPlane * WNorm;
            if (WEdge < 1.0e-3) continue;

            float4 QDiff = tRawDiff.Load(int3(QPx, 0));
            float4 QSpec = tRawSpec.Load(int3(QPx, 0));

            Moment1Diff += QDiff.xyz * WEdge;
            Moment2Diff += (QDiff.xyz * QDiff.xyz) * WEdge;
            Moment1Spec += QSpec.xyz * WEdge;
            Moment2Spec += (QSpec.xyz * QSpec.xyz) * WEdge;
            MWeight     += WEdge;

            float KDistSq = float(D.x * D.x + D.y * D.y);
            float WKern   = exp(-KDistSq * InvTwoSigmaSq) * WEdge;
            SpatialDiff  += QDiff.xyz * WKern;
            SpatialVis   += QSpec.w * WKern;
            SpatialSpec  += QSpec.xyz * (WKern * SpecRoughBlend);
            SWeight      += WKern;
        }
    }

    SpatialDiff /= SWeight;
    SpatialVis  /= SWeight;
    float SpecNorm = 1.0 + (SWeight - 1.0) * SpecRoughBlend;
    SpatialSpec /= max(1.0, SpecNorm);

    float3 MeanDiff = Moment1Diff / MWeight;
    float3 StdDiff  = sqrt(max(float3(1.0e-4), Moment2Diff / MWeight - MeanDiff * MeanDiff));
    float3 MeanSpec = Moment1Spec / MWeight;
    float3 StdSpec  = sqrt(max(float3(1.0e-4), Moment2Spec / MWeight - MeanSpec * MeanSpec));

    float3 FinalDiff = SpatialDiff;
    float3 FinalSpec = SpatialSpec;
    float  FinalVis  = SpatialVis;
    float  HistAge   = 1.0;

    uint FlagsMask = uint(uFrame.SkyGroundAndFlags.w + 0.5);
    if ((FlagsMask & 8u) != 0u) // HasPrevHist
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
                            if (DepthErr < 0.05 && NormSim > 0.86)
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

                    float SubpixelMove = length(PrevF - float2(Px));
                    float MaxAge       = (SubpixelMove > 0.35 || uFrame.ClipmapMeta.w < -0.5) ? 12.0 : 28.0;
                    HistAge            = min(MaxAge, PrevAge + 1.0);
                    float Alpha        = max(0.04, 1.0 / HistAge);

                    float  GammaD    = lerp(3.2, 2.0, saturate(SubpixelMove));
                    float3 ClampedHD = clamp(HistD, max(float3(0.0), MeanDiff - StdDiff * GammaD), MeanDiff + StdDiff * GammaD);
                    float3 ClampedHS = clamp(HistS, max(float3(0.0), MeanSpec - StdSpec * 3.0),    MeanSpec + StdSpec * 3.0);

                    FinalDiff = lerp(ClampedHD, SpatialDiff, Alpha);
                    FinalSpec = lerp(ClampedHS, SpatialSpec, max(0.06, Alpha * 1.15));
                    FinalVis  = lerp(HistV,     SpatialVis,  Alpha);
                }
            }
        }
    }

    outFilteredDiff[Px] = float4(FinalDiff, HistAge);
    outFilteredSpec[Px] = float4(FinalSpec, saturate(FinalVis));
}
