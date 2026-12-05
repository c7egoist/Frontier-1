/*============================================================================================================================================
                                                  GTXSHADOWANDSWITCHVALIDATION.CPP
============================================================================================================================================*/
// 🧩 Visual & stress validation for MatCap single-silhouette shadows + screen-space/contact cavity, Surfel GI deterministic
//    area-light shadows, High-End GTX zero-jitter static shadows, Low-VRAM engine-switch eviction, and level-switch purge.

#include "Engine/Configuration/BuildConfiguration.h"
#include "Engine/Constants/MathConstants.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"
#include "Engine/Editor/WorldEnvironmentRegistry.h"
#include "Engine/GeometricRaster/GlobalIllumination/ShowcaseGalleryScene.h"
#include "Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.h"
#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Projects/AutoSpace/Source/Gameplay/AutoSpaceLifecycle.h"

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <execinfo.h>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <unistd.h>
#include <vector>

namespace
{

void SegvBacktraceHandler(int Sig)
{
    void* Frames[48] {};
    const int N = ::backtrace(Frames, 48);
    const char Msg[] = "\n[CRASH] Caught signal in GtxShadowAndSwitchValidation:\n";
    (void)::write(STDERR_FILENO, Msg, sizeof(Msg) - 1u);
    ::backtrace_symbols_fd(Frames, N, STDERR_FILENO);
    ::_exit(128 + Sig);
}

using namespace Frontier;
using namespace Frontier::GeometricRaster;
using namespace Frontier::Mathematics;

[[nodiscard]] std::filesystem::path ResolveRepoRoot()
{
#ifdef FRONTIER_REPO_ROOT_DIR
    const std::filesystem::path Root(FRONTIER_REPO_ROOT_DIR);
    if (std::filesystem::exists(Root / "Projects" / "AutoSpace" / "AutoSpace.projectspace"))
    {
        return Root;
    }
#endif
    return std::filesystem::current_path();
}

[[nodiscard]] std::filesystem::path ResolveShaderDir(const std::filesystem::path& RepoRoot)
{
#ifdef FRONTIER_COMPILED_SHADER_DIR
    const std::filesystem::path Configured(FRONTIER_COMPILED_SHADER_DIR);
    if (std::filesystem::exists(Configured / "WorldViewportRadiometricCompute.comp.spv"))
    {
        return Configured;
    }
#endif
    for (const auto& Candidate : {
             std::filesystem::path("/tmp/frontier-build/CompiledShaders"),
             std::filesystem::current_path() / "CompiledShaders",
             RepoRoot / "Build" / "Editor" / "CompiledShaders",
             RepoRoot / "Build" / "Shipping" / "CompiledShaders" })
    {
        if (std::filesystem::exists(Candidate / "WorldViewportRadiometricCompute.comp.spv"))
        {
            return Candidate;
        }
    }
    return std::filesystem::current_path() / "CompiledShaders";
}

void WritePng(const std::filesystem::path& Path, uint32_t W, uint32_t H, const std::vector<uint8_t>& Rgba)
{
    std::filesystem::create_directories(Path.parent_path());
    if (Rgba.size() >= static_cast<std::size_t>(W) * H * 4u)
    {
        stbi_write_png(Path.string().c_str(), static_cast<int>(W), static_cast<int>(H), 4, Rgba.data(), static_cast<int>(W * 4u));
        std::cout << "  [PNG] Wrote " << Path.generic_string() << " (" << W << "x" << H << ")\n";
    }
}

struct FrameDiffStats
{
    double      Rmse           = 0.0;
    double      MaxChannelDiff = 0.0;
    std::size_t DiffPixelsGt2  = 0u;
};

[[nodiscard]] FrameDiffStats CompareFramesAndBuildAmplifiedDiff(
    const std::vector<uint8_t>& A,
    const std::vector<uint8_t>& B,
    float                       Gain,
    std::vector<uint8_t>&       OutDiffRgba)
{
    FrameDiffStats S {};
    if (A.size() != B.size() || A.empty())
    {
        return S;
    }
    OutDiffRgba.resize(A.size(), 255u);
    double SumSq = 0.0;
    const std::size_t PixelCount = A.size() / 4u;
    for (std::size_t P = 0u; P < PixelCount; ++P)
    {
        const int Dr = std::abs(int(A[P * 4u + 0u]) - int(B[P * 4u + 0u]));
        const int Dg = std::abs(int(A[P * 4u + 1u]) - int(B[P * 4u + 1u]));
        const int Db = std::abs(int(A[P * 4u + 2u]) - int(B[P * 4u + 2u]));
        const int MaxC = std::max({ Dr, Dg, Db });
        if (MaxC > 2)
        {
            ++S.DiffPixelsGt2;
        }
        S.MaxChannelDiff = std::max(S.MaxChannelDiff, static_cast<double>(MaxC));
        SumSq += double(Dr * Dr + Dg * Dg + Db * Db);
        OutDiffRgba[P * 4u + 0u] = static_cast<uint8_t>(std::clamp(int(std::lround(Dr * Gain)), 0, 255));
        OutDiffRgba[P * 4u + 1u] = static_cast<uint8_t>(std::clamp(int(std::lround(Dg * Gain)), 0, 255));
        OutDiffRgba[P * 4u + 2u] = static_cast<uint8_t>(std::clamp(int(std::lround(Db * Gain)), 0, 255));
        OutDiffRgba[P * 4u + 3u] = 255u;
    }
    S.Rmse = std::sqrt(SumSq / static_cast<double>(PixelCount * 3u));
    return S;
}

void BuildBlankPrimitiveShadowCavityScene(ShowcaseWorldSceneBundle& OutBundle, uint32_t W, uint32_t H)
{
    BuildBlankPlaneSkyScene(OutBundle, W, H);

    OutlinerPanel             Outliner {};
    ViewportDisplaySettings   Display  {};
    WorldEnvironmentRegistry  EnvReg   {};
    InspectorInstanceRegister InspReg  {};

    Display.AtmosphereSkyEnabled                = OutBundle.Scene.Atmosphere.Medium.AtmosphereEnabled;
    Display.VolumetricCloudsEnabled             = OutBundle.Scene.Atmosphere.Clouds.CloudsEnabled;
    Display.SolarTimeOfDayHours                 = 15.6f;
    OutBundle.Scene.Atmosphere.Solar.LocalHours = 15.6f;

    RegisterShowcaseGalleryInOutliner(Outliner, OutBundle, true);
    EnvReg.AdoptInitialSceneState(Outliner, OutBundle.Scene, &Display);

    const OutlinerSlotToken BoxTok    = EnvReg.RegisterFromRegistryKey("geometry:box",      "TestBox",      Outliner, OutBundle.Scene, &Display);
    const OutlinerSlotToken SphereTok = EnvReg.RegisterFromRegistryKey("geometry:sphere",   "TestSphere",   Outliner, OutBundle.Scene, &Display);
    const OutlinerSlotToken CylTok    = EnvReg.RegisterFromRegistryKey("geometry:cylinder", "TestCylinder", Outliner, OutBundle.Scene, &Display);
    const OutlinerSlotToken PtTok     = EnvReg.RegisterFromRegistryKey("light:point",       "FillPoint",    Outliner, OutBundle.Scene, &Display);

    // Z-up right-handed coordinates: ground plane is at Z = 0
    if (OutlinerRecordEntry* E = Outliner.AccessEntry(BoxTok))
    {
        E->PositionX = -1.40f;
        E->PositionY =  0.10f;
        E->PositionZ =  0.50f;
    }
    if (OutlinerRecordEntry* E = Outliner.AccessEntry(SphereTok))
    {
        E->PositionX =  0.05f;
        E->PositionY = -0.20f;
        E->PositionZ =  0.50f;
    }
    if (OutlinerRecordEntry* E = Outliner.AccessEntry(CylTok))
    {
        E->PositionX =  1.45f;
        E->PositionY =  0.20f;
        E->PositionZ =  0.55f;
    }
    if (OutlinerRecordEntry* E = Outliner.AccessEntry(PtTok))
    {
        E->PositionX = -2.20f;
        E->PositionY = -2.40f;
        E->PositionZ =  2.80f;
    }

    InspReg.CombineIntoScene(Outliner, OutBundle.Scene, &Display);
    bool NeedsRebuild = false;
    (void)SynchronizeShowcaseGallerySceneLive(Outliner, OutBundle, NeedsRebuild);

    TieredWorldRenderSequence Prep {};
    Prep.SynchronizeWorldAtmosphere(OutBundle.Scene);
    Prep.PrepareWorldScene(OutBundle.Scene);

    OutBundle.EditorCamera.ViewportWidthPx    = W;
    OutBundle.EditorCamera.ViewportHeightPx   = H;
    OutBundle.EditorCamera.CameraOrigin       = { 0.15f, -4.45f, 2.35f };
    OutBundle.EditorCamera.TargetPoint        = { 0.05f,  0.05f, 0.45f };
    OutBundle.EditorCamera.WorldUpAxis        = { 0.0f,   0.0f,  1.0f  };
    OutBundle.EditorCamera.VerticalFovRadians = Constants::QuarterPiFloat;
}

} // namespace

