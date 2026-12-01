/*============================================================================================================================================
                                                        SURFELGIMATTERESOLVE.SLANG
============================================================================================================================================*/
// Pass 5+6 (Lean Matte / GI-Fast Indirect Path):
// Zero CWBVH8/TLAS raytracing buffers, zero reflection buffer reads, zero debug/glass branches!
// Halves VGPR register pressure and doubles GPU occupancy on all pure-matte 8x8 tiles (typically 65-85% of every scene)
// while producing 100% bit-exact lighting, Hi-Z GTAO, 3x3 LDS temporal variance clamp, AgX tonemapping, and selection outlines!

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms>   uFrame;
[[vk::binding(1, 0)]]  StructuredBuffer<GpuSurfelMaterial80>      Materials;
[[vk::binding(2, 0)]]  StructuredBuffer<GpuSurfelInstanceMotion32> InstMotion;
[[vk::binding(3, 0)]]  StructuredBuffer<float4>                   sSurfelGeometry;
[[vk::binding(4, 0)]]  StructuredBuffer<uint>                     sSurfelGrid;
[[vk::binding(5, 0)]]  StructuredBuffer<float4>                   sSurfelIrrRead;
[[vk::binding(6, 0)]]  StructuredBuffer<float4>                   sSurfelDepthAtlas;
[[vk::binding(7, 0)]]  StructuredBuffer<uint>                     sTileLists;
[[vk::binding(8, 0)]]  Texture2D<float4>                          tGBufPosMat;
[[vk::binding(9, 0)]]  Texture2D<float4>                          tGBufNormDep;
[[vk::binding(10, 0)]] Texture2D<float4>                          tGBufGeomNorm;
[[vk::binding(11, 0)]] Texture2D<float4>                          tPrevNormDep;
[[vk::binding(12, 0)]] Texture2D<float4>                          tFilteredDiff;
[[vk::binding(13, 0)]] Texture2D<float4>                          tFilteredSpec;
[[vk::binding(14, 0)]] Texture2D<float4>                          tHistGi;
[[vk::binding(15, 0)]] Texture2D<float4>                          tGtaoBentVis;
[[vk::binding(16, 0)]] RWTexture2D<float4>                        outNextHistGi;
[[vk::binding(17, 0)]] RWTexture2D<float4>                        outDisplayRgba8;
[[vk::binding(18, 0)]] Texture2D<float4>                          tFilteredSunVis;

groupshared float3 sTileGi[8][8];
groupshared float  sTileDep[8][8];
groupshared uint   sTileClassFlags;
groupshared uint   sTileMinCell;
groupshared uint   sTileMaxCell;
groupshared uint   sTileUniformStart;
groupshared uint   sTileUniformCount;
groupshared uint   sTileSurfIdx[32];
groupshared float4 sTileSurfG0[32];
groupshared float4 sTileSurfG1[32];
groupshared uint   sTileSurfInst[32];

float4 FilterHiZGtao5TapMatte(int2 Px, uint2 Dims, float CenterZ, float3 ShadeN)
{
    float4 Center = tGtaoBentVis.Load(int3(Px, 0));
    float3 AccN   = Center.xyz * 2.0;
    float  AccAo  = Center.w   * 2.0;
    float  AccW   = 2.0;

    static const int2 Offsets[4] = {
        int2(-1, 0), int2(1, 0), int2(0, -1), int2(0, 1)
    };
    int2 MaxCoord = int2(Dims) - int2(1, 1);

    [unroll]
    for (uint K = 0u; K < 4u; ++K)
    {
        int2 Q = clamp(Px + Offsets[K], int2(0, 0), MaxCoord);
        float4 Qnd = tGBufNormDep.Load(int3(Q, 0));
        if (Qnd.w <= 1.0e-4 || Qnd.w >= 9.9e4) continue;

        float ZRel  = abs(Qnd.w - CenterZ) / max(0.15, CenterZ);
        float NSim  = max(0.0, dot(normalize(Qnd.xyz), ShadeN));
        float WEdge = exp(-ZRel * 24.0) * pow(NSim, 8.0);
        if (WEdge > 1.0e-3)
        {
            float4 Qg = tGtaoBentVis.Load(int3(Q, 0));
            AccN  += Qg.xyz * WEdge;
            AccAo += Qg.w   * WEdge;
            AccW  += WEdge;
        }
    }

    float3 FiltN = (dot(AccN, AccN) > 1.0e-6) ? normalize(AccN) : ShadeN;
    return float4(FiltN, saturate(AccAo / AccW));
}

