/*============================================================================================================================================
                                                    MODULARGAUGECOMPONENTS.CPP
============================================================================================================================================*/
// 🧩 Implementation of composable GPU shader UI components emitting 96-byte InstrumentPrimitiveEntry records

#include "Engine/Components/Instrumentation/ModularGaugeComponents.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Frontier::Components::Instrumentation
{

namespace
{

void AssignRgba(float Dst[4], const RgbaColor& Src) noexcept
{
    Dst[0] = Src.Red;
    Dst[1] = Src.Green;
    Dst[2] = Src.Blue;
    Dst[3] = Src.Alpha;
}

} // namespace

void ModularGaugeComponents::AppendRoundedPanel(
    InstrumentPrimitiveBuffer& Buffer,
    const PanelBoxParameters&  Parameters)
{
    InstrumentPrimitiveEntry Entry {};
    Entry.BoundsCenterHalf[0] = Parameters.CenterX;
    Entry.BoundsCenterHalf[1] = Parameters.CenterY;
    Entry.BoundsCenterHalf[2] = std::max(0.5f, 0.5f * Parameters.WidthPx);
    Entry.BoundsCenterHalf[3] = std::max(0.5f, 0.5f * Parameters.HeightPx);
    AssignRgba(Entry.PrimaryRgba, Parameters.PrimaryColor);
    AssignRgba(Entry.SecondaryRgba, Parameters.SecondaryColor);
    Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::RoundedBox);
    Entry.ShapeParameters0[1] = Parameters.RotationRadians;
    Entry.ShapeParameters0[2] = Parameters.CornerRadiusPx;
    Entry.ShapeParameters0[3] = Parameters.BorderThicknessPx;
    Entry.ShapeParameters1[0] = static_cast<float>(Parameters.Gradient);
    Entry.ShapeParameters1[1] = Parameters.HaloRadiusPx;
    Entry.ShapeParameters1[2] = Parameters.DotMatrixPitchPx;
    Entry.ShapeParameters1[3] = Parameters.ChamferCorners ? 1.0f : 0.0f;
    Buffer.AppendEntry(Entry);
}

void ModularGaugeComponents::AppendOrientedBar(
    InstrumentPrimitiveBuffer& Buffer,
    float                      StartX,
    float                      StartY,
    float                      EndX,
    float                      EndY,
    float                      ThicknessPx,
    const RgbaColor&           PrimaryTint,
    float                      CornerRadiusPx,
    float                      GlareRadiusPx)
{
    const float Dx  = EndX - StartX;
    const float Dy  = EndY - StartY;
    const float Len = std::hypot(Dx, Dy);
    if (Len < 0.25f)
    {
        return;
    }
    PanelBoxParameters Bar {};
    Bar.CenterX         = 0.5f * (StartX + EndX);
    Bar.CenterY         = 0.5f * (StartY + EndY);
    Bar.WidthPx         = Len;
    Bar.HeightPx        = ThicknessPx;
    Bar.CornerRadiusPx  = CornerRadiusPx;
    Bar.RotationRadians = std::atan2(Dy, Dx);
    Bar.HaloRadiusPx    = GlareRadiusPx;
    Bar.PrimaryColor    = PrimaryTint;
    Bar.SecondaryColor  = PrimaryTint;
    AppendRoundedPanel(Buffer, Bar);
}

void ModularGaugeComponents::AppendRadialArc(
    InstrumentPrimitiveBuffer& Buffer,
    const RadialArcParameters& Parameters)
{
    const float BoundHalf = Parameters.OuterRadiusPx + Parameters.HaloRadiusPx + 4.0f;
    InstrumentPrimitiveEntry Entry {};
    Entry.BoundsCenterHalf[0] = Parameters.CenterX;
    Entry.BoundsCenterHalf[1] = Parameters.CenterY;
    Entry.BoundsCenterHalf[2] = BoundHalf;
    Entry.BoundsCenterHalf[3] = BoundHalf;
    AssignRgba(Entry.PrimaryRgba, Parameters.StartColor);
    AssignRgba(Entry.SecondaryRgba, Parameters.EndColor);
    Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::SweptCircularArc);
    Entry.ShapeParameters0[1] = Parameters.FiligreeMode;
    Entry.ShapeParameters0[2] = Parameters.InnerRadiusPx;
    Entry.ShapeParameters0[3] = Parameters.OuterRadiusPx;
    Entry.ShapeParameters1[0] = Parameters.StartAngleRad;
    Entry.ShapeParameters1[1] = Parameters.SweepAngleRad;
    Entry.ShapeParameters1[2] = Parameters.HaloRadiusPx;
    Entry.ShapeParameters1[3] = Parameters.RoundCapsEnabled ? 1.0f : 0.0f;
    Buffer.AppendEntry(Entry);
}

