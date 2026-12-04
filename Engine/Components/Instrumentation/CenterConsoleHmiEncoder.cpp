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
    { "Aero Telemetry Pro",   "Frontier Dynamics",    "4.8     |  64 MB",  2u, ApplicationIconMotif::VehicleSliders },
    { "Alpine Weather Radar", "MeteoSwiss Labs",      "4.7     |  39 MB",  1u, ApplicationIconMotif::WeatherSunCloud },
    { "Thermal Cabin Lab",    "Climate Systems",      "4.9     |  42 MB",  2u, ApplicationIconMotif::ClimateBreeze },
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
    Row.CornerRadiusPx = 18.0f;
    Row.PrimaryTint    = { 0.075f, 0.078f, 0.085f, 0.98f };
    Row.SecondaryTint  = { 1.000f, 1.000f, 1.000f, 0.055f };
    Row.OutlineThicknessPx = 1.0f;
    Row.ElevatedShadow = false;
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, Row);

    const float LeftTextX = CenterX - 0.5f * WidthPx + 20.0f;
    if (SubtitleText.empty())
    {
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, TitleText,
            LeftTextX, CenterY, 11.4f, { 0.94f, 0.96f, 0.99f, 1.0f }, TextHorizontalAlign::Left, 0.1f);
    }
    else
    {
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, TitleText,
            LeftTextX, CenterY - 8.0f, 11.4f, { 0.94f, 0.96f, 0.99f, 1.0f }, TextHorizontalAlign::Left, 0.1f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, SubtitleText,
            LeftTextX, CenterY + 9.0f, 9.6f, { 0.58f, 0.63f, 0.72f, 0.88f }, TextHorizontalAlign::Left, 0.08f);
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
        else if (InOutConfiguration.ArcadeSelectedGame == ArcadeGameSelection::ParktronicSlalom)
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
        else if (InOutConfiguration.ArcadeSelectedGame == ArcadeGameSelection::LuminaSprints25D)
        {
            // Game 3: LUMINA SPRINTS 2.5D — Rayman-Origins-style 3D-in-2D platformer starring Pipa the Lantern-Sprite!
            if (InOutConfiguration.ArcadeLuminaDashSec > 0.0f)
                InOutConfiguration.ArcadeLuminaDashSec = std::max(0.0f, InOutConfiguration.ArcadeLuminaDashSec - Dt);

            const float LaneSpeedBias = (InOutConfiguration.ArcadePlayerLane == 0) ? 4.4f
                : ((InOutConfiguration.ArcadePlayerLane == 2) ? 9.2f : 6.8f);
            const float DashBoost = (InOutConfiguration.ArcadeLuminaDashSec > 0.0f) ? 6.5f : 0.0f;
            const float TargetSpd = LaneSpeedBias + DashBoost;
            InOutConfiguration.ArcadeLuminaSpeedX += (TargetSpd - InOutConfiguration.ArcadeLuminaSpeedX) * std::min(1.0f, Dt * 7.5f);

            const float PrevScroll = InOutConfiguration.ArcadeLuminaScrollX;
            InOutConfiguration.ArcadeLuminaScrollX += InOutConfiguration.ArcadeLuminaSpeedX * Dt;
            InOutConfiguration.ArcadeLuminaAnimPhase += Dt * (InOutConfiguration.ArcadeLuminaSpeedX * 1.45f);
            InOutConfiguration.ArcadeScorePoints += static_cast<uint32_t>(Dt * InOutConfiguration.ArcadeLuminaSpeedX * 4.0f);

            const float Period = 48.0f;
            const int PrevCycle = static_cast<int>(std::floor(PrevScroll / Period));
            const int CurCycle  = static_cast<int>(std::floor(InOutConfiguration.ArcadeLuminaScrollX / Period));
            if (CurCycle != PrevCycle)
            {
                InOutConfiguration.ArcadeLuminaChimeMask  = 0u;
                InOutConfiguration.ArcadeLuminaBeetleMask = 0u;
            }
            const float LocalX = std::fmod(InOutConfiguration.ArcadeLuminaScrollX, Period);

            // 5 Beveled Mossy-Jade Floating Platforms in Sunglass Canopy (x0, x1, topZ)
            struct LumPlatform { float X0, X1, Z; };
            static constexpr std::array<LumPlatform, 5u> kPlats {{
                {  0.0f, 10.6f, 1.4f },
                { 12.2f, 20.2f, 2.4f },
                { 21.8f, 28.8f, 3.6f },
                { 30.4f, 39.2f, 2.0f },
                { 40.8f, 47.4f, 1.5f },
            }};

            // Gravity (gentle helicopter leaf-rotor glide when Gliding & descending!)
            const float Gravity = (InOutConfiguration.ArcadeLuminaGliding && InOutConfiguration.ArcadeLuminaVelZ < 0.0f) ? -5.8f : -28.0f;
            const float PrevZ   = InOutConfiguration.ArcadeLuminaPlayerZ;
            InOutConfiguration.ArcadeLuminaVelZ    += Gravity * Dt;
            if (InOutConfiguration.ArcadeLuminaGliding && InOutConfiguration.ArcadeLuminaVelZ < -2.6f)
                InOutConfiguration.ArcadeLuminaVelZ = -2.6f;
            InOutConfiguration.ArcadeLuminaPlayerZ += InOutConfiguration.ArcadeLuminaVelZ * Dt;
            InOutConfiguration.ArcadeLuminaGrounded = false;

            for (const auto& P : kPlats)
            {
                if (LocalX >= P.X0 - 0.35f && LocalX <= P.X1 + 0.35f)
                {
                    if (PrevZ >= P.Z - 0.15f && InOutConfiguration.ArcadeLuminaPlayerZ <= P.Z + 0.05f && InOutConfiguration.ArcadeLuminaVelZ <= 0.0f)
                    {
                        InOutConfiguration.ArcadeLuminaPlayerZ  = P.Z;
                        InOutConfiguration.ArcadeLuminaVelZ     = 0.0f;
                        InOutConfiguration.ArcadeLuminaGrounded = true;
                        InOutConfiguration.ArcadeLuminaGliding  = false;
                    }
                }
            }

            // 2 Bouncy Crimson Mushroom-Drum Trampolines
            static constexpr std::array<std::pair<float, float>, 2u> kMushrooms {{ { 18.6f, 2.4f }, { 37.8f, 2.0f } }};
            for (const auto& M : kMushrooms)
            {
                if (std::fabs(LocalX - M.first) < 1.05f && std::fabs(InOutConfiguration.ArcadeLuminaPlayerZ - M.second) < 0.85f && InOutConfiguration.ArcadeLuminaVelZ <= 1.0f)
                {
                    InOutConfiguration.ArcadeLuminaVelZ         = 14.6f;
                    InOutConfiguration.ArcadeLuminaGrounded     = false;
                    InOutConfiguration.ArcadeLuminaGliding      = false;
                    InOutConfiguration.ArcadeNearMissFlashSec   = 0.65f;
                    InOutConfiguration.ArcadeScorePoints       += 150u * InOutConfiguration.ArcadeComboMultiplier;
                }
            }

            // 12 Floating Golden Sun-Chimes (Rayman-style Lum jump arcs!)
            static constexpr std::array<std::pair<float, float>, 12u> kChimes {{
                {  4.0f, 2.6f }, {  6.0f, 3.1f }, {  8.0f, 2.6f },
                { 11.4f, 4.2f }, { 14.8f, 3.6f }, { 16.8f, 4.0f },
                { 20.8f, 5.4f }, { 25.0f, 4.9f }, { 29.6f, 4.5f },
                { 33.8f, 3.2f }, { 39.8f, 4.8f }, { 44.2f, 2.8f },
            }};
            const float CollectR = (InOutConfiguration.ArcadeLuminaDashSec > 0.0f) ? 2.4f : 1.45f;
            for (uint16_t Ci = 0u; Ci < 12u; ++Ci)
            {
                const uint16_t Bit = static_cast<uint16_t>(1u << Ci);
                if ((InOutConfiguration.ArcadeLuminaChimeMask & Bit) != 0u) continue;
                if (std::hypot(LocalX - kChimes[Ci].first, (InOutConfiguration.ArcadeLuminaPlayerZ + 0.75f) - kChimes[Ci].second) < CollectR)
                {
                    InOutConfiguration.ArcadeLuminaChimeMask  |= Bit;
                    InOutConfiguration.ArcadeLuminaChimesTotal += 1u;
                    InOutConfiguration.ArcadeComboMultiplier   = std::min<uint8_t>(8u, static_cast<uint8_t>(InOutConfiguration.ArcadeComboMultiplier + 1u));
                    InOutConfiguration.ArcadeComboTimerSec     = 4.2f;
                    InOutConfiguration.ArcadeScorePoints      += 100u * InOutConfiguration.ArcadeComboMultiplier;
                }
            }

            // 3 Patrolling Obsidian Bramble-Beetles (Stomp or Dash-Smack to defeat!)
            static constexpr std::array<std::pair<float, float>, 3u> kBeetles {{ { 7.6f, 1.4f }, { 15.8f, 2.4f }, { 34.6f, 2.0f } }};
            for (uint8_t Bi = 0u; Bi < 3u; ++Bi)
            {
                const uint8_t Bit = static_cast<uint8_t>(1u << Bi);
                if ((InOutConfiguration.ArcadeLuminaBeetleMask & Bit) != 0u) continue;
                const float Bx = kBeetles[Bi].first + std::sin(InOutConfiguration.ArcadeLuminaAnimPhase * 0.45f + Bi * 2.1f) * 1.4f;
                const float Bz = kBeetles[Bi].second + 0.45f;
                if (std::hypot(LocalX - Bx, (InOutConfiguration.ArcadeLuminaPlayerZ + 0.65f) - Bz) < 1.25f)
                {
                    if (InOutConfiguration.ArcadeLuminaDashSec > 0.0f || InOutConfiguration.ArcadeLuminaVelZ < -1.5f)
                    {
                        InOutConfiguration.ArcadeLuminaBeetleMask  |= Bit;
                        InOutConfiguration.ArcadeLuminaVelZ         = std::max(InOutConfiguration.ArcadeLuminaVelZ, 10.5f);
                        InOutConfiguration.ArcadeNearMissFlashSec   = 0.80f;
                        InOutConfiguration.ArcadeComboMultiplier    = std::min<uint8_t>(8u, static_cast<uint8_t>(InOutConfiguration.ArcadeComboMultiplier + 1u));
                        InOutConfiguration.ArcadeComboTimerSec      = 4.8f;
                        InOutConfiguration.ArcadeScorePoints       += 300u * InOutConfiguration.ArcadeComboMultiplier;
                    }
                    else if (InOutConfiguration.ArcadeHitCooldownSec <= 0.0f)
                    {
                        InOutConfiguration.ArcadeHitCooldownSec  = 1.15f;
                        InOutConfiguration.ArcadeComboMultiplier = 1u;
                        if (InOutConfiguration.ArcadeShieldCount > 0u) --InOutConfiguration.ArcadeShieldCount;
                        if (InOutConfiguration.ArcadeShieldCount == 0u) InOutConfiguration.ArcadeRoundOver = true;
                    }
                }
            }

            // Chasm recovery bubble bounce (classic Rayman friendly bounce-back if falling below -2.5m)
            if (InOutConfiguration.ArcadeLuminaPlayerZ < -2.6f)
            {
                InOutConfiguration.ArcadeLuminaPlayerZ = 4.6f;
                InOutConfiguration.ArcadeLuminaVelZ    = 2.0f;
                InOutConfiguration.ArcadeLuminaGliding = true;
                if (InOutConfiguration.ArcadeHitCooldownSec <= 0.0f)
                {
                    InOutConfiguration.ArcadeHitCooldownSec  = 1.2f;
                    InOutConfiguration.ArcadeComboMultiplier = 1u;
                    if (InOutConfiguration.ArcadeShieldCount > 0u) --InOutConfiguration.ArcadeShieldCount;
                    if (InOutConfiguration.ArcadeShieldCount == 0u) InOutConfiguration.ArcadeRoundOver = true;
                }
            }
            InOutConfiguration.ArcadeBestPoints = std::max(InOutConfiguration.ArcadeBestPoints, InOutConfiguration.ArcadeScorePoints);
        }
        else if (InOutConfiguration.ArcadeSelectedGame == ArcadeGameSelection::HyperWarpTube)
        {
            // Game 4: HYPER WARP TUBE — 3D Octagonal Neon Tunnel Reflex Runner!
            if (InOutConfiguration.ArcadeWarpPhaseSec > 0.0f)
                InOutConfiguration.ArcadeWarpPhaseSec = std::max(0.0f, InOutConfiguration.ArcadeWarpPhaseSec - Dt);

            const float TargetVel = static_cast<float>(InOutConfiguration.ArcadePlayerLane - 1) * 2.8f;
            InOutConfiguration.ArcadeWarpVelRad   += (TargetVel - InOutConfiguration.ArcadeWarpVelRad) * std::min(1.0f, Dt * 9.0f);
            InOutConfiguration.ArcadeWarpAngleRad += InOutConfiguration.ArcadeWarpVelRad * Dt;
            const float WarpSpd = (InOutConfiguration.ArcadeWarpPhaseSec > 0.0f) ? 38.0f : 23.0f;
            InOutConfiguration.ArcadeWarpDepth    += WarpSpd * Dt;
            InOutConfiguration.ArcadeScorePoints  += static_cast<uint32_t>(Dt * WarpSpd * 3.5f * InOutConfiguration.ArcadeComboMultiplier);

            const float Pi2 = 6.2831853f;
            float NormAng = std::fmod(InOutConfiguration.ArcadeWarpAngleRad, Pi2);
            if (NormAng < 0.0f) NormAng += Pi2;
            const uint8_t PlayerSector = static_cast<uint8_t>(std::floor((NormAng / Pi2) * 8.0f)) % 8u;

            for (size_t Ri = 0u; Ri < 4u; ++Ri)
            {
                InOutConfiguration.ArcadeWarpRingZ[Ri] -= WarpSpd * Dt;
                if (InOutConfiguration.ArcadeWarpRingZ[Ri] < 0.5f)
                {
                    const uint8_t Gap = InOutConfiguration.ArcadeWarpGapSector[Ri] % 8u;
                    const uint8_t Gap2 = static_cast<uint8_t>((Gap + 1u) % 8u);
                    const bool Safe = (PlayerSector == Gap || PlayerSector == Gap2 || InOutConfiguration.ArcadeWarpPhaseSec > 0.0f);
                    if (Safe)
                    {
                        InOutConfiguration.ArcadeComboMultiplier  = std::min<uint8_t>(8u, static_cast<uint8_t>(InOutConfiguration.ArcadeComboMultiplier + 1u));
                        InOutConfiguration.ArcadeComboTimerSec    = 4.0f;
                        InOutConfiguration.ArcadeNearMissFlashSec = 0.55f;
                        InOutConfiguration.ArcadeScorePoints     += 200u * InOutConfiguration.ArcadeComboMultiplier;
                    }
                    else if (InOutConfiguration.ArcadeHitCooldownSec <= 0.0f)
                    {
                        InOutConfiguration.ArcadeHitCooldownSec  = 0.90f;
                        InOutConfiguration.ArcadeComboMultiplier = 1u;
                        if (InOutConfiguration.ArcadeShieldCount > 0u) --InOutConfiguration.ArcadeShieldCount;
                        if (InOutConfiguration.ArcadeShieldCount == 0u) InOutConfiguration.ArcadeRoundOver = true;
                    }
                    InOutConfiguration.ArcadeWarpRingZ[Ri]      += 48.0f;
                    InOutConfiguration.ArcadeSpawnSeed           = InOutConfiguration.ArcadeSpawnSeed * 1664525u + 1013904223u;
                    InOutConfiguration.ArcadeWarpGapSector[Ri]   = static_cast<uint8_t>((InOutConfiguration.ArcadeSpawnSeed >> 16u) % 8u);
                }
            }
            InOutConfiguration.ArcadeBestPoints = std::max(InOutConfiguration.ArcadeBestPoints, InOutConfiguration.ArcadeScorePoints);
        }
        else
        {
            // Game 5: ORBIT PRISM BREAKER — 3D Isometric Neon Crystal Brick Breaker!
            const float TargetPadX = static_cast<float>(InOutConfiguration.ArcadePlayerLane - 1) * 3.8f;
            InOutConfiguration.ArcadePrismPaddleX += (TargetPadX - InOutConfiguration.ArcadePrismPaddleX) * std::min(1.0f, Dt * 11.0f);
            InOutConfiguration.ArcadePrismPaddleX  = std::clamp(InOutConfiguration.ArcadePrismPaddleX, -5.2f, 5.2f);

            const float SpdMul = (InOutConfiguration.ArcadeBoostRemainingSec > 0.0f) ? 1.35f : 1.0f;
            InOutConfiguration.ArcadePrismBallX += InOutConfiguration.ArcadePrismBallVx * SpdMul * Dt;
            InOutConfiguration.ArcadePrismBallY += InOutConfiguration.ArcadePrismBallVy * SpdMul * Dt;

            if (InOutConfiguration.ArcadePrismBallX < -6.2f) { InOutConfiguration.ArcadePrismBallX = -6.2f; InOutConfiguration.ArcadePrismBallVx =  std::fabs(InOutConfiguration.ArcadePrismBallVx); }
            if (InOutConfiguration.ArcadePrismBallX >  6.2f) { InOutConfiguration.ArcadePrismBallX =  6.2f; InOutConfiguration.ArcadePrismBallVx = -std::fabs(InOutConfiguration.ArcadePrismBallVx); }
            if (InOutConfiguration.ArcadePrismBallY >  6.4f) { InOutConfiguration.ArcadePrismBallY =  6.4f; InOutConfiguration.ArcadePrismBallVy = -std::fabs(InOutConfiguration.ArcadePrismBallVy); }

            // Paddle bounce at Y = -5.2
            if (InOutConfiguration.ArcadePrismBallY < -4.9f && InOutConfiguration.ArcadePrismBallY > -5.7f && InOutConfiguration.ArcadePrismBallVy < 0.0f)
            {
                const float Offset = InOutConfiguration.ArcadePrismBallX - InOutConfiguration.ArcadePrismPaddleX;
                if (std::fabs(Offset) < 2.25f)
                {
                    InOutConfiguration.ArcadePrismBallY  = -4.9f;
                    InOutConfiguration.ArcadePrismBallVy =  std::fabs(InOutConfiguration.ArcadePrismBallVy);
                    InOutConfiguration.ArcadePrismBallVx =  std::clamp(Offset * 3.1f, -7.2f, 7.2f);
                }
            }

            // 24 Destructible 3D Crystal Prism Blocks (4 rows x 6 cols)
            for (uint32_t Rw = 0u; Rw < 4u; ++Rw)
            {
                for (uint32_t Cl = 0u; Cl < 6u; ++Cl)
                {
                    const uint32_t Bit = 1u << (Rw * 6u + Cl);
                    if ((InOutConfiguration.ArcadePrismBrickMask & Bit) == 0u) continue;
                    const float Bx = -5.0f + static_cast<float>(Cl) * 2.0f;
                    const float By =  1.4f + static_cast<float>(Rw) * 1.25f;
                    if (std::fabs(InOutConfiguration.ArcadePrismBallX - Bx) < 1.05f && std::fabs(InOutConfiguration.ArcadePrismBallY - By) < 0.68f)
                    {
                        InOutConfiguration.ArcadePrismBrickMask   &= ~Bit;
                        InOutConfiguration.ArcadePrismBallVy       = -InOutConfiguration.ArcadePrismBallVy;
                        InOutConfiguration.ArcadeComboMultiplier   = std::min<uint8_t>(8u, static_cast<uint8_t>(InOutConfiguration.ArcadeComboMultiplier + 1u));
                        InOutConfiguration.ArcadeComboTimerSec     = 4.5f;
                        InOutConfiguration.ArcadeNearMissFlashSec  = 0.45f;
                        InOutConfiguration.ArcadeScorePoints      += 150u * InOutConfiguration.ArcadeComboMultiplier;
                    }
                }
            }
            if (InOutConfiguration.ArcadePrismBrickMask == 0u)
            {
                InOutConfiguration.ArcadePrismBrickMask = 0x00FFFFFFu;
                InOutConfiguration.ArcadeScorePoints   += 1000u;
            }
            if (InOutConfiguration.ArcadePrismBallY < -6.6f)
            {
                InOutConfiguration.ArcadePrismBallX  = InOutConfiguration.ArcadePrismPaddleX;
                InOutConfiguration.ArcadePrismBallY  = -3.8f;
                InOutConfiguration.ArcadePrismBallVy = 6.8f;
                InOutConfiguration.ArcadeComboMultiplier = 1u;
                if (InOutConfiguration.ArcadeShieldCount > 0u) --InOutConfiguration.ArcadeShieldCount;
                if (InOutConfiguration.ArcadeShieldCount == 0u) InOutConfiguration.ArcadeRoundOver = true;
            }
            InOutConfiguration.ArcadeBestPoints = std::max(InOutConfiguration.ArcadeBestPoints, InOutConfiguration.ArcadeScorePoints);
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
        GraphicalInterfaceWidgets::AppendAuroraSilkWallpaper(OutBuffer, 0.0f, 0.0f, WidthF, HeightF, Accent);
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
            EncodeAppLauncherPage(OutBuffer, Typeface, Reading, Configuration);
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

    static constexpr std::array<HomeIconEntry, 12u> kHomeApps {{
        // Row 0
        { ApplicationIconMotif::VehicleSliders,     "Suspension",      HmiTouchCommand::LaunchCarCustomizerApp,  false },
        { ApplicationIconMotif::RoutePin,           "Maps",            HmiTouchCommand::SelectPageNavigation,    false },
        { ApplicationIconMotif::PrismMarket,        "Play Store",      HmiTouchCommand::LaunchApplicationMarket, false },
        { ApplicationIconMotif::EditorialLayers,    "Discover",        HmiTouchCommand::LaunchEditorialFeedApp,  true  },
        { ApplicationIconMotif::ArcadeGamepad,      "Game center",     HmiTouchCommand::LaunchArcadeGameApp,     false },
        { ApplicationIconMotif::RadarShield,        "Sensors",         HmiTouchCommand::SelectPageCamera,        false },
        // Row 1
        { ApplicationIconMotif::ClimateBreeze,      "Climate",         HmiTouchCommand::SelectPageClimate,       false },
        { ApplicationIconMotif::MessengerBubble,    "Messenger",       HmiTouchCommand::LaunchMessagingApp,      true  },
        { ApplicationIconMotif::AppearanceSwatches, "Themes",          HmiTouchCommand::LaunchAppearanceApp,     false },
        { ApplicationIconMotif::FolderDirectory,    "Files",           HmiTouchCommand::LaunchStorageFilesApp,   false },
        { ApplicationIconMotif::CameraAperture,     "360 Optics",      HmiTouchCommand::SelectPageCamera,        false },
        { ApplicationIconMotif::ChronoGauge,        "Chassis",         HmiTouchCommand::SelectPageDynamics,      false },
    }};

    if (!Configuration.LauncherAllAppsOpen)
    {
        // --- SCREEN A: OBSIDIAN STUDIO HOME SCREEN (Ref 4 + 0bab2767) WITH 3D CONTROLVEHICLE CENTERPIECE ---
        ModularGaugeComponents::AppendStudioMeshViewport(
            OutBuffer, 640.0f, 294.0f, 1040.0f, 412.0f, 0.0f, true, 0.0f);

        // Top-left DM Sans Light clock + Ref 4 barometric/elevation telemetry
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "10:24",
            46.0f, 74.0f, 34.0f, { 0.96f, 0.97f, 0.99f, 1.0f }, TextHorizontalAlign::Left, 0.04f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Mon, Nov 30  |  97.5 kPa  |  36.4 M",
            48.0f, 104.0f, 10.2f, { 0.58f, 0.60f, 0.66f, 0.90f }, TextHorizontalAlign::Left, 0.04f);

        // Top-right car-free 2x2 Tyre TPMS & Thermal telemetry card (tap to open 3D Ghost Wireframe Chassis)
        GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::SelectPageDynamics, 1114.0f, 146.0f, 282.0f, 180.0f);
        GraphicalInterfaceWidgets::AppendWheelThermalGrid(
            OutBuffer, Typeface, 1114.0f, 146.0f, 282.0f, 180.0f, "Tyre TPMS", "AWD", Reading);

        // Minimal obsidian quick pills below the 3D ControlVehicle stage (zero Media widgets!)
        static constexpr std::array<const char*, 4u> kBeamShort {{
            "Lights: Off", "Lights: Low", "Lights: Matrix", "Lights: Laser"
        }};
        CommandCapsuleDescriptor LightPill {};
        LightPill.CenterX        = 190.0f;
        LightPill.CenterY        = 498.0f;
        LightPill.WidthPx        = 136.0f;
        LightPill.HeightPx       = 30.0f;
        LightPill.LabelText      = kBeamShort[static_cast<size_t>(Configuration.HeadlampMode) % 4u];
        LightPill.SelectedActive = (Configuration.HeadlampMode != ExteriorHeadlampMode::Off);
        LightPill.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::CycleHeadlampMode);
        LightPill.AccentTint     = Accent;
        LightPill.TextScalePx    = 10.0f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(
            OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::CycleHeadlampMode, LightPill);

        CommandCapsuleDescriptor ChassisPill {};
        ChassisPill.CenterX      = 336.0f;
        ChassisPill.CenterY      = 498.0f;
        ChassisPill.WidthPx      = 136.0f;
        ChassisPill.HeightPx     = 30.0f;
        ChassisPill.LabelText    = "3D Wireframe";
        ChassisPill.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::SelectPageDynamics);
        ChassisPill.AccentTint   = Accent;
        ChassisPill.TextScalePx  = 10.0f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(
            OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SelectPageDynamics, ChassisPill);

        char StageCaption[64] {};
        if (Reading.SpeedKph < 0.5f && Reading.ActiveGear == 0)
        {
            std::snprintf(StageCaption, sizeof(StageCaption), "ControlVehicle GT  |  Neutral  |  Drag 360 deg");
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
            640.0f, 498.0f, 10.0f, { 0.58f, 0.60f, 0.66f, 0.88f }, TextHorizontalAlign::Center, 0.04f);

        char ClimateMiniLabel[48] {};
        std::snprintf(
            ClimateMiniLabel, sizeof(ClimateMiniLabel), "Thermal  |  %.1f / %.1f C",
            Configuration.DriverTempCelsius,
            Configuration.PassengerTempCelsius);

        CommandCapsuleDescriptor ClimatePill {};
        ClimatePill.CenterX        = 1056.0f;
        ClimatePill.CenterY        = 498.0f;
        ClimatePill.WidthPx        = 196.0f;
        ClimatePill.HeightPx       = 30.0f;
        ClimatePill.LabelText      = ClimateMiniLabel;
        ClimatePill.SelectedActive = false;
        ClimatePill.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::SelectPageClimate);
        ClimatePill.AccentTint     = Accent;
        ClimatePill.TextScalePx    = 9.8f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(
            OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SelectPageClimate, ClimatePill);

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
            { ApplicationIconMotif::ChronoGauge,     HmiTouchCommand::SelectPageDynamics,      482.0f, false },
            { ApplicationIconMotif::VehicleSliders,  HmiTouchCommand::LaunchCarCustomizerApp,  572.0f, false },
            { ApplicationIconMotif::MessengerBubble, HmiTouchCommand::LaunchMessagingApp,      662.0f, true  },
            { ApplicationIconMotif::CameraAperture,  HmiTouchCommand::SelectPageCamera,        752.0f, false },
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
        Icon.CenterY         = 236.0f + static_cast<float>(Row) * 200.0f;
        Icon.DimensionPx     = 84.0f;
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
    const size_t Sec = static_cast<size_t>(Configuration.CustomizerSection) % 3u;

    // Top 0bab2767 Pill Navigation Tabs (y = 58)
    static constexpr GraphicalInterfaceWidgets::PillTabEntry kTabs[6] = {
        { "Lighting",       HmiTouchCommand::SelectCustomizerLighting,    98.0f },
        { "Air Suspension", HmiTouchCommand::SelectCustomizerSuspension, 126.0f },
        { "X-Ray Cabin",    HmiTouchCommand::SelectCustomizerSeating,    112.0f },
        { "Chassis",        HmiTouchCommand::SelectPageDynamics,          88.0f },
        { "Sensors",        HmiTouchCommand::SelectPageCamera,            88.0f },
        { "Home",           HmiTouchCommand::OpenAndroidHomeScreen,       72.0f },
    };
    GraphicalInterfaceWidgets::AppendPillNavigationTabs(
        OutBuffer, &HitRegions_, Typeface, 24.0f, 58.0f, kTabs, 6u, Sec, Configuration.HoveredCommand);

    const int LiveMm  = static_cast<int>(std::lround((Configuration.SuspensionHeaveMeters / 0.21f) * 45.0f));
    const int SetMm   = static_cast<int>(std::lround(Configuration.RideHeightMillimeters));
    const int ShownMm = Configuration.SuspensionBounceDemoActive ? LiveMm : SetMm;

    char StudioHdr[72] {};
    std::snprintf(StudioHdr, sizeof(StudioHdr), "ControlVehicle Studio  |  Ride %+d mm  |  Drag 360 deg", ShownMm);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, StudioHdr, 1256.0f, 58.0f, 9.8f,
        { 0.56f, 0.58f, 0.64f, 0.90f }, TextHorizontalAlign::Right, 0.04f);

    // Full-width matte obsidian 3D Studio Viewport (y = 82..470)
    ModularGaugeComponents::AppendStudioMeshViewport(OutBuffer, 640.0f, 276.0f, 1232.0f, 388.0f, 14.0f, true, 0.0f);

    // Ref 3 corner bracket reticle framing the 3D showcase
    const RgbaColor BCol = (Sec == 2u) ? RgbaColor{ 0.22f, 0.84f, 0.96f, 0.72f } : RgbaColor{ 1.0f, 1.0f, 1.0f, 0.16f };
    const float bL = 304.0f, bR = 976.0f, bT = 96.0f, bB = 452.0f, bLen = 18.0f;
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, bL, bT, bL + bLen, bT, 1.2f, BCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, bL, bT, bL, bT + bLen, 1.2f, BCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, bR - bLen, bT, bR, bT, 1.2f, BCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, bR, bT, bR, bT + bLen, 1.2f, BCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, bL, bB, bL + bLen, bB, 1.2f, BCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, bL, bB - bLen, bL, bB, 1.2f, BCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, bR - bLen, bB, bR, bB, 1.2f, BCol, 0.0f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, bR, bB - bLen, bR, bB, 1.2f, BCol, 0.0f);

    // Left floating Ref 4 Topographic Terrain & Elevation Ridge Card
    GraphicalInterfaceWidgets::AppendTopographicElevationCard(
        OutBuffer, Typeface, 154.0f, 274.0f, 256.0f, 332.0f,
        97.5f, 36.4f + static_cast<float>(ShownMm) * 0.01f, ShownMm, Reading.ElapsedSeconds);

    // Right floating Car-Free 2x2 Corner TPMS + Vehicle-Free Live Attitude Inclinometer
    char RideBadge[20] {};
    std::snprintf(RideBadge, sizeof(RideBadge), "%+d mm", ShownMm);
    GraphicalInterfaceWidgets::AppendWheelThermalGrid(
        OutBuffer, Typeface, 1126.0f, 184.0f, 256.0f, 168.0f, "Corner TPMS", RideBadge, Reading);

    SurfaceContainerDescriptor AttBox {};
    AttBox.CenterX = 1126.0f; AttBox.CenterY = 368.0f;
    AttBox.WidthPx = 256.0f;  AttBox.HeightPx = 172.0f;
    AttBox.CornerRadiusPx = 20.0f;
    AttBox.PrimaryTint = { 0.068f, 0.071f, 0.078f, 0.90f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, AttBox);
    const float LivePitch = (static_cast<float>(ShownMm) / 45.0f) * 0.08f
        + 0.03f * std::sin(static_cast<float>(Reading.ElapsedSeconds) * 0.8f);
    GraphicalInterfaceWidgets::AppendVehicleAttitudeInclinometer(
        OutBuffer, Typeface, 1126.0f, 368.0f, 64.0f, LivePitch, (Sec == 1u));

    // BOTTOM OBSIDIAN CONTROL DECK (y = 486..636)
    SurfaceContainerDescriptor Deck {};
    Deck.CenterX = 640.0f; Deck.CenterY = 562.0f;
    Deck.WidthPx = 1232.0f; Deck.HeightPx = 148.0f;
    Deck.CornerRadiusPx = 22.0f;
    Deck.PrimaryTint = { 0.070f, 0.073f, 0.080f, 0.97f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, Deck);

    if (Configuration.CustomizerSection == VehicleCustomizerSection::ExteriorCabinLighting)
    {
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Exterior Headlamps", 52.0f, 512.0f, 10.6f, { 0.88f, 0.90f, 0.94f, 0.96f }, TextHorizontalAlign::Left, 0.04f);
        struct BeamOpt { ExteriorHeadlampMode Mode; HmiTouchCommand Cmd; const char* Label; };
        static constexpr std::array<BeamOpt, 4u> kBeams {{
            { ExteriorHeadlampMode::Off,        HmiTouchCommand::SelectHeadlampOff,    "Off" },
            { ExteriorHeadlampMode::LowBeam,    HmiTouchCommand::SelectHeadlampLow,    "Low beam" },
            { ExteriorHeadlampMode::MatrixAuto, HmiTouchCommand::SelectHeadlampMatrix, "Matrix auto" },
            { ExteriorHeadlampMode::LaserHigh,  HmiTouchCommand::SelectHeadlampLaser,  "Laser high" },
        }};
        for (size_t i = 0u; i < kBeams.size(); ++i)
        {
            GraphicalInterfaceWidgets::AppendFilterChip(
                OutBuffer, &HitRegions_, Typeface, kBeams[i].Cmd,
                98.0f + static_cast<float>(i) * 102.0f, 558.0f, 94.0f, 34.0f, kBeams[i].Label,
                Configuration.HeadlampMode == kBeams[i].Mode,
                Configuration.HoveredCommand == kBeams[i].Cmd, Accent);
        }

        ModularGaugeComponents::AppendOrientedBar(OutBuffer, 470.0f, 504.0f, 470.0f, 616.0f, 1.0f, { 1.0f, 1.0f, 1.0f, 0.06f }, 0.0f);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Signature Optics", 494.0f, 512.0f, 10.6f, { 0.88f, 0.90f, 0.94f, 0.96f }, TextHorizontalAlign::Left, 0.04f);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Amber DRL", 494.0f, 558.0f, 10.0f, { 0.68f, 0.70f, 0.76f, 0.92f }, TextHorizontalAlign::Left, 0.04f);
        ToggleSwitchDescriptor DrlSw {};
        DrlSw.CenterX = 610.0f; DrlSw.CenterY = 558.0f;
        DrlSw.EngagedActive = Configuration.DaytimeSignatureAmber;
        DrlSw.HoveredFocus  = (Configuration.HoveredCommand == HmiTouchCommand::ToggleDaytimeSignature);
        DrlSw.ActiveTrackTint = Accent;
        GraphicalInterfaceWidgets::AppendToggleSwitch(OutBuffer, &HitRegions_, HmiTouchCommand::ToggleDaytimeSignature, DrlSw);

        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Light Carpet", 666.0f, 558.0f, 10.0f, { 0.68f, 0.70f, 0.76f, 0.92f }, TextHorizontalAlign::Left, 0.04f);
        ToggleSwitchDescriptor CarpSw {};
        CarpSw.CenterX = 794.0f; CarpSw.CenterY = 558.0f;
        CarpSw.EngagedActive = Configuration.WelcomeLightCarpetActive;
        CarpSw.HoveredFocus  = (Configuration.HoveredCommand == HmiTouchCommand::ToggleWelcomeCarpet);
        CarpSw.ActiveTrackTint = Accent;
        GraphicalInterfaceWidgets::AppendToggleSwitch(OutBuffer, &HitRegions_, HmiTouchCommand::ToggleWelcomeCarpet, CarpSw);

        ModularGaugeComponents::AppendOrientedBar(OutBuffer, 846.0f, 504.0f, 846.0f, 616.0f, 1.0f, { 1.0f, 1.0f, 1.0f, 0.06f }, 0.0f);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Cabin Ambient Swatches", 872.0f, 512.0f, 10.6f, { 0.88f, 0.90f, 0.94f, 0.96f }, TextHorizontalAlign::Left, 0.04f);
        for (uint8_t sw = 0u; sw < 5u; ++sw)
        {
            const HmiTouchCommand SwCmd = static_cast<HmiTouchCommand>(static_cast<uint16_t>(HmiTouchCommand::SelectAmbientSwatch0) + sw);
            const RgbaColor SwTint = GraphicalInterfaceWidgets::QueryAmbientAccentTint(sw);
            const float SwCx = 890.0f + static_cast<float>(sw) * 46.0f;
            GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, SwCmd, SwCx, 558.0f, 40.0f, 40.0f);
            if (Configuration.CabinAmbientColorIndex == sw)
            {
                RadialArcParameters Ring {};
                Ring.CenterX = SwCx; Ring.CenterY = 558.0f;
                Ring.InnerRadiusPx = 16.0f; Ring.OuterRadiusPx = 18.2f;
                Ring.StartAngleRad = 0.0f; Ring.SweepAngleRad = 6.2831853f;
                Ring.StartColor = { 0.96f, 0.97f, 0.99f, 1.0f }; Ring.EndColor = Ring.StartColor;
                ModularGaugeComponents::AppendRadialArc(OutBuffer, Ring);
            }
            PanelBoxParameters Dot {};
            Dot.CenterX = SwCx; Dot.CenterY = 558.0f; Dot.WidthPx = 26.0f; Dot.HeightPx = 26.0f; Dot.CornerRadiusPx = 13.0f;
            Dot.PrimaryColor = SwTint; Dot.SecondaryColor = SwTint;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Dot);
        }
        CommandCapsuleDescriptor ClusterBtn {};
        ClusterBtn.CenterX = 1170.0f; ClusterBtn.CenterY = 558.0f;
        ClusterBtn.WidthPx = 122.0f;  ClusterBtn.HeightPx = 34.0f;
        ClusterBtn.LabelText = "Cluster Dial";
        ClusterBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::CycleClusterTheme);
        ClusterBtn.TextScalePx = 9.8f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::CycleClusterTheme, ClusterBtn);
    }
    else if (Configuration.CustomizerSection == VehicleCustomizerSection::AdaptiveAirSuspension)
    {
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Air Spring Ride Height", 52.0f, 512.0f, 10.6f, { 0.88f, 0.90f, 0.94f, 0.96f }, TextHorizontalAlign::Left, 0.04f);
        char MmTxt[16] {};
        std::snprintf(MmTxt, sizeof(MmTxt), "%+d mm", ShownMm);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, MmTxt, 498.0f, 512.0f, 11.2f, { 0.94f, 0.62f, 0.16f, 0.98f }, TextHorizontalAlign::Right, 0.04f);

        struct HeightOpt { SuspensionHeightPreset Preset; HmiTouchCommand Cmd; const char* Label; };
        static constexpr std::array<HeightOpt, 3u> kHeights {{
            { SuspensionHeightPreset::TrackLowered, HmiTouchCommand::SelectRideHeightLow,    "Track -25" },
            { SuspensionHeightPreset::NormalRoad,   HmiTouchCommand::SelectRideHeightNormal, "Normal 0" },
            { SuspensionHeightPreset::RampLift,     HmiTouchCommand::SelectRideHeightLift,   "Lift +45" },
        }};
        for (size_t i = 0u; i < kHeights.size(); ++i)
        {
            const bool Sel = !Configuration.SuspensionBounceDemoActive && (Configuration.RideHeightPreset == kHeights[i].Preset);
            GraphicalInterfaceWidgets::AppendFilterChip(
                OutBuffer, &HitRegions_, Typeface, kHeights[i].Cmd,
                98.0f + static_cast<float>(i) * 102.0f, 558.0f, 94.0f, 34.0f, kHeights[i].Label,
                Sel, Configuration.HoveredCommand == kHeights[i].Cmd, Accent);
        }
        CommandCapsuleDescriptor BounceBtn {};
        BounceBtn.CenterX = 432.0f; BounceBtn.CenterY = 558.0f;
        BounceBtn.WidthPx = 122.0f; BounceBtn.HeightPx = 34.0f;
        BounceBtn.LabelText = Configuration.SuspensionBounceDemoActive ? "Heave Active" : "Bounce Demo";
        BounceBtn.SelectedActive = Configuration.SuspensionBounceDemoActive;
        BounceBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::ToggleSuspensionBounceDemo);
        BounceBtn.TextScalePx = 9.8f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleSuspensionBounceDemo, BounceBtn);

        ModularGaugeComponents::AppendOrientedBar(OutBuffer, 516.0f, 504.0f, 516.0f, 616.0f, 1.0f, { 1.0f, 1.0f, 1.0f, 0.06f }, 0.0f);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Continuous Height Trim (-45..+65 mm)", 540.0f, 512.0f, 10.4f, { 0.88f, 0.90f, 0.94f, 0.96f }, TextHorizontalAlign::Left, 0.04f);

        CommandCapsuleDescriptor DownBtn {};
        DownBtn.CenterX = 560.0f; DownBtn.CenterY = 558.0f; DownBtn.WidthPx = 38.0f; DownBtn.HeightPx = 32.0f;
        DownBtn.LabelText = "-"; DownBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::RideHeightDecrease);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::RideHeightDecrease, DownBtn);

        ContinuousSliderDescriptor HeightSlider {};
        HeightSlider.CenterX = 686.0f; HeightSlider.CenterY = 558.0f; HeightSlider.TrackWidthPx = 184.0f;
        HeightSlider.NormalizedFraction01 = std::clamp((Configuration.RideHeightMillimeters + 45.0f) / 110.0f, 0.0f, 1.0f);
        HeightSlider.ActiveTrackTint = { 0.94f, 0.62f, 0.16f, 1.0f };
        GraphicalInterfaceWidgets::AppendContinuousSlider(OutBuffer, HeightSlider);

        CommandCapsuleDescriptor UpBtn = DownBtn;
        UpBtn.CenterX = 812.0f; UpBtn.LabelText = "+"; UpBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::RideHeightIncrease);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::RideHeightIncrease, UpBtn);

        ModularGaugeComponents::AppendOrientedBar(OutBuffer, 854.0f, 504.0f, 854.0f, 616.0f, 1.0f, { 1.0f, 1.0f, 1.0f, 0.06f }, 0.0f);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "48V Active Roll & Damping", 878.0f, 512.0f, 10.4f, { 0.88f, 0.90f, 0.94f, 0.96f }, TextHorizontalAlign::Left, 0.04f);
        ToggleSwitchDescriptor RollSw {};
        RollSw.CenterX = 1204.0f; RollSw.CenterY = 512.0f;
        RollSw.EngagedActive = Configuration.AntiRollFirmActive;
        RollSw.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::ToggleAntiRollBar);
        RollSw.ActiveTrackTint = Accent;
        GraphicalInterfaceWidgets::AppendToggleSwitch(OutBuffer, &HitRegions_, HmiTouchCommand::ToggleAntiRollBar, RollSw);

        struct DriveOpt { VehicleDriveProfile Prof; HmiTouchCommand Cmd; const char* Name; };
        static constexpr std::array<DriveOpt, 4u> kDrives {{
            { VehicleDriveProfile::Comfort, HmiTouchCommand::SelectDriveComfort, "Comfort" },
            { VehicleDriveProfile::Sport,   HmiTouchCommand::SelectDriveSport,   "Sport" },
            { VehicleDriveProfile::Track,   HmiTouchCommand::SelectDriveTrack,   "Track" },
            { VehicleDriveProfile::Drift,   HmiTouchCommand::SelectDriveDrift,   "Drift" },
        }};
        for (size_t i = 0u; i < kDrives.size(); ++i)
        {
            GraphicalInterfaceWidgets::AppendFilterChip(
                OutBuffer, &HitRegions_, Typeface, kDrives[i].Cmd,
                918.0f + static_cast<float>(i) * 86.0f, 558.0f, 78.0f, 32.0f, kDrives[i].Name,
                Configuration.DriveProfile == kDrives[i].Prof,
                Configuration.HoveredCommand == kDrives[i].Cmd, Accent);
        }
    }
    else
    {
        char XrayHdr[64] {};
        std::snprintf(XrayHdr, sizeof(XrayHdr), "X-Ray Cabin  |  %d deg Recline", static_cast<int>(std::lround(Configuration.SeatReclineDegrees)));
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, XrayHdr, 52.0f, 512.0f, 10.6f, { 0.24f, 0.86f, 0.98f, 0.96f }, TextHorizontalAlign::Left, 0.04f);

        struct SeatOpt { CabinSeatingPreset Preset; HmiTouchCommand Cmd; const char* Label; };
        static constexpr std::array<SeatOpt, 4u> kSeats {{
            { CabinSeatingPreset::DriverSport,     HmiTouchCommand::SelectSeatingSport,  "Sport" },
            { CabinSeatingPreset::ExecutiveLounge, HmiTouchCommand::SelectSeatingLounge, "Lounge" },
            { CabinSeatingPreset::CargoFlatFold,   HmiTouchCommand::SelectSeatingCargo,  "Cargo" },
            { CabinSeatingPreset::CampRelax,       HmiTouchCommand::SelectSeatingCamp,   "Camp" },
        }};
        for (size_t i = 0u; i < kSeats.size(); ++i)
        {
            GraphicalInterfaceWidgets::AppendFilterChip(
                OutBuffer, &HitRegions_, Typeface, kSeats[i].Cmd,
                94.0f + static_cast<float>(i) * 92.0f, 558.0f, 84.0f, 34.0f, kSeats[i].Label,
                Configuration.SeatingPreset == kSeats[i].Preset,
                Configuration.HoveredCommand == kSeats[i].Cmd, Accent);
        }

        ModularGaugeComponents::AppendOrientedBar(OutBuffer, 434.0f, 504.0f, 434.0f, 616.0f, 1.0f, { 1.0f, 1.0f, 1.0f, 0.06f }, 0.0f);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Backrest Recline", 458.0f, 512.0f, 10.2f, { 0.88f, 0.90f, 0.94f, 0.96f }, TextHorizontalAlign::Left, 0.04f);
        CommandCapsuleDescriptor RecMinus {};
        RecMinus.CenterX = 476.0f; RecMinus.CenterY = 558.0f; RecMinus.WidthPx = 34.0f; RecMinus.HeightPx = 30.0f;
        RecMinus.LabelText = "-"; RecMinus.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::SeatReclineDecrease);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SeatReclineDecrease, RecMinus);

        ContinuousSliderDescriptor RecSlider {};
        RecSlider.CenterX = 554.0f; RecSlider.CenterY = 558.0f; RecSlider.TrackWidthPx = 102.0f;
        RecSlider.NormalizedFraction01 = std::clamp((Configuration.SeatReclineDegrees - 14.0f) / 50.0f, 0.0f, 1.0f);
        RecSlider.ActiveTrackTint = { 0.22f, 0.84f, 0.96f, 1.0f };
        GraphicalInterfaceWidgets::AppendContinuousSlider(OutBuffer, RecSlider);

        CommandCapsuleDescriptor RecPlus = RecMinus;
        RecPlus.CenterX = 632.0f; RecPlus.LabelText = "+"; RecPlus.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::SeatReclineIncrease);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SeatReclineIncrease, RecPlus);

        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Fore / Aft Cushion", 672.0f, 512.0f, 10.2f, { 0.88f, 0.90f, 0.94f, 0.96f }, TextHorizontalAlign::Left, 0.04f);
        CommandCapsuleDescriptor SlideBack = RecMinus;
        SlideBack.CenterX = 690.0f; SlideBack.LabelText = "<"; SlideBack.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::SeatSlideForward);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SeatSlideForward, SlideBack);

        ContinuousSliderDescriptor SlideSlider = RecSlider;
        SlideSlider.CenterX = 768.0f; SlideSlider.NormalizedFraction01 = Configuration.SeatSlideNormalized;
        GraphicalInterfaceWidgets::AppendContinuousSlider(OutBuffer, SlideSlider);

        CommandCapsuleDescriptor SlideFwd = SlideBack;
        SlideFwd.CenterX = 846.0f; SlideFwd.LabelText = ">"; SlideFwd.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::SeatSlideRearward);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::SeatSlideRearward, SlideFwd);

        ModularGaugeComponents::AppendOrientedBar(OutBuffer, 884.0f, 504.0f, 884.0f, 616.0f, 1.0f, { 1.0f, 1.0f, 1.0f, 0.06f }, 0.0f);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "Massage & Thermal Bolsters", 908.0f, 512.0f, 10.2f, { 0.88f, 0.90f, 0.94f, 0.96f }, TextHorizontalAlign::Left, 0.04f);
        static constexpr std::array<const char*, 3u> kMassageLabels {{ "Massage: Off", "Wave", "Pulse" }};
        CommandCapsuleDescriptor MsgBtn {};
        MsgBtn.CenterX = 966.0f; MsgBtn.CenterY = 558.0f; MsgBtn.WidthPx = 112.0f; MsgBtn.HeightPx = 34.0f;
        MsgBtn.LabelText = kMassageLabels[Configuration.SeatMassageMode % 3u];
        MsgBtn.SelectedActive = (Configuration.SeatMassageMode > 0u);
        MsgBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::CycleSeatMassageMode);
        MsgBtn.TextScalePx = 9.8f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::CycleSeatMassageMode, MsgBtn);

        char LBuf[20] {}; std::snprintf(LBuf, sizeof(LBuf), "Driver: %u", Configuration.LeftSeatHeatLevel);
        CommandCapsuleDescriptor LBtn = MsgBtn;
        LBtn.CenterX = 1084.0f; LBtn.WidthPx = 106.0f; LBtn.LabelText = LBuf;
        LBtn.SelectedActive = (Configuration.LeftSeatHeatLevel > 0u);
        LBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::ToggleSeatHeatLeft);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleSeatHeatLeft, LBtn);

        char RBuf[20] {}; std::snprintf(RBuf, sizeof(RBuf), "Pass: %u", Configuration.RightSeatHeatLevel);
        CommandCapsuleDescriptor RBtn = LBtn;
        RBtn.CenterX = 1196.0f; RBtn.WidthPx = 100.0f; RBtn.LabelText = RBuf;
        RBtn.SelectedActive = (Configuration.RightSeatHeatLevel > 0u);
        RBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::ToggleSeatHeatRight);
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleSeatHeatRight, RBtn);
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
        56.0f, MetaY, 9.8f, Accent, TextHorizontalAlign::Left, 0.12f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Article.ReadTimeTag,
        150.0f, MetaY, 9.6f, { 0.58f, 0.63f, 0.72f, 0.90f }, TextHorizontalAlign::Left, 0.1f);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Article.HeadlineText,
        56.0f, MetaY + 26.0f, 14.5f, { 0.96f, 0.97f, 0.99f, 1.0f }, TextHorizontalAlign::Left, 0.1f);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Article.SummaryLine0,
        56.0f, MetaY + 56.0f, 10.4f, { 0.80f, 0.84f, 0.90f, 0.94f }, TextHorizontalAlign::Left, 0.08f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Article.SummaryLine1,
        56.0f, MetaY + 76.0f, 10.4f, { 0.80f, 0.84f, 0.90f, 0.94f }, TextHorizontalAlign::Left, 0.08f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, Article.SummaryLine2,
        56.0f, MetaY + 96.0f, 10.2f, { 0.68f, 0.73f, 0.82f, 0.90f }, TextHorizontalAlign::Left, 0.08f);

    if (Configuration.FeedReaderExpanded)
    {
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Article.ExtendedLine0,
            56.0f, MetaY + 126.0f, 10.0f, { 0.74f, 0.79f, 0.88f, 0.92f }, TextHorizontalAlign::Left, 0.08f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Article.ExtendedLine1,
            56.0f, MetaY + 146.0f, 10.0f, { 0.74f, 0.79f, 0.88f, 0.92f }, TextHorizontalAlign::Left, 0.08f);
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
        798.0f, 120.0f, 11.4f, { 0.84f, 0.88f, 0.94f, 0.92f }, TextHorizontalAlign::Left, 0.1f);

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
        1140.0f, 72.0f, 168.0f, 38.0f, "Chassis & Cabin",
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
    FeaturedIcon.Motif       = ApplicationIconMotif::VehicleSliders;
    GraphicalInterfaceWidgets::AppendSquircleApplicationIcon(OutBuffer, nullptr, Typeface, HmiTouchCommand::None, FeaturedIcon);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Editors' Choice  |  3D Suspension Telemetry",
        152.0f, 144.0f, 9.8f, { 0.52f, 0.84f, 0.94f, 0.92f }, TextHorizontalAlign::Left, 0.1f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Aero Telemetry Pro  -  Live 3D Coilover & Chassis Studio",
        152.0f, 170.0f, 14.2f, { 0.96f, 0.97f, 0.99f, 1.0f }, TextHorizontalAlign::Left, 0.1f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Real-time holographic chassis wireframe, helical coil springs & 4-zone cabin thermal map.",
        152.0f, 194.0f, 10.2f, { 0.68f, 0.74f, 0.84f, 0.90f }, TextHorizontalAlign::Left, 0.08f);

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
            TileCx - 190.0f, TileCy - 18.0f, 11.8f, { 0.96f, 0.97f, 0.99f, 1.0f }, TextHorizontalAlign::Left, 0.1f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, Pkg.DeveloperText,
            TileCx - 190.0f, TileCy + 2.0f, 9.8f, { 0.60f, 0.66f, 0.76f, 0.90f }, TextHorizontalAlign::Left, 0.08f);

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
    ExitBtn.CenterX      = 84.0f;
    ExitBtn.WidthPx      = 66.0f;
    ExitBtn.HeightPx     = 34.0f;
    ExitBtn.LabelText    = "Exit";
    ExitBtn.HoveredFocus = (Configuration.HoveredCommand == HmiTouchCommand::AndroidNavigateBack);
    ExitBtn.AccentTint   = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::AndroidNavigateBack, ExitBtn);

    // 6 Playable Flagship Games in Game Center (including Lumina 2.5D Rayman-style 3D-in-2D platformer!)
    struct GameTab
    {
        ArcadeGameSelection Mode;
        HmiTouchCommand     Cmd;
        const char*         Title;
        float               WidthPx;
    };
    static constexpr std::array<GameTab, 6u> kGameTabs {{
        { ArcadeGameSelection::HighwayOutrun,     HmiTouchCommand::ArcadeSelectGameOutrun, "Outrun",      88.0f },
        { ArcadeGameSelection::TougeDriftArena,   HmiTouchCommand::ArcadeSelectGameDrift,  "Drift",       80.0f },
        { ArcadeGameSelection::ParktronicSlalom,  HmiTouchCommand::ArcadeSelectGameSlalom, "Slalom",      86.0f },
        { ArcadeGameSelection::LuminaSprints25D,  HmiTouchCommand::ArcadeSelectGameLumina, "Lumina 2.5D", 116.0f },
        { ArcadeGameSelection::HyperWarpTube,     HmiTouchCommand::ArcadeSelectGameWarp,   "Warp Tube",   104.0f },
        { ArcadeGameSelection::OrbitPrismBreaker, HmiTouchCommand::ArcadeSelectGamePrism,  "Prism Break", 112.0f },
    }};
    float TabCursorX = 128.0f;
    for (size_t Idx = 0u; Idx < kGameTabs.size(); ++Idx)
    {
        const bool Active = (Configuration.ArcadeSelectedGame == kGameTabs[Idx].Mode);
        CommandCapsuleDescriptor Tab {};
        Tab.CenterX        = TabCursorX + 0.5f * kGameTabs[Idx].WidthPx;
        Tab.CenterY        = 80.0f;
        Tab.WidthPx        = kGameTabs[Idx].WidthPx;
        Tab.HeightPx       = 34.0f;
        Tab.LabelText      = kGameTabs[Idx].Title;
        Tab.FilledPrimary  = Active;
        Tab.HoveredFocus   = (Configuration.HoveredCommand == kGameTabs[Idx].Cmd);
        Tab.AccentTint     = (Idx == 3u) ? RgbaColor{ 0.18f, 0.88f, 0.64f, 1.0f } : Accent;
        Tab.TextScalePx    = 10.6f;
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, kGameTabs[Idx].Cmd, Tab);
        TabCursorX += kGameTabs[Idx].WidthPx + 8.0f;
    }

    char ScoreBuf[80] {};
    std::snprintf(ScoreBuf, sizeof(ScoreBuf), "Score %u  |  %ux  |  Best %u",
        Configuration.ArcadeScorePoints,
        std::max<uint32_t>(1u, Configuration.ArcadeComboMultiplier),
        Configuration.ArcadeBestPoints);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, ScoreBuf,
        960.0f, 80.0f, 11.8f, { 0.98f, 0.86f, 0.42f, 1.0f }, TextHorizontalAlign::Center, 0.15f);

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
    else if (Configuration.ArcadeSelectedGame == ArcadeGameSelection::ParktronicSlalom)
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
    else if (Configuration.ArcadeSelectedGame == ArcadeGameSelection::LuminaSprints25D)
    {
        char LuminaHud[96] {};
        std::snprintf(LuminaHud, sizeof(LuminaHud),
            "SUNGLASS CANOPY 2.5D   |   Pipa Lantern-Sprite   |   Sun-Chimes: %u   |   %s",
            Configuration.ArcadeLuminaChimesTotal,
            Configuration.ArcadeLuminaGliding ? "LEAF-ROTOR GLIDE" : (Configuration.ArcadeLuminaDashSec > 0.0f ? "DASH SMACK!" : "SPRINT"));
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, LuminaHud,
            640.0f, 132.0f, 13.8f, { 0.98f, 0.94f, 0.72f, 0.96f }, TextHorizontalAlign::Center, 0.14f);
        if (Configuration.ArcadeNearMissFlashSec > 0.0f)
        {
            ModularGaugeComponents::AppendCharacterRun(
                OutBuffer, Typeface, "SUN-CHIME BURST  +300!",
                640.0f, 160.0f, 17.5f, { 0.24f, 0.96f, 0.68f, 1.0f }, TextHorizontalAlign::Center, 0.25f);
        }
    }
    else if (Configuration.ArcadeSelectedGame == ArcadeGameSelection::HyperWarpTube)
    {
        char WarpHud[96] {};
        std::snprintf(WarpHud, sizeof(WarpHud),
            "OCTAGONAL WARP TUBE   |   Depth %d m   |   %s",
            static_cast<int>(Configuration.ArcadeWarpDepth),
            (Configuration.ArcadeWarpPhaseSec > 0.0f) ? "PHASE-SHIFT ACTIVE!" : "Align with Cyan Gap Sector");
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, WarpHud,
            640.0f, 132.0f, 14.2f, { 0.42f, 0.92f, 1.0f, 0.96f }, TextHorizontalAlign::Center, 0.18f);
    }
    else
    {
        uint32_t LeftBricks = 0u;
        for (uint32_t Bi = 0u; Bi < 24u; ++Bi) if ((Configuration.ArcadePrismBrickMask & (1u << Bi)) != 0u) ++LeftBricks;
        char PrismHud[80] {};
        std::snprintf(PrismHud, sizeof(PrismHud), "ORBIT PRISM BREAKER 3D   |   Crystal Cores Left: %u / 24", LeftBricks);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, PrismHud,
            640.0f, 132.0f, 14.2f, { 0.96f, 0.72f, 0.98f, 0.96f }, TextHorizontalAlign::Center, 0.16f);
    }

    // Bottom Tactile Game Controls
    const bool IsLumina = (Configuration.ArcadeSelectedGame == ArcadeGameSelection::LuminaSprints25D);
    const bool IsWarp   = (Configuration.ArcadeSelectedGame == ArcadeGameSelection::HyperWarpTube);
    const bool IsPrism  = (Configuration.ArcadeSelectedGame == ArcadeGameSelection::OrbitPrismBreaker);

    CommandCapsuleDescriptor LeftPad {};
    LeftPad.CenterX      = 144.0f;
    LeftPad.CenterY      = 612.0f;
    LeftPad.WidthPx      = 156.0f;
    LeftPad.HeightPx     = 44.0f;
    LeftPad.LabelText    = IsLumina ? "< Brake Pace"
        : (IsWarp ? "< Roll Left"
            : (IsPrism ? "< Slide Left"
                : ((Configuration.ArcadeSelectedGame == ArcadeGameSelection::TougeDriftArena) ? "< Tighten line" : "< Steer left")));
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
    else if (IsLumina)
    {
        CommandCapsuleDescriptor DashPad = LeftPad;
        DashPad.CenterX        = 836.0f;
        DashPad.WidthPx        = 152.0f;
        DashPad.LabelText      = (Configuration.ArcadeLuminaDashSec > 0.0f) ? "SMACKING!" : "Dash Smack";
        DashPad.SelectedActive = (Configuration.ArcadeLuminaDashSec > 0.0f);
        DashPad.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::ArcadeSecondaryAction);
        DashPad.AccentTint     = { 0.98f, 0.72f, 0.18f, 1.0f };
        GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ArcadeSecondaryAction, DashPad);
    }

    CommandCapsuleDescriptor ActionPad = LeftPad;
    ActionPad.CenterX       = 1002.0f;
    ActionPad.WidthPx       = 152.0f;
    ActionPad.LabelText     = IsLumina
        ? (Configuration.ArcadeLuminaGrounded ? "Jump Up" : (Configuration.ArcadeLuminaGliding ? "Gliding!" : "Leaf Glide"))
        : (IsWarp
            ? ((Configuration.ArcadeWarpPhaseSec > 0.0f) ? "Phase Active!" : "Phase Shift")
            : (IsPrism
                ? "Hyper Orb"
                : ((Configuration.ArcadeSelectedGame == ArcadeGameSelection::TougeDriftArena)
                    ? ((Configuration.ArcadeBoostRemainingSec > 0.0f) ? "Angle Kick!" : "Drift Kick")
                    : ((Configuration.ArcadeSelectedGame == ArcadeGameSelection::ParktronicSlalom)
                        ? "Pulse Throttle"
                        : ((Configuration.ArcadeBoostRemainingSec > 0.0f) ? "Nitro active!" : "Twin Nitro")))));
    ActionPad.FilledPrimary = true;
    ActionPad.HoveredFocus  = (Configuration.HoveredCommand == HmiTouchCommand::ArcadeTriggerBoost);
    ActionPad.AccentTint    = IsLumina ? RgbaColor{ 0.18f, 0.88f, 0.64f, 1.0f } : Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ArcadeTriggerBoost, ActionPad);

    CommandCapsuleDescriptor RightPad = LeftPad;
    RightPad.CenterX      = 1164.0f;
    RightPad.WidthPx      = 152.0f;
    RightPad.LabelText    = IsLumina ? "Sprint Fast >"
        : (IsWarp ? "Roll Right >"
            : (IsPrism ? "Slide Right >"
                : ((Configuration.ArcadeSelectedGame == ArcadeGameSelection::TougeDriftArena) ? "Swing wide >" : "Steer right >")));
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
        64.0f, 76.0f, 14.0f, { 0.95f, 0.96f, 0.99f, 1.0f }, TextHorizontalAlign::Left, 0.12f);

    struct RecentEntry
    {
        ApplicationIconMotif Motif;
        const char*          Title;
        const char*          Caption;
        HmiTouchCommand      Command;
    };
    static constexpr std::array<RecentEntry, 4u> kRecents {{
        { ApplicationIconMotif::VehicleSliders,  "Car settings", "Lights, Air Suspension & Seats", HmiTouchCommand::LaunchCarCustomizerApp },
        { ApplicationIconMotif::MessengerBubble, "Messenger",    "Scrollable chats, calls & media",HmiTouchCommand::LaunchMessagingApp },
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
        HeaderIcon.DimensionPx = 32.0f;
        HeaderIcon.Motif       = kRecents[Idx].Motif;
        GraphicalInterfaceWidgets::AppendSquircleApplicationIcon(OutBuffer, nullptr, Typeface, HmiTouchCommand::None, HeaderIcon);

        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kRecents[Idx].Title,
            Cx - 78.0f, 136.0f, 11.8f, { 0.95f, 0.96f, 0.99f, 1.0f }, TextHorizontalAlign::Left, 0.1f);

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
    static constexpr std::array<ThreadDescriptor, 12u> kThreads {{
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
        { "Elena Vance",         "Elena Vance",          "Sent 3 track maps - 1h",        6u, 6u, false, true,
          "Uploaded the Spa & Nordschleife telemetry overlays.",
          "Sector 2 braking markers are synced to the HUD.",
          "Tire temps peaked right at 88 C on the warm-up lap.",
          "Ready for the endurance stint whenever you are." },
        { "Marcus Sterling",     "Marcus Sterling",      "Dyno pull hit 612 hp - 2h",     3u, 3u, false, false,
          "Just finished the Stage 2 calibration on the dyno.",
          "Torque curve stays completely flat from 2800 to 6400 rpm.",
          "Exhaust valve map switches cleanly in Sport Plus.",
          "Keys are waiting at Bay 3 when you swing by." },
        { "Design Lab Sync",     "Cockpit Design Lab",   "Nina: New Material 3... - 3h",  2u, 5u, true,  true,
          "New Material 3 typography tokens are live in staging!",
          "Compact spacing makes every screen read like native Android.",
          "Scrollbars and touch inertia feel super responsive.",
          "Let's review the climate and media screens at 3pm." },
        { "Roadtrip Crew",       "Alpine Roadtrip Crew", "Sam: Stelvio Pass is... - 5h",  7u, 4u, true,  true,
          "Stelvio Pass just reopened for the season!",
          "Booked four bays with 22 kW chargers at the summit hotel.",
          "Convoy leaves Munich South at 06:30 sharp.",
          "Charge to 95% tonight and pack warm layers!" },
    }};

    const uint8_t SelIdx = static_cast<uint8_t>(Configuration.MessengerSelectedThread % kThreads.size());
    const auto&   Active = kThreads[SelIdx];

    static constexpr std::array<HmiTouchCommand, 12u> kThreadCmds {{
        HmiTouchCommand::MessengerSelectThread0,  HmiTouchCommand::MessengerSelectThread1,
        HmiTouchCommand::MessengerSelectThread2,  HmiTouchCommand::MessengerSelectThread3,
        HmiTouchCommand::MessengerSelectThread4,  HmiTouchCommand::MessengerSelectThread5,
        HmiTouchCommand::MessengerSelectThread6,  HmiTouchCommand::MessengerSelectThread7,
        HmiTouchCommand::MessengerSelectThread8,  HmiTouchCommand::MessengerSelectThread9,
        HmiTouchCommand::MessengerSelectThread10, HmiTouchCommand::MessengerSelectThread11,
    }};

    // Scrollable conversation directory viewport (y = 132..588)
    constexpr float ThreadViewTop     = 132.0f;
    constexpr float ThreadViewBottom  = 588.0f;
    constexpr float ThreadViewHeight  = ThreadViewBottom - ThreadViewTop;
    constexpr float ThreadRowStride   = 50.0f;
    const float     ThreadContentH    = static_cast<float>(kThreads.size()) * ThreadRowStride + 8.0f;
    const float     ThreadMaxScroll   = std::max(0.0f, ThreadContentH - ThreadViewHeight);
    LastMessengerThreadMaxScrollPx_   = ThreadMaxScroll;
    const float     ThreadScroll      = std::clamp(Configuration.MessengerThreadScrollPx, 0.0f, ThreadMaxScroll);

    OutBuffer.PushClipRegion({ 14.0f, ThreadViewTop, 285.0f, ThreadViewBottom });

    for (size_t Idx = 0u; Idx < kThreads.size(); ++Idx)
    {
        const float RowCy = ThreadViewTop + 26.0f + static_cast<float>(Idx) * ThreadRowStride - ThreadScroll;
        if (RowCy + 26.0f < ThreadViewTop || RowCy - 26.0f > ThreadViewBottom)
        {
            continue;
        }
        const bool Selected = (Idx == SelIdx);
        const auto RowCmd   = kThreadCmds[Idx];

        const float HitTop = std::max(ThreadViewTop, RowCy - 24.0f);
        const float HitBot = std::min(ThreadViewBottom, RowCy + 24.0f);
        if (HitBot - HitTop > 6.0f)
        {
            GraphicalInterfaceWidgets::RegisterInteractiveZone(
                &HitRegions_, RowCmd, 144.0f, 0.5f * (HitTop + HitBot), 252.0f, HitBot - HitTop);
        }

        if (Selected || Configuration.HoveredCommand == RowCmd)
        {
            PanelBoxParameters RowHi {};
            RowHi.CenterX        = 146.0f;
            RowHi.CenterY        = RowCy;
            RowHi.WidthPx        = 254.0f;
            RowHi.HeightPx       = 44.0f;
            RowHi.CornerRadiusPx = 10.0f;
            RowHi.PrimaryColor   = RowSelectFill;
            RowHi.SecondaryColor = RowSelectFill;
            ModularGaugeComponents::AppendRoundedPanel(OutBuffer, RowHi);
        }
        if (Selected)
        {
            ModularGaugeComponents::AppendOrientedBar(
                OutBuffer, 19.0f, RowCy - 15.0f, 19.0f, RowCy + 15.0f, 2.8f, ChatAccent, 1.4f);
        }

        const RgbaColor AvatarCut = Selected
            ? (LightTheme ? RgbaColor{ 0.92f, 0.95f, 0.99f, 1.0f } : RgbaColor{ 0.18f, 0.19f, 0.20f, 1.0f })
            : SurfaceBg;
        if (kThreads[Idx].GroupThread)
        {
            GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 38.0f, RowCy, 12.0f, kThreads[Idx].AvatarA, false, AvatarCut);
            GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 52.0f, RowCy, 12.0f, kThreads[Idx].AvatarB, kThreads[Idx].OnlineActive, AvatarCut);
        }
        else
        {
            GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 44.0f, RowCy, 14.5f, kThreads[Idx].AvatarA, kThreads[Idx].OnlineActive, AvatarCut);
        }

        const float TextLeftX = kThreads[Idx].GroupThread ? 72.0f : 68.0f;
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kThreads[Idx].Title,
            TextLeftX, RowCy - 7.0f, 10.2f, PrimaryText, TextHorizontalAlign::Left, 0.08f);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, kThreads[Idx].Preview,
            TextLeftX, RowCy + 7.5f, 8.6f, Selected ? PrimaryText : MutedText, TextHorizontalAlign::Left, 0.06f);
    }

    OutBuffer.PopClipRegion();

    // Slim interactive thread scrollbar (x = 280)
    if (ThreadMaxScroll > 1.0f)
    {
        constexpr float TrackTop = ThreadViewTop + 6.0f;
        constexpr float TrackH   = ThreadViewHeight - 12.0f;
        const float     ThumbH   = std::max(38.0f, TrackH * (ThreadViewHeight / ThreadContentH));
        const float     ThumbFrac= ThreadScroll / ThreadMaxScroll;
        const float     ThumbCy  = TrackTop + 0.5f * ThumbH + ThumbFrac * (TrackH - ThumbH);
        const bool      HoverBar = (Configuration.HoveredCommand == HmiTouchCommand::MessengerThreadScrollbarScrub);

        GraphicalInterfaceWidgets::RegisterInteractiveZone(
            &HitRegions_, HmiTouchCommand::MessengerThreadScrollbarScrub, 279.0f, TrackTop + 0.5f * TrackH, 16.0f, TrackH);
        PanelBoxParameters Track {};
        Track.CenterX = 280.0f; Track.CenterY = TrackTop + 0.5f * TrackH; Track.WidthPx = 3.0f; Track.HeightPx = TrackH; Track.CornerRadiusPx = 1.5f;
        Track.PrimaryColor = HairlineTint; Track.SecondaryColor = HairlineTint;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Track);

        PanelBoxParameters Thumb {};
        Thumb.CenterX = 280.0f; Thumb.CenterY = ThumbCy; Thumb.WidthPx = HoverBar ? 5.0f : 3.5f; Thumb.HeightPx = ThumbH; Thumb.CornerRadiusPx = 2.5f;
        Thumb.PrimaryColor = HoverBar ? ChatAccent : MutedText; Thumb.SecondaryColor = Thumb.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Thumb);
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
        310.0f, 106.0f, 14.5f, PrimaryText, TextHorizontalAlign::Left, 0.12f);

    if (Configuration.MessengerVoiceCallActive || Configuration.MessengerVideoCallActive)
    {
        const int CallSec = static_cast<int>(Configuration.MessengerCallTimerSec);
        char CallText[48] {};
        std::snprintf(
            CallText, sizeof(CallText), "%s  %02d:%02d",
            Configuration.MessengerVideoCallActive ? "HD Video Live" : "Voice Call",
            (CallSec / 60) % 60, CallSec % 60);
        PanelBoxParameters CallBanner {};
        CallBanner.CenterX = 608.0f; CallBanner.CenterY = 106.0f; CallBanner.WidthPx = 152.0f; CallBanner.HeightPx = 24.0f; CallBanner.CornerRadiusPx = 12.0f;
        CallBanner.PrimaryColor = { 0.12f, 0.72f, 0.42f, 0.95f }; CallBanner.SecondaryColor = CallBanner.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, CallBanner);
        ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, CallText, 608.0f, 106.0f, 9.6f, { 1.0f, 1.0f, 1.0f, 1.0f }, TextHorizontalAlign::Center);
    }

    // Header scroll Up/Down buttons for touchscreens alongside mouse-wheel & drag scrolling
    auto AppendScrollPill = [&](HmiTouchCommand Cmd, float Cx, bool UpArrow)
    {
        const bool Hovered = (Configuration.HoveredCommand == Cmd);
        GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, Cmd, Cx, 106.0f, 28.0f, 28.0f);
        PanelBoxParameters Btn {};
        Btn.CenterX = Cx; Btn.CenterY = 106.0f; Btn.WidthPx = 24.0f; Btn.HeightPx = 24.0f; Btn.CornerRadiusPx = 12.0f;
        Btn.PrimaryColor   = Hovered ? ChatAccent : ButtonFill;
        Btn.SecondaryColor = Btn.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Btn);
        const RgbaColor IconCol = Hovered ? RgbaColor{ 1.0f, 1.0f, 1.0f, 1.0f } : MutedText;
        const float Dy = UpArrow ? -2.2f : 2.2f;
        ModularGaugeComponents::AppendOrientedBar(OutBuffer, Cx - 4.0f, 106.0f - Dy, Cx, 106.0f + Dy, 1.4f, IconCol, 0.4f);
        ModularGaugeComponents::AppendOrientedBar(OutBuffer, Cx + 4.0f, 106.0f - Dy, Cx, 106.0f + Dy, 1.4f, IconCol, 0.4f);
    };
    AppendScrollPill(HmiTouchCommand::MessengerScrollChatUp,   816.0f, true);
    AppendScrollPill(HmiTouchCommand::MessengerScrollChatDown, 846.0f, false);

    // Sub-header overlapping participant discs + (+) button
    GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 884.0f, 106.0f, 12.0f, Active.AvatarA, false, SurfaceBg);
    if (Active.GroupThread)
    {
        GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 904.0f, 106.0f, 12.0f, Active.AvatarB, false, SurfaceBg);
    }
    PanelBoxParameters AddParticipant {};
    AddParticipant.CenterX = 930.0f; AddParticipant.CenterY = 106.0f; AddParticipant.WidthPx = 24.0f; AddParticipant.HeightPx = 24.0f; AddParticipant.CornerRadiusPx = 12.0f;
    AddParticipant.PrimaryColor = ButtonFill; AddParticipant.SecondaryColor = ButtonFill;
    ModularGaugeComponents::AppendRoundedPanel(OutBuffer, AddParticipant);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 926.0f, 106.0f, 934.0f, 106.0f, 1.3f, MutedText, 0.4f);
    ModularGaugeComponents::AppendOrientedBar(OutBuffer, 930.0f, 102.0f, 930.0f, 110.0f, 1.3f, MutedText, 0.4f);

    //--------------------------------------------------------------------------------------------------------------------
    // SCROLLABLE MESSAGE STREAM (y = 132..594)
    //--------------------------------------------------------------------------------------------------------------------
    struct ChatBubbleEntry
    {
        bool                     Outgoing = false;
        std::vector<std::string> Lines {};
        std::string              Status {};
        float                    WidthPx = 380.0f;
    };

    std::vector<ChatBubbleEntry> Messages {};
    Messages.reserve(12u + Configuration.MessengerExtraMessages[SelIdx].size());
    Messages.push_back({ false, { "Morning! Just synced the cabin calendar for this afternoon." }, "11:42am", 422.0f });
    Messages.push_back({ true,  { "Awesome, thanks! Heading out of the studio right after lunch." }, "Seen 11:45am", 448.0f });
    Messages.push_back({ false, { "Also checked the weather radar - clear skies all evening." }, "", 416.0f });
    Messages.push_back({ false, { Active.IncomingTop }, "Seen 12:18pm", 386.0f });
    Messages.push_back({ true,  { "Good call. Battery is at 86% and route guidance is loaded." }, "Seen 12:34pm", 436.0f });
    Messages.push_back({ false, { Active.IncomingMid0, Active.IncomingMid1, Active.IncomingMid2 }, "Message seen 1:22pm", 498.0f });
    Messages.push_back({ true,  { "Grabbing espresso & fresh supplies on my way back now" }, "", 438.0f });
    Messages.push_back({ true,  { "All set for tonight, been getting the apartment ready all afternoon", "I'll buzz you right in, just let me know when you pull up outside" }, "Message seen 1:28pm", 504.0f });
    Messages.push_back({ false, { "Too many crates of vinyl records in the trunk right now,", "parked right beside the silver coupe in visitor bay four.", "Brought sparkling cider & pastries for the housewarming!" }, "Message seen 1:45pm", 464.0f });
    Messages.push_back({ true,  { "Awesome timing - freight elevator goes straight to floor six", "Door's unlocked, come right up as soon as you park!" }, "Message sent 1:46pm", 464.0f });

    for (const std::string& Extra : Configuration.MessengerExtraMessages[SelIdx])
    {
        const float W = std::clamp(static_cast<float>(Extra.size()) * 7.2f + 46.0f, 200.0f, 496.0f);
        Messages.push_back({ true, { Extra }, "Delivered just now", W });
    }

    constexpr float ChatViewTop    = 132.0f;
    constexpr float ChatViewBottom = 594.0f;
    constexpr float ChatViewHeight = ChatViewBottom - ChatViewTop;
    constexpr float LineStridePx   = 17.5f;

    struct LaidOutMessage
    {
        const ChatBubbleEntry* Msg     = nullptr;
        float                  TopY    = 0.0f;
        float                  Height  = 0.0f;
        float                  StatusY = 0.0f;
    };

    std::vector<LaidOutMessage> Layout {};
    Layout.reserve(Messages.size());
    float CursorY = 12.0f;
    for (const ChatBubbleEntry& M : Messages)
    {
        const float BubbleH = std::max(32.0f, static_cast<float>(M.Lines.size()) * LineStridePx + 14.0f);
        const float StatusY = !M.Status.empty() ? (CursorY + BubbleH + 11.0f) : 0.0f;
        Layout.push_back({ &M, CursorY, BubbleH, StatusY });
        CursorY += BubbleH + (!M.Status.empty() ? 28.0f : 8.0f);
    }
    const float TotalChatH   = CursorY + 12.0f;
    const float ChatMaxScroll = std::max(0.0f, TotalChatH - ChatViewHeight);
    LastMessengerChatMaxScrollPx_ = ChatMaxScroll;

    // MessengerChatScrollPx = distance scrolled UP from bottom (0 = pinned to newest messages)
    const float ChatScrollUp = std::clamp(Configuration.MessengerChatScrollPx, 0.0f, ChatMaxScroll);
    const float BaseOffsetY  = ChatViewTop - (ChatMaxScroll - ChatScrollUp);

    OutBuffer.PushClipRegion({ 290.0f, ChatViewTop, 962.0f, ChatViewBottom });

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

    const RgbaColor OutWhite { 0.99f, 0.995f, 1.0f, 1.0f };
    for (const LaidOutMessage& Item : Layout)
    {
        const float TopY = BaseOffsetY + Item.TopY;
        const float BotY = TopY + Item.Height;
        if (BotY + 24.0f < ChatViewTop || TopY - 12.0f > ChatViewBottom)
        {
            continue;
        }
        const ChatBubbleEntry& M = *Item.Msg;
        const float LeftX = M.Outgoing ? (910.0f - M.WidthPx) : 340.0f;
        AppendBubbleBox(LeftX, TopY + 0.5f * Item.Height, M.WidthPx, Item.Height, M.Outgoing ? ChatAccent : IncomingFill);

        const RgbaColor TextCol = M.Outgoing ? OutWhite : IncomingText;
        for (size_t Li = 0u; Li < M.Lines.size(); ++Li)
        {
            const float Ly = TopY + 16.0f + static_cast<float>(Li) * LineStridePx;
            ModularGaugeComponents::AppendCharacterRun(
                OutBuffer, Typeface, M.Lines[Li],
                LeftX + 16.0f, Ly, 9.4f, TextCol, TextHorizontalAlign::Left, 0.05f);
        }

        if (!M.Status.empty())
        {
            const float AvatarY = BotY - 11.0f;
            if (M.Outgoing)
            {
                GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 932.0f, AvatarY, 11.0f, 0u, false, SurfaceBg);
                ModularGaugeComponents::AppendCharacterRun(
                    OutBuffer, Typeface, M.Status, 908.0f, BaseOffsetY + Item.StatusY,
                    8.4f, SubtleText, TextHorizontalAlign::Right, 0.06f);
            }
            else
            {
                GraphicalInterfaceWidgets::AppendPortraitAvatarDisc(OutBuffer, 315.0f, AvatarY, 11.0f, Active.AvatarB, false, SurfaceBg);
                ModularGaugeComponents::AppendCharacterRun(
                    OutBuffer, Typeface, M.Status, 340.0f, BaseOffsetY + Item.StatusY,
                    8.4f, SubtleText, TextHorizontalAlign::Left, 0.06f);
            }
        }
    }

    // Floating "Jump to latest v" pill when scrolled up into older history
    if (ChatScrollUp > 36.0f)
    {
        const bool HoverJump = (Configuration.HoveredCommand == HmiTouchCommand::MessengerScrollChatToBottom);
        GraphicalInterfaceWidgets::RegisterInteractiveZone(
            &HitRegions_, HmiTouchCommand::MessengerScrollChatToBottom, 625.0f, 574.0f, 136.0f, 28.0f);
        PanelBoxParameters JumpPill {};
        JumpPill.CenterX           = 625.0f;
        JumpPill.CenterY           = 574.0f;
        JumpPill.WidthPx           = 132.0f;
        JumpPill.HeightPx          = 26.0f;
        JumpPill.CornerRadiusPx    = 13.0f;
        JumpPill.BorderThicknessPx = 1.0f;
        JumpPill.PrimaryColor      = HoverJump ? ChatAccent : RgbaColor{ 0.12f, 0.13f, 0.16f, 0.94f };
        JumpPill.SecondaryColor    = { ChatAccent.Red, ChatAccent.Green, ChatAccent.Blue, 0.65f };
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, JumpPill);
        ModularGaugeComponents::AppendCharacterRun(
            OutBuffer, Typeface, "Jump to latest  v", 625.0f, 574.0f,
            8.8f, { 0.98f, 0.99f, 1.0f, 0.98f }, TextHorizontalAlign::Center, 0.08f);
    }

    OutBuffer.PopClipRegion();

    // Slim interactive chat scrollbar (x = 955)
    if (ChatMaxScroll > 1.0f)
    {
        constexpr float TrackTop  = ChatViewTop + 8.0f;
        constexpr float TrackH    = ChatViewHeight - 16.0f;
        const float     ThumbH    = std::max(44.0f, TrackH * (ChatViewHeight / TotalChatH));
        const float     TopFrac   = (ChatMaxScroll - ChatScrollUp) / ChatMaxScroll; // 0 = oldest top, 1 = newest bottom
        const float     ThumbCy   = TrackTop + 0.5f * ThumbH + TopFrac * (TrackH - ThumbH);
        const bool      HoverBar  = (Configuration.HoveredCommand == HmiTouchCommand::MessengerChatScrollbarScrub);

        GraphicalInterfaceWidgets::RegisterInteractiveZone(
            &HitRegions_, HmiTouchCommand::MessengerChatScrollbarScrub, 954.0f, TrackTop + 0.5f * TrackH, 18.0f, TrackH);
        PanelBoxParameters Track {};
        Track.CenterX = 955.0f; Track.CenterY = TrackTop + 0.5f * TrackH; Track.WidthPx = 3.5f; Track.HeightPx = TrackH; Track.CornerRadiusPx = 1.75f;
        Track.PrimaryColor = HairlineTint; Track.SecondaryColor = HairlineTint;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Track);

        PanelBoxParameters Thumb {};
        Thumb.CenterX = 955.0f; Thumb.CenterY = ThumbCy; Thumb.WidthPx = HoverBar ? 5.5f : 4.0f; Thumb.HeightPx = ThumbH; Thumb.CornerRadiusPx = 2.75f;
        Thumb.PrimaryColor = HoverBar ? ChatAccent : MutedText; Thumb.SecondaryColor = Thumb.PrimaryColor;
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Thumb);
    }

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
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);

    //================================================================================================================
    // FLAGSHIP CHASSIS, DRIVETRAIN, WHEELS & SENSORS APPLICATION (Ref 0bab2767 + Refs 1, 2, 3, 4, 5)
    //================================================================================================================
    static constexpr GraphicalInterfaceWidgets::PillTabEntry kTabs[5] = {
        { "Chassis & Drivetrain", HmiTouchCommand::SelectPageDynamics,     148.0f },
        { "Suspension",           HmiTouchCommand::LaunchCarCustomizerApp,  98.0f },
        { "Sensors",              HmiTouchCommand::SelectPageCamera,        84.0f },
        { "Climate",              HmiTouchCommand::SelectPageClimate,       82.0f },
        { "Home",                 HmiTouchCommand::OpenAndroidHomeScreen,   72.0f },
    };
    GraphicalInterfaceWidgets::AppendPillNavigationTabs(
        OutBuffer, &HitRegions_, Typeface, 24.0f, 58.0f, kTabs, 5u, 0u, Configuration.HoveredCommand);

    static constexpr const char* kModeNames[4] = { "Comfort", "Sport", "Track", "Drift" };
    static constexpr HmiTouchCommand kModeCmds[4] = {
        HmiTouchCommand::SelectDriveComfort,
        HmiTouchCommand::SelectDriveSport,
        HmiTouchCommand::SelectDriveTrack,
        HmiTouchCommand::SelectDriveDrift,
    };
    const size_t ModeIdx = static_cast<size_t>(Configuration.DriveProfile) % 4u;
    char HeaderStatus[64] {};
    std::snprintf(
        HeaderStatus, sizeof(HeaderStatus), "%s Profile  |  %s",
        kModeNames[ModeIdx], Configuration.StabilityEscEnabled ? "ESC Active" : "ESC Off");
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, HeaderStatus, 1256.0f, 58.0f, 10.0f,
        { 0.56f, 0.58f, 0.64f, 0.90f }, TextHorizontalAlign::Right, 0.04f);

    // LEFT BENTO STACK (0bab2767 — compact 304px rail so Center 3D Wireframe Chassis expands to 592px!)
    for (size_t m = 0u; m < 4u; ++m)
    {
        GraphicalInterfaceWidgets::AppendFilterChip(
            OutBuffer, &HitRegions_, Typeface, kModeCmds[m],
            60.0f + static_cast<float>(m) * 77.33f, 104.0f, 72.0f, 30.0f, kModeNames[m],
            ModeIdx == m, Configuration.HoveredCommand == kModeCmds[m], Accent);
    }

    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::ToggleStabilityEsc, 97.0f, 178.0f, 146.0f, 96.0f);
    GraphicalInterfaceWidgets::AppendPrecisionKpiCard(
        OutBuffer, Typeface, 97.0f, 178.0f, 146.0f, 96.0f,
        Configuration.StabilityEscEnabled ? 0u : 1u,
        Configuration.StabilityEscEnabled ? "ESC Online" : "ESC Off",
        Configuration.StabilityEscEnabled ? "12" : "0", "ch", false);

    GraphicalInterfaceWidgets::RegisterInteractiveZone(&HitRegions_, HmiTouchCommand::ToggleAeroWing, 255.0f, 178.0f, 146.0f, 96.0f);
    char PowBuf[16] {};
    const int PowerKw = std::max(0, static_cast<int>(std::lround(Reading.EnginePowerKw)));
    std::snprintf(PowBuf, sizeof(PowBuf), "%d", PowerKw > 0 ? PowerKw : 428);
    GraphicalInterfaceWidgets::AppendPrecisionKpiCard(
        OutBuffer, Typeface, 255.0f, 178.0f, 146.0f, 96.0f,
        Configuration.ActiveAeroEnabled ? 0u : 2u,
        Configuration.ActiveAeroEnabled ? "Aero Active" : "Aero Stowed",
        PowBuf, "kW", true);

    const float EffVal = 78.3f + 4.2f * std::sin(static_cast<float>(Reading.ElapsedSeconds) * 0.35f);
    char EffMaj[12] {};
    char EffMin[12] {};
    std::snprintf(EffMaj, sizeof(EffMaj), "%d", static_cast<int>(EffVal));
    std::snprintf(EffMin, sizeof(EffMin), ".%d", static_cast<int>((EffVal - std::floor(EffVal)) * 10.0f));
    GraphicalInterfaceWidgets::AppendOperationalEfficiencyChart(
        OutBuffer, Typeface, 176.0f, 438.0f, 304.0f, 396.0f,
        "Powertrain Efficiency", EffMaj, EffMin, "%", "Target:", ">80%", Reading.ElapsedSeconds);

    // EXPANDED CENTER HERO STAGE — 592px Wide Real 3D Holographic Ghost Wireframe Chassis
    SurfaceContainerDescriptor StageCard {};
    StageCard.CenterX = 640.0f; StageCard.CenterY = 362.0f;
    StageCard.WidthPx = 592.0f; StageCard.HeightPx = 548.0f;
    StageCard.CornerRadiusPx = 22.0f;
    StageCard.PrimaryTint = { 0.048f, 0.050f, 0.055f, 0.98f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, StageCard);

    ModularGaugeComponents::AppendStudioMeshViewport(OutBuffer, 640.0f, 358.0f, 560.0f, 492.0f, 14.0f, true, 0.0f);

    // Docked frame-edge captions ONLY (turntable reticle, torque & traction arcs live physically on the 3D floor!)
    const int TorquePct = static_cast<int>(std::lround(std::clamp(Reading.EngineTorqueNm / 680.0f, 0.18f, 1.0f) * 100.0f));
    const int GripPct   = static_cast<int>(std::lround(std::clamp(0.84f - std::fabs(Reading.SteeringNormalized) * 0.25f, 0.25f, 1.0f) * 100.0f));
    char TorqueLbl[24] {};
    char GripLbl[24] {};
    std::snprintf(TorqueLbl, sizeof(TorqueLbl), "TORQUE %d%%", TorquePct);
    std::snprintf(GripLbl, sizeof(GripLbl), "TRACTION %d%%", GripPct);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface,
        "3D HOLOGRAPHIC GHOST WIREFRAME CHASSIS",
        640.0f, 108.0f, 9.4f, { 0.28f, 0.88f, 0.96f, 0.92f }, TextHorizontalAlign::Center, 0.14f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, TorqueLbl,
        368.0f, 616.0f, 9.2f, { 0.34f, 0.86f, 0.96f, 0.92f }, TextHorizontalAlign::Left, 0.08f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Drag to orbit 3D floor",
        640.0f, 616.0f, 8.8f, { 0.48f, 0.50f, 0.56f, 0.86f }, TextHorizontalAlign::Center, 0.04f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, GripLbl,
        912.0f, 616.0f, 9.2f, { 0.96f, 0.62f, 0.22f, 0.92f }, TextHorizontalAlign::Right, 0.08f);

    // RIGHT TELEMETRY COLUMN — Car-Free Per-Wheel Thermal & TPMS Grid + Vehicle-Free Roll & Pitch Dials
    GraphicalInterfaceWidgets::AppendWheelThermalGrid(
        OutBuffer, Typeface, 1104.0f, 266.0f, 304.0f, 356.0f,
        "Tyre Thermal & TPMS", "AWD 42:58", Reading);

    SurfaceContainerDescriptor AttCard {};
    AttCard.CenterX = 1104.0f; AttCard.CenterY = 548.0f;
    AttCard.WidthPx = 304.0f;  AttCard.HeightPx = 176.0f;
    AttCard.CornerRadiusPx = 22.0f;
    AttCard.PrimaryTint = { 0.070f, 0.073f, 0.080f, 0.98f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, AttCard);

    const float LiveRoll  = Reading.SteeringNormalized * 0.16f + 0.04f * std::sin(static_cast<float>(Reading.ElapsedSeconds) * 0.8f);
    const float LivePitch = 0.03f * std::cos(static_cast<float>(Reading.ElapsedSeconds) * 0.6f);
    GraphicalInterfaceWidgets::AppendVehicleAttitudeInclinometer(OutBuffer, Typeface, 1030.0f, 548.0f, 60.0f, LiveRoll, false);
    GraphicalInterfaceWidgets::AppendVehicleAttitudeInclinometer(OutBuffer, Typeface, 1178.0f, 548.0f, 60.0f, LivePitch, true);
}

