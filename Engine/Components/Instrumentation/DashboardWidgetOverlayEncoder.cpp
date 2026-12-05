/*============================================================================================================================================
                                                 DASHBOARDWIDGETOVERLAYENCODER.CPP
============================================================================================================================================*/
// 🧩 Modular GPU encoder for physical 3D Dashboard Surface 4: Watch-Ultra Complications, Bento Cards & 1-5s Self-Destructing Popups

#include "Engine/Components/Instrumentation/DashboardWidgetOverlayEncoder.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Frontier::Components::Instrumentation
{

namespace
{

constexpr float PiVal    = 3.14159265359f;
constexpr float DegToRad = PiVal / 180.0f;

float SmoothStep01(float T) noexcept
{
    const float C = std::clamp(T, 0.0f, 1.0f);
    return C * C * (3.0f - 2.0f * C);
}

RgbaColor LerpRgba(const RgbaColor& A, const RgbaColor& B, float T) noexcept
{
    const float C = std::clamp(T, 0.0f, 1.0f);
    return {
        A.Red   + (B.Red   - A.Red)   * C,
        A.Green + (B.Green - A.Green) * C,
        A.Blue  + (B.Blue  - A.Blue)  * C,
        A.Alpha + (B.Alpha - A.Alpha) * C,
    };
}

void AppendLineCapsule(
    InstrumentPrimitiveBuffer& Buffer,
    float                      Ax,
    float                      Ay,
    float                      Bx,
    float                      By,
    float                      ThicknessPx,
    const RgbaColor&           Tint,
    float                      HaloPx = 0.0f)
{
    const float Dx  = Bx - Ax;
    const float Dy  = By - Ay;
    const float Len = std::hypot(Dx, Dy);
    if (Len < 0.2f)
    {
        return;
    }

    PanelBoxParameters Seg {};
    Seg.CenterX         = 0.5f * (Ax + Bx);
    Seg.CenterY         = 0.5f * (Ay + By);
    Seg.WidthPx         = Len + ThicknessPx;
    Seg.HeightPx        = ThicknessPx;
    Seg.RotationRadians = std::atan2(Dy, Dx);
    Seg.CornerRadiusPx  = 0.5f * ThicknessPx;
    Seg.HaloRadiusPx    = HaloPx;
    Seg.PrimaryColor    = Tint;
    Seg.SecondaryColor  = Tint;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Seg);
}

//------------------------------------------------------------------------------------------------------------------------
//                                  8 PRECISION WATCH-ULTRA AUTOMOTIVE COMPLICATIONS
//------------------------------------------------------------------------------------------------------------------------

void AppendLiquidFuelComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading,
    bool                            CompactLiterScale = false)
{
    const float Fuel01  = std::clamp(Reading.FuelFraction01, 0.0f, 1.0f);
    const float Liters  = CompactLiterScale ? (0.4f + Fuel01 * 1.4f) : (Fuel01 * 62.0f);
    const float Fluid01 = CompactLiterScale ? std::clamp(Fuel01 * 0.64f, 0.14f, 0.52f) : Fuel01;

    // 1. Sub-pixel multi-layer sloshing liquid sphere (Category 12 Variant 1)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 1u, Cx, Cy, Radius * 2.0f, Radius * 2.0f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f },
        0.0f, Fluid01, static_cast<float>(Reading.ElapsedSeconds) * 2.2f);

    // 2. Sculpted smooth white teardrop silhouette at top (Category 12 Variant 2)
    const RgbaColor DropTint = (Fuel01 <= 0.16f)
        ? RgbaColor{ 1.00f, 0.68f, 0.24f, 1.0f }
        : RgbaColor{ 0.98f, 0.99f, 1.00f, 1.0f };
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 2u, Cx, Cy - Radius * 0.52f, Radius * 0.34f, Radius * 0.36f, DropTint);

    // 3. Crisp bold fluid/fuel volume readout ('1.2L' / '42.2L')
    char VolStr[20] {};
    std::snprintf(VolStr, sizeof(VolStr), "%0.1fL", Liters);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, VolStr, Cx, Cy - Radius * (CompactLiterScale ? 0.04f : -0.04f), Radius * 0.35f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 1.4f, 0.04f, 0.45f, { 0.02f, 0.08f, 0.14f, 0.95f }, 1.00f);
}

void AppendDarkComplicationBase(
    InstrumentPrimitiveBuffer& Buffer,
    float                      Cx,
    float                      Cy,
    float                      Radius,
    RgbaColor                  FillColor = { 0.055f, 0.060f, 0.072f, 0.98f },
    RgbaColor                  RimColor  = { 0.16f,  0.18f,  0.22f,  0.72f })
{
    PanelBoxParameters Dial {};
    Dial.CenterX           = Cx;
    Dial.CenterY           = Cy;
    Dial.WidthPx           = Radius * 1.94f;
    Dial.HeightPx          = Radius * 1.94f;
    Dial.CornerRadiusPx    = Radius * 0.97f;
    Dial.BorderThicknessPx = 1.2f;
    Dial.PrimaryColor      = FillColor;
    Dial.SecondaryColor    = RimColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Dial);
}

void AppendWorldTimerRomanComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading)
{
    for (int I = 0; I < 60; ++I)
    {
        const float Ang   = static_cast<float>(I) * 6.0f * DegToRad - 0.5f * PiVal;
        const bool  Major = (I % 5 == 0);
        const float R0    = Radius * (Major ? 0.78f : 0.83f);
        const float R1    = Radius * 0.92f;
        AppendLineCapsule(
            Buffer,
            Cx + std::cos(Ang) * R0, Cy + std::sin(Ang) * R0,
            Cx + std::cos(Ang) * R1, Cy + std::sin(Ang) * R1,
            Major ? 1.85f : 1.15f,
            Major ? RgbaColor{ 0.97f, 0.98f, 1.00f, 0.98f } : RgbaColor{ 0.72f, 0.75f, 0.82f, 0.86f });
    }

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "LON", Cx, Cy - Radius * 0.52f, Radius * 0.21f,
        { 0.92f, 0.94f, 0.98f, 0.96f }, TextHorizontalAlign::Center, 0.7f, 0.03f, 0.0f, {}, 0.96f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "III", Cx + Radius * 0.54f, Cy, Radius * 0.22f,
        { 0.98f, 0.99f, 1.00f, 0.98f }, TextHorizontalAlign::Center, 0.8f, 0.02f, 0.0f, {}, 0.96f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "VI", Cx, Cy + Radius * 0.54f, Radius * 0.22f,
        { 0.98f, 0.99f, 1.00f, 0.98f }, TextHorizontalAlign::Center, 0.8f, 0.02f, 0.0f, {}, 0.96f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "IX", Cx - Radius * 0.54f, Cy, Radius * 0.22f,
        { 0.98f, 0.99f, 1.00f, 0.98f }, TextHorizontalAlign::Center, 0.8f, 0.02f, 0.0f, {}, 0.96f);

    // 18k champagne-gold hour (~10:30) & minute (~7:35) hands + hollow gold center pivot
    const float ElapsedMin = static_cast<float>(Reading.ElapsedSeconds) * 0.05f;
    const float HourAng    = -2.35f + ElapsedMin * 0.0833f;
    const float MinAng     =  2.32f + ElapsedMin;
    const RgbaColor GoldTint { 0.95f, 0.70f, 0.20f, 1.0f };

    AppendLineCapsule(
        Buffer,
        Cx, Cy,
        Cx + std::cos(HourAng) * Radius * 0.48f, Cy + std::sin(HourAng) * Radius * 0.48f,
        Radius * 0.090f, GoldTint, 1.5f);
    AppendLineCapsule(
        Buffer,
        Cx, Cy,
        Cx + std::cos(MinAng) * Radius * 0.78f, Cy + std::sin(MinAng) * Radius * 0.78f,
        Radius * 0.072f, GoldTint, 1.5f);

    PanelBoxParameters Pivot {};
    Pivot.CenterX        = Cx;
    Pivot.CenterY        = Cy;
    Pivot.WidthPx        = Radius * 0.24f;
    Pivot.HeightPx       = Radius * 0.24f;
    Pivot.CornerRadiusPx = Radius * 0.12f;
    Pivot.PrimaryColor   = GoldTint;
    Pivot.SecondaryColor = GoldTint;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Pivot);

    Pivot.WidthPx        = Radius * 0.11f;
    Pivot.HeightPx       = Radius * 0.11f;
    Pivot.CornerRadiusPx = Radius * 0.055f;
    Pivot.PrimaryColor   = { 0.03f, 0.03f, 0.04f, 1.0f };
    Pivot.SecondaryColor = Pivot.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Pivot);
}

void AppendDualCrescentSplitComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading)
{
    const float Top01 = std::clamp(0.69f + 0.12f * (Reading.FuelFraction01 - 0.5714f), 0.18f, 0.96f);
    const float Bot01 = std::clamp(0.81f - 0.16f * Reading.Throttle01 + 0.10f * Reading.Brake01, 0.22f, 0.98f);

    char TopStr[16] {};
    char BotStr[16] {};
    std::snprintf(TopStr, sizeof(TopStr), "%d%%", static_cast<int>(std::lround(Top01 * 100.0f)));
    std::snprintf(BotStr, sizeof(BotStr), "%d%%", static_cast<int>(std::lround(Bot01 * 100.0f)));

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, TopStr, Cx, Cy - Radius * 0.56f, Radius * 0.29f,
        { 0.98f, 0.99f, 1.00f, 1.0f }, TextHorizontalAlign::Center, 1.0f, 0.025f, 0.0f, {}, 0.98f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, BotStr, Cx, Cy + Radius * 0.56f, Radius * 0.29f,
        { 0.98f, 0.99f, 1.00f, 1.0f }, TextHorizontalAlign::Center, 1.0f, 0.025f, 0.0f, {}, 0.98f);

    // Upper bowl crescent (opens upward; right-to-bottom 69% lit mint-cyan, left 31% dark slate)
    const float SpanA = PiVal - 0.56f;
    RadialArcParameters UpBg {};
    UpBg.CenterX          = Cx;
    UpBg.CenterY          = Cy - Radius * 0.57f;
    UpBg.InnerRadiusPx    = Radius * 0.40f;
    UpBg.OuterRadiusPx    = Radius * 0.54f;
    UpBg.StartAngleRad    = 0.28f;
    UpBg.SweepAngleRad    = SpanA;
    UpBg.RoundCapsEnabled = true;
    UpBg.StartColor       = { 0.20f, 0.26f, 0.28f, 0.96f };
    UpBg.EndColor         = UpBg.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, UpBg);

    RadialArcParameters UpLit = UpBg;
    UpLit.StartAngleRad = 0.28f;
    UpLit.SweepAngleRad = SpanA * Top01;
    UpLit.StartColor    = { 0.34f, 0.96f, 0.78f, 1.0f };
    UpLit.EndColor      = { 0.48f, 0.99f, 0.86f, 1.0f };
    ModularGaugeComponents::AppendRadialArc(Buffer, UpLit);

    // Signature dark-collared mint indicator bead near bottom-left end of lit upper crescent
    const float BeadAng = UpLit.StartAngleRad + UpLit.SweepAngleRad;
    const float MeanR   = 0.5f * (UpBg.InnerRadiusPx + UpBg.OuterRadiusPx);
    const float Bx      = UpBg.CenterX + std::cos(BeadAng) * MeanR;
    const float By      = UpBg.CenterY + std::sin(BeadAng) * MeanR;
    PanelBoxParameters Bead {};
    Bead.CenterX        = Bx;
    Bead.CenterY        = By;
    Bead.WidthPx        = Radius * 0.20f;
    Bead.HeightPx       = Radius * 0.20f;
    Bead.CornerRadiusPx = Radius * 0.10f;
    Bead.PrimaryColor   = { 0.03f, 0.03f, 0.04f, 1.0f };
    Bead.SecondaryColor = Bead.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Bead);
    Bead.WidthPx        = Radius * 0.13f;
    Bead.HeightPx       = Radius * 0.13f;
    Bead.CornerRadiusPx = Radius * 0.065f;
    Bead.PrimaryColor   = { 0.44f, 0.98f, 0.84f, 1.0f };
    Bead.SecondaryColor = Bead.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Bead);

    // Lower inverted arch crescent (opens downward; left-to-right 81% lit lime-chartreuse + collared lime bead)
    RadialArcParameters LoBg {};
    LoBg.CenterX          = Cx;
    LoBg.CenterY          = Cy + Radius * 0.57f;
    LoBg.InnerRadiusPx    = Radius * 0.40f;
    LoBg.OuterRadiusPx    = Radius * 0.54f;
    LoBg.StartAngleRad    = PiVal + 0.28f;
    LoBg.SweepAngleRad    = SpanA;
    LoBg.RoundCapsEnabled = true;
    LoBg.StartColor       = { 0.22f, 0.26f, 0.18f, 0.96f };
    LoBg.EndColor         = LoBg.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, LoBg);

    RadialArcParameters LoLit = LoBg;
    LoLit.SweepAngleRad = SpanA * Bot01;
    LoLit.StartColor    = { 0.72f, 0.96f, 0.24f, 1.0f };
    LoLit.EndColor      = { 0.88f, 0.99f, 0.36f, 1.0f };
    ModularGaugeComponents::AppendRadialArc(Buffer, LoLit);

    const float LoBeadA = LoLit.StartAngleRad + LoLit.SweepAngleRad;
    Bead.CenterX        = LoBg.CenterX + std::cos(LoBeadA) * MeanR;
    Bead.CenterY        = LoBg.CenterY + std::sin(LoBeadA) * MeanR;
    Bead.WidthPx        = Radius * 0.20f;
    Bead.HeightPx       = Radius * 0.20f;
    Bead.CornerRadiusPx = Radius * 0.10f;
    Bead.PrimaryColor   = { 0.03f, 0.03f, 0.04f, 1.0f };
    Bead.SecondaryColor = Bead.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Bead);
    Bead.WidthPx        = Radius * 0.13f;
    Bead.HeightPx       = Radius * 0.13f;
    Bead.CornerRadiusPx = Radius * 0.065f;
    Bead.PrimaryColor   = { 0.88f, 0.98f, 0.28f, 1.0f };
    Bead.SecondaryColor = Bead.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Bead);
}

void AppendSegmentedDurationComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading)
{
    AppendDarkComplicationBase(Buffer, Cx, Cy, Radius);

    // Recessed dark-charcoal 360-deg outer track groove + asymmetric 130-deg 8-block active window (top -> 4 o'clock)
    RadialArcParameters Groove {};
    Groove.CenterX           = Cx;
    Groove.CenterY           = Cy;
    Groove.InnerRadiusPx     = Radius * 0.76f;
    Groove.OuterRadiusPx     = Radius * 0.93f;
    Groove.StartAngleRad     = 0.0f;
    Groove.SweepAngleRad     = 2.0f * PiVal;
    Groove.StartColor        = { 0.12f, 0.13f, 0.16f, 0.98f };
    Groove.EndColor          = Groove.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, Groove);

    static constexpr float SpanDeg[8] { 18.0f, 14.0f, 22.0f, 13.0f, 20.0f, 14.0f, 18.0f, 13.0f };
    static constexpr RgbaColor SegPalette[8] {
        { 0.36f, 0.76f, 0.99f, 1.0f },
        { 0.26f, 0.44f, 0.92f, 1.0f },
        { 0.48f, 0.84f, 1.00f, 1.0f },
        { 0.24f, 0.32f, 0.82f, 1.0f },
        { 0.34f, 0.68f, 0.98f, 1.0f },
        { 0.48f, 0.86f, 1.00f, 1.0f },
        { 0.28f, 0.56f, 0.96f, 1.0f },
        { 0.44f, 0.82f, 0.99f, 1.0f },
    };

    float CursorDeg = -96.0f;
    for (int S = 0; S < 8; ++S)
    {
        RadialArcParameters Seg {};
        Seg.CenterX          = Cx;
        Seg.CenterY          = Cy;
        Seg.InnerRadiusPx    = Radius * 0.77f;
        Seg.OuterRadiusPx    = Radius * 0.92f;
        Seg.StartAngleRad    = (CursorDeg + 1.1f) * DegToRad;
        Seg.SweepAngleRad    = (SpanDeg[S] - 2.2f) * DegToRad;
        Seg.RoundCapsEnabled = false;
        Seg.StartColor       = SegPalette[S];
        Seg.EndColor         = SegPalette[S];
        ModularGaugeComponents::AppendRadialArc(Buffer, Seg);
        CursorDeg += SpanDeg[S];
    }

    // 48 fine inner chapter ticks
    for (int T = 0; T < 48; ++T)
    {
        const float Ang = static_cast<float>(T) * 7.5f * DegToRad - 0.5f * PiVal;
        AppendLineCapsule(
            Buffer,
            Cx + std::cos(Ang) * Radius * 0.62f, Cy + std::sin(Ang) * Radius * 0.62f,
            Cx + std::cos(Ang) * Radius * 0.69f, Cy + std::sin(Ang) * Radius * 0.69f,
            1.15f, { 0.42f, 0.46f, 0.54f, 0.84f });
    }

    const int TotalMin = std::max(45, static_cast<int>(std::lround(Reading.EstimatedRangeKm * 1.44f)));
    char HStr[12] {};
    char MStr[12] {};
    std::snprintf(HStr, sizeof(HStr), "%dh", TotalMin / 60);
    std::snprintf(MStr, sizeof(MStr), "%02dm", TotalMin % 60);

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, HStr, Cx, Cy - Radius * 0.14f, Radius * 0.31f,
        { 0.72f, 0.94f, 1.00f, 1.0f }, TextHorizontalAlign::Center, 1.1f, 0.025f, 0.0f, {}, 0.98f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, MStr, Cx, Cy + Radius * 0.20f, Radius * 0.25f,
        { 0.64f, 0.72f, 0.82f, 0.96f }, TextHorizontalAlign::Center, 0.8f, 0.025f, 0.0f, {}, 0.96f);
}

void AppendBiometricHeartComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading)
{
    // Warm crimson radial glow dial (Category 12 Variant 18, ParamA = 0)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 18u, Cx, Cy, Radius * 2.0f, Radius * 2.0f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, 0.0f, 0.0f);

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "BPM", Cx, Cy - Radius * 0.52f, Radius * 0.20f,
        { 0.58f, 0.58f, 0.62f, 0.96f }, TextHorizontalAlign::Center, 0.6f, 0.03f, 0.0f, {}, 0.96f);

    const float GLoad = std::hypot(Reading.LongitudinalG, Reading.LateralG);
    const int   Bpm   = 72 + static_cast<int>(std::lround(Reading.Throttle01 * 14.0f + GLoad * 8.0f));
    char BpmStr[12] {};
    std::snprintf(BpmStr, sizeof(BpmStr), "%d", Bpm);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, BpmStr, Cx, Cy - Radius * 0.08f, Radius * 0.42f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 1.3f, 0.03f, 0.0f, {}, 1.00f);

    // Analytic coral-red outlined heart (Category 12 Variant 18, ParamA = 1)
    const float BeatScale = 1.0f + 0.06f * std::max(0.0f, std::sin(static_cast<float>(Reading.ElapsedSeconds) * 7.5f));
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 18u, Cx, Cy + Radius * 0.46f, Radius * 0.54f * BeatScale, Radius * 0.54f * BeatScale,
        { 0.99f, 0.26f, 0.30f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, 0.0f, 1.0f);
}

void AppendVioletSectorPieComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading)
{
    const float Sweep01 = std::clamp(0.625f + 0.08f * std::sin(static_cast<float>(Reading.ElapsedSeconds) * 0.45f), 0.15f, 0.92f);
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 19u, Cx, Cy, Radius * 2.0f, Radius * 2.0f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, 0.0f, Sweep01);
}

void AppendGradientTempArcComplication(
    InstrumentPrimitiveBuffer&         Buffer,
    const ProceduralTypefaceSheet&     Typeface,
    float                              Cx,
    float                              Cy,
    float                              Radius,
    const HmiInteractiveConfiguration& Configuration)
{
    const float AmbientC = Configuration.DriverTempCelsius - 10.5f;
    const float BeadPos  = std::clamp(0.09f + (AmbientC - 10.0f) / 38.0f, 0.05f, 0.88f);
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 20u, Cx, Cy, Radius * 2.0f, Radius * 2.0f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, 0.0f, BeadPos);

    char TempStr[12] {};
    std::snprintf(TempStr, sizeof(TempStr), "%d", static_cast<int>(std::lround(AmbientC)));
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, TempStr, Cx, Cy - Radius * 0.04f, Radius * 0.43f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 1.3f, 0.03f, 0.0f, {}, 1.00f);

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "C^", Cx + Radius * 0.04f, Cy + Radius * 0.54f, Radius * 0.25f,
        { 0.64f, 0.84f, 0.94f, 0.96f }, TextHorizontalAlign::Center, 0.8f, 0.02f, 0.0f, {}, 0.96f);
}

void AppendIsometricCubeComplication(
    InstrumentPrimitiveBuffer& Buffer,
    float                      Cx,
    float                      Cy,
    float                      Radius)
{
    struct RingSeg { float StartDeg; float SweepDeg; RgbaColor StartCol; RgbaColor EndCol; };
    const RingSeg Segs[3] {
        { -87.0f, 115.0f, { 0.34f, 0.46f, 0.66f, 0.98f }, { 0.40f, 0.36f, 0.72f, 0.98f } }, // Top-right slate-blue -> periwinkle
        {  34.0f, 112.0f, { 0.68f, 0.42f, 0.98f, 1.00f }, { 0.50f, 0.28f, 0.90f, 1.00f } }, // Bottom electric violet-lavender
        { 152.0f, 115.0f, { 0.36f, 0.26f, 0.64f, 0.98f }, { 0.22f, 0.24f, 0.32f, 0.96f } }, // Top-left indigo -> dark slate
    };
    for (const RingSeg& S : Segs)
    {
        RadialArcParameters Arc {};
        Arc.CenterX          = Cx;
        Arc.CenterY          = Cy;
        Arc.InnerRadiusPx    = Radius * 0.70f;
        Arc.OuterRadiusPx    = Radius * 0.92f;
        Arc.StartAngleRad    = S.StartDeg * DegToRad;
        Arc.SweepAngleRad    = S.SweepDeg * DegToRad;
        Arc.RoundCapsEnabled = false;
        Arc.StartColor       = S.StartCol;
        Arc.EndColor         = S.EndCol;
        ModularGaugeComponents::AppendRadialArc(Buffer, Arc);
    }

    // Analytic 3D Isometric White Faceted Cube with Y-Seams & Top Stripe (Category 12 Variant 21)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 21u, Cx, Cy + Radius * 0.02f, Radius * 1.08f, Radius * 1.08f,
        { 1.0f, 1.0f, 1.0f, 1.0f });
}

void AppendNextHorizonScheduleComplication(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          Cx,
    float                          Cy,
    float                          Radius)
{
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "NEXT", Cx, Cy - Radius * 0.48f, Radius * 0.23f,
        { 0.84f, 0.86f, 0.90f, 0.96f }, TextHorizontalAlign::Center, 0.7f, 0.03f, 0.0f, {}, 0.96f);

    // Golden-amber horizon lip + lower D-vessel (Category 12 Variant 22, ParamA = 0)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 22u, Cx, Cy + Radius * 0.04f, Radius * 2.02f, Radius * 2.02f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, 0.0f, 0.0f);

    const RgbaColor EspressoDark { 0.07f, 0.05f, 0.02f, 0.98f };
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "15:30", Cx, Cy + Radius * 0.21f, Radius * 0.29f,
        EspressoDark, TextHorizontalAlign::Center, 1.1f, 0.025f, 0.0f, {}, 0.98f);

    // '12' on left + solid person silhouette on right inside lower amber vessel (Variant 22, ParamA = 1)
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "12", Cx - Radius * 0.13f, Cy + Radius * 0.56f, Radius * 0.23f,
        EspressoDark, TextHorizontalAlign::Center, 0.9f, 0.02f, 0.0f, {}, 0.98f);
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 22u, Cx + Radius * 0.15f, Cy + Radius * 0.56f, Radius * 0.30f, Radius * 0.30f,
        EspressoDark, EspressoDark, 0.0f, 1.0f);
}

void AppendSevenNodeSkierComplication(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          Cx,
    float                          Cy,
    float                          Radius)
{
    // Connecting chain wire behind the 7 circular nodes (5 lit cyan span + 2 dim teal span)
    RadialArcParameters ChainDim {};
    ChainDim.CenterX       = Cx;
    ChainDim.CenterY       = Cy;
    ChainDim.InnerRadiusPx = Radius * 0.72f;
    ChainDim.OuterRadiusPx = Radius * 0.76f;
    ChainDim.StartAngleRad = -198.0f * DegToRad;
    ChainDim.SweepAngleRad =  216.0f * DegToRad;
    ChainDim.StartColor    = { 0.12f, 0.32f, 0.40f, 0.90f };
    ChainDim.EndColor      = ChainDim.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, ChainDim);

    RadialArcParameters ChainLit = ChainDim;
    ChainLit.SweepAngleRad = 144.0f * DegToRad;
    ChainLit.StartColor    = { 0.36f, 0.88f, 0.99f, 0.96f };
    ChainLit.EndColor      = ChainLit.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, ChainLit);

    // 7-node circular cyan ring chain arching across top 216 deg
    for (int N = 0; N < 7; ++N)
    {
        const float Ang  = (-198.0f + static_cast<float>(N) * 36.0f) * DegToRad;
        const float Nx   = Cx + std::cos(Ang) * Radius * 0.74f;
        const float Ny   = Cy + std::sin(Ang) * Radius * 0.74f;
        const bool  Lit  = (N < 5);
        const RgbaColor Col = Lit
            ? RgbaColor{ 0.42f, 0.92f, 1.00f, 1.0f }
            : RgbaColor{ 0.14f, 0.36f, 0.44f, 0.94f };

        PanelBoxParameters Node {};
        Node.CenterX           = Nx;
        Node.CenterY           = Ny;
        Node.WidthPx           = Radius * 0.25f;
        Node.HeightPx          = Radius * 0.25f;
        Node.CornerRadiusPx    = Radius * 0.125f;
        Node.BorderThicknessPx = Radius * 0.052f;
        Node.PrimaryColor      = { 0.03f, 0.04f, 0.05f, 1.0f };
        Node.SecondaryColor    = Col;
        ModularGaugeComponents::AppendRoundedPanel(Buffer, Node);
    }

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "5/7", Cx, Cy - Radius * 0.18f, Radius * 0.30f,
        { 0.96f, 0.99f, 1.00f, 0.98f }, TextHorizontalAlign::Center, 1.0f, 0.02f, 0.0f, {}, 0.98f);

    // Dynamic downhill skier silhouette (Category 12 Variant 23)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 23u, Cx, Cy + Radius * 0.34f, Radius * 1.08f, Radius * 1.08f,
        { 1.0f, 1.0f, 1.0f, 1.0f });
}

void AppendCrimsonWireframeBowlComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading)
{
    const int LoadPct = std::clamp(18 + static_cast<int>(std::lround(Reading.Throttle01 * 54.0f)), 8, 99);
    char PctStr[12] {};
    std::snprintf(PctStr, sizeof(PctStr), "%d%%", LoadPct);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, PctStr, Cx, Cy - Radius * 0.56f, Radius * 0.31f,
        { 0.98f, 0.99f, 1.00f, 0.98f }, TextHorizontalAlign::Center, 1.0f, 0.02f, 0.0f, {}, 0.98f);

    // 3D perspective crimson wireframe hemisphere bowl + radial plasma core (Variant 24)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 24u, Cx, Cy + Radius * 0.12f, Radius * 1.88f, Radius * 1.88f,
        { 1.0f, 1.0f, 1.0f, 1.0f });
}

void AppendAcousticDecibelComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading)
{
    const float Rpm01 = std::clamp(Reading.EngineRpm / std::max(Reading.RedlineRpm, 1000.0f), 0.0f, 1.1f);
    const int   DbVal = std::clamp(90 + static_cast<int>(std::lround((Rpm01 - 0.35f) * 18.0f)), 68, 108);

    // Top '90dB' readout ABOVE the arched tick fan
    char DbStr[16] {};
    std::snprintf(DbStr, sizeof(DbStr), "%ddB", DbVal);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, DbStr, Cx, Cy - Radius * 0.52f, Radius * 0.31f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 1.0f, 0.02f, 0.0f, {}, 0.98f);

    // Middle 13 arched acoustic meter pills framing the warning triangle
    const int   LitPills = std::clamp(static_cast<int>(std::lround((static_cast<float>(DbVal) - 52.0f) / 4.2f)), 3, 13);
    const float ArcOrigY = Cy + Radius * 0.72f;
    for (int P = 0; P < 13; ++P)
    {
        const float Ang = -0.5f * PiVal + static_cast<float>(P - 6) * 0.135f;
        const float R0  = Radius * 0.68f;
        const float R1  = Radius * 0.84f;
        const RgbaColor Col = (P < LitPills)
            ? RgbaColor{ 0.99f, 0.80f, 0.16f, 1.0f }
            : RgbaColor{ 0.32f, 0.34f, 0.39f, 0.88f };
        AppendLineCapsule(
            Buffer,
            Cx + std::cos(Ang) * R0, ArcOrigY + std::sin(Ang) * R0,
            Cx + std::cos(Ang) * R1, ArcOrigY + std::sin(Ang) * R1,
            Radius * 0.052f, Col);
    }

    // Bottom smooth rounded golden-yellow equilateral warning triangle + carved '!' (Variant 25)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 25u, Cx, Cy + Radius * 0.38f, Radius * 0.82f, Radius * 0.82f,
        { 0.99f, 0.79f, 0.14f, 1.0f });
}

void AppendChronoSecondsSubdialComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading)
{
    AppendDarkComplicationBase(Buffer, Cx, Cy, Radius, { 0.03f, 0.03f, 0.04f, 0.99f }, { 0.12f, 0.13f, 0.16f, 0.5f });

    // Crisp double white bezel rings
    RadialArcParameters Bezel {};
    Bezel.CenterX       = Cx;
    Bezel.CenterY       = Cy;
    Bezel.InnerRadiusPx = Radius * 0.90f;
    Bezel.OuterRadiusPx = Radius * 0.95f;
    Bezel.StartAngleRad = 0.0f;
    Bezel.SweepAngleRad = 2.0f * PiVal;
    Bezel.StartColor    = { 0.95f, 0.96f, 0.99f, 0.98f };
    Bezel.EndColor      = Bezel.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, Bezel);

    Bezel.InnerRadiusPx = Radius * 0.80f;
    Bezel.OuterRadiusPx = Radius * 0.84f;
    Bezel.StartColor    = { 0.86f, 0.88f, 0.92f, 0.94f };
    Bezel.EndColor      = Bezel.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, Bezel);

    for (int S = 0; S < 60; ++S)
    {
        const float Ang   = static_cast<float>(S) * 6.0f * DegToRad - 0.5f * PiVal;
        const bool  Major = (S % 5 == 0);
        const float R0    = Radius * (Major ? 0.66f : 0.72f);
        const float R1    = Radius * 0.79f;
        AppendLineCapsule(
            Buffer,
            Cx + std::cos(Ang) * R0, Cy + std::sin(Ang) * R0,
            Cx + std::cos(Ang) * R1, Cy + std::sin(Ang) * R1,
            Major ? 1.7f : 1.0f,
            Major ? RgbaColor{ 0.95f, 0.96f, 0.99f, 0.95f } : RgbaColor{ 0.60f, 0.62f, 0.68f, 0.82f });
    }

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "60", Cx, Cy - Radius * 0.45f, Radius * 0.23f,
        { 0.98f, 0.99f, 1.00f, 0.98f }, TextHorizontalAlign::Center, 0.8f, 0.02f, 0.0f, {}, 0.96f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "20", Cx + Radius * 0.37f, Cy + Radius * 0.24f, Radius * 0.22f,
        { 0.96f, 0.97f, 1.00f, 0.96f }, TextHorizontalAlign::Center, 0.8f, 0.02f, 0.0f, {}, 0.96f);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "40", Cx - Radius * 0.37f, Cy + Radius * 0.24f, Radius * 0.22f,
        { 0.96f, 0.97f, 1.00f, 0.96f }, TextHorizontalAlign::Center, 0.8f, 0.02f, 0.0f, {}, 0.96f);

    // High-contrast crimson sweep chrono needle pointing toward ~40.5s at t=0
    const float SecVal = std::fmod(40.6f + static_cast<float>(Reading.ElapsedSeconds), 60.0f);
    const float HandA  = -0.5f * PiVal + (SecVal / 60.0f) * 2.0f * PiVal;
    const RgbaColor RedHand { 0.96f, 0.22f, 0.24f, 1.0f };
    AppendLineCapsule(
        Buffer,
        Cx, Cy,
        Cx + std::cos(HandA) * Radius * 0.77f, Cy + std::sin(HandA) * Radius * 0.77f,
        Radius * 0.060f, RedHand, 1.8f);

    PanelBoxParameters Cap {};
    Cap.CenterX        = Cx;
    Cap.CenterY        = Cy;
    Cap.WidthPx        = Radius * 0.17f;
    Cap.HeightPx       = Radius * 0.17f;
    Cap.CornerRadiusPx = Radius * 0.085f;
    Cap.PrimaryColor   = RedHand;
    Cap.SecondaryColor = RedHand;
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Cap);
}

void AppendConcentricActivityRingsComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading)
{
    const float Outer01 = std::clamp(0.58f + 0.28f * Reading.Throttle01, 0.20f, 0.96f);
    const float Inner01 = std::clamp(0.32f + 0.38f * (Reading.EnginePowerKw / 420.0f), 0.18f, 0.94f);

    RadialArcParameters OutBg {};
    OutBg.CenterX       = Cx;
    OutBg.CenterY       = Cy;
    OutBg.InnerRadiusPx = Radius * 0.69f;
    OutBg.OuterRadiusPx = Radius * 0.92f;
    OutBg.StartAngleRad = 0.0f;
    OutBg.SweepAngleRad = 2.0f * PiVal;
    OutBg.StartColor    = { 0.26f, 0.10f, 0.11f, 0.96f };
    OutBg.EndColor      = OutBg.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, OutBg);

    RadialArcParameters OutLit = OutBg;
    OutLit.StartAngleRad    = -0.5f * PiVal;
    OutLit.SweepAngleRad    = Outer01 * 2.0f * PiVal;
    OutLit.RoundCapsEnabled = true;
    OutLit.StartColor       = { 0.96f, 0.28f, 0.32f, 1.0f };
    OutLit.EndColor         = { 0.99f, 0.40f, 0.42f, 1.0f };
    ModularGaugeComponents::AppendRadialArc(Buffer, OutLit);

    RadialArcParameters InBg {};
    InBg.CenterX       = Cx;
    InBg.CenterY       = Cy;
    InBg.InnerRadiusPx = Radius * 0.43f;
    InBg.OuterRadiusPx = Radius * 0.65f;
    InBg.StartAngleRad = 0.0f;
    InBg.SweepAngleRad = 2.0f * PiVal;
    InBg.StartColor    = { 0.24f, 0.20f, 0.05f, 0.96f };
    InBg.EndColor      = InBg.StartColor;
    ModularGaugeComponents::AppendRadialArc(Buffer, InBg);

    RadialArcParameters InLit = InBg;
    InLit.StartAngleRad    = -0.5f * PiVal;
    InLit.SweepAngleRad    = Inner01 * 2.0f * PiVal;
    InLit.RoundCapsEnabled = true;
    InLit.StartColor       = { 0.98f, 0.78f, 0.10f, 1.0f };
    InLit.EndColor         = { 1.00f, 0.88f, 0.24f, 1.0f };
    ModularGaugeComponents::AppendRadialArc(Buffer, InLit);
}

void AppendEmeraldElevationComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading)
{
    const RgbaColor EmeraldCol { 0.22f, 0.86f, 0.48f, 1.0f };
    const RgbaColor SlateCol   { 0.34f, 0.37f, 0.43f, 0.94f };

    // 5-segment flat-ended ring: bottom-right segment lit emerald green, remaining 4 slate-grey + 9-o'clock ruler ticks
    struct SegDef { float StartDeg; float SweepDeg; bool Lit; };
    const SegDef Segs[5] {
        {   8.0f, 78.0f, true  }, // Bottom-right emerald
        {  92.0f, 76.0f, false }, // Bottom-left slate
        { 192.0f, 74.0f, false }, // Top-left slate
        { -88.0f, 56.0f, false }, // Top-right upper slate
        { -26.0f, 28.0f, false }, // Top-right lower slate
    };
    for (const SegDef& S : Segs)
    {
        RadialArcParameters Arc {};
        Arc.CenterX          = Cx;
        Arc.CenterY          = Cy;
        Arc.InnerRadiusPx    = Radius * 0.73f;
        Arc.OuterRadiusPx    = Radius * 0.92f;
        Arc.StartAngleRad    = S.StartDeg * DegToRad;
        Arc.SweepAngleRad    = S.SweepDeg * DegToRad;
        Arc.RoundCapsEnabled = false;
        Arc.StartColor       = S.Lit ? EmeraldCol : SlateCol;
        Arc.EndColor         = Arc.StartColor;
        ModularGaugeComponents::AppendRadialArc(Buffer, Arc);
    }

    // 9-o'clock triple horizontal ruler ticks
    for (int T = -1; T <= 1; ++T)
    {
        const float Ang = PiVal + static_cast<float>(T) * 0.09f;
        const float R0  = Radius * ((T == 0) ? 0.71f : 0.75f);
        const float R1  = Radius * 0.92f;
        AppendLineCapsule(
            Buffer,
            Cx + std::cos(Ang) * R0, Cy + std::sin(Ang) * R0,
            Cx + std::cos(Ang) * R1, Cy + std::sin(Ang) * R1,
            (T == 0) ? 2.0f : 1.4f, { 0.62f, 0.65f, 0.72f, 0.92f });
    }

    // Vertical stack inside ring: [Emerald Upward-Arrow Plaque] -> [36%] -> [H]
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 26u, Cx, Cy - Radius * 0.39f, Radius * 0.38f, Radius * 0.38f,
        EmeraldCol);

    const int GradePct = std::clamp(36 + static_cast<int>(std::lround(Reading.ChassisPitchDegrees * 3.0f)), 12, 95);
    char PctStr[12] {};
    std::snprintf(PctStr, sizeof(PctStr), "%d%%", GradePct);
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, PctStr, Cx, Cy + Radius * 0.02f, Radius * 0.31f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 1.0f, 0.02f, 0.0f, {}, 0.98f);

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "H", Cx, Cy + Radius * 0.40f, Radius * 0.22f,
        { 0.92f, 0.95f, 0.98f, 0.96f }, TextHorizontalAlign::Center, 0.9f, 0.02f, 0.0f, {}, 0.96f);
}

void AppendLidarRadarComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading)
{
    const float SweepOsc = std::sin(Reading.ElapsedSeconds * 1.35f) * 0.18f;
    const float LeadLocked  = Reading.AugmentedHud.LeadVehicleDetected ? 1.0f : 0.0f;

    // Sub-pixel bottom-origin LiDAR fan + 3 concentric range rings + emitter bullseye (Category 12 Variant 3)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 3u, Cx, Cy, Radius * 2.0f, Radius * 2.0f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f },
        0.0f, SweepOsc, LeadLocked);

    if (Reading.AugmentedHud.LeadVehicleDetected)
    {
        char DistTxt[16] {};
        std::snprintf(DistTxt, sizeof(DistTxt), "%dm", static_cast<int>(std::lround(Reading.AugmentedHud.LeadVehicleForwardMeters)));
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, DistTxt, Cx, Cy - Radius * 0.62f, Radius * 0.18f,
            { 0.78f, 1.0f, 0.84f, 0.92f }, TextHorizontalAlign::Center, 0.4f, 0.02f, 0.0f, {}, 0.94f);
    }
}

void AppendThermalCapsuleComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading)
{
    // Subtle dark obsidian backing dial
    PanelBoxParameters Dial {};
    Dial.CenterX           = Cx;
    Dial.CenterY           = Cy;
    Dial.WidthPx           = Radius * 1.94f;
    Dial.HeightPx          = Radius * 1.94f;
    Dial.CornerRadiusPx    = Radius * 0.97f;
    Dial.BorderThicknessPx = 1.2f;
    Dial.PrimaryColor      = { 0.055f, 0.060f, 0.072f, 0.98f };
    Dial.SecondaryColor    = { 0.16f, 0.18f, 0.21f, 0.70f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Dial);

    // 23 precision rounded radial capsules spanning 220 deg (Image 1 row 2 col 2)
    const float TempNorm = std::clamp((Reading.CoolantTempCelsius - 50.0f) / 70.0f, 0.0f, 1.0f);
    constexpr int TickCount = 23;
    const int ActiveTicks = std::clamp(static_cast<int>(std::lround(TempNorm * static_cast<float>(TickCount))), 4, TickCount);

    for (int I = 0; I < TickCount; ++I)
    {
        const float Frac = static_cast<float>(I) / static_cast<float>(TickCount - 1);
        const float Ang  = (-200.0f + Frac * 220.0f) * DegToRad;
        const float R0   = Radius * 0.72f;
        const float R1   = Radius * 0.86f;

        RgbaColor Col {};
        if (Frac < 0.35f)
        {
            Col = LerpRgba({ 0.24f, 0.44f, 0.98f, 1.0f }, { 0.56f, 0.76f, 1.00f, 1.0f }, Frac / 0.35f);
        }
        else if (Frac < 0.68f)
        {
            Col = LerpRgba({ 0.56f, 0.76f, 1.00f, 1.0f }, { 0.96f, 0.82f, 0.72f, 1.0f }, (Frac - 0.35f) / 0.33f);
        }
        else
        {
            Col = LerpRgba({ 0.96f, 0.82f, 0.72f, 1.0f }, { 0.88f, 0.50f, 0.32f, 1.0f }, (Frac - 0.68f) / 0.32f);
        }

        if (I >= ActiveTicks)
        {
            Col.Red   *= 0.34f;
            Col.Green *= 0.34f;
            Col.Blue  *= 0.36f;
            Col.Alpha  = 0.75f;
        }

        AppendLineCapsule(
            Buffer,
            Cx + std::cos(Ang) * R0, Cy + std::sin(Ang) * R0,
            Cx + std::cos(Ang) * R1, Cy + std::sin(Ang) * R1,
            Radius * 0.055f, Col);
    }

    char DegTxt[16] {};
    std::snprintf(DegTxt, sizeof(DegTxt), "%d^", static_cast<int>(std::lround(Reading.CoolantTempCelsius)));
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, DegTxt, Cx + Radius * 0.04f, Cy - Radius * 0.02f, Radius * 0.40f,
        { 0.98f, 0.99f, 1.00f, 1.0f }, TextHorizontalAlign::Center, 0.5f, 0.035f, 0.0f, {}, 0.95f);

    // 3 delicate sinusoidal copper-peach heat filaments underneath (Category 12 Variant 9)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 9u, Cx, Cy + Radius * 0.52f, Radius * 0.38f, Radius * 0.32f,
        { 0.88f, 0.56f, 0.38f, 0.96f });
}

void AppendSosOctagonComplication(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          Cx,
    float                          Cy,
    float                          Radius)
{
    // True flat-sided regular rounded octagon (Category 12 Variant 0)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 0u, Cx, Cy, Radius * 1.94f, Radius * 1.94f,
        { 0.92f, 0.27f, 0.22f, 1.0f },
        { 0.54f, 0.13f, 0.11f, 1.0f });

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "SOS", Cx, Cy + 1.0f, Radius * 0.32f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 2.0f, 0.035f, 0.0f, {}, 0.95f);
}

void AppendCobaltChatComplication(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          Cx,
    float                          Cy,
    float                          Radius,
    bool                           VoiceWaveMode)
{
    (void)Typeface;
    // Royal-Cobalt Speech Bubble with boolean-carved '+' or 3-bar wave (Category 12 Variant 4)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 4u, Cx, Cy, Radius * 1.96f, Radius * 1.96f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f },
        0.0f, VoiceWaveMode ? 1.0f : 0.0f);
}

void AppendCompassChronoComplication(
    InstrumentPrimitiveBuffer&      Buffer,
    const ProceduralTypefaceSheet&  Typeface,
    float                           Cx,
    float                           Cy,
    float                           Radius,
    const VehicleInstrumentReading& Reading)
{
    PanelBoxParameters Dial {};
    Dial.CenterX           = Cx;
    Dial.CenterY           = Cy;
    Dial.WidthPx           = Radius * 1.94f;
    Dial.HeightPx          = Radius * 1.94f;
    Dial.CornerRadiusPx    = Radius * 0.97f;
    Dial.BorderThicknessPx = 1.2f;
    Dial.PrimaryColor      = { 0.055f, 0.060f, 0.072f, 0.98f };
    Dial.SecondaryColor    = { 0.18f, 0.20f, 0.24f, 0.72f };
    ModularGaugeComponents::AppendRoundedPanel(Buffer, Dial);

    const float HeadingDeg = std::fmod(Reading.HeadingDegrees + 360.0f, 360.0f);
    const float BaseRot    = -HeadingDeg * DegToRad;

    // 36 fine radial compass ticks, cleanly skipping cardinal slots (0, 9, 18, 27) and top lubber slot
    for (int I = 0; I < 36; ++I)
    {
        if (I % 9 == 0)
        {
            continue;
        }
        const float Ang = BaseRot + static_cast<float>(I) * 10.0f * DegToRad - 0.5f * PiVal;
        if (std::fabs(std::sin(Ang + 0.5f * PiVal)) < 0.14f && std::cos(Ang + 0.5f * PiVal) > 0.95f)
        {
            continue;
        }
        const bool  Major = (I % 3 == 0);
        const float R0    = Radius * (Major ? 0.73f : 0.78f);
        const float R1    = Radius * 0.87f;
        AppendLineCapsule(
            Buffer,
            Cx + std::cos(Ang) * R0, Cy + std::sin(Ang) * R0,
            Cx + std::cos(Ang) * R1, Cy + std::sin(Ang) * R1,
            Major ? 2.0f : 1.3f,
            Major ? RgbaColor{ 0.76f, 0.79f, 0.84f, 0.92f } : RgbaColor{ 0.42f, 0.45f, 0.50f, 0.75f });
    }

    // Cardinal letters ('N' in crimson, 'E'/'S'/'W' in crisp silver) inside the tick ring
    const char* CardLabels[4] { "N", "E", "S", "W" };
    for (int C = 0; C < 4; ++C)
    {
        const float Ang = BaseRot + static_cast<float>(C) * 0.5f * PiVal - 0.5f * PiVal;
        if (std::sin(Ang) < -0.92f && std::fabs(std::cos(Ang)) < 0.22f)
        {
            continue;
        }
        const float Lr = Radius * 0.78f;
        const RgbaColor Col = (C == 0)
            ? RgbaColor{ 0.95f, 0.28f, 0.24f, 1.0f }
            : RgbaColor{ 0.78f, 0.81f, 0.86f, 0.92f };
        ModularGaugeComponents::AppendCharacterRun(
            Buffer, Typeface, CardLabels[C], Cx + std::cos(Ang) * Lr, Cy + std::sin(Ang) * Lr,
            Radius * 0.16f, Col, TextHorizontalAlign::Center, 0.0f, 0.03f, 0.0f, {}, 0.95f);
    }

    // Bold orange 12-o'clock lubber pointer capsule
    AppendLineCapsule(
        Buffer, Cx, Cy - Radius * 0.90f, Cx, Cy - Radius * 0.72f, Radius * 0.09f,
        { 0.98f, 0.48f, 0.14f, 1.0f }, 3.0f);

    // Subtle amber GT/Vector silhouette watermark (Category 12 Variant 12)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 12u, Cx, Cy + Radius * 0.02f, Radius * 0.72f, Radius * 0.72f,
        { 0.98f, 0.62f, 0.14f, 0.20f }, { 1.0f, 1.0f, 1.0f, 1.0f }, 0.0f, 0.0f);

    char HdgStr[16] {};
    std::snprintf(HdgStr, sizeof(HdgStr), "%d^", static_cast<int>(std::lround(HeadingDeg)));
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, HdgStr, Cx + Radius * 0.03f, Cy - Radius * 0.06f, Radius * 0.31f,
        { 1.0f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center, 1.3f, 0.035f, 0.0f, {}, 1.00f);

    static constexpr const char* Octants[8] { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    const int OctIdx = static_cast<int>(std::lround(HeadingDeg / 45.0f)) & 7;
    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, Octants[OctIdx], Cx, Cy + Radius * 0.28f, Radius * 0.18f,
        { 0.66f, 0.70f, 0.76f, 0.94f }, TextHorizontalAlign::Center, 0.8f, 0.02f, 0.0f, {}, 0.95f);
}

