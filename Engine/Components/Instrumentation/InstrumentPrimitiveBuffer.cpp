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
#include <fstream>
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

    // Chiseled octagonal motorsport glyphs (Codes 16..27: '0'..'9', 'R', 'N')
    if (ByteCode >= 16u && ByteCode <= 27u)
    {
        OutAdvance = 0.66f;
        switch (ByteCode)
        {
            case 16u: // Octagonal '0'
                Line(0.33f, 0.14f, 0.67f, 0.14f); Line(0.67f, 0.14f, 0.77f, 0.24f);
                Line(0.77f, 0.24f, 0.77f, 0.76f); Line(0.77f, 0.76f, 0.67f, 0.86f);
                Line(0.67f, 0.86f, 0.33f, 0.86f); Line(0.33f, 0.86f, 0.23f, 0.76f);
                Line(0.23f, 0.76f, 0.23f, 0.24f); Line(0.23f, 0.24f, 0.33f, 0.14f);
                break;
            case 17u: // Motorsport '1'
                Line(0.33f, 0.15f, 0.54f, 0.15f);
                Line(0.54f, 0.15f, 0.54f, 0.86f);
                Line(0.30f, 0.86f, 0.76f, 0.86f);
                OutAdvance = 0.62f;
                break;
            case 18u: // Octagonal '2'
                Line(0.23f, 0.25f, 0.33f, 0.14f); Line(0.33f, 0.14f, 0.67f, 0.14f);
                Line(0.67f, 0.14f, 0.77f, 0.24f); Line(0.77f, 0.24f, 0.77f, 0.43f);
                Line(0.77f, 0.43f, 0.23f, 0.75f); Line(0.23f, 0.75f, 0.23f, 0.86f);
                Line(0.23f, 0.86f, 0.78f, 0.86f);
                break;
            case 19u: // Octagonal '3'
                Line(0.24f, 0.23f, 0.33f, 0.14f); Line(0.33f, 0.14f, 0.67f, 0.14f);
                Line(0.67f, 0.14f, 0.77f, 0.24f); Line(0.77f, 0.24f, 0.77f, 0.42f);
                Line(0.77f, 0.42f, 0.68f, 0.50f); Line(0.38f, 0.50f, 0.68f, 0.50f);
                Line(0.68f, 0.50f, 0.77f, 0.58f); Line(0.77f, 0.58f, 0.77f, 0.76f);
                Line(0.77f, 0.76f, 0.67f, 0.86f); Line(0.67f, 0.86f, 0.33f, 0.86f);
                Line(0.33f, 0.86f, 0.24f, 0.77f);
                break;
            case 20u: // Motorsport '4'
                Line(0.64f, 0.86f, 0.64f, 0.14f);
                Line(0.64f, 0.14f, 0.21f, 0.63f);
                Line(0.21f, 0.63f, 0.80f, 0.63f);
                break;
            case 21u: // Chiseled '5'
                Line(0.76f, 0.14f, 0.23f, 0.14f); Line(0.23f, 0.14f, 0.23f, 0.47f);
                Line(0.23f, 0.47f, 0.66f, 0.47f); Line(0.66f, 0.47f, 0.77f, 0.57f);
                Line(0.77f, 0.57f, 0.77f, 0.75f); Line(0.77f, 0.75f, 0.66f, 0.86f);
                Line(0.66f, 0.86f, 0.33f, 0.86f); Line(0.33f, 0.86f, 0.23f, 0.76f);
                break;
            case 22u: // Octagonal '6'
                Line(0.74f, 0.23f, 0.65f, 0.14f); Line(0.65f, 0.14f, 0.34f, 0.14f);
                Line(0.34f, 0.14f, 0.23f, 0.25f); Line(0.23f, 0.25f, 0.23f, 0.75f);
                Line(0.23f, 0.75f, 0.34f, 0.86f); Line(0.34f, 0.86f, 0.66f, 0.86f);
                Line(0.66f, 0.86f, 0.77f, 0.75f); Line(0.77f, 0.75f, 0.77f, 0.57f);
                Line(0.77f, 0.57f, 0.66f, 0.48f); Line(0.66f, 0.48f, 0.23f, 0.48f);
                break;
            case 23u: // Motorsport '7'
                Line(0.23f, 0.22f, 0.23f, 0.14f);
                Line(0.23f, 0.14f, 0.78f, 0.14f);
                Line(0.78f, 0.14f, 0.42f, 0.86f);
                OutAdvance = 0.64f;
                break;
            case 24u: // Octagonal '8'
                Line(0.34f, 0.14f, 0.66f, 0.14f); Line(0.66f, 0.14f, 0.75f, 0.23f);
                Line(0.75f, 0.23f, 0.75f, 0.41f); Line(0.75f, 0.41f, 0.66f, 0.50f);
                Line(0.66f, 0.50f, 0.34f, 0.50f); Line(0.34f, 0.50f, 0.25f, 0.41f);
                Line(0.25f, 0.41f, 0.25f, 0.23f); Line(0.25f, 0.23f, 0.34f, 0.14f);
                Line(0.66f, 0.50f, 0.77f, 0.60f); Line(0.77f, 0.60f, 0.77f, 0.76f);
                Line(0.77f, 0.76f, 0.66f, 0.86f); Line(0.66f, 0.86f, 0.34f, 0.86f);
                Line(0.34f, 0.86f, 0.23f, 0.76f); Line(0.23f, 0.76f, 0.23f, 0.60f);
                Line(0.23f, 0.60f, 0.34f, 0.50f);
                break;
            case 25u: // Octagonal '9'
                Line(0.77f, 0.50f, 0.34f, 0.50f); Line(0.34f, 0.50f, 0.23f, 0.40f);
                Line(0.23f, 0.40f, 0.23f, 0.24f); Line(0.23f, 0.24f, 0.34f, 0.14f);
                Line(0.34f, 0.14f, 0.66f, 0.14f); Line(0.66f, 0.14f, 0.77f, 0.24f);
                Line(0.77f, 0.24f, 0.77f, 0.75f); Line(0.77f, 0.75f, 0.66f, 0.86f);
                Line(0.66f, 0.86f, 0.34f, 0.86f); Line(0.34f, 0.86f, 0.25f, 0.77f);
                break;
            case 26u: // Octagonal 'R'
                Line(0.24f, 0.86f, 0.24f, 0.14f); Line(0.24f, 0.14f, 0.65f, 0.14f);
                Line(0.65f, 0.14f, 0.76f, 0.24f); Line(0.76f, 0.24f, 0.76f, 0.42f);
                Line(0.76f, 0.42f, 0.65f, 0.52f); Line(0.65f, 0.52f, 0.24f, 0.52f);
                Line(0.54f, 0.52f, 0.77f, 0.86f);
                break;
            case 27u: // Octagonal 'N'
                Line(0.23f, 0.86f, 0.23f, 0.14f);
                Line(0.23f, 0.14f, 0.77f, 0.86f);
                Line(0.77f, 0.86f, 0.77f, 0.14f);
                break;
            default:
                break;
        }
        return;
    }

    // Full geometric Neo-Grotesque lowercase alphabet ('a'..'z') with true circular bowls, ascenders & non-bleeding descenders
    if (Lower)
    {
        switch (RawChar)
        {
            case 'a':
                AppendArcSegments(Out, 0.47f, 0.59f, 0.21f, 0.18f, 0.0f, 360.0f, 16);
                Line(0.68f, 0.40f, 0.68f, 0.77f);
                OutAdvance = 0.63f;
                return;
            case 'b':
                Line(0.28f, 0.16f, 0.28f, 0.77f);
                AppendArcSegments(Out, 0.49f, 0.59f, 0.21f, 0.18f, 0.0f, 360.0f, 16);
                OutAdvance = 0.64f;
                return;
            case 'c':
                AppendArcSegments(Out, 0.53f, 0.59f, 0.21f, 0.18f, 42.0f, 318.0f, 14);
                OutAdvance = 0.57f;
                return;
            case 'd':
                Line(0.72f, 0.16f, 0.72f, 0.77f);
                AppendArcSegments(Out, 0.51f, 0.59f, 0.21f, 0.18f, 0.0f, 360.0f, 16);
                OutAdvance = 0.64f;
                return;
            case 'e':
                AppendArcSegments(Out, 0.50f, 0.59f, 0.22f, 0.18f, 32.0f, 360.0f, 15);
                Line(0.28f, 0.58f, 0.72f, 0.58f);
                OutAdvance = 0.62f;
                return;
            case 'f':
                Line(0.47f, 0.26f, 0.47f, 0.77f);
                AppendArcSegments(Out, 0.60f, 0.26f, 0.13f, 0.10f, 180.0f, 330.0f, 8);
                Line(0.31f, 0.42f, 0.64f, 0.42f);
                OutAdvance = 0.45f;
                return;
            case 'g':
                AppendArcSegments(Out, 0.49f, 0.56f, 0.20f, 0.16f, 0.0f, 360.0f, 16);
                Line(0.69f, 0.40f, 0.69f, 0.75f);
                AppendArcSegments(Out, 0.49f, 0.75f, 0.20f, 0.10f, 0.0f, 155.0f, 10);
                OutAdvance = 0.63f;
                return;
            case 'h':
                Line(0.28f, 0.16f, 0.28f, 0.77f);
                AppendArcSegments(Out, 0.50f, 0.53f, 0.22f, 0.13f, 180.0f, 360.0f, 10);
                Line(0.72f, 0.53f, 0.72f, 0.77f);
                OutAdvance = 0.63f;
                return;
            case 'i':
                Line(0.50f, 0.40f, 0.50f, 0.77f);
                AppendArcSegments(Out, 0.50f, 0.24f, 0.038f, 0.038f, 0.0f, 360.0f, 8);
                OutAdvance = 0.35f;
                return;
            case 'j':
                Line(0.55f, 0.40f, 0.55f, 0.75f);
                AppendArcSegments(Out, 0.43f, 0.75f, 0.12f, 0.10f, 0.0f, 155.0f, 8);
                AppendArcSegments(Out, 0.55f, 0.24f, 0.038f, 0.038f, 0.0f, 360.0f, 8);
                OutAdvance = 0.37f;
                return;
            case 'k':
                Line(0.29f, 0.16f, 0.29f, 0.77f);
                Line(0.70f, 0.41f, 0.32f, 0.60f);
                Line(0.45f, 0.54f, 0.72f, 0.77f);
                OutAdvance = 0.59f;
                return;
            case 'l':
                Line(0.50f, 0.16f, 0.50f, 0.77f);
                OutAdvance = 0.34f;
                return;
            case 'm':
                Line(0.16f, 0.40f, 0.16f, 0.77f);
                AppendArcSegments(Out, 0.33f, 0.51f, 0.17f, 0.11f, 180.0f, 360.0f, 9);
                Line(0.50f, 0.51f, 0.50f, 0.77f);
                AppendArcSegments(Out, 0.67f, 0.51f, 0.17f, 0.11f, 180.0f, 360.0f, 9);
                Line(0.84f, 0.51f, 0.84f, 0.77f);
                OutAdvance = 0.82f;
                return;
            case 'n':
                Line(0.28f, 0.40f, 0.28f, 0.77f);
                AppendArcSegments(Out, 0.50f, 0.53f, 0.22f, 0.13f, 180.0f, 360.0f, 10);
                Line(0.72f, 0.53f, 0.72f, 0.77f);
                OutAdvance = 0.63f;
                return;
            case 'o':
                AppendArcSegments(Out, 0.50f, 0.59f, 0.22f, 0.18f, 0.0f, 360.0f, 16);
                OutAdvance = 0.63f;
                return;
            case 'p':
                Line(0.28f, 0.40f, 0.28f, 0.85f);
                AppendArcSegments(Out, 0.49f, 0.57f, 0.21f, 0.17f, 0.0f, 360.0f, 16);
                OutAdvance = 0.64f;
                return;
            case 'q':
                Line(0.72f, 0.40f, 0.72f, 0.85f);
                AppendArcSegments(Out, 0.51f, 0.57f, 0.21f, 0.17f, 0.0f, 360.0f, 16);
                OutAdvance = 0.64f;
                return;
            case 'r':
                Line(0.34f, 0.40f, 0.34f, 0.77f);
                AppendArcSegments(Out, 0.53f, 0.51f, 0.19f, 0.11f, 180.0f, 315.0f, 9);
                OutAdvance = 0.46f;
                return;
            case 's':
                AppendArcSegments(Out, 0.50f, 0.49f, 0.19f, 0.09f, 145.0f, 355.0f, 10);
                Line(0.33f, 0.53f, 0.67f, 0.64f);
                AppendArcSegments(Out, 0.50f, 0.68f, 0.20f, 0.09f, -35.0f, 170.0f, 10);
                OutAdvance = 0.56f;
                return;
            case 't':
                Line(0.48f, 0.23f, 0.48f, 0.69f);
                AppendArcSegments(Out, 0.57f, 0.69f, 0.09f, 0.08f, 45.0f, 180.0f, 7);
                Line(0.31f, 0.41f, 0.67f, 0.41f);
                OutAdvance = 0.45f;
                return;
            case 'u':
                Line(0.28f, 0.40f, 0.28f, 0.64f);
                AppendArcSegments(Out, 0.50f, 0.64f, 0.22f, 0.13f, 0.0f, 180.0f, 10);
                Line(0.72f, 0.40f, 0.72f, 0.77f);
                OutAdvance = 0.63f;
                return;
            case 'v':
                Line(0.26f, 0.40f, 0.50f, 0.77f);
                Line(0.50f, 0.77f, 0.74f, 0.40f);
                OutAdvance = 0.57f;
                return;
            case 'w':
                Line(0.16f, 0.40f, 0.32f, 0.77f);
                Line(0.32f, 0.77f, 0.50f, 0.50f);
                Line(0.50f, 0.50f, 0.68f, 0.77f);
                Line(0.68f, 0.77f, 0.84f, 0.40f);
                OutAdvance = 0.79f;
                return;
            case 'x':
                Line(0.27f, 0.40f, 0.73f, 0.77f);
                Line(0.73f, 0.40f, 0.27f, 0.77f);
                OutAdvance = 0.56f;
                return;
            case 'y':
                Line(0.26f, 0.40f, 0.50f, 0.74f);
                Line(0.74f, 0.40f, 0.41f, 0.85f);
                OutAdvance = 0.58f;
                return;
            case 'z':
                Line(0.28f, 0.41f, 0.72f, 0.41f);
                Line(0.72f, 0.41f, 0.28f, 0.77f);
                Line(0.28f, 0.77f, 0.72f, 0.77f);
                OutAdvance = 0.56f;
                return;
            default:
                break;
        }
    }

    switch (Upper)
    {
        case '0':
            AppendArcSegments(Out, 0.50f, 0.34f, 0.27f, 0.20f, 180.0f, 360.0f, 10);
            AppendArcSegments(Out, 0.50f, 0.66f, 0.27f, 0.20f, 0.0f, 180.0f, 10);
            Line(0.23f, 0.34f, 0.23f, 0.66f);
            Line(0.77f, 0.34f, 0.77f, 0.66f);
            OutAdvance = 0.64f;
            break;
        case '1':
            Line(0.34f, 0.26f, 0.52f, 0.14f);
            Line(0.52f, 0.14f, 0.52f, 0.86f);
            Line(0.32f, 0.86f, 0.72f, 0.86f);
            OutAdvance = 0.64f;
            break;
        case '2':
            AppendArcSegments(Out, 0.50f, 0.33f, 0.25f, 0.19f, 195.0f, 385.0f, 10);
            Line(0.73f, 0.41f, 0.24f, 0.86f);
            Line(0.24f, 0.86f, 0.74f, 0.86f);
            OutAdvance = 0.68f;
            break;
        case '3':
            AppendArcSegments(Out, 0.48f, 0.32f, 0.25f, 0.18f, 200.0f, 450.0f, 10);
            AppendArcSegments(Out, 0.49f, 0.68f, 0.27f, 0.18f, -90.0f, 165.0f, 10);
            Line(0.40f, 0.50f, 0.50f, 0.50f);
            OutAdvance = 0.64f;
            break;
        case '4':
            Line(0.64f, 0.14f, 0.22f, 0.64f);
            Line(0.22f, 0.64f, 0.76f, 0.64f);
            Line(0.64f, 0.14f, 0.64f, 0.86f);
            OutAdvance = 0.68f;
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
        case ',':
            AppendArcSegments(Out, 0.52f, 0.74f, 0.035f, 0.035f, 0.0f, 360.0f, 6);
            Line(0.54f, 0.74f, 0.45f, 0.84f);
            OutAdvance = 0.32f;
            break;
        case '^':
            AppendArcSegments(Out, 0.48f, 0.25f, 0.13f, 0.13f, 0.0f, 360.0f, 10);
            OutAdvance = 0.38f;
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
        case '~':
            AppendArcSegments(Out, 0.35f, 0.52f, 0.15f, 0.08f, 180.0f, 360.0f, 8);
            AppendArcSegments(Out, 0.65f, 0.52f, 0.15f, 0.08f, 0.0f, 180.0f, 8);
            OutAdvance = 0.58f;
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
    if (Initialized_ && !CustomTypefaceActive_)
    {
        return;
    }

    constexpr uint32_t GridCols = 12u;
    constexpr uint32_t CellPx   = 42u;
    constexpr float    StrokeHalfWidthNorm = 0.058f;

    ActiveSheetWidthPx_   = SheetWidthPx;
    ActiveSheetHeightPx_  = SheetHeightPx;
    ActiveTypefaceLabel_  = "ProceduralGeometric";
    CustomTypefaceActive_ = false;
    Metrics_              = {};
    Rgba8Texels_.assign(static_cast<std::size_t>(SheetWidthPx) * SheetHeightPx * 4u, 0u);
    std::vector<StrokeSegment> Strokes {};

    auto RasterizeCharacterSlot = [&](uint32_t Code, uint32_t Ordinal)
    {
        const uint32_t Col   = Ordinal % GridCols;
        const uint32_t Row   = Ordinal / GridCols;
        const uint32_t BaseX = 4u + Col * GridCols * 0u + Col * CellPx;
        const uint32_t BaseY = 4u + Row * CellPx;

        float Advance = 0.34f;
        ConstructVectorCharacterStrokes(static_cast<char>(Code), Strokes, Advance);

        CharacterCellMetric& Metric = Metrics_[Code];
        Metric.AdvanceRatio    = Advance * 1.08f;
        Metric.QuadWidthRatio  = 1.18f;
        Metric.QuadHeightRatio = 1.18f;
        Metric.Populated       = !Strokes.empty();
        Metric.UvMinX          = (static_cast<float>(BaseX) + 3.0f) / static_cast<float>(SheetWidthPx);
        Metric.UvMinY          = (static_cast<float>(BaseY) + 3.0f) / static_cast<float>(SheetHeightPx);
        Metric.UvMaxX          = (static_cast<float>(BaseX + CellPx) - 3.0f) / static_cast<float>(SheetWidthPx);
        Metric.UvMaxY          = (static_cast<float>(BaseY + CellPx) - 3.0f) / static_cast<float>(SheetHeightPx);

        if (Strokes.empty())
        {
            return;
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

                const float SignedNorm  = StrokeHalfWidthNorm - MinDistNorm;
                const float SignedPx    = SignedNorm * static_cast<float>(CellPx - 6u);
                const float Encoded     = std::clamp(0.5f + SignedPx / DistanceRangePx, 0.0f, 1.0f);
                const uint8_t Quantized = static_cast<uint8_t>(std::lround(Encoded * 255.0f));

                const std::size_t TexelIdx =
                    (static_cast<std::size_t>(BaseY + Py) * SheetWidthPx + static_cast<std::size_t>(BaseX + Px)) * 4u;
                Rgba8Texels_[TexelIdx + 0u] = Quantized;
                Rgba8Texels_[TexelIdx + 1u] = Quantized;
                Rgba8Texels_[TexelIdx + 2u] = Quantized;
                Rgba8Texels_[TexelIdx + 3u] = 255u;
            }
        }
    };

    for (uint32_t Code = 32u; Code < 127u; ++Code)
    {
        RasterizeCharacterSlot(Code, Code - 32u);
    }
    for (uint32_t Code = 16u; Code <= 27u; ++Code)
    {
        RasterizeCharacterSlot(Code, 96u + (Code - 16u));
    }

    Initialized_ = true;
}