void CenterConsoleHmiEncoder::EncodeCabinClimatePage(
    InstrumentPrimitiveBuffer&         OutBuffer,
    const ProceduralTypefaceSheet&     Typeface,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Configuration)
{
    (void)Reading;
    const RgbaColor Accent = GraphicalInterfaceWidgets::QueryAmbientAccentTint(Configuration.CabinAmbientColorIndex);

    static constexpr GraphicalInterfaceWidgets::PillTabEntry kTabs[5] = {
        { "Cabin Climate",        HmiTouchCommand::SelectPageClimate,      122.0f },
        { "Chassis & Drivetrain", HmiTouchCommand::SelectPageDynamics,     148.0f },
        { "Suspension",           HmiTouchCommand::LaunchCarCustomizerApp,  98.0f },
        { "Sensors",              HmiTouchCommand::SelectPageCamera,        84.0f },
        { "Home",                 HmiTouchCommand::OpenAndroidHomeScreen,   72.0f },
    };
    GraphicalInterfaceWidgets::AppendPillNavigationTabs(
        OutBuffer, &HitRegions_, Typeface, 24.0f, 58.0f, kTabs, 5u, 0u, Configuration.HoveredCommand);

    const float AvgTemp = 0.5f * (Configuration.DriverTempCelsius + Configuration.PassengerTempCelsius);
    char StatusBuf[64] {};
    std::snprintf(StatusBuf, sizeof(StatusBuf), "4-Zone Thermal Map  |  Cabin Avg %.1f C  |  HEPA Active", AvgTemp);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, StatusBuf, 1256.0f, 58.0f, 9.8f,
        { 0.56f, 0.58f, 0.64f, 0.90f }, TextHorizontalAlign::Right, 0.04f);

    // EXPANDED Center Obsidian Stage: 688px Wide Top-Down 3D X-Ray Ghost Cabin Cutaway + Continuous 4-Zone Thermal Heatmap Overlay
    SurfaceContainerDescriptor MapCard {};
    MapCard.CenterX = 640.0f; MapCard.CenterY = 304.0f;
    MapCard.WidthPx = 688.0f; MapCard.HeightPx = 432.0f;
    MapCard.CornerRadiusPx = 22.0f;
    MapCard.PrimaryTint = { 0.052f, 0.054f, 0.060f, 0.98f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, MapCard);

    ModularGaugeComponents::AppendStudioMeshViewport(
        OutBuffer, 640.0f, 294.0f, 656.0f, 396.0f, 16.0f, true, 0.0f);

    // Docked frame-edge captions & thermal legend ONLY (4-zone heatmap lives physically on the 3D cabin floor!)
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "3D CABIN THERMAL FIELD", 316.0f, 108.0f, 9.0f,
        { 0.28f, 0.88f, 0.96f, 0.90f }, TextHorizontalAlign::Left, 0.12f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Drag to orbit 3D cabin", 964.0f, 108.0f, 8.6f,
        { 0.50f, 0.54f, 0.62f, 0.86f }, TextHorizontalAlign::Right, 0.04f);

    const float RearLT = 0.65f * Configuration.DriverTempCelsius + 0.35f * AvgTemp;
    const float RearRT = 0.65f * Configuration.PassengerTempCelsius + 0.35f * AvgTemp;
    char ZoneLine[96] {};
    std::snprintf(
        ZoneLine, sizeof(ZoneLine),
        "FL %.1f C (H%u)   |   FR %.1f C (H%u)   |   RL %.1f C   |   RR %.1f C",
        Configuration.DriverTempCelsius, Configuration.LeftSeatHeatLevel,
        Configuration.PassengerTempCelsius, Configuration.RightSeatHeatLevel,
        RearLT, RearRT);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, ZoneLine, 640.0f, 476.0f, 9.0f,
        { 0.88f, 0.91f, 0.95f, 0.94f }, TextHorizontalAlign::Center, 0.04f);

    // Docked continuous thermal scale bar at bottom edge of card (y = 502)
    static constexpr RgbaColor kScaleCols[6] = {
        { 0.08f, 0.72f, 0.98f, 0.92f },
        { 0.12f, 0.80f, 0.82f, 0.92f },
        { 0.14f, 0.86f, 0.60f, 0.92f },
        { 0.62f, 0.80f, 0.30f, 0.92f },
        { 0.96f, 0.60f, 0.16f, 0.92f },
        { 0.98f, 0.34f, 0.14f, 0.92f },
    };
    for (int Si = 0; Si < 6; ++Si)
    {
        PanelBoxParameters Seg {};
        Seg.CenterX = 490.0f + static_cast<float>(Si) * 60.0f;
        Seg.CenterY = 502.0f;
        Seg.WidthPx = 56.0f;
        Seg.HeightPx = 4.5f;
        Seg.CornerRadiusPx = 2.0f;
        Seg.PrimaryColor = kScaleCols[Si];
        Seg.SecondaryColor = kScaleCols[Si];
        ModularGaugeComponents::AppendRoundedPanel(OutBuffer, Seg);
    }
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "16 C COOL",     462.0f, 492.0f, 7.6f, { 0.38f, 0.78f, 0.96f, 0.90f }, TextHorizontalAlign::Left,   0.06f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "22 C BALANCED", 640.0f, 492.0f, 7.6f, { 0.36f, 0.86f, 0.68f, 0.90f }, TextHorizontalAlign::Center, 0.06f);
    ModularGaugeComponents::AppendCharacterRun(OutBuffer, Typeface, "28 C WARM",     818.0f, 492.0f, 7.6f, { 0.98f, 0.46f, 0.24f, 0.90f }, TextHorizontalAlign::Right,  0.06f);

    // Left Driver Climate Medallion Card (streamlined 256px)
    SurfaceContainerDescriptor DrvCard {};
    DrvCard.CenterX = 152.0f; DrvCard.CenterY = 304.0f;
    DrvCard.WidthPx = 256.0f; DrvCard.HeightPx = 432.0f;
    DrvCard.CornerRadiusPx = 22.0f;
    DrvCard.PrimaryTint = { 0.068f, 0.071f, 0.078f, 0.98f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, DrvCard);

    GraphicalInterfaceWidgets::AppendSeatClimateMedallion(
        OutBuffer, &HitRegions_, Typeface, 152.0f, 286.0f, 86.0f,
        Configuration.DriverTempCelsius, Configuration.LeftSeatHeatLevel, Configuration.CabinFanLevel,
        HmiTouchCommand::DriverTempDown, HmiTouchCommand::DriverTempUp, HmiTouchCommand::ToggleSeatHeatLeft,
        Configuration.HoveredCommand == HmiTouchCommand::DriverTempDown,
        Configuration.HoveredCommand == HmiTouchCommand::DriverTempUp,
        Accent);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Driver Thermal Zone", 152.0f, 430.0f, 10.6f, { 0.88f, 0.90f, 0.94f, 0.94f }, TextHorizontalAlign::Center, 0.04f);

    // Right Passenger Climate Medallion Card (streamlined 256px)
    SurfaceContainerDescriptor PasCard = DrvCard;
    PasCard.CenterX = 1128.0f;
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, PasCard);

    GraphicalInterfaceWidgets::AppendSeatClimateMedallion(
        OutBuffer, &HitRegions_, Typeface, 1128.0f, 286.0f, 86.0f,
        Configuration.PassengerTempCelsius, Configuration.RightSeatHeatLevel, Configuration.CabinFanLevel,
        HmiTouchCommand::PassengerTempDown, HmiTouchCommand::PassengerTempUp, HmiTouchCommand::ToggleSeatHeatRight,
        Configuration.HoveredCommand == HmiTouchCommand::PassengerTempDown,
        Configuration.HoveredCommand == HmiTouchCommand::PassengerTempUp,
        Accent);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Passenger Thermal Zone", 1128.0f, 430.0f, 10.6f, { 0.88f, 0.90f, 0.94f, 0.94f }, TextHorizontalAlign::Center, 0.04f);

    AppendRowSettingContainer(
        OutBuffer, Typeface, 640.0f, 584.0f, 1232.0f, 100.0f,
        "HEPA Bioweapon Filtration & Thermal Controls", "Adjust zone setpoints or toggle seat bolster heating to update live thermal heatmap");

    CommandCapsuleDescriptor HeatL {};
    HeatL.CenterX        = 790.0f;
    HeatL.CenterY        = 584.0f;
    HeatL.WidthPx        = 142.0f;
    HeatL.HeightPx       = 36.0f;
    HeatL.LabelText      = "Driver Heat";
    HeatL.SelectedActive = (Configuration.LeftSeatHeatLevel > 0u);
    HeatL.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::ToggleSeatHeatLeft);
    HeatL.AccentTint     = Accent;
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleSeatHeatLeft, HeatL);

    CommandCapsuleDescriptor HeatR = HeatL;
    HeatR.CenterX        = 948.0f;
    HeatR.LabelText      = "Pass Heat";
    HeatR.SelectedActive = (Configuration.RightSeatHeatLevel > 0u);
    HeatR.HoveredFocus   = (Configuration.HoveredCommand == HmiTouchCommand::ToggleSeatHeatRight);
    GraphicalInterfaceWidgets::AppendCommandCapsule(OutBuffer, &HitRegions_, Typeface, HmiTouchCommand::ToggleSeatHeatRight, HeatR);

    CommandCapsuleDescriptor FanStep = HeatL;
    FanStep.CenterX       = 1124.0f;
    FanStep.WidthPx       = 156.0f;
    FanStep.LabelText     = "Step Blower";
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
    static constexpr GraphicalInterfaceWidgets::PillTabEntry kTabs[5] = {
        { "Sensors & Radar",      HmiTouchCommand::SelectPageCamera,       132.0f },
        { "Chassis & Drivetrain", HmiTouchCommand::SelectPageDynamics,     148.0f },
        { "Suspension",           HmiTouchCommand::LaunchCarCustomizerApp,  98.0f },
        { "Climate",              HmiTouchCommand::SelectPageClimate,       82.0f },
        { "Home",                 HmiTouchCommand::OpenAndroidHomeScreen,   72.0f },
    };
    GraphicalInterfaceWidgets::AppendPillNavigationTabs(
        OutBuffer, &HitRegions_, Typeface, 24.0f, 58.0f, kTabs, 5u, 0u, Configuration.HoveredCommand);

    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "12 Ultrasonic Channels  |  360 Top-Down 3D Sensor Range", 1256.0f, 58.0f, 9.8f,
        { 0.56f, 0.58f, 0.64f, 0.90f }, TextHorizontalAlign::Right, 0.04f);

    // UNIFIED EXPANSIVE TOP-DOWN 3D SENSOR RANGE HERO STAGE (932 x 548 px — real 3D wireframe ControlVehicle + 3D sensor cones + HUD rings)
    SurfaceContainerDescriptor SensorStage {};
    SensorStage.CenterX = 490.0f; SensorStage.CenterY = 362.0f;
    SensorStage.WidthPx = 932.0f; SensorStage.HeightPx = 548.0f;
    SensorStage.CornerRadiusPx = 22.0f;
    SensorStage.PrimaryTint = { 0.044f, 0.048f, 0.056f, 0.98f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, SensorStage);

    ModularGaugeComponents::AppendStudioMeshViewport(OutBuffer, 490.0f, 362.0f, 900.0f, 536.0f, 16.0f, true, 0.0f);

    const float SteerDeg = Reading.SteeringNormalized * 32.0f + 18.0f * std::cos(static_cast<float>(Reading.ElapsedSeconds) * 0.4f);
    const float ObsDist  = 25.0f + 18.0f * (0.5f + 0.5f * std::sin(static_cast<float>(Reading.ElapsedSeconds) * 0.9f));

    // Docked frame-edge telemetry captions ONLY (rings, cones, steering arc & compass live physically on the 3D floor!)
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "3D FLOOR ULTRASONIC & LIDAR STAGE", 48.0f, 114.0f, 9.2f,
        { 0.28f, 0.88f, 0.96f, 0.92f }, TextHorizontalAlign::Left, 0.12f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Forward LiDAR  |  Front-Left Alert  |  Rear Arc", 48.0f, 132.0f, 8.6f,
        { 0.56f, 0.60f, 0.68f, 0.88f }, TextHorizontalAlign::Left, 0.04f);

    char SteerHud[48] {};
    std::snprintf(SteerHud, sizeof(SteerHud), "Steer %+d deg  |  117 deg SE", static_cast<int>(std::lround(SteerDeg)));
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, SteerHud, 932.0f, 114.0f, 9.6f,
        { 0.94f, 0.95f, 0.98f, 0.94f }, TextHorizontalAlign::Right, 0.04f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, "Rings: 25 / 50 / 75 / 100 cm  |  Drag to orbit 3D floor", 48.0f, 616.0f, 8.6f,
        { 0.50f, 0.54f, 0.62f, 0.88f }, TextHorizontalAlign::Left, 0.04f);

    // SLIM RIGHT TELEMETRY RAIL (284px): Vehicle-Free Roll & Pitch Inclinometers + Proximity Clearance KPI
    SurfaceContainerDescriptor RollCard {};
    RollCard.CenterX = 1114.0f; RollCard.CenterY = 190.0f;
    RollCard.WidthPx = 284.0f;  RollCard.HeightPx = 204.0f;
    RollCard.CornerRadiusPx = 22.0f;
    RollCard.PrimaryTint = { 0.068f, 0.071f, 0.078f, 0.98f };
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, RollCard);
    const float LiveRoll  = Reading.SteeringNormalized * 0.22f + 0.05f * std::sin(static_cast<float>(Reading.ElapsedSeconds) * 0.7f);
    const float LivePitch = 0.06f * std::cos(static_cast<float>(Reading.ElapsedSeconds) * 0.55f);
    GraphicalInterfaceWidgets::AppendVehicleAttitudeInclinometer(OutBuffer, Typeface, 1114.0f, 190.0f, 74.0f, LiveRoll, false);

    SurfaceContainerDescriptor PitchCard = RollCard;
    PitchCard.CenterY = 410.0f;
    GraphicalInterfaceWidgets::AppendSurfaceContainer(OutBuffer, PitchCard);
    GraphicalInterfaceWidgets::AppendVehicleAttitudeInclinometer(OutBuffer, Typeface, 1114.0f, 410.0f, 74.0f, LivePitch, true);

    char DistBuf[12] {};
    std::snprintf(DistBuf, sizeof(DistBuf), "%d", static_cast<int>(ObsDist + 0.5f));
    GraphicalInterfaceWidgets::AppendPrecisionKpiCard(
        OutBuffer, Typeface, 1114.0f, 582.0f, 284.0f, 108.0f,
        (ObsDist < 35.0f) ? 1u : 0u,
        (ObsDist < 35.0f) ? "Obstacle Alert" : "All Clear",
        DistBuf, "cm", false);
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
        OutBuffer, Typeface, kTracks[Trk], 436.0f, 372.0f, 12.6f, { 0.95f, 0.96f, 0.99f, 1.0f }, TextHorizontalAlign::Center, 0.1f);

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
        OutBuffer, Typeface, "FM HD Radio", 1058.0f, 184.0f, 11.2f, Accent, TextHorizontalAlign::Center, 0.1f);
    ModularGaugeComponents::AppendCharacterRun(
        OutBuffer, Typeface, FmBuf, 1058.0f, 246.0f, 28.0f, { 0.96f, 0.97f, 0.99f, 1.0f }, TextHorizontalAlign::Center, 0.15f);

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