void ModularGaugeComponents::AppendPolarTickRing(
    InstrumentPrimitiveBuffer&     Buffer,
    const PolarTickRingParameters& Parameters)
{
    const float BoundHalf = Parameters.OuterRadius + 4.0f;
    InstrumentPrimitiveEntry Entry {};
    Entry.BoundsCenterHalf[0] = Parameters.CenterX;
    Entry.BoundsCenterHalf[1] = Parameters.CenterY;
    Entry.BoundsCenterHalf[2] = BoundHalf;
    Entry.BoundsCenterHalf[3] = BoundHalf;
    AssignRgba(Entry.PrimaryRgba, Parameters.NormalColor);
    AssignRgba(Entry.SecondaryRgba, Parameters.RedlineColor);
    Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::PolarTickRing);
    Entry.ShapeParameters0[1] = Parameters.MajorHalfWidthPx;
    Entry.ShapeParameters0[2] = Parameters.MajorInnerRadius;
    Entry.ShapeParameters0[3] = Parameters.OuterRadius;
    Entry.ShapeParameters1[0] = Parameters.StartAngleRad;
    Entry.ShapeParameters1[1] = Parameters.SweepAngleRad;
    Entry.ShapeParameters1[2] = static_cast<float>(std::max(2u, Parameters.TotalTickCount));
    Entry.ShapeParameters1[3] =
        static_cast<float>(std::max(1u, Parameters.MajorTickStride)) +
        std::clamp(Parameters.RedlineStartFrac, 0.01f, 0.99f);
    Buffer.AppendEntry(Entry);
}

void ModularGaugeComponents::AppendTaperedNeedle(
    InstrumentPrimitiveBuffer&     Buffer,
    const TaperedNeedleParameters& Parameters)
{
    const float BoundHalf = std::max(Parameters.TipRadius, std::fabs(Parameters.InnerStartRadius)) + Parameters.BossRadiusPx + 8.0f;
    InstrumentPrimitiveEntry Entry {};
    Entry.BoundsCenterHalf[0] = Parameters.CenterX;
    Entry.BoundsCenterHalf[1] = Parameters.CenterY;
    Entry.BoundsCenterHalf[2] = BoundHalf;
    Entry.BoundsCenterHalf[3] = BoundHalf;
    AssignRgba(Entry.PrimaryRgba, Parameters.NeedleColor);
    AssignRgba(Entry.SecondaryRgba, Parameters.TrailColor);
    Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::TaperedNeedle);
    Entry.ShapeParameters0[1] = Parameters.AngleRadians;
    Entry.ShapeParameters0[2] = Parameters.RootHalfWidthPx;
    Entry.ShapeParameters0[3] = Parameters.TipRadius;
    Entry.ShapeParameters1[0] = Parameters.TrailSweepRadians;
    Entry.ShapeParameters1[1] = Parameters.BossRadiusPx;
    Entry.ShapeParameters1[2] = Parameters.InnerStartRadius;
    Entry.ShapeParameters1[3] = Parameters.TipHalfWidthPx;
    Buffer.AppendEntry(Entry);
}