namespace
{

[[nodiscard]] uint16_t ReadBeU16(std::span<const uint8_t> Bytes, std::size_t Offset) noexcept
{
    if (Offset + 2u > Bytes.size())
    {
        return 0u;
    }
    return static_cast<uint16_t>((static_cast<uint16_t>(Bytes[Offset]) << 8u) | static_cast<uint16_t>(Bytes[Offset + 1u]));
}

[[nodiscard]] int16_t ReadBeS16(std::span<const uint8_t> Bytes, std::size_t Offset) noexcept
{
    return static_cast<int16_t>(ReadBeU16(Bytes, Offset));
}

[[nodiscard]] uint32_t ReadBeU32(std::span<const uint8_t> Bytes, std::size_t Offset) noexcept
{
    if (Offset + 4u > Bytes.size())
    {
        return 0u;
    }
    return (static_cast<uint32_t>(Bytes[Offset]) << 24u) |
           (static_cast<uint32_t>(Bytes[Offset + 1u]) << 16u) |
           (static_cast<uint32_t>(Bytes[Offset + 2u]) << 8u) |
           static_cast<uint32_t>(Bytes[Offset + 3u]);
}

struct SfntSectionSpan
{
    std::size_t Offset = 0u;
    std::size_t Length = 0u;
    bool        Found  = false;
};

[[nodiscard]] SfntSectionSpan LocateSfntSection(std::span<const uint8_t> Bytes, const char Tag[4]) noexcept
{
    if (Bytes.size() < 12u)
    {
        return {};
    }
    const uint16_t SectionCount = ReadBeU16(Bytes, 4u);
    for (uint16_t Idx = 0u; Idx < SectionCount; ++Idx)
    {
        const std::size_t DirOff = 12u + static_cast<std::size_t>(Idx) * 16u;
        if (DirOff + 16u > Bytes.size())
        {
            break;
        }
        if (Bytes[DirOff + 0u] == static_cast<uint8_t>(Tag[0]) &&
            Bytes[DirOff + 1u] == static_cast<uint8_t>(Tag[1]) &&
            Bytes[DirOff + 2u] == static_cast<uint8_t>(Tag[2]) &&
            Bytes[DirOff + 3u] == static_cast<uint8_t>(Tag[3]))
        {
            const std::size_t Off = ReadBeU32(Bytes, DirOff + 8u);
            const std::size_t Len = ReadBeU32(Bytes, DirOff + 12u);
            if (Off <= Bytes.size() && Len <= Bytes.size() - Off)
            {
                return { Off, Len, true };
            }
        }
    }
    return {};
}

[[nodiscard]] uint32_t LookupCmapOutlineIndex(
    std::span<const uint8_t> Bytes,
    const SfntSectionSpan&   CmapSec,
    uint32_t                 CodePoint) noexcept
{
    if (!CmapSec.Found || CmapSec.Length < 4u)
    {
        return 0u;
    }
    const uint16_t SubCount = ReadBeU16(Bytes, CmapSec.Offset + 2u);
    std::size_t Format12Off = 0u;
    std::size_t Format4Off  = 0u;

    for (uint16_t Idx = 0u; Idx < SubCount; ++Idx)
    {
        const std::size_t RecOff = CmapSec.Offset + 4u + static_cast<std::size_t>(Idx) * 8u;
        if (RecOff + 8u > CmapSec.Offset + CmapSec.Length)
        {
            break;
        }
        const uint16_t PlatformId = ReadBeU16(Bytes, RecOff + 0u);
        const uint16_t EncodingId = ReadBeU16(Bytes, RecOff + 2u);
        const uint32_t RelSubOff  = ReadBeU32(Bytes, RecOff + 4u);
        if (RelSubOff >= CmapSec.Length)
        {
            continue;
        }
        const std::size_t SubOff = CmapSec.Offset + RelSubOff;
        const uint16_t    Format = ReadBeU16(Bytes, SubOff);
        const bool UnicodeCompatible =
            (PlatformId == 0u) ||
            (PlatformId == 3u && (EncodingId == 1u || EncodingId == 10u));
        if (!UnicodeCompatible)
        {
            continue;
        }
        if (Format == 12u && Format12Off == 0u)
        {
            Format12Off = SubOff;
        }
        else if (Format == 4u && Format4Off == 0u)
        {
            Format4Off = SubOff;
        }
    }

    if (Format12Off != 0u && Format12Off + 16u <= Bytes.size())
    {
        const uint32_t GroupCount = ReadBeU32(Bytes, Format12Off + 12u);
        for (uint32_t Grp = 0u; Grp < GroupCount; ++Grp)
        {
            const std::size_t GOff = Format12Off + 16u + static_cast<std::size_t>(Grp) * 12u;
            if (GOff + 12u > Bytes.size())
            {
                break;
            }
            const uint32_t StartChar = ReadBeU32(Bytes, GOff + 0u);
            const uint32_t EndChar   = ReadBeU32(Bytes, GOff + 4u);
            const uint32_t StartIdx  = ReadBeU32(Bytes, GOff + 8u);
            if (CodePoint >= StartChar && CodePoint <= EndChar)
            {
                return StartIdx + (CodePoint - StartChar);
            }
        }
    }

    if (Format4Off != 0u && CodePoint <= 0xFFFFu && Format4Off + 14u <= Bytes.size())
    {
        const uint16_t SegCountX2 = ReadBeU16(Bytes, Format4Off + 6u);
        const uint16_t SegCount   = SegCountX2 / 2u;
        const std::size_t EndCodesOff   = Format4Off + 14u;
        const std::size_t StartCodesOff = EndCodesOff + SegCountX2 + 2u;
        const std::size_t IdDeltaOff    = StartCodesOff + SegCountX2;
        const std::size_t IdRangeOff    = IdDeltaOff + SegCountX2;
        if (IdRangeOff + SegCountX2 <= Bytes.size())
        {
            for (uint16_t Seg = 0u; Seg < SegCount; ++Seg)
            {
                const uint16_t EndCode   = ReadBeU16(Bytes, EndCodesOff + Seg * 2u);
                const uint16_t StartCode = ReadBeU16(Bytes, StartCodesOff + Seg * 2u);
                if (CodePoint < StartCode || CodePoint > EndCode)
                {
                    continue;
                }
                const int16_t  IdDelta       = ReadBeS16(Bytes, IdDeltaOff + Seg * 2u);
                const uint16_t RangeOffPos   = static_cast<uint16_t>(Seg * 2u);
                const uint16_t IdRangeOffset = ReadBeU16(Bytes, IdRangeOff + RangeOffPos);
                if (IdRangeOffset == 0u)
                {
                    return static_cast<uint16_t>(static_cast<int32_t>(CodePoint) + IdDelta);
                }
                const std::size_t IndexAddr =
                    (IdRangeOff + RangeOffPos) + IdRangeOffset + 2u * static_cast<std::size_t>(CodePoint - StartCode);
                if (IndexAddr + 2u > Bytes.size())
                {
                    return 0u;
                }
                const uint16_t RawIdx = ReadBeU16(Bytes, IndexAddr);
                return RawIdx == 0u ? 0u : static_cast<uint16_t>(static_cast<int32_t>(RawIdx) + IdDelta);
            }
        }
    }
    return 0u;
}

struct OutlinePoint
{
    float X       = 0.0f;
    float Y       = 0.0f;
    bool  CurveOn = true;
};

void AppendQuadraticFlattened(
    std::vector<StrokeSegment>& OutEdges,
    float                       X0,
    float                       Y0,
    float                       Cx,
    float                       Cy,
    float                       X2,
    float                       Y2)
{
    constexpr int Subdivisions = 8;
    float PrevX = X0;
    float PrevY = Y0;
    for (int Step = 1; Step <= Subdivisions; ++Step)
    {
        const float T  = static_cast<float>(Step) / static_cast<float>(Subdivisions);
        const float Om = 1.0f - T;
        const float Nx = Om * Om * X0 + 2.0f * Om * T * Cx + T * T * X2;
        const float Ny = Om * Om * Y0 + 2.0f * Om * T * Cy + T * T * Y2;
        OutEdges.push_back({ PrevX, PrevY, Nx, Ny });
        PrevX = Nx;
        PrevY = Ny;
    }
}

void ExtractTrueTypeOutlineEdges(
    std::span<const uint8_t>    Bytes,
    const SfntSectionSpan&      LocaSec,
    const SfntSectionSpan&      GlyfSec,
    int16_t                     LocFormat,
    uint16_t                    TotalOutlines,
    uint32_t                    OutlineIdx,
    float                       M00,
    float                       M01,
    float                       M10,
    float                       M11,
    float                       OffsetX,
    float                       OffsetY,
    int                         RecursionDepth,
    std::vector<StrokeSegment>& OutEdges)
{
    if (RecursionDepth > 6 || OutlineIdx >= TotalOutlines)
    {
        return;
    }

    std::size_t RelStart = 0u;
    std::size_t RelEnd   = 0u;
    if (LocFormat == 0)
    {
        const std::size_t Off = LocaSec.Offset + static_cast<std::size_t>(OutlineIdx) * 2u;
        if (Off + 4u > LocaSec.Offset + LocaSec.Length)
        {
            return;
        }
        RelStart = static_cast<std::size_t>(ReadBeU16(Bytes, Off)) * 2u;
        RelEnd   = static_cast<std::size_t>(ReadBeU16(Bytes, Off + 2u)) * 2u;
    }
    else
    {
        const std::size_t Off = LocaSec.Offset + static_cast<std::size_t>(OutlineIdx) * 4u;
        if (Off + 8u > LocaSec.Offset + LocaSec.Length)
        {
            return;
        }
        RelStart = ReadBeU32(Bytes, Off);
        RelEnd   = ReadBeU32(Bytes, Off + 4u);
    }

    if (RelStart >= RelEnd || RelEnd > GlyfSec.Length)
    {
        return;
    }

    const std::size_t GOff = GlyfSec.Offset + RelStart;
    if (GOff + 10u > Bytes.size())
    {
        return;
    }

    const int16_t ContourCount = ReadBeS16(Bytes, GOff);
    auto TransformPt = [&](float Px, float Py, float& Ox, float& Oy) noexcept
    {
        Ox = M00 * Px + M10 * Py + OffsetX;
        Oy = M01 * Px + M11 * Py + OffsetY;
    };

    if (ContourCount > 0)
    {
        const std::size_t EndPtsOff = GOff + 10u;
        if (EndPtsOff + static_cast<std::size_t>(ContourCount) * 2u + 2u > Bytes.size())
        {
            return;
        }
        std::vector<uint16_t> ContourEnds(static_cast<std::size_t>(ContourCount));
        for (int16_t C = 0; C < ContourCount; ++C)
        {
            ContourEnds[static_cast<std::size_t>(C)] = ReadBeU16(Bytes, EndPtsOff + static_cast<std::size_t>(C) * 2u);
        }
        const uint16_t PointTotal = static_cast<uint16_t>(ContourEnds.back() + 1u);
        const uint16_t InstrLen   = ReadBeU16(Bytes, EndPtsOff + static_cast<std::size_t>(ContourCount) * 2u);
        std::size_t Cursor        = EndPtsOff + static_cast<std::size_t>(ContourCount) * 2u + 2u + InstrLen;

        std::vector<uint8_t> PointAttrs {};
        PointAttrs.reserve(PointTotal);
        while (PointAttrs.size() < PointTotal && Cursor < Bytes.size())
        {
            const uint8_t Attr = Bytes[Cursor++];
            PointAttrs.push_back(Attr);
            if ((Attr & 0x08u) != 0u && Cursor < Bytes.size())
            {
                const uint8_t RepeatCount = Bytes[Cursor++];
                for (uint8_t R = 0u; R < RepeatCount && PointAttrs.size() < PointTotal; ++R)
                {
                    PointAttrs.push_back(Attr);
                }
            }
        }
        if (PointAttrs.size() < PointTotal)
        {
            return;
        }

        std::vector<OutlinePoint> RawPts(PointTotal);
        int32_t AccumX = 0;
        for (uint16_t Idx = 0u; Idx < PointTotal; ++Idx)
        {
            const uint8_t Attr = PointAttrs[Idx];
            if ((Attr & 0x02u) != 0u)
            {
                if (Cursor >= Bytes.size()) return;
                const int32_t Mag = Bytes[Cursor++];
                AccumX += ((Attr & 0x10u) != 0u) ? Mag : -Mag;
            }
            else if ((Attr & 0x10u) == 0u)
            {
                if (Cursor + 2u > Bytes.size()) return;
                AccumX += ReadBeS16(Bytes, Cursor);
                Cursor += 2u;
            }
            RawPts[Idx].X       = static_cast<float>(AccumX);
            RawPts[Idx].CurveOn = ((Attr & 0x01u) != 0u);
        }

        int32_t AccumY = 0;
        for (uint16_t Idx = 0u; Idx < PointTotal; ++Idx)
        {
            const uint8_t Attr = PointAttrs[Idx];
            if ((Attr & 0x04u) != 0u)
            {
                if (Cursor >= Bytes.size()) return;
                const int32_t Mag = Bytes[Cursor++];
                AccumY += ((Attr & 0x20u) != 0u) ? Mag : -Mag;
            }
            else if ((Attr & 0x20u) == 0u)
            {
                if (Cursor + 2u > Bytes.size()) return;
                AccumY += ReadBeS16(Bytes, Cursor);
                Cursor += 2u;
            }
            float Tx = 0.0f;
            float Ty = 0.0f;
            TransformPt(RawPts[Idx].X, static_cast<float>(AccumY), Tx, Ty);
            RawPts[Idx].X = Tx;
            RawPts[Idx].Y = Ty;
        }

        uint16_t StartIdx = 0u;
        for (int16_t C = 0; C < ContourCount; ++C)
        {
            const uint16_t EndIdx = ContourEnds[static_cast<std::size_t>(C)];
            const uint16_t Count  = static_cast<uint16_t>(EndIdx - StartIdx + 1u);
            if (Count >= 2u)
            {
                std::vector<OutlinePoint> Expanded {};
                Expanded.reserve(static_cast<std::size_t>(Count) * 2u);
                for (uint16_t Local = 0u; Local < Count; ++Local)
                {
                    const OutlinePoint& Cur  = RawPts[StartIdx + Local];
                    const OutlinePoint& Next = RawPts[StartIdx + ((Local + 1u) % Count)];
                    Expanded.push_back(Cur);
                    if (!Cur.CurveOn && !Next.CurveOn)
                    {
                        Expanded.push_back({ 0.5f * (Cur.X + Next.X), 0.5f * (Cur.Y + Next.Y), true });
                    }
                }

                const std::size_t ExpN = Expanded.size();
                std::size_t FirstOn = 0u;
                while (FirstOn < ExpN && !Expanded[FirstOn].CurveOn)
                {
                    ++FirstOn;
                }
                if (FirstOn < ExpN)
                {
                    std::size_t StepIdx = 0u;
                    while (StepIdx < ExpN)
                    {
                        const OutlinePoint& P0 = Expanded[(FirstOn + StepIdx) % ExpN];
                        const OutlinePoint& P1 = Expanded[(FirstOn + StepIdx + 1u) % ExpN];
                        if (P1.CurveOn)
                        {
                            OutEdges.push_back({ P0.X, P0.Y, P1.X, P1.Y });
                            StepIdx += 1u;
                        }
                        else
                        {
                            const OutlinePoint& P2 = Expanded[(FirstOn + StepIdx + 2u) % ExpN];
                            AppendQuadraticFlattened(OutEdges, P0.X, P0.Y, P1.X, P1.Y, P2.X, P2.Y);
                            StepIdx += 2u;
                        }
                    }
                }
            }
            StartIdx = static_cast<uint16_t>(EndIdx + 1u);
        }
    }
    else if (ContourCount < 0)
    {
        std::size_t CompOff = GOff + 10u;
        uint16_t CompMask   = 0x0020u;
        while ((CompMask & 0x0020u) != 0u && CompOff + 4u <= Bytes.size())
        {
            CompMask = ReadBeU16(Bytes, CompOff);
            const uint16_t SubOutlineIdx = ReadBeU16(Bytes, CompOff + 2u);
            CompOff += 4u;

            float Dx = 0.0f;
            float Dy = 0.0f;
            if ((CompMask & 0x0001u) != 0u)
            {
                if (CompOff + 4u > Bytes.size()) break;
                if ((CompMask & 0x0002u) != 0u)
                {
                    Dx = static_cast<float>(ReadBeS16(Bytes, CompOff));
                    Dy = static_cast<float>(ReadBeS16(Bytes, CompOff + 2u));
                }
                CompOff += 4u;
            }
            else
            {
                if (CompOff + 2u > Bytes.size()) break;
                if ((CompMask & 0x0002u) != 0u)
                {
                    Dx = static_cast<float>(static_cast<int8_t>(Bytes[CompOff]));
                    Dy = static_cast<float>(static_cast<int8_t>(Bytes[CompOff + 1u]));
                }
                CompOff += 2u;
            }

            float SubA = 1.0f, SubB = 0.0f, SubC = 0.0f, SubD = 1.0f;
            if ((CompMask & 0x0008u) != 0u)
            {
                if (CompOff + 2u > Bytes.size()) break;
                SubA = SubD = static_cast<float>(ReadBeS16(Bytes, CompOff)) / 16384.0f;
                CompOff += 2u;
            }
            else if ((CompMask & 0x0040u) != 0u)
            {
                if (CompOff + 4u > Bytes.size()) break;
                SubA = static_cast<float>(ReadBeS16(Bytes, CompOff)) / 16384.0f;
                SubD = static_cast<float>(ReadBeS16(Bytes, CompOff + 2u)) / 16384.0f;
                CompOff += 4u;
            }
            else if ((CompMask & 0x0080u) != 0u)
            {
                if (CompOff + 8u > Bytes.size()) break;
                SubA = static_cast<float>(ReadBeS16(Bytes, CompOff + 0u)) / 16384.0f;
                SubB = static_cast<float>(ReadBeS16(Bytes, CompOff + 2u)) / 16384.0f;
                SubC = static_cast<float>(ReadBeS16(Bytes, CompOff + 4u)) / 16384.0f;
                SubD = static_cast<float>(ReadBeS16(Bytes, CompOff + 6u)) / 16384.0f;
                CompOff += 8u;
            }

            const float Comb00 = M00 * SubA + M10 * SubB;
            const float Comb01 = M01 * SubA + M11 * SubB;
            const float Comb10 = M00 * SubC + M10 * SubD;
            const float Comb11 = M01 * SubC + M11 * SubD;
            const float CombOx = M00 * Dx + M10 * Dy + OffsetX;
            const float CombOy = M01 * Dx + M11 * Dy + OffsetY;

            ExtractTrueTypeOutlineEdges(
                Bytes, LocaSec, GlyfSec, LocFormat, TotalOutlines, SubOutlineIdx,
                Comb00, Comb01, Comb10, Comb11, CombOx, CombOy,
                RecursionDepth + 1, OutEdges);
        }
    }
}

[[nodiscard]] bool VerifyPointInsideContours(float Qx, float Qy, const std::vector<StrokeSegment>& Edges) noexcept
{
    int WindingCount = 0;
    for (const StrokeSegment& E : Edges)
    {
        if (E.Ay <= Qy)
        {
            if (E.By > Qy)
            {
                const float Cross = (E.Bx - E.Ax) * (Qy - E.Ay) - (Qx - E.Ax) * (E.By - E.Ay);
                if (Cross > 0.0f)
                {
                    ++WindingCount;
                }
            }
        }
        else if (E.By <= Qy)
        {
            const float Cross = (E.Bx - E.Ax) * (Qy - E.Ay) - (Qx - E.Ax) * (E.By - E.Ay);
            if (Cross < 0.0f)
            {
                --WindingCount;
            }
        }
    }
    return WindingCount != 0;
}

} // namespace

