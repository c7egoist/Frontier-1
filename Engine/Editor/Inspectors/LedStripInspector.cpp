/*============================================================================================================================================
                                                         LEDSTRIPINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of LED Strip Inspector (2 tabs: Overview, Source)

#include "Engine/Editor/Inspectors/LedStripInspector.h"
#include "Engine/Editor/Inspectors/LightInspectorShared.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier
{

namespace
{
[[nodiscard]] uint8_t ClampByteSt(float V) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(V), 0l, 255l));
}
} // namespace

void LedStripInspector::UpdateRibbonSurface(const LedStripData& Instance)
{
    uint64_t Key = 0x11070002ull ^ (Instance.OpalDiffuser ? 1ull : 0ull);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.DiodesPerMetre);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.Dimmer);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.LengthMeters);

    const uint32_t W = 524u, H = 376u;
    const float TotalLm = Instance.LumensPerMetre * Instance.LengthMeters * Instance.Dimmer;
    InspectorGpuBakeSpec GpuSpec {
        InspectorGpuBakeMode::PhotometricLightPreview, 6u,
        { TotalLm * 0.0005f, Instance.LengthMeters, Instance.DiodesPerMetre, Instance.OpalDiffuser ? 1.0f : 0.0f },
        { 0.0f, 0.0f, 0.0f, 0.0f },
        { 1.0f, 0.90f, 0.72f, 1.0f }
    };
    RibbonPreview.EnsureUpdatedGpu(Key, W, H, GpuSpec, [&](std::vector<uint8_t>& Pixels)
    {
        const float Cx    = static_cast<float>(W) * 0.5f;
        const float Cy    = static_cast<float>(H) * 0.49f;
        const float HalfL = 206.0f, HalfH = 26.0f;
        const int   Count = std::clamp(static_cast<int>(std::lround(Instance.DiodesPerMetre * 0.25f)), 8, 24);

        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            for (uint32_t X = 0u; X < W; ++X)
            {
                float R = 24.0f, G = 24.0f, B = 25.0f;
                const float DX = static_cast<float>(X) - Cx;
                const float DY = static_cast<float>(Y) - Cy;

                if (std::fabs(DX) <= HalfL && std::fabs(DY) <= HalfH)
                {
                    R = 46.0f; G = 46.0f; B = 48.0f;
                    if (std::fabs(std::fabs(DX) - HalfL) < 1.5f || std::fabs(std::fabs(DY) - HalfH) < 1.5f) { R = 112.0f; G = 114.0f; B = 118.0f; }
                    if (Instance.OpalDiffuser && std::fabs(DY) <= 13.0f)
                    {
                        const float Lit = 0.45f + 0.55f * Instance.Dimmer;
                        R = 232.0f * Lit; G = 224.0f * Lit; B = 202.0f * Lit;
                    }
                    else if (!Instance.OpalDiffuser)
                    {
                        const float Pitch = (HalfL * 2.0f - 32.0f) / static_cast<float>(std::max(1, Count - 1));
                        for (int I = 0; I < Count; ++I)
                        {
                            const float EX = -HalfL + 16.0f + static_cast<float>(I) * Pitch;
                            if (std::fabs(DX - EX) <= 6.5f && std::fabs(DY) <= 8.5f)
                            {
                                const float Lit = 0.40f + 0.60f * Instance.Dimmer;
                                R = 244.0f * Lit; G = 236.0f * Lit; B = 212.0f * Lit;
                            }
                        }
                    }
                }

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteSt(R);
                Pixels[Off + 1u] = ClampByteSt(G);
                Pixels[Off + 2u] = ClampByteSt(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

float LedStripInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, LedStripData& Instance,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 2u> Pages = {{ "Overview", "Source" }};
    const float PageTopY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, PageTopY, InnerWidth, 2u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIdx, float WideX, const PaneInputReading& PageInput) -> float
        {
            float CursorY = PageTopY;
            const float WideW = InnerWidth;
            const float PadX  = std::clamp(WideW * 0.065f, 14.0f, 22.0f);
            const float BodyX = WideX + PadX;
            const float BodyW = std::max(100.0f, WideW - PadX * 2.0f);

            const float TotalLm  = Instance.LumensPerMetre * Instance.LengthMeters * Instance.Dimmer;
            const float TotalW   = Instance.WattsPerMetre  * Instance.LengthMeters * Instance.Dimmer;
            const int   Emitters = static_cast<int>(std::lround(Instance.LengthMeters * Instance.DiodesPerMetre));

            if (PageIdx == 0u)
            {
                UpdateRibbonSurface(Instance);
                const float ImgH = LightUi::ComputeOverviewPreviewHeight(BodyW);
                const Rectangle2D Card { WideX, CursorY, WideW, LightUi::ComputeOverviewCardHeight(ImgH, 4u) };
                LightUi::ConstructDarkLuminaireCard(Surface, Card);

                WorkspaceAppearance::ConstructEnvironmentSymbolIcon(Surface, EnvironmentSymbolCategory::LedStrip, { BodyX, Card.Y + 21.0f }, 20.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + 28.0f, Card.Y + 23.0f }, 16.4f, InspectorMetrics::HeadingInk, "Ribbon light");

                float Y = LightUi::ConstructGiantMetric(Surface, BodyX, Card.Y + 64.0f, TotalLm, "lm", "Estimated luminous flux");
                Surface.StrokeLine({ BodyX, Y }, { BodyX + BodyW, Y }, LightUi::DividerInk, 1.0f);
                Y += 16.0f;

                char SumBuf[64]{};
                std::snprintf(SumBuf, sizeof(SumBuf), "Horizontal / %.1f m run", Instance.LengthMeters);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, Y }, 11.8f, InspectorMetrics::MutedInk, SumBuf);
                Y += 26.0f;

                const Rectangle2D ImgBox { BodyX, Y + 8.0f, BodyW, ImgH };
                RibbonPreview.Present(Surface, ImgBox, InspectorMetrics::PreviewRadius, ColorRgba{ 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Contain, LightUi::CardFill);
                char TopL[24]{};
                std::snprintf(TopL, sizeof(TopL), "%.0f V DC", Instance.SupplyVolts);
                const char* TopR = Instance.OpalDiffuser ? "OPAL DIFFUSER" : "EXPOSED PACKAGES";
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ImgBox.X + 4.0f, ImgBox.Y + 6.0f }, 8.2f, InspectorMetrics::DimInk, TopL);
                const float TRW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.2f, TopR);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ImgBox.Right() - TRW - 4.0f, ImgBox.Y + 6.0f }, 8.2f, InspectorMetrics::DimInk, TopR);
                char BotTag[48]{};
                std::snprintf(BotTag, sizeof(BotTag), "%.1f m RUN \xC2\xB7 %d EMITTERS", Instance.LengthMeters, Emitters);
                const float BW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.2f, BotTag);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ImgBox.Center().X - BW * 0.5f, ImgBox.Bottom() - 14.0f }, 8.2f, InspectorMetrics::DimInk, BotTag);

                char WBuf[24]{}, EmCount[24]{};
                std::snprintf(WBuf, sizeof(WBuf), "%.1f W", TotalW);
                std::snprintf(EmCount, sizeof(EmCount), "%d LEDs", Emitters);
                float SY = LightUi::ConstructStudyTilesAndGroupHeading(
                    Surface, BodyX, ImgBox.Bottom() + 24.0f, BodyW,
                    "Source study \xC2\xB7 HTML authoring",
                    "Connected load", WBuf,
                    "Emitter count", EmCount,
                    "Output per metre");
                SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8660u, "Flux per metre",     "lm/m", "%.0f",   10.0f,  4000.0f, Instance.LumensPerMetre,    ActiveDragId, PageInput, OutMutated);
                SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8661u, "Load per metre",     "W/m",  "%.3g",    1.0f,    50.0f, Instance.WattsPerMetre,     ActiveDragId, PageInput, OutMutated);
                SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8662u, "Dimmer",             "",     "%.2g",    0.0f,     1.0f, Instance.Dimmer,            ActiveDragId, PageInput, OutMutated);
                SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8663u, "Colour temperature", "K",    "%.0f", 1800.0f, 12000.0f, Instance.KelvinTemperature, ActiveDragId, PageInput, OutMutated);
                (void)InspectorPrimitives::ConstructColourFieldRow(Surface, BodyX, SY + 4.0f, BodyW, 8664u, "Emission tint", Instance.RadiantTint, ActiveDragId, PageInput, OutMutated);

                CursorY = Card.Bottom() + InspectorMetrics::SectionGap;
                return LightUi::ConstructOverviewBottomCards(
                    Surface, WideX, CursorY, WideW, Entry, nullptr, Instance.ShowFixture, "Draw emitter",
                    Instance.Tags, Instance.NoteCards, PageInput, OutMutated);
            }

            // TAB 2: SOURCE — Layout & segments + Transform
            const Rectangle2D Card { WideX, CursorY, WideW, 550.0f };
            LightUi::ConstructDarkLuminaireCard(Surface, Card);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, Card.Y + 24.0f }, 16.4f, InspectorMetrics::HeadingInk, "Layout & segments");
            const float OW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.6f, "OPTICS");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - OW, Card.Y + 28.0f }, 9.6f, InspectorMetrics::DimInk, "OPTICS");

            const float Amps = TotalW / std::max(1.0f, Instance.SupplyVolts);
            char AmpBuf[24]{};
            std::snprintf(AmpBuf, sizeof(AmpBuf), "%.2f A", Amps);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, Card.Y + 58.0f }, 34.0f, ColorRgba{ 244u, 244u, 244u, 255u }, AmpBuf);
            (void)InspectorPrimitives::ConstructWrappedParagraph(
                Surface, BodyX, Card.Y + 106.0f, BodyW, 11.0f, 15.2f, InspectorMetrics::MutedInk,
                "Connected watts \xC3\xB7 supply volts \xC2\xB7 ideal full-load current");

            char RAxis[24]{};
            std::snprintf(RAxis, sizeof(RAxis), "%.1f m", Instance.LengthMeters);
            const Rectangle2D Plot { BodyX, Card.Y + 148.0f, BodyW, 88.0f };
            LightUi::ConstructMinimalOpticGrid(Surface, Plot, "0", RAxis);
            const float Y0 = Plot.Bottom() - 16.0f;
            const float Y1 = Y0 - std::clamp(Instance.Dimmer, 0.0f, 1.0f) * (Plot.Height - 20.0f) * 0.76f;
            Surface.StrokeLine({ Plot.X, Y0 }, { Plot.Right(), Y1 }, ColorRgba{ 214u, 168u, 126u, 255u }, 1.5f);

            float FY = Plot.Bottom() + 18.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 8665u, "Strip length",    "m",  "%.3g",  0.1f,  30.0f, Instance.LengthMeters,   ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 8666u, "Emitter density", "/m", "%.0f", 15.0f, 240.0f, Instance.DiodesPerMetre, ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 8667u, "Supply voltage",  "V",  "%.0f",  5.0f,  48.0f, Instance.SupplyVolts,    ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructToggleFieldRow(Surface, BodyX, FY + 4.0f, BodyW, "Opal diffuser", Instance.OpalDiffuser, PageInput, OutMutated);
            CursorY = Card.Bottom() + InspectorMetrics::SectionGap;
            return LightUi::ConstructTransformCard(Surface, WideX, CursorY, WideW, Entry, ActiveDragId, PageInput, OutMutated);
        });
}

} // namespace Frontier
