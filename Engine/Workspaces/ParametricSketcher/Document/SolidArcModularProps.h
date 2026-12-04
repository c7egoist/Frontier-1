/*============================================================================================================================================
                                                    SOLIDARCMODULARPROPS.H
============================================================================================================================================*/
// 🧩 Modular procedural prop library for SolidArc: parameter schemas, colour channels, and reconstructible .solidarc components

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Workspaces/ParametricSketcher/Document/SketcherDocument.h"

#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>

namespace Frontier::Workspaces::Sketcher
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

// 📝 One generator per modular component. Every generator is a pure function of its readings, so the saved .solidarc
//    header alone can rebuild the exact same body after an edit (see ConstructModularPropDocument).
enum class ModularPropOrdinal : uint8_t
{
    StraightStair = 0u,  // [-] - Closed straight stair: treads, riser plates, optional posts + sloped handrail
    SpiralStair   = 1u,  // [-] - Helical stair around a centre column: wedge treads, optional balusters + chorded rail
    GuardRailRun  = 2u,  // [-] - Straight guard rail: posts, top rail, optional mid rail
    ShelvingBay   = 3u,  // [-] - Open shelving bay: four uprights, shelf plates, optional back panel
    Count         = 4u,  // [-] - Total count of procedural modular components
};

// 📝 What one control of a component edits. Lengths are metres, angles degrees, counts whole numbers; Boolean is a
//    checkbox stored as 0 / 1 so every reading stays one double in the saved header.
enum class ModularPropParameterKind : uint8_t
{
    Length  = 0u,  // [m]      - Continuous size along the component
    Angle   = 1u,  // [deg]    - Rotation control
    Count   = 2u,  // [count]  - Whole number of repeated features
    Boolean = 3u,  // [-]      - Toggle that gates further controls (railing, mid rail, back panel)
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct ModularPropParameterDescriptor
{
    std::string_view       Name             = {};                            // [-]  - Reading key in the saved header ("StepLength")
    std::string_view       Caption          = {};                            // [-]  - Inspector label ("Step length")
    ModularPropParameterKind Kind           = ModularPropParameterKind::Length; // [-] - Control drawn for this reading
    double                 DefaultReading   = 0.0;                          // [unit] - Reading a fresh component starts with
    double                 LowReading       = 0.0;                          // [unit] - Smallest accepted reading (clamped)
    double                 HighReading      = 0.0;                          // [unit] - Largest accepted reading (clamped)
    std::string_view       UnitLabel        = {};                            // [-]  - Shown after the control ("m", "steps", "deg")
    std::string_view       GateName         = {};                            // [-]  - Reading that must be non-zero to show this control
    std::string_view       EngineeringNote  = {};                            // [-]  - What the control drives in the body
};

struct ModularPropColourChannelDescriptor
{
    std::string_view Name         = {};                                      // [-] - Channel key in the saved header ("Structure")
    std::string_view Caption      = {};                                      // [-] - Inspector label ("Structure")
    std::string_view DefaultMatcap = {};                                     // [-] - Matcap the channel starts with
    std::string_view Covers       = {};                                      // [-] - Bodies the channel paints
};

struct ModularPropDescriptor
{
    ModularPropOrdinal Ordinal           {};                                 // [-] - Generator selector
    std::string_view   Identifier        {};                                 // [-] - PascalCase component stem ("StraightStair")
    std::string_view   ContainerFilename {};                                 // [-] - Library .solidarc filename
    std::string_view   EngineeringSummary {};                                // [-] - Concise feature provenance
    double             OrbitYawRadians   = 0.0;                              // [rad] - Preferred inspector azimuth
    double             OrbitPitchRadians = 0.0;                              // [rad] - Preferred inspector elevation
    std::span<const ModularPropParameterDescriptor>        Parameters     {}; // [-] - Controls in panel order
    std::span<const ModularPropColourChannelDescriptor>    ColourChannels {}; // [-] - Colour channels in panel order
};

// 📝 The reading table of one component: key → reading, exactly as saved in [ModularComponent.Parameters].
using ModularPropReadings      = std::map<std::string, double>;
using ModularPropColourSet     = std::map<std::string, std::string>;

//------------------------------------------------------------------------------------------------------------------------
//                                                   PUBLIC DECLARATIONS
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] const std::array<ModularPropDescriptor, static_cast<std::size_t>(ModularPropOrdinal::Count)>&
QueryModularPropDescriptors() noexcept;

