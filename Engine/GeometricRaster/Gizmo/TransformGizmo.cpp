/*============================================================================================================================================
                                                              TRANSFORMGIZMO.CPP
============================================================================================================================================*/
// 🧩 Implementation of Slate GizmoPRO 3D & 2D procedural geometry builder and skew-line / ray-plane / Ctrl-snap drag solver

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/GeometricRaster/Gizmo/TransformGizmo.h"

#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Frontier::Editor
{

namespace
{

// Exact Slate GizmoPRO palette (SultanAladin/Slate References/Gizmo.html)
constexpr Mathematics::Scalar3D ColorAxisX      { 0.878f, 0.078f, 0.078f }; // #E01414
constexpr Mathematics::Scalar3D ColorAxisY      { 0.071f, 0.831f, 0.039f }; // #12D40A
constexpr Mathematics::Scalar3D ColorAxisZ      { 0.082f, 0.376f, 0.878f }; // #1560E0
constexpr Mathematics::Scalar3D ColorPlaneYZ    { 0.122f, 0.780f, 0.780f }; // #1FC7C7
constexpr Mathematics::Scalar3D ColorPlaneXZ    { 0.784f, 0.118f, 0.784f }; // #C81EC8
constexpr Mathematics::Scalar3D ColorPlaneXY    { 0.878f, 0.804f, 0.071f }; // #E0CD12
constexpr Mathematics::Scalar3D ColorCenterRing { 1.000f, 1.000f, 1.000f }; // #FFFFFF

void AppendTriangle(
    std::vector<GizmoGPUVertex>& OutStream,
    Mathematics::Axis3D          P0,
    Mathematics::Axis3D          P1,
    Mathematics::Axis3D          P2,
    Mathematics::Axis3D          Normal,
    Mathematics::Scalar3D        Color,
    float                        Alpha,
    float                        ShadingWeight,
    GizmoHandleOrdinal           Handle)
{
    const float OrdFloat = static_cast<float>(static_cast<uint32_t>(Handle));
    OutStream.push_back({
        Mathematics::PackGPUAxis4(P0, Alpha),
        Mathematics::PackGPUAxis4(Normal, OrdFloat),
        Mathematics::PackGPUAxis4(Color, ShadingWeight),
    });
    OutStream.push_back({
        Mathematics::PackGPUAxis4(P1, Alpha),
        Mathematics::PackGPUAxis4(Normal, OrdFloat),
        Mathematics::PackGPUAxis4(Color, ShadingWeight),
    });
    OutStream.push_back({
        Mathematics::PackGPUAxis4(P2, Alpha),
        Mathematics::PackGPUAxis4(Normal, OrdFloat),
        Mathematics::PackGPUAxis4(Color, ShadingWeight),
    });
}

void ConstructOrthonormalBasis(
    Mathematics::Axis3D  AxisDir,
    Mathematics::Axis3D& OutTangentU,
    Mathematics::Axis3D& OutTangentV) noexcept
{
    const Mathematics::Axis3D Ref = std::abs(AxisDir.Y) < 0.90f
        ? Mathematics::Axis3D{ 0.0f, 1.0f, 0.0f }
        : Mathematics::Axis3D{ 1.0f, 0.0f, 0.0f };
    OutTangentU = Mathematics::NormalizeAxis(Mathematics::EvaluateCross(Ref, AxisDir));
    OutTangentV = Mathematics::NormalizeAxis(Mathematics::EvaluateCross(AxisDir, OutTangentU));
}

void AppendConeHandle(
    std::vector<GizmoGPUVertex>& OutStream,
    Mathematics::Axis3D          Center,
    Mathematics::Axis3D          AxisDir,
    float                        Radius,
    float                        Height,
    Mathematics::Scalar3D        Color,
    GizmoHandleOrdinal           Handle)
{
    constexpr uint32_t Segments = 24u;
    Mathematics::Axis3D U {}, V {};
    ConstructOrthonormalBasis(AxisDir, U, V);

    const Mathematics::Axis3D TipPoint       = Center + AxisDir * (Height * 0.5f);
    const Mathematics::Axis3D OriginCenter = Center - AxisDir * (Height * 0.5f);

    for (uint32_t Seg = 0u; Seg < Segments; ++Seg)
    {
        const float θ0 = (static_cast<float>(Seg) / static_cast<float>(Segments)) * Constants::TauFloat;
        const float θ1 = (static_cast<float>(Seg + 1u) / static_cast<float>(Segments)) * Constants::TauFloat;
        const Mathematics::Axis3D R0 = U * std::cos(θ0) + V * std::sin(θ0);
        const Mathematics::Axis3D R1 = U * std::cos(θ1) + V * std::sin(θ1);
        const Mathematics::Axis3D B0 = OriginCenter + R0 * Radius;
        const Mathematics::Axis3D B1 = OriginCenter + R1 * Radius;
        const Mathematics::Axis3D SideNormal = Mathematics::NormalizeAxis(R0 + R1 + AxisDir * (Radius / Height));

        AppendTriangle(OutStream, B0, B1, TipPoint, SideNormal, Color, 1.0f, 1.0f, Handle);
        AppendTriangle(OutStream, OriginCenter, B1, B0, AxisDir * -1.0f, Color, 1.0f, 1.0f, Handle);
    }
}

void AppendCylinderHandle(
    std::vector<GizmoGPUVertex>& OutStream,
    Mathematics::Axis3D          Center,
    Mathematics::Axis3D          AxisDir,
    float                        Radius,
    float                        Height,
    Mathematics::Scalar3D        Color,
    GizmoHandleOrdinal           Handle,
    float                        ShadingWeight = 1.0f,
    float                        Alpha         = 1.0f)
{
    constexpr uint32_t Segments = 24u;
    Mathematics::Axis3D U {}, V {};
    ConstructOrthonormalBasis(AxisDir, U, V);

    const Mathematics::Axis3D BotCenter = Center - AxisDir * (Height * 0.5f);
    const Mathematics::Axis3D TopCenter = Center + AxisDir * (Height * 0.5f);

    for (uint32_t Seg = 0u; Seg < Segments; ++Seg)
    {
        const float θ0 = (static_cast<float>(Seg) / static_cast<float>(Segments)) * Constants::TauFloat;
        const float θ1 = (static_cast<float>(Seg + 1u) / static_cast<float>(Segments)) * Constants::TauFloat;
        const Mathematics::Axis3D R0 = U * std::cos(θ0) + V * std::sin(θ0);
        const Mathematics::Axis3D R1 = U * std::cos(θ1) + V * std::sin(θ1);

        const Mathematics::Axis3D P00 = BotCenter + R0 * Radius;
        const Mathematics::Axis3D P10 = BotCenter + R1 * Radius;
        const Mathematics::Axis3D P11 = TopCenter + R1 * Radius;
        const Mathematics::Axis3D P01 = TopCenter + R0 * Radius;
        const Mathematics::Axis3D SideNormal = Mathematics::NormalizeAxis(R0 + R1);

        AppendTriangle(OutStream, P00, P10, P11, SideNormal, Color, Alpha, ShadingWeight, Handle);
        AppendTriangle(OutStream, P00, P11, P01, SideNormal, Color, Alpha, ShadingWeight, Handle);
        AppendTriangle(OutStream, TopCenter, P01, P11, AxisDir, Color, Alpha, ShadingWeight, Handle);
        AppendTriangle(OutStream, BotCenter, P10, P00, AxisDir * -1.0f, Color, Alpha, ShadingWeight, Handle);
    }
}

void AppendActiveRotationCircleAndSweep(
    std::vector<GizmoGPUVertex>& OutStream,
    Mathematics::Axis3D          Pivot,
    Mathematics::Axis3D          AxisU,
    Mathematics::Axis3D          AxisV,
    float                        RingRadius,
    float                        InnerWedgeRadius,
    float                        HalfBand,
    float                        StartAngleRad,
    float                        DeltaAngleDeg,
    Mathematics::Scalar3D        Color,
    GizmoHandleOrdinal           Handle)
{
    constexpr uint32_t CircleSegs = 64u;
    const float InnerRingR = std::max(0.01f, RingRadius - HalfBand);
    const float OuterRingR = RingRadius + HalfBand;
    const Mathematics::Axis3D Normal = Mathematics::NormalizeAxis(Mathematics::EvaluateCross(AxisU, AxisV));

    // Full 360-degree crisp guide circle around the active rotation axis
    for (uint32_t Seg = 0u; Seg < CircleSegs; ++Seg)
    {
        const float A0 = (static_cast<float>(Seg) / static_cast<float>(CircleSegs)) * Constants::TauFloat;
        const float A1 = (static_cast<float>(Seg + 1u) / static_cast<float>(CircleSegs)) * Constants::TauFloat;
        const Mathematics::Axis3D Dir0 = AxisU * std::cos(A0) + AxisV * std::sin(A0);
        const Mathematics::Axis3D Dir1 = AxisU * std::cos(A1) + AxisV * std::sin(A1);
        const Mathematics::Axis3D I0   = Pivot + Dir0 * InnerRingR;
        const Mathematics::Axis3D O0   = Pivot + Dir0 * OuterRingR;
        const Mathematics::Axis3D O1   = Pivot + Dir1 * OuterRingR;
        const Mathematics::Axis3D I1   = Pivot + Dir1 * InnerRingR;

        AppendTriangle(OutStream, I0, O0, O1, Normal, Color, 1.0f, 0.0f, Handle);
        AppendTriangle(OutStream, I0, O1, I1, Normal, Color, 1.0f, 0.0f, Handle);
        AppendTriangle(OutStream, I0, O1, O0, Normal * -1.0f, Color, 1.0f, 0.0f, Handle);
        AppendTriangle(OutStream, I0, I1, O1, Normal * -1.0f, Color, 1.0f, 0.0f, Handle);
    }

    // Translucent swept angular sector + radial start/current spokes showing exact rotated arc
    const float DeltaRad = DeltaAngleDeg * Constants::DegToRadFloat;
    const float AbsRad   = std::fabs(DeltaRad);
    if (AbsRad > 0.005f)
    {
        const uint32_t SweepSegs = std::clamp(static_cast<uint32_t>(std::ceil(AbsRad / (5.0f * Constants::DegToRadFloat))), 2u, 64u);
        for (uint32_t Seg = 0u; Seg < SweepSegs; ++Seg)
        {
            const float T0 = static_cast<float>(Seg) / static_cast<float>(SweepSegs);
            const float T1 = static_cast<float>(Seg + 1u) / static_cast<float>(SweepSegs);
            const float A0 = StartAngleRad + DeltaRad * T0;
            const float A1 = StartAngleRad + DeltaRad * T1;
            const Mathematics::Axis3D Dir0 = AxisU * std::cos(A0) + AxisV * std::sin(A0);
            const Mathematics::Axis3D Dir1 = AxisU * std::cos(A1) + AxisV * std::sin(A1);
            const Mathematics::Axis3D I0   = Pivot + Dir0 * InnerWedgeRadius;
            const Mathematics::Axis3D O0   = Pivot + Dir0 * InnerRingR;
            const Mathematics::Axis3D O1   = Pivot + Dir1 * InnerRingR;
            const Mathematics::Axis3D I1   = Pivot + Dir1 * InnerWedgeRadius;

            AppendTriangle(OutStream, I0, O0, O1, Normal, Color, 0.30f, 0.0f, Handle);
            AppendTriangle(OutStream, I0, O1, I1, Normal, Color, 0.30f, 0.0f, Handle);
            AppendTriangle(OutStream, I0, O1, O0, Normal * -1.0f, Color, 0.30f, 0.0f, Handle);
            AppendTriangle(OutStream, I0, I1, O1, Normal * -1.0f, Color, 0.30f, 0.0f, Handle);
        }
    }

    auto AppendSpoke = [&](float AngleRad, Mathematics::Scalar3D SpokeColor)
    {
        const Mathematics::Axis3D Dir = AxisU * std::cos(AngleRad) + AxisV * std::sin(AngleRad);
        const float SpokeLen = std::max(0.01f, InnerRingR - InnerWedgeRadius);
        const float SpokeMid = 0.5f * (InnerWedgeRadius + InnerRingR);
        AppendCylinderHandle(OutStream, Pivot + Dir * SpokeMid, Dir, HalfBand * 0.55f, SpokeLen, SpokeColor, Handle, 0.0f, 1.0f);
    };
    AppendSpoke(StartAngleRad, ColorCenterRing);
    AppendSpoke(StartAngleRad + DeltaRad, Color);
}

void AppendPlaneQuadHandle(
    std::vector<GizmoGPUVertex>& OutStream,
    Mathematics::Axis3D          Pivot,
    Mathematics::Axis3D          AxisU,
    Mathematics::Axis3D          AxisV,
    float                        TipDist,
    float                        HalfSize,
    float                        BorderWidth,
    Mathematics::Scalar3D        Color,
    GizmoHandleOrdinal           Handle)
{
    const Mathematics::Axis3D QuadCenter = Pivot + (AxisU + AxisV) * (TipDist - HalfSize);
    const Mathematics::Axis3D Inner      = QuadCenter - AxisU * HalfSize - AxisV * HalfSize;
    const Mathematics::Axis3D BackU      = QuadCenter + AxisU * HalfSize - AxisV * HalfSize;
    const Mathematics::Axis3D Outer      = QuadCenter + AxisU * HalfSize + AxisV * HalfSize;
    const Mathematics::Axis3D BackV      = QuadCenter - AxisU * HalfSize + AxisV * HalfSize;
    const Mathematics::Axis3D Normal     = Mathematics::NormalizeAxis(Mathematics::EvaluateCross(AxisU, AxisV));

    // Double-sided translucent quad (alpha = 0.28 per Slate Gizmo.html)
    AppendTriangle(OutStream, Inner, BackU, Outer, Normal, Color, 0.28f, 0.0f, Handle);
    AppendTriangle(OutStream, Inner, Outer, BackV, Normal, Color, 0.28f, 0.0f, Handle);
    AppendTriangle(OutStream, Inner, Outer, BackU, Normal * -1.0f, Color, 0.28f, 0.0f, Handle);
    AppendTriangle(OutStream, Inner, BackV, Outer, Normal * -1.0f, Color, 0.28f, 0.0f, Handle);

    // Two opaque outer border edges ONLY: BackU -> Outer and Outer -> BackV
    const Mathematics::Axis3D OffsetN = Normal * (BorderWidth * 0.2f);
    const Mathematics::Axis3D Edge1A  = BackU - AxisU * BorderWidth + OffsetN;
    const Mathematics::Axis3D Edge1B  = Outer - AxisU * BorderWidth + OffsetN;
    AppendTriangle(OutStream, BackU + OffsetN, Outer + OffsetN, Edge1B, Normal, Color, 1.0f, 0.0f, Handle);
    AppendTriangle(OutStream, BackU + OffsetN, Edge1B, Edge1A, Normal, Color, 1.0f, 0.0f, Handle);

    const Mathematics::Axis3D Edge2A  = Outer - AxisV * BorderWidth + OffsetN;
    const Mathematics::Axis3D Edge2B  = BackV - AxisV * BorderWidth + OffsetN;
    AppendTriangle(OutStream, Outer + OffsetN, BackV + OffsetN, Edge2B, Normal, Color, 1.0f, 0.0f, Handle);
    AppendTriangle(OutStream, Outer + OffsetN, Edge2B, Edge2A, Normal, Color, 1.0f, 0.0f, Handle);
}

void AppendRotationArcHandle(
    std::vector<GizmoGPUVertex>& OutStream,
    Mathematics::Axis3D          Pivot,
    Mathematics::Axis3D          AxisU,
    Mathematics::Axis3D          AxisV,
    float                        ArcRadius,
    float                        HalfBand,
    Mathematics::Scalar3D        Color,
    GizmoHandleOrdinal           Handle,
    bool                         FullGimbalRing = false)
{
    const uint32_t Segments  = FullGimbalRing ? 64u : 24u;
    const float    StartAng  = FullGimbalRing ? 0.0f : (Constants::PiFloat * 0.25f - 15.5f * Constants::DegToRadFloat);
    const float    TotalSpan = FullGimbalRing ? Constants::TauFloat : (31.0f * Constants::DegToRadFloat);
    const float    Band      = FullGimbalRing ? (HalfBand * 0.52f) : HalfBand;
    const float    InnerR    = std::max(0.01f, ArcRadius - Band);
    const float    OuterR    = ArcRadius + Band;
    const Mathematics::Axis3D Normal = Mathematics::NormalizeAxis(Mathematics::EvaluateCross(AxisU, AxisV));

    // Also add a subtle 3D tube rim when drawing full gimbal rings so edge-on rings remain visible from 90 deg grazing views!
    const Mathematics::Axis3D AxialHalf = Normal * (FullGimbalRing ? (Band * 0.65f) : 0.0f);

    for (uint32_t Seg = 0u; Seg < Segments; ++Seg)
    {
        const float T0 = static_cast<float>(Seg) / static_cast<float>(Segments);
        const float T1 = static_cast<float>(Seg + 1u) / static_cast<float>(Segments);
        const float A0 = StartAng + T0 * TotalSpan;
        const float A1 = StartAng + T1 * TotalSpan;

        const Mathematics::Axis3D Dir0 = AxisU * std::cos(A0) + AxisV * std::sin(A0);
        const Mathematics::Axis3D Dir1 = AxisU * std::cos(A1) + AxisV * std::sin(A1);

        const Mathematics::Axis3D I0 = Pivot + Dir0 * InnerR;
        const Mathematics::Axis3D O0 = Pivot + Dir0 * OuterR;
        const Mathematics::Axis3D O1 = Pivot + Dir1 * OuterR;
        const Mathematics::Axis3D I1 = Pivot + Dir1 * InnerR;

        AppendTriangle(OutStream, I0, O0, O1, Normal, Color, 1.0f, 0.0f, Handle);
        AppendTriangle(OutStream, I0, O1, I1, Normal, Color, 1.0f, 0.0f, Handle);
        AppendTriangle(OutStream, I0, O1, O0, Normal * -1.0f, Color, 1.0f, 0.0f, Handle);
        AppendTriangle(OutStream, I0, I1, O1, Normal * -1.0f, Color, 1.0f, 0.0f, Handle);

        if (FullGimbalRing)
        {
            const Mathematics::Axis3D Mid0A = Pivot + Dir0 * ArcRadius - AxialHalf;
            const Mathematics::Axis3D Mid0B = Pivot + Dir0 * ArcRadius + AxialHalf;
            const Mathematics::Axis3D Mid1B = Pivot + Dir1 * ArcRadius + AxialHalf;
            const Mathematics::Axis3D Mid1A = Pivot + Dir1 * ArcRadius - AxialHalf;
            const Mathematics::Axis3D OutN  = Mathematics::NormalizeAxis(Dir0 + Dir1);
            AppendTriangle(OutStream, Mid0A, Mid1A, Mid1B, OutN, Color, 1.0f, 0.0f, Handle);
            AppendTriangle(OutStream, Mid0A, Mid1B, Mid0B, OutN, Color, 1.0f, 0.0f, Handle);
            AppendTriangle(OutStream, Mid0A, Mid1B, Mid1A, OutN * -1.0f, Color, 1.0f, 0.0f, Handle);
            AppendTriangle(OutStream, Mid0A, Mid0B, Mid1B, OutN * -1.0f, Color, 1.0f, 0.0f, Handle);
        }
    }
}

void AppendBillboardTorusRing(
    std::vector<GizmoGPUVertex>& OutStream,
    Mathematics::Axis3D          Pivot,
    Mathematics::Axis3D          CamRight,
    Mathematics::Axis3D          CamUp,
    float                        MajorRadius,
    float                        TubeRadius)
{
    constexpr uint32_t RingSegs = 40u;
    constexpr uint32_t TubeSegs = 8u;
    const Mathematics::Axis3D CamNormal = Mathematics::NormalizeAxis(Mathematics::EvaluateCross(CamRight, CamUp));

    for (uint32_t Maj = 0u; Maj < RingSegs; ++Maj)
    {
        const float φ0 = (static_cast<float>(Maj) / static_cast<float>(RingSegs)) * Constants::TauFloat;
        const float φ1 = (static_cast<float>(Maj + 1u) / static_cast<float>(RingSegs)) * Constants::TauFloat;
        const Mathematics::Axis3D Rad0 = CamRight * std::cos(φ0) + CamUp * std::sin(φ0);
        const Mathematics::Axis3D Rad1 = CamRight * std::cos(φ1) + CamUp * std::sin(φ1);

        for (uint32_t Min = 0u; Min < TubeSegs; ++Min)
        {
            const float θ0 = (static_cast<float>(Min) / static_cast<float>(TubeSegs)) * Constants::TauFloat;
            const float θ1 = (static_cast<float>(Min + 1u) / static_cast<float>(TubeSegs)) * Constants::TauFloat;

            const Mathematics::Axis3D P00 = Pivot + Rad0 * (MajorRadius + TubeRadius * std::cos(θ0)) + CamNormal * (TubeRadius * std::sin(θ0));
            const Mathematics::Axis3D P10 = Pivot + Rad1 * (MajorRadius + TubeRadius * std::cos(θ0)) + CamNormal * (TubeRadius * std::sin(θ0));
            const Mathematics::Axis3D P11 = Pivot + Rad1 * (MajorRadius + TubeRadius * std::cos(θ1)) + CamNormal * (TubeRadius * std::sin(θ1));
            const Mathematics::Axis3D P01 = Pivot + Rad0 * (MajorRadius + TubeRadius * std::cos(θ1)) + CamNormal * (TubeRadius * std::sin(θ1));

            AppendTriangle(OutStream, P00, P10, P11, CamNormal, ColorCenterRing, 1.0f, 0.0f, GizmoHandleOrdinal::CenterRing);
            AppendTriangle(OutStream, P00, P11, P01, CamNormal, ColorCenterRing, 1.0f, 0.0f, GizmoHandleOrdinal::CenterRing);
        }
    }
}

[[nodiscard]] float SnapIncrement(float RawReading, float StepSize) noexcept
{
    if (StepSize <= 1.0e-6f)
    {
        return RawReading;
    }
    return std::round(RawReading / StepSize) * StepSize;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                               CONFIGURATION & GEOMETRY STREAM
//------------------------------------------------------------------------------------------------------------------------

void TransformGizmo::ConfigureDimensionMode(GizmoDimensionMode Mode) noexcept
{
    DimensionMode = Mode;
}

void TransformGizmo::ConfigureHandleFilter(GizmoHandleFilter Filter) noexcept
{
    HandleFilter = Filter;
}

void TransformGizmo::ConfigureCoordinateSpace(GizmoCoordinateSpace Space) noexcept
{
    CoordinateSpace = Space;
}

void TransformGizmo::ConfigureAnchor(
    Mathematics::Axis3D PivotOrigin,
    float               ConstantWorldRadius,
    float               NewAnchorYawDegrees) noexcept
{
    ConfigureAnchor(PivotOrigin, ConstantWorldRadius, Mathematics::Axis3D{ 0.0f, 0.0f, NewAnchorYawDegrees });
}

void TransformGizmo::ConfigureAnchor(
    Mathematics::Axis3D PivotOrigin,
    float               ConstantWorldRadius,
    Mathematics::Axis3D NewAnchorEulerDegrees,
    Mathematics::Axis3D NewParentEulerDegrees) noexcept
{
    PivotPosition               = PivotOrigin;
    WorldRadius                 = std::max(0.01f, ConstantWorldRadius);
    AnchorRotationDegrees       = (DimensionMode == GizmoDimensionMode::Spatial3D)
        ? NewAnchorEulerDegrees
        : Mathematics::Axis3D{ 0.0f, 0.0f, 0.0f };
    ParentAnchorRotationDegrees = (DimensionMode == GizmoDimensionMode::Spatial3D)
        ? NewParentEulerDegrees
        : Mathematics::Axis3D{ 0.0f, 0.0f, 0.0f };
}

void TransformGizmo::EvaluateOrientedAxes(
    Mathematics::Axis3D& OutAxisX,
    Mathematics::Axis3D& OutAxisY,
    Mathematics::Axis3D& OutAxisZ) const noexcept
{
    if (DimensionMode == GizmoDimensionMode::Spatial3D && CoordinateSpace == GizmoCoordinateSpace::Local)
    {
        Mathematics::EvaluateEulerZyxBasisDegrees(AnchorRotationDegrees, OutAxisX, OutAxisY, OutAxisZ);
    }
    else if (DimensionMode == GizmoDimensionMode::Spatial3D && CoordinateSpace == GizmoCoordinateSpace::Global)
    {
        Mathematics::EvaluateEulerZyxBasisDegrees(ParentAnchorRotationDegrees, OutAxisX, OutAxisY, OutAxisZ);
    }
    else
    {
        OutAxisX = { 1.0f, 0.0f, 0.0f };
        OutAxisY = { 0.0f, 1.0f, 0.0f };
        OutAxisZ = { 0.0f, 0.0f, 1.0f };
    }
}

void TransformGizmo::AssignHoveredHandle(GizmoHandleOrdinal Handle) noexcept
{
    HoveredHandle = Handle;
}

std::vector<GizmoGPUVertex> TransformGizmo::BuildTriangleStream(
    Mathematics::Axis3D CameraRight,
    Mathematics::Axis3D CameraUp,
    Mathematics::Axis3D CameraForward) const
{
    (void)CameraForward;
    std::vector<GizmoGPUVertex> Stream;
    Stream.reserve(DimensionMode == GizmoDimensionMode::Spatial3D ? 4200u : 2400u);

    const bool EmitTranslate = (HandleFilter == GizmoHandleFilter::Universal || HandleFilter == GizmoHandleFilter::TranslateOnly);
    const bool EmitRotate    = (HandleFilter == GizmoHandleFilter::Universal || HandleFilter == GizmoHandleFilter::RotateOnly);
    const bool EmitScale     = (HandleFilter == GizmoHandleFilter::Universal || HandleFilter == GizmoHandleFilter::ScaleOnly);

    const float L       = WorldRadius;
    const float TipDist = 0.95f * L;
    const float CylDist = TipDist - 0.28f * L; // 0.67 * L

    Mathematics::Axis3D UnitX {}, UnitY {}, UnitZ {};
    EvaluateOrientedAxes(UnitX, UnitY, UnitZ);

    const Mathematics::Axis3D RightN = DimensionMode == GizmoDimensionMode::Planar2D
        ? UnitX
        : Mathematics::NormalizeAxis(CameraRight, UnitX);
    const Mathematics::Axis3D UpN = DimensionMode == GizmoDimensionMode::Planar2D
        ? UnitY
        : Mathematics::NormalizeAxis(CameraUp, UnitY);

    // Pure white axis stem: o----- [scale gizmo]  <space>  [cone transform gizmo>
    // Starts strictly at the billboarded white center ring's outer rim (never entering the circle)
    // and terminates cleanly before the scale cylinder collar (or cone base when TranslateOnly),
    // leaving a crisp gap between the scale cylinder and translate cone with zero penetration.
    const float StemRadius    = 0.0105f * L;
    const float RingOuterRim  = 0.168f * L;
    const float StemFinish    = EmitScale ? (CylDist - 0.062f * L) : (TipDist - 0.092f * L);

    auto AppendWhiteAxisStem = [&](Mathematics::Axis3D AxisDir, GizmoHandleOrdinal StemOrdinal)
    {
        const float ProjX      = Mathematics::EvaluateDot(AxisDir, RightN);
        const float ProjY      = Mathematics::EvaluateDot(AxisDir, UpN);
        const float ScreenProj = std::sqrt(ProjX * ProjX + ProjY * ProjY);
        const float RimStart   = (ScreenProj > 0.20f) ? (RingOuterRim / ScreenProj) : StemFinish;
        if (StemFinish > RimStart + 0.015f * L)
        {
            const float StemLen = StemFinish - RimStart;
            const float StemMid = 0.5f * (RimStart + StemFinish);
            AppendCylinderHandle(Stream, PivotPosition + AxisDir * StemMid, AxisDir, StemRadius, StemLen, ColorCenterRing, StemOrdinal, 0.0f);
        }
    };

    if (EmitTranslate || EmitScale)
    {
        const GizmoHandleOrdinal StemXOrd = EmitTranslate ? GizmoHandleOrdinal::TranslateX : GizmoHandleOrdinal::ScaleX;
        const GizmoHandleOrdinal StemYOrd = EmitTranslate ? GizmoHandleOrdinal::TranslateY : GizmoHandleOrdinal::ScaleY;
        AppendWhiteAxisStem(UnitX, StemXOrd);
        AppendWhiteAxisStem(UnitY, StemYOrd);
    }

    // +X / +U and +Y / +V Translate Cones & Inboard Scale Cylinders (shared by 3D & 2D)
    if (EmitTranslate)
    {
        AppendConeHandle(Stream, PivotPosition + UnitX * TipDist, UnitX, 0.055f * L, 0.18f * L, ColorAxisX, GizmoHandleOrdinal::TranslateX);
        AppendConeHandle(Stream, PivotPosition + UnitY * TipDist, UnitY, 0.055f * L, 0.18f * L, ColorAxisY, GizmoHandleOrdinal::TranslateY);
        AppendPlaneQuadHandle(Stream, PivotPosition, UnitX, UnitY, TipDist, 0.08f * L, 0.011f * L, ColorPlaneXY, GizmoHandleOrdinal::PlaneXY);
    }
    if (EmitScale)
    {
        AppendCylinderHandle(Stream, PivotPosition + UnitX * CylDist, UnitX, 0.048f * L, 0.12f * L, ColorAxisX, GizmoHandleOrdinal::ScaleX);
        AppendCylinderHandle(Stream, PivotPosition + UnitY * CylDist, UnitY, 0.048f * L, 0.12f * L, ColorAxisY, GizmoHandleOrdinal::ScaleY);
    }
    const bool FullGimbal = (HandleFilter == GizmoHandleFilter::RotateOnly && DimensionMode == GizmoDimensionMode::Spatial3D);
    const float RotRingRadius = FullGimbal ? (0.78f * L) : (TipDist * 0.62f);

    if (EmitRotate)
    {
        AppendRotationArcHandle(Stream, PivotPosition, UnitX, UnitY, RotRingRadius, 0.034f * L, ColorAxisZ, GizmoHandleOrdinal::RotateZ, FullGimbal);
    }

    if (DimensionMode == GizmoDimensionMode::Spatial3D)
    {
        if (EmitTranslate || EmitScale)
        {
            const GizmoHandleOrdinal StemZOrd = EmitTranslate ? GizmoHandleOrdinal::TranslateZ : GizmoHandleOrdinal::ScaleZ;
            AppendWhiteAxisStem(UnitZ, StemZOrd);
        }
        if (EmitTranslate)
        {
            AppendConeHandle(Stream, PivotPosition + UnitZ * TipDist, UnitZ, 0.055f * L, 0.18f * L, ColorAxisZ, GizmoHandleOrdinal::TranslateZ);
            AppendPlaneQuadHandle(Stream, PivotPosition, UnitY, UnitZ, TipDist, 0.08f * L, 0.011f * L, ColorPlaneYZ, GizmoHandleOrdinal::PlaneYZ);
            AppendPlaneQuadHandle(Stream, PivotPosition, UnitX, UnitZ, TipDist, 0.08f * L, 0.011f * L, ColorPlaneXZ, GizmoHandleOrdinal::PlaneXZ);
        }
        if (EmitScale)
        {
            AppendCylinderHandle(Stream, PivotPosition + UnitZ * CylDist, UnitZ, 0.048f * L, 0.12f * L, ColorAxisZ, GizmoHandleOrdinal::ScaleZ);
        }
        if (EmitRotate)
        {
            AppendRotationArcHandle(Stream, PivotPosition, UnitY, UnitZ, RotRingRadius, 0.034f * L, ColorAxisX, GizmoHandleOrdinal::RotateX, FullGimbal);
            AppendRotationArcHandle(Stream, PivotPosition, UnitZ, UnitX, RotRingRadius, 0.034f * L, ColorAxisY, GizmoHandleOrdinal::RotateY, FullGimbal);
        }
    }

    // Active drag visual guides:
    //  - Rotation: full 360-degree circle around the rotating axis + translucent swept angle wedge + start/current spokes
    //  - Single-axis Translate / Scale: extended axis travel line + start-origin anchor tick
    if (ActiveDragHandle == GizmoHandleOrdinal::RotateX ||
        ActiveDragHandle == GizmoHandleOrdinal::RotateY ||
        ActiveDragHandle == GizmoHandleOrdinal::RotateZ)
    {
        const Mathematics::Scalar3D RotColor =
            (ActiveDragHandle == GizmoHandleOrdinal::RotateX) ? ColorAxisX
            : ((ActiveDragHandle == GizmoHandleOrdinal::RotateY) ? ColorAxisY : ColorAxisZ);
        AppendActiveRotationCircleAndSweep(
            Stream,
            DragStartPivotPosition,
            DragAxisPrimary,
            DragAxisSecondary,
            RotRingRadius,
            0.175f * L,
            0.015f * L,
            DragInitialAngleRad,
            DragCurrentAngleDeltaDeg,
            RotColor,
            ActiveDragHandle);
    }
    else if (ActiveDragHandle == GizmoHandleOrdinal::TranslateX ||
             ActiveDragHandle == GizmoHandleOrdinal::TranslateY ||
             ActiveDragHandle == GizmoHandleOrdinal::TranslateZ ||
             ActiveDragHandle == GizmoHandleOrdinal::ScaleX ||
             ActiveDragHandle == GizmoHandleOrdinal::ScaleY ||
             ActiveDragHandle == GizmoHandleOrdinal::ScaleZ)
    {
        const Mathematics::Scalar3D GuideColor =
            (ActiveDragHandle == GizmoHandleOrdinal::TranslateX || ActiveDragHandle == GizmoHandleOrdinal::ScaleX) ? ColorAxisX
            : ((ActiveDragHandle == GizmoHandleOrdinal::TranslateY || ActiveDragHandle == GizmoHandleOrdinal::ScaleY) ? ColorAxisY : ColorAxisZ);
        const float GuideLength = 32.0f * L;
        AppendCylinderHandle(Stream, DragStartPivotPosition, DragAxisPrimary, 0.0060f * L, GuideLength, GuideColor, ActiveDragHandle, 0.0f, 0.60f);
        AppendCylinderHandle(Stream, DragStartPivotPosition, DragAxisPrimary, 0.026f * L, 0.014f * L, ColorCenterRing, ActiveDragHandle, 0.0f, 1.0f);
    }

    AppendBillboardTorusRing(Stream, PivotPosition, RightN, UpN, 0.16f * L, 0.008f * L);

    return Stream;
}

//------------------------------------------------------------------------------------------------------------------------
//                                              RAY-AXIS & RAY-PLANE DRAG SOLVER
//------------------------------------------------------------------------------------------------------------------------

float TransformGizmo::EvaluateAxisRayParameter(
    Mathematics::Axis3D  AxisOrigin,
    Mathematics::Axis3D  AxisDirection,
    const ViewportRay3D& Ray) noexcept
{
    const Mathematics::Axis3D W0    = AxisOrigin - Ray.Origin;
    const float               A     = Mathematics::EvaluateDot(AxisDirection, AxisDirection);
    const float               B     = Mathematics::EvaluateDot(AxisDirection, Ray.Direction);
    const float               C     = Mathematics::EvaluateDot(Ray.Direction, Ray.Direction);
    const float               D     = Mathematics::EvaluateDot(AxisDirection, W0);
    const float               E     = Mathematics::EvaluateDot(Ray.Direction, W0);
    const float               Denom = A * C - B * B;
    if (std::abs(Denom) < 1.0e-6f)
    {
        return 0.0f;
    }
    return (B * E - C * D) / Denom;
}

bool TransformGizmo::EvaluatePlaneRayIntersection(
    Mathematics::Axis3D  PlaneOrigin,
    Mathematics::Axis3D  PlaneNormal,
    const ViewportRay3D& Ray,
    Mathematics::Axis3D& OutIntersection) noexcept
{
    const float Denom = Mathematics::EvaluateDot(PlaneNormal, Ray.Direction);
    if (std::abs(Denom) < 1.0e-6f)
    {
        return false;
    }
    const float T = Mathematics::EvaluateDot(PlaneOrigin - Ray.Origin, PlaneNormal) / Denom;
    if (T < 0.0f)
    {
        return false;
    }
    OutIntersection = Ray.Origin + Ray.Direction * T;
    return true;
}

GizmoHandleOrdinal TransformGizmo::EvaluateRayHover(
    const ViewportRay3D& Ray,
    Mathematics::Axis3D  CameraRight,
    Mathematics::Axis3D  CameraUp) const noexcept
{
    const float L = WorldRadius;
    if (L <= 1.0e-5f)
    {
        return GizmoHandleOrdinal::None;
    }

    const bool EmitTranslate = (HandleFilter == GizmoHandleFilter::Universal || HandleFilter == GizmoHandleFilter::TranslateOnly);
    const bool EmitRotate    = (HandleFilter == GizmoHandleFilter::Universal || HandleFilter == GizmoHandleFilter::RotateOnly);
    const bool EmitScale     = (HandleFilter == GizmoHandleFilter::Universal || HandleFilter == GizmoHandleFilter::ScaleOnly);
    const bool Spatial       = (DimensionMode == GizmoDimensionMode::Spatial3D);

    GizmoHandleOrdinal BestHandle = GizmoHandleOrdinal::None;
    float              BestScore  = 1.0f; // Normalized: candidate distance / candidate threshold (must stay < 1)

    Mathematics::Axis3D UnitAxes[3] {};
    EvaluateOrientedAxes(UnitAxes[0], UnitAxes[1], UnitAxes[2]);
    const GizmoHandleOrdinal  TranslateOrd[3] = { GizmoHandleOrdinal::TranslateX, GizmoHandleOrdinal::TranslateY, GizmoHandleOrdinal::TranslateZ };
    const GizmoHandleOrdinal  ScaleOrd[3]     = { GizmoHandleOrdinal::ScaleX, GizmoHandleOrdinal::ScaleY, GizmoHandleOrdinal::ScaleZ };
    const uint32_t            AxisCount       = Spatial ? 3u : 2u;

    // Axis handles: measure the closest distance between the cursor ray and each axis stem.
    // The scale cylinder occupies 0.61L..0.73L along the stem; the translate cone/stem owns the rest.
    for (uint32_t AxisIdx = 0u; AxisIdx < AxisCount; ++AxisIdx)
    {
        const Mathematics::Axis3D AxisDir = UnitAxes[AxisIdx];
        const float RawParam  = EvaluateAxisRayParameter(PivotPosition, AxisDir, Ray);
        const float StemParam = std::clamp(RawParam, 0.10f * L, 1.06f * L);
        const Mathematics::Axis3D StemPoint = PivotPosition + AxisDir * StemParam;
        const Mathematics::Axis3D ToPoint   = StemPoint - Ray.Origin;
        const float RayParam = Mathematics::EvaluateDot(ToPoint, Ray.Direction);
        if (RayParam < 0.0f)
        {
            continue;
        }
        const Mathematics::Axis3D ClosestOnRay = Ray.Origin + Ray.Direction * RayParam;
        const Mathematics::Axis3D Offset       = StemPoint - ClosestOnRay;
        const float Distance = std::sqrt(Mathematics::EvaluateDot(Offset, Offset));
        const float Score    = Distance / (0.085f * L);
        if (Score >= BestScore)
        {
            continue;
        }
        const bool InScaleBand = (StemParam >= 0.56f * L && StemParam <= 0.78f * L);
        if (EmitScale && InScaleBand)
        {
            BestHandle = ScaleOrd[AxisIdx];
            BestScore  = Score;
        }
        else if (EmitTranslate)
        {
            BestHandle = TranslateOrd[AxisIdx];
            BestScore  = Score;
        }
        else if (EmitScale)
        {
            BestHandle = ScaleOrd[AxisIdx];
            BestScore  = Score;
        }
    }

    // Plane quads: ray-plane hit inside the 0.08L half-size quad centred at 0.87L along (U + V).
    if (EmitTranslate)
    {
        struct PlaneCandidate
        {
            Mathematics::Axis3D U;
            Mathematics::Axis3D V;
            GizmoHandleOrdinal  Ordinal;
        };
        const PlaneCandidate Planes[3] = {
            { UnitAxes[1], UnitAxes[2], GizmoHandleOrdinal::PlaneYZ },
            { UnitAxes[0], UnitAxes[2], GizmoHandleOrdinal::PlaneXZ },
            { UnitAxes[0], UnitAxes[1], GizmoHandleOrdinal::PlaneXY },
        };
        const uint32_t PlaneCount = Spatial ? 3u : 1u;
        for (uint32_t PlaneIdx = 0u; PlaneIdx < PlaneCount; ++PlaneIdx)
        {
            const PlaneCandidate& Candidate = Planes[Spatial ? PlaneIdx : 2u];
            const Mathematics::Axis3D Normal = Mathematics::NormalizeAxis(
                Mathematics::EvaluateCross(Candidate.U, Candidate.V), { 0.0f, 0.0f, 1.0f });
            Mathematics::Axis3D HitPoint {};
            if (!EvaluatePlaneRayIntersection(PivotPosition, Normal, Ray, HitPoint))
            {
                continue;
            }
            const Mathematics::Axis3D Local = HitPoint - PivotPosition;
            const float Du = Mathematics::EvaluateDot(Local, Candidate.U);
            const float Dv = Mathematics::EvaluateDot(Local, Candidate.V);
            const float Score = std::max(std::abs(Du - 0.87f * L), std::abs(Dv - 0.87f * L)) / (0.11f * L);
            if (Score < BestScore)
            {
                BestHandle = Candidate.Ordinal;
                BestScore  = Score;
            }
        }
    }

    // Rotation arcs / 360-degree gimbal rings:
    if (EmitRotate)
    {
        struct ArcCandidate
        {
            Mathematics::Axis3D U;
            Mathematics::Axis3D V;
            GizmoHandleOrdinal  Ordinal;
        };
        const ArcCandidate Arcs[3] = {
            { UnitAxes[1], UnitAxes[2], GizmoHandleOrdinal::RotateX },
            { UnitAxes[2], UnitAxes[0], GizmoHandleOrdinal::RotateY },
            { UnitAxes[0], UnitAxes[1], GizmoHandleOrdinal::RotateZ },
        };
        const bool     FullGimbal = (HandleFilter == GizmoHandleFilter::RotateOnly && Spatial);
        const float    RingR      = FullGimbal ? (0.78f * L) : (0.589f * L);
        const uint32_t ArcCount   = Spatial ? 3u : 1u;
        for (uint32_t ArcIdx = 0u; ArcIdx < ArcCount; ++ArcIdx)
        {
            const ArcCandidate& Candidate = Arcs[Spatial ? ArcIdx : 2u];
            const Mathematics::Axis3D Normal = Mathematics::NormalizeAxis(
                Mathematics::EvaluateCross(Candidate.U, Candidate.V), { 0.0f, 0.0f, 1.0f });

            if (FullGimbal)
            {
                // 3D ray-to-circle closest distance (works at ALL camera angles including 90-degree edge-on rings!)
                float MinRingDist = 1.0e30f;
                constexpr uint32_t Segs = 48u;
                Mathematics::Axis3D PrevPt = PivotPosition + Candidate.U * RingR;
                for (uint32_t S = 1u; S <= Segs; ++S)
                {
                    const float Ang = (static_cast<float>(S) / static_cast<float>(Segs)) * Constants::TauFloat;
                    const Mathematics::Axis3D CurPt = PivotPosition + Candidate.U * (std::cos(Ang) * RingR) + Candidate.V * (std::sin(Ang) * RingR);
                    const Mathematics::Axis3D SegDir = CurPt - PrevPt;
                    const float SegLen = Mathematics::EvaluateLength(SegDir);
                    if (SegLen > 1.0e-6f)
                    {
                        const Mathematics::Axis3D UnitSeg = SegDir * (1.0f / SegLen);
                        const float TSeg = std::clamp(EvaluateAxisRayParameter(PrevPt, UnitSeg, Ray), 0.0f, SegLen);
                        const Mathematics::Axis3D PtOnCircle = PrevPt + UnitSeg * TSeg;
                        const float TRay = Mathematics::EvaluateDot(PtOnCircle - Ray.Origin, Ray.Direction);
                        if (TRay > 0.0f)
                        {
                            const Mathematics::Axis3D ClosestRay = Ray.Origin + Ray.Direction * TRay;
                            MinRingDist = std::min(MinRingDist, Mathematics::EvaluateDistance(PtOnCircle, ClosestRay));
                        }
                    }
                    PrevPt = CurPt;
                }
                const float RingScore = MinRingDist / (0.068f * L);
                if (RingScore < BestScore)
                {
                    BestHandle = Candidate.Ordinal;
                    BestScore  = RingScore;
                }
                continue;
            }

            Mathematics::Axis3D HitPoint {};
            if (!EvaluatePlaneRayIntersection(PivotPosition, Normal, Ray, HitPoint))
            {
                continue;
            }
            const Mathematics::Axis3D Local  = HitPoint - PivotPosition;
            const float Radius  = std::sqrt(Mathematics::EvaluateDot(Local, Local));
            const float RadialScore = std::abs(Radius - RingR) / (0.075f * L);
            if (RadialScore >= 1.0f)
            {
                continue;
            }
            const float Angle = std::atan2(Mathematics::EvaluateDot(Local, Candidate.V), Mathematics::EvaluateDot(Local, Candidate.U));
            float AngleDelta = std::abs(Angle - Constants::PiFloat * 0.25f);
            if (AngleDelta > Constants::PiFloat)
            {
                AngleDelta = Constants::TauFloat - AngleDelta;
            }
            if (AngleDelta > (15.5f + 7.0f) * Constants::DegToRadFloat)
            {
                continue;
            }
            if (RadialScore < BestScore)
            {
                BestHandle = Candidate.Ordinal;
                BestScore  = RadialScore;
            }
        }
    }

    // Centre ring: ray hit on the camera-facing plane at the 0.16L billboard radius.
    {
        const Mathematics::Axis3D RingNormal = Mathematics::NormalizeAxis(
            Mathematics::EvaluateCross(CameraRight, CameraUp), { 0.0f, 0.0f, 1.0f });
        Mathematics::Axis3D HitPoint {};
        if (EvaluatePlaneRayIntersection(PivotPosition, RingNormal, Ray, HitPoint))
        {
            const Mathematics::Axis3D Local  = HitPoint - PivotPosition;
            const float Radius = std::sqrt(Mathematics::EvaluateDot(Local, Local));
            const float Score  = std::abs(Radius - 0.16f * L) / (0.055f * L);
            if (Score < BestScore)
            {
                BestHandle = GizmoHandleOrdinal::CenterRing;
                BestScore  = Score;
            }
        }
    }

    return BestHandle;
}

bool TransformGizmo::BeginDragInteraction(
    GizmoHandleOrdinal                   PickedHandle,
    const ViewportRay3D&                 InitialRay,
    const Mathematics::SpatialTransform& BaselineTransform,
    Mathematics::Axis3D                  CameraRight,
    Mathematics::Axis3D                  CameraUp) noexcept
{
    if (PickedHandle == GizmoHandleOrdinal::None)
    {
        return false;
    }

    ActiveDragHandle         = PickedHandle;
    DragStartTransform       = BaselineTransform;
    DragStartPivotPosition   = PivotPosition;
    DragCurrentAngleDeltaDeg = 0.0f;
    DragCurrentLinearDelta   = 0.0f;
    DragActiveHudReadout.clear();

    Mathematics::Axis3D LocalX {}, LocalY {}, LocalZ {};
    EvaluateOrientedAxes(LocalX, LocalY, LocalZ);

    switch (PickedHandle)
    {
        case GizmoHandleOrdinal::TranslateX:
        case GizmoHandleOrdinal::ScaleX:
            DragAxisPrimary      = LocalX;
            DragInitialAxisParam = EvaluateAxisRayParameter(PivotPosition, DragAxisPrimary, InitialRay);
            DragActiveHudReadout = (PickedHandle == GizmoHandleOrdinal::ScaleX)
                ? (DimensionMode == GizmoDimensionMode::Planar2D ? "U  scale x1.00" : "X  scale x1.00")
                : (DimensionMode == GizmoDimensionMode::Planar2D ? "U  +0.00 uv" : "X  +0.00 m");
            return true;

        case GizmoHandleOrdinal::TranslateY:
        case GizmoHandleOrdinal::ScaleY:
            DragAxisPrimary      = LocalY;
            DragInitialAxisParam = EvaluateAxisRayParameter(PivotPosition, DragAxisPrimary, InitialRay);
            DragActiveHudReadout = (PickedHandle == GizmoHandleOrdinal::ScaleY)
                ? (DimensionMode == GizmoDimensionMode::Planar2D ? "V  scale x1.00" : "Y  scale x1.00")
                : (DimensionMode == GizmoDimensionMode::Planar2D ? "V  +0.00 uv" : "Y  +0.00 m");
            return true;

        case GizmoHandleOrdinal::TranslateZ:
        case GizmoHandleOrdinal::ScaleZ:
            DragAxisPrimary      = LocalZ;
            DragInitialAxisParam = EvaluateAxisRayParameter(PivotPosition, DragAxisPrimary, InitialRay);
            DragActiveHudReadout = (PickedHandle == GizmoHandleOrdinal::ScaleZ) ? "Z  scale x1.00" : "Z  +0.00 m";
            return true;

        case GizmoHandleOrdinal::PlaneYZ:
        case GizmoHandleOrdinal::RotateX:
            DragAxisPrimary   = LocalY;
            DragAxisSecondary = LocalZ;
            DragPlaneNormal   = LocalX;
            break;

        case GizmoHandleOrdinal::PlaneXZ:
        case GizmoHandleOrdinal::RotateY:
            DragAxisPrimary   = LocalZ;
            DragAxisSecondary = LocalX;
            DragPlaneNormal   = LocalY;
            break;

        case GizmoHandleOrdinal::PlaneXY:
        case GizmoHandleOrdinal::RotateZ:
            DragAxisPrimary   = LocalX;
            DragAxisSecondary = LocalY;
            DragPlaneNormal   = LocalZ;
            break;

        case GizmoHandleOrdinal::CenterRing:
            DragAxisPrimary   = Mathematics::NormalizeAxis(CameraRight, { 1.0f, 0.0f, 0.0f });
            DragAxisSecondary = Mathematics::NormalizeAxis(CameraUp, { 0.0f, 1.0f, 0.0f });
            DragPlaneNormal   = Mathematics::NormalizeAxis(Mathematics::EvaluateCross(DragAxisPrimary, DragAxisSecondary));
            break;

        default:
            ActiveDragHandle = GizmoHandleOrdinal::None;
            return false;
    }

    const bool IsRotationHandle =
        (PickedHandle == GizmoHandleOrdinal::RotateX ||
         PickedHandle == GizmoHandleOrdinal::RotateY ||
         PickedHandle == GizmoHandleOrdinal::RotateZ);
    const float PlaneCos = std::fabs(Mathematics::EvaluateDot(DragPlaneNormal, InitialRay.Direction));

    DragGrazingLinearMode = false;
    DragUnwrappedDeltaRad = 0.0f;

    if (IsRotationHandle && PlaneCos < 0.16f)
    {
        // Grazing / edge-on rotation ring: the ring projects onto screen along Cross(ViewDir, PlaneNormal),
        // which is strictly orthogonal to ViewDir (condition number 1.0 everywhere along the projected line).
        DragGrazingLinearMode = true;
        DragGrazingTangent    = Mathematics::NormalizeAxis(
            Mathematics::EvaluateCross(InitialRay.Direction, DragPlaneNormal),
            DragAxisSecondary);
        const Mathematics::Axis3D Radial = Mathematics::NormalizeAxis(
            Mathematics::EvaluateCross(DragGrazingTangent, DragPlaneNormal),
            DragAxisPrimary);
        DragInitialAngleRad  = std::atan2(
            Mathematics::EvaluateDot(Radial, DragAxisSecondary),
            Mathematics::EvaluateDot(Radial, DragAxisPrimary));
        DragPrevRawAngleRad  = DragInitialAngleRad;
        DragInitialAxisParam = EvaluateAxisRayParameter(PivotPosition, DragGrazingTangent, InitialRay);
    }
    else
    {
        if (!EvaluatePlaneRayIntersection(PivotPosition, DragPlaneNormal, InitialRay, DragInitialPlaneHit))
        {
            ActiveDragHandle = GizmoHandleOrdinal::None;
            return false;
        }
        const Mathematics::Axis3D LocalVec = DragInitialPlaneHit - PivotPosition;
        DragInitialAngleRad = std::atan2(
            Mathematics::EvaluateDot(LocalVec, DragAxisSecondary),
            Mathematics::EvaluateDot(LocalVec, DragAxisPrimary));
        DragPrevRawAngleRad = DragInitialAngleRad;
    }

    if (PickedHandle == GizmoHandleOrdinal::RotateX)      { DragActiveHudReadout = "X  +0.0 deg"; }
    else if (PickedHandle == GizmoHandleOrdinal::RotateY) { DragActiveHudReadout = "Y  +0.0 deg"; }
    else if (PickedHandle == GizmoHandleOrdinal::RotateZ) { DragActiveHudReadout = DimensionMode == GizmoDimensionMode::Planar2D ? "UV  +0.0 deg" : "Z  +0.0 deg"; }
    else if (PickedHandle == GizmoHandleOrdinal::PlaneYZ) { DragActiveHudReadout = "YZ  (+0.00, +0.00) m"; }
    else if (PickedHandle == GizmoHandleOrdinal::PlaneXZ) { DragActiveHudReadout = "XZ  (+0.00, +0.00) m"; }
    else if (PickedHandle == GizmoHandleOrdinal::PlaneXY) { DragActiveHudReadout = "XY  (+0.00, +0.00) m"; }
    else if (PickedHandle == GizmoHandleOrdinal::CenterRing) { DragActiveHudReadout = "Free  (+0.00, +0.00) m"; }
    return true;
}

GizmoInteractionDelta TransformGizmo::EvaluateDragInteraction(
    const ViewportRay3D&                    CurrentRay,
    bool                                    SnapModifierActive,
    const Configuration::GizmoSnapSettings& SnapSettings,
    Mathematics::SpatialTransform&          InOutTransform) noexcept
{
    GizmoInteractionDelta Out {};
    if (ActiveDragHandle == GizmoHandleOrdinal::None)
    {
        return Out;
    }

    const float MoveStep = DimensionMode == GizmoDimensionMode::Planar2D
        ? SnapSettings.UVMoveStepUnits
        : SnapSettings.SpatialMoveStepMeters;

    char Buffer[96]{};

    if (ActiveDragHandle == GizmoHandleOrdinal::TranslateX ||
        ActiveDragHandle == GizmoHandleOrdinal::TranslateY ||
        ActiveDragHandle == GizmoHandleOrdinal::TranslateZ)
    {
        float RawDelta = EvaluateAxisRayParameter(DragStartPivotPosition, DragAxisPrimary, CurrentRay) - DragInitialAxisParam;
        if (SnapModifierActive)
        {
            RawDelta = SnapIncrement(RawDelta, MoveStep);
        }

        Out.TranslationDelta    = DragAxisPrimary * RawDelta;
        InOutTransform.Position = DragStartTransform.Position + Out.TranslationDelta;
        PivotPosition           = InOutTransform.Position;
        Out.TransformChanged    = true;
        DragCurrentLinearDelta  = RawDelta;

        const char AxisChar = ActiveDragHandle == GizmoHandleOrdinal::TranslateX
            ? (DimensionMode == GizmoDimensionMode::Planar2D ? 'U' : 'X')
            : (ActiveDragHandle == GizmoHandleOrdinal::TranslateY
                ? (DimensionMode == GizmoDimensionMode::Planar2D ? 'V' : 'Y')
                : 'Z');
        const char* UnitSuffix = (DimensionMode == GizmoDimensionMode::Planar2D) ? " uv" : " m";
        std::snprintf(Buffer, sizeof(Buffer), "%c  %+.2f%s", AxisChar, RawDelta, UnitSuffix);
        Out.HudReadout       = Buffer;
        DragActiveHudReadout = Out.HudReadout;
        return Out;
    }

    if (ActiveDragHandle == GizmoHandleOrdinal::ScaleX ||
        ActiveDragHandle == GizmoHandleOrdinal::ScaleY ||
        ActiveDragHandle == GizmoHandleOrdinal::ScaleZ)
    {
        const float RawDelta = (EvaluateAxisRayParameter(DragStartPivotPosition, DragAxisPrimary, CurrentRay) - DragInitialAxisParam) / std::max(WorldRadius, 0.01f);
        float       Factor   = std::max(0.05f, 1.0f + RawDelta);
        if (SnapModifierActive)
        {
            Factor = std::max(0.05f, SnapIncrement(Factor, SnapSettings.ScaleFactorStep));
        }

        Mathematics::Scalar3D Mult { 1.0f, 1.0f, 1.0f };
        const char*           AxisTag = "X";
        if (ActiveDragHandle == GizmoHandleOrdinal::ScaleX) { Mult.X = Factor; AxisTag = DimensionMode == GizmoDimensionMode::Planar2D ? "U" : "X"; }
        if (ActiveDragHandle == GizmoHandleOrdinal::ScaleY) { Mult.Y = Factor; AxisTag = DimensionMode == GizmoDimensionMode::Planar2D ? "V" : "Y"; }
        if (ActiveDragHandle == GizmoHandleOrdinal::ScaleZ) { Mult.Z = Factor; AxisTag = "Z"; }

        Out.ScaleMultiplier  = Mult;
        InOutTransform.Scale = {
            DragStartTransform.Scale.X * Mult.X,
            DragStartTransform.Scale.Y * Mult.Y,
            DragStartTransform.Scale.Z * Mult.Z,
        };
        // Note: WorldRadius intentionally stays constant per Slate GizmoPRO rule!
        Out.TransformChanged   = true;
        DragCurrentLinearDelta = Factor;
        std::snprintf(Buffer, sizeof(Buffer), "%s  scale x%.2f", AxisTag, Factor);
        Out.HudReadout       = Buffer;
        DragActiveHudReadout = Out.HudReadout;
        return Out;
    }

    if (ActiveDragHandle == GizmoHandleOrdinal::PlaneYZ ||
        ActiveDragHandle == GizmoHandleOrdinal::PlaneXZ ||
        ActiveDragHandle == GizmoHandleOrdinal::PlaneXY ||
        ActiveDragHandle == GizmoHandleOrdinal::CenterRing)
    {
        Mathematics::Axis3D CurrentHit {};
        if (!EvaluatePlaneRayIntersection(DragStartPivotPosition, DragPlaneNormal, CurrentRay, CurrentHit))
        {
            return Out;
        }
        Mathematics::Axis3D Offset = CurrentHit - DragInitialPlaneHit;
        if (SnapModifierActive)
        {
            const float CompU = SnapIncrement(Mathematics::EvaluateDot(Offset, DragAxisPrimary), MoveStep);
            const float CompV = SnapIncrement(Mathematics::EvaluateDot(Offset, DragAxisSecondary), MoveStep);
            Offset = DragAxisPrimary * CompU + DragAxisSecondary * CompV;
        }

        Out.TranslationDelta    = Offset;
        InOutTransform.Position = DragStartTransform.Position + Offset;
        PivotPosition           = InOutTransform.Position;
        Out.TransformChanged    = true;
        DragCurrentLinearDelta  = std::sqrt(Mathematics::EvaluateDot(Offset, Offset));

        const char* PlaneTag = ActiveDragHandle == GizmoHandleOrdinal::PlaneYZ ? "YZ"
            : (ActiveDragHandle == GizmoHandleOrdinal::PlaneXZ ? "XZ"
            : (ActiveDragHandle == GizmoHandleOrdinal::CenterRing ? "Free" : "XY"));
        const float PlaneDistU = Mathematics::EvaluateDot(Offset, DragAxisPrimary);
        const float PlaneDistV = Mathematics::EvaluateDot(Offset, DragAxisSecondary);
        std::snprintf(Buffer, sizeof(Buffer), "%s  (%+.2f, %+.2f) m", PlaneTag, PlaneDistU, PlaneDistV);
        Out.HudReadout       = Buffer;
        DragActiveHudReadout = Out.HudReadout;
        return Out;
    }

    // Rotation Arc / 360° Gimbal Ring drag (continuous unwrapped angle + grazing tangent fallback)
    float DeltaDeg = 0.0f;
    if (DragGrazingLinearMode)
    {
        const float RingR = std::max(0.05f, ((HandleFilter == GizmoHandleFilter::RotateOnly && DimensionMode == GizmoDimensionMode::Spatial3D) ? 0.78f : 0.589f) * WorldRadius);
        const float LinearDisp = EvaluateAxisRayParameter(DragStartPivotPosition, DragGrazingTangent, CurrentRay) - DragInitialAxisParam;
        DragUnwrappedDeltaRad  = LinearDisp / RingR;
        DeltaDeg               = DragUnwrappedDeltaRad * Constants::RadToDegFloat;
    }
    else
    {
        Mathematics::Axis3D CurrentHit {};
        if (!EvaluatePlaneRayIntersection(DragStartPivotPosition, DragPlaneNormal, CurrentRay, CurrentHit))
        {
            return Out;
        }
        const Mathematics::Axis3D LocalVec = CurrentHit - DragStartPivotPosition;
        if (Mathematics::EvaluateLengthSquared(LocalVec) < 1.0e-8f)
        {
            return Out;
        }
        const float CurrentAngleRad = std::atan2(
            Mathematics::EvaluateDot(LocalVec, DragAxisSecondary),
            Mathematics::EvaluateDot(LocalVec, DragAxisPrimary));
        float StepRad = CurrentAngleRad - DragPrevRawAngleRad;
        while (StepRad > Constants::PiFloat)  { StepRad -= Constants::TauFloat; }
        while (StepRad < -Constants::PiFloat) { StepRad += Constants::TauFloat; }
        DragPrevRawAngleRad    = CurrentAngleRad;
        DragUnwrappedDeltaRad += StepRad;
        DeltaDeg               = DragUnwrappedDeltaRad * Constants::RadToDegFloat;
    }

    if (SnapModifierActive)
    {
        DeltaDeg = SnapIncrement(DeltaDeg, SnapSettings.RotationStepDegrees);
    }

    const char* RotTag = "Z";
    if (ActiveDragHandle == GizmoHandleOrdinal::RotateX)
    {
        Out.RotationDegrees.X = DeltaDeg;
        RotTag = "X";
    }
    else if (ActiveDragHandle == GizmoHandleOrdinal::RotateY)
    {
        Out.RotationDegrees.Y = DeltaDeg;
        RotTag = "Y";
    }
    else
    {
        Out.RotationDegrees.Z = DeltaDeg;
        RotTag = DimensionMode == GizmoDimensionMode::Planar2D ? "UV" : "Z";
    }

    if (DimensionMode == GizmoDimensionMode::Planar2D)
    {
        const float SignZ         = (DragPlaneNormal.Z >= 0.0f) ? 1.0f : -1.0f;
        InOutTransform.Rotation   = DragStartTransform.Rotation;
        InOutTransform.Rotation.Z = DragStartTransform.Rotation.Z + SignZ * DeltaDeg;
    }
    else
    {
        // Exact 3x3 SO(3) rotation composition on DragStartTransform basis around DragPlaneNormal:
        // works identically and gimbal-lock-free across X, Y, and Z in both Local and World spaces!
        Mathematics::Axis3D StartX {}, StartY {}, StartZ {};
        Mathematics::EvaluateEulerZyxBasisDegrees(DragStartTransform.Rotation, StartX, StartY, StartZ);
        const Mathematics::Axis3D NextX = Mathematics::RotateVectorAroundAxisDegrees(StartX, DragPlaneNormal, DeltaDeg);
        const Mathematics::Axis3D NextY = Mathematics::RotateVectorAroundAxisDegrees(StartY, DragPlaneNormal, DeltaDeg);
        const Mathematics::Axis3D NextZ = Mathematics::RotateVectorAroundAxisDegrees(StartZ, DragPlaneNormal, DeltaDeg);
        InOutTransform.Rotation = Mathematics::ExtractEulerZyxDegreesFromBasis(NextX, NextY, NextZ);
    }

    if (DimensionMode == GizmoDimensionMode::Spatial3D)
    {
        AnchorRotationDegrees = InOutTransform.Rotation;
    }

    Out.TransformChanged     = true;
    DragCurrentAngleDeltaDeg = DeltaDeg;
    std::snprintf(Buffer, sizeof(Buffer), "%s  %+.1f deg", RotTag, DeltaDeg);
    Out.HudReadout       = Buffer;
    DragActiveHudReadout = Out.HudReadout;
    return Out;
}

void TransformGizmo::EndDragInteraction() noexcept
{
    ActiveDragHandle         = GizmoHandleOrdinal::None;
    DragCurrentAngleDeltaDeg = 0.0f;
    DragCurrentLinearDelta   = 0.0f;
    DragUnwrappedDeltaRad    = 0.0f;
    DragGrazingLinearMode    = false;
    DragActiveHudReadout.clear();
}

} // namespace Frontier::Editor
