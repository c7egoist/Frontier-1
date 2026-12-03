/*============================================================================================================================================
                                                   REUSABLECLUSTERWIDGETS.CPP
============================================================================================================================================*/
// 🧩 Implementation of modular reusable C++20 automotive gauge, dial, ribbon, gear, status & telemetry UI widgets

#include "Engine/Components/Instrumentation/ReusableClusterWidgets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Frontier::Components::Instrumentation
{

namespace
{

constexpr float PiConst  = 3.14159265359f;
constexpr float DegToRad = PiConst / 180.0f;

} // namespace

const char* ReusableClusterWidgets::ResolveDriveProfileTitle(VehicleDriveProfile Profile) noexcept
{
    switch (Profile)
    {
        case VehicleDriveProfile::Comfort: return "COMFORT";
        case VehicleDriveProfile::Sport:   return "SPORT";
        case VehicleDriveProfile::Track:   return "TRACK";
        case VehicleDriveProfile::Drift:   return "DRIFT";
        default:                           return "SPORT";
    }
}

void ReusableClusterWidgets::FormatTransmissionGearLabel(int32_t ActiveGear, char OutLabel[8]) noexcept
{
    if (ActiveGear < 0)
    {
        std::snprintf(OutLabel, 8u, "R");
    }
    else if (ActiveGear == 0)
    {
        std::snprintf(OutLabel, 8u, "N");
    }
    else
    {
        std::snprintf(OutLabel, 8u, "%d", std::clamp(ActiveGear, 1, 99));
    }
}

std::string ReusableClusterWidgets::ConvertDigitsToChiseledCodes(std::string_view AsciiDigits)
{
    std::string Out {};
    Out.reserve(AsciiDigits.size());
    for (char Ch : AsciiDigits)
    {
        if (Ch >= '0' && Ch <= '9')
        {
            Out.push_back(static_cast<char>(16 + (Ch - '0')));
        }
        else if (Ch == 'R')
        {
            Out.push_back(static_cast<char>(26));
        }
        else if (Ch == 'N')
        {
            Out.push_back(static_cast<char>(27));
        }
        else
        {
            Out.push_back(Ch);
        }
    }
    return Out;
}

void ReusableClusterWidgets::AppendFuelDispenserIcon(
    InstrumentPrimitiveBuffer& Buffer,
    float                      CenterX,
    float                      CenterY,
    float                      ScaleFactor,
    const RgbaColor&           ForegroundTint,
    const RgbaColor&           CutoutTint,
    bool                       EnableLeftDoorArrow)
{
    if (EnableLeftDoorArrow)
    {
        ModularGaugeComponents::AppendChevronSignal(
            Buffer, CenterX - 15.5f * ScaleFactor, CenterY + 1.0f * ScaleFactor,
            4.2f * ScaleFactor, 1.5f * ScaleFactor, 2.8f * ScaleFactor, PiConst, 0.0f, ForegroundTint);
    }

    PanelBoxParameters Body {};
    Body.CenterX        = CenterX;
    Body.CenterY        = CenterY;
    Body.WidthPx        = 15.0f * ScaleFactor;
    Body.HeightPx       = 22.0f * ScaleFactor;
    Body.CornerRadiusPx = 2.4f * ScaleFactor;
    Body.PrimaryColor   = ForegroundTint;
    Body.SecondaryColor = ForegroundTint;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Body);

    PanelBoxParameters Win {};
    Win.CenterX        = CenterX;
    Win.CenterY        = CenterY - 5.2f * ScaleFactor;
    Win.WidthPx        = 10.2f * ScaleFactor;
    Win.HeightPx       = 6.6f * ScaleFactor;
    Win.CornerRadiusPx = 1.2f * ScaleFactor;
    Win.PrimaryColor   = CutoutTint;
    Win.SecondaryColor = CutoutTint;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Win);

    PanelBoxParameters Plinth {};
    Plinth.CenterX        = CenterX;
    Plinth.CenterY        = CenterY + 11.6f * ScaleFactor;
    Plinth.WidthPx        = 19.0f * ScaleFactor;
    Plinth.HeightPx       = 2.6f * ScaleFactor;
    Plinth.CornerRadiusPx = 1.0f * ScaleFactor;
    Plinth.PrimaryColor   = ForegroundTint;
    Plinth.SecondaryColor = ForegroundTint;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Plinth);

    ModularGaugeComponents::AppendQuadraticBezier(
        Buffer,
        CenterX + 7.2f * ScaleFactor, CenterY - 1.5f * ScaleFactor,
        CenterX + 14.5f * ScaleFactor, CenterY + 8.5f * ScaleFactor,
        CenterX + 12.2f * ScaleFactor, CenterY - 6.5f * ScaleFactor,
        1.15f * ScaleFactor, ForegroundTint, ForegroundTint);
    ModularGaugeComponents::AppendOrientedBar(
        Buffer,
        CenterX + 12.2f * ScaleFactor, CenterY - 6.5f * ScaleFactor,
        CenterX + 9.2f * ScaleFactor, CenterY - 10.2f * ScaleFactor,
        2.1f * ScaleFactor, ForegroundTint, 0.8f * ScaleFactor);
}

void ReusableClusterWidgets::AppendCoolantThermometerIcon(
    InstrumentPrimitiveBuffer& Buffer,
    float                      CenterX,
    float                      CenterY,
    float                      ScaleFactor,
    const RgbaColor&           ForegroundTint)
{
    ModularGaugeComponents::AppendOrientedBar(
        Buffer, CenterX, CenterY - 11.5f * ScaleFactor, CenterX, CenterY + 2.5f * ScaleFactor,
        2.6f * ScaleFactor, ForegroundTint, 1.2f * ScaleFactor);

    PanelBoxParameters Bulb {};
    Bulb.CenterX        = CenterX;
    Bulb.CenterY        = CenterY + 3.2f * ScaleFactor;
    Bulb.WidthPx        = 6.4f * ScaleFactor;
    Bulb.HeightPx       = 6.4f * ScaleFactor;
    Bulb.CornerRadiusPx = 3.2f * ScaleFactor;
    Bulb.PrimaryColor   = ForegroundTint;
    Bulb.SecondaryColor = ForegroundTint;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Bulb);

    for (int TickIdx = 0; TickIdx < 3; ++TickIdx)
    {
        const float Ty = CenterY - (9.5f - static_cast<float>(TickIdx) * 3.8f) * ScaleFactor;
        ModularGaugeComponents::AppendOrientedBar(
            Buffer, CenterX + 1.2f * ScaleFactor, Ty, CenterX + 5.8f * ScaleFactor, Ty,
            1.6f * ScaleFactor, ForegroundTint, 0.6f * ScaleFactor);
    }

    for (int WaveRow = 0; WaveRow < 2; ++WaveRow)
    {
        const float Wy = CenterY + (7.8f + static_cast<float>(WaveRow) * 4.2f) * ScaleFactor;
        ModularGaugeComponents::AppendQuadraticBezier(
            Buffer, CenterX - 11.5f * ScaleFactor, Wy, CenterX - 5.8f * ScaleFactor, Wy - 2.4f * ScaleFactor, CenterX, Wy,
            1.05f * ScaleFactor, ForegroundTint, ForegroundTint);
        ModularGaugeComponents::AppendQuadraticBezier(
            Buffer, CenterX, Wy, CenterX + 5.8f * ScaleFactor, Wy + 2.4f * ScaleFactor, CenterX + 11.5f * ScaleFactor, Wy,
            1.05f * ScaleFactor, ForegroundTint, ForegroundTint);
    }
}

void ReusableClusterWidgets::AppendSegmentedLevelBar(
    InstrumentPrimitiveBuffer&         Buffer,
    const SegmentedLevelBarDescriptor& Descriptor)
{
    const float ClampedFill = std::clamp(Descriptor.NormalizedFill01, 0.0f, 1.0f);
    for (uint32_t SegIdx = 0u; SegIdx < Descriptor.SegmentCount; ++SegIdx)
    {
        const float SegCx = Descriptor.OriginX + static_cast<float>(SegIdx) * Descriptor.SegmentPitchPx;
        const bool  Lit   = (ClampedFill * static_cast<float>(Descriptor.SegmentCount) > static_cast<float>(SegIdx) + 0.15f);
        PanelBoxParameters Seg {};
        Seg.CenterX        = SegCx;
        Seg.CenterY        = Descriptor.CenterY;
        Seg.WidthPx        = Descriptor.SegmentWidthPx;
        Seg.HeightPx       = Descriptor.SegmentHeightPx;
        Seg.CornerRadiusPx = 1.0f;
        Seg.PrimaryColor   = Lit ? Descriptor.ActiveTint : Descriptor.InactiveTint;
        Seg.SecondaryColor = Seg.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(Buffer, Seg);
    }

    const float UnderlineY = Descriptor.CenterY + Descriptor.UnderlineOffsetY;
    if (Descriptor.EnableLeftUnderline)
    {
        ModularGaugeComponents::AppendOrientedBar(
            Buffer, Descriptor.LeftUnderlineStartX, UnderlineY, Descriptor.LeftUnderlineEndX, UnderlineY,
            3.2f, Descriptor.LeftUnderlineTint, 0.8f);
    }
    if (Descriptor.EnableRightUnderline)
    {
        ModularGaugeComponents::AppendOrientedBar(
            Buffer, Descriptor.RightUnderlineStartX, UnderlineY, Descriptor.RightUnderlineEndX, UnderlineY,
            3.2f, Descriptor.RightUnderlineTint, 0.8f);
    }
}

void ReusableClusterWidgets::AppendCurvedFlankGauge(
    InstrumentPrimitiveBuffer&        Buffer,
    const CurvedFlankGaugeDescriptor& Descriptor)
{
    const float SpanRad = Descriptor.BottomAngleRad - Descriptor.TopAngleRad;

    RadialArcParameters Track {};
    Track.CenterX          = Descriptor.ArcCenterX;
    Track.CenterY          = Descriptor.ArcCenterY;
    Track.InnerRadiusPx    = Descriptor.ArcRadiusPx - 1.5f;
    Track.OuterRadiusPx    = Descriptor.ArcRadiusPx + 1.5f;
    Track.StartAngleRad    = Descriptor.TopAngleRad;
    Track.SweepAngleRad    = SpanRad;
    Track.RoundCapsEnabled = false;
    Track.StartColor       = Descriptor.TrackTint;
    Track.EndColor         = Descriptor.TrackTint;
    ModularGaugeComponents::AppendRadialArc(Buffer, Track);

    for (float EndRad : { Descriptor.TopAngleRad, Descriptor.BottomAngleRad })
    {
        const float Ex = Descriptor.ArcCenterX + std::cos(EndRad) * Descriptor.ArcRadiusPx;
        const float Ey = Descriptor.ArcCenterY + std::sin(EndRad) * Descriptor.ArcRadiusPx;
        ModularGaugeComponents::AppendOrientedBar(
            Buffer, Ex + Descriptor.TickLeftOffsetPx, Ey, Ex + Descriptor.TickRightOffsetPx, Ey,
            2.0f, Descriptor.TrackTint, 0.6f);
    }

    if (!Descriptor.SuppressNearZero || Descriptor.NormalizedFill01 > 0.01f)
    {
        RadialArcParameters Fill {};
        Fill.CenterX          = Descriptor.ArcCenterX;
        Fill.CenterY          = Descriptor.ArcCenterY;
        Fill.InnerRadiusPx    = Descriptor.ArcRadiusPx - Descriptor.FillHalfWidthPx;
        Fill.OuterRadiusPx    = Descriptor.ArcRadiusPx + Descriptor.FillHalfWidthPx;
        Fill.StartAngleRad    = Descriptor.BottomAngleRad;
        Fill.SweepAngleRad    = -SpanRad * Descriptor.NormalizedFill01;
        Fill.HaloRadiusPx     = Descriptor.FillGlareRadiusPx;
        Fill.RoundCapsEnabled = false;
        Fill.StartColor       = Descriptor.ActiveFillTint;
        Fill.EndColor         = Descriptor.ActiveFillTint;
        ModularGaugeComponents::AppendRadialArc(Buffer, Fill);
    }
}

void ReusableClusterWidgets::AppendCurvedSegmentArc(
    InstrumentPrimitiveBuffer&        Buffer,
    const CurvedSegmentArcDescriptor& Descriptor)
{
    const float ClampedRatio = std::clamp(Descriptor.NormalizedFill01, 0.0f, 1.0f);
    for (uint32_t Seg = 0u; Seg < Descriptor.SegmentCount; ++Seg)
    {
        const float AngleRad = (Descriptor.OriginAngleDeg + static_cast<float>(Seg) * Descriptor.StepAngleDeg) * DegToRad;
        const bool  Lit      = (ClampedRatio * static_cast<float>(Descriptor.SegmentCount) > static_cast<float>(Seg) + 0.15f);
        RadialArcParameters SegArc {};
        SegArc.CenterX          = Descriptor.CenterX;
        SegArc.CenterY          = Descriptor.CenterY;
        SegArc.InnerRadiusPx    = Descriptor.InnerRadiusPx;
        SegArc.OuterRadiusPx    = Descriptor.OuterRadiusPx;
        SegArc.StartAngleRad    = AngleRad;
        SegArc.SweepAngleRad    = Descriptor.SegmentSweepDeg * DegToRad;
        SegArc.HaloRadiusPx     = Lit ? 4.0f : 0.0f;
        SegArc.RoundCapsEnabled = false;
        SegArc.StartColor       = Lit ? Descriptor.ActiveTint : Descriptor.InactiveTint;
        SegArc.EndColor         = SegArc.StartColor;
        ModularGaugeComponents::AppendRadialArc(Buffer, SegArc);
    }
}

void ReusableClusterWidgets::AppendAdjacentGearRow(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    int32_t                        ActiveGear,
    float                          CenterX,
    float                          CenterY,
    const RgbaColor&               ActiveTint,
    const RgbaColor&               AdjacentTint)
{
    char PrevGearStr[8] = "";
    char CurGearStr[8]  = "";
    char NextGearStr[8] = "";
    FormatTransmissionGearLabel(ActiveGear, CurGearStr);
    if (ActiveGear == 0)
    {
        std::snprintf(PrevGearStr, sizeof(PrevGearStr), "R");
        std::snprintf(NextGearStr, sizeof(NextGearStr), "1");
    }
    else if (ActiveGear < 0)
    {
        std::snprintf(NextGearStr, sizeof(NextGearStr), "N");
    }
    else
    {
        FormatTransmissionGearLabel(ActiveGear - 1, PrevGearStr);
        if (ActiveGear < 8)
        {
            FormatTransmissionGearLabel(ActiveGear + 1, NextGearStr);
        }
    }

    if (PrevGearStr[0] != '\0')
    {
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, PrevGearStr, CenterX - 38.0f, CenterY + 2.0f, 18.0f,
            AdjacentTint, TextHorizontalAlign::Center, 0.0f, 0.0f, 0.0f, {}, 0.72f);
    }
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, CurGearStr, CenterX, CenterY, 34.0f,
        ActiveTint, TextHorizontalAlign::Center, 0.0f, 0.04f, 0.0f, {}, 0.72f);
    if (NextGearStr[0] != '\0')
    {
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, NextGearStr, CenterX + 38.0f, CenterY + 2.0f, 18.0f,
            AdjacentTint, TextHorizontalAlign::Center, 0.0f, 0.0f, 0.0f, {}, 0.72f);
    }
}

void ReusableClusterWidgets::AppendConcentricSportDial(
    InstrumentPrimitiveBuffer&           Buffer,
    const ProceduralTypefaceSheet&       Typeface,
    const ConcentricSportDialDescriptor& Descriptor)
{
    const float DialCx = Descriptor.CenterX;
    const float DialCy = Descriptor.CenterY;

    PanelBoxParameters DialGlow {};
    DialGlow.CenterX        = DialCx;
    DialGlow.CenterY        = DialCy;
    DialGlow.WidthPx        = 464.0f;
    DialGlow.HeightPx       = 464.0f;
    DialGlow.CornerRadiusPx = 232.0f;
    DialGlow.Gradient       = BoxGradientDirection::RadialCenter;
    DialGlow.PrimaryColor   = { 0.125f, 0.155f, 0.192f, 0.65f };
    DialGlow.SecondaryColor = { 0.050f, 0.058f, 0.072f, 0.0f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, DialGlow);

    RadialArcParameters OuterHairline {};
    OuterHairline.CenterX          = DialCx;
    OuterHairline.CenterY          = DialCy;
    OuterHairline.InnerRadiusPx    = 216.0f;
    OuterHairline.OuterRadiusPx    = 218.0f;
    OuterHairline.StartAngleRad    = 142.0f * DegToRad;
    OuterHairline.SweepAngleRad    = 256.0f * DegToRad;
    OuterHairline.RoundCapsEnabled = false;
    OuterHairline.StartColor       = { 0.25f, 0.31f, 0.38f, 0.80f };
    OuterHairline.EndColor         = { 0.25f, 0.31f, 0.38f, 0.80f };
    ModularGaugeComponents::AppendRadialArc(Buffer, OuterHairline);

    for (float EndDeg : { 142.0f, 398.0f })
    {
        const float Rad = EndDeg * DegToRad;
        ModularGaugeComponents::AppendOrientedBar(
            Buffer,
            DialCx + std::cos(Rad) * 209.0f, DialCy + std::sin(Rad) * 209.0f,
            DialCx + std::cos(Rad) * 218.0f, DialCy + std::sin(Rad) * 218.0f,
            1.6f, { 0.27f, 0.34f, 0.41f, 0.82f }, 0.6f);
    }

    PanelBoxParameters InnerDisc {};
    InnerDisc.CenterX           = DialCx;
    InnerDisc.CenterY           = DialCy;
    InnerDisc.WidthPx           = 372.0f;
    InnerDisc.HeightPx          = 372.0f;
    InnerDisc.CornerRadiusPx    = 186.0f;
    InnerDisc.BorderThicknessPx = 1.6f;
    InnerDisc.Gradient          = BoxGradientDirection::RadialCenter;
    InnerDisc.PrimaryColor      = { 0.094f, 0.114f, 0.142f, 0.96f };
    InnerDisc.SecondaryColor    = { 0.15f, 0.19f, 0.24f, 0.72f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, InnerDisc);

    const RgbaColor SlateRingColor { 0.45f, 0.55f, 0.63f, 0.95f };
    RadialArcParameters MainTrack {};
    MainTrack.CenterX          = DialCx;
    MainTrack.CenterY          = DialCy;
    MainTrack.InnerRadiusPx    = 168.5f;
    MainTrack.OuterRadiusPx    = 172.5f;
    MainTrack.StartAngleRad    = 136.0f * DegToRad;
    MainTrack.SweepAngleRad    = 268.0f * DegToRad;
    MainTrack.RoundCapsEnabled = false;
    MainTrack.StartColor       = SlateRingColor;
    MainTrack.EndColor         = SlateRingColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, MainTrack);

    for (float EndDeg : { 136.0f, 404.0f })
    {
        const float Rad = EndDeg * DegToRad;
        ModularGaugeComponents::AppendOrientedBar(
            Buffer,
            DialCx + std::cos(Rad) * 158.0f, DialCy + std::sin(Rad) * 158.0f,
            DialCx + std::cos(Rad) * 172.5f, DialCy + std::sin(Rad) * 172.5f,
            2.4f, SlateRingColor, 0.8f);
    }

    RadialArcParameters IdleSectorPad {};
    IdleSectorPad.CenterX          = DialCx;
    IdleSectorPad.CenterY          = DialCy;
    IdleSectorPad.InnerRadiusPx    = 175.0f;
    IdleSectorPad.OuterRadiusPx    = 194.0f;
    IdleSectorPad.StartAngleRad    = 114.0f * DegToRad;
    IdleSectorPad.SweepAngleRad    = 21.0f * DegToRad;
    IdleSectorPad.RoundCapsEnabled = false;
    IdleSectorPad.StartColor       = { 0.45f, 0.54f, 0.62f, 0.92f };
    IdleSectorPad.EndColor         = { 0.49f, 0.58f, 0.66f, 0.95f };
    ModularGaugeComponents::AppendRadialArc(Buffer, IdleSectorPad);

    const float MaxRpm         = std::max(1000.0f, Descriptor.MaximumRpm);
    const float RpmEffective   = std::clamp((Descriptor.SmoothedRpm - 750.0f) / std::max(MaxRpm - 750.0f, 1000.0f), 0.0f, 1.0f);
    const float StartNeedleRad = 135.5f * DegToRad;
    const float SweepSpanRad   = 268.5f * DegToRad;
    const float NeedleRad      = StartNeedleRad + SweepSpanRad * RpmEffective;
    const RgbaColor SportCoral = Descriptor.AccentTint;

    if (RpmEffective > 0.012f)
    {
        RadialArcParameters ActiveArc {};
        ActiveArc.CenterX          = DialCx;
        ActiveArc.CenterY          = DialCy;
        ActiveArc.InnerRadiusPx    = 166.5f;
        ActiveArc.OuterRadiusPx    = 174.0f;
        ActiveArc.StartAngleRad    = StartNeedleRad;
        ActiveArc.SweepAngleRad    = SweepSpanRad * RpmEffective;
        ActiveArc.HaloRadiusPx     = 6.0f;
        ActiveArc.RoundCapsEnabled = false;
        ActiveArc.StartColor       = { 0.56f, 0.72f, 0.86f, 0.92f };
        ActiveArc.EndColor         = SportCoral;
        ModularGaugeComponents::AppendRadialArc(Buffer, ActiveArc);
    }

    PanelBoxParameters TopPip {};
    TopPip.CenterX        = DialCx;
    TopPip.CenterY        = DialCy - 157.0f;
    TopPip.WidthPx        = 4.2f;
    TopPip.HeightPx       = 4.2f;
    TopPip.CornerRadiusPx = 2.1f;
    TopPip.PrimaryColor   = SportCoral;
    TopPip.SecondaryColor = SportCoral;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, TopPip);

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, ResolveDriveProfileTitle(Descriptor.DriveProfile),
        DialCx, DialCy - 134.0f, 21.0f, SportCoral,
        TextHorizontalAlign::Center, 1.0f, 0.03f, 0.28f, SportCoral, 0.72f);

    const RgbaColor BracketTint { 0.22f, 0.27f, 0.33f, 0.88f };
    ModularGaugeComponents::AppendOrientedBar(Buffer, DialCx - 58.0f, DialCy - 86.0f, DialCx + 58.0f, DialCy - 86.0f, 1.5f, BracketTint, 0.5f);
    ModularGaugeComponents::AppendOrientedBar(Buffer, DialCx - 58.0f, DialCy - 86.0f, DialCx - 58.0f, DialCy - 79.0f, 1.5f, BracketTint, 0.5f);
    ModularGaugeComponents::AppendOrientedBar(Buffer, DialCx + 58.0f, DialCy - 86.0f, DialCx + 58.0f, DialCy - 79.0f, 1.5f, BracketTint, 0.5f);

    ModularGaugeComponents::AppendOrientedBar(Buffer, DialCx - 58.0f, DialCy + 70.0f, DialCx + 58.0f, DialCy + 70.0f, 1.5f, BracketTint, 0.5f);
    ModularGaugeComponents::AppendOrientedBar(Buffer, DialCx - 58.0f, DialCy + 63.0f, DialCx - 58.0f, DialCy + 70.0f, 1.5f, BracketTint, 0.5f);
    ModularGaugeComponents::AppendOrientedBar(Buffer, DialCx + 58.0f, DialCy + 63.0f, DialCx + 58.0f, DialCy + 70.0f, 1.5f, BracketTint, 0.5f);

    ModularGaugeComponents::AppendOrientedBar(Buffer, DialCx - 142.0f, DialCy - 2.0f, DialCx - 86.0f, DialCy - 2.0f, 1.5f, BracketTint, 0.5f);
    ModularGaugeComponents::AppendOrientedBar(Buffer, DialCx + 86.0f, DialCy - 2.0f, DialCx + 142.0f, DialCy - 2.0f, 1.5f, BracketTint, 0.5f);

    char SpeedText[16] {};
    std::snprintf(SpeedText, sizeof(SpeedText), "%d", std::max(0, static_cast<int>(std::lround(Descriptor.SmoothedSpeedKph))));
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, SpeedText,
        DialCx, DialCy - 16.0f, 96.0f, { 0.98f, 0.99f, 1.0f, 1.0f },
        TextHorizontalAlign::Center, 1.5f, 0.038f, 0.16f, { 0.75f, 0.86f, 0.98f, 0.5f }, 0.66f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "km/h",
        DialCx, DialCy + 46.0f, 17.5f, { 0.84f, 0.88f, 0.93f, 0.94f },
        TextHorizontalAlign::Center, 1.8f, 0.0f, 0.0f, {}, 0.82f);

    AppendAdjacentGearRow(
        Buffer, Typeface, Descriptor.ActiveGear, DialCx, DialCy + 143.0f,
        { 0.98f, 0.99f, 1.0f, 1.0f }, { 0.34f, 0.40f, 0.47f, 0.88f });

    TaperedNeedleParameters Needle {};
    Needle.CenterX          = DialCx;
    Needle.CenterY          = DialCy;
    Needle.AngleRadians     = NeedleRad;
    Needle.InnerStartRadius = 130.0f;
    Needle.TipRadius        = 205.0f;
    Needle.RootHalfWidthPx  = 3.4f;
    Needle.TipHalfWidthPx   = 2.2f;
    Needle.BossRadiusPx     = 0.0f;
    Needle.NeedleColor      = SportCoral;
    Needle.TrailColor       = { SportCoral.Red, SportCoral.Green, SportCoral.Blue, 0.28f };
    ModularGaugeComponents::AppendTaperedNeedle(Buffer, Needle);
}