void ModularGaugeComponents::AppendChevronSignal(
    InstrumentPrimitiveBuffer& Buffer,
    float                      CenterX,
    float                      CenterY,
    float                      ArmHalfSpanPx,
    float                      StrokeHalfWidthPx,
    float                      ApexOffsetPx,
    float                      RotationRadians,
    float                      HaloRadiusPx,
    const RgbaColor&           Color)
{
    const float BoundHalf = std::max(ArmHalfSpanPx, std::fabs(ApexOffsetPx)) + StrokeHalfWidthPx + HaloRadiusPx + 3.0f;
    InstrumentPrimitiveEntry Entry {};
    Entry.BoundsCenterHalf[0] = CenterX;
    Entry.BoundsCenterHalf[1] = CenterY;
    Entry.BoundsCenterHalf[2] = BoundHalf;
    Entry.BoundsCenterHalf[3] = BoundHalf;
    AssignRgba(Entry.PrimaryRgba, Color);
    AssignRgba(Entry.SecondaryRgba, Color);
    Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::ChevronSignal);
    Entry.ShapeParameters0[1] = RotationRadians;
    Entry.ShapeParameters0[2] = ArmHalfSpanPx;
    Entry.ShapeParameters0[3] = StrokeHalfWidthPx;
    Entry.ShapeParameters1[0] = ApexOffsetPx;
    Entry.ShapeParameters1[1] = HaloRadiusPx;
    Buffer.AppendEntry(Entry);
}

void ModularGaugeComponents::AppendQuadraticBezier(
    InstrumentPrimitiveBuffer& Buffer,
    float                      Ax,
    float                      Ay,
    float                      Bx,
    float                      By,
    float                      Cx,
    float                      Cy,
    float                      HalfStrokeWidthPx,
    const RgbaColor&           StartColor,
    const RgbaColor&           EndColor)
{
    const float MinX   = std::min({ Ax, Bx, Cx }) - HalfStrokeWidthPx - 6.0f;
    const float MaxX   = std::max({ Ax, Bx, Cx }) + HalfStrokeWidthPx + 6.0f;
    const float MinY   = std::min({ Ay, By, Cy }) - HalfStrokeWidthPx - 6.0f;
    const float MaxY   = std::max({ Ay, By, Cy }) + HalfStrokeWidthPx + 6.0f;
    const float MidX   = 0.5f * (MinX + MaxX);
    const float MidY   = 0.5f * (MinY + MaxY);

    InstrumentPrimitiveEntry Entry {};
    Entry.BoundsCenterHalf[0] = MidX;
    Entry.BoundsCenterHalf[1] = MidY;
    Entry.BoundsCenterHalf[2] = std::max(2.0f, 0.5f * (MaxX - MinX));
    Entry.BoundsCenterHalf[3] = std::max(2.0f, 0.5f * (MaxY - MinY));
    AssignRgba(Entry.PrimaryRgba, StartColor);
    AssignRgba(Entry.SecondaryRgba, EndColor);
    Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::QuadraticBezierCurve);
    Entry.ShapeParameters0[1] = Ax - MidX;
    Entry.ShapeParameters0[2] = Ay - MidY;
    Entry.ShapeParameters0[3] = HalfStrokeWidthPx;
    Entry.ShapeParameters1[0] = Bx - MidX;
    Entry.ShapeParameters1[1] = By - MidY;
    Entry.ShapeParameters1[2] = Cx - MidX;
    Entry.ShapeParameters1[3] = Cy - MidY;
    Buffer.AppendEntry(Entry);
}

float ModularGaugeComponents::MeasureCharacterRunWidth(
    const ProceduralTypefaceSheet& Typeface,
    std::string_view               Text,
    float                          CapHeightPx,
    float                          LetterSpacingPx,
    float                          HorizontalScale) noexcept
{
    if (Text.empty())
    {
        return 0.0f;
    }
    float TotalWidth = 0.0f;
    for (std::size_t Idx = 0u; Idx < Text.size(); ++Idx)
    {
        char CharacterCode = Text[Idx];
        if (static_cast<uint8_t>(CharacterCode) == 0xC2u && Idx + 1u < Text.size() && static_cast<uint8_t>(Text[Idx + 1u]) == 0xB0u)
        {
            CharacterCode = '^';
            ++Idx;
        }
        const CharacterCellMetric& Metric = Typeface.QueryCharacterMetric(CharacterCode);
        TotalWidth += Metric.AdvanceRatio * CapHeightPx * HorizontalScale;
        if (Idx + 1u < Text.size())
        {
            TotalWidth += LetterSpacingPx;
        }
    }
    return TotalWidth;
}