bool ProceduralTypefaceSheet::LoadTrueTypeFile(
    const std::filesystem::path& FontFilePath,
    bool                         RetainOctagonalNumerics)
{
    std::ifstream Stream(FontFilePath, std::ios::binary | std::ios::ate);
    if (!Stream)
    {
        return false;
    }
    const std::streamsize ByteLen = Stream.tellg();
    if (ByteLen <= 64)
    {
        return false;
    }
    Stream.seekg(0, std::ios::beg);
    std::vector<uint8_t> Bytes(static_cast<std::size_t>(ByteLen));
    if (!Stream.read(reinterpret_cast<char*>(Bytes.data()), ByteLen))
    {
        return false;
    }
    return LoadTrueTypeMemory(Bytes, FontFilePath.stem().string(), RetainOctagonalNumerics);
}

bool ProceduralTypefaceSheet::LoadTrueTypeMemory(
    std::span<const uint8_t> FontBytes,
    std::string_view         TypefaceLabel,
    bool                     RetainOctagonalNumerics)
{
    const SfntSectionSpan HeadSec = LocateSfntSection(FontBytes, "head");
    const SfntSectionSpan HheaSec = LocateSfntSection(FontBytes, "hhea");
    const SfntSectionSpan MaxpSec = LocateSfntSection(FontBytes, "maxp");
    const SfntSectionSpan HmtxSec = LocateSfntSection(FontBytes, "hmtx");
    const SfntSectionSpan LocaSec = LocateSfntSection(FontBytes, "loca");
    const SfntSectionSpan GlyfSec = LocateSfntSection(FontBytes, "glyf");
    const SfntSectionSpan CmapSec = LocateSfntSection(FontBytes, "cmap");
    const SfntSectionSpan Os2Sec  = LocateSfntSection(FontBytes, "OS/2");

    if (!HeadSec.Found || !HheaSec.Found || !MaxpSec.Found || !HmtxSec.Found ||
        !LocaSec.Found || !GlyfSec.Found || !CmapSec.Found ||
        HeadSec.Length < 54u || HheaSec.Length < 36u || MaxpSec.Length < 6u)
    {
        return false;
    }

    const uint16_t UnitsPerEm   = ReadBeU16(FontBytes, HeadSec.Offset + 18u);
    const int16_t  LocFormat    = ReadBeS16(FontBytes, HeadSec.Offset + 50u);
    const uint16_t NumHMetrics  = ReadBeU16(FontBytes, HheaSec.Offset + 34u);
    const uint16_t TotalOutlines= ReadBeU16(FontBytes, MaxpSec.Offset + 4u);
    if (UnitsPerEm < 16u || NumHMetrics == 0u || TotalOutlines == 0u)
    {
        return false;
    }

    float CapHeightUnits = 0.0f;
    if (Os2Sec.Found && Os2Sec.Length >= 90u && ReadBeU16(FontBytes, Os2Sec.Offset) >= 2u)
    {
        const int16_t RawCap = ReadBeS16(FontBytes, Os2Sec.Offset + 88u);
        if (RawCap > 0)
        {
            CapHeightUnits = static_cast<float>(RawCap);
        }
    }
    if (CapHeightUnits <= 1.0f)
    {
        const uint32_t HIdx = LookupCmapOutlineIndex(FontBytes, CmapSec, 'H');
        std::vector<StrokeSegment> HEdges {};
        ExtractTrueTypeOutlineEdges(
            FontBytes, LocaSec, GlyfSec, LocFormat, TotalOutlines, HIdx,
            1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0, HEdges);
        for (const StrokeSegment& Seg : HEdges)
        {
            CapHeightUnits = std::max(CapHeightUnits, std::max(Seg.Ay, Seg.By));
        }
    }
    if (CapHeightUnits <= 1.0f)
    {
        CapHeightUnits = static_cast<float>(UnitsPerEm) * 0.72f;
    }

    auto QueryAdvanceUnits = [&](uint32_t OutlineIdx) noexcept -> float
    {
        const uint32_t ClampedMetricIdx = std::min<uint32_t>(OutlineIdx, NumHMetrics - 1u);
        const std::size_t Off = HmtxSec.Offset + static_cast<std::size_t>(ClampedMetricIdx) * 4u;
        if (Off + 2u > HmtxSec.Offset + HmtxSec.Length)
        {
            return CapHeightUnits * 0.60f;
        }
        return static_cast<float>(ReadBeU16(FontBytes, Off));
    };

    constexpr uint32_t OutDim   = CustomSheetDimensionPx; // 1024 x 1024
    constexpr uint32_t GridCols = 12u;
    constexpr uint32_t CellPx   = 84u; // 12 * 84 = 1008 <= 1024
    constexpr float    PadPx    = 6.0f;
    constexpr float    InnerPx  = static_cast<float>(CellPx) - 2.0f * PadPx; // 72 px
    constexpr float    SpanYEm  = 1.44f;

    ActiveSheetWidthPx_   = OutDim;
    ActiveSheetHeightPx_  = OutDim;
    ActiveTypefaceLabel_  = std::string(TypefaceLabel);
    CustomTypefaceActive_ = true;
    Metrics_              = {};
    Rgba8Texels_.assign(static_cast<std::size_t>(OutDim) * OutDim * 4u, 0u);

    std::vector<StrokeSegment> FontEdges {};
    std::vector<StrokeSegment> CellTexelEdges {};
    std::vector<StrokeSegment> ProceduralFallback {};

    auto RasterizeTrueTypeSlot = [&](uint32_t SlotCode, uint32_t UnicodeTarget, uint32_t Ordinal, bool UseOctagonalStroke)
    {
        const uint32_t Col   = Ordinal % GridCols;
        const uint32_t Row   = Ordinal / GridCols;
        const uint32_t BaseX = 8u + Col * CellPx;
        const uint32_t BaseY = 8u + Row * CellPx;

        CharacterCellMetric& Metric = Metrics_[SlotCode];
        Metric.UvMinX = (static_cast<float>(BaseX) + PadPx) / static_cast<float>(OutDim);
        Metric.UvMinY = (static_cast<float>(BaseY) + PadPx) / static_cast<float>(OutDim);
        Metric.UvMaxX = (static_cast<float>(BaseX + CellPx) - PadPx) / static_cast<float>(OutDim);
        Metric.UvMaxY = (static_cast<float>(BaseY + CellPx) - PadPx) / static_cast<float>(OutDim);

        if (UseOctagonalStroke)
        {
            float Adv = 0.34f;
            ConstructVectorCharacterStrokes(static_cast<char>(SlotCode), ProceduralFallback, Adv);
            Metric.AdvanceRatio    = Adv * 1.08f;
            Metric.QuadWidthRatio  = 1.18f;
            Metric.QuadHeightRatio = 1.18f;
            Metric.Populated       = !ProceduralFallback.empty();
            if (!Metric.Populated) return;

            for (uint32_t Py = 0u; Py < CellPx; ++Py)
            {
                const float NormY = (static_cast<float>(Py) + 0.5f - PadPx) / InnerPx;
                for (uint32_t Px = 0u; Px < CellPx; ++Px)
                {
                    const float NormX = (static_cast<float>(Px) + 0.5f - PadPx) / InnerPx;
                    float MinD = 10.0f;
                    for (const StrokeSegment& Seg : ProceduralFallback)
                    {
                        MinD = std::min(MinD, PointToSegmentDistance(NormX, NormY, Seg));
                    }
                    const float SignedPx = (0.058f - MinD) * InnerPx;
                    const float Enc      = std::clamp(0.5f + SignedPx / DistanceRangePx, 0.0f, 1.0f);
                    const uint8_t Quant  = static_cast<uint8_t>(std::lround(Enc * 255.0f));
                    const std::size_t Ti = (static_cast<std::size_t>(BaseY + Py) * OutDim + static_cast<std::size_t>(BaseX + Px)) * 4u;
                    Rgba8Texels_[Ti + 0u] = Quant;
                    Rgba8Texels_[Ti + 1u] = Quant;
                    Rgba8Texels_[Ti + 2u] = Quant;
                    Rgba8Texels_[Ti + 3u] = 255u;
                }
            }
            return;
        }

        uint32_t OutlineIdx = LookupCmapOutlineIndex(FontBytes, CmapSec, UnicodeTarget);
        if (OutlineIdx == 0u && UnicodeTarget == 0x00B0u)
        {
            OutlineIdx = LookupCmapOutlineIndex(FontBytes, CmapSec, '^');
        }

        const float AdvanceUnits = (OutlineIdx != 0u || UnicodeTarget == 32u)
            ? QueryAdvanceUnits(OutlineIdx)
            : (CapHeightUnits * 0.42f);
        Metric.AdvanceRatio = std::clamp(AdvanceUnits / CapHeightUnits, 0.18f, 2.20f);

        FontEdges.clear();
        if (OutlineIdx != 0u && UnicodeTarget != 32u)
        {
            ExtractTrueTypeOutlineEdges(
                FontBytes, LocaSec, GlyfSec, LocFormat, TotalOutlines, OutlineIdx,
                1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0, FontEdges);
        }

        if (FontEdges.empty())
        {
            Metric.QuadWidthRatio  = SpanYEm;
            Metric.QuadHeightRatio = SpanYEm;
            Metric.Populated       = false;
            return;
        }

        const float CenterFontX = 0.5f * AdvanceUnits;
        const float CenterFontY = 0.50f * CapHeightUnits;
        float MaxHalfExcursionUnits  = 0.45f * CapHeightUnits;
        float MaxHalfExcursionYUnits = 0.50f * CapHeightUnits;
        for (const StrokeSegment& Seg : FontEdges)
        {
            MaxHalfExcursionUnits  = std::max(MaxHalfExcursionUnits,  std::fabs(Seg.Ax - CenterFontX));
            MaxHalfExcursionUnits  = std::max(MaxHalfExcursionUnits,  std::fabs(Seg.Bx - CenterFontX));
            MaxHalfExcursionYUnits = std::max(MaxHalfExcursionYUnits, std::fabs(Seg.Ay - CenterFontY));
            MaxHalfExcursionYUnits = std::max(MaxHalfExcursionYUnits, std::fabs(Seg.By - CenterFontY));
        }

        const float RequiredSpanEm  = (2.0f * MaxHalfExcursionUnits) / CapHeightUnits + 0.18f;
        const float RequiredSpanYEm = (2.0f * MaxHalfExcursionYUnits) / CapHeightUnits + 0.24f;
        const float AspectX         = std::max(1.0f, RequiredSpanEm / SpanYEm);
        const float AspectY         = std::max(1.0f, RequiredSpanYEm / SpanYEm);
        const float SpanXEm         = SpanYEm * AspectX;
        const float EffectiveSpanYEm= SpanYEm * AspectY;

        Metric.QuadWidthRatio  = SpanXEm;
        Metric.QuadHeightRatio = EffectiveSpanYEm;
        Metric.Populated       = true;

        // Convert font-unit edges directly into cell texel coordinates [0..CellPx]
        const float ScaleX      = InnerPx / (SpanXEm * CapHeightUnits);
        const float ScaleY      = InnerPx / (EffectiveSpanYEm * CapHeightUnits);

        CellTexelEdges.clear();
        CellTexelEdges.reserve(FontEdges.size());
        for (const StrokeSegment& Seg : FontEdges)
        {
            CellTexelEdges.push_back({
                PadPx + 0.5f * InnerPx + (Seg.Ax - CenterFontX) * ScaleX,
                PadPx + 0.5f * InnerPx - (Seg.Ay - CenterFontY) * ScaleY,
                PadPx + 0.5f * InnerPx + (Seg.Bx - CenterFontX) * ScaleX,
                PadPx + 0.5f * InnerPx - (Seg.By - CenterFontY) * ScaleY,
            });
        }

        for (uint32_t Py = 0u; Py < CellPx; ++Py)
        {
            const float Qy = static_cast<float>(Py) + 0.5f;
            for (uint32_t Px = 0u; Px < CellPx; ++Px)
            {
                const float Qx = static_cast<float>(Px) + 0.5f;
                float MinDistTexels = 64.0f;
                for (const StrokeSegment& Seg : CellTexelEdges)
                {
                    MinDistTexels = std::min(MinDistTexels, PointToSegmentDistance(Qx, Qy, Seg));
                }
                const bool  Inside       = VerifyPointInsideContours(Qx, Qy, CellTexelEdges);
                const float SignedTexels = Inside ? MinDistTexels : -MinDistTexels;
                const float Encoded      = std::clamp(0.5f + SignedTexels / DistanceRangePx, 0.0f, 1.0f);
                const uint8_t Quantized  = static_cast<uint8_t>(std::lround(Encoded * 255.0f));

                const std::size_t Ti = (static_cast<std::size_t>(BaseY + Py) * OutDim + static_cast<std::size_t>(BaseX + Px)) * 4u;
                Rgba8Texels_[Ti + 0u] = Quantized;
                Rgba8Texels_[Ti + 1u] = Quantized;
                Rgba8Texels_[Ti + 2u] = Quantized;
                Rgba8Texels_[Ti + 3u] = 255u;
            }
        }
    };

    for (uint32_t Code = 32u; Code < 127u; ++Code)
    {
        const uint32_t TargetUnicode = (Code == 94u) ? 0x00B0u : Code; // Map '^' degree token to U+00B0 (°)
        RasterizeTrueTypeSlot(Code, TargetUnicode, Code - 32u, false);
    }

    for (uint32_t Code = 16u; Code <= 27u; ++Code)
    {
        uint32_t MappedAscii = '0';
        if (Code <= 25u)      MappedAscii = '0' + (Code - 16u);
        else if (Code == 26u) MappedAscii = 'R';
        else                  MappedAscii = 'N';
        RasterizeTrueTypeSlot(Code, MappedAscii, 96u + (Code - 16u), RetainOctagonalNumerics);
    }

    Initialized_ = true;
    return true;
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

uint32_t ProceduralTypefaceSheet::QueryActiveSheetWidthPx() const noexcept
{
    return ActiveSheetWidthPx_;
}

uint32_t ProceduralTypefaceSheet::QueryActiveSheetHeightPx() const noexcept
{
    return ActiveSheetHeightPx_;
}

bool ProceduralTypefaceSheet::QueryCustomTypefaceActive() const noexcept
{
    return CustomTypefaceActive_;
}

std::string_view ProceduralTypefaceSheet::InspectActiveTypefaceLabel() const noexcept
{
    return ActiveTypefaceLabel_;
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