int main(int Argc, char** Argv)
{
    std::cout << std::unitbuf;
    std::signal(SIGSEGV, SegvBacktraceHandler);
    std::signal(SIGABRT, SegvBacktraceHandler);
    std::string Prefix  = "After";
    std::string Mode    = "all";
    uint32_t    WidthPx = 640u;
    uint32_t    HeightPx= 360u;
    for (int I = 1; I < Argc; ++I)
    {
        if (std::strncmp(Argv[I], "--prefix=", 9) == 0)
        {
            Prefix = Argv[I] + 9;
        }
        else if (std::strncmp(Argv[I], "--mode=", 7) == 0)
        {
            Mode = Argv[I] + 7;
        }
        else if (std::strncmp(Argv[I], "--width=", 8) == 0)
        {
            WidthPx = static_cast<uint32_t>(std::clamp(std::strtol(Argv[I] + 8, nullptr, 10), 320L, 1920L));
        }
        else if (std::strncmp(Argv[I], "--height=", 9) == 0)
        {
            HeightPx = static_cast<uint32_t>(std::clamp(std::strtol(Argv[I] + 9, nullptr, 10), 200L, 1080L));
        }
    }
    const bool RunMatCap       = (Mode == "all" || Mode == "matcap");
    const bool RunSurfel       = (Mode == "all" || Mode == "surfel");
    const bool RunHighEnd      = (Mode == "all" || Mode == "highend");
    const bool RunCameraShadow = (Mode == "all" || Mode == "camera_shadow");
    const bool RunStress       = (Mode == "stress");

    const std::filesystem::path RepoRoot    = ResolveRepoRoot();
    const std::filesystem::path ProjectRoot = RepoRoot / "Projects" / "AutoSpace";
    const std::filesystem::path ShaderDir   = ResolveShaderDir(RepoRoot);
    const std::filesystem::path OutDir      = RepoRoot / "Exhibits" / "Images" / "GtxShadowValidation";

    std::cout << "=== GtxShadowAndSwitchValidation (Prefix=" << Prefix << ", " << WidthPx << "x" << HeightPx << ") ===\n";

    VulkanInterchange         VkDevice {};
    VulkanWorldRenderSequence GpuSeq {};
    std::string               VkDiag {};
    if (!VkDevice.InitializeInterchange(RepoRoot, &VkDiag) || !GpuSeq.InitializeSequence(VkDevice, ShaderDir))
    {
        std::cerr << "[FAIL] Vulkan initialization failed: " << VkDiag << "\n";
        return 1;
    }
    std::cout << "  Vulkan Adapter: " << GpuSeq.QueryAdapterTitle() << "\n";

    // 1. Blank Plane + Primitives MatCap Soft & Contact Shadow + Cavity capture (reproduces image-1 / image-5!)
    if (RunMatCap)
    {
        auto BlankBundle = std::make_unique<ShowcaseWorldSceneBundle>();
        BuildBlankPrimitiveShadowCavityScene(*BlankBundle, WidthPx, HeightPx);

        WorldRenderConfiguration MatCfg {};
        MatCfg.Engine               = WorldRenderEngine::MatCap;
        MatCfg.MatcapChannelIndex   = 0u; // Clay
        MatCfg.MatcapShadowIndex    = 2u; // Soft (triggers 4-ray cone ghosting on 82be297!)
        MatCfg.MatcapCavityEnabled  = true;
        MatCfg.MatcapCavityStrength = 1.0f;

        std::vector<uint8_t> Rgba {};
        if (!GpuSeq.RenderWorldViewportWithEngine(MatCfg, 0u, BlankBundle->EditorCamera, BlankBundle->Scene, Rgba))
        {
            std::cerr << "[FAIL] GPU MatCap Blank scene render failed!\n";
            return 2;
        }
        WritePng(OutDir / ("MatCap_BlankPrimitives_Soft_" + Prefix + ".png"), WidthPx, HeightPx, Rgba);

        MatCfg.MatcapShadowIndex = 1u; // Contact
        if (!GpuSeq.RenderWorldViewportWithEngine(MatCfg, 1u, BlankBundle->EditorCamera, BlankBundle->Scene, Rgba))
        {
            std::cerr << "[FAIL] GPU MatCap Contact Blank scene render failed!\n";
            return 2;
        }
        WritePng(OutDir / ("MatCap_BlankPrimitives_Contact_" + Prefix + ".png"), WidthPx, HeightPx, Rgba);
    }

    // 2. Lobby 1 Cyclorama (7.2m x 4.0m overhead softbox + SolidArc studio rigs + hero coupe)
    AutoSpace::AutoSpaceLifecycle Lifecycle {};
    std::string BootDiag {};
    if (!Lifecycle.Initialize(ProjectRoot, true, BootDiag, AutoSpace::StudioLobbyId::StudioLobby1Cyclorama))
    {
        std::cerr << "[FAIL] AutoSpaceLifecycle Lobby 1 init failed: " << BootDiag << "\n";
        return 3;
    }

    auto& Lobby = Lifecycle.AccessLobbyLifecycle();
    WorldSceneSpecification& LobbyScene = Lobby.AccessWorldScene();
    TieredWorldRenderSequence CpuPrep {};
    CpuPrep.PrepareWorldScene(LobbyScene);
    CpuPrep.SynchronizeWorldAtmosphere(LobbyScene);

    PerspectiveCameraBasis LobbyCam = Lobby.InspectCameraPresets()[0].Camera;
    LobbyCam.ViewportWidthPx  = WidthPx;
    LobbyCam.ViewportHeightPx = HeightPx;

    // 2A. MatCap Soft + Cavity on Lobby 1
    if (RunMatCap)
    {
        WorldRenderConfiguration MatCfg {};
        MatCfg.Engine               = WorldRenderEngine::MatCap;
        MatCfg.MatcapChannelIndex   = 0u;
        MatCfg.MatcapShadowIndex    = 2u;
        MatCfg.MatcapCavityEnabled  = true;
        MatCfg.MatcapCavityStrength = 1.0f;

        std::vector<uint8_t> Rgba {};
        if (!GpuSeq.RenderWorldViewportWithEngine(MatCfg, 2u, LobbyCam, LobbyScene, Rgba))
        {
            std::cerr << "[FAIL] GPU MatCap Lobby 1 render failed!\n";
            return 4;
        }
        WritePng(OutDir / ("MatCap_Lobby1_Soft_" + Prefix + ".png"), WidthPx, HeightPx, Rgba);
    }

    // 2B. Surfel GI (Low-End GTX) 8-frame static accumulation on Lobby 1
    if (RunSurfel)
    {
        WorldRenderConfiguration SurfelCfg {};
        SurfelCfg.Engine             = WorldRenderEngine::SurfelGi;
        SurfelCfg.SurfelGiTier       = SurfelGiQualityTier::HighFullDynamic;
        SurfelCfg.RaytracingEnabled  = true;
        SurfelCfg.ReflectionsEnabled = true;
        SurfelCfg.SurfelGiIntensity  = 1.05f;
        SurfelCfg.ExposureGain       = 1.05f;

        std::vector<uint8_t> SurfelF1 {};
        std::vector<uint8_t> SurfelF8 {};
        std::vector<uint8_t> Rgba {};
        for (uint32_t F = 0u; F < 8u; ++F)
        {
            if (!GpuSeq.RenderWorldViewportWithEngine(SurfelCfg, 10u + F, LobbyCam, LobbyScene, Rgba))
            {
                std::cerr << "[FAIL] SurfelGi frame " << F << " failed!\n";
                return 5;
            }
            if (F == 0u)
            {
                SurfelF1 = Rgba;
            }
            if (F == 7u)
            {
                SurfelF8 = Rgba;
            }
        }
        WritePng(OutDir / ("SurfelGi_Lobby1_F1_" + Prefix + ".png"), WidthPx, HeightPx, SurfelF1);
        WritePng(OutDir / ("SurfelGi_Lobby1_Accum8_" + Prefix + ".png"), WidthPx, HeightPx, SurfelF8);

        std::vector<uint8_t> SurfelDiff {};
        const auto SStats = CompareFramesAndBuildAmplifiedDiff(SurfelF1, SurfelF8, 6.0f, SurfelDiff);
        WritePng(OutDir / ("SurfelGi_Lobby1_F1vsF8_Diff6x_" + Prefix + ".png"), WidthPx, HeightPx, SurfelDiff);
        std::cout << "  [METRIC] SurfelGi F1 vs F8 RMSE = " << SStats.Rmse
                  << ", DiffPixels(>2) = " << SStats.DiffPixelsGt2
                  << ", MaxChDiff = " << SStats.MaxChannelDiff << "\n";
    }

    // 2C. High-End GTX (RealTimeGiHighEnd) Frame-to-Frame Temporal Jitter check on static Lobby 1
    if (RunHighEnd)
    {
        WorldRenderConfiguration HighCfg {};
        HighCfg.Engine             = WorldRenderEngine::RealTimeGiHighEnd;
        HighCfg.RaytracingEnabled  = true;
        HighCfg.ReflectionsEnabled = true;
        HighCfg.QualityTier        = 1u;
        HighCfg.ExposureGain       = 1.05f;

        std::vector<uint8_t> RgbaWarm {};
        for (uint32_t F = 0u; F < 2u; ++F)
        {
            if (!GpuSeq.RenderWorldViewportWithEngine(HighCfg, 40u + F, LobbyCam, LobbyScene, RgbaWarm))
            {
                std::cerr << "[FAIL] HighEnd settle frame " << F << " failed!\n";
                return 6;
            }
        }
        std::vector<uint8_t> HighF0 {};
        std::vector<uint8_t> HighF1 {};
        if (!GpuSeq.RenderWorldViewportWithEngine(HighCfg, 42u, LobbyCam, LobbyScene, HighF0) ||
            !GpuSeq.RenderWorldViewportWithEngine(HighCfg, 43u, LobbyCam, LobbyScene, HighF1))
        {
            std::cerr << "[FAIL] HighEnd comparison frames failed!\n";
            return 6;
        }
        WritePng(OutDir / ("HighEnd_Lobby1_StaticA_" + Prefix + ".png"), WidthPx, HeightPx, HighF0);
        WritePng(OutDir / ("HighEnd_Lobby1_StaticB_" + Prefix + ".png"), WidthPx, HeightPx, HighF1);

        std::vector<uint8_t> HighDiff {};
        const auto HStats = CompareFramesAndBuildAmplifiedDiff(HighF0, HighF1, 10.0f, HighDiff);
        WritePng(OutDir / ("HighEnd_Lobby1_StaticAB_Diff10x_" + Prefix + ".png"), WidthPx, HeightPx, HighDiff);
        std::cout << "  [METRIC] HighEnd Static Frame-A vs Frame-B RMSE = " << HStats.Rmse
                  << ", DiffPixels(>2) = " << HStats.DiffPixelsGt2
                  << ", MaxChDiff = " << HStats.MaxChannelDiff << "\n";
    }

    // 2D. Multi-Camera-Pose Key Fresnel Tripod Shadow Stability Check (SurfelGi + RealTimeGiHighEnd)
    //     Reproduces the exact Lobby 1 Key Fresnel Tripod view from user screenshots across 3 nearby camera poses
    //     to verify floor shadows stay locked to deterministic world-space luminaire centers without angle-jumping!
    if (RunCameraShadow)
    {
        const Axis3D TripodTarget { -3.65f, -1.55f, 0.62f };
        const Axis3D CamOrigins[3] = {
            { -6.10f, -3.55f, 1.95f },
            { -5.80f, -3.82f, 2.02f },
            { -5.48f, -4.08f, 2.08f },
        };

        WorldRenderConfiguration SurfelTripodCfg {};
        SurfelTripodCfg.Engine             = WorldRenderEngine::SurfelGi;
        SurfelTripodCfg.SurfelGiTier       = SurfelGiQualityTier::HighFullDynamic;
        SurfelTripodCfg.RaytracingEnabled  = true;
        SurfelTripodCfg.ReflectionsEnabled = true;
        SurfelTripodCfg.SurfelGiIntensity  = 1.05f;
        SurfelTripodCfg.ExposureGain       = 1.15f;

        WorldRenderConfiguration HighTripodCfg {};
        HighTripodCfg.Engine             = WorldRenderEngine::RealTimeGiHighEnd;
        HighTripodCfg.RaytracingEnabled  = true;
        HighTripodCfg.ReflectionsEnabled = true;
        HighTripodCfg.QualityTier        = 1u;
        HighTripodCfg.ExposureGain       = 1.15f;

        std::vector<uint8_t> Rgba {};
        for (uint32_t PoseIdx = 0u; PoseIdx < 3u; ++PoseIdx)
        {
            PerspectiveCameraBasis TripodCam {};
            TripodCam.ViewportWidthPx    = WidthPx;
            TripodCam.ViewportHeightPx   = HeightPx;
            TripodCam.CameraOrigin       = CamOrigins[PoseIdx];
            TripodCam.TargetPoint        = TripodTarget;
            TripodCam.WorldUpAxis        = { 0.0f, 0.0f, 1.0f };
            TripodCam.VerticalFovRadians = Constants::QuarterPiFloat;

            for (uint32_t F = 0u; F < 4u; ++F)
            {
                if (!GpuSeq.RenderWorldViewportWithEngine(SurfelTripodCfg, 60u + PoseIdx * 8u + F, TripodCam, LobbyScene, Rgba))
                {
                    std::cerr << "[FAIL] SurfelGi Tripod pose " << PoseIdx << " failed!\n";
                    return 7;
                }
            }
            WritePng(OutDir / ("SurfelGi_TripodPose" + std::to_string(PoseIdx) + "_" + Prefix + ".png"), WidthPx, HeightPx, Rgba);

            for (uint32_t F = 0u; F < 3u; ++F)
            {
                if (!GpuSeq.RenderWorldViewportWithEngine(HighTripodCfg, 84u + PoseIdx * 4u + F, TripodCam, LobbyScene, Rgba))
                {
                    std::cerr << "[FAIL] HighEnd Tripod pose " << PoseIdx << " failed!\n";
                    return 8;
                }
            }
            WritePng(OutDir / ("HighEnd_TripodPose" + std::to_string(PoseIdx) + "_" + Prefix + ".png"), WidthPx, HeightPx, Rgba);
        }
    }

    if (RunStress)
    {
        std::cout << "  [STRESS] 1. Testing Low-VRAM (< 6 GiB GTX) Engine-Switch Eviction & Multi-Submit TDR Split...\n";
        GpuSeq.ConfigureForceLowVramBudgetForTesting(true);
        const uint32_t SW = 320u;
        const uint32_t SH = 180u;
        PerspectiveCameraBasis StressCam = LobbyCam;
        StressCam.ViewportWidthPx  = SW;
        StressCam.ViewportHeightPx = SH;

        const WorldRenderEngine CycleEngines[6] = {
            WorldRenderEngine::SurfelGi,
            WorldRenderEngine::RealTimeGiHighEnd,
            WorldRenderEngine::MatCap,
            WorldRenderEngine::SurfelGi,
            WorldRenderEngine::OpenPbrDirect,
            WorldRenderEngine::RealTimeGiHighEnd,
        };
        uint64_t FirstCycleEndBytes = 0ull;
        uint64_t SecondCycleEndBytes = 0ull;
        std::vector<uint8_t> Rgba {};
        for (uint32_t Iter = 0u; Iter < 12u; ++Iter)
        {
            WorldRenderConfiguration Cfg {};
            Cfg.Engine             = CycleEngines[Iter % 6u];
            Cfg.SurfelGiTier       = SurfelGiQualityTier::HighFullDynamic;
            Cfg.RaytracingEnabled  = true;
            Cfg.ReflectionsEnabled = true;
            Cfg.MatcapShadowIndex  = 2u;
            Cfg.MatcapCavityEnabled= true;
            if (!GpuSeq.RenderWorldViewportWithEngine(Cfg, 100u + Iter, StressCam, LobbyScene, Rgba) ||
                VkDevice.QueryDeviceLost())
            {
                std::cerr << "[FAIL] Engine-switch stress failed at iter " << Iter << "!\n";
                return 10;
            }
            const uint64_t LiveMb = VkDevice.QueryTrackedAllocatedBytes() / (1024ull * 1024ull);
            std::cout << "    Switch " << Iter << " (Engine=" << uint32_t(Cfg.Engine)
                      << "): OK, TrackedAllocated=" << LiveMb << " MiB\n";
            if (Iter == 5u)
            {
                FirstCycleEndBytes = VkDevice.QueryTrackedAllocatedBytes();
            }
            if (Iter == 11u)
            {
                SecondCycleEndBytes = VkDevice.QueryTrackedAllocatedBytes();
            }
        }
        // Verify zero unbounded VRAM leak across two identical 6-switch cycles (within 4 MiB tolerance)
        if (SecondCycleEndBytes > FirstCycleEndBytes + 4ull * 1024ull * 1024ull)
        {
            std::cerr << "[FAIL] VRAM grew across engine-switch cycles: cycle1=" << FirstCycleEndBytes
                      << " cycle2=" << SecondCycleEndBytes << "\n";
            return 11;
        }
        std::cout << "  [PASS] 12x Low-VRAM GTX Engine Switches completed with 0 device-lost & 0 VRAM leaks!\n";

        std::cout << "  [STRESS] 2. Testing Level-Switch Purge across Lobby 1 -> Blank -> Lobby 2 -> Lobby 3 -> Lobby 4 -> Lobby 1...\n";
        const AutoSpace::StudioLobbyId LobbiesToSwitch[4] = {
            AutoSpace::StudioLobbyId::StudioLobby2ForestStage,
            AutoSpace::StudioLobbyId::StudioLobby3RacingGarage,
            AutoSpace::StudioLobbyId::StudioLobby4TrainingGround,
            AutoSpace::StudioLobbyId::StudioLobby1Cyclorama,
        };

        // First switch to a dynamically heap-allocated Blank Scene and destroy it right after PurgeSceneResidencyForLevelSwitch()
        GpuSeq.PurgeSceneResidencyForLevelSwitch();
        {
            auto TempBlank = std::make_unique<ShowcaseWorldSceneBundle>();
            BuildBlankPrimitiveShadowCavityScene(*TempBlank, SW, SH);
            WorldRenderConfiguration Cfg {};
            Cfg.Engine             = WorldRenderEngine::SurfelGi;
            Cfg.RaytracingEnabled  = true;
            if (!GpuSeq.RenderWorldViewportWithEngine(Cfg, 200u, TempBlank->EditorCamera, TempBlank->Scene, Rgba))
            {
                std::cerr << "[FAIL] Level-switch to Blank Scene SurfelGi failed!\n";
                return 12;
            }
            Cfg.Engine = WorldRenderEngine::RealTimeGiHighEnd;
            if (!GpuSeq.RenderWorldViewportWithEngine(Cfg, 201u, TempBlank->EditorCamera, TempBlank->Scene, Rgba))
            {
                std::cerr << "[FAIL] Level-switch to Blank Scene HighEnd failed!\n";
                return 12;
            }
            GpuSeq.PurgeSceneResidencyForLevelSwitch();
        } // TempBlank & all its ClusterPyramid* heap blocks are freed here!

        for (uint32_t LIdx = 0u; LIdx < 4u; ++LIdx)
        {
            GpuSeq.PurgeSceneResidencyForLevelSwitch();
            std::string SwitchErr {};
            if (!Lifecycle.SelectStudioLobby(LobbiesToSwitch[LIdx], SwitchErr))
            {
                std::cerr << "[FAIL] SwitchLobby failed: " << SwitchErr << "\n";
                return 13;
            }
            auto& NewScene = Lifecycle.AccessLobbyLifecycle().AccessWorldScene();
            CpuPrep.PrepareWorldScene(NewScene);
            CpuPrep.SynchronizeWorldAtmosphere(NewScene);
            PerspectiveCameraBasis NewCam = Lifecycle.AccessLobbyLifecycle().InspectCameraPresets()[0].Camera;
            NewCam.ViewportWidthPx  = SW;
            NewCam.ViewportHeightPx = SH;

            WorldRenderConfiguration CfgS {};
            CfgS.Engine            = WorldRenderEngine::SurfelGi;
            CfgS.RaytracingEnabled = true;
            WorldRenderConfiguration CfgH {};
            CfgH.Engine            = WorldRenderEngine::RealTimeGiHighEnd;
            CfgH.RaytracingEnabled = true;
            if (!GpuSeq.RenderWorldViewportWithEngine(CfgS, 210u + LIdx * 2u, NewCam, NewScene, Rgba) ||
                !GpuSeq.RenderWorldViewportWithEngine(CfgH, 211u + LIdx * 2u, NewCam, NewScene, Rgba) ||
                VkDevice.QueryDeviceLost())
            {
                std::cerr << "[FAIL] Level-switch render failed at lobby step " << LIdx << "!\n";
                return 14;
            }
            std::cout << "    Level switch " << LIdx << " (SurfelGi + HighEnd): OK\n";
        }
        std::cout << "  [PASS] All Level Switches (with heap-freed ClusterPyramid* reuse) passed with 0 crashes!\n";
    }

    GpuSeq.TeardownSequence();
    Lifecycle.Finalize();
    std::cout << "=== GtxShadowAndSwitchValidation (" << Prefix << ") complete ===\n";
    return 0;
}
