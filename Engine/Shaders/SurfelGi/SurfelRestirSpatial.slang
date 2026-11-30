/*============================================================================================================================================
                                                        SURFELRESTIRSPATIAL.SLANG
============================================================================================================================================*/
// Pass 3b: 16x16 On-Chip LDS Tile-Coherent 4-Tap Reciprocal-Neighbor Pairwise-MIS Spatial Reuse + Conditional Shadow-Edge Validation
// Replaces 20 random uncached Texture2D loads/pixel with 4 coalesced loads + 100% on-chip LDS hits while keeping exact kTapCount=4 & involution!

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms>   uFrame;
[[vk::binding(1, 0)]]  StructuredBuffer<float4>                   CwbvhNodes;
[[vk::binding(2, 0)]]  StructuredBuffer<float4>                   CwbvhTris;
[[vk::binding(3, 0)]]  StructuredBuffer<GpuCwbvhTlasNode32>       TlasNodes;
[[vk::binding(4, 0)]]  StructuredBuffer<GpuCwbvhTlasInstance128>  TlasInstances;
[[vk::binding(5, 0)]]  StructuredBuffer<uint>                     TlasPrimIndices;
[[vk::binding(6, 0)]]  StructuredBuffer<GpuSurfelMaterial80>      Materials;
[[vk::binding(7, 0)]]  StructuredBuffer<GpuSurfelLuminaire64>     Luminaires;
[[vk::binding(8, 0)]]  StructuredBuffer<float>                    IesProfiles;
[[vk::binding(9, 0)]]  Texture2D<float4>                          tGBufPosMat;
[[vk::binding(10, 0)]] Texture2D<float4>                          tGBufNormDep;
[[vk::binding(11, 0)]] Texture2D<float4>                          tGBufGeomNorm;
[[vk::binding(12, 0)]] Texture2D<uint4>                           tCurrRes0;
[[vk::binding(13, 0)]] Texture2D<float4>                          tCurrRes1;
[[vk::binding(14, 0)]] RWTexture2D<float4>                        outRawDiff; // xyz = ShadowedDiff, w = PenumbraWidth
[[vk::binding(15, 0)]] RWTexture2D<float4>                        outRawSpec; // xyz = ShadowedSpec, w = ScalarVis

// 16x16 on-chip LDS tile (8x8 workgroup + 4 px apron on all 4 sides = 16 KB total LDS -> full SM occupancy & exact FP32 normals!)
groupshared float4 sTilePosRough[16][16]; // xyz = WorldPos, w = Rough (< -0.5 marks OOB or sky)
groupshared float3 sTileShadeN[16][16];   // exact FP32 normalized shading normal
groupshared float3 sTileGeomN[16][16];    // exact FP32 normalized geometric normal
groupshared uint4  sTileRes0[16][16];     // LumIdx, asuint(W), asuint(M), PackedXi
groupshared float2 sTileRes1[16][16];     // x = PHat, y = Penumbra

float NextSpatialRand01(inout uint State)
{
    State = SurfelPcgHash(State + 0x9E3779B9u);
    return float(State & 0x00FFFFFFu) * (1.0 / 16777216.0);
}

// P4 (I3D '26): Exact Mathematical Involution on 2D Pixel Grid -> f(f(Px)) == Px for every pixel!
// Every Mask component <= 4 guarantees |((x + s) ^ m) - (x + s)| <= 4 -> 100% of all 4 taps hit the 16x16 on-chip LDS tile!
int2 ComputeReciprocalPartner(int2 Px, uint Tap, uint FrameIdx, bool TightRadius)
{
    uint Phase = (FrameIdx + Tap * 3u) & 7u;
    int2 Shift = int2(
        int((FrameIdx * 5u + Tap * 3u) & 15u),
        int((FrameIdx * 11u + Tap * 7u) & 15u));

    int2 Mask;
    if (TightRadius)
    {
        // Tight 1..3 px involutive offsets near razor-sharp contact shadows (preserves thin tripod legs!)
        if      (Tap == 0u) Mask = int2(1, 0);
        else if (Tap == 1u) Mask = int2(0, 1);
        else if (Tap == 2u) Mask = ((Phase & 1u) != 0u) ? int2(2, 1) : int2(1, 2);
        else                Mask = ((Phase & 2u) != 0u) ? int2(3, 2) : int2(2, 3);
    }
    else
    {
        // Multi-scale 1..4 px involutive offsets (100% guaranteed inside the 16x16 LDS apron!)
        if      (Tap == 0u) Mask = ((Phase & 1u) != 0u) ? int2(2, 1) : int2(1, 2);
        else if (Tap == 1u) Mask = ((Phase & 2u) != 0u) ? int2(4, 1) : int2(1, 4);
        else if (Tap == 2u) Mask = ((Phase & 4u) != 0u) ? int2(3, 3) : int2(2, 4);
        else                Mask = ((Phase & 1u) != 0u) ? int2(4, 3) : int2(3, 4);
    }

    int2 Shifted = Px + Shift;
    return (Shifted ^ Mask) - Shift;
}

