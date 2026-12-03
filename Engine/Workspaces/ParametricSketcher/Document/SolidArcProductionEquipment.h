/*============================================================================================================================================
                                                    SOLIDARCPRODUCTIONEQUIPMENT.H
============================================================================================================================================*/
// 🧩 Parametric SolidArc B-rep CAD authoring suite for commercial production cameras, tripods, dolly tracks, and luminaires

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Workspaces/ParametricSketcher/Document/SketcherDocument.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace Frontier::Workspaces::Sketcher
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class ProductionEquipmentOrdinal : uint8_t
{
    CinemaCamera            = 0u,  // [-] - CNC cinema camera body, revolved prime lens, lofted matte box, piped handle, V-mount battery
    FluidHeadTripod         = 1u,  // [-] - Cast 3-lobe bowl spider, twin-tube carbon legs, mid spreader, Boolean U-fork fluid head, pan bar
    StraightDollyTrack      = 2u,  // [-] - Precision twin stainless tubular rails, saddle-machined cross-ties, spigots, leveling feet
    CurvedDollyTrack        = 3u,  // [-] - 45-degree revolved partial-torus car-reveal twin rails, radial saddle cross-ties, leveling feet
    TrackDollyCarriage      = 4u,  // [-] - Pocket-milled platform deck, 4 bogie yokes, 16 V-grooved skate rollers, bazooka column, push bar
    AssembledTrackCameraRig = 5u,  // [-] - Complete straight + curved track section with rolling bogie dolly, bazooka riser, head, camera
    BarnDoorFresnel         = 6u,  // [-] - Finned revolved HMI barrel, concentric stepped Fresnel optic, 4 flared barn doors, piped stirrup yoke
    WheeledLightStand       = 7u,  // [-] - Splayed folding base, locking swivel casters, 3 telescopic risers, clamp-on DMX ballast box
    OverheadSoftboxBank     = 8u,  // [-] - Lightened perimeter truss, hollow lofted pyramid skirt, recessed silk diffuser, drop hardware
    OctabankStrobe          = 9u,  // [-] - Louvered monolight body, Bowens speedring, hollow 8-sided lofted canopy, front silk baffle
    LedRimPanel             = 10u, // [-] - Heatsink-milled CNC slab, opal diffuser, 4-cell honeycomb louver bezel, piped yoke, DMX pack
    ParabolicUmbrella       = 11u, // [-] - Hollow 16-sided deep parabolic bounce canopy, center shaft, inward-aimed monolight strobe
    Count                   = 12u, // [-] - Total count of parametric commercial production CAD documents
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct ProductionEquipmentDescriptor
{
    ProductionEquipmentOrdinal Ordinal {};              // [-] - Equipment document selector
    std::string_view           Identifier {};           // [-] - PascalCase document stem without extension
    std::string_view           ContainerFilename {};    // [-] - Target .solidarc container filename
    std::string_view           EngineeringSummary {};   // [-] - Concise CAD feature provenance description
    double                     OrbitYawRadians {};      // [rad] - Preferred hero inspection azimuth
    double                     OrbitPitchRadians {};    // [rad] - Preferred hero inspection elevation
};

//------------------------------------------------------------------------------------------------------------------------
//                                                   PUBLIC DECLARATIONS
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] const std::array<ProductionEquipmentDescriptor, static_cast<std::size_t>(ProductionEquipmentOrdinal::Count)>&
QueryProductionEquipmentDescriptors() noexcept;

[[nodiscard]] const ProductionEquipmentDescriptor&
RetrieveProductionEquipmentDescriptor(ProductionEquipmentOrdinal Ordinal) noexcept;

[[nodiscard]] SketcherDocument
ConstructProductionEquipmentDocument(ProductionEquipmentOrdinal Ordinal, std::string& OutFailureDiagnostic);

} // namespace Frontier::Workspaces::Sketcher
