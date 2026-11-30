/*============================================================================================================================================
                                                      SURFELVISIBILITYGBUFFER.SLANG
============================================================================================================================================*/
// Pass 1: Primary Visibility & G-Buffer Synthesis (@numthreads(8, 8, 1))
// Supports all 3 Frontier primary visibility sources seamlessly:
//   VisMode == 0 : Direct CWBVH8 TLAS/BLAS raycast
//   VisMode == 1 : Phase 7A Instanced Cluster VisBuffer (PrimaryVisImg + Cluster pools + fallback CWBVH8 for glass)
//   VisMode == 2 : Legacy Flat GpuShadedTriangle96 VisBuffer (with signed MatSlot decode & InstIdx binary search!)

#include "SurfelGiCommon.slang"

struct SurfelVisClusterHeader128
{
    float4 SphereCenterRadius;
    float4 BoundsMinTriStart;
    float4 BoundsMaxMeta;
    float4 NormalConeSinCutoff;
    float4 SelfLodSphere;
    float4 CoarserLodSphere;
    float4 ErrorsAndGroups;
    uint4  PoolOffsets;
};

struct SurfelVisClusterInstance128
{
    float4 LocalToWorldRow0;
    float4 LocalToWorldRow1;
    float4 LocalToWorldRow2;
    float4 NormalToWorldRow0;
    float4 NormalToWorldRow1;
    float4 NormalToWorldRow2;
    uint4  ClusterSpanMeta; // x = FirstClusterInPool, y = ClusterCount, z = GlobalClusterOrdBase, w = Flags
    float4 PrevTranslationPad;
};

struct SurfelVisClusterTriAttrib32
{
    uint PackedNormal0;
    uint PackedNormal1;
    uint PackedNormal2;
    uint PackedMetaMat;
    uint PackedUv0;
    uint PackedUv1;
    uint PackedUv2;
    uint SourceFaceIndex;
};

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms>         uFrame;
[[vk::binding(1, 0)]]  StructuredBuffer<float4>                         CwbvhNodes;
[[vk::binding(2, 0)]]  StructuredBuffer<float4>                         CwbvhTris;
[[vk::binding(3, 0)]]  StructuredBuffer<GpuCwbvhTriShading64>           CwbvhShading;
[[vk::binding(4, 0)]]  StructuredBuffer<GpuCwbvhTlasNode32>             TlasNodes;
[[vk::binding(5, 0)]]  StructuredBuffer<GpuCwbvhTlasInstance128>        TlasInstances;
[[vk::binding(6, 0)]]  StructuredBuffer<uint>                           TlasPrimIndices;
[[vk::binding(7, 0)]]  StructuredBuffer<GpuSurfelMaterial80>            Materials;
[[vk::binding(8, 0)]]  Texture2D<uint>                                  PrimaryVisImg;
[[vk::binding(9, 0)]]  StructuredBuffer<float4>                         ClusterVertexPool;
[[vk::binding(10, 0)]] StructuredBuffer<uint>                           ClusterIndexPool;
[[vk::binding(11, 0)]] StructuredBuffer<SurfelVisClusterTriAttrib32>    ClusterTriAttribPool;
[[vk::binding(12, 0)]] StructuredBuffer<SurfelVisClusterHeader128>      ClusterHeaderPool;
[[vk::binding(13, 0)]] StructuredBuffer<SurfelVisClusterInstance128>    ClusterInstanceTable;
[[vk::binding(14, 0)]] StructuredBuffer<uint4>                          VisibleClusterDrawTable;
[[vk::binding(15, 0)]] StructuredBuffer<float4>                         LegacyShadedTriangles; // 6 x float4 per GpuShadedTriangle96
[[vk::binding(16, 0)]] RWTexture2D<float4>                              OutGBufPosMat;         // xyz = WorldPos, w = asfloat(MatSlot | (InstIdx << 16))
[[vk::binding(17, 0)]] RWTexture2D<float4>                              OutGBufNormDep;        // xyz = SmoothN,  w = LinearForwardDepth (clipW)
[[vk::binding(18, 0)]] RWTexture2D<float4>                              OutGBufGeomNorm;       // xyz = GeomN,    w = Roughness

