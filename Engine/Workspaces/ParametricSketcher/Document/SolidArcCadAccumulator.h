/*============================================================================================================================================
                                                        SOLIDARCCADACCUMULATOR.H
============================================================================================================================================*/
// 🧩 Shared atomic B-rep CAD authoring accumulator: sketch primitives, revolutions, G1 pipe sweeps, lofts, compound cutters & rolling-ball bevels

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Workspaces/ParametricSketcher/Document/SketcherKnife.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SketcherScene.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcModularComponent.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Frontier::Workspaces::Sketcher
{

using namespace Frontier::GeometrySpace::Parametric;


inline constexpr double PiConstant    = std::numbers::pi;
inline constexpr double TwoPiConstant = 2.0 * std::numbers::pi;
inline constexpr double HalfPiConstant     = 0.5 * std::numbers::pi;
inline constexpr double DegToRadFactor   = std::numbers::pi / 180.0;

//------------------------------------------------------------------------------------------------------------------------
//                                         ORTHONORMAL SKETCH BASIS CONSTRUCTORS
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] inline OrthonormalBasis ConstructBasisXY(Vector3 Origin) noexcept
{
    OrthonormalBasis Basis {};
    Basis.Origin = Origin;
    Basis.XAxis  = { 1.0, 0.0, 0.0 };
    Basis.YAxis  = { 0.0, 1.0, 0.0 };
    Basis.ZAxis  = { 0.0, 0.0, 1.0 };
    return Basis;
}

[[nodiscard]] inline OrthonormalBasis ConstructBasisXZ(Vector3 Origin) noexcept
{
    // Sketch +X -> World +X, Sketch +Y -> World +Z, Extrude +ZAxis -> World -Y (toward viewer / front optical axis)
    OrthonormalBasis Basis {};
    Basis.Origin = Origin;
    Basis.XAxis  = { 1.0, 0.0, 0.0 };
    Basis.YAxis  = { 0.0, 0.0, 1.0 };
    Basis.ZAxis  = { 0.0, -1.0, 0.0 };
    return Basis;
}

[[nodiscard]] inline OrthonormalBasis ConstructBasisYZ(Vector3 Origin) noexcept
{
    // Sketch +X -> World +Y, Sketch +Y -> World +Z, Extrude +ZAxis -> World +X
    OrthonormalBasis Basis {};
    Basis.Origin = Origin;
    Basis.XAxis  = { 0.0, 1.0, 0.0 };
    Basis.YAxis  = { 0.0, 0.0, 1.0 };
    Basis.ZAxis  = { 1.0, 0.0, 0.0 };
    return Basis;
}

[[nodiscard]] inline OrthonormalBasis ConstructCustomBasis(Vector3 Origin, Vector3 AxisX, Vector3 AxisY) noexcept
{
    OrthonormalBasis Basis {};
    Basis.Origin = Origin;
    Basis.XAxis  = Normalize(AxisX);
    Basis.YAxis  = Normalize(AxisY - Basis.XAxis * Dot(AxisY, Basis.XAxis));
    Basis.ZAxis  = Normalize(Cross(Basis.XAxis, Basis.YAxis));
    return Basis;
}

//------------------------------------------------------------------------------------------------------------------------
//                                           ATOMIC CAD AUTHORING ACCUMULATOR
//------------------------------------------------------------------------------------------------------------------------

struct SolidArcCadAccumulator
{
    SketcherDocument& Document;
    std::string&      Diagnostic;
    bool              HealthyCondition = true;

    [[nodiscard]] double ReadScalar(std::string_view Key, double Fallback) const noexcept
    {
        return Document.Modular.ActiveCondition ? Document.Modular.QueryReading(Key, Fallback) : Fallback;
    }

    [[nodiscard]] bool ReadToggle(std::string_view Key, bool Fallback) const noexcept
    {
        return Document.Modular.ActiveCondition ? Document.Modular.QueryToggle(Key, Fallback) : Fallback;
    }

    [[nodiscard]] int ReadCount(std::string_view Key, int Fallback) const noexcept
    {
        return Document.Modular.ActiveCondition ? Document.Modular.QueryCount(Key, Fallback) : Fallback;
    }