void ReusableClusterWidgets::AppendLateralLoadTarget(
    InstrumentPrimitiveBuffer&         Buffer,
    const ProceduralTypefaceSheet&     Typeface,
    const LateralLoadTargetDescriptor& Descriptor)
{
    const float GCenterX = Descriptor.CenterX;
    const float GCenterY = Descriptor.CenterY;
    const float OuterGR  = Descriptor.OuterRadiusPx;
    const RgbaColor SportCoral = Descriptor.AccentTint;

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "G METER",
        Descriptor.TitleAnchorX, Descriptor.TitleCenterY, 27.0f, { 0.96f, 0.98f, 1.0f, 1.0f },
        TextHorizontalAlign::Left, 2.2f, 0.025f, 0.0f, {}, 0.75f);

    for (float RingR : { OuterGR, OuterGR * 0.67f, OuterGR * 0.34f })
    {
        RadialArcParameters WebRing {};
        WebRing.CenterX          = GCenterX;
        WebRing.CenterY          = GCenterY;
        WebRing.InnerRadiusPx    = RingR - 0.7f;
        WebRing.OuterRadiusPx    = RingR + 0.7f;
        WebRing.StartAngleRad    = 0.0f;
        WebRing.SweepAngleRad    = 6.2830f;
        WebRing.RoundCapsEnabled = true;
        WebRing.StartColor       = { 0.18f, 0.22f, 0.27f, 0.88f };
        WebRing.EndColor         = WebRing.StartColor;
        ModularGaugeComponents::AppendRadialArc(Buffer, WebRing);
    }

    const RgbaColor AxisColor { 0.32f, 0.38f, 0.45f, 0.88f };
    ModularGaugeComponents::AppendOrientedBar(Buffer, GCenterX - OuterGR - 12.0f, GCenterY, GCenterX + OuterGR + 12.0f, GCenterY, 1.3f, AxisColor, 0.5f);
    ModularGaugeComponents::AppendOrientedBar(Buffer, GCenterX, GCenterY - OuterGR - 12.0f, GCenterX, GCenterY + OuterGR + 12.0f, 1.3f, AxisColor, 0.5f);

    auto FormatCommaOneDecimal = [](float Magnitude, char Out[16]) noexcept
    {
        const int Tenths = std::clamp(static_cast<int>(std::lround(std::fabs(Magnitude) * 10.0f)), 0, 99);
        std::snprintf(Out, 16u, "%d,%d", Tenths / 10, Tenths % 10);
    };

    char TopGBuf[16] {}, BotGBuf[16] {}, LeftGBuf[16] {}, RightGBuf[16] {};
    FormatCommaOneDecimal(std::max(0.0f, -Descriptor.SmoothedLongitudinalG), TopGBuf);
    FormatCommaOneDecimal(std::max(0.0f,  Descriptor.SmoothedLongitudinalG), BotGBuf);
    FormatCommaOneDecimal(std::max(0.0f, -Descriptor.SmoothedLateralG),      LeftGBuf);
    FormatCommaOneDecimal(std::max(0.0f,  Descriptor.SmoothedLateralG),      RightGBuf);

    const RgbaColor DimGText { 0.43f, 0.49f, 0.56f, 0.92f };
    ModularGaugeComponents::AppendCharacterRun(Buffer, Typeface, TopGBuf,   GCenterX, GCenterY - OuterGR - 28.0f, 17.5f, DimGText, TextHorizontalAlign::Center, 0.6f, 0.0f, 0.0f, {}, 0.76f);
    ModularGaugeComponents::AppendCharacterRun(Buffer, Typeface, BotGBuf,   GCenterX, GCenterY + OuterGR + 28.0f, 17.5f, DimGText, TextHorizontalAlign::Center, 0.6f, 0.0f, 0.0f, {}, 0.76f);
    ModularGaugeComponents::AppendCharacterRun(Buffer, Typeface, LeftGBuf,  GCenterX - OuterGR - 20.0f, GCenterY, 17.5f, DimGText, TextHorizontalAlign::Right,  0.6f, 0.0f, 0.0f, {}, 0.76f);
    ModularGaugeComponents::AppendCharacterRun(Buffer, Typeface, RightGBuf, GCenterX + OuterGR + 20.0f, GCenterY, 17.5f, DimGText, TextHorizontalAlign::Left,   0.6f, 0.0f, 0.0f, {}, 0.76f);

    const float PuckX = GCenterX + std::clamp(Descriptor.SmoothedLateralG, -1.5f, 1.5f) * (OuterGR / 1.5f);
    const float PuckY = GCenterY - std::clamp(Descriptor.SmoothedLongitudinalG, -1.5f, 1.5f) * (OuterGR / 1.5f);

    RadialArcParameters PuckRing {};
    PuckRing.CenterX          = PuckX;
    PuckRing.CenterY          = PuckY;
    PuckRing.InnerRadiusPx    = 16.5f;
    PuckRing.OuterRadiusPx    = 18.4f;
    PuckRing.StartAngleRad    = 0.0f;
    PuckRing.SweepAngleRad    = 6.2830f;
    PuckRing.RoundCapsEnabled = true;
    PuckRing.StartColor       = SportCoral;
    PuckRing.EndColor         = SportCoral;
    ModularGaugeComponents::AppendRadialArc(Buffer, PuckRing);

    PanelBoxParameters PuckCore {};
    PuckCore.CenterX        = PuckX;
    PuckCore.CenterY        = PuckY;
    PuckCore.WidthPx        = 23.0f;
    PuckCore.HeightPx       = 23.0f;
    PuckCore.CornerRadiusPx = 11.5f;
    PuckCore.HaloRadiusPx   = 9.0f;
    PuckCore.PrimaryColor   = SportCoral;
    PuckCore.SecondaryColor = SportCoral;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, PuckCore);

    const int PeakHundredths = std::clamp(static_cast<int>(std::lround(Descriptor.PeakCombinedG * 100.0f)), 0, 999);
    char MaxGBuf[24] {};
    std::snprintf(MaxGBuf, sizeof(MaxGBuf), "%d,%02d G", PeakHundredths / 100, PeakHundredths % 100);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "MAX",
        GCenterX - 38.0f, Descriptor.PeakReadoutCenterY, 18.0f, SportCoral,
        TextHorizontalAlign::Right, 1.4f, 0.025f, 0.0f, {}, 0.76f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, MaxGBuf,
        GCenterX - 22.0f, Descriptor.PeakReadoutCenterY - 3.0f, 27.5f, { 0.97f, 0.98f, 1.0f, 1.0f },
        TextHorizontalAlign::Left, 1.6f, 0.035f, 0.0f, {}, 0.74f);
}

void ReusableClusterWidgets::AppendVerticalIndicatorColumn(
    InstrumentPrimitiveBuffer&               Buffer,
    const VerticalIndicatorColumnDescriptor& Descriptor)
{
    const float MidIdx = 0.5f * static_cast<float>(Descriptor.TotalCount > 0u ? Descriptor.TotalCount - 1u : 0u);
    for (uint32_t DotIdx = 0u; DotIdx < Descriptor.TotalCount; ++DotIdx)
    {
        const bool ActiveDot = (DotIdx == Descriptor.ActiveIndex);
        PanelBoxParameters Dot {};
        Dot.CenterX        = Descriptor.CenterX;
        Dot.CenterY        = Descriptor.CenterY + (static_cast<float>(DotIdx) - MidIdx) * Descriptor.VerticalStepPx;
        Dot.WidthPx        = ActiveDot ? 8.5f : 7.0f;
        Dot.HeightPx       = ActiveDot ? 8.5f : 7.0f;
        Dot.CornerRadiusPx = 4.5f;
        Dot.HaloRadiusPx   = ActiveDot ? 4.0f : 0.0f;
        Dot.PrimaryColor   = ActiveDot
            ? RgbaColor{ 0.98f, 0.99f, 1.0f, 1.0f }
            : RgbaColor{ 0.36f, 0.42f, 0.48f, 0.85f };
        Dot.SecondaryColor = Dot.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(Buffer, Dot);
    }
}

void ReusableClusterWidgets::EvaluateCurvedRibbonRails(
    float  StationUnits,
    float& OutTopX,
    float& OutTopY,
    float& OutBottomX,
    float& OutBottomY) noexcept
{
    const float U = std::clamp(StationUnits, 0.0f, 7.0f);
    if (U <= 2.5f)
    {
        const float T = U / 2.5f;
        OutTopX    = 62.0f  + (227.0f - 62.0f)  * T;
        OutTopY    = 382.0f + (172.0f - 382.0f) * T;
        OutBottomX = 88.0f  + (278.0f - 88.0f)  * T;
        OutBottomY = 404.0f + (224.0f - 404.0f) * T;
    }
    else if (U <= 4.0f)
    {
        const float T  = (U - 2.5f) / 1.5f;
        const float Om = 1.0f - T;
        OutTopX    = Om * Om * 227.0f + 2.0f * Om * T * 325.0f + T * T * 434.0f;
        OutTopY    = Om * Om * 172.0f + 2.0f * Om * T * 48.0f  + T * T * 48.0f;
        OutBottomX = Om * Om * 278.0f + 2.0f * Om * T * 350.0f + T * T * 434.0f;
        OutBottomY = Om * Om * 224.0f + 2.0f * Om * T * 156.0f + T * T * 156.0f;
    }
    else
    {
        const float Dx = (U - 4.0f) * 204.0f;
        OutTopX    = 434.0f + Dx;
        OutTopY    = 48.0f;
        OutBottomX = 434.0f + Dx;
        OutBottomY = 156.0f;
    }
}

void ReusableClusterWidgets::AppendCurvedRibbonTachometer(
    InstrumentPrimitiveBuffer&              Buffer,
    const ProceduralTypefaceSheet&          Typeface,
    const CurvedRibbonTachometerDescriptor& Descriptor)
{
    const float RpmUnits       = std::clamp(Descriptor.SmoothedRpm / 1000.0f, 0.0f, 7.0f);
    const RgbaColor OrangeRail { 0.90f, 0.45f, 0.17f, 0.98f };
    const RgbaColor DimRampRail{ 0.36f, 0.20f, 0.10f, 0.72f };
    const RgbaColor GreyCell   { 0.45f, 0.47f, 0.51f, 0.90f };

    for (int Cell = 4; Cell < 7; ++Cell)
    {
        const float XLeft  = 434.0f + static_cast<float>(Cell - 4) * 204.0f + 4.0f;
        const float XRight = 434.0f + static_cast<float>(Cell - 3) * 204.0f - 4.0f;
        ModularGaugeComponents::AppendOrientedBar(Buffer, XLeft, 48.0f,  XRight, 48.0f,  1.6f, GreyCell, 0.5f);
        ModularGaugeComponents::AppendOrientedBar(Buffer, XLeft, 156.0f, XRight, 156.0f, 1.6f, GreyCell, 0.5f);
        ModularGaugeComponents::AppendOrientedBar(Buffer, XLeft, 48.0f,  XLeft,  156.0f, 1.5f, GreyCell, 0.5f);
        ModularGaugeComponents::AppendOrientedBar(Buffer, XRight,48.0f,  XRight, 156.0f, 1.5f, GreyCell, 0.5f);
    }

    if (RpmUnits > 0.04f)
    {
        const float CurvedEnd = std::min(RpmUnits, 4.0f);
        constexpr int CurvedSteps = 24;
        for (int StepIdx = 0; StepIdx < CurvedSteps; ++StepIdx)
        {
            const float U0 = CurvedEnd * (static_cast<float>(StepIdx) / static_cast<float>(CurvedSteps));
            const float U1 = CurvedEnd * (static_cast<float>(StepIdx + 1) / static_cast<float>(CurvedSteps));
            if (U1 - U0 < 0.01f) continue;

            float Tx0 = 0.0f, Ty0 = 0.0f, Bx0 = 0.0f, By0 = 0.0f;
            float Tx1 = 0.0f, Ty1 = 0.0f, Bx1 = 0.0f, By1 = 0.0f;
            EvaluateCurvedRibbonRails(U0, Tx0, Ty0, Bx0, By0);
            EvaluateCurvedRibbonRails(U1, Tx1, Ty1, Bx1, By1);

            const float Mx0     = 0.5f * (Tx0 + Bx0), My0 = 0.5f * (Ty0 + By0);
            const float Mx1     = 0.5f * (Tx1 + Bx1), My1 = 0.5f * (Ty1 + By1);
            const float SegDx   = Mx1 - Mx0;
            const float SegDy   = My1 - My0;
            const float SpanLen = std::hypot(SegDx, SegDy) + 1.5f;
            const float RotAng  = std::atan2(SegDy, SegDx);
            const float Nx      = -std::sin(RotAng);
            const float Ny      =  std::cos(RotAng);
            const float Perp0   = std::fabs((Bx0 - Tx0) * Nx + (By0 - Ty0) * Ny);
            const float Perp1   = std::fabs((Bx1 - Tx1) * Nx + (By1 - Ty1) * Ny);
            const float BandH   = std::min(Perp0, Perp1) - 8.0f;
            const float RampFade= std::clamp((U1 - 0.8f) / 2.8f, 0.08f, 1.0f);

            PanelBoxParameters DotBand {};
            DotBand.CenterX          = 0.5f * (Mx0 + Mx1);
            DotBand.CenterY          = 0.5f * (My0 + My1);
            DotBand.WidthPx          = SpanLen;
            DotBand.HeightPx         = std::max(6.0f, BandH);
            DotBand.CornerRadiusPx   = 2.0f;
            DotBand.RotationRadians  = RotAng;
            DotBand.DotMatrixPitchPx = 4.5f;
            DotBand.PrimaryColor     = {
                0.42f * RampFade,
                0.28f * RampFade,
                0.16f * RampFade,
                0.90f * RampFade
            };
            DotBand.SecondaryColor   = DotBand.PrimaryColor;
            ModularGaugeComponents::AppendRoundedPanel(Buffer, DotBand);
        }

        if (RpmUnits > 4.0f)
        {
            const float HorizRightX = 434.0f + (RpmUnits - 4.0f) * 204.0f;
            const float HorizW      = std::max(2.0f, HorizRightX - 434.0f);
            PanelBoxParameters HorizDots {};
            HorizDots.CenterX          = 434.0f + 0.5f * HorizW;
            HorizDots.CenterY          = 102.0f;
            HorizDots.WidthPx          = HorizW;
            HorizDots.HeightPx         = 102.0f;
            HorizDots.CornerRadiusPx   = 1.5f;
            HorizDots.DotMatrixPitchPx = 4.5f;
            HorizDots.PrimaryColor     = { 0.44f, 0.30f, 0.17f, 0.95f };
            HorizDots.SecondaryColor   = HorizDots.PrimaryColor;
            ModularGaugeComponents::AppendRoundedPanel(Buffer, HorizDots);
        }
    }

    for (int Band = 0; Band < 7; ++Band)
    {
        const float BandStart = static_cast<float>(Band) + 0.035f;
        const float BandEnd   = static_cast<float>(Band + 1) - 0.035f;
        constexpr int SubSteps = 6;
        for (int Step = 0; Step < SubSteps; ++Step)
        {
            const float U0 = BandStart + (BandEnd - BandStart) * (static_cast<float>(Step) / static_cast<float>(SubSteps));
            const float U1 = BandStart + (BandEnd - BandStart) * (static_cast<float>(Step + 1) / static_cast<float>(SubSteps));
            float Tx0 = 0.0f, Ty0 = 0.0f, Bx0 = 0.0f, By0 = 0.0f;
            float Tx1 = 0.0f, Ty1 = 0.0f, Bx1 = 0.0f, By1 = 0.0f;
            EvaluateCurvedRibbonRails(U0, Tx0, Ty0, Bx0, By0);
            EvaluateCurvedRibbonRails(U1, Tx1, Ty1, Bx1, By1);

            const float MidU      = 0.5f * (U0 + U1);
            const bool  SegActive = (MidU <= RpmUnits);
            if (SegActive)
            {
                const float RailWarmth = std::clamp((MidU - 0.2f) / 2.8f, 0.26f, 1.0f);
                const RgbaColor ProgOrange {
                    OrangeRail.Red * RailWarmth,
                    OrangeRail.Green * RailWarmth,
                    OrangeRail.Blue * RailWarmth,
                    0.55f + 0.45f * RailWarmth
                };
                ModularGaugeComponents::AppendOrientedBar(Buffer, Tx0, Ty0, Tx1, Ty1, 1.6f + 1.1f * RailWarmth, ProgOrange, 1.0f, 2.5f * RailWarmth);
                ModularGaugeComponents::AppendOrientedBar(Buffer, Bx0, By0, Bx1, By1, 1.6f + 1.1f * RailWarmth, ProgOrange, 1.0f, 2.5f * RailWarmth);
            }
            else if (Band < 4)
            {
                ModularGaugeComponents::AppendOrientedBar(Buffer, Tx0, Ty0, Tx1, Ty1, 1.5f, DimRampRail, 0.6f);
                ModularGaugeComponents::AppendOrientedBar(Buffer, Bx0, By0, Bx1, By1, 1.5f, DimRampRail, 0.6f);
            }
        }

        const float DivU = static_cast<float>(Band + 1);
        if (DivU < 6.9f && DivU < RpmUnits - 0.04f)
        {
            float Dtx = 0.0f, Dty = 0.0f, Dbx = 0.0f, Dby = 0.0f;
            EvaluateCurvedRibbonRails(DivU, Dtx, Dty, Dbx, Dby);
            ModularGaugeComponents::AppendOrientedBar(Buffer, Dtx, Dty + 5.0f, Dbx, Dby - 5.0f, 2.2f, { 0.05f, 0.04f, 0.04f, 0.88f }, 0.5f);
        }
    }

    {
        float Ctx = 0.0f, Cty = 0.0f, Cbx = 0.0f, Cby = 0.0f;
        EvaluateCurvedRibbonRails(RpmUnits, Ctx, Cty, Cbx, Cby);
        const float BarMidX = 0.5f * (Ctx + Cbx);
        const float BarMidY = 0.5f * (Cty + Cby);
        const float BarLen  = std::hypot(Cbx - Ctx, Cby - Cty);
        const float BarAng  = std::atan2(Cby - Cty, Cbx - Ctx) - 0.5f * PiConst;

        PanelBoxParameters CursorGlare {};
        CursorGlare.CenterX         = BarMidX - 3.0f;
        CursorGlare.CenterY         = BarMidY;
        CursorGlare.WidthPx         = 26.0f;
        CursorGlare.HeightPx        = BarLen + 10.0f;
        CursorGlare.CornerRadiusPx  = 6.0f;
        CursorGlare.RotationRadians = BarAng;
        CursorGlare.HaloRadiusPx    = 20.0f;
        CursorGlare.PrimaryColor    = { 1.0f, 0.56f, 0.16f, 0.44f };
        CursorGlare.SecondaryColor  = CursorGlare.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(Buffer, CursorGlare);

        const float CapDx = -std::cos(BarAng) * 20.0f;
        const float CapDy = -std::sin(BarAng) * 20.0f;
        ModularGaugeComponents::AppendOrientedBar(Buffer, Ctx + CapDx, Cty + CapDy, Ctx + 4.0f, Cty, 3.2f, { 1.0f, 0.72f, 0.32f, 0.98f }, 1.0f, 6.0f);
        ModularGaugeComponents::AppendOrientedBar(Buffer, Cbx + CapDx, Cby + CapDy, Cbx + 4.0f, Cby, 3.2f, { 1.0f, 0.72f, 0.32f, 0.98f }, 1.0f, 6.0f);

        ModularGaugeComponents::AppendOrientedBar(Buffer, Ctx, Cty, Cbx, Cby, 11.5f, { 1.0f, 0.99f, 0.96f, 1.0f }, 1.6f, 11.0f);
    }

    for (int ScaleIdx = 1; ScaleIdx <= 7; ++ScaleIdx)
    {
        float Tx = 0.0f, Ty = 0.0f, Bx = 0.0f, By = 0.0f;
        EvaluateCurvedRibbonRails(static_cast<float>(ScaleIdx), Tx, Ty, Bx, By);
        char NumStr[4] = { static_cast<char>('0' + ScaleIdx), '\0' };
        const std::string ChiseledDigit = ConvertDigitsToChiseledCodes(NumStr);

        RgbaColor NumCol { 0.85f, 0.87f, 0.91f, 0.96f };
        if (ScaleIdx == 1)      NumCol = { 0.30f, 0.32f, 0.36f, 0.90f };
        else if (ScaleIdx == 2) NumCol = { 0.45f, 0.48f, 0.52f, 0.92f };
        else if (ScaleIdx == 3) NumCol = { 0.66f, 0.69f, 0.74f, 0.95f };
        else if (ScaleIdx == 7) NumCol = { 0.82f, 0.18f, 0.18f, 1.00f };

        const float OffsetX = (ScaleIdx <= 3) ? -8.0f : 0.0f;
        const float OffsetY = (ScaleIdx <= 2) ? 28.0f : 26.0f;
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, ChiseledDigit,
            Bx + OffsetX, By + OffsetY, (ScaleIdx <= 2) ? 22.0f : 25.0f,
            NumCol, TextHorizontalAlign::Center, 0.0f, 0.01f, 0.0f, {}, 1.04f);
    }

    PanelBoxParameters RpmBox {};
    RpmBox.CenterX           = 1146.0f;
    RpmBox.CenterY           = 102.0f;
    RpmBox.WidthPx           = 184.0f;
    RpmBox.HeightPx          = 108.0f;
    RpmBox.CornerRadiusPx    = 1.5f;
    RpmBox.BorderThicknessPx = 2.0f;
    RpmBox.DotMatrixPitchPx  = 4.4f;
    RpmBox.HaloRadiusPx      = Descriptor.RedlineAlertActive ? 14.0f : 0.0f;
    RpmBox.PrimaryColor      = Descriptor.RedlineAlertActive
        ? RgbaColor{ 0.78f, 0.14f, 0.16f, 0.98f }
        : RgbaColor{ 0.38f, 0.07f, 0.08f, 0.96f };
    RpmBox.SecondaryColor    = Descriptor.RedlineAlertActive
        ? RgbaColor{ 1.00f, 0.26f, 0.24f, 1.00f }
        : RgbaColor{ 0.66f, 0.13f, 0.14f, 0.98f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, RpmBox);

    const int RoundedRpm = std::max(0, static_cast<int>(std::lround(Descriptor.SmoothedRpm / 10.0f)) * 10);
    char RpmBoxText[16] {};
    std::snprintf(RpmBoxText, sizeof(RpmBoxText), "%d", RoundedRpm);
    const std::string ChiseledRpm = ConvertDigitsToChiseledCodes(RpmBoxText);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, ChiseledRpm,
        1224.0f, 84.0f, 36.0f, { 0.96f, 0.97f, 0.99f, 1.0f },
        TextHorizontalAlign::Right, 2.8f, -0.010f, 0.0f, {}, 1.02f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "RPM",
        1224.0f, 130.0f, 21.0f, { 0.88f, 0.90f, 0.94f, 0.96f },
        TextHorizontalAlign::Right, 2.0f, -0.010f, 0.0f, {}, 1.06f);
}