bool CenterConsoleHmiEncoder::ApplyScrollDelta(
    float                        NormalizedU,
    float                        NormalizedV,
    float                        DeltaYPx,
    HmiInteractiveConfiguration& InOutConfiguration) const noexcept
{
    if (InOutConfiguration.ActivePage != HmiPageCategory::MessagingChatApp)
    {
        return false;
    }

    const float Px = NormalizedU * static_cast<float>(LastWidthPx_);
    const float Py = NormalizedV * static_cast<float>(LastHeightPx_);
    InOutConfiguration.MessengerChatMaxScrollPx   = LastMessengerChatMaxScrollPx_;
    InOutConfiguration.MessengerThreadMaxScrollPx = LastMessengerThreadMaxScrollPx_;

    // Left conversation directory sidebar (x = 14..286, y = 132..588)
    if (Px >= 14.0f && Px <= 286.0f && Py >= 132.0f && Py <= 588.0f)
    {
        const float Prev = InOutConfiguration.MessengerThreadScrollPx;
        InOutConfiguration.MessengerThreadScrollPx = std::clamp(
            Prev + DeltaYPx, 0.0f, LastMessengerThreadMaxScrollPx_);
        return std::abs(InOutConfiguration.MessengerThreadScrollPx - Prev) > 0.01f;
    }

    // Center conversation message stream (x = 286..964, y = 132..596)
    if (Px >= 286.0f && Px <= 964.0f && Py >= 132.0f && Py <= 596.0f)
    {
        const float Prev = InOutConfiguration.MessengerChatScrollPx;
        // Wheel down (+DeltaYPx) moves toward newer/bottom messages (reduces distance scrolled UP from bottom)
        InOutConfiguration.MessengerChatScrollPx = std::clamp(
            Prev - DeltaYPx, 0.0f, LastMessengerChatMaxScrollPx_);
        return std::abs(InOutConfiguration.MessengerChatScrollPx - Prev) > 0.01f;
    }
    return false;
}

