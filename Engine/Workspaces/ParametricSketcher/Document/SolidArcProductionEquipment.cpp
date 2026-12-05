/*============================================================================================================================================
                                                   SOLIDARCPRODUCTIONEQUIPMENT.CPP
============================================================================================================================================*/
// 🧩 Parametric SolidArc B-rep CAD authoring suite for commercial production cameras, tripods, dolly tracks, and luminaires

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcProductionEquipment.h"

#include "Engine/Workspaces/ParametricSketcher/Document/SketcherScene.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace Frontier::Workspaces::Sketcher
{

namespace
{

using namespace Frontier::GeometrySpace::Parametric;

constexpr double PiValue    = std::numbers::pi;
constexpr double TwoPiValue = 2.0 * std::numbers::pi;
constexpr double HalfPi     = 0.5 * std::numbers::pi;
constexpr double DegToRad   = std::numbers::pi / 180.0;

//------------------------------------------------------------------------------------------------------------------------
//                                         ORTHONORMAL SKETCH BASIS CONSTRUCTORS
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] OrthonormalBasis ConstructBasisXY(Vector3 Origin) noexcept
{
    OrthonormalBasis Basis {};
    Basis.Origin = Origin;
    Basis.XAxis  = { 1.0, 0.0, 0.0 };
    Basis.YAxis  = { 0.0, 1.0, 0.0 };
    Basis.ZAxis  = { 0.0, 0.0, 1.0 };
    return Basis;
}

[[nodiscard]] OrthonormalBasis ConstructBasisXZ(Vector3 Origin) noexcept
{
    // Sketch +X -> World +X, Sketch +Y -> World +Z, Extrude +ZAxis -> World -Y (toward viewer / front optical axis)
    OrthonormalBasis Basis {};
    Basis.Origin = Origin;
    Basis.XAxis  = { 1.0, 0.0, 0.0 };
    Basis.YAxis  = { 0.0, 0.0, 1.0 };
    Basis.ZAxis  = { 0.0, -1.0, 0.0 };
    return Basis;
}

[[nodiscard]] OrthonormalBasis ConstructBasisYZ(Vector3 Origin) noexcept
{
    // Sketch +X -> World +Y, Sketch +Y -> World +Z, Extrude +ZAxis -> World +X
    OrthonormalBasis Basis {};
    Basis.Origin = Origin;
    Basis.XAxis  = { 0.0, 1.0, 0.0 };
    Basis.YAxis  = { 0.0, 0.0, 1.0 };
    Basis.ZAxis  = { 1.0, 0.0, 0.0 };
    return Basis;
}

[[nodiscard]] OrthonormalBasis ConstructCustomBasis(Vector3 Origin, Vector3 AxisX, Vector3 AxisY) noexcept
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

struct EquipmentBuildRecorder
{
    SketcherDocument& Document;
    std::string&      Diagnostic;
    bool              HealthyCondition = true;

    bool RecordOutcome(const SketcherCommandOutcome& Outcome, const char* ContextLabel)
    {
        if (!HealthyCondition)
        {
            return false;
        }
        if (!Outcome.AcceptedCondition)
        {
            HealthyCondition = false;
            Diagnostic       = std::string(ContextLabel) + ": " + Outcome.Refusal;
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

    void LabelAndStyleBody(const std::string& BodyKey, const std::string& CaptionText, const std::string& MatcapName)
    {
        if (!HealthyCondition || BodyKey.empty())
        {
            return;
        }
        Document.Captions[BodyKey] = CaptionText;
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
        if (!Out.AcceptedCondition && Out.Refusal.find("already shows") == std::string::npos)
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
        const char*             ContextLabel)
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
        if (!RecordOutcome(DrawSketcherSketch(Document, SketchReq), ContextLabel))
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
            if (!RecordOutcome(CutSketcherSketchCorners(Document, CornerReq), ContextLabel))
            {
                return {};
            }
        }
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!RecordOutcome(ExtrudeSketcherSketch(Document, SketchLabel, Distance, EffectiveComb, EffectiveTarget), ContextLabel))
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
        const char*             ContextLabel)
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
        if (!RecordOutcome(DrawSketcherSketch(Document, SketchReq), ContextLabel))
        {
            return {};
        }
        const std::string SketchLabel          = LatestStepLabel();
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!RecordOutcome(ExtrudeSketcherSketch(Document, SketchLabel, Distance, EffectiveComb, EffectiveTarget), ContextLabel))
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
        const char*             ContextLabel)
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
        if (!RecordOutcome(DrawSketcherSketch(Document, SketchReq), ContextLabel))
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
            if (!RecordOutcome(CutSketcherSketchCorners(Document, CornerReq), ContextLabel))
            {
                return {};
            }
        }
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!RecordOutcome(ExtrudeSketcherSketch(Document, SketchLabel, Distance, EffectiveComb, EffectiveTarget), ContextLabel))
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
        const char*                 ContextLabel)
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
        if (!RecordOutcome(DrawSketcherSketch(Document, SketchReq), ContextLabel))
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
            if (!RecordOutcome(CutSketcherSketchCorners(Document, CornerReq), ContextLabel))
            {
                return {};
            }
        }
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!RecordOutcome(ExtrudeSketcherSketch(Document, SketchLabel, Distance, EffectiveComb, EffectiveTarget), ContextLabel))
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
        const char*             ContextLabel)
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
        if (!RecordOutcome(DrawSketcherSketch(Document, SketchReq), ContextLabel))
        {
            return {};
        }
        const std::string SketchLabel          = LatestStepLabel();
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!RecordOutcome(ExtrudeSketcherSketch(Document, SketchLabel, Distance, EffectiveComb, EffectiveTarget), ContextLabel))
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
        const char*                 ContextLabel)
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
        if (!RecordOutcome(DrawSketcherSketch(Document, SketchReq), ContextLabel))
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
        if (!RecordOutcome(RevolveSketcherSketch(Document, SketchLabel, Axis, AngleRadians, EffectiveComb, EffectiveTarget), ContextLabel))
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
        const char*             ContextLabel)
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
        if (!RecordOutcome(DrawSketcherSketch(Document, SketchReq), ContextLabel))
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
        if (!RecordOutcome(RevolveSketcherSketch(Document, SketchLabel, Axis, AngleRadians, EffectiveComb, EffectiveTarget), ContextLabel))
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
        const char*                 ContextLabel)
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
                    while (DeltaA > PiValue)  DeltaA -= TwoPiValue;
                    while (DeltaA < -PiValue) DeltaA += TwoPiValue;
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
        if (!RecordOutcome(DrawSketcherSketch(Document, PathReq), ContextLabel))
        {
            return {};
        }
        const std::string PathLabel            = LatestStepLabel();
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(Combination);
        const std::string EffectiveTarget      = (EffectiveComb == FeatureCombination::New || EffectiveComb == FeatureCombination::Separate)
                                                   ? std::string{}
                                                   : TargetBody;
        if (!RecordOutcome(PipeSketcherPath(Document, PathLabel, TubeRadius, EffectiveComb, EffectiveTarget), ContextLabel))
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
        const char*             ContextLabel)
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
        if (!RecordOutcome(DrawSketcherSketch(Document, Req), ContextLabel))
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
        const char*             ContextLabel)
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
        if (!RecordOutcome(DrawSketcherSketch(Document, Req), ContextLabel))
        {
            return {};
        }
        return LatestStepLabel();
    }

    std::string LoftSolidFromSections(const std::vector<std::string>& SectionLabels, const char* ContextLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        if (!RecordOutcome(LoftSketcherCurves(Document, SectionLabels, 0, true), ContextLabel))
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
        const char*                    ContextLabel)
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
        return RecordOutcome(KnifeSketcherCompoundCutter(Document, Spec), ContextLabel);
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

//------------------------------------------------------------------------------------------------------------------------
//                              1. CINEMA CAMERA (BODY + PRIME LENS + MATTE BOX + HANDLE + MONITOR)
//------------------------------------------------------------------------------------------------------------------------