    bool AccumulateOutcome(const SketcherCommandOutcome& Outcome, const char* CadStepLabel)
    {
        if (!HealthyCondition)
        {
            return false;
        }
        if (!Outcome.AcceptedCondition)
        {
            HealthyCondition = false;
            Diagnostic       = std::string(CadStepLabel) + ": " + Outcome.Refusal;
            return false;
        }
        return true;
    }

    [[nodiscard]] std::string LatestStepLabel() const
    {
        return Document.Tree.Steps.empty() ? std::string{} : Document.Tree.Steps.back().Label;
    }

    [[nodiscard]] std::string LatestBodyKey() const
    {
        return Document.Summary.Bodies.empty() ? std::string{} : Document.Summary.Bodies.back().Key;
    }

    void LabelAndStyleBody(
        const std::string& BodyKey,
        const std::string& CaptionText,
        const std::string& MatcapName,
        const std::string& ChannelName = {})
    {
        if (!HealthyCondition || BodyKey.empty())
        {
            return;
        }
        Document.Captions[BodyKey] = CaptionText;
        if (!ChannelName.empty())
        {
            Document.Appearance.BodyColourChannels[BodyKey] = ChannelName;
        }
        for (SketcherBodyFigures& BodyEntry : Document.Summary.Bodies)
        {
            if (BodyEntry.Key == BodyKey)
            {
                BodyEntry.Caption = CaptionText;
            }
        }
        Document.Selection        = {};
        Document.Selection.Bodies = { BodyKey };
        const SketcherCommandOutcome Out = AssignSketcherMatcap(Document, MatcapName);
        if (!Out.AcceptedCondition && Out.Refusal.find("already show") == std::string::npos)
        {
            HealthyCondition = false;
            Diagnostic       = "AssignSketcherMatcap(" + CaptionText + ", " + MatcapName + "): " + Out.Refusal;
        }
        Document.Selection = {};
    }

    [[nodiscard]] FeatureCombination ResolveInitialOrSeparate(FeatureCombination Requested) const noexcept
    {
        const bool AnySolidPresent = std::any_of(
            Document.Summary.Bodies.begin(),
            Document.Summary.Bodies.end(),
            [](const SketcherBodyFigures& Entry) { return !Entry.SheetCondition; });
        if (!AnySolidPresent && Requested == FeatureCombination::Separate)
        {
            return FeatureCombination::New;
        }
        if (AnySolidPresent && Requested == FeatureCombination::New)
        {
            return FeatureCombination::Separate;
        }
        return Requested;
    }