float3 UnpackSnorm16OctNormal(uint Packed, float3 Fallback)
{
    int Qx = int(Packed & 0xFFFFu);
    int Qy = int((Packed >> 16u) & 0xFFFFu);
    if (Qx >= 32768) Qx -= 65536;
    if (Qy >= 32768) Qy -= 65536;
    float Ox = clamp(float(Qx) / 32767.0, -1.0, 1.0);
    float Oy = clamp(float(Qy) / 32767.0, -1.0, 1.0);
    float Oz = 1.0 - abs(Ox) - abs(Oy);
    if (Oz < 0.0)
    {
        float Nx = (1.0 - abs(Oy)) * ((Ox >= 0.0) ? 1.0 : -1.0);
        float Ny = (1.0 - abs(Ox)) * ((Oy >= 0.0) ? 1.0 : -1.0);
        Ox = Nx;
        Oy = Ny;
    }
    float3 V = float3(Ox, Oy, Oz);
    return (dot(V, V) > 1.0e-8) ? normalize(V) : Fallback;
}

uint ResolveLegacyInstanceIndex(uint GlobalClusterOrd, uint InstCount)
{
    if (InstCount <= 1u) return 0u;
    uint Lo = 0u;
    uint Hi = InstCount - 1u;
    [loop]
    for (uint Step = 0u; Step < 20u && Lo <= Hi; ++Step)
    {
        uint Mid = (Lo + Hi) >> 1u;
        uint Base = ClusterInstanceTable[Mid].ClusterSpanMeta.z;
        uint Span = ClusterInstanceTable[Mid].ClusterSpanMeta.y;
        if (GlobalClusterOrd < Base)
        {
            if (Mid == 0u) break;
            Hi = Mid - 1u;
        }
        else if (GlobalClusterOrd >= Base + Span)
        {
            Lo = Mid + 1u;
        }
        else
        {
            return asuint(ClusterInstanceTable[Mid].PrevTranslationPad.w);
        }
    }
    return 0u;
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

    int2   Px     = int2(Tid.xy);
    float3 CamO   = uFrame.CamOriginTanX.xyz;
    float3 CamF   = uFrame.CamForwardFarZ.xyz;
    float  FarZ   = max(1.0, uFrame.CamForwardFarZ.w);
    float3 RayDir = SurfelPrimaryCameraRay(uFrame, Tid.xy);
    uint   VisMode = uFrame.GridAndVisMeta.y;

    bool   Hit         = false;
    float3 WorldPos    = float3(0.0);
    float3 SmoothN     = float3(0.0, 0.0, 1.0);
    float3 GeomN       = float3(0.0, 0.0, 1.0);
    uint   MatSlot     = 0u;
    uint   InstIdx     = 0u;
    float  ForwardDep  = 0.0;

    if (VisMode == 1u)
    {
        // Phase 7A Hardware Instanced Cluster VisBuffer
        uint VisToken = PrimaryVisImg.Load(int3(Px, 0));
        if (VisToken > 0u)
        {
            uint Payload     = VisToken - 1u;
            uint DrawSlot    = Payload >> 7u;
            uint LocalTriIdx = Payload & 0x7Fu;
            uint4 DrawRec    = VisibleClusterDrawTable[DrawSlot];
            SurfelVisClusterInstance128 Inst = ClusterInstanceTable[DrawRec.x];
            InstIdx          = asuint(Inst.PrevTranslationPad.w);
            SurfelVisClusterHeader128   Cl   = ClusterHeaderPool[DrawRec.y];
            uint GlobalTriIdx = asuint(Cl.BoundsMinTriStart.w) + LocalTriIdx;
            uint V0Idx = Cl.PoolOffsets.x + ClusterIndexPool[GlobalTriIdx * 3u + 0u];
            uint V1Idx = Cl.PoolOffsets.x + ClusterIndexPool[GlobalTriIdx * 3u + 1u];
            uint V2Idx = Cl.PoolOffsets.x + ClusterIndexPool[GlobalTriIdx * 3u + 2u];
            float3 LP0 = ClusterVertexPool[V0Idx].xyz;
            float3 LP1 = ClusterVertexPool[V1Idx].xyz;
            float3 LP2 = ClusterVertexPool[V2Idx].xyz;

            float3 WP0 = float3(dot(Inst.LocalToWorldRow0.xyz, LP0) + Inst.LocalToWorldRow0.w,
                                dot(Inst.LocalToWorldRow1.xyz, LP0) + Inst.LocalToWorldRow1.w,
                                dot(Inst.LocalToWorldRow2.xyz, LP0) + Inst.LocalToWorldRow2.w);
            float3 WP1 = float3(dot(Inst.LocalToWorldRow0.xyz, LP1) + Inst.LocalToWorldRow0.w,
                                dot(Inst.LocalToWorldRow1.xyz, LP1) + Inst.LocalToWorldRow1.w,
                                dot(Inst.LocalToWorldRow2.xyz, LP1) + Inst.LocalToWorldRow2.w);
            float3 WP2 = float3(dot(Inst.LocalToWorldRow0.xyz, LP2) + Inst.LocalToWorldRow0.w,
                                dot(Inst.LocalToWorldRow1.xyz, LP2) + Inst.LocalToWorldRow1.w,
                                dot(Inst.LocalToWorldRow2.xyz, LP2) + Inst.LocalToWorldRow2.w);

            float3 E01  = WP1 - WP0;
            float3 E02  = WP2 - WP0;
            float3 PVec = cross(RayDir, E02);
            float  Det  = dot(E01, PVec);
            if (abs(Det) > 1.0e-11)
            {
                float  InvD = 1.0 / Det;
                float3 TVec = CamO - WP0;
                float  U    = saturate(dot(TVec, PVec) * InvD);
                float3 QVec = cross(TVec, E01);
                float  V    = saturate(dot(RayDir, QVec) * InvD);
                float  Sum  = U + V;
                if (Sum > 1.0) { U /= Sum; V /= Sum; }
                float  W0   = max(0.0, 1.0 - U - V);
                float  T    = max(0.01, dot(E02, QVec) * InvD);

                WorldPos   = WP0 * W0 + WP1 * U + WP2 * V;
                ForwardDep = dot(WorldPos - CamO, CamF);

                float3 RawCross = cross(E01, E02);
                GeomN = (dot(RawCross, RawCross) > 1.0e-12) ? normalize(RawCross) : float3(0.0, 0.0, 1.0);
                float3 LocalCross = cross(LP1 - LP0, LP2 - LP0);
                float3 LocalFlatN = (dot(LocalCross, LocalCross) > 1.0e-12) ? normalize(LocalCross) : float3(0.0, 0.0, 1.0);

                SurfelVisClusterTriAttrib32 Attr = ClusterTriAttribPool[GlobalTriIdx];
                float3 LN0 = UnpackSnorm16OctNormal(Attr.PackedNormal0, LocalFlatN);
                float3 LN1 = UnpackSnorm16OctNormal(Attr.PackedNormal1, LocalFlatN);
                float3 LN2 = UnpackSnorm16OctNormal(Attr.PackedNormal2, LocalFlatN);

                float3 WN0 = float3(dot(Inst.NormalToWorldRow0.xyz, LN0), dot(Inst.NormalToWorldRow1.xyz, LN0), dot(Inst.NormalToWorldRow2.xyz, LN0));
                float3 WN1 = float3(dot(Inst.NormalToWorldRow0.xyz, LN1), dot(Inst.NormalToWorldRow1.xyz, LN1), dot(Inst.NormalToWorldRow2.xyz, LN1));
                float3 WN2 = float3(dot(Inst.NormalToWorldRow0.xyz, LN2), dot(Inst.NormalToWorldRow1.xyz, LN2), dot(Inst.NormalToWorldRow2.xyz, LN2));
                WN0 = (dot(WN0, WN0) > 1.0e-10) ? normalize(WN0) : GeomN;
                WN1 = (dot(WN1, WN1) > 1.0e-10) ? normalize(WN1) : GeomN;
                WN2 = (dot(WN2, WN2) > 1.0e-10) ? normalize(WN2) : GeomN;

                float3 Blended = WN0 * W0 + WN1 * U + WN2 * V;
                SmoothN = (dot(Blended, Blended) > 1.0e-10) ? normalize(Blended) : GeomN;
                if (dot(GeomN, RayDir) > 0.0) { GeomN = -GeomN; SmoothN = -SmoothN; }
                if (dot(SmoothN, GeomN) < 0.0) SmoothN = GeomN;

                uint TriMat     = Attr.PackedMetaMat & 0xFFFFu;
                uint InstMat    = asuint(Inst.NormalToWorldRow2.w);
                MatSlot         = (TriMat != 0u) ? TriMat : InstMat;
                Hit             = true;
            }
        }
    }
    else if (VisMode == 2u)
    {
        // Legacy Flat GpuShadedTriangle96 VisBuffer (6 x float4 per tri)
        uint VisToken = PrimaryVisImg.Load(int3(Px, 0));
        if (VisToken > 0u)
        {
            uint   TriBase = (VisToken - 1u) * 6u;
            float4 C0Pad   = LegacyShadedTriangles[TriBase + 0u];
            float4 E01Pad  = LegacyShadedTriangles[TriBase + 1u];
            float4 E02Pad  = LegacyShadedTriangles[TriBase + 2u];
            float4 N0Pad   = LegacyShadedTriangles[TriBase + 3u];
            float4 N1Pad   = LegacyShadedTriangles[TriBase + 4u];
            float4 N2Slot  = LegacyShadedTriangles[TriBase + 5u];

            float3 WP0  = C0Pad.xyz;
            float3 E01  = E01Pad.xyz;
            float3 E02  = E02Pad.xyz;
            float3 PVec = cross(RayDir, E02);
            float  Det  = dot(E01, PVec);
            if (abs(Det) > 1.0e-11)
            {
                float  InvD = 1.0 / Det;
                float3 TVec = CamO - WP0;
                float  U    = saturate(dot(TVec, PVec) * InvD);
                float3 QVec = cross(TVec, E01);
                float  V    = saturate(dot(RayDir, QVec) * InvD);
                float  Sum  = U + V;
                if (Sum > 1.0) { U /= Sum; V /= Sum; }
                float  W0   = max(0.0, 1.0 - U - V);

                WorldPos   = WP0 + E01 * U + E02 * V;
                ForwardDep = dot(WorldPos - CamO, CamF);
                float3 RawCross = cross(E01, E02);
                GeomN   = (dot(RawCross, RawCross) > 1.0e-12) ? normalize(RawCross) : float3(0.0, 0.0, 1.0);
                float3 Blended = N0Pad.xyz * W0 + N1Pad.xyz * U + N2Slot.xyz * V;
                SmoothN = (dot(Blended, Blended) > 1.0e-10) ? normalize(Blended) : GeomN;
                if (dot(GeomN, RayDir) > 0.0) { GeomN = -GeomN; SmoothN = -SmoothN; }
                if (dot(SmoothN, GeomN) < 0.0) SmoothN = GeomN;

                // Exact UnpackTriangleMaterialSlot decoding: negative values encode non-shadow-casting slots
                float SignedMat = N2Slot.w;
                MatSlot = (SignedMat < 0.0) ? uint(-SignedMat - 0.5) : uint(SignedMat + 0.5);
                uint ClusterOrd = uint(max(0.0, E01Pad.w) + 0.5);
                InstIdx = ResolveLegacyInstanceIndex(ClusterOrd, uFrame.GridAndVisMeta.w);
                Hit     = true;
            }
        }
    }
    else
    {
        // VisMode == 0 : Direct CWBVH8 TLAS/BLAS Raycast
        SurfelRayHit RHit = TraceSurfelClosestHit(
            CwbvhNodes, CwbvhTris, CwbvhShading,
            TlasNodes, TlasInstances, TlasPrimIndices, uFrame.SceneMeta.x,
            Materials, uFrame.GridAndVisMeta.z,
            CamO, RayDir, max(0.01, uFrame.CamUpNearZ.w), FarZ, false);
        if (RHit.Hit)
        {
            Hit        = true;
            WorldPos   = RHit.WorldPos;
            SmoothN    = RHit.WorldNormal;
            GeomN      = RHit.GeomNormal;
            MatSlot    = RHit.MatSlot;
            InstIdx    = RHit.InstIdx;
            ForwardDep = dot(WorldPos - CamO, CamF);
        }
    }

    if (!Hit || ForwardDep <= 0.0)
    {
        OutGBufPosMat[Px]   = float4(0.0, 0.0, 0.0, 0.0);
        OutGBufNormDep[Px]  = float4(0.0, 0.0, 1.0, 1.0e6);
        OutGBufGeomNorm[Px] = float4(0.0, 0.0, 1.0, 1.0);
        return;
    }

    SurfelPbrMaterial Mat = UnpackSurfelMaterial(Materials, MatSlot, uFrame.GridAndVisMeta.z);
    uint PackedMeta = (MatSlot & 0xFFFFu) | ((InstIdx & 0xFFFFu) << 16u);
    OutGBufPosMat[Px]   = float4(WorldPos, asfloat(PackedMeta));
    OutGBufNormDep[Px]  = float4(SmoothN, ForwardDep);
    OutGBufGeomNorm[Px] = float4(GeomN, Mat.Roughness);
}
