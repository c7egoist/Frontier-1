/*============================================================================================================================================
                                                      SOLIDARCCOMPONENT.CPP
============================================================================================================================================*/
// 🧩 Reusable SolidArc procedural-component validation and deterministic straight-stair B-rep construction

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcComponent.h"

#include "Engine/Workspaces/ParametricSketcher/Document/SketcherDocument.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace Frontier::Workspaces::Sketcher
{

namespace
{

using GeometrySpace::Parametric::FeatureCombination;
using GeometrySpace::Parametric::Vector3;

//------------------------------------------------------------------------------------------------------------------------
//                                                    PRIVATE FUNCTIONS
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] bool ValidateIdentifierCharacters(const std::string& Identifier) noexcept
{
    if (Identifier.empty()) return false;
    const unsigned char First = static_cast<unsigned char>(Identifier.front());
    if (std::isalpha(First) == 0 && Identifier.front() != '_') return false;
    return std::all_of(Identifier.begin() + 1, Identifier.end(), [](char Character)
    {
        const unsigned char Byte = static_cast<unsigned char>(Character);
        return std::isalnum(Byte) != 0 || Character == '_';
    });
}

[[nodiscard]] bool ResolveToggleReading(
    const SolidArcComponentDefinition& Definition,
    const std::string&                 Identifier,
    bool&                              OutEnabled) noexcept
{
    const SolidArcControl* Control = ResolveSolidArcControl(Definition, Identifier);
    if (Control == nullptr || Control->Category != SolidArcControlCategory::Toggle) return false;
    OutEnabled = Control->Scalar >= 0.5;
    return true;
}

[[nodiscard]] std::string ChannelMatcapName(const std::string& Identifier)
{
    return "SolidArcChannel." + Identifier;
}

[[nodiscard]] double ControlScalar(
    const SolidArcComponentDefinition& Definition,
    const char*                        Identifier) noexcept
{
    const SolidArcControl* Control = ResolveSolidArcControl(Definition, Identifier);
    return Control == nullptr ? 0.0 : Control->Scalar;
}

[[nodiscard]] bool ControlToggle(
    const SolidArcComponentDefinition& Definition,
    const char*                        Identifier) noexcept
{
    const SolidArcControl* Control = ResolveSolidArcControl(Definition, Identifier);
    return Control != nullptr && Control->Scalar >= 0.5;
}

void AssignBodyCaption(SketcherDocument& Document, const std::string& BodyKey, const std::string& Caption)
{
    if (BodyKey.empty()) return;
    Document.Captions[BodyKey] = Caption;
    for (SketcherBodyFigures& Figures : Document.Summary.Bodies)
    {
        if (Figures.Key == BodyKey) Figures.Caption = Caption;
    }
}

[[nodiscard]] std::string LatestBodyKey(const SketcherDocument& Document)
{
    return Document.Summary.Bodies.empty() ? std::string{} : Document.Summary.Bodies.back().Key;
}

[[nodiscard]] bool RegisterChannelBody(
    SketcherDocument& Document,
    const std::string& ChannelIdentifier,
    const std::string& BodyKey,
    const std::string& Caption,
    std::string&       OutFailureDiagnostic)
{
    if (BodyKey.empty())
    {
        OutFailureDiagnostic = Caption + ": construction produced no body";
        return false;
    }
    SolidArcColourChannel* Channel = ResolveSolidArcColourChannel(Document.Component, ChannelIdentifier);
    if (Channel == nullptr)
    {
        OutFailureDiagnostic = Caption + ": no colour channel named " + ChannelIdentifier;
        return false;
    }
    AssignBodyCaption(Document, BodyKey, Caption);
    Channel->BodyKeys.push_back(BodyKey);
    Document.Appearance.BodyMatcaps[BodyKey] = ChannelMatcapName(ChannelIdentifier);
    return true;
}

[[nodiscard]] bool ConstructBlockBody(
    SketcherDocument& Document,
    Vector3           Position,
    double            Width,
    double            Depth,
    double            Height,
    const std::string& ChannelIdentifier,
    const std::string& Caption,
    std::string&       OutFailureDiagnostic)
{
    SketcherConstructRequest Request {};
    Request.Kind        = SketcherConstructCategory::Block;
    Request.Combination = Document.Summary.PresentCondition ? FeatureCombination::Separate : FeatureCombination::New;
    Request.Position    = Position;
    Request.Width       = Width;
    Request.Depth       = Depth;
    Request.Height      = Height;
    const SketcherCommandOutcome Outcome = ConstructSketcherPrimitive(Document, Request);
    if (!Outcome.AcceptedCondition)
    {
        OutFailureDiagnostic = Caption + ": " + Outcome.Refusal;
        return false;
    }
    return RegisterChannelBody(Document, ChannelIdentifier, LatestBodyKey(Document), Caption, OutFailureDiagnostic);
}

[[nodiscard]] bool ConstructPostBody(
    SketcherDocument& Document,
    Vector3           Position,
    double            Radius,
    double            Height,
    const std::string& Caption,
    std::string&       OutFailureDiagnostic)
{
    SketcherConstructRequest Request {};
    Request.Kind        = SketcherConstructCategory::Cylinder;
    Request.Combination = FeatureCombination::Separate;
    Request.Position    = Position;
    Request.Radius      = Radius;
    Request.Height      = Height;
    Request.Axis        = 2;
    const SketcherCommandOutcome Outcome = ConstructSketcherPrimitive(Document, Request);
    if (!Outcome.AcceptedCondition)
    {
        OutFailureDiagnostic = Caption + ": " + Outcome.Refusal;
        return false;
    }
    return RegisterChannelBody(Document, "Railing", LatestBodyKey(Document), Caption, OutFailureDiagnostic);
}

[[nodiscard]] bool ConstructHandrailBody(
    SketcherDocument& Document,
    Vector3           Start,
    Vector3           End,
    double            Radius,
    const std::string& Caption,
    std::string&       OutFailureDiagnostic)
{
    const SketcherCommandOutcome CurveOutcome = DrawSketcherSpaceCurve(
        Document,
        { Start, End },
        false,
        GeometrySpace::Parametric::SketchSplineForm::Bezier,
        Caption + " Path");
    if (!CurveOutcome.AcceptedCondition)
    {
        OutFailureDiagnostic = Caption + " path: " + CurveOutcome.Refusal;
        return false;
    }
    const std::string PathLabel = Document.Tree.Steps.back().Label;
    Document.Appearance.HiddenCurves.insert(PathLabel);
    const SketcherCommandOutcome PipeOutcome = PipeSketcherPath(Document, PathLabel, Radius, FeatureCombination::Separate);
    if (!PipeOutcome.AcceptedCondition)
    {
        OutFailureDiagnostic = Caption + ": " + PipeOutcome.Refusal;
        return false;
    }
    return RegisterChannelBody(Document, "Railing", LatestBodyKey(Document), Caption, OutFailureDiagnostic);
}

[[nodiscard]] bool ConstructRailingSide(
    SketcherDocument& Document,
    const SolidArcComponentDefinition& Definition,
    double            SideSign,
    const char*       SideCaption,
    std::string&      OutFailureDiagnostic)
{
    const double StepRun       = ControlScalar(Definition, "StepRun");
    const double StepWidth     = ControlScalar(Definition, "StepWidth");
    const double StepThickness = ControlScalar(Definition, "StepThickness");
    const double StepRise      = ControlScalar(Definition, "StepRise");
    const int    StepCount     = static_cast<int>(std::llround(ControlScalar(Definition, "StepCount")));
    const double RailHeight    = ControlScalar(Definition, "RailHeight");
    const double RailRadius    = ControlScalar(Definition, "RailRadius");
    const double PostSpacing   = ControlScalar(Definition, "PostSpacing");
    const int    StepStride    = std::max(1, static_cast<int>(std::llround(PostSpacing / StepRun)));
    const double SideY         = SideSign * std::max(0.0, 0.5 * StepWidth - 1.25 * RailRadius);

    std::vector<int> PostSteps;
    for (int StepIndex = 0; StepIndex < StepCount; StepIndex += StepStride) PostSteps.push_back(StepIndex);
    if (PostSteps.empty() || PostSteps.back() != StepCount - 1) PostSteps.push_back(StepCount - 1);

    for (int StepIndex : PostSteps)
    {
        const Vector3 Base {
            (static_cast<double>(StepIndex) + 0.5) * StepRun,
            SideY,
            static_cast<double>(StepIndex) * StepRise + StepThickness,
        };
        const std::string Caption = std::string(SideCaption) + " Post " + std::to_string(StepIndex + 1);
        if (!ConstructPostBody(Document, Base, RailRadius, RailHeight, Caption, OutFailureDiagnostic)) return false;
    }

    const Vector3 RailStart {
        0.5 * StepRun,
        SideY,
        StepThickness + RailHeight,
    };
    const Vector3 RailEnd {
        (static_cast<double>(StepCount) - 0.5) * StepRun,
        SideY,
        static_cast<double>(StepCount - 1) * StepRise + StepThickness + RailHeight,
    };
    return ConstructHandrailBody(
        Document,
        RailStart,
        RailEnd,
        RailRadius,
        std::string(SideCaption) + " Handrail",
        OutFailureDiagnostic);
}

[[nodiscard]] SketcherDocument ConstructStraightStairDocument(
    const SolidArcComponentDefinition& Definition,
    std::string&                       OutFailureDiagnostic)
{
    SketcherDocument Document = CreateSketcherDocument(Definition.Caption.empty() ? Definition.Identifier : Definition.Caption);
    Document.Component        = Definition;
    Document.Tree.Description = "Procedural straight stair with optional left and right railing";
    for (SolidArcColourChannel& Channel : Document.Component.ColourChannels) Channel.BodyKeys.clear();

    for (const SolidArcColourChannel& Channel : Document.Component.ColourChannels)
    {
        SketcherColourMatcap Matcap {};
        Matcap.Name             = ChannelMatcapName(Channel.Identifier);
        Matcap.Caption          = Channel.Caption;
        Matcap.DisplayRgba      = Channel.DisplayRgba;
        Matcap.Roughness        = Channel.Roughness;
        Matcap.MetallicFraction = Channel.MetallicFraction;
        Document.Appearance.ColourMatcaps.push_back(std::move(Matcap));
    }
    Document.Appearance.BodyMatcap = ChannelMatcapName("Treads");

    const double StepRun       = ControlScalar(Definition, "StepRun");
    const double StepWidth     = ControlScalar(Definition, "StepWidth");
    const double StepThickness = ControlScalar(Definition, "StepThickness");
    const double StepRise      = ControlScalar(Definition, "StepRise");
    const int    StepCount     = static_cast<int>(std::llround(ControlScalar(Definition, "StepCount")));

    for (int StepIndex = 0; StepIndex < StepCount; ++StepIndex)
    {
        const Vector3 Position {
            static_cast<double>(StepIndex) * StepRun,
            -0.5 * StepWidth,
            static_cast<double>(StepIndex) * StepRise,
        };
        const std::string Caption = "Tread " + std::to_string(StepIndex + 1);
        if (!ConstructBlockBody(
                Document,
                Position,
                StepRun,
                StepWidth,
                StepThickness,
                "Treads",
                Caption,
                OutFailureDiagnostic))
        {
            return Document;
        }
    }

    if (ControlToggle(Definition, "RailingEnabled"))
    {
        if (ControlToggle(Definition, "LeftRailingEnabled") &&
            !ConstructRailingSide(Document, Definition, 1.0, "Left", OutFailureDiagnostic))
        {
            return Document;
        }
        if (ControlToggle(Definition, "RightRailingEnabled") &&
            !ConstructRailingSide(Document, Definition, -1.0, "Right", OutFailureDiagnostic))
        {
            return Document;
        }
    }

    Document.Selection = {};
    Document.UndoEntries.clear();
    Document.RedoEntries.clear();
    if (!Document.Summary.PresentCondition || !Document.Summary.SoundCondition)
    {
        OutFailureDiagnostic = "StraightStair: generated B-rep bodies did not pass the manifold audit";
    }
    return Document;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                    PUBLIC FUNCTIONS
//------------------------------------------------------------------------------------------------------------------------

SolidArcComponentDefinition CreateSolidArcStraightStairDefinition()
{
    SolidArcComponentDefinition Definition {};
    Definition.Identifier          = "StraightStair";
    Definition.Caption             = "Straight Stair";
    Definition.Category            = "Architecture";
    Definition.GeneratorIdentifier = SolidArcStraightStairGenerator;
    Definition.GeneratorVersion    = 1u;
    Definition.Controls = {
        { "StepRun",              "Step run",       SolidArcControlCategory::Length, 0.28,  0.15, 0.60, 0.005, "m", "Steps",   {}, true },
        { "StepWidth",            "Step width",     SolidArcControlCategory::Length, 1.20,  0.50, 4.00, 0.010, "m", "Steps",   {}, true },
        { "StepThickness",        "Step thickness", SolidArcControlCategory::Length, 0.055, 0.02, 0.20, 0.002, "m", "Steps",   {}, true },
        { "StepRise",             "Step rise",      SolidArcControlCategory::Length, 0.18,  0.10, 0.25, 0.002, "m", "Steps",   {}, true },
        { "StepCount",            "Step count",     SolidArcControlCategory::Whole,  12.0,  2.0, 40.0, 1.0,   {},  "Steps",   {}, true },
        { "RailingEnabled",       "Railing",        SolidArcControlCategory::Toggle, 1.0,   0.0,  1.0,  1.0,   {},  "Railing", {}, true },
        { "LeftRailingEnabled",   "Left side",      SolidArcControlCategory::Toggle, 1.0,   0.0,  1.0,  1.0,   {},  "Railing", "RailingEnabled", true },
        { "RightRailingEnabled",  "Right side",     SolidArcControlCategory::Toggle, 1.0,   0.0,  1.0,  1.0,   {},  "Railing", "RailingEnabled", true },
        { "RailHeight",           "Rail height",    SolidArcControlCategory::Length, 0.95,  0.70, 1.40, 0.010, "m", "Railing", "RailingEnabled", true },
        { "RailRadius",           "Rail radius",    SolidArcControlCategory::Length, 0.025, 0.01, 0.08, 0.001, "m", "Railing", "RailingEnabled", true },
        { "PostSpacing",          "Post spacing",   SolidArcControlCategory::Length, 0.84,  0.30, 2.00, 0.010, "m", "Railing", "RailingEnabled", true },
    };
    Definition.ColourChannels = {
        { "Treads",  "Treads",  { 0.42f, 0.18f, 0.07f, 1.0f }, 0.48f, 0.0f, {}, {}, true },
        { "Railing", "Railing", { 0.10f, 0.12f, 0.15f, 1.0f }, 0.22f, 0.85f, {}, "RailingEnabled", true },
    };
    return Definition;
}

const SolidArcControl* ResolveSolidArcControl(
    const SolidArcComponentDefinition& Definition,
    const std::string&                 Identifier) noexcept
{
    const auto Found = std::find_if(Definition.Controls.begin(), Definition.Controls.end(), [&](const SolidArcControl& Control)
    {
        return Control.Identifier == Identifier;
    });
    return Found == Definition.Controls.end() ? nullptr : &*Found;
}

SolidArcControl* ResolveSolidArcControl(
    SolidArcComponentDefinition& Definition,
    const std::string&           Identifier) noexcept
{
    const auto Found = std::find_if(Definition.Controls.begin(), Definition.Controls.end(), [&](const SolidArcControl& Control)
    {
        return Control.Identifier == Identifier;
    });
    return Found == Definition.Controls.end() ? nullptr : &*Found;
}

const SolidArcColourChannel* ResolveSolidArcColourChannel(
    const SolidArcComponentDefinition& Definition,
    const std::string&                 Identifier) noexcept
{
    const auto Found = std::find_if(Definition.ColourChannels.begin(), Definition.ColourChannels.end(), [&](const SolidArcColourChannel& Channel)
    {
        return Channel.Identifier == Identifier;
    });
    return Found == Definition.ColourChannels.end() ? nullptr : &*Found;
}

SolidArcColourChannel* ResolveSolidArcColourChannel(
    SolidArcComponentDefinition& Definition,
    const std::string&           Identifier) noexcept
{
    const auto Found = std::find_if(Definition.ColourChannels.begin(), Definition.ColourChannels.end(), [&](const SolidArcColourChannel& Channel)
    {
        return Channel.Identifier == Identifier;
    });
    return Found == Definition.ColourChannels.end() ? nullptr : &*Found;
}

bool QuerySolidArcControlVisible(
    const SolidArcComponentDefinition& Definition,
    const SolidArcControl&             Control) noexcept
{
    if (Control.VisibilityControl.empty()) return true;
    bool Enabled = false;
    return ResolveToggleReading(Definition, Control.VisibilityControl, Enabled) && Enabled == Control.VisibilityEnabled;
}

bool QuerySolidArcColourChannelVisible(
    const SolidArcComponentDefinition& Definition,
    const SolidArcColourChannel&       Channel) noexcept
{
    if (Channel.VisibilityControl.empty()) return true;
    bool Enabled = false;
    return ResolveToggleReading(Definition, Channel.VisibilityControl, Enabled) && Enabled == Channel.VisibilityEnabled;
}

std::string ValidateSolidArcComponentDefinition(const SolidArcComponentDefinition& Definition)
{
    if (!Definition.PresentCondition()) return {};
    if (!ValidateIdentifierCharacters(Definition.Identifier)) return "Component.Identifier must be a stable identifier";
    if (Definition.Caption.empty()) return "Component.Caption cannot be empty";
    if (Definition.Category.empty()) return "Component.Category cannot be empty";
    if (Definition.GeneratorIdentifier.empty()) return "Component.GeneratorIdentifier cannot be empty";
    if (Definition.GeneratorVersion == 0u) return "Component.GeneratorVersion must be positive";

    std::set<std::string> ControlIdentifiers;
    for (const SolidArcControl& Control : Definition.Controls)
    {
        if (!ValidateIdentifierCharacters(Control.Identifier)) return "Component control identifier is invalid: " + Control.Identifier;
        if (!ControlIdentifiers.insert(Control.Identifier).second) return "Component control is named twice: " + Control.Identifier;
        if (Control.Caption.empty()) return "Component control has no caption: " + Control.Identifier;
        if (!std::isfinite(Control.Scalar) || !std::isfinite(Control.Minimum) || !std::isfinite(Control.Maximum) ||
            !std::isfinite(Control.Increment))
        {
            return "Component control contains a non-finite number: " + Control.Identifier;
        }
        if (Control.Minimum > Control.Maximum || Control.Scalar < Control.Minimum || Control.Scalar > Control.Maximum)
            return "Component control lies outside its range: " + Control.Identifier;
        if (!(Control.Increment > 0.0)) return "Component control increment must be positive: " + Control.Identifier;
        if (Control.Category == SolidArcControlCategory::Whole && std::abs(Control.Scalar - std::round(Control.Scalar)) > 1.0e-9)
            return "Whole-number component control is fractional: " + Control.Identifier;
        if (Control.Category == SolidArcControlCategory::Toggle && Control.Scalar != 0.0 && Control.Scalar != 1.0)
            return "Toggle component control must be zero or one: " + Control.Identifier;
    }

    const auto ValidateVisibility = [&](const std::string& Source, const std::string& Owner) -> std::string
    {
        if (Source.empty()) return {};
        const SolidArcControl* Toggle = ResolveSolidArcControl(Definition, Source);
        if (Toggle == nullptr) return Owner + " references a missing visibility control: " + Source;
        if (Toggle->Category != SolidArcControlCategory::Toggle) return Owner + " visibility source is not a toggle: " + Source;
        return {};
    };
    for (const SolidArcControl& Control : Definition.Controls)
    {
        if (const std::string Refusal = ValidateVisibility(Control.VisibilityControl, "Component control " + Control.Identifier); !Refusal.empty())
            return Refusal;
    }

    std::set<std::string> ChannelIdentifiers;
    for (const SolidArcColourChannel& Channel : Definition.ColourChannels)
    {
        if (!ValidateIdentifierCharacters(Channel.Identifier)) return "Component colour-channel identifier is invalid: " + Channel.Identifier;
        if (!ChannelIdentifiers.insert(Channel.Identifier).second) return "Component colour channel is named twice: " + Channel.Identifier;
        if (Channel.Caption.empty()) return "Component colour channel has no caption: " + Channel.Identifier;
        for (float Reading : Channel.DisplayRgba)
        {
            if (!std::isfinite(Reading) || Reading < 0.0f || Reading > 1.0f)
                return "Component colour channel RGBA lies outside zero to one: " + Channel.Identifier;
        }
        if (!std::isfinite(Channel.Roughness) || Channel.Roughness < 0.0f || Channel.Roughness > 1.0f)
            return "Component colour-channel roughness lies outside zero to one: " + Channel.Identifier;
        if (!std::isfinite(Channel.MetallicFraction) || Channel.MetallicFraction < 0.0f || Channel.MetallicFraction > 1.0f)
            return "Component colour-channel metallic fraction lies outside zero to one: " + Channel.Identifier;
        if (const std::string Refusal = ValidateVisibility(Channel.VisibilityControl, "Component colour channel " + Channel.Identifier); !Refusal.empty())
            return Refusal;
        std::set<std::string> UniqueBodies;
        for (const std::string& BodyKey : Channel.BodyKeys)
        {
            if (BodyKey.empty()) return "Component colour channel contains an empty body key: " + Channel.Identifier;
            if (!UniqueBodies.insert(BodyKey).second) return "Component colour channel repeats body key " + BodyKey;
        }
    }
    return {};
}

SketcherDocument ConstructSolidArcComponentDocument(
    const SolidArcComponentDefinition& Definition,
    std::string&                       OutFailureDiagnostic)
{
    OutFailureDiagnostic = ValidateSolidArcComponentDefinition(Definition);
    if (!OutFailureDiagnostic.empty()) return CreateSketcherDocument(Definition.Caption);
    if (Definition.GeneratorIdentifier == SolidArcStraightStairGenerator && Definition.GeneratorVersion == 1u)
        return ConstructStraightStairDocument(Definition, OutFailureDiagnostic);
    OutFailureDiagnostic = "No SolidArc component constructor registered for " + Definition.GeneratorIdentifier +
                           " version " + std::to_string(Definition.GeneratorVersion);
    return CreateSketcherDocument(Definition.Caption);
}

} // namespace Frontier::Workspaces::Sketcher
