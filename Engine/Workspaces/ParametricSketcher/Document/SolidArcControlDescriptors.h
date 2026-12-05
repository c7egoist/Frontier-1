/*============================================================================================================================================
                                                    SOLIDARCCONTROLDESCRIPTORS.H
============================================================================================================================================*/
// 🧩 Inline factory helpers for declarative modular component control descriptors (Scalar, Count, Toggle, Choice)

#pragma once

#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcModularComponent.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Frontier::Workspaces::Sketcher::ModularSchema
{

[[nodiscard]] inline ModularControlDescriptor Scalar(
    std::string_view      Key,
    std::string_view      Caption,
    std::string_view      Group,
    std::string_view      Unit,
    double                Minimum,
    double                Maximum,
    double                DefaultReading,
    double                StepIncrement,
    ModularVisibilityRule Visibility    = ModularVisibilityRule::Always,
    std::string_view      GatingKey     = {},
    double                GatingReading = 1.0)
{
    ModularControlDescriptor C {};
    C.Key            = std::string(Key);
    C.Caption        = std::string(Caption);
    C.Group          = std::string(Group);
    C.Unit           = std::string(Unit);
    C.Category       = ModularControlCategory::Scalar;
    C.Minimum        = Minimum;
    C.Maximum        = Maximum;
    C.DefaultReading = DefaultReading;
    C.StepIncrement  = StepIncrement;
    C.Visibility     = Visibility;
    C.GatingKey      = std::string(GatingKey);
    C.GatingReading  = GatingReading;
    return C;
}

[[nodiscard]] inline ModularControlDescriptor Count(
    std::string_view      Key,
    std::string_view      Caption,
    std::string_view      Group,
    int                   Minimum,
    int                   Maximum,
    int                   DefaultReading,
    ModularVisibilityRule Visibility    = ModularVisibilityRule::Always,
    std::string_view      GatingKey     = {},
    double                GatingReading = 1.0)
{
    ModularControlDescriptor C = Scalar(
        Key, Caption, Group, "", Minimum, Maximum, DefaultReading, 1.0, Visibility, GatingKey, GatingReading);
    C.Category = ModularControlCategory::Count;
    return C;
}

[[nodiscard]] inline ModularControlDescriptor Toggle(
    std::string_view      Key,
    std::string_view      Caption,
    std::string_view      Group,
    bool                  DefaultEnabled,
    ModularVisibilityRule Visibility    = ModularVisibilityRule::Always,
    std::string_view      GatingKey     = {},
    double                GatingReading = 1.0)
{
    ModularControlDescriptor C = Scalar(
        Key, Caption, Group, "", 0.0, 1.0, DefaultEnabled ? 1.0 : 0.0, 1.0, Visibility, GatingKey, GatingReading);
    C.Category = ModularControlCategory::Toggle;
    return C;
}

[[nodiscard]] inline ModularControlDescriptor Choice(
    std::string_view         Key,
    std::string_view         Caption,
    std::string_view         Group,
    std::vector<std::string> Labels,
    int                      DefaultOrdinal,
    ModularVisibilityRule    Visibility    = ModularVisibilityRule::Always,
    std::string_view         GatingKey     = {},
    double                   GatingReading = 1.0)
{
    ModularControlDescriptor C = Scalar(
        Key, Caption, Group, "", 0.0, double(Labels.size() - 1u), DefaultOrdinal, 1.0, Visibility, GatingKey, GatingReading);
    C.Category     = ModularControlCategory::Choice;
    C.ChoiceLabels = std::move(Labels);
    return C;
}

} // namespace Frontier::Workspaces::Sketcher::ModularSchema
