/*============================================================================================================================================
                                                   CENTERCONSOLEHMIENCODER.CPP
============================================================================================================================================*/
// 🧩 Modular implementation of Surface 3: Full-bleed Android 14 Material You Tablet OS & Interactive Application Suite

#include "Engine/Components/Instrumentation/CenterConsoleHmiEncoder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace Frontier::Components::Instrumentation
{

namespace
{

constexpr float PiConst = 3.14159265359f;

struct EditorialArticleMetadata
{
    const char* CategoryTag;
    const char* ReadTimeTag;
    const char* HeadlineText;
    const char* ShortListTitle;
    const char* SummaryLine0;
    const char* SummaryLine1;
    const char* SummaryLine2;
    const char* ExtendedLine0;
    const char* ExtendedLine1;
    const char* ExtendedLine2;
    uint32_t    BaseLikeCount;
};

constexpr std::array<EditorialArticleMetadata, 4u> kEditorialArticles {{
    {
        "Powertrain",
        "4 min read  |  Nov 30",
        "Inside the 800V Silicon-Carbide Twin Inverter",
        "800V Silicon-Carbide Inverter",
        "Dual-sided sintered silver cooling cuts switching losses by 38%",
        "under track load while enabling 350 kW peak DC fast charging.",
        "Torque vectoring updates every 1.2 ms across all four wheels.",
        "Hairpin copper stators and oil-immersed rotor sleeves sustain peak",
        "thermal output across twelve consecutive grand-prix laps without",
        "derating cabin climate capacity or regenerative braking.",
        248u
    },
    {
        "Aerodynamics",
        "5 min read  |  Nov 30",
        "Active Ground-Effect Diffuser & Venturi Tunnels",
        "Active Venturi Ground-Effect",
        "Underbody strakes pair with a twin-actuator wing to balance 420 kg",
        "of downforce without penalizing highway grand-touring efficiency.",
        "In cruise mode, motorized gill louvers seal flush in 180 ms.",
        "Under threshold braking above 140 km/h, the rear wing pitches to",
        "34 degrees as an airbrake that shifts aero balance four percent",
        "rearward to stabilize high-speed corner entry.",
        319u
    },
    {
        "Acoustics",
        "3 min read  |  Nov 29",
        "Spatial 24-Channel Beryllium Cabin Soundstage",
        "24-Channel Beryllium Audio",
        "Headrest near-field transducers isolate navigation prompts solely",
        "to the driver seat while passengers enjoy 24-bit studio masters.",
        "Road accelerometers cancel tyre cavity noise by 18 dB on tarmac.",
        "Wavefront synthesis reconstructs concert hall reflections matched",
        "to the exact seating recline angle chosen in Car Settings.",
        "Zero phase smear is maintained across all cabin seats.",
        194u
    },
    {
        "Graphics",
        "6 min read  |  Nov 28",
        "Zero-Readback GPU Slang Cockpit Rendering",
        "GPU Slang Cockpit Renderer",
        "Every dial, Material surface, Bezier route, and TrueType glyph draws",
        "from a compact 96-byte instanced SDF stream in under 20 microseconds.",
        "Analytic anti-aliasing keeps typography sharp at any viewing angle.",
        "All four cockpit displays share one unified C++20 and Slang pipeline,",
        "eliminating off-screen texture bloat while keeping instant touch",
        "response across 3D cockpit and HiDPI tablet views.",
        412u
    },
}};

struct MarketPackageListing
{
    const char*          TitleText;
    const char*          DeveloperText;
    const char*          RatingSizeText;
    uint8_t              CategoryGroup; // 1 = Driving, 2 = Media
    ApplicationIconMotif IconMotif;
};

constexpr std::array<MarketPackageListing, 6u> kMarketPackages {{
    { "Track Chrono Pro",     "Frontier Motorsport",  "4.9     |  48 MB",  1u, ApplicationIconMotif::ChronoGauge },
    { "Tidal Lossless HiFi",  "TIDAL Audio",          "4.8     |  64 MB",  2u, ApplicationIconMotif::HeadphoneAudio },
    { "Alpine Weather Radar", "MeteoSwiss Labs",      "4.7     |  39 MB",  1u, ApplicationIconMotif::WeatherSunCloud },
    { "Cinema Lounge HDR",    "Dolby Cabin Media",    "4.9     |  92 MB",  2u, ApplicationIconMotif::VideoCinema },
    { "PlugShare Route EV",   "Recargo Network",      "4.8     |  51 MB",  1u, ApplicationIconMotif::ChargingBolt },
    { "V2X Hazard Shield",    "Autotalks Safety",     "4.9     |  34 MB",  1u, ApplicationIconMotif::RadarShield },
}};

uint32_t AdvanceLinearCongruentialSeed(uint32_t Seed) noexcept
{
    return Seed * 1664525u + 1013904223u;
}

void AppendRowSettingContainer(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    float                              CenterX,
    float                              CenterY,
    float                              WidthPx,
    float                              HeightPx,
    std::string_view                   TitleText,
    std::string_view                   SubtitleText)
{
    SurfaceContainerDescriptor Row {};
    Row.CenterX        = CenterX;
    Row.CenterY        = CenterY;
    Row.WidthPx        = WidthPx;
    Row.HeightPx       = HeightPx;
    Row.CornerRadiusPx = 20.0f;
    Row.PrimaryTint    = { 0.102f, 0.122f, 0.168f, 0.96f };
    Row.SecondaryTint  = { 0.088f, 0.106f, 0.148f, 0.98f };
    Row.ElevatedShadow = false;
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, Row);

    const float LeftTextX = CenterX - 0.5f * WidthPx + 22.0f;
    if (SubtitleText.empty())
    {
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, TitleText,
            LeftTextX, CenterY, 14.5f, { 0.94f, 0.96f, 1.00f, 1.0f }, TextHorizontalAlign::Left, 0.2f);
    }
    else
    {
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, TitleText,
            LeftTextX, CenterY - 9.0f, 14.5f, { 0.94f, 0.96f, 1.00f, 1.0f }, TextHorizontalAlign::Left, 0.2f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, SubtitleText,
            LeftTextX, CenterY + 11.0f, 12.0f, { 0.62f, 0.69f, 0.80f, 0.92f }, TextHorizontalAlign::Left, 0.2f);
    }
}

} // namespace

void CenterConsoleHmiEncoder::Initialize() noexcept
{
    PageSlideMotion_    = {};
    ArcadeLaneMotion_   = {};
    ArcadeLaneMotion_.Position = 1.0f;
    ArcadeLaneMotion_.Seeded   = true;
    HitRegions_.clear();
    SampleAccumSeconds_ = 0.0;
    RingSamples_.fill(0.5f);
    WaveformTexelsRgba8_.assign(WaveformSampleCount * WaveformChannelCount * 4u, 128u);
}

void CenterConsoleHmiEncoder::AdvanceWaveformSamples(const VehicleInstrumentReading& Reading) noexcept
{
    SampleAccumSeconds_ += static_cast<double>(std::max(0.0f, Reading.DeltaSeconds));
    if (SampleAccumSeconds_ < (1.0 / 30.0))
    {
        return;
    }
    SampleAccumSeconds_ = 0.0;

    for (uint32_t Row = 0u; Row < WaveformChannelCount; ++Row)
    {
        for (uint32_t Col = 0u; Col + 1u < WaveformSampleCount; ++Col)
        {
            RingSamples_[Row * WaveformSampleCount + Col] = RingSamples_[Row * WaveformSampleCount + Col + 1u];
        }
    }

    const float Rpm01   = std::clamp(Reading.EngineRpm / std::max(1000.0f, Reading.MaximumRpm), 0.0f, 1.0f);
    const float Speed01 = std::clamp(Reading.SpeedKph / 280.0f, 0.0f, 1.0f);
    const float LatG01  = std::clamp(0.5f + 0.35f * Reading.LateralG, 0.05f, 0.95f);
    const float Thr01   = std::clamp(Reading.Throttle01, 0.0f, 1.0f);

    const uint32_t LastCol = WaveformSampleCount - 1u;
    RingSamples_[0u * WaveformSampleCount + LastCol] = std::clamp(0.12f + 0.80f * Rpm01, 0.04f, 0.96f);
    RingSamples_[1u * WaveformSampleCount + LastCol] = std::clamp(0.10f + 0.82f * Speed01, 0.04f, 0.96f);
    RingSamples_[2u * WaveformSampleCount + LastCol] = LatG01;
    RingSamples_[3u * WaveformSampleCount + LastCol] = std::clamp(0.10f + 0.82f * Thr01, 0.04f, 0.96f);

    if (WaveformTexelsRgba8_.size() != WaveformSampleCount * WaveformChannelCount * 4u)
    {
        WaveformTexelsRgba8_.assign(WaveformSampleCount * WaveformChannelCount * 4u, 128u);
    }

    for (uint32_t Row = 0u; Row < WaveformChannelCount; ++Row)
    {
        for (uint32_t Col = 0u; Col < WaveformSampleCount; ++Col)
        {
            const uint8_t ByteSample = static_cast<uint8_t>(
                std::lround(std::clamp(RingSamples_[Row * WaveformSampleCount + Col], 0.0f, 1.0f) * 255.0f));
            const size_t Base = static_cast<size_t>((Row * WaveformSampleCount + Col) * 4u);
            WaveformTexelsRgba8_[Base + 0u] = ByteSample;
            WaveformTexelsRgba8_[Base + 1u] = ByteSample;
            WaveformTexelsRgba8_[Base + 2u] = ByteSample;
            WaveformTexelsRgba8_[Base + 3u] = 255u;
        }
    }
}

void CenterConsoleHmiEncoder::AdvanceApplicationTimeline(
    float                        DeltaSeconds,
    HmiInteractiveConfiguration& InOutConfiguration) noexcept
{
    const float Dt = std::clamp(DeltaSeconds, 0.0f, 0.10f);

    if (InOutConfiguration.TouchPulse01 > 0.0f)
    {
        InOutConfiguration.TouchPulse01 = std::max(0.0f, InOutConfiguration.TouchPulse01 - Dt * 3.2f);
    }

    // Live Play Store package download progression
    if (InOutConfiguration.MarketDownloadingSlot >= 0 && InOutConfiguration.MarketDownloadingSlot < 6)
    {
        InOutConfiguration.MarketDownloadProgress01 += Dt * 0.95f;
        const uint8_t Bit = static_cast<uint8_t>(1u << static_cast<uint8_t>(InOutConfiguration.MarketDownloadingSlot));
        if (InOutConfiguration.MarketDownloadProgress01 >= 1.0f)
        {
            InOutConfiguration.MarketInstalledMask     |= Bit;
            InOutConfiguration.MarketDownloadingSlot    = -1;
            InOutConfiguration.MarketDownloadProgress01 = 0.0f;
        }
    }

    if (InOutConfiguration.MessengerVoiceCallActive || InOutConfiguration.MessengerVideoCallActive)
    {
        InOutConfiguration.MessengerCallTimerSec += Dt;
    }

    // Live Pneumatic Air Suspension Heave & Active Bounce Demonstration
    {
        const float TargetLiftM = (InOutConfiguration.RideHeightMillimeters / 45.0f) * 0.21f;
        float GoalHeaveM = TargetLiftM;
        if (InOutConfiguration.SuspensionBounceDemoActive)
        {
            InOutConfiguration.SuspensionBouncePhaseRad += Dt * 3.8f;
            if (InOutConfiguration.SuspensionBouncePhaseRad > 62.831853f)
            {
                InOutConfiguration.SuspensionBouncePhaseRad -= 62.831853f;
            }
            const float Ph = InOutConfiguration.SuspensionBouncePhaseRad;
            GoalHeaveM += 0.145f * std::sin(Ph) + 0.032f * std::sin(Ph * 2.0f);
            InOutConfiguration.SuspensionPitchRad = 0.028f * std::cos(Ph);
        }
        else
        {
            const float Diff = GoalHeaveM - InOutConfiguration.SuspensionHeaveMeters;
            InOutConfiguration.SuspensionPitchRad = std::clamp(Diff * 0.22f, -0.045f, 0.045f);
        }
        const float Blend = std::min(1.0f, Dt * 7.5f);
        InOutConfiguration.SuspensionHeaveMeters += (GoalHeaveM - InOutConfiguration.SuspensionHeaveMeters) * Blend;
    }

    // Android 14 OS Lifecycle, Expanding-Circle Paint Wave & X-Ray Sensor Scanline
    if (InOutConfiguration.LifecyclePhase == OsLifecyclePhase::Boot)
    {
        InOutConfiguration.BootProgress01 = std::min(1.0f, InOutConfiguration.BootProgress01 + Dt * 0.42f);
        if (InOutConfiguration.BootProgress01 >= 1.0f)
        {
            InOutConfiguration.LifecyclePhase = OsLifecyclePhase::LockScreen;
        }
    }

    const float ShadeTarget = InOutConfiguration.ControlShadeOpen ? 1.0f : 0.0f;
    InOutConfiguration.ControlShadeSlide01 += (ShadeTarget - InOutConfiguration.ControlShadeSlide01) * std::min(1.0f, Dt * 14.0f);

    if (InOutConfiguration.PaintWaveActive)
    {
        InOutConfiguration.PaintWaveRadiusMeters += Dt * 6.4f;
        if (InOutConfiguration.PaintWaveRadiusMeters >= 7.8f)
        {
            InOutConfiguration.PaintWaveActive          = false;
            InOutConfiguration.PreviousPaintFinishIndex = InOutConfiguration.PaintFinishIndex;
        }
    }

    if (InOutConfiguration.SensorXrayActive)
    {
        InOutConfiguration.SensorScanlineX += Dt * 2.15f;
        if (InOutConfiguration.SensorScanlineX > 2.65f)
        {
            InOutConfiguration.SensorScanlineX = -2.65f;
        }
    }

    // Live 60-FPS 3-Game 3D ControlVehicle Motorsport Arcade Suite
    if (InOutConfiguration.ActivePage == HmiPageCategory::ArcadeRacerApp && !InOutConfiguration.ArcadeRoundOver)
    {
        if (InOutConfiguration.ArcadeBoostRemainingSec > 0.0f)
        {
            InOutConfiguration.ArcadeBoostRemainingSec = std::max(0.0f, InOutConfiguration.ArcadeBoostRemainingSec - Dt);
        }
        if (InOutConfiguration.ArcadeHitCooldownSec > 0.0f)
        {
            InOutConfiguration.ArcadeHitCooldownSec = std::max(0.0f, InOutConfiguration.ArcadeHitCooldownSec - Dt);
        }
        if (InOutConfiguration.ArcadeNearMissFlashSec > 0.0f)
        {
            InOutConfiguration.ArcadeNearMissFlashSec = std::max(0.0f, InOutConfiguration.ArcadeNearMissFlashSec - Dt);
        }
        if (InOutConfiguration.ArcadeComboTimerSec > 0.0f)
        {
            InOutConfiguration.ArcadeComboTimerSec = std::max(0.0f, InOutConfiguration.ArcadeComboTimerSec - Dt);
            if (InOutConfiguration.ArcadeComboTimerSec <= 0.0f)
            {
                InOutConfiguration.ArcadeComboMultiplier = 1u;
            }
        }

        if (InOutConfiguration.ArcadeSelectedGame == ArcadeGameSelection::HighwayOutrun)
        {
            const float TargetY  = -(static_cast<float>(InOutConfiguration.ArcadePlayerLane) - 1.0f) * 3.35f;
            InOutConfiguration.ArcadeLateralMeters += (TargetY - InOutConfiguration.ArcadeLateralMeters) * std::min(1.0f, Dt * 14.0f);

            const float SpeedMul = (InOutConfiguration.ArcadeBoostRemainingSec > 0.0f) ? 1.85f : 1.0f;
            const uint32_t Combo = std::max<uint32_t>(1u, InOutConfiguration.ArcadeComboMultiplier);
            InOutConfiguration.ArcadeRoadScroll01 = std::fmod(InOutConfiguration.ArcadeRoadScroll01 + Dt * 2.1f * SpeedMul, 1.0f);
            InOutConfiguration.ArcadeScorePoints += static_cast<uint32_t>(std::max(1.0f, std::round(Dt * 90.0f * SpeedMul * static_cast<float>(Combo))));
            InOutConfiguration.ArcadeBestPoints   = std::max(InOutConfiguration.ArcadeBestPoints, InOutConfiguration.ArcadeScorePoints);

            // Bonus Nitro Crystal
            InOutConfiguration.ArcadeBonusOrbProgress01 += Dt * 0.52f * SpeedMul;
            if (InOutConfiguration.ArcadeBonusOrbProgress01 >= 0.84f && InOutConfiguration.ArcadeBonusOrbProgress01 <= 0.96f)
            {
                if (static_cast<int8_t>(InOutConfiguration.ArcadeBonusOrbLane) == InOutConfiguration.ArcadePlayerLane)
                {
                    InOutConfiguration.ArcadeScorePoints        += 200u * Combo;
                    InOutConfiguration.ArcadeBoostRemainingSec   = std::min(3.0f, InOutConfiguration.ArcadeBoostRemainingSec + 1.4f);
                    InOutConfiguration.ArcadeBestPoints          = std::max(InOutConfiguration.ArcadeBestPoints, InOutConfiguration.ArcadeScorePoints);
                    InOutConfiguration.ArcadeBonusOrbProgress01  = 1.15f;
                }
            }
            if (InOutConfiguration.ArcadeBonusOrbProgress01 > 1.06f)
            {
                InOutConfiguration.ArcadeBonusOrbProgress01 = 0.0f;
                InOutConfiguration.ArcadeSpawnSeed          = AdvanceLinearCongruentialSeed(InOutConfiguration.ArcadeSpawnSeed);
                InOutConfiguration.ArcadeBonusOrbLane       = static_cast<uint8_t>((InOutConfiguration.ArcadeSpawnSeed >> 16u) % 3u);
            }

            // Traffic Rivals + Near-Miss Slipstream Detection
            for (size_t Idx = 0u; Idx < 3u; ++Idx)
            {
                const float PrevProg = InOutConfiguration.ArcadeTrafficProgress01[Idx];
                const float LaneRate = (0.46f + 0.07f * static_cast<float>(Idx)) * SpeedMul;
                InOutConfiguration.ArcadeTrafficProgress01[Idx] += Dt * LaneRate;
                const float Prog = InOutConfiguration.ArcadeTrafficProgress01[Idx];

                if (Prog >= 0.82f && Prog <= 0.95f && InOutConfiguration.ArcadeHitCooldownSec <= 0.0f)
                {
                    const int LaneDiff = std::abs(static_cast<int>(InOutConfiguration.ArcadeTrafficLane[Idx]) - static_cast<int>(InOutConfiguration.ArcadePlayerLane));
                    if (LaneDiff == 0)
                    {
                        if (InOutConfiguration.ArcadeBoostRemainingSec > 0.0f)
                        {
                            InOutConfiguration.ArcadeScorePoints += 180u * Combo;
                            InOutConfiguration.ArcadeTrafficProgress01[Idx] = 1.15f;
                        }
                        else
                        {
                            InOutConfiguration.ArcadeHitCooldownSec  = 0.85f;
                            InOutConfiguration.ArcadeComboMultiplier = 1u;
                            if (InOutConfiguration.ArcadeShieldCount > 0u) --InOutConfiguration.ArcadeShieldCount;
                            if (InOutConfiguration.ArcadeShieldCount == 0u) InOutConfiguration.ArcadeRoundOver = true;
                        }
                    }
                    else if (LaneDiff == 1 && PrevProg < 0.88f && Prog >= 0.88f)
                    {
                        // Near-Miss Slipstream!
                        InOutConfiguration.ArcadeComboMultiplier  = std::min<uint8_t>(8u, static_cast<uint8_t>(InOutConfiguration.ArcadeComboMultiplier + 1u));
                        InOutConfiguration.ArcadeComboTimerSec    = 3.8f;
                        InOutConfiguration.ArcadeNearMissFlashSec = 0.75f;
                        InOutConfiguration.ArcadeScorePoints     += 250u * InOutConfiguration.ArcadeComboMultiplier;
                        InOutConfiguration.ArcadeBestPoints       = std::max(InOutConfiguration.ArcadeBestPoints, InOutConfiguration.ArcadeScorePoints);
                    }
                }

                if (InOutConfiguration.ArcadeTrafficProgress01[Idx] > 1.08f)
                {
                    InOutConfiguration.ArcadeTrafficProgress01[Idx] = 0.0f;
                    InOutConfiguration.ArcadeSpawnSeed              = AdvanceLinearCongruentialSeed(InOutConfiguration.ArcadeSpawnSeed);
                    InOutConfiguration.ArcadeTrafficLane[Idx]       = static_cast<uint8_t>((InOutConfiguration.ArcadeSpawnSeed >> 12u) % 3u);
                }
            }
        }
        else if (InOutConfiguration.ArcadeSelectedGame == ArcadeGameSelection::TougeDriftArena)
        {
            // Real 2D Slip-Angle Touge Drift Gymkhana around 4 Apex Clipping Zones!
            InOutConfiguration.ArcadeRoadScroll01 = std::fmod(InOutConfiguration.ArcadeRoadScroll01 + Dt * 1.4f, 1.0f);
            const float CurRadius = std::max(3.5f, std::hypot(InOutConfiguration.ArcadeDriftPosX, InOutConfiguration.ArcadeDriftPosY));
            const float CurTheta  = std::atan2(InOutConfiguration.ArcadeDriftPosY, InOutConfiguration.ArcadeDriftPosX);
            const float SteerCmd  = static_cast<float>(InOutConfiguration.ArcadePlayerLane - 1); // -1=Tighten Inward, 0=Hold Drift, +1=Swing Wide
            const float TargetR   = std::clamp(10.6f + SteerCmd * 2.8f, 6.8f, 14.2f);
            const float NextR     = CurRadius + (TargetR - CurRadius) * std::min(1.0f, Dt * 4.5f);
            const float Omega     = (InOutConfiguration.ArcadeBoostRemainingSec > 0.0f) ? 1.48f : 1.08f;
            const float NextTheta = CurTheta + Dt * Omega;

            const float NextX = NextR * std::cos(NextTheta);
            const float NextY = NextR * std::sin(NextTheta);
            InOutConfiguration.ArcadeDriftVelX = (NextX - InOutConfiguration.ArcadeDriftPosX) / std::max(Dt, 1.0e-3f);
            InOutConfiguration.ArcadeDriftVelY = (NextY - InOutConfiguration.ArcadeDriftPosY) / std::max(Dt, 1.0e-3f);
            InOutConfiguration.ArcadeDriftPosX = NextX;
            InOutConfiguration.ArcadeDriftPosY = NextY;

            const float VelHeading = std::atan2(InOutConfiguration.ArcadeDriftVelY, InOutConfiguration.ArcadeDriftVelX);
            const float SlipKick   = ((InOutConfiguration.ArcadeBoostRemainingSec > 0.0f) ? 0.72f : 0.48f) - SteerCmd * 0.16f;
            InOutConfiguration.ArcadeDriftHeadingRad = VelHeading + SlipKick;
            InOutConfiguration.ArcadeDriftSlipDeg    = std::fabs(SlipKick) * (180.0f / PiConst);

            // Continuous drift angle score + Apex Clipping Zone hits (zones at 0, 90, 180, 270 deg)
            const uint32_t Combo = std::max<uint32_t>(1u, InOutConfiguration.ArcadeComboMultiplier);
            if (InOutConfiguration.ArcadeDriftSlipDeg > 14.0f)
            {
                InOutConfiguration.ArcadeScorePoints += static_cast<uint32_t>(std::max(1.0f, std::round(Dt * InOutConfiguration.ArcadeDriftSlipDeg * 3.4f * static_cast<float>(Combo))));
            }
            const float ZoneAng = static_cast<float>(InOutConfiguration.ArcadeDriftTargetZone % 4u) * (0.5f * PiConst);
            const float ZoneX   = 10.6f * std::cos(ZoneAng);
            const float ZoneY   = 10.6f * std::sin(ZoneAng);
            if (std::hypot(NextX - ZoneX, NextY - ZoneY) < 3.4f)
            {
                InOutConfiguration.ArcadeDriftTargetZone  = static_cast<uint8_t>((InOutConfiguration.ArcadeDriftTargetZone + 1u) % 4u);
                InOutConfiguration.ArcadeComboMultiplier  = std::min<uint8_t>(8u, static_cast<uint8_t>(InOutConfiguration.ArcadeComboMultiplier + 1u));
                InOutConfiguration.ArcadeComboTimerSec    = 4.5f;
                InOutConfiguration.ArcadeNearMissFlashSec = 0.80f;
                InOutConfiguration.ArcadeScorePoints     += 350u * InOutConfiguration.ArcadeComboMultiplier;
            }
            InOutConfiguration.ArcadeBestPoints = std::max(InOutConfiguration.ArcadeBestPoints, InOutConfiguration.ArcadeScorePoints);
        }
        else
        {
            // Game 2: Parktronic Slalom & Precision Bay Challenge (Ultrasonic Proximity Radar!)
            const float GearSign   = InOutConfiguration.ArcadeSlalomReverseGear ? -1.0f : 1.0f;
            const float TargetSpd  = GearSign * ((InOutConfiguration.ArcadeBoostRemainingSec > 0.0f) ? 8.2f : 5.4f);
            InOutConfiguration.ArcadeSlalomSpeedMps += (TargetSpd - InOutConfiguration.ArcadeSlalomSpeedMps) * std::min(1.0f, Dt * 6.0f);

            const float SteerNorm  = -static_cast<float>(InOutConfiguration.ArcadePlayerLane - 1); // Left=+1, Center=0, Right=-1
            InOutConfiguration.ArcadeSlalomHeadingRad += SteerNorm * (InOutConfiguration.ArcadeSlalomSpeedMps * 0.14f) * Dt;
            InOutConfiguration.ArcadeSlalomPosX       += std::cos(InOutConfiguration.ArcadeSlalomHeadingRad) * InOutConfiguration.ArcadeSlalomSpeedMps * Dt;
            InOutConfiguration.ArcadeSlalomPosY       += std::sin(InOutConfiguration.ArcadeSlalomHeadingRad) * InOutConfiguration.ArcadeSlalomSpeedMps * Dt;
            InOutConfiguration.ArcadeSlalomPosY        = std::clamp(InOutConfiguration.ArcadeSlalomPosY, -6.2f, 6.2f);
            InOutConfiguration.ArcadeRoadScroll01      = std::fmod(InOutConfiguration.ArcadeRoadScroll01 + Dt * 0.9f, 1.0f);

            // Evaluate live ultrasonic front & rear proximity to slalom pylons
            const float StageShift = static_cast<float>(InOutConfiguration.ArcadeSlalomStageIndex % 3u) * 0.85f;
            const std::array<std::pair<float, float>, 3u> Pylons {{
                { -5.0f,  2.1f - StageShift },
                {  1.2f, -2.2f + StageShift },
                {  7.2f,  1.9f - StageShift * 0.5f },
            }};
            const float Ch = std::cos(InOutConfiguration.ArcadeSlalomHeadingRad);
            const float Sh = std::sin(InOutConfiguration.ArcadeSlalomHeadingRad);
            const float Fx = InOutConfiguration.ArcadeSlalomPosX + Ch * 2.8f;
            const float Fy = InOutConfiguration.ArcadeSlalomPosY + Sh * 2.8f;
            const float Rx = InOutConfiguration.ArcadeSlalomPosX - Ch * 2.8f;
            const float Ry = InOutConfiguration.ArcadeSlalomPosY - Sh * 2.8f;

            float MinFront = 12.0f;
            float MinRear  = 12.0f;
            for (const auto& Pyl : Pylons)
            {
                const float Df = std::hypot(Fx - Pyl.first, Fy - Pyl.second);
                const float Dr = std::hypot(Rx - Pyl.first, Ry - Pyl.second);
                MinFront = std::min(MinFront, Df);
                MinRear  = std::min(MinRear,  Dr);
                if (std::min(Df, Dr) < 1.35f && InOutConfiguration.ArcadeHitCooldownSec <= 0.0f)
                {
                    InOutConfiguration.ArcadeHitCooldownSec  = 0.95f;
                    InOutConfiguration.ArcadeComboMultiplier = 1u;
                    if (InOutConfiguration.ArcadeShieldCount > 0u) --InOutConfiguration.ArcadeShieldCount;
                    if (InOutConfiguration.ArcadeShieldCount == 0u) InOutConfiguration.ArcadeRoundOver = true;
                }
            }
            InOutConfiguration.ArcadeSlalomFrontProx01 = std::clamp(1.0f - (MinFront - 1.4f) / 6.5f, 0.08f, 1.0f);
            InOutConfiguration.ArcadeSlalomRearProx01  = std::clamp(1.0f - (MinRear  - 1.4f) / 6.5f, 0.08f, 1.0f);

            // Check Target Bay Arrival at (12.8, 0.0)
            if (std::hypot(InOutConfiguration.ArcadeSlalomPosX - 12.8f, InOutConfiguration.ArcadeSlalomPosY) < 2.8f)
            {
                InOutConfiguration.ArcadeComboMultiplier  = std::min<uint8_t>(8u, static_cast<uint8_t>(InOutConfiguration.ArcadeComboMultiplier + 1u));
                InOutConfiguration.ArcadeComboTimerSec    = 6.0f;
                InOutConfiguration.ArcadeNearMissFlashSec = 1.0f;
                InOutConfiguration.ArcadeScorePoints     += 1000u * InOutConfiguration.ArcadeComboMultiplier;
                InOutConfiguration.ArcadeBestPoints       = std::max(InOutConfiguration.ArcadeBestPoints, InOutConfiguration.ArcadeScorePoints);
                InOutConfiguration.ArcadeSlalomStageIndex = static_cast<uint8_t>((InOutConfiguration.ArcadeSlalomStageIndex + 1u) % 3u);
                InOutConfiguration.ArcadeSlalomPosX       = -13.0f;
                InOutConfiguration.ArcadeSlalomPosY       = (InOutConfiguration.ArcadeSlalomStageIndex == 1u) ? 2.6f : -2.6f;
                InOutConfiguration.ArcadeSlalomHeadingRad = 0.0f;
            }
        }
    }
}