void ReusableClusterWidgets::AppendEllipticalProfileSelector(
    InstrumentPrimitiveBuffer&                 Buffer,
    const ProceduralTypefaceSheet&             Typeface,
    const EllipticalProfileSelectorDescriptor& Descriptor)
{
    const float DrumCx = Descriptor.CenterX;
    const float DrumCy = Descriptor.CenterY;
    const float DrumRx = Descriptor.RadiusX;
    const float DrumRy = Descriptor.RadiusY;
    const RgbaColor DrumWire { 0.45f, 0.47f, 0.52f, 0.88f };

    ModularGaugeComponents::AppendQuadraticBezier(
        Buffer, DrumCx, DrumCy - DrumRy, DrumCx - DrumRx, DrumCy - DrumRy, DrumCx - DrumRx, DrumCy, 1.25f, DrumWire, DrumWire);
    ModularGaugeComponents::AppendQuadraticBezier(
        Buffer, DrumCx - DrumRx, DrumCy, DrumCx - DrumRx, DrumCy + DrumRy, DrumCx, DrumCy + DrumRy, 1.25f, DrumWire, DrumWire);
    ModularGaugeComponents::AppendQuadraticBezier(
        Buffer, DrumCx, DrumCy - DrumRy, DrumCx + DrumRx, DrumCy - DrumRy, DrumCx + DrumRx, DrumCy, 1.25f, DrumWire, DrumWire);
    ModularGaugeComponents::AppendQuadraticBezier(
        Buffer, DrumCx + DrumRx, DrumCy, DrumCx + DrumRx, DrumCy + DrumRy, DrumCx, DrumCy + DrumRy, 1.25f, DrumWire, DrumWire);

    const char* UpperMode = "N";
    const char* MainMode  = "S";
    const char* LowerMode = "T";
    switch (Descriptor.DriveProfile)
    {
        case VehicleDriveProfile::Comfort: UpperMode = "D"; MainMode = "N"; LowerMode = "S"; break;
        case VehicleDriveProfile::Sport:   UpperMode = "N"; MainMode = "S"; LowerMode = "T"; break;
        case VehicleDriveProfile::Track:   UpperMode = "S"; MainMode = "T"; LowerMode = "D"; break;
        case VehicleDriveProfile::Drift:   UpperMode = "T"; MainMode = "D"; LowerMode = "N"; break;
        default: break;
    }

    ModularGaugeComponents::AppendOrientedBar(Buffer, DrumCx - 24.0f, DrumCy - 48.0f, DrumCx - 15.0f, DrumCy - 48.0f, 2.0f, DrumWire, 0.5f);
    ModularGaugeComponents::AppendOrientedBar(Buffer, DrumCx - 24.0f, DrumCy + 48.0f, DrumCx - 15.0f, DrumCy + 48.0f, 2.0f, DrumWire, 0.5f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, UpperMode, DrumCx + 2.0f, DrumCy - 48.0f, 22.0f,
        { 0.48f, 0.50f, 0.55f, 0.90f }, TextHorizontalAlign::Center, 0.0f, -0.01f, 0.0f, {}, 1.05f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, LowerMode, DrumCx + 2.0f, DrumCy + 48.0f, 22.0f,
        { 0.48f, 0.50f, 0.55f, 0.90f }, TextHorizontalAlign::Center, 0.0f, -0.01f, 0.0f, {}, 1.05f);

    PanelBoxParameters ActiveSlot {};
    ActiveSlot.CenterX           = DrumCx + 2.0f;
    ActiveSlot.CenterY           = DrumCy;
    ActiveSlot.WidthPx           = 66.0f;
    ActiveSlot.HeightPx          = 56.0f;
    ActiveSlot.CornerRadiusPx    = 11.0f;
    ActiveSlot.BorderThicknessPx = 2.2f;
    ActiveSlot.DotMatrixPitchPx  = 4.2f;
    ActiveSlot.ChamferCorners    = true;
    ActiveSlot.PrimaryColor      = { 0.42f, 0.20f, 0.07f, 0.96f };
    ActiveSlot.SecondaryColor    = { 0.82f, 0.42f, 0.16f, 0.98f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, ActiveSlot);

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, MainMode, DrumCx + 2.0f, DrumCy, 32.0f,
        { 0.98f, 0.99f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 0.0f, 0.03f, 0.0f, {}, 1.08f);
}

void ReusableClusterWidgets::AppendOctagonalGearGraphic(
    InstrumentPrimitiveBuffer& Buffer,
    int32_t                    ActiveGear,
    float                      CenterX,
    float                      CenterY,
    float                      HalfWidthPx,
    float                      HalfHeightPx,
    float                      StrokeWidthPx,
    const RgbaColor&           PrimaryTint)
{
    const float Ht  = 0.5f * StrokeWidthPx;
    const float Bev = StrokeWidthPx * 1.15f;
    const float L   = CenterX - HalfWidthPx + Ht;
    const float R   = CenterX + HalfWidthPx - Ht;
    const float T   = CenterY - HalfHeightPx + Ht;
    const float B   = CenterY + HalfHeightPx - Ht;
    const float M   = CenterY - 4.0f;

    auto Seg = [&](float X0, float Y0, float X1, float Y1)
    {
        const float Dx  = X1 - X0;
        const float Dy  = Y1 - Y0;
        const float Len = std::hypot(Dx, Dy);
        if (Len < 0.25f) return;
        const float Ux  = Dx / Len;
        const float Uy  = Dy / Len;
        const float Ext = StrokeWidthPx * 0.36f;
        ModularGaugeComponents::AppendOrientedBar(
            Buffer, X0 - Ux * Ext, Y0 - Uy * Ext, X1 + Ux * Ext, Y1 + Uy * Ext,
            StrokeWidthPx, PrimaryTint, 2.2f, 0.0f);
    };

    if (ActiveGear < 0)
    {
        Seg(L, B, L, T);
        Seg(L, T, R - Bev, T);
        Seg(R - Bev, T, R, T + Bev);
        Seg(R, T + Bev, R, M - Bev * 0.65f);
        Seg(R, M - Bev * 0.65f, R - Bev, M);
        Seg(R - Bev, M, L, M);
        Seg(CenterX + 4.0f, M, R, B);
        return;
    }
    if (ActiveGear == 0)
    {
        Seg(L, B, L, T);
        Seg(L, T, R, B);
        Seg(R, B, R, T);
        return;
    }

    switch (std::clamp(ActiveGear, 1, 8))
    {
        case 1:
            Seg(CenterX - HalfWidthPx * 0.38f, T + 2.0f, CenterX + 8.0f, T);
            Seg(CenterX + 8.0f, T, CenterX + 8.0f, B);
            Seg(L + 8.0f, B, R - 4.0f, B);
            break;
        case 2:
            Seg(L, T + Bev, L + Bev, T);
            Seg(L + Bev, T, R - Bev, T);
            Seg(R - Bev, T, R, T + Bev);
            Seg(R, T + Bev, R, M - 4.0f);
            Seg(R, M - 4.0f, L, B - Bev * 0.65f);
            Seg(L, B - Bev * 0.65f, L, B);
            Seg(L, B, R, B);
            break;
        case 3:
            Seg(L, T + Bev, L + Bev, T);
            Seg(L + Bev, T, R - Bev, T);
            Seg(R - Bev, T, R, T + Bev);
            Seg(R, T + Bev, R, M - Bev * 0.6f);
            Seg(R, M - Bev * 0.6f, R - Bev * 0.8f, M);
            Seg(CenterX - 14.0f, M, R - Bev * 0.8f, M);
            Seg(R - Bev * 0.8f, M, R, M + Bev * 0.6f);
            Seg(R, M + Bev * 0.6f, R, B - Bev);
            Seg(R, B - Bev, R - Bev, B);
            Seg(R - Bev, B, L + Bev, B);
            Seg(L + Bev, B, L, B - Bev);
            break;
        case 4:
            Seg(R - 14.0f, B, R - 14.0f, T);
            Seg(R - 14.0f, T, L, M + 22.0f);
            Seg(L, M + 22.0f, R + 6.0f, M + 22.0f);
            break;
        case 5:
            Seg(R - 2.0f, T, L, T);
            Seg(L, T, L, M);
            Seg(L, M, R - Bev, M);
            Seg(R - Bev, M, R, M + Bev);
            Seg(R, M + Bev, R, B - Bev);
            Seg(R, B - Bev, R - Bev, B);
            Seg(R - Bev, B, L + Bev, B);
            Seg(L + Bev, B, L, B - Bev * 0.85f);
            break;
        case 6:
            Seg(R - 6.0f, T + Bev * 0.8f, R - Bev, T);
            Seg(R - Bev, T, L + Bev, T);
            Seg(L + Bev, T, L, T + Bev);
            Seg(L, T + Bev, L, B - Bev);
            Seg(L, B - Bev, L + Bev, B);
            Seg(L + Bev, B, R - Bev, B);
            Seg(R - Bev, B, R, B - Bev);
            Seg(R, B - Bev, R, M + Bev);
            Seg(R, M + Bev, R - Bev, M);
            Seg(R - Bev, M, L, M);
            break;
        case 7:
            Seg(L, T + 14.0f, L, T);
            Seg(L, T, R, T);
            Seg(R, T, CenterX - 10.0f, B);
            break;
        default:
            Seg(L + Bev, T, R - Bev, T);
            Seg(R - Bev, T, R, T + Bev);
            Seg(R, T + Bev, R, M - Bev * 0.6f);
            Seg(R, M - Bev * 0.6f, R - Bev, M);
            Seg(R - Bev, M, L + Bev, M);
            Seg(L + Bev, M, L, M - Bev * 0.6f);
            Seg(L, M - Bev * 0.6f, L, T + Bev);
            Seg(L, T + Bev, L + Bev, T);
            Seg(R - Bev, M, R, M + Bev * 0.6f);
            Seg(R, M + Bev * 0.6f, R, B - Bev);
            Seg(R, B - Bev, R - Bev, B);
            Seg(R - Bev, B, L + Bev, B);
            Seg(L + Bev, B, L, B - Bev);
            Seg(L, B - Bev, L, M + Bev * 0.6f);
            Seg(L, M + Bev * 0.6f, L + Bev, M);
            break;
    }
}

void ReusableClusterWidgets::AppendOctagonalGearReadout(
    InstrumentPrimitiveBuffer&            Buffer,
    const ProceduralTypefaceSheet&        Typeface,
    const OctagonalGearReadoutDescriptor& Descriptor)
{
    const RgbaColor GuideTint { 0.78f, 0.81f, 0.86f, 0.94f };
    PanelBoxParameters LeftAnchor {};
    LeftAnchor.CenterX        = 394.0f;
    LeftAnchor.CenterY        = Descriptor.GuideLineY;
    LeftAnchor.WidthPx        = 5.5f;
    LeftAnchor.HeightPx       = 5.5f;
    LeftAnchor.CornerRadiusPx = 0.8f;
    LeftAnchor.PrimaryColor   = { 0.96f, 0.97f, 0.99f, 1.0f };
    LeftAnchor.SecondaryColor = LeftAnchor.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, LeftAnchor);

    ModularGaugeComponents::AppendSegmentedMeter(
        Buffer, 468.0f, Descriptor.GuideLineY, 134.0f, 2.2f, 24u, 1.0f, 3.2f, 0.8f, false, GuideTint, GuideTint);
    ModularGaugeComponents::AppendSegmentedMeter(
        Buffer, 822.0f, Descriptor.GuideLineY, 152.0f, 2.2f, 27u, 1.0f, 3.2f, 0.8f, false, GuideTint, GuideTint);

    PanelBoxParameters RightAnchor = LeftAnchor;
    RightAnchor.CenterX = 906.0f;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, RightAnchor);

    if (Typeface.QueryCustomTypefaceActive())
    {
        char GearText[8] {};
        FormatTransmissionGearLabel(Descriptor.ActiveGear, GearText);
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, GearText,
            Descriptor.CenterX, Descriptor.CenterY, 168.0f,
            { 0.99f, 0.99f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 0.0f, 0.02f, 0.0f, {}, 1.0f);
    }
    else
    {
        AppendOctagonalGearGraphic(
            Buffer, Descriptor.ActiveGear, Descriptor.CenterX, Descriptor.CenterY, 66.0f, 92.0f, 21.5f,
            { 0.99f, 0.99f, 1.0f, 1.0f });
    }

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "GEAR",
        Descriptor.CenterX, Descriptor.CaptionY, 24.0f, { 0.35f, 0.37f, 0.40f, 0.92f },
        TextHorizontalAlign::Center, 7.5f, -0.025f, 0.0f, {}, 1.18f);
}

void ReusableClusterWidgets::AppendLinearGearRow(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    int32_t                        ActiveGear,
    float                          OriginX,
    float                          CenterY,
    float                          StepPx)
{
    const char* PrndmLetters[5] = { "P", "R", "N", "D", "M" };
    const int ActiveTransIdx = (ActiveGear < 0) ? 1 : ((ActiveGear == 0) ? 2 : 4);
    for (int Idx = 0; Idx < 5; ++Idx)
    {
        const bool Selected = (Idx == ActiveTransIdx);
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, PrndmLetters[Idx],
            OriginX + static_cast<float>(Idx) * StepPx, CenterY,
            Selected ? 33.0f : 30.0f,
            Selected ? RgbaColor{ 0.99f, 0.99f, 1.0f, 1.0f } : RgbaColor{ 0.30f, 0.32f, 0.36f, 0.90f },
            TextHorizontalAlign::Center, 0.0f, Selected ? 0.035f : -0.02f, 0.0f, {}, 1.04f);
    }
}

void ReusableClusterWidgets::AppendHorologicalMedallion(
    InstrumentPrimitiveBuffer&            Buffer,
    const ProceduralTypefaceSheet&        Typeface,
    const HorologicalMedallionDescriptor& Descriptor)
{
    const float DialCx    = Descriptor.CenterX;
    const float DialCy    = Descriptor.CenterY;
    const float InnerR    = Descriptor.InnerRadiusPx;
    const float OuterR    = Descriptor.OuterRadiusPx;
    const float StartRad  = 142.0f * DegToRad;
    const float FullSweep = 256.0f * DegToRad;

    RadialArcParameters CaseBezel {};
    CaseBezel.CenterX          = DialCx;
    CaseBezel.CenterY          = DialCy;
    CaseBezel.InnerRadiusPx    = OuterR + 1.0f;
    CaseBezel.OuterRadiusPx    = OuterR + 5.5f;
    CaseBezel.StartAngleRad    = 156.0f * DegToRad;
    CaseBezel.SweepAngleRad    = 228.0f * DegToRad;
    CaseBezel.RoundCapsEnabled = true;
    CaseBezel.StartColor       = { 0.09f, 0.09f, 0.11f, 0.78f };
    CaseBezel.EndColor         = { 0.07f, 0.07f, 0.09f, 0.78f };
    ModularGaugeComponents::AppendRadialArc(Buffer, CaseBezel);

    RadialArcParameters UnlitMandala {};
    UnlitMandala.CenterX          = DialCx;
    UnlitMandala.CenterY          = DialCy;
    UnlitMandala.InnerRadiusPx    = InnerR;
    UnlitMandala.OuterRadiusPx    = OuterR;
    UnlitMandala.StartAngleRad    = StartRad;
    UnlitMandala.SweepAngleRad    = FullSweep;
    UnlitMandala.FiligreeMode     = 1.0f;
    UnlitMandala.RoundCapsEnabled = false;
    UnlitMandala.StartColor       = { 0.14f, 0.17f, 0.25f, 0.98f };
    UnlitMandala.EndColor         = { 0.20f, 0.24f, 0.35f, 0.98f };
    ModularGaugeComponents::AppendRadialArc(Buffer, UnlitMandala);

    const float SpeedSweep01 = Descriptor.SmoothedSpeedKph / 240.0f;
    const float RpmIdleSweep = (Descriptor.SmoothedSpeedKph < 4.0f)
        ? (Descriptor.SmoothedRpm / 8000.0f)
        : 0.0f;
    const float ActiveFrac  = std::clamp(std::max(SpeedSweep01, RpmIdleSweep), 0.0f, 1.0f);
    const float ActiveSweep = FullSweep * ActiveFrac;
    const float NeedleRad   = StartRad + ActiveSweep;

    if (ActiveFrac > 0.004f)
    {
        RadialArcParameters LitMandala {};
        LitMandala.CenterX          = DialCx;
        LitMandala.CenterY          = DialCy;
        LitMandala.InnerRadiusPx    = InnerR;
        LitMandala.OuterRadiusPx    = OuterR;
        LitMandala.StartAngleRad    = StartRad;
        LitMandala.SweepAngleRad    = ActiveSweep;
        LitMandala.FiligreeMode     = 2.0f;
        LitMandala.RoundCapsEnabled = false;
        LitMandala.StartColor       = { 0.66f, 0.52f, 0.35f, 1.0f };
        LitMandala.EndColor         = { 1.00f, 0.90f, 0.74f, 1.0f };
        ModularGaugeComponents::AppendRadialArc(Buffer, LitMandala);

        RadialArcParameters LitOuterRim {};
        LitOuterRim.CenterX          = DialCx;
        LitOuterRim.CenterY          = DialCy;
        LitOuterRim.InnerRadiusPx    = OuterR + 1.5f;
        LitOuterRim.OuterRadiusPx    = OuterR + 4.5f;
        LitOuterRim.StartAngleRad    = StartRad + 10.0f * DegToRad;
        LitOuterRim.SweepAngleRad    = std::max(0.02f, ActiveSweep - 10.0f * DegToRad);
        LitOuterRim.HaloRadiusPx     = 5.5f;
        LitOuterRim.RoundCapsEnabled = false;
        LitOuterRim.StartColor       = { 0.52f, 0.41f, 0.27f, 0.45f };
        LitOuterRim.EndColor         = { 1.00f, 0.99f, 0.96f, 1.00f };
        ModularGaugeComponents::AppendRadialArc(Buffer, LitOuterRim);
    }

    PanelBoxParameters VelvetCenter {};
    VelvetCenter.CenterX        = DialCx;
    VelvetCenter.CenterY        = DialCy;
    VelvetCenter.WidthPx        = InnerR * 2.0f + 2.0f;
    VelvetCenter.HeightPx       = InnerR * 2.0f + 2.0f;
    VelvetCenter.CornerRadiusPx = InnerR + 1.0f;
    VelvetCenter.Gradient       = BoxGradientDirection::RadialCenter;
    VelvetCenter.PrimaryColor   = { 0.035f, 0.030f, 0.032f, 1.0f };
    VelvetCenter.SecondaryColor = { 0.012f, 0.010f, 0.014f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, VelvetCenter);

    ModularGaugeComponents::AppendOrientedBar(
        Buffer,
        DialCx + std::cos(NeedleRad) * (InnerR - 16.0f),
        DialCy + std::sin(NeedleRad) * (InnerR - 16.0f),
        DialCx + std::cos(NeedleRad) * (OuterR + 4.2f),
        DialCy + std::sin(NeedleRad) * (OuterR + 4.2f),
        3.2f, { 1.00f, 0.99f, 0.96f, 1.0f }, 1.2f, 7.0f);

    char SpeedDigits[16] {};
    std::snprintf(SpeedDigits, sizeof(SpeedDigits), "%d", std::max(0, static_cast<int>(std::lround(Descriptor.SmoothedSpeedKph))));
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, SpeedDigits,
        DialCx, DialCy - 22.0f, 84.0f, { 0.94f, 0.88f, 0.78f, 0.98f },
        TextHorizontalAlign::Center, 7.5f, -0.175f, 0.08f, { 0.88f, 0.72f, 0.48f, 0.35f }, 0.93f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "km/h",
        DialCx, DialCy + 42.0f, 15.5f, { 0.52f, 0.44f, 0.34f, 0.92f },
        TextHorizontalAlign::Center, 2.8f, -0.075f, 0.0f, {}, 0.96f);

    const char* HorologicalGearLabels[3] = { "R", "N", "D" };
    char ActiveDriveBuf[8] {};
    if (Descriptor.ActiveGear > 0)
    {
        FormatTransmissionGearLabel(Descriptor.ActiveGear, ActiveDriveBuf);
        HorologicalGearLabels[2] = ActiveDriveBuf;
    }
    const int SelectedSlot = (Descriptor.ActiveGear < 0) ? 0 : ((Descriptor.ActiveGear == 0) ? 1 : 2);
    for (int Slot = 0; Slot < 3; ++Slot)
    {
        const bool Selected = (Slot == SelectedSlot);
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, HorologicalGearLabels[Slot],
            DialCx + static_cast<float>(Slot - 1) * 28.0f, DialCy + 76.0f,
            Selected ? 19.0f : 14.5f,
            Selected ? RgbaColor{ 0.98f, 0.90f, 0.74f, 1.0f } : RgbaColor{ 0.38f, 0.33f, 0.27f, 0.82f },
            TextHorizontalAlign::Center, 0.0f, Selected ? 0.02f : -0.02f, 0.0f, {}, 0.94f);
    }
}

