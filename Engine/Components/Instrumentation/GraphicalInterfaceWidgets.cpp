/*============================================================================================================================================
                                                 GRAPHICALINTERFACEWIDGETS.CPP
============================================================================================================================================*/
// 🧩 Domain-agnostic C++20 Material-style graphical interface widgets, system bars, switches, sliders, squircle icons & vector illustrations

#include "Engine/Components/Instrumentation/GraphicalInterfaceWidgets.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier::Components::Instrumentation
{

namespace
{

constexpr float PiConst  = 3.14159265359f;
constexpr float DegToRad = PiConst / 180.0f;

struct IconGradientPair
{
    RgbaColor TopLeftTint     {};
    RgbaColor BottomRightTint {};
};

constexpr std::array<IconGradientPair, 18u> kApplicationIconGradients {{
    // 0: RoutePin (Emerald-Teal Google Maps inspired)
    { { 0.12f, 0.72f, 0.56f, 1.0f }, { 0.08f, 0.42f, 0.68f, 1.0f } },
    // 1: VehicleSliders (Slate-Cobalt Car Settings)
    { { 0.22f, 0.34f, 0.56f, 1.0f }, { 0.10f, 0.16f, 0.28f, 1.0f } },
    // 2: PrismMarket (Crisp Pearl White Play Market)
    { { 0.98f, 0.99f, 1.00f, 1.0f }, { 0.88f, 0.92f, 0.97f, 1.0f } },
    // 3: EditorialLayers (Coral-Rose Discover News)
    { { 0.98f, 0.36f, 0.44f, 1.0f }, { 0.76f, 0.16f, 0.34f, 1.0f } },
    // 4: ArcadeGamepad (Electric Violet-Indigo Game Center)
    { { 0.54f, 0.28f, 0.98f, 1.0f }, { 0.26f, 0.14f, 0.68f, 1.0f } },
    // 5: HeadphoneAudio (Sky-Indigo Bluetooth Music)
    { { 0.24f, 0.56f, 1.00f, 1.0f }, { 0.14f, 0.28f, 0.84f, 1.0f } },
    // 6: RadioDial (Warm Sunset Tangerine FM Radio)
    { { 1.00f, 0.52f, 0.20f, 1.0f }, { 0.84f, 0.24f, 0.14f, 1.0f } },
    // 7: ClimateBreeze (Glacier Cyan Climate)
    { { 0.16f, 0.78f, 0.96f, 1.0f }, { 0.08f, 0.46f, 0.78f, 1.0f } },
    // 8: FolderDirectory (Amber-Gold Android Files)
    { { 1.00f, 0.76f, 0.22f, 1.0f }, { 0.88f, 0.50f, 0.10f, 1.0f } },
    // 9: AppearanceSwatches (Magenta-Orchid Themes)
    { { 0.86f, 0.30f, 0.88f, 1.0f }, { 0.44f, 0.18f, 0.78f, 1.0f } },
    // 10: CameraAperture (Charcoal-Sapphire Cameras)
    { { 0.24f, 0.28f, 0.36f, 1.0f }, { 0.10f, 0.12f, 0.18f, 1.0f } },
    // 11: ChronoGauge (Crimson-Flame Performance)
    { { 0.96f, 0.28f, 0.26f, 1.0f }, { 0.64f, 0.10f, 0.18f, 1.0f } },
    // 12: WeatherSunCloud (Sky-Azure Weather Radar)
    { { 0.26f, 0.68f, 0.98f, 1.0f }, { 0.12f, 0.40f, 0.82f, 1.0f } },
    // 13: VideoCinema (Ruby-Plum Cinema HDR)
    { { 0.88f, 0.18f, 0.42f, 1.0f }, { 0.42f, 0.08f, 0.28f, 1.0f } },
    // 14: ChargingBolt (Mint-Emerald EV Route)
    { { 0.16f, 0.86f, 0.54f, 1.0f }, { 0.06f, 0.52f, 0.34f, 1.0f } },
    // 15: RadarShield (Cobalt-Teal V2X Shield)
    { { 0.18f, 0.64f, 0.92f, 1.0f }, { 0.08f, 0.30f, 0.62f, 1.0f } },
    // 16: AppDrawerDots (Frosted Slate-Indigo Android All-Apps Drawer)
    { { 0.20f, 0.25f, 0.36f, 0.96f }, { 0.12f, 0.15f, 0.24f, 0.98f } },
    // 17: MessengerBubble (Signature Vibrant Azure-Sky Messenger)
    { { 0.04f, 0.64f, 1.00f, 1.0f }, { 0.00f, 0.42f, 0.98f, 1.0f } },
}};

void AppendFilledDisc(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      CenterX,
    float                      CenterY,
    float                      RadiusPx,
    RgbaColor                  Tint)
{
    PanelBoxParameters Disc {};
    Disc.CenterX        = CenterX;
    Disc.CenterY        = CenterY;
    Disc.WidthPx        = RadiusPx * 2.0f;
    Disc.HeightPx       = RadiusPx * 2.0f;
    Disc.CornerRadiusPx = RadiusPx;
    Disc.PrimaryColor   = Tint;
    Disc.SecondaryColor = Tint;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Disc);
}

void AppendTaperedRay(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      StartX,
    float                      StartY,
    float                      EndX,
    float                      EndY,
    float                      RootHalfWidthPx,
    float                      TipHalfWidthPx,
    RgbaColor                  Tint)
{
    const float Dx  = EndX - StartX;
    const float Dy  = EndY - StartY;
    const float Len = std::hypot(Dx, Dy);
    if (Len < 0.5f)
    {
        return;
    }
    TaperedNeedleParameters Ray {};
    Ray.CenterX          = StartX;
    Ray.CenterY          = StartY;
    Ray.AngleRadians     = std::atan2(Dy, Dx);
    Ray.InnerStartRadius = 0.0f;
    Ray.TipRadius        = Len;
    Ray.RootHalfWidthPx  = RootHalfWidthPx;
    Ray.TipHalfWidthPx   = TipHalfWidthPx;
    Ray.BossRadiusPx     = 0.0f;
    Ray.NeedleColor      = Tint;
    Ray.TrailColor       = Tint;
    ModularGaugeComponents::AppendTaperedNeedle(OutBuffer, Ray);
}

void AppendCheckmarkSymbol(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      CenterX,
    float                      CenterY,
    float                      ScalePx,
    RgbaColor                  Tint)
{
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer,
        CenterX - 4.2f * ScalePx, CenterY + 0.3f * ScalePx,
        CenterX - 1.2f * ScalePx, CenterY + 3.4f * ScalePx,
        1.9f * ScalePx, Tint, 0.8f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer,
        CenterX - 1.2f * ScalePx, CenterY + 3.4f * ScalePx,
        CenterX + 4.8f * ScalePx, CenterY - 3.2f * ScalePx,
        1.9f * ScalePx, Tint, 0.8f);
}

} // namespace

RgbaColor GraphicalInterfaceWidgets::QueryAmbientAccentTint(uint8_t SwatchIndex) noexcept
{
    static constexpr std::array<RgbaColor, 5u> kAmbientSwatches {{
        { 0.95f, 0.35f, 0.16f, 1.0f }, // 0: Obsidian Ember (Warm Vermilion Studio Accent)
        { 0.40f, 0.80f, 1.00f, 1.0f }, // 1: Ice Cyan (Material Sky)
        { 0.98f, 0.80f, 0.40f, 1.0f }, // 2: Champagne Gold
        { 0.30f, 0.90f, 0.68f, 1.0f }, // 3: Emerald Mint
        { 0.74f, 0.52f, 1.00f, 1.0f }, // 4: Ultraviolet
    }};
    return kAmbientSwatches[SwatchIndex % kAmbientSwatches.size()];
}

void GraphicalInterfaceWidgets::RegisterInteractiveZone(
    std::vector<TouchHitRegion>* OutHitRegions,
    HmiTouchCommand                    Command,
    float                              CenterX,
    float                              CenterY,
    float                              WidthPx,
    float                              HeightPx)
{
    if (OutHitRegions == nullptr || Command == HmiTouchCommand::None)
    {
        return;
    }
    TouchHitRegion Region {};
    Region.MinX    = CenterX - 0.5f * WidthPx;
    Region.MinY    = CenterY - 0.5f * HeightPx;
    Region.MaxX    = CenterX + 0.5f * WidthPx;
    Region.MaxY    = CenterY + 0.5f * HeightPx;
    Region.Command = Command;
    OutHitRegions->push_back(Region);
}

void GraphicalInterfaceWidgets::AppendAuroraSilkWallpaper(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      OriginX,
    float                      OriginY,
    float                      WidthPx,
    float                      HeightPx,
    RgbaColor                  AccentTint)
{
    (void)AccentTint;
    PanelBoxParameters BaseCanvas {};
    BaseCanvas.CenterX        = OriginX + 0.5f * WidthPx;
    BaseCanvas.CenterY        = OriginY + 0.5f * HeightPx;
    BaseCanvas.WidthPx        = WidthPx;
    BaseCanvas.HeightPx       = HeightPx;
    BaseCanvas.CornerRadiusPx = 20.0f;
    BaseCanvas.Gradient       = BoxGradientDirection::VerticalLinear;
    BaseCanvas.PrimaryColor   = { 0.045f, 0.047f, 0.052f, 1.0f };
    BaseCanvas.SecondaryColor = { 0.030f, 0.032f, 0.036f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, BaseCanvas);

    // Subtle pure matte-obsidian studio dome (Ref 0bab2767 & Ref 4)
    PanelBoxParameters StudioCoreGlow {};
    StudioCoreGlow.CenterX        = OriginX + WidthPx * 0.50f;
    StudioCoreGlow.CenterY        = OriginY + HeightPx * 0.42f;
    StudioCoreGlow.WidthPx        = WidthPx * 0.84f;
    StudioCoreGlow.HeightPx       = HeightPx * 0.80f;
    StudioCoreGlow.CornerRadiusPx = HeightPx * 0.40f;
    StudioCoreGlow.Gradient       = BoxGradientDirection::RadialCenter;
    StudioCoreGlow.PrimaryColor   = { 0.088f, 0.092f, 0.100f, 0.34f };
    StudioCoreGlow.SecondaryColor = { 0.032f, 0.034f, 0.038f, 0.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, StudioCoreGlow);
}

void GraphicalInterfaceWidgets::AppendSurfaceContainer(
    InstrumentPrimitiveBuffer&        OutBuffer,
    const SurfaceContainerDescriptor& Descriptor)
{
    const float CornerR = std::min(Descriptor.CornerRadiusPx, 22.0f);
    if (Descriptor.ElevatedShadow)
    {
        PanelBoxParameters Shadow {};
        Shadow.CenterX        = Descriptor.CenterX;
        Shadow.CenterY        = Descriptor.CenterY + 3.0f;
        Shadow.WidthPx        = Descriptor.WidthPx + 2.0f;
        Shadow.HeightPx       = Descriptor.HeightPx + 2.0f;
        Shadow.CornerRadiusPx = CornerR + 1.0f;
        Shadow.PrimaryColor   = { 0.0f, 0.0f, 0.0f, 0.28f };
        Shadow.SecondaryColor = { 0.0f, 0.0f, 0.0f, 0.28f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Shadow);
    }

    const bool HasOutline = (Descriptor.OutlineThicknessPx > 0.01f);
    PanelBoxParameters Surface {};
    Surface.CenterX           = Descriptor.CenterX;
    Surface.CenterY           = Descriptor.CenterY;
    Surface.WidthPx           = Descriptor.WidthPx;
    Surface.HeightPx          = Descriptor.HeightPx;
    Surface.CornerRadiusPx    = CornerR;
    Surface.BorderThicknessPx = HasOutline ? Descriptor.OutlineThicknessPx : 1.0f;
    Surface.Gradient          = BoxGradientDirection::SolidFill;
    Surface.PrimaryColor      = Descriptor.PrimaryTint;
    Surface.SecondaryColor    = HasOutline ? Descriptor.SecondaryTint : RgbaColor{ 1.0f, 1.0f, 1.0f, 0.055f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Surface);
}

void GraphicalInterfaceWidgets::AppendCommandCapsule(
    InstrumentPrimitiveBuffer&         OutBuffer,
    std::vector<TouchHitRegion>* OutHitRegions,
    const ProceduralTypefaceSheet&     Typeface,
    HmiTouchCommand                    Command,
    const CommandCapsuleDescriptor&     Descriptor)
{
    RegisterInteractiveZone(
        OutHitRegions, Command,
        Descriptor.CenterX, Descriptor.CenterY,
        Descriptor.WidthPx, Descriptor.HeightPx);

    const float HoverLift = Descriptor.HoveredFocus ? 0.035f : 0.0f;
    RgbaColor FillTop {};
    RgbaColor FillBot {};
    RgbaColor TextCol {};
    float BorderPx = 1.0f;

    if (Descriptor.FilledPrimary)
    {
        FillTop  = { 0.92f + HoverLift * 0.5f, 0.93f + HoverLift * 0.5f, 0.95f + HoverLift * 0.5f, 1.0f };
        FillBot  = FillTop;
        BorderPx = 0.0f;
        TextCol  = { 0.05f, 0.06f, 0.08f, 1.0f };
    }
    else if (Descriptor.SelectedActive)
    {
        FillTop = { 0.145f + HoverLift, 0.150f + HoverLift, 0.165f + HoverLift, 1.0f };
        FillBot = { 1.0f, 1.0f, 1.0f, 0.14f };
        TextCol = { 0.96f, 0.97f, 0.99f, 1.0f };
    }
    else
    {
        FillTop = { 0.088f + HoverLift, 0.092f + HoverLift, 0.102f + HoverLift, 0.98f };
        FillBot = { 1.0f, 1.0f, 1.0f, Descriptor.HoveredFocus ? 0.15f : 0.065f };
        TextCol = { 0.78f, 0.80f, 0.85f, 0.95f };
    }

    PanelBoxParameters Capsule {};
    Capsule.CenterX           = Descriptor.CenterX;
    Capsule.CenterY           = Descriptor.CenterY;
    Capsule.WidthPx           = Descriptor.WidthPx;
    Capsule.HeightPx          = Descriptor.HeightPx;
    Capsule.CornerRadiusPx    = 0.5f * Descriptor.HeightPx;
    Capsule.BorderThicknessPx = BorderPx;
    Capsule.Gradient          = BoxGradientDirection::SolidFill;
    Capsule.PrimaryColor      = FillTop;
    Capsule.SecondaryColor    = FillBot;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Capsule);

    if (!Descriptor.LabelText.empty())
    {
        const float CleanScale = std::min(Descriptor.TextScalePx, 11.2f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Descriptor.LabelText,
            Descriptor.CenterX, Descriptor.CenterY,
            CleanScale, TextCol, TextHorizontalAlign::Center, 0.04f);
    }
}

void GraphicalInterfaceWidgets::AppendFilterChip(
    InstrumentPrimitiveBuffer&         OutBuffer,
    std::vector<TouchHitRegion>* OutHitRegions,
    const ProceduralTypefaceSheet&     Typeface,
    HmiTouchCommand                    Command,
    float                              CenterX,
    float                              CenterY,
    float                              WidthPx,
    float                              HeightPx,
    std::string_view                   LabelText,
    bool                               SelectedActive,
    bool                               HoveredFocus,
    RgbaColor                          AccentTint)
{
    (void)AccentTint;
    const float ChipH = std::min(HeightPx, 32.0f);
    RegisterInteractiveZone(OutHitRegions, Command, CenterX, CenterY, WidthPx, ChipH);

    const float HoverAdd = HoveredFocus ? 0.035f : 0.0f;
    PanelBoxParameters Chip {};
    Chip.CenterX           = CenterX;
    Chip.CenterY           = CenterY;
    Chip.WidthPx           = WidthPx;
    Chip.HeightPx          = ChipH;
    Chip.CornerRadiusPx    = 0.5f * ChipH;
    Chip.BorderThicknessPx = 1.0f;
    Chip.PrimaryColor      = SelectedActive
        ? RgbaColor{ 0.148f + HoverAdd, 0.154f + HoverAdd, 0.170f + HoverAdd, 1.0f }
        : RgbaColor{ 0.075f + HoverAdd, 0.078f + HoverAdd, 0.086f + HoverAdd, 0.96f };
    Chip.SecondaryColor    = SelectedActive
        ? RgbaColor{ 1.0f, 1.0f, 1.0f, 0.15f }
        : RgbaColor{ 1.0f, 1.0f, 1.0f, 0.065f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Chip);

    const RgbaColor TextTint = SelectedActive
        ? RgbaColor{ 0.96f, 0.97f, 0.99f, 1.0f }
        : RgbaColor{ 0.58f, 0.60f, 0.66f, 0.94f };

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, LabelText,
        CenterX, CenterY, 10.0f, TextTint, TextHorizontalAlign::Center, 0.04f);
}

void GraphicalInterfaceWidgets::AppendToggleSwitch(
    InstrumentPrimitiveBuffer&         OutBuffer,
    std::vector<TouchHitRegion>* OutHitRegions,
    HmiTouchCommand                    Command,
    const ToggleSwitchDescriptor&      Descriptor)
{
    RegisterInteractiveZone(OutHitRegions, Command, Descriptor.CenterX, Descriptor.CenterY, 60.0f, 36.0f);

    PanelBoxParameters Track {};
    Track.CenterX           = Descriptor.CenterX;
    Track.CenterY           = Descriptor.CenterY;
    Track.WidthPx           = 52.0f;
    Track.HeightPx          = 28.0f;
    Track.CornerRadiusPx    = 14.0f;
    Track.BorderThicknessPx = Descriptor.EngagedActive ? 0.0f : 1.8f;
    Track.PrimaryColor      = Descriptor.EngagedActive
        ? Descriptor.ActiveTrackTint
        : RgbaColor{ 0.17f, 0.20f, 0.26f, 1.0f };
    Track.SecondaryColor    = Descriptor.EngagedActive
        ? Track.PrimaryColor
        : RgbaColor{ 0.48f, 0.54f, 0.65f, 0.95f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Track);

    const float ThumbOffset = Descriptor.EngagedActive ? 12.0f : -12.0f;
    const float ThumbRadius = Descriptor.EngagedActive ? 10.5f : 8.0f;
    if (Descriptor.HoveredFocus)
    {
        AppendFilledDisc(
            OutBuffer, Descriptor.CenterX + ThumbOffset, Descriptor.CenterY, 16.0f,
            { Descriptor.ActiveTrackTint.Red, Descriptor.ActiveTrackTint.Green, Descriptor.ActiveTrackTint.Blue, 0.18f });
    }
    AppendFilledDisc(
        OutBuffer, Descriptor.CenterX + ThumbOffset, Descriptor.CenterY, ThumbRadius,
        Descriptor.EngagedActive
            ? RgbaColor{ 0.04f, 0.12f, 0.24f, 1.0f }
            : RgbaColor{ 0.64f, 0.70f, 0.80f, 1.0f });

    if (Descriptor.EngagedActive)
    {
        AppendCheckmarkSymbol(
            OutBuffer, Descriptor.CenterX + ThumbOffset, Descriptor.CenterY, 0.72f,
            Descriptor.ActiveTrackTint);
    }
}

void GraphicalInterfaceWidgets::AppendContinuousSlider(
    InstrumentPrimitiveBuffer&        OutBuffer,
    const ContinuousSliderDescriptor& Descriptor)
{
    const float Clamped01 = std::clamp(Descriptor.NormalizedFraction01, 0.0f, 1.0f);
    const float LeftX     = Descriptor.CenterX - 0.5f * Descriptor.TrackWidthPx;
    const float RightX    = Descriptor.CenterX + 0.5f * Descriptor.TrackWidthPx;
    const float KnobX     = LeftX + Descriptor.TrackWidthPx * Clamped01;

    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, LeftX, Descriptor.CenterY, RightX, Descriptor.CenterY,
        3.2f, { 0.20f, 0.24f, 0.32f, 1.0f }, 3.2f);

    if (Clamped01 > 0.01f)
    {
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, LeftX, Descriptor.CenterY, KnobX, Descriptor.CenterY,
            4.2f, Descriptor.ActiveTrackTint, 4.2f);
    }

    if (Descriptor.HoveredFocus)
    {
        AppendFilledDisc(
            OutBuffer, KnobX, Descriptor.CenterY, 15.0f,
            { Descriptor.ActiveTrackTint.Red, Descriptor.ActiveTrackTint.Green, Descriptor.ActiveTrackTint.Blue, 0.22f });
    }
    AppendFilledDisc(OutBuffer, KnobX, Descriptor.CenterY, 9.5f, Descriptor.ActiveTrackTint);
    AppendFilledDisc(OutBuffer, KnobX, Descriptor.CenterY, 4.0f, { 0.98f, 0.99f, 1.0f, 1.0f });
}

void GraphicalInterfaceWidgets::AppendSearchFieldCapsule(
    InstrumentPrimitiveBuffer&         OutBuffer,
    std::vector<TouchHitRegion>* OutHitRegions,
    const ProceduralTypefaceSheet&     Typeface,
    HmiTouchCommand                    Command,
    float                              CenterX,
    float                              CenterY,
    float                              WidthPx,
    float                              HeightPx,
    std::string_view                   PlaceholderText,
    bool                               HoveredFocus)
{
    const float H = std::min(HeightPx, 36.0f);
    RegisterInteractiveZone(OutHitRegions, Command, CenterX, CenterY, WidthPx, H);

    PanelBoxParameters SearchBox {};
    SearchBox.CenterX           = CenterX;
    SearchBox.CenterY           = CenterY;
    SearchBox.WidthPx           = WidthPx;
    SearchBox.HeightPx          = H;
    SearchBox.CornerRadiusPx    = 0.5f * H;
    SearchBox.BorderThicknessPx = 1.0f;
    SearchBox.PrimaryColor      = HoveredFocus
        ? RgbaColor{ 0.145f, 0.160f, 0.195f, 0.98f }
        : RgbaColor{ 0.105f, 0.116f, 0.142f, 0.96f };
    SearchBox.SecondaryColor    = HoveredFocus
        ? RgbaColor{ 0.42f, 0.64f, 0.96f, 0.55f }
        : RgbaColor{ 1.0f, 1.0f, 1.0f, 0.085f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, SearchBox);

    // Magnifying glass vector icon
    const float IconCx = CenterX - 0.5f * WidthPx + 19.0f;
    const float IconCy = CenterY - 0.5f;
    RadialArcParameters Lens {};
    Lens.CenterX          = IconCx;
    Lens.CenterY          = IconCy;
    Lens.InnerRadiusPx    = 4.2f;
    Lens.OuterRadiusPx    = 5.6f;
    Lens.StartAngleRad    = 0.0f;
    Lens.SweepAngleRad    = 2.0f * PiConst;
    Lens.RoundCapsEnabled = false;
    Lens.StartColor       = { 0.68f, 0.72f, 0.80f, 0.92f };
    Lens.EndColor         = Lens.StartColor;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, Lens);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, IconCx + 3.8f, IconCy + 3.8f, IconCx + 7.4f, IconCy + 7.4f,
        1.4f, { 0.68f, 0.72f, 0.80f, 0.92f }, 0.6f);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, PlaceholderText,
        CenterX - 0.5f * WidthPx + 35.0f, CenterY, 10.6f,
        { 0.64f, 0.68f, 0.76f, 0.90f }, TextHorizontalAlign::Left, 0.1f);
}

void GraphicalInterfaceWidgets::AppendDegreeTemperatureText(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          TemperatureCelsius,
    float                          CenterX,
    float                          CenterY,
    float                          FontSizePx,
    RgbaColor                      TextTint)
{
    char TempBuf[16] {};
    std::snprintf(TempBuf, sizeof(TempBuf), "%0.1f", TemperatureCelsius);
    const float RightAnchorX = CenterX + FontSizePx * 0.95f;
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, TempBuf,
        RightAnchorX, CenterY, FontSizePx, TextTint, TextHorizontalAlign::Right, 0.2f);

    RadialArcParameters DegRing {};
    DegRing.CenterX          = RightAnchorX + FontSizePx * 0.28f;
    DegRing.CenterY          = CenterY - FontSizePx * 0.26f;
    DegRing.InnerRadiusPx    = std::max(1.2f, FontSizePx * 0.09f);
    DegRing.OuterRadiusPx    = std::max(2.3f, FontSizePx * 0.165f);
    DegRing.StartAngleRad    = 0.0f;
    DegRing.SweepAngleRad    = 2.0f * PiConst;
    DegRing.RoundCapsEnabled = false;
    DegRing.StartColor       = TextTint;
    DegRing.EndColor         = TextTint;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, DegRing);
}

