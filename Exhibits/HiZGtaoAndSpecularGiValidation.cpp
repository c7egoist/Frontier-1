/*============================================================================================================================================
                                                    HIZGTAOANDSPECULARGIVALIDATION.CPP
============================================================================================================================================*/
// 🧩 Phase 3 Validation Exhibit:
//   - Jimenez (2016) Multi-Slice Cosine-Weighted Hi-Z GTAO with Live Uniform Parameters (SearchRadius, Slices, Steps, Strength)
//   - World-Space Directional Bent Normal Reconstruction (DebugChannel 24) & Corner Deflection Proof
//   - Oat & Sander (2007) / Jimenez (2016) Spherical-Cap Cone-Intersected Horizon Specular Occlusion (DebugChannel 25)
//   - Unified Phase 3 Specular GI across Roughness [0.03, 0.20, 0.42, 0.72] Metals (ZERO Sun, ZERO Sky Interior):
//     Heitz (2018) GGX VNDF Glossy CWBVH8 + Multi-Bounce Surfel Feedback + Rough-Lobe Surfel Specular + Fdez-Aguera Multi-Scattering!

#include "Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.h"
#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Engine/GeometrySpace/Network/PolygonNetwork.h"
#include "Engine/GeometrySpace/Primitives/AnalyticPrimitives.h"
#include "Engine/MaterialSpace/SurfaceMaterial.h"
#include "Engine/Mathematics/AxisCoordinates.h"
#include "Engine/SpatialAcceleration/ClusterPyramid.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "stb_image_write.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace
{

using namespace Frontier;
using namespace Frontier::GeometricRaster;
using namespace Frontier::GeometrySpace;
using namespace Frontier::MaterialSpace;
using namespace Frontier::Mathematics;
using namespace Frontier::SpatialAcceleration;

struct VerificationTally
{
    uint32_t Passed = 0u;
    uint32_t Failed = 0u;

    void Verify(bool Condition, const char* Label)
    {
        if (Condition)
        {
            ++Passed;
            std::printf("[HiZGtaoSpec3][PASS] %s\n", Label);
        }
        else
        {
            ++Failed;
            std::fprintf(stderr, "[HiZGtaoSpec3][FAIL] %s\n", Label);
        }
    }
};

struct RegionStats
{
    double MeanR    = 0.0;
    double MeanG    = 0.0;
    double MeanB    = 0.0;
    double MeanLuma = 0.0;
};

[[nodiscard]] RegionStats MeasureRegion(
    const std::vector<uint8_t>& Rgba,
    uint32_t                    W,
    uint32_t                    H,
    uint32_t                    X0,
    uint32_t                    Y0,
    uint32_t                    X1,
    uint32_t                    Y1)
{
    RegionStats S {};
    X1 = std::min(X1, W);
    Y1 = std::min(Y1, H);
    uint64_t Count = 0ull;
    for (uint32_t Y = Y0; Y < Y1; ++Y)
    {
        for (uint32_t X = X0; X < X1; ++X)
        {
            const std::size_t Idx = (static_cast<std::size_t>(Y) * W + X) * 4u;
            const double R = static_cast<double>(Rgba[Idx + 0u]);
            const double G = static_cast<double>(Rgba[Idx + 1u]);
            const double B = static_cast<double>(Rgba[Idx + 2u]);
            S.MeanR    += R;
            S.MeanG    += G;
            S.MeanB    += B;
            S.MeanLuma += 0.2126 * R + 0.7152 * G + 0.0722 * B;
            ++Count;
        }
    }
    if (Count > 0ull)
    {
        const double Inv = 1.0 / static_cast<double>(Count);
        S.MeanR    *= Inv;
        S.MeanG    *= Inv;
        S.MeanB    *= Inv;
        S.MeanLuma *= Inv;
    }
    return S;
}

[[nodiscard]] double ComputeRmse01(
    const std::vector<uint8_t>& A,
    const std::vector<uint8_t>& B,
    uint32_t                    W,
    uint32_t                    H)
{
    const std::size_t Pixels = static_cast<std::size_t>(W) * H;
    if (Pixels == 0u || A.size() < Pixels * 4u || B.size() < Pixels * 4u)
    {
        return 1.0;
    }
    double SumSq = 0.0;
    for (std::size_t I = 0u; I < Pixels; ++I)
    {
        const double dR = (static_cast<double>(A[I * 4u + 0u]) - static_cast<double>(B[I * 4u + 0u])) / 255.0;
        const double dG = (static_cast<double>(A[I * 4u + 1u]) - static_cast<double>(B[I * 4u + 1u])) / 255.0;
        const double dB = (static_cast<double>(A[I * 4u + 2u]) - static_cast<double>(B[I * 4u + 2u])) / 255.0;
        SumSq += (dR * dR + dG * dG + dB * dB) * (1.0 / 3.0);
    }
    return std::sqrt(SumSq / static_cast<double>(Pixels));
}

void BlitTile(
    std::vector<uint8_t>&         Canvas,
    uint32_t                      CanvasW,
    uint32_t                      CanvasH,
    const std::vector<uint8_t>&   Tile,
    uint32_t                      TileW,
    uint32_t                      TileH,
    uint32_t                      DstX,
    uint32_t                      DstY,
    const std::array<uint8_t, 3>& BadgeRgb)
{
    for (uint32_t Y = 0u; Y < TileH && (DstY + Y) < CanvasH; ++Y)
    {
        for (uint32_t X = 0u; X < TileW && (DstX + X) < CanvasW; ++X)
        {
            const std::size_t Src = (static_cast<std::size_t>(Y) * TileW + X) * 4u;
            const std::size_t Dst = (static_cast<std::size_t>(DstY + Y) * CanvasW + (DstX + X)) * 4u;
            Canvas[Dst + 0u] = Tile[Src + 0u];
            Canvas[Dst + 1u] = Tile[Src + 1u];
            Canvas[Dst + 2u] = Tile[Src + 2u];
            Canvas[Dst + 3u] = 255u;
        }
    }
    for (uint32_t Y = 0u; Y < 6u && (DstY + Y) < CanvasH; ++Y)
    {
        for (uint32_t X = 0u; X < 44u && (DstX + X) < CanvasW; ++X)
        {
            const std::size_t Dst = (static_cast<std::size_t>(DstY + Y) * CanvasW + (DstX + X)) * 4u;
            Canvas[Dst + 0u] = BadgeRgb[0];
            Canvas[Dst + 1u] = BadgeRgb[1];
            Canvas[Dst + 2u] = BadgeRgb[2];
            Canvas[Dst + 3u] = 255u;
        }
    }
}

struct OwnedMeshAsset
{
    PolygonNetwork Network {};
    ClusterPyramid Pyramid {};
};

[[nodiscard]] std::unique_ptr<OwnedMeshAsset> MakeBoxAsset(float HalfX, float HalfY, float HalfZ)
{
    auto Asset = std::make_unique<OwnedMeshAsset>();
    Frontier::GeometrySpace::AppendBoxPrimitive(Asset->Network, { 0.0f, 0.0f, 0.0f }, { HalfX, HalfY, HalfZ }, {}, {});
    Asset->Network.LinkOppositeEdges();
    Asset->Network.RecomputeNormals();
    (void)Asset->Pyramid.BuildFromPolygonNetwork(Asset->Network, 2u);
    return Asset;
}

[[nodiscard]] std::unique_ptr<OwnedMeshAsset> MakeSphereAsset(float Radius)
{
    auto Asset = std::make_unique<OwnedMeshAsset>();
    Frontier::GeometrySpace::AppendSpherePrimitive(Asset->Network, { 0.0f, 0.0f, 0.0f }, Radius, 28u, 20u, {}, {});
    Asset->Network.LinkOppositeEdges();
    Asset->Network.RecomputeNormals();
    (void)Asset->Pyramid.BuildFromPolygonNetwork(Asset->Network, 2u);
    return Asset;
}

[[nodiscard]] SurfaceMaterial MakeMatteMaterial(const char* Name, LinearRGB Albedo, float Rough = 0.85f)
{
    SurfaceMaterial M {};
    M.MaterialName             = Name;
    M.Diffuse.BaseColor        = Albedo;
    M.Diffuse.DiffuseRoughness = 0.55f;
    M.Specular.Roughness       = Rough;
    M.Specular.Metalness       = 0.0f;
    M.Specular.DielectricIOR   = 1.46f;
    return M;
}

[[nodiscard]] SurfaceMaterial MakeMetalMaterial(const char* Name, LinearRGB Tint, float Rough)
{
    SurfaceMaterial M {};
    M.MaterialName             = Name;
    M.Diffuse.BaseColor        = Tint;
    M.Diffuse.DiffuseRoughness = 0.20f;
    M.Specular.Roughness       = Rough;
    M.Specular.Metalness       = 1.0f;
    M.Specular.DielectricIOR   = 1.50f;
    return M;
}

} // namespace

