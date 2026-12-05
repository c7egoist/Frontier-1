/*============================================================================================================================================
                                                       SOLIDARCCOMPONENT.H
============================================================================================================================================*/
// 🧩 Reusable SolidArc procedural-component controls, conditional colour channels, validation, and document construction

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace Frontier::Workspaces::Sketcher
{

struct SketcherDocument;

//------------------------------------------------------------------------------------------------------------------------
//                                                       CONSTANTS
//------------------------------------------------------------------------------------------------------------------------

inline constexpr const char* SolidArcStraightStairGenerator = "Frontier.SolidArc.StraightStair";

//------------------------------------------------------------------------------------------------------------------------
//                                                     ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class SolidArcControlCategory : uint8_t
{
    Length = 0u,                                                                            // [m]     - Continuous spatial dimension
    Whole  = 1u,                                                                            // [count] - Integral quantity encoded as a double for one control path
    Toggle = 2u,                                                                            // [-]     - False at 0, true at 1
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct SolidArcControl
{
    std::string             Identifier        = {};                                         // [-]     - Stable generator input identifier
    std::string             Caption           = {};                                         // [-]     - Inspector label
    SolidArcControlCategory Category          = SolidArcControlCategory::Length;             // [-]     - Length, whole number, or toggle
    double                  Scalar            = 0.0;                                        // [m|-]   - Current reading
    double                  Minimum           = 0.0;                                        // [m|-]   - Inclusive lower bound
    double                  Maximum           = 1.0;                                        // [m|-]   - Inclusive upper bound
    double                  Increment         = 0.01;                                       // [m|-]   - Inspector drag increment
    std::string             Unit              = {};                                         // [-]     - Display suffix
    std::string             Group             = {};                                         // [-]     - Inspector section caption
    std::string             VisibilityControl = {};                                         // [-]     - Optional toggle identifier
    bool                    VisibilityEnabled = true;                                       // [-]     - Required toggle reading

    [[nodiscard]] bool operator==(const SolidArcControl&) const = default;
};

struct SolidArcColourChannel
{
    std::string            Identifier        = {};                                          // [-]   - Stable channel identifier
    std::string            Caption           = {};                                          // [-]   - Inspector label
    std::array<float, 4>   DisplayRgba       = { 0.7f, 0.72f, 0.76f, 1.0f };                // [0-1] - Display-encoded RGBA
    float                  Roughness         = 0.45f;                                       // [0-1] - Generated matcap roughness
    float                  MetallicFraction  = 0.0f;                                        // [0-1] - Dielectric-to-metal interpolation
    std::vector<std::string> BodyKeys        = {};                                          // [-]   - Persistent generated body keys
    std::string            VisibilityControl = {};                                          // [-]   - Optional toggle identifier
    bool                   VisibilityEnabled = true;                                        // [-]   - Required toggle reading

    [[nodiscard]] bool operator==(const SolidArcColourChannel&) const = default;
};

struct SolidArcComponentDefinition
{
    std::string                        Identifier          = {};                             // [-]   - Stable component identifier
    std::string                        Caption             = {};                             // [-]   - Human-readable component caption
    std::string                        Category            = {};                             // [-]   - Prop grouping such as Architecture
    std::string                        GeneratorIdentifier = {};                             // [-]   - Deterministic constructor identifier
    uint32_t                           GeneratorVersion    = 1u;                             // [ver] - Constructor schema revision
    std::vector<SolidArcControl>       Controls            = {};                             // [-]   - Typed Inspector controls
    std::vector<SolidArcColourChannel> ColourChannels      = {};                             // [-]   - Editable appearance channels

    [[nodiscard]] bool PresentCondition() const noexcept
    {
        return !Identifier.empty();
    }

    [[nodiscard]] bool operator==(const SolidArcComponentDefinition&) const = default;
};

//------------------------------------------------------------------------------------------------------------------------
//                                                   FUNCTION PROTOTYPES
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] SolidArcComponentDefinition CreateSolidArcStraightStairDefinition();

[[nodiscard]] const SolidArcControl* ResolveSolidArcControl(
    const SolidArcComponentDefinition& Definition,
    const std::string&                 Identifier) noexcept;

[[nodiscard]] SolidArcControl* ResolveSolidArcControl(
    SolidArcComponentDefinition& Definition,
    const std::string&           Identifier) noexcept;

[[nodiscard]] const SolidArcColourChannel* ResolveSolidArcColourChannel(
    const SolidArcComponentDefinition& Definition,
    const std::string&                 Identifier) noexcept;

[[nodiscard]] SolidArcColourChannel* ResolveSolidArcColourChannel(
    SolidArcComponentDefinition& Definition,
    const std::string&           Identifier) noexcept;

[[nodiscard]] bool QuerySolidArcControlVisible(
    const SolidArcComponentDefinition& Definition,
    const SolidArcControl&             Control) noexcept;

[[nodiscard]] bool QuerySolidArcColourChannelVisible(
    const SolidArcComponentDefinition& Definition,
    const SolidArcColourChannel&       Channel) noexcept;

[[nodiscard]] std::string ValidateSolidArcComponentDefinition(const SolidArcComponentDefinition& Definition);

[[nodiscard]] SketcherDocument ConstructSolidArcComponentDocument(
    const SolidArcComponentDefinition& Definition,
    std::string&                       OutFailureDiagnostic);

} // namespace Frontier::Workspaces::Sketcher