void CenterConsoleHmiEncoder::EncodeSurface(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    OutBuffer.ResetEntries();
    HitRegions_.clear();

    LastWidthPx_  = OutBuffer.QueryWidthPx();
    LastHeightPx_ = OutBuffer.QueryHeightPx();
    AdvanceWaveformSamples(Reading);

    const float Dt = std::clamp(Reading.DeltaSeconds, 1.0f / 240.0f, 0.05f);
    (void)PageSlideMotion_.AdvanceMotion(static_cast<float>(Configuration.ActivePage), 20.0f, 0.88f, Dt);
    (void)ArcadeLaneMotion_.AdvanceMotion(static_cast<float>(Configuration.ArcadePlayerLane), 22.0f, 0.86f, Dt);

    const float WidthF  = static_cast<float>(LastWidthPx_);
    const float HeightF = static_cast<float>(LastHeightPx_);
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);

    // Base full-bleed Matte-Obsidian Vignette or Home Aurora Silk Wallpaper
    if (Configuration.ActivePage == HmiPageCategory::AppLauncherHome ||
        Configuration.ActivePage == HmiPageCategory::RecentAppsOverview)
    {
        GraphicalInterfaceWidgets::AppendAuroraSilkWallpaper(
            OutBuffer, 0.0f, 0.0f, WidthF, HeightF, Accent, Configuration.OsWallpaperIndex);
    }
    else
    {
        GraphicalInterfaceWidgets::AppendObsidianVignetteCanvas(OutBuffer, 0.0f, 0.0f, WidthF, HeightF, Accent);
    }

    // Active full-bleed Android application body (y = 34..664)
    switch (Configuration.ActivePage)
    {
        case HmiPageCategory::AppLauncherHome:
            EncodeAppLauncherPage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::VehicleCustomizerApp:
            EncodeVehicleCustomizerPage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::EditorialFeedApp:
            EncodeEditorialFeedPage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::ApplicationMarketApp:
            EncodeApplicationMarketPage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::ArcadeRacerApp:
            EncodeArcadeRacerPage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::AppearanceThemeApp:
            EncodeAppearanceThemePage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::TelemetryStorageApp:
            EncodeTelemetryStoragePage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::RecentAppsOverview:
            EncodeRecentAppsOverviewPage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::MessagingChatApp:
            EncodeMessagingChatPage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::VehicleSensorsApp:
            EncodeVehicleSensorsPage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::TyreDiagnosticsApp:
            EncodeTyreDiagnosticsPage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::OsSettingsApp:
            EncodeOsSettingsPage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::RouteNavigation:
            EncodeRouteNavigationPage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::CabinClimate:
            EncodeCabinClimatePage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::CameraTelemetry:
            EncodeCameraTelemetryPage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::MediaAcoustics:
            EncodeMediaAcousticsPage(OutBuffer, Typeface, Reading, Configuration);
            break;
        case HmiPageCategory::VehicleDynamics:
        default:
            EncodeVehicleDynamicsPage(OutBuffer, Typeface, Reading, Configuration);
            break;
    }

    // Top Android 14 System Status Bar (y = 0..34)
    char CenterStatusBuf[40] {};
    if (Reading.SpeedKph < 0.5f && Reading.ActiveGear == 0)
    {
        std::snprintf(CenterStatusBuf, sizeof(CenterStatusBuf), "Parked  |  Neutral");
    }
    else
    {
        const char GearChar = (Reading.ActiveGear < 0)
            ? 'R'
            : ((Reading.ActiveGear == 0) ? 'N' : static_cast<char>('0' + std::clamp(Reading.ActiveGear, 1, 8)));
        std::snprintf(
            CenterStatusBuf, sizeof(CenterStatusBuf), "Gear %c  |  %d km/h",
            GearChar, std::max(0, static_cast<int>(std::lround(Reading.SpeedKph))));
    }

    TopStatusBarDescriptor StatusBar {};
    StatusBar.OriginX           = 0.0f;
    StatusBar.OriginY           = 0.0f;
    StatusBar.WidthPx           = WidthF;
    StatusBar.ClockText         = "10:24";
    StatusBar.DateText          = "Mon, Nov 30";
    StatusBar.CenterStatusText  = CenterStatusBuf;
    StatusBar.BatteryPercent    = static_cast<uint32_t>(std::clamp(std::lround(Reading.FuelFraction01 * 108.0f), 12L, 100L));
    StatusBar.WirelessConnected = true;
    StatusBar.CellularBars      = 4u;
    GraphicalInterfaceWidgets::AppendTopStatusHeaderBar(OutBuffer, Typeface, StatusBar);

    // Bottom Android 14 System Navigation & Climate Taskbar (y = 664..720)
    BottomNavigationBarDescriptor NavBar {};
    NavBar.OriginX              = 0.0f;
    NavBar.OriginY              = HeightF - 56.0f;
    NavBar.WidthPx              = WidthF;
    NavBar.HeightPx             = 56.0f;
    NavBar.DriverTempCelsius    = Configuration.DriverTempCelsius;
    NavBar.PassengerTempCelsius = Configuration.PassengerTempCelsius;
    NavBar.CabinFanLevel        = Configuration.CabinFanLevel;
    NavBar.HomeActive           = (Configuration.ActivePage == HmiPageCategory::AppLauncherHome);
    NavBar.RecentsActive        = (Configuration.ActivePage == HmiPageCategory::RecentAppsOverview);
    NavBar.BackHovered          = (Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack);
    NavBar.HomeHovered          = (Configuration.HoveredCommand == HmiTouchCommand::OpenAppLauncherGrid);
    NavBar.RecentsHovered       = (Configuration.HoveredCommand == HmiTouchCommand::OpenRecentAppsOverview);
    NavBar.DriverDownHovered    = (Configuration.HoveredCommand == HmiTouchCommand::DriverTempDown);
    NavBar.DriverUpHovered      = (Configuration.HoveredCommand == HmiTouchCommand::DriverTempUp);
    NavBar.PassengerDownHovered = (Configuration.HoveredCommand == HmiTouchCommand::PassengerTempDown);
    NavBar.PassengerUpHovered   = (Configuration.HoveredCommand == HmiTouchCommand::PassengerTempUp);
    NavBar.FanHovered           = (Configuration.HoveredCommand == HmiTouchCommand::FanSpeedStep);
    NavBar.AccentTint           = Accent;
    GraphicalInterfaceWidgets::AppendBottomNavigationDockBar(OutBuffer, HitRegions_, Typeface, NavBar);

    if (Configuration.ControlShadeOpen || Configuration.ControlShadeSlide01 > 0.02f)
    {
        EncodeControlShadeOverlay(OutBuffer, Typeface, Reading, Configuration);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                      1. ANDROID 14 HOME SCREEN (3D CONTROLVEHICLE STAGE) & UNCLUTTERED APP DRAWER
//------------------------------------------------------------------------------------------------------------------------

void CenterConsoleHmiEncoder::EncodeAppLauncherPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);

    struct HomeIconEntry
    {
        ApplicationIconMotif Motif;
        const char*          Caption;
        HmiTouchCommand      Command;
        bool                 Notify;
    };

    static constexpr std::array<HomeIconEntry, 16u> kHomeApps {{
        // Row 0
        { ApplicationIconMotif::VehicleSliders,     "Car settings",    HmiTouchCommand::LaunchCarCustomizerApp,  false },
        { ApplicationIconMotif::PaintPalette,       "Paint & Finish",  HmiTouchCommand::LaunchPaintFinishApp,    false },
        { ApplicationIconMotif::RadarShield,        "Sensors",         HmiTouchCommand::LaunchVehicleSensorsApp, false },
        { ApplicationIconMotif::TyreDiagnostic,     "Tyres & TPMS",    HmiTouchCommand::LaunchTyreDiagnosticsApp,false },
        { ApplicationIconMotif::ChronoGauge,        "Performance",     HmiTouchCommand::SelectPageDynamics,      false },
        { ApplicationIconMotif::AppearanceSwatches, "Cluster & HUD",   HmiTouchCommand::LaunchAppearanceApp,     false },
        // Row 1
        { ApplicationIconMotif::ClimateBreeze,      "Climate",         HmiTouchCommand::SelectPageClimate,       false },
        { ApplicationIconMotif::RoutePin,           "Maps",            HmiTouchCommand::SelectPageNavigation,    false },
        { ApplicationIconMotif::CameraAperture,     "Cameras",         HmiTouchCommand::SelectPageCamera,        false },
        { ApplicationIconMotif::HeadphoneAudio,     "Bluetooth music", HmiTouchCommand::SelectPageMedia,         false },
        { ApplicationIconMotif::PrismMarket,        "Play Store",      HmiTouchCommand::LaunchApplicationMarket, false },
        { ApplicationIconMotif::ArcadeGamepad,      "Game center",     HmiTouchCommand::LaunchArcadeGameApp,     false },
        // Row 2
        { ApplicationIconMotif::EditorialLayers,    "Discover",        HmiTouchCommand::LaunchEditorialFeedApp,  true  },
        { ApplicationIconMotif::MessengerBubble,    "Messenger",       HmiTouchCommand::LaunchMessagingApp,      true  },
        { ApplicationIconMotif::FolderDirectory,    "Files",           HmiTouchCommand::LaunchStorageFilesApp,   false },
        { ApplicationIconMotif::SettingsGear,       "OS Settings",     HmiTouchCommand::SystemOpenOsSettings,    false },
    }};

    if (!Configuration.LauncherAllAppsOpen)
    {
        // --- SCREEN A: CLEAN, UNCLUTTERED ANDROID HOME SCREEN WITH 3D CONTROLVEHICLE CENTERPIECE ---
        // Seamless alpha-composited 3D ControlVehicle mesh showcase floating directly on the Android Home wallpaper
        ModularGaugeComponents::AppendStudioMeshViewport(
            OutBuffer, 640.0f, 294.0f, 1060.0f, 424.0f, 0.0f, true, 0.0f);

        // Minimal floating Android 14 "At a Glance" typography (upper-left, zero card clutter)
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "10:24",
            56.0f, 84.0f, 52.0f, { 0.98f, 0.99f, 1.00f, 1.0f }, TextHorizontalAlign::Left, 0.4f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Monday, Nov 30  |  22.0 deg Clear sky",
            58.0f, 130.0f, 14.0f, { 0.76f, 0.84f, 0.95f, 0.92f }, TextHorizontalAlign::Left, 0.2f);

        // Minimal floating Google Search capsule (upper-right)
        GraphicalInterfaceWidgets::AppendSearchFieldCapsule(
            OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::OpenAllAppsDrawer,
            1068.0f, 82.0f, 316.0f, 42.0f, "Search apps & vehicle",
            Configuration.HoveredCommand == HmiTouchCommand::OpenAllAppsDrawer);

        // Unobtrusive single-line quick pills + live 3D vehicle status below the 3D ControlVehicle stage
        static constexpr std::array<const char*, 4u> kBeamShort {{
            "Lights: Off", "Lights: Low", "Lights: Matrix", "Lights: Laser"
        }};
        CommandCapsuleDescriptor LightPill {};
        LightPill.CenterX        = 248.0f;
        LightPill.CenterY        = 496.0f;
        LightPill.WidthPx        = 168.0f;
        LightPill.HeightPx       = 36.0f;
        LightPill.LabelText      = kBeamShort[static_cast<size_t>(Configuration.HeadlampMode) % 4u];
        LightPill.SelectedActive = (Configuration.HeadlampMode != ExteriorHeadlampMode::Off);
        LightPill.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::CycleHeadlampMode);
        LightPill.AccentTint     = Accent;
        LightPill.TextScalePx    = 12.5f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(
            OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::CycleHeadlampMode, LightPill);

        char StageCaption[64] {};
        if (Reading.SpeedKph < 0.5f && Reading.ActiveGear == 0)
        {
            std::snprintf(StageCaption, sizeof(StageCaption), "ControlVehicle GT  |  0 km/h  |  Neutral  |  360 Orbit");
        }
        else
        {
            std::snprintf(
                StageCaption, sizeof(StageCaption), "ControlVehicle GT  |  %d km/h  |  %d rpm",
                static_cast<int>(std::lround(Reading.SpeedKph)),
                static_cast<int>(std::lround(Reading.EngineRpm)));
        }
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, StageCaption,
            640.0f, 496.0f, 13.0f, { 0.74f, 0.82f, 0.94f, 0.90f }, TextHorizontalAlign::Center, 0.2f);

        static constexpr std::array<const char*, 3u> kMiniTracks {{
            "Midnight City", "Solaris Horizon", "Nightcall"
        }};
        char MediaMiniLabel[48] {};
        std::snprintf(
            MediaMiniLabel, sizeof(MediaMiniLabel), "%s  |  %s",
            Configuration.MediaPlaying ? "Playing" : "Paused",
            kMiniTracks[Configuration.MediaTrackIndex % 3u]);

        CommandCapsuleDescriptor MediaPill {};
        MediaPill.CenterX        = 1030.0f;
        MediaPill.CenterY        = 496.0f;
        MediaPill.WidthPx        = 244.0f;
        MediaPill.HeightPx       = 36.0f;
        MediaPill.LabelText      = MediaMiniLabel;
        MediaPill.SelectedActive = Configuration.MediaPlaying;
        MediaPill.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::ToggleMediaPlayback);
        MediaPill.AccentTint     = { 0.76f, 0.62f, 1.00f, 1.0f };
        MediaPill.TextScalePx    = 12.0f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(
            OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleMediaPlayback, MediaPill);

        // Interactive Home / All-Apps page indicator dots (y = 538)
        GraphicalInterfaceWidgets::RegisterInteractiveZone(
            &HitRegions_, HmiTouchCommand::OpenAndroidHomeScreen, 624.0f, 538.0f, 32.0f, 24.0f);
        GraphicalInterfaceWidgets::RegisterInteractiveZone(
            &HitRegions_, HmiTouchCommand::OpenAllAppsDrawer, 656.0f, 538.0f, 32.0f, 24.0f);

        PanelBoxParameters HomeDot {};
        HomeDot.CenterX        = 628.0f;
        HomeDot.CenterY        = 538.0f;
        HomeDot.WidthPx        = 22.0f;
        HomeDot.HeightPx       = 6.0f;
        HomeDot.CornerRadiusPx = 3.0f;
        HomeDot.PrimaryColor   = { 0.94f, 0.97f, 1.00f, 0.96f };
        HomeDot.SecondaryColor = HomeDot.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, HomeDot);

        PanelBoxParameters DrawerDot = HomeDot;
        DrawerDot.CenterX        = 652.0f;
        DrawerDot.WidthPx        = 7.0f;
        DrawerDot.HeightPx       = 7.0f;
        DrawerDot.CornerRadiusPx = 3.5f;
        DrawerDot.PrimaryColor   = { 0.52f, 0.62f, 0.78f, 0.72f };
        DrawerDot.SecondaryColor = DrawerDot.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, DrawerDot);

        // Floating Frosted Android Favorites Dock (5 favorite apps + 9-dot All Apps launcher button)
        SurfaceContainerDescriptor DockTray {};
        DockTray.CenterX            = 640.0f;
        DockTray.CenterY            = 602.0f;
        DockTray.WidthPx            = 616.0f;
        DockTray.HeightPx           = 84.0f;
        DockTray.CornerRadiusPx     = 30.0f;
        DockTray.PrimaryTint        = { 0.092f, 0.114f, 0.168f, 0.78f };
        DockTray.SecondaryTint      = { 0.064f, 0.080f, 0.124f, 0.86f };
        DockTray.OutlineThicknessPx = 1.0f;
        GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, DockTray);

        struct DockEntry
        {
            ApplicationIconMotif Motif;
            HmiTouchCommand      Command;
            float                CenterX;
            bool                 Notify;
        };
        static constexpr std::array<DockEntry, 6u> kDockItems {{
            { ApplicationIconMotif::RoutePin,        HmiTouchCommand::SelectPageNavigation,    392.0f, false },
            { ApplicationIconMotif::VehicleSliders,  HmiTouchCommand::LaunchCarCustomizerApp,  482.0f, false },
            { ApplicationIconMotif::PrismMarket,     HmiTouchCommand::LaunchApplicationMarket, 572.0f, false },
            { ApplicationIconMotif::MessengerBubble, HmiTouchCommand::LaunchMessagingApp,      662.0f, true  },
            { ApplicationIconMotif::HeadphoneAudio,  HmiTouchCommand::SelectPageMedia,         752.0f, false },
            { ApplicationIconMotif::AppDrawerDots,   HmiTouchCommand::OpenAllAppsDrawer,       876.0f, false },
        }};

        // Subtle dock divider before All-Apps drawer button
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, 816.0f, 578.0f, 816.0f, 626.0f, 1.0f, { 0.42f, 0.52f, 0.68f, 0.36f }, 0.0f);

        for (const auto& Item : kDockItems)
        {
            SquircleIconDescriptor DockIcon {};
            DockIcon.CenterX         = Item.CenterX;
            DockIcon.CenterY         = 602.0f;
            DockIcon.DimensionPx     = 58.0f;
            DockIcon.Motif           = Item.Motif;
            DockIcon.CaptionText     = "";
            DockIcon.HoveredFocus    = (Configuration.HoveredCommand == Item.Command);
            DockIcon.NotificationDot = Item.Notify;
            GraphicalInterfaceWidgets::AppendSquircleApplicationIcon(
                OutBuffer, &HitRegions_, Typeface, Item.Command, DockIcon);
        }
        return;
    }

    // --- SCREEN B: UNCLUTTERED FULL-SCREEN ANDROID ALL-APPS DRAWER GRID ---
    GraphicalInterfaceWidgets::AppendSearchFieldCapsule(
        OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::LaunchApplicationMarket,
        640.0f, 84.0f, 440.0f, 44.0f, "Search applications",
        Configuration.HoveredCommand == HmiTouchCommand::LaunchApplicationMarket);

    for (size_t Idx = 0u; Idx < kHomeApps.size(); ++Idx)
    {
        const size_t Col = Idx % 6u;
        const size_t Row = Idx / 6u;
        SquircleIconDescriptor Icon {};
        Icon.CenterX         = 140.0f + static_cast<float>(Col) * 200.0f;
        Icon.CenterY         = 186.0f + static_cast<float>(Row) * 150.0f;
        Icon.DimensionPx     = 76.0f;
        Icon.Motif           = kHomeApps[Idx].Motif;
        Icon.CaptionText     = kHomeApps[Idx].Caption;
        Icon.HoveredFocus    = (Configuration.HoveredCommand == kHomeApps[Idx].Command);
        Icon.NotificationDot = kHomeApps[Idx].Notify;
        GraphicalInterfaceWidgets::AppendSquircleApplicationIcon(
            OutBuffer, &HitRegions_, Typeface, kHomeApps[Idx].Command, Icon);
    }

    // Interactive page indicator dots above bottom navigation bar (return to Home on left dot)
    GraphicalInterfaceWidgets::RegisterInteractiveZone(
        &HitRegions_, HmiTouchCommand::OpenAndroidHomeScreen, 624.0f, 616.0f, 32.0f, 24.0f);
    GraphicalInterfaceWidgets::RegisterInteractiveZone(
        &HitRegions_, HmiTouchCommand::OpenAllAppsDrawer, 656.0f, 616.0f, 32.0f, 24.0f);

    PanelBoxParameters FirstDot {};
    FirstDot.CenterX        = 626.0f;
    FirstDot.CenterY        = 616.0f;
    FirstDot.WidthPx        = 7.0f;
    FirstDot.HeightPx       = 7.0f;
    FirstDot.CornerRadiusPx = 3.5f;
    FirstDot.PrimaryColor   = { 0.52f, 0.62f, 0.78f, 0.72f };
    FirstDot.SecondaryColor = FirstDot.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, FirstDot);

    PanelBoxParameters ActiveDrawerDot = FirstDot;
    ActiveDrawerDot.CenterX        = 650.0f;
    ActiveDrawerDot.WidthPx        = 22.0f;
    ActiveDrawerDot.HeightPx       = 6.0f;
    ActiveDrawerDot.CornerRadiusPx = 3.0f;
    ActiveDrawerDot.PrimaryColor   = { 0.94f, 0.97f, 1.00f, 0.96f };
    ActiveDrawerDot.SecondaryColor = ActiveDrawerDot.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, ActiveDrawerDot);
}

//------------------------------------------------------------------------------------------------------------------------
//                      2. ANDROID CAR SETTINGS APP (LIGHTS, AIR SUSPENSION & SEATING ARRANGEMENT)
//------------------------------------------------------------------------------------------------------------------------