void PopulateCinemaCameraSubassembly(EquipmentBuildRecorder& Rec, Vector3 BaseOffset)
{
    // Optical axis runs along -Y at Z = BaseOffset.Z + 0.095 m; baseplate rests flush on Z = BaseOffset.Z
    const double Z0     = BaseOffset.Z;
    const double ZOptic = Z0 + 0.095;
    const double X0     = BaseOffset.X;
    const double Y0     = BaseOffset.Y;

    // 1. CNC Billet Camera Chassis: rounded-corner YZ side profile extruded across X, then Boolean-machined
    std::string ChassisKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ X0, Y0 + 0.015, Z0 + 0.014 }),
        0.0,
        0.0,
        0.156,
        0.236,
        0.016,
        SketchCornerShape::Fillet,
        0.162,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.ChassisBlock");

    // Union integrated bottom dovetail baseplate & rod clamp block (overlaps chassis by 4 mm for manifold Union)
    (void)Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ X0, Y0, Z0 }),
        0.0,
        0.0,
        0.128,
        0.250,
        0.008,
        SketchCornerShape::Chamfer,
        0.018,
        FeatureCombination::Union,
        ChassisKey,
        "CinemaCamera.DovetailBaseplate");

    // Union front PL turret boss onto front face (Y = Y0 - 0.103)
    (void)Rec.ExtrudeCircle(
        ConstructBasisXZ({ X0, Y0 - 0.098, ZOptic }),
        0.0,
        0.0,
        0.056,
        0.022,
        FeatureCombination::Union,
        ChassisKey,
        "CinemaCamera.FrontTurretBoss");

    // Union top NATO / cheeseplate rail onto top of chassis
    (void)Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ X0, Y0 + 0.010, Z0 + 0.172 }),
        0.0,
        0.0,
        0.096,
        0.196,
        0.006,
        SketchCornerShape::Chamfer,
        0.012,
        FeatureCombination::Union,
        ChassisKey,
        "CinemaCamera.TopCheeseplate");

    // Difference: deep sensor throat bore into front turret
    (void)Rec.ExtrudeCircle(
        ConstructBasisXZ({ X0, Y0 - 0.124, ZOptic }),
        0.0,
        0.0,
        0.036,
        0.042,
        FeatureCombination::Difference,
        ChassisKey,
        "CinemaCamera.SensorThroatBore");

    // Difference: 15mm LWS twin rod through-bores in baseplate
    for (const double RodX : { -0.030, +0.030 })
    {
        (void)Rec.ExtrudeCircle(
            ConstructBasisXZ({ X0 + RodX, Y0 + 0.130, Z0 + 0.009 }),
            0.0,
            0.0,
            0.0075,
            0.265,
            FeatureCombination::Difference,
            ChassisKey,
            "CinemaCamera.BaseplateRodBore");
    }

    // Difference: left & right CNC side cooling louver slots (4 slots per side)
    for (int SlotIdx = 0; SlotIdx < 4; ++SlotIdx)
    {
        const double SlotY = Y0 - 0.045 + double(SlotIdx) * 0.034;
        (void)Rec.ExtrudeSlot(
            ConstructBasisYZ({ X0 + 0.068, SlotY, ZOptic }),
            { 0.0, -0.034 },
            { 0.0, +0.034 },
            0.0055,
            0.016,
            FeatureCombination::Difference,
            ChassisKey,
            "CinemaCamera.RightCoolingSlot");
        (void)Rec.ExtrudeSlot(
            ConstructBasisYZ({ X0 - 0.084, SlotY, ZOptic }),
            { 0.0, -0.034 },
            { 0.0, +0.034 },
            0.0055,
            0.016,
            FeatureCombination::Difference,
            ChassisKey,
            "CinemaCamera.LeftCoolingSlot");
    }

    // Compound CNC cutters: 4 top cheeseplate counterbore mounting sockets + side operator recessed pocket
    for (const double BoltY : { -0.060, -0.020, +0.040, +0.080 })
    {
        OrthonormalBasis TopSpot = ConstructBasisXY({ X0 + 0.032, Y0 + BoltY, Z0 + 0.184 });
        (void)Rec.MachineCompoundCutter(
            SketcherCompoundCutterCategory::Counterbore,
            ChassisKey,
            TopSpot,
            0.0065,
            0.004,
            0.0035,
            0.008,
            0.0,
            "CinemaCamera.CheeseplateCounterboreR");
        TopSpot.Origin.X = X0 - 0.032;
        (void)Rec.MachineCompoundCutter(
            SketcherCompoundCutterCategory::Counterbore,
            ChassisKey,
            TopSpot,
            0.0065,
            0.004,
            0.0035,
            0.008,
            0.0,
            "CinemaCamera.CheeseplateCounterboreL");
    }

    // 3D rolling-ball chamfer on top cheeseplate perimeter
    Rec.ApplyRollingBallBevelsInBox(
        ChassisKey,
        { X0 - 0.060, Y0 - 0.105, Z0 + 0.180 },
        { X0 + 0.060, Y0 + 0.120, Z0 + 0.188 },
        BlendProfile::Chamfer,
        0.0025,
        0.040);
    Rec.LabelAndStyleBody(ChassisKey, "CameraChassis", "GunmetalAnodized");

    // 2. Swept Tubular Top Carry Handle (Pipe along bent U-arch + Union rear kick-up hook)
    const OrthonormalBasis HandlePlane = ConstructCustomBasis(
        { X0, Y0 + 0.005, Z0 + 0.180 },
        { 0.0, 1.0, 0.0 },
        { 0.0, 0.0, 1.0 });
    std::string HandleKey = Rec.SweepBentPipe(
        HandlePlane,
        {
            { -0.072, 0.0 },
            { -0.072, 0.062 },
            { +0.082, 0.062 },
            { +0.082, 0.0 },
        },
        0.022,
        0.0105,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.TopCarryHandlePipe");
    Rec.LabelAndStyleBody(HandleKey, "TopCarryHandle", "VulcanRubber");

    // 3. Stainless PL Bayonet Locking Mount Ring (Revolved stepped collar + radial locking tabs)
    const OrthonormalBasis LensMeridianPlane = ConstructCustomBasis(
        { X0, Y0 - 0.118, ZOptic },
        { 1.0, 0.0, 0.0 },
        { 0.0, -1.0, 0.0 });
    std::string PlMountKey = Rec.RevolveMeridian(
        LensMeridianPlane,
        {
            { 0.036, -0.003 },
            { 0.054, -0.003 },
            { 0.054, +0.010 },
            { 0.049, +0.010 },
            { 0.049, +0.018 },
            { 0.036, +0.018 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.PlBayonetCollar");
    // Union 2 opposing bayonet ear levers onto PL collar
    (void)Rec.ExtrudeCenteredRect(
        ConstructBasisXZ({ X0, Y0 - 0.121, ZOptic }),
        0.0,
        0.0,
        0.136,
        0.014,
        0.003,
        SketchCornerShape::Fillet,
        0.008,
        FeatureCombination::Union,
        PlMountKey,
        "CinemaCamera.PlLockingEars");
    Rec.LabelAndStyleBody(PlMountKey, "StainlessPlMount", "ClassAChrome");

    // 4. Master Cinema Prime Lens Barrel: single 12-point revolved stepped solid with deep recessed optical cavity
    std::string LensBarrelKey = Rec.RevolveMeridian(
        LensMeridianPlane,
        {
            { 0.035, +0.016 },
            { 0.047, +0.016 },
            { 0.052, +0.034 },
            { 0.052, +0.132 },
            { 0.057, +0.144 },
            { 0.057, +0.178 },
            { 0.051, +0.178 },
            { 0.051, +0.156 },
            { 0.043, +0.146 },
            { 0.043, +0.128 },
            { 0.000, +0.128 },
            { 0.000, +0.016 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.PrimeLensBarrel");
    Rec.LabelAndStyleBody(LensBarrelKey, "PrimeLensBarrel", "CncAluminium");

    // 5. Geared 0.8-Mod Focus & Iris Rings: revolved collar + radial gear tooth grooves
    std::string GearRingsKey = Rec.RevolveMeridian(
        LensMeridianPlane,
        {
            { 0.050, +0.046 },
            { 0.0585, +0.046 },
            { 0.0585, +0.072 },
            { 0.050, +0.072 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.IrisGearRing");
    // Second ring (focus gear) in same subassembly via Separate then Combine Union after overlap bridge, or Separate ring
    std::string FocusRingKey = Rec.RevolveMeridian(
        LensMeridianPlane,
        {
            { 0.050, +0.090 },
            { 0.060, +0.090 },
            { 0.060, +0.124 },
            { 0.050, +0.124 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.FocusGearRing");
    // Machine axial gear tooth flutes into the focus ring (phase-shifted by +0.5 pitch to stay clear of the theta = 0 cylinder seam)
    for (int Tooth = 0; Tooth < 16; ++Tooth)
    {
        const double Angle = TwoPiValue * (double(Tooth) + 0.5) / 16.0;
        const double Gx    = 0.0602 * std::cos(Angle);
        const double Gz    = 0.0602 * std::sin(Angle);
        (void)Rec.ExtrudeCircle(
            ConstructBasisXZ({ X0 + Gx, Y0 - 0.118 - 0.088, ZOptic + Gz }),
            0.0,
            0.0,
            0.0024,
            0.038,
            FeatureCombination::Difference,
            FocusRingKey,
            "CinemaCamera.FocusGearFlute");
    }
    Rec.LabelAndStyleBody(GearRingsKey, "IrisGearRing", "TurnedBrass");
    Rec.LabelAndStyleBody(FocusRingKey, "FocusGearRing", "VulcanRubber");

    // 6. Multi-Coated Convex Optical Front Glass Element (Revolved optical meniscus seated in barrel throat)
    std::string OpticGlassKey = Rec.RevolveMeridian(
        LensMeridianPlane,
        {
            { 0.000, +0.129 },
            { 0.042, +0.129 },
            { 0.042, +0.141 },
            { 0.028, +0.147 },
            { 0.000, +0.149 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.FrontOpticalElement");
    Rec.LabelAndStyleBody(OpticGlassKey, "FrontGlassOptic", "SteelBlue");

    // 7. Carbon-Fibre Tapered Matte Box Shroud: coplanar-free XZ x YZ draft frustum Intersection minus inner cavity + hinged Top Glare Visor
    std::string MatteBoxKey = Rec.ExtrudeClosedPolyline(
        ConstructBasisXY({ X0, Y0, ZOptic - 0.110 }),
        {
            { -0.068, -0.285 },
            { +0.068, -0.285 },
            { +0.136, -0.376 },
            { -0.136, -0.376 },
        },
        0.0,
        SketchCornerShape::Fillet,
        0.220,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.MatteBoxHorizontalTaper");
    // Extend Y bounds by 8 mm past [-0.376, -0.285] along the exact draft slope so front/rear endcaps are never coplanar!
    (void)Rec.ExtrudeClosedPolyline(
        ConstructBasisYZ({ X0 - 0.155, Y0, ZOptic }),
        {
            { -0.277, -0.057 },
            { -0.384, -0.095 },
            { -0.384, +0.095 },
            { -0.277, +0.057 },
        },
        0.0,
        SketchCornerShape::Fillet,
        0.310,
        FeatureCombination::Intersection,
        MatteBoxKey,
        "CinemaCamera.MatteBoxVerticalTaper");

    std::string MatteInnerKey = Rec.ExtrudeClosedPolyline(
        ConstructBasisXY({ X0, Y0, ZOptic - 0.100 }),
        {
            { -0.058, -0.295 },
            { +0.058, -0.295 },
            { +0.126, -0.382 },
            { -0.126, -0.382 },
        },
        0.0,
        SketchCornerShape::Fillet,
        0.200,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.MatteBoxInnerHoriz");
    (void)Rec.ExtrudeClosedPolyline(
        ConstructBasisYZ({ X0 - 0.145, Y0, ZOptic }),
        {
            { -0.287, -0.047 },
            { -0.390, -0.085 },
            { -0.390, +0.085 },
            { -0.287, +0.047 },
        },
        0.0,
        SketchCornerShape::Fillet,
        0.290,
        FeatureCombination::Intersection,
        MatteInnerKey,
        "CinemaCamera.MatteBoxInnerVert");
    (void)Rec.RecordOutcome(
        CombineSketcherBodies(Rec.Document, MatteBoxKey, { MatteInnerKey }, FeatureCombination::Difference),
        "CinemaCamera.HollowMatteBox");

    // Difference circular rear clamp opening through matte box bulkhead so prime lens sees clear through
    (void)Rec.ExtrudeCircle(
        ConstructBasisXZ({ X0, Y0 - 0.278, ZOptic }),
        0.0,
        0.0,
        0.052,
        0.026,
        FeatureCombination::Difference,
        MatteBoxKey,
        "CinemaCamera.MatteBoxLensPort");
    Rec.LabelAndStyleBody(MatteBoxKey, "CarbonMatteBox", "CarbonFibre");

    // Articulated Top Glare Visor mounted along upper front hinge bar (centered symmetrically across X in [-0.134, +0.134])
    const OrthonormalBasis VisorLeafPlane = ConstructCustomBasis(
        { X0, Y0 - 0.372, ZOptic + 0.094 },
        { 1.0, 0.0, 0.0 },
        { 0.0, -0.91, +0.41 });
    std::string GlareVisorKey = Rec.ExtrudeClosedPolyline(
        VisorLeafPlane,
        {
            { -0.134, 0.000 },
            { +0.134, 0.000 },
            { +0.156, 0.102 },
            { -0.156, 0.102 },
        },
        0.006,
        SketchCornerShape::Fillet,
        0.0045,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.TopGlareVisor");
    Rec.LabelAndStyleBody(GlareVisorKey, "TopGlareVisor", "CarbonFibre");

    // 8. Rear V-Mount Cinema Battery Pack (ribbed housing + D-Tap counterbore)
    std::string BatteryKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ X0, Y0 + 0.156, Z0 + 0.036 }),
        0.0,
        0.0,
        0.106,
        0.062,
        0.010,
        SketchCornerShape::Fillet,
        0.134,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.BatteryPack");
    for (int Rib = 0; Rib < 3; ++Rib)
    {
        const double RibZ = Z0 + 0.064 + double(Rib) * 0.028;
        (void)Rec.ExtrudeCenteredRect(
            ConstructBasisXZ({ X0, Y0 + 0.192, RibZ }),
            0.0,
            0.0,
            0.084,
            0.010,
            0.002,
            SketchCornerShape::Fillet,
            0.010,
            FeatureCombination::Difference,
            BatteryKey,
            "CinemaCamera.BatteryGripGroove");
    }
    Rec.LabelAndStyleBody(BatteryKey, "VMountBatteryPack", "SatinPlastic");

    // 9. Articulated 5.5" SDI Field Monitor + OLED Screen + Red Tally Optic
    const OrthonormalBasis ArmPlane = ConstructCustomBasis(
        { X0 - 0.036, Y0 - 0.035, Z0 + 0.180 },
        { -1.0, 0.0, 0.0 },
        { 0.0, 0.0, 1.0 });
    std::string MonitorArmKey = Rec.SweepBentPipe(
        ArmPlane,
        {
            { 0.0, 0.0 },
            { 0.0, 0.042 },
            { 0.092, 0.042 },
            { 0.092, 0.068 },
        },
        0.014,
        0.0065,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.MonitorSupportArm");
    Rec.LabelAndStyleBody(MonitorArmKey, "MonitorSupportArm", "ClassAChrome");

    const OrthonormalBasis MonPlane = ConstructCustomBasis(
        { X0 - 0.128, Y0 - 0.035, Z0 + 0.278 },
        { 1.0, 0.25, 0.0 },
        { 0.0, 0.0, 1.0 });
    std::string MonitorBodyKey = Rec.ExtrudeCenteredRect(
        MonPlane,
        0.0,
        0.0,
        0.148,
        0.092,
        0.008,
        SketchCornerShape::Fillet,
        0.020,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.FieldMonitorHousing");
    // Recessed screen bezel pocket facing the operator (+Y side of MonPlane -> ZAxis points ~ -Y, so cut from back face +Y)
    OrthonormalBasis MonScreenCutPlane = MonPlane;
    MonScreenCutPlane.Origin           = MonPlane.Origin - MonPlane.ZAxis * 0.003;
    (void)Rec.ExtrudeCenteredRect(
        MonScreenCutPlane,
        0.0,
        0.0,
        0.132,
        0.076,
        0.004,
        SketchCornerShape::Fillet,
        0.007,
        FeatureCombination::Difference,
        MonitorBodyKey,
        "CinemaCamera.MonitorBezelPocket");
    Rec.LabelAndStyleBody(MonitorBodyKey, "FieldMonitorHousing", "GunmetalAnodized");

    OrthonormalBasis MonPanelPlane = MonPlane;
    MonPanelPlane.Origin           = MonPlane.Origin + MonPlane.ZAxis * 0.003;
    std::string MonitorScreenKey   = Rec.ExtrudeCenteredRect(
        MonPanelPlane,
        0.0,
        0.0,
        0.130,
        0.074,
        0.003,
        SketchCornerShape::Fillet,
        0.003,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.OledDisplayPanel");
    Rec.LabelAndStyleBody(MonitorScreenKey, "OledDisplayPanel", "CarFlakeBlue");

    // Front Ruby Tally Bar on top-left of matte box / chassis
    std::string TallyKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXZ({ X0 - 0.056, Y0 - 0.100, Z0 + 0.162 }),
        0.0,
        0.0,
        0.022,
        0.009,
        0.003,
        SketchCornerShape::Fillet,
        0.012,
        FeatureCombination::Separate,
        {},
        "CinemaCamera.RecordTallyOptic");
    Rec.LabelAndStyleBody(TallyKey, "RecordTallyOptic", "CarFlakeRuby");
}

//------------------------------------------------------------------------------------------------------------------------
//                          2. FLUID-HEAD BOWL CINEMA TRIPOD (SPIDER + TWIN LEGS + SPREADER + HEAD)
//------------------------------------------------------------------------------------------------------------------------

void PopulateFluidHeadSubassembly(EquipmentBuildRecorder& Rec, Vector3 BowlOrigin)
{
    const double X0 = BowlOrigin.X;
    const double Y0 = BowlOrigin.Y;
    const double Z0 = BowlOrigin.Z; // Bowl seat at Z0; top of quick-release dovetail plate at Z0 + 0.140 m

    // 1. Revolved 100mm Half-Ball Bowl Base & Pan Drum + Tie-Down Shaft underneath
    const OrthonormalBasis VertRevPlane = ConstructCustomBasis(
        { X0, Y0, Z0 },
        { 1.0, 0.0, 0.0 },
        { 0.0, 0.0, 1.0 });
    std::string BowlDrumKey = Rec.RevolveMeridian(
        VertRevPlane,
        {
            { 0.000, -0.078 },
            { 0.022, -0.078 },
            { 0.022, -0.048 },
            { 0.014, -0.048 },
            { 0.014, -0.022 },
            { 0.048, -0.004 },
            { 0.062, +0.014 },
            { 0.062, +0.036 },
            { 0.000, +0.036 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "FluidHead.BowlPanDrum");
    Rec.LabelAndStyleBody(BowlDrumKey, "BowlPanBase", "CncAluminium");

    // 2. Boolean U-Fork Fluid Head Housing: rounded block minus central tilt cradle cutout + side drag dial recesses
    std::string HeadForkKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ X0, Y0, Z0 + 0.032 }),
        0.0,
        0.0,
        0.146,
        0.124,
        0.018,
        SketchCornerShape::Fillet,
        0.094,
        FeatureCombination::Separate,
        {},
        "FluidHead.UForkBlock");
    // Subtract central U-cradle channel so left/right fluid-damping towers form a true one-piece U-yoke
    (void)Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ X0, Y0, Z0 + 0.064 }),
        0.0,
        0.0,
        0.074,
        0.140,
        0.008,
        SketchCornerShape::Fillet,
        0.070,
        FeatureCombination::Difference,
        HeadForkKey,
        "FluidHead.UCradleCutout");
    // Side fluid-drag dial recesses via Compound Counterbore on +X and -X towers
    (void)Rec.MachineCompoundCutter(
        SketcherCompoundCutterCategory::Counterbore,
        HeadForkKey,
        ConstructBasisYZ({ X0 + 0.073, Y0, Z0 + 0.092 }),
        0.026,
        0.006,
        0.012,
        0.010,
        0.0,
        "FluidHead.RightDragDialPocket");
    Rec.LabelAndStyleBody(HeadForkKey, "FluidHeadHousing", "GunmetalAnodized");

    // 3. Brass Fluid-Drag & Tilt Lock Dials on side of fluid head
    const OrthonormalBasis SideDialPlane = ConstructCustomBasis(
        { X0 - 0.071, Y0, Z0 + 0.092 },
        { 0.0, 1.0, 0.0 },
        { -1.0, 0.0, 0.0 });
    std::string DragKnobKey = Rec.RevolveMeridian(
        SideDialPlane,
        {
            { 0.000, 0.000 },
            { 0.028, 0.000 },
            { 0.028, 0.012 },
            { 0.020, 0.016 },
            { 0.020, 0.024 },
            { 0.000, 0.024 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "FluidHead.BrassDragDial");
    Rec.LabelAndStyleBody(DragKnobKey, "FluidDragDial", "TurnedBrass");

    // 4. Tilt Platform + Machined Dovetail Mounting Plate (top sits at Z0 + 0.140 m!)
    std::string BridgePlateKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ X0, Y0, Z0 + 0.114 }),
        0.0,
        0.0,
        0.116,
        0.188,
        0.008,
        SketchCornerShape::Chamfer,
        0.026,
        FeatureCombination::Separate,
        {},
        "FluidHead.DovetailBridgePlate");
    // Machine central weight-relief slot in top face without changing Z0 + 0.140 outer rail height
    (void)Rec.ExtrudeSlot(
        ConstructBasisXY({ X0, Y0, Z0 + 0.142 }),
        { 0.0, -0.058 },
        { 0.0, +0.058 },
        0.016,
        -0.010,
        FeatureCombination::Difference,
        BridgePlateKey,
        "FluidHead.BridgeTieSlot");
    Rec.LabelAndStyleBody(BridgePlateKey, "DovetailBridgePlate", "ClassAChrome");

    // 5. Ergonomic Swept Pan Bar Arm + Rubber Operator Grip (extends toward +Y operator side and downward)
    const OrthonormalBasis PanBarPlane = ConstructCustomBasis(
        { X0 + 0.074, Y0 + 0.020, Z0 + 0.104 },
        { 0.22, 0.975, 0.0 },
        { 0.0, 0.0, -1.0 });
    std::string PanBarKey = Rec.SweepBentPipe(
        PanBarPlane,
        {
            { 0.000, 0.000 },
            { 0.115, 0.025 },
            { 0.265, 0.155 },
            { 0.345, 0.240 },
        },
        0.045,
        0.0085,
        FeatureCombination::Separate,
        {},
        "FluidHead.PanBarPipe");
    Rec.LabelAndStyleBody(PanBarKey, "PanBarArm", "VulcanRubber");
}

void ConstructFluidHeadTripodImpl(EquipmentBuildRecorder& Rec)
{
    constexpr double CrownZ      = 1.240;
    constexpr double SinSpread   = 0.3907311284892737; // sin(23 deg)
    constexpr double CosSpread   = 0.9205048534524404; // cos(23 deg)
    constexpr double HingeR      = 0.082;
    constexpr double UpperLen    = 0.680;
    constexpr double LowerLen    = 0.675; // Reaches Z = 0.018 rubber foot pad

    // 1. Cast 3-Lobe Magnesium Spider Bowl Crown: rounded 3-sided polygon + central conical 100mm bowl bore + 3 clevis slots
    std::string SpiderKey = Rec.ExtrudeRegularPolygon(
        ConstructBasisXY({ 0.0, 0.0, CrownZ - 0.044 }),
        0.0,
        0.0,
        0.122,
        3,
        HalfPi,
        0.026,
        0.048,
        FeatureCombination::Separate,
        {},
        "Tripod.SpiderCrownTriBlock");

    // Subtract conical 100mm bowl seat through center of spider crown via revolved cutter!
    const OrthonormalBasis CrownRevPlane = ConstructCustomBasis(
        { 0.0, 0.0, CrownZ - 0.048 },
        { 1.0, 0.0, 0.0 },
        { 0.0, 0.0, 1.0 });
    (void)Rec.RevolveMeridian(
        CrownRevPlane,
        {
            { 0.000, 0.000 },
            { 0.036, 0.000 },
            { 0.036, 0.018 },
            { 0.056, 0.056 },
            { 0.000, 0.056 },
        },
        TwoPiValue,
        FeatureCombination::Difference,
        SpiderKey,
        "Tripod.ConicalBowlSeatBore");

    // Subtract 3 radial leg-hinge clevis slots at 90°, 210°, 330°
    for (int LegIdx = 0; LegIdx < 3; ++LegIdx)
    {
        const double Azimuth = HalfPi + double(LegIdx) * (TwoPiValue / 3.0);
        const Vector3 RadDir { std::cos(Azimuth), std::sin(Azimuth), 0.0 };
        const Vector3 TanDir { -std::sin(Azimuth), std::cos(Azimuth), 0.0 };
        const OrthonormalBasis SlotPlane = ConstructCustomBasis(
            RadDir * (HingeR + 0.010) + Vector3{ 0.0, 0.0, CrownZ - 0.048 },
            RadDir,
            TanDir);
        (void)Rec.ExtrudeCenteredRect(
            SlotPlane,
            0.0,
            0.0,
            0.052,
            0.028,
            0.004,
            SketchCornerShape::Fillet,
            0.036,
            FeatureCombination::Difference,
            SpiderKey,
            "Tripod.LegClevisSlot");
    }
    Rec.LabelAndStyleBody(SpiderKey, "SpiderBowlCrown", "GunmetalAnodized");

    // 2. Three Twin-Tube Carbon Legs + Cam-Lock Clamps + Splayed Rubber Feet on Z = 0
    for (int LegIdx = 0; LegIdx < 3; ++LegIdx)
    {
        const double Azimuth = HalfPi + double(LegIdx) * (TwoPiValue / 3.0);
        const Vector3 RadDir { std::cos(Azimuth), std::sin(Azimuth), 0.0 };
        const Vector3 TanDir { -std::sin(Azimuth), std::cos(Azimuth), 0.0 };
        // Leg axis points downward and radially outward from hinge point
        const Vector3 HingePt        = RadDir * HingeR + Vector3{ 0.0, 0.0, CrownZ - 0.022 };
        const Vector3 LegDir         = Normalize(RadDir * SinSpread + Vector3{ 0.0, 0.0, -CosSpread });
        const Vector3 LegInPlanePerp = Normalize(Cross(LegDir, TanDir));

        // Leg cross-section plane perpendicular to LegDir (TanDir x (LegDir x TanDir) = +LegDir!)
        const OrthonormalBasis LegPlane = ConstructCustomBasis(HingePt, TanDir, LegInPlanePerp);

        // Upper hinge bridge yoke + twin Ø18mm carbon tubes + mid cam-lock clamp fused into one rigid upper leg body!
        std::string LegBodyKey = Rec.ExtrudeCenteredRect(
            LegPlane,
            0.0,
            0.0,
            0.068,
            0.028,
            0.007,
            SketchCornerShape::Fillet,
            0.036,
            FeatureCombination::Separate,
            {},
            "Tripod.UpperHingeBridge");
        for (const double TubeOffsetU : { -0.021, +0.021 })
        {
            (void)Rec.ExtrudeCircle(
                LegPlane,
                TubeOffsetU,
                0.0,
                0.0095,
                UpperLen,
                FeatureCombination::Union,
                LegBodyKey,
                "Tripod.UpperTwinCarbonTube");
        }

        // Mid-stage cam-lock collar at UpperLen - 0.030
        OrthonormalBasis MidPlane = LegPlane;
        MidPlane.Origin           = HingePt + LegDir * (UpperLen - 0.032);
        (void)Rec.ExtrudeCenteredRect(
            MidPlane,
            0.0,
            0.0,
            0.072,
            0.032,
            0.008,
            SketchCornerShape::Fillet,
            0.044,
            FeatureCombination::Union,
            LegBodyKey,
            "Tripod.MidStageClampCollar");

        // Single Ø20mm lower telescopic tube extending down to foot pad
        OrthonormalBasis LowerPlane = LegPlane;
        LowerPlane.Origin           = HingePt + LegDir * UpperLen;
        (void)Rec.ExtrudeCircle(
            LowerPlane,
            0.0,
            0.0,
            0.011,
            LowerLen,
            FeatureCombination::Union,
            LegBodyKey,
            "Tripod.LowerTelescopicTube");
        Rec.LabelAndStyleBody(LegBodyKey, "CarbonTwinLeg" + std::to_string(LegIdx + 1), "CarbonFibre");

        // Flat vulcanized rubber foot pad sitting flush on studio floor Z = 0
        const Vector3 FootTouchPt = HingePt + LegDir * (UpperLen + LowerLen);
        const OrthonormalBasis FootRevPlane = ConstructCustomBasis(
            { FootTouchPt.X, FootTouchPt.Y, 0.0 },
            { 1.0, 0.0, 0.0 },
            { 0.0, 0.0, 1.0 });
        std::string FootPadKey = Rec.RevolveMeridian(
            FootRevPlane,
            {
                { 0.000, 0.000 },
                { 0.038, 0.000 },
                { 0.034, 0.014 },
                { 0.016, 0.022 },
                { 0.016, 0.034 },
                { 0.000, 0.034 },
            },
            TwoPiValue,
            FeatureCombination::Separate,
            {},
            "Tripod.VulcanRubberFootPad");
        Rec.LabelAndStyleBody(FootPadKey, "RubberFootPad" + std::to_string(LegIdx + 1), "VulcanRubber");
    }

    // 3. Mid-Level Telescopic Spreader Star (central hub ring + 3 slotted aluminum arms at Z_mid)
    const Vector3 SampleMidPt = Vector3{ 0.0, 1.0, 0.0 } * (HingeR + SinSpread * (UpperLen - 0.010)) +
                                Vector3{ 0.0, 0.0, CrownZ - 0.022 - CosSpread * (UpperLen - 0.010) };
    const double SpreaderZ    = SampleMidPt.Z;
    const double SpreaderSpan = std::hypot(SampleMidPt.X, SampleMidPt.Y) - 0.018;

    std::string SpreaderKey = Rec.ExtrudeCircle(
        ConstructBasisXY({ 0.0, 0.0, SpreaderZ - 0.012 }),
        0.0,
        0.0,
        0.042,
        0.024,
        FeatureCombination::Separate,
        {},
        "Tripod.SpreaderCenterHub");
    for (int LegIdx = 0; LegIdx < 3; ++LegIdx)
    {
        const double Azimuth = HalfPi + double(LegIdx) * (TwoPiValue / 3.0);
        const Vector3 RadDir { std::cos(Azimuth), std::sin(Azimuth), 0.0 };
        const Vector3 TanDir { -std::sin(Azimuth), std::cos(Azimuth), 0.0 };
        const OrthonormalBasis ArmPlane = ConstructCustomBasis(
            { 0.0, 0.0, SpreaderZ - 0.008 },
            RadDir,
            TanDir);
        (void)Rec.ExtrudeCenteredRect(
            ArmPlane,
            0.5 * (0.026 + SpreaderSpan),
            0.0,
            SpreaderSpan - 0.026,
            0.022,
            0.004,
            SketchCornerShape::Fillet,
            0.016,
            FeatureCombination::Union,
            SpreaderKey,
            "Tripod.SpreaderArm");
        // Weight-relief slot in each spreader arm
        const OrthonormalBasis CutPlane = ConstructCustomBasis(
            { 0.0, 0.0, SpreaderZ - 0.012 },
            RadDir,
            TanDir);
        (void)Rec.ExtrudeSlot(
            CutPlane,
            { 0.072, 0.0 },
            { SpreaderSpan - 0.042, 0.0 },
            0.0045,
            0.024,
            FeatureCombination::Difference,
            SpreaderKey,
            "Tripod.SpreaderWeightSlot");
    }
    // Center pull-ring bore
    (void)Rec.ExtrudeCircle(
        ConstructBasisXY({ 0.0, 0.0, SpreaderZ - 0.016 }),
        0.0,
        0.0,
        0.016,
        0.032,
        FeatureCombination::Difference,
        SpreaderKey,
        "Tripod.SpreaderRingBore");
    Rec.LabelAndStyleBody(SpreaderKey, "MidLevelSpreader", "CncAluminium");

    // 4. Populate 100mm Bowl Fluid Head atop CrownZ (dovetail bridge plate top lands at Z = 1.380 m)
    PopulateFluidHeadSubassembly(Rec, { 0.0, 0.0, CrownZ });
}

//------------------------------------------------------------------------------------------------------------------------
//                      3. STRAIGHT MODULAR DOLLY TRACK (2.40 M, TWIN Ø38MM RAILS, SADDLE CROSS-TIES)
//------------------------------------------------------------------------------------------------------------------------

void PopulateStraightDollyTrackSubassembly(EquipmentBuildRecorder& Rec, Vector3 TrackCenter)
{
    constexpr double HalfGauge   = 0.310;
    constexpr double RailRadius  = 0.019;
    constexpr double RailZ       = 0.068;
    constexpr double HalfLength  = 1.200;

    const double X0 = TrackCenter.X;
    const double Y0 = TrackCenter.Y;
    const double Z0 = TrackCenter.Z;

    // 1. Precision Twin Stainless-Steel Tubular Rails: revolved hollow tubes with integral stepped male alignment spigots
    for (int Side = 0; Side < 2; ++Side)
    {
        const double RailX = X0 + (Side == 0 ? -HalfGauge : +HalfGauge);
        const OrthonormalBasis RailRevPlane = ConstructCustomBasis(
            { RailX, Y0 + HalfLength, Z0 + RailZ },
            { 1.0, 0.0, 0.0 },
            { 0.0, -1.0, 0.0 });
        // Single revolved meridian creates hollow Ø38mm pipe + solid stepped Ø24mm male end spigot at Y0 - HalfLength!
        std::string RailKey = Rec.RevolveMeridian(
            RailRevPlane,
            {
                { 0.012, 0.000 },
                { RailRadius, 0.000 },
                { RailRadius, 2.0 * HalfLength },
                { 0.012, 2.0 * HalfLength },
                { 0.012, 2.0 * HalfLength + 0.038 },
                { 0.005, 2.0 * HalfLength + 0.042 },
                { 0.005, 2.0 * HalfLength - 0.030 },
                { 0.012, 2.0 * HalfLength - 0.030 },
            },
            TwoPiValue,
            FeatureCombination::Separate,
            {},
            "StraightTrack.PrecisionStainlessRail");
        Rec.LabelAndStyleBody(RailKey, Side == 0 ? "LeftStainlessRail" : "RightStainlessRail", "ClassAChrome");
    }

    // 2. Five CNC Saddle-Machined Cross-Tie Sleepers + Leveling Foot Pads
    for (int TieIdx = 0; TieIdx < 5; ++TieIdx)
    {
        const double TieY = Y0 - 1.040 + double(TieIdx) * 0.520;

        // Cross-tie extruded beam (Z = 0.020 .. 0.068)
        std::string TieKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ X0, TieY, Z0 + 0.020 }),
            0.0,
            0.0,
            0.760,
            0.064,
            0.008,
            SketchCornerShape::Chamfer,
            0.048,
            FeatureCombination::Separate,
            {},
            "StraightTrack.CrossTieBeam");

        // Machine twin semicircular Ø39mm rail saddle cradles into the top of the cross-tie!
        for (const double SaddleX : { -HalfGauge, +HalfGauge })
        {
            (void)Rec.ExtrudeCircle(
                ConstructBasisXZ({ X0 + SaddleX, TieY + 0.040, Z0 + RailZ }),
                0.0,
                0.0,
                RailRadius + 0.0008,
                0.080,
                FeatureCombination::Difference,
                TieKey,
                "StraightTrack.RailSaddleCradle");
        }

        // Machine 2 web weight-relief pockets in the cross-tie span between rails
        for (const double PocketX : { -0.130, +0.130 })
        {
            (void)Rec.ExtrudeSlot(
                ConstructBasisXY({ X0, TieY, Z0 + 0.070 }),
                { PocketX - 0.055, 0.0 },
                { PocketX + 0.055, 0.0 },
                0.015,
                -0.024,
                FeatureCombination::Difference,
                TieKey,
                "StraightTrack.TieLighteningPocket");
        }
        Rec.LabelAndStyleBody(TieKey, "MachinedCrossTie" + std::to_string(TieIdx + 1), "GunmetalAnodized");

        // Twin vulcanized floor leveling discs under outer ends of each sleeper (flush on Z = Z0)
        for (int FootSide = 0; FootSide < 2; ++FootSide)
        {
            const double FootX = X0 + (FootSide == 0 ? -0.320 : +0.320);
            const OrthonormalBasis FootPlane = ConstructCustomBasis(
                { FootX, TieY, Z0 },
                { 1.0, 0.0, 0.0 },
                { 0.0, 0.0, 1.0 });
            std::string FootKey = Rec.RevolveMeridian(
                FootPlane,
                {
                    { 0.000, 0.000 },
                    { 0.036, 0.000 },
                    { 0.032, 0.012 },
                    { 0.014, 0.014 },
                    { 0.014, 0.024 },
                    { 0.000, 0.024 },
                },
                TwoPiValue,
                FeatureCombination::Separate,
                {},
                "StraightTrack.LevelingFootPad");
            Rec.LabelAndStyleBody(
                FootKey,
                "LevelingPad" + std::to_string(TieIdx * 2 + FootSide + 1),
                "VulcanRubber");
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                  4. CURVED CAR-REVEAL DOLLY TRACK (45° PARTIAL-TORUS REVOLVED RAILS, R = 3.20 M)
//------------------------------------------------------------------------------------------------------------------------

void PopulateCurvedDollyTrackSubassembly(EquipmentBuildRecorder& Rec, Vector3 TangentStartOrigin)
{
    // Starts tangent at TangentStartOrigin with rails at X = Origin.X ± 0.310 m, curving +X/-Y around CurveCenter!
    constexpr double CurveRadius = 3.200;
    constexpr double HalfGauge   = 0.310;
    constexpr double RailRadius  = 0.019;
    constexpr double RailZ       = 0.068;
    constexpr double ArcAngle    = 45.0 * DegToRad;

    const Vector3 CurveCenter {
        TangentStartOrigin.X + CurveRadius,
        TangentStartOrigin.Y,
        TangentStartOrigin.Z + RailZ,
    };

    // Meridian plane at CurveCenter:
    // Sketch +X points from CurveCenter toward TangentStartOrigin (-WorldX), Sketch +Y points +WorldZ.
    // Right-hand cross: SketchX (-X) x SketchY (+Z) = +WorldY!
    // Revolving around Sketch +Y (+WorldZ) by +45° sweeps from (-X, 0) toward (-X cos45, -Y sin45) — forward into -Y!
    const OrthonormalBasis ArcMeridianPlane = ConstructCustomBasis(
        CurveCenter,
        { -1.0, 0.0, 0.0 },
        { 0.0, 0.0, 1.0 });

    // 1. Inner (R = 2.890 m) & Outer (R = 3.510 m) 45-degree Revolved Partial-Torus Stainless Rails!
    const double Radii[2] = { CurveRadius - HalfGauge, CurveRadius + HalfGauge };
    for (int RailIdx = 0; RailIdx < 2; ++RailIdx)
    {
        std::string CurvedRailKey = Rec.RevolveCircleSection(
            ArcMeridianPlane,
            Radii[RailIdx],
            0.0,
            RailRadius,
            ArcAngle,
            FeatureCombination::Separate,
            {},
            "CurvedTrack.PartialTorusRail");
        Rec.LabelAndStyleBody(
            CurvedRailKey,
            RailIdx == 0 ? "InnerCurvedStainlessRail" : "OuterCurvedStainlessRail",
            "ClassAChrome");
    }

    // 2. Five Radially Oriented Saddle-Machined Cross-Tie Sleepers + Leveling Feet along the 45° arc
    for (int TieIdx = 0; TieIdx < 5; ++TieIdx)
    {
        const double Theta = (4.5 + double(TieIdx) * 9.0) * DegToRad;
        // Radial unit vector from CurveCenter into the track at angle Theta
        const Vector3 RadialOut { -std::cos(Theta), -std::sin(Theta), 0.0 };
        const Vector3 TangentFwd { std::sin(Theta), -std::cos(Theta), 0.0 };
        const Vector3 TieCenter = Vector3{ CurveCenter.X, CurveCenter.Y, TangentStartOrigin.Z } + RadialOut * CurveRadius;

        const OrthonormalBasis TieXYPlane = ConstructCustomBasis(
            TieCenter + Vector3{ 0.0, 0.0, 0.020 },
            RadialOut,
            TangentFwd);
        std::string TieKey = Rec.ExtrudeCenteredRect(
            TieXYPlane,
            0.0,
            0.0,
            0.760,
            0.064,
            0.008,
            SketchCornerShape::Chamfer,
            0.048,
            FeatureCombination::Separate,
            {},
            "CurvedTrack.RadialCrossTie");

        // Machine semicircular Ø39.6mm rail saddle cradles perpendicular to local rail tangent!
        for (const double GaugeOffset : { -HalfGauge, +HalfGauge })
        {
            const Vector3 SaddleOrigin = TieCenter + RadialOut * GaugeOffset + TangentFwd * (-0.040) + Vector3{ 0.0, 0.0, RailZ };
            const OrthonormalBasis SaddlePlane = ConstructCustomBasis(
                SaddleOrigin,
                RadialOut,
                { 0.0, 0.0, 1.0 }); // ZAxis = RadialOut x +Z = -TangentFwd? Wait: (-cos,-sin,0) x (0,0,1) = (-sin, cos, 0) = -TangentFwd -> extrude -0.080 or flip!
            (void)Rec.ExtrudeCircle(
                SaddlePlane,
                0.0,
                0.0,
                RailRadius + 0.0012,
                -0.080,
                FeatureCombination::Difference,
                TieKey,
                "CurvedTrack.RadialRailSaddle");
        }

        // Central lightening slot in radial sleeper
        OrthonormalBasis TieTopPlane = TieXYPlane;
        TieTopPlane.Origin.Z         = TangentStartOrigin.Z + 0.070;
        (void)Rec.ExtrudeSlot(
            TieTopPlane,
            { -0.145, 0.0 },
            { +0.145, 0.0 },
            0.015,
            -0.024,
            FeatureCombination::Difference,
            TieKey,
            "CurvedTrack.RadialTiePocket");
        Rec.LabelAndStyleBody(TieKey, "RadialCrossTie" + std::to_string(TieIdx + 1), "GunmetalAnodized");

        // Leveling feet at inner & outer ends of radial sleeper
        for (int FootSide = 0; FootSide < 2; ++FootSide)
        {
            const Vector3 FootPos = TieCenter + RadialOut * (FootSide == 0 ? -0.320 : +0.320);
            const OrthonormalBasis FootPlane = ConstructCustomBasis(
                FootPos,
                { 1.0, 0.0, 0.0 },
                { 0.0, 0.0, 1.0 });
            std::string FootKey = Rec.RevolveMeridian(
                FootPlane,
                {
                    { 0.000, 0.000 },
                    { 0.036, 0.000 },
                    { 0.032, 0.012 },
                    { 0.014, 0.014 },
                    { 0.014, 0.024 },
                    { 0.000, 0.024 },
                },
                TwoPiValue,
                FeatureCombination::Separate,
                {},
                "CurvedTrack.LevelingFootPad");
            Rec.LabelAndStyleBody(
                FootKey,
                "CurvedLevelingPad" + std::to_string(TieIdx * 2 + FootSide + 1),
                "VulcanRubber");
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//           5. TRACK DOLLY CARRIAGE (MILLED DECK + 4 BOGIE TRUCKS + 16 GROOVED WHEELS + BAZOOKA + PUSH BAR)
//------------------------------------------------------------------------------------------------------------------------

void PopulateTrackDollyCarriageSubassembly(EquipmentBuildRecorder& Rec, Vector3 CarriageOrigin)
{
    constexpr double HalfGauge  = 0.310;
    constexpr double RailZ      = 0.068;
    constexpr double DeckLowZ   = 0.146;
    constexpr double DeckThick  = 0.038;
    constexpr double DeckTopZ   = DeckLowZ + DeckThick; // 0.184 m

    const double X0 = CarriageOrigin.X;
    const double Y0 = CarriageOrigin.Y;
    const double Z0 = CarriageOrigin.Z;

    // 1. Heavy CNC-Machined Octagonal Platform Deck + Mitchell Bore + 4 Anti-Slip Pockets + 4 Swivel Bolsters
    std::string DeckKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ X0, Y0, Z0 + DeckLowZ }),
        0.0,
        0.0,
        0.780,
        0.900,
        0.085,
        SketchCornerShape::Chamfer,
        DeckThick,
        FeatureCombination::Separate,
        {},
        "DollyCarriage.PlatformDeckSlab");

    // Union 4 corner bogie swivel bolsters underneath deck (Z = 0.118 .. 0.152)
    for (const double Bx : { -HalfGauge, +HalfGauge })
    {
        for (const double By : { -0.320, +0.320 })
        {
            (void)Rec.ExtrudeCircle(
                ConstructBasisXY({ X0 + Bx, Y0 + By, Z0 + 0.118 }),
                0.0,
                0.0,
                0.044,
                0.034,
                FeatureCombination::Union,
                DeckKey,
                "DollyCarriage.BogieSwivelBolster");
        }
    }

    // Machine central Mitchell receiver through-bore
    (void)Rec.ExtrudeCircle(
        ConstructBasisXY({ X0, Y0, Z0 + DeckLowZ - 0.004 }),
        0.0,
        0.0,
        0.046,
        DeckThick + 0.008,
        FeatureCombination::Difference,
        DeckKey,
        "DollyCarriage.MitchellCenterBore");

    // Machine 4 recessed anti-slip operator foot pockets in top of deck
    for (const double Px : { -0.215, +0.215 })
    {
        for (const double Py : { -0.210, +0.210 })
        {
            (void)Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ X0 + Px, Y0 + Py, Z0 + DeckTopZ + 0.003 }),
                0.0,
                0.0,
                0.195,
                0.260,
                0.018,
                SketchCornerShape::Fillet,
                -0.011,
                FeatureCombination::Difference,
                DeckKey,
                "DollyCarriage.AntiSlipDeckPocket");
        }
    }

    // Machine left & right grip tie-down carry slots
    for (const double SideX : { -0.345, +0.345 })
    {
        (void)Rec.ExtrudeSlot(
            ConstructBasisXY({ X0 + SideX, Y0, Z0 + DeckTopZ + 0.004 }),
            { 0.0, -0.110 },
            { 0.0, +0.110 },
            0.014,
            -(DeckThick + 0.008),
            FeatureCombination::Difference,
            DeckKey,
            "DollyCarriage.SideCarrySlot");
    }
    Rec.LabelAndStyleBody(DeckKey, "DollyPlatformDeck", "GunmetalAnodized");

    // 2. Four Dual-Wheel Skate Bogie Trucks + Angled Revolved V-Groove Polyurethane Track Rollers
    // Each bogie sits at (X = ±0.310, Y = ±0.320) straddling the Z = 0.068 rail with 2 angled ±45° skate rollers!
    int BogieOrdinal = 0;
    for (const double Bx : { -HalfGauge, +HalfGauge })
    {
        for (const double By : { -0.320, +0.320 })
        {
            ++BogieOrdinal;
            // Inverted-V bogie carrier block (extruded along Y from By - 0.088 to By + 0.088, Boolean V-arch cutout underneath!)
            std::string BogieForkKey = Rec.ExtrudeClosedPolyline(
                ConstructBasisXZ({ X0 + Bx, Y0 + By + 0.086, Z0 + RailZ }),
                {
                    { -0.068, +0.006 },
                    { -0.068, +0.032 },
                    { -0.032, +0.054 },
                    { +0.032, +0.054 },
                    { +0.068, +0.032 },
                    { +0.068, +0.006 },
                    { +0.044, -0.014 },
                    { +0.024, +0.022 },
                    { -0.024, +0.022 },
                    { -0.044, -0.014 },
                },
                0.0,
                SketchCornerShape::Fillet,
                0.172,
                FeatureCombination::Separate,
                {},
                "DollyCarriage.BogieTruckYoke");
            Rec.LabelAndStyleBody(BogieForkKey, "BogieTruckYoke" + std::to_string(BogieOrdinal), "CncAluminium");

            // Pair of ±45° angled revolved V-groove polyurethane skate wheels riding directly on the Ø38mm rail!
            // Rail surface is at radial distance 0.019 m from (X0 + Bx, Z0 + RailZ); wheel groove root radius = 0.022 m -> axle at 0.042 m!
            int RollerSideIdx = 0;
            for (const double SideSign : { -1.0, +1.0 })
            {
                ++RollerSideIdx;
                // Place tandem pair at Y = By - 0.048 and By + 0.048 -> 2 × 2 = 4 rollers per bogie (16 total!)
                for (int Tandem = 0; Tandem < 2; ++Tandem)
                {
                    const double Wy        = Y0 + By + (Tandem == 0 ? -0.048 : +0.048);
                    const Vector3 Rad45    = Normalize(Vector3{ SideSign, 0.0, 1.0 });
                    const Vector3 AxleAxis = Normalize(Vector3{ -SideSign, 0.0, 1.0 });
                    const Vector3 WheelCtr = Vector3{ X0 + Bx, Wy, Z0 + RailZ } + Rad45 * 0.043;

                    const OrthonormalBasis WheelMeridianPlane = ConstructCustomBasis(
                        WheelCtr,
                        { 0.0, 1.0, 0.0 },
                        AxleAxis);
                    std::string WheelKey = Rec.RevolveMeridian(
                        WheelMeridianPlane,
                        {
                            { 0.007, -0.013 },
                            { 0.028, -0.013 },
                            { 0.028, -0.006 },
                            { 0.022,  0.000 },
                            { 0.028, +0.006 },
                            { 0.028, +0.013 },
                            { 0.007, +0.013 },
                        },
                        TwoPiValue,
                        FeatureCombination::Separate,
                        {},
                        "DollyCarriage.GroovedSkateRoller");
                    Rec.LabelAndStyleBody(
                        WheelKey,
                        "SkateRoller" + std::to_string((BogieOrdinal - 1) * 4 + (RollerSideIdx - 1) * 2 + Tandem + 1),
                        "SteelBlue");
                }
            }
        }
    }

    // 3. Central Flanged Cinema Bazooka Column Riser (Z = DeckTopZ .. Z0 + 0.900 m bowl receiver!)
    const OrthonormalBasis BazookaRevPlane = ConstructCustomBasis(
        { X0, Y0, Z0 + DeckTopZ - 0.002 },
        { 1.0, 0.0, 0.0 },
        { 0.0, 0.0, 1.0 });
    std::string BazookaOuterKey = Rec.RevolveMeridian(
        BazookaRevPlane,
        {
            { 0.026, 0.000 },
            { 0.118, 0.000 },
            { 0.118, 0.022 },
            { 0.064, 0.036 },
            { 0.056, 0.036 },
            { 0.056, 0.420 },
            { 0.068, 0.432 },
            { 0.068, 0.468 },
            { 0.038, 0.468 },
            { 0.038, 0.030 },
            { 0.026, 0.030 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "DollyCarriage.BazookaOuterColumn");

    // Machine 6 hex-socket counterbores around the bazooka mounting flange!
    for (int Bolt = 0; Bolt < 6; ++Bolt)
    {
        const double Angle = TwoPiValue * double(Bolt) / 6.0;
        const OrthonormalBasis FlangeSpot = ConstructBasisXY({
            X0 + 0.092 * std::cos(Angle),
            Y0 + 0.092 * std::sin(Angle),
            Z0 + DeckTopZ + 0.020,
        });
        (void)Rec.MachineCompoundCutter(
            SketcherCompoundCutterCategory::Counterbore,
            BazookaOuterKey,
            FlangeSpot,
            0.009,
            0.007,
            0.005,
            0.012,
            0.0,
            "DollyCarriage.BazookaFlangeBolt");
    }
    Rec.LabelAndStyleBody(BazookaOuterKey, "BazookaOuterColumn", "GunmetalAnodized");

    // Telescopic Chrome Inner Riser + Top 100mm Bowl Crown Receiver (top at Z0 + 0.900 m!)
    std::string BazookaInnerKey = Rec.RevolveMeridian(
        BazookaRevPlane,
        {
            { 0.018, 0.450 },
            { 0.042, 0.450 },
            { 0.042, 0.672 },
            { 0.078, 0.692 },
            { 0.078, 0.718 },
            { 0.054, 0.718 },
            { 0.036, 0.684 },
            { 0.018, 0.684 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "DollyCarriage.BazookaTelescopicCrown");
    Rec.LabelAndStyleBody(BazookaInnerKey, "BazookaChromeRiser", "ClassAChrome");

    // Turned Brass Bazooka Clamp Ring & Star Knobs
    std::string BazookaCollarKey = Rec.RevolveMeridian(
        BazookaRevPlane,
        {
            { 0.054, 0.466 },
            { 0.074, 0.466 },
            { 0.074, 0.494 },
            { 0.054, 0.494 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "DollyCarriage.BazookaBrassCollar");
    Rec.LabelAndStyleBody(BazookaCollarKey, "BazookaLockingCollar", "TurnedBrass");

    // 4. Swept Rear Operator Push/Pull T-Bar Handle rising from rear (+Y) of deck!
    const OrthonormalBasis PushPlane = ConstructCustomBasis(
        { X0, Y0 + 0.380, Z0 + DeckTopZ - 0.004 },
        { 1.0, 0.0, 0.0 },
        { 0.0, 0.18, 0.9836 });
    std::string PushBarKey = Rec.SweepBentPipe(
        PushPlane,
        {
            { -0.210, 0.000 },
            { -0.210, 0.760 },
            { +0.210, 0.760 },
            { +0.210, 0.000 },
        },
        0.048,
        0.0135,
        FeatureCombination::Separate,
        {},
        "DollyCarriage.OperatorPushBar");
    Rec.LabelAndStyleBody(PushBarKey, "OperatorPushBar", "ClassAChrome");

    // Vulcanized rubber foam grip sleeve along top crossbar of push handle
    const Vector3 CrossbarCenter = Vector3{ X0, Y0 + 0.380, Z0 + DeckTopZ - 0.004 } +
                                   Normalize(Vector3{ 0.0, 0.18, 0.9836 }) * 0.760;
    const OrthonormalBasis GripRevPlane = ConstructCustomBasis(
        CrossbarCenter + Vector3{ -0.145, 0.0, 0.0 },
        { 0.0, 1.0, 0.0 },
        { 1.0, 0.0, 0.0 });
    std::string PushGripKey = Rec.RevolveMeridian(
        GripRevPlane,
        {
            { 0.013, 0.000 },
            { 0.019, 0.006 },
            { 0.019, 0.284 },
            { 0.013, 0.290 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "DollyCarriage.PushBarGripSleeve");
    Rec.LabelAndStyleBody(PushGripKey, "PushBarRubberGrip", "VulcanRubber");
}

//------------------------------------------------------------------------------------------------------------------------
//      6. ASSEMBLED TRACK CAMERA RIG (STRAIGHT + CURVED TRACK + ROLLING DOLLY + BAZOOKA + FLUID HEAD + CAMERA)
//------------------------------------------------------------------------------------------------------------------------

void ConstructAssembledTrackCameraRigImpl(EquipmentBuildRecorder& Rec)
{
    // Straight 2.40 m track section spanning Y in [0.000 m, +2.400 m] (centered at Y = +1.200 m)
    PopulateStraightDollyTrackSubassembly(Rec, { 0.0, +1.200, 0.0 });

    // Curved 45-degree car-reveal track section mating seamlessly at Y = 0.000 m and curving forward into -Y / +X!
    PopulateCurvedDollyTrackSubassembly(Rec, { 0.0, 0.000, 0.0 });

    // Rolling 4-bogie dolly carriage riding at Y = +0.550 m approaching the straight-to-curve transition!
    PopulateTrackDollyCarriageSubassembly(Rec, { 0.0, +0.550, 0.0 });

    // 100mm Bowl Fluid Head seated inside the Bazooka column crown at Z = 0.900 m (bridge plate top at Z = 1.040 m)
    PopulateFluidHeadSubassembly(Rec, { 0.0, +0.550, 0.900 });

    // Production Cinema Camera clamped flush atop the fluid-head dovetail bridge plate at Z = 1.040 m!
    PopulateCinemaCameraSubassembly(Rec, { 0.0, +0.550, 1.040 });
}

//------------------------------------------------------------------------------------------------------------------------
//                 7. BARN-DOOR HMI FRESNEL SPOTLIGHT (FINNED REVOLVED BARREL + STEPPED OPTIC + 4 LEAVES)
//------------------------------------------------------------------------------------------------------------------------

void ConstructBarnDoorFresnelImpl(EquipmentBuildRecorder& Rec)
{
    // Bottom 28mm junior mounting spigot base rests on Z = 0.000 m; optical axis at Z = 0.340 m aiming along -Y
    constexpr double ZOptic = 0.340;

    // 1. Revolved Cylindrical Lamp Housing with 5 Integral Radial Cooling Fins & Recessed Reflector Cavity!
    const OrthonormalBasis BarrelRevPlane = ConstructCustomBasis(
        { 0.0, +0.165, ZOptic },
        { 1.0, 0.0, 0.0 },
        { 0.0, -1.0, 0.0 });
    std::string BarrelKey = Rec.RevolveMeridian(
        BarrelRevPlane,
        {
            { 0.000, 0.000 },
            { 0.105, 0.000 },
            { 0.132, 0.022 },
            { 0.132, 0.044 },
            { 0.152, 0.044 },
            { 0.152, 0.060 },
            { 0.132, 0.060 },
            { 0.132, 0.082 },
            { 0.152, 0.082 },
            { 0.152, 0.098 },
            { 0.132, 0.098 },
            { 0.132, 0.120 },
            { 0.152, 0.120 },
            { 0.152, 0.136 },
            { 0.132, 0.136 },
            { 0.132, 0.158 },
            { 0.152, 0.158 },
            { 0.152, 0.174 },
            { 0.132, 0.174 },
            { 0.132, 0.196 },
            { 0.152, 0.196 },
            { 0.152, 0.212 },
            { 0.136, 0.212 },
            { 0.146, 0.228 },
            { 0.146, 0.310 },
            { 0.126, 0.310 },
            { 0.126, 0.258 },
            { 0.000, 0.258 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "Fresnel.FinnedRevolvedBarrel");

    // Union rear HMI igniter ballast box + side trunnion mounting bosses
    (void)Rec.ExtrudeCenteredRect(
        ConstructBasisXZ({ 0.0, +0.235, ZOptic }),
        0.0,
        0.0,
        0.136,
        0.148,
        0.012,
        SketchCornerShape::Fillet,
        0.082,
        FeatureCombination::Union,
        BarrelKey,
        "Fresnel.RearIgniterBox");
    (void)Rec.ExtrudeCircle(
        ConstructBasisYZ({ -0.172, +0.015, ZOptic }),
        0.0,
        0.0,
        0.026,
        0.344,
        FeatureCombination::Union,
        BarrelKey,
        "Fresnel.TrunnionAxleBosses");
    Rec.LabelAndStyleBody(BarrelKey, "FinnedFresnelHousing", "GunmetalAnodized");

    // 2. Single-Piece Revolved Concentric Stepped Sawtooth Glass Fresnel Lens!
    std::string FresnelOpticKey = Rec.RevolveMeridian(
        BarrelRevPlane,
        {
            { 0.000, 0.260 },
            { 0.124, 0.260 },
            { 0.124, 0.284 },
            { 0.102, 0.274 },
            { 0.102, 0.286 },
            { 0.074, 0.275 },
            { 0.074, 0.288 },
            { 0.044, 0.276 },
            { 0.044, 0.290 },
            { 0.000, 0.294 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "Fresnel.SteppedConcentricOptic");
    Rec.LabelAndStyleBody(FresnelOpticKey, "SteppedFresnelLens", "Ceramic");

    // 3. Rotating Barn-Door Accessory Ring + 4 Lofted Flared Trapezoidal Barn-Door Leaves!
    std::string BarnRingKey = Rec.RevolveMeridian(
        BarrelRevPlane,
        {
            { 0.128, 0.304 },
            { 0.158, 0.304 },
            { 0.158, 0.326 },
            { 0.128, 0.326 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "Fresnel.BarnDoorAccessoryRing");
    Rec.LabelAndStyleBody(BarnRingKey, "BarnDoorAccessoryRing", "CarbonFibre");

    // Four flared trapezoidal barn-door leaves at 0°, 90°, 180°, 270° around -Y optical axis (exact planar trapezoidal plates!)
    for (int LeafIdx = 0; LeafIdx < 4; ++LeafIdx)
    {
        const double RollAngle  = double(LeafIdx) * HalfPi;
        const bool   WideLeaf   = (LeafIdx % 2 == 0);
        const Vector3 RadOut    { std::sin(RollAngle), 0.0, std::cos(RollAngle) };
        const Vector3 HingeAxis { std::cos(RollAngle), 0.0, -std::sin(RollAngle) };
        const double FlareRad   = 34.0 * DegToRad;
        const Vector3 LeafFwd   = Normalize(Vector3{ 0.0, -1.0, 0.0 } * std::cos(FlareRad) + RadOut * std::sin(FlareRad));

        const Vector3 HingeOrigin = RadOut * 0.146 + Vector3{ 0.0, -0.154, ZOptic };
        const OrthonormalBasis LeafPlane = ConstructCustomBasis(HingeOrigin, HingeAxis, LeafFwd);
        const double BaseHalfW  = WideLeaf ? 0.094 : 0.078;
        const double TipHalfW   = WideLeaf ? 0.155 : 0.119;
        const double LeafLen    = WideLeaf ? 0.195 : 0.165;

        std::string LeafKey = Rec.ExtrudeClosedPolyline(
            LeafPlane,
            {
                { -BaseHalfW, 0.000 },
                { +BaseHalfW, 0.000 },
                { +TipHalfW,  LeafLen },
                { -TipHalfW,  LeafLen },
            },
            0.008,
            SketchCornerShape::Fillet,
            0.005,
            FeatureCombination::Separate,
            {},
            "Fresnel.BarnLeafTrapezoid");
        Rec.LabelAndStyleBody(LeafKey, "BarnDoorLeaf" + std::to_string(LeafIdx + 1), "CarbonFibre");
    }

    // 4. Swept Tubular Stirrup U-Yoke + 28mm Junior Spigot (spigot base flush on Z = 0.000 m!) + Brass Rosette Knobs
    const OrthonormalBasis YokePlane = ConstructCustomBasis(
        { 0.0, +0.015, 0.095 },
        { 1.0, 0.0, 0.0 },
        { 0.0, 0.0, 1.0 });
    std::string YokeKey = Rec.SweepBentPipe(
        YokePlane,
        {
            { -0.186, ZOptic - 0.095 + 0.022 },
            { -0.186, 0.000 },
            { +0.186, 0.000 },
            { +0.186, ZOptic - 0.095 + 0.022 },
        },
        0.042,
        0.013,
        FeatureCombination::Separate,
        {},
        "Fresnel.StirrupYokePipe");

    // Union bottom 28mm Junior Mounting Spigot (Z = 0.000 .. 0.105 m) into yoke base!
    const OrthonormalBasis SpigotPlane = ConstructCustomBasis(
        { 0.0, +0.015, 0.000 },
        { 1.0, 0.0, 0.0 },
        { 0.0, 0.0, 1.0 });
    (void)Rec.RevolveMeridian(
        SpigotPlane,
        {
            { 0.000, 0.000 },
            { 0.014, 0.000 },
            { 0.014, 0.056 },
            { 0.028, 0.056 },
            { 0.028, 0.104 },
            { 0.000, 0.104 },
        },
        TwoPiValue,
        FeatureCombination::Union,
        YokeKey,
        "Fresnel.JuniorReceiverSpigot");
    Rec.LabelAndStyleBody(YokeKey, "StirrupYokeBracket", "CncAluminium");

    // Brass Rosette Tilt-Lock Knobs on left & right yoke trunnions
    for (int Side = 0; Side < 2; ++Side)
    {
        const double SignX = (Side == 0 ? -1.0 : +1.0);
        const OrthonormalBasis KnobPlane = ConstructCustomBasis(
            { SignX * 0.196, +0.015, ZOptic },
            { 0.0, 1.0, 0.0 },
            { SignX, 0.0, 0.0 });
        std::string KnobKey = Rec.RevolveMeridian(
            KnobPlane,
            {
                { 0.000, 0.000 },
                { 0.032, 0.000 },
                { 0.032, 0.014 },
                { 0.018, 0.020 },
                { 0.024, 0.032 },
                { 0.000, 0.032 },
            },
            TwoPiValue,
            FeatureCombination::Separate,
            {},
            "Fresnel.BrassTiltLockKnob");
        Rec.LabelAndStyleBody(KnobKey, Side == 0 ? "LeftTiltLockKnob" : "RightTiltLockKnob", "TurnedBrass");
    }
}

//------------------------------------------------------------------------------------------------------------------------
//        8. WHEELED JUNIOR ROLLER LIGHT STAND (FOLDING BASE + CASTERS + 3 RISERS + CLAMP DMX BALLAST, Z = 1.860 M)
//------------------------------------------------------------------------------------------------------------------------

void ConstructWheeledLightStandImpl(EquipmentBuildRecorder& Rec)
{
    // Caster wheels touch Z = 0.000 m; top 28mm junior receiver collar sits at Z = 1.860 m!
    constexpr double BaseHubZ = 0.240;
    constexpr double TopZ     = 1.860;

    // 1. Stepped Concentric Telescopic Riser Column + Die-Cast Locking Collars (Z = 0.110 m .. 1.860 m)
    const OrthonormalBasis ColRevPlane = ConstructCustomBasis(
        { 0.0, 0.0, 0.0 },
        { 1.0, 0.0, 0.0 },
        { 0.0, 0.0, 1.0 });
    std::string MainColumnKey = Rec.RevolveMeridian(
        ColRevPlane,
        {
            { 0.000, 0.110 },
            { 0.026, 0.110 },
            { 0.026, 0.880 },
            { 0.034, 0.880 },
            { 0.034, 0.935 },
            { 0.022, 0.935 },
            { 0.022, 1.410 },
            { 0.030, 1.410 },
            { 0.030, 1.460 },
            { 0.018, 1.460 },
            { 0.018, 1.815 },
            { 0.028, 1.815 },
            { 0.028, TopZ },
            { 0.0145, TopZ },
            { 0.0145, TopZ - 0.052 },
            { 0.000, TopZ - 0.052 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "LightStand.TelescopicRiserColumn");
    Rec.LabelAndStyleBody(MainColumnKey, "TelescopicRiserColumn", "ClassAChrome");

    // 2. Folding 3-Leg Roller Base + Diagonal Braces (fused into rigid dark-anodized base structure)
    std::string BaseLegsKey = Rec.RevolveMeridian(
        ColRevPlane,
        {
            { 0.025, BaseHubZ - 0.035 },
            { 0.046, BaseHubZ - 0.035 },
            { 0.046, BaseHubZ + 0.035 },
            { 0.025, BaseHubZ + 0.035 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "LightStand.SlidingSpiderCollar");

    for (int LegIdx = 0; LegIdx < 3; ++LegIdx)
    {
        const double Azimuth = HalfPi + double(LegIdx) * (TwoPiValue / 3.0);
        const Vector3 RadDir { std::cos(Azimuth), std::sin(Azimuth), 0.0 };
        const Vector3 TanDir { -std::sin(Azimuth), std::cos(Azimuth), 0.0 };

        // Sloped square leg tube from (R = 0.036, Z = BaseHubZ) down to caster fork post at (R = 0.460, Z = 0.092)
        const Vector3 LegStart = RadDir * 0.034 + Vector3{ 0.0, 0.0, BaseHubZ };
        const Vector3 LegEnd   = RadDir * 0.460 + Vector3{ 0.0, 0.0, 0.096 };
        const Vector3 LegVec   = LegEnd - LegStart;
        const double  LegLen   = Length(LegVec);
        const Vector3 LegAxis  = Normalize(LegVec);
        const Vector3 LegPerp  = Normalize(Cross(LegAxis, TanDir));

        const OrthonormalBasis LegPlane = ConstructCustomBasis(LegStart, TanDir, LegPerp);
        (void)Rec.ExtrudeCenteredRect(
            LegPlane,
            0.0,
            0.0,
            0.028,
            0.028,
            0.004,
            SketchCornerShape::Fillet,
            LegLen,
            FeatureCombination::Union,
            BaseLegsKey,
            "LightStand.FoldingSquareLeg");

        // Vertical caster kingpin boss at end of leg (Z = 0.052 .. 0.118)
        (void)Rec.ExtrudeCircle(
            ConstructBasisXY({ LegEnd.X, LegEnd.Y, 0.052 }),
            0.0,
            0.0,
            0.022,
            0.064,
            FeatureCombination::Union,
            BaseLegsKey,
            "LightStand.CasterKingpinSocket");

        // Lower horizontal spreader strut from bottom collar (Z = 0.132) out to mid-leg!
        const Vector3 BraceStart = RadDir * 0.022 + Vector3{ 0.0, 0.0, 0.132 };
        const Vector3 BraceEnd   = LegStart + LegAxis * (0.56 * LegLen);
        const Vector3 BraceVec   = BraceEnd - BraceStart;
        const OrthonormalBasis BracePlane = ConstructCustomBasis(
            BraceStart,
            TanDir,
            Normalize(Cross(Normalize(BraceVec), TanDir)));
        (void)Rec.ExtrudeCircle(
            BracePlane,
            0.0,
            0.0,
            0.009,
            Length(BraceVec),
            FeatureCombination::Union,
            BaseLegsKey,
            "LightStand.SpreaderBraceStrut");

        // Swivel Caster Fork + Revolved Ø72mm Locking Polyurethane Wheel touching Z = 0.000 m!
        const Vector3 WheelCenter { LegEnd.X + TanDir.X * 0.014, LegEnd.Y + TanDir.Y * 0.014, 0.036 };
        const OrthonormalBasis WheelPlane = ConstructCustomBasis(
            WheelCenter,
            TanDir,
            RadDir); // Revolve axis = RadDir (horizontal axle), so wheel rolls tangentially and bottom touches Z = 0.000 m!
        std::string CasterWheelKey = Rec.RevolveMeridian(
            WheelPlane,
            {
                { 0.000, -0.014 },
                { 0.036, -0.014 },
                { 0.036, +0.014 },
                { 0.000, +0.014 },
            },
            TwoPiValue,
            FeatureCombination::Separate,
            {},
            "LightStand.LockingCasterWheel");
        Rec.LabelAndStyleBody(CasterWheelKey, "LockingCasterWheel" + std::to_string(LegIdx + 1), "VulcanRubber");
    }
    Rec.LabelAndStyleBody(BaseLegsKey, "FoldingRollerLegBase", "GunmetalAnodized");

    // 3. Turned Brass T-Handle Riser Clamp Screws
    for (int ClampIdx = 0; ClampIdx < 3; ++ClampIdx)
    {
        const double ClampZ = (ClampIdx == 0) ? 0.908 : (ClampIdx == 1 ? 1.435 : 1.838);
        const OrthonormalBasis ScrewPlane = ConstructCustomBasis(
            { 0.026, 0.0, ClampZ },
            { 0.0, 1.0, 0.0 },
            { 1.0, 0.0, 0.0 });
        std::string ScrewKey = Rec.RevolveMeridian(
            ScrewPlane,
            {
                { 0.000, 0.000 },
                { 0.007, 0.000 },
                { 0.007, 0.024 },
                { 0.020, 0.028 },
                { 0.020, 0.038 },
                { 0.000, 0.038 },
            },
            TwoPiValue,
            FeatureCombination::Separate,
            {},
            "LightStand.BrassClampKnob");
        Rec.LabelAndStyleBody(ScrewKey, "RiserClampKnob" + std::to_string(ClampIdx + 1), "TurnedBrass");
    }

    // 4. Clamp-On Commercial DMX Ballast Power Supply + Recessed OLED Status Screen (Z = 0.440 .. 0.720 m)
    std::string BallastKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, +0.072, 0.440 }),
        0.0,
        0.0,
        0.148,
        0.112,
        0.014,
        SketchCornerShape::Fillet,
        0.268,
        FeatureCombination::Separate,
        {},
        "LightStand.DmxBallastPack");
    // Subtract cooling heatsink fins on back (+Y) of DMX ballast
    for (int Fin = 0; Fin < 4; ++Fin)
    {
        const double FinX = -0.045 + double(Fin) * 0.030;
        (void)Rec.ExtrudeSlot(
            ConstructBasisXZ({ FinX, +0.132, 0.574 }),
            { 0.0, -0.088 },
            { 0.0, +0.088 },
            0.005,
            0.012,
            FeatureCombination::Difference,
            BallastKey,
            "LightStand.BallastCoolingGroove");
    }
    Rec.LabelAndStyleBody(BallastKey, "DmxPowerBallast", "SatinPlastic");

    std::string BallastScreenKey = Rec.ExtrudeCenteredRect(
        ConstructBasisYZ({ +0.073, +0.072, 0.615 }),
        0.0,
        0.0,
        0.064,
        0.044,
        0.004,
        SketchCornerShape::Fillet,
        0.004,
        FeatureCombination::Separate,
        {},
        "LightStand.BallastOledScreen");
    Rec.LabelAndStyleBody(BallastScreenKey, "BallastStatusDisplay", "CarFlakeBlue");
}

//------------------------------------------------------------------------------------------------------------------------
//            9. OVERHEAD SILK SOFTBOX BANK (7.2 M X 4.0 M TRUSS + HOLLOW PYRAMID SKIRT + RECESSED DIFFUSER)
//------------------------------------------------------------------------------------------------------------------------

void ConstructOverheadSoftboxBankImpl(EquipmentBuildRecorder& Rec)
{
    // Centered around Z = 0.000 m matching Lobby 1 overhead softbox rig convention:
    // Lower aperture rim at Z = -0.220 m (7.20 m X x 4.00 m Y), upper truss spine at Z = +0.260 m!
    constexpr double ApertureW = 7.200;
    constexpr double ApertureD = 4.000;
    constexpr double UpperW    = 6.440;
    constexpr double UpperD    = 3.360;
    constexpr double LowerZ    = -0.220;
    constexpr double SkirtTopZ = +0.200;

    // 1. Hollow Tapered 4-Sided Softbox Pyramid Skirt via coplanar-free analytical XZ x YZ tapered frustum Intersection!
    std::string SkirtKey = Rec.ExtrudeClosedPolyline(
        ConstructBasisXZ({ 0.0, 0.5 * ApertureD + 0.120, 0.0 }),
        {
            { -0.5 * ApertureW, LowerZ },
            { +0.5 * ApertureW, LowerZ },
            { +0.5 * UpperW,    SkirtTopZ },
            { -0.5 * UpperW,    SkirtTopZ },
        },
        0.0,
        SketchCornerShape::Fillet,
        ApertureD + 0.240,
        FeatureCombination::Separate,
        {},
        "OverheadSoftbox.OuterTaperXZ");
    (void)Rec.ExtrudeClosedPolyline(
        ConstructBasisYZ({ -0.5 * ApertureW - 0.120, 0.0, 0.0 }),
        {
            { -0.5 * ApertureD - 0.025, LowerZ - 0.032 },
            { +0.5 * ApertureD + 0.025, LowerZ - 0.032 },
            { +0.5 * UpperD - 0.025,    SkirtTopZ + 0.032 },
            { -0.5 * UpperD + 0.025,    SkirtTopZ + 0.032 },
        },
        0.0,
        SketchCornerShape::Fillet,
        ApertureW + 0.240,
        FeatureCombination::Intersection,
        SkirtKey,
        "OverheadSoftbox.OuterTaperYZ");

    std::string SkirtCavityKey = Rec.ExtrudeClosedPolyline(
        ConstructBasisXZ({ 0.0, 0.5 * ApertureD + 0.060, 0.0 }),
        {
            { -0.5 * (ApertureW - 0.090), LowerZ - 0.020 },
            { +0.5 * (ApertureW - 0.090), LowerZ - 0.020 },
            { +0.5 * (UpperW - 0.090),    SkirtTopZ - 0.032 },
            { -0.5 * (UpperW - 0.090),    SkirtTopZ - 0.032 },
        },
        0.0,
        SketchCornerShape::Fillet,
        ApertureD + 0.120,
        FeatureCombination::Separate,
        {},
        "OverheadSoftbox.InnerTaperXZ");
    (void)Rec.ExtrudeClosedPolyline(
        ConstructBasisYZ({ -0.5 * ApertureW - 0.060, 0.0, 0.0 }),
        {
            { -0.5 * (ApertureD - 0.090) - 0.025, LowerZ - 0.050 },
            { +0.5 * (ApertureD - 0.090) + 0.025, LowerZ - 0.050 },
            { +0.5 * (UpperD - 0.090) - 0.025,    SkirtTopZ - 0.002 },
            { -0.5 * (UpperD - 0.090) + 0.025,    SkirtTopZ - 0.002 },
        },
        0.0,
        SketchCornerShape::Fillet,
        ApertureW + 0.120,
        FeatureCombination::Intersection,
        SkirtCavityKey,
        "OverheadSoftbox.InnerTaperYZ");
    (void)Rec.RecordOutcome(
        CombineSketcherBodies(Rec.Document, SkirtKey, { SkirtCavityKey }, FeatureCombination::Difference),
        "OverheadSoftbox.HollowSkirtDifference");
    Rec.LabelAndStyleBody(SkirtKey, "TaperedSoftboxSkirt", "CarbonFibre");

    // 2. Recessed Tensioned Silk Diffuser Panel set 38 mm inside the lower lip!
    std::string SilkKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, 0.0, LowerZ + 0.032 }),
        0.0,
        0.0,
        ApertureW - 0.096,
        ApertureD - 0.096,
        0.036,
        SketchCornerShape::Fillet,
        0.016,
        FeatureCombination::Separate,
        {},
        "OverheadSoftbox.RecessedSilkDiffuser");
    Rec.LabelAndStyleBody(SilkKey, "RecessedSilkDiffuser", "Ceramic");

    // 3. Structural Perimeter Aluminum Truss Grid + Lightening Cutouts atop SkirtTopZ (Z = +0.194 .. +0.310 m)
    std::string TrussKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, 0.0, SkirtTopZ - 0.006 }),
        0.0,
        0.0,
        UpperW + 0.120,
        UpperD + 0.120,
        0.040,
        SketchCornerShape::Chamfer,
        0.116,
        FeatureCombination::Separate,
        {},
        "OverheadSoftbox.TrussOuterSlab");
    // Subtract 6 structural truss bay openings (2 rows x 3 columns) leaving perimeter beams + longitudinal spine + 2 cross-ribs!
    for (int Row = 0; Row < 2; ++Row)
    {
        const double BayY = (Row == 0 ? -0.820 : +0.820);
        for (int Col = 0; Col < 3; ++Col)
        {
            const double BayX = -2.040 + double(Col) * 2.040;
            (void)Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ BayX, BayY, SkirtTopZ - 0.012 }),
                0.0,
                0.0,
                1.860,
                1.440,
                0.045,
                SketchCornerShape::Fillet,
                0.130,
                FeatureCombination::Difference,
                TrussKey,
                "OverheadSoftbox.TrussBayOpening");
        }
    }
    Rec.LabelAndStyleBody(TrussKey, "OverheadAluminumTruss", "CncAluminium");

    // 4. Six Chromed Ceiling Suspension Drop Rods + Clevis Shackles + Twin Top DMX Driver Packs
    for (const double RodX : { -2.850, 0.000, +2.850 })
    {
        for (const double RodY : { -1.560, +1.560 })
        {
            std::string DropRodKey = Rec.ExtrudeCircle(
                ConstructBasisXY({ RodX, RodY, SkirtTopZ + 0.095 }),
                0.0,
                0.0,
                0.022,
                0.880,
                FeatureCombination::Separate,
                {},
                "OverheadSoftbox.SuspensionDropRod");
            Rec.LabelAndStyleBody(DropRodKey, "SuspensionDropRod", "ClassAChrome");
        }
    }

    for (const double PackX : { -1.450, +1.450 })
    {
        std::string DriverKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ PackX, 0.0, SkirtTopZ + 0.106 }),
            0.0,
            0.0,
            0.460,
            0.280,
            0.020,
            SketchCornerShape::Fillet,
            0.145,
            FeatureCombination::Separate,
            {},
            "OverheadSoftbox.TopDmxDriver");
        Rec.LabelAndStyleBody(DriverKey, PackX < 0.0 ? "PortDmxDriverPack" : "StarboardDmxDriverPack", "SatinPlastic");
    }
}

//------------------------------------------------------------------------------------------------------------------------
//           10. OCTABANK COMMERCIAL STROBE (MONOLIGHT + SPEEDRING + HOLLOW 8-SIDED LOFTED CANOPY + DIFFUSER)
//------------------------------------------------------------------------------------------------------------------------

void ConstructOctabankStrobeImpl(EquipmentBuildRecorder& Rec)
{
    // Bottom 28mm junior mounting spigot base on Z = 0.000 m; optical axis at Z = 0.560 m aiming along -Y
    constexpr double ZOptic = 0.560;

    // 1. Louvered Monolight Strobe Head + Rear Grab Handle + Bowens Speedring
    const OrthonormalBasis StrobeRevPlane = ConstructCustomBasis(
        { 0.0, +0.310, ZOptic },
        { 1.0, 0.0, 0.0 },
        { 0.0, -1.0, 0.0 });
    std::string StrobeKey = Rec.RevolveMeridian(
        StrobeRevPlane,
        {
            { 0.000, 0.000 },
            { 0.072, 0.000 },
            { 0.088, 0.024 },
            { 0.088, 0.230 },
            { 0.104, 0.246 },
            { 0.104, 0.278 },
            { 0.000, 0.278 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "Octabank.MonolightHousing");

    // Subtract side cooling louver slots from monolight barrel
    for (int SlotIdx = 0; SlotIdx < 4; ++SlotIdx)
    {
        const double SlotY = +0.240 - double(SlotIdx) * 0.036;
        (void)Rec.ExtrudeSlot(
            ConstructBasisYZ({ -0.094, SlotY, ZOptic }),
            { 0.0, -0.036 },
            { 0.0, +0.036 },
            0.005,
            0.188,
            FeatureCombination::Difference,
            StrobeKey,
            "Octabank.MonolightLouverSlot");
    }
    Rec.LabelAndStyleBody(StrobeKey, "MonolightStrobeHead", "GunmetalAnodized");

    // Rear piped carry handle on monolight
    const OrthonormalBasis RearHandlePlane = ConstructCustomBasis(
        { 0.0, +0.306, ZOptic },
        { 0.0, 0.0, 1.0 },
        { 0.0, 1.0, 0.0 });
    std::string GrabHandleKey = Rec.SweepBentPipe(
        RearHandlePlane,
        {
            { -0.048, 0.000 },
            { -0.048, 0.068 },
            { +0.048, 0.068 },
            { +0.048, 0.000 },
        },
        0.018,
        0.008,
        FeatureCombination::Separate,
        {},
        "Octabank.MonolightGrabHandle");
    Rec.LabelAndStyleBody(GrabHandleKey, "MonolightGrabHandle", "ClassAChrome");

    // 2. Genuine Hollow 8-Sided Octagonal Modifier Canopy: 8-sided prism intersected with revolved parabolic bell,
    //    hollowed via revolved inner reflector cavity!
    const double OctPhase = PiValue / 8.0;
    std::string CanopyKey = Rec.ExtrudeRegularPolygon(
        ConstructBasisXZ({ 0.0, +0.042, ZOptic }),
        0.0,
        0.0,
        0.525,
        8,
        OctPhase,
        0.0,
        0.480,
        FeatureCombination::Separate,
        {},
        "Octabank.OctagonalPrismEnvelope");
    const OrthonormalBasis CanopyRevPlane = ConstructCustomBasis(
        { 0.0, +0.038, ZOptic },
        { 1.0, 0.0, 0.0 },
        { 0.0, -1.0, 0.0 });
    (void)Rec.RevolveMeridian(
        CanopyRevPlane,
        {
            { 0.000, -0.008 },
            { 0.116, -0.008 },
            { 0.388, +0.225 },
            { 0.545, +0.475 },
            { 0.000, +0.475 },
        },
        TwoPiValue,
        FeatureCombination::Intersection,
        CanopyKey,
        "Octabank.BellTaperIntersection");
    (void)Rec.RevolveMeridian(
        CanopyRevPlane,
        {
            { 0.000, +0.022 },
            { 0.098, +0.022 },
            { 0.364, +0.225 },
            { 0.482, +0.488 },
            { 0.000, +0.488 },
        },
        TwoPiValue,
        FeatureCombination::Difference,
        CanopyKey,
        "Octabank.InnerReflectorCavity");
    Rec.LabelAndStyleBody(CanopyKey, "OctabankModifierCanopy", "CarbonFibre");

    // 3. Recessed 8-Sided Front Silk Diffuser Baffle set inside the octagonal front lip!
    std::string OctaSilkKey = Rec.ExtrudeRegularPolygon(
        ConstructBasisXZ({ 0.0, -0.392, ZOptic }),
        0.0,
        0.0,
        0.442,
        8,
        OctPhase,
        0.0,
        0.014,
        FeatureCombination::Separate,
        {},
        "Octabank.FrontSilkDiffuser");
    Rec.LabelAndStyleBody(OctaSilkKey, "OctabankSilkDiffuser", "Ceramic");

    // 4. Ratcheting Tilt Bracket + Junior Mounting Spigot down to Z = 0.000 m!
    const OrthonormalBasis MountRevPlane = ConstructCustomBasis(
        { 0.0, +0.145, 0.000 },
        { 1.0, 0.0, 0.0 },
        { 0.0, 0.0, 1.0 });
    std::string TiltMountKey = Rec.RevolveMeridian(
        MountRevPlane,
        {
            { 0.000, 0.000 },
            { 0.014, 0.000 },
            { 0.014, 0.056 },
            { 0.036, 0.056 },
            { 0.036, 0.142 },
            { 0.000, 0.142 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "Octabank.JuniorSpigotBase");
    // Union vertical tilt arm strictly nested inside R = 0.036 collar top face (diagonal 0.023 < 0.036 -> zero wall tangency!)
    (void)Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, +0.145, 0.126 }),
        0.0,
        0.0,
        0.034,
        0.034,
        0.006,
        SketchCornerShape::Fillet,
        ZOptic - 0.195,
        FeatureCombination::Union,
        TiltMountKey,
        "Octabank.TiltRiserArm");
    Rec.LabelAndStyleBody(TiltMountKey, "SwivelTiltMount", "CncAluminium");

    // Brass ratcheting tilt lever knob
    const OrthonormalBasis LeverPlane = ConstructCustomBasis(
        { +0.020, +0.145, 0.285 },
        { 0.0, 1.0, 0.0 },
        { 1.0, 0.0, 0.0 });
    std::string LeverKey = Rec.RevolveMeridian(
        LeverPlane,
        {
            { 0.000, 0.000 },
            { 0.026, 0.000 },
            { 0.026, 0.014 },
            { 0.014, 0.018 },
            { 0.014, 0.042 },
            { 0.000, 0.042 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "Octabank.BrassRatchetKnob");
    Rec.LabelAndStyleBody(LeverKey, "RatchetLockKnob", "TurnedBrass");
}

//------------------------------------------------------------------------------------------------------------------------
//             11. RGBWW LED RIM PANEL (HEATSINK CNC CHASSIS + OPAL DIFFUSER + LOUVER BEZEL + PIPED YOKE)
//------------------------------------------------------------------------------------------------------------------------

void ConstructLedRimPanelImpl(EquipmentBuildRecorder& Rec)
{
    // Spigot base at Z = 0.000 m; panel center at Z = 0.480 m aiming along -Y (1.08 m wide x 0.64 m tall)
    constexpr double ZCenter = 0.480;
    constexpr double PanelW  = 1.080;
    constexpr double PanelH  = 0.640;

    // 1. CNC Aluminum Panel Chassis: rounded rectangle with recessed front diffuser pocket + 9 rear heatsink channels!
    std::string ChassisKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXZ({ 0.0, +0.058, ZCenter }),
        0.0,
        0.0,
        PanelW,
        PanelH,
        0.028,
        SketchCornerShape::Fillet,
        0.116,
        FeatureCombination::Separate,
        {},
        "LedPanel.CncChassisSlab");

    // Subtract front diffuser recess pocket (-Y side, starting at Y = -0.062 extruding -0.028 inward? Wait: ConstructBasisXZ ZAxis = -Y!
    // So Origin Y = +0.058 extruded +0.116 along -Y spans Y in [-0.058, +0.058]!)
    // Cut front cavity from Y = -0.062 back toward +Y (Distance = -0.028 along ZAxis = -Y -> moves +0.028 in +Y!)
    (void)Rec.ExtrudeCenteredRect(
        ConstructBasisXZ({ 0.0, -0.062, ZCenter }),
        0.0,
        0.0,
        PanelW - 0.068,
        PanelH - 0.068,
        0.014,
        SketchCornerShape::Fillet,
        -0.032,
        FeatureCombination::Difference,
        ChassisKey,
        "LedPanel.FrontDiffuserCavity");

    // Subtract 9 vertical rear heatsink cooling channels on back face (Y = +0.062 extruded +0.030 along -Y -> cuts to Y = +0.032!)
    for (int FinIdx = 0; FinIdx < 9; ++FinIdx)
    {
        const double FinX = -0.380 + double(FinIdx) * 0.095;
        (void)Rec.ExtrudeSlot(
            ConstructBasisXZ({ FinX, +0.062, ZCenter }),
            { 0.0, -0.245 },
            { 0.0, +0.245 },
            0.018,
            0.030,
            FeatureCombination::Difference,
            ChassisKey,
            "LedPanel.RearHeatsinkChannel");
    }
    Rec.LabelAndStyleBody(ChassisKey, "HeatsinkPanelChassis", "GunmetalAnodized");

    // 2. Opal RGBWW Diffuser Face seated inside the front cavity
    std::string DiffuserKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXZ({ 0.0, -0.032, ZCenter }),
        0.0,
        0.0,
        PanelW - 0.072,
        PanelH - 0.072,
        0.012,
        SketchCornerShape::Fillet,
        0.014,
        FeatureCombination::Separate,
        {},
        "LedPanel.OpalDiffuserSlab");
    Rec.LabelAndStyleBody(DiffuserKey, "RgbwwOpalDiffuser", "Ceramic");

    // 3. Snap-On 6-Cell Honeycomb Eggcrate Louver Bezel across front aperture!
    std::string LouverKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXZ({ 0.0, -0.050, ZCenter }),
        0.0,
        0.0,
        PanelW - 0.036,
        PanelH - 0.036,
        0.018,
        SketchCornerShape::Fillet,
        0.028,
        FeatureCombination::Separate,
        {},
        "LedPanel.LouverGridFrame");
    for (int Row = 0; Row < 2; ++Row)
    {
        const double CellZ = (Row == 0 ? -0.136 : +0.136);
        for (int Col = 0; Col < 3; ++Col)
        {
            const double CellX = -0.322 + double(Col) * 0.322;
            (void)Rec.ExtrudeCenteredRect(
                ConstructBasisXZ({ CellX, -0.046, ZCenter + CellZ }),
                0.0,
                0.0,
                0.288,
                0.242,
                0.010,
                SketchCornerShape::Fillet,
                0.038,
                FeatureCombination::Difference,
                LouverKey,
                "LedPanel.LouverCellOpening");
        }
    }
    Rec.LabelAndStyleBody(LouverKey, "EggcrateLouverBezel", "CarbonFibre");

    // 4. Swept Tubular Aluminum Stirrup U-Yoke + Junior Spigot on Z = 0.000 m + Brass Locks + Yoke DMX Controller
    const OrthonormalBasis YokePlane = ConstructCustomBasis(
        { 0.0, 0.0, 0.105 },
        { 1.0, 0.0, 0.0 },
        { 0.0, 0.0, 1.0 });
    std::string YokeKey = Rec.SweepBentPipe(
        YokePlane,
        {
            { -0.585, ZCenter - 0.105 + 0.024 },
            { -0.585, 0.000 },
            { +0.585, 0.000 },
            { +0.585, ZCenter - 0.105 + 0.024 },
        },
        0.055,
        0.015,
        FeatureCombination::Separate,
        {},
        "LedPanel.TubularStirrupYoke");

    const OrthonormalBasis SpigotPlane = ConstructCustomBasis(
        { 0.0, 0.0, 0.000 },
        { 1.0, 0.0, 0.0 },
        { 0.0, 0.0, 1.0 });
    (void)Rec.RevolveMeridian(
        SpigotPlane,
        {
            { 0.000, 0.000 },
            { 0.014, 0.000 },
            { 0.014, 0.056 },
            { 0.028, 0.056 },
            { 0.028, 0.114 },
            { 0.000, 0.114 },
        },
        TwoPiValue,
        FeatureCombination::Union,
        YokeKey,
        "LedPanel.JuniorSpigot");
    Rec.LabelAndStyleBody(YokeKey, "PanelStirrupYoke", "CncAluminium");

    for (int Side = 0; Side < 2; ++Side)
    {
        const double SignX = (Side == 0 ? -1.0 : +1.0);
        const OrthonormalBasis KnobPlane = ConstructCustomBasis(
            { SignX * 0.595, 0.0, ZCenter },
            { 0.0, 1.0, 0.0 },
            { SignX, 0.0, 0.0 });
        std::string KnobKey = Rec.RevolveMeridian(
            KnobPlane,
            {
                { 0.000, 0.000 },
                { 0.036, 0.000 },
                { 0.036, 0.016 },
                { 0.020, 0.022 },
                { 0.026, 0.036 },
                { 0.000, 0.036 },
            },
            TwoPiValue,
            FeatureCombination::Separate,
            {},
            "LedPanel.BrassYokeKnob");
        Rec.LabelAndStyleBody(KnobKey, Side == 0 ? "LeftYokeRosetteKnob" : "RightYokeRosetteKnob", "TurnedBrass");
    }

    // Yoke-mounted DMX Controller Box on lower right arm
    std::string DmxBoxKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ +0.265, +0.032, 0.088 }),
        0.0,
        0.0,
        0.168,
        0.084,
        0.012,
        SketchCornerShape::Fillet,
        0.072,
        FeatureCombination::Separate,
        {},
        "LedPanel.YokeDmxController");
    Rec.LabelAndStyleBody(DmxBoxKey, "DmxControllerModule", "SatinPlastic");
}

//------------------------------------------------------------------------------------------------------------------------
//      12. PARABOLIC SILVER BOUNCE UMBRELLA (HOLLOW 16-FACET DEEP LOFTED CANOPY + CENTER SHAFT + INWARD STROBE)
//------------------------------------------------------------------------------------------------------------------------

void ConstructParabolicUmbrellaImpl(EquipmentBuildRecorder& Rec)
{
    // Spigot base at Z = 0.000 m; parabolic optical axis at Z = 0.780 m aiming reflected bounce beam along -Y!
    constexpr double ZOptic = 0.780;
    const double HexPhase   = PiValue / 16.0;

    // 1. Hollow 16-Faceted Deep Parabolic Canopy: 16-sided polygonal prism intersected with 3-zone revolved outer parabola,
    //    hollowed via revolved inner silver parabolic dish!
    std::string CanopyKey = Rec.ExtrudeRegularPolygon(
        ConstructBasisXZ({ 0.0, +0.345, ZOptic }),
        0.0,
        0.0,
        0.735,
        16,
        HexPhase,
        0.0,
        0.560,
        FeatureCombination::Separate,
        {},
        "Parabolic.HexadecagonalEnvelope");
    const OrthonormalBasis ParaRevPlane = ConstructCustomBasis(
        { 0.0, +0.340, ZOptic },
        { 1.0, 0.0, 0.0 },
        { 0.0, -1.0, 0.0 });
    (void)Rec.RevolveMeridian(
        ParaRevPlane,
        {
            { 0.000, -0.010 },
            { 0.072, -0.010 },
            { 0.345, +0.115 },
            { 0.565, +0.295 },
            { 0.755, +0.555 },
            { 0.000, +0.555 },
        },
        TwoPiValue,
        FeatureCombination::Intersection,
        CanopyKey,
        "Parabolic.OuterParabolaIntersection");
    (void)Rec.RevolveMeridian(
        ParaRevPlane,
        {
            { 0.000, +0.022 },
            { 0.056, +0.022 },
            { 0.326, +0.125 },
            { 0.544, +0.300 },
            { 0.706, +0.568 },
            { 0.000, +0.568 },
        },
        TwoPiValue,
        FeatureCombination::Difference,
        CanopyKey,
        "Parabolic.InnerSilverParabolaCut");
    Rec.LabelAndStyleBody(CanopyKey, "ParabolicSilverCanopy", "BrushedSteel");

    // 2. Turned Stainless Center Shaft + Apex Ferrule + Inward-Facing Bounce Strobe Head!
    const OrthonormalBasis ShaftRevPlane = ConstructCustomBasis(
        { 0.0, +0.395, ZOptic },
        { 1.0, 0.0, 0.0 },
        { 0.0, -1.0, 0.0 });
    std::string ShaftKey = Rec.RevolveMeridian(
        ShaftRevPlane,
        {
            { 0.000, 0.000 },
            { 0.022, 0.018 },
            { 0.022, 0.072 },
            { 0.009, 0.072 },
            { 0.009, 0.690 },
            { 0.024, 0.690 },
            { 0.024, 0.735 },
            { 0.000, 0.735 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "Parabolic.CenterShaftFerrule");
    Rec.LabelAndStyleBody(ShaftKey, "UmbrellaCenterShaft", "ClassAChrome");

    // Compact Bounce Strobe Head mounted at focal point (Y = -0.320 m, offset slightly below shaft at ZOptic - 0.068 m)
    // aiming INWARD (+Y) into the silver parabolic dish for authentic commercial specular wrap lighting!
    const OrthonormalBasis BounceHeadPlane = ConstructCustomBasis(
        { 0.0, -0.375, ZOptic - 0.068 },
        { 1.0, 0.0, 0.0 },
        { 0.0, +1.0, 0.0 });
    std::string BounceStrobeKey = Rec.RevolveMeridian(
        BounceHeadPlane,
        {
            { 0.000, 0.000 },
            { 0.056, 0.000 },
            { 0.068, 0.022 },
            { 0.068, 0.148 },
            { 0.098, 0.195 },
            { 0.086, 0.195 },
            { 0.058, 0.152 },
            { 0.000, 0.152 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "Parabolic.InwardBounceStrobe");
    Rec.LabelAndStyleBody(BounceStrobeKey, "InwardBounceStrobe", "GunmetalAnodized");

    // Quartz flash-tube dome inside the spill-kill reflector dish
    std::string FlashDomeKey = Rec.RevolveMeridian(
        BounceHeadPlane,
        {
            { 0.000, 0.153 },
            { 0.048, 0.153 },
            { 0.042, 0.180 },
            { 0.000, 0.188 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "Parabolic.QuartzFlashDome");
    Rec.LabelAndStyleBody(FlashDomeKey, "QuartzFlashDome", "Ceramic");

    // 3. Offset Focus-Slide Stand Mount rising from Z = 0.000 m junior spigot up to shaft collar at Y = -0.285 m!
    const OrthonormalBasis StandMountPlane = ConstructCustomBasis(
        { 0.0, -0.285, 0.000 },
        { 1.0, 0.0, 0.0 },
        { 0.0, 0.0, 1.0 });
    std::string MountKey = Rec.RevolveMeridian(
        StandMountPlane,
        {
            { 0.000, 0.000 },
            { 0.014, 0.000 },
            { 0.014, 0.056 },
            { 0.036, 0.056 },
            { 0.036, 0.138 },
            { 0.000, 0.138 },
        },
        TwoPiValue,
        FeatureCombination::Separate,
        {},
        "Parabolic.StandSpigotBase");
    // Union vertical focus bracket arm strictly nested inside R = 0.036 collar top face!
    (void)Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, -0.285, 0.122 }),
        0.0,
        0.0,
        0.034,
        0.034,
        0.006,
        SketchCornerShape::Fillet,
        ZOptic - 0.100,
        FeatureCombination::Union,
        MountKey,
        "Parabolic.FocusBracketArm");
    Rec.LabelAndStyleBody(MountKey, "ParabolicSwivelBracket", "CncAluminium");
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                   PUBLIC DEFINITIONS
//------------------------------------------------------------------------------------------------------------------------

const std::array<ProductionEquipmentDescriptor, static_cast<std::size_t>(ProductionEquipmentOrdinal::Count)>&
QueryProductionEquipmentDescriptors() noexcept
{
    static constexpr std::array<ProductionEquipmentDescriptor, static_cast<std::size_t>(ProductionEquipmentOrdinal::Count)> Descriptors {{
        {
            ProductionEquipmentOrdinal::CinemaCamera,
            "CinemaCamera",
            "CinemaCamera.solidarc",
            "CNC billet camera body with Boolean louvers, revolved prime lens, hollow lofted carbon matte box, piped handle, SDI monitor",
            -2.12,
            0.34,
        },
        {
            ProductionEquipmentOrdinal::FluidHeadTripod,
            "FluidHeadTripod",
            "FluidHeadTripod.solidarc",
            "3-lobe cast spider with conical 100mm bowl bore, twin-tube carbon legs, slotted spreader, Boolean U-fork fluid head, pan bar",
            -0.96,
            0.30,
        },
        {
            ProductionEquipmentOrdinal::StraightDollyTrack,
            "StraightDollyTrack",
            "StraightDollyTrack.solidarc",
            "2.40 m precision twin stainless tubular rails with revolved male spigots, 5 saddle-machined CNC cross-ties, leveling pads",
            -0.88,
            0.42,
        },
        {
            ProductionEquipmentOrdinal::CurvedDollyTrack,
            "CurvedDollyTrack",
            "CurvedDollyTrack.solidarc",
            "45-degree car-reveal partial-torus revolved stainless rails (R = 3.20 m), 5 radial saddle-machined sleepers, leveling pads",
            -1.05,
            0.46,
        },
        {
            ProductionEquipmentOrdinal::TrackDollyCarriage,
            "TrackDollyCarriage",
            "TrackDollyCarriage.solidarc",
            "Pocket-milled platform deck, 4 inverted-V bogie yokes, 16 revolved V-groove skate rollers, flanged bazooka column, push bar",
            -0.92,
            0.36,
        },
        {
            ProductionEquipmentOrdinal::AssembledTrackCameraRig,
            "AssembledTrackCameraRig",
            "AssembledTrackCameraRig.solidarc",
            "Unified car-reveal curved + straight tubular track with rolling 16-wheel bogie dolly, bazooka riser, fluid head, cinema camera",
            -2.18,
            0.34,
        },
        {
            ProductionEquipmentOrdinal::BarnDoorFresnel,
            "BarnDoorFresnel",
            "BarnDoorFresnel.solidarc",
            "Revolved finned HMI lamp barrel, concentric stepped sawtooth Fresnel optic, 4 lofted flared barn doors, piped stirrup yoke",
            -1.02,
            0.32,
        },
        {
            ProductionEquipmentOrdinal::WheeledLightStand,
            "WheeledLightStand",
            "WheeledLightStand.solidarc",
            "Splayed folding square-leg roller base, 3 revolved locking casters, 3 stepped chrome risers, clamp-on DMX power ballast",
            -0.94,
            0.28,
        },
        {
            ProductionEquipmentOrdinal::OverheadSoftboxBank,
            "OverheadSoftboxBank",
            "OverheadSoftboxBank.solidarc",
            "7.2 m x 4.0 m hollow lofted pyramid softbox skirt, recessed silk diffuser, 6-bay lightened aluminum truss, drop hardware",
            -0.95,
            -0.38,
        },
        {
            ProductionEquipmentOrdinal::OctabankStrobe,
            "OctabankStrobe",
            "OctabankStrobe.solidarc",
            "Louvered monolight strobe with piped grab handle, hollow 3-station 8-sided lofted canopy, recessed octagonal silk baffle",
            -1.04,
            0.28,
        },
        {
            ProductionEquipmentOrdinal::LedRimPanel,
            "LedRimPanel",
            "LedRimPanel.solidarc",
            "9-channel heatsink-milled CNC chassis, recessed opal RGBWW diffuser, 6-cell honeycomb louver bezel, piped stirrup yoke",
            -1.06,
            0.26,
        },
        {
            ProductionEquipmentOrdinal::ParabolicUmbrella,
            "ParabolicUmbrella",
            "ParabolicUmbrella.solidarc",
            "Hollow 3-station 16-sided deep parabolic silver bounce canopy, chromed center shaft, inward-aimed focal monolight strobe",
            -1.02,
            0.26,
        },
    }};
    return Descriptors;
}

const ProductionEquipmentDescriptor& RetrieveProductionEquipmentDescriptor(ProductionEquipmentOrdinal Ordinal) noexcept
{
    const auto& Descriptors = QueryProductionEquipmentDescriptors();
    const std::size_t Index = std::min(
        static_cast<std::size_t>(Ordinal),
        static_cast<std::size_t>(ProductionEquipmentOrdinal::Count) - 1u);
    return Descriptors[Index];
}

SketcherDocument ConstructProductionEquipmentDocument(
    ProductionEquipmentOrdinal Ordinal,
    std::string&               OutFailureDiagnostic)
{
    OutFailureDiagnostic.clear();
    const ProductionEquipmentDescriptor& Desc = RetrieveProductionEquipmentDescriptor(Ordinal);
    SketcherDocument Document                 = CreateSketcherDocument(std::string(Desc.Identifier));
    Document.Appearance.BodyMatcap            = "GunmetalAnodized";

    EquipmentBuildRecorder Recorder { Document, OutFailureDiagnostic, true };

    switch (Ordinal)
    {
        case ProductionEquipmentOrdinal::CinemaCamera:
            PopulateCinemaCameraSubassembly(Recorder, { 0.0, 0.0, 0.0 });
            break;
        case ProductionEquipmentOrdinal::FluidHeadTripod:
            ConstructFluidHeadTripodImpl(Recorder);
            break;
        case ProductionEquipmentOrdinal::StraightDollyTrack:
            PopulateStraightDollyTrackSubassembly(Recorder, { 0.0, 0.0, 0.0 });
            break;
        case ProductionEquipmentOrdinal::CurvedDollyTrack:
            PopulateCurvedDollyTrackSubassembly(Recorder, { 0.0, 0.0, 0.0 });
            break;
        case ProductionEquipmentOrdinal::TrackDollyCarriage:
            PopulateTrackDollyCarriageSubassembly(Recorder, { 0.0, 0.0, 0.0 });
            break;
        case ProductionEquipmentOrdinal::AssembledTrackCameraRig:
            ConstructAssembledTrackCameraRigImpl(Recorder);
            break;
        case ProductionEquipmentOrdinal::BarnDoorFresnel:
            ConstructBarnDoorFresnelImpl(Recorder);
            break;
        case ProductionEquipmentOrdinal::WheeledLightStand:
            ConstructWheeledLightStandImpl(Recorder);
            break;
        case ProductionEquipmentOrdinal::OverheadSoftboxBank:
            ConstructOverheadSoftboxBankImpl(Recorder);
            break;
        case ProductionEquipmentOrdinal::OctabankStrobe:
            ConstructOctabankStrobeImpl(Recorder);
            break;
        case ProductionEquipmentOrdinal::LedRimPanel:
            ConstructLedRimPanelImpl(Recorder);
            break;
        case ProductionEquipmentOrdinal::ParabolicUmbrella:
            ConstructParabolicUmbrellaImpl(Recorder);
            break;
        case ProductionEquipmentOrdinal::Count:
            OutFailureDiagnostic = "Invalid ProductionEquipmentOrdinal::Count";
            break;
    }

    if (OutFailureDiagnostic.empty())
    {
        if (!Document.Summary.PresentCondition || Document.Summary.Bodies.empty())
        {
            OutFailureDiagnostic = std::string(Desc.Identifier) + ": document produced zero solid bodies";
        }
        else if (!Document.Summary.SoundCondition)
        {
            for (const SketcherBodyFigures& Body : Document.Summary.Bodies)
            {
                if (!Body.SoundCondition)
                {
                    OutFailureDiagnostic = std::string(Desc.Identifier) + ": body " + Body.Caption +
                                           " (" + Body.Key + ") failed manifold B-rep audit";
                    break;
                }
            }
        }
    }

    return Document;
}

} // namespace Frontier::Workspaces::Sketcher
