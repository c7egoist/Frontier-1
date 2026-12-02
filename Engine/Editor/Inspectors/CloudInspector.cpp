/*============================================================================================================================================
                                                           CLOUDINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Global Clouds Inspector (6 tabs: Overview, Coverage, Layer, Body, Wind, Quality)

#include "Engine/Editor/Inspectors/CloudInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

namespace Frontier
{

namespace
{

[[nodiscard]] uint8_t ClampByteCl(float V) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(V), 0l, 255l));
}

[[nodiscard]] float Hash2D(float X, float Y) noexcept
{
    const float D = std::sin(X * 127.1f + Y * 311.7f) * 43758.5453f;
    return D - std::floor(D);
}

[[nodiscard]] float ValueNoise2D(float X, float Y) noexcept
{
    const float IX = std::floor(X), IY = std::floor(Y);
    const float FX = X - IX,        FY = Y - IY;
    const float UX = FX * FX * (3.0f - 2.0f * FX);
    const float UY = FY * FY * (3.0f - 2.0f * FY);
    const float A  = Hash2D(IX,        IY);
    const float B  = Hash2D(IX + 1.0f, IY);
    const float C  = Hash2D(IX,        IY + 1.0f);
    const float D  = Hash2D(IX + 1.0f, IY + 1.0f);
    return A + (B - A) * UX + (C - A) * UY + (A - B - C + D) * UX * UY;
}

// Exact InspectorDepot/panels/clouds.js 3-octave value-noise cloud field
[[nodiscard]] float CloudFieldNoise(float Px, float Py, float Scale = 1.0f, float Detail = 0.55f) noexcept
{
    const float F = std::max(0.2f, Scale);
    float N = ValueNoise2D(Px * 0.028f * F, Py * 0.028f * F) * 0.55f +
              ValueNoise2D(Px * 0.067f * F + 9.0f, Py * 0.067f * F - 4.0f) * 0.30f;
    N += ValueNoise2D(Px * 0.16f * F - 3.0f, Py * 0.16f * F + 7.0f) * (0.07f + Detail * 0.08f);
    return std::clamp(N / (0.92f + Detail * 0.08f), 0.0f, 1.0f);
}

[[nodiscard]] const char* CloudCoverWord(float Coverage01) noexcept
{
    if (Coverage01 < 0.12f) return "Few";
    if (Coverage01 < 0.35f) return "Scattered";
    if (Coverage01 < 0.65f) return "Broken";
    return "Overcast";
}

[[nodiscard]] const char* CloudCoverLowerPhrase(float Coverage01) noexcept
{
    if (Coverage01 < 0.12f) return "few cloud";
    if (Coverage01 < 0.35f) return "scattered cloud";
    if (Coverage01 < 0.65f) return "broken cloud";
    return "overcast cloud";
}

static constexpr std::array<const char*, 11u> CloudTypeChoices = {{
    "Stratus",
    "Stratocumulus",
    "Cumulus",
    "Cumulonimbus",
    "Altostratus",
    "Cirrus",
    "Lenticular",
    "Mammatus",
    "Kelvin-Helmholtz",
    "Asperitas",
    "Nacreous",
}};

void ConstructCloudKpiTile(
    PixelSpace& Surface, Rectangle2D Box,
    const char* ValueText, const char* UnitText, const char* LabelText) noexcept
{
    Surface.FillRectangle(Box, ColorRgba{ 26u, 26u, 26u, 255u }, 16.0f);
    Surface.StrokeRectangle(Box, ColorRgba{ 255u, 255u, 255u, 10u }, 16.0f, 1.0f);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { Box.X + 14.0f, Box.Y + 11.0f }, 20.5f, ColorRgba{ 234u, 234u, 234u, 255u }, ValueText);
    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 20.5f, ValueText);
    if (UnitText != nullptr && UnitText[0] != '\0')
    {
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Box.X + 17.5f + VW, Box.Y + 18.5f }, 10.5f, InspectorMetrics::MutedInk, UnitText);
    }
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Box.X + 14.0f, Box.Bottom() - 17.0f }, 8.8f, InspectorMetrics::DimInk, LabelText);
}

void ConstructSunRaysBadge(PixelSpace& Surface, Rectangle2D Box) noexcept
{
    Surface.FillRectangle(Box, ColorRgba{ 42u, 48u, 36u, 255u }, 6.0f);
    const Point2D C = Box.Center();
    const ColorRgba Gold { 222u, 204u, 114u, 255u };
    Surface.StrokeCircle(C, 2.7f, Gold, 1.2f);
    for (int I = 0; I < 8; ++I)
    {
        const float A = static_cast<float>(I) * (Frontier::Constants::PiFloat * 0.25f);
        Surface.StrokeLine({ C.X + std::cos(A) * 4.2f, C.Y + std::sin(A) * 4.2f },
                           { C.X + std::cos(A) * 5.6f, C.Y + std::sin(A) * 5.6f }, Gold, 1.1f);
    }
}

void ConstructCloudOutlineBadge(PixelSpace& Surface, Rectangle2D Box) noexcept
{
    Surface.FillRectangle(Box, ColorRgba{ 36u, 44u, 42u, 255u }, 6.0f);
    const Point2D C = Box.Center();
    const ColorRgba Mint { 166u, 188u, 180u, 255u };
    Surface.StrokeCircle({ C.X - 1.5f, C.Y + 0.5f }, 2.6f, Mint, 1.15f);
    Surface.StrokeCircle({ C.X + 1.5f, C.Y - 0.8f }, 3.0f, Mint, 1.15f);
    Surface.FillRectangle({ C.X - 3.6f, C.Y + 0.8f, 7.6f, 2.6f }, ColorRgba{ 36u, 44u, 42u, 255u }, 0.0f);
    Surface.StrokeLine({ C.X - 4.0f, C.Y + 3.0f }, { C.X + 4.2f, C.Y + 3.0f }, Mint, 1.15f);
}

} // namespace

namespace CloudVisualPrimitives
{

void UpdateSwathPreview(
    InspectorPreviewSurface& Preview,
    float Coverage01, float Extinction, bool IsLocal)
{
    uint64_t Key = IsLocal ? 0xC10D10CBull : 0xC10D610Cull;
    Key = InspectorPrimitives::MixRevisionFloat(Key, Coverage01);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Extinction);

    const uint32_t W = 280u, H = 170u;
    Preview.EnsureUpdated(Key, W, H, [&](std::vector<uint8_t>& Pixels)
    {
        const float Cov    = std::clamp(Coverage01, 0.0f, 1.0f);
        const float Dens01 = std::clamp(Extinction * 0.25f, 0.0f, 1.0f);
        const float Thresh = 1.0f - Cov * 0.78f;

        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            const float V = static_cast<float>(Y) / static_cast<float>(H);
            const float Scrim = std::clamp((V - 0.64f) / 0.36f, 0.0f, 1.0f);
            for (uint32_t X = 0u; X < W; ++X)
            {
                const float U = static_cast<float>(X) / static_cast<float>(W);
                const float Diag = (U + V) * 0.5f;
                float R = 17.0f * (1.0f - Diag) + 5.0f * Diag;
                float G = 24.0f * (1.0f - Diag) + 7.0f * Diag;
                float B = 32.0f * (1.0f - Diag) + 8.0f * Diag;

                // Quantized 3x3 pixel cells matching clouds.js paintMap
                const float CellX = static_cast<float>((X / 3u) * 3u);
                const float CellY = static_cast<float>((Y / 3u) * 3u);
                const float N     = CloudFieldNoise(CellX, CellY, 1.0f, 0.55f);
                if (N > Thresh)
                {
                    const float Body  = std::clamp((N - Thresh) / std::max(0.01f, 1.0f - Thresh), 0.0f, 1.0f);
                    const float Mix   = Body * 0.55f + 0.20f;
                    const float TintR = 92.0f  + (238.0f - 92.0f)  * Mix;
                    const float TintG = 108.0f + (243.0f - 108.0f) * Mix;
                    const float TintB = 128.0f + (248.0f - 128.0f) * Mix;
                    const float Alpha = std::clamp((0.16f + Body * 0.72f) * Dens01, 0.0f, 0.92f);
                    R = R * (1.0f - Alpha) + TintR * Alpha;
                    G = G * (1.0f - Alpha) + TintG * Alpha;
                    B = B * (1.0f - Alpha) + TintB * Alpha;
                }

                // 8 x 5 swath grid lines matching clouds.js
                if ((X % 35u) == 0u || (Y % 34u) == 0u)
                {
                    R = R * 0.90f + 255.0f * 0.10f;
                    G = G * 0.90f + 255.0f * 0.10f;
                    B = B * 0.90f + 255.0f * 0.10f;
                }

                const float Keep = 1.0f - Scrim * 0.62f;
                R *= Keep; G *= Keep; B *= Keep;

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteCl(R);
                Pixels[Off + 1u] = ClampByteCl(G);
                Pixels[Off + 2u] = ClampByteCl(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

void UpdateDeckSectionPreview(
    InspectorPreviewSurface& Preview,
    float BaseMeters, float ThicknessMeters, float BottomMeters, float DomainMeters, float Extinction)
{
    uint64_t Key = 0xDEC45EC2ull;
    Key = InspectorPrimitives::MixRevisionFloat(Key, BaseMeters);
    Key = InspectorPrimitives::MixRevisionFloat(Key, ThicknessMeters);
    Key = InspectorPrimitives::MixRevisionFloat(Key, BottomMeters);
    Key = InspectorPrimitives::MixRevisionFloat(Key, DomainMeters);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Extinction);

    const uint32_t W = 230u, H = 176u;
    Preview.EnsureUpdated(Key, W, H, [&](std::vector<uint8_t>& Pixels)
    {
        const float SpanPx  = static_cast<float>(H) - 48.0f;
        const float Dens01  = std::clamp(Extinction * 0.25f, 0.0f, 1.0f);
        const float DatumPy = static_cast<float>(H) - 18.0f - ((BaseMeters - BottomMeters) / std::max(1.0f, DomainMeters)) * SpanPx;
        const float DepthPx = (ThicknessMeters / std::max(1.0f, DomainMeters)) * SpanPx;

        for (uint32_t X = 0u; X < W; ++X)
        {
            const float ColX  = static_cast<float>((X / 4u) * 4u);
            const float Tower = 0.65f + 0.30f * std::sin(ColX * 0.08f) + 0.12f * std::sin(ColX * 0.31f);
            const float TopPy = DatumPy - DepthPx * Tower;
            const float BotPy = DatumPy + 4.0f;

            for (uint32_t Y = 0u; Y < H; ++Y)
            {
                const float Yf = static_cast<float>(Y);
                float R = 6.0f, G = 7.0f, B = 8.0f;
                if (Yf >= TopPy && Yf <= BotPy && BotPy > TopPy + 0.5f)
                {
                    const float T = std::clamp((Yf - TopPy) / (BotPy - TopPy), 0.0f, 1.0f);
                    float CR = 238.0f, CG = 243.0f, CB = 248.0f, A = 0.05f;
                    if (T <= 0.35f)
                    {
                        const float K = T / 0.35f;
                        A = 0.05f + (0.75f * Dens01 - 0.05f) * K;
                    }
                    else
                    {
                        const float K = (T - 0.35f) / 0.65f;
                        CR = 238.0f + (92.0f  - 238.0f) * K;
                        CG = 243.0f + (108.0f - 243.0f) * K;
                        CB = 248.0f + (128.0f - 248.0f) * K;
                        A  = (0.75f + (0.72f - 0.75f) * K) * Dens01;
                    }
                    A = std::clamp(A, 0.0f, 0.92f);
                    R = R * (1.0f - A) + CR * A;
                    G = G * (1.0f - A) + CG * A;
                    B = B * (1.0f - A) + CB * A;
                }
                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteCl(R);
                Pixels[Off + 1u] = ClampByteCl(G);
                Pixels[Off + 2u] = ClampByteCl(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

void ConstructOverviewInstruments(
    PixelSpace& Surface, float LeftX, float& InOutCursorY, float InnerWidth,
    InspectorPreviewSurface& SwathPreview,
    float& InOutCoverage01, float& InOutExtinction, float BaseMeters, float DriftScale,
    bool IsLocal, uint32_t HeroDragId, uint32_t& InOutActiveDragId,
    const PaneInputReading& Input, bool& OutMutated) noexcept
{
    const Point2D Cursor { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    float Cov     = std::clamp(InOutCoverage01, 0.0f, 1.0f);
    float Ext     = std::clamp(InOutExtinction, 0.0f, 4.0f);
    const float Gap   = 10.0f;
    const float TileW = std::floor((InnerWidth - Gap) * 0.5f);

    // 1. TOP (.mp-duo — OrderWorldCards Rank 0): "Sun reaching datum" + "Sky cover"
    {
        const int SunDatum = std::clamp(static_cast<int>(std::lround(100.0f * std::exp(-(Ext * 0.25f) * Cov * 2.2f))), 0, 100);
        const int Oktas    = std::clamp(static_cast<int>(std::lround(Cov * 8.0f)), 0, 8);
        const float StatH  = 86.0f;
        const Rectangle2D LeftCard  { LeftX,               InOutCursorY, TileW, StatH };
        const Rectangle2D RightCard { LeftX + TileW + Gap, InOutCursorY, TileW, StatH };
        Surface.FillRectangle(LeftCard,  ColorRgba{ 26u, 26u, 26u, 255u }, 16.0f);
        Surface.FillRectangle(RightCard, ColorRgba{ 26u, 26u, 26u, 255u }, 16.0f);
        Surface.StrokeRectangle(LeftCard,  ColorRgba{ 255u, 255u, 255u, 12u }, 16.0f, 1.0f);
        Surface.StrokeRectangle(RightCard, ColorRgba{ 255u, 255u, 255u, 12u }, 16.0f, 1.0f);

        ConstructSunRaysBadge(Surface, { LeftCard.X + 12.0f, LeftCard.Y + 12.0f, 20.0f, 20.0f });
        (void)InspectorPrimitives::ConstructWrappedParagraph(Surface, LeftCard.X + 12.0f, LeftCard.Y + 38.0f, 58.0f, 10.2f, 12.6f, InspectorMetrics::MutedInk, "Sun reaching datum");
        char SunStr[16]{};
        std::snprintf(SunStr, sizeof(SunStr), "%d", SunDatum);
        const float SunW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 22.0f, SunStr);
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftCard.Right() - 22.0f - SunW, LeftCard.Bottom() - 32.0f }, 22.0f, ColorRgba{ 242u, 242u, 242u, 255u }, SunStr);
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftCard.Right() - 20.0f, LeftCard.Bottom() - 21.5f }, 10.5f, InspectorMetrics::MutedInk, "%");

        ConstructCloudOutlineBadge(Surface, { RightCard.X + 12.0f, RightCard.Y + 12.0f, 20.0f, 20.0f });
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RightCard.X + 12.0f, RightCard.Bottom() - 21.0f }, 10.2f, InspectorMetrics::MutedInk, "Sky cover");
        char OktaStr[16]{};
        std::snprintf(OktaStr, sizeof(OktaStr), "%d", Oktas);
        const float OkW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 22.0f, OktaStr);
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RightCard.Right() - 25.0f - OkW, RightCard.Bottom() - 32.0f }, 22.0f, ColorRgba{ 242u, 242u, 242u, 255u }, OktaStr);
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RightCard.Right() - 23.0f, RightCard.Bottom() - 21.5f }, 10.5f, InspectorMetrics::MutedInk, "/8");

        InOutCursorY = LeftCard.Bottom() + 12.0f;
    }

    // 2. MIDDLE (.cl-hero — OrderWorldCards Rank 1): Interactive Satellite Swath / Local Volume Schematic
    const Rectangle2D Hero { LeftX, InOutCursorY, InnerWidth, 170.0f };
    if (Hero.Contains(Cursor) && Input.PrimaryPointer.Pressed) InOutActiveDragId = HeroDragId;
    if (InOutActiveDragId == HeroDragId)
    {
        if (Input.PrimaryPointer.Down)
        {
            const float NX = std::clamp((Cursor.X - Hero.X) / Hero.Width, 0.0f, 1.0f);
            const float NY = std::clamp((Cursor.Y - Hero.Y) / Hero.Height, 0.0f, 1.0f);
            const float NextCov = std::round(NX * 100.0f) * 0.01f;
            const float NextExt = std::round((1.0f - NY) * 400.0f) * 0.01f;
            if (std::fabs(NextCov - InOutCoverage01) > 1.0e-4f || std::fabs(NextExt - InOutExtinction) > 1.0e-4f)
            {
                InOutCoverage01 = NextCov;
                InOutExtinction = NextExt;
                Cov             = NextCov;
                Ext             = NextExt;
                UpdateSwathPreview(SwathPreview, Cov, Ext, IsLocal);
                OutMutated      = true;
            }
        }
        else
        {
            InOutActiveDragId = 0u;
        }
    }

    SwathPreview.Present(Surface, Hero, InspectorMetrics::PreviewRadius, { 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Cover);
    Surface.StrokeRectangle(Hero, ColorRgba{ 255u, 255u, 255u, 18u }, InspectorMetrics::PreviewRadius, 1.0f);

    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Hero.X + 9.0f, Hero.Y + 7.0f }, 8.6f, ColorRgba{ 255u, 255u, 255u, 96u }, "N");
    const char* TopTag = IsLocal ? "LOCAL VOLUME \xC2\xB7 SCHEMATIC" : "12 km SWATH";
    const float TagW   = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.6f, TopTag);
    if (IsLocal)
    {
        Surface.FillRectangle({ Hero.Right() - TagW - 14.0f, Hero.Y + 5.0f, TagW + 8.0f, 15.0f }, ColorRgba{ 10u, 12u, 15u, 185u }, 4.0f);
    }
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Hero.Right() - TagW - 10.0f, Hero.Y + 7.0f }, 8.6f, ColorRgba{ 182u, 192u, 200u, 215u }, TopTag);

    const int   CovPct  = static_cast<int>(std::lround(Cov * 100.0f));
    const int   Oktas   = std::clamp(static_cast<int>(std::lround(Cov * 8.0f)), 0, 8);
    const float Optical = std::max(0.0f, Ext * 3.0f);

    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Hero.X + 12.0f, Hero.Bottom() - 39.0f }, 16.0f, ColorRgba{ 242u, 244u, 246u, 255u }, CloudCoverWord(Cov));
    char SubBuf[64]{};
    std::snprintf(SubBuf, sizeof(SubBuf), "%d / 8 oktas \xC2\xB7 optical depth %.1f", Oktas, Optical);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Hero.X + 12.0f, Hero.Bottom() - 18.0f }, 9.4f, ColorRgba{ 152u, 160u, 168u, 225u }, SubBuf);

    const Point2D Pin { Hero.Right() - 28.0f, Hero.Bottom() - 23.0f };
    Surface.StrokeLine(Pin, { Pin.X + 9.0f, Pin.Y - 14.0f }, ColorRgba{ 210u, 218u, 226u, 210u }, 1.2f);
    Surface.FillCircle(Pin, 2.2f, ColorRgba{ 236u, 240u, 244u, 240u });
    char BaseCap[32]{};
    std::snprintf(BaseCap, sizeof(BaseCap), "BASE %.0f M", std::round(BaseMeters));
    const float BW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.0f, BaseCap);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Hero.Right() - 10.0f - BW, Hero.Bottom() - 18.0f }, 9.0f, ColorRgba{ 176u, 184u, 192u, 225u }, BaseCap);

    InOutCursorY = Hero.Bottom() + 12.0f;

    // 3. BOTTOM (.mp-rail — OrderWorldCards Rank 2): 2x2 KPI tiles (COVERAGE, OPTICAL, BASE, DRIFT)
    const float TileH = 62.0f;
    char CovStr[16]{}, OptStr[16]{}, BaseStr[16]{}, DriftStr[16]{};
    std::snprintf(CovStr,   sizeof(CovStr),   "%d",   CovPct);
    std::snprintf(OptStr,   sizeof(OptStr),   "%.1f", Optical);
    std::snprintf(BaseStr,  sizeof(BaseStr),  "%.0f", std::round(BaseMeters));
    std::snprintf(DriftStr, sizeof(DriftStr), "%.1f", DriftScale);

    ConstructCloudKpiTile(Surface, { LeftX,               InOutCursorY, TileW, TileH }, CovStr,   "%",        "COVERAGE");
    ConstructCloudKpiTile(Surface, { LeftX + TileW + Gap, InOutCursorY, TileW, TileH }, OptStr,   "",         "OPTICAL");
    InOutCursorY += TileH + 8.0f;
    ConstructCloudKpiTile(Surface, { LeftX,               InOutCursorY, TileW, TileH }, BaseStr,  "m",        "BASE");
    ConstructCloudKpiTile(Surface, { LeftX + TileW + Gap, InOutCursorY, TileW, TileH }, DriftStr, "\xC3\x97", "DRIFT");
    InOutCursorY += TileH + 12.0f;
}

void ConstructCoverageHistogramCard(
    PixelSpace& Surface, float LeftX, float& InOutCursorY, float InnerWidth,
    float& InOutCoverage01, uint32_t HistDragId, uint32_t& InOutActiveDragId,
    const PaneInputReading& Input, bool& OutMutated) noexcept
{
    const Point2D Cursor { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    const Rectangle2D S { LeftX, InOutCursorY, InnerWidth, 250.0f };
    Surface.FillRectangle(S, ColorRgba{ 27u, 27u, 27u, 255u }, InspectorMetrics::SectionRadius);
    Surface.StrokeRectangle(S, InspectorMetrics::SectionBorder, InspectorMetrics::SectionRadius, 1.0f);

    const float AX    = LeftX + 16.0f;
    const float AW    = InnerWidth - 32.0f;
    const float HistY = S.Y + 136.0f;
    const float HistH = 88.0f;
    const Rectangle2D HistHit { AX, HistY - 6.0f, AW, HistH + 22.0f };

    if (HistHit.Contains(Cursor) && Input.PrimaryPointer.Pressed) InOutActiveDragId = HistDragId;
    if (InOutActiveDragId == HistDragId)
    {
        if (Input.PrimaryPointer.Down)
        {
            const float Next = std::clamp(std::round(((Cursor.X - AX) / AW) * 100.0f) * 0.01f, 0.0f, 1.0f);
            if (std::fabs(Next - InOutCoverage01) > 1.0e-4f)
            {
                InOutCoverage01 = Next;
                OutMutated      = true;
            }
        }
        else
        {
            InOutActiveDragId = 0u;
        }
    }

    const float Cov = std::clamp(InOutCoverage01, 0.0f, 1.0f);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { AX, S.Y + 14.0f }, 17.0f, ColorRgba{ 236u, 236u, 234u, 255u }, "Coverage");
    (void)InspectorPrimitives::ConstructWrappedParagraph(Surface, AX, S.Y + 35.0f, AW, 9.2f, 11.6f, InspectorMetrics::DimInk, "CONDENSATE THRESHOLD \xC2\xB7 CELL POPULATION");

    char PctBuf[24]{};
    std::snprintf(PctBuf, sizeof(PctBuf), "%.1f", Cov * 100.0f);
    (void)InspectorPrimitives::ConstructMetricReadout(Surface, AX, S.Y + 62.0f, PctBuf, "%", nullptr, 46.0f);

    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { AX, S.Y + 116.0f }, 9.6f, InspectorMetrics::DimInk, "SKY FRACTION");
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { AX + 86.0f, S.Y + 115.0f }, 11.4f, InspectorMetrics::MutedInk, CloudCoverLowerPhrase(Cov));

    // Exact 20-bin histogram from clouds.js paintHistogram (threshold = 1 - Cov * 0.78)
    static constexpr std::array<float, 20u> Bins = {{
        0.01f, 0.02f, 0.06f, 0.11f, 0.28f, 0.44f, 0.76f, 0.72f, 0.94f, 1.00f,
        0.92f, 0.74f, 0.50f, 0.27f, 0.11f, 0.06f, 0.02f, 0.01f, 0.005f, 0.002f
    }};
    const float Thresh  = 1.0f - Cov * 0.78f;
    const float BarGap  = 2.2f;
    const float BarW    = (AW - BarGap * 19.0f) / 20.0f;
    const float ThreshX = AX + Thresh * AW;

    for (std::size_t I = 0u; I < Bins.size(); ++I)
    {
        const float Frac = static_cast<float>(I) / 20.0f;
        const float BX   = AX + static_cast<float>(I) * (BarW + BarGap);
        const float BH   = std::max(1.5f, Bins[I] * (HistH - 12.0f));
        const bool  Cond = (Frac > Thresh);
        const ColorRgba Ink = Cond ? ColorRgba{ 238u, 243u, 248u, 184u } : ColorRgba{ 255u, 255u, 255u, 30u };
        Surface.FillRectangle({ BX, HistY + (HistH - 12.0f) - BH, BarW, BH }, Ink, 1.5f);
    }

    InspectorPrimitives::ConstructDashedSegment(
        Surface, { ThreshX, HistY - 2.0f }, { ThreshX, HistY + HistH - 12.0f },
        ColorRgba{ 255u, 255u, 255u, 230u }, 3.0f, 3.0f, 1.3f);

    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { AX, S.Bottom() - 18.0f }, 8.6f, InspectorMetrics::DimInk, "CLEAR AIR");
    const float CW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.6f, "CONDENSED");
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { AX + AW - CW, S.Bottom() - 18.0f }, 8.6f, InspectorMetrics::DimInk, "CONDENSED");

    InOutCursorY = S.Bottom() + 6.0f;
}

void ConstructDeckSectionOverlay(
    PixelSpace& Surface, Rectangle2D Box,
    InspectorPreviewSurface& DeckPreview,
    float& InOutBaseMeters, float ThicknessMeters, bool IsLocal,
    float MinBaseMeters, float MaxBaseMeters,
    uint32_t DeckDragId, uint32_t& InOutActiveDragId,
    const PaneInputReading& Input, bool& OutMutated) noexcept
{
    const float BottomM = IsLocal
        ? std::min(0.0f, std::floor((InOutBaseMeters - ThicknessMeters * 0.25f) / 100.0f) * 100.0f)
        : 0.0f;
    const float DomainM = std::max(
        400.0f,
        std::ceil(((InOutBaseMeters - BottomM + ThicknessMeters) * 1.25f) / 500.0f) * 500.0f);

    const Point2D Cursor { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    if (Box.Contains(Cursor) && Input.PrimaryPointer.Pressed) InOutActiveDragId = DeckDragId;
    if (InOutActiveDragId == DeckDragId)
    {
        if (Input.PrimaryPointer.Down)
        {
            const float Alt = ((Box.Height - 18.0f - (Cursor.Y - Box.Y)) / std::max(1.0f, Box.Height - 48.0f)) * DomainM + BottomM;
            const float Next = std::round(std::clamp(Alt, MinBaseMeters, MaxBaseMeters));
            if (std::fabs(Next - InOutBaseMeters) > 0.5f)
            {
                InOutBaseMeters = Next;
                OutMutated      = true;
            }
        }
        else
        {
            InOutActiveDragId = 0u;
        }
    }

    DeckPreview.Present(Surface, Box, 8.0f);
    Surface.StrokeRectangle(Box, ColorRgba{ 255u, 255u, 255u, 16u }, 8.0f, 1.0f);

    const float SpanPx = Box.Height - 48.0f;
    auto AltToY = [&](float AltM) noexcept -> float
    {
        return Box.Bottom() - 18.0f - ((AltM - BottomM) / std::max(1.0f, DomainM)) * SpanPx;
    };

    for (int Index = 0; Index <= 4; ++Index)
    {
        const float AltM = BottomM + (DomainM * static_cast<float>(Index)) * 0.25f;
        const float Y    = AltToY(AltM);
        Surface.StrokeLine({ Box.X, Y }, { Box.Right(), Y }, ColorRgba{ 255u, 255u, 255u, 18u }, 1.0f);
        char AltBuf[24]{};
        if (std::fabs(AltM) < 0.5f) std::snprintf(AltBuf, sizeof(AltBuf), "DATUM");
        else                        std::snprintf(AltBuf, sizeof(AltBuf), "%.0f m", std::round(AltM));
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Box.X + 6.0f, Y - 11.0f }, 8.2f, ColorRgba{ 139u, 146u, 153u, 235u }, AltBuf);
    }

    const float DatumY = std::clamp(AltToY(InOutBaseMeters), Box.Y + 14.0f, Box.Bottom() - 6.0f);
    InspectorPrimitives::ConstructDashedSegment(
        Surface, { Box.X, DatumY }, { Box.Right(), DatumY },
        ColorRgba{ 255u, 255u, 255u, 180u }, 3.0f, 3.0f, 1.2f);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { Box.X + 6.0f, Box.Y + 6.0f }, 8.2f,
        ColorRgba{ 146u, 154u, 159u, 235u }, "CLOUD DECK \xC2\xB7 VERTICAL SECTION");
}

} // namespace CloudVisualPrimitives

float CloudInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, CloudInstanceData& Instance,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 6u> Pages = {{ "Overview", "Coverage", "Layer", "Body", "Wind", "Quality" }};
    const float PageTopY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    auto& Cl = Instance.Clouds;
    Cl.CloudsEnabled = Entry.VisibilityEnabled;
    if (!ProbeInitialized)
    {
        DensityProbeAltitudeM = Cl.CloudFloorMeters + Cl.LayerThicknessMeters * 0.5f;
        ProbeInitialized      = true;
    }

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, PageTopY, InnerWidth, 6u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIdx, float PageLeftX, const PaneInputReading& PageInput) -> float
        {
            float CursorY = PageTopY;
            const float PadX  = 25.0f;
            const float BodyX = PageLeftX + PadX;
            const float BodyW = InnerWidth - PadX * 2.0f;
            const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };

            if (PageIdx == 0u)
            {
                CloudVisualPrimitives::UpdateSwathPreview(SwathPreview, Cl.CloudFraction, Cl.ExtinctionMultiplier, false);
                CloudVisualPrimitives::ConstructOverviewInstruments(
                    Surface, PageLeftX, CursorY, InnerWidth, SwathPreview,
                    Cl.CloudFraction, Cl.ExtinctionMultiplier, Cl.CloudFloorMeters, 1.0f,
                    false, 6500u, ActiveDragId, PageInput, OutMutated);

                const std::array<InspectorQuickSwitchSpec, 1u> Quick = {{
                    { "Enabled", InspectorSwitchSymbol::Cloud, Entry.VisibilityEnabled, false },
                }};
                int32_t Clicked = -1;
                CursorY = InspectorPrimitives::ConstructWorldPresenceQuickControls(
                    Surface, PageLeftX, CursorY, InnerWidth, Quick, PageInput, Clicked);
                if (Clicked == 0)
                {
                    Entry.VisibilityEnabled = !Entry.VisibilityEnabled;
                    Cl.CloudsEnabled        = Entry.VisibilityEnabled;
                    OutMutated              = true;
                }

                CursorY = InspectorPrimitives::ConstructInteractiveTagsCard(
                    Surface, PageLeftX, CursorY, InnerWidth,
                    Instance.Tags, PageInput, OutMutated);
                CursorY = InspectorPrimitives::ConstructInteractiveNotesCard(
                    Surface, PageLeftX, CursorY, InnerWidth,
                    Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return CursorY;
            }

            if (PageIdx == 1u)
            {
                CloudVisualPrimitives::ConstructCoverageHistogramCard(
                    Surface, PageLeftX, CursorY, InnerWidth,
                    Cl.CloudFraction, 6505u, ActiveDragId, PageInput, OutMutated);

                const Rectangle2D SliderCard { PageLeftX, CursorY, InnerWidth, 70.0f };
                Surface.FillRectangle(SliderCard, ColorRgba{ 27u, 27u, 27u, 255u }, InspectorMetrics::SectionRadius);
                float Pct = Cl.CloudFraction * 100.0f;
                bool PctChanged = false;
                (void)InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, PageLeftX + 16.0f, SliderCard.Y + 10.0f, InnerWidth - 32.0f, 6501u,
                    "Coverage", "%", "%.0f", 0.0f, 100.0f, Pct, ActiveDragId, PageInput, PctChanged);
                if (PctChanged)
                {
                    Cl.CloudFraction = std::clamp(Pct * 0.01f, 0.0f, 1.0f);
                    OutMutated       = true;
                }
                return SliderCard.Bottom() + InspectorMetrics::SectionGap;
            }

            if (PageIdx == 2u)
            {
                const float DomainM = std::max(400.0f, std::ceil(((Cl.CloudFloorMeters + Cl.LayerThicknessMeters) * 1.25f) / 500.0f) * 500.0f);
                CloudVisualPrimitives::UpdateDeckSectionPreview(
                    DeckPreview, Cl.CloudFloorMeters, Cl.LayerThicknessMeters, 0.0f, DomainM, Cl.ExtinctionMultiplier);

                const Rectangle2D BaseCard { PageLeftX, CursorY, InnerWidth, 438.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, BaseCard, "Cloud base");

                char BaseKm[16]{};
                std::snprintf(BaseKm, sizeof(BaseKm), "%.2f", Cl.CloudFloorMeters / 1000.0f);
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, BaseCard.Y + 65.0f, BaseKm, "km", nullptr, 36.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, BaseCard.Y + 118.0f }, 11.4f, InspectorMetrics::MutedInk, "World Z altitude \xC2\xB7 drag the base line");

                const Rectangle2D DeckBox { BodyX, BaseCard.Y + 148.0f, BodyW, 176.0f };
                CloudVisualPrimitives::ConstructDeckSectionOverlay(
                    Surface, DeckBox, DeckPreview, Cl.CloudFloorMeters, Cl.LayerThicknessMeters,
                    false, 100.0f, 12000.0f, 6506u, ActiveDragId, PageInput, OutMutated);

                (void)InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, BaseCard.Y + 345.0f, BodyW, 6502u,
                    "Base", "m", "%.0f", 100.0f, 15000.0f, Cl.CloudFloorMeters, ActiveDragId, PageInput, OutMutated);
                CursorY = BaseCard.Bottom() + InspectorMetrics::SectionGap;

                // Card 2: Layer thickness (exact CloudSection sin^2 formula & domain)
                const Rectangle2D ThickCard { PageLeftX, CursorY, InnerWidth, 584.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, ThickCard, "Layer thickness");

                char ThickKm[16]{};
                std::snprintf(ThickKm, sizeof(ThickKm), "%.2f", Cl.LayerThicknessMeters / 1000.0f);
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, ThickCard.Y + 65.0f, ThickKm, "km", nullptr, 36.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, ThickCard.Y + 118.0f }, 11.4f, InspectorMetrics::MutedInk, "Vertical development \xC2\xB7 density profile");

                const float FloorM  = Cl.CloudFloorMeters;
                const float ThickM  = std::max(1.0f, Cl.LayerThicknessMeters);
                const float MarginM = std::max(1000.0f, ThickM * 0.5f);
                const float DomMin  = FloorM - MarginM;
                const float DomMax  = FloorM + ThickM + MarginM;
                DensityProbeAltitudeM = std::clamp(DensityProbeAltitudeM, DomMin, DomMax);
                const float PeakDen = Cl.CloudsEnabled ? (Cl.ExtinctionMultiplier * Cl.CloudFraction) : 0.0f;

                const std::array<InspectorPrimitives::InspectorLivePlotSeries, 1u> Series = {{
                    {
                        "Density study",
                        ColorRgba{ 176u, 195u, 206u, 255u },
                        [FloorM, ThickM, PeakDen](float AltM) noexcept -> float
                        {
                            if (AltM < FloorM || AltM > FloorM + ThickM) return 0.0f;
                            const float S = std::sin(Frontier::Constants::PiFloat * (AltM - FloorM) / ThickM);
                            return PeakDen * S * S;
                        },
                    },
                }};
                bool ProbeMoved = false;
                (void)InspectorPrimitives::ConstructLivePlot(
                    Surface, BodyX, ThickCard.Y + 150.0f, BodyW, 6503u,
                    DomMin, DomMax, 0.0f, 4.0f, Series, DensityProbeAltitudeM,
                    "m Z", "\xC3\x97",
                    "Drag to sample an illustrative unlit vertical envelope: density \xC3\x97 coverage \xC3\x97 sine\xC2\xB2. Uses actual base/centre and thickness; not native cloud-field sampling.",
                    ActiveDragId, PageInput, ProbeMoved);

                (void)InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, ThickCard.Y + 492.0f, BodyW, 6504u,
                    "Thickness", "m", "%.0f", 100.0f, 6500.0f, Cl.LayerThicknessMeters, ActiveDragId, PageInput, OutMutated);
                return ThickCard.Bottom() + InspectorMetrics::SectionGap;
            }

            if (PageIdx == 3u)
            {
                const Rectangle2D S { PageLeftX, CursorY, InnerWidth, 525.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, S, "Cloud body");

                float FY = S.Y + 70.0f;
                FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6510u, "Density",       "x", "%.2g",  0.0f,     4.0f, Cl.ExtinctionMultiplier,     ActiveDragId, PageInput, OutMutated);
                FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6511u, "Feature Scale", "x", "%.2g",  0.2f,     3.0f, Cl.FeatureScaleMultiplier,   ActiveDragId, PageInput, OutMutated);
                FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6512u, "Anisotropy",    "",  "%.2g", -0.8f,     0.9f, Cl.ForwardScatterAnisotropy, ActiveDragId, PageInput, OutMutated);

                uint32_t CatIdx = std::min(10u, static_cast<uint32_t>(Cl.Category));
                bool CatChanged = false;
                FY = InspectorPrimitives::ConstructSelectFieldRow(
                    Surface, BodyX, FY, BodyW, "Type", CloudTypeChoices, CatIdx, PageInput, CatChanged);
                if (CatChanged)
                {
                    Cl.Category = static_cast<GeometricRaster::CloudCategoryType>(CatIdx);
                    OutMutated  = true;
                }

                FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6513u, "Anvil",   "",  "%.2g",    0.0f,     1.0f, Cl.AnvilTopSpread,    ActiveDragId, PageInput, OutMutated);
                (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6514u, "Ceiling", "m", "%.0f", 4000.0f, 22000.0f, Cl.DeckCeilingMeters, ActiveDragId, PageInput, OutMutated);
                return S.Bottom() + InspectorMetrics::SectionGap;
            }

            if (PageIdx == 4u)
            {
                const Rectangle2D S { PageLeftX, CursorY, InnerWidth, 451.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, S, "Cloud wind");

                float FY = S.Y + 70.0f;
                FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6520u, "Wind speed",   "m/s",    "%.0f",   0.0f,  40.0f, Cl.WindSpeedMetersPerSecond, ActiveDragId, PageInput, OutMutated);
                FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6521u, "Wind bearing", "deg",    "%.0f",   0.0f, 360.0f, Cl.WindBearingDegrees,       ActiveDragId, PageInput, OutMutated);
                FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6522u, "Wind shear",   "/km",    "%.2g",   0.0f,  15.0f, Cl.WindShearPerKilometer,    ActiveDragId, PageInput, OutMutated);
                FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6523u, "Wind veer",    "deg/km", "%.0f", -60.0f,  60.0f, Cl.WindVeerDegreesPerKm,     ActiveDragId, PageInput, OutMutated);
                (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6524u, "Turbulence",  "",       "%.2g",   0.0f,   1.0f, Cl.WindTurbulence,           ActiveDragId, PageInput, OutMutated);
                return S.Bottom() + InspectorMetrics::SectionGap;
            }

            // PageIdx == 5u: QUALITY + collapsible GPU cloud shadows
            const Rectangle2D S { PageLeftX, CursorY, InnerWidth, 235.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, S, "Quality");

            float StepsF = static_cast<float>(Cl.CloudMarchSteps);
            bool StepsChanged = false;
            float FY = S.Y + 70.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6530u, "March steps", "", "%.0f", 16.0f, 128.0f, StepsF, ActiveDragId, PageInput, StepsChanged);
            if (StepsChanged)
            {
                Cl.CloudMarchSteps = static_cast<uint32_t>(std::clamp(std::lround(StepsF), 16l, 128l));
                OutMutated         = true;
            }
            (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6531u, "Render scale", "x", "%.2g", 0.25f, 1.0f, Cl.CloudRenderScale, ActiveDragId, PageInput, OutMutated);
            CursorY = S.Bottom() + InspectorMetrics::SectionGap;

            const float DetH = ShadowsExpanded ? 975.0f : 78.0f;
            const Rectangle2D Det { PageLeftX, CursorY, InnerWidth, DetH };
            Surface.FillRectangle(Det, InspectorMetrics::SectionFill, InspectorMetrics::SectionRadius);
            Surface.StrokeRectangle(Det, InspectorMetrics::SectionBorder, InspectorMetrics::SectionRadius, 1.0f);

            const Rectangle2D HeaderHit { Det.X, Det.Y, Det.Width, 78.0f };
            if (HeaderHit.Contains(Cursor) && PageInput.PrimaryPointer.Pressed) ShadowsExpanded = !ShadowsExpanded;

            const float TriX = BodyX + 2.0f, TriY = Det.Y + 38.0f;
            if (ShadowsExpanded)
            {
                const std::array<Point2D, 3u> Tri = {{ { TriX, TriY - 3.0f }, { TriX + 8.0f, TriY - 3.0f }, { TriX + 4.0f, TriY + 3.0f } }};
                Surface.FillPolygon(Tri, ColorRgba{ 225u, 225u, 222u, 255u });
            }
            else
            {
                const std::array<Point2D, 3u> Tri = {{ { TriX, TriY - 4.0f }, { TriX + 6.0f, TriY }, { TriX, TriY + 4.0f } }};
                Surface.FillPolygon(Tri, ColorRgba{ 225u, 225u, 222u, 255u });
            }
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { BodyX + 14.0f, Det.Y + 31.5f }, 12.6f, ColorRgba{ 225u, 225u, 222u, 255u },
                "GPU cloud shadows \xC2\xB7 separate field");

            if (ShadowsExpanded)
            {
                float ShY = Det.Y + 76.0f;
                ShY = InspectorPrimitives::ConstructToggleFieldRow(Surface, BodyX, ShY, BodyW, "Shadow Enabled", Cl.CloudShadow.ShadowEnabled, PageInput, OutMutated);
                uint32_t ShCat = std::min(10u, static_cast<uint32_t>(Cl.CloudShadow.ShadowCategory));
                bool ShCatChanged = false;
                ShY = InspectorPrimitives::ConstructSelectFieldRow(Surface, BodyX, ShY, BodyW, "Shadow Type", CloudTypeChoices, ShCat, PageInput, ShCatChanged);
                if (ShCatChanged) { Cl.CloudShadow.ShadowCategory = static_cast<GeometricRaster::CloudCategoryType>(ShCat); OutMutated = true; }

                ShY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, ShY, BodyW, 6532u, "Shadow Coverage", "",    "%.2g", 0.0f,     1.0f, Cl.CloudShadow.ShadowFraction,          ActiveDragId, PageInput, OutMutated);
                ShY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, ShY, BodyW, 6533u, "Shadow Density",  "x",   "%.2g", 0.0f,     4.0f, Cl.CloudShadow.ShadowDensityMultiplier, ActiveDragId, PageInput, OutMutated);
                ShY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, ShY, BodyW, 6534u, "Shadow Scale",    "",    "%.2g", 0.1f,     4.0f, Cl.CloudShadow.ShadowScale,             ActiveDragId, PageInput, OutMutated);
                ShY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, ShY, BodyW, 6535u, "Shadow Anvil",    "",    "%.2g", 0.0f,     1.0f, Cl.CloudShadow.ShadowAnvil,             ActiveDragId, PageInput, OutMutated);
                ShY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, ShY, BodyW, 6536u, "Shadow Base",     "m",   "%.0f", 0.0f, 12000.0f, Cl.CloudShadow.ShadowFloorMeters,       ActiveDragId, PageInput, OutMutated);
                ShY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, ShY, BodyW, 6537u, "Shadow Thick",    "m",   "%.0f", 1.0f,  6000.0f, Cl.CloudShadow.ShadowThicknessMeters,   ActiveDragId, PageInput, OutMutated);
                ShY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, ShY, BodyW, 6538u, "Shadow Ceil",     "m",   "%.0f", 500.0f,22000.0f,Instance.ShadowCeilMeters,             ActiveDragId, PageInput, OutMutated);
                ShY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, ShY, BodyW, 6539u, "Shadow Time",     "s",   "%.2g", 0.0f,   120.0f, Instance.ShadowTimeSec,                 ActiveDragId, PageInput, OutMutated);
                ShY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, ShY, BodyW, 6540u, "Shadow Wind",     "m/s", "%.2g", 0.0f,    40.0f, Instance.ShadowWindMps,                 ActiveDragId, PageInput, OutMutated);
                ShY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, ShY, BodyW, 6541u, "Shadow Dir",      "deg", "%.0f", 0.0f,   360.0f, Instance.ShadowDirDeg,                  ActiveDragId, PageInput, OutMutated);

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, ShY + 2.0f }, 11.4f, InspectorMetrics::MutedInk, "Cloud March");
                Surface.StrokeLine({ BodyX + BodyW - 10.0f, ShY + 8.0f }, { BodyX + BodyW - 2.0f, ShY + 8.0f }, InspectorMetrics::MutedInk, 1.3f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, ShY + 28.0f }, 11.4f, InspectorMetrics::MutedInk, "Light Taps");
                Surface.StrokeLine({ BodyX + BodyW - 10.0f, ShY + 34.0f }, { BodyX + BodyW - 2.0f, ShY + 34.0f }, InspectorMetrics::MutedInk, 1.3f);
            }

            return Det.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