void GraphicalInterfaceWidgets::AppendRatingStarGraphic(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      CenterX,
    float                      CenterY,
    float                      OuterRadiusPx,
    RgbaColor                  StarTint)
{
    AppendFilledDisc(OutBuffer, CenterX, CenterY, OuterRadiusPx * 0.42f, StarTint);
    for (int Spoke = 0; Spoke < 5; ++Spoke)
    {
        const float Ang = (-90.0f + static_cast<float>(Spoke) * 72.0f) * DegToRad;
        AppendTaperedRay(
            OutBuffer,
            CenterX, CenterY,
            CenterX + std::cos(Ang) * OuterRadiusPx,
            CenterY + std::sin(Ang) * OuterRadiusPx,
            OuterRadiusPx * 0.36f, 0.4f, StarTint);
    }
}

void GraphicalInterfaceWidgets::AppendTopStatusHeaderBar(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    const TopStatusBarDescriptor&  Descriptor)
{
    const float BarHeight = 34.0f;
    const float MidY      = Descriptor.OriginY + 0.5f * BarHeight;
    const RgbaColor IconTint { 0.88f, 0.92f, 0.98f, 0.95f };

    PanelBoxParameters TopScrim {};
    TopScrim.CenterX        = Descriptor.OriginX + 0.5f * Descriptor.WidthPx;
    TopScrim.CenterY        = MidY;
    TopScrim.WidthPx        = Descriptor.WidthPx;
    TopScrim.HeightPx       = BarHeight;
    TopScrim.CornerRadiusPx = 0.0f;
    TopScrim.PrimaryColor   = { 0.032f, 0.034f, 0.038f, 0.92f };
    TopScrim.SecondaryColor = TopScrim.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, TopScrim);

    // Left: Clock + Date
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Descriptor.ClockText,
        Descriptor.OriginX + 22.0f, MidY, 10.4f, IconTint, TextHorizontalAlign::Left, 0.04f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Descriptor.DateText,
        Descriptor.OriginX + 74.0f, MidY, 9.6f,
        { 0.54f, 0.56f, 0.62f, 0.90f }, TextHorizontalAlign::Left, 0.04f);

    // Center subtle vehicle summary capsule
    if (!Descriptor.CenterStatusText.empty())
    {
        PanelBoxParameters StatusCapsule {};
        StatusCapsule.CenterX           = Descriptor.OriginX + 0.5f * Descriptor.WidthPx;
        StatusCapsule.CenterY           = MidY;
        StatusCapsule.WidthPx           = 196.0f;
        StatusCapsule.HeightPx          = 22.0f;
        StatusCapsule.CornerRadiusPx    = 11.0f;
        StatusCapsule.BorderThicknessPx = 1.0f;
        StatusCapsule.PrimaryColor      = { 0.082f, 0.085f, 0.094f, 0.94f };
        StatusCapsule.SecondaryColor    = { 1.0f, 1.0f, 1.0f, 0.06f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, StatusCapsule);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Descriptor.CenterStatusText,
            Descriptor.OriginX + 0.5f * Descriptor.WidthPx, MidY, 9.6f,
            { 0.78f, 0.80f, 0.85f, 0.94f }, TextHorizontalAlign::Center, 0.04f);
    }

    const float RightEdge = Descriptor.OriginX + Descriptor.WidthPx - 22.0f;

    // Right 1: Battery capsule + percentage
    char BatBuf[12] {};
    std::snprintf(BatBuf, sizeof(BatBuf), "%u%%", std::min(100u, Descriptor.BatteryPercent));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, BatBuf,
        RightEdge - 34.0f, MidY, 12.5f, IconTint, TextHorizontalAlign::Right, 0.2f);

    const float BatCx = RightEdge - 14.0f;
    PanelBoxParameters BatShell {};
    BatShell.CenterX           = BatCx;
    BatShell.CenterY           = MidY;
    BatShell.WidthPx           = 23.0f;
    BatShell.HeightPx          = 12.0f;
    BatShell.CornerRadiusPx    = 3.2f;
    BatShell.BorderThicknessPx = 1.3f;
    BatShell.PrimaryColor      = { 0.10f, 0.14f, 0.20f, 0.9f };
    BatShell.SecondaryColor    = IconTint;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, BatShell);

    PanelBoxParameters BatCap {};
    BatCap.CenterX        = BatCx + 12.8f;
    BatCap.CenterY        = MidY;
    BatCap.WidthPx        = 2.4f;
    BatCap.HeightPx       = 5.5f;
    BatCap.CornerRadiusPx = 1.0f;
    BatCap.PrimaryColor   = IconTint;
    BatCap.SecondaryColor = IconTint;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, BatCap);

    const float FillFrac = std::clamp(static_cast<float>(Descriptor.BatteryPercent) / 100.0f, 0.08f, 1.0f);
    const float FillW    = 18.0f * FillFrac;
    PanelBoxParameters BatFill {};
    BatFill.CenterX        = BatCx - 9.0f + 0.5f * FillW;
    BatFill.CenterY        = MidY;
    BatFill.WidthPx        = FillW;
    BatFill.HeightPx       = 7.6f;
    BatFill.CornerRadiusPx = 1.8f;
    BatFill.PrimaryColor   = { 0.42f, 0.92f, 0.66f, 1.0f };
    BatFill.SecondaryColor = BatFill.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, BatFill);

    // Right 2: Wi-Fi 3-arc fan
    if (Descriptor.WirelessConnected)
    {
        const float WifiCx = RightEdge - 86.0f;
        const float WifiCy = MidY + 5.0f;
        AppendFilledDisc(OutBuffer, WifiCx, WifiCy, 1.8f, IconTint);
        for (int Ring = 1; Ring <= 2; ++Ring)
        {
            RadialArcParameters WifiArc {};
            WifiArc.CenterX          = WifiCx;
            WifiArc.CenterY          = WifiCy;
            WifiArc.InnerRadiusPx    = static_cast<float>(Ring) * 4.2f;
            WifiArc.OuterRadiusPx    = static_cast<float>(Ring) * 4.2f + 1.6f;
            WifiArc.StartAngleRad    = -132.0f * DegToRad;
            WifiArc.SweepAngleRad    = 84.0f * DegToRad;
            WifiArc.RoundCapsEnabled = true;
            WifiArc.StartColor       = IconTint;
            WifiArc.EndColor         = IconTint;
            ModularGaugeComponents::AppendRadialArc(OutBuffer, WifiArc);
        }
    }

    // Right 3: 5G + 4 ascending cellular bars
    const float CellBaseX = RightEdge - 122.0f;
    for (uint32_t Bar = 0u; Bar < 4u; ++Bar)
    {
        const float BarH = 4.0f + static_cast<float>(Bar) * 2.6f;
        const float Bx   = CellBaseX + static_cast<float>(Bar) * 4.5f;
        const bool  Lit  = (Bar < Descriptor.CellularBars);
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, Bx, MidY + 5.5f, Bx, MidY + 5.5f - BarH,
            1.4f, Lit ? IconTint : RgbaColor{ 0.36f, 0.42f, 0.52f, 0.75f }, 0.8f);
    }
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "5G",
        CellBaseX - 8.0f, MidY, 11.5f,
        { 0.72f, 0.82f, 0.96f, 0.92f }, TextHorizontalAlign::Right, 0.1f);
}

void GraphicalInterfaceWidgets::AppendBottomNavigationDockBar(
    InstrumentPrimitiveBuffer&           OutBuffer,
    std::vector<TouchHitRegion>&   OutHitRegions,
    const ProceduralTypefaceSheet&       Typeface,
    const BottomNavigationBarDescriptor& Descriptor)
{
    const float MidY = Descriptor.OriginY + 0.5f * Descriptor.HeightPx;

    PanelBoxParameters BarSurface {};
    BarSurface.CenterX        = Descriptor.OriginX + 0.5f * Descriptor.WidthPx;
    BarSurface.CenterY        = MidY;
    BarSurface.WidthPx        = Descriptor.WidthPx;
    BarSurface.HeightPx       = Descriptor.HeightPx;
    BarSurface.CornerRadiusPx = 0.0f;
    BarSurface.PrimaryColor   = { 0.036f, 0.038f, 0.042f, 0.98f };
    BarSurface.SecondaryColor = { 0.030f, 0.032f, 0.036f, 0.99f };
    BarSurface.Gradient       = BoxGradientDirection::VerticalLinear;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, BarSurface);

    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer,
        Descriptor.OriginX, Descriptor.OriginY + 0.5f,
        Descriptor.OriginX + Descriptor.WidthPx, Descriptor.OriginY + 0.5f,
        0.7f, { 1.0f, 1.0f, 1.0f, 0.055f }, 0.0f);

    // Left: Driver Climate Capsule (- 20.5° +)
    PanelBoxParameters LeftClimateCapsule {};
    LeftClimateCapsule.CenterX           = Descriptor.OriginX + 124.0f;
    LeftClimateCapsule.CenterY           = MidY;
    LeftClimateCapsule.WidthPx           = 176.0f;
    LeftClimateCapsule.HeightPx          = 34.0f;
    LeftClimateCapsule.CornerRadiusPx    = 17.0f;
    LeftClimateCapsule.BorderThicknessPx = 1.0f;
    LeftClimateCapsule.PrimaryColor      = { 0.078f, 0.081f, 0.088f, 0.98f };
    LeftClimateCapsule.SecondaryColor    = { 1.0f, 1.0f, 1.0f, 0.055f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, LeftClimateCapsule);

    RegisterInteractiveZone(&OutHitRegions, HmiTouchCommand::DriverTempDown, Descriptor.OriginX + 60.0f, MidY, 44.0f, 36.0f);
    RegisterInteractiveZone(&OutHitRegions, HmiTouchCommand::DriverTempUp, Descriptor.OriginX + 188.0f, MidY, 44.0f, 36.0f);
    if (Descriptor.DriverDownHovered)
    {
        AppendFilledDisc(OutBuffer, Descriptor.OriginX + 60.0f, MidY, 13.5f, { 0.20f, 0.26f, 0.36f, 0.85f });
    }
    if (Descriptor.DriverUpHovered)
    {
        AppendFilledDisc(OutBuffer, Descriptor.OriginX + 188.0f, MidY, 13.5f, { 0.20f, 0.26f, 0.36f, 0.85f });
    }
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "-", Descriptor.OriginX + 60.0f, MidY, 14.5f,
        { 0.56f, 0.78f, 0.98f, 0.94f }, TextHorizontalAlign::Center);
    AppendDegreeTemperatureText(
        OutBuffer, Typeface, Descriptor.DriverTempCelsius,
        Descriptor.OriginX + 124.0f, MidY, 12.2f, { 0.94f, 0.96f, 0.99f, 1.0f });
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "+", Descriptor.OriginX + 188.0f, MidY, 14.0f,
        { 0.98f, 0.58f, 0.46f, 0.94f }, TextHorizontalAlign::Center);

    // Center: Authentic Android 3-Button System Navigation (Back ◁, Home ○, Recents ▢)
    const float CenterX  = Descriptor.OriginX + 0.5f * Descriptor.WidthPx;
    const float BackX    = CenterX - 108.0f;
    const float HomeX    = CenterX;
    const float RecentsX = CenterX + 108.0f;

    RegisterInteractiveZone(&OutHitRegions, HmiTouchCommand::AndroidNavigateBack, BackX, MidY, 84.0f, 44.0f);
    RegisterInteractiveZone(&OutHitRegions, HmiTouchCommand::OpenAppLauncherGrid, HomeX, MidY, 84.0f, 44.0f);
    RegisterInteractiveZone(&OutHitRegions, HmiTouchCommand::OpenRecentAppsOverview, RecentsX, MidY, 84.0f, 44.0f);

    auto AppendNavHighlight = [&](float BtnX, bool Active, bool Hovered)
    {
        if (!Active && !Hovered)
        {
            return;
        }
        PanelBoxParameters CapsuleHighlight {};
        CapsuleHighlight.CenterX           = BtnX;
        CapsuleHighlight.CenterY           = MidY;
        CapsuleHighlight.WidthPx           = 68.0f;
        CapsuleHighlight.HeightPx          = 34.0f;
        CapsuleHighlight.CornerRadiusPx    = 17.0f;
        CapsuleHighlight.BorderThicknessPx = Active ? 1.0f : 0.0f;
        CapsuleHighlight.PrimaryColor      = Active
            ? RgbaColor{ 0.145f, 0.150f, 0.165f, 0.98f }
            : RgbaColor{ 0.115f, 0.120f, 0.132f, 0.88f };
        CapsuleHighlight.SecondaryColor    = { 1.0f, 1.0f, 1.0f, Active ? 0.10f : 0.0f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, CapsuleHighlight);
    };

    AppendNavHighlight(BackX, false, Descriptor.BackHovered);
    AppendNavHighlight(HomeX, Descriptor.HomeActive, Descriptor.HomeHovered);
    AppendNavHighlight(RecentsX, Descriptor.RecentsActive, Descriptor.RecentsHovered);

    const RgbaColor NavIconCol { 0.90f, 0.94f, 1.00f, 0.96f };
    // 1. Android Back Triangle (◁)
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, BackX - 6.5f, MidY, BackX + 5.5f, MidY - 7.5f, 1.7f, NavIconCol, 0.9f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, BackX - 6.5f, MidY, BackX + 5.5f, MidY + 7.5f, 1.7f, NavIconCol, 0.9f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, BackX + 5.5f, MidY - 7.5f, BackX + 5.5f, MidY + 7.5f, 1.7f, NavIconCol, 0.9f);

    // 2. Android Home Concentric Circle (○)
    const RgbaColor ActiveNavWhite { 0.96f, 0.97f, 0.99f, 1.0f };
    RadialArcParameters HomeRing {};
    HomeRing.CenterX          = HomeX;
    HomeRing.CenterY          = MidY;
    HomeRing.InnerRadiusPx    = 7.8f;
    HomeRing.OuterRadiusPx    = 9.8f;
    HomeRing.StartAngleRad    = 0.0f;
    HomeRing.SweepAngleRad    = 2.0f * PiConst;
    HomeRing.RoundCapsEnabled = false;
    HomeRing.StartColor       = Descriptor.HomeActive ? ActiveNavWhite : NavIconCol;
    HomeRing.EndColor         = HomeRing.StartColor;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, HomeRing);
    AppendFilledDisc(
        OutBuffer, HomeX, MidY, 4.4f,
        Descriptor.HomeActive ? ActiveNavWhite : NavIconCol);

    // 3. Android Recents Rounded Square (▢)
    PanelBoxParameters RecentsSq {};
    RecentsSq.CenterX           = RecentsX;
    RecentsSq.CenterY           = MidY;
    RecentsSq.WidthPx           = 16.5f;
    RecentsSq.HeightPx          = 16.5f;
    RecentsSq.CornerRadiusPx    = 4.2f;
    RecentsSq.BorderThicknessPx = 2.0f;
    RecentsSq.PrimaryColor      = { 0.06f, 0.06f, 0.07f, 0.0f };
    RecentsSq.SecondaryColor    = Descriptor.RecentsActive ? ActiveNavWhite : NavIconCol;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, RecentsSq);

    // Right: Fan speed capsule + Passenger Climate Pill
    char FanBuf[16] {};
    std::snprintf(FanBuf, sizeof(FanBuf), "Fan %u", Descriptor.CabinFanLevel);
    CommandCapsuleDescriptor FanCapsule {};
    FanCapsule.CenterX      = Descriptor.OriginX + Descriptor.WidthPx - 266.0f;
    FanCapsule.CenterY      = MidY;
    FanCapsule.WidthPx      = 72.0f;
    FanCapsule.HeightPx     = 32.0f;
    FanCapsule.LabelText    = FanBuf;
    FanCapsule.HoveredFocus = Descriptor.FanHovered;
    FanCapsule.AccentTint   = Descriptor.AccentTint;
    FanCapsule.TextScalePx  = 10.2f;
    AppendCommandCapsule(OutBuffer, &OutHitRegions, Typeface, HmiTouchCommand::FanSpeedStep, FanCapsule);

    const float RightClimCx = Descriptor.OriginX + Descriptor.WidthPx - 124.0f;
    PanelBoxParameters RightClimateCapsule = LeftClimateCapsule;
    RightClimateCapsule.CenterX = RightClimCx;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, RightClimateCapsule);

    RegisterInteractiveZone(&OutHitRegions, HmiTouchCommand::PassengerTempDown, RightClimCx - 64.0f, MidY, 44.0f, 36.0f);
    RegisterInteractiveZone(&OutHitRegions, HmiTouchCommand::PassengerTempUp, RightClimCx + 64.0f, MidY, 44.0f, 36.0f);
    if (Descriptor.PassengerDownHovered)
    {
        AppendFilledDisc(OutBuffer, RightClimCx - 64.0f, MidY, 13.5f, { 0.20f, 0.26f, 0.36f, 0.85f });
    }
    if (Descriptor.PassengerUpHovered)
    {
        AppendFilledDisc(OutBuffer, RightClimCx + 64.0f, MidY, 13.5f, { 0.20f, 0.26f, 0.36f, 0.85f });
    }
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "-", RightClimCx - 64.0f, MidY, 14.5f,
        { 0.56f, 0.78f, 0.98f, 0.94f }, TextHorizontalAlign::Center);
    AppendDegreeTemperatureText(
        OutBuffer, Typeface, Descriptor.PassengerTempCelsius,
        RightClimCx, MidY, 12.2f, { 0.94f, 0.96f, 0.99f, 1.0f });
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "+", RightClimCx + 64.0f, MidY, 14.0f,
        { 0.98f, 0.58f, 0.46f, 0.94f }, TextHorizontalAlign::Center);
}

void GraphicalInterfaceWidgets::AppendApplicationTopBar(
    InstrumentPrimitiveBuffer&         OutBuffer,
    std::vector<TouchHitRegion>& OutHitRegions,
    const ProceduralTypefaceSheet&     Typeface,
    float                              OriginX,
    float                              OriginY,
    float                              WidthPx,
    std::string_view                   TitleText,
    std::string_view                   SubtitleText,
    bool                               BackHovered,
    RgbaColor                          AccentTint)
{
    const float MidY   = OriginY + 20.0f;
    const float BackCx = OriginX + 18.0f;

    RegisterInteractiveZone(&OutHitRegions, HmiTouchCommand::AndroidNavigateBack, BackCx, MidY, 38.0f, 36.0f);
    AppendFilledDisc(
        OutBuffer, BackCx, MidY, 15.5f,
        BackHovered ? RgbaColor{ 0.18f, 0.21f, 0.27f, 0.98f } : RgbaColor{ 0.115f, 0.125f, 0.150f, 0.95f });
    ModularGaugeComponents::AppendChevronSignal(
        OutBuffer, BackCx + 1.5f, MidY, 5.2f, 1.8f, 3.6f, PiConst, 0.0f,
        { 0.92f, 0.95f, 1.00f, 1.0f });

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, TitleText,
        OriginX + 44.0f, MidY, 14.5f, { 0.96f, 0.97f, 0.99f, 1.0f }, TextHorizontalAlign::Left, 0.12f);

    if (!SubtitleText.empty())
    {
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, SubtitleText,
            OriginX + WidthPx - 6.0f, MidY, 10.0f,
            { AccentTint.Red * 0.40f + 0.50f, AccentTint.Green * 0.40f + 0.50f, AccentTint.Blue * 0.40f + 0.52f, 0.86f },
            TextHorizontalAlign::Right, 0.1f);
    }
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, OriginX, OriginY + 42.0f, OriginX + WidthPx, OriginY + 42.0f,
        0.8f, { 1.0f, 1.0f, 1.0f, 0.065f }, 0.0f);
}