void ModularGaugeComponents::AppendCharacterRun(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    std::string_view               Text,
    float                          AnchorX,
    float                          CenterY,
    float                          CapHeightPx,
    const RgbaColor&               PrimaryColor,
    TextHorizontalAlign            Alignment,
    float                          LetterSpacingPx,
    float                          WeightBias,
    float                          HaloStrength,
    const RgbaColor&               HaloColor,
    float                          HorizontalScale)
{
    if (Text.empty())
    {
        return;
    }

    const float RunWidth = MeasureCharacterRunWidth(Typeface, Text, CapHeightPx, LetterSpacingPx, HorizontalScale);
    float CursorX = AnchorX;
    if (Alignment == TextHorizontalAlign::Center)
    {
        CursorX -= 0.5f * RunWidth;
    }
    else if (Alignment == TextHorizontalAlign::Right)
    {
        CursorX -= RunWidth;
    }

    const bool  CustomFontActive = Typeface.QueryCustomTypefaceActive();
    const float EffectiveWeight  = (CustomFontActive && WeightBias < 0.0f) ? (WeightBias * 0.22f) : WeightBias;

    for (std::size_t Idx = 0u; Idx < Text.size(); ++Idx)
    {
        char CharacterCode = Text[Idx];
        if (static_cast<uint8_t>(CharacterCode) == 0xC2u && Idx + 1u < Text.size() && static_cast<uint8_t>(Text[Idx + 1u]) == 0xB0u)
        {
            CharacterCode = '^';
            ++Idx;
        }
        const CharacterCellMetric& Metric = Typeface.QueryCharacterMetric(CharacterCode);
        const float AdvancePx    = Metric.AdvanceRatio * CapHeightPx * HorizontalScale;
        const float QuadHeightPx = CapHeightPx * Metric.QuadHeightRatio;
        const float QuadWidthPx  = (CapHeightPx * Metric.QuadWidthRatio) * HorizontalScale;
        if (Metric.Populated)
        {
            InstrumentPrimitiveEntry Entry {};
            Entry.BoundsCenterHalf[0] = CursorX + 0.5f * AdvancePx;
            Entry.BoundsCenterHalf[1] = CenterY;
            Entry.BoundsCenterHalf[2] = 0.5f * QuadWidthPx;
            Entry.BoundsCenterHalf[3] = 0.5f * QuadHeightPx;
            AssignRgba(Entry.PrimaryRgba, PrimaryColor);
            AssignRgba(Entry.SecondaryRgba, HaloColor);
            Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::MsdfCharacter);
            Entry.ShapeParameters0[1] = 0.0f;
            Entry.ShapeParameters0[2] = Metric.UvMinX;
            Entry.ShapeParameters0[3] = Metric.UvMinY;
            Entry.ShapeParameters1[0] = Metric.UvMaxX;
            Entry.ShapeParameters1[1] = Metric.UvMaxY;
            Entry.ShapeParameters1[2] = EffectiveWeight;
            Entry.ShapeParameters1[3] = HaloStrength;
            Buffer.AppendEntry(Entry);
        }
        CursorX += AdvancePx + LetterSpacingPx;
    }
}

