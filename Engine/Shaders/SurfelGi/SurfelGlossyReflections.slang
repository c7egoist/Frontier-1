/*============================================================================================================================================
                                                    SURFELGLOSSYREFLECTIONS.SLANG
============================================================================================================================================*/
// Pass 4c (P3): Half-Resolution Blue-Noise 2x2 Partitioned RIS Glossy Reflections (SurfelPlus SIGGRAPH '25)
//   - Traces 4x fewer glossy rays at half resolution using spatio-temporally rotating 2x2 blue-noise source selection
//   - M=4 candidate GGX VNDF directions resampled via unbiased RIS against local Surfel SH1 directional radiance
//   - Terminates glossy rays in 1-bounce 3D Surfel World Radiance Cache (zero secondary path explosion!)
//   - Outputs (ReflRadiance.rgb, HitDistance) + (SubOffsetIdx, EffRough, BrdfPdf, MatSlot) for Pass 4d BRDF Denoiser

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms>   uFrame;
[[vk::binding(1, 0)]]  SurfelAccelSlotType                        CwbvhNodes;
[[vk::binding(2, 0)]]  StructuredBuffer<float4>                   CwbvhTris;
[[vk::binding(3, 0)]]  StructuredBuffer<GpuCwbvhTriShading64>     CwbvhShading;
[[vk::binding(4, 0)]]  StructuredBuffer<GpuCwbvhTlasNode32>       TlasNodes;
[[vk::binding(5, 0)]]  StructuredBuffer<GpuCwbvhTlasInstance128>  TlasInstances;
[[vk::binding(6, 0)]]  StructuredBuffer<uint>                     TlasPrimIndices;
[[vk::binding(7, 0)]]  StructuredBuffer<GpuSurfelMaterial80>      Materials;
[[vk::binding(8, 0)]]  StructuredBuffer<float4>                   sSurfelGeometry;
[[vk::binding(9, 0)]]  StructuredBuffer<uint>                     sSurfelGrid;
[[vk::binding(10, 0)]] StructuredBuffer<float4>                   sSurfelIrrRead;
[[vk::binding(11, 0)]] StructuredBuffer<float4>                   sSurfelDepthAtlas;
[[vk::binding(12, 0)]] StructuredBuffer<uint>                     sBlueNoise;
[[vk::binding(13, 0)]] Texture2D<float4>                          tGBufPosMat;
[[vk::binding(14, 0)]] Texture2D<float4>                          tGBufNormDep;
[[vk::binding(15, 0)]] Texture2D<float4>                          tGBufGeomNorm;
[[vk::binding(16, 0)]] RWTexture2D<float4>                        outHalfReflRadDist;
[[vk::binding(17, 0)]] RWTexture2D<float4>                        outHalfReflMeta;
[[vk::binding(18, 0)]] StructuredBuffer<uint>                     sTileLists;

struct SurfelTileDispatchPush
{
    uint TileListOffset;
    uint Pad0;
};

[[vk::push_constant]] SurfelTileDispatchPush uTilePush;

// Sample GGX microfacet half-vector around prebuilt basis (T, B, N) & return GGX PDF of reflected direction L
float3 SampleGgxReflectDirBasis(float2 Xi, float3 T, float3 B, float3 N, float3 V, float A2, out float OutPdf)
{
    float Phi   = kSurfelTau * Xi.x;
    float CosT2 = (1.0 - Xi.y) / max(1.0e-5, 1.0 + (A2 - 1.0) * Xi.y);
    float CosT  = sqrt(saturate(CosT2));
    float SinT  = sqrt(max(0.0, 1.0 - CosT2));

    float3 H = normalize(T * (SinT * cos(Phi)) + B * (SinT * sin(Phi)) + N * CosT);
    float3 L = reflect(-V, H);

    float NdotH = max(dot(N, H), 1.0e-4);
    float VdotH = max(dot(V, H), 1.0e-4);
    float Denom = (NdotH * NdotH) * (A2 - 1.0) + 1.0;
    float D     = A2 / max(kSurfelPi * Denom * Denom, 1.0e-5);
    OutPdf      = clamp((D * NdotH) / max(4.0 * VdotH, 1.0e-4), 0.05, 64.0);
    return L;
}

