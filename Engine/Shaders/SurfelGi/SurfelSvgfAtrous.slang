/*============================================================================================================================================
                                                        SURFELSVGFATROUS.SLANG
============================================================================================================================================*/
// Pass 4c: 3-Step Joint Edge-Stopping SVGF A-Trous Wavelet Denoiser (StepSize = 1, 2, 4 -> 17x17 receptive field in 27 taps!)
//   Jointly denoises:
//     1) Local Direct Diffuse + Propagated Variance (Schied et al. 2017 SVGF variance-guided edge stopping)
//     2) Local Direct Specular + LocalScalarVis (tighter specular edge stopping so highlights never blur)
//     3) Dedicated SunVis with Contact-Hardening Blocker Gate (razor-sharp near-contact shadows, smooth elevated penumbras!)
//     4) Hi-Z GTAO Occlusion + World Bent Normals (eliminates all raw STBN blue-noise stipple on smooth matte surfaces!)

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms> uFrame;
[[vk::binding(1, 0)]]  Texture2D<float4>                        tGBufPosMat;
[[vk::binding(2, 0)]]  Texture2D<float4>                        tGBufNormDep;
[[vk::binding(3, 0)]]  Texture2D<float4>                        tGBufGeomNorm;
[[vk::binding(4, 0)]]  Texture2D<float4>                        tInDiffVar;    // (LocalDiff.rgb, Variance)
[[vk::binding(5, 0)]]  Texture2D<float4>                        tInSpecVis;    // (LocalSpec.rgb, LocalScalarVis)
[[vk::binding(6, 0)]]  Texture2D<float2>                        tInSunVis;     // (SunVis, SunBlockerDistM)
[[vk::binding(7, 0)]]  Texture2D<float4>                        tInGtao;       // (BentN.xyz, AoVis)
[[vk::binding(8, 0)]]  RWTexture2D<float4>                      outDiffVar;
[[vk::binding(9, 0)]]  RWTexture2D<float4>                      outSpecVis;
[[vk::binding(10, 0)]] RWTexture2D<float2>                      outSunVis;
[[vk::binding(11, 0)]] RWTexture2D<float4>                      outGtao;

struct SvgfAtrousPush
{
    int  StepSize;       // 1, 2, or 4
    uint PassIndex;      // 0, 1, or 2
    uint FilterFlags;    // bit0 = FilterSun, bit1 = FilterGtao
    uint Pad0;
};