void ReusableClusterWidgets::AppendNeonRadarDial(
    InstrumentPrimitiveBuffer&     Buffer,
    const NeonRadarDialDescriptor& Descriptor)
{
    const float Cx           = Descriptor.CenterX;
    const float DialCy       = Descriptor.CenterY;
    const float ActiveFrac01 = Descriptor.NormalizedSweep01;
    const bool  RedlineTail  = Descriptor.EnableRedlineSector;
    const float StartRad     = 140.0f * DegToRad;
    const float FullSweep    = 260.0f * DegToRad;
    const RgbaColor CobaltNeon  { 0.08f, 0.52f, 1.00f, 1.0f };
    const RgbaColor CrimsonNeon { 0.90f, 0.15f, 0.30f, 1.0f };

    PanelBoxParameters DialDisc {};
    DialDisc.CenterX           = Cx;
    DialDisc.CenterY           = DialCy;
    DialDisc.WidthPx           = 354.0f;
    DialDisc.HeightPx          = 354.0f;
    DialDisc.CornerRadiusPx    = 177.0f;
    DialDisc.BorderThicknessPx = 4.0f;
    DialDisc.Gradient          = BoxGradientDirection::RadialCenter;
    DialDisc.PrimaryColor      = { 0.055f, 0.088f, 0.132f, 0.98f };
    DialDisc.SecondaryColor    = { 0.12f, 0.17f, 0.24f, 0.92f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, DialDisc);

    if (ActiveFrac01 > 0.008f)
    {
        RadialArcParameters RadarFan {};
        RadarFan.CenterX          = Cx;
        RadarFan.CenterY          = DialCy;
        RadarFan.InnerRadiusPx    = 74.0f;
        RadarFan.OuterRadiusPx    = 162.0f;
        RadarFan.StartAngleRad    = StartRad;
        RadarFan.SweepAngleRad    = FullSweep * ActiveFrac01;
        RadarFan.RoundCapsEnabled = false;
        RadarFan.StartColor       = { 0.04f, 0.28f, 0.78f, 0.34f };
        RadarFan.EndColor         = (RedlineTail && ActiveFrac01 > 0.78f)
            ? RgbaColor{ 0.92f, 0.20f, 0.36f, 0.68f }
            : RgbaColor{ 0.14f, 0.84f, 1.00f, 0.68f };
        ModularGaugeComponents::AppendRadialArc(Buffer, RadarFan);
    }

    RadialArcParameters BlueNeon {};
    BlueNeon.CenterX          = Cx;
    BlueNeon.CenterY          = DialCy;
    BlueNeon.InnerRadiusPx    = 162.0f;
    BlueNeon.OuterRadiusPx    = 167.5f;
    BlueNeon.StartAngleRad    = StartRad;
    BlueNeon.SweepAngleRad    = RedlineTail ? (FullSweep * 0.73f) : FullSweep;
    BlueNeon.HaloRadiusPx     = 14.0f;
    BlueNeon.RoundCapsEnabled = false;
    BlueNeon.StartColor       = CobaltNeon;
    BlueNeon.EndColor         = { 0.14f, 0.66f, 1.00f, 1.0f };
    ModularGaugeComponents::AppendRadialArc(Buffer, BlueNeon);

    if (RedlineTail)
    {
        RadialArcParameters RedNeon = BlueNeon;
        RedNeon.StartAngleRad = StartRad + FullSweep * 0.73f;
        RedNeon.SweepAngleRad = FullSweep * 0.27f;
        RedNeon.StartColor    = { 0.62f, 0.22f, 0.58f, 1.0f };
        RedNeon.EndColor      = CrimsonNeon;
        ModularGaugeComponents::AppendRadialArc(Buffer, RedNeon);
    }

    if (ActiveFrac01 > 0.008f)
    {
        RadialArcParameters WhiteOuter {};
        WhiteOuter.CenterX          = Cx;
        WhiteOuter.CenterY          = DialCy;
        WhiteOuter.InnerRadiusPx    = 175.0f;
        WhiteOuter.OuterRadiusPx    = 177.8f;
        WhiteOuter.StartAngleRad    = StartRad;
        WhiteOuter.SweepAngleRad    = FullSweep * ActiveFrac01;
        WhiteOuter.HaloRadiusPx     = 3.5f;
        WhiteOuter.RoundCapsEnabled = false;
        WhiteOuter.StartColor       = { 0.88f, 0.96f, 1.00f, 0.92f };
        WhiteOuter.EndColor         = { 1.00f, 1.00f, 1.00f, 1.00f };
        ModularGaugeComponents::AppendRadialArc(Buffer, WhiteOuter);
    }

    PolarTickRingParameters Ticks {};
    Ticks.CenterX          = Cx;
    Ticks.CenterY          = DialCy;
    Ticks.MajorInnerRadius = 148.0f;
    Ticks.OuterRadius      = 160.5f;
    Ticks.StartAngleRad    = StartRad;
    Ticks.SweepAngleRad    = FullSweep;
    Ticks.TotalTickCount   = 46u;
    Ticks.MajorTickStride  = 5u;
    Ticks.MajorHalfWidthPx = 1.45f;
    Ticks.RedlineStartFrac = RedlineTail ? 0.74f : 1.0f;
    Ticks.NormalColor      = { 0.16f, 0.58f, 1.00f, 0.95f };
    Ticks.RedlineColor     = RedlineTail ? CrimsonNeon : Ticks.NormalColor;
    ModularGaugeComponents::AppendPolarTickRing(Buffer, Ticks);

    const float NeedleAngle = StartRad + FullSweep * ActiveFrac01;
    ModularGaugeComponents::AppendOrientedBar(
        Buffer,
        Cx + std::cos(NeedleAngle) * 73.0f, DialCy + std::sin(NeedleAngle) * 73.0f,
        Cx + std::cos(NeedleAngle) * 176.5f, DialCy + std::sin(NeedleAngle) * 176.5f,
        2.8f, { 0.95f, 0.99f, 1.00f, 1.0f }, 1.0f, 6.5f);

    PanelBoxParameters CenterBoss {};
    CenterBoss.CenterX           = Cx;
    CenterBoss.CenterY           = DialCy;
    CenterBoss.WidthPx           = 148.0f;
    CenterBoss.HeightPx          = 148.0f;
    CenterBoss.CornerRadiusPx    = 74.0f;
    CenterBoss.BorderThicknessPx = 6.0f;
    CenterBoss.PrimaryColor      = { 0.038f, 0.062f, 0.095f, 1.0f };
    CenterBoss.SecondaryColor    = { 0.068f, 0.105f, 0.155f, 0.96f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, CenterBoss);
}

void ReusableClusterWidgets::AppendCurvedGearArc(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          CenterX,
    float                          CenterY,
    int32_t                        ActiveGear)
{
    const RgbaColor CyanElectric { 0.16f, 0.88f, 1.00f, 1.0f };
    const char* PrndLabels[4] = { "P", "R", "N", "D" };
    const int ActivePrnd = (ActiveGear < 0) ? 1 : ((ActiveGear == 0) ? 2 : 3);
    for (int Slot = 0; Slot < 4; ++Slot)
    {
        const float SlotCenterDeg = 115.5f - static_cast<float>(Slot) * 17.0f;
        const float SlotStartRad  = (SlotCenterDeg - 7.0f) * DegToRad;
        const float SlotMidRad    = SlotCenterDeg * DegToRad;
        const bool  Selected      = (Slot == ActivePrnd);

        RadialArcParameters GSlot {};
        GSlot.CenterX          = CenterX;
        GSlot.CenterY          = CenterY;
        GSlot.InnerRadiusPx    = 148.0f;
        GSlot.OuterRadiusPx    = 155.5f;
        GSlot.StartAngleRad    = SlotStartRad;
        GSlot.SweepAngleRad    = 14.0f * DegToRad;
        GSlot.HaloRadiusPx     = Selected ? 5.0f : 0.0f;
        GSlot.RoundCapsEnabled = false;
        GSlot.StartColor       = Selected ? CyanElectric : RgbaColor{ 0.14f, 0.22f, 0.30f, 0.88f };
        GSlot.EndColor         = GSlot.StartColor;
        ModularGaugeComponents::AppendRadialArc(Buffer, GSlot);

        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, PrndLabels[Slot],
            CenterX + std::cos(SlotMidRad) * 133.0f, CenterY + std::sin(SlotMidRad) * 133.0f, 12.5f,
            Selected ? CyanElectric : RgbaColor{ 0.28f, 0.36f, 0.46f, 0.88f },
            TextHorizontalAlign::Center, 0.0f, Selected ? 0.025f : 0.0f, 0.0f, {}, 0.88f);
    }
}

void ReusableClusterWidgets::AppendDirectionalHeaderStrip(
    InstrumentPrimitiveBuffer&              Buffer,
    const ProceduralTypefaceSheet&          Typeface,
    const DirectionalHeaderStripDescriptor& Descriptor)
{
    const RgbaColor TurnLit  { 0.14f, 0.92f, 0.52f, 1.0f };
    const RgbaColor TurnIdle { 0.16f, 0.30f, 0.30f, 0.78f };

    ModularGaugeComponents::AppendOrientedBar(
        Buffer, Descriptor.CenterX - 216.0f, Descriptor.CenterY, Descriptor.CenterX - 203.0f, Descriptor.CenterY,
        6.0f, Descriptor.LeftTurnLit ? TurnLit : TurnIdle, 1.0f);
    ModularGaugeComponents::AppendChevronSignal(
        Buffer, Descriptor.CenterX - 219.0f, Descriptor.CenterY, 7.5f, 2.4f, 4.8f, PiConst,
        Descriptor.LeftTurnLit ? 5.0f : 0.0f, Descriptor.LeftTurnLit ? TurnLit : TurnIdle);

    ModularGaugeComponents::AppendOrientedBar(
        Buffer, Descriptor.CenterX + 203.0f, Descriptor.CenterY, Descriptor.CenterX + 216.0f, Descriptor.CenterY,
        2.0f, Descriptor.RightTurnLit ? TurnLit : TurnIdle, 0.8f);
    ModularGaugeComponents::AppendChevronSignal(
        Buffer, Descriptor.CenterX + 219.0f, Descriptor.CenterY, 7.5f, 1.8f, 4.8f, 0.0f,
        Descriptor.RightTurnLit ? 5.0f : 0.0f, Descriptor.RightTurnLit ? TurnLit : TurnIdle);

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, Descriptor.StatusHeadline,
        Descriptor.CenterX, Descriptor.CenterY, 13.0f, { 0.58f, 0.68f, 0.78f, 0.94f },
        TextHorizontalAlign::Center, 0.9f, -0.008f, 0.0f, {}, 0.92f);
    ModularGaugeComponents::AppendQuadraticBezier(
        Buffer, Descriptor.CenterX + 56.0f, Descriptor.CenterY + 3.0f, Descriptor.CenterX + 63.0f, Descriptor.CenterY - 7.0f, Descriptor.CenterX + 71.0f, Descriptor.CenterY + 3.0f,
        1.1f, { 0.58f, 0.68f, 0.78f, 0.9f }, { 0.58f, 0.68f, 0.78f, 0.9f });
    ModularGaugeComponents::AppendOrientedBar(
        Buffer, Descriptor.CenterX + 56.0f, Descriptor.CenterY + 3.5f, Descriptor.CenterX + 71.0f, Descriptor.CenterY + 3.5f,
        1.4f, { 0.58f, 0.68f, 0.78f, 0.9f }, 0.5f);
}

void ReusableClusterWidgets::AppendIsoTelltaleStrip(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          OriginX,
    float                          CenterY,
    float                          StepPx)
{
    struct ClusterLampSpec
    {
        uint8_t   PictogramCode;
        float     SubVariant;
        RgbaColor LampTint;
        float     GlareIntensity;
    };
    const ClusterLampSpec Lamps[8] = {
        {  0u, 2.0f, { 0.98f, 0.24f, 0.20f, 0.92f }, 0.62f },
        {  3u, 0.0f, { 0.98f, 0.24f, 0.20f, 0.88f }, 0.52f },
        {  5u, 0.0f, { 1.00f, 0.64f, 0.12f, 0.92f }, 0.58f },
        {  6u, 0.0f, { 0.98f, 0.24f, 0.20f, 0.96f }, 0.85f },
        {  0u, 0.0f, { 1.00f, 0.64f, 0.12f, 0.96f }, 0.85f },
        { 11u, 1.0f, { 1.00f, 0.64f, 0.12f, 0.90f }, 0.58f },
        { 22u, 0.0f, { 0.18f, 0.88f, 0.34f, 0.96f }, 0.78f },
        { 14u, 0.0f, { 0.20f, 0.62f, 1.00f, 0.96f }, 0.78f },
    };
    for (int TIdx = 0; TIdx < 8; ++TIdx)
    {
        const float Tx = OriginX + static_cast<float>(TIdx) * StepPx;
        ModularGaugeComponents::AppendComplicationMotif(
            Buffer, 28u, Tx, CenterY, 32.0f, 32.0f,
            Lamps[TIdx].LampTint, Lamps[TIdx].LampTint, 0.0f, Lamps[TIdx].GlareIntensity,
            static_cast<float>(Lamps[TIdx].PictogramCode), Lamps[TIdx].SubVariant);
        if (TIdx == 4)
        {
            ModularGaugeComponents::AppendCharacterRun(
                Buffer, Typeface, "ABS", Tx, CenterY + 0.5f, 6.2f, Lamps[TIdx].LampTint, TextHorizontalAlign::Center, 0.4f);
        }
    }
}

void ReusableClusterWidgets::AppendOilTemperatureIcon(
    InstrumentPrimitiveBuffer& Buffer,
    float                      CenterX,
    float                      CenterY,
    float                      ExtentPx,
    const RgbaColor&           ForegroundTint)
{
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 28u, CenterX, CenterY + 4.5f, ExtentPx, ExtentPx,
        ForegroundTint, ForegroundTint, 0.0f, 0.15f, 5.0f, 0.0f);

    // Crisp vertical thermometer stem rising cleanly above the oil can body
    const float StemX = CenterX - 3.0f;
    ModularGaugeComponents::AppendOrientedBar(
        Buffer, StemX, CenterY - 14.5f, StemX, CenterY - 2.0f, 2.1f, ForegroundTint, 0.9f, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(
        Buffer, StemX, CenterY - 12.2f, StemX + 4.4f, CenterY - 12.2f, 1.4f, ForegroundTint, 0.5f, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(
        Buffer, StemX, CenterY - 8.5f, StemX + 4.0f, CenterY - 8.5f, 1.4f, ForegroundTint, 0.5f, 0.0f);
}

void ReusableClusterWidgets::AppendConcentricWingGauge(
    InstrumentPrimitiveBuffer&           Buffer,
    const ProceduralTypefaceSheet&       Typeface,
    const ConcentricWingGaugeDescriptor& Descriptor)
{
    const float StartRad     = Descriptor.BottomAngleDeg * DegToRad;
    const float FullSweepRad = Descriptor.SweepAngleDeg * DegToRad;
    const float Fill01       = std::clamp(Descriptor.FillFraction01, 0.0f, 1.0f);
    const float WarnSplit    = Descriptor.HighWarningZoneEnabled ? 0.76f : 1.0f;

    // 1. Subtle ultra-dark recessed slot + crisp thin outer perimeter curve (pure black unfilled interior, crimson top warning)
    RadialArcParameters SubtleSlot {};
    SubtleSlot.CenterX       = Descriptor.CenterX;
    SubtleSlot.CenterY       = Descriptor.CenterY;
    SubtleSlot.InnerRadiusPx = Descriptor.InnerRadiusPx;
    SubtleSlot.OuterRadiusPx = Descriptor.OuterRadiusPx;
    SubtleSlot.StartAngleRad = StartRad;
    SubtleSlot.SweepAngleRad = FullSweepRad;
    SubtleSlot.StartColor    = { 0.05f, 0.055f, 0.065f, 0.85f };
    SubtleSlot.EndColor      = SubtleSlot.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, SubtleSlot);

    RadialArcParameters OuterHairline {};
    OuterHairline.CenterX       = Descriptor.CenterX;
    OuterHairline.CenterY       = Descriptor.CenterY;
    OuterHairline.InnerRadiusPx = Descriptor.OuterRadiusPx - 1.6f;
    OuterHairline.OuterRadiusPx = Descriptor.OuterRadiusPx;
    OuterHairline.StartAngleRad = StartRad;
    OuterHairline.SweepAngleRad = FullSweepRad * WarnSplit;
    OuterHairline.StartColor    = { 0.44f, 0.47f, 0.52f, 0.88f };
    OuterHairline.EndColor      = OuterHairline.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, OuterHairline);

    if (Descriptor.HighWarningZoneEnabled)
    {
        RadialArcParameters RedOuterHairline {};
        RedOuterHairline.CenterX       = Descriptor.CenterX;
        RedOuterHairline.CenterY       = Descriptor.CenterY;
        RedOuterHairline.InnerRadiusPx = Descriptor.OuterRadiusPx - 1.8f;
        RedOuterHairline.OuterRadiusPx = Descriptor.OuterRadiusPx;
        RedOuterHairline.StartAngleRad = StartRad + FullSweepRad * WarnSplit;
        RedOuterHairline.SweepAngleRad = FullSweepRad * (1.0f - WarnSplit);
        RedOuterHairline.HaloRadiusPx  = 1.5f;
        RedOuterHairline.StartColor    = { 0.82f, 0.10f, 0.14f, 0.95f };
        RedOuterHairline.EndColor      = { 0.98f, 0.14f, 0.18f, 1.00f };
        ModularGaugeComponents::AppendRadialArc(Buffer, RedOuterHairline);
    }

    // 2. Smooth brushed silver-white live fill bar sweeping upward from bottom (0.0 -> Fill01)
    if (Fill01 > 0.008f)
    {
        const bool HotAlert = (Descriptor.HighWarningZoneEnabled && Fill01 > 0.80f);
        RadialArcParameters FillArc {};
        FillArc.CenterX       = Descriptor.CenterX;
        FillArc.CenterY       = Descriptor.CenterY;
        FillArc.InnerRadiusPx = Descriptor.InnerRadiusPx;
        FillArc.OuterRadiusPx = Descriptor.OuterRadiusPx - 0.6f;
        FillArc.StartAngleRad = StartRad;
        FillArc.SweepAngleRad = FullSweepRad * Fill01;
        FillArc.HaloRadiusPx  = 1.2f;
        if (Descriptor.LowWarningActive)
        {
            FillArc.StartColor = { 0.94f, 0.24f, 0.18f, 0.98f };
            FillArc.EndColor   = { 1.00f, 0.38f, 0.22f, 1.00f };
        }
        else if (HotAlert)
        {
            FillArc.StartColor = { 0.82f, 0.85f, 0.90f, 0.98f };
            FillArc.EndColor   = { 0.98f, 0.16f, 0.20f, 1.00f };
        }
        else
        {
            FillArc.StartColor = { 0.68f, 0.71f, 0.76f, 0.98f };
            FillArc.EndColor   = { 0.90f, 0.92f, 0.95f, 1.00f };
        }
        ModularGaugeComponents::AppendRadialArc(Buffer, FillArc);
    }

    // Crisp radial end-caps at 0.0 and 1.0 bridging InnerRadiusPx..OuterRadiusPx
    for (int EndIdx = 0; EndIdx < 2; ++EndIdx)
    {
        const float EndFrac = static_cast<float>(EndIdx);
        const float EndAng  = StartRad + FullSweepRad * EndFrac;
        const bool  EndRed  = (EndIdx == 1 && Descriptor.HighWarningZoneEnabled);
        ModularGaugeComponents::AppendOrientedBar(
            Buffer,
            Descriptor.CenterX + std::cos(EndAng) * (Descriptor.InnerRadiusPx - 5.5f),
            Descriptor.CenterY + std::sin(EndAng) * (Descriptor.InnerRadiusPx - 5.5f),
            Descriptor.CenterX + std::cos(EndAng) * Descriptor.OuterRadiusPx,
            Descriptor.CenterY + std::sin(EndAng) * Descriptor.OuterRadiusPx,
            1.5f,
            EndRed ? RgbaColor{ 0.92f, 0.16f, 0.20f, 0.96f } : RgbaColor{ 0.78f, 0.81f, 0.86f, 0.92f },
            0.5f, 0.0f);
    }

    // 3. Inward radial tick marks & numeric scale annotations
    if (Descriptor.ScaleMarks != nullptr)
    {
        for (uint32_t Idx = 0u; Idx < Descriptor.ScaleMarkCount; ++Idx)
        {
            const WingScaleMark& Mark = Descriptor.ScaleMarks[Idx];
            const float          Ang  = StartRad + FullSweepRad * Mark.Fraction01;
            const float          CosA = std::cos(Ang);
            const float          SinA = std::sin(Ang);
            const bool           RedM = Descriptor.HighWarningZoneEnabled && (Mark.Fraction01 >= 0.80f);

            const float TickIn  = Descriptor.InnerRadiusPx - 6.8f;
            const float TickOut = Descriptor.InnerRadiusPx - 0.5f;
            const RgbaColor TickCol = RedM
                ? RgbaColor{ 0.92f, 0.18f, 0.22f, 0.96f }
                : RgbaColor{ 0.76f, 0.80f, 0.86f, 0.92f };
            ModularGaugeComponents::AppendOrientedBar(
                Buffer,
                Descriptor.CenterX + CosA * TickIn,  Descriptor.CenterY + SinA * TickIn,
                Descriptor.CenterX + CosA * TickOut, Descriptor.CenterY + SinA * TickOut,
                1.4f, TickCol, 0.5f, 0.0f);

            if (Mark.LabelText != nullptr && Mark.LabelText[0] != '\0')
            {
                const float LblR = Descriptor.InnerRadiusPx - 11.5f;
                const float Lx   = Descriptor.CenterX + CosA * LblR;
                const float Ly   = Descriptor.CenterY + SinA * LblR;
                ModularGaugeComponents::AppendCharacterRun(
                    Buffer, Typeface, Mark.LabelText, Lx, Ly, 12.2f,
                    { 0.91f, 0.93f, 0.97f, 0.96f },
                    Descriptor.LeftSideWing ? TextHorizontalAlign::Left : TextHorizontalAlign::Right,
                    0.5f, 0.008f, 0.0f, {}, 0.88f);
            }
        }
    }
}

