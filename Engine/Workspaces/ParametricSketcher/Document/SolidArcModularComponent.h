/*============================================================================================================================================
                                                     SOLIDARCMODULARCOMPONENT.H
============================================================================================================================================*/
// 🧩 Modular procedural B-rep prop schema: conditional scalar/count/toggle/choice controls, colour channels & .solidarc presets

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Workspaces/ParametricSketcher/Document/SketcherMatcap.h"

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Frontier::Workspaces::Sketcher
{

struct SketcherDocument;
struct SketcherCommandOutcome;

//------------------------------------------------------------------------------------------------------------------------
//                                                       CONSTANTS
//------------------------------------------------------------------------------------------------------------------------

inline constexpr uint32_t SolidArcModularSchemaVersion = 1u;    // [-] - [ModularComponent] TOML schema revision
inline constexpr std::string_view ModularLibrarySubdir = "Content/SolidArc/ModularComponents"; // [-] - Built-in & saved preset folder

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class ModularControlCategory : uint8_t
{
    Scalar = 0u,    // [-] - Continuous double reading with unit suffix (m, mm, deg)
    Count  = 1u,    // [-] - Integral repetition count (steps, ties, drawers, bays)
    Toggle = 2u,    // [-] - Boolean feature switch (0 = off, 1 = on); can gate nested controls
    Choice = 3u,    // [-] - Ordinal choice among ChoiceLabels (0 … N-1); can gate nested controls
};

enum class ModularVisibilityRule : uint8_t
{
    Always    = 0u, // [-] - Unconditional control
    Equals    = 1u, // [-] - Shown when gating control reading == GatingReading
    NotEquals = 2u, // [-] - Shown when gating control reading != GatingReading
    AtLeast   = 3u, // [-] - Shown when gating control reading >= GatingReading
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct ModularControlDescriptor
{
    std::string               Key             {};                         // [-] - Stable programmatic key ("StepGoing")
    std::string               Caption         {};                         // [-] - Inspector label ("Step going (length)")
    std::string               Group           { "Dimensions" };           // [-] - Inspector section ("Steps", "Railing", "Support")
    std::string               Unit            {};                         // [-] - Display unit ("m", "mm", "deg", "")
    ModularControlCategory    Category        = ModularControlCategory::Scalar; // [-] - Editor control category
    double                    Minimum         = 0.0;                      // [unit] - Lower bound
    double                    Maximum         = 1.0;                      // [unit] - Upper bound
    double                    DefaultReading  = 0.0;                      // [unit] - Factory reading
    double                    StepIncrement   = 0.01;                     // [unit] - Drag increment
    std::vector<std::string>  ChoiceLabels    {};                         // [-] - Options when Category == Choice
    ModularVisibilityRule     Visibility      = ModularVisibilityRule::Always; // [-] - Conditional visibility rule
    std::string               GatingKey       {};                         // [-] - Controlling Toggle / Choice key
    double                    GatingReading   = 1.0;                      // [-] - Threshold reading on GatingKey
    std::string               SecondaryGatingKey {};                      // [-] - Optional second Toggle key that must also equal 1
    double                    SecondaryGatingReading = 1.0;               // [-] - Required reading on SecondaryGatingKey
    std::string               Hint            {};                         // [-] - One-line engineering note
};

struct ModularControlReading
{
    std::string Key       {}; // [-] - Matches ModularControlDescriptor::Key
    double      Reading   = 0.0; // [unit] - Scalar, integral count, toggle (0/1), or choice ordinal
};

struct SolidArcModularInstance
{
    bool                                 ActiveCondition = false;                 // [-] - Document carries a live modular component
    std::string                          GeneratorId     {};                      // [-] - "Architectural.Stair", "Custom.TreeVariables", …
    std::string                          PresetName      {};                      // [-] - Human-readable component / preset title
    std::string                          SourcePath      {};                      // [-] - .solidarc preset file when instantiated from disk
    uint32_t                             SchemaVersion   = SolidArcModularSchemaVersion; // [-] - Schema revision
    std::vector<ModularControlReading>   Readings        {};                      // [-] - Key → current reading (deterministic key order)
    std::vector<ModularControlDescriptor> CustomControls {};                      // [-] - Embedded control schema for user-captured CAD components

    [[nodiscard]] double QueryReading(std::string_view Key, double Fallback = 0.0) const noexcept;
    [[nodiscard]] bool   QueryToggle(std::string_view Key, bool Fallback = false) const noexcept;
    [[nodiscard]] int    QueryCount(std::string_view Key, int Fallback = 0) const noexcept;
    void                 AssignReading(std::string_view Key, double Reading);
};

struct ModularComponentDescriptor
{
    std::string                           GeneratorId       {};           // [-] - Stable generator identifier
    std::string                           Caption           {};           // [-] - Display name ("Modular Stair")
    std::string                           Category          {};           // [-] - "Architecture", "Workshop", "Production"
    std::string                           Summary           {};           // [-] - Engineering description
    std::vector<ModularControlDescriptor> Controls          {};           // [-] - Ordered inspector controls
    std::vector<SketcherColourChannel>    ColourChannels    {};           // [-] - Default colour channels
    double                                OrbitYawRadians   = -0.95;      // [rad] - Preferred inspection azimuth
    double                                OrbitPitchRadians = 0.32;       // [rad] - Preferred inspection elevation
    int                                   ProductionOrdinal = -1;         // [-] - ProductionEquipmentOrdinal when >= 0
};

struct ModularPresetEntry
{
    std::string          Title            {}; // [-] - Preset title from TOML header
    std::string          GeneratorId      {}; // [-] - Generator identifier (empty for plain .solidarc)
    std::string          Summary          {}; // [-] - Description line
    std::filesystem::path FilePath        {}; // [-] - Absolute or repo-relative .solidarc path
    std::vector<uint8_t> PreviewPngBytes  {}; // [-] - Embedded thumbnail PNG when present
};

//------------------------------------------------------------------------------------------------------------------------
//                                                   PUBLIC DECLARATIONS
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] const std::vector<ModularComponentDescriptor>& QueryModularComponentDescriptors();
[[nodiscard]] const ModularComponentDescriptor* FindModularComponentDescriptor(std::string_view GeneratorId) noexcept;

[[nodiscard]] bool QueryModularControlVisible(
    const ModularComponentDescriptor& Descriptor,
    const ModularControlDescriptor&   Control,
    const SolidArcModularInstance&    Instance,
    uint32_t                          Depth = 0u) noexcept;

[[nodiscard]] SolidArcModularInstance ConstructDefaultModularInstance(std::string_view GeneratorId);
void NormalizeModularReadings(const ModularComponentDescriptor& Descriptor, SolidArcModularInstance& Instance);

// Authors a complete manifold B-rep SketcherDocument from readings; optional Appearance carries saved colour overrides.
[[nodiscard]] SketcherDocument ConstructModularComponentDocument(
    const SolidArcModularInstance& Instance,
    const SketcherAppearance*      SavedAppearance,
    std::string&                   OutDiagnostic);

// Atomic undoable re-authoring of an existing document from updated readings (PushUndo = false coalesces live drags).
[[nodiscard]] SketcherCommandOutcome ReauthorModularComponent(
    SketcherDocument&             Document,
    const SolidArcModularInstance& Instance,
    const std::string&            HistoryLabel,
    bool                          PushUndo = true);

// Appearance-only undoable colour channel editing & body/face channel assignment.
[[nodiscard]] SketcherCommandOutcome ReconfigureSketcherColourChannel(
    SketcherDocument&              Document,
    const SketcherColourChannel&   Channel);
[[nodiscard]] SketcherCommandOutcome AssignSketcherColourChannel(
    SketcherDocument&              Document,
    const std::string&             ChannelName);

// Wraps an arbitrary hand-built document (exposing its user FeatureTree variables + colour channels) as a modular component.
[[nodiscard]] SolidArcModularInstance CaptureDocumentAsModularComponent(
    const SketcherDocument& Document,
    const std::string&      PresetName);
[[nodiscard]] ModularComponentDescriptor DescribeCapturedModularComponent(
    const SketcherDocument& Document);

// Saves a .solidarc container (TOML + [ModularComponent] + GeometrySpace + Curves) and scans preset libraries.
[[nodiscard]] bool SaveModularComponentPreset(
    const SketcherDocument&      Document,
    const std::filesystem::path& TargetPath,
    std::string&                 OutDiagnostic);
[[nodiscard]] std::vector<ModularPresetEntry> EnumerateModularComponentPresets(
    const std::filesystem::path& LibraryDirectory);

// Populates Architectural.* and Workshop.* B-rep bodies through SolidArcCadRecorder (defined in their translation units).
void PopulateArchitecturalPropDocument(SketcherDocument& Document, std::string& OutDiagnostic);
void PopulateWorkshopPropDocument(SketcherDocument& Document, std::string& OutDiagnostic);

} // namespace Frontier::Workspaces::Sketcher
