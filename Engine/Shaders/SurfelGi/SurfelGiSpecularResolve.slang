/*============================================================================================================================================
                                                    SURFELGISPECULARRESOLVE.SLANG
============================================================================================================================================*/
// Passes 5 + 6: 3D World Surfel SH1 Gather + Hi-Z GTAO (Multi-Bounce Colored AO & Bent Normals) + Optional CWBVH8 Contact Ray
// + CWBVH8 Glossy/Clearcoat Reflections + Thin-Glass Cabin Refraction + Clip-W Temporal Stabilization
// + Full Viewport Debug Dropdown (G-Buffer, Hi-Z GTAO Occlusion & Bent Normals, All 9 HTML Surfel Modes) + AgX Studio Neutral -> RGBA8!

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms>   uFrame;
[[vk::binding(1, 0)]]  StructuredBuffer<float4>                   CwbvhNodes;
[[vk::binding(2, 0)]]  StructuredBuffer<float4>                   CwbvhTris;
[[vk::binding(3, 0)]]  StructuredBuffer<GpuCwbvhTriShading64>     CwbvhShading;
[[vk::binding(4, 0)]]  StructuredBuffer<GpuCwbvhTlasNode32>       TlasNodes;
[[vk::binding(5, 0)]]  StructuredBuffer<GpuCwbvhTlasInstance128>  TlasInstances;
[[vk::binding(6, 0)]]  StructuredBuffer<uint>                     TlasPrimIndices;
[[vk::binding(7, 0)]]  StructuredBuffer<GpuSurfelMaterial80>      Materials;
[[vk::binding(8, 0)]]  StructuredBuffer<GpuSurfelInstanceMotion32> InstMotion;
[[vk::binding(9, 0)]]  StructuredBuffer<float4>                   sSurfelGeometry;
[[vk::binding(10, 0)]] StructuredBuffer<uint>                     sSurfelGrid;
[[vk::binding(11, 0)]] StructuredBuffer<float4>                   sSurfelIrrRead;
[[vk::binding(12, 0)]] StructuredBuffer<uint>                     sBlueNoise;
[[vk::binding(13, 0)]] Texture2D<float4>                          tGBufPosMat;
[[vk::binding(14, 0)]] Texture2D<float4>                          tGBufNormDep;
[[vk::binding(15, 0)]] Texture2D<float4>                          tGBufGeomNorm;
[[vk::binding(16, 0)]] Texture2D<float4>                          tPrevNormDep;
[[vk::binding(17, 0)]] Texture2D<float4>                          tFilteredDiff;
[[vk::binding(18, 0)]] Texture2D<float4>                          tFilteredSpec;
[[vk::binding(19, 0)]] Texture2D<float4>                          tHistGi;
[[vk::binding(20, 0)]] Texture2D<float4>                          tHistRefl;
[[vk::binding(21, 0)]] RWTexture2D<float4>                        outNextHistGi;
[[vk::binding(22, 0)]] RWTexture2D<float4>                        outNextHistRefl;
[[vk::binding(23, 0)]] RWTexture2D<float4>                        outDisplayRgba8;
[[vk::binding(24, 0)]] Texture2D<float4>                          tGtaoBentVis; // (WorldBentNormal.xyz, AoVisibility)

float3 EvaluateSecondaryLitRadiance(SurfelRayHit Hit, float3 IncomingDir)
{
    SurfelPbrMaterial HMat = UnpackSurfelMaterial(Materials, Hit.MatSlot, uFrame.GridAndVisMeta.z);
    if ((HMat.Flags & kSurfelMatFlagSkyDome) != 0u)
    {
        return EvaluateSurfelSkyEnvironment(uFrame, IncomingDir);
    }
    SurfelGatherResult Gi = EvaluateWorldSurfelGi(
        uFrame, sSurfelGeometry, sSurfelGrid, sSurfelIrrRead,
        Hit.WorldPos, Hit.WorldNormal, Hit.GeomNormal, Hit.InstIdx, false);
    return max(HMat.Emission, Gi.TotalRadiosity);
}

float3 SurfelHeatmapTurbo(float TIn)
{
    float T = saturate(TIn);
    return saturate(float3(
        0.13572 + T * (4.61539 + T * (-42.6603 + T * (132.131 - T * 152.942 + T * T * 59.286))),
        0.09140 + T * (2.19418 + T * (4.84296 + T * (-14.1850 + T * (4.27729 + T * 2.82956)))),
        0.10667 + T * (12.6419 + T * (-60.5820 + T * (110.362 - T * 89.9031 + T * T * 27.3482)))));
}

