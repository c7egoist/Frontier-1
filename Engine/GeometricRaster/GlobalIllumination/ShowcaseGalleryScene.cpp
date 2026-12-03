/*============================================================================================================================================
                                                           SHOWCASEGALLERYSCENE.CPP
============================================================================================================================================*/
// 🧩 Default & Blank World Scenes, EditorCamera, and OutlinerPanel bidirectional registration

#include "Engine/GeometricRaster/GlobalIllumination/ShowcaseGalleryScene.h"
#include "Engine/Components/ContentBrowser/ThumbnailSheetRepository.h"

#include "Engine/Codecs/ControlVehicleSurfaceDecoder.h"
#include "Engine/Codecs/GeometryCodec.h"
#include "Engine/Codecs/MaterialCodec.h"
#include "Engine/Codecs/PhotometrySpaceCodec.h"
#include "Engine/Codecs/VolumetricSpaceCodec.h"
#include "Engine/Codecs/WorldSpaceCodec.h"
#include "Engine/GeometrySpace/Primitives/AnalyticPrimitives.h"
#include "Engine/Serialization/Configuration/BootConfigurationLoader.h"
#include "Engine/Tools/DefaultContentGenerator.h"
#include "Engine/Constants/MathConstants.h"
#include "Engine/ColourSpace/TransferFunction.h"
#include "Engine/Serialization/Container/TextFormatPrimitives.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include <unordered_map>

namespace Frontier::GeometricRaster
{

namespace
{

void BuildBoxGeometryAsset(ShowcaseGeometryAsset& OutAsset, Mathematics::Scalar3D HalfExtents)
{
    OutAsset = {};
    GeometrySpace::AppendBoxPrimitive(OutAsset.Network, { 0.0f, 0.0f, 0.0f }, HalfExtents, {}, {});
    (void)OutAsset.Pyramid.BuildFromPolygonNetwork(OutAsset.Network, 3u);
}

void BuildShapeGeometryAsset(
    ShowcaseGeometryAsset& OutAsset,
    ShowcasePrimitiveShape Shape,
    Mathematics::Scalar3D  FullDimensions)
{
    OutAsset = {};
    const float HalfX = std::max(0.05f, FullDimensions.X * 0.5f);
    const float HalfY = std::max(0.05f, FullDimensions.Y * 0.5f);
    const float HalfZ = std::max(0.05f, FullDimensions.Z * 0.5f);

    switch (Shape)
    {
        case ShowcasePrimitiveShape::Sphere:
        {
            const float Radius = std::max(0.05f, std::max({ HalfX, HalfY, HalfZ }));
            GeometrySpace::AppendSpherePrimitive(OutAsset.Network, { 0.0f, 0.0f, 0.0f }, Radius, 32u, 20u, {}, {});
            break;
        }
        case ShowcasePrimitiveShape::Cylinder:
        {
            const float Radius = std::max(0.05f, 0.5f * (HalfX + HalfY));
            GeometrySpace::AppendCylinderFrustumPrimitive(
                OutAsset.Network,
                { 0.0f, 0.0f, -HalfZ },
                { 0.0f, 0.0f,  HalfZ },
                Radius,
                Radius,
                28u,
                {},
                {});
            break;
        }
        case ShowcasePrimitiveShape::Cone:
        {
            const float Radius = std::max(0.05f, 0.5f * (HalfX + HalfY));
            GeometrySpace::AppendCylinderFrustumPrimitive(
                OutAsset.Network,
                { 0.0f, 0.0f, -HalfZ },
                { 0.0f, 0.0f,  HalfZ },
                Radius,
                0.015f,
                28u,
                {},
                {});
            break;
        }
        case ShowcasePrimitiveShape::Torus:
        {
            const float OuterR = std::max(0.10f, 0.5f * (HalfX + HalfY));
            const float MinorR = std::clamp(HalfZ, 0.04f, OuterR * 0.45f);
            const float MajorR = std::max(MinorR + 0.03f, OuterR - MinorR);
            GeometrySpace::AppendTorusRingPrimitive(
                OutAsset.Network,
                { 0.0f, 0.0f, 0.0f },
                MajorR,
                MinorR,
                32u,
                18u,
                {},
                {});
            break;
        }
        case ShowcasePrimitiveShape::Box:
        default:
        {
            GeometrySpace::AppendBoxPrimitive(OutAsset.Network, { 0.0f, 0.0f, 0.0f }, { HalfX, HalfY, HalfZ }, {}, {});
            break;
        }
    }

    OutAsset.Network.LinkOppositeEdges();
    OutAsset.Network.RecomputeNormals();
    (void)OutAsset.Pyramid.BuildFromPolygonNetwork(OutAsset.Network, 3u);
}

struct LocalQuantizedKey
{
    int32_t QX = 0;
    int32_t QY = 0;
    int32_t QZ = 0;

    [[nodiscard]] bool operator==(const LocalQuantizedKey& Rhs) const noexcept
    {
        return QX == Rhs.QX && QY == Rhs.QY && QZ == Rhs.QZ;
    }

    [[nodiscard]] bool operator<(const LocalQuantizedKey& Rhs) const noexcept
    {
        if (QX != Rhs.QX) return QX < Rhs.QX;
        if (QY != Rhs.QY) return QY < Rhs.QY;
        return QZ < Rhs.QZ;
    }
};

struct LocalCornerTriEntry
{
    LocalQuantizedKey Key      {};
    uint32_t          TriIndex = 0u;

