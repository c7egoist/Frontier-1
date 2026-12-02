/*============================================================================================================================================
                                                        SURFELDIRECTLIGHTING.SLANG
============================================================================================================================================*/
// Pass 3: Single-Pass Deterministic 4-Tier Hybrid Direct Lighting (Zero ReSTIR-DI, Zero Reservoir Textures, Zero Light-Selection Noise)
//   Tier 0 — Directional Sun (Dedicated CWBVH8 shadow ray -> outSunVisRaw; analytical Sun BRDF applied crisp in Resolve)
//   Tier 1 — Near-Field Hero Local Lights (Top-4 deterministic IES / LTC Area / Hero Emissive Clusters with CWBVH8 shadow rays)
//   Tier 2 — Mid/Far IES Fixture Rigs (CubeGridPodAtlas baked RGBA32F octahedral tiles, continuous LOD 1..3, energy-conserving blend)
//   Tier 3 — Static Ambient Lights (StaticToroidalLightClipmap 2-cascade toroidal texture with CellError promotion; emissives in 3D Surfel GI)
//
// Low-End + High-End Zero-Loss GPU Architecture:
//   - Cooperative 8x8 tile world-AABB luminaire culling into a deterministic 128-bit groupshared mask (16 B).
//   - On-chip groupshared SRAM TLAS + CWBVH8 stacks (7.5 KB per 8x8 workgroup -> zero VRAM local-memory spills).
//   - Single-call-site luminaire evaluation + unified single-site shadow traversal across Tier 0 Sun (RayOrd=0)
//     plus Tier 1 Top-4 local lights (RayOrd=1..4) with FP16-packed scalar SSA Top-4 registers (zero Private arrays, fit in L1 I-cache).

#include "SurfelGiCommon.slang"

[[vk::binding(0, 0)]]  ConstantBuffer<GpuSurfelGiFrameUniforms>   uFrame;
[[vk::binding(1, 0)]]  SurfelAccelSlotType                        CwbvhNodes;
[[vk::binding(2, 0)]]  StructuredBuffer<float4>                   CwbvhTris;
[[vk::binding(3, 0)]]  StructuredBuffer<GpuCwbvhTlasNode32>       TlasNodes;
[[vk::binding(4, 0)]]  StructuredBuffer<GpuCwbvhTlasInstance128>  TlasInstances;
[[vk::binding(5, 0)]]  StructuredBuffer<uint>                     TlasPrimIndices;
[[vk::binding(6, 0)]]  StructuredBuffer<GpuSurfelMaterial80>      Materials;
[[vk::binding(7, 0)]]  StructuredBuffer<GpuSurfelLuminaire64>     Luminaires;
[[vk::binding(8, 0)]]  StructuredBuffer<uint>                     LuminaireTierMeta; // bits0..7=PodIdx (0xFF=none), bit8=BakedStatic, bits16..31=PromoteCm
[[vk::binding(9, 0)]]  StructuredBuffer<GpuSurfelLightPod96>      LightPods;
[[vk::binding(10, 0)]] StructuredBuffer<float>                    IesProfiles;
[[vk::binding(11, 0)]] StructuredBuffer<uint>                     sBlueNoise;
[[vk::binding(12, 0)]] Texture2D<float4>                          tGBufPosMat;
[[vk::binding(13, 0)]] Texture2D<float4>                          tGBufNormDep;
[[vk::binding(14, 0)]] Texture2D<float4>                          tGBufGeomNorm;
[[vk::binding(15, 0)]] Texture2D<float4>                          tPodAtlas;
[[vk::binding(16, 0)]] Texture2D<float4>                          tStaticFineIrr;
[[vk::binding(17, 0)]] Texture2D<float4>                          tStaticFineDir;
[[vk::binding(18, 0)]] Texture2D<float4>                          tStaticCoarseIrr;
[[vk::binding(19, 0)]] Texture2D<float4>                          tStaticCoarseDir;
[[vk::binding(20, 0)]] RWTexture2D<float4>                        outRawLocalDiff; // (LocalDiffIrr.rgb, AvgLocalPenumbraM)
[[vk::binding(21, 0)]] RWTexture2D<float4>                        outRawLocalSpec; // (LocalDirectSpec.rgb, LocalScalarVis)
[[vk::binding(22, 0)]] RWTexture2D<float4>                        outSunVisRaw;    // (SunVis, SunBlockerDistM, AvgLocalPenumbraM, TierPromotedShare)

static const uint kDirectTlasStackMax = 14u;
static const uint kDirectBlasStackMax = 16u;

groupshared uint   sTileBoundsU[6];
groupshared uint   sActiveLumMask[4];
groupshared float4 sTileRefPlane;
groupshared uint   sTileRayConsensus[3];
#ifndef FRONTIER_USE_HW_RAY_QUERY
groupshared uint   sShadowTlasStack[64][kDirectTlasStackMax];
groupshared uint   sShadowBlasStack[64][kDirectBlasStackMax];
#endif

uint DirectFloatToOrderedUint(float V)
{
    uint Bits = asuint(V);
    return ((Bits & 0x80000000u) != 0u) ? (~Bits) : (Bits ^ 0x80000000u);
}

float DirectOrderedUintToFloat(uint Ordered)
{
    uint Bits = ((Ordered & 0x80000000u) != 0u) ? (Ordered ^ 0x80000000u) : (~Ordered);
    return asfloat(Bits);
}

uint PackConservativeFixedEntry(float EntryT, uint NodeIdx)
{
    uint Q16 = min(65535u, uint(max(0.0, EntryT) * 1024.0));
    return (Q16 << 16u) | (NodeIdx & 0xFFFFu);
}

uint PackRgb9e5(float3 Rgb)
{
    float3 C    = clamp(Rgb, float3(0.0), float3(65408.0));
    float  MaxC = max(C.x, max(C.y, C.z));
    if (MaxC < 1.0e-7)
    {
        return 0u;
    }
    int   RawExp = int((asuint(MaxC) >> 23u) & 255u) - 127;
    int   Shared = clamp(RawExp + 16, 1, 31);
    float Scale  = asfloat(uint(127 - (Shared - 24)) << 23u);
    uint3 Mant   = min(uint3(511u), uint3(C * Scale + 0.5));
    return Mant.x | (Mant.y << 9u) | (Mant.z << 18u) | (uint(Shared) << 27u);
}

float3 UnpackRgb9e5(uint P)
{
    int Shared = int(P >> 27u);
    if (Shared == 0)
    {
        return float3(0.0);
    }
    float Scale = asfloat(uint(127 + (Shared - 24)) << 23u);
    return float3(
        float(P & 511u),
        float((P >> 9u) & 511u),
        float((P >> 18u) & 511u)) * Scale;
}

// Deterministic spatial-temporal low-discrepancy jitter (16-frame R2 with 64x64 STBN stratification)
float2 ComputeDeterministicShadowXi(uint2 Px, uint FrameIdx, uint RayOrdinal, bool LockDeterministicCenter, bool FastMotionCycle)
{
    if (LockDeterministicCenter)
    {
        return float2(0.5, 0.5);
    }
    uint CycleMask = FastMotionCycle ? 3u : 15u;
    uint Phase     = (FrameIdx & CycleMask) * 5u + (RayOrdinal & 7u);
    return SurfelSampleBlueNoise2D(sBlueNoise, Px, Phase);
}

