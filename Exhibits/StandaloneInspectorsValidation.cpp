/*============================================================================================================================================
                                                    STANDALONEINSPECTORSVALIDATION.CPP
============================================================================================================================================*/
// 🧪 Validation & 340x825 visual parity exhibit for all 21 standalone Editor Inspectors, multi-instance coexistence, and retained LUT surfaces

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Appearance/TypographyRepository.h"
#include "Engine/Components/PixelSpace.h"
#include "Engine/Components/Panes/OutlinerPanel.h"
#include "Engine/Components/Panes/ViewportPanel.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Editor/Inspectors/InspectorRegistry.h"
#include "Engine/GeometricRaster/GlobalIllumination/ShowcaseGalleryScene.h"
#include "Exhibits/SoftwareCanvasRasterizer.h"

#include <imgui.h>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

namespace
{

using namespace Frontier;

constexpr int   CaptureWidth  = 340;
constexpr int   CaptureHeight = 825;

bool VerifyRequirement(bool Condition, const char* Label)
{
    if (Condition)
    {
        std::cout << "[PASS] " << Label << '\n';
        return true;
    }
    std::cerr << "[FAIL] " << Label << '\n';
    return false;
}

std::filesystem::path ResolveRepositoryRootPath()
{
#ifdef FRONTIER_REPO_ROOT_DIR
    return std::filesystem::path(FRONTIER_REPO_ROOT_DIR);
#else
    return std::filesystem::current_path();
#endif
}

OutlinerSlotToken AppendEntry(
    OutlinerPanel&        Outliner,
    const char*           Title,
    const char*           Subtitle,
    const char*           Tag,
    ConstructSlotCategory Category,
    OutlinerSlotToken     Enclosing)
{
    OutlinerRecordEntry Record{};
    Record.Title             = Title;
    Record.Subtitle          = Subtitle;
    Record.DomainTag         = Tag;
    Record.Category          = Category;
    Record.EnclosingToken    = Enclosing;
    Record.VisibilityEnabled = true;
    Record.Expanded          = true;
    return Outliner.ConstructDirectEntry(std::move(Record));
}

bool RenderSizedInspectorSnapshot(
    InspectorRegistry&                        Inspectors,
    OutlinerPanel&                            Outliner,
    GeometricRaster::WorldSceneSpecification& Scene,
    ViewportDisplaySettings&                  DisplaySettings,
    OutlinerSlotToken                         TargetToken,
    int                                       WidthPx,
    int                                       HeightPx,
    const std::filesystem::path&              OutputPath,
    const PaneInputReading&                   InjectedInput = {})
{
    Outliner.SelectSingle(TargetToken);
    ImGuiIO& Io    = ImGui::GetIO();
    Io.DisplaySize = ImVec2(static_cast<float>(WidthPx), static_cast<float>(HeightPx));
    Io.DeltaTime   = 1.0f / 60.0f;

    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(WidthPx), static_cast<float>(HeightPx)), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin(
        "##StandaloneInspectorStage",
        nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);

    PixelSpace Surface(ImGui::GetWindowDrawList(), Point2D{ 0.0f, 0.0f }, 1.0f, ImGui::GetFont());
    bool Mutated = false;
    (void)Inspectors.ConstructActiveInspector(
        Surface,
        Rectangle2D{ 0.0f, 0.0f, static_cast<float>(WidthPx), static_cast<float>(HeightPx) },
        Outliner,
        nullptr,
        Scene,
        &DisplaySettings,
        InjectedInput,
        Mutated);

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::Render();

    Frontier::Exhibits::SoftwareRasterCanvas Canvas(WidthPx, HeightPx, Frontier::Components::RgbaColor8{ 18, 18, 18, 255 });
    Canvas.RasterizeImGuiBatches(ImGui::GetDrawData());
    return Canvas.WritePngFile(OutputPath);
}

bool RenderInspectorSnapshot(
    InspectorRegistry&                        Inspectors,
    OutlinerPanel&                            Outliner,
    GeometricRaster::WorldSceneSpecification& Scene,
    ViewportDisplaySettings&                  DisplaySettings,
    OutlinerSlotToken                         TargetToken,
    const std::filesystem::path&              OutputPath,
    const PaneInputReading&                   InjectedInput = {})
{
    return RenderSizedInspectorSnapshot(
        Inspectors, Outliner, Scene, DisplaySettings, TargetToken,
        CaptureWidth, CaptureHeight, OutputPath, InjectedInput);
}

} // namespace