void CenterConsoleHmiEncoder::EncodeVehicleCustomizerPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);

    // Left Material 3 Navigation Drawer (x = 24..284, y = 46..648)
    SurfaceContainerDescriptor NavDrawer {};
    NavDrawer.CenterX        = 154.0f;
    NavDrawer.CenterY        = 347.0f;
    NavDrawer.WidthPx        = 260.0f;
    NavDrawer.HeightPx       = 602.0f;
    NavDrawer.CornerRadiusPx = 26.0f;
    NavDrawer.PrimaryTint    = { 0.086f, 0.102f, 0.142f, 0.98f };
    NavDrawer.SecondaryTint  = { 0.072f, 0.086f, 0.120f, 0.98f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, NavDrawer);

    GraphicalInterfaceWidgets::AppendApplicationTopBar(
        OutBuffer, HitRegions_, Typeface, 36.0f, 58.0f, 236.0f, "Car settings", "",
        Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack, Accent);

    struct DrawerTab
    {
        VehicleCustomizerSection Section;
        HmiTouchCommand          Command;
        const char*              Label;
    };
    static constexpr std::array<DrawerTab, 4u> kDrawerTabs {{
        { VehicleCustomizerSection::ExteriorCabinLighting, HmiTouchCommand::SelectCustomizerLighting,   "Lights & ambient" },
        { VehicleCustomizerSection::AdaptiveAirSuspension, HmiTouchCommand::SelectCustomizerSuspension, "Air suspension" },
        { VehicleCustomizerSection::CabinSeatingLayout,    HmiTouchCommand::SelectCustomizerSeating,    "Seats & cabin" },
        { VehicleCustomizerSection::ExteriorPaintFinish,   HmiTouchCommand::SelectCustomizerPaint,      "Paint & material" },
    }};

    for (size_t Idx = 0u; Idx < kDrawerTabs.size(); ++Idx)
    {
        CommandCapsuleDescriptor NavTab {};
        NavTab.CenterX        = 154.0f;
        NavTab.CenterY        = 148.0f + static_cast<float>(Idx) * 52.0f;
        NavTab.WidthPx        = 228.0f;
        NavTab.HeightPx       = 44.0f;
        NavTab.LabelText      = kDrawerTabs[Idx].Label;
        NavTab.SelectedActive = (Configuration.CustomizerSection == kDrawerTabs[Idx].Section);
        NavTab.HoveredFocus   = (Configuration.HoveredCommand == kDrawerTabs[Idx].Command);
        NavTab.AccentTint     = Accent;
        NavTab.TextScalePx    = 14.0f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(
            OutBuffer, &HitRegions_, Typeface, kDrawerTabs[Idx].Command, NavTab);
    }

    // Vehicle summary box at bottom of left navigation drawer
    SurfaceContainerDescriptor VehicleSummaryBox {};
    VehicleSummaryBox.CenterX        = 154.0f;
    VehicleSummaryBox.CenterY        = 552.0f;
    VehicleSummaryBox.WidthPx        = 228.0f;
    VehicleSummaryBox.HeightPx       = 154.0f;
    VehicleSummaryBox.CornerRadiusPx = 22.0f;
    VehicleSummaryBox.PrimaryTint    = { 0.11f, 0.13f, 0.18f, 0.95f };
    VehicleSummaryBox.SecondaryTint  = { 0.09f, 0.11f, 0.15f, 0.95f };
    VehicleSummaryBox.ElevatedShadow = false;
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, VehicleSummaryBox);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Frontier GT Coupe",
        58.0f, 504.0f, 14.0f, { 0.95f, 0.97f, 1.00f, 1.0f }, TextHorizontalAlign::Left, 0.2f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, (Reading.ActiveGear == 0) ? "Transmission: Neutral" : "Transmission: Engaged",
        58.0f, 534.0f, 12.0f, Accent, TextHorizontalAlign::Left, 0.2f);

    char RangeLine[40] {};
    std::snprintf(RangeLine, sizeof(RangeLine), "Range %d km  |  2.4 bar",
        static_cast<int>(std::lround(Reading.EstimatedRangeKm)));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, RangeLine,
        58.0f, 560.0f, 11.5f, { 0.68f, 0.75f, 0.86f, 0.92f }, TextHorizontalAlign::Left, 0.2f);

    CommandCapsuleDescriptor ClusterBtn {};
    ClusterBtn.CenterX      = 154.0f;
    ClusterBtn.CenterY      = 600.0f;
    ClusterBtn.WidthPx      = 196.0f;
    ClusterBtn.HeightPx     = 34.0f;
    ClusterBtn.LabelText    = "Switch cluster dial";
    ClusterBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::CycleClusterTheme);
    ClusterBtn.AccentTint   = Accent;
    ClusterBtn.TextScalePx  = 12.0f;
    GraphicalInterfaceWidgets::AppendCommandCapsule(
        OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::CycleClusterTheme, ClusterBtn);

    // Right Detail Pane (x = 304..1256, width = 952)
    const float RightCx = 780.0f;
    const float RightW  = 952.0f;

    if (Configuration.CustomizerSection == VehicleCustomizerSection::ExteriorCabinLighting)
    {
        ModularGaugeComponents::AppendStudioMeshViewport(
            OutBuffer, RightCx, 198.0f, RightW, 304.0f, 24.0f, false, 0.14f);

        static constexpr std::array<const char*, 4u> kLightingOverlayNames {{
            "3D ControlVehicle  |  Headlamps Off",
            "3D ControlVehicle  |  Low Beam LED",
            "3D ControlVehicle  |  Adaptive Matrix Beam",
            "3D ControlVehicle  |  Laser High-Throw"
        }};
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kLightingOverlayNames[static_cast<size_t>(Configuration.HeadlampMode) % 4u],
            332.0f, 74.0f, 13.0f, { 0.86f, 0.92f, 1.00f, 0.92f }, TextHorizontalAlign::Left, 0.2f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Drag 360 deg to inspect",
            1228.0f, 74.0f, 12.0f, Accent, TextHorizontalAlign::Right, 0.2f);

        // Segmented Headlamp Mode Selector Row
        AppendRowSettingContainer(
            OutBuffer, Typeface, RightCx, 404.0f, RightW, 74.0f,
            "Exterior headlamps", "Adaptive matrix & laser projection");

        struct BeamChip
        {
            ExteriorHeadlampMode Mode;
            HmiTouchCommand      Cmd;
            const char*          Text;
        };
        static constexpr std::array<BeamChip, 4u> kBeams {{
            { ExteriorHeadlampMode::Off,        HmiTouchCommand::SelectHeadlampOff,    "Off" },
            { ExteriorHeadlampMode::LowBeam,    HmiTouchCommand::SelectHeadlampLow,    "Low beam" },
            { ExteriorHeadlampMode::MatrixAuto, HmiTouchCommand::SelectHeadlampMatrix, "Matrix auto" },
            { ExteriorHeadlampMode::LaserHigh,  HmiTouchCommand::SelectHeadlampLaser,  "Laser high" },
        }};
        for (size_t Idx = 0u; Idx < kBeams.size(); ++Idx)
        {
            const bool Sel = (Configuration.HeadlampMode == kBeams[Idx].Mode);
            CommandCapsuleDescriptor Seg {};
            Seg.CenterX        = 756.0f + static_cast<float>(Idx) * 124.0f;
            Seg.CenterY        = 404.0f;
            Seg.WidthPx        = 114.0f;
            Seg.HeightPx       = 40.0f;
            Seg.LabelText      = kBeams[Idx].Text;
            Seg.FilledPrimary  = Sel;
            Seg.HoveredFocus   = (Configuration.HoveredCommand == kBeams[Idx].Cmd);
            Seg.AccentTint     = Accent;
            Seg.TextScalePx    = 12.5f;
            GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, kBeams[Idx].Cmd, Seg);
        }

        // Two Android Material Switch Cards side-by-side (y = 494)
        AppendRowSettingContainer(
            OutBuffer, Typeface, 534.0f, 494.0f, 460.0f, 76.0f,
            "Amber DRL signature", "Warm motorsport daytime light blades");
        ToggleSwitchDescriptor DrlSw {};
        DrlSw.CenterX         = 720.0f;
        DrlSw.CenterY         = 494.0f;
        DrlSw.EngagedActive   = Configuration.DaytimeSignatureAmber;
        DrlSw.HoveredFocus    = (Configuration.HoveredCommand == HmiTouchCommand::ToggleDaytimeSignature);
        DrlSw.ActiveTrackTint = Accent;
        GraphicalInterfaceWidgets::AppendToggleSwitch(
            OutBuffer, &HitRegions_, HmiTouchCommand::ToggleDaytimeSignature, DrlSw);

        AppendRowSettingContainer(
            OutBuffer, Typeface, 1026.0f, 494.0f, 460.0f, 76.0f,
            "Welcome light carpet", "Projected ground chevrons on approach");
        ToggleSwitchDescriptor CarpetSw {};
        CarpetSw.CenterX         = 1212.0f;
        CarpetSw.CenterY         = 494.0f;
        CarpetSw.EngagedActive   = Configuration.WelcomeLightCarpetActive;
        CarpetSw.HoveredFocus    = (Configuration.HoveredCommand == HmiTouchCommand::ToggleWelcomeCarpet);
        CarpetSw.ActiveTrackTint = Accent;
        GraphicalInterfaceWidgets::AppendToggleSwitch(
            OutBuffer, &HitRegions_, HmiTouchCommand::ToggleWelcomeCarpet, CarpetSw);

        // Cabin Ambient Color Swatch Row (y = 592)
        AppendRowSettingContainer(
            OutBuffer, Typeface, RightCx, 592.0f, RightW, 86.0f,
            "Cabin ambient lighting", "Syncs cabin fibre-optics & Material You accent");

        for (uint8_t Sw = 0u; Sw < 5u; ++Sw)
        {
            const HmiTouchCommand SwCmd = static_cast<HmiTouchCommand>(
                static_cast<uint8_t>(HmiTouchCommand::SelectAmbientSwatch0) + Sw);
            const RgbaColor SwTint = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Sw);
            const float SwCx = 944.0f + static_cast<float>(Sw) * 62.0f;
            const bool  Sel  = (Configuration.CabinAmbientColorIndex == Sw);

            GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, SwCmd, SwCx, 592.0f, 52.0f, 52.0f);
            if (Sel)
            {
                RadialArcParameters Ring {};
                Ring.CenterX          = SwCx;
                Ring.CenterY          = 592.0f;
                Ring.InnerRadiusPx    = 20.5f;
                Ring.OuterRadiusPx    = 23.5f;
                Ring.StartAngleRad    = 0.0f;
                Ring.SweepAngleRad    = 2.0f * PiConst;
                Ring.RoundCapsEnabled = false;
                Ring.StartColor       = { 0.98f, 0.99f, 1.00f, 1.0f };
                Ring.EndColor         = Ring.StartColor;
                ModularGaugeComponents::AppendRadialArc(OutBuffer, Ring);
            }

            PanelBoxParameters Orb {};
            Orb.CenterX        = SwCx;
            Orb.CenterY        = 592.0f;
            Orb.WidthPx        = 34.0f;
            Orb.HeightPx       = 34.0f;
            Orb.CornerRadiusPx = 17.0f;
            Orb.PrimaryColor   = SwTint;
            Orb.SecondaryColor = SwTint;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Orb);
        }
    }
    else if (Configuration.CustomizerSection == VehicleCustomizerSection::AdaptiveAirSuspension)
    {
        ModularGaugeComponents::AppendStudioMeshViewport(
            OutBuffer, RightCx, 198.0f, RightW, 304.0f, 24.0f, false, 0.14f);

        const int LiveMm = static_cast<int>(std::lround((Configuration.SuspensionHeaveMeters / 0.21f) * 45.0f));
        char HeightOverlay[96] {};
        if (Configuration.SuspensionBounceDemoActive)
        {
            std::snprintf(HeightOverlay, sizeof(HeightOverlay), "3D ControlVehicle  |  Active Pneumatic Heave  %+d mm", LiveMm);
        }
        else
        {
            std::snprintf(HeightOverlay, sizeof(HeightOverlay), "3D ControlVehicle  |  Air Suspension Height  %+d mm",
                static_cast<int>(std::lround(Configuration.RideHeightMillimeters)));
        }
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, HeightOverlay,
            332.0f, 74.0f, 13.0f, { 0.92f, 0.94f, 0.98f, 0.95f }, TextHorizontalAlign::Left, 0.2f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Drag up/down for height  |  Left/right to orbit",
            1228.0f, 74.0f, 12.0f, Accent, TextHorizontalAlign::Right, 0.2f);

        // Ride Height Preset Row + Active Bounce Demo Toggle (y = 404)
        AppendRowSettingContainer(
            OutBuffer, Typeface, RightCx, 404.0f, RightW, 74.0f,
            "Air spring ride height", "Pneumatic springs & live heave");

        struct HeightOpt
        {
            SuspensionHeightPreset Preset;
            HmiTouchCommand        Cmd;
            const char*            Label;
        };
        static constexpr std::array<HeightOpt, 3u> kHeights {{
            { SuspensionHeightPreset::TrackLowered, HmiTouchCommand::SelectRideHeightLow,    "Track -25 mm" },
            { SuspensionHeightPreset::NormalRoad,   HmiTouchCommand::SelectRideHeightNormal, "Normal  0 mm" },
            { SuspensionHeightPreset::RampLift,     HmiTouchCommand::SelectRideHeightLift,   "Lift +45 mm" },
        }};
        for (size_t Idx = 0u; Idx < kHeights.size(); ++Idx)
        {
            const bool Sel = !Configuration.SuspensionBounceDemoActive && (Configuration.RideHeightPreset == kHeights[Idx].Preset);
            CommandCapsuleDescriptor Btn {};
            Btn.CenterX       = 692.0f + static_cast<float>(Idx) * 140.0f;
            Btn.CenterY       = 404.0f;
            Btn.WidthPx       = 130.0f;
            Btn.HeightPx      = 40.0f;
            Btn.LabelText     = kHeights[Idx].Label;
            Btn.FilledPrimary = Sel;
            Btn.HoveredFocus  = (Configuration.HoveredCommand == kHeights[Idx].Cmd);
            Btn.AccentTint    = Accent;
            Btn.TextScalePx   = 11.8f;
            GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, kHeights[Idx].Cmd, Btn);
        }

        CommandCapsuleDescriptor BounceBtn {};
        BounceBtn.CenterX        = 1142.0f;
        BounceBtn.CenterY        = 404.0f;
        BounceBtn.WidthPx        = 152.0f;
        BounceBtn.HeightPx       = 40.0f;
        BounceBtn.LabelText      = Configuration.SuspensionBounceDemoActive ? "Heave active!" : "Bounce demo";
        BounceBtn.FilledPrimary  = Configuration.SuspensionBounceDemoActive;
        BounceBtn.SelectedActive = !Configuration.SuspensionBounceDemoActive;
        BounceBtn.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::ToggleSuspensionBounceDemo);
        BounceBtn.AccentTint     = Accent;
        BounceBtn.TextScalePx    = 12.0f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(
            OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleSuspensionBounceDemo, BounceBtn);

        // Continuous Ride Height Trim Slider (-45 mm .. +65 mm) + Stepper Buttons (y = 494)
        AppendRowSettingContainer(
            OutBuffer, Typeface, 634.0f, 494.0f, 660.0f, 76.0f,
            "Continuous height trim", "Scrub -45 mm to +65 mm lift");

        CommandCapsuleDescriptor DownHeightBtn {};
        DownHeightBtn.CenterX      = 636.0f;
        DownHeightBtn.CenterY      = 494.0f;
        DownHeightBtn.WidthPx      = 44.0f;
        DownHeightBtn.HeightPx     = 36.0f;
        DownHeightBtn.LabelText    = "-";
        DownHeightBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::RideHeightDecrease);
        DownHeightBtn.AccentTint   = Accent;
        DownHeightBtn.TextScalePx  = 17.0f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::RideHeightDecrease, DownHeightBtn);

        ContinuousSliderDescriptor HeightSlider {};
        HeightSlider.CenterX              = 778.0f;
        HeightSlider.CenterY              = 494.0f;
        HeightSlider.TrackWidthPx         = 200.0f;
        HeightSlider.NormalizedFraction01 = std::clamp((Configuration.RideHeightMillimeters + 45.0f) / 110.0f, 0.0f, 1.0f);
        HeightSlider.ActiveTrackTint      = Accent;
        GraphicalInterfaceWidgets::AppendContinuousSlider(OutBuffer, HeightSlider);

        CommandCapsuleDescriptor UpHeightBtn = DownHeightBtn;
        UpHeightBtn.CenterX      = 920.0f;
        UpHeightBtn.LabelText    = "+";
        UpHeightBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::RideHeightIncrease);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::RideHeightIncrease, UpHeightBtn);

        // Active 48V Anti-Roll Switch (y = 494 right)
        AppendRowSettingContainer(
            OutBuffer, Typeface, 1118.0f, 494.0f, 276.0f, 76.0f,
            "48V Anti-roll", "Active roll control");
        ToggleSwitchDescriptor RollSw {};
        RollSw.CenterX         = 1216.0f;
        RollSw.CenterY         = 494.0f;
        RollSw.EngagedActive   = Configuration.AntiRollFirmActive;
        RollSw.HoveredFocus    = (Configuration.HoveredCommand == HmiTouchCommand::ToggleAntiRollBar);
        RollSw.ActiveTrackTint = Accent;
        GraphicalInterfaceWidgets::AppendToggleSwitch(OutBuffer, &HitRegions_, HmiTouchCommand::ToggleAntiRollBar, RollSw);

        // Drive Mode Chips Row (y = 592)
        AppendRowSettingContainer(
            OutBuffer, Typeface, RightCx, 592.0f, RightW, 86.0f,
            "Chassis drive mode", "Throttle, steering & damper profile");
        struct DriveOpt
        {
            VehicleDriveProfile Prof;
            HmiTouchCommand     Cmd;
            const char*         Name;
        };
        static constexpr std::array<DriveOpt, 4u> kDrives {{
            { VehicleDriveProfile::Comfort, HmiTouchCommand::SelectDriveComfort, "Comfort" },
            { VehicleDriveProfile::Sport,   HmiTouchCommand::SelectDriveSport,   "Sport" },
            { VehicleDriveProfile::Track,   HmiTouchCommand::SelectDriveTrack,   "Track" },
            { VehicleDriveProfile::Drift,   HmiTouchCommand::SelectDriveDrift,   "Drift" },
        }};
        for (size_t Idx = 0u; Idx < kDrives.size(); ++Idx)
        {
            GraphicalInterfaceWidgets::AppendFilterChip(
                OutBuffer, &HitRegions_, Typeface, kDrives[Idx].Cmd,
                776.0f + static_cast<float>(Idx) * 120.0f, 592.0f, 108.0f, 38.0f,
                kDrives[Idx].Name,
                Configuration.DriveProfile == kDrives[Idx].Prof,
                Configuration.HoveredCommand == kDrives[Idx].Cmd,
                Accent);
        }
    }
    else if (Configuration.CustomizerSection == VehicleCustomizerSection::CabinSeatingLayout)
    {
        // Tab 3: Cabin Seating Arrangement (3D ControlVehicle X-Ray Canopy + Sculpted Cockpit Seats)
        ModularGaugeComponents::AppendStudioMeshViewport(
            OutBuffer, RightCx, 198.0f, RightW, 304.0f, 24.0f, false, 0.14f);

        char SeatCaption[64] {};
        std::snprintf(SeatCaption, sizeof(SeatCaption), "3D ControlVehicle X-Ray Cabin  |  %d deg Recline",
            static_cast<int>(std::lround(Configuration.SeatReclineDegrees)));
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, SeatCaption,
            332.0f, 74.0f, 13.0f, { 0.86f, 0.92f, 1.00f, 0.92f }, TextHorizontalAlign::Left, 0.2f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Drag 360 deg to inspect",
            1228.0f, 74.0f, 12.0f, Accent, TextHorizontalAlign::Right, 0.2f);

        AppendRowSettingContainer(
            OutBuffer, Typeface, RightCx, 404.0f, RightW, 74.0f,
            "Cabin seating preset", "One-touch posture & cargo layout");

        struct SeatPresetOpt
        {
            CabinSeatingPreset Preset;
            HmiTouchCommand    Cmd;
            const char*        Label;
        };
        static constexpr std::array<SeatPresetOpt, 4u> kPresets {{
            { CabinSeatingPreset::DriverSport,     HmiTouchCommand::SelectSeatingSport,  "Driver sport" },
            { CabinSeatingPreset::ExecutiveLounge, HmiTouchCommand::SelectSeatingLounge, "Lounge recline" },
            { CabinSeatingPreset::CargoFlatFold,   HmiTouchCommand::SelectSeatingCargo,  "Cargo flat" },
            { CabinSeatingPreset::CampRelax,       HmiTouchCommand::SelectSeatingCamp,   "Camp relax" },
        }};
        for (size_t Idx = 0u; Idx < kPresets.size(); ++Idx)
        {
            CommandCapsuleDescriptor Btn {};
            Btn.CenterX       = 706.0f + static_cast<float>(Idx) * 144.0f;
            Btn.CenterY       = 404.0f;
            Btn.WidthPx       = 136.0f;
            Btn.HeightPx      = 40.0f;
            Btn.LabelText     = kPresets[Idx].Label;
            Btn.FilledPrimary = (Configuration.SeatingPreset == kPresets[Idx].Preset);
            Btn.HoveredFocus  = (Configuration.HoveredCommand == kPresets[Idx].Cmd);
            Btn.AccentTint    = Accent;
            Btn.TextScalePx   = 12.5f;
            GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, kPresets[Idx].Cmd, Btn);
        }

        // Backrest Recline & Fore/Aft Slide Sliders (y = 494)
        AppendRowSettingContainer(
            OutBuffer, Typeface, 534.0f, 494.0f, 460.0f, 76.0f,
            "Backrest recline", "14 to 46 deg tilt");

        CommandCapsuleDescriptor RecMinus {};
        RecMinus.CenterX      = 548.0f;
        RecMinus.CenterY      = 494.0f;
        RecMinus.WidthPx      = 40.0f;
        RecMinus.HeightPx     = 34.0f;
        RecMinus.LabelText    = "-";
        RecMinus.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::SeatReclineDecrease);
        RecMinus.AccentTint   = Accent;
        RecMinus.TextScalePx  = 16.0f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SeatReclineDecrease, RecMinus);

        ContinuousSliderDescriptor ReclineSlider {};
        ReclineSlider.CenterX              = 640.0f;
        ReclineSlider.CenterY              = 494.0f;
        ReclineSlider.TrackWidthPx         = 112.0f;
        ReclineSlider.NormalizedFraction01 = (Configuration.SeatReclineDegrees - 14.0f) / 32.0f;
        ReclineSlider.ActiveTrackTint      = Accent;
        GraphicalInterfaceWidgets::AppendContinuousSlider(OutBuffer, ReclineSlider);

        CommandCapsuleDescriptor RecPlus = RecMinus;
        RecPlus.CenterX      = 732.0f;
        RecPlus.LabelText    = "+";
        RecPlus.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::SeatReclineIncrease);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SeatReclineIncrease, RecPlus);

        AppendRowSettingContainer(
            OutBuffer, Typeface, 1026.0f, 494.0f, 460.0f, 76.0f,
            "Fore & aft cushion", "Legroom travel");

        CommandCapsuleDescriptor SlideBack = RecMinus;
        SlideBack.CenterX      = 1040.0f;
        SlideBack.LabelText    = "<";
        SlideBack.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::SeatSlideForward);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SeatSlideForward, SlideBack);

        ContinuousSliderDescriptor SlideSlider {};
        SlideSlider.CenterX              = 1132.0f;
        SlideSlider.CenterY              = 494.0f;
        SlideSlider.TrackWidthPx         = 112.0f;
        SlideSlider.NormalizedFraction01 = Configuration.SeatSlideNormalized;
        SlideSlider.ActiveTrackTint      = Accent;
        GraphicalInterfaceWidgets::AppendContinuousSlider(OutBuffer, SlideSlider);

        CommandCapsuleDescriptor SlideFwd = SlideBack;
        SlideFwd.CenterX      = 1224.0f;
        SlideFwd.LabelText    = ">";
        SlideFwd.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::SeatSlideRearward);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SeatSlideRearward, SlideFwd);

        // Lumbar Massage & Seat Heating Row (y = 592)
        static constexpr std::array<const char*, 3u> kMassageLabels {{ "Massage: Off", "Massage: Wave", "Massage: Pulse" }};
        AppendRowSettingContainer(
            OutBuffer, Typeface, RightCx, 592.0f, RightW, 86.0f,
            "Lumbar massage & warmth", "10-cell pneumatic cushion");

        CommandCapsuleDescriptor MassageBtn {};
        MassageBtn.CenterX        = 856.0f;
        MassageBtn.CenterY        = 592.0f;
        MassageBtn.WidthPx        = 164.0f;
        MassageBtn.HeightPx       = 40.0f;
        MassageBtn.LabelText      = kMassageLabels[Configuration.SeatMassageMode % 3u];
        MassageBtn.SelectedActive = (Configuration.SeatMassageMode > 0u);
        MassageBtn.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::CycleSeatMassageMode);
        MassageBtn.AccentTint     = Accent;
        MassageBtn.TextScalePx    = 12.5f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::CycleSeatMassageMode, MassageBtn);

        char LeftHeatBuf[24] {};
        std::snprintf(LeftHeatBuf, sizeof(LeftHeatBuf), "Driver heat %u", Configuration.LeftSeatHeatLevel);
        CommandCapsuleDescriptor LHeat = MassageBtn;
        LHeat.CenterX        = 1024.0f;
        LHeat.WidthPx        = 138.0f;
        LHeat.LabelText      = LeftHeatBuf;
        LHeat.SelectedActive = (Configuration.LeftSeatHeatLevel > 0u);
        LHeat.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::ToggleSeatHeatLeft);
        LHeat.AccentTint     = { 1.00f, 0.52f, 0.36f, 1.0f };
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleSeatHeatLeft, LHeat);

        char RightHeatBuf[24] {};
        std::snprintf(RightHeatBuf, sizeof(RightHeatBuf), "Pass heat %u", Configuration.RightSeatHeatLevel);
        CommandCapsuleDescriptor RHeat = LHeat;
        RHeat.CenterX        = 1174.0f;
        RHeat.LabelText      = RightHeatBuf;
        RHeat.SelectedActive = (Configuration.RightSeatHeatLevel > 0u);
        RHeat.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::ToggleSeatHeatRight);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleSeatHeatRight, RHeat);
    }
    else
    {
        // Tab 4: Exterior Paint & Material Finish
        ModularGaugeComponents::AppendStudioMeshViewport(
            OutBuffer, RightCx, 214.0f, RightW, 336.0f, 24.0f, false, 0.14f);

        struct PaintFinishDescriptor
        {
            const char* Name;
            const char* Category;
            RgbaColor   Tint;
        };
        static constexpr std::array<PaintFinishDescriptor, 8u> kPaintFinishes {{
            { "Obsidian Stealth", "Matte Satin",     { 0.14f, 0.15f, 0.19f, 1.0f } },
            { "Glacier Silver",   "Liquid Metallic", { 0.78f, 0.83f, 0.90f, 1.0f } },
            { "Monza Crimson",    "Tri-Coat Gloss",  { 0.84f, 0.16f, 0.20f, 1.0f } },
            { "Cobalt Sapphire",  "Metallic Pearl",  { 0.16f, 0.42f, 0.92f, 1.0f } },
            { "British Emerald",  "Deep Lacquer",    { 0.11f, 0.44f, 0.31f, 1.0f } },
            { "Solar Copper",     "Burnt Metallic",  { 0.88f, 0.40f, 0.18f, 1.0f } },
            { "Chalk Ceramic",    "Solid Gloss",     { 0.82f, 0.80f, 0.76f, 1.0f } },
            { "Ultraviolet",      "Chroma Flip",     { 0.48f, 0.24f, 0.76f, 1.0f } },
        }};

        const PaintFinishDescriptor& ActivePaint = kPaintFinishes[Configuration.PaintFinishIndex % 8u];
        char PaintHeader[72] {};
        std::snprintf(PaintHeader, sizeof(PaintHeader), "Paint Finish: %s  |  %s", ActivePaint.Name, ActivePaint.Category);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, PaintHeader,
            332.0f, 74.0f, 13.0f, { 0.94f, 0.96f, 1.00f, 0.95f }, TextHorizontalAlign::Left, 0.2f);

        AppendRowSettingContainer(
            OutBuffer, Typeface, RightCx, 496.0f, RightW, 148.0f,
            "Exterior Clearcoat & Metallic Swatches", ActivePaint.Name);

        for (size_t Idx = 0u; Idx < kPaintFinishes.size(); ++Idx)
        {
            const float SwCx = 392.0f + static_cast<float>(Idx) * 108.0f;
            const float SwCy = 532.0f;
            const HmiTouchCommand SwCmd = static_cast<HmiTouchCommand>(
                static_cast<uint8_t>(HmiTouchCommand::SelectPaintPreset0) + static_cast<uint8_t>(Idx));
            const bool Sel = (Configuration.PaintFinishIndex % 8u) == Idx;
            GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, SwCmd, SwCx, SwCy, 74.0f, 64.0f);

            if (Sel)
            {
                RadialArcParameters Ring {};
                Ring.CenterX       = SwCx;
                Ring.CenterY       = SwCy;
                Ring.InnerRadiusPx = 22.0f;
                Ring.OuterRadiusPx = 25.0f;
                Ring.StartAngleRad = 0.0f;
                Ring.SweepAngleRad = 2.0f * PiConst;
                Ring.StartColor    = { 0.98f, 0.99f, 1.00f, 1.0f };
                Ring.EndColor      = Ring.StartColor;
                ModularGaugeComponents::AppendRadialArc(OutBuffer, Ring);
            }

            PanelBoxParameters Orb {};
            Orb.CenterX        = SwCx;
            Orb.CenterY        = SwCy;
            Orb.WidthPx        = 38.0f;
            Orb.HeightPx       = 38.0f;
            Orb.CornerRadiusPx = 19.0f;
            Orb.PrimaryColor   = kPaintFinishes[Idx].Tint;
            Orb.SecondaryColor = kPaintFinishes[Idx].Tint;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Orb);
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                          3. ANDROID DISCOVER / EDITORIAL MAGAZINE & FEED READER APP
//------------------------------------------------------------------------------------------------------------------------

void CenterConsoleHmiEncoder::EncodeEditorialFeedPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    /*Reading*/,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);
    const uint8_t StoryIdx = Configuration.FeedArticleIndex % 4u;
    const auto&   Article  = kEditorialArticles[StoryIdx];
    const uint8_t StoryBit = static_cast<uint8_t>(1u << StoryIdx);
    const bool    Liked    = (Configuration.FeedLikedMask & StoryBit) != 0u;
    const bool    Saved    = (Configuration.FeedSavedMask & StoryBit) != 0u;

    GraphicalInterfaceWidgets::AppendApplicationTopBar(
        OutBuffer, HitRegions_, Typeface, 28.0f, 48.0f, 1224.0f,
        "Discover", "Personalized engineering & automotive feed",
        Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack, Accent);

    // Left Featured Article Reader Container (x = 28..772, y = 104..648)
    SurfaceContainerDescriptor ArticleSheet {};
    ArticleSheet.CenterX        = 400.0f;
    ArticleSheet.CenterY        = 376.0f;
    ArticleSheet.WidthPx        = 744.0f;
    ArticleSheet.HeightPx       = 544.0f;
    ArticleSheet.CornerRadiusPx = 28.0f;
    ArticleSheet.PrimaryTint    = { 0.094f, 0.112f, 0.156f, 0.98f };
    ArticleSheet.SecondaryTint  = { 0.076f, 0.092f, 0.130f, 0.98f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, ArticleSheet);

    const float CoverHeight = Configuration.FeedReaderExpanded ? 116.0f : 186.0f;
    const float CoverCy     = 104.0f + 16.0f + 0.5f * CoverHeight;
    GraphicalInterfaceWidgets::AppendEditorialCoverIllustration(
        OutBuffer, 400.0f, CoverCy, 712.0f, CoverHeight, StoryIdx, Accent);

    const float MetaY = CoverCy + 0.5f * CoverHeight + 26.0f;
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Article.CategoryTag,
        56.0f, MetaY, 13.0f, Accent, TextHorizontalAlign::Left, 0.3f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Article.ReadTimeTag,
        164.0f, MetaY, 12.5f, { 0.62f, 0.70f, 0.82f, 0.90f }, TextHorizontalAlign::Left, 0.2f);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Article.HeadlineText,
        56.0f, MetaY + 34.0f, 20.5f, { 0.97f, 0.98f, 1.00f, 1.0f }, TextHorizontalAlign::Left, 0.2f);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Article.SummaryLine0,
        56.0f, MetaY + 72.0f, 13.5f, { 0.82f, 0.86f, 0.94f, 0.95f }, TextHorizontalAlign::Left, 0.15f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Article.SummaryLine1,
        56.0f, MetaY + 96.0f, 13.5f, { 0.82f, 0.86f, 0.94f, 0.95f }, TextHorizontalAlign::Left, 0.15f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Article.SummaryLine2,
        56.0f, MetaY + 120.0f, 13.5f, { 0.74f, 0.80f, 0.90f, 0.92f }, TextHorizontalAlign::Left, 0.15f);

    if (Configuration.FeedReaderExpanded)
    {
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Article.ExtendedLine0,
            56.0f, MetaY + 154.0f, 13.0f, { 0.76f, 0.83f, 0.94f, 0.94f }, TextHorizontalAlign::Left, 0.15f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Article.ExtendedLine1,
            56.0f, MetaY + 178.0f, 13.0f, { 0.76f, 0.83f, 0.94f, 0.94f }, TextHorizontalAlign::Left, 0.15f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Article.ExtendedLine2,
            56.0f, MetaY + 202.0f, 13.0f, { 0.76f, 0.83f, 0.94f, 0.94f }, TextHorizontalAlign::Left, 0.15f);
    }

    // Bottom Article Action Capsules (y = 614)
    char LikeBuf[24] {};
    std::snprintf(LikeBuf, sizeof(LikeBuf), Liked ? "Liked  %u" : "Like  %u", Article.BaseLikeCount + (Liked ? 1u : 0u));

    CommandCapsuleDescriptor LikeBtn {};
    LikeBtn.CenterX        = 118.0f;
    LikeBtn.CenterY        = 614.0f;
    LikeBtn.WidthPx        = 124.0f;
    LikeBtn.HeightPx       = 38.0f;
    LikeBtn.LabelText      = LikeBuf;
    LikeBtn.SelectedActive = Liked;
    LikeBtn.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::FeedToggleLike);
    LikeBtn.AccentTint     = { 1.00f, 0.42f, 0.54f, 1.0f };
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::FeedToggleLike, LikeBtn);

    CommandCapsuleDescriptor SaveBtn = LikeBtn;
    SaveBtn.CenterX        = 252.0f;
    SaveBtn.WidthPx        = 116.0f;
    SaveBtn.LabelText      = Saved ? "Saved" : "Bookmark";
    SaveBtn.SelectedActive = Saved;
    SaveBtn.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::FeedToggleBookmark);
    SaveBtn.AccentTint     = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::FeedToggleBookmark, SaveBtn);

    CommandCapsuleDescriptor ReaderBtn = SaveBtn;
    ReaderBtn.CenterX       = 404.0f;
    ReaderBtn.WidthPx       = 152.0f;
    ReaderBtn.LabelText     = Configuration.FeedReaderExpanded ? "Compact view" : "Reader mode";
    ReaderBtn.FilledPrimary = Configuration.FeedReaderExpanded;
    ReaderBtn.HoveredFocus  = (Configuration.HoveredCommand == HmiTouchCommand::FeedToggleReader);
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::FeedToggleReader, ReaderBtn);

    CommandCapsuleDescriptor PrevBtn {};
    PrevBtn.CenterX      = 632.0f;
    PrevBtn.CenterY      = 614.0f;
    PrevBtn.WidthPx      = 56.0f;
    PrevBtn.HeightPx     = 38.0f;
    PrevBtn.LabelText    = "Prev";
    PrevBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::FeedPreviousStory);
    PrevBtn.AccentTint   = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::FeedPreviousStory, PrevBtn);

    CommandCapsuleDescriptor NextBtn = PrevBtn;
    NextBtn.CenterX      = 704.0f;
    NextBtn.LabelText    = "Next";
    NextBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::FeedNextStory);
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::FeedNextStory, NextBtn);

    // Right Column: Directly-Clickable Story Stream (x = 792..1252, y = 104..648)
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Top stories for you",
        798.0f, 120.0f, 15.0f, { 0.88f, 0.92f, 0.98f, 0.96f }, TextHorizontalAlign::Left, 0.2f);

    for (uint8_t Idx = 0u; Idx < 4u; ++Idx)
    {
        const HmiTouchCommand StoryCmd = static_cast<HmiTouchCommand>(
            static_cast<uint8_t>(HmiTouchCommand::FeedSelectStory0) + Idx);
        const float RowCy    = 200.0f + static_cast<float>(Idx) * 126.0f;
        const bool  Selected = (Idx == StoryIdx);
        const bool  Hovered  = (Configuration.HoveredCommand == StoryCmd);

        GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, StoryCmd, 1022.0f, RowCy, 460.0f, 112.0f);

        SurfaceContainerDescriptor StoryTile {};
        StoryTile.CenterX            = 1022.0f;
        StoryTile.CenterY            = RowCy;
        StoryTile.WidthPx            = 460.0f;
        StoryTile.HeightPx           = 112.0f;
        StoryTile.CornerRadiusPx     = 22.0f;
        StoryTile.OutlineThicknessPx = Selected ? 1.6f : (Hovered ? 1.0f : 0.0f);
        StoryTile.PrimaryTint        = Selected
            ? RgbaColor{ 0.13f, 0.18f, 0.28f, 0.98f }
            : (Hovered ? RgbaColor{ 0.12f, 0.15f, 0.22f, 0.98f } : RgbaColor{ 0.095f, 0.114f, 0.158f, 0.96f });
        StoryTile.SecondaryTint      = Selected ? Accent : StoryTile.PrimaryTint;
        StoryTile.ElevatedShadow     = Selected;
        GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, StoryTile);

        GraphicalInterfaceWidgets::AppendEditorialCoverIllustration(
            OutBuffer, 850.0f, RowCy, 86.0f, 80.0f, Idx, Accent);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kEditorialArticles[Idx].CategoryTag,
            908.0f, RowCy - 24.0f, 11.5f, Accent, TextHorizontalAlign::Left, 0.2f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kEditorialArticles[Idx].ShortListTitle,
            908.0f, RowCy + 2.0f, 13.5f, { 0.95f, 0.97f, 1.00f, 1.0f }, TextHorizontalAlign::Left, 0.1f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kEditorialArticles[Idx].ReadTimeTag,
            908.0f, RowCy + 26.0f, 11.5f, { 0.60f, 0.68f, 0.80f, 0.90f }, TextHorizontalAlign::Left, 0.1f);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                           4. GOOGLE PLAY STORE / ANDROID APPLICATION MARKET
//------------------------------------------------------------------------------------------------------------------------