void CenterConsoleHmiEncoder::ApplyTouchCommandAt(
    HmiTouchCommand              Command,
    float                        NormalizedV,
    HmiInteractiveConfiguration& InOutConfiguration) const noexcept
{
    InOutConfiguration.MessengerChatMaxScrollPx   = LastMessengerChatMaxScrollPx_;
    InOutConfiguration.MessengerThreadMaxScrollPx = LastMessengerThreadMaxScrollPx_;

    if (Command == HmiTouchCommand::MessengerChatScrollbarScrub)
    {
        const float Py = NormalizedV * static_cast<float>(LastHeightPx_);
        const float Frac = std::clamp((Py - 140.0f) / 446.0f, 0.0f, 1.0f);
        InOutConfiguration.MessengerChatScrollPx = (1.0f - Frac) * LastMessengerChatMaxScrollPx_;
        InOutConfiguration.TouchPulse01 = 1.0f;
        return;
    }
    if (Command == HmiTouchCommand::MessengerThreadScrollbarScrub)
    {
        const float Py = NormalizedV * static_cast<float>(LastHeightPx_);
        const float Frac = std::clamp((Py - 138.0f) / 444.0f, 0.0f, 1.0f);
        InOutConfiguration.MessengerThreadScrollPx = Frac * LastMessengerThreadMaxScrollPx_;
        InOutConfiguration.TouchPulse01 = 1.0f;
        return;
    }
    ApplyTouchCommand(Command, InOutConfiguration);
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
            InOutConfiguration.ActivePage          = HmiPageCategory::AppLauncherHome;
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
                else if (Slot == 1u) InOutConfiguration.ActivePage = HmiPageCategory::VehicleCustomizerApp;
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

        // Game Center (6-Game 3D & 2.5D Flagship Arcade Suite)
        case HmiTouchCommand::ArcadeSelectGameOutrun:
        case HmiTouchCommand::ArcadeSelectGameDrift:
        case HmiTouchCommand::ArcadeSelectGameSlalom:
        case HmiTouchCommand::ArcadeSelectGameLumina:
        case HmiTouchCommand::ArcadeSelectGameWarp:
        case HmiTouchCommand::ArcadeSelectGamePrism:
        {
            if (Command == HmiTouchCommand::ArcadeSelectGameOutrun)      InOutConfiguration.ArcadeSelectedGame = ArcadeGameSelection::HighwayOutrun;
            else if (Command == HmiTouchCommand::ArcadeSelectGameDrift)  InOutConfiguration.ArcadeSelectedGame = ArcadeGameSelection::TougeDriftArena;
            else if (Command == HmiTouchCommand::ArcadeSelectGameSlalom) InOutConfiguration.ArcadeSelectedGame = ArcadeGameSelection::ParktronicSlalom;
            else if (Command == HmiTouchCommand::ArcadeSelectGameLumina) InOutConfiguration.ArcadeSelectedGame = ArcadeGameSelection::LuminaSprints25D;
            else if (Command == HmiTouchCommand::ArcadeSelectGameWarp)   InOutConfiguration.ArcadeSelectedGame = ArcadeGameSelection::HyperWarpTube;
            else                                                         InOutConfiguration.ArcadeSelectedGame = ArcadeGameSelection::OrbitPrismBreaker;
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
            InOutConfiguration.ArcadeLuminaScrollX      = 2.2f;
            InOutConfiguration.ArcadeLuminaPlayerZ      = 1.4f;
            InOutConfiguration.ArcadeLuminaVelZ         = 0.0f;
            InOutConfiguration.ArcadeLuminaGrounded     = true;
            InOutConfiguration.ArcadeLuminaGliding      = false;
            InOutConfiguration.ArcadeLuminaDashSec      = 0.0f;
            InOutConfiguration.ArcadeLuminaChimeMask    = 0u;
            InOutConfiguration.ArcadeLuminaBeetleMask   = 0u;
            InOutConfiguration.ArcadeWarpAngleRad       = 0.0f;
            InOutConfiguration.ArcadeWarpVelRad         = 0.0f;
            InOutConfiguration.ArcadeWarpDepth          = 0.0f;
            InOutConfiguration.ArcadeWarpPhaseSec       = 0.0f;
            InOutConfiguration.ArcadeWarpRingZ          = { 14.0f, 26.0f, 38.0f, 50.0f };
            InOutConfiguration.ArcadePrismPaddleX       = 0.0f;
            InOutConfiguration.ArcadePrismBallX         = 0.0f;
            InOutConfiguration.ArcadePrismBallY         = -3.2f;
            InOutConfiguration.ArcadePrismBallVx        = 4.6f;
            InOutConfiguration.ArcadePrismBallVy        = 6.8f;
            InOutConfiguration.ArcadePrismBrickMask     = 0x00FFFFFFu;
            break;
        }
        case HmiTouchCommand::ArcadeSecondaryAction:
            if (!InOutConfiguration.ArcadeRoundOver)
            {
                if (InOutConfiguration.ArcadeSelectedGame == ArcadeGameSelection::LuminaSprints25D)
                {
                    InOutConfiguration.ArcadeLuminaDashSec = 0.42f;
                    InOutConfiguration.ArcadeLuminaVelZ    = std::max(InOutConfiguration.ArcadeLuminaVelZ, 2.2f);
                }
                else if (InOutConfiguration.ArcadeSelectedGame == ArcadeGameSelection::HyperWarpTube)
                {
                    InOutConfiguration.ArcadeWarpPhaseSec = 1.6f;
                }
                else
                {
                    InOutConfiguration.ArcadeBoostRemainingSec = 2.0f;
                }
            }
            break;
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
                if (InOutConfiguration.ArcadeSelectedGame == ArcadeGameSelection::LuminaSprints25D)
                {
                    if (InOutConfiguration.ArcadeLuminaGrounded)
                    {
                        InOutConfiguration.ArcadeLuminaVelZ     = 11.8f;
                        InOutConfiguration.ArcadeLuminaGrounded = false;
                        InOutConfiguration.ArcadeLuminaGliding  = false;
                    }
                    else
                    {
                        InOutConfiguration.ArcadeLuminaGliding = !InOutConfiguration.ArcadeLuminaGliding;
                    }
                }
                else
                {
                    InOutConfiguration.ArcadePlayerLane = static_cast<int8_t>(
                        static_cast<uint8_t>(Command) - static_cast<uint8_t>(HmiTouchCommand::ArcadeSelectLane0));
                }
            }
            break;
        case HmiTouchCommand::ArcadeTriggerBoost:
            if (!InOutConfiguration.ArcadeRoundOver)
            {
                if (InOutConfiguration.ArcadeSelectedGame == ArcadeGameSelection::LuminaSprints25D)
                {
                    if (InOutConfiguration.ArcadeLuminaGrounded)
                    {
                        InOutConfiguration.ArcadeLuminaVelZ     = 11.8f;
                        InOutConfiguration.ArcadeLuminaGrounded = false;
                        InOutConfiguration.ArcadeLuminaGliding  = false;
                    }
                    else
                    {
                        InOutConfiguration.ArcadeLuminaGliding = !InOutConfiguration.ArcadeLuminaGliding;
                    }
                }
                else if (InOutConfiguration.ArcadeSelectedGame == ArcadeGameSelection::HyperWarpTube)
                {
                    InOutConfiguration.ArcadeWarpPhaseSec = 1.6f;
                }
                else if (InOutConfiguration.ArcadeBoostRemainingSec <= 0.05f)
                {
                    InOutConfiguration.ArcadeBoostRemainingSec = 2.4f;
                }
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
            // Game 3: Lumina Sprints 2.5D reset
            InOutConfiguration.ArcadeLuminaScrollX      = 2.2f;
            InOutConfiguration.ArcadeLuminaPlayerZ      = 1.40f;
            InOutConfiguration.ArcadeLuminaVelZ         = 0.0f;
            InOutConfiguration.ArcadeLuminaSpeedX       = 6.4f;
            InOutConfiguration.ArcadeLuminaGrounded     = true;
            InOutConfiguration.ArcadeLuminaGliding      = false;
            InOutConfiguration.ArcadeLuminaDashSec      = 0.0f;
            InOutConfiguration.ArcadeLuminaChimeMask    = 0u;
            InOutConfiguration.ArcadeLuminaBeetleMask   = 0u;
            InOutConfiguration.ArcadeLuminaChimesTotal  = 0u;
            // Game 4: Hyper Warp Tube reset
            InOutConfiguration.ArcadeWarpAngleRad       = 0.0f;
            InOutConfiguration.ArcadeWarpDepth          = 0.0f;
            InOutConfiguration.ArcadeWarpPhaseSec       = 0.0f;
            InOutConfiguration.ArcadeWarpRingZ          = { 14.0f, 26.0f, 38.0f, 50.0f };
            InOutConfiguration.ArcadeWarpGapSector      = { 0u, 3u, 6u, 1u };
            // Game 5: Orbit Prism Breaker reset
            InOutConfiguration.ArcadePrismPaddleX       = 0.0f;
            InOutConfiguration.ArcadePrismBallX         = 0.0f;
            InOutConfiguration.ArcadePrismBallY         = -3.4f;
            InOutConfiguration.ArcadePrismBallVx        = 4.6f;
            InOutConfiguration.ArcadePrismBallVy        = 6.2f;
            InOutConfiguration.ArcadePrismBrickMask     = 0x00FFFFFFu;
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
            InOutConfiguration.MessengerSentMessageCount = static_cast<uint8_t>(
                InOutConfiguration.MessengerExtraMessages[InOutConfiguration.MessengerSelectedThread].size());
            InOutConfiguration.MessengerChatScrollPx = 0.0f;
            break;
        case HmiTouchCommand::MessengerSelectThread8:
        case HmiTouchCommand::MessengerSelectThread9:
        case HmiTouchCommand::MessengerSelectThread10:
        case HmiTouchCommand::MessengerSelectThread11:
            InOutConfiguration.MessengerSelectedThread = static_cast<uint8_t>(
                8u + (static_cast<uint8_t>(Command) - static_cast<uint8_t>(HmiTouchCommand::MessengerSelectThread8)));
            InOutConfiguration.MessengerSentMessageCount = static_cast<uint8_t>(
                InOutConfiguration.MessengerExtraMessages[InOutConfiguration.MessengerSelectedThread].size());
            InOutConfiguration.MessengerChatScrollPx = 0.0f;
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
        {
            static constexpr std::array<const char*, 6u> kQuickReplies {{
                "On my way now - pulling up to the front gate!",
                "Sounds awesome! Bringing espresso for the crew.",
                "Parked downstairs in bay 2 - heading up now!",
                "Telemetry synced - see everyone in five minutes.",
                "Just checked the ETA, traffic is totally clear.",
                "Save me a spot, grabbing my charger cable now."
            }};
            const size_t ThreadIdx = static_cast<size_t>(InOutConfiguration.MessengerSelectedThread) % InOutConfiguration.MessengerExtraMessages.size();
            const size_t PickIdx   = static_cast<size_t>(InOutConfiguration.MessengerSentMessageCount + InOutConfiguration.MessengerEmojiIndex) % kQuickReplies.size();
            InOutConfiguration.MessengerExtraMessages[ThreadIdx].emplace_back(kQuickReplies[PickIdx]);
            InOutConfiguration.MessengerSentMessageCount = static_cast<uint8_t>(InOutConfiguration.MessengerSentMessageCount + 1u);
            InOutConfiguration.MessengerChatScrollPx = 0.0f;
            break;
        }
        case HmiTouchCommand::MessengerScrollChatUp:
            InOutConfiguration.MessengerChatScrollPx = std::min(
                std::max(0.0f, InOutConfiguration.MessengerChatMaxScrollPx),
                InOutConfiguration.MessengerChatScrollPx + 128.0f);
            break;
        case HmiTouchCommand::MessengerScrollChatDown:
            InOutConfiguration.MessengerChatScrollPx = std::max(
                0.0f, InOutConfiguration.MessengerChatScrollPx - 128.0f);
            break;
        case HmiTouchCommand::MessengerScrollChatToBottom:
            InOutConfiguration.MessengerChatScrollPx = 0.0f;
            break;
        case HmiTouchCommand::MessengerScrollThreadsUp:
            InOutConfiguration.MessengerThreadScrollPx = std::max(
                0.0f, InOutConfiguration.MessengerThreadScrollPx - 104.0f);
            break;
        case HmiTouchCommand::MessengerScrollThreadsDown:
            InOutConfiguration.MessengerThreadScrollPx = std::min(
                std::max(0.0f, InOutConfiguration.MessengerThreadMaxScrollPx),
                InOutConfiguration.MessengerThreadScrollPx + 104.0f);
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

        case HmiTouchCommand::None:
        default:
            break;
    }

    if (Command != HmiTouchCommand::None)
    {
        InOutConfiguration.TouchPulse01 = 1.0f;
    }
}

std::span<const uint8_t> CenterConsoleHmiEncoder::InspectWaveformTexelsRgba8() const noexcept
{
    return WaveformTexelsRgba8_;
}

} // namespace Frontier::Components::Instrumentation