void AppendHazardSensorComplication(
    InstrumentPrimitiveBuffer& Buffer,
    float                      Cx,
    float                      Cy,
    float                      Radius)
{
    // Crimson Sensor Lens + Overlapping Rounded White '!' Warning Triangle (Category 12 Variant 5)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 5u, Cx, Cy, Radius * 1.96f, Radius * 1.96f,
        { 1.0f, 1.0f, 1.0f, 1.0f });
}

void AppendV2xSignalComplication(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          Cx,
    float                          Cy,
    float                          Radius,
    bool                           ShowDialRim = true)
{
    if (ShowDialRim)
    {
        PanelBoxParameters Dial {};
        Dial.CenterX           = Cx;
        Dial.CenterY           = Cy;
        Dial.WidthPx           = Radius * 1.94f;
        Dial.HeightPx          = Radius * 1.94f;
        Dial.CornerRadiusPx    = Radius * 0.97f;
        Dial.BorderThicknessPx = 1.2f;
        Dial.PrimaryColor      = { 0.055f, 0.060f, 0.072f, 0.98f };
        Dial.SecondaryColor    = { 0.16f, 0.19f, 0.22f, 0.72f };
        ModularGaugeComponents::AppendRoundedPanel(Buffer, Dial);
    }

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "5G", Cx, Cy - Radius * 0.54f, Radius * 0.33f,
        { 0.98f, 0.99f, 1.00f, 1.0f }, TextHorizontalAlign::Center, 0.9f, 0.035f, 0.0f, {}, 0.98f);

    // 4 pairs of symmetric cyan-teal concentric capsule signal waves (Category 12 Variant 17)
    ModularGaugeComponents::AppendComplicationMotif(
        Buffer, 17u, Cx, Cy + Radius * 0.02f, Radius * 1.78f, Radius * 1.06f,
        { 0.34f, 0.88f, 0.84f, 1.0f });

    ModularGaugeComponents::AppendCharacterRun(
        Buffer, Typeface, "eSIM", Cx, Cy + Radius * 0.58f, Radius * 0.22f,
        { 0.78f, 0.82f, 0.87f, 0.96f }, TextHorizontalAlign::Center, 0.6f, 0.02f, 0.0f, {}, 0.96f);
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                           LIFECYCLE & POPUP QUEUE OPERATIONS
//------------------------------------------------------------------------------------------------------------------------

void DashboardWidgetOverlayEncoder::Initialize() noexcept
{
    ActivePopups_.clear();
    PrevLowFuelLatched_  = false;
    PrevHazardLatched_   = false;
    PrevSlipLatched_     = false;
    LastSurfaceWidthPx_  = DefaultWidthPx;
    LastSurfaceHeightPx_ = DefaultHeightPx;
}

void DashboardWidgetOverlayEncoder::SpawnPopup(
    DashboardPopupKind Kind,
    std::string_view   CustomHeadline,
    std::string_view   CustomSubline,
    float              LifetimeSec)
{
    const float ClampedLifetime = std::clamp(LifetimeSec, 1.0f, 5.0f);

    std::string Headline(CustomHeadline);
    std::string Subline(CustomSubline);
    if (Headline.empty())
    {
        switch (Kind)
        {
            case DashboardPopupKind::FuelLowWarning:
                Headline = "Fuel Reserve Low";
                Subline  = "6.2L Left  -  32 km Range  -  Oasis 168 m";
                break;
            case DashboardPopupKind::CrewChatMessage:
                Headline = "Convoy Crew Chat";
                Subline  = "Lead Car: Sector 2 clear, apex line open";
                break;
            case DashboardPopupKind::HazardProximityAlert:
                Headline = "Forward Hazard Alert";
                Subline  = "Closing on 75 m vehicle - check braking";
                break;
            case DashboardPopupKind::TirePressureWarning:
                Headline = "Tire Load & PSI";
                Subline  = "Front-Right 29.5 PSI - thermal load rising";
                break;
            case DashboardPopupKind::EmergencySosReady:
                Headline = "SOS Telematics Armed";
                Subline  = "5G eSIM emergency beacon locked";
                break;
            case DashboardPopupKind::RangeForecastAdvisory:
                Headline = "Fuel Forecast Update";
                Subline  = "Regen +14% - optimal cruise 118 km/h";
                break;
            case DashboardPopupKind::Count:
                break;
        }
    }

    for (TransientDashboardPopup& Existing : ActivePopups_)
    {
        if (Existing.Kind == Kind)
        {
            Existing.Headline         = std::move(Headline);
            Existing.Subline          = std::move(Subline);
            Existing.TotalSeconds     = ClampedLifetime;
            Existing.RemainingSeconds = ClampedLifetime;
            Existing.AgeSeconds       = 0.0f;
            return;
        }
    }

    if (ActivePopups_.size() >= MaxConcurrentPopups)
    {
        ActivePopups_.erase(ActivePopups_.begin());
    }

    TransientDashboardPopup Item {};
    Item.Kind             = Kind;
    Item.Headline         = std::move(Headline);
    Item.Subline          = std::move(Subline);
    Item.TotalSeconds     = ClampedLifetime;
    Item.RemainingSeconds = ClampedLifetime;
    Item.AgeSeconds       = 0.0f;
    ActivePopups_.push_back(std::move(Item));
}

void DashboardWidgetOverlayEncoder::DismissPopupAt(std::size_t Index) noexcept
{
    if (Index < ActivePopups_.size())
    {
        ActivePopups_.erase(ActivePopups_.begin() + static_cast<std::ptrdiff_t>(Index));
    }
}

void DashboardWidgetOverlayEncoder::AdvancePopupLifecycle(
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    const float Dt       = std::clamp(Reading.DeltaSeconds, 0.0f, 0.25f);
    const float Lifetime = std::clamp(Configuration.PopupLifetimeSeconds, 1.0f, 5.0f);

    if (Dt > 0.0f)
    {
        for (TransientDashboardPopup& Popup : ActivePopups_)
        {
            Popup.AgeSeconds       += Dt;
            Popup.RemainingSeconds -= Dt;
        }
        std::erase_if(
            ActivePopups_,
            [](const TransientDashboardPopup& Popup) noexcept
            {
                return Popup.RemainingSeconds <= 0.0f;
            });
    }

    const bool LowFuelNow = (Reading.FuelFraction01 <= 0.16f);
    if (LowFuelNow && !PrevLowFuelLatched_)
    {
        SpawnPopup(DashboardPopupKind::FuelLowWarning, {}, {}, Lifetime);
    }
    PrevLowFuelLatched_ = LowFuelNow;

    const bool HazardNow = Reading.AugmentedHud.OncomingLaneThreatActive || Reading.AugmentedHud.AnimalCrossingActive;
    if (HazardNow && !PrevHazardLatched_)
    {
        SpawnPopup(
            DashboardPopupKind::HazardProximityAlert,
            Reading.AugmentedHud.OncomingLaneThreatActive ? "Oncoming Lane Threat" : "Animal Crossing Ahead",
            Reading.AugmentedHud.OncomingLaneThreatActive ? "Opposing vehicle detected - keep right" : "Bio-LiDAR thermal target on roadway",
            Lifetime);
    }
    PrevHazardLatched_ = HazardNow;

    const bool SlipNow = Reading.EscIntervening;
    if (SlipNow && !PrevSlipLatched_)
    {
        SpawnPopup(DashboardPopupKind::TirePressureWarning, "Traction Intervention", "ESC vectoring stabilizing rear axle", Lifetime);
    }
    PrevSlipLatched_ = SlipNow;
}

//------------------------------------------------------------------------------------------------------------------------
//                                      BOTTOM NAVIGATION DOCK (MATCHING IMAGE 4)
//------------------------------------------------------------------------------------------------------------------------

void DashboardWidgetOverlayEncoder::AppendBottomNavigationDock(
    InstrumentPrimitiveBuffer&     OutBuffer,
    const ProceduralTypefaceSheet& Typeface,
    DashboardWidgetLayout          ActiveLayout) const
{
    const float W     = static_cast<float>(OutBuffer.QueryWidthPx());
    const float H     = static_cast<float>(OutBuffer.QueryHeightPx());
    const float DockH = 76.0f;
    const float DockY = H - 0.5f * DockH;

    // Sleek dark obsidian dock bar + subtle 1 px top divider hairline
    PanelBoxParameters Bar {};
    Bar.CenterX           = 0.5f * W;
    Bar.CenterY           = DockY;
    Bar.WidthPx           = W;
    Bar.HeightPx          = DockH;
    Bar.CornerRadiusPx    = 0.0f;
    Bar.BorderThicknessPx = 0.0f;
    Bar.PrimaryColor      = { 0.038f, 0.038f, 0.050f, 0.98f };
    Bar.SecondaryColor    = Bar.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Bar);

    AppendLineCapsule(OutBuffer, 28.0f, H - DockH, W - 28.0f, H - DockH, 1.2f, { 1.0f, 1.0f, 1.0f, 0.08f });

    // Symmetrical 7-slot navigation bar: [Rings | Chrono | EV & Roll | Purple Moon Orb | Status | Stats | Hybrid]
    const float ColX[7] { W * 0.095f, W * 0.220f, W * 0.345f, W * 0.500f, W * 0.655f, W * 0.780f, W * 0.905f };
    const float MotifY  = DockY - 9.0f;
    const float LabelY  = DockY + 21.0f;

    const RgbaColor LitWhite  { 0.98f, 0.98f, 1.00f, 1.00f };
    const RgbaColor DimGrey   { 0.55f, 0.56f, 0.64f, 0.90f };
    const RgbaColor EvMint    { 0.38f, 0.95f, 0.48f, 1.00f };
    const RgbaColor AmberLamp { 1.00f, 0.68f, 0.16f, 1.00f };

    // Slot 0: Rings 8 (Minimalist House / Cockpit Outline - Variant 13)
    const bool RingsAct = (ActiveLayout == DashboardWidgetLayout::CircularComplications);
    ModularGaugeComponents::AppendComplicationMotif(
        OutBuffer, 13u, ColX[0], MotifY, 27.0f, 27.0f, RingsAct ? LitWhite : DimGrey);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Rings", ColX[0], LabelY, 12.0f, RingsAct ? LitWhite : DimGrey,
        TextHorizontalAlign::Center, 0.4f, 0.015f, 0.0f, {}, 0.96f);

    // Slot 1: Chrono 16 (Horological Gauge Dial - Variant 10)
    const bool ChronoAct = (ActiveLayout == DashboardWidgetLayout::HorologicalComplications);
    ModularGaugeComponents::AppendComplicationMotif(
        OutBuffer, 10u, ColX[1], MotifY, 28.0f, 28.0f, ChronoAct ? LitWhite : DimGrey);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Chrono", ColX[1], LabelY, 12.0f, ChronoAct ? LitWhite : DimGrey,
        TextHorizontalAlign::Center, 0.4f, 0.015f, 0.0f, {}, 0.96f);

    // Slot 2: EV & Dynamics Squircles / Liquid Lightning (EV Car+Bolt - Variant 28 Kind 12)
    const bool EvAct = (ActiveLayout == DashboardWidgetLayout::EvDynamicsCards);
    ModularGaugeComponents::AppendComplicationMotif(
        OutBuffer, 28u, ColX[2], MotifY, 34.0f, 34.0f, EvAct ? EvMint : DimGrey, LitWhite, 0.0f, EvAct ? 0.65f : 0.0f, 12.0f, 1.0f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "EV Roll", ColX[2], LabelY, 12.0f, EvAct ? EvMint : DimGrey,
        TextHorizontalAlign::Center, 0.4f, 0.015f, 0.0f, {}, 0.96f);

    // Slot 3: Center Hero Glowing 3D Purple-Violet-Coral Pill Orb + Crescent Moon (Variant 15)
    ModularGaugeComponents::AppendComplicationMotif(
        OutBuffer, 15u, ColX[3], DockY - 1.0f, 100.0f, 60.0f, { 1.0f, 1.0f, 1.0f, 1.0f });

    // Slot 4: 43-Item Glowing Vehicle Informational Telltales (Variant 28 Kind 6)
    const bool TelltaleAct = (ActiveLayout == DashboardWidgetLayout::VehicleTelltaleGrid);
    ModularGaugeComponents::AppendComplicationMotif(
        OutBuffer, 28u, ColX[4], MotifY, 34.0f, 34.0f, TelltaleAct ? AmberLamp : DimGrey, LitWhite, 0.0f, TelltaleAct ? 0.72f : 0.0f, 6.0f, 0.0f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Telltales", ColX[4], LabelY, 12.0f, TelltaleAct ? AmberLamp : DimGrey,
        TextHorizontalAlign::Center, 0.4f, 0.015f, 0.0f, {}, 0.96f);

    // Slot 5: Bento Stats (Solid Squircle with 3 Carved Equalizer Bars - Variant 14)
    const bool BentoAct = (ActiveLayout == DashboardWidgetLayout::BentoTelemetryCards);
    ModularGaugeComponents::AppendComplicationMotif(
        OutBuffer, 14u, ColX[5], MotifY, 28.0f, 28.0f, BentoAct ? LitWhite : RgbaColor{ 0.74f, 0.75f, 0.82f, 0.92f });
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Stats", ColX[5], LabelY, 12.0f, BentoAct ? LitWhite : DimGrey,
        TextHorizontalAlign::Center, 0.4f, 0.015f, 0.0f, {}, 0.96f);

    // Slot 6: Hybrid / Profile (Circle + Driver Silhouette - Variant 16)
    const bool HybAct = (ActiveLayout == DashboardWidgetLayout::HybridDriverDock);
    ModularGaugeComponents::AppendComplicationMotif(
        OutBuffer, 16u, ColX[6], MotifY, 28.0f, 28.0f, HybAct ? LitWhite : DimGrey);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Hybrid", ColX[6], LabelY, 12.0f, HybAct ? LitWhite : DimGrey,
        TextHorizontalAlign::Center, 0.4f, 0.015f, 0.0f, {}, 0.96f);
}

//------------------------------------------------------------------------------------------------------------------------
//                                       8-COMPLICATION WATCH-ULTRA DASHBOARD MATRIX
//------------------------------------------------------------------------------------------------------------------------

