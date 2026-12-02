/*============================================================================================================================================
                                                         ATMOSPHEREINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity Atmosphere Inspector (6 sliding carousel tabs: Overview, Scattering, Density, Sky colour, View, Baking)

#include "Engine/Editor/Inspectors/AtmosphereInspector.h"

#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/GeometricRaster/Atmosphere/CelestialEphemerisSolver.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace Frontier
{

namespace
{

using namespace InspectorPrimitives;
using GeometricRaster::AtmosphericMediumConfiguration;
using GeometricRaster::CelestialEphemerisSolver;
using GeometricRaster::SolarCelestialConfiguration;

constexpr float PiFloat   = 3.14159265358979323846f;
constexpr float DegToRadF = PiFloat / 180.0f;
constexpr float RadToDegF = 180.0f / PiFloat;

[[nodiscard]] uint8_t ClampByteAt(float V) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(V), 0l, 255l));
}

[[nodiscard]] uint8_t EncodeLinearSrgb8(float LinearC) noexcept
{
    const float C = std::clamp(LinearC, 0.0f, 1.0f);
    const float S = (C <= 0.0031308f) ? (C * 12.92f) : (1.055f * std::pow(C, 1.0f / 2.4f) - 0.055f);
    return ClampByteAt(S * 255.0f);
}

// Exact ReferenceInspector visibility model: qf = 0.02*turbidity + 1.2*mie, Vf = 3.912 / max(0.002, qf)
[[nodiscard]] float ComputeVisibilityKm(float Turbidity, float MieStrength) noexcept
{
    const float Ext = 0.02f * Turbidity + 1.2f * MieStrength;
    return 3.912f / std::max(0.002f, Ext);
}

[[nodiscard]] const char* ResolveAirClarityLabel(float Turbidity) noexcept
{
    if (Turbidity < 2.0f)  return "Arctic air";
    if (Turbidity < 3.0f)  return "Clear air";
    if (Turbidity < 5.0f)  return "Clean air";
    if (Turbidity < 8.0f)  return "Hazy air";
    if (Turbidity < 13.0f) return "Murky air";
    return "Smog";
}

// Crisp vector specification-note glyph (replaces 📝 emoji so headless & native fonts never render tofu/question-marks)
void DrawSpecNoteGlyph(PixelSpace& Surface, Point2D TopLeft, ColorRgba Ink) noexcept
{
    const Rectangle2D Page { TopLeft.X, TopLeft.Y, 7.5f, 9.5f };
    Surface.StrokeRectangle(Page, Ink, 1.5f, 1.0f);
    Surface.StrokeLine({ Page.X + 1.8f, Page.Y + 3.0f }, { Page.Right() - 1.8f, Page.Y + 3.0f }, Ink, 0.9f);
    Surface.StrokeLine({ Page.X + 1.8f, Page.Y + 5.2f }, { Page.Right() - 1.8f, Page.Y + 5.2f }, Ink, 0.9f);
    Surface.StrokeLine({ Page.X + 1.8f, Page.Y + 7.4f }, { Page.Right() - 3.0f, Page.Y + 7.4f }, Ink, 0.9f);
}

// Split integer / muted-fraction 30px Light metric readout matching HTML .metric (e.g. "1" bright + ".0" muted + "×")
[[nodiscard]] float ConstructSplitFractionMetric(
    PixelSpace& Surface,
    float       LeftX,
    float       TopY,
    float       Value,
    int         Decimals,
    const char* UnitText,
    const char* CaptionText) noexcept
{
    char FullBuf[32]{};
    std::snprintf(FullBuf, sizeof(FullBuf), "%.*f", Decimals, Value);
    const char* Dot = std::strchr(FullBuf, '.');

    std::string IntPart  = (Dot != nullptr) ? std::string(FullBuf, static_cast<std::size_t>(Dot - FullBuf)) : std::string(FullBuf);
    std::string FracPart = (Dot != nullptr) ? std::string(Dot) : std::string{};

    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Light, { LeftX, TopY }, 30.0f,
        ColorRgba{ 233u, 233u, 233u, 255u }, IntPart);
    float AdvX = LeftX + WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 30.0f, IntPart);

    if (!FracPart.empty())
    {
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Light, { AdvX, TopY }, 30.0f,
            ColorRgba{ 105u, 107u, 105u, 255u }, FracPart);
        AdvX += WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 30.0f, FracPart);
    }

    if (UnitText != nullptr && UnitText[0] != '\0')
    {
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { AdvX + 6.0f, TopY + 13.0f }, 15.0f,
            ColorRgba{ 146u, 147u, 143u, 255u }, UnitText);
    }

    float NextY = TopY + 46.0f;
    if (CaptionText != nullptr && CaptionText[0] != '\0')
    {
        NextY = ConstructWrappedParagraph(
            Surface, LeftX, NextY, 232.0f, 11.0f, 16.0f,
            ColorRgba{ 145u, 145u, 145u, 255u }, CaptionText);
        NextY += 12.0f;
    }
    return NextY;
}

// Dark-bezel rectangular colour swatch + uppercase #RRGGBB matching Project Zero .colour-field (Sky Tint / Ground Albedo)
[[nodiscard]] float ConstructProjectZeroColourRow(
    PixelSpace&                          Surface,
    float                                LeftX,
    float                                TopY,
    float                                InnerWidth,
    const char*                          Label,
    Mathematics::LinearRGB&              InOutTint,
    std::span<const Mathematics::LinearRGB> CyclePalette,
    const PaneInputReading&              Input,
    bool&                                OutMutated) noexcept
{
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX, TopY + 6.0f }, 11.0f,
        ColorRgba{ 153u, 153u, 153u, 255u }, Label);

    const ColorRgba SwatchCol = EncodeLinearRgbToSrgb8(InOutTint);
    char HexBuf[16]{};
    std::snprintf(HexBuf, sizeof(HexBuf), "#%02X%02X%02X", SwatchCol.Red, SwatchCol.Green, SwatchCol.Blue);

    const float       HexW      = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.0f, HexBuf);
    const float       BezelW    = 50.0f;
    const float       BezelH    = 26.0f;
    const float       BezelX    = LeftX + InnerWidth - HexW - 12.0f - BezelW;
    const Rectangle2D BezelRect { BezelX, TopY, BezelW, BezelH };
    const Rectangle2D InnerSw   { BezelX + 4.0f, TopY + 4.0f, BezelW - 8.0f, BezelH - 8.0f };
    const Rectangle2D HitRect   { BezelX, TopY, InnerWidth - (BezelX - LeftX), BezelH };
    RegisterInteractiveRect(HitRect);

    const Point2D Cur     { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    const bool    Hovered = Input.PrimaryPointer.Enabled && HitRect.Contains(Cur);

    Surface.FillRectangle(BezelRect, ColorRgba{ 6u, 6u, 7u, 255u }, 8.0f);
    Surface.StrokeRectangle(BezelRect, ColorRgba{ 255u, 255u, 255u, static_cast<uint8_t>(Hovered ? 44u : 20u) }, 8.0f, 1.0f);
    Surface.FillRectangle(InnerSw, SwatchCol, 4.0f);

    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX + InnerWidth - HexW, TopY + 6.5f }, 10.0f,
        ColorRgba{ 119u, 119u, 119u, 255u }, HexBuf);

    if (Hovered && Input.PrimaryPointer.Pressed && !CyclePalette.empty())
    {
        std::size_t Best = 0u;
        float BestDist = 1.0e9f;
        for (std::size_t I = 0u; I < CyclePalette.size(); ++I)
        {
            const float D = std::fabs(InOutTint.R - CyclePalette[I].R) +
                            std::fabs(InOutTint.G - CyclePalette[I].G) +
                            std::fabs(InOutTint.B - CyclePalette[I].B);
            if (D < BestDist) { BestDist = D; Best = I; }
        }
        InOutTint  = CyclePalette[(Best + 1u) % CyclePalette.size()];
        OutMutated = true;
    }

    return TopY + 42.0f;
}

// Compact pill slider row used in PlanetCard (Tab 1) & Space controls (Tab 5)
[[nodiscard]] float ConstructLabelledPillRangeSlider(
    PixelSpace&             Surface,
    float                   LeftX,
    float                   TopY,
    float                   InnerWidth,
    uint32_t                ControlId,
    const char*             Label,
    const char*             ValueFormat,
    float                   MinVal,
    float                   MaxVal,
    float                   StepSnap,
    float&                  InOutVal,
    uint32_t&               InOutActiveDragId,
    const PaneInputReading& Input,
    bool&                   OutMutated) noexcept
{
    char ValBuf[32]{};
    std::snprintf(ValBuf, sizeof(ValBuf), ValueFormat, InOutVal);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX, TopY }, 10.0f,
        ColorRgba{ 157u, 157u, 157u, 255u }, Label);
    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.0f, ValBuf);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX + InnerWidth - VW, TopY }, 10.0f,
        ColorRgba{ 221u, 221u, 221u, 255u }, ValBuf);

    const Rectangle2D Track  { LeftX, TopY + 17.0f, InnerWidth, 20.0f };
    const Rectangle2D HitBox { LeftX - 3.0f, Track.Y - 3.0f, InnerWidth + 6.0f, 26.0f };
    RegisterInteractiveRect(HitBox);

    const Point2D Cur { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    if (Input.PrimaryPointer.Enabled && Input.PrimaryPointer.Pressed && HitBox.Contains(Cur) && InOutActiveDragId == 0u)
    {
        InOutActiveDragId = ControlId;
    }
    if (InOutActiveDragId == ControlId)
    {
        if (Input.PrimaryPointer.Down)
        {
            NoteInteractiveDragActive(true);
            const float T   = std::clamp((Cur.X - Track.X) / std::max(1.0f, Track.Width), 0.0f, 1.0f);
            float       Raw = MinVal + T * (MaxVal - MinVal);
            if (StepSnap > 0.0f) Raw = std::round(Raw / StepSnap) * StepSnap;
            InOutVal   = std::clamp(Raw, MinVal, MaxVal);
            OutMutated = true;
        }
        else
        {
            InOutActiveDragId = 0u;
        }
    }

    const float T      = std::clamp((InOutVal - MinVal) / std::max(1.0e-4f, MaxVal - MinVal), 0.0f, 1.0f);
    const float ThumbR = 9.5f;
    const float ThumbX = Track.X + ThumbR + T * std::max(0.0f, Track.Width - ThumbR * 2.0f);
    Surface.FillRectangle(Track, ColorRgba{ 36u, 37u, 39u, 255u }, 10.0f);
    Surface.FillRectangle({ Track.X, Track.Y, std::max(18.0f, ThumbX - Track.X), Track.Height }, ColorRgba{ 62u, 64u, 67u, 255u }, 10.0f);
    Surface.StrokeRectangle(Track, ColorRgba{ 255u, 255u, 255u, 14u }, 10.0f, 1.0f);
    Surface.FillCircle({ ThumbX, Track.Center().Y }, ThumbR, ColorRgba{ 230u, 232u, 235u, 255u });

    return TopY + 48.0f;
}

// Read-only row with optional specification-note page icon (Air Mass, Dome Path, Sheet, Tier Samples)
[[nodiscard]] float ConstructSpecReadoutRow(
    PixelSpace& Surface,
    float       LeftX,
    float       TopY,
    float       InnerWidth,
    const char* Label,
    const char* ValueText,
    bool        ShowSpecNote = true) noexcept
{
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX, TopY + 4.0f }, 11.0f,
        ColorRgba{ 148u, 150u, 152u, 255u }, Label);
    if (ShowSpecNote)
    {
        const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.0f, Label);
        DrawSpecNoteGlyph(Surface, { LeftX + LW + 5.0f, TopY + 5.5f }, ColorRgba{ 138u, 140u, 144u, 210u });
    }
    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.5f, ValueText);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX + InnerWidth - VW, TopY + 4.0f }, 11.5f,
        ColorRgba{ 158u, 160u, 164u, 255u }, ValueText);
    return TopY + 28.0f;
}

// Vector icons for Baking slots (zero font-glyph fallback)
void DrawTrayDownloadIconAt(PixelSpace& Surface, Point2D Center, float Radius, ColorRgba Ink) noexcept
{
    Surface.StrokeLine({ Center.X, Center.Y - Radius * 0.68f }, { Center.X, Center.Y + Radius * 0.22f }, Ink, 1.6f);
    const std::array<Point2D, 3u> Head = {{
        { Center.X - Radius * 0.40f, Center.Y - Radius * 0.14f },
        { Center.X,                  Center.Y + Radius * 0.26f },
        { Center.X + Radius * 0.40f, Center.Y - Radius * 0.14f },
    }};
    Surface.StrokePolyline(Head, Ink, 1.6f, false);
    const std::array<Point2D, 4u> Tray = {{
        { Center.X - Radius * 0.68f, Center.Y + Radius * 0.18f },
        { Center.X - Radius * 0.68f, Center.Y + Radius * 0.62f },
        { Center.X + Radius * 0.68f, Center.Y + Radius * 0.62f },
        { Center.X + Radius * 0.68f, Center.Y + Radius * 0.18f },
    }};
    Surface.StrokePolyline(Tray, Ink, 1.6f, false);
}

void DrawUploadArrowIconAt(PixelSpace& Surface, Point2D Center, float Radius, ColorRgba Ink) noexcept
{
    Surface.StrokeLine({ Center.X - Radius * 0.46f, Center.Y - Radius * 0.68f }, { Center.X + Radius * 0.46f, Center.Y - Radius * 0.68f }, Ink, 1.25f);
    Surface.StrokeLine({ Center.X, Center.Y + Radius * 0.68f }, { Center.X, Center.Y - Radius * 0.36f }, Ink, 1.25f);
    const std::array<Point2D, 3u> Head = {{
        { Center.X - Radius * 0.36f, Center.Y - Radius * 0.04f },
        { Center.X,                  Center.Y - Radius * 0.42f },
        { Center.X + Radius * 0.36f, Center.Y - Radius * 0.04f },
    }};
    Surface.StrokePolyline(Head, Ink, 1.25f, false);
}

void DrawRefreshCycleIconAt(PixelSpace& Surface, Point2D Center, float Radius, ColorRgba Ink) noexcept
{
    std::array<Point2D, 19u> Arc {};
    for (std::size_t I = 0u; I < Arc.size(); ++I)
    {
        const float A = (-0.35f + 1.65f * static_cast<float>(I) / 18.0f) * PiFloat;
        Arc[I]        = { Center.X + std::cos(A) * Radius * 0.66f, Center.Y + std::sin(A) * Radius * 0.66f };
    }
    Surface.StrokePolyline(Arc, Ink, 1.35f, false);
    const Point2D Tip = Arc.front();
    Surface.StrokeLine({ Tip.X - 3.0f, Tip.Y - 1.2f }, Tip, Ink, 1.35f);
    Surface.StrokeLine(Tip, { Tip.X + 0.8f, Tip.Y + 3.0f }, Ink, 1.35f);
}

struct AtmoBakePresetOption
{
    const char* Label;
    const char* SubLabel;
    uint32_t    WidthPx;
    uint32_t    HeightPx;
};

[[nodiscard]] float MeasureAtmosphereBakeSlotHeight(const SunBakeSlotState& State, bool IsEquirectSkyView) noexcept
{
    if (State.SettingsOpen) return 366.0f;
    if (State.Baked)        return IsEquirectSkyView ? 172.0f : 128.0f;
    return 112.0f;
}

// 1:1 BakedMapCards.jsx embedded figure inside "Atmosphere bake" card (Transmittance LUT & Sky-view map)
[[nodiscard]] float ConstructAtmosphereBakeSlot(
    PixelSpace&                           Surface,
    float                                 BodyX,
    float                                 TopY,
    float                                 BodyW,
    const char*                           LutTagName,
    std::span<const AtmoBakePresetOption> Presets,
    const char*                           FormatDesc,
    bool                                  IsEquirectSkyView,
    float                                 AtmosphereTopKm,
    SunBakeSlotState&                     InOutState,
    InspectorPreviewSurface&              PreviewSurface,
    const PaneInputReading&               Input,
    bool&                                 OutMutated,
    bool&                                 OutNeedsBakeRefresh) noexcept
{
    OutNeedsBakeRefresh = false;
    const Point2D     Cur       { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    const std::size_t SelIdx    = std::min<std::size_t>(InOutState.ResolutionIndex, Presets.size() - 1u);
    const auto&       ActiveOpt = Presets[SelIdx];
    const float       SlotH     = MeasureAtmosphereBakeSlotHeight(InOutState, IsEquirectSkyView);

    RegisterInteractiveRect({ BodyX, TopY, BodyW, SlotH });

    if (InOutState.SettingsOpen)
    {
        float Y = TopY;
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Medium, { BodyX, Y }, 11.5f,
            ColorRgba{ 236u, 236u, 236u, 255u }, "Bake settings");
        const float HW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 11.5f, "Bake settings");
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { BodyX + HW + 8.0f, Y + 1.0f }, 10.5f,
            ColorRgba{ 138u, 140u, 144u, 255u }, LutTagName);
        Y += 24.0f;

        const float GapX  = 8.0f;
        const float GapY  = 8.0f;
        const float CellW = (BodyW - GapX) * 0.5f;
        const float CellH = 44.0f;
        for (std::size_t I = 0u; I < Presets.size() && I < 4u; ++I)
        {
            const float CX = BodyX + static_cast<float>(I % 2u) * (CellW + GapX);
            const float CY = Y     + static_cast<float>(I / 2u) * (CellH + GapY);
            const Rectangle2D Cell { CX, CY, CellW, CellH };
            const bool Selected = (I == SelIdx);
            const bool Hov      = Input.PrimaryPointer.Enabled && Cell.Contains(Cur);

            if (Selected)
            {
                Surface.FillRectangle(Cell, ColorRgba{ 54u, 45u, 30u, 255u }, 10.0f);
                Surface.StrokeRectangle(Cell, ColorRgba{ 204u, 156u, 74u, 230u }, 10.0f, 1.15f);
            }
            else
            {
                Surface.FillRectangle(Cell, Hov ? ColorRgba{ 36u, 37u, 40u, 255u } : ColorRgba{ 28u, 29u, 31u, 255u }, 10.0f);
                Surface.StrokeRectangle(Cell, ColorRgba{ 255u, 255u, 255u, 20u }, 10.0f, 1.0f);
            }

            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::SemiBold, { Cell.X + 11.0f, Cell.Y + 8.0f }, 11.0f,
                Selected ? ColorRgba{ 244u, 208u, 136u, 255u } : ColorRgba{ 234u, 236u, 238u, 255u },
                Presets[I].Label);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { Cell.X + 11.0f, Cell.Y + 24.0f }, 9.5f,
                Selected ? ColorRgba{ 184u, 166u, 132u, 255u } : ColorRgba{ 132u, 134u, 138u, 255u },
                Presets[I].SubLabel);

            if (Hov && Input.PrimaryPointer.Pressed)
            {
                InOutState.ResolutionIndex = static_cast<uint32_t>(I);
                OutMutated                 = true;
            }
        }
        Y += CellH * 2.0f + GapY + 12.0f;

        const uint32_t TexelCount = ActiveOpt.WidthPx * ActiveOpt.HeightPx;
        const uint32_t SizeKb     = std::max(1u, (TexelCount * 4u) / 1024u);
        char TexelsStr[32]{}, SizeStr[48]{}, XLeft[40]{}, XRight[48]{}, YLeft[40]{}, YRight[48]{};
        if (TexelCount >= 1000000u)
        {
            std::snprintf(TexelsStr, sizeof(TexelsStr), "%u,%03u,%03u",
                TexelCount / 1000000u, (TexelCount / 1000u) % 1000u, TexelCount % 1000u);
        }
        else if (TexelCount >= 1000u)
        {
            std::snprintf(TexelsStr, sizeof(TexelsStr), "%u,%03u", TexelCount / 1000u, TexelCount % 1000u);
        }
        else
        {
            std::snprintf(TexelsStr, sizeof(TexelsStr), "%u", TexelCount);
        }
        std::snprintf(SizeStr, sizeof(SizeStr), "%u KB \xC2\xB7 4 bytes a texel", SizeKb);
        if (!IsEquirectSkyView)
        {
            std::snprintf(XLeft,  sizeof(XLeft),  "View elevation \xE2\x88\x92" "12\xC2\xB0");
            std::snprintf(XRight, sizeof(XRight), "90\xC2\xB0 \xC2\xB7 %u columns", ActiveOpt.WidthPx);
            std::snprintf(YLeft,  sizeof(YLeft),  "Altitude %.0f km", AtmosphereTopKm);
            std::snprintf(YRight, sizeof(YRight), "0 km \xC2\xB7 %u rows", ActiveOpt.HeightPx);
        }
        else
        {
            std::snprintf(XLeft,  sizeof(XLeft),  "Azimuth 0\xC2\xB0");
            std::snprintf(XRight, sizeof(XRight), "360\xC2\xB0 \xC2\xB7 %u columns", ActiveOpt.WidthPx);
            std::snprintf(YLeft,  sizeof(YLeft),  "Elevation 90\xC2\xB0");
            std::snprintf(YRight, sizeof(YRight), "\xE2\x88\x92" "90\xC2\xB0 \xC2\xB7 %u rows", ActiveOpt.HeightPx);
        }

        const Rectangle2D MetaBox { BodyX, Y, BodyW, 178.0f };
        Surface.FillRectangle(MetaBox, ColorRgba{ 26u, 27u, 29u, 255u }, 12.0f);
        Surface.StrokeRectangle(MetaBox, ColorRgba{ 255u, 255u, 255u, 16u }, 12.0f, 1.0f);

        const ColorRgba KeyInk { 122u, 124u, 128u, 255u };
        const ColorRgba ValInk { 222u, 224u, 228u, 255u };
        const float     ValX   = MetaBox.X + 74.0f;
        const float     ValMax = MetaBox.Width - 84.0f;

        struct MetaRow { const char* Key; const char* Val; };
        const std::array<MetaRow, 4u> Rows = {{
            { "RESOLUTION", ActiveOpt.Label },
            { "FORMAT",     FormatDesc      },
            { "TEXELS",     TexelsStr       },
            { "SIZE",       SizeStr         },
        }};
        float RY = MetaBox.Y + 11.0f;
        for (const auto& R : Rows)
        {
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { MetaBox.X + 10.0f, RY + 1.0f }, 8.5f, KeyInk, R.Key);
            RY = ConstructWrappedParagraph(Surface, ValX, RY, ValMax, 10.2f, 14.0f, ValInk, R.Val) + 5.5f;
        }

        auto DrawArrowAxisRow = [&](const char* AxisKey, const char* LeftPart, const char* RightPart)
        {
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { MetaBox.X + 10.0f, RY + 1.0f }, 8.5f, KeyInk, AxisKey);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { ValX, RY }, 10.2f, ValInk, LeftPart);
            const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.2f, LeftPart);
            // Vector right-arrow glyph '->'
            const float Ax = ValX + LW + 4.5f;
            const float Ay = RY + 6.0f;
            Surface.StrokeLine({ Ax, Ay }, { Ax + 7.5f, Ay }, ValInk, 1.15f);
            Surface.StrokeLine({ Ax + 4.8f, Ay - 2.4f }, { Ax + 7.5f, Ay }, ValInk, 1.15f);
            Surface.StrokeLine({ Ax + 4.8f, Ay + 2.4f }, { Ax + 7.5f, Ay }, ValInk, 1.15f);

            const float AfterArrowX = Ax + 12.0f;
            const float RemW        = (MetaBox.Right() - 10.0f) - AfterArrowX;
            const float RW          = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.2f, RightPart);
            if (RW <= RemW)
            {
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { AfterArrowX, RY }, 10.2f, ValInk, RightPart);
                RY += 19.5f;
            }
            else
            {
                // Split at ' · ' so columns/rows wraps cleanly onto line 2 just like HTML
                const char* MidDot = std::strstr(RightPart, " \xC2\xB7 ");
                if (MidDot != nullptr)
                {
                    const std::string Head(RightPart, static_cast<std::size_t>((MidDot - RightPart) + 3));
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { AfterArrowX, RY }, 10.2f, ValInk, Head.c_str());
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { ValX, RY + 14.0f }, 10.2f, ValInk, MidDot + 3);
                    RY += 31.0f;
                }
                else
                {
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { ValX, RY + 14.0f }, 10.2f, ValInk, RightPart);
                    RY += 31.0f;
                }
            }
        };
        DrawArrowAxisRow("X", XLeft, XRight);
        DrawArrowAxisRow("Y", YLeft, YRight);
        Y = MetaBox.Bottom() + 12.0f;

        const float GoW     = 72.0f;
        const float CancelW = 58.0f;
        const Rectangle2D GoBtn     { BodyX + BodyW - GoW, Y, GoW, 28.0f };
        const Rectangle2D CancelBtn { GoBtn.X - 8.0f - CancelW, Y, CancelW, 28.0f };
        const bool CancelHov = Input.PrimaryPointer.Enabled && CancelBtn.Contains(Cur);
        const bool GoHov     = Input.PrimaryPointer.Enabled && GoBtn.Contains(Cur);

        Surface.FillRectangle(CancelBtn, CancelHov ? ColorRgba{ 44u, 45u, 49u, 255u } : ColorRgba{ 30u, 31u, 34u, 255u }, 8.0f);
        Surface.StrokeRectangle(CancelBtn, ColorRgba{ 255u, 255u, 255u, 20u }, 8.0f, 1.0f);
        const float CW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, "Cancel");
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { CancelBtn.Center().X - CW * 0.5f, CancelBtn.Y + 7.5f }, 10.5f,
            ColorRgba{ 188u, 190u, 194u, 255u }, "Cancel");

        Surface.FillRectangle(GoBtn, GoHov ? ColorRgba{ 88u, 70u, 40u, 255u } : ColorRgba{ 70u, 56u, 32u, 255u }, 8.0f);
        Surface.StrokeRectangle(GoBtn, ColorRgba{ 204u, 156u, 74u, 120u }, 8.0f, 1.0f);
        const float BW     = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 10.5f, "Bake");
        const float StartX = GoBtn.Center().X - (13.0f + 5.0f + BW) * 0.5f;
        ConstructCardMarkGlyph(Surface, InspectorCardMark::Bake, { StartX, GoBtn.Y + 7.5f }, 13.0f, ColorRgba{ 244u, 208u, 136u, 255u });
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Medium, { StartX + 18.0f, GoBtn.Y + 7.5f }, 10.5f,
            ColorRgba{ 244u, 208u, 136u, 255u }, "Bake");

        if (CancelHov && Input.PrimaryPointer.Pressed)
        {
            InOutState.SettingsOpen = false;
            OutMutated              = true;
        }
        else if (GoHov && Input.PrimaryPointer.Pressed)
        {
            InOutState.SettingsOpen = false;
            InOutState.Baked        = true;
            ++InOutState.BakedRevision;
            OutNeedsBakeRefresh     = true;
            OutMutated              = true;
        }
    }
    else if (!InOutState.Baked)
    {
        // State A: Unbaked (0 GPU uploads!)
        const float       ColGap  = 12.0f;
        const float       TileW   = 96.0f;
        const float       TileH   = 108.0f;
        const Rectangle2D TileBox { BodyX, TopY, TileW, TileH };
        Surface.FillRectangle(TileBox, ColorRgba{ 28u, 28u, 30u, 255u }, 16.0f);
        Surface.StrokeRectangle(TileBox, ColorRgba{ 255u, 255u, 255u, 16u }, 16.0f, 1.0f);

        const Rectangle2D IconWell { TileBox.Center().X - 18.0f, TileBox.Y + 12.0f, 36.0f, 36.0f };
        Surface.FillRectangle(IconWell, ColorRgba{ 44u, 45u, 48u, 255u }, 10.0f);
        DrawTrayDownloadIconAt(Surface, IconWell.Center(), 10.5f, ColorRgba{ 158u, 160u, 164u, 255u });

        const float U1W = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, "Use baked");
        const float U2W = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, "image");
        const float U3W = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium,  8.0f,  "UNAVAILABLE");
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { TileBox.Center().X - U1W * 0.5f, TileBox.Y + 56.0f }, 10.5f,
            ColorRgba{ 164u, 166u, 170u, 255u }, "Use baked");
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { TileBox.Center().X - U2W * 0.5f, TileBox.Y + 69.0f }, 10.5f,
            ColorRgba{ 164u, 166u, 170u, 255u }, "image");
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Medium, { TileBox.Center().X - U3W * 0.5f, TileBox.Y + 89.0f }, 8.0f,
            ColorRgba{ 112u, 114u, 118u, 255u }, "UNAVAILABLE");

        const float       ActX    = TileBox.Right() + ColGap;
        const float       ActW    = std::max(80.0f, BodyW - TileW - ColGap);
        const Rectangle2D BakeBtn { ActX, TopY + 2.0f, ActW, 33.0f };
        const Rectangle2D LoadBtn { ActX, TopY + 43.0f, ActW, 33.0f };
        const bool        BakeHov = Input.PrimaryPointer.Enabled && BakeBtn.Contains(Cur);

        Surface.FillRectangle(BakeBtn, BakeHov ? ColorRgba{ 42u, 43u, 47u, 255u } : ColorRgba{ 30u, 31u, 34u, 255u }, 10.0f);
        Surface.StrokeRectangle(BakeBtn, ColorRgba{ 255u, 255u, 255u, static_cast<uint8_t>(BakeHov ? 46u : 24u) }, 10.0f, 1.0f);
        const float BW     = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.0f, "Bake");
        const float BStart = BakeBtn.Center().X - (14.0f + 6.0f + BW) * 0.5f;
        ConstructCardMarkGlyph(Surface, InspectorCardMark::Bake, { BStart, BakeBtn.Y + 9.5f }, 14.0f, ColorRgba{ 228u, 230u, 234u, 255u });
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { BStart + 20.0f, BakeBtn.Y + 9.5f }, 11.0f,
            ColorRgba{ 234u, 236u, 238u, 255u }, "Bake");

        Surface.FillRectangle(LoadBtn, ColorRgba{ 27u, 28u, 30u, 255u }, 10.0f);
        Surface.StrokeRectangle(LoadBtn, ColorRgba{ 255u, 255u, 255u, 16u }, 10.0f, 1.0f);
        const float LW     = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, "Load image");
        const float LStart = LoadBtn.Center().X - (12.0f + 6.0f + LW) * 0.5f;
        DrawUploadArrowIconAt(Surface, { LStart + 5.0f, LoadBtn.Center().Y }, 5.5f, ColorRgba{ 126u, 128u, 132u, 255u });
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { LStart + 18.0f, LoadBtn.Y + 10.0f }, 10.5f,
            ColorRgba{ 130u, 132u, 136u, 255u }, "Load image");

        char StatusStr[64]{};
        std::snprintf(StatusStr, sizeof(StatusStr), "Not baked \xC2\xB7 %s", ActiveOpt.Label);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { ActX + 1.0f, LoadBtn.Bottom() + 10.0f }, 9.5f,
            ColorRgba{ 128u, 130u, 134u, 255u }, StatusStr);

        if (BakeHov && Input.PrimaryPointer.Pressed)
        {
            InOutState.SettingsOpen = true;
            OutMutated              = true;
        }
    }
    else
    {
        // State C: Baked (✓ Baked pill + hover tooltip + WxH + ↻ Rebake + ↓ Save + axis-labeled LUT preview)
        float Y = TopY;
        const Rectangle2D Pill { BodyX, Y, 64.0f, 24.0f };
        Surface.FillRectangle(Pill, ColorRgba{ 22u, 48u, 32u, 255u }, 12.0f);
        Surface.StrokeRectangle(Pill, ColorRgba{ 58u, 168u, 96u, 140u }, 12.0f, 1.0f);
        const std::array<Point2D, 3u> Check = {{
            { Pill.X + 10.0f, Pill.Center().Y + 0.2f },
            { Pill.X + 12.8f, Pill.Center().Y + 3.0f },
            { Pill.X + 17.6f, Pill.Center().Y - 2.6f },
        }};
        Surface.StrokePolyline(Check, ColorRgba{ 118u, 232u, 152u, 255u }, 1.5f, false);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Medium, { Pill.X + 23.0f, Pill.Y + 5.5f }, 10.0f,
            ColorRgba{ 132u, 236u, 162u, 255u }, "Baked");

        if (Input.PrimaryPointer.Enabled && Pill.Contains(Cur))
        {
            const std::array<InspectorTooltipFact, 3u> Facts = {{
                { "Map",        LutTagName      },
                { "Resolution", ActiveOpt.Label },
                { "Format",     FormatDesc      },
            }};
            QueueFactTooltip(Pill, "Baked atmosphere map", Facts);
        }

        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { Pill.Right() + 8.0f, Pill.Y + 6.0f }, 10.0f,
            ColorRgba{ 146u, 148u, 152u, 255u }, ActiveOpt.Label);

        const Rectangle2D SaveBtn   { BodyX + BodyW - 24.0f, Y, 24.0f, 24.0f };
        const Rectangle2D RebakeBtn { SaveBtn.X - 5.0f - 24.0f, Y, 24.0f, 24.0f };
        const bool RebakeHov = Input.PrimaryPointer.Enabled && RebakeBtn.Contains(Cur);
        const bool SaveHov   = Input.PrimaryPointer.Enabled && SaveBtn.Contains(Cur);

        Surface.FillRectangle(RebakeBtn, RebakeHov ? ColorRgba{ 44u, 45u, 49u, 255u } : ColorRgba{ 30u, 31u, 34u, 255u }, 7.0f);
        Surface.StrokeRectangle(RebakeBtn, ColorRgba{ 255u, 255u, 255u, 22u }, 7.0f, 1.0f);
        DrawRefreshCycleIconAt(Surface, RebakeBtn.Center(), 6.8f, ColorRgba{ 196u, 198u, 202u, 255u });

        Surface.FillRectangle(SaveBtn, SaveHov ? ColorRgba{ 44u, 45u, 49u, 255u } : ColorRgba{ 30u, 31u, 34u, 255u }, 7.0f);
        Surface.StrokeRectangle(SaveBtn, ColorRgba{ 255u, 255u, 255u, 22u }, 7.0f, 1.0f);
        DrawTrayDownloadIconAt(Surface, SaveBtn.Center(), 6.5f, ColorRgba{ 196u, 198u, 202u, 255u });

        if (RebakeHov && Input.PrimaryPointer.Pressed)
        {
            InOutState.SettingsOpen = true;
            OutMutated              = true;
        }
        else if (SaveHov && Input.PrimaryPointer.Pressed)
        {
            OutMutated = true;
        }

        Y += 34.0f;
        const float       AxisLeftW = 34.0f;
        const float       ImgW      = std::max(80.0f, BodyW - AxisLeftW);
        const float       ImgH      = IsEquirectSkyView ? 96.0f : 52.0f;
        const Rectangle2D ImgBox    { BodyX + AxisLeftW, Y, ImgW, ImgH };

        PreviewSurface.Present(
            Surface, ImgBox, 10.0f,
            ColorRgba{ 255u, 255u, 255u, 255u },
            InspectorPreviewFitMode::Stretch);
        Surface.StrokeRectangle(ImgBox, ColorRgba{ 255u, 255u, 255u, 20u }, 10.0f, 1.0f);

        const ColorRgba AxisInk { 132u, 134u, 138u, 255u };
        if (!IsEquirectSkyView)
        {
            // Transmittance LUT Y-axis (60 km, 15 km, 0 km) & X-axis (-12°, 0°, 25°, 53°, 90°) matching tab-6-baking-baked.png
            char TopKm[16]{}, MidKm[16]{};
            std::snprintf(TopKm, sizeof(TopKm), "%.0f km", AtmosphereTopKm);
            std::snprintf(MidKm, sizeof(MidKm), "%.0f km", AtmosphereTopKm * 0.25f);
            const std::array<const char*, 3u> YLbls = {{ TopKm, MidKm, "0 km" }};
            for (std::size_t I = 0u; I < 3u; ++I)
            {
                const float LY = ImgBox.Y + (ImgBox.Height - 10.0f) * (static_cast<float>(I) / 2.0f);
                const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.5f, YLbls[I]);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { ImgBox.X - 6.0f - LW, LY }, 8.5f, AxisInk, YLbls[I]);
            }
            struct XTick { float U; const char* Text; };
            static constexpr std::array<XTick, 5u> XTicks = {{
                { 0.00f, "-12\xC2\xB0" },
                { 0.35f, "0\xC2\xB0"   },
                { 0.60f, "25\xC2\xB0"  },
                { 0.80f, "53\xC2\xB0"  },
                { 1.00f, "90\xC2\xB0"  },
            }};
            for (std::size_t I = 0u; I < XTicks.size(); ++I)
            {
                const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.5f, XTicks[I].Text);
                float TX = ImgBox.X + XTicks[I].U * ImgBox.Width - TW * 0.5f;
                if (I == 0u) TX = ImgBox.X;
                if (I + 1u == XTicks.size()) TX = ImgBox.Right() - TW;
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { TX, ImgBox.Bottom() + 5.0f }, 8.5f, AxisInk, XTicks[I].Text);
            }
        }
        else
        {
            static constexpr std::array<const char*, 5u> YLbls = {{ "90\xC2\xB0", "45\xC2\xB0", "0\xC2\xB0", "-45\xC2\xB0", "-90\xC2\xB0" }};
            for (std::size_t I = 0u; I < YLbls.size(); ++I)
            {
                const float LY = ImgBox.Y + (ImgBox.Height - 10.0f) * (static_cast<float>(I) / 4.0f);
                const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.5f, YLbls[I]);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { ImgBox.X - 6.0f - LW, LY }, 8.5f, AxisInk, YLbls[I]);
            }
            static constexpr std::array<const char*, 5u> XLbls = {{ "0\xC2\xB0", "90\xC2\xB0", "180\xC2\xB0", "270\xC2\xB0", "360\xC2\xB0" }};
            for (std::size_t I = 0u; I < XLbls.size(); ++I)
            {
                const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.5f, XLbls[I]);
                float TX = ImgBox.X + (static_cast<float>(I) / 4.0f) * ImgBox.Width - TW * 0.5f;
                if (I == 0u) TX = ImgBox.X;
                if (I + 1u == XLbls.size()) TX = ImgBox.Right() - TW;
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { TX, ImgBox.Bottom() + 5.0f }, 8.5f, AxisInk, XLbls[I]);
            }
        }

        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { BodyX, ImgBox.Bottom() + 21.0f }, 9.5f,
            ColorRgba{ 138u, 140u, 144u, 255u }, "Point at the image to read it");
    }

    return TopY + SlotH;
}

// Exact SkyShader.js CPU Transmittance(Medium, ElevationDeg, AltitudeM) 24-step raymarch
[[nodiscard]] std::array<float, 3u> EvaluateSkyTransmittance(
    const AtmosphericMediumConfiguration& Medium,
    float                                 ElevationDeg,
    float                                 AltitudeM = 2.0f) noexcept
{
    const float R  = std::max(500000.0f, Medium.PlanetRadiusMeters);
    const float H  = AltitudeM;
    const float Mu = std::sin(ElevationDeg * DegToRadF);

    const auto HitHeight = [&](float TargetHeight) noexcept -> float
    {
        const float B = (R + H) * Mu;
        const float C = (H - TargetHeight) * (2.0f * R + H + TargetHeight);
        const float D = B * B - C;
        return (D < 0.0f) ? -1.0f : (-B + std::sqrt(D));
    };

    const float GroundB = (R + H) * Mu;
    const float GroundD = GroundB * GroundB - H * (2.0f * R + H);
    const bool  Blocked = (GroundD >= 0.0f) && (-GroundB - std::sqrt(GroundD) > 0.0f);

    const float Length = HitHeight(Medium.AtmosphereThicknessMeters);
    if (Length <= 0.0f) return {{ 1.0f, 1.0f, 1.0f }};

    const std::array<float, 3u> BetaR = {{
        5.802e-6f  * Medium.RayleighStrength,
        13.558e-6f * Medium.RayleighStrength,
        33.100e-6f * Medium.RayleighStrength,
    }};
    const float BetaM = 3.996e-6f * Medium.MieStrength * 1.11f;
    const std::array<float, 3u> BetaO = {{
        0.650e-6f * (Medium.OzoneStrength / 1.2f),
        1.881e-6f * (Medium.OzoneStrength / 1.2f),
        0.085e-6f * (Medium.OzoneStrength / 1.2f),
    }};
    const float HRay = std::max(200.0f, Medium.RayleighScaleHeightMeters);
    const float HMie = std::max(50.0f,  Medium.MieScaleHeightMeters);

    constexpr int Steps = 24;
    const float   Ds    = Length / static_cast<float>(Steps);
    std::array<float, 3u> Depth = {{ 0.0f, 0.0f, 0.0f }};
    const float CosEl = std::sqrt(std::max(0.0f, 1.0f - Mu * Mu));

    for (int Step = 0; Step < Steps; ++Step)
    {
        const float T      = (static_cast<float>(Step) + 0.5f) * Ds;
        const float X      = T * CosEl;
        const float Y      = R + H + T * Mu;
        const float Height = std::hypot(X, Y) - R;
        const float Ozone  = std::max(0.0f, 1.0f - std::fabs(Height - 25000.0f) / 15000.0f);
        const float Air    = std::exp(-Height / HRay);
        const float Haze   = std::exp(-Height / HMie);
        for (std::size_t Ch = 0u; Ch < 3u; ++Ch)
        {
            Depth[Ch] += (BetaR[Ch] * Air + BetaM * Haze + BetaO[Ch] * Ozone) * Ds;
        }
    }

    const float Fade = Blocked ? std::clamp(1.0f + ElevationDeg / 0.5f, 0.0f, 1.0f) : 1.0f;
    return {{
        std::exp(-Depth[0u]) * Fade,
        std::exp(-Depth[1u]) * Fade,
        std::exp(-Depth[2u]) * Fade,
    }};
}

} // namespace

// Exact 1:1 ReferenceInspector .sk-hero sky study canvas (tab-1-overview-full.png)
void AtmosphereInspector::UpdateSkyStudySurface(const AtmosphereInstanceData& Instance)
{
    const auto& Medium = Instance.Medium;
    uint64_t Key = 0xA7001101ull;
    Key = MixRevisionFloat(Key, Medium.RayleighStrength);
    Key = MixRevisionFloat(Key, Medium.MieStrength);
    Key = MixRevisionFloat(Key, Medium.MieAnisotropy);
    Key = MixRevisionFloat(Key, Medium.OzoneStrength);
    Key = MixRevisionFloat(Key, Medium.SkyBrightnessMultiplier);
    Key = MixRevisionFloat(Key, Instance.Turbidity);

    const uint32_t W = 336u, H = 224u;
    const uint32_t GroundTop = static_cast<uint32_t>(std::lround(static_cast<float>(H) * (152.0f / 168.0f)));
    SkyStudyPreview.EnsureUpdated(Key, W, H, [&](std::vector<uint8_t>& Pixels)
    {
        // Exact ReferenceInspector L(elev, azim) formula with illustrated Sun at 14 deg
        constexpr float SunElev = 14.0f;
        const float P    = std::clamp((SunElev + 6.0f) / 12.0f, 0.0f, 1.0f);
        const float InvP = 1.0f - P;
        const float RayS = Medium.RayleighStrength;
        const float MieS = Medium.MieStrength;
        const float G    = std::min(0.95f, Medium.MieAnisotropy);
        const float Turb = Instance.Turbidity;
        const float Oz   = Medium.OzoneStrength;
        const float Gain = 0.55f + Medium.SkyBrightnessMultiplier * 0.45f;

        const auto HgPhase = [](float CosTheta, float GVal) noexcept -> float
        {
            const float Den = std::pow(std::max(1.0e-4f, 1.0f + GVal * GVal - 2.0f * GVal * CosTheta), 1.5f);
            return (1.0f - GVal * GVal) / (4.0f * PiFloat * Den);
        };
        const float HgNorm = std::max(1.0e-4f, HgPhase(1.0f, G));

        const float SunY = (1.0f - SunElev / 90.0f) * static_cast<float>(GroundTop);
        const float SunX = static_cast<float>(W) * 0.5f;
        const float HaloR = static_cast<float>(H) * (34.0f / 168.0f);
        const float CoreR = static_cast<float>(H) * (5.2f / 168.0f);

        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            for (uint32_t X = 0u; X < W; ++X)
            {
                float R = 20.0f, Grn = 24.0f, B = 29.0f;
                if (Y < GroundTop)
                {
                    const float Azim = (static_cast<float>(X) / static_cast<float>(W) - 0.5f) * 180.0f;
                    const float Elev = (1.0f - static_cast<float>(Y) / static_cast<float>(GroundTop)) * 90.0f;
                    const float SinEl = std::sin(std::max(0.0f, Elev) * DegToRadF);
                    const float MixT  = std::min(1.0f, std::pow(1.0f - SinEl, 1.1f) * (0.5f + Turb * 0.06f) * (0.45f + RayS * 0.45f));

                    // Zenith #2f6dd0 (47, 109, 208) -> Horizon #9fc4e8 (159, 196, 232)
                    const float DayScale = 0.06f + 0.94f * P;
                    R   = (47.0f  + (159.0f - 47.0f)  * MixT) * DayScale;
                    Grn = (109.0f + (196.0f - 109.0f) * MixT) * DayScale;
                    B   = (208.0f + (232.0f - 208.0f) * MixT) * DayScale;

                    const float OzFade = Oz * InvP;
                    R   *= (1.0f - OzFade * 0.35f);
                    Grn *= (1.0f - OzFade * 0.18f);
                    B   *= (1.0f + OzFade * 0.06f);

                    const float CosAng =
                        std::cos(Elev * DegToRadF) * std::cos(std::fabs(Azim) * DegToRadF) * std::cos(SunElev * DegToRadF) +
                        std::sin(Elev * DegToRadF) * std::sin(SunElev * DegToRadF);
                    const float MieLobe = (HgPhase(CosAng, G) / HgNorm) * (0.25f + MieS * 1.9f) * std::max(0.04f, P);
                    R   += MieLobe * 235.0f;
                    Grn += MieLobe * 218.0f;
                    B   += MieLobe * 186.0f;

                    const float HorHaze = std::pow(1.0f - SinEl, 5.0f) * (0.08f + MieS * 0.9f) * (0.15f + P * 0.85f);
                    R   = std::clamp((R   + HorHaze * 62.0f) * Gain, 0.0f, 255.0f);
                    Grn = std::clamp((Grn + HorHaze * 66.0f) * Gain, 0.0f, 255.0f);
                    B   = std::clamp((B   + HorHaze * 74.0f) * Gain, 0.0f, 255.0f);

                    // Radial sun glow & crisp core (composited onto clamped 8-bit sky matching Canvas2D source-over)
                    const float Dist = std::hypot(static_cast<float>(X) - SunX, static_cast<float>(Y) - SunY);
                    if (Dist < HaloR)
                    {
                        const float U = Dist / HaloR;
                        const float A = (U < 0.25f)
                            ? (0.95f + (0.35f - 0.95f) * (U / 0.25f))
                            : (0.35f * (1.0f - (U - 0.25f) / 0.75f));
                        R   = R   * (1.0f - A) + 255.0f * A;
                        Grn = Grn * (1.0f - A) + 244.0f * A;
                        B   = B   * (1.0f - A) + 216.0f * A;
                    }
                    if (Dist < CoreR)
                    {
                        const float A = std::clamp((CoreR - Dist) / 1.5f, 0.0f, 0.95f);
                        R   = R   * (1.0f - A) + 255.0f * A;
                        Grn = Grn * (1.0f - A) + 252.0f * A;
                        B   = B   * (1.0f - A) + 240.0f * A;
                    }
                }

                // Per-pixel smooth .sk-hero .mp-cap gradient (linear-gradient(180deg, rgba(0,0,0,0) 0%, rgba(0,0,0,.55) 55%, rgba(0,0,0,.88) 100%))
                const float CapStart = static_cast<float>(H) * (120.0f / 168.0f);
                if (static_cast<float>(Y) > CapStart)
                {
                    const float F = std::clamp((static_cast<float>(Y) - CapStart) / std::max(1.0f, static_cast<float>(H) - CapStart), 0.0f, 1.0f);
                    const float A = (F < 0.55f) ? (0.55f * (F / 0.55f)) : (0.55f + 0.33f * ((F - 0.55f) / 0.45f));
                    R   = std::clamp(R,   0.0f, 255.0f) * (1.0f - A);
                    Grn = std::clamp(Grn, 0.0f, 255.0f) * (1.0f - A);
                    B   = std::clamp(B,   0.0f, 255.0f) * (1.0f - A);
                }

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteAt(R);
                Pixels[Off + 1u] = ClampByteAt(Grn);
                Pixels[Off + 2u] = ClampByteAt(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

// Exact 1:1 AtmosphereLab.jsx Space 20-step single-scatter globe raymarch (tab-5-view-full.png)
void AtmosphereInspector::UpdateSpaceGlobeSurface(const AtmosphereInstanceData& Instance)
{
    const auto& Medium = Instance.Medium;
    uint64_t Key = 0xA7005505ull;
    Key = MixRevisionFloat(Key, Medium.RayleighStrength);
    Key = MixRevisionFloat(Key, Medium.MieStrength);
    Key = MixRevisionFloat(Key, Medium.MieAnisotropy);
    Key = MixRevisionFloat(Key, Medium.OzoneStrength);
    Key = MixRevisionFloat(Key, Medium.RayleighScaleHeightMeters);
    Key = MixRevisionFloat(Key, Medium.MieScaleHeightMeters);
    Key = MixRevisionFloat(Key, Medium.AtmosphereThicknessMeters);
    Key = MixRevisionFloat(Key, Medium.PlanetRadiusMeters);
    Key = MixRevisionFloat(Key, Medium.SkyBrightnessMultiplier);
    Key = MixRevisionFloat(Key, Medium.LimbGlowIntensity);
    Key = MixRevisionFloat(Key, Medium.SkyTint.R);
    Key = MixRevisionFloat(Key, Medium.SkyTint.G);
    Key = MixRevisionFloat(Key, Medium.SkyTint.B);
    Key = MixRevisionFloat(Key, Medium.GroundAlbedo.R);
    Key = MixRevisionFloat(Key, Medium.GroundAlbedo.G);
    Key = MixRevisionFloat(Key, Medium.GroundAlbedo.B);
    Key = MixRevisionFloat(Key, Instance.WhiteLineIntensity);
    Key = MixRevisionFloat(Key, Instance.SpaceAltitudeKm);
    Key = MixRevisionFloat(Key, Instance.SpaceSunAngleDeg);
    Key = MixRevisionFloat(Key, Instance.SpaceLimbExaggeration);
    Key = MixRevisionFloat(Key, Instance.SpaceYawDeg);
    Key = MixRevisionFloat(Key, Instance.SpacePitchDeg);

    const uint32_t W = 360u, H = 232u;
    SpaceGlobePreview.EnsureUpdated(Key, W, H, [&](std::vector<uint8_t>& Pixels)
    {
        struct Vec3 { float X, Y, Z; };
        const auto Dot3  = [](Vec3 A, Vec3 B) noexcept { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; };
        const auto Add3  = [](Vec3 A, Vec3 B, float S = 1.0f) noexcept { return Vec3{ A.X + B.X * S, A.Y + B.Y * S, A.Z + B.Z * S }; };
        const auto Unit3 = [](Vec3 A) noexcept {
            const float L = std::sqrt(std::max(1.0e-12f, A.X * A.X + A.Y * A.Y + A.Z * A.Z));
            return Vec3{ A.X / L, A.Y / L, A.Z / L };
        };
        const auto SphereRay = [&](Vec3 O, Vec3 D, float R, float& T0, float& T1) noexcept -> bool {
            const float B = Dot3(O, D);
            const float C = Dot3(O, O) - R * R;
            const float Disc = B * B - C;
            if (Disc < 0.0f) return false;
            const float Sq = std::sqrt(Disc);
            T0 = -B - Sq;
            T1 = -B + Sq;
            return true;
        };

        const float RKm   = std::max(1000.0f, Medium.PlanetRadiusMeters * 0.001f);
        const float AltKm = std::clamp(Instance.SpaceAltitudeKm, 200.0f, 40000.0f);
        const float Thick = Medium.AtmosphereThicknessMeters * 0.001f;
        const float Ex    = std::clamp(Instance.SpaceLimbExaggeration, 1.0f, 16.0f);
        const float Outer = RKm + Thick * Ex;

        const float Yaw   = Instance.SpaceYawDeg * DegToRadF;
        const float Pitch = Instance.SpacePitchDeg * DegToRadF;
        const Vec3 EyeDir = Unit3({ std::cos(Pitch) * std::cos(Yaw), std::cos(Pitch) * std::sin(Yaw), std::sin(Pitch) });
        const Vec3 Eye    { EyeDir.X * (RKm + AltKm), EyeDir.Y * (RKm + AltKm), EyeDir.Z * (RKm + AltKm) };
        const Vec3 Fwd    { -EyeDir.X, -EyeDir.Y, -EyeDir.Z };
        const Vec3 Right  = Unit3({ -Fwd.Y, Fwd.X, 0.0f });
        const Vec3 Up     {
            Right.Y * Fwd.Z,
            -Right.X * Fwd.Z,
            Right.X * Fwd.Y - Right.Y * Fwd.X,
        };

        const float SunAng = Instance.SpaceSunAngleDeg * DegToRadF;
        const Vec3  Sun    = Unit3({ std::cos(SunAng), -0.35f, std::sin(SunAng) });

        const ColorRgba TintSrgb   = EncodeLinearRgbToSrgb8(Medium.SkyTint);
        const ColorRgba GroundSrgb = EncodeLinearRgbToSrgb8(Medium.GroundAlbedo);
        const std::array<float, 3u> Tint   = {{ TintSrgb.Red / 255.0f, TintSrgb.Green / 255.0f, TintSrgb.Blue / 255.0f }};
        const std::array<float, 3u> Ground = {{ GroundSrgb.Red / 255.0f, GroundSrgb.Green / 255.0f, GroundSrgb.Blue / 255.0f }};

        const float HR = std::max(0.2f, Medium.RayleighScaleHeightMeters * 0.001f);
        const float HM = std::max(0.05f, Medium.MieScaleHeightMeters * 0.001f);
        const float G  = Medium.MieAnisotropy;
        const float GainScale = Medium.SkyBrightnessMultiplier * (0.8f + 0.12f * Medium.LimbGlowIntensity + 0.08f * Instance.WhiteLineIntensity);
        const float Aspect = static_cast<float>(W) / static_cast<float>(H);

        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            for (uint32_t X = 0u; X < W; ++X)
            {
                const float U = (static_cast<float>(X) / static_cast<float>(W) - 0.5f) * 1.25f * Aspect;
                const float V = (0.5f - static_cast<float>(Y) / static_cast<float>(H)) * 1.25f;
                const Vec3  D = Unit3(Add3(Add3(Fwd, Right, U), Up, V));

                std::array<float, 3u> Rgb = {{ 0.00003f, 0.00005f, 0.0001f }};
                float Hit0 = 0.0f, Hit1 = 0.0f;
                if (SphereRay(Eye, D, Outer, Hit0, Hit1) && Hit1 > 0.0f)
                {
                    float Pl0 = 0.0f, Pl1 = 0.0f;
                    const bool HitPlanet = SphereRay(Eye, D, RKm, Pl0, Pl1) && Pl0 > 0.0f;
                    const float Start = std::max(0.0f, Hit0);
                    const float End   = HitPlanet ? Pl0 : Hit1;
                    const float Ds    = std::max(0.0f, End - Start) / 20.0f;

                    const float Mu       = Dot3(D, Sun);
                    const float RayPhase = 0.75f * (1.0f + Mu * Mu);
                    const float MiePhase = std::min(8.0f, (1.0f - G * G) / std::max(0.01f, std::pow(1.0f + G * G - 2.0f * G * Mu, 1.5f)));

                    std::array<float, 3u> Trans = {{ 1.0f, 1.0f, 1.0f }};
                    std::array<float, 3u> Light = {{ 0.0f, 0.0f, 0.0f }};
                    for (int I = 0; I < 20; ++I)
                    {
                        const Vec3  P      = Add3(Eye, D, Start + (static_cast<float>(I) + 0.5f) * Ds);
                        const float PRad   = std::sqrt(Dot3(P, P));
                        const float Height = std::max(0.0f, (PRad - RKm) / Ex);
                        const float DR     = std::exp(-Height / HR);
                        const float DM     = std::exp(-Height / HM);
                        const float Ozone  = std::exp(-std::pow((Height - 25.0f) / 15.0f, 2.0f));
                        float Sh0 = 0.0f, Sh1 = 0.0f;
                        const bool  Lit    = !(SphereRay(P, Sun, RKm, Sh0, Sh1) && Sh0 > 0.0f);

                        const std::array<float, 3u> BetaR = {{
                            0.0058f * Medium.RayleighStrength * DR,
                            0.0135f * Medium.RayleighStrength * DR,
                            0.0331f * Medium.RayleighStrength * DR,
                        }};
                        const float BetaM = 0.02f * Medium.MieStrength * DM;
                        const std::array<float, 3u> BetaO = {{
                            0.00065f * Medium.OzoneStrength * Ozone,
                            0.00188f * Medium.OzoneStrength * Ozone,
                            0.00009f * Medium.OzoneStrength * Ozone,
                        }};
                        const float Step = Ds / Ex;
                        for (std::size_t A = 0u; A < 3u; ++A)
                        {
                            const float Sigma = BetaR[A] + BetaM + BetaO[A];
                            Light[A] += Trans[A] * (BetaR[A] * RayPhase + BetaM * MiePhase) * (Lit ? 1.0f : 0.015f) * Step * 0.65f * Tint[A];
                            Trans[A] *= std::exp(-Sigma * Step);
                        }
                    }

                    if (HitPlanet)
                    {
                        const Vec3  P       = Unit3(Add3(Eye, D, Pl0));
                        const float Diffuse = std::max(0.0f, Dot3(P, Sun));
                        const float Noise   =
                            std::sin(P.X * 4.0f + P.Z * 3.1f) +
                            0.5f  * std::sin(P.Y * 9.0f - P.Z * 5.0f + P.X) +
                            0.25f * std::sin(P.X * 17.0f + P.Y * 11.0f) +
                            0.15f * std::cos(P.Y * 23.0f + P.Z * 17.0f);
                        const float Land        = std::clamp((Noise - 0.12f) * 4.0f, 0.0f, 1.0f);
                        const bool  Terrestrial = RKm > 5000.0f;
                        static constexpr std::array<float, 3u> Ocean = {{ 0.01f, 0.035f, 0.07f }};
                        for (std::size_t A = 0u; A < 3u; ++A)
                        {
                            const float Base = Terrestrial
                                ? (Land * Ground[A] * 0.22f + (1.0f - Land) * Ocean[A])
                                : (Ground[A] * 0.22f * (0.85f + Noise * 0.08f));
                            Rgb[A] = Base * (0.008f + Diffuse);
                        }
                    }
                    for (std::size_t A = 0u; A < 3u; ++A)
                    {
                        Rgb[A] = Rgb[A] * Trans[A] + Light[A] * GainScale;
                    }
                }

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                for (std::size_t A = 0u; A < 3u; ++A)
                {
                    const float Mapped = std::pow(1.0f - std::exp(-std::max(0.0f, Rgb[A]) * 1.8f), 1.0f / 2.2f);
                    Pixels[Off + A]    = ClampByteAt(Mapped * 255.0f);
                }
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

// Exact BakedMaps.js TransmittanceMap(Medium) — only called when TransmittanceBake.Baked == true (0 uploads when unbaked!)
void AtmosphereInspector::UpdateTransmittanceSurface(
    const AtmosphericMediumConfiguration& Medium,
    uint32_t                              ResolutionIndex,
    uint64_t                              BakedRevision)
{
    static constexpr std::array<std::pair<uint32_t, uint32_t>, 4u> Dims = {{
        { 64u, 16u }, { 128u, 32u }, { 256u, 64u }, { 512u, 128u }
    }};
    const auto [W, H] = Dims[std::min<std::size_t>(ResolutionIndex, 3u)];

    uint64_t Key = MixRevisionU64(0xA7006601ull, BakedRevision);
    Key = MixRevisionU64(Key, ResolutionIndex);
    Key = MixRevisionFloat(Key, Medium.RayleighStrength);
    Key = MixRevisionFloat(Key, Medium.MieStrength);
    Key = MixRevisionFloat(Key, Medium.OzoneStrength);
    Key = MixRevisionFloat(Key, Medium.RayleighScaleHeightMeters);
    Key = MixRevisionFloat(Key, Medium.MieScaleHeightMeters);
    Key = MixRevisionFloat(Key, Medium.AtmosphereThicknessMeters);
    Key = MixRevisionFloat(Key, Medium.PlanetRadiusMeters);

    TransmittanceLut.EnsureUpdated(Key, W, H, [&](std::vector<uint8_t>& Pixels)
    {
        for (uint32_t Row = 0u; Row < H; ++Row)
        {
            const float Up       = (static_cast<float>(H - Row) - 0.5f) / static_cast<float>(H);
            const float Altitude = 2.0f + (Medium.AtmosphereThicknessMeters - 2.0f) * Up * Up;
            for (uint32_t Col = 0u; Col < W; ++Col)
            {
                const float U        = (static_cast<float>(Col) + 0.5f) / static_cast<float>(W);
                const float ElevDeg  = -12.0f + 102.0f * U * U;
                const auto  Through  = EvaluateSkyTransmittance(Medium, ElevDeg, Altitude);
                const std::size_t Off = (static_cast<std::size_t>(Row) * W + Col) * 4u;
                Pixels[Off + 0u] = EncodeLinearSrgb8(Through[0u]);
                Pixels[Off + 1u] = EncodeLinearSrgb8(Through[1u]);
                Pixels[Off + 2u] = EncodeLinearSrgb8(Through[2u]);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

// Exact BakedMaps.js SkyViewMap(Medium, Light) — only called when SkyViewBake.Baked == true (0 uploads when unbaked!)
void AtmosphereInspector::UpdateSkyViewSurface(
    const AtmosphericMediumConfiguration& Medium,
    const SolarCelestialConfiguration&    Solar,
    uint32_t                              ResolutionIndex,
    uint64_t                              BakedRevision)
{
    static constexpr std::array<std::pair<uint32_t, uint32_t>, 4u> Dims = {{
        { 256u, 128u }, { 512u, 256u }, { 1024u, 512u }, { 2048u, 1024u }
    }};
    // Rasterize at crisp 384x192 max on CPU while preserving chosen metadata dimensions
    const auto [MetaW, MetaH] = Dims[std::min<std::size_t>(ResolutionIndex, 3u)];
    const uint32_t W = std::min(384u, MetaW);
    const uint32_t H = std::min(192u, MetaH);

    uint64_t Key = MixRevisionU64(0xA7006602ull, BakedRevision);
    Key = MixRevisionU64(Key, ResolutionIndex);
    Key = MixRevisionFloat(Key, Medium.RayleighStrength);
    Key = MixRevisionFloat(Key, Medium.MieStrength);
    Key = MixRevisionFloat(Key, Medium.OzoneStrength);
    Key = MixRevisionFloat(Key, Medium.SkyBrightnessMultiplier);
    Key = MixRevisionFloat(Key, Solar.LocalHours);
    Key = MixRevisionFloat(Key, Solar.ManualElevationDegrees);
    Key = MixRevisionFloat(Key, Solar.ManualAzimuthDegrees);

    SkyViewLut.EnsureUpdated(Key, W, H, [&](std::vector<uint8_t>& Pixels)
    {
        const auto  Solved  = CelestialEphemerisSolver::SolveSolarEphemeris(Solar);
        const float SunEl   = Solar.ManualDirectionOverride ? Solar.ManualElevationDegrees : Solved.ElevationDegrees;
        const float SunAz   = Solar.ManualDirectionOverride ? Solar.ManualAzimuthDegrees   : Solved.AzimuthDegrees;
        // Mirrored equirectangular mapping matching SkyPicture() in BakedMaps.js
        const float SunU    = 1.0f - std::fmod(std::fmod(SunAz, 360.0f) + 360.0f, 360.0f) / 360.0f;
        const float SunV    = (90.0f - SunEl) / 180.0f;
        const uint32_t HorY = H / 2u;

        for (uint32_t Y = 0u; Y <= HorY; ++Y)
        {
            const float V    = static_cast<float>(Y) / static_cast<float>(H);
            const float T    = std::clamp(V / 0.5f, 0.0f, 1.0f);
            const float Haze = std::pow(T, 1.85f);
            for (uint32_t X = 0u; X < W; ++X)
            {
                const float U = static_cast<float>(X) / static_cast<float>(W);
                float R = (76.0f  + (214.0f - 76.0f)  * Haze) * Medium.SkyBrightnessMultiplier;
                float G = (102.0f + (226.0f - 102.0f) * Haze) * Medium.SkyBrightnessMultiplier;
                float B = (146.0f + (234.0f - 146.0f) * Haze) * Medium.SkyBrightnessMultiplier;

                float Du = std::fabs(U - SunU);
                if (Du > 0.5f) Du = 1.0f - Du;
                const float Dv   = V - SunV;
                const float D2   = (Du * 2.0f) * (Du * 2.0f) + Dv * Dv;
                const float Glow = std::exp(-D2 * 85.0f) * 85.0f + std::exp(-D2 * 850.0f) * 145.0f;
                R += Glow; G += Glow * 0.98f; B += Glow * 0.94f;

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteAt(R);
                Pixels[Off + 1u] = ClampByteAt(G);
                Pixels[Off + 2u] = ClampByteAt(B);
                Pixels[Off + 3u] = 255u;
            }
        }
        // Below horizon: carry down row just above horizon matching SkyPicture() in BakedMaps.js
        const uint32_t SrcY = (HorY > 1u) ? (HorY - 1u) : 0u;
        for (uint32_t Y = HorY + 1u; Y < H; ++Y)
        {
            std::memcpy(
                &Pixels[static_cast<std::size_t>(Y) * W * 4u],
                &Pixels[static_cast<std::size_t>(SrcY) * W * 4u],
                static_cast<std::size_t>(W) * 4u);
        }
    });
}

float AtmosphereInspector::Construct(
    PixelSpace&                        Surface,
    float                              LeftX,
    float                              TopY,
    float                              InnerWidth,
    OutlinerRecordEntry&               Entry,
    AtmosphereInstanceData&            Instance,
    const SolarCelestialConfiguration& ActiveSolar,
    const PaneInputReading&            Input,
    bool&                              OutMutated,
    bool&                              OutPageSwitched)
{
    static constexpr std::array<const char*, 6u> Pages = {{
        "Overview", "Scattering", "Density", "Sky colour", "View", "Baking"
    }};

    if (Instance.AnimateOrbit)
    {
        Instance.SpaceYawDeg = std::fmod(Instance.SpaceYawDeg + 0.45f, 360.0f);
        NoteCarouselAnimatingNow();
    }

    const float PageTopY = ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    return ConstructCarouselPages(
        Surface, LeftX, PageTopY, InnerWidth, static_cast<uint32_t>(Pages.size()),
        Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIndex, float PageLeftX, const PaneInputReading& PageInput) -> float
    {
        auto&         Medium  = Instance.Medium;
        const float   CardPad = 24.0f;
        const float   BodyX   = PageLeftX + CardPad;
        const float   BodyW   = std::max(100.0f, InnerWidth - CardPad * 2.0f);
        const Point2D Cur     { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };
        float         CursorY = PageTopY;

        if (PageIndex == 0u)
        {
            // ── TAB 1: OVERVIEW (.mp-duo + .sk-hero + .mp-rail + PlanetCard + QuickControls + Tags + Notes) ──
            const float DuoGap  = 10.0f;
            const float DuoW    = (InnerWidth - DuoGap) * 0.5f;
            const float DuoH    = 68.0f;
            const float VisKm   = ComputeVisibilityKm(Instance.Turbidity, Medium.MieStrength);
            const bool  LowVis  = (VisKm < 5.0f);

            // Card 1A: Visibility (alert badge when < 5.0 km, eye badge when >= 5.0 km)
            const Rectangle2D VisCard { PageLeftX, CursorY, DuoW, DuoH };
            Surface.FillRectangle(VisCard, ColorRgba{ 26u, 27u, 28u, 255u }, 16.0f);
            Surface.StrokeRectangle(VisCard, ColorRgba{ 255u, 255u, 255u, 14u }, 16.0f, 1.0f);
            const Rectangle2D VisBadge { VisCard.X + 13.0f, VisCard.Y + 11.0f, 19.0f, 19.0f };
            if (LowVis)
            {
                Surface.FillRectangle(VisBadge, ColorRgba{ 239u, 68u, 68u, 36u }, 7.0f);
                const Point2D Bc = VisBadge.Center();
                const std::array<Point2D, 4u> Tri = {{
                    { Bc.X,        Bc.Y - 4.8f },
                    { Bc.X + 5.0f, Bc.Y + 4.2f },
                    { Bc.X - 5.0f, Bc.Y + 4.2f },
                    { Bc.X,        Bc.Y - 4.8f },
                }};
                Surface.StrokePolyline(Tri, ColorRgba{ 239u, 68u, 68u, 255u }, 1.25f, false);
                Surface.StrokeLine({ Bc.X, Bc.Y - 1.2f }, { Bc.X, Bc.Y + 1.4f }, ColorRgba{ 239u, 68u, 68u, 255u }, 1.25f);
                Surface.FillCircle({ Bc.X, Bc.Y + 2.9f }, 0.8f, ColorRgba{ 239u, 68u, 68u, 255u });
            }
            else
            {
                Surface.FillRectangle(VisBadge, ColorRgba{ 34u, 197u, 94u, 34u }, 7.0f);
                ConstructSwitchSymbol(Surface, InspectorSwitchSymbol::Eye, VisBadge.Center(), 14.0f, ColorRgba{ 34u, 197u, 94u, 255u }, ColorRgba{ 0u, 0u, 0u, 0u });
            }
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { VisCard.X + 13.0f, VisCard.Bottom() - 22.0f }, 10.5f,
                ColorRgba{ 138u, 140u, 144u, 255u }, "Visibility");
            char VisNum[24]{};
            std::snprintf(VisNum, sizeof(VisNum), "%.1f", VisKm);
            const float KmU  = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, "km");
            const float VNumW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 24.0f, VisNum);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Light, { VisCard.Right() - 13.0f - KmU - 3.0f - VNumW, VisCard.Bottom() - 32.0f }, 24.0f,
                ColorRgba{ 240u, 240u, 240u, 255u }, VisNum);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { VisCard.Right() - 13.0f - KmU, VisCard.Bottom() - 21.0f }, 10.5f,
                ColorRgba{ 138u, 140u, 144u, 255u }, "km");

            // Card 1B: Sky light (synced live with Tab 4 Sky Brightness!)
            const Rectangle2D SkyCard { VisCard.Right() + DuoGap, CursorY, DuoW, DuoH };
            Surface.FillRectangle(SkyCard, ColorRgba{ 26u, 27u, 28u, 255u }, 16.0f);
            Surface.StrokeRectangle(SkyCard, ColorRgba{ 255u, 255u, 255u, 14u }, 16.0f, 1.0f);
            const Rectangle2D SkyBadge { SkyCard.X + 13.0f, SkyCard.Y + 11.0f, 19.0f, 19.0f };
            Surface.FillRectangle(SkyBadge, ColorRgba{ 45u, 168u, 152u, 36u }, 7.0f);
            {
                const Point2D Sc = SkyBadge.Center();
                Surface.StrokeCircle({ Sc.X + 2.2f, Sc.Y - 2.0f }, 2.6f, ColorRgba{ 88u, 212u, 192u, 255u }, 1.15f);
                Surface.StrokeRectangle({ Sc.X - 5.2f, Sc.Y - 0.2f, 8.8f, 4.4f }, ColorRgba{ 88u, 212u, 192u, 255u }, 2.2f, 1.15f);
            }
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { SkyCard.X + 13.0f, SkyCard.Bottom() - 32.0f }, 10.0f,
                ColorRgba{ 138u, 140u, 144u, 255u }, "Sky");
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { SkyCard.X + 13.0f, SkyCard.Bottom() - 20.0f }, 10.0f,
                ColorRgba{ 138u, 140u, 144u, 255u }, "light");
            char GainNum[24]{};
            std::snprintf(GainNum, sizeof(GainNum), "%.2f", Medium.SkyBrightnessMultiplier);
            const float XU    = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, "\xC3\x97");
            const float GNumW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 24.0f, GainNum);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Light, { SkyCard.Right() - 13.0f - XU - 3.0f - GNumW, SkyCard.Bottom() - 32.0f }, 24.0f,
                ColorRgba{ 240u, 240u, 240u, 255u }, GainNum);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { SkyCard.Right() - 13.0f - XU, SkyCard.Bottom() - 21.0f }, 10.5f,
                ColorRgba{ 138u, 140u, 144u, 255u }, "\xC3\x97");

            CursorY += DuoH + 10.0f;

            // Card 2: Interactive .sk-hero Sky Study Canvas (drag X -> Turbidity 1..20, drag Y -> Rayleigh 0..4!)
            UpdateSkyStudySurface(Instance);
            const Rectangle2D HeroBox { PageLeftX, CursorY, InnerWidth, 168.0f };
            RegisterInteractiveRect(HeroBox);
            if (PageInput.PrimaryPointer.Enabled && PageInput.PrimaryPointer.Pressed && HeroBox.Contains(Cur) && ActiveDragId == 0u)
            {
                ActiveDragId = 7001u;
            }
            if (ActiveDragId == 7001u)
            {
                if (PageInput.PrimaryPointer.Down)
                {
                    NoteInteractiveDragActive(true);
                    const float U = std::clamp((Cur.X - HeroBox.X) / std::max(1.0f, HeroBox.Width),  0.0f, 1.0f);
                    const float V = std::clamp((Cur.Y - HeroBox.Y) / std::max(1.0f, HeroBox.Height), 0.0f, 1.0f);
                    Instance.Turbidity      = std::round((1.0f + U * 19.0f) * 10.0f) * 0.1f;
                    Medium.RayleighStrength = std::round((4.0f * (1.0f - V)) * 100.0f) * 0.01f;
                    UpdateSkyStudySurface(Instance);
                    OutMutated = true;
                }
                else
                {
                    ActiveDragId = 0u;
                }
            }

            SkyStudyPreview.Present(Surface, HeroBox, 16.0f, ColorRgba{ 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Stretch);
            Surface.StrokeRectangle(HeroBox, ColorRgba{ 255u, 255u, 255u, 18u }, 16.0f, 1.0f);

            Surface.PushClip(HeroBox, true);
            const float GroundLineY = HeroBox.Y + 152.0f;
            Surface.StrokeLine({ HeroBox.X, GroundLineY }, { HeroBox.Right(), GroundLineY }, ColorRgba{ 255u, 255u, 255u, 28u }, 1.0f);

            struct ElevTick { float Deg; const char* Label; };
            static constexpr std::array<ElevTick, 4u> ElevTicks = {{
                { 90.0f, "90\xC2\xB0 ZENITH" },
                { 60.0f, "60"                },
                { 30.0f, "30"                },
                {  0.0f, "0\xC2\xB0"         },
            }};
            for (const auto& T : ElevTicks)
            {
                const float TY = HeroBox.Y + (1.0f - T.Deg / 90.0f) * 152.0f;
                Surface.StrokeLine({ HeroBox.X, TY }, { HeroBox.X + 9.0f, TY }, ColorRgba{ 255u, 255u, 255u, 30u }, 1.0f);
                const float TextOff = (T.Deg > 85.0f) ? 3.0f : -4.5f;
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { HeroBox.X + 12.0f, TY + TextOff }, 8.0f,
                    ColorRgba{ 255u, 255u, 255u, 118u }, T.Label);
            }

            // Overlay caption ("Clean air" + "turbidity 3.4 · rayleigh 1.00 · mie 1.000" + "3 KM")
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { HeroBox.X + 12.0f, HeroBox.Bottom() - 38.0f }, 14.5f,
                ColorRgba{ 255u, 255u, 255u, 248u }, ResolveAirClarityLabel(Instance.Turbidity));
            char SubLine[96]{}, RightKm[24]{};
            std::snprintf(SubLine, sizeof(SubLine), "turbidity %.1f \xC2\xB7 rayleigh %.2f \xC2\xB7 mie %.3f",
                Instance.Turbidity, Medium.RayleighStrength, Medium.MieStrength);
            std::snprintf(RightKm, sizeof(RightKm), "%.0f KM", std::max(1.0f, std::round(VisKm)));
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { HeroBox.X + 12.0f, HeroBox.Bottom() - 19.0f }, 9.5f,
                ColorRgba{ 255u, 255u, 255u, 192u }, SubLine);
            const float RKmW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 9.5f, RightKm);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Medium, { HeroBox.Right() - 12.0f - RKmW, HeroBox.Bottom() - 19.0f }, 9.5f,
                ColorRgba{ 255u, 255u, 255u, 192u }, RightKm);

            if (ActiveDragId == 7001u && PageInput.PrimaryPointer.Down)
            {
                const float CX = std::clamp(Cur.X, HeroBox.X, HeroBox.Right());
                const float CY = std::clamp(Cur.Y, HeroBox.Y, HeroBox.Bottom());
                Surface.StrokeLine({ CX, HeroBox.Y }, { CX, HeroBox.Bottom() }, ColorRgba{ 255u, 255u, 255u, 85u }, 1.0f);
                Surface.StrokeLine({ HeroBox.X, CY }, { HeroBox.Right(), CY }, ColorRgba{ 255u, 255u, 255u, 85u }, 1.0f);
            }
            Surface.PopClip();

            CursorY = HeroBox.Bottom() + 10.0f;

            // 4-pill .mp-rail (RAYLEIGH / TURBIDITY / MIE / OZONE) — repeat(3, 1fr) 1.25fr, gap 5px
            char P0[16]{}, P1[16]{}, P2[16]{}, P3[16]{};
            std::snprintf(P0, sizeof(P0), "%.2f", Medium.RayleighStrength);
            std::snprintf(P1, sizeof(P1), "%.1f", Instance.Turbidity);
            std::snprintf(P2, sizeof(P2), "%.3f", Medium.MieStrength);
            std::snprintf(P3, sizeof(P3), "%.2f", Medium.OzoneStrength);
            struct RailItem { const char* Val; const char* Key; float Weight; };
            const std::array<RailItem, 4u> Rail = {{
                { P0, "RAYLEIGH",  1.05f },
                { P1, "TURBIDITY", 1.15f },
                { P2, "MIE",       0.95f },
                { P3, "OZONE",     1.05f },
            }};
            const float PillGap   = 5.0f;
            const float TotalFr   = 4.20f;
            const float AvailPill = InnerWidth - PillGap * 3.0f;
            float       PillX     = PageLeftX;
            for (std::size_t I = 0u; I < 4u; ++I)
            {
                const float PW = std::round(AvailPill * (Rail[I].Weight / TotalFr));
                const Rectangle2D Box { PillX, CursorY, (I == 3u) ? (PageLeftX + InnerWidth - PillX) : PW, 44.0f };
                Surface.FillRectangle(Box, ColorRgba{ 22u, 23u, 25u, 255u }, 12.0f);
                Surface.StrokeRectangle(Box, ColorRgba{ 255u, 255u, 255u, 15u }, 12.0f, 1.0f);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Medium, { Box.X + 9.0f, Box.Y + 6.5f }, 13.8f,
                    ColorRgba{ 238u, 240u, 242u, 255u }, Rail[I].Val);
                WorkspaceAppearance::ConstructTruncatedText(
                    Surface, FontWeightClass::Regular, { Box.X + 9.0f, Box.Y + 25.5f }, Box.Width - 12.0f, 8.2f,
                    ColorRgba{ 122u, 124u, 128u, 255u }, Rail[I].Key);
                PillX = Box.Right() + PillGap;
            }
            CursorY += 52.0f;

            CursorY = ConstructWrappedParagraph(
                Surface, PageLeftX + 2.0f, CursorY, InnerWidth - 4.0f, 9.8f, 14.5f,
                ColorRgba{ 133u, 137u, 133u, 255u },
                "Reference study \xC2\xB7 turbidity, visibility and the illustrated Sun use the source model, not the viewport sky solver.");
            CursorY += 12.0f;

            // Card 3: Planet & Atmosphere (.cel-ref-card.planet-ref — CelestialReferenceCards.jsx)
            float RadiusKm = std::clamp(Medium.PlanetRadiusMeters * 0.001f, 1000.0f, 20000.0f);
            float TopKm    = std::clamp(Medium.AtmosphereThicknessMeters * 0.001f, 10.0f, 120.0f);

            const float       PRefPad = 14.0f;
            const float       PRefX   = PageLeftX + PRefPad;
            const float       PRefW   = InnerWidth - PRefPad * 2.0f;
            const float       SvgH    = std::round(PRefW * (180.0f / 320.0f));
            const float       PRefH   = 14.0f + 58.0f + SvgH + 12.0f + 48.0f + 46.0f + 8.0f;
            const Rectangle2D PRefCard { PageLeftX, CursorY, InnerWidth, PRefH };
            Surface.FillRectangle(PRefCard, ColorRgba{ 26u, 27u, 28u, 255u }, 17.0f);
            Surface.StrokeRectangle(PRefCard, ColorRgba{ 255u, 255u, 255u, 19u }, 17.0f, 1.0f);

            // Header: title + subtitle on left, 6371 km R & 60 km top on right
            float HY = PRefCard.Y + 14.0f;
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Medium, { PRefX, HY }, 11.0f,
                ColorRgba{ 204u, 204u, 204u, 255u }, "Planet & Atmosphere");
            (void)ConstructWrappedParagraph(
                Surface, PRefX, HY + 16.0f, PRefW - 110.0f, 9.6f, 13.2f,
                ColorRgba{ 141u, 141u, 141u, 255u },
                "Drag the limb to resize the planet \xC2\xB7 drag the shell for atmosphere top");

            char RValBuf[16]{}, TValBuf[16]{};
            std::snprintf(RValBuf, sizeof(RValBuf), "%.0f", RadiusKm);
            std::snprintf(TValBuf, sizeof(TValBuf), "%.0f", TopKm);
            const float TopColX = PRefX + PRefW - 44.0f;
            const float RadColX = TopColX - 60.0f;
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Light, { RadColX, HY - 1.0f }, 18.5f,
                ColorRgba{ 226u, 226u, 226u, 255u }, RValBuf);
            const float RValW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 18.5f, RValBuf);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { RadColX + RValW + 2.0f, HY + 6.0f }, 8.8f,
                ColorRgba{ 141u, 141u, 141u, 255u }, "km");
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { RadColX, HY + 24.0f }, 8.8f,
                ColorRgba{ 141u, 141u, 141u, 255u }, "R");

            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Light, { TopColX, HY - 1.0f }, 18.5f,
                ColorRgba{ 226u, 226u, 226u, 255u }, TValBuf);
            const float TValW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 18.5f, TValBuf);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { TopColX + TValW + 2.0f, HY + 6.0f }, 8.8f,
                ColorRgba{ 141u, 141u, 141u, 255u }, "km");
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { TopColX, HY + 24.0f }, 8.8f,
                ColorRgba{ 141u, 141u, 141u, 255u }, "top");

            // Interactive 320x180 Planet & Atmosphere Schematic SVG
            const Rectangle2D SvgBox { PRefX, HY + 56.0f, PRefW, SvgH };
            RegisterInteractiveRect(SvgBox);
            const float Sx = SvgBox.Width / 320.0f;
            const float Sy = SvgBox.Height / 180.0f;
            const float GroundY = std::clamp(145.0f - (RadiusKm - 6371.0f) / 400.0f, 115.0f, 158.0f);
            const float TopYRel = std::clamp(GroundY - 20.0f - TopKm * 0.42f, 30.0f, GroundY - 20.0f);

            // Drag either the shell (7002) or the ground limb (7003)
            if (PageInput.PrimaryPointer.Enabled && PageInput.PrimaryPointer.Pressed && SvgBox.Contains(Cur) && ActiveDragId == 0u)
            {
                const float LocalU = (Cur.X - SvgBox.X) / std::max(1.0f, SvgBox.Width);
                const float CurveOffset = (1.0f - 4.0f * LocalU * (1.0f - LocalU)) * 70.0f; // parabola matching Q160 (y-70)
                const float LocalY = (Cur.Y - SvgBox.Y) / Sy;
                const float DistTop = std::fabs(LocalY - (TopYRel + CurveOffset));
                const float DistGnd = std::fabs(LocalY - (GroundY + CurveOffset));
                SchemDragStartY = Cur.Y;
                if (DistTop <= DistGnd)
                {
                    ActiveDragId  = 7002u;
                    SchemStartVal = TopKm;
                }
                else
                {
                    ActiveDragId  = 7003u;
                    SchemStartVal = RadiusKm;
                }
            }
            if (ActiveDragId == 7002u || ActiveDragId == 7003u)
            {
                if (PageInput.PrimaryPointer.Down)
                {
                    NoteInteractiveDragActive(true);
                    const float DeltaY = SchemDragStartY - Cur.Y;
                    if (ActiveDragId == 7002u)
                    {
                        const float NewMeters = std::round(std::clamp((SchemStartVal + DeltaY * 0.7f) * 1000.0f, 10000.0f, 120000.0f) / 500.0f) * 500.0f;
                        Medium.AtmosphereThicknessMeters = NewMeters;
                        TopKm = NewMeters * 0.001f;
                    }
                    else
                    {
                        RadiusKm = std::round(std::clamp(SchemStartVal + DeltaY * 45.0f, 1000.0f, 20000.0f));
                        Medium.PlanetRadiusMeters = RadiusKm * 1000.0f;
                    }
                    OutMutated = true;
                }
                else
                {
                    ActiveDragId = 0u;
                }
            }

            Surface.FillRectangle(SvgBox, ColorRgba{ 4u, 8u, 15u, 255u }, 13.0f);
            Surface.PushClip(SvgBox, true);
            // Vertical space gradient (#020407 -> #172336)
            for (int Band = 0; Band < 16; ++Band)
            {
                const float F0 = static_cast<float>(Band) / 16.0f;
                const ColorRgba C {
                    ClampByteAt(2.0f  + 21.0f * F0),
                    ClampByteAt(4.0f  + 31.0f * F0),
                    ClampByteAt(7.0f  + 47.0f * F0),
                    255u,
                };
                Surface.FillRectangle({ SvgBox.X, SvgBox.Y + F0 * SvgBox.Height, SvgBox.Width, SvgBox.Height / 16.0f + 1.0f }, C);
            }

            // 15 exact star dots from PlanetCard SVG
            static constexpr std::array<std::pair<float, float>, 15u> Stars = {{
                { 20.0f, 24.0f }, { 48.0f, 50.0f }, { 76.0f, 17.0f }, { 107.0f, 43.0f }, { 135.0f, 11.0f },
                { 178.0f, 27.0f }, { 209.0f, 13.0f }, { 243.0f, 40.0f }, { 278.0f, 20.0f }, { 305.0f, 54.0f },
                { 30.0f, 79.0f }, { 96.0f, 70.0f }, { 154.0f, 52.0f }, { 224.0f, 69.0f }, { 288.0f, 83.0f },
            }};
            for (std::size_t I = 0u; I < Stars.size(); ++I)
            {
                Surface.FillCircle(
                    { SvgBox.X + Stars[I].first * Sx, SvgBox.Y + Stars[I].second * Sy },
                    (I % 4u == 0u) ? 1.15f : 0.7f,
                    ColorRgba{ 228u, 239u, 255u, static_cast<uint8_t>((I % 3u == 0u) ? 180u : 105u) });
            }

            // Quadratic Bezier evaluator M0 (y+70) Q160 (y-70) 320 (y+70) -> y(u) = y + 70 - 280*u*(1-u)
            const auto EvalArcY = [&](float BaseY, float U) noexcept -> float
            {
                return SvgBox.Y + (BaseY + 70.0f - 280.0f * U * (1.0f - U)) * Sy;
            };

            // Translucent atmosphere shell & solid planetary surface fill via exact non-overlapping integer columns (zero seam pinstripes!)
            const int Cols = std::max(32, static_cast<int>(std::lround(SvgBox.Width)));
            for (int C = 0; C < Cols; ++C)
            {
                const float X0 = std::round(SvgBox.X + (static_cast<float>(C)     / static_cast<float>(Cols)) * SvgBox.Width);
                const float X1 = std::round(SvgBox.X + (static_cast<float>(C + 1) / static_cast<float>(Cols)) * SvgBox.Width);
                if (X1 <= X0) continue;
                const float U    = (static_cast<float>(C) + 0.5f) / static_cast<float>(Cols);
                const float YTop = EvalArcY(TopYRel, U);
                const float YGnd = EvalArcY(GroundY, U);

                if (YGnd > YTop)
                {
                    Surface.FillRectangle({ X0, YTop, X1 - X0, YGnd - YTop }, ColorRgba{ 118u, 184u, 246u, 48u });
                }
                if (SvgBox.Bottom() > YGnd)
                {
                    Surface.FillRectangle({ X0, YGnd, X1 - X0, SvgBox.Bottom() - YGnd }, ColorRgba{ 46u, 70u, 104u, 255u });
                    Surface.FillRectangle({ X0, YGnd, X1 - X0, std::min(10.0f, SvgBox.Bottom() - YGnd) }, ColorRgba{ 138u, 168u, 198u, 115u });
                }
            }

            // Soft horizon glow & crisp ground rim polyline
            std::array<Point2D, 49u> GroundPoly {};
            std::array<Point2D, 49u> TopPoly    {};
            for (std::size_t I = 0u; I < GroundPoly.size(); ++I)
            {
                const float U = static_cast<float>(I) / 48.0f;
                GroundPoly[I] = { SvgBox.X + U * SvgBox.Width, EvalArcY(GroundY, U) };
                TopPoly[I]    = { SvgBox.X + U * SvgBox.Width, EvalArcY(TopYRel, U) };
            }
            Surface.StrokePolyline(GroundPoly, ColorRgba{ 143u, 207u, 255u, 48u }, 10.0f, false);
            Surface.StrokePolyline(GroundPoly, ColorRgba{ 143u, 207u, 255u, 90u }, 4.5f, false);
            Surface.StrokePolyline(GroundPoly, ColorRgba{ 213u, 234u, 255u, 195u }, 1.3f, false);

            // Dashed #4bb4ff atmosphere top arc + white handle dot
            for (std::size_t I = 0u; I + 1u < TopPoly.size(); I += 2u)
            {
                Surface.StrokeLine(TopPoly[I], TopPoly[I + 1u], ColorRgba{ 75u, 180u, 255u, 235u }, 1.4f);
            }
            const Point2D TopHandle { SvgBox.Center().X, EvalArcY(TopYRel, 0.5f) };
            Surface.FillCircle(TopHandle, 3.6f, ColorRgba{ 245u, 249u, 255u, 255u });
            Surface.StrokeCircle(TopHandle, 3.6f, ColorRgba{ 130u, 197u, 255u, 255u }, 1.0f);

            char HandleLbl[24]{}, TopLeftLbl[64]{}, BotLbl1[80]{};
            std::snprintf(HandleLbl, sizeof(HandleLbl), "%.1f km", TopKm);
            const float HLW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.2f, HandleLbl);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { TopHandle.X - HLW * 0.5f, std::max(SvgBox.Y + 14.0f, TopHandle.Y - 14.0f) }, 8.2f,
                ColorRgba{ 196u, 208u, 220u, 235u }, HandleLbl);

            std::snprintf(TopLeftLbl, sizeof(TopLeftLbl), "R %.0f km \xC2\xB7 %.1f km top", RadiusKm, TopKm);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { SvgBox.X + 10.0f, SvgBox.Y + 8.0f }, 8.0f,
                ColorRgba{ 167u, 169u, 170u, 225u }, TopLeftLbl);

            const float HorizonKm = std::sqrt(2.0f * RadiusKm * 0.002f + 0.000004f);
            const float DipDeg    = std::acos(std::clamp(RadiusKm / (RadiusKm + 0.002f), -1.0f, 1.0f)) * RadToDegF;
            std::snprintf(BotLbl1, sizeof(BotLbl1), "R %.0f km \xC2\xB7 horizon %.1f km \xC2\xB7 dip %.2f\xC2\xB0", RadiusKm, HorizonKm, DipDeg);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { SvgBox.X + 11.0f, SvgBox.Bottom() - 25.0f }, 8.0f,
                ColorRgba{ 205u, 214u, 224u, 220u }, BotLbl1);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { SvgBox.X + 11.0f, SvgBox.Bottom() - 13.0f }, 8.0f,
                ColorRgba{ 188u, 198u, 210u, 195u }, "Horizon estimate at 2 m eye height");

            Surface.PopClip();
            Surface.StrokeRectangle(SvgBox, ColorRgba{ 255u, 255u, 255u, 18u }, 13.0f, 1.0f);

            float SY = SvgBox.Bottom() + 11.0f;
            bool RadChanged = false, TopChanged = false;
            SY = ConstructLabelledPillRangeSlider(
                Surface, PRefX, SY, PRefW, 7004u, "Planet radius", "%.0f km",
                1000.0f, 20000.0f, 1.0f, RadiusKm, ActiveDragId, PageInput, RadChanged);
            if (RadChanged)
            {
                Medium.PlanetRadiusMeters = RadiusKm * 1000.0f;
                OutMutated = true;
            }
            SY = ConstructLabelledPillRangeSlider(
                Surface, PRefX, SY, PRefW, 7005u, "Atmosphere top", "%.1f km",
                10.0f, 120.0f, 0.5f, TopKm, ActiveDragId, PageInput, TopChanged);
            if (TopChanged)
            {
                Medium.AtmosphereThicknessMeters = TopKm * 1000.0f;
                OutMutated = true;
            }

            CursorY = PRefCard.Bottom() + InspectorMetrics::SectionGap;

            // 3-cell Quick controls in 4-column .world-quick-presence grid
            const std::array<InspectorQuickSwitchSpec, 3u> Quick = {{
                { "Visible",            InspectorSwitchSymbol::Eye,      Entry.VisibilityEnabled,  false },
                { "Line at civil only", InspectorSwitchSymbol::LimbLine, Instance.LineAtCivilOnly, false },
                { "Orbital view",       InspectorSwitchSymbol::Orbit,    Medium.OrbitalViewEnabled,false },
            }};
            int32_t Clicked = -1;
            CursorY = ConstructWorldPresenceQuickControls(Surface, PageLeftX, CursorY, InnerWidth, Quick, PageInput, Clicked);
            if (Clicked == 0)
            {
                Entry.VisibilityEnabled  = !Entry.VisibilityEnabled;
                Medium.AtmosphereEnabled = Entry.VisibilityEnabled;
                OutMutated = true;
            }
            else if (Clicked == 1)
            {
                Instance.LineAtCivilOnly = !Instance.LineAtCivilOnly;
                OutMutated = true;
            }
            else if (Clicked == 2)
            {
                Medium.OrbitalViewEnabled = !Medium.OrbitalViewEnabled;
                OutMutated = true;
            }

            CursorY = ConstructInteractiveTagsCard(Surface, PageLeftX, CursorY, InnerWidth, Instance.Tags, PageInput, OutMutated);
            CursorY = ConstructInteractiveNotesCard(Surface, PageLeftX, CursorY, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
        }
        else if (PageIndex == 1u)
        {
            // ── TAB 2: SCATTERING (3 cards: Atmospheric scattering, Aerosol haze, Ozone absorption) ──
            // Card 1: Atmospheric scattering
            const Rectangle2D ScatCard { PageLeftX, CursorY, InnerWidth, 568.0f };
            ConstructSectionSurface(Surface, ScatCard, "Atmospheric scattering");
            float Y = ConstructSplitFractionMetric(
                Surface, BodyX, ScatCard.Y + 62.0f, Medium.RayleighStrength, 1, "\xC3\x97",
                "How air molecules scatter sunlight");

            const float RayS = Medium.RayleighStrength;
            const float MieS = Medium.MieStrength;
            const std::array<InspectorLivePlotSeries, 2u> SpecSeries = {{
                { "Rayleigh", ColorRgba{ 152u, 186u, 214u, 255u }, [RayS](float Nm) noexcept { return RayS * std::pow(550.0f / std::max(380.0f, Nm), 4.0f); } },
                { "Mie",      ColorRgba{ 201u, 185u, 151u, 255u }, [MieS](float Nm) noexcept { return MieS * std::pow(550.0f / std::max(380.0f, Nm), 1.3f); } },
            }};
            bool ProbeMoved = false;
            Y = ConstructLivePlot(
                Surface, BodyX, Y, BodyW, 7101u, 380.0f, 780.0f, 0.0f, 20.0f,
                SpecSeries, ScatterProbeNm, "nm", "", nullptr,
                ActiveDragId, PageInput, ProbeMoved);

            // Crisp custom note with vector λ⁻⁴ & λ⁻¹·³ (zero missing-glyph fallback!)
            {
                const ColorRgba NoteInk { 142u, 144u, 142u, 255u };
                const auto DrawLambdaExp = [&](float LX, float LY, const char* ExpTxt) noexcept -> float
                {
                    // Vector lowercase lambda (λ)
                    Surface.StrokeLine({ LX + 0.8f, LY + 1.5f }, { LX + 4.8f, LY + 9.5f }, NoteInk, 1.1f);
                    Surface.StrokeLine({ LX + 2.8f, LY + 5.5f }, { LX + 0.5f, LY + 9.5f }, NoteInk, 1.1f);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { LX + 5.6f, LY - 1.5f }, 7.5f, NoteInk, ExpTxt);
                    return LX + 5.8f + WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.5f, ExpTxt);
                };
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { BodyX, Y + 2.0f }, 9.8f, NoteInk,
                    "Relative wavelength response. Rayleigh ");
                const float W1 = WorkspaceAppearance::MeasureWeightedTextWidth(
                    Surface, FontWeightClass::Regular, 9.8f, "Relative wavelength response. Rayleigh ");
                const float AfterL1 = DrawLambdaExp(BodyX + W1, Y + 2.0f, "-4");
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { AfterL1, Y + 2.0f }, 9.8f, NoteInk, ";");

                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { BodyX, Y + 16.5f }, 9.8f, NoteInk,
                    "illustrative aerosol ");
                const float W2 = WorkspaceAppearance::MeasureWeightedTextWidth(
                    Surface, FontWeightClass::Regular, 9.8f, "illustrative aerosol ");
                const float AfterL2 = DrawLambdaExp(BodyX + W2, Y + 16.5f, "-1.3");
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { AfterL2, Y + 16.5f }, 9.8f, NoteInk, ".");
                Y += 38.0f;
            }

            (void)ConstructScalarFieldRow(
                Surface, BodyX, Y, BodyW, 7102u, "Rayleigh", "\xC3\x97", "%.2g",
                0.0f, 4.0f, Medium.RayleighStrength, ActiveDragId, PageInput, OutMutated);
            CursorY = ScatCard.Bottom() + InspectorMetrics::SectionGap;

            // Card 2: Aerosol haze
            const Rectangle2D HazeCard { PageLeftX, CursorY, InnerWidth, 646.0f };
            ConstructSectionSurface(Surface, HazeCard, "Aerosol haze");
            Y = ConstructSplitFractionMetric(
                Surface, BodyX, HazeCard.Y + 62.0f, Medium.MieStrength, 2, "\xC3\x97",
                "Suspended particles soften and attenuate light");

            const std::array<InspectorLivePlotSeries, 1u> HazeSeries = {{
                { "Transmission", ColorRgba{ 203u, 189u, 155u, 255u }, [MieS](float Path) noexcept { return 100.0f * std::exp(-0.2f * MieS * Path); } },
            }};
            Y = ConstructLivePlot(
                Surface, BodyX, Y, BodyW, 7103u, 0.0f, 10.0f, 0.0f, 100.0f,
                HazeSeries, HazeProbePath, "path", "%",
                "Illustrative normalized path: exp(\xE2\x88\x92" "0.2 \xC3\x97 Mie \xC3\x97 path), not measured visibility.",
                ActiveDragId, PageInput, ProbeMoved);
            Y = ConstructScalarFieldRow(
                Surface, BodyX, Y + 6.0f, BodyW, 7104u, "Mie", "\xC3\x97", "%.2g",
                0.0f, 6.0f, Medium.MieStrength, ActiveDragId, PageInput, OutMutated);
            (void)ConstructScalarFieldRow(
                Surface, BodyX, Y, BodyW, 7105u, "Mie Anisotropy", "", "%.3g",
                0.0f, 0.99f, Medium.MieAnisotropy, ActiveDragId, PageInput, OutMutated);
            CursorY = HazeCard.Bottom() + InspectorMetrics::SectionGap;

            // Card 3: Ozone absorption
            const Rectangle2D OzoneCard { PageLeftX, CursorY, InnerWidth, 582.0f };
            ConstructSectionSurface(Surface, OzoneCard, "Ozone absorption");
            Y = ConstructSplitFractionMetric(
                Surface, BodyX, OzoneCard.Y + 62.0f, Medium.OzoneStrength, 2, "\xC3\x97",
                "Selective absorption across visible wavelengths");

            const float OzS = Medium.OzoneStrength;
            const std::array<InspectorLivePlotSeries, 1u> OzoneSeries = {{
                { "Transmission", ColorRgba{ 184u, 163u, 201u, 255u }, [OzS](float Nm) noexcept {
                    const float Band = (Nm - 600.0f) / 80.0f;
                    return 100.0f * std::exp(-OzS * std::exp(-(Band * Band)));
                } },
            }};
            Y = ConstructLivePlot(
                Surface, BodyX, Y, BodyW, 7106u, 380.0f, 780.0f, 0.0f, 100.0f,
                OzoneSeries, OzoneProbeNm, "nm", "%",
                "Illustrative visible-band absorption envelope; not a calibrated ozone cross-section.",
                ActiveDragId, PageInput, ProbeMoved);
            (void)ConstructScalarFieldRow(
                Surface, BodyX, Y + 6.0f, BodyW, 7107u, "Ozone", "\xC3\x97", "%.2g",
                0.0f, 4.0f, Medium.OzoneStrength, ActiveDragId, PageInput, OutMutated);
            CursorY = OzoneCard.Bottom() + InspectorMetrics::SectionGap;
        }
        else if (PageIndex == 2u)
        {
            // ── TAB 3: DENSITY (Density falloff + Planet and air synced with Tab 1) ──
            const Rectangle2D DenCard { PageLeftX, CursorY, InnerWidth, 558.0f };
            ConstructSectionSurface(Surface, DenCard, "Density falloff");

            (void)ConstructScalarFieldRow(
                Surface, BodyX, DenCard.Y + 62.0f, BodyW, 7201u,
                "Rayleigh Scale H", "m", "%.0f", 2000.0f, 15000.0f,
                Medium.RayleighScaleHeightMeters, ActiveDragId, PageInput, OutMutated);

            const float MaxTopM = std::clamp(Medium.AtmosphereThicknessMeters, 10000.0f, 120000.0f);
            DensityProbeM       = std::clamp(DensityProbeM, 0.0f, MaxTopM);
            const float HRay    = std::max(200.0f, Medium.RayleighScaleHeightMeters);
            const float HMie    = std::max(50.0f,  Medium.MieScaleHeightMeters);
            const std::array<InspectorLivePlotSeries, 2u> DenSeries = {{
                { "Molecules", ColorRgba{ 157u, 189u, 214u, 255u }, [HRay](float Alt) noexcept { return std::exp(-Alt / HRay); } },
                { "Aerosols",  ColorRgba{ 210u, 184u, 141u, 255u }, [HMie](float Alt) noexcept { return std::exp(-Alt / HMie); } },
            }};
            bool ProbeMoved = false;
            const float AfterPlotY = ConstructLivePlot(
                Surface, BodyX, DenCard.Y + 134.0f, BodyW, 7202u, 0.0f, MaxTopM, 0.0f, 1.0f,
                DenSeries, DensityProbeM, "m", "",
                "Relative density exp(\xE2\x88\x92" "altitude / scale height). Both scale heights contribute.",
                ActiveDragId, PageInput, ProbeMoved);

            (void)ConstructScalarFieldRow(
                Surface, BodyX, AfterPlotY + 8.0f, BodyW, 7203u,
                "Mie Scale H", "m", "%.0f", 300.0f, 4000.0f,
                Medium.MieScaleHeightMeters, ActiveDragId, PageInput, OutMutated);
            CursorY = DenCard.Bottom() + InspectorMetrics::SectionGap;

            // Card 2: Planet and air (Atmosphere m, Planet radius km, Air Mass —)
            const Rectangle2D PlanetCardRect { PageLeftX, CursorY, InnerWidth, 256.0f };
            ConstructSectionSurface(Surface, PlanetCardRect, "Planet and air");
            float PY = PlanetCardRect.Y + 62.0f;
            PY = ConstructScalarFieldRow(
                Surface, BodyX, PY, BodyW, 7204u,
                "Atmosphere", "m", "%.0f", 10000.0f, 120000.0f,
                Medium.AtmosphereThicknessMeters, ActiveDragId, PageInput, OutMutated);

            float RadiusKm = std::clamp(Medium.PlanetRadiusMeters * 0.001f, 1000.0f, 20000.0f);
            bool  RadMoved = false;
            PY = ConstructScalarFieldRow(
                Surface, BodyX, PY, BodyW, 7205u,
                "Planet radius", "km", "%.0f", 1000.0f, 20000.0f,
                RadiusKm, ActiveDragId, PageInput, RadMoved);
            if (RadMoved)
            {
                Medium.PlanetRadiusMeters = RadiusKm * 1000.0f;
                OutMutated = true;
            }

            (void)ConstructSpecReadoutRow(Surface, BodyX, PY + 4.0f, BodyW, "Air Mass", "\xE2\x80\x94", true);
            CursorY = PlanetCardRect.Bottom() + InspectorMetrics::SectionGap;
        }
        else if (PageIndex == 3u)
        {
            // ── TAB 4: SKY COLOUR (Sky colour + Ground reflectance) ──
            const Rectangle2D ColCard { PageLeftX, CursorY, InnerWidth, 353.0f };
            ConstructSectionSurface(Surface, ColCard, "Sky colour");
            float CY = ColCard.Y + 64.0f;

            static constexpr std::array<Mathematics::LinearRGB, 4u> SkyPalette = {{
                { 1.00f, 1.00f, 1.00f },
                { 0.84f, 0.92f, 1.00f },
                { 1.00f, 0.91f, 0.80f },
                { 0.76f, 0.86f, 1.00f },
            }};
            CY = ConstructProjectZeroColourRow(Surface, BodyX, CY, BodyW, "Sky Tint", Medium.SkyTint, SkyPalette, PageInput, OutMutated);
            CY = ConstructScalarFieldRow(
                Surface, BodyX, CY + 4.0f, BodyW, 7302u,
                "Sky Brightness", "\xC3\x97", "%.2g", 0.0f, 3.0f,
                Medium.SkyBrightnessMultiplier, ActiveDragId, PageInput, OutMutated);
            CY = ConstructScalarFieldRow(
                Surface, BodyX, CY, BodyW, 7303u,
                "Horizon Glow", "\xC3\x97", "%.2g", 0.0f, 3.0f,
                Medium.LimbGlowIntensity, ActiveDragId, PageInput, OutMutated);

            // White Line with crisp vector spec-note page glyph beside label
            const float WLblY = CY;
            CY = ConstructScalarFieldRow(
                Surface, BodyX, CY, BodyW, 7304u,
                "White Line", "\xC3\x97", "%.2g", 0.0f, 3.0f,
                Instance.WhiteLineIntensity, ActiveDragId, PageInput, OutMutated);
            {
                const float WLW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.0f, "White Line");
                DrawSpecNoteGlyph(Surface, { BodyX + WLW + 5.0f, WLblY + 2.5f }, ColorRgba{ 138u, 140u, 144u, 210u });
            }
            CursorY = ColCard.Bottom() + InspectorMetrics::SectionGap;

            const Rectangle2D GndCard { PageLeftX, CursorY, InnerWidth, 200.0f };
            ConstructSectionSurface(Surface, GndCard, "Ground reflectance");
            static constexpr std::array<Mathematics::LinearRGB, 4u> GroundPalette = {{
                { 0.1912f, 0.1559f, 0.1169f }, // #796E60 default
                { 0.080f,  0.110f,  0.070f  },
                { 0.280f,  0.240f,  0.180f  },
                { 0.045f,  0.088f,  0.165f  },
            }};
            const float GY = ConstructProjectZeroColourRow(
                Surface, BodyX, GndCard.Y + 64.0f, BodyW, "Ground Albedo",
                Medium.GroundAlbedo, GroundPalette, PageInput, OutMutated);
            (void)ConstructWrappedParagraph(
                Surface, BodyX, GY + 4.0f, BodyW, 11.0f, 16.5f,
                ColorRgba{ 142u, 142u, 142u, 255u },
                "Original RGB ground albedo \xC2\xB7 applied separately, not stored in the smooth dome bake.");
            CursorY = GndCard.Bottom() + InspectorMetrics::SectionGap;
        }
        else if (PageIndex == 4u)
        {
            // ── TAB 5: VIEW (Atmosphere from space + Wind binding) ──
            CursorY += 10.0f;
            UpdateSpaceGlobeSurface(Instance);

            const Rectangle2D SpaceCard { PageLeftX, CursorY, InnerWidth, 602.0f };
            ConstructSectionSurface(Surface, SpaceCard, "Atmosphere from space");

            // Top-right circular ↗ expand button (vector strokes, zero missing glyph)
            const Point2D     PopC    { BodyX + BodyW - 14.5f, SpaceCard.Y + 32.5f };
            const Rectangle2D PopRect { PopC.X - 14.5f, PopC.Y - 14.5f, 29.0f, 29.0f };
            RegisterInteractiveRect(PopRect);
            const bool PopHov = PageInput.PrimaryPointer.Enabled && PopRect.Contains(Cur);
            Surface.FillCircle(PopC, 14.5f, PopHov ? ColorRgba{ 44u, 45u, 48u, 255u } : ColorRgba{ 34u, 34u, 34u, 255u });
            Surface.StrokeCircle(PopC, 14.5f, ColorRgba{ 255u, 255u, 255u, 22u }, 1.0f);
            Surface.StrokeLine({ PopC.X - 3.5f, PopC.Y + 3.5f }, { PopC.X + 3.5f, PopC.Y - 3.5f }, ColorRgba{ 222u, 222u, 222u, 255u }, 1.3f);
            Surface.StrokeLine({ PopC.X - 0.8f, PopC.Y - 3.5f }, { PopC.X + 3.5f, PopC.Y - 3.5f }, ColorRgba{ 222u, 222u, 222u, 255u }, 1.3f);
            Surface.StrokeLine({ PopC.X + 3.5f, PopC.Y - 3.5f }, { PopC.X + 3.5f, PopC.Y + 0.8f }, ColorRgba{ 222u, 222u, 222u, 255u }, 1.3f);

            const Rectangle2D GlobeBox { BodyX, SpaceCard.Y + 70.0f, BodyW, 143.0f };
            RegisterInteractiveRect(GlobeBox);
            if (PageInput.PrimaryPointer.Enabled && PageInput.PrimaryPointer.Pressed && GlobeBox.Contains(Cur) && ActiveDragId == 0u)
            {
                ActiveDragId       = 7400u;
                Instance.AnimateOrbit = false;
                LastOrbitDragPos   = Cur;
                OrbitStartYawDeg   = Instance.SpaceYawDeg;
                OrbitStartPitchDeg = Instance.SpacePitchDeg;
            }
            if (ActiveDragId == 7400u)
            {
                if (PageInput.PrimaryPointer.Down)
                {
                    NoteInteractiveDragActive(true);
                    Instance.SpaceYawDeg   = std::fmod(OrbitStartYawDeg + (Cur.X - LastOrbitDragPos.X) * 0.5f + 360.0f, 360.0f);
                    Instance.SpacePitchDeg = std::clamp(OrbitStartPitchDeg - (Cur.Y - LastOrbitDragPos.Y) * 0.4f, -75.0f, 75.0f);
                    UpdateSpaceGlobeSurface(Instance);
                    OutMutated = true;
                }
                else
                {
                    ActiveDragId = 0u;
                }
            }

            SpaceGlobePreview.Present(Surface, GlobeBox, 16.0f, ColorRgba{ 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Cover);
            Surface.StrokeRectangle(GlobeBox, ColorRgba{ 255u, 255u, 255u, 14u }, 16.0f, 1.0f);

            float SY = ConstructWrappedParagraph(
                Surface, BodyX, GlobeBox.Bottom() + 14.0f, BodyW, 8.2f, 11.5f,
                ColorRgba{ 167u, 185u, 164u, 255u },
                "CPU SINGLE-SCATTER STUDY \xC2\xB7 NOT NATIVE SKY RENDERING");

            const char*       AnimLabel = Instance.AnimateOrbit ? "Pause orbit" : "Animate orbit";
            const float       AnimTextW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 12.0f, AnimLabel);
            const Rectangle2D AnimPill  { BodyX, SY + 12.0f, AnimTextW + 26.0f, 29.0f };
            RegisterInteractiveRect(AnimPill);
            const bool AnimHov = PageInput.PrimaryPointer.Enabled && AnimPill.Contains(Cur);
            Surface.FillRectangle(
                AnimPill,
                Instance.AnimateOrbit ? ColorRgba{ 54u, 45u, 30u, 255u } : (AnimHov ? ColorRgba{ 42u, 42u, 44u, 255u } : ColorRgba{ 34u, 34u, 34u, 255u }),
                15.0f);
            Surface.StrokeRectangle(
                AnimPill,
                Instance.AnimateOrbit ? ColorRgba{ 204u, 156u, 74u, 180u } : ColorRgba{ 255u, 255u, 255u, 20u },
                15.0f, 1.0f);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { AnimPill.X + 13.0f, AnimPill.Y + 7.5f }, 12.0f,
                ColorRgba{ 240u, 240u, 240u, 255u }, AnimLabel);
            if (AnimHov && PageInput.PrimaryPointer.Pressed)
            {
                Instance.AnimateOrbit = !Instance.AnimateOrbit;
                OutMutated = true;
            }

            SY = AnimPill.Bottom() + 18.0f;
            SY = ConstructLabelledPillRangeSlider(
                Surface, BodyX, SY, BodyW, 7401u,
                "Observer altitude \xC2\xB7 km", "%.0f", 200.0f, 40000.0f, 1.0f,
                Instance.SpaceAltitudeKm, ActiveDragId, PageInput, OutMutated);
            SY = ConstructLabelledPillRangeSlider(
                Surface, BodyX, SY + 2.0f, BodyW, 7402u,
                "Preview sun angle \xC2\xB7 \xC2\xB0", "%.0f", -90.0f, 90.0f, 1.0f,
                Instance.SpaceSunAngleDeg, ActiveDragId, PageInput, OutMutated);
            SY = ConstructLabelledPillRangeSlider(
                Surface, BodyX, SY + 2.0f, BodyW, 7403u,
                "Limb thickness \xC2\xB7 visual \xC3\x97", "%.0f", 1.0f, 16.0f, 1.0f,
                Instance.SpaceLimbExaggeration, ActiveDragId, PageInput, OutMutated);

            (void)ConstructWrappedParagraph(
                Surface, BodyX, SY + 6.0f, BodyW, 10.2f, 15.0f,
                ColorRgba{ 138u, 138u, 138u, 255u },
                "Drag / arrow keys to orbit. Exaggerated shell thickness is a view aid, not planet scale. Procedural surface, simplified absorption and single scattering; no native bake, measured planet imagery or multiple scattering.");

            CursorY = SpaceCard.Bottom() + InspectorMetrics::SectionGap;

            // Card 2: Wind binding (Wind source dropdown)
            const Rectangle2D WindCard { PageLeftX, CursorY, InnerWidth, 132.0f };
            ConstructSectionSurface(Surface, WindCard, "Wind binding");
            static constexpr std::array<const char*, 6u> WindSources = {{
                "Global wind", "Cloud wind", "Local cloud wind", "Local fog wind", "Height fog wind", "Aerial fog wind"
            }};
            (void)ConstructSelectFieldRow(
                Surface, BodyX, WindCard.Y + 58.0f, BodyW, "Wind source",
                WindSources, Instance.WindSourceIndex, PageInput, OutMutated);
            CursorY = WindCard.Bottom() + InspectorMetrics::SectionGap;
        }
        else
        {
            // ── TAB 6: BAKING (BAKING caption + Atmosphere bake [Transmittance LUT + Sky-view map] + Baked atmosphere) ──
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Medium, { PageLeftX, CursorY + 2.0f }, 9.5f,
                ColorRgba{ 153u, 153u, 153u, 255u }, "BAKING");
            const char* RightCap = "Browser bakes \xC2\xB7 the 3D viewport uses these";
            const float RCW      = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.8f, RightCap);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { PageLeftX + InnerWidth - RCW, CursorY + 3.0f }, 8.8f,
                ColorRgba{ 129u, 128u, 123u, 255u }, RightCap);
            CursorY += 34.0f;

            // Only rasterize/upload baked LUTs when explicitly baked (0 uploads while unbaked!)
            if (Instance.TransmittanceBake.Baked)
            {
                UpdateTransmittanceSurface(Medium, Instance.TransmittanceBake.ResolutionIndex, Instance.TransmittanceBake.BakedRevision);
            }
            if (Instance.SkyViewBake.Baked)
            {
                UpdateSkyViewSurface(Medium, ActiveSolar, Instance.SkyViewBake.ResolutionIndex, Instance.SkyViewBake.BakedRevision);
            }

            static constexpr std::array<AtmoBakePresetOption, 4u> TransPresets = {{
                { "64 \xC3\x97 16",   "4 KB",    64u,  16u  },
                { "128 \xC3\x97 32",  "16 KB",   128u, 32u  },
                { "256 \xC3\x97 64",  "default", 256u, 64u  },
                { "512 \xC3\x97 128", "256 KB",  512u, 128u },
            }};
            static constexpr std::array<AtmoBakePresetOption, 4u> SkyPresets = {{
                { "256 \xC3\x97 128",  "128 KB",  256u,  128u  },
                { "512 \xC3\x97 256",  "512 KB",  512u,  256u  },
                { "1024 \xC3\x97 512", "default", 1024u, 512u  },
                { "2048 \xC3\x97 1024","8 MB",    2048u, 1024u },
            }};

            const float TopKm  = std::clamp(Medium.AtmosphereThicknessMeters * 0.001f, 10.0f, 120.0f);
            const float Slot1H = MeasureAtmosphereBakeSlotHeight(Instance.TransmittanceBake, false);
            const float Slot2H = MeasureAtmosphereBakeSlotHeight(Instance.SkyViewBake,       true);
            const float BakeCardH = 66.0f + Slot1H + 30.0f + Slot2H + 20.0f;

            const Rectangle2D BakeCard { PageLeftX, CursorY, InnerWidth, BakeCardH };
            ConstructSectionSurface(Surface, BakeCard, "Atmosphere bake");

            bool Refresh1 = false, Refresh2 = false;
            float BY = ConstructAtmosphereBakeSlot(
                Surface, BodyX, BakeCard.Y + 66.0f, BodyW,
                "Transmittance LUT", TransPresets, "RGBA8 sRGB \xC2\xB7 elevation \xC3\x97 altitude",
                false, TopKm, Instance.TransmittanceBake, TransmittanceLut, PageInput, OutMutated, Refresh1);
            if (Refresh1)
            {
                UpdateTransmittanceSurface(Medium, Instance.TransmittanceBake.ResolutionIndex, Instance.TransmittanceBake.BakedRevision);
            }

            Surface.StrokeLine({ BodyX, BY + 15.0f }, { BodyX + BodyW, BY + 15.0f }, ColorRgba{ 255u, 255u, 255u, 16u }, 1.0f);
            BY += 30.0f;

            (void)ConstructAtmosphereBakeSlot(
                Surface, BodyX, BY, BodyW,
                "Sky-view map", SkyPresets, "RGBA8 sRGB \xC2\xB7 equirectangular",
                true, TopKm, Instance.SkyViewBake, SkyViewLut, PageInput, OutMutated, Refresh2);
            if (Refresh2)
            {
                UpdateSkyViewSurface(Medium, ActiveSolar, Instance.SkyViewBake.ResolutionIndex, Instance.SkyViewBake.BakedRevision);
            }

            CursorY = BakeCard.Bottom() + InspectorMetrics::SectionGap;

            // Card 2: Baked atmosphere (empty-image + note + disabled Fetch Baked Dome + Dome Path / Sheet / Tier Samples)
            const Rectangle2D NativeDomeCard { PageLeftX, CursorY, InnerWidth, 378.0f };
            ConstructSectionSurface(Surface, NativeDomeCard, "Baked atmosphere");

            const Rectangle2D EmptyBox { BodyX, NativeDomeCard.Y + 60.0f, BodyW, 96.0f };
            Surface.FillRectangle(EmptyBox, ColorRgba{ 22u, 22u, 23u, 255u }, 14.0f);
            Surface.StrokeRectangle(EmptyBox, ColorRgba{ 255u, 255u, 255u, 12u }, 14.0f, 1.0f);
            const char* EmptyMsg = "No native dome image loaded";
            const float EMW      = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, EmptyMsg);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { EmptyBox.Center().X - EMW * 0.5f, EmptyBox.Center().Y - 5.5f }, 10.5f,
                ColorRgba{ 124u, 126u, 128u, 255u }, EmptyMsg);

            float DY = ConstructWrappedParagraph(
                Surface, BodyX, EmptyBox.Bottom() + 14.0f, BodyW, 10.5f, 15.8f,
                ColorRgba{ 142u, 142u, 142u, 255u },
                "Loading a dome image from disk needs the native engine. The browser bakes above are what the 3D viewport draws.");
            DY += 12.0f;

            bool IgnoredToggle = false;
            const float ToggleTopY = DY;
            DY = ConstructToggleFieldRow(
                Surface, BodyX, DY, BodyW, "Fetch Baked Dome", Instance.FetchBakedDome, PageInput, IgnoredToggle, true);
            {
                // Match HTML .property-row.is-disabled label readability + spec-note glyph
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { BodyX, ToggleTopY + 5.0f }, 11.0f,
                    ColorRgba{ 148u, 150u, 152u, 165u }, "Fetch Baked Dome");
                const float FLW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.0f, "Fetch Baked Dome");
                DrawSpecNoteGlyph(Surface, { BodyX + FLW + 5.0f, ToggleTopY + 6.5f }, ColorRgba{ 138u, 140u, 144u, 195u });
            }

            DY = ConstructSpecReadoutRow(Surface, BodyX, DY + 4.0f, BodyW, "Dome Path",    "\xE2\x80\x94", true);
            DY = ConstructSpecReadoutRow(Surface, BodyX, DY,        BodyW, "Sheet",        "\xE2\x80\x94", true);
            (void)ConstructSpecReadoutRow(Surface, BodyX, DY,       BodyW, "Tier Samples", "\xE2\x80\x94", true);

            CursorY = NativeDomeCard.Bottom() + InspectorMetrics::SectionGap;
        }

        return CursorY;
    });
}

} // namespace Frontier
