/*============================================================================================================================================
                                                   SOLIDARCMODULARPROPS.CPP
============================================================================================================================================*/
// 🧩 Modular procedural prop library for SolidArc: parameter schemas, colour channels, and reconstructible .solidarc components

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcModularProps.h"

#include "Engine/Workspaces/ParametricSketcher/Document/SketcherDocumentCodec.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#ifndef FRONTIER_REPO_ROOT_DIR
#define FRONTIER_REPO_ROOT_DIR "."
#endif

namespace Frontier::Workspaces::Sketcher
{

namespace
{

using namespace Frontier::GeometrySpace::Parametric;

constexpr double PiValue = std::numbers::pi;

//------------------------------------------------------------------------------------------------------------------------
//                                                       SCHEMAS
//------------------------------------------------------------------------------------------------------------------------

// 📝 Straight stair: the reference modular component. Railing is the gating toggle; its four controls are saved even
//    while it is off, so switching it back on restores the railing the designer last had.
constexpr std::array<ModularPropParameterDescriptor, 10> StraightStairParameters{ {
    { "StepLength",     "Step length",       ModularPropParameterKind::Length,  0.280, 0.150, 0.700, "m",     {},         "Going of one tread (front edge to front edge)" },
    { "StepWidth",      "Step width",        ModularPropParameterKind::Length,  1.100, 0.450, 4.000, "m",     {},         "Clear width of every tread" },
    { "StepThickness",  "Tread thickness",   ModularPropParameterKind::Length,  0.050, 0.012, 0.150, "m",     {},         "Plate thickness of the tread and the riser shell" },
    { "StepCount",      "Steps",             ModularPropParameterKind::Count,  12.000, 2.000, 64.000, "steps", {},         "Number of treads; total rise = steps × riser" },
    { "RiserHeight",    "Riser height",      ModularPropParameterKind::Length,  0.180, 0.090, 0.320, "m",     {},         "Rise between two consecutive treads" },
    { "Railing",        "Railing",           ModularPropParameterKind::Boolean, 1.000, 0.000, 1.000,  {},      {},         "Draws posts and a sloped handrail on both sides" },
    { "RailingHeight",  "Railing height",    ModularPropParameterKind::Length,  0.900, 0.550, 1.250, "m",     "Railing",  "Post length above each tread" },
    { "PostSpacing",    "Post spacing",      ModularPropParameterKind::Length,  1.200, 0.400, 3.000, "m",     "Railing",  "Distance between balusters along the run" },
    { "PostRadius",     "Post radius",       ModularPropParameterKind::Length,  0.022, 0.008, 0.060, "m",     "Railing",  "Radius of a round baluster" },
    { "HandrailRadius", "Handrail radius",   ModularPropParameterKind::Length,  0.032, 0.010, 0.080, "m",     "Railing",  "Radius of the round handrail tube" },
} };

constexpr std::array<ModularPropColourChannelDescriptor, 4> StraightStairColours{ {
    { "Structure", "Structure", "SatinAluminium", "Riser plates and stringer shells" },
    { "Treads",    "Treads",    "Gunmetal",       "Every tread plate" },
    { "Railing",   "Railing",   "SteelBlue",      "Balusters and newel posts" },
    { "Handrail",  "Handrail",  "BrushedSteel",   "The sloped handrail tube" },
} };

// 📝 Spiral stair: a helical flight around a centre column; the rail is chorded between baluster tops.
constexpr std::array<ModularPropParameterDescriptor, 10> SpiralStairParameters{ {
    { "StepRadius",     "Step radius",      ModularPropParameterKind::Length,  1.100, 0.400, 3.000, "m",     {},        "Outer radius of every tread" },
    { "StepAngle",      "Step angle",       ModularPropParameterKind::Angle,  30.000, 8.000, 90.000, "deg",   {},        "Turn from one tread to the next" },
    { "StepCount",      "Steps",            ModularPropParameterKind::Count,  14.000, 3.000, 72.000, "steps", {},        "Number of wedge treads" },
    { "StepThickness",  "Tread thickness",  ModularPropParameterKind::Length,  0.060, 0.015, 0.160, "m",     {},        "Plate thickness of a wedge tread" },
    { "ColumnRadius",   "Column radius",    ModularPropParameterKind::Length,  0.160, 0.040, 0.600, "m",     {},        "Radius of the centre column the treads land on" },
    { "RiserHeight",    "Riser height",     ModularPropParameterKind::Length,  0.190, 0.090, 0.320, "m",     {},        "Rise between two consecutive treads" },
    { "Railing",        "Railing",          ModularPropParameterKind::Boolean, 1.000, 0.000, 1.000,  {},      {},        "Draws a baluster on every tread and a chorded rail" },
    { "RailingHeight",  "Railing height",   ModularPropParameterKind::Length,  0.950, 0.550, 1.250, "m",     "Railing", "Baluster length above each tread" },
    { "PostRadius",     "Baluster radius",  ModularPropParameterKind::Length,  0.020, 0.008, 0.060, "m",     "Railing", "Radius of a baluster" },
    { "HandrailRadius", "Handrail radius",  ModularPropParameterKind::Length,  0.030, 0.010, 0.080, "m",     "Railing", "Radius of the chorded handrail" },
} };

constexpr std::array<ModularPropColourChannelDescriptor, 4> SpiralStairColours{ {
    { "Column",   "Column",   "SatinAluminium", "Centre column" },
    { "Treads",   "Treads",   "Gunmetal",       "Helical tread plates" },
    { "Railing",  "Railing",  "SteelBlue",      "Balusters" },
    { "Handrail", "Handrail", "BrushedSteel",   "Chorded handrail segments" },
} };

// 📝 Guard rail run: the set-dressing rail, sized by its run and post spacing.
constexpr std::array<ModularPropParameterDescriptor, 7> GuardRailRunParameters{ {
    { "RunLength",    "Run length",     ModularPropParameterKind::Length,  3.000, 0.400, 30.000, "m",    {},        "Length of the run from the first post to the last" },
    { "Height",       "Rail height",    ModularPropParameterKind::Length,  1.100, 0.600, 1.600, "m",    {},        "Top rail height above the floor" },
    { "PostSpacing",  "Post spacing",   ModularPropParameterKind::Length,  1.500, 0.400, 4.000, "m",    {},        "Distance between posts" },
    { "PostRadius",   "Post radius",    ModularPropParameterKind::Length,  0.021, 0.008, 0.080, "m",    {},        "Radius of a post" },
    { "RailRadius",   "Rail radius",    ModularPropParameterKind::Length,  0.024, 0.008, 0.090, "m",    {},        "Radius of the top rail tube" },
    { "MidRail",      "Mid rail",       ModularPropParameterKind::Boolean, 1.000, 0.000, 1.000,  {},     {},        "Adds a second rail between the posts" },
    { "MidRailHeight","Mid rail height",ModularPropParameterKind::Length,  0.550, 0.150, 1.200, "m",    "MidRail", "Height of the mid rail above the floor" },
} };

constexpr std::array<ModularPropColourChannelDescriptor, 3> GuardRailRunColours{ {
    { "Posts",   "Posts",   "SteelBlue",   "Every post" },
    { "TopRail", "Top rail", "BrushedSteel", "Top rail tube" },
    { "MidRail", "Mid rail", "Gunmetal",    "Mid rail tube" },
} };

// 📝 Shelving bay: an open prop shelf for set dressing and studio storage.
constexpr std::array<ModularPropParameterDescriptor, 8> ShelvingBayParameters{ {
    { "BayWidth",        "Bay width",       ModularPropParameterKind::Length,  1.200, 0.300, 4.000, "m",     {},          "Clear width between the uprights" },
    { "BayDepth",        "Bay depth",       ModularPropParameterKind::Length,  0.450, 0.150, 1.200, "m",     {},          "Depth of a shelf" },
    { "BayHeight",       "Bay height",      ModularPropParameterKind::Length,  1.900, 0.400, 3.500, "m",     {},          "Height of the uprights" },
    { "ShelfCount",      "Shelves",         ModularPropParameterKind::Count,   5.000, 1.000, 24.000, "shelves", {},        "Number of shelf plates, spread evenly over the height" },
    { "ShelfThickness",  "Shelf thickness", ModularPropParameterKind::Length,  0.025, 0.008, 0.080, "m",     {},          "Plate thickness of one shelf" },
    { "UprightRadius",   "Upright radius",  ModularPropParameterKind::Length,  0.015, 0.006, 0.060, "m",     {},          "Radius of a corner upright" },
    { "BackPanel",       "Back panel",      ModularPropParameterKind::Boolean, 1.000, 0.000, 1.000,  {},      {},          "Closes the back of the bay with a panel" },
    { "PanelThickness",  "Panel thickness", ModularPropParameterKind::Length,  0.012, 0.004, 0.040, "m",     "BackPanel", "Thickness of the back panel" },
} };

constexpr std::array<ModularPropColourChannelDescriptor, 3> ShelvingBayColours{ {
    { "Frame",     "Frame",      "SteelBlue",   "Uprights" },
    { "Shelves",   "Shelves",    "BrushedSteel", "Shelf plates" },
    { "BackPanel", "Back panel", "WovenFabric",  "Back panel" },
} };

//------------------------------------------------------------------------------------------------------------------------
//                                                  ATOMIC PROP RECORDER
//------------------------------------------------------------------------------------------------------------------------

// 📝 Same contract as the production-equipment recorder: the first refusal stops the build and names the context, so a
//    generator never returns a half-built body as a component.
struct PropRecorder
{
    SketcherDocument& Document;
    std::string&      Diagnostic;
    bool              HealthyCondition = true;