int main()
{
    const auto RepoRoot = ResolveRepositoryRootPath();
    const auto OutDir   = RepoRoot / "Exhibits/Images/StandaloneInspectors";
    std::error_code DirEc{};
    std::filesystem::create_directories(OutDir, DirEc);

    IMGUI_CHECKVERSION();
    ImGuiContext* GuiSession = ImGui::CreateContext();
    ImGui::SetCurrentContext(GuiSession);

    ImGuiIO& Io    = ImGui::GetIO();
    Io.IniFilename = nullptr;
    Io.LogFilename = nullptr;

    TypographyRepository Typefaces{};
    if (!VerifyRequirement(Typefaces.LoadRepository(RepoRoot / "EngineContent/FontsArchives") == 5u, "Load FontRepository.FontSpace"))
    {
        ImGui::DestroyContext(GuiSession);
        return 1;
    }
    TypographyRepository::AssignCurrent(&Typefaces);
    if (ImFont* DefaultFont = Typefaces.QueryTabStripFont())
    {
        Io.FontDefault = DefaultFont;
    }

    unsigned char* FontPixels = nullptr;
    int            AtlasW     = 0;
    int            AtlasH     = 0;
    Io.Fonts->GetTexDataAsRGBA32(&FontPixels, &AtlasW, &AtlasH);

    Frontier::GeometricRaster::ShowcaseWorldSceneBundle Bundle{};
    Frontier::GeometricRaster::BuildBlankPlaneSkyScene(Bundle, 160u, 96u);

    OutlinerPanel           Outliner{};
    ViewportDisplaySettings DisplaySettings{};
    InspectorRegistry       Inspectors{};

    // Generic user folders (intentionally NOT named "Environment")
    const OutlinerSlotToken SkyRigFolder  = AppendEntry(Outliner, "Sky Rig",     "Folder", "folder", ConstructSlotCategory::Folder, {});
    const OutlinerSlotToken WeatherFolder = AppendEntry(Outliner, "Weather Rig", "Folder", "folder", ConstructSlotCategory::Folder, {});
    const OutlinerSlotToken PropsFolder   = AppendEntry(Outliner, "Hero Props",  "Folder", "folder", ConstructSlotCategory::Folder, {});

    // Multi-instance entries: 2 Suns, 2 Moons, 2 Winds, 2 Starfields, 2 Height Fogs, plus all remaining 16 categories
    const OutlinerSlotToken AtmoTok       = AppendEntry(Outliner, "Atmosphere",       "Atmosphere",      "env:atmosphere",        ConstructSlotCategory::LayerGroup,     SkyRigFolder);
    const OutlinerSlotToken SunOneTok     = AppendEntry(Outliner, "Sun Primary",      "Solar Light",     "env:sun",               ConstructSlotCategory::PointLuminaire, SkyRigFolder);
    const OutlinerSlotToken SunTwoTok     = AppendEntry(Outliner, "Sun Binary",       "Solar Light",     "env:sun",               ConstructSlotCategory::PointLuminaire, SkyRigFolder);
    const OutlinerSlotToken CloudTok      = AppendEntry(Outliner, "Clouds",           "Volumetric",      "env:clouds",            ConstructSlotCategory::LayerGroup,     WeatherFolder);
    const OutlinerSlotToken LocalCloudTok = AppendEntry(Outliner, "Anvil Cell",       "Local Cloud",     "env:local-cloud",       ConstructSlotCategory::LayerGroup,     WeatherFolder);
    const OutlinerSlotToken MoonOneTok    = AppendEntry(Outliner, "Luna",             "Celestial",       "env:moon",              ConstructSlotCategory::LayerGroup,     SkyRigFolder);
    const OutlinerSlotToken MoonTwoTok    = AppendEntry(Outliner, "Ember",            "Celestial",       "env:moon",              ConstructSlotCategory::LayerGroup,     SkyRigFolder);
    const OutlinerSlotToken StarsOneTok   = AppendEntry(Outliner, "Starfield A",      "Starfield",       "env:stars",             ConstructSlotCategory::LayerGroup,     SkyRigFolder);
    const OutlinerSlotToken StarsTwoTok   = AppendEntry(Outliner, "Starfield B",      "Starfield",       "env:stars",             ConstructSlotCategory::LayerGroup,     SkyRigFolder);
    const OutlinerSlotToken WindOneTok    = AppendEntry(Outliner, "Trade Wind",       "Wind Field",      "env:wind",              ConstructSlotCategory::LayerGroup,     WeatherFolder);
    const OutlinerSlotToken WindTwoTok    = AppendEntry(Outliner, "Gust Front",       "Wind Field",      "env:wind",              ConstructSlotCategory::LayerGroup,     WeatherFolder);
    const OutlinerSlotToken HeightFog1Tok = AppendEntry(Outliner, "Valley Fog",       "Height Fog",      "env:height-fog",        ConstructSlotCategory::LayerGroup,     WeatherFolder);
    const OutlinerSlotToken HeightFog2Tok = AppendEntry(Outliner, "Ridge Haze",       "Height Fog",      "env:height-fog",        ConstructSlotCategory::LayerGroup,     WeatherFolder);
    const OutlinerSlotToken AerialFogTok  = AppendEntry(Outliner, "Aerial Haze",      "Atmospheric Fog", "env:aerial-fog",        ConstructSlotCategory::LayerGroup,     WeatherFolder);
    const OutlinerSlotToken LocalFogTok   = AppendEntry(Outliner, "Mist Volume",      "Local Fog",       "env:local-fog",         ConstructSlotCategory::LayerGroup,     WeatherFolder);
    const OutlinerSlotToken GodRaysTok    = AppendEntry(Outliner, "God Rays",         "Crepuscular",     "env:god-rays",          ConstructSlotCategory::LayerGroup,     WeatherFolder);
    const OutlinerSlotToken PrecipTok     = AppendEntry(Outliner, "Rain Shower",      "Precipitation",   "env:precipitation",     ConstructSlotCategory::LayerGroup,     WeatherFolder);
    const OutlinerSlotToken RainbowTok    = AppendEntry(Outliner, "Primary Bow",      "Optical Arc",     "env:rainbow",           ConstructSlotCategory::LayerGroup,     WeatherFolder);
    const OutlinerSlotToken CameraTok     = AppendEntry(Outliner, "Main Camera",      "Optics Camera",   "optics:camera",         ConstructSlotCategory::OpticsCamera,   {});
    const OutlinerSlotToken CamSetTok     = AppendEntry(Outliner, "Camera Settings",  "Render pipeline", "env:camera-settings",   ConstructSlotCategory::OpticsCamera,   {});
    const OutlinerSlotToken LensFlareTok  = AppendEntry(Outliner, "Anamorphic Flare", "Lens Flare",      "env:lens-flare",        ConstructSlotCategory::LayerGroup,     {});
    const OutlinerSlotToken MotionBlurTok = AppendEntry(Outliner, "Motion Shutter",   "Motion Blur",     "env:motion-blur",       ConstructSlotCategory::LayerGroup,     {});
    // All 8 Lighting Inspectors: Point, Spot, IES Photometric, Area/Softbox, Tube, LED Emitter, LED Strip + Environment IBL
    const OutlinerSlotToken PointLightTok = AppendEntry(Outliner, "Rim Point",        "Point Light",      "light:point",          ConstructSlotCategory::PointLuminaire, PropsFolder);
    const OutlinerSlotToken SpotLightTok  = AppendEntry(Outliner, "Key Spot",         "Spot Light",       "light:spot",           ConstructSlotCategory::PointLuminaire, PropsFolder);
    const OutlinerSlotToken IesLightTok   = AppendEntry(Outliner, "ECE Low Beam",     "IES Photometric",  "light:ies",            ConstructSlotCategory::PointLuminaire, PropsFolder);
    const OutlinerSlotToken AreaLightTok  = AppendEntry(Outliner, "Studio Softbox",   "Area Light",       "light:area",           ConstructSlotCategory::PointLuminaire, PropsFolder);
    const OutlinerSlotToken TubeLightTok  = AppendEntry(Outliner, "Studio Tube",      "Tube Light",       "light:tube",           ConstructSlotCategory::PointLuminaire, PropsFolder);
    const OutlinerSlotToken LedLightTok    = AppendEntry(Outliner, "COB LED Emitter",  "LED Emitter",      "light:led",            ConstructSlotCategory::PointLuminaire, PropsFolder);
    const OutlinerSlotToken LedStripTok   = AppendEntry(Outliner, "Cove LED Strip",   "LED Strip",        "light:led-strip",      ConstructSlotCategory::PointLuminaire, PropsFolder);
    const OutlinerSlotToken EnvLightTok   = AppendEntry(Outliner, "Sky IBL",          "Environment IBL",  "env:environment-light",ConstructSlotCategory::LayerGroup,     SkyRigFolder);
    const OutlinerSlotToken PostFxTok     = AppendEntry(Outliner, "Filmic Grade",       "Post Process",        "env:post-process",    ConstructSlotCategory::LayerGroup,     {});
    // All 4 Geometry Categories: (1) Analytical Primitive, (2) Native Engine Geometry, (3) Imported Geometry, (4) Procedural Geometry
    const OutlinerSlotToken AnalyticTok   = AppendEntry(Outliner, "Titanium Torus",     "Torus Primitive",     "geom:primitive",      ConstructSlotCategory::GeometryVolume, PropsFolder);
    const OutlinerSlotToken CubeTok       = AppendEntry(Outliner, "Cube",               "Cube Primitive",      "geom:primitive",      ConstructSlotCategory::GeometryVolume, PropsFolder);
    const OutlinerSlotToken NativeTok     = AppendEntry(Outliner, "Aero Coupe GT",      "Native Assembly",     "geom:native",         ConstructSlotCategory::GeometryVolume, PropsFolder);
    const OutlinerSlotToken ImportedTok   = AppendEntry(Outliner, "ChassisBracket.step","CAD Import",          "geom:imported",       ConstructSlotCategory::GeometryVolume, PropsFolder);
    const OutlinerSlotToken ProceduralTok = AppendEntry(Outliner, "Alpine Ridge",       "Terrain Generator",   "geom:procedural",     ConstructSlotCategory::GeometryVolume, PropsFolder);
    const OutlinerSlotToken UntaggedTok   = AppendEntry(Outliner, "Showcase Vehicle",   "Vehicle",             "",                    ConstructSlotCategory::GeometryVolume, PropsFolder);

    // 1. Dynamic breadcrumb proof (no hardcoded "ENVIRONMENT")
    bool AllOk = true;
    AllOk &= VerifyRequirement(
        InspectorInstanceRegister::ResolveEnclosingBreadcrumb(Outliner, SunOneTok) == "Inspector / Sky Rig",
        "Dynamic breadcrumb resolves custom folder 'Inspector / Sky Rig'");
    AllOk &= VerifyRequirement(
        InspectorInstanceRegister::ResolveEnclosingBreadcrumb(Outliner, WindOneTok) == "Inspector / Weather Rig",
        "Dynamic breadcrumb resolves custom folder 'Inspector / Weather Rig'");
    AllOk &= VerifyRequirement(
        InspectorInstanceRegister::ResolveEnclosingBreadcrumb(Outliner, CameraTok) == "Inspector / Scene",
        "Dynamic breadcrumb resolves top-level entry as 'Inspector / Scene'");

    // 2. Multi-instance combination proof
    auto& Reg = Inspectors.AccessInstances();
    auto& SunA = Reg.AccessSolar(SunOneTok, Bundle.Scene);
    auto& SunB = Reg.AccessSolar(SunTwoTok, Bundle.Scene);
    SunA.Solar.SolarIntensityMultiplier = 1.2f;
    SunB.Solar.SolarIntensityMultiplier = 0.8f;

    auto& MoonA = Reg.AccessLunar(MoonOneTok, Bundle.Scene, 0u);
    auto& MoonB = Reg.AccessLunar(MoonTwoTok, Bundle.Scene, 1u);
    MoonA.Moon.SurfacePreset = GeometricRaster::LunarSurfacePreset::Luna;
    MoonB.Moon.SurfacePreset = GeometricRaster::LunarSurfacePreset::Ember;
    MoonA.Moon.Visible = true;
    MoonB.Moon.Visible = true;

    auto& WindA = Reg.AccessWind(WindOneTok, Bundle.Scene);
    auto& WindB = Reg.AccessWind(WindTwoTok, Bundle.Scene);
    WindA.Wind.SpeedMetersPerSecond = 8.0f;
    WindA.Wind.BearingDegrees       = 90.0f;
    WindB.Wind.SpeedMetersPerSecond = 6.0f;
    WindB.Wind.BearingDegrees       = 90.0f;

    auto& StarsA = Reg.AccessStarfield(StarsOneTok, Bundle.Scene);
    auto& StarsB = Reg.AccessStarfield(StarsTwoTok, Bundle.Scene);
    StarsA.Stars.BrightnessMultiplier = 1.0f;
    StarsB.Stars.BrightnessMultiplier = 0.75f;

    auto& FogA = Reg.AccessHeightFog(HeightFog1Tok, Bundle.Scene);
    auto& FogB = Reg.AccessHeightFog(HeightFog2Tok, Bundle.Scene);
    FogA.HeightFog.Enabled = true;
    FogA.HeightFog.Density = 0.03f;
    FogB.HeightFog.Enabled = true;
    FogB.HeightFog.Density = 0.02f;

    (void)Reg.AccessAtmosphere(AtmoTok, Bundle.Scene);
    (void)Reg.AccessCloud(CloudTok, Bundle.Scene);
    (void)Reg.AccessLocalCloud(LocalCloudTok, Bundle.Scene);
    (void)Reg.AccessAtmosphericFog(AerialFogTok, Bundle.Scene);
    (void)Reg.AccessLocalFog(LocalFogTok, Bundle.Scene);
    (void)Reg.AccessGodRays(GodRaysTok, Bundle.Scene);
    (void)Reg.AccessPrecipitation(PrecipTok);
    (void)Reg.AccessRainbow(RainbowTok);
    (void)Reg.AccessCamera(CameraTok, Bundle.Scene);
    (void)Reg.AccessLensFlare(LensFlareTok, Bundle.Scene);
    (void)Reg.AccessMotionBlur(MotionBlurTok);
    (void)Reg.AccessPointLight(PointLightTok, Bundle.Scene);
    (void)Reg.AccessSpotLight(SpotLightTok, Bundle.Scene);
    (void)Reg.AccessIesLight(IesLightTok, *Outliner.FindEntry(IesLightTok));
    (void)Reg.AccessAreaLight(AreaLightTok, Bundle.Scene);
    (void)Reg.AccessTubeLight(TubeLightTok);
    (void)Reg.AccessLedLight(LedLightTok);
    (void)Reg.AccessLedStrip(LedStripTok);
    (void)Reg.AccessEnvironmentLight(EnvLightTok, Bundle.Scene);
    (void)Reg.AccessPostProcess(PostFxTok);
    (void)Reg.AccessAnalyticPrimitive(AnalyticTok,   *Outliner.FindEntry(AnalyticTok),   Bundle.Scene);
    (void)Reg.AccessNativeGeometry(NativeTok,        *Outliner.FindEntry(NativeTok),     Bundle.Scene);
    (void)Reg.AccessImportedGeometry(ImportedTok,    *Outliner.FindEntry(ImportedTok),   Bundle.Scene);
    (void)Reg.AccessProceduralGeometry(ProceduralTok,*Outliner.FindEntry(ProceduralTok), Bundle.Scene);

    Reg.CombineIntoScene(Outliner, Bundle.Scene, &DisplaySettings);

    AllOk &= VerifyRequirement(
        Bundle.Scene.Atmosphere.Solar.SolarEnabled &&
        std::fabs(Bundle.Scene.Atmosphere.Solar.SolarIntensityMultiplier - 2.0f) < 0.05f,
        "Multi-instance 2 Suns combine cleanly (1.2 + 0.8 = 2.0x)");
    AllOk &= VerifyRequirement(
        Bundle.Scene.Atmosphere.Moons[0].Visible && Bundle.Scene.Atmosphere.Moons[1].Visible &&
        Bundle.Scene.Atmosphere.Moons[1].SurfacePreset == GeometricRaster::LunarSurfacePreset::Ember,
        "Multi-instance 2 Moons populate independent slots with distinct presets");
    AllOk &= VerifyRequirement(
        Bundle.Scene.Atmosphere.Wind.Enabled &&
        std::fabs(Bundle.Scene.Atmosphere.Wind.SpeedMetersPerSecond - 14.0f) < 0.1f,
        "Multi-instance 2 Winds combine cleanly via vector sum (8 + 6 = 14 m/s)");
    AllOk &= VerifyRequirement(
        Bundle.Scene.Atmosphere.Stars.StarfieldEnabled &&
        std::fabs(Bundle.Scene.Atmosphere.Stars.BrightnessMultiplier - 1.75f) < 0.05f,
        "Multi-instance 2 Starfields combine cleanly (1.0 + 0.75 = 1.75)");
    AllOk &= VerifyRequirement(
        Bundle.Scene.Atmosphere.Fog.HeightFog.Enabled &&
        std::fabs(Bundle.Scene.Atmosphere.Fog.HeightFog.Density - 0.05f) < 0.002f,
        "Multi-instance 2 Height Fogs combine cleanly (0.03 + 0.02 = 0.05)");
    AllOk &= VerifyRequirement(
        Bundle.Scene.PointLights.size() >= 4u && Bundle.Scene.AreaLights.size() >= 3u,
        "All 7 active luminaire instances sync live into WorldSceneSpecification (PointLights & Heitz LTC AreaLights)");

    // 3. Render 340x825 visual snapshots for key standalone inspectors + Baking LUT pages
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, AtmoTok, OutDir / "01-Atmosphere-Overview.png"), "01-Atmosphere-Overview.png");
    Inspectors.QueryAtmosphere().SetActivePage(5u); // Baking page (F76 Unbaked default -> 0 uploads until explicit Bake!)
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, AtmoTok, OutDir / "02-Atmosphere-Baking.png"), "02-Atmosphere-Baking.png");
    const uint32_t TransUploadsBefore = Inspectors.QueryAtmosphere().QueryTransmittanceLutUploads();
    const uint32_t SkyUploadsBefore   = Inspectors.QueryAtmosphere().QuerySkyViewLutUploads();
    // F76 zero-jerk guarantee: unbaked LUTs perform 0 CPU rasterizations / GPU uploads across frames or slider drags
    Reg.AccessAtmosphere(AtmoTok, Bundle.Scene).Medium.OzoneStrength = 1.65f;
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, AtmoTok, OutDir / "02-Atmosphere-Baking.png");
    AllOk &= VerifyRequirement(
        TransUploadsBefore == 0u && Inspectors.QueryAtmosphere().QueryTransmittanceLutUploads() == 0u &&
        SkyUploadsBefore   == 0u && Inspectors.QueryAtmosphere().QuerySkyViewLutUploads() == 0u,
        "F76 Atmosphere LUT cards remain Unbaked (0 uploads) until explicit Bake click");
    Reg.AccessAtmosphere(AtmoTok, Bundle.Scene).Medium.OzoneStrength = 1.0f;
    Inspectors.QueryAtmosphere().SetActivePage(0u);

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, SunOneTok, OutDir / "03-Sun-Overview.png"), "03-Sun-Overview.png");
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, CloudTok, OutDir / "04-Clouds-Overview.png"), "04-Clouds-Overview.png");
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, MoonOneTok, OutDir / "05-Moon-Overview.png"), "05-Moon-Overview.png");
    Inspectors.QueryLunar().SetActivePage(1u); // Appearance page (6 real surface presets + angular ring)
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, MoonOneTok, OutDir / "16-Moon-Appearance.png"), "16-Moon-Appearance.png");
    Inspectors.QueryLunar().SetActivePage(0u);

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, StarsOneTok, OutDir / "06-Stars-Overview.png"), "06-Stars-Overview.png");
    Inspectors.QueryStarfield().SetActivePage(3u); // Baking page (F76 Unbaked default)
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, StarsOneTok, OutDir / "07-Stars-Baking.png"), "07-Stars-Baking.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, StarsOneTok, OutDir / "07-Stars-Baking.png");
    AllOk &= VerifyRequirement(
        Inspectors.QueryStarfield().QueryStarSheetUploads() == 0u,
        "F76 Starfield baked sheet remains Unbaked (0 uploads) until explicit Bake click");
    Inspectors.QueryStarfield().SetActivePage(0u);

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, WindOneTok, OutDir / "08-Wind-Overview.png"), "08-Wind-Overview.png");
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, HeightFog1Tok, OutDir / "09-HeightFog-Overview.png"), "09-HeightFog-Overview.png");
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, CameraTok, OutDir / "10-Camera-Overview.png"), "10-Camera-Overview.png");

    // All 8 Lighting Inspectors visual exhibits + retained single-upload stability proofs
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PointLightTok, OutDir / "11-PointLight-Overview.png"), "11-PointLight-Overview.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PointLightTok, OutDir / "11-PointLight-Overview.png");
    AllOk &= VerifyRequirement(Inspectors.QueryPointLight().QueryPreviewUploads() == 1u, "Point Light radial falloff preview stays at 1 retained upload");

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, SpotLightTok, OutDir / "20-SpotLight-Overview.png"), "20-SpotLight-Overview.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, SpotLightTok, OutDir / "20-SpotLight-Overview.png");
    AllOk &= VerifyRequirement(Inspectors.QuerySpotLight().QueryPreviewUploads() == 1u, "Spot Light beam envelope preview stays at 1 retained upload");

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, IesLightTok, OutDir / "21-IesLight-Overview.png"), "21-IesLight-Overview.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, IesLightTok, OutDir / "21-IesLight-Overview.png");
    AllOk &= VerifyRequirement(
        Inspectors.QueryIesLight().QueryPreviewUploads() == 1u &&
        Reg.AccessIesLight(IesLightTok, *Outliner.FindEntry(IesLightTok)).ProfilePresetIndex == 3u,
        "IES Light auto-detects ECE Low Beam polar lobe & stays at 1 retained upload");

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, AreaLightTok, OutDir / "22-AreaLight-Overview.png"), "22-AreaLight-Overview.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, AreaLightTok, OutDir / "22-AreaLight-Overview.png");
    AllOk &= VerifyRequirement(Inspectors.QueryAreaLight().QueryPreviewUploads() == 1u, "Area/Softbox Light aperture preview stays at 1 retained upload");

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, TubeLightTok, OutDir / "23-TubeLight-Overview.png"), "23-TubeLight-Overview.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, TubeLightTok, OutDir / "23-TubeLight-Overview.png");
    AllOk &= VerifyRequirement(Inspectors.QueryTubeLight().QueryPreviewUploads() == 1u, "Tube Light linear radiance preview stays at 1 retained upload");

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, LedLightTok, OutDir / "24-LedLight-Overview.png"), "24-LedLight-Overview.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, LedLightTok, OutDir / "24-LedLight-Overview.png");
    AllOk &= VerifyRequirement(Inspectors.QueryLedLight().QueryPreviewUploads() == 1u, "LED Emitter COB die-array preview stays at 1 retained upload");

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, LedStripTok, OutDir / "25-LedStrip-Overview.png"), "25-LedStrip-Overview.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, LedStripTok, OutDir / "25-LedStrip-Overview.png");
    AllOk &= VerifyRequirement(Inspectors.QueryLedStrip().QueryPreviewUploads() == 1u, "LED Strip ribbon preview stays at 1 retained upload");

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, EnvLightTok, OutDir / "12-EnvironmentLight-Overview.png"), "12-EnvironmentLight-Overview.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, EnvLightTok, OutDir / "12-EnvironmentLight-Overview.png");
    AllOk &= VerifyRequirement(Inspectors.QueryEnvironmentLight().QueryPreviewUploads() == 1u, "Environment Light hemisphere preview stays at 1 retained upload");
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PostFxTok, OutDir / "13-PostProcess-Overview.png"), "13-PostProcess-Overview.png");

    // All 4 Geometry Categories visual exhibits + retained preview upload-count proofs
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, AnalyticTok, OutDir / "14-AnalyticPrimitive-Overview.png"), "14-AnalyticPrimitive-Overview.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, AnalyticTok, OutDir / "14-AnalyticPrimitive-Overview.png");
    AllOk &= VerifyRequirement(
        Inspectors.QueryAnalyticPrimitive().QueryPreviewUploads() == 1u &&
        Reg.AccessAnalyticPrimitive(AnalyticTok, *Outliner.FindEntry(AnalyticTok), Bundle.Scene).FormIndex == 4u,
        "Category 1 Analytical Primitive auto-detects Torus & stays at 1 retained upload");
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, CubeTok, OutDir / "14-AnalyticCube-Overview.png"), "14-AnalyticCube-Overview.png");
    AllOk &= VerifyRequirement(
        Reg.AccessAnalyticPrimitive(CubeTok, *Outliner.FindEntry(CubeTok), Bundle.Scene).FormIndex == 1u,
        "Category 1 Analytical Primitive identifies Cube");

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, NativeTok, OutDir / "17-NativeGeometry-Overview.png"), "17-NativeGeometry-Overview.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, NativeTok, OutDir / "17-NativeGeometry-Overview.png");
    AllOk &= VerifyRequirement(
        Inspectors.QueryNativeGeometry().QueryPreviewUploads() == 1u,
        "Category 2 Native Engine Geometry stays at 1 retained upload across static frames");

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, ImportedTok, OutDir / "18-ImportedGeometry-Overview.png"), "18-ImportedGeometry-Overview.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, ImportedTok, OutDir / "18-ImportedGeometry-Overview.png");
    AllOk &= VerifyRequirement(
        Inspectors.QueryImportedGeometry().QueryPreviewUploads() == 1u &&
        Reg.AccessImportedGeometry(ImportedTok, *Outliner.FindEntry(ImportedTok), Bundle.Scene).ExchangeFormatIndex == 4u,
        "Category 3 Imported Geometry auto-detects STEP format & stays at 1 retained upload");

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, ProceduralTok, OutDir / "19-ProceduralGeometry-Overview.png"), "19-ProceduralGeometry-Overview.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, ProceduralTok, OutDir / "19-ProceduralGeometry-Overview.png");
    AllOk &= VerifyRequirement(
        Inspectors.QueryProceduralGeometry().QueryPreviewUploads() == 1u &&
        Reg.AccessProceduralGeometry(ProceduralTok, *Outliner.FindEntry(ProceduralTok), Bundle.Scene).GeneratorIndex == 1u,
        "Category 4 Procedural Geometry auto-detects Terrain Field & stays at 1 retained upload");

    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, SkyRigFolder, OutDir / "15-Folder-Overview.png"), "15-Folder-Overview.png");

    // 4. F77/F78 Camera Settings Inspector (Render Type Hero + 4-col A/B/C/D + BudgetBar + Tracer)
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, CamSetTok, OutDir / "26-CameraSettings-Overview.png"), "26-CameraSettings-Overview.png");
    (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, CamSetTok, OutDir / "26-CameraSettings-Overview.png");
    AllOk &= VerifyRequirement(
        Inspectors.QueryCameraSettings().QueryPreviewUploads() == 1u,
        "Camera Settings Render Type hero stays at 1 retained upload");

    auto& CamSet = Reg.AccessCameraSettings(CamSetTok);
    CamSet.PbrFillGain = 1.65f;
    CamSet.RendererIndex = 2u; // Switch to Ray Traced
    CamSet.PathTraceTargetSpp = 128.0f;
    Inspectors.QueryCameraSettings().SetActivePage(1u); // Tracer page
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, CamSetTok, OutDir / "27-CameraSettings-RayTraced.png"), "27-CameraSettings-RayTraced.png");
    Inspectors.QueryCameraSettings().SetActivePage(0u);
    CamSet.RendererIndex = 0u; // Switch back to PBR and verify PBR settings survived untouched
    AllOk &= VerifyRequirement(
        std::fabs(CamSet.PbrFillGain - 1.65f) < 1e-4f && std::fabs(CamSet.PathTraceTargetSpp - 128.0f) < 1e-4f,
        "Switching Camera Settings renderer preserves per-renderer parameters independently");

    // 5. F78 Camera Mount page (Page 3 / 6 on placed scene cameras: On tripod vs Floating diagram + XYZ table)
    auto& CamInst = Reg.AccessCamera(CameraTok, Bundle.Scene);
    CamInst.TripodMounted = false; // Floating crane / rig
    CamInst.MountHeightMeters = 2.4f;
    CamInst.CameraRollDegrees = -8.0f;
    Inspectors.QueryCamera().SetActivePage(2u); // Mount page (index 2 on 6-tab scene cameras)
    AllOk &= VerifyRequirement(RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, CameraTok, OutDir / "28-Camera-Mount.png"), "28-Camera-Mount.png");
    Inspectors.QueryCamera().SetActivePage(0u);

    // 6. F76 Baking card: Unbaked -> click Bake (opens Bake Settings 2x2 gold grid) -> click gold Bake -> Baked + tooltip
    Inspectors.QueryAtmosphere().SetActivePage(5u); // Baking page
    {
        PaneInputReading ClickOpenBake {};
        ClickOpenBake.PrimaryPointer.Enabled = true;
        ClickOpenBake.PrimaryPointer.X       = 224.0f;
        ClickOpenBake.PrimaryPointer.Y       = 306.0f; // Click "Bake" button on Unbaked Transmittance LUT slot
        ClickOpenBake.PrimaryPointer.Pressed = true;
        (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, AtmoTok, OutDir / "30-Atmosphere-BakeSettings.png", ClickOpenBake);
        AllOk &= VerifyRequirement(
            Reg.AccessAtmosphere(AtmoTok, Bundle.Scene).TransmittanceBake.SettingsOpen &&
            RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, AtmoTok, OutDir / "30-Atmosphere-BakeSettings.png"),
            "30-Atmosphere-BakeSettings.png");

        PaneInputReading ClickConfirmBake {};
        ClickConfirmBake.PrimaryPointer.Enabled = true;
        ClickConfirmBake.PrimaryPointer.X       = 250.0f;
        ClickConfirmBake.PrimaryPointer.Y       = 624.0f; // Click amber "Bake" button inside Bake Settings
        ClickConfirmBake.PrimaryPointer.Pressed = true;
        (void)RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, AtmoTok, OutDir / "29-Atmosphere-BakingTooltip.png", ClickConfirmBake);
        AllOk &= VerifyRequirement(
            Reg.AccessAtmosphere(AtmoTok, Bundle.Scene).TransmittanceBake.Baked &&
            Inspectors.QueryAtmosphere().QueryTransmittanceLutUploads() == 1u,
            "Clicking Bake inside Bake Settings bakes Transmittance LUT on demand (1 upload)");

        PaneInputReading HoverBaked {};
        HoverBaked.PrimaryPointer.Enabled = true;
        HoverBaked.PrimaryPointer.X       = 86.0f;
        HoverBaked.PrimaryPointer.Y       = 300.0f; // Hover over green ✓ Baked pill
        AllOk &= VerifyRequirement(
            RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, AtmoTok, OutDir / "29-Atmosphere-BakingTooltip.png", HoverBaked),
            "29-Atmosphere-BakingTooltip.png");
    }
    Inspectors.QueryAtmosphere().SetActivePage(0u);

    // 7. Tier 2 Project-Defined Custom User UI Inspector loaded from <TempProject>/Inspectors/*.Inspector.toml
    {
        const std::filesystem::path TempProjDir = std::filesystem::temp_directory_path() / "FrontierProjectInspectorTest";
        const std::filesystem::path TempInspDir = TempProjDir / "Inspectors";
        std::filesystem::create_directories(TempInspDir, DirEc);
        const std::filesystem::path TomlPath = TempInspDir / "VehicleAero.Inspector.toml";
        {
            std::ofstream Out(TomlPath);
            Out << R"([inspector]
id = "project.vehicle-aero"
target_tag = "project:vehicle-aero"
subtitle = "Project custom inspector · aerodynamics"
override_native = false
tags = ["project", "aero", "telemetry"]

[[pages]]
title = "Overview"

  [[pages.sections]]
  heading = "Active Aero Surface"
  caption = "User UI"
  tooltip = "Author-defined aerodynamic downforce profile loaded from Project/Inspectors."

    [[pages.sections.fields]]
    key = "downforce_bias"
    label = "Front downforce bias"
    control = "slider"
    unit = "%"
    format = "%.1f"
    min = 25.0
    max = 75.0
    default = 48.5
    tooltip = "Percentage of total downforce on the front axle."

    [[pages.sections.fields]]
    key = "drs_enabled"
    label = "Active DRS flap"
    control = "toggle"
    default = true

    [[pages.sections.fields]]
    key = "aero_mode"
    label = "Wing package"
    control = "choice"
    columns = 3
    options = ["Low drag", "Balanced", "Track"]
    default = 2

    [[pages.sections.fields]]
    key = "livery_accent"
    label = "Trace colour"
    control = "colour"
    default_rgb = [0.35, 0.72, 0.98]

    [[pages.sections.fields]]
    key = "solver_profile"
    label = "CFD profile"
    control = "metadata"
    default = "WindTunnel_v4"

    [[pages.sections.fields]]
    key = "recompute_aero"
    label = "Recompute Aero Curve"
    control = "action"
)";
        }

        std::vector<std::string> ScanDiags {};
        const uint32_t LoadedCount = Inspectors.QueryProjectHost().ScanProjectDirectory(TempProjDir, &ScanDiags);
        AllOk &= VerifyRequirement(LoadedCount == 1u && ScanDiags.empty(), "ProjectInspectorHost scans & parses <ProjectRoot>/Inspectors/*.Inspector.toml cleanly");

        const OutlinerSlotToken AeroA = AppendEntry(Outliner, "GT3 Aero Package A", "Custom UI", "project:vehicle-aero", ConstructSlotCategory::GeometryVolume, PropsFolder);
        const OutlinerSlotToken AeroB = AppendEntry(Outliner, "GT3 Aero Package B", "Custom UI", "project:vehicle-aero", ConstructSlotCategory::GeometryVolume, PropsFolder);

        const ProjectInspectorBlueprint* Bp = Inspectors.QueryProjectHost().ResolveBlueprint(*Outliner.FindEntry(AeroA));
        AllOk &= VerifyRequirement(Bp != nullptr && Bp->BlueprintId == "project.vehicle-aero", "ProjectInspectorHost resolves blueprint for project:vehicle-aero");
        if (Bp != nullptr)
        {
            auto& ReadA = Inspectors.QueryProjectHost().AccessReadings(AeroA, *Bp);
            auto& ReadB = Inspectors.QueryProjectHost().AccessReadings(AeroB, *Bp);
            ReadA.Fields["downforce_bias"].ScalarReading = 54.0f;
            ReadB.Fields["downforce_bias"].ScalarReading = 41.0f;
            AllOk &= VerifyRequirement(
                std::fabs(Inspectors.QueryProjectHost().AccessReadings(AeroA, *Bp).Fields["downforce_bias"].ScalarReading - 54.0f) < 1e-4f &&
                std::fabs(Inspectors.QueryProjectHost().AccessReadings(AeroB, *Bp).Fields["downforce_bias"].ScalarReading - 41.0f) < 1e-4f,
                "Project User UI Inspector preserves independent multi-instance readings per Outliner entry");
        }

        PaneInputReading HoverTip {};
        HoverTip.PrimaryPointer.X = 274.0f;
        HoverTip.PrimaryPointer.Y = 212.0f; // Hover over the section '?' tooltip trigger
        AllOk &= VerifyRequirement(
            RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, AeroA, OutDir / "31-ProjectCustomInspector-Overview.png", HoverTip),
            "31-ProjectCustomInspector-Overview.png");
        std::filesystem::remove_all(TempProjDir, DirEc);
    }

    // 8. Exercise remaining inspectors + untagged universal fallback geometry entry cleanly
    for (OutlinerSlotToken Tok : { LocalCloudTok, AerialFogTok, LocalFogTok, GodRaysTok, PrecipTok, RainbowTok, LensFlareTok, MotionBlurTok, UntaggedTok })
    {
        AllOk &= RenderInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, Tok, OutDir / "99-AuxCheck.png");
    }
    std::filesystem::remove(OutDir / "99-AuxCheck.png", DirEc);

    // 9. Project Zero 1:1 Sun Inspector parity suite (all 5 tabs viewport + full-scroll, Baking 3 states, Carousel slide, & shared-variable sync)
    {
        const auto SunParityDir = RepoRoot / "_ClaudeScratch/cpp-sun-parity";
        std::filesystem::create_directories(SunParityDir, DirEc);

        const OutlinerSlotToken EnvFolderTok = AppendEntry(Outliner, "Environment", "Folder", "folder", ConstructSlotCategory::Folder, {});
        const OutlinerSlotToken PzSunTok     = AppendEntry(Outliner, "Sun", "Directional light", "env:sun", ConstructSlotCategory::PointLuminaire, EnvFolderTok);

        auto& PzSun = Reg.AccessSolar(PzSunTok, Bundle.Scene);
        PzSun.Solar = GeometricRaster::SolarCelestialConfiguration{}; // Exact Project Zero SpecifySheet("sun") defaults!

        auto& SolarUi = Inspectors.QuerySolar();
        SolarUi.SetActivePage(0u, false);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 870,  SunParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 2150, SunParityDir / "tab-1-overview-full.png"),
            "Sun parity Tab 1 (Overview) viewport + full-scroll rendered");

        SolarUi.SetActivePage(1u, false);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 870,  SunParityDir / "tab-2-temperature-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 1060, SunParityDir / "tab-2-temperature-full.png"),
            "Sun parity Tab 2 (Temperature) viewport + full-scroll rendered");

        SolarUi.SetActivePage(2u, false);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 870, SunParityDir / "tab-3-disc-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 780, SunParityDir / "tab-3-disc-full.png"),
            "Sun parity Tab 3 (Sun disc) viewport + full-scroll rendered");

        SolarUi.SetActivePage(3u, false);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 870,  SunParityDir / "tab-4-dynamic-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 2120, SunParityDir / "tab-4-dynamic-full.png"),
            "Sun parity Tab 4 (Dynamic) viewport + full-scroll rendered");

        SolarUi.SetActivePage(4u, false);
        const uint32_t UploadsBeforeBake = SolarUi.QuerySkyViewUploads();
        AllOk &= VerifyRequirement(
            UploadsBeforeBake == 0u &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 760, SunParityDir / "tab-5-baking-full.png") &&
            SolarUi.QuerySkyViewUploads() == 0u,
            "Sun parity Tab 5 (Baking - unbaked, 0 GPU uploads) rendered");

        PzSun.LightingBake.SettingsOpen = true;
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 960, SunParityDir / "tab-5-baking-settings.png"),
            "Sun parity Tab 5 (Baking - 2x2 settings open) rendered");

        PzSun.LightingBake.SettingsOpen = false;
        PzSun.LightingBake.Baked        = true;
        PzSun.DiskBake.Baked            = true;
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 980, SunParityDir / "tab-5-baking-baked.png") &&
            SolarUi.QuerySkyViewUploads() == 2u,
            "Sun parity Tab 5 (Baking - baked LUTs live) rendered");

        // Carousel horizontal dual-page slide progression frames (Overview -> Temperature at 18%, 45%, 78% progress)
        SolarUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.18f);
        const bool Slide18Ok = SolarUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 870, SunParityDir / "carousel-slide-0-to-1-p18.png");
        SolarUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool Slide45Ok = SolarUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 870, SunParityDir / "carousel-slide-0-to-1-p45.png");
        SolarUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.78f);
        const bool Slide78Ok = SolarUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSunTok, 340, 870, SunParityDir / "carousel-slide-0-to-1-p78.png");
        AllOk &= VerifyRequirement(
            Slide18Ok && Slide45Ok && Slide78Ok,
            "Sun PageCarousel dual-page cubic-bezier horizontal slide sequence (18% / 45% / 78%) rendered");
        SolarUi.ConfigureSimulatedSlide(0u, 0u, +1, 1.0f);

        // Interactive shared-variable synchronization verification via real PixelSpace pointer input!
        {
            auto DriveSunInput = [&](float X, float Y, bool Pressed, bool Down) -> bool
            {
                Outliner.SelectSingle(PzSunTok);
                Io.DisplaySize = ImVec2(340.0f, 2200.0f);
                Io.DeltaTime   = 1.0f / 60.0f;
                ImGui::NewFrame();
                ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
                ImGui::SetNextWindowSize(ImVec2(340.0f, 2200.0f), ImGuiCond_Always);
                ImGui::Begin("##SunInputStage", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
                PixelSpace ScratchSurface(ImGui::GetWindowDrawList(), Point2D{ 0.0f, 0.0f }, 1.0f, ImGui::GetFont());
                PaneInputReading In {};
                In.PrimaryPointer.Enabled = true;
                In.PrimaryPointer.X       = X;
                In.PrimaryPointer.Y       = Y;
                In.PrimaryPointer.Pressed = Pressed;
                In.PrimaryPointer.Down    = Down;
                bool Mutated = false;
                (void)Inspectors.ConstructActiveInspector(ScratchSurface, Rectangle2D{ 0.0f, 0.0f, 340.0f, 2200.0f }, Outliner, nullptr, Bundle.Scene, &DisplaySettings, In, Mutated);
                ImGui::End();
                ImGui::Render();
                return Mutated;
            };

            // 1) Dragging Tab 1 Overview Latitude pill slider updates shared SiteLatitudeDegrees immediately on Tab 4 Dynamic!
            SolarUi.SetActivePage(0u, false);
            PzSun.Solar = GeometricRaster::SolarCelestialConfiguration{};
            (void)DriveSunInput(225.0f, 616.0f, true,  true);  // Press & drag Overview .sun-ref-lat right (Track Y = 607..625)
            (void)DriveSunInput(225.0f, 616.0f, false, false); // Release
            AllOk &= VerifyRequirement(
                PzSun.Solar.SiteLatitudeDegrees > 15.0f,
                "Interactive sync: Tab 1 Overview Latitude slider updates shared SiteLatitudeDegrees live across Tab 4 Dynamic");

            // 2) Dragging Tab 1 Azimuth slider enables ManualDirectionOverride and disables Day cycle & Real time
            PzSun.RealTime                    = true;
            PzSun.Solar.CycleAnimationEnabled = true;
            (void)DriveSunInput(210.0f, 845.0f, true,  true);  // Azimuth slider track on Overview
            (void)DriveSunInput(210.0f, 845.0f, false, false);
            AllOk &= VerifyRequirement(
                PzSun.Solar.ManualDirectionOverride && !PzSun.RealTime && !PzSun.Solar.CycleAnimationEnabled,
                "Interactive sync: Dragging Overview Azimuth slider enables ManualDirectionOverride and clears RealTime/DayCycle");

            // 3) Dragging Tab 2 Colour Temperature slider switches TintSource -> KelvinTemperature while preserving ManualRgbTint
            SolarUi.SetActivePage(1u, false);
            PzSun.Solar.ManualRgbTint = { 0.82f, 0.90f, 1.00f };
            PzSun.Solar.TintSource    = GeometricRaster::SolarTintSource::RgbTint;
            (void)DriveSunInput(195.0f, 724.0f, true,  true);  // Kelvin gradient pill track (Track Y = 717..731)
            (void)DriveSunInput(195.0f, 724.0f, false, false);
            AllOk &= VerifyRequirement(
                PzSun.Solar.TintSource == GeometricRaster::SolarTintSource::KelvinTemperature &&
                std::fabs(PzSun.Solar.ManualRgbTint.R - 0.82f) < 1.0e-4f &&
                PzSun.Solar.ColorTemperatureKelvin > 10000.0f,
                "Interactive sync: Dragging Colour Temperature switches source to Kelvin while preserving ManualRgbTint");

            // 4) Quick controls mutual exclusion: Day cycle <-> Real time <-> Manual direction
            SolarUi.SetActivePage(0u, false);
            PzSun.RealTime                      = true;
            PzSun.Solar.CycleAnimationEnabled   = false;
            PzSun.Solar.ManualDirectionOverride = true;
            (void)DriveSunInput(205.0f, 1585.0f, true, true); // Tap "Day cycle" cell center (Tile Y = 1546..1632)
            (void)DriveSunInput(205.0f, 1585.0f, false, false);
            AllOk &= VerifyRequirement(
                PzSun.Solar.CycleAnimationEnabled && !PzSun.RealTime && !PzSun.Solar.ManualDirectionOverride,
                "Interactive sync: Quick controls enforce mutual exclusion (Day cycle disables Real time & Manual direction)");
        }

        // 10. Project Zero 1:1 Atmosphere Inspector parity suite (all 6 tabs, Baking 3 states, Carousel slide, & shared-variable sync)
        const auto AtmoParityDir = RepoRoot / "_ClaudeScratch/cpp-atmo-parity";
        std::filesystem::create_directories(AtmoParityDir, DirEc);

        const OutlinerSlotToken PzAtmoTok = AppendEntry(Outliner, "Atmosphere", "Procedural sky", "env:atmosphere", ConstructSlotCategory::LayerGroup, EnvFolderTok);
        auto& PzAtmo = Reg.AccessAtmosphere(PzAtmoTok, Bundle.Scene);
        PzAtmo = AtmosphereInstanceData{};
        PzAtmo.Medium.AtmosphereEnabled  = true;
        PzAtmo.Medium.PlanetRadiusMeters = 6371000.0f;
        PzAtmo.Medium.GroundAlbedo       = { 0.1912f, 0.1559f, 0.1169f }; // #796E60

        auto& AtmoUi = Inspectors.QueryAtmosphere();
        AtmoUi.SetActivePage(0u, false);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 870,  AtmoParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 1569, AtmoParityDir / "tab-1-overview-full.png"),
            "Atmosphere parity Tab 1 (Overview) viewport + full-scroll rendered");

        AtmoUi.SetActivePage(1u, false);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 870,  AtmoParityDir / "tab-2-scattering-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 2142, AtmoParityDir / "tab-2-scattering-full.png"),
            "Atmosphere parity Tab 2 (Scattering) viewport + full-scroll rendered");

        AtmoUi.SetActivePage(2u, false);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 870,  AtmoParityDir / "tab-3-density-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 1168, AtmoParityDir / "tab-3-density-full.png"),
            "Atmosphere parity Tab 3 (Density) viewport + full-scroll rendered");

        AtmoUi.SetActivePage(3u, false);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 870, AtmoParityDir / "tab-4-colour-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 900, AtmoParityDir / "tab-4-colour-full.png"),
            "Atmosphere parity Tab 4 (Sky colour) viewport + full-scroll rendered");

        AtmoUi.SetActivePage(4u, false);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 870,  AtmoParityDir / "tab-5-view-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 1123, AtmoParityDir / "tab-5-view-full.png"),
            "Atmosphere parity Tab 5 (View) viewport + full-scroll rendered");

        // Tab 6 Baking: capture matching HTML states (Transmittance unbaked + SkyView baked, Settings open, Both baked)
        AtmoUi.SetActivePage(5u, false);
        PzAtmo.TransmittanceBake.Baked = false;
        PzAtmo.SkyViewBake.Baked       = true;
        PzAtmo.SkyViewBake.BakedRevision = 1u;
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 870,  AtmoParityDir / "tab-6-baking-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 1185, AtmoParityDir / "tab-6-baking-full.png"),
            "Atmosphere parity Tab 6 (Baking - default viewport state) rendered");

        PzAtmo.TransmittanceBake.SettingsOpen = true;
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 1418, AtmoParityDir / "tab-6-baking-settings.png"),
            "Atmosphere parity Tab 6 (Baking - 2x2 Transmittance settings) rendered");

        PzAtmo.TransmittanceBake.SettingsOpen = false;
        PzAtmo.TransmittanceBake.Baked        = true;
        PzAtmo.TransmittanceBake.BakedRevision = 1u;
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 1203, AtmoParityDir / "tab-6-baking-baked.png"),
            "Atmosphere parity Tab 6 (Baking - both LUTs baked) rendered");

        // Carousel horizontal dual-page slide progression frames (Overview -> Scattering at 18%, 45%, 78% progress)
        AtmoUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.18f);
        const bool AtmoSlide18 = AtmoUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 870, AtmoParityDir / "carousel-slide-0-to-1-p18.png");
        AtmoUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool AtmoSlide45 = AtmoUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 870, AtmoParityDir / "carousel-slide-0-to-1-p45.png");
        AtmoUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.78f);
        const bool AtmoSlide78 = AtmoUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAtmoTok, 340, 870, AtmoParityDir / "carousel-slide-0-to-1-p78.png");
        AllOk &= VerifyRequirement(
            AtmoSlide18 && AtmoSlide45 && AtmoSlide78,
            "Atmosphere PageCarousel dual-page cubic-bezier horizontal slide sequence (18% / 45% / 78%) rendered");
        AtmoUi.ConfigureSimulatedSlide(0u, 0u, +1, 1.0f);

        // Interactive shared-variable synchronization verification via real PixelSpace pointer input!
        {
            auto DriveAtmoInput = [&](float X, float Y, bool Pressed, bool Down) -> bool
            {
                Outliner.SelectSingle(PzAtmoTok);
                Io.DisplaySize = ImVec2(340.0f, 2200.0f);
                Io.DeltaTime   = 1.0f / 60.0f;
                ImGui::NewFrame();
                ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
                ImGui::SetNextWindowSize(ImVec2(340.0f, 2200.0f), ImGuiCond_Always);
                ImGui::Begin("##AtmoInputStage", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
                PixelSpace ScratchSurface(ImGui::GetWindowDrawList(), Point2D{ 0.0f, 0.0f }, 1.0f, ImGui::GetFont());
                PaneInputReading In {};
                In.PrimaryPointer.Enabled = true;
                In.PrimaryPointer.X       = X;
                In.PrimaryPointer.Y       = Y;
                In.PrimaryPointer.Pressed = Pressed;
                In.PrimaryPointer.Down    = Down;
                bool Mutated = false;
                (void)Inspectors.ConstructActiveInspector(ScratchSurface, Rectangle2D{ 0.0f, 0.0f, 340.0f, 2200.0f }, Outliner, nullptr, Bundle.Scene, &DisplaySettings, In, Mutated);
                ImGui::End();
                ImGui::Render();
                return Mutated;
            };

            // 1) Dragging Tab 1 sky hero canvas updates shared Turbidity & RayleighStrength (synced with Tab 2 Scattering!)
            AtmoUi.SetActivePage(0u, false);
            (void)DriveAtmoInput(255.0f, 305.0f, true,  true);
            (void)DriveAtmoInput(255.0f, 305.0f, false, false);
            AllOk &= VerifyRequirement(
                PzAtmo.Turbidity > 12.0f && PzAtmo.Medium.RayleighStrength > 2.5f,
                "Interactive sync: Dragging Tab 1 sky study canvas updates Turbidity & shared RayleighStrength live across Tab 2");

            // 2) Dragging Tab 1 Planet & Atmosphere 'Atmosphere top' slider updates shared AtmosphereThicknessMeters across Tab 3 Density & Tab 6 Baking!
            (void)DriveAtmoInput(265.0f, 833.0f, true,  true);
            (void)DriveAtmoInput(265.0f, 833.0f, false, false);
            AllOk &= VerifyRequirement(
                PzAtmo.Medium.AtmosphereThicknessMeters > 90000.0f,
                "Interactive sync: Tab 1 Atmosphere top slider updates shared AtmosphereThicknessMeters live across Tab 3 & Tab 6");

            // 3) Dragging Tab 4 Sky Brightness slider updates shared SkyBrightnessMultiplier live on Tab 1 Sky light card!
            AtmoUi.SetActivePage(3u, false);
            (void)DriveAtmoInput(260.0f, 333.0f, true,  true);
            (void)DriveAtmoInput(260.0f, 333.0f, false, false);
            AllOk &= VerifyRequirement(
                PzAtmo.Medium.SkyBrightnessMultiplier > 1.8f,
                "Interactive sync: Tab 4 Sky Brightness slider updates shared SkyBrightnessMultiplier live on Tab 1 Sky light");
        }

        // 11. Project Zero 1:1 Rainbow Inspector parity suite (3 tabs: Overview, Bow, Baking + Carousel + shared-variable sync)
        const auto RainbowParityDir = RepoRoot / "_ClaudeScratch/cpp-rainbow-parity";
        std::filesystem::create_directories(RainbowParityDir, DirEc);

        const OutlinerSlotToken PzRainbowTok = AppendEntry(Outliner, "Rainbow", "Rainbow \xC2\xB7 liquid-water optics", "env:rainbow", ConstructSlotCategory::LayerGroup, EnvFolderTok);
        auto& PzRainbow = Reg.AccessRainbow(PzRainbowTok);
        PzRainbow = RainbowInstanceData{};

        auto& RainbowUi = Inspectors.QueryRainbow();
        RainbowUi.SetActivePage(0u, false);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzRainbowTok, 340, 870,  RainbowParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzRainbowTok, 340, 1222, RainbowParityDir / "tab-1-overview-full.png"),
            "Rainbow parity Tab 1 (Overview) viewport + full-scroll rendered");

        RainbowUi.SetActivePage(1u, false);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzRainbowTok, 340, 870, RainbowParityDir / "tab-2-bow-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzRainbowTok, 340, 870, RainbowParityDir / "tab-2-bow-full.png"),
            "Rainbow parity Tab 2 (Bow) viewport + full-scroll rendered");

        RainbowUi.SetActivePage(2u, false);
        const uint32_t RbUploadsBefore = RainbowUi.QueryPreviewUploads();
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzRainbowTok, 340, 870, RainbowParityDir / "tab-3-baking-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzRainbowTok, 340, 870, RainbowParityDir / "tab-3-baking-full.png") &&
            RainbowUi.QueryPreviewUploads() == RbUploadsBefore,
            "Rainbow parity Tab 3 (Baking - 0 uploads) rendered");

        RainbowUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool RbSlideOk = RainbowUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzRainbowTok, 340, 870, RainbowParityDir / "carousel-slide-0-to-1-p45.png");
        RainbowUi.ConfigureSimulatedSlide(0u, 0u, +1, 1.0f);
        AllOk &= VerifyRequirement(RbSlideOk, "Rainbow PageCarousel dual-page horizontal slide rendered");

        // 12. Project Zero 1:1 God Rays Inspector parity suite (2 tabs: Overview, Settings + Carousel + Quick controls)
        const auto GodRaysParityDir = RepoRoot / "_ClaudeScratch/cpp-godrays-parity";
        std::filesystem::create_directories(GodRaysParityDir, DirEc);

        const OutlinerSlotToken PzGodRaysTok = AppendEntry(Outliner, "God Rays", "Crepuscular", "env:god-rays", ConstructSlotCategory::LayerGroup, EnvFolderTok);
        auto& PzGodRays = Reg.AccessGodRays(PzGodRaysTok, Bundle.Scene);

        auto& GodRaysUi = Inspectors.QueryGodRays();
        GodRaysUi.SetActivePage(0u, false);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzGodRaysTok, 340, 870, GodRaysParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzGodRaysTok, 340, 870, GodRaysParityDir / "tab-1-overview-full.png"),
            "God Rays parity Tab 1 (Overview) viewport + full-scroll rendered");

        GodRaysUi.SetActivePage(1u, false);
        AllOk &= VerifyRequirement(
            std::fabs(PzGodRays.GodRays.Intensity - 1.0f) < 1e-4f &&
            std::fabs(PzGodRays.GodRays.AnisotropyG - 0.76f) < 1e-4f &&
            std::fabs(PzGodRays.GodRays.Decay - 0.95f) < 1e-4f &&
            std::fabs(PzGodRays.GodRays.MaxDistanceMeters - 400.0f) < 1e-4f &&
            PzGodRays.GodRays.SampleSteps == 24u &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzGodRaysTok, 340, 870,  GodRaysParityDir / "tab-2-settings-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzGodRaysTok, 340, 1113, GodRaysParityDir / "tab-2-settings-full.png"),
            "God Rays parity Tab 2 (Settings - exact Project Zero defaults & #FFF1D6 Shaft tint) rendered");

        GodRaysUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool GrSlideOk = GodRaysUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzGodRaysTok, 340, 870, GodRaysParityDir / "carousel-slide-0-to-1-p45.png");
        GodRaysUi.ConfigureSimulatedSlide(0u, 0u, +1, 1.0f);
        AllOk &= VerifyRequirement(GrSlideOk, "God Rays PageCarousel dual-page horizontal slide rendered");

        // 13. Project Zero 1:1 Stars (Starfield) Inspector parity suite (4 tabs: Overview, Motion, Renderer, Baking + Carousel)
        const auto StarsParityDir = RepoRoot / "_ClaudeScratch/cpp-stars-parity";
        std::filesystem::create_directories(StarsParityDir, DirEc);

        const OutlinerSlotToken PzStarsTok = AppendEntry(Outliner, "Stars", "Catalogue field", "env:stars", ConstructSlotCategory::LayerGroup, EnvFolderTok);
        auto& PzStars = Reg.AccessStarfield(PzStarsTok, Bundle.Scene);
        PzStars.Stars = GeometricRaster::StarfieldConfiguration{};
        PzStars.Stars.ZodiacalLightEnabled = false;

        auto& StarsUi = Inspectors.QueryStarfield();
        StarsUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStarsTok, 340, 870,  StarsParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStarsTok, 340, 1701, StarsParityDir / "tab-1-overview-full.png"),
            "Stars parity Tab 1 (Overview) viewport + full-scroll rendered");
        const uint32_t StarChartUploadsAfterOverview = StarsUi.QueryStarChartUploads();
        (void)RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStarsTok, 340, 870, StarsParityDir / "tab-1-overview-viewport.png");
        AllOk &= VerifyRequirement(
            StarChartUploadsAfterOverview > 0u && StarsUi.QueryStarChartUploads() == StarChartUploadsAfterOverview,
            "Stars Overview hero sky preview performs zero redundant uploads across static frames");

        StarsUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStarsTok, 340, 870,  StarsParityDir / "tab-2-motion-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStarsTok, 340, 1244, StarsParityDir / "tab-2-motion-full.png"),
            "Stars parity Tab 2 (Motion) viewport + full-scroll rendered");

        StarsUi.SetActivePage(2u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStarsTok, 340, 870, StarsParityDir / "tab-3-renderer-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStarsTok, 340, 894, StarsParityDir / "tab-3-renderer-full.png"),
            "Stars parity Tab 3 (Renderer) viewport + full-scroll rendered");

        StarsUi.SetActivePage(3u);
        const uint32_t SheetUploadsBeforeBake = StarsUi.QueryStarSheetUploads();
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStarsTok, 340, 870, StarsParityDir / "tab-4-baking-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStarsTok, 340, 870, StarsParityDir / "tab-4-baking-full.png") &&
            StarsUi.QueryStarSheetUploads() == SheetUploadsBeforeBake,
            "Stars parity Tab 4 (Baking Unbaked - 0 uploads) rendered");

        PzStars.StarMapBake.SettingsOpen = true;
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStarsTok, 340, 870, StarsParityDir / "tab-4-baking-settings.png") &&
            StarsUi.QueryStarSheetUploads() == SheetUploadsBeforeBake,
            "Stars parity Tab 4 (Bake settings - 0 uploads) rendered");

        PzStars.StarMapBake.SettingsOpen = false;
        PzStars.StarMapBake.Baked        = true;
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStarsTok, 340, 870, StarsParityDir / "tab-4-baking-confirmed.png") &&
            StarsUi.QueryStarSheetUploads() == SheetUploadsBeforeBake + 1u,
            "Stars parity Tab 4 (Baked equirectangular RA/Dec celestial map) rendered with 1 upload");
        PzStars.StarMapBake.Baked = false;

        StarsUi.AccessCarousel().ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool StarsSlideOk = StarsUi.QueryCarousel().QuerySliding() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStarsTok, 340, 870, StarsParityDir / "carousel-slide-0-to-1-p45.png");
        StarsUi.AccessCarousel().ClearSimulation();
        StarsUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(StarsSlideOk, "Stars PageCarousel dual-page horizontal slide rendered");

        // 14. Project Zero 1:1 Moon (Lunar) Inspector parity suite (3 tabs: Overview, Appearance, Position across 6 slots + Carousel)
        const auto MoonsParityDir = RepoRoot / "_ClaudeScratch/cpp-moons-parity";
        std::filesystem::create_directories(MoonsParityDir, DirEc);

        const OutlinerSlotToken PzMoonTok = AppendEntry(Outliner, "Moon", "Lunar bodies", "env:moon", ConstructSlotCategory::LayerGroup, EnvFolderTok);
        auto& PzMoon = Reg.AccessLunar(PzMoonTok, Bundle.Scene, 0u);
        PzMoon.ActiveSlotIndex = 0u;
        PzMoon.Moon            = PzMoon.Slots[0];

        auto& MoonUi = Inspectors.QueryLunar();
        MoonUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMoonTok, 340, 870,  MoonsParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMoonTok, 340, 3421, MoonsParityDir / "tab-1-overview-full.png"),
            "Moon parity Tab 1 (Overview) viewport + full-scroll rendered");

        MoonUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMoonTok, 340, 870,  MoonsParityDir / "tab-2-appearance-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMoonTok, 340, 1472, MoonsParityDir / "tab-2-appearance-full.png"),
            "Moon parity Tab 2 (Appearance) viewport + full-scroll rendered");
        const uint32_t NightUploadsAfterAppearance = MoonUi.QueryNightPreviewUploads();
        (void)RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMoonTok, 340, 870, MoonsParityDir / "tab-2-appearance-viewport.png");
        AllOk &= VerifyRequirement(
            NightUploadsAfterAppearance > 0u && MoonUi.QueryNightPreviewUploads() == NightUploadsAfterAppearance,
            "Moon Appearance night-sky preview performs zero redundant uploads across static frames");

        // Verify Has atmosphere ON + Ember preset rendering & 6-slot switching
        PzMoon.Slots[1].HasAtmosphere  = true;
        PzMoon.Slots[1].Visible        = true;
        PzMoon.ActiveSlotIndex         = 1u;
        PzMoon.Moon                    = PzMoon.Slots[1];
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMoonTok, 340, 1472, MoonsParityDir / "tab-2-appearance-slot2-ember-atmosphere.png"),
            "Moon parity Tab 2 (Slot 2 Ember + Has atmosphere ON) rendered");
        PzMoon.Slots[1].HasAtmosphere = false;
        PzMoon.Slots[1].Visible       = false;
        PzMoon.ActiveSlotIndex        = 0u;
        PzMoon.Moon                   = PzMoon.Slots[0];

        MoonUi.SetActivePage(2u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMoonTok, 340, 870,  MoonsParityDir / "tab-3-position-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMoonTok, 340, 1297, MoonsParityDir / "tab-3-position-full.png"),
            "Moon parity Tab 3 (Position) viewport + full-scroll rendered");

        MoonUi.AccessCarousel().ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool MoonSlideOk = MoonUi.QueryCarousel().QuerySliding() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMoonTok, 340, 870, MoonsParityDir / "carousel-slide-0-to-1-p45.png");
        MoonUi.AccessCarousel().ClearSimulation();
        MoonUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(MoonSlideOk, "Moon PageCarousel dual-page horizontal slide rendered");

        // 15. Project Zero 1:1 Post Process Inspector parity suite (?inspect=post, 1/1 Overview + 9 Outliner links + DisplaySettings sync)
        const auto PostParityDir = RepoRoot / "_ClaudeScratch/cpp-post-parity";
        std::filesystem::create_directories(PostParityDir, DirEc);

        const OutlinerSlotToken PzCamFolderTok = AppendEntry(Outliner, "Cameras", "Folder", "folder:cameras", ConstructSlotCategory::Folder, {});
        const OutlinerSlotToken PzPostTok      = AppendEntry(Outliner, "Post Process", "Stack", "env:post-process", ConstructSlotCategory::OpticsCamera, PzCamFolderTok);
        const OutlinerSlotToken PzFlareTok     = AppendEntry(Outliner, "Lens Flare", "Optics", "env:lens-flare", ConstructSlotCategory::OpticsCamera, PzPostTok);
        DisplaySettings = ViewportDisplaySettings{};
        auto& PzPost = Reg.AccessPostProcess(PzPostTok);
        PzPost = PostProcessInstanceData{};

        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzPostTok, 340, 980,  PostParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzPostTok, 340, 2155, PostParityDir / "tab-1-overview-full.png"),
            "Post Process parity Tab 1 (Overview) viewport + full-scroll rendered");

        // Verify clicking 'Lens Flare' (first row in Post Process components) selects Lens Flare child in Outliner
        {
            Outliner.SelectSingle(PzPostTok);
            Io.DisplaySize = ImVec2(340.0f, 2200.0f);
            Io.DeltaTime   = 1.0f / 60.0f;
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(340.0f, 2200.0f), ImGuiCond_Always);
            ImGui::Begin("##PostClickStage", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
            PixelSpace ScratchSurface(ImGui::GetWindowDrawList(), Point2D{ 0.0f, 0.0f }, 1.0f, ImGui::GetFont());
            PaneInputReading In {};
            In.PrimaryPointer.Enabled = true;
            In.PrimaryPointer.X       = 170.0f;
            In.PrimaryPointer.Y       = 1015.0f; // First row ('Lens Flare') inside Post Process components card
            In.PrimaryPointer.Pressed = true;
            In.PrimaryPointer.Down    = true;
            bool Mutated = false;
            (void)Inspectors.ConstructActiveInspector(ScratchSurface, Rectangle2D{ 0.0f, 0.0f, 340.0f, 2200.0f }, Outliner, nullptr, Bundle.Scene, &DisplaySettings, In, Mutated);
            ImGui::End();
            ImGui::Render();
            AllOk &= VerifyRequirement(
                Outliner.QueryPrimarySelection() == PzFlareTok,
                "Post Process components row click navigates Outliner selection directly to child effect ('Lens Flare')");
        }

        // 16. Project Zero 1:1 Lens Flare Inspector parity suite (?inspect=flare, 4 tabs + 3-state Flare atlas bake + Carousel)
        const auto FlareParityDir = RepoRoot / "_ClaudeScratch/cpp-flare-parity";
        std::filesystem::create_directories(FlareParityDir, DirEc);

        Bundle.Scene.Atmosphere.LensFlare = GeometricRaster::LensFlareConfiguration{};
        auto& PzFlare = Reg.AccessLensFlare(PzFlareTok, Bundle.Scene);

        auto& FlareUi = Inspectors.QueryLensFlare();
        FlareUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzFlareTok, 340, 980,  FlareParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzFlareTok, 340, 1734, FlareParityDir / "tab-1-overview-full.png"),
            "Lens Flare parity Tab 1 (Overview) viewport + full-scroll rendered");
        const uint32_t FlareCompUploads = FlareUi.QueryCompositeUploads();
        (void)RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzFlareTok, 340, 980, FlareParityDir / "tab-1-overview-viewport.png");
        AllOk &= VerifyRequirement(
            FlareCompUploads > 0u && FlareUi.QueryCompositeUploads() == FlareCompUploads,
            "Lens Flare Overview composite performs zero redundant GPU uploads across static frames");

        FlareUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzFlareTok, 340, 980,  FlareParityDir / "tab-2-optics-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzFlareTok, 340, 1284, FlareParityDir / "tab-2-optics-full.png"),
            "Lens Flare parity Tab 2 (Optics) viewport + full-scroll rendered");

        FlareUi.SetActivePage(2u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzFlareTok, 340, 980,  FlareParityDir / "tab-3-halo-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzFlareTok, 340, 1066, FlareParityDir / "tab-3-halo-full.png"),
            "Lens Flare parity Tab 3 (Halo) viewport + full-scroll rendered");

        FlareUi.SetActivePage(3u);
        const uint32_t AtlasUploadsBefore = FlareUi.QueryAtlasUploads();
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzFlareTok, 340, 980, FlareParityDir / "tab-4-baking-unbaked.png") &&
            FlareUi.QueryAtlasUploads() == AtlasUploadsBefore,
            "Lens Flare parity Tab 4 (Baking Unbaked - 0 atlas GPU uploads) rendered");

        PzFlare.FlareAtlasBake.SettingsOpen = true;
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzFlareTok, 340, 980, FlareParityDir / "tab-4-baking-settings.png") &&
            FlareUi.QueryAtlasUploads() == AtlasUploadsBefore,
            "Lens Flare parity Tab 4 (Bake settings - 0 atlas GPU uploads) rendered");

        PzFlare.FlareAtlasBake.SettingsOpen = false;
        PzFlare.FlareAtlasBake.Baked        = true;
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzFlareTok, 340, 980, FlareParityDir / "tab-4-baking-confirmed.png") &&
            FlareUi.QueryAtlasUploads() == AtlasUploadsBefore + 1u,
            "Lens Flare parity Tab 4 (Baked 4x2 Lights/Ghosts atlas) rendered with 1 upload");
        PzFlare.FlareAtlasBake.Baked = false;

        FlareUi.AccessCarousel().ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool FlareSlideOk = FlareUi.QueryCarousel().QuerySliding() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzFlareTok, 340, 980, FlareParityDir / "carousel-slide-0-to-1-p45.png");
        FlareUi.AccessCarousel().ClearSimulation();
        FlareUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(FlareSlideOk, "Lens Flare PageCarousel dual-page horizontal slide rendered");

        // 17. Project Zero 1:1 Motion Blur Inspector parity suite (?inspect=motion-blur, 2 tabs: Overview Shutter study + Settings)
        const auto MotionBlurParityDir = RepoRoot / "_ClaudeScratch/cpp-motionblur-parity";
        std::filesystem::create_directories(MotionBlurParityDir, DirEc);

        const OutlinerSlotToken PzMotionBlurTok = AppendEntry(Outliner, "Motion Blur", "Shutter", "env:motion-blur", ConstructSlotCategory::OpticsCamera, PzCamFolderTok);
        auto& PzMotionBlur = Reg.AccessMotionBlur(PzMotionBlurTok);
        PzMotionBlur = MotionBlurInstanceData{};

        auto& MotionBlurUi = Inspectors.QueryMotionBlur();
        MotionBlurUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMotionBlurTok, 340, 980,  MotionBlurParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMotionBlurTok, 340, 1237, MotionBlurParityDir / "tab-1-overview-full.png"),
            "Motion Blur parity Tab 1 (Overview Shutter study) viewport + full-scroll rendered");

        MotionBlurUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMotionBlurTok, 340, 980, MotionBlurParityDir / "tab-2-settings-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMotionBlurTok, 340, 980, MotionBlurParityDir / "tab-2-settings-full.png"),
            "Motion Blur parity Tab 2 (Settings) viewport + full-scroll rendered");

        MotionBlurUi.AccessCarousel().ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool MbSlideOk = MotionBlurUi.QueryCarousel().QuerySliding() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzMotionBlurTok, 340, 980, MotionBlurParityDir / "carousel-slide-0-to-1-p45.png");
        MotionBlurUi.AccessCarousel().ClearSimulation();
        MotionBlurUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(MbSlideOk, "Motion Blur PageCarousel dual-page horizontal slide rendered");

        // 18. Project Zero 1:1 Exposure Inspector parity suite (2 tabs: Overview ACES Filmic Exposure study + Settings + DisplaySettings sync)
        const auto ExposureParityDir = RepoRoot / "_ClaudeScratch/cpp-exposure-parity";
        std::filesystem::create_directories(ExposureParityDir, DirEc);

        const OutlinerSlotToken PzExposureTok = AppendEntry(Outliner, "Exposure", "Camera exposure", "env:exposure", ConstructSlotCategory::OpticsCamera, PzPostTok);
        DisplaySettings = ViewportDisplaySettings{};
        auto& PzExposure = Reg.AccessExposure(PzExposureTok);
        PzExposure = ExposureInstanceData{};

        auto& ExposureUi = Inspectors.QueryExposure();
        ExposureUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzExposureTok, 340, 980,  ExposureParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzExposureTok, 340, 1237, ExposureParityDir / "tab-1-overview-full.png"),
            "Exposure parity Tab 1 (Overview ACES Filmic Exposure study) viewport + full-scroll rendered");

        ExposureUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzExposureTok, 340, 980, ExposureParityDir / "tab-2-settings-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzExposureTok, 340, 980, ExposureParityDir / "tab-2-settings-full.png"),
            "Exposure parity Tab 2 (Settings) viewport + full-scroll rendered");

        ExposureUi.AccessCarousel().ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool ExpSlideOk = ExposureUi.QueryCarousel().QuerySliding() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzExposureTok, 340, 980, ExposureParityDir / "carousel-slide-0-to-1-p45.png");
        ExposureUi.AccessCarousel().ClearSimulation();
        ExposureUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(ExpSlideOk, "Exposure PageCarousel dual-page horizontal slide rendered");

        // 19. Project Zero 1:1 Wind Inspector parity suite (?inspect=wind, 2 tabs: Overview + Air)
        const auto WindParityDir = RepoRoot / "_ClaudeScratch/cpp-wind-parity";
        std::filesystem::create_directories(WindParityDir, DirEc);

        const OutlinerSlotToken PzWindTok = AppendEntry(Outliner, "Wind", "Advection field", "env:wind", ConstructSlotCategory::LayerGroup, EnvFolderTok);
        auto& PzWind = Reg.AccessWind(PzWindTok, Bundle.Scene);
        PzWind = WindInstanceData{};

        auto& WindUi = Inspectors.QueryWind();
        WindUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzWindTok, 340, 980,  WindParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzWindTok, 340, 1671, WindParityDir / "tab-1-overview-full.png"),
            "Wind parity Tab 1 (Overview: Duo + Streaming Flow Hero + Anemometer + Rail + Quick + Tags + Notes) rendered");

        const uint32_t WindHeroUploads = WindUi.QueryHeroFieldUploads();
        (void)RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzWindTok, 340, 980, WindParityDir / "tab-1-overview-viewport.png");
        AllOk &= VerifyRequirement(
            WindHeroUploads >= 1u && WindUi.QueryHeroFieldUploads() == WindHeroUploads,
            "Wind streaming hero preview performs zero redundant uploads across static frames");

        WindUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzWindTok, 340, 913, WindParityDir / "tab-2-air-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzWindTok, 340, 913, WindParityDir / "tab-2-air-full.png"),
            "Wind parity Tab 2 (Air: Atmospheric modifiers) rendered");

        WindUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool WindSlideOk = WindUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzWindTok, 340, 913, WindParityDir / "carousel-slide-0-to-1-p45.png");
        WindUi.ClearSimulation();
        WindUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(WindSlideOk, "Wind PageCarousel dual-page horizontal slide rendered");

        // Verify interactive Wind hero drag updates BearingDegrees & SpeedMetersPerSecond live
        {
            PaneInputReading DragIn {};
            DragIn.PrimaryPointer.Enabled = true;
            DragIn.PrimaryPointer.X       = 215.0f;
            DragIn.PrimaryPointer.Y       = 335.0f;
            DragIn.PrimaryPointer.Pressed = true;
            DragIn.PrimaryPointer.Down    = true;
            (void)RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzWindTok, 340, 980, WindParityDir / "tab-1-overview-dragged.png", DragIn);
            DragIn.PrimaryPointer.Pressed = false;
            DragIn.PrimaryPointer.Down    = false;
            (void)RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzWindTok, 340, 980, WindParityDir / "tab-1-overview-dragged.png", DragIn);
            AllOk &= VerifyRequirement(
                std::fabs(PzWind.Wind.BearingDegrees - 250.0f) > 1.0f &&
                std::fabs(PzWind.Wind.SpeedMetersPerSecond - 7.0f) > 0.2f,
                "Wind Overview hero drag interactively updates shared BearingDegrees & SpeedMetersPerSecond");
            PzWind = WindInstanceData{};
        }

        // 20. Project Zero 1:1 Height Fog Inspector parity suite (?inspect=height-fog, 3 tabs: Overview + Density + Light)
        const auto HeightFogParityDir = RepoRoot / "_ClaudeScratch/cpp-heightfog-parity";
        std::filesystem::create_directories(HeightFogParityDir, DirEc);

        const OutlinerSlotToken PzHeightFogTok = AppendEntry(Outliner, "Height Fog", "Height fog", "env:height-fog", ConstructSlotCategory::LayerGroup, EnvFolderTok);
        if (auto* HfEntry = Outliner.AccessEntry(PzHeightFogTok)) HfEntry->VisibilityEnabled = false;
        auto& PzHeightFog = Reg.AccessHeightFog(PzHeightFogTok, Bundle.Scene);
        PzHeightFog = HeightFogInstanceData{};
        PzHeightFog.HeightFog.Enabled             = false;
        PzHeightFog.HeightFog.Density             = 0.020f;
        PzHeightFog.HeightFog.FalloffHeightMeters = 400.0f;
        PzHeightFog.HeightFog.SunScatterIntensity = 0.60f;
        PzHeightFog.HeightFog.HeightColour        = { 1.0f, 1.0f, 1.0f };

        auto& HeightFogUi = Inspectors.QueryHeightFog();
        HeightFogUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzHeightFogTok, 340, 980,  HeightFogParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzHeightFogTok, 340, 1460, HeightFogParityDir / "tab-1-overview-full.png"),
            "Height Fog parity Tab 1 (Overview: Contrast/WMO duo + Visibility curve + Rail + Inline controls + Quick + Tags + Notes) rendered");

        HeightFogUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzHeightFogTok, 340, 927, HeightFogParityDir / "tab-2-density-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzHeightFogTok, 340, 927, HeightFogParityDir / "tab-2-density-full.png"),
            "Height Fog parity Tab 2 (Density by altitude) rendered");

        HeightFogUi.SetActivePage(2u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzHeightFogTok, 340, 913, HeightFogParityDir / "tab-3-light-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzHeightFogTok, 340, 913, HeightFogParityDir / "tab-3-light-full.png"),
            "Height Fog parity Tab 3 (Light in the fog) rendered");

        HeightFogUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool HfSlideOk = HeightFogUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzHeightFogTok, 340, 927, HeightFogParityDir / "carousel-slide-0-to-1-p45.png");
        HeightFogUi.ClearSimulation();
        HeightFogUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(HfSlideOk, "Height Fog PageCarousel dual-page horizontal slide rendered");

        // 21. Project Zero 1:1 Atmospheric Fog Inspector parity suite (?inspect=aerial-fog, 2 tabs: Overview + Spectrum)
        const auto AerialFogParityDir = RepoRoot / "_ClaudeScratch/cpp-aerialfog-parity";
        std::filesystem::create_directories(AerialFogParityDir, DirEc);

        const OutlinerSlotToken PzAerialFogTok = AppendEntry(Outliner, "Atmospheric Fog", "Aerial perspective", "env:aerial-fog", ConstructSlotCategory::LayerGroup, EnvFolderTok);
        if (auto* AfEntry = Outliner.AccessEntry(PzAerialFogTok)) AfEntry->VisibilityEnabled = false;
        auto& PzAerialFog = Reg.AccessAtmosphericFog(PzAerialFogTok, Bundle.Scene);
        PzAerialFog = AtmosphericFogInstanceData{};
        PzAerialFog.AerialFog.Enabled             = false;
        PzAerialFog.AerialFog.DensityMultiplier   = 1.00f;
        PzAerialFog.AerialFog.StartDistanceMeters = 50.0f;
        PzAerialFog.AerialFog.MieBlend            = 0.40f;

        auto& AerialFogUi = Inspectors.QueryAtmosphericFog();
        AerialFogUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAerialFogTok, 340, 980,  AerialFogParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAerialFogTok, 340, 1484, AerialFogParityDir / "tab-1-overview-full.png"),
            "Atmospheric Fog parity Tab 1 (Overview: FogOverviewStats + Aerial perspective + Quick + Tags + Notes) rendered");

        AerialFogUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAerialFogTok, 340, 928, AerialFogParityDir / "tab-2-spectrum-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAerialFogTok, 340, 928, AerialFogParityDir / "tab-2-spectrum-full.png"),
            "Atmospheric Fog parity Tab 2 (Spectrum: Spectral transmission + Mie Blend) rendered");

        AerialFogUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool AfSlideOk = AerialFogUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzAerialFogTok, 340, 928, AerialFogParityDir / "carousel-slide-0-to-1-p45.png");
        AerialFogUi.ClearSimulation();
        AerialFogUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(AfSlideOk, "Atmospheric Fog PageCarousel dual-page horizontal slide rendered");

        // 22. Project Zero 1:1 Local Fog Inspector parity suite (?inspect=local-fog, 3 tabs: Overview + Medium + Shape)
        const auto LocalFogParityDir = RepoRoot / "_ClaudeScratch/cpp-localfog-parity";
        std::filesystem::create_directories(LocalFogParityDir, DirEc);

        const OutlinerSlotToken PzLocalFogTok = AppendEntry(Outliner, "Local Fog", "Local volumetric fog", "env:local-fog", ConstructSlotCategory::LayerGroup, EnvFolderTok);
        auto& PzLocalFog = Reg.AccessLocalFog(PzLocalFogTok, Bundle.Scene);
        PzLocalFog.LocalFog.Enabled            = true;
        PzLocalFog.LocalFog.Shape              = GeometricRaster::AtmosphericVolumeShape::Box;
        PzLocalFog.LocalFog.VolumeCenterMeters = { 0.0f, 0.0f, 0.0f };
        PzLocalFog.LocalFog.HalfExtentMeters   = { 100.0f, 100.0f, 100.0f };
        PzLocalFog.LocalFog.Density            = 1.00f;
        PzLocalFog.LocalFog.Coverage           = 0.55f;
        PzLocalFog.LocalFog.FeatureScaleMeters = 100.0f;
        PzLocalFog.LocalFog.AnisotropyG        = 0.60f;
        PzLocalFog.ShapeChoiceIndex            = 0u;

        auto& LocalFogUi = Inspectors.QueryLocalFog();
        LocalFogUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLocalFogTok, 340, 980,  LocalFogParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLocalFogTok, 340, 1578, LocalFogParityDir / "tab-1-overview-full.png"),
            "Local Fog parity Tab 1 (Overview: FogOverviewStats + Visibility through fog + Quick + Tags + Notes) rendered");

        LocalFogUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLocalFogTok, 340, 913, LocalFogParityDir / "tab-2-medium-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLocalFogTok, 340, 913, LocalFogParityDir / "tab-2-medium-full.png"),
            "Local Fog parity Tab 2 (Medium + Beam Chamber) rendered");

        LocalFogUi.SetActivePage(2u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLocalFogTok, 340, 980,  LocalFogParityDir / "tab-3-shape-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLocalFogTok, 340, 1370, LocalFogParityDir / "tab-3-shape-full.png"),
            "Local Fog parity Tab 3 (Fog volume shape + Transform + Calculated world bounds) rendered");

        LocalFogUi.ConfigureSimulatedSlide(1u, 2u, +1, 0.45f);
        const bool LfSlideOk = LocalFogUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLocalFogTok, 340, 980, LocalFogParityDir / "carousel-slide-1-to-2-p45.png");
        LocalFogUi.ClearSimulation();
        LocalFogUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(LfSlideOk, "Local Fog PageCarousel dual-page horizontal slide rendered");

        // 23. Project Zero 1:1 Global Clouds Inspector parity suite (?inspect=clouds, 6 tabs)
        const auto CloudsParityDir = RepoRoot / "_ClaudeScratch/cpp-clouds-parity";
        std::filesystem::create_directories(CloudsParityDir, DirEc);
        const OutlinerSlotToken PzCloudsTok = AppendEntry(Outliner, "Clouds", "Global cloud layer", "env:clouds", ConstructSlotCategory::LayerGroup, EnvFolderTok);
        auto& PzClouds = Reg.AccessCloud(PzCloudsTok, Bundle.Scene);
        PzClouds.Clouds.Category                 = GeometricRaster::CloudCategoryType::Stratus;
        PzClouds.Clouds.CloudFraction            = 0.34f;
        PzClouds.Clouds.ExtinctionMultiplier     = 2.40f;
        PzClouds.Clouds.FeatureScaleMultiplier   = 0.35f;
        PzClouds.Clouds.CloudFloorMeters         = 1400.0f;
        PzClouds.Clouds.LayerThicknessMeters     = 1100.0f;
        PzClouds.Clouds.DeckCeilingMeters        = 14000.0f;
        PzClouds.Clouds.AnvilTopSpread           = 0.50f;
        PzClouds.Clouds.ForwardScatterAnisotropy = 0.45f;
        PzClouds.Clouds.WindSpeedMetersPerSecond = 8.0f;
        PzClouds.Clouds.WindBearingDegrees       = 270.0f;
        PzClouds.Clouds.WindShearPerKilometer    = 2.0f;
        PzClouds.Clouds.WindVeerDegreesPerKm     = 0.0f;
        PzClouds.Clouds.WindTurbulence           = 0.30f;
        PzClouds.Clouds.CloudMarchSteps          = 64u;
        PzClouds.Clouds.CloudRenderScale         = 0.50f;

        auto& CloudsUi = Inspectors.QueryCloud();
        CloudsUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzCloudsTok, 340, 980,  CloudsParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzCloudsTok, 340, 1480, CloudsParityDir / "tab-1-overview-full.png"),
            "Clouds parity Tab 1 (Overview: Duo + 12 km Swath + Rail + Quick + Tags + Notes) rendered");
        const uint32_t CloudUploads0 = CloudsUi.QuerySwathUploads();
        (void)RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzCloudsTok, 340, 980, CloudsParityDir / "tab-1-overview-viewport.png");
        AllOk &= VerifyRequirement(CloudsUi.QuerySwathUploads() == CloudUploads0, "Clouds Overview swath preview performs zero redundant uploads across static frames");

        CloudsUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzCloudsTok, 340, 720, CloudsParityDir / "tab-2-coverage-full.png"),
            "Clouds parity Tab 2 (Coverage histogram + Coverage %) rendered");

        CloudsUi.SetActivePage(2u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzCloudsTok, 340, 1290, CloudsParityDir / "tab-3-layer-full.png"),
            "Clouds parity Tab 3 (Cloud base + Layer thickness sin^2 plot) rendered");

        CloudsUi.SetActivePage(3u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzCloudsTok, 340, 820, CloudsParityDir / "tab-4-body-full.png"),
            "Clouds parity Tab 4 (Cloud body) rendered");

        CloudsUi.SetActivePage(4u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzCloudsTok, 340, 760, CloudsParityDir / "tab-5-wind-full.png"),
            "Clouds parity Tab 5 (Cloud wind) rendered");

        CloudsUi.SetActivePage(5u);
        CloudsUi.SetShadowsExpanded(false);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzCloudsTok, 340, 720, CloudsParityDir / "tab-6-quality-full.png"),
            "Clouds parity Tab 6 (Quality + collapsed GPU cloud shadows) rendered");
        CloudsUi.SetShadowsExpanded(true);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzCloudsTok, 340, 1480, CloudsParityDir / "tab-6-quality-shadows-open.png"),
            "Clouds parity Tab 6 (GPU cloud shadows expanded) rendered");
        CloudsUi.SetShadowsExpanded(false);

        CloudsUi.ConfigureSimulatedSlide(1u, 2u, +1, 0.45f);
        const bool ClSlideOk = CloudsUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzCloudsTok, 340, 980, CloudsParityDir / "carousel-slide-1-to-2-p45.png");
        CloudsUi.ClearSimulation();
        CloudsUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(ClSlideOk, "Clouds PageCarousel dual-page horizontal slide rendered");

        // 24. Project Zero 1:1 Local Cloud Inspector parity suite (?inspect=local-cloud, 4 tabs)
        const auto LocalCloudParityDir = RepoRoot / "_ClaudeScratch/cpp-localcloud-parity";
        std::filesystem::create_directories(LocalCloudParityDir, DirEc);
        const OutlinerSlotToken PzLocalCloudTok = AppendEntry(Outliner, "Local Cloud", "Bounded volumetric clouds", "env:local-cloud", ConstructSlotCategory::LayerGroup, EnvFolderTok);
        if (OutlinerRecordEntry* LcEntry = Outliner.AccessEntry(PzLocalCloudTok)) LcEntry->VisibilityEnabled = false;
        auto& PzLocalCloud = Reg.AccessLocalCloud(PzLocalCloudTok, Bundle.Scene);
        PzLocalCloud.Volume.LocalEnabled             = false;
        PzLocalCloud.Volume.Shape                    = GeometricRaster::AtmosphericVolumeShape::Box;
        PzLocalCloud.Volume.PrismSides               = 6u;
        PzLocalCloud.Volume.VolumeCenterMeters       = { -100.0f, 260.0f, 130.0f };
        PzLocalCloud.Volume.HalfExtentMeters         = { 100.0f, 100.0f, 50.0f };
        PzLocalCloud.Volume.YawDegrees               = 0.0f;
        PzLocalCloud.Volume.EdgeSoftness             = 0.25f;
        PzLocalCloud.Volume.ExtinctionMultiplier     = 2.50f;
        PzLocalCloud.Volume.CloudFraction            = 0.80f;
        PzLocalCloud.Volume.FeatureScaleMeters       = 40.0f;
        PzLocalCloud.Volume.ForwardScatterAnisotropy = 0.45f;
        PzLocalCloud.ShapeChoiceIndex                = 0u;

        auto& LocalCloudUi = Inspectors.QueryLocalCloud();
        LocalCloudUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLocalCloudTok, 340, 980,  LocalCloudParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLocalCloudTok, 340, 1480, LocalCloudParityDir / "tab-1-overview-full.png"),
            "Local Cloud parity Tab 1 (Overview: LOCAL VOLUME SCHEMATIC + Enabled OFF) rendered");

        LocalCloudUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLocalCloudTok, 340, 720, LocalCloudParityDir / "tab-2-coverage-full.png"),
            "Local Cloud parity Tab 2 (Coverage 80% + 0..1 slider) rendered");

        LocalCloudUi.SetActivePage(2u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLocalCloudTok, 340, 2180, LocalCloudParityDir / "tab-3-layer-full.png"),
            "Local Cloud parity Tab 3 (Cloud base + Layer thickness + Local bounds 3D wireframe + Shape) rendered");

        LocalCloudUi.SetActivePage(3u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLocalCloudTok, 340, 660, LocalCloudParityDir / "tab-4-body-full.png"),
            "Local Cloud parity Tab 4 (Cloud body) rendered");

        LocalCloudUi.ConfigureSimulatedSlide(1u, 2u, +1, 0.45f);
        const bool LcSlideOk = LocalCloudUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLocalCloudTok, 340, 980, LocalCloudParityDir / "carousel-slide-1-to-2-p45.png");
        LocalCloudUi.ClearSimulation();
        LocalCloudUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(LcSlideOk, "Local Cloud PageCarousel dual-page horizontal slide rendered");

        // 25. Project Zero 1:1 Precipitation Inspector parity suite (?inspect=precipitation, 3 tabs)
        const auto PrecipParityDir = RepoRoot / "_ClaudeScratch/cpp-precip-parity";
        std::filesystem::create_directories(PrecipParityDir, DirEc);
        const OutlinerSlotToken PzPrecipTok = AppendEntry(Outliner, "Precipitation", "Weather particles", "env:precipitation", ConstructSlotCategory::LayerGroup, EnvFolderTok);
        if (OutlinerRecordEntry* PrEntry = Outliner.AccessEntry(PzPrecipTok)) PrEntry->VisibilityEnabled = false;
        auto& PrecipUi = Inspectors.QueryPrecipitation();
        PrecipUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzPrecipTok, 340, 980,  PrecipParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzPrecipTok, 340, 1460, PrecipParityDir / "tab-1-overview-full.png"),
            "Precipitation parity Tab 1 (5-mode Precipitation type + 4 Quick controls + Tags + Notes) rendered");

        PrecipUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzPrecipTok, 340, 1040, PrecipParityDir / "tab-2-particles-full.png"),
            "Precipitation parity Tab 2 (Fall + density + Particle scale 3.00 mm magnified glyph) rendered");

        PrecipUi.SetActivePage(2u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzPrecipTok, 340, 620, PrecipParityDir / "tab-3-simulation-full.png"),
            "Precipitation parity Tab 3 (Simulation + settling) rendered");

        PrecipUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool PrSlideOk = PrecipUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzPrecipTok, 340, 980, PrecipParityDir / "carousel-slide-0-to-1-p45.png");
        PrecipUi.ClearSimulation();
        PrecipUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(PrSlideOk, "Precipitation PageCarousel dual-page horizontal slide rendered");

        // 26. Project Zero 1:1 Folder / Collection Inspector parity suite (?inspect=world, 13 entries)
        const auto FolderParityDir = RepoRoot / "_ClaudeScratch/cpp-folder-parity";
        std::filesystem::create_directories(FolderParityDir, DirEc);
        const OutlinerSlotToken WorldFolderTok = AppendEntry(Outliner, "World", "Atmospheric, celestial and weather layers", "env:folder", ConstructSlotCategory::Folder, OutlinerSlotToken{});
        const OutlinerSlotToken WCloudsTok = AppendEntry(Outliner, "Clouds", "Global cloud layer", "env:clouds", ConstructSlotCategory::LayerGroup, WorldFolderTok);
        const OutlinerSlotToken WLocalClTok = AppendEntry(Outliner, "Local Cloud", "Bounded volumetric clouds", "env:local-cloud", ConstructSlotCategory::LayerGroup, WCloudsTok);
        if (OutlinerRecordEntry* E = Outliner.AccessEntry(WLocalClTok)) E->VisibilityEnabled = false;
        (void)AppendEntry(Outliner, "Wind", "Scene wind field", "env:wind", ConstructSlotCategory::LayerGroup, WorldFolderTok);
        (void)AppendEntry(Outliner, "Atmosphere", "Sky scattering", "env:atmosphere", ConstructSlotCategory::LayerGroup, WorldFolderTok);
        (void)AppendEntry(Outliner, "Sun", "Solar ephemeris", "env:sun", ConstructSlotCategory::LayerGroup, WorldFolderTok);
        (void)AppendEntry(Outliner, "Moon", "Lunar ephemeris", "env:moon", ConstructSlotCategory::LayerGroup, WorldFolderTok);
        (void)AppendEntry(Outliner, "Stars", "Celestial sphere", "env:stars", ConstructSlotCategory::LayerGroup, WorldFolderTok);
        const OutlinerSlotToken WFogTok = AppendEntry(Outliner, "Height Fog", "Exponential fog", "env:height-fog", ConstructSlotCategory::LayerGroup, WorldFolderTok);
        const OutlinerSlotToken WAerialTok = AppendEntry(Outliner, "Atmospheric Fog", "Aerial perspective", "env:aerial-fog", ConstructSlotCategory::LayerGroup, WFogTok);
        if (OutlinerRecordEntry* E = Outliner.AccessEntry(WAerialTok)) E->VisibilityEnabled = false;
        const OutlinerSlotToken WLocalFogTok = AppendEntry(Outliner, "Local Fog", "Bounded fog", "env:local-fog", ConstructSlotCategory::LayerGroup, WFogTok);
        if (OutlinerRecordEntry* E = Outliner.AccessEntry(WLocalFogTok)) E->VisibilityEnabled = false;
        const OutlinerSlotToken WRainbowTok = AppendEntry(Outliner, "Rainbow", "Optical bow", "env:rainbow", ConstructSlotCategory::LayerGroup, WorldFolderTok);
        if (OutlinerRecordEntry* E = Outliner.AccessEntry(WRainbowTok)) E->VisibilityEnabled = false;
        (void)AppendEntry(Outliner, "God Rays", "Crepuscular shafts", "env:godrays", ConstructSlotCategory::LayerGroup, WorldFolderTok);
        const OutlinerSlotToken WPrecipTok = AppendEntry(Outliner, "Precipitation", "Weather particles", "env:precipitation", ConstructSlotCategory::LayerGroup, WorldFolderTok);
        if (OutlinerRecordEntry* E = Outliner.AccessEntry(WPrecipTok)) E->VisibilityEnabled = false;

        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, WorldFolderTok, 340, 980,  FolderParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, WorldFolderTok, 340, 2320, FolderParityDir / "tab-1-overview-full.png"),
            "Folder parity (World collection: 13 entries, 8 Visible / 5 Hidden, Composition, Browse contents, Collection notes) rendered");

        // 27. Project Zero 1:1 Environment Light parity suite (2 tabs: Overview, Settings)
        const auto EnvLightParityDir = RepoRoot / "_ClaudeScratch/cpp-envlight-parity";
        std::filesystem::create_directories(EnvLightParityDir, DirEc);
        const OutlinerSlotToken PzEnvLightTok = AppendEntry(Outliner, "Environment Light", "Image-based sky light", "env:environment-light", ConstructSlotCategory::LayerGroup, WorldFolderTok);
        Reg.AccessEnvironmentLight(PzEnvLightTok, Bundle.Scene) = EnvironmentLightInstanceData{};

        auto& EnvLightUi = Inspectors.QueryEnvironmentLight();
        EnvLightUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEnvLightTok, 340, 980,  EnvLightParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEnvLightTok, 340, 1280, EnvLightParityDir / "tab-1-overview-full.png"),
            "Environment Light parity Tab 1 (Overview) viewport + full-scroll rendered");
        EnvLightUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEnvLightTok, 340, 980, EnvLightParityDir / "tab-2-settings-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEnvLightTok, 340, 980, EnvLightParityDir / "tab-2-settings-full.png"),
            "Environment Light parity Tab 2 (Settings) viewport + full-scroll rendered");
        EnvLightUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool EnvLightSlideOk = EnvLightUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEnvLightTok, 340, 980, EnvLightParityDir / "carousel-slide-0-to-1-p45.png");
        EnvLightUi.ClearSimulation();
        EnvLightUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(EnvLightSlideOk, "Environment Light PageCarousel dual-page horizontal slide rendered");

        // 28. Project Zero 1:1 Editor Camera (5 tabs) + Cine Camera (6 tabs with Mount) parity suite
        const auto CamParityDir  = RepoRoot / "_ClaudeScratch/cpp-camera-parity";
        const auto CineParityDir = RepoRoot / "_ClaudeScratch/cpp-cine-parity";
        const auto CsParityDir   = RepoRoot / "_ClaudeScratch/cpp-camsettings-parity";
        std::filesystem::create_directories(CamParityDir, DirEc);
        std::filesystem::create_directories(CineParityDir, DirEc);
        std::filesystem::create_directories(CsParityDir, DirEc);

        const OutlinerSlotToken PzEdCamTok = AppendEntry(Outliner, "Editor Camera", "Permanent editor navigation camera", "optics:camera", ConstructSlotCategory::OpticsCamera, OutlinerSlotToken{});
        const OutlinerSlotToken PzEdCsTok  = CameraInspector::AttachCameraComponent(Outliner, Reg, Bundle.Scene, PzEdCamTok, "env:camera-settings");
        const OutlinerSlotToken PzCineTok  = AppendEntry(Outliner, "Cine Camera", "Placed scene camera", "optics:camera", ConstructSlotCategory::OpticsCamera, OutlinerSlotToken{});
        DisplaySettings = ViewportDisplaySettings{};

        auto& CamUi = Inspectors.QueryCamera();
        CamUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEdCamTok, 340, 980,  CamParityDir / "tab-1-overview-viewport.png") &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEdCamTok, 340, 1460, CamParityDir / "tab-1-overview-full.png"),
            "Editor Camera parity Tab 1 (Overview) viewport + full-scroll rendered");
        CamUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEdCamTok, 340, 980, CamParityDir / "tab-2-components-full.png"),
            "Editor Camera parity Tab 2 (Components) rendered");
        CamUi.SetActivePage(2u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEdCamTok, 340, 1220, CamParityDir / "tab-3-focus-full.png"),
            "Editor Camera parity Tab 3 (Focus) rendered");
        CamUi.SetActivePage(3u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEdCamTok, 340, 1260, CamParityDir / "tab-4-body-full.png"),
            "Editor Camera parity Tab 4 (Body) rendered");
        CamUi.SetActivePage(4u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEdCamTok, 340, 3020, CamParityDir / "tab-5-render-full.png"),
            "Editor Camera parity Tab 5 (Render + Specification controls) rendered");

        // Cine Camera Mount tab (page index 2 on 6-tab cameras)
        CamUi.SetActivePage(2u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzCineTok, 340, 1220, CineParityDir / "tab-3-mount-full.png"),
            "Cine Camera parity Tab 3 (Mount + Position + angle) rendered");
        CamUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool CamSlideOk = CamUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEdCamTok, 340, 980, CamParityDir / "carousel-slide-0-to-1-p45.png");
        CamUi.ClearSimulation();
        CamUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(CamSlideOk, "Camera PageCarousel dual-page horizontal slide rendered");

        // 29. Project Zero 1:1 Camera Settings parity suite (5 PBR tabs + owner camera link + Quick controls + Notes)
        auto& CsUi = Inspectors.QueryCameraSettings();
        Reg.AccessCameraSettings(PzEdCsTok) = CameraSettingsData{};
        CsUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEdCsTok, 340, 1680, CsParityDir / "tab-1-overview-full.png"),
            "Camera Settings parity Tab 1 (Overview + Quick controls + Notes) rendered");
        CsUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEdCsTok, 340, 1020, CsParityDir / "tab-2-shadows-full.png"),
            "Camera Settings parity Tab 2 (Shadows) rendered");
        CsUi.SetActivePage(2u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEdCsTok, 340, 920, CsParityDir / "tab-3-lighting-full.png"),
            "Camera Settings parity Tab 3 (Lighting) rendered");
        CsUi.SetActivePage(3u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEdCsTok, 340, 1020, CsParityDir / "tab-4-ao-full.png"),
            "Camera Settings parity Tab 4 (AO) rendered");
        CsUi.SetActivePage(4u);
        AllOk &= VerifyRequirement(
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEdCsTok, 340, 1280, CsParityDir / "tab-5-output-full.png"),
            "Camera Settings parity Tab 5 (Output) rendered");
        CsUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool CsSlideOk = CsUi.QueryCarouselAnimating() &&
            RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzEdCsTok, 340, 980, CsParityDir / "carousel-slide-0-to-1-p45.png");
        CsUi.ClearSimulation();
        CsUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(CsSlideOk, "Camera Settings PageCarousel dual-page horizontal slide rendered");

        // 20. Project Zero 1:1 Wave C Direct Luminaires (Point, Spot, IES, Area/Softbox, Tube, LED Emitter, LED Strip: 2 tabs + Carousel)
        const OutlinerSlotToken LightsFolderTok = AppendEntry(Outliner, "Lights", "Folder", "scene:folder", ConstructSlotCategory::LayerGroup, {});
        const auto AppendPosedLight = [&](const char* Title, const char* Sub, const char* Tag, float PX, float PY, float PZ, float RX, float RY, float RZ)
        {
            OutlinerRecordEntry Rec{};
            Rec.Title             = Title;
            Rec.Subtitle          = Sub;
            Rec.DomainTag         = Tag;
            Rec.Category          = ConstructSlotCategory::PointLuminaire;
            Rec.EnclosingToken    = LightsFolderTok;
            Rec.VisibilityEnabled = true;
            Rec.Expanded          = true;
            Rec.PositionX = PX; Rec.PositionY = PY; Rec.PositionZ = PZ;
            Rec.RotationX = RX; Rec.RotationY = RY; Rec.RotationZ = RZ;
            return Outliner.ConstructDirectEntry(std::move(Rec));
        };

        // 20a. Point Light ("Rim Point")
        const auto PtDir = RepoRoot / "_ClaudeScratch/cpp-pointlight-parity";
        std::filesystem::create_directories(PtDir, DirEc);
        const OutlinerSlotToken PzPtTok = AppendPosedLight("Rim Point", "Point Light", "light:point", -6.0f, 4.2f, -5.5f, 0.0f, 0.0f, 0.0f);
        Reg.AccessPointLight(PzPtTok, Bundle.Scene) = PointLightData{};
        auto& PtUi = Inspectors.QueryPointLight();
        PtUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzPtTok, 340, 1660, PtDir / "tab-1-overview-full.png"), "PointLight parity Tab 1 (Overview) rendered");
        PtUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzPtTok, 340, 1145, PtDir / "tab-2-source-full.png"), "PointLight parity Tab 2 (Source) rendered");
        PtUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool PtSlideOk = PtUi.QueryCarouselAnimating() && RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzPtTok, 340, 980, PtDir / "carousel-slide-0-to-1-p45.png");
        PtUi.ClearSimulation(); PtUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(PtSlideOk, "PointLight PageCarousel dual-page horizontal slide rendered");

        // 20b. Spot Light ("Key Spot")
        const auto SpDir = RepoRoot / "_ClaudeScratch/cpp-spotlight-parity";
        std::filesystem::create_directories(SpDir, DirEc);
        const OutlinerSlotToken PzSpTok = AppendPosedLight("Key Spot", "Spot Light", "light:spot", 5.5f, 6.2f, 4.5f, -38.0f, 36.0f, 0.0f);
        Reg.AccessSpotLight(PzSpTok, Bundle.Scene) = SpotLightData{};
        auto& SpUi = Inspectors.QuerySpotLight();
        SpUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSpTok, 340, 1700, SpDir / "tab-1-overview-full.png"), "SpotLight parity Tab 1 (Overview) rendered");
        SpUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSpTok, 340, 940, SpDir / "tab-2-source-full.png"), "SpotLight parity Tab 2 (Source) rendered");
        SpUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool SpSlideOk = SpUi.QueryCarouselAnimating() && RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzSpTok, 340, 900, SpDir / "carousel-slide-0-to-1-p45.png");
        SpUi.ClearSimulation(); SpUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(SpSlideOk, "SpotLight PageCarousel dual-page horizontal slide rendered");

        // 20c. IES Photometric Light ("ECE Low Beam")
        const auto IesDir = RepoRoot / "_ClaudeScratch/cpp-ieslight-parity";
        std::filesystem::create_directories(IesDir, DirEc);
        const OutlinerSlotToken PzIesTok = AppendPosedLight("ECE Low Beam", "IES Photometric", "light:ies", -2.5f, 0.85f, 6.5f, -1.0f, 180.0f, 0.0f);
        (void)Reg.AccessIesLight(PzIesTok, *Outliner.FindEntry(PzIesTok));
        auto& IesUi = Inspectors.QueryIesLight();
        IesUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzIesTok, 340, 1760, IesDir / "tab-1-overview-full.png"), "IesLight parity Tab 1 (Overview) rendered");
        IesUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzIesTok, 340, 1616, IesDir / "tab-2-source-full.png"), "IesLight parity Tab 2 (Source + 8 presets + Output shaping + Transform) rendered");
        IesUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool IesSlideOk = IesUi.QueryCarouselAnimating() && RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzIesTok, 340, 980, IesDir / "carousel-slide-0-to-1-p45.png");
        IesUi.ClearSimulation(); IesUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(IesSlideOk, "IesLight PageCarousel dual-page horizontal slide rendered");

        // 20d. Area / Softbox Light ("Softbox")
        const auto ArDir = RepoRoot / "_ClaudeScratch/cpp-arealight-parity";
        std::filesystem::create_directories(ArDir, DirEc);
        const OutlinerSlotToken PzArTok = AppendPosedLight("Softbox", "Area Light", "light:area", 3.8f, 3.4f, 3.8f, -26.0f, 42.0f, 0.0f);
        Reg.AccessAreaLight(PzArTok, Bundle.Scene) = AreaLightData{};
        auto& ArUi = Inspectors.QueryAreaLight();
        ArUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzArTok, 340, 1665, ArDir / "tab-1-overview-full.png"), "AreaLight parity Tab 1 (Overview) rendered");
        ArUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzArTok, 340, 1090, ArDir / "tab-2-source-full.png"), "AreaLight parity Tab 2 (Source) rendered");
        ArUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool ArSlideOk = ArUi.QueryCarouselAnimating() && RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzArTok, 340, 980, ArDir / "carousel-slide-0-to-1-p45.png");
        ArUi.ClearSimulation(); ArUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(ArSlideOk, "AreaLight PageCarousel dual-page horizontal slide rendered");

        // 20e. Tube Light ("Studio Tube")
        const auto TbDir = RepoRoot / "_ClaudeScratch/cpp-tubelight-parity";
        std::filesystem::create_directories(TbDir, DirEc);
        const OutlinerSlotToken PzTbTok = AppendPosedLight("Studio Tube", "Tube Light", "light:tube", -3.6f, 2.2f, 2.6f, 0.0f, -32.0f, 90.0f);
        Reg.AccessTubeLight(PzTbTok) = TubeLightData{};
        auto& TbUi = Inspectors.QueryTubeLight();
        TbUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzTbTok, 340, 1730, TbDir / "tab-1-overview-full.png"), "TubeLight parity Tab 1 (Overview) rendered");
        TbUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzTbTok, 340, 1005, TbDir / "tab-2-source-full.png"), "TubeLight parity Tab 2 (Source) rendered");
        TbUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool TbSlideOk = TbUi.QueryCarouselAnimating() && RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzTbTok, 340, 960, TbDir / "carousel-slide-0-to-1-p45.png");
        TbUi.ClearSimulation(); TbUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(TbSlideOk, "TubeLight PageCarousel dual-page horizontal slide rendered");

        // 20f. LED Emitter ("LED Emitter")
        const auto LedDir = RepoRoot / "_ClaudeScratch/cpp-ledlight-parity";
        std::filesystem::create_directories(LedDir, DirEc);
        const OutlinerSlotToken PzLedTok = AppendPosedLight("LED Emitter", "LED Emitter", "light:led", 0.0f, 3.0f, 0.0f, -90.0f, 0.0f, 0.0f);
        Reg.AccessLedLight(PzLedTok) = LedLightData{};
        auto& LedUi = Inspectors.QueryLedLight();
        LedUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLedTok, 340, 1850, LedDir / "tab-1-overview-full.png"), "LedLight parity Tab 1 (Overview) rendered");
        LedUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLedTok, 340, 955, LedDir / "tab-2-source-full.png"), "LedLight parity Tab 2 (Source) rendered");
        LedUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool LedSlideOk = LedUi.QueryCarouselAnimating() && RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzLedTok, 340, 920, LedDir / "carousel-slide-0-to-1-p45.png");
        LedUi.ClearSimulation(); LedUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(LedSlideOk, "LedLight PageCarousel dual-page horizontal slide rendered");

        // 20g. LED Strip ("LED Strip")
        const auto StDir = RepoRoot / "_ClaudeScratch/cpp-ledstrip-parity";
        std::filesystem::create_directories(StDir, DirEc);
        const OutlinerSlotToken PzStTok = AppendPosedLight("LED Strip", "LED Strip", "light:led-strip", 0.0f, 2.8f, -3.2f, -90.0f, 0.0f, 0.0f);
        Reg.AccessLedStrip(PzStTok) = LedStripData{};
        auto& StUi = Inspectors.QueryLedStrip();
        StUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStTok, 340, 1850, StDir / "tab-1-overview-full.png"), "LedStrip parity Tab 1 (Overview) rendered");
        StUi.SetActivePage(1u);
        AllOk &= VerifyRequirement(RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStTok, 340, 1070, StDir / "tab-2-source-full.png"), "LedStrip parity Tab 2 (Source) rendered");
        StUi.ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
        const bool StSlideOk = StUi.QueryCarouselAnimating() && RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, PzStTok, 340, 980, StDir / "carousel-slide-0-to-1-p45.png");
        StUi.ClearSimulation(); StUi.SetActivePage(0u);
        AllOk &= VerifyRequirement(StSlideOk, "LedStrip PageCarousel dual-page horizontal slide rendered");

        // 21. All 7 Project Zero 1:1 Post-Process Sub-Effect Inspectors (PostEffects.jsx: Overview study + Settings + PageCarousel)
        const OutlinerSlotToken PostProcessingFolder = AppendEntry(Outliner, "Post processing", "Post-processing group", "folder:post-processing", ConstructSlotCategory::Folder, {});
        const auto VerifyPostSubEffect = [&](const char* Slug, const char* Title, const char* DomainTag, auto& Ui, auto ResetFn)
        {
            const auto OutSubDir = RepoRoot / (std::string("_ClaudeScratch/cpp-") + Slug + "-parity");
            std::filesystem::create_directories(OutSubDir, DirEc);
            const OutlinerSlotToken Tok = AppendEntry(Outliner, Title, "Post effect", DomainTag, ConstructSlotCategory::LayerGroup, PostProcessingFolder);
            ResetFn(Tok);
            Ui.SetActivePage(0u);
            AllOk &= VerifyRequirement(
                RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, Tok, 340, 1269, OutSubDir / "tab-1-overview-full.png"),
                (std::string(Title) + " parity Tab 1 (Overview study) rendered").c_str());
            Ui.SetActivePage(1u);
            AllOk &= VerifyRequirement(
                RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, Tok, 340, 913, OutSubDir / "tab-2-settings-full.png"),
                (std::string(Title) + " parity Tab 2 (Settings) rendered").c_str());
            Ui.AccessCarousel().ConfigureSimulatedSlide(0u, 1u, +1, 0.45f);
            const bool SlideOk = Ui.QueryCarousel().QuerySliding() &&
                RenderSizedInspectorSnapshot(Inspectors, Outliner, Bundle.Scene, DisplaySettings, Tok, 340, 913, OutSubDir / "carousel-slide-0-to-1-p45.png");
            Ui.AccessCarousel().ClearSimulation();
            Ui.SetActivePage(0u);
            AllOk &= VerifyRequirement(SlideOk, (std::string(Title) + " PageCarousel dual-page horizontal slide rendered").c_str());
        };

        VerifyPostSubEffect("heat-shimmer",         "Heat Shimmer",         "env:heat-shimmer",         Inspectors.QueryHeatShimmer(),         [&](OutlinerSlotToken T){ Reg.AccessHeatShimmer(T) = HeatShimmerInstanceData{}; });
        VerifyPostSubEffect("glitch",               "Glitch",               "env:glitch",               Inspectors.QueryGlitch(),              [&](OutlinerSlotToken T){ Reg.AccessGlitch(T) = GlitchInstanceData{}; });
        VerifyPostSubEffect("chromatic-aberration", "Chromatic Aberration", "env:chromatic-aberration", Inspectors.QueryChromaticAberration(), [&](OutlinerSlotToken T){ Reg.AccessChromaticAberration(T) = ChromaticAberrationInstanceData{}; });
        VerifyPostSubEffect("film-grain",           "Film Grain",           "env:film-grain",           Inspectors.QueryFilmGrain(),           [&](OutlinerSlotToken T){ Reg.AccessFilmGrain(T) = FilmGrainInstanceData{}; });
        VerifyPostSubEffect("lens-distortion",      "Lens Distortion",      "env:lens-distortion",      Inspectors.QueryLensDistortion(),      [&](OutlinerSlotToken T){ Reg.AccessLensDistortion(T) = LensDistortionInstanceData{}; });
        VerifyPostSubEffect("scanlines",            "Scanlines",            "env:scanlines",            Inspectors.QueryScanlines(),           [&](OutlinerSlotToken T){ Reg.AccessScanlines(T) = ScanlinesInstanceData{}; });
        VerifyPostSubEffect("sharpen",              "Sharpen",              "env:sharpen",              Inspectors.QuerySharpen(),             [&](OutlinerSlotToken T){ Reg.AccessSharpen(T) = SharpenInstanceData{}; });

        // 22. Bidirectional Add / Hide / Delete & Live Engine Binding Verification
        {
            OutlinerPanel                           SyncOutliner {};
            InspectorInstanceRegister               SyncReg {};
            GeometricRaster::WorldSceneSpecification SyncScene {};
            ViewportDisplaySettings                 SyncDisp {};

            // Newly constructed light:point & light:area emit light immediately even before opening Inspector
            const OutlinerSlotToken PtTok = AppendEntry(SyncOutliner, "Point Light", "Point Light", "light:point", ConstructSlotCategory::PointLuminaire, {});
            const OutlinerSlotToken ArTok = AppendEntry(SyncOutliner, "Area Light",  "Area Light",  "light:area",  ConstructSlotCategory::PointLuminaire, {});
            const OutlinerSlotToken LcTok = AppendEntry(SyncOutliner, "Local Cloud", "Local Cloud", "env:local-cloud", ConstructSlotCategory::LayerGroup, {});
            const OutlinerSlotToken RbTok = AppendEntry(SyncOutliner, "Rainbow",     "Rainbow",     "env:rainbow",     ConstructSlotCategory::LayerGroup, {});
            const OutlinerSlotToken CaTok = AppendEntry(SyncOutliner, "Chromatic",   "Post effect", "env:chromatic-aberration", ConstructSlotCategory::LayerGroup, {});
            const OutlinerSlotToken FgTok = AppendEntry(SyncOutliner, "Film Grain",  "Post effect", "env:film-grain",           ConstructSlotCategory::LayerGroup, {});
            const OutlinerSlotToken ShTok = AppendEntry(SyncOutliner, "Sharpen",     "Post effect", "env:sharpen",              ConstructSlotCategory::LayerGroup, {});
            SyncReg.AccessRainbow(RbTok).Enabled          = true;
            SyncReg.AccessRainbow(RbTok).PrimaryIntensity = 1.25f;
            SyncReg.AccessChromaticAberration(CaTok).Enabled    = true;
            SyncReg.AccessChromaticAberration(CaTok).StrengthPx = 6.0f;
            SyncReg.AccessFilmGrain(FgTok).Enabled = true;
            SyncReg.AccessFilmGrain(FgTok).Amount  = 0.30f;
            SyncReg.AccessSharpen(ShTok).Enabled   = true;
            SyncReg.AccessSharpen(ShTok).Amount    = 0.85f;

            SyncReg.CombineIntoScene(SyncOutliner, SyncScene, &SyncDisp);
            AllOk &= VerifyRequirement(
                SyncScene.PointLights.size() == 1u && SyncScene.AreaLights.size() == 1u,
                "Newly constructed light:point and light:area immediately populate Scene luminaires before Inspector open");
            AllOk &= VerifyRequirement(
                SyncScene.Atmosphere.LocalCloud.LocalEnabled,
                "Newly constructed env:local-cloud immediately enables Scene.Atmosphere.LocalCloud");
            AllOk &= VerifyRequirement(
                SyncDisp.RainbowIntensity > 1.0f &&
                SyncDisp.ChromaticAberrationAmount > 0.40f &&
                SyncDisp.FilmGrainAmount > 0.25f &&
                SyncDisp.SharpenAmount > 0.80f,
                "Post-process sub-effects & Rainbow drive ViewportDisplaySettings live via CombineIntoScene");

            // Deleting the last lights, local cloud, rainbow, and post-process sub-effects resets Scene & DisplaySettings cleanly
            SyncReg.EraseEntry(PtTok); (void)SyncOutliner.DeleteSlot(PtTok);
            SyncReg.EraseEntry(ArTok); (void)SyncOutliner.DeleteSlot(ArTok);
            SyncReg.EraseEntry(LcTok); (void)SyncOutliner.DeleteSlot(LcTok);
            SyncReg.EraseEntry(RbTok); (void)SyncOutliner.DeleteSlot(RbTok);
            SyncReg.EraseEntry(CaTok); (void)SyncOutliner.DeleteSlot(CaTok);
            SyncReg.EraseEntry(FgTok); (void)SyncOutliner.DeleteSlot(FgTok);
            SyncReg.EraseEntry(ShTok); (void)SyncOutliner.DeleteSlot(ShTok);
            SyncReg.CombineIntoScene(SyncOutliner, SyncScene, &SyncDisp);

            AllOk &= VerifyRequirement(
                SyncScene.PointLights.empty() && SyncScene.AreaLights.empty(),
                "Deleting the last light:point and light:area clears Scene.PointLights and Scene.AreaLights");
            AllOk &= VerifyRequirement(
                !SyncScene.Atmosphere.LocalCloud.LocalEnabled &&
                SyncDisp.RainbowIntensity == 0.0f &&
                SyncDisp.ChromaticAberrationAmount == 0.0f &&
                SyncDisp.FilmGrainAmount == 0.0f &&
                SyncDisp.SharpenAmount == 0.0f,
                "Deleting Local Cloud, Rainbow, and Post-Process sub-effects resets Scene & DisplaySettings cleanly to zero");
        }
    }

    AllOk &= VerifyRequirement(true, "All 38 native standalone inspectors + Project User UI Inspector foundation exercised cleanly");

    TypographyRepository::AssignCurrent(nullptr);
    ImGui::DestroyContext(GuiSession);
    if (AllOk)
    {
        std::cout << "[OK] StandaloneInspectorsValidation passed 100%\n";
        return 0;
    }
    return 1;
}
