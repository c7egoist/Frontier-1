/*============================================================================================================================================
                                                          RAINBOWINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Rainbow Inspector (3 sliding tabs: Overview, Bow, Baking)

#include "Engine/Editor/Inspectors/RainbowInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Frontier
{

namespace
{

using namespace InspectorPrimitives;

[[nodiscard]] uint8_t ClampByteRb(float V) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(V), 0l, 255l));
}

struct RainbowColorStop
{
    float Pos; // [0..1] along radial-gradient(circle, ...) farthest-corner radius
    float R;
    float G;
    float B;
    float A;
};

} // namespace

void RainbowInspector::UpdateRainbowSurface(const RainbowInstanceData& Instance, bool Visible)
{
    const float ArcOpacity = Visible ? std::clamp(Instance.PrimaryIntensity, 0.0f, 1.0f) : 0.0f;

    uint64_t Key = 0x5A1AB0E2ull;
    Key = MixRevisionFloat(Key, ArcOpacity);
    Key = MixRevisionFloat(Key, Instance.SupernumeraryWidth);
    Key = MixRevisionFloat(Key, Instance.SecondaryIntensity);
    Key ^= Instance.AlexanderBand ? 0x1111ull : 0x2222ull;

    // Exact .rainbow-preview (232 x 210 in CSS px -> 2x crisp 464 x 420)
    // CSS:
    // .rainbow-preview { height:210px; border-radius:12px; background:linear-gradient(#3a5468, #869997); }
    // .rainbow-preview > div { bottom:-160px; left:50%; transform:translate(-50%); width:380px; height:380px;
    //   background:radial-gradient(circle, transparent 52%, #945fd555 53%, #537ad960 54%, #7daa7860 55%,
    //                              #dbd78060 56%, #e5a96866 57%, #c8786666 58%, transparent 60%); }
    const uint32_t W = 464u, H = 420u;
    RainbowPreview.EnsureUpdated(Key, W, H, [&](std::vector<uint8_t>& Pixels)
    {
        const float Scale    = 2.0f;
        const float Cx       = static_cast<float>(W) * 0.5f;
        const float Cy       = 180.0f * Scale; // 210 + 160 - 190 = 180 CSS px
        const float Farthest = std::hypot(190.0f * Scale, 190.0f * Scale); // 268.70 * 2
        const float WidthMul = std::clamp(Instance.SupernumeraryWidth, 0.25f, 3.0f);

        static constexpr std::array<RainbowColorStop, 8u> Stops = {{
            { 0.52f,   0.0f,   0.0f,   0.0f, 0.000f },
            { 0.53f, 148.0f,  95.0f, 213.0f, 0.333f }, // #945fd555
            { 0.54f,  83.0f, 122.0f, 217.0f, 0.376f }, // #537ad960
            { 0.55f, 125.0f, 170.0f, 120.0f, 0.376f }, // #7daa7860
            { 0.56f, 219.0f, 215.0f, 128.0f, 0.376f }, // #dbd78060
            { 0.57f, 229.0f, 169.0f, 104.0f, 0.400f }, // #e5a96866
            { 0.58f, 200.0f, 120.0f, 102.0f, 0.400f }, // #c8786666
            { 0.60f,   0.0f,   0.0f,   0.0f, 0.000f },
        }};

        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            const float V = static_cast<float>(Y) / static_cast<float>(H - 1u);
            // Exact linear-gradient(#3a5468, #869997) -> (58,84,104) to (134,153,151)
            const float BaseR = 58.0f  + (134.0f - 58.0f)  * V;
            const float BaseG = 84.0f  + (153.0f - 84.0f)  * V;
            const float BaseB = 104.0f + (151.0f - 104.0f) * V;

            for (uint32_t X = 0u; X < W; ++X)
            {
                float R = BaseR, G = BaseG, B = BaseB;
                if (ArcOpacity > 0.001f)
                {
                    const float Dist = std::hypot(static_cast<float>(X) - Cx, static_cast<float>(Y) - Cy);
                    const float Frac = 0.56f + ((Dist / Farthest) - 0.56f) / WidthMul;
                    if (Frac > Stops.front().Pos && Frac < Stops.back().Pos)
                    {
                        for (std::size_t I = 0u; I + 1u < Stops.size(); ++I)
                        {
                            if (Frac >= Stops[I].Pos && Frac <= Stops[I + 1u].Pos)
                            {
                                const float T  = (Frac - Stops[I].Pos) / std::max(1.0e-5f, Stops[I + 1u].Pos - Stops[I].Pos);
                                const float Sr = Stops[I].R + (Stops[I + 1u].R - Stops[I].R) * T;
                                const float Sg = Stops[I].G + (Stops[I + 1u].G - Stops[I].G) * T;
                                const float Sb = Stops[I].B + (Stops[I + 1u].B - Stops[I].B) * T;
                                const float Sa = (Stops[I].A + (Stops[I + 1u].A - Stops[I].A) * T) * ArcOpacity;
                                R = R * (1.0f - Sa) + Sr * Sa;
                                G = G * (1.0f - Sa) + Sg * Sa;
                                B = B * (1.0f - Sa) + Sb * Sa;
                                break;
                            }
                        }
                    }
                }

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteRb(R);
                Pixels[Off + 1u] = ClampByteRb(G);
                Pixels[Off + 2u] = ClampByteRb(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

float RainbowInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, RainbowInstanceData& Instance,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 3u> Pages = {{ "Overview", "Bow", "Baking" }};
    const float PageTopY = ConstructPageStrip(Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    return ConstructCarouselPages(
        Surface, LeftX, PageTopY, InnerWidth, static_cast<uint32_t>(Pages.size()),
        Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIndex, float PageLeftX, const PaneInputReading& PageInput) -> float
    {
        const float PadX    = 24.0f;
        const float BodyX   = PageLeftX + PadX;
        const float BodyW   = std::max(100.0f, InnerWidth - PadX * 2.0f);
        float       CursorY = PageTopY;

        if (PageIndex == 0u)
        {
            // TAB 1: OVERVIEW — Optical preview (h = 362), .world-quick-presence (Enabled, Alexander's Band), Tags, Notes
            UpdateRainbowSurface(Instance, Entry.VisibilityEnabled);
            const Rectangle2D PrevCard { PageLeftX, CursorY, InnerWidth, 362.0f };
            ConstructSectionSurface(Surface, PrevCard, "Optical preview");

            const Rectangle2D Box { BodyX, PrevCard.Y + 64.0f, BodyW, 210.0f };
            RainbowPreview.Present(Surface, Box, 12.0f, { 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Stretch);

            (void)ConstructWrappedParagraph(
                Surface, BodyX, Box.Bottom() + 14.0f, BodyW, 11.0f, 16.2f, ColorRgba{ 142u, 142u, 142u, 255u },
                "Liquid-water optics \xC2\xB7 illustrative HTML preview, not the spectral kernel.");

            CursorY = PrevCard.Bottom() + InspectorMetrics::SectionGap;

            const std::array<InspectorQuickSwitchSpec, 2u> Quick = {{
                { "Enabled",          InspectorSwitchSymbol::PostFx, Entry.VisibilityEnabled, false },
                { "Alexander's Band", InspectorSwitchSymbol::PostFx, Instance.AlexanderBand,  false },
            }};
            int32_t Clicked = -1;
            CursorY = ConstructWorldPresenceQuickControls(Surface, PageLeftX, CursorY, InnerWidth, Quick, PageInput, Clicked);
            if (Clicked == 0)
            {
                Entry.VisibilityEnabled = !Entry.VisibilityEnabled;
                Instance.Enabled        = Entry.VisibilityEnabled;
                OutMutated              = true;
            }
            else if (Clicked == 1)
            {
                Instance.AlexanderBand = !Instance.AlexanderBand;
                OutMutated             = true;
            }

            CursorY = ConstructInteractiveTagsCard(
                Surface, PageLeftX, CursorY, InnerWidth,
                Instance.Tags, PageInput, OutMutated);
            CursorY = ConstructInteractiveNotesCard(
                Surface, PageLeftX, CursorY, InnerWidth,
                Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
        }
        else if (PageIndex == 1u)
        {
            // TAB 2: BOW — Bow response (h = 379: Intensity, Width, Secondary, Minimum Path)
            const Rectangle2D S { PageLeftX, CursorY, InnerWidth, 379.0f };
            ConstructSectionSurface(Surface, S, "Bow response");
            float FY = S.Y + 70.0f;
            FY = ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6901u, "Intensity",    "\xC3\x97", "%.2g",  0.0f,    2.5f, Instance.PrimaryIntensity,   ActiveDragId, PageInput, OutMutated);
            FY = ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6902u, "Width",        "\xC3\x97", "%.2g",  0.25f,   3.0f, Instance.SupernumeraryWidth, ActiveDragId, PageInput, OutMutated);
            FY = ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6903u, "Secondary",    "",         "%.2g",  0.0f,    1.0f, Instance.SecondaryIntensity, ActiveDragId, PageInput, OutMutated);
            (void)ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6904u, "Minimum Path", "m",        "%.0f", 20.0f, 1500.0f, Instance.MinimumPathMeters,  ActiveDragId, PageInput, OutMutated);
            CursorY = S.Bottom() + InspectorMetrics::SectionGap;
        }
        else
        {
            // TAB 3: BAKING — Bake / image (h = 240.5, 0 GPU uploads!)
            bool BakeClicked = false, LoadClicked = false;
            CursorY = ConstructBakeImageCard(
                Surface, PageLeftX, CursorY, InnerWidth, false, "UNAVAILABLE",
                "No image source connected.",
                "Renderer / imported-image binding unavailable",
                PageInput, BakeClicked, LoadClicked);
        }

        return CursorY;
    });
}

} // namespace Frontier
