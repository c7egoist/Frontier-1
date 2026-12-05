/*============================================================================================================================================
                                                           HIZPYRAMIDBUILD.SLANG
============================================================================================================================================*/
// Reversed-Z Conservative Hi-Z Depth Pyramid Builder (Mip 0 copy from D32_SFLOAT + conservative MIN mip downsample).
// Reversed-Z convention: NearZ = 1.0, FarZ = 0.0 -> farthest (most conservative) occluder depth is MIN across footprints.

struct HiZBuildUniforms
{
    uint4 SrcDstDims; // x = SrcW, y = SrcH, z = DstW, w = DstH
};

[[vk::binding(0, 0)]] ConstantBuffer<HiZBuildUniforms> HiZUni;
[[vk::binding(1, 0)]] Sampler2D<float>                 HiZDepthSrcTex;
[[vk::image_format("r32f")]] [[vk::binding(2, 0)]] RWTexture2D<float> HiZDstImg;

[shader("compute")]
[numthreads(8, 8, 1)]
void HiZCopyMip0Entry(uint3 Tid : SV_DispatchThreadID)
{
    uint DstW = HiZUni.SrcDstDims.z;
    uint DstH = HiZUni.SrcDstDims.w;
    if (Tid.x >= DstW || Tid.y >= DstH)
    {
        return;
    }
    uint SrcX = min(Tid.x, max(1u, HiZUni.SrcDstDims.x) - 1u);
    uint SrcY = min(Tid.y, max(1u, HiZUni.SrcDstDims.y) - 1u);
    float DepthZ = HiZDepthSrcTex.Load(int3(int(SrcX), int(SrcY), 0));
    HiZDstImg[Tid.xy] = DepthZ;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void HiZDownsampleEntry(uint3 Tid : SV_DispatchThreadID)
{
    uint SrcW = max(1u, HiZUni.SrcDstDims.x);
    uint SrcH = max(1u, HiZUni.SrcDstDims.y);
    uint DstW = HiZUni.SrcDstDims.z;
    uint DstH = HiZUni.SrcDstDims.w;
    if (Tid.x >= DstW || Tid.y >= DstH)
    {
        return;
    }

    int BaseX = int(Tid.x * 2u);
    int BaseY = int(Tid.y * 2u);
    int MaxX  = int(SrcW - 1u);
    int MaxY  = int(SrcH - 1u);

    float D00 = HiZDepthSrcTex.Load(int3(min(BaseX,     MaxX), min(BaseY,     MaxY), 0));
    float D10 = HiZDepthSrcTex.Load(int3(min(BaseX + 1, MaxX), min(BaseY,     MaxY), 0));
    float D01 = HiZDepthSrcTex.Load(int3(min(BaseX,     MaxX), min(BaseY + 1, MaxY), 0));
    float D11 = HiZDepthSrcTex.Load(int3(min(BaseX + 1, MaxX), min(BaseY + 1, MaxY), 0));
    float MinD = min(min(D00, D10), min(D01, D11));

    // Conservative non-power-of-two odd edge reduction so no trailing pixel is ever skipped
    bool OddX = ((SrcW & 1u) != 0u) && (Tid.x + 1u == DstW) && (BaseX + 2 <= MaxX);
    bool OddY = ((SrcH & 1u) != 0u) && (Tid.y + 1u == DstH) && (BaseY + 2 <= MaxY);
    if (OddX)
    {
        float D20 = HiZDepthSrcTex.Load(int3(BaseX + 2, min(BaseY,     MaxY), 0));
        float D21 = HiZDepthSrcTex.Load(int3(BaseX + 2, min(BaseY + 1, MaxY), 0));
        MinD = min(MinD, min(D20, D21));
    }
    if (OddY)
    {
        float D02 = HiZDepthSrcTex.Load(int3(min(BaseX,     MaxX), BaseY + 2, 0));
        float D12 = HiZDepthSrcTex.Load(int3(min(BaseX + 1, MaxX), BaseY + 2, 0));
        MinD = min(MinD, min(D02, D12));
    }
    if (OddX && OddY)
    {
        float D22 = HiZDepthSrcTex.Load(int3(BaseX + 2, BaseY + 2, 0));
        MinD = min(MinD, D22);
    }

    HiZDstImg[Tid.xy] = MinD;
}
