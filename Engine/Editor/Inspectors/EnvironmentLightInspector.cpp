/*============================================================================================================================================
                                                      ENVIRONMENTLIGHTINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Environment Light Inspector (2 tabs: Overview, Settings)

#include "Engine/Editor/Inspectors/EnvironmentLightInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier
{

namespace
{

[[nodiscard]] uint8_t ClampByteEl(float V) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(V), 0l, 255l));
}

struct EnvSourceSpec
{
    const char* Name;
    float       BaseLux;
    bool        HasPatch;
    float       PatchAzDeg;
    float       PatchElDeg;
    int         DirectSharePct;
    ColorRgba   ZenithRgb;
    ColorRgba   HorizonRgb;
    ColorRgba   GroundRgb;
};

static constexpr std::array<EnvSourceSpec, 5u> EnvSources = {{
    { "Sky atmosphere",          12000.0f, true,  140.0f, 38.0f, 55, {  63u, 127u, 224u, 255u }, { 188u, 214u, 242u, 255u }, { 90u, 82u, 72u, 255u } },
    { "HDRI \xC2\xB7 studio",      900.0f, true,   60.0f, 34.0f, 60, {  44u,  44u,  44u, 255u }, { 112u, 112u, 112u, 255u }, { 30u, 30u, 30u, 255u } },
    { "HDRI \xC2\xB7 overcast",   2500.0f, false,   0.0f,  0.0f,  0, { 164u, 173u, 182u, 255u }, { 212u, 216u, 220u, 255u }, { 74u, 74u, 70u, 255u } },
    { "HDRI \xC2\xB7 sunset",     1400.0f, true,  250.0f,  6.0f, 60, {  42u,  63u, 122u, 255u }, { 255u, 154u,  90u, 255u }, { 58u, 44u, 36u, 255u } },
    { "Uniform colour",           1000.0f, false,   0.0f,  0.0f,  0, { 159u, 180u, 204u, 255u }, { 159u, 180u, 204u, 255u }, { 90u, 96u,104u, 255u } },
}};

[[nodiscard]] const char* CompassOctant(float AzDeg) noexcept
{
    static constexpr std::array<const char*, 8u> Dirs = {{ "N", "NE", "E", "SE", "S", "SW", "W", "NW" }};
    const float Norm = std::fmod(std::fmod(AzDeg, 360.0f) + 360.0f, 360.0f);
    const int   Idx  = static_cast<int>(std::lround(Norm / 45.0f)) % 8;
    return Dirs[static_cast<std::size_t>(Idx)];
}

} // namespace

void EnvironmentLightInspector::UpdateHemisphereSurface(const EnvironmentLightInstanceData& Instance)
{
    uint64_t Key = 0xE11B0002ull ^ (static_cast<uint64_t>(Instance.SourcePresetIndex) << 8u);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.RotationDegrees);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.GainScale);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.ExposureEv);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.Saturation);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.GroundBounce);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.SkyRadiance.R);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.SkyRadiance.G);
    Key = InspectorPrimitives::MixRevisionFloat(Key, Instance.SkyRadiance.B);

    const uint32_t W = 536u, H = 288u;
    const EnvSourceSpec& Src = EnvSources[std::min(4u, Instance.SourcePresetIndex)];
    const float ExposureGain = std::clamp(std::max(0.0f, Instance.GainScale) * std::pow(2.0f, Instance.ExposureEv), 0.1f, 3.0f);
    const float AzDeg = std::fmod(std::fmod(Src.PatchAzDeg + Instance.RotationDegrees, 360.0f) + 360.0f, 360.0f);

    InspectorGpuBakeSpec GpuSpec { InspectorGpuBakeMode::EnvironmentDome, 0u, { ExposureGain, Instance.RotationDegrees, 0.0f, 0.0f } };
    HemispherePreview.EnsureUpdatedGpu(Key, W, H, GpuSpec, [&](std::vector<uint8_t>& Pixels)
    {
        const float SideCx = 166.0f, SideCy = 216.0f, SideR = 132.0f;
        const float TopCx  = 416.0f, TopCy  = 144.0f, TopR  = 86.0f;
        const float AzRad  = AzDeg * (Frontier::Constants::PiFloat / 180.0f);
        const float ElFrac = std::clamp((90.0f - Src.PatchElDeg) / 90.0f, 0.12f, 0.92f);
        const float SunTx  = TopCx + std::sin(AzRad) * TopR * ElFrac;
        const float SunTy  = TopCy - std::cos(AzRad) * TopR * ElFrac;
        const float SunSx  = SideCx + std::sin(AzRad) * std::cos(Src.PatchElDeg * Frontier::Constants::PiFloat / 180.0f) * SideR * 0.72f;
        const float SunSy  = SideCy - std::sin(Src.PatchElDeg * Frontier::Constants::PiFloat / 180.0f) * SideR * 0.86f;

        ColorRgba Zen = Src.ZenithRgb;
        ColorRgba Hor = Src.HorizonRgb;
        if (Instance.SourcePresetIndex == 4u)
        {
            const uint8_t TR = ClampByteEl(std::pow(std::clamp(Instance.SkyRadiance.R, 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f);
            const uint8_t TG = ClampByteEl(std::pow(std::clamp(Instance.SkyRadiance.G, 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f);
            const uint8_t TB = ClampByteEl(std::pow(std::clamp(Instance.SkyRadiance.B, 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f);
            Zen = Hor = { TR, TG, TB, 255u };
        }

        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            for (uint32_t X = 0u; X < W; ++X)
            {
                float R = 21.0f, G = 21.0f, B = 23.0f;

                const float SDX = static_cast<float>(X) - SideCx;
                const float SDY = static_cast<float>(Y) - SideCy;
                const float SD  = std::sqrt(SDX * SDX + SDY * SDY);
                if (SDY <= 0.0f && SD <= SideR)
                {
                    const float Elev = std::clamp(-SDY / SideR, 0.0f, 1.0f);
                    R = (static_cast<float>(Hor.Red)   * (1.0f - Elev) + static_cast<float>(Zen.Red)   * Elev);
                    G = (static_cast<float>(Hor.Green) * (1.0f - Elev) + static_cast<float>(Zen.Green) * Elev);
                    B = (static_cast<float>(Hor.Blue)  * (1.0f - Elev) + static_cast<float>(Zen.Blue)  * Elev);
                    if (Src.HasPatch)
                    {
                        const float SunGlow = std::exp(-std::hypot(static_cast<float>(X) - SunSx, static_cast<float>(Y) - SunSy) / 34.0f) * 56.0f;
                        R += SunGlow; G += SunGlow * 0.96f; B += SunGlow * 0.82f;
                    }
                    if (SD > SideR - 2.0f) { R = 165.0f; G = 198.0f; B = 232.0f; }
                }
                if (SDY > 0.0f && SDY <= 22.0f && std::fabs(SDX) <= SideR + 8.0f)
                {
                    const float GB = 0.55f + Instance.GroundBounce * 0.9f;
                    R = static_cast<float>(Src.GroundRgb.Red)   * GB;
                    G = static_cast<float>(Src.GroundRgb.Green) * GB;
                    B = static_cast<float>(Src.GroundRgb.Blue)  * GB;
                }
                const float PDX = static_cast<float>(X) - SideCx;
                const float PDY = static_cast<float>(Y) - (SideCy - 24.0f);
                const float PD  = std::sqrt(PDX * PDX + PDY * PDY);
                if (PD <= 26.0f)
                {
                    const float NX = PDX / 26.0f, NY = PDY / 26.0f;
                    const float NZ = std::sqrt(std::max(0.0f, 1.0f - NX * NX - NY * NY));
                    const float L  = std::clamp(NX * std::sin(AzRad) * 0.45f - NY * 0.58f + NZ * 0.68f, 0.16f, 1.0f);
                    const float Spec = Instance.SpecularEnabled ? (std::pow(std::max(0.0f, NX * 0.25f - NY * 0.45f + NZ * 0.86f), 14.0f) * 0.48f) : 0.0f;
                    R = 62.0f + L * 185.0f + Spec * 72.0f;
                    G = 70.0f + L * 185.0f + Spec * 72.0f;
                    B = 80.0f + L * 182.0f + Spec * 72.0f;
                }

                const float TDX = static_cast<float>(X) - TopCx;
                const float TDY = static_cast<float>(Y) - TopCy;
                const float TD  = std::sqrt(TDX * TDX + TDY * TDY);
                if (TD <= TopR)
                {
                    const float T = TD / TopR;
                    R = static_cast<float>(Zen.Red)   * (1.0f - T) + static_cast<float>(Hor.Red)   * T;
                    G = static_cast<float>(Zen.Green) * (1.0f - T) + static_cast<float>(Hor.Green) * T;
                    B = static_cast<float>(Zen.Blue)  * (1.0f - T) + static_cast<float>(Hor.Blue)  * T;
                    if (Src.HasPatch)
                    {
                        const float SDot = std::hypot(static_cast<float>(X) - SunTx, static_cast<float>(Y) - SunTy);
                        const float SG   = std::exp(-SDot / 18.0f) * 95.0f;
                        R += SG; G += SG; B += SG * 0.90f;
                        if (SDot < 5.5f) { R = 255.0f; G = 255.0f; B = 246.0f; }
                    }
                    if (TD < 4.5f) { R = 18.0f; G = 22.0f; B = 28.0f; }
                }

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteEl(R);
                Pixels[Off + 1u] = ClampByteEl(G);
                Pixels[Off + 2u] = ClampByteEl(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

float EnvironmentLightInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, EnvironmentLightInstanceData& Instance,
    ViewportDisplaySettings* /*DisplaySettings*/,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 2u> Pages = {{ "Overview", "Settings" }};
    const float PageTopY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    static constexpr std::array<const char*, 5u> SourceChoices = {{
        "Sky atmosphere",
        "HDRI \xC2\xB7 studio",
        "HDRI \xC2\xB7 overcast",
        "HDRI \xC2\xB7 sunset",
        "Uniform colour",
    }};

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, PageTopY, InnerWidth, 2u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIdx, float PageLeftX, const PaneInputReading& PageInput) -> float
        {
            float CursorY = PageTopY;
            const float PadX  = std::clamp(InnerWidth * 0.065f, 14.0f, 22.0f);
            const float BodyX = PageLeftX + PadX;
            const float BodyW = std::max(100.0f, InnerWidth - PadX * 2.0f);
            const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };

            const uint32_t SrcIdx    = std::min(4u, Instance.SourcePresetIndex);
            const EnvSourceSpec& Src = EnvSources[SrcIdx];

            if (PageIdx == 0u)
            {
                UpdateHemisphereSurface(Instance);
                const Rectangle2D DomeCard { PageLeftX, CursorY, InnerWidth, 404.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, DomeCard, "Sky dome", Src.Name, InspectorMetrics::DimInk);

                const float Lux = Src.BaseLux * std::max(0.0f, Instance.GainScale) * std::pow(2.0f, Instance.ExposureEv);
                char LuxBuf[24]{};
                if (Lux >= 10000.0f) std::snprintf(LuxBuf, sizeof(LuxBuf), "%.0fk", std::round(Lux / 100.0f) * 0.1f);
                else                 std::snprintf(LuxBuf, sizeof(LuxBuf), "%.0f",  std::round(Lux));
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, DomeCard.Y + 56.0f, LuxBuf, "lx on a level surface", nullptr, 38.0f);

                // Interactive Sky-dome + Top-view compass well (drag horizontally to rotate environment!)
                const Rectangle2D Well { BodyX - 3.0f, DomeCard.Y + 110.0f, BodyW + 6.0f, 160.0f };
                if (Well.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
                {
                    ActiveDragId     = 8510u;
                    DomeDragStartX   = Cursor.X;
                    DomeDragStartRot = Instance.RotationDegrees;
                }
                if (ActiveDragId == 8510u)
                {
                    if (PageInput.PrimaryPointer.Down)
                    {
                        const float DeltaDeg = (Cursor.X - DomeDragStartX) * 1.25f;
                        const float NextRot  = std::round(std::fmod(std::fmod(DomeDragStartRot + DeltaDeg, 360.0f) + 360.0f, 360.0f));
                        if (std::fabs(NextRot - Instance.RotationDegrees) > 0.5f)
                        {
                            Instance.RotationDegrees = NextRot;
                            UpdateHemisphereSurface(Instance);
                            OutMutated = true;
                        }
                    }
                    else
                    {
                        ActiveDragId = 0u;
                    }
                }

                HemispherePreview.Present(Surface, Well, InspectorMetrics::PreviewRadius, ColorRgba{ 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Contain, ColorRgba{ 21u, 21u, 23u, 255u });
                Surface.StrokeRectangle(Well, ColorRgba{ 255u, 255u, 255u, 14u }, InspectorMetrics::PreviewRadius, 1.0f);

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Well.X + 12.0f,  Well.Bottom() - 15.0f }, 8.0f, InspectorMetrics::DimInk, "W");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Well.X + 42.0f,  Well.Bottom() - 15.0f }, 8.0f, InspectorMetrics::DimInk, "side view \xC2\xB7 looking north");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Well.X + 144.0f, Well.Bottom() - 15.0f }, 8.0f, InspectorMetrics::DimInk, "E");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Well.X + 170.0f, Well.Bottom() - 15.0f }, 8.0f, InspectorMetrics::DimInk, "top view \xC2\xB7 rings 30\xC2\xB0 / 60\xC2\xB0");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Well.X + 210.0f, Well.Y + 9.0f }, 8.4f, InspectorMetrics::MutedInk, "N");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Well.X + 210.0f, Well.Bottom() - 28.0f }, 8.0f, InspectorMetrics::DimInk, "S");

                // 3 KPI tiles: KEY LIGHT, DIRECT, BOUNCE
                const float KpiY   = Well.Bottom() + 12.0f;
                const float KpiGap = 8.0f;
                const float KpiW   = std::floor((BodyW - KpiGap * 2.0f) / 3.0f);
                char KeyBuf[32]{}, DirBuf[16]{}, BounceBuf[16]{};
                if (Src.HasPatch)
                {
                    const float Az = std::fmod(std::fmod(Src.PatchAzDeg + Instance.RotationDegrees, 360.0f) + 360.0f, 360.0f);
                    std::snprintf(KeyBuf, sizeof(KeyBuf), "%s \xC2\xB7 %.0f\xC2\xB0", CompassOctant(Az), Src.PatchElDeg);
                    std::snprintf(DirBuf, sizeof(DirBuf), "%d%%", Src.DirectSharePct);
                }
                else
                {
                    std::snprintf(KeyBuf, sizeof(KeyBuf), "Even");
                    std::snprintf(DirBuf, sizeof(DirBuf), "0%%");
                }
                std::snprintf(BounceBuf, sizeof(BounceBuf), "%.0f%%", Instance.GroundBounce * 100.0f);

                const std::array<std::pair<const char*, const char*>, 3u> Kpis = {{
                    { "KEY LIGHT", KeyBuf },
                    { "DIRECT",    DirBuf },
                    { "BOUNCE",    BounceBuf },
                }};
                for (uint32_t I = 0u; I < 3u; ++I)
                {
                    const Rectangle2D T { BodyX + static_cast<float>(I) * (KpiW + KpiGap), KpiY, KpiW, 54.0f };
                    Surface.FillRectangle(T, ColorRgba{ 26u, 26u, 27u, 255u }, 12.0f);
                    Surface.StrokeRectangle(T, ColorRgba{ 255u, 255u, 255u, 14u }, 12.0f, 1.0f);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { T.X + 10.0f, T.Y + 9.0f }, 8.4f, InspectorMetrics::DimInk, Kpis[I].first);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { T.X + 10.0f, T.Y + 27.0f }, 13.6f, InspectorMetrics::HeadingInk, Kpis[I].second);
                }

                (void)InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, BodyX, KpiY + 64.0f, BodyW, 10.2f, 14.8f, InspectorMetrics::DimInk,
                    "Light arriving from the whole sky \xC2\xB7 drag to rotate the environment. Diagram of the authored values; not the native renderer.");
                CursorY = DomeCard.Bottom() + InspectorMetrics::SectionGap;

                // Quick controls (4 / 5 on: Enabled, Diffuse, Specular, Ambient occlusion, Visible to camera)
                const std::array<InspectorQuickSwitchSpec, 5u> Quick = {{
                    { "Enabled",           InspectorSwitchSymbol::Eye,                Entry.VisibilityEnabled,   false },
                    { "Diffuse",           InspectorSwitchSymbol::GlobalIllumination, Instance.IndirectGi,       false },
                    { "Specular",          InspectorSwitchSymbol::Starburst,          Instance.SpecularEnabled,  false },
                    { "Ambient occlusion", InspectorSwitchSymbol::Shadow,             Instance.AmbientOcclusion, false },
                    { "Visible to camera", InspectorSwitchSymbol::Eye,                Instance.VisibleToCamera,  false },
                }};
                int32_t Clicked = -1;
                CursorY = InspectorPrimitives::ConstructQuickSwitchSection(Surface, PageLeftX, CursorY, InnerWidth, Quick, PageInput, Clicked);
                if (Clicked == 0)      { Entry.VisibilityEnabled   = !Entry.VisibilityEnabled;   OutMutated = true; }
                else if (Clicked == 1) { Instance.IndirectGi       = !Instance.IndirectGi;       OutMutated = true; }
                else if (Clicked == 2) { Instance.SpecularEnabled  = !Instance.SpecularEnabled;  OutMutated = true; }
                else if (Clicked == 3) { Instance.AmbientOcclusion = !Instance.AmbientOcclusion; OutMutated = true; }
                else if (Clicked == 4) { Instance.VisibleToCamera  = !Instance.VisibleToCamera;  OutMutated = true; }

                CursorY = InspectorPrimitives::ConstructInteractiveTagsCard(
                    Surface, PageLeftX, CursorY, InnerWidth, Instance.Tags, PageInput, OutMutated);
                CursorY = InspectorPrimitives::ConstructInteractiveNotesCard(
                    Surface, PageLeftX, CursorY, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return CursorY;
            }

            // PageIdx == 1u: SETTINGS — Source + Response
            const Rectangle2D SrcCard { PageLeftX, CursorY, InnerWidth, 290.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, SrcCard, "Source");
            float SY = SrcCard.Y + 68.0f;
            uint32_t PickSrc = SrcIdx;
            bool SrcChanged  = false;
            SY = InspectorPrimitives::ConstructSelectFieldRow(
                Surface, BodyX, SY, BodyW, "Source", SourceChoices, PickSrc, PageInput, SrcChanged);
            if (SrcChanged)
            {
                Instance.SourcePresetIndex = PickSrc;
                OutMutated                 = true;
            }
            SY = InspectorPrimitives::ConstructColourFieldRow(Surface, BodyX, SY, BodyW, 8500u, "Colour", Instance.SkyRadiance, ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY + 4.0f, BodyW, 8501u, "Rotation", "\xC2\xB0", "%.0f", 0.0f, 360.0f, Instance.RotationDegrees, ActiveDragId, PageInput, OutMutated);
            CursorY = SrcCard.Bottom() + InspectorMetrics::SectionGap;

            const Rectangle2D RespCard { PageLeftX, CursorY, InnerWidth, 382.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, RespCard, "Response");
            float RY = RespCard.Y + 68.0f;
            RY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, RY, BodyW, 8502u, "Intensity",     "x",  "%.2g",  0.0f, 4.0f, Instance.GainScale,    ActiveDragId, PageInput, OutMutated);
            RY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, RY, BodyW, 8503u, "Exposure",      "EV", "%.2g", -4.0f, 4.0f, Instance.ExposureEv,   ActiveDragId, PageInput, OutMutated);
            RY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, RY, BodyW, 8504u, "Saturation",    "",   "%.2g",  0.0f, 2.0f, Instance.Saturation,   ActiveDragId, PageInput, OutMutated);
            (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, RY, BodyW, 8505u, "Ground bounce","",   "%.2g",  0.0f, 1.0f, Instance.GroundBounce, ActiveDragId, PageInput, OutMutated);
            return RespCard.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