void GraphicalInterfaceWidgets::AppendSquircleApplicationIcon(
    InstrumentPrimitiveBuffer&         OutBuffer,
    std::vector<TouchHitRegion>* OutHitRegions,
    const ProceduralTypefaceSheet&     Typeface,
    HmiTouchCommand                    Command,
    const SquircleIconDescriptor&      Descriptor)
{
    const float HitHeight = Descriptor.CaptionText.empty()
        ? Descriptor.DimensionPx + 8.0f
        : Descriptor.DimensionPx + 38.0f;
    const float HitCy = Descriptor.CaptionText.empty()
        ? Descriptor.CenterY
        : Descriptor.CenterY + 12.0f;
    RegisterInteractiveZone(
        OutHitRegions, Command,
        Descriptor.CenterX, HitCy, Descriptor.DimensionPx + 24.0f, HitHeight);

    const float Dim = Descriptor.HoveredFocus ? (Descriptor.DimensionPx * 1.05f) : Descriptor.DimensionPx;
    const float S   = Dim / 76.0f;
    const float Cx  = Descriptor.CenterX;
    const float Cy  = Descriptor.CenterY;

    // Soft drop shadow
    PanelBoxParameters Shadow {};
    Shadow.CenterX        = Cx;
    Shadow.CenterY        = Cy + 4.5f * S;
    Shadow.WidthPx        = Dim + 2.0f;
    Shadow.HeightPx       = Dim + 2.0f;
    Shadow.CornerRadiusPx = Dim * 0.285f;
    Shadow.PrimaryColor   = { 0.0f, 0.0f, 0.0f, 0.34f };
    Shadow.SecondaryColor = Shadow.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Shadow);

    const auto& Grad = kApplicationIconGradients[static_cast<size_t>(Descriptor.Motif) % kApplicationIconGradients.size()];
    PanelBoxParameters Squircle {};
    Squircle.CenterX           = Cx;
    Squircle.CenterY           = Cy;
    Squircle.WidthPx           = Dim;
    Squircle.HeightPx          = Dim;
    Squircle.CornerRadiusPx    = Dim * 0.285f;
    Squircle.BorderThicknessPx = Descriptor.HoveredFocus ? 1.8f : 0.0f;
    Squircle.Gradient          = BoxGradientDirection::VerticalLinear;
    Squircle.PrimaryColor      = Grad.TopLeftTint;
    Squircle.SecondaryColor    = Grad.BottomRightTint;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Squircle);

    const RgbaColor PureWhite { 0.98f, 0.99f, 1.00f, 1.0f };
    const RgbaColor SoftWhite { 0.92f, 0.95f, 1.00f, 0.82f };

    switch (Descriptor.Motif)
    {
        case ApplicationIconMotif::RoutePin:
        {
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 18.0f * S, Cy + 14.0f * S, Cx + 16.0f * S, Cy - 14.0f * S,
                4.2f * S, { 0.98f, 0.84f, 0.24f, 0.95f }, 1.2f);
            AppendFilledDisc(OutBuffer, Cx + 2.0f * S, Cy - 6.0f * S, 13.0f * S, { 0.96f, 0.26f, 0.24f, 1.0f });
            AppendTaperedRay(
                OutBuffer, Cx + 2.0f * S, Cy - 2.0f * S, Cx + 2.0f * S, Cy + 18.0f * S,
                11.0f * S, 1.2f * S, { 0.96f, 0.26f, 0.24f, 1.0f });
            AppendFilledDisc(OutBuffer, Cx + 2.0f * S, Cy - 6.0f * S, 5.2f * S, PureWhite);
            break;
        }
        case ApplicationIconMotif::VehicleSliders:
        {
            // Three clean Material tuning sliders
            for (int Row = -1; Row <= 1; ++Row)
            {
                const float Ry    = Cy + static_cast<float>(Row) * 12.0f * S;
                const float KnobX = Cx + ((Row == 0) ? 9.0f : -8.0f) * S;
                ModularGaugeComponents::AppendOrientedBar(
                    OutBuffer, Cx - 18.0f * S, Ry, Cx + 18.0f * S, Ry, 2.2f * S, SoftWhite, 1.0f);
                AppendFilledDisc(OutBuffer, KnobX, Ry, 4.8f * S, { 0.46f, 0.84f, 1.00f, 1.0f });
            }
            break;
        }
        case ApplicationIconMotif::PrismMarket:
        {
            // Vibrant 4-color Google Play triangle prism
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 12.0f * S, Cy - 17.0f * S, Cx - 12.0f * S, Cy + 17.0f * S,
                4.5f * S, { 0.16f, 0.56f, 0.98f, 1.0f }, 1.5f);
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 12.0f * S, Cy - 17.0f * S, Cx + 17.0f * S, Cy,
                4.5f * S, { 0.14f, 0.78f, 0.46f, 1.0f }, 1.5f);
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 12.0f * S, Cy + 17.0f * S, Cx + 17.0f * S, Cy,
                4.5f * S, { 0.98f, 0.28f, 0.30f, 1.0f }, 1.5f);
            AppendFilledDisc(OutBuffer, Cx + 11.0f * S, Cy, 5.2f * S, { 1.00f, 0.78f, 0.16f, 1.0f });
            break;
        }
        case ApplicationIconMotif::EditorialLayers:
        {
            PanelBoxParameters Sheet {};
            Sheet.CenterX        = Cx;
            Sheet.CenterY        = Cy;
            Sheet.WidthPx        = 38.0f * S;
            Sheet.HeightPx       = 40.0f * S;
            Sheet.CornerRadiusPx = 8.0f * S;
            Sheet.PrimaryColor   = PureWhite;
            Sheet.SecondaryColor = PureWhite;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Sheet);

            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 11.0f * S, Cy - 10.0f * S, Cx + 11.0f * S, Cy - 10.0f * S,
                3.0f * S, { 0.92f, 0.24f, 0.36f, 1.0f }, 1.0f);
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 11.0f * S, Cy, Cx + 11.0f * S, Cy,
                2.0f * S, { 0.30f, 0.36f, 0.48f, 0.9f }, 1.0f);
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 11.0f * S, Cy + 9.0f * S, Cx + 5.0f * S, Cy + 9.0f * S,
                2.0f * S, { 0.30f, 0.36f, 0.48f, 0.9f }, 1.0f);
            break;
        }
        case ApplicationIconMotif::ArcadeGamepad:
        {
            PanelBoxParameters Pad {};
            Pad.CenterX        = Cx;
            Pad.CenterY        = Cy + 2.0f * S;
            Pad.WidthPx        = 44.0f * S;
            Pad.HeightPx       = 26.0f * S;
            Pad.CornerRadiusPx = 12.0f * S;
            Pad.PrimaryColor   = PureWhite;
            Pad.SecondaryColor = PureWhite;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Pad);

            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 15.0f * S, Cy + 2.0f * S, Cx - 7.0f * S, Cy + 2.0f * S,
                2.0f * S, { 0.36f, 0.18f, 0.78f, 1.0f }, 0.5f);
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 11.0f * S, Cy - 2.0f * S, Cx - 11.0f * S, Cy + 6.0f * S,
                2.0f * S, { 0.36f, 0.18f, 0.78f, 1.0f }, 0.5f);
            AppendFilledDisc(OutBuffer, Cx + 9.0f * S, Cy - 1.0f * S, 2.6f * S, { 0.96f, 0.28f, 0.42f, 1.0f });
            AppendFilledDisc(OutBuffer, Cx + 14.0f * S, Cy + 4.0f * S, 2.6f * S, { 0.18f, 0.68f, 0.98f, 1.0f });
            break;
        }
        case ApplicationIconMotif::HeadphoneAudio:
        {
            RadialArcParameters Band {};
            Band.CenterX          = Cx;
            Band.CenterY          = Cy + 2.0f * S;
            Band.InnerRadiusPx    = 14.5f * S;
            Band.OuterRadiusPx    = 18.5f * S;
            Band.StartAngleRad    = -180.0f * DegToRad;
            Band.SweepAngleRad    = 180.0f * DegToRad;
            Band.RoundCapsEnabled = true;
            Band.StartColor       = PureWhite;
            Band.EndColor         = PureWhite;
            ModularGaugeComponents::AppendRadialArc(OutBuffer, Band);

            for (float Side : { -16.0f, 16.0f })
            {
                PanelBoxParameters Cup {};
                Cup.CenterX        = Cx + Side * S;
                Cup.CenterY        = Cy + 8.0f * S;
                Cup.WidthPx        = 9.0f * S;
                Cup.HeightPx       = 16.0f * S;
                Cup.CornerRadiusPx = 4.5f * S;
                Cup.PrimaryColor   = PureWhite;
                Cup.SecondaryColor = PureWhite;
                ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Cup);
            }
            break;
        }
        case ApplicationIconMotif::RadioDial:
        {
            PanelBoxParameters Body {};
            Body.CenterX        = Cx;
            Body.CenterY        = Cy + 5.0f * S;
            Body.WidthPx        = 42.0f * S;
            Body.HeightPx       = 28.0f * S;
            Body.CornerRadiusPx = 7.0f * S;
            Body.PrimaryColor   = PureWhite;
            Body.SecondaryColor = PureWhite;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Body);

            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 12.0f * S, Cy - 9.0f * S, Cx + 12.0f * S, Cy - 18.0f * S,
                2.0f * S, PureWhite, 0.8f);
            AppendFilledDisc(OutBuffer, Cx + 10.0f * S, Cy + 5.0f * S, 6.5f * S, { 0.90f, 0.34f, 0.16f, 1.0f });
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 14.0f * S, Cy + 2.0f * S, Cx - 2.0f * S, Cy + 2.0f * S,
                1.8f * S, { 0.90f, 0.34f, 0.16f, 1.0f }, 0.5f);
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 14.0f * S, Cy + 8.0f * S, Cx - 2.0f * S, Cy + 8.0f * S,
                1.8f * S, { 0.90f, 0.34f, 0.16f, 1.0f }, 0.5f);
            break;
        }
        case ApplicationIconMotif::ClimateBreeze:
        {
            AppendFilledDisc(OutBuffer, Cx, Cy, 5.5f * S, PureWhite);
            for (int Blade = 0; Blade < 4; ++Blade)
            {
                const float Ang = static_cast<float>(Blade) * 90.0f * DegToRad + 0.35f;
                AppendTaperedRay(
                    OutBuffer, Cx, Cy,
                    Cx + std::cos(Ang) * 19.0f * S,
                    Cy + std::sin(Ang) * 19.0f * S,
                    5.5f * S, 2.0f * S, PureWhite);
            }
            break;
        }
        case ApplicationIconMotif::FolderDirectory:
        {
            PanelBoxParameters Tab {};
            Tab.CenterX        = Cx - 9.0f * S;
            Tab.CenterY        = Cy - 11.0f * S;
            Tab.WidthPx        = 20.0f * S;
            Tab.HeightPx       = 10.0f * S;
            Tab.CornerRadiusPx = 4.0f * S;
            Tab.PrimaryColor   = SoftWhite;
            Tab.SecondaryColor = SoftWhite;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Tab);

            PanelBoxParameters Folder {};
            Folder.CenterX        = Cx;
            Folder.CenterY        = Cy + 3.0f * S;
            Folder.WidthPx        = 42.0f * S;
            Folder.HeightPx       = 28.0f * S;
            Folder.CornerRadiusPx = 6.5f * S;
            Folder.PrimaryColor   = PureWhite;
            Folder.SecondaryColor = PureWhite;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Folder);
            break;
        }
        case ApplicationIconMotif::AppearanceSwatches:
        {
            AppendFilledDisc(OutBuffer, Cx - 8.0f * S, Cy - 6.0f * S, 10.5f * S, { 0.36f, 0.86f, 1.00f, 0.95f });
            AppendFilledDisc(OutBuffer, Cx + 9.0f * S, Cy - 4.0f * S, 10.5f * S, { 1.00f, 0.82f, 0.28f, 0.95f });
            AppendFilledDisc(OutBuffer, Cx, Cy + 9.0f * S, 10.5f * S, PureWhite);
            break;
        }
        case ApplicationIconMotif::CameraAperture:
        {
            RadialArcParameters OuterRing {};
            OuterRing.CenterX          = Cx;
            OuterRing.CenterY          = Cy;
            OuterRing.InnerRadiusPx    = 14.0f * S;
            OuterRing.OuterRadiusPx    = 19.5f * S;
            OuterRing.StartAngleRad    = 0.0f;
            OuterRing.SweepAngleRad    = 2.0f * PiConst;
            OuterRing.RoundCapsEnabled = false;
            OuterRing.StartColor       = SoftWhite;
            OuterRing.EndColor         = SoftWhite;
            ModularGaugeComponents::AppendRadialArc(OutBuffer, OuterRing);
            AppendFilledDisc(OutBuffer, Cx, Cy, 9.5f * S, { 0.26f, 0.68f, 1.00f, 1.0f });
            AppendFilledDisc(OutBuffer, Cx - 3.5f * S, Cy - 3.5f * S, 2.8f * S, PureWhite);
            break;
        }
        case ApplicationIconMotif::ChronoGauge:
        {
            RadialArcParameters Arc {};
            Arc.CenterX          = Cx;
            Arc.CenterY          = Cy + 3.0f * S;
            Arc.InnerRadiusPx    = 15.0f * S;
            Arc.OuterRadiusPx    = 19.5f * S;
            Arc.StartAngleRad    = 140.0f * DegToRad;
            Arc.SweepAngleRad    = 260.0f * DegToRad;
            Arc.RoundCapsEnabled = true;
            Arc.StartColor       = PureWhite;
            Arc.EndColor         = PureWhite;
            ModularGaugeComponents::AppendRadialArc(OutBuffer, Arc);
            AppendTaperedRay(
                OutBuffer, Cx, Cy + 3.0f * S, Cx + 12.0f * S, Cy - 9.0f * S,
                3.2f * S, 1.0f * S, { 1.00f, 0.86f, 0.30f, 1.0f });
            break;
        }
        case ApplicationIconMotif::WeatherSunCloud:
        {
            AppendFilledDisc(OutBuffer, Cx + 7.0f * S, Cy - 7.0f * S, 9.5f * S, { 1.00f, 0.82f, 0.22f, 1.0f });
            PanelBoxParameters Cloud {};
            Cloud.CenterX        = Cx - 2.0f * S;
            Cloud.CenterY        = Cy + 6.0f * S;
            Cloud.WidthPx        = 34.0f * S;
            Cloud.HeightPx       = 16.0f * S;
            Cloud.CornerRadiusPx = 8.0f * S;
            Cloud.PrimaryColor   = PureWhite;
            Cloud.SecondaryColor = PureWhite;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Cloud);
            AppendFilledDisc(OutBuffer, Cx - 6.0f * S, Cy - 1.0f * S, 9.0f * S, PureWhite);
            break;
        }
        case ApplicationIconMotif::VideoCinema:
        {
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 8.0f * S, Cy - 12.0f * S, Cx - 8.0f * S, Cy + 12.0f * S, 3.2f * S, PureWhite, 1.0f);
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 8.0f * S, Cy - 12.0f * S, Cx + 12.0f * S, Cy, 3.2f * S, PureWhite, 1.0f);
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 8.0f * S, Cy + 12.0f * S, Cx + 12.0f * S, Cy, 3.2f * S, PureWhite, 1.0f);
            break;
        }
        case ApplicationIconMotif::ChargingBolt:
        {
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx + 4.0f * S, Cy - 16.0f * S, Cx - 7.0f * S, Cy + 1.0f * S, 3.2f * S, PureWhite, 1.0f);
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 7.0f * S, Cy + 1.0f * S, Cx + 6.0f * S, Cy + 1.0f * S, 2.8f * S, PureWhite, 1.0f);
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx + 6.0f * S, Cy + 1.0f * S, Cx - 4.0f * S, Cy + 16.0f * S, 3.2f * S, PureWhite, 1.0f);
            break;
        }
        case ApplicationIconMotif::AppDrawerDots:
        {
            for (int Row = -1; Row <= 1; ++Row)
            {
                for (int Col = -1; Col <= 1; ++Col)
                {
                    AppendFilledDisc(
                        OutBuffer,
                        Cx + static_cast<float>(Col) * 11.5f * S,
                        Cy + static_cast<float>(Row) * 11.5f * S,
                        3.4f * S, PureWhite);
                }
            }
            break;
        }
        case ApplicationIconMotif::MessengerBubble:
        {
            // White speech bubble + lower-left tail + Messenger horizontal lightning zigzag in azure
            PanelBoxParameters Bubble {};
            Bubble.CenterX        = Cx;
            Bubble.CenterY        = Cy - 1.5f * S;
            Bubble.WidthPx        = 38.0f * S;
            Bubble.HeightPx       = 33.0f * S;
            Bubble.CornerRadiusPx = 16.5f * S;
            Bubble.PrimaryColor   = PureWhite;
            Bubble.SecondaryColor = PureWhite;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Bubble);
            AppendTaperedRay(
                OutBuffer, Cx - 8.5f * S, Cy + 10.0f * S, Cx - 13.5f * S, Cy + 19.5f * S,
                5.5f * S, 1.0f * S, PureWhite);
            const RgbaColor BoltTint { 0.00f, 0.48f, 0.98f, 1.0f };
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 10.5f * S, Cy + 2.5f * S, Cx - 1.5f * S, Cy - 4.5f * S, 2.8f * S, BoltTint, 0.8f);
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx - 1.5f * S, Cy - 4.5f * S, Cx + 2.2f * S, Cy + 1.5f * S, 2.6f * S, BoltTint, 0.8f);
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Cx + 2.2f * S, Cy + 1.5f * S, Cx + 10.8f * S, Cy - 4.8f * S, 2.8f * S, BoltTint, 0.8f);
            break;
        }
        case ApplicationIconMotif::RadarShield:
        default:
        {
            RadialArcParameters Pulse {};
            Pulse.CenterX          = Cx;
            Pulse.CenterY          = Cy;
            Pulse.InnerRadiusPx    = 13.0f * S;
            Pulse.OuterRadiusPx    = 17.5f * S;
            Pulse.StartAngleRad    = 0.0f;
            Pulse.SweepAngleRad    = 2.0f * PiConst;
            Pulse.RoundCapsEnabled = false;
            Pulse.StartColor       = SoftWhite;
            Pulse.EndColor         = SoftWhite;
            ModularGaugeComponents::AppendRadialArc(OutBuffer, Pulse);
            AppendCheckmarkSymbol(OutBuffer, Cx, Cy, 1.15f * S, PureWhite);
            break;
        }
    }

    if (Descriptor.NotificationDot)
    {
        AppendFilledDisc(
            OutBuffer, Cx + 0.38f * Dim, Cy - 0.38f * Dim, 6.0f * S,
            { 0.98f, 0.32f, 0.36f, 1.0f });
    }

    if (!Descriptor.CaptionText.empty())
    {
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Descriptor.CaptionText,
            Cx, Cy + 0.5f * Descriptor.DimensionPx + 15.0f,
            10.2f, { 0.88f, 0.91f, 0.96f, 0.94f }, TextHorizontalAlign::Center, 0.1f);
    }
}

void GraphicalInterfaceWidgets::AppendTopDownSportsCarGraphic(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      CenterX,
    float                      CenterY,
    float                      CarWidthPx,
    float                      CarLengthPx,
    RgbaColor                  BodyPrimaryTint,
    RgbaColor                  BodySecondaryTint,
    bool                       HeadlampsLit,
    bool                       TaillightsLit)
{
    const float W = CarWidthPx;
    const float L = CarLengthPx;

    // Ground shadow
    PanelBoxParameters Shadow {};
    Shadow.CenterX        = CenterX;
    Shadow.CenterY        = CenterY + 4.0f;
    Shadow.WidthPx        = W * 1.12f;
    Shadow.HeightPx       = L * 1.04f;
    Shadow.CornerRadiusPx = W * 0.44f;
    Shadow.PrimaryColor   = { 0.0f, 0.0f, 0.0f, 0.42f };
    Shadow.SecondaryColor = Shadow.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Shadow);

    // 4 Wide alloy tires protruding slightly from wheel arches
    for (float Side : { -0.49f, 0.49f })
    {
        for (float Axle : { -0.29f, 0.30f })
        {
            PanelBoxParameters Tire {};
            Tire.CenterX        = CenterX + Side * W;
            Tire.CenterY        = CenterY + Axle * L;
            Tire.WidthPx        = W * 0.16f;
            Tire.HeightPx       = L * 0.20f;
            Tire.CornerRadiusPx = W * 0.05f;
            Tire.PrimaryColor   = { 0.08f, 0.09f, 0.12f, 1.0f };
            Tire.SecondaryColor = Tire.PrimaryColor;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Tire);
        }
    }

    // Front carbon splitter
    PanelBoxParameters Splitter {};
    Splitter.CenterX        = CenterX;
    Splitter.CenterY        = CenterY - L * 0.47f;
    Splitter.WidthPx        = W * 0.84f;
    Splitter.HeightPx       = L * 0.12f;
    Splitter.CornerRadiusPx = W * 0.24f;
    Splitter.PrimaryColor   = { 0.12f, 0.14f, 0.18f, 1.0f };
    Splitter.SecondaryColor = Splitter.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Splitter);

    // Sculpted main fuselage + flared rear haunches
    PanelBoxParameters RearHaunch {};
    RearHaunch.CenterX        = CenterX;
    RearHaunch.CenterY        = CenterY + L * 0.14f;
    RearHaunch.WidthPx        = W * 0.98f;
    RearHaunch.HeightPx       = L * 0.68f;
    RearHaunch.CornerRadiusPx = W * 0.36f;
    RearHaunch.Gradient       = BoxGradientDirection::VerticalLinear;
    RearHaunch.PrimaryColor   = BodyPrimaryTint;
    RearHaunch.SecondaryColor = BodySecondaryTint;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, RearHaunch);

    PanelBoxParameters FrontNose {};
    FrontNose.CenterX        = CenterX;
    FrontNose.CenterY        = CenterY - L * 0.16f;
    FrontNose.WidthPx        = W * 0.90f;
    FrontNose.HeightPx       = L * 0.66f;
    FrontNose.CornerRadiusPx = W * 0.38f;
    FrontNose.Gradient       = BoxGradientDirection::VerticalLinear;
    FrontNose.PrimaryColor   = BodyPrimaryTint;
    FrontNose.SecondaryColor = BodySecondaryTint;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, FrontNose);

    // Dark panoramic glasshouse canopy + windshield
    PanelBoxParameters Canopy {};
    Canopy.CenterX        = CenterX;
    Canopy.CenterY        = CenterY + L * 0.03f;
    Canopy.WidthPx        = W * 0.66f;
    Canopy.HeightPx       = L * 0.48f;
    Canopy.CornerRadiusPx = W * 0.26f;
    Canopy.Gradient       = BoxGradientDirection::VerticalLinear;
    Canopy.PrimaryColor   = { 0.06f, 0.08f, 0.13f, 0.96f };
    Canopy.SecondaryColor = { 0.12f, 0.16f, 0.24f, 0.94f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Canopy);

    // Hood aero creases
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX - W * 0.22f, CenterY - L * 0.40f, CenterX - W * 0.16f, CenterY - L * 0.20f,
        1.1f, { 1.0f, 1.0f, 1.0f, 0.22f }, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX + W * 0.22f, CenterY - L * 0.40f, CenterX + W * 0.16f, CenterY - L * 0.20f,
        1.1f, { 1.0f, 1.0f, 1.0f, 0.22f }, 0.0f);

    if (HeadlampsLit)
    {
        for (float Side : { -0.29f, 0.29f })
        {
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer,
                CenterX + Side * W, CenterY - L * 0.44f,
                CenterX + Side * 0.78f * W, CenterY - L * 0.38f,
                2.2f, { 0.92f, 0.97f, 1.00f, 1.0f }, 5.0f);
        }
    }

    if (TaillightsLit)
    {
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer,
            CenterX - W * 0.36f, CenterY + L * 0.45f,
            CenterX + W * 0.36f, CenterY + L * 0.45f,
            2.4f, { 1.00f, 0.18f, 0.24f, 1.0f }, 6.5f);
    }
}

void GraphicalInterfaceWidgets::AppendVehicleLightingIllustration(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    float                          WidthPx,
    float                          HeightPx,
    ExteriorHeadlampMode           HeadlampMode,
    bool                           AmberSignatureEnabled,
    bool                           WelcomeCarpetEnabled,
    RgbaColor                      CabinAmbientTint)
{
    SurfaceContainerDescriptor ShowcaseBox {};
    ShowcaseBox.CenterX        = CenterX;
    ShowcaseBox.CenterY        = CenterY;
    ShowcaseBox.WidthPx        = WidthPx;
    ShowcaseBox.HeightPx       = HeightPx;
    ShowcaseBox.CornerRadiusPx = 26.0f;
    ShowcaseBox.PrimaryTint    = { 0.075f, 0.092f, 0.132f, 0.98f };
    ShowcaseBox.SecondaryTint  = { 0.045f, 0.056f, 0.082f, 1.00f };
    AppendSurfaceContainer(OutBuffer, ShowcaseBox);

    // Subtle floor studio reflection ellipse
    PanelBoxParameters FloorGlow {};
    FloorGlow.CenterX        = CenterX + 40.0f;
    FloorGlow.CenterY        = CenterY + 6.0f;
    FloorGlow.WidthPx        = 460.0f;
    FloorGlow.HeightPx       = 210.0f;
    FloorGlow.CornerRadiusPx = 105.0f;
    FloorGlow.Gradient       = BoxGradientDirection::RadialCenter;
    FloorGlow.PrimaryColor   = { CabinAmbientTint.Red * 0.25f, CabinAmbientTint.Green * 0.25f, CabinAmbientTint.Blue * 0.28f, 0.34f };
    FloorGlow.SecondaryColor = { 0.04f, 0.05f, 0.08f, 0.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, FloorGlow);

    // Horizontal top-down Grand Tourer oriented facing LEFT (-X) so headlight beams sweep left!
    const float CarCx = CenterX + 84.0f;
    const float CarCy = CenterY + 4.0f;

    // Volumetric headlamp cones projecting to the left
    if (HeadlampMode != ExteriorHeadlampMode::Off)
    {
        const float ReachPx = (HeadlampMode == ExteriorHeadlampMode::LowBeam)
            ? 155.0f
            : ((HeadlampMode == ExteriorHeadlampMode::MatrixAuto) ? 245.0f : 320.0f);
        const RgbaColor BeamTint = (HeadlampMode == ExteriorHeadlampMode::LaserHigh)
            ? RgbaColor{ 0.56f, 0.86f, 1.00f, 0.42f }
            : RgbaColor{ 0.84f, 0.93f, 1.00f, 0.34f };

        for (float LampOffY : { -30.0f, 30.0f })
        {
            AppendTaperedRay(
                OutBuffer,
                CarCx - 126.0f, CarCy + LampOffY,
                CarCx - 126.0f - ReachPx, CarCy + LampOffY * 2.15f,
                9.0f, 36.0f, BeamTint);
            if (HeadlampMode == ExteriorHeadlampMode::LaserHigh)
            {
                AppendTaperedRay(
                    OutBuffer,
                    CarCx - 126.0f, CarCy + LampOffY,
                    CarCx - 126.0f - ReachPx * 0.94f, CarCy + LampOffY * 1.25f,
                    3.0f, 9.0f, { 0.72f, 0.94f, 1.00f, 0.72f });
            }
        }
    }

    // Welcome light carpet chevron blades beside left & right doors
    if (WelcomeCarpetEnabled)
    {
        for (float Side : { -1.0f, 1.0f })
        {
            for (int Wing = 0; Wing < 3; ++Wing)
            {
                const float Wx = CarCx - 24.0f + static_cast<float>(Wing) * 28.0f;
                ModularGaugeComponents::AppendOrientedBar(
                    OutBuffer,
                    Wx, CarCy + Side * 58.0f,
                    Wx + 18.0f, CarCy + Side * 98.0f,
                    3.2f, { CabinAmbientTint.Red, CabinAmbientTint.Green, CabinAmbientTint.Blue, 0.62f - 0.14f * static_cast<float>(Wing) }, 6.0f);
            }
        }
    }

    // Horizontal sculpted Grand Tourer body (264 x 114 px)
    for (float AxleX : { -78.0f, 78.0f })
    {
        for (float SideY : { -54.0f, 54.0f })
        {
            PanelBoxParameters Wheel {};
            Wheel.CenterX        = CarCx + AxleX;
            Wheel.CenterY        = CarCy + SideY;
            Wheel.WidthPx        = 44.0f;
            Wheel.HeightPx       = 16.0f;
            Wheel.CornerRadiusPx = 5.0f;
            Wheel.PrimaryColor   = { 0.08f, 0.10f, 0.14f, 1.0f };
            Wheel.SecondaryColor = Wheel.PrimaryColor;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Wheel);
        }
    }

    PanelBoxParameters BodyShell {};
    BodyShell.CenterX        = CarCx;
    BodyShell.CenterY        = CarCy;
    BodyShell.WidthPx        = 264.0f;
    BodyShell.HeightPx       = 108.0f;
    BodyShell.CornerRadiusPx = 44.0f;
    BodyShell.Gradient       = BoxGradientDirection::VerticalLinear;
    BodyShell.PrimaryColor   = { 0.22f, 0.26f, 0.34f, 1.0f };
    BodyShell.SecondaryColor = { 0.13f, 0.16f, 0.22f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, BodyShell);

    PanelBoxParameters GlassRoof {};
    GlassRoof.CenterX        = CarCx + 10.0f;
    GlassRoof.CenterY        = CarCy;
    GlassRoof.WidthPx        = 138.0f;
    GlassRoof.HeightPx       = 74.0f;
    GlassRoof.CornerRadiusPx = 28.0f;
    GlassRoof.PrimaryColor   = { 0.06f, 0.08f, 0.12f, 0.98f };
    GlassRoof.SecondaryColor = GlassRoof.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, GlassRoof);

    // Interior ambient halo strip inside cabin glasshouse
    PanelBoxParameters AmbientRing {};
    AmbientRing.CenterX           = CarCx + 10.0f;
    AmbientRing.CenterY           = CarCy;
    AmbientRing.WidthPx           = 112.0f;
    AmbientRing.HeightPx          = 54.0f;
    AmbientRing.CornerRadiusPx    = 20.0f;
    AmbientRing.BorderThicknessPx = 2.6f;
    AmbientRing.PrimaryColor      = { CabinAmbientTint.Red * 0.20f, CabinAmbientTint.Green * 0.20f, CabinAmbientTint.Blue * 0.20f, 0.35f };
    AmbientRing.SecondaryColor    = CabinAmbientTint;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, AmbientRing);

    // DRL signature blades
    const RgbaColor DrlColor = AmberSignatureEnabled
        ? RgbaColor{ 1.00f, 0.68f, 0.16f, 1.0f }
        : RgbaColor{ 0.88f, 0.96f, 1.00f, 1.0f };
    for (float SideY : { -32.0f, 32.0f })
    {
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer,
            CarCx - 124.0f, CarCy + SideY,
            CarCx - 102.0f, CarCy + SideY * 1.18f,
            2.6f, DrlColor, 5.5f);
    }

    // Full-width crimson OLED rear light blade
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer,
        CarCx + 128.0f, CarCy - 36.0f,
        CarCx + 128.0f, CarCy + 36.0f,
        2.8f, { 1.00f, 0.18f, 0.26f, 1.0f }, 6.5f);

    const char* BeamLabel = "Headlamps Off";
    if (HeadlampMode == ExteriorHeadlampMode::LowBeam)    BeamLabel = "Low beam  ·  Dipped LED";
    if (HeadlampMode == ExteriorHeadlampMode::MatrixAuto) BeamLabel = "Matrix auto  ·  Adaptive anti-glare";
    if (HeadlampMode == ExteriorHeadlampMode::LaserHigh)  BeamLabel = "Laser high beam  ·  600 m range";

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, BeamLabel,
        CenterX - 0.5f * WidthPx + 26.0f, CenterY - 0.5f * HeightPx + 28.0f,
        14.0f, { 0.90f, 0.94f, 1.00f, 0.96f }, TextHorizontalAlign::Left, 0.2f);
}