void CenterConsoleHmiEncoder::EncodeApplicationMarketPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    /*Reading*/,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);

    GraphicalInterfaceWidgets::AppendApplicationTopBar(
        OutBuffer, HitRegions_, Typeface, 28.0f, 48.0f, 420.0f, "Play Store", "",
        Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack, Accent);

    GraphicalInterfaceWidgets::AppendSearchFieldCapsule(
        OutBuffer, nullptr, Typeface, HmiTouchCommand::None,
        494.0f, 72.0f, 368.0f, 40.0f, "Search Android apps & games", false);

    // Category Filter Chips on top right
    GraphicalInterfaceWidgets::AppendFilterChip(
        OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::MarketFilterAll,
        796.0f, 72.0f, 144.0f, 38.0f, "Top charts",
        Configuration.MarketCategoryIndex == 0u, Configuration.HoveredCommand == HmiTouchCommand::MarketFilterAll, Accent);
    GraphicalInterfaceWidgets::AppendFilterChip(
        OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::MarketFilterDriving,
        960.0f, 72.0f, 160.0f, 38.0f, "Driving & HUD",
        Configuration.MarketCategoryIndex == 1u, Configuration.HoveredCommand == HmiTouchCommand::MarketFilterDriving, Accent);
    GraphicalInterfaceWidgets::AppendFilterChip(
        OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::MarketFilterMedia,
        1140.0f, 72.0f, 168.0f, 38.0f, "Media & audio",
        Configuration.MarketCategoryIndex == 2u, Configuration.HoveredCommand == HmiTouchCommand::MarketFilterMedia, Accent);

    // Featured Spotlight Banner (x = 28..1252, y = 108..232)
    SurfaceContainerDescriptor Banner {};
    Banner.CenterX        = 640.0f;
    Banner.CenterY        = 170.0f;
    Banner.WidthPx        = 1224.0f;
    Banner.HeightPx       = 124.0f;
    Banner.CornerRadiusPx = 26.0f;
    Banner.PrimaryTint    = { 0.08f, 0.24f, 0.38f, 0.98f };
    Banner.SecondaryTint  = { 0.06f, 0.14f, 0.26f, 0.98f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, Banner);

    SquircleIconDescriptor FeaturedIcon {};
    FeaturedIcon.CenterX     = 94.0f;
    FeaturedIcon.CenterY     = 170.0f;
    FeaturedIcon.DimensionPx = 76.0f;
    FeaturedIcon.Motif       = ApplicationIconMotif::HeadphoneAudio;
    GraphicalInterfaceWidgets::AppendSquircleApplicationIcon(OutBuffer, nullptr, Typeface, HmiTouchCommand::None, FeaturedIcon);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Editors' Choice  |  Spatial Cabin Audio",
        152.0f, 142.0f, 12.5f, { 0.52f, 0.88f, 0.96f, 0.96f }, TextHorizontalAlign::Left, 0.2f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Tidal Lossless HiFi  -  24-bit Studio Masters",
        152.0f, 170.0f, 19.5f, { 0.98f, 0.99f, 1.00f, 1.0f }, TextHorizontalAlign::Left, 0.2f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Stream uncompressed FLAC & Dolby Atmos directly to the 24-channel soundstage.",
        152.0f, 198.0f, 13.0f, { 0.76f, 0.85f, 0.96f, 0.92f }, TextHorizontalAlign::Left, 0.15f);

    const bool Slot1Installed   = (Configuration.MarketInstalledMask & (1u << 1u)) != 0u;
    const bool Slot1Downloading = (Configuration.MarketDownloadingSlot == 1);
    CommandCapsuleDescriptor HeroCta {};
    HeroCta.CenterX       = 1152.0f;
    HeroCta.CenterY       = 170.0f;
    HeroCta.WidthPx       = 136.0f;
    HeroCta.HeightPx      = 42.0f;
    HeroCta.LabelText     = Slot1Downloading ? "Installing..." : (Slot1Installed ? "Open" : "Install");
    HeroCta.FilledPrimary = !Slot1Downloading;
    HeroCta.HoveredFocus  = (Configuration.HoveredCommand == HmiTouchCommand::MarketTriggerSlot1);
    HeroCta.AccentTint    = { 0.36f, 0.88f, 0.68f, 1.0f };
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::MarketTriggerSlot1, HeroCta);

    // 2 Columns x 3 Rows Application Grid (y = 250..648)
    uint32_t VisibleCount = 0u;
    for (uint8_t Slot = 0u; Slot < 6u; ++Slot)
    {
        const auto& Pkg = kMarketPackages[Slot];
        if (Configuration.MarketCategoryIndex != 0u && Pkg.CategoryGroup != Configuration.MarketCategoryIndex)
        {
            continue;
        }

        const uint32_t Col = VisibleCount % 2u;
        const uint32_t Row = VisibleCount / 2u;
        ++VisibleCount;

        const float TileCx = 330.0f + static_cast<float>(Col) * 620.0f;
        const float TileCy = 308.0f + static_cast<float>(Row) * 128.0f;

        SurfaceContainerDescriptor AppBox {};
        AppBox.CenterX        = TileCx;
        AppBox.CenterY        = TileCy;
        AppBox.WidthPx        = 600.0f;
        AppBox.HeightPx       = 112.0f;
        AppBox.CornerRadiusPx = 24.0f;
        AppBox.PrimaryTint    = { 0.095f, 0.114f, 0.158f, 0.96f };
        AppBox.SecondaryTint  = { 0.082f, 0.098f, 0.138f, 0.98f };
        AppBox.ElevatedShadow = false;
        GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, AppBox);

        SquircleIconDescriptor AppIcon {};
        AppIcon.CenterX     = TileCx - 242.0f;
        AppIcon.CenterY     = TileCy;
        AppIcon.DimensionPx = 68.0f;
        AppIcon.Motif       = Pkg.IconMotif;
        GraphicalInterfaceWidgets::AppendSquircleApplicationIcon(OutBuffer, nullptr, Typeface, HmiTouchCommand::None, AppIcon);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Pkg.TitleText,
            TileCx - 190.0f, TileCy - 20.0f, 15.5f, { 0.96f, 0.98f, 1.00f, 1.0f }, TextHorizontalAlign::Left, 0.2f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Pkg.DeveloperText,
            TileCx - 190.0f, TileCy + 4.0f, 12.5f, { 0.64f, 0.72f, 0.84f, 0.92f }, TextHorizontalAlign::Left, 0.15f);

        const bool Installed   = (Configuration.MarketInstalledMask & (1u << Slot)) != 0u;
        const bool Downloading = (Configuration.MarketDownloadingSlot == static_cast<int8_t>(Slot));

        if (Downloading)
        {
            ContinuousSliderDescriptor DlBar {};
            DlBar.CenterX              = TileCx - 92.0f;
            DlBar.CenterY              = TileCy + 30.0f;
            DlBar.TrackWidthPx         = 190.0f;
            DlBar.NormalizedFraction01 = Configuration.MarketDownloadProgress01;
            DlBar.ActiveTrackTint      = { 0.36f, 0.88f, 0.68f, 1.0f };
            GraphicalInterfaceWidgets::AppendContinuousSlider(OutBuffer, DlBar);
        }
        else
        {
            GraphicalInterfaceWidgets::AppendRatingStarGraphic(
                OutBuffer, TileCx - 160.0f, TileCy + 28.0f, 6.2f, { 1.00f, 0.80f, 0.24f, 1.0f });
            ModularGaugeComponents::AppendCharacterRun(
                OutBuffer, Typeface, Pkg.RatingSizeText,
                TileCx - 190.0f, TileCy + 28.0f, 12.0f, { 0.76f, 0.82f, 0.92f, 0.92f }, TextHorizontalAlign::Left, 0.15f);
        }

        const HmiTouchCommand SlotCmd = static_cast<HmiTouchCommand>(
            static_cast<uint8_t>(HmiTouchCommand::MarketTriggerSlot0) + Slot);
        char BtnLabel[20] {};
        if (Downloading)
        {
            std::snprintf(BtnLabel, sizeof(BtnLabel), "%d%%", static_cast<int>(std::lround(Configuration.MarketDownloadProgress01 * 100.0f)));
        }
        else
        {
            std::snprintf(BtnLabel, sizeof(BtnLabel), "%s", Installed ? "Open" : "Install");
        }

        CommandCapsuleDescriptor InstallBtn {};
        InstallBtn.CenterX        = TileCx + 224.0f;
        InstallBtn.CenterY        = TileCy;
        InstallBtn.WidthPx        = 114.0f;
        InstallBtn.HeightPx       = 40.0f;
        InstallBtn.LabelText      = BtnLabel;
        InstallBtn.FilledPrimary  = !Installed && !Downloading;
        InstallBtn.SelectedActive = Installed;
        InstallBtn.HoveredFocus   = (Configuration.HoveredCommand == SlotCmd);
        InstallBtn.AccentTint     = Installed ? Accent : RgbaColor{ 0.36f, 0.88f, 0.68f, 1.0f };
        InstallBtn.TextScalePx    = 13.0f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, SlotCmd, InstallBtn);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                  5. ANDROID GAME CENTER — 3-GAME 3D CONTROLVEHICLE MOTORSPORT SUITE
//------------------------------------------------------------------------------------------------------------------------

void CenterConsoleHmiEncoder::EncodeArcadeRacerPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    /*Reading*/,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);

    // Full-screen 3D ControlVehicle Motorsport Viewport (x = 24..1256, y = 44..652)
    ModularGaugeComponents::AppendStudioMeshViewport(
        OutBuffer, 640.0f, 348.0f, 1232.0f, 608.0f, 22.0f, false, 0.08f);

    // Direct touch zones on the 3 stage columns for instant steering / line selection
    if (!Configuration.ArcadeRoundOver)
    {
        GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::ArcadeSelectLane0, 360.0f, 396.0f, 250.0f, 320.0f);
        GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::ArcadeSelectLane1, 640.0f, 396.0f, 250.0f, 320.0f);
        GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::ArcadeSelectLane2, 920.0f, 396.0f, 250.0f, 320.0f);
    }

    // Floating Matte-Obsidian Game Center Header Bar (y = 54..106)
    SurfaceContainerDescriptor HudOverlay {};
    HudOverlay.CenterX        = 640.0f;
    HudOverlay.CenterY        = 80.0f;
    HudOverlay.WidthPx        = 1196.0f;
    HudOverlay.HeightPx       = 54.0f;
    HudOverlay.CornerRadiusPx = 27.0f;
    HudOverlay.PrimaryTint    = { 0.08f, 0.085f, 0.10f, 0.90f };
    HudOverlay.SecondaryTint  = { 0.05f, 0.055f, 0.07f, 0.94f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, HudOverlay);

    CommandCapsuleDescriptor ExitBtn {};
    ExitBtn.CenterX      = 92.0f;
    ExitBtn.CenterY      = 80.0f;
    ExitBtn.WidthPx      = 82.0f;
    ExitBtn.HeightPx     = 36.0f;
    ExitBtn.LabelText    = "Exit";
    ExitBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack);
    ExitBtn.AccentTint   = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::AndroidNavigateBack, ExitBtn);

    // 3 Playable 3D Motorsport Game Mode Tabs!
    struct GameTab
    {
        ArcadeGameSelection Mode;
        HmiTouchCommand     Cmd;
        const char*         Title;
    };
    static constexpr std::array<GameTab, 3u> kGameTabs {{
        { ArcadeGameSelection::HighwayOutrun,    HmiTouchCommand::ArcadeSelectGameOutrun, "Wangan Outrun" },
        { ArcadeGameSelection::TougeDriftArena,  HmiTouchCommand::ArcadeSelectGameDrift,  "Touge Drift" },
        { ArcadeGameSelection::ParktronicSlalom, HmiTouchCommand::ArcadeSelectGameSlalom, "Slalom Park" },
    }};
    for (size_t Idx = 0u; Idx < kGameTabs.size(); ++Idx)
    {
        const bool Active = (Configuration.ArcadeSelectedGame == kGameTabs[Idx].Mode);
        CommandCapsuleDescriptor Tab {};
        Tab.CenterX        = 244.0f + static_cast<float>(Idx) * 158.0f;
        Tab.CenterY        = 80.0f;
        Tab.WidthPx        = 148.0f;
        Tab.HeightPx       = 36.0f;
        Tab.LabelText      = kGameTabs[Idx].Title;
        Tab.FilledPrimary  = Active;
        Tab.HoveredFocus   = (Configuration.HoveredCommand == kGameTabs[Idx].Cmd);
        Tab.AccentTint     = Accent;
        Tab.TextScalePx    = 11.8f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, kGameTabs[Idx].Cmd, Tab);
    }

    char ScoreBuf[80] {};
    std::snprintf(ScoreBuf, sizeof(ScoreBuf), "Score %u   |   %ux Chain   |   Best %u",
        Configuration.ArcadeScorePoints,
        std::max<uint32_t>(1u, Configuration.ArcadeComboMultiplier),
        Configuration.ArcadeBestPoints);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, ScoreBuf,
        858.0f, 80.0f, 13.5f, { 0.98f, 0.86f, 0.42f, 1.0f }, TextHorizontalAlign::Center, 0.2f);

    // Shield pips on right of Game HUD
    for (uint8_t Sh = 0u; Sh < 3u; ++Sh)
    {
        const bool Intact = (Sh < Configuration.ArcadeShieldCount);
        PanelBoxParameters Pip {};
        Pip.CenterX        = 1142.0f + static_cast<float>(Sh) * 30.0f;
        Pip.CenterY        = 80.0f;
        Pip.WidthPx        = 22.0f;
        Pip.HeightPx       = 11.0f;
        Pip.CornerRadiusPx = 5.5f;
        Pip.PrimaryColor   = Intact ? Accent : RgbaColor{ 0.22f, 0.24f, 0.28f, 0.7f };
        Pip.SecondaryColor = Pip.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Pip);
    }

    // Live Mode-Specific Precision Telemetry Overlay + Event Callouts
    if (Configuration.ArcadeSelectedGame == ArcadeGameSelection::HighwayOutrun)
    {
        const float ArcadeSpeed = (Configuration.ArcadeBoostRemainingSec > 0.0f) ? 298.0f : 214.0f;
        GraphicalInterfaceWidgets::AppendFeatherCrescentSpeedo(
            OutBuffer, Typeface, 128.0f, 206.0f, 72.0f, ArcadeSpeed, 320.0f,
            std::clamp(0.35f + Configuration.ArcadeBoostRemainingSec * 0.26f, 0.0f, 1.0f), Accent);
        if (Configuration.ArcadeNearMissFlashSec > 0.0f)
        {
            ModularGaugeComponents::AppendCharacterRun(
                OutBuffer, Typeface, "NEAR MISS SLIPSTREAM  +250!",
                640.0f, 140.0f, 18.0f, Accent, TextHorizontalAlign::Center, 0.3f);
        }
    }
    else if (Configuration.ArcadeSelectedGame == ArcadeGameSelection::TougeDriftArena)
    {
        char DriftHud[64] {};
        std::snprintf(DriftHud, sizeof(DriftHud), "Slip Angle %d deg   |   Apex Zone %u / 4",
            static_cast<int>(std::lround(Configuration.ArcadeDriftSlipDeg)),
            static_cast<unsigned>((Configuration.ArcadeDriftTargetZone % 4u) + 1u));
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, DriftHud,
            640.0f, 134.0f, 15.5f, { 0.96f, 0.97f, 1.0f, 0.95f }, TextHorizontalAlign::Center, 0.2f);
        if (Configuration.ArcadeNearMissFlashSec > 0.0f)
        {
            ModularGaugeComponents::AppendCharacterRun(
                OutBuffer, Typeface, "APEX CLIPPING ZONE  +350!",
                640.0f, 162.0f, 18.0f, Accent, TextHorizontalAlign::Center, 0.3f);
        }
    }
    else
    {
        GraphicalInterfaceWidgets::AppendUltrasonicParkRadar(
            OutBuffer, 122.0f, 224.0f, 76.0f,
            Configuration.ArcadeSlalomFrontProx01, Configuration.ArcadeSlalomRearProx01, true, Accent);
        char StageHud[64] {};
        static constexpr std::array<const char*, 3u> kStageNames {{
            "Stage 1: Laser Chicane  ->  Target Bay",
            "Stage 2: Twin-Pylon Alley  ->  Target Bay",
            "Stage 3: Hairpin Dock  ->  Target Bay"
        }};
        std::snprintf(StageHud, sizeof(StageHud), "%s", kStageNames[Configuration.ArcadeSlalomStageIndex % 3u]);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, StageHud,
            640.0f, 134.0f, 15.0f, { 0.95f, 0.97f, 1.0f, 0.95f }, TextHorizontalAlign::Center, 0.2f);
        if (Configuration.ArcadeNearMissFlashSec > 0.0f)
        {
            ModularGaugeComponents::AppendCharacterRun(
                OutBuffer, Typeface, "PERFECT BAY PARK  +1000!",
                640.0f, 162.0f, 18.5f, { 0.34f, 0.94f, 0.68f, 1.0f }, TextHorizontalAlign::Center, 0.3f);
        }
    }

    // Bottom Tactile Game Controls
    CommandCapsuleDescriptor LeftPad {};
    LeftPad.CenterX      = 144.0f;
    LeftPad.CenterY      = 612.0f;
    LeftPad.WidthPx      = 156.0f;
    LeftPad.HeightPx     = 44.0f;
    LeftPad.LabelText    = (Configuration.ArcadeSelectedGame == ArcadeGameSelection::TougeDriftArena) ? "< Tighten line" : "< Steer left";
    LeftPad.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::ArcadeSteerLeft);
    LeftPad.AccentTint   = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ArcadeSteerLeft, LeftPad);

    if (Configuration.ArcadeSelectedGame == ArcadeGameSelection::ParktronicSlalom)
    {
        CommandCapsuleDescriptor GearPad = LeftPad;
        GearPad.CenterX        = 842.0f;
        GearPad.WidthPx        = 148.0f;
        GearPad.LabelText      = Configuration.ArcadeSlalomReverseGear ? "Gear: Reverse" : "Gear: Drive";
        GearPad.SelectedActive = Configuration.ArcadeSlalomReverseGear;
        GearPad.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::ArcadeToggleGearReverse);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ArcadeToggleGearReverse, GearPad);
    }

    CommandCapsuleDescriptor ActionPad = LeftPad;
    ActionPad.CenterX       = 1002.0f;
    ActionPad.WidthPx       = 148.0f;
    ActionPad.LabelText     = (Configuration.ArcadeSelectedGame == ArcadeGameSelection::TougeDriftArena)
        ? ((Configuration.ArcadeBoostRemainingSec > 0.0f) ? "Angle Kick!" : "Drift Kick")
        : ((Configuration.ArcadeSelectedGame == ArcadeGameSelection::ParktronicSlalom)
            ? "Pulse Throttle"
            : ((Configuration.ArcadeBoostRemainingSec > 0.0f) ? "Nitro active!" : "Twin Nitro"));
    ActionPad.FilledPrimary = true;
    ActionPad.HoveredFocus  = (Configuration.HoveredCommand == HmiTouchCommand::ArcadeTriggerBoost);
    ActionPad.AccentTint    = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ArcadeTriggerBoost, ActionPad);

    CommandCapsuleDescriptor RightPad = LeftPad;
    RightPad.CenterX      = 1164.0f;
    RightPad.WidthPx      = 152.0f;
    RightPad.LabelText    = (Configuration.ArcadeSelectedGame == ArcadeGameSelection::TougeDriftArena) ? "Swing wide >" : "Steer right >";
    RightPad.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::ArcadeSteerRight);
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ArcadeSteerRight, RightPad);

    if (Configuration.ArcadeRoundOver)
    {
        SurfaceContainerDescriptor Modal {};
        Modal.CenterX        = 640.0f;
        Modal.CenterY        = 356.0f;
        Modal.WidthPx        = 440.0f;
        Modal.HeightPx       = 228.0f;
        Modal.CornerRadiusPx = 28.0f;
        Modal.PrimaryTint    = { 0.10f, 0.105f, 0.125f, 0.98f };
        Modal.SecondaryTint  = { 0.06f, 0.065f, 0.080f, 0.99f };
        GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, Modal);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Session complete",
            640.0f, 294.0f, 22.0f, { 0.98f, 0.99f, 1.00f, 1.0f }, TextHorizontalAlign::Center, 0.2f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, ScoreBuf,
            640.0f, 336.0f, 14.0f, { 0.84f, 0.86f, 0.92f, 0.95f }, TextHorizontalAlign::Center, 0.2f);

        CommandCapsuleDescriptor PlayAgainBtn {};
        PlayAgainBtn.CenterX       = 640.0f;
        PlayAgainBtn.CenterY       = 408.0f;
        PlayAgainBtn.WidthPx       = 196.0f;
        PlayAgainBtn.HeightPx      = 46.0f;
        PlayAgainBtn.LabelText     = "Play again";
        PlayAgainBtn.FilledPrimary = true;
        PlayAgainBtn.HoveredFocus  = (Configuration.HoveredCommand == HmiTouchCommand::ArcadePlayAgain);
        PlayAgainBtn.AccentTint    = Accent;
        PlayAgainBtn.TextScalePx   = 15.0f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ArcadePlayAgain, PlayAgainBtn);
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                      6. ANDROID RECENTS MULTITASKING APP SWITCHER (▢ BUTTON)
//------------------------------------------------------------------------------------------------------------------------

void CenterConsoleHmiEncoder::EncodeRecentAppsOverviewPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    /*Reading*/,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Recent applications",
        64.0f, 78.0f, 19.0f, { 0.95f, 0.97f, 1.00f, 1.0f }, TextHorizontalAlign::Left, 0.2f);

    struct RecentEntry
    {
        ApplicationIconMotif Motif;
        const char*          Title;
        const char*          Caption;
        HmiTouchCommand      Command;
    };
    static constexpr std::array<RecentEntry, 4u> kRecents {{
        { ApplicationIconMotif::VehicleSliders,  "Car settings", "Lights, Air Suspension & Seats", HmiTouchCommand::LaunchCarCustomizerApp },
        { ApplicationIconMotif::EditorialLayers, "Discover",     "800V Inverter & Aero Magazine",  HmiTouchCommand::LaunchEditorialFeedApp },
        { ApplicationIconMotif::PrismMarket,     "Play Store",   "6 automotive apps & updates",    HmiTouchCommand::LaunchApplicationMarket },
        { ApplicationIconMotif::ArcadeGamepad,   "Apex GT Rush", "60-FPS 3-lane highway racer",    HmiTouchCommand::LaunchArcadeGameApp },
    }};

    for (size_t Idx = 0u; Idx < kRecents.size(); ++Idx)
    {
        const float Cx      = 186.0f + static_cast<float>(Idx) * 302.0f;
        const float Cy      = 338.0f;
        const bool  Hovered = (Configuration.HoveredCommand == kRecents[Idx].Command);

        GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, kRecents[Idx].Command, Cx, Cy, 276.0f, 388.0f);

        SquircleIconDescriptor HeaderIcon {};
        HeaderIcon.CenterX     = Cx - 106.0f;
        HeaderIcon.CenterY     = 136.0f;
        HeaderIcon.DimensionPx = 36.0f;
        HeaderIcon.Motif       = kRecents[Idx].Motif;
        GraphicalInterfaceWidgets::AppendSquircleApplicationIcon(OutBuffer, nullptr, Typeface, HmiTouchCommand::None, HeaderIcon);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kRecents[Idx].Title,
            Cx - 76.0f, 136.0f, 14.5f, { 0.95f, 0.97f, 1.00f, 1.0f }, TextHorizontalAlign::Left, 0.2f);

        SurfaceContainerDescriptor PreviewSheet {};
        PreviewSheet.CenterX            = Cx;
        PreviewSheet.CenterY            = 358.0f;
        PreviewSheet.WidthPx            = 276.0f;
        PreviewSheet.HeightPx           = 356.0f;
        PreviewSheet.CornerRadiusPx     = 26.0f;
        PreviewSheet.OutlineThicknessPx = Hovered ? 1.8f : 0.0f;
        PreviewSheet.PrimaryTint        = { 0.10f, 0.12f, 0.18f, 0.96f };
        PreviewSheet.SecondaryTint      = Hovered ? Accent : RgbaColor{ 0.07f, 0.09f, 0.14f, 0.98f };
        GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, PreviewSheet);

        GraphicalInterfaceWidgets::AppendEditorialCoverIllustration(
            OutBuffer, Cx, 316.0f, 244.0f, 210.0f, static_cast<uint8_t>(Idx), Accent);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kRecents[Idx].Caption,
            Cx, 468.0f, 12.5f, { 0.72f, 0.80f, 0.92f, 0.92f }, TextHorizontalAlign::Center, 0.15f);
    }

    CommandCapsuleDescriptor ClearBtn {};
    ClearBtn.CenterX      = 640.0f;
    ClearBtn.CenterY      = 598.0f;
    ClearBtn.WidthPx      = 148.0f;
    ClearBtn.HeightPx     = 42.0f;
    ClearBtn.LabelText    = "Home screen";
    ClearBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::OpenAppLauncherGrid);
    ClearBtn.AccentTint   = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::OpenAppLauncherGrid, ClearBtn);
}

//------------------------------------------------------------------------------------------------------------------------
//                      6B. 3-COLUMN MESSENGER CONVERSATION, GROUP CALL & SHARED GALLERY APP
//------------------------------------------------------------------------------------------------------------------------