    bool Record(const SketcherCommandOutcome& Outcome, const char* ContextLabel)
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

    // 📝 Axis-aligned box: rectangle in the XY plane through Low, extruded up by the Z span. Every stair, shelf and panel
    //    of the library is one call, so the whole component is a readable list of boxes.
    std::string ExtrudeBox(Vector3 Low, Vector3 High, const std::string& TargetBody, const char* ContextLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        const double SpanX = High.X - Low.X;
        const double SpanY = High.Y - Low.Y;
        const double SpanZ = High.Z - Low.Z;
        if (SpanX <= 1.0e-5 || SpanY <= 1.0e-5 || SpanZ <= 1.0e-5)
        {
            HealthyCondition = false;
            Diagnostic       = std::string(ContextLabel) + ": degenerate box (a size collapsed to zero)";
            return {};
        }
        SketcherDrawingRequest SketchRequest {};
        SketchRequest.Kind            = SketcherDrawingCategory::Rectangle;
        SketchRequest.PlaneCondition  = true;
        SketchRequest.Plane           = { Low, { 1.0, 0.0, 0.0 }, { 0.0, 1.0, 0.0 }, { 0.0, 0.0, 1.0 } };
        SketchRequest.CentreCondition = true;
        SketchRequest.FillCondition   = true;
        SketchRequest.Points          = {
            { 0.5 * SpanX, 0.5 * SpanY },
            { SpanX, SpanY },
        };
        if (!Record(DrawSketcherSketch(Document, SketchRequest), ContextLabel))
        {
            return {};
        }
        const std::string SketchLabel          = LatestStepLabel();
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(FeatureCombination::Separate);
        const std::string EffectiveTarget      = EffectiveComb == FeatureCombination::Separate ? std::string{} : TargetBody;
        if (!Record(ExtrudeSketcherSketch(Document, SketchLabel, SpanZ, EffectiveComb, EffectiveTarget), ContextLabel))
        {
            return {};
        }
        return (EffectiveComb == FeatureCombination::Separate || EffectiveComb == FeatureCombination::New) ? LatestBodyKey() : TargetBody;
    }

    // Vertical round bar standing on Base, extruded up by Height.
    std::string ExtrudeCylinder(Vector3 Base, double Radius, double Height, const char* ContextLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        if (Radius <= 1.0e-5 || Height <= 1.0e-5)
        {
            HealthyCondition = false;
            Diagnostic       = std::string(ContextLabel) + ": degenerate cylinder (a size collapsed to zero)";
            return {};
        }
        SketcherDrawingRequest SketchRequest {};
        SketchRequest.Kind            = SketcherDrawingCategory::Circle;
        SketchRequest.PlaneCondition  = true;
        SketchRequest.Plane           = { Base, { 1.0, 0.0, 0.0 }, { 0.0, 1.0, 0.0 }, { 0.0, 0.0, 1.0 } };
        SketchRequest.CentreCondition = true;
        SketchRequest.FillCondition   = true;
        SketchRequest.Points          = {
            { 0.0, 0.0 },
            { Radius, 0.0 },
        };
        if (!Record(DrawSketcherSketch(Document, SketchRequest), ContextLabel))
        {
            return {};
        }
        const std::string SketchLabel          = LatestStepLabel();
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(FeatureCombination::Separate);
        if (!Record(ExtrudeSketcherSketch(Document, SketchLabel, Height, EffectiveComb, {}), ContextLabel))
        {
            return {};
        }
        return LatestBodyKey();
    }