void GraphicalInterfaceWidgets::AppendVehicleSuspensionIllustration(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    float                          WidthPx,
    float                          HeightPx,
    SuspensionHeightPreset         HeightPreset,
    float                          DamperStiffness01,
    bool                           AntiRollFirmEnabled,
    double                         ElapsedSeconds)
{
    SurfaceContainerDescriptor ShowcaseBox {};
    ShowcaseBox.CenterX        = CenterX;
    ShowcaseBox.CenterY        = CenterY;
    ShowcaseBox.WidthPx        = WidthPx;
    ShowcaseBox.HeightPx       = HeightPx;
    ShowcaseBox.CornerRadiusPx = 26.0f;
    ShowcaseBox.PrimaryTint    = { 0.075f, 0.092f, 0.132f, 0.98f };
    ShowcaseBox.SecondaryTint  = { 0.045f, 0.056f, 0.082f, 1.00f };
    AppendSurfaceContainer(OutBuffer, ShowcaseBox);

    const float GroundY = CenterY + 76.0f;
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX - 340.0f, GroundY, CenterX + 340.0f, GroundY,
        1.5f, { 0.30f, 0.42f, 0.60f, 0.65f }, 0.0f);

    float RideOffsetPx   = 0.0f;
    int   ClearanceMm    = 132;
    const char* ModeName = "Comfort road  ·  132 mm clearance";
    if (HeightPreset == SuspensionHeightPreset::TrackLowered)
    {
        RideOffsetPx = 11.0f;
        ClearanceMm  = 112;
        ModeName     = "Track aero lowered (-20 mm)  ·  112 mm clearance";
    }
    else if (HeightPreset == SuspensionHeightPreset::RampLift)
    {
        RideOffsetPx = -15.0f;
        ClearanceMm  = 162;
        ModeName     = "Front & chassis lift (+30 mm)  ·  162 mm clearance";
    }
    const float SubtleBreath = static_cast<float>(std::sin(ElapsedSeconds * 2.2)) * 0.8f;
    const float BodyBaseY    = GroundY - 52.0f + RideOffsetPx + SubtleBreath;
    const float FrontWheelX  = CenterX - 138.0f;
    const float RearWheelX   = CenterX + 138.0f;
    const float WheelCy      = GroundY - 34.0f;

    // Visible glowing air-spring struts inside wheel wells
    const RgbaColor StrutTint = AntiRollFirmEnabled
        ? RgbaColor{ 0.36f, 0.84f, 1.00f, 0.95f }
        : RgbaColor{ 0.42f, 0.92f, 0.66f, 0.95f };
    for (float Wx : { FrontWheelX, RearWheelX })
    {
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, Wx, BodyBaseY - 32.0f, Wx, WheelCy - 6.0f, 4.5f, StrutTint, 4.0f);
    }

    // Sculpted side-profile Grand Tourer lower body + fastback roofline
    PanelBoxParameters LowerSill {};
    LowerSill.CenterX        = CenterX;
    LowerSill.CenterY        = BodyBaseY;
    LowerSill.WidthPx        = 430.0f;
    LowerSill.HeightPx       = 46.0f;
    LowerSill.CornerRadiusPx = 20.0f;
    LowerSill.Gradient       = BoxGradientDirection::VerticalLinear;
    LowerSill.PrimaryColor   = { 0.25f, 0.30f, 0.40f, 1.0f };
    LowerSill.SecondaryColor = { 0.14f, 0.17f, 0.24f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, LowerSill);

    PanelBoxParameters CabinUpper {};
    CabinUpper.CenterX        = CenterX + 18.0f;
    CabinUpper.CenterY        = BodyBaseY - 28.0f;
    CabinUpper.WidthPx        = 244.0f;
    CabinUpper.HeightPx       = 38.0f;
    CabinUpper.CornerRadiusPx = 19.0f;
    CabinUpper.PrimaryColor   = { 0.20f, 0.25f, 0.34f, 1.0f };
    CabinUpper.SecondaryColor = { 0.10f, 0.13f, 0.20f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, CabinUpper);

    // Sweeping fastback roofline highlight Bezier
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer,
        CenterX - 118.0f, BodyBaseY - 18.0f,
        CenterX + 6.0f,   BodyBaseY - 68.0f,
        CenterX + 186.0f, BodyBaseY - 16.0f,
        2.6f, { 0.72f, 0.84f, 1.00f, 0.85f }, { 0.56f, 0.72f, 0.96f, 0.65f });

    // Side daylight window opening
    PanelBoxParameters SideGlass {};
    SideGlass.CenterX        = CenterX + 22.0f;
    SideGlass.CenterY        = BodyBaseY - 26.0f;
    SideGlass.WidthPx        = 186.0f;
    SideGlass.HeightPx       = 22.0f;
    SideGlass.CornerRadiusPx = 11.0f;
    SideGlass.PrimaryColor   = { 0.06f, 0.08f, 0.13f, 0.96f };
    SideGlass.SecondaryColor = SideGlass.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, SideGlass);

    // Multi-spoke alloy wheels + tires + red calipers
    for (float Wx : { FrontWheelX, RearWheelX })
    {
        AppendFilledDisc(OutBuffer, Wx, WheelCy, 34.0f, { 0.07f, 0.08f, 0.11f, 1.0f });
        RadialArcParameters Rim {};
        Rim.CenterX          = Wx;
        Rim.CenterY          = WheelCy;
        Rim.InnerRadiusPx    = 19.0f;
        Rim.OuterRadiusPx    = 24.0f;
        Rim.StartAngleRad    = 0.0f;
        Rim.SweepAngleRad    = 2.0f * PiConst;
        Rim.RoundCapsEnabled = false;
        Rim.StartColor       = { 0.76f, 0.82f, 0.90f, 1.0f };
        Rim.EndColor         = Rim.StartColor;
        ModularGaugeComponents::AppendRadialArc(OutBuffer, Rim);

        for (int Sp = 0; Sp < 5; ++Sp)
        {
            const float Ang = static_cast<float>(Sp) * 72.0f * DegToRad;
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, Wx, WheelCy,
                Wx + std::cos(Ang) * 21.0f, WheelCy + std::sin(Ang) * 21.0f,
                1.8f, { 0.72f, 0.78f, 0.88f, 0.95f }, 0.0f);
        }
        AppendFilledDisc(OutBuffer, Wx + 12.0f, WheelCy - 4.0f, 5.5f, { 0.94f, 0.22f, 0.24f, 1.0f });
        AppendFilledDisc(OutBuffer, Wx, WheelCy, 5.0f, { 0.16f, 0.20f, 0.28f, 1.0f });
    }

    // Clearance laser datum line
    char ClearBuf[40] {};
    std::snprintf(ClearBuf, sizeof(ClearBuf), "%d mm  |  Damper %d%%",
        ClearanceMm, static_cast<int>(std::lround(DamperStiffness01 * 100.0f)));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, ModeName,
        CenterX - 0.5f * WidthPx + 26.0f, CenterY - 0.5f * HeightPx + 28.0f,
        14.0f, { 0.90f, 0.94f, 1.00f, 0.96f }, TextHorizontalAlign::Left, 0.2f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, ClearBuf,
        CenterX + 0.5f * WidthPx - 26.0f, CenterY - 0.5f * HeightPx + 28.0f,
        13.5f, StrutTint, TextHorizontalAlign::Right, 0.2f);
}

void GraphicalInterfaceWidgets::AppendCabinSeatingIllustration(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    float                          WidthPx,
    float                          HeightPx,
    CabinSeatingPreset             Preset,
    float                          ReclineDegrees,
    float                          SlideNormalized01,
    uint8_t                        MassageMode,
    double                         ElapsedSeconds)
{
    SurfaceContainerDescriptor ShowcaseBox {};
    ShowcaseBox.CenterX        = CenterX;
    ShowcaseBox.CenterY        = CenterY;
    ShowcaseBox.WidthPx        = WidthPx;
    ShowcaseBox.HeightPx       = HeightPx;
    ShowcaseBox.CornerRadiusPx = 26.0f;
    ShowcaseBox.PrimaryTint    = { 0.075f, 0.092f, 0.132f, 0.98f };
    ShowcaseBox.SecondaryTint  = { 0.045f, 0.056f, 0.082f, 1.00f };
    AppendSurfaceContainer(OutBuffer, ShowcaseBox);

    const float FloorY = CenterY + 76.0f;

    // Subtle coupe greenhouse / panoramic roof arch silhouette
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer,
        CenterX - 250.0f, FloorY - 46.0f,
        CenterX - 10.0f,  CenterY - 96.0f,
        CenterX + 258.0f, FloorY - 42.0f,
        2.2f, { 0.24f, 0.34f, 0.50f, 0.50f }, { 0.20f, 0.28f, 0.44f, 0.36f });

    // Cabin floor & aluminum seat track rail
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX - 280.0f, FloorY, CenterX + 280.0f, FloorY,
        2.5f, { 0.28f, 0.36f, 0.52f, 0.88f }, 1.0f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX - 156.0f, FloorY - 6.0f, CenterX + 10.0f, FloorY - 6.0f,
        4.0f, { 0.42f, 0.54f, 0.72f, 0.65f }, 2.0f);

    // Front steering column silhouette on left
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX - 216.0f, FloorY - 56.0f, CenterX - 182.0f, FloorY - 68.0f,
        5.0f, { 0.22f, 0.28f, 0.40f, 0.85f }, 2.5f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX - 180.0f, FloorY - 82.0f, CenterX - 172.0f, FloorY - 52.0f,
        5.5f, { 0.34f, 0.44f, 0.60f, 0.92f }, 2.5f);

    // Front sculpted seat (slides & reclines live!)
    const float SlideShift = (std::clamp(SlideNormalized01, 0.0f, 1.0f) - 0.5f) * 64.0f;
    const float FrontHipX  = CenterX - 72.0f + SlideShift;
    const float FrontHipY  = FloorY - 24.0f;

    // Seat riser pedestal + sculpted thigh & hip cushion
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, FrontHipX - 24.0f, FloorY - 7.0f, FrontHipX - 14.0f, FrontHipY,
        9.0f, { 0.18f, 0.22f, 0.32f, 1.0f }, 3.0f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, FrontHipX - 66.0f, FrontHipY - 3.0f, FrontHipX + 10.0f, FrontHipY + 2.0f,
        16.0f, { 0.28f, 0.34f, 0.46f, 1.0f }, 8.0f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, FrontHipX - 64.0f, FrontHipY - 8.0f, FrontHipX - 42.0f, FrontHipY - 5.0f,
        10.0f, { 0.38f, 0.46f, 0.62f, 1.0f }, 5.0f);

    const float ReclineRad = std::clamp(ReclineDegrees, 12.0f, 72.0f) * DegToRad;
    const float BackTopX   = FrontHipX + std::sin(ReclineRad) * 96.0f;
    const float BackTopY   = FrontHipY - std::cos(ReclineRad) * 96.0f;

    // Sculpted backrest + side bolster highlight
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, FrontHipX + 2.0f, FrontHipY, BackTopX, BackTopY,
        16.0f, { 0.32f, 0.40f, 0.54f, 1.0f }, 8.0f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, FrontHipX - 2.0f, FrontHipY - 6.0f,
        FrontHipX + std::sin(ReclineRad) * 78.0f - 4.0f,
        FrontHipY - std::cos(ReclineRad) * 78.0f,
        6.0f, { 0.46f, 0.58f, 0.78f, 0.90f }, 3.0f);

    // Sculpted integrated headrest
    const float HeadX = BackTopX + std::sin(ReclineRad) * 24.0f;
    const float HeadY = BackTopY - std::cos(ReclineRad) * 24.0f;
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, BackTopX + 2.0f, BackTopY - 2.0f, HeadX - 3.0f, HeadY,
        11.5f, { 0.44f, 0.54f, 0.70f, 1.0f }, 5.5f);

    // Lumbar massage pneumatic wave nodes
    if (MassageMode > 0u)
    {
        for (int Node = 0; Node < 3; ++Node)
        {
            const float Frac  = 0.26f + static_cast<float>(Node) * 0.24f;
            const float Pulse = 0.55f + 0.45f * static_cast<float>(std::sin(ElapsedSeconds * 4.5 + Node * 1.3));
            const float Nx    = FrontHipX + std::sin(ReclineRad) * (96.0f * Frac) - 5.0f;
            const float Ny    = FrontHipY - std::cos(ReclineRad) * (96.0f * Frac);
            AppendFilledDisc(OutBuffer, Nx, Ny, 4.8f + 2.4f * Pulse, { 0.40f, 0.86f, 1.00f, 0.88f });
        }
    }

    // Rear row seat (folds flat in CargoFlatFold or CampRelax!)
    const float RearHipX = CenterX + 132.0f;
    const float RearHipY = FloorY - 24.0f;
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, RearHipX - 18.0f, FloorY - 7.0f, RearHipX - 10.0f, RearHipY,
        8.5f, { 0.17f, 0.21f, 0.30f, 1.0f }, 3.0f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, RearHipX - 54.0f, RearHipY - 2.0f, RearHipX + 12.0f, RearHipY + 2.0f,
        14.5f, { 0.24f, 0.30f, 0.42f, 1.0f }, 7.0f);

    const bool FoldedFlat = (Preset == CabinSeatingPreset::CargoFlatFold || Preset == CabinSeatingPreset::CampRelax);
    if (FoldedFlat)
    {
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, RearHipX + 10.0f, RearHipY - 14.0f, RearHipX - 82.0f, RearHipY - 14.0f,
            12.0f, { 0.36f, 0.72f, 0.98f, 0.96f }, 6.0f);
    }
    else
    {
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, RearHipX + 4.0f, RearHipY, RearHipX + 34.0f, RearHipY - 88.0f,
            14.5f, { 0.28f, 0.35f, 0.48f, 1.0f }, 7.0f);
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, RearHipX + 35.0f, RearHipY - 90.0f, RearHipX + 41.0f, RearHipY - 110.0f,
            10.0f, { 0.38f, 0.46f, 0.62f, 1.0f }, 5.0f);
    }

    char InfoBuf[64] {};
    std::snprintf(InfoBuf, sizeof(InfoBuf), "Backrest %d deg  |  Slide %d%%",
        static_cast<int>(std::lround(ReclineDegrees)),
        static_cast<int>(std::lround(SlideNormalized01 * 100.0f)));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface,
        FoldedFlat ? "Rear row folded flat  |  1,180 L cargo deck" : "Sculpted 18-way Nappa contour seats",
        CenterX - 0.5f * WidthPx + 26.0f, CenterY - 0.5f * HeightPx + 28.0f,
        14.0f, { 0.90f, 0.94f, 1.00f, 0.96f }, TextHorizontalAlign::Left, 0.2f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, InfoBuf,
        CenterX + 0.5f * WidthPx - 26.0f, CenterY - 0.5f * HeightPx + 28.0f,
        13.5f, { 0.52f, 0.78f, 1.00f, 0.95f }, TextHorizontalAlign::Right, 0.2f);
}

void GraphicalInterfaceWidgets::AppendEditorialCoverIllustration(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      CenterX,
    float                      CenterY,
    float                      WidthPx,
    float                      HeightPx,
    uint8_t                    StoryIndex,
    RgbaColor                  AccentTint)
{
    const float Sx = WidthPx / 680.0f;
    const float Sy = HeightPx / 206.0f;
    const float Sm = std::min(Sx, Sy);

    PanelBoxParameters Hero {};
    Hero.CenterX        = CenterX;
    Hero.CenterY        = CenterY;
    Hero.WidthPx        = WidthPx;
    Hero.HeightPx       = HeightPx;
    Hero.CornerRadiusPx = std::min(20.0f, 0.24f * std::min(WidthPx, HeightPx));
    Hero.Gradient       = BoxGradientDirection::VerticalLinear;

    const ScissorRegionPx CoverClip {
        CenterX - 0.5f * WidthPx,
        CenterY - 0.5f * HeightPx,
        CenterX + 0.5f * WidthPx,
        CenterY + 0.5f * HeightPx,
    };
    OutBuffer.PushClipRegion(CoverClip);

    switch (StoryIndex % 4u)
    {
        case 0u: // 800V Silicon-Carbide Twin-Inverter
        {
            Hero.PrimaryColor   = { 0.08f, 0.22f, 0.46f, 1.0f };
            Hero.SecondaryColor = { 0.05f, 0.10f, 0.22f, 1.0f };
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Hero);
            for (int Ring = 0; Ring < 3; ++Ring)
            {
                RadialArcParameters Stator {};
                Stator.CenterX          = CenterX + 120.0f * Sx;
                Stator.CenterY          = CenterY;
                Stator.InnerRadiusPx    = (28.0f + static_cast<float>(Ring) * 22.0f) * Sm;
                Stator.OuterRadiusPx    = (33.0f + static_cast<float>(Ring) * 22.0f) * Sm;
                Stator.StartAngleRad    = 0.0f;
                Stator.SweepAngleRad    = 2.0f * PiConst;
                Stator.RoundCapsEnabled = false;
                Stator.StartColor       = { 0.30f, 0.80f, 1.00f, 0.72f - 0.18f * static_cast<float>(Ring) };
                Stator.EndColor         = Stator.StartColor;
                ModularGaugeComponents::AppendRadialArc(OutBuffer, Stator);
            }
            ModularGaugeComponents::AppendQuadraticBezier(
                OutBuffer,
                CenterX - 240.0f * Sx, CenterY + 42.0f * Sy,
                CenterX - 40.0f * Sx,  CenterY - 56.0f * Sy,
                CenterX + 180.0f * Sx, CenterY - 12.0f * Sy,
                std::max(1.4f, 3.2f * Sm), { 0.42f, 0.92f, 0.78f, 0.92f }, { 0.30f, 0.78f, 1.00f, 0.85f });
            break;
        }
        case 1u: // Active Ground-Effect Venturi Aero
        {
            Hero.PrimaryColor   = { 0.26f, 0.11f, 0.24f, 1.0f };
            Hero.SecondaryColor = { 0.08f, 0.06f, 0.14f, 1.0f };
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Hero);
            for (int Stream = -2; Stream <= 2; ++Stream)
            {
                const float RowY = CenterY + static_cast<float>(Stream) * 18.0f * Sy;
                ModularGaugeComponents::AppendQuadraticBezier(
                    OutBuffer,
                    CenterX - 250.0f * Sx, RowY + 14.0f * Sy,
                    CenterX,               RowY - 28.0f * Sy,
                    CenterX + 250.0f * Sx, RowY + 6.0f * Sy,
                    std::max(1.2f, 2.2f * Sm), { 1.00f, 0.48f, 0.42f, 0.78f }, { 1.00f, 0.76f, 0.38f, 0.55f });
            }
            break;
        }
        case 2u: // 24-Channel Spatial Cabin Acoustics
        {
            Hero.PrimaryColor   = { 0.14f, 0.18f, 0.38f, 1.0f };
            Hero.SecondaryColor = { 0.06f, 0.08f, 0.18f, 1.0f };
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Hero);
            for (int Bar = 0; Bar < 18; ++Bar)
            {
                const float Bx = CenterX - 180.0f * Sx + static_cast<float>(Bar) * 21.0f * Sx;
                const float Bh = (14.0f + 42.0f * std::abs(std::sin(static_cast<float>(Bar) * 0.55f))) * Sy;
                ModularGaugeComponents::AppendOrientedBar(
                    OutBuffer, Bx, CenterY + Bh, Bx, CenterY - Bh,
                    std::max(1.5f, 3.2f * Sm), { 0.66f, 0.52f, 1.00f, 0.86f }, 2.0f);
            }
            break;
        }
        default: // Zero-Readback GPU Slang Instrumentation
        {
            Hero.PrimaryColor   = { 0.08f, 0.26f, 0.24f, 1.0f };
            Hero.SecondaryColor = { 0.04f, 0.10f, 0.14f, 1.0f };
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Hero);
            AppendFilledDisc(OutBuffer, CenterX + 110.0f * Sx, CenterY, 54.0f * Sm, { AccentTint.Red, AccentTint.Green, AccentTint.Blue, 0.22f });
            ModularGaugeComponents::AppendQuadraticBezier(
                OutBuffer,
                CenterX - 230.0f * Sx, CenterY + 34.0f * Sy,
                CenterX - 20.0f * Sx,  CenterY - 48.0f * Sy,
                CenterX + 220.0f * Sx, CenterY + 18.0f * Sy,
                std::max(1.4f, 3.0f * Sm), { 0.30f, 0.94f, 0.72f, 0.90f }, { 0.36f, 0.76f, 1.00f, 0.75f });
            break;
        }
    }
    OutBuffer.PopClipRegion();
}

void GraphicalInterfaceWidgets::AppendObsidianVignetteCanvas(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      OriginX,
    float                      OriginY,
    float                      WidthPx,
    float                      HeightPx,
    RgbaColor                  AccentTint)
{
    PanelBoxParameters Base {};
    Base.CenterX        = OriginX + 0.5f * WidthPx;
    Base.CenterY        = OriginY + 0.5f * HeightPx;
    Base.WidthPx        = WidthPx;
    Base.HeightPx       = HeightPx;
    Base.CornerRadiusPx = 20.0f;
    Base.Gradient       = BoxGradientDirection::VerticalLinear;
    Base.PrimaryColor   = { 0.094f, 0.098f, 0.110f, 1.0f };
    Base.SecondaryColor = { 0.052f, 0.054f, 0.062f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Base);

    PanelBoxParameters CenterLift {};
    CenterLift.CenterX        = OriginX + 0.5f * WidthPx;
    CenterLift.CenterY        = OriginY + 0.48f * HeightPx;
    CenterLift.WidthPx        = WidthPx * 0.86f;
    CenterLift.HeightPx       = HeightPx * 0.86f;
    CenterLift.CornerRadiusPx = HeightPx * 0.43f;
    CenterLift.Gradient       = BoxGradientDirection::RadialCenter;
    CenterLift.PrimaryColor   = { 0.148f, 0.152f, 0.168f, 0.54f };
    CenterLift.SecondaryColor = { 0.040f, 0.042f, 0.048f, 0.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, CenterLift);

    PanelBoxParameters WarmWash = CenterLift;
    WarmWash.WidthPx      = WidthPx * 0.58f;
    WarmWash.HeightPx     = HeightPx * 0.58f;
    WarmWash.PrimaryColor = { AccentTint.Red * 0.22f, AccentTint.Green * 0.12f, AccentTint.Blue * 0.10f, 0.22f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, WarmWash);
}