[noinline]
float EvaluateRestirDiffLuma(uint LumIdx, float3 Pos, float3 Norm)
{
    float3 Diff = EvaluateSurfelLuminaireDiffuse(Luminaires[LumIdx], IesProfiles, uFrame.SceneMeta.w, Pos, Norm);
    return dot(Diff, float3(0.2126, 0.7152, 0.0722));
}

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeEntry(
    uint3 Tid  : SV_DispatchThreadID,
    uint3 Gtid : SV_GroupThreadID,
    uint3 Gid  : SV_GroupID)
{
    uint2 Dims       = uFrame.ViewportAndFrame.xy;
    int2  TileOrigin = int2(Gid.xy * 8u) - int2(4, 4);

    // 1. Coalesced 16x16 tile prefetch into on-chip LDS (4 loads/lane, 100% barrier-safe on non-multiple-of-8 viewports!)
    [loop]
    for (uint LoadIdx = 0u; LoadIdx < 4u; ++LoadIdx)
    {
        uint Lx    = Gtid.x + (LoadIdx & 1u) * 8u;
        uint Ly    = Gtid.y + (LoadIdx >> 1u) * 8u;
        int2 SrcPx = TileOrigin + int2(int(Lx), int(Ly));
        float4 OutPosRough = float4(0.0, 0.0, 0.0, -1.0);
        float3 OutShadeN   = float3(0.0, 0.0, 1.0);
        float3 OutGeomN    = float3(0.0, 0.0, 1.0);
        uint4  OutR0       = uint4(0xFFFFFFFFu, 0u, 0u, 0u);
        float2 OutR1       = float2(0.0, 0.0);
        if (SrcPx.x >= 0 && SrcPx.y >= 0 && SrcPx.x < int(Dims.x) && SrcPx.y < int(Dims.y))
        {
            float4 Nd = tGBufNormDep.Load(int3(SrcPx, 0));
            if (Nd.w > 0.0 && Nd.w < 1.0e5)
            {
                float4 Pm = tGBufPosMat.Load(int3(SrcPx, 0));
                float4 Gm = tGBufGeomNorm.Load(int3(SrcPx, 0));
                OutPosRough = float4(Pm.xyz, Gm.w);
                OutShadeN   = normalize(Nd.xyz);
                OutGeomN    = normalize(Gm.xyz);
                OutR0       = tCurrRes0.Load(int3(SrcPx, 0));
                OutR1       = tCurrRes1.Load(int3(SrcPx, 0)).xy;
            }
        }
        sTilePosRough[Ly][Lx] = OutPosRough;
        sTileShadeN[Ly][Lx]   = OutShadeN;
        sTileGeomN[Ly][Lx]    = OutGeomN;
        sTileRes0[Ly][Lx]     = OutR0;
        sTileRes1[Ly][Lx]     = OutR1;
    }
    GroupMemoryBarrierWithGroupSync();

    if (Tid.x >= Dims.x || Tid.y >= Dims.y)
    {
        return;
    }

    int2   Px      = int2(Tid.xy);
    float4 NormDep = tGBufNormDep.Load(int3(Px, 0));
    if (NormDep.w <= 0.0 || NormDep.w >= 1.0e5)
    {
        outRawDiff[Px] = float4(0.0);
        outRawSpec[Px] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    uint LumCount = uFrame.SceneMeta.y;
    if (LumCount == 0u)
    {
        outRawDiff[Px] = float4(0.0);
        outRawSpec[Px] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float4 PosMat   = tGBufPosMat.Load(int3(Px, 0));
    float4 GeomData = tGBufGeomNorm.Load(int3(Px, 0));
    float3 WorldPos = PosMat.xyz;
    uint   MatSlot  = asuint(PosMat.w) & 0xFFFFu;
    float3 ShadeN   = normalize(NormDep.xyz);
    float3 GeomN    = normalize(GeomData.xyz);
    float  Rough    = GeomData.w;
    float3 ViewDir  = normalize(uFrame.CamOriginTanX.xyz - WorldPos);
    SurfelPbrMaterial Mat = UnpackSurfelMaterial(Materials, MatSlot, uFrame.GridAndVisMeta.z);

    uint4  C0 = tCurrRes0.Load(int3(Px, 0));
    float4 C1 = tCurrRes1.Load(int3(Px, 0));
    uint   CenterLum     = C0.x;
    float  CenterW       = asfloat(C0.y);
    float  CenterM       = max(1.0, asfloat(C0.z));
    float2 CenterXi      = SurfelUnpackUnorm2x16(C0.w);
    uint   CenterSig     = (CenterLum << 16u) ^ (C0.w ^ (C0.w >> 16u));
    float  CenterPHat    = C1.x;
    float  MaxPenumbra   = C1.y;
    float  UnoccDiffLuma = C1.z;
    float  CenterHitFlag = C1.w;

    uint FrameIdx = uFrame.ViewportAndFrame.z;
    uint Rng      = SurfelPcgHash((Tid.x * 7919u) ^ (Tid.y * 4253u) ^ (FrameIdx * 16381u) ^ 0x51F15E51u);

    // P4: 4-Tap LDS-Coherent Reciprocal-Neighbor Pairwise-MIS Spatial Reuse + Duplication-Map Attenuation (Lin et al., I3D '26)
    const uint  kTapCount   = 4u;
    const float InvTaps     = 1.0 / float(kTapCount);
    const bool  TightRadius = (CenterHitFlag < 0.5 && MaxPenumbra < 0.08);
    const int2  MaxCoord    = int2(Dims) - int2(1, 1);

    float  CombWSum           = 0.0;
    float  CanonicalMisSum    = 0.0;
    uint   OutLum             = 0xFFFFFFFFu;
    float2 OutXi              = CenterXi;
    float  OutPHat            = 0.0;
    bool   WinnerFromNeighbor = false;
    uint   PrevSig0           = CenterSig;
    uint   PrevSig1           = 0xFFFFFFFFu;
    uint   PrevSig2           = 0xFFFFFFFFu;
    uint   PrevSig3           = 0xFFFFFFFFu;

    [loop]
    for (uint Tap = 0u; Tap < kTapCount; ++Tap)
    {
        int2 QPx = ComputeReciprocalPartner(Px, Tap, FrameIdx, TightRadius);
        if (QPx.x < 0 || QPx.y < 0 || QPx.x > MaxCoord.x || QPx.y > MaxCoord.y || (QPx.x == Px.x && QPx.y == Px.y))
        {
            CanonicalMisSum += InvTaps;
            continue;
        }

        int2 LocalQ = QPx - TileOrigin;
        if (LocalQ.x < 0 || LocalQ.y < 0 || LocalQ.x >= 16 || LocalQ.y >= 16)
        {
            CanonicalMisSum += InvTaps;
            continue;
        }

        float4 QPosRough = sTilePosRough[LocalQ.y][LocalQ.x];
        if (QPosRough.w < -0.5)
        {
            CanonicalMisSum += InvTaps;
            continue;
        }

        float3 QShadeN   = sTileShadeN[LocalQ.y][LocalQ.x];
        float3 QGeomN    = sTileGeomN[LocalQ.y][LocalQ.x];
        float  PlaneDist = abs(dot(QPosRough.xyz - WorldPos, GeomN));
        if (PlaneDist > 0.035 || dot(ShadeN, QShadeN) < 0.90 || dot(GeomN, QGeomN) < 0.88 || abs(Rough - QPosRough.w) > 0.28)
        {
            CanonicalMisSum += InvTaps;
            continue;
        }

        uint4  N0 = sTileRes0[LocalQ.y][LocalQ.x];
        float2 N1 = sTileRes1[LocalQ.y][LocalQ.x];
        uint   NLum  = N0.x;
        float  NW    = asfloat(N0.y);
        float  NM    = min(max(1.0, asfloat(N0.z)), 10.0);
        float  NPHat = N1.x;
        MaxPenumbra  = max(MaxPenumbra, N1.y);

        // P4 Duplication-Map Correlation Attenuation (I3D '26)
        uint NSig = (NLum << 16u) ^ (N0.w ^ (N0.w >> 16u));
        uint DupCount = 1u;
        if (NSig == PrevSig0) DupCount += 1u;
        if (NSig == PrevSig1) DupCount += 1u;
        if (NSig == PrevSig2) DupCount += 1u;
        if (NSig == PrevSig3) DupCount += 1u;
        if      (Tap == 0u) PrevSig1 = NSig;
        else if (Tap == 1u) PrevSig2 = NSig;
        else if (Tap == 2u) PrevSig3 = NSig;
        float EffNM = NM / float(DupCount);

        bool  SameLum        = (NLum == CenterLum);
        float PNeighOfCenter = 0.0;
        if (CenterLum < LumCount && CenterPHat > 1.0e-6)
        {
            if (SameLum)
            {
                PNeighOfCenter = NPHat;
            }
            else
            {
                PNeighOfCenter = EvaluateRestirDiffLuma(CenterLum, QPosRough.xyz, QShadeN);
            }
        }
        float DenomC = CenterM * CenterPHat + float(kTapCount) * EffNM * PNeighOfCenter;
        float Mc     = (DenomC > 1.0e-7) ? ((CenterM * CenterPHat) / DenomC) : 1.0;
        CanonicalMisSum += InvTaps * Mc;

        if (NLum < LumCount && NW > 0.0 && NPHat > 1.0e-6)
        {
            float PCenterOfN = SameLum
                ? CenterPHat
                : EvaluateRestirDiffLuma(NLum, WorldPos, ShadeN);
            if (PCenterOfN > 1.0e-5)
            {
                float DenomI = CenterM * PCenterOfN + float(kTapCount) * EffNM * NPHat;
                float Mi     = (DenomI > 1.0e-7) ? (InvTaps * ((float(kTapCount) * EffNM * NPHat) / DenomI)) : 0.0;
                float Wi     = Mi * PCenterOfN * min(NW, 14.0);
                CombWSum    += Wi;
                if (NextSpatialRand01(Rng) * CombWSum < Wi)
                {
                    OutLum             = NLum;
                    OutXi              = SurfelUnpackUnorm2x16(N0.w);
                    OutPHat            = PCenterOfN;
                    WinnerFromNeighbor = (!SameLum) || (CenterHitFlag < 0.5);
                }
            }
        }
    }

    // Merge canonical center reservoir with its accumulated Pairwise MIS weight
    if (CenterLum < LumCount && CenterW > 0.0 && CenterPHat > 1.0e-6)
    {
        float Wc  = CanonicalMisSum * CenterPHat * min(CenterW, 14.0);
        CombWSum += Wc;
        if (NextSpatialRand01(Rng) * CombWSum < Wc)
        {
            OutLum             = CenterLum;
            OutXi              = CenterXi;
            OutPHat            = CenterPHat;
            WinnerFromNeighbor = (CenterHitFlag < 0.5);
        }
    }

    float OutW = (OutLum < LumCount && OutPHat > 1.0e-6) ? min(CombWSum / OutPHat, 14.0) : 0.0;

    // Conditional shadow-edge validation ray ONLY when a neighbor supplied a different light or unoccluded candidate over an occluded center
    if (WinnerFromNeighbor && OutLum < LumCount && OutW > 0.0)
    {
        float3 ShadowOrig    = WorldPos + GeomN * clamp(0.0025 + NormDep.w * 0.0005, 0.002, 0.015);
        float  SoftnessScale = uFrame.QualityKnobs.y;
        SurfelEmitterSample SpV = SampleSurfelLuminaireShadowRay(Luminaires[OutLum], ShadowOrig, OutXi, SoftnessScale);
        if (dot(SpV.RayDir, GeomN) <= -0.08)
        {
            OutW = 0.0;
        }
        else
        {
            SurfelShadowHit TrV = TraceSurfelShadowTransmittance(
                CwbvhNodes, CwbvhTris, TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
                ShadowOrig, SpV.RayDir, 0.004, SpV.RayDist);
            float VisV = dot(TrV.Transmittance, float3(0.2126, 0.7152, 0.0722));
            if (VisV <= 0.01)
            {
                OutW = 0.0;
                if (TrV.FirstBlockerT >= 0.0)
                {
                    float Wp = clamp(
                        ((SpV.RayDist - max(0.04, TrV.FirstBlockerT)) / max(0.25, SpV.RayDist)) * SpV.SourceRadius * 2.5,
                        0.0, 1.5);
                    MaxPenumbra = max(MaxPenumbra, Wp);
                }
            }
            else
            {
                OutW *= VisV;
            }
        }
    }

    float3 ShadowedDiff = float3(0.0);
    float3 ShadowedSpec = float3(0.0);
    if (OutLum < LumCount && OutW > 0.0)
    {
        SurfelDirectEvalPair EvOut = EvaluateSurfelLuminaireUnoccluded(
            Luminaires[OutLum], IesProfiles, uFrame.SceneMeta.w, WorldPos, ShadeN, ViewDir, Mat, true);
        ShadowedDiff = EvOut.DiffuseIrradiance * OutW;
        ShadowedSpec = EvOut.SpecularRadiance  * OutW;
    }

    float ShadowedLuma = dot(ShadowedDiff, float3(0.2126, 0.7152, 0.0722));
    float ScalarVis    = (UnoccDiffLuma > 1.0e-4) ? saturate(ShadowedLuma / UnoccDiffLuma) : 1.0;

    outRawDiff[Px] = float4(ShadowedDiff, MaxPenumbra);
    outRawSpec[Px] = float4(ShadowedSpec, ScalarVis);
}