// Single-site zero-spill shadow traversal backed by on-chip groupshared SRAM stacks
SurfelShadowHit TraceDirectShadowSharedSram(
    uint   GroupIdx,
    float3 Origin,
    float3 Dir,
    float  TMin,
    float  TMax,
    bool   HeroGlassMode)
{
#ifdef FRONTIER_USE_HW_RAY_QUERY
    return TraceSurfelShadowTransmittance(
        CwbvhNodes,
        CwbvhTris,
        TlasNodes,
        TlasInstances,
        TlasPrimIndices,
        uFrame.SceneMeta.x,
        Origin,
        Dir,
        TMin,
        TMax,
        HeroGlassMode);
#else
    SurfelShadowHit Out;
    Out.Transmittance = float3(1.0, 1.0, 1.0);
    Out.FirstBlockerT = -1.0;

    uint TlasNodeCount = uFrame.SceneMeta.x;
    if (TlasNodeCount == 0u || TMax <= TMin)
    {
        return Out;
    }

    float3 SafeWorldD   = select(abs(Dir) > float3(1.0e-10), Dir, float3(1.0e-10));
    float3 InvWorldD    = 1.0 / SafeWorldD;
    float  ClosestMaxT  = TMax;
    float3 GlassTrans   = float3(1.0, 1.0, 1.0);
    uint   GlassHits    = 0u;
    bool   HitOpaque    = false;

    int Sp = 0;
    sShadowTlasStack[GroupIdx][0] = PackConservativeFixedEntry(TMin, 0u);

    [loop]
    while (Sp >= 0)
    {
        uint  PackedEntry = sShadowTlasStack[GroupIdx][Sp];
        Sp -= 1;
        uint  NodeIdx     = PackedEntry & 0xFFFFu;
        float PruneMaxT   = HitOpaque ? min(ClosestMaxT, 0.40) : ClosestMaxT;
        if (NodeIdx >= TlasNodeCount)
        {
            continue;
        }
        if (HitOpaque && float(PackedEntry >> 16u) * (1.0 / 1024.0) >= PruneMaxT)
        {
            continue;
        }

        GpuCwbvhTlasNode32 TlasEntry = TlasNodes[NodeIdx];
        uint PrimCount = asuint(TlasEntry.BoundsMaxCount.w);
        uint LeftFirst = asuint(TlasEntry.BoundsMinLeftFirst.w);

        if (PrimCount == 0u)
        {
            uint  LeftIdx  = LeftFirst;
            uint  RightIdx = LeftFirst + 1u;
            float TL = 1.0e30, TR = 1.0e30;
            bool HitL = (LeftIdx < TlasNodeCount) &&
                CwbvhIntersectAabbSlab(Origin, InvWorldD, TlasNodes[LeftIdx].BoundsMinLeftFirst.xyz, TlasNodes[LeftIdx].BoundsMaxCount.xyz, TMin, PruneMaxT, TL);
            bool HitR = (RightIdx < TlasNodeCount) &&
                CwbvhIntersectAabbSlab(Origin, InvWorldD, TlasNodes[RightIdx].BoundsMinLeftFirst.xyz, TlasNodes[RightIdx].BoundsMaxCount.xyz, TMin, PruneMaxT, TR);

            if (HitL && HitR)
            {
                if (TL <= TR)
                {
                    if (Sp < int(kDirectTlasStackMax) - 2) { sShadowTlasStack[GroupIdx][++Sp] = PackConservativeFixedEntry(TR, RightIdx); }
                    if (Sp < int(kDirectTlasStackMax) - 1) { sShadowTlasStack[GroupIdx][++Sp] = PackConservativeFixedEntry(TL, LeftIdx);  }
                }
                else
                {
                    if (Sp < int(kDirectTlasStackMax) - 2) { sShadowTlasStack[GroupIdx][++Sp] = PackConservativeFixedEntry(TL, LeftIdx);  }
                    if (Sp < int(kDirectTlasStackMax) - 1) { sShadowTlasStack[GroupIdx][++Sp] = PackConservativeFixedEntry(TR, RightIdx); }
                }
            }
            else if (HitL && Sp < int(kDirectTlasStackMax) - 1) { sShadowTlasStack[GroupIdx][++Sp] = PackConservativeFixedEntry(TL, LeftIdx);  }
            else if (HitR && Sp < int(kDirectTlasStackMax) - 1) { sShadowTlasStack[GroupIdx][++Sp] = PackConservativeFixedEntry(TR, RightIdx); }
        }
        else
        {
            for (uint P = 0u; P < PrimCount; ++P)
            {
                uint InstSlot = TlasPrimIndices[LeftFirst + P];
                GpuCwbvhTlasInstance128 Inst = TlasInstances[InstSlot];
                uint InstanceBitmask = Inst.InstanceFlags.x;
                uint ShadowMask = HeroGlassMode
                    ? (kCwbvhInstanceFlagCastShadows | kCwbvhInstanceThinGlassShadowBit)
                    : kCwbvhInstanceFlagCastShadows;
                if ((InstanceBitmask & kCwbvhInstanceFlagVisible) == 0u || (InstanceBitmask & ShadowMask) == 0u)
                {
                    continue;
                }
                bool ForceGlass = HeroGlassMode && ((InstanceBitmask & kCwbvhInstanceThinGlassShadowBit) != 0u);
                if (HitOpaque && ForceGlass)
                {
                    continue;
                }

                float3 O = float3(
                    dot(Inst.WorldToLocalRow0.xyz, Origin) + Inst.WorldToLocalRow0.w,
                    dot(Inst.WorldToLocalRow1.xyz, Origin) + Inst.WorldToLocalRow1.w,
                    dot(Inst.WorldToLocalRow2.xyz, Origin) + Inst.WorldToLocalRow2.w);
                float3 D = float3(
                    dot(Inst.WorldToLocalRow0.xyz, Dir),
                    dot(Inst.WorldToLocalRow1.xyz, Dir),
                    dot(Inst.WorldToLocalRow2.xyz, Dir));

                uint   SectionStartIdx = Inst.BlasOffsets.x;
                uint   TriStartFloat4  = Inst.BlasOffsets.y;
                float  BlasMaxT        = HitOpaque ? min(ClosestMaxT, 0.40) : ClosestMaxT;
                float3 SafeD           = select(abs(D) > float3(1.0e-12), D, float3(1.0e-12));
                float3 RD              = 1.0 / SafeD;
                float3 RDs             = RD * 256.0;
                float3 NegOrigMulRd    = -O * RD;
                uint   OctInv4         = (7u - (((asuint(SafeD.x) >> 29u) & 4u) | ((asuint(SafeD.y) >> 30u) & 2u) | (asuint(SafeD.z) >> 31u))) * 0x01010101u;
                uint   SignMx          = 0u - (asuint(RD.x) >> 31u);
                uint   SignMy          = 0u - (asuint(RD.y) >> 31u);
                uint   SignMz          = 0u - (asuint(RD.z) >> 31u);
                float  InvDirLen       = rsqrt(max(1.0e-16, dot(SafeD, SafeD)));

                uint  StackPtr       = 0u;
                uint2 NGroup         = uint2(0u, 0x80000000u);
                uint2 TGroup         = uint2(0u, 0u);
                uint  EnclosingIndex = 0u;
                bool  BlasOpaqueHit  = false;
                uint  BlasSteps      = 0u;

                [loop]
                while (BlasSteps < 128u)
                {
                    ++BlasSteps;
                    if (NGroup.y > 0x00FFFFFFu)
                    {
                        uint IMask            = NGroup.y;
                        uint NestedBitIdx     = firstbithigh(NGroup.y);
                        uint NestedEntryStart = NGroup.x;
                        NGroup.y &= ~(1u << NestedBitIdx);
                        if (NGroup.y > 0x00FFFFFFu && StackPtr < kDirectBlasStackMax)
                        {
                            sShadowBlasStack[GroupIdx][StackPtr++] = (EnclosingIndex << 8u) | (NGroup.y >> 24u);
                        }
                        uint SlotIdx    = (NestedBitIdx - 24u) ^ (OctInv4 & 255u);
                        uint RelIdx     = countbits(IMask & ~(0xFFFFFFFFu << SlotIdx));
                        uint LocalEntry = NestedEntryStart + RelIdx;
                        uint GlobalAddr = (SectionStartIdx + LocalEntry) * 5u;

                        float4 N0 = CwbvhNodes[GlobalAddr + 0u];
                        float4 N1 = CwbvhNodes[GlobalAddr + 1u];
                        float4 N2 = CwbvhNodes[GlobalAddr + 2u];
                        float4 N3 = CwbvhNodes[GlobalAddr + 3u];
                        float4 N4 = CwbvhNodes[GlobalAddr + 4u];

                        uint E4        = asuint(N0.w);
                        EnclosingIndex = LocalEntry;
                        NGroup.x       = asuint(N1.x);
                        TGroup         = uint2(asuint(N1.y), 0u);

                        float3 IDir = float3(
                            asfloat((E4 & 255u) << 23u) * RDs.x,
                            asfloat(((E4 >> 8u) & 255u) << 23u) * RDs.y,
                            asfloat(((E4 >> 16u) & 255u) << 23u) * RDs.z);
                        float3 Orig = N0.xyz * RD + NegOrigMulRd - IDir;

                        uint U2x = asuint(N2.x), U3z = asuint(N3.z), Dx0 = (U2x ^ U3z) & SignMx;
                        uint U2z = asuint(N2.z), U4x = asuint(N4.x), Dy0 = (U2z ^ U4x) & SignMy;
                        uint U3x = asuint(N3.x), U4z = asuint(N4.z), Dz0 = (U3x ^ U4z) & SignMz;
                        uint HitMask = CwbvhChildHits4(
                            asuint(N1.z), OctInv4,
                            CwbvhUnpackQ8x4(U2x ^ Dx0), CwbvhUnpackQ8x4(U3z ^ Dx0),
                            CwbvhUnpackQ8x4(U2z ^ Dy0), CwbvhUnpackQ8x4(U4x ^ Dy0),
                            CwbvhUnpackQ8x4(U3x ^ Dz0), CwbvhUnpackQ8x4(U4z ^ Dz0),
                            IDir, Orig, BlasMaxT);
                        uint U2y = asuint(N2.y), U3w = asuint(N3.w), Dx1 = (U2y ^ U3w) & SignMx;
                        uint U2w = asuint(N2.w), U4y = asuint(N4.y), Dy1 = (U2w ^ U4y) & SignMy;
                        uint U3y = asuint(N3.y), U4w = asuint(N4.w), Dz1 = (U3y ^ U4w) & SignMz;
                        HitMask |= CwbvhChildHits4(
                            asuint(N1.w), OctInv4,
                            CwbvhUnpackQ8x4(U2y ^ Dx1), CwbvhUnpackQ8x4(U3w ^ Dx1),
                            CwbvhUnpackQ8x4(U2w ^ Dy1), CwbvhUnpackQ8x4(U4y ^ Dy1),
                            CwbvhUnpackQ8x4(U3y ^ Dz1), CwbvhUnpackQ8x4(U4w ^ Dz1),
                            IDir, Orig, BlasMaxT);

                        NGroup.y = (HitMask & 0xFF000000u) | (E4 >> 24u);
                        TGroup.y = HitMask & 0x00FFFFFFu;
                    }

                    while (TGroup.y != 0u)
                    {
                        uint TriBit  = firstbithigh(TGroup.y);
                        uint TriAddr = TriStartFloat4 + TGroup.x + TriBit * 3u;
                        TGroup.y &= ~(1u << TriBit);

                        float4 V0         = CwbvhTris[TriAddr + 2u];
                        uint   TaggedPrim = asuint(V0.w);
                        bool   IsOpaque   = !ForceGlass && ((TaggedPrim & kCwbvhOpaqueShadowBit) != 0u);
                        if ((!HeroGlassMode || HitOpaque) && !IsOpaque) continue;

                        float3 E1 = CwbvhTris[TriAddr + 0u].xyz;
                        float3 E2 = CwbvhTris[TriAddr + 1u].xyz;

                        float3 R = cross(D, E1);
                        float  A = dot(E2, R);
                        if (abs(A) <= 1.0e-11) continue;
                        float  F = 1.0 / A;
                        float3 S = O - V0.xyz;
                        float  U = F * dot(S, R);
                        if (U < 0.0 || U > 1.0) continue;
                        float3 Q = cross(S, E2);
                        float  V = F * dot(D, Q);
                        if (V < 0.0 || (U + V) > 1.0) continue;
                        float  T = F * dot(E1, Q);
                        if (T <= TMin || T >= BlasMaxT) continue;

                        if (IsOpaque)
                        {
                            BlasMaxT      = T;
                            BlasOpaqueHit = true;
                            break;
                        }
                        else if (GlassHits < 4u)
                        {
                            float3 TriN   = cross(E2, E1);
                            float  InvTri = rsqrt(max(1.0e-16, dot(TriN, TriN)));
                            float  CosI   = saturate(abs(dot(SafeD, TriN)) * InvDirLen * InvTri);
                            float  OneMC  = 1.0 - CosI;
                            float  Omc2   = OneMC * OneMC;
                            float  Fres   = 0.05 + 0.82 * (Omc2 * Omc2);
                            GlassTrans   *= float3(0.72, 0.77, 0.81) * (1.0 - Fres);
                            GlassHits    += 1u;
                        }
                    }

                    if (BlasOpaqueHit)
                    {
                        break;
                    }

                    if (NGroup.y <= 0x00FFFFFFu)
                    {
                        if (StackPtr == 0u) break;
                        uint Entry         = sShadowBlasStack[GroupIdx][--StackPtr];
                        EnclosingIndex     = Entry >> 8u;
                        uint EnclosingAddr = (SectionStartIdx + EnclosingIndex) * 5u;
                        NGroup.x = asuint(CwbvhNodes[EnclosingAddr + 1u].x);
                        NGroup.y = ((Entry & 255u) << 24u) | (asuint(CwbvhNodes[EnclosingAddr + 0u].w) >> 24u);
                    }
                }

                if (BlasOpaqueHit)
                {
                    ClosestMaxT = min(ClosestMaxT, BlasMaxT);
                    HitOpaque   = true;
                    if (!HeroGlassMode || ClosestMaxT <= 0.40)
                    {
                        Out.Transmittance = float3(0.0, 0.0, 0.0);
                        Out.FirstBlockerT = max(TMin, ClosestMaxT);
                        return Out;
                    }
                }
            }
        }
    }

    if (HitOpaque)
    {
        Out.Transmittance = float3(0.0, 0.0, 0.0);
        Out.FirstBlockerT = max(TMin, ClosestMaxT);
    }
    else if (GlassHits > 0u)
    {
        Out.Transmittance = GlassTrans;
    }
    return Out;
#endif
}

