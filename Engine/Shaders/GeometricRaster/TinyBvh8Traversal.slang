/*============================================================================================================================================
                                                        TINYBVH8TRAVERSAL.SLANG
============================================================================================================================================*/
// 🧩 Native Slang two-level TLAS + 8-wide quantized CWBVH8 traversal (tinybvh Ylitie-Karras-Laine 2017) with split 48 B / 64 B triangle streams

#ifndef FRONTIER_TINYBVH8_TRAVERSAL_SLANG
#define FRONTIER_TINYBVH8_TRAVERSAL_SLANG

static const uint kCwbvhInstanceFlagVisible          = 1u << 0u;
static const uint kCwbvhInstanceFlagCastShadows      = 1u << 1u;
static const uint kCwbvhInstanceFlagOverrideMaterial = 1u << 2u;
static const uint kCwbvhInstanceThinGlassShadowBit   = 1u << 3u;
static const uint kCwbvhOpaqueShadowBit              = 1u << 31u;

struct GpuCwbvhTriShading64
{
    float4 Normal0AndMeta;      // xyz = Local smooth Normal0, w = asfloat(MetaWord)
    float4 Normal1AndUvA;       // xyz = Local smooth Normal1, w = asfloat(UvWordA)
    float4 Normal2AndUvB;       // xyz = Local smooth Normal2, w = asfloat(UvWordB)
    uint4  MaterialClusterPack; // x = MaterialSlot|(OpaqueBit<<16), y = LocalClusterOrd, z = PackedGeomN, w = asuint(SelfErr)
};

struct GpuCwbvhTlasNode32
{
    float4 BoundsMinLeftFirst;  // xyz = World AABB min, w = asfloat(LeftChildOrFirstPrim)
    float4 BoundsMaxCount;      // xyz = World AABB max, w = asfloat(PrimCount: 0 => internal, >0 => leaf)
};

struct GpuCwbvhTlasInstance128
{
    float4 WorldToLocalRow0;
    float4 WorldToLocalRow1;
    float4 WorldToLocalRow2;
    float4 LocalToWorldRow0;
    float4 LocalToWorldRow1;
    float4 LocalToWorldRow2;
    uint4  BlasOffsets;         // x = NodeBaseIndex (in 80 B nodes), y = TriBaseFloat4, z = ShadingBaseIndex, w = ClusterBase
    uint4  InstanceFlags;       // x = Flags, y = OverrideMatSlot, z = InstOrd, w = BlasNodeCount
};

float4 CwbvhUnpackQ8x4(uint Word)
{
    const uint M = 0x007F8000u;
    const uint B = 0x3F800000u;
    return asfloat((uint4(Word << 15u, Word << 7u, Word >> 1u, Word >> 9u) & M) | B);
}

uint CwbvhChildHits4(
    uint   Meta4,
    uint   OctInv4,
    float4 LoX4,
    float4 HiX4,
    float4 LoY4,
    float4 HiY4,
    float4 LoZ4,
    float4 HiZ4,
    float3 IDir,
    float3 Orig,
    float  TMax)
{
    uint   IsInner4   = (Meta4 & (Meta4 << 1u)) & 0x10101010u;
    uint   InnerMask4 = (IsInner4 << 4u) - (IsInner4 >> 4u);
    uint   BitIndex4  = (Meta4 ^ (OctInv4 & InnerMask4)) & 0x1F1F1F1Fu;
    uint   ChildBits4 = (Meta4 >> 5u) & 0x07070707u;
    float4 TMin4      = max(max(max(mad(LoX4, IDir.x, Orig.x), mad(LoY4, IDir.y, Orig.y)), mad(LoZ4, IDir.z, Orig.z)), 0.0);
    float4 TMax4      = min(min(min(mad(HiX4, IDir.x, Orig.x), mad(HiY4, IDir.y, Orig.y)), mad(HiZ4, IDir.z, Orig.z)), TMax);
    uint4  Shift8     = uint4(0u, 8u, 16u, 24u);
    uint4  LaneBits   = ((uint4(ChildBits4) >> Shift8) & 255u) << ((uint4(BitIndex4) >> Shift8) & 31u);
    uint4  Masked     = select(TMin4 <= TMax4, LaneBits, uint4(0u));
    return (Masked.x | Masked.y) | (Masked.z | Masked.w);
}

