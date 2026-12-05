/*============================================================================================================================================
                                          INSTRUMENTPRIMITIVESOFTWARERASTERIZER.H
============================================================================================================================================*/
// 🧩 Exact .slang-parity C++20 SDF/MSDF primitive software rasterizer & 3D ControlVehicle Studio / Arcade RGBA8 renderer

#pragma once

#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"
#include "Engine/Components/Instrumentation/VehicleInstrumentReading.h"

#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace Frontier::Components::Instrumentation
{

struct StudioVec3f
{
    float X = 0.0f;
    float Y = 0.0f;
    float Z = 0.0f;
};

struct StudioFacetTriangle
{
    StudioVec3f P[3] {};
    StudioVec3f N[3] {};
    uint32_t    Family = 0u;
};

struct DecodedStudioFacetMesh
{
    std::vector<StudioFacetTriangle> Triangles {};
};

struct StudioWireEdge
{
    StudioVec3f A {};
    StudioVec3f B {};
};

struct VehicleStudioAssets
{
    DecodedStudioFacetMesh        Body               {};
    DecodedStudioFacetMesh        Rim                {};
    DecodedStudioFacetMesh        Tyre               {};
    DecodedStudioFacetMesh        SeatCushion        {};
    DecodedStudioFacetMesh        SeatBackrest       {};
    DecodedStudioFacetMesh        CabinTub           {};
    DecodedStudioFacetMesh        UnitBoxMetal       {};
    DecodedStudioFacetMesh        UnitBoxEmber       {};
    DecodedStudioFacetMesh        CoilSpring         {};
    DecodedStudioFacetMesh        UnitCylinder       {};
    DecodedStudioFacetMesh        UnitCube           {};
    std::vector<StudioWireEdge>   BodyWireframeEdges {};

    bool LoadFromDisk(const std::filesystem::path& RepositoryRoot = {});
    [[nodiscard]] bool QueryLoaded() const noexcept { return !Body.Triangles.empty(); }
};

// Renders the interactive 3D ControlVehicle Studio turntable (Home / Car Customizer Lights, Pneumatic Suspension Heave,
// X-Ray Cabin Seating) and 3-Game 3D Arcade Suite into bottom-up RGBA8 ready for AuxiliaryCameraTexture (Category 10).
void RenderControlVehicleStudioRgba8(
    const VehicleStudioAssets&         Assets,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Config,
    uint32_t                           OutW,
    uint32_t                           OutH,
    std::vector<uint8_t>&              OutRgba8,
    bool                               Supersample2x = true);

// Exact C++20 software parity rasterizer mirroring InstrumentPrimitiveRasterization.slang (Categories 0..12 & Motifs 0..28).
// Outputs top-down RGBA8 bytes (OutW * OutH * 4).
void RasterizePrimitiveStreamReference(
    const InstrumentPrimitiveBuffer& Buffer,
    const ProceduralTypefaceSheet&   Typeface,
    std::span<const uint8_t>         WaveformTexels,
    const RgbaColor&                 BackdropClear,
    std::vector<uint8_t>&            OutRgba8,
    std::span<const uint8_t>         StudioTexels = {},
    uint32_t                         StudioWidth  = 0u,
    uint32_t                         StudioHeight = 0u);

// Convenience helper: writes top-down packed uint32 RGBA8 (R | G<<8 | B<<16 | A<<24) directly into a cockpit atlas slice.
void RasterizePrimitiveStreamToPackedAtlas(
    const InstrumentPrimitiveBuffer& Buffer,
    const ProceduralTypefaceSheet&   Typeface,
    std::span<const uint8_t>         WaveformTexels,
    const RgbaColor&                 BackdropClear,
    uint32_t*                        OutPackedRgba8,
    std::span<const uint8_t>         StudioTexels = {},
    uint32_t                         StudioWidth  = 0u,
    uint32_t                         StudioHeight = 0u);

} // namespace Frontier::Components::Instrumentation
