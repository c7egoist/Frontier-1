/*============================================================================================================================================
                                                       EMISSIVELIGHTBVHBUILDER.CPP
============================================================================================================================================*/
// 💡 Conty Estevez & Kulla (2018) SAOH Emissive Mesh Light-BVH Builder

#include "Engine/GeometricRaster/DirectLighting/EmissiveLightBvhBuilder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace Frontier::GeometricRaster
{
namespace
{

constexpr float    kPi            = 3.14159265358979323846f;
constexpr float    kHalfPi        = 1.57079632679489661923f;
constexpr uint32_t kMaxLeafTris   = 4u;
constexpr uint32_t kMaxTreeDepth  = 24u;
constexpr uint32_t kSaohBinCount  = 8u;

struct Vec3f
{
    float X = 0.0f;
    float Y = 0.0f;
    float Z = 0.0f;
};

[[nodiscard]] inline Vec3f VecAdd(Vec3f A, Vec3f B) noexcept { return { A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
[[nodiscard]] inline Vec3f VecSub(Vec3f A, Vec3f B) noexcept { return { A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
[[nodiscard]] inline Vec3f VecMul(Vec3f A, float S) noexcept { return { A.X * S, A.Y * S, A.Z * S }; }
[[nodiscard]] inline Vec3f VecMin(Vec3f A, Vec3f B) noexcept
{
    return { std::min(A.X, B.X), std::min(A.Y, B.Y), std::min(A.Z, B.Z) };
}
[[nodiscard]] inline Vec3f VecMax(Vec3f A, Vec3f B) noexcept
{
    return { std::max(A.X, B.X), std::max(A.Y, B.Y), std::max(A.Z, B.Z) };
}
[[nodiscard]] inline float VecDot(Vec3f A, Vec3f B) noexcept { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
[[nodiscard]] inline float VecLenSq(Vec3f A) noexcept { return VecDot(A, A); }
[[nodiscard]] inline Vec3f VecNormalize(Vec3f A, Vec3f Fallback = { 0.0f, 0.0f, 1.0f }) noexcept
{
    const float L2 = VecLenSq(A);
    if (L2 <= 1.0e-12f) return Fallback;
    const float InvL = 1.0f / std::sqrt(L2);
    return { A.X * InvL, A.Y * InvL, A.Z * InvL };
}

[[nodiscard]] inline float AxisVal(Vec3f V, uint32_t Axis) noexcept
{
    return (Axis == 0u) ? V.X : ((Axis == 1u) ? V.Y : V.Z);
}

struct Aabb3f
{
    Vec3f Min {  std::numeric_limits<float>::max(),  std::numeric_limits<float>::max(),  std::numeric_limits<float>::max() };
    Vec3f Max { -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max() };

    void ExpandPoint(Vec3f P) noexcept
    {
        Min = VecMin(Min, P);
        Max = VecMax(Max, P);
    }

    void ExpandBox(const Aabb3f& Other) noexcept
    {
        Min = VecMin(Min, Other.Min);
        Max = VecMax(Max, Other.Max);
    }

    [[nodiscard]] float SurfaceArea() const noexcept
    {
        const float Dx = std::max(0.0f, Max.X - Min.X);
        const float Dy = std::max(0.0f, Max.Y - Min.Y);
        const float Dz = std::max(0.0f, Max.Z - Min.Z);
        return 2.0f * (Dx * Dy + Dy * Dz + Dz * Dx);
    }
};

struct OrientationCone
{
    Vec3f Axis    { 0.0f, 0.0f, 1.0f };
    float ThetaO  = 0.0f;    // [rad] - Bounding normal half-angle [0..pi]
    float ThetaE  = kHalfPi; // [rad] - Emission half-angle (Lambertian = pi/2)
    bool  Empty   = true;
};

[[nodiscard]] OrientationCone UnionCone(const OrientationCone& A, const OrientationCone& B) noexcept
{
    if (A.Empty) return B;
    if (B.Empty) return A;

    // Ensure First has the larger bounding angle ThetaO
    const OrientationCone& First  = (A.ThetaO >= B.ThetaO) ? A : B;
    const OrientationCone& Second = (A.ThetaO >= B.ThetaO) ? B : A;

    OrientationCone Out {};
    Out.Empty  = false;
    Out.ThetaE = std::max(First.ThetaE, Second.ThetaE);

    const float CosD = std::clamp(VecDot(First.Axis, Second.Axis), -1.0f, 1.0f);
    const float ThetaD = std::acos(CosD);

    if (std::min(ThetaD + Second.ThetaO, kPi) <= First.ThetaO)
    {
        Out.Axis   = First.Axis;
        Out.ThetaO = First.ThetaO;
        return Out;
    }

    const float NewThetaO = (First.ThetaO + ThetaD + Second.ThetaO) * 0.5f;
    if (NewThetaO >= kPi - 1.0e-4f)
    {
        Out.Axis   = First.Axis;
        Out.ThetaO = kPi;
        return Out;
    }

    const float ThetaR = NewThetaO - First.ThetaO;
    // Rotate First.Axis toward Second.Axis by ThetaR
    const Vec3f Ortho = VecSub(Second.Axis, VecMul(First.Axis, CosD));
    const float OrthoLenSq = VecLenSq(Ortho);
    if (OrthoLenSq <= 1.0e-12f)
    {
        Out.Axis = First.Axis;
    }
    else
    {
        const Vec3f Tangent = VecMul(Ortho, 1.0f / std::sqrt(OrthoLenSq));
        Out.Axis = VecNormalize(VecAdd(VecMul(First.Axis, std::cos(ThetaR)), VecMul(Tangent, std::sin(ThetaR))), First.Axis);
    }
    Out.ThetaO = NewThetaO;
    return Out;
}

// Conty Estevez & Kulla (2018) orientation measure M_Omega(ThetaO, ThetaE)
[[nodiscard]] float EvaluateOrientationMeasure(const OrientationCone& Cone) noexcept
{
    if (Cone.Empty) return 0.0f;
    const float ThetaO = std::clamp(Cone.ThetaO, 0.0f, kPi);
    const float ThetaE = std::clamp(Cone.ThetaE, 0.0f, kHalfPi);
    const float ThetaW = std::min(ThetaO + ThetaE, kPi);
    const float SinO   = std::sin(ThetaO);
    const float CosO   = std::cos(ThetaO);
    const float Term1  = 2.0f * kPi * (1.0f - CosO);
    const float Term2  = kHalfPi * (2.0f * ThetaW * SinO - std::cos(ThetaO - 2.0f * ThetaW) - 2.0f * ThetaO * SinO + CosO);
    return std::max(1.0e-4f, Term1 + Term2);
}

struct BuildTriangleRef
{
    uint32_t        SourceIndex = 0u;
    Aabb3f          Bounds      {};
    Vec3f           Centroid    {};
    OrientationCone Cone        {};
    float           FluxPhi     = 0.0f;
};

struct SaohBin
{
    Aabb3f          Bounds  {};
    OrientationCone Cone    {};
    float           FluxPhi = 0.0f;
    uint32_t        Count   = 0u;
};

struct LightBvhBuildContext
{
    std::vector<BuildTriangleRef>           Refs;
    std::vector<GpuEmissiveLightBvhNode64>* OutNodes = nullptr;
    uint32_t                                LeafCount = 0u;
    uint32_t                                MaxDepth  = 0u;

    uint32_t BuildRecursive(uint32_t StartIdx, uint32_t EndIdx, uint32_t Depth)
    {
        MaxDepth = std::max(MaxDepth, Depth);
        const uint32_t NodeIdx = static_cast<uint32_t>(OutNodes->size());
        OutNodes->emplace_back();

        Aabb3f          NodeBounds {};
        Aabb3f          CentroidBounds {};
        OrientationCone NodeCone {};
        float           TotalFlux = 0.0f;
        Vec3f           WeightedAxis { 0.0f, 0.0f, 0.0f };

        for (uint32_t I = StartIdx; I < EndIdx; ++I)
        {
            const BuildTriangleRef& R = Refs[I];
            NodeBounds.ExpandBox(R.Bounds);
            CentroidBounds.ExpandPoint(R.Centroid);
            NodeCone = UnionCone(NodeCone, R.Cone);
            TotalFlux += R.FluxPhi;
            WeightedAxis = VecAdd(WeightedAxis, VecMul(R.Cone.Axis, R.FluxPhi));
        }

        // Tighten cone axis slightly if flux-weighted axis is well-defined and doesn't widen ThetaO
        if (NodeCone.ThetaO < kPi - 1.0e-3f && VecLenSq(WeightedAxis) > 1.0e-12f)
        {
            const Vec3f FluxAxis = VecNormalize(WeightedAxis, NodeCone.Axis);
            float MaxAngle = 0.0f;
            for (uint32_t I = StartIdx; I < EndIdx; ++I)
            {
                const float C = std::clamp(VecDot(FluxAxis, Refs[I].Cone.Axis), -1.0f, 1.0f);
                MaxAngle = std::max(MaxAngle, std::acos(C) + Refs[I].Cone.ThetaO);
            }
            if (MaxAngle < NodeCone.ThetaO)
            {
                NodeCone.Axis   = FluxAxis;
                NodeCone.ThetaO = std::min(kPi, MaxAngle);
            }
        }

        const uint32_t Count = EndIdx - StartIdx;
        auto WriteLeaf = [&]()
        {
            GpuEmissiveLightBvhNode64& Dst = (*OutNodes)[NodeIdx];
            Dst.BoundsMinFlux[0]    = NodeBounds.Min.X;
            Dst.BoundsMinFlux[1]    = NodeBounds.Min.Y;
            Dst.BoundsMinFlux[2]    = NodeBounds.Min.Z;
            Dst.BoundsMinFlux[3]    = TotalFlux;
            Dst.BoundsMaxConeCos[0] = NodeBounds.Max.X;
            Dst.BoundsMaxConeCos[1] = NodeBounds.Max.Y;
            Dst.BoundsMaxConeCos[2] = NodeBounds.Max.Z;
            Dst.BoundsMaxConeCos[3] = (NodeCone.ThetaO >= kPi - 1.0e-3f) ? -1.0f : std::cos(NodeCone.ThetaO);
            Dst.ConeAxisEmitCos[0]  = NodeCone.Axis.X;
            Dst.ConeAxisEmitCos[1]  = NodeCone.Axis.Y;
            Dst.ConeAxisEmitCos[2]  = NodeCone.Axis.Z;
            Dst.ConeAxisEmitCos[3]  = std::cos(NodeCone.ThetaE);
            Dst.ChildMeta[0]        = StartIdx;
            Dst.ChildMeta[1]        = 0u;
            Dst.ChildMeta[2]        = Count;
            Dst.ChildMeta[3]        = (NodeCone.ThetaO >= kPi - 1.0e-3f) ? 1u : 0u;
            ++LeafCount;
        };

        if (Count <= kMaxLeafTris || Depth >= kMaxTreeDepth)
        {
            WriteLeaf();
            return NodeIdx;
        }

        const Vec3f Extent = VecSub(NodeBounds.Max, NodeBounds.Min);
        const float MaxExtent = std::max({ Extent.X, Extent.Y, Extent.Z, 1.0e-5f });

        float    BestCost  = std::numeric_limits<float>::max();
        uint32_t BestAxis  = 0u;
        uint32_t BestSplit = 0u;
        bool     FoundSplit = false;

        for (uint32_t Axis = 0u; Axis < 3u; ++Axis)
        {
            const float CMin  = AxisVal(CentroidBounds.Min, Axis);
            const float CMax  = AxisVal(CentroidBounds.Max, Axis);
            const float CSpan = CMax - CMin;
            if (CSpan <= 1.0e-5f)
            {
                continue;
            }

            std::array<SaohBin, kSaohBinCount> Bins {};
            const float InvSpan = static_cast<float>(kSaohBinCount) / CSpan;
            for (uint32_t I = StartIdx; I < EndIdx; ++I)
            {
                const float Coord = AxisVal(Refs[I].Centroid, Axis);
                uint32_t BinIdx = static_cast<uint32_t>((Coord - CMin) * InvSpan);
                if (BinIdx >= kSaohBinCount) BinIdx = kSaohBinCount - 1u;
                Bins[BinIdx].Bounds.ExpandBox(Refs[I].Bounds);
                Bins[BinIdx].Cone    = UnionCone(Bins[BinIdx].Cone, Refs[I].Cone);
                Bins[BinIdx].FluxPhi += Refs[I].FluxPhi;
                Bins[BinIdx].Count   += 1u;
            }

            std::array<Aabb3f, kSaohBinCount - 1u>          LeftBounds {};
            std::array<OrientationCone, kSaohBinCount - 1u> LeftCones  {};
            std::array<float, kSaohBinCount - 1u>           LeftFlux   {};
            std::array<uint32_t, kSaohBinCount - 1u>        LeftCount  {};

            Aabb3f          CurBox {};
            OrientationCone CurCone {};
            float           CurFlux = 0.0f;
            uint32_t        CurCnt  = 0u;
            for (uint32_t B = 0u; B + 1u < kSaohBinCount; ++B)
            {
                if (Bins[B].Count > 0u)
                {
                    CurBox.ExpandBox(Bins[B].Bounds);
                    CurCone = UnionCone(CurCone, Bins[B].Cone);
                    CurFlux += Bins[B].FluxPhi;
                    CurCnt  += Bins[B].Count;
                }
                LeftBounds[B] = CurBox;
                LeftCones[B]  = CurCone;
                LeftFlux[B]   = CurFlux;
                LeftCount[B]  = CurCnt;
            }

            const float AxisSpan = std::max(1.0e-5f, AxisVal(Extent, Axis));
            const float Regularization = MaxExtent / AxisSpan;

            CurBox  = {};
            CurCone = {};
            CurFlux = 0.0f;
            CurCnt  = 0u;
            for (uint32_t S = kSaohBinCount - 1u; S > 0u; --S)
            {
                const uint32_t B = S;
                if (Bins[B].Count > 0u)
                {
                    CurBox.ExpandBox(Bins[B].Bounds);
                    CurCone = UnionCone(CurCone, Bins[B].Cone);
                    CurFlux += Bins[B].FluxPhi;
                    CurCnt  += Bins[B].Count;
                }

                const uint32_t LeftIdx = S - 1u;
                if (LeftCount[LeftIdx] == 0u || CurCnt == 0u)
                {
                    continue;
                }

                const float CostL = LeftFlux[LeftIdx] * (LeftBounds[LeftIdx].SurfaceArea() + 1.0e-4f) * EvaluateOrientationMeasure(LeftCones[LeftIdx]);
                const float CostR = CurFlux           * (CurBox.SurfaceArea() + 1.0e-4f)              * EvaluateOrientationMeasure(CurCone);
                const float Cost  = Regularization * (CostL + CostR);
                if (Cost < BestCost)
                {
                    BestCost   = Cost;
                    BestAxis   = Axis;
                    BestSplit  = S;
                    FoundSplit = true;
                }
            }
        }

        uint32_t MidIdx = StartIdx + Count / 2u;
        if (FoundSplit)
        {
            const float CMin    = AxisVal(CentroidBounds.Min, BestAxis);
            const float CSpan   = AxisVal(CentroidBounds.Max, BestAxis) - CMin;
            const float InvSpan = static_cast<float>(kSaohBinCount) / std::max(1.0e-5f, CSpan);
            auto It = std::partition(
                Refs.begin() + static_cast<std::ptrdiff_t>(StartIdx),
                Refs.begin() + static_cast<std::ptrdiff_t>(EndIdx),
                [&](const BuildTriangleRef& R) noexcept -> bool
                {
                    uint32_t BinIdx = static_cast<uint32_t>((AxisVal(R.Centroid, BestAxis) - CMin) * InvSpan);
                    if (BinIdx >= kSaohBinCount) BinIdx = kSaohBinCount - 1u;
                    return BinIdx < BestSplit;
                });
            MidIdx = static_cast<uint32_t>(It - Refs.begin());
            if (MidIdx <= StartIdx || MidIdx >= EndIdx)
            {
                MidIdx = StartIdx + Count / 2u;
            }
        }
        else
        {
            // Fallback median split along longest centroid axis
            const Vec3f CSpanV = VecSub(CentroidBounds.Max, CentroidBounds.Min);
            uint32_t FallbackAxis = 0u;
            if (CSpanV.Y > CSpanV.X && CSpanV.Y >= CSpanV.Z) FallbackAxis = 1u;
            else if (CSpanV.Z > CSpanV.X && CSpanV.Z > CSpanV.Y) FallbackAxis = 2u;
            std::nth_element(
                Refs.begin() + static_cast<std::ptrdiff_t>(StartIdx),
                Refs.begin() + static_cast<std::ptrdiff_t>(MidIdx),
                Refs.begin() + static_cast<std::ptrdiff_t>(EndIdx),
                [FallbackAxis](const BuildTriangleRef& A, const BuildTriangleRef& B) noexcept
                {
                    return AxisVal(A.Centroid, FallbackAxis) < AxisVal(B.Centroid, FallbackAxis);
                });
        }

        const uint32_t LeftChild  = BuildRecursive(StartIdx, MidIdx, Depth + 1u);
        const uint32_t RightChild = BuildRecursive(MidIdx, EndIdx, Depth + 1u);

        GpuEmissiveLightBvhNode64& Dst = (*OutNodes)[NodeIdx];
        Dst.BoundsMinFlux[0]    = NodeBounds.Min.X;
        Dst.BoundsMinFlux[1]    = NodeBounds.Min.Y;
        Dst.BoundsMinFlux[2]    = NodeBounds.Min.Z;
        Dst.BoundsMinFlux[3]    = TotalFlux;
        Dst.BoundsMaxConeCos[0] = NodeBounds.Max.X;
        Dst.BoundsMaxConeCos[1] = NodeBounds.Max.Y;
        Dst.BoundsMaxConeCos[2] = NodeBounds.Max.Z;
        Dst.BoundsMaxConeCos[3] = (NodeCone.ThetaO >= kPi - 1.0e-3f) ? -1.0f : std::cos(NodeCone.ThetaO);
        Dst.ConeAxisEmitCos[0]  = NodeCone.Axis.X;
        Dst.ConeAxisEmitCos[1]  = NodeCone.Axis.Y;
        Dst.ConeAxisEmitCos[2]  = NodeCone.Axis.Z;
        Dst.ConeAxisEmitCos[3]  = std::cos(NodeCone.ThetaE);
        Dst.ChildMeta[0]        = LeftChild;
        Dst.ChildMeta[1]        = RightChild;
        Dst.ChildMeta[2]        = 0u; // Internal node
        Dst.ChildMeta[3]        = (NodeCone.ThetaO >= kPi - 1.0e-3f) ? 1u : 0u;
        return NodeIdx;
    }
};

} // namespace

EmissiveLightBvhBuildStats BuildEmissiveLightBvh(
    std::vector<GpuEmissiveTriangle80>&     InOutTriangles,
    std::vector<GpuEmissiveLightBvhNode64>& OutNodes)
{
    OutNodes.clear();
    EmissiveLightBvhBuildStats Stats {};
    if (InOutTriangles.empty())
    {
        return Stats;
    }

    const uint32_t TriCount = static_cast<uint32_t>(InOutTriangles.size());
    LightBvhBuildContext Ctx {};
    Ctx.Refs.resize(TriCount);
    Ctx.OutNodes = &OutNodes;
    OutNodes.reserve(std::max<std::size_t>(2u, static_cast<std::size_t>(TriCount) * 2u));

    float TotalFlux = 0.0f;
    for (uint32_t I = 0u; I < TriCount; ++I)
    {
        const GpuEmissiveTriangle80& T = InOutTriangles[I];
        const Vec3f V0 { T.VertexAPad[0], T.VertexAPad[1], T.VertexAPad[2] };
        const Vec3f V1 { T.VertexBPad[0], T.VertexBPad[1], T.VertexBPad[2] };
        const Vec3f V2 { T.VertexCPad[0], T.VertexCPad[1], T.VertexCPad[2] };
        const Vec3f N  = VecNormalize({ T.UnitNormalPad[0], T.UnitNormalPad[1], T.UnitNormalPad[2] });
        const float Lum = std::max(0.0f, 0.2126f * T.LinearRadiance[0] + 0.7152f * T.LinearRadiance[1] + 0.0722f * T.LinearRadiance[2]);
        const float Area = std::max(1.0e-6f, T.VertexBPad[3]);
        const float TwoSidedScale = (T.UnitNormalPad[3] > 0.5f) ? 2.0f : 1.0f;
        const float FluxPhi = std::max(1.0e-6f, Lum * Area * kPi * TwoSidedScale);
        InOutTriangles[I].LinearRadiance[3] = FluxPhi;

        BuildTriangleRef& Ref = Ctx.Refs[I];
        Ref.SourceIndex = I;
        Ref.Bounds.ExpandPoint(V0);
        Ref.Bounds.ExpandPoint(V1);
        Ref.Bounds.ExpandPoint(V2);
        Ref.Centroid = VecMul(VecAdd(VecAdd(V0, V1), V2), 1.0f / 3.0f);
        Ref.FluxPhi  = FluxPhi;
        Ref.Cone.Empty  = false;
        Ref.Cone.Axis   = N;
        Ref.Cone.ThetaO = (T.UnitNormalPad[3] > 0.5f) ? kPi : 0.0f;
        Ref.Cone.ThetaE = kHalfPi;
        TotalFlux += FluxPhi;
    }

    (void)Ctx.BuildRecursive(0u, TriCount, 0u);

    // Reorder InOutTriangles into leaf-contiguous layout matching node FirstTri..FirstTri+TriCount
    std::vector<GpuEmissiveTriangle80> Reordered(TriCount);
    for (uint32_t I = 0u; I < TriCount; ++I)
    {
        Reordered[I] = InOutTriangles[Ctx.Refs[I].SourceIndex];
    }
    InOutTriangles.swap(Reordered);

    Stats.TriangleCount = TriCount;
    Stats.NodeCount     = static_cast<uint32_t>(OutNodes.size());
    Stats.LeafCount     = Ctx.LeafCount;
    Stats.MaxDepth      = Ctx.MaxDepth;
    Stats.TotalFluxPhi  = TotalFlux;
    return Stats;
}

} // namespace Frontier::GeometricRaster