bool CwbvhIntersectAabbSlab(float3 O, float3 InvD, float3 BMin, float3 BMax, float MinT, float MaxT, out float OutEntryT)
{
    float3 T0   = (BMin - O) * InvD;
    float3 T1   = (BMax - O) * InvD;
    float3 Lo   = min(T0, T1);
    float3 Hi   = max(T0, T1);
    float  TMin = max(max(Lo.x, max(Lo.y, Lo.z)), MinT);
    float  TMax = min(min(Hi.x, min(Hi.y, Hi.z)), MaxT);
    OutEntryT   = TMin;
    return TMin <= TMax;
}

float3 CwbvhUnpackOctNormal32(uint Packed)
{
    float Ox = float(Packed & 0xFFFFu) * (2.0 / 65535.0) - 1.0;
    float Oy = float((Packed >> 16u) & 0xFFFFu) * (2.0 / 65535.0) - 1.0;
    float Oz = 1.0 - abs(Ox) - abs(Oy);
    if (Oz < 0.0)
    {
        float Nx = (1.0 - abs(Oy)) * (Ox >= 0.0 ? 1.0 : -1.0);
        float Ny = (1.0 - abs(Ox)) * (Oy >= 0.0 ? 1.0 : -1.0);
        Ox = Nx;
        Oy = Ny;
    }
    return normalize(float3(Ox, Oy, Oz));
}