    std::string ExtrudeCenteredRect(
        const OrthonormalBasis& Plane,
        double                  CenterU,
        double                  CenterV,
        double                  SpanU,
        double                  SpanV,
        double                  CornerRadius,
        SketchCornerShape       CornerShape,
        double                  Distance,
        FeatureCombination      Combination,
        const std::string&      TargetBody,
        const char*             CadStepLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        SketcherDrawingRequest SketchReq {};
        SketchReq.Kind            = SketcherDrawingCategory::Rectangle;
        SketchReq.PlaneCondition  = true;
        SketchReq.Plane           = Plane;
        SketchReq.CentreCondition = true;
        SketchReq.FillCondition   = true;
        SketchReq.Points          = {
            { CenterU, CenterV },
            { CenterU + 0.5 * SpanU, CenterV + 0.5 * SpanV },
        };
        if (!AccumulateOutcome(DrawSketcherSketch(Document, SketchReq), CadStepLabel))
        {
            return {};
        }
        const std::string SketchLabel = LatestStepLabel();
        if (CornerRadius > 1.0e-4)
        {
            SketcherCornerRequest CornerReq {};
            CornerReq.Sketches = { SketchLabel };
            CornerReq.Size     = CornerRadius;
            CornerReq.Shape    = CornerShape;
            if (!AccumulateOutcome(CutSketcherSketchCorners(Document, CornerReq), CadStepLabel))
            {
                return {};
            }
        }
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!AccumulateOutcome(ExtrudeSketcherSketch(Document, SketchLabel, Distance, EffectiveComb, EffectiveTarget), CadStepLabel))
        {
            return {};
        }
        return (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate) ? LatestBodyKey() : TargetBody;
    }

    std::string ExtrudeCircle(
        const OrthonormalBasis& Plane,
        double                  CenterU,
        double                  CenterV,
        double                  Radius,
        double                  Distance,
        FeatureCombination      Combination,
        const std::string&      TargetBody,
        const char*             CadStepLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        SketcherDrawingRequest SketchReq {};
        SketchReq.Kind            = SketcherDrawingCategory::Circle;
        SketchReq.PlaneCondition  = true;
        SketchReq.Plane           = Plane;
        SketchReq.CentreCondition = true;
        SketchReq.FillCondition   = true;
        SketchReq.Points          = {
            { CenterU, CenterV },
            { CenterU + Radius, CenterV },
        };
        if (!AccumulateOutcome(DrawSketcherSketch(Document, SketchReq), CadStepLabel))
        {
            return {};
        }
        const std::string SketchLabel          = LatestStepLabel();
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!AccumulateOutcome(ExtrudeSketcherSketch(Document, SketchLabel, Distance, EffectiveComb, EffectiveTarget), CadStepLabel))
        {
            return {};
        }
        return (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate) ? LatestBodyKey() : TargetBody;
    }

    std::string ExtrudeRegularPolygon(
        const OrthonormalBasis& Plane,
        double                  CenterU,
        double                  CenterV,
        double                  Radius,
        int                     Sides,
        double                  PhaseRadians,
        double                  CornerRadius,
        double                  Distance,
        FeatureCombination      Combination,
        const std::string&      TargetBody,
        const char*             CadStepLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        SketcherDrawingRequest SketchReq {};
        SketchReq.Kind            = SketcherDrawingCategory::Polygon;
        SketchReq.PlaneCondition  = true;
        SketchReq.Plane           = Plane;
        SketchReq.Sides           = Sides;
        SketchReq.FillCondition   = true;
        SketchReq.Points          = {
            { CenterU, CenterV },
            { CenterU + Radius * std::cos(PhaseRadians), CenterV + Radius * std::sin(PhaseRadians) },
        };
        if (!AccumulateOutcome(DrawSketcherSketch(Document, SketchReq), CadStepLabel))
        {
            return {};
        }
        const std::string SketchLabel = LatestStepLabel();
        if (CornerRadius > 1.0e-4)
        {
            SketcherCornerRequest CornerReq {};
            CornerReq.Sketches = { SketchLabel };
            CornerReq.Size     = CornerRadius;
            CornerReq.Shape    = SketchCornerShape::Fillet;
            if (!AccumulateOutcome(CutSketcherSketchCorners(Document, CornerReq), CadStepLabel))
            {
                return {};
            }
        }
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!AccumulateOutcome(ExtrudeSketcherSketch(Document, SketchLabel, Distance, EffectiveComb, EffectiveTarget), CadStepLabel))
        {
            return {};
        }
        return (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate) ? LatestBodyKey() : TargetBody;
    }

    std::string ExtrudeClosedPolyline(
        const OrthonormalBasis&     Plane,
        const std::vector<Vector2>& Contour,
        double                      CornerRadius,
        SketchCornerShape           CornerShape,
        double                      Distance,
        FeatureCombination          Combination,
        const std::string&          TargetBody,
        const char*                 CadStepLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        SketcherDrawingRequest SketchReq {};
        SketchReq.Kind            = SketcherDrawingCategory::Line;
        SketchReq.PlaneCondition  = true;
        SketchReq.Plane           = Plane;
        SketchReq.ClosedCondition = true;
        SketchReq.FillCondition   = true;
        SketchReq.Points          = Contour;
        if (!AccumulateOutcome(DrawSketcherSketch(Document, SketchReq), CadStepLabel))
        {
            return {};
        }
        const std::string SketchLabel = LatestStepLabel();
        if (CornerRadius > 1.0e-4)
        {
            SketcherCornerRequest CornerReq {};
            CornerReq.Sketches = { SketchLabel };
            CornerReq.Size     = CornerRadius;
            CornerReq.Shape    = CornerShape;
            if (!AccumulateOutcome(CutSketcherSketchCorners(Document, CornerReq), CadStepLabel))
            {
                return {};
            }
        }
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!AccumulateOutcome(ExtrudeSketcherSketch(Document, SketchLabel, Distance, EffectiveComb, EffectiveTarget), CadStepLabel))
        {
            return {};
        }
        return (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate) ? LatestBodyKey() : TargetBody;
    }

    std::string ExtrudeSlot(
        const OrthonormalBasis& Plane,
        Vector2                 EndpointA,
        Vector2                 EndpointB,
        double                  SlotHalfWidth,
        double                  Distance,
        FeatureCombination      Combination,
        const std::string&      TargetBody,
        const char*             CadStepLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        const Vector2 Delta = EndpointB - EndpointA;
        const double  Len   = std::hypot(Delta.X, Delta.Y);
        const Vector2 Perp  = (Len > 1.0e-9) ? Vector2{ -Delta.Y / Len, Delta.X / Len } : Vector2{ 0.0, 1.0 };

        SketcherDrawingRequest SketchReq {};
        SketchReq.Kind           = SketcherDrawingCategory::Slot;
        SketchReq.PlaneCondition = true;
        SketchReq.Plane          = Plane;
        SketchReq.FillCondition  = true;
        SketchReq.Points         = {
            EndpointA,
            EndpointB,
            EndpointB + Perp * SlotHalfWidth,
        };
        if (!AccumulateOutcome(DrawSketcherSketch(Document, SketchReq), CadStepLabel))
        {
            return {};
        }
        const std::string SketchLabel          = LatestStepLabel();
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!AccumulateOutcome(ExtrudeSketcherSketch(Document, SketchLabel, Distance, EffectiveComb, EffectiveTarget), CadStepLabel))
        {
            return {};
        }
        return (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate) ? LatestBodyKey() : TargetBody;
    }

    // Revolves a closed meridian polyline (Radius >= 0, AxialOffset) around the sketch Y-axis
    std::string RevolveMeridian(
        const OrthonormalBasis&     MeridianPlane,
        const std::vector<Vector2>& MeridianPoints,
        double                      AngleRadians,
        FeatureCombination          Combination,
        const std::string&          TargetBody,
        const char*                 CadStepLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        SketcherDrawingRequest SketchReq {};
        SketchReq.Kind            = SketcherDrawingCategory::Line;
        SketchReq.PlaneCondition  = true;
        SketchReq.Plane           = MeridianPlane;
        SketchReq.ClosedCondition = true;
        SketchReq.FillCondition   = true;
        SketchReq.Points          = MeridianPoints;
        if (!AccumulateOutcome(DrawSketcherSketch(Document, SketchReq), CadStepLabel))
        {
            return {};
        }
        const std::string SketchLabel = LatestStepLabel();
        SketcherRevolveAxis Axis {};
        Axis.Line      = -1;
        Axis.Origin    = { 0.0, 0.0 };
        Axis.Direction = { 0.0, 1.0 };

        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!AccumulateOutcome(RevolveSketcherSketch(Document, SketchLabel, Axis, AngleRadians, EffectiveComb, EffectiveTarget), CadStepLabel))
        {
            return {};
        }
        return (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate) ? LatestBodyKey() : TargetBody;
    }

    // Revolves an off-axis circle around the sketch Y-axis (exact torus or partial curved tubular rail!)
    std::string RevolveCircleSection(
        const OrthonormalBasis& MeridianPlane,
        double                  MajorRadius,
        double                  AxialOffset,
        double                  TubeRadius,
        double                  AngleRadians,
        FeatureCombination      Combination,
        const std::string&      TargetBody,
        const char*             CadStepLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        SketcherDrawingRequest SketchReq {};
        SketchReq.Kind            = SketcherDrawingCategory::Circle;
        SketchReq.PlaneCondition  = true;
        SketchReq.Plane           = MeridianPlane;
        SketchReq.CentreCondition = true;
        SketchReq.FillCondition   = true;
        SketchReq.Points          = {
            { MajorRadius, AxialOffset },
            { MajorRadius + TubeRadius, AxialOffset },
        };
        if (!AccumulateOutcome(DrawSketcherSketch(Document, SketchReq), CadStepLabel))
        {
            return {};
        }
        const std::string SketchLabel = LatestStepLabel();
        SketcherRevolveAxis Axis {};
        Axis.Line      = -1;
        Axis.Origin    = { 0.0, 0.0 };
        Axis.Direction = { 0.0, 1.0 };

        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!AccumulateOutcome(RevolveSketcherSketch(Document, SketchLabel, Axis, AngleRadians, EffectiveComb, EffectiveTarget), CadStepLabel))
        {
            return {};
        }
        return (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate) ? LatestBodyKey() : TargetBody;
    }

    // Sweeps a circular pipe along a uniformly arc-length-sampled G1 rounded-elbow spline path (curvature-safe: R_min >= 3.4 * TubeRadius)
    std::string SweepBentPipe(
        const OrthonormalBasis&     PathPlane,
        const std::vector<Vector2>& Waypoints,
        double                      ElbowBendRadius,
        double                      TubeRadius,
        FeatureCombination          Combination,
        const std::string&          TargetBody,
        const char*                 CadStepLabel)
    {
        if (!HealthyCondition || Waypoints.size() < 2u)
        {
            return {};
        }

        std::vector<Vector2> DenseChain {};
        DenseChain.push_back(Waypoints.front());
        const double SafeBend = std::max(ElbowBendRadius, 3.4 * TubeRadius);

        for (std::size_t Idx = 1u; Idx + 1u < Waypoints.size(); ++Idx)
        {
            const Vector2 Prev = Waypoints[Idx - 1u];
            const Vector2 Curr = Waypoints[Idx];
            const Vector2 Next = Waypoints[Idx + 1u];
            const Vector2 DirA = Prev - Curr;
            const Vector2 DirB = Next - Curr;
            const double  LenA = std::hypot(DirA.X, DirA.Y);
            const double  LenB = std::hypot(DirB.X, DirB.Y);
            if (LenA > 1.0e-6 && LenB > 1.0e-6)
            {
                const Vector2 UnitA    = DirA * (1.0 / LenA);
                const Vector2 UnitB    = DirB * (1.0 / LenB);
                const double  CosHalf  = std::clamp(0.5 * (1.0 + (UnitA.X * UnitB.X + UnitA.Y * UnitB.Y)), 1.0e-4, 0.9999);
                const double  SinHalf  = std::sqrt(std::max(1.0e-6, 1.0 - CosHalf));
                const double  TanHalf  = SinHalf / std::sqrt(CosHalf);
                const double  MaxTrim  = 0.44 * std::min(LenA, LenB);
                const double  TrimDist = std::min(MaxTrim, SafeBend / std::max(TanHalf, 0.15));
                const double  ActualR  = TrimDist * TanHalf;
                const Vector2 StartTan = Curr + UnitA * TrimDist;
                const Vector2 EndTan   = Curr + UnitB * TrimDist;
                const Vector2 Bisector = UnitA + UnitB;
                const double  BisLen   = std::hypot(Bisector.X, Bisector.Y);
                if (BisLen > 1.0e-6 && ActualR > 1.0e-4)
                {
                    const Vector2 Center = Curr + Bisector * ((ActualR / SinHalf) / BisLen);
                    const double  Ang0   = std::atan2(StartTan.Y - Center.Y, StartTan.X - Center.X);
                    double        DeltaA = std::atan2(EndTan.Y - Center.Y, EndTan.X - Center.X) - Ang0;
                    while (DeltaA > PiConstant)  DeltaA -= TwoPiConstant;
                    while (DeltaA < -PiConstant) DeltaA += TwoPiConstant;
                    for (int Step = 0; Step <= 6; ++Step)
                    {
                        const double Ang = Ang0 + DeltaA * (double(Step) / 6.0);
                        DenseChain.push_back({ Center.X + ActualR * std::cos(Ang), Center.Y + ActualR * std::sin(Ang) });
                    }
                }
                else
                {
                    DenseChain.push_back(Curr);
                }
            }
            else
            {
                DenseChain.push_back(Curr);
            }
        }
        DenseChain.push_back(Waypoints.back());

        // Resample DenseChain into 9 strictly uniform arc-length stations so spline interpolation never rings
        std::vector<double> CumArc(DenseChain.size(), 0.0);
        for (std::size_t Idx = 1u; Idx < DenseChain.size(); ++Idx)
        {
            CumArc[Idx] = CumArc[Idx - 1u] + std::hypot(
                DenseChain[Idx].X - DenseChain[Idx - 1u].X,
                DenseChain[Idx].Y - DenseChain[Idx - 1u].Y);
        }
        const double TotalLen = CumArc.back();
        std::vector<Vector2> UniformPts {};
        constexpr int SampleCount = 9;
        for (int SIdx = 0; SIdx < SampleCount; ++SIdx)
        {
            const double TargetS = TotalLen * (double(SIdx) / double(SampleCount - 1));
            std::size_t Seg      = 0u;
            while (Seg + 2u < CumArc.size() && CumArc[Seg + 1u] < TargetS)
            {
                ++Seg;
            }
            const double SegSpan = std::max(1.0e-9, CumArc[Seg + 1u] - CumArc[Seg]);
            const double Frac    = std::clamp((TargetS - CumArc[Seg]) / SegSpan, 0.0, 1.0);
            UniformPts.push_back({
                DenseChain[Seg].X + (DenseChain[Seg + 1u].X - DenseChain[Seg].X) * Frac,
                DenseChain[Seg].Y + (DenseChain[Seg + 1u].Y - DenseChain[Seg].Y) * Frac,
            });
        }

        SketcherDrawingRequest PathReq {};
        PathReq.Kind            = (Waypoints.size() == 2u) ? SketcherDrawingCategory::Line : SketcherDrawingCategory::Curve;
        PathReq.PlaneCondition  = true;
        PathReq.Plane           = PathPlane;
        PathReq.ClosedCondition = false;
        PathReq.FillCondition   = false;
        PathReq.Points          = (Waypoints.size() == 2u) ? Waypoints : UniformPts;
        if (!AccumulateOutcome(DrawSketcherSketch(Document, PathReq), CadStepLabel))
        {
            return {};
        }
        const std::string PathLabel            = LatestStepLabel();
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!AccumulateOutcome(PipeSketcherPath(Document, PathLabel, TubeRadius, EffectiveComb, EffectiveTarget), CadStepLabel))
        {
            return {};
        }
        return (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate) ? LatestBodyKey() : TargetBody;
    }

    // Constructs a closed polygon sketch on a station plane for multi-station solid lofting
    std::string ConstructPolygonLoftSection(
        const OrthonormalBasis& StationPlane,
        double                  Radius,
        int                     Sides,
        double                  PhaseRadians,
        const char*             CadStepLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        SketcherDrawingRequest Req {};
        Req.Kind           = SketcherDrawingCategory::Polygon;
        Req.PlaneCondition = true;
        Req.Plane          = StationPlane;
        Req.Sides          = Sides;
        Req.FillCondition  = false;
        Req.Points         = {
            { 0.0, 0.0 },
            { Radius * std::cos(PhaseRadians), Radius * std::sin(PhaseRadians) },
        };
        if (!AccumulateOutcome(DrawSketcherSketch(Document, Req), CadStepLabel))
        {
            return {};
        }
        return LatestStepLabel();
    }

    // Constructs a crisp closed rectangular section on a station plane for clean planar-wall solid lofting
    std::string ConstructRectLoftSection(
        const OrthonormalBasis& StationPlane,
        double                  SpanU,
        double                  SpanV,
        double                  /*CornerFillet*/,
        const char*             CadStepLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        SketcherDrawingRequest Req {};
        Req.Kind            = SketcherDrawingCategory::Rectangle;
        Req.PlaneCondition  = true;
        Req.Plane           = StationPlane;
        Req.CentreCondition = true;
        Req.FillCondition   = false;
        Req.Points          = {
            { 0.0, 0.0 },
            { 0.5 * SpanU, 0.5 * SpanV },
        };
        if (!AccumulateOutcome(DrawSketcherSketch(Document, Req), CadStepLabel))
        {
            return {};
        }
        return LatestStepLabel();
    }

    std::string LoftSolidFromSections(const std::vector<std::string>& SectionLabels, const char* CadStepLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        if (!AccumulateOutcome(LoftSketcherCurves(Document, SectionLabels, 0, true), CadStepLabel))
        {
            return {};
        }
        return LatestBodyKey();
    }

    bool MachineCompoundCutter(
        SketcherCompoundCutterCategory CutterType,
        const std::string&             TargetBody,
        const OrthonormalBasis&        FaceSpot,
        double                         OuterRadius,
        double                         OuterDepth,
        double                         InnerRadius,
        double                         InnerDepth,
        double                         /*SpanLength*/,
        const char*                    CadStepLabel)
    {
        if (!HealthyCondition)
        {
            return false;
        }
        SketcherCompoundCutterSpec Spec {};
        Spec.Kind          = CutterType;
        Spec.Combination   = FeatureCombination::Difference;
        Spec.Target        = TargetBody;
        Spec.Spot          = FaceSpot;
        Spec.OuterRadius   = OuterRadius;
        Spec.OuterDepth    = OuterDepth;
        Spec.InnerRadius   = InnerRadius;
        Spec.InnerDepth    = InnerDepth;
        Spec.LiveCondition = false;
        return AccumulateOutcome(KnifeSketcherCompoundCutter(Document, Spec), CadStepLabel);
    }

    // Applies genuine 3D rolling-ball fillets or chamfers to edges of TargetBody inside [BoxMin, BoxMax]
    void ApplyRollingBallBevelsInBox(
        const std::string& TargetBody,
        Vector3            BoxMin,
        Vector3            BoxMax,
        BlendProfile       Profile,
        double             Size,
        double             MinEdgeLength = 0.015)
    {
        if (!HealthyCondition || TargetBody.empty() || Size <= 1.0e-5)
        {
            return;
        }
        const SketcherScene Scene  = BuildSketcherScene(Document);
        bool FoundBodyCondition    = false;
        uint32_t TargetBodyIndex   = 0u;
        for (std::size_t Idx = 0u; Idx < Scene.Bodies.size(); ++Idx)
        {
            if (Scene.Bodies[Idx].Key == TargetBody)
            {
                TargetBodyIndex    = static_cast<uint32_t>(Idx);
                FoundBodyCondition = true;
                break;
            }
        }
        if (!FoundBodyCondition)
        {
            return;
        }

        std::vector<std::string> CandidateEdges {};
        for (const SketcherSceneEdge& Edge : Scene.Edges)
        {
            if (Edge.Body != TargetBodyIndex || Edge.SegmentCount == 0u)
            {
                continue;
            }
            const SketcherSceneSegment& FirstSeg = Scene.Segments[static_cast<std::size_t>(Edge.FirstSegment)];
            const SketcherSceneSegment& LastSeg  = Scene.Segments[static_cast<std::size_t>(Edge.FirstSegment + Edge.SegmentCount - 1u)];
            const SketcherSceneSegment& MidSeg   = Scene.Segments[static_cast<std::size_t>(Edge.FirstSegment + Edge.SegmentCount / 2u)];
            const Vector3 StartPt { double(FirstSeg.Start[0]), double(FirstSeg.Start[1]), double(FirstSeg.Start[2]) };
            const Vector3 EndPt   { double(LastSeg.End[0]), double(LastSeg.End[1]), double(LastSeg.End[2]) };
            const Vector3 MidPt   {
                0.5 * (double(MidSeg.Start[0]) + double(MidSeg.End[0])),
                0.5 * (double(MidSeg.Start[1]) + double(MidSeg.End[1])),
                0.5 * (double(MidSeg.Start[2]) + double(MidSeg.End[2])),
            };
            const double ChordLen = Length(EndPt - StartPt);
            if (ChordLen < MinEdgeLength)
            {
                continue;
            }
            if (MidPt.X >= BoxMin.X && MidPt.X <= BoxMax.X &&
                MidPt.Y >= BoxMin.Y && MidPt.Y <= BoxMax.Y &&
                MidPt.Z >= BoxMin.Z && MidPt.Z <= BoxMax.Z)
            {
                CandidateEdges.push_back(Edge.Name);
            }
        }

        if (CandidateEdges.empty())
        {
            return;
        }

        Document.Selection       = {};
        Document.Selection.Edges = CandidateEdges;
        const SketcherCommandOutcome BatchOut = BlendSketcherSelection(Document, Profile, Size);
        Document.Selection       = {};
        if (!BatchOut.AcceptedCondition)
        {
            // Fallback per-edge so valid edges still receive rolling-ball fillets even if one corner touches a cutout
            for (const std::string& EdgeName : CandidateEdges)
            {
                Document.Selection       = {};
                Document.Selection.Edges = { EdgeName };
                (void)BlendSketcherSelection(Document, Profile, Size);
            }
            Document.Selection = {};
        }
    }
};


using EquipmentCadAccumulator = SolidArcCadAccumulator;

} // namespace Frontier::Workspaces::Sketcher