void ReusableClusterWidgets::AppendBrushedCentralTachometer(
    InstrumentPrimitiveBuffer&                Buffer,
    const ProceduralTypefaceSheet&            Typeface,
    const BrushedCentralTachometerDescriptor& Descriptor)
{
    const float Cx = Descriptor.CenterX;
    const float Cy = Descriptor.CenterY;

    // 1. Outer dark graphite binnacle housing ring (R = 220 px)
    PanelBoxParameters OuterHousing {};
    OuterHousing.CenterX           = Cx;
    OuterHousing.CenterY           = Cy;
    OuterHousing.WidthPx           = 440.0f;
    OuterHousing.HeightPx          = 440.0f;
    OuterHousing.CornerRadiusPx    = 220.0f;
    OuterHousing.BorderThicknessPx = 1.8f;
    OuterHousing.Gradient          = BoxGradientDirection::VerticalLinear;
    OuterHousing.PrimaryColor      = { 0.10f, 0.105f, 0.115f, 1.0f };
    OuterHousing.SecondaryColor    = { 0.03f, 0.032f, 0.038f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, OuterHousing);

    // 2. Sculpted 3D dark anodized gunmetal-titanium bezel collar (R = 190..216 px)
    PanelBoxParameters TitaniumBezel {};
    TitaniumBezel.CenterX           = Cx;
    TitaniumBezel.CenterY           = Cy;
    TitaniumBezel.WidthPx           = 432.0f;
    TitaniumBezel.HeightPx          = 432.0f;
    TitaniumBezel.CornerRadiusPx    = 216.0f;
    TitaniumBezel.BorderThicknessPx = 1.5f;
    TitaniumBezel.Gradient          = BoxGradientDirection::VerticalLinear;
    TitaniumBezel.PrimaryColor      = { 0.30f, 0.31f, 0.33f, 1.0f };
    TitaniumBezel.SecondaryColor    = { 0.10f, 0.105f, 0.12f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, TitaniumBezel);

    // Concentric lathe-turned metallic highlight & bevel steps on the bezel
    RadialArcParameters SpecularRidge {};
    SpecularRidge.CenterX       = Cx;
    SpecularRidge.CenterY       = Cy;
    SpecularRidge.InnerRadiusPx = 213.2f;
    SpecularRidge.OuterRadiusPx = 215.0f;
    SpecularRidge.StartAngleRad = 205.0f * DegToRad;
    SpecularRidge.SweepAngleRad = 130.0f * DegToRad;
    SpecularRidge.StartColor    = { 0.54f, 0.56f, 0.60f, 0.48f };
    SpecularRidge.EndColor      = SpecularRidge.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, SpecularRidge);

    RadialArcParameters MidTurnBand {};
    MidTurnBand.CenterX       = Cx;
    MidTurnBand.CenterY       = Cy;
    MidTurnBand.InnerRadiusPx = 201.0f;
    MidTurnBand.OuterRadiusPx = 205.5f;
    MidTurnBand.StartAngleRad = 0.0f;
    MidTurnBand.SweepAngleRad = 2.0f * PiConst;
    MidTurnBand.StartColor    = { 0.18f, 0.19f, 0.21f, 0.44f };
    MidTurnBand.EndColor      = MidTurnBand.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, MidTurnBand);

    const float SeamAnglesDeg[4] = { 52.0f, 128.0f, 214.0f, 326.0f };
    for (int SIdx = 0; SIdx < 4; ++SIdx)
    {
        const float Sa = SeamAnglesDeg[SIdx] * DegToRad;
        ModularGaugeComponents::AppendOrientedBar(
            Buffer,
            Cx + std::cos(Sa) * 191.0f, Cy + std::sin(Sa) * 191.0f,
            Cx + std::cos(Sa) * 216.0f, Cy + std::sin(Sa) * 216.0f,
            1.2f, { 0.06f, 0.07f, 0.09f, 0.78f }, 0.4f, 0.0f);
    }

    // 3. 11 Glowing Bezel Index Pips (0..9 ice-white, 10 crimson-red) directly on the brushed bezel
    for (int K = 0; K <= 10; ++K)
    {
        const float Ang    = (90.0f + static_cast<float>(K) * 30.0f) * DegToRad;
        const float CosA   = std::cos(Ang);
        const float SinA   = std::sin(Ang);
        const bool  RedPip = (K == 10);
        const RgbaColor PipCol = RedPip
            ? RgbaColor{ 1.00f, 0.15f, 0.19f, 1.00f }
            : RgbaColor{ 0.96f, 0.98f, 1.00f, 1.00f };
        ModularGaugeComponents::AppendOrientedBar(
            Buffer,
            Cx + CosA * 197.5f, Cy + SinA * 197.5f,
            Cx + CosA * 208.5f, Cy + SinA * 208.5f,
            RedPip ? 3.5f : 3.2f, PipCol, 1.0f, RedPip ? 6.5f : 5.2f);
    }

    // 4. Deep obsidian inner dial bowl (R = 190 px)
    PanelBoxParameters DialBowl {};
    DialBowl.CenterX           = Cx;
    DialBowl.CenterY           = Cy;
    DialBowl.WidthPx           = 380.0f;
    DialBowl.HeightPx          = 380.0f;
    DialBowl.CornerRadiusPx    = 190.0f;
    DialBowl.BorderThicknessPx = 2.2f;
    DialBowl.Gradient          = BoxGradientDirection::RadialCenter;
    DialBowl.PrimaryColor      = { 0.018f, 0.022f, 0.028f, 1.0f };
    DialBowl.SecondaryColor    = { 0.068f, 0.074f, 0.088f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, DialBowl);

    RadialArcParameters TopCrystalSheen {};
    TopCrystalSheen.CenterX       = Cx;
    TopCrystalSheen.CenterY       = Cy;
    TopCrystalSheen.InnerRadiusPx = 148.0f;
    TopCrystalSheen.OuterRadiusPx = 186.0f;
    TopCrystalSheen.StartAngleRad = 218.0f * DegToRad;
    TopCrystalSheen.SweepAngleRad = 104.0f * DegToRad;
    TopCrystalSheen.StartColor    = { 0.28f, 0.31f, 0.36f, 0.08f };
    TopCrystalSheen.EndColor      = { 0.18f, 0.20f, 0.24f, 0.04f };
    ModularGaugeComponents::AppendRadialArc(Buffer, TopCrystalSheen);

    // 5. Redline crimson glow wash (8.7..10) & solid outer crimson redline band (9..10)
    RadialArcParameters RedlineWash {};
    RedlineWash.CenterX       = Cx;
    RedlineWash.CenterY       = Cy;
    RedlineWash.InnerRadiusPx = 132.0f;
    RedlineWash.OuterRadiusPx = 186.0f;
    RedlineWash.StartAngleRad = 350.0f * DegToRad;
    RedlineWash.SweepAngleRad = 40.0f * DegToRad;
    RedlineWash.StartColor    = { 0.44f, 0.02f, 0.04f, 0.26f };
    RedlineWash.EndColor      = { 0.78f, 0.05f, 0.08f, 0.56f };
    ModularGaugeComponents::AppendRadialArc(Buffer, RedlineWash);

    RadialArcParameters RedlineBand {};
    RedlineBand.CenterX       = Cx;
    RedlineBand.CenterY       = Cy;
    RedlineBand.InnerRadiusPx = 176.5f;
    RedlineBand.OuterRadiusPx = 186.5f;
    RedlineBand.StartAngleRad = 360.0f * DegToRad;
    RedlineBand.SweepAngleRad = 30.0f * DegToRad;
    RedlineBand.HaloRadiusPx  = 3.5f;
    RedlineBand.StartColor    = { 0.94f, 0.09f, 0.13f, 0.98f };
    RedlineBand.EndColor      = { 1.00f, 0.14f, 0.18f, 1.00f };
    ModularGaugeComponents::AppendRadialArc(Buffer, RedlineBand);

    // 6. Precision 0..10 x1000 RPM tick ring (90°..390°, 50 intervals = 200 RPM minor, 1000 RPM major)
    PolarTickRingParameters TachTicks {};
    TachTicks.CenterX              = Cx;
    TachTicks.CenterY              = Cy;
    TachTicks.MajorInnerRadius     = 172.0f;
    TachTicks.OuterRadius          = 186.5f;
    TachTicks.StartAngleRad        = 90.0f * DegToRad;
    TachTicks.SweepAngleRad        = 300.0f * DegToRad;
    TachTicks.TotalTickCount       = 51u;
    TachTicks.MajorTickStride      = 5u;
    TachTicks.MajorHalfWidthPx = 1.65f;
    TachTicks.RedlineStartFrac = 0.895f;
    TachTicks.NormalColor      = { 0.95f, 0.97f, 1.00f, 0.96f };
    TachTicks.RedlineColor         = { 1.00f, 0.28f, 0.30f, 1.00f };
    ModularGaugeComponents::AppendPolarTickRing(Buffer, TachTicks);

    // Subtle inward 500-RPM half-step metallic ticks
    for (int K = 0; K < 10; ++K)
    {
        const float HalfAng = (105.0f + static_cast<float>(K) * 30.0f) * DegToRad;
        ModularGaugeComponents::AppendOrientedBar(
            Buffer,
            Cx + std::cos(HalfAng) * 158.0f, Cy + std::sin(HalfAng) * 158.0f,
            Cx + std::cos(HalfAng) * 167.0f, Cy + std::sin(HalfAng) * 167.0f,
            1.15f, { 0.50f, 0.54f, 0.60f, 0.68f }, 0.4f, 0.0f);
    }

    // 7. Bold 0..10 Tachometer Numerals & x1000 RPM inscription
    for (int K = 0; K <= 10; ++K)
    {
        const float Ang  = (90.0f + static_cast<float>(K) * 30.0f) * DegToRad;
        const float NumR = (K == 10) ? 142.0f : 150.5f;
        char NumBuf[8] {};
        std::snprintf(NumBuf, sizeof(NumBuf), "%d", K);
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, NumBuf,
            Cx + std::cos(Ang) * NumR, Cy + std::sin(Ang) * NumR,
            23.0f, { 0.97f, 0.98f, 1.00f, 1.0f },
            TextHorizontalAlign::Center, 0.0f, 0.020f, 0.0f, {}, 0.90f);
    }

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "x1000", Cx + 18.0f, Cy + 127.0f, 10.4f,
        { 0.88f, 0.91f, 0.96f, 0.94f }, TextHorizontalAlign::Left, 0.5f, 0.01f, 0.0f, {}, 0.88f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "RPM", Cx + 19.0f, Cy + 140.0f, 10.4f,
        { 0.88f, 0.91f, 0.96f, 0.94f }, TextHorizontalAlign::Left, 0.8f, 0.01f, 0.0f, {}, 0.88f);

    // 8. Illuminated Electric-Blue-Halo / White-Core Sword Needle (pivoting 90°..390° across 0..10,000 RPM)
    const float Rpm01     = std::clamp(Descriptor.SmoothedRpm / 10000.0f, 0.0f, 1.0f);
    const float NeedleRad = (90.0f + Rpm01 * 300.0f) * DegToRad;
    const float Ncos      = std::cos(NeedleRad);
    const float Nsin      = std::sin(NeedleRad);
    const bool  RedNeedle = (Descriptor.SmoothedRpm >= 9000.0f);

    const RgbaColor GlowTint = RedNeedle
        ? RgbaColor{ 1.00f, 0.18f, 0.22f, 0.88f }
        : RgbaColor{ 0.18f, 0.52f, 1.00f, 0.88f };
    ModularGaugeComponents::AppendOrientedBar(
        Buffer,
        Cx + Ncos * 30.0f,  Cy + Nsin * 30.0f,
        Cx + Ncos * 184.0f, Cy + Nsin * 184.0f,
        5.4f, GlowTint, 2.5f, 9.5f);
    ModularGaugeComponents::AppendOrientedBar(
        Buffer,
        Cx + Ncos * 28.0f,  Cy + Nsin * 28.0f,
        Cx + Ncos * 185.0f, Cy + Nsin * 185.0f,
        2.6f, { 0.98f, 0.99f, 1.00f, 1.0f }, 1.2f, 1.8f);

    // 9. Center Digital Speed (MPH), Divider, Gear Trio (R N 1), and TRIP A / miles
    PanelBoxParameters SpeedReadabilityMask {};
    SpeedReadabilityMask.CenterX        = Cx;
    SpeedReadabilityMask.CenterY        = Cy - 58.0f;
    SpeedReadabilityMask.WidthPx        = 92.0f;
    SpeedReadabilityMask.HeightPx       = 68.0f;
    SpeedReadabilityMask.CornerRadiusPx = 34.0f;
    SpeedReadabilityMask.Gradient       = BoxGradientDirection::RadialCenter;
    SpeedReadabilityMask.PrimaryColor   = { 0.018f, 0.022f, 0.028f, 0.78f };
    SpeedReadabilityMask.SecondaryColor = { 0.018f, 0.022f, 0.028f, 0.0f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, SpeedReadabilityMask);

    const int SpeedMph = std::max(0, static_cast<int>(std::lround(Descriptor.SmoothedSpeedKph * 0.621371f)));
    char SpeedBuf[12] {};
    std::snprintf(SpeedBuf, sizeof(SpeedBuf), "%d", SpeedMph);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, SpeedBuf, Cx, Cy - 76.0f, 45.0f,
        { 0.96f, 0.98f, 1.00f, 1.0f }, TextHorizontalAlign::Center, 1.2f, 0.012f, 0.0f, {}, 0.92f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "MPH", Cx, Cy - 42.0f, 11.8f,
        { 0.84f, 0.87f, 0.92f, 0.95f }, TextHorizontalAlign::Center, 1.6f, 0.0f, 0.0f, {}, 0.88f);

    ModularGaugeComponents::AppendOrientedBar(
        Buffer, Cx - 62.0f, Cy - 28.0f, Cx + 62.0f, Cy - 28.0f,
        1.2f, { 0.54f, 0.58f, 0.64f, 0.85f }, 0.5f, 0.0f);

    char PrevGear[8] {};
    char CurGear[8]  {};
    char NextGear[8] {};
    FormatTransmissionGearLabel(std::clamp(Descriptor.ActiveGear - 1, -1, 8), PrevGear);
    FormatTransmissionGearLabel(Descriptor.ActiveGear, CurGear);
    FormatTransmissionGearLabel(std::clamp(Descriptor.ActiveGear + 1, -1, 8), NextGear);

    if (Descriptor.ActiveGear > -1)
    {
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, PrevGear, Cx - 35.0f, Cy + 8.0f, 18.5f,
            { 0.28f, 0.31f, 0.36f, 0.82f }, TextHorizontalAlign::Center, 0.0f, 0.0f, 0.0f, {}, 0.86f);
    }
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, CurGear, Cx, Cy + 6.0f, 43.0f,
        { 0.98f, 0.99f, 1.00f, 1.0f }, TextHorizontalAlign::Center, 0.0f, 0.028f, 0.0f, {}, 0.92f);
    if (Descriptor.ActiveGear < 8)
    {
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, NextGear, Cx + 35.0f, Cy + 8.0f, 18.5f,
            { 0.28f, 0.31f, 0.36f, 0.82f }, TextHorizontalAlign::Center, 0.0f, 0.0f, 0.0f, {}, 0.86f);
    }

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "TRIP A", Cx - 24.0f, Cy + 60.0f, 12.2f,
        { 0.88f, 0.91f, 0.96f, 0.94f }, TextHorizontalAlign::Right, 0.6f, 0.0f, 0.0f, {}, 0.88f);

    const float TotalMiles = std::max(0.0f, Descriptor.OdometerKm * 0.621371f);
    const float TripMiles  = (TotalMiles < 0.05f) ? 0.0f : std::fmod(TotalMiles, 400.0f);
    char TripBuf[24] {};
    char OdoBuf[24]  {};
    std::snprintf(TripBuf, sizeof(TripBuf), "%.1f miles", TripMiles);
    std::snprintf(OdoBuf, sizeof(OdoBuf), "%d miles", static_cast<int>(std::lround(TotalMiles)));

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, TripBuf, Cx + 24.0f, Cy + 60.0f, 12.6f,
        { 0.92f, 0.95f, 0.98f, 0.96f }, TextHorizontalAlign::Left, 0.5f, 0.0f, 0.0f, {}, 0.88f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, OdoBuf, Cx + 24.0f, Cy + 79.0f, 12.2f,
        { 0.88f, 0.91f, 0.96f, 0.92f }, TextHorizontalAlign::Left, 0.5f, 0.0f, 0.0f, {}, 0.88f);
}

namespace
{

float EvaluateSmoothStep01(float Edge0, float Edge1, float X) noexcept
{
    const float Span = std::max(Edge1 - Edge0, 1.0e-5f);
    const float T    = std::clamp((X - Edge0) / Span, 0.0f, 1.0f);
    return T * T * (3.0f - 2.0f * T);
}

float EvaluateEaseInOutQuint(float X) noexcept
{
    const float T = std::clamp(X, 0.0f, 1.0f);
    return (T < 0.5f)
        ? (16.0f * T * T * T * T * T)
        : (1.0f - std::pow(-2.0f * T + 2.0f, 5.0f) * 0.5f);
}

RgbaColor ScaleTintAlpha(const RgbaColor& Tint, float AlphaScale) noexcept
{
    return { Tint.Red, Tint.Green, Tint.Blue, std::clamp(Tint.Alpha * AlphaScale, 0.0f, 1.0f) };
}

constexpr float StartupBlackDurationSec = 2.35f;

} // namespace

