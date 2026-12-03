/*============================================================================================================================================
                                                      INSPECTORINSTANCEREGISTER.CPP
============================================================================================================================================*/
// 🧩 Implementation of per-entry multi-instance parameter register & generic multi-source scene combination

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"

#include "Engine/GeometricRaster/Atmosphere/CelestialEphemerisSolver.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <vector>

namespace Frontier
{

namespace
{
} // namespace

void InspectorInstanceRegister::Clear() noexcept
{
    Atmospheres.clear();
    Suns.clear();
    Clouds.clear();
    LocalClouds.clear();
    Moons.clear();
    Starfields.clear();
    Winds.clear();
    HeightFogs.clear();
    AtmosphericFogs.clear();
    LocalFogs.clear();
    GodRays.clear();
    Precipitations.clear();
    Rainbows.clear();
    Cameras.clear();
    CameraSettingsEntries.clear();
    LensFlares.clear();
    MotionBlurs.clear();
    Exposures.clear();
    HeatShimmers.clear();
    Glitches.clear();
    ChromaticAberrations.clear();
    FilmGrains.clear();
    LensDistortions.clear();
    ScanlinesEntries.clear();
    Sharpens.clear();
    PointLights.clear();
    SpotLights.clear();
    IesLights.clear();
    AreaLights.clear();
    TubeLights.clear();
    LedLights.clear();
    LedStrips.clear();
    EnvironmentLights.clear();
    PostProcesses.clear();
    AnalyticPrimitives.clear();
    NativeGeometries.clear();
    ImportedGeometries.clear();
    ProceduralGeometries.clear();

    EverObservedAtmo        = false;
    EverObservedSun         = false;
    EverObservedClouds      = false;
    EverObservedLocalClouds = false;
    EverObservedMoons       = false;
    EverObservedStars       = false;
    EverObservedWind        = false;
    EverObservedPointLights = false;
    EverObservedAreaLights  = false;
}

void InspectorInstanceRegister::EraseEntry(OutlinerSlotToken Token) noexcept
{
    const uint64_t Key = Token.Identifier;
    Atmospheres.erase(Key);
    Suns.erase(Key);
    Clouds.erase(Key);
    LocalClouds.erase(Key);
    Moons.erase(Key);
    Starfields.erase(Key);
    Winds.erase(Key);
    HeightFogs.erase(Key);
    AtmosphericFogs.erase(Key);
    LocalFogs.erase(Key);
    GodRays.erase(Key);
    Precipitations.erase(Key);
    Rainbows.erase(Key);
    Cameras.erase(Key);
    CameraSettingsEntries.erase(Key);
    LensFlares.erase(Key);
    MotionBlurs.erase(Key);
    Exposures.erase(Key);
    HeatShimmers.erase(Key);
    Glitches.erase(Key);
    ChromaticAberrations.erase(Key);
    FilmGrains.erase(Key);
    LensDistortions.erase(Key);
    ScanlinesEntries.erase(Key);
    Sharpens.erase(Key);
    PointLights.erase(Key);
    SpotLights.erase(Key);
    IesLights.erase(Key);
    AreaLights.erase(Key);
    TubeLights.erase(Key);
    LedLights.erase(Key);
    LedStrips.erase(Key);
    EnvironmentLights.erase(Key);
    PostProcesses.erase(Key);
    AnalyticPrimitives.erase(Key);
    NativeGeometries.erase(Key);
    ImportedGeometries.erase(Key);
    ProceduralGeometries.erase(Key);
}

void InspectorInstanceRegister::CloneEntry(OutlinerSlotToken Source, OutlinerSlotToken Destination)
{
    if (!Source.Valid() || !Destination.Valid() || Source == Destination)
    {
        return;
    }
    const uint64_t Src = Source.Identifier;
    const uint64_t Dst = Destination.Identifier;
    const auto CloneIn = [&](auto& Map)
    {
        if (const auto It = Map.find(Src); It != Map.end())
        {
            Map[Dst] = It->second;
        }
    };
    CloneIn(Atmospheres);
    CloneIn(Suns);
    CloneIn(Clouds);
    CloneIn(LocalClouds);
    CloneIn(Moons);
    CloneIn(Starfields);
    CloneIn(Winds);
    CloneIn(HeightFogs);
    CloneIn(AtmosphericFogs);
    CloneIn(LocalFogs);
    CloneIn(GodRays);
    CloneIn(Precipitations);
    CloneIn(Rainbows);
    CloneIn(Cameras);
    CloneIn(CameraSettingsEntries);
    CloneIn(LensFlares);
    CloneIn(MotionBlurs);
    CloneIn(Exposures);
    CloneIn(HeatShimmers);
    CloneIn(Glitches);
    CloneIn(ChromaticAberrations);
    CloneIn(FilmGrains);
    CloneIn(LensDistortions);
    CloneIn(ScanlinesEntries);
    CloneIn(Sharpens);
    CloneIn(PointLights);
    CloneIn(SpotLights);
    CloneIn(IesLights);
    CloneIn(AreaLights);
    CloneIn(TubeLights);
    CloneIn(LedLights);
    CloneIn(LedStrips);
    CloneIn(EnvironmentLights);
    CloneIn(PostProcesses);
    CloneIn(AnalyticPrimitives);
    CloneIn(NativeGeometries);
    CloneIn(ImportedGeometries);
    CloneIn(ProceduralGeometries);
}

AtmosphereInstanceData& InspectorInstanceRegister::AccessAtmosphere(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = Atmospheres.try_emplace(Token.Identifier);
    if (Inserted)
    {
        It->second.Medium = Scene.Atmosphere.Medium;
        if (std::fabs(It->second.Medium.PlanetRadiusMeters - 6360000.0f) < 1.0f)
        {
            It->second.Medium.PlanetRadiusMeters = 6371000.0f;
        }
        if (std::fabs(It->second.Medium.GroundAlbedo.R - 0.045f) < 1.0e-3f &&
            std::fabs(It->second.Medium.GroundAlbedo.G - 0.088f) < 1.0e-3f &&
            std::fabs(It->second.Medium.GroundAlbedo.B - 0.165f) < 1.0e-3f)
        {
            // Project Zero default Ground Albedo #796E60 in linear RGB
            It->second.Medium.GroundAlbedo = { 0.1912f, 0.1559f, 0.1169f };
        }
    }
    return It->second;
}

SolarInstanceData& InspectorInstanceRegister::AccessSolar(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = Suns.try_emplace(Token.Identifier);
    if (Inserted) It->second.Solar = Scene.Atmosphere.Solar;
    return It->second;
}

CloudInstanceData& InspectorInstanceRegister::AccessCloud(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = Clouds.try_emplace(Token.Identifier);
    if (Inserted)
    {
        It->second.Clouds = Scene.Atmosphere.Clouds;
        if (std::fabs(It->second.Clouds.CloudFraction - 0.45f) < 1.0e-4f &&
            std::fabs(It->second.Clouds.ExtinctionMultiplier - 1.00f) < 1.0e-4f &&
            std::fabs(It->second.Clouds.CloudFloorMeters - 1500.0f) < 1.0f)
        {
            auto& C = It->second.Clouds;
            C.Category                 = GeometricRaster::CloudCategoryType::Stratus;
            C.CloudFraction            = 0.34f;
            C.ExtinctionMultiplier     = 2.40f;
            C.FeatureScaleMultiplier   = 0.35f;
            C.CloudFloorMeters         = 1400.0f;
            C.LayerThicknessMeters     = 1100.0f;
            C.DeckCeilingMeters        = 14000.0f;
            C.AnvilTopSpread           = 0.50f;
            C.ForwardScatterAnisotropy = 0.45f;
            C.WindSpeedMetersPerSecond = 8.0f;
            C.WindBearingDegrees       = 270.0f;
            C.WindShearPerKilometer    = 2.0f;
            C.WindVeerDegreesPerKm     = 0.0f;
            C.WindTurbulence           = 0.30f;
            C.CloudMarchSteps          = 64u;
            C.CloudRenderScale         = 0.50f;
            C.CloudShadow.ShadowCategory = GeometricRaster::CloudCategoryType::Stratus;
        }
    }
    return It->second;
}

LocalCloudInstanceData& InspectorInstanceRegister::AccessLocalCloud(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = LocalClouds.try_emplace(Token.Identifier);
    if (Inserted)
    {
        It->second.Volume = Scene.Atmosphere.LocalCloud;
        if (std::fabs(It->second.Volume.CloudFraction - 0.60f) < 1.0e-4f &&
            std::fabs(It->second.Volume.ExtinctionMultiplier - 1.20f) < 1.0e-4f)
        {
            auto& V = It->second.Volume;
            V.LocalEnabled             = false;
            V.Shape                    = GeometricRaster::AtmosphericVolumeShape::Box;
            V.PrismSides               = 6u;
            V.VolumeCenterMeters       = { -100.0f, 260.0f, 130.0f };
            V.HalfExtentMeters         = { 100.0f, 100.0f, 50.0f };
            V.YawDegrees               = 0.0f;
            V.EdgeSoftness             = 0.25f;
            V.ExtinctionMultiplier     = 2.50f;
            V.CloudFraction            = 0.80f;
            V.FeatureScaleMeters       = 40.0f;
            V.ForwardScatterAnisotropy = 0.45f;
            It->second.ShapeChoiceIndex = 0u;
        }
        else
        {
            It->second.ShapeChoiceIndex = (It->second.Volume.Shape == GeometricRaster::AtmosphericVolumeShape::Prism) ? 1u : 0u;
        }
    }
    return It->second;
}

LunarInstanceData& InspectorInstanceRegister::AccessLunar(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene, uint32_t SeedSlot)
{
    auto [It, Inserted] = Moons.try_emplace(Token.Identifier);
    if (Inserted)
    {
        for (uint32_t S = 0u; S < 6u; ++S)
        {
            auto Cfg = Scene.Atmosphere.Moons[S];
            Cfg.SurfacePreset = static_cast<GeometricRaster::LunarSurfacePreset>(S);
            if (std::fabs(Cfg.AtmosphereIntensity - 0.85f) < 1.0e-3f &&
                std::fabs(Cfg.AtmosphereThicknessScale - 0.22f) < 1.0e-3f)
            {
                // Project Zero Moon atmosphere defaults: Intensity 1x, Thickness scale 1x, Tint #9FC4FF
                Cfg.AtmosphereIntensity      = 1.0f;
                Cfg.AtmosphereThicknessScale = 1.0f;
                Cfg.AtmosphereTint           = { 0.3467f, 0.5520f, 1.0000f };
            }
            if (S == 0u) Cfg.Visible = true;
            It->second.Slots[S] = Cfg;
        }
        It->second.ActiveSlotIndex  = std::min<uint32_t>(SeedSlot, 5u);
        It->second.Moon             = It->second.Slots[It->second.ActiveSlotIndex];
        It->second.SlotsInitialized = true;
    }
    return It->second;
}

uint32_t InspectorInstanceRegister::PruneOrphanedEntries(const OutlinerPanel& Outliner) noexcept
{
    uint32_t Pruned = 0u;
    const auto PruneMap = [&](auto& Map) noexcept
    {
        for (auto It = Map.begin(); It != Map.end(); )
        {
            const OutlinerSlotToken Tok{ static_cast<uint32_t>(It->first) };
            if (Outliner.FindEntry(Tok) == nullptr)
            {
                It = Map.erase(It);
                ++Pruned;
            }
            else
            {
                ++It;
            }
        }
    };

    PruneMap(Atmospheres);
    PruneMap(Suns);
    PruneMap(Clouds);
    PruneMap(LocalClouds);
    PruneMap(Moons);
    PruneMap(Starfields);
    PruneMap(Winds);
    PruneMap(HeightFogs);
    PruneMap(AtmosphericFogs);
    PruneMap(LocalFogs);
    PruneMap(GodRays);
    PruneMap(Precipitations);
    PruneMap(Rainbows);
    PruneMap(Cameras);
    PruneMap(CameraSettingsEntries);
    PruneMap(LensFlares);
    PruneMap(MotionBlurs);
    PruneMap(Exposures);
    PruneMap(HeatShimmers);
    PruneMap(Glitches);
    PruneMap(ChromaticAberrations);
    PruneMap(FilmGrains);
    PruneMap(LensDistortions);
    PruneMap(ScanlinesEntries);
    PruneMap(Sharpens);
    PruneMap(PointLights);
    PruneMap(SpotLights);
    PruneMap(IesLights);
    PruneMap(AreaLights);
    PruneMap(TubeLights);
    PruneMap(LedLights);
    PruneMap(LedStrips);
    PruneMap(EnvironmentLights);
    PruneMap(PostProcesses);
    PruneMap(AnalyticPrimitives);
    PruneMap(NativeGeometries);
    PruneMap(ImportedGeometries);
    PruneMap(ProceduralGeometries);
    return Pruned;
}

uint32_t InspectorInstanceRegister::QueryTrackedEntryCount() const noexcept
{
    return static_cast<uint32_t>(
        Atmospheres.size() + Suns.size() + Clouds.size() + LocalClouds.size() + Moons.size() +
        Starfields.size() + Winds.size() + HeightFogs.size() + AtmosphericFogs.size() +
        LocalFogs.size() + GodRays.size() + Precipitations.size() + Rainbows.size() +
        Cameras.size() + CameraSettingsEntries.size() + LensFlares.size() + MotionBlurs.size() +
        Exposures.size() + HeatShimmers.size() + Glitches.size() + ChromaticAberrations.size() +
        FilmGrains.size() + LensDistortions.size() + ScanlinesEntries.size() + Sharpens.size() +
        PointLights.size() + SpotLights.size() + IesLights.size() +
        AreaLights.size() + TubeLights.size() + LedLights.size() + LedStrips.size() +
        EnvironmentLights.size() + PostProcesses.size() + AnalyticPrimitives.size() +
        NativeGeometries.size() + ImportedGeometries.size() + ProceduralGeometries.size());
}

StarfieldInstanceData& InspectorInstanceRegister::AccessStarfield(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = Starfields.try_emplace(Token.Identifier);
    if (Inserted)
    {
        It->second.Stars = Scene.Atmosphere.Stars;
        if (std::fabs(It->second.Stars.LimitingMagnitude - 5.5f) < 1.0e-3f &&
            std::fabs(It->second.Stars.ZodiacalRadianceScale - 1.0f) < 1.0e-3f &&
            std::fabs(It->second.Stars.CelestialRotationDegrees) < 1.0e-3f)
        {
            // Project Zero Stars baseline: Zodiacal light starts OFF until toggled
            It->second.Stars.ZodiacalLightEnabled = false;
        }
    }
    return It->second;
}

WindInstanceData& InspectorInstanceRegister::AccessWind(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = Winds.try_emplace(Token.Identifier);
    if (Inserted) It->second.Wind = Scene.Atmosphere.Wind;
    return It->second;
}

HeightFogInstanceData& InspectorInstanceRegister::AccessHeightFog(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = HeightFogs.try_emplace(Token.Identifier);
    if (Inserted)
    {
        It->second.HeightFog = Scene.Atmosphere.Fog.HeightFog;
        It->second.HeightFog.Enabled = true;
        if (It->second.HeightFog.Density < 1.0e-4f) It->second.HeightFog.Density = 0.020f;
        if (std::fabs(It->second.HeightFog.HeightColour.R - 0.84f) < 1.0e-3f &&
            std::fabs(It->second.HeightFog.HeightColour.G - 0.90f) < 1.0e-3f &&
            std::fabs(It->second.HeightFog.HeightColour.B - 0.96f) < 1.0e-3f)
        {
            // Project Zero Height Fog default Colour: #FFFFFF
            It->second.HeightFog.HeightColour = { 1.0f, 1.0f, 1.0f };
        }
    }
    return It->second;
}

AtmosphericFogInstanceData& InspectorInstanceRegister::AccessAtmosphericFog(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = AtmosphericFogs.try_emplace(Token.Identifier);
    if (Inserted)
    {
        It->second.AerialFog = Scene.Atmosphere.Fog.AerialFog;
        It->second.AerialFog.Enabled = true;
        if (It->second.AerialFog.DensityMultiplier < 0.05f) It->second.AerialFog.DensityMultiplier = 1.0f;
        if (std::fabs(It->second.AerialFog.MieBlend - 0.35f) < 1.0e-3f)
        {
            // Project Zero Atmospheric Fog default Mie Blend: 0.40 (40% aerosol)
            It->second.AerialFog.MieBlend = 0.40f;
        }
    }
    return It->second;
}

LocalFogInstanceData& InspectorInstanceRegister::AccessLocalFog(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = LocalFogs.try_emplace(Token.Identifier);
    if (Inserted)
    {
        if (!Scene.Atmosphere.Fog.LocalFogs.empty())
        {
            It->second.LocalFog = Scene.Atmosphere.Fog.LocalFogs.front();
        }
        else
        {
            // Project Zero Local Fog defaults: Box, Centre [0,0,0], Half Size [100,100,100], Density 1, Coverage 0.55, Scale 100 m, Anisotropy 0.6
            It->second.LocalFog.Shape              = GeometricRaster::AtmosphericVolumeShape::Box;
            It->second.LocalFog.VolumeCenterMeters = { 0.0f, 0.0f, 0.0f };
            It->second.LocalFog.HalfExtentMeters   = { 100.0f, 100.0f, 100.0f };
            It->second.LocalFog.Density            = 1.00f;
            It->second.LocalFog.Coverage           = 0.55f;
            It->second.LocalFog.FeatureScaleMeters = 100.0f;
            It->second.LocalFog.AnisotropyG        = 0.60f;
        }
        It->second.LocalFog.Enabled = true;
        if (It->second.LocalFog.Density < 1.0e-4f) It->second.LocalFog.Density = 0.065f;
        switch (It->second.LocalFog.Shape)
        {
            case GeometricRaster::AtmosphericVolumeShape::Box:       It->second.ShapeChoiceIndex = 0u; break;
            case GeometricRaster::AtmosphericVolumeShape::Sphere:    It->second.ShapeChoiceIndex = 1u; break;
            case GeometricRaster::AtmosphericVolumeShape::Ellipsoid: It->second.ShapeChoiceIndex = 2u; break;
            case GeometricRaster::AtmosphericVolumeShape::Diamond:   It->second.ShapeChoiceIndex = 3u; break;
            case GeometricRaster::AtmosphericVolumeShape::Cylinder:  It->second.ShapeChoiceIndex = 4u; break;
            case GeometricRaster::AtmosphericVolumeShape::Cone:      It->second.ShapeChoiceIndex = 5u; break;
            case GeometricRaster::AtmosphericVolumeShape::Prism:     It->second.ShapeChoiceIndex = 6u; break;
            default:                                                 It->second.ShapeChoiceIndex = 0u; break;
        }
    }
    return It->second;
}

GodRaysInstanceData& InspectorInstanceRegister::AccessGodRays(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = GodRays.try_emplace(Token.Identifier);
    if (Inserted)
    {
        It->second.GodRays = Scene.Atmosphere.Fog.GodRays;
        It->second.GodRays.Enabled = true;
        // Seed exact Project Zero GodRaysSheet defaults when untouched from VolumetricFogSequence defaults
        if (std::fabs(It->second.GodRays.Intensity - 0.85f) < 1.0e-3f &&
            std::fabs(It->second.GodRays.MaxDistanceMeters - 220.0f) < 1.0f)
        {
            It->second.GodRays.Intensity         = 1.00f;
            It->second.GodRays.AnisotropyG       = 0.76f;
            It->second.GodRays.Decay             = 0.95f;
            It->second.GodRays.Density           = 1.00f;
            It->second.GodRays.MaxDistanceMeters = 400.0f;
            It->second.GodRays.SampleSteps       = 24u;
            It->second.GodRays.ShaftTint         = { 1.0000f, 0.8796f, 0.6724f }; // #FFF1D6 sRGB
        }
    }
    return It->second;
}

PrecipitationInstanceData& InspectorInstanceRegister::AccessPrecipitation(OutlinerSlotToken Token)
{
    return Precipitations[Token.Identifier];
}

RainbowInstanceData& InspectorInstanceRegister::AccessRainbow(OutlinerSlotToken Token)
{
    return Rainbows[Token.Identifier];
}

CameraInstanceData& InspectorInstanceRegister::AccessCamera(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = Cameras.try_emplace(Token.Identifier);
    if (Inserted) It->second.LensFlare = Scene.Atmosphere.LensFlare;
    return It->second;
}

CameraSettingsData& InspectorInstanceRegister::AccessCameraSettings(OutlinerSlotToken Token)
{
    return CameraSettingsEntries[Token.Identifier];
}

LensFlareInstanceData& InspectorInstanceRegister::AccessLensFlare(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = LensFlares.try_emplace(Token.Identifier);
    if (Inserted)
    {
        It->second.Flare                       = Scene.Atmosphere.LensFlare;
        It->second.Flare.Enabled               = true;
        It->second.Flare.Style                 = GeometricRaster::LensFlareStyle::Anamorphic;
        It->second.Flare.FlareIntensity        = 1.00f;
        It->second.Flare.FlareSpread           = 1.00f;
        It->second.Flare.HaloIntensity         = 1.00f;
        It->second.Flare.GhostIntensity        = 1.00f;
        It->second.Flare.GhostSpacing          = 1.00f;
        It->second.Flare.GhostCount            = 6u;
        It->second.Flare.GhostSides            = 0u;
        It->second.Flare.StreakRotationDegrees = 0.0f;
    }
    return It->second;
}

MotionBlurInstanceData& InspectorInstanceRegister::AccessMotionBlur(OutlinerSlotToken Token)
{
    return MotionBlurs[Token.Identifier];
}

ExposureInstanceData& InspectorInstanceRegister::AccessExposure(OutlinerSlotToken Token)
{
    return Exposures[Token.Identifier];
}

const LensFlareInstanceData* InspectorInstanceRegister::FindLensFlare(OutlinerSlotToken Token) const noexcept
{
    const auto It = LensFlares.find(Token.Identifier);
    return (It != LensFlares.end()) ? &It->second : nullptr;
}

const MotionBlurInstanceData* InspectorInstanceRegister::FindMotionBlur(OutlinerSlotToken Token) const noexcept
{
    const auto It = MotionBlurs.find(Token.Identifier);
    return (It != MotionBlurs.end()) ? &It->second : nullptr;
}

const ExposureInstanceData* InspectorInstanceRegister::FindExposure(OutlinerSlotToken Token) const noexcept
{
    const auto It = Exposures.find(Token.Identifier);
    return (It != Exposures.end()) ? &It->second : nullptr;
}

const PostProcessInstanceData* InspectorInstanceRegister::FindPostProcess(OutlinerSlotToken Token) const noexcept
{
    const auto It = PostProcesses.find(Token.Identifier);
    return (It != PostProcesses.end()) ? &It->second : nullptr;
}

HeatShimmerInstanceData& InspectorInstanceRegister::AccessHeatShimmer(OutlinerSlotToken Token)
{
    return HeatShimmers[Token.Identifier];
}

GlitchInstanceData& InspectorInstanceRegister::AccessGlitch(OutlinerSlotToken Token)
{
    return Glitches[Token.Identifier];
}

ChromaticAberrationInstanceData& InspectorInstanceRegister::AccessChromaticAberration(OutlinerSlotToken Token)
{
    return ChromaticAberrations[Token.Identifier];
}

FilmGrainInstanceData& InspectorInstanceRegister::AccessFilmGrain(OutlinerSlotToken Token)
{
    return FilmGrains[Token.Identifier];
}

LensDistortionInstanceData& InspectorInstanceRegister::AccessLensDistortion(OutlinerSlotToken Token)
{
    return LensDistortions[Token.Identifier];
}

ScanlinesInstanceData& InspectorInstanceRegister::AccessScanlines(OutlinerSlotToken Token)
{
    return ScanlinesEntries[Token.Identifier];
}

SharpenInstanceData& InspectorInstanceRegister::AccessSharpen(OutlinerSlotToken Token)
{
    return Sharpens[Token.Identifier];
}

const HeatShimmerInstanceData* InspectorInstanceRegister::FindHeatShimmer(OutlinerSlotToken Token) const noexcept
{
    const auto It = HeatShimmers.find(Token.Identifier);
    return (It != HeatShimmers.end()) ? &It->second : nullptr;
}

const GlitchInstanceData* InspectorInstanceRegister::FindGlitch(OutlinerSlotToken Token) const noexcept
{
    const auto It = Glitches.find(Token.Identifier);
    return (It != Glitches.end()) ? &It->second : nullptr;
}

const ChromaticAberrationInstanceData* InspectorInstanceRegister::FindChromaticAberration(OutlinerSlotToken Token) const noexcept
{
    const auto It = ChromaticAberrations.find(Token.Identifier);
    return (It != ChromaticAberrations.end()) ? &It->second : nullptr;
}

const FilmGrainInstanceData* InspectorInstanceRegister::FindFilmGrain(OutlinerSlotToken Token) const noexcept
{
    const auto It = FilmGrains.find(Token.Identifier);
    return (It != FilmGrains.end()) ? &It->second : nullptr;
}

const LensDistortionInstanceData* InspectorInstanceRegister::FindLensDistortion(OutlinerSlotToken Token) const noexcept
{
    const auto It = LensDistortions.find(Token.Identifier);
    return (It != LensDistortions.end()) ? &It->second : nullptr;
}

const ScanlinesInstanceData* InspectorInstanceRegister::FindScanlines(OutlinerSlotToken Token) const noexcept
{
    const auto It = ScanlinesEntries.find(Token.Identifier);
    return (It != ScanlinesEntries.end()) ? &It->second : nullptr;
}

const SharpenInstanceData* InspectorInstanceRegister::FindSharpen(OutlinerSlotToken Token) const noexcept
{
    const auto It = Sharpens.find(Token.Identifier);
    return (It != Sharpens.end()) ? &It->second : nullptr;
}

namespace
{
[[nodiscard]] bool ContainsLower(std::string_view Haystack, std::string_view Needle) noexcept
{
    if (Needle.empty() || Haystack.size() < Needle.size()) return false;
    for (std::size_t I = 0u; I + Needle.size() <= Haystack.size(); ++I)
    {
        bool Match = true;
        for (std::size_t J = 0u; J < Needle.size(); ++J)
        {
            const unsigned char A = static_cast<unsigned char>(Haystack[I + J]);
            const unsigned char B = static_cast<unsigned char>(Needle[J]);
            if (std::tolower(A) != std::tolower(B)) { Match = false; break; }
        }
        if (Match) return true;
    }
    return false;
}

void SeedSurfaceFromScene(GeometrySurfaceBinding& Binding, const GeometricRaster::WorldSceneSpecification& Scene) noexcept
{
    if (Scene.MaterialRegister.QuerySlotCount() > 0u)
    {
        const uint16_t Slot = std::min<uint16_t>(Binding.MaterialSlotOrdinal, static_cast<uint16_t>(Scene.MaterialRegister.QuerySlotCount() - 1u));
        const auto& Authored = Scene.MaterialRegister.InspectAuthoredMaterial(Slot);
        Binding.AlbedoTint = Authored.Diffuse.BaseColor;
        Binding.Roughness  = Authored.Specular.Roughness;
        Binding.Metallic   = Authored.Specular.Metalness;
    }
}
} // namespace

PointLightData& InspectorInstanceRegister::AccessPointLight(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = PointLights.try_emplace(Token.Identifier);
    if (Inserted && !Scene.PointLights.empty())
    {
        It->second.RadiantTint       = Scene.PointLights.front().Color;
        It->second.IntensityCandela   = std::clamp(Scene.PointLights.front().Intensity * 12.0f, 1.0f, 60.0f);
        It->second.ReachMeters        = std::max(4.0f, Scene.PointLights.front().RangeMeters);
        It->second.SourceRadiusMeters = std::max(0.02f, Scene.PointLights.front().RadiusMeters);
    }
    return It->second;
}

SpotLightData& InspectorInstanceRegister::AccessSpotLight(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = SpotLights.try_emplace(Token.Identifier);
    if (Inserted && !Scene.PointLights.empty())
    {
        It->second.RadiantTint = Scene.PointLights.front().Color;
    }
    return It->second;
}

IesLightData& InspectorInstanceRegister::AccessIesLight(
    OutlinerSlotToken Token, const OutlinerRecordEntry& Entry)
{
    auto [It, Inserted] = IesLights.try_emplace(Token.Identifier);
    if (Inserted)
    {
        const std::string Combined = Entry.Title + " " + Entry.Subtitle + " " + Entry.DomainTag;
        if (ContainsLower(Combined, "wall"))        It->second.ProfilePresetIndex = 1u;
        else if (ContainsLower(Combined, "batwing"))It->second.ProfilePresetIndex = 2u;
        else if (ContainsLower(Combined, "ece"))    { It->second.ProfilePresetIndex = 3u; It->second.LuminousFlux = 1650.0f; It->second.KelvinTemperature = 4300.0f; It->second.FieldAngleDegrees = 58.0f; It->second.CutoffPitchDegrees = -1.0f; It->second.RangeMeters = 120.0f; }
        else if (ContainsLower(Combined, "sae"))    { It->second.ProfilePresetIndex = 4u; It->second.FieldAngleDegrees = 54.0f; It->second.RangeMeters = 110.0f; }
        else if (ContainsLower(Combined, "high"))   { It->second.ProfilePresetIndex = 5u; It->second.FieldAngleDegrees = 36.0f; It->second.RangeMeters = 180.0f; }
        else if (ContainsLower(Combined, "fog"))    { It->second.ProfilePresetIndex = 6u; It->second.FieldAngleDegrees = 82.0f; }
        else if (ContainsLower(Combined, "parking"))It->second.ProfilePresetIndex = 7u;
        else                                        It->second.ProfilePresetIndex = 0u;
    }
    return It->second;
}

AreaLightData& InspectorInstanceRegister::AccessAreaLight(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = AreaLights.try_emplace(Token.Identifier);
    if (Inserted && !Scene.AreaLights.empty())
    {
        const auto& First = Scene.AreaLights.front();
        It->second.WidthMeters      = std::clamp(First.HalfWidthMeters * 2.0f, 0.2f, 20.0f);
        It->second.HeightMeters     = std::clamp(First.HalfHeightMeters * 2.0f, 0.2f, 20.0f);
        It->second.TwoSidedRadiator = First.TwoSidedEmission;
    }
    return It->second;
}

TubeLightData& InspectorInstanceRegister::AccessTubeLight(OutlinerSlotToken Token)
{
    return TubeLights[Token.Identifier];
}

LedLightData& InspectorInstanceRegister::AccessLedLight(OutlinerSlotToken Token)
{
    return LedLights[Token.Identifier];
}

LedStripData& InspectorInstanceRegister::AccessLedStrip(OutlinerSlotToken Token)
{
    return LedStrips[Token.Identifier];
}

EnvironmentLightInstanceData& InspectorInstanceRegister::AccessEnvironmentLight(
    OutlinerSlotToken Token, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = EnvironmentLights.try_emplace(Token.Identifier);
    if (Inserted)
    {
        if (Scene.SkyRadiance.R > 0.01f || Scene.SkyRadiance.G > 0.01f || Scene.SkyRadiance.B > 0.01f)
        {
            It->second.SkyRadiance = { 0.3467f, 0.4564f, 0.6038f }; // Project Zero #9FB4CC default
        }
    }
    return It->second;
}

PostProcessInstanceData& InspectorInstanceRegister::AccessPostProcess(OutlinerSlotToken Token)
{
    return PostProcesses[Token.Identifier];
}

AnalyticPrimitiveData& InspectorInstanceRegister::AccessAnalyticPrimitive(
    OutlinerSlotToken Token, const OutlinerRecordEntry& Entry, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = AnalyticPrimitives.try_emplace(Token.Identifier);
    if (Inserted)
    {
        SeedSurfaceFromScene(It->second.Surface, Scene);
        const std::string Combined = Entry.DomainTag + " " + Entry.Title + " " + Entry.Subtitle;
        if (ContainsLower(Combined, "box") || ContainsLower(Combined, "cube"))          It->second.FormIndex = 1u;
        else if (ContainsLower(Combined, "cylinder"))                                    It->second.FormIndex = 2u;
        else if (ContainsLower(Combined, "cone"))                                        It->second.FormIndex = 3u;
        else if (ContainsLower(Combined, "torus"))                                       It->second.FormIndex = 4u;
        else if (ContainsLower(Combined, "capsule"))                                     It->second.FormIndex = 5u;
        else if (ContainsLower(Combined, "plane") || ContainsLower(Combined, "ground")) It->second.FormIndex = 6u;
        else                                                                             It->second.FormIndex = 0u;
    }
    return It->second;
}

NativeGeometryData& InspectorInstanceRegister::AccessNativeGeometry(
    OutlinerSlotToken Token, const OutlinerRecordEntry& Entry, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = NativeGeometries.try_emplace(Token.Identifier);
    if (Inserted)
    {
        SeedSurfaceFromScene(It->second.Surface, Scene);
        if (!Entry.Title.empty())
        {
            It->second.PackageReference = "EngineContent/Geometry/" + Entry.Title + ".GeometrySpace";
        }
        if (!Scene.ClusterInstances.empty())
        {
            It->second.ClusterCount = std::max<uint32_t>(16u, static_cast<uint32_t>(Scene.ClusterInstances.size()) * 24u);
        }
    }
    return It->second;
}

ImportedGeometryData& InspectorInstanceRegister::AccessImportedGeometry(
    OutlinerSlotToken Token, const OutlinerRecordEntry& Entry, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = ImportedGeometries.try_emplace(Token.Identifier);
    if (Inserted)
    {
        SeedSurfaceFromScene(It->second.Surface, Scene);
        const auto WithExt = [&](std::string_view Ext) -> std::string
        {
            return ContainsLower(Entry.Title, Ext) ? ("Imports/" + Entry.Title) : ("Imports/" + Entry.Title + std::string(Ext));
        };
        const std::string Combined = Entry.DomainTag + " " + Entry.Title + " " + Entry.Subtitle;
        if (ContainsLower(Combined, "fbx"))                                          { It->second.ExchangeFormatIndex = 1u; It->second.SourcePath = WithExt(".fbx"); }
        else if (ContainsLower(Combined, "obj"))                                     { It->second.ExchangeFormatIndex = 2u; It->second.SourcePath = WithExt(".obj"); }
        else if (ContainsLower(Combined, "usd"))                                     { It->second.ExchangeFormatIndex = 3u; It->second.SourcePath = WithExt(".usdc"); }
        else if (ContainsLower(Combined, "step") || ContainsLower(Combined, ".stp")) { It->second.ExchangeFormatIndex = 4u; It->second.SourcePath = WithExt(".step"); It->second.SourceUnitIndex = 0u; }
        else if (ContainsLower(Combined, "stl"))                                     { It->second.ExchangeFormatIndex = 5u; It->second.SourcePath = WithExt(".stl"); It->second.SourceUnitIndex = 0u; }
        else                                                                         { It->second.ExchangeFormatIndex = 0u; It->second.SourcePath = WithExt(".gltf"); }
    }
    return It->second;
}

ProceduralGeometryData& InspectorInstanceRegister::AccessProceduralGeometry(
    OutlinerSlotToken Token, const OutlinerRecordEntry& Entry, const GeometricRaster::WorldSceneSpecification& Scene)
{
    auto [It, Inserted] = ProceduralGeometries.try_emplace(Token.Identifier);
    if (Inserted)
    {
        SeedSurfaceFromScene(It->second.Surface, Scene);
        const std::string Combined = Entry.DomainTag + " " + Entry.Title + " " + Entry.Subtitle;
        if (ContainsLower(Combined, "terrain") || ContainsLower(Combined, "height")) It->second.GeneratorIndex = 1u;
        else if (ContainsLower(Combined, "boolean") || ContainsLower(Combined, "csg")) It->second.GeneratorIndex = 2u;
        else if (ContainsLower(Combined, "spline") || ContainsLower(Combined, "loft")) It->second.GeneratorIndex = 3u;
        else if (ContainsLower(Combined, "fracture") || ContainsLower(Combined, "voronoi")) It->second.GeneratorIndex = 4u;
        else It->second.GeneratorIndex = 0u;
    }
    return It->second;
}

void InspectorInstanceRegister::CombineIntoScene(
    const OutlinerPanel&                      Outliner,
    GeometricRaster::WorldSceneSpecification& Scene,
    ViewportDisplaySettings*                  DisplaySettings) const
{
    uint32_t ActiveAtmosCount  = 0u;
    uint32_t ActiveSunCount    = 0u;
    uint32_t ActiveCloudCount  = 0u;
    uint32_t ActiveMoonCount   = 0u;
    uint32_t ActiveStarCount   = 0u;
    uint32_t ActiveWindCount   = 0u;
    uint32_t ActiveHeightFogCount = 0u;
    bool     FoundAnyHeightFog    = false;
    bool     FoundAnyAerialFog    = false;
    bool     FoundAnyGodRays      = false;
    bool     FoundAnyLensFlare    = false;
    bool     ActiveAerialFog      = false;
    bool     ActiveGodRays        = false;
    bool     ActiveLensFlare      = false;
    bool     ActiveMotionBlur     = false;
    bool     ActiveExposureOrPost = false;
    float    CombinedExposureMul  = 1.0f;
    float    CombinedSaturation   = 1.0f;
    float    CombinedContrast     = 1.0f;
    float    CombinedVignette     = 0.0f;
    float    CombinedBloom        = 0.0f;

    bool     ActiveChromatic      = false;
    float    CombinedChromaticAmt = 0.0f;
    bool     CombinedChromaticRad = true;

    bool     ActiveFilmGrain      = false;
    float    CombinedGrainAmt     = 0.0f;
    float    CombinedGrainSize    = 1.0f;
    bool     CombinedGrainCol     = false;
    float    CombinedGrainLuma    = 0.65f;

    bool     ActiveDistortion     = false;
    float    CombinedDistortK1    = 0.0f;
    float    CombinedDistortScale = 1.0f;

    bool     ActiveScanlines      = false;
    float    CombinedScanAmt      = 0.0f;
    float    CombinedScanDensity  = 1.0f;

    bool     ActiveSharpen        = false;
    float    CombinedSharpAmt     = 0.0f;
    float    CombinedSharpRadius  = 1.0f;
    float    CombinedSharpThresh  = 0.02f;

    bool     ActiveHeatShimmer    = false;
    float    CombinedShimmerAmt   = 0.0f;
    float    CombinedShimmerSpd   = 1.2f;
    float    CombinedShimmerScl   = 1.0f;

    bool     ActiveGlitch         = false;
    float    CombinedGlitchAmt    = 0.0f;
    float    CombinedGlitchBlock  = 16.0f;
    float    CombinedGlitchSplit  = 0.35f;

    bool     ActiveRainbow        = false;
    float    CombinedRainbowInt   = 0.0f;
    float    CombinedRainbowSec   = 0.35f;

    bool     ActivePrecipitation  = false;
    float    CombinedPrecipFogMul = 0.0f;

    MotionBlurInstanceData CombinedMotionBlur {};
    CombinedMotionBlur.Enabled    = false;
    GeometricRaster::HeightFogConfiguration CombinedHeightFog {};

    bool     FoundAnyAtmo       = false;
    bool     FoundAnySun        = false;
    bool     FoundAnyCloud      = false;
    bool     FoundAnyLocalCloud = false;
    bool     FoundAnyMoon       = false;
    bool     FoundAnyStar       = false;
    bool     FoundAnyWind       = false;

    float    CombinedSunGain   = 0.0f;
    Mathematics::LinearRGB CombinedSunIrradiance { 0.0f, 0.0f, 0.0f };

    float    WindVelX          = 0.0f;
    float    WindVelY          = 0.0f;
    float    WindShearSum      = 0.0f;
    float    WindTurbMax       = 0.0f;
    bool     WindShearOn       = false;

    GeometricRaster::StarfieldConfiguration CombinedStars {};
    CombinedStars.StarfieldEnabled        = false;
    CombinedStars.LimitingMagnitude       = 0.0f;
    CombinedStars.BrightnessMultiplier    = 0.0f;
    CombinedStars.EnableBrightStarCatalog = false;
    CombinedStars.EnableGalacticBand      = false;
    CombinedStars.ZodiacalLightEnabled    = false;
    CombinedStars.ScintillationEnabled    = false;

    Scene.Atmosphere.LocalClouds.clear();
    Scene.Atmosphere.Fog.LocalFogs.clear();

    for (const auto& Entry : Outliner.QueryEntries())
    {
        const uint64_t Key = Entry.Token.Identifier;
        const bool Visible = Outliner.QueryEffectiveVisibility(Entry.Token);
        const std::string_view Tag = Entry.DomainTag;

        if (Tag == "env:atmosphere")
        {
            FoundAnyAtmo = true;
            if (Visible)
            {
                if (const auto It = Atmospheres.find(Key); It != Atmospheres.end())
                {
                    if (ActiveAtmosCount == 0u) Scene.Atmosphere.Medium = It->second.Medium;
                    else
                    {
                        Scene.Atmosphere.Medium.RayleighStrength += It->second.Medium.RayleighStrength * 0.5f;
                        Scene.Atmosphere.Medium.MieStrength      += It->second.Medium.MieStrength * 0.5f;
                        Scene.Atmosphere.Medium.OzoneStrength    += It->second.Medium.OzoneStrength * 0.5f;
                    }
                }
                Scene.Atmosphere.Medium.AtmosphereEnabled = true;
                ++ActiveAtmosCount;
            }
        }
        else if (Tag == "env:sun")
        {
            FoundAnySun = true;
            if (Visible)
            {
                const auto It = Suns.find(Key);
                const auto& SunConfiguration = (It != Suns.end()) ? It->second.Solar : Scene.Atmosphere.Solar;
                if (ActiveSunCount == 0u)
                {
                    Scene.Atmosphere.Solar = SunConfiguration;
                    Scene.Atmosphere.Solar.SolarEnabled = true;
                }
                const auto Ephem = GeometricRaster::CelestialEphemerisSolver::SolveSolarEphemeris(SunConfiguration);
                CombinedSunGain += SunConfiguration.SolarIntensityMultiplier;
                CombinedSunIrradiance.R += Ephem.EffectiveSolarTint.R * SunConfiguration.SolarIntensityMultiplier;
                CombinedSunIrradiance.G += Ephem.EffectiveSolarTint.G * SunConfiguration.SolarIntensityMultiplier;
                CombinedSunIrradiance.B += Ephem.EffectiveSolarTint.B * SunConfiguration.SolarIntensityMultiplier;
                ++ActiveSunCount;
            }
        }
        else if (Tag == "env:clouds")
        {
            FoundAnyCloud = true;
            if (Visible)
            {
                if (const auto It = Clouds.find(Key); It != Clouds.end())
                {
                    if (ActiveCloudCount == 0u) Scene.Atmosphere.Clouds = It->second.Clouds;
                    else
                    {
                        Scene.Atmosphere.Clouds.CloudFraction = std::clamp(Scene.Atmosphere.Clouds.CloudFraction + It->second.Clouds.CloudFraction * 0.5f, 0.0f, 1.0f);
                        Scene.Atmosphere.Clouds.ExtinctionMultiplier = std::max(Scene.Atmosphere.Clouds.ExtinctionMultiplier, It->second.Clouds.ExtinctionMultiplier);
                    }
                }
                Scene.Atmosphere.Clouds.CloudsEnabled = true;
                ++ActiveCloudCount;
            }
        }
        else if (Tag == "env:local-cloud")
        {
            FoundAnyLocalCloud = true;
            if (Visible)
            {
                LocalCloudInstanceData DefaultLC {};
                DefaultLC.Volume.LocalEnabled = true;
                if (std::fabs(Entry.PositionX) > 1.0e-3f || std::fabs(Entry.PositionY) > 1.0e-3f || std::fabs(Entry.PositionZ) > 1.0e-3f)
                {
                    DefaultLC.Volume.VolumeCenterMeters = { Entry.PositionX, Entry.PositionY, Entry.PositionZ };
                }
                const auto It = LocalClouds.find(Key);
                auto Vol = (It != LocalClouds.end()) ? It->second.Volume : DefaultLC.Volume;
                Vol.LocalEnabled = true;
                Scene.Atmosphere.LocalClouds.push_back(Vol);
            }
        }
        else if (Tag == "env:moon")
        {
            FoundAnyMoon = true;
            if (Visible && ActiveMoonCount < 6u)
            {
                if (const auto It = Moons.find(Key); It != Moons.end())
                {
                    Scene.Atmosphere.Moons[ActiveMoonCount] = It->second.Moon;
                    Scene.Atmosphere.Moons[ActiveMoonCount].Visible = true;
                    ++ActiveMoonCount;

                    // When authoring multiple visible moon slots within a single Project Zero Moon inspector entry, emit secondary visible slots
                    if (It->second.SlotsInitialized)
                    {
                        for (uint32_t S = 0u; S < 6u && ActiveMoonCount < 6u; ++S)
                        {
                            if (S == It->second.ActiveSlotIndex) continue;
                            if (It->second.Slots[S].Visible)
                            {
                                Scene.Atmosphere.Moons[ActiveMoonCount] = It->second.Slots[S];
                                Scene.Atmosphere.Moons[ActiveMoonCount].Visible = true;
                                ++ActiveMoonCount;
                            }
                        }
                    }
                }
                else
                {
                    Scene.Atmosphere.Moons[ActiveMoonCount].Visible = true;
                    ++ActiveMoonCount;
                }
            }
        }
        else if (Tag == "env:stars")
        {
            FoundAnyStar = true;
            if (Visible)
            {
                const auto It = Starfields.find(Key);
                const auto& StarConfiguration = (It != Starfields.end()) ? It->second.Stars : Scene.Atmosphere.Stars;
                if (ActiveStarCount == 0u) CombinedStars = StarConfiguration;
                else
                {
                    CombinedStars.LimitingMagnitude = std::max(CombinedStars.LimitingMagnitude, StarConfiguration.LimitingMagnitude);
                    CombinedStars.BrightnessMultiplier = std::min(6.0f, CombinedStars.BrightnessMultiplier + StarConfiguration.BrightnessMultiplier);
                    CombinedStars.EnableBrightStarCatalog = CombinedStars.EnableBrightStarCatalog || StarConfiguration.EnableBrightStarCatalog;
                    CombinedStars.EnableGalacticBand      = CombinedStars.EnableGalacticBand      || StarConfiguration.EnableGalacticBand;
                    CombinedStars.ZodiacalLightEnabled    = CombinedStars.ZodiacalLightEnabled    || StarConfiguration.ZodiacalLightEnabled;
                    CombinedStars.ScintillationEnabled    = CombinedStars.ScintillationEnabled    || StarConfiguration.ScintillationEnabled;
                }
                CombinedStars.StarfieldEnabled = true;
                ++ActiveStarCount;
            }
        }
        else if (Tag == "env:wind")
        {
            FoundAnyWind = true;
            if (Visible)
            {
                if (const auto It = Winds.find(Key); It != Winds.end())
                {
                    const auto& W = It->second.Wind;
                    const float Rad = W.BearingDegrees * Frontier::Constants::DegToRadFloat;
                    WindVelX     += W.SpeedMetersPerSecond * std::sin(Rad);
                    WindVelY     += W.SpeedMetersPerSecond * std::cos(Rad);
                    WindShearSum += W.ShearPerKilometer;
                    WindTurbMax   = std::max(WindTurbMax, W.Turbulence);
                    WindShearOn   = WindShearOn || W.AirShearAdvection;
                }
                ++ActiveWindCount;
            }
        }
        else if (Tag == "env:height-fog")
        {
            FoundAnyHeightFog = true;
            if (Visible)
            {
                HeightFogInstanceData DefaultHF {};
                DefaultHF.HeightFog.Enabled = true;
                const auto It = HeightFogs.find(Key);
                const auto& HF = (It != HeightFogs.end()) ? It->second.HeightFog : DefaultHF.HeightFog;
                if (ActiveHeightFogCount == 0u)
                {
                    CombinedHeightFog = HF;
                }
                else
                {
                    CombinedHeightFog.Density = std::clamp(CombinedHeightFog.Density + HF.Density, 0.0f, 0.25f);
                    CombinedHeightFog.FalloffHeightMeters = std::max(CombinedHeightFog.FalloffHeightMeters, HF.FalloffHeightMeters);
                    CombinedHeightFog.SunScatterIntensity = std::max(CombinedHeightFog.SunScatterIntensity, HF.SunScatterIntensity);
                }
                CombinedHeightFog.Enabled = true;
                ++ActiveHeightFogCount;
            }
        }
        else if (Tag == "env:aerial-fog")
        {
            FoundAnyAerialFog = true;
            if (Visible)
            {
                AtmosphericFogInstanceData DefaultAF {};
                DefaultAF.AerialFog.Enabled = true;
                const auto It = AtmosphericFogs.find(Key);
                Scene.Atmosphere.Fog.AerialFog = (It != AtmosphericFogs.end()) ? It->second.AerialFog : DefaultAF.AerialFog;
                Scene.Atmosphere.Fog.AerialFog.Enabled = true;
                ActiveAerialFog = true;
            }
        }
        else if (Tag == "env:local-fog")
        {
            if (Visible)
            {
                LocalFogInstanceData DefaultLF {};
                DefaultLF.LocalFog.Enabled = true;
                if (std::fabs(Entry.PositionX) > 1.0e-3f || std::fabs(Entry.PositionY) > 1.0e-3f || std::fabs(Entry.PositionZ) > 1.0e-3f)
                {
                    DefaultLF.LocalFog.VolumeCenterMeters = { Entry.PositionX, Entry.PositionY, Entry.PositionZ };
                }
                const auto It = LocalFogs.find(Key);
                auto F = (It != LocalFogs.end()) ? It->second.LocalFog : DefaultLF.LocalFog;
                F.Enabled = true;
                Scene.Atmosphere.Fog.LocalFogs.push_back(F);
            }
        }
        else if (Tag == "env:god-rays")
        {
            FoundAnyGodRays = true;
            if (Visible)
            {
                GodRaysInstanceData DefaultGR {};
                DefaultGR.GodRays.Enabled = true;
                const auto It = GodRays.find(Key);
                Scene.Atmosphere.Fog.GodRays = (It != GodRays.end()) ? It->second.GodRays : DefaultGR.GodRays;
                Scene.Atmosphere.Fog.GodRays.Enabled = true;
                ActiveGodRays = true;
            }
        }
        else if (Tag == "env:lens-flare")
        {
            FoundAnyLensFlare = true;
            if (Visible)
            {
                LensFlareInstanceData DefaultFlare {};
                DefaultFlare.Flare.Enabled        = true;
                DefaultFlare.Flare.FlareIntensity = 1.15f;
                const auto It = LensFlares.find(Key);
                const auto& LF = (It != LensFlares.end()) ? It->second.Flare : DefaultFlare.Flare;
                if (LF.Enabled)
                {
                    Scene.Atmosphere.LensFlare         = LF;
                    Scene.Atmosphere.LensFlare.Enabled = true;
                    ActiveLensFlare                    = true;
                }
            }
        }
        else if (Tag == "env:motion-blur")
        {
            if (Visible)
            {
                MotionBlurInstanceData DefaultMB {};
                const auto It = MotionBlurs.find(Key);
                const auto& MB = (It != MotionBlurs.end()) ? It->second : DefaultMB;
                if (MB.Enabled)
                {
                    CombinedMotionBlur = MB;
                    ActiveMotionBlur   = true;
                }
            }
        }
        else if (Tag == "env:exposure")
        {
            if (Visible)
            {
                ExposureInstanceData DefaultExp {};
                const auto It = Exposures.find(Key);
                const auto& Exp = (It != Exposures.end()) ? It->second : DefaultExp;
                if (Exp.Enabled)
                {
                    CombinedExposureMul *= std::pow(2.0f, Exp.ExposureEv) * Exp.BiasMultiplier;
                    CombinedSaturation  *= Exp.SaturationGain;
                    CombinedContrast    *= Exp.ContrastGain;
                    CombinedVignette     = std::max(CombinedVignette, Exp.VignetteStrength);
                    ActiveExposureOrPost = true;
                }
            }
        }
        else if (Tag == "env:post-process")
        {
            if (Visible)
            {
                PostProcessInstanceData DefaultPP {};
                const auto It = PostProcesses.find(Key);
                const auto& PP = (It != PostProcesses.end()) ? It->second : DefaultPP;
                if (PP.Enabled)
                {
                    CombinedExposureMul *= std::pow(2.0f, PP.ExposureEv);
                    CombinedSaturation  *= PP.SaturationGain;
                    CombinedContrast    *= PP.ContrastGain;
                    CombinedVignette     = std::max(CombinedVignette, PP.VignetteStrength);
                    CombinedBloom        = std::max(CombinedBloom, PP.BloomIntensity);
                    if (PP.ChromaticShift > 1.0e-4f)
                    {
                        ActiveChromatic      = true;
                        CombinedChromaticAmt = std::max(CombinedChromaticAmt, std::clamp(PP.ChromaticShift, 0.0f, 1.0f));
                    }
                    ActiveExposureOrPost = true;
                }
            }
        }
        else if (Tag == "env:chromatic-aberration" || Tag == "chromatic")
        {
            if (Visible)
            {
                ChromaticAberrationInstanceData DefaultCA {};
                const auto It  = ChromaticAberrations.find(Key);
                const auto& CA = (It != ChromaticAberrations.end()) ? It->second : DefaultCA;
                if (CA.Enabled && CA.StrengthPx > 1.0e-4f)
                {
                    ActiveChromatic      = true;
                    CombinedChromaticAmt = std::max(CombinedChromaticAmt, std::clamp(CA.StrengthPx / 12.0f, 0.0f, 1.0f));
                    CombinedChromaticRad = (CA.ModeIndex == 0u);
                }
            }
        }
        else if (Tag == "env:film-grain" || Tag == "grain")
        {
            if (Visible)
            {
                FilmGrainInstanceData DefaultFG {};
                const auto It  = FilmGrains.find(Key);
                const auto& FG = (It != FilmGrains.end()) ? It->second : DefaultFG;
                if (FG.Enabled && FG.Amount > 1.0e-4f)
                {
                    ActiveFilmGrain   = true;
                    CombinedGrainAmt  = std::max(CombinedGrainAmt, std::clamp(FG.Amount, 0.0f, 1.0f));
                    CombinedGrainSize = std::clamp(FG.SizePx, 0.5f, 4.0f);
                    CombinedGrainCol  = CombinedGrainCol || FG.Coloured;
                    CombinedGrainLuma = std::clamp(FG.LuminanceResponse, 0.0f, 1.0f);
                }
            }
        }
        else if (Tag == "env:lens-distortion" || Tag == "distortion")
        {
            if (Visible)
            {
                LensDistortionInstanceData DefaultLD {};
                const auto It  = LensDistortions.find(Key);
                const auto& LD = (It != LensDistortions.end()) ? It->second : DefaultLD;
                if (LD.Enabled && (std::fabs(LD.Distortion) > 1.0e-4f || std::fabs(LD.Scale - 1.0f) > 1.0e-4f))
                {
                    ActiveDistortion     = true;
                    CombinedDistortK1    = std::clamp(LD.Distortion * 0.5f, -0.5f, 0.5f);
                    CombinedDistortScale = std::clamp(LD.Scale, 0.5f, 1.5f);
                }
            }
        }
        else if (Tag == "env:scanlines" || Tag == "scanlines")
        {
            if (Visible)
            {
                ScanlinesInstanceData DefaultSL {};
                const auto It  = ScanlinesEntries.find(Key);
                const auto& SL = (It != ScanlinesEntries.end()) ? It->second : DefaultSL;
                if (SL.Enabled && SL.Intensity > 1.0e-4f)
                {
                    ActiveScanlines     = true;
                    CombinedScanAmt     = std::max(CombinedScanAmt, std::clamp(SL.Intensity, 0.0f, 1.0f));
                    CombinedScanDensity = std::clamp(SL.LineCount / 90.0f, 0.25f, 4.0f);
                }
            }
        }
        else if (Tag == "env:sharpen" || Tag == "sharpen")
        {
            if (Visible)
            {
                SharpenInstanceData DefaultSH {};
                const auto It  = Sharpens.find(Key);
                const auto& SH = (It != Sharpens.end()) ? It->second : DefaultSH;
                if (SH.Enabled && SH.Amount > 1.0e-4f)
                {
                    ActiveSharpen       = true;
                    CombinedSharpAmt    = std::max(CombinedSharpAmt, std::clamp(SH.Amount, 0.0f, 2.0f));
                    CombinedSharpRadius = std::clamp(SH.RadiusPx, 0.5f, 3.0f);
                    CombinedSharpThresh = std::clamp(SH.Threshold, 0.0f, 0.25f);
                }
            }
        }
        else if (Tag == "env:heat-shimmer" || Tag == "heat-shimmer")
        {
            if (Visible)
            {
                HeatShimmerInstanceData DefaultHS {};
                const auto It  = HeatShimmers.find(Key);
                const auto& HS = (It != HeatShimmers.end()) ? It->second : DefaultHS;
                if (HS.Enabled && HS.Strength > 1.0e-4f)
                {
                    ActiveHeatShimmer  = true;
                    CombinedShimmerAmt = std::max(CombinedShimmerAmt, std::clamp(HS.Strength, 0.0f, 1.0f));
                    CombinedShimmerSpd = std::clamp(HS.Speed, 0.0f, 5.0f);
                    CombinedShimmerScl = std::clamp(HS.Scale, 0.2f, 4.0f);
                }
            }
        }
        else if (Tag == "env:glitch" || Tag == "glitch")
        {
            if (Visible)
            {
                GlitchInstanceData DefaultGL {};
                const auto It  = Glitches.find(Key);
                const auto& GL = (It != Glitches.end()) ? It->second : DefaultGL;
                if (GL.Enabled && GL.Intensity > 1.0e-4f)
                {
                    ActiveGlitch        = true;
                    CombinedGlitchAmt   = std::max(CombinedGlitchAmt, std::clamp(GL.Intensity, 0.0f, 1.0f));
                    CombinedGlitchBlock = std::clamp(GL.BlockSizePx, 2.0f, 64.0f);
                    CombinedGlitchSplit = std::clamp(GL.RgbSplitPx / 16.0f, 0.0f, 1.0f);
                }
            }
        }
        else if (Tag == "env:rainbow")
        {
            if (Visible)
            {
                RainbowInstanceData DefaultRB {};
                const auto It  = Rainbows.find(Key);
                const auto& RB = (It != Rainbows.end()) ? It->second : DefaultRB;
                if (RB.Enabled && RB.PrimaryIntensity > 1.0e-4f)
                {
                    ActiveRainbow      = true;
                    CombinedRainbowInt = std::max(CombinedRainbowInt, std::clamp(RB.PrimaryIntensity, 0.0f, 2.0f));
                    CombinedRainbowSec = std::clamp(RB.SecondaryIntensity, 0.0f, 1.0f);
                }
            }
        }
        else if (Tag == "env:precipitation")
        {
            if (Visible)
            {
                PrecipitationInstanceData DefaultPR {};
                DefaultPR.Enabled = true;
                const auto It  = Precipitations.find(Key);
                const auto& PR = (It != Precipitations.end()) ? It->second : DefaultPR;
                if (PR.Enabled && PR.RateMultiplier > 1.0e-3f)
                {
                    ActivePrecipitation  = true;
                    CombinedPrecipFogMul = std::max(CombinedPrecipFogMul, std::clamp(PR.RateMultiplier * 0.0028f, 0.0f, 0.035f));
                }
            }
        }
        else if (Tag == "env:environment-light")
        {
            if (Visible)
            {
                if (const auto It = EnvironmentLights.find(Key); It != EnvironmentLights.end())
                {
                    const float EvGain = It->second.GainScale * std::pow(2.0f, It->second.ExposureEv);
                    Scene.SkyRadiance = {
                        It->second.SkyRadiance.R * EvGain,
                        It->second.SkyRadiance.G * EvGain,
                        It->second.SkyRadiance.B * EvGain,
                    };
                }
            }
        }
    }

    // Sync active multi-instance luminaires into WorldSceneSpecification while preserving untouched pre-authored Studio softboxes
    bool FoundAnyPointSlot = false;
    bool FoundAnyAreaSlot  = false;
    std::vector<GeometricRaster::DirectPointLightSpec>   CombinedPointLights {};
    std::vector<GeometricRaster::PolygonalAreaQuadLight> CombinedAreaLights  {};
    std::size_t PreAuthoredAreaCursor = 0u;

    for (const auto& E : Outliner.QueryEntries())
    {
        if (E.Category == ConstructSlotCategory::Folder) continue;
        const uint64_t         Key      = E.Token.Identifier;
        const bool             Visible  = Outliner.QueryEffectiveVisibility(E.Token);
        const std::string_view Tag      = E.DomainTag;
        const Mathematics::Axis3D PosWorld { E.PositionX, E.PositionY, E.PositionZ };

        const auto CombineTint = [](const Mathematics::LinearRGB& SourceRgb, float Kelvin) noexcept -> Mathematics::LinearRGB
        {
            const auto K = InspectorPrimitives::ComputeKelvinRgb(Kelvin);
            return { SourceRgb.R * K.R, SourceRgb.G * K.G, SourceRgb.B * K.B };
        };

        Mathematics::Axis3D BasisRight { 1.0f, 0.0f, 0.0f };
        Mathematics::Axis3D BasisUp    { 0.0f, 1.0f, 0.0f };
        Mathematics::Axis3D BasisNorm  { 0.0f, 0.0f, 1.0f };
        Mathematics::EvaluateEulerZyxBasisDegrees({ E.RotationX, E.RotationY, E.RotationZ }, BasisRight, BasisUp, BasisNorm);

        const bool IsPointSlot =
            Tag == "light:point" || Tag == "light:spot" || Tag == "light:led" ||
            (Tag == "light:ies" && IesLights.find(Key) != IesLights.end()) ||
            PointLights.find(Key) != PointLights.end() ||
            SpotLights.find(Key) != SpotLights.end() ||
            LedLights.find(Key) != LedLights.end();

        if (IsPointSlot)
        {
            FoundAnyPointSlot = true;
            if (!Visible) continue;
            if (const auto It = PointLights.find(Key); It != PointLights.end())
            {
                const auto& P = It->second;
                GeometricRaster::DirectPointLightSpec Spec {};
                Spec.PositionWorld = PosWorld; Spec.RangeMeters = P.ReachMeters;
                Spec.Color = CombineTint(P.RadiantTint, P.KelvinTemperature);
                Spec.Intensity = P.IntensityCandela; Spec.RadiusMeters = P.SourceRadiusMeters;
                CombinedPointLights.push_back(Spec);
            }
            else if (const auto It = SpotLights.find(Key); It != SpotLights.end())
            {
                const auto& S = It->second;
                GeometricRaster::DirectPointLightSpec Spec {};
                Spec.PositionWorld = PosWorld; Spec.RangeMeters = S.ReachMeters;
                Spec.Color = CombineTint(S.RadiantTint, S.KelvinTemperature);
                Spec.Intensity = S.IntensityCandela; Spec.RadiusMeters = S.SourceRadiusMeters;
                CombinedPointLights.push_back(Spec);
            }
            else if (const auto It = IesLights.find(Key); It != IesLights.end())
            {
                const auto& I = It->second;
                GeometricRaster::DirectPointLightSpec Spec {};
                Spec.PositionWorld = PosWorld; Spec.RangeMeters = I.RangeMeters;
                Spec.Color = CombineTint(I.RadiantTint, I.KelvinTemperature);
                Spec.Intensity = (I.LuminousFlux * I.ProfileMultiplier) / (4.0f * Frontier::Constants::PiFloat);
                Spec.RadiusMeters = 0.08f;
                CombinedPointLights.push_back(Spec);
            }
            else if (const auto It = LedLights.find(Key); It != LedLights.end())
            {
                const auto& L = It->second;
                GeometricRaster::DirectPointLightSpec Spec {};
                Spec.PositionWorld = PosWorld; Spec.RangeMeters = 18.0f;
                Spec.Color = CombineTint(L.RadiantTint, L.KelvinTemperature);
                Spec.Intensity = (L.DriverWatts * L.EfficacyLmPerW * L.Dimmer) / (2.0f * Frontier::Constants::PiFloat);
                Spec.RadiusMeters = L.PackageDiameterMm * 0.0005f;
                CombinedPointLights.push_back(Spec);
            }
            else if (Tag == "light:spot")
            {
                SpotLightData Def {};
                GeometricRaster::DirectPointLightSpec Spec {};
                Spec.PositionWorld = PosWorld; Spec.RangeMeters = Def.ReachMeters;
                Spec.Color = CombineTint(Def.RadiantTint, Def.KelvinTemperature);
                Spec.Intensity = Def.IntensityCandela; Spec.RadiusMeters = Def.SourceRadiusMeters;
                CombinedPointLights.push_back(Spec);
            }
            else if (Tag == "light:led")
            {
                LedLightData Def {};
                GeometricRaster::DirectPointLightSpec Spec {};
                Spec.PositionWorld = PosWorld; Spec.RangeMeters = 18.0f;
                Spec.Color = CombineTint(Def.RadiantTint, Def.KelvinTemperature);
                Spec.Intensity = (Def.DriverWatts * Def.EfficacyLmPerW * Def.Dimmer) / (2.0f * Frontier::Constants::PiFloat);
                Spec.RadiusMeters = Def.PackageDiameterMm * 0.0005f;
                CombinedPointLights.push_back(Spec);
            }
            else
            {
                PointLightData Def {};
                GeometricRaster::DirectPointLightSpec Spec {};
                Spec.PositionWorld = PosWorld; Spec.RangeMeters = Def.ReachMeters;
                Spec.Color = CombineTint(Def.RadiantTint, Def.KelvinTemperature);
                Spec.Intensity = Def.IntensityCandela; Spec.RadiusMeters = Def.SourceRadiusMeters;
                CombinedPointLights.push_back(Spec);
            }
            continue;
        }

        const bool IsAreaSlot =
            Tag == "light:area" || Tag == "light:tube" || Tag == "light:led-strip" ||
            AreaLights.find(Key) != AreaLights.end() ||
            TubeLights.find(Key) != TubeLights.end() ||
            LedStrips.find(Key) != LedStrips.end();

        if (IsAreaSlot)
        {
            FoundAnyAreaSlot = true;
            if (const auto It = AreaLights.find(Key); It != AreaLights.end())
            {
                const auto& A      = It->second;
                const float AreaM2 = std::max(0.01f, A.WidthMeters * A.HeightMeters);
                const float RadScl = (A.LuminousFlux / AreaM2) * 0.004f;
                const auto  C      = CombineTint(A.RadiantTint, A.KelvinTemperature);
                GeometricRaster::PolygonalAreaQuadLight Quad {};
                Quad.CenterWorld      = PosWorld;
                Quad.RightTangent     = BasisRight;
                Quad.UpBitangent      = BasisUp;
                Quad.HalfWidthMeters  = A.WidthMeters * 0.5f;
                Quad.HalfHeightMeters = A.HeightMeters * 0.5f;
                Quad.EmittedRadiance  = Visible ? Mathematics::LinearRGB{ C.R * RadScl, C.G * RadScl, C.B * RadScl }
                                                : Mathematics::LinearRGB{ 0.0f, 0.0f, 0.0f };
                Quad.TwoSidedEmission = A.TwoSidedRadiator;
                CombinedAreaLights.push_back(Quad);
                if (Tag == "light:area" && PreAuthoredAreaCursor < Scene.AreaLights.size()) ++PreAuthoredAreaCursor;
            }
            else if (Tag == "light:area" && PreAuthoredAreaCursor < Scene.AreaLights.size())
            {
                // Preserve untouched pre-authored Studio Softbox slot (visibility & pose synced by AreaLightBindings)
                auto Quad = Scene.AreaLights[PreAuthoredAreaCursor++];
                if (!Visible) Quad.EmittedRadiance = { 0.0f, 0.0f, 0.0f };
                CombinedAreaLights.push_back(Quad);
            }
            else if (Tag == "light:area")
            {
                if (Visible)
                {
                    AreaLightData Def {};
                    const float AreaM2 = std::max(0.01f, Def.WidthMeters * Def.HeightMeters);
                    const float RadScl = (Def.LuminousFlux / AreaM2) * 0.004f;
                    const auto  C      = CombineTint(Def.RadiantTint, Def.KelvinTemperature);
                    GeometricRaster::PolygonalAreaQuadLight Quad {};
                    Quad.CenterWorld      = PosWorld;
                    Quad.RightTangent     = BasisRight;
                    Quad.UpBitangent      = BasisUp;
                    Quad.HalfWidthMeters  = Def.WidthMeters * 0.5f;
                    Quad.HalfHeightMeters = Def.HeightMeters * 0.5f;
                    Quad.EmittedRadiance  = { C.R * RadScl, C.G * RadScl, C.B * RadScl };
                    Quad.TwoSidedEmission = Def.TwoSidedRadiator;
                    CombinedAreaLights.push_back(Quad);
                }
            }
            else if (Tag == "light:tube" || TubeLights.find(Key) != TubeLights.end())
            {
                if (Visible)
                {
                    TubeLightData Def {};
                    const auto  It     = TubeLights.find(Key);
                    const auto& T      = (It != TubeLights.end()) ? It->second : Def;
                    const float AreaM2 = std::max(0.01f, T.LengthMeters * T.TubeRadiusMeters * 2.0f);
                    const float RadScl = (T.LuminousFlux / AreaM2) * 0.003f;
                    const auto  C      = CombineTint(T.RadiantTint, T.KelvinTemperature);
                    GeometricRaster::PolygonalAreaQuadLight Quad {};
                    Quad.CenterWorld      = PosWorld;
                    Quad.RightTangent     = BasisRight;
                    Quad.UpBitangent      = BasisUp;
                    Quad.HalfWidthMeters  = T.LengthMeters * 0.5f;
                    Quad.HalfHeightMeters = T.TubeRadiusMeters;
                    Quad.EmittedRadiance  = { C.R * RadScl, C.G * RadScl, C.B * RadScl };
                    Quad.TwoSidedEmission = true;
                    CombinedAreaLights.push_back(Quad);
                }
            }
            else if (Tag == "light:led-strip" || LedStrips.find(Key) != LedStrips.end())
            {
                if (Visible)
                {
                    LedStripData Def {};
                    const auto  It      = LedStrips.find(Key);
                    const auto& S       = (It != LedStrips.end()) ? It->second : Def;
                    const float TotalLm = S.LumensPerMetre * S.LengthMeters * S.Dimmer;
                    const float AreaM2  = std::max(0.01f, S.LengthMeters * 0.02f);
                    const float RadScl  = (TotalLm / AreaM2) * 0.002f;
                    const auto  C       = CombineTint(S.RadiantTint, S.KelvinTemperature);
                    GeometricRaster::PolygonalAreaQuadLight Quad {};
                    Quad.CenterWorld      = PosWorld;
                    Quad.RightTangent     = BasisRight;
                    Quad.UpBitangent      = BasisUp;
                    Quad.HalfWidthMeters  = S.LengthMeters * 0.5f;
                    Quad.HalfHeightMeters = 0.015f;
                    Quad.EmittedRadiance  = { C.R * RadScl, C.G * RadScl, C.B * RadScl };
                    Quad.TwoSidedEmission = false;
                    CombinedAreaLights.push_back(Quad);
                }
            }
        }
    }

    if (FoundAnyPointSlot || EverObservedPointLights || !PointLights.empty() || !SpotLights.empty() || !LedLights.empty())
    {
        EverObservedPointLights = FoundAnyPointSlot;
        Scene.PointLights       = std::move(CombinedPointLights);
        ++Scene.DynamicLightGeneration;
    }
    const bool HasAuthoredAreaEdits = !AreaLights.empty() || !TubeLights.empty() || !LedStrips.empty();
    if (HasAuthoredAreaEdits || EverObservedAreaLights || (FoundAnyAreaSlot && CombinedAreaLights.size() != Scene.AreaLights.size()))
    {
        EverObservedAreaLights = FoundAnyAreaSlot;
        Scene.AreaLights       = std::move(CombinedAreaLights);
        ++Scene.DynamicLightGeneration;
    }

    if (FoundAnyAtmo || EverObservedAtmo)
    {
        EverObservedAtmo                          = FoundAnyAtmo;
        Scene.Atmosphere.Medium.AtmosphereEnabled = (ActiveAtmosCount > 0u);
        if (DisplaySettings) DisplaySettings->AtmosphereSkyEnabled = (ActiveAtmosCount > 0u);
    }
    if (FoundAnySun || EverObservedSun)
    {
        EverObservedSun                     = FoundAnySun;
        Scene.Atmosphere.Solar.SolarEnabled = (ActiveSunCount > 0u);
        if (ActiveSunCount > 0u)
        {
            Scene.Atmosphere.Solar.SolarIntensityMultiplier = CombinedSunGain;
            Scene.Sun.SolarIrradiance = CombinedSunIrradiance;
        }
        else
        {
            Scene.Sun.SolarIrradiance = { 0.0f, 0.0f, 0.0f };
        }
    }
    if (FoundAnyCloud || EverObservedClouds)
    {
        EverObservedClouds                    = FoundAnyCloud;
        Scene.Atmosphere.Clouds.CloudsEnabled = (ActiveCloudCount > 0u);
        if (DisplaySettings) DisplaySettings->VolumetricCloudsEnabled = (ActiveCloudCount > 0u);
    }
    if (FoundAnyLocalCloud || EverObservedLocalClouds)
    {
        EverObservedLocalClouds = FoundAnyLocalCloud;
        if (Scene.Atmosphere.LocalClouds.empty())
        {
            Scene.Atmosphere.LocalCloud.LocalEnabled = false;
        }
        else
        {
            Scene.Atmosphere.LocalCloud              = Scene.Atmosphere.LocalClouds.front();
            Scene.Atmosphere.LocalCloud.LocalEnabled = true;
        }
    }
    if (FoundAnyMoon || EverObservedMoons)
    {
        EverObservedMoons = FoundAnyMoon;
        for (uint32_t Slot = ActiveMoonCount; Slot < 6u; ++Slot)
        {
            Scene.Atmosphere.Moons[Slot].Visible = false;
        }
    }
    if (FoundAnyStar || EverObservedStars)
    {
        EverObservedStars      = FoundAnyStar;
        Scene.Atmosphere.Stars = CombinedStars;
        if (DisplaySettings) DisplaySettings->CelestialStarsEnabled = (ActiveStarCount > 0u);
    }
    if (FoundAnyHeightFog && ActiveHeightFogCount > 0u)
    {
        Scene.Atmosphere.Fog.HeightFog = CombinedHeightFog;
        if (ActivePrecipitation)
        {
            Scene.Atmosphere.Fog.HeightFog.Density = std::clamp(
                Scene.Atmosphere.Fog.HeightFog.Density + CombinedPrecipFogMul, 0.0f, 0.25f);
        }
    }
    else if (ActivePrecipitation)
    {
        Scene.Atmosphere.Fog.HeightFog.Enabled             = true;
        Scene.Atmosphere.Fog.HeightFog.Density             = CombinedPrecipFogMul;
        Scene.Atmosphere.Fog.HeightFog.FalloffHeightMeters = 28.0f;
        Scene.Atmosphere.Fog.HeightFog.HeightColour        = { 0.72f, 0.78f, 0.86f };
    }
    else
    {
        Scene.Atmosphere.Fog.HeightFog.Enabled = false;
    }
    if (!FoundAnyAerialFog || !ActiveAerialFog)
    {
        Scene.Atmosphere.Fog.AerialFog.Enabled = false;
    }
    if (!FoundAnyGodRays || !ActiveGodRays)
    {
        Scene.Atmosphere.Fog.GodRays.Enabled = false;
    }
    if (!FoundAnyLensFlare || !ActiveLensFlare)
    {
        Scene.Atmosphere.LensFlare.Enabled = false;
    }

    if (FoundAnyWind || EverObservedWind)
    {
        EverObservedWind              = FoundAnyWind;
        Scene.Atmosphere.Wind.Enabled = (ActiveWindCount > 0u);
        if (ActiveWindCount > 0u)
        {
            const float CombinedSpeed = std::sqrt(WindVelX * WindVelX + WindVelY * WindVelY);
            float BearingDeg = std::atan2(WindVelX, WindVelY) * Frontier::Constants::RadToDegFloat;
            if (BearingDeg < 0.0f) BearingDeg += 360.0f;
            Scene.Atmosphere.Wind.SpeedMetersPerSecond = CombinedSpeed;
            Scene.Atmosphere.Wind.BearingDegrees       = BearingDeg;
            Scene.Atmosphere.Wind.ShearPerKilometer    = WindShearSum;
            Scene.Atmosphere.Wind.Turbulence           = WindTurbMax;
            Scene.Atmosphere.Wind.AirShearAdvection    = WindShearOn;
        }
        else
        {
            Scene.Atmosphere.Wind.SpeedMetersPerSecond = 0.0f;
        }
    }

    // Sync active Camera Settings entry & active Camera optics into live ViewportDisplaySettings -> GPU uniforms
    if (DisplaySettings != nullptr)
    {
        float BaseExposureGain = 1.0f;
        for (const auto& Entry : Outliner.QueryEntries())
        {
            if (!Outliner.QueryEffectiveVisibility(Entry.Token)) continue;
            if (Entry.DomainTag == "env:camera-settings" ||
                Entry.DomainTag == "env:render-engine" ||
                Entry.DomainTag == "camera:settings" ||
                Entry.DomainTag == "render:settings")
            {
                if (const auto It = CameraSettingsEntries.find(Entry.Token.Identifier); It != CameraSettingsEntries.end())
                {
                    SyncCameraSettingsToDisplay(It->second, DisplaySettings);
                    BaseExposureGain = std::clamp(It->second.ExposureGain, 0.1f, 4.0f);
                    break;
                }
            }
        }

        // Resolve active Camera optics, vignette & motion blur switches before final post-process stack
        for (const auto& Entry : Outliner.QueryEntries())
        {
            if (!Outliner.QueryEffectiveVisibility(Entry.Token)) continue;
            if (Entry.DomainTag == "camera:perspective" ||
                Entry.DomainTag == "camera:orthographic" ||
                Entry.DomainTag == "camera:cinematic" ||
                Entry.DomainTag == "camera:primary" ||
                Entry.DomainTag == "scene:camera")
            {
                if (const auto It = Cameras.find(Entry.Token.Identifier); It != Cameras.end())
                {
                    const auto& Cam = It->second;
                    DisplaySettings->CameraFocalLengthMm      = std::clamp(Cam.FocalLengthMm, 12.0f, 200.0f);
                    DisplaySettings->CameraSensorWidthMm      = std::clamp(Cam.SensorWidthMm, 12.0f, 70.0f);
                    DisplaySettings->CameraApertureFStop      = std::clamp(Cam.ApertureFStop, 1.2f, 22.0f);
                    DisplaySettings->CameraFocusDistanceM     = std::clamp(Cam.FocusDistanceMeters, 0.3f, 100.0f);
                    DisplaySettings->CameraRollDegrees        = std::clamp(Cam.CameraRollDegrees, -45.0f, 45.0f);
                    DisplaySettings->CameraNearClipMeters     = std::clamp(Cam.NearClipM, 0.01f, 10.0f);
                    DisplaySettings->CameraFarClipMeters      = std::clamp(Cam.FarClipM, 100.0f, 100000.0f);
                    DisplaySettings->CameraFlySpeedMps        = std::clamp(Cam.FlySpeed * 6.0f, 0.5f, 120.0f);
                    DisplaySettings->CameraSprintMultiplier   = std::clamp(Cam.SprintMultiplier, 1.0f, 10.0f);
                    DisplaySettings->CameraPitchLimitDeg      = std::clamp(Cam.PitchLimitDeg, 30.0f, 89.5f);
                    DisplaySettings->CameraLagAuthored        = Cam.LagAuthored;
                    DisplaySettings->CameraLocationLagEnabled = Cam.LocationLagEnabled;
                    DisplaySettings->CameraLocationLagSpeed   = std::clamp(Cam.LocationLagSpeed, 1.0f, 30.0f);
                    DisplaySettings->CameraRotationLagEnabled = Cam.RotationLagEnabled;
                    DisplaySettings->CameraRotationLagSpeed   = std::clamp(Cam.RotationLagSpeed, 1.0f, 30.0f);
                    DisplaySettings->CameraMaxLagDistanceM    = std::clamp(Cam.MaxLagDistanceM, 0.0f, 20.0f);
                    if (Cam.VignetteEnabled && Cam.VignetteIntensity > 1.0e-4f)
                    {
                        CombinedVignette     = std::max(CombinedVignette, std::clamp(Cam.VignetteIntensity, 0.0f, 1.0f));
                        ActiveExposureOrPost = true;
                    }
                    if (Cam.MotionBlurEnabled && !ActiveMotionBlur)
                    {
                        CombinedMotionBlur.Enabled             = true;
                        CombinedMotionBlur.ShutterAngleDegrees = Cam.ShutterAngleDegrees;
                        ActiveMotionBlur                       = true;
                    }
                    break;
                }
            }
        }

        // Apply active Exposure & Post Process components on top of BaseExposureGain
        if (ActiveExposureOrPost)
        {
            DisplaySettings->ExposureGain              = std::clamp(BaseExposureGain * CombinedExposureMul, 0.0625f, 16.0f);
            DisplaySettings->PostProcessSaturation     = std::clamp(CombinedSaturation, 0.0f, 2.0f);
            DisplaySettings->PostProcessContrast       = std::clamp(CombinedContrast, 0.5f, 2.0f);
            DisplaySettings->PostProcessVignette       = std::clamp(CombinedVignette, 0.0f, 1.0f);
            DisplaySettings->PostProcessBloomIntensity = std::clamp(CombinedBloom, 0.0f, 2.0f);
        }
        else
        {
            DisplaySettings->ExposureGain              = BaseExposureGain;
            DisplaySettings->PostProcessSaturation     = 1.0f;
            DisplaySettings->PostProcessContrast       = 1.0f;
            DisplaySettings->PostProcessVignette       = 0.0f;
            DisplaySettings->PostProcessBloomIntensity = 0.0f;
        }

        // Apply all 7 Post Process sub-effects & Rainbow arc (resetting to 0 when disabled/deleted)
        DisplaySettings->ChromaticAberrationAmount = ActiveChromatic   ? CombinedChromaticAmt : 0.0f;
        DisplaySettings->ChromaticRadialFalloff    = CombinedChromaticRad;
        DisplaySettings->FilmGrainAmount           = ActiveFilmGrain   ? CombinedGrainAmt     : 0.0f;
        DisplaySettings->FilmGrainSize             = CombinedGrainSize;
        DisplaySettings->FilmGrainColor            = CombinedGrainCol;
        DisplaySettings->FilmGrainLumaWeight       = CombinedGrainLuma;
        DisplaySettings->LensDistortionK1          = ActiveDistortion  ? CombinedDistortK1    : 0.0f;
        DisplaySettings->LensDistortionScale       = ActiveDistortion  ? CombinedDistortScale : 1.0f;
        DisplaySettings->ScanlinesAmount           = ActiveScanlines   ? CombinedScanAmt      : 0.0f;
        DisplaySettings->ScanlinesDensity          = CombinedScanDensity;
        DisplaySettings->SharpenAmount             = ActiveSharpen     ? CombinedSharpAmt     : 0.0f;
        DisplaySettings->SharpenRadius             = CombinedSharpRadius;
        DisplaySettings->SharpenThreshold          = CombinedSharpThresh;
        DisplaySettings->HeatShimmerAmount         = ActiveHeatShimmer ? CombinedShimmerAmt   : 0.0f;
        DisplaySettings->HeatShimmerSpeed          = CombinedShimmerSpd;
        DisplaySettings->HeatShimmerScale          = CombinedShimmerScl;
        DisplaySettings->GlitchAmount              = ActiveGlitch      ? CombinedGlitchAmt    : 0.0f;
        DisplaySettings->GlitchBlockSize           = CombinedGlitchBlock;
        DisplaySettings->GlitchColorSplit          = CombinedGlitchSplit;
        DisplaySettings->RainbowIntensity          = ActiveRainbow     ? CombinedRainbowInt   : 0.0f;
        DisplaySettings->RainbowSecondaryStrength  = CombinedRainbowSec;

        // Apply active Motion Blur component into ViewportDisplaySettings -> GPU MotionBlurPostEntry
        if (ActiveMotionBlur)
        {
            DisplaySettings->MotionBlurEnabled             = true;
            DisplaySettings->MotionBlurStyleIndex          = std::min(2u, CombinedMotionBlur.StyleIndex);
            DisplaySettings->MotionBlurShutterAngleDeg     = std::clamp(CombinedMotionBlur.ShutterAngleDegrees, 1.0f, 360.0f);
            DisplaySettings->MotionBlurIntensity           = std::clamp(CombinedMotionBlur.VelocityScale, 0.0f, 2.5f);
            DisplaySettings->MotionBlurMaxRadiusPx         = std::clamp(CombinedMotionBlur.MaxSampleRadiusPx, 2.0f, 48.0f);
            DisplaySettings->MotionBlurSampleCount         = std::clamp(CombinedMotionBlur.SampleCount, 4u, 16u);
            DisplaySettings->MotionBlurDirectionalAngleRad = CombinedMotionBlur.DirectionalAngleDeg * Frontier::Constants::DegToRadFloat;
        }
        else
        {
            DisplaySettings->MotionBlurEnabled = false;
        }
    }
}

void InspectorInstanceRegister::SyncCameraSettingsToDisplay(
    const CameraSettingsData& Data,
    ViewportDisplaySettings*  DisplaySettings) noexcept
{
    if (DisplaySettings == nullptr) return;

    switch (Data.RendererIndex)
    {
        case 0u: DisplaySettings->RenderEngineIndex = 1u; break; // WorldRenderEngine::OpenPbrDirect
        case 1u: DisplaySettings->RenderEngineIndex = 2u; break; // WorldRenderEngine::SurfelGi
        case 2u: DisplaySettings->RenderEngineIndex = 3u + std::min<uint32_t>(Data.RayTracerIndex, 2u); break; // 3=CWBVH8 GI, 4=PT Realtime, 5=PT Final
        default: DisplaySettings->RenderEngineIndex = 0u; break; // WorldRenderEngine::MatCap
    }

    DisplaySettings->QualityTier             = std::min<uint32_t>(Data.QualityTierIndex, 4u);
    DisplaySettings->ShadowAlgorithmIndex    = (Data.RendererIndex == 2u) ? std::min<uint32_t>(Data.RayShadowIndex, 4u) : std::min<uint32_t>(Data.PbrShadowIndex, 4u);
    DisplaySettings->SmrtShadowRays          = static_cast<uint32_t>(std::clamp(std::lround(Data.SmrtShadowRays), 1l, 8l));
    DisplaySettings->SmrtMarchSteps          = static_cast<uint32_t>(std::clamp(std::lround(Data.SmrtMarchSteps), 4l, 16l));
    DisplaySettings->SurfelGiTierIndex        = std::min<uint32_t>(Data.SurfelGiTierIndex, 2u);
    DisplaySettings->GiCandidateIndex         = std::min<uint32_t>(Data.GiCandidateIndex, 1u);
    DisplaySettings->SurfelGiRenderMode       = std::min<uint32_t>(Data.SurfelGiRenderMode, 8u);
    DisplaySettings->SurfelFreezeRadiosity    = Data.SurfelFreezeRadiosity;
    DisplaySettings->SurfelContactRayEnabled  = Data.SurfelContactRayEnabled;
    DisplaySettings->SurfelContactRayRangeM   = std::clamp(Data.SurfelContactRayRangeM, 0.0f, 1.5f);
    DisplaySettings->SurfelDynamicSceneMode   = Data.SurfelDynamicSceneMode;
    DisplaySettings->SurfelReflectionStrength = std::clamp(Data.SurfelReflectionStrength, 0.0f, 2.0f);
    DisplaySettings->SurfelShadowSoftness     = std::clamp(Data.SurfelShadowSoftness, 0.2f, 2.5f);
    DisplaySettings->SurfelSplitRatio         = std::clamp(Data.SurfelSplitRatio, 0.05f, 0.95f);
    DisplaySettings->SurfelLodDetail          = std::clamp(Data.SurfelLodDetail, 0.25f, 2.0f);
    DisplaySettings->SurfelBaseSpacingM       = std::clamp(Data.SurfelBaseSpacingM, 0.10f, 0.60f);
    DisplaySettings->SurfelGiIntensity        = std::clamp(Data.SurfelGiIntensity, 0.0f, 2.5f);
    DisplaySettings->SurfelMaxTraceDistanceM  = std::clamp(Data.SurfelMaxTraceDistanceM, 4.0f, 64.0f);
    DisplaySettings->EmissiveShadowRayBudget = static_cast<uint32_t>(std::clamp(std::lround(Data.EmissiveShadowRayBudget), 1l, 8l));
    DisplaySettings->MatcapChannelIndex      = std::min<uint32_t>(Data.MatcapChannelIndex, 3u);
    DisplaySettings->MatcapShadowIndex       = std::min<uint32_t>(Data.MatcapShadowIndex, 2u);
    DisplaySettings->MatcapCavityEnabled     = Data.MatcapCavityEnabled;
    DisplaySettings->MatcapCavityStrength    = std::clamp(Data.MatcapCavityStrength, 0.0f, 2.0f);
    DisplaySettings->MatcapRimGain           = std::clamp(Data.MatcapRimGain, 0.0f, 1.0f);
    DisplaySettings->ReflectionsEnabled      = (Data.RendererIndex == 2u) ? Data.RayReflectionsEnabled : Data.PbrReflectionsEnabled;
    DisplaySettings->ReflectionSourceIndex   = std::min<uint32_t>(Data.ReflectionSourceIndex, 1u);
    DisplaySettings->RaytracingEnabled       = Data.RaytracingEnabled;
    DisplaySettings->HiZGtaoEnabled          = Data.HiZGtaoEnabled;
    DisplaySettings->HiZGtaoStrength         = std::clamp(Data.HiZGtaoStrength, 0.0f, 2.0f);
    DisplaySettings->HiZGtaoSliceCount       = static_cast<uint32_t>(std::clamp(std::lround(Data.HiZGtaoSliceCount), 2l, 8l));
    DisplaySettings->HiZGtaoStepsPerSide     = static_cast<uint32_t>(std::clamp(std::lround(Data.HiZGtaoStepsPerSide), 2l, 8l));
    DisplaySettings->HiZGtaoSearchRadiusM    = std::clamp(Data.HiZGtaoSearchRadiusM, 0.25f, 3.0f);
    DisplaySettings->PathTraceBatchSpp       = static_cast<uint32_t>(std::clamp(std::lround(Data.PathTraceBatchSpp), 1l, 8l));
    DisplaySettings->PathTraceTargetSpp      = static_cast<uint32_t>(std::clamp(std::lround(Data.PathTraceTargetSpp), 0l, 2048l));
    DisplaySettings->PathTraceMaxBounces     = static_cast<uint32_t>(std::clamp(std::lround(Data.PathTraceMaxBounces), 1l, 8l));
    DisplaySettings->RenderScalePercent      = std::clamp(Data.RenderScalePercent, 50.0f, 200.0f);
    DisplaySettings->TraceResolutionIndex    = std::min<uint32_t>(Data.TraceResolutionIndex, 2u);
    DisplaySettings->SkyFillGain             = std::clamp((Data.RendererIndex == 1u) ? Data.SurfelFillGain : Data.PbrFillGain, 0.0f, 3.0f);
    DisplaySettings->ExposureGain            = std::clamp(Data.ExposureGain, 0.1f, 4.0f);
    DisplaySettings->AntiAliasingEnabled     = Data.SpatialAntiAliasing;
    DisplaySettings->ClusterLodEnabled       = Data.ClusterLodEnabled;
    DisplaySettings->ClusterLodPixelError    = std::clamp(Data.ClusterLodPixelError, 0.25f, 8.0f);
    DisplaySettings->ClusterForcedLodLevel   = std::clamp(Data.ClusterForcedLodLevel, -1, 3);
    DisplaySettings->ClusterWireframeOverlay = Data.ClusterWireframeOverlay;
    DisplaySettings->DebugChannelIndex       = std::min<uint32_t>(Data.DebugChannelIndex, 37u);
}

std::string InspectorInstanceRegister::ResolveEnclosingBreadcrumb(
    const OutlinerPanel& Outliner,
    OutlinerSlotToken    EntryToken)
{
    const OutlinerRecordEntry* Current = Outliner.FindEntry(EntryToken);
    if (Current == nullptr) return "Inspector / Scene";

    std::vector<std::string> Chain;
    OutlinerSlotToken Walk = Current->EnclosingToken;
    for (uint32_t Guard = 0u; Guard < 12u && Walk.Valid(); ++Guard)
    {
        const OutlinerRecordEntry* Enclosing = Outliner.FindEntry(Walk);
        if (Enclosing == nullptr) break;
        Chain.push_back(Enclosing->Title);
        Walk = Enclosing->EnclosingToken;
    }

    if (Chain.empty()) return "Inspector / Scene";
    std::string Breadcrumb = "Inspector";
    for (auto It = Chain.rbegin(); It != Chain.rend(); ++It)
    {
        Breadcrumb += " / ";
        Breadcrumb += *It;
    }
    return Breadcrumb;
}

} // namespace Frontier