// Traverses a single 8-wide quantized CWBVH8 BLAS in object space.
// Note: D is untransformed-length M^-1 * WorldDir, so hit t equals exact world-space distance in meters!
[noinline]
bool TraverseSingleBlasCwbvh8(
    StructuredBuffer<float4> CwbvhNodes,
    StructuredBuffer<float4> CwbvhTris,
    uint                     NodeBaseIdx,
    uint                     TriBaseFloat4,
    float3                   O,
    float3                   D,
    float                    MinT,
    inout float              InOutTMax,
    bool                     AnyHit,
    out float2               OutUV,
    out uint                 OutLocalPrim,
    out float3               OutLocalGeomN)
{
    OutUV         = float2(0.0, 0.0);
    OutLocalPrim  = 0u;
    OutLocalGeomN = float3(0.0, 0.0, 1.0);

    float3 SafeD        = select(abs(D) > float3(1.0e-12), D, float3(1.0e-12));
    float3 RD           = 1.0 / SafeD;
    float3 RDs          = RD * 256.0;
    float3 NegOrigMulRd = -O * RD;
    uint   OctInv4      = (7u - (((asuint(SafeD.x) >> 29u) & 4u) | ((asuint(SafeD.y) >> 30u) & 2u) | (asuint(SafeD.z) >> 31u))) * 0x01010101u;
    uint   SignMx       = 0u - (asuint(RD.x) >> 31u);
    uint   SignMy       = 0u - (asuint(RD.y) >> 31u);
    uint   SignMz       = 0u - (asuint(RD.z) >> 31u);

    static const uint kBlasStackMax = 24u;
    uint Stack[kBlasStackMax];
    Stack[0]         = 0u;
    uint StackPtr    = 0u;
    uint2 NGroup     = uint2(0u, 0x80000000u);
    uint2 TGroup     = uint2(0u, 0u);
    uint ParentNode  = 0u;
    bool HitAny      = false;
    uint BlasStepCap = AnyHit ? 128u : 192u;
    uint BlasSteps   = 0u;

    [loop]
    while (BlasSteps < BlasStepCap)
    {
        ++BlasSteps;
        if (NGroup.y > 0x00FFFFFFu)
        {
            uint IMask         = NGroup.y;
            uint ChildBitIdx   = firstbithigh(NGroup.y);
            uint ChildNodeBase = NGroup.x;
            NGroup.y &= ~(1u << ChildBitIdx);
            if (NGroup.y > 0x00FFFFFFu && StackPtr < kBlasStackMax)
            {
                Stack[StackPtr++] = (ParentNode << 8u) | (NGroup.y >> 24u);
            }
            uint SlotIdx    = (ChildBitIdx - 24u) ^ (OctInv4 & 255u);
            uint RelIdx     = countbits(IMask & ~(0xFFFFFFFFu << SlotIdx));
            uint LocalNode  = ChildNodeBase + RelIdx;
            uint GlobalAddr = (NodeBaseIdx + LocalNode) * 5u;

            float4 N0 = CwbvhNodes[GlobalAddr + 0u];
            float4 N1 = CwbvhNodes[GlobalAddr + 1u];
            float4 N2 = CwbvhNodes[GlobalAddr + 2u];
            float4 N3 = CwbvhNodes[GlobalAddr + 3u];
            float4 N4 = CwbvhNodes[GlobalAddr + 4u];

            uint E4    = asuint(N0.w);
            ParentNode = LocalNode;
            NGroup.x   = asuint(N1.x);
            TGroup     = uint2(asuint(N1.y), 0u);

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
                IDir, Orig, InOutTMax);
            uint U2y = asuint(N2.y), U3w = asuint(N3.w), Dx1 = (U2y ^ U3w) & SignMx;
            uint U2w = asuint(N2.w), U4y = asuint(N4.y), Dy1 = (U2w ^ U4y) & SignMy;
            uint U3y = asuint(N3.y), U4w = asuint(N4.w), Dz1 = (U3y ^ U4w) & SignMz;
            HitMask |= CwbvhChildHits4(
                asuint(N1.w), OctInv4,
                CwbvhUnpackQ8x4(U2y ^ Dx1), CwbvhUnpackQ8x4(U3w ^ Dx1),
                CwbvhUnpackQ8x4(U2w ^ Dy1), CwbvhUnpackQ8x4(U4y ^ Dy1),
                CwbvhUnpackQ8x4(U3y ^ Dz1), CwbvhUnpackQ8x4(U4w ^ Dz1),
                IDir, Orig, InOutTMax);

            NGroup.y = (HitMask & 0xFF000000u) | (E4 >> 24u);
            TGroup.y = HitMask & 0x00FFFFFFu;
        }

        while (TGroup.y != 0u)
        {
            uint TriBit  = firstbithigh(TGroup.y);
            uint TriAddr = TriBaseFloat4 + TGroup.x + TriBit * 3u;
            TGroup.y &= ~(1u << TriBit);

            float3 E1 = CwbvhTris[TriAddr + 0u].xyz; // v2 - v0
            float3 E2 = CwbvhTris[TriAddr + 1u].xyz; // v1 - v0
            float4 V0 = CwbvhTris[TriAddr + 2u];     // xyz = v0, w = asfloat(OpaqueBit | LocalPrimIdx)

            uint TaggedPrim = asuint(V0.w);
            if (AnyHit && ((TaggedPrim & kCwbvhOpaqueShadowBit) == 0u))
            {
                continue;
            }

            float3 R = cross(D, E1);
            float  A = dot(E2, R);
            if (abs(A) <= 1.0e-11)
            {
                continue;
            }
            float  F = 1.0 / A;
            float3 S = O - V0.xyz;
            float  U = F * dot(S, R);
            if (U < 0.0 || U > 1.0)
            {
                continue;
            }
            float3 Q = cross(S, E2);
            float  V = F * dot(D, Q);
            if (V < 0.0 || (U + V) > 1.0)
            {
                continue;
            }
            float T = F * dot(E1, Q);
            if (T > MinT && T < InOutTMax)
            {
                InOutTMax     = T;
                OutUV         = float2(U, V);
                OutLocalPrim  = TaggedPrim & 0x7FFFFFFFu;
                OutLocalGeomN = cross(E2, E1);
                if (AnyHit)
                {
                    return true;
                }
                HitAny        = true;
            }
        }

        if (NGroup.y <= 0x00FFFFFFu)
        {
            if (StackPtr == 0u)
            {
                break;
            }
            uint Entry      = Stack[--StackPtr];
            ParentNode      = Entry >> 8u;
            uint ParentAddr = (NodeBaseIdx + ParentNode) * 5u;
            NGroup.x = asuint(CwbvhNodes[ParentAddr + 1u].x);
            NGroup.y = ((Entry & 255u) << 24u) | (asuint(CwbvhNodes[ParentAddr + 0u].w) >> 24u);
        }
    }
    return HitAny;
}