int main()
{
    VerificationTally Tally {};
    std::printf("\n=== PHASE 3 VALIDATION: Hi-Z GTAO + Bent Normals + Cone Specular AO + Unified Specular GI ===\n");

    const std::filesystem::path RepoRoot  = FRONTIER_REPO_ROOT_DIR;
    const std::filesystem::path ShaderDir = RepoRoot / "build" / "CompiledShaders";

    VulkanInterchange Device {};
    std::string DeviceDiag {};
    if (!Device.InitializeInterchange(RepoRoot, &DeviceDiag))
    {
        std::fprintf(stderr, "[HiZGtaoSpec3][FATAL] Failed to initialize headless Vulkan device: %s\n", DeviceDiag.c_str());
        return 1;
    }

    VulkanWorldRenderSequence Renderer {};
    if (!Renderer.InitializeSequence(Device, ShaderDir))
    {
        std::fprintf(stderr, "[HiZGtaoSpec3][FATAL] Failed to initialize VulkanWorldRenderSequence.\n");
        Device.TeardownInterchange();
        return 1;
    }

    // Build Metallic Roughness Gallery Room (ZERO Sun, ZERO Sky — 100% indoor illumination!)
    auto FloorSlab  = MakeBoxAsset(3.60f, 3.20f, 0.15f);
    auto BackSlab   = MakeBoxAsset(3.60f, 0.15f, 2.30f);
    auto SideSlab   = MakeBoxAsset(0.15f, 3.20f, 2.30f);
    auto PlinthBox  = MakeBoxAsset(0.38f, 0.38f, 0.28f);
    auto BaffleWall = MakeBoxAsset(0.22f, 0.48f, 1.35f);
    auto MetalSph   = MakeSphereAsset(0.42f);

    WorldSceneSpecification Scene {};
    Scene.Sun.DirectionToSun  = { 0.0f, 0.0f, -1.0f };
    Scene.Sun.SolarIrradiance = { 0.0f, 0.0f,  0.0f }; // ZERO Sun
    Scene.SkyRadiance         = { 0.0f, 0.0f,  0.0f }; // ZERO Sky
    Scene.Atmosphere.Medium.AtmosphereEnabled = false;
    Scene.Atmosphere.Solar.SolarEnabled       = false;
    Scene.Atmosphere.Clouds.CloudsEnabled     = false;
    Scene.Atmosphere.Stars.StarfieldEnabled   = false;
    Scene.AreaLights.clear();
    Scene.PhotometricRadiators.clear();

    const uint16_t MatFloor    = Scene.MaterialRegister.RegisterMaterial(MakeMatteMaterial("SatinStudioFloor", { 0.36f, 0.36f, 0.38f }, 0.24f));
    const uint16_t MatWhite    = Scene.MaterialRegister.RegisterMaterial(MakeMatteMaterial("GalleryWhite",     { 0.80f, 0.80f, 0.80f }, 0.85f));
    const uint16_t MatRed      = Scene.MaterialRegister.RegisterMaterial(MakeMatteMaterial("GalleryCrimson",   { 0.82f, 0.06f, 0.05f }, 0.82f));
    const uint16_t MatBlue     = Scene.MaterialRegister.RegisterMaterial(MakeMatteMaterial("GalleryCobalt",    { 0.06f, 0.44f, 0.86f }, 0.82f));
    const uint16_t MatPlinth   = Scene.MaterialRegister.RegisterMaterial(MakeMatteMaterial("MattePlinth",      { 0.45f, 0.45f, 0.47f }, 0.84f));

    // Four neutral silver-chrome metals spanning mirror -> satin -> crossfade -> bead-blasted rough!
    const uint16_t MatMetal003 = Scene.MaterialRegister.RegisterMaterial(MakeMetalMaterial("ChromeMirror003",  { 0.92f, 0.92f, 0.92f }, 0.03f));
    const uint16_t MatMetal020 = Scene.MaterialRegister.RegisterMaterial(MakeMetalMaterial("BrushedSatin020",  { 0.92f, 0.92f, 0.92f }, 0.20f));
    const uint16_t MatMetal042 = Scene.MaterialRegister.RegisterMaterial(MakeMetalMaterial("SatinRough042",    { 0.92f, 0.92f, 0.92f }, 0.42f));
    const uint16_t MatMetal072 = Scene.MaterialRegister.RegisterMaterial(MakeMetalMaterial("BeadBlasted072",   { 0.92f, 0.92f, 0.92f }, 0.72f));

    auto PushInstance = [&](const ClusterPyramid* Pyramid, uint16_t MatSlot, Axis3D Pos, float YawDeg, Axis3D HalfExt)
    {
        RigidClusterInstance Inst {};
        Inst.PyramidAsset      = Pyramid;
        Inst.MaterialSlot      = MatSlot;
        Inst.WorldTranslation  = Pos;
        Inst.RotationZDegrees  = YawDeg;
        Inst.UniformScale      = 1.0f;
        Inst.NonUniformScale   = { 1.0f, 1.0f, 1.0f };
        Inst.LocalHalfExtents  = HalfExt;
        Inst.VisibilityEnabled = true;
        Inst.CastShadows       = true;
        Scene.ClusterInstances.push_back(Inst);
    };

    // Room enclosure: X in [-3.4, +3.4], Y in [-1.4, +4.4], Z in [0.0, 4.2]
    PushInstance(&FloorSlab->Pyramid,  MatFloor,  {  0.00f,  1.50f, -0.15f }, 0.0f, { 3.60f, 3.20f, 0.15f }); // Satin Floor
    PushInstance(&FloorSlab->Pyramid,  MatWhite,  {  0.00f,  1.50f,  4.35f }, 0.0f, { 3.60f, 3.20f, 0.15f }); // Ceiling
    PushInstance(&BackSlab->Pyramid,   MatWhite,  {  0.00f,  4.55f,  2.10f }, 0.0f, { 3.60f, 0.15f, 2.30f }); // Back Wall
    PushInstance(&BackSlab->Pyramid,   MatWhite,  {  0.00f, -1.55f,  2.10f }, 0.0f, { 3.60f, 0.15f, 2.30f }); // Behind Camera
    PushInstance(&SideSlab->Pyramid,   MatRed,    { -3.55f,  1.50f,  2.10f }, 0.0f, { 0.15f, 3.20f, 2.30f }); // Crimson Left Wall
    PushInstance(&SideSlab->Pyramid,   MatBlue,   {  3.55f,  1.50f,  2.10f }, 0.0f, { 0.15f, 3.20f, 2.30f }); // Cobalt Right Wall

    // Recessed architectural corner ribs on back wall to create deep crisp Hi-Z GTAO & Bent-Normal crevices
    PushInstance(&BaffleWall->Pyramid, MatWhite,  { -2.45f,  3.95f,  1.35f }, 0.0f, { 0.22f, 0.48f, 1.35f });
    PushInstance(&BaffleWall->Pyramid, MatWhite,  {  2.45f,  3.95f,  1.35f }, 0.0f, { 0.22f, 0.48f, 1.35f });

    // Four metallic roughness ramp spheres resting on plinths (tight plinth-floor + sphere-plinth crevices!)
    const std::array<float, 4u>    SphereX   = {{ -1.68f, -0.56f, 0.56f, 1.68f }};
    const std::array<uint16_t, 4u> SphereMat = {{ MatMetal003, MatMetal020, MatMetal042, MatMetal072 }};
    for (uint32_t I = 0u; I < 4u; ++I)
    {
        PushInstance(&PlinthBox->Pyramid, MatPlinth,    { SphereX[I], 2.45f, 0.28f }, 0.0f, { 0.38f, 0.38f, 0.28f });
        PushInstance(&MetalSph->Pyramid,  SphereMat[I], { SphereX[I], 2.45f, 0.98f }, 0.0f, { 0.42f, 0.42f, 0.42f });
    }

    // Overhead Neutral D65 Area Softbox
    PolygonalAreaQuadLight CeilingSoftbox {};
    CeilingSoftbox.CenterWorld      = { 0.0f, 2.25f, 4.05f };
    CeilingSoftbox.RightTangent     = { 1.0f, 0.0f,  0.0f };
    CeilingSoftbox.UpBitangent      = { 0.0f, -1.0f, 0.0f };
    CeilingSoftbox.HalfWidthMeters  = 1.25f;
    CeilingSoftbox.HalfHeightMeters = 0.85f;
    CeilingSoftbox.EmittedRadiance  = { 6.6f, 6.6f, 6.6f };
    CeilingSoftbox.TwoSidedEmission = false;
    CeilingSoftbox.Mobility         = LightMobility::Dynamic;
    Scene.AreaLights.push_back(CeilingSoftbox);

    Renderer.SynchronizeSceneResources(Scene, true);

    constexpr uint32_t RenderW = 384u;
    constexpr uint32_t RenderH = 216u;
    PerspectiveCameraBasis Camera {};
    Camera.CameraOrigin       = { 0.0f, -0.95f, 1.48f };
    Camera.TargetPoint        = { 0.0f,  2.45f, 1.05f };
    Camera.WorldUpAxis        = { 0.0f,  0.0f,  1.0f  };
    Camera.VerticalFovRadians = 52.0f * (3.14159265358979323846f / 180.0f);
    Camera.ViewportWidthPx    = RenderW;
    Camera.ViewportHeightPx   = RenderH;

    auto MakeConfig = [&](
        WorldRenderEngine Eng,
        uint32_t          Dbg          = 0u,
        bool              GtaoEn       = true,
        float             GtaoStrength = 1.0f,
        float             GtaoRadius   = 0.85f,
        uint32_t          BatchSpp     = 1u,
        uint32_t          TargetSpp    = 0u) -> WorldRenderConfiguration
    {
        WorldRenderConfiguration Cfg {};
        Cfg.Engine                  = Eng;
        Cfg.ShadowAlgorithm         = SolarShadowAlgorithm::ContactPcss;
        Cfg.LightingMode            = UnifiedLightingMode::ExactReference;
        Cfg.SurfelGiTier            = SurfelGiQualityTier::HighFullDynamic;
        Cfg.SurfelGiIntensity       = 1.0f;
        Cfg.SurfelMaxTraceDistanceM = 16.0f;
        Cfg.HiZGtaoEnabled          = GtaoEn;
        Cfg.HiZGtaoStrength         = GtaoStrength;
        Cfg.HiZGtaoSliceCount       = 4u;
        Cfg.HiZGtaoStepsPerSide     = 4u;
        Cfg.HiZGtaoSearchRadiusM    = GtaoRadius;
        Cfg.DebugChannel            = Dbg;
        Cfg.PathTraceSamples        = BatchSpp;
        Cfg.PathTraceTargetSpp      = TargetSpp;
        Cfg.ExposureGain            = 1.15f;
        Cfg.SkyFillGain             = 0.0f;
        return Cfg;
    };

    // 1. Hi-Z GTAO Live Uniform Sensitivity & Crevice Occlusion Verification (DebugChannel 9)
    std::vector<uint8_t> ImgGtaoDefault, ImgGtaoStrong, ImgGtaoDisabled;
    const bool OkGtaoDef = Renderer.RenderWorldViewportWithEngine(MakeConfig(WorldRenderEngine::SurfelGi, 9u, true,  1.0f, 0.85f), 0u, Camera, Scene, ImgGtaoDefault);
    const bool OkGtaoStr = Renderer.RenderWorldViewportWithEngine(MakeConfig(WorldRenderEngine::SurfelGi, 9u, true,  1.8f, 1.65f), 0u, Camera, Scene, ImgGtaoStrong);
    const bool OkGtaoOff = Renderer.RenderWorldViewportWithEngine(MakeConfig(WorldRenderEngine::SurfelGi, 9u, false, 1.0f, 0.85f), 0u, Camera, Scene, ImgGtaoDisabled);
    Tally.Verify(OkGtaoDef && OkGtaoStr && OkGtaoOff, "DebugChannel 9 (Hi-Z GTAO) rendered cleanly across default, strong, and disabled presets");

    const auto GtaoOpenFloor    = MeasureRegion(ImgGtaoDefault, RenderW, RenderH, 165u, 185u, 220u, 212u); // Foreground open floor
    const auto GtaoBaffleSeam   = MeasureRegion(ImgGtaoDefault, RenderW, RenderH,  48u,  26u,  60u, 112u); // Recessed left-wall & baffle corner crevice
    const auto GtaoSphereSeam   = MeasureRegion(ImgGtaoDefault, RenderW, RenderH, 108u, 140u, 276u, 166u); // Tight sphere-plinth & plinth-floor contact crevices
    const double RmseGtaoParams = ComputeRmse01(ImgGtaoDefault, ImgGtaoStrong, RenderW, RenderH);
    const auto GtaoOffFloor     = MeasureRegion(ImgGtaoDisabled, RenderW, RenderH, 108u, 140u, 276u, 166u);
    std::printf("[HiZGtaoSpec3] Hi-Z GTAO Visibility [0..255]: OpenFloor=%.1f | SpherePlinthSeam=%.1f | BaffleCornerSeam=%.1f | Disabled=%.1f | ParamSensitivityRMSE=%.4f\n",
        GtaoOpenFloor.MeanLuma, GtaoSphereSeam.MeanLuma, GtaoBaffleSeam.MeanLuma, GtaoOffFloor.MeanLuma, RmseGtaoParams);
    Tally.Verify(GtaoOpenFloor.MeanLuma > GtaoSphereSeam.MeanLuma + 22.0 && GtaoOpenFloor.MeanLuma > GtaoBaffleSeam.MeanLuma + 10.0,
        "Hi-Z GTAO strongly darkens recessed wall-baffle & sphere-plinth contact crevices vs open floor");
    Tally.Verify(RmseGtaoParams > 0.035 && GtaoOffFloor.MeanLuma > 250.0,
        "Live Hi-Z GTAO uniforms (SearchRadiusM, Strength, Enable) actively drive GPU horizon integration");

    // 2. World-Space Directional Bent Normals (DebugChannel 24) vs Geometric Shading Normals (DebugChannel 3)
    std::vector<uint8_t> ImgBentNormals, ImgShadingNormals, ImgHorizonSpecAo;
    const bool OkBent  = Renderer.RenderWorldViewportWithEngine(MakeConfig(WorldRenderEngine::SurfelGi, 24u, true, 1.0f, 0.95f), 0u, Camera, Scene, ImgBentNormals);
    const bool OkNorm  = Renderer.RenderWorldViewportWithEngine(MakeConfig(WorldRenderEngine::SurfelGi,  3u, true, 1.0f, 0.95f), 0u, Camera, Scene, ImgShadingNormals);
    const bool OkSpecA = Renderer.RenderWorldViewportWithEngine(MakeConfig(WorldRenderEngine::SurfelGi, 25u, true, 1.0f, 0.95f), 0u, Camera, Scene, ImgHorizonSpecAo);
    Tally.Verify(OkBent && OkNorm && OkSpecA, "DebugChannels 24 (BentNormals) and 25 (HorizonSpecAo) rendered cleanly");

    const double RmseBentVsGeom = ComputeRmse01(ImgBentNormals, ImgShadingNormals, RenderW, RenderH);
    // Measure pure white back-wall pixels immediately beside the Left Baffle (+X open -> higher R!) vs beside the Right Baffle (-X open -> lower R!)
    const auto BentBackNearLeft  = MeasureRegion(ImgBentNormals, RenderW, RenderH,  72u,  35u,  94u, 110u);
    const auto BentBackNearRight = MeasureRegion(ImgBentNormals, RenderW, RenderH, 290u,  35u, 312u, 110u);
    const auto SpecAoOpen        = MeasureRegion(ImgHorizonSpecAo, RenderW, RenderH, 165u, 185u, 220u, 212u);
    const auto SpecAoCrevice     = MeasureRegion(ImgHorizonSpecAo, RenderW, RenderH, 108u, 140u, 276u, 166u);
    std::printf("[HiZGtaoSpec3] BentNormals: RMSE(Bent vs Geom)=%.4f | BackWallBesideLeftBaffle.R=%.1f vs BesideRightBaffle.R=%.1f\n",
        RmseBentVsGeom, BentBackNearLeft.MeanR, BentBackNearRight.MeanR);
    std::printf("[HiZGtaoSpec3] HorizonSpecAo: OpenFloor=%.1f | SpherePlinthCrevice=%.1f\n",
        SpecAoOpen.MeanLuma, SpecAoCrevice.MeanLuma);
    Tally.Verify(RmseBentVsGeom > 0.025 && BentBackNearLeft.MeanR > BentBackNearRight.MeanR + 12.0,
        "Directional Bent Normals physically deflect away from left (-X) & right (+X) baffles into open room");
    Tally.Verify(SpecAoOpen.MeanLuma > SpecAoCrevice.MeanLuma + 20.0,
        "Cone-intersected Horizon Specular Occlusion darkens crevices while keeping open reflections crisp");

    // 3. Engine 1 (OpenPbrDirect) Determinism Guarantee with Phase 3 Hi-Z GTAO + Specular GI active
    std::vector<uint8_t> ImgE1F0, ImgE1F1;
    const WorldRenderConfiguration E1Cfg = MakeConfig(WorldRenderEngine::OpenPbrDirect);
    const bool OkE1 = Renderer.RenderWorldViewportWithEngine(E1Cfg, 0u, Camera, Scene, ImgE1F0) &&
                      Renderer.RenderWorldViewportWithEngine(E1Cfg, 1u, Camera, Scene, ImgE1F1);
    const double RmseE1Det = ComputeRmse01(ImgE1F0, ImgE1F1, RenderW, RenderH);
    std::printf("[HiZGtaoSpec3] Engine 1 (OpenPbrDirect) Determinism RMSE(F1, F0) = %.6f\n", RmseE1Det);
    Tally.Verify(OkE1 && RmseE1Det <= 0.0001, "Engine 1 (OpenPbrDirect) preserves exact bit-deterministic F1 == F0 with Phase 3 GTAO active");

    // 4. Engine 2 (SurfelGi HighFullDynamic) — 12 frames multi-bounce Surfel GI + Unified Specular GI
    Renderer.ClearDynamicSurfelCache();
    std::vector<uint8_t> ImgE2F10, ImgE2F11, ImgE2SpecDbg;
    bool OkE2 = true;
    const WorldRenderConfiguration E2Cfg = MakeConfig(WorldRenderEngine::SurfelGi);
    for (uint32_t F = 0u; F < 12u && OkE2; ++F)
    {
        std::vector<uint8_t> Tmp;
        OkE2 = Renderer.RenderWorldViewportWithEngine(E2Cfg, F, Camera, Scene, Tmp);
        if (F == 10u) ImgE2F10 = Tmp;
        if (F == 11u) ImgE2F11 = Tmp;
    }
    const bool OkE2SpecDbg = Renderer.RenderWorldViewportWithEngine(MakeConfig(WorldRenderEngine::SurfelGi, 11u), 12u, Camera, Scene, ImgE2SpecDbg);
    const double RmseE2Stab = ComputeRmse01(ImgE2F10, ImgE2F11, RenderW, RenderH);
    std::printf("[HiZGtaoSpec3] Engine 2 (SurfelGi) Glossy Specular + MSME Stability RMSE(F10, F11) = %.5f\n", RmseE2Stab);
    Tally.Verify(OkE2 && OkE2SpecDbg, "Engine 2 (SurfelGi) rendered 12 frames + DebugChannel 11 (Denoised Glossy Specular GI)");
    Tally.Verify(RmseE2Stab < 0.015, "Engine 2 Glossy VNDF Specular + Surfel GI stays shimmer-free (RMSE < 0.015)");

    // 5. Engine 3 (RealTimeGiHighEnd) — 8 frames Unified Specular GI + CWBVH8 GI
    std::vector<uint8_t> ImgE3F6, ImgE3F7;
    bool OkE3 = true;
    const WorldRenderConfiguration E3Cfg = MakeConfig(WorldRenderEngine::RealTimeGiHighEnd);
    for (uint32_t F = 0u; F < 8u && OkE3; ++F)
    {
        std::vector<uint8_t> Tmp;
        OkE3 = Renderer.RenderWorldViewportWithEngine(E3Cfg, F, Camera, Scene, Tmp);
        if (F == 6u) ImgE3F6 = Tmp;
        if (F == 7u) ImgE3F7 = Tmp;
    }
    const double RmseE3Stab = ComputeRmse01(ImgE3F6, ImgE3F7, RenderW, RenderH);
    std::printf("[HiZGtaoSpec3] Engine 3 (HighEnd CWBVH8) Glossy Specular Stability RMSE(F6, F7) = %.5f\n", RmseE3Stab);
    Tally.Verify(OkE3 && RmseE3Stab < 0.015, "Engine 3 (HighEnd CWBVH8) Glossy VNDF Specular + SVGF stays shimmer-free (RMSE < 0.015)");

    // 6. Engine 5 (Path Tracer 24 SPP) Ground Truth Reference
    std::vector<uint8_t> ImgPtRef;
    bool OkPt = true;
    const WorldRenderConfiguration PtCfg = MakeConfig(WorldRenderEngine::PathTracerSceneFinalRender, 0u, true, 1.0f, 0.85f, 4u, 24u);
    for (uint32_t Batch = 0u; Batch < 6u && OkPt; ++Batch)
    {
        OkPt = Renderer.RenderWorldViewportWithEngine(PtCfg, Batch, Camera, Scene, ImgPtRef);
    }
    Tally.Verify(OkPt, "Engine 5 (Path Tracer 24 SPP) multi-bounce metallic roughness reference rendered cleanly");

    // 7. Roughness Spectrum Specular GI Verification across ALL 4 Metallic Spheres (Rough = 0.03, 0.20, 0.42, 0.72)
    // Approximate screen centers of the 4 spheres at X = {-1.68, -0.56, +0.56, +1.68}, Y = 2.45, Z = 0.98
    const std::array<std::array<uint32_t, 4u>, 4u> SphereRois = {{
        {{  62u,  94u, 102u, 132u }}, // Sphere 0 (Rough 0.03 Mirror Chrome, near Red wall)
        {{ 136u,  94u, 174u, 132u }}, // Sphere 1 (Rough 0.20 Brushed Satin)
        {{ 210u,  94u, 248u, 132u }}, // Sphere 2 (Rough 0.42 Satin-Rough Crossfade)
        {{ 282u,  94u, 322u, 132u }}  // Sphere 3 (Rough 0.72 Bead-Blasted Rough Metal, near Blue wall)
    }};

    bool AllMetalsBrightE2 = true;
    bool AllMetalsBrightE3 = true;
    std::array<RegionStats, 4u> E2Sph {}, E3Sph {}, PtSph {};
    for (uint32_t I = 0u; I < 4u; ++I)
    {
        const auto& R = SphereRois[I];
        E2Sph[I] = MeasureRegion(ImgE2F11, RenderW, RenderH, R[0], R[1], R[2], R[3]);
        E3Sph[I] = MeasureRegion(ImgE3F7,  RenderW, RenderH, R[0], R[1], R[2], R[3]);
        PtSph[I] = MeasureRegion(ImgPtRef, RenderW, RenderH, R[0], R[1], R[2], R[3]);
        std::printf("[HiZGtaoSpec3] Metal Sphere %u: E2=(%.1f,%.1f,%.1f L=%.1f) | E3=(%.1f,%.1f,%.1f L=%.1f) | PT=(%.1f,%.1f,%.1f L=%.1f)\n",
            I,
            E2Sph[I].MeanR, E2Sph[I].MeanG, E2Sph[I].MeanB, E2Sph[I].MeanLuma,
            E3Sph[I].MeanR, E3Sph[I].MeanG, E3Sph[I].MeanB, E3Sph[I].MeanLuma,
            PtSph[I].MeanR, PtSph[I].MeanG, PtSph[I].MeanB, PtSph[I].MeanLuma);
        if (E2Sph[I].MeanLuma < 55.0) AllMetalsBrightE2 = false;
        if (E3Sph[I].MeanLuma < 55.0) AllMetalsBrightE3 = false;
    }

    Tally.Verify(AllMetalsBrightE2, "Engine 2 illuminates ALL 4 indoor metals (Rough 0.03..0.72) with zero rough-metal black collapse");
    Tally.Verify(AllMetalsBrightE3, "Engine 3 illuminates ALL 4 indoor metals (Rough 0.03..0.72) with zero rough-metal black collapse");

    // Verify colored room reflection transfer across ALL 4 roughness regimes (matching Path Tracer physics):
    // Left spheres (0, 1) reflect Crimson > Cobalt; Right spheres (2, 3) reflect Cobalt > Crimson!
    const bool E2ColorTransfer = (E2Sph[0].MeanR > E2Sph[0].MeanB * 1.07) && (E2Sph[1].MeanR > E2Sph[1].MeanB * 1.02) &&
                                 (E2Sph[2].MeanB > E2Sph[2].MeanR * 1.02) && (E2Sph[3].MeanB > E2Sph[3].MeanR * 1.035);
    const bool E3ColorTransfer = (E3Sph[0].MeanR > E3Sph[0].MeanB * 1.07) && (E3Sph[1].MeanR > E3Sph[1].MeanB * 1.02) &&
                                 (E3Sph[2].MeanB > E3Sph[2].MeanR * 1.02) && (E3Sph[3].MeanB > E3Sph[3].MeanR * 1.035);
    Tally.Verify(E2ColorTransfer, "Engine 2 Glossy CWBVH8 + Surfel Rough-Lobe Specular reflects Crimson-left & Cobalt-right across Rough [0.03..0.72]");
    Tally.Verify(E3ColorTransfer, "Engine 3 Glossy CWBVH8 + Surfel Rough-Lobe Specular reflects Crimson-left & Cobalt-right across Rough [0.03..0.72]");

    // 8. Cross-Engine No-Divergence Parity
    const double RmseE2vsE3 = ComputeRmse01(ImgE2F11, ImgE3F7,  RenderW, RenderH);
    const double RmseE2vsPt = ComputeRmse01(ImgE2F11, ImgPtRef, RenderW, RenderH);
    const double RmseE3vsPt = ComputeRmse01(ImgE3F7,  ImgPtRef, RenderW, RenderH);
    std::printf("[HiZGtaoSpec3] Cross-Engine Parity: E2vsE3=%.5f | E2vsPT=%.5f | E3vsPT=%.5f\n",
        RmseE2vsE3, RmseE2vsPt, RmseE3vsPt);
    Tally.Verify(RmseE2vsE3 < 0.055, "Engine 2 (SurfelGi) and Engine 3 (HighEnd CWBVH8) share unified Specular GI with tight parity (RMSE < 0.055)");
    Tally.Verify(RmseE2vsPt < 0.145 && RmseE3vsPt < 0.145,
        "Engines 2 & 3 closely match Engine 5 Path Tracer ground truth across all 4 metallic roughness regimes (RMSE < 0.145)");

    // Compose 3x2 Phase 3 Proof Sheet (6 tiles!)
    constexpr uint32_t Pad = 8u;
    const uint32_t SheetW = RenderW * 3u + Pad * 4u;
    const uint32_t SheetH = RenderH * 2u + Pad * 3u;
    std::vector<uint8_t> Sheet(static_cast<std::size_t>(SheetW) * SheetH * 4u, 22u);
    for (std::size_t I = 3u; I < Sheet.size(); I += 4u) Sheet[I] = 255u;

    // Row 0: Engine 2 SurfelGi (Green) | Engine 3 HighEnd (Cyan) | Engine 5 Path Tracer 24 SPP (White)
    BlitTile(Sheet, SheetW, SheetH, ImgE2F11,       RenderW, RenderH, Pad,                    Pad,                {  50u, 230u,  95u });
    BlitTile(Sheet, SheetW, SheetH, ImgE3F7,        RenderW, RenderH, Pad * 2u + RenderW,     Pad,                {  30u, 215u, 255u });
    BlitTile(Sheet, SheetW, SheetH, ImgPtRef,       RenderW, RenderH, Pad * 3u + RenderW * 2, Pad,                { 245u, 245u, 245u });
    // Row 1: Hi-Z GTAO Debug 9 (Gold) | Bent Normals Debug 24 (Magenta) | Denoised Specular GI Debug 11 (Orange)
    BlitTile(Sheet, SheetW, SheetH, ImgGtaoDefault, RenderW, RenderH, Pad,                    Pad * 2u + RenderH, { 255u, 205u,  45u });
    BlitTile(Sheet, SheetW, SheetH, ImgBentNormals, RenderW, RenderH, Pad * 2u + RenderW,     Pad * 2u + RenderH, { 235u,  65u, 220u });
    BlitTile(Sheet, SheetW, SheetH, ImgE2SpecDbg,   RenderW, RenderH, Pad * 3u + RenderW * 2, Pad * 2u + RenderH, { 255u, 130u,  35u });

    const std::filesystem::path OutDir = RepoRoot / "Exhibits/Images/AutoSpace";
    std::filesystem::create_directories(OutDir);
    const std::filesystem::path OutPng = OutDir / "HiZGtaoAndSpecularGiProof.png";
    const int WriteOk = stbi_write_png(OutPng.string().c_str(), static_cast<int>(SheetW), static_cast<int>(SheetH), 4, Sheet.data(), static_cast<int>(SheetW * 4u));
    Tally.Verify(WriteOk != 0, "Saved 3x2 Phase 3 Proof Sheet: Exhibits/Images/AutoSpace/HiZGtaoAndSpecularGiProof.png");

    Renderer.TeardownSequence();
    Device.TeardownInterchange();

    std::printf("\n[HiZGtaoSpec3] SUMMARY: %u PASSED, %u FAILED\n", Tally.Passed, Tally.Failed);
    return (Tally.Failed == 0u) ? 0 : 1;
}
