/*============================================================================================================================================
                                                   CHROMATICABERRATIONINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero UI parity Chromatic Aberration Inspector matching ?inspect=chromatic-aberration (PostEffects.jsx)

#include "Engine/Editor/Inspectors/ChromaticAberrationInspector.h"
#include "Engine/Editor/Inspectors/PostEffectStudyFoundation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier
{

namespace
{

// Exact screen-blended RGB dispersion triad matching SVG mix-blend-mode: screen circles
void DrawAdditiveDispersionTriad(
    PixelSpace& Surface, Point2D RedC, Point2D GreenC, Point2D BlueC, float RadiusPx, bool Active) noexcept
{
    const float MinX = std::floor(std::min({ RedC.X, GreenC.X, BlueC.X }) - RadiusPx - 1.0f);
    const float MaxX = std::ceil(std::max({ RedC.X, GreenC.X, BlueC.X }) + RadiusPx + 1.0f);
    const float MinY = std::floor(std::min({ RedC.Y, GreenC.Y, BlueC.Y }) - RadiusPx - 1.0f);
    const float MaxY = std::ceil(std::max({ RedC.Y, GreenC.Y, BlueC.Y }) + RadiusPx + 1.0f);

    constexpr float Step = 1.5f;
    for (float PY = MinY; PY <= MaxY; PY += Step)
    {
        for (float PX = MinX; PX <= MaxX; PX += Step)
        {
            const float CX = PX + Step * 0.5f;
            const float CY = PY + Step * 0.5f;
            const float CovR = std::clamp(RadiusPx + 0.5f - std::hypot(CX - RedC.X,   CY - RedC.Y),   0.0f, 1.0f);
            const float CovG = std::clamp(RadiusPx + 0.5f - std::hypot(CX - GreenC.X, CY - GreenC.Y), 0.0f, 1.0f);
            const float CovB = std::clamp(RadiusPx + 0.5f - std::hypot(CX - BlueC.X,  CY - BlueC.Y),  0.0f, 1.0f);
            const float MaxC = std::max({ CovR, CovG, CovB });
            if (MaxC <= 0.01f) continue;

            // Screen blend over #121212 background with #ff2a2a, #2aff5a, #2a5aff
            const auto ScreenCh = [](float Base, float Add) noexcept -> float
            {
                return 1.0f - (1.0f - Base) * (1.0f - std::clamp(Add, 0.0f, 1.0f));
            };
            float R = 18.0f / 255.0f, G = 18.0f / 255.0f, B = 18.0f / 255.0f;
            R = ScreenCh(R, CovR * 1.00f); G = ScreenCh(G, CovR * (42.0f / 255.0f)); B = ScreenCh(B, CovR * (42.0f / 255.0f));
            R = ScreenCh(R, CovG * (42.0f / 255.0f)); G = ScreenCh(G, CovG * 1.00f); B = ScreenCh(B, CovG * (90.0f / 255.0f));
            R = ScreenCh(R, CovB * (42.0f / 255.0f)); G = ScreenCh(G, CovB * (90.0f / 255.0f)); B = ScreenCh(B, CovB * 1.00f);

            const ColorRgba Out {
                static_cast<uint8_t>(std::clamp(std::lround(R * 255.0f), 0l, 255l)),
                static_cast<uint8_t>(std::clamp(std::lround(G * 255.0f), 0l, 255l)),
                static_cast<uint8_t>(std::clamp(std::lround(B * 255.0f), 0l, 255l)),
                static_cast<uint8_t>(std::clamp(std::lround(MaxC * 255.0f), 0l, 255l)),
            };
            Surface.FillRectangle({ PX, PY, Step + 0.25f, Step + 0.25f }, PostEffectStudy::ModulateActive(Out, Active), 0.0f);
        }
    }
}

} // namespace

float ChromaticAberrationInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, ChromaticAberrationInstanceData& Instance,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 2u> Pages     = {{ "Overview", "Settings" }};
    static constexpr std::array<const char*, 2u> ModeNames = {{ "Radial", "Lateral" }};
    const float CursorY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, CursorY, InnerWidth, 2u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIndex, float PageLeftX, const PaneInputReading& PageInput) -> float
        {
            float Y = CursorY;
            const float PadX  = InspectorMetrics::SectionPadX;
            const float BodyX = PageLeftX + PadX;
            const float BodyW = std::max(100.0f, InnerWidth - PadX * 2.0f);
            const bool  Active = Entry.VisibilityEnabled && Instance.Enabled;

            Instance.StrengthPx = std::clamp(Instance.StrengthPx, 0.0f, 12.0f);
            Instance.Falloff    = std::clamp(Instance.Falloff, 0.5f, 4.0f);
            Instance.ModeIndex  = std::min<uint32_t>(Instance.ModeIndex, 1u);

            if (PageIndex == 0u)
            {
                const std::string WholeStr = PostEffectStudy::FixedNumber(Instance.StrengthPx, 1);
                const float HalfShift = Instance.StrengthPx * std::pow(0.5f, Instance.Falloff);
                char CornerVal[24]{}, HalfVal[24]{};
                std::snprintf(CornerVal, sizeof(CornerVal), "%s px", WholeStr.c_str());
                std::snprintf(HalfVal, sizeof(HalfVal), "%s px", PostEffectStudy::FixedNumber(HalfShift, 1).c_str());

                const std::array<PostEffectStudy::ReadoutTileSpec, 3u> Readouts = {{
                    { "CORNER FRINGE", CornerVal                    },
                    { "HALF-WAY",      HalfVal                      },
                    { "MODE",          ModeNames[Instance.ModeIndex] },
                }};

                Y = PostEffectStudy::ConstructEffectStudyCard(
                    Surface, PageLeftX, Y, InnerWidth, Active,
                    "Fringe across the frame", WholeStr.c_str(), "px at the corners", Readouts,
                    "Red and blue separation from centre to corner \xC2\xB7 drag to change the strength",
                    Instance.StrengthPx, 0.0f, 12.0f, DraggingDiag, PageInput, OutMutated,
                    [&](const PostEffectStudy::SvgChartCanvas& C)
                    {
                        constexpr float Left = 34.0f, Right = 196.0f, Top = 24.0f, Bottom = 136.0f;
                        const float Strength = Instance.StrengthPx;
                        const float Falloff  = Instance.Falloff;
                        const bool  Lateral  = (Instance.ModeIndex == 1u);
                        const auto Px = [&](float R) noexcept { return Left + R * (Right - Left); };
                        const auto Py = [&](float Shift) noexcept { return (Top + Bottom) * 0.5f - (Shift / 12.0f) * ((Bottom - Top) * 0.5f); };

                        C.TextLeft(Left, 16.0f, "SHIFT \xC2\xB7 px");
                        for (int Shift : { -12, -6, 0, 6, 12 })
                        {
                            const float SY = Py(static_cast<float>(Shift));
                            if (Shift == 0)
                            {
                                Surface.StrokeLine(C.P(Left, SY), C.P(Right, SY), C.Col(ColorRgba{ 74u, 74u, 74u, 255u }), 1.0f);
                            }
                            else
                            {
                                C.DashedHLine(Left, Right, SY, ColorRgba{ 255u, 255u, 255u, 16u }, 2.0f, 4.0f);
                            }
                            char Lbl[12]{};
                            std::snprintf(Lbl, sizeof(Lbl), "%d", Shift);
                            C.TextRight(Left - 6.0f, SY + 3.0f, Lbl);
                        }

                        std::array<Point2D, 41u> RedCurve {}, BlueCurve {};
                        for (std::size_t I = 0u; I < 41u; ++I)
                        {
                            const float RN = static_cast<float>(I) / 40.0f;
                            const float Sh = Strength * std::pow(RN, Falloff);
                            RedCurve[I]  = { Px(RN), Py(+Sh) };
                            BlueCurve[I] = { Px(RN), Py(-Sh) };
                        }
                        C.Polyline(RedCurve,  ColorRgba{ 255u,  90u,  90u, 255u }, 1.7f);
                        C.Polyline(BlueCurve, ColorRgba{  90u, 140u, 255u, 255u }, 1.7f);
                        C.TextRight(Right, Py(+Strength) - 5.0f,  "red out", ColorRgba{ 255u, 122u, 122u, 255u });
                        C.TextRight(Right, Py(-Strength) + 11.0f, "blue in", ColorRgba{ 122u, 162u, 255u, 255u });

                        const std::array<std::pair<const char*, float>, 3u> Ticks = {{
                            { "centre",   Left     },
                            { "half-way", Px(0.5f) },
                            { "corner",   Right    },
                        }};
                        C.Axis(Left, Right, Bottom + 4.0f, Ticks);

                        // Right magnified frame
                        constexpr float Fx = 214.0f, Fy = 34.0f, Fw = 92.0f, Fh = 92.0f * 0.5625f * 1.4f;
                        const Rectangle2D FrameRect = C.Rect(Fx, Fy, Fw, Fh);
                        Surface.FillRectangle(FrameRect, C.Col(ColorRgba{ 18u, 18u, 18u, 255u }), 5.5f);
                        Surface.PushClip(FrameRect, true);

                        constexpr std::array<std::pair<float, float>, 3u> Spots = {{
                            { 0.50f, 0.50f },
                            { 0.78f, 0.50f },
                            { 0.93f, 0.12f },
                        }};
                        const float DotR = C.W(6.0f);
                        for (const auto& [U, V] : Spots)
                        {
                            const float Dx = U - 0.5f, Dy = V - 0.5f;
                            const float Rad = std::min(1.0f, std::hypot(Dx, Dy) / 0.6f);
                            const float Shift = Strength * std::pow(Rad, Falloff) * 1.6f;
                            const float Angle = Lateral ? 0.0f : std::atan2(Dy, Dx);
                            const float SX = Fx + U * Fw, SY = Fy + V * Fh;
                            const float Ox = std::cos(Angle) * Shift, Oy = std::sin(Angle) * Shift;
                            DrawAdditiveDispersionTriad(Surface, C.P(SX + Ox, SY + Oy), C.P(SX, SY), C.P(SX - Ox, SY - Oy), DotR, Active);
                        }
                        Surface.PopClip();
                        Surface.StrokeRectangle(FrameRect, C.Col(ColorRgba{ 255u, 255u, 255u, 20u }), 5.5f, 1.0f);

                        C.TextCenter(Fx + Fw * 0.5f, Fy + Fh + 13.0f, Lateral ? "lateral \xC2\xB7 horizontal only" : "radial \xC2\xB7 away from centre");
                        C.TextCenter(Fx + Fw * 0.5f, Fy + Fh + 24.0f, "fringes magnified");
                    });

                const std::array<InspectorQuickSwitchSpec, 1u> Quick = {{
                    { "Enabled", InspectorSwitchSymbol::Eye, Active, false },
                }};
                int32_t Clicked = -1;
                Y = InspectorPrimitives::ConstructQuickSwitchSection(Surface, PageLeftX, Y, InnerWidth, Quick, PageInput, Clicked);
                if (Clicked == 0)
                {
                    const bool Next         = !Active;
                    Entry.VisibilityEnabled = Next;
                    Instance.Enabled        = Next;
                    OutMutated              = true;
                }

                Y = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, Y, InnerWidth, Instance.Tags, PageInput, OutMutated);
                Y = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, Y, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return Y;
            }

            // ── TAB 2: SETTINGS ──────────────────────────────────────────────────────────
            const Rectangle2D FringeCard { PageLeftX, Y, InnerWidth, 309.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, FringeCard, "Fringe");
            float FY = FringeCard.Y + 68.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, FY, BodyW, 8501u, "Strength", "px", "%.2g", 0.0f, 12.0f, Instance.StrengthPx, ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, FY, BodyW, 8502u, "Falloff", "", "%.2g", 0.5f, 4.0f, Instance.Falloff, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructSelectFieldRow(
                Surface, BodyX, FY, BodyW, "Mode", ModeNames, Instance.ModeIndex, PageInput, OutMutated);
            return FringeCard.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