// Exact 3D G-Buffer contact-tube check: seals the 4-18 mm CWBVH normal-offset gap under tyres, tripod feet,
// or panel seams while rejecting unrelated foreground silhouettes via 3D ray-to-surface perpendicular distance.
float EvaluateScreenContactVisibility(
    float3 WorldPos,
    float3 GeomN,
    float  ViewZ,
    float3 RayDir,
    float  MaxRayDist,
    out float OutContactDistM)
{
    OutContactDistM = -1.0;
    if (dot(RayDir, GeomN) <= 0.16 || ViewZ <= 0.05 || ViewZ >= 24.0)
    {
        return 1.0;
    }

    float ContactRange = min(MaxRayDist, clamp(0.012 + ViewZ * 0.0022, 0.014, 0.026));
    if (ContactRange <= 0.005)
    {
        return 1.0;
    }

    uint2  Dims       = uFrame.ViewportAndFrame.xy;
    float2 DimsF      = float2(max(1u, Dims.x), max(1u, Dims.y));
    float2 InvDimsF   = 1.0 / DimsF;
    float  TanX       = uFrame.CamOriginTanX.w;
    float  TanY       = uFrame.CamRightTanY.w;
    float  InvTanX    = 1.0 / max(1.0e-5, TanX);
    float  InvTanY    = 1.0 / max(1.0e-5, TanY);
    float  PixelSizeW = max(0.004, (2.0 * ViewZ * TanY) / max(1.0, DimsF.y));
    float  MaxPerpR   = max(0.007, PixelSizeW * 1.15);
    float  MaxPerpRSq = MaxPerpR * MaxPerpR;
    float3 CamO       = uFrame.CamOriginTanX.xyz;
    float3 CamF       = uFrame.CamForwardFarZ.xyz;
    float3 CamR       = uFrame.CamRightTanY.xyz;
    float3 CamU       = uFrame.CamUpNearZ.xyz;
    float3 BaseOrig   = WorldPos + GeomN * max(0.0012, ViewZ * 0.0003);
    float3 BaseRel    = BaseOrig - CamO;
    float  BaseVz     = dot(BaseRel, CamF);
    float  StepVz     = dot(RayDir,  CamF);
    float  BaseRx     = dot(BaseRel, CamR) * InvTanX;
    float  StepRx     = dot(RayDir,  CamR) * InvTanX;
    float  BaseUy     = dot(BaseRel, CamU) * InvTanY;
    float  StepUy     = dot(RayDir,  CamU) * InvTanY;

    [loop]
    for (uint StepIdx = 0u; StepIdx < 4u; ++StepIdx)
    {
        float  FracT    = (float(StepIdx) + 0.5) * 0.25;
        float  StepDist = ContactRange * FracT;
        float  RayVz    = BaseVz + StepVz * StepDist;
        if (RayVz <= 1.0e-3) continue;

        float InvRayVz = 1.0 / RayVz;
        float NdcX     = (BaseRx + StepRx * StepDist) * InvRayVz;
        float NdcY     = (BaseUy + StepUy * StepDist) * InvRayVz;
        int2  SPx      = int2(floor(float2(NdcX * 0.5 + 0.5, 0.5 - NdcY * 0.5) * DimsF));
        if (SPx.x < 0 || SPx.y < 0 || SPx.x >= int(Dims.x) || SPx.y >= int(Dims.y)) continue;

        float SurfVz = tGBufNormDep.Load(int3(SPx, 0)).w;
        float Dz     = RayVz - SurfVz;
        if (Dz > 0.002 && Dz < ContactRange)
        {
            float2 SUv       = (float2(SPx) + 0.5) * InvDimsF;
            float  SNdcX     = SUv.x * 2.0 - 1.0;
            float  SNdcY     = 1.0 - SUv.y * 2.0;
            float3 SurfWorld = CamO + (CamF + CamR * (SNdcX * TanX) + CamU * (SNdcY * TanY)) * SurfVz;
            float3 ToSurf    = SurfWorld - BaseOrig;
            float  AlongRay  = dot(ToSurf, RayDir);
            if (AlongRay > 0.002 && AlongRay <= ContactRange && dot(SurfWorld - WorldPos, GeomN) > 0.0035)
            {
                float3 DiffP = SurfWorld - (BaseOrig + RayDir * AlongRay);
                if (dot(DiffP, DiffP) <= MaxPerpRSq)
                {
                    OutContactDistM = max(0.004, AlongRay);
                    return 0.12;
                }
            }
        }
    }
    return 1.0;
}

