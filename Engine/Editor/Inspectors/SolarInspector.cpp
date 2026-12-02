/*============================================================================================================================================
                                                            SOLARINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity Sun (Solar) Inspector (5 sliding carousel tabs: Overview, Temperature, Sun disc, Dynamic, Baking)

#include "Engine/Editor/Inspectors/SolarInspector.h"

#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/GeometricRaster/Atmosphere/CelestialEphemerisSolver.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace Frontier
{

namespace
{

using namespace InspectorPrimitives;
using GeometricRaster::CelestialEphemerisSolver;
using GeometricRaster::DayCycleSpeedPreset;
using GeometricRaster::SolarAppearanceMode;
using GeometricRaster::SolarCelestialConfiguration;
using GeometricRaster::SolarTintSource;

constexpr float PiFloat   = 3.14159265358979323846f;
constexpr float DegToRadF = PiFloat / 180.0f;
constexpr float RadToDegF = 180.0f / PiFloat;

[[nodiscard]] const char* CompassFromAzimuth8(float AzimuthDeg) noexcept
{
    static constexpr std::array<const char*, 8u> Dirs = {{ "N", "NE", "E", "SE", "S", "SW", "W", "NW" }};
    const float Norm = std::fmod(std::fmod(AzimuthDeg, 360.0f) + 360.0f, 360.0f);
    const uint32_t Idx = static_cast<uint32_t>(std::lround(Norm / 45.0f)) % 8u;
    return Dirs[Idx];
}

// Exact SunReferenceCards.jsx phase label
[[nodiscard]] const char* SolarPhaseLabel(float AltitudeDeg) noexcept
{
    if (AltitudeDeg >= 0.0f)   return "Day";
    if (AltitudeDeg >= -6.0f)  return "Civil twilight";
    if (AltitudeDeg >= -12.0f) return "Nautical twilight";
    if (AltitudeDeg >= -18.0f) return "Astronomical twilight";
    return "Night";
}

void FormatClockHHMM(float HoursValue, char* OutBuf, std::size_t Cap) noexcept
{
    if (!std::isfinite(HoursValue))
    {
        std::snprintf(OutBuf, Cap, "\xE2\x80\x94");
        return;
    }
    const float Wrapped = std::fmod(std::fmod(HoursValue, 24.0f) + 24.0f, 24.0f);
    const int32_t TotalMins = static_cast<int32_t>(std::lround(Wrapped * 60.0f)) % 1440;
    std::snprintf(OutBuf, Cap, "%02d:%02d", TotalMins / 60, TotalMins % 60);
}

struct SolarDayFacts
{
    float SunriseHours  = std::numeric_limits<float>::quiet_NaN();
    float SunsetHours   = std::numeric_limits<float>::quiet_NaN();
    float DaylightHours = 0.0f;
    float NoonAltDeg    = -90.0f;
};

// Exact SunCards.jsx SunDay() 241-sample crossing at -0.83 deg
[[nodiscard]] SolarDayFacts ComputeSolarDayFacts(const SolarCelestialConfiguration& BaseSolar) noexcept
{
    SolarDayFacts Facts {};
    SolarCelestialConfiguration Probe = BaseSolar;
    Probe.ManualDirectionOverride = false;

    constexpr float HorizonDeg = -0.83f;
    constexpr int   Steps      = 240;
    Probe.LocalHours           = 0.0f;
    float PrevAlt              = CelestialEphemerisSolver::SolveSolarEphemeris(Probe).ElevationDegrees;
    Facts.NoonAltDeg           = PrevAlt;
    float MiddayAlt            = PrevAlt;

    for (int Step = 1; Step <= Steps; ++Step)
    {
        const float H    = static_cast<float>(Step) * 0.1f;
        Probe.LocalHours = H;
        const float Alt  = CelestialEphemerisSolver::SolveSolarEphemeris(Probe).ElevationDegrees;
        Facts.NoonAltDeg = std::max(Facts.NoonAltDeg, Alt);
        if (Step == 120) MiddayAlt = Alt;

        const float A = PrevAlt - HorizonDeg;
        const float B = Alt     - HorizonDeg;
        if (A < 0.0f && B >= 0.0f && !std::isfinite(Facts.SunriseHours))
        {
            Facts.SunriseHours = (H - 0.1f) + (A / (A - B)) * 0.1f;
        }
        else if (A >= 0.0f && B < 0.0f && !std::isfinite(Facts.SunsetHours))
        {
            Facts.SunsetHours = (H - 0.1f) + (A / (A - B)) * 0.1f;
        }
        PrevAlt = Alt;
    }

    if (std::isfinite(Facts.SunriseHours) && std::isfinite(Facts.SunsetHours))
    {
        Facts.DaylightHours = std::fmod(Facts.SunsetHours - Facts.SunriseHours + 24.0f, 24.0f);
    }
    else
    {
        Facts.DaylightHours = (MiddayAlt > 0.0f) ? 24.0f : 0.0f;
    }
    return Facts;
}

[[nodiscard]] ColorRgba KelvinToDisplayRgba(float Kelvin) noexcept
{
    return EncodeLinearRgbToSrgb8(
        CelestialEphemerisSolver::EvaluateKelvinToLinearRgb(std::clamp(Kelvin, 1000.0f, 40000.0f)));
}

[[nodiscard]] float ApproximateKelvinFromTint(const Mathematics::LinearRGB& Tint) noexcept
{
    const float R = std::clamp(Tint.R, 0.01f, 1.0f);
    const float G = std::clamp(Tint.G, 0.01f, 1.0f);
    const float B = std::clamp(Tint.B, 0.01f, 1.0f);
    if (std::fabs(R - 1.0f) < 0.015f && std::fabs(G - 1.0f) < 0.015f && std::fabs(B - 1.0f) < 0.015f)
    {
        return 6500.0f;
    }
    const float X   = 0.4124f * R + 0.3576f * G + 0.1805f * B;
    const float Y   = 0.2126f * R + 0.7152f * G + 0.0722f * B;
    const float Z   = 0.0193f * R + 0.1192f * G + 0.9505f * B;
    const float Sum = std::max(1.0e-5f, X + Y + Z);
    const float Cx  = X / Sum;
    const float Cy  = Y / Sum;
    const float N   = (Cx - 0.3320f) / std::max(1.0e-4f, 0.1858f - Cy);
    const float Cct = 449.0f * N * N * N + 3525.0f * N * N + 6823.3f * N + 5520.33f;
    return std::clamp(Cct, 1000.0f, 40000.0f);
}

[[nodiscard]] ColorRgba ResolveSunDisplayColor(const SolarCelestialConfiguration& Solar) noexcept
{
    if (Solar.TintSource == SolarTintSource::KelvinTemperature)
    {
        return KelvinToDisplayRgba(Solar.ColorTemperatureKelvin);
    }
    return EncodeLinearRgbToSrgb8(Solar.ManualRgbTint);
}

constexpr std::array<uint32_t, 12u> MonthDaysTable = {{ 31u, 28u, 31u, 30u, 31u, 30u, 31u, 31u, 30u, 31u, 30u, 31u }};

[[nodiscard]] uint32_t MonthDayToDayOfYear(uint32_t Month, uint32_t Day) noexcept
{
    const uint32_t ClampedMonth = std::clamp(Month, 1u, 12u);
    uint32_t Doy = 0u;
    for (uint32_t M = 1u; M < ClampedMonth; ++M)
    {
        Doy += MonthDaysTable[M - 1u];
    }
    return Doy + std::clamp(Day, 1u, MonthDaysTable[ClampedMonth - 1u]);
}

void DayOfYearToMonthDay(uint32_t DayOfYear, uint32_t& OutMonth, uint32_t& OutDay) noexcept
{
    uint32_t Rem = std::clamp(DayOfYear, 1u, 365u);
    for (uint32_t M = 1u; M <= 12u; ++M)
    {
        const uint32_t Len = MonthDaysTable[M - 1u];
        if (Rem <= Len || M == 12u)
        {
            OutMonth = M;
            OutDay   = std::clamp(Rem, 1u, Len);
            return;
        }
        Rem -= Len;
    }
}

[[nodiscard]] uint32_t SpeedIndexFromDurationHours(float DurationHours) noexcept
{
    static constexpr std::array<float, 4u> Presets = {{ 24.0f, 3.0f, 24.0f / 30.0f, 24.0f / 100.0f }};
    for (uint32_t I = 0u; I < Presets.size(); ++I)
    {
        if (std::fabs(DurationHours - Presets[I]) <= 0.025f)
        {
            return I;
        }
    }
    return 4u;
}

// Read-only key-value ephemeris readout row matching HTML Observer and date (Declination / Equation of Time)
[[nodiscard]] float ConstructReadonlyKeyValueRow(
    PixelSpace& Surface,
    float       LeftX,
    float       TopY,
    float       InnerWidth,
    const char* Label,
    const char* ValueWithUnit) noexcept
{
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX, TopY + 4.0f }, 11.0f,
        ColorRgba{ 148u, 150u, 152u, 255u }, Label);

    const float ValW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.5f, ValueWithUnit);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX + InnerWidth - ValW, TopY + 4.0f }, 11.5f,
        ColorRgba{ 214u, 216u, 218u, 255u }, ValueWithUnit);

    return TopY + 26.0f;
}

// Interactive 360x280 isometric Solar Orbit gizmo (exact 1:1 math & SVG geometry from environment-graphics.jsx SunGizmo)
[[nodiscard]] float ConstructSolarOrbitGizmo(
    PixelSpace&                  Surface,
    float                        LeftX,
    float                        TopY,
    float                        Width,
    uint32_t                     ControlId,
    SolarCelestialConfiguration& InOutSolar,
    bool&                        InOutRealTime,
    float                        DisplayAzDeg,
    float                        DisplayElDeg,
    uint32_t&                    InOutActiveDragId,
    const PaneInputReading&      Input,
    bool&                        OutMutated) noexcept
{
    const float       GizmoH = Width * (280.0f / 360.0f); // Exact 360:280 aspect ratio (~194px at 250px inner width)
    const Rectangle2D Frame  { LeftX, TopY, Width, GizmoH };
    RegisterInteractiveRect(Frame);

    const float ScaleX = Frame.Width / 360.0f;
    const float ScaleY = Frame.Height / 280.0f;
    const auto MapSvg = [&](float Sx, float Sy) noexcept -> Point2D
    {
        return Point2D{ Frame.X + Sx * ScaleX, Frame.Y + Sy * ScaleY };
    };

    constexpr float RSvg  = 103.0f;
    constexpr float RySvg = 49.0f;
    constexpr float CxSvg = 180.0f;
    constexpr float CySvg = 143.0f;
    const float     Angle = (DisplayAzDeg - 135.0f) * DegToRadF;

    const auto OrbitPointSvg = [&](float TRad) noexcept -> std::pair<float, float>
    {
        const float Ct = std::cos(TRad);
        const float St = std::sin(TRad);
        const float Px = CxSvg - RSvg * Ct * std::cos(Angle);
        const float Py = CySvg - RSvg * St + RSvg * 0.45f * Ct * std::sin(Angle);
        return { Px, Py };
    };

    Surface.PushClip(Frame, true);

    // 1. Ground horizon ellipse (#151515 @ 0.60) + 3 concentric rings (0.25, 0.50, 0.75) + 12 radial spokes + #707070 outer rim
    {
        std::array<Point2D, 65u> OuterRing {};
        for (std::size_t I = 0u; I < OuterRing.size(); ++I)
        {
            const float A = 2.0f * PiFloat * static_cast<float>(I) / 64.0f;
            OuterRing[I]  = MapSvg(CxSvg + RSvg * std::cos(A), CySvg + RySvg * std::sin(A));
        }
        Surface.FillPolygon(std::span<const Point2D>(OuterRing.data(), 64u), ColorRgba{ 21u, 21u, 21u, 153u });

        static constexpr std::array<float, 3u> RingFracs = {{ 0.25f, 0.50f, 0.75f }};
        for (float F : RingFracs)
        {
            std::array<Point2D, 49u> SubRing {};
            for (std::size_t I = 0u; I < SubRing.size(); ++I)
            {
                const float A = 2.0f * PiFloat * static_cast<float>(I) / 48.0f;
                SubRing[I]    = MapSvg(CxSvg + RSvg * F * std::cos(A), CySvg + RySvg * F * std::sin(A));
            }
            Surface.StrokePolyline(SubRing, ColorRgba{ 255u, 255u, 255u, 18u }, 0.85f, false);
        }

        const Point2D Center = MapSvg(CxSvg, CySvg);
        for (int I = 0; I < 12; ++I)
        {
            const float A = static_cast<float>(I) * PiFloat / 6.0f;
            Surface.StrokeLine(
                Center,
                MapSvg(CxSvg + RSvg * std::cos(A), CySvg + RySvg * std::sin(A)),
                ColorRgba{ 255u, 255u, 255u, 18u },
                0.85f);
        }

        Surface.StrokePolyline(OuterRing, ColorRgba{ 112u, 112u, 112u, 166u }, 1.0f, false);
    }

    // 2. Night arc (start = PI, dashed #77736b) + Day arc (start = 0, solid #e2ac5b)
    {
        for (int Seg = 0; Seg < 80; ++Seg)
        {
            if ((Seg % 2) == 0)
            {
                const auto [Nx0, Ny0] = OrbitPointSvg(PiFloat + static_cast<float>(Seg)     * PiFloat / 80.0f);
                const auto [Nx1, Ny1] = OrbitPointSvg(PiFloat + static_cast<float>(Seg + 1) * PiFloat / 80.0f);
                Surface.StrokeLine(MapSvg(Nx0, Ny0), MapSvg(Nx1, Ny1), ColorRgba{ 119u, 115u, 107u, 128u }, 1.0f);
            }
        }

        std::array<Point2D, 81u> DayArc {};
        for (std::size_t I = 0u; I < DayArc.size(); ++I)
        {
            const auto [Dx, Dy] = OrbitPointSvg(static_cast<float>(I) * PiFloat / 80.0f);
            DayArc[I]           = MapSvg(Dx, Dy);
        }
        Surface.StrokePolyline(DayArc, ColorRgba{ 226u, 172u, 91u, 245u }, 1.65f, false);
    }

    // 3. Plumb line, shadow ellipse, horizon node (#181818 fill + #f1efe7 stroke), and glowing Sun marker
    {
        const auto [Sx, Sy]   = OrbitPointSvg(DisplayElDeg * DegToRadF);
        const auto [Hx, Hy]   = OrbitPointSvg(0.0f);
        const Point2D SunPt   = MapSvg(Sx, Sy);
        const Point2D HorizPt = MapSvg(Hx, Hy);
        const Point2D ShadPt  = MapSvg(Sx, Hy);
        const bool    Night   = (DisplayElDeg < 0.0f);

        ConstructDashedSegment(Surface, SunPt, HorizPt, ColorRgba{ 184u, 170u, 142u, 140u }, 2.2f, 3.2f, 0.95f);

        // Soft shadow ellipse at (x, hy)
        Surface.FillRectangle({ ShadPt.X - 4.2f, ShadPt.Y - 1.6f, 8.4f, 3.2f }, ColorRgba{ 197u, 192u, 182u, 82u }, 1.6f);

        // Horizon ring marker at (hx, hy)
        const float Hr = 5.5f * ScaleX;
        Surface.FillCircle(HorizPt, Hr, ColorRgba{ 24u, 24u, 24u, 255u });
        Surface.StrokeCircle(HorizPt, Hr, ColorRgba{ 241u, 239u, 231u, 245u }, 1.45f);

        // Sun marker at (x, y)
        const float Sr = 8.0f * ScaleX;
        if (!Night)
        {
            Surface.FillCircle(SunPt, 21.0f * ScaleX, ColorRgba{ 255u, 218u, 135u, 26u });
            Surface.FillCircle(SunPt, 13.5f * ScaleX, ColorRgba{ 255u, 218u, 135u, 58u });
            Surface.FillCircle(SunPt, Sr, ColorRgba{ 244u, 205u, 117u, 255u });
            Surface.StrokeCircle(SunPt, Sr, ColorRgba{ 184u, 144u, 69u, 255u }, 1.0f);
            Surface.FillCircle(SunPt, 4.4f * ScaleX, ColorRgba{ 255u, 244u, 199u, 255u });
        }
        else
        {
            Surface.FillCircle(SunPt, Sr, ColorRgba{ 155u, 128u, 92u, 255u });
            Surface.StrokeCircle(SunPt, Sr, ColorRgba{ 155u, 128u, 92u, 255u }, 1.0f);
        }
    }

    // 4. Time & Cardinal labels ("12h", "24h", "N", "S", "W", "E") at exact environment-graphics.jsx SVG coordinates
    {
        auto DrawCenteredGizmoLabel = [&](float Sx, float Sy, const char* Txt, ColorRgba Ink) noexcept
        {
            const Point2D P  = MapSvg(Sx, Sy);
            const float   TW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.5f, Txt);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { P.X - TW * 0.5f, P.Y - 4.5f }, 8.5f, Ink, Txt);
        };
        const ColorRgba TimeInk { 112u, 112u, 112u, 210u };
        const ColorRgba CardInk { 126u, 126u, 126u, 220u };
        DrawCenteredGizmoLabel(180.0f,  22.0f, "12h", TimeInk);
        DrawCenteredGizmoLabel(180.0f, 266.0f, "24h", TimeInk);
        DrawCenteredGizmoLabel(180.0f,  80.0f, "N",   CardInk);
        DrawCenteredGizmoLabel(180.0f, 208.0f, "S",   CardInk);
        DrawCenteredGizmoLabel( 47.0f, 145.0f, "W",   CardInk);
        DrawCenteredGizmoLabel(313.0f, 145.0f, "E",   CardInk);
    }

    Surface.PopClip();

    // 5. Interactive pointer drag steers Manual azimuth + Manual elevation directly (matching environment-graphics.jsx)
    const Point2D Cur { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    if (Input.PrimaryPointer.Enabled && Input.PrimaryPointer.Pressed && Frame.Contains(Cur) && InOutActiveDragId == 0u)
    {
        InOutActiveDragId = ControlId;
    }
    if (InOutActiveDragId == ControlId)
    {
        if (Input.PrimaryPointer.Down)
        {
            NoteInteractiveDragActive(true);
            const float Sx = (Cur.X - Frame.X) / ScaleX;
            const float Sy = (Cur.Y - Frame.Y) / ScaleY;
            const float Dx = (Sx - CxSvg) / RSvg;
            const float Dy = (Sy - CySvg) / RySvg;
            float Az = std::atan2(Dy, Dx) * RadToDegF + 135.0f;
            Az = std::fmod(std::fmod(Az, 360.0f) + 360.0f, 360.0f);
            const float Radial = std::clamp(std::sqrt(Dx * Dx + Dy * Dy), 0.0f, 1.25f);
            const float El = std::clamp((1.0f - Radial) * 90.0f - std::max(0.0f, Sy - 165.0f) * 0.65f, -90.0f, 90.0f);

            InOutSolar.ManualAzimuthDegrees    = std::round(Az);
            InOutSolar.ManualElevationDegrees  = std::round(El);
            InOutSolar.ManualDirectionOverride = true;
            InOutSolar.CycleAnimationEnabled   = false;
            InOutRealTime                      = false;
            OutMutated                         = true;
        }
        else
        {
            InOutActiveDragId = 0u;
        }
    }

    return Frame.Bottom();
}

// 1:1 SunReferenceCards.jsx .sun-ref-lat pill slider (18px dark pill track + 20px white circular thumb, synced with Dynamic -> Latitude)
[[nodiscard]] float ConstructSunRefLatitudeSlider(
    PixelSpace&             Surface,
    float                   LeftX,
    float                   TopY,
    float                   Width,
    uint32_t                ControlId,
    float&                  InOutLatitudeDeg,
    uint32_t&               InOutActiveDragId,
    const PaneInputReading& Input,
    bool&                   OutMutated) noexcept
{
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX, TopY }, 11.0f,
        ColorRgba{ 170u, 170u, 170u, 255u }, "Latitude");
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX, TopY + 15.0f }, 9.5f,
        ColorRgba{ 122u, 124u, 126u, 255u }, "Adjust observer latitude");

    char ValBuf[24]{};
    std::snprintf(ValBuf, sizeof(ValBuf), "%.1f\xC2\xB0", InOutLatitudeDeg);
    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 20.0f, ValBuf);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX + Width - VW, TopY + 2.0f }, 20.0f,
        ColorRgba{ 232u, 232u, 230u, 255u }, ValBuf);

    const Rectangle2D Track  { LeftX, TopY + 33.0f, Width, 18.0f };
    const Rectangle2D HitBox { LeftX - 4.0f, Track.Y - 4.0f, Width + 8.0f, 26.0f };
    RegisterInteractiveRect(HitBox);

    const Point2D Cur { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    if (Input.PrimaryPointer.Enabled && Input.PrimaryPointer.Pressed && HitBox.Contains(Cur) && InOutActiveDragId == 0u)
    {
        InOutActiveDragId = ControlId;
    }
    if (InOutActiveDragId == ControlId)
    {
        if (Input.PrimaryPointer.Down)
        {
            NoteInteractiveDragActive(true);
            const float T = std::clamp((Cur.X - Track.X) / std::max(1.0f, Track.Width), 0.0f, 1.0f);
            InOutLatitudeDeg = std::round((-90.0f + T * 180.0f) * 10.0f) * 0.1f;
            OutMutated       = true;
        }
        else
        {
            InOutActiveDragId = 0u;
        }
    }

    const float Norm   = std::clamp((InOutLatitudeDeg + 90.0f) / 180.0f, 0.0f, 1.0f);
    const float ThumbR = 9.5f;
    const float ThumbX = Track.X + ThumbR + Norm * std::max(0.0f, Track.Width - ThumbR * 2.0f);
    Surface.FillRectangle(Track, ColorRgba{ 36u, 37u, 39u, 255u }, 9.0f);
    Surface.FillRectangle({ Track.X, Track.Y, std::max(18.0f, ThumbX - Track.X + ThumbR), Track.Height }, ColorRgba{ 58u, 60u, 64u, 255u }, 9.0f);
    Surface.StrokeRectangle(Track, ColorRgba{ 255u, 255u, 255u, 14u }, 9.0f, 1.0f);
    Surface.FillCircle({ ThumbX, Track.Center().Y }, ThumbR, ColorRgba{ 230u, 230u, 230u, 255u });

    char HemiBuf[32]{};
    std::snprintf(HemiBuf, sizeof(HemiBuf), "%.1f\xC2\xB0 %c", std::fabs(InOutLatitudeDeg), InOutLatitudeDeg < 0.0f ? 'S' : 'N');
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX, Track.Bottom() + 7.0f }, 9.5f,
        ColorRgba{ 133u, 133u, 133u, 255u }, HemiBuf);

    return Track.Bottom() + 19.0f;
}

// 1:1 SunTemperatureControl.jsx/.css (1,000 K -> 40,000 K Planck gradient pill + linear thumb + 3 tick anchors + note)
[[nodiscard]] float ConstructSunTemperatureSlider(
    PixelSpace&                  Surface,
    float                        LeftX,
    float                        TopY,
    float                        InnerWidth,
    uint32_t                     ControlId,
    SolarCelestialConfiguration& InOutSolar,
    float                        EffectiveKelvin,
    uint32_t&                    InOutActiveDragId,
    const PaneInputReading&      Input,
    bool&                        OutMutated) noexcept
{
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX, TopY + 4.0f }, 11.0f,
        ColorRgba{ 162u, 162u, 162u, 255u }, "Colour Temperature");

    char NumBuf[24]{};
    std::snprintf(NumBuf, sizeof(NumBuf), "%.0f", EffectiveKelvin);
    const float KW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, "K");
    const float NW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light,   18.5f, NumBuf);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Light, { LeftX + InnerWidth - KW - 4.0f - NW, TopY - 1.0f }, 18.5f,
        ColorRgba{ 236u, 236u, 236u, 255u }, NumBuf);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX + InnerWidth - KW, TopY + 5.0f }, 10.5f,
        ColorRgba{ 148u, 148u, 148u, 255u }, "K");

    const Rectangle2D Track  { LeftX, TopY + 25.0f, InnerWidth, 14.0f };
    const Rectangle2D HitBox { LeftX - 4.0f, Track.Y - 6.0f, InnerWidth + 8.0f, 26.0f };
    RegisterInteractiveRect(HitBox);

    struct StopSpec { float Pos; ColorRgba Col; };
    static constexpr std::array<StopSpec, 5u> Stops = {{
        { 0.00f, ColorRgba{ 255u, 119u,   0u, 255u } },
        { 0.16f, ColorRgba{ 255u, 214u, 172u, 255u } },
        { 0.34f, ColorRgba{ 249u, 243u, 232u, 255u } },
        { 0.66f, ColorRgba{ 183u, 203u, 255u, 255u } },
        { 1.00f, ColorRgba{ 158u, 186u, 255u, 255u } },
    }};
    const auto SampleGradient = [](float T) noexcept -> ColorRgba
    {
        const float U = std::clamp(T, 0.0f, 1.0f);
        for (std::size_t I = 0u; I < 4u; ++I)
        {
            if (U <= Stops[I + 1u].Pos || I == 3u)
            {
                const float Span = std::max(1.0e-4f, Stops[I + 1u].Pos - Stops[I].Pos);
                const float F    = std::clamp((U - Stops[I].Pos) / Span, 0.0f, 1.0f);
                const auto Lerp8 = [F](uint8_t A, uint8_t B) noexcept -> uint8_t
                {
                    return static_cast<uint8_t>(std::lround(static_cast<float>(A) + (static_cast<float>(B) - static_cast<float>(A)) * F));
                };
                return ColorRgba{
                    Lerp8(Stops[I].Col.Red,   Stops[I + 1u].Col.Red),
                    Lerp8(Stops[I].Col.Green, Stops[I + 1u].Col.Green),
                    Lerp8(Stops[I].Col.Blue,  Stops[I + 1u].Col.Blue),
                    255u,
                };
            }
        }
        return Stops[4u].Col;
    };

    // Smooth rounded 14px pill gradient (endcaps + 56 interior slices)
    Surface.FillRectangle({ Track.X, Track.Y, 16.0f, Track.Height }, Stops[0u].Col, 7.0f);
    Surface.FillRectangle({ Track.Right() - 16.0f, Track.Y, 16.0f, Track.Height }, Stops[4u].Col, 7.0f);
    const Rectangle2D MidClip { Track.X + 6.0f, Track.Y, std::max(4.0f, Track.Width - 12.0f), Track.Height };
    Surface.PushClip(MidClip, true);
    constexpr int Segs = 56;
    const float SegW = Track.Width / static_cast<float>(Segs);
    for (int S = 0; S < Segs; ++S)
    {
        const float TMid = (static_cast<float>(S) + 0.5f) / static_cast<float>(Segs);
        Surface.FillRectangle(
            { Track.X + static_cast<float>(S) * SegW, Track.Y, SegW + 1.0f, Track.Height },
            SampleGradient(TMid));
    }
    Surface.PopClip();
    Surface.StrokeRectangle(Track, ColorRgba{ 255u, 255u, 255u, 32u }, 7.0f, 1.0f);

    // Linear 1,000..40,000 K input range matching SunTemperatureControl.jsx <input type="range" min="1000" max="40000">
    const auto KelvinToNorm = [](float K) noexcept -> float
    {
        return std::clamp((K - 1000.0f) / 39000.0f, 0.0f, 1.0f);
    };
    const auto NormToKelvin = [](float T) noexcept -> float
    {
        const float Val = 1000.0f + std::clamp(T, 0.0f, 1.0f) * 39000.0f;
        return std::clamp(std::round(Val / 50.0f) * 50.0f, 1000.0f, 40000.0f);
    };

    const Point2D Cur { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    if (Input.PrimaryPointer.Enabled && Input.PrimaryPointer.Pressed && HitBox.Contains(Cur) && InOutActiveDragId == 0u)
    {
        InOutActiveDragId = ControlId;
    }
    if (InOutActiveDragId == ControlId)
    {
        if (Input.PrimaryPointer.Down)
        {
            NoteInteractiveDragActive(true);
            const float Norm = std::clamp((Cur.X - Track.X) / std::max(1.0f, Track.Width), 0.0f, 1.0f);
            InOutSolar.ColorTemperatureKelvin = NormToKelvin(Norm);
            // Dragging Kelvin switches Colour source -> Blackbody (K) while preserving ManualRgbTint!
            InOutSolar.TintSource             = SolarTintSource::KelvinTemperature;
            OutMutated                        = true;
        }
        else
        {
            InOutActiveDragId = 0u;
        }
    }

    const float DisplayK  = (InOutSolar.TintSource == SolarTintSource::KelvinTemperature)
        ? InOutSolar.ColorTemperatureKelvin
        : EffectiveKelvin;
    const float ThumbR    = 9.0f;
    const float ThumbX    = Track.X + ThumbR + KelvinToNorm(DisplayK) * std::max(0.0f, Track.Width - ThumbR * 2.0f);
    const Point2D ThumbPt { ThumbX, Track.Center().Y };
    Surface.FillCircle(ThumbPt, ThumbR + 1.5f, ColorRgba{ 0u, 0u, 0u, 95u });
    Surface.FillCircle(ThumbPt, ThumbR, KelvinToDisplayRgba(DisplayK));
    Surface.StrokeCircle(ThumbPt, ThumbR, ColorRgba{ 255u, 255u, 255u, 240u }, 1.6f);

    const float TickY = Track.Bottom() + 8.0f;
    const ColorRgba TickInk { 124u, 124u, 124u, 255u };
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftX, TickY }, 9.5f, TickInk, "1000 warm");

    const char* MidLbl = "5800 sun";
    const float MidW   = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.5f, MidLbl);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftX + (InnerWidth - MidW) * 0.5f, TickY }, 9.5f, TickInk, MidLbl);

    const char* HiLbl = "40000 cool";
    const float HiW   = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.5f, HiLbl);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftX + InnerWidth - HiW, TickY }, 9.5f, TickInk, HiLbl);

    float NoteY = TickY + 22.0f;
    if (InOutSolar.TintSource != SolarTintSource::KelvinTemperature)
    {
        NoteY = ConstructWrappedParagraph(
            Surface, LeftX, NoteY, InnerWidth, 10.5f, 15.5f, ColorRgba{ 142u, 142u, 142u, 255u },
            "Adjust temperature to use the Kelvin colour source.");
        NoteY += 8.0f;
    }
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX, NoteY }, 10.5f,
        ColorRgba{ 138u, 138u, 138u, 255u },
        "Blackbody tint approximation \xC2\xB7 linear RGB");

    return NoteY + 24.0f;
}

// 1:1 ProjectZero Sun Tint row (.field + .color-input: dark-bezel rectangular swatch + uppercase #FFFFFF; disabled in Kelvin mode)
[[nodiscard]] float ConstructSunTintFieldRow(
    PixelSpace&             Surface,
    float                   LeftX,
    float                   TopY,
    float                   InnerWidth,
    Mathematics::LinearRGB& InOutTint,
    bool                    Disabled,
    const PaneInputReading& Input,
    bool&                   OutMutated) noexcept
{
    const float Opacity = Disabled ? 0.40f : 1.0f;
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX, TopY + 7.0f }, 11.0f,
        InspectorMetrics::MutedInk.ScaledAlpha(Opacity), "Sun Tint");

    const ColorRgba SwatchCol = EncodeLinearRgbToSrgb8(InOutTint);
    char HexBuf[16]{};
    std::snprintf(HexBuf, sizeof(HexBuf), "#%02X%02X%02X", SwatchCol.Red, SwatchCol.Green, SwatchCol.Blue);

    const float       HexW      = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, HexBuf);
    const float       BezelW    = 46.0f;
    const float       BezelH    = 26.0f;
    const Rectangle2D BezelRect { LeftX + InnerWidth - HexW - 10.0f - BezelW, TopY + 1.0f, BezelW, BezelH };
    const Rectangle2D InnerSw   { BezelRect.X + 4.0f, BezelRect.Y + 4.0f, BezelRect.Width - 8.0f, BezelRect.Height - 8.0f };
    const Rectangle2D HitRect   { BezelRect.X, TopY, LeftX + InnerWidth - BezelRect.X, 28.0f };
    if (!Disabled)
    {
        RegisterInteractiveRect(HitRect);
    }

    const Point2D Cur     { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    const bool    Hovered = !Disabled && Input.PrimaryPointer.Enabled && HitRect.Contains(Cur);

    Surface.FillRectangle(BezelRect, ColorRgba{ 8u, 8u, 9u, 255u }.ScaledAlpha(Opacity), 7.0f);
    Surface.StrokeRectangle(BezelRect, ColorRgba{ 255u, 255u, 255u, static_cast<uint8_t>(Hovered ? 46u : 22u) }.ScaledAlpha(Opacity), 7.0f, 1.0f);
    Surface.FillRectangle(InnerSw, SwatchCol.ScaledAlpha(Opacity), 3.0f);

    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX + InnerWidth - HexW, TopY + 8.0f }, 10.5f,
        ColorRgba{ 138u, 140u, 142u, 255u }.ScaledAlpha(Opacity), HexBuf);

    if (Hovered && Input.PrimaryPointer.Pressed)
    {
        static constexpr std::array<Mathematics::LinearRGB, 5u> Palette = {{
            { 1.00f, 1.00f, 1.00f },
            { 1.00f, 0.86f, 0.66f },
            { 1.00f, 0.62f, 0.34f },
            { 0.82f, 0.90f, 1.00f },
            { 1.00f, 0.95f, 0.86f },
        }};
        std::size_t Best = 0u;
        float BestDist = 1.0e9f;
        for (std::size_t I = 0u; I < Palette.size(); ++I)
        {
            const float D = std::fabs(InOutTint.R - Palette[I].R) +
                            std::fabs(InOutTint.G - Palette[I].G) +
                            std::fabs(InOutTint.B - Palette[I].B);
            if (D < BestDist) { BestDist = D; Best = I; }
        }
        InOutTint  = Palette[(Best + 1u) % Palette.size()];
        OutMutated = true;
    }

    return TopY + 34.0f;
}

struct SunBakePresetOption
{
    const char* Label;
    const char* SubLabel;
    uint32_t    WidthPx;
    uint32_t    HeightPx;
};

void DrawTrayDownloadIcon(PixelSpace& Surface, Point2D Center, float Radius, ColorRgba Ink) noexcept
{
    // Downward arrow into open tray (exact HTML "Use baked image" & Save button icon)
    Surface.StrokeLine({ Center.X, Center.Y - Radius * 0.68f }, { Center.X, Center.Y + Radius * 0.22f }, Ink, 1.6f);
    const std::array<Point2D, 3u> Head = {{
        { Center.X - Radius * 0.40f, Center.Y - Radius * 0.14f },
        { Center.X,                  Center.Y + Radius * 0.26f },
        { Center.X + Radius * 0.40f, Center.Y - Radius * 0.14f },
    }};
    Surface.StrokePolyline(Head, Ink, 1.6f, false);
    const std::array<Point2D, 4u> Tray = {{
        { Center.X - Radius * 0.68f, Center.Y + Radius * 0.18f },
        { Center.X - Radius * 0.68f, Center.Y + Radius * 0.62f },
        { Center.X + Radius * 0.68f, Center.Y + Radius * 0.62f },
        { Center.X + Radius * 0.68f, Center.Y + Radius * 0.18f },
    }};
    Surface.StrokePolyline(Tray, Ink, 1.6f, false);
}

void DrawUploadArrowIcon(PixelSpace& Surface, Point2D Center, float Radius, ColorRgba Ink) noexcept
{
    // Crisp upward arrow above baseline ("↥ Load image" without relying on missing font codepoint)
    Surface.StrokeLine({ Center.X - Radius * 0.46f, Center.Y - Radius * 0.68f }, { Center.X + Radius * 0.46f, Center.Y - Radius * 0.68f }, Ink, 1.25f);
    Surface.StrokeLine({ Center.X, Center.Y + Radius * 0.68f }, { Center.X, Center.Y - Radius * 0.36f }, Ink, 1.25f);
    const std::array<Point2D, 3u> Head = {{
        { Center.X - Radius * 0.36f, Center.Y - Radius * 0.04f },
        { Center.X,                  Center.Y - Radius * 0.42f },
        { Center.X + Radius * 0.36f, Center.Y - Radius * 0.04f },
    }};
    Surface.StrokePolyline(Head, Ink, 1.25f, false);
}

void DrawRefreshCycleIcon(PixelSpace& Surface, Point2D Center, float Radius, ColorRgba Ink) noexcept
{
    std::array<Point2D, 19u> Arc {};
    for (std::size_t I = 0u; I < Arc.size(); ++I)
    {
        const float A = (-0.35f + 1.65f * static_cast<float>(I) / 18.0f) * PiFloat;
        Arc[I]        = { Center.X + std::cos(A) * Radius * 0.66f, Center.Y + std::sin(A) * Radius * 0.66f };
    }
    Surface.StrokePolyline(Arc, Ink, 1.35f, false);
    const Point2D Tip = Arc.front();
    Surface.StrokeLine({ Tip.X - 3.0f, Tip.Y - 1.2f }, Tip, Ink, 1.35f);
    Surface.StrokeLine(Tip, { Tip.X + 0.8f, Tip.Y + 3.0f }, Ink, 1.35f);
}

// 1:1 BakedMapCards.jsx 3-state card (unbaked tile+Bake/Load -> 2x2 Bake settings + metadata -> Baked LUT + axes + Rebake/Save)
[[nodiscard]] float ConstructSunBakedMapCard(
    PixelSpace&                          Surface,
    float                                LeftX,
    float                                TopY,
    float                                InnerWidth,
    const char*                          Title,
    const char*                          LutTagName,
    std::span<const SunBakePresetOption> Presets,
    const char*                          FormatDesc,
    bool                                 SquarePreview,
    float                                CurrentElevationDeg,
    SunBakeSlotState&                    InOutState,
    InspectorPreviewSurface&             PreviewSurface,
    const PaneInputReading&              Input,
    bool&                                OutMutated,
    bool&                                OutNeedsBakeRefresh) noexcept
{
    OutNeedsBakeRefresh = false;
    const float   BodyX = LeftX + 21.0f; // Exact tab-5-baking-metrics.json: x=51 at LeftX=30 -> w=238
    const float   BodyW = std::max(100.0f, InnerWidth - 42.0f);
    const Point2D Cur   { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };

    const std::size_t SelIdx    = std::min<std::size_t>(InOutState.ResolutionIndex, Presets.size() - 1u);
    const auto&       ActiveOpt = Presets[SelIdx];

    float BodyContentH = 108.0f; // Exact 189px unbaked card height (tab-5-baking-full.png)
    if (InOutState.SettingsOpen)
    {
        BodyContentH = 338.0f; // Exact 2x2 preset grid + metadata <dl> + Cancel/Bake row (tab-5-baking-settings.png)
    }
    else if (InOutState.Baked)
    {
        BodyContentH = SquarePreview ? 270.0f : 128.0f; // Exact tab-5-baking-baked.png heights
    }

    const float       CardH    = 61.0f + BodyContentH + 20.0f;
    const Rectangle2D CardRect { LeftX, TopY, InnerWidth, CardH };
    Surface.FillRectangle(CardRect, InspectorMetrics::SectionFill, InspectorMetrics::SectionRadius);
    Surface.StrokeRectangle(CardRect, InspectorMetrics::SectionBorder, InspectorMetrics::SectionRadius, 1.0f);
    ConstructCardMarkGlyph(Surface, InspectorCardMark::Bake, { BodyX, TopY + 23.0f }, 15.0f, InspectorMetrics::CardMarkGold);
    WorkspaceAppearance::ConstructTruncatedText(
        Surface, FontWeightClass::Light, { BodyX + 22.0f, TopY + 24.0f }, BodyW - 24.0f, 14.0f,
        ColorRgba{ 222u, 222u, 220u, 255u }, Title);

    RegisterInteractiveRect({ BodyX, TopY + 56.0f, BodyW, BodyContentH });
    float Y = TopY + 58.0f;

    if (InOutState.SettingsOpen)
    {
        // State B: Exact BakedMapCards.jsx Bake settings (tab-5-baking-settings.png!)
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Medium, { BodyX, Y }, 11.5f,
            ColorRgba{ 236u, 236u, 236u, 255u }, "Bake settings");
        const float HW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 11.5f, "Bake settings");
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { BodyX + HW + 8.0f, Y + 1.0f }, 10.5f,
            ColorRgba{ 138u, 140u, 144u, 255u }, LutTagName);
        Y += 24.0f;

        // 2x2 Resolution Preset Grid
        const float GapX  = 8.0f;
        const float GapY  = 8.0f;
        const float CellW = (BodyW - GapX) * 0.5f;
        const float CellH = 44.0f;
        for (std::size_t I = 0u; I < Presets.size() && I < 4u; ++I)
        {
            const float CX = BodyX + static_cast<float>(I % 2u) * (CellW + GapX);
            const float CY = Y     + static_cast<float>(I / 2u) * (CellH + GapY);
            const Rectangle2D Cell { CX, CY, CellW, CellH };
            const bool Selected = (I == SelIdx);
            const bool Hov      = Input.PrimaryPointer.Enabled && Cell.Contains(Cur);

            if (Selected)
            {
                Surface.FillRectangle(Cell, ColorRgba{ 54u, 45u, 30u, 255u }, 10.0f);
                Surface.StrokeRectangle(Cell, ColorRgba{ 204u, 156u, 74u, 230u }, 10.0f, 1.15f);
            }
            else
            {
                Surface.FillRectangle(Cell, Hov ? ColorRgba{ 36u, 37u, 40u, 255u } : ColorRgba{ 28u, 29u, 31u, 255u }, 10.0f);
                Surface.StrokeRectangle(Cell, ColorRgba{ 255u, 255u, 255u, 20u }, 10.0f, 1.0f);
            }

            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::SemiBold, { Cell.X + 11.0f, Cell.Y + 8.0f }, 11.0f,
                Selected ? ColorRgba{ 244u, 208u, 136u, 255u } : ColorRgba{ 234u, 236u, 238u, 255u },
                Presets[I].Label);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { Cell.X + 11.0f, Cell.Y + 24.0f }, 9.5f,
                Selected ? ColorRgba{ 184u, 166u, 132u, 255u } : ColorRgba{ 132u, 134u, 138u, 255u },
                Presets[I].SubLabel);

            if (Hov && Input.PrimaryPointer.Pressed)
            {
                InOutState.ResolutionIndex = static_cast<uint32_t>(I);
                OutMutated                 = true;
            }
        }
        Y += CellH * 2.0f + GapY + 12.0f;

        // Metadata <dl> summary box (#1b1c1e, 12px radius)
        const uint32_t TexelCount = ActiveOpt.WidthPx * ActiveOpt.HeightPx;
        const uint32_t SizeKb     = std::max(1u, (TexelCount * 4u) / 1024u);
        char TexelsStr[32]{}, SizeStr[48]{}, XDesc[64]{}, YDesc[64]{};
        if (TexelCount >= 1000u)
        {
            std::snprintf(TexelsStr, sizeof(TexelsStr), "%u,%03u", TexelCount / 1000u, TexelCount % 1000u);
        }
        else
        {
            std::snprintf(TexelsStr, sizeof(TexelsStr), "%u", TexelCount);
        }
        std::snprintf(SizeStr, sizeof(SizeStr), "%u KB \xC2\xB7 4 bytes a texel", SizeKb);
        if (!SquarePreview)
        {
            std::snprintf(XDesc, sizeof(XDesc), "Sun elevation -12\xC2\xB0 to 90\xC2\xB0 \xC2\xB7 %u cols", ActiveOpt.WidthPx);
            std::snprintf(YDesc, sizeof(YDesc), "Light Beam / Fill \xC2\xB7 %u rows", ActiveOpt.HeightPx);
        }
        else
        {
            std::snprintf(XDesc, sizeof(XDesc), "Horizontal angle -3\xC2\xB0 to 3\xC2\xB0 \xC2\xB7 %u cols", ActiveOpt.WidthPx);
            std::snprintf(YDesc, sizeof(YDesc), "Vertical angle -3\xC2\xB0 to 3\xC2\xB0 \xC2\xB7 %u rows", ActiveOpt.HeightPx);
        }

        const Rectangle2D MetaBox { BodyX, Y, BodyW, 152.0f };
        Surface.FillRectangle(MetaBox, ColorRgba{ 26u, 27u, 29u, 255u }, 12.0f);
        Surface.StrokeRectangle(MetaBox, ColorRgba{ 255u, 255u, 255u, 16u }, 12.0f, 1.0f);

        struct MetaRow { const char* Key; const char* Val; };
        const std::array<MetaRow, 6u> Rows = {{
            { "RESOLUTION", ActiveOpt.Label },
            { "FORMAT",     FormatDesc      },
            { "TEXELS",     TexelsStr       },
            { "SIZE",       SizeStr         },
            { "X",          XDesc           },
            { "Y",          YDesc           },
        }};
        float RY = MetaBox.Y + 11.0f;
        for (const auto& R : Rows)
        {
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { MetaBox.X + 10.0f, RY + 1.0f }, 8.5f,
                ColorRgba{ 122u, 124u, 128u, 255u }, R.Key);
            WorkspaceAppearance::ConstructTruncatedText(
                Surface, FontWeightClass::Regular, { MetaBox.X + 74.0f, RY }, MetaBox.Width - 84.0f, 10.0f,
                ColorRgba{ 222u, 224u, 228u, 255u }, R.Val);
            RY += 22.0f;
        }
        Y = MetaBox.Bottom() + 12.0f;

        // Bottom-right Cancel + amber Bake action buttons
        const float GoW     = 72.0f;
        const float CancelW = 58.0f;
        const Rectangle2D GoBtn     { BodyX + BodyW - GoW, Y, GoW, 28.0f };
        const Rectangle2D CancelBtn { GoBtn.X - 8.0f - CancelW, Y, CancelW, 28.0f };
        const bool CancelHov = Input.PrimaryPointer.Enabled && CancelBtn.Contains(Cur);
        const bool GoHov     = Input.PrimaryPointer.Enabled && GoBtn.Contains(Cur);

        Surface.FillRectangle(CancelBtn, CancelHov ? ColorRgba{ 44u, 45u, 49u, 255u } : ColorRgba{ 30u, 31u, 34u, 255u }, 8.0f);
        Surface.StrokeRectangle(CancelBtn, ColorRgba{ 255u, 255u, 255u, 20u }, 8.0f, 1.0f);
        const float CW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, "Cancel");
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { CancelBtn.Center().X - CW * 0.5f, CancelBtn.Y + 7.5f }, 10.5f,
            ColorRgba{ 188u, 190u, 194u, 255u }, "Cancel");

        Surface.FillRectangle(GoBtn, GoHov ? ColorRgba{ 88u, 70u, 40u, 255u } : ColorRgba{ 70u, 56u, 32u, 255u }, 8.0f);
        Surface.StrokeRectangle(GoBtn, ColorRgba{ 204u, 156u, 74u, 120u }, 8.0f, 1.0f);
        const float BW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 10.5f, "Bake");
        const float StartX = GoBtn.Center().X - (13.0f + 5.0f + BW) * 0.5f;
        ConstructCardMarkGlyph(Surface, InspectorCardMark::Bake, { StartX, GoBtn.Y + 7.5f }, 13.0f, ColorRgba{ 244u, 208u, 136u, 255u });
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Medium, { StartX + 18.0f, GoBtn.Y + 7.5f }, 10.5f,
            ColorRgba{ 244u, 208u, 136u, 255u }, "Bake");

        if (CancelHov && Input.PrimaryPointer.Pressed)
        {
            InOutState.SettingsOpen = false;
            OutMutated              = true;
        }
        if (GoHov && Input.PrimaryPointer.Pressed)
        {
            InOutState.Baked        = true;
            InOutState.UseBakedLut  = true;
            InOutState.SettingsOpen = false;
            ++InOutState.BakedRevision;
            OutNeedsBakeRefresh     = true;
            OutMutated              = true;
        }
    }
    else if (InOutState.Baked)
    {
        // State C: Exact BakedMapCards.jsx baked layout (tab-5-baking-baked.png!)
        // .baked-map-bar: emerald "✓ Baked" pill (vector checkmark!) + "256 × 64" + 26x26 Rebake & Save icon buttons
        const Rectangle2D Badge { BodyX, Y, 64.0f, 22.0f };
        Surface.FillRectangle(Badge, ColorRgba{ 25u, 56u, 37u, 255u }, 11.0f);
        Surface.StrokeRectangle(Badge, ColorRgba{ 72u, 208u, 122u, 85u }, 11.0f, 1.0f);
        {
            const std::array<Point2D, 3u> Check = {{
                { Badge.X + 9.5f,  Badge.Y + 11.5f },
                { Badge.X + 12.2f, Badge.Y + 14.2f },
                { Badge.X + 17.2f, Badge.Y + 8.6f  },
            }};
            Surface.StrokePolyline(Check, ColorRgba{ 118u, 232u, 156u, 255u }, 1.45f, false);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Medium, { Badge.X + 22.0f, Badge.Y + 5.0f }, 10.0f,
                ColorRgba{ 214u, 244u, 224u, 255u }, "Baked");
        }

        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { Badge.Right() + 8.0f, Badge.Y + 5.5f }, 10.0f,
            ColorRgba{ 148u, 150u, 154u, 255u }, ActiveOpt.Label);

        const Rectangle2D SaveBtn   { BodyX + BodyW - 25.0f, Y - 1.0f, 25.0f, 24.0f };
        const Rectangle2D RebakeBtn { SaveBtn.X - 5.0f - 25.0f, Y - 1.0f, 25.0f, 24.0f };
        const bool RebakeHov = Input.PrimaryPointer.Enabled && RebakeBtn.Contains(Cur);
        const bool SaveHov   = Input.PrimaryPointer.Enabled && SaveBtn.Contains(Cur);

        for (const auto& [Btn, Hov] : { std::pair{ RebakeBtn, RebakeHov }, std::pair{ SaveBtn, SaveHov } })
        {
            Surface.FillRectangle(Btn, Hov ? ColorRgba{ 46u, 48u, 52u, 255u } : ColorRgba{ 32u, 33u, 36u, 255u }, 7.0f);
            Surface.StrokeRectangle(Btn, ColorRgba{ 255u, 255u, 255u, 20u }, 7.0f, 1.0f);
        }
        DrawRefreshCycleIcon(Surface, RebakeBtn.Center(), 7.5f, ColorRgba{ 196u, 198u, 202u, 255u });
        DrawTrayDownloadIcon(Surface, SaveBtn.Center(),   7.0f, ColorRgba{ 196u, 198u, 202u, 255u });

        if (RebakeHov && Input.PrimaryPointer.Pressed)
        {
            InOutState.SettingsOpen = true;
            OutMutated              = true;
        }
        Y += 32.0f;

        if (!SquarePreview)
        {
            // Horizontal 256x64 Sun lighting LUT with left "Beam" / "Fill" labels, "Now 34.4°" marker, and "-12°..90°" X ticks
            const float AxisLeftW = 30.0f;
            const Rectangle2D PlotRect { BodyX + AxisLeftW, Y, BodyW - AxisLeftW, 54.0f };
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { BodyX + 2.0f, PlotRect.Y + 8.0f }, 9.5f,
                ColorRgba{ 140u, 142u, 146u, 255u }, "Beam");
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { BodyX + 7.0f, PlotRect.Y + 33.0f }, 9.5f,
                ColorRgba{ 140u, 142u, 146u, 255u }, "Fill");

            PreviewSurface.Present(
                Surface, PlotRect, 11.0f,
                ColorRgba{ 255u, 255u, 255u, 255u },
                InspectorPreviewFitMode::Stretch,
                ColorRgba{ 8u, 9u, 11u, 255u });
            Surface.StrokeRectangle(PlotRect, ColorRgba{ 255u, 255u, 255u, 22u }, 11.0f, 1.0f);

            const float NormX = std::clamp((CurrentElevationDeg + 12.0f) / 102.0f, 0.0f, 1.0f);
            const float MarkX = PlotRect.X + NormX * PlotRect.Width;
            Surface.StrokeLine({ MarkX, PlotRect.Y + 1.0f }, { MarkX, PlotRect.Bottom() - 1.0f }, ColorRgba{ 218u, 168u, 82u, 230u }, 1.25f);

            char NowLbl[32]{};
            std::snprintf(NowLbl, sizeof(NowLbl), "Now %.1f\xC2\xB0", CurrentElevationDeg);
            const float NW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 9.0f, NowLbl);
            const float NX = std::clamp(MarkX + 5.0f, PlotRect.X + 6.0f, PlotRect.Right() - NW - 6.0f);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Medium, { NX + 0.6f, PlotRect.Y + 6.6f }, 9.0f, ColorRgba{ 20u, 16u, 10u, 165u }, NowLbl);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Medium, { NX, PlotRect.Y + 6.0f }, 9.0f, ColorRgba{ 252u, 248u, 240u, 255u }, NowLbl);

            static constexpr std::array<const char*, 5u> XTicks = {{ "-12\xC2\xB0", "14\xC2\xB0", "39\xC2\xB0", "65\xC2\xB0", "90\xC2\xB0" }};
            for (std::size_t T = 0u; T < XTicks.size(); ++T)
            {
                const float U  = static_cast<float>(T) / 4.0f;
                const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.0f, XTicks[T]);
                const float TX = PlotRect.X + U * (PlotRect.Width - TW);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { TX, PlotRect.Bottom() + 5.0f }, 9.0f,
                    ColorRgba{ 138u, 140u, 144u, 255u }, XTicks[T]);
            }
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { BodyX, PlotRect.Bottom() + 22.0f }, 9.5f,
                ColorRgba{ 148u, 150u, 154u, 255u }, "Point at the image to read it");
        }
        else
        {
            // Square 192x192 Sun disk bake with left "3° / 0° / -3°" ticks and bottom "-3° / 0° / 3°" ticks
            const float AxisLeftW = 24.0f;
            const float Side      = BodyW - AxisLeftW; // ~214px
            const Rectangle2D PlotRect { BodyX + AxisLeftW, Y, Side, 196.0f };

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + 6.0f, PlotRect.Y + 1.0f }, 9.0f, ColorRgba{ 138u, 140u, 144u, 255u }, "3\xC2\xB0");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + 6.0f, PlotRect.Center().Y - 5.0f }, 9.0f, ColorRgba{ 138u, 140u, 144u, 255u }, "0\xC2\xB0");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + 2.0f, PlotRect.Bottom() - 11.0f }, 9.0f, ColorRgba{ 138u, 140u, 144u, 255u }, "-3\xC2\xB0");

            PreviewSurface.Present(
                Surface, PlotRect, 11.0f,
                ColorRgba{ 255u, 255u, 255u, 255u },
                InspectorPreviewFitMode::Stretch,
                ColorRgba{ 208u, 218u, 232u, 255u });
            Surface.StrokeRectangle(PlotRect, ColorRgba{ 255u, 255u, 255u, 24u }, 11.0f, 1.0f);

            static constexpr std::array<const char*, 3u> XTicks = {{ "-3\xC2\xB0", "0\xC2\xB0", "3\xC2\xB0" }};
            for (std::size_t T = 0u; T < XTicks.size(); ++T)
            {
                const float U  = static_cast<float>(T) * 0.5f;
                const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.0f, XTicks[T]);
                const float TX = PlotRect.X + U * (PlotRect.Width - TW);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { TX, PlotRect.Bottom() + 5.0f }, 9.0f,
                    ColorRgba{ 138u, 140u, 144u, 255u }, XTicks[T]);
            }
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { BodyX, PlotRect.Bottom() + 22.0f }, 9.5f,
                ColorRgba{ 148u, 150u, 154u, 255u }, "Point at the image to read it");
        }
    }
    else
    {
        // State A: Exact BakedMapCards.jsx unbaked layout (tab-5-baking-full.png!)
        // Left: 102x104 #1c1d1f disabled tile with 36x36 #2a2b2e rounded-10px tray-download icon + "Use baked image" + grey "UNAVAILABLE"
        const Rectangle2D Tile { BodyX, Y + 1.0f, 104.0f, 104.0f };
        Surface.FillRectangle(Tile, ColorRgba{ 29u, 30u, 32u, 255u }, 14.0f);
        Surface.StrokeRectangle(Tile, ColorRgba{ 255u, 255u, 255u, 18u }, 14.0f, 1.0f);

        const Rectangle2D Seat { Tile.Center().X - 18.0f, Tile.Y + 15.0f, 36.0f, 36.0f };
        Surface.FillRectangle(Seat, ColorRgba{ 43u, 44u, 47u, 255u }, 10.0f);
        DrawTrayDownloadIcon(Surface, Seat.Center(), 10.5f, ColorRgba{ 146u, 148u, 152u, 255u });

        const char* UseLbl = "Use baked image";
        const float UW     = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, UseLbl);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { Tile.Center().X - UW * 0.5f, Tile.Y + 61.0f }, 10.5f,
            ColorRgba{ 152u, 154u, 158u, 255u }, UseLbl);

        const char* Stat = "U N A V A I L A B L E";
        const float SW   = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.2f, Stat);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { Tile.Center().X - SW * 0.5f, Tile.Y + 80.0f }, 7.2f,
            ColorRgba{ 118u, 120u, 124u, 255u }, Stat);

        const float RX = Tile.Right() + 10.0f;
        const float RW = BodyW - (Tile.Width + 10.0f);

        const Rectangle2D BakeBtn { RX, Y + 2.0f, RW, 34.0f };
        const Rectangle2D LoadBtn { RX, BakeBtn.Bottom() + 8.0f, RW, 34.0f };
        const bool BakeHov = Input.PrimaryPointer.Enabled && BakeBtn.Contains(Cur);
        const bool LoadHov = Input.PrimaryPointer.Enabled && LoadBtn.Contains(Cur);

        Surface.FillRectangle(BakeBtn, BakeHov ? ColorRgba{ 44u, 45u, 49u, 255u } : ColorRgba{ 29u, 30u, 33u, 255u }, 9.0f);
        Surface.StrokeRectangle(BakeBtn, ColorRgba{ 255u, 255u, 255u, 24u }, 9.0f, 1.0f);
        {
            const float BW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 11.0f, "Bake");
            const float StartX = BakeBtn.Center().X - (15.0f + 7.0f + BW) * 0.5f;
            ConstructCardMarkGlyph(Surface, InspectorCardMark::Bake, { StartX, BakeBtn.Y + 9.5f }, 15.0f, ColorRgba{ 244u, 244u, 246u, 255u });
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Medium, { StartX + 22.0f, BakeBtn.Y + 10.5f }, 11.0f,
                ColorRgba{ 242u, 242u, 244u, 255u }, "Bake");
        }

        Surface.FillRectangle(LoadBtn, LoadHov ? ColorRgba{ 42u, 43u, 47u, 255u } : ColorRgba{ 35u, 36u, 39u, 255u }, 9.0f);
        Surface.StrokeRectangle(LoadBtn, ColorRgba{ 255u, 255u, 255u, 18u }, 9.0f, 1.0f);
        {
            const char* LoadTxt = "Load image";
            const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, LoadTxt);
            const float StartX = LoadBtn.Center().X - (12.0f + 7.0f + LW) * 0.5f;
            DrawUploadArrowIcon(Surface, { StartX + 6.0f, LoadBtn.Center().Y }, 5.5f, ColorRgba{ 146u, 148u, 152u, 255u });
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { StartX + 19.0f, LoadBtn.Y + 11.0f }, 10.5f,
                ColorRgba{ 146u, 148u, 152u, 255u }, LoadTxt);
        }

        char NotBakedLbl[64]{};
        std::snprintf(NotBakedLbl, sizeof(NotBakedLbl), "Not baked \xC2\xB7 %s", ActiveOpt.Label);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { RX + 1.0f, LoadBtn.Bottom() + 10.0f }, 9.8f,
            ColorRgba{ 134u, 136u, 140u, 255u }, NotBakedLbl);

        if (BakeHov && Input.PrimaryPointer.Pressed)
        {
            InOutState.SettingsOpen = true;
            OutMutated              = true;
        }
        if (LoadHov && Input.PrimaryPointer.Pressed)
        {
            InOutState.Baked        = true;
            InOutState.UseBakedLut  = true;
            InOutState.SettingsOpen = false;
            ++InOutState.BakedRevision;
            OutNeedsBakeRefresh     = true;
            OutMutated              = true;
        }
    }

    return CardRect.Bottom() + InspectorMetrics::SectionGap;
}

} // namespace

void SolarInspector::UpdateLightingBakeSurface(
    const SolarCelestialConfiguration& Solar,
    uint32_t                           ResolutionIndex,
    uint64_t                           BakedRevision)
{
    static constexpr std::array<uint32_t, 4u> Widths  = {{  64u, 128u, 256u, 512u }};
    static constexpr std::array<uint32_t, 4u> Heights = {{  16u,  32u,  64u, 128u }};
    const uint32_t W = Widths[std::min<uint32_t>(ResolutionIndex, 3u)];
    const uint32_t H = Heights[std::min<uint32_t>(ResolutionIndex, 3u)];

    uint64_t Sig = 0x51A7BA4E11970001ull;
    Sig = MixRevisionU64(Sig, W);
    Sig = MixRevisionU64(Sig, H);
    Sig = MixRevisionU64(Sig, BakedRevision);
    Sig = MixRevisionFloat(Sig, Solar.ColorTemperatureKelvin);
    Sig = MixRevisionFloat(Sig, Solar.ManualRgbTint.R);
    Sig = MixRevisionFloat(Sig, Solar.ManualRgbTint.G);
    Sig = MixRevisionFloat(Sig, Solar.ManualRgbTint.B);
    Sig = MixRevisionU64(Sig, static_cast<uint64_t>(Solar.TintSource));
    Sig = MixRevisionFloat(Sig, Solar.SolarIntensityMultiplier);
    Sig = MixRevisionFloat(Sig, Solar.DirectGainMultiplier);

    const ColorRgba SunTint = ResolveSunDisplayColor(Solar);
    LightingBakeSurface.EnsureUpdated(Sig, W, H, [&](std::vector<uint8_t>& Rgba)
    {
        const float TintR = static_cast<float>(SunTint.Red)   / 255.0f;
        const float TintG = static_cast<float>(SunTint.Green) / 255.0f;
        const float TintB = static_cast<float>(SunTint.Blue)  / 255.0f;
        const float GainNorm = std::clamp((Solar.SolarIntensityMultiplier * Solar.DirectGainMultiplier) / 55.0f, 0.35f, 1.8f);

        for (uint32_t Py = 0u; Py < H; ++Py)
        {
            const float V       = static_cast<float>(Py) / static_cast<float>(std::max(1u, H - 1u));
            const bool  SkyBand = (V >= 0.50f);
            for (uint32_t Px = 0u; Px < W; ++Px)
            {
                const float U     = static_cast<float>(Px) / static_cast<float>(std::max(1u, W - 1u));
                const float ElDeg = -12.0f + U * 102.0f;
                float BeamR = 0.0f, BeamG = 0.0f, BeamB = 0.0f;
                if (ElDeg > 0.0f)
                {
                    const float ZenithDeg = 90.0f - ElDeg;
                    const float AirMass   = 1.0f / (std::cos(ZenithDeg * DegToRadF) + 0.50572f * std::pow(96.07995f - ZenithDeg, -1.6364f));
                    const float ClampedAm = std::clamp(AirMass, 1.0f, 38.0f);
                    BeamR = std::exp(-0.065f * ClampedAm) * TintR * GainNorm * 1.45f;
                    BeamG = std::exp(-0.145f * ClampedAm) * TintG * GainNorm * 1.40f;
                    BeamB = std::exp(-0.295f * ClampedAm) * TintB * GainNorm * 1.32f;
                }
                const float Twi  = std::clamp((ElDeg + 12.0f) / 18.0f, 0.0f, 1.0f);
                const float Day  = std::clamp(ElDeg / 55.0f, 0.0f, 1.0f);
                const float SkyR = (0.04f + 0.24f * Twi + 0.24f * Day) * (0.65f + 0.35f * TintR);
                const float SkyG = (0.05f + 0.24f * Twi + 0.44f * Day) * (0.65f + 0.35f * TintG);
                const float SkyB = (0.12f + 0.36f * Twi + 0.68f * Day);

                float OutR = SkyBand ? SkyR : BeamR;
                float OutG = SkyBand ? SkyG : BeamG;
                float OutB = SkyBand ? SkyB : BeamB;
                if (std::fabs(V - 0.50f) < (1.1f / static_cast<float>(H)))
                {
                    OutR *= 0.35f; OutG *= 0.35f; OutB *= 0.35f;
                }

                const auto Tone = [](float L) noexcept -> uint8_t
                {
                    const float Mapped = 1.0f - std::exp(-std::max(0.0f, L) * 1.55f);
                    return static_cast<uint8_t>(std::lround(std::pow(std::clamp(Mapped, 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f));
                };
                const std::size_t O = (static_cast<std::size_t>(Py) * W + Px) * 4u;
                Rgba[O + 0u] = Tone(OutR);
                Rgba[O + 1u] = Tone(OutG);
                Rgba[O + 2u] = Tone(OutB);
                Rgba[O + 3u] = 255u;
            }
        }
    });
}

void SolarInspector::UpdateDiskBakeSurface(
    const SolarCelestialConfiguration& Solar,
    uint32_t                           ResolutionIndex,
    uint64_t                           BakedRevision)
{
    static constexpr std::array<uint32_t, 4u> Sides = {{ 64u, 128u, 192u, 256u }};
    const uint32_t Side = Sides[std::min<uint32_t>(ResolutionIndex, 3u)];

    uint64_t Sig = 0x51A7D15CBA4E0002ull;
    Sig = MixRevisionU64(Sig, Side);
    Sig = MixRevisionU64(Sig, BakedRevision);
    Sig = MixRevisionFloat(Sig, Solar.AngularDiameterDegrees);
    Sig = MixRevisionFloat(Sig, Solar.SunGlareStrength);
    Sig = MixRevisionU64(Sig, static_cast<uint64_t>(Solar.AppearanceMode));
    Sig = MixRevisionFloat(Sig, Solar.ColorTemperatureKelvin);
    Sig = MixRevisionFloat(Sig, Solar.ManualRgbTint.R);
    Sig = MixRevisionFloat(Sig, Solar.ManualRgbTint.G);
    Sig = MixRevisionFloat(Sig, Solar.ManualRgbTint.B);
    Sig = MixRevisionU64(Sig, static_cast<uint64_t>(Solar.TintSource));

    const ColorRgba SunTint = ResolveSunDisplayColor(Solar);
    DiskBakeSurface.EnsureUpdated(Sig, Side, Side, [&](std::vector<uint8_t>& Rgba)
    {
        const float TR = static_cast<float>(SunTint.Red)   / 255.0f;
        const float TG = static_cast<float>(SunTint.Green) / 255.0f;
        const float TB = static_cast<float>(SunTint.Blue)  / 255.0f;

        // Exact HTML CheckBakedMaps / BakeShaders 192x192 Sun disk map: bright sky-scattered backdrop + glowing solar disc across -3°..+3°
        const float HalfWindowDeg = 3.0f;
        const float DiscRadiusDeg = std::clamp(Solar.AngularDiameterDegrees * 1.85f, 0.25f, 2.6f);
        const float GlareScale    = (Solar.AppearanceMode == SolarAppearanceMode::Muted)
            ? (0.55f + Solar.SunGlareStrength * 0.35f)
            : (0.85f + Solar.SunGlareStrength * 0.75f);

        for (uint32_t Py = 0u; Py < Side; ++Py)
        {
            const float V    = static_cast<float>(Py) / static_cast<float>(std::max(1u, Side - 1u));
            const float AngY = (V * 2.0f - 1.0f) * HalfWindowDeg;
            for (uint32_t Px = 0u; Px < Side; ++Px)
            {
                const float U       = static_cast<float>(Px) / static_cast<float>(std::max(1u, Side - 1u));
                const float AngX    = (U * 2.0f - 1.0f) * HalfWindowDeg;
                const float DistDeg = std::sqrt(AngX * AngX + AngY * AngY);

                // Bright sky-blue circumsolar background matching tab-5-baking-baked.png
                float R = 0.62f + 0.14f * V;
                float G = 0.67f + 0.14f * V;
                float B = 0.75f + 0.12f * V;

                if (DistDeg <= DiscRadiusDeg)
                {
                    R = 1.0f;
                    G = 1.0f;
                    B = 0.99f;
                }
                else
                {
                    const float EdgeDist = std::max(0.0f, DistDeg - DiscRadiusDeg);
                    const float Veil     = GlareScale * 0.28f * std::exp(-EdgeDist * 1.15f);
                    R = std::min(1.0f, R + Veil * TR);
                    G = std::min(1.0f, G + Veil * TG);
                    B = std::min(1.0f, B + Veil * TB);
                }

                const auto To8 = [](float C) noexcept -> uint8_t
                {
                    return static_cast<uint8_t>(std::lround(std::clamp(C, 0.0f, 1.0f) * 255.0f));
                };
                const std::size_t O = (static_cast<std::size_t>(Py) * Side + Px) * 4u;
                Rgba[O + 0u] = To8(R);
                Rgba[O + 1u] = To8(G);
                Rgba[O + 2u] = To8(B);
                Rgba[O + 3u] = 255u;
            }
        }
    });
}

float SolarInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, SolarInstanceData& Instance,
    const GeometricRaster::AtmosphericMediumConfiguration& ActiveMedium,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    (void)ActiveMedium;
    auto& Solar = Instance.Solar;

    // 1. 5-tab sliding PageCarousel strip ("Overview", "Temperature", "Sun disc", "Dynamic", "Baking")
    static constexpr std::array<const char*, 5u> Pages = {{ "Overview", "Temperature", "Sun disc", "Dynamic", "Baking" }};
    float Y = ConstructPageStrip(Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    // Solve live NOAA solar ephemeris once for the frame (reflects any shared-variable edits across all tabs)
    const auto  Ephemeris    = CelestialEphemerisSolver::SolveSolarEphemeris(Solar);
    const float DisplayAzDeg = Solar.ManualDirectionOverride ? Solar.ManualAzimuthDegrees   : Ephemeris.AzimuthDegrees;
    const float DisplayElDeg = Solar.ManualDirectionOverride ? Solar.ManualElevationDegrees : Ephemeris.ElevationDegrees;
    const float EffectiveK   = (Solar.TintSource == SolarTintSource::KelvinTemperature)
        ? Solar.ColorTemperatureKelvin
        : ApproximateKelvinFromTint(Solar.ManualRgbTint);

    // 3. Sliding PageCarousel viewport — renders outgoing + incoming pages simultaneously during 0.32s slide!
    return ConstructCarouselPages(
        Surface,
        LeftX,
        Y,
        InnerWidth,
        static_cast<uint32_t>(Pages.size()),
        Carousel,
        ActiveDragId,
        Input,
        OutPageSwitched,
        [&](uint32_t PageIdx, float PageX, const PaneInputReading& PageInput) -> float
        {
            float       PY    = Y;
            const float PadX  = std::clamp(InnerWidth * 0.0893f, 16.0f, InspectorMetrics::SectionPadX);
            const float BodyX = PageX + PadX;
            const float BodyW = std::max(100.0f, InnerWidth - PadX * 2.0f);

            // ========================================================================================================
            // TAB 0: OVERVIEW (SunReferenceCards + DirectionSliders + Sunlight intensity + Quick controls + Tags + Notes)
            // ========================================================================================================
            if (PageIdx == 0u)
            {
                const auto        DayFacts = ComputeSolarDayFacts(Solar);
                const char* const PhaseStr = SolarPhaseLabel(DisplayElDeg);

                // A. .sun-ref-status (2x #18191a 16px-radius tiles, h=78)
                {
                    const float Gap   = 8.0f;
                    const float TileW = (InnerWidth - Gap) * 0.5f;
                    const float TileH = 78.0f;
                    const Rectangle2D LeftTile  { PageX,               PY, TileW, TileH };
                    const Rectangle2D RightTile { PageX + TileW + Gap, PY, TileW, TileH };

                    for (const Rectangle2D& T : { LeftTile, RightTile })
                    {
                        Surface.FillRectangle(T, ColorRgba{ 24u, 25u, 26u, 255u }, 16.0f);
                        Surface.StrokeRectangle(T, ColorRgba{ 255u, 255u, 255u, 18u }, 16.0f, 1.0f);
                    }

                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { LeftTile.X + 14.0f, LeftTile.Y + 13.0f }, 10.0f,
                        ColorRgba{ 138u, 140u, 142u, 255u },
                        (DisplayElDeg < 0.0f) ? "Below horizon" : "Above horizon");

                    char AltNum[24]{};
                    std::snprintf(AltNum, sizeof(AltNum), "%.1f\xC2\xB0", DisplayElDeg);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Light, { LeftTile.X + 14.0f, LeftTile.Y + 34.0f }, 25.0f,
                        ColorRgba{ 234u, 234u, 232u, 255u }, AltNum);

                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { RightTile.X + 14.0f, RightTile.Y + 13.0f }, 10.0f,
                        ColorRgba{ 138u, 140u, 142u, 255u }, PhaseStr);

                    char AzNum[24]{};
                    std::snprintf(AzNum, sizeof(AzNum), "%.0f\xC2\xB0", DisplayAzDeg);
                    (void)ConstructMetricReadout(
                        Surface, RightTile.X + 14.0f, RightTile.Y + 33.0f,
                        AzNum, CompassFromAzimuth8(DisplayAzDeg), nullptr, 25.0f);

                    PY += TileH + 9.0f;
                }

                // B. .sun-ref-card (#18191a, 16px radius, 15px pad: "☼ Position" + "2 PROPS", Solar Orbit header, SunGizmo, Latitude)
                {
                    const float InnerPad = 15.0f;
                    const float InnerW   = InnerWidth - InnerPad * 2.0f;
                    const float GizmoH   = InnerW * (280.0f / 360.0f);
                    const float CardH    = 15.0f + 28.0f + 54.0f + GizmoH + 8.0f + 70.0f + 15.0f;
                    const Rectangle2D PosCard { PageX, PY, InnerWidth, CardH };
                    Surface.FillRectangle(PosCard, ColorRgba{ 24u, 25u, 26u, 255u }, 16.0f);
                    Surface.StrokeRectangle(PosCard, ColorRgba{ 255u, 255u, 255u, 18u }, 16.0f, 1.0f);

                    const float IX = PosCard.X + InnerPad;
                    float       IY = PosCard.Y + InnerPad;

                    // Header: "☼  Position" left + "2 PROPS" pill badge right
                    ConstructCardMarkGlyph(Surface, InspectorCardMark::Sun, { IX, IY + 1.0f }, 14.0f, InspectorMetrics::CardMarkGold);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Medium, { IX + 20.0f, IY + 1.5f }, 12.0f,
                        ColorRgba{ 228u, 228u, 228u, 255u }, "Position");

                    const char* PropsTxt = "2 PROPS";
                    const float PW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 8.5f, PropsTxt);
                    const Rectangle2D PropsPill { IX + InnerW - (PW + 14.0f), IY - 1.0f, PW + 14.0f, 19.0f };
                    Surface.StrokeRectangle(PropsPill, ColorRgba{ 255u, 255u, 255u, 22u }, 9.5f, 1.0f);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Medium, { PropsPill.X + 7.0f, PropsPill.Y + 4.5f }, 8.5f,
                        ColorRgba{ 124u, 126u, 128u, 255u }, PropsTxt);
                    IY += 28.0f;

                    // .sun-ref-position: left ("Solar Orbit" / "Drag the sun..." / "EL ... / AZ ...") + right ("15.50 h  283°")
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Medium, { IX, IY }, 11.0f,
                        ColorRgba{ 176u, 178u, 180u, 255u }, "Solar Orbit");
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { IX, IY + 15.0f }, 9.2f,
                        ColorRgba{ 124u, 126u, 128u, 255u }, "Drag the sun to steer its direction");

                    char ElAzSmall[48]{};
                    std::snprintf(ElAzSmall, sizeof(ElAzSmall), "EL %.1f\xC2\xB0", DisplayElDeg);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { IX, IY + 29.0f }, 9.2f,
                        ColorRgba{ 138u, 140u, 142u, 255u }, ElAzSmall);
                    std::snprintf(ElAzSmall, sizeof(ElAzSmall), "AZ %.0f\xC2\xB0", DisplayAzDeg);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { IX, IY + 41.0f }, 9.2f,
                        ColorRgba{ 138u, 140u, 142u, 255u }, ElAzSmall);

                    char RightStrong[48]{};
                    std::snprintf(RightStrong, sizeof(RightStrong), "%.2f h  %.0f\xC2\xB0", Solar.LocalHours, DisplayAzDeg);
                    const float RSW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 18.0f, RightStrong);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { IX + InnerW - RSW, IY + 1.0f }, 18.0f,
                        ColorRgba{ 232u, 232u, 230u, 255u }, RightStrong);
                    IY += 54.0f;

                    IY = ConstructSolarOrbitGizmo(
                        Surface, IX, IY, InnerW,
                        9100u, Solar, Instance.RealTime, DisplayAzDeg, DisplayElDeg,
                        ActiveDragId, PageInput, OutMutated);

                    (void)ConstructSunRefLatitudeSlider(
                        Surface, IX, IY + 8.0f, InnerW,
                        9101u, Solar.SiteLatitudeDegrees, ActiveDragId, PageInput, OutMutated);

                    PY = PosCard.Bottom() + 9.0f;
                }

                // C. .sun-ref-facts: unified 280x126 #18191a 16px-radius card divided into 3x2 grid by hairlines!
                {
                    char SunriseStr[16]{}, SunsetStr[16]{}, DaylightStr[24]{}, NoonAltStr[24]{}, AirMassStr[24]{};
                    FormatClockHHMM(DayFacts.SunriseHours, SunriseStr, sizeof(SunriseStr));
                    FormatClockHHMM(DayFacts.SunsetHours,  SunsetStr,  sizeof(SunsetStr));
                    std::snprintf(DaylightStr, sizeof(DaylightStr), "%.1f h", DayFacts.DaylightHours);
                    std::snprintf(NoonAltStr,  sizeof(NoonAltStr),  "%.1f\xC2\xB0", DayFacts.NoonAltDeg);

                    if (DisplayElDeg > 0.0f)
                    {
                        const float Am = 1.0f / (std::sin(DisplayElDeg * DegToRadF) + 0.50572f * std::pow(DisplayElDeg + 6.07995f, -1.6364f));
                        std::snprintf(AirMassStr, sizeof(AirMassStr), "%.2f", std::clamp(Am, 1.0f, 38.0f));
                    }
                    else
                    {
                        std::snprintf(AirMassStr, sizeof(AirMassStr), "\xE2\x80\x94");
                    }

                    struct FactItem { const char* Label; const char* Value; };
                    const std::array<FactItem, 6u> Items = {{
                        { "SUNRISE",   SunriseStr  },
                        { "SUNSET",    SunsetStr   },
                        { "DAYLIGHT",  DaylightStr },
                        { "NOON ALT.", NoonAltStr  },
                        { "PHASE",     PhaseStr    },
                        { "AIR MASS",  AirMassStr  },
                    }};

                    const float FactsH = 126.0f;
                    const Rectangle2D FactsBox { PageX, PY, InnerWidth, FactsH };
                    Surface.FillRectangle(FactsBox, ColorRgba{ 24u, 25u, 26u, 255u }, 16.0f);
                    Surface.StrokeRectangle(FactsBox, ColorRgba{ 255u, 255u, 255u, 18u }, 16.0f, 1.0f);

                    const float CellW = InnerWidth / 3.0f;
                    const float CellH = FactsH * 0.5f;
                    const ColorRgba Hairline { 255u, 255u, 255u, 12u };
                    Surface.StrokeLine({ FactsBox.X + CellW,        FactsBox.Y + 1.0f }, { FactsBox.X + CellW,        FactsBox.Bottom() - 1.0f }, Hairline, 1.0f);
                    Surface.StrokeLine({ FactsBox.X + CellW * 2.0f, FactsBox.Y + 1.0f }, { FactsBox.X + CellW * 2.0f, FactsBox.Bottom() - 1.0f }, Hairline, 1.0f);
                    Surface.StrokeLine({ FactsBox.X + 1.0f, FactsBox.Y + CellH }, { FactsBox.Right() - 1.0f, FactsBox.Y + CellH }, Hairline, 1.0f);

                    for (std::size_t I = 0u; I < Items.size(); ++I)
                    {
                        const float CX = FactsBox.X + static_cast<float>(I % 3u) * CellW + 12.0f;
                        const float CY = FactsBox.Y + static_cast<float>(I / 3u) * CellH + 12.0f;
                        WorkspaceAppearance::ConstructWeightedText(
                            Surface, FontWeightClass::Regular, { CX, CY }, 9.0f,
                            ColorRgba{ 133u, 133u, 133u, 255u }, Items[I].Label);
                        WorkspaceAppearance::ConstructTruncatedText(
                            Surface, FontWeightClass::Regular, { CX, CY + 17.0f }, CellW - 18.0f, 15.0f,
                            ColorRgba{ 228u, 228u, 228u, 255u }, Items[I].Value);
                    }
                    PY = FactsBox.Bottom() + 20.0f;
                }

                // D. Cardless .direction-sliders (inset 14px -> x=44, w=252 at 340px dock): Azimuth & Elevation ("deg")
                {
                    const float DirX = PageX + 14.0f;
                    const float DirW = std::max(120.0f, InnerWidth - 28.0f);
                    float AzVal = DisplayAzDeg;
                    float ElVal = DisplayElDeg;
                    bool AzChanged = false, ElChanged = false;

                    PY = ConstructScalarFieldRow(
                        Surface, DirX, PY, DirW, 9102u,
                        "Azimuth", "deg", "%.1f", 0.0f, 360.0f,
                        AzVal, ActiveDragId, PageInput, AzChanged);
                    PY = ConstructScalarFieldRow(
                        Surface, DirX, PY, DirW, 9103u,
                        "Elevation", "deg", "%.1f", -90.0f, 90.0f,
                        ElVal, ActiveDragId, PageInput, ElChanged);

                    if (AzChanged || ElChanged)
                    {
                        Solar.ManualAzimuthDegrees    = AzVal;
                        Solar.ManualElevationDegrees  = ElVal;
                        Solar.ManualDirectionOverride = true;
                        Solar.CycleAnimationEnabled   = false;
                        Instance.RealTime             = false;
                        OutMutated                    = true;
                    }
                    PY += 8.0f;
                }

                // E. "Sunlight intensity" card (#202020, Mark::Sun, 46px metric "22.0×", subtitle, interactive SunGraph("gain") + Intensity slider)
                {
                    const float CardTop = PY;
                    const float CardH   = 548.0f;
                    const Rectangle2D Card { PageX, CardTop, InnerWidth, CardH };
                    ConstructSectionSurface(Surface, Card, "Sunlight intensity", nullptr, InspectorMetrics::MutedInk, InspectorCardMark::Sun);

                    float CY = CardTop + 62.0f;
                    char GainNum[24]{};
                    std::snprintf(GainNum, sizeof(GainNum), "%.1f", Solar.SolarIntensityMultiplier);
                    CY = ConstructMetricReadout(Surface, BodyX, CY, GainNum, "\xC3\x97", "Sunlight intensity multiplier", 46.0f);

                    const float DirectScale = Solar.DirectGainMultiplier;
                    const std::array<InspectorLivePlotSeries, 1u> GainSeries = {{
                        InspectorLivePlotSeries{
                            "Combined gain",
                            ColorRgba{ 217u, 198u, 161u, 255u },
                            [DirectScale](float XVal) -> float { return XVal * DirectScale; },
                        },
                    }};
                    bool PlotChanged = false;
                    CY = ConstructLivePlot(
                        Surface, BodyX, CY, BodyW, 9104u,
                        0.0f, 60.0f, 0.0f, 300.0f,
                        GainSeries, Solar.SolarIntensityMultiplier,
                        "\xC3\x97 intensity", "\xC3\x97",
                        "Intensity \xC3\x97 Direct \xC2\xB7 relative authored gain, not measured lux.",
                        ActiveDragId, PageInput, PlotChanged);
                    if (PlotChanged) OutMutated = true;

                    bool IntChanged = false;
                    CY = ConstructScalarFieldRow(
                        Surface, BodyX, CY, BodyW, 9105u,
                        "Intensity", "\xC3\x97", "%.0f", 0.0f, 60.0f,
                        Solar.SolarIntensityMultiplier, ActiveDragId, PageInput, IntChanged);
                    if (IntChanged) OutMutated = true;

                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { BodyX, CY + 2.0f }, 9.5f,
                        ColorRgba{ 132u, 134u, 136u, 255u }, "0 \xC3\x97");
                    const float MaxW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.5f, "60 \xC3\x97");
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { BodyX + BodyW - MaxW, CY + 2.0f }, 9.5f,
                        ColorRgba{ 132u, 134u, 136u, 255u }, "60 \xC3\x97");

                    PY = Card.Bottom() + InspectorMetrics::SectionGap;
                }

                // F. .world-quick-presence 4-col Quick Controls: Enabled | Real time | Day cycle | Manual direction
                {
                    const std::array<InspectorQuickSwitchSpec, 4u> QuickSpecs = {{
                        { "Enabled",          InspectorSwitchSymbol::Eye,     Entry.VisibilityEnabled,       false },
                        { "Real time",        InspectorSwitchSymbol::Clock,   Instance.RealTime,             false },
                        { "Day cycle",        InspectorSwitchSymbol::Cycle,   Solar.CycleAnimationEnabled,   false },
                        { "Manual direction", InspectorSwitchSymbol::Compass, Solar.ManualDirectionOverride, false },
                    }};
                    int32_t ClickedQuick = -1;
                    PY = ConstructWorldPresenceQuickControls(Surface, PageX, PY, InnerWidth, QuickSpecs, PageInput, ClickedQuick);
                    if (ClickedQuick == 0)
                    {
                        Entry.VisibilityEnabled = !Entry.VisibilityEnabled;
                        Solar.SolarEnabled      = Entry.VisibilityEnabled;
                        OutMutated              = true;
                    }
                    else if (ClickedQuick == 1)
                    {
                        Instance.RealTime = !Instance.RealTime;
                        if (Instance.RealTime)
                        {
                            Solar.CycleAnimationEnabled   = false;
                            Solar.ManualDirectionOverride = false;
                        }
                        OutMutated = true;
                    }
                    else if (ClickedQuick == 2)
                    {
                        Solar.CycleAnimationEnabled = !Solar.CycleAnimationEnabled;
                        if (Solar.CycleAnimationEnabled)
                        {
                            Instance.RealTime             = false;
                            Solar.ManualDirectionOverride = false;
                        }
                        OutMutated = true;
                    }
                    else if (ClickedQuick == 3)
                    {
                        if (!Solar.ManualDirectionOverride)
                        {
                            Solar.ManualAzimuthDegrees    = Ephemeris.AzimuthDegrees;
                            Solar.ManualElevationDegrees  = Ephemeris.ElevationDegrees;
                            Solar.ManualDirectionOverride = true;
                            Solar.CycleAnimationEnabled   = false;
                            Instance.RealTime             = false;
                        }
                        else
                        {
                            Solar.ManualDirectionOverride = false;
                        }
                        OutMutated = true;
                    }
                    PY += 4.0f;
                }

                // G. Interactive Tags & Notes cards
                PY = ConstructInteractiveTagsCard(Surface, PageX, PY, InnerWidth, Instance.Tags, PageInput, OutMutated);
                PY = ConstructInteractiveNotesCard(Surface, PageX, PY, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return PY;
            }

            // ========================================================================================================
            // TAB 1: TEMPERATURE ("✨ Temperature", 6500K metric, Colour source select, Planck curve, Kelvin gradient slider, Sun Tint)
            // ========================================================================================================
            if (PageIdx == 1u)
            {
                const float CardTop = PY;
                const float CardH   = 770.0f;
                const Rectangle2D Card { PageX, CardTop, InnerWidth, CardH };
                ConstructSectionSurface(Surface, Card, "Temperature", nullptr, InspectorMetrics::MutedInk, InspectorCardMark::Sparkles);

                float CY = CardTop + 60.0f;
                char KelvinStr[24]{};
                std::snprintf(KelvinStr, sizeof(KelvinStr), "%.0f", EffectiveK);
                CY = ConstructMetricReadout(Surface, BodyX, CY, KelvinStr, "K", nullptr, 46.0f);

                static constexpr std::array<const char*, 2u> SourceOpts = {{ "RGB tint", "Blackbody (K)" }};
                uint32_t SrcIdx = (Solar.TintSource == SolarTintSource::KelvinTemperature) ? 1u : 0u;
                bool SrcChanged = false;
                CY = ConstructSelectFieldRow(Surface, BodyX, CY, BodyW, "Colour source", SourceOpts, SrcIdx, PageInput, SrcChanged);
                if (SrcChanged)
                {
                    Solar.TintSource = (SrcIdx == 1u)
                        ? SolarTintSource::KelvinTemperature
                        : SolarTintSource::RgbTint;
                    OutMutated = true;
                }

                // Compute peak visible Planck spectral radiance across 380..780 nm at EffectiveK (normalized 0..1)
                float PeakSpectral = 1.0e-12f;
                const auto RawPlanck = [EffectiveK](float Nm) noexcept -> float
                {
                    const float Lambda = std::clamp(Nm, 380.0f, 780.0f) * 1.0e-9f;
                    const float Expo   = std::clamp(1.4387769e-2f / (Lambda * std::max(500.0f, EffectiveK)), 0.05f, 80.0f);
                    return 1.0f / (std::pow(Lambda * 1.0e6f, 5.0f) * std::expm1(Expo));
                };
                for (int I = 0; I <= 40; ++I)
                {
                    PeakSpectral = std::max(PeakSpectral, RawPlanck(380.0f + 10.0f * static_cast<float>(I)));
                }
                const std::array<InspectorLivePlotSeries, 1u> PlanckSeries = {{
                    InspectorLivePlotSeries{
                        "Relative power",
                        ColorRgba{ 210u, 190u, 173u, 255u },
                        [RawPlanck, PeakSpectral](float Nm) -> float { return RawPlanck(Nm) / PeakSpectral; },
                    },
                }};
                bool ProbeChanged = false;
                CY = ConstructLivePlot(
                    Surface, BodyX, CY, BodyW, 9201u,
                    380.0f, 780.0f, 0.0f, 1.0f,
                    PlanckSeries, PlanckProbeNm,
                    "nm", "",
                    Solar.TintSource == SolarTintSource::KelvinTemperature
                        ? "Normalized Planck spectrum for the active Kelvin temperature."
                        : "Normalized Planck spectrum for the temperature draft. RGB tint mode does not use this blackbody spectrum.",
                    ActiveDragId, PageInput, ProbeChanged);
                (void)ProbeChanged;

                CY = ConstructSunTemperatureSlider(
                    Surface, BodyX, CY + 6.0f, BodyW, 9202u,
                    Solar, EffectiveK, ActiveDragId, PageInput, OutMutated);

                const bool TintDisabled = (Solar.TintSource == SolarTintSource::KelvinTemperature);
                (void)ConstructSunTintFieldRow(Surface, BodyX, CY + 6.0f, BodyW, Solar.ManualRgbTint, TintDisabled, PageInput, OutMutated);

                return Card.Bottom() + InspectorMetrics::SectionGap;
            }

            // ========================================================================================================
            // TAB 2: SUN DISC ("☼ Sun disc", 0.53° metric, borderless 126px .solar-disc preview, Angular Diameter, Appearance, Flare / glare)
            // ========================================================================================================
            if (PageIdx == 2u)
            {
                const float CardTop = PY;
                const float CardH   = 514.0f; // Exact tab-3-disc-metrics.json: h=513.9
                const Rectangle2D Card { PageX, CardTop, InnerWidth, CardH };
                ConstructSectionSurface(Surface, Card, "Sun disc", nullptr, InspectorMetrics::MutedInk, InspectorCardMark::Sun);

                float CY = CardTop + 60.0f;
                char DiamStr[24]{};
                std::snprintf(DiamStr, sizeof(DiamStr), "%.2f\xC2\xB0", Solar.AngularDiameterDegrees);
                CY = ConstructMetricReadout(Surface, BodyX, CY, DiamStr, "", nullptr, 46.0f);

                // Borderless glowing .solar-disc directly on the #202020 card surface (1:1 tab-3-disc-full.png!)
                const Rectangle2D DiscBox { BodyX, CY, BodyW, 126.0f };
                Surface.PushClip(DiscBox, true);
                {
                    const Point2D   C          = DiscBox.Center();
                    const ColorRgba SunCol     = ResolveSunDisplayColor(Solar);
                    const ColorRgba WarmDisc   {
                        SunCol.Red,
                        static_cast<uint8_t>(std::lround(static_cast<float>(SunCol.Green) * 0.91f)),
                        static_cast<uint8_t>(std::lround(static_cast<float>(SunCol.Blue)  * 0.72f)),
                        255u,
                    };
                    const float DiscDiamPx = std::min(120.0f, 20.0f + Solar.AngularDiameterDegrees * 30.0f);
                    const float DiscRadPx  = DiscDiamPx * 0.5f;
                    const float GlareAmt   = (Solar.AppearanceMode == SolarAppearanceMode::Muted)
                        ? (Solar.SunGlareStrength * 0.42f)
                        : (Solar.SunGlareStrength * 1.15f);

                    if (GlareAmt > 0.01f)
                    {
                        for (int Ring = 10; Ring >= 1; --Ring)
                        {
                            const float Frac = static_cast<float>(Ring) / 10.0f;
                            const float Rad  = DiscRadPx + (46.0f * GlareAmt) * Frac * Frac;
                            const uint8_t A  = static_cast<uint8_t>(std::clamp(std::lround(14.0f * GlareAmt * (1.0f - Frac * 0.75f)), 1l, 60l));
                            Surface.FillCircle(C, Rad, ColorRgba{ 255u, 218u, 148u, A });
                        }
                    }
                    Surface.FillCircle(C, DiscRadPx, WarmDisc);
                }
                Surface.PopClip();
                CY = DiscBox.Bottom() + 18.0f;

                bool DiamChanged = false;
                CY = ConstructScalarFieldRow(
                    Surface, BodyX, CY, BodyW, 9301u,
                    "Angular Diameter", "deg", "%.2f", 0.10f, 5.00f,
                    Solar.AngularDiameterDegrees, ActiveDragId, PageInput, DiamChanged);
                if (DiamChanged) OutMutated = true;

                static constexpr std::array<const char*, 2u> AppOpts = {{ "Muted disc", "Radiant glare veil" }};
                uint32_t AppIdx = (Solar.AppearanceMode == SolarAppearanceMode::Radiant) ? 1u : 0u;
                bool AppChanged = false;
                CY = ConstructSelectFieldRow(Surface, BodyX, CY, BodyW, "Appearance", AppOpts, AppIdx, PageInput, AppChanged);
                if (AppChanged)
                {
                    Solar.AppearanceMode = (AppIdx == 1u) ? SolarAppearanceMode::Radiant : SolarAppearanceMode::Muted;
                    OutMutated           = true;
                }

                bool GlareChanged = false;
                (void)ConstructScalarFieldRow(
                    Surface, BodyX, CY, BodyW, 9302u,
                    "Flare / glare", "\xC3\x97", "%.0f", 0.00f, 2.00f,
                    Solar.SunGlareStrength, ActiveDragId, PageInput, GlareChanged);
                if (GlareChanged) OutMutated = true;

                return Card.Bottom() + InspectorMetrics::SectionGap;
            }

            // ========================================================================================================
            // TAB 3: DYNAMIC (Card 1: Daylight cycle | Card 2: Dynamic settings | Card 3: Observer and date)
            // ========================================================================================================
            if (PageIdx == 3u)
            {
                // Card 1: Daylight cycle (HH:MM metric + live status caption + 24h altitude curve + Local Hours)
                {
                    const float CardTop = PY;
                    const float CardH   = 542.0f;
                    const Rectangle2D Card { PageX, CardTop, InnerWidth, CardH };
                    ConstructSectionSurface(Surface, Card, "Daylight cycle", nullptr, InspectorMetrics::MutedInk, InspectorCardMark::Sun);

                    float CY = CardTop + 60.0f;
                    char ClockBuf[16]{};
                    FormatClockHHMM(Solar.LocalHours, ClockBuf, sizeof(ClockBuf));
                    CY = ConstructMetricReadout(Surface, BodyX, CY, ClockBuf, "", nullptr, 46.0f);

                    CY = ConstructWrappedParagraph(
                        Surface, BodyX, CY - 4.0f, BodyW, 11.0f, 16.0f, InspectorMetrics::MutedInk,
                        Solar.CycleAnimationEnabled
                            ? "Day cycle running \xC2\xB7 Quick controls on the Overview stop it"
                            : "Day cycle stopped \xC2\xB7 Quick controls on the Overview start it");
                    CY += 10.0f;

                    const SolarCelestialConfiguration BaseProbe = Solar;
                    const std::array<InspectorLivePlotSeries, 1u> DaySeries = {{
                        InspectorLivePlotSeries{
                            "Elevation",
                            ColorRgba{ 222u, 204u, 170u, 255u },
                            [BaseProbe](float H) -> float
                            {
                                SolarCelestialConfiguration P = BaseProbe;
                                P.ManualDirectionOverride = false;
                                P.LocalHours              = std::clamp(H, 0.0f, 24.0f);
                                return CelestialEphemerisSolver::SolveSolarEphemeris(P).ElevationDegrees;
                            },
                        },
                    }};
                    bool DayPlotChanged = false;
                    CY = ConstructLivePlot(
                        Surface, BodyX, CY, BodyW, 9401u,
                        0.0f, 24.0f, -90.0f, 90.0f,
                        DaySeries, Solar.LocalHours,
                        "h", "\xC2\xB0",
                        "Drag to sample \xC2\xB7 arrow keys for precision",
                        ActiveDragId, PageInput, DayPlotChanged);
                    if (DayPlotChanged)
                    {
                        Solar.ManualDirectionOverride = false;
                        OutMutated                    = true;
                    }

                    bool HoursChanged = false;
                    (void)ConstructScalarFieldRow(
                        Surface, BodyX, CY, BodyW, 9402u,
                        "Local Hours", "h", "%.1f", 0.00f, 24.00f,
                        Solar.LocalHours, ActiveDragId, PageInput, HoursChanged);
                    if (HoursChanged)
                    {
                        Solar.ManualDirectionOverride = false;
                        OutMutated                    = true;
                    }

                    PY = Card.Bottom() + InspectorMetrics::SectionGap;
                }

                // Card 2: Dynamic settings (Mark::CelestialOrbit, Day duration <-> Speed select + Direct)
                {
                    const float CardTop = PY;
                    const float CardH   = 292.0f;
                    const Rectangle2D Card { PageX, CardTop, InnerWidth, CardH };
                    ConstructSectionSurface(Surface, Card, "Dynamic settings", nullptr, InspectorMetrics::MutedInk, InspectorCardMark::CelestialOrbit);

                    float CY = CardTop + 62.0f;
                    bool DurChanged = false;
                    CY = ConstructScalarFieldRow(
                        Surface, BodyX, CY, BodyW, 9403u,
                        "Day duration", "h", "%.0f", 0.01f, 168.00f,
                        Solar.DayDurationHours, ActiveDragId, PageInput, DurChanged);
                    if (DurChanged)
                    {
                        Solar.CycleSpeedPreset = static_cast<DayCycleSpeedPreset>(SpeedIndexFromDurationHours(Solar.DayDurationHours));
                        OutMutated             = true;
                    }

                    static constexpr std::array<const char*, 5u> SpeedOpts = {{
                        "x1", "x8", "x30", "x100", "Custom",
                    }};
                    uint32_t SpeedIdx = SpeedIndexFromDurationHours(Solar.DayDurationHours);
                    bool SpeedChanged = false;
                    CY = ConstructSelectFieldRow(Surface, BodyX, CY, BodyW, "Speed", SpeedOpts, SpeedIdx, PageInput, SpeedChanged);
                    if (SpeedChanged)
                    {
                        static constexpr std::array<float, 4u> PresetHours = {{ 24.0f, 3.0f, 24.0f / 30.0f, 24.0f / 100.0f }};
                        Solar.CycleSpeedPreset = static_cast<DayCycleSpeedPreset>(std::min<uint32_t>(SpeedIdx, 4u));
                        if (SpeedIdx < 4u)
                        {
                            Solar.DayDurationHours = PresetHours[SpeedIdx];
                        }
                        OutMutated = true;
                    }

                    bool DirectChanged = false;
                    (void)ConstructScalarFieldRow(
                        Surface, BodyX, CY, BodyW, 9404u,
                        "Direct", "\xC3\x97", "%.1f", 0.00f, 5.00f,
                        Solar.DirectGainMultiplier, ActiveDragId, PageInput, DirectChanged);
                    if (DirectChanged) OutMutated = true;

                    PY = Card.Bottom() + InspectorMetrics::SectionGap;
                }

                // Card 3: Observer and date (SunGraph("year") + Latitude/Longitude/Day/Month/Year/UTC + Declination & Equation of Time + NOAA note)
                {
                    const float CardTop = PY;
                    const float CardH   = 886.0f;
                    const Rectangle2D Card { PageX, CardTop, InnerWidth, CardH };
                    ConstructSectionSurface(Surface, Card, "Observer and date");

                    float CY = CardTop + 60.0f;

                    const SolarCelestialConfiguration BaseProbe = Solar;
                    const std::array<InspectorLivePlotSeries, 1u> YearSeries = {{
                        InspectorLivePlotSeries{
                            "Noon elevation",
                            ColorRgba{ 187u, 198u, 172u, 255u },
                            [BaseProbe](float DoyF) -> float
                            {
                                SolarCelestialConfiguration P = BaseProbe;
                                P.ManualDirectionOverride = false;
                                P.LocalHours              = 12.0f;
                                DayOfYearToMonthDay(static_cast<uint32_t>(std::lround(std::clamp(DoyF, 1.0f, 365.0f))), P.Month, P.DayOfMonth);
                                return CelestialEphemerisSolver::SolveSolarEphemeris(P).ElevationDegrees;
                            },
                        },
                    }};
                    float DayOfYearProbe = static_cast<float>(MonthDayToDayOfYear(Solar.Month, Solar.DayOfMonth));
                    bool YearPlotChanged = false;
                    CY = ConstructLivePlot(
                        Surface, BodyX, CY, BodyW, 9405u,
                        1.0f, 365.0f, -90.0f, 90.0f,
                        YearSeries, DayOfYearProbe,
                        "day", "\xC2\xB0",
                        "Drag to set the date \xC2\xB7 noon elevation through 2026 at this location. NOAA geometric model.",
                        ActiveDragId, PageInput, YearPlotChanged);
                    if (YearPlotChanged)
                    {
                        DayOfYearToMonthDay(static_cast<uint32_t>(std::lround(DayOfYearProbe)), Solar.Month, Solar.DayOfMonth);
                        OutMutated = true;
                    }

                    bool Changed = false;
                    CY = ConstructScalarFieldRow(Surface, BodyX, CY, BodyW, 9406u, "Latitude",  "deg", "%.2f", -90.0f,  90.0f,  Solar.SiteLatitudeDegrees,  ActiveDragId, PageInput, Changed);
                    if (Changed) { OutMutated = true; Changed = false; }
                    CY = ConstructScalarFieldRow(Surface, BodyX, CY, BodyW, 9407u, "Longitude", "deg", "%.2f", -180.0f, 180.0f, Solar.SiteLongitudeDegrees, ActiveDragId, PageInput, Changed);
                    if (Changed) { OutMutated = true; Changed = false; }

                    float DayF   = static_cast<float>(Solar.DayOfMonth);
                    float MonthF = static_cast<float>(Solar.Month);
                    float YearF  = static_cast<float>(Solar.Year);
                    CY = ConstructScalarFieldRow(Surface, BodyX, CY, BodyW, 9408u, "Day of Month", "", "%.0f", 1.0f,    31.0f,   DayF,   ActiveDragId, PageInput, Changed);
                    if (Changed) { Solar.DayOfMonth = static_cast<uint32_t>(std::lround(DayF));   OutMutated = true; Changed = false; }
                    CY = ConstructScalarFieldRow(Surface, BodyX, CY, BodyW, 9409u, "Month",        "", "%.0f", 1.0f,    12.0f,   MonthF, ActiveDragId, PageInput, Changed);
                    if (Changed) { Solar.Month      = static_cast<uint32_t>(std::lround(MonthF)); OutMutated = true; Changed = false; }
                    CY = ConstructScalarFieldRow(Surface, BodyX, CY, BodyW, 9410u, "Year",         "", "%.0f", 1900.0f, 2100.0f, YearF,  ActiveDragId, PageInput, Changed);
                    if (Changed) { Solar.Year       = static_cast<int32_t>(std::lround(YearF));   OutMutated = true; Changed = false; }

                    CY = ConstructScalarFieldRow(Surface, BodyX, CY, BodyW, 9411u, "UTC offset", "h", "%.0f", -12.0f, 14.0f, Solar.UtcOffsetHours, ActiveDragId, PageInput, Changed);
                    if (Changed) { OutMutated = true; }

                    char DeclBuf[32]{}, EotBuf[32]{};
                    std::snprintf(DeclBuf, sizeof(DeclBuf), "%.2f\xC2\xB0",  Ephemeris.DeclinationDegrees);
                    std::snprintf(EotBuf,  sizeof(EotBuf),  "%.2f min", Ephemeris.EquationOfTimeMinutes);
                    CY = ConstructReadonlyKeyValueRow(Surface, BodyX, CY + 4.0f, BodyW, "Declination",      DeclBuf);
                    CY = ConstructReadonlyKeyValueRow(Surface, BodyX, CY,        BodyW, "Equation of Time", EotBuf);

                    (void)ConstructWrappedParagraph(
                        Surface, BodyX, CY + 8.0f, BodyW, 10.5f, 15.5f, ColorRgba{ 138u, 140u, 143u, 255u },
                        "Solar position uses the native NOAA calculation.");

                    PY = Card.Bottom() + InspectorMetrics::SectionGap;
                }
                return PY;
            }

            // ========================================================================================================
            // TAB 4: BAKING ("BAKING" + "Engine bakes · the 3D viewport uses these" + Sun lighting bake + Sun disk bake)
            // ========================================================================================================
            {
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { PageX, PY + 1.0f }, 10.0f,
                    ColorRgba{ 153u, 153u, 153u, 255u }, "BAKING");
                const char* SubCap = "Engine bakes \xC2\xB7 the 3D viewport uses these";
                const float SCW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.0f, SubCap);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { PageX + InnerWidth - SCW, PY + 2.0f }, 9.0f,
                    ColorRgba{ 129u, 128u, 123u, 255u }, SubCap);
                PY += 34.0f;
            }

            static constexpr std::array<SunBakePresetOption, 4u> LightPresets = {{
                { "64 \xC3\x97 16",   "4 KB",    64u,  16u  },
                { "128 \xC3\x97 32",  "16 KB",   128u, 32u  },
                { "256 \xC3\x97 64",  "default", 256u, 64u  },
                { "512 \xC3\x97 128", "256 KB",  512u, 128u },
            }};
            static constexpr std::array<SunBakePresetOption, 4u> DiskPresets = {{
                { "64 \xC3\x97 64",   "16 KB",   64u,  64u  },
                { "128 \xC3\x97 128", "64 KB",   128u, 128u },
                { "192 \xC3\x97 192", "default", 192u, 192u },
                { "256 \xC3\x97 256", "256 KB",  256u, 256u },
            }};

            if (Instance.LightingBake.Baked)
            {
                UpdateLightingBakeSurface(Solar, Instance.LightingBake.ResolutionIndex, Instance.LightingBake.BakedRevision);
            }
            if (Instance.DiskBake.Baked)
            {
                UpdateDiskBakeSurface(Solar, Instance.DiskBake.ResolutionIndex, Instance.DiskBake.BakedRevision);
            }

            bool RefreshLighting = false;
            PY = ConstructSunBakedMapCard(
                Surface, PageX, PY, InnerWidth,
                "Sun lighting bake",
                "Sun lighting LUT",
                LightPresets,
                "RGBA8 sRGB \xC2\xB7 beam over fill",
                false,
                DisplayElDeg,
                Instance.LightingBake,
                LightingBakeSurface,
                PageInput,
                OutMutated,
                RefreshLighting);
            if (RefreshLighting)
            {
                UpdateLightingBakeSurface(Solar, Instance.LightingBake.ResolutionIndex, Instance.LightingBake.BakedRevision);
            }

            bool RefreshDisk = false;
            PY = ConstructSunBakedMapCard(
                Surface, PageX, PY, InnerWidth,
                "Sun disk bake",
                "Sun disk LUT",
                DiskPresets,
                "RGBA8 sRGB \xC2\xB7 angular sprite",
                true,
                DisplayElDeg,
                Instance.DiskBake,
                DiskBakeSurface,
                PageInput,
                OutMutated,
                RefreshDisk);
            if (RefreshDisk)
            {
                UpdateDiskBakeSurface(Solar, Instance.DiskBake.ResolutionIndex, Instance.DiskBake.BakedRevision);
            }

            return PY;
        });
}

} // namespace Frontier