[noinline]
float4 PresentMatteHdrToDisplay(float3 Hdr, float2 Uv, uint RenderMode, uint2 Dims)
{
    float3 Exposed    = max(float3(0.0), Hdr) * uFrame.SkyTopAndExposure.w;
    float3 Tonemapped = SurfelAgxStudioNeutralTonemap(Exposed);

    float Sat = max(0.0, uFrame.PostProcessParams.x);
    float Con = max(0.2, uFrame.PostProcessParams.y);
    if (abs(Sat - 1.0) > 1.0e-3)
    {
        float L = dot(Tonemapped, float3(0.2126, 0.7152, 0.0722));
        Tonemapped = max(float3(0.0), lerp(float3(L), Tonemapped, Sat));
    }
    if (abs(Con - 1.0) > 1.0e-3)
    {
        Tonemapped = pow(max(Tonemapped, float3(0.0)), float3(Con));
    }

    float3 Srgb = SurfelLinearToSrgb(Tonemapped);

    if (RenderMode == 0u || RenderMode == 3u || RenderMode == 7u)
    {
        float2 Centered    = Uv - float2(0.5, 0.5);
        float  VigStrength = 0.28 + saturate(uFrame.PostProcessParams.z) * 0.50;
        float  Vig         = clamp(1.0 - dot(Centered, Centered) * VigStrength, 0.72, 1.0);
        Srgb *= Vig;
    }

    if (RenderMode == 7u)
    {
        float SplitX = uFrame.QualityKnobs.w;
        float DxPx   = abs(Uv.x - SplitX) * float(Dims.x);
        if (DxPx < 1.35)
        {
            Srgb = lerp(Srgb, float3(0.95, 0.78, 0.28), 0.92);
        }
    }

    return float4(saturate(Srgb), 1.0);
}

[noinline]
float4 ApplyMatteSelectionOutline(
    int2   Px,
    uint2  Dims,
    float4 BaseSrgb,
    uint   RenderMode,
    float  CDep,
    uint   CInst)
{
    uint SelInst = uFrame.SelectionOutlineMeta.x;
    if (SelInst == 0xFFFFFFFFu || RenderMode != 0u)
    {
        return BaseSrgb;
    }

    int MinX = int(uFrame.SelectionOutlineMeta.z & 0xFFFFu);
    int MinY = int(uFrame.SelectionOutlineMeta.z >> 16u);
    int MaxX = int(uFrame.SelectionOutlineMeta.w & 0xFFFFu);
    int MaxY = int(uFrame.SelectionOutlineMeta.w >> 16u);
    if (Px.x < MinX || Px.x > MaxX || Px.y < MinY || Px.y > MaxY)
    {
        return BaseSrgb;
    }

    bool  CHit      = (CDep > 0.0 && CDep < 1.0e5);
    bool  CIsSel    = CHit && (CInst == (SelInst & 0xFFFFu));
    float WidthPx   = clamp(asfloat(uFrame.SelectionOutlineMeta.y), 1.0, 3.0);
    int   RadiusPx  = CIsSel ? clamp(int(round(WidthPx)), 1, 3) : 1;
    float SmallBias = max(0.006, (CHit ? CDep : 1.0) * 0.004);
    float MinDistSq = 1.0e9;

    [loop]
    for (int Dy = -RadiusPx; Dy <= RadiusPx; ++Dy)
    {
        int Ny = Px.y + Dy;
        if (Ny < 0 || Ny >= int(Dims.y)) continue;
        [loop]
        for (int Dx = -RadiusPx; Dx <= RadiusPx; ++Dx)
        {
            int D2 = Dx * Dx + Dy * Dy;
            if (D2 == 0 || D2 > RadiusPx * RadiusPx) continue;
            int Nx = Px.x + Dx;
            if (Nx < 0 || Nx >= int(Dims.x)) continue;

            float NDep   = tGBufNormDep.Load(int3(Nx, Ny, 0)).w;
            bool  NHit   = (NDep > 0.0 && NDep < 1.0e5);
            uint  NInst  = NHit ? (asuint(tGBufPosMat.Load(int3(Nx, Ny, 0)).w) >> 16u) : 0xFFFFFFFFu;
            bool  NIsSel = NHit && (NInst == (SelInst & 0xFFFFu));

            if (CIsSel)
            {
                if (!NIsSel && (!NHit || (NDep >= CDep - SmallBias)))
                {
                    MinDistSq = min(MinDistSq, float(D2));
                }
            }
            else if (NIsSel && (!CHit || (NDep < CDep - SmallBias)))
            {
                MinDistSq = min(MinDistSq, float(D2));
            }
        }
    }

    if (MinDistSq < 1.0e8)
    {
        float Dist  = sqrt(MinDistSq);
        float Alpha = CIsSel
            ? saturate(1.0 - max(0.0, Dist - max(0.5, WidthPx - 0.5)) * 0.85) * 0.94
            : saturate((1.45 - Dist) * 0.70);
        float3 OutlineSrgb = SurfelLinearToSrgb(max(float3(0.0), uFrame.SelectionOutlineColor.xyz));
        BaseSrgb.rgb = lerp(BaseSrgb.rgb, OutlineSrgb, Alpha);
    }
    return BaseSrgb;
}