void GraphicalInterfaceWidgets::AppendFeatherCrescentSpeedo(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    float                          RadiusPx,
    float                          SpeedKph,
    float                          MaxSpeedKph,
    float                          ReserveFraction01,
    RgbaColor                      AccentTint)
{
    const float StartDeg = 90.0f;
    const float SweepDeg = 270.0f; // 6 o'clock clockwise around left/top to 3 o'clock (0..260 scale)
    const float Speed01  = std::clamp(SpeedKph / std::max(MaxSpeedKph, 1.0f), 0.0f, 1.0f);

    // Outer Major & Minor Precision Tick Crown (0..260 in steps of 10, major every 20)
    for (int Step = 0; Step <= 26; ++Step)
    {
        const float Frac   = static_cast<float>(Step) / 26.0f;
        const float AngRad = (StartDeg + Frac * SweepDeg) * DegToRad;
        const bool  Major  = (Step % 2 == 0);
        const float OuterR = RadiusPx;
        const float InnerR = RadiusPx - (Major ? 6.5f : 3.8f);
        const float Ca     = std::cos(AngRad);
        const float Sa     = std::sin(AngRad);
        const bool  Lit    = (Frac <= Speed01 + 0.002f) && (SpeedKph > 0.4f);

        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer,
            CenterX + Ca * InnerR, CenterY + Sa * InnerR,
            CenterX + Ca * OuterR, CenterY + Sa * OuterR,
            Major ? 1.5f : 1.0f,
            Lit ? AccentTint : RgbaColor{ 0.76f, 0.78f, 0.82f, Major ? 0.85f : 0.42f },
            0.0f);

        if (Major)
        {
            const int  Val = Step * 10;
            const bool Big = (Val == 0 || Val == 60 || Val == 100 || Val == 140 || Val == 180 || Val == 220 || Val == 260);
            if (RadiusPx >= 74.0f || Big)
            {
                char Num[8] {};
                std::snprintf(Num, sizeof(Num), "%d", Val);
                const float LblR = RadiusPx - (RadiusPx >= 74.0f ? 17.5f : 14.5f);
                ModularGaugeComponents::AppendCharacterRun(
                    OutBuffer, Typeface, Num,
                    CenterX + Ca * LblR, CenterY + Sa * LblR,
                    Big ? (RadiusPx >= 74.0f ? 10.5f : 9.0f) : 8.0f,
                    { 0.86f, 0.88f, 0.92f, Big ? 0.90f : 0.62f },
                    TextHorizontalAlign::Center, 0.1f);
            }
        }
    }

    // Soft-feathered signature ember inner crescent on the left flank + dynamic sweep
    const float CrescentStart = 128.0f * DegToRad;
    const float CrescentSweep = std::max(88.0f, Speed01 * 235.0f) * DegToRad;
    for (int Layer = 0; Layer < 4; ++Layer)
    {
        const float Fl = static_cast<float>(Layer);
        RadialArcParameters Feather {};
        Feather.CenterX          = CenterX;
        Feather.CenterY          = CenterY;
        Feather.InnerRadiusPx    = RadiusPx * 0.50f - Fl * 4.5f;
        Feather.OuterRadiusPx    = RadiusPx * 0.62f + Fl * 1.5f;
        Feather.StartAngleRad    = CrescentStart;
        Feather.SweepAngleRad    = CrescentSweep;
        Feather.RoundCapsEnabled = true;
        Feather.HaloRadiusPx     = (Layer == 0) ? 8.0f : 0.0f;
        const float Alpha        = (Layer == 0) ? 0.82f : (0.28f / (Fl + 0.5f));
        Feather.StartColor       = { AccentTint.Red * 0.45f, AccentTint.Green * 0.24f, AccentTint.Blue * 0.18f, Alpha * 0.35f };
        Feather.EndColor         = { AccentTint.Red, AccentTint.Green, AccentTint.Blue, Alpha };
        ModularGaugeComponents::AppendRadialArc(OutBuffer, Feather);
    }

    // Center fractional-style Speed / Divider / Unit ("0" / "───" / "km/h")
    char SpeedStr[12] {};
    std::snprintf(SpeedStr, sizeof(SpeedStr), "%d", static_cast<int>(std::lround(std::max(0.0f, SpeedKph))));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, SpeedStr,
        CenterX, CenterY - 12.0f, 27.0f, { 0.96f, 0.97f, 0.99f, 1.0f }, TextHorizontalAlign::Center, 0.15f);

    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX - 22.0f, CenterY + 6.0f, CenterX + 22.0f, CenterY + 6.0f,
        1.4f, { 0.88f, 0.90f, 0.94f, 0.85f }, 0.0f);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "km/h",
        CenterX, CenterY + 21.0f, 12.5f, { 0.78f, 0.80f, 0.86f, 0.90f }, TextHorizontalAlign::Center, 0.15f);

    // Inset Lower-Right Circular Percentage Sub-Ring ("78%")
    const float SubCx = CenterX + RadiusPx * 0.56f;
    const float SubCy = CenterY + RadiusPx * 0.46f;
    const float SubR  = RadiusPx * 0.24f;
    AppendFilledDisc(OutBuffer, SubCx, SubCy, SubR + 2.0f, { 0.08f, 0.085f, 0.098f, 0.96f });

    RadialArcParameters SubTrack {};
    SubTrack.CenterX       = SubCx;
    SubTrack.CenterY       = SubCy;
    SubTrack.InnerRadiusPx = SubR - 2.4f;
    SubTrack.OuterRadiusPx = SubR;
    SubTrack.StartAngleRad = 0.0f;
    SubTrack.SweepAngleRad = 2.0f * PiConst;
    SubTrack.StartColor    = { 0.20f, 0.22f, 0.26f, 0.85f };
    SubTrack.EndColor      = SubTrack.StartColor;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, SubTrack);

    RadialArcParameters SubFill = SubTrack;
    SubFill.StartAngleRad    = 135.0f * DegToRad;
    SubFill.SweepAngleRad    = std::clamp(ReserveFraction01, 0.02f, 1.0f) * 2.0f * PiConst;
    SubFill.RoundCapsEnabled = true;
    SubFill.StartColor       = AccentTint;
    SubFill.EndColor         = AccentTint;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, SubFill);

    char PctStr[12] {};
    std::snprintf(PctStr, sizeof(PctStr), "%d%%", static_cast<int>(std::lround(std::clamp(ReserveFraction01, 0.0f, 1.0f) * 100.0f)));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, PctStr,
        SubCx, SubCy, 11.5f, { 0.94f, 0.96f, 0.98f, 0.96f }, TextHorizontalAlign::Center, 0.15f);
}

void GraphicalInterfaceWidgets::AppendSeatClimateMedallion(
    InstrumentPrimitiveBuffer&     OutBuffer,
    std::vector<TouchHitRegion>*   OutHitRegions,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    float                          RadiusPx,
    float                          TempCelsius,
    uint32_t                       SeatHeatLevel,
    uint32_t                       FanLevel,
    HmiTouchCommand                TempDownCmd,
    HmiTouchCommand                TempUpCmd,
    HmiTouchCommand                SeatHeatCmd,
    bool                           DownHovered,
    bool                           UpHovered,
    RgbaColor                      AccentTint)
{
    // Top Fan-Blade Rosette + "20.5°" Temperature Readout
    const float HeaderY = CenterY - RadiusPx - 22.0f;
    const float FanCx   = CenterX - 45.0f;
    AppendFilledDisc(OutBuffer, FanCx, HeaderY, 2.5f, { 0.96f, 0.97f, 1.00f, 1.0f });
    for (int B = 0; B < 4; ++B)
    {
        const float Ang = static_cast<float>(B) * 0.5f * PiConst + 0.35f;
        AppendFilledDisc(OutBuffer, FanCx + std::cos(Ang) * 5.8f, HeaderY + std::sin(Ang) * 5.8f, 3.4f, { 0.92f, 0.94f, 0.98f, 0.92f });
    }
    AppendDegreeTemperatureText(OutBuffer, Typeface, TempCelsius, CenterX + 14.0f, HeaderY, 22.0f, { 0.95f, 0.96f, 0.98f, 0.98f });

    // Subtle dark obsidian inner well + outer muted track arc
    AppendFilledDisc(OutBuffer, CenterX, CenterY, RadiusPx * 0.82f, { 0.075f, 0.078f, 0.090f, 0.72f });

    RadialArcParameters MutedArc {};
    MutedArc.CenterX          = CenterX;
    MutedArc.CenterY          = CenterY;
    MutedArc.InnerRadiusPx    = RadiusPx - 2.6f;
    MutedArc.OuterRadiusPx    = RadiusPx;
    MutedArc.StartAngleRad    = -15.0f * DegToRad;
    MutedArc.SweepAngleRad    = 210.0f * DegToRad;
    MutedArc.RoundCapsEnabled = true;
    MutedArc.StartColor       = { 0.22f, 0.23f, 0.26f, 0.85f };
    MutedArc.EndColor         = MutedArc.StartColor;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, MutedArc);

    // 15-Segment Dashed Ember Thermal U-Arc wrapping the bottom (195 deg counterclockwise from 195 deg -> -15 deg)
    const float TempNorm = std::clamp((TempCelsius - 16.0f) / 14.0f, 0.12f, 1.0f);
    const int   LitSegs  = std::clamp(static_cast<int>(std::lround(TempNorm * 15.0f)), 2, 15);
    for (int Seg = 0; Seg < 15; ++Seg)
    {
        const float SegDeg = 188.0f - static_cast<float>(Seg) * 13.4f;
        const bool  Active = (Seg < LitSegs);
        RadialArcParameters Dash {};
        Dash.CenterX          = CenterX;
        Dash.CenterY          = CenterY;
        Dash.InnerRadiusPx    = RadiusPx - 3.2f;
        Dash.OuterRadiusPx    = RadiusPx + 0.6f;
        Dash.StartAngleRad    = (SegDeg - 8.2f) * DegToRad;
        Dash.SweepAngleRad    = 8.2f * DegToRad;
        Dash.RoundCapsEnabled = true;
        Dash.StartColor       = Active ? AccentTint : RgbaColor{ 0.24f, 0.25f, 0.28f, 0.75f };
        Dash.EndColor         = Dash.StartColor;
        ModularGaugeComponents::AppendRadialArc(OutBuffer, Dash);
    }

    // Circular (-) and (+) Stepper Buttons at 10 o'clock & 2 o'clock
    const float BtnAngL = 218.0f * DegToRad;
    const float BtnAngR = 322.0f * DegToRad;
    const float BtnLx   = CenterX + std::cos(BtnAngL) * RadiusPx;
    const float BtnLy   = CenterY + std::sin(BtnAngL) * RadiusPx;
    const float BtnRx   = CenterX + std::cos(BtnAngR) * RadiusPx;
    const float BtnRy   = CenterY + std::sin(BtnAngR) * RadiusPx;

    RegisterInteractiveZone(OutHitRegions, TempDownCmd, BtnLx, BtnLy, 38.0f, 38.0f);
    RegisterInteractiveZone(OutHitRegions, TempUpCmd,   BtnRx, BtnRy, 38.0f, 38.0f);

    AppendFilledDisc(OutBuffer, BtnLx, BtnLy, 12.5f, DownHovered ? AccentTint : RgbaColor{ 0.24f, 0.25f, 0.29f, 0.95f });
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "-", BtnLx, BtnLy, 15.0f, { 0.96f, 0.98f, 1.0f, 1.0f }, TextHorizontalAlign::Center);

    RadialArcParameters PlusRing {};
    PlusRing.CenterX       = BtnRx;
    PlusRing.CenterY       = BtnRy;
    PlusRing.InnerRadiusPx = 11.2f;
    PlusRing.OuterRadiusPx = 12.8f;
    PlusRing.StartAngleRad = 0.0f;
    PlusRing.SweepAngleRad = 2.0f * PiConst;
    PlusRing.StartColor    = UpHovered ? AccentTint : RgbaColor{ 0.86f, 0.88f, 0.92f, 0.92f };
    PlusRing.EndColor      = PlusRing.StartColor;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, PlusRing);
    AppendFilledDisc(OutBuffer, BtnRx, BtnRy, 11.0f, { 0.09f, 0.095f, 0.11f, 0.95f });
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "+", BtnRx, BtnRy, 14.0f, { 0.96f, 0.98f, 1.0f, 1.0f }, TextHorizontalAlign::Center);

    // Sculpted Side-Profile Contoured Luxury Seat Glyph (clickable for seat heat!)
    RegisterInteractiveZone(OutHitRegions, SeatHeatCmd, CenterX, CenterY - 4.0f, RadiusPx * 1.1f, RadiusPx * 1.1f);
    const float S = RadiusPx / 76.0f;
    const RgbaColor SeatStroke { 0.92f, 0.94f, 0.97f, 0.96f };
    const RgbaColor SeatFill   = (SeatHeatLevel > 0u)
        ? RgbaColor{ AccentTint.Red * 0.55f + 0.22f, AccentTint.Green * 0.45f + 0.20f, AccentTint.Blue * 0.35f + 0.20f, 0.88f }
        : RgbaColor{ 0.50f, 0.52f, 0.56f, 0.82f };

    // Backrest bolster + bottom cushion
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX + 2.0f * S, CenterY + 10.0f * S, CenterX + 20.0f * S, CenterY - 28.0f * S,
        6.8f * S, SeatStroke, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX + 2.0f * S, CenterY + 10.0f * S, CenterX + 20.0f * S, CenterY - 28.0f * S,
        5.0f * S, SeatFill, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX - 24.0f * S, CenterY + 10.0f * S, CenterX + 4.0f * S, CenterY + 12.0f * S,
        6.8f * S, SeatStroke, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX - 24.0f * S, CenterY + 10.0f * S, CenterX + 4.0f * S, CenterY + 12.0f * S,
        5.0f * S, SeatFill, 0.0f);

    // 3 Stage Indicator Dots ("o . .") below the seat + subtle fan badge
    for (uint32_t Dot = 0u; Dot < 3u; ++Dot)
    {
        const float Dx     = CenterX - 13.0f * S + static_cast<float>(Dot) * 13.0f * S;
        const float Dy     = CenterY + 32.0f * S;
        const bool  Active = (Dot < SeatHeatLevel) || (SeatHeatLevel == 0u && Dot == 0u);
        if (Dot == 0u || Dot < SeatHeatLevel)
        {
            RadialArcParameters Ring {};
            Ring.CenterX       = Dx;
            Ring.CenterY       = Dy;
            Ring.InnerRadiusPx = 3.2f;
            Ring.OuterRadiusPx = 4.8f;
            Ring.StartAngleRad = 0.0f;
            Ring.SweepAngleRad = 2.0f * PiConst;
            Ring.StartColor    = (SeatHeatLevel > 0u) ? AccentTint : RgbaColor{ 0.78f, 0.80f, 0.84f, 0.85f };
            Ring.EndColor      = Ring.StartColor;
            ModularGaugeComponents::AppendRadialArc(OutBuffer, Ring);
        }
        else
        {
            AppendFilledDisc(OutBuffer, Dx, Dy, 3.2f, Active ? AccentTint : RgbaColor{ 0.34f, 0.36f, 0.40f, 0.85f });
        }
    }
    (void)FanLevel;
}

void GraphicalInterfaceWidgets::AppendUltrasonicParkRadar(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      CenterX,
    float                      CenterY,
    float                      RadiusPx,
    float                      FrontProximity01,
    float                      RearProximity01,
    bool                       DrawVehicleSilhouette,
    RgbaColor                  AccentTint)
{
    const float S = RadiusPx / 120.0f;

    if (DrawVehicleSilhouette)
    {
        // Crisp minimalist top-down GT silhouette matching reference Parktronic contour
        ModularGaugeComponents::AppendChassisThermalZone(
            OutBuffer, CenterX, CenterY, 58.0f * S, 134.0f * S,
            { 0.11f, 0.115f, 0.130f, 0.96f }, { 0.86f, 0.88f, 0.92f, 0.92f });

        PanelBoxParameters CabinGlass {};
        CabinGlass.CenterX           = CenterX;
        CabinGlass.CenterY           = CenterY + 6.0f * S;
        CabinGlass.WidthPx           = 38.0f * S;
        CabinGlass.HeightPx          = 72.0f * S;
        CabinGlass.CornerRadiusPx    = 14.0f * S;
        CabinGlass.BorderThicknessPx = 1.2f;
        CabinGlass.PrimaryColor      = { 0.08f, 0.085f, 0.098f, 0.95f };
        CabinGlass.SecondaryColor    = { 0.56f, 0.58f, 0.64f, 0.75f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, CabinGlass);
    }

    // 4 Concentric Tiers x 5 Angular Sectors at Front (-90 deg = UP) and Rear (+90 deg = DOWN)
    auto DrawBumperFan = [&](float OriginY, float CenterDeg, float Prox01, bool WarmInner)
    {
        for (int Tier = 0; Tier < 4; ++Tier)
        {
            const float InnerR = (26.0f + static_cast<float>(Tier) * 11.0f) * S;
            const float OuterR = InnerR + 6.8f * S;
            for (int Sec = -2; Sec <= 2; ++Sec)
            {
                const float SecCenterDeg = CenterDeg + static_cast<float>(Sec) * 16.5f;
                const float SpanDeg      = 12.8f;
                const bool  CenterCol    = (Sec == 0);
                const float DistNorm     = static_cast<float>(Tier) / 3.0f; // 0 = closest, 1 = outer

                RgbaColor ArcCol { 0.34f, 0.36f, 0.40f, 0.52f };
                if (WarmInner)
                {
                    // Rear / close obstacle: glowing ember-orange inner sectors tapering outward
                    const float Intensity = std::clamp(1.15f - DistNorm * (1.15f - Prox01 * 0.55f) - std::abs(Sec) * 0.14f, 0.18f, 1.0f);
                    ArcCol = {
                        AccentTint.Red * Intensity + 0.14f * (1.0f - Intensity),
                        AccentTint.Green * Intensity + 0.14f * (1.0f - Intensity),
                        AccentTint.Blue * Intensity + 0.16f * (1.0f - Intensity),
                        0.38f + 0.58f * Intensity
                    };
                }
                else
                {
                    // Front radar: crisp bright snow-white center column, soft silver-slate flanks (or amber if very close)
                    const bool HotClose = (Prox01 > 0.65f && Tier < 2);
                    if (HotClose)
                    {
                        ArcCol = AccentTint;
                    }
                    else if (CenterCol)
                    {
                        ArcCol = { 0.94f, 0.96f, 0.99f, 0.92f - 0.10f * static_cast<float>(Tier) };
                    }
                    else
                    {
                        const float Fade = (std::abs(Sec) == 1) ? 0.52f : 0.32f;
                        ArcCol = { 0.68f, 0.70f, 0.75f, Fade };
                    }
                }

                RadialArcParameters FanSeg {};
                FanSeg.CenterX          = CenterX;
                FanSeg.CenterY          = OriginY;
                FanSeg.InnerRadiusPx    = InnerR;
                FanSeg.OuterRadiusPx    = OuterR;
                FanSeg.StartAngleRad    = (SecCenterDeg - 0.5f * SpanDeg) * DegToRad;
                FanSeg.SweepAngleRad    = SpanDeg * DegToRad;
                FanSeg.RoundCapsEnabled = false;
                FanSeg.StartColor       = ArcCol;
                FanSeg.EndColor         = ArcCol;
                ModularGaugeComponents::AppendRadialArc(OutBuffer, FanSeg);
            }
        }
    };

    DrawBumperFan(CenterY - 46.0f * S, -90.0f, FrontProximity01, false);
    DrawBumperFan(CenterY + 46.0f * S,  90.0f, RearProximity01,  true);
}

void GraphicalInterfaceWidgets::AppendSymmetricSoundwaveStrip(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      CenterX,
    float                      CenterY,
    float                      WidthPx,
    float                      MaxBarHeightPx,
    double                     ElapsedSeconds,
    bool                       PlayingActive,
    RgbaColor                  AccentTint)
{
    constexpr int kBarCount = 56;
    const float Pitch = WidthPx / static_cast<float>(kBarCount);
    const float StartX = CenterX - 0.5f * WidthPx + 0.5f * Pitch;
    const float Phase = PlayingActive ? static_cast<float>(ElapsedSeconds * 4.2) : 1.15f;

    for (int Idx = 0; Idx < kBarCount; ++Idx)
    {
        const float U = (static_cast<float>(Idx) / static_cast<float>(kBarCount - 1)) * 2.0f - 1.0f; // [-1..+1]
        // Multi-packet musical envelope matching the symmetric wave packets in the studio reference
        const float EdgeFade = 1.0f - std::pow(std::abs(U), 3.2f);
        const float PacketA  = std::exp(-std::pow((U + 0.62f) / 0.22f, 2.0f)) * 0.72f;
        const float PacketB  = std::exp(-std::pow((U + 0.04f) / 0.24f, 2.0f)) * 1.00f;
        const float PacketC  = std::exp(-std::pow((U - 0.54f) / 0.20f, 2.0f)) * 0.68f;
        const float Carrier  = 0.58f + 0.42f * std::abs(std::sin(static_cast<float>(Idx) * 0.62f - Phase));
        const float Amp      = std::clamp((0.08f + PacketA + PacketB + PacketC) * Carrier * EdgeFade, 0.05f, 1.0f);
        const float HalfH    = std::max(2.0f, Amp * MaxBarHeightPx * 0.5f);
        const float Bx       = StartX + static_cast<float>(Idx) * Pitch;

        const float EmberMix = std::clamp(Amp * 1.15f, 0.18f, 1.0f);
        const RgbaColor BarCol {
            0.26f + (AccentTint.Red   - 0.26f) * EmberMix,
            0.27f + (AccentTint.Green - 0.27f) * EmberMix,
            0.30f + (AccentTint.Blue  - 0.30f) * EmberMix,
            0.40f + 0.58f * EmberMix
        };
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, Bx, CenterY - HalfH, Bx, CenterY + HalfH, 1.35f, BarCol, 0.0f);
    }
}

