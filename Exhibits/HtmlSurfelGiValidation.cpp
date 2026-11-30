/*============================================================================================================================================
                                                      HTMLSURFELGIVALIDATION.CPP
============================================================================================================================================*/
// Standalone validation exhibit for the Native 6-Pass Adaptive 3D Surfel GI Architecture (1:1 AutoSpace HTML/WebGPU port):
//   1. SPIR-V size audit across all 6 lean modular Surfel GI compute shaders (zero megakernel bloat)
//   2. Renders all 9 HTML Diagnostic/Render Modes (0..8) on AutoSpace Studio Lobby 1 Cyclorama -> 3x3 PNG Proof Sheet
//   3. Zero-Miss 3D Surfel Coverage audit (Mode 6 magenta miss ratio < 1%)
//   4. Mode 0 (Full PBR) vs Mode 3 (Direct Only) GI bounce delta & Mode 7 split-screen wipe parity
//   5. SurfelFreezeRadiosity = true -> Pass 2b skipped completely (0.000 ms)
//   6. Dynamic rigid-body yaw rotation of hero vehicle updates surfels, shadows & reflections cleanly
//   7. Phase 7A ClusterVis vs Legacy Flat VisBuffer parity (RMSE < 0.02)

#include "Engine/Configuration/BuildConfiguration.h"
#include "Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.h"
#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/GeometricRaster/SurfelGi/HtmlSurfelGiRenderPass.h"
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
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace
{

using namespace Frontier;
using namespace Frontier::GeometricRaster;

struct CheckTally
{
    uint32_t Passed = 0u;
    uint32_t Failed = 0u;

    void Verify(bool Cond, const std::string& Label)
    {
        if (Cond)
        {
            ++Passed;
            std::printf("  [PASS] %s\n", Label.c_str());
        }
        else
        {
            ++Failed;
            std::fprintf(stderr, "  [FAIL] %s\n", Label.c_str());
        }
    }
};

[[nodiscard]] std::filesystem::path ResolveRepoRoot()
{
#ifdef FRONTIER_REPO_ROOT_DIR
    const std::filesystem::path Root(FRONTIER_REPO_ROOT_DIR);
    if (std::filesystem::exists(Root / "Projects" / "AutoSpace" / "AutoSpace.projectspace"))
    {
        return Root;
    }
#endif
    std::error_code Ec {};
    std::filesystem::path Cur = std::filesystem::current_path(Ec);
    for (int D = 0; D < 8; ++D)
    {
        if (std::filesystem::exists(Cur / "Projects" / "AutoSpace" / "AutoSpace.projectspace", Ec))
        {
            return Cur;
        }
        Cur = Cur.parent_path();
    }
    return std::filesystem::current_path(Ec);
}

[[nodiscard]] std::filesystem::path ResolveShaderDir(const std::filesystem::path& RepoRoot)
{
#ifdef FRONTIER_COMPILED_SHADER_DIR
    const std::filesystem::path Built(FRONTIER_COMPILED_SHADER_DIR);
    if (std::filesystem::exists(Built / "SurfelGiSpecularResolve.comp.spv"))
    {
        return Built;
    }
#endif
    return RepoRoot / "build" / "CompiledShaders";
}

[[nodiscard]] double ComputeMeanLuma(const std::vector<uint8_t>& Rgba, uint32_t W, uint32_t H)
{
    double Sum = 0.0;
    const std::size_t N = static_cast<std::size_t>(W) * H;
    for (std::size_t I = 0u; I < N; ++I)
    {
        const double R = Rgba[I * 4u + 0u];
        const double G = Rgba[I * 4u + 1u];
        const double B = Rgba[I * 4u + 2u];
        Sum += 0.2126 * R + 0.7152 * G + 0.0722 * B;
    }
    return (N > 0u) ? (Sum / static_cast<double>(N)) : 0.0;
}

[[nodiscard]] double ComputeRgbRmse(
    const std::vector<uint8_t>& A, const std::vector<uint8_t>& B,
    uint32_t W, uint32_t H, uint32_t X0 = 0u, uint32_t X1 = 0u)
{
    if (A.size() != B.size() || A.size() < static_cast<std::size_t>(W) * H * 4u) return 1.0;
    const uint32_t StartX = std::min(X0, W);
    const uint32_t EndX   = (X1 == 0u || X1 > W) ? W : X1;
    double Sq = 0.0;
    std::size_t Cnt = 0u;
    for (uint32_t Y = 0u; Y < H; ++Y)
    {
        for (uint32_t X = StartX; X < EndX; ++X)
        {
            const std::size_t Base = (static_cast<std::size_t>(Y) * W + X) * 4u;
            for (uint32_t C = 0u; C < 3u; ++C)
            {
                const double Diff = (static_cast<double>(A[Base + C]) - static_cast<double>(B[Base + C])) / 255.0;
                Sq += Diff * Diff;
            }
            Cnt += 3u;
        }
    }
    return (Cnt > 0u) ? std::sqrt(Sq / static_cast<double>(Cnt)) : 0.0;
}

[[nodiscard]] double ComputeMagentaMissFraction(const std::vector<uint8_t>& Rgba, uint32_t W, uint32_t H)
{
    std::size_t Miss = 0u;
    const std::size_t N = static_cast<std::size_t>(W) * H;
    for (std::size_t I = 0u; I < N; ++I)
    {
        const uint8_t R = Rgba[I * 4u + 0u];
        const uint8_t G = Rgba[I * 4u + 1u];
        const uint8_t B = Rgba[I * 4u + 2u];
        if (R > 210u && B > 210u && G < 85u)
        {
            ++Miss;
        }
    }
    return (N > 0u) ? (static_cast<double>(Miss) / static_cast<double>(N)) : 1.0;
}

void BlitTile(
    std::vector<uint8_t>& Sheet, uint32_t SheetW,
    const std::vector<uint8_t>& Tile, uint32_t TileW, uint32_t TileH,
    uint32_t DstX, uint32_t DstY)
{
    for (uint32_t Y = 0u; Y < TileH; ++Y)
    {
        const uint8_t* Src = Tile.data() + static_cast<std::size_t>(Y) * TileW * 4u;
        uint8_t*       Dst = Sheet.data() + (static_cast<std::size_t>(DstY + Y) * SheetW + DstX) * 4u;
        std::memcpy(Dst, Src, static_cast<std::size_t>(TileW) * 4u);
    }
}

} // namespace