[[nodiscard]] const ModularPropDescriptor& RetrieveModularPropDescriptor(ModularPropOrdinal Ordinal) noexcept;

// The descriptor of a saved PropIdentifier (empty when the header names a generator this build does not have).
[[nodiscard]] const ModularPropDescriptor* FindModularPropDescriptor(std::string_view Identifier) noexcept;

[[nodiscard]] const ModularPropParameterDescriptor* FindModularPropParameter(const ModularPropDescriptor& Descriptor, std::string_view Name) noexcept;
[[nodiscard]] const ModularPropColourChannelDescriptor* FindModularPropColourChannel(const ModularPropDescriptor& Descriptor, std::string_view Channel) noexcept;

// Default readings / channels of a fresh component, in descriptor order.
[[nodiscard]] ModularPropReadings  ConstructModularPropReadings(ModularPropOrdinal Ordinal);
[[nodiscard]] ModularPropColourSet ConstructModularPropColours(ModularPropOrdinal Ordinal);

// 📝 Clamps every known reading into its descriptor bounds, adds a missing key at its default, and drops keys the
//    descriptor does not know. Returns the list of corrections (empty: the readings were already exact).
[[nodiscard]] std::string EnforceModularPropReadings(const ModularPropDescriptor& Descriptor, ModularPropReadings& Readings);

// Builds the component from its readings: one undo-free fresh document whose ModularComponent header carries the
// generator, the readings and the colour channels. A generator failure leaves OutFailureDiagnostic set.
[[nodiscard]] SketcherDocument ConstructModularPropDocument(
    ModularPropOrdinal           Ordinal,
    const ModularPropReadings&   Readings,
    const ModularPropColourSet&  Colours,
    std::string&                 OutFailureDiagnostic);

[[nodiscard]] SketcherDocument ConstructModularPropDocument(ModularPropOrdinal Ordinal, std::string& OutFailureDiagnostic);

// 📝 Modular component editing. Both rebuild the component from its saved header through ReplaceSketcherTree, so one
//    undo entry returns the previous body, captions and header together. Refused (document untouched) when the new
//    reading is out of bounds, the channel is unknown, or the generator refuses the rebuilt body.
[[nodiscard]] SketcherCommandOutcome AssignModularComponentReading(SketcherDocument& Document, const std::string& Name, double Reading);
[[nodiscard]] SketcherCommandOutcome AssignModularComponentColour(SketcherDocument& Document, const std::string& Channel, const std::string& Matcap);

// Rebuilds the open component from its header as saved (Inspector › Component › Rebuild).
[[nodiscard]] SketcherCommandOutcome RebuildModularComponent(SketcherDocument& Document);

// Reading of one control (default when the header does not carry it, 0 for an unknown name).
[[nodiscard]] double RecallModularComponentReading(const SketcherDocument& Document, const std::string& Name);

// 📝 Library file helpers. A component saves as <LibraryDir>/<Identifier>.solidarc (the .solidarc container, with the
//    modular header inside its authoring TOML); the default library is Content/SolidArc/ModularProps.
[[nodiscard]] std::string ResolveModularPropLibraryDirectory();
[[nodiscard]] std::string ResolveModularPropComponentPath(const ModularComponentHeader& Header);
bool                      SaveModularComponent(const SketcherDocument& Document, const std::string& Path, std::string& OutDiagnostic);

} // namespace Frontier::Workspaces::Sketcher