void GraphicalInterfaceWidgets::AppendMinimalistTurnCorridor(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    float                          WidthPx,
    float                          HeightPx,
    std::string_view               StreetLabel,
    std::string_view               TurnTimeLabel,
    std::string_view               TotalTimeLabel,
    double                         ElapsedSeconds,
    RgbaColor                      AccentTint)
{
    const float StemX     = CenterX - WidthPx * 0.20f;
    const float CornerY   = CenterY - HeightPx * 0.14f;
    const float BeaconY   = CenterY + HeightPx * 0.26f;
    const float ArmRightX = CenterX + WidthPx * 0.36f;

    // Top Stage Badge "(1)" + Right-Turn Preview Glyph ("↱ 1 min")
    const float TopY   = CenterY - HeightPx * 0.36f;
    const float BadgeX = StemX + 10.0f;
    RadialArcParameters StageCircle {};
    StageCircle.CenterX       = BadgeX;
    StageCircle.CenterY       = TopY;
    StageCircle.InnerRadiusPx = 15.5f;
    StageCircle.OuterRadiusPx = 17.5f;
    StageCircle.StartAngleRad = 0.0f;
    StageCircle.SweepAngleRad = 2.0f * PiConst;
    StageCircle.StartColor    = { 0.94f, 0.96f, 0.99f, 0.95f };
    StageCircle.EndColor      = StageCircle.StartColor;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, StageCircle);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "1", BadgeX, TopY, 13.5f, { 0.96f, 0.98f, 1.0f, 1.0f }, TextHorizontalAlign::Center);

    // Mini intersection T-bar + ember right-turn arrow
    const float PreviewX = CenterX + WidthPx * 0.16f;
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, PreviewX - 36.0f, TopY - 12.0f, PreviewX + 36.0f, TopY - 12.0f, 2.2f, { 0.36f, 0.38f, 0.42f, 0.85f }, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, PreviewX + 4.0f, TopY + 18.0f, PreviewX + 4.0f, TopY - 12.0f, 2.2f, AccentTint, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, PreviewX + 4.0f, TopY - 12.0f, PreviewX + 36.0f, TopY - 12.0f, 2.2f, AccentTint, 0.0f);
    ModularGaugeComponents::AppendChevronSignal(
        OutBuffer, PreviewX + 34.0f, TopY - 12.0f, 7.0f, 2.0f, 4.5f, 0.0f, 0.0f, AccentTint);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, TurnTimeLabel, PreviewX + 20.0f, TopY + 12.0f, 13.0f, { 0.96f, 0.98f, 1.0f, 0.98f }, TextHorizontalAlign::Left);

    // Glowing Ember L-Shaped Corridor (vertical stem + fading horizontal turn arm)
    for (int Glow = 2; Glow >= 0; --Glow)
    {
        const float HalfW = (Glow == 0) ? 3.2f : (Glow == 1 ? 7.5f : 13.0f);
        const float Alpha = (Glow == 0) ? 0.92f : (Glow == 1 ? 0.24f : 0.09f);
        const RgbaColor Col { AccentTint.Red, AccentTint.Green, AccentTint.Blue, Alpha };
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, StemX, BeaconY - 18.0f, StemX, CornerY, HalfW, Col, 0.0f);
        ModularGaugeComponents::AppendQuadraticBezier(
            OutBuffer, StemX, CornerY, 0.5f * (StemX + ArmRightX), CornerY, ArmRightX, CornerY,
            HalfW, Col, { AccentTint.Red, AccentTint.Green, AccentTint.Blue, 0.0f });
    }

    // Street Address Callout tucked cleanly inside the L-corner
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, StreetLabel,
        StemX + 24.0f, CornerY + 22.0f, 14.5f, { 0.92f, 0.94f, 0.97f, 0.95f }, TextHorizontalAlign::Left);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Street address",
        StemX + 24.0f, CornerY + 40.0f, 10.5f, { 0.58f, 0.62f, 0.68f, 0.85f }, TextHorizontalAlign::Left);

    // Pulsing Ember Vehicle Beacon + Forward Chevron
    const float Pulse = 0.5f + 0.5f * static_cast<float>(std::sin(ElapsedSeconds * 3.4));
    RadialArcParameters OuterPulse {};
    OuterPulse.CenterX       = StemX;
    OuterPulse.CenterY       = BeaconY;
    OuterPulse.InnerRadiusPx = 14.5f + Pulse * 2.0f;
    OuterPulse.OuterRadiusPx = 16.2f + Pulse * 2.0f;
    OuterPulse.StartAngleRad = -35.0f * DegToRad;
    OuterPulse.SweepAngleRad = 70.0f * DegToRad;
    OuterPulse.StartColor    = AccentTint;
    OuterPulse.EndColor      = AccentTint;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, OuterPulse);

    OuterPulse.StartAngleRad = 145.0f * DegToRad;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, OuterPulse);

    AppendFilledDisc(OutBuffer, StemX, BeaconY, 8.2f, AccentTint);
    ModularGaugeComponents::AppendChevronSignal(
        OutBuffer, StemX, BeaconY - 22.0f, 6.5f, 1.6f, 4.0f, -0.5f * PiConst, 0.0f, AccentTint);

    // Bottom Stopwatch Icon + Total Time ("0h : 14min")
    const float BotY = CenterY + HeightPx * 0.42f;
    RadialArcParameters Watch {};
    Watch.CenterX       = StemX;
    Watch.CenterY       = BotY;
    Watch.InnerRadiusPx = 12.5f;
    Watch.OuterRadiusPx = 14.2f;
    Watch.StartAngleRad = 0.0f;
    Watch.SweepAngleRad = 2.0f * PiConst;
    Watch.StartColor    = { 0.84f, 0.86f, 0.90f, 0.90f };
    Watch.EndColor      = Watch.StartColor;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, Watch);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, StemX, BotY, StemX + 6.5f, BotY - 6.5f, 1.3f, { 0.90f, 0.92f, 0.96f, 0.95f }, 0.0f);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, TotalTimeLabel,
        StemX + 26.0f, BotY - 5.0f, 18.0f, { 0.94f, 0.96f, 0.98f, 0.96f }, TextHorizontalAlign::Left);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Total time",
        StemX + 26.0f, BotY + 15.0f, 11.0f, { 0.72f, 0.75f, 0.80f, 0.88f }, TextHorizontalAlign::Left);
}

void GraphicalInterfaceWidgets::AppendMessengerBrandSymbol(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      CenterX,
    float                      CenterY,
    float                      RadiusPx,
    RgbaColor                  BrandTint)
{
    const float S = RadiusPx / 13.0f;
    AppendFilledDisc(OutBuffer, CenterX, CenterY, RadiusPx, BrandTint);
    AppendTaperedRay(
        OutBuffer,
        CenterX - 5.2f * S, CenterY + 7.5f * S,
        CenterX - 9.2f * S, CenterY + 13.2f * S,
        4.2f * S, 0.8f * S, BrandTint);

    const RgbaColor Bolt { 0.99f, 0.99f, 1.00f, 1.0f };
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX - 6.8f * S, CenterY + 2.6f * S, CenterX - 1.0f * S, CenterY - 2.8f * S, 2.1f * S, Bolt, 0.6f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX - 1.0f * S, CenterY - 2.8f * S, CenterX + 1.6f * S, CenterY + 1.6f * S, 2.0f * S, Bolt, 0.6f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX + 1.6f * S, CenterY + 1.6f * S, CenterX + 7.0f * S, CenterY - 2.8f * S, 2.1f * S, Bolt, 0.6f);
}

void GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      CenterX,
    float                      CenterY,
    float                      RadiusPx,
    uint32_t                   VariantIndex,
    bool                       OnlineIndicator,
    RgbaColor                  CutoutTint)
{
    struct PortraitColorSet
    {
        RgbaColor Backdrop;
        RgbaColor SkinTone;
        RgbaColor HairTone;
        RgbaColor ShirtTone;
    };
    static constexpr std::array<PortraitColorSet, 8u> kPortraits {{
        // 0: Emerald Teal (User & Alamos lead portrait)
        { { 0.08f, 0.72f, 0.48f, 1.0f }, { 0.84f, 0.56f, 0.42f, 1.0f }, { 0.12f, 0.10f, 0.11f, 1.0f }, { 0.94f, 0.28f, 0.26f, 1.0f } },
        // 1: Blush Rose Pink (Alamos co-lead & Lina)
        { { 0.96f, 0.72f, 0.72f, 1.0f }, { 0.62f, 0.38f, 0.28f, 1.0f }, { 0.14f, 0.10f, 0.10f, 1.0f }, { 0.18f, 0.20f, 0.26f, 1.0f } },
        // 2: Warm Marigold Gold (Lea / Jordan)
        { { 0.97f, 0.73f, 0.18f, 1.0f }, { 0.88f, 0.66f, 0.52f, 1.0f }, { 0.24f, 0.15f, 0.10f, 1.0f }, { 0.96f, 0.97f, 0.99f, 1.0f } },
        // 3: Soft Alabaster Pearl (Miguel)
        { { 0.88f, 0.90f, 0.94f, 1.0f }, { 0.78f, 0.56f, 0.44f, 1.0f }, { 0.16f, 0.14f, 0.14f, 1.0f }, { 0.22f, 0.26f, 0.34f, 1.0f } },
        // 4: Terracotta Coral (Madison / Jared)
        { { 0.94f, 0.46f, 0.36f, 1.0f }, { 0.54f, 0.34f, 0.25f, 1.0f }, { 0.10f, 0.09f, 0.10f, 1.0f }, { 0.96f, 0.84f, 0.36f, 1.0f } },
        // 5: Sky Cerulean (iOS Team)
        { { 0.24f, 0.66f, 0.98f, 1.0f }, { 0.90f, 0.70f, 0.58f, 1.0f }, { 0.30f, 0.18f, 0.12f, 1.0f }, { 0.16f, 0.22f, 0.34f, 1.0f } },
        // 6: Lavender Orchid (Requests)
        { { 0.66f, 0.52f, 0.98f, 1.0f }, { 0.84f, 0.62f, 0.50f, 1.0f }, { 0.15f, 0.12f, 0.16f, 1.0f }, { 0.98f, 0.96f, 0.99f, 1.0f } },
        // 7: Warm Sunset Amber (Sunday Brunch)
        { { 0.98f, 0.58f, 0.22f, 1.0f }, { 0.70f, 0.46f, 0.34f, 1.0f }, { 0.12f, 0.10f, 0.10f, 1.0f }, { 0.14f, 0.48f, 0.44f, 1.0f } },
    }};
    const auto& P = kPortraits[VariantIndex % kPortraits.size()];

    // Outer cutout ring so overlapping group avatars separate cleanly
    AppendFilledDisc(OutBuffer, CenterX, CenterY, RadiusPx + 1.8f, CutoutTint);
    AppendFilledDisc(OutBuffer, CenterX, CenterY, RadiusPx, P.Backdrop);

    OutBuffer.PushClipRegion({ CenterX - RadiusPx, CenterY - RadiusPx, CenterX + RadiusPx, CenterY + RadiusPx });

    // Stylized bust shoulders + hair crown + warm face silhouette
    PanelBoxParameters Shoulders {};
    Shoulders.CenterX        = CenterX;
    Shoulders.CenterY        = CenterY + RadiusPx * 0.78f;
    Shoulders.WidthPx        = RadiusPx * 1.32f;
    Shoulders.HeightPx       = RadiusPx * 0.92f;
    Shoulders.CornerRadiusPx = RadiusPx * 0.45f;
    Shoulders.PrimaryColor   = P.ShirtTone;
    Shoulders.SecondaryColor = P.ShirtTone;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Shoulders);

    AppendFilledDisc(OutBuffer, CenterX, CenterY - RadiusPx * 0.14f, RadiusPx * 0.42f, P.HairTone);
    AppendFilledDisc(OutBuffer, CenterX, CenterY - RadiusPx * 0.04f, RadiusPx * 0.33f, P.SkinTone);

    OutBuffer.PopClipRegion();

    if (OnlineIndicator)
    {
        const float DotR = std::max(3.2f, RadiusPx * 0.25f);
        const float Off  = RadiusPx * 0.70f;
        AppendFilledDisc(OutBuffer, CenterX + Off, CenterY + Off, DotR + 1.6f, CutoutTint);
        AppendFilledDisc(OutBuffer, CenterX + Off, CenterY + Off, DotR, { 0.19f, 0.76f, 0.36f, 1.0f });
    }
}

void GraphicalInterfaceWidgets::AppendSharedGalleryTile(
    InstrumentPrimitiveBuffer& OutBuffer,
    float                      CenterX,
    float                      CenterY,
    float                      WidthPx,
    float                      HeightPx,
    uint32_t                   TileIndex)
{
    struct TileStyle
    {
        RgbaColor Bg0;
        RgbaColor Bg1;
        RgbaColor Fg0;
        RgbaColor Fg1;
    };
    static constexpr std::array<TileStyle, 12u> kTiles {{
        // Row 0: Marigold bottle | Botanical leaves | Neon cylinders | Coral sculpture
        { { 0.99f, 0.62f, 0.08f, 1.0f }, { 0.96f, 0.46f, 0.04f, 1.0f }, { 1.00f, 0.86f, 0.18f, 1.0f }, { 0.82f, 0.34f, 0.04f, 1.0f } },
        { { 0.95f, 0.96f, 0.94f, 1.0f }, { 0.86f, 0.90f, 0.86f, 1.0f }, { 0.18f, 0.56f, 0.28f, 1.0f }, { 0.34f, 0.74f, 0.38f, 1.0f } },
        { { 0.04f, 0.12f, 0.48f, 1.0f }, { 0.02f, 0.08f, 0.32f, 1.0f }, { 0.96f, 0.88f, 0.14f, 1.0f }, { 0.96f, 0.16f, 0.54f, 1.0f } },
        { { 0.88f, 0.16f, 0.22f, 1.0f }, { 0.32f, 0.14f, 0.38f, 1.0f }, { 0.98f, 0.96f, 0.96f, 1.0f }, { 0.98f, 0.64f, 0.68f, 1.0f } },
        // Row 1: Blush lamp | Classical bust on terracotta | Peach cylinder | Cream vessel
        { { 0.96f, 0.94f, 0.94f, 1.0f }, { 0.90f, 0.86f, 0.86f, 1.0f }, { 0.96f, 0.58f, 0.56f, 1.0f }, { 0.82f, 0.42f, 0.44f, 1.0f } },
        { { 0.84f, 0.36f, 0.22f, 1.0f }, { 0.62f, 0.22f, 0.14f, 1.0f }, { 0.97f, 0.97f, 0.98f, 1.0f }, { 0.84f, 0.84f, 0.88f, 1.0f } },
        { { 0.99f, 0.88f, 0.82f, 1.0f }, { 0.97f, 0.76f, 0.68f, 1.0f }, { 0.98f, 0.58f, 0.48f, 1.0f }, { 1.00f, 0.72f, 0.62f, 1.0f } },
        { { 0.96f, 0.91f, 0.88f, 1.0f }, { 0.88f, 0.76f, 0.72f, 1.0f }, { 0.98f, 0.98f, 0.99f, 1.0f }, { 0.78f, 0.56f, 0.52f, 1.0f } },
        // Row 2: Electric lavender | Cyan/red pop portrait | Minimal white floral | Warm sand stairs
        { { 0.84f, 0.58f, 0.98f, 1.0f }, { 0.58f, 0.28f, 0.88f, 1.0f }, { 0.98f, 0.84f, 1.00f, 1.0f }, { 0.42f, 0.16f, 0.68f, 1.0f } },
        { { 0.16f, 0.68f, 0.94f, 1.0f }, { 0.10f, 0.42f, 0.78f, 1.0f }, { 0.94f, 0.22f, 0.28f, 1.0f }, { 0.16f, 0.14f, 0.22f, 1.0f } },
        { { 0.98f, 0.98f, 0.99f, 1.0f }, { 0.93f, 0.94f, 0.96f, 1.0f }, { 0.96f, 0.58f, 0.36f, 1.0f }, { 0.32f, 0.64f, 0.42f, 1.0f } },
        { { 0.88f, 0.78f, 0.66f, 1.0f }, { 0.66f, 0.52f, 0.38f, 1.0f }, { 0.97f, 0.95f, 0.92f, 1.0f }, { 0.48f, 0.36f, 0.24f, 1.0f } },
    }};

    const uint32_t MotifSlot = TileIndex % 12u;
    const auto&    St        = kTiles[MotifSlot];

    PanelBoxParameters Tile {};
    Tile.CenterX        = CenterX;
    Tile.CenterY        = CenterY;
    Tile.WidthPx        = WidthPx;
    Tile.HeightPx       = HeightPx;
    Tile.CornerRadiusPx = 5.5f;
    Tile.Gradient       = BoxGradientDirection::VerticalLinear;
    Tile.PrimaryColor   = St.Bg0;
    Tile.SecondaryColor = St.Bg1;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Tile);

    OutBuffer.PushClipRegion({
        CenterX - 0.5f * WidthPx, CenterY - 0.5f * HeightPx,
        CenterX + 0.5f * WidthPx, CenterY + 0.5f * HeightPx });

    if (MotifSlot == 0u || MotifSlot == 6u || MotifSlot == 7u)
    {
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, CenterX - 5.0f, CenterY + 12.0f, CenterX + 5.0f, CenterY - 11.0f, 6.2f, St.Fg0, 2.5f);
    }
    else if (MotifSlot == 1u || MotifSlot == 10u)
    {
        for (int Lf = -1; Lf <= 1; ++Lf)
        {
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, CenterX + Lf * 8.0f, CenterY + 14.0f, CenterX + Lf * 11.0f, CenterY - 10.0f, 2.4f, St.Fg0, 1.0f);
            AppendFilledDisc(OutBuffer, CenterX + Lf * 10.0f, CenterY - 8.0f, 4.2f, St.Fg1);
        }
    }
    else if (MotifSlot == 2u)
    {
        ModularGaugeComponents::AppendOrientedBar(OutBuffer, CenterX - 10.0f, CenterY + 14.0f, CenterX - 10.0f, CenterY - 8.0f, 4.2f, St.Fg0, 1.5f);
        ModularGaugeComponents::AppendOrientedBar(OutBuffer, CenterX,         CenterY + 14.0f, CenterX,         CenterY - 4.0f, 4.2f, { 0.16f, 0.88f, 0.78f, 1.0f }, 1.5f);
        ModularGaugeComponents::AppendOrientedBar(OutBuffer, CenterX + 10.0f, CenterY + 14.0f, CenterX + 10.0f, CenterY - 11.0f, 4.2f, St.Fg1, 1.5f);
    }
    else if (MotifSlot == 3u || MotifSlot == 5u || MotifSlot == 9u)
    {
        AppendFilledDisc(OutBuffer, CenterX, CenterY - 4.0f, 7.5f, St.Fg0);
        PanelBoxParameters Pedestal {};
        Pedestal.CenterX = CenterX; Pedestal.CenterY = CenterY + 11.0f;
        Pedestal.WidthPx = 18.0f;   Pedestal.HeightPx = 14.0f; Pedestal.CornerRadiusPx = 4.0f;
        Pedestal.PrimaryColor = St.Fg0; Pedestal.SecondaryColor = St.Fg1;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Pedestal);
    }
    else
    {
        AppendFilledDisc(OutBuffer, CenterX - 6.0f, CenterY + 4.0f, 11.0f, St.Fg0);
        AppendFilledDisc(OutBuffer, CenterX + 8.0f, CenterY - 4.0f, 8.5f, St.Fg1);
    }

    OutBuffer.PopClipRegion();
}

//========================================================================================================================
// 0bab2767 OBSIDIAN MONOCHROME + FLAGSHIP AUTOMOTIVE VISUALIZATION WIDGETS (Refs 1-5)
//========================================================================================================================

void GraphicalInterfaceWidgets::AppendPillNavigationTabs(
    InstrumentPrimitiveBuffer&     OutBuffer,
    std::vector<TouchHitRegion>*   OutHitRegions,
    const ProceduralTypefaceSheet& Typeface,
    float                          StartX,
    float                          CenterY,
    const PillTabEntry*            Tabs,
    size_t                         TabCount,
    size_t                         ActiveIndex,
    HmiTouchCommand                HoveredCommand)
{
    float CursorX = StartX;
    for (size_t i = 0u; i < TabCount; ++i)
    {
        const PillTabEntry& Tab = Tabs[i];
        const float W = (Tab.WidthPx > 0.0f) ? Tab.WidthPx : 96.0f;
        const float Cx = CursorX + 0.5f * W;
        const bool IsActive = (i == ActiveIndex);
        const bool IsHover  = (HoveredCommand == Tab.Command);
        RegisterInteractiveZone(OutHitRegions, Tab.Command, Cx, CenterY, W, 32.0f);

        if (IsActive || IsHover)
        {
            PanelBoxParameters Pill {};
            Pill.CenterX           = Cx;
            Pill.CenterY           = CenterY;
            Pill.WidthPx           = W;
            Pill.HeightPx          = 30.0f;
            Pill.CornerRadiusPx    = 15.0f;
            Pill.BorderThicknessPx = IsActive ? 1.0f : 0.0f;
            Pill.PrimaryColor      = IsActive
                ? RgbaColor{ 0.145f, 0.150f, 0.165f, 1.0f }
                : RgbaColor{ 0.095f, 0.100f, 0.112f, 0.90f };
            Pill.SecondaryColor    = { 1.0f, 1.0f, 1.0f, IsActive ? 0.09f : 0.0f };
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Pill);
        }

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Tab.Label, Cx, CenterY, 10.6f,
            IsActive ? RgbaColor{ 0.96f, 0.97f, 0.99f, 1.0f } : RgbaColor{ 0.54f, 0.56f, 0.62f, 0.94f },
            TextHorizontalAlign::Center, 0.04f);

        CursorX += W + 8.0f;
    }
}

void GraphicalInterfaceWidgets::AppendPrecisionKpiCard(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    float                          WidthPx,
    float                          HeightPx,
    uint8_t                        StatusKind,
    std::string_view               LabelText,
    std::string_view               ValueText,
    std::string_view               UnitText,
    bool                           ShowExpandArrow)
{
    SurfaceContainerDescriptor Card {};
    Card.CenterX        = CenterX;
    Card.CenterY        = CenterY;
    Card.WidthPx        = WidthPx;
    Card.HeightPx       = HeightPx;
    Card.CornerRadiusPx = 20.0f;
    Card.PrimaryTint    = { 0.075f, 0.078f, 0.085f, 0.98f };
    AppendSurfaceContainer(OutBuffer, Card);

    const float Left = CenterX - 0.5f * WidthPx + 18.0f;
    const float Top  = CenterY - 0.5f * HeightPx + 20.0f;
    const float Bot  = CenterY + 0.5f * HeightPx - 26.0f;

    const RgbaColor StatusCol = (StatusKind == 1u)
        ? RgbaColor{ 0.94f, 0.28f, 0.28f, 1.0f }
        : ((StatusKind == 2u) ? RgbaColor{ 0.95f, 0.62f, 0.14f, 1.0f }
                              : RgbaColor{ 0.24f, 0.84f, 0.54f, 1.0f });

    // Status icon disc + symbol
    AppendFilledDisc(OutBuffer, Left + 7.0f, Top, 7.2f, StatusCol);
    if (StatusKind == 1u)
    {
        ModularGaugeComponents::AppendOrientedBar(OutBuffer, Left + 7.0f, Top - 3.2f, Left + 7.0f, Top + 0.8f, 1.4f, { 0.06f, 0.06f, 0.07f, 1.0f }, 0.0f);
        AppendFilledDisc(OutBuffer, Left + 7.0f, Top + 3.2f, 1.0f, { 0.06f, 0.06f, 0.07f, 1.0f });
    }
    else
    {
        ModularGaugeComponents::AppendOrientedBar(OutBuffer, Left + 4.3f, Top + 0.2f, Left + 6.4f, Top + 2.4f, 1.4f, { 0.06f, 0.06f, 0.07f, 1.0f }, 0.0f);
        ModularGaugeComponents::AppendOrientedBar(OutBuffer, Left + 6.4f, Top + 2.4f, Left + 10.2f, Top - 2.2f, 1.4f, { 0.06f, 0.06f, 0.07f, 1.0f }, 0.0f);
    }

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, LabelText, Left + 21.0f, Top, 10.0f,
        { 0.62f, 0.64f, 0.70f, 0.94f }, TextHorizontalAlign::Left, 0.04f);

    if (ShowExpandArrow)
    {
        const float Ax = CenterX + 0.5f * WidthPx - 18.0f;
        const RgbaColor ACol { 0.56f, 0.58f, 0.64f, 0.85f };
        ModularGaugeComponents::AppendOrientedBar(OutBuffer, Ax - 6.0f, Top + 4.0f, Ax + 1.0f, Top - 3.0f, 1.2f, ACol, 0.0f);
        ModularGaugeComponents::AppendOrientedBar(OutBuffer, Ax - 4.0f, Top - 3.0f, Ax + 1.0f, Top - 3.0f, 1.2f, ACol, 0.0f);
        ModularGaugeComponents::AppendOrientedBar(OutBuffer, Ax + 1.0f, Top - 3.0f, Ax + 1.0f, Top + 2.0f, 1.2f, ACol, 0.0f);
    }

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, ValueText, Left, Bot, 25.0f,
        { 0.95f, 0.96f, 0.98f, 0.98f }, TextHorizontalAlign::Left, 0.04f);

    if (!UnitText.empty())
    {
        const float UnitX = Left + static_cast<float>(ValueText.size()) * 19.2f + 8.0f;
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, UnitText, UnitX, Bot + 5.0f, 11.2f,
            { 0.44f, 0.46f, 0.52f, 0.92f }, TextHorizontalAlign::Left, 0.04f);
    }
}