    // Closed planar polygon (already in world coordinates) extruded by Thickness along the plane normal.
    std::string ExtrudePlate(const std::vector<Vector2>& Contour, double Elevation, double Thickness, const char* ContextLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        if (Contour.size() < 3u || Thickness <= 1.0e-5)
        {
            HealthyCondition = false;
            Diagnostic       = std::string(ContextLabel) + ": degenerate plate";
            return {};
        }
        SketcherDrawingRequest SketchRequest {};
        SketchRequest.Kind            = SketcherDrawingCategory::Line;
        SketchRequest.PlaneCondition  = true;
        SketchRequest.Plane           = { { 0.0, 0.0, Elevation }, { 1.0, 0.0, 0.0 }, { 0.0, 1.0, 0.0 }, { 0.0, 0.0, 1.0 } };
        SketchRequest.ClosedCondition = true;
        SketchRequest.FillCondition   = true;
        SketchRequest.Points          = Contour;
        if (!Record(DrawSketcherSketch(Document, SketchRequest), ContextLabel))
        {
            return {};
        }
        const std::string SketchLabel          = LatestStepLabel();
        const FeatureCombination EffectiveComb = ResolveInitialOrSeparate(FeatureCombination::Separate);
        if (!Record(ExtrudeSketcherSketch(Document, SketchLabel, Thickness, EffectiveComb, {}), ContextLabel))
        {
            return {};
        }
        return LatestBodyKey();
    }

    // Round tube between two world points: a two-point line sketch in their own plane, piped.
    std::string PipeSegment(Vector3 Start, Vector3 End, double Radius, const char* ContextLabel)
    {
        if (!HealthyCondition)
        {
            return {};
        }
        const Vector3 Delta = End - Start;
        const double  Span  = Length(Delta);
        if (Span <= 1.0e-4 || Radius <= 1.0e-5)
        {
            HealthyCondition = false;
            Diagnostic       = std::string(ContextLabel) + ": degenerate pipe segment";
            return {};
        }
        const Vector3 XAxis = Normalize(Delta);
        const Vector3 Reference = std::abs(XAxis.Z) < 0.9 ? Vector3{ 0.0, 0.0, 1.0 } : Vector3{ 1.0, 0.0, 0.0 };
        const Vector3 ZAxis = Normalize(Cross(XAxis, Reference));
        const Vector3 YAxis = Cross(ZAxis, XAxis);

        SketcherDrawingRequest SketchRequest {};
        SketchRequest.Kind           = SketcherDrawingCategory::Line;
        SketchRequest.PlaneCondition = true;
        SketchRequest.Plane          = { Start, XAxis, YAxis, ZAxis };
        SketchRequest.Points         = { { 0.0, 0.0 }, { Span, 0.0 } };
        if (!Record(DrawSketcherSketch(Document, SketchRequest), ContextLabel))
        {
            return {};
        }
        const std::string SketchLabel = LatestStepLabel();
        if (!Record(PipeSketcherPath(Document, SketchLabel, Radius, FeatureCombination::Separate, {}), ContextLabel))
        {
            return {};
        }
        return LatestBodyKey();
    }