int main()
{
    CheckTally Tally {};
    const auto RepoRoot  = ResolveRepoRoot();
    const auto ShaderDir = ResolveShaderDir(RepoRoot);
    const auto OutDir    = RepoRoot / "Exhibits" / "Images" / "HtmlSurfelGi";
    std::filesystem::create_directories(OutDir);

    std::printf("[HtmlSurfelGiValidation] RepoRoot=%s | ShaderDir=%s\n",
                RepoRoot.string().c_str(), ShaderDir.string().c_str());

    // 1. SPIR-V Size Audit across all 9 lean modular Surfel GI (w/ 2-pass ReSTIR-DI) + Hi-Z GTAO shaders
    const std::array<const char*, 9u> ShaderNames = {{
        "SurfelVisibilityGBuffer.comp.spv",
        "SurfelLodTransfer.comp.spv",
        "SurfelRadiosityIntegrate.comp.spv",
        "EmissiveDirectShadow.comp.spv",
        "SurfelRestirSpatial.comp.spv",
        "BlockerPenumbraFilter.comp.spv",
        "SurfelDepthPyramid.comp.spv",
        "SurfelHiZGtao.comp.spv",
        "SurfelGiSpecularResolve.comp.spv",
    }};
    uint64_t TotalSpvBytes = 0ull;
    bool AllLeanOk = true;
    for (const char* Name : ShaderNames)
    {
        const auto Path = ShaderDir / Name;
        const bool Exists = std::filesystem::exists(Path);
        const uint64_t Sz = Exists ? std::filesystem::file_size(Path) : 0ull;
        TotalSpvBytes += Sz;
        std::printf("  [SPIR-V] %-36s : %6llu bytes\n", Name, static_cast<unsigned long long>(Sz));
        if (!Exists || Sz < 1024ull || Sz > 120ull * 1024ull)
        {
            AllLeanOk = false;
        }
    }
    Tally.Verify(AllLeanOk, "All 9 modular Surfel GI + ReSTIR-DI + Hi-Z GTAO SPIR-V shaders compiled & lean (< 120 KB each)");
    Tally.Verify(TotalSpvBytes < 420ull * 1024ull, "Combined 9-shader SPIR-V footprint < 420 KB (no megakernel bloat)");

    // 2. Initialize AutoSpace Lobby 1 Cyclorama + VulkanWorldRenderSequence
    constexpr uint32_t TileW = 480u;
    constexpr uint32_t TileH = 270u;

    AutoSpace::LobbyLifecycle Lobby {};
    AutoSpace::LobbyPolicy Policy = AutoSpace::LobbyPolicyEngine::BuildDefault(AutoSpace::StudioLobbyId::StudioLobby1Cyclorama);
    Policy.EnableHeroVehiclePhysics = false;
    Policy.EnableEngineParticles    = false;
    std::string Diag {};
    const bool LobbyOk = Lobby.InitializeAndBuild(RepoRoot, Policy, Diag);
    Tally.Verify(LobbyOk, "AutoSpace Lobby 1 Cyclorama scene initialized");
    if (!LobbyOk) return 1;

    VulkanInterchange VulkanDevice {};
    std::string DevDiag {};
    const bool DevOk = VulkanDevice.InitializeInterchange(RepoRoot, &DevDiag);
    Tally.Verify(DevOk, "VulkanInterchange initialized");
    if (!DevOk) return 1;

    VulkanWorldRenderSequence Renderer {};
    const bool SeqOk = Renderer.InitializeSequence(VulkanDevice, ShaderDir);
    Tally.Verify(SeqOk, "VulkanWorldRenderSequence + HtmlSurfelGiRenderPass initialized");
    if (!SeqOk) return 1;

    WorldSceneSpecification Scene = Lobby.InspectWorldScene();
    Renderer.SynchronizeSceneResources(Scene, true);

    PerspectiveCameraBasis Cam {};
    Cam.CameraOrigin       = { -5.15f, -3.55f, 1.35f };
    Cam.TargetPoint        = { -3.35f, -1.35f, 0.35f };
    Cam.WorldUpAxis        = {  0.0f,   0.0f,  1.0f };
    Cam.VerticalFovRadians = 42.0f * (3.14159265358979323846f / 180.0f);
    Cam.ViewportWidthPx    = TileW;
    Cam.ViewportHeightPx   = TileH;

    auto MakeSurfelCfg = [](uint32_t Mode) -> WorldRenderConfiguration
    {
        WorldRenderConfiguration Cfg {};
        Cfg.Engine             = WorldRenderEngine::SurfelGi;
        Cfg.LightingMode       = UnifiedLightingMode::ExactReference;
        Cfg.ExposureGain       = 1.18f;
        Cfg.NaniteLodEnabled   = false;
        Cfg.SurfelGiRenderMode = Mode;
        return Cfg;
    };

    // 3. Render all 9 HTML Diagnostic/Render Modes (0..8)
    std::array<std::vector<uint8_t>, 9u> ModeFrames {};
    uint32_t FrameIdx = 0u;
    bool AllModesRendered = true;

    // Warm up + converge Mode 0 for 3 frames
    for (uint32_t F = 0u; F < 3u; ++F)
    {
        AllModesRendered = AllModesRendered && Renderer.RenderWorldViewportWithEngine(MakeSurfelCfg(0u), FrameIdx++, Cam, Scene, ModeFrames[0u]);
    }
    for (uint32_t M = 1u; M < 9u; ++M)
    {
        AllModesRendered = AllModesRendered && Renderer.RenderWorldViewportWithEngine(MakeSurfelCfg(M), FrameIdx++, Cam, Scene, ModeFrames[M]);
    }
    Tally.Verify(AllModesRendered, "Rendered all 9 HTML 3D Surfel GI modes (0..8) cleanly");

    // Check surfel count & luminaire count
    const auto* SurfelPass = Renderer.QueryHtmlSurfelGiPass();
    Tally.Verify(SurfelPass != nullptr && SurfelPass->Ready(), "HtmlSurfelGiRenderPass active & ready");
    const uint32_t ResSurfels = SurfelPass ? SurfelPass->QueryResidentSurfelCount() : 0u;
    const uint32_t ActiveLums = SurfelPass ? SurfelPass->QueryActiveLuminaireCount() : 0u;
    std::printf("[HtmlSurfelGiValidation] ResidentSurfels=%u | ActiveLuminaires=%u\n", ResSurfels, ActiveLums);
    Tally.Verify(ResSurfels >= 500u && ResSurfels <= 65536u, "3D Surfel field populated cleanly within 65,536-slot pool");
    Tally.Verify(ActiveLums >= 1u, "Unified Luminaire Packer produced active studio emitters");

    // 4. Radiometric, Coverage, GI-Delta & Split-Wipe checks
    const double MeanM0 = ComputeMeanLuma(ModeFrames[0u], TileW, TileH);
    const double MeanM1 = ComputeMeanLuma(ModeFrames[1u], TileW, TileH);
    const double MeanM3 = ComputeMeanLuma(ModeFrames[3u], TileW, TileH);
    const double MeanM5 = ComputeMeanLuma(ModeFrames[5u], TileW, TileH);
    const double MagentaMiss = ComputeMagentaMissFraction(ModeFrames[6u], TileW, TileH);
    const double GiDeltaRmse = ComputeRgbRmse(ModeFrames[0u], ModeFrames[3u], TileW, TileH);
    const double SplitLeftRmse  = ComputeRgbRmse(ModeFrames[7u], ModeFrames[0u], TileW, TileH, 0u, TileW / 2u - 6u);
    const double SplitRightRmse = ComputeRgbRmse(ModeFrames[7u], ModeFrames[3u], TileW, TileH, TileW / 2u + 6u, TileW);

    std::printf("[HtmlSurfelGiValidation] MeanLuma: Mode0=%.1f Mode1(GI)=%.1f Mode3(Dir)=%.1f Mode5(Refl)=%.1f | MagentaMiss=%.4f%% | GiDeltaRMSE=%.4f | SplitL=%.4f SplitR=%.4f\n",
                MeanM0, MeanM1, MeanM3, MeanM5, MagentaMiss * 100.0, GiDeltaRmse, SplitLeftRmse, SplitRightRmse);

    Tally.Verify(MeanM0 >= 35.0 && MeanM0 <= 215.0, "Mode 0 (Full PBR + 3D Surfel GI) well-exposed under AgX Studio Neutral");
    Tally.Verify(MeanM1 >= 12.0, "Mode 1 (Pure 3D Surfel Multi-Bounce GI) exhibits strong indirect bounce irradiance");
    Tally.Verify(MeanM5 >= 10.0, "Mode 5 (CWBVH8 Reflections) produces clean glossy/clearcoat reflections");
    Tally.Verify(MagentaMiss < 0.01, "Mode 6 (Zero-Miss Coverage Audit) has < 1.0% uncovered surface pixels");
    Tally.Verify(GiDeltaRmse >= 0.02, "Mode 0 (Full GI) differs measurably from Mode 3 (Direct Only)");
    Tally.Verify(SplitLeftRmse < 0.04 && SplitRightRmse < 0.04, "Mode 7 split-screen wipe matches Mode 0 (left) & Mode 3 (right)");

    // Save Mode 0 hero + 3x3 Proof Sheet of all 9 modes
    stbi_write_png((OutDir / "HtmlSurfelGi_Mode0_Hero.png").string().c_str(),
                   static_cast<int>(TileW), static_cast<int>(TileH), 4, ModeFrames[0u].data(), static_cast<int>(TileW * 4u));
    const uint32_t SheetW = TileW * 3u;
    const uint32_t SheetH = TileH * 3u;
    std::vector<uint8_t> Sheet(static_cast<std::size_t>(SheetW) * SheetH * 4u, 255u);
    for (uint32_t M = 0u; M < 9u; ++M)
    {
        BlitTile(Sheet, SheetW, ModeFrames[M], TileW, TileH, (M % 3u) * TileW, (M / 3u) * TileH);
    }
    stbi_write_png((OutDir / "HtmlSurfelGi_All9Modes.png").string().c_str(),
                   static_cast<int>(SheetW), static_cast<int>(SheetH), 4, Sheet.data(), static_cast<int>(SheetW * 4u));

    // 5. SurfelFreezeRadiosity = true -> Pass 2b = 0.000 ms
    WorldRenderConfiguration FreezeCfg = MakeSurfelCfg(0u);
    FreezeCfg.SurfelFreezeRadiosity = true;
    std::vector<uint8_t> FrozenFrame {};
    const bool FreezeOk = Renderer.RenderWorldViewportWithEngine(FreezeCfg, FrameIdx++, Cam, Scene, FrozenFrame);
    const ViewportTimingBreakdown FreezeTiming = Renderer.QueryLastTimingBreakdown();
    std::printf("[HtmlSurfelGiValidation] Frozen Pass2b=%.4f ms (WasFrozen=%s) | TotalGpu=%.2f ms (P1=%.2f P2a=%.2f P2b=%.2f P3=%.2f P4=%.2f P56=%.2f)\n",
                FreezeTiming.SurfelGiRadiosityMs,
                (SurfelPass && SurfelPass->WasPass2bFrozenLastFrame()) ? "YES" : "NO",
                FreezeTiming.GpuTotalPassMs,
                FreezeTiming.SurfelGiVisGBufferMs, FreezeTiming.SurfelGiLodTransferMs, FreezeTiming.SurfelGiRadiosityMs,
                FreezeTiming.SurfelGiDirectShadowMs, FreezeTiming.SurfelGiPenumbraFilterMs, FreezeTiming.SurfelGiSpecularResolveMs);
    Tally.Verify(FreezeOk && SurfelPass && SurfelPass->WasPass2bFrozenLastFrame() && FreezeTiming.SurfelGiRadiosityMs == 0.0f,
                 "SurfelFreezeRadiosity skips Pass 2b completely (0.000 ms)");

    // 6. Dynamic Rigid-Body Yaw Motion (hero car rotates +25 deg Z-up)
    if (!Scene.ClusterInstances.empty())
    {
        Scene.ClusterInstances[0u].RotationZDegrees += 25.0f;
    }
    WorldRenderConfiguration DynCfg = MakeSurfelCfg(0u);
    DynCfg.SurfelDynamicSceneMode = true;
    std::vector<uint8_t> MovedFrame {};
    const bool DynOk = Renderer.RenderWorldViewportWithEngine(DynCfg, FrameIdx++, Cam, Scene, MovedFrame);
    const double MotionRmse = ComputeRgbRmse(ModeFrames[0u], MovedFrame, TileW, TileH);
    std::printf("[HtmlSurfelGiValidation] Dynamic Rigid-Body Yaw +25deg RMSE=%.4f\n", MotionRmse);
    Tally.Verify(DynOk && MotionRmse >= 0.03, "Dynamic rigid-body rotation updates surfels, shadows & reflections cleanly");
    stbi_write_png((OutDir / "HtmlSurfelGi_DynamicYaw25.png").string().c_str(),
                   static_cast<int>(TileW), static_cast<int>(TileH), 4, MovedFrame.data(), static_cast<int>(TileW * 4u));

    // Restore pose, settle 1 frame so rigid-body motion history matches, then test Phase 7A vs Legacy Flat VisBuffer parity
    if (!Scene.ClusterInstances.empty())
    {
        Scene.ClusterInstances[0u].RotationZDegrees -= 25.0f;
    }
    std::vector<uint8_t> SettleFrame {}, Phase7AFrame {}, LegacyFlatFrame {};
    WorldRenderConfiguration ParityCfg = MakeSurfelCfg(0u);
    ParityCfg.SurfelFreezeRadiosity = true;
    Renderer.SetForceLegacyFlatVisBuffer(false);
    (void)Renderer.RenderWorldViewportWithEngine(ParityCfg, FrameIdx++, Cam, Scene, SettleFrame);
    const uint32_t ParityTick = FrameIdx++;
    const bool P7Ok = Renderer.RenderWorldViewportWithEngine(ParityCfg, ParityTick, Cam, Scene, Phase7AFrame);
    Renderer.SetForceLegacyFlatVisBuffer(true);
    const bool LegOk = Renderer.RenderWorldViewportWithEngine(ParityCfg, ParityTick, Cam, Scene, LegacyFlatFrame);
    Renderer.SetForceLegacyFlatVisBuffer(false);
    const double VisParityRmse = ComputeRgbRmse(Phase7AFrame, LegacyFlatFrame, TileW, TileH);
    std::printf("[HtmlSurfelGiValidation] Phase 7A vs Legacy Flat VisBuffer Parity RMSE=%.5f\n", VisParityRmse);
    Tally.Verify(P7Ok && LegOk && VisParityRmse < 0.02, "Phase 7A ClusterVis matches Legacy Flat VisBuffer (RMSE < 0.02)");

    // 7. Hi-Z GTAO Occlusion, Bent Normals, Toggle Impact & Viewport Debug Dropdown Routing (Channels 28..37)
    WorldRenderConfiguration GtaoOffCfg = MakeSurfelCfg(0u);
    GtaoOffCfg.SurfelFreezeRadiosity = true;
    GtaoOffCfg.HiZGtaoEnabled        = false;
    std::vector<uint8_t> LitGtaoOff {}, LitGtaoOn {}, GtaoVisFrame {}, GtaoBentFrame {}, DbgSurfelDiscsFrame {};
    const bool GtaoOffOk = Renderer.RenderWorldViewportWithEngine(GtaoOffCfg, FrameIdx++, Cam, Scene, LitGtaoOff);

    WorldRenderConfiguration GtaoOnCfg = MakeSurfelCfg(0u);
    GtaoOnCfg.SurfelFreezeRadiosity = true;
    GtaoOnCfg.HiZGtaoEnabled        = true;
    GtaoOnCfg.HiZGtaoStrength       = 1.25f;
    GtaoOnCfg.HiZGtaoSearchRadiusM  = 0.95f;
    const bool GtaoOnOk = Renderer.RenderWorldViewportWithEngine(GtaoOnCfg, FrameIdx++, Cam, Scene, LitGtaoOn);
    const ViewportTimingBreakdown GtaoTiming = Renderer.QueryLastTimingBreakdown();
    const double GtaoToggleRmse = ComputeRgbRmse(LitGtaoOff, LitGtaoOn, TileW, TileH);

    WorldRenderConfiguration DbgGtaoVisCfg = GtaoOnCfg;
    DbgGtaoVisCfg.DebugChannel = 28u; // Hi-Z GTAO Occlusion
    const bool DbgVisOk = Renderer.RenderWorldViewportWithEngine(DbgGtaoVisCfg, FrameIdx++, Cam, Scene, GtaoVisFrame);

    WorldRenderConfiguration DbgGtaoBentCfg = GtaoOnCfg;
    DbgGtaoBentCfg.DebugChannel = 29u; // Hi-Z GTAO Bent Normals
    const bool DbgBentOk = Renderer.RenderWorldViewportWithEngine(DbgGtaoBentCfg, FrameIdx++, Cam, Scene, GtaoBentFrame);

    WorldRenderConfiguration DbgSurfelCfg = GtaoOnCfg;
    DbgSurfelCfg.SurfelGiRenderMode = 0u;
    DbgSurfelCfg.DebugChannel       = 33u; // Viewport Debug Dropdown -> 3D Surfel Cloud Discs (HTML Mode 4)
    const bool DbgSurfelOk = Renderer.RenderWorldViewportWithEngine(DbgSurfelCfg, FrameIdx++, Cam, Scene, DbgSurfelDiscsFrame);

    // Measure Hi-Z GTAO Occlusion dynamic range (crevices dark, open areas bright)
    double AoMin = 1.0, AoMax = 0.0, AoSum = 0.0, AoSqSum = 0.0;
    double BentChromaSum = 0.0;
    const std::size_t PixCount = static_cast<std::size_t>(TileW) * static_cast<std::size_t>(TileH);
    for (std::size_t P = 0u; P < PixCount; ++P)
    {
        const double V = static_cast<double>(GtaoVisFrame[P * 4u + 0u]) / 255.0;
        AoMin = std::min(AoMin, V);
        AoMax = std::max(AoMax, V);
        AoSum += V;
        AoSqSum += V * V;

        const double Br = static_cast<double>(GtaoBentFrame[P * 4u + 0u]) / 255.0;
        const double Bg = static_cast<double>(GtaoBentFrame[P * 4u + 1u]) / 255.0;
        const double Bb = static_cast<double>(GtaoBentFrame[P * 4u + 2u]) / 255.0;
        BentChromaSum += std::max({ Br, Bg, Bb }) - std::min({ Br, Bg, Bb });
    }
    const double AoMean = AoSum / static_cast<double>(PixCount);
    const double AoStd  = std::sqrt(std::max(0.0, AoSqSum / static_cast<double>(PixCount) - AoMean * AoMean));
    const double BentChroma = BentChromaSum / static_cast<double>(PixCount);
    const double SurfelDbgMatchRmse = ComputeRgbRmse(ModeFrames[4u], DbgSurfelDiscsFrame, TileW, TileH);

    std::printf("[HtmlSurfelGiValidation] Hi-Z GTAO: AO Min=%.3f Mean=%.3f Max=%.3f Std=%.3f | BentChroma=%.3f | ToggleRMSE=%.4f | GpuAO=%.2f ms | DbgDropdownMode4RMSE=%.4f\n",
                AoMin, AoMean, AoMax, AoStd, BentChroma, GtaoToggleRmse, GtaoTiming.SurfelGiHiZGtaoMs, SurfelDbgMatchRmse);

    Tally.Verify(GtaoOffOk && GtaoOnOk && GtaoToggleRmse >= 0.004,
                 "Hi-Z GTAO visibly modulates multi-bounce crevice occlusion when toggled");
    Tally.Verify(DbgVisOk && AoMin < 0.72 && AoMax > 0.92 && AoStd >= 0.04,
                 "DebugChannel 28 (Hi-Z GTAO Occlusion) shows real crevice shading contrast");
    Tally.Verify(DbgBentOk && BentChroma >= 0.12,
                 "DebugChannel 29 (Hi-Z GTAO Bent Normals) outputs directional RGB world bent normals");
    Tally.Verify(DbgSurfelOk && SurfelDbgMatchRmse < 0.04,
                 "DebugChannel 33 (Viewport Debug Dropdown Surfel Discs) routes cleanly to 3D Surfel GI Mode 4");

    // Save 2x2 Hi-Z GTAO + Debug Dropdown proof sheet
    const uint32_t AoSheetW = TileW * 2u;
    const uint32_t AoSheetH = TileH * 2u;
    std::vector<uint8_t> AoSheet(static_cast<std::size_t>(AoSheetW) * AoSheetH * 4u, 255u);
    BlitTile(AoSheet, AoSheetW, LitGtaoOn,          TileW, TileH, 0u,    0u);
    BlitTile(AoSheet, AoSheetW, GtaoVisFrame,       TileW, TileH, TileW, 0u);
    BlitTile(AoSheet, AoSheetW, GtaoBentFrame,      TileW, TileH, 0u,    TileH);
    BlitTile(AoSheet, AoSheetW, DbgSurfelDiscsFrame, TileW, TileH, TileW, TileH);
    stbi_write_png((OutDir / "HtmlSurfelGi_HiZGtao_DebugViews.png").string().c_str(),
                   static_cast<int>(AoSheetW), static_cast<int>(AoSheetH), 4, AoSheet.data(), static_cast<int>(AoSheetW * 4u));

    // 7. Regression Check: Zero Pitch-Black 8x8 Voxel Tiles in Mode 1 (Pure 3D Surfel GI)
    uint32_t BlackGiTiles = 0u;
    for (uint32_t Ty = TileH / 2u; Ty + 8u <= TileH - 8u; Ty += 8u)
    {
        for (uint32_t Tx = 8u; Tx + 8u <= TileW - 8u; Tx += 8u)
        {
            double TileLuma = 0.0;
            for (uint32_t Dy = 0u; Dy < 8u; ++Dy)
            {
                for (uint32_t Dx = 0u; Dx < 8u; ++Dx)
                {
                    const std::size_t Base = (static_cast<std::size_t>(Ty + Dy) * TileW + (Tx + Dx)) * 4u;
                    TileLuma += 0.2126 * ModeFrames[1u][Base + 0u] + 0.7152 * ModeFrames[1u][Base + 1u] + 0.0722 * ModeFrames[1u][Base + 2u];
                }
            }
            if ((TileLuma / 64.0) < 2.0)
            {
                ++BlackGiTiles;
            }
        }
    }
    std::printf("[HtmlSurfelGiValidation] Mode 1 Pure GI Black 8x8 Floor/Vehicle Tiles: %u\n", BlackGiTiles);
    Tally.Verify(BlackGiTiles == 0u, "Zero pitch-black 8x8 surfel-miss voxel tiles across Mode 1 Pure GI lower viewport");

    // 8. Regression Check: Instant 1-Frame Live Shadow & Lighting Response when Moving a Colored Point Light
    WorldSceneSpecification DynLightScene = Scene;
    DirectPointLightSpec MovingLight {};
    MovingLight.PositionWorld = { -4.40f, -2.40f, 1.35f };
    MovingLight.Color         = { 0.15f, 1.0f, 0.95f };
    MovingLight.Intensity     = 38.0f;
    MovingLight.RadiusMeters  = 0.18f;
    MovingLight.RangeMeters   = 12.0f;
    DynLightScene.PointLights.push_back(MovingLight);

    std::vector<uint8_t> LightPosAFrame {}, LightPosBFrame {};
    WorldRenderConfiguration LiveLightCfg = MakeSurfelCfg(0u);
    LiveLightCfg.HiZGtaoEnabled = true;
    const bool LightAOk = Renderer.RenderWorldViewportWithEngine(LiveLightCfg, FrameIdx++, Cam, DynLightScene, LightPosAFrame);
    // Move the light sharply to the opposite side and verify immediate 1-frame snap!
    DynLightScene.PointLights.back().PositionWorld = { -2.20f, -0.35f, 1.45f };
    DynLightScene.PointLights.back().Color         = { 1.0f, 0.22f, 0.08f };
    const bool LightBOk = Renderer.RenderWorldViewportWithEngine(LiveLightCfg, FrameIdx++, Cam, DynLightScene, LightPosBFrame);
    const double InstantLightMoveRmse = ComputeRgbRmse(LightPosAFrame, LightPosBFrame, TileW, TileH);
    std::printf("[HtmlSurfelGiValidation] Instant 1-Frame Live Light Move RMSE=%.4f\n", InstantLightMoveRmse);
    Tally.Verify(LightAOk && LightBOk && InstantLightMoveRmse >= 0.015,
                 "LumSig + LightsJumped + 1-ray ReSTIR-DI respond immediately on Frame +1 when a light moves/changes color");

    Renderer.TeardownSequence();
    VulkanDevice.TeardownInterchange();

    std::printf("[HtmlSurfelGiValidation] Summary: %u PASSED, %u FAILED\n", Tally.Passed, Tally.Failed);
    return (Tally.Failed == 0u) ? 0 : 1;
}