void GraphicalInterfaceWidgets::AppendOperationalEfficiencyChart(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    float                          WidthPx,
    float                          HeightPx,
    std::string_view               TitleText,
    std::string_view               MajorValueText,
    std::string_view               MinorValueText,
    std::string_view               UnitText,
    std::string_view               TargetLabel,
    std::string_view               TargetValue,
    double                         PhaseSeconds)
{
    SurfaceContainerDescriptor Card {};
    Card.CenterX        = CenterX;
    Card.CenterY        = CenterY;
    Card.WidthPx        = WidthPx;
    Card.HeightPx       = HeightPx;
    Card.CornerRadiusPx = 22.0f;
    Card.PrimaryTint    = { 0.075f, 0.078f, 0.085f, 0.98f };
    AppendSurfaceContainer(OutBuffer, Card);

    const float Left   = CenterX - 0.5f * WidthPx + 22.0f;
    const float Right  = CenterX + 0.5f * WidthPx - 22.0f;
    const float Top    = CenterY - 0.5f * HeightPx + 24.0f;
    const float Bottom = CenterY + 0.5f * HeightPx - 22.0f;

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, TitleText, Left, Top, 12.2f,
        { 0.88f, 0.90f, 0.94f, 0.96f }, TextHorizontalAlign::Left, 0.04f);

    const float KpiY = Top + 44.0f;
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, MajorValueText, Left, KpiY, 34.0f,
        { 0.96f, 0.97f, 0.99f, 1.0f }, TextHorizontalAlign::Left, 0.04f);
    const float MinorX = Left + static_cast<float>(MajorValueText.size()) * 25.5f + 4.0f;
    std::string MinorUnit(MinorValueText);
    MinorUnit += UnitText;
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, MinorUnit, MinorX, KpiY + 3.0f, 26.0f,
        { 0.40f, 0.42f, 0.48f, 0.92f }, TextHorizontalAlign::Left, 0.04f);

    const float ChartTop = Top + 94.0f;
    const float ChartBot = Bottom - 22.0f;
    const float ChartH   = std::max(60.0f, ChartBot - ChartTop);
    const float ChartW   = Right - Left;

    // Dashed target line at 72% height
    const float TargetY = ChartBot - ChartH * 0.72f;
    for (float x = Left; x < Right - 4.0f; x += 8.0f)
    {
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, x, TargetY, std::min(Right, x + 4.0f), TargetY,
            1.0f, { 0.44f, 0.46f, 0.52f, 0.45f }, 0.0f);
    }
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, TargetLabel, Right - 36.0f, ChartTop - 8.0f, 9.2f,
        { 0.48f, 0.50f, 0.56f, 0.90f }, TextHorizontalAlign::Right, 0.04f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, TargetValue, Right, ChartTop - 8.0f, 9.6f,
        { 0.92f, 0.94f, 0.97f, 0.95f }, TextHorizontalAlign::Right, 0.04f);

    static constexpr int kPts = 22;
    float Px[kPts] {};
    float Py[kPts] {};
    const float Ph = static_cast<float>(PhaseSeconds) * 0.45f;
    for (int i = 0; i < kPts; ++i)
    {
        const float u = static_cast<float>(i) / static_cast<float>(kPts - 1);
        float v = 0.52f + 0.24f * std::sin(u * 9.5f + Ph) + 0.14f * std::cos(u * 17.0f - Ph * 0.6f);
        v = std::clamp(v, 0.12f, 0.94f);
        Px[i] = Left + u * ChartW;
        Py[i] = ChartBot - v * ChartH;
    }

    // Translucent peak vertical bands
    const int PeakA = 6;
    const int PeakB = 15;
    for (int Pk : { PeakA, PeakB })
    {
        const float BandH = ChartBot - Py[Pk];
        PanelBoxParameters Band {};
        Band.CenterX        = Px[Pk];
        Band.CenterY        = Py[Pk] + 0.5f * BandH;
        Band.WidthPx        = 22.0f;
        Band.HeightPx       = std::max(8.0f, BandH);
        Band.CornerRadiusPx = 4.0f;
        Band.Gradient       = BoxGradientDirection::VerticalLinear;
        Band.PrimaryColor   = { 0.85f, 0.87f, 0.92f, 0.12f };
        Band.SecondaryColor = { 0.85f, 0.87f, 0.92f, 0.01f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Band);
    }

    for (int i = 0; i < kPts - 1; ++i)
    {
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, Px[i], Py[i], Px[i + 1], Py[i + 1],
            1.6f, { 0.88f, 0.90f, 0.95f, 0.90f }, 0.5f);
    }

    AppendFilledDisc(OutBuffer, Px[PeakA], Py[PeakA], 4.2f, { 0.96f, 0.97f, 0.99f, 1.0f });
    AppendFilledDisc(OutBuffer, Px[PeakB], Py[PeakB], 4.2f, { 0.94f, 0.62f, 0.16f, 1.0f });

    static constexpr const char* kXLabels[6] = { "00s", "10s", "20s", "30s", "40s", "50s" };
    for (int i = 0; i < 6; ++i)
    {
        const float lx = Left + (static_cast<float>(i) / 5.0f) * ChartW;
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kXLabels[i], lx, Bottom - 2.0f, 8.8f,
            { 0.42f, 0.44f, 0.50f, 0.88f }, TextHorizontalAlign::Center, 0.04f);
    }
}

void GraphicalInterfaceWidgets::AppendCircularHudReticleStage(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    float                          RadiusPx,
    float                          FrameWidthPx,
    float                          FrameHeightPx,
    float                          LeftArcFrac01,
    float                          RightArcFrac01,
    std::string_view               LeftLabel,
    std::string_view               RightLabel)
{
    const float R = RadiusPx;
    auto EmitArc = [&](float InnerR, float OuterR, float StartA, float SweepA, RgbaColor C0, RgbaColor C1)
    {
        RadialArcParameters A {};
        A.CenterX          = CenterX;
        A.CenterY          = CenterY;
        A.InnerRadiusPx    = InnerR;
        A.OuterRadiusPx    = OuterR;
        A.StartAngleRad    = StartA;
        A.SweepAngleRad    = SweepA;
        A.RoundCapsEnabled = false;
        A.StartColor       = C0;
        A.EndColor         = C1;
        ModularGaugeComponents::AppendRadialArc(OutBuffer, A);
    };

    // Concentric thin HUD rings (Ref 1)
    EmitArc(R - 0.8f, R, 0.0f, 2.0f * PiConst, { 0.85f, 0.87f, 0.90f, 0.14f }, { 0.85f, 0.87f, 0.90f, 0.14f });
    EmitArc(R * 0.63f - 0.7f, R * 0.63f, 0.0f, 2.0f * PiConst, { 0.92f, 0.58f, 0.22f, 0.20f }, { 0.85f, 0.87f, 0.90f, 0.12f });

    const float LeftF  = std::clamp(LeftArcFrac01, 0.05f, 1.0f);
    const float RightF = std::clamp(RightArcFrac01, 0.05f, 1.0f);
    const float ArcIn  = R * 0.77f;
    const float ArcOut = R * 0.84f;

    // Symmetrical brushed metallic left & right curved telemetry gauges
    EmitArc(ArcIn, ArcOut, PiConst * 0.72f, PiConst * 0.56f, { 0.22f, 0.23f, 0.25f, 0.82f }, { 0.15f, 0.16f, 0.18f, 0.82f });
    EmitArc(ArcIn + 1.5f, ArcOut - 1.5f, PiConst * 1.28f - PiConst * 0.56f * LeftF, PiConst * 0.56f * LeftF,
            { 0.68f, 0.72f, 0.76f, 0.55f }, { 0.94f, 0.95f, 0.98f, 0.85f });

    EmitArc(ArcIn, ArcOut, -PiConst * 0.28f, PiConst * 0.56f, { 0.15f, 0.16f, 0.18f, 0.82f }, { 0.22f, 0.23f, 0.25f, 0.82f });
    EmitArc(ArcIn + 1.5f, ArcOut - 1.5f, PiConst * 0.28f - PiConst * 0.56f * RightF, PiConst * 0.56f * RightF,
            { 0.95f, 0.58f, 0.20f, 0.88f }, { 0.96f, 0.97f, 0.99f, 0.78f });

    // 4 amber directional chevron pointers (Ref 1)
    const RgbaColor Amber { 0.95f, 0.56f, 0.14f, 0.92f };
    ModularGaugeComponents::AppendChevronSignal(OutBuffer, CenterX, CenterY - R * 0.78f, 5.2f, 2.0f, 3.6f,  PiConst * 0.5f, 0.0f, Amber);
    ModularGaugeComponents::AppendChevronSignal(OutBuffer, CenterX, CenterY + R * 0.78f, 5.2f, 2.0f, 3.6f, -PiConst * 0.5f, 0.0f, Amber);
    ModularGaugeComponents::AppendChevronSignal(OutBuffer, CenterX - R * 0.56f, CenterY, 5.2f, 2.0f, 3.6f,  0.0f,           0.0f, Amber);
    ModularGaugeComponents::AppendChevronSignal(OutBuffer, CenterX + R * 0.56f, CenterY, 5.2f, 2.0f, 3.6f,  PiConst,        0.0f, Amber);

    // Horizontal hairline rails
    const RgbaColor Rail { 0.75f, 0.78f, 0.82f, 0.22f };
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, CenterX - 0.5f * FrameWidthPx + 10.0f, CenterY, CenterX - R - 8.0f, CenterY, 0.8f, Rail, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, CenterX + R + 8.0f, CenterY, CenterX + 0.5f * FrameWidthPx - 10.0f, CenterY, 0.8f, Rail, 0.0f);

    // Ref 3 corner brackets [ ]
    const float Bx0 = CenterX - 0.5f * FrameWidthPx, Bx1 = CenterX + 0.5f * FrameWidthPx;
    const float By0 = CenterY - 0.5f * FrameHeightPx, By1 = CenterY + 0.5f * FrameHeightPx;
    const float BLen = 12.0f;
    const RgbaColor BrCol { 0.82f, 0.85f, 0.90f, 0.34f };
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, Bx0, By0, Bx0 + BLen, By0, 1.1f, BrCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, Bx0, By0, Bx0, By0 + BLen, 1.1f, BrCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, Bx1, By0, Bx1 - BLen, By0, 1.1f, BrCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, Bx1, By0, Bx1, By0 + BLen, 1.1f, BrCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, Bx0, By1, Bx0 + BLen, By1, 1.1f, BrCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, Bx0, By1, Bx0, By1 - BLen, 1.1f, BrCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, Bx1, By1, Bx1 - BLen, By1, 1.1f, BrCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, Bx1, By1, Bx1, By1 - BLen, 1.1f, BrCol, 0.0f);

    if (!LeftLabel.empty())
    {
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, LeftLabel, CenterX - R * 0.86f, CenterY - R * 0.72f, 8.6f,
            { 0.58f, 0.60f, 0.65f, 0.90f }, TextHorizontalAlign::Center, 0.08f);
    }
    if (!RightLabel.empty())
    {
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, RightLabel, CenterX + R * 0.86f, CenterY - R * 0.72f, 8.6f,
            { 0.58f, 0.60f, 0.65f, 0.90f }, TextHorizontalAlign::Center, 0.08f);
    }
}

void GraphicalInterfaceWidgets::AppendTopDownTpmsBlueprint(
    InstrumentPrimitiveBuffer&      OutBuffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           CenterX,
    float                           CenterY,
    float                           Scale,
    bool                            ShowDrivetrain,
    bool                            AmberTyres,
    bool                            ShowCallouts,
    double                          ScanPhaseSeconds,
    const VehicleInstrumentReading& Reading)
{
    const float S = Scale;
    const float BodyW = 68.0f * S;
    const float BodyH = 148.0f * S;

    // Outer aerodynamic silhouette
    PanelBoxParameters Shell {};
    Shell.CenterX           = CenterX;
    Shell.CenterY           = CenterY;
    Shell.WidthPx           = BodyW;
    Shell.HeightPx          = BodyH;
    Shell.CornerRadiusPx    = 26.0f * S;
    Shell.BorderThicknessPx = ShowDrivetrain ? 1.2f : 1.0f;
    Shell.PrimaryColor      = ShowDrivetrain ? RgbaColor{ 0.055f, 0.068f, 0.078f, 0.85f } : RgbaColor{ 0.090f, 0.094f, 0.102f, 0.94f };
    Shell.SecondaryColor    = ShowDrivetrain ? RgbaColor{ 0.24f, 0.86f, 0.72f, 0.42f } : RgbaColor{ 0.65f, 0.68f, 0.72f, 0.24f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Shell);

    // Greenhouse windshield/roofline
    PanelBoxParameters Cabin {};
    Cabin.CenterX           = CenterX;
    Cabin.CenterY           = CenterY + 4.0f * S;
    Cabin.WidthPx           = BodyW * 0.70f;
    Cabin.HeightPx          = BodyH * 0.46f;
    Cabin.CornerRadiusPx    = 15.0f * S;
    Cabin.BorderThicknessPx = 0.9f;
    Cabin.PrimaryColor      = { 0.050f, 0.054f, 0.062f, 0.85f };
    Cabin.SecondaryColor    = { 0.55f, 0.60f, 0.66f, 0.22f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Cabin);

    const float AxleFrontY = CenterY - 40.0f * S;
    const float AxleRearY  = CenterY + 42.0f * S;
    const float WheelDx    = 36.0f * S;

    if (ShowDrivetrain)
    {
        const RgbaColor EmCore { 0.16f, 0.92f, 0.68f, 0.92f };
        const RgbaColor EmGlow { 0.12f, 0.78f, 0.84f, 0.55f };

        // Engine block + gearbox + driveshaft + front/rear axles
        PanelBoxParameters Engine {};
        Engine.CenterX = CenterX; Engine.CenterY = AxleFrontY + 2.0f * S;
        Engine.WidthPx = 24.0f * S; Engine.HeightPx = 28.0f * S; Engine.CornerRadiusPx = 6.0f * S;
        Engine.BorderThicknessPx = 1.2f; Engine.PrimaryColor = { 0.08f, 0.36f, 0.28f, 0.92f }; Engine.SecondaryColor = EmCore;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Engine);

        ModularGaugeComponents::AppendOrientedBar(OutBuffer, CenterX, AxleFrontY + 14.0f * S, CenterX, AxleRearY, 3.0f * S, EmCore, 1.5f);
        ModularGaugeComponents::AppendOrientedBar(OutBuffer, CenterX - WheelDx + 6.0f * S, AxleFrontY, CenterX + WheelDx - 6.0f * S, AxleFrontY, 2.6f * S, EmGlow, 1.0f);
        ModularGaugeComponents::AppendOrientedBar(OutBuffer, CenterX - WheelDx + 6.0f * S, AxleRearY,  CenterX + WheelDx - 6.0f * S, AxleRearY,  2.6f * S, EmGlow, 1.0f);
        AppendFilledDisc(OutBuffer, CenterX, AxleRearY, 6.0f * S, EmCore);
    }

    struct WheelPos { float x; float y; bool left; };
    const WheelPos WPos[4] = {
        { CenterX - WheelDx, AxleFrontY, true  },
        { CenterX + WheelDx, AxleFrontY, false },
        { CenterX - WheelDx, AxleRearY,  true  },
        { CenterX + WheelDx, AxleRearY,  false },
    };

    for (int i = 0; i < 4; ++i)
    {
        const float TempC  = Reading.Corners[i].TreadTemperatureCelsius;
        const float BarKpa = Reading.Corners[i].PressureBar * 100.0f;
        const bool IsWarm  = (TempC > 72.0f) || (i >= 2 && ShowDrivetrain);
        const RgbaColor TyreCol = AmberTyres
            ? RgbaColor{ 0.96f, 0.62f, 0.16f, 0.92f }
            : (IsWarm ? RgbaColor{ 0.96f, 0.48f, 0.14f, 0.94f } : RgbaColor{ 0.20f, 0.80f, 0.98f, 0.92f });

        PanelBoxParameters Tyre {};
        Tyre.CenterX           = WPos[i].x;
        Tyre.CenterY           = WPos[i].y;
        Tyre.WidthPx           = 13.0f * S;
        Tyre.HeightPx          = 30.0f * S;
        Tyre.CornerRadiusPx    = 4.5f * S;
        Tyre.BorderThicknessPx = 1.2f;
        Tyre.PrimaryColor      = { TyreCol.Red * 0.22f, TyreCol.Green * 0.22f, TyreCol.Blue * 0.22f, 0.96f };
        Tyre.SecondaryColor    = TyreCol;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Tyre);

        if (ShowCallouts)
        {
            char KpaBuf[16] {};
            char TmpBuf[16] {};
            std::snprintf(KpaBuf, sizeof(KpaBuf), "%d kPa", static_cast<int>(BarKpa + 0.5f));
            std::snprintf(TmpBuf, sizeof(TmpBuf), "%d C", static_cast<int>(TempC + 0.5f));
            const float Tx = WPos[i].left ? (WPos[i].x - std::max(10.0f, 14.0f * S)) : (WPos[i].x + std::max(10.0f, 14.0f * S));
            const TextHorizontalAlign Align = WPos[i].left ? TextHorizontalAlign::Right : TextHorizontalAlign::Left;
            const float FontK = std::max(8.4f, 9.2f * S);
            const float FontT = std::max(7.6f, 8.2f * S);
            const float DyUp  = std::max(6.8f, 6.2f * S);
            const float DyDn  = std::max(7.2f, 7.5f * S);
            ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, KpaBuf, Tx, WPos[i].y - DyUp, FontK, { 0.92f, 0.94f, 0.97f, 0.95f }, Align, 0.04f);
            ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, TmpBuf, Tx, WPos[i].y + DyDn, FontT, TyreCol, Align, 0.04f);
        }
    }

    if (ShowDrivetrain)
    {
        const float SweepU = 0.5f + 0.5f * std::sin(static_cast<float>(ScanPhaseSeconds) * 1.3f);
        const float ScanY  = (CenterY - 0.52f * BodyH) + SweepU * (BodyH * 1.04f);
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, CenterX - 48.0f * S, ScanY, CenterX + 48.0f * S, ScanY,
            1.6f, { 0.22f, 0.92f, 0.98f, 0.85f }, 3.0f);
    }
}

void GraphicalInterfaceWidgets::AppendUltrasonicSensorRadar(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    float                          RadiusPx,
    float                          SteerDegrees,
    float                          HeadingDegrees,
    float                          ObstacleDistCm,
    double                         PhaseSeconds)
{
    (void)PhaseSeconds;
    const float R = RadiusPx;
    const RgbaColor Crimson { 0.92f, 0.16f, 0.26f, 0.96f };

    // 4 full 360° concentric ultrasonic range rings orbiting the REAL 3D top-down wireframe vehicle (no fake 2D car!)
    static constexpr const char* kRingLabels[4] = { "25cm", "50cm", "75cm", "100cm" };
    static constexpr float kRingFracs[4]        = { 0.46f, 0.64f, 0.82f, 1.00f };
    for (int I = 0; I < 4; ++I)
    {
        const float RingR = R * kRingFracs[I];
        RadialArcParameters Ring {};
        Ring.CenterX = CenterX; Ring.CenterY = CenterY;
        Ring.InnerRadiusPx = RingR - 0.9f; Ring.OuterRadiusPx = RingR;
        Ring.StartAngleRad = 0.0f; Ring.SweepAngleRad = 2.0f * PiConst;
        Ring.RoundCapsEnabled = false;
        Ring.StartColor = { 0.64f, 0.74f, 0.82f, 0.14f + static_cast<float>(I) * 0.03f };
        Ring.EndColor   = Ring.StartColor;
        ModularGaugeComponents::AppendRadialArc(OutBuffer, Ring);

        const float LblAng = 0.62f;
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kRingLabels[I],
            CenterX + std::cos(LblAng) * RingR + 8.0f,
            CenterY + std::sin(LblAng) * RingR,
            8.4f, { 0.58f, 0.64f, 0.72f, 0.90f }, TextHorizontalAlign::Left, 0.04f);
    }

    // Subtle cardinal bearing ticks around outer 100cm ring
    for (int Ai = 0; Ai < 12; ++Ai)
    {
        const float A  = static_cast<float>(Ai) * (PiConst / 6.0f);
        const float R0 = R * 0.96f;
        const float R1 = R * 1.01f;
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer,
            CenterX + std::cos(A) * R0, CenterY + std::sin(A) * R0,
            CenterX + std::cos(A) * R1, CenterY + std::sin(A) * R1,
            0.8f, { 0.58f, 0.64f, 0.72f, 0.32f }, 0.0f);
    }

    // Top graduated Steer XX deg arc + crimson sweep & radial steering ray
    const float SteerR = R * 1.08f;
    for (int Ti = 0; Ti < 29; ++Ti)
    {
        const float Frac = (static_cast<float>(Ti) / 28.0f) * 2.0f - 1.0f;
        const float Ang  = -PiConst * 0.5f + Frac * 0.58f;
        const bool  Maj  = (Ti % 4 == 0);
        const float R0   = SteerR - (Maj ? 7.5f : 4.2f);
        const float R1   = SteerR + 2.0f;
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer,
            CenterX + std::cos(Ang) * R0, CenterY + std::sin(Ang) * R0,
            CenterX + std::cos(Ang) * R1, CenterY + std::sin(Ang) * R1,
            Maj ? 1.1f : 0.7f, { 0.66f, 0.70f, 0.76f, Maj ? 0.54f : 0.28f }, 0.0f);
    }

    const float SteerSweep = (std::clamp(SteerDegrees, -35.0f, 35.0f) / 35.0f) * 0.54f;
    if (std::fabs(SteerSweep) > 0.01f)
    {
        RadialArcParameters SteerFill {};
        SteerFill.CenterX = CenterX; SteerFill.CenterY = CenterY;
        SteerFill.InnerRadiusPx = SteerR - 8.5f; SteerFill.OuterRadiusPx = SteerR + 1.0f;
        SteerFill.StartAngleRad = (SteerSweep >= 0.0f) ? (-PiConst * 0.5f) : (-PiConst * 0.5f + SteerSweep);
        SteerFill.SweepAngleRad = std::fabs(SteerSweep);
        SteerFill.StartColor = Crimson; SteerFill.EndColor = { 0.98f, 0.24f, 0.34f, 0.96f };
        ModularGaugeComponents::AppendRadialArc(OutBuffer, SteerFill);
    }
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, CenterX, CenterY - SteerR - 8.0f, CenterX, CenterY - SteerR + 6.0f, 1.4f, Crimson, 0.0f);
    const float NeedleAng = -PiConst * 0.5f + SteerSweep;
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer,
        CenterX + std::cos(NeedleAng) * (R * 0.54f), CenterY + std::sin(NeedleAng) * (R * 0.54f),
        CenterX + std::cos(NeedleAng) * (SteerR + 2.0f), CenterY + std::sin(NeedleAng) * (SteerR + 2.0f),
        1.3f, Crimson, 0.0f);

    char SteerTxt[24] {};
    std::snprintf(SteerTxt, sizeof(SteerTxt), "Steer %d deg", static_cast<int>(std::round(std::fabs(SteerDegrees))));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, SteerTxt, CenterX, CenterY - SteerR - 18.0f, 11.0f,
        { 0.94f, 0.95f, 0.98f, 0.98f }, TextHorizontalAlign::Center, 0.04f);

    // Forward emerald LiDAR clear-zone cone
    RadialArcParameters FrontFill {};
    FrontFill.CenterX = CenterX; FrontFill.CenterY = CenterY;
    FrontFill.InnerRadiusPx = R * 0.56f; FrontFill.OuterRadiusPx = R * 0.94f;
    FrontFill.StartAngleRad = -PiConst * 0.66f; FrontFill.SweepAngleRad = PiConst * 0.32f;
    FrontFill.StartColor = { 0.16f, 0.86f, 0.60f, 0.14f }; FrontFill.EndColor = { 0.16f, 0.86f, 0.60f, 0.06f };
    ModularGaugeComponents::AppendRadialArc(OutBuffer, FrontFill);

    RadialArcParameters FrontRim = FrontFill;
    FrontRim.InnerRadiusPx = R * 0.93f; FrontRim.OuterRadiusPx = R * 0.955f;
    FrontRim.StartColor = { 0.18f, 0.90f, 0.64f, 0.72f }; FrontRim.EndColor = FrontRim.StartColor;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, FrontRim);

    // Front-left crimson ultrasonic obstacle detection sector
    const float ObsProx = std::clamp(1.0f - (ObstacleDistCm - 15.0f) / 95.0f, 0.18f, 0.95f);
    const float ObsR0   = R * 0.54f;
    const float ObsR1   = R * (0.60f + 0.32f * ObsProx);
    RadialArcParameters ObsSector {};
    ObsSector.CenterX = CenterX; ObsSector.CenterY = CenterY;
    ObsSector.InnerRadiusPx = ObsR0; ObsSector.OuterRadiusPx = ObsR1;
    ObsSector.StartAngleRad = -PiConst * 0.86f; ObsSector.SweepAngleRad = 0.42f;
    ObsSector.StartColor = { 0.88f, 0.14f, 0.22f, 0.22f };
    ObsSector.EndColor   = { 0.96f, 0.20f, 0.30f, 0.38f };
    ModularGaugeComponents::AppendRadialArc(OutBuffer, ObsSector);

    RadialArcParameters ObsRim = ObsSector;
    ObsRim.InnerRadiusPx = ObsR1 - 2.0f; ObsRim.OuterRadiusPx = ObsR1;
    ObsRim.StartColor = Crimson; ObsRim.EndColor = Crimson;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, ObsRim);

    // Rear amber proximity sensor arc
    RadialArcParameters RearSec {};
    RearSec.CenterX = CenterX; RearSec.CenterY = CenterY;
    RearSec.InnerRadiusPx = R * 0.54f; RearSec.OuterRadiusPx = R * 0.76f;
    RearSec.StartAngleRad = PiConst * 0.35f; RearSec.SweepAngleRad = PiConst * 0.30f;
    RearSec.StartColor = { 0.96f, 0.58f, 0.16f, 0.24f };
    RearSec.EndColor   = { 0.96f, 0.58f, 0.16f, 0.12f };
    ModularGaugeComponents::AppendRadialArc(OutBuffer, RearSec);

    RadialArcParameters RearRim = RearSec;
    RearRim.InnerRadiusPx = R * 0.75f; RearRim.OuterRadiusPx = R * 0.77f;
    RearRim.StartColor = { 0.96f, 0.60f, 0.16f, 0.86f }; RearRim.EndColor = RearRim.StartColor;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, RearRim);

    // Bottom linear compass heading (117 deg SE) positioned cleanly below outer ring
    const float CompY = CenterY + R + 24.0f;
    char HeadBuf[24] {};
    std::snprintf(HeadBuf, sizeof(HeadBuf), "%d deg SE", static_cast<int>(HeadingDegrees));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, HeadBuf, CenterX, CompY - 14.0f, 11.0f,
        { 0.95f, 0.96f, 0.98f, 1.0f }, TextHorizontalAlign::Center, 0.06f);
    for (int Ci = -12; Ci <= 12; ++Ci)
    {
        const float Tx  = CenterX + static_cast<float>(Ci) * 10.5f;
        const bool  Maj = (Ci % 4 == 0);
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, Tx, CompY - (Maj ? 5.5f : 2.8f), Tx, CompY + 3.0f,
            Maj ? 1.1f : 0.7f, { 0.58f, 0.60f, 0.66f, Maj ? 0.55f : 0.28f }, 0.0f);
    }
    AppendFilledDisc(OutBuffer, CenterX, CompY + 1.0f, 3.0f, Crimson);
}