    void StyleBody(const std::string& BodyKey, const std::string& Caption, const std::string& Matcap)
    {
        if (!HealthyCondition || BodyKey.empty())
        {
            return;
        }
        Document.Captions[BodyKey] = Caption;
        for (SketcherBodyFigures& BodyEntry : Document.Summary.Bodies)
        {
            if (BodyEntry.Key == BodyKey)
            {
                BodyEntry.Caption = Caption;
            }
        }
        Document.Selection        = {};
        Document.Selection.Bodies = { BodyKey };
        const SketcherCommandOutcome Outcome = AssignSketcherMatcap(Document, Matcap);
        if (!Outcome.AcceptedCondition && Outcome.Refusal.find("already shows") == std::string::npos)
        {
            HealthyCondition = false;
            Diagnostic       = "AssignSketcherMatcap(" + Caption + ", " + Matcap + "): " + Outcome.Refusal;
        }
        Document.Selection = {};
    }
};

//------------------------------------------------------------------------------------------------------------------------
//                                                    SMALL HELPERS
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] std::string FormatReading(double Reading)
{
    char Buffer[32] = {};
    std::snprintf(Buffer, sizeof(Buffer), "%.3f", Reading);
    std::string Text(Buffer);
    while (!Text.empty() && Text.back() == '0') Text.pop_back();
    if (!Text.empty() && Text.back() == '.') Text.pop_back();
    return Text;
}

[[nodiscard]] int ResolveCount(double Reading) noexcept
{
    return static_cast<int>(std::lround(Reading));
}

[[nodiscard]] std::string ResolveChannelMatcap(const ModularPropDescriptor& Descriptor, const ModularPropColourSet& Colours, std::string_view Channel)
{
    const auto Entry = Colours.find(std::string(Channel));
    if (Entry != Colours.end() && !Entry->second.empty())
    {
        return Entry->second;
    }
    if (const ModularPropColourChannelDescriptor* ChannelDescriptor = FindModularPropColourChannel(Descriptor, Channel))
    {
        return std::string(ChannelDescriptor->DefaultMatcap);
    }
    return "Clay";
}

//------------------------------------------------------------------------------------------------------------------------
//                                                   COMPONENT GENERATORS
//------------------------------------------------------------------------------------------------------------------------

SketcherDocument GenerateStraightStair(const ModularPropReadings& Readings, const ModularPropColourSet& Colours, std::string& Diagnostic)
{
    const ModularPropDescriptor& Descriptor = RetrieveModularPropDescriptor(ModularPropOrdinal::StraightStair);
    auto Reading = [&Readings](const char* Name, double Fallback) -> double
    {
        const auto Entry = Readings.find(Name);
        return Entry == Readings.end() ? Fallback : Entry->second;
    };

    const double StepLength     = Reading("StepLength", 0.28);
    const double StepWidth      = Reading("StepWidth", 1.1);
    const double StepThickness  = Reading("StepThickness", 0.05);
    const int    StepCount      = std::max(2, ResolveCount(Reading("StepCount", 12.0)));
    const double RiserHeight    = Reading("RiserHeight", 0.18);
    const bool   RailingEnabled = Reading("Railing", 1.0) > 0.5;
    const double RailingHeight  = Reading("RailingHeight", 0.9);
    const double PostSpacing    = std::max(0.2, Reading("PostSpacing", 1.2));
    const double PostRadius     = Reading("PostRadius", 0.022);
    const double HandrailRadius = Reading("HandrailRadius", 0.032);

    SketcherDocument Document = CreateSketcherDocument("Straight stair");
    Document.Tree.Description = "Modular straight stair · " + std::to_string(StepCount) + " treads · " +
                                FormatReading(StepLength) + " m going · " + FormatReading(StepWidth) + " m wide";
    PropRecorder Recorder{ Document, Diagnostic };

    const std::string StructureMatcap = ResolveChannelMatcap(Descriptor, Colours, "Structure");
    const std::string TreadMatcap     = ResolveChannelMatcap(Descriptor, Colours, "Treads");
    const std::string RailingMatcap   = ResolveChannelMatcap(Descriptor, Colours, "Railing");
    const std::string HandrailMatcap  = ResolveChannelMatcap(Descriptor, Colours, "Handrail");

    const double HalfWidth = 0.5 * StepWidth;

    // ① Treads: one plate per step, its top exactly at the step's rise.
    for (int Index = 0; Index < StepCount; ++Index)
    {
        const double FrontX = double(Index) * StepLength;
        const double TopZ   = double(Index + 1) * RiserHeight;
        const std::string Body = Recorder.ExtrudeBox(
            { FrontX, -HalfWidth, TopZ - StepThickness },
            { FrontX + StepLength, HalfWidth, TopZ },
            {},
            "Tread");
        Recorder.StyleBody(Body, "Tread" + std::to_string(Index + 1), TreadMatcap);
    }

    // ② Riser plates close the flight: at the front of each step, from the tread below up to the tread it carries.
    for (int Index = 0; Index < StepCount; ++Index)
    {
        const double FrontX = double(Index) * StepLength;
        const double BaseZ  = double(Index) * RiserHeight;
        const double TopZ   = double(Index + 1) * RiserHeight - StepThickness;
        const std::string Body = Recorder.ExtrudeBox(
            { FrontX, -HalfWidth, BaseZ },
            { FrontX + StepThickness, HalfWidth, TopZ },
            {},
            "Riser");
        Recorder.StyleBody(Body, "Riser" + std::to_string(Index + 1), StructureMatcap);
    }

    // ③ Railing: balusters on both sides at PostSpacing, plus one sloped handrail per side.
    if (RailingEnabled)
    {
        const double InsetY = std::max(0.02, std::min(0.08, HalfWidth - PostRadius - 0.01));
        const double RunEnd = double(StepCount) * StepLength;
        std::vector<double> PostStations {};
        for (double Station = 0.0; Station <= RunEnd + 1.0e-9; Station += PostSpacing) PostStations.push_back(std::min(Station, RunEnd));
        if (PostStations.empty() || RunEnd - PostStations.back() > 0.05)
        {
            PostStations.push_back(RunEnd);
        }

        int PostOrdinal = 0;
        for (const double Station : PostStations)
        {
            const int    StepIndex = std::min(StepCount - 1, std::max(0, int(Station / StepLength)));
            const double TreadTop  = double(StepIndex + 1) * RiserHeight;
            for (const double Sign : { -1.0, 1.0 })
            {
                const std::string Body = Recorder.ExtrudeCylinder(
                    { Station, Sign * (HalfWidth - InsetY), TreadTop },
                    PostRadius,
                    RailingHeight,
                    "Baluster");
                Recorder.StyleBody(Body, "Baluster" + std::to_string(++PostOrdinal), RailingMatcap);
            }
        }

        const double FirstRailZ = RiserHeight + RailingHeight;
        const double LastRailZ  = double(StepCount) * RiserHeight + RailingHeight;
        for (const double Sign : { -1.0, 1.0 })
        {
            const double RailY = Sign * (HalfWidth - InsetY);
            const std::string Body = Recorder.PipeSegment(
                { 0.0, RailY, FirstRailZ },
                { RunEnd, RailY, LastRailZ },
                HandrailRadius,
                "Handrail");
            Recorder.StyleBody(Body, Sign < 0.0 ? "Handrail Left" : "Handrail Right", HandrailMatcap);
        }
    }

    Document.ModularComponent.PresentCondition  = true;
    Document.ModularComponent.PropOrdinal       = static_cast<int>(ModularPropOrdinal::StraightStair);
    Document.ModularComponent.PropIdentifier    = std::string(Descriptor.Identifier);
    Document.ModularComponent.SchemaVersion     = 1;
    Document.ModularComponent.ParameterReadings = Readings;
    Document.ModularComponent.ColourChannels    = Colours;
    Document.Title = "Straight stair · " + std::to_string(StepCount) + " steps";
    Document.Selection = {};
    return Document;
}

SketcherDocument GenerateSpiralStair(const ModularPropReadings& Readings, const ModularPropColourSet& Colours, std::string& Diagnostic)
{
    const ModularPropDescriptor& Descriptor = RetrieveModularPropDescriptor(ModularPropOrdinal::SpiralStair);
    auto Reading = [&Readings](const char* Name, double Fallback) -> double
    {
        const auto Entry = Readings.find(Name);
        return Entry == Readings.end() ? Fallback : Entry->second;
    };

    const double StepRadius     = Reading("StepRadius", 1.1);
    const double StepAngleDeg   = std::clamp(Reading("StepAngle", 30.0), 8.0, 90.0);
    const int    StepCount      = std::max(3, ResolveCount(Reading("StepCount", 14.0)));
    const double StepThickness  = Reading("StepThickness", 0.06);
    const double ColumnRadius   = std::clamp(Reading("ColumnRadius", 0.16), 0.04, std::max(0.05, StepRadius - 0.1));
    const double RiserHeight    = Reading("RiserHeight", 0.19);
    const bool   RailingEnabled = Reading("Railing", 1.0) > 0.5;
    const double RailingHeight  = Reading("RailingHeight", 0.95);
    const double PostRadius     = Reading("PostRadius", 0.02);
    const double HandrailRadius = Reading("HandrailRadius", 0.03);
    const double StepAngle      = StepAngleDeg * PiValue / 180.0;

    SketcherDocument Document = CreateSketcherDocument("Spiral stair");
    Document.Tree.Description = "Modular spiral stair · " + std::to_string(StepCount) + " treads · " +
                                FormatReading(StepAngleDeg) + " deg per step";
    PropRecorder Recorder{ Document, Diagnostic };

    const std::string ColumnMatcap   = ResolveChannelMatcap(Descriptor, Colours, "Column");
    const std::string TreadMatcap    = ResolveChannelMatcap(Descriptor, Colours, "Treads");
    const std::string RailingMatcap  = ResolveChannelMatcap(Descriptor, Colours, "Railing");
    const std::string HandrailMatcap = ResolveChannelMatcap(Descriptor, Colours, "Handrail");

    const double ColumnHeight = double(StepCount) * RiserHeight + 0.05;
    Recorder.StyleBody(Recorder.ExtrudeCylinder({ 0.0, 0.0, 0.0 }, ColumnRadius, ColumnHeight, "Column"), "Column", ColumnMatcap);

    // ① Wedge treads: outer arc sampled forward, inner arc sampled back, extruded into a plate.
    const double InnerRadius = ColumnRadius * 0.98;
    for (int Index = 0; Index < StepCount; ++Index)
    {
        const double StartAngle = double(Index) * StepAngle;
        const double EndAngle   = StartAngle + StepAngle;
        const double TopZ       = double(Index + 1) * RiserHeight;
        std::vector<Vector2> Contour {};
        constexpr int OuterSamples = 7;
        constexpr int InnerSamples = 3;
        for (int Sample = 0; Sample < OuterSamples; ++Sample)
        {
            const double Turn = StartAngle + (EndAngle - StartAngle) * double(Sample) / double(OuterSamples - 1);
            Contour.push_back({ StepRadius * std::cos(Turn), StepRadius * std::sin(Turn) });
        }
        for (int Sample = InnerSamples - 1; Sample > 0; --Sample)
        {
            const double Turn = StartAngle + (EndAngle - StartAngle) * double(Sample) / double(InnerSamples - 1);
            Contour.push_back({ InnerRadius * std::cos(Turn), InnerRadius * std::sin(Turn) });
        }
        const std::string Body = Recorder.ExtrudePlate(Contour, TopZ - StepThickness, StepThickness, "Tread");
        Recorder.StyleBody(Body, "Tread" + std::to_string(Index + 1), TreadMatcap);
    }

    // ② Railing: a baluster on the outer edge of each tread; the rail is chorded between baluster tops.
    if (RailingEnabled)
    {
        const double PostRadiusAt  = std::max(ColumnRadius + 0.05, StepRadius - std::min(0.12, 0.5 * (StepRadius - ColumnRadius)));
        std::vector<Vector3> PostTops {};
        for (int Index = 0; Index < StepCount; ++Index)
        {
            const double Middle = (double(Index) + 0.5) * StepAngle;
            const double BaseZ  = double(Index + 1) * RiserHeight;
            const Vector3 Base { PostRadiusAt * std::cos(Middle), PostRadiusAt * std::sin(Middle), BaseZ };
            Recorder.StyleBody(Recorder.ExtrudeCylinder(Base, PostRadius, RailingHeight, "Baluster"), "Baluster" + std::to_string(Index + 1), RailingMatcap);
            PostTops.push_back({ Base.X, Base.Y, Base.Z + RailingHeight });
        }
        for (std::size_t Index = 1; Index < PostTops.size(); ++Index)
        {
            const std::string Body = Recorder.PipeSegment(PostTops[Index - 1], PostTops[Index], HandrailRadius, "Handrail");
            Recorder.StyleBody(Body, "Handrail" + std::to_string(Index), HandrailMatcap);
        }
    }

    Document.ModularComponent.PresentCondition  = true;
    Document.ModularComponent.PropOrdinal       = static_cast<int>(ModularPropOrdinal::SpiralStair);
    Document.ModularComponent.PropIdentifier    = std::string(Descriptor.Identifier);
    Document.ModularComponent.SchemaVersion     = 1;
    Document.ModularComponent.ParameterReadings = Readings;
    Document.ModularComponent.ColourChannels    = Colours;
    Document.Title = "Spiral stair · " + std::to_string(StepCount) + " steps";
    Document.Selection = {};
    return Document;
}

SketcherDocument GenerateGuardRailRun(const ModularPropReadings& Readings, const ModularPropColourSet& Colours, std::string& Diagnostic)
{
    const ModularPropDescriptor& Descriptor = RetrieveModularPropDescriptor(ModularPropOrdinal::GuardRailRun);
    auto Reading = [&Readings](const char* Name, double Fallback) -> double
    {
        const auto Entry = Readings.find(Name);
        return Entry == Readings.end() ? Fallback : Entry->second;
    };

    const double RunLength   = std::max(0.4, Reading("RunLength", 3.0));
    const double Height      = Reading("Height", 1.1);
    const double PostSpacing = std::clamp(Reading("PostSpacing", 1.5), 0.4, RunLength);
    const double PostRadius  = Reading("PostRadius", 0.021);
    const double RailRadius  = Reading("RailRadius", 0.024);
    const bool   MidRail     = Reading("MidRail", 1.0) > 0.5;
    const double MidHeight   = std::min(Reading("MidRailHeight", 0.55), Height - 0.1);

    SketcherDocument Document = CreateSketcherDocument("Guard rail");
    Document.Tree.Description = "Modular guard rail · " + FormatReading(RunLength) + " m run · " + FormatReading(Height) + " m high";
    PropRecorder Recorder{ Document, Diagnostic };

    const std::string PostMatcap = ResolveChannelMatcap(Descriptor, Colours, "Posts");
    const std::string TopMatcap  = ResolveChannelMatcap(Descriptor, Colours, "TopRail");
    const std::string MidMatcap  = ResolveChannelMatcap(Descriptor, Colours, "MidRail");

    std::vector<double> Stations {};
    for (double Station = 0.0; Station <= RunLength + 1.0e-9; Station += PostSpacing) Stations.push_back(std::min(Station, RunLength));
    if (Stations.empty() || RunLength - Stations.back() > 0.05) Stations.push_back(RunLength);

    int PostOrdinal = 0;
    for (const double Station : Stations)
    {
        Recorder.StyleBody(Recorder.ExtrudeCylinder({ Station, 0.0, 0.0 }, PostRadius, Height, "Post"), "Post" + std::to_string(++PostOrdinal), PostMatcap);
    }
    Recorder.StyleBody(Recorder.PipeSegment({ 0.0, 0.0, Height }, { RunLength, 0.0, Height }, RailRadius, "Top rail"), "Top Rail", TopMatcap);
    if (MidRail)
    {
        Recorder.StyleBody(Recorder.PipeSegment({ 0.0, 0.0, MidHeight }, { RunLength, 0.0, MidHeight }, RailRadius, "Mid rail"), "Mid Rail", MidMatcap);
    }

    Document.ModularComponent.PresentCondition  = true;
    Document.ModularComponent.PropOrdinal       = static_cast<int>(ModularPropOrdinal::GuardRailRun);
    Document.ModularComponent.PropIdentifier    = std::string(Descriptor.Identifier);
    Document.ModularComponent.SchemaVersion     = 1;
    Document.ModularComponent.ParameterReadings = Readings;
    Document.ModularComponent.ColourChannels    = Colours;
    Document.Title = "Guard rail · " + FormatReading(RunLength) + " m";
    Document.Selection = {};
    return Document;
}

SketcherDocument GenerateShelvingBay(const ModularPropReadings& Readings, const ModularPropColourSet& Colours, std::string& Diagnostic)
{
    const ModularPropDescriptor& Descriptor = RetrieveModularPropDescriptor(ModularPropOrdinal::ShelvingBay);
    auto Reading = [&Readings](const char* Name, double Fallback) -> double
    {
        const auto Entry = Readings.find(Name);
        return Entry == Readings.end() ? Fallback : Entry->second;
    };

    const double BayWidth       = std::max(0.3, Reading("BayWidth", 1.2));
    const double BayDepth       = std::max(0.15, Reading("BayDepth", 0.45));
    const double BayHeight      = std::max(0.4, Reading("BayHeight", 1.9));
    const int    ShelfCount     = std::max(1, ResolveCount(Reading("ShelfCount", 5.0)));
    const double ShelfThickness = Reading("ShelfThickness", 0.025);
    const double UprightRadius  = Reading("UprightRadius", 0.015);
    const bool   BackPanel      = Reading("BackPanel", 1.0) > 0.5;
    const double PanelThickness = Reading("PanelThickness", 0.012);

    SketcherDocument Document = CreateSketcherDocument("Shelving bay");
    Document.Tree.Description = "Modular shelving bay · " + std::to_string(ShelfCount) + " shelves · " +
                                FormatReading(BayWidth) + " × " + FormatReading(BayDepth) + " × " + FormatReading(BayHeight) + " m";
    PropRecorder Recorder{ Document, Diagnostic };

    const std::string FrameMatcap   = ResolveChannelMatcap(Descriptor, Colours, "Frame");
    const std::string ShelfMatcap   = ResolveChannelMatcap(Descriptor, Colours, "Shelves");
    const std::string PanelMatcap   = ResolveChannelMatcap(Descriptor, Colours, "BackPanel");

    const double HalfWidth = 0.5 * BayWidth;
    const double HalfDepth = 0.5 * BayDepth;
    const double UprightHeight = BayHeight;

    int UprightOrdinal = 0;
    for (const double SignX : { -1.0, 1.0 })
    {
        for (const double SignY : { -1.0, 1.0 })
        {
            Recorder.StyleBody(
                Recorder.ExtrudeCylinder({ SignX * HalfWidth, SignY * HalfDepth, 0.0 }, UprightRadius, UprightHeight, "Upright"),
                "Upright" + std::to_string(++UprightOrdinal),
                FrameMatcap);
        }
    }

    const double FirstTop = ShelfThickness;
    const double LastTop  = BayHeight;
    for (int Index = 0; Index < ShelfCount; ++Index)
    {
        const double Fraction = ShelfCount == 1 ? 1.0 : double(Index) / double(ShelfCount - 1);
        const double TopZ     = FirstTop + (LastTop - FirstTop) * Fraction;
        const std::string Body = Recorder.ExtrudeBox(
            { -HalfWidth, -HalfDepth, TopZ - ShelfThickness },
            { HalfWidth, HalfDepth, TopZ },
            {},
            "Shelf");
        Recorder.StyleBody(Body, "Shelf" + std::to_string(Index + 1), ShelfMatcap);
    }

    if (BackPanel)
    {
        const std::string Body = Recorder.ExtrudeBox(
            { -HalfWidth, -HalfDepth, 0.0 },
            { HalfWidth, -HalfDepth + PanelThickness, BayHeight },
            {},
            "Back panel");
        Recorder.StyleBody(Body, "Back Panel", PanelMatcap);
    }

    Document.ModularComponent.PresentCondition  = true;
    Document.ModularComponent.PropOrdinal       = static_cast<int>(ModularPropOrdinal::ShelvingBay);
    Document.ModularComponent.PropIdentifier    = std::string(Descriptor.Identifier);
    Document.ModularComponent.SchemaVersion     = 1;
    Document.ModularComponent.ParameterReadings = Readings;
    Document.ModularComponent.ColourChannels    = Colours;
    Document.Title = "Shelving bay · " + std::to_string(ShelfCount) + " shelves";
    Document.Selection = {};
    return Document;
}

//------------------------------------------------------------------------------------------------------------------------
//                                                   DESCRIPTOR TABLE
//------------------------------------------------------------------------------------------------------------------------

const std::array<ModularPropDescriptor, static_cast<std::size_t>(ModularPropOrdinal::Count)> DescriptorTable{ {
    { ModularPropOrdinal::StraightStair, "StraightStair", "StraightStair.solidarc",
      "Closed straight stair: tread plates, riser shells, optional balusters and sloped handrail",
      1.05, 0.24,
      std::span<const ModularPropParameterDescriptor>(StraightStairParameters),
      std::span<const ModularPropColourChannelDescriptor>(StraightStairColours) },
    { ModularPropOrdinal::SpiralStair, "SpiralStair", "SpiralStair.solidarc",
      "Helical stair: centre column, sampled wedge treads, chorded baluster rail",
      0.85, 0.42,
      std::span<const ModularPropParameterDescriptor>(SpiralStairParameters),
      std::span<const ModularPropColourChannelDescriptor>(SpiralStairColours) },
    { ModularPropOrdinal::GuardRailRun, "GuardRailRun", "GuardRailRun.solidarc",
      "Straight guard rail: posts at spacing, top rail, optional mid rail",
      0.95, 0.20,
      std::span<const ModularPropParameterDescriptor>(GuardRailRunParameters),
      std::span<const ModularPropColourChannelDescriptor>(GuardRailRunColours) },
    { ModularPropOrdinal::ShelvingBay, "ShelvingBay", "ShelvingBay.solidarc",
      "Open shelving bay: four uprights, evenly spread shelf plates, optional back panel",
      0.95, 0.26,
      std::span<const ModularPropParameterDescriptor>(ShelvingBayParameters),
      std::span<const ModularPropColourChannelDescriptor>(ShelvingBayColours) },
} };

// Rebuilds a component from a saved header: the one path every edit, rebuild and library load takes.
SketcherCommandOutcome ApplyModularComponentChange(SketcherDocument& Document, SketcherDocument&& Fresh, const std::string& Label)
{
    SketcherCommandOutcome Outcome = ReplaceSketcherTree(Document, std::move(Fresh.Tree), std::move(Fresh.Captions), Label);
    if (Outcome.AcceptedCondition)
    {
        Document.Appearance       = std::move(Fresh.Appearance);
        Document.ModularComponent = std::move(Fresh.ModularComponent);
        Document.Title            = std::move(Fresh.Title);
    }
    return Outcome;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                    DESCRIPTOR ACCESS
//------------------------------------------------------------------------------------------------------------------------

const std::array<ModularPropDescriptor, static_cast<std::size_t>(ModularPropOrdinal::Count)>& QueryModularPropDescriptors() noexcept
{
    return DescriptorTable;
}

const ModularPropDescriptor& RetrieveModularPropDescriptor(ModularPropOrdinal Ordinal) noexcept
{
    const std::size_t Index = std::min(static_cast<std::size_t>(Ordinal), DescriptorTable.size() - 1u);
    return DescriptorTable[Index];
}

const ModularPropDescriptor* FindModularPropDescriptor(std::string_view Identifier) noexcept
{
    for (const ModularPropDescriptor& Descriptor : DescriptorTable)
    {
        if (Descriptor.Identifier == Identifier) return &Descriptor;
    }
    return nullptr;
}

const ModularPropParameterDescriptor* FindModularPropParameter(const ModularPropDescriptor& Descriptor, std::string_view Name) noexcept
{
    for (const ModularPropParameterDescriptor& Parameter : Descriptor.Parameters)
    {
        if (Parameter.Name == Name) return &Parameter;
    }
    return nullptr;
}

const ModularPropColourChannelDescriptor* FindModularPropColourChannel(const ModularPropDescriptor& Descriptor, std::string_view Channel) noexcept
{
    for (const ModularPropColourChannelDescriptor& ColourChannel : Descriptor.ColourChannels)
    {
        if (ColourChannel.Name == Channel) return &ColourChannel;
    }
    return nullptr;
}

ModularPropReadings ConstructModularPropReadings(ModularPropOrdinal Ordinal)
{
    ModularPropReadings Readings {};
    for (const ModularPropParameterDescriptor& Parameter : RetrieveModularPropDescriptor(Ordinal).Parameters)
    {
        Readings[std::string(Parameter.Name)] = Parameter.DefaultReading;
    }
    return Readings;
}

ModularPropColourSet ConstructModularPropColours(ModularPropOrdinal Ordinal)
{
    ModularPropColourSet Colours {};
    for (const ModularPropColourChannelDescriptor& Channel : RetrieveModularPropDescriptor(Ordinal).ColourChannels)
    {
        Colours[std::string(Channel.Name)] = std::string(Channel.DefaultMatcap);
    }
    return Colours;
}

std::string EnforceModularPropReadings(const ModularPropDescriptor& Descriptor, ModularPropReadings& Readings)
{
    std::string Corrections {};
    auto Note = [&Corrections](const std::string& Text)
    {
        if (!Corrections.empty()) Corrections += "; ";
        Corrections += Text;
    };

    ModularPropReadings Enforced {};
    for (const ModularPropParameterDescriptor& Parameter : Descriptor.Parameters)
    {
        const std::string Name = std::string(Parameter.Name);
        const auto Entry = Readings.find(Name);
        const double Requested = Entry == Readings.end() ? Parameter.DefaultReading : Entry->second;
        double Clamped = std::clamp(Requested, Parameter.LowReading, Parameter.HighReading);
        if (Parameter.Kind == ModularPropParameterKind::Count)
        {
            Clamped = std::clamp(double(ResolveCount(Clamped)), Parameter.LowReading, Parameter.HighReading);
        }
        else if (Parameter.Kind == ModularPropParameterKind::Boolean)
        {
            Clamped = Clamped > 0.5 ? 1.0 : 0.0;
        }
        if (Entry == Readings.end()) Note(Name + " defaults to " + FormatReading(Clamped));
        else if (std::abs(Clamped - Requested) > 1.0e-9) Note(Name + " clamped to " + FormatReading(Clamped));
        Enforced[Name] = Clamped;
    }
    for (const auto& [Name, Reading] : Readings)
    {
        if (!Enforced.contains(Name)) Note(Name + " is not a control of " + std::string(Descriptor.Identifier) + " (dropped)");
        (void)Reading;
    }
    Readings = std::move(Enforced);
    return Corrections;
}

//------------------------------------------------------------------------------------------------------------------------
//                                                   COMPONENT BUILDING
//------------------------------------------------------------------------------------------------------------------------

SketcherDocument ConstructModularPropDocument(
    ModularPropOrdinal           Ordinal,
    const ModularPropReadings&   Readings,
    const ModularPropColourSet&  Colours,
    std::string&                 OutFailureDiagnostic)
{
    OutFailureDiagnostic.clear();
    const ModularPropDescriptor& Descriptor = RetrieveModularPropDescriptor(Ordinal);
    ModularPropReadings Enforced = Readings;
    (void)EnforceModularPropReadings(Descriptor, Enforced);

    ModularPropColourSet EnforcedColours = Colours;
    for (const ModularPropColourChannelDescriptor& Channel : Descriptor.ColourChannels)
    {
        const std::string Name = std::string(Channel.Name);
        if (!EnforcedColours.contains(Name) || EnforcedColours[Name].empty())
        {
            EnforcedColours[Name] = std::string(Channel.DefaultMatcap);
        }
    }

    SketcherDocument Document {};
    switch (Ordinal)
    {
    case ModularPropOrdinal::StraightStair: Document = GenerateStraightStair(Enforced, EnforcedColours, OutFailureDiagnostic); break;
    case ModularPropOrdinal::SpiralStair:   Document = GenerateSpiralStair(Enforced, EnforcedColours, OutFailureDiagnostic); break;
    case ModularPropOrdinal::GuardRailRun:  Document = GenerateGuardRailRun(Enforced, EnforcedColours, OutFailureDiagnostic); break;
    case ModularPropOrdinal::ShelvingBay:   Document = GenerateShelvingBay(Enforced, EnforcedColours, OutFailureDiagnostic); break;
    default:
        OutFailureDiagnostic = "unknown modular prop ordinal";
        return CreateSketcherDocument("Untitled");
    }

    if (OutFailureDiagnostic.empty() && (!Document.Summary.PresentCondition || Document.Tree.Steps.empty()))
    {
        OutFailureDiagnostic = std::string(Descriptor.Identifier) + ": the generator produced no body";
    }
    return Document;
}

SketcherDocument ConstructModularPropDocument(ModularPropOrdinal Ordinal, std::string& OutFailureDiagnostic)
{
    return ConstructModularPropDocument(Ordinal, ConstructModularPropReadings(Ordinal), ConstructModularPropColours(Ordinal), OutFailureDiagnostic);
}

double RecallModularComponentReading(const SketcherDocument& Document, const std::string& Name)
{
    const auto Entry = Document.ModularComponent.ParameterReadings.find(Name);
    if (Entry != Document.ModularComponent.ParameterReadings.end()) return Entry->second;
    const ModularPropDescriptor* Descriptor = FindModularPropDescriptor(Document.ModularComponent.PropIdentifier);
    if (Descriptor == nullptr) return 0.0;
    if (const ModularPropParameterDescriptor* Parameter = FindModularPropParameter(*Descriptor, Name)) return Parameter->DefaultReading;
    return 0.0;
}

SketcherCommandOutcome RebuildModularComponent(SketcherDocument& Document)
{
    SketcherCommandOutcome Outcome {};
    Outcome.Label = "Rebuild component";
    if (!Document.ModularComponent.PresentCondition)
    {
        Outcome.Refusal = "the open document is not a modular component";
        return Outcome;
    }
    const ModularPropDescriptor* Descriptor = FindModularPropDescriptor(Document.ModularComponent.PropIdentifier);
    if (Descriptor == nullptr)
    {
        Outcome.Refusal = "unknown component type '" + Document.ModularComponent.PropIdentifier + "'";
        return Outcome;
    }

    std::string Diagnostic {};
    SketcherDocument Fresh = ConstructModularPropDocument(
        Descriptor->Ordinal,
        Document.ModularComponent.ParameterReadings,
        Document.ModularComponent.ColourChannels,
        Diagnostic);
    if (!Diagnostic.empty())
    {
        Outcome.Refusal = Diagnostic;
        return Outcome;
    }
    return ApplyModularComponentChange(Document, std::move(Fresh), Outcome.Label);
}

SketcherCommandOutcome AssignModularComponentReading(SketcherDocument& Document, const std::string& Name, double Reading)
{
    SketcherCommandOutcome Outcome {};
    Outcome.Label = "Component · " + Name + " = " + FormatReading(Reading);
    if (!Document.ModularComponent.PresentCondition)
    {
        Outcome.Refusal = "the open document is not a modular component";
        return Outcome;
    }
    const ModularPropDescriptor* Descriptor = FindModularPropDescriptor(Document.ModularComponent.PropIdentifier);
    if (Descriptor == nullptr)
    {
        Outcome.Refusal = "unknown component type '" + Document.ModularComponent.PropIdentifier + "'";
        return Outcome;
    }
    const ModularPropParameterDescriptor* Parameter = FindModularPropParameter(*Descriptor, Name);
    if (Parameter == nullptr)
    {
        Outcome.Refusal = "'" + Name + "' is not a control of " + std::string(Descriptor->Identifier);
        return Outcome;
    }
    if (Reading < Parameter->LowReading || Reading > Parameter->HighReading)
    {
        Outcome.Refusal = std::string(Parameter->Caption) + " must stay between " + FormatReading(Parameter->LowReading) + " and " +
                          FormatReading(Parameter->HighReading) + " " + std::string(Parameter->UnitLabel);
        return Outcome;
    }

    ModularPropReadings Readings = Document.ModularComponent.ParameterReadings;
    Readings[Name]               = Reading;
    std::string Diagnostic {};
    SketcherDocument Fresh = ConstructModularPropDocument(
        Descriptor->Ordinal, Readings, Document.ModularComponent.ColourChannels, Diagnostic);
    if (!Diagnostic.empty())
    {
        Outcome.Refusal = Diagnostic;
        return Outcome;
    }
    return ApplyModularComponentChange(Document, std::move(Fresh), Outcome.Label);
}

SketcherCommandOutcome AssignModularComponentColour(SketcherDocument& Document, const std::string& Channel, const std::string& Matcap)
{
    SketcherCommandOutcome Outcome {};
    Outcome.Label = "Component · " + Channel + " → " + Matcap;
    if (!Document.ModularComponent.PresentCondition)
    {
        Outcome.Refusal = "the open document is not a modular component";
        return Outcome;
    }
    const ModularPropDescriptor* Descriptor = FindModularPropDescriptor(Document.ModularComponent.PropIdentifier);
    if (Descriptor == nullptr)
    {
        Outcome.Refusal = "unknown component type '" + Document.ModularComponent.PropIdentifier + "'";
        return Outcome;
    }
    if (FindModularPropColourChannel(*Descriptor, Channel) == nullptr)
    {
        Outcome.Refusal = "'" + Channel + "' is not a colour channel of " + std::string(Descriptor->Identifier);
        return Outcome;
    }

    ModularPropColourSet Colours = Document.ModularComponent.ColourChannels;
    Colours[Channel]             = Matcap;
    std::string Diagnostic {};
    SketcherDocument Fresh = ConstructModularPropDocument(
        Descriptor->Ordinal, Document.ModularComponent.ParameterReadings, Colours, Diagnostic);
    if (!Diagnostic.empty())
    {
        Outcome.Refusal = Diagnostic;
        return Outcome;
    }
    return ApplyModularComponentChange(Document, std::move(Fresh), Outcome.Label);
}

//------------------------------------------------------------------------------------------------------------------------
//                                                    LIBRARY FILES
//------------------------------------------------------------------------------------------------------------------------

std::string ResolveModularPropLibraryDirectory()
{
    return (std::filesystem::path(FRONTIER_REPO_ROOT_DIR) / "Content/SolidArc/ModularProps").generic_string();
}

std::string ResolveModularPropComponentPath(const ModularComponentHeader& Header)
{
    const ModularPropDescriptor* Descriptor = FindModularPropDescriptor(Header.PropIdentifier);
    if (Descriptor != nullptr)
    {
        return (std::filesystem::path(ResolveModularPropLibraryDirectory()) / std::string(Descriptor->ContainerFilename)).generic_string();
    }
    return (std::filesystem::path(ResolveModularPropLibraryDirectory()) / (Header.PropIdentifier + ".solidarc")).generic_string();
}

bool SaveModularComponent(const SketcherDocument& Document, const std::string& Path, std::string& OutDiagnostic)
{
    OutDiagnostic.clear();
    if (!Document.ModularComponent.PresentCondition)
    {
        OutDiagnostic = "the open document is not a modular component";
        return false;
    }
    if (Path.empty())
    {
        OutDiagnostic = "no target path for the component";
        return false;
    }
    std::error_code Failure;
    const std::filesystem::path Target = Path;
    if (Target.has_parent_path()) std::filesystem::create_directories(Target.parent_path(), Failure);
    if (!SaveSketcherDocument(Document, Path))
    {
        OutDiagnostic = "cannot write " + Path;
        return false;
    }
    return true;
}

} // namespace Frontier::Workspaces::Sketcher