void CenterConsoleHmiEncoder::EncodeMessagingChatPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    /*Reading*/,
    const HmiInteractiveConfiguration& Configuration)
{
    static constexpr std::array<RgbaColor, 5u> kConversationTints {{
        { 0.00f, 0.518f, 1.00f, 1.0f },  // 0: Messenger Azure Blue (#0084FF)
        { 0.95f, 0.35f,  0.16f, 1.0f },  // 1: Obsidian Ember
        { 0.545f, 0.361f, 0.965f, 1.0f },// 2: Royal Violet
        { 0.063f, 0.725f, 0.506f, 1.0f },// 3: Emerald Mint
        { 0.925f, 0.282f, 0.600f, 1.0f },// 4: Rose Coral
    }};
    const RgbaColor ChatAccent = kConversationTints[Configuration.MessengerAccentTintIndex % kConversationTints.size()];
    const bool      LightTheme = Configuration.MessengerLightTheme;

    const RgbaColor SurfaceBg      = LightTheme ? RgbaColor{ 0.988f, 0.990f, 0.995f, 1.0f } : RgbaColor{ 0.141f, 0.145f, 0.153f, 1.0f };
    const RgbaColor TopStripBg     = LightTheme ? RgbaColor{ 0.957f, 0.962f, 0.974f, 1.0f } : RgbaColor{ 0.120f, 0.124f, 0.132f, 1.0f };
    const RgbaColor HairlineTint   = LightTheme ? RgbaColor{ 0.10f, 0.12f, 0.16f, 0.09f }   : RgbaColor{ 0.92f, 0.94f, 0.98f, 0.07f };
    const RgbaColor PrimaryText    = LightTheme ? RgbaColor{ 0.10f, 0.11f, 0.13f, 0.98f }   : RgbaColor{ 0.95f, 0.96f, 0.98f, 0.98f };
    const RgbaColor MutedText      = LightTheme ? RgbaColor{ 0.42f, 0.45f, 0.50f, 0.90f }   : RgbaColor{ 0.58f, 0.60f, 0.65f, 0.88f };
    const RgbaColor SubtleText     = LightTheme ? RgbaColor{ 0.52f, 0.55f, 0.60f, 0.85f }   : RgbaColor{ 0.46f, 0.48f, 0.53f, 0.85f };
    const RgbaColor IncomingFill   = LightTheme ? RgbaColor{ 0.894f, 0.902f, 0.922f, 1.0f } : RgbaColor{ 0.227f, 0.231f, 0.239f, 1.0f };
    const RgbaColor IncomingText   = LightTheme ? RgbaColor{ 0.11f, 0.12f, 0.14f, 0.98f }   : RgbaColor{ 0.89f, 0.90f, 0.93f, 0.96f };
    const RgbaColor ButtonFill     = LightTheme ? RgbaColor{ 0.925f, 0.935f, 0.952f, 1.0f } : RgbaColor{ 0.200f, 0.206f, 0.216f, 1.0f };
    const RgbaColor InputWellFill  = LightTheme ? RgbaColor{ 0.935f, 0.942f, 0.958f, 1.0f } : RgbaColor{ 0.192f, 0.198f, 0.208f, 1.0f };
    const RgbaColor RowSelectFill  = LightTheme
        ? RgbaColor{ ChatAccent.Red, ChatAccent.Green, ChatAccent.Blue, 0.10f }
        : RgbaColor{ 1.0f, 1.0f, 1.0f, 0.045f };

    // Main 3-Column Application Container (x = 14..1266, y = 38..658)
    PanelBoxParameters WindowBox {};
    WindowBox.CenterX        = 640.0f;
    WindowBox.CenterY        = 348.0f;
    WindowBox.WidthPx        = 1252.0f;
    WindowBox.HeightPx       = 620.0f;
    WindowBox.CornerRadiusPx = 16.0f;
    WindowBox.PrimaryColor   = SurfaceBg;
    WindowBox.SecondaryColor = SurfaceBg;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, WindowBox);

    OutBuffer.PushClipRegion({ 14.0f, 38.0f, 1266.0f, 658.0f });

    // Top Application Header Bar (y = 38..80)
    PanelBoxParameters HeaderBar {};
    HeaderBar.CenterX        = 640.0f;
    HeaderBar.CenterY        = 59.0f;
    HeaderBar.WidthPx        = 1252.0f;
    HeaderBar.HeightPx       = 42.0f;
    HeaderBar.CornerRadiusPx = 0.0f;
    HeaderBar.PrimaryColor   = TopStripBg;
    HeaderBar.SecondaryColor = TopStripBg;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, HeaderBar);

    // Structural 1 px Hairlines (Header bottom + Left/Center + Center/Right + Composer top)
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 14.0f,  80.0f,  1266.0f, 80.0f,  1.0f, HairlineTint, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 286.0f, 80.0f,  286.0f,  658.0f, 1.0f, HairlineTint, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 964.0f, 80.0f,  964.0f,  658.0f, 1.0f, HairlineTint, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 286.0f, 600.0f, 964.0f,  600.0f, 1.0f, HairlineTint, 0.0f);

    // Top-Left Messenger Brand Icon (clickable back to Home)
    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::AndroidNavigateBack, 44.0f, 59.0f, 44.0f, 36.0f);
    GraphicalInterfaceWidgets::AppendMessengerBrandSymbol(OutBuffer, 44.0f, 58.0f, 12.5f, ChatAccent);

    // Top Search Magnifier + "Search..."
    RadialArcParameters SearchLens {};
    SearchLens.CenterX       = 358.0f;
    SearchLens.CenterY       = 57.5f;
    SearchLens.InnerRadiusPx = 4.4f;
    SearchLens.OuterRadiusPx = 5.8f;
    SearchLens.StartAngleRad = 0.0f;
    SearchLens.SweepAngleRad = 2.0f * PiConst;
    SearchLens.StartColor    = MutedText;
    SearchLens.EndColor      = MutedText;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, SearchLens);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 362.0f, 61.5f, 366.5f, 66.0f, 1.4f, MutedText, 0.5f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Search...", 378.0f, 59.0f, 11.2f, MutedText, TextHorizontalAlign::Left, 0.15f);

    // Top-Right Settings Gear Disc + Active User Portrait
    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::MessengerCycleAccentTint, 1196.0f, 59.0f, 34.0f, 34.0f);
    PanelBoxParameters GearCircle {};
    GearCircle.CenterX = 1196.0f; GearCircle.CenterY = 59.0f; GearCircle.WidthPx = 27.0f; GearCircle.HeightPx = 27.0f; GearCircle.CornerRadiusPx = 13.5f;
    GearCircle.PrimaryColor = ButtonFill; GearCircle.SecondaryColor = ButtonFill;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, GearCircle);
    RadialArcParameters GearAxle = SearchLens;
    GearAxle.CenterX = 1196.0f; GearAxle.CenterY = 59.0f; GearAxle.InnerRadiusPx = 3.2f; GearAxle.OuterRadiusPx = 4.8f;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, GearAxle);
    for (int Sp = 0; Sp < 6; ++Sp)
    {
        const float Ang = static_cast<float>(Sp) * (PiConst / 3.0f);
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer,
            1196.0f + std::cos(Ang) * 4.5f, 59.0f + std::sin(Ang) * 4.5f,
            1196.0f + std::cos(Ang) * 7.2f, 59.0f + std::sin(Ang) * 7.2f,
            1.4f, MutedText, 0.4f);
    }
    GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 1236.0f, 59.0f, 13.5f, 0u, true, TopStripBg);

    //--------------------------------------------------------------------------------------------------------------------
    // COLUMN 1: CONVERSATION DIRECTORY SIDEBAR (x = 14..286)
    //--------------------------------------------------------------------------------------------------------------------
    // Special Row: New Message Requests (clustered 3-avatar + violet "6" count indicator)
    GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 44.0f, 104.0f, 9.5f, 2u, false, SurfaceBg);
    GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 35.0f, 116.0f, 9.5f, 6u, false, SurfaceBg);
    PanelBoxParameters ReqDisc {};
    ReqDisc.CenterX = 51.0f; ReqDisc.CenterY = 116.0f; ReqDisc.WidthPx = 19.0f; ReqDisc.HeightPx = 19.0f; ReqDisc.CornerRadiusPx = 9.5f;
    ReqDisc.PrimaryColor = { 0.49f, 0.36f, 0.98f, 1.0f }; ReqDisc.SecondaryColor = ReqDisc.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, ReqDisc);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "6", 51.0f, 116.0f, 9.0f, { 1.0f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "New Message Requests", 72.0f, 105.0f, 10.6f, PrimaryText, TextHorizontalAlign::Left, 0.1f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "From Jane and Jenna",  72.0f, 119.0f, 9.2f,  MutedText,   TextHorizontalAlign::Left, 0.1f);

    struct ThreadDescriptor
    {
        const char* Title;
        const char* FullTitle;
        const char* Preview;
        uint32_t    AvatarA;
        uint32_t    AvatarB;
        bool        GroupThread;
        bool        OnlineActive;
        const char* IncomingTop;
        const char* IncomingMid0;
        const char* IncomingMid1;
        const char* IncomingMid2;
    };
    static constexpr std::array<ThreadDescriptor, 8u> kThreads {{
        { "iOS Team",            "iOS Cockpit Team",     "Jordan sent a video - 20m",     5u, 4u, true,  true,
          "Did everyone pull the latest CarPlay shader branch?",
          "Pushed the 120Hz scroll physics update before standup.",
          "Latency dropped under 15 microseconds on the bench rig.",
          "Let me know once QA signs off on the dark mode tokens!" },
        { "Madison Jones",       "Madison Jones",        "What time was our mee... - 20m",1u, 1u, false, true,
          "Morning! Are we still meeting at Blue Bottle?",
          "Bringing the leather & obsidian trim samples for review.",
          "Parking deck B has two EV chargers open near the lift.",
          "Text me when you arrive!" },
        { "Miguel Cohen",        "Miguel Cohen",         "Hey rachel! Was great... - 20m",3u, 3u, false, false,
          "Hey! Great catching up at the design studio yesterday.",
          "Sent over the lossless acoustic impulse stems.",
          "Try them on the 24-channel cabin soundstage preset.",
          "Let's grab tacos this Friday!" },
        { "Alamos Apartment",    "Los Alamos Apartment", "Tina: Up for dinner to... - 20m",0u, 1u, true,  true,
          "Hey, so I can grab the couch keys today???",
          "Droppin' bags off at home before my night shift - let me know",
          "if the garage gate is open so we can unload the studio gear.",
          "Wanna check out the terrace too, could you buzz me in?" },
        { "Lea Nor",             "Lea Nor",              "Did Sarah ever reach... - 20m", 2u, 2u, false, true,
          "Did Sarah ever reach out about the weekend coastal drive?",
          "Weather along Highway 1 looks crystal clear all Saturday.",
          "Thinking sunrise coffee in Malibu then lunch in Carmel.",
          "Count me in if you're taking the Grand Tourer!" },
        { "Jordan Smith",        "Jordan Smith",         "Jordan sent a video - 20m",     7u, 7u, false, false,
          "Check out the onboard telemetry clip from Turn 8!",
          "Air suspension in Track -25 mm held 1.24g flat.",
          "Zero body roll through the entire chicane sequence.",
          "Uploading the 4K dashcam clip to Shared Photos now." },
        { "Sunday Brunch Group", "Sunday Brunch Group",  "Jenna: So excited to... - 20m", 6u, 1u, true,  true,
          "Reservation confirmed for 11:15am on the sunlit patio!",
          "Jenna is bringing artisan sourdough & cold brew.",
          "Valet stand is right on Beethovenstr. 4 by the fountain.",
          "See everybody Sunday morning!" },
        { "Jared Ebere",         "Jared Ebere",          "First to do it - 20m",          4u, 4u, false, true,
          "First to hit 5,000 pts on Touge Drift Arena!",
          "Holding a 42-degree slip angle through all four zones.",
          "Bet you can't beat my 6x combo chain tonight.",
          "Send a screenshot if you top the leaderboard!" },
    }};

    const uint8_t SelIdx = Configuration.MessengerSelectedThread % kThreads.size();
    const auto&   Active = kThreads[SelIdx];

    for (size_t Idx = 0u; Idx < kThreads.size(); ++Idx)
    {
        const float RowCy   = 158.0f + static_cast<float>(Idx) * 51.0f;
        const bool  Selected= (Idx == SelIdx);
        const auto  RowCmd  = static_cast<HmiTouchCommand>(
            static_cast<uint8_t>(HmiTouchCommand::MessengerSelectThread0) + Idx);

        GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, RowCmd, 150.0f, RowCy, 264.0f, 48.0f);

        if (Selected || Configuration.HoveredCommand == RowCmd)
        {
            PanelBoxParameters RowHi {};
            RowHi.CenterX        = 152.0f;
            RowHi.CenterY        = RowCy;
            RowHi.WidthPx        = 264.0f;
            RowHi.HeightPx       = 46.0f;
            RowHi.CornerRadiusPx = 8.0f;
            RowHi.PrimaryColor   = RowSelectFill;
            RowHi.SecondaryColor = RowSelectFill;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, RowHi);
        }
        if (Selected)
        {
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, 19.0f, RowCy - 18.0f, 19.0f, RowCy + 18.0f, 3.0f, ChatAccent, 1.5f);
        }

        const RgbaColor AvatarCut = Selected
            ? (LightTheme ? RgbaColor{ 0.92f, 0.95f, 0.99f, 1.0f } : RgbaColor{ 0.18f, 0.19f, 0.20f, 1.0f })
            : SurfaceBg;
        if (kThreads[Idx].GroupThread)
        {
            GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 38.0f, RowCy, 12.5f, kThreads[Idx].AvatarA, false, AvatarCut);
            GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 53.0f, RowCy, 12.5f, kThreads[Idx].AvatarB, kThreads[Idx].OnlineActive, AvatarCut);
        }
        else
        {
            GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 44.0f, RowCy, 15.5f, kThreads[Idx].AvatarA, kThreads[Idx].OnlineActive, AvatarCut);
        }

        const float TextLeftX = kThreads[Idx].GroupThread ? 74.0f : 70.0f;
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kThreads[Idx].Title,
            TextLeftX, RowCy - 7.0f, 10.8f, PrimaryText, TextHorizontalAlign::Left, 0.1f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kThreads[Idx].Preview,
            TextLeftX, RowCy + 8.0f, 9.1f, Selected ? PrimaryText : MutedText, TextHorizontalAlign::Left, 0.08f);
    }

    // Bottom-Left Light/Dark Mode Crescent Toggle + Tooltip Capsule
    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::MessengerToggleLightTheme, 58.0f, 622.0f, 86.0f, 52.0f);
    PanelBoxParameters ModeTip {};
    ModeTip.CenterX = 58.0f; ModeTip.CenterY = 608.0f; ModeTip.WidthPx = 80.0f; ModeTip.HeightPx = 22.0f; ModeTip.CornerRadiusPx = 11.0f;
    ModeTip.PrimaryColor   = LightTheme ? RgbaColor{ 0.16f, 0.17f, 0.20f, 0.94f } : RgbaColor{ 0.10f, 0.105f, 0.115f, 0.96f };
    ModeTip.SecondaryColor = ModeTip.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, ModeTip);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, LightTheme ? "Dark Mode" : "Light Mode",
        58.0f, 608.0f, 8.8f, { 0.96f, 0.97f, 0.99f, 0.96f }, TextHorizontalAlign::Center, 0.1f);

    // Golden crescent moon icon
    PanelBoxParameters MoonOuter {};
    MoonOuter.CenterX = 42.0f; MoonOuter.CenterY = 636.0f; MoonOuter.WidthPx = 14.0f; MoonOuter.HeightPx = 14.0f; MoonOuter.CornerRadiusPx = 7.0f;
    MoonOuter.PrimaryColor = { 0.98f, 0.80f, 0.16f, 1.0f }; MoonOuter.SecondaryColor = MoonOuter.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, MoonOuter);
    PanelBoxParameters MoonCut = MoonOuter;
    MoonCut.CenterX = 45.5f; MoonCut.CenterY = 633.5f; MoonCut.WidthPx = 11.5f; MoonCut.HeightPx = 11.5f; MoonCut.CornerRadiusPx = 5.75f;
    MoonCut.PrimaryColor = SurfaceBg; MoonCut.SecondaryColor = SurfaceBg;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, MoonCut);

    // Vibrant Circular (+) New-Message Button at bottom-center of left sidebar
    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::MessengerSendQuickMessage, 150.0f, 616.0f, 52.0f, 52.0f);
    PanelBoxParameters NewMsgCircle {};
    NewMsgCircle.CenterX = 150.0f; NewMsgCircle.CenterY = 616.0f; NewMsgCircle.WidthPx = 44.0f; NewMsgCircle.HeightPx = 44.0f; NewMsgCircle.CornerRadiusPx = 22.0f;
    NewMsgCircle.HaloRadiusPx = (Configuration.HoveredCommand == HmiTouchCommand::MessengerSendQuickMessage) ? 8.0f : 3.0f;
    NewMsgCircle.PrimaryColor = ChatAccent; NewMsgCircle.SecondaryColor = ChatAccent;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, NewMsgCircle);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 142.5f, 616.0f, 157.5f, 616.0f, 1.8f, { 1.0f, 1.0f, 1.0f, 1.0f }, 0.8f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 150.0f, 608.5f, 150.0f, 623.5f, 1.8f, { 1.0f, 1.0f, 1.0f, 1.0f }, 0.8f);

    //--------------------------------------------------------------------------------------------------------------------
    // COLUMN 2: ACTIVE CONVERSATION STREAM & INPUT BAR (x = 286..964)
    //--------------------------------------------------------------------------------------------------------------------
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Active.Title,
        312.0f, 108.0f, 16.5f, PrimaryText, TextHorizontalAlign::Left, 0.15f);

    if (Configuration.MessengerVoiceCallActive || Configuration.MessengerVideoCallActive)
    {
        const int CallSec = static_cast<int>(Configuration.MessengerCallTimerSec);
        char CallText[48] {};
        std::snprintf(
            CallText, sizeof(CallText), "%s  %02d:%02d",
            Configuration.MessengerVideoCallActive ? "HD Video Live" : "Voice Call",
            (CallSec / 60) % 60, CallSec % 60);
        PanelBoxParameters CallBanner {};
        CallBanner.CenterX = 636.0f; CallBanner.CenterY = 108.0f; CallBanner.WidthPx = 168.0f; CallBanner.HeightPx = 26.0f; CallBanner.CornerRadiusPx = 13.0f;
        CallBanner.PrimaryColor = { 0.12f, 0.72f, 0.42f, 0.95f }; CallBanner.SecondaryColor = CallBanner.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, CallBanner);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, CallText, 636.0f, 108.0f, 10.2f, { 1.0f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center);
    }

    // Sub-header overlapping participant discs + (+) button
    GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 882.0f, 108.0f, 13.0f, Active.AvatarA, false, SurfaceBg);
    if (Active.GroupThread)
    {
        GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 904.0f, 108.0f, 13.0f, Active.AvatarB, false, SurfaceBg);
    }
    PanelBoxParameters AddParticipant {};
    AddParticipant.CenterX = 930.0f; AddParticipant.CenterY = 108.0f; AddParticipant.WidthPx = 26.0f; AddParticipant.HeightPx = 26.0f; AddParticipant.CornerRadiusPx = 13.0f;
    AddParticipant.PrimaryColor = ButtonFill; AddParticipant.SecondaryColor = ButtonFill;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, AddParticipant);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 925.5f, 108.0f, 934.5f, 108.0f, 1.3f, MutedText, 0.4f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 930.0f, 103.5f, 930.0f, 112.5f, 1.3f, MutedText, 0.4f);

    // Clipped Message Stream Area (y = 132..596)
    OutBuffer.PushClipRegion({ 290.0f, 132.0f, 960.0f, 596.0f });

    const float ScrollShiftY = (Configuration.MessengerSentMessageCount > 0u) ? -58.0f : 0.0f;

    auto AppendBubbleBox = [&](float LeftX, float CenterY, float Width, float Height, RgbaColor Fill)
    {
        PanelBoxParameters Bub {};
        Bub.CenterX        = LeftX + 0.5f * Width;
        Bub.CenterY        = CenterY;
        Bub.WidthPx        = Width;
        Bub.HeightPx       = Height;
        Bub.CornerRadiusPx = 15.0f;
        Bub.PrimaryColor   = Fill;
        Bub.SecondaryColor = Fill;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Bub);
    };

    // 1. Top partially scrolled incoming teaser bubble (exact match to reference top edge!)
    AppendBubbleBox(342.0f, 137.0f + ScrollShiftY, 326.0f, 30.0f, IncomingFill);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Active.IncomingTop,
        358.0f, 138.0f + ScrollShiftY, 9.6f, IncomingText, TextHorizontalAlign::Left, 0.06f);

    // 2. Incoming 3-line message cluster + sender portrait + "Message seen 1:22pm"
    AppendBubbleBox(342.0f, 194.0f + ScrollShiftY, 488.0f, 66.0f, IncomingFill);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, Active.IncomingMid0, 358.0f, 176.0f + ScrollShiftY, 9.6f, IncomingText, TextHorizontalAlign::Left, 0.06f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, Active.IncomingMid1, 358.0f, 194.0f + ScrollShiftY, 9.6f, IncomingText, TextHorizontalAlign::Left, 0.06f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, Active.IncomingMid2, 358.0f, 212.0f + ScrollShiftY, 9.6f, IncomingText, TextHorizontalAlign::Left, 0.06f);
    GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 316.0f, 220.0f + ScrollShiftY, 12.0f, Active.AvatarB, false, SurfaceBg);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Message seen 1:22pm", 342.0f, 241.0f + ScrollShiftY, 8.8f, SubtleText, TextHorizontalAlign::Left, 0.08f);

    // 3. Outgoing 2-bubble stacked group in vibrant ChatAccent (#0084FF) + user portrait + "Message seen 1:28pm"
    const RgbaColor OutWhite { 0.99f, 0.995f, 1.0f, 1.0f };
    AppendBubbleBox(486.0f, 278.0f + ScrollShiftY, 428.0f, 34.0f, ChatAccent);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Grabbing espresso & fresh supplies on my way back now",
        504.0f, 278.0f + ScrollShiftY, 9.6f, OutWhite, TextHorizontalAlign::Left, 0.06f);

    AppendBubbleBox(412.0f, 330.0f + ScrollShiftY, 502.0f, 52.0f, ChatAccent);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "All set for tonight, been getting the apartment ready all afternoon",
        430.0f, 321.0f + ScrollShiftY, 9.6f, OutWhite, TextHorizontalAlign::Left, 0.06f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "I'll buzz you right in, just let me know when you pull up outside",
        430.0f, 339.0f + ScrollShiftY, 9.6f, OutWhite, TextHorizontalAlign::Left, 0.06f);
    GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 936.0f, 348.0f + ScrollShiftY, 12.0f, 0u, false, SurfaceBg);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Message seen 1:28pm", 912.0f, 369.0f + ScrollShiftY, 8.8f, SubtleText, TextHorizontalAlign::Right, 0.08f);

    // 4. Second Incoming 3-line bubble + sender portrait + "Message seen 1:45pm"
    AppendBubbleBox(342.0f, 424.0f + ScrollShiftY, 456.0f, 66.0f, IncomingFill);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Too many crates of vinyl records in the trunk right now,",
        358.0f, 406.0f + ScrollShiftY, 9.6f, IncomingText, TextHorizontalAlign::Left, 0.06f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "parked right beside the silver coupe in visitor bay four.",
        358.0f, 424.0f + ScrollShiftY, 9.6f, IncomingText, TextHorizontalAlign::Left, 0.06f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Brought sparkling cider & pastries for the housewarming!",
        358.0f, 442.0f + ScrollShiftY, 9.6f, IncomingText, TextHorizontalAlign::Left, 0.06f);
    GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 316.0f, 450.0f + ScrollShiftY, 12.0f, Active.AvatarB, false, SurfaceBg);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Message seen 1:45pm", 342.0f, 471.0f + ScrollShiftY, 8.8f, SubtleText, TextHorizontalAlign::Left, 0.08f);

    // 5. Final Outgoing 2-line bubble + "Message sent 1:46pm"
    AppendBubbleBox(462.0f, 526.0f + ScrollShiftY, 452.0f, 52.0f, ChatAccent);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Awesome timing - freight elevator goes straight to floor six",
        480.0f, 517.0f + ScrollShiftY, 9.6f, OutWhite, TextHorizontalAlign::Left, 0.06f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Door's unlocked, come right up as soon as you park!",
        480.0f, 535.0f + ScrollShiftY, 9.6f, OutWhite, TextHorizontalAlign::Left, 0.06f);
    if (Configuration.MessengerSentMessageCount == 0u)
    {
        GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 936.0f, 544.0f, 12.0f, 0u, false, SurfaceBg);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Message sent 1:46pm", 912.0f, 565.0f, 8.8f, SubtleText, TextHorizontalAlign::Right, 0.08f);
    }
    else
    {
        static constexpr std::array<const char*, 4u> kQuickSent {{
            "On my way now - pulling up to the front gate!  [+1]",
            "Sounds awesome! Bringing espresso for the whole crew  [Fire]",
            "Parked downstairs in bay 2 - heading up now!  [Heart]",
            "Telemetry synced - see everyone in five minutes!  [Bolt]"
        }};
        const char* LiveMsg = kQuickSent[(Configuration.MessengerSentMessageCount - 1u + Configuration.MessengerEmojiIndex) % 4u];
        AppendBubbleBox(468.0f, 540.0f, 446.0f, 36.0f, ChatAccent);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, LiveMsg, 486.0f, 540.0f, 9.6f, OutWhite, TextHorizontalAlign::Left, 0.06f);
        GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 936.0f, 546.0f, 12.0f, 0u, false, SurfaceBg);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Message sent just now", 912.0f, 570.0f, 8.8f, SubtleText, TextHorizontalAlign::Right, 0.08f);
    }

    OutBuffer.PopClipRegion();

    // Bottom Message Input Bar (y = 628)
    // 4 Left Media Attachment Symbols (Camcorder, Picture Outline, Plus-Circle, Paperclip)
    PanelBoxParameters CamOutline {};
    CamOutline.CenterX = 330.0f; CamOutline.CenterY = 629.0f; CamOutline.WidthPx = 13.0f; CamOutline.HeightPx = 10.0f; CamOutline.CornerRadiusPx = 2.5f;
    CamOutline.BorderThicknessPx = 1.3f; CamOutline.PrimaryColor = { 0, 0, 0, 0 }; CamOutline.SecondaryColor = MutedText;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, CamOutline);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 337.0f, 629.0f, 341.0f, 626.0f, 1.3f, MutedText, 0.3f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 337.0f, 629.0f, 341.0f, 632.0f, 1.3f, MutedText, 0.3f);

    PanelBoxParameters PicOutline = CamOutline;
    PicOutline.CenterX = 358.0f; PicOutline.WidthPx = 14.0f; PicOutline.HeightPx = 12.0f;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, PicOutline);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 353.0f, 633.0f, 357.5f, 628.0f, 1.2f, MutedText, 0.3f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 357.5f, 628.0f, 362.5f, 633.0f, 1.2f, MutedText, 0.3f);

    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::MessengerSendQuickMessage, 386.0f, 629.0f, 26.0f, 26.0f);
    RadialArcParameters PlusRing = SearchLens;
    PlusRing.CenterX = 386.0f; PlusRing.CenterY = 629.0f; PlusRing.InnerRadiusPx = 5.8f; PlusRing.OuterRadiusPx = 7.1f;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, PlusRing);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 382.8f, 629.0f, 389.2f, 629.0f, 1.2f, MutedText, 0.3f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 386.0f, 625.8f, 386.0f, 632.2f, 1.2f, MutedText, 0.3f);

    RadialArcParameters ClipArc = PlusRing;
    ClipArc.CenterX = 412.0f; ClipArc.CenterY = 629.0f; ClipArc.InnerRadiusPx = 3.8f; ClipArc.OuterRadiusPx = 5.1f;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, ClipArc);

    // Center Rounded Input Well ("Type something here...")
    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::MessengerSendQuickMessage, 624.0f, 629.0f, 384.0f, 34.0f);
    PanelBoxParameters InputWell {};
    InputWell.CenterX        = 624.0f;
    InputWell.CenterY        = 629.0f;
    InputWell.WidthPx        = 384.0f;
    InputWell.HeightPx       = 32.0f;
    InputWell.CornerRadiusPx = 16.0f;
    InputWell.PrimaryColor   = InputWellFill;
    InputWell.SecondaryColor = InputWellFill;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, InputWell);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Type something here...",
        448.0f, 629.0f, 10.2f, MutedText, TextHorizontalAlign::Left, 0.1f);

    // Right Smiley + Quick-Reaction Send Button
    RadialArcParameters SmileRing = PlusRing;
    SmileRing.CenterX = 846.0f; SmileRing.CenterY = 629.0f; SmileRing.InnerRadiusPx = 6.5f; SmileRing.OuterRadiusPx = 7.8f;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, SmileRing);
    RadialArcParameters SmileMouth = SmileRing;
    SmileMouth.InnerRadiusPx = 3.0f; SmileMouth.OuterRadiusPx = 4.2f; SmileMouth.StartAngleRad = 0.35f; SmileMouth.SweepAngleRad = 2.44f;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, SmileMouth);

    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::MessengerSendQuickMessage, 880.0f, 629.0f, 34.0f, 32.0f);
    PanelBoxParameters ThumbBox {};
    ThumbBox.CenterX = 880.0f; ThumbBox.CenterY = 630.5f; ThumbBox.WidthPx = 12.0f; ThumbBox.HeightPx = 10.0f; ThumbBox.CornerRadiusPx = 3.0f;
    ThumbBox.BorderThicknessPx = 1.4f; ThumbBox.PrimaryColor = { 0, 0, 0, 0 }; ThumbBox.SecondaryColor = ChatAccent;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, ThumbBox);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 879.0f, 625.5f, 881.5f, 620.5f, 1.6f, ChatAccent, 0.6f);

    //--------------------------------------------------------------------------------------------------------------------
    // COLUMN 3: CONVERSATION INSPECTOR & 4x3 SHARED GALLERY (x = 964..1266)
    //--------------------------------------------------------------------------------------------------------------------
    if (Active.GroupThread)
    {
        GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 1093.0f, 134.0f, 27.0f, Active.AvatarA, false, SurfaceBg);
        GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 1137.0f, 134.0f, 27.0f, Active.AvatarB, true,  SurfaceBg);
    }
    else
    {
        GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 1115.0f, 134.0f, 29.0f, Active.AvatarA, Active.OnlineActive, SurfaceBg);
    }

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Active.FullTitle,
        1115.0f, 182.0f, 12.8f, PrimaryText, TextHorizontalAlign::Center, 0.12f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Active.OnlineActive ? "active now" : "active 20m ago",
        1115.0f, 198.0f, 9.6f, MutedText, TextHorizontalAlign::Center, 0.1f);

    // Call Group & Video Chat Command Buttons (y = 234)
    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::MessengerToggleVoiceCall, 1048.0f, 234.0f, 124.0f, 32.0f);
    PanelBoxParameters CallBtn {};
    CallBtn.CenterX        = 1048.0f;
    CallBtn.CenterY        = 234.0f;
    CallBtn.WidthPx        = 124.0f;
    CallBtn.HeightPx       = 32.0f;
    CallBtn.CornerRadiusPx = 6.0f;
    CallBtn.PrimaryColor   = Configuration.MessengerVoiceCallActive ? ChatAccent : ButtonFill;
    CallBtn.SecondaryColor = CallBtn.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, CallBtn);
    const RgbaColor CallSymCol = Configuration.MessengerVoiceCallActive ? OutWhite : PrimaryText;
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 1004.0f, 231.0f, 1011.0f, 238.0f, 2.0f, CallSymCol, 0.8f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Active.GroupThread ? "Call Group" : "Audio Call",
        1058.0f, 234.0f, 9.8f, CallSymCol, TextHorizontalAlign::Center, 0.1f);

    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::MessengerToggleVideoCall, 1182.0f, 234.0f, 124.0f, 32.0f);
    PanelBoxParameters VideoBtn = CallBtn;
    VideoBtn.CenterX        = 1182.0f;
    VideoBtn.PrimaryColor   = Configuration.MessengerVideoCallActive ? ChatAccent : ButtonFill;
    VideoBtn.SecondaryColor = VideoBtn.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, VideoBtn);
    PanelBoxParameters VidCam {};
    VidCam.CenterX = 1138.0f; VidCam.CenterY = 234.0f; VidCam.WidthPx = 10.0f; VidCam.HeightPx = 7.5f; VidCam.CornerRadiusPx = 2.0f;
    VidCam.PrimaryColor = Configuration.MessengerVideoCallActive ? OutWhite : PrimaryText; VidCam.SecondaryColor = VidCam.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, VidCam);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Video Chat",
        1192.0f, 234.0f, 9.8f, Configuration.MessengerVideoCallActive ? OutWhite : PrimaryText, TextHorizontalAlign::Center, 0.1f);

    // 3 Inspector Rows with Hairline Dividers (y = 284, 320, 356)
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Search in Conversation", 984.0f, 284.0f, 9.8f, MutedText, TextHorizontalAlign::Left, 0.1f);
    RadialArcParameters RowSearch = SearchLens;
    RowSearch.CenterX = 1236.0f; RowSearch.CenterY = 283.0f; RowSearch.InnerRadiusPx = 4.0f; RowSearch.OuterRadiusPx = 5.3f;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, RowSearch);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 1240.0f, 287.0f, 1244.0f, 291.0f, 1.3f, MutedText, 0.4f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 984.0f, 302.0f, 1246.0f, 302.0f, 1.0f, HairlineTint, 0.0f);

    // Row 2: Change Color (interactive!)
    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::MessengerCycleAccentTint, 1115.0f, 320.0f, 264.0f, 34.0f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Change Color", 984.0f, 320.0f, 9.8f, MutedText, TextHorizontalAlign::Left, 0.1f);
    RadialArcParameters ColorOuter {};
    ColorOuter.CenterX = 1238.0f; ColorOuter.CenterY = 320.0f; ColorOuter.InnerRadiusPx = 5.8f; ColorOuter.OuterRadiusPx = 7.4f;
    ColorOuter.StartAngleRad = 0.0f; ColorOuter.SweepAngleRad = 2.0f * PiConst;
    ColorOuter.StartColor = ChatAccent; ColorOuter.EndColor = ChatAccent;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, ColorOuter);
    PanelBoxParameters ColorInner {};
    ColorInner.CenterX = 1238.0f; ColorInner.CenterY = 320.0f; ColorInner.WidthPx = 8.4f; ColorInner.HeightPx = 8.4f; ColorInner.CornerRadiusPx = 4.2f;
    ColorInner.PrimaryColor = ChatAccent; ColorInner.SecondaryColor = ChatAccent;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, ColorInner);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 984.0f, 338.0f, 1246.0f, 338.0f, 1.0f, HairlineTint, 0.0f);

    // Row 3: Change Emoji (interactive!)
    static constexpr std::array<const char*, 4u> kEmojiNames {{ "Change Emoji", "Change Emoji  [Fire]", "Change Emoji  [Heart]", "Change Emoji  [Bolt]" }};
    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::MessengerCycleEmojiSymbol, 1115.0f, 356.0f, 264.0f, 34.0f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, kEmojiNames[Configuration.MessengerEmojiIndex % 4u],
        984.0f, 356.0f, 9.8f, MutedText, TextHorizontalAlign::Left, 0.1f);
    PanelBoxParameters EmojiThumb = ThumbBox;
    EmojiThumb.CenterX = 1238.0f; EmojiThumb.CenterY = 357.0f; EmojiThumb.SecondaryColor = MutedText;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, EmojiThumb);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 1237.0f, 352.0f, 1239.5f, 348.0f, 1.4f, MutedText, 0.5f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 984.0f, 374.0f, 1246.0f, 374.0f, 1.0f, HairlineTint, 0.0f);

    // Shared Photos Header + 4x3 Colorful Pop-Art Thumbnail Grid
    PanelBoxParameters SharedOutline = PicOutline;
    SharedOutline.CenterX = 991.0f; SharedOutline.CenterY = 398.0f; SharedOutline.WidthPx = 12.0f; SharedOutline.HeightPx = 10.0f;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, SharedOutline);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Shared photos", 1004.0f, 398.0f, 9.8f, MutedText, TextHorizontalAlign::Left, 0.1f);

    for (uint32_t Row = 0u; Row < 3u; ++Row)
    {
        for (uint32_t Col = 0u; Col < 4u; ++Col)
        {
            const float TileCx = 1014.0f + static_cast<float>(Col) * 67.0f;
            const float TileCy = 438.0f  + static_cast<float>(Row) * 50.0f;
            const uint32_t TileIdx = static_cast<uint32_t>(Configuration.MessengerPhotoPageOffset) * 4u + Row * 4u + Col;
            GraphicalInterfaceWidgets::AppendSharedGalleryTile(OutBuffer, TileCx, TileCy, 61.0f, 44.0f, TileIdx);
        }
    }

    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::MessengerCyclePhotoOffset, 1115.0f, 582.0f, 110.0f, 24.0f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "View More",
        1115.0f, 582.0f, 9.5f, ChatAccent, TextHorizontalAlign::Center, 0.1f);

    // Bottom Privacy & Support Footer
    RadialArcParameters HelpRing = SearchLens;
    HelpRing.CenterX = 990.0f; HelpRing.CenterY = 636.0f; HelpRing.InnerRadiusPx = 4.5f; HelpRing.OuterRadiusPx = 5.6f;
    HelpRing.StartColor = SubtleText; HelpRing.EndColor = SubtleText;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, HelpRing);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "i", 990.0f, 636.0f, 7.5f, SubtleText, TextHorizontalAlign::Center);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Privacy & Support", 1002.0f, 636.0f, 8.8f, SubtleText, TextHorizontalAlign::Left, 0.08f);

    OutBuffer.PopClipRegion();
}

//------------------------------------------------------------------------------------------------------------------------
//                          7. BUILT-IN ANDROID APPS (MAPS, PERFORMANCE, CLIMATE, CAMERAS, MEDIA, THEMES, FILES)
//------------------------------------------------------------------------------------------------------------------------