void GraphicalInterfaceWidgets::AppendVehicleAttitudeInclinometer(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    float                          RadiusPx,
    float                          AngleRadians,
    bool                           IsPitchMode)
{
    const float R = RadiusPx;
    const RgbaColor Accent = IsPitchMode
        ? RgbaColor { 0.96f, 0.62f, 0.14f, 0.96f }
        : RgbaColor { 0.92f, 0.18f, 0.28f, 0.96f };

    // Matte obsidian instrument housing with hairline ring
    PanelBoxParameters Housing {};
    Housing.CenterX           = CenterX;
    Housing.CenterY           = CenterY;
    Housing.WidthPx           = R * 2.0f;
    Housing.HeightPx          = R * 2.0f;
    Housing.CornerRadiusPx    = R;
    Housing.BorderThicknessPx = 1.0f;
    Housing.PrimaryColor      = { 0.065f, 0.068f, 0.074f, 0.98f };
    Housing.SecondaryColor    = { 1.0f, 1.0f, 1.0f, 0.075f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Housing);

    // Subtle inner precision reticle ring
    RadialArcParameters InnerRing {};
    InnerRing.CenterX = CenterX; InnerRing.CenterY = CenterY;
    InnerRing.InnerRadiusPx = R - 14.5f; InnerRing.OuterRadiusPx = R - 13.5f;
    InnerRing.StartAngleRad = 0.0f; InnerRing.SweepAngleRad = 2.0f * PiConst;
    InnerRing.StartColor = { 1.0f, 1.0f, 1.0f, 0.06f }; InnerRing.EndColor = InnerRing.StartColor;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, InnerRing);

    // Left & right graduated degree tick scales (-30 deg .. +30 deg)
    for (int Side = -1; Side <= 1; Side += 2)
    {
        for (int Ti = -6; Ti <= 6; ++Ti)
        {
            const float A = (Side < 0 ? PiConst : 0.0f) + static_cast<float>(Ti) * (5.0f * PiConst / 180.0f);
            const bool  Maj = (Ti % 3 == 0);
            const float R0  = R - (Ti == 0 ? 13.0f : (Maj ? 10.0f : 6.5f));
            const float R1  = R - 2.0f;
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer,
                CenterX + std::cos(A) * R0, CenterY + std::sin(A) * R0,
                CenterX + std::cos(A) * R1, CenterY + std::sin(A) * R1,
                Ti == 0 ? 1.4f : (Maj ? 1.0f : 0.7f),
                Ti == 0 ? Accent : RgbaColor { 0.58f, 0.60f, 0.66f, Maj ? 0.52f : 0.26f }, 0.0f);
        }
    }

    // Active tilt sweep arc from 0 deg datum to AngleRadians on both edges
    if (std::fabs(AngleRadians) > 0.008f)
    {
        const float A0 = std::min(0.0f, AngleRadians);
        const float Sw = std::fabs(AngleRadians);
        RadialArcParameters Arc {};
        Arc.CenterX = CenterX; Arc.CenterY = CenterY;
        Arc.InnerRadiusPx = R - 13.5f; Arc.OuterRadiusPx = R - 9.0f;
        Arc.StartAngleRad = A0; Arc.SweepAngleRad = Sw; Arc.RoundCapsEnabled = true;
        Arc.StartColor = Accent; Arc.EndColor = Accent;
        ModularGaugeComponents::AppendRadialArc(OutBuffer, Arc);
        Arc.StartAngleRad = PiConst + A0;
        ModularGaugeComponents::AppendRadialArc(OutBuffer, Arc);
    }

    // Fixed center datum crosshairs
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, CenterX - 8.0f, CenterY, CenterX + 8.0f, CenterY, 0.8f, { 1.0f, 1.0f, 1.0f, 0.24f }, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, CenterX, CenterY - 8.0f, CenterX, CenterY + 8.0f, 0.8f, { 1.0f, 1.0f, 1.0f, 0.24f }, 0.0f);

    // Dynamic tilting artificial-horizon bar with luminous end pointers (zero vehicle silhouette!)
    const float C = std::cos(AngleRadians);
    const float S = std::sin(AngleRadians);
    const float HInner = 16.0f;
    const float HOuter = R - 13.0f;
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX - C * HOuter, CenterY - S * HOuter, CenterX - C * HInner, CenterY - S * HInner,
        1.7f, Accent, 0.4f);
    ModularGaugeComponents::AppendOrientedBar(
        OutBuffer, CenterX + C * HInner, CenterY + S * HInner, CenterX + C * HOuter, CenterY + S * HOuter,
        1.7f, Accent, 0.4f);
    AppendFilledDisc(OutBuffer, CenterX - C * HOuter, CenterY - S * HOuter, 2.3f, Accent);
    AppendFilledDisc(OutBuffer, CenterX + C * HOuter, CenterY + S * HOuter, 2.3f, Accent);

    // Crisp center numeric degree readout & mode label
    const int Deg = static_cast<int>(std::round(AngleRadians * (180.0f / PiConst)));
    char DegBuf[16] {};
    std::snprintf(DegBuf, sizeof(DegBuf), "%+d deg", Deg);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, IsPitchMode ? "PITCH" : "ROLL", CenterX, CenterY - R * 0.46f, 8.2f,
        { 0.54f, 0.56f, 0.62f, 0.90f }, TextHorizontalAlign::Center, 0.14f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, DegBuf, CenterX, CenterY + 5.0f, 16.0f,
        { 0.96f, 0.97f, 0.99f, 1.0f }, TextHorizontalAlign::Center, 0.02f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "0 LEVEL", CenterX, CenterY + R * 0.54f, 7.6f,
        { 0.44f, 0.46f, 0.52f, 0.82f }, TextHorizontalAlign::Center, 0.08f);
}

void GraphicalInterfaceWidgets::AppendTopographicElevationCard(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    float                          WidthPx,
    float                          HeightPx,
    float                          BaroKpa,
    float                          AltitudeMeters,
    int                            RideHeightMm,
    double                         PhaseSeconds)
{
    SurfaceContainerDescriptor Card {};
    Card.CenterX        = CenterX;
    Card.CenterY        = CenterY;
    Card.WidthPx        = WidthPx;
    Card.HeightPx       = HeightPx;
    Card.CornerRadiusPx = 20.0f;
    Card.PrimaryTint    = { 0.068f, 0.071f, 0.078f, 0.90f };
    AppendSurfaceContainer(OutBuffer, Card);

    const float Left = CenterX - 0.5f * WidthPx + 18.0f;
    const float Right = CenterX + 0.5f * WidthPx - 18.0f;
    const float Top = CenterY - 0.5f * HeightPx + 22.0f;

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "TERRAIN & ELEVATION", Left, Top, 8.8f,
        { 0.54f, 0.56f, 0.62f, 0.92f }, TextHorizontalAlign::Left, 0.12f);

    // Amber wireframe elevation ridge (Ref 4)
    const float BaseY = Top + 110.0f;
    const float RidgeW = Right - Left;
    static constexpr int kRidge = 14;
    const float Ph = static_cast<float>(PhaseSeconds) * 0.25f;
    for (int layer = 0; layer < 3; ++layer)
    {
        const float ly = BaseY + static_cast<float>(layer) * 14.0f;
        const float alpha = 0.85f - static_cast<float>(layer) * 0.24f;
        const RgbaColor RCol { 0.96f, 0.58f, 0.16f, alpha };
        float PrevX = Left;
        float PrevY = ly;
        for (int i = 0; i < kRidge; ++i)
        {
            const float u = static_cast<float>(i) / static_cast<float>(kRidge - 1);
            const float h = (38.0f - static_cast<float>(layer) * 7.0f)
                * std::exp(-std::pow((u - 0.52f) * 3.1f, 2.0f))
                + 6.0f * std::sin(u * 11.0f + Ph + static_cast<float>(layer));
            const float x = Left + u * RidgeW;
            const float y = ly - h;
            if (i > 0)
            {
                ModularGaugeComponents::AppendOrientedBar(OutBuffer, PrevX, PrevY, x, y, 1.3f, RCol, 0.4f);
            }
            PrevX = x;
            PrevY = y;
        }
    }

    char BaroBuf[24] {};
    char AltBuf[24] {};
    char RideBuf[24] {};
    std::snprintf(BaroBuf, sizeof(BaroBuf), "%.1f kPa", BaroKpa);
    std::snprintf(AltBuf,  sizeof(AltBuf),  "%.1f M",   AltitudeMeters);
    std::snprintf(RideBuf, sizeof(RideBuf), "Ride %+d mm", RideHeightMm);

    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Barometric", Left, Top + 168.0f, 8.8f, { 0.50f, 0.52f, 0.58f, 0.90f }, TextHorizontalAlign::Left, 0.04f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, BaroBuf, Left, Top + 190.0f, 17.5f, { 0.95f, 0.96f, 0.98f, 0.98f }, TextHorizontalAlign::Left, 0.04f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Elevation", Left, Top + 226.0f, 8.8f, { 0.50f, 0.52f, 0.58f, 0.90f }, TextHorizontalAlign::Left, 0.04f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, AltBuf, Left, Top + 248.0f, 17.5f, { 0.96f, 0.62f, 0.18f, 0.98f }, TextHorizontalAlign::Left, 0.04f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, RideBuf, Left, Top + 282.0f, 10.2f, { 0.68f, 0.70f, 0.76f, 0.92f }, TextHorizontalAlign::Left, 0.04f);
}

void GraphicalInterfaceWidgets::AppendWheelThermalGrid(
    InstrumentPrimitiveBuffer&      OutBuffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           CenterX,
    float                           CenterY,
    float                           WidthPx,
    float                           HeightPx,
    std::string_view                TitleText,
    std::string_view                BadgeText,
    const VehicleInstrumentReading& Reading)
{
    SurfaceContainerDescriptor Card {};
    Card.CenterX        = CenterX;
    Card.CenterY        = CenterY;
    Card.WidthPx        = WidthPx;
    Card.HeightPx       = HeightPx;
    Card.CornerRadiusPx = 20.0f;
    Card.PrimaryTint    = { 0.075f, 0.078f, 0.085f, 0.98f };
    AppendSurfaceContainer(OutBuffer, Card);

    const float Left = CenterX - 0.5f * WidthPx;
    const float Top  = CenterY - 0.5f * HeightPx;
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, TitleText, Left + 18.0f, Top + 24.0f, 12.4f, { 0.94f, 0.95f, 0.97f, 1.0f }, TextHorizontalAlign::Left, 0.02f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, BadgeText, Left + WidthPx - 18.0f, Top + 24.0f, 9.6f, { 0.22f, 0.86f, 0.66f, 0.95f }, TextHorizontalAlign::Right, 0.06f);

    static constexpr const char* kTags[4] = { "FL", "FR", "RL", "RR" };
    static constexpr float kDefKpa[4]     = { 238.0f, 238.0f, 235.0f, 236.0f };
    static constexpr float kDefTemp[4]    = { 84.0f, 86.0f, 82.0f, 83.0f };

    const float Gap     = 10.0f;
    const float PadX    = 16.0f;
    const float HeaderH = 38.0f;
    const float CellW   = (WidthPx - PadX * 2.0f - Gap) * 0.5f;
    const float CellH   = (HeightPx - HeaderH - 16.0f - Gap) * 0.5f;

    for (size_t I = 0u; I < 4u; ++I)
    {
        const size_t Col = I % 2u;
        const size_t Row = I / 2u;
        const float CellCx = Left + PadX + CellW * 0.5f + static_cast<float>(Col) * (CellW + Gap);
        const float CellCy = Top + HeaderH + CellH * 0.5f + static_cast<float>(Row) * (CellH + Gap);

        const float Kpa   = (Reading.Corners[I].PressureBar > 0.5f) ? (Reading.Corners[I].PressureBar * 100.0f) : kDefKpa[I];
        const float TempC = (Reading.Corners[I].TreadTemperatureCelsius > 25.0f) ? Reading.Corners[I].TreadTemperatureCelsius : kDefTemp[I];
        const float T01   = std::clamp((TempC - 45.0f) / 55.0f, 0.0f, 1.0f);
        const RgbaColor ThermalCol = (T01 > 0.65f)
            ? RgbaColor { 0.96f, 0.54f, 0.16f, 0.96f }
            : (T01 > 0.35f ? RgbaColor { 0.22f, 0.86f, 0.66f, 0.96f } : RgbaColor { 0.16f, 0.74f, 0.96f, 0.96f });

        PanelBoxParameters Cell {};
        Cell.CenterX           = CellCx;
        Cell.CenterY           = CellCy;
        Cell.WidthPx           = CellW;
        Cell.HeightPx          = CellH;
        Cell.CornerRadiusPx    = 14.0f;
        Cell.BorderThicknessPx = 1.0f;
        Cell.PrimaryColor      = { 0.105f, 0.110f, 0.120f, 0.96f };
        Cell.SecondaryColor    = { 1.0f, 1.0f, 1.0f, 0.055f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Cell);

        const float CLeft  = CellCx - CellW * 0.5f + 11.0f;
        const float CRight = CellCx + CellW * 0.5f - 11.0f;
        const bool  Compact = (CellH < 78.0f);
        const float CTop   = CellCy - CellH * 0.5f + (Compact ? 14.0f : 18.0f);
        char TempBuf[16] {};
        char KpaBuf[16]  {};
        std::snprintf(TempBuf, sizeof(TempBuf), "%d C", static_cast<int>(std::round(TempC)));
        std::snprintf(KpaBuf,  sizeof(KpaBuf),  "%d kPa", static_cast<int>(std::round(Kpa)));

        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, kTags[I], CLeft, CTop, Compact ? 8.4f : 9.6f, { 0.58f, 0.60f, 0.66f, 0.92f }, TextHorizontalAlign::Left, 0.08f);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, TempBuf, CRight, CTop, Compact ? 8.8f : 10.2f, ThermalCol, TextHorizontalAlign::Right, 0.03f);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, KpaBuf, CLeft, CellCy + (Compact ? 4.0f : 6.0f), Compact ? 11.6f : 14.6f, { 0.95f, 0.96f, 0.98f, 1.0f }, TextHorizontalAlign::Left, 0.02f);

        const float BarW  = CellW - 22.0f;
        const float BarY  = CellCy + CellH * 0.5f - (Compact ? 8.0f : 12.0f);
        const float FillW = std::max(8.0f, BarW * std::clamp(T01, 0.18f, 1.0f));
        PanelBoxParameters BgBar {};
        BgBar.CenterX = CellCx; BgBar.CenterY = BarY; BgBar.WidthPx = BarW; BgBar.HeightPx = 4.0f; BgBar.CornerRadiusPx = 2.0f;
        BgBar.PrimaryColor = { 0.18f, 0.19f, 0.21f, 0.92f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, BgBar);

        PanelBoxParameters FgBar {};
        FgBar.CenterX = CLeft + FillW * 0.5f; FgBar.CenterY = BarY; FgBar.WidthPx = FillW; FgBar.HeightPx = 4.0f; FgBar.CornerRadiusPx = 2.0f;
        FgBar.PrimaryColor = ThermalCol;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, FgBar);
    }
}

void GraphicalInterfaceWidgets::AppendCabinThermalHeatmap(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    float                          WidthPx,
    float                          HeightPx,
    float                          DriverTempC,
    float                          PassengerTempC,
    float                          RearTempC,
    uint32_t                       DriverSeatHeat,
    uint32_t                       PassengerSeatHeat,
    uint32_t                       FanLevel)
{
    const float Top   = CenterY - 0.5f * HeightPx;
    const float Fan01 = std::clamp(static_cast<float>(FanLevel) / 7.0f, 0.15f, 1.0f);

    auto TempToRgb = [](float Tc) -> RgbaColor
    {
        const float U = std::clamp((Tc - 16.0f) / 12.0f, 0.0f, 1.0f);
        if (U < 0.35f)
        {
            const float K = U / 0.35f;
            return { 0.06f + 0.08f * K, 0.62f + 0.22f * K, 0.96f - 0.04f * K, 1.0f };
        }
        if (U < 0.62f)
        {
            const float K = (U - 0.35f) / 0.27f;
            return { 0.14f + 0.42f * K, 0.84f + 0.02f * K, 0.92f - 0.50f * K, 1.0f };
        }
        const float K = (U - 0.62f) / 0.38f;
        return { 0.56f + 0.40f * K, 0.86f - 0.58f * K, 0.42f - 0.26f * K, 1.0f };
    };

    auto AppendPlume = [&](float Px, float Py, float RadiusPx, float Tc, float Intensity)
    {
        const RgbaColor Base = TempToRgb(Tc);
        static constexpr float kScales[5] = { 1.00f, 0.78f, 0.56f, 0.36f, 0.19f };
        static constexpr float kAlphas[5] = { 0.07f, 0.12f, 0.18f, 0.24f, 0.28f };
        for (int Ri = 0; Ri < 5; ++Ri)
        {
            const float R = RadiusPx * kScales[Ri];
            PanelBoxParameters Disc {};
            Disc.CenterX        = Px;
            Disc.CenterY        = Py;
            Disc.WidthPx        = R * 2.0f;
            Disc.HeightPx       = R * 1.75f;
            Disc.CornerRadiusPx = R * 0.88f;
            Disc.PrimaryColor   = { Base.Red, Base.Green, Base.Blue, kAlphas[Ri] * Intensity };
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Disc);
        }
    };

    const float ZFrontY = CenterY - HeightPx * 0.12f;
    const float ZRearY  = CenterY + HeightPx * 0.20f;
    const float ZLeftX  = CenterX - WidthPx * 0.18f;
    const float ZRightX = CenterX + WidthPx * 0.18f;
    const float BaseR   = std::min(WidthPx, HeightPx) * 0.30f;

    AppendPlume(ZLeftX,  ZFrontY, BaseR * (0.95f + 0.20f * Fan01), DriverTempC,    1.0f);
    AppendPlume(ZRightX, ZFrontY, BaseR * (0.95f + 0.20f * Fan01), PassengerTempC, 1.0f);
    AppendPlume(ZLeftX,  ZRearY,  BaseR * 0.84f, 0.65f * DriverTempC    + 0.35f * RearTempC, 0.80f);
    AppendPlume(ZRightX, ZRearY,  BaseR * 0.84f, 0.65f * PassengerTempC + 0.35f * RearTempC, 0.80f);

    if (DriverSeatHeat > 0u)
        AppendPlume(ZLeftX,  ZFrontY + 14.0f, BaseR * 0.44f, 24.5f + static_cast<float>(DriverSeatHeat) * 1.2f, 0.85f + static_cast<float>(DriverSeatHeat) * 0.15f);
    if (PassengerSeatHeat > 0u)
        AppendPlume(ZRightX, ZFrontY + 14.0f, BaseR * 0.44f, 24.5f + static_cast<float>(PassengerSeatHeat) * 1.2f, 0.85f + static_cast<float>(PassengerSeatHeat) * 0.15f);

    auto DrawZonePill = [&](float Px, float Py, std::string_view Label, float TempVal, uint32_t HeatLvl)
    {
        const RgbaColor Col = TempToRgb(TempVal);
        PanelBoxParameters Pill {};
        Pill.CenterX           = Px;
        Pill.CenterY           = Py;
        Pill.WidthPx           = 98.0f;
        Pill.HeightPx          = 44.0f;
        Pill.CornerRadiusPx    = 14.0f;
        Pill.BorderThicknessPx = 1.0f;
        Pill.PrimaryColor      = { 0.06f, 0.065f, 0.072f, 0.82f };
        Pill.SecondaryColor    = { Col.Red, Col.Green, Col.Blue, 0.55f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Pill);

        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, Label, Px, Py - 7.0f, 8.2f, { 0.64f, 0.66f, 0.72f, 0.95f }, TextHorizontalAlign::Center, 0.08f);
        char ValBuf[24] {};
        if (HeatLvl > 0u)
            std::snprintf(ValBuf, sizeof(ValBuf), "%.1f C  H%u", TempVal, HeatLvl);
        else
            std::snprintf(ValBuf, sizeof(ValBuf), "%.1f C", TempVal);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, ValBuf, Px, Py + 11.0f, 11.8f, Col, TextHorizontalAlign::Center, 0.02f);
    };

    DrawZonePill(ZLeftX,  ZFrontY,        "DRIVER",    DriverTempC,    DriverSeatHeat);
    DrawZonePill(ZRightX, ZFrontY,        "PASSENGER", PassengerTempC, PassengerSeatHeat);
    DrawZonePill(ZLeftX,  ZRearY + 6.0f,  "REAR L",    0.65f * DriverTempC    + 0.35f * RearTempC, 0u);
    DrawZonePill(ZRightX, ZRearY + 6.0f,  "REAR R",    0.65f * PassengerTempC + 0.35f * RearTempC, 0u);

    // Bottom Thermal Spectrum Legend Bar (16 C -> 22 C -> 28 C)
    const float LegW = std::min(WidthPx - 56.0f, 340.0f);
    const float LegY = Top + HeightPx - 22.0f;
    static constexpr int kSegs = 12;
    const float SegW = LegW / static_cast<float>(kSegs);
    for (int Si = 0; Si < kSegs; ++Si)
    {
        const float TSample = 16.0f + (static_cast<float>(Si) + 0.5f) * (12.0f / static_cast<float>(kSegs));
        const RgbaColor Col = TempToRgb(TSample);
        PanelBoxParameters Seg {};
        Seg.CenterX        = CenterX - LegW * 0.5f + (static_cast<float>(Si) + 0.5f) * SegW;
        Seg.CenterY        = LegY;
        Seg.WidthPx        = SegW + 1.0f;
        Seg.HeightPx       = 6.0f;
        Seg.CornerRadiusPx = 3.0f;
        Seg.PrimaryColor   = { Col.Red, Col.Green, Col.Blue, 0.92f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Seg);
    }
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "16 C COOL",     CenterX - LegW * 0.5f, LegY - 11.0f, 8.2f, { 0.16f, 0.78f, 0.98f, 0.92f }, TextHorizontalAlign::Left,   0.06f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "22 C BALANCED", CenterX,               LegY - 11.0f, 8.2f, { 0.34f, 0.88f, 0.68f, 0.92f }, TextHorizontalAlign::Center, 0.06f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "28 C WARM",     CenterX + LegW * 0.5f, LegY - 11.0f, 8.2f, { 0.96f, 0.42f, 0.24f, 0.92f }, TextHorizontalAlign::Right,  0.06f);
}

} // namespace Frontier::Components::Instrumentation