ClusterBootCalibrationReading ReusableClusterWidgets::ComputeBootCalibrationReading(
    float                              ElapsedBootSeconds,
    float                              TotalBootDurationSeconds,
    ClusterDesignTheme                 ThemeVariant,
    const VehicleInstrumentReading&    LiveReading,
    const HmiInteractiveConfiguration& LiveConfiguration,
    float                              LiveSmoothedRpm,
    float                              LiveSmoothedSpeedKph,
    float                              LiveSmoothedLateralG,
    float                              LiveSmoothedLongitudinalG,
    float                              LivePeakCombinedG) noexcept
{
    ClusterBootCalibrationReading Out {};
    const float Duration = std::max(TotalBootDurationSeconds, 3.0f);

    if (ElapsedBootSeconds < 0.0f || ElapsedBootSeconds >= Duration)
    {
        Out.ActivePhase              = ClusterBootPhase::Inactive;
        Out.BootSequenceActive       = false;
        Out.RenderClusterSurface     = true;
        Out.ElapsedBootSeconds       = Duration;
        Out.OverallProgress01        = 1.0f;
        Out.ClusterReveal01          = 1.0f;
        Out.SweepEnvelope01          = 0.0f;
        Out.LiveBlend01              = 1.0f;
        Out.CalibratedRpm            = LiveSmoothedRpm;
        Out.CalibratedSpeedKph       = LiveSmoothedSpeedKph;
        Out.CalibratedCoolantCelsius = LiveReading.CoolantTempCelsius;
        Out.CalibratedFuel01         = std::clamp(LiveReading.FuelFraction01, 0.0f, 1.0f);
        Out.CalibratedLateralG       = LiveSmoothedLateralG;
        Out.CalibratedLongitudinalG  = LiveSmoothedLongitudinalG;
        Out.CalibratedPeakG          = LivePeakCombinedG;
        Out.CalibratedGear           = LiveReading.ActiveGear;
        Out.CalibratedDriveProfile   = LiveConfiguration.DriveProfile;
        Out.CalibrationRedlineAlert  = false;
        return Out;
    }

    const float T = ElapsedBootSeconds;
    Out.BootSequenceActive = true;
    Out.ElapsedBootSeconds = T;
    Out.OverallProgress01  = std::clamp(T / Duration, 0.0f, 1.0f);

    // Phase 1 [0.00..2.35s]: Pure black-screen per-cluster startup ONLY — cluster is NOT rendered yet!
    if (T < StartupBlackDurationSec)
    {
        Out.ActivePhase          = ClusterBootPhase::BlackScreenStartup;
        Out.RenderClusterSurface = false;
        Out.ClusterReveal01      = 0.0f;
        Out.SweepEnvelope01      = 0.0f;
        Out.LiveBlend01          = 0.0f;
        return Out;
    }

    // Phase 2 & 3 [2.35..4.00s]: Startup finished -> cluster loads in from black & sweeps gauges to live reading
    Out.RenderClusterSurface = true;
    Out.ClusterReveal01      = EvaluateSmoothStep01(StartupBlackDurationSec, StartupBlackDurationSec + 0.48f, T);
    Out.ActivePhase          = (T < StartupBlackDurationSec + 0.50f)
        ? ClusterBootPhase::ClusterMaterialize
        : ClusterBootPhase::GaugeCalibrationSweep;

    // Clean full-scale needle & ribbon sweep right as cluster loads in: 0 -> Max [2.46..3.12s] -> Live [3.12..3.92s]
    float Sweep01 = 0.0f;
    if (T >= 2.46f && T < 3.12f)
    {
        Sweep01 = EvaluateEaseInOutQuint((T - 2.46f) / 0.66f);
    }
    else if (T >= 3.12f && T < 3.88f)
    {
        Sweep01 = 1.0f - EvaluateEaseInOutQuint((T - 3.12f) / 0.76f);
    }
    Out.SweepEnvelope01 = Sweep01;

    const float LiveBlend = EvaluateSmoothStep01(3.16f, 3.94f, T);
    Out.LiveBlend01       = LiveBlend;

    const float MaxDialRpm = (ThemeVariant == ClusterDesignTheme::GrandTourerQuadWing)
        ? 10000.0f
        : ((ThemeVariant == ClusterDesignTheme::ApexHockeyRibbon ||
            ThemeVariant == ClusterDesignTheme::CobaltDualDialShowcase)
            ? 9000.0f
            : ((ThemeVariant == ClusterDesignTheme::LuxuryFiligreeMedallion) ? 8000.0f : std::max(8000.0f, LiveReading.MaximumRpm)));

    const float MaxDialSpeedKph = (ThemeVariant == ClusterDesignTheme::GrandTourerQuadWing)
        ? 320.0f
        : ((ThemeVariant == ClusterDesignTheme::CobaltDualDialShowcase)
            ? 180.0f
            : ((ThemeVariant == ClusterDesignTheme::ApexHockeyRibbon) ? 299.0f : 260.0f));

    Out.CalibratedRpm      = (Sweep01 * MaxDialRpm) * (1.0f - LiveBlend) + LiveSmoothedRpm * LiveBlend;
    Out.CalibratedSpeedKph = (Sweep01 * MaxDialSpeedKph) * (1.0f - LiveBlend) + LiveSmoothedSpeedKph * LiveBlend;

    const float LiveFuelClamped  = std::clamp(LiveReading.FuelFraction01, 0.0f, 1.0f);
    const float BarWake01        = EvaluateSmoothStep01(2.42f, 3.05f, T);
    Out.CalibratedCoolantCelsius = (40.0f + BarWake01 * (LiveReading.CoolantTempCelsius - 40.0f)) * (1.0f - LiveBlend)
                                 + LiveReading.CoolantTempCelsius * LiveBlend;
    Out.CalibratedFuel01         = (BarWake01 * LiveFuelClamped) * (1.0f - LiveBlend) + LiveFuelClamped * LiveBlend;

    float OrbitLatG  = 0.0f;
    float OrbitLonG  = 0.0f;
    float OrbitPeakG = 0.0f;
    if (T >= 2.50f && T < 3.56f)
    {
        const float OrbitPhase = (T - 2.50f) / 1.06f;
        const float OrbitAmp   = 0.75f * std::sin(OrbitPhase * PiConst);
        const float OrbitAngle = -0.5f * PiConst + OrbitPhase * 2.0f * PiConst;
        OrbitLatG  = std::cos(OrbitAngle) * OrbitAmp;
        OrbitLonG  = std::sin(OrbitAngle) * OrbitAmp;
        OrbitPeakG = 0.75f * EvaluateSmoothStep01(2.50f, 3.02f, T);
    }
    Out.CalibratedLateralG       = OrbitLatG * (1.0f - LiveBlend) + LiveSmoothedLateralG * LiveBlend;
    Out.CalibratedLongitudinalG  = OrbitLonG * (1.0f - LiveBlend) + LiveSmoothedLongitudinalG * LiveBlend;
    Out.CalibratedPeakG          = OrbitPeakG * (1.0f - LiveBlend) + LivePeakCombinedG * LiveBlend;
    Out.CalibratedGear           = (T < 2.65f) ? 0 : LiveReading.ActiveGear;
    Out.CalibratedDriveProfile   = LiveConfiguration.DriveProfile;
    Out.CalibrationRedlineAlert  = (T >= 3.00f && T <= 3.22f);
    return Out;
}

void ReusableClusterWidgets::AppendCheckSymbol(
    InstrumentPrimitiveBuffer& Buffer,
    float                      CenterX,
    float                      CenterY,
    float                      ExtentPx,
    const RgbaColor&           SymbolTint)
{
    const float S  = ExtentPx;
    const float X0 = CenterX - 0.42f * S;
    const float Y0 = CenterY + 0.04f * S;
    const float X1 = CenterX - 0.10f * S;
    const float Y1 = CenterY + 0.36f * S;
    const float X2 = CenterX + 0.46f * S;
    const float Y2 = CenterY - 0.34f * S;
    const float W  = std::max(1.5f, 0.19f * S);

    ModularGaugeComponents::AppendOrientedBar(Buffer, X0, Y0, X1, Y1, W, SymbolTint, W * 0.45f, 2.0f);
    ModularGaugeComponents::AppendOrientedBar(Buffer, X1, Y1, X2, Y2, W, SymbolTint, W * 0.45f, 2.0f);
}

//------------------------------------------------------------------------------------------------------------------------
//                      BESPOKE BLACK-SCREEN STARTUP 01: SPORT CHRONO MOTORSPORT TELEMETRY OS
//------------------------------------------------------------------------------------------------------------------------