void ModularGaugeComponents::AppendRollingSpeedReadout(
    InstrumentPrimitiveBuffer&     Buffer,
    const ProceduralTypefaceSheet& Typeface,
    float                          ContinuousSpeedValue,
    float                          CenterX,
    float                          CenterY,
    float                          CapHeightPx,
    const RgbaColor&               DigitColor,
    float                          HaloStrength,
    const RgbaColor&               HaloColor)
{
    const float ClampedSpeed  = std::clamp(ContinuousSpeedValue, 0.0f, 999.0f);
    const int   BaseInt       = static_cast<int>(std::floor(ClampedSpeed));
    const float FracOnes      = ClampedSpeed - static_cast<float>(BaseInt);

    const int   Hundreds      = (BaseInt / 100) % 10;
    const int   Tens          = (BaseInt / 10) % 10;
    const int   Ones          = BaseInt % 10;
    const int   NextOnes      = (Ones + 1) % 10;

    const float ZeroAdvRatio  = Typeface.QueryCustomTypefaceActive()
        ? std::max(0.76f, Typeface.QueryCharacterMetric('0').AdvanceRatio * 1.05f)
        : 0.76f;
    const float DigitPitch    = CapHeightPx * ZeroAdvRatio;
    const float ClipHalfH     = CapHeightPx * 0.54f;

    Buffer.PushClipRegion({
        CenterX - DigitPitch * 1.85f,
        CenterY - ClipHalfH,
        CenterX + DigitPitch * 1.85f,
        CenterY + ClipHalfH,
    });

    auto EncodeSingleDigit = [&](int DigitVal, float SlotX, float OffsetY, float AlphaScale)
    {
        char Buf[2] { static_cast<char>('0' + (DigitVal % 10)), '\0' };
        RgbaColor Col = DigitColor;
        Col.Alpha *= AlphaScale;
        AppendCharacterRun(
            Buffer,
            Typeface,
            std::string_view(Buf, 1u),
            SlotX,
            CenterY + OffsetY,
            CapHeightPx,
            Col,
            TextHorizontalAlign::Center,
            0.0f,
            0.02f,
            HaloStrength,
            HaloColor);
    };

    EncodeSingleDigit(Hundreds, CenterX - DigitPitch, 0.0f, (BaseInt >= 100) ? 1.0f : 0.16f);
    const float TensShiftFrac = (Ones == 9) ? FracOnes : 0.0f;
    EncodeSingleDigit(Tens, CenterX, -TensShiftFrac * CapHeightPx * 1.05f, (BaseInt >= 10) ? (1.0f - 0.5f * TensShiftFrac) : 0.16f);
    if (TensShiftFrac > 0.02f)
    {
        EncodeSingleDigit((Tens + 1) % 10, CenterX, (1.0f - TensShiftFrac) * CapHeightPx * 1.05f, TensShiftFrac);
    }

    EncodeSingleDigit(Ones, CenterX + DigitPitch, -FracOnes * CapHeightPx * 1.05f, 1.0f - 0.45f * FracOnes);
    if (FracOnes > 0.02f)
    {
        EncodeSingleDigit(NextOnes, CenterX + DigitPitch, (1.0f - FracOnes) * CapHeightPx * 1.05f, FracOnes);
    }

    Buffer.PopClipRegion();
}

void ModularGaugeComponents::AppendSegmentedMeter(
    InstrumentPrimitiveBuffer& Buffer,
    float                      CenterX,
    float                      CenterY,
    float                      WidthPx,
    float                      HeightPx,
    uint32_t                   SegmentCount,
    float                      ActiveRatio01,
    float                      GapPx,
    float                      CornerRadiusPx,
    bool                       VerticalOrientation,
    const RgbaColor&           LowColor,
    const RgbaColor&           HighColor)
{
    InstrumentPrimitiveEntry Entry {};
    Entry.BoundsCenterHalf[0] = CenterX;
    Entry.BoundsCenterHalf[1] = CenterY;
    Entry.BoundsCenterHalf[2] = 0.5f * WidthPx;
    Entry.BoundsCenterHalf[3] = 0.5f * HeightPx;
    AssignRgba(Entry.PrimaryRgba, LowColor);
    AssignRgba(Entry.SecondaryRgba, HighColor);
    Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::SegmentedMeter);
    Entry.ShapeParameters0[1] = 0.0f;
    Entry.ShapeParameters0[2] = static_cast<float>(std::max(1u, SegmentCount));
    Entry.ShapeParameters0[3] = std::clamp(ActiveRatio01, 0.0f, 1.0f);
    Entry.ShapeParameters1[0] = GapPx;
    Entry.ShapeParameters1[1] = CornerRadiusPx;
    Entry.ShapeParameters1[2] = VerticalOrientation ? 1.0f : 0.0f;
    Buffer.AppendEntry(Entry);
}