void CenterConsoleHmiEncoder::EncodeRouteNavigationPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);
    GraphicalInterfaceWidgets::AppendApplicationTopBar(
        OutBuffer, HitRegions_, Typeface, 28.0f, 48.0f, 1224.0f,
        "Navigation", "Minimalist obsidian route corridor & turn guidance",
        Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack, Accent);

    // Left Matte-Obsidian Vector Map Canvas
    SurfaceContainerDescriptor RouteCanvas {};
    RouteCanvas.CenterX        = 420.0f;
    RouteCanvas.CenterY        = 376.0f;
    RouteCanvas.WidthPx        = 784.0f;
    RouteCanvas.HeightPx       = 544.0f;
    RouteCanvas.CornerRadiusPx = 28.0f;
    RouteCanvas.PrimaryTint    = { 0.078f, 0.082f, 0.094f, 0.98f };
    RouteCanvas.SecondaryTint  = { 0.052f, 0.055f, 0.064f, 1.00f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, RouteCanvas);

    const ScissorRegionPx RouteClip { 28.0f, 104.0f, 812.0f, 648.0f };
    OutBuffer.PushClipRegion(RouteClip);

    const float Zoom = std::clamp(Configuration.NavigationZoomLevel, 0.6f, 2.2f);
    for (int Grid = -4; Grid <= 4; ++Grid)
    {
        const float Off = static_cast<float>(Grid) * 86.0f * Zoom;
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, 420.0f + Off, 104.0f, 420.0f + Off - 48.0f, 648.0f, 1.2f, { 0.16f, 0.17f, 0.20f, 0.62f }, 0.0f);
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer, 28.0f, 376.0f + Off * 0.62f, 812.0f, 376.0f + Off * 0.62f + 28.0f, 1.2f, { 0.16f, 0.17f, 0.20f, 0.62f }, 0.0f);
    }

    // Glowing Ember Route Trajectory + Vehicle Beacon
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, 340.0f, 608.0f, 392.0f, 340.0f, 690.0f, 178.0f,
        12.0f, { Accent.Red, Accent.Green, Accent.Blue, 0.20f }, { Accent.Red, Accent.Green, Accent.Blue, 0.04f });
    ModularGaugeComponents::AppendQuadraticBezier(
        OutBuffer, 340.0f, 608.0f, 392.0f, 340.0f, 690.0f, 178.0f,
        4.2f, Accent, { Accent.Red, Accent.Green, Accent.Blue, 0.35f });
    ModularGaugeComponents::AppendChevronSignal(
        OutBuffer, 362.0f, 512.0f, 12.0f, 3.2f, 8.5f, -0.44f * PiConst, 3.0f, { 0.98f, 0.99f, 1.00f, 1.0f });

    OutBuffer.PopClipRegion();

    CommandCapsuleDescriptor ZoomIn {};
    ZoomIn.CenterX      = 692.0f;
    ZoomIn.CenterY      = 604.0f;
    ZoomIn.WidthPx      = 52.0f;
    ZoomIn.HeightPx     = 38.0f;
    ZoomIn.LabelText    = "+";
    ZoomIn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::RouteZoomIn);
    ZoomIn.AccentTint   = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::RouteZoomIn, ZoomIn);

    CommandCapsuleDescriptor ZoomOut = ZoomIn;
    ZoomOut.CenterX      = 756.0f;
    ZoomOut.LabelText    = "-";
    ZoomOut.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::RouteZoomOut);
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::RouteZoomOut, ZoomOut);

    // Right Matte-Obsidian Turn Corridor Card
    SurfaceContainerDescriptor TurnPanel {};
    TurnPanel.CenterX        = 1042.0f;
    TurnPanel.CenterY        = 376.0f;
    TurnPanel.WidthPx        = 420.0f;
    TurnPanel.HeightPx       = 544.0f;
    TurnPanel.CornerRadiusPx = 28.0f;
    TurnPanel.PrimaryTint    = { 0.078f, 0.080f, 0.092f, 0.98f };
    TurnPanel.SecondaryTint  = { 0.050f, 0.052f, 0.060f, 1.00f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, TurnPanel);

    GraphicalInterfaceWidgets::AppendMinimalistTurnCorridor(
        OutBuffer, Typeface, 1042.0f, 376.0f, 368.0f, 470.0f,
        Reading.Navigation.NextStreetLabel, "1 min", "0h : 14min",
        Reading.ElapsedSeconds, Accent);
}

void CenterConsoleHmiEncoder::EncodeVehicleDynamicsPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    const float SpeedKph   = std::max(0.0f, Reading.SpeedKph);
    const float Rpm        = std::max(0.0f, Reading.EngineRpm);
    const float PowerKw    = std::max(0.0f, Reading.EnginePowerKw);
    const float TorqueNm   = std::max(0.0f, Reading.EngineTorqueNm);
    const float BoostKpa   = 101.3f + std::max(0.0f, Reading.TurboBoostBar) * 100.0f;
    const int   SteerDeg   = static_cast<int>(std::lround(Reading.SteeringNormalized * 32.0f + Configuration.FrontAxleSteerDegrees * 0.5f));
    const int   HeadingDeg = ((static_cast<int>(std::lround(Reading.HeadingDegrees)) % 360) + 360) % 360;
    const RgbaColor AmberGlow   { 0.96f, 0.58f, 0.16f, 1.0f };
    const RgbaColor CrimsonGlow { 0.94f, 0.18f, 0.24f, 1.0f };
    const RgbaColor WarmGold    { 0.88f, 0.68f, 0.36f, 1.0f };

    // Topographic dark contour lines
    for (int C = 0; C < 6; ++C)
    {
        const float YBase = 110.0f + static_cast<float>(C) * 92.0f;
        ModularGaugeComponents::AppendQuadraticBezier(
            OutBuffer, 16.0f, YBase + 40.0f, 340.0f, YBase - 46.0f - static_cast<float>(C) * 4.0f, 620.0f, YBase + 22.0f,
            1.1f, { 0.22f, 0.24f, 0.28f, 0.24f }, { 0.14f, 0.16f, 0.20f, 0.08f });
        ModularGaugeComponents::AppendQuadraticBezier(
            OutBuffer, 660.0f, YBase + 18.0f, 960.0f, YBase - 38.0f + static_cast<float>(C) * 5.0f, 1264.0f, YBase + 34.0f,
            1.1f, { 0.22f, 0.24f, 0.28f, 0.24f }, { 0.14f, 0.16f, 0.20f, 0.08f });
    }

    CommandCapsuleDescriptor BackPill {};
    BackPill.CenterX      = 74.0f;
    BackPill.CenterY      = 58.0f;
    BackPill.WidthPx      = 88.0f;
    BackPill.HeightPx     = 30.0f;
    BackPill.LabelText    = "<  Home";
    BackPill.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack);
    BackPill.AccentTint   = WarmGold;
    BackPill.TextScalePx  = 11.5f;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::AndroidNavigateBack, BackPill);

    // Center Concentric Distance Rings (25/50/75/100cm) + Graduated Steer Arc
    constexpr float RadarCx = 640.0f;
    constexpr float RadarCy = 304.0f;
    static constexpr std::array<float, 4u> kRingRadii {{ 116.0f, 148.0f, 180.0f, 212.0f }};
    static constexpr std::array<const char*, 4u> kRingLabels {{ "25cm", "50cm", "75cm", "100cm" }};
    for (size_t R = 0u; R < kRingRadii.size(); ++R)
    {
        RadialArcParameters Ring {};
        Ring.CenterX       = RadarCx;
        Ring.CenterY       = RadarCy;
        Ring.InnerRadiusPx = kRingRadii[R] - 0.8f;
        Ring.OuterRadiusPx = kRingRadii[R] + 0.8f;
        Ring.StartAngleRad = 0.0f;
        Ring.SweepAngleRad = 2.0f * PiConst;
        Ring.StartColor    = { 0.28f, 0.30f, 0.35f, 0.42f - static_cast<float>(R) * 0.06f };
        Ring.EndColor      = Ring.StartColor;
        ModularGaugeComponents::AppendRadialArc(OutBuffer, Ring);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kRingLabels[R], RadarCx, RadarCy - kRingRadii[R] + 9.0f, 8.2f,
            { 0.58f, 0.62f, 0.70f, 0.72f }, TextHorizontalAlign::Center);
    }

    constexpr float SteerArcR = 232.0f;
    for (int T = -16; T <= 16; ++T)
    {
        const float Ang = -0.5f * PiConst + (static_cast<float>(T) / 16.0f) * 0.68f;
        const bool Maj = (T % 4 == 0);
        const float R0 = SteerArcR - (Maj ? 9.0f : 5.0f);
        const float R1 = SteerArcR + 2.0f;
        ModularGaugeComponents::AppendOrientedBar(
            OutBuffer,
            RadarCx + std::cos(Ang) * R0, RadarCy + std::sin(Ang) * R0,
            RadarCx + std::cos(Ang) * R1, RadarCy + std::sin(Ang) * R1,
            Maj ? 1.4f : 0.8f,
            (T == 0) ? RgbaColor{ 0.96f, 0.97f, 1.0f, 0.9f } : RgbaColor{ 0.58f, 0.62f, 0.68f, 0.65f }, 0.0f);
    }

    char SteerBuf[32] {};
    std::snprintf(SteerBuf, sizeof(SteerBuf), "Steer  %+d deg", SteerDeg);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, SteerBuf, RadarCx, 54.0f, 14.0f, { 0.96f, 0.97f, 0.99f, 0.96f }, TextHorizontalAlign::Center, 0.2f);

    // Seamless Alpha-Composited 3D ControlVehicle X-Ray Centerpiece
    ModularGaugeComponents::AppendStudioMeshViewport(OutBuffer, RadarCx, 308.0f, 740.0f, 388.0f, 0.0f, true, 0.0f);

    char HeadBuf[24] {};
    std::snprintf(HeadBuf, sizeof(HeadBuf), "%03d deg", HeadingDeg);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, HeadBuf, RadarCx, 460.0f, 13.5f, { 0.96f, 0.97f, 0.99f, 0.96f }, TextHorizontalAlign::Center, 0.2f);

    // Top-Left Amber Mountain Contour Ridge + Stacked Powertrain Metrics
    for (int Layer = 0; Layer < 5; ++Layer)
    {
        const float Ly = 166.0f - static_cast<float>(Layer) * 7.5f;
        const float Pk = 48.0f - static_cast<float>(Layer) * 8.0f;
        const float A  = 0.82f - static_cast<float>(Layer) * 0.13f;
        ModularGaugeComponents::AppendQuadraticBezier(
            OutBuffer, 56.0f, Ly + 8.0f, 141.0f, Ly - Pk, 217.0f, Ly + 4.0f,
            1.4f, { 0.94f, 0.62f, 0.22f, A }, { 0.76f, 0.48f, 0.16f, A * 0.6f });
    }
    char M1[32] {}, M2[32] {}, M3[32] {};
    std::snprintf(M1, sizeof(M1), "%.1f kPa", BoostKpa);
    std::snprintf(M2, sizeof(M2), "%d kW", static_cast<int>(std::lround(PowerKw)));
    std::snprintf(M3, sizeof(M3), "%d Nm", static_cast<int>(std::lround(TorqueNm)));
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, M1, 90.0f, 212.0f, 17.5f, { 0.95f, 0.96f, 0.99f, 0.98f }, TextHorizontalAlign::Left);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, M2, 90.0f, 266.0f, 17.5f, { 0.95f, 0.96f, 0.99f, 0.98f }, TextHorizontalAlign::Left);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, M3, 90.0f, 320.0f, 17.5f, { 0.95f, 0.96f, 0.99f, 0.98f }, TextHorizontalAlign::Left);

    // Top-Right 4-Corner Glowing Amber Tyre Callout
    PanelBoxParameters MiniCar {};
    MiniCar.CenterX = 1126.0f; MiniCar.CenterY = 166.0f; MiniCar.WidthPx = 54.0f; MiniCar.HeightPx = 124.0f;
    MiniCar.CornerRadiusPx = 22.0f; MiniCar.BorderThicknessPx = 1.2f;
    MiniCar.PrimaryColor = { 0.10f, 0.11f, 0.14f, 0.92f }; MiniCar.SecondaryColor = { 0.34f, 0.36f, 0.42f, 0.72f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, MiniCar);
    for (int C = 0; C < 4; ++C)
    {
        const float XOff = (C % 2 == 0) ? -28.0f : 28.0f;
        const float YOff = (C < 2) ? -34.0f : 34.0f;
        PanelBoxParameters Tire {};
        Tire.CenterX = 1126.0f + XOff; Tire.CenterY = 166.0f + YOff; Tire.WidthPx = 11.0f; Tire.HeightPx = 26.0f;
        Tire.CornerRadiusPx = 4.0f; Tire.PrimaryColor = AmberGlow; Tire.SecondaryColor = { 0.80f, 0.36f, 0.08f, 1.0f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Tire);
    }

    // Bottom Dual Rotary Arcs + Segmented KM/H & RPM Bars + Gold P/R/N/D Centerpiece
    RadialArcParameters LeftArc {};
    LeftArc.CenterX = 112.0f; LeftArc.CenterY = 582.0f; LeftArc.InnerRadiusPx = 40.0f; LeftArc.OuterRadiusPx = 50.0f;
    LeftArc.StartAngleRad = PiConst * 0.36f; LeftArc.SweepAngleRad = PiConst * 1.28f;
    LeftArc.StartColor = { 0.92f, 0.94f, 0.98f, 0.92f }; LeftArc.EndColor = { 0.36f, 0.40f, 0.46f, 0.45f }; LeftArc.RoundCapsEnabled = true;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, LeftArc);

    RadialArcParameters RightArc = LeftArc;
    RightArc.CenterX = 1168.0f; RightArc.StartAngleRad = -PiConst * 0.64f;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, RightArc);

    char SpdTxt[16] {}, RpmTxt[16] {};
    std::snprintf(SpdTxt, sizeof(SpdTxt), "%d", static_cast<int>(std::lround(SpeedKph)));
    std::snprintf(RpmTxt, sizeof(RpmTxt), "%d", static_cast<int>(std::lround(Rpm)));
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, SpdTxt, 118.0f, 576.0f, 20.0f, { 0.97f, 0.98f, 1.0f, 1.0f }, TextHorizontalAlign::Center);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, RpmTxt, 1162.0f, 576.0f, 17.0f, { 0.97f, 0.98f, 1.0f, 1.0f }, TextHorizontalAlign::Center);

    const float KphNorm = std::clamp(SpeedKph / 240.0f, 0.0f, 1.0f);
    const float RpmNorm = std::clamp(Rpm / 8000.0f, 0.0f, 1.0f);
    for (int S = 0; S < 16; ++S)
    {
        const bool OnL = (static_cast<float>(S) / 16.0f) <= KphNorm;
        PanelBoxParameters SegL {};
        SegL.CenterX = 184.0f + static_cast<float>(S) * 9.5f; SegL.CenterY = 598.0f;
        SegL.WidthPx = 6.5f; SegL.HeightPx = 14.0f; SegL.CornerRadiusPx = 1.5f;
        SegL.PrimaryColor = OnL ? CrimsonGlow : RgbaColor{ 0.22f, 0.24f, 0.28f, 0.75f };
        SegL.SecondaryColor = OnL ? AmberGlow : RgbaColor{ 0.18f, 0.20f, 0.24f, 0.75f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, SegL);

        const bool OnR = (static_cast<float>(S) / 16.0f) <= RpmNorm;
        PanelBoxParameters SegR = SegL;
        SegR.CenterX = 954.0f + static_cast<float>(S) * 9.5f;
        SegR.PrimaryColor = OnR ? CrimsonGlow : RgbaColor{ 0.22f, 0.24f, 0.28f, 0.75f };
        SegR.SecondaryColor = OnR ? AmberGlow : RgbaColor{ 0.18f, 0.20f, 0.24f, 0.75f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, SegR);
    }

    PanelBoxParameters GoldDock {};
    GoldDock.CenterX = 640.0f; GoldDock.CenterY = 562.0f; GoldDock.WidthPx = 236.0f; GoldDock.HeightPx = 44.0f;
    GoldDock.CornerRadiusPx = 14.0f; GoldDock.BorderThicknessPx = 1.4f;
    GoldDock.PrimaryColor = { 0.28f, 0.20f, 0.10f, 0.86f }; GoldDock.SecondaryColor = WarmGold;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, GoldDock);

    struct GearBtn { int32_t Val; HmiTouchCommand Cmd; const char* Lbl; };
    static constexpr std::array<GearBtn, 4u> kGears {{
        {  0, HmiTouchCommand::DynamicsSelectGearPark,    "P" },
        { -1, HmiTouchCommand::DynamicsSelectGearReverse, "R" },
        {  2, HmiTouchCommand::DynamicsSelectGearNeutral, "N" },
        {  1, HmiTouchCommand::DynamicsSelectGearDrive,   "D" },
    }};
    for (size_t G = 0u; G < kGears.size(); ++G)
    {
        CommandCapsuleDescriptor GB {};
        GB.CenterX       = 562.0f + static_cast<float>(G) * 52.0f;
        GB.CenterY       = 562.0f;
        GB.WidthPx       = 44.0f;
        GB.HeightPx      = 30.0f;
        GB.LabelText     = kGears[G].Lbl;
        GB.FilledPrimary = (Configuration.SelectedGearOverride == kGears[G].Val);
        GB.AccentTint    = WarmGold;
        GB.TextScalePx   = 13.0f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, kGears[G].Cmd, GB);
    }
}

void CenterConsoleHmiEncoder::EncodeCabinClimatePage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);
    GraphicalInterfaceWidgets::AppendApplicationTopBar(
        OutBuffer, HitRegions_, Typeface, 28.0f, 48.0f, 1224.0f,
        "Climate", "Dual-zone seat thermal arcs & 3D cabin airflow",
        Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack, Accent);

    // Center 3D ControlVehicle X-Ray Cabin Airflow Stage
    ModularGaugeComponents::AppendStudioMeshViewport(
        OutBuffer, 640.0f, 304.0f, 600.0f, 332.0f, 26.0f, false, 0.16f);

    for (int Stream = -1; Stream <= 1; ++Stream)
    {
        const float BaseY = 304.0f + static_cast<float>(Stream) * 44.0f;
        const float Wave  = 14.0f * static_cast<float>(std::sin(Reading.ElapsedSeconds * 2.4 + Stream * 0.9));
        ModularGaugeComponents::AppendQuadraticBezier(
            OutBuffer, 420.0f, BaseY, 640.0f, BaseY + Wave, 860.0f, BaseY - Wave * 0.6f,
            2.4f, { Accent.Red, Accent.Green, Accent.Blue, 0.55f }, { 0.95f, 0.97f, 1.00f, 0.35f });
    }

    // Left Driver & Right Passenger Sculpted Seat Climate Medallions
    GraphicalInterfaceWidgets::AppendSeatClimateMedallion(
        OutBuffer, &HitRegions_, Typeface, 178.0f, 316.0f, 96.0f,
        Configuration.DriverTempCelsius, Configuration.LeftSeatHeatLevel, Configuration.CabinFanLevel,
        HmiTouchCommand::DriverTempDown, HmiTouchCommand::DriverTempUp, HmiTouchCommand::ToggleSeatHeatLeft,
        Configuration.HoveredCommand == HmiTouchCommand::DriverTempDown,
        Configuration.HoveredCommand == HmiTouchCommand::DriverTempUp,
        Accent);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Driver zone", 178.0f, 444.0f, 13.5f, { 0.72f, 0.76f, 0.84f, 0.90f }, TextHorizontalAlign::Center);

    GraphicalInterfaceWidgets::AppendSeatClimateMedallion(
        OutBuffer, &HitRegions_, Typeface, 1102.0f, 316.0f, 96.0f,
        Configuration.PassengerTempCelsius, Configuration.RightSeatHeatLevel, Configuration.CabinFanLevel,
        HmiTouchCommand::PassengerTempDown, HmiTouchCommand::PassengerTempUp, HmiTouchCommand::ToggleSeatHeatRight,
        Configuration.HoveredCommand == HmiTouchCommand::PassengerTempDown,
        Configuration.HoveredCommand == HmiTouchCommand::PassengerTempUp,
        Accent);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Passenger zone", 1102.0f, 444.0f, 13.5f, { 0.72f, 0.76f, 0.84f, 0.90f }, TextHorizontalAlign::Center);

    AppendRowSettingContainer(
        OutBuffer, Typeface, 640.0f, 566.0f, 1224.0f, 120.0f,
        "HEPA cabin filtration & seat warmth", "Tap (-)/(+) on either seat dial or toggle heated bolsters");

    CommandCapsuleDescriptor HeatL {};
    HeatL.CenterX        = 756.0f;
    HeatL.CenterY        = 566.0f;
    HeatL.WidthPx        = 156.0f;
    HeatL.HeightPx       = 42.0f;
    HeatL.LabelText      = "Driver seat heat";
    HeatL.SelectedActive = (Configuration.LeftSeatHeatLevel > 0u);
    HeatL.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::ToggleSeatHeatLeft);
    HeatL.AccentTint     = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleSeatHeatLeft, HeatL);

    CommandCapsuleDescriptor HeatR = HeatL;
    HeatR.CenterX        = 932.0f;
    HeatR.LabelText      = "Pass seat heat";
    HeatR.SelectedActive = (Configuration.RightSeatHeatLevel > 0u);
    HeatR.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::ToggleSeatHeatRight);
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleSeatHeatRight, HeatR);

    CommandCapsuleDescriptor FanStep = HeatL;
    FanStep.CenterX       = 1122.0f;
    FanStep.WidthPx       = 176.0f;
    FanStep.LabelText     = "Step blower speed";
    FanStep.FilledPrimary = true;
    FanStep.HoveredFocus  = (Configuration.HoveredCommand == HmiTouchCommand::FanSpeedStep);
    FanStep.AccentTint    = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::FanSpeedStep, FanStep);
}

void CenterConsoleHmiEncoder::EncodeCameraTelemetryPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);
    const RgbaColor AmberMark     { 0.92f, 0.48f, 0.10f, 0.96f };
    const RgbaColor HairlineSteel { 0.24f, 0.26f, 0.30f, 0.82f };
    const RgbaColor HairlineAmber { 0.46f, 0.31f, 0.16f, 0.58f };
    constexpr float Cx = 640.0f;
    constexpr float Cy = 336.0f;

    GraphicalInterfaceWidgets::AppendApplicationTopBar(
        OutBuffer, HitRegions_, Typeface, 28.0f, 48.0f, 1224.0f,
        "Cameras & Parktronic", "360 Orbital surround radar & live ultrasonic clearance",
        Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack, Accent);

    // Concentric Orbital Radar Rings + Horizontal Datum Axis Lines
    RadialArcParameters OuterRing {};
    OuterRing.CenterX = Cx; OuterRing.CenterY = Cy; OuterRing.InnerRadiusPx = 238.0f; OuterRing.OuterRadiusPx = 239.4f;
    OuterRing.StartAngleRad = 0.0f; OuterRing.SweepAngleRad = 2.0f * PiConst;
    OuterRing.StartColor = HairlineSteel; OuterRing.EndColor = HairlineSteel;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, OuterRing);

    RadialArcParameters InnerRing = OuterRing;
    InnerRing.InnerRadiusPx = 162.0f; InnerRing.OuterRadiusPx = 163.2f;
    InnerRing.StartColor = HairlineAmber; InnerRing.EndColor = HairlineAmber;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, InnerRing);

    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 118.0f, Cy, Cx - 239.0f, Cy, 1.0f, HairlineSteel, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, Cx + 239.0f, Cy, 1162.0f, Cy, 1.0f, HairlineSteel, 0.0f);

    // Seamless Alpha-Composited 3D ControlVehicle Inside Orbital Rings
    ModularGaugeComponents::AppendStudioMeshViewport(OutBuffer, Cx, Cy, 760.0f, 500.0f, 0.0f, true, 0.0f);

    if (Configuration.CameraSource != CameraViewpointSource::QuarterWheel)
    {
        const float SteerOffset = Reading.SteeringNormalized * 110.0f;
        ModularGaugeComponents::AppendQuadraticBezier(
            OutBuffer, 490.0f, 520.0f, 535.0f + SteerOffset * 0.45f, 396.0f, 580.0f + SteerOffset, 290.0f,
            2.6f, Accent, { 0.98f, 0.92f, 0.82f, 0.45f });
        ModularGaugeComponents::AppendQuadraticBezier(
            OutBuffer, 790.0f, 520.0f, 745.0f + SteerOffset * 0.45f, 396.0f, 700.0f + SteerOffset, 290.0f,
            2.6f, Accent, { 0.98f, 0.92f, 0.82f, 0.45f });
    }

    // 4 Cardinal Orange Triangles
    ModularGaugeComponents::AppendChevronSignal(OutBuffer, Cx, Cy - 172.0f, 7.0f, 2.2f, 4.5f,  0.5f * PiConst, 1.5f, AmberMark);
    ModularGaugeComponents::AppendChevronSignal(OutBuffer, Cx, Cy + 172.0f, 7.0f, 2.2f, 4.5f, -0.5f * PiConst, 1.5f, AmberMark);
    ModularGaugeComponents::AppendChevronSignal(OutBuffer, Cx - 134.0f, Cy, 7.0f, 2.2f, 4.5f, 0.0f,           1.5f, AmberMark);
    ModularGaugeComponents::AppendChevronSignal(OutBuffer, Cx + 134.0f, Cy, 7.0f, 2.2f, 4.5f, PiConst,        1.5f, AmberMark);

    // Left & Right Swept Curved Wings + Right Callout Tab
    RadialArcParameters LeftWing {};
    LeftWing.CenterX = Cx; LeftWing.CenterY = Cy; LeftWing.InnerRadiusPx = 196.0f; LeftWing.OuterRadiusPx = 215.0f;
    LeftWing.StartAngleRad = 2.38f; LeftWing.SweepAngleRad = 1.52f; LeftWing.RoundCapsEnabled = true;
    LeftWing.StartColor = { 0.16f, 0.17f, 0.20f, 0.94f }; LeftWing.EndColor = { 0.24f, 0.26f, 0.30f, 0.92f };
    ModularGaugeComponents::AppendRadialArc(OutBuffer, LeftWing);

    RadialArcParameters RightWing = LeftWing;
    RightWing.StartAngleRad = -0.76f;
    ModularGaugeComponents::AppendRadialArc(OutBuffer, RightWing);

    PanelBoxParameters Callout {};
    Callout.CenterX = Cx + 225.0f; Callout.CenterY = Cy; Callout.WidthPx = 42.0f; Callout.HeightPx = 92.0f;
    Callout.CornerRadiusPx = 14.0f; Callout.BorderThicknessPx = 1.2f;
    Callout.PrimaryColor = { 0.16f, 0.17f, 0.20f, 0.94f }; Callout.SecondaryColor = { 0.42f, 0.45f, 0.52f, 0.82f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Callout);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "0.6 m", Cx + 225.0f, Cy - 12.0f, 12.0f, { 0.95f, 0.96f, 0.99f, 0.95f }, TextHorizontalAlign::Center);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "CLEAR", Cx + 225.0f, Cy + 8.0f,  9.0f, AmberMark, TextHorizontalAlign::Center, 0.3f);

    static constexpr std::array<const char*, 3u> kCamNames {{ "Rear trajectory", "Front wide", "360 Orbital" }};
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, kCamNames[static_cast<size_t>(Configuration.CameraSource) % 3u],
        432.0f, 616.0f, 15.5f, { 0.92f, 0.95f, 0.99f, 0.96f }, TextHorizontalAlign::Left);

    CommandCapsuleDescriptor SwitchCam {};
    SwitchCam.CenterX       = 1140.0f;
    SwitchCam.CenterY       = 616.0f;
    SwitchCam.WidthPx       = 216.0f;
    SwitchCam.HeightPx      = 44.0f;
    SwitchCam.LabelText     = "Switch camera angle";
    SwitchCam.FilledPrimary = true;
    SwitchCam.HoveredFocus  = (Configuration.HoveredCommand == HmiTouchCommand::CycleCameraSource);
    SwitchCam.AccentTint    = AmberMark;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::CycleCameraSource, SwitchCam);
}

