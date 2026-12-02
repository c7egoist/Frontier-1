/*============================================================================================================================================
                                                         LEDLIGHTINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of LED Emitter Inspector (2 tabs: Overview, Source)

#include "Engine/Editor/Inspectors/LedLightInspector.h"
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
[[nodiscard]] uint8_t ClampByteLed(float V) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(V), 0l, 255l));
}
} // namespace

void LedLightInspector::UpdatePackageSurface(const LedLightData& Instance)
{
    uint64_t Key = 0x11060002ull;
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.PackageDiameterMm);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.OpticAngleDeg);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.Dimmer);

    const uint32_t W = 524u, H = 376u;
    const float Flux = Instance.DriverWatts * Instance.EfficacyLmPerW * Instance.Dimmer;
    InspectorGpuBakeSpec GpuSpec {
        InspectorGpuBakeMode::PhotometricLightPreview, 5u,
        { Flux * 0.0008f, Instance.PackageDiameterMm, Instance.OpticAngleDeg, Instance.Dimmer },
        { 0.0f, 0.0f, 0.0f, 0.0f },
        { 1.0f, 0.92f, 0.72f, 1.0f }
    };
    PackagePreview.EnsureUpdatedGpu(Key, W, H, GpuSpec, [&](std::vector<uint8_t>& Pixels)
    {
        const float Cx    = static_cast<float>(W) * 0.5f;
        const float Cy    = static_cast<float>(H) * 0.50f;
        const float StarR = 112.0f;

        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            for (uint32_t X = 0u; X < W; ++X)
            {
                float R = 24.0f, G = 24.0f, B = 25.0f;
                const float DX  = static_cast<float>(X) - Cx;
                const float DY  = static_cast<float>(Y) - Cy;
                const float Ang = std::atan2(DY, DX);
                const float Hex = std::cos(Frontier::Constants::PiFloat / 6.0f) / std::cos(std::fmod(Ang + Frontier::Constants::PiFloat * 2.0f, Frontier::Constants::PiFloat / 3.0f) - Frontier::Constants::PiFloat / 6.0f);
                const float D   = std::hypot(DX, DY);

                if (D <= StarR * Hex)
                {
                    R = 38.0f; G = 40.0f; B = 42.0f;
                    if (std::fabs(D - StarR * Hex) < 2.0f) { R = 104.0f; G = 108.0f; B = 114.0f; }
                }
                if (std::fabs(DX) <= 58.0f && std::fabs(DY) <= 58.0f)
                {
                    R = 52.0f; G = 48.0f; B = 38.0f;
                    if (std::fabs(std::fabs(DX) - 58.0f) < 1.6f || std::fabs(std::fabs(DY) - 58.0f) < 1.6f) { R = 172.0f; G = 154.0f; B = 112.0f; }
                    for (int GY = 0; GY < 4; ++GY)
                    {
                        for (int GX = 0; GX < 4; ++GX)
                        {
                            const float CellX = -39.0f + static_cast<float>(GX) * 26.0f;
                            const float CellY = -39.0f + static_cast<float>(GY) * 26.0f;
                            if (std::fabs(DX - CellX) <= 9.0f && std::fabs(DY - CellY) <= 9.0f)
                            {
                                const float Lit = 0.35f + 0.65f * Instance.Dimmer;
                                R = 246.0f * Lit; G = 232.0f * Lit; B = 186.0f * Lit;
                            }
                        }
                    }
                }

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteLed(R);
                Pixels[Off + 1u] = ClampByteLed(G);
                Pixels[Off + 2u] = ClampByteLed(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

float LedLightInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, LedLightData& Instance,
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
            const float FluxLm = Instance.DriverWatts * Instance.EfficacyLmPerW * Instance.Dimmer;

            if (PageIdx == 0u)
            {
                UpdatePackageSurface(Instance);
                const float ImgH = LightUi::ComputeOverviewPreviewHeight(BodyW);
                const Rectangle2D Card { WideX, CursorY, WideW, LightUi::ComputeOverviewCardHeight(ImgH, 4u) };
                LightUi::ConstructDarkLuminaireCard(Surface, Card);

                WorkspaceAppearance::ConstructEnvironmentSymbolIcon(Surface, EnvironmentSymbolCategory::LedLight, { BodyX, Card.Y + 21.0f }, 20.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + 28.0f, Card.Y + 23.0f }, 16.4f, InspectorMetrics::HeadingInk, "LED emitter");

                float Y = LightUi::ConstructGiantMetric(Surface, BodyX, Card.Y + 64.0f, FluxLm, "lm", "Estimated luminous flux");
                Surface.StrokeLine({ BodyX, Y }, { BodyX + BodyW, Y }, LightUi::DividerInk, 1.0f);
                Y += 16.0f;

                char SumBuf[64]{};
                std::snprintf(SumBuf, sizeof(SumBuf), "%.0f mm package / %.0f K", Instance.PackageDiameterMm, Instance.KelvinTemperature);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, Y }, 11.8f, InspectorMetrics::MutedInk, SumBuf);
                Y += 26.0f;

                const Rectangle2D ImgBox { BodyX, Y + 8.0f, BodyW, ImgH };
                PackagePreview.Present(Surface, ImgBox, InspectorMetrics::PreviewRadius, ColorRgba{ 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Contain, LightUi::CardFill);
                char TopTag[24]{}, BotTag[32]{};
                std::snprintf(TopTag, sizeof(TopTag), "%.0f\xC2\xB0 OPTIC", Instance.OpticAngleDeg);
                const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.2f, TopTag);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ImgBox.Center().X - TW * 0.5f, ImgBox.Y + 12.0f }, 8.2f, InspectorMetrics::DimInk, TopTag);
                std::snprintf(BotTag, sizeof(BotTag), "%.0f mm PACKAGE", Instance.PackageDiameterMm);
                const float BW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.2f, BotTag);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ImgBox.Center().X - BW * 0.5f, ImgBox.Bottom() - 14.0f }, 8.2f, InspectorMetrics::DimInk, BotTag);

                char WBuf[24]{}, EffBuf[24]{};
                std::snprintf(WBuf, sizeof(WBuf), "%.3g W", Instance.DriverWatts * Instance.Dimmer);
                std::snprintf(EffBuf, sizeof(EffBuf), "%.0f lm/W", Instance.EfficacyLmPerW);
                float SY = LightUi::ConstructStudyTilesAndGroupHeading(
                    Surface, BodyX, ImgBox.Bottom() + 24.0f, BodyW,
                    "Source study \xC2\xB7 HTML authoring",
                    "Driver power", WBuf,
                    "Efficacy target", EffBuf,
                    "Driver & colour");
                SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8650u, "Driver power",       "W",    "%.3g",    0.1f,   100.0f, Instance.DriverWatts,       ActiveDragId, PageInput, OutMutated);
                SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8651u, "Efficacy target",    "lm/W", "%.0f",   10.0f,   250.0f, Instance.EfficacyLmPerW,    ActiveDragId, PageInput, OutMutated);
                SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8652u, "Dimmer",             "",     "%.2g",    0.0f,     1.0f, Instance.Dimmer,            ActiveDragId, PageInput, OutMutated);
                SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8653u, "Colour temperature", "K",    "%.0f", 1800.0f, 12000.0f, Instance.KelvinTemperature, ActiveDragId, PageInput, OutMutated);
                (void)InspectorPrimitives::ConstructColourFieldRow(Surface, BodyX, SY + 4.0f, BodyW, 8654u, "Emission tint", Instance.RadiantTint, ActiveDragId, PageInput, OutMutated);

                CursorY = Card.Bottom() + InspectorMetrics::SectionGap;
                return LightUi::ConstructOverviewBottomCards(
                    Surface, WideX, CursorY, WideW, Entry, nullptr, Instance.ShowFixture, "Draw emitter",
                    Instance.Tags, Instance.NoteCards, PageInput, OutMutated);
            }

            // TAB 2: SOURCE — Package & optic + Transform
            const Rectangle2D Card { WideX, CursorY, WideW, 438.0f };
            LightUi::ConstructDarkLuminaireCard(Surface, Card);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, Card.Y + 24.0f }, 16.4f, InspectorMetrics::HeadingInk, "Package & optic");
            const float OW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.6f, "OPTICS");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - OW, Card.Y + 28.0f }, 9.6f, InspectorMetrics::DimInk, "OPTICS");

            char DimPct[24]{};
            std::snprintf(DimPct, sizeof(DimPct), "%.0f %%", Instance.Dimmer * 100.0f);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, Card.Y + 58.0f }, 34.0f, ColorRgba{ 244u, 244u, 244u, 255u }, DimPct);
            (void)InspectorPrimitives::ConstructWrappedParagraph(
                Surface, BodyX, Card.Y + 106.0f, BodyW, 11.0f, 15.2f, InspectorMetrics::MutedInk,
                "Authored dimmer \xC2\xB7 estimated output ignores thermal losses");

            const Rectangle2D Plot { BodyX, Card.Y + 148.0f, BodyW, 88.0f };
            LightUi::ConstructMinimalOpticGrid(Surface, Plot, "0", "100%");
            const float Y0 = Plot.Bottom() - 16.0f;
            const float Y1 = Y0 - std::clamp(Instance.Dimmer, 0.0f, 1.0f) * (Plot.Height - 20.0f);
            Surface.StrokeLine({ Plot.X, Y0 }, { Plot.Right(), Y1 }, ColorRgba{ 214u, 168u, 126u, 255u }, 1.5f);

            float FY = Plot.Bottom() + 18.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 8655u, "Package diameter", "mm",       "%.0f",  2.0f, 120.0f, Instance.PackageDiameterMm, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 8656u, "Emission angle",   "\xC2\xB0", "%.0f", 10.0f, 160.0f, Instance.OpticAngleDeg,     ActiveDragId, PageInput, OutMutated);
            CursorY = Card.Bottom() + InspectorMetrics::SectionGap;
            return LightUi::ConstructTransformCard(Surface, WideX, CursorY, WideW, Entry, ActiveDragId, PageInput, OutMutated);
        });
}

} // namespace Frontier