void ModularGaugeComponents::AppendCollimatedReticle(
    InstrumentPrimitiveBuffer& Buffer,
    float                      CenterX,
    float                      CenterY,
    float                      OuterRadiusPx,
    float                      StrokeHalfWidthPx,
    float                      DotOffsetX,
    float                      DotOffsetY,
    float                      DotRadiusPx,
    const RgbaColor&           GridColor,
    const RgbaColor&           VectorDotColor)
{
    const float BoundHalf = OuterRadiusPx + DotRadiusPx + 6.0f;
    InstrumentPrimitiveEntry Entry {};
    Entry.BoundsCenterHalf[0] = CenterX;
    Entry.BoundsCenterHalf[1] = CenterY;
    Entry.BoundsCenterHalf[2] = BoundHalf;
    Entry.BoundsCenterHalf[3] = BoundHalf;
    AssignRgba(Entry.PrimaryRgba, GridColor);
    AssignRgba(Entry.SecondaryRgba, VectorDotColor);
    Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::CollimatedReticle);
    Entry.ShapeParameters0[1] = 0.0f;
    Entry.ShapeParameters0[2] = OuterRadiusPx;
    Entry.ShapeParameters0[3] = StrokeHalfWidthPx;
    Entry.ShapeParameters1[0] = DotOffsetX;
    Entry.ShapeParameters1[1] = DotOffsetY;
    Entry.ShapeParameters1[2] = DotRadiusPx;
    Buffer.AppendEntry(Entry);
}

void ModularGaugeComponents::AppendOscilloscopeStrip(
    InstrumentPrimitiveBuffer& Buffer,
    float                      CenterX,
    float                      CenterY,
    float                      WidthPx,
    float                      HeightPx,
    float                      ChannelRowUv,
    float                      StrokeHalfWidthPx,
    float                      UnderFillOpacity,
    float                      CornerRadiusPx,
    const RgbaColor&           StrokeColor,
    const RgbaColor&           FillColor)
{
    InstrumentPrimitiveEntry Entry {};
    Entry.BoundsCenterHalf[0] = CenterX;
    Entry.BoundsCenterHalf[1] = CenterY;
    Entry.BoundsCenterHalf[2] = 0.5f * WidthPx;
    Entry.BoundsCenterHalf[3] = 0.5f * HeightPx;
    AssignRgba(Entry.PrimaryRgba, StrokeColor);
    AssignRgba(Entry.SecondaryRgba, FillColor);
    Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::OscilloscopeStrip);
    Entry.ShapeParameters0[1] = 0.0f;
    Entry.ShapeParameters0[2] = ChannelRowUv;
    Entry.ShapeParameters0[3] = StrokeHalfWidthPx;
    Entry.ShapeParameters1[0] = UnderFillOpacity;
    Entry.ShapeParameters1[1] = CornerRadiusPx;
    Buffer.AppendEntry(Entry);
}

void ModularGaugeComponents::AppendAuxiliaryCameraRegion(
    InstrumentPrimitiveBuffer& Buffer,
    float                      CenterX,
    float                      CenterY,
    float                      WidthPx,
    float                      HeightPx,
    float                      CornerRadiusPx,
    float                      VignetteStrength,
    const RgbaColor&           TintColor)
{
    InstrumentPrimitiveEntry Entry {};
    Entry.BoundsCenterHalf[0] = CenterX;
    Entry.BoundsCenterHalf[1] = CenterY;
    Entry.BoundsCenterHalf[2] = 0.5f * WidthPx;
    Entry.BoundsCenterHalf[3] = 0.5f * HeightPx;
    AssignRgba(Entry.PrimaryRgba, TintColor);
    AssignRgba(Entry.SecondaryRgba, TintColor);
    Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::AuxiliaryCameraRegion);
    Entry.ShapeParameters0[1] = 0.0f;
    Entry.ShapeParameters0[2] = CornerRadiusPx;
    Entry.ShapeParameters0[3] = VignetteStrength;
    Entry.ShapeParameters1[0] = 0.0f;
    Entry.ShapeParameters1[1] = 0.0f;
    Buffer.AppendEntry(Entry);
}