void CenterConsoleHmiEncoder::EncodeMediaAcousticsPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);
    GraphicalInterfaceWidgets::AppendApplicationTopBar(
        OutBuffer, HitRegions_, Typeface, 28.0f, 48.0f, 1224.0f,
        "Entertainment", "Lossless Bluetooth studio & digital FM tuner",
        Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack, Accent);

    SurfaceContainerDescriptor PlayerSheet {};
    PlayerSheet.CenterX        = 436.0f;
    PlayerSheet.CenterY        = 374.0f;
    PlayerSheet.WidthPx        = 816.0f;
    PlayerSheet.HeightPx       = 540.0f;
    PlayerSheet.CornerRadiusPx = 28.0f;
    PlayerSheet.PrimaryTint    = { 0.082f, 0.085f, 0.098f, 0.98f };
    PlayerSheet.SecondaryTint  = { 0.052f, 0.054f, 0.064f, 1.00f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, PlayerSheet);

    // Circular Matte-Obsidian Album Medallion + Musical Eighth-Note + "15 Songs ( 1h : 2min )"
    PanelBoxParameters Medallion {};
    Medallion.CenterX           = 436.0f;
    Medallion.CenterY           = 244.0f;
    Medallion.WidthPx           = 172.0f;
    Medallion.HeightPx          = 172.0f;
    Medallion.CornerRadiusPx    = 86.0f;
    Medallion.BorderThicknessPx = 1.5f;
    Medallion.PrimaryColor      = { 0.130f, 0.135f, 0.152f, 0.98f };
    Medallion.SecondaryColor    = { 0.25f, 0.26f, 0.30f, 0.72f };
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Medallion);

    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 430.0f, 228.0f, 430.0f, 194.0f, 2.0f, { 0.96f, 0.97f, 1.0f, 0.96f }, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 450.0f, 223.0f, 450.0f, 189.0f, 2.0f, { 0.96f, 0.97f, 1.0f, 0.96f }, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 430.0f, 194.0f, 450.0f, 189.0f, 2.8f, { 0.96f, 0.97f, 1.0f, 0.96f }, 0.0f);
    PanelBoxParameters NoteDot {};
    NoteDot.CenterX = 425.0f; NoteDot.CenterY = 230.0f; NoteDot.WidthPx = 13.0f; NoteDot.HeightPx = 9.5f; NoteDot.CornerRadiusPx = 4.7f;
    NoteDot.PrimaryColor = { 0.96f, 0.97f, 1.0f, 0.96f }; NoteDot.SecondaryColor = NoteDot.PrimaryColor;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, NoteDot);
    NoteDot.CenterX = 445.0f; NoteDot.CenterY = 225.0f;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, NoteDot);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "15 Songs ( 1h : 2min )",
        436.0f, 278.0f, 12.8f, { 0.80f, 0.82f, 0.88f, 0.92f }, TextHorizontalAlign::Center);

    CommandCapsuleDescriptor PrevTrk {};
    PrevTrk.CenterX      = 256.0f;
    PrevTrk.CenterY      = 298.0f;
    PrevTrk.WidthPx      = 60.0f;
    PrevTrk.HeightPx     = 40.0f;
    PrevTrk.LabelText    = "|<";
    PrevTrk.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::PreviousMediaTrack);
    PrevTrk.AccentTint   = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::PreviousMediaTrack, PrevTrk);

    CommandCapsuleDescriptor NextTrk = PrevTrk;
    NextTrk.CenterX      = 616.0f;
    NextTrk.LabelText    = ">|";
    NextTrk.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::NextMediaTrack);
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::NextMediaTrack, NextTrk);

    static constexpr std::array<const char*, 3u> kTracks {{
        "Midnight City  -  M83",
        "Solaris Horizon  -  Bicep",
        "Nightcall  -  Kavinsky"
    }};
    const size_t Trk = Configuration.MediaTrackIndex % 3u;
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, kTracks[Trk], 436.0f, 372.0f, 17.5f, { 0.96f, 0.97f, 0.99f, 1.0f }, TextHorizontalAlign::Center);

    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 296.0f, 398.0f, 576.0f, 398.0f, 1.4f, { 0.24f, 0.25f, 0.29f, 0.90f }, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 296.0f, 398.0f, 412.0f, 398.0f, 2.0f, { 0.97f, 0.98f, 1.00f, 1.0f }, 0.0f);

    // 56-Bar Symmetric Soundwave Strip
    GraphicalInterfaceWidgets::AppendSymmetricSoundwaveStrip(
        OutBuffer, 436.0f, 468.0f, 680.0f, 68.0f,
        Reading.ElapsedSeconds, Configuration.MediaPlaying && !Configuration.MediaMuted, Accent);

    CommandCapsuleDescriptor ShufBtn {};
    ShufBtn.CenterX        = 228.0f;
    ShufBtn.CenterY        = 576.0f;
    ShufBtn.WidthPx        = 112.0f;
    ShufBtn.HeightPx       = 42.0f;
    ShufBtn.LabelText      = "Shuffle";
    ShufBtn.SelectedActive = Configuration.MediaShuffleEnabled;
    ShufBtn.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::ToggleMediaShuffle);
    ShufBtn.AccentTint     = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleMediaShuffle, ShufBtn);

    CommandCapsuleDescriptor PlayBtn = ShufBtn;
    PlayBtn.CenterX       = 380.0f;
    PlayBtn.WidthPx       = 148.0f;
    PlayBtn.LabelText     = Configuration.MediaPlaying ? "Pause" : "Play";
    PlayBtn.FilledPrimary = true;
    PlayBtn.HoveredFocus  = (Configuration.HoveredCommand == HmiTouchCommand::ToggleMediaPlayback);
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleMediaPlayback, PlayBtn);

    CommandCapsuleDescriptor MuteBtn = ShufBtn;
    MuteBtn.CenterX        = 524.0f;
    MuteBtn.WidthPx        = 104.0f;
    MuteBtn.LabelText      = Configuration.MediaMuted ? "Muted" : "Mute";
    MuteBtn.SelectedActive = Configuration.MediaMuted;
    MuteBtn.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::ToggleMediaMute);
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleMediaMute, MuteBtn);

    CommandCapsuleDescriptor RepBtn = ShufBtn;
    RepBtn.CenterX        = 654.0f;
    RepBtn.WidthPx        = 112.0f;
    RepBtn.LabelText      = "Repeat";
    RepBtn.SelectedActive = Configuration.MediaRepeatEnabled;
    RepBtn.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::ToggleMediaRepeat);
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleMediaRepeat, RepBtn);

    // Right Column: FM Digital Radio Tuner Container
    SurfaceContainerDescriptor RadioTunerSheet {};
    RadioTunerSheet.CenterX        = 1058.0f;
    RadioTunerSheet.CenterY        = 374.0f;
    RadioTunerSheet.WidthPx        = 388.0f;
    RadioTunerSheet.HeightPx       = 540.0f;
    RadioTunerSheet.CornerRadiusPx = 28.0f;
    RadioTunerSheet.PrimaryTint    = { 0.10f, 0.12f, 0.17f, 0.98f };
    RadioTunerSheet.SecondaryTint  = { 0.08f, 0.09f, 0.13f, 0.98f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, RadioTunerSheet);

    char FmBuf[24] {};
    std::snprintf(FmBuf, sizeof(FmBuf), "%0.1f MHz", Configuration.RadioFrequencyMhz);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "FM HD Radio", 1058.0f, 184.0f, 14.0f, Accent, TextHorizontalAlign::Center);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, FmBuf, 1058.0f, 256.0f, 36.0f, { 0.98f, 0.99f, 1.00f, 1.0f }, TextHorizontalAlign::Center);

    ContinuousSliderDescriptor FmDial {};
    FmDial.CenterX              = 1058.0f;
    FmDial.CenterY              = 344.0f;
    FmDial.TrackWidthPx         = 300.0f;
    FmDial.NormalizedFraction01 = (Configuration.RadioFrequencyMhz - 88.0f) / 20.0f;
    FmDial.ActiveTrackTint      = { 1.00f, 0.56f, 0.26f, 1.0f };
    GraphicalInterfaceWidgets::AppendContinuousSlider(OutBuffer, FmDial);

    CommandCapsuleDescriptor TuneDown {};
    TuneDown.CenterX      = 972.0f;
    TuneDown.CenterY      = 456.0f;
    TuneDown.WidthPx      = 136.0f;
    TuneDown.HeightPx     = 44.0f;
    TuneDown.LabelText    = "<  Seek -";
    TuneDown.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::RadioStepStationDown);
    TuneDown.AccentTint   = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::RadioStepStationDown, TuneDown);

    CommandCapsuleDescriptor TuneUp = TuneDown;
    TuneUp.CenterX      = 1144.0f;
    TuneUp.LabelText    = "Seek +  >";
    TuneUp.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::RadioStepStationUp);
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::RadioStepStationUp, TuneUp);
}

void CenterConsoleHmiEncoder::EncodeAppearanceThemePage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    /*Reading*/,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);
    GraphicalInterfaceWidgets::AppendApplicationTopBar(
        OutBuffer, HitRegions_, Typeface, 28.0f, 48.0f, 1224.0f,
        "Themes & Cluster", "Personalize digital instrument cluster & Material You accent",
        Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack, Accent);

    static constexpr std::array<const char*, 5u> kThemeTitles {{
        "Sport Chrono G-Meter",
        "Apex Hockey Ribbon",
        "Luxury Filigree",
        "Cobalt Dual-Dial",
        "GT 10K Quad-Wing",
    }};

    for (uint8_t Idx = 0u; Idx < 5u; ++Idx)
    {
        const HmiTouchCommand Cmd = static_cast<HmiTouchCommand>(
            static_cast<uint8_t>(HmiTouchCommand::ThemeSelectCluster0) + Idx);
        const float Cx  = 148.0f + static_cast<float>(Idx) * 246.0f;
        const bool  Sel = (static_cast<uint8_t>(Configuration.ClusterTheme) == Idx);

        SurfaceContainerDescriptor Tile {};
        Tile.CenterX            = Cx;
        Tile.CenterY            = 274.0f;
        Tile.WidthPx            = 226.0f;
        Tile.HeightPx           = 264.0f;
        Tile.CornerRadiusPx     = 26.0f;
        Tile.OutlineThicknessPx = Sel ? 2.0f : 0.0f;
        Tile.PrimaryTint        = Sel ? RgbaColor{ 0.14f, 0.20f, 0.32f, 0.98f } : RgbaColor{ 0.095f, 0.114f, 0.158f, 0.96f };
        Tile.SecondaryTint      = Sel ? Accent : Tile.PrimaryTint;
        GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, Tile);

        SquircleIconDescriptor DialIcon {};
        DialIcon.CenterX     = Cx;
        DialIcon.CenterY     = 218.0f;
        DialIcon.DimensionPx = 68.0f;
        DialIcon.Motif       = ApplicationIconMotif::ChronoGauge;
        GraphicalInterfaceWidgets::AppendSquircleApplicationIcon(OutBuffer, nullptr, Typeface, HmiTouchCommand::None, DialIcon);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kThemeTitles[Idx],
            Cx, 294.0f, 13.5f, { 0.96f, 0.98f, 1.00f, 1.0f }, TextHorizontalAlign::Center, 0.15f);

        CommandCapsuleDescriptor ApplyBtn {};
        ApplyBtn.CenterX       = Cx;
        ApplyBtn.CenterY       = 358.0f;
        ApplyBtn.WidthPx       = 148.0f;
        ApplyBtn.HeightPx      = 38.0f;
        ApplyBtn.LabelText     = Sel ? "Active" : "Apply";
        ApplyBtn.FilledPrimary = Sel;
        ApplyBtn.HoveredFocus  = (Configuration.HoveredCommand == Cmd);
        ApplyBtn.AccentTint    = Accent;
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, Cmd, ApplyBtn);
    }

    AppendRowSettingContainer(
        OutBuffer, Typeface, 640.0f, 526.0f, 1224.0f, 136.0f,
        "Passenger dashboard complication layout", "Cycle horological, EV dynamics & bento driver dock widgets");

    CommandCapsuleDescriptor CycleDash {};
    CycleDash.CenterX       = 1096.0f;
    CycleDash.CenterY       = 526.0f;
    CycleDash.WidthPx       = 228.0f;
    CycleDash.HeightPx      = 44.0f;
    CycleDash.LabelText     = "Cycle widget layout";
    CycleDash.FilledPrimary = true;
    CycleDash.HoveredFocus  = (Configuration.HoveredCommand == HmiTouchCommand::ThemeCycleDashWidgets);
    CycleDash.AccentTint    = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ThemeCycleDashWidgets, CycleDash);
}

void CenterConsoleHmiEncoder::EncodeTelemetryStoragePage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    /*Reading*/,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);
    GraphicalInterfaceWidgets::AppendApplicationTopBar(
        OutBuffer, HitRegions_, Typeface, 28.0f, 48.0f, 1224.0f,
        "Files", "Internal NVMe drive recorder, telemetry logs & lossless audio",
        Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack, Accent);

    static constexpr std::array<const char*, 5u> kFileNames {{
        "Dashcam_Front4K_2026_11_30.mp4",
        "ECU_Telemetry_Log_Session04.csv",
        "M83_Midnight_City_24bit.flac",
        "Track_Chrono_SectorDelta.json",
        "Cabin_Lighting_Profile_GT.toml",
    }};
    static constexpr std::array<const char*, 5u> kFileSizes {{
        "1.42 GB  |  4K 60fps HDR10",
        "18.4 MB  |  200 Hz CAN-FD trace",
        "68.2 MB  |  96 kHz / 24-bit FLAC",
        "2.1 MB   |  GPS + Lateral-G replay",
        "48 KB    |  Material You preset",
    }};

    for (uint8_t Idx = 0u; Idx < 5u; ++Idx)
    {
        const HmiTouchCommand Cmd = static_cast<HmiTouchCommand>(
            static_cast<uint8_t>(HmiTouchCommand::StorageSelectSlot0) + Idx);
        const float Ry  = 152.0f + static_cast<float>(Idx) * 98.0f;
        const bool  Sel = (Configuration.StorageSelectedSlot == Idx);

        GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, Cmd, 640.0f, Ry, 1224.0f, 84.0f);
        AppendRowSettingContainer(OutBuffer, Typeface, 640.0f, Ry, 1224.0f, 84.0f, kFileNames[Idx], kFileSizes[Idx]);
        if (Sel)
        {
            CommandCapsuleDescriptor Tag {};
            Tag.CenterX       = 1156.0f;
            Tag.CenterY       = Ry;
            Tag.WidthPx       = 136.0f;
            Tag.HeightPx      = 36.0f;
            Tag.LabelText     = "Selected";
            Tag.FilledPrimary = true;
            Tag.AccentTint    = Accent;
            GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, nullptr, Typeface, HmiTouchCommand::None, Tag);
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                        TOUCH HIT-TESTING & COMMAND ROUTING
//------------------------------------------------------------------------------------------------------------------------

HmiTouchCommand CenterConsoleHmiEncoder::ResolveTouchCommand(float NormalizedU, float NormalizedV) const noexcept
{
    const float Px = NormalizedU * static_cast<float>(LastWidthPx_);
    const float Py = NormalizedV * static_cast<float>(LastHeightPx_);

    for (auto It = HitRegions_.rbegin(); It != HitRegions_.rend(); ++It)
    {
        if (Px >= It->MinX && Px <= It->MaxX && Py >= It->MinY && Py <= It->MaxY)
        {
            return It->Command;
        }
    }
    return HmiTouchCommand::None;
}

