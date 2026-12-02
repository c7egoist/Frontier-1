/*============================================================================================================================================
                                                        SURFELDEPTHPYRAMID.SLANG
============================================================================================================================================*/
// Pass 4a: Ultra-lean 5-mip linear view-Z Hi-Z depth pyramid builder for Hi-Z GTAO (@numthreads(8, 8, 1))
// Works identically across CWBVH8, Phase 7A ClusterVis, and Legacy Flat VisBuffer G-Buffers.

struct SurfelDepthPyramidPush
{
    uint DstWidth;
    uint DstHeight;
    uint SrcWidth;
    uint SrcHeight;
    uint PassMode; // 0 = copy linear ViewZ from tGBufNormDep.w into Mip 0; 1 = 2x2 XeGTAO weighted-closest downsample
    uint Pad0;
    uint Pad1;
    uint Pad2;
};

[[vk::push_constant]]  ConstantBuffer<SurfelDepthPyramidPush> uPush;
[[vk::binding(0, 0)]]  Texture2D<float4>                      tSrcImage; // Mip0 pass: GBufNormDep (RGBA32F); Downsample: SrcMip (R32F)
[[vk::binding(1, 0)]]  RWTexture2D<float>                     outDstMip; // R32_SFLOAT mip level

// Intel XeGTAO depth-weighted closest filter: preserves crisp foreground edges while eliminating dark halos behind silhouettes
float XeGtaoDepthMipFilter(float D0, float D1, float D2, float D3)
{
    float MinD = min(min(D0, D1), min(D2, D3));
    if (MinD >= 9.9e4)
    {
        return 1.0e5;
    }
    float FalloffRange = max(0.25, MinD * 0.12);
    float InvRange     = 1.0 / FalloffRange;

    float W0 = saturate(1.0 - max(0.0, D0 - MinD) * InvRange);
    float W1 = saturate(1.0 - max(0.0, D1 - MinD) * InvRange);
    float W2 = saturate(1.0 - max(0.0, D2 - MinD) * InvRange);
    float W3 = saturate(1.0 - max(0.0, D3 - MinD) * InvRange);
    float WSum = max(1.0e-5, W0 + W1 + W2 + W3);
    return (D0 * W0 + D1 * W1 + D2 * W2 + D3 * W3) / WSum;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeEntry(uint3 Tid : SV_DispatchThreadID)
{
    if (Tid.x >= uPush.DstWidth || Tid.y >= uPush.DstHeight)
    {
        return;
    }

    int2 DstPx = int2(Tid.xy);
    if (uPush.PassMode == 0u)
    {
        float ViewZ = tSrcImage.Load(int3(DstPx, 0)).w;
        outDstMip[DstPx] = (ViewZ > 1.0e-4 && ViewZ < 9.9e4) ? ViewZ : 1.0e5;
        return;
    }

    int2 MaxSrc = int2(max(1u, uPush.SrcWidth) - 1u, max(1u, uPush.SrcHeight) - 1u);
    int2 Base   = DstPx * 2;
    float D0 = tSrcImage.Load(int3(min(Base + int2(0, 0), MaxSrc), 0)).x;
    float D1 = tSrcImage.Load(int3(min(Base + int2(1, 0), MaxSrc), 0)).x;
    float D2 = tSrcImage.Load(int3(min(Base + int2(0, 1), MaxSrc), 0)).x;
    float D3 = tSrcImage.Load(int3(min(Base + int2(1, 1), MaxSrc), 0)).x;
    outDstMip[DstPx] = XeGtaoDepthMipFilter(D0, D1, D2, D3);
}