void ModularGaugeComponents::AppendStudioMeshViewport(
    InstrumentPrimitiveBuffer& Buffer,
    float                      CenterX,
    float                      CenterY,
    float                      WidthPx,
    float                      HeightPx,
    float                      CornerRadiusPx,
    bool                       TransparentStage,
    float                      VignetteStrength,
    const RgbaColor&           TintColor)
{
    InstrumentPrimitiveEntry Entry {};
    Entry.BoundsCenterHalf[0] = CenterX;
    Entry.BoundsCenterHalf[1] = CenterY;
    Entry.BoundsCenterHalf[2] = 0.5f * WidthPx;
    Entry.BoundsCenterHalf[3] = 0.5f * HeightPx;
    AssignRgba(Entry.PrimaryRgba, TintColor);
    AssignRgba(Entry.SecondaryRgba, TintColor);
    Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::AuxiliaryCameraRegion);
    Entry.ShapeParameters0[1] = 0.0f;
    Entry.ShapeParameters0[2] = CornerRadiusPx;
    Entry.ShapeParameters0[3] = VignetteStrength;
    Entry.ShapeParameters1[0] = TransparentStage ? 1.0f : 0.0f;
    Entry.ShapeParameters1[1] = 1.0f;
    Buffer.AppendEntry(Entry);
}

void ModularGaugeComponents::AppendChassisThermalZone(
    InstrumentPrimitiveBuffer& Buffer,
    float                      CenterX,
    float                      CenterY,
    float                      WidthPx,
    float                      HeightPx,
    const RgbaColor&           BodyFillColor,
    const RgbaColor&           OutlineAccentColor)
{
    InstrumentPrimitiveEntry Entry {};
    Entry.BoundsCenterHalf[0] = CenterX;
    Entry.BoundsCenterHalf[1] = CenterY;
    Entry.BoundsCenterHalf[2] = 0.5f * WidthPx;
    Entry.BoundsCenterHalf[3] = 0.5f * HeightPx;
    AssignRgba(Entry.PrimaryRgba, BodyFillColor);
    AssignRgba(Entry.SecondaryRgba, OutlineAccentColor);
    Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::ChassisThermalZone);
    Buffer.AppendEntry(Entry);
}

void ModularGaugeComponents::AppendComplicationMotif(
    InstrumentPrimitiveBuffer& Buffer,
    uint32_t                   MotifVariant,
    float                      CenterX,
    float                      CenterY,
    float                      WidthPx,
    float                      HeightPx,
    const RgbaColor&           PrimaryColor,
    const RgbaColor&           SecondaryColor,
    float                      RotationRadians,
    float                      ParamA,
    float                      ParamB,
    float                      ParamC,
    float                      ParamD)
{
    InstrumentPrimitiveEntry Entry {};
    Entry.BoundsCenterHalf[0] = CenterX;
    Entry.BoundsCenterHalf[1] = CenterY;
    Entry.BoundsCenterHalf[2] = 0.5f * WidthPx;
    Entry.BoundsCenterHalf[3] = 0.5f * HeightPx;
    AssignRgba(Entry.PrimaryRgba, PrimaryColor);
    AssignRgba(Entry.SecondaryRgba, SecondaryColor);
    Entry.ShapeParameters0[0] = static_cast<float>(InstrumentPrimitiveCategory::ComplicationMotif);
    Entry.ShapeParameters0[1] = RotationRadians;
    Entry.ShapeParameters0[2] = static_cast<float>(MotifVariant);
    Entry.ShapeParameters0[3] = ParamA;
    Entry.ShapeParameters1[0] = ParamB;
    Entry.ShapeParameters1[1] = ParamC;
    Entry.ShapeParameters1[2] = ParamD;
    Entry.ShapeParameters1[3] = 0.0f;
    Buffer.AppendEntry(Entry);
}