// Evaluates one baked Tier-2 Cube-Grid Pod (LOD 1 bimodal 2-pole or LOD 2/3 single octahedral tile read)
void EvaluateTier2BakedPod(
    GpuSurfelLightPod96 Pod,
    float3              WorldPos,
    float3              ShadeN,
    float3              ViewDir,
    SurfelPbrMaterial   Mat,
    float               PodWeight,
    out float3          OutDiff,
    out float3          OutSpec)
{
    OutDiff = float3(0.0);
    OutSpec = float3(0.0);

    float3 ToCenter = Pod.CenterAndDiameter.xyz - WorldPos;
    float  DistSq   = max(0.04, dot(ToCenter, ToCenter));
    float  InfR     = max(0.5, Pod.RadiusAndPromote.x);
    float  InfSq    = InfR * InfR;
    if (DistSq >= InfSq)
    {
        return;
    }

    float Dist    = sqrt(DistSq);
    float R2      = DistSq / InfSq;
    float W1      = saturate(1.0 - R2 * R2);
    float Win     = W1 * W1;
    bool  Bimodal = ((Pod.TilePack0.w & 1u) != 0u);

    float NearPromote = max(1.0, Pod.RadiusAndPromote.y);
    bool  UseBimodal  = Bimodal && (Dist < NearPromote * 2.2) && (Pod.TilePack1.y > 0u) && (Pod.TilePack1.w > 0u);

    if (UseBimodal)
    {
        [loop]
        for (uint P = 0u; P < 2u; ++P)
        {
            float4 AnchorRad = (P == 0u) ? Pod.Pole0AnchorAndRad : Pod.Pole1AnchorAndRad;
            uint   OrigPack  = (P == 0u) ? Pod.TilePack1.x : Pod.TilePack1.z;
            uint   TileRes   = (P == 0u) ? Pod.TilePack1.y : Pod.TilePack1.w;
            uint2  TileOrig  = uint2(OrigPack & 0xFFFFu, OrigPack >> 16u);

            float3 ToPole = AnchorRad.xyz - WorldPos;
            float  PDistSq = max(0.04, dot(ToPole, ToPole));
            float  InvPD   = rsqrt(PDistSq);
            float3 LDir    = ToPole * InvPD;
            float  NDotL   = max(0.0, dot(ShadeN, LDir));
            if (NDotL <= 0.0) continue;

            float3 Candela = SampleSurfelPodOctahedralTile(tPodAtlas, TileOrig, TileRes, -LDir);
            float3 Li      = Candela * (Win / PDistSq) * PodWeight;
            OutDiff += Li * NDotL;
            float  AngR = clamp(max(0.04, AnchorRad.w) * min(InvPD, 4.0), 0.015, 0.45);
            OutSpec += EvaluateSurfelKarisSpecular(ShadeN, ViewDir, LDir, Li, AngR, Mat);
        }
    }
    else
    {
        float  InvD    = 1.0 / Dist;
        float3 LDir    = ToCenter * InvD;
        float  NDotL   = max(0.0, dot(ShadeN, LDir));
        if (NDotL <= 0.0) return;

        bool   UseUltraFar = (Dist > NearPromote * 4.5) && ((Pod.TilePack0.y >> 16u) > 0u);
        uint   OrigPack    = UseUltraFar ? Pod.TilePack0.z : Pod.TilePack0.x;
        uint   TileRes     = UseUltraFar ? (Pod.TilePack0.y >> 16u) : (Pod.TilePack0.y & 0xFFFFu);
        uint2  TileOrig    = uint2(OrigPack & 0xFFFFu, OrigPack >> 16u);

        float3 Candela = SampleSurfelPodOctahedralTile(tPodAtlas, TileOrig, TileRes, -LDir);
        float3 Li      = Candela * (Win / DistSq) * PodWeight;
        OutDiff = Li * NDotL;
        float  AngR = clamp(max(0.06, Pod.RadiusAndPromote.z) * min(InvD, 3.0), 0.02, 0.50);
        OutSpec = EvaluateSurfelKarisSpecular(ShadeN, ViewDir, LDir, Li, AngR, Mat);
    }
}

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeEntry(uint3 Tid : SV_DispatchThreadID, uint GroupIdx : SV_GroupIndex)
{
    if (GroupIdx < 6u)
    {
        sTileBoundsU[GroupIdx] = (GroupIdx < 3u) ? 0xFFFFFFFFu : 0u;
    }
    if (GroupIdx < 4u)
    {
        sActiveLumMask[GroupIdx] = 0u;
    }
    GroupMemoryBarrierWithGroupSync();

    uint2  Dims     = uFrame.ViewportAndFrame.xy;
    bool   InBounds = (Tid.x < Dims.x) && (Tid.y < Dims.y);
    int2   Px       = int2(Tid.xy);
    float4 NormDep  = InBounds ? tGBufNormDep.Load(int3(Px, 0)) : float4(0.0, 0.0, 0.0, 0.0);
    bool   HasDepth = InBounds && (NormDep.w > 0.0) && (NormDep.w < 1.0e5);

    float4            PosMat  = HasDepth ? tGBufPosMat.Load(int3(Px, 0)) : float4(0.0, 0.0, 0.0, 0.0);
    uint              MatSlot = asuint(PosMat.w) & 0xFFFFu;
    SurfelPbrMaterial Mat     = HasDepth ? UnpackSurfelMaterial(Materials, MatSlot, uFrame.GridAndVisMeta.z) : (SurfelPbrMaterial)0;
    bool              ValidSurface = HasDepth && ((Mat.Flags & kSurfelMatFlagSkyDome) == 0u);

    if (ValidSurface)
    {
        uint Ox = DirectFloatToOrderedUint(PosMat.x);
        uint Oy = DirectFloatToOrderedUint(PosMat.y);
        uint Oz = DirectFloatToOrderedUint(PosMat.z);
        uint Prev;
        InterlockedMin(sTileBoundsU[0], Ox, Prev);
        InterlockedMin(sTileBoundsU[1], Oy, Prev);
        InterlockedMin(sTileBoundsU[2], Oz, Prev);
        InterlockedMax(sTileBoundsU[3], Ox, Prev);
        InterlockedMax(sTileBoundsU[4], Oy, Prev);
        InterlockedMax(sTileBoundsU[5], Oz, Prev);
    }
    GroupMemoryBarrierWithGroupSync();

    // Uniform fast exit when an entire 8x8 tile hits background sky
    if (sTileBoundsU[0] == 0xFFFFFFFFu)
    {
        if (InBounds)
        {
            outRawLocalDiff[Px] = float4(0.0, 0.0, 0.0, 0.0);
            outRawLocalSpec[Px] = float4(0.0, 0.0, 0.0, 1.0);
            outSunVisRaw[Px]    = float4(1.0, 0.0, 0.0, 0.0);
        }
        return;
    }

    uint PackedMeta          = asuint(uFrame.SunIrradianceAndMode.w);
    uint DirectMode          = PackedMeta & 3u;           // 0=HybridFourTier, 1=ExactDirectAll, 2=SunAndAnalytical
    uint ActivePodCount      = (PackedMeta >> 4u) & 0xFFu;
    bool StaticClipmapActive = ((PackedMeta & (1u << 12u)) != 0u) && (DirectMode != 1u);
    bool SunEnabled          = ((PackedMeta & (1u << 13u)) != 0u);
    bool EnablePodTier       = (ActivePodCount > 0u) && (DirectMode != 1u);
    bool TraceLocalShadows   = (DirectMode != 2u);
    uint LocalRayBudget      = clamp((PackedMeta >> 16u) & 0xFu, 1u, 4u);
    uint LumCount            = uFrame.SceneMeta.y;

    // Cooperative 8x8 tile world-AABB luminaire cull into deterministic 128-bit groupshared mask
    float3 TileMin = float3(
        DirectOrderedUintToFloat(sTileBoundsU[0]),
        DirectOrderedUintToFloat(sTileBoundsU[1]),
        DirectOrderedUintToFloat(sTileBoundsU[2]));
    float3 TileMax = float3(
        DirectOrderedUintToFloat(sTileBoundsU[3]),
        DirectOrderedUintToFloat(sTileBoundsU[4]),
        DirectOrderedUintToFloat(sTileBoundsU[5]));
    float3 TileCenter     = 0.5 * (TileMin + TileMax);
    float  TileRadius     = length(TileMax - TileCenter);
    uint   MaskedLumLimit = min(LumCount, 128u);

    for (uint Li = GroupIdx; Li < MaskedLumLimit; Li += 64u)
    {
        GpuSurfelLuminaire64 Lum = Luminaires[Li];
        uint Cat = uint(Lum.CenterAndCategory.w + 0.5);
        if (Cat == 3u) continue; // Directional Sun handled in RayOrd=0

        uint TierMeta = LuminaireTierMeta[Li];
        uint PodIdx   = TierMeta & 0xFFu;
        if (EnablePodTier && PodIdx < ActivePodCount)
        {
            GpuSurfelLightPod96 Pod = LightPods[PodIdx];
            float PromoteRad = max(1.0, Pod.RadiusAndPromote.y);
            if (length(Pod.CenterAndDiameter.xyz - TileCenter) - TileRadius >= PromoteRad * 1.15)
            {
                continue;
            }
        }

        bool Reachable = true;
        if (Cat == 0u) // AreaQuad
        {
            float  QuadArea  = 4.0 * Lum.AxisUAndParamU.w * Lum.AxisVAndParamV.w;
            float  PeakRad   = max(Lum.RadianceAndExtra.x, max(Lum.RadianceAndExtra.y, Lum.RadianceAndExtra.z));
            float  QuadReach = clamp(sqrt(PeakRad * QuadArea * 500.0), 3.0, 64.0);
            float3 ClampedP  = clamp(Lum.CenterAndCategory.xyz, TileMin, TileMax);
            float3 DeltaP    = Lum.CenterAndCategory.xyz - ClampedP;
            Reachable        = (dot(DeltaP, DeltaP) < QuadReach * QuadReach);
            if (Reachable && Lum.RadianceAndExtra.w < 0.5)
            {
                float3 EmitN      = normalize(cross(Lum.AxisUAndParamU.xyz, Lum.AxisVAndParamV.xyz));
                float3 BestCorner = select(EmitN >= float3(0.0), TileMax, TileMin);
                if (dot(BestCorner - Lum.CenterAndCategory.xyz, EmitN) <= 0.0)
                {
                    Reachable = false;
                }
            }
        }
        else if (Cat == 2u) // Cylindrical Tube
        {
            float  HalfLen  = length(Lum.AxisUAndParamU.xyz);
            float  Reach    = max(0.5, Lum.AxisVAndParamV.w) + HalfLen;
            float3 ClampedP = clamp(Lum.CenterAndCategory.xyz, TileMin, TileMax);
            float3 DeltaP   = Lum.CenterAndCategory.xyz - ClampedP;
            Reachable       = (dot(DeltaP, DeltaP) < Reach * Reach);
        }
        else // Photometric IES (Cat==1) or Point (Cat==4)
        {
            float  Range    = max(0.5, Lum.AxisVAndParamV.w);
            float3 ClampedP = clamp(Lum.CenterAndCategory.xyz, TileMin, TileMax);
            float3 DeltaP   = Lum.CenterAndCategory.xyz - ClampedP;
            Reachable       = (dot(DeltaP, DeltaP) < Range * Range);
        }

        if (Reachable)
        {
            uint PrevMask;
            InterlockedOr(sActiveLumMask[Li >> 5u], 1u << (Li & 31u), PrevMask);
        }
    }

    float3 GeomN = ValidSurface ? normalize(tGBufGeomNorm.Load(int3(Px, 0)).xyz) : float3(0.0, 0.0, 1.0);
    if (GroupIdx == 0u)
    {
        sTileRefPlane        = float4(GeomN, dot(GeomN, TileCenter));
        sTileRayConsensus[0] = (InBounds && ValidSurface) ? 0u : 1u;
    }
    GroupMemoryBarrierWithGroupSync();

    if (!InBounds || !ValidSurface ||
        dot(GeomN, sTileRefPlane.xyz) < 0.965 ||
        abs(dot(PosMat.xyz, sTileRefPlane.xyz) - sTileRefPlane.w) > 0.055)
    {
        uint PrevSmooth;
        InterlockedOr(sTileRayConsensus[0], 1u, PrevSmooth);
    }
    GroupMemoryBarrierWithGroupSync();

    if (!InBounds)
    {
        return;
    }
    if (!ValidSurface)
    {
        outRawLocalDiff[Px] = float4(0.0, 0.0, 0.0, 0.0);
        outRawLocalSpec[Px] = float4(0.0, 0.0, 0.0, 1.0);
        outSunVisRaw[Px]    = float4(1.0, 0.0, 0.0, 0.0);
        return;
    }

    bool   TilePlanarSmooth = (DirectMode == 0u) && (sTileRayConsensus[0] == 0u);
    float3 WorldPos = PosMat.xyz;
    float3 ShadeN   = normalize(NormDep.xyz);
    float3 ViewDir  = normalize(uFrame.CamOriginTanX.xyz - WorldPos);

    uint   FrameIdx      = uFrame.ViewportAndFrame.z;
    uint   FlagsMask     = uint(uFrame.SkyGroundAndFlags.w + 0.5);
    bool   LightsChanged = ((FlagsMask & 128u)  != 0u);
    bool   SunMoved      = ((FlagsMask & 2048u) != 0u);
    bool   GeomMoved     = ((FlagsMask & 256u)  != 0u);
    bool   ShadowSettle  = ((FlagsMask & 4096u) != 0u);
    bool   MotionActive  = GeomMoved || LightsChanged || ShadowSettle;
    float  SoftnessScale = clamp(uFrame.QualityKnobs.y, 0.1, 2.5);
    float3 ShadowOrig    = WorldPos + GeomN * clamp(0.0025 + NormDep.w * 0.0005, 0.002, 0.015);

    //==================================================================================================================
    // TIER 3 PRE-SAMPLE: STATIC TOROIDAL LIGHT CLIPMAP (Error-Guided Promotion Gate)
    //==================================================================================================================
    float3 StaticClipDiff  = float3(0.0);
    float3 StaticClipSpec  = float3(0.0);
    float  StaticCellError = 0.0;
    float  StaticPromoteW  = 1.0;
    if (StaticClipmapActive)
    {
        SampleSurfelStaticClipmapZUp(
            tStaticFineIrr, tStaticFineDir, tStaticCoarseIrr, tStaticCoarseDir,
            uFrame, WorldPos, ShadeN, ViewDir, Mat,
            StaticClipDiff, StaticClipSpec, StaticCellError);
        float ErrGate  = max(0.02, uFrame.ClipmapCoarseAndGate.w);
        StaticPromoteW = smoothstep(ErrGate * 0.65, ErrGate * 1.45, StaticCellError);
    }

    //==================================================================================================================
    // TIER 1 CANDIDATE RANKING: Single Luminaire Call Site + RGB9E5-Packed Scalar SSA Top-4 Registers
    //==================================================================================================================
    uint   TopIdx0 = 0xFFFFFFFFu, TopIdx1 = 0xFFFFFFFFu, TopIdx2 = 0xFFFFFFFFu, TopIdx3 = 0xFFFFFFFFu;
    float  TopImp0 = 0.0,         TopImp1 = 0.0,         TopImp2 = 0.0,         TopImp3 = 0.0;
    uint   TopD0   = 0u,          TopD1   = 0u,          TopD2   = 0u,          TopD3   = 0u;
    uint   TopS0   = 0u,          TopS1   = 0u,          TopS2   = 0u,          TopS3   = 0u;
    float3 ResidualDiff = float3(0.0);
    float3 ResidualSpec = float3(0.0);
    bool   EvalSpecLobe = (Mat.SpecWeight > 0.01) || (Mat.Metalness > 0.01) || (Mat.CoatWeight > 0.01);

    uint ActiveMaskWords = (MaskedLumLimit + 31u) >> 5u;
    uint WordIdx = 0u;
    uint CurMask = (ActiveMaskWords > 0u) ? sActiveLumMask[0] : 0u;
    uint TailLi  = 128u;

    [loop]
    while (true)
    {
        uint Li = 0xFFFFFFFFu;
        while (WordIdx < ActiveMaskWords && CurMask == 0u)
        {
            ++WordIdx;
            CurMask = (WordIdx < ActiveMaskWords) ? sActiveLumMask[WordIdx] : 0u;
        }
        if (WordIdx < ActiveMaskWords)
        {
            uint Bit = firstbitlow(CurMask);
            CurMask &= (CurMask - 1u);
            Li = (WordIdx << 5u) + Bit;
        }
        else if (TailLi < LumCount)
        {
            Li = TailLi++;
        }
        else
        {
            break;
        }

        GpuSurfelLuminaire64 Lum = Luminaires[Li];
        uint Cat = uint(Lum.CenterAndCategory.w + 0.5);
        if (Cat == 3u) continue;

        uint  TierMeta  = LuminaireTierMeta[Li];
        uint  PodIdx    = TierMeta & 0xFFu;
        bool  IsStatic  = ((TierMeta & 0x100u) != 0u);
        float NearScale = 1.0;

        if (EnablePodTier && PodIdx < ActivePodCount)
        {
            GpuSurfelLightPod96 Pod = LightPods[PodIdx];
            float DistToPod  = length(Pod.CenterAndDiameter.xyz - WorldPos);
            float PromoteRad = max(1.0, Pod.RadiusAndPromote.y);
            NearScale = 1.0 - smoothstep(PromoteRad * 0.85, PromoteRad * 1.15, DistToPod);
            if (NearScale <= 0.001) continue;
        }
        else if (StaticClipmapActive && IsStatic)
        {
            float PromoteM  = max(1.5, float(TierMeta >> 16u) * 0.01);
            float DistL     = length(Lum.CenterAndCategory.xyz - WorldPos);
            float DistNearW = 1.0 - smoothstep(PromoteM * 0.85, PromoteM * 1.15, DistL);
            NearScale = max(StaticPromoteW, DistNearW);
            if (NearScale <= 0.001) continue;
        }

        SurfelDirectEvalPair Ev = EvaluateSurfelLuminaireUnoccluded(
            Lum, IesProfiles, uFrame.SceneMeta.w, WorldPos, ShadeN, ViewDir, Mat, EvalSpecLobe);
        float ImpW = Ev.Importance * NearScale;
        if (ImpW <= 1.0e-5) continue;

        if (ImpW > TopImp3)
        {
            if (TopIdx3 != 0xFFFFFFFFu)
            {
                ResidualDiff += UnpackRgb9e5(TopD3);
                ResidualSpec += UnpackRgb9e5(TopS3);
            }
            uint PackedD = PackRgb9e5(Ev.DiffuseIrradiance * NearScale);
            uint PackedS = PackRgb9e5(Ev.SpecularRadiance  * NearScale);
            if (ImpW > TopImp0)
            {
                TopIdx3 = TopIdx2; TopImp3 = TopImp2; TopD3 = TopD2; TopS3 = TopS2;
                TopIdx2 = TopIdx1; TopImp2 = TopImp1; TopD2 = TopD1; TopS2 = TopS1;
                TopIdx1 = TopIdx0; TopImp1 = TopImp0; TopD1 = TopD0; TopS1 = TopS0;
                TopIdx0 = Li;      TopImp0 = ImpW;    TopD0 = PackedD; TopS0 = PackedS;
            }
            else if (ImpW > TopImp1)
            {
                TopIdx3 = TopIdx2; TopImp3 = TopImp2; TopD3 = TopD2; TopS3 = TopS2;
                TopIdx2 = TopIdx1; TopImp2 = TopImp1; TopD2 = TopD1; TopS2 = TopS1;
                TopIdx1 = Li;      TopImp1 = ImpW;    TopD1 = PackedD; TopS1 = PackedS;
            }
            else if (ImpW > TopImp2)
            {
                TopIdx3 = TopIdx2; TopImp3 = TopImp2; TopD3 = TopD2; TopS3 = TopS2;
                TopIdx2 = Li;      TopImp2 = ImpW;    TopD2 = PackedD; TopS2 = PackedS;
            }
            else
            {
                TopIdx3 = Li;      TopImp3 = ImpW;    TopD3 = PackedD; TopS3 = PackedS;
            }
        }
        else
        {
            ResidualDiff += Ev.DiffuseIrradiance * NearScale;
            ResidualSpec += Ev.SpecularRadiance  * NearScale;
        }
    }

    //==================================================================================================================
    // UNIFIED SINGLE-SITE SHADOW RAY LOOP: RayOrd=0 (Tier 0 Sun), RayOrd=1..4 (Tier 1 Top-4 Local Lights)
    //==================================================================================================================
    float  SunVisRaw         = 1.0;
    float  SunBlockerDistM   = 0.0;
    float3 ShadowedLocalDiff = float3(0.0);
    float3 ShadowedLocalSpec = float3(0.0);
    float  UnoccludedLumaSum = 0.0;
    float  ShadowedLumaSum   = 0.0;
    float  PenumbraWidthSum  = 0.0;
    float  BlockerWeightSum  = 0.0;
    float  VisibleDirectLuma = 0.0;
    float3 KeyVis            = float3(1.0);
    float3 SunDirNorm        = SunEnabled ? normalize(uFrame.SunDirAndRadius.xyz) : float3(0.0, 0.0, 1.0);

    bool LeaderLane = ((Tid.x & 1u) == 0u) && ((Tid.y & 1u) == 0u);
    uint PhaseLimit = TilePlanarSmooth ? 2u : 1u;

    [loop]
    for (uint RayOrd = 0u; RayOrd < 5u; ++RayOrd)
    {
        bool IsSunRay = (RayOrd == 0u);
        if (IsSunRay && !SunEnabled)
        {
            continue;
        }

        uint   Slot         = RayOrd - 1u;
        uint   Li           = 0xFFFFFFFFu;
        float  SlotImp      = 0.0;
        float3 RayDir       = SunDirNorm;
        float  RayMaxT      = 250.0;
        float  SourceRadius = 0.0;
        bool   HeroGlass    = false;
        bool   DoTrace      = false;
        bool   ActiveSlot   = true;
        float3 Vis          = float3(1.0);

        if (IsSunRay)
        {
            if (dot(SunDirNorm, GeomN) <= -0.02 || dot(SunDirNorm, ShadeN) <= 0.0)
            {
                SunVisRaw       = 0.0;
                SunBlockerDistM = 0.02;
                ActiveSlot      = false;
            }
            else
            {
                bool   LockSunCenter = SunMoved || GeomMoved || ShadowSettle;
                float2 XiSun         = ComputeDeterministicShadowXi(Tid.xy, FrameIdx, 0u, LockSunCenter, false);
                float  AngR          = clamp(uFrame.SunDirAndRadius.w * SoftnessScale, 0.004, 0.25);
                if (!LockSunCenter && AngR > 0.005)
                {
                    float3 T, B;
                    SurfelBuildOrthonormalBasis(SunDirNorm, T, B);
                    float R   = sqrt(XiSun.x) * AngR;
                    float Phi = kSurfelTau * XiSun.y;
                    RayDir    = normalize(SunDirNorm + (T * cos(Phi) + B * sin(Phi)) * R);
                }
                HeroGlass = true;
                DoTrace   = true;
            }
        }
        else
        {
            Li      = (Slot == 0u) ? TopIdx0 : ((Slot == 1u) ? TopIdx1 : ((Slot == 2u) ? TopIdx2 : TopIdx3));
            SlotImp = (Slot == 0u) ? TopImp0 : ((Slot == 1u) ? TopImp1 : ((Slot == 2u) ? TopImp2 : TopImp3));
            if (Li == 0xFFFFFFFFu)
            {
                ActiveSlot = false;
            }
            else
            {
                float PerceptualFloor = max((DirectMode == 0u) ? 4.0e-4 : 1.0e-6, VisibleDirectLuma * 0.010);
                bool  ShouldTrace     = TraceLocalShadows &&
                                        (Slot < LocalRayBudget) &&
                                        (SlotImp > PerceptualFloor) &&
                                        (Slot == 0u || SlotImp > TopImp0 * 0.04);
                if (ShouldTrace)
                {
                    GpuSurfelLuminaire64 LumS = Luminaires[Li];
                    float2 Xi = ComputeDeterministicShadowXi(Tid.xy, FrameIdx, Slot + 1u, false, MotionActive);
                    SurfelEmitterSample Sp = SampleSurfelLuminaireShadowRay(LumS, ShadowOrig, Xi, SoftnessScale);
                    RayDir       = Sp.RayDir;
                    RayMaxT      = Sp.RayDist;
                    SourceRadius = Sp.SourceRadius;
                    HeroGlass    = (Slot == 0u);
                    if (dot(RayDir, GeomN) <= -0.08)
                    {
                        Vis = float3(0.0);
                        if (Slot == 0u) KeyVis = Vis;
                    }
                    else
                    {
                        DoTrace = true;
                    }
                }
                else if (TraceLocalShadows && Slot > 0u)
                {
                    Vis = lerp(float3(0.35), float3(1.0), KeyVis);
                }
            }
        }

        float BlockerT           = -1.0;
        bool  TracedSlot         = DoTrace;
        bool  UniformSlotTraced  = IsSunRay ? SunEnabled : (TraceLocalShadows && (Slot < LocalRayBudget));
        if (UniformSlotTraced)
        {
            uint RayKey = IsSunRay ? 0xFFFEu : Li;
            if (TilePlanarSmooth)
            {
                if (GroupIdx == 0u)
                {
                    sTileRayConsensus[1] = 0u;
                    sTileRayConsensus[2] = RayKey;
                }
                GroupMemoryBarrierWithGroupSync();
            }

            [loop]
            for (uint PhaseIdx = 0u; PhaseIdx < PhaseLimit; ++PhaseIdx)
            {
                bool ExecutePhase = !TilePlanarSmooth || ((PhaseIdx == 0u) ? LeaderLane : !LeaderLane);
                if (ExecutePhase && TilePlanarSmooth && PhaseIdx == 1u)
                {
                    uint ConsensusBits = sTileRayConsensus[1];
                    if (DoTrace && RayKey == sTileRayConsensus[2])
                    {
                        if (ConsensusBits == 1u)
                        {
                            Vis      = float3(1.0);
                            BlockerT = -1.0;
                            DoTrace  = false;
                        }
                        else if (ConsensusBits == 2u)
                        {
                            Vis      = float3(0.0);
                            BlockerT = max(0.25, RayMaxT * 0.35);
                            DoTrace  = false;
                        }
                    }
                }

                if (ExecutePhase && DoTrace)
                {
                    SurfelShadowHit Tr = TraceDirectShadowSharedSram(GroupIdx, ShadowOrig, RayDir, 0.004, RayMaxT, HeroGlass);
                    Vis      = Tr.Transmittance;
                    BlockerT = Tr.FirstBlockerT;
                    if (HeroGlass && BlockerT < 0.0 && max(Vis.x, max(Vis.y, Vis.z)) > 0.05)
                    {
                        float ContactT = -1.0;
                        float ContactV = EvaluateScreenContactVisibility(WorldPos, GeomN, NormDep.w, RayDir, RayMaxT, ContactT);
                        if (ContactV < 0.5)
                        {
                            Vis      *= ContactV;
                            BlockerT  = ContactT;
                        }
                    }
                }

                if (TilePlanarSmooth && PhaseIdx == 0u)
                {
                    if (LeaderLane)
                    {
                        uint VoteBit = 4u;
                        if (DoTrace && RayKey == sTileRayConsensus[2])
                        {
                            float MinVis = min(Vis.x, min(Vis.y, Vis.z));
                            float MaxVis = max(Vis.x, max(Vis.y, Vis.z));
                            if (BlockerT < 0.0 && MinVis > 0.999)
                            {
                                VoteBit = 1u;
                            }
                            else if (MaxVis < 0.001 && BlockerT > max(0.10, SourceRadius * 1.5))
                            {
                                VoteBit = 2u;
                            }
                        }
                        uint PrevVote;
                        InterlockedOr(sTileRayConsensus[1], VoteBit, PrevVote);
                    }
                    GroupMemoryBarrierWithGroupSync();
                }
            }
        }

        if (ActiveSlot)
        {
            if (IsSunRay)
            {
                SunVisRaw       = dot(Vis, float3(0.2126, 0.7152, 0.0722));
                SunBlockerDistM = (BlockerT >= 0.0)
                    ? (TracedSlot && BlockerT <= 0.03 ? clamp(BlockerT, 0.006, 0.03) : clamp(BlockerT, 0.01, 64.0))
                    : 0.0;
                float SunLuma = max(0.0, dot(ShadeN, SunDirNorm)) * dot(uFrame.SunIrradianceAndMode.xyz, float3(0.2126, 0.7152, 0.0722));
                VisibleDirectLuma += SunVisRaw * SunLuma;
            }
            else
            {
                if (TracedSlot)
                {
                    if (Slot == 0u) KeyVis = Vis;
                    if (BlockerT >= 0.0)
                    {
                        float RecvToBlocker = clamp(BlockerT, 0.005, RayMaxT);
                        float LightToBlock  = max(0.08, RayMaxT - RecvToBlocker);
                        float Wp = clamp((RecvToBlocker / LightToBlock) * SourceRadius * 1.15, 0.002, 1.5);
                        PenumbraWidthSum += Wp * SlotImp;
                        BlockerWeightSum += SlotImp;
                    }
                }

                uint   SlotD  = (Slot == 0u) ? TopD0 : ((Slot == 1u) ? TopD1 : ((Slot == 2u) ? TopD2 : TopD3));
                uint   SlotS  = (Slot == 0u) ? TopS0 : ((Slot == 1u) ? TopS1 : ((Slot == 2u) ? TopS2 : TopS3));
                float3 DiffW  = UnpackRgb9e5(SlotD);
                float3 SpecW  = UnpackRgb9e5(SlotS);
                float3 D      = DiffW * Vis;
                float3 S      = SpecW * Vis;
                ShadowedLocalDiff += D;
                ShadowedLocalSpec += S;
                float DLuma = dot(D, float3(0.2126, 0.7152, 0.0722));
                UnoccludedLumaSum += dot(DiffW, float3(0.2126, 0.7152, 0.0722));
                ShadowedLumaSum   += DLuma;
                VisibleDirectLuma += DLuma + dot(S, float3(0.2126, 0.7152, 0.0722));
            }
        }
    }

    float LocalScalarVis = (UnoccludedLumaSum > 1.0e-4) ? saturate(ShadowedLumaSum / max(1.0e-4, UnoccludedLumaSum)) : 1.0;
    float ResidScale     = lerp(0.30, 1.0, LocalScalarVis);
    ShadowedLocalDiff += ResidualDiff * ResidScale;
    ShadowedLocalSpec += ResidualSpec * ResidScale;

    float Tier1ShadowedLuma = dot(ShadowedLocalDiff, float3(0.2126, 0.7152, 0.0722));
    float PromotedLuma      = 0.0;

    //==================================================================================================================
    // TIER 2: MID/FAR BAKED OCTAHEDRAL LIGHT PODS (CubeGridPodAtlas — 1-2 Bleed-Free Texture Loads)
    //==================================================================================================================
    if (EnablePodTier)
    {
        for (uint Pi = 0u; Pi < ActivePodCount; ++Pi)
        {
            GpuSurfelLightPod96 Pod = LightPods[Pi];
            float DistToPod  = length(Pod.CenterAndDiameter.xyz - WorldPos);
            float PromoteRad = max(1.0, Pod.RadiusAndPromote.y);
            if (DistToPod >= Pod.RadiusAndPromote.x) continue;

            float PodWeight = smoothstep(PromoteRad * 0.85, PromoteRad * 1.15, DistToPod);
            if (PodWeight <= 0.001) continue;

            float3 PodDiff, PodSpec;
            EvaluateTier2BakedPod(Pod, WorldPos, ShadeN, ViewDir, Mat, PodWeight, PodDiff, PodSpec);
            ShadowedLocalDiff += PodDiff;
            ShadowedLocalSpec += PodSpec;
            PromotedLuma      += dot(PodDiff, float3(0.2126, 0.7152, 0.0722));
        }
    }

    //==================================================================================================================
    // TIER 3: STATIC 2-CASCADE TOROIDAL LIGHT CLIPMAP (Energy-Conserving 1 - StaticPromoteW Blend)
    //==================================================================================================================
    if (StaticClipmapActive && (1.0 - StaticPromoteW) > 0.001)
    {
        float ClipW = 1.0 - StaticPromoteW;
        ShadowedLocalDiff += StaticClipDiff * ClipW;
        ShadowedLocalSpec += StaticClipSpec * ClipW;
        PromotedLuma      += dot(StaticClipDiff * ClipW, float3(0.2126, 0.7152, 0.0722));
    }

    float AvgWorldPenumbra  = (BlockerWeightSum > 1.0e-5) ? (PenumbraWidthSum / BlockerWeightSum) : 0.0;
    float TotalLocalLuma    = Tier1ShadowedLuma + PromotedLuma;
    float TierPromotedShare = (TotalLocalLuma > 1.0e-5) ? saturate(PromotedLuma / TotalLocalLuma) : 0.0;

    outRawLocalDiff[Px] = float4(min(ShadowedLocalDiff, float3(64.0)), AvgWorldPenumbra);
    outRawLocalSpec[Px] = float4(min(ShadowedLocalSpec, float3(64.0)), LocalScalarVis);
    outSunVisRaw[Px]    = float4(saturate(SunVisRaw), SunBlockerDistM, AvgWorldPenumbra, TierPromotedShare);
}
