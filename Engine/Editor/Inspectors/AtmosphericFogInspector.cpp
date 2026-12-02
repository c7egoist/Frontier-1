/*============================================================================================================================================
                                                       ATMOSPHERICFOGINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Atmospheric Fog Inspector (Inspectors.jsx FogOverviewStats + FogCards.jsx AerialRidges + FogSpectrum)

#include "Engine/Editor/Inspectors/AtmosphericFogInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

namespace Frontier
{

namespace
{

struct RidgeLayerSpec
{
    float DistanceMeters;
    float TopOffset;
    float Lift;
    float Seed;
};

constexpr std::array<RidgeLayerSpec, 5u> RidgeSpecs = {{
    { 2000.0f,  70.0f, 26.0f, 1.0f },
    { 1400.0f,  84.0f, 24.0f, 2.0f },
    {  900.0f,  98.0f, 22.0f, 3.0f },
    {  500.0f, 112.0f, 20.0f, 4.0f },
    {  180.0f, 128.0f, 18.0f, 5.0f },
}};

[[nodiscard]] float SampleRidgeY(const RidgeLayerSpec& Spec, float T) noexcept
{
    const float H = std::sin(T * 7.0f + Spec.Seed * 1.7f) * 0.5f
                  + std::sin(T * 17.0f + Spec.Seed * 3.1f) * 0.25f
                  + std::sin(T * 3.0f + Spec.Seed) * 0.6f;
    return Spec.TopOffset - Spec.Lift * (0.5f + 0.4f * H);
}

void FormatDistanceShort(float Meters, char* Buffer, std::size_t Capacity) noexcept
{
    if (!std::isfinite(Meters) || Meters > 1.0e8f)
    {
        std::snprintf(Buffer, Capacity, "clear");
    }
    else if (Meters >= 1000.0f)
    {
        if (Meters >= 10000.0f) std::snprintf(Buffer, Capacity, "%.0f km", Meters / 1000.0f);
        else                    std::snprintf(Buffer, Capacity, "%.1f km", Meters / 1000.0f);
    }
    else
    {
        std::snprintf(Buffer, Capacity, "%.0f m", std::round(Meters));
    }
}

[[nodiscard]] uint8_t ClampByte8(float V) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(V), 0l, 255l));
}

// Crisp vector Greek lowercase sigma (σ) so DMSans-Regular never emits a .notdef box
void DrawGreekSigma(PixelSpace& Surface, Point2D Origin, float FontSize, ColorRgba Ink) noexcept
{
    const float R  = FontSize * 0.26f;
    const float CX = Origin.X + R + 0.8f;
    const float CY = Origin.Y + FontSize * 0.64f;
    Surface.StrokeCircle({ CX, CY }, R, Ink, 1.15f);
    Surface.StrokeLine({ CX - R * 0.2f, CY - R }, { CX + R * 1.45f, CY - R }, Ink, 1.15f);
}

[[nodiscard]] float ConstructAerialOverviewStats(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    const char* VisText, const char* StartText) noexcept
{
    const float Gap   = 10.0f;
    const float TileW = (InnerWidth - Gap) * 0.5f;
    const float TileH = 66.0f;

    // Left tile: Visibility (coral-amber triangle glyph △)
    const Rectangle2D LeftBox { LeftX, TopY, TileW, TileH };
    Surface.FillRectangle(LeftBox, ColorRgba{ 26u, 27u, 28u, 255u }, 16.0f);
    Surface.StrokeRectangle(LeftBox, ColorRgba{ 255u, 255u, 255u, 14u }, 16.0f, 1.0f);
    {
        const Point2D TC { LeftBox.X + 16.5f, LeftBox.Y + 18.0f };
        const ColorRgba TriInk { 218u, 126u, 108u, 235u };
        const std::array<Point2D, 4u> Tri = {{
            { TC.X,        TC.Y - 4.8f },
            { TC.X + 4.8f, TC.Y + 4.0f },
            { TC.X - 4.8f, TC.Y + 4.0f },
            { TC.X,        TC.Y - 4.8f },
        }};
        Surface.StrokePolyline(Tri, TriInk, 1.1f, false);
    }
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftBox.X + 12.0f, LeftBox.Bottom() - 21.0f }, 10.2f,
        ColorRgba{ 138u, 142u, 146u, 255u }, "Visibility");
    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 19.5f, VisText);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Light, { LeftBox.Right() - 12.0f - VW, LeftBox.Bottom() - 27.5f }, 19.5f,
        ColorRgba{ 242u, 244u, 242u, 255u }, VisText);

    // Right tile: Start (sky-cyan concentric target glyph ◉)
    const Rectangle2D RightBox { LeftBox.Right() + Gap, TopY, TileW, TileH };
    Surface.FillRectangle(RightBox, ColorRgba{ 26u, 27u, 28u, 255u }, 16.0f);
    Surface.StrokeRectangle(RightBox, ColorRgba{ 255u, 255u, 255u, 14u }, 16.0f, 1.0f);
    {
        const Point2D CC { RightBox.X + 16.5f, RightBox.Y + 18.0f };
        Surface.StrokeCircle(CC, 4.6f, ColorRgba{ 126u, 192u, 218u, 225u }, 1.1f);
        Surface.FillCircle(CC, 2.3f, ColorRgba{ 136u, 206u, 232u, 245u });
    }
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { RightBox.X + 12.0f, RightBox.Bottom() - 21.0f }, 10.2f,
        ColorRgba{ 138u, 142u, 146u, 255u }, "Start");
    const float SW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 19.5f, StartText);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Light, { RightBox.Right() - 12.0f - SW, RightBox.Bottom() - 27.5f }, 19.5f,
        ColorRgba{ 242u, 244u, 242u, 255u }, StartText);

    float Y = LeftBox.Bottom() + 8.0f;
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX + 1.0f, Y }, 9.8f,
        ColorRgba{ 133u, 137u, 133u, 255u }, "Authored preview estimate \xC2\xB7 not native renderer telemetry.");
    return Y + 22.0f;
}

} // namespace

void AtmosphericFogInspector::UpdateRidgesSurface(const AtmosphericFogInstanceData& Instance)
{
    const auto& Fog = Instance.AerialFog;
    uint64_t Key = 0xAE41A109ull;
    Key = InspectorPrimitives::MixRevisionFloat(Key, Fog.DensityMultiplier);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Fog.MieBlend);

    const uint32_t W = 600u, H = 300u;
    InspectorGpuBakeSpec GpuSpec { InspectorGpuBakeMode::FogLayer, 4u, { Fog.DensityMultiplier * 0.4f, 1.0f, Fog.MieBlend, 0.0f } };
    RidgePreview.EnsureUpdatedGpu(Key, W, H, GpuSpec, [&](std::vector<uint8_t>& Pixels)
    {
        const float Sigma = std::max(0.0f, Fog.DensityMultiplier) * 0.001f;
        const float Blend = std::clamp(Fog.MieBlend, 0.0f, 1.0f);
        const float HazeR = 143.0f + (210.0f - 143.0f) * Blend;
        const float HazeG = 176.0f + (212.0f - 176.0f) * Blend;
        const float HazeB = 216.0f;

        auto MixC = [](float A, float B, float T) noexcept -> float { return A + (B - A) * T; };
        const float SkyTopR = MixC(40.0f, HazeR, 0.25f), SkyTopG = MixC(70.0f, HazeG, 0.25f), SkyTopB = MixC(120.0f, HazeB, 0.25f);
        const float SkyBotR = MixC(40.0f, HazeR, 0.85f), SkyBotG = MixC(70.0f, HazeG, 0.85f), SkyBotB = MixC(120.0f, HazeB, 0.85f);

        std::array<std::vector<float>, 5u> RidgeYs{};
        std::array<float, 5u> RidgeR{}, RidgeG{}, RidgeB{};
        for (std::size_t L = 0u; L < 5u; ++L)
        {
            const float TVis = std::exp(-Sigma * RidgeSpecs[L].DistanceMeters);
            const float FogT = 1.0f - TVis;
            RidgeR[L] = MixC(24.0f, HazeR, FogT);
            RidgeG[L] = MixC(30.0f, HazeG, FogT);
            RidgeB[L] = MixC(26.0f, HazeB, FogT);
            RidgeYs[L].resize(W);
            for (uint32_t X = 0u; X < W; ++X)
            {
                const float T = (static_cast<float>(X) + 0.5f) / static_cast<float>(W);
                RidgeYs[L][X] = SampleRidgeY(RidgeSpecs[L], T);
            }
        }

        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            const float V    = (static_cast<float>(Y) + 0.5f) / static_cast<float>(H);
            const float SvgY = V * 150.0f;
            const float SkyR = MixC(SkyTopR, SkyBotR, V);
            const float SkyG = MixC(SkyTopG, SkyBotG, V);
            const float SkyB = MixC(SkyTopB, SkyBotB, V);

            for (uint32_t X = 0u; X < W; ++X)
            {
                float R = SkyR, G = SkyG, B = SkyB;
                for (std::size_t L = 0u; L < 5u; ++L)
                {
                    const float Cov = std::clamp((SvgY - RidgeYs[L][X]) * 1.8f + 0.5f, 0.0f, 1.0f);
                    if (Cov > 0.0f)
                    {
                        R = R * (1.0f - Cov) + RidgeR[L] * Cov;
                        G = G * (1.0f - Cov) + RidgeG[L] * Cov;
                        B = B * (1.0f - Cov) + RidgeB[L] * Cov;
                    }
                }
                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByte8(R);
                Pixels[Off + 1u] = ClampByte8(G);
                Pixels[Off + 2u] = ClampByte8(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

float AtmosphericFogInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, AtmosphericFogInstanceData& Instance,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 2u> Pages = {{ "Overview", "Spectrum" }};
    const float PageTopY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, PageTopY, InnerWidth, 2u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIndex, float PageLeftX, const PaneInputReading& PageInput) -> float
    {
        auto& Fog = Instance.AerialFog;
        const float PadX  = 24.0f;
        const float BodyX = PageLeftX + PadX;
        const float BodyW = std::max(100.0f, InnerWidth - PadX * 2.0f);
        const float Sigma = std::max(0.0f, Fog.DensityMultiplier) * 0.001f;
        const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };
        float CursorY = PageTopY;

        if (PageIndex == 0u)
        {
            // ========================================================================================================
            // TAB 1: OVERVIEW — FogOverviewStats + Aerial perspective + Quick controls + Tags + Notes
            // ========================================================================================================
            UpdateRidgesSurface(Instance);

            const float StartM = std::max(0.0f, Fog.StartDistanceMeters);
            const float VisM   = (Sigma > 1.0e-9f) ? (3.912f / Sigma + StartM) : 1.0e9f;
            char VisOverview[32]{}, StartOverview[32]{};
            if (!std::isfinite(VisM) || VisM > 1.0e8f) std::snprintf(VisOverview, sizeof(VisOverview), "Clear");
            else if (VisM >= 1000.0f)                  std::snprintf(VisOverview, sizeof(VisOverview), "%.1f km", VisM / 1000.0f);
            else                                       std::snprintf(VisOverview, sizeof(VisOverview), "%.0f m", std::round(VisM));
            std::snprintf(StartOverview, sizeof(StartOverview), "%.0f m", std::round(StartM));

            CursorY = ConstructAerialOverviewStats(Surface, PageLeftX, CursorY, InnerWidth, VisOverview, StartOverview);

            const Rectangle2D S { PageLeftX, CursorY, InnerWidth, 535.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, S, "Aerial perspective");

            char VisStr[32]{};
            FormatDistanceShort(VisM, VisStr, sizeof(VisStr));
            std::string_view VisV(VisStr);
            const std::size_t SpPos = VisV.find(' ');
            const std::string NumOnly  = (SpPos != std::string_view::npos) ? std::string(VisV.substr(0u, SpPos)) : std::string(VisV);
            const std::string UnitOnly = (SpPos != std::string_view::npos) ? std::string(VisV.substr(SpPos + 1u)) : std::string{};
            const std::size_t DotP = NumOnly.find('.');
            if (DotP != std::string::npos)
            {
                const std::string IntP = NumOnly.substr(0u, DotP);
                const std::string FracAndUnit = NumOnly.substr(DotP) + UnitOnly;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { BodyX, S.Y + 65.0f }, 35.0f, ColorRgba{ 233u, 233u, 233u, 255u }, IntP);
                const float IW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 35.0f, IntP);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { BodyX + IW, S.Y + 65.0f }, 35.0f, ColorRgba{ 105u, 107u, 105u, 255u }, FracAndUnit);
            }
            else
            {
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { BodyX, S.Y + 65.0f }, 35.0f, ColorRgba{ 233u, 233u, 233u, 255u }, NumOnly + UnitOnly);
            }

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, S.Y + 117.0f }, 12.0f, InspectorMetrics::MutedInk, "Visibility, counting the clear air before Start");

            const Rectangle2D PlotBox { BodyX, S.Y + 147.0f, BodyW, 137.6f };
            const float SX = PlotBox.Width  / 300.0f;
            const float SY = PlotBox.Height / 186.0f;
            const Rectangle2D SceneRect { PlotBox.X, PlotBox.Y, 300.0f * SX, 150.0f * SY };
            RidgePreview.Present(Surface, SceneRect, InspectorMetrics::PreviewRadius, { 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Cover);

            for (const auto& Spec : RidgeSpecs)
            {
                char DistBuf[24]{}, LblBuf[48]{};
                FormatDistanceShort(StartM + Spec.DistanceMeters, DistBuf, sizeof(DistBuf));
                const int Pct = static_cast<int>(std::lround(std::exp(-Sigma * Spec.DistanceMeters) * 100.0f));
                std::snprintf(LblBuf, sizeof(LblBuf), "%s \xC2\xB7 %d%%", DistBuf, Pct);
                const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.2f, LblBuf);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular,
                    { SceneRect.Right() - 6.0f * SX - LW, PlotBox.Y + (Spec.TopOffset - 9.0f) * SY },
                    7.2f, ColorRgba{ 226u, 232u, 240u, 196u }, LblBuf);
            }

            const float ProbeClamped = std::clamp(ProbeDistanceMeters, 0.0f, 2000.0f);
            const float ProbePxX     = PlotBox.X + (ProbeClamped / 2000.0f) * PlotBox.Width;
            const float TrackPxY     = PlotBox.Y + 158.0f * SY;
            const Rectangle2D ProbeHit { PlotBox.X, SceneRect.Y, PlotBox.Width, PlotBox.Height };
            InspectorPrimitives::RegisterInteractiveRect(ProbeHit);
            if (ProbeHit.Contains(Cursor) && PageInput.PrimaryPointer.Pressed && ActiveDragId == 0u) ActiveDragId = 6209u;
            if (ActiveDragId == 6209u && PageInput.PrimaryPointer.Down)
            {
                const float NextProbe = std::round(std::clamp((Cursor.X - PlotBox.X) / PlotBox.Width, 0.0f, 1.0f) * 2000.0f);
                if (std::fabs(NextProbe - ProbeDistanceMeters) > 0.5f) { ProbeDistanceMeters = NextProbe; OutMutated = true; }
            }
            else if (ActiveDragId == 6209u && !PageInput.PrimaryPointer.Down)
            {
                ActiveDragId = 0u;
            }

            InspectorPrimitives::ConstructDashedSegment(Surface, { ProbePxX, SceneRect.Y }, { ProbePxX, SceneRect.Bottom() }, ColorRgba{ 255u, 255u, 255u, 140u }, 2.5f, 2.5f, 1.0f);
            Surface.StrokeLine({ PlotBox.X, TrackPxY }, { PlotBox.Right(), TrackPxY }, ColorRgba{ 58u, 58u, 58u, 255u }, 2.4f);
            Surface.StrokeLine({ PlotBox.X, TrackPxY }, { ProbePxX, TrackPxY }, ColorRgba{ 207u, 207u, 207u, 255u }, 2.4f);
            Surface.FillCircle({ ProbePxX, TrackPxY }, 4.0f, ColorRgba{ 242u, 242u, 242u, 255u });

            char StartDist[24]{}, ProbeDist[24]{}, LeftCap[64]{}, RightCap[32]{};
            FormatDistanceShort(StartM, StartDist, sizeof(StartDist));
            FormatDistanceShort(StartM + ProbeClamped, ProbeDist, sizeof(ProbeDist));
            std::snprintf(LeftCap,  sizeof(LeftCap),  "Start %s: clear air before the haze begins", StartDist);
            std::snprintf(RightCap, sizeof(RightCap), "probe %s", ProbeDist);
            const float CapY = PlotBox.Y + 173.0f * SY;
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { PlotBox.X, CapY }, 7.8f, InspectorMetrics::MutedInk, LeftCap);
            const float RW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.8f, RightCap);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { PlotBox.Right() - RW, CapY }, 7.8f, InspectorMetrics::MutedInk, RightCap);

            float FY = S.Y + 308.6f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6201u, "Density", "x", "%.2g", 0.0f, 4.0f, Fog.DensityMultiplier, ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6202u, "Start", "m", "%.0f", 0.0f, 2000.0f, Fog.StartDistanceMeters, ActiveDragId, PageInput, OutMutated);

            // 3-line survival note with crisp vector Greek sigma (σ)
            char ProbeOnly[24]{}, Line1[80]{};
            FormatDistanceShort(ProbeClamped, ProbeOnly, sizeof(ProbeOnly));
            const float SurvPct = std::exp(-Sigma * ProbeClamped) * 100.0f;
            std::snprintf(Line1, sizeof(Line1), "%.1f %% of the light survives %s of haze.", SurvPct, ProbeOnly);
            const float NoteY = S.Y + 452.0f;
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, NoteY }, 11.4f, InspectorMetrics::MutedInk, Line1);
            const char* Illus = "Illustrative ";
            const float IllW  = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.4f, Illus);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, NoteY + 16.5f }, 11.4f, InspectorMetrics::MutedInk, Illus);
            DrawGreekSigma(Surface, { BodyX + IllW + 0.5f, NoteY + 16.5f }, 11.4f, InspectorMetrics::MutedInk);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { BodyX + IllW + 9.5f, NoteY + 16.5f }, 11.4f, InspectorMetrics::MutedInk,
                " = 0.001 \xC3\x97 density / m, not a");
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { BodyX, NoteY + 33.0f }, 11.4f, InspectorMetrics::MutedInk,
                "native atmosphere march.");

            CursorY = S.Bottom() + InspectorMetrics::SectionGap;

            // .world-quick-presence: Enabled
            const std::array<InspectorQuickSwitchSpec, 1u> Quick = {{
                { "Enabled", InspectorSwitchSymbol::Fog, Entry.VisibilityEnabled, false },
            }};
            int32_t Clicked = -1;
            CursorY = InspectorPrimitives::ConstructWorldPresenceQuickControls(Surface, PageLeftX, CursorY, InnerWidth, Quick, PageInput, Clicked);
            if (Clicked == 0)
            {
                Entry.VisibilityEnabled = !Entry.VisibilityEnabled;
                Fog.Enabled             = Entry.VisibilityEnabled;
                OutMutated              = true;
            }

            CursorY = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, CursorY, InnerWidth, Instance.Tags, PageInput, OutMutated);
            CursorY = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, CursorY, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
        }
        else
        {
            // ========================================================================================================
            // TAB 2: SPECTRUM — Spectral transmission (FogSpectrum <Plot> + Mie Blend slider)
            // ========================================================================================================
            const Rectangle2D S { PageLeftX, CursorY, InnerWidth, 600.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, S, "Spectral transmission");

            char AeroBuf[16]{};
            std::snprintf(AeroBuf, sizeof(AeroBuf), "%d", static_cast<int>(std::lround(Fog.MieBlend * 100.0f)));
            (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, S.Y + 65.0f, AeroBuf, "% aerosol", nullptr, 35.0f);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { BodyX, S.Y + 117.0f }, 12.2f, InspectorMetrics::MutedInk,
                (Fog.MieBlend < 0.5f) ? "Blue, clean-air haze" : "Grey-white, dusty haze");

            const float PathM = std::max(0.0f, ProbeDistanceMeters);
            const float Mix   = std::clamp(Fog.MieBlend, 0.0f, 1.0f);
            const std::array<InspectorPrimitives::InspectorLivePlotSeries, 1u> Series = {{
                {
                    "Transmission",
                    ColorRgba{ 158u, 184u, 208u, 255u },
                    [Sigma, PathM, Mix](float LambdaNm) noexcept -> float
                    {
                        const float Ratio = 550.0f / std::max(380.0f, LambdaNm);
                        const float Ex    = (1.0f - Mix) * std::pow(Ratio, 4.0f) + Mix * std::pow(Ratio, 1.3f);
                        return 100.0f * std::exp(-Sigma * PathM * Ex);
                    },
                },
            }};

            char NoteBuf[256]{};
            std::snprintf(
                NoteBuf, sizeof(NoteBuf),
                "Drag to sample wavelength. Uses Density, Mie Blend and %.0f m of travel through the medium after Start; the disabled state remains an authored preview. At 550 nm this matches Visibility. Not native spectral rendering.",
                PathM);

            (void)InspectorPrimitives::ConstructLivePlot(
                Surface, BodyX, S.Y + 152.0f, BodyW, 6210u,
                380.0f, 780.0f, 0.0f, 100.0f, Series, SampleWavelengthNm,
                "nm", "%", NoteBuf, ActiveDragId, PageInput, OutMutated);

            (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, S.Y + 509.0f, BodyW, 6203u, "Mie Blend", "", "%.2g", 0.0f, 1.0f, Fog.MieBlend, ActiveDragId, PageInput, OutMutated);

            CursorY = S.Bottom() + InspectorMetrics::SectionGap;
        }

        return CursorY;
    });
}

} // namespace Frontier