void ReusableClusterWidgets::AppendSportChronoStartupScreen(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          ElapsedBootSeconds)
{
    const float WidthF  = static_cast<float>(Buffer.QueryWidthPx());
    const float HeightF = static_cast<float>(Buffer.QueryHeightPx());
    const float T       = ElapsedBootSeconds;

    PanelBoxParameters PureBlack {};
    PureBlack.CenterX        = 0.5f * WidthF;
    PureBlack.CenterY        = 0.5f * HeightF;
    PureBlack.WidthPx        = WidthF;
    PureBlack.HeightPx       = HeightF;
    PureBlack.CornerRadiusPx = 18.0f;
    PureBlack.PrimaryColor   = { 0.0f, 0.0f, 0.0f, 1.0f };
    PureBlack.SecondaryColor = PureBlack.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, PureBlack);

    const float MasterVis = EvaluateSmoothStep01(0.04f, 0.28f, T) * (1.0f - EvaluateSmoothStep01(2.08f, 2.34f, T));
    if (MasterVis <= 0.005f)
    {
        return;
    }

    const RgbaColor SportCoral     { 0.95f, 0.31f, 0.21f, 1.00f };
    const RgbaColor TitaniumSilver { 0.72f, 0.78f, 0.86f, 0.96f };
    const RgbaColor SlateMuted     { 0.42f, 0.48f, 0.56f, 0.88f };
    const RgbaColor NominalGreen   { 0.20f, 0.92f, 0.58f, 1.00f };

    // Central Sport Chrono Split-Ring Crest & Rotating Second Hand on pure black
    const float CrestCx    = 0.5f * WidthF;
    const float CrestCy    = 146.0f;
    const float RingSweep  = EvaluateEaseInOutQuint(std::clamp((T - 0.06f) / 1.10f, 0.0f, 1.0f));

    RadialArcParameters OuterTitanium {};
    OuterTitanium.CenterX       = CrestCx;
    OuterTitanium.CenterY       = CrestCy;
    OuterTitanium.InnerRadiusPx = 56.0f;
    OuterTitanium.OuterRadiusPx = 57.5f;
    OuterTitanium.StartAngleRad = -0.5f * PiConst;
    OuterTitanium.SweepAngleRad = 2.0f * PiConst * EvaluateSmoothStep01(0.05f, 0.55f, T);
    OuterTitanium.StartColor    = ScaleTintAlpha(SlateMuted, 0.55f * MasterVis);
    OuterTitanium.EndColor      = ScaleTintAlpha(TitaniumSilver, 0.85f * MasterVis);
    ModularGaugeComponents::AppendRadialArc(Buffer, OuterTitanium);

    RadialArcParameters CoralSweep {};
    CoralSweep.CenterX          = CrestCx;
    CoralSweep.CenterY          = CrestCy;
    CoralSweep.InnerRadiusPx    = 62.5f;
    CoralSweep.OuterRadiusPx    = 65.5f;
    CoralSweep.StartAngleRad    = -0.5f * PiConst;
    CoralSweep.SweepAngleRad    = 2.0f * PiConst * RingSweep;
    CoralSweep.HaloRadiusPx     = 6.0f;
    CoralSweep.RoundCapsEnabled = true;
    CoralSweep.StartColor       = ScaleTintAlpha(SportCoral, 0.35f * MasterVis);
    CoralSweep.EndColor         = ScaleTintAlpha(SportCoral, MasterVis);
    ModularGaugeComponents::AppendRadialArc(Buffer, CoralSweep);

    PolarTickRingParameters ChronoTicks {};
    ChronoTicks.CenterX          = CrestCx;
    ChronoTicks.CenterY          = CrestCy;
    ChronoTicks.MajorInnerRadius = 45.0f;
    ChronoTicks.OuterRadius      = 52.0f;
    ChronoTicks.StartAngleRad    = -0.5f * PiConst;
    ChronoTicks.SweepAngleRad    = 2.0f * PiConst;
    ChronoTicks.TotalTickCount   = 12u;
    ChronoTicks.MajorTickStride  = 3u;
    ChronoTicks.MajorHalfWidthPx = 1.2f;
    ChronoTicks.NormalColor      = ScaleTintAlpha(SlateMuted, 0.72f * MasterVis);
    ChronoTicks.RedlineColor     = ChronoTicks.NormalColor;
    ModularGaugeComponents::AppendPolarTickRing(Buffer, ChronoTicks);

    // Crosshair hairlines + sweeping coral chronograph hand
    ModularGaugeComponents::AppendOrientedBar(
        Buffer, CrestCx - 34.0f, CrestCy, CrestCx + 34.0f, CrestCy, 1.0f,
        ScaleTintAlpha(SlateMuted, 0.35f * MasterVis), 0.4f, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(
        Buffer, CrestCx, CrestCy - 34.0f, CrestCx, CrestCy + 34.0f, 1.0f,
        ScaleTintAlpha(SlateMuted, 0.35f * MasterVis), 0.4f, 0.0f);

    const float HandAng = -0.5f * PiConst + RingSweep * 2.0f * PiConst;
    ModularGaugeComponents::AppendOrientedBar(
        Buffer, CrestCx - std::cos(HandAng) * 10.0f, CrestCy - std::sin(HandAng) * 10.0f,
        CrestCx + std::cos(HandAng) * 48.0f, CrestCy + std::sin(HandAng) * 48.0f,
        2.2f, ScaleTintAlpha(SportCoral, MasterVis), 0.8f, 4.0f);

    PanelBoxParameters PivotDot {};
    PivotDot.CenterX        = CrestCx;
    PivotDot.CenterY        = CrestCy;
    PivotDot.WidthPx        = 8.0f;
    PivotDot.HeightPx       = 8.0f;
    PivotDot.CornerRadiusPx = 4.0f;
    PivotDot.PrimaryColor   = ScaleTintAlpha({ 0.98f, 0.99f, 1.0f, 1.0f }, MasterVis);
    PivotDot.SecondaryColor = PivotDot.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, PivotDot);

    // Minimalist Motorsport Header Typography directly on black
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "CHRONO  //  TELEMETRY  OS",
        CrestCx, 238.0f, 19.0f, ScaleTintAlpha({ 0.97f, 0.98f, 1.00f, 1.0f }, MasterVis),
        TextHorizontalAlign::Center, 3.0f, 0.015f, 0.0f, {}, 0.90f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "WEISSACH POWERTRAIN & INERTIAL DIAGNOSTICS  -  v4.2",
        CrestCx, 262.0f, 11.0f, ScaleTintAlpha(SlateMuted, MasterVis),
        TextHorizontalAlign::Center, 1.6f, 0.0f, 0.0f, {}, 0.86f);

    // 4-Column Horizontal Motorsport Diagnostic Strip directly on pure black (no boxes!)
    struct ChronoCheckCol
    {
        const char* Title;
        const char* Spec;
        float       CenterX;
    };
    constexpr ChronoCheckCol Cols[4] = {
        { "FLAT-6 ECU",   "SYNC 8500 RPM", 236.0f },
        { "THERMAL LOOP", "90^C / 4.2 BAR", 505.0f },
        { "FUEL DIRECT",  "RAIL 200 BAR",  775.0f },
        { "PASM G-LOAD",  "3-AXIS ZEROED", 1044.0f },
    };

    for (int CIdx = 0; CIdx < 4; ++CIdx)
    {
        if (CIdx > 0)
        {
            const float SepX = 0.5f * (Cols[CIdx - 1].CenterX + Cols[CIdx].CenterX);
            ModularGaugeComponents::AppendOrientedBar(
                Buffer, SepX, 306.0f, SepX, 358.0f, 1.0f,
                ScaleTintAlpha(SlateMuted, 0.30f * MasterVis), 0.4f, 0.0f);
        }

        const float StartT  = 0.32f + static_cast<float>(CIdx) * 0.30f;
        const float ColProg = std::clamp((T - StartT) / 0.38f, 0.0f, 1.0f);
        const bool  Done    = (ColProg >= 1.0f);
        const float ColLeft = Cols[CIdx].CenterX - 96.0f;
        const float ColRight= Cols[CIdx].CenterX + 96.0f;

        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, Cols[CIdx].Title, ColLeft, 314.0f, 13.0f,
            ScaleTintAlpha(Done ? RgbaColor{ 0.96f, 0.98f, 1.0f, 1.0f } : TitaniumSilver, MasterVis),
            TextHorizontalAlign::Left, 1.0f, 0.0f, 0.0f, {}, 0.88f);

        if (Done)
        {
            AppendCheckSymbol(Buffer, ColRight - 28.0f, 314.0f, 9.0f, ScaleTintAlpha(NominalGreen, MasterVis));
            ModularGaugeComponents::AppendCharacterRun(
                Buffer, Typeface, "OK", ColRight, 314.0f, 12.2f,
                ScaleTintAlpha(NominalGreen, MasterVis), TextHorizontalAlign::Right, 0.8f, 0.01f, 0.0f, {}, 0.88f);
        }
        else
        {
            ModularGaugeComponents::AppendCharacterRun(
                Buffer, Typeface, (ColProg > 0.0f) ? "SCAN" : "WAIT", ColRight, 314.0f, 11.5f,
                ScaleTintAlpha((ColProg > 0.0f) ? SportCoral : SlateMuted, MasterVis),
                TextHorizontalAlign::Right, 0.8f, 0.0f, 0.0f, {}, 0.86f);
        }

        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, Cols[CIdx].Spec, ColLeft, 334.0f, 10.8f,
            ScaleTintAlpha(SlateMuted, 0.88f * MasterVis), TextHorizontalAlign::Left, 0.6f, 0.0f, 0.0f, {}, 0.86f);

        ModularGaugeComponents::AppendOrientedBar(
            Buffer, ColLeft, 352.0f, ColRight, 352.0f, 2.4f,
            ScaleTintAlpha({ 0.16f, 0.19f, 0.24f, 0.90f }, MasterVis), 1.0f, 0.0f);
        if (ColProg > 0.01f)
        {
            ModularGaugeComponents::AppendOrientedBar(
                Buffer, ColLeft, 352.0f, ColLeft + (ColRight - ColLeft) * ColProg, 352.0f, 2.4f,
                ScaleTintAlpha(Done ? NominalGreen : SportCoral, MasterVis), 1.0f, 3.5f);
        }
    }

    // Bottom Full-Width Precision Hairline Progress Bar
    const float BootProg01 = EvaluateSmoothStep01(0.16f, 1.82f, T);
    const char* FooterMsg  = (BootProg01 >= 0.99f)
        ? "DIAGNOSTICS COMPLETE  //  INITIALIZING CHRONO CLUSTER"
        : "EXECUTING POWERTRAIN SELF-CHECK...";
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, FooterMsg, CrestCx, 404.0f, 11.5f,
        ScaleTintAlpha((BootProg01 >= 0.99f) ? SportCoral : TitaniumSilver, MasterVis),
        TextHorizontalAlign::Center, 1.8f, 0.0f, 0.0f, {}, 0.88f);

    ModularGaugeComponents::AppendOrientedBar(
        Buffer, 220.0f, 426.0f, WidthF - 220.0f, 426.0f, 2.0f,
        ScaleTintAlpha({ 0.15f, 0.18f, 0.22f, 0.90f }, MasterVis), 1.0f, 0.0f);
    if (BootProg01 > 0.005f)
    {
        ModularGaugeComponents::AppendOrientedBar(
            Buffer, 220.0f, 426.0f, 220.0f + (WidthF - 440.0f) * BootProg01, 426.0f, 2.2f,
            ScaleTintAlpha(SportCoral, MasterVis), 1.0f, 4.5f);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                      BESPOKE BLACK-SCREEN STARTUP 02: RACE-ECU TRACK TERMINAL & SHIFT ARRAY
//------------------------------------------------------------------------------------------------------------------------

void ReusableClusterWidgets::AppendTrackRibbonStartupScreen(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          ElapsedBootSeconds)
{
    const float WidthF  = static_cast<float>(Buffer.QueryWidthPx());
    const float HeightF = static_cast<float>(Buffer.QueryHeightPx());
    const float T       = ElapsedBootSeconds;

    PanelBoxParameters PitchBlack {};
    PitchBlack.CenterX        = 0.5f * WidthF;
    PitchBlack.CenterY        = 0.5f * HeightF;
    PitchBlack.WidthPx        = WidthF;
    PitchBlack.HeightPx       = HeightF;
    PitchBlack.CornerRadiusPx = 14.0f;
    PitchBlack.PrimaryColor   = { 0.0f, 0.0f, 0.0f, 1.0f };
    PitchBlack.SecondaryColor = PitchBlack.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, PitchBlack);

    const float MasterVis = EvaluateSmoothStep01(0.03f, 0.24f, T) * (1.0f - EvaluateSmoothStep01(2.08f, 2.34f, T));
    if (MasterVis <= 0.005f)
    {
        return;
    }

    const RgbaColor TrackAmber   { 1.00f, 0.52f, 0.12f, 1.00f };
    const RgbaColor TrackCrimson { 0.96f, 0.18f, 0.22f, 1.00f };
    const RgbaColor TrackEmerald { 0.16f, 0.94f, 0.52f, 1.00f };

    // Top 15-Capsule F1 / GT3 Shift-Light LED Array Self-Test
    const float LedSweep = EvaluateSmoothStep01(0.06f, 1.28f, T);
    const bool  AllGreen = (T >= 1.76f);
    for (int Led = 0; Led < 15; ++Led)
    {
        const float Lx      = 325.0f + static_cast<float>(Led) * 45.0f;
        const float Thresh  = static_cast<float>(Led) / 14.0f;
        const bool  Lit     = AllGreen || (LedSweep >= Thresh);
        RgbaColor   LedTint = (Led < 5) ? TrackEmerald : ((Led < 10) ? TrackAmber : TrackCrimson);
        if (AllGreen)
        {
            LedTint = TrackEmerald;
        }

        PanelBoxParameters Capsule {};
        Capsule.CenterX        = Lx;
        Capsule.CenterY        = 48.0f;
        Capsule.WidthPx        = 34.0f;
        Capsule.HeightPx       = 9.0f;
        Capsule.CornerRadiusPx = 4.5f;
        Capsule.HaloRadiusPx   = Lit ? 5.5f : 0.0f;
        Capsule.PrimaryColor   = Lit
            ? ScaleTintAlpha(LedTint, MasterVis)
            : ScaleTintAlpha({ 0.12f, 0.13f, 0.16f, 0.85f }, MasterVis);
        Capsule.SecondaryColor = Capsule.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(Buffer, Capsule);
    }

    // Track Terminal Header Line
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "RACE-ECU  //  TRACK TELEMETRY LOADER v4.2",
        118.0f, 92.0f, 16.5f, ScaleTintAlpha({ 0.96f, 0.98f, 1.0f, 1.0f }, MasterVis),
        TextHorizontalAlign::Left, 1.6f, 0.01f, 0.0f, {}, 0.94f);

    const int VerifiedCount = std::clamp(static_cast<int>((T - 0.24f) / 0.24f), 0, 6);
    char ChCountBuf[24] {};
    std::snprintf(ChCountBuf, sizeof(ChCountBuf), "CHANNELS %02d / 06", VerifiedCount);
    const std::string ChiseledCount = ConvertDigitsToChiseledCodes(ChCountBuf);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, ChiseledCount, WidthF - 118.0f, 92.0f, 15.5f,
        ScaleTintAlpha((VerifiedCount >= 6) ? TrackEmerald : TrackAmber, MasterVis),
        TextHorizontalAlign::Right, 1.4f, 0.01f, 0.0f, {}, 0.96f);

    ModularGaugeComponents::AppendOrientedBar(
        Buffer, 118.0f, 112.0f, WidthF - 118.0f, 112.0f, 1.4f,
        ScaleTintAlpha({ 0.28f, 0.30f, 0.36f, 0.85f }, MasterVis), 0.5f, 0.0f);

    // Left Sequential Track ECU Terminal POST Log directly on black
    struct TerminalLineSpec
    {
        const char* Prompt;
        const char* SpecResult;
    };
    constexpr TerminalLineSpec TermLines[6] = {
        { "> 01  CAN-FD POWERTRAIN BUS",    "8.0 MBPS" },
        { "> 02  DRY-SUMP OIL & THERMAL",   "4.4 BAR"  },
        { "> 03  SEQUENTIAL TRANSAXLE",     "8-SPD"    },
        { "> 04  TRACTION & LAUNCH CTRL",   "TRACK 02" },
        { "> 05  DOT-MATRIX TACH RIBBON",   "9000 RPM" },
        { "> 06  WHEEL SLIP & ABS ARRAY",   "ARMED"    },
    };

    for (int LIdx = 0; LIdx < 6; ++LIdx)
    {
        const float AppearT = 0.18f + static_cast<float>(LIdx) * 0.23f;
        if (T < AppearT)
        {
            continue;
        }
        const float LineProg = std::clamp((T - AppearT) / 0.24f, 0.0f, 1.0f);
        const bool  Done     = (LineProg >= 1.0f);
        const float Ly       = 146.0f + static_cast<float>(LIdx) * 35.0f;

        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, TermLines[LIdx].Prompt, 118.0f, Ly, 13.8f,
            ScaleTintAlpha(Done ? RgbaColor{ 0.92f, 0.95f, 0.99f, 1.0f } : TrackAmber, MasterVis),
            TextHorizontalAlign::Left, 1.0f, 0.0f, 0.0f, {}, 0.90f);

        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, TermLines[LIdx].SpecResult, 620.0f, Ly, 13.0f,
            ScaleTintAlpha({ 0.58f, 0.64f, 0.72f, 0.92f }, MasterVis),
            TextHorizontalAlign::Right, 0.9f, 0.0f, 0.0f, {}, 0.88f);

        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, Done ? "[ OK ]" : "[TEST]", 726.0f, Ly, 13.2f,
            ScaleTintAlpha(Done ? TrackEmerald : TrackAmber, MasterVis),
            TextHorizontalAlign::Right, 1.0f, 0.01f, 0.0f, {}, 0.90f);
    }

    // Right Track Octagonal Gear Self-Test & ISO Lamp Bulb Verification on pure black
    const float OctCx = 984.0f;
    const float OctCy = 216.0f;
    constexpr int32_t GearCycle[8] = { -1, 0, 1, 2, 3, 4, 5, 6 };
    const int32_t TestGear = GearCycle[std::clamp(static_cast<int>(T / 0.24f), 0, 7)];

    PanelBoxParameters OctBezel {};
    OctBezel.CenterX           = OctCx;
    OctBezel.CenterY           = OctCy;
    OctBezel.WidthPx           = 112.0f;
    OctBezel.HeightPx          = 132.0f;
    OctBezel.CornerRadiusPx    = 28.0f;
    OctBezel.BorderThicknessPx = 2.2f;
    OctBezel.ChamferCorners    = true;
    OctBezel.HaloRadiusPx      = 5.0f;
    OctBezel.PrimaryColor      = { 0.0f, 0.0f, 0.0f, 0.0f };
    OctBezel.SecondaryColor    = ScaleTintAlpha(AllGreen ? TrackEmerald : TrackAmber, 0.85f * MasterVis);
    ModularGaugeComponents::AppendRoundedPanel(Buffer, OctBezel);

    AppendOctagonalGearGraphic(
        Buffer, TestGear, OctCx, OctCy, 28.0f, 38.0f, 5.5f,
        ScaleTintAlpha({ 0.96f, 0.98f, 1.0f, 1.0f }, MasterVis));

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "ACTUATOR SYNC", OctCx, 304.0f, 11.5f,
        ScaleTintAlpha({ 0.62f, 0.66f, 0.74f, 0.90f }, MasterVis),
        TextHorizontalAlign::Center, 1.6f, 0.0f, 0.0f, {}, 0.88f);

    const uint8_t IsoCodes[5] = { 3u, 5u, 6u, 0u, 11u };
    for (int IIdx = 0; IIdx < 5; ++IIdx)
    {
        const float Ix     = OctCx - 104.0f + static_cast<float>(IIdx) * 52.0f;
        const bool  Passed = (T >= 0.45f + static_cast<float>(IIdx) * 0.26f);
        const RgbaColor LampCol = Passed
            ? ScaleTintAlpha(TrackEmerald, 0.45f * MasterVis)
            : ScaleTintAlpha((IIdx % 2 == 0) ? TrackCrimson : TrackAmber, MasterVis);
        ModularGaugeComponents::AppendComplicationMotif(
            Buffer, 28u, Ix, 344.0f, 24.0f, 24.0f, LampCol, LampCol, 0.0f,
            Passed ? 0.20f : 0.78f, static_cast<float>(IsoCodes[IIdx]), (IIdx == 4) ? 1.0f : 0.0f);
    }

    // Bottom Full-Width Dot-Matrix Ramp Progress Bar
    const float RampProg = EvaluateSmoothStep01(0.12f, 1.84f, T);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface,
        (RampProg >= 0.99f) ? "POST COMPLETE  //  ENGAGING RIBBON CLUSTER" : "CALIBRATING DOT-MATRIX TELEMETRY...",
        118.0f, 404.0f, 12.0f,
        ScaleTintAlpha((RampProg >= 0.99f) ? TrackEmerald : TrackAmber, MasterVis),
        TextHorizontalAlign::Left, 1.5f, 0.0f, 0.0f, {}, 0.88f);

    PanelBoxParameters RampTrack {};
    RampTrack.CenterX          = 0.5f * WidthF;
    RampTrack.CenterY          = 430.0f;
    RampTrack.WidthPx          = WidthF - 236.0f;
    RampTrack.HeightPx         = 10.0f;
    RampTrack.CornerRadiusPx   = 3.0f;
    RampTrack.DotMatrixPitchPx = 4.5f;
    RampTrack.PrimaryColor     = ScaleTintAlpha({ 0.16f, 0.17f, 0.20f, 0.90f }, MasterVis);
    RampTrack.SecondaryColor   = RampTrack.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, RampTrack);

    if (RampProg > 0.01f)
    {
        const float FullW = WidthF - 236.0f;
        const float FillW = FullW * RampProg;
        PanelBoxParameters RampFill {};
        RampFill.CenterX          = 118.0f + 0.5f * FillW;
        RampFill.CenterY          = 430.0f;
        RampFill.WidthPx          = FillW;
        RampFill.HeightPx         = 10.0f;
        RampFill.CornerRadiusPx   = 3.0f;
        RampFill.DotMatrixPitchPx = 4.5f;
        RampFill.Gradient         = BoxGradientDirection::HorizontalLinear;
        RampFill.PrimaryColor     = ScaleTintAlpha(TrackAmber, MasterVis);
        RampFill.SecondaryColor   = ScaleTintAlpha(AllGreen ? TrackEmerald : TrackCrimson, MasterVis);
        ModularGaugeComponents::AppendRoundedPanel(Buffer, RampFill);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                  BESPOKE BLACK-SCREEN STARTUP 03: ATELIER HOROLOGERIE CHRONOMETRE CALIBRE XII
//------------------------------------------------------------------------------------------------------------------------

void ReusableClusterWidgets::AppendHorologicalStartupScreen(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          ElapsedBootSeconds)
{
    const float WidthF  = static_cast<float>(Buffer.QueryWidthPx());
    const float HeightF = static_cast<float>(Buffer.QueryHeightPx());
    const float T       = ElapsedBootSeconds;

    PanelBoxParameters VelvetBlack {};
    VelvetBlack.CenterX        = 0.5f * WidthF;
    VelvetBlack.CenterY        = 0.5f * HeightF;
    VelvetBlack.WidthPx        = WidthF;
    VelvetBlack.HeightPx       = HeightF;
    VelvetBlack.CornerRadiusPx = 18.0f;
    VelvetBlack.PrimaryColor   = { 0.0f, 0.0f, 0.0f, 1.0f };
    VelvetBlack.SecondaryColor = VelvetBlack.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, VelvetBlack);

    const float MasterVis = EvaluateSmoothStep01(0.05f, 0.34f, T) * (1.0f - EvaluateSmoothStep01(2.06f, 2.34f, T));
    if (MasterVis <= 0.005f)
    {
        return;
    }

    const RgbaColor ChampagneGold { 0.92f, 0.76f, 0.44f, 1.00f };
    const RgbaColor WarmIvory     { 0.97f, 0.94f, 0.88f, 1.00f };
    const RgbaColor SapphireDeep  { 0.34f, 0.70f, 0.96f, 1.00f };
    const RgbaColor BronzeMuted   { 0.56f, 0.46f, 0.30f, 0.88f };

    // Subtle warm radial horological spotlight on velvet black
    PanelBoxParameters WarmGlow {};
    WarmGlow.CenterX        = 0.5f * WidthF;
    WarmGlow.CenterY        = 166.0f;
    WarmGlow.WidthPx        = 460.0f;
    WarmGlow.HeightPx       = 280.0f;
    WarmGlow.CornerRadiusPx = 140.0f;
    WarmGlow.Gradient       = BoxGradientDirection::RadialCenter;
    WarmGlow.PrimaryColor   = ScaleTintAlpha({ 0.18f, 0.13f, 0.06f, 0.36f }, MasterVis);
    WarmGlow.SecondaryColor = { 0.0f, 0.0f, 0.0f, 0.0f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, WarmGlow);

    // Central Spinning 18k Champagne-Gold Tourbillon Balance Wheel
    const float EscCx      = 0.5f * WidthF;
    const float EscCy      = 156.0f;
    const float WheelSweep = EvaluateEaseInOutQuint(std::clamp((T - 0.06f) / 1.25f, 0.0f, 1.0f));

    // Symmetrical tapered golden horizon filigree lines
    const float WingLen = 340.0f * EvaluateSmoothStep01(0.10f, 0.75f, T);
    if (WingLen > 4.0f)
    {
        ModularGaugeComponents::AppendOrientedBar(
            Buffer, EscCx - 92.0f - WingLen, EscCy, EscCx - 92.0f, EscCy,
            1.3f, ScaleTintAlpha(ChampagneGold, 0.58f * MasterVis), 0.5f, 2.5f);
        ModularGaugeComponents::AppendOrientedBar(
            Buffer, EscCx + 92.0f, EscCy, EscCx + 92.0f + WingLen, EscCy,
            1.3f, ScaleTintAlpha(ChampagneGold, 0.58f * MasterVis), 0.5f, 2.5f);
    }

    RadialArcParameters GoldBezel {};
    GoldBezel.CenterX          = EscCx;
    GoldBezel.CenterY          = EscCy;
    GoldBezel.InnerRadiusPx    = 70.0f;
    GoldBezel.OuterRadiusPx    = 72.2f;
    GoldBezel.StartAngleRad    = -0.5f * PiConst;
    GoldBezel.SweepAngleRad    = 2.0f * PiConst * WheelSweep;
    GoldBezel.HaloRadiusPx     = 5.0f;
    GoldBezel.RoundCapsEnabled = true;
    GoldBezel.StartColor       = ScaleTintAlpha(BronzeMuted, 0.45f * MasterVis);
    GoldBezel.EndColor         = ScaleTintAlpha(ChampagneGold, MasterVis);
    ModularGaugeComponents::AppendRadialArc(Buffer, GoldBezel);

    PolarTickRingParameters VernierTicks {};
    VernierTicks.CenterX          = EscCx;
    VernierTicks.CenterY          = EscCy;
    VernierTicks.MajorInnerRadius = 59.0f;
    VernierTicks.OuterRadius      = 66.5f;
    VernierTicks.StartAngleRad    = T * 0.45f;
    VernierTicks.SweepAngleRad    = 2.0f * PiConst;
    VernierTicks.TotalTickCount   = 60u;
    VernierTicks.MajorTickStride  = 5u;
    VernierTicks.MajorHalfWidthPx = 0.95f;
    VernierTicks.NormalColor      = ScaleTintAlpha(ChampagneGold, 0.65f * MasterVis);
    VernierTicks.RedlineColor     = VernierTicks.NormalColor;
    ModularGaugeComponents::AppendPolarTickRing(Buffer, VernierTicks);

    RadialArcParameters SapphireInner {};
    SapphireInner.CenterX          = EscCx;
    SapphireInner.CenterY          = EscCy;
    SapphireInner.InnerRadiusPx    = 44.0f;
    SapphireInner.OuterRadiusPx    = 46.2f;
    SapphireInner.StartAngleRad    = 0.5f * PiConst - T * 2.1f;
    SapphireInner.SweepAngleRad    = -1.55f * PiConst * WheelSweep;
    SapphireInner.HaloRadiusPx     = 4.5f;
    SapphireInner.RoundCapsEnabled = true;
    SapphireInner.StartColor       = ScaleTintAlpha(SapphireDeep, 0.25f * MasterVis);
    SapphireInner.EndColor         = ScaleTintAlpha(ChampagneGold, 0.92f * MasterVis);
    ModularGaugeComponents::AppendRadialArc(Buffer, SapphireInner);

    // Oscillating balance-wheel hand
    const float OscAng = -0.5f * PiConst + std::sin(T * 5.2f) * 1.15f;
    ModularGaugeComponents::AppendOrientedBar(
        Buffer, EscCx - std::cos(OscAng) * 16.0f, EscCy - std::sin(OscAng) * 16.0f,
        EscCx + std::cos(OscAng) * 54.0f, EscCy + std::sin(OscAng) * 54.0f,
        1.8f, ScaleTintAlpha(WarmIvory, MasterVis), 0.7f, 4.0f);

    PanelBoxParameters RubyJewel {};
    RubyJewel.CenterX        = EscCx;
    RubyJewel.CenterY        = EscCy;
    RubyJewel.WidthPx        = 7.0f;
    RubyJewel.HeightPx       = 7.0f;
    RubyJewel.CornerRadiusPx = 3.5f;
    RubyJewel.HaloRadiusPx   = 3.0f;
    RubyJewel.PrimaryColor   = ScaleTintAlpha(ChampagneGold, MasterVis);
    RubyJewel.SecondaryColor = RubyJewel.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, RubyJewel);

    // Haute-Horlogerie Centered Inscriptions
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "ATELIER  CHRONOMETRE  //  CALIBRE  XII",
        EscCx, 266.0f, 17.5f, ScaleTintAlpha(WarmIvory, MasterVis),
        TextHorizontalAlign::Center, 3.6f, 0.01f, 0.0f, {}, 0.88f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "CERTIFIED  HOROLOGICAL  POWERTRAIN  INSTRUMENTATION",
        EscCx, 290.0f, 10.5f, ScaleTintAlpha(BronzeMuted, MasterVis),
        TextHorizontalAlign::Center, 2.4f, 0.0f, 0.0f, {}, 0.84f);

    // Three Symmetrical 18k Gold Chronometer Reserve & Calibration Complications
    struct HorologyStation
    {
        const char* Title;
        const char* Subtitle;
        float       CenterX;
    };
    constexpr HorologyStation Stations[3] = {
        { "ESCAPEMENT",  "28,800 VPH",  340.0f },
        { "POWERTRAIN",  "V12 SILK",    640.0f },
        { "CHRONOGRAPH", "ZERO INDEX",  940.0f },
    };

    for (int SIdx = 0; SIdx < 3; ++SIdx)
    {
        const float StStart = 0.36f + static_cast<float>(SIdx) * 0.36f;
        const float StProg  = std::clamp((T - StStart) / 0.48f, 0.0f, 1.0f);
        const bool  Done    = (StProg >= 1.0f);
        const float Scx     = Stations[SIdx].CenterX;
        const float Scy     = 364.0f;

        RadialArcParameters TrackArc {};
        TrackArc.CenterX       = Scx;
        TrackArc.CenterY       = Scy;
        TrackArc.InnerRadiusPx = 22.0f;
        TrackArc.OuterRadiusPx = 23.6f;
        TrackArc.StartAngleRad = 140.0f * DegToRad;
        TrackArc.SweepAngleRad = 260.0f * DegToRad;
        TrackArc.StartColor    = ScaleTintAlpha(BronzeMuted, 0.32f * MasterVis);
        TrackArc.EndColor      = TrackArc.StartColor;
        ModularGaugeComponents::AppendRadialArc(Buffer, TrackArc);

        if (StProg > 0.01f)
        {
            RadialArcParameters GoldArc {};
            GoldArc.CenterX          = Scx;
            GoldArc.CenterY          = Scy;
            GoldArc.InnerRadiusPx    = 21.8f;
            GoldArc.OuterRadiusPx    = 24.2f;
            GoldArc.StartAngleRad    = 140.0f * DegToRad;
            GoldArc.SweepAngleRad    = 260.0f * DegToRad * StProg;
            GoldArc.HaloRadiusPx     = 4.0f;
            GoldArc.RoundCapsEnabled = true;
            GoldArc.StartColor       = ScaleTintAlpha(SapphireDeep, 0.55f * MasterVis);
            GoldArc.EndColor         = ScaleTintAlpha(ChampagneGold, MasterVis);
            ModularGaugeComponents::AppendRadialArc(Buffer, GoldArc);
        }

        if (Done)
        {
            AppendCheckSymbol(Buffer, Scx, Scy, 10.5f, ScaleTintAlpha(ChampagneGold, MasterVis));
        }
        else
        {
            char PctLabel[8] {};
            std::snprintf(PctLabel, sizeof(PctLabel), "%d", static_cast<int>(std::lround(StProg * 100.0f)));
            ModularGaugeComponents::AppendCharacterRun(
                Buffer, Typeface, PctLabel, Scx, Scy, 11.0f,
                ScaleTintAlpha(WarmIvory, 0.85f * MasterVis), TextHorizontalAlign::Center, 0.4f, 0.0f, 0.0f, {}, 0.86f);
        }

        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, Stations[SIdx].Title, Scx, 406.0f, 12.0f,
            ScaleTintAlpha(Done ? WarmIvory : BronzeMuted, MasterVis),
            TextHorizontalAlign::Center, 1.8f, 0.0f, 0.0f, {}, 0.86f);
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, Stations[SIdx].Subtitle, Scx, 424.0f, 10.0f,
            ScaleTintAlpha(ChampagneGold, 0.78f * MasterVis),
            TextHorizontalAlign::Center, 1.2f, 0.0f, 0.0f, {}, 0.84f);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                      BESPOKE BLACK-SCREEN STARTUP 04: COBALT HYPER-OS DUAL-CORE RADAR
//------------------------------------------------------------------------------------------------------------------------

