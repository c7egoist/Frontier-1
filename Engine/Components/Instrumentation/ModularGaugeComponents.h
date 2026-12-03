/*============================================================================================================================================
                                                     MODULARGAUGECOMPONENTS.H
============================================================================================================================================*/
// 🧩 Composable GPU shader UI components emitting 96-byte InstrumentPrimitiveEntry instances (arcs, tick rings, needles, MSDF text & curves)

#pragma once

#include "Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.h"
#include "Engine/Components/Instrumentation/VehicleInstrumentReading.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace Frontier::Components::Instrumentation
{

//------------------------------------------------------------------------------------------------------------------------
//                                                       ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class TextHorizontalAlign : uint8_t
{
    Left   = 0u,
    Center = 1u,
    Right  = 2u,
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct TouchHitRegion
{
    HmiTouchCommand Command = HmiTouchCommand::None;
    float           MinX    = 0.0f; // [px]
    float           MinY    = 0.0f; // [px]
    float           MaxX    = 0.0f; // [px]
    float           MaxY    = 0.0f; // [px]
};

struct PanelBoxParameters
{
    float                CenterX           = 0.0f;
    float                CenterY           = 0.0f;
    float                WidthPx           = 100.0f;
    float                HeightPx          = 40.0f;
    float                CornerRadiusPx    = 10.0f;
    float                BorderThicknessPx = 0.0f;
    float                RotationRadians   = 0.0f;
    float                HaloRadiusPx      = 0.0f;
    float                DotMatrixPitchPx  = 0.0f;
    bool                 ChamferCorners    = false;
    BoxGradientDirection Gradient          = BoxGradientDirection::SolidFill;
    RgbaColor            PrimaryColor      {};
    RgbaColor            SecondaryColor    {};
};

struct RadialArcParameters
{
    float     CenterX          = 0.0f;
    float     CenterY          = 0.0f;
    float     InnerRadiusPx    = 80.0f;
    float     OuterRadiusPx    = 96.0f;
    float     StartAngleRad    = 0.0f;
    float     SweepAngleRad    = 3.14159f;
    float     HaloRadiusPx     = 0.0f;
    float     FiligreeMode     = 0.0f; // 0 = solid arc, 1 = unlit horological mandala, 2 = lit gold mandala
    bool      RoundCapsEnabled = false;
    RgbaColor StartColor       {};
    RgbaColor EndColor         {};
};

struct PolarTickRingParameters
{
    float     CenterX          = 0.0f;
    float     CenterY          = 0.0f;
    float     MajorInnerRadius = 82.0f;
    float     OuterRadius      = 98.0f;
    float     StartAngleRad    = 0.0f;
    float     SweepAngleRad    = 4.18879f;
    uint32_t  TotalTickCount   = 81u;
    uint32_t  MajorTickStride  = 10u;
    float     MajorHalfWidthPx = 1.6f;
    float     RedlineStartFrac = 0.82f;
    RgbaColor NormalColor      {};
    RgbaColor RedlineColor     {};
};

struct TaperedNeedleParameters
{
    float     CenterX           = 0.0f;
    float     CenterY           = 0.0f;
    float     AngleRadians      = 0.0f;
    float     InnerStartRadius  = -14.0f;
    float     TipRadius         = 95.0f;
    float     RootHalfWidthPx   = 4.2f;
    float     TipHalfWidthPx    = 1.1f;
    float     BossRadiusPx      = 12.0f;
    float     TrailSweepRadians = 0.0f;
    RgbaColor NeedleColor       {};
    RgbaColor TrailColor        {};
};

//------------------------------------------------------------------------------------------------------------------------
//                                             MODULAR COMPONENT ENCODER API
//------------------------------------------------------------------------------------------------------------------------

class ModularGaugeComponents
{
public:
    static void AppendRoundedPanel(
        InstrumentPrimitiveBuffer& Buffer,
        const PanelBoxParameters&  Parameters);

    static void AppendOrientedBar(
        InstrumentPrimitiveBuffer& Buffer,
        float                      StartX,
        float                      StartY,
        float                      EndX,
        float                      EndY,
        float                      ThicknessPx,
        const RgbaColor&           PrimaryTint,
        float                      CornerRadiusPx = 1.0f,
        float                      GlareRadiusPx  = 0.0f);

    static void AppendRadialArc(
        InstrumentPrimitiveBuffer& Buffer,
        const RadialArcParameters& Parameters);

    static void AppendPolarTickRing(
        InstrumentPrimitiveBuffer&     Buffer,
        const PolarTickRingParameters& Parameters);

    static void AppendTaperedNeedle(
        InstrumentPrimitiveBuffer&     Buffer,
        const TaperedNeedleParameters& Parameters);

    static void AppendChevronSignal(
        InstrumentPrimitiveBuffer& Buffer,
        float                      CenterX,
        float                      CenterY,
        float                      ArmHalfSpanPx,
        float                      StrokeHalfWidthPx,
        float                      ApexOffsetPx,
        float                      RotationRadians,
        float                      HaloRadiusPx,
        const RgbaColor&           Color);

    static void AppendQuadraticBezier(
        InstrumentPrimitiveBuffer& Buffer,
        float                      Ax,
        float                      Ay,
        float                      Bx,
        float                      By,
        float                      Cx,
        float                      Cy,
        float                      HalfStrokeWidthPx,
        const RgbaColor&           StartColor,
        const RgbaColor&           EndColor);

    [[nodiscard]] static float MeasureCharacterRunWidth(
        const ProceduralTypefaceSheet& Typeface,
        std::string_view               Text,
        float                          CapHeightPx,
        float                          LetterSpacingPx = 1.0f,
        float                          HorizontalScale = 1.0f) noexcept;

    static void AppendCharacterRun(
        InstrumentPrimitiveBuffer&     Buffer,
        const ProceduralTypefaceSheet& Typeface,
        std::string_view               Text,
        float                          AnchorX,
        float                          CenterY,
        float                          CapHeightPx,
        const RgbaColor&               PrimaryColor,
        TextHorizontalAlign            Alignment       = TextHorizontalAlign::Left,
        float                          LetterSpacingPx = 1.0f,
        float                          WeightBias      = 0.0f,
        float                          HaloStrength    = 0.0f,
        const RgbaColor&               HaloColor       = { 0.0f, 0.8f, 1.0f, 1.0f },
        float                          HorizontalScale = 1.0f);

    static void AppendRollingSpeedReadout(
        InstrumentPrimitiveBuffer&     Buffer,
        const ProceduralTypefaceSheet& Typeface,
        float                          ContinuousSpeedValue,
        float                          CenterX,
        float                          CenterY,
        float                          CapHeightPx,
        const RgbaColor&               DigitColor,
        float                          HaloStrength = 0.0f,
        const RgbaColor&               HaloColor    = { 0.1f, 0.85f, 1.0f, 1.0f });

    static void AppendSegmentedMeter(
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
        const RgbaColor&           HighColor);

    static void AppendCollimatedReticle(
        InstrumentPrimitiveBuffer& Buffer,
        float                      CenterX,
        float                      CenterY,
        float                      OuterRadiusPx,
        float                      StrokeHalfWidthPx,
        float                      DotOffsetX,
        float                      DotOffsetY,
        float                      DotRadiusPx,
        const RgbaColor&           GridColor,
        const RgbaColor&           VectorDotColor);

    static void AppendOscilloscopeStrip(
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
        const RgbaColor&           FillColor);

    static void AppendAuxiliaryCameraRegion(
        InstrumentPrimitiveBuffer& Buffer,
        float                      CenterX,
        float                      CenterY,
        float                      WidthPx,
        float                      HeightPx,
        float                      CornerRadiusPx,
        float                      VignetteStrength,
        const RgbaColor&           TintColor = { 1.0f, 1.0f, 1.0f, 1.0f });

    static void AppendStudioMeshViewport(
        InstrumentPrimitiveBuffer& Buffer,
        float                      CenterX,
        float                      CenterY,
        float                      WidthPx,
        float                      HeightPx,
        float                      CornerRadiusPx,
        bool                       TransparentStage,
        float                      VignetteStrength = 0.0f,
        const RgbaColor&           TintColor        = { 1.0f, 1.0f, 1.0f, 1.0f });

    static void AppendChassisThermalZone(
        InstrumentPrimitiveBuffer& Buffer,
        float                      CenterX,
        float                      CenterY,
        float                      WidthPx,
        float                      HeightPx,
        const RgbaColor&           BodyFillColor,
        const RgbaColor&           OutlineAccentColor);

    static void AppendComplicationMotif(
        InstrumentPrimitiveBuffer& Buffer,
        uint32_t                   MotifVariant,
        float                      CenterX,
        float                      CenterY,
        float                      WidthPx,
        float                      HeightPx,
        const RgbaColor&           PrimaryColor,
        const RgbaColor&           SecondaryColor = { 1.0f, 1.0f, 1.0f, 1.0f },
        float                      RotationRadians = 0.0f,
        float                      ParamA          = 0.0f,
        float                      ParamB          = 0.0f,
        float                      ParamC          = 0.0f,
        float                      ParamD          = 0.0f);

    static void AppendInteractiveTouchTile(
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
        const RgbaColor&               AccentColor);

    [[nodiscard]] static RgbaColor EvaluateThermalGradientColor(float TemperatureCelsius) noexcept;
};

} // namespace Frontier::Components::Instrumentation