void ModularGaugeComponents::AppendInteractiveTouchTile(
    InstrumentPrimitiveBuffer&     Buffer,
    std::vector<TouchHitRegion>&   OutHitRegions,
    const ProceduralTypefaceSheet& Typeface,
    HmiTouchCommand                Command,
    float                          CenterX,
    float                          CenterY,
    float                          WidthPx,
    float                          HeightPx,
    std::string_view               PrimaryLabel,
    std::string_view               SubLabel,
    bool                           SelectedActive,
    bool                           HoveredActive,
    const RgbaColor&               AccentColor)
{
    OutHitRegions.push_back({
        Command,
        CenterX - 0.5f * WidthPx,
        CenterY - 0.5f * HeightPx,
        CenterX + 0.5f * WidthPx,
        CenterY + 0.5f * HeightPx,
    });

    PanelBoxParameters Box {};
    Box.CenterX           = CenterX;
    Box.CenterY           = CenterY;
    Box.WidthPx           = WidthPx;
    Box.HeightPx          = HeightPx;
    Box.CornerRadiusPx    = 12.0f;
    Box.BorderThicknessPx = (SelectedActive || HoveredActive) ? 1.8f : 1.0f;
    Box.HaloRadiusPx      = SelectedActive ? 7.0f : (HoveredActive ? 4.0f : 0.0f);
    Box.PrimaryColor      = SelectedActive
        ? RgbaColor{ AccentColor.Red * 0.28f, AccentColor.Green * 0.28f, AccentColor.Blue * 0.30f, 0.96f }
        : (HoveredActive
               ? RgbaColor{ 0.16f, 0.18f, 0.22f, 0.96f }
               : RgbaColor{ 0.10f, 0.115f, 0.14f, 0.94f });
    Box.SecondaryColor    = SelectedActive
        ? AccentColor
        : (HoveredActive
               ? RgbaColor{ 0.52f, 0.62f, 0.78f, 0.90f }
               : RgbaColor{ 0.22f, 0.25f, 0.30f, 0.80f });
    AppendRoundedPanel(Buffer, Box);

    const RgbaColor TitleCol = SelectedActive
        ? RgbaColor{ 0.98f, 0.99f, 1.0f, 1.0f }
        : RgbaColor{ 0.86f, 0.89f, 0.93f, 0.95f };

    if (SubLabel.empty())
    {
        AppendCharacterRun(
            Buffer, Typeface, PrimaryLabel, CenterX, CenterY,
            std::min(15.0f, HeightPx * 0.34f), TitleCol, TextHorizontalAlign::Center, 1.2f);
    }
    else
    {
        AppendCharacterRun(
            Buffer, Typeface, PrimaryLabel, CenterX, CenterY - HeightPx * 0.15f,
            std::min(14.5f, HeightPx * 0.28f), TitleCol, TextHorizontalAlign::Center, 1.1f);
        AppendCharacterRun(
            Buffer, Typeface, SubLabel, CenterX, CenterY + HeightPx * 0.20f,
            std::min(11.0f, HeightPx * 0.21f),
            SelectedActive ? AccentColor : RgbaColor{ 0.54f, 0.60f, 0.68f, 0.92f },
            TextHorizontalAlign::Center, 0.9f);
    }
}

RgbaColor ModularGaugeComponents::EvaluateThermalGradientColor(float TemperatureCelsius) noexcept
{
    if (TemperatureCelsius < 55.0f)
    {
        return { 0.24f, 0.68f, 0.98f, 1.0f }; // Cold tyre cyan-blue
    }
    if (TemperatureCelsius < 92.0f)
    {
        const float T = (TemperatureCelsius - 55.0f) / 37.0f;
        return { 0.22f + 0.18f * T, 0.88f, 0.58f - 0.26f * T, 1.0f }; // Optimal grip mint-emerald
    }
    if (TemperatureCelsius < 118.0f)
    {
        const float T = (TemperatureCelsius - 92.0f) / 26.0f;
        return { 0.96f, 0.78f - 0.30f * T, 0.20f, 1.0f }; // Warm amber
    }
    return { 0.98f, 0.28f, 0.24f, 1.0f }; // Overheating crimson
}

} // namespace Frontier::Components::Instrumentation