void ReusableClusterWidgets::AppendCobaltDualStartupScreen(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          ElapsedBootSeconds)
{
    const float WidthF  = static_cast<float>(Buffer.QueryWidthPx());
    const float HeightF = static_cast<float>(Buffer.QueryHeightPx());
    const float T       = ElapsedBootSeconds;

    PanelBoxParameters CyberBlack {};
    CyberBlack.CenterX        = 0.5f * WidthF;
    CyberBlack.CenterY        = 0.5f * HeightF;
    CyberBlack.WidthPx        = WidthF;
    CyberBlack.HeightPx       = HeightF;
    CyberBlack.CornerRadiusPx = 16.0f;
    CyberBlack.PrimaryColor   = { 0.0f, 0.0f, 0.0f, 1.0f };
    CyberBlack.SecondaryColor = CyberBlack.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, CyberBlack);

    const float MasterVis = EvaluateSmoothStep01(0.03f, 0.26f, T) * (1.0f - EvaluateSmoothStep01(2.08f, 2.34f, T));
    if (MasterVis <= 0.005f)
    {
        return;
    }

    const RgbaColor CyanElectric { 0.16f, 0.88f, 1.00f, 1.00f };
    const RgbaColor CobaltDeep   { 0.14f, 0.48f, 0.98f, 1.00f };
    const RgbaColor CrimsonNeon  { 0.92f, 0.18f, 0.34f, 1.00f };
    const RgbaColor MintNominal  { 0.18f, 0.94f, 0.68f, 1.00f };

    // Chamfered cybernetic perimeter outline on pure black
    PanelBoxParameters ChamferOutline {};
    ChamferOutline.CenterX           = 0.5f * WidthF;
    ChamferOutline.CenterY           = 0.5f * HeightF;
    ChamferOutline.WidthPx           = WidthF - 28.0f;
    ChamferOutline.HeightPx          = HeightF - 24.0f;
    ChamferOutline.CornerRadiusPx    = 64.0f;
    ChamferOutline.BorderThicknessPx = 1.6f;
    ChamferOutline.ChamferCorners    = true;
    ChamferOutline.PrimaryColor      = { 0.0f, 0.0f, 0.0f, 0.0f };
    ChamferOutline.SecondaryColor    = ScaleTintAlpha(CobaltDeep, 0.55f * MasterVis);
    ModularGaugeComponents::AppendRoundedPanel(Buffer, ChamferOutline);

    // Dual Synchronized Radar Dials at Left (284, 212) & Right (996, 212)
    const float RadarProg       = EvaluateSmoothStep01(0.12f, 1.72f, T);
    const float RadarCentersX[2] = { 284.0f, 996.0f };
    const char* RadarTitles[2]  = { "VELOCITY RADAR", "TORQUE INVERTER" };
    const char* RadarSub[2]     = { "OPTICAL 180 KM/H", "9000 RPM REDLINE" };

    for (int RadarIdx = 0; RadarIdx < 2; ++RadarIdx)
    {
        const float Ncx = RadarCentersX[RadarIdx];
        const float Ncy = 212.0f;
        const float Dir = (RadarIdx == 0) ? 1.0f : -1.0f;

        PolarTickRingParameters RadarTicks {};
        RadarTicks.CenterX          = Ncx;
        RadarTicks.CenterY          = Ncy;
        RadarTicks.MajorInnerRadius = 74.0f;
        RadarTicks.OuterRadius      = 84.0f;
        RadarTicks.StartAngleRad    = Dir * T * 0.8f;
        RadarTicks.SweepAngleRad    = 2.0f * PiConst;
        RadarTicks.TotalTickCount   = 36u;
        RadarTicks.MajorTickStride  = 3u;
        RadarTicks.MajorHalfWidthPx = 1.2f;
        RadarTicks.NormalColor      = ScaleTintAlpha(CobaltDeep, 0.72f * MasterVis);
        RadarTicks.RedlineColor     = RadarTicks.NormalColor;
        ModularGaugeComponents::AppendPolarTickRing(Buffer, RadarTicks);

        RadialArcParameters RadarArc {};
        RadarArc.CenterX          = Ncx;
        RadarArc.CenterY          = Ncy;
        RadarArc.InnerRadiusPx    = 89.0f;
        RadarArc.OuterRadiusPx    = 93.0f;
        RadarArc.StartAngleRad    = -0.5f * PiConst;
        RadarArc.SweepAngleRad    = Dir * 2.0f * PiConst * RadarProg;
        RadarArc.HaloRadiusPx     = 6.0f;
        RadarArc.RoundCapsEnabled = true;
        RadarArc.StartColor       = ScaleTintAlpha(CobaltDeep, 0.45f * MasterVis);
        RadarArc.EndColor         = ScaleTintAlpha((RadarIdx == 1 && RadarProg > 0.78f) ? CrimsonNeon : CyanElectric, MasterVis);
        ModularGaugeComponents::AppendRadialArc(Buffer, RadarArc);

        char RadarPctBuf[12] {};
        std::snprintf(RadarPctBuf, sizeof(RadarPctBuf), "%02d%%", static_cast<int>(std::lround(RadarProg * 100.0f)));
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, RadarPctBuf, Ncx, Ncy - 6.0f, 25.0f,
            ScaleTintAlpha({ 0.96f, 0.99f, 1.0f, 1.0f }, MasterVis),
            TextHorizontalAlign::Center, 1.0f, 0.02f, 0.0f, {}, 0.90f);
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, (RadarProg >= 0.99f) ? "LOCKED" : "SYNCING", Ncx, Ncy + 20.0f, 10.5f,
            ScaleTintAlpha((RadarProg >= 0.99f) ? MintNominal : CyanElectric, MasterVis),
            TextHorizontalAlign::Center, 1.4f, 0.0f, 0.0f, {}, 0.88f);

        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, RadarTitles[RadarIdx], Ncx, 330.0f, 13.0f,
            ScaleTintAlpha(CyanElectric, MasterVis), TextHorizontalAlign::Center, 1.4f, 0.0f, 0.0f, {}, 0.88f);
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, RadarSub[RadarIdx], Ncx, 348.0f, 10.2f,
            ScaleTintAlpha({ 0.48f, 0.62f, 0.78f, 0.88f }, MasterVis), TextHorizontalAlign::Center, 1.0f, 0.0f, 0.0f, {}, 0.86f);
    }

    // Center Dual-Bus Optical Bridge directly on black between the two dials
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "COBALT  //  HYPER-OS  v4.2",
        640.0f, 84.0f, 18.5f, ScaleTintAlpha({ 0.96f, 0.99f, 1.0f, 1.0f }, MasterVis),
        TextHorizontalAlign::Center, 2.6f, 0.015f, 0.0f, {}, 0.90f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "DUAL-RADAR OPTICAL BUS & TELLTALE VERIFICATION",
        640.0f, 108.0f, 10.5f, ScaleTintAlpha({ 0.46f, 0.64f, 0.82f, 0.90f }, MasterVis),
        TextHorizontalAlign::Center, 1.5f, 0.0f, 0.0f, {}, 0.86f);

    const char* BusChecks[4] = {
        "HV BATTERY THERMAL",
        "DUAL-RADAR OPTICS",
        "TORQUE VECTORING",
        "ISO LAMP MATRIX",
    };
    for (int BIdx = 0; BIdx < 4; ++BIdx)
    {
        const float BProg = std::clamp((T - (0.28f + static_cast<float>(BIdx) * 0.30f)) / 0.32f, 0.0f, 1.0f);
        const bool  Done  = (BProg >= 1.0f);
        const float By    = 156.0f + static_cast<float>(BIdx) * 32.0f;

        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, BusChecks[BIdx], 446.0f, By, 12.6f,
            ScaleTintAlpha(Done ? RgbaColor{ 0.92f, 0.98f, 1.0f, 1.0f } : RgbaColor{ 0.42f, 0.56f, 0.72f, 0.86f }, MasterVis),
            TextHorizontalAlign::Left, 1.0f, 0.0f, 0.0f, {}, 0.88f);

        if (Done)
        {
            AppendCheckSymbol(Buffer, 804.0f, By, 9.0f, ScaleTintAlpha(MintNominal, MasterVis));
            ModularGaugeComponents::AppendCharacterRun(
                Buffer, Typeface, "OK", 836.0f, By, 12.0f,
                ScaleTintAlpha(MintNominal, MasterVis), TextHorizontalAlign::Right, 0.8f, 0.01f, 0.0f, {}, 0.88f);
        }
        else
        {
            ModularGaugeComponents::AppendCharacterRun(
                Buffer, Typeface, (BProg > 0.0f) ? "SYNC" : "WAIT", 836.0f, By, 11.5f,
                ScaleTintAlpha((BProg > 0.0f) ? CyanElectric : RgbaColor{ 0.34f, 0.46f, 0.60f, 0.80f }, MasterVis),
                TextHorizontalAlign::Right, 0.8f, 0.0f, 0.0f, {}, 0.86f);
        }
    }

    // Center Optical Link Beam expanding outward to both Left & Right Dials
    const float HalfSpan = 210.0f * RadarProg;
    ModularGaugeComponents::AppendOrientedBar(
        Buffer, 430.0f, 294.0f, 850.0f, 294.0f, 2.0f,
        ScaleTintAlpha({ 0.10f, 0.22f, 0.36f, 0.90f }, MasterVis), 1.0f, 0.0f);
    if (HalfSpan > 2.0f)
    {
        ModularGaugeComponents::AppendOrientedBar(
            Buffer, 640.0f - HalfSpan, 294.0f, 640.0f + HalfSpan, 294.0f, 2.4f,
            ScaleTintAlpha(CyanElectric, MasterVis), 1.0f, 5.5f);
    }

    // Bottom 8-Lamp ISO Automotive Wave Bulb-Check across pure black
    struct WaveLampSpec
    {
        uint8_t   Code;
        float     Sub;
        RgbaColor ActiveCol;
    };
    const WaveLampSpec WaveLamps[8] = {
        {  0u, 2.0f, CrimsonNeon },
        {  3u, 0.0f, CrimsonNeon },
        {  5u, 0.0f, { 1.00f, 0.66f, 0.14f, 1.0f } },
        {  6u, 0.0f, CrimsonNeon },
        {  0u, 0.0f, { 1.00f, 0.66f, 0.14f, 1.0f } },
        { 11u, 1.0f, { 1.00f, 0.66f, 0.14f, 1.0f } },
        { 22u, 0.0f, MintNominal },
        { 14u, 0.0f, CyanElectric },
    };
    for (int WIdx = 0; WIdx < 8; ++WIdx)
    {
        const float Wx     = 416.0f + static_cast<float>(WIdx) * 64.0f;
        const float LampT0 = 0.22f + static_cast<float>(WIdx) * 0.14f;
        const bool  Active = (T >= LampT0);
        const RgbaColor Col = Active
            ? ScaleTintAlpha(WaveLamps[WIdx].ActiveCol, MasterVis)
            : ScaleTintAlpha({ 0.14f, 0.22f, 0.32f, 0.65f }, MasterVis);
        ModularGaugeComponents::AppendComplicationMotif(
            Buffer, 28u, Wx, 412.0f, 28.0f, 28.0f, Col, Col, 0.0f,
            Active ? 0.75f : 0.0f, static_cast<float>(WaveLamps[WIdx].Code), WaveLamps[WIdx].Sub);
    }
}

void ReusableClusterWidgets::AppendGrandTourerStartupScreen(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          ElapsedBootSeconds)
{
    const float WidthF  = static_cast<float>(Buffer.QueryWidthPx());
    const float HeightF = static_cast<float>(Buffer.QueryHeightPx());
    const float T       = ElapsedBootSeconds;

    PanelBoxParameters PureBlack {};
    PureBlack.CenterX        = 0.5f * WidthF;
    PureBlack.CenterY        = 0.5f * HeightF;
    PureBlack.WidthPx        = WidthF;
    PureBlack.HeightPx       = HeightF;
    PureBlack.CornerRadiusPx = 18.0f;
    PureBlack.PrimaryColor   = { 0.0f, 0.0f, 0.0f, 1.0f };
    PureBlack.SecondaryColor = PureBlack.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, PureBlack);

    const float MasterVis = EvaluateSmoothStep01(0.04f, 0.26f, T) * (1.0f - EvaluateSmoothStep01(2.08f, 2.34f, T));
    if (MasterVis <= 0.005f)
    {
        return;
    }

    const RgbaColor IceBlue      { 0.24f, 0.58f, 1.00f, 1.00f };
    const RgbaColor TitaniumTint { 0.76f, 0.80f, 0.86f, 0.96f };
    const RgbaColor SlateDim     { 0.44f, 0.48f, 0.54f, 0.88f };
    const RgbaColor CrimsonRed   { 1.00f, 0.16f, 0.20f, 1.00f };
    const RgbaColor MintNominal  { 0.20f, 0.92f, 0.58f, 1.00f };

    // Center 10,000-RPM Titanium Bezel Silhouette & Sequential 11-Pip Ignition (0..9 white, 10 crimson)
    const float DialCx     = 0.5f * WidthF;
    const float DialCy     = 156.0f;
    const float PipSweep01 = EvaluateEaseInOutQuint(std::clamp((T - 0.06f) / 1.32f, 0.0f, 1.0f));

    RadialArcParameters BezelSilhouette {};
    BezelSilhouette.CenterX       = DialCx;
    BezelSilhouette.CenterY       = DialCy;
    BezelSilhouette.InnerRadiusPx = 68.0f;
    BezelSilhouette.OuterRadiusPx = 70.0f;
    BezelSilhouette.StartAngleRad = 90.0f * DegToRad;
    BezelSilhouette.SweepAngleRad = 300.0f * DegToRad;
    BezelSilhouette.StartColor    = ScaleTintAlpha({ 0.24f, 0.26f, 0.30f, 0.85f }, MasterVis);
    BezelSilhouette.EndColor      = BezelSilhouette.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, BezelSilhouette);

    if (PipSweep01 > 0.005f)
    {
        RadialArcParameters IceTrace {};
        IceTrace.CenterX          = DialCx;
        IceTrace.CenterY          = DialCy;
        IceTrace.InnerRadiusPx    = 61.5f;
        IceTrace.OuterRadiusPx    = 64.0f;
        IceTrace.StartAngleRad    = 90.0f * DegToRad;
        IceTrace.SweepAngleRad    = 300.0f * DegToRad * PipSweep01;
        IceTrace.HaloRadiusPx     = 5.5f;
        IceTrace.RoundCapsEnabled = true;
        IceTrace.StartColor       = ScaleTintAlpha(IceBlue, 0.35f * MasterVis);
        IceTrace.EndColor         = ScaleTintAlpha((PipSweep01 > 0.90f) ? CrimsonRed : IceBlue, MasterVis);
        ModularGaugeComponents::AppendRadialArc(Buffer, IceTrace);
    }

    for (int PipIdx = 0; PipIdx <= 10; ++PipIdx)
    {
        const float Frac = static_cast<float>(PipIdx) / 10.0f;
        const bool  Lit  = (PipSweep01 >= Frac);
        const float Ang  = (90.0f + static_cast<float>(PipIdx) * 30.0f) * DegToRad;
        const RgbaColor PCol = Lit
            ? ScaleTintAlpha((PipIdx == 10) ? CrimsonRed : RgbaColor{ 0.98f, 0.99f, 1.0f, 1.0f }, MasterVis)
            : ScaleTintAlpha({ 0.20f, 0.22f, 0.26f, 0.70f }, MasterVis);
        ModularGaugeComponents::AppendOrientedBar(
            Buffer,
            DialCx + std::cos(Ang) * 73.0f, DialCy + std::sin(Ang) * 73.0f,
            DialCx + std::cos(Ang) * 81.0f, DialCy + std::sin(Ang) * 81.0f,
            2.6f, PCol, 0.9f, Lit ? 4.5f : 0.0f);
    }

    // Ice-Blue / White Calibration Sword Needle inside startup crest
    const float NeedleAng = (90.0f + 300.0f * PipSweep01) * DegToRad;
    ModularGaugeComponents::AppendOrientedBar(
        Buffer,
        DialCx + std::cos(NeedleAng) * 14.0f, DialCy + std::sin(NeedleAng) * 14.0f,
        DialCx + std::cos(NeedleAng) * 60.0f, DialCy + std::sin(NeedleAng) * 60.0f,
        3.6f, ScaleTintAlpha(IceBlue, 0.85f * MasterVis), 1.6f, 6.5f);
    ModularGaugeComponents::AppendOrientedBar(
        Buffer,
        DialCx + std::cos(NeedleAng) * 14.0f, DialCy + std::sin(NeedleAng) * 14.0f,
        DialCx + std::cos(NeedleAng) * 61.0f, DialCy + std::sin(NeedleAng) * 61.0f,
        1.8f, ScaleTintAlpha({ 0.98f, 0.99f, 1.0f, 1.0f }, MasterVis), 0.8f, 1.5f);

    char RpmTestBuf[16] {};
    std::snprintf(RpmTestBuf, sizeof(RpmTestBuf), "%d", static_cast<int>(std::lround(PipSweep01 * 10.0f)));
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, RpmTestBuf, DialCx, DialCy - 4.0f, 22.0f,
        ScaleTintAlpha({ 0.98f, 0.99f, 1.0f, 1.0f }, MasterVis), TextHorizontalAlign::Center, 0.0f, 0.02f, 0.0f, {}, 0.90f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "x1000", DialCx, DialCy + 18.0f, 9.2f,
        ScaleTintAlpha(SlateDim, MasterVis), TextHorizontalAlign::Center, 0.8f, 0.0f, 0.0f, {}, 0.86f);

    // Symmetrical Left & Right Quad-Wing Fluid & Fuel Sensor Self-Checks
    struct WingDiagStation
    {
        const char* Title;
        const char* Spec;
        float       PosX;
        float       PosY;
        bool        LeftAligned;
    };
    const WingDiagStation WingStations[4] = {
        { "COOLANT CIRCUIT", "100-265^F",   168.0f, 118.0f, true  },
        { "FUEL CELL LEVEL", "RESERVE 1/1", 168.0f, 200.0f, true  },
        { "DRY-SUMP TEMP",   "100-320^F",  1112.0f, 118.0f, false },
        { "OIL RAIL PRESS",  "0-800 kPa",  1112.0f, 200.0f, false },
    };

    for (int WingIdx = 0; WingIdx < 4; ++WingIdx)
    {
        const float WProg = std::clamp((T - (0.24f + static_cast<float>(WingIdx) * 0.28f)) / 0.34f, 0.0f, 1.0f);
        const bool  Done  = (WProg >= 1.0f);
        const auto& Ws    = WingStations[WingIdx];
        const auto  Align = Ws.LeftAligned ? TextHorizontalAlign::Left : TextHorizontalAlign::Right;

        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, Ws.Title, Ws.PosX, Ws.PosY, 12.8f,
            ScaleTintAlpha(Done ? RgbaColor{ 0.96f, 0.98f, 1.0f, 1.0f } : TitaniumTint, MasterVis),
            Align, 1.1f, 0.008f, 0.0f, {}, 0.88f);
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, Done ? "NOMINAL  //  OK" : Ws.Spec, Ws.PosX, Ws.PosY + 20.0f, 10.6f,
            ScaleTintAlpha(Done ? MintNominal : IceBlue, MasterVis),
            Align, 0.9f, 0.0f, 0.0f, {}, 0.86f);

        const float BarX0 = Ws.LeftAligned ? Ws.PosX : (Ws.PosX - 210.0f);
        const float BarX1 = Ws.LeftAligned ? (Ws.PosX + 210.0f) : Ws.PosX;
        ModularGaugeComponents::AppendOrientedBar(
            Buffer, BarX0, Ws.PosY + 36.0f, BarX1, Ws.PosY + 36.0f, 2.0f,
            ScaleTintAlpha({ 0.16f, 0.18f, 0.22f, 0.90f }, MasterVis), 1.0f, 0.0f);
        if (WProg > 0.01f)
        {
            const float FillEnd = Ws.LeftAligned
                ? (BarX0 + 210.0f * WProg)
                : (BarX1 - 210.0f * WProg);
            ModularGaugeComponents::AppendOrientedBar(
                Buffer, Ws.LeftAligned ? BarX0 : FillEnd, Ws.PosY + 36.0f,
                Ws.LeftAligned ? FillEnd : BarX1, Ws.PosY + 36.0f,
                2.4f, ScaleTintAlpha(Done ? TitaniumTint : IceBlue, MasterVis), 1.0f, 3.5f);
        }
    }

    // Center GT Inscription & Bottom Precision Sweep Progress
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "GT-CHRONO  //  10K ATMOSPHERIC OS  v4.2",
        DialCx, 286.0f, 18.0f, ScaleTintAlpha({ 0.97f, 0.98f, 1.0f, 1.0f }, MasterVis),
        TextHorizontalAlign::Center, 2.8f, 0.014f, 0.0f, {}, 0.90f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "BRUSHED TITANIUM CENTRAL TACHOMETER  &  QUAD FLUID TELEMETRY",
        DialCx, 311.0f, 10.8f, ScaleTintAlpha(SlateDim, MasterVis),
        TextHorizontalAlign::Center, 1.8f, 0.0f, 0.0f, {}, 0.86f);

    const float BootProg01 = EvaluateSmoothStep01(0.14f, 1.82f, T);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface,
        (BootProg01 >= 0.99f) ? "QUAD-WING SENSORS VERIFIED  //  LOADING 10K TACHOMETER" : "CALIBRATING 10,000 RPM STEPPER & FLUID TRANSDUCERS...",
        DialCx, 396.0f, 11.4f, ScaleTintAlpha((BootProg01 >= 0.99f) ? MintNominal : IceBlue, MasterVis),
        TextHorizontalAlign::Center, 1.6f, 0.0f, 0.0f, {}, 0.88f);

    ModularGaugeComponents::AppendOrientedBar(
        Buffer, 210.0f, 420.0f, WidthF - 210.0f, 420.0f, 2.0f,
        ScaleTintAlpha({ 0.15f, 0.17f, 0.21f, 0.90f }, MasterVis), 1.0f, 0.0f);
    if (BootProg01 > 0.005f)
    {
        ModularGaugeComponents::AppendOrientedBar(
            Buffer, 210.0f, 420.0f, 210.0f + (WidthF - 420.0f) * BootProg01, 420.0f, 2.4f,
            ScaleTintAlpha(IceBlue, MasterVis), 1.0f, 5.0f);
    }
}

void ReusableClusterWidgets::AppendThemeStartupScreen(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    ClusterDesignTheme             ThemeVariant,
    float                          ElapsedBootSeconds)
{
    switch (ThemeVariant)
    {
        case ClusterDesignTheme::SportChronoGForce:
            AppendSportChronoStartupScreen(Buffer, Typeface, ElapsedBootSeconds);
            break;

        case ClusterDesignTheme::ApexHockeyRibbon:
            AppendTrackRibbonStartupScreen(Buffer, Typeface, ElapsedBootSeconds);
            break;

        case ClusterDesignTheme::LuxuryFiligreeMedallion:
            AppendHorologicalStartupScreen(Buffer, Typeface, ElapsedBootSeconds);
            break;

        case ClusterDesignTheme::CobaltDualDialShowcase:
            AppendCobaltDualStartupScreen(Buffer, Typeface, ElapsedBootSeconds);
            break;

        case ClusterDesignTheme::GrandTourerQuadWing:
        default:
            AppendGrandTourerStartupScreen(Buffer, Typeface, ElapsedBootSeconds);
            break;
    }
}

void ReusableClusterWidgets::AppendClusterEmergenceVeil(
    InstrumentPrimitiveBuffer& Buffer,
    ClusterDesignTheme         ThemeVariant,
    float                      ClusterReveal01)
{
    if (ClusterReveal01 >= 0.998f)
    {
        return;
    }

    const float WidthF    = static_cast<float>(Buffer.QueryWidthPx());
    const float HeightF   = static_cast<float>(Buffer.QueryHeightPx());
    const float VeilAlpha = std::clamp(1.0f - ClusterReveal01, 0.0f, 1.0f);

    PanelBoxParameters EmergenceCurtain {};
    EmergenceCurtain.CenterX        = 0.5f * WidthF;
    EmergenceCurtain.CenterY        = 0.5f * HeightF;
    EmergenceCurtain.WidthPx        = WidthF;
    EmergenceCurtain.HeightPx       = HeightF;
    EmergenceCurtain.CornerRadiusPx = (ThemeVariant == ClusterDesignTheme::ApexHockeyRibbon) ? 14.0f : 18.0f;
    EmergenceCurtain.PrimaryColor   = { 0.0f, 0.0f, 0.0f, VeilAlpha };
    EmergenceCurtain.SecondaryColor = EmergenceCurtain.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, EmergenceCurtain);
}

} // namespace Frontier::Components::Instrumentation
