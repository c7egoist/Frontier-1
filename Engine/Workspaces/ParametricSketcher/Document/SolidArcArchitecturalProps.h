/*============================================================================================================================================
                                                    SOLIDARCARCHITECTURALPROPS.H
============================================================================================================================================*/
// 🧩 Parametric B-rep architectural modular props: stairs, guardrails, pillars, arch portals, raised decks, barriers & cones

#pragma once

#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcModularComponent.h"

#include <array>
#include <cstdint>

namespace Frontier::Workspaces::Sketcher
{

struct SketcherColourChannel;

// Converts display-referred sRGB (0…1) to linear-sRGB for SketcherColourChannel::LinearRgb.
[[nodiscard]] SketcherColourChannel ConstructSrgbColourChannel(
    std::string_view Name,
    std::string_view Caption,
    float            SrgbRed,
    float            SrgbGreen,
    float            SrgbBlue,
    float            Metallic  = 0.0f,
    float            Roughness = 0.5f,
    float            Emissive  = 0.0f);

[[nodiscard]] std::vector<ModularComponentDescriptor> QueryArchitecturalPropDescriptors();

} // namespace Frontier::Workspaces::Sketcher
