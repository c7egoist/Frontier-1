/*============================================================================================================================================
                                                     INSTRUMENTPRIMITIVEBUFFER.H
============================================================================================================================================*/
// 🧩 Contiguous 96-byte GPU primitive instance buffer, scissor stack & procedural/TrueType SDF typeface sheet for vehicle instrumentation

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Frontier::Components::Instrumentation
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class InstrumentPrimitiveCategory : uint8_t
{
    RoundedBox            = 0u,
    SweptCircularArc      = 1u,
    PolarTickRing         = 2u,
    TaperedNeedle         = 3u,
    ChevronSignal         = 4u,
    QuadraticBezierCurve  = 5u,
    MsdfCharacter         = 6u,
    SegmentedMeter        = 7u,
    CollimatedReticle     = 8u,
    OscilloscopeStrip     = 9u,
    AuxiliaryCameraRegion = 10u,
    ChassisThermalZone    = 11u,
    ComplicationMotif     = 12u,
};

enum class BoxGradientDirection : uint8_t
{
    SolidFill        = 0u,
    VerticalLinear   = 1u,
    HorizontalLinear = 2u,
    RadialCenter     = 3u,
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct RgbaColor
{
    float Red   = 1.0f; // [-] - Linear/display red channel
    float Green = 1.0f; // [-] - Linear/display green channel
    float Blue  = 1.0f; // [-] - Linear/display blue channel
    float Alpha = 1.0f; // [-] - Opacity [0..1]
};

struct ScissorRegionPx
{
    float MinimumX = 0.0f;    // [px] - Left clip boundary
    float MinimumY = 0.0f;    // [px] - Top/bottom clip boundary
    float MaximumX = 4096.0f; // [px] - Right clip boundary
    float MaximumY = 4096.0f; // [px] - Opposite vertical clip boundary
};

struct alignas(16) InstrumentPrimitiveEntry
{
    float BoundsCenterHalf[4] {}; // [px] - xy = CenterPx, zw = HalfExtentPx
    float PrimaryRgba[4]      {}; // [-]  - rgba primary tint
    float SecondaryRgba[4]    {}; // [-]  - rgba secondary / gradient / border / redline tint
    float ShapeParameters0[4] {}; // [-]  - x = CategoryCode, y = RotationRad (or P0X), z = ParamA, w = ParamB
    float ShapeParameters1[4] {}; // [-]  - x = ParamC, y = ParamD, z = ParamE, w = ParamF
    float ClipScissorRect[4]  {}; // [px] - xy = MinClipPx, zw = MaxClipPx
};
static_assert(sizeof(InstrumentPrimitiveEntry) == 96u, "InstrumentPrimitiveEntry must equal 96 bytes.");

struct CharacterCellMetric
{
    float UvMinX          = 0.0f;  // [-]  - Left UV in distance sheet
    float UvMinY          = 0.0f;  // [-]  - Top UV in distance sheet
    float UvMaxX          = 0.0f;  // [-]  - Right UV in distance sheet
    float UvMaxY          = 0.0f;  // [-]  - Bottom UV in distance sheet
    float AdvanceRatio    = 0.62f; // [-]  - Horizontal advance in CapHeight units
    float QuadWidthRatio  = 1.18f; // [-]  - Quad horizontal span in CapHeight units
    float QuadHeightRatio = 1.18f; // [-]  - Quad vertical span in CapHeight units
    bool  Populated       = false; // [-]  - True when visible contours exist
};

//------------------------------------------------------------------------------------------------------------------------
//                                               PROCEDURAL TYPEFACE SHEET
//------------------------------------------------------------------------------------------------------------------------

class ProceduralTypefaceSheet
{
public:
    static constexpr uint32_t SheetWidthPx           = 512u;
    static constexpr uint32_t SheetHeightPx          = 512u;
    static constexpr uint32_t CustomSheetDimensionPx = 1024u;
    static constexpr float    DistanceRangePx        = 6.0f;

    void InitializeGeometricTypeface();

    bool LoadTrueTypeFile(
        const std::filesystem::path& FontFilePath,
        bool                         RetainOctagonalNumerics = false);

    bool LoadTrueTypeMemory(
        std::span<const uint8_t> FontBytes,
        std::string_view         TypefaceLabel           = "CustomTrueType",
        bool                     RetainOctagonalNumerics = false);

    [[nodiscard]] const CharacterCellMetric& QueryCharacterMetric(char CharacterCode) const noexcept;
    [[nodiscard]] std::span<const uint8_t>   InspectRgba8Texels() const noexcept;
    [[nodiscard]] uint32_t                   QueryActiveSheetWidthPx() const noexcept;
    [[nodiscard]] uint32_t                   QueryActiveSheetHeightPx() const noexcept;
    [[nodiscard]] bool                       QueryCustomTypefaceActive() const noexcept;
    [[nodiscard]] std::string_view           InspectActiveTypefaceLabel() const noexcept;
    [[nodiscard]] bool                       QueryInitialized() const noexcept;

private:
    std::array<CharacterCellMetric, 128u> Metrics_              {};
    std::vector<uint8_t>                  Rgba8Texels_          {};
    uint32_t                              ActiveSheetWidthPx_   = SheetWidthPx;
    uint32_t                              ActiveSheetHeightPx_  = SheetHeightPx;
    std::string                           ActiveTypefaceLabel_  = "ProceduralGeometric";
    bool                                  CustomTypefaceActive_ = false;
    bool                                  Initialized_          = false;
};

//------------------------------------------------------------------------------------------------------------------------
//                                              INSTRUMENT PRIMITIVE BUFFER
//------------------------------------------------------------------------------------------------------------------------

class InstrumentPrimitiveBuffer
{
public:
    void ConfigureSurface(uint32_t WidthPx, uint32_t HeightPx) noexcept;
    void ResetEntries() noexcept;

    void PushClipRegion(const ScissorRegionPx& Region);
    void PopClipRegion() noexcept;

    void AppendEntry(InstrumentPrimitiveEntry Entry);

    [[nodiscard]] uint32_t                                  QueryWidthPx() const noexcept;
    [[nodiscard]] uint32_t                                  QueryHeightPx() const noexcept;
    [[nodiscard]] ScissorRegionPx                           QueryActiveClipRegion() const noexcept;
    [[nodiscard]] uint32_t                                  QueryInstanceCount() const noexcept;
    [[nodiscard]] std::span<const InstrumentPrimitiveEntry> InspectEntries() const noexcept;

private:
    uint32_t                              WidthPx_   = 1024u;
    uint32_t                              HeightPx_  = 512u;
    std::vector<ScissorRegionPx>          ClipStack_ {};
    std::vector<InstrumentPrimitiveEntry> Entries_   {};
};

} // namespace Frontier::Components::Instrumentation