// Fast 5-tap edge-aware cross-bilateral filter on Hi-Z GTAO (WorldBentNormal.xyz, AoVisibility)
float4 FilterHiZGtao5Tap(int2 Px, uint2 Dims, float CenterZ, float3 ShadeN)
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

float4 PresentHdrToDisplay(float3 Hdr, float2 Uv, uint RenderMode, uint2 Dims)
{
    float3 Exposed = max(float3(0.0), Hdr) * uFrame.SkyTopAndExposure.w;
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
        float2 Centered = Uv - float2(0.5, 0.5);
        float  VigStrength = 0.28 + saturate(uFrame.PostProcessParams.z) * 0.50;
        float  Vig = clamp(1.0 - dot(Centered, Centered) * VigStrength, 0.72, 1.0);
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

// Depth-occluded silhouette selection outline (0.000 ms when no instance is selected).
// Prevents selecting a large background wall/floor from painting outlines over foreground objects.
[noinline]
float4 ApplySurfelSelectionOutline(
    int2   Px,
    uint2  Dims,
    float4 BaseSrgb,
    uint   DebugChannel,
    uint   RenderMode,
    float  CDep,
    uint   CInst)
{
    uint SelInst = uFrame.SelectionOutlineMeta.x;
    if (SelInst == 0xFFFFFFFFu || DebugChannel != 0u || RenderMode != 0u)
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

groupshared float3 sTileGi[8][8];
groupshared float3 sTileRefl[8][8];
groupshared float  sTileDep[8][8];

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeEntry(uint3 Tid : SV_DispatchThreadID, uint3 Gtid : SV_GroupThreadID)
{
    sTileGi[Gtid.y][Gtid.x]   = float3(0.0);
    sTileRefl[Gtid.y][Gtid.x] = float3(0.0);
    sTileDep[Gtid.y][Gtid.x]  = -1.0;

    uint2 Dims     = uFrame.ViewportAndFrame.xy;
    bool  InBounds = (Tid.x < Dims.x && Tid.y < Dims.y);
    bool  DoneEarly = !InBounds;

    int2   Px           = int2(Tid.xy);
    float2 Uv           = InBounds ? ((float2(Tid.xy) + float2(0.5, 0.5)) / float2(Dims)) : float2(0.0);
    uint   DebugChannel = uFrame.DebugAndGtaoMeta.x;
    // Map Debug Dropdown Surfel GI views (30..37) directly onto HTML Modes (1..8)
    uint   RenderMode   = (DebugChannel >= 30u && DebugChannel <= 37u)
        ? (DebugChannel - 29u)
        : uFrame.ViewportAndFrame.w;

    float3 CamPos     = uFrame.CamOriginTanX.xyz;
    float3 PrimaryDir = InBounds ? SurfelPrimaryCameraRay(uFrame, Tid.xy) : float3(0.0, 0.0, 1.0);
    float4 NormDep    = InBounds ? tGBufNormDep.Load(int3(Px, 0)) : float4(0.0);

    if (!DoneEarly && (NormDep.w <= 0.0 || NormDep.w >= 1.0e5))
    {
        outNextHistGi[Px]   = float4(0.0, 0.0, 0.0, 1.0);
        outNextHistRefl[Px] = float4(0.0);
        if (DebugChannel == 28u || DebugChannel == 9u)
        {
            outDisplayRgba8[Px] = float4(1.0, 1.0, 1.0, 1.0);
        }
        else if (DebugChannel == 29u || DebugChannel == 3u || DebugChannel == 7u)
        {
            float3 BgN = normalize(PrimaryDir) * 0.5 + 0.5;
            outDisplayRgba8[Px] = float4(BgN, 1.0);
        }
        else if (DebugChannel == 1u)
        {
            outDisplayRgba8[Px] = float4(0.0, 0.0, 0.0, 1.0);
        }
        else
        {
            float3 Sky = EvaluateSurfelSkyEnvironment(uFrame, PrimaryDir);
            outDisplayRgba8[Px] = ApplySurfelSelectionOutline(
                Px, Dims, PresentHdrToDisplay(Sky, Uv, RenderMode, Dims), DebugChannel, RenderMode, 1.0e6, 0xFFFFFFFFu);
        }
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
            outNextHistGi[Px]   = float4(0.0, 0.0, 0.0, 1.0);
            outNextHistRefl[Px] = float4(0.0);
            if (DebugChannel == 28u || DebugChannel == 9u)
            {
                outDisplayRgba8[Px] = float4(1.0, 1.0, 1.0, 1.0);
            }
            else
            {
                outDisplayRgba8[Px] = ApplySurfelSelectionOutline(
                    Px, Dims, PresentHdrToDisplay(SkyCol, Uv, RenderMode, Dims), DebugChannel, RenderMode, 1.0e6, 0xFFFFFFFFu);
            }
            DoneEarly = true;
        }
    }

    float3 ShadeN  = float3(0.0, 0.0, 1.0);
    float3 GeomN   = float3(0.0, 0.0, 1.0);
    float  CamDist = 1.0;
    float3 ViewDir = float3(0.0, 0.0, 1.0);
    float  NDotV   = 1.0;

    if (!DoneEarly)
    {
        ShadeN  = normalize(NormDep.xyz);
        GeomN   = normalize(GeomData.xyz);
        float3 ToCam = CamPos - WorldPos;
        CamDist = length(ToCam);
        ViewDir = ToCam / max(1.0e-5, CamDist);
        NDotV   = max(1.0e-4, dot(ShadeN, ViewDir));

        // Fast early-out for pure G-Buffer debug dropdown channels (zero raytracing or surfel gather overhead!)
        if (DebugChannel >= 1u && DebugChannel <= 7u)
        {
            float3 DbgSrgb = float3(0.0);
            if (DebugChannel == 1u) // Depth
            {
                float LinD = saturate(1.0 - NormDep.w / 32.0);
                DbgSrgb = float3(LinD, LinD, LinD);
            }
            else if (DebugChannel == 2u) // Albedo
            {
                DbgSrgb = SurfelLinearToSrgb(saturate(Mat.Albedo));
            }
            else if (DebugChannel == 3u) // Shading Normal
            {
                DbgSrgb = saturate(ShadeN * 0.5 + 0.5);
            }
            else if (DebugChannel == 4u) // Roughness
            {
                DbgSrgb = float3(Mat.Roughness, Mat.Roughness, Mat.Roughness);
            }
            else if (DebugChannel == 5u) // Metalness
            {
                DbgSrgb = float3(Mat.Metalness, Mat.Metalness, Mat.Metalness);
            }
            else if (DebugChannel == 6u) // Material / Instance ID
            {
                DbgSrgb = SurfelPaletteColor(MatSlot * 37u + InstIdx * 131u + 7u);
            }
            else // 7u: Geometric Normal
            {
                DbgSrgb = saturate(GeomN * 0.5 + 0.5);
            }
            outDisplayRgba8[Px] = float4(DbgSrgb, 1.0);
            DoneEarly = true;
        }
    }

    uint FrameIdx  = uFrame.ViewportAndFrame.z;
    uint FlagsMask = uint(uFrame.SkyGroundAndFlags.w + 0.5);
    bool EnableRefl       = ((FlagsMask & 2u) != 0u);
    bool EnableContactRay = ((FlagsMask & 4u) != 0u);
    bool HasPrevHist      = ((FlagsMask & 8u) != 0u);
    bool IsDynamic        = ((FlagsMask & 16u) != 0u) || (uFrame.ClipmapMeta.w < -0.5);
    bool LumTopoChanged   = ((FlagsMask & 64u) != 0u);
    bool LightsChanged    = ((FlagsMask & 128u) != 0u);
    bool GeomMoved        = ((FlagsMask & 256u) != 0u);
    bool AnyMove          = LumTopoChanged || LightsChanged || GeomMoved;
    bool EnableHiZGtao    = (uFrame.DebugAndGtaoMeta.y != 0u);
    uint QualityTier      = uFrame.DebugAndGtaoMeta.w;
    bool IsThinGlass      = (!DoneEarly) && ((Mat.Flags & kSurfelMatFlagThinGlass) != 0u);
    bool NeedDiscVis      = (RenderMode == 4u) || (RenderMode == 8u);
    bool PureGtaoDebug    = (DebugChannel == 28u || DebugChannel == 29u || DebugChannel == 9u);

    float3 BentWorldN = ShadeN;
    float  HiZGtaoVis = 1.0;

    if (!DoneEarly)
    {
        // 0. Hi-Z GTAO 5-tap edge-aware spatial filter (gives clean crevice visibility + world bent normal!)
        float4 GtaoData = (EnableHiZGtao && !IsThinGlass) ? FilterHiZGtao5Tap(Px, Dims, NormDep.w, ShadeN) : float4(ShadeN, 1.0);
        BentWorldN = GtaoData.xyz;
        HiZGtaoVis = GtaoData.w;

        // Fast path for Hi-Z GTAO Bent Normal debug view (29)
        if (DebugChannel == 29u)
        {
            outDisplayRgba8[Px] = float4(saturate(BentWorldN * 0.5 + 0.5), 1.0);
            DoneEarly = true;
        }
    }

    SurfelGatherResult SurfelGather = (SurfelGatherResult)0;
    float3 IndirectIrr      = float3(0.0);
    float  CombinedAo       = HiZGtaoVis;
    float3 RawReflRadiance  = float3(0.0);
    float3 GlassTransmitted = float3(0.0);
    float  EffRough         = 0.5;
    float3 MirrorDir        = float3(0.0, 0.0, 1.0);
    bool   DidTraceReflRay  = false;
    float  ReflHitDist      = 0.0;

    if (!DoneEarly)
    {
        // 1. Primary 3D World Surfel SH1 Cloud Gather (tilted subtly toward Hi-Z GTAO Bent Normal in crevices!)
        float3 GiSampleN = (EnableHiZGtao && !IsThinGlass)
            ? normalize(lerp(ShadeN, BentWorldN, saturate((1.0 - HiZGtaoVis) * 0.45)))
            : ShadeN;
        if (!PureGtaoDebug)
        {
            SurfelGather = EvaluateWorldSurfelGi(
                uFrame, sSurfelGeometry, sSurfelGrid, sSurfelIrrRead,
                WorldPos, GiSampleN, GeomN, InstIdx, NeedDiscVis);
            IndirectIrr = SurfelGather.Irradiance * uFrame.QualityKnobs.x;
        }

        // 2 + 3. Unified Secondary CWBVH8 Ray Loop (0=ContactCrevice, 1=GlossyReflection, 2=ThinGlassTransmission)
        float ContactRange = uFrame.GiTraceKnobs.w;
        EffRough  = (Mat.CoatWeight > 0.25) ? min(Mat.Roughness, Mat.CoatRoughness) : Mat.Roughness;
        MirrorDir = reflect(-ViewDir, ShadeN);

        bool RunContactRay = EnableContactRay && ContactRange > 0.02 && !IsThinGlass && !PureGtaoDebug &&
                             (!EnableHiZGtao || QualityTier >= 4u);
        bool NeedReflWork  = !PureGtaoDebug && (RenderMode == 0u || RenderMode == 5u || RenderMode == 7u || RenderMode == 4u || DebugChannel == 11u);
        DidTraceReflRay    = NeedReflWork && EnableRefl &&
                             (IsThinGlass || Mat.CoatWeight > 0.12 || Mat.Metalness > 0.25 || Mat.Roughness < 0.29);
        bool RunGlassRay   = IsThinGlass && !PureGtaoDebug;

        // Skip loop & blue-noise buffer fetches entirely for matte/rough surfaces (~60% of frame!)
        if (RunContactRay || DidTraceReflRay || RunGlassRay)
        {
            uint StbnPhase = FrameIdx & 15u;
            [loop]
            for (uint RayPass = 0u; RayPass < 3u; ++RayPass)
            {
                bool   DoTrace   = false;
                float3 RayOrig   = float3(0.0);
                float3 RayDir    = float3(0.0);
                float  RayTMin   = 0.004;
                float  RayTMax   = 1.0;
                bool   SkipGlass = false;

                if (RayPass == 0u && RunContactRay)
                {
                    float2 BnContact = SurfelSampleBlueNoise2D(sBlueNoise, Tid.xy, StbnPhase);
                    float3 CDir = SurfelSampleCosineHemisphere(BnContact, ShadeN);
                    if (dot(CDir, GeomN) > 0.03)
                    {
                        DoTrace   = true;
                        RayOrig   = WorldPos + GeomN * clamp(0.002 + CamDist * 0.0004, 0.002, 0.012);
                        RayDir    = CDir;
                        RayTMin   = 0.004;
                        RayTMax   = ContactRange;
                        SkipGlass = true;
                    }
                }
                else if (RayPass == 1u && DidTraceReflRay)
                {
                    float3 ReflDir = MirrorDir;
                    if (EffRough > 0.14)
                    {
                        float3 RT, RB;
                        SurfelBuildOrthonormalBasis(MirrorDir, RT, RB);
                        float2 BnRefl     = SurfelSampleBlueNoise2D(sBlueNoise, Tid.xy, (EffRough > 0.22) ? (StbnPhase + 17u) : 0u);
                        float  LobeSpread = (EffRough - 0.14) * EffRough * 0.12;
                        float  RAng       = kSurfelTau * BnRefl.x;
                        float  RRad       = sqrt(BnRefl.y) * LobeSpread;
                        ReflDir = normalize(MirrorDir + (RT * cos(RAng) + RB * sin(RAng)) * RRad);
                    }
                    if (dot(ReflDir, GeomN) < 0.02)
                    {
                        ReflDir = normalize(ReflDir - GeomN * (dot(ReflDir, GeomN) - 0.03));
                    }
                    DoTrace   = true;
                    RayOrig   = WorldPos + GeomN * clamp(0.003 + CamDist * 0.0005, 0.003, 0.016);
                    RayDir    = ReflDir;
                    RayTMin   = 0.006;
                    RayTMax   = clamp(uFrame.GiTraceKnobs.y * 2.0, 16.0, 72.0);
                    SkipGlass = false;
                }
                else if (RayPass == 2u && RunGlassRay)
                {
                    DoTrace   = true;
                    RayOrig   = WorldPos - GeomN * 0.012;
                    RayDir    = -ViewDir;
                    RayTMin   = 0.015;
                    RayTMax   = 72.0;
                    SkipGlass = true;
                }

                if (!DoTrace) continue;

                SurfelRayHit Hit = TraceSurfelClosestHit(
                    CwbvhNodes, CwbvhTris, CwbvhShading,
                    TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
                    Materials, uFrame.GridAndVisMeta.z,
                    RayOrig, RayDir, RayTMin, RayTMax, SkipGlass);

                float3 HitRad = Hit.Hit
                    ? EvaluateSecondaryLitRadiance(Hit, RayDir)
                    : ((RayPass == 0u) ? float3(0.0) : EvaluateSurfelSkyEnvironment(uFrame, RayDir));

                if (RayPass == 0u)
                {
                    if (Hit.Hit)
                    {
                        float Prox  = pow(1.0 - saturate(Hit.Distance / ContactRange), 1.5);
                        IndirectIrr = lerp(IndirectIrr, min(HitRad, float3(4.0)) * kSurfelPi, Prox * 0.28);
                        float RayAo = 1.0 - Prox * 0.38;
                        CombinedAo  = EnableHiZGtao ? min(CombinedAo, RayAo) : RayAo;
                    }
                }
                else if (RayPass == 1u)
                {
                    RawReflRadiance = min(HitRad, float3(16.0));
                    ReflHitDist     = Hit.Hit ? clamp(Hit.Distance, 0.05, 64.0) : 64.0;
                }
                else
                {
                    GlassTransmitted = HitRad;
                }
            }
        }

        if (!DidTraceReflRay && !PureGtaoDebug)
        {
            // Zero-cost directional rough specular directly from primary SurfelGather SH1 bands!
            float3 RoughSpecDir = normalize(lerp(MirrorDir, ShadeN, 0.55));
            RawReflRadiance = ReconstructSurfelDirectionalIrradiance(
                SurfelGather.ShL0, SurfelGather.ShL1x, SurfelGather.ShL1y, SurfelGather.ShL1z, RoughSpecDir) * kSurfelInvPi;
        }

        if (!IsThinGlass && !PureGtaoDebug)
        {
            sTileGi[Gtid.y][Gtid.x]   = IndirectIrr;
            sTileRefl[Gtid.y][Gtid.x] = RawReflRadiance;
            sTileDep[Gtid.y][Gtid.x]  = NormDep.w;
        }
    }

    // Uniform 8x8 workgroup barrier — ALL 64 lanes reach this unconditionally!
    GroupMemoryBarrierWithGroupSync();
    if (DoneEarly)
    {
        return;
    }

    // 4. Zero-Ghosting Reprojection: 3x3 LDS Variance Clamp + Virtual Reflection Hit-Point + View-Angle Delta Rejection
    float3 ResolvedGi   = IndirectIrr;
    float3 ResolvedRefl = RawReflRadiance;
    float  ResolvedAo   = CombinedAo;
    float  ReflAge      = 1.0;

    if (HasPrevHist && !IsThinGlass)
    {
        // Compute tight 3x3 depth-gated neighborhood variance bounds from 8x8 LDS tile (0 extra VRAM reads!)
        float3 GiM1   = IndirectIrr;
        float3 GiM2   = IndirectIrr * IndirectIrr;
        float3 ReflM1 = RawReflRadiance;
        float3 ReflM2 = RawReflRadiance * RawReflRadiance;
        float  TileW  = 1.0;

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
                if (abs(NDep - NormDep.w) / max(0.25, NormDep.w) > 0.08) continue;

                float3 NGi   = sTileGi[Ly][Lx];
                float3 NRefl = sTileRefl[Ly][Lx];
                GiM1   += NGi;
                GiM2   += NGi * NGi;
                ReflM1 += NRefl;
                ReflM2 += NRefl * NRefl;
                TileW  += 1.0;
            }
        }

        float3 GiMean   = GiM1 / TileW;
        float3 GiStd    = sqrt(max(float3(1.0e-4), GiM2 / TileW - GiMean * GiMean));
        float3 ReflMean = ReflM1 / TileW;
        float3 ReflStd  = sqrt(max(float3(1.0e-4), ReflM2 / TileW - ReflMean * ReflMean));

        float3 PrevWorld = ComputeSurfelPrevWorldPos(InstMotion, uFrame.GridAndVisMeta.w, WorldPos, InstIdx);
        float2 PrevF;
        float  PrevClipW;
        if (ProjectToPrevFrame(uFrame, PrevWorld, PrevF, PrevClipW))
        {
            int2   P0     = int2(floor(PrevF));
            float2 FracUv = PrevF - float2(P0);
            if (P0.x >= 0 && P0.y >= 0 && P0.x + 1 < int(Dims.x) && P0.y + 1 < int(Dims.y))
            {
                float4 AccGi   = float4(0.0);
                float4 AccRefl = float4(0.0);
                float  AccW    = 0.0;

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
                                AccGi   += tHistGi.Load(int3(Hp, 0))   * Bw;
                                AccRefl += tHistRefl.Load(int3(Hp, 0)) * Bw;
                                AccW    += Bw;
                            }
                        }
                    }
                }

                // Virtual Reflection Hit-Point Reprojection for glossy planar floors & smooth clearcoat!
                float3 VirtReflHist  = float3(0.0);
                bool   HasVirtRefl   = false;
                if (DidTraceReflRay && EffRough < 0.25 && ReflHitDist > 0.10)
                {
                    float3 VirtWorld     = WorldPos + MirrorDir * ReflHitDist;
                    float3 PrevVirtWorld = ComputeSurfelPrevWorldPos(InstMotion, uFrame.GridAndVisMeta.w, VirtWorld, InstIdx);
                    float2 VirtPrevF;
                    float  VirtClipW;
                    if (ProjectToPrevFrame(uFrame, PrevVirtWorld, VirtPrevF, VirtClipW))
                    {
                        int2   VP0   = int2(floor(VirtPrevF));
                        float2 VFrac = VirtPrevF - float2(VP0);
                        if (VP0.x >= 0 && VP0.y >= 0 && VP0.x + 1 < int(Dims.x) && VP0.y + 1 < int(Dims.y))
                        {
                            float3 VAcc = float3(0.0);
                            float  VW   = 0.0;
                            for (int Oy = 0; Oy <= 1; ++Oy)
                            {
                                for (int Ox = 0; Ox <= 1; ++Ox)
                                {
                                    int2   VHp  = VP0 + int2(Ox, Oy);
                                    float4 VPnd = tPrevNormDep.Load(int3(VHp, 0));
                                    if (VPnd.w > 0.0 && VPnd.w < 1.0e5)
                                    {
                                        float VDepthErr = abs(VPnd.w - PrevClipW) / max(0.35, PrevClipW);
                                        float VNormSim  = dot(normalize(VPnd.xyz), ShadeN);
                                        if (VDepthErr < 0.14 && VNormSim > 0.92)
                                        {
                                            float Bw = ((Ox == 1) ? VFrac.x : (1.0 - VFrac.x)) * ((Oy == 1) ? VFrac.y : (1.0 - VFrac.y));
                                            VAcc += tHistRefl.Load(int3(VHp, 0)).xyz * Bw;
                                            VW   += Bw;
                                        }
                                    }
                                }
                            }
                            if (VW > 0.25)
                            {
                                VirtReflHist = VAcc / VW;
                                HasVirtRefl  = true;
                            }
                        }
                    }
                }

                if (AccW > 0.15)
                {
                    float3 HGi    = AccGi.xyz / AccW;
                    float  HAo    = AccGi.w / AccW;
                    float3 HRefl  = HasVirtRefl ? lerp(VirtReflHist, AccRefl.xyz / AccW, saturate(EffRough * 4.0)) : (AccRefl.xyz / AccW);
                    float  PrevRA = max(1.0, AccRefl.w / AccW);

                    float  SubpixelMove = length(PrevF - float2(Px));
                    float3 PrevViewDir  = normalize(uFrame.PrevCamOriginTanX.xyz - PrevWorld);
                    float  ViewDelta    = 1.0 - saturate(dot(PrevViewDir, ViewDir));

                    float GammaGi   = (AnyMove || IsDynamic) ? 1.45 : lerp(2.4, 1.5, saturate(SubpixelMove));
                    float GammaRefl = (AnyMove || IsDynamic) ? 1.25 : lerp(2.1, 1.05, saturate(SubpixelMove + ViewDelta * 25.0));

                    float3 ClampedHGi   = clamp(HGi,   max(float3(0.0), GiMean   - GiStd   * GammaGi),   GiMean   + GiStd   * GammaGi);
                    float3 ClampedHRefl = clamp(HRefl, max(float3(0.0), ReflMean - ReflStd * GammaRefl), ReflMean + ReflStd * GammaRefl);

                    float MaxRA = LumTopoChanged ? 2.0 : (LightsChanged ? 3.5 : (GeomMoved ? 5.0 : (IsDynamic ? 7.0 : ((SubpixelMove > 0.35) ? 10.0 : 28.0))));
                    ReflAge     = min(MaxRA, PrevRA + 1.0);

                    float GiAlpha   = LumTopoChanged ? 0.40 : (LightsChanged ? 0.28 : (GeomMoved ? 0.22 : (IsDynamic ? max(0.16, 1.0 / ReflAge) : max(0.045, 1.0 / ReflAge))));
                    float AoAlpha   = max(0.10, 1.5 / ReflAge);
                    float ViewBoost = saturate(ViewDelta * (HasVirtRefl ? 14.0 : (42.0 / max(0.08, EffRough))));
                    float ReflBase  = LumTopoChanged ? 0.55 : (LightsChanged ? 0.42 : (GeomMoved ? 0.32 : (SubpixelMove > 0.25 ? 0.30 : max(0.06, 1.0 / ReflAge))));
                    float ReflAlpha = clamp(max(ReflBase, ViewBoost), 0.06, 0.90);

                    ResolvedGi   = lerp(ClampedHGi,   IndirectIrr,     GiAlpha);
                    ResolvedAo   = lerp(HAo,          CombinedAo,      AoAlpha);
                    ResolvedRefl = lerp(ClampedHRefl, RawReflRadiance, ReflAlpha);
                }
            }
        }
    }

    outNextHistGi[Px]   = float4(ResolvedGi, ResolvedAo);
    outNextHistRefl[Px] = float4(ResolvedRefl, ReflAge);

    // Hi-Z GTAO Occlusion Debug View (DebugChannel 28 or 9)
    if (DebugChannel == 28u || DebugChannel == 9u)
    {
        float AoDisp = SurfelLinearToSrgb(float3(saturate(ResolvedAo))).x;
        outDisplayRgba8[Px] = float4(AoDisp, AoDisp, AoDisp, 1.0);
        return;
    }

    // 5. Final Energy-Conserving OpenPBR + Multi-Bounce Hi-Z GTAO + Clearcoat + Thin-Glass Shading
    float4 FiltDiff         = tFilteredDiff.Load(int3(Px, 0));
    float4 FiltSpec         = tFilteredSpec.Load(int3(Px, 0));
    float3 DirectIrradiance = FiltDiff.xyz;
    float3 DirectSpecular   = FiltSpec.xyz * uFrame.QualityKnobs.z;
    float  ScalarShadowVis  = FiltSpec.w;

    // DebugChannel 8 (Solar/Direct Shadow)
    if (DebugChannel == 8u)
    {
        float Sv = saturate(ScalarShadowVis);
        outDisplayRgba8[Px] = float4(Sv, Sv, Sv, 1.0);
        return;
    }

    float  DielecF0 = pow((Mat.Ior - 1.0) / (Mat.Ior + 1.0), 2.0) * Mat.SpecWeight;
    float3 F0       = lerp(float3(DielecF0), Mat.Albedo, Mat.Metalness);
    float3 FresnelV = SurfelF_Schlick(NDotV, F0);
    float3 CoatF    = SurfelF_Schlick(NDotV, float3(0.04)) * Mat.CoatWeight;
    float3 Kd       = (float3(1.0) - FresnelV) * (float3(1.0) - CoatF) * (1.0 - Mat.Metalness);
    float3 DiffRefl = Mat.Albedo * Kd;

    // Multi-bounce colored Hi-Z GTAO for indirect diffuse + Lagarde specular occlusion for indirect specular
    float3 MultiBounceAo = EnableHiZGtao ? SurfelGtaoMultiBounce(ResolvedAo, Mat.Albedo) : float3(1.0);
    float  SpecOcc       = EnableHiZGtao ? SurfelSpecularOcclusion(NDotV, ResolvedAo, EffRough) : ResolvedAo;

    float  DirectSpecDedup = DidTraceReflRay ? clamp(EffRough * 3.2, 0.14, 1.0) : 1.0;
    float3 FullPbr;
    if (IsThinGlass)
    {
        float  GlassF = clamp(0.04 + 0.88 * pow(1.0 - NDotV, 5.0), 0.04, 0.92);
        float3 Tint   = lerp(float3(0.74, 0.80, 0.84), Mat.Albedo, 0.30);
        FullPbr       = GlassTransmitted * Tint * (1.0 - GlassF) + min(ResolvedRefl, float3(10.0)) * GlassF + DirectSpecular * 0.16;
    }
    else
    {
        float3 DirectTerm   = (DiffRefl * kSurfelInvPi) * DirectIrradiance + DirectSpecular * DirectSpecDedup;
        float3 IndirectDiff = (DiffRefl * kSurfelInvPi) * ResolvedGi * MultiBounceAo;
        float3 IndirectSpec = ResolvedRefl * lerp(FresnelV * (1.0 - Mat.Roughness * 0.68), float3(1.0), CoatF) * uFrame.QualityKnobs.z * SpecOcc;
        FullPbr             = Mat.Emission + DirectTerm + IndirectDiff + IndirectSpec;
    }

    float3 DirectOnlyPbr = IsThinGlass
        ? (GlassTransmitted * 0.68 + DirectSpecular * 0.16)
        : (Mat.Emission + (DiffRefl * kSurfelInvPi) * DirectIrradiance + DirectSpecular * DirectSpecDedup);

    // Modular DebugChannel 10 (Direct Lighting) & 11 (Specular & Reflections)
    uint Mode = RenderMode;
    if (DebugChannel == 10u) Mode = 3u;
    if (DebugChannel == 11u) Mode = 5u;
    if (Mode == 7u)
    {
        Mode = (Uv.x < uFrame.QualityKnobs.w) ? 0u : 3u;
    }

    float3 OutColor = FullPbr;
    if (Mode == 1u)
    {
        // Mode 1: Pure 3D Surfel Multi-Bounce GI Irradiance on neutral 0.78 studio clay (+ Hi-Z GTAO crevice shading)
        OutColor = IsThinGlass
            ? (GlassTransmitted * 0.62 + (float3(0.24) * kSurfelInvPi) * ResolvedGi)
            : ((float3(0.78) * kSurfelInvPi) * ResolvedGi * (EnableHiZGtao ? SurfelGtaoMultiBounce(ResolvedAo, float3(0.78)) : float3(1.0)));
    }
    else if (Mode == 2u)
    {
        // Mode 2: Emissive & Area Shadows Only on neutral white clay
        float3 ClayDirect = (float3(0.80) * kSurfelInvPi) * DirectIrradiance;
        OutColor = lerp(float3(ScalarShadowVis * 0.65), ClayDirect, 0.72);
    }
    else if (Mode == 3u)
    {
        // Mode 3: Direct + Emissive Only (3D Surfel GI OFF)
        OutColor = DirectOnlyPbr;
    }
    else if (Mode == 4u)
    {
        // Mode 4: 3D Oriented Surfel Cloud Discs & Live Radiosity
        OutColor = IsThinGlass
            ? (GlassTransmitted * 0.55 + ResolvedRefl * 0.18)
            : (SurfelGather.DiscVisColor * ResolvedAo);
    }
    else if (Mode == 5u)
    {
        // Mode 5: Hybrid CWBVH8 Glossy & Clearcoat Reflections
        OutColor = ResolvedRefl;
    }
    else if (Mode == 6u)
    {
        // Mode 6: Zero-Miss 3D Surfel Coverage Audit Heatmap
        if (IsThinGlass)
        {
            OutColor = float3(0.16, 0.48, 0.68);
        }
        else
        {
            float3 Heat = SurfelHeatmapTurbo(saturate(SurfelGather.Coverage / 3.5));
            OutColor = (SurfelGather.ActiveCount == 0u) ? float3(4.0, 0.0, 4.0) : (Heat * (0.45 + 0.55 * ScalarShadowVis));
        }
    }
    else if (Mode == 8u)
    {
        // Mode 8: Smooth Adaptive Surfel LOD Levels (clean shading, zero checkerboard pattern)
        if (IsThinGlass)
        {
            OutColor = GlassTransmitted * 0.45;
        }
        else
        {
            float Shade = 0.55 + 0.45 * max(0.0, dot(ShadeN, normalize(float3(0.35, 0.40, 0.85))));
            OutColor = SurfelGather.DiscVisColor * Shade;
        }
    }

    outDisplayRgba8[Px] = ApplySurfelSelectionOutline(
        Px, Dims, PresentHdrToDisplay(OutColor, Uv, RenderMode, Dims), DebugChannel, RenderMode, NormDep.w, InstIdx);
}
