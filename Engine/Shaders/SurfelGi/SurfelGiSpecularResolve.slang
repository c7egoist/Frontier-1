/*============================================================================================================================================
                                                    SURFELGISPECULARRESOLVE.SLANG
============================================================================================================================================*/
// Passes 5 + 6: 3D World Surfel SH1 Gather + CWBVH8 Contact Ray AO + CWBVH8 Glossy/Clearcoat Reflections + Thin-Glass Cabin Refraction
// + Clip-W Temporal Stabilization + All 9 HTML Diagnostic Modes (0..8) + AgX Studio Neutral Tonemap + Split-Screen Wipe -> RGBA8!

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

float4 PresentHdrToDisplay(float3 Hdr, float2 Uv, uint RenderMode, uint2 Dims)
{
    float3 Exposed = max(float3(0.0), Hdr) * uFrame.SkyTopAndExposure.w;
    float3 Tonemapped = SurfelAgxStudioNeutralTonemap(Exposed);

    // Optional PostProcess contrast & saturation controls from Frontier Editor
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

    int2   Px         = int2(Tid.xy);
    float2 Uv         = (float2(Tid.xy) + float2(0.5, 0.5)) / float2(Dims);
    uint   RenderMode = uFrame.ViewportAndFrame.w;
    float3 CamPos     = uFrame.CamOriginTanX.xyz;
    float3 PrimaryDir = SurfelPrimaryCameraRay(uFrame, Tid.xy);
    float4 NormDep    = tGBufNormDep.Load(int3(Px, 0));

    if (NormDep.w <= 0.0 || NormDep.w >= 1.0e5)
    {
        float3 Sky = EvaluateSurfelSkyEnvironment(uFrame, PrimaryDir);
        outNextHistGi[Px]   = float4(0.0);
        outNextHistRefl[Px] = float4(0.0);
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
        outNextHistGi[Px]   = float4(0.0);
        outNextHistRefl[Px] = float4(0.0);
        outDisplayRgba8[Px] = PresentHdrToDisplay(SkyCol, Uv, RenderMode, Dims);
        return;
    }

    float3 ShadeN  = normalize(NormDep.xyz);
    float3 GeomN   = normalize(GeomData.xyz);
    float3 ToCam   = CamPos - WorldPos;
    float  CamDist = length(ToCam);
    float3 ViewDir = ToCam / max(1.0e-5, CamDist);
    float  NDotV   = max(1.0e-4, dot(ShadeN, ViewDir));

    uint FrameIdx  = uFrame.ViewportAndFrame.z;
    uint FlagsMask = uint(uFrame.SkyGroundAndFlags.w + 0.5);
    bool EnableRefl       = ((FlagsMask & 2u) != 0u);
    bool EnableContactRay = ((FlagsMask & 4u) != 0u);
    bool HasPrevHist      = ((FlagsMask & 8u) != 0u);
    bool IsThinGlass      = ((Mat.Flags & kSurfelMatFlagThinGlass) != 0u);
    bool NeedDiscVis      = (RenderMode == 4u) || (RenderMode == 8u);

    uint   StbnPhase = FrameIdx & 15u;
    float2 BnContact = SurfelSampleBlueNoise2D(sBlueNoise, Tid.xy, StbnPhase);
    float2 BnStatic  = SurfelSampleBlueNoise2D(sBlueNoise, Tid.xy, 0u);

    // 1. Primary 3D World Surfel SH1 Cloud Gather
    SurfelGatherResult SurfelGather = EvaluateWorldSurfelGi(
        uFrame, sSurfelGeometry, sSurfelGrid, sSurfelIrrRead,
        WorldPos, ShadeN, GeomN, InstIdx, NeedDiscVis);
    float3 IndirectIrr = SurfelGather.Irradiance * uFrame.QualityKnobs.x;

    // 2. Short-Range Sub-Surfel Crevice & Contact CWBVH8 -> Surfel Ray
    float ContactRange = uFrame.GiTraceKnobs.w;
    float ContactAo    = 1.0;
    if (EnableContactRay && ContactRange > 0.02 && !IsThinGlass)
    {
        float3 CDir = SurfelSampleCosineHemisphere(BnContact, ShadeN);
        if (dot(CDir, GeomN) > 0.03)
        {
            float3 COrig = WorldPos + GeomN * clamp(0.002 + CamDist * 0.0004, 0.002, 0.012);
            SurfelRayHit CHit = TraceSurfelClosestHit(
                CwbvhNodes, CwbvhTris, CwbvhShading,
                TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
                Materials, uFrame.GridAndVisMeta.z,
                COrig, CDir, 0.004, ContactRange, true);
            if (CHit.Hit)
            {
                float  Prox    = pow(1.0 - saturate(CHit.Distance / ContactRange), 1.5);
                float3 NearRad = min(EvaluateSecondaryLitRadiance(CHit, CDir), float3(4.0));
                IndirectIrr = lerp(IndirectIrr, NearRad * kSurfelPi, Prox * 0.28);
                ContactAo   = 1.0 - Prox * 0.38;
            }
        }
    }

    // 3. Hybrid CWBVH8 Glossy & Clearcoat 3D Reflections + Thin-Glass Cabin Transmission
    float3 RawReflRadiance  = float3(0.0);
    float3 GlassTransmitted = float3(0.0);
    float  EffRough         = (Mat.CoatWeight > 0.25) ? min(Mat.Roughness, Mat.CoatRoughness) : Mat.Roughness;
    float3 MirrorDir        = reflect(-ViewDir, ShadeN);
    bool   DidTraceReflRay  = EnableRefl && (IsThinGlass || Mat.CoatWeight > 0.10 || Mat.Metalness > 0.20 || Mat.Roughness < 0.36);

    if (DidTraceReflRay)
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

        float3 ROrig = WorldPos + GeomN * clamp(0.003 + CamDist * 0.0005, 0.003, 0.016);
        float  MaxReflDist = clamp(uFrame.GiTraceKnobs.y * 2.5, 16.0, 140.0);
        SurfelRayHit RHit = TraceSurfelClosestHit(
            CwbvhNodes, CwbvhTris, CwbvhShading,
            TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
            Materials, uFrame.GridAndVisMeta.z,
            ROrig, ReflDir, 0.006, MaxReflDist, false);
        RawReflRadiance = RHit.Hit ? EvaluateSecondaryLitRadiance(RHit, ReflDir) : EvaluateSurfelSkyEnvironment(uFrame, ReflDir);
        RawReflRadiance = min(RawReflRadiance, float3(16.0));
    }
    else
    {
        SurfelGatherResult RoughSpec = EvaluateWorldSurfelGi(
            uFrame, sSurfelGeometry, sSurfelGrid, sSurfelIrrRead,
            WorldPos, normalize(lerp(MirrorDir, ShadeN, 0.55)), GeomN, InstIdx, false);
        RawReflRadiance = RoughSpec.Irradiance * kSurfelInvPi;
    }

    if (IsThinGlass)
    {
        float3 TOrig = WorldPos - GeomN * 0.012;
        SurfelRayHit THit = TraceSurfelClosestHit(
            CwbvhNodes, CwbvhTris, CwbvhShading,
            TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
            Materials, uFrame.GridAndVisMeta.z,
            TOrig, -ViewDir, 0.015, 90.0, true);
        GlassTransmitted = THit.Hit ? EvaluateSecondaryLitRadiance(THit, -ViewDir) : EvaluateSurfelSkyEnvironment(uFrame, -ViewDir);
    }

    // 4. Exact Clip-W Motion-Vector Temporal Reprojection
    float3 ResolvedGi   = IndirectIrr;
    float3 ResolvedRefl = RawReflRadiance;
    float  ResolvedAo   = ContactAo;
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
                    float ReflAlpha = (SubpixelMove > 0.25) ? 0.30 : max(0.06, 1.0 / ReflAge);
                    ResolvedGi      = lerp(HGi,   IndirectIrr,     GiAlpha);
                    ResolvedAo      = lerp(HAo,   ContactAo,       GiAlpha);
                    ResolvedRefl    = lerp(HRefl, RawReflRadiance, ReflAlpha);
                }
            }
        }
    }

    outNextHistGi[Px]   = float4(ResolvedGi, ResolvedAo);
    outNextHistRefl[Px] = float4(ResolvedRefl, ReflAge);

    // 5. Final Energy-Conserving OpenPBR + Clearcoat + Thin-Glass Shading & All 9 HTML Diagnostic Modes (0..8)
    float4 FiltDiff         = tFilteredDiff.Load(int3(Px, 0));
    float4 FiltSpec         = tFilteredSpec.Load(int3(Px, 0));
    float3 DirectIrradiance = FiltDiff.xyz;
    float3 DirectSpecular   = FiltSpec.xyz * uFrame.QualityKnobs.z;
    float  ScalarShadowVis  = FiltSpec.w;

    float  DielecF0 = pow((Mat.Ior - 1.0) / (Mat.Ior + 1.0), 2.0) * Mat.SpecWeight;
    float3 F0       = lerp(float3(DielecF0), Mat.Albedo, Mat.Metalness);
    float3 FresnelV = SurfelF_Schlick(NDotV, F0);
    float3 CoatF    = SurfelF_Schlick(NDotV, float3(0.04)) * Mat.CoatWeight;
    float3 Kd       = (float3(1.0) - FresnelV) * (float3(1.0) - CoatF) * (1.0 - Mat.Metalness);
    float3 DiffRefl = Mat.Albedo * Kd;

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
        float3 IndirectDiff = (DiffRefl * kSurfelInvPi) * ResolvedGi;
        float3 IndirectSpec = ResolvedRefl * lerp(FresnelV * (1.0 - Mat.Roughness * 0.68), float3(1.0), CoatF) * uFrame.QualityKnobs.z * ResolvedAo;
        FullPbr             = Mat.Emission + DirectTerm + IndirectDiff + IndirectSpec;
    }

    float3 DirectOnlyPbr = IsThinGlass
        ? (GlassTransmitted * 0.68 + DirectSpecular * 0.16)
        : (Mat.Emission + (DiffRefl * kSurfelInvPi) * DirectIrradiance + DirectSpecular * DirectSpecDedup);

    uint Mode = RenderMode;
    if (Mode == 7u)
    {
        Mode = (Uv.x < uFrame.QualityKnobs.w) ? 0u : 3u;
    }

    float3 OutColor = FullPbr;
    if (Mode == 1u)
    {
        // Mode 1: Pure 3D Surfel Multi-Bounce GI Irradiance on neutral 0.78 studio clay
        OutColor = IsThinGlass
            ? (GlassTransmitted * 0.62 + (float3(0.24) * kSurfelInvPi) * ResolvedGi)
            : ((float3(0.78) * kSurfelInvPi) * ResolvedGi);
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