void DashboardWidgetOverlayEncoder::AppendComplicationMatrix(
    InstrumentPrimitiveBuffer&      OutBuffer,
    const ProceduralTypefaceSheet&  Typeface,
    const VehicleInstrumentReading& Reading,
    bool                            CompactLeftHalf,
    float                           PopupPush01) const
{
    const float W = static_cast<float>(OutBuffer.QueryWidthPx());

    if (!CompactLeftHalf)
    {
        // Spacious 4 x 2 Watch-Ultra showcase grid; springs smoothly below top popup shelf when active
        const float ColX[4] { W * 0.165f, W * 0.388f, W * 0.612f, W * 0.835f };
        const float Row1Y = 204.0f + 26.0f * PopupPush01;
        const float Row2Y = 456.0f + 16.0f * PopupPush01;
        const float Rad   = 94.0f  - 8.0f  * PopupPush01;

        AppendLiquidFuelComplication(OutBuffer, Typeface, ColX[0], Row1Y, Rad, Reading);
        AppendLidarRadarComplication(OutBuffer, Typeface, ColX[1], Row1Y, Rad, Reading);
        AppendThermalCapsuleComplication(OutBuffer, Typeface, ColX[2], Row1Y, Rad, Reading);
        AppendSosOctagonComplication(OutBuffer, Typeface, ColX[3], Row1Y, Rad);

        AppendCobaltChatComplication(OutBuffer, Typeface, ColX[0], Row2Y, Rad, false);
        AppendCompassChronoComplication(OutBuffer, Typeface, ColX[1], Row2Y, Rad, Reading);
        AppendHazardSensorComplication(OutBuffer, ColX[2], Row2Y, Rad);
        AppendV2xSignalComplication(OutBuffer, Typeface, ColX[3], Row2Y, Rad);
    }
    else
    {
        // Hybrid Left-Half 2 x 2 Watch-Ultra Complication Quad
        const float ColX[2] { 154.0f, 382.0f };
        const float Row1Y = 206.0f + 26.0f * PopupPush01;
        const float Row2Y = 452.0f + 16.0f * PopupPush01;
        const float Rad   = 88.0f  - 8.0f  * PopupPush01;

        AppendLiquidFuelComplication(OutBuffer, Typeface, ColX[0], Row1Y, Rad, Reading);
        AppendLidarRadarComplication(OutBuffer, Typeface, ColX[1], Row1Y, Rad, Reading);
        AppendThermalCapsuleComplication(OutBuffer, Typeface, ColX[0], Row2Y, Rad, Reading);
        AppendCobaltChatComplication(OutBuffer, Typeface, ColX[1], Row2Y, Rad, false);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                           16-COMPLICATION HOROLOGICAL & BIOMETRIC MATRIX (4 x 4 SUITE)
//------------------------------------------------------------------------------------------------------------------------

void DashboardWidgetOverlayEncoder::AppendHorologicalMatrix(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration,
    float                              PopupPush01) const
{
    const float W = static_cast<float>(OutBuffer.QueryWidthPx());
    const float ColX[4] { W * 0.175f, W * 0.392f, W * 0.608f, W * 0.825f };

    const float TopY  = 84.0f  + 60.0f * PopupPush01;
    const float StepY = 148.0f - 22.0f * PopupPush01;
    const float Rad   = 65.0f  - 10.0f * PopupPush01;

    const float Row1Y = TopY;
    const float Row2Y = TopY + StepY;
    const float Row3Y = TopY + StepY * 2.0f;
    const float Row4Y = TopY + StepY * 3.0f;

    // Row 1: 1.2L Sloshing Sphere | LON Roman World-Timer | 69%/81% Dual Crescents | 8h 15m Segmented Ring
    AppendLiquidFuelComplication(OutBuffer, Typeface, ColX[0], Row1Y, Rad, Reading, true);
    AppendWorldTimerRomanComplication(OutBuffer, Typeface, ColX[1], Row1Y, Rad, Reading);
    AppendDualCrescentSplitComplication(OutBuffer, Typeface, ColX[2], Row1Y, Rad, Reading);
    AppendSegmentedDurationComplication(OutBuffer, Typeface, ColX[3], Row1Y, Rad, Reading);

    // Row 2: BPM 72 Crimson Heart | 5G eSIM Signal Waves | Violet Pie Timer | 10 C^ Smooth 3-Stop Arc
    AppendBiometricHeartComplication(OutBuffer, Typeface, ColX[0], Row2Y, Rad, Reading);
    AppendV2xSignalComplication(OutBuffer, Typeface, ColX[1], Row2Y, Rad, false);
    AppendVioletSectorPieComplication(OutBuffer, ColX[2], Row2Y, Rad, Reading);
    AppendGradientTempArcComplication(OutBuffer, Typeface, ColX[3], Row2Y, Rad, Configuration);

    // Row 3: 3D Isometric White Cube | NEXT 15:30 Amber Vessel | 5/7 Cyan Skier | 18% Crimson Wireframe Bowl
    AppendIsometricCubeComplication(OutBuffer, ColX[0], Row3Y, Rad);
    AppendNextHorizonScheduleComplication(OutBuffer, Typeface, ColX[1], Row3Y, Rad);
    AppendSevenNodeSkierComplication(OutBuffer, Typeface, ColX[2], Row3Y, Rad);
    AppendCrimsonWireframeBowlComplication(OutBuffer, Typeface, ColX[3], Row3Y, Rad, Reading);

    // Row 4: 90dB Acoustic Meter + '!' | 60/40/20 White Chrono | Dual Activity Rings | 36% H Emerald Elevation
    AppendAcousticDecibelComplication(OutBuffer, Typeface, ColX[0], Row4Y, Rad, Reading);
    AppendChronoSecondsSubdialComplication(OutBuffer, Typeface, ColX[1], Row4Y, Rad, Reading);
    AppendConcentricActivityRingsComplication(OutBuffer, ColX[2], Row4Y, Rad, Reading);
    AppendEmeraldElevationComplication(OutBuffer, Typeface, ColX[3], Row4Y, Rad, Reading);
}

//------------------------------------------------------------------------------------------------------------------------
//                      EV CHARGING, FUEL/OIL RINGS, ROLL CLINOMETER & LIQUID-LIGHTNING SUITE
//------------------------------------------------------------------------------------------------------------------------

void DashboardWidgetOverlayEncoder::AppendEvDynamicsSuite(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& /*Configuration*/,
    float                              PopupPush01) const
{
    const float SclY  = 1.0f - 0.11f * PopupPush01;
    const float CardH = 284.0f * SclY;
    const float GapY  = 22.0f * SclY;
    const float Row0Y = 166.0f + 56.0f * PopupPush01;
    const float Row1Y = Row0Y + CardH + GapY;

    const float SqW   = 368.0f;
    const float Col0X = 224.0f;
    const float Col1X = 616.0f;
    const float Col2X = 1032.0f;
    const float WideW = 416.0f;

    const RgbaColor PureWhite  { 1.00f, 1.00f, 1.00f, 1.00f };
    const RgbaColor MutedGrey  { 0.56f, 0.58f, 0.64f, 0.95f };
    const RgbaColor CyanGlow   { 0.24f, 0.90f, 1.00f, 1.00f };
    const RgbaColor EmeraldLit { 0.18f, 0.90f, 0.34f, 1.00f };
    const RgbaColor AmberLit   { 1.00f, 0.68f, 0.08f, 1.00f };
    const RgbaColor RollOrange { 1.00f, 0.42f, 0.10f, 1.00f };

    auto AppendDarkSquircle = [&](float Cx, float Cy, float Wp, float Hp)
    {
        PanelBoxParameters Box {};
        Box.CenterX           = Cx;
        Box.CenterY           = Cy;
        Box.WidthPx           = Wp;
        Box.HeightPx          = Hp;
        Box.CornerRadiusPx    = 52.0f * SclY;
        Box.BorderThicknessPx = 1.2f;
        Box.Gradient          = BoxGradientDirection::VerticalLinear;
        Box.PrimaryColor      = { 0.078f, 0.082f, 0.098f, 0.98f };
        Box.SecondaryColor    = { 0.16f,  0.17f,  0.21f,  0.72f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Box);
    };

    // 1. Top-Left Squircle: EV Charging ("Charging", Cyan EV Car+Bolt, "320 km", 80% Bar, "~ 22 min", "120 km/h")
    {
        AppendDarkSquircle(Col0X, Row0Y, SqW, CardH);
        const float Lx = Col0X - 148.0f;
        const float Rx = Col0X + 148.0f;

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Charging", Lx, Row0Y - 102.0f * SclY, 19.0f * SclY, PureWhite,
            TextHorizontalAlign::Left, 0.4f, 0.02f, 0.0f, {}, 0.96f);

        ModularGaugeComponents::AppendComplicationMotif(
            OutBuffer, 28u, Rx - 18.0f, Row0Y - 98.0f * SclY, 54.0f * SclY, 54.0f * SclY,
            CyanGlow, PureWhite, 0.0f, 0.72f, 12.0f, 1.0f);

        const int RangeKm = (Reading.EstimatedRangeKm > 10.0f)
            ? static_cast<int>(std::lround(Reading.EstimatedRangeKm))
            : 320;
        char RangeNum[16] {};
        std::snprintf(RangeNum, sizeof(RangeNum), "%d", RangeKm);
        const float NumW = ModularGaugeComponents::MeasureCharacterRunWidth(Typeface, RangeNum, 46.0f * SclY, 0.8f, 0.95f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, RangeNum, Lx, Row0Y - 36.0f * SclY, 46.0f * SclY, PureWhite,
            TextHorizontalAlign::Left, 0.8f, 0.03f, 0.0f, {}, 0.95f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "km", Lx + NumW + 8.0f, Row0Y - 28.0f * SclY, 30.0f * SclY, MutedGrey,
            TextHorizontalAlign::Left, 0.3f, 0.02f, 0.0f, {}, 0.95f);

        const float BarY    = Row0Y + 20.0f * SclY;
        const float BarSpan = Rx - Lx;
        const float Fill01  = std::clamp(Reading.FuelFraction01 > 0.05f ? Reading.FuelFraction01 : 0.62f, 0.10f, 0.96f);
        AppendLineCapsule(OutBuffer, Lx, BarY, Rx, BarY, 14.0f * SclY, { 0.17f, 0.19f, 0.23f, 0.96f });
        AppendLineCapsule(OutBuffer, Lx, BarY, Lx + BarSpan * Fill01, BarY, 14.0f * SclY, CyanGlow, 6.5f);
        const float TargetX = Lx + BarSpan * 0.80f;
        AppendLineCapsule(OutBuffer, TargetX, BarY - 11.0f * SclY, TargetX, BarY + 11.0f * SclY, 3.2f, PureWhite, 2.0f);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "80% Charge", Lx, Row0Y + 62.0f * SclY, 14.0f * SclY, MutedGrey, TextHorizontalAlign::Left, 0.3f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "~ 22 min", Lx, Row0Y + 88.0f * SclY, 18.5f * SclY, PureWhite, TextHorizontalAlign::Left, 0.5f);

        const int ChargeRateKph = (Reading.SpeedKph > 5.0f) ? static_cast<int>(std::lround(Reading.SpeedKph)) : 120;
        char RateStr[24] {};
        std::snprintf(RateStr, sizeof(RateStr), "%d km/h", ChargeRateKph);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Speed", Rx, Row0Y + 62.0f * SclY, 14.0f * SclY, MutedGrey, TextHorizontalAlign::Right, 0.3f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, RateStr, Rx, Row0Y + 88.0f * SclY, 18.5f * SclY, PureWhite, TextHorizontalAlign::Right, 0.5f);
    }

    // 2. Top-Center Squircle: Emerald Fuel Ring ("60%", "240 km", E..F 270 deg rounded arc, Fuel Pump + Arrow)
    {
        AppendDarkSquircle(Col1X, Row0Y, SqW, CardH);
        const float RingCy = Row0Y - 6.0f * SclY;
        const float OuterR = 98.0f * SclY;
        const float InnerR = 83.0f * SclY;
        const float Fuel01 = std::clamp(Reading.FuelFraction01, 0.05f, 1.00f);

        RadialArcParameters Track {};
        Track.CenterX          = Col1X;
        Track.CenterY          = RingCy;
        Track.InnerRadiusPx    = InnerR;
        Track.OuterRadiusPx    = OuterR;
        Track.StartAngleRad    = 135.0f * DegToRad;
        Track.SweepAngleRad    = 270.0f * DegToRad;
        Track.RoundCapsEnabled = true;
        Track.StartColor       = { 0.11f, 0.22f, 0.14f, 0.92f };
        Track.EndColor         = Track.StartColor;
        ModularGaugeComponents::AppendRadialArc(OutBuffer, Track);

        RadialArcParameters Fill = Track;
        Fill.SweepAngleRad = 270.0f * DegToRad * Fuel01;
        Fill.HaloRadiusPx  = 7.5f;
        Fill.StartColor    = { 0.14f, 0.82f, 0.30f, 1.00f };
        Fill.EndColor      = EmeraldLit;
        ModularGaugeComponents::AppendRadialArc(OutBuffer, Fill);

        char PctStr[16] {};
        std::snprintf(PctStr, sizeof(PctStr), "%d%%", static_cast<int>(std::lround(Fuel01 * 100.0f)));
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, PctStr, Col1X, RingCy - 12.0f * SclY, 38.0f * SclY, PureWhite,
            TextHorizontalAlign::Center, 0.7f, 0.03f, 0.0f, {}, 0.96f);

        char SubKm[24] {};
        std::snprintf(SubKm, sizeof(SubKm), "%d km", static_cast<int>(std::lround(Fuel01 * 400.0f)));
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, SubKm, Col1X, RingCy + 22.0f * SclY, 16.0f * SclY, MutedGrey, TextHorizontalAlign::Center, 0.3f);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "E", Col1X - 66.0f * SclY, Row0Y + 86.0f * SclY, 15.0f * SclY, MutedGrey, TextHorizontalAlign::Center, 0.4f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "F", Col1X + 66.0f * SclY, Row0Y + 86.0f * SclY, 15.0f * SclY, MutedGrey, TextHorizontalAlign::Center, 0.4f);
        ModularGaugeComponents::AppendComplicationMotif(
            OutBuffer, 28u, Col1X, Row0Y + 84.0f * SclY, 52.0f * SclY, 52.0f * SclY,
            PureWhite, PureWhite, 0.0f, 0.26f, 21.0f, 1.0f);
    }

    // 3. Bottom-Left Squircle: Amber Engine Oil Service Ring (L..H 270 deg arc + Classic Oil Can + Advisory)
    {
        AppendDarkSquircle(Col0X, Row1Y, SqW, CardH);
        const float RingCy = Row1Y - 18.0f * SclY;
        const float OuterR = 88.0f * SclY;
        const float InnerR = 74.0f * SclY;

        RadialArcParameters Track {};
        Track.CenterX          = Col0X;
        Track.CenterY          = RingCy;
        Track.InnerRadiusPx    = InnerR;
        Track.OuterRadiusPx    = OuterR;
        Track.StartAngleRad    = 135.0f * DegToRad;
        Track.SweepAngleRad    = 270.0f * DegToRad;
        Track.RoundCapsEnabled = true;
        Track.StartColor       = { 0.32f, 0.23f, 0.12f, 0.92f };
        Track.EndColor         = Track.StartColor;
        ModularGaugeComponents::AppendRadialArc(OutBuffer, Track);

        RadialArcParameters OilArc = Track;
        OilArc.SweepAngleRad = 270.0f * DegToRad * 0.26f;
        OilArc.HaloRadiusPx  = 7.0f;
        OilArc.StartColor    = AmberLit;
        OilArc.EndColor      = { 1.00f, 0.76f, 0.18f, 1.00f };
        ModularGaugeComponents::AppendRadialArc(OutBuffer, OilArc);

        ModularGaugeComponents::AppendComplicationMotif(
            OutBuffer, 28u, Col0X + 2.0f, RingCy + 2.0f * SclY, 82.0f * SclY, 82.0f * SclY,
            AmberLit, PureWhite, 0.0f, 0.58f, 5.0f, 1.0f);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "L", Col0X - 60.0f * SclY, Row1Y + 58.0f * SclY, 14.0f * SclY, MutedGrey, TextHorizontalAlign::Center, 0.4f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "H", Col0X + 60.0f * SclY, Row1Y + 58.0f * SclY, 14.0f * SclY, MutedGrey, TextHorizontalAlign::Center, 0.4f);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Oil is below the min,", Col0X, Row1Y + 86.0f * SclY, 14.5f * SclY, AmberLit, TextHorizontalAlign::Center, 0.35f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "change oil", Col0X, Row1Y + 107.0f * SclY, 14.5f * SclY, AmberLit, TextHorizontalAlign::Center, 0.35f);
    }

    // 4. Bottom-Center Squircle: Chassis Roll Clinometer ("Roll", "-10 deg", 36-Tick Tilt Ring, Banking Car, "max: 35 deg")
    {
        AppendDarkSquircle(Col1X, Row1Y, SqW, CardH);
        const float Lx = Col1X - 148.0f;
        const float Rx = Col1X + 148.0f;

        const bool  LiveRollActive = (std::fabs(Reading.ChassisRollDegrees) > 0.08f) || (Reading.SpeedKph > 1.5f);
        const float RollDeg        = std::clamp(LiveRollActive ? Reading.ChassisRollDegrees : -10.0f, -35.0f, 35.0f);
        const float RollRad        = RollDeg * DegToRad;

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Roll", Lx, Row1Y - 102.0f * SclY, 19.5f * SclY, RollOrange, TextHorizontalAlign::Left, 0.5f);

        char RollTxt[16] {};
        std::snprintf(RollTxt, sizeof(RollTxt), "%d^", static_cast<int>(std::lround(RollDeg)));
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, RollTxt, Rx, Row1Y - 100.0f * SclY, 27.0f * SclY, PureWhite, TextHorizontalAlign::Right, 0.7f);

        const float DialCy = Row1Y + 8.0f * SclY;
        const float DialR  = 84.0f * SclY;

        for (int TickIdx = 0; TickIdx < 36; ++TickIdx)
        {
            const float Deg = static_cast<float>(TickIdx) * 10.0f;
            const float Rad = Deg * DegToRad;
            const float Ux  = std::cos(Rad);
            const float Uy  = std::sin(Rad);

            const float DistRight = std::fabs(Deg > 180.0f ? Deg - 360.0f : Deg);
            const float DistLeft  = std::fabs(Deg - 180.0f);
            const float SpanDeg   = std::max(std::fabs(RollDeg), 8.0f);
            const bool  LitSector = (DistRight <= SpanDeg + 2.0f) || (DistLeft <= SpanDeg + 2.0f);

            const RgbaColor TickCol = LitSector
                ? RollOrange
                : RgbaColor{ 0.25f, 0.26f, 0.30f, 0.94f };
            AppendLineCapsule(
                OutBuffer,
                Col1X + Ux * (DialR - 7.0f * SclY), DialCy + Uy * (DialR - 7.0f * SclY),
                Col1X + Ux * (DialR + 7.0f * SclY), DialCy + Uy * (DialR + 7.0f * SclY),
                3.4f * SclY, TickCol, LitSector ? 2.5f : 0.0f);
        }

        // Crisp 0-deg horizontal white reference ticks + fiery-orange tilted horizon wing bars
        AppendLineCapsule(OutBuffer, Col1X - DialR - 26.0f * SclY, DialCy, Col1X - DialR - 14.0f * SclY, DialCy, 2.6f, PureWhite);
        AppendLineCapsule(OutBuffer, Col1X + DialR + 14.0f * SclY, DialCy, Col1X + DialR + 26.0f * SclY, DialCy, 2.6f, PureWhite);

        const float CosR = std::cos(RollRad);
        const float SinR = std::sin(RollRad);
        AppendLineCapsule(
            OutBuffer,
            Col1X - CosR * (DialR + 28.0f * SclY), DialCy - SinR * (DialR + 28.0f * SclY),
            Col1X - CosR * (DialR - 18.0f * SclY), DialCy - SinR * (DialR - 18.0f * SclY),
            4.2f * SclY, RollOrange, 5.5f);
        AppendLineCapsule(
            OutBuffer,
            Col1X + CosR * (DialR - 18.0f * SclY), DialCy + SinR * (DialR - 18.0f * SclY),
            Col1X + CosR * (DialR + 28.0f * SclY), DialCy + SinR * (DialR + 28.0f * SclY),
            4.2f * SclY, RollOrange, 5.5f);

        ModularGaugeComponents::AppendComplicationMotif(
            OutBuffer, 28u, Col1X, DialCy + 2.0f * SclY, 92.0f * SclY, 92.0f * SclY,
            PureWhite, PureWhite, RollRad, 0.30f, 11.0f, 0.0f);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "max: 35^", Col1X, Row1Y + 112.0f * SclY, 13.5f * SclY, MutedGrey, TextHorizontalAlign::Center, 0.3f);
    }

    // 5. Right-Top Card: "EVEREST MULTILEVEL / 85% charged" Neon-Green Liquid-Wave Lightning Card
    {
        const float Phase = static_cast<float>(Reading.ElapsedSeconds) * 2.1f;
        ModularGaugeComponents::AppendComplicationMotif(
            OutBuffer, 27u, Col2X, Row0Y, WideW, CardH,
            { 0.36f, 0.93f, 0.46f, 1.0f }, { 0.058f, 0.064f, 0.070f, 1.0f },
            0.0f, 0.85f, Phase, 44.0f * SclY);

        const float Lx = Col2X - 0.5f * WideW + 30.0f;
        const RgbaColor Champagne { 0.78f, 0.71f, 0.52f, 0.96f };
        const RgbaColor NeonMint  { 0.38f, 0.95f, 0.48f, 1.00f };

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "EVEREST", Lx, Row0Y - 102.0f * SclY, 13.5f * SclY, Champagne, TextHorizontalAlign::Left, 1.4f, 0.03f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "MULTILEVEL", Lx, Row0Y - 82.0f * SclY, 13.5f * SclY, Champagne, TextHorizontalAlign::Left, 1.4f, 0.03f);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "85%", Lx, Row0Y - 16.0f * SclY, 50.0f * SclY, NeonMint,
            TextHorizontalAlign::Left, 0.8f, 0.035f, 0.0f, {}, 0.95f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "charged", Lx, Row0Y + 24.0f * SclY, 21.0f * SclY, NeonMint, TextHorizontalAlign::Left, 0.35f);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Hang tight -", Lx, Row0Y + 78.0f * SclY, 14.5f * SclY,
            { 0.88f, 0.90f, 0.92f, 0.96f }, TextHorizontalAlign::Left, 0.3f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "full power soon", Lx, Row0Y + 99.0f * SclY, 14.5f * SclY,
            { 0.88f, 0.90f, 0.92f, 0.96f }, TextHorizontalAlign::Left, 0.3f);
    }

    // 6. Right-Bottom Card: "52% Charged / 2,5 hours for full charge" Solar-Yellow Liquid-Wave Lightning Card
    {
        const float Phase = static_cast<float>(Reading.ElapsedSeconds) * 2.1f + 1.4f;
        ModularGaugeComponents::AppendComplicationMotif(
            OutBuffer, 27u, Col2X, Row1Y, WideW, CardH,
            { 1.00f, 0.84f, 0.04f, 1.0f }, { 0.102f, 0.105f, 0.114f, 0.0f },
            0.0f, 0.52f, Phase, 52.0f * SclY);

        const float Lx = Col2X - 0.5f * WideW + 32.0f;
        const RgbaColor SolarYellow { 1.00f, 0.84f, 0.04f, 1.00f };

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "52%", Lx, Row1Y - 68.0f * SclY, 54.0f * SclY, SolarYellow,
            TextHorizontalAlign::Left, 0.8f, 0.035f, 0.0f, {}, 0.95f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Charged", Lx, Row1Y - 22.0f * SclY, 24.0f * SclY, SolarYellow, TextHorizontalAlign::Left, 0.4f);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "2,5 hours", Lx, Row1Y + 74.0f * SclY, 16.5f * SclY, PureWhite, TextHorizontalAlign::Left, 0.4f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "for full charge", Lx, Row1Y + 97.0f * SclY, 16.5f * SclY, MutedGrey, TextHorizontalAlign::Left, 0.3f);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                           43-ITEM GLOWING VEHICLE INFORMATIONAL TELLTALE MATRIX
//------------------------------------------------------------------------------------------------------------------------

void DashboardWidgetOverlayEncoder::AppendTelltaleMatrix(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration,
    float                              PopupPush01) const
{
    const float W    = static_cast<float>(OutBuffer.QueryWidthPx());
    const float SclY = 1.0f - 0.11f * PopupPush01;
    const float TopY = 44.0f + 56.0f * PopupPush01;

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "VEHICLE INFORMATIONAL LAMPS  -  43 ISO GLOWING INDICATORS",
        56.0f, TopY, 14.5f * SclY, { 0.80f, 0.83f, 0.90f, 0.94f }, TextHorizontalAlign::Left, 1.1f, 0.02f);

    const RgbaColor RedLamp   { 0.98f, 0.22f, 0.18f, 1.00f };
    const RgbaColor AmberLamp { 1.00f, 0.62f, 0.10f, 1.00f };
    const RgbaColor GreenLamp { 0.16f, 0.86f, 0.32f, 1.00f };
    const RgbaColor BlueLamp  { 0.18f, 0.60f, 1.00f, 1.00f };

    struct TelltaleCellSpec
    {
        uint8_t     ColorGroup;
        uint8_t     PictogramKind;
        float       SubMode;
        const char* OverlayText;
        float       TextDyRatio;
        float       TextScaleRatio;
        float       PictogramShiftY;
        bool        FeaturedGlow;
    };

    static constexpr TelltaleCellSpec Cells[43] = {
        { 0u,  0u, 0.0f, "P",   0.02f, 0.25f,  0.00f, false }, // 0  (P) Parking Brake
        { 0u,  0u, 2.0f, "",    0.00f, 0.00f,  0.00f, false }, // 1  (!) Brake Warning
        { 0u,  2u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 2  Seatbelt
        { 0u,  3u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 3  12V Battery
        { 0u,  4u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 4  Door Ajar
        { 0u,  5u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 5  Red Oil Pressure
        { 0u,  6u, 0.0f, "",    0.00f, 0.00f,  0.00f, true  }, // 6  Glowing Red Coolant Temp
        { 0u,  7u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 7  Red Powertrain Gear !
        { 0u,  0u, 3.0f, "",    0.00f, 0.00f,  0.00f, false }, // 8  Red Brake Pedal
        { 0u,  8u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 9  Red Steering !
        { 0u,  9u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 10 Side Mirror Fold
        { 0u, 10u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 11 Hood Open
        { 0u, 10u, 1.0f, "",    0.00f, 0.00f,  0.00f, false }, // 12 Trunk Open
        { 1u,  5u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 13 Amber Oil Level
        { 1u,  8u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 14 Amber Steering !
        { 1u, 11u, 1.0f, "",    0.00f, 0.00f,  0.00f, false }, // 15 ESC Slipping Car
        { 1u, 11u, 1.0f, "OFF", 0.38f, 0.16f, -0.10f, false }, // 16 ESC OFF
        { 1u, 13u, 0.0f, "TC",  0.02f, 0.172f, 0.00f, false }, // 17 (TC) Traction Control
        { 1u,  0u, 0.0f, "ABS", 0.02f, 0.142f, 0.00f, true  }, // 18 Glowing Amber (ABS)
        { 1u, 14u, 2.0f, "",    0.00f, 0.00f,  0.00f, false }, // 19 Amber Rear Fog
        { 1u, 15u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 20 Amber Bulb !
        { 1u, 16u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 21 Check Engine MIL
        { 1u, 17u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 22 Diesel Glow Plug
        { 1u, 255u,0.0f, "EPC", 0.02f, 0.30f,  0.00f, false }, // 23 Amber EPC
        { 1u, 18u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 24 DPF Particulate Filter
        { 1u, 19u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 25 SRS Airbag
        { 1u, 13u, 1.0f, "",    0.00f, 0.00f,  0.00f, false }, // 26 (!) TPMS
        { 1u,  1u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 27 Brake Pad Wear
        { 1u, 20u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 28 Washer Fluid
        { 1u, 21u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 29 Amber Fuel Reserve
        { 1u,  7u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 30 Amber Gearbox !
        { 1u, 15u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 31 Exterior Lamp !
        { 1u, 22u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 32 Amber Lane Departure
        { 2u, 22u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 33 Green Lane Keep
        { 2u, 23u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 34 Green Turn Arrows < >
        { 2u, 14u, 1.0f, "",    0.00f, 0.00f,  0.00f, true  }, // 35 Glowing Green Front Fog
        { 2u, 24u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 36 Adaptive Cruise
        { 2u,  0u, 3.0f, "",    0.00f, 0.00f,  0.00f, false }, // 37 Green Auto-Hold Pedal
        { 2u, 21u, 0.0f, "CNG", 0.38f, 0.16f, -0.11f, false }, // 38 Green CNG Fuel Pump
        { 2u, 23u, 0.0f, "1",  -0.22f, 0.20f,  0.04f, false }, // 39 Green < 1 > Trailer Turn
        { 2u, 24u, 1.0f, "",    0.00f, 0.00f,  0.00f, false }, // 40 Hill Descent Control
        { 3u, 14u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 41 Blue High-Beam
        { 3u,  6u, 0.0f, "",    0.00f, 0.00f,  0.00f, false }, // 42 Blue Cold Coolant
    };

    const float StartX = 104.0f;
    const float StepX  = (W - 208.0f) / 8.0f;
    const float StartY = TopY + 62.0f * SclY;
    const float StepY  = 106.0f * SclY;
    const float QuadSz = 88.0f * SclY;
    const float Pulse  = 0.92f + 0.08f * std::sin(static_cast<float>(Reading.ElapsedSeconds) * 4.2f);

    for (std::size_t Idx = 0u; Idx < 43u; ++Idx)
    {
        const TelltaleCellSpec& Spec = Cells[Idx];
        const std::size_t Col = Idx % 9u;
        const std::size_t Row = Idx / 9u;
        const float Cx = StartX + static_cast<float>(Col) * StepX;
        const float Cy = StartY + static_cast<float>(Row) * StepY;

        RgbaColor Tint = RedLamp;
        if (Spec.ColorGroup == 1u)      Tint = AmberLamp;
        else if (Spec.ColorGroup == 2u) Tint = GreenLamp;
        else if (Spec.ColorGroup == 3u) Tint = BlueLamp;

        bool LiveTriggered = Spec.FeaturedGlow;
        if (Idx == 6u  && Reading.CoolantTempCelsius > 104.0f)  LiveTriggered = true;
        if (Idx == 15u && Reading.EscIntervening)               LiveTriggered = true;
        if (Idx == 16u && !Configuration.StabilityEscEnabled)   LiveTriggered = true;
        if (Idx == 17u && Reading.TcsIntervening)               LiveTriggered = true;
        if (Idx == 18u && Reading.AbsIntervening)               LiveTriggered = true;
        if (Idx == 29u && Reading.FuelFraction01 < 0.20f)       LiveTriggered = true;
        if (Idx == 33u && Reading.AugmentedHud.RoadCarpetEnabled) LiveTriggered = true;
        if (Idx == 36u && Reading.SpeedKph > 45.0f)             LiveTriggered = true;
        if (Idx == 41u && Configuration.WindshieldHudEnabled)   LiveTriggered = true;

        const float GlowLevel = LiveTriggered ? (1.18f * Pulse) : 0.72f;

        // Subtle obsidian cell well + colored ambient halo on every glowing lamp
        PanelBoxParameters Well {};
        Well.CenterX           = Cx;
        Well.CenterY           = Cy;
        Well.WidthPx           = 106.0f * SclY;
        Well.HeightPx          = 92.0f * SclY;
        Well.CornerRadiusPx    = 22.0f * SclY;
        Well.BorderThicknessPx = LiveTriggered ? 1.5f : 1.0f;
        Well.HaloRadiusPx      = LiveTriggered ? 9.5f : 3.5f;
        Well.PrimaryColor      = { 0.052f, 0.056f, 0.070f, 0.92f };
        Well.SecondaryColor    = LiveTriggered
            ? RgbaColor{ Tint.Red, Tint.Green, Tint.Blue, 0.72f }
            : RgbaColor{ Tint.Red * 0.75f, Tint.Green * 0.75f, Tint.Blue * 0.75f, 0.28f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Well);

        if (Spec.PictogramKind < 250u)
        {
            const float DrawSz = (Spec.PictogramShiftY != 0.0f) ? (QuadSz * 0.80f) : QuadSz;
            ModularGaugeComponents::AppendComplicationMotif(
                OutBuffer, 28u, Cx, Cy + Spec.PictogramShiftY * QuadSz, DrawSz, DrawSz,
                Tint, Tint, 0.0f, GlowLevel, static_cast<float>(Spec.PictogramKind), Spec.SubMode);
        }

        if (Spec.OverlayText[0] != '\0')
        {
            ModularGaugeComponents::AppendCharacterRun(
                OutBuffer, Typeface, Spec.OverlayText,
                Cx, Cy + Spec.TextDyRatio * QuadSz, QuadSz * Spec.TextScaleRatio,
                Tint, TextHorizontalAlign::Center, 0.45f, 0.035f,
                LiveTriggered ? 0.50f : 0.34f, { Tint.Red * 0.55f, Tint.Green * 0.55f, Tint.Blue * 0.55f, 0.88f }, 0.88f);
        }
    }

    // Remaining 2 cells of Row 4 (Cols 7..8): Live CAN-Bus Telltale Diagnostics Summary Pill
    {
        const float PillCx = StartX + 7.5f * StepX;
        const float PillCy = StartY + 4.0f * StepY;
        PanelBoxParameters Summary {};
        Summary.CenterX           = PillCx;
        Summary.CenterY           = PillCy;
        Summary.WidthPx           = StepX + 106.0f * SclY;
        Summary.HeightPx          = 92.0f * SclY;
        Summary.CornerRadiusPx    = 22.0f * SclY;
        Summary.BorderThicknessPx = 1.2f;
        Summary.PrimaryColor      = { 0.056f, 0.068f, 0.078f, 0.94f };
        Summary.SecondaryColor    = { 0.18f, 0.84f, 0.46f, 0.58f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Summary);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "BUS DIAGNOSTICS", PillCx, PillCy - 18.0f * SclY, 13.0f * SclY,
            GreenLamp, TextHorizontalAlign::Center, 0.9f);
        char BusSub[40] {};
        std::snprintf(BusSub, sizeof(BusSub), "43 LAMPS  |  %d^C OIL", static_cast<int>(std::lround(Reading.OilTempCelsius)));
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, BusSub, PillCx, PillCy + 12.0f * SclY, 14.5f * SclY,
            { 0.94f, 0.96f, 0.99f, 0.96f }, TextHorizontalAlign::Center, 0.4f);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                    DARK-GLASS BENTO TELEMETRY SUITE (IMAGE 4)
//------------------------------------------------------------------------------------------------------------------------

void DashboardWidgetOverlayEncoder::AppendBentoTelemetrySuite(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration,
    bool                               RightHalfCompact,
    float                              PopupPush01) const
{
    const float W    = static_cast<float>(OutBuffer.QueryWidthPx());
    const float Gap  = 18.0f - 4.0f * PopupPush01;
    const float AreaL= RightHalfCompact ? 516.0f : 52.0f;
    const float AreaR= W - 44.0f;
    const float FullW= AreaR - AreaL;
    const float HalfW= 0.5f * (FullW - Gap);
    const float LeftX= AreaL + 0.5f * HalfW;
    const float RghtX= AreaR - 0.5f * HalfW;

    const float CardH  = 176.0f - 24.0f * PopupPush01;
    const float WideH  = 182.0f - 26.0f * PopupPush01;
    const float Row1Cy = 122.0f + 56.0f * PopupPush01;
    const float Row2Cy = Row1Cy + CardH + Gap;
    const float Row3Cy = Row2Cy + 0.5f * CardH + Gap + 0.5f * WideH;
    const float SclY   = CardH / 176.0f;

    const RgbaColor CardBg      { 0.082f, 0.078f, 0.106f, 0.98f };
    const RgbaColor CardRim     { 0.19f,  0.19f,  0.25f,  0.76f };
    const RgbaColor TitleWhite  { 0.96f,  0.96f,  0.99f,  0.96f };
    const RgbaColor PureWhite   { 1.00f,  1.00f,  1.00f,  1.00f };
    const RgbaColor MutedLabel  { 0.52f,  0.52f,  0.60f,  0.92f };
    const RgbaColor CoralAccent { 0.96f,  0.46f,  0.38f,  1.00f };

    auto AppendGlassCard = [&](float Cx, float Cy, float Cw, float Ch)
    {
        PanelBoxParameters Card {};
        Card.CenterX           = Cx;
        Card.CenterY           = Cy;
        Card.WidthPx           = Cw;
        Card.HeightPx          = Ch;
        Card.CornerRadiusPx    = 26.0f;
        Card.BorderThicknessPx = 1.2f;
        Card.Gradient          = BoxGradientDirection::VerticalLinear;
        Card.PrimaryColor      = CardBg;
        Card.SecondaryColor    = CardRim;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Card);
    };

    // 1. Top-Left Card: "Fuel Forecast" (matching Image 4 "Energy Forecast")
    {
        AppendGlassCard(LeftX, Row1Cy, HalfW, CardH);
        const float Lx = LeftX - 0.5f * HalfW + 26.0f;
        const float Rx = LeftX + 0.5f * HalfW - 26.0f;

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Fuel Forecast", Lx, Row1Cy - 56.0f * SclY, 16.0f, TitleWhite, TextHorizontalAlign::Left, 0.4f, 0.025f, 0.0f, {}, 0.96f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, ">", Rx, Row1Cy - 56.0f * SclY, 16.0f, MutedLabel, TextHorizontalAlign::Right, 0.0f, 0.01f);

        // Glowing coral indicator dot inside soft coral halo + bold "71%"
        PanelBoxParameters DotHalo {};
        DotHalo.CenterX        = Lx + 9.0f;
        DotHalo.CenterY        = Row1Cy - 12.0f * SclY;
        DotHalo.WidthPx        = 20.0f;
        DotHalo.HeightPx       = 20.0f;
        DotHalo.CornerRadiusPx = 10.0f;
        DotHalo.PrimaryColor   = { 0.96f, 0.46f, 0.38f, 0.24f };
        DotHalo.SecondaryColor = DotHalo.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, DotHalo);

        DotHalo.WidthPx        = 9.0f;
        DotHalo.HeightPx       = 9.0f;
        DotHalo.CornerRadiusPx = 4.5f;
        DotHalo.PrimaryColor   = CoralAccent;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, DotHalo);

        const int FuelPct = std::clamp(static_cast<int>(std::lround(Reading.FuelFraction01 * 100.0f)), 0, 100);
        char NumStr[16] {};
        std::snprintf(NumStr, sizeof(NumStr), "%d", FuelPct);
        const float NumX  = Lx + 28.0f;
        const float NumW  = ModularGaugeComponents::MeasureCharacterRunWidth(Typeface, NumStr, 35.0f * SclY, 0.6f, 0.95f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, NumStr, NumX, Row1Cy - 12.0f * SclY, 35.0f * SclY, PureWhite, TextHorizontalAlign::Left, 0.6f, 0.035f, 0.0f, {}, 0.95f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "%", NumX + NumW + 4.0f, Row1Cy - 6.0f * SclY, 19.0f * SclY, TitleWhite, TextHorizontalAlign::Left, 0.0f, 0.02f, 0.0f, {}, 0.95f);

        const float GraphY = Row1Cy + 42.0f * SclY;
        const float SpanW  = Rx - Lx;
        for (int G = 0; G < 5; ++G)
        {
            const float Gx = Lx + SpanW * (static_cast<float>(G) / 4.0f);
            AppendLineCapsule(OutBuffer, Gx, Row1Cy + 18.0f * SclY, Gx, Row1Cy + 64.0f * SclY, 1.1f, { 1.0f, 1.0f, 1.0f, 0.07f });
        }

        const float MidX = Lx + SpanW * 0.48f;
        const float MidY = GraphY - 4.0f * SclY;
        for (int D = 0; D < 4; ++D)
        {
            const float T0 = static_cast<float>(D) * 0.24f;
            const float T1 = T0 + 0.14f;
            AppendLineCapsule(
                OutBuffer,
                Lx + (MidX - 14.0f - Lx) * T0, GraphY + (2.0f - 5.0f * T0) * SclY,
                Lx + (MidX - 14.0f - Lx) * T1, GraphY + (2.0f - 5.0f * T1) * SclY,
                3.4f, { 0.72f, 0.36f, 0.34f, 0.88f });
        }

        ModularGaugeComponents::AppendQuadraticBezier(
            OutBuffer,
            MidX + 8.0f, MidY + 1.0f * SclY,
            Lx + SpanW * 0.76f, MidY + 4.0f * SclY,
            Rx, GraphY + 20.0f * SclY,
            2.4f, CoralAccent, { 0.92f, 0.36f, 0.48f, 0.96f });

        PanelBoxParameters RingNode {};
        RingNode.CenterX           = MidX;
        RingNode.CenterY           = MidY;
        RingNode.WidthPx           = 15.0f;
        RingNode.HeightPx          = 15.0f;
        RingNode.CornerRadiusPx    = 7.5f;
        RingNode.BorderThicknessPx = 3.4f;
        RingNode.HaloRadiusPx      = 8.0f;
        RingNode.PrimaryColor      = CardBg;
        RingNode.SecondaryColor    = CoralAccent;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, RingNode);
    }

    // 2. Top-Right Card: "Reaction Time"
    {
        AppendGlassCard(RghtX, Row1Cy, HalfW, CardH);
        const float Lx = RghtX - 0.5f * HalfW + 26.0f;
        const float Rx = RghtX + 0.5f * HalfW - 26.0f;

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Reaction Time", Lx, Row1Cy - 56.0f * SclY, 16.0f, TitleWhite, TextHorizontalAlign::Left, 0.4f, 0.025f, 0.0f, {}, 0.96f);

        ModularGaugeComponents::AppendComplicationMotif(
            OutBuffer, 10u, Lx + 11.0f, Row1Cy - 12.0f * SclY, 22.0f, 22.0f, { 0.68f, 0.62f, 0.98f, 1.0f });

        const int RespMs = std::clamp(static_cast<int>(std::lround(245.0f - Reading.Throttle01 * 58.0f - Reading.Brake01 * 42.0f)), 118, 290);
        char MsVal[16] {};
        std::snprintf(MsVal, sizeof(MsVal), "%d", RespMs);
        const float NumX = Lx + 30.0f;
        const float NumW = ModularGaugeComponents::MeasureCharacterRunWidth(Typeface, MsVal, 35.0f * SclY, 0.6f, 0.95f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, MsVal, NumX, Row1Cy - 12.0f * SclY, 35.0f * SclY, PureWhite, TextHorizontalAlign::Left, 0.6f, 0.035f, 0.0f, {}, 0.95f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "ms", NumX + NumW + 6.0f, Row1Cy - 6.0f * SclY, 19.0f * SclY, TitleWhite, TextHorizontalAlign::Left, 0.3f, 0.02f, 0.0f, {}, 0.95f);

        const float Fill01 = std::clamp((static_cast<float>(RespMs) - 100.0f) / 190.0f, 0.12f, 0.90f);
        ModularGaugeComponents::AppendComplicationMotif(
            OutBuffer, 8u, 0.5f * (Lx + Rx), Row1Cy + 34.0f * SclY, Rx - Lx, 14.0f,
            { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, 0.0f, Fill01, 0.0f);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "100", Lx, Row1Cy + 58.0f * SclY, 12.5f, MutedLabel, TextHorizontalAlign::Left, 0.3f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "200", Lx + (Rx - Lx) * 0.54f, Row1Cy + 58.0f * SclY, 12.5f, MutedLabel, TextHorizontalAlign::Center, 0.3f);
    }

    // 3. Middle-Left Card: "Traction Risk"
    {
        AppendGlassCard(LeftX, Row2Cy, HalfW, CardH);
        const float Lx = LeftX - 0.5f * HalfW + 26.0f;
        const float Rx = LeftX + 0.5f * HalfW - 26.0f;

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Traction Risk", Lx, Row2Cy - 56.0f * SclY, 16.0f, TitleWhite, TextHorizontalAlign::Left, 0.4f, 0.025f, 0.0f, {}, 0.96f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, ">", Rx, Row2Cy - 56.0f * SclY, 16.0f, MutedLabel, TextHorizontalAlign::Right, 0.0f, 0.01f);

        const float LatAbs = std::fabs(Reading.LateralG);
        const int   Tier   = (Reading.EscIntervening || LatAbs > 0.72f) ? 2 : ((LatAbs > 0.32f) ? 1 : 0);
        const char* TierLbl = (Tier == 2) ? "High" : ((Tier == 1) ? "Moderate" : "Low");
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, TierLbl, Lx, Row2Cy - 10.0f * SclY, 32.0f * SclY, PureWhite, TextHorizontalAlign::Left, 0.4f, 0.03f, 0.0f, {}, 0.96f);

        const float SegGap = 7.0f;
        const float SegW   = ((Rx - Lx) - 2.0f * SegGap) / 3.0f;
        const float LeftHs[3]  { 7.5f * SclY,  10.0f * SclY, 12.5f * SclY };
        const float RightHs[3] { 9.8f * SclY,  12.2f * SclY, 14.5f * SclY };

        for (int S = 0; S < 3; ++S)
        {
            const bool Lit = (S <= Tier);
            const RgbaColor C0 = Lit
                ? ((Tier == 2) ? RgbaColor{ 0.98f, 0.42f, 0.32f, 1.0f } : RgbaColor{ 0.98f, 0.78f, 0.48f, 1.0f })
                : RgbaColor{ 0.17f, 0.17f, 0.21f, 1.0f };
            const RgbaColor C1 = Lit
                ? ((Tier == 2) ? RgbaColor{ 0.94f, 0.24f, 0.22f, 1.0f } : RgbaColor{ 0.96f, 0.62f, 0.32f, 1.0f })
                : RgbaColor{ 0.17f, 0.17f, 0.21f, 1.0f };

            ModularGaugeComponents::AppendComplicationMotif(
                OutBuffer, 7u, Lx + (SegW + SegGap) * static_cast<float>(S) + 0.5f * SegW, Row2Cy + 42.0f * SclY,
                SegW, 28.0f * SclY, C0, C1, 0.0f, LeftHs[S], RightHs[S]);
        }
    }

    // 4. Middle-Right Card: "Regen Recovery"
    {
        AppendGlassCard(RghtX, Row2Cy, HalfW, CardH);
        const float Lx = RghtX - 0.5f * HalfW + 26.0f;
        const float Rx = RghtX + 0.5f * HalfW - 26.0f;

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Regen Recovery", Lx, Row2Cy - 56.0f * SclY, 16.0f, TitleWhite, TextHorizontalAlign::Left, 0.4f, 0.025f, 0.0f, {}, 0.96f);

        ModularGaugeComponents::AppendComplicationMotif(
            OutBuffer, 11u, Lx + 11.0f, Row2Cy - 12.0f * SclY, 23.0f, 23.0f, { 0.26f, 0.88f, 0.78f, 1.0f });

        const int RecPct = std::clamp(static_cast<int>(std::lround(61.0f + Reading.Brake01 * 28.0f + Reading.Throttle01 * 8.0f)), 12, 99);
        char RecTxt[16] {};
        std::snprintf(RecTxt, sizeof(RecTxt), "%d", RecPct);
        const float NumX = Lx + 31.0f;
        const float NumW = ModularGaugeComponents::MeasureCharacterRunWidth(Typeface, RecTxt, 35.0f * SclY, 0.6f, 0.95f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, RecTxt, NumX, Row2Cy - 12.0f * SclY, 35.0f * SclY, PureWhite, TextHorizontalAlign::Left, 0.6f, 0.035f, 0.0f, {}, 0.95f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "%", NumX + NumW + 4.0f, Row2Cy - 6.0f * SclY, 19.0f * SclY, TitleWhite, TextHorizontalAlign::Left, 0.0f, 0.02f, 0.0f, {}, 0.95f);

        ModularGaugeComponents::AppendComplicationMotif(
            OutBuffer, 8u, 0.5f * (Lx + Rx), Row2Cy + 34.0f * SclY, Rx - Lx, 14.0f,
            { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, 0.0f, static_cast<float>(RecPct) * 0.01f, 1.0f);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "0", Lx, Row2Cy + 58.0f * SclY, 12.5f, MutedLabel, TextHorizontalAlign::Left, 0.3f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "50", 0.5f * (Lx + Rx), Row2Cy + 58.0f * SclY, 12.5f, MutedLabel, TextHorizontalAlign::Center, 0.3f);
    }

    // 5. Bottom Wide Card: "Powertrain Feel" + Two-Tone Faceted Golden Lightning Bolt
    {
        const float WideCx = 0.5f * (AreaL + AreaR);
        AppendGlassCard(WideCx, Row3Cy, FullW, WideH);
        const float Lx = AreaL + 28.0f;

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Powertrain Feel", Lx, Row3Cy - 54.0f * SclY, 16.0f, TitleWhite, TextHorizontalAlign::Left, 0.4f, 0.025f, 0.0f, {}, 0.96f);

        const char* FeelHeadline = "Twin-Turbo Armed";
        if (Configuration.DriveProfile == VehicleDriveProfile::Comfort)
        {
            FeelHeadline = "Balanced Grand Tour";
        }
        else if (Configuration.DriveProfile == VehicleDriveProfile::Track)
        {
            FeelHeadline = "Corsa Track Vectoring";
        }
        else if (Configuration.DriveProfile == VehicleDriveProfile::Drift)
        {
            FeelHeadline = "Rear Slip Unlocked";
        }

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, FeelHeadline, Lx, Row3Cy + 2.0f * SclY, 27.0f * SclY, PureWhite, TextHorizontalAlign::Left, 0.4f, 0.03f, 0.0f, {}, 0.96f);

        char EntryTxt[48] {};
        std::snprintf(EntryTxt, sizeof(EntryTxt), "%d km/h  -  4 Dashboard Displays Synced",
            static_cast<int>(std::lround(Reading.SpeedKph)));
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, EntryTxt, Lx, Row3Cy + 42.0f * SclY, 14.0f * SclY, MutedLabel, TextHorizontalAlign::Left, 0.3f, 0.015f, 0.0f, {}, 0.96f);

        ModularGaugeComponents::AppendComplicationMotif(
            OutBuffer, 6u, AreaR - 92.0f, Row3Cy + 6.0f * SclY, 142.0f * SclY, 142.0f * SclY, { 1.0f, 1.0f, 1.0f, 1.0f });
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                  1-5s SELF-DESTRUCTING TRANSIENT DASHBOARD POPUPS
//------------------------------------------------------------------------------------------------------------------------

void DashboardWidgetOverlayEncoder::AppendTransientPopups(
    InstrumentPrimitiveBuffer&      OutBuffer,
    const ProceduralTypefaceSheet&  Typeface,
    const VehicleInstrumentReading& Reading) const
{
    if (ActivePopups_.empty())
    {
        return;
    }

    const float W         = static_cast<float>(OutBuffer.QueryWidthPx());
    const bool  TwoActive = (ActivePopups_.size() >= 2u);
    const float CardW     = TwoActive ? 568.0f : 580.0f;
    const float CardH     = 74.0f;

    for (std::size_t Idx = 0u; Idx < ActivePopups_.size(); ++Idx)
    {
        const TransientDashboardPopup& Popup = ActivePopups_[Idx];

        const float EnterT = SmoothStep01(Popup.AgeSeconds / 0.22f);
        const float ExitT  = SmoothStep01(Popup.RemainingSeconds / 0.32f);
        const float Vis    = EnterT * ExitT;
        if (Vis <= 0.01f)
        {
            continue;
        }

        const float CenterX = TwoActive
            ? (Idx == 0u ? (0.5f * W - 0.5f * CardW - 12.0f) : (0.5f * W + 0.5f * CardW + 12.0f))
            : (0.5f * W);
        const float SlideY = -(1.0f - EnterT) * 28.0f - (1.0f - ExitT) * 18.0f;
        const float CardY  = 46.0f + SlideY;

        RgbaColor Accent { 0.98f, 0.62f, 0.16f, Vis };
        switch (Popup.Kind)
        {
            case DashboardPopupKind::FuelLowWarning:        Accent = { 0.98f, 0.64f, 0.18f, Vis }; break;
            case DashboardPopupKind::CrewChatMessage:       Accent = { 0.16f, 0.64f, 1.00f, Vis }; break;
            case DashboardPopupKind::HazardProximityAlert:  Accent = { 0.98f, 0.26f, 0.26f, Vis }; break;
            case DashboardPopupKind::TirePressureWarning:   Accent = { 0.98f, 0.74f, 0.22f, Vis }; break;
            case DashboardPopupKind::EmergencySosReady:     Accent = { 0.94f, 0.27f, 0.22f, Vis }; break;
            case DashboardPopupKind::RangeForecastAdvisory: Accent = { 0.26f, 0.88f, 0.78f, Vis }; break;
            case DashboardPopupKind::Count:                 break;
        }

        PanelBoxParameters Capsule {};
        Capsule.CenterX           = CenterX;
        Capsule.CenterY           = CardY;
        Capsule.WidthPx           = CardW;
        Capsule.HeightPx          = CardH;
        Capsule.CornerRadiusPx    = 37.0f;
        Capsule.BorderThicknessPx = 1.6f;
        Capsule.HaloRadiusPx      = 10.0f;
        Capsule.PrimaryColor      = { 0.055f, 0.060f, 0.082f, 0.97f * Vis };
        Capsule.SecondaryColor    = { Accent.Red, Accent.Green, Accent.Blue, 0.82f * Vis };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Capsule);

        const float PlaqueX = CenterX - 0.5f * CardW + 38.0f;
        switch (Popup.Kind)
        {
            case DashboardPopupKind::FuelLowWarning:
                ModularGaugeComponents::AppendComplicationMotif(
                    OutBuffer, 1u, PlaqueX, CardY, 52.0f, 52.0f,
                    { 1.0f, 1.0f, 1.0f, Vis }, { 1.0f, 1.0f, 1.0f, Vis }, 0.0f, 0.18f, Reading.ElapsedSeconds * 3.0f);
                ModularGaugeComponents::AppendComplicationMotif(
                    OutBuffer, 2u, PlaqueX, CardY - 5.0f, 17.0f, 19.0f, { 1.0f, 0.76f, 0.28f, Vis });
                break;
            case DashboardPopupKind::CrewChatMessage:
                ModularGaugeComponents::AppendComplicationMotif(
                    OutBuffer, 4u, PlaqueX, CardY, 52.0f, 52.0f,
                    { 1.0f, 1.0f, 1.0f, Vis }, { 1.0f, 1.0f, 1.0f, Vis }, 0.0f, 1.0f);
                break;
            case DashboardPopupKind::HazardProximityAlert:
                ModularGaugeComponents::AppendComplicationMotif(
                    OutBuffer, 5u, PlaqueX, CardY, 52.0f, 52.0f, { 1.0f, 1.0f, 1.0f, Vis });
                break;
            case DashboardPopupKind::EmergencySosReady:
                ModularGaugeComponents::AppendComplicationMotif(
                    OutBuffer, 0u, PlaqueX, CardY, 52.0f, 52.0f,
                    { 0.92f, 0.27f, 0.22f, Vis }, { 0.54f, 0.13f, 0.11f, Vis });
                ModularGaugeComponents::AppendCharacterRun(
                    OutBuffer, Typeface, "SOS", PlaqueX, CardY + 1.0f, 11.5f, { 1.0f, 1.0f, 1.0f, Vis }, TextHorizontalAlign::Center, 0.8f, 0.03f);
                break;
            case DashboardPopupKind::TirePressureWarning:
                ModularGaugeComponents::AppendComplicationMotif(
                    OutBuffer, 10u, PlaqueX, CardY, 46.0f, 46.0f, Accent);
                break;
            case DashboardPopupKind::RangeForecastAdvisory:
                ModularGaugeComponents::AppendComplicationMotif(
                    OutBuffer, 6u, PlaqueX, CardY, 48.0f, 48.0f, { 1.0f, 1.0f, 1.0f, Vis });
                break;
            case DashboardPopupKind::Count:
                break;
        }

        const float TextLeft = PlaqueX + 38.0f;
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Popup.Headline, TextLeft, CardY - 14.0f, 16.5f,
            { 0.99f, 0.99f, 1.00f, Vis }, TextHorizontalAlign::Left, 0.4f, 0.03f, 0.0f, {}, 0.96f);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Popup.Subline, TextLeft, CardY + 5.0f, 12.0f,
            { 0.72f, 0.75f, 0.82f, 0.94f * Vis }, TextHorizontalAlign::Left, 0.3f, 0.015f, 0.0f, {}, 0.96f);

        char TimerText[16] {};
        std::snprintf(TimerText, sizeof(TimerText), "%0.1fs", std::max(0.0f, Popup.RemainingSeconds));
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, TimerText, CenterX + 0.5f * CardW - 22.0f, CardY - 14.0f, 12.5f,
            Accent, TextHorizontalAlign::Right, 0.3f, 0.025f);

        const float BarW    = CardW - 108.0f;
        const float BarLeft = TextLeft;
        const float BarY    = CardY + 22.0f;
        const float Ratio   = std::clamp(Popup.RemainingSeconds / std::max(Popup.TotalSeconds, 0.1f), 0.0f, 1.0f);

        AppendLineCapsule(OutBuffer, BarLeft, BarY, BarLeft + BarW, BarY, 3.6f, { 0.18f, 0.20f, 0.26f, 0.88f * Vis });
        if (Ratio > 0.02f)
        {
            AppendLineCapsule(OutBuffer, BarLeft, BarY, BarLeft + BarW * Ratio, BarY, 3.6f, Accent, 2.5f);
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                             PRIMARY TICK & HIT-TESTING
//------------------------------------------------------------------------------------------------------------------------

void DashboardWidgetOverlayEncoder::EncodeSurface(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    OutBuffer.ResetEntries();
    LastSurfaceWidthPx_  = OutBuffer.QueryWidthPx();
    LastSurfaceHeightPx_ = OutBuffer.QueryHeightPx();

    AdvancePopupLifecycle(Reading, Configuration);

    if (Configuration.WidgetLayout == DashboardWidgetLayout::Hidden)
    {
        return;
    }

    float PopupPush01 = 0.0f;
    for (const TransientDashboardPopup& Popup : ActivePopups_)
    {
        const float Vis = SmoothStep01(Popup.AgeSeconds / 0.22f) * SmoothStep01(Popup.RemainingSeconds / 0.32f);
        PopupPush01 = std::max(PopupPush01, Vis);
    }

    // Pure deep-obsidian OLED dashboard canvas backdrop
    PanelBoxParameters Backdrop {};
    Backdrop.CenterX        = 0.5f * static_cast<float>(LastSurfaceWidthPx_);
    Backdrop.CenterY        = 0.5f * static_cast<float>(LastSurfaceHeightPx_);
    Backdrop.WidthPx        = static_cast<float>(LastSurfaceWidthPx_);
    Backdrop.HeightPx       = static_cast<float>(LastSurfaceHeightPx_);
    Backdrop.CornerRadiusPx = 0.0f;
    Backdrop.Gradient       = BoxGradientDirection::VerticalLinear;
    Backdrop.PrimaryColor   = { 0.028f, 0.030f, 0.040f, 1.0f };
    Backdrop.SecondaryColor = { 0.018f, 0.020f, 0.026f, 1.0f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Backdrop);

    switch (Configuration.WidgetLayout)
    {
        case DashboardWidgetLayout::CircularComplications:
            AppendComplicationMatrix(OutBuffer, Typeface, Reading, false, PopupPush01);
            break;
        case DashboardWidgetLayout::HorologicalComplications:
            AppendHorologicalMatrix(OutBuffer, Typeface, Reading, Configuration, PopupPush01);
            break;
        case DashboardWidgetLayout::EvDynamicsCards:
            AppendEvDynamicsSuite(OutBuffer, Typeface, Reading, Configuration, PopupPush01);
            break;
        case DashboardWidgetLayout::VehicleTelltaleGrid:
            AppendTelltaleMatrix(OutBuffer, Typeface, Reading, Configuration, PopupPush01);
            break;
        case DashboardWidgetLayout::BentoTelemetryCards:
            AppendBentoTelemetrySuite(OutBuffer, Typeface, Reading, Configuration, false, PopupPush01);
            break;
        case DashboardWidgetLayout::HybridDriverDock:
            AppendComplicationMatrix(OutBuffer, Typeface, Reading, true, PopupPush01);
            AppendBentoTelemetrySuite(OutBuffer, Typeface, Reading, Configuration, true, PopupPush01);
            break;
        case DashboardWidgetLayout::TransientPopupsOnly:
            ModularGaugeComponents::AppendCharacterRun(
                OutBuffer, Typeface, "Dashboard Standby  -  Active Alerts Only",
                0.5f * static_cast<float>(LastSurfaceWidthPx_), 0.46f * static_cast<float>(LastSurfaceHeightPx_),
                18.0f, { 0.42f, 0.45f, 0.52f, 0.72f }, TextHorizontalAlign::Center, 0.5f);
            break;
        case DashboardWidgetLayout::Hidden:
        case DashboardWidgetLayout::Count:
            return;
    }

    AppendBottomNavigationDock(OutBuffer, Typeface, Configuration.WidgetLayout);
    AppendTransientPopups(OutBuffer, Typeface, Reading);
}

DashboardWidgetTouchResult DashboardWidgetOverlayEncoder::EvaluateTouchNormalized(
    float NormalizedU,
    float NormalizedV) const noexcept
{
    DashboardWidgetTouchResult Result {};
    const float W  = static_cast<float>(LastSurfaceWidthPx_);
    const float H  = static_cast<float>(LastSurfaceHeightPx_);
    const float Px = NormalizedU * W;
    const float Py = NormalizedV * H;

    // 1. Check active popup tap-to-dismiss (side-by-side top shelf at Y = 48 px)
    const bool  TwoActive = (ActivePopups_.size() >= 2u);
    const float CardW     = TwoActive ? 568.0f : 580.0f;
    for (std::size_t Idx = 0u; Idx < ActivePopups_.size(); ++Idx)
    {
        const float Cx = TwoActive
            ? (Idx == 0u ? (0.5f * W - 0.5f * CardW - 12.0f) : (0.5f * W + 0.5f * CardW + 12.0f))
            : (0.5f * W);
        if (std::fabs(Px - Cx) <= 0.5f * CardW && std::fabs(Py - 48.0f) <= 38.0f)
        {
            Result.DismissedPopupIndex = static_cast<int32_t>(Idx);
            return Result;
        }
    }

    // 2. Check 7-slot bottom navigation dock tabs (Rings | Chrono | EV Roll | Purple Orb | Telltales | Stats | Hybrid)
    if (Py >= H - 78.0f)
    {
        Result.LayoutModeCycled = true;
        if (NormalizedU < 0.160f)      Result.SelectedLayoutIndex = 0u;   // CircularComplications
        else if (NormalizedU < 0.285f) Result.SelectedLayoutIndex = 1u;   // HorologicalComplications
        else if (NormalizedU < 0.415f) Result.SelectedLayoutIndex = 2u;   // EvDynamicsCards
        else if (NormalizedU < 0.585f) Result.SelectedLayoutIndex = 255u; // Center Purple Orb: cycle next!
        else if (NormalizedU < 0.718f) Result.SelectedLayoutIndex = 3u;   // VehicleTelltaleGrid
        else if (NormalizedU < 0.842f) Result.SelectedLayoutIndex = 4u;   // BentoTelemetryCards
        else                           Result.SelectedLayoutIndex = 5u;   // HybridDriverDock
        return Result;
    }

    return Result;
}

void DashboardWidgetOverlayEncoder::Finalize() noexcept
{
    ActivePopups_.clear();
}

} // namespace Frontier::Components::Instrumentation