void CenterConsoleHmiEncoder::ApplyTouchCommand(
    HmiTouchCommand              Command,
    HmiInteractiveConfiguration& InOutConfiguration) noexcept
{
    switch (Command)
    {
        case HmiTouchCommand::SelectPageNavigation:
            InOutConfiguration.ActivePage          = HmiPageCategory::RouteNavigation;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::SelectPageDynamics:
            InOutConfiguration.ActivePage          = HmiPageCategory::VehicleDynamics;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::SelectPageClimate:
            InOutConfiguration.ActivePage          = HmiPageCategory::CabinClimate;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::SelectPageCamera:
            InOutConfiguration.ActivePage          = HmiPageCategory::CameraTelemetry;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::SelectPageMedia:
            InOutConfiguration.ActivePage          = HmiPageCategory::MediaAcoustics;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::OpenAppLauncherGrid:
        case HmiTouchCommand::OpenAndroidHomeScreen:
            InOutConfiguration.ActivePage          = HmiPageCategory::AppLauncherHome;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::OpenAllAppsDrawer:
            InOutConfiguration.ActivePage          = HmiPageCategory::AppLauncherHome;
            InOutConfiguration.LauncherAllAppsOpen = true;
            break;
        case HmiTouchCommand::OpenRecentAppsOverview:
            InOutConfiguration.ActivePage          = HmiPageCategory::RecentAppsOverview;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::AndroidNavigateBack:
            if (InOutConfiguration.ActivePage == HmiPageCategory::AppLauncherHome &&
                InOutConfiguration.LauncherAllAppsOpen)
            {
                InOutConfiguration.LauncherAllAppsOpen = false;
            }
            else
            {
                InOutConfiguration.ActivePage          = HmiPageCategory::AppLauncherHome;
                InOutConfiguration.LauncherAllAppsOpen = false;
            }
            break;
        case HmiTouchCommand::LaunchCarCustomizerApp:
            InOutConfiguration.ActivePage          = HmiPageCategory::VehicleCustomizerApp;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::LaunchEditorialFeedApp:
            InOutConfiguration.ActivePage          = HmiPageCategory::EditorialFeedApp;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::LaunchApplicationMarket:
            InOutConfiguration.ActivePage          = HmiPageCategory::ApplicationMarketApp;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::LaunchArcadeGameApp:
            InOutConfiguration.ActivePage          = HmiPageCategory::ArcadeRacerApp;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::LaunchAppearanceApp:
            InOutConfiguration.ActivePage          = HmiPageCategory::AppearanceThemeApp;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::LaunchStorageFilesApp:
            InOutConfiguration.ActivePage          = HmiPageCategory::TelemetryStorageApp;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::LaunchMessagingApp:
            InOutConfiguration.ActivePage          = HmiPageCategory::MessagingChatApp;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;

        case HmiTouchCommand::SelectDriveComfort:
            InOutConfiguration.DriveProfile          = VehicleDriveProfile::Comfort;
            InOutConfiguration.SuspensionStiffness01 = 0.32f;
            break;
        case HmiTouchCommand::SelectDriveSport:
            InOutConfiguration.DriveProfile          = VehicleDriveProfile::Sport;
            InOutConfiguration.SuspensionStiffness01 = 0.68f;
            break;
        case HmiTouchCommand::SelectDriveTrack:
            InOutConfiguration.DriveProfile          = VehicleDriveProfile::Track;
            InOutConfiguration.SuspensionStiffness01 = 0.92f;
            break;
        case HmiTouchCommand::SelectDriveDrift:
            InOutConfiguration.DriveProfile          = VehicleDriveProfile::Drift;
            InOutConfiguration.StabilityEscEnabled   = false;
            break;

        case HmiTouchCommand::ToggleStabilityEsc:
            InOutConfiguration.StabilityEscEnabled = !InOutConfiguration.StabilityEscEnabled;
            break;
        case HmiTouchCommand::ToggleTractionTcs:
            InOutConfiguration.TractionTcsEnabled = !InOutConfiguration.TractionTcsEnabled;
            break;
        case HmiTouchCommand::ToggleAeroWing:
            InOutConfiguration.ActiveAeroEnabled = !InOutConfiguration.ActiveAeroEnabled;
            break;
        case HmiTouchCommand::CycleClusterTheme:
            InOutConfiguration.ClusterTheme = static_cast<ClusterDesignTheme>(
                (static_cast<uint8_t>(InOutConfiguration.ClusterTheme) + 1u) %
                static_cast<uint8_t>(ClusterDesignTheme::Count));
            break;

        case HmiTouchCommand::DriverTempUp:
            InOutConfiguration.DriverTempCelsius = std::min(28.0f, InOutConfiguration.DriverTempCelsius + 0.5f);
            break;
        case HmiTouchCommand::DriverTempDown:
            InOutConfiguration.DriverTempCelsius = std::max(16.0f, InOutConfiguration.DriverTempCelsius - 0.5f);
            break;
        case HmiTouchCommand::PassengerTempUp:
            InOutConfiguration.PassengerTempCelsius = std::min(28.0f, InOutConfiguration.PassengerTempCelsius + 0.5f);
            break;
        case HmiTouchCommand::PassengerTempDown:
            InOutConfiguration.PassengerTempCelsius = std::max(16.0f, InOutConfiguration.PassengerTempCelsius - 0.5f);
            break;
        case HmiTouchCommand::FanSpeedStep:
            InOutConfiguration.CabinFanLevel = (InOutConfiguration.CabinFanLevel + 1u) % 8u;
            break;
        case HmiTouchCommand::ToggleSeatHeatLeft:
            InOutConfiguration.LeftSeatHeatLevel = (InOutConfiguration.LeftSeatHeatLevel + 1u) % 4u;
            break;
        case HmiTouchCommand::ToggleSeatHeatRight:
            InOutConfiguration.RightSeatHeatLevel = (InOutConfiguration.RightSeatHeatLevel + 1u) % 4u;
            break;
        case HmiTouchCommand::ToggleWindshieldHud:
            InOutConfiguration.WindshieldHudEnabled = !InOutConfiguration.WindshieldHudEnabled;
            break;
        case HmiTouchCommand::CycleCameraSource:
            InOutConfiguration.CameraSource = static_cast<CameraViewpointSource>(
                (static_cast<uint8_t>(InOutConfiguration.CameraSource) + 1u) %
                static_cast<uint8_t>(CameraViewpointSource::Count));
            break;
        case HmiTouchCommand::RouteZoomIn:
            InOutConfiguration.NavigationZoomLevel = std::min(2.2f, InOutConfiguration.NavigationZoomLevel + 0.25f);
            break;
        case HmiTouchCommand::RouteZoomOut:
            InOutConfiguration.NavigationZoomLevel = std::max(0.6f, InOutConfiguration.NavigationZoomLevel - 0.25f);
            break;
        case HmiTouchCommand::ToggleMediaPlayback:
            InOutConfiguration.MediaPlaying = !InOutConfiguration.MediaPlaying;
            break;
        case HmiTouchCommand::PreviousMediaTrack:
            InOutConfiguration.MediaTrackIndex = (InOutConfiguration.MediaTrackIndex + 2u) % 3u;
            break;
        case HmiTouchCommand::NextMediaTrack:
            InOutConfiguration.MediaTrackIndex = (InOutConfiguration.MediaTrackIndex + 1u) % 3u;
            break;
        case HmiTouchCommand::ToggleMediaShuffle:
            InOutConfiguration.MediaShuffleEnabled = !InOutConfiguration.MediaShuffleEnabled;
            break;
        case HmiTouchCommand::ToggleMediaMute:
            InOutConfiguration.MediaMuted = !InOutConfiguration.MediaMuted;
            break;
        case HmiTouchCommand::ToggleMediaRepeat:
            InOutConfiguration.MediaRepeatEnabled = !InOutConfiguration.MediaRepeatEnabled;
            break;

        // Car Settings sections & controls
        case HmiTouchCommand::SelectCustomizerLighting:
            InOutConfiguration.CustomizerSection = VehicleCustomizerSection::ExteriorCabinLighting;
            break;
        case HmiTouchCommand::SelectCustomizerSuspension:
            InOutConfiguration.CustomizerSection = VehicleCustomizerSection::AdaptiveAirSuspension;
            break;
        case HmiTouchCommand::SelectCustomizerSeating:
            InOutConfiguration.CustomizerSection = VehicleCustomizerSection::CabinSeatingLayout;
            break;
        case HmiTouchCommand::CycleHeadlampMode:
            InOutConfiguration.HeadlampMode = static_cast<ExteriorHeadlampMode>(
                (static_cast<uint8_t>(InOutConfiguration.HeadlampMode) + 1u) %
                static_cast<uint8_t>(ExteriorHeadlampMode::Count));
            break;
        case HmiTouchCommand::SelectHeadlampOff:
            InOutConfiguration.HeadlampMode = ExteriorHeadlampMode::Off;
            break;
        case HmiTouchCommand::SelectHeadlampLow:
            InOutConfiguration.HeadlampMode = ExteriorHeadlampMode::LowBeam;
            break;
        case HmiTouchCommand::SelectHeadlampMatrix:
            InOutConfiguration.HeadlampMode = ExteriorHeadlampMode::MatrixAuto;
            break;
        case HmiTouchCommand::SelectHeadlampLaser:
            InOutConfiguration.HeadlampMode = ExteriorHeadlampMode::LaserHigh;
            break;
        case HmiTouchCommand::ToggleDaytimeSignature:
            InOutConfiguration.DaytimeSignatureAmber = !InOutConfiguration.DaytimeSignatureAmber;
            break;
        case HmiTouchCommand::ToggleWelcomeCarpet:
            InOutConfiguration.WelcomeLightCarpetActive = !InOutConfiguration.WelcomeLightCarpetActive;
            break;
        case HmiTouchCommand::SelectAmbientSwatch0:
        case HmiTouchCommand::SelectAmbientSwatch1:
        case HmiTouchCommand::SelectAmbientSwatch2:
        case HmiTouchCommand::SelectAmbientSwatch3:
        case HmiTouchCommand::SelectAmbientSwatch4:
            InOutConfiguration.CabinAmbientColorIndex = static_cast<uint8_t>(
                static_cast<uint8_t>(Command) - static_cast<uint8_t>(HmiTouchCommand::SelectAmbientSwatch0));
            break;

        case HmiTouchCommand::SelectRideHeightLow:
            InOutConfiguration.RideHeightPreset            = SuspensionHeightPreset::TrackLowered;
            InOutConfiguration.RideHeightMillimeters       = -25.0f;
            InOutConfiguration.SuspensionBounceDemoActive  = false;
            break;
        case HmiTouchCommand::SelectRideHeightNormal:
            InOutConfiguration.RideHeightPreset            = SuspensionHeightPreset::NormalRoad;
            InOutConfiguration.RideHeightMillimeters       = 0.0f;
            InOutConfiguration.SuspensionBounceDemoActive  = false;
            break;
        case HmiTouchCommand::SelectRideHeightLift:
            InOutConfiguration.RideHeightPreset            = SuspensionHeightPreset::RampLift;
            InOutConfiguration.RideHeightMillimeters       = 45.0f;
            InOutConfiguration.SuspensionBounceDemoActive  = false;
            break;
        case HmiTouchCommand::RideHeightDecrease:
            InOutConfiguration.SuspensionBounceDemoActive = false;
            InOutConfiguration.RideHeightMillimeters      = std::max(-45.0f, InOutConfiguration.RideHeightMillimeters - 10.0f);
            if (InOutConfiguration.RideHeightMillimeters <= -15.0f)      InOutConfiguration.RideHeightPreset = SuspensionHeightPreset::TrackLowered;
            else if (InOutConfiguration.RideHeightMillimeters >= 15.0f)  InOutConfiguration.RideHeightPreset = SuspensionHeightPreset::RampLift;
            else                                                         InOutConfiguration.RideHeightPreset = SuspensionHeightPreset::NormalRoad;
            break;
        case HmiTouchCommand::RideHeightIncrease:
            InOutConfiguration.SuspensionBounceDemoActive = false;
            InOutConfiguration.RideHeightMillimeters      = std::min(65.0f, InOutConfiguration.RideHeightMillimeters + 10.0f);
            if (InOutConfiguration.RideHeightMillimeters <= -15.0f)      InOutConfiguration.RideHeightPreset = SuspensionHeightPreset::TrackLowered;
            else if (InOutConfiguration.RideHeightMillimeters >= 15.0f)  InOutConfiguration.RideHeightPreset = SuspensionHeightPreset::RampLift;
            else                                                         InOutConfiguration.RideHeightPreset = SuspensionHeightPreset::NormalRoad;
            break;
        case HmiTouchCommand::ToggleSuspensionBounceDemo:
            InOutConfiguration.SuspensionBounceDemoActive = !InOutConfiguration.SuspensionBounceDemoActive;
            break;
        case HmiTouchCommand::SuspensionSoften:
            InOutConfiguration.SuspensionStiffness01 = std::max(0.10f, InOutConfiguration.SuspensionStiffness01 - 0.12f);
            break;
        case HmiTouchCommand::SuspensionStiffen:
            InOutConfiguration.SuspensionStiffness01 = std::min(1.00f, InOutConfiguration.SuspensionStiffness01 + 0.12f);
            break;
        case HmiTouchCommand::ToggleAntiRollBar:
            InOutConfiguration.AntiRollFirmActive = !InOutConfiguration.AntiRollFirmActive;
            break;

        case HmiTouchCommand::SelectSeatingSport:
            InOutConfiguration.SeatingPreset       = CabinSeatingPreset::DriverSport;
            InOutConfiguration.SeatReclineDegrees  = 18.0f;
            InOutConfiguration.SeatSlideNormalized = 0.45f;
            break;
        case HmiTouchCommand::SelectSeatingLounge:
            InOutConfiguration.SeatingPreset       = CabinSeatingPreset::ExecutiveLounge;
            InOutConfiguration.SeatReclineDegrees  = 42.0f;
            InOutConfiguration.SeatSlideNormalized = 0.82f;
            InOutConfiguration.SeatMassageMode     = 1u;
            break;
        case HmiTouchCommand::SelectSeatingCargo:
            InOutConfiguration.SeatingPreset       = CabinSeatingPreset::CargoFlatFold;
            InOutConfiguration.SeatReclineDegrees  = 20.0f;
            InOutConfiguration.SeatSlideNormalized = 0.40f;
            break;
        case HmiTouchCommand::SelectSeatingCamp:
            InOutConfiguration.SeatingPreset       = CabinSeatingPreset::CampRelax;
            InOutConfiguration.SeatReclineDegrees  = 46.0f;
            InOutConfiguration.SeatSlideNormalized = 0.90f;
            break;
        case HmiTouchCommand::SeatReclineDecrease:
            InOutConfiguration.SeatReclineDegrees = std::max(14.0f, InOutConfiguration.SeatReclineDegrees - 4.0f);
            break;
        case HmiTouchCommand::SeatReclineIncrease:
            InOutConfiguration.SeatReclineDegrees = std::min(46.0f, InOutConfiguration.SeatReclineDegrees + 4.0f);
            break;
        case HmiTouchCommand::SeatSlideForward:
            InOutConfiguration.SeatSlideNormalized = std::max(0.0f, InOutConfiguration.SeatSlideNormalized - 0.10f);
            break;
        case HmiTouchCommand::SeatSlideRearward:
            InOutConfiguration.SeatSlideNormalized = std::min(1.0f, InOutConfiguration.SeatSlideNormalized + 0.10f);
            break;
        case HmiTouchCommand::CycleSeatMassageMode:
            InOutConfiguration.SeatMassageMode = static_cast<uint8_t>((InOutConfiguration.SeatMassageMode + 1u) % 3u);
            break;

        // Discover Feed
        case HmiTouchCommand::FeedPreviousStory:
            InOutConfiguration.FeedArticleIndex = static_cast<uint8_t>((InOutConfiguration.FeedArticleIndex + 3u) % 4u);
            break;
        case HmiTouchCommand::FeedNextStory:
            InOutConfiguration.FeedArticleIndex = static_cast<uint8_t>((InOutConfiguration.FeedArticleIndex + 1u) % 4u);
            break;
        case HmiTouchCommand::FeedSelectStory0:
        case HmiTouchCommand::FeedSelectStory1:
        case HmiTouchCommand::FeedSelectStory2:
        case HmiTouchCommand::FeedSelectStory3:
            InOutConfiguration.FeedArticleIndex = static_cast<uint8_t>(
                static_cast<uint8_t>(Command) - static_cast<uint8_t>(HmiTouchCommand::FeedSelectStory0));
            break;
        case HmiTouchCommand::FeedToggleLike:
            InOutConfiguration.FeedLikedMask ^= static_cast<uint8_t>(1u << (InOutConfiguration.FeedArticleIndex % 4u));
            break;
        case HmiTouchCommand::FeedToggleBookmark:
            InOutConfiguration.FeedSavedMask ^= static_cast<uint8_t>(1u << (InOutConfiguration.FeedArticleIndex % 4u));
            break;
        case HmiTouchCommand::FeedToggleReader:
            InOutConfiguration.FeedReaderExpanded = !InOutConfiguration.FeedReaderExpanded;
            break;

        // Play Store
        case HmiTouchCommand::MarketFilterAll:
            InOutConfiguration.MarketCategoryIndex = 0u;
            break;
        case HmiTouchCommand::MarketFilterDriving:
            InOutConfiguration.MarketCategoryIndex = 1u;
            break;
        case HmiTouchCommand::MarketFilterMedia:
            InOutConfiguration.MarketCategoryIndex = 2u;
            break;
        case HmiTouchCommand::MarketTriggerSlot0:
        case HmiTouchCommand::MarketTriggerSlot1:
        case HmiTouchCommand::MarketTriggerSlot2:
        case HmiTouchCommand::MarketTriggerSlot3:
        case HmiTouchCommand::MarketTriggerSlot4:
        case HmiTouchCommand::MarketTriggerSlot5:
        {
            const uint8_t Slot = static_cast<uint8_t>(
                static_cast<uint8_t>(Command) - static_cast<uint8_t>(HmiTouchCommand::MarketTriggerSlot0));
            const uint8_t Bit = static_cast<uint8_t>(1u << Slot);
            if ((InOutConfiguration.MarketInstalledMask & Bit) != 0u)
            {
                if (Slot == 0u)      InOutConfiguration.ActivePage = HmiPageCategory::VehicleDynamics;
                else if (Slot == 1u) InOutConfiguration.ActivePage = HmiPageCategory::MediaAcoustics;
                else if (Slot == 2u) InOutConfiguration.ActivePage = HmiPageCategory::CabinClimate;
                else                 InOutConfiguration.MarketInstalledMask &= static_cast<uint8_t>(~Bit);
            }
            else if (InOutConfiguration.MarketDownloadingSlot < 0)
            {
                InOutConfiguration.MarketDownloadingSlot    = static_cast<int8_t>(Slot);
                InOutConfiguration.MarketDownloadProgress01 = 0.08f;
            }
            break;
        }

        // Game Center (3-Game 3D ControlVehicle Motorsport Suite)
        case HmiTouchCommand::ArcadeSelectGameOutrun:
        case HmiTouchCommand::ArcadeSelectGameDrift:
        case HmiTouchCommand::ArcadeSelectGameSlalom:
        {
            if (Command == HmiTouchCommand::ArcadeSelectGameOutrun)      InOutConfiguration.ArcadeSelectedGame = ArcadeGameSelection::HighwayOutrun;
            else if (Command == HmiTouchCommand::ArcadeSelectGameDrift)  InOutConfiguration.ArcadeSelectedGame = ArcadeGameSelection::TougeDriftArena;
            else                                                         InOutConfiguration.ArcadeSelectedGame = ArcadeGameSelection::ParktronicSlalom;
            InOutConfiguration.ArcadeRoundOver          = false;
            InOutConfiguration.ArcadeShieldCount        = 3u;
            InOutConfiguration.ArcadePlayerLane         = 1;
            InOutConfiguration.ArcadeComboMultiplier    = 1u;
            InOutConfiguration.ArcadeComboTimerSec      = 0.0f;
            InOutConfiguration.ArcadeNearMissFlashSec   = 0.0f;
            InOutConfiguration.ArcadeBoostRemainingSec  = 0.0f;
            InOutConfiguration.ArcadeHitCooldownSec     = 0.0f;
            InOutConfiguration.ArcadeSlalomPosX         = -13.0f;
            InOutConfiguration.ArcadeSlalomPosY         = -2.4f;
            InOutConfiguration.ArcadeSlalomHeadingRad   = 0.0f;
            InOutConfiguration.ArcadeSlalomReverseGear  = false;
            break;
        }
        case HmiTouchCommand::ArcadeToggleGearReverse:
            InOutConfiguration.ArcadeSlalomReverseGear = !InOutConfiguration.ArcadeSlalomReverseGear;
            break;
        case HmiTouchCommand::ArcadeSteerLeft:
            if (!InOutConfiguration.ArcadeRoundOver)
            {
                InOutConfiguration.ArcadePlayerLane = static_cast<int8_t>(std::max<int>(0, InOutConfiguration.ArcadePlayerLane - 1));
            }
            break;
        case HmiTouchCommand::ArcadeSteerRight:
            if (!InOutConfiguration.ArcadeRoundOver)
            {
                InOutConfiguration.ArcadePlayerLane = static_cast<int8_t>(std::min<int>(2, InOutConfiguration.ArcadePlayerLane + 1));
            }
            break;
        case HmiTouchCommand::ArcadeSelectLane0:
        case HmiTouchCommand::ArcadeSelectLane1:
        case HmiTouchCommand::ArcadeSelectLane2:
            if (!InOutConfiguration.ArcadeRoundOver)
            {
                InOutConfiguration.ArcadePlayerLane = static_cast<int8_t>(
                    static_cast<uint8_t>(Command) - static_cast<uint8_t>(HmiTouchCommand::ArcadeSelectLane0));
            }
            break;
        case HmiTouchCommand::ArcadeTriggerBoost:
            if (!InOutConfiguration.ArcadeRoundOver && InOutConfiguration.ArcadeBoostRemainingSec <= 0.05f)
            {
                InOutConfiguration.ArcadeBoostRemainingSec = 2.4f;
            }
            break;
        case HmiTouchCommand::ArcadePlayAgain:
            InOutConfiguration.ArcadeRoundOver          = false;
            InOutConfiguration.ArcadeScorePoints        = 0u;
            InOutConfiguration.ArcadeShieldCount        = 3u;
            InOutConfiguration.ArcadePlayerLane         = 1;
            InOutConfiguration.ArcadeComboMultiplier    = 1u;
            InOutConfiguration.ArcadeComboTimerSec      = 0.0f;
            InOutConfiguration.ArcadeNearMissFlashSec   = 0.0f;
            InOutConfiguration.ArcadeTrafficProgress01  = { 0.08f, 0.44f, 0.76f };
            InOutConfiguration.ArcadeTrafficLane        = { 0u, 2u, 0u };
            InOutConfiguration.ArcadeBonusOrbProgress01 = 0.28f;
            InOutConfiguration.ArcadeBonusOrbLane       = 1u;
            InOutConfiguration.ArcadeBoostRemainingSec  = 0.0f;
            InOutConfiguration.ArcadeHitCooldownSec     = 0.0f;
            InOutConfiguration.ArcadeSlalomPosX         = -13.0f;
            InOutConfiguration.ArcadeSlalomPosY         = -2.4f;
            InOutConfiguration.ArcadeSlalomHeadingRad   = 0.0f;
            InOutConfiguration.ArcadeSlalomReverseGear  = false;
            break;

        // Themes & Files
        case HmiTouchCommand::ThemeSelectCluster0:
        case HmiTouchCommand::ThemeSelectCluster1:
        case HmiTouchCommand::ThemeSelectCluster2:
        case HmiTouchCommand::ThemeSelectCluster3:
        case HmiTouchCommand::ThemeSelectCluster4:
            InOutConfiguration.ClusterTheme = static_cast<ClusterDesignTheme>(
                static_cast<uint8_t>(Command) - static_cast<uint8_t>(HmiTouchCommand::ThemeSelectCluster0));
            break;
        case HmiTouchCommand::ThemeCycleDashWidgets:
            InOutConfiguration.WidgetLayout = static_cast<DashboardWidgetLayout>(
                (static_cast<uint8_t>(InOutConfiguration.WidgetLayout) + 1u) %
                static_cast<uint8_t>(DashboardWidgetLayout::Count));
            break;
        case HmiTouchCommand::RadioStepStationDown:
            InOutConfiguration.RadioFrequencyMhz = std::max(88.1f, InOutConfiguration.RadioFrequencyMhz - 0.4f);
            break;
        case HmiTouchCommand::RadioStepStationUp:
            InOutConfiguration.RadioFrequencyMhz = std::min(107.9f, InOutConfiguration.RadioFrequencyMhz + 0.4f);
            break;
        case HmiTouchCommand::StorageSelectSlot0:
        case HmiTouchCommand::StorageSelectSlot1:
        case HmiTouchCommand::StorageSelectSlot2:
        case HmiTouchCommand::StorageSelectSlot3:
        case HmiTouchCommand::StorageSelectSlot4:
            InOutConfiguration.StorageSelectedSlot = static_cast<uint8_t>(
                static_cast<uint8_t>(Command) - static_cast<uint8_t>(HmiTouchCommand::StorageSelectSlot0));
            break;

        // 3-Column Messenger Application interactive commands
        case HmiTouchCommand::MessengerSelectThread0:
        case HmiTouchCommand::MessengerSelectThread1:
        case HmiTouchCommand::MessengerSelectThread2:
        case HmiTouchCommand::MessengerSelectThread3:
        case HmiTouchCommand::MessengerSelectThread4:
        case HmiTouchCommand::MessengerSelectThread5:
        case HmiTouchCommand::MessengerSelectThread6:
        case HmiTouchCommand::MessengerSelectThread7:
            InOutConfiguration.MessengerSelectedThread = static_cast<uint8_t>(
                static_cast<uint8_t>(Command) - static_cast<uint8_t>(HmiTouchCommand::MessengerSelectThread0));
            InOutConfiguration.MessengerSentMessageCount = 0u;
            break;
        case HmiTouchCommand::MessengerToggleLightTheme:
            InOutConfiguration.MessengerLightTheme = !InOutConfiguration.MessengerLightTheme;
            break;
        case HmiTouchCommand::MessengerCycleAccentTint:
            InOutConfiguration.MessengerAccentTintIndex = static_cast<uint8_t>((InOutConfiguration.MessengerAccentTintIndex + 1u) % 5u);
            break;
        case HmiTouchCommand::MessengerCycleEmojiSymbol:
            InOutConfiguration.MessengerEmojiIndex = static_cast<uint8_t>((InOutConfiguration.MessengerEmojiIndex + 1u) % 4u);
            break;
        case HmiTouchCommand::MessengerSendQuickMessage:
            InOutConfiguration.MessengerSentMessageCount = static_cast<uint8_t>(InOutConfiguration.MessengerSentMessageCount + 1u);
            break;
        case HmiTouchCommand::MessengerToggleVoiceCall:
            InOutConfiguration.MessengerVoiceCallActive = !InOutConfiguration.MessengerVoiceCallActive;
            if (InOutConfiguration.MessengerVoiceCallActive) InOutConfiguration.MessengerVideoCallActive = false;
            else InOutConfiguration.MessengerCallTimerSec = 0.0f;
            break;
        case HmiTouchCommand::MessengerToggleVideoCall:
            InOutConfiguration.MessengerVideoCallActive = !InOutConfiguration.MessengerVideoCallActive;
            if (InOutConfiguration.MessengerVideoCallActive) InOutConfiguration.MessengerVoiceCallActive = false;
            else InOutConfiguration.MessengerCallTimerSec = 0.0f;
            break;
        case HmiTouchCommand::MessengerCyclePhotoOffset:
            InOutConfiguration.MessengerPhotoPageOffset = static_cast<uint8_t>((InOutConfiguration.MessengerPhotoPageOffset + 1u) % 3u);
            break;

        // Android 14 OS Lifecycle, Control Shade, Paint Finish, Sensors, Tyres & Powertrain
        case HmiTouchCommand::SystemUnlockScreen:
            InOutConfiguration.LifecyclePhase      = OsLifecyclePhase::Active;
            InOutConfiguration.LockSwipeProgress01 = 0.0f;
            InOutConfiguration.OsIdleSeconds       = 0.0f;
            break;
        case HmiTouchCommand::SystemLockScreenNow:
            InOutConfiguration.LifecyclePhase    = OsLifecyclePhase::LockScreen;
            InOutConfiguration.ControlShadeOpen  = false;
            break;
        case HmiTouchCommand::SystemReplayBoot:
            InOutConfiguration.LifecyclePhase    = OsLifecyclePhase::Boot;
            InOutConfiguration.BootProgress01    = 0.0f;
            InOutConfiguration.ControlShadeOpen  = false;
            break;
        case HmiTouchCommand::SystemToggleControlShade:
            InOutConfiguration.ControlShadeOpen  = !InOutConfiguration.ControlShadeOpen;
            break;
        case HmiTouchCommand::SystemWakeScreensaver:
            InOutConfiguration.LifecyclePhase    = OsLifecyclePhase::LockScreen;
            InOutConfiguration.OsIdleSeconds     = 0.0f;
            break;
        case HmiTouchCommand::SystemTriggerScreensaver:
            InOutConfiguration.LifecyclePhase    = OsLifecyclePhase::Screensaver;
            InOutConfiguration.ControlShadeOpen  = false;
            break;
        case HmiTouchCommand::SystemSelectHomePage0:
            InOutConfiguration.ActivePage          = HmiPageCategory::AppLauncherHome;
            InOutConfiguration.LauncherAllAppsOpen = false;
            InOutConfiguration.HomePageIndex       = 0u;
            break;
        case HmiTouchCommand::SystemSelectHomePage1:
            InOutConfiguration.ActivePage          = HmiPageCategory::AppLauncherHome;
            InOutConfiguration.LauncherAllAppsOpen = true;
            InOutConfiguration.HomePageIndex       = 1u;
            break;
        case HmiTouchCommand::SystemSelectHomePage2:
            InOutConfiguration.ActivePage          = HmiPageCategory::AppLauncherHome;
            InOutConfiguration.LauncherAllAppsOpen = false;
            InOutConfiguration.HomePageIndex       = 2u;
            break;
        case HmiTouchCommand::SystemOpenOsSettings:
            InOutConfiguration.ActivePage          = HmiPageCategory::OsSettingsApp;
            InOutConfiguration.ControlShadeOpen    = false;
            break;
        case HmiTouchCommand::SystemCycleWallpaper:
            InOutConfiguration.OsWallpaperIndex    = static_cast<uint8_t>((InOutConfiguration.OsWallpaperIndex + 1u) % 4u);
            break;
        case HmiTouchCommand::SystemCycleAnimSpeed:
            InOutConfiguration.OsAnimSpeedIndex    = static_cast<uint8_t>((InOutConfiguration.OsAnimSpeedIndex + 1u) % 3u);
            break;
        case HmiTouchCommand::SystemToggleMicroAnims:
            InOutConfiguration.OsMicroAnimsEnabled = !InOutConfiguration.OsMicroAnimsEnabled;
            break;
        case HmiTouchCommand::SystemCycleScreensaverTime:
            InOutConfiguration.OsScreensaverTimeIndex = static_cast<uint8_t>((InOutConfiguration.OsScreensaverTimeIndex + 1u) % 3u);
            break;
        case HmiTouchCommand::SelectCustomizerPaint:
            InOutConfiguration.CustomizerSection   = VehicleCustomizerSection::ExteriorPaintFinish;
            break;
        case HmiTouchCommand::LaunchPaintFinishApp:
            InOutConfiguration.ActivePage          = HmiPageCategory::VehicleCustomizerApp;
            InOutConfiguration.CustomizerSection   = VehicleCustomizerSection::ExteriorPaintFinish;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::SelectPaintPreset0:
        case HmiTouchCommand::SelectPaintPreset1:
        case HmiTouchCommand::SelectPaintPreset2:
        case HmiTouchCommand::SelectPaintPreset3:
        case HmiTouchCommand::SelectPaintPreset4:
        case HmiTouchCommand::SelectPaintPreset5:
        case HmiTouchCommand::SelectPaintPreset6:
        case HmiTouchCommand::SelectPaintPreset7:
        {
            const uint8_t NextIdx = static_cast<uint8_t>(
                static_cast<uint8_t>(Command) - static_cast<uint8_t>(HmiTouchCommand::SelectPaintPreset0));
            InOutConfiguration.PreviousPaintFinishIndex = InOutConfiguration.PaintFinishIndex;
            InOutConfiguration.PaintFinishIndex         = NextIdx;
            InOutConfiguration.PaintWaveOriginMeters    = { 0.0f, 0.35f, 0.0f };
            InOutConfiguration.PaintWaveRadiusMeters    = 0.08f;
            InOutConfiguration.PaintWaveActive          = true;
            break;
        }
        case HmiTouchCommand::LaunchVehicleSensorsApp:
            InOutConfiguration.ActivePage          = HmiPageCategory::VehicleSensorsApp;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::SensorsToggleXrayScan:
            InOutConfiguration.SensorXrayActive    = !InOutConfiguration.SensorXrayActive;
            break;
        case HmiTouchCommand::SensorsToggleOverheadView:
            InOutConfiguration.SensorOverheadActive = !InOutConfiguration.SensorOverheadActive;
            break;
        case HmiTouchCommand::SensorsToggleDoorsLock:
            InOutConfiguration.DoorsLocked         = !InOutConfiguration.DoorsLocked;
            break;
        case HmiTouchCommand::SensorsToggleFrunkLatch:
            InOutConfiguration.FrunkOpen           = !InOutConfiguration.FrunkOpen;
            break;
        case HmiTouchCommand::SensorsToggleTailgateLatch:
            InOutConfiguration.TailgateOpen        = !InOutConfiguration.TailgateOpen;
            break;
        case HmiTouchCommand::SensorsCycleParkAlert:
            InOutConfiguration.ParkAlertSensitivity = static_cast<uint8_t>((InOutConfiguration.ParkAlertSensitivity + 1u) % 3u);
            break;
        case HmiTouchCommand::LaunchTyreDiagnosticsApp:
            InOutConfiguration.ActivePage          = HmiPageCategory::TyreDiagnosticsApp;
            InOutConfiguration.LauncherAllAppsOpen = false;
            break;
        case HmiTouchCommand::TyreSelectCorner0:
        case HmiTouchCommand::TyreSelectCorner1:
        case HmiTouchCommand::TyreSelectCorner2:
        case HmiTouchCommand::TyreSelectCorner3:
            InOutConfiguration.SelectedTyreCorner = static_cast<uint8_t>(
                static_cast<uint8_t>(Command) - static_cast<uint8_t>(HmiTouchCommand::TyreSelectCorner0));
            break;
        case HmiTouchCommand::TyrePressureDecrease:
        {
            const size_t Idx = static_cast<size_t>(InOutConfiguration.SelectedTyreCorner % 4u);
            InOutConfiguration.TyreTargetPressuresBar[Idx] = std::max(1.8f, InOutConfiguration.TyreTargetPressuresBar[Idx] - 0.1f);
            break;
        }
        case HmiTouchCommand::TyrePressureIncrease:
        {
            const size_t Idx = static_cast<size_t>(InOutConfiguration.SelectedTyreCorner % 4u);
            InOutConfiguration.TyreTargetPressuresBar[Idx] = std::min(3.4f, InOutConfiguration.TyreTargetPressuresBar[Idx] + 0.1f);
            break;
        }
        case HmiTouchCommand::TyreResetCalibration:
            InOutConfiguration.TyreTargetPressuresBar = { 2.5f, 2.5f, 2.7f, 2.7f };
            break;
        case HmiTouchCommand::DynamicsSelectGearPark:
            InOutConfiguration.SelectedGearOverride = 0;
            break;
        case HmiTouchCommand::DynamicsSelectGearReverse:
            InOutConfiguration.SelectedGearOverride = -1;
            break;
        case HmiTouchCommand::DynamicsSelectGearNeutral:
            InOutConfiguration.SelectedGearOverride = 0;
            break;
        case HmiTouchCommand::DynamicsSelectGearDrive:
            InOutConfiguration.SelectedGearOverride = 1;
            break;
        case HmiTouchCommand::DynamicsCycleRegenLevel:
            InOutConfiguration.RegenLevel = static_cast<uint8_t>((InOutConfiguration.RegenLevel + 1u) % 3u);
            break;
        case HmiTouchCommand::DynamicsCycleSteerWeight:
            InOutConfiguration.SteeringWeightIndex = static_cast<uint8_t>((InOutConfiguration.SteeringWeightIndex + 1u) % 3u);
            break;
        case HmiTouchCommand::AppearanceHudUp:
            InOutConfiguration.HudElevationOffset01 = std::min(1.0f, InOutConfiguration.HudElevationOffset01 + 0.08f);
            break;
        case HmiTouchCommand::AppearanceHudDown:
            InOutConfiguration.HudElevationOffset01 = std::max(0.0f, InOutConfiguration.HudElevationOffset01 - 0.08f);
            break;

        case HmiTouchCommand::None:
        default:
            break;
    }

    if (Command != HmiTouchCommand::None)
    {
        InOutConfiguration.TouchPulse01 = 1.0f;
    }
}

void CenterConsoleHmiEncoder::EncodeVehicleSensorsPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);
    GraphicalInterfaceWidgets::AppendApplicationTopBar(
        OutBuffer, HitRegions_, Typeface, 28.0f, 48.0f, 1224.0f,
        "Vehicle Sensors & X-Ray", "LiDAR sweep, Parktronic cones, doors/trunk & 4-wheel steer",
        Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack, Accent);

    SurfaceContainerDescriptor LeftPane {};
    LeftPane.CenterX        = 214.0f;
    LeftPane.CenterY        = 378.0f;
    LeftPane.WidthPx        = 372.0f;
    LeftPane.HeightPx       = 532.0f;
    LeftPane.CornerRadiusPx = 26.0f;
    LeftPane.PrimaryTint    = { 0.086f, 0.102f, 0.142f, 0.98f };
    LeftPane.SecondaryTint  = { 0.070f, 0.084f, 0.118f, 0.98f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, LeftPane);

    ModularGaugeComponents::AppendStudioMeshViewport(
        OutBuffer, 834.0f, 326.0f, 836.0f, 428.0f, 26.0f, false, 0.14f);

    struct ToggleRow { const char* Label; bool On; HmiTouchCommand Cmd; float Y; };
    const std::array<ToggleRow, 5u> Rows {{
        { "X-Ray LiDAR Sweep",  Configuration.SensorXrayActive,     HmiTouchCommand::SensorsToggleXrayScan,     158.0f },
        { "Overhead Top View",  Configuration.SensorOverheadActive, HmiTouchCommand::SensorsToggleOverheadView, 224.0f },
        { "Central Door Lock",  Configuration.DoorsLocked,          HmiTouchCommand::SensorsToggleDoorsLock,    290.0f },
        { "Front Trunk Latch",  Configuration.FrunkOpen,            HmiTouchCommand::SensorsToggleFrunkLatch,   356.0f },
        { "Rear Tailgate",      Configuration.TailgateOpen,         HmiTouchCommand::SensorsToggleTailgateLatch,422.0f },
    }};
    for (const auto& Row : Rows)
    {
        CommandCapsuleDescriptor Btn {};
        Btn.CenterX        = 214.0f;
        Btn.CenterY        = Row.Y;
        Btn.WidthPx        = 324.0f;
        Btn.HeightPx       = 50.0f;
        Btn.LabelText      = Row.Label;
        Btn.SelectedActive = Row.On;
        Btn.HoveredFocus   = (Configuration.HoveredCommand == Row.Cmd);
        Btn.AccentTint     = Accent;
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, Row.Cmd, Btn);
    }

    char SteerInfo[72] {};
    std::snprintf(SteerInfo, sizeof(SteerInfo), "Front %+.1f deg  |  Rear %+.1f deg  |  Heading %.0f deg",
        Configuration.FrontAxleSteerDegrees, Configuration.RearAxleSteerDegrees, Reading.HeadingDegrees);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, SteerInfo, 834.0f, 588.0f, 13.5f,
        { 0.86f, 0.92f, 1.00f, 0.95f }, TextHorizontalAlign::Center, 0.2f);
}

void CenterConsoleHmiEncoder::EncodeTyreDiagnosticsPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);
    GraphicalInterfaceWidgets::AppendApplicationTopBar(
        OutBuffer, HitRegions_, Typeface, 28.0f, 48.0f, 1224.0f,
        "Tyre & TPMS Diagnostics", "4-corner pressure, tread thermal telemetry & target calibration",
        Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack, Accent);

    ModularGaugeComponents::AppendStudioMeshViewport(
        OutBuffer, 640.0f, 342.0f, 540.0f, 420.0f, 28.0f, false, 0.14f);

    static constexpr std::array<const char*, 4u> kCornerNames {{
        "Front Left", "Front Right", "Rear Left", "Rear Right"
    }};
    static constexpr std::array<float, 4u> kCardX {{ 186.0f, 1094.0f, 186.0f, 1094.0f }};
    static constexpr std::array<float, 4u> kCardY {{ 224.0f, 224.0f, 456.0f, 456.0f }};

    for (size_t i = 0u; i < 4u; ++i)
    {
        const bool Sel = (Configuration.SelectedTyreCorner % 4u) == i;
        const HmiTouchCommand Cmd = static_cast<HmiTouchCommand>(
            static_cast<uint8_t>(HmiTouchCommand::TyreSelectCorner0) + static_cast<uint8_t>(i));
        GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, Cmd, kCardX[i], kCardY[i], 304.0f, 198.0f);

        SurfaceContainerDescriptor Card {};
        Card.CenterX            = kCardX[i];
        Card.CenterY            = kCardY[i];
        Card.WidthPx            = 304.0f;
        Card.HeightPx           = 198.0f;
        Card.CornerRadiusPx     = 24.0f;
        Card.OutlineThicknessPx = Sel ? 2.0f : 0.0f;
        Card.PrimaryTint        = Sel ? RgbaColor { 0.13f, 0.17f, 0.24f, 0.98f } : RgbaColor { 0.088f, 0.104f, 0.145f, 0.96f };
        Card.SecondaryTint      = { 0.070f, 0.084f, 0.118f, 0.98f };
        GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, Card);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kCornerNames[i], kCardX[i] - 124.0f, kCardY[i] - 66.0f, 15.0f,
            Sel ? Accent : RgbaColor { 0.94f, 0.96f, 1.00f, 1.0f }, TextHorizontalAlign::Left, 0.2f);

        char PsiText[32] {};
        std::snprintf(PsiText, sizeof(PsiText), "%.2f bar  (tgt %.1f)",
            Reading.Corners[i].PressureBar, Configuration.TyreTargetPressuresBar[i]);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, PsiText, kCardX[i] - 124.0f, kCardY[i] - 20.0f, 16.0f,
            { 0.96f, 0.98f, 1.00f, 1.0f }, TextHorizontalAlign::Left, 0.2f);

        char ThermalText[40] {};
        std::snprintf(ThermalText, sizeof(ThermalText), "Tread %.0f C  |  Rotor %.0f C",
            Reading.Corners[i].TreadTemperatureCelsius, Reading.Corners[i].BrakeTemperatureCelsius);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, ThermalText, kCardX[i] - 124.0f, kCardY[i] + 24.0f, 12.5f,
            { 0.72f, 0.80f, 0.92f, 0.92f }, TextHorizontalAlign::Left, 0.2f);
    }

    CommandCapsuleDescriptor DecBtn {};
    DecBtn.CenterX      = 500.0f;
    DecBtn.CenterY      = 606.0f;
    DecBtn.WidthPx      = 128.0f;
    DecBtn.HeightPx     = 42.0f;
    DecBtn.LabelText    = "- 0.1 bar";
    DecBtn.AccentTint   = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::TyrePressureDecrease, DecBtn);

    CommandCapsuleDescriptor ResetBtn = DecBtn;
    ResetBtn.CenterX   = 640.0f;
    ResetBtn.LabelText = "Reset";
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::TyreResetCalibration, ResetBtn);

    CommandCapsuleDescriptor IncBtn = DecBtn;
    IncBtn.CenterX   = 780.0f;
    IncBtn.LabelText = "+ 0.1 bar";
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::TyrePressureIncrease, IncBtn);
}

void CenterConsoleHmiEncoder::EncodeOsSettingsPage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    /*Reading*/,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);
    GraphicalInterfaceWidgets::AppendApplicationTopBar(
        OutBuffer, HitRegions_, Typeface, 28.0f, 48.0f, 1224.0f,
        "Android 14 OS Settings", "Display wallpaper, motion cadence, ambient lock & security",
        Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack, Accent);

    static constexpr std::array<const char*, 4u> kWallpaperNames {{
        "Obsidian Silk", "Sapphire Mist", "Copper Dusk", "Emerald Night"
    }};
    static constexpr std::array<const char*, 3u> kSpeedNames {{
        "Relaxed 0.5x", "Standard 1.0x", "Snappy 1.5x"
    }};

    AppendRowSettingContainer(
        OutBuffer, Typeface, 640.0f, 180.0f, 1200.0f, 92.0f,
        "Aurora Silk Wallpaper", kWallpaperNames[Configuration.OsWallpaperIndex % 4u]);
    CommandCapsuleDescriptor WpBtn {};
    WpBtn.CenterX       = 1120.0f;
    WpBtn.CenterY       = 180.0f;
    WpBtn.WidthPx       = 184.0f;
    WpBtn.HeightPx      = 42.0f;
    WpBtn.LabelText     = "Cycle wallpaper";
    WpBtn.FilledPrimary = true;
    WpBtn.AccentTint    = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SystemCycleWallpaper, WpBtn);

    AppendRowSettingContainer(
        OutBuffer, Typeface, 640.0f, 294.0f, 1200.0f, 92.0f,
        "System Motion Scale", kSpeedNames[Configuration.OsAnimSpeedIndex % 3u]);
    CommandCapsuleDescriptor SpBtn = WpBtn;
    SpBtn.CenterY       = 294.0f;
    SpBtn.FilledPrimary = false;
    SpBtn.LabelText     = "Cycle speed";
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SystemCycleAnimSpeed, SpBtn);

    AppendRowSettingContainer(
        OutBuffer, Typeface, 640.0f, 408.0f, 1200.0f, 92.0f,
        "Lock & Screensaver Security", "Test boot animation, lock screen or OLED screensaver");
    CommandCapsuleDescriptor LockBtn = SpBtn;
    LockBtn.CenterX   = 920.0f;
    LockBtn.CenterY   = 408.0f;
    LockBtn.LabelText = "Lock screen";
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SystemLockScreenNow, LockBtn);

    CommandCapsuleDescriptor BootBtn = SpBtn;
    BootBtn.CenterX   = 1120.0f;
    BootBtn.CenterY   = 408.0f;
    BootBtn.LabelText = "Replay boot";
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SystemReplayBoot, BootBtn);
}

void CenterConsoleHmiEncoder::EncodeControlShadeOverlay(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    /*Reading*/,
    const HmiInteractiveConfiguration& Configuration)
{
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);
    const float Slide = std::clamp(Configuration.ControlShadeSlide01, 0.0f, 1.0f);
    const float Cy    = -190.0f + Slide * 375.0f;

    SurfaceContainerDescriptor Shade {};
    Shade.CenterX        = 640.0f;
    Shade.CenterY        = Cy;
    Shade.WidthPx        = 1160.0f;
    Shade.HeightPx       = 330.0f;
    Shade.CornerRadiusPx = 30.0f;
    Shade.PrimaryTint    = { 0.072f, 0.088f, 0.128f, 0.96f };
    Shade.SecondaryTint  = { 0.048f, 0.060f, 0.092f, 0.98f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, Shade);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Android Control Centre",
        104.0f, Cy - 124.0f, 16.0f, { 0.96f, 0.98f, 1.00f, 1.0f }, TextHorizontalAlign::Left, 0.2f);

    CommandCapsuleDescriptor CloseBtn {};
    CloseBtn.CenterX    = 1126.0f;
    CloseBtn.CenterY    = Cy - 124.0f;
    CloseBtn.WidthPx    = 112.0f;
    CloseBtn.HeightPx   = 34.0f;
    CloseBtn.LabelText  = "Close";
    CloseBtn.AccentTint = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SystemToggleControlShade, CloseBtn);
}

std::span<const uint8_t> CenterConsoleHmiEncoder::InspectWaveformTexelsRgba8() const noexcept
{
    return WaveformTexelsRgba8_;
}

} // namespace Frontier::Components::Instrumentation