[[vk::push_constant]] SvgfAtrousPush uPush;

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeEntry(uint3 Tid : SV_DispatchThreadID)
{
    uint2 Dims = uFrame.ViewportAndFrame.xy;
    if (Tid.x >= Dims.x || Tid.y >= Dims.y)
    {
        return;
    }

    int2   Px       = int2(Tid.xy);
    float4 NormDepP = tGBufNormDep.Load(int3(Px, 0));
    float4 CenterD  = tInDiffVar.Load(int3(Px, 0));
    float4 CenterS  = tInSpecVis.Load(int3(Px, 0));
    float2 CenterU  = tInSunVis.Load(int3(Px, 0));
    float4 CenterG  = tInGtao.Load(int3(Px, 0));

    if (NormDepP.w <= 0.0 || NormDepP.w >= 1.0e5)
    {
        outDiffVar[Px] = CenterD;
        outSpecVis[Px] = CenterS;
        outSunVis[Px]  = CenterU;
        outGtao[Px]    = CenterG;
        return;
    }

    float4 PosMatP  = tGBufPosMat.Load(int3(Px, 0));
    float3 WorldP   = PosMatP.xyz;
    uint   MetaP    = asuint(PosMatP.w);
    uint   MatP     = MetaP & 0xFFFFu;
    uint   InstP    = MetaP >> 16u;
    float3 ShadeNP  = normalize(NormDepP.xyz);
    float3 GeomNP   = normalize(tGBufGeomNorm.Load(int3(Px, 0)).xyz);
    float  ViewZP   = NormDepP.w;

    // 3x3 Gaussian-filtered local variance (SVGF paper Eq. 4) for stable luminance edge-stopping
    int2  MaxCoord = int2(Dims) - int2(1, 1);
    float FiltVar  = CenterD.w * 0.25;
    float VarWSum  = 0.25;
    static const int2 VarOff[4] = { int2(-1, 0), int2(1, 0), int2(0, -1), int2(0, 1) };
    [unroll]
    for (uint K = 0u; K < 4u; ++K)
    {
        int2 Qv = clamp(Px + VarOff[K], int2(0, 0), MaxCoord);
        FiltVar += tInDiffVar.Load(int3(Qv, 0)).w * 0.125;
        VarWSum += 0.125;
    }
    float SigmaL = 3.2 * sqrt(max(FiltVar / VarWSum, 1.0e-5)) + 0.015;

    float CenterLuma  = dot(CenterD.xyz, float3(0.2126, 0.7152, 0.0722));
    float CenterSpecL = dot(CenterS.xyz, float3(0.2126, 0.7152, 0.0722));
    float Softness    = clamp(uFrame.QualityKnobs.y, 0.2, 2.5);
    float DepthSigma  = max(0.012, ViewZP * 0.016) * float(uPush.StepSize);

    // Contact-hardening Sun penumbra width in screen pixels:
    // Tight near-contact shadows (BlockerDist < 0.12m) skip wide wavelet steps so contact stays razor-sharp!
    float SunAngRad    = clamp(uFrame.SunDirAndRadius.w * Softness, 0.004, 0.25);
    float SunWorldPen  = CenterU.y * SunAngRad * 2.2;
    float PixelSizeW   = max(1.0e-4, (2.0 * ViewZP * uFrame.CamRightTanY.w) / max(1.0, float(Dims.y)));
    float SunPenPx     = clamp(SunWorldPen / PixelSizeW, 0.0, 10.0);
    bool  AllowSunStep = ((uPush.FilterFlags & 1u) != 0u) && (SunPenPx >= float(uPush.StepSize) * 0.45);
    bool  AllowGtao    = ((uPush.FilterFlags & 2u) != 0u);

    // 3x3 A-Trous B3-spline kernel weights: [1/4, 1/2, 1/4] outer product
    static const float kKernel1D[3] = { 0.25, 0.50, 0.25 };

    float3 AccDiff     = CenterD.xyz * 0.25;
    float  AccVar      = CenterD.w   * (0.25 * 0.25);
    float  AccDiffW    = 0.25;

    float3 AccSpec     = CenterS.xyz * 0.25;
    float  AccLocVis   = CenterS.w   * 0.25;
    float  AccSpecW    = 0.25;

    float  AccSunVis   = CenterU.x   * 0.25;
    float  AccSunBlock = CenterU.y   * 0.25;
    float  AccSunW     = 0.25;

    float3 AccBentN    = CenterG.xyz * 0.25;
    float  AccAo       = CenterG.w   * 0.25;
    float  AccGtaoW    = 0.25;

    int Step = max(1, uPush.StepSize);

    [unroll]
    for (int Dy = -1; Dy <= 1; ++Dy)
    {
        [unroll]
        for (int Dx = -1; Dx <= 1; ++Dx)
        {
            if (Dx == 0 && Dy == 0) continue;

            int2 Q = Px + int2(Dx * Step, Dy * Step);
            if (Q.x < 0 || Q.y < 0 || Q.x > MaxCoord.x || Q.y > MaxCoord.y) continue;

            float4 NormDepQ = tGBufNormDep.Load(int3(Q, 0));
            if (NormDepQ.w <= 0.0 || NormDepQ.w >= 1.0e5) continue;

            float4 PosMatQ = tGBufPosMat.Load(int3(Q, 0));
            uint   MetaQ   = asuint(PosMatQ.w);
            uint   MatQ    = MetaQ & 0xFFFFu;
            uint   InstQ   = MetaQ >> 16u;

            // Strict geometric edge-stopping (plane-distance + normal^64 + instance/material boundary)
            float  PlaneDist = abs(dot(PosMatQ.xyz - WorldP, GeomNP));
            float  Wz        = exp(-PlaneDist / DepthSigma);
            float  NdotN     = max(0.0, dot(ShadeNP, normalize(NormDepQ.xyz)));
            float  Wn        = pow(NdotN, 64.0);
            float  Wmat      = (InstQ == InstP) ? ((MatQ == MatP) ? 1.0 : 0.45) : 0.08;
            float  KWeight   = kKernel1D[Dx + 1] * kKernel1D[Dy + 1];
            float  WGeom     = KWeight * Wz * Wn * Wmat;
            if (WGeom <= 1.0e-4) continue;

            // 1. Local Direct Diffuse + SVGF Variance-Guided Luminance Edge Stopping
            float4 QD    = tInDiffVar.Load(int3(Q, 0));
            float  QLuma = dot(QD.xyz, float3(0.2126, 0.7152, 0.0722));
            float  Wl    = exp(-abs(QLuma - CenterLuma) / SigmaL);
            float  Wd    = WGeom * Wl;
            AccDiff  += QD.xyz * Wd;
            AccVar   += QD.w   * (Wd * Wd);
            AccDiffW += Wd;

            // 2. Local Direct Specular (tighter edge stopping to keep glossy highlights razor-sharp!)
            float4 QS     = tInSpecVis.Load(int3(Q, 0));
            float  QSpecL = dot(QS.xyz, float3(0.2126, 0.7152, 0.0722));
            float  Wsl    = exp(-abs(QSpecL - CenterSpecL) / (0.12 + CenterSpecL * 0.35));
            float  Ws     = WGeom * Wsl * ((uPush.PassIndex == 0u) ? 1.0 : 0.45);
            AccSpec   += QS.xyz * Ws;
            AccLocVis += QS.w   * Wd;
            AccSpecW  += Ws;

            // 3. Dedicated Sun Visibility (contact-hardened penumbra filter!)
            if (AllowSunStep)
            {
                float2 QU = tInSunVis.Load(int3(Q, 0));
                float  Wsun = WGeom * exp(-abs(QU.x - CenterU.x) / 0.65);
                AccSunVis   += QU.x * Wsun;
                AccSunBlock += QU.y * Wsun;
                AccSunW     += Wsun;
            }

            // 4. Hi-Z GTAO Occlusion + World Bent Normal (smooths STBN blue noise across curved surfaces!)
            if (AllowGtao)
            {
                float4 QG = tInGtao.Load(int3(Q, 0));
                float  Wao = WGeom * exp(-abs(QG.w - CenterG.w) / 0.42);
                AccBentN += QG.xyz * Wao;
                AccAo    += QG.w   * Wao;
                AccGtaoW += Wao;
            }
        }
    }

    float InvDiffW = 1.0 / max(1.0e-5, AccDiffW);
    float InvSpecW = 1.0 / max(1.0e-5, AccSpecW);
    float InvSunW  = 1.0 / max(1.0e-5, AccSunW);
    float InvGtaoW = 1.0 / max(1.0e-5, AccGtaoW);

    outDiffVar[Px] = float4(AccDiff * InvDiffW, AccVar * (InvDiffW * InvDiffW));
    outSpecVis[Px] = float4(AccSpec * InvSpecW, saturate(AccLocVis * InvDiffW));
    outSunVis[Px]  = AllowSunStep ? float2(saturate(AccSunVis * InvSunW), AccSunBlock * InvSunW) : CenterU;

    float3 FinalBentN = (dot(AccBentN, AccBentN) > 1.0e-6) ? normalize(AccBentN) : ShadeNP;
    outGtao[Px]       = AllowGtao ? float4(FinalBentN, saturate(AccAo * InvGtaoW)) : CenterG;
}
