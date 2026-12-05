/*============================================================================================================================================
                                                    SOLIDARCMODULARCOMPONENT.CPP
============================================================================================================================================*/
// 🧩 Modular component registry, dual-gated visibility evaluation, atomic re-authoring, colour channels & .solidarc presets

#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcModularComponent.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcArchitecturalProps.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcWorkshopProps.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcProductionEquipment.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SketcherDocument.h"
#include "Engine/Codecs/SolidArcContainerCodec.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <fstream>
#include <set>
#include <system_error>
#include <utility>

namespace Frontier::Workspaces::Sketcher
{

namespace
{

[[nodiscard]] double ElapsedMilliseconds(std::chrono::steady_clock::time_point Start) noexcept
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count();
}

[[nodiscard]] const ModularControlDescriptor* FindControlDescriptor(
    const ModularComponentDescriptor& Descriptor,
    const SolidArcModularInstance&    Instance,
    std::string_view                  Key) noexcept
{
    for (const ModularControlDescriptor& Control : Descriptor.Controls)
        if (Control.Key == Key) return &Control;
    for (const ModularControlDescriptor& Control : Instance.CustomControls)
        if (Control.Key == Key) return &Control;
    return nullptr;
}

[[nodiscard]] bool RuleSatisfiedCondition(ModularVisibilityRule Rule, double Reading, double Threshold) noexcept
{
    switch (Rule)
    {
    case ModularVisibilityRule::Always:    return true;
    case ModularVisibilityRule::Equals:    return std::abs(Reading - Threshold) <= 1.0e-9;
    case ModularVisibilityRule::NotEquals: return std::abs(Reading - Threshold) > 1.0e-9;
    case ModularVisibilityRule::AtLeast:   return Reading + 1.0e-9 >= Threshold;
    }
    return true;
}

[[nodiscard]] std::string TrimAscii(std::string_view Text)
{
    size_t Begin = 0u;
    size_t End   = Text.size();
    while (Begin < End && (Text[Begin] == ' ' || Text[Begin] == '\t' || Text[Begin] == '\r')) ++Begin;
    while (End > Begin && (Text[End - 1u] == ' ' || Text[End - 1u] == '\t' || Text[End - 1u] == '\r')) --End;
    return std::string(Text.substr(Begin, End - Begin));
}

[[nodiscard]] std::string UnquoteTomlString(std::string_view Text)
{
    const std::string Trimmed = TrimAscii(Text);
    if (Trimmed.size() < 2u) return {};
    const char Quote = Trimmed.front();
    if ((Quote != '\'' && Quote != '"') || Trimmed.back() != Quote) return {};
    const std::string_view Body(Trimmed.data() + 1u, Trimmed.size() - 2u);
    if (Quote == '\'') return std::string(Body);                                             // TOML literal string (no escapes)
    std::string Decoded;
    Decoded.reserve(Body.size());
    for (size_t Index = 0u; Index < Body.size(); ++Index)
    {
        if (Body[Index] == '\\' && Index + 1u < Body.size())
        {
            const char Next = Body[++Index];
            Decoded.push_back(Next == 'n' ? '\n' : Next == 't' ? '\t' : Next);
        }
        else Decoded.push_back(Body[Index]);
    }
    return Decoded;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                   READING ACCESSORS
//------------------------------------------------------------------------------------------------------------------------

double SolidArcModularInstance::QueryReading(std::string_view Key, double Fallback) const noexcept
{
    for (const ModularControlReading& Entry : Readings)
        if (Entry.Key == Key) return Entry.Reading;
    return Fallback;
}

bool SolidArcModularInstance::QueryToggle(std::string_view Key, bool Fallback) const noexcept
{
    return QueryReading(Key, Fallback ? 1.0 : 0.0) >= 0.5;
}

int SolidArcModularInstance::QueryCount(std::string_view Key, int Fallback) const noexcept
{
    return static_cast<int>(std::llround(QueryReading(Key, double(Fallback))));
}

void SolidArcModularInstance::AssignReading(std::string_view Key, double Reading)
{
    for (ModularControlReading& Entry : Readings)
    {
        if (Entry.Key == Key)
        {
            Entry.Reading = Reading;
            return;
        }
    }
    Readings.push_back(ModularControlReading{ std::string(Key), Reading });
    std::sort(Readings.begin(), Readings.end(), [](const ModularControlReading& A, const ModularControlReading& B)
    {
        return A.Key < B.Key;
    });
}

//------------------------------------------------------------------------------------------------------------------------
//                                                 DESCRIPTOR REGISTRY
//------------------------------------------------------------------------------------------------------------------------

const std::vector<ModularComponentDescriptor>& QueryModularComponentDescriptors()
{
    static const std::vector<ModularComponentDescriptor> Registry = []
    {
        std::vector<ModularComponentDescriptor> All = QueryArchitecturalPropDescriptors();
        std::vector<ModularComponentDescriptor> Workshop = QueryWorkshopPropDescriptors();
        All.insert(All.end(),
                   std::make_move_iterator(Workshop.begin()),
                   std::make_move_iterator(Workshop.end()));

        for (const ProductionEquipmentDescriptor& Equipment : QueryProductionEquipmentDescriptors())
        {
            ModularComponentDescriptor D {};
            D.GeneratorId        = "Production." + std::string(Equipment.Identifier);
            D.Caption            = std::string(Equipment.Identifier);
            D.Category           = "Production";
            D.Summary            = std::string(Equipment.EngineeringSummary);
            D.OrbitYawRadians    = Equipment.OrbitYawRadians;
            D.OrbitPitchRadians  = Equipment.OrbitPitchRadians;
            D.ProductionOrdinal  = static_cast<int>(Equipment.Ordinal);
            All.push_back(std::move(D));
        }
        return All;
    }();
    return Registry;
}

const ModularComponentDescriptor* FindModularComponentDescriptor(std::string_view GeneratorId) noexcept
{
    for (const ModularComponentDescriptor& Descriptor : QueryModularComponentDescriptors())
        if (Descriptor.GeneratorId == GeneratorId) return &Descriptor;
    return nullptr;
}

//------------------------------------------------------------------------------------------------------------------------
//                                            CONDITIONAL VISIBILITY & NORMALIZATION
//------------------------------------------------------------------------------------------------------------------------

bool QueryModularControlVisible(
    const ModularComponentDescriptor& Descriptor,
    const ModularControlDescriptor&   Control,
    const SolidArcModularInstance&    Instance,
    uint32_t                          Depth) noexcept
{
    if (Control.Visibility == ModularVisibilityRule::Always && Control.GatingKey.empty()) return true;
    if (Depth >= 8u) return false;

    auto EvaluateGate = [&](const std::string& GatingKey, ModularVisibilityRule Rule, double Threshold) noexcept -> bool
    {
        if (GatingKey.empty()) return true;
        const ModularControlDescriptor* Gate = FindControlDescriptor(Descriptor, Instance, GatingKey);
        if (!Gate) return false;
        if (!QueryModularControlVisible(Descriptor, *Gate, Instance, Depth + 1u)) return false;
        const double Reading = Instance.QueryReading(GatingKey, Gate->DefaultReading);
        return RuleSatisfiedCondition(Rule, Reading, Threshold);
    };

    if (!EvaluateGate(Control.GatingKey, Control.Visibility, Control.GatingReading)) return false;
    if (!Control.SecondaryGatingKey.empty())
        return EvaluateGate(Control.SecondaryGatingKey, ModularVisibilityRule::Equals, Control.SecondaryGatingReading);
    return true;
}

SolidArcModularInstance ConstructDefaultModularInstance(std::string_view GeneratorId)
{
    SolidArcModularInstance Instance {};
    Instance.ActiveCondition = true;
    Instance.GeneratorId     = std::string(GeneratorId);
    Instance.SchemaVersion   = SolidArcModularSchemaVersion;
    if (const ModularComponentDescriptor* Descriptor = FindModularComponentDescriptor(GeneratorId))
    {
        Instance.PresetName = Descriptor->Caption;
        NormalizeModularReadings(*Descriptor, Instance);
    }
    return Instance;
}

void NormalizeModularReadings(const ModularComponentDescriptor& Descriptor, SolidArcModularInstance& Instance)
{
    std::vector<ModularControlReading> Normalized;
    std::set<std::string>              Seen;
    auto ClampOne = [&](const ModularControlDescriptor& Control)
    {
        if (!Seen.insert(Control.Key).second) return;
        double Reading = Instance.QueryReading(Control.Key, Control.DefaultReading);
        if (!std::isfinite(Reading)) Reading = Control.DefaultReading;
        const double Low  = std::min(Control.Minimum, Control.Maximum);
        const double High = std::max(Control.Minimum, Control.Maximum);
        Reading = std::clamp(Reading, Low, High);
        if (Control.Category == ModularControlCategory::Count ||
            Control.Category == ModularControlCategory::Toggle ||
            Control.Category == ModularControlCategory::Choice)
        {
            Reading = double(std::llround(Reading));
        }
        if (Control.Category == ModularControlCategory::Choice && !Control.ChoiceLabels.empty())
            Reading = std::clamp(Reading, 0.0, double(Control.ChoiceLabels.size() - 1u));
        Normalized.push_back(ModularControlReading{ Control.Key, Reading });
    };

    for (const ModularControlDescriptor& Control : Descriptor.Controls)     ClampOne(Control);
    for (const ModularControlDescriptor& Control : Instance.CustomControls) ClampOne(Control);
    for (const ModularControlReading& Extra : Instance.Readings)
        if (Seen.insert(Extra.Key).second && std::isfinite(Extra.Reading)) Normalized.push_back(Extra);

    std::sort(Normalized.begin(), Normalized.end(), [](const ModularControlReading& A, const ModularControlReading& B)
    {
        return A.Key < B.Key;
    });
    Instance.Readings = std::move(Normalized);
}

//------------------------------------------------------------------------------------------------------------------------
//                                           DOCUMENT CONSTRUCTION & RE-AUTHORING
//------------------------------------------------------------------------------------------------------------------------

SketcherDocument ConstructModularComponentDocument(
    const SolidArcModularInstance& Instance,
    const SketcherAppearance*      SavedAppearance,
    std::string&                   OutDiagnostic)
{
    OutDiagnostic.clear();
    const ModularComponentDescriptor* Descriptor = FindModularComponentDescriptor(Instance.GeneratorId);
    if (!Descriptor && Instance.GeneratorId != "Custom.TreeVariables")
    {
        OutDiagnostic = "Unknown modular generator: " + Instance.GeneratorId;
        return CreateSketcherDocument(Instance.PresetName);
    }

    SolidArcModularInstance Normalized = Instance;
    Normalized.ActiveCondition = true;
    if (Normalized.PresetName.empty())
        Normalized.PresetName = Descriptor ? Descriptor->Caption : std::string("Modular Component");

    SketcherDocument Document;
    if (Descriptor && Descriptor->ProductionOrdinal >= 0)
    {
        Document = ConstructProductionEquipmentDocument(
            static_cast<ProductionEquipmentOrdinal>(Descriptor->ProductionOrdinal), OutDiagnostic);
        if (!OutDiagnostic.empty()) return Document;
        Document.Modular = Normalized;
        Document.Title     = Normalized.PresetName;
        Document.Tree.Name = Normalized.PresetName;
        return Document;
    }

    Document = CreateSketcherDocument(Normalized.PresetName);
    Document.Modular = Normalized;
    if (Descriptor)
    {
        NormalizeModularReadings(*Descriptor, Document.Modular);
        Document.Appearance.ColourChannels = Descriptor->ColourChannels;
        Document.Tree.Description          = Descriptor->Summary;
    }

    if (SavedAppearance)
    {
        // Preserve user colour overrides on matching channel names while refreshing any newly added factory channels.
        for (SketcherColourChannel& Channel : Document.Appearance.ColourChannels)
        {
            for (const SketcherColourChannel& Saved : SavedAppearance->ColourChannels)
            {
                if (Saved.Name == Channel.Name)
                {
                    Channel = Saved;
                    break;
                }
            }
        }
        Document.Appearance.BodyMatcap  = SavedAppearance->BodyMatcap;
        Document.Appearance.BodyMatcaps = SavedAppearance->BodyMatcaps;
        Document.Appearance.FaceMatcaps = SavedAppearance->FaceMatcaps;
    }

    const std::string_view Id = Document.Modular.GeneratorId;
    if (Id.starts_with("Architectural."))
    {
        PopulateArchitecturalPropDocument(Document, OutDiagnostic);
    }
    else if (Id.starts_with("Workshop."))
    {
        PopulateWorkshopPropDocument(Document, OutDiagnostic);
    }
    else if (Id == "Custom.TreeVariables" && SavedAppearance)
    {
        Document.Appearance = *SavedAppearance;
    }

    if (!OutDiagnostic.empty()) return Document;

    // Re-apply persisted body/face channel assignments on top of factory defaults.
    if (SavedAppearance)
    {
        for (const auto& [BodyKey, ChannelName] : SavedAppearance->BodyColourChannels)
            Document.Appearance.BodyColourChannels[BodyKey] = ChannelName;
        for (const auto& [FaceName, ChannelName] : SavedAppearance->FaceColourChannels)
            Document.Appearance.FaceColourChannels[FaceName] = ChannelName;
    }
    Document.Selection = {};
    return Document;
}

SketcherCommandOutcome ReauthorModularComponent(
    SketcherDocument&             Document,
    const SolidArcModularInstance& Instance,
    const std::string&            HistoryLabel,
    bool                          PushUndo)
{
    const auto Start = std::chrono::steady_clock::now();
    SketcherCommandOutcome Outcome {};
    Outcome.Label = HistoryLabel;

    if (Instance.GeneratorId == "Custom.TreeVariables")
    {
        GeometrySpace::Parametric::FeatureTree UpdatedTree = Document.Tree;
        for (GeometrySpace::Parametric::FeatureParameter& Parameter : UpdatedTree.Parameters)
        {
            if (!SketcherUserVariableCondition(Parameter)) continue;
            Parameter.Value = Instance.QueryReading(Parameter.Name, Parameter.Value);
        }
        SolidArcModularInstance NextModular = Instance;
        NextModular.ActiveCondition = true;
        Outcome = ReplaceSketcherTree(Document, std::move(UpdatedTree), Document.Captions, HistoryLabel);
        if (Outcome.AcceptedCondition) Document.Modular = NextModular;
        return Outcome;
    }

    std::string Diagnostic;
    SketcherDocument Fresh = ConstructModularComponentDocument(Instance, &Document.Appearance, Diagnostic);
    if (!Diagnostic.empty())
    {
        Outcome.Refusal      = Diagnostic;
        Outcome.Milliseconds = ElapsedMilliseconds(Start);
        return Outcome;
    }

    Fresh.Title = Document.Title;
    Fresh.DrawingSheet      = Document.DrawingSheet;
    Fresh.ImagePlanes       = Document.ImagePlanes;
    Fresh.ReferenceSurfaces = Document.ReferenceSurfaces;
    Fresh.ReferenceRevision = Document.ReferenceRevision;
    Fresh.PreviewPngBytes   = Document.PreviewPngBytes;

    SketcherCommandOutcome Staged {};
    Staged.Label             = HistoryLabel;
    Staged.AcceptedCondition = true;
    Outcome = AdoptSketcherPreview(Document, std::move(Fresh), Staged);
    if (!PushUndo && Document.UndoEntries.size() >= 2u)
    {
        Document.UndoEntries.pop_back();
        Document.UndoEntries.back().Label = HistoryLabel;
    }
    Outcome.Milliseconds = ElapsedMilliseconds(Start);
    return Outcome;
}

//------------------------------------------------------------------------------------------------------------------------
//                                                   COLOUR CHANNELS
//------------------------------------------------------------------------------------------------------------------------

SketcherCommandOutcome ReconfigureSketcherColourChannel(
    SketcherDocument&            Document,
    const SketcherColourChannel& Channel)
{
    const auto Start = std::chrono::steady_clock::now();
    SketcherCommandOutcome Outcome {};
    Outcome.Label = "Colour channel " + Channel.Caption;
    if (Channel.Name.empty())
    {
        Outcome.Refusal = "Colour channel name is empty";
        return Outcome;
    }

    bool FoundCondition = false;
    for (SketcherColourChannel& Existing : Document.Appearance.ColourChannels)
    {
        if (Existing.Name == Channel.Name)
        {
            FoundCondition = true;
            break;
        }
    }
    if (!FoundCondition && Document.Appearance.ColourChannels.size() >= SketcherColourChannelLimit)
    {
        Outcome.Refusal = "Colour channel limit (255) reached";
        return Outcome;
    }

    SketcherHistoryEntry Before {
        Document.Tree, Document.Captions, Outcome.Label, Document.Appearance, true,
        std::make_shared<const GeometrySpace::Parametric::RegenerationCache>(Document.Replay),
        Document.SummaryCheckpoint, Document.Summary, Document.Dimensions, Document.Modular
    };

    SketcherColourChannel Sanitized = Channel;
    if (Sanitized.Caption.empty()) Sanitized.Caption = Sanitized.Name;
    for (float& Component : Sanitized.LinearRgb) Component = std::clamp(Component, 0.0f, 1.0f);
    Sanitized.Metallic  = std::clamp(Sanitized.Metallic, 0.0f, 1.0f);
    Sanitized.Roughness = std::clamp(Sanitized.Roughness, 0.0f, 1.0f);
    Sanitized.Emissive  = std::max(0.0f, Sanitized.Emissive);

    if (FoundCondition)
    {
        for (SketcherColourChannel& Existing : Document.Appearance.ColourChannels)
            if (Existing.Name == Sanitized.Name) Existing = Sanitized;
    }
    else
    {
        Document.Appearance.ColourChannels.push_back(std::move(Sanitized));
    }

    Document.UndoEntries.push_back(std::move(Before));
    Document.RedoEntries.clear();
    Outcome.AcceptedCondition = true;
    Outcome.Milliseconds      = ElapsedMilliseconds(Start);
    return Outcome;
}

SketcherCommandOutcome AssignSketcherColourChannel(
    SketcherDocument&  Document,
    const std::string& ChannelName)
{
    const auto Start = std::chrono::steady_clock::now();
    SketcherCommandOutcome Outcome {};
    Outcome.Label = "Colour channel → " + (ChannelName.empty() ? std::string("none") : ChannelName);
    if (!ChannelName.empty() && SketcherColourChannelSlot(Document.Appearance, ChannelName) == 0u)
    {
        Outcome.Refusal = "No colour channel named " + ChannelName;
        return Outcome;
    }
    if (Document.Selection.Faces.empty() && Document.Selection.Bodies.empty())
    {
        Outcome.Refusal = "Select faces or bodies first";
        return Outcome;
    }

    SketcherHistoryEntry Before {
        Document.Tree, Document.Captions, Outcome.Label, Document.Appearance, true,
        std::make_shared<const GeometrySpace::Parametric::RegenerationCache>(Document.Replay),
        Document.SummaryCheckpoint, Document.Summary, Document.Dimensions, Document.Modular
    };

    for (const std::string& Face : Document.Selection.Faces)
    {
        if (ChannelName.empty()) Document.Appearance.FaceColourChannels.erase(Face);
        else                     Document.Appearance.FaceColourChannels[Face] = ChannelName;
    }
    for (const std::string& Body : Document.Selection.Bodies)
    {
        if (ChannelName.empty()) Document.Appearance.BodyColourChannels.erase(Body);
        else                     Document.Appearance.BodyColourChannels[Body] = ChannelName;
    }

    Document.UndoEntries.push_back(std::move(Before));
    Document.RedoEntries.clear();
    Outcome.AcceptedCondition = true;
    Outcome.Milliseconds      = ElapsedMilliseconds(Start);
    return Outcome;
}

//------------------------------------------------------------------------------------------------------------------------
//                                           USER CAD CAPTURE & PRESET LIBRARY
//------------------------------------------------------------------------------------------------------------------------

SolidArcModularInstance CaptureDocumentAsModularComponent(
    const SketcherDocument& Document,
    const std::string&      PresetName)
{
    SolidArcModularInstance Instance {};
    Instance.ActiveCondition = true;
    Instance.GeneratorId     = "Custom.TreeVariables";
    Instance.PresetName      = PresetName.empty() ? Document.Title : PresetName;
    for (const GeometrySpace::Parametric::FeatureParameter& Parameter : Document.Tree.Parameters)
    {
        if (!SketcherUserVariableCondition(Parameter)) continue;
        ModularControlDescriptor Control {};
        Control.Key            = Parameter.Name;
        Control.Caption        = Parameter.Description.empty() ? Parameter.Name : Parameter.Description;
        Control.Group          = "Parameters";
        Control.Category       = ModularControlCategory::Scalar;
        Control.Minimum        = Parameter.Low;
        Control.Maximum        = Parameter.High;
        Control.DefaultReading = Parameter.Value;
        Control.StepIncrement  = (Parameter.High - Parameter.Low) / 100.0;
        if (!(Control.StepIncrement > 0.0)) Control.StepIncrement = 0.01;
        Instance.CustomControls.push_back(std::move(Control));
        Instance.AssignReading(Parameter.Name, Parameter.Value);
    }
    return Instance;
}

ModularComponentDescriptor DescribeCapturedModularComponent(const SketcherDocument& Document)
{
    ModularComponentDescriptor Descriptor {};
    Descriptor.GeneratorId    = "Custom.TreeVariables";
    Descriptor.Caption        = Document.Modular.PresetName.empty() ? Document.Title : Document.Modular.PresetName;
    Descriptor.Category       = "Captured";
    Descriptor.Summary        = Document.Tree.Description;
    Descriptor.Controls       = Document.Modular.CustomControls;
    Descriptor.ColourChannels = Document.Appearance.ColourChannels;
    return Descriptor;
}

bool SaveModularComponentPreset(
    const SketcherDocument&      Document,
    const std::filesystem::path& TargetPath,
    std::string&                 OutDiagnostic)
{
    std::error_code Failure;
    if (!TargetPath.parent_path().empty())
        std::filesystem::create_directories(TargetPath.parent_path(), Failure);

    GeometrySpace::Parametric::SolidArcCompileSettings Settings {};
    Settings.TessellationSagRatio     = 1.8e-2;
    Settings.TargetMacroGridBudget    = 96u;
    Settings.AuditSampleCount         = 0u;
    Settings.BuildSpatialStructures   = false;
    Settings.BakeSurfaceDistanceField = false;
    Settings.BakeVoxelVolume          = false;

    return Codecs::SolidArcContainerEncoder::EncodeDocumentToFile(
        Document, TargetPath, Settings, {}, nullptr, OutDiagnostic);
}

std::vector<ModularPresetEntry> EnumerateModularComponentPresets(
    const std::filesystem::path& LibraryDirectory)
{
    std::vector<ModularPresetEntry> Entries;
    std::error_code Failure;
    if (!std::filesystem::exists(LibraryDirectory, Failure)) return Entries;

    std::vector<std::filesystem::path> Files;
    for (const auto& Entry : std::filesystem::recursive_directory_iterator(LibraryDirectory, Failure))
    {
        if (!Entry.is_regular_file(Failure)) continue;
        std::string Ext = Entry.path().extension().string();
        std::transform(Ext.begin(), Ext.end(), Ext.begin(), [](unsigned char C) { return char(std::tolower(C)); });
        if (Ext == ".solidarc") Files.push_back(Entry.path());
    }
    std::sort(Files.begin(), Files.end());

    for (const std::filesystem::path& FilePath : Files)
    {
        std::ifstream Stream(FilePath, std::ios::binary);
        if (!Stream) continue;

        ModularPresetEntry Preset {};
        Preset.FilePath = FilePath;
        Preset.Title    = FilePath.stem().string();
        std::string Section;
        std::string Line;
        size_t      ScannedLines = 0u;
        while (ScannedLines++ < 65536u && std::getline(Stream, Line))
        {
            if (Line.find("FRONTIER_BINARY_BOUNDARY") != std::string::npos) break;
            const std::string Trimmed = TrimAscii(Line);
            if (Trimmed.empty() || Trimmed.front() == '#') continue;
            if (Trimmed.front() == '[')
            {
                Section = Trimmed;
                continue;
            }
            const size_t Equals = Trimmed.find('=');
            if (Equals == std::string::npos) continue;
            const std::string Key = TrimAscii(std::string_view(Trimmed).substr(0u, Equals));
            const std::string Val = UnquoteTomlString(std::string_view(Trimmed).substr(Equals + 1u));
            if (Section.empty())
            {
                if (Key == "Title" && !Val.empty())       Preset.Title   = Val;
                else if (Key == "Description")            Preset.Summary = Val;
            }
            else if (Section == "[ModularComponent]")
            {
                if (Key == "GeneratorId")                 Preset.GeneratorId = Val;
                else if (Key == "PresetName" && !Val.empty()) Preset.Title   = Val;
            }
            else if (Section.starts_with("[["))
            {
                // Stop at the first array-of-tables once both header & [ModularComponent] are read.
                if (!Preset.GeneratorId.empty() || Section == "[[Steps]]") break;
            }
        }
        Entries.push_back(std::move(Preset));
    }
    return Entries;
}

} // namespace Frontier::Workspaces::Sketcher
