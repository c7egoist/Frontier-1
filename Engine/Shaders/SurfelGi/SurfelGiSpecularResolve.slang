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

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeEntry(uint3 Tid : SV_DispatchThreadID)
{
    uint2 Dims = uFrame.ViewportAndFrame.xy;
    if (Tid.x >= Dims.x || Tid.y >= Dims.y)
    {
        return;
    }

    int2   Px           = int2(Tid.xy);
    float2 Uv           = (float2(Tid.xy) + float2(0.5, 0.5)) / float2(Dims);
    uint   DebugChannel = uFrame.DebugAndGtaoMeta.x;
    // Map Debug Dropdown Surfel GI views (30..37) directly onto HTML Modes (1..8)
    uint   RenderMode   = (DebugChannel >= 30u && DebugChannel <= 37u)
        ? (DebugChannel - 29u)
        : uFrame.ViewportAndFrame.w;

    float3 CamPos     = uFrame.CamOriginTanX.xyz;
    float3 PrimaryDir = SurfelPrimaryCameraRay(uFrame, Tid.xy);
    float4 NormDep    = tGBufNormDep.Load(int3(Px, 0));

    if (NormDep.w <= 0.0 || NormDep.w >= 1.0e5)
    {
        outNextHistGi[Px]   = float4(0.0, 0.0, 0.0, 1.0);
        outNextHistRefl[Px] = float4(0.0);
        if (DebugChannel == 28u || DebugChannel == 9u)
        {
            outDisplayRgba8[Px] = float4(1.0, 1.0, 1.0, 1.0);
            return;
        }
        if (DebugChannel == 29u || DebugChannel == 3u || DebugChannel == 7u)
        {
            float3 BgN = normalize(PrimaryDir) * 0.5 + 0.5;
            outDisplayRgba8[Px] = float4(BgN, 1.0);
            return;
        }
        if (DebugChannel == 1u)
        {
            outDisplayRgba8[Px] = float4(0.0, 0.0, 0.0, 1.0);
            return;
        }
        float3 Sky = EvaluateSurfelSkyEnvironment(uFrame, PrimaryDir);
        outDisplayRgba8[Px] = PresentHdrToDisplay(Sky, Uv, RenderMode, Dims);
        return;
    }

    float4 PosMat   = tGBufPosMat.Load(int3(Px, 0));
    float4 GeomData = tGBufGeomNorm.Load(int3(Px, 0));
    float3 WorldPos = PosMat.xyz;
    uint   MetaWord = asuint(PosMat.w);
    uint   MatSlot  = MetaWord & 0xFFFFu;
    uint   InstIdx  = MetaWord >> 16u;
    SurfelPbrMaterial Mat = UnpackSurfelMaterial(Materials, MatSlot, uFrame.GridAndVisMeta.z);

    if ((Mat.Flags & kSurfelMatFlagSkyDome) != 0u)
    {
        float3 SkyCol = max(Mat.Emission, EvaluateSurfelSkyEnvironment(uFrame, PrimaryDir));
        outNextHistGi[Px]   = float4(0.0, 0.0, 0.0, 1.0);
        outNextHistRefl[Px] = float4(0.0);
        if (DebugChannel == 28u || DebugChannel == 9u)
        {
            outDisplayRgba8[Px] = float4(1.0, 1.0, 1.0, 1.0);
            return;
        }
        outDisplayRgba8[Px] = PresentHdrToDisplay(SkyCol, Uv, RenderMode, Dims);
        return;
    }

    float3 ShadeN  = normalize(NormDep.xyz);
    float3 GeomN   = normalize(GeomData.xyz);
    float3 ToCam   = CamPos - WorldPos;
    float  CamDist = length(ToCam);
    float3 ViewDir = ToCam / max(1.0e-5, CamDist);
    float  NDotV   = max(1.0e-4, dot(ShadeN, ViewDir));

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
        return;
    }

    uint FrameIdx  = uFrame.ViewportAndFrame.z;
    uint FlagsMask = uint(uFrame.SkyGroundAndFlags.w + 0.5);
    bool EnableRefl       = ((FlagsMask & 2u) != 0u);
    bool EnableContactRay = ((FlagsMask & 4u) != 0u);
    bool HasPrevHist      = ((FlagsMask & 8u) != 0u);
    bool EnableHiZGtao    = (uFrame.DebugAndGtaoMeta.y != 0u);
    uint QualityTier      = uFrame.DebugAndGtaoMeta.w;
    bool IsThinGlass      = ((Mat.Flags & kSurfelMatFlagThinGlass) != 0u);
    bool NeedDiscVis      = (RenderMode == 4u) || (RenderMode == 8u);
    bool PureGtaoDebug    = (DebugChannel == 28u || DebugChannel == 29u || DebugChannel == 9u);

    // 0. Hi-Z GTAO 5-tap edge-aware spatial filter (gives clean crevice visibility + world bent normal!)
    float4 GtaoData    = (EnableHiZGtao && !IsThinGlass) ? FilterHiZGtao5Tap(Px, Dims, NormDep.w, ShadeN) : float4(ShadeN, 1.0);
    float3 BentWorldN  = GtaoData.xyz;
    float  HiZGtaoVis  = GtaoData.w;

    // Fast path for Hi-Z GTAO Bent Normal debug view (29)
    if (DebugChannel == 29u)
    {
        outDisplayRgba8[Px] = float4(saturate(BentWorldN * 0.5 + 0.5), 1.0);
        return;
    }

    uint   StbnPhase = FrameIdx & 15u;
    float2 BnContact = SurfelSampleBlueNoise2D(sBlueNoise, Tid.xy, StbnPhase);
    float2 BnStatic  = SurfelSampleBlueNoise2D(sBlueNoise, Tid.xy, 0u);

    // 1. Primary 3D World Surfel SH1 Cloud Gather (tilted subtly toward Hi-Z GTAO Bent Normal in crevices!)
    float3 GiSampleN = (EnableHiZGtao && !IsThinGlass)
        ? normalize(lerp(ShadeN, BentWorldN, saturate((1.0 - HiZGtaoVis) * 0.45)))
        : ShadeN;
    SurfelGatherResult SurfelGather = (SurfelGatherResult)0;
    float3 IndirectIrr = float3(0.0);
    if (!PureGtaoDebug)
    {
        SurfelGather = EvaluateWorldSurfelGi(
            uFrame, sSurfelGeometry, sSurfelGrid, sSurfelIrrRead,
            WorldPos, GiSampleN, GeomN, InstIdx, NeedDiscVis);
        IndirectIrr = SurfelGather.Irradiance * uFrame.QualityKnobs.x;
    }

    // 2 + 3. Unified Secondary CWBVH8 Ray Loop (0=ContactCrevice, 1=GlossyReflection, 2=ThinGlassTransmission)
    //        Sharing ONE TraceSurfelClosestHit + EvaluateSecondaryLitRadiance site keeps SPIR-V & VGPRs lean!
    float  ContactRange     = uFrame.GiTraceKnobs.w;
    float  CombinedAo       = HiZGtaoVis;
    float3 RawReflRadiance  = float3(0.0);
    float3 GlassTransmitted = float3(0.0);
    float  EffRough         = (Mat.CoatWeight > 0.25) ? min(Mat.Roughness, Mat.CoatRoughness) : Mat.Roughness;
    float3 MirrorDir        = reflect(-ViewDir, ShadeN);

    bool RunContactRay   = EnableContactRay && ContactRange > 0.02 && !IsThinGlass && !PureGtaoDebug &&
                           (!EnableHiZGtao || QualityTier >= 4u);
    bool NeedReflWork    = !PureGtaoDebug && (RenderMode == 0u || RenderMode == 5u || RenderMode == 7u || RenderMode == 4u || DebugChannel == 11u);
    bool DidTraceReflRay = NeedReflWork && EnableRefl &&
                           (IsThinGlass || Mat.CoatWeight > 0.12 || Mat.Metalness > 0.25 || Mat.Roughness < 0.29);
    bool RunGlassRay     = IsThinGlass && !PureGtaoDebug;

    [loop]
    for (uint RayPass = 0u; RayPass < 3u; ++RayPass)
    {
        bool   DoTrace  = false;
        float3 RayOrig  = float3(0.0);
        float3 RayDir   = float3(0.0);
        float  RayTMin  = 0.004;
        float  RayTMax  = 1.0;
        bool   SkipGlass = false;

        if (RayPass == 0u && RunContactRay)
        {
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
                float2 BnRefl     = (EffRough > 0.22) ? SurfelSampleBlueNoise2D(sBlueNoise, Tid.xy, StbnPhase + 17u) : BnStatic;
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
        }
        else
        {
            GlassTransmitted = HitRad;
        }
    }

    if (!DidTraceReflRay && !PureGtaoDebug)
    {
        // Zero-cost directional rough specular directly from primary SurfelGather SH1 bands!
        float3 RoughSpecDir = normalize(lerp(MirrorDir, ShadeN, 0.55));
        RawReflRadiance = ReconstructSurfelDirectionalIrradiance(
            SurfelGather.ShL0, SurfelGather.ShL1x, SurfelGather.ShL1y, SurfelGather.ShL1z, RoughSpecDir) * kSurfelInvPi;
    }

    // 4. Exact Clip-W Motion-Vector Temporal Reprojection (stabilizes GI, Hi-Z GTAO, & Glossy Reflections!)
    float3 ResolvedGi   = IndirectIrr;
    float3 ResolvedRefl = RawReflRadiance;
    float  ResolvedAo   = CombinedAo;
    float  ReflAge      = 1.0;

    if (HasPrevHist && !IsThinGlass)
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

                if (AccW > 0.15)
                {
                    float3 HGi    = AccGi.xyz / AccW;
                    float  HAo    = AccGi.w / AccW;
                    float3 HRefl  = AccRefl.xyz / AccW;
                    float  PrevRA = max(1.0, AccRefl.w / AccW);

                    float SubpixelMove = length(PrevF - float2(Px));
                    float MaxRA        = (SubpixelMove > 0.35 || uFrame.ClipmapMeta.w < -0.5) ? 8.0 : 28.0;
                    ReflAge            = min(MaxRA, PrevRA + 1.0);

                    float GiAlpha   = max(0.045, 1.0 / ReflAge);
                    float AoAlpha   = max(0.10,  1.5 / ReflAge); // Crisp responsive Hi-Z GTAO temporal stabilization
                    float ReflAlpha = (SubpixelMove > 0.25) ? 0.30 : max(0.06, 1.0 / ReflAge);
                    ResolvedGi      = lerp(HGi,   IndirectIrr,     GiAlpha);
                    ResolvedAo      = lerp(HAo,   CombinedAo,      AoAlpha);
                    ResolvedRefl    = lerp(HRefl, RawReflRadiance, ReflAlpha);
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
        // Mode 8: Adaptive Surfel LOD Levels over Toroidal Clipmap Checker
        if (IsThinGlass)
        {
            OutColor = GlassTransmitted * 0.45;
        }
        else
        {
            SurfelClipmapCellRef CRef = LocateSurfelClipmapCell(uFrame, WorldPos + GeomN * 0.010);
            float Checker = 1.0;
            if (CRef.Level >= 0)
            {
                int Parity = (CRef.Cell.x + CRef.Cell.y + CRef.Cell.z) & 1;
                Checker = (Parity == 1) ? 0.82 : 1.0;
            }
            float Shade = 0.55 + 0.45 * max(0.0, dot(ShadeN, normalize(float3(0.35, 0.40, 0.85))));
            OutColor = SurfelGather.DiscVisColor * Checker * Shade;
        }
    }

    outDisplayRgba8[Px] = PresentHdrToDisplay(OutColor, Uv, RenderMode, Dims);
}