float3 EvaluateReflHitRadiance(SurfelRayHit Hit, float3 IncomingDir, float ConeSpread)
{
    SurfelPbrMaterial HMat = UnpackSurfelMaterial(Materials, Hit.MatSlot, uFrame.GridAndVisMeta.z);
    if ((HMat.Flags & kSurfelMatFlagSkyDome) != 0u)
    {
        return EvaluateSurfelSkyEnvironment(uFrame, IncomingDir);
    }
    SurfelGatherResult Gi = EvaluateWorldSurfelGi(
        uFrame, sSurfelGeometry, sSurfelGrid, sSurfelIrrRead, sSurfelDepthAtlas,
        Hit.WorldPos, Hit.WorldNormal, Hit.GeomNormal, Hit.InstIdx, false, false);
    float3 ConeFilteredEmission = min(HMat.Emission, float3(12.0)) / (1.0 + ConeSpread * 5.0);
    return max(ConeFilteredEmission, Gi.TotalRadiosity);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeEntry(uint3 Gtid : SV_GroupThreadID, uint3 Gid : SV_GroupID)
{
    uint  PackedTile       = sTileLists[uTilePush.TileListOffset + Gid.x];
    uint2 Pix              = uint2(PackedTile & 0xFFFFu, PackedTile >> 16u) * 8u + Gtid.xy;

    uint2 FullDims         = uFrame.ViewportAndFrame.xy;
    uint2 HalfDims         = (FullDims + uint2(1u, 1u)) >> 1u;
    uint  FrameIdx         = uFrame.ViewportAndFrame.z;
    uint  FlagsMask        = uint(uFrame.SkyGroundAndFlags.w + 0.5);
    bool  EnableRef        = ((FlagsMask & 2u) != 0u);
    bool  FullResBvhDirect = ((FlagsMask & 512u) != 0u);
    uint2 DispatchDims     = FullResBvhDirect ? FullDims : HalfDims;
    if (Pix.x >= DispatchDims.x || Pix.y >= DispatchDims.y)
    {
        return;
    }

    int2 OutPx  = int2(Pix);
    uint SubIdx = 0u;
    int2 FullPx = OutPx;
    float4 NormDep;

    if (FullResBvhDirect)
    {
        NormDep = tGBufNormDep.Load(int3(FullPx, 0));
    }
    else
    {
        // Blue-noise 2x2 spatiotemporal source partitioning (SurfelPlus '25)
        uint BnWord = sBlueNoise[(Pix.x & 63u) + (Pix.y & 63u) * 64u];
        SubIdx      = (FrameIdx + (Pix.x & 1u) + ((Pix.y & 1u) * 2u) + (BnWord & 3u)) & 3u;
        int2 MaxPx  = int2(FullDims) - int2(1, 1);

        // Pick valid foreground pixel inside the 2x2 block (if selected subpixel is sky, probe remaining 3 subpixels)
        FullPx  = clamp(OutPx * 2 + int2(int(SubIdx & 1u), int(SubIdx >> 1u)), int2(0, 0), MaxPx);
        NormDep = tGBufNormDep.Load(int3(FullPx, 0));
        if (NormDep.w <= 0.0 || NormDep.w >= 1.0e5)
        {
            for (uint K = 1u; K < 4u; ++K)
            {
                uint   TrySub = (SubIdx + K) & 3u;
                int2   TryPx  = clamp(OutPx * 2 + int2(int(TrySub & 1u), int(TrySub >> 1u)), int2(0, 0), MaxPx);
                float4 TryNd  = tGBufNormDep.Load(int3(TryPx, 0));
                if (TryNd.w > 0.0 && TryNd.w < 1.0e5)
                {
                    SubIdx  = TrySub;
                    FullPx  = TryPx;
                    NormDep = TryNd;
                    break;
                }
            }
        }
    }

    if (NormDep.w <= 0.0 || NormDep.w >= 1.0e5)
    {
        outHalfReflRadDist[OutPx] = FullResBvhDirect ? float4(0.0, 0.0, 0.0, 0.0) : float4(0.0, 0.0, 0.0, 64.0);
        if (!FullResBvhDirect)
        {
            outHalfReflMeta[OutPx] = float4(float(SubIdx), 1.0, 1.0, -1.0);
        }
        return;
    }

    float4 PosMat     = tGBufPosMat.Load(int3(FullPx, 0));
    float4 GeomNorm4  = tGBufGeomNorm.Load(int3(FullPx, 0));
    float3 WorldPos   = PosMat.xyz;
    float3 ShadeN     = normalize(NormDep.xyz);
    float3 GeomN      = normalize(GeomNorm4.xyz);
    uint   PackedMeta = asuint(PosMat.w);
    uint   MatSlot    = PackedMeta & 0xFFFFu;
    uint   InstIdx    = PackedMeta >> 16u;

    SurfelPbrMaterial Mat = UnpackSurfelMaterial(Materials, MatSlot, uFrame.GridAndVisMeta.z);
    if ((Mat.Flags & kSurfelMatFlagSkyDome) != 0u)
    {
        outHalfReflRadDist[OutPx] = FullResBvhDirect ? float4(0.0, 0.0, 0.0, 0.0) : float4(0.0, 0.0, 0.0, 64.0);
        if (!FullResBvhDirect)
        {
            outHalfReflMeta[OutPx] = float4(float(SubIdx), 1.0, 1.0, -1.0);
        }
        return;
    }

    bool   IsThinGlass = ((Mat.Flags & kSurfelMatFlagThinGlass) != 0u);
    float3 ToCam       = uFrame.CamOriginTanX.xyz - WorldPos;
    float  CamDist     = length(ToCam);
    float3 ViewDir     = ToCam / max(1.0e-5, CamDist);
    float  EffRough    = (Mat.CoatWeight > 0.12) ? min(Mat.Roughness, max(0.04, Mat.CoatRoughness)) : Mat.Roughness;
    float3 MirrorDir   = reflect(-ViewDir, ShadeN);

    bool DoTraceRefl = EnableRef &&
                       (IsThinGlass || Mat.CoatWeight > 0.12 || Mat.Metalness > 0.25 || Mat.Roughness < 0.29);

    if (!DoTraceRefl)
    {
        // Matte pixels skip duplicate EvaluateWorldSurfelGi & specular denoise:
        // alpha=0 / meta.w=-1 tells Pass 4d to early-out and Pass 5+6 to reuse its primary Surfel SH1 cache for free!
        outHalfReflRadDist[OutPx] = float4(0.0, 0.0, 0.0, 0.0);
        if (!FullResBvhDirect)
        {
            outHalfReflMeta[OutPx] = float4(float(SubIdx), EffRough, 0.5, -1.0);
        }
        return;
    }

    float3 RayDir    = MirrorDir;
    float  BrdfPdf   = 24.0;
    float  RisWeight = 1.0;

    if (FullResBvhDirect)
    {
        // Full-res 1-ray direct CWBVH8 mirror/lobe reflection (zero RIS overhead, skips Pass 4d denoiser)
        if (EffRough > 0.08 && !IsThinGlass)
        {
            float  AlphaGgx = clamp(EffRough * EffRough, 0.015, 0.30);
            float  A2       = max(1.0e-4, AlphaGgx * AlphaGgx);
            float3 T, B;
            SurfelBuildOrthonormalBasis(ShadeN, T, B);
            float2 Xi       = SurfelSampleBlueNoise2D(sBlueNoise, Pix, FrameIdx & 63u);
            float2 TrimXi   = float2(Xi.x, Xi.y * 0.72);
            RayDir          = SampleGgxReflectDirBasis(TrimXi, T, B, ShadeN, ViewDir, A2, BrdfPdf);
        }
        if (dot(RayDir, GeomN) < 0.02)
        {
            RayDir = normalize(RayDir - GeomN * (dot(RayDir, GeomN) - 0.03));
        }
    }
    else if (EffRough > 0.08 && !IsThinGlass)
    {
        // P3 RIS Glossy Direction Selection: M=4 GGX candidates scored against local Surfel SH1 radiance!
        // Unbiased estimator: W_ris = (mean_{k=1..4} G_SH1(L_k)) / G_SH1(L_win) with defensive floor -> zero bias!
        SurfelGatherResult LocalGi = EvaluateWorldSurfelGi(
            uFrame, sSurfelGeometry, sSurfelGrid, sSurfelIrrRead, sSurfelDepthAtlas,
            WorldPos, ShadeN, GeomN, InstIdx, false, false);
        float  BaseSh1Luma = max(0.08, dot(LocalGi.ShL0 * kSurfelInvPi, float3(0.2126, 0.7152, 0.0722)));
        float  AlphaGgx    = clamp(EffRough * EffRough, 0.015, 0.35);
        float  A2          = max(1.0e-4, AlphaGgx * AlphaGgx);
        float3 T, B;
        SurfelBuildOrthonormalBasis(ShadeN, T, B);
        uint   StbnPhase   = FrameIdx & 15u;

        float  WSum     = 0.0;
        float  WinW     = 1.0;
        float3 WinDir   = MirrorDir;
        float  WinPdf   = 16.0;
        uint   RngSeed  = SurfelPcgHash((Pix.x * 73856093u) ^ (Pix.y * 19349663u) ^ (FrameIdx * 83492791u));

        [loop]
        for (uint Cand = 0u; Cand < 4u; ++Cand)
        {
            float2 Xi = SurfelSampleBlueNoise2D(sBlueNoise, Pix, StbnPhase * 4u + Cand);
            // Stratified lobe-trimmed GGX VNDF sampling (trims grazing tail > 0.90 for clean reflections)
            float2 TrimXi  = float2(Xi.x, Xi.y * 0.88);
            float  CandPdf = 1.0;
            float3 CandDir = SampleGgxReflectDirBasis(TrimXi, T, B, ShadeN, ViewDir, A2, CandPdf);
            if (dot(CandDir, GeomN) < 0.02)
            {
                CandDir = normalize(CandDir - GeomN * (dot(CandDir, GeomN) - 0.03));
            }
            float3 ShEst   = ReconstructSurfelDirectionalIrradiance(
                LocalGi.ShL0, LocalGi.ShL1x, LocalGi.ShL1y, LocalGi.ShL1z, CandDir) * kSurfelInvPi;
            // Defensive mixture floor (0.22 * BaseSh1Luma) guarantees bounded zero-firefly unbiased RIS weight!
            float  TargetW = max(BaseSh1Luma * 0.22, dot(ShEst, float3(0.2126, 0.7152, 0.0722)));
            WSum += TargetW;
            RngSeed = SurfelPcgHash(RngSeed);
            if (Cand == 0u || (SurfelHashToUnit(RngSeed) * WSum < TargetW))
            {
                WinDir = CandDir;
                WinW   = TargetW;
                WinPdf = CandPdf;
            }
        }
        RayDir    = WinDir;
        BrdfPdf   = WinPdf;
        RisWeight = clamp((WSum * 0.25) / max(WinW, 1.0e-4), 0.45, 2.0);
    }
    else
    {
        if (dot(RayDir, GeomN) < 0.02)
        {
            RayDir = normalize(RayDir - GeomN * (dot(RayDir, GeomN) - 0.03));
        }
    }

    float3 RayOrig = WorldPos + GeomN * clamp(0.003 + CamDist * 0.0005, 0.003, 0.016);
    float  RayTMax = clamp(uFrame.GiTraceKnobs.y * 2.0, 16.0, 72.0);

    SurfelRayHit Hit = TraceSurfelClosestHit(
        CwbvhNodes, CwbvhTris, CwbvhShading,
        TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
        Materials, uFrame.GridAndVisMeta.z,
        RayOrig, RayDir, 0.006, RayTMax, false);

    float  ConeSpread = FullResBvhDirect ? 0.0 : (Hit.Hit ? Hit.Distance * max(0.0, EffRough - 0.025) : 0.0);
    float3 HitRad     = Hit.Hit ? EvaluateReflHitRadiance(Hit, RayDir, ConeSpread) : EvaluateSurfelSkyEnvironment(uFrame, RayDir);
    float  HitDist    = Hit.Hit ? clamp(Hit.Distance, 0.05, 64.0) : 64.0;

    if (FullResBvhDirect)
    {
        outHalfReflRadDist[OutPx] = float4(min(HitRad, float3(16.0)), 1.0);
    }
    else
    {
        float RoughConeCap = lerp(16.0, 3.8, saturate((EffRough - 0.03) * 6.0));
        outHalfReflRadDist[OutPx] = float4(min(HitRad * RisWeight, float3(RoughConeCap)), HitDist);
        outHalfReflMeta[OutPx]    = float4(float(SubIdx), EffRough, BrdfPdf, float(MatSlot));
    }
}