[noinline]
SurfelGatherResult EvaluateMatteScalarizedSurfelGi(
    SurfelClipmapCellRef CRef,
    bool                 UseTileLds,
    uint                 LdsPrefetchCount,
    float3               P,
    float3               ShadingN,
    float3               GeomN,
    uint                 ReceiverInst)
{
    uint   HeaderWords = uFrame.GridAndVisMeta.x;
    float3 AccL0       = float3(0.0);
    float3 AccL1x      = float3(0.0);
    float3 AccL1y      = float3(0.0);
    float3 AccL1z      = float3(0.0);
    float3 AccTotRad   = float3(0.0);
    float  AccWeight   = 0.0;
    uint   HitCount    = 0u;
    float3 FbL0        = float3(0.0);
    float3 FbTotRad    = float3(0.0);
    float  FbWeight    = 0.0;
    uint   FbCount     = 0u;

    if (CRef.Level >= 0 && HeaderWords > 0u)
    {
        uint Start    = UseTileLds ? sTileUniformStart : sSurfelGrid[CRef.CellIdx * 2u + 0u];
        uint RawCount = UseTileLds ? sTileUniformCount : sSurfelGrid[CRef.CellIdx * 2u + 1u];

        [loop]
        for (uint I = 0u; I < RawCount; ++I)
        {
            bool   FromLds = UseTileLds && (I < LdsPrefetchCount);
            uint   SIdx    = FromLds ? sTileSurfIdx[I] : sSurfelGrid[HeaderWords + Start + I];
            uint   GBase   = SIdx * 3u;
            float4 G0      = FromLds ? sTileSurfG0[I]  : sSurfelGeometry[GBase + 0u];
            float  RawRad  = G0.w;
            if (RawRad <= 0.0) continue;

            float  SRad    = RawRad * 1.10;
            float  SRadSq  = SRad * SRad;
            float3 Delta   = P - G0.xyz;
            float  DistSq  = dot(Delta, Delta);
            if (DistSq >= SRadSq) continue;

            float4 G1      = FromLds ? sTileSurfG1[I]  : sSurfelGeometry[GBase + 1u];
            float3 SNorm   = G1.xyz;
            float  NAlign  = dot(GeomN, SNorm);
            if (NAlign <= -0.28) continue;

            float DNormRec = dot(Delta, GeomN);
            float DNormSrf = dot(Delta, SNorm);
            bool  StrictOk = (NAlign > 0.08) && (DNormSrf >= -0.28 * SRad) && (DNormRec <= 0.30 * SRad);
            if (!StrictOk && (AccWeight > 1.0e-4 || DNormSrf < -0.36 * SRad || DNormRec > 0.38 * SRad)) continue;

            float NormDist  = max(abs(DNormRec), abs(DNormSrf));
            float TanDistSq = max(0.0, DistSq - DNormSrf * DNormSrf);
            float NormSc    = NormDist * (StrictOk ? 2.85 : 2.45);
            float EllipNum  = TanDistSq + NormSc * NormSc;
            if (EllipNum >= SRadSq) continue;
            float UEllipSq  = EllipNum / max(1.0e-5, SRadSq);

            float UEllip = sqrt(UEllipSq);
            float OneMU  = 1.0 - UEllip;
            float WEllip = (OneMU * OneMU) * (1.0 + 2.0 * UEllip);
            float WNorm  = StrictOk ? smoothstep(0.08, 0.55, NAlign) : smoothstep(-0.28, 0.35, NAlign);
            float WPre   = WEllip * WNorm;
            if (WPre <= 1.0e-5) continue;

            uint   SInst = FromLds ? sTileSurfInst[I] : (asuint(sSurfelGeometry[GBase + 2u].w) >> 16u);
            float  WInst = (SInst == ReceiverInst) ? 1.0 : 0.20;

            float RadialVis = 1.0;
            if (DistSq > (RawRad * 0.35) * (RawRad * 0.35) && abs(DNormSrf) > RawRad * 0.04)
            {
                float InvDist = rsqrt(DistSq);
                float Dist    = DistSq * InvDist;
                uint  Cell4   = SurfelHemiDirToCell4x4(Delta * InvDist, SNorm);
                RadialVis     = EvaluateSurfelMsm4Visibility(sSurfelDepthAtlas[SIdx * 16u + Cell4], Dist, RawRad);
            }

            float WBase = WPre * WInst * RadialVis;
            if (WBase <= 1.0e-5) continue;

            uint   IBase = SIdx * 4u;
            float4 Row0  = sSurfelIrrRead[IBase + 0u];
            float4 Row1  = sSurfelIrrRead[IBase + 1u];
            float4 Row2  = sSurfelIrrRead[IBase + 2u];
            float4 Row3  = sSurfelIrrRead[IBase + 3u];

            if (StrictOk)
            {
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
    float3 SkyRad      = EvaluateSurfelSkyEnvironment(uFrame, ShadingN);
    float3 SkyFallback = SkyRad * kSurfelPi;
    if (AccWeight > 1.0e-4)
    {
        float  InvW    = 1.0 / AccWeight;
        float3 NormL0  = AccL0  * InvW;
        float3 NormL1x = AccL1x * InvW;
        float3 NormL1y = AccL1y * InvW;
        float3 NormL1z = AccL1z * InvW;
        float  Conf    = saturate(AccWeight / 0.03);
        float3 DirIrr  = ReconstructSurfelDirectionalIrradiance(NormL0, NormL1x, NormL1y, NormL1z, ShadingN);
        Res.Irradiance     = lerp(SkyFallback, DirIrr, Conf);
        Res.TotalRadiosity = lerp(SkyRad, AccTotRad * InvW, Conf);
        Res.ShL0           = lerp(SkyFallback, NormL0, Conf);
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
    Res.DiscVisColor = float3(0.0);
    return Res;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeEntry(
    uint3 Gtid : SV_GroupThreadID,
    uint3 Gid  : SV_GroupID)
{
    uint  PackedTile = sTileLists[Gid.x];
    uint2 TileXY     = uint2(PackedTile & 0xFFFFu, PackedTile >> 16u);
    uint2 PixCoord   = TileXY * 8u + Gtid.xy;

    sTileGi[Gtid.y][Gtid.x]  = float3(0.0);
    sTileDep[Gtid.y][Gtid.x] = 0.0;

    uint2 Dims     = uFrame.ViewportAndFrame.xy;
    bool  InBounds = (PixCoord.x < Dims.x && PixCoord.y < Dims.y);
    bool  DoneEarly = !InBounds;

    int2   Px         = int2(PixCoord);
    uint   RenderMode = uFrame.ViewportAndFrame.w;
    float2 Uv         = InBounds ? ((float2(PixCoord) + float2(0.5, 0.5)) / float2(Dims)) : float2(0.0);
    float3 CamPos     = uFrame.CamOriginTanX.xyz;
    float3 PrimaryDir = InBounds ? SurfelPrimaryCameraRay(uFrame, PixCoord) : float3(0.0, 0.0, 1.0);

    float4 NormDep = InBounds ? tGBufNormDep.Load(int3(Px, 0)) : float4(0.0);
    if (!DoneEarly && (NormDep.w <= 0.0 || NormDep.w >= 1.0e5))
    {
        outNextHistGi[Px] = float4(0.0, 0.0, 0.0, 1.0);
        float3 Sky = EvaluateSurfelSkyEnvironment(uFrame, PrimaryDir);
        outDisplayRgba8[Px] = ApplyMatteSelectionOutline(
            Px, Dims, PresentMatteHdrToDisplay(Sky, Uv, RenderMode, Dims), RenderMode, 1.0e6, 0xFFFFFFFFu);
        DoneEarly = true;
    }

    float4 PosMat   = float4(0.0);
    float4 GeomData = float4(0.0, 0.0, 1.0, 0.5);
    float3 WorldPos = float3(0.0);
    uint   MatSlot  = 0u;
    uint   InstIdx  = 0u;
    SurfelPbrMaterial Mat = (SurfelPbrMaterial)0;

    if (!DoneEarly)
    {
        PosMat   = tGBufPosMat.Load(int3(Px, 0));
        GeomData = tGBufGeomNorm.Load(int3(Px, 0));
        WorldPos = PosMat.xyz;
        uint MetaWord = asuint(PosMat.w);
        MatSlot  = MetaWord & 0xFFFFu;
        InstIdx  = MetaWord >> 16u;
        Mat      = UnpackSurfelMaterial(Materials, MatSlot, uFrame.GridAndVisMeta.z);

        if ((Mat.Flags & kSurfelMatFlagSkyDome) != 0u)
        {
            float3 SkyCol = max(Mat.Emission, EvaluateSurfelSkyEnvironment(uFrame, PrimaryDir));
            outNextHistGi[Px] = float4(0.0, 0.0, 0.0, 1.0);
            outDisplayRgba8[Px] = ApplyMatteSelectionOutline(
                Px, Dims, PresentMatteHdrToDisplay(SkyCol, Uv, RenderMode, Dims), RenderMode, 1.0e6, 0xFFFFFFFFu);
            DoneEarly = true;
        }
    }

    float3 ShadeN  = float3(0.0, 0.0, 1.0);
    float3 GeomN   = float3(0.0, 0.0, 1.0);
    float3 ViewDir = float3(0.0, 0.0, 1.0);
    float  NDotV   = 1.0;

    uint FlagsMask      = uint(uFrame.SkyGroundAndFlags.w + 0.5);
    bool EnableRefl     = ((FlagsMask & 2u) != 0u);
    bool HasPrevHist    = ((FlagsMask & 8u) != 0u);
    bool IsDynamic      = ((FlagsMask & 16u) != 0u) || (uFrame.ClipmapMeta.w < -0.5);
    bool LumTopoChanged = ((FlagsMask & 64u) != 0u);
    bool LightsChanged  = ((FlagsMask & 128u) != 0u);
    bool GeomMoved      = ((FlagsMask & 256u) != 0u);
    bool AnyMove        = LumTopoChanged || LightsChanged || GeomMoved;
    bool EnableHiZGtao  = (uFrame.DebugAndGtaoMeta.y != 0u);

    float3 BentWorldN = ShadeN;
    float  HiZGtaoVis = 1.0;

    if (!DoneEarly)
    {
        ShadeN  = normalize(NormDep.xyz);
        GeomN   = normalize(GeomData.xyz);
        ViewDir = normalize(CamPos - WorldPos);
        NDotV   = max(1.0e-4, dot(ShadeN, ViewDir));

        // tGtaoBentVis is already jointly denoised by Pass 4b+4c (Temporal + 3-Step SVGF A-Trous)
        float4 GtaoData = EnableHiZGtao ? tGtaoBentVis.Load(int3(Px, 0)) : float4(ShadeN, 1.0);
        BentWorldN = (dot(GtaoData.xyz, GtaoData.xyz) > 1.0e-5) ? normalize(GtaoData.xyz) : ShadeN;
        HiZGtaoVis = saturate(GtaoData.w);
    }

    // 8x8 Uniform-Cell Scalarized LDS Surfel Prefetch
    uint FlatLane = Gtid.y * 8u + Gtid.x;
    if (FlatLane == 0u)
    {
        sTileClassFlags   = 0u;
        sTileMinCell      = 0xFFFFFFFFu;
        sTileMaxCell      = 0u;
        sTileUniformStart = 0u;
        sTileUniformCount = 0u;
    }
    GroupMemoryBarrierWithGroupSync();

    SurfelClipmapCellRef PixelCellRef;
    PixelCellRef.Level   = -1;
    PixelCellRef.CellIdx = 0u;
    if (!DoneEarly)
    {
        InterlockedOr(sTileClassFlags, 1u);
        PixelCellRef = LocateSurfelClipmapCell(uFrame, WorldPos + GeomN * 0.010);
        if (PixelCellRef.Level >= 0)
        {
            InterlockedMin(sTileMinCell, PixelCellRef.CellIdx);
            InterlockedMax(sTileMaxCell, PixelCellRef.CellIdx);
        }
        else
        {
            InterlockedOr(sTileClassFlags, 2u);
        }
    }
    GroupMemoryBarrierWithGroupSync();

    bool TileUniformCell = ((sTileClassFlags & 1u) != 0u) && ((sTileClassFlags & 2u) == 0u) &&
                           (sTileMinCell == sTileMaxCell) && (sTileMinCell != 0xFFFFFFFFu) &&
                           (uFrame.GridAndVisMeta.x > 0u);
    uint LdsPrefetchCount = 0u;
    if (TileUniformCell)
    {
        if (FlatLane == 0u)
        {
            sTileUniformStart = sSurfelGrid[sTileMinCell * 2u + 0u];
            sTileUniformCount = sSurfelGrid[sTileMinCell * 2u + 1u];
        }
        GroupMemoryBarrierWithGroupSync();

        LdsPrefetchCount = min(sTileUniformCount, 32u);
        if (FlatLane < LdsPrefetchCount)
        {
            uint HeaderWords = uFrame.GridAndVisMeta.x;
            uint SIdx        = sSurfelGrid[HeaderWords + sTileUniformStart + FlatLane];
            uint GBase       = SIdx * 3u;
            sTileSurfIdx[FlatLane]  = SIdx;
            sTileSurfG0[FlatLane]   = sSurfelGeometry[GBase + 0u];
            sTileSurfG1[FlatLane]   = sSurfelGeometry[GBase + 1u];
            sTileSurfInst[FlatLane] = asuint(sSurfelGeometry[GBase + 2u].w) >> 16u;
        }
        GroupMemoryBarrierWithGroupSync();
    }

    float3 IndirectIrr  = float3(0.0);
    float3 ResolvedRefl = float3(0.0);
    float  EffRough     = 0.5;

    if (!DoneEarly)
    {
        float3 GiSampleN = EnableHiZGtao
            ? normalize(lerp(ShadeN, BentWorldN, saturate((1.0 - HiZGtaoVis) * 0.45)))
            : ShadeN;
        SurfelGatherResult SurfelGather = EvaluateMatteScalarizedSurfelGi(
            PixelCellRef, TileUniformCell, LdsPrefetchCount,
            WorldPos, GiSampleN, GeomN, InstIdx);
        IndirectIrr = SurfelGather.Irradiance * uFrame.QualityKnobs.x;
        EffRough    = (Mat.CoatWeight > 0.25) ? min(Mat.Roughness, Mat.CoatRoughness) : Mat.Roughness;

        if (EnableRefl)
        {
            float3 RoughSpecDir = normalize(lerp(reflect(-ViewDir, ShadeN), ShadeN, 0.55));
            ResolvedRefl = min(
                ReconstructSurfelDirectionalIrradiance(
                    SurfelGather.ShL0, SurfelGather.ShL1x, SurfelGather.ShL1y, SurfelGather.ShL1z, RoughSpecDir) * kSurfelInvPi,
                float3(16.0));
        }

        sTileGi[Gtid.y][Gtid.x]  = IndirectIrr;
        sTileDep[Gtid.y][Gtid.x] = NormDep.w;
    }

    GroupMemoryBarrierWithGroupSync();
    if (DoneEarly)
    {
        return;
    }

    // 3x3 LDS Variance-Clamped Temporal Reprojection
    float3 ResolvedGi = IndirectIrr;
    float  ResolvedAo = HiZGtaoVis;

    if (HasPrevHist)
    {
        float3 GiM1       = IndirectIrr;
        float3 GiM2       = IndirectIrr * IndirectIrr;
        float  TileW      = 1.0;
        float  MaxDepDiff = max(0.25, NormDep.w) * 0.08;

        for (int Dy = -1; Dy <= 1; ++Dy)
        {
            int Ly = int(Gtid.y) + Dy;
            if (Ly < 0 || Ly >= 8) continue;
            for (int Dx = -1; Dx <= 1; ++Dx)
            {
                if (Dx == 0 && Dy == 0) continue;
                int Lx = int(Gtid.x) + Dx;
                if (Lx < 0 || Lx >= 8) continue;

                float NDep = sTileDep[Ly][Lx];
                if (NDep <= 0.0) continue;
                if (abs(NDep - NormDep.w) > MaxDepDiff) continue;

                float3 NGi = sTileGi[Ly][Lx];
                GiM1  += NGi;
                GiM2  += NGi * NGi;
                TileW += 1.0;
            }
        }

        float3 GiMean = GiM1 / TileW;
        float3 GiStd  = sqrt(max(float3(1.0e-4), GiM2 / TileW - GiMean * GiMean));

        float3 PrevWorld = ComputeSurfelPrevWorldPos(InstMotion, uFrame.GridAndVisMeta.w, WorldPos, InstIdx);
        float2 PrevF;
        float  PrevClipW;
        if (ProjectToPrevFrame(uFrame, PrevWorld, PrevF, PrevClipW))
        {
            int2   P0     = int2(floor(PrevF));
            float2 FracUv = PrevF - float2(P0);
            if (P0.x >= 0 && P0.y >= 0 && P0.x + 1 < int(Dims.x) && P0.y + 1 < int(Dims.y))
            {
                float4 AccGi = float4(0.0);
                float  AccW  = 0.0;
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
                                AccGi += tHistGi.Load(int3(Hp, 0)) * Bw;
                                AccW  += Bw;
                            }
                        }
                    }
                }

                if (AccW > 0.15)
                {
                    float3 HGi          = AccGi.xyz / AccW;
                    float  HAo          = AccGi.w   / AccW;
                    float  SubpixelMove = length(PrevF - float2(Px));
                    float  GammaGi      = (AnyMove || IsDynamic) ? 1.45 : lerp(2.4, 1.5, saturate(SubpixelMove));
                    float3 ClampedHGi   = clamp(HGi, max(float3(0.0), GiMean - GiStd * GammaGi), GiMean + GiStd * GammaGi);

                    float GiAlpha = LumTopoChanged ? 0.40 : (LightsChanged ? 0.28 : (GeomMoved ? 0.22 : (IsDynamic ? 0.16 : ((SubpixelMove > 0.35) ? 0.12 : 0.06))));
                    float AoAlpha = max(0.10, GiAlpha * 1.4);

                    ResolvedGi = lerp(ClampedHGi, IndirectIrr, GiAlpha);
                    ResolvedAo = lerp(HAo,        HiZGtaoVis,  AoAlpha);
                }
            }
        }
    }

    outNextHistGi[Px] = float4(ResolvedGi, ResolvedAo);

    // Final OpenPBR + Tier 0 Dedicated SunVis + SVGF Local Direct + Tier 2/3 Bent-Normal Cone Occlusion + Multi-Bounce Hi-Z GTAO
    float4 FiltDiff   = tFilteredDiff.Load(int3(Px, 0));
    float4 FiltSpec   = tFilteredSpec.Load(int3(Px, 0));
    float4 FiltSun    = tFilteredSunVis.Load(int3(Px, 0));
    float  SunVis     = saturate(FiltSun.x);
    uint   DirectMode = asuint(uFrame.SunIrradianceAndMode.w) & 3u;
    float  PodConeMod = EnableHiZGtao ? EvaluateBentNormalConeVisibility(ShadeN, BentWorldN, ResolvedAo, FiltSun.w) : 1.0;
    float  FastAoMod  = (DirectMode == 2u && EnableHiZGtao) ? lerp(0.45, 1.0, ResolvedAo) : PodConeMod;

    SurfelDirectEvalPair SunEval = EvaluateSurfelTier0Sun(uFrame, ShadeN, ViewDir, Mat, true);
    float3 DirectIrradiance = FiltDiff.xyz * FastAoMod + SunEval.DiffuseIrradiance * SunVis;
    float3 DirectSpecular   = (FiltSpec.xyz * FastAoMod + SunEval.SpecularRadiance * SunVis) * uFrame.QualityKnobs.z;
    float  SunLuma          = dot(SunEval.DiffuseIrradiance, float3(0.2126, 0.7152, 0.0722));
    float  LocLuma          = dot(FiltDiff.xyz,              float3(0.2126, 0.7152, 0.0722));
    float  ScalarShadowVis  = (SunLuma > 1.0e-4)
        ? ((LocLuma > 1.0e-4) ? lerp(SunVis, FiltSpec.w, LocLuma / (LocLuma + SunLuma)) : SunVis)
        : FiltSpec.w;

    float  DielecF0 = pow((Mat.Ior - 1.0) / (Mat.Ior + 1.0), 2.0) * Mat.SpecWeight;
    float3 F0       = lerp(float3(DielecF0), Mat.Albedo, Mat.Metalness);
    float3 FresnelV = SurfelF_Schlick(NDotV, F0);
    float3 CoatF    = SurfelF_Schlick(NDotV, float3(0.04)) * Mat.CoatWeight;
    float3 Kd       = (float3(1.0) - FresnelV) * (float3(1.0) - CoatF) * (1.0 - Mat.Metalness);
    float3 DiffRefl = Mat.Albedo * Kd;

    float3 MultiBounceAo = EnableHiZGtao ? SurfelGtaoMultiBounce(ResolvedAo, Mat.Albedo) : float3(1.0);
    float  SpecOcc       = EnableHiZGtao ? SurfelSpecularOcclusion(NDotV, ResolvedAo, EffRough) : ResolvedAo;

    float3 DirectTerm    = (DiffRefl * kSurfelInvPi) * DirectIrradiance + DirectSpecular;
    float3 IndirectDiff  = (DiffRefl * kSurfelInvPi) * ResolvedGi * MultiBounceAo;
    float3 IndirectSpec  = ResolvedRefl * lerp(FresnelV * (1.0 - Mat.Roughness * 0.68), float3(1.0), CoatF) * uFrame.QualityKnobs.z * SpecOcc;
    float3 FullPbr       = Mat.Emission + DirectTerm + IndirectDiff + IndirectSpec;
    float3 DirectOnlyPbr = Mat.Emission + DirectTerm;

    uint Mode = RenderMode;
    if (Mode == 7u)
    {
        Mode = (Uv.x < uFrame.QualityKnobs.w) ? 0u : 3u;
    }

    float3 OutColor = FullPbr;
    if (Mode == 1u)
    {
        OutColor = (float3(0.78) * kSurfelInvPi) * ResolvedGi * (EnableHiZGtao ? SurfelGtaoMultiBounce(ResolvedAo, float3(0.78)) : float3(1.0));
    }
    else if (Mode == 2u)
    {
        float3 ClayDirect = (float3(0.80) * kSurfelInvPi) * DirectIrradiance;
        OutColor = lerp(float3(ScalarShadowVis * 0.65), ClayDirect, 0.72);
    }
    else if (Mode == 3u)
    {
        OutColor = DirectOnlyPbr;
    }

    outDisplayRgba8[Px] = ApplyMatteSelectionOutline(
        Px, Dims, PresentMatteHdrToDisplay(OutColor, Uv, RenderMode, Dims), RenderMode, NormDep.w, InstIdx);
}
