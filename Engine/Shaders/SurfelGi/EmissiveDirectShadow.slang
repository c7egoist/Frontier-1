/*============================================================================================================================================
                                                      EMISSIVEDIRECTSHADOW.SLANG
============================================================================================================================================*/
// Pass 3: Per-Pixel Unified Area/IES/Sun/Point Direct Illumination + 2-Ray STBN Blue-Noise CWBVH8 Shadow Raytracer (@numthreads(8, 8, 1))
// 1:1 port of AutoSpace HTML EmissiveDirectShadow.wgsl.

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
[[vk::binding(9, 0)]]  StructuredBuffer<uint>                     sBlueNoise;
[[vk::binding(10, 0)]] Texture2D<float4>                          tGBufPosMat;
[[vk::binding(11, 0)]] Texture2D<float4>                          tGBufNormDep;
[[vk::binding(12, 0)]] Texture2D<float4>                          tGBufGeomNorm;
[[vk::binding(13, 0)]] RWTexture2D<float4>                        outRawDiff; // (ShadowedDiffIrr.rgb, AvgWorldPenumbra)
[[vk::binding(14, 0)]] RWTexture2D<float4>                        outRawSpec; // (ShadowedDirectSpec.rgb, ScalarShadowVis)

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
        outRawDiff[Px] = float4(0.0, 0.0, 0.0, 0.0);
        outRawSpec[Px] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float4 PosMat   = tGBufPosMat.Load(int3(Px, 0));
    float4 GeomData = tGBufGeomNorm.Load(int3(Px, 0));
    float3 WorldPos = PosMat.xyz;
    uint   MetaWord = asuint(PosMat.w);
    uint   MatSlot  = MetaWord & 0xFFFFu;
    SurfelPbrMaterial Mat = UnpackSurfelMaterial(Materials, MatSlot, uFrame.GridAndVisMeta.z);

    if ((Mat.Flags & kSurfelMatFlagSkyDome) != 0u)
    {
        outRawDiff[Px] = float4(0.0, 0.0, 0.0, 0.0);
        outRawSpec[Px] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float3 ShadeN  = normalize(NormDep.xyz);
    float3 GeomN   = normalize(GeomData.xyz);
    float3 ViewDir = normalize(uFrame.CamOriginTanX.xyz - WorldPos);

    // Select top-4 highest-importance emitters at this pixel
    uint   LumCount = uFrame.SceneMeta.y;
    uint4  TopIdx   = uint4(0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
    float4 TopImp   = float4(0.0);
    float3 TopDiff[4];
    float3 TopSpec[4];
    for (uint K = 0u; K < 4u; ++K) { TopDiff[K] = float3(0.0); TopSpec[K] = float3(0.0); }

    float3 ResidualDiff = float3(0.0);
    float3 ResidualSpec = float3(0.0);

    for (uint Li = 0u; Li < LumCount; ++Li)
    {
        GpuSurfelLuminaire64 Lum = Luminaires[Li];
        SurfelDirectEvalPair Ev  = EvaluateSurfelLuminaireUnoccluded(Lum, IesProfiles, uFrame.SceneMeta.w, WorldPos, ShadeN, ViewDir, Mat, true);
        if (Ev.Importance <= 1.0e-5) continue;

        if (Ev.Importance > TopImp.x)
        {
            if (TopIdx.w != 0xFFFFFFFFu) { ResidualDiff += TopDiff[3]; ResidualSpec += TopSpec[3]; }
            TopIdx.w = TopIdx.z; TopImp.w = TopImp.z; TopDiff[3] = TopDiff[2]; TopSpec[3] = TopSpec[2];
            TopIdx.z = TopIdx.y; TopImp.z = TopImp.y; TopDiff[2] = TopDiff[1]; TopSpec[2] = TopSpec[1];
            TopIdx.y = TopIdx.x; TopImp.y = TopImp.x; TopDiff[1] = TopDiff[0]; TopSpec[1] = TopSpec[0];
            TopIdx.x = Li;       TopImp.x = Ev.Importance; TopDiff[0] = Ev.DiffuseIrradiance; TopSpec[0] = Ev.SpecularRadiance;
        }
        else if (Ev.Importance > TopImp.y)
        {
            if (TopIdx.w != 0xFFFFFFFFu) { ResidualDiff += TopDiff[3]; ResidualSpec += TopSpec[3]; }
            TopIdx.w = TopIdx.z; TopImp.w = TopImp.z; TopDiff[3] = TopDiff[2]; TopSpec[3] = TopSpec[2];
            TopIdx.z = TopIdx.y; TopImp.z = TopImp.y; TopDiff[2] = TopDiff[1]; TopSpec[2] = TopSpec[1];
            TopIdx.y = Li;       TopImp.y = Ev.Importance; TopDiff[1] = Ev.DiffuseIrradiance; TopSpec[1] = Ev.SpecularRadiance;
        }
        else if (Ev.Importance > TopImp.z)
        {
            if (TopIdx.w != 0xFFFFFFFFu) { ResidualDiff += TopDiff[3]; ResidualSpec += TopSpec[3]; }
            TopIdx.w = TopIdx.z; TopImp.w = TopImp.z; TopDiff[3] = TopDiff[2]; TopSpec[3] = TopSpec[2];
            TopIdx.z = Li;       TopImp.z = Ev.Importance; TopDiff[2] = Ev.DiffuseIrradiance; TopSpec[2] = Ev.SpecularRadiance;
        }
        else if (Ev.Importance > TopImp.w)
        {
            if (TopIdx.w != 0xFFFFFFFFu) { ResidualDiff += TopDiff[3]; ResidualSpec += TopSpec[3]; }
            TopIdx.w = Li;       TopImp.w = Ev.Importance; TopDiff[3] = Ev.DiffuseIrradiance; TopSpec[3] = Ev.SpecularRadiance;
        }
        else
        {
            ResidualDiff += Ev.DiffuseIrradiance;
            ResidualSpec += Ev.SpecularRadiance;
        }
    }

    uint   FrameIdx      = uFrame.ViewportAndFrame.z;
    float3 ShadowOrig    = WorldPos + GeomN * clamp(0.0025 + NormDep.w * 0.0005, 0.002, 0.015);
    float  SoftnessScale = uFrame.QualityKnobs.y;
    uint   StbnPhase     = FrameIdx & 15u;

    float3 ShadowedDiff      = float3(0.0);
    float3 ShadowedSpec      = float3(0.0);
    float  UnoccludedLumaSum = 0.0;
    float  ShadowedLumaSum   = 0.0;
    float  PenumbraWidthSum  = 0.0;
    float  BlockerWeightSum  = 0.0;

    // Select Secondary Reservoir Emitter #2..#4 upfront; trace Ray 1 + optional Ray 2 via ONE traversal site!
    float Imp1 = (TopIdx.y != 0xFFFFFFFFu) ? TopImp.y : 0.0;
    float Imp2 = (TopIdx.z != 0xFFFFFFFFu) ? TopImp.z : 0.0;
    float Imp3 = (TopIdx.w != 0xFFFFFFFFu) ? TopImp.w : 0.0;
    float SumSecImp = Imp1 + Imp2 + Imp3;
    float3 SecDiffSum = TopDiff[1] + TopDiff[2] + TopDiff[3];
    float3 SecSpecSum = TopSpec[1] + TopSpec[2] + TopSpec[3];

    float2 XiSec = SurfelSampleBlueNoise2D(sBlueNoise, Tid.xy, StbnPhase * 2u + 1u);
    uint   LiSec = 0xFFFFFFFFu;
    bool   SkipSecTrace = (SumSecImp <= TopImp.x * 0.08);
    if (SumSecImp > 1.0e-4 && !SkipSecTrace)
    {
        float PickTarget = frac(XiSec.x + XiSec.y * 0.6180339887) * SumSecImp;
        uint  ChosenSlot = 1u;
        if (PickTarget >= Imp1 && Imp2 > 0.0)
        {
            ChosenSlot = (PickTarget < Imp1 + Imp2 || Imp3 <= 0.0) ? 2u : 3u;
        }
        else if (Imp1 <= 0.0)
        {
            ChosenSlot = (Imp2 > 0.0) ? 2u : 3u;
        }
        LiSec = (ChosenSlot == 1u) ? TopIdx.y : ((ChosenSlot == 2u) ? TopIdx.z : TopIdx.w);
    }

    float3 KeyVis = float3(1.0);
    [loop]
    for (uint Sr = 0u; Sr < 2u; ++Sr)
    {
        uint Li = (Sr == 0u) ? TopIdx.x : LiSec;
        if (Li == 0xFFFFFFFFu) continue;

        GpuSurfelLuminaire64 LumS = Luminaires[Li];
        float2 Xi = (Sr == 0u) ? SurfelSampleBlueNoise2D(sBlueNoise, Tid.xy, StbnPhase * 2u) : XiSec;
        SurfelEmitterSample Sp = SampleSurfelLuminaireShadowRay(LumS, ShadowOrig, Xi, SoftnessScale);
        float3 Vis = float3(1.0);
        if (dot(Sp.RayDir, GeomN) <= -0.08)
        {
            Vis = float3(0.0);
        }
        else
        {
            SurfelShadowHit Tr = TraceSurfelShadowTransmittance(
                CwbvhNodes, CwbvhTris, TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
                ShadowOrig, Sp.RayDir, 0.004, Sp.RayDist);
            Vis = Tr.Transmittance;
            if (Tr.FirstBlockerT >= 0.0)
            {
                float ImpW = (Sr == 0u) ? TopImp.x : SumSecImp;
                float Wp = clamp(((Sp.RayDist - max(0.04, Tr.FirstBlockerT)) / max(0.25, Sp.RayDist)) * Sp.SourceRadius * 2.5, 0.0, 1.5);
                PenumbraWidthSum += Wp * ImpW;
                BlockerWeightSum += ImpW;
            }
        }
        if (Sr == 0u)
        {
            KeyVis = Vis;
            float3 D0 = TopDiff[0] * Vis;
            ShadowedDiff      += D0;
            ShadowedSpec      += TopSpec[0] * Vis;
            UnoccludedLumaSum += dot(TopDiff[0], float3(0.2126, 0.7152, 0.0722));
            ShadowedLumaSum   += dot(D0,         float3(0.2126, 0.7152, 0.0722));
        }
        else
        {
            float3 DSec = SecDiffSum * Vis;
            ShadowedDiff      += DSec;
            ShadowedSpec      += SecSpecSum * Vis;
            UnoccludedLumaSum += dot(SecDiffSum, float3(0.2126, 0.7152, 0.0722));
            ShadowedLumaSum   += dot(DSec,       float3(0.2126, 0.7152, 0.0722));
        }
    }

    if (SumSecImp > 1.0e-4 && SkipSecTrace)
    {
        float3 DSec = SecDiffSum * KeyVis;
        ShadowedDiff      += DSec;
        ShadowedSpec      += SecSpecSum * KeyVis;
        UnoccludedLumaSum += dot(SecDiffSum, float3(0.2126, 0.7152, 0.0722));
        ShadowedLumaSum   += dot(DSec,       float3(0.2126, 0.7152, 0.0722));
    }

    float ScalarVis  = (UnoccludedLumaSum > 1.0e-4) ? saturate(ShadowedLumaSum / max(1.0e-4, UnoccludedLumaSum)) : 1.0;
    float ResidScale = lerp(0.25, 1.0, ScalarVis);
    ShadowedDiff += ResidualDiff * ResidScale;
    ShadowedSpec += ResidualSpec * ResidScale;

    float AvgWorldPenumbra = (BlockerWeightSum > 1.0e-5) ? (PenumbraWidthSum / BlockerWeightSum) : 0.0;
    outRawDiff[Px] = float4(min(ShadowedDiff, float3(64.0)), AvgWorldPenumbra);
    outRawSpec[Px] = float4(min(ShadowedSpec, float3(64.0)), ScalarVis);
}
