/*============================================================================================================================================
                                                      SOLIDARCWORKSHOPPROPS.H
============================================================================================================================================*/
// 🧩 Parametric B-rep workshop & studio props: tool chests, workbenches, tyre racks, flight cases, wind fans, trusses, compressors & lifts

#pragma once

#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcModularComponent.h"

namespace Frontier::Workspaces::Sketcher
{

[[nodiscard]] std::vector<ModularComponentDescriptor> QueryWorkshopPropDescriptors();

} // namespace Frontier::Workspaces::Sketcher
