/*============================================================================================================================================
                                                        POSTPROCESSINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Post Process Inspector matching ?inspect=post (tab-1-overview-full.png)

#include "Engine/Editor/Inspectors/PostProcessInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

namespace Frontier
{

namespace
{

enum class PostEffectIconKind : uint8_t
{
    LensFlare           = 0u,
    MotionBlur          = 1u,
    HeatShimmer         = 2u,
    Glitch              = 3u,
    ChromaticAberration = 4u,
    FilmGrain           = 5u,
    LensDistortion      = 6u,
    Scanlines           = 7u,
    Sharpen             = 8u,
};

struct PostEffectComponentSpec
{
    PostEffectIconKind Icon;
    const char*        Name;
    const char*        Description;
    const char*        DomainNeedle;
    const char*        CanonicalDomainTag;
};

constexpr std::array<PostEffectComponentSpec, 9u> kPostEffectComponents = {{
    { PostEffectIconKind::LensFlare,           "Lens Flare",           "Camera optical effect \xC2\xB7 sun-driven",               "flare",        "env:lens-flare"           },
    { PostEffectIconKind::MotionBlur,          "Motion Blur",          "Shutter-based blur \xC2\xB7 camera and object motion",    "motion-blur",  "env:motion-blur"          },
    { PostEffectIconKind::HeatShimmer,         "Heat Shimmer",         "Rising-air refraction near hot ground",                   "heat-shimmer", "env:heat-shimmer"         },
    { PostEffectIconKind::Glitch,              "Glitch",               "Digital signal break-up \xC2\xB7 blocks and RGB split",   "glitch",       "env:glitch"               },
    { PostEffectIconKind::ChromaticAberration, "Chromatic Aberration", "Colour fringing towards the frame edge",                  "chromatic",    "env:chromatic-aberration" },
    { PostEffectIconKind::FilmGrain,           "Film Grain",           "Luminance-weighted photographic grain",                   "grain",        "env:film-grain"           },
    { PostEffectIconKind::LensDistortion,      "Lens Distortion",      "Barrel / pincushion warp",                                "distortion",   "env:lens-distortion"      },
    { PostEffectIconKind::Scanlines,           "Scanlines",            "CRT lines, tube curvature and phosphor mask",             "scanlines",    "env:scanlines"            },
    { PostEffectIconKind::Sharpen,             "Sharpen",              "Unsharp-mask edge contrast",                              "sharpen",      "env:sharpen"              },
}};

[[nodiscard]] bool MatchCaseFoldSubstr(std::string_view Haystack, std::string_view Needle) noexcept
{
    if (Needle.empty() || Haystack.size() < Needle.size()) return false;
    for (std::size_t I = 0u; I + Needle.size() <= Haystack.size(); ++I)
    {
        bool Ok = true;
        for (std::size_t J = 0u; J < Needle.size(); ++J)
        {
            const unsigned char A = static_cast<unsigned char>(Haystack[I + J]);
            const unsigned char B = static_cast<unsigned char>(Needle[J]);
            if (std::tolower(A) != std::tolower(B)) { Ok = false; break; }
        }
        if (Ok) return true;
    }
    return false;
}

void DrawPostEffectIcon(PixelSpace& Surface, PostEffectIconKind Kind, Point2D Center) noexcept
{
    switch (Kind)
    {
        case PostEffectIconKind::LensFlare:
        {
            // Diagonal coated optical flare icon matching Project Zero
            const Point2D SunP { Center.X - 4.5f, Center.Y - 4.5f };
            Surface.StrokeLine({ SunP.X - 4.5f, SunP.Y }, { SunP.X + 4.5f, SunP.Y }, ColorRgba{ 246u, 206u, 134u, 220u }, 1.1f);
            Surface.StrokeLine({ SunP.X, SunP.Y - 4.5f }, { SunP.X, SunP.Y + 4.5f }, ColorRgba{ 246u, 206u, 134u, 220u }, 1.1f);
            Surface.FillCircle(SunP, 2.2f, ColorRgba{ 255u, 232u, 178u, 255u });
            Surface.StrokeCircle({ Center.X + 0.5f, Center.Y + 0.5f }, 3.2f, ColorRgba{ 132u, 198u, 154u, 165u }, 1.1f);
            Surface.StrokeCircle({ Center.X + 5.0f, Center.Y + 5.0f }, 4.2f, ColorRgba{ 196u, 146u, 186u, 165u }, 1.1f);
            break;
        }
        case PostEffectIconKind::MotionBlur:
        {
            // Amber motion-trail comet sphere
            Surface.FillRectangle({ Center.X - 9.5f, Center.Y - 4.0f, 12.0f, 8.0f }, ColorRgba{ 238u, 142u, 52u, 95u }, 4.0f);
            Surface.FillRectangle({ Center.X - 6.0f, Center.Y - 4.5f,  9.5f, 9.0f }, ColorRgba{ 246u, 164u, 68u, 175u }, 4.5f);
            Surface.FillCircle({ Center.X + 3.2f, Center.Y }, 4.8f, ColorRgba{ 252u, 236u, 212u, 255u });
            break;
        }
        case PostEffectIconKind::HeatShimmer:
        {
            // Rising orange thermal wave columns above warm ground bar
            Surface.StrokeLine({ Center.X - 8.0f, Center.Y + 7.5f }, { Center.X + 8.0f, Center.Y + 7.5f }, ColorRgba{ 216u, 112u, 58u, 220u }, 1.6f);
            for (int Col = -1; Col <= 1; ++Col)
            {
                const float X0 = Center.X + static_cast<float>(Col) * 5.0f;
                const std::array<Point2D, 5u> Wave = {{
                    { X0 - 1.0f, Center.Y + 5.0f },
                    { X0 + 1.4f, Center.Y + 1.5f },
                    { X0 - 1.4f, Center.Y - 2.0f },
                    { X0 + 1.2f, Center.Y - 5.2f },
                    { X0 - 0.5f, Center.Y - 8.0f },
                }};
                Surface.StrokePolyline(Wave, ColorRgba{ 242u, 146u, 78u, 235u }, 1.5f, false);
            }
            break;
        }
        case PostEffectIconKind::Glitch:
        {
            // Offset cyan / magenta / white digital signal bars
            Surface.FillRectangle({ Center.X - 7.5f, Center.Y - 7.5f, 13.0f, 3.8f }, ColorRgba{ 76u,  208u, 246u, 245u }, 1.2f);
            Surface.FillRectangle({ Center.X - 5.0f, Center.Y - 2.2f, 13.5f, 3.8f }, ColorRgba{ 236u, 88u,  176u, 245u }, 1.2f);
            Surface.FillRectangle({ Center.X - 8.5f, Center.Y + 3.2f, 10.5f, 3.8f }, ColorRgba{ 242u, 244u, 248u, 245u }, 1.2f);
            Surface.FillRectangle({ Center.X + 4.0f, Center.Y + 3.2f,  4.5f, 3.8f }, ColorRgba{ 76u,  208u, 246u, 235u }, 1.2f);
            break;
        }
        case PostEffectIconKind::ChromaticAberration:
        {
            // Overlapping RGB spectral circles
            Surface.FillCircle({ Center.X - 2.4f, Center.Y - 1.4f }, 5.2f, ColorRgba{ 244u, 86u,  92u,  195u });
            Surface.FillCircle({ Center.X + 2.4f, Center.Y - 1.4f }, 5.2f, ColorRgba{ 78u,  216u, 132u, 195u });
            Surface.FillCircle({ Center.X,        Center.Y + 2.4f }, 5.2f, ColorRgba{ 84u,  152u, 252u, 205u });
            Surface.FillCircle(Center, 2.4f, ColorRgba{ 242u, 246u, 255u, 225u });
            break;
        }
        case PostEffectIconKind::FilmGrain:
        {
            // Rounded photographic grain tile with stochastic silver-halide stipple
            const Rectangle2D Tile { Center.X - 7.5f, Center.Y - 7.5f, 15.0f, 15.0f };
            Surface.FillRectangle(Tile, ColorRgba{ 98u, 102u, 110u, 235u }, 3.5f);
            Surface.StrokeRectangle(Tile, ColorRgba{ 186u, 190u, 198u, 180u }, 3.5f, 1.0f);
            static constexpr std::array<std::pair<float, float>, 9u> Dots = {{
                { -4.2f, -4.0f }, {  0.5f, -4.5f }, { 4.2f, -3.2f },
                { -3.0f,  0.2f }, {  1.8f, -0.4f }, { 4.5f,  1.8f },
                { -4.4f,  4.2f }, { -0.4f,  4.0f }, { 3.2f,  4.6f },
            }};
            for (std::size_t I = 0u; I < Dots.size(); ++I)
            {
                Surface.FillCircle({ Center.X + Dots[I].first, Center.Y + Dots[I].second },
                    (I % 2u == 0u) ? 1.15f : 0.85f,
                    (I % 3u == 0u) ? ColorRgba{ 242u, 244u, 248u, 240u } : ColorRgba{ 42u, 44u, 48u, 230u });
            }
            break;
        }
        case PostEffectIconKind::LensDistortion:
        {
            // Blue barrel-warped globe grid
            Surface.FillCircle(Center, 7.8f, ColorRgba{ 62u, 134u, 236u, 215u });
            Surface.StrokeCircle(Center, 7.8f, ColorRgba{ 168u, 212u, 255u, 235u }, 1.1f);
            Surface.StrokeLine({ Center.X - 7.4f, Center.Y }, { Center.X + 7.4f, Center.Y }, ColorRgba{ 232u, 244u, 255u, 200u }, 1.0f);
            Surface.StrokeLine({ Center.X, Center.Y - 7.4f }, { Center.X, Center.Y + 7.4f }, ColorRgba{ 232u, 244u, 255u, 200u }, 1.0f);
            Surface.StrokeCircle(Center, 4.4f, ColorRgba{ 232u, 244u, 255u, 165u }, 1.0f);
            break;
        }
        case PostEffectIconKind::Scanlines:
        {
            // Emerald CRT monitor with phosphor scanlines
            const Rectangle2D Crt { Center.X - 8.0f, Center.Y - 6.5f, 16.0f, 11.5f };
            Surface.FillRectangle(Crt, ColorRgba{ 46u, 178u, 122u, 225u }, 3.0f);
            Surface.StrokeRectangle(Crt, ColorRgba{ 142u, 238u, 192u, 220u }, 3.0f, 1.0f);
            for (int Line = -1; Line <= 1; ++Line)
            {
                const float LY = Crt.Center().Y + static_cast<float>(Line) * 2.8f;
                Surface.StrokeLine({ Crt.X + 2.5f, LY }, { Crt.Right() - 2.5f, LY }, ColorRgba{ 18u, 72u, 48u, 195u }, 1.0f);
            }
            Surface.FillRectangle({ Center.X - 3.5f, Crt.Bottom() + 1.5f, 7.0f, 1.8f }, ColorRgba{ 126u, 142u, 136u, 210u }, 0.9f);
            break;
        }
        case PostEffectIconKind::Sharpen:
        {
            // Faceted ice-cyan crystal diamond + sparkle
            const std::array<Point2D, 4u> Gem = {{
                { Center.X - 1.0f, Center.Y - 7.8f },
                { Center.X + 5.6f, Center.Y - 0.5f },
                { Center.X - 1.0f, Center.Y + 7.8f },
                { Center.X - 7.4f, Center.Y - 0.5f },
            }};
            Surface.FillPolygon(Gem, ColorRgba{ 148u, 218u, 252u, 235u });
            const std::array<Point2D, 3u> Highlight = {{
                { Center.X - 1.0f, Center.Y - 7.8f },
                { Center.X + 5.6f, Center.Y - 0.5f },
                { Center.X - 1.0f, Center.Y - 0.5f },
            }};
            Surface.FillPolygon(Highlight, ColorRgba{ 226u, 246u, 255u, 245u });
            const Point2D Sp { Center.X + 5.8f, Center.Y - 5.8f };
            Surface.StrokeLine({ Sp.X - 2.4f, Sp.Y }, { Sp.X + 2.4f, Sp.Y }, ColorRgba{ 245u, 250u, 255u, 235u }, 1.1f);
            Surface.StrokeLine({ Sp.X, Sp.Y - 2.4f }, { Sp.X, Sp.Y + 2.4f }, ColorRgba{ 245u, 250u, 255u, 235u }, 1.1f);
            break;
        }
    }
}

} // namespace

float PostProcessInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, PostProcessInstanceData& Instance,
    OutlinerPanel& Outliner, ViewportDisplaySettings* DisplaySettings,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 1u> Pages = {{ "Overview" }};
    const float CursorY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    const float FinalY = InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, CursorY, InnerWidth, 1u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t /*PageIndex*/, float PageLeftX, const PaneInputReading& PageInput) -> float
        {
            float Y = CursorY;
            const float PadX  = InspectorMetrics::SectionPadX;
            const float BodyX = PageLeftX + PadX;
            const float BodyW = std::max(100.0f, InnerWidth - PadX * 2.0f);
            const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };

            // Top .post-intro caption ("Shared camera post-processing controls · browser authoring preview")
            Y = InspectorPrimitives::ConstructWrappedParagraph(
                Surface, PageLeftX, Y + 4.0f, InnerWidth, 11.0f, 15.5f, InspectorMetrics::MutedInk,
                "Shared camera post-processing controls \xC2\xB7 browser authoring preview");
            Y += 10.0f;

            // 1. Exposure card (h = 163)
            const Rectangle2D ExpCard { PageLeftX, Y, InnerWidth, 163.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, ExpCard, "Exposure");
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, ExpCard.Y + 68.0f, BodyW, 8101u,
                "EV Compensation", "EV", "%.2g", -4.0f, 4.0f, Instance.ExposureEv, ActiveDragId, PageInput, OutMutated);
            Y = ExpCard.Bottom() + InspectorMetrics::SectionGap;

            // 2. Tone mapping card (h = 235)
            const Rectangle2D ToneCard { PageLeftX, Y, InnerWidth, 235.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, ToneCard, "Tone mapping");
            float TY = ToneCard.Y + 68.0f;
            TY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, TY, BodyW, 8102u,
                "Saturation", "\xC3\x97", "%.2g", 0.0f, 2.0f, Instance.SaturationGain, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, TY, BodyW, 8103u,
                "Contrast", "\xC3\x97", "%.2g", 0.5f, 2.0f, Instance.ContrastGain, ActiveDragId, PageInput, OutMutated);
            Y = ToneCard.Bottom() + InspectorMetrics::SectionGap;

            // 3. Lens effects card (h = 235)
            const Rectangle2D LensCard { PageLeftX, Y, InnerWidth, 235.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, LensCard, "Lens effects");
            float LY = LensCard.Y + 68.0f;
            LY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, LY, BodyW, 8104u,
                "Bloom Intensity", "\xC3\x97", "%.2g", 0.0f, 1.0f, Instance.BloomIntensity, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, LY, BodyW, 8105u,
                "Vignette", "\xC3\x97", "%.2g", 0.0f, 1.0f, Instance.VignetteStrength, ActiveDragId, PageInput, OutMutated);
            Y = LensCard.Bottom() + InspectorMetrics::SectionGap;

            // 4. Post Process components card (h = 590 matching tab-1-overview-metrics.json)
            const Rectangle2D CompCard { PageLeftX, Y, InnerWidth, 590.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, CompCard, "Post Process components");
            (void)InspectorPrimitives::ConstructWrappedParagraph(
                Surface, BodyX, CompCard.Y + 68.0f, BodyW, 11.0f, 16.0f, InspectorMetrics::MutedInk,
                "Open an effect to edit its settings. These components are shared across cameras.");

            float RowY = CompCard.Y + 113.0f;
            constexpr float LinkH   = 46.0f;
            constexpr float LinkGap = 5.0f;
            InspectorPrimitives::RegisterInteractiveRect({ BodyX, RowY, BodyW, static_cast<float>(kPostEffectComponents.size()) * (LinkH + LinkGap) });

            for (const auto& Spec : kPostEffectComponents)
            {
                // Resolve matching Outliner child / scene entry if present so status + selection stay live
                OutlinerSlotToken MatchedToken {};
                bool              MatchedDisabled = false;
                for (const auto& Cand : Outliner.QueryEntries())
                {
                    if (Cand.Token == Entry.Token) continue;
                    if (MatchCaseFoldSubstr(Cand.Title, Spec.Name) || MatchCaseFoldSubstr(Cand.DomainTag, Spec.DomainNeedle))
                    {
                        MatchedToken    = Cand.Token;
                        MatchedDisabled = !Cand.VisibilityEnabled;
                        if (Cand.EnclosingToken == Entry.Token) break;
                    }
                }

                const Rectangle2D RowRect { BodyX, RowY, BodyW, LinkH };
                const bool Hovered = RowRect.Contains(Cursor);
                Surface.FillRectangle(RowRect, Hovered ? ColorRgba{ 44u, 44u, 47u, 255u } : ColorRgba{ 37u, 37u, 39u, 255u }, 11.0f);
                Surface.StrokeRectangle(RowRect, ColorRgba{ 255u, 255u, 255u, static_cast<uint8_t>(Hovered ? 28u : 15u) }, 11.0f, 1.0f);

                DrawPostEffectIcon(Surface, Spec.Icon, { RowRect.X + 22.0f, RowRect.Center().Y });

                const Rectangle2D RemoveBtn { RowRect.Right() - 42.0f, RowRect.Center().Y - 10.0f, 20.0f, 20.0f };
                const bool        CanRemove = MatchedToken.Valid();
                const bool        RemoveHov = CanRemove && RemoveBtn.Contains(Cursor);

                const float RightPad = CanRemove ? 48.0f : 24.0f;
                const float TextX    = RowRect.X + 44.0f;
                const float MaxTextW = std::max(40.0f, RowRect.Right() - RightPad - TextX);
                WorkspaceAppearance::ConstructTruncatedText(
                    Surface, FontWeightClass::Medium, { TextX, RowRect.Y + 9.0f }, MaxTextW, 11.6f,
                    ColorRgba{ 234u, 234u, 236u, 255u }, Spec.Name);

                std::string SubLine;
                if (CanRemove && MatchedDisabled)
                {
                    SubLine = std::string("Disabled \xC2\xB7 ") + Spec.Description;
                }
                else if (CanRemove)
                {
                    SubLine = std::string("Active \xC2\xB7 ") + Spec.Description;
                }
                else
                {
                    SubLine = Spec.Description;
                }
                WorkspaceAppearance::ConstructTruncatedText(
                    Surface, FontWeightClass::Regular, { TextX, RowRect.Y + 25.5f }, MaxTextW, 10.0f,
                    CanRemove && !MatchedDisabled ? ColorRgba{ 168u, 214u, 184u, 255u } : InspectorMetrics::MutedInk, SubLine.c_str());

                if (CanRemove)
                {
                    Surface.FillRectangle(RemoveBtn, RemoveHov ? ColorRgba{ 68u, 42u, 42u, 255u } : ColorRgba{ 48u, 49u, 52u, 255u }, 6.0f);
                    const Point2D RC = RemoveBtn.Center();
                    const ColorRgba XInk = RemoveHov ? ColorRgba{ 255u, 180u, 180u, 255u } : InspectorMetrics::MutedInk;
                    Surface.StrokeLine({ RC.X - 3.0f, RC.Y - 3.0f }, { RC.X + 3.0f, RC.Y + 3.0f }, XInk, 1.25f);
                    Surface.StrokeLine({ RC.X + 3.0f, RC.Y - 3.0f }, { RC.X - 3.0f, RC.Y + 3.0f }, XInk, 1.25f);
                }

                // Right chevron ›
                const Point2D Chev { RowRect.Right() - 13.0f, RowRect.Center().Y };
                Surface.StrokeLine({ Chev.X - 2.2f, Chev.Y - 3.6f }, { Chev.X + 1.8f, Chev.Y }, InspectorMetrics::MutedInk, 1.3f);
                Surface.StrokeLine({ Chev.X + 1.8f, Chev.Y }, { Chev.X - 2.2f, Chev.Y + 3.6f }, InspectorMetrics::MutedInk, 1.3f);

                if (Hovered && PageInput.PrimaryPointer.Pressed)
                {
                    if (RemoveHov)
                    {
                        (void)Outliner.DeleteSlot(MatchedToken);
                        OutMutated = true;
                    }
                    else if (MatchedToken.Valid())
                    {
                        Outliner.SelectSingle(MatchedToken);
                    }
                    else
                    {
                        Entry.Expanded = true;
                        OutlinerRecordEntry ChildRecord {};
                        ChildRecord.Title             = Spec.Name;
                        ChildRecord.CategoryLabel     = "Post Process / Effect";
                        ChildRecord.Subtitle          = Spec.Description;
                        ChildRecord.Category          = ConstructSlotCategory::LayerGroup;
                        ChildRecord.EnclosingToken    = Entry.Token;
                        ChildRecord.VisibilityEnabled = true;
                        ChildRecord.Expanded          = true;
                        ChildRecord.DomainTag         = Spec.CanonicalDomainTag;
                        const OutlinerSlotToken Spawned = Outliner.ConstructDirectEntry(std::move(ChildRecord));
                        Outliner.SelectSingle(Spawned);
                        OutMutated = true;
                    }
                }

                RowY += LinkH + LinkGap;
            }
            Y = CompCard.Bottom() + InspectorMetrics::SectionGap;

            // 5. Quick controls ("1 / 1 on" · Enabled)
            const std::array<InspectorQuickSwitchSpec, 1u> Quick = {{
                { "Enabled", InspectorSwitchSymbol::Eye, Entry.VisibilityEnabled && Instance.Enabled, false },
            }};
            int32_t Clicked = -1;
            Y = InspectorPrimitives::ConstructQuickSwitchSection(Surface, PageLeftX, Y, InnerWidth, Quick, PageInput, Clicked);
            if (Clicked == 0)
            {
                const bool Next         = !(Entry.VisibilityEnabled && Instance.Enabled);
                Entry.VisibilityEnabled = Next;
                Instance.Enabled        = Next;
                OutMutated              = true;
            }

            // 6. Interactive Tags ("post process") & Notes cards
            Y = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, Y, InnerWidth, Instance.Tags, PageInput, OutMutated);
            Y = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, Y, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
            return Y;
        });

    if (OutMutated && DisplaySettings != nullptr)
    {
        if (Entry.VisibilityEnabled && Instance.Enabled)
        {
            DisplaySettings->ExposureGain              = std::clamp(std::pow(2.0f, Instance.ExposureEv), 0.0625f, 16.0f);
            DisplaySettings->PostProcessContrast       = Instance.ContrastGain;
            DisplaySettings->PostProcessSaturation     = Instance.SaturationGain;
            DisplaySettings->PostProcessVignette       = Instance.VignetteStrength;
            DisplaySettings->PostProcessBloomIntensity = Instance.BloomIntensity;
        }
        else
        {
            DisplaySettings->ExposureGain              = 1.0f;
            DisplaySettings->PostProcessContrast       = 1.0f;
            DisplaySettings->PostProcessSaturation     = 1.0f;
            DisplaySettings->PostProcessVignette       = 0.0f;
            DisplaySettings->PostProcessBloomIntensity = 0.0f;
        }
    }

    return FinalY;
}

} // namespace Frontier