    [[nodiscard]] bool operator<(const LocalCornerTriEntry& Rhs) const noexcept
    {
        if (Key == Rhs.Key)
        {
            return TriIndex < Rhs.TriIndex;
        }
        return Key < Rhs.Key;
    }
};

[[nodiscard]] LocalQuantizedKey QuantizeLocalCorner(Mathematics::Axis3D Pos) noexcept
{
    return {
        static_cast<int32_t>(std::lround(Pos.X * 2048.0f)),
        static_cast<int32_t>(std::lround(Pos.Y * 2048.0f)),
        static_cast<int32_t>(std::lround(Pos.Z * 2048.0f)),
    };
}

void EnsureObjectLocalSmoothTriangles(ShowcaseWorldAssetEntry& Obj)
{
    if (Obj.GlassShell || !Obj.LocalSmoothTriangles.empty())
    {
        return;
    }

    GeometrySpace::PolygonNetwork LocalNet {};
    const float HalfX = std::max(0.04f, Obj.DimensionsMeters.X * 0.5f);
    const float HalfY = std::max(0.04f, Obj.DimensionsMeters.Y * 0.5f);
    const float HalfZ = std::max(0.04f, Obj.DimensionsMeters.Z * 0.5f);
    const Mathematics::Axis3D Origin { 0.0f, 0.0f, 0.0f };

    switch (Obj.PrimitiveShape)
    {
        case ShowcasePrimitiveShape::Sphere:
            GeometrySpace::AppendSpherePrimitive(LocalNet, Origin, std::max({ HalfX, HalfY, HalfZ }), 28u, 18u, {}, {}, 0u, Obj.MaterialSlot);
            break;
        case ShowcasePrimitiveShape::Cylinder:
            GeometrySpace::AppendCylinderFrustumPrimitive(
                LocalNet,
                { 0.0f, 0.0f, -HalfZ },
                { 0.0f, 0.0f,  HalfZ },
                0.5f * (HalfX + HalfY),
                0.5f * (HalfX + HalfY),
                24u,
                {},
                {},
                0u,
                Obj.MaterialSlot);
            break;
        case ShowcasePrimitiveShape::Cone:
            GeometrySpace::AppendCylinderFrustumPrimitive(
                LocalNet,
                { 0.0f, 0.0f, -HalfZ },
                { 0.0f, 0.0f,  HalfZ },
                0.5f * (HalfX + HalfY),
                0.015f,
                24u,
                {},
                {},
                0u,
                Obj.MaterialSlot);
            break;
        case ShowcasePrimitiveShape::Torus:
        {
            const float OuterR = std::max(0.10f, 0.5f * (HalfX + HalfY));
            const float MinorR = std::clamp(HalfZ, 0.04f, OuterR * 0.45f);
            const float MajorR = std::max(MinorR + 0.03f, OuterR - MinorR);
            GeometrySpace::AppendTorusRingPrimitive(LocalNet, Origin, MajorR, MinorR, 28u, 16u, {}, {}, 0u, Obj.MaterialSlot);
            break;
        }
        case ShowcasePrimitiveShape::Box:
        default:
            GeometrySpace::AppendBoxPrimitive(LocalNet, Origin, { HalfX, HalfY, HalfZ }, {}, {}, 0u, Obj.MaterialSlot);
            break;
    }

    struct RawTri
    {
        Mathematics::Axis3D P0 {};
        Mathematics::Axis3D P1 {};
        Mathematics::Axis3D P2 {};
        Mathematics::Axis3D AreaNormal {};
    };
    std::vector<RawTri> RawTris;
    RawTris.reserve(LocalNet.Faces.size() * 2u);

    for (const GeometrySpace::Face& CurrentFace : LocalNet.Faces)
    {
        if (CurrentFace.BoundaryLoopEdgeIndex == GeometrySpace::InvalidNetworkIndex || CurrentFace.CornerCount < 3u)
        {
            continue;
        }
        std::vector<uint32_t> LoopVerts;
        LoopVerts.reserve(CurrentFace.CornerCount);
        uint32_t EdgeIdx = CurrentFace.BoundaryLoopEdgeIndex;
        for (uint16_t Step = 0u; Step < CurrentFace.CornerCount && EdgeIdx != GeometrySpace::InvalidNetworkIndex; ++Step)
        {
            const auto& Edge = LocalNet.Edges[EdgeIdx];
            LoopVerts.push_back(Edge.OriginVertexIndex);
            EdgeIdx = Edge.NextEdgeIndex;
            if (EdgeIdx == CurrentFace.BoundaryLoopEdgeIndex)
            {
                break;
            }
        }
        if (LoopVerts.size() < 3u)
        {
            continue;
        }
        const Mathematics::Axis3D P0 = LocalNet.Vertices[LoopVerts[0u]].Axes;
        for (std::size_t FanIdx = 1u; FanIdx + 1u < LoopVerts.size(); ++FanIdx)
        {
            const Mathematics::Axis3D P1 = LocalNet.Vertices[LoopVerts[FanIdx]].Axes;
            const Mathematics::Axis3D P2 = LocalNet.Vertices[LoopVerts[FanIdx + 1u]].Axes;
            const Mathematics::Axis3D AreaN = Mathematics::EvaluateCross(P1 - P0, P2 - P0);
            if (Mathematics::EvaluateLengthSquared(AreaN) <= 1.0e-12f)
            {
                continue;
            }
            RawTris.push_back({ P0, P1, P2, AreaN });
        }
    }

    if (RawTris.empty())
    {
        return;
    }

    // Precompute 49-degree crease-angle smooth Phong vertex normals ONCE in local object space
    std::vector<LocalCornerTriEntry> CornerEntries;
    CornerEntries.reserve(RawTris.size() * 3u);
    for (uint32_t Idx = 0u; Idx < static_cast<uint32_t>(RawTris.size()); ++Idx)
    {
        CornerEntries.push_back({ QuantizeLocalCorner(RawTris[Idx].P0), Idx });
        CornerEntries.push_back({ QuantizeLocalCorner(RawTris[Idx].P1), Idx });
        CornerEntries.push_back({ QuantizeLocalCorner(RawTris[Idx].P2), Idx });
    }
    std::sort(CornerEntries.begin(), CornerEntries.end());

    Obj.LocalSmoothTriangles.resize(RawTris.size());
    for (std::size_t Idx = 0u; Idx < RawTris.size(); ++Idx)
    {
        const RawTri& Tri = RawTris[Idx];
        const Mathematics::Axis3D UnitFaceN = Mathematics::NormalizeAxis(Tri.AreaNormal, { 0.0f, 0.0f, 1.0f });
        const std::array<Mathematics::Axis3D, 3u> Corners {{ Tri.P0, Tri.P1, Tri.P2 }};
        std::array<Mathematics::Axis3D, 3u> SmoothN {};

        for (std::size_t CornerIdx = 0u; CornerIdx < 3u; ++CornerIdx)
        {
            Mathematics::Axis3D SumN { 0.0f, 0.0f, 0.0f };
            const LocalCornerTriEntry Search { QuantizeLocalCorner(Corners[CornerIdx]), 0u };
            auto Iter = std::lower_bound(
                CornerEntries.begin(),
                CornerEntries.end(),
                Search,
                [](const LocalCornerTriEntry& Lhs, const LocalCornerTriEntry& Rhs) noexcept
                {
                    return Lhs.Key < Rhs.Key;
                });
            while (Iter != CornerEntries.end() && Iter->Key == Search.Key)
            {
                const Mathematics::Axis3D PeerAreaN = RawTris[Iter->TriIndex].AreaNormal;
                const Mathematics::Axis3D PeerUnitN = Mathematics::NormalizeAxis(PeerAreaN, UnitFaceN);
                if (Mathematics::EvaluateDot(UnitFaceN, PeerUnitN) > 0.65f)
                {
                    SumN = SumN + PeerAreaN;
                }
                ++Iter;
            }
            SmoothN[CornerIdx] = Mathematics::NormalizeAxis(SumN, UnitFaceN);
        }

        Obj.LocalSmoothTriangles[Idx] = {
            Tri.P0,
            Tri.P1,
            Tri.P2,
            SmoothN[0u],
            SmoothN[1u],
            SmoothN[2u],
        };
    }
}

[[nodiscard]] bool NearlyEqualFloat(float Left, float Right) noexcept
{
    return std::fabs(Left - Right) <= 1.0e-4f;
}

[[nodiscard]] bool ContainsCaseInsensitive(std::string_view Haystack, std::string_view Needle) noexcept
{
    return !Needle.empty() && Frontier::Serialization::ContainsAsciiCaseInsensitive(Haystack, Needle);
}

[[nodiscard]] ShowcasePrimitiveShape InferShapeFromRecord(const OutlinerRecordEntry& Entry) noexcept
{
    if (ContainsCaseInsensitive(Entry.Title, "torus") || ContainsCaseInsensitive(Entry.Subtitle, "torus"))
    {
        return ShowcasePrimitiveShape::Torus;
    }
    if (ContainsCaseInsensitive(Entry.Title, "cone") || ContainsCaseInsensitive(Entry.Subtitle, "cone"))
    {
        return ShowcasePrimitiveShape::Cone;
    }
    if (ContainsCaseInsensitive(Entry.Title, "cylinder") || ContainsCaseInsensitive(Entry.Subtitle, "cylinder"))
    {
        return ShowcasePrimitiveShape::Cylinder;
    }
    if (ContainsCaseInsensitive(Entry.Title, "sphere") || ContainsCaseInsensitive(Entry.Subtitle, "sphere") ||
        ContainsCaseInsensitive(Entry.Title, "orb"))
    {
        return ShowcasePrimitiveShape::Sphere;
    }
    return ShowcasePrimitiveShape::Box;
}

[[nodiscard]] Mathematics::Scalar3D DefaultDimensionsForShape(ShowcasePrimitiveShape Shape) noexcept
{
    switch (Shape)
    {
        case ShowcasePrimitiveShape::Sphere:   return { 0.72f, 0.72f, 0.72f };
        case ShowcasePrimitiveShape::Cylinder: return { 0.68f, 0.68f, 0.84f };
        case ShowcasePrimitiveShape::Cone:     return { 0.74f, 0.74f, 0.88f };
        case ShowcasePrimitiveShape::Torus:    return { 0.86f, 0.86f, 0.28f };
        case ShowcasePrimitiveShape::Box:
        default:                               return { 0.72f, 0.72f, 0.72f };
    }
}

[[nodiscard]] const char* ShapeDisplayLabel(ShowcasePrimitiveShape Shape) noexcept
{
    switch (Shape)
    {
        case ShowcasePrimitiveShape::Sphere:   return "Sphere";
        case ShowcasePrimitiveShape::Cylinder: return "Cylinder";
        case ShowcasePrimitiveShape::Cone:     return "Cone";
        case ShowcasePrimitiveShape::Torus:    return "Torus";
        case ShowcasePrimitiveShape::Box:
        default:                               return "Box";
    }
}

[[nodiscard]] uint32_t EncodeAnalyticalShapeCode(ShowcasePrimitiveShape Shape) noexcept
{
    switch (Shape)
    {
        case ShowcasePrimitiveShape::Box:      return DistanceShapeBox;
        case ShowcasePrimitiveShape::Sphere:   return DistanceShapeSphere;
        case ShowcasePrimitiveShape::Cylinder: return DistanceShapeCylinder;
        case ShowcasePrimitiveShape::Cone:     return DistanceShapeCone;
        case ShowcasePrimitiveShape::Torus:    return DistanceShapeTorus;
        default:                               return DistanceShapeBox;
    }
}

constexpr uint16_t UnassignedMaterialOverride = 0xFFFFu; // [mask]  - Marker when triangle inherits instance slot
constexpr float    MinimumBakeSpanMeters      = 0.25f;   // [m]     - Lower span floor for degenerate flat parts
constexpr float    MinimumAxisExtentMeters    = 0.20f;   // [m]     - Minimum axis extent before cell rounding
constexpr float    MinimumVoxelPitchMeters    = 0.045f;  // [m]     - Finest isotropic local UDF voxel pitch
constexpr uint32_t MinimumAxisResolution      = 16u;     // [count] - Minimum grid cells along any local axis
constexpr uint32_t MaximumAxisResolution      = 96u;     // [count] - Peak grid cells along longest vehicle axis
constexpr uint32_t ResolutionAlignmentQuantum = 4u;      // [count] - Brick alignment multiple for local UDF grids
constexpr float    MarginSpanFraction         = 0.065f;  // [-]     - Exterior AABB padding as fraction of span
constexpr float    MinimumMarginMeters        = 0.08f;   // [m]     - Minimum exterior AABB padding around asset
constexpr float    MaximumMarginMeters        = 0.32f;   // [m]     - Maximum exterior AABB padding around asset

void BuildCameraRay(
    const PerspectiveCameraBasis& Cam,
    float                         NormalizedU,
    float                         NormalizedV,
    Mathematics::Axis3D&          OutOrigin,
    Mathematics::Axis3D&          OutDirection) noexcept
{
    OutOrigin = Cam.CameraOrigin;
    const Mathematics::Axis3D Fwd   = Mathematics::NormalizeAxis(Cam.TargetPoint - Cam.CameraOrigin, { 0.0f, 1.0f, 0.0f });
    const Mathematics::Axis3D Right = Mathematics::NormalizeAxis(Mathematics::EvaluateCross(Fwd, Cam.WorldUpAxis), { 1.0f, 0.0f, 0.0f });
    const Mathematics::Axis3D Up    = Mathematics::NormalizeAxis(Mathematics::EvaluateCross(Right, Fwd), { 0.0f, 0.0f, 1.0f });

    const float Aspect  = static_cast<float>(std::max(1u, Cam.ViewportWidthPx)) / static_cast<float>(std::max(1u, Cam.ViewportHeightPx));
    const float TanHalf = std::tan(std::clamp(Cam.VerticalFovRadians, 0.10f, 2.60f) * 0.5f);
    const float NdcX    = (NormalizedU * 2.0f - 1.0f) * Aspect * TanHalf;
    const float NdcY    = (1.0f - NormalizedV * 2.0f) * TanHalf;

    OutDirection = Mathematics::NormalizeAxis(Fwd + Right * NdcX + Up * NdcY, Fwd);
}

[[nodiscard]] bool IntersectRayAabbInterval(
    Mathematics::Axis3D Origin,
    Mathematics::Axis3D Dir,
    Mathematics::Axis3D BoxMin,
    Mathematics::Axis3D BoxMax,
    float               MaxT,
    float&              OutTEnter,
    float&              OutTExit) noexcept
{
    float TEnter = -1.0e30f;
    float TExit  = MaxT;

    const float Orig[3] = { Origin.X, Origin.Y, Origin.Z };
    const float RayD[3] = { Dir.X, Dir.Y, Dir.Z };
    const float BMin[3] = { BoxMin.X, BoxMin.Y, BoxMin.Z };
    const float BMax[3] = { BoxMax.X, BoxMax.Y, BoxMax.Z };

    for (int Axis = 0; Axis < 3; ++Axis)
    {
        if (std::fabs(RayD[Axis]) < 1.0e-7f)
        {
            if (Orig[Axis] < BMin[Axis] || Orig[Axis] > BMax[Axis])
            {
                return false;
            }
        }
        else
        {
            const float InvD = 1.0f / RayD[Axis];
            float       T1   = (BMin[Axis] - Orig[Axis]) * InvD;
            float       T2   = (BMax[Axis] - Orig[Axis]) * InvD;
            if (T1 > T2)
            {
                std::swap(T1, T2);
            }
            TEnter = std::max(TEnter, T1);
            TExit  = std::min(TExit, T2);
            if (TEnter > TExit)
            {
                return false;
            }
        }
    }
    if (TExit < 0.01f || TEnter > MaxT)
    {
        return false;
    }
    OutTEnter = TEnter;
    OutTExit  = TExit;
    return true;
}

[[nodiscard]] bool IntersectRayAabb(
    Mathematics::Axis3D   Origin,
    Mathematics::Axis3D   Dir,
    Mathematics::Axis3D   Center,
    Mathematics::Scalar3D HalfExtents,
    float&                OutDistance) noexcept
{
    const Mathematics::Axis3D BMin { Center.X - HalfExtents.X, Center.Y - HalfExtents.Y, Center.Z - HalfExtents.Z };
    const Mathematics::Axis3D BMax { Center.X + HalfExtents.X, Center.Y + HalfExtents.Y, Center.Z + HalfExtents.Z };
    float TEnter = 0.0f;
    float TExit  = 0.0f;
    if (!IntersectRayAabbInterval(Origin, Dir, BMin, BMax, 1.0e6f, TEnter, TExit))
    {
        return false;
    }
    // Never return a bogus 0.01f distance when the camera is inside an enclosing box: hit its actual surface!
    const float HitT = (TEnter >= 0.01f) ? TEnter : TExit;
    if (HitT < 0.01f)
    {
        return false;
    }
    OutDistance = HitT;
    return true;
}

[[nodiscard]] bool IntersectRayTriangleMT(
    Mathematics::Axis3D Origin,
    Mathematics::Axis3D Dir,
    Mathematics::Axis3D V0,
    Mathematics::Axis3D V1,
    Mathematics::Axis3D V2,
    float               MinT,
    float               MaxT,
    float&              OutT) noexcept
{
    const Mathematics::Axis3D E1   = V1 - V0;
    const Mathematics::Axis3D E2   = V2 - V0;
    const Mathematics::Axis3D PVec = Mathematics::EvaluateCross(Dir, E2);
    const float               Det  = Mathematics::EvaluateDot(E1, PVec);
    if (std::fabs(Det) < 1.0e-10f)
    {
        return false;
    }
    const float               InvDet = 1.0f / Det;
    const Mathematics::Axis3D TVec   = Origin - V0;
    const float               U      = Mathematics::EvaluateDot(TVec, PVec) * InvDet;
    if (U < -1.0e-5f || U > 1.0f + 1.0e-5f)
    {
        return false;
    }
    const Mathematics::Axis3D QVec = Mathematics::EvaluateCross(TVec, E1);
    const float               V    = Mathematics::EvaluateDot(Dir, QVec) * InvDet;
    if (V < -1.0e-5f || (U + V) > 1.0f + 1.0e-5f)
    {
        return false;
    }
    const float T = Mathematics::EvaluateDot(E2, QVec) * InvDet;
    if (T < MinT || T >= MaxT)
    {
        return false;
    }
    OutT = T;
    return true;
}

[[nodiscard]] bool IntersectRayOrientedQuad(
    Mathematics::Axis3D Origin,
    Mathematics::Axis3D Dir,
    Mathematics::Axis3D Center,
    Mathematics::Axis3D RightAxis,
    float               HalfWidth,
    Mathematics::Axis3D UpAxis,
    float               HalfHeight,
    float               MaxT,
    float&              OutDistance) noexcept
{
    const Mathematics::Axis3D UnitR = Mathematics::NormalizeAxis(RightAxis, { 1.0f, 0.0f, 0.0f });
    const Mathematics::Axis3D UnitU = Mathematics::NormalizeAxis(UpAxis,    { 0.0f, 1.0f, 0.0f });
    const Mathematics::Axis3D UnitN = Mathematics::NormalizeAxis(Mathematics::EvaluateCross(UnitR, UnitU), { 0.0f, 0.0f, -1.0f });
    const float Denom = Mathematics::EvaluateDot(Dir, UnitN);
    if (std::fabs(Denom) > 1.0e-4f)
    {
        const float T = Mathematics::EvaluateDot(Center - Origin, UnitN) / Denom;
        if (T >= 0.05f && T < MaxT)
        {
            const Mathematics::Axis3D Delta = (Origin + Dir * T) - Center;
            const float ProjR = Mathematics::EvaluateDot(Delta, UnitR);
            const float ProjU = Mathematics::EvaluateDot(Delta, UnitU);
            if (std::fabs(ProjR) <= std::max(0.08f, HalfWidth) &&
                std::fabs(ProjU) <= std::max(0.08f, HalfHeight))
            {
                OutDistance = T;
                return true;
            }
        }
    }
    return false;
}

[[nodiscard]] bool IntersectClusterInstanceExactTriangles(
    const RigidClusterInstance&  Inst,
    const ShowcaseWorldAssetEntry* OptionalObj,
    Mathematics::Axis3D          WorldOrigin,
    Mathematics::Axis3D          WorldDir,
    float                        MinT,
    float                        MaxT,
    float&                       OutDistance) noexcept
{
    if (!Inst.VisibilityEnabled)
    {
        return false;
    }
    const float ScaleX = Inst.UniformScale * std::max(1.0e-4f, Inst.NonUniformScale.X);
    const float ScaleY = Inst.UniformScale * std::max(1.0e-4f, Inst.NonUniformScale.Y);
    const float ScaleZ = Inst.UniformScale * std::max(1.0e-4f, Inst.NonUniformScale.Z);
    if (ScaleX <= 1.0e-4f || ScaleY <= 1.0e-4f || ScaleZ <= 1.0e-4f)
    {
        return false;
    }

    // Transform world ray into unnormalized local space so parametric T equals exact world-space distance in meters!
    const Mathematics::Axis3D EulerDeg { Inst.RotationXDegrees, Inst.RotationYDegrees, Inst.RotationZDegrees };
    const bool HasRot = (std::fabs(EulerDeg.X) > 1.0e-5f) || (std::fabs(EulerDeg.Y) > 1.0e-5f) || (std::fabs(EulerDeg.Z) > 1.0e-5f);
    const Mathematics::Axis3D RelO = WorldOrigin - Inst.WorldTranslation;
    const Mathematics::Axis3D RotO = HasRot ? Mathematics::InverseRotateVectorByEulerZyxDegrees(RelO, EulerDeg) : RelO;
    const Mathematics::Axis3D RotD = HasRot ? Mathematics::InverseRotateVectorByEulerZyxDegrees(WorldDir, EulerDeg) : WorldDir;
    const Mathematics::Axis3D LocO { RotO.X / ScaleX, RotO.Y / ScaleY, RotO.Z / ScaleZ };
    const Mathematics::Axis3D LocD { RotD.X / ScaleX, RotD.Y / ScaleY, RotD.Z / ScaleZ };

    float BestT = MaxT;
    bool  Hit   = false;

    // Path 1: Cluster-culled exact Level-0 triangle raycast against ClusterPyramid (handles 100k+ tri meshes fast!)
    if (Inst.PyramidAsset != nullptr &&
        !Inst.PyramidAsset->Clusters.empty() &&
        !Inst.PyramidAsset->Positions.empty())
    {
        const auto& Pyr = *Inst.PyramidAsset;
        for (const auto& Cluster : Pyr.Clusters)
        {
            if (Cluster.HierarchyLevel != 0u || Cluster.TriangleCount == 0u)
            {
                continue;
            }
            float ClEnter = 0.0f;
            float ClExit  = 0.0f;
            if (!IntersectRayAabbInterval(LocO, LocD, Cluster.BoundsMinimum, Cluster.BoundsMaximum, BestT, ClEnter, ClExit))
            {
                continue;
            }
            const uint32_t Start = Cluster.TriangleStartOffset;
            const uint32_t End   = std::min<uint32_t>(Start + Cluster.TriangleCount, static_cast<uint32_t>(Pyr.Triangles.size()));
            for (uint32_t TriIdx = Start; TriIdx < End; ++TriIdx)
            {
                const auto& Tri = Pyr.Triangles[TriIdx];
                if (Tri.VertexIndex0 >= Pyr.Positions.size() ||
                    Tri.VertexIndex1 >= Pyr.Positions.size() ||
                    Tri.VertexIndex2 >= Pyr.Positions.size())
                {
                    continue;
                }
                float TriT = 0.0f;
                if (IntersectRayTriangleMT(
                        LocO, LocD,
                        Pyr.Positions[Tri.VertexIndex0],
                        Pyr.Positions[Tri.VertexIndex1],
                        Pyr.Positions[Tri.VertexIndex2],
                        MinT, BestT, TriT))
                {
                    BestT = TriT;
                    Hit   = true;
                }
            }
        }
        if (Hit)
        {
            OutDistance = BestT;
        }
        return Hit;
    }

    // Path 2: Cached local smooth triangles
    if (OptionalObj != nullptr && !OptionalObj->LocalSmoothTriangles.empty())
    {
        for (const auto& Tri : OptionalObj->LocalSmoothTriangles)
        {
            float TriT = 0.0f;
            if (IntersectRayTriangleMT(LocO, LocD, Tri.Corner0, Tri.Corner1, Tri.Corner2, MinT, BestT, TriT))
            {
                BestT = TriT;
                Hit   = true;
            }
        }
        if (Hit)
        {
            OutDistance = BestT;
        }
        return Hit;
    }

    // Path 3: Analytical OBB surface fallback ONLY for meshes with zero triangles (never returns 0.01f inside box!)
    const Mathematics::Scalar3D HalfExt {
        std::max(0.04f, (Inst.LocalHalfExtents.X > 1.0e-4f) ? Inst.LocalHalfExtents.X : (OptionalObj ? 0.5f * OptionalObj->DimensionsMeters.X : 0.25f)),
        std::max(0.04f, (Inst.LocalHalfExtents.Y > 1.0e-4f) ? Inst.LocalHalfExtents.Y : (OptionalObj ? 0.5f * OptionalObj->DimensionsMeters.Y : 0.25f)),
        std::max(0.04f, (Inst.LocalHalfExtents.Z > 1.0e-4f) ? Inst.LocalHalfExtents.Z : (OptionalObj ? 0.5f * OptionalObj->DimensionsMeters.Z : 0.25f)),
    };
    float BoxT = 0.0f;
    if (IntersectRayAabb(RotO, RotD, { 0.0f, 0.0f, 0.0f }, HalfExt, BoxT) && BoxT >= MinT && BoxT < BestT)
    {
        OutDistance = BoxT;
        return true;
    }
    return false;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                              WORLD SCENE BUILDERS
//------------------------------------------------------------------------------------------------------------------------

bool LoadWorldSceneFromSpaceFile(
    const std::filesystem::path& WorldSpacePath,
    const std::filesystem::path& RepositoryRoot,
    ShowcaseWorldSceneBundle&    OutBundle,
    uint32_t                     ViewportWidthPx,
    uint32_t                     ViewportHeightPx,
    std::string&                 OutDiagnostic)
{
    Codecs::WorldSpaceDocumentModel WorldDoc{};
    if (!Codecs::WorldSpaceDecoder::DecodeFromFile(WorldSpacePath, WorldDoc, OutDiagnostic))
    {
        return false;
    }

    OutBundle = {};

    // Start from an explicit zero-phantom atmosphere baseline before decoding the world's .VolumetricSpace & .PhotometrySpace
    for (auto& M : OutBundle.Scene.Atmosphere.Moons)
    {
        M.Visible = false;
    }
    OutBundle.Scene.Atmosphere.Clouds.CloudsEnabled             = false;
    OutBundle.Scene.Atmosphere.Clouds.CloudShadow.ShadowEnabled = false;
    OutBundle.Scene.Atmosphere.LocalCloud.LocalEnabled          = false;
    OutBundle.Scene.Atmosphere.Stars.StarfieldEnabled           = false;

    // Resolve paths against ProjectRoot (parent of Content/Worlds/), then RepositoryRoot
    const std::filesystem::path ProjectRoot =
        (WorldSpacePath.has_parent_path() && WorldSpacePath.parent_path().has_parent_path() &&
         WorldSpacePath.parent_path().parent_path().has_parent_path())
            ? WorldSpacePath.parent_path().parent_path().parent_path()
            : std::filesystem::path{};
    auto ResolveSpaceAssetPath = [&](const std::string& RelativePath) -> std::filesystem::path
    {
        std::error_code Ec{};
        if (!ProjectRoot.empty() && std::filesystem::exists(ProjectRoot / RelativePath, Ec))
        {
            return ProjectRoot / RelativePath;
        }
        return RepositoryRoot / RelativePath;
    };

    std::unordered_map<std::string, uint16_t> MaterialSlotByPath{};
    auto ResolveMaterialSlot = [&](const std::string& RelativeMatPath, std::string& OutMatTitle) -> uint16_t
    {
        if (RelativeMatPath.empty())
        {
            OutMatTitle = "DefaultClay";
            return 0u;
        }
        if (const auto Found = MaterialSlotByPath.find(RelativeMatPath); Found != MaterialSlotByPath.end())
        {
            OutMatTitle = OutBundle.Scene.MaterialRegister.InspectAuthoredMaterial(Found->second).MaterialName;
            return Found->second;
        }
        Codecs::MaterialSpaceDocumentModel MatDoc{};
        std::string                        MatDiag{};
        if (Codecs::MaterialDecoder::DecodeFromFile(ResolveSpaceAssetPath(RelativeMatPath), MatDoc, MatDiag))
        {
            const uint16_t Slot = OutBundle.Scene.MaterialRegister.RegisterMaterial(MatDoc.AuthoredMaterial);
            MaterialSlotByPath.emplace(RelativeMatPath, Slot);
            OutMatTitle = MatDoc.AuthoredMaterial.MaterialName;
            return Slot;
        }
        OutMatTitle = "DefaultClay";
        return 0u;
    };

    // Environment & Solar Photometry
    if (!WorldDoc.EnvironmentVolumetricPath.empty())
    {
        Codecs::VolumetricSpaceDocumentModel VolDoc{};
        std::string                          VolDiag{};
        if (Codecs::VolumetricSpaceDecoder::DecodeFromFile(ResolveSpaceAssetPath(WorldDoc.EnvironmentVolumetricPath), VolDoc, VolDiag))
        {
            OutBundle.Scene.Atmosphere  = VolDoc.Atmosphere;
            OutBundle.Scene.SkyRadiance = VolDoc.FallbackSkyRadiance;
        }
    }

    if (!WorldDoc.SolarPhotometryPath.empty())
    {
        Codecs::PhotometrySpaceDocumentModel SunDoc{};
        std::string                          SunDiag{};
        if (Codecs::PhotometrySpaceDecoder::DecodeFromFile(ResolveSpaceAssetPath(WorldDoc.SolarPhotometryPath), SunDoc, SunDiag))
        {
            OutBundle.Scene.Atmosphere.Solar = SunDoc.SolarEphemeris;
            OutBundle.Scene.Sun              = SunDoc.SolarSource;
            if (SunDoc.SolarEphemeris.SolarEnabled)
            {
                const auto Solved                = CelestialEphemerisSolver::SolveSolarEphemeris(OutBundle.Scene.Atmosphere.Solar);
                OutBundle.Scene.Sun.DirectionToSun = Solved.WorldDirectionToSun;
            }
        }
    }
    OutBundle.Scene.Portals = WorldDoc.Portals;

    // Geometry Placements (.GeometrySpace + .MaterialSpace + .SmoothNormals)
    for (const Codecs::WorldGeometryPlacementEntry& Placement : WorldDoc.GeometryPlacements)
    {
        auto                    GeomAsset = std::make_unique<ShowcaseGeometryAsset>();
        ShowcaseWorldAssetEntry Entry{};
        Entry.Title                = Placement.PlacementTitle;
        Entry.StableIdentifier     = Placement.StableIdentifier;
        Entry.Subtitle             = Placement.Subtitle;
        Entry.AuthorNotes          = Placement.AuthorNotes;
        Entry.CenterWorld          = Placement.CenterWorld;
        Entry.DimensionsMeters     = Placement.DimensionsMeters;
        Entry.AuthoredDimensions   = Placement.DimensionsMeters;
        Entry.RotationXDegrees     = Placement.RotationXDegrees;
        Entry.RotationYDegrees     = Placement.RotationYDegrees;
        Entry.RotationZDegrees     = Placement.RotationZDegrees;
        Entry.SphericalPrimitive   = Placement.SphericalPrimitive;
        Entry.GlassShell           = Placement.GlassShell;
        Entry.PrimitiveShape       = static_cast<ShowcasePrimitiveShape>(std::min<uint32_t>(Placement.PrimitiveShapeOrdinal, 4u));
        Entry.MaterialSlot         = ResolveMaterialSlot(Placement.PrimaryMaterialPath, Entry.MaterialTitle);
        Entry.ClusterInstanceIndex = static_cast<uint32_t>(OutBundle.Scene.ClusterInstances.size());

        Codecs::GeometrySpaceDocument GeoDoc{};
        std::string                   GeoDiag{};
        if (!Placement.GeometrySpacePath.empty() &&
            Codecs::GeometryDecoder::DecodeFromFile(RepositoryRoot / Placement.GeometrySpacePath, GeoDoc, GeoDiag) &&
            !GeoDoc.Network.Faces.empty())
        {
            std::unordered_map<uint32_t, uint16_t> SubSlotRemap{};
            for (const Codecs::GeometrySurfaceSlotLink& SlotLink : GeoDoc.SurfaceSlots)
            {
                std::string SubMatTitle{};
                SubSlotRemap[SlotLink.PartGroupOrdinal] = ResolveMaterialSlot(SlotLink.MaterialPath, SubMatTitle);
            }

            GeomAsset->Network = std::move(GeoDoc.Network);
            const std::size_t FaceCount = GeomAsset->Network.Faces.size();
            const bool HasSmoothCorners = (GeoDoc.FaceCornerNormals.size() >= FaceCount * 9u);
            Entry.LocalSmoothTriangles.reserve(FaceCount);

            for (std::size_t FaceIdx = 0u; FaceIdx < FaceCount; ++FaceIdx)
            {
                auto& Face = GeomAsset->Network.Faces[FaceIdx];
                uint16_t ResolvedSlot = Entry.MaterialSlot;
                if (const auto FoundSlot = SubSlotRemap.find(Face.PartGroupOrdinal); FoundSlot != SubSlotRemap.end())
                {
                    ResolvedSlot = FoundSlot->second;
                }
                Face.PartGroupOrdinal = ResolvedSlot;

                const uint32_t E0 = Face.BoundaryLoopEdgeIndex;
                if (E0 >= GeomAsset->Network.Edges.size())
                {
                    continue;
                }
                const uint32_t E1 = GeomAsset->Network.Edges[E0].NextEdgeIndex;
                const uint32_t E2 = (E1 < GeomAsset->Network.Edges.size()) ? GeomAsset->Network.Edges[E1].NextEdgeIndex : E0;
                if (E1 >= GeomAsset->Network.Edges.size() || E2 >= GeomAsset->Network.Edges.size())
                {
                    continue;
                }
                const uint32_t V0 = GeomAsset->Network.Edges[E0].OriginVertexIndex;
                const uint32_t V1 = GeomAsset->Network.Edges[E1].OriginVertexIndex;
                const uint32_t V2 = GeomAsset->Network.Edges[E2].OriginVertexIndex;
                if (V0 >= GeomAsset->Network.Vertices.size() ||
                    V1 >= GeomAsset->Network.Vertices.size() ||
                    V2 >= GeomAsset->Network.Vertices.size())
                {
                    continue;
                }

                CachedLocalSmoothTriangle SmoothTri{};
                SmoothTri.Corner0              = GeomAsset->Network.Vertices[V0].Axes;
                SmoothTri.Corner1              = GeomAsset->Network.Vertices[V1].Axes;
                SmoothTri.Corner2              = GeomAsset->Network.Vertices[V2].Axes;
                SmoothTri.MaterialSlotOverride = ResolvedSlot;
                if (HasSmoothCorners)
                {
                    const std::size_t Base = FaceIdx * 9u;
                    SmoothTri.Normal0 = { GeoDoc.FaceCornerNormals[Base + 0u], GeoDoc.FaceCornerNormals[Base + 1u], GeoDoc.FaceCornerNormals[Base + 2u] };
                    SmoothTri.Normal1 = { GeoDoc.FaceCornerNormals[Base + 3u], GeoDoc.FaceCornerNormals[Base + 4u], GeoDoc.FaceCornerNormals[Base + 5u] };
                    SmoothTri.Normal2 = { GeoDoc.FaceCornerNormals[Base + 6u], GeoDoc.FaceCornerNormals[Base + 7u], GeoDoc.FaceCornerNormals[Base + 8u] };
                    GeomAsset->Network.Vertices[V0].Normal = SmoothTri.Normal0;
                    GeomAsset->Network.Vertices[V1].Normal = SmoothTri.Normal1;
                    GeomAsset->Network.Vertices[V2].Normal = SmoothTri.Normal2;
                }
                else
                {
                    SmoothTri.Normal0 = Face.GeometricNormal;
                    SmoothTri.Normal1 = Face.GeometricNormal;
                    SmoothTri.Normal2 = Face.GeometricNormal;
                }
                Entry.LocalSmoothTriangles.push_back(SmoothTri);
            }
            // Nanite-like per-asset LOD bake: glass keeps LOD 1 as its last level (silhouette
            // protection); every asset locks material boundaries so face material slots survive.
            SpatialAcceleration::ClusterLodBakeConfiguration LodBake {};
            LodBake.MaximumLevels             = 5u;
            LodBake.CoarsestAllowedLevel      = Entry.GlassShell ? 1u : 0xFFFFFFFFu;
            LodBake.LockMaterialBoundaries    = true;
            LodBake.AuthoredFaceCornerNormals = GeoDoc.FaceCornerNormals;
            (void)GeomAsset->Pyramid.BuildFromPolygonNetwork(GeomAsset->Network, LodBake);
            for (const Codecs::GeometrySurfaceSlotLink& SlotLink : GeoDoc.SurfaceSlots)
            {
                if (ContainsCaseInsensitive(SlotLink.SlotTitle, "glass") ||
                    ContainsCaseInsensitive(SlotLink.MaterialPath, "windshield") ||
                    ContainsCaseInsensitive(SlotLink.MaterialPath, "glass"))
                {
                    if (const auto FoundSlot = SubSlotRemap.find(SlotLink.PartGroupOrdinal); FoundSlot != SubSlotRemap.end())
                    {
                        GeomAsset->Pyramid.ConfigureMaterialCoarsestAllowedLevel(
                            static_cast<uint8_t>(FoundSlot->second & 0xFFu),
                            1u);
                    }
                }
            }
            if (FaceCount > 64u && !Entry.GlassShell)
            {
                // Pure BVH + Surfel GI: zero per-asset local SDF baking at runtime
            }
        }
        else
        {
            BuildBoxGeometryAsset(*GeomAsset, Placement.DimensionsMeters * 0.5f);
            for (auto& Face : GeomAsset->Network.Faces)
            {
                Face.PartGroupOrdinal = Entry.MaterialSlot;
            }
            SpatialAcceleration::ClusterLodBakeConfiguration LodBake {};
            LodBake.MaximumLevels        = 3u;
            LodBake.CoarsestAllowedLevel = Entry.GlassShell ? 1u : 0xFFFFFFFFu;
            LodBake.LockMaterialBoundaries = true;
            (void)GeomAsset->Pyramid.BuildFromPolygonNetwork(GeomAsset->Network, LodBake);
            EnsureObjectLocalSmoothTriangles(Entry);
        }

        RigidClusterInstance Inst {};
        Inst.PyramidAsset        = &GeomAsset->Pyramid;
        Inst.WorldTranslation    = Entry.CenterWorld;
        Inst.PreviousTranslation = Entry.CenterWorld;
        Inst.UniformScale        = Placement.UniformScale;
        Inst.MaterialSlot        = Entry.MaterialSlot;
        Inst.TransparentGlass    = Entry.SphericalPrimitive && Entry.GlassShell;
        Inst.RotationXDegrees    = Entry.RotationXDegrees;
        Inst.RotationYDegrees    = Entry.RotationYDegrees;
        Inst.RotationZDegrees    = Entry.RotationZDegrees;
        Inst.NonUniformScale     = { Placement.NonUniformScale.X, Placement.NonUniformScale.Y, Placement.NonUniformScale.Z };
        Inst.LocalHalfExtents    = {
            std::max(0.02f, Entry.AuthoredDimensions.X * 0.5f),
            std::max(0.02f, Entry.AuthoredDimensions.Y * 0.5f),
            std::max(0.02f, Entry.AuthoredDimensions.Z * 0.5f),
        };
        Inst.AnalyticalShapeCode = EncodeAnalyticalShapeCode(Entry.PrimitiveShape);
        OutBundle.Scene.ClusterInstances.push_back(Inst);
        OutBundle.DynamicGeometryAssets.push_back(std::move(GeomAsset));
        OutBundle.Objects.push_back(std::move(Entry));
    }

    // Area Luminaires (.PhotometrySpace)
    for (const Codecs::WorldAreaLuminairePlacement& AreaPlacement : WorldDoc.AreaLuminairePlacements)
    {
        if (!AreaPlacement.VisibilityEnabled || AreaPlacement.PhotometrySpacePath.empty())
        {
            continue;
        }
        Codecs::PhotometrySpaceDocumentModel AreaDoc{};
        std::string                          AreaDiag{};
        if (Codecs::PhotometrySpaceDecoder::DecodeFromFile(RepositoryRoot / AreaPlacement.PhotometrySpacePath, AreaDoc, AreaDiag))
        {
            auto Quad        = AreaDoc.AreaQuad;
            Quad.CenterWorld = AreaPlacement.CenterWorld;
            OutBundle.Scene.AreaLights.push_back(Quad);
        }
    }

    // Measured Luminaires (.PhotometrySpace 128x32 CandelaGrid)
    std::unordered_map<std::string, uint32_t> ProfileIndexByPath{};
    for (const Codecs::WorldMeasuredLuminairePlacement& LumPlacement : WorldDoc.MeasuredLuminairePlacements)
    {
        if (LumPlacement.PhotometrySpacePath.empty())
        {
            continue;
        }
        uint32_t ProfileIdx = 0u;
        if (const auto Found = ProfileIndexByPath.find(LumPlacement.PhotometrySpacePath); Found != ProfileIndexByPath.end())
        {
            ProfileIdx = Found->second;
        }
        else
        {
            Codecs::PhotometrySpaceDocumentModel MeasDoc{};
            std::string                          MeasDiag{};
            if (!Codecs::PhotometrySpaceDecoder::DecodeFromFile(RepositoryRoot / LumPlacement.PhotometrySpacePath, MeasDoc, MeasDiag) ||
                !MeasDoc.CandelaIncluded)
            {
                continue;
            }
            ProfileIdx = static_cast<uint32_t>(OutBundle.Scene.PhotometricProfiles.size());
            OutBundle.Scene.PhotometricProfiles.push_back(std::move(MeasDoc.CandelaProfile));
            ProfileIndexByPath.emplace(LumPlacement.PhotometrySpacePath, ProfileIdx);
        }

        PhotometricPointRadiator Rad{};
        Rad.PositionWorld    = LumPlacement.PositionWorld;
        Rad.BeamAxis         = LumPlacement.BeamAxis;
        Rad.ZeroAzimuthAxis  = LumPlacement.ZeroAzimuthAxis;
        Rad.PeakIntensityRgb = LumPlacement.PeakIntensityRgb;
        Rad.RangeMeters      = LumPlacement.RangeMeters;
        Rad.RadiusMeters     = LumPlacement.RadiusMeters;
        Rad.ProfileOrdinal   = ProfileIdx;
        OutBundle.Scene.PhotometricRadiators.push_back(Rad);
    }

    RebuildShowcaseSceneAcceleration(OutBundle);

    OutBundle.EditorCamera                  = WorldDoc.EditorCamera;
    OutBundle.EditorCamera.FarClipMeters    = std::max(5000.0f, WorldDoc.EditorCamera.FarClipMeters);
    OutBundle.EditorCamera.ViewportWidthPx  = std::max(1u, ViewportWidthPx);
    OutBundle.EditorCamera.ViewportHeightPx = std::max(1u, ViewportHeightPx);
    OutDiagnostic.clear();
    return true;
}

void BuildBlankPlaneSkyScene(
    ShowcaseWorldSceneBundle& OutBundle,
    uint32_t                  ViewportWidthPx,
    uint32_t                  ViewportHeightPx)
{
    OutBundle = {};

    // Single Ground Plane (48 m x 48 m x 0.16 m, top surface at Z = 0.0 m)
    MaterialSpace::SurfaceMaterial GroundMat {};
    GroundMat.MaterialName            = "GroundPlaneAsphalt";
    GroundMat.Diffuse.BaseWeight      = 1.0f;
    GroundMat.Diffuse.BaseColor       = { 0.22f, 0.23f, 0.25f };
    GroundMat.Specular.Roughness      = 0.54f;
    GroundMat.Specular.Metalness      = 0.0f;
    GroundMat.Specular.DielectricIOR  = 1.50f;
    GroundMat.Clearcoat.CoatWeight    = 0.04f;
    GroundMat.Clearcoat.CoatRoughness = 0.36f;
    const uint16_t GroundSlot = OutBundle.Scene.MaterialRegister.RegisterMaterial(GroundMat);

    const Mathematics::Scalar3D GroundDims   { 48.0f, 48.0f, 0.16f };
    const Mathematics::Axis3D   GroundCenter { 0.0f, 0.0f, -0.08f };
    BuildBoxGeometryAsset(OutBundle.GeometryAssets[0u], GroundDims * 0.5f);
    for (auto& Face : OutBundle.GeometryAssets[0u].Network.Faces)
    {
        Face.PartGroupOrdinal = GroundSlot;
    }
    (void)OutBundle.GeometryAssets[0u].Pyramid.BuildFromPolygonNetwork(OutBundle.GeometryAssets[0u].Network, 3u);
    {
        RigidClusterInstance GroundInst {};
        GroundInst.PyramidAsset        = &OutBundle.GeometryAssets[0u].Pyramid;
        GroundInst.WorldTranslation    = GroundCenter;
        GroundInst.PreviousTranslation = GroundCenter;
        GroundInst.UniformScale        = 1.0f;
        GroundInst.MaterialSlot        = GroundSlot;
        GroundInst.TransparentGlass    = false;
        GroundInst.NonUniformScale     = { 1.0f, 1.0f, 1.0f };
        GroundInst.LocalHalfExtents    = { GroundDims.X * 0.5f, GroundDims.Y * 0.5f, GroundDims.Z * 0.5f };
        GroundInst.AnalyticalShapeCode = 1u;
        OutBundle.Scene.ClusterInstances.push_back(GroundInst);
    }

    ShowcaseWorldAssetEntry GroundEntry {};
    GroundEntry.Title                = "GroundPlane";
    GroundEntry.StableIdentifier     = "ground-plane";
    GroundEntry.MaterialTitle        = GroundMat.MaterialName;
    GroundEntry.Subtitle             = "Box · 48.0 × 48.0 × 0.16 m · Z = 0 datum";
    GroundEntry.AuthorNotes          = "Blank scene ground plane under clear sky illumination.";
    GroundEntry.CenterWorld          = GroundCenter;
    GroundEntry.DimensionsMeters     = GroundDims;
    GroundEntry.AuthoredDimensions   = GroundDims;
    GroundEntry.MaterialSlot         = GroundSlot;
    GroundEntry.ClusterInstanceIndex = 0u;
    GroundEntry.PrimitiveShape       = ShowcasePrimitiveShape::Box;
    EnsureObjectLocalSmoothTriangles(GroundEntry);
    OutBundle.Objects.push_back(std::move(GroundEntry));

    // Clear Sky & Daylight Sun (no clouds, fog, moon, stars, or area lights)
    auto& Atmo = OutBundle.Scene.Atmosphere;
    Atmo.Medium.AtmosphereEnabled        = true;
    Atmo.Solar.SolarEnabled              = true;
    Atmo.Solar.CycleAnimationEnabled     = false;
    Atmo.Solar.LocalHours                = 10.5f;
    Atmo.Clouds.CloudsEnabled            = false;
    Atmo.Clouds.FollowWindEnabled        = false;
    Atmo.Clouds.WindSpeedMetersPerSecond = 0.0f;
    Atmo.Clouds.CloudRenderScale         = 1.00f;
    Atmo.Clouds.CloudMarchSteps          = 64u;
    Atmo.Clouds.CloudShadow.ShadowEnabled = false;
    Atmo.LocalCloud.LocalEnabled         = false;
    Atmo.LocalCloud.FollowWindEnabled    = false;
    Atmo.Moons[0].Visible                = false;
    Atmo.Stars.StarfieldEnabled          = false;

    const auto SolarSolved = CelestialEphemerisSolver::SolveSolarEphemeris(Atmo.Solar);
    OutBundle.Scene.Sun.DirectionToSun          = SolarSolved.WorldDirectionToSun;
    OutBundle.Scene.Sun.SolarIrradiance         = { 5.40f, 5.12f, 4.72f };
    OutBundle.Scene.Sun.SunAngularRadiusRadians = 0.0093f;
    OutBundle.Scene.Sun.RtxSamplesPerPixel      = 4u;
    OutBundle.Scene.SkyRadiance                 = { 0.42f, 0.58f, 0.88f };
    OutBundle.Scene.AreaLights.clear();
    OutBundle.Scene.PointLights.clear();
    OutBundle.Scene.PhotometricRadiators.clear();
    OutBundle.Scene.PhotometricProfiles.clear();

    RebuildShowcaseSceneAcceleration(OutBundle);

    OutBundle.EditorCamera.CameraOrigin       = { 6.50f, -6.50f, 2.60f };
    OutBundle.EditorCamera.TargetPoint        = { 0.00f, 0.00f, 0.20f };
    OutBundle.EditorCamera.WorldUpAxis        = { 0.00f, 0.00f, 1.00f };
    OutBundle.EditorCamera.VerticalFovRadians = 42.0f * Constants::DegToRadFloat;
    OutBundle.EditorCamera.NearClipMeters     = 0.12f;
    OutBundle.EditorCamera.FarClipMeters      = 5000.0f;
    OutBundle.EditorCamera.ViewportWidthPx    = std::max(1u, ViewportWidthPx);
    OutBundle.EditorCamera.ViewportHeightPx   = std::max(1u, ViewportHeightPx);
}

void BuildVehicleClearSkyDefaultScene(
    ShowcaseWorldSceneBundle& OutBundle,
    uint32_t                  ViewportWidthPx,
    uint32_t                  ViewportHeightPx)
{
    OutBundle = {};

    // Locate repository root containing Content/Worlds/VehicleClearSkyDefault.WorldSpace or EngineContent/
    std::filesystem::path RepoRoot = std::filesystem::current_path();
    for (int Depth = 0; Depth < 6; ++Depth)
    {
        if (std::filesystem::exists(RepoRoot / "Content" / "Worlds" / "VehicleClearSkyDefault.WorldSpace") ||
            std::filesystem::exists(RepoRoot / "EngineContent" / "EnvironmentArchives" / "ControlVehicle" / "ControlVehicleBody.face"))
        {
            break;
        }
        if (!RepoRoot.has_parent_path() || RepoRoot.parent_path() == RepoRoot)
        {
            break;
        }
        RepoRoot = RepoRoot.parent_path();
    }

    std::string SpaceDiag{};
    if (std::filesystem::exists(RepoRoot / "EngineContent" / "EnvironmentArchives" / "ControlVehicle" / "ControlVehicleBody.face"))
    {
        (void)Tools::DefaultContentGenerator::EnsureDefaultContentAvailable(RepoRoot, SpaceDiag);
    }

    // Resolve startup .WorldSpace through TOML boot configuration chain (EngineSettings -> RuntimeConfiguration -> ProjectIndex)
    std::filesystem::path StartupWorldSpacePath = RepoRoot / "Content" / "Worlds" / "VehicleClearSkyDefault.WorldSpace";
    Serialization::ResolvedBootConfiguration BootResolved{};
    std::string BootDiag{};
    if (Serialization::BootConfigurationLoader::EnsureDefaultConfigurationFiles(RepoRoot, BootDiag) &&
        Serialization::BootConfigurationLoader::LoadFromRepositoryRoot(RepoRoot, BootResolved, BootDiag) &&
        !BootResolved.ResolvedWorldPath.empty())
    {
        StartupWorldSpacePath = BootResolved.ResolvedWorldPath;
    }

    if (std::filesystem::exists(StartupWorldSpacePath) &&
        LoadWorldSceneFromSpaceFile(StartupWorldSpacePath, RepoRoot, OutBundle, ViewportWidthPx, ViewportHeightPx, SpaceDiag))
    {
        return;
    }
    std::fprintf(
        stderr,
        "[Frontier::Serialization] Warning: Startup .WorldSpace load failed (%s): %s\n",
        StartupWorldSpacePath.string().c_str(),
        SpaceDiag.empty() ? "file missing" : SpaceDiag.c_str());

    // Slot 0: Neutral studio ground plane (architectural concrete / dry asphalt)
    MaterialSpace::SurfaceMaterial GroundMat {};
    GroundMat.MaterialName            = "Ground Plane Asphalt";
    GroundMat.Diffuse.BaseWeight      = 1.0f;
    GroundMat.Diffuse.BaseColor       = { 0.22f, 0.23f, 0.25f };
    GroundMat.Specular.Roughness      = 0.54f;
    GroundMat.Specular.Metalness      = 0.0f;
    GroundMat.Specular.DielectricIOR  = 1.50f;
    GroundMat.Clearcoat.CoatWeight    = 0.04f;
    GroundMat.Clearcoat.CoatRoughness = 0.36f;
    const uint16_t GroundSlot = OutBundle.Scene.MaterialRegister.RegisterMaterial(GroundMat);

    // Slots 1..11: 11-slot OpenPBR automotive material register (daytime clear-sky: zero headlamp/taillamp nits)
    std::array<uint16_t, static_cast<std::size_t>(Codecs::VehicleSurfaceSlot::Count)> VehicleSlots {};
    const auto ConstructVehicleSlotMaterial = [](Codecs::VehicleSurfaceSlot Slot) -> MaterialSpace::SurfaceMaterial
    {
        MaterialSpace::SurfaceMaterial Mat {};
        switch (Slot)
        {
            case Codecs::VehicleSurfaceSlot::BodyCoat:
                Mat.MaterialName            = "ControlVehicleMetallicPaint";
                Mat.Diffuse.BaseColor       = { 0.09f, 0.28f, 0.74f };
                Mat.Specular.Metalness      = 0.72f;
                Mat.Specular.Roughness      = 0.18f;
                Mat.Specular.EdgeTintF82    = { 0.55f, 0.78f, 1.00f };
                Mat.Clearcoat.CoatWeight    = 1.00f;
                Mat.Clearcoat.CoatRoughness = 0.03f;
                break;
            case Codecs::VehicleSurfaceSlot::CanopyGloss:
                Mat.MaterialName            = "VehicleObsidianCanopy";
                Mat.Diffuse.BaseColor       = { 0.03f, 0.035f, 0.045f };
                Mat.Specular.Roughness      = 0.08f;
                Mat.Clearcoat.CoatWeight    = 1.00f;
                Mat.Clearcoat.CoatRoughness = 0.02f;
                break;
            case Codecs::VehicleSurfaceSlot::VehicleGlass:
                Mat.MaterialName            = "VehicleTintedWindshield";
                Mat.Diffuse.BaseColor       = { 0.05f, 0.09f, 0.13f };
                Mat.Specular.Roughness      = 0.025f;
                Mat.Specular.DielectricIOR  = 1.52f;
                Mat.Clearcoat.CoatWeight    = 1.00f;
                Mat.Clearcoat.CoatRoughness = 0.015f;
                break;
            case Codecs::VehicleSurfaceSlot::VehiclePlastic:
                Mat.MaterialName       = "VehicleIntakePolymer";
                Mat.Diffuse.BaseColor  = { 0.07f, 0.075f, 0.082f };
                Mat.Specular.Roughness = 0.52f;
                break;
            case Codecs::VehicleSurfaceSlot::TyreRubber:
                Mat.MaterialName       = "VulcanizedTyreRubber";
                Mat.Diffuse.BaseColor  = { 0.045f, 0.046f, 0.050f };
                Mat.Specular.Roughness = 0.68f;
                break;
            case Codecs::VehicleSurfaceSlot::RimAlloy:
                Mat.MaterialName         = "ForgedTitaniumRimAlloy";
                Mat.Diffuse.BaseColor    = { 0.84f, 0.86f, 0.90f };
                Mat.Specular.Metalness   = 0.96f;
                Mat.Specular.Roughness   = 0.16f;
                Mat.Specular.EdgeTintF82 = { 0.96f, 0.97f, 0.99f };
                break;
            case Codecs::VehicleSurfaceSlot::WheelCapAccent:
                Mat.MaterialName       = "AnodizedBronzeHubCap";
                Mat.Diffuse.BaseColor  = { 0.78f, 0.54f, 0.24f };
                Mat.Specular.Metalness = 0.92f;
                Mat.Specular.Roughness = 0.20f;
                break;
            case Codecs::VehicleSurfaceSlot::BrakeDisc:
                Mat.MaterialName        = "MachinedSteelBrakeRotor";
                Mat.Diffuse.BaseColor   = { 0.66f, 0.68f, 0.71f };
                Mat.Specular.Metalness  = 0.94f;
                Mat.Specular.Roughness  = 0.28f;
                Mat.Specular.Anisotropy = 0.55f;
                break;
            case Codecs::VehicleSurfaceSlot::VehicleTrim:
                Mat.MaterialName       = "SatinGraphiteTrim";
                Mat.Diffuse.BaseColor  = { 0.14f, 0.15f, 0.17f };
                Mat.Specular.Metalness = 0.40f;
                Mat.Specular.Roughness = 0.34f;
                break;
            case Codecs::VehicleSurfaceSlot::HeadlightLens:
                Mat.MaterialName            = "SmokedHeadlampHousing";
                Mat.Diffuse.BaseColor       = { 0.12f, 0.13f, 0.15f };
                Mat.Specular.Roughness      = 0.05f;
                Mat.Clearcoat.CoatWeight    = 0.92f;
                Mat.Clearcoat.CoatRoughness = 0.03f;
                break;
            case Codecs::VehicleSurfaceSlot::TaillightLens:
            default:
                Mat.MaterialName            = "RubyTaillampOptic";
                Mat.Diffuse.BaseColor       = { 0.36f, 0.025f, 0.028f };
                Mat.Specular.Roughness      = 0.06f;
                Mat.Clearcoat.CoatWeight    = 0.88f;
                Mat.Clearcoat.CoatRoughness = 0.035f;
                break;
        }
        return Mat;
    };
    for (std::size_t R = 0u; R < VehicleSlots.size(); ++R)
    {
        VehicleSlots[R] = OutBundle.Scene.MaterialRegister.RegisterMaterial(
            ConstructVehicleSlotMaterial(static_cast<Codecs::VehicleSurfaceSlot>(R)));
    }

    // Object 0: Ground Plane (24 m x 24 m x 0.16 m, top surface at Z = 0.0 m)
    const Mathematics::Scalar3D GroundDims   { 24.0f, 24.0f, 0.16f };
    const Mathematics::Axis3D   GroundCenter { 0.0f,  0.0f, -0.08f };
    BuildBoxGeometryAsset(OutBundle.GeometryAssets[0u], GroundDims * 0.5f);
    for (auto& Face : OutBundle.GeometryAssets[0u].Network.Faces)
    {
        Face.PartGroupOrdinal = GroundSlot;
    }
    (void)OutBundle.GeometryAssets[0u].Pyramid.BuildFromPolygonNetwork(OutBundle.GeometryAssets[0u].Network, 3u);
    {
        RigidClusterInstance GroundInst {};
        GroundInst.PyramidAsset        = &OutBundle.GeometryAssets[0u].Pyramid;
        GroundInst.WorldTranslation    = GroundCenter;
        GroundInst.PreviousTranslation = GroundCenter;
        GroundInst.UniformScale        = 1.0f;
        GroundInst.MaterialSlot        = GroundSlot;
        GroundInst.TransparentGlass    = false;
        GroundInst.NonUniformScale     = { 1.0f, 1.0f, 1.0f };
        GroundInst.LocalHalfExtents    = { GroundDims.X * 0.5f, GroundDims.Y * 0.5f, GroundDims.Z * 0.5f };
        GroundInst.AnalyticalShapeCode = 1u;
        OutBundle.Scene.ClusterInstances.push_back(GroundInst);
    }

    ShowcaseWorldAssetEntry GroundEntry {};
    GroundEntry.Title                = "GroundPlane";
    GroundEntry.StableIdentifier     = "ground-plane";
    GroundEntry.MaterialTitle        = GroundMat.MaterialName;
    GroundEntry.Subtitle             = "Box · 24.0 × 24.0 × 0.16 m · Z = 0 datum";
    GroundEntry.AuthorNotes          = "Outdoor Z=0 ground plane supporting ControlVehicle under clear sky illumination.";
    GroundEntry.CenterWorld          = GroundCenter;
    GroundEntry.DimensionsMeters     = GroundDims;
    GroundEntry.AuthoredDimensions   = GroundDims;
    GroundEntry.MaterialSlot         = GroundSlot;
    GroundEntry.ClusterInstanceIndex = 0u;
    GroundEntry.PrimitiveShape       = ShowcasePrimitiveShape::Box;
    EnsureObjectLocalSmoothTriangles(GroundEntry);
    OutBundle.Objects.push_back(std::move(GroundEntry));

    // Object 1: ControlVehicle (25,068 creased smooth-normal triangles, 4 rims + 4 tyres + body resting on Z = 0)
    Codecs::AssembledControlVehicle DecodedVehicle {};
    std::string VehicleDiag {};
    const bool VehicleDecoded = Codecs::ControlVehicleSurfaceDecoder::DecodeAssembledVehicle(
        RepoRoot, Codecs::VehicleCoordinateConvention::FrontierWorldZUp, DecodedVehicle, VehicleDiag);

    auto VehicleGeom = std::make_unique<ShowcaseGeometryAsset>();
    ShowcaseWorldAssetEntry VehicleEntry {};
    VehicleEntry.Title                = "ControlVehicle";
    VehicleEntry.StableIdentifier     = "control-vehicle";
    VehicleEntry.MaterialTitle        = "ControlVehicleMetallicPaint";
    VehicleEntry.MaterialSlot         = VehicleSlots[static_cast<std::size_t>(Codecs::VehicleSurfaceSlot::BodyCoat)];
    VehicleEntry.ClusterInstanceIndex = 1u;
    VehicleEntry.PrimitiveShape       = ShowcasePrimitiveShape::Box;

    if (VehicleDecoded && !DecodedVehicle.Triangles.empty())
    {
        const Mathematics::Axis3D Center = DecodedVehicle.BoundsCenter;
        const Mathematics::Scalar3D Span {
            std::max(0.20f, DecodedVehicle.BoundsMax.X - DecodedVehicle.BoundsMin.X),
            std::max(0.20f, DecodedVehicle.BoundsMax.Y - DecodedVehicle.BoundsMin.Y),
            std::max(0.20f, DecodedVehicle.BoundsMax.Z - DecodedVehicle.BoundsMin.Z),
        };
        VehicleEntry.CenterWorld        = Center;
        VehicleEntry.DimensionsMeters   = Span;
        VehicleEntry.AuthoredDimensions = Span;
        VehicleEntry.Subtitle           = "ControlVehicle · 25,068 tris · 11 OpenPBR slots";
        VehicleEntry.AuthorNotes        = "Decoded FCT1 ControlVehicle (Body + 4 Rims + 4 Tyres) resting tangent to Z = 0.";

        const uint32_t TriCount = static_cast<uint32_t>(DecodedVehicle.Triangles.size());
        VehicleGeom->Network.NetworkTitle = "ControlVehicle";
        VehicleGeom->Network.ReserveStorage(TriCount * 3u, TriCount * 3u, TriCount);
        VehicleEntry.LocalSmoothTriangles.reserve(TriCount);

        for (const Codecs::DecodedVehicleTriangle& Tri : DecodedVehicle.Triangles)
        {
            const uint16_t SlotMat = VehicleSlots[std::min<std::size_t>(
                static_cast<std::size_t>(Tri.SurfaceSlot),
                VehicleSlots.size() - 1u)];

            const Mathematics::Axis3D L0 = Tri.CornerA - Center;
            const Mathematics::Axis3D L1 = Tri.CornerB - Center;
            const Mathematics::Axis3D L2 = Tri.CornerC - Center;

            CachedLocalSmoothTriangle SmoothTri {};
            SmoothTri.Corner0              = L0;
            SmoothTri.Corner1              = L1;
            SmoothTri.Corner2              = L2;
            SmoothTri.Normal0              = Tri.NormalA;
            SmoothTri.Normal1              = Tri.NormalB;
            SmoothTri.Normal2              = Tri.NormalC;
            SmoothTri.MaterialSlotOverride = SlotMat;
            VehicleEntry.LocalSmoothTriangles.push_back(SmoothTri);

            const uint32_t V0 = VehicleGeom->Network.AppendVertex(L0);
            const uint32_t V1 = VehicleGeom->Network.AppendVertex(L1);
            const uint32_t V2 = VehicleGeom->Network.AppendVertex(L2);
            VehicleGeom->Network.Vertices[V0].Normal = Tri.NormalA;
            VehicleGeom->Network.Vertices[V1].Normal = Tri.NormalB;
            VehicleGeom->Network.Vertices[V2].Normal = Tri.NormalC;

            const std::array<uint32_t, 3u> Loop {{ V0, V1, V2 }};
            (void)VehicleGeom->Network.AppendFace(Loop, {}, {}, 0u, SlotMat);
        }
        (void)VehicleGeom->Pyramid.BuildFromPolygonNetwork(VehicleGeom->Network, 5u);
        const uint16_t GlassSlot = VehicleSlots[static_cast<std::size_t>(Codecs::VehicleSurfaceSlot::VehicleGlass)];
        VehicleGeom->Pyramid.ConfigureMaterialCoarsestAllowedLevel(static_cast<uint8_t>(GlassSlot & 0xFFu), 2u);
    }
    else
    {
        const Mathematics::Scalar3D FallbackSpan { 4.48f, 1.94f, 1.32f };
        VehicleEntry.CenterWorld        = { 0.0f, 0.0f, 0.66f };
        VehicleEntry.DimensionsMeters   = FallbackSpan;
        VehicleEntry.AuthoredDimensions = FallbackSpan;
        VehicleEntry.Subtitle           = "Vehicle Proxy Box";
        BuildBoxGeometryAsset(*VehicleGeom, FallbackSpan * 0.5f);
        EnsureObjectLocalSmoothTriangles(VehicleEntry);
    }

    {
        RigidClusterInstance VehicleInst {};
        VehicleInst.PyramidAsset        = &VehicleGeom->Pyramid;
        VehicleInst.WorldTranslation    = VehicleEntry.CenterWorld;
        VehicleInst.PreviousTranslation = VehicleEntry.CenterWorld;
        VehicleInst.UniformScale        = 1.0f;
        VehicleInst.MaterialSlot        = VehicleEntry.MaterialSlot;
        VehicleInst.TransparentGlass    = false;
        VehicleInst.RotationXDegrees    = VehicleEntry.RotationXDegrees;
        VehicleInst.RotationYDegrees    = VehicleEntry.RotationYDegrees;
        VehicleInst.RotationZDegrees    = VehicleEntry.RotationZDegrees;
        VehicleInst.NonUniformScale     = { 1.0f, 1.0f, 1.0f };
        VehicleInst.LocalHalfExtents    = {
            std::max(0.05f, VehicleEntry.AuthoredDimensions.X * 0.5f),
            std::max(0.05f, VehicleEntry.AuthoredDimensions.Y * 0.5f),
            std::max(0.05f, VehicleEntry.AuthoredDimensions.Z * 0.5f),
        };
        VehicleInst.AnalyticalShapeCode = 1u;
        OutBundle.Scene.ClusterInstances.push_back(VehicleInst);
    }
    OutBundle.DynamicGeometryAssets.push_back(std::move(VehicleGeom));
    OutBundle.Objects.push_back(std::move(VehicleEntry));

    // Clear Sky & Crisp Daylight Sun (Zero Clouds, Zero Fog, Zero Indoor Area Lights)
    auto& Atmo = OutBundle.Scene.Atmosphere;
    Atmo.Medium.AtmosphereEnabled             = true;
    Atmo.Solar.SolarEnabled                   = true;
    Atmo.Solar.CycleAnimationEnabled          = false;
    Atmo.Solar.LocalHours                     = 10.5f;
    Atmo.Clouds.CloudsEnabled                 = false;
    Atmo.Clouds.FollowWindEnabled             = false;
    Atmo.Clouds.WindSpeedMetersPerSecond      = 0.0f;
    Atmo.Clouds.CloudRenderScale              = 1.00f;
    Atmo.Clouds.CloudMarchSteps               = 64u;
    Atmo.Clouds.CloudShadow.ShadowEnabled     = false;
    Atmo.LocalCloud.LocalEnabled              = false;
    Atmo.LocalCloud.FollowWindEnabled         = false;
    Atmo.Moons[0].Visible                     = false;
    Atmo.Stars.StarfieldEnabled               = false;

    const auto SolarSolved = CelestialEphemerisSolver::SolveSolarEphemeris(Atmo.Solar);
    OutBundle.Scene.Sun.DirectionToSun          = SolarSolved.WorldDirectionToSun;
    OutBundle.Scene.Sun.SolarIrradiance         = { 5.40f, 5.12f, 4.72f };
    OutBundle.Scene.Sun.SunAngularRadiusRadians = 0.0093f;
    OutBundle.Scene.Sun.RtxSamplesPerPixel      = 4u;
    OutBundle.Scene.SkyRadiance                 = { 0.42f, 0.58f, 0.88f };
    OutBundle.Scene.AreaLights.clear();
    OutBundle.Scene.PointLights.clear();
    OutBundle.Scene.PhotometricRadiators.clear();
    OutBundle.Scene.PhotometricProfiles.clear();

    RebuildShowcaseSceneAcceleration(OutBundle);

    // 3/4 Automotive Hero Camera
    OutBundle.EditorCamera.CameraOrigin       = { 4.85f, -4.15f, 1.68f };
    OutBundle.EditorCamera.TargetPoint        = { 0.10f,  0.00f, 0.62f };
    OutBundle.EditorCamera.WorldUpAxis        = { 0.00f,  0.00f, 1.00f };
    OutBundle.EditorCamera.VerticalFovRadians = 38.0f * Constants::DegToRadFloat;
    OutBundle.EditorCamera.NearClipMeters     = 0.12f;
    OutBundle.EditorCamera.FarClipMeters      = 5000.0f;
    OutBundle.EditorCamera.ViewportWidthPx    = std::max(1u, ViewportWidthPx);
    OutBundle.EditorCamera.ViewportHeightPx   = std::max(1u, ViewportHeightPx);
}

//------------------------------------------------------------------------------------------------------------------------
//                                           OUTLINER REGISTRATION & SYNC
//------------------------------------------------------------------------------------------------------------------------

void RegisterShowcaseGalleryInOutliner(
    OutlinerPanel&            TargetOutliner,
    ShowcaseWorldSceneBundle& InOutBundle,
    bool                      PreserveConstructTemplates)
{
    TargetOutliner.ClearAll();

    uint32_t BoxTemplateOrd    = 0u;
    uint32_t SphereTemplateOrd = 1u;
    uint32_t LightTemplateOrd  = 2u;
    uint32_t CameraTemplateOrd = 3u;

    if (!PreserveConstructTemplates)
    {
        const std::array<OutlinerConstructTemplate, 7u> Templates = {{
            { "Add Box Geometry",      "Box Specimen",      "Geometry", "Box · OpenPBR Surface",      ConstructSlotCategory::GeometryVolume, "geometry:box"       },
            { "Add Sphere Geometry",   "Sphere Specimen",   "Geometry", "Sphere · OpenPBR Surface",   ConstructSlotCategory::GeometryVolume, "geometry:sphere"    },
            { "Add Cylinder Geometry", "Cylinder Specimen", "Geometry", "Cylinder · OpenPBR Surface", ConstructSlotCategory::GeometryVolume, "geometry:cylinder"  },
            { "Add Cone Geometry",     "Cone Specimen",     "Geometry", "Cone · OpenPBR Surface",     ConstructSlotCategory::GeometryVolume, "geometry:cone"      },
            { "Add Torus Geometry",    "Torus Specimen",    "Geometry", "Torus · OpenPBR Surface",    ConstructSlotCategory::GeometryVolume, "geometry:torus"     },
            { "Add Area Light",        "Area Quad Light",   "Lights",   "LTC Polygonal Quad Light",   ConstructSlotCategory::PointLuminaire, "light:area"         },
            { "Add Scene Camera",      "Scene Camera",      "Camera",   "Perspective Optical Camera", ConstructSlotCategory::OpticsCamera,   "camera:perspective" },
        }};
        TargetOutliner.ConfigureConstructTemplates(Templates);
        LightTemplateOrd  = 5u;
        CameraTemplateOrd = 6u;
    }
    else
    {
        // Locate geometry / light / camera templates inside caller-configured list
        const auto Existing = TargetOutliner.QueryConstructTemplates();
        for (uint32_t Idx = 0u; Idx < static_cast<uint32_t>(Existing.size()); ++Idx)
        {
            if (Existing[Idx].Category == ConstructSlotCategory::GeometryVolume && ContainsCaseInsensitive(Existing[Idx].DefaultTitle, "Box"))
            {
                BoxTemplateOrd = Idx;
            }
            else if (Existing[Idx].Category == ConstructSlotCategory::GeometryVolume && ContainsCaseInsensitive(Existing[Idx].DefaultTitle, "Sphere"))
            {
                SphereTemplateOrd = Idx;
            }
            else if (Existing[Idx].Category == ConstructSlotCategory::PointLuminaire)
            {
                LightTemplateOrd = Idx;
            }
            else if (Existing[Idx].Category == ConstructSlotCategory::OpticsCamera)
            {
                CameraTemplateOrd = Idx;
            }
        }
    }

    // Reset all scene-bound Outliner tokens before registering ONLY objects that genuinely exist in the World
    InOutBundle.ShowcaseFolderToken   = {};
    InOutBundle.CamerasFolderToken    = {};
    InOutBundle.EditorCameraToken     = {};
    InOutBundle.WorldFolderToken      = {};
    InOutBundle.SunEmitterToken       = {};
    InOutBundle.MoonBodyToken         = {};
    InOutBundle.StarfieldToken        = {};
    InOutBundle.VolumetricCloudsToken = {};
    InOutBundle.LocalCloudToken       = {};
    InOutBundle.LightingFolderToken   = {};
    InOutBundle.CeilingSoftboxToken   = {};

    if (!InOutBundle.Objects.empty())
    {
        InOutBundle.ShowcaseFolderToken = TargetOutliner.ConstructFolder("Showcase");
        if (OutlinerRecordEntry* Folder = TargetOutliner.AccessEntry(InOutBundle.ShowcaseFolderToken))
        {
            Folder->FolderTint  = WorkspaceSurfaceColors::ShowcaseSage;
            Folder->Subtitle    = (InOutBundle.Objects.size() == 1u)
                ? "Scene · Ground Plane"
                : "Scene · World Geometry";
            Folder->AuthorNotes = "Scene geometry collection.";
            Folder->Expanded    = true;
        }
    }

    std::unordered_map<std::string, OutlinerSlotToken> SlotByStableId {};
    SlotByStableId.reserve(InOutBundle.Objects.size());

    for (ShowcaseWorldAssetEntry& Obj : InOutBundle.Objects)
    {
        const OutlinerSlotToken Slot = TargetOutliner.ConstructFromTemplate(
            Obj.SphericalPrimitive ? SphereTemplateOrd : BoxTemplateOrd,
            InOutBundle.ShowcaseFolderToken);
        Obj.SlotToken = Slot;
        if (!Obj.StableIdentifier.empty() && Slot.Valid())
        {
            SlotByStableId.emplace(Obj.StableIdentifier, Slot);
        }

        if (OutlinerRecordEntry* Entry = TargetOutliner.AccessEntry(Slot))
        {
            Entry->Category                    = ConstructSlotCategory::GeometryVolume;
            Entry->Title                       = Obj.Title;
            Entry->CategoryLabel               = "Geometry · " + Obj.MaterialTitle;
            Entry->Subtitle                    = Obj.Subtitle;
            Entry->DomainTag                   = Obj.SphericalPrimitive ? "geom:primitive" : "geom:native";
            Entry->AuthorNotes                 = Obj.AuthorNotes;
            Entry->PositionX                   = Obj.CenterWorld.X;
            Entry->PositionY                   = Obj.CenterWorld.Y;
            Entry->PositionZ                   = Obj.CenterWorld.Z;
            Entry->RotationX                   = Obj.RotationXDegrees;
            Entry->RotationY                   = Obj.RotationYDegrees;
            Entry->RotationZ                   = Obj.RotationZDegrees;
            Entry->ScaleX                      = Obj.DimensionsMeters.X;
            Entry->ScaleY                      = Obj.DimensionsMeters.Y;
            Entry->ScaleZ                      = Obj.DimensionsMeters.Z;
            Entry->VisibilityEnabled           = true;
            Entry->CastShadows                 = !Obj.GlassShell;
            Entry->BoundClusterInstanceOrdinal = Obj.ClusterInstanceIndex;
        }
    }

    // Restore authored ParentStableIdentifier links (and smart rig/chassis fallbacks for legacy scenes)
    for (std::size_t ObjIdx = 0u; ObjIdx < InOutBundle.Objects.size(); ++ObjIdx)
    {
        const ShowcaseWorldAssetEntry& Obj = InOutBundle.Objects[ObjIdx];
        if (!Obj.SlotToken.Valid())
        {
            continue;
        }
        if (!Obj.ParentStableIdentifier.empty())
        {
            if (auto It = SlotByStableId.find(Obj.ParentStableIdentifier); It != SlotByStableId.end() && It->second.Valid())
            {
                (void)TargetOutliner.AttachToEnclosure(Obj.SlotToken, It->second);
                continue;
            }
        }
        // Fallback auto-assembly for scenes loaded from older .WorldSpace files before ParentStableIdentifier
        const bool IsWheel = ContainsCaseInsensitive(Obj.Title, "Wheel FL") ||
                             ContainsCaseInsensitive(Obj.Title, "Wheel FR") ||
                             ContainsCaseInsensitive(Obj.Title, "Wheel RL") ||
                             ContainsCaseInsensitive(Obj.Title, "Wheel RR") ||
                             ContainsCaseInsensitive(Obj.Title, "_Wheel");
        if (IsWheel)
        {
            float BestDist = 3.2f;
            OutlinerSlotToken BestParent {};
            for (std::size_t CandIdx = 0u; CandIdx < InOutBundle.Objects.size(); ++CandIdx)
            {
                if (CandIdx == ObjIdx) continue;
                const auto& Cand = InOutBundle.Objects[CandIdx];
                if (ContainsCaseInsensitive(Cand.Title, "Wheel")) continue;
                const float Dist = Mathematics::EvaluateLength(Cand.CenterWorld - Obj.CenterWorld);
                if (Dist < BestDist &&
                    (ContainsCaseInsensitive(Cand.Title, "Hero") ||
                     ContainsCaseInsensitive(Cand.Title, "Coupe") ||
                     ContainsCaseInsensitive(Cand.Title, "GT") ||
                     ContainsCaseInsensitive(Cand.Title, "Tourer") ||
                     ContainsCaseInsensitive(Cand.Title, "Vehicle")))
                {
                    BestDist   = Dist;
                    BestParent = Cand.SlotToken;
                }
            }
            if (BestParent.Valid())
            {
                (void)TargetOutliner.AttachToEnclosure(Obj.SlotToken, BestParent);
            }
            continue;
        }

        const bool IsMountedHead =
            (Obj.CenterWorld.Z > 0.70f && Obj.CenterWorld.Z < 3.20f) &&
            !ContainsCaseInsensitive(Obj.Title, "Tripod") &&
            !ContainsCaseInsensitive(Obj.Title, "Stand") &&
            (ContainsCaseInsensitive(Obj.Title, "Fixture") ||
             ContainsCaseInsensitive(Obj.Title, "Modifier") ||
             ContainsCaseInsensitive(Obj.Title, "Camera") ||
             ContainsCaseInsensitive(Obj.Title, "Umbrella"));
        if (IsMountedHead)
        {
            float BestHoriz = 0.42f;
            OutlinerSlotToken BestStand {};
            for (std::size_t CandIdx = 0u; CandIdx < InOutBundle.Objects.size(); ++CandIdx)
            {
                if (CandIdx == ObjIdx) continue;
                const auto& Cand = InOutBundle.Objects[CandIdx];
                if (!ContainsCaseInsensitive(Cand.Title, "Tripod") &&
                    !ContainsCaseInsensitive(Cand.Title, "Stand"))
                {
                    continue;
                }
                const float Horiz = std::hypot(Cand.CenterWorld.X - Obj.CenterWorld.X, Cand.CenterWorld.Y - Obj.CenterWorld.Y);
                if (Horiz < BestHoriz && Cand.CenterWorld.Z < 0.35f)
                {
                    BestHoriz = Horiz;
                    BestStand = Cand.SlotToken;
                }
            }
            if (BestStand.Valid())
            {
                (void)TargetOutliner.AttachToEnclosure(Obj.SlotToken, BestStand);
            }
        }
    }

    InOutBundle.CamerasFolderToken = TargetOutliner.ConstructFolder("Cameras");
    if (OutlinerRecordEntry* Folder = TargetOutliner.AccessEntry(InOutBundle.CamerasFolderToken))
    {
        Folder->FolderTint  = ColorRgba{ 126, 178, 224, 255 };
        Folder->Subtitle    = "Editor & scene cameras";
        Folder->AuthorNotes = "Permanent Editor Camera synchronized 1:1 with Frontier viewport.";
        Folder->Expanded    = true;
    }

    InOutBundle.EditorCameraToken = TargetOutliner.ConstructFromTemplate(CameraTemplateOrd, InOutBundle.CamerasFolderToken);
    if (OutlinerRecordEntry* CamEntry = TargetOutliner.AccessEntry(InOutBundle.EditorCameraToken))
    {
        CamEntry->Category          = ConstructSlotCategory::OpticsCamera;
        CamEntry->Title             = "Editor Camera";
        CamEntry->CategoryLabel     = "Scene / Cameras";
        CamEntry->Subtitle          = "Editor · permanent · 43.0 deg FOV";
        CamEntry->DomainTag         = "camera:perspective";
        CamEntry->AuthorNotes       = "Target (0.00, 0.55, 0.15) m · Near 0.15 m · Far 60.0 m · Exposure 1.35x.";
        CamEntry->PositionX         = InOutBundle.EditorCamera.CameraOrigin.X;
        CamEntry->PositionY         = InOutBundle.EditorCamera.CameraOrigin.Y;
        CamEntry->PositionZ         = InOutBundle.EditorCamera.CameraOrigin.Z;
        CamEntry->RotationX         = -3.8f;
        CamEntry->RotationY         = 0.0f;
        CamEntry->RotationZ         = 0.0f;
        CamEntry->ScaleX            = 1.0f;
        CamEntry->ScaleY            = 1.0f;
        CamEntry->ScaleZ            = 1.0f;
        CamEntry->VisibilityEnabled = true;
        CamEntry->CastShadows       = false;
    }

    // Strict World-Existence Invariant: ONLY register environment entries that actually exist in Scene.Atmosphere!
    const auto& Atmo = InOutBundle.Scene.Atmosphere;
    bool AnyMoonVisible = false;
    for (const auto& M : Atmo.Moons)
    {
        if (M.Visible)
        {
            AnyMoonVisible = true;
            break;
        }
    }
    const bool AnyEnvironmentBody =
        Atmo.Medium.AtmosphereEnabled ||
        Atmo.Solar.SolarEnabled ||
        AnyMoonVisible ||
        Atmo.Stars.StarfieldEnabled ||
        Atmo.Clouds.CloudsEnabled ||
        Atmo.LocalCloud.LocalEnabled;

    if (AnyEnvironmentBody)
    {
        InOutBundle.WorldFolderToken = TargetOutliner.ConstructFolder("World");
        if (OutlinerRecordEntry* Folder = TargetOutliner.AccessEntry(InOutBundle.WorldFolderToken))
        {
            Folder->FolderTint  = WorkspaceSurfaceColors::ShowcaseWarmGold;
            Folder->Subtitle    = "Active world environment";
            Folder->DomainTag   = "env:folder";
            Folder->AuthorNotes = "Contains only environment instances that genuinely exist in the active WorldScene.";
            Folder->Expanded    = true;
        }
    }

    if (Atmo.Medium.AtmosphereEnabled)
    {
        OutlinerRecordEntry AtmoRecord{};
        AtmoRecord.EnclosingToken     = InOutBundle.WorldFolderToken;
        AtmoRecord.Category           = ConstructSlotCategory::LayerGroup;
        AtmoRecord.Title              = "Atmosphere";
        AtmoRecord.CategoryLabel      = "World / Atmosphere";
        AtmoRecord.Subtitle           = "Atmosphere";
        AtmoRecord.DomainTag          = "env:atmosphere";
        AtmoRecord.AuthorNotes        = "Physical Rayleigh/Mie/Ozone atmospheric scattering medium.";
        AtmoRecord.VisibilityEnabled  = true;
        AtmoRecord.CastShadows        = false;
        AtmoRecord.DuplicateProtected = true;
        AtmoRecord.DuplicateReason    = "Atmosphere is a world singleton";
        (void)TargetOutliner.ConstructDirectEntry(std::move(AtmoRecord));
    }

    if (Atmo.Solar.SolarEnabled)
    {
        InOutBundle.SunEmitterToken = TargetOutliner.ConstructFromTemplate(LightTemplateOrd, InOutBundle.WorldFolderToken);
        if (OutlinerRecordEntry* SunEntry = TargetOutliner.AccessEntry(InOutBundle.SunEmitterToken))
        {
            SunEntry->Category          = ConstructSlotCategory::PointLuminaire;
            SunEntry->Title             = "Sun";
            SunEntry->CategoryLabel     = "World / Solar Light";
            SunEntry->Subtitle          = "Solar ephemeris & direct disc";
            SunEntry->DomainTag         = "env:sun";
            SunEntry->AuthorNotes       = "3.91 mm/tx GTX Contact-Clip + BVH4 Penumbra directional sun and physical SkyView LUT driver.";
            SunEntry->PositionX         = InOutBundle.Scene.Sun.DirectionToSun.X;
            SunEntry->PositionY         = InOutBundle.Scene.Sun.DirectionToSun.Y;
            SunEntry->PositionZ         = InOutBundle.Scene.Sun.DirectionToSun.Z;
            SunEntry->VisibilityEnabled = true;
            SunEntry->CastShadows       = true;
        }
    }

    for (uint32_t SlotIdx = 0u; SlotIdx < static_cast<uint32_t>(Atmo.Moons.size()); ++SlotIdx)
    {
        if (!Atmo.Moons[SlotIdx].Visible)
        {
            continue;
        }
        const OutlinerSlotToken MoonTok = TargetOutliner.ConstructFromTemplate(LightTemplateOrd, InOutBundle.WorldFolderToken);
        if (!InOutBundle.MoonBodyToken.Valid())
        {
            InOutBundle.MoonBodyToken = MoonTok;
        }
        if (OutlinerRecordEntry* MoonEntry = TargetOutliner.AccessEntry(MoonTok))
        {
            MoonEntry->Category          = ConstructSlotCategory::LayerGroup;
            MoonEntry->Title             = (SlotIdx == 0u) ? "Moon" : ("Moon " + std::to_string(SlotIdx + 1u));
            MoonEntry->CategoryLabel     = "World / Lunar Disc";
            MoonEntry->Subtitle          = "Celestial";
            MoonEntry->DomainTag         = "env:moon";
            MoonEntry->AuthorNotes       = "Multi-slot lunar disc (6 presets: Luna, Ember, Glacier, Sulfur, Shroud, Shard).";
            MoonEntry->VisibilityEnabled = true;
            MoonEntry->CastShadows       = false;
        }
    }

    if (Atmo.Stars.StarfieldEnabled)
    {
        InOutBundle.StarfieldToken = TargetOutliner.ConstructFromTemplate(LightTemplateOrd, InOutBundle.WorldFolderToken);
        if (OutlinerRecordEntry* StarsEntry = TargetOutliner.AccessEntry(InOutBundle.StarfieldToken))
        {
            StarsEntry->Category          = ConstructSlotCategory::LayerGroup;
            StarsEntry->Title             = "Stars";
            StarsEntry->CategoryLabel     = "World / Starfield";
            StarsEntry->Subtitle          = "Limiting 5.5 mag · scintillation";
            StarsEntry->DomainTag         = "env:stars";
            StarsEntry->AuthorNotes       = "Deterministic nocturnal starfield modulated by limiting magnitude and atmospheric scintillation.";
            StarsEntry->VisibilityEnabled = true;
            StarsEntry->CastShadows       = false;
        }
    }

    if (Atmo.Clouds.CloudsEnabled)
    {
        InOutBundle.VolumetricCloudsToken = TargetOutliner.ConstructFromTemplate(LightTemplateOrd, InOutBundle.WorldFolderToken);
        if (OutlinerRecordEntry* CloudsEntry = TargetOutliner.AccessEntry(InOutBundle.VolumetricCloudsToken))
        {
            CloudsEntry->Category          = ConstructSlotCategory::LayerGroup;
            CloudsEntry->Title             = "Volumetric Clouds";
            CloudsEntry->CategoryLabel     = "World / Volumetric Clouds";
            CloudsEntry->Subtitle          = "Cumulus · 34% cover · 1.40 km floor";
            CloudsEntry->DomainTag         = "env:clouds";
            CloudsEntry->AuthorNotes       = "Raymarched 3D FBM cloud deck with dual-lobe Henyey-Greenstein and Beer-Powder self-shadowing.";
            CloudsEntry->VisibilityEnabled = true;
            CloudsEntry->CastShadows       = Atmo.Clouds.CloudShadow.ShadowEnabled;
        }
    }

    if (Atmo.LocalCloud.LocalEnabled)
    {
        InOutBundle.LocalCloudToken = TargetOutliner.ConstructFromTemplate(LightTemplateOrd, InOutBundle.WorldFolderToken);
        if (OutlinerRecordEntry* LocalEntry = TargetOutliner.AccessEntry(InOutBundle.LocalCloudToken))
        {
            LocalEntry->Category          = ConstructSlotCategory::LayerGroup;
            LocalEntry->Title             = "Local Cloud";
            LocalEntry->CategoryLabel     = "World / Local Cloud Volume";
            LocalEntry->Subtitle          = "Bounded 3D cloud box · 200x200x100 m";
            LocalEntry->DomainTag         = "env:local-cloud";
            LocalEntry->AuthorNotes       = "Spatially bounded 3D FBM cloud box in world meters.";
            LocalEntry->VisibilityEnabled = true;
            LocalEntry->CastShadows       = false;
        }
    }

    auto FindCoupledLuminaireDiffuserEntry = [&](const Mathematics::Axis3D& LightPos) -> int32_t
    {
        int32_t BestIdx  = -1;
        float   BestDist = 1.15f;
        for (std::size_t ObjIdx = 0u; ObjIdx < InOutBundle.Objects.size(); ++ObjIdx)
        {
            const auto& Obj = InOutBundle.Objects[ObjIdx];
            // Couple only architectural overhead/ceiling diffuser banks so floor-standing tripod light props stay visible with emissives
            const bool OverheadDiffuserTitle =
                ContainsCaseInsensitive(Obj.Title, "softbox") ||
                ContainsCaseInsensitive(Obj.Title, "diffuser") ||
                ContainsCaseInsensitive(Obj.Title, "light bank") ||
                ContainsCaseInsensitive(Obj.Title, "skylight") ||
                ContainsCaseInsensitive(Obj.Title, "ceiling");
            if (!OverheadDiffuserTitle)
            {
                continue;
            }
            const float Dist = Mathematics::EvaluateLength(Obj.CenterWorld - LightPos);
            if (Dist < BestDist)
            {
                BestDist = Dist;
                BestIdx  = static_cast<int32_t>(ObjIdx);
            }
        }
        return BestIdx;
    };

    InOutBundle.AreaLightBindings.clear();
    InOutBundle.PhotometricLightBindings.clear();
    InOutBundle.CeilingSoftboxToken = {};

    if (!InOutBundle.Scene.AreaLights.empty() || !InOutBundle.Scene.PhotometricRadiators.empty())
    {
        InOutBundle.LightingFolderToken = TargetOutliner.ConstructFolder("Lights");
        if (OutlinerRecordEntry* Folder = TargetOutliner.AccessEntry(InOutBundle.LightingFolderToken))
        {
            Folder->FolderTint  = ColorRgba{ 226, 152, 128, 255 };
            Folder->Subtitle    = "Analytic LTC & IES luminaires";
            Folder->AuthorNotes = "Clipped-horizon polygonal quad lights & measured photometric IES radiators.";
            Folder->Expanded    = true;
        }

        for (uint32_t LightIdx = 0u; LightIdx < static_cast<uint32_t>(InOutBundle.Scene.AreaLights.size()); ++LightIdx)
        {
            const auto& Softbox = InOutBundle.Scene.AreaLights[LightIdx];
            const OutlinerSlotToken LightSlot =
                TargetOutliner.ConstructFromTemplate(
                    LightTemplateOrd,
                    InOutBundle.LightingFolderToken);
            if (LightIdx == 0u)
            {
                InOutBundle.CeilingSoftboxToken = LightSlot;
            }
            if (OutlinerRecordEntry* LightEntry = TargetOutliner.AccessEntry(LightSlot))
            {
                LightEntry->Category          = ConstructSlotCategory::PointLuminaire;
                LightEntry->Title             = (LightIdx == 0u && InOutBundle.Scene.AreaLights.size() == 1u)
                    ? "Ceiling Softbox"
                    : ("Area Softbox " + std::to_string(LightIdx + 1u));
                LightEntry->CategoryLabel     = "Lighting / LTC Area Quad";
                LightEntry->Subtitle          = "LTC Quad · " +
                    std::to_string(static_cast<int>(std::round(Softbox.HalfWidthMeters * 20.0f)) / 10.0).substr(0, 4) +
                    " × " +
                    std::to_string(static_cast<int>(std::round(Softbox.HalfHeightMeters * 20.0f)) / 10.0).substr(0, 4) + " m";
                LightEntry->DomainTag         = "light:area";
                LightEntry->AuthorNotes       = "Polygonal LTC area luminaire illuminating scene surfaces.";
                const Mathematics::Axis3D UnitX = Mathematics::NormalizeAxis(Softbox.RightTangent, { 1.0f, 0.0f, 0.0f });
                const Mathematics::Axis3D RawY  = Softbox.UpBitangent - UnitX * Mathematics::EvaluateDot(Softbox.UpBitangent, UnitX);
                const Mathematics::Axis3D UnitY = Mathematics::NormalizeAxis(RawY, { 0.0f, 1.0f, 0.0f });
                const Mathematics::Axis3D UnitZ = Mathematics::NormalizeAxis(Mathematics::EvaluateCross(UnitX, UnitY), { 0.0f, 0.0f, 1.0f });
                const Mathematics::Axis3D LightEuler = Mathematics::ExtractEulerZyxDegreesFromBasis(UnitX, UnitY, UnitZ);

                LightEntry->PositionX         = Softbox.CenterWorld.X;
                LightEntry->PositionY         = Softbox.CenterWorld.Y;
                LightEntry->PositionZ         = Softbox.CenterWorld.Z;
                LightEntry->RotationX         = LightEuler.X;
                LightEntry->RotationY         = LightEuler.Y;
                LightEntry->RotationZ         = LightEuler.Z;
                LightEntry->ScaleX            = Softbox.HalfWidthMeters * 2.0f;
                LightEntry->ScaleY            = Softbox.HalfHeightMeters * 2.0f;
                LightEntry->ScaleZ            = 1.0f;
                LightEntry->VisibilityEnabled = true;
                LightEntry->CastShadows       = false;

                InOutBundle.AreaLightBindings.push_back({
                    LightSlot,
                    LightIdx,
                    Softbox.EmittedRadiance,
                    FindCoupledLuminaireDiffuserEntry(Softbox.CenterWorld),
                    false,
                });
            }
        }

        for (uint32_t RadIdx = 0u; RadIdx < static_cast<uint32_t>(InOutBundle.Scene.PhotometricRadiators.size()); ++RadIdx)
        {
            const auto& Radiator = InOutBundle.Scene.PhotometricRadiators[RadIdx];
            const OutlinerSlotToken RadSlot =
                TargetOutliner.ConstructFromTemplate(
                    LightTemplateOrd,
                    InOutBundle.LightingFolderToken);
            if (OutlinerRecordEntry* RadEntry = TargetOutliner.AccessEntry(RadSlot))
            {
                RadEntry->Category          = ConstructSlotCategory::PointLuminaire;
                RadEntry->Title             = "Photometric Luminaire " + std::to_string(RadIdx + 1u);
                RadEntry->CategoryLabel     = "Lighting / Photometric IES";
                RadEntry->Subtitle          = "IES Profile #" + std::to_string(Radiator.ProfileOrdinal);
                RadEntry->DomainTag         = "light:photometric";
                RadEntry->AuthorNotes       = "Measured candela distribution luminaire.";
                const Mathematics::Axis3D UnitZ = Mathematics::NormalizeAxis(Radiator.BeamAxis * -1.0f, { 0.0f, 0.0f, 1.0f });
                const Mathematics::Axis3D RawX  = Radiator.ZeroAzimuthAxis - UnitZ * Mathematics::EvaluateDot(Radiator.ZeroAzimuthAxis, UnitZ);
                const Mathematics::Axis3D UnitX = Mathematics::NormalizeAxis(RawX, { 1.0f, 0.0f, 0.0f });
                const Mathematics::Axis3D UnitY = Mathematics::NormalizeAxis(Mathematics::EvaluateCross(UnitZ, UnitX), { 0.0f, 1.0f, 0.0f });
                const Mathematics::Axis3D RadEuler = Mathematics::ExtractEulerZyxDegreesFromBasis(UnitX, UnitY, UnitZ);

                RadEntry->PositionX         = Radiator.PositionWorld.X;
                RadEntry->PositionY         = Radiator.PositionWorld.Y;
                RadEntry->PositionZ         = Radiator.PositionWorld.Z;
                RadEntry->RotationX         = RadEuler.X;
                RadEntry->RotationY         = RadEuler.Y;
                RadEntry->RotationZ         = RadEuler.Z;
                RadEntry->ScaleX            = 1.0f;
                RadEntry->ScaleY            = 1.0f;
                RadEntry->ScaleZ            = 1.0f;
                RadEntry->VisibilityEnabled = true;
                RadEntry->CastShadows       = false;

                InOutBundle.PhotometricLightBindings.push_back({
                    RadSlot,
                    RadIdx,
                    Radiator.PeakIntensityRgb,
                    FindCoupledLuminaireDiffuserEntry(Radiator.PositionWorld),
                    false,
                });
            }
        }
    }

    OutlinerFooterReadings Footer {};
    Footer.RealtimeText  = "60 fps";
    Footer.QualityText   = "GTX Tier 1";
    Footer.PrimarySlot   = "Sun 46°";
    Footer.SecondarySlot = InOutBundle.Scene.AreaLights.empty() ? "Clear Sky" : "LTC 1";
    char CamBuffer[48]{};
    std::snprintf(
        CamBuffer,
        sizeof(CamBuffer),
        "%.1f, %.1f, %.1f",
        InOutBundle.EditorCamera.CameraOrigin.X,
        InOutBundle.EditorCamera.CameraOrigin.Y,
        InOutBundle.EditorCamera.CameraOrigin.Z);
    Footer.CameraText = CamBuffer;
    TargetOutliner.ConfigureFooterReadings(Footer);

    InOutBundle.HierarchyPoseSnapshots.clear();
    for (const OutlinerRecordEntry& Rec : TargetOutliner.QueryEntries())
    {
        if (Rec.Category == ConstructSlotCategory::Folder ||
            Rec.Category == ConstructSlotCategory::LayerGroup ||
            !Rec.Token.Valid())
        {
            continue;
        }
        InOutBundle.HierarchyPoseSnapshots.push_back(ShowcaseHierarchyPoseSnapshot {
            Rec.Token,
            { Rec.PositionX, Rec.PositionY, Rec.PositionZ },
            { Rec.RotationX, Rec.RotationY, Rec.RotationZ },
            { std::max(0.02f, Rec.ScaleX), std::max(0.02f, Rec.ScaleY), std::max(0.02f, Rec.ScaleZ) },
        });
    }

    if (InOutBundle.Objects.size() > 6u && InOutBundle.Objects[6u].SlotToken.Valid())
    {
        TargetOutliner.SelectSingle(InOutBundle.Objects[6u].SlotToken);
    }
    else if (InOutBundle.Objects.size() > 1u && InOutBundle.Objects[1u].SlotToken.Valid())
    {
        TargetOutliner.SelectSingle(InOutBundle.Objects[1u].SlotToken);
    }
    else if (!InOutBundle.Objects.empty() && InOutBundle.Objects[0u].SlotToken.Valid())
    {
        TargetOutliner.SelectSingle(InOutBundle.Objects[0u].SlotToken);
    }
}

void RebuildShowcaseSceneAcceleration(ShowcaseWorldSceneBundle& InOutBundle)
{
    std::size_t TotalTriangleCount = 0u;
    for (ShowcaseWorldAssetEntry& Obj : InOutBundle.Objects)
    {
        if (Obj.ClusterInstanceIndex >= InOutBundle.Scene.ClusterInstances.size())
        {
            continue;
        }
        const auto& Inst = InOutBundle.Scene.ClusterInstances[Obj.ClusterInstanceIndex];
        if (Inst.UniformScale <= 1.0e-4f || Obj.GlassShell)
        {
            continue;
        }
        EnsureObjectLocalSmoothTriangles(Obj);
        TotalTriangleCount += Obj.LocalSmoothTriangles.size();
    }

    std::vector<SpatialAcceleration::RayTrianglePrimitive>  WorldPrims;
    std::vector<SpatialAcceleration::TriangleSmoothNormals> WorldNormals;
    WorldPrims.reserve(std::max<std::size_t>(12u, TotalTriangleCount));
    WorldNormals.reserve(std::max<std::size_t>(12u, TotalTriangleCount));

    uint32_t PrimCounter = 0u;
    for (ShowcaseWorldAssetEntry& Obj : InOutBundle.Objects)
    {
        if (Obj.ClusterInstanceIndex >= InOutBundle.Scene.ClusterInstances.size())
        {
            continue;
        }
        const auto& Inst = InOutBundle.Scene.ClusterInstances[Obj.ClusterInstanceIndex];
        if (Inst.UniformScale <= 1.0e-4f || Obj.GlassShell || Obj.LocalSmoothTriangles.empty())
        {
            continue;
        }

        const Mathematics::Axis3D Scale3 {
            Inst.UniformScale * std::max(1.0e-4f, Inst.NonUniformScale.X),
            Inst.UniformScale * std::max(1.0e-4f, Inst.NonUniformScale.Y),
            Inst.UniformScale * std::max(1.0e-4f, Inst.NonUniformScale.Z),
        };
        const Mathematics::Axis3D EulerDeg { Obj.RotationXDegrees, Obj.RotationYDegrees, Obj.RotationZDegrees };
        const bool HasRot = (std::fabs(EulerDeg.X) > 1.0e-5f) ||
                            (std::fabs(EulerDeg.Y) > 1.0e-5f) ||
                            (std::fabs(EulerDeg.Z) > 1.0e-5f);
        const auto     Center = Obj.CenterWorld;
        const uint16_t Mat    = Obj.MaterialSlot;

        for (const CachedLocalSmoothTriangle& LocalTri : Obj.LocalSmoothTriangles)
        {
            const Mathematics::Axis3D L0 = Mathematics::HadamardMultiply(LocalTri.Corner0, Scale3);
            const Mathematics::Axis3D L1 = Mathematics::HadamardMultiply(LocalTri.Corner1, Scale3);
            const Mathematics::Axis3D L2 = Mathematics::HadamardMultiply(LocalTri.Corner2, Scale3);

            const Mathematics::Axis3D W0 = Center + (HasRot ? Mathematics::RotateVectorByEulerZyxDegrees(L0, EulerDeg) : L0);
            const Mathematics::Axis3D W1 = Center + (HasRot ? Mathematics::RotateVectorByEulerZyxDegrees(L1, EulerDeg) : L1);
            const Mathematics::Axis3D W2 = Center + (HasRot ? Mathematics::RotateVectorByEulerZyxDegrees(L2, EulerDeg) : L2);

            SpatialAcceleration::RayTrianglePrimitive Prim {};
            Prim.Corner0          = W0;
            Prim.Edge01           = W1 - W0;
            Prim.Edge02           = W2 - W0;
            Prim.SourceFaceIndex  = PrimCounter;
            Prim.MaterialOrdinal  = (!Obj.DedicatedMaterial && LocalTri.MaterialSlotOverride != 0xFFFFu)
                ? LocalTri.MaterialSlotOverride
                : Mat;
            Prim.OpaqueMask       = 1u;
            Prim.PrimitiveOrdinal = PrimCounter;
            WorldPrims.push_back(Prim);

            SpatialAcceleration::TriangleSmoothNormals Smooth {};
            Smooth.Normal0 = HasRot ? Mathematics::RotateVectorByEulerZyxDegrees(LocalTri.Normal0, EulerDeg) : LocalTri.Normal0;
            Smooth.Normal1 = HasRot ? Mathematics::RotateVectorByEulerZyxDegrees(LocalTri.Normal1, EulerDeg) : LocalTri.Normal1;
            Smooth.Normal2 = HasRot ? Mathematics::RotateVectorByEulerZyxDegrees(LocalTri.Normal2, EulerDeg) : LocalTri.Normal2;
            WorldNormals.push_back(Smooth);

            ++PrimCounter;
        }
    }

    if (WorldPrims.empty())
    {
        GeometrySpace::PolygonNetwork FallbackNet {};
        GeometrySpace::AppendBoxPrimitive(FallbackNet, { 0.0f, 0.20f, -50.0f }, { 0.05f, 0.05f, 0.05f }, {}, {});
        (void)InOutBundle.Scene.SceneTree.BuildFromPolygonNetwork(FallbackNet);
        InOutBundle.Scene.CompressedSceneTree.Reset();
    }
    else
    {
        // Populate exact RootBoundsMin/RootBoundsMax + Primitives for Vulkan cascade framing in O(N) (< 0.4 ms),
        // deferring monolithic CPU BVH4/CompressedWideTree construction until TieredWorldRenderSequence::PrepareWorldScene!
        Mathematics::Axis3D WorldMin {  1.0e30f,  1.0e30f,  1.0e30f };
        Mathematics::Axis3D WorldMax { -1.0e30f, -1.0e30f, -1.0e30f };
        for (const auto& P : WorldPrims)
        {
            const Mathematics::Axis3D V0 = P.Corner0;
            const Mathematics::Axis3D V1 = P.Corner0 + P.Edge01;
            const Mathematics::Axis3D V2 = P.Corner0 + P.Edge02;
            WorldMin.X = std::min({ WorldMin.X, V0.X, V1.X, V2.X });
            WorldMin.Y = std::min({ WorldMin.Y, V0.Y, V1.Y, V2.Y });
            WorldMin.Z = std::min({ WorldMin.Z, V0.Z, V1.Z, V2.Z });
            WorldMax.X = std::max({ WorldMax.X, V0.X, V1.X, V2.X });
            WorldMax.Y = std::max({ WorldMax.Y, V0.Y, V1.Y, V2.Y });
            WorldMax.Z = std::max({ WorldMax.Z, V0.Z, V1.Z, V2.Z });
        }
        InOutBundle.Scene.SceneTree.Reset();
        InOutBundle.Scene.SceneTree.Primitives       = std::move(WorldPrims);
        InOutBundle.Scene.SceneTree.PrimitiveNormals = std::move(WorldNormals);
        InOutBundle.Scene.SceneTree.RootBoundsMin    = WorldMin;
        InOutBundle.Scene.SceneTree.RootBoundsMax    = WorldMax;
        InOutBundle.Scene.CompressedSceneTree.Reset();
    }
}

[[nodiscard]] bool QueryEntrySuppressedByHiddenLight(
    const OutlinerPanel&            SourceOutliner,
    const ShowcaseWorldSceneBundle& Bundle,
    std::size_t                     EntryIdx) noexcept
{
    for (const ShowcaseAreaLightLink& Binding : Bundle.AreaLightBindings)
    {
        if (Binding.CoupledDiffuserEntryIndex == static_cast<int32_t>(EntryIdx))
        {
            const OutlinerRecordEntry* LE = SourceOutliner.FindEntry(Binding.SlotToken);
            if (LE == nullptr || !SourceOutliner.QueryEffectiveVisibility(Binding.SlotToken))
            {
                return true;
            }
        }
    }
    for (const ShowcasePhotometricLightLink& Binding : Bundle.PhotometricLightBindings)
    {
        if (Binding.CoupledDiffuserEntryIndex == static_cast<int32_t>(EntryIdx))
        {
            const OutlinerRecordEntry* RE = SourceOutliner.FindEntry(Binding.SlotToken);
            if (RE == nullptr || !SourceOutliner.QueryEffectiveVisibility(Binding.SlotToken))
            {
                return true;
            }
        }
    }
    return false;
}

bool SynchronizeShowcaseGalleryFromOutliner(
    const OutlinerPanel&      SourceOutliner,
    ShowcaseWorldSceneBundle& InOutBundle,
    bool                      DeferCpuAcceleration)
{
    bool Changed         = false;
    bool AccelInvalidated = false;

    for (std::size_t ObjIdx = 0u; ObjIdx < InOutBundle.Objects.size(); ++ObjIdx)
    {
        ShowcaseWorldAssetEntry& Obj = InOutBundle.Objects[ObjIdx];
        if (!Obj.SlotToken.Valid() || Obj.ClusterInstanceIndex >= InOutBundle.Scene.ClusterInstances.size())
        {
            continue;
        }
        const OutlinerRecordEntry* Entry = SourceOutliner.FindEntry(Obj.SlotToken);
        auto&                      Inst  = InOutBundle.Scene.ClusterInstances[Obj.ClusterInstanceIndex];

        const bool EffectiveVis = (Entry != nullptr) &&
                                  SourceOutliner.QueryEffectiveVisibility(Obj.SlotToken) &&
                                  !QueryEntrySuppressedByHiddenLight(SourceOutliner, InOutBundle, ObjIdx);
        Mathematics::Axis3D TargetNonUniform { 1.0f, 1.0f, 1.0f };
        if (Entry != nullptr && Obj.AuthoredDimensions.X > 1.0e-4f)
        {
            TargetNonUniform.X = std::clamp(Entry->ScaleX / std::max(0.02f, Obj.AuthoredDimensions.X), 0.05f, 16.0f);
            TargetNonUniform.Y = std::clamp(Entry->ScaleY / std::max(0.02f, Obj.AuthoredDimensions.Y), 0.05f, 16.0f);
            TargetNonUniform.Z = std::clamp(Entry->ScaleZ / std::max(0.02f, Obj.AuthoredDimensions.Z), 0.05f, 16.0f);
        }
        const float TargetScale = EffectiveVis ? 1.0f : 0.0f;
        if (!EffectiveVis)
        {
            TargetNonUniform = { 0.0f, 0.0f, 0.0f };
        }
        if (Inst.VisibilityEnabled != EffectiveVis)
        {
            Inst.VisibilityEnabled = EffectiveVis;
            Changed                = true;
            AccelInvalidated       = true;
        }
        if (!NearlyEqualFloat(Inst.UniformScale, TargetScale) ||
            !NearlyEqualFloat(Inst.NonUniformScale.X, TargetNonUniform.X) ||
            !NearlyEqualFloat(Inst.NonUniformScale.Y, TargetNonUniform.Y) ||
            !NearlyEqualFloat(Inst.NonUniformScale.Z, TargetNonUniform.Z))
        {
            Inst.UniformScale    = TargetScale;
            Inst.NonUniformScale = TargetNonUniform;
            Changed              = true;
            AccelInvalidated     = true;
        }

        if (Entry != nullptr)
        {
            const Mathematics::Axis3D NextPos{ Entry->PositionX, Entry->PositionY, Entry->PositionZ };
            if (!NearlyEqualFloat(Obj.CenterWorld.X, NextPos.X) ||
                !NearlyEqualFloat(Obj.CenterWorld.Y, NextPos.Y) ||
                !NearlyEqualFloat(Obj.CenterWorld.Z, NextPos.Z) ||
                !NearlyEqualFloat(Inst.WorldTranslation.X, NextPos.X) ||
                !NearlyEqualFloat(Inst.WorldTranslation.Y, NextPos.Y) ||
                !NearlyEqualFloat(Inst.WorldTranslation.Z, NextPos.Z))
            {
                Inst.PreviousTranslation = Inst.WorldTranslation;
                Inst.WorldTranslation    = NextPos;
                Obj.CenterWorld          = NextPos;
                Changed                  = true;
                AccelInvalidated         = true;
            }
            if (!NearlyEqualFloat(Obj.RotationXDegrees, Entry->RotationX) ||
                !NearlyEqualFloat(Obj.RotationYDegrees, Entry->RotationY) ||
                !NearlyEqualFloat(Obj.RotationZDegrees, Entry->RotationZ) ||
                !NearlyEqualFloat(Inst.RotationXDegrees, Entry->RotationX) ||
                !NearlyEqualFloat(Inst.RotationYDegrees, Entry->RotationY) ||
                !NearlyEqualFloat(Inst.RotationZDegrees, Entry->RotationZ))
            {
                Obj.RotationXDegrees  = Entry->RotationX;
                Obj.RotationYDegrees  = Entry->RotationY;
                Obj.RotationZDegrees  = Entry->RotationZ;
                Inst.RotationXDegrees = Entry->RotationX;
                Inst.RotationYDegrees = Entry->RotationY;
                Inst.RotationZDegrees = Entry->RotationZ;
                Changed               = true;
                AccelInvalidated      = true;
            }
        }
    }

    if (const OutlinerRecordEntry* CamEntry = SourceOutliner.FindEntry(InOutBundle.EditorCameraToken))
    {
        const Mathematics::Axis3D NextCam{ CamEntry->PositionX, CamEntry->PositionY, CamEntry->PositionZ };
        if (!NearlyEqualFloat(InOutBundle.EditorCamera.CameraOrigin.X, NextCam.X) ||
            !NearlyEqualFloat(InOutBundle.EditorCamera.CameraOrigin.Y, NextCam.Y) ||
            !NearlyEqualFloat(InOutBundle.EditorCamera.CameraOrigin.Z, NextCam.Z))
        {
            InOutBundle.EditorCamera.CameraOrigin = NextCam;
            Changed                               = true;
        }
    }

    if (const OutlinerRecordEntry* SunEntry = SourceOutliner.FindEntry(InOutBundle.SunEmitterToken))
    {
        const bool SunVisible = SourceOutliner.QueryEffectiveVisibility(InOutBundle.SunEmitterToken);
        const Mathematics::LinearRGB TargetIrr = SunVisible
            ? Mathematics::LinearRGB{ 5.40f, 5.10f, 4.65f }
            : Mathematics::LinearRGB{ 0.0f, 0.0f, 0.0f };
        if (!NearlyEqualFloat(InOutBundle.Scene.Sun.SolarIrradiance.R, TargetIrr.R))
        {
            InOutBundle.Scene.Sun.SolarIrradiance = TargetIrr;
            Changed                               = true;
        }
        if (InOutBundle.Scene.Atmosphere.Solar.SolarEnabled != SunVisible)
        {
            InOutBundle.Scene.Atmosphere.Solar.SolarEnabled = SunVisible;
            Changed                                         = true;
        }
        const Mathematics::Axis3D NextDir = Mathematics::NormalizeAxis(
            { SunEntry->PositionX, SunEntry->PositionY, SunEntry->PositionZ },
            { 0.42f, -0.55f, 0.72f });
        if (!NearlyEqualFloat(InOutBundle.Scene.Sun.DirectionToSun.X, NextDir.X) ||
            !NearlyEqualFloat(InOutBundle.Scene.Sun.DirectionToSun.Y, NextDir.Y) ||
            !NearlyEqualFloat(InOutBundle.Scene.Sun.DirectionToSun.Z, NextDir.Z))
        {
            InOutBundle.Scene.Sun.DirectionToSun = NextDir;
            Changed                              = true;
        }
    }

    if (InOutBundle.SunEmitterToken.Valid() && SourceOutliner.FindEntry(InOutBundle.SunEmitterToken) == nullptr)
    {
        InOutBundle.SunEmitterToken = {};
        if (InOutBundle.Scene.Atmosphere.Solar.SolarEnabled ||
            InOutBundle.Scene.Sun.SolarIrradiance.R > 0.0f)
        {
            InOutBundle.Scene.Atmosphere.Solar.SolarEnabled = false;
            InOutBundle.Scene.Sun.SolarIrradiance           = { 0.0f, 0.0f, 0.0f };
            Changed                                         = true;
        }
    }

    if (InOutBundle.MoonBodyToken.Valid())
    {
        if (SourceOutliner.FindEntry(InOutBundle.MoonBodyToken) != nullptr)
        {
            const bool MoonVis = SourceOutliner.QueryEffectiveVisibility(InOutBundle.MoonBodyToken);
            if (InOutBundle.Scene.Atmosphere.Moons[0].Visible != MoonVis)
            {
                InOutBundle.Scene.Atmosphere.Moons[0].Visible = MoonVis;
                Changed                                       = true;
            }
        }
        else
        {
            InOutBundle.MoonBodyToken = {};
            if (InOutBundle.Scene.Atmosphere.Moons[0].Visible)
            {
                InOutBundle.Scene.Atmosphere.Moons[0].Visible = false;
                Changed                                       = true;
            }
        }
    }

    if (InOutBundle.StarfieldToken.Valid())
    {
        if (SourceOutliner.FindEntry(InOutBundle.StarfieldToken) != nullptr)
        {
            const bool StarsVis = SourceOutliner.QueryEffectiveVisibility(InOutBundle.StarfieldToken);
            if (InOutBundle.Scene.Atmosphere.Stars.StarfieldEnabled != StarsVis)
            {
                InOutBundle.Scene.Atmosphere.Stars.StarfieldEnabled = StarsVis;
                Changed                                             = true;
            }
        }
        else
        {
            InOutBundle.StarfieldToken = {};
            if (InOutBundle.Scene.Atmosphere.Stars.StarfieldEnabled)
            {
                InOutBundle.Scene.Atmosphere.Stars.StarfieldEnabled = false;
                Changed                                             = true;
            }
        }
    }

    if (InOutBundle.VolumetricCloudsToken.Valid())
    {
        if (const OutlinerRecordEntry* CloudsEntry = SourceOutliner.FindEntry(InOutBundle.VolumetricCloudsToken))
        {
            const bool CloudsVis = SourceOutliner.QueryEffectiveVisibility(InOutBundle.VolumetricCloudsToken);
            if (InOutBundle.Scene.Atmosphere.Clouds.CloudsEnabled != CloudsVis ||
                InOutBundle.Scene.Atmosphere.Clouds.CloudShadow.ShadowEnabled != CloudsEntry->CastShadows)
            {
                InOutBundle.Scene.Atmosphere.Clouds.CloudsEnabled             = CloudsVis;
                InOutBundle.Scene.Atmosphere.Clouds.CloudShadow.ShadowEnabled = CloudsEntry->CastShadows;
                Changed                                                       = true;
            }
        }
        else
        {
            InOutBundle.VolumetricCloudsToken = {};
            if (InOutBundle.Scene.Atmosphere.Clouds.CloudsEnabled ||
                InOutBundle.Scene.Atmosphere.Clouds.CloudShadow.ShadowEnabled)
            {
                InOutBundle.Scene.Atmosphere.Clouds.CloudsEnabled             = false;
                InOutBundle.Scene.Atmosphere.Clouds.CloudShadow.ShadowEnabled = false;
                Changed                                                       = true;
            }
        }
    }

    if (InOutBundle.LocalCloudToken.Valid())
    {
        if (SourceOutliner.FindEntry(InOutBundle.LocalCloudToken) != nullptr)
        {
            const bool LocalVis = SourceOutliner.QueryEffectiveVisibility(InOutBundle.LocalCloudToken);
            if (InOutBundle.Scene.Atmosphere.LocalCloud.LocalEnabled != LocalVis)
            {
                InOutBundle.Scene.Atmosphere.LocalCloud.LocalEnabled = LocalVis;
                Changed                                              = true;
            }
        }
        else
        {
            InOutBundle.LocalCloudToken = {};
            if (InOutBundle.Scene.Atmosphere.LocalCloud.LocalEnabled)
            {
                InOutBundle.Scene.Atmosphere.LocalCloud.LocalEnabled = false;
                Changed                                              = true;
            }
        }
    }

    auto SyncCoupledDiffuserVisibility = [&](int32_t DiffuserObjIdx, bool LightActive, bool& InOutSuppressed)
    {
        if (DiffuserObjIdx < 0 || static_cast<std::size_t>(DiffuserObjIdx) >= InOutBundle.Objects.size())
        {
            return;
        }
        const auto& DiffObj = InOutBundle.Objects[static_cast<std::size_t>(DiffuserObjIdx)];
        if (DiffObj.ClusterInstanceIndex >= InOutBundle.Scene.ClusterInstances.size())
        {
            return;
        }
        auto& DiffInst = InOutBundle.Scene.ClusterInstances[DiffObj.ClusterInstanceIndex];
        if (!LightActive)
        {
            if (DiffInst.VisibilityEnabled)
            {
                DiffInst.VisibilityEnabled = false;
                InOutSuppressed            = true;
                AccelInvalidated           = true;
                Changed                    = true;
            }
        }
        else if (InOutSuppressed)
        {
            const bool OwnerVisible = !DiffObj.SlotToken.Valid() || SourceOutliner.QueryEffectiveVisibility(DiffObj.SlotToken);
            if (OwnerVisible && !DiffInst.VisibilityEnabled)
            {
                DiffInst.VisibilityEnabled = true;
                AccelInvalidated           = true;
                Changed                    = true;
            }
            InOutSuppressed = false;
        }
    };

    // Sync ALL bound LTC polygonal area lights (using their true authored BaseEmittedRadiance, never hardcoded!)
    for (ShowcaseAreaLightLink& Binding : InOutBundle.AreaLightBindings)
    {
        if (Binding.AreaLightIndex >= InOutBundle.Scene.AreaLights.size())
        {
            continue;
        }
        auto&                      Quad       = InOutBundle.Scene.AreaLights[Binding.AreaLightIndex];
        const OutlinerRecordEntry* LightEntry = SourceOutliner.FindEntry(Binding.SlotToken);
        const bool                 LightOn    = (LightEntry != nullptr) && SourceOutliner.QueryEffectiveVisibility(Binding.SlotToken);
        // Adopt any live non-zero Inspector radiance edits while the luminaire is visible so Inspector sliders are never overwritten
        if (LightOn && (Quad.EmittedRadiance.R > 1.0e-5f || Quad.EmittedRadiance.G > 1.0e-5f || Quad.EmittedRadiance.B > 1.0e-5f))
        {
            Binding.BaseEmittedRadiance = Quad.EmittedRadiance;
        }
        const Mathematics::LinearRGB TargetEmit = LightOn
            ? Binding.BaseEmittedRadiance
            : Mathematics::LinearRGB{ 0.0f, 0.0f, 0.0f };
        bool LightModified = false;
        if (!NearlyEqualFloat(Quad.EmittedRadiance.R, TargetEmit.R) ||
            !NearlyEqualFloat(Quad.EmittedRadiance.G, TargetEmit.G) ||
            !NearlyEqualFloat(Quad.EmittedRadiance.B, TargetEmit.B))
        {
            Quad.EmittedRadiance = TargetEmit;
            LightModified        = true;
        }
        if (LightEntry != nullptr)
        {
            const Mathematics::Axis3D NextCenter{ LightEntry->PositionX, LightEntry->PositionY, LightEntry->PositionZ };
            if (!NearlyEqualFloat(Quad.CenterWorld.X, NextCenter.X) ||
                !NearlyEqualFloat(Quad.CenterWorld.Y, NextCenter.Y) ||
                !NearlyEqualFloat(Quad.CenterWorld.Z, NextCenter.Z))
            {
                Quad.CenterWorld = NextCenter;
                LightModified    = true;
            }
            Mathematics::Axis3D NextRight {}, NextUp {}, NextNormal {};
            Mathematics::EvaluateEulerZyxBasisDegrees(
                { LightEntry->RotationX, LightEntry->RotationY, LightEntry->RotationZ },
                NextRight, NextUp, NextNormal);
            if (!NearlyEqualFloat(Quad.RightTangent.X, NextRight.X) ||
                !NearlyEqualFloat(Quad.RightTangent.Y, NextRight.Y) ||
                !NearlyEqualFloat(Quad.RightTangent.Z, NextRight.Z) ||
                !NearlyEqualFloat(Quad.UpBitangent.X, NextUp.X) ||
                !NearlyEqualFloat(Quad.UpBitangent.Y, NextUp.Y) ||
                !NearlyEqualFloat(Quad.UpBitangent.Z, NextUp.Z))
            {
                Quad.RightTangent = NextRight;
                Quad.UpBitangent  = NextUp;
                LightModified     = true;
            }
            const float NextHalfW = std::max(0.10f, LightEntry->ScaleX * 0.5f);
            const float NextHalfH = std::max(0.10f, LightEntry->ScaleY * 0.5f);
            if (!NearlyEqualFloat(Quad.HalfWidthMeters, NextHalfW) ||
                !NearlyEqualFloat(Quad.HalfHeightMeters, NextHalfH))
            {
                Quad.HalfWidthMeters  = NextHalfW;
                Quad.HalfHeightMeters = NextHalfH;
                LightModified         = true;
            }
        }
        if (LightModified)
        {
            ++InOutBundle.Scene.DynamicLightGeneration;
            if (Quad.Mobility == LightMobility::Static)
            {
                ++InOutBundle.Scene.StaticLightGeneration;
            }
            Changed = true;
        }
        SyncCoupledDiffuserVisibility(Binding.CoupledDiffuserEntryIndex, LightOn, Binding.DiffuserSuppressedByLight);
    }

    // Fallback for standalone CeilingSoftboxToken if AreaLightBindings wasn't populated
    if (InOutBundle.AreaLightBindings.empty() && !InOutBundle.Scene.AreaLights.empty() && InOutBundle.CeilingSoftboxToken.Valid())
    {
        auto&                      Softbox      = InOutBundle.Scene.AreaLights.front();
        const OutlinerRecordEntry* SoftboxEntry = SourceOutliner.FindEntry(InOutBundle.CeilingSoftboxToken);
        const bool                 LightVisible = (SoftboxEntry != nullptr) && SourceOutliner.QueryEffectiveVisibility(InOutBundle.CeilingSoftboxToken);
        const Mathematics::LinearRGB TargetEmit = LightVisible
            ? Mathematics::LinearRGB{ 7.5f, 6.6f, 5.4f }
            : Mathematics::LinearRGB{ 0.0f, 0.0f, 0.0f };
        if (!NearlyEqualFloat(Softbox.EmittedRadiance.R, TargetEmit.R))
        {
            Softbox.EmittedRadiance = TargetEmit;
            Changed                 = true;
        }
        if (SoftboxEntry != nullptr)
        {
            const Mathematics::Axis3D NextCenter{ SoftboxEntry->PositionX, SoftboxEntry->PositionY, SoftboxEntry->PositionZ };
            if (!NearlyEqualFloat(Softbox.CenterWorld.X, NextCenter.X) ||
                !NearlyEqualFloat(Softbox.CenterWorld.Y, NextCenter.Y) ||
                !NearlyEqualFloat(Softbox.CenterWorld.Z, NextCenter.Z))
            {
                Softbox.CenterWorld = NextCenter;
                Changed             = true;
            }
            const float NextHalfW = std::max(0.10f, SoftboxEntry->ScaleX * 0.5f);
            const float NextHalfH = std::max(0.10f, SoftboxEntry->ScaleY * 0.5f);
            if (!NearlyEqualFloat(Softbox.HalfWidthMeters, NextHalfW) ||
                !NearlyEqualFloat(Softbox.HalfHeightMeters, NextHalfH))
            {
                Softbox.HalfWidthMeters  = NextHalfW;
                Softbox.HalfHeightMeters = NextHalfH;
                Changed                  = true;
            }
        }
    }

    // Sync ALL bound IES PhotometricRadiators (visibility, deletion, position, and coupled luminaire fixture!)
    for (ShowcasePhotometricLightLink& Binding : InOutBundle.PhotometricLightBindings)
    {
        if (Binding.RadiatorIndex >= InOutBundle.Scene.PhotometricRadiators.size())
        {
            continue;
        }
        auto&                      Radiator = InOutBundle.Scene.PhotometricRadiators[Binding.RadiatorIndex];
        const OutlinerRecordEntry* RadEntry = SourceOutliner.FindEntry(Binding.SlotToken);
        const bool                 LampOn   = (RadEntry != nullptr) && SourceOutliner.QueryEffectiveVisibility(Binding.SlotToken);
        const Mathematics::LinearRGB TargetPeak = LampOn
            ? Binding.BasePeakIntensityRgb
            : Mathematics::LinearRGB{ 0.0f, 0.0f, 0.0f };
        bool LampModified = false;
        if (!NearlyEqualFloat(Radiator.PeakIntensityRgb.R, TargetPeak.R) ||
            !NearlyEqualFloat(Radiator.PeakIntensityRgb.G, TargetPeak.G) ||
            !NearlyEqualFloat(Radiator.PeakIntensityRgb.B, TargetPeak.B))
        {
            Radiator.PeakIntensityRgb = TargetPeak;
            LampModified              = true;
        }
        if (RadEntry != nullptr)
        {
            const Mathematics::Axis3D NextPos{ RadEntry->PositionX, RadEntry->PositionY, RadEntry->PositionZ };
            if (!NearlyEqualFloat(Radiator.PositionWorld.X, NextPos.X) ||
                !NearlyEqualFloat(Radiator.PositionWorld.Y, NextPos.Y) ||
                !NearlyEqualFloat(Radiator.PositionWorld.Z, NextPos.Z))
            {
                Radiator.PositionWorld = NextPos;
                LampModified           = true;
            }
            Mathematics::Axis3D NextZeroAz {}, NextSide {}, NextUpAxis {};
            Mathematics::EvaluateEulerZyxBasisDegrees(
                { RadEntry->RotationX, RadEntry->RotationY, RadEntry->RotationZ },
                NextZeroAz, NextSide, NextUpAxis);
            const Mathematics::Axis3D NextBeam = NextUpAxis * -1.0f;
            if (!NearlyEqualFloat(Radiator.BeamAxis.X, NextBeam.X) ||
                !NearlyEqualFloat(Radiator.BeamAxis.Y, NextBeam.Y) ||
                !NearlyEqualFloat(Radiator.BeamAxis.Z, NextBeam.Z) ||
                !NearlyEqualFloat(Radiator.ZeroAzimuthAxis.X, NextZeroAz.X) ||
                !NearlyEqualFloat(Radiator.ZeroAzimuthAxis.Y, NextZeroAz.Y) ||
                !NearlyEqualFloat(Radiator.ZeroAzimuthAxis.Z, NextZeroAz.Z))
            {
                Radiator.BeamAxis        = NextBeam;
                Radiator.ZeroAzimuthAxis = NextZeroAz;
                LampModified             = true;
            }
        }
        if (LampModified)
        {
            ++InOutBundle.Scene.DynamicLightGeneration;
            if (Radiator.Mobility == LightMobility::Static)
            {
                ++InOutBundle.Scene.StaticLightGeneration;
            }
            Changed = true;
        }
        SyncCoupledDiffuserVisibility(Binding.CoupledDiffuserEntryIndex, LampOn, Binding.DiffuserSuppressedByLight);
    }

    if (AccelInvalidated && !DeferCpuAcceleration)
    {
        RebuildShowcaseSceneAcceleration(InOutBundle);
    }

    return Changed;
}

bool PropagateShowcaseOutlinerHierarchyPoses(
    OutlinerPanel&                  InOutOutliner,
    ShowcaseWorldSceneBundle&       InOutBundle,
    bool                            PhysicsOwnsRigidGeometry,
    OutlinerSlotToken               GizmoDraggedRoot,
    std::vector<OutlinerSlotToken>* OptionalOutMovedSlots)
{
    bool AnyChildMoved = false;

    const auto EntriesView = InOutOutliner.QueryEntries();
    if (EntriesView.empty())
    {
        InOutBundle.HierarchyPoseSnapshots.clear();
        return false;
    }

    auto ComputeTreeDepth = [&](OutlinerSlotToken Tok) noexcept -> uint32_t
    {
        uint32_t Depth = 0u;
        OutlinerSlotToken Cur = Tok;
        while (Cur.Valid() && Depth < 16u)
        {
            const OutlinerRecordEntry* Rec = InOutOutliner.FindEntry(Cur);
            if (Rec == nullptr || !Rec->EnclosingToken.Valid())
            {
                break;
            }
            Cur = Rec->EnclosingToken;
            ++Depth;
        }
        return Depth;
    };

    auto HasAncestor = [&](OutlinerSlotToken Tok, OutlinerSlotToken Ancestor) noexcept -> bool
    {
        if (!Ancestor.Valid() || !Tok.Valid())
        {
            return false;
        }
        OutlinerSlotToken Cur = Tok;
        uint32_t Guard = 0u;
        while (Cur.Valid() && Guard++ < 16u)
        {
            if (Cur == Ancestor)
            {
                return true;
            }
            const OutlinerRecordEntry* Rec = InOutOutliner.FindEntry(Cur);
            if (Rec == nullptr)
            {
                break;
            }
            Cur = Rec->EnclosingToken;
        }
        return false;
    };

    std::vector<OutlinerSlotToken> OrderedTokens {};
    OrderedTokens.reserve(EntriesView.size());
    for (const OutlinerRecordEntry& Rec : EntriesView)
    {
        if (Rec.Category == ConstructSlotCategory::Folder ||
            Rec.Category == ConstructSlotCategory::LayerGroup ||
            !Rec.Token.Valid())
        {
            continue;
        }
        OrderedTokens.push_back(Rec.Token);
    }

    std::sort(OrderedTokens.begin(), OrderedTokens.end(), [&](OutlinerSlotToken A, OutlinerSlotToken B) noexcept
    {
        const uint32_t Da = ComputeTreeDepth(A);
        const uint32_t Db = ComputeTreeDepth(B);
        return (Da != Db) ? (Da < Db) : (A.Identifier < B.Identifier);
    });

    auto FindSnapshot = [&](OutlinerSlotToken Tok) noexcept -> ShowcaseHierarchyPoseSnapshot*
    {
        for (ShowcaseHierarchyPoseSnapshot& Snap : InOutBundle.HierarchyPoseSnapshots)
        {
            if (Snap.Token == Tok)
            {
                return &Snap;
            }
        }
        return nullptr;
    };

    for (const OutlinerSlotToken ParentTok : OrderedTokens)
    {
        const OutlinerRecordEntry* ParentRec = InOutOutliner.FindEntry(ParentTok);
        if (ParentRec == nullptr)
        {
            continue;
        }
        const Mathematics::Axis3D CurPos { ParentRec->PositionX, ParentRec->PositionY, ParentRec->PositionZ };
        const Mathematics::Axis3D CurRot { ParentRec->RotationX, ParentRec->RotationY, ParentRec->RotationZ };
        const Mathematics::Axis3D CurScl {
            std::max(0.02f, ParentRec->ScaleX),
            std::max(0.02f, ParentRec->ScaleY),
            std::max(0.02f, ParentRec->ScaleZ),
        };

        ShowcaseHierarchyPoseSnapshot* Snap = FindSnapshot(ParentTok);
        if (Snap == nullptr)
        {
            InOutBundle.HierarchyPoseSnapshots.push_back(ShowcaseHierarchyPoseSnapshot {
                ParentTok, CurPos, CurRot, CurScl,
            });
            continue;
        }

        const bool PosChanged =
            !NearlyEqualFloat(Snap->Position.X, CurPos.X) ||
            !NearlyEqualFloat(Snap->Position.Y, CurPos.Y) ||
            !NearlyEqualFloat(Snap->Position.Z, CurPos.Z);
        const bool RotChanged =
            !NearlyEqualFloat(Snap->RotationDeg.X, CurRot.X) ||
            !NearlyEqualFloat(Snap->RotationDeg.Y, CurRot.Y) ||
            !NearlyEqualFloat(Snap->RotationDeg.Z, CurRot.Z);
        const bool SclChanged =
            !NearlyEqualFloat(Snap->Scale.X, CurScl.X) ||
            !NearlyEqualFloat(Snap->Scale.Y, CurScl.Y) ||
            !NearlyEqualFloat(Snap->Scale.Z, CurScl.Z);

        if (!PosChanged && !RotChanged && !SclChanged)
        {
            continue;
        }

        const ShowcaseHierarchyPoseSnapshot OldParent = *Snap;
        Snap->Position    = CurPos;
        Snap->RotationDeg = CurRot;
        Snap->Scale       = CurScl;

        Mathematics::Axis3D OldX {}, OldY {}, OldZ {};
        Mathematics::Axis3D NewX {}, NewY {}, NewZ {};
        Mathematics::EvaluateEulerZyxBasisDegrees(OldParent.RotationDeg, OldX, OldY, OldZ);
        Mathematics::EvaluateEulerZyxBasisDegrees(CurRot, NewX, NewY, NewZ);

        const Mathematics::Axis3D ScaleRatio {
            CurScl.X / std::max(0.02f, OldParent.Scale.X),
            CurScl.Y / std::max(0.02f, OldParent.Scale.Y),
            CurScl.Z / std::max(0.02f, OldParent.Scale.Z),
        };
        const float UniformRatio = std::cbrt(std::max(1.0e-4f, ScaleRatio.X * ScaleRatio.Y * ScaleRatio.Z));
        const bool  GizmoOwnsSubtree = GizmoDraggedRoot.Valid() && HasAncestor(ParentTok, GizmoDraggedRoot);

        for (const OutlinerSlotToken ChildTok : OrderedTokens)
        {
            OutlinerRecordEntry* ChildRec = InOutOutliner.AccessEntry(ChildTok);
            if (ChildRec == nullptr || ChildRec->EnclosingToken != ParentTok)
            {
                continue;
            }
            if (PhysicsOwnsRigidGeometry && !GizmoOwnsSubtree &&
                ChildRec->Category == ConstructSlotCategory::GeometryVolume)
            {
                continue;
            }

            const ShowcaseHierarchyPoseSnapshot* ChildSnap = FindSnapshot(ChildTok);
            const Mathematics::Axis3D ChildOldPos = (ChildSnap != nullptr)
                ? ChildSnap->Position
                : Mathematics::Axis3D{ ChildRec->PositionX, ChildRec->PositionY, ChildRec->PositionZ };
            const Mathematics::Axis3D ChildOldRot = (ChildSnap != nullptr)
                ? ChildSnap->RotationDeg
                : Mathematics::Axis3D{ ChildRec->RotationX, ChildRec->RotationY, ChildRec->RotationZ };

            // Transform child offset: P_child_new = P_parent_new + R_new * diag(ScaleRatio) * R_old^T * (P_child_old - P_parent_old)
            const Mathematics::Axis3D RelWorld = ChildOldPos - OldParent.Position;
            const Mathematics::Axis3D LocalPos {
                Mathematics::EvaluateDot(OldX, RelWorld) * ScaleRatio.X,
                Mathematics::EvaluateDot(OldY, RelWorld) * ScaleRatio.Y,
                Mathematics::EvaluateDot(OldZ, RelWorld) * ScaleRatio.Z,
            };
            const Mathematics::Axis3D ChildNewPos =
                CurPos + NewX * LocalPos.X + NewY * LocalPos.Y + NewZ * LocalPos.Z;

            // Compose child 3x3 orientation: R_child_new = R_parent_new * R_parent_old^T * R_child_old
            Mathematics::Axis3D ChildOldX {}, ChildOldY {}, ChildOldZ {};
            Mathematics::EvaluateEulerZyxBasisDegrees(ChildOldRot, ChildOldX, ChildOldY, ChildOldZ);
            auto ReprojectBasisCol = [&](Mathematics::Axis3D Col) noexcept -> Mathematics::Axis3D
            {
                const float Lx = Mathematics::EvaluateDot(OldX, Col);
                const float Ly = Mathematics::EvaluateDot(OldY, Col);
                const float Lz = Mathematics::EvaluateDot(OldZ, Col);
                return NewX * Lx + NewY * Ly + NewZ * Lz;
            };
            const Mathematics::Axis3D ChildNewRot = Mathematics::ExtractEulerZyxDegreesFromBasis(
                ReprojectBasisCol(ChildOldX),
                ReprojectBasisCol(ChildOldY),
                ReprojectBasisCol(ChildOldZ));

            ChildRec->PositionX = ChildNewPos.X;
            ChildRec->PositionY = ChildNewPos.Y;
            ChildRec->PositionZ = ChildNewPos.Z;
            ChildRec->RotationX = ChildNewRot.X;
            ChildRec->RotationY = ChildNewRot.Y;
            ChildRec->RotationZ = ChildNewRot.Z;
            if (SclChanged && std::fabs(UniformRatio - 1.0f) > 1.0e-4f)
            {
                ChildRec->ScaleX = std::max(0.02f, ChildRec->ScaleX * UniformRatio);
                ChildRec->ScaleY = std::max(0.02f, ChildRec->ScaleY * UniformRatio);
                ChildRec->ScaleZ = std::max(0.02f, ChildRec->ScaleZ * UniformRatio);
            }
            if (OptionalOutMovedSlots != nullptr)
            {
                OptionalOutMovedSlots->push_back(ChildTok);
            }
            AnyChildMoved = true;
        }
    }

    return AnyChildMoved;
}

bool SynchronizeShowcaseGallerySceneLive(
    OutlinerPanel&            InOutOutliner,
    ShowcaseWorldSceneBundle& InOutBundle,
    bool&                     OutRequiresAccelerationRebuild,
    bool                      DeferCpuAccelerationForGpuDynamic,
    bool                      PhysicsOwnsRigidGeometry,
    OutlinerSlotToken         GizmoDraggedRoot)
{
    OutRequiresAccelerationRebuild = false;
    bool Changed = PropagateShowcaseOutlinerHierarchyPoses(
        InOutOutliner,
        InOutBundle,
        PhysicsOwnsRigidGeometry,
        GizmoDraggedRoot,
        nullptr);

    // 1. Adopt newly constructed geometry (CategoryOne) and LTC area lights (CategoryThree) from OutlinerPanel
    for (const OutlinerRecordEntry& Entry : InOutOutliner.QueryEntries())
    {
        if (Entry.Category == ConstructSlotCategory::Folder ||
            Entry.Token == InOutBundle.EditorCameraToken ||
            Entry.Token == InOutBundle.SunEmitterToken ||
            Entry.Token == InOutBundle.MoonBodyToken ||
            Entry.Token == InOutBundle.StarfieldToken ||
            Entry.Token == InOutBundle.VolumetricCloudsToken ||
            Entry.Token == InOutBundle.LocalCloudToken ||
            Entry.Token == InOutBundle.CeilingSoftboxToken)
        {
            continue;
        }

        if (Entry.Category == ConstructSlotCategory::GeometryVolume)
        {
            const bool KnownObject = std::any_of(
                InOutBundle.Objects.begin(),
                InOutBundle.Objects.end(),
                [&](const ShowcaseWorldAssetEntry& Obj) { return Obj.SlotToken == Entry.Token; });
            if (!KnownObject)
            {
                const ShowcasePrimitiveShape Shape = InferShapeFromRecord(Entry);
                const Mathematics::Scalar3D  Dims  = DefaultDimensionsForShape(Shape);

                auto DynAsset = std::make_unique<ShowcaseGeometryAsset>();
                BuildShapeGeometryAsset(*DynAsset, Shape, Dims);

                MaterialSpace::SurfaceMaterial SpawnMat {};
                SpawnMat.MaterialName             = "ConstructedSpecimenSurface";
                SpawnMat.Diffuse.BaseColor        = { 0.80f, 0.79f, 0.76f };
                SpawnMat.Diffuse.DiffuseRoughness = 0.45f;
                SpawnMat.Specular.Roughness       = 0.36f;
                const uint16_t MatSlot = InOutBundle.Scene.MaterialRegister.RegisterMaterial(SpawnMat);

                Mathematics::Axis3D SpawnCenter { Entry.PositionX, Entry.PositionY, Entry.PositionZ };
                if (NearlyEqualFloat(SpawnCenter.X, 0.0f) &&
                    NearlyEqualFloat(SpawnCenter.Y, 0.0f) &&
                    NearlyEqualFloat(SpawnCenter.Z, 0.0f))
                {
                    // Place flush on Gallery Floor top surface (-0.64 m) in foreground clear zone
                    const float OffsetIdx = static_cast<float>(InOutBundle.DynamicGeometryAssets.size() % 5u) - 2.0f;
                    SpawnCenter = { OffsetIdx * 0.48f, -0.95f, -0.64f + Dims.Z * 0.5f };
                    if (OutlinerRecordEntry* Mutable = InOutOutliner.AccessEntry(Entry.Token))
                    {
                        Mutable->PositionX = SpawnCenter.X;
                        Mutable->PositionY = SpawnCenter.Y;
                        Mutable->PositionZ = SpawnCenter.Z;
                        Mutable->ScaleX    = Dims.X;
                        Mutable->ScaleY    = Dims.Y;
                        Mutable->ScaleZ    = Dims.Z;
                        char SubBuf[96]{};
                        std::snprintf(
                            SubBuf,
                            sizeof(SubBuf),
                            "%s · %.2f × %.2f × %.2f m · OpenPBR",
                            ShapeDisplayLabel(Shape),
                            Dims.X,
                            Dims.Y,
                            Dims.Z);
                        Mutable->Subtitle = SubBuf;
                    }
                }

                const uint32_t InstanceIdx = static_cast<uint32_t>(InOutBundle.Scene.ClusterInstances.size());
                {
                    RigidClusterInstance SpawnInst {};
                    SpawnInst.PyramidAsset        = &DynAsset->Pyramid;
                    SpawnInst.WorldTranslation    = SpawnCenter;
                    SpawnInst.PreviousTranslation = SpawnCenter;
                    SpawnInst.UniformScale        = 1.0f;
                    SpawnInst.MaterialSlot        = MatSlot;
                    SpawnInst.TransparentGlass    = false;
                    SpawnInst.RotationXDegrees    = Entry.RotationX;
                    SpawnInst.RotationYDegrees    = Entry.RotationY;
                    SpawnInst.RotationZDegrees    = Entry.RotationZ;
                    SpawnInst.NonUniformScale     = { 1.0f, 1.0f, 1.0f };
                    SpawnInst.LocalHalfExtents    = { Dims.X * 0.5f, Dims.Y * 0.5f, Dims.Z * 0.5f };
                    SpawnInst.AnalyticalShapeCode = EncodeAnalyticalShapeCode(Shape);
                    InOutBundle.Scene.ClusterInstances.push_back(SpawnInst);
                }
                InOutBundle.DynamicGeometryAssets.push_back(std::move(DynAsset));

                if (OutlinerRecordEntry* MutEntry = InOutOutliner.AccessEntry(Entry.Token))
                {
                    MutEntry->BoundClusterInstanceOrdinal = InstanceIdx;
                }

                ShowcaseWorldAssetEntry NewObj {};
                NewObj.Title                = Entry.Title;
                NewObj.StableIdentifier     = "constructed-" + std::to_string(Entry.Token.Identifier);
                NewObj.MaterialTitle        = SpawnMat.MaterialName;
                NewObj.Subtitle             = Entry.Subtitle;
                NewObj.AuthorNotes          = Entry.AuthorNotes;
                NewObj.CenterWorld          = SpawnCenter;
                NewObj.DimensionsMeters     = Dims;
                NewObj.AuthoredDimensions   = Dims;
                NewObj.RotationXDegrees     = Entry.RotationX;
                NewObj.RotationYDegrees     = Entry.RotationY;
                NewObj.RotationZDegrees     = Entry.RotationZ;
                NewObj.MaterialSlot         = MatSlot;
                NewObj.ClusterInstanceIndex = InstanceIdx;
                NewObj.GlassShell           = false;
                NewObj.SphericalPrimitive   = (Shape == ShowcasePrimitiveShape::Sphere);
                NewObj.DedicatedMaterial    = true;
                NewObj.PrimitiveShape       = Shape;
                NewObj.SlotToken            = Entry.Token;
                InOutBundle.Objects.push_back(std::move(NewObj));

                Changed                        = true;
                OutRequiresAccelerationRebuild = true;
            }
        }
        else if (Entry.Category == ConstructSlotCategory::PointLuminaire && Entry.DomainTag.empty())
        {
            const bool KnownAreaLight = std::any_of(
                InOutBundle.AreaLightBindings.begin(),
                InOutBundle.AreaLightBindings.end(),
                [&](const ShowcaseAreaLightLink& L) { return L.SlotToken == Entry.Token; });
            const bool KnownPhotometricLight = std::any_of(
                InOutBundle.PhotometricLightBindings.begin(),
                InOutBundle.PhotometricLightBindings.end(),
                [&](const ShowcasePhotometricLightLink& L) { return L.SlotToken == Entry.Token; });
            if (!KnownAreaLight && !KnownPhotometricLight)
            {
                PolygonalAreaQuadLight NewQuad {};
                NewQuad.CenterWorld = { Entry.PositionX, Entry.PositionY, Entry.PositionZ };
                if (NearlyEqualFloat(NewQuad.CenterWorld.Z, 0.0f))
                {
                    NewQuad.CenterWorld = { 0.0f, -0.35f, 1.55f };
                    if (OutlinerRecordEntry* Mutable = InOutOutliner.AccessEntry(Entry.Token))
                    {
                        Mutable->PositionX = NewQuad.CenterWorld.X;
                        Mutable->PositionY = NewQuad.CenterWorld.Y;
                        Mutable->PositionZ = NewQuad.CenterWorld.Z;
                        Mutable->ScaleX    = 1.20f;
                        Mutable->ScaleY    = 0.90f;
                        Mutable->ScaleZ    = 1.0f;
                    }
                }
                NewQuad.RightTangent     = { 1.0f, 0.0f, 0.0f };
                NewQuad.UpBitangent      = { 0.0f, -1.0f, 0.0f };
                NewQuad.HalfWidthMeters  = 0.60f;
                NewQuad.HalfHeightMeters = 0.45f;
                NewQuad.EmittedRadiance  = { 5.8f, 5.4f, 4.8f };
                const uint32_t LightIdx  = static_cast<uint32_t>(InOutBundle.Scene.AreaLights.size());
                InOutBundle.Scene.AreaLights.push_back(NewQuad);
                InOutBundle.AreaLightBindings.push_back({ Entry.Token, LightIdx, NewQuad.EmittedRadiance, -1, false });
                Changed = true;
            }
        }
    }

    // 2. Sync dynamic area & photometric light bindings (handles visibility, deletion, transforms & coupled diffusers in step 4)

    // 3. Synchronize existing gallery & constructed objects + camera + sun + softbox
    bool AccelInvalidated = false;
    for (std::size_t ObjIdx = 0u; ObjIdx < InOutBundle.Objects.size(); ++ObjIdx)
    {
        ShowcaseWorldAssetEntry& Obj = InOutBundle.Objects[ObjIdx];
        if (!Obj.SlotToken.Valid() || Obj.ClusterInstanceIndex >= InOutBundle.Scene.ClusterInstances.size())
        {
            continue;
        }
        const OutlinerRecordEntry* Entry = InOutOutliner.FindEntry(Obj.SlotToken);
        auto&                      Inst  = InOutBundle.Scene.ClusterInstances[Obj.ClusterInstanceIndex];

        const bool  EffectiveVis      = (Entry != nullptr) &&
                                        InOutOutliner.QueryEffectiveVisibility(Obj.SlotToken) &&
                                        !QueryEntrySuppressedByHiddenLight(InOutOutliner, InOutBundle, ObjIdx);
        if (Inst.VisibilityEnabled != EffectiveVis)
        {
            Inst.VisibilityEnabled = EffectiveVis;
            Changed                = true;
            AccelInvalidated       = true;
        }
        Mathematics::Axis3D TargetNonUniform { 1.0f, 1.0f, 1.0f };
        if (Entry != nullptr && Obj.AuthoredDimensions.X > 1.0e-4f)
        {
            TargetNonUniform.X = std::clamp(Entry->ScaleX / std::max(0.02f, Obj.AuthoredDimensions.X), 0.05f, 16.0f);
            TargetNonUniform.Y = std::clamp(Entry->ScaleY / std::max(0.02f, Obj.AuthoredDimensions.Y), 0.05f, 16.0f);
            TargetNonUniform.Z = std::clamp(Entry->ScaleZ / std::max(0.02f, Obj.AuthoredDimensions.Z), 0.05f, 16.0f);
        }
        const float TargetScale = EffectiveVis ? 1.0f : 0.0f;
        if (!EffectiveVis)
        {
            TargetNonUniform = { 0.0f, 0.0f, 0.0f };
        }
        if (Inst.VisibilityEnabled != EffectiveVis)
        {
            Inst.VisibilityEnabled = EffectiveVis;
            Changed                = true;
            AccelInvalidated       = true;
        }
        if (!NearlyEqualFloat(Inst.UniformScale, TargetScale) ||
            !NearlyEqualFloat(Inst.NonUniformScale.X, TargetNonUniform.X) ||
            !NearlyEqualFloat(Inst.NonUniformScale.Y, TargetNonUniform.Y) ||
            !NearlyEqualFloat(Inst.NonUniformScale.Z, TargetNonUniform.Z))
        {
            Inst.UniformScale    = TargetScale;
            Inst.NonUniformScale = TargetNonUniform;
            Changed              = true;
            AccelInvalidated     = true;
        }
        if (Entry != nullptr)
        {
            const Mathematics::Axis3D NextPos{ Entry->PositionX, Entry->PositionY, Entry->PositionZ };
            if (!NearlyEqualFloat(Obj.CenterWorld.X, NextPos.X) ||
                !NearlyEqualFloat(Obj.CenterWorld.Y, NextPos.Y) ||
                !NearlyEqualFloat(Obj.CenterWorld.Z, NextPos.Z) ||
                !NearlyEqualFloat(Inst.WorldTranslation.X, NextPos.X) ||
                !NearlyEqualFloat(Inst.WorldTranslation.Y, NextPos.Y) ||
                !NearlyEqualFloat(Inst.WorldTranslation.Z, NextPos.Z))
            {
                Inst.PreviousTranslation = Inst.WorldTranslation;
                Inst.WorldTranslation    = NextPos;
                Obj.CenterWorld          = NextPos;
                Changed                  = true;
                AccelInvalidated         = true;
            }
            if (!NearlyEqualFloat(Obj.RotationXDegrees, Entry->RotationX) ||
                !NearlyEqualFloat(Obj.RotationYDegrees, Entry->RotationY) ||
                !NearlyEqualFloat(Obj.RotationZDegrees, Entry->RotationZ) ||
                !NearlyEqualFloat(Inst.RotationXDegrees, Entry->RotationX) ||
                !NearlyEqualFloat(Inst.RotationYDegrees, Entry->RotationY) ||
                !NearlyEqualFloat(Inst.RotationZDegrees, Entry->RotationZ))
            {
                Obj.RotationXDegrees  = Entry->RotationX;
                Obj.RotationYDegrees  = Entry->RotationY;
                Obj.RotationZDegrees  = Entry->RotationZ;
                Inst.RotationXDegrees = Entry->RotationX;
                Inst.RotationYDegrees = Entry->RotationY;
                Inst.RotationZDegrees = Entry->RotationZ;
                Changed               = true;
                AccelInvalidated      = true;
            }
            if (Entry->DomainTag == "geom:primitive" && Obj.StableIdentifier.rfind("constructed-", 0u) == 0u)
            {
                const ShowcasePrimitiveShape DesiredShape = InferShapeFromRecord(*Entry);
                if (DesiredShape != Obj.PrimitiveShape)
                {
                    const Mathematics::Scalar3D Dims = DefaultDimensionsForShape(DesiredShape);
                    auto RebuiltAsset = std::make_unique<ShowcaseGeometryAsset>();
                    BuildShapeGeometryAsset(*RebuiltAsset, DesiredShape, Dims);
                    Inst.PyramidAsset        = &RebuiltAsset->Pyramid;
                    Inst.LocalHalfExtents    = { Dims.X * 0.5f, Dims.Y * 0.5f, Dims.Z * 0.5f };
                    Inst.AnalyticalShapeCode = EncodeAnalyticalShapeCode(DesiredShape);
                    Obj.PrimitiveShape       = DesiredShape;
                    Obj.SphericalPrimitive   = (DesiredShape == ShowcasePrimitiveShape::Sphere);
                    Obj.AuthoredDimensions   = Dims;
                    Obj.DimensionsMeters     = Dims;
                    InOutBundle.DynamicGeometryAssets.push_back(std::move(RebuiltAsset));
                    Changed                        = true;
                    OutRequiresAccelerationRebuild = true;
                }
            }
        }
    }

    if (OutRequiresAccelerationRebuild || (AccelInvalidated && !DeferCpuAccelerationForGpuDynamic))
    {
        RebuildShowcaseSceneAcceleration(InOutBundle);
        OutRequiresAccelerationRebuild = true;
    }

    if (SynchronizeShowcaseGalleryFromOutliner(InOutOutliner, InOutBundle, DeferCpuAccelerationForGpuDynamic))
    {
        Changed = true;
    }

    return Changed;
}

OutlinerSlotToken ConstructShowcasePrimitiveInOutliner(
    OutlinerPanel&            InOutOutliner,
    ShowcaseWorldSceneBundle& InOutBundle,
    ShowcasePrimitiveShape    Shape,
    Mathematics::Axis3D       WorldPosition)
{
    const OutlinerSlotToken ParentFolder = InOutBundle.ShowcaseFolderToken.Valid()
        ? InOutBundle.ShowcaseFolderToken
        : OutlinerSlotToken{};

    uint32_t TemplateIdx = 0u;
    const auto Templates = InOutOutliner.QueryConstructTemplates();
    const char* Label    = ShapeDisplayLabel(Shape);
    for (uint32_t Idx = 0u; Idx < static_cast<uint32_t>(Templates.size()); ++Idx)
    {
        if (Templates[Idx].Category == ConstructSlotCategory::GeometryVolume &&
            ContainsCaseInsensitive(Templates[Idx].DefaultTitle, Label))
        {
            TemplateIdx = Idx;
            break;
        }
    }

    const OutlinerSlotToken Slot = InOutOutliner.ConstructFromTemplate(TemplateIdx, ParentFolder);
    const Mathematics::Scalar3D Dims = DefaultDimensionsForShape(Shape);
    if (OutlinerRecordEntry* Entry = InOutOutliner.AccessEntry(Slot))
    {
        Entry->Category          = ConstructSlotCategory::GeometryVolume;
        Entry->Title             = std::string(Label) + " Specimen";
        Entry->CategoryLabel     = "Geometry · ConstructedSpecimenSurface";
        Entry->PositionX         = WorldPosition.X;
        Entry->PositionY         = WorldPosition.Y;
        Entry->PositionZ         = WorldPosition.Z;
        Entry->ScaleX            = Dims.X;
        Entry->ScaleY            = Dims.Y;
        Entry->ScaleZ            = Dims.Z;
        Entry->VisibilityEnabled = true;
        Entry->CastShadows       = true;
        char SubBuf[96]{};
        std::snprintf(SubBuf, sizeof(SubBuf), "%s · %.2f × %.2f × %.2f m · OpenPBR", Label, Dims.X, Dims.Y, Dims.Z);
        Entry->Subtitle = SubBuf;
    }

    bool NeedsRebuild = false;
    (void)SynchronizeShowcaseGallerySceneLive(InOutOutliner, InOutBundle, NeedsRebuild);
    InOutOutliner.SelectSingle(Slot);
    return Slot;
}

MaterialSpace::SurfaceMaterial BuildMaterialFromContentPreset(
    std::string_view DisplayTitle,
    ColorRgba        PreviewTint) noexcept
{
    const Mathematics::LinearRGB LinearTint {
        Frontier::ColourSpace::DecodeSrgbByteToLinear(PreviewTint.Red),
        Frontier::ColourSpace::DecodeSrgbByteToLinear(PreviewTint.Green),
        Frontier::ColourSpace::DecodeSrgbByteToLinear(PreviewTint.Blue),
    };

    MaterialSpace::SurfaceMaterial Mat{};
    if (ContainsCaseInsensitive(DisplayTitle, "glass") || ContainsCaseInsensitive(DisplayTitle, "dielectric"))
    {
        Mat = MaterialSpace::ConstructMaterialPreset(MaterialSpace::MaterialPresetCategory::AbbeCrownGlassDispersion);
    }
    else if (ContainsCaseInsensitive(DisplayTitle, "titanium") || ContainsCaseInsensitive(DisplayTitle, "brushed"))
    {
        Mat = MaterialSpace::ConstructMaterialPreset(MaterialSpace::MaterialPresetCategory::HeatBluedTitaniumIridescent);
        Mat.Diffuse.BaseColor     = LinearTint;
        Mat.Specular.Metalness    = 0.94f;
        Mat.Specular.Roughness    = 0.24f;
        Mat.Specular.Anisotropy   = 0.55f;
        Mat.ThinFilm.ThinFilmWeight = 0.18f;
    }
    else if (ContainsCaseInsensitive(DisplayTitle, "clearcoat") || ContainsCaseInsensitive(DisplayTitle, "automotive"))
    {
        Mat = MaterialSpace::ConstructMaterialPreset(MaterialSpace::MaterialPresetCategory::MetallicCarPaintGlinty);
        Mat.Diffuse.BaseColor       = LinearTint;
        Mat.Clearcoat.CoatWeight    = 1.0f;
        Mat.Clearcoat.CoatRoughness = 0.04f;
    }
    else if (ContainsCaseInsensitive(DisplayTitle, "wax") || ContainsCaseInsensitive(DisplayTitle, "subsurface"))
    {
        Mat = MaterialSpace::ConstructMaterialPreset(MaterialSpace::MaterialPresetCategory::SubsurfaceJadeOrganic);
        Mat.Diffuse.BaseColor           = LinearTint;
        Mat.Subsurface.SubsurfaceColor  = LinearTint;
        Mat.Subsurface.SubsurfaceWeight = 0.78f;
    }
    else
    {
        Mat.Diffuse.BaseColor        = LinearTint;
        Mat.Diffuse.BaseWeight       = 1.0f;
        Mat.Diffuse.DiffuseRoughness = 0.36f;
        Mat.Specular.Roughness       = 0.28f;
        Mat.Specular.DielectricIOR   = 1.50f;
    }
    Mat.MaterialName = std::string(DisplayTitle);
    return Mat;
}

bool AssignShowcaseEntryMaterial(
    OutlinerPanel&                        InOutOutliner,
    ShowcaseWorldSceneBundle&             InOutBundle,
    OutlinerSlotToken                     TargetSlot,
    const MaterialSpace::SurfaceMaterial& NextMaterial,
    std::string_view                      MaterialAlias)
{
    if (!TargetSlot.Valid())
    {
        return false;
    }

    for (ShowcaseWorldAssetEntry& Obj : InOutBundle.Objects)
    {
        if (Obj.SlotToken != TargetSlot)
        {
            continue;
        }

        MaterialSpace::SurfaceMaterial Authored = NextMaterial;
        if (!MaterialAlias.empty())
        {
            Authored.MaterialName = std::string(MaterialAlias);
        }

        if (!Obj.DedicatedMaterial)
        {
            Obj.MaterialSlot      = InOutBundle.Scene.MaterialRegister.RegisterMaterial(Authored);
            Obj.DedicatedMaterial = true;
            if (Obj.ClusterInstanceIndex < InOutBundle.Scene.ClusterInstances.size())
            {
                InOutBundle.Scene.ClusterInstances[Obj.ClusterInstanceIndex].MaterialSlot = Obj.MaterialSlot;
            }
        }
        else
        {
            (void)InOutBundle.Scene.MaterialRegister.UpdateMaterialSlot(Obj.MaterialSlot, Authored);
        }

        const bool IsGlass = (Authored.Transmission.TransmissionWeight > 0.25f);
        Obj.GlassShell     = IsGlass;
        if (Obj.ClusterInstanceIndex < InOutBundle.Scene.ClusterInstances.size())
        {
            InOutBundle.Scene.ClusterInstances[Obj.ClusterInstanceIndex].TransparentGlass = IsGlass;
        }

        Obj.MaterialTitle = Authored.MaterialName.empty() ? std::string("OpenPBR Material") : Authored.MaterialName;
        if (OutlinerRecordEntry* Entry = InOutOutliner.AccessEntry(TargetSlot))
        {
            Entry->CategoryLabel = "Geometry · " + Obj.MaterialTitle;
        }
        RebuildShowcaseSceneAcceleration(InOutBundle);
        return true;
    }

    return false;
}

OutlinerSlotToken ConstructShowcaseModelInOutliner(
    OutlinerPanel&            InOutOutliner,
    ShowcaseWorldSceneBundle& InOutBundle,
    std::string_view          DisplayTitle,
    ColorRgba                 PreviewTint,
    Mathematics::Axis3D       WorldPosition,
    OutlinerSlotToken         ExplicitEnclosure)
{
    const OutlinerRecordEntry* ExplicitFolder = ExplicitEnclosure.Valid() ? InOutOutliner.FindEntry(ExplicitEnclosure) : nullptr;
    OutlinerSlotToken TargetEnclosure = {};
    if (ExplicitFolder != nullptr)
    {
        TargetEnclosure = (ExplicitFolder->Category == ConstructSlotCategory::Folder)
                              ? ExplicitFolder->Token
                              : ExplicitFolder->EnclosingToken;
    }

    if (ContainsCaseInsensitive(DisplayTitle, "light") ||
        ContainsCaseInsensitive(DisplayTitle, "ies") ||
        ContainsCaseInsensitive(DisplayTitle, "softbox"))
    {
        if (!TargetEnclosure.Valid())
        {
            TargetEnclosure = InOutBundle.LightingFolderToken.Valid() ? InOutBundle.LightingFolderToken : InOutBundle.ShowcaseFolderToken;
        }
        uint32_t LightTemplateIdx = 0u;
        const auto Templates = InOutOutliner.QueryConstructTemplates();
        for (uint32_t Idx = 0u; Idx < static_cast<uint32_t>(Templates.size()); ++Idx)
        {
            if (Templates[Idx].Category == ConstructSlotCategory::PointLuminaire)
            {
                LightTemplateIdx = Idx;
                break;
            }
        }
        const OutlinerSlotToken Slot = InOutOutliner.ConstructFromTemplate(LightTemplateIdx, TargetEnclosure);
        if (OutlinerRecordEntry* Entry = InOutOutliner.AccessEntry(Slot))
        {
            Entry->Category          = ConstructSlotCategory::PointLuminaire;
            Entry->Title             = std::string(DisplayTitle);
            Entry->CategoryLabel     = "Photometry · LTC Area Luminaire";
            Entry->Subtitle          = "LTC Quad Light · 1.20 × 0.90 m";
            Entry->PositionX         = WorldPosition.X;
            Entry->PositionY         = WorldPosition.Y;
            Entry->PositionZ         = std::max(0.85f, WorldPosition.Z + 1.15f);
            Entry->ScaleX            = 1.20f;
            Entry->ScaleY            = 0.90f;
            Entry->ScaleZ            = 1.0f;
            Entry->VisibilityEnabled = true;
        }
        bool NeedsRebuild = false;
        (void)SynchronizeShowcaseGallerySceneLive(InOutOutliner, InOutBundle, NeedsRebuild);
        if (!InOutBundle.AreaLightBindings.empty())
        {
            auto& Binding = InOutBundle.AreaLightBindings.back();
            if (Binding.SlotToken == Slot && Binding.AreaLightIndex < InOutBundle.Scene.AreaLights.size())
            {
                const Mathematics::LinearRGB Rad {
                    5.8f * std::max(0.25f, Frontier::ColourSpace::DecodeSrgbByteToLinear(PreviewTint.Red)),
                    5.8f * std::max(0.25f, Frontier::ColourSpace::DecodeSrgbByteToLinear(PreviewTint.Green)),
                    5.8f * std::max(0.25f, Frontier::ColourSpace::DecodeSrgbByteToLinear(PreviewTint.Blue)),
                };
                Binding.BaseEmittedRadiance = Rad;
                InOutBundle.Scene.AreaLights[Binding.AreaLightIndex].EmittedRadiance = Rad;
            }
        }
        InOutOutliner.SelectSingle(Slot);
        return Slot;
    }

    if (ContainsCaseInsensitive(DisplayTitle, "camera"))
    {
        if (!TargetEnclosure.Valid())
        {
            TargetEnclosure = InOutBundle.CamerasFolderToken.Valid() ? InOutBundle.CamerasFolderToken : InOutBundle.ShowcaseFolderToken;
        }
        uint32_t CamTemplateIdx = 0u;
        const auto Templates = InOutOutliner.QueryConstructTemplates();
        for (uint32_t Idx = 0u; Idx < static_cast<uint32_t>(Templates.size()); ++Idx)
        {
            if (Templates[Idx].Category == ConstructSlotCategory::OpticsCamera)
            {
                CamTemplateIdx = Idx;
                break;
            }
        }
        const OutlinerSlotToken Slot = InOutOutliner.ConstructFromTemplate(CamTemplateIdx, TargetEnclosure);
        if (OutlinerRecordEntry* Entry = InOutOutliner.AccessEntry(Slot))
        {
            Entry->Category          = ConstructSlotCategory::OpticsCamera;
            Entry->Title             = std::string(DisplayTitle);
            Entry->CategoryLabel     = "Camera · Perspective Optical Rig";
            Entry->Subtitle          = "FOV 43° · Near 0.15 m";
            Entry->PositionX         = WorldPosition.X;
            Entry->PositionY         = WorldPosition.Y;
            Entry->PositionZ         = std::max(-0.20f, WorldPosition.Z + 0.35f);
            Entry->VisibilityEnabled = true;
        }
        InOutOutliner.SelectSingle(Slot);
        return Slot;
    }

    if (!TargetEnclosure.Valid())
    {
        TargetEnclosure = InOutBundle.ShowcaseFolderToken;
    }

    ShowcasePrimitiveShape Shape = ShowcasePrimitiveShape::Box;
    if (ContainsCaseInsensitive(DisplayTitle, "torus"))
    {
        Shape = ShowcasePrimitiveShape::Torus;
    }
    else if (ContainsCaseInsensitive(DisplayTitle, "cylinder cone") ||
             ContainsCaseInsensitive(DisplayTitle, "cylinder") ||
             ContainsCaseInsensitive(DisplayTitle, "tyre") ||
             ContainsCaseInsensitive(DisplayTitle, "fan") ||
             ContainsCaseInsensitive(DisplayTitle, "integrator"))
    {
        Shape = ShowcasePrimitiveShape::Cylinder;
    }
    else if (ContainsCaseInsensitive(DisplayTitle, "cone"))
    {
        Shape = ShowcasePrimitiveShape::Cone;
    }
    else if (ContainsCaseInsensitive(DisplayTitle, "sphere") ||
             ContainsCaseInsensitive(DisplayTitle, "ball") ||
             ContainsCaseInsensitive(DisplayTitle, "bust"))
    {
        Shape = ShowcasePrimitiveShape::Sphere;
    }

    Mathematics::Scalar3D Dims = DefaultDimensionsForShape(Shape);
    if (ContainsCaseInsensitive(DisplayTitle, "traffic cone"))
    {
        Dims = { 0.48f, 0.48f, 0.78f };
    }
    else if (ContainsCaseInsensitive(DisplayTitle, "cylinder cone"))
    {
        Dims = { 0.32f, 0.32f, 0.82f };
    }
    else if (ContainsCaseInsensitive(DisplayTitle, "torus"))
    {
        Dims = { 0.68f, 0.68f, 0.24f };
    }
    else if (ContainsCaseInsensitive(DisplayTitle, "tyre"))
    {
        Dims = { 0.66f, 0.66f, 0.44f };
    }

    const Mathematics::Axis3D FloorPlaced {
        WorldPosition.X,
        WorldPosition.Y,
        -0.64f + Dims.Z * 0.5f,
    };

    const OutlinerSlotToken Slot = ConstructShowcasePrimitiveInOutliner(
        InOutOutliner,
        InOutBundle,
        Shape,
        FloorPlaced);

    if (TargetEnclosure.Valid() && TargetEnclosure != InOutBundle.ShowcaseFolderToken)
    {
        (void)InOutOutliner.AttachToEnclosure(Slot, TargetEnclosure);
    }

    if (OutlinerRecordEntry* Entry = InOutOutliner.AccessEntry(Slot))
    {
        Entry->Title  = std::string(DisplayTitle);
        Entry->ScaleX = Dims.X;
        Entry->ScaleY = Dims.Y;
        Entry->ScaleZ = Dims.Z;
        char SubBuf[96]{};
        std::snprintf(SubBuf, sizeof(SubBuf), "%s · %.2f × %.2f × %.2f m · OpenPBR", ShapeDisplayLabel(Shape), Dims.X, Dims.Y, Dims.Z);
        Entry->Subtitle = SubBuf;
        for (ShowcaseWorldAssetEntry& Obj : InOutBundle.Objects)
        {
            if (Obj.SlotToken == Slot)
            {
                Obj.Title    = Entry->Title;
                Obj.Subtitle = Entry->Subtitle;
                break;
            }
        }
    }

    MaterialSpace::SurfaceMaterial ModelMat{};
    ModelMat.Diffuse.BaseColor = {
        Frontier::ColourSpace::DecodeSrgbByteToLinear(PreviewTint.Red),
        Frontier::ColourSpace::DecodeSrgbByteToLinear(PreviewTint.Green),
        Frontier::ColourSpace::DecodeSrgbByteToLinear(PreviewTint.Blue),
    };
    ModelMat.Diffuse.BaseWeight       = 1.0f;
    ModelMat.Diffuse.DiffuseRoughness = 0.38f;
    ModelMat.Specular.Roughness       = 0.30f;
    ModelMat.Specular.DielectricIOR   = 1.50f;
    if (ContainsCaseInsensitive(DisplayTitle, "traffic cone") || ContainsCaseInsensitive(DisplayTitle, "cylinder cone"))
    {
        ModelMat.Clearcoat.CoatWeight    = 0.30f;
        ModelMat.Clearcoat.CoatRoughness = 0.16f;
    }
    else if (ContainsCaseInsensitive(DisplayTitle, "torus") || ContainsCaseInsensitive(DisplayTitle, "titanium") ||
             ContainsCaseInsensitive(DisplayTitle, "fan") || ContainsCaseInsensitive(DisplayTitle, "hull"))
    {
        ModelMat.Specular.Metalness = 0.86f;
        ModelMat.Specular.Roughness = 0.24f;
    }
    else if (ContainsCaseInsensitive(DisplayTitle, "tyre"))
    {
        ModelMat.Diffuse.BaseColor = { 0.045f, 0.048f, 0.055f };
        ModelMat.Specular.Roughness = 0.78f;
    }
    ModelMat.MaterialName = std::string(DisplayTitle);

    (void)AssignShowcaseEntryMaterial(InOutOutliner, InOutBundle, Slot, ModelMat, DisplayTitle);
    InOutOutliner.SelectSingle(Slot);
    return Slot;
}

bool AssignShowcaseEntryBaseColor(
    OutlinerPanel&            InOutOutliner,
    ShowcaseWorldSceneBundle& InOutBundle,
    OutlinerSlotToken         TargetSlot,
    ColorRgba                 SrgbSwatchColor,
    std::string_view          SwatchAlias)
{
    if (!TargetSlot.Valid())
    {
        return false;
    }

    if (OutlinerRecordEntry* Entry = InOutOutliner.AccessEntry(TargetSlot))
    {
        if (Entry->Category == ConstructSlotCategory::Folder)
        {
            Entry->FolderTint = SrgbSwatchColor;
            return true;
        }
    }

    for (ShowcaseWorldAssetEntry& Obj : InOutBundle.Objects)
    {
        if (Obj.SlotToken != TargetSlot)
        {
            continue;
        }

        MaterialSpace::SurfaceMaterial Updated = InOutBundle.Scene.MaterialRegister.InspectAuthoredMaterial(Obj.MaterialSlot);
        Updated.Diffuse.BaseColor = {
            Frontier::ColourSpace::DecodeSrgbByteToLinear(SrgbSwatchColor.Red),
            Frontier::ColourSpace::DecodeSrgbByteToLinear(SrgbSwatchColor.Green),
            Frontier::ColourSpace::DecodeSrgbByteToLinear(SrgbSwatchColor.Blue),
        };
        if (!SwatchAlias.empty())
        {
            Updated.MaterialName = std::string(SwatchAlias);
        }

        if (!Obj.DedicatedMaterial)
        {
            Obj.MaterialSlot      = InOutBundle.Scene.MaterialRegister.RegisterMaterial(Updated);
            Obj.DedicatedMaterial = true;
            if (Obj.ClusterInstanceIndex < InOutBundle.Scene.ClusterInstances.size())
            {
                InOutBundle.Scene.ClusterInstances[Obj.ClusterInstanceIndex].MaterialSlot = Obj.MaterialSlot;
            }
        }
        else
        {
            (void)InOutBundle.Scene.MaterialRegister.UpdateMaterialSlot(Obj.MaterialSlot, Updated);
        }

        if (!SwatchAlias.empty())
        {
            Obj.MaterialTitle = std::string(SwatchAlias);
            if (OutlinerRecordEntry* Entry = InOutOutliner.AccessEntry(TargetSlot))
            {
                Entry->CategoryLabel = "Geometry · " + Obj.MaterialTitle;
            }
        }
        RebuildShowcaseSceneAcceleration(InOutBundle);
        return true;
    }

    return false;
}

OutlinerSlotToken PickShowcaseAreaLightAtUv(
    const OutlinerPanel&            SourceOutliner,
    const ShowcaseWorldSceneBundle& Bundle,
    float                           NormalizedU,
    float                           NormalizedV,
    float                           MaxDistanceMeters,
    float*                          OutHitDistanceMeters) noexcept
{
    Mathematics::Axis3D RayOrigin {}, RayDir {};
    BuildCameraRay(Bundle.EditorCamera, NormalizedU, NormalizedV, RayOrigin, RayDir);

    float             ClosestDistance = MaxDistanceMeters;
    OutlinerSlotToken ClosestToken    {};

    for (const ShowcaseAreaLightLink& LightBind : Bundle.AreaLightBindings)
    {
        if (!LightBind.SlotToken.Valid() ||
            LightBind.AreaLightIndex >= Bundle.Scene.AreaLights.size() ||
            !SourceOutliner.QueryEffectiveVisibility(LightBind.SlotToken))
        {
            continue;
        }
        const auto& Quad = Bundle.Scene.AreaLights[LightBind.AreaLightIndex];
        float HitDist = 0.0f;
        if (IntersectRayOrientedQuad(
                RayOrigin,
                RayDir,
                Quad.CenterWorld,
                Quad.RightTangent,
                Quad.HalfWidthMeters,
                Quad.UpBitangent,
                Quad.HalfHeightMeters,
                ClosestDistance,
                HitDist))
        {
            ClosestDistance = HitDist;
            ClosestToken    = LightBind.SlotToken;
        }
    }

    if (OutHitDistanceMeters != nullptr)
    {
        *OutHitDistanceMeters = ClosestToken.Valid() ? ClosestDistance : 1.0e6f;
    }
    return ClosestToken;
}

OutlinerSlotToken PickShowcaseGalleryEntryAtUv(
    const OutlinerPanel&            SourceOutliner,
    const ShowcaseWorldSceneBundle& Bundle,
    float                           NormalizedU,
    float                           NormalizedV,
    float*                          OutHitDistanceMeters) noexcept
{
    Mathematics::Axis3D RayOrigin {}, RayDir {};
    BuildCameraRay(Bundle.EditorCamera, NormalizedU, NormalizedV, RayOrigin, RayDir);

    float             ClosestDistance = std::numeric_limits<float>::max();
    OutlinerSlotToken ClosestToken    {};

    for (const ShowcaseWorldAssetEntry& Obj : Bundle.Objects)
    {
        if (!Obj.SlotToken.Valid() || !SourceOutliner.QueryEffectiveVisibility(Obj.SlotToken))
        {
            continue;
        }
        if (Obj.StableIdentifier == "ground-plane")
        {
            continue; // Backdrop ground deck remains selectable in Outliner; clicking open floor/sky in viewport deselects cleanly
        }
        if (Obj.ClusterInstanceIndex >= Bundle.Scene.ClusterInstances.size())
        {
            continue;
        }
        const RigidClusterInstance& Inst = Bundle.Scene.ClusterInstances[Obj.ClusterInstanceIndex];
        float HitDist = 0.0f;
        if (IntersectClusterInstanceExactTriangles(Inst, &Obj, RayOrigin, RayDir, 0.05f, ClosestDistance, HitDist))
        {
            ClosestDistance = HitDist;
            ClosestToken    = Obj.SlotToken;
        }
    }

    // Area light quad handles win ONLY if strictly closer than the frontmost triangle surface hit
    for (const ShowcaseAreaLightLink& LightBind : Bundle.AreaLightBindings)
    {
        if (!LightBind.SlotToken.Valid() ||
            LightBind.AreaLightIndex >= Bundle.Scene.AreaLights.size() ||
            !SourceOutliner.QueryEffectiveVisibility(LightBind.SlotToken))
        {
            continue;
        }
        const auto& Quad = Bundle.Scene.AreaLights[LightBind.AreaLightIndex];
        float HitDist = 0.0f;
        if (IntersectRayOrientedQuad(
                RayOrigin,
                RayDir,
                Quad.CenterWorld,
                Quad.RightTangent,
                Quad.HalfWidthMeters,
                Quad.UpBitangent,
                Quad.HalfHeightMeters,
                ClosestDistance,
                HitDist))
        {
            ClosestDistance = HitDist;
            ClosestToken    = LightBind.SlotToken;
        }
    }

    if (OutHitDistanceMeters != nullptr)
    {
        *OutHitDistanceMeters = ClosestToken.Valid() ? ClosestDistance : 1.0e6f;
    }
    return ClosestToken;
}

Mathematics::Axis3D RaycastShowcasePlacementAtUv(
    const ShowcaseWorldSceneBundle& Bundle,
    float                           NormalizedU,
    float                           NormalizedV,
    float                           HalfHeightMeters) noexcept
{
    Mathematics::Axis3D RayOrigin {}, RayDir {};
    BuildCameraRay(Bundle.EditorCamera, NormalizedU, NormalizedV, RayOrigin, RayDir);

    // Prefer exact triangle hit against visible scene geometry (floors, turntables, tables, ground decks)
    float BestDist = 60.0f;
    bool  HitSurface = false;
    for (std::size_t Idx = 0u; Idx < Bundle.Scene.ClusterInstances.size(); ++Idx)
    {
        const RigidClusterInstance& Inst = Bundle.Scene.ClusterInstances[Idx];
        float HitDist = 0.0f;
        if (IntersectClusterInstanceExactTriangles(Inst, nullptr, RayOrigin, RayDir, 0.15f, BestDist, HitDist))
        {
            BestDist   = HitDist;
            HitSurface = true;
        }
    }
    if (HitSurface)
    {
        const Mathematics::Axis3D Hit = RayOrigin + RayDir * BestDist;
        return { Hit.X, Hit.Y, Hit.Z + std::max(0.05f, HalfHeightMeters) };
    }

    constexpr float GalleryFloorTopZ = -0.64f;
    if (std::fabs(RayDir.Z) > 1.0e-4f)
    {
        const float T = (GalleryFloorTopZ - RayOrigin.Z) / RayDir.Z;
        if (T > 0.15f && T < 30.0f)
        {
            const Mathematics::Axis3D Hit = RayOrigin + RayDir * T;
            return {
                std::clamp(Hit.X, -1.85f, 1.85f),
                std::clamp(Hit.Y, -1.80f, 1.95f),
                GalleryFloorTopZ + std::max(0.05f, HalfHeightMeters),
            };
        }
    }
    return { 0.0f, -0.85f, GalleryFloorTopZ + std::max(0.05f, HalfHeightMeters) };
}

namespace
{
[[nodiscard]] bool ContainsTokenInsensitive(std::string_view Haystack, std::string_view Needle) noexcept
{
    if (Needle.empty() || Needle.size() > Haystack.size())
    {
        return false;
    }
    for (std::size_t Start = 0u; Start + Needle.size() <= Haystack.size(); ++Start)
    {
        bool Matched = true;
        for (std::size_t Offset = 0u; Offset < Needle.size(); ++Offset)
        {
            const unsigned char A = static_cast<unsigned char>(Haystack[Start + Offset]);
            const unsigned char B = static_cast<unsigned char>(Needle[Offset]);
            if (std::tolower(A) != std::tolower(B))
            {
                Matched = false;
                break;
            }
        }
        if (Matched)
        {
            return true;
        }
    }
    return false;
}

[[nodiscard]] ColorRgba LinearColorToSrgbTint(float RedLin, float GreenLin, float BlueLin) noexcept
{
    const float MaxChan = std::max({ RedLin, GreenLin, BlueLin, 0.0f });
    float R = std::max(0.0f, RedLin);
    float G = std::max(0.0f, GreenLin);
    float B = std::max(0.0f, BlueLin);
    if (MaxChan > 1.0f)
    {
        R /= MaxChan;
        G /= MaxChan;
        B /= MaxChan;
    }
    const auto ToByte = [](float Linear) noexcept -> uint8_t {
        const float Srgb = std::pow(std::clamp(Linear, 0.0f, 1.0f), 1.0f / 2.2f);
        return static_cast<uint8_t>(std::clamp(Srgb * 255.0f + 0.5f, 8.0f, 255.0f));
    };
    return ColorRgba { ToByte(R), ToByte(G), ToByte(B), 255u };
}

[[nodiscard]] uint32_t SelectGeometrySpecimenSubMode(
    std::string_view Title,
    uint32_t         AnalyticalShapeCode,
    bool             EmissiveSurface) noexcept
{
    if (ContainsTokenInsensitive(Title, "coupe") ||
        ContainsTokenInsensitive(Title, "tourer") ||
        ContainsTokenInsensitive(Title, "sedan") ||
        ContainsTokenInsensitive(Title, "suv") ||
        ContainsTokenInsensitive(Title, "roadster") ||
        ContainsTokenInsensitive(Title, "vehicle") ||
        ContainsTokenInsensitive(Title, "hypercar") ||
        ContainsTokenInsensitive(Title, "prototype") ||
        ContainsTokenInsensitive(Title, "chassis") ||
        ContainsTokenInsensitive(Title, "alpine gt") ||
        ContainsTokenInsensitive(Title, "buggy") ||
        ContainsTokenInsensitive(Title, "rally") ||
        ContainsTokenInsensitive(Title, "car"))
    {
        return 5u; // Automotive Coupe
    }
    if (ContainsTokenInsensitive(Title, "camera"))
    {
        return 8u; // Cinema Camera / Medium Format Camera Rig
    }
    if (ContainsTokenInsensitive(Title, "fresnel") ||
        ContainsTokenInsensitive(Title, "barn-door") ||
        ContainsTokenInsensitive(Title, "spot"))
    {
        return 7u; // Studio Fresnel / Barn-Door Lamp
    }
    if (ContainsTokenInsensitive(Title, "cyclorama") ||
        ContainsTokenInsensitive(Title, "cove") ||
        ContainsTokenInsensitive(Title, "floor") ||
        ContainsTokenInsensitive(Title, "stage") ||
        ContainsTokenInsensitive(Title, "turntable") ||
        ContainsTokenInsensitive(Title, "plinth") ||
        ContainsTokenInsensitive(Title, "wall") ||
        ContainsTokenInsensitive(Title, "deck"))
    {
        return 9u; // Cyclorama / Studio Stage
    }
    if (ContainsTokenInsensitive(Title, "diffuser") ||
        ContainsTokenInsensitive(Title, "softbox") ||
        ContainsTokenInsensitive(Title, "strobe") ||
        ContainsTokenInsensitive(Title, "strip") ||
        ContainsTokenInsensitive(Title, "panel") ||
        ContainsTokenInsensitive(Title, "lightbar") ||
        ContainsTokenInsensitive(Title, "banner"))
    {
        return 6u; // Studio Softbox / Emissive Panel
    }
    if (ContainsTokenInsensitive(Title, "tire") ||
        ContainsTokenInsensitive(Title, "wheel") ||
        ContainsTokenInsensitive(Title, "rim") ||
        ContainsTokenInsensitive(Title, "torus") ||
        ContainsTokenInsensitive(Title, "ring") ||
        ContainsTokenInsensitive(Title, "arch"))
    {
        return 2u; // Torus / Wheel Ring
    }
    if (ContainsTokenInsensitive(Title, "column") ||
        ContainsTokenInsensitive(Title, "pillar") ||
        ContainsTokenInsensitive(Title, "lift") ||
        ContainsTokenInsensitive(Title, "post") ||
        ContainsTokenInsensitive(Title, "cylinder") ||
        ContainsTokenInsensitive(Title, "bollard") ||
        ContainsTokenInsensitive(Title, "pedestal") ||
        ContainsTokenInsensitive(Title, "drum"))
    {
        return 4u; // Cylinder / Lift Column
    }
    if (ContainsTokenInsensitive(Title, "cone") ||
        ContainsTokenInsensitive(Title, "tripod") ||
        ContainsTokenInsensitive(Title, "stand") ||
        ContainsTokenInsensitive(Title, "baffle") ||
        ContainsTokenInsensitive(Title, "pyramid"))
    {
        return 3u; // Cone / Studio Stand
    }
    if (AnalyticalShapeCode == 1u ||
        EmissiveSurface ||
        ContainsTokenInsensitive(Title, "orb") ||
        ContainsTokenInsensitive(Title, "sphere") ||
        ContainsTokenInsensitive(Title, "globe") ||
        ContainsTokenInsensitive(Title, "dome") ||
        ContainsTokenInsensitive(Title, "ball"))
    {
        return 0u; // Studio Shader-Ball / Emissive Orb
    }
    return 1u; // Chamfered Box / Cabinet / Workbench
}
void MixFnv1a64(uint64_t& Hash, uint64_t Word) noexcept
{
    Hash ^= Word;
    Hash *= 1099511628211ull;
}

void MixFnv1aFloat(uint64_t& Hash, float Value) noexcept
{
    uint32_t Bits = 0u;
    std::memcpy(&Bits, &Value, sizeof(uint32_t));
    MixFnv1a64(Hash, static_cast<uint64_t>(Bits));
}

[[nodiscard]] ThumbnailSheetRepository::ThumbnailMeshMaterial MakeThumbMaterialFromOpenPbr(
    const MaterialSpace::SurfaceMaterial& Mat) noexcept
{
    ThumbnailSheetRepository::ThumbnailMeshMaterial Out {};
    Out.BaseColorR         = std::clamp(Mat.Diffuse.BaseColor.R, 0.0f, 1.0f);
    Out.BaseColorG         = std::clamp(Mat.Diffuse.BaseColor.G, 0.0f, 1.0f);
    Out.BaseColorB         = std::clamp(Mat.Diffuse.BaseColor.B, 0.0f, 1.0f);
    Out.Metallic           = std::clamp(Mat.Specular.Metalness, 0.0f, 1.0f);
    Out.Roughness          = std::clamp(Mat.Specular.Roughness, 0.04f, 0.98f);
    Out.Clearcoat          = std::clamp(Mat.Clearcoat.CoatWeight, 0.0f, 1.0f);
    Out.Transmission       = std::clamp(Mat.Transmission.TransmissionWeight, 0.0f, 1.0f);
    Out.EmissionNits       = std::max(0.0f, Mat.PorosityLight.EmissionLuminanceNits);
    Out.EmissionColorR     = std::max(0.0f, Mat.PorosityLight.EmissionTint.R);
    Out.EmissionColorG     = std::max(0.0f, Mat.PorosityLight.EmissionTint.G);
    Out.EmissionColorB     = std::max(0.0f, Mat.PorosityLight.EmissionTint.B);
    Out.ClearcoatRoughness = std::clamp(Mat.Clearcoat.CoatRoughness, 0.03f, 0.45f);
    return Out;
}

struct PreparedMeshSnapshotPayload
{
    std::vector<ThumbnailSheetRepository::ThumbnailMeshVertex>   Vertices {};
    std::vector<ThumbnailSheetRepository::ThumbnailMeshMaterial> Materials {};
    ThumbnailSheetRepository::ThumbnailMeshSnapshotDesc          Desc {};
};

[[nodiscard]] bool PrepareShowcaseObjectMeshSnapshot(
    const ShowcaseWorldSceneBundle& Bundle,
    const ShowcaseWorldAssetEntry&  Bind,
    PreparedMeshSnapshotPayload&    OutPayload)
{
    OutPayload = {};

    Mathematics::Scalar3D Scale { 1.0f, 1.0f, 1.0f };
    const SpatialAcceleration::ClusterPyramid* PyramidFallback = nullptr;
    if (Bind.ClusterInstanceIndex < Bundle.Scene.ClusterInstances.size())
    {
        const auto& Inst = Bundle.Scene.ClusterInstances[Bind.ClusterInstanceIndex];
        Scale.X = (std::fabs(Inst.NonUniformScale.X) > 1.0e-4f) ? std::fabs(Inst.NonUniformScale.X) : 1.0f;
        Scale.Y = (std::fabs(Inst.NonUniformScale.Y) > 1.0e-4f) ? std::fabs(Inst.NonUniformScale.Y) : 1.0f;
        Scale.Z = (std::fabs(Inst.NonUniformScale.Z) > 1.0e-4f) ? std::fabs(Inst.NonUniformScale.Z) : 1.0f;
        PyramidFallback = Inst.PyramidAsset;
    }
    const Mathematics::Scalar3D InvScale {
        1.0f / std::max(1.0e-4f, Scale.X),
        1.0f / std::max(1.0e-4f, Scale.Y),
        1.0f / std::max(1.0e-4f, Scale.Z),
    };

    std::unordered_map<uint16_t, uint32_t> SlotToLocalMat {};
    auto ResolveLocalMaterialIndex = [&](uint16_t RawSlot) -> uint32_t {
        const auto Found = SlotToLocalMat.find(RawSlot);
        if (Found != SlotToLocalMat.end())
        {
            return Found->second;
        }
        const uint32_t NextIdx = static_cast<uint32_t>(OutPayload.Materials.size());
        const MaterialSpace::SurfaceMaterial Authored =
            Bundle.Scene.MaterialRegister.InspectAuthoredMaterial(RawSlot);
        OutPayload.Materials.push_back(MakeThumbMaterialFromOpenPbr(Authored));
        SlotToLocalMat.emplace(RawSlot, NextIdx);
        return NextIdx;
    };

    // Always register the object's primary material slot at index 0
    (void)ResolveLocalMaterialIndex(Bind.MaterialSlot);

    float MinX =  std::numeric_limits<float>::max();
    float MinY =  std::numeric_limits<float>::max();
    float MinZ =  std::numeric_limits<float>::max();
    float MaxX = -std::numeric_limits<float>::max();
    float MaxY = -std::numeric_limits<float>::max();
    float MaxZ = -std::numeric_limits<float>::max();

    auto AppendVertex = [&](Mathematics::Axis3D LocalP, Mathematics::Axis3D LocalN, uint32_t LocalMatIdx) {
        const float Px = LocalP.X * Scale.X;
        const float Py = LocalP.Y * Scale.Y;
        const float Pz = LocalP.Z * Scale.Z;
        MinX = std::min(MinX, Px);
        MinY = std::min(MinY, Py);
        MinZ = std::min(MinZ, Pz);
        MaxX = std::max(MaxX, Px);
        MaxY = std::max(MaxY, Py);
        MaxZ = std::max(MaxZ, Pz);

        const Mathematics::Axis3D ScaledN = Mathematics::NormalizeAxis(
            { LocalN.X * InvScale.X, LocalN.Y * InvScale.Y, LocalN.Z * InvScale.Z },
            { 0.0f, 0.0f, 1.0f });

        ThumbnailSheetRepository::ThumbnailMeshVertex V {};
        V.PosX          = Px;
        V.PosY          = Py;
        V.PosZ          = Pz;
        V.MaterialIndex = LocalMatIdx;
        V.NormalX       = ScaledN.X;
        V.NormalY       = ScaledN.Y;
        V.NormalZ       = ScaledN.Z;
        OutPayload.Vertices.push_back(V);
    };

    if (!Bind.LocalSmoothTriangles.empty())
    {
        OutPayload.Vertices.reserve(Bind.LocalSmoothTriangles.size() * 3u);
        for (const CachedLocalSmoothTriangle& Tri : Bind.LocalSmoothTriangles)
        {
            const uint16_t RawSlot =
                (Tri.MaterialSlotOverride != UnassignedMaterialOverride) ? Tri.MaterialSlotOverride : Bind.MaterialSlot;
            const uint32_t MatIdx = ResolveLocalMaterialIndex(RawSlot);
            AppendVertex(Tri.Corner0, Tri.Normal0, MatIdx);
            AppendVertex(Tri.Corner1, Tri.Normal1, MatIdx);
            AppendVertex(Tri.Corner2, Tri.Normal2, MatIdx);
        }
    }
    else if (PyramidFallback != nullptr && !PyramidFallback->Clusters.empty() &&
             !PyramidFallback->Triangles.empty() && !PyramidFallback->Positions.empty())
    {
        for (const auto& Cl : PyramidFallback->Clusters)
        {
            if (Cl.HierarchyLevel != 0u)
            {
                continue;
            }
            const uint32_t Start = Cl.TriangleStartOffset;
            const uint32_t End   = std::min<uint32_t>(
                Start + Cl.TriangleCount,
                static_cast<uint32_t>(PyramidFallback->Triangles.size()));
            for (uint32_t TriIdx = Start; TriIdx < End; ++TriIdx)
            {
                const auto& Tri = PyramidFallback->Triangles[TriIdx];
                if (Tri.VertexIndex0 >= PyramidFallback->Positions.size() ||
                    Tri.VertexIndex1 >= PyramidFallback->Positions.size() ||
                    Tri.VertexIndex2 >= PyramidFallback->Positions.size())
                {
                    continue;
                }
                const Mathematics::Axis3D P0 = PyramidFallback->Positions[Tri.VertexIndex0];
                const Mathematics::Axis3D P1 = PyramidFallback->Positions[Tri.VertexIndex1];
                const Mathematics::Axis3D P2 = PyramidFallback->Positions[Tri.VertexIndex2];
                const uint16_t RawSlot =
                    (Tri.MaterialOrdinal != 0u) ? Tri.MaterialOrdinal : Bind.MaterialSlot;
                const uint32_t MatIdx = ResolveLocalMaterialIndex(RawSlot);
                const Mathematics::Axis3D N0 = SpatialAcceleration::UnpackClusterOctahedralUnitVector(Tri.PackedNormal0);
                const Mathematics::Axis3D N1 = SpatialAcceleration::UnpackClusterOctahedralUnitVector(Tri.PackedNormal1);
                const Mathematics::Axis3D N2 = SpatialAcceleration::UnpackClusterOctahedralUnitVector(Tri.PackedNormal2);
                AppendVertex(P0, N0, MatIdx);
                AppendVertex(P1, N1, MatIdx);
                AppendVertex(P2, N2, MatIdx);
            }
        }
    }
    else
    {
        return false;
    }

    if (OutPayload.Vertices.empty() || OutPayload.Materials.empty() || MinX > MaxX)
    {
        return false;
    }

    const MaterialSpace::SurfaceMaterial BaseMat =
        Bundle.Scene.MaterialRegister.InspectAuthoredMaterial(Bind.MaterialSlot);
    const bool EmissiveSurface = (BaseMat.PorosityLight.EmissionLuminanceNits > 0.25f);
    const ColorRgba Tint = EmissiveSurface
        ? LinearColorToSrgbTint(
              BaseMat.PorosityLight.EmissionTint.R,
              BaseMat.PorosityLight.EmissionTint.G,
              BaseMat.PorosityLight.EmissionTint.B)
        : LinearColorToSrgbTint(
              BaseMat.Diffuse.BaseColor.R,
              BaseMat.Diffuse.BaseColor.G,
              BaseMat.Diffuse.BaseColor.B);

    // Deterministic content hash over geometry + bounds + material table so identical placed instances share 1 GPU capture
    uint64_t Hash = 14695981039346656037ull;
    MixFnv1a64(Hash, static_cast<uint64_t>(OutPayload.Vertices.size()));
    MixFnv1a64(Hash, static_cast<uint64_t>(OutPayload.Materials.size()));
    MixFnv1aFloat(Hash, MinX);
    MixFnv1aFloat(Hash, MinY);
    MixFnv1aFloat(Hash, MinZ);
    MixFnv1aFloat(Hash, MaxX);
    MixFnv1aFloat(Hash, MaxY);
    MixFnv1aFloat(Hash, MaxZ);
    for (const auto& M : OutPayload.Materials)
    {
        MixFnv1aFloat(Hash, M.BaseColorR);
        MixFnv1aFloat(Hash, M.BaseColorG);
        MixFnv1aFloat(Hash, M.BaseColorB);
        MixFnv1aFloat(Hash, M.Metallic);
        MixFnv1aFloat(Hash, M.Roughness);
        MixFnv1aFloat(Hash, M.Clearcoat);
        MixFnv1aFloat(Hash, M.Transmission);
        MixFnv1aFloat(Hash, M.EmissionNits);
        MixFnv1aFloat(Hash, M.EmissionColorR);
        MixFnv1aFloat(Hash, M.EmissionColorG);
        MixFnv1aFloat(Hash, M.EmissionColorB);
    }
    const std::size_t Stride = std::max<std::size_t>(1u, OutPayload.Vertices.size() / 64u);
    for (std::size_t V = 0u; V < OutPayload.Vertices.size(); V += Stride)
    {
        const auto& Vert = OutPayload.Vertices[V];
        MixFnv1aFloat(Hash, Vert.PosX);
        MixFnv1aFloat(Hash, Vert.PosY);
        MixFnv1aFloat(Hash, Vert.PosZ);
        MixFnv1a64(Hash, static_cast<uint64_t>(Vert.MaterialIndex));
    }

    OutPayload.Desc.Vertices      = OutPayload.Vertices;
    OutPayload.Desc.Materials     = OutPayload.Materials;
    OutPayload.Desc.BoundsMin[0]  = MinX;
    OutPayload.Desc.BoundsMin[1]  = MinY;
    OutPayload.Desc.BoundsMin[2]  = MinZ;
    OutPayload.Desc.BoundsMax[0]  = MaxX;
    OutPayload.Desc.BoundsMax[1]  = MaxY;
    OutPayload.Desc.BoundsMax[2]  = MaxZ;
    OutPayload.Desc.FallbackTint  = Tint;
    OutPayload.Desc.ContentHash64 = Hash;
    return true;
}
} // namespace

uint32_t BakeShowcaseOutlinerIcons(
    OutlinerPanel&                  InOutOutliner,
    const ShowcaseWorldSceneBundle& Bundle,
    ThumbnailSheetRepository&       InOutRepository)
{
    InOutRepository.ClearEntries();

    // Collect tokens first so AccessEntry mutations stay completely safe
    std::vector<OutlinerSlotToken> Tokens;
    Tokens.reserve(InOutOutliner.QueryEntries().size());
    for (const OutlinerRecordEntry& Rec : InOutOutliner.QueryEntries())
    {
        Tokens.push_back(Rec.Token);
    }

    // Cache identical (mesh + material) GPU PBR screenshots so repeated identical props (e.g. 4 tripods) capture once
    std::unordered_map<uint64_t, std::vector<uint8_t>> SnapshotCache {};
    PreparedMeshSnapshotPayload Payload {};

    uint32_t BakedCount = 0u;
    for (const OutlinerSlotToken Token : Tokens)
    {
        OutlinerRecordEntry* Entry = InOutOutliner.AccessEntry(Token);
        if (Entry == nullptr)
        {
            continue;
        }
        // Only placed scene geometry objects use GPU PBR mesh screenshots;
        // lights, cameras, folders, layer groups, and environment items retain their crisp SVG vector icons.
        if (Entry->Category != ConstructSlotCategory::GeometryVolume ||
            Entry->DomainTag.starts_with("env:") ||
            Entry->DomainTag.starts_with("world:"))
        {
            Entry->IconTileIndex = OutlinerNoIconTile;
            continue;
        }

        const ShowcaseWorldAssetEntry* MatchedObj = nullptr;
        for (const ShowcaseWorldAssetEntry& Bind : Bundle.Objects)
        {
            if (Bind.SlotToken == Token)
            {
                MatchedObj = &Bind;
                break;
            }
        }

        if (MatchedObj == nullptr)
        {
            Entry->IconTileIndex = OutlinerNoIconTile;
            continue;
        }

        if (PrepareShowcaseObjectMeshSnapshot(Bundle, *MatchedObj, Payload))
        {
            const auto CachedIt = SnapshotCache.find(Payload.Desc.ContentHash64);
            if (CachedIt != SnapshotCache.end() && !CachedIt->second.empty())
            {
                Entry->IconTileIndex = InOutRepository.RegisterPrebakedTileRgba(
                    Entry->Title,
                    ContentCategory::Geometry,
                    Payload.Desc.FallbackTint,
                    Payload.Desc.ContentHash64,
                    CachedIt->second);
            }
            else
            {
                std::vector<uint8_t> CapturedRgba {};
                Entry->IconTileIndex =
                    InOutRepository.BakeAndRegisterMeshSnapshotTile(Entry->Title, Payload.Desc, &CapturedRgba);
                if (!CapturedRgba.empty())
                {
                    SnapshotCache.emplace(Payload.Desc.ContentHash64, std::move(CapturedRgba));
                }
            }
            ++BakedCount;
        }
        else
        {
            // Safety fallback if a GeometryVolume somehow has no triangles yet
            const MaterialSpace::SurfaceMaterial Mat =
                Bundle.Scene.MaterialRegister.InspectAuthoredMaterial(MatchedObj->MaterialSlot);
            ThumbnailSheetRepository::ThumbnailGpuBakeDesc Desc {};
            Desc.Category     = ContentCategory::Geometry;
            Desc.SubMode      = SelectGeometrySpecimenSubMode(Entry->Title, MatchedObj->SphericalPrimitive ? 1u : 0u, Mat.PorosityLight.EmissionLuminanceNits > 0.25f);
            Desc.Tint         = LinearColorToSrgbTint(Mat.Diffuse.BaseColor.R, Mat.Diffuse.BaseColor.G, Mat.Diffuse.BaseColor.B);
            Desc.Metallic     = std::clamp(Mat.Specular.Metalness, 0.0f, 1.0f);
            Desc.Roughness    = std::clamp(Mat.Specular.Roughness, 0.04f, 0.96f);
            Desc.Clearcoat    = std::clamp(Mat.Clearcoat.CoatWeight, 0.0f, 1.0f);
            Desc.Transmission = std::clamp(Mat.Transmission.TransmissionWeight, 0.0f, 1.0f);
            Desc.Emission     = std::max(0.0f, Mat.PorosityLight.EmissionLuminanceNits);
            Entry->IconTileIndex = InOutRepository.BakeAndRegisterSpecimenTile(Entry->Title, Desc);
            ++BakedCount;
        }
    }

    return BakedCount;
}

bool BakeSingleShowcaseOutlinerIcon(
    OutlinerPanel&                  InOutOutliner,
    const ShowcaseWorldSceneBundle& Bundle,
    ThumbnailSheetRepository&       InOutRepository,
    OutlinerSlotToken               TargetToken)
{
    OutlinerRecordEntry* Entry = InOutOutliner.AccessEntry(TargetToken);
    if (Entry == nullptr)
    {
        return false;
    }
    if (Entry->Category != ConstructSlotCategory::GeometryVolume ||
        Entry->DomainTag.starts_with("env:") ||
        Entry->DomainTag.starts_with("world:"))
    {
        Entry->IconTileIndex = OutlinerNoIconTile;
        return false;
    }

    const ShowcaseWorldAssetEntry* MatchedObj = nullptr;
    for (const ShowcaseWorldAssetEntry& Bind : Bundle.Objects)
    {
        if (Bind.SlotToken == TargetToken)
        {
            MatchedObj = &Bind;
            break;
        }
    }
    if (MatchedObj == nullptr)
    {
        return false;
    }

    PreparedMeshSnapshotPayload Payload {};
    if (!PrepareShowcaseObjectMeshSnapshot(Bundle, *MatchedObj, Payload))
    {
        return false;
    }

    if (Entry->IconTileIndex != OutlinerNoIconTile &&
        InOutRepository.RebakeExistingMeshSnapshotTile(Entry->IconTileIndex, Payload.Desc))
    {
        return true;
    }

    Entry->IconTileIndex = InOutRepository.BakeAndRegisterMeshSnapshotTile(Entry->Title, Payload.Desc);
    return Entry->IconTileIndex != OutlinerNoIconTile;
}

} // namespace Frontier::GeometricRaster
