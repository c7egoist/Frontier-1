/*============================================================================================================================================
                                                         TUBELIGHTINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Tube Light Inspector (2 tabs: Overview, Source)

#include "Engine/Editor/Inspectors/TubeLightInspector.h"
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
[[nodiscard]] uint8_t ClampByteTb(float V) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(V), 0l, 255l));
}
} // namespace

void TubeLightInspector::UpdateTubeSurface(const TubeLightData& Instance)
{
    uint64_t Key = 0x11050002ull;
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.LengthMeters);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.TubeRadiusMeters);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.LuminousFlux);

    const uint32_t W = 524u, H = 376u;
    InspectorGpuBakeSpec GpuSpec {
        InspectorGpuBakeMode::PhotometricLightPreview, 4u,
        { Instance.LuminousFlux * 0.0008f, Instance.LengthMeters, Instance.TubeRadiusMeters, 0.0f },
        { 0.0f, 0.0f, 0.0f, 0.0f },
        { 0.90f, 0.94f, 1.00f, 1.0f }
    };
    TubePreview.EnsureUpdatedGpu(Key, W, H, GpuSpec, [&](std::vector<uint8_t>& Pixels)
    {
        const float Cx    = static_cast<float>(W) * 0.5f;
        const float Cy    = static_cast<float>(H) * 0.49f;
        const float HalfL = std::clamp(Instance.LengthMeters * 98.0f, 70.0f, 186.0f);
        const float RadPx = std::clamp(Instance.TubeRadiusMeters * 260.0f, 8.0f, 22.0f);

        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            for (uint32_t X = 0u; X < W; ++X)
            {
                float R = 24.0f, G = 24.0f, B = 25.0f;
                const float DX  = std::fabs(static_cast<float>(X) - Cx);
                const float DY  = std::fabs(static_cast<float>(Y) - Cy);
                const float SegX = std::max(0.0f, DX - HalfL);
                const float Dist = std::hypot(SegX, DY);
                const float Halo = std::exp(-Dist / 36.0f) * 32.0f;
                R += Halo * 0.88f; G += Halo * 0.93f; B += Halo * 1.02f;

                if (DX <= HalfL && DY <= RadPx)
                {
                    const float Cyl = std::sqrt(std::max(0.0f, 1.0f - (DY / RadPx) * (DY / RadPx)));
                    R = 132.0f + 98.0f * Cyl; G = 140.0f + 102.0f * Cyl; B = 152.0f + 102.0f * Cyl;
                }
                else if (DX > HalfL && DX <= HalfL + 16.0f && DY <= RadPx + 2.0f)
                {
                    R = 76.0f; G = 80.0f; B = 86.0f;
                    if (std::fabs(DX - (HalfL + 16.0f)) < 1.5f || std::fabs(DY - (RadPx + 2.0f)) < 1.5f) { R = 148.0f; G = 152.0f; B = 160.0f; }
                }

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteTb(R);
                Pixels[Off + 1u] = ClampByteTb(G);
                Pixels[Off + 2u] = ClampByteTb(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

float TubeLightInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, TubeLightData& Instance,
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
            const float FluxPerM = Instance.LuminousFlux / std::max(0.1f, Instance.LengthMeters);

            if (PageIdx == 0u)
            {
                UpdateTubeSurface(Instance);
                const float ImgH = LightUi::ComputeOverviewPreviewHeight(BodyW);
                const Rectangle2D Card { WideX, CursorY, WideW, LightUi::ComputeOverviewCardHeight(ImgH, 2u) };
                LightUi::ConstructDarkLuminaireCard(Surface, Card);

                WorkspaceAppearance::ConstructEnvironmentSymbolIcon(Surface, EnvironmentSymbolCategory::TubeLight, { BodyX, Card.Y + 21.0f }, 20.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + 28.0f, Card.Y + 23.0f }, 16.4f, InspectorMetrics::HeadingInk, "Linear radiance");

                float Y = LightUi::ConstructGiantMetric(Surface, BodyX, Card.Y + 64.0f, Instance.LuminousFlux, "lm", "Authored luminous flux");
                Surface.StrokeLine({ BodyX, Y }, { BodyX + BodyW, Y }, LightUi::DividerInk, 1.0f);
                Y += 16.0f;

                char SumBuf[64]{};
                std::snprintf(SumBuf, sizeof(SumBuf), "%.2g m linear emitter", Instance.LengthMeters);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, Y }, 11.8f, InspectorMetrics::MutedInk, SumBuf);
                Y += 26.0f;

                const Rectangle2D ImgBox { BodyX, Y + 8.0f, BodyW, ImgH };
                TubePreview.Present(Surface, ImgBox, InspectorMetrics::PreviewRadius, ColorRgba{ 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Contain, LightUi::CardFill);
                char RadTag[24]{};
                std::snprintf(RadTag, sizeof(RadTag), "%.0f mm RADIUS", Instance.TubeRadiusMeters * 1000.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ImgBox.X + 4.0f, ImgBox.Y + 6.0f }, 8.2f, InspectorMetrics::DimInk, RadTag);
                const char* REm = "RADIAL EMISSION";
                const float KW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.2f, REm);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ImgBox.Right() - KW - 4.0f, ImgBox.Y + 6.0f }, 8.2f, InspectorMetrics::DimInk, REm);
                char BotTag[32]{};
                std::snprintf(BotTag, sizeof(BotTag), "%.2g m LENGTH", Instance.LengthMeters);
                const float BW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.2f, BotTag);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ImgBox.Center().X - BW * 0.5f, ImgBox.Bottom() - 14.0f }, 8.2f, InspectorMetrics::DimInk, BotTag);

                char FpmBuf[32]{}, RadVal[24]{};
                LightUi::FormatWithCommas(FluxPerM, FpmBuf, sizeof(FpmBuf));
                const std::string FpmStr = std::string(FpmBuf) + " lm/m";
                std::snprintf(RadVal, sizeof(RadVal), "%.0f mm", Instance.TubeRadiusMeters * 1000.0f);
                float SY = LightUi::ConstructStudyTilesAndGroupHeading(
                    Surface, BodyX, ImgBox.Bottom() + 24.0f, BodyW,
                    "Source study \xC2\xB7 HTML authoring",
                    "Linear output", FpmStr.c_str(),
                    "Tube radius", RadVal,
                    "Source & colour");
                SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8640u, "Luminous flux",      "lm", "%.0f",    0.0f, 12000.0f, Instance.LuminousFlux,      ActiveDragId, PageInput, OutMutated);
                SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8641u, "Colour temperature", "K",  "%.0f", 1800.0f, 12000.0f, Instance.KelvinTemperature, ActiveDragId, PageInput, OutMutated);
                (void)InspectorPrimitives::ConstructColourFieldRow(Surface, BodyX, SY + 4.0f, BodyW, 8642u, "Emission tint", Instance.RadiantTint, ActiveDragId, PageInput, OutMutated);

                CursorY = Card.Bottom() + InspectorMetrics::SectionGap;
                return LightUi::ConstructOverviewBottomCards(
                    Surface, WideX, CursorY, WideW, Entry, nullptr, Instance.ShowFixture, "Draw emitter",
                    Instance.Tags, Instance.NoteCards, PageInput, OutMutated);
            }

            // TAB 2: SOURCE — Emitter dimensions + Transform
            const Rectangle2D Card { WideX, CursorY, WideW, 474.0f };
            LightUi::ConstructDarkLuminaireCard(Surface, Card);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, Card.Y + 24.0f }, 16.4f, InspectorMetrics::HeadingInk, "Emitter dimensions");
            const float OW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.6f, "OPTICS");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - OW, Card.Y + 28.0f }, 9.6f, InspectorMetrics::DimInk, "OPTICS");

            char FpmBuf[32]{};
            LightUi::FormatWithCommas(FluxPerM, FpmBuf, sizeof(FpmBuf));
            const std::string FpmStr = std::string(FpmBuf) + " lm/m";
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, Card.Y + 58.0f }, 34.0f, ColorRgba{ 244u, 244u, 244u, 255u }, FpmStr);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, Card.Y + 108.0f }, 11.0f, InspectorMetrics::MutedInk, "Authored source flux per metre");

            const Rectangle2D Plot { BodyX, Card.Y + 138.0f, BodyW, 88.0f };
            LightUi::ConstructMinimalOpticGrid(Surface, Plot, "0", "100%");
            const float FlatY = Plot.Y + (Plot.Height - 16.0f) * 0.25f;
            Surface.StrokeLine({ Plot.X, FlatY }, { Plot.Right(), FlatY }, ColorRgba{ 208u, 212u, 222u, 255u }, 1.5f);

            float FY = Plot.Bottom() + 18.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 8645u, "Length",      "m", "%.3g", 0.10f, 12.0f, Instance.LengthMeters,     ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 8646u, "Tube radius", "m", "%.2f", 0.01f,  0.5f, Instance.TubeRadiusMeters, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 8647u, "Reach",       "m", "%.0f", 1.00f, 80.0f, Instance.ReachMeters,      ActiveDragId, PageInput, OutMutated);
            CursorY = Card.Bottom() + InspectorMetrics::SectionGap;
            return LightUi::ConstructTransformCard(Surface, WideX, CursorY, WideW, Entry, ActiveDragId, PageInput, OutMutated);
        });
}

} // namespace Frontier