// Shadow-specific CWBVH8 traversal:
//   - Front-to-back octant ordering (OctInv4) immediately exits on first opaque triangle hit while recording FirstBlockerT.
//   - Accumulates grazing-aware Schlick Fresnel with tinted crown-glass transmittance across ThinGlass triangles
//     ((TaggedPrim & kCwbvhOpaqueShadowBit) == 0u) rather than treating automotive glass as invisible or solid black.
bool IntersectBlasShadowTransmittanceCwbvh8(
    StructuredBuffer<float4> CwbvhNodes,
    StructuredBuffer<float4> CwbvhTris,
    uint                     SectionStartIdx,
    uint                     TriStartFloat4,
    float3                   O,
    float3                   D,
    float                    MinT,
    bool                     ForceThinGlass,
    bool                     HeroGlassAndClosest,
    inout float              InOutTMax,
    inout float3             InOutGlassTransmittance,
    inout uint               InOutGlassHits)
{
    float3 SafeD        = select(abs(D) > float3(1.0e-12), D, float3(1.0e-12));
    float3 RD           = 1.0 / SafeD;
    float3 RDs          = RD * 256.0;
    float3 NegOrigMulRd = -O * RD;
    uint   OctInv4      = (7u - (((asuint(SafeD.x) >> 29u) & 4u) | ((asuint(SafeD.y) >> 30u) & 2u) | (asuint(SafeD.z) >> 31u))) * 0x01010101u;
    uint   SignMx       = 0u - (asuint(RD.x) >> 31u);
    uint   SignMy       = 0u - (asuint(RD.y) >> 31u);
    uint   SignMz       = 0u - (asuint(RD.z) >> 31u);
    float  InvDirSq     = rsqrt(max(1.0e-16, dot(SafeD, SafeD)));

    static const uint kBlasStackMax = 16u;
    uint Stack[kBlasStackMax];
    Stack[0]            = 0u;
    uint StackPtr       = 0u;
    uint2 NGroup        = uint2(0u, 0x80000000u);
    uint2 TGroup        = uint2(0u, 0u);
    uint EnclosingIndex = 0u;
    uint BlasSteps      = 0u;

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
            if (NGroup.y > 0x00FFFFFFu && StackPtr < kBlasStackMax)
            {
                Stack[StackPtr++] = (EnclosingIndex << 8u) | (NGroup.y >> 24u);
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
                IDir, Orig, InOutTMax);
            uint U2y = asuint(N2.y), U3w = asuint(N3.w), Dx1 = (U2y ^ U3w) & SignMx;
            uint U2w = asuint(N2.w), U4y = asuint(N4.y), Dy1 = (U2w ^ U4y) & SignMy;
            uint U3y = asuint(N3.y), U4w = asuint(N4.w), Dz1 = (U3y ^ U4w) & SignMz;
            HitMask |= CwbvhChildHits4(
                asuint(N1.w), OctInv4,
                CwbvhUnpackQ8x4(U2y ^ Dx1), CwbvhUnpackQ8x4(U3w ^ Dx1),
                CwbvhUnpackQ8x4(U2w ^ Dy1), CwbvhUnpackQ8x4(U4y ^ Dy1),
                CwbvhUnpackQ8x4(U3y ^ Dz1), CwbvhUnpackQ8x4(U4w ^ Dz1),
                IDir, Orig, InOutTMax);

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
            bool   IsOpaque   = !ForceThinGlass && ((TaggedPrim & kCwbvhOpaqueShadowBit) != 0u);
            if (!HeroGlassAndClosest && !IsOpaque) continue;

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
            if (T <= MinT || T >= InOutTMax) continue;

            if (IsOpaque)
            {
                InOutTMax = T;
                return true;
            }
            else if (InOutGlassHits < 4u)
            {
                float3 TriN   = cross(E2, E1);
                float  InvTri = rsqrt(max(1.0e-16, dot(TriN, TriN)));
                float  CosI   = saturate(abs(dot(SafeD, TriN)) * InvDirSq * InvTri);
                float  OneMC  = 1.0 - CosI;
                float  Omc2   = OneMC * OneMC;
                float  Fres   = 0.05 + 0.82 * (Omc2 * Omc2);
                InOutGlassTransmittance *= float3(0.72, 0.77, 0.81) * (1.0 - Fres);
                InOutGlassHits += 1u;
            }
        }

        if (NGroup.y <= 0x00FFFFFFu)
        {
            if (StackPtr == 0u) break;
            uint Entry          = Stack[--StackPtr];
            EnclosingIndex      = Entry >> 8u;
            uint EnclosingAddr  = (SectionStartIdx + EnclosingIndex) * 5u;
            NGroup.x = asuint(CwbvhNodes[EnclosingAddr + 1u].x);
            NGroup.y = ((Entry & 255u) << 24u) | (asuint(CwbvhNodes[EnclosingAddr + 0u].w) >> 24u);
        }
    }
    return false;
}

#endif // FRONTIER_TINYBVH8_TRAVERSAL_SLANG
