/*============================================================================================================================================
                                            INSTRUMENTPRIMITIVESOFTWARERASTERIZER.H
============================================================================================================================================*/
// 🧩 Deterministic C++20 SDF/MSDF primitive stream rasterizer matching InstrumentPrimitiveRasterization.slang

#pragma once

#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"

#include <cstdint>
#include <span>
#include <vector>

namespace Frontier::Components::Instrumentation
{

struct InstrumentRasterTargetSpec
{
    const InstrumentPrimitiveBuffer* Buffer                = nullptr;
    const ProceduralTypefaceSheet*   Typeface              = nullptr;
    std::span<const uint8_t>         WaveformTexels        {};
    RgbaColor                        BackdropClear         { 0.0f, 0.0f, 0.0f, 1.0f };
    std::span<const uint8_t>         AuxiliaryRgba8        {};
    uint32_t                         AuxiliaryWidthPx      = 0u;
    uint32_t                         AuxiliaryHeightPx     = 0u;
    bool                             AuxiliaryBottomUpRows = true;
};

void RasterizeInstrumentPrimitiveBufferPacked(
    const InstrumentRasterTargetSpec& Spec,
    uint32_t*                         OutPackedRgba8,
    std::vector<float>*               ScratchAccum = nullptr);

void RasterizeInstrumentPrimitiveBufferRgba8(
    const InstrumentRasterTargetSpec& Spec,
    std::vector<uint8_t>&             OutRgba8,
    std::vector<float>*               ScratchAccum = nullptr);

} // namespace Frontier::Components::Instrumentation
