/*============================================================================================================================================
                                                    INSTRUMENTPRIMITIVEBUFFER.CPP
============================================================================================================================================*/
// 🧩 Implementation of contiguous 96-byte GPU primitive buffer & procedural geometric SDF/MSDF character sheet builder

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <initializer_list>

namespace Frontier::Components::Instrumentation
{

namespace
{

struct StrokeSegment
{
    float Ax = 0.0f;
    float Ay = 0.0f;
    float Bx = 0.0f;
    float By = 0.0f;
};

[[nodiscard]] float PointToSegmentDistance(float Px, float Py, const StrokeSegment& Seg) noexcept
{
    const float Dx    = Seg.Bx - Seg.Ax;
    const float Dy    = Seg.By - Seg.Ay;
    const float Denom = std::max(Dx * Dx + Dy * Dy, 1.0e-6f);
    const float Proj  = std::clamp(((Px - Seg.Ax) * Dx + (Py - Seg.Ay) * Dy) / Denom, 0.0f, 1.0f);
    const float Ox    = (Px - Seg.Ax) - Dx * Proj;
    const float Oy    = (Py - Seg.Ay) - Dy * Proj;
    return std::sqrt(Ox * Ox + Oy * Oy);
}

void AppendArcSegments(
    std::vector<StrokeSegment>& OutSegments,
    float                       CenterX,
    float                       CenterY,
    float                       RadiusX,
    float                       RadiusY,
    float                       StartDeg,
    float                       EndDeg,
    int                         Steps = 10)
{
    constexpr float DegToRad = 3.14159265359f / 180.0f;
    for (int Index = 0; Index < Steps; ++Index)
    {
        const float T0 = static_cast<float>(Index) / static_cast<float>(Steps);
        const float T1 = static_cast<float>(Index + 1) / static_cast<float>(Steps);
        const float A0 = (StartDeg + (EndDeg - StartDeg) * T0) * DegToRad;
        const float A1 = (StartDeg + (EndDeg - StartDeg) * T1) * DegToRad;
        OutSegments.push_back({
            CenterX + std::cos(A0) * RadiusX,
            CenterY + std::sin(A0) * RadiusY,
            CenterX + std::cos(A1) * RadiusX,
            CenterY + std::sin(A1) * RadiusY,
        });
    }
}

// Normalized character space: X in [0.18, 0.82], Y in [0.12 (top) .. 0.88 (baseline)]
void ConstructVectorCharacterStrokes(char RawChar, std::vector<StrokeSegment>& Out, float& OutAdvance)
{
    Out.clear();
    OutAdvance = 0.62f;

    const unsigned char ByteCode = static_cast<unsigned char>(RawChar);
    const bool          Lower    = (ByteCode >= 'a' && ByteCode <= 'z');
    const char          Upper    = Lower ? static_cast<char>(std::toupper(ByteCode)) : RawChar;

    auto Line = [&](float X0, float Y0, float X1, float Y1)
    {
        Out.push_back({ X0, Y0, X1, Y1 });
    };

    switch (Upper)
    {
        case '0':
            AppendArcSegments(Out, 0.50f, 0.34f, 0.27f, 0.20f, 180.0f, 360.0f, 10);
            AppendArcSegments(Out, 0.50f, 0.66f, 0.27f, 0.20f, 0.0f, 180.0f, 10);
            Line(0.23f, 0.34f, 0.23f, 0.66f);
            Line(0.77f, 0.34f, 0.77f, 0.66f);
            Line(0.32f, 0.68f, 0.68f, 0.32f);
            OutAdvance = 0.64f;
            break;
        case '1':
            Line(0.34f, 0.26f, 0.52f, 0.14f);
            Line(0.52f, 0.14f, 0.52f, 0.86f);
            Line(0.32f, 0.86f, 0.72f, 0.86f);
            OutAdvance = 0.64f;
            break;
        case '2':
            AppendArcSegments(Out, 0.50f, 0.33f, 0.26f, 0.19f, 195.0f, 385.0f, 10);
            Line(0.74f, 0.41f, 0.24f, 0.86f);
            Line(0.24f, 0.86f, 0.78f, 0.86f);
            OutAdvance = 0.64f;
            break;
        case '3':
            AppendArcSegments(Out, 0.48f, 0.32f, 0.25f, 0.18f, 200.0f, 450.0f, 10);
            AppendArcSegments(Out, 0.49f, 0.68f, 0.27f, 0.18f, -90.0f, 165.0f, 10);
            Line(0.40f, 0.50f, 0.50f, 0.50f);
            OutAdvance = 0.64f;
            break;
        case '4':
            Line(0.64f, 0.14f, 0.22f, 0.64f);
            Line(0.22f, 0.64f, 0.80f, 0.64f);
            Line(0.64f, 0.14f, 0.64f, 0.86f);
            OutAdvance = 0.64f;
            break;
        case '5':
            Line(0.74f, 0.14f, 0.27f, 0.14f);
            Line(0.27f, 0.14f, 0.25f, 0.48f);
            AppendArcSegments(Out, 0.50f, 0.66f, 0.27f, 0.20f, -125.0f, 155.0f, 12);
            OutAdvance = 0.64f;
            break;
        case '6':
            AppendArcSegments(Out, 0.52f, 0.34f, 0.25f, 0.20f, 180.0f, 335.0f, 8);
            Line(0.27f, 0.34f, 0.25f, 0.67f);
            AppendArcSegments(Out, 0.50f, 0.67f, 0.25f, 0.19f, 0.0f, 360.0f, 14);
            OutAdvance = 0.64f;
            break;
        case '7':
            Line(0.23f, 0.14f, 0.78f, 0.14f);
            Line(0.78f, 0.14f, 0.40f, 0.86f);
            OutAdvance = 0.64f;
            break;
        case '8':
            AppendArcSegments(Out, 0.50f, 0.32f, 0.24f, 0.17f, 0.0f, 360.0f, 14);
            AppendArcSegments(Out, 0.50f, 0.68f, 0.27f, 0.19f, 0.0f, 360.0f, 14);
            OutAdvance = 0.64f;
            break;
        case '9':
            AppendArcSegments(Out, 0.50f, 0.33f, 0.25f, 0.19f, 0.0f, 360.0f, 14);
            Line(0.75f, 0.33f, 0.73f, 0.66f);
            AppendArcSegments(Out, 0.48f, 0.66f, 0.25f, 0.20f, 0.0f, 155.0f, 8);
            OutAdvance = 0.64f;
            break;
        case 'A':
            Line(0.20f, 0.86f, 0.50f, 0.14f);
            Line(0.50f, 0.14f, 0.80f, 0.86f);
            Line(0.30f, 0.62f, 0.70f, 0.62f);
            break;
        case 'B':
            Line(0.24f, 0.14f, 0.24f, 0.86f);
            Line(0.24f, 0.14f, 0.54f, 0.14f);
            Line(0.24f, 0.49f, 0.56f, 0.49f);
            Line(0.24f, 0.86f, 0.56f, 0.86f);
            AppendArcSegments(Out, 0.54f, 0.315f, 0.21f, 0.175f, -90.0f, 90.0f, 8);
            AppendArcSegments(Out, 0.56f, 0.675f, 0.22f, 0.185f, -90.0f, 90.0f, 8);
            break;
        case 'C':
            AppendArcSegments(Out, 0.53f, 0.50f, 0.29f, 0.36f, 42.0f, 318.0f, 14);
            break;
        case 'D':
            Line(0.24f, 0.14f, 0.24f, 0.86f);
            Line(0.24f, 0.14f, 0.48f, 0.14f);
            Line(0.24f, 0.86f, 0.48f, 0.86f);
            AppendArcSegments(Out, 0.48f, 0.50f, 0.30f, 0.36f, -90.0f, 90.0f, 12);
            break;
        case 'E':
            Line(0.24f, 0.14f, 0.24f, 0.86f);
            Line(0.24f, 0.14f, 0.76f, 0.14f);
            Line(0.24f, 0.50f, 0.68f, 0.50f);
            Line(0.24f, 0.86f, 0.76f, 0.86f);
            break;
        case 'F':
            Line(0.24f, 0.14f, 0.24f, 0.86f);
            Line(0.24f, 0.14f, 0.76f, 0.14f);
            Line(0.24f, 0.50f, 0.66f, 0.50f);
            break;
        case 'G':
            AppendArcSegments(Out, 0.52f, 0.50f, 0.29f, 0.36f, 25.0f, 322.0f, 14);
            Line(0.52f, 0.53f, 0.80f, 0.53f);
            Line(0.80f, 0.53f, 0.80f, 0.72f);
            break;
        case 'H':
            Line(0.24f, 0.14f, 0.24f, 0.86f);
            Line(0.76f, 0.14f, 0.76f, 0.86f);
            Line(0.24f, 0.50f, 0.76f, 0.50f);
            break;
        case 'I':
            Line(0.32f, 0.14f, 0.68f, 0.14f);
            Line(0.50f, 0.14f, 0.50f, 0.86f);
            Line(0.32f, 0.86f, 0.68f, 0.86f);
            OutAdvance = 0.44f;
            break;
        case 'J':
            Line(0.68f, 0.14f, 0.68f, 0.66f);
            AppendArcSegments(Out, 0.46f, 0.66f, 0.22f, 0.20f, 0.0f, 175.0f, 8);
            break;
        case 'K':
            Line(0.24f, 0.14f, 0.24f, 0.86f);
            Line(0.76f, 0.14f, 0.28f, 0.54f);
            Line(0.42f, 0.43f, 0.78f, 0.86f);
            break;
        case 'L':
            Line(0.24f, 0.14f, 0.24f, 0.86f);
            Line(0.24f, 0.86f, 0.76f, 0.86f);
            break;
        case 'M':
            Line(0.18f, 0.86f, 0.18f, 0.14f);
            Line(0.18f, 0.14f, 0.50f, 0.62f);
            Line(0.50f, 0.62f, 0.82f, 0.14f);
            Line(0.82f, 0.14f, 0.82f, 0.86f);
            OutAdvance = 0.72f;
            break;
        case 'N':
            Line(0.22f, 0.86f, 0.22f, 0.14f);
            Line(0.22f, 0.14f, 0.78f, 0.86f);
            Line(0.78f, 0.86f, 0.78f, 0.14f);
            break;
        case 'O':
            AppendArcSegments(Out, 0.50f, 0.50f, 0.29f, 0.36f, 0.0f, 360.0f, 16);
            break;
        case 'P':
            Line(0.24f, 0.14f, 0.24f, 0.86f);
            Line(0.24f, 0.14f, 0.55f, 0.14f);
            Line(0.24f, 0.52f, 0.55f, 0.52f);
            AppendArcSegments(Out, 0.55f, 0.33f, 0.22f, 0.19f, -90.0f, 90.0f, 8);
            break;
        case 'Q':
            AppendArcSegments(Out, 0.50f, 0.49f, 0.29f, 0.35f, 0.0f, 360.0f, 16);
            Line(0.56f, 0.64f, 0.82f, 0.88f);
            break;
        case 'R':
            Line(0.24f, 0.14f, 0.24f, 0.86f);
            Line(0.24f, 0.14f, 0.55f, 0.14f);
            Line(0.24f, 0.51f, 0.55f, 0.51f);
            AppendArcSegments(Out, 0.55f, 0.325f, 0.22f, 0.185f, -90.0f, 90.0f, 8);
            Line(0.52f, 0.51f, 0.78f, 0.86f);
            break;
        case 'S':
            AppendArcSegments(Out, 0.50f, 0.32f, 0.25f, 0.18f, 145.0f, 345.0f, 9);
            Line(0.27f, 0.39f, 0.73f, 0.61f);
            AppendArcSegments(Out, 0.50f, 0.68f, 0.26f, 0.18f, -35.0f, 165.0f, 9);
            break;
        case 'T':
            Line(0.20f, 0.14f, 0.80f, 0.14f);
            Line(0.50f, 0.14f, 0.50f, 0.86f);
            break;
        case 'U':
            Line(0.23f, 0.14f, 0.23f, 0.64f);
            Line(0.77f, 0.14f, 0.77f, 0.64f);
            AppendArcSegments(Out, 0.50f, 0.64f, 0.27f, 0.22f, 0.0f, 180.0f, 10);
            break;
        case 'V':
            Line(0.20f, 0.14f, 0.50f, 0.86f);
            Line(0.50f, 0.86f, 0.80f, 0.14f);
            break;
        case 'W':
            Line(0.14f, 0.14f, 0.31f, 0.86f);
            Line(0.31f, 0.86f, 0.50f, 0.36f);
            Line(0.50f, 0.36f, 0.69f, 0.86f);
            Line(0.69f, 0.86f, 0.86f, 0.14f);
            OutAdvance = 0.76f;
            break;
        case 'X':
            Line(0.22f, 0.14f, 0.78f, 0.86f);
            Line(0.78f, 0.14f, 0.22f, 0.86f);
            break;
        case 'Y':
            Line(0.20f, 0.14f, 0.50f, 0.52f);
            Line(0.80f, 0.14f, 0.50f, 0.52f);
            Line(0.50f, 0.52f, 0.50f, 0.86f);
            break;
        case 'Z':
            Line(0.22f, 0.14f, 0.78f, 0.14f);
            Line(0.78f, 0.14f, 0.22f, 0.86f);
            Line(0.22f, 0.86f, 0.78f, 0.86f);
            break;
        case '.':
            AppendArcSegments(Out, 0.50f, 0.83f, 0.04f, 0.04f, 0.0f, 360.0f, 6);
            OutAdvance = 0.32f;
            break;
        case ':':
            AppendArcSegments(Out, 0.50f, 0.38f, 0.04f, 0.04f, 0.0f, 360.0f, 6);
            AppendArcSegments(Out, 0.50f, 0.76f, 0.04f, 0.04f, 0.0f, 360.0f, 6);
            OutAdvance = 0.34f;
            break;
        case '-':
            Line(0.26f, 0.52f, 0.74f, 0.52f);
            OutAdvance = 0.50f;
            break;
        case '+':
            Line(0.24f, 0.50f, 0.76f, 0.50f);
            Line(0.50f, 0.24f, 0.50f, 0.76f);
            OutAdvance = 0.58f;
            break;
        case '/':
            Line(0.72f, 0.14f, 0.28f, 0.86f);
            OutAdvance = 0.46f;
            break;
        case '%':
            Line(0.76f, 0.16f, 0.24f, 0.84f);
            AppendArcSegments(Out, 0.31f, 0.28f, 0.10f, 0.10f, 0.0f, 360.0f, 8);
            AppendArcSegments(Out, 0.69f, 0.72f, 0.10f, 0.10f, 0.0f, 360.0f, 8);
            OutAdvance = 0.68f;
            break;
        case '|':
            Line(0.50f, 0.10f, 0.50f, 0.90f);
            OutAdvance = 0.34f;
            break;
        case '<':
            Line(0.68f, 0.22f, 0.28f, 0.50f);
            Line(0.28f, 0.50f, 0.68f, 0.78f);
            OutAdvance = 0.54f;
            break;
        case '>':
            Line(0.32f, 0.22f, 0.72f, 0.50f);
            Line(0.72f, 0.50f, 0.32f, 0.78f);
            OutAdvance = 0.54f;
            break;
        case '(':
            AppendArcSegments(Out, 0.62f, 0.50f, 0.22f, 0.38f, 115.0f, 245.0f, 10);
            OutAdvance = 0.38f;
            break;
        case ')':
            AppendArcSegments(Out, 0.38f, 0.50f, 0.22f, 0.38f, -65.0f, 65.0f, 10);
            OutAdvance = 0.38f;
            break;
        case '&':
            AppendArcSegments(Out, 0.46f, 0.30f, 0.16f, 0.15f, -45.0f, 255.0f, 10);
            AppendArcSegments(Out, 0.46f, 0.66f, 0.22f, 0.20f, 25.0f, 315.0f, 12);
            Line(0.32f, 0.42f, 0.78f, 0.86f);
            Line(0.76f, 0.56f, 0.58f, 0.82f);
            OutAdvance = 0.66f;
            break;
        case '!':
            Line(0.50f, 0.14f, 0.50f, 0.62f);
            AppendArcSegments(Out, 0.50f, 0.80f, 0.045f, 0.045f, 0.0f, 360.0f, 6);
            OutAdvance = 0.34f;
            break;
        default:
            OutAdvance = 0.34f;
            break;
    }

    if (Lower)
    {
        for (StrokeSegment& Seg : Out)
        {
            Seg.Ay = 0.86f - (0.86f - Seg.Ay) * 0.76f;
            Seg.By = 0.86f - (0.86f - Seg.By) * 0.76f;
            Seg.Ax = 0.50f + (Seg.Ax - 0.50f) * 0.88f;
            Seg.Bx = 0.50f + (Seg.Bx - 0.50f) * 0.88f;
        }
        OutAdvance *= 0.88f;
    }
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                               PROCEDURAL TYPEFACE SHEET
//------------------------------------------------------------------------------------------------------------------------

void ProceduralTypefaceSheet::InitializeGeometricTypeface()
{
    if (Initialized_)
    {
        return;
    }

    constexpr uint32_t GridCols = 12u;
    constexpr uint32_t CellPx   = 42u;
    constexpr float    StrokeHalfWidthNorm = 0.058f;

    Rgba8Texels_.assign(static_cast<std::size_t>(SheetWidthPx) * SheetHeightPx * 4u, 0u);
    std::vector<StrokeSegment> Strokes {};

    for (uint32_t Code = 32u; Code < 127u; ++Code)
    {
        const uint32_t Ordinal = Code - 32u;
        const uint32_t Col     = Ordinal % GridCols;
        const uint32_t Row     = Ordinal / GridCols;
        const uint32_t BaseX   = 4u + Col * CellPx;
        const uint32_t BaseY   = 4u + Row * CellPx;

        float Advance = 0.34f;
        ConstructVectorCharacterStrokes(static_cast<char>(Code), Strokes, Advance);

        CharacterCellMetric& Metric = Metrics_[Code];
        Metric.AdvanceRatio = Advance * 1.08f;
        Metric.Populated    = !Strokes.empty();
        Metric.UvMinX       = (static_cast<float>(BaseX) + 3.0f) / static_cast<float>(SheetWidthPx);
        Metric.UvMinY       = (static_cast<float>(BaseY) + 3.0f) / static_cast<float>(SheetHeightPx);
        Metric.UvMaxX       = (static_cast<float>(BaseX + CellPx) - 3.0f) / static_cast<float>(SheetWidthPx);
        Metric.UvMaxY       = (static_cast<float>(BaseY + CellPx) - 3.0f) / static_cast<float>(SheetHeightPx);

        if (Strokes.empty())
        {
            continue;
        }

        for (uint32_t Py = 0u; Py < CellPx; ++Py)
        {
            const float NormY = (static_cast<float>(Py) + 0.5f - 3.0f) / static_cast<float>(CellPx - 6u);
            for (uint32_t Px = 0u; Px < CellPx; ++Px)
            {
                const float NormX = (static_cast<float>(Px) + 0.5f - 3.0f) / static_cast<float>(CellPx - 6u);
                float MinDistNorm = 10.0f;
                for (const StrokeSegment& Seg : Strokes)
                {
                    MinDistNorm = std::min(MinDistNorm, PointToSegmentDistance(NormX, NormY, Seg));
                }

                const float SignedNorm = StrokeHalfWidthNorm - MinDistNorm;
                const float SignedPx   = SignedNorm * static_cast<float>(CellPx - 6u);
                const float Encoded    = std::clamp(0.5f + SignedPx / DistanceRangePx, 0.0f, 1.0f);
                const uint8_t Quantized = static_cast<uint8_t>(std::lround(Encoded * 255.0f));

                const std::size_t TexelIdx =
                    (static_cast<std::size_t>(BaseY + Py) * SheetWidthPx + static_cast<std::size_t>(BaseX + Px)) * 4u;
                Rgba8Texels_[TexelIdx + 0u] = Quantized;
                Rgba8Texels_[TexelIdx + 1u] = Quantized;
                Rgba8Texels_[TexelIdx + 2u] = Quantized;
                Rgba8Texels_[TexelIdx + 3u] = 255u;
            }
        }
    }

    Initialized_ = true;
}

const CharacterCellMetric& ProceduralTypefaceSheet::QueryCharacterMetric(char CharacterCode) const noexcept
{
    const uint32_t Index = static_cast<uint8_t>(CharacterCode);
    if (Index < Metrics_.size())
    {
        return Metrics_[Index];
    }
    return Metrics_[32u];
}

std::span<const uint8_t> ProceduralTypefaceSheet::InspectRgba8Texels() const noexcept
{
    return Rgba8Texels_;
}

bool ProceduralTypefaceSheet::QueryInitialized() const noexcept
{
    return Initialized_;
}

//------------------------------------------------------------------------------------------------------------------------
//                                              INSTRUMENT PRIMITIVE BUFFER
//------------------------------------------------------------------------------------------------------------------------

void InstrumentPrimitiveBuffer::ConfigureSurface(uint32_t WidthPx, uint32_t HeightPx) noexcept
{
    WidthPx_  = std::max(1u, WidthPx);
    HeightPx_ = std::max(1u, HeightPx);
    ResetEntries();
}

void InstrumentPrimitiveBuffer::ResetEntries() noexcept
{
    Entries_.clear();
    ClipStack_.clear();
    ClipStack_.push_back({
        0.0f,
        0.0f,
        static_cast<float>(WidthPx_),
        static_cast<float>(HeightPx_),
    });
}

void InstrumentPrimitiveBuffer::PushClipRegion(const ScissorRegionPx& Region)
{
    const ScissorRegionPx Current = QueryActiveClipRegion();
    ClipStack_.push_back({
        std::max(Current.MinimumX, Region.MinimumX),
        std::max(Current.MinimumY, Region.MinimumY),
        std::min(Current.MaximumX, Region.MaximumX),
        std::min(Current.MaximumY, Region.MaximumY),
    });
}

void InstrumentPrimitiveBuffer::PopClipRegion() noexcept
{
    if (ClipStack_.size() > 1u)
    {
        ClipStack_.pop_back();
    }
}

void InstrumentPrimitiveBuffer::AppendEntry(InstrumentPrimitiveEntry Entry)
{
    const ScissorRegionPx Clip = QueryActiveClipRegion();
    Entry.ClipScissorRect[0] = Clip.MinimumX;
    Entry.ClipScissorRect[1] = Clip.MinimumY;
    Entry.ClipScissorRect[2] = Clip.MaximumX;
    Entry.ClipScissorRect[3] = Clip.MaximumY;
    Entries_.push_back(Entry);
}

uint32_t InstrumentPrimitiveBuffer::QueryWidthPx() const noexcept
{
    return WidthPx_;
}

uint32_t InstrumentPrimitiveBuffer::QueryHeightPx() const noexcept
{
    return HeightPx_;
}

ScissorRegionPx InstrumentPrimitiveBuffer::QueryActiveClipRegion() const noexcept
{
    if (ClipStack_.empty())
    {
        return { 0.0f, 0.0f, static_cast<float>(WidthPx_), static_cast<float>(HeightPx_) };
    }
    return ClipStack_.back();
}

uint32_t InstrumentPrimitiveBuffer::QueryInstanceCount() const noexcept
{
    return static_cast<uint32_t>(Entries_.size());
}

std::span<const InstrumentPrimitiveEntry> InstrumentPrimitiveBuffer::InspectEntries() const noexcept
{
    return Entries_;
}

} // namespace Frontier::Components::Instrumentation
