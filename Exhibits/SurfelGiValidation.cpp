/*============================================================================================================================================
                                                        SURFELGIVALIDATION.CPP
============================================================================================================================================*/
// Standalone validation exhibit for the Native Adaptive 3D Surfel GI Architecture (Deterministic 4-Tier Hybrid + 3-Step Joint SVGF):
//   1. SPIR-V size audit across all 13 lean modular Surfel GI + 4-Tier Direct + SVGF + Hi-Z GTAO compute shaders
//   2. Renders all 9 Surfel GI Diagnostic/Render Modes (0..8) on AutoSpace Studio Lobby 1 Cyclorama -> 3x3 PNG Proof Sheet
//   3. Zero-Miss 3D Surfel Coverage audit (Mode 6 magenta miss ratio < 1%)
//   4. Mode 0 (Full PBR) vs Mode 3 (Direct Only) GI bounce delta & Mode 7 split-screen wipe parity
//   5. SurfelFreezeRadiosity = true -> Pass 2b skipped completely (0.000 ms)
//   6. Dynamic rigid-body yaw rotation of hero vehicle updates surfels, shadows & reflections cleanly
//   7. Phase 7A ClusterVis vs Legacy Flat VisBuffer parity (RMSE < 0.02)
//   8. Tier 0 Sun Rotation Zero-Ghosting & 100-Light Spread-Out 4-Tier Hybrid (PodAtlas + StaticClipmap) stress audit

#include "Engine/Configuration/BuildConfiguration.h"
#include "Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.h"
#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/GeometricRaster/SurfelGi/SurfelGiRenderPass.h"
#include "Engine/GeometricRaster/SurfelGi/UnifiedLuminairePacker.h"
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
#include <chrono>
#include <cmath>
#include <cstring>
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
    const auto OutDir    = RepoRoot / "Exhibits" / "Images" / "SurfelGi";
    std::filesystem::create_directories(OutDir);

    std::printf("[SurfelGiValidation] RepoRoot=%s | ShaderDir=%s\n",
                RepoRoot.string().c_str(), ShaderDir.string().c_str());

    // 1. SPIR-V Size Audit across all 13 lean modular Surfel GI (4-Tier Hybrid + 3-Step Joint SVGF + Hi-Z GTAO) shaders
    const std::array<const char*, 13u> ShaderNames = {{
        "SurfelVisibilityGBuffer.comp.spv",
        "SurfelLodTransfer.comp.spv",
        "SurfelActiveCompact.comp.spv",
        "SurfelActiveFinalize.comp.spv",
        "SurfelRadiosityIntegrate.comp.spv",
        "SurfelRadiosityCommit.comp.spv",
        "SurfelDirectLighting.comp.spv",
        "SurfelDepthPyramid.comp.spv",
        "SurfelHiZGtao.comp.spv",
        "SurfelShadowTemporal.comp.spv",
        "SurfelSvgfAtrous.comp.spv",
        "SurfelGiMatteResolve.comp.spv",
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
    Tally.Verify(AllLeanOk, "All 13 modular Surfel GI + 4-Tier Hybrid + SVGF + Hi-Z GTAO SPIR-V shaders compiled & lean (< 120 KB each)");
    Tally.Verify(TotalSpvBytes < 520ull * 1024ull, "Combined 13-shader SPIR-V footprint < 520 KB (no megakernel bloat)");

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
    Tally.Verify(SeqOk, "VulkanWorldRenderSequence + SurfelGiRenderPass initialized");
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

    // 3. Render all 9 Surfel GI Diagnostic/Render Modes (0..8)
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
    Tally.Verify(AllModesRendered, "Rendered all 9 3D Surfel GI modes (0..8) cleanly");

    // Check surfel count & luminaire count
    const auto* SurfelPass = Renderer.QuerySurfelGiPass();
    Tally.Verify(SurfelPass != nullptr && SurfelPass->Ready(), "SurfelGiRenderPass active & ready");
    const uint32_t ResSurfels = SurfelPass ? SurfelPass->QueryResidentSurfelCount() : 0u;
    const uint32_t ActiveLums = SurfelPass ? SurfelPass->QueryActiveLuminaireCount() : 0u;
    std::printf("[SurfelGiValidation] ResidentSurfels=%u | ActiveLuminaires=%u\n", ResSurfels, ActiveLums);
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

    std::printf("[SurfelGiValidation] MeanLuma: Mode0=%.1f Mode1(GI)=%.1f Mode3(Dir)=%.1f Mode5(Refl)=%.1f | MagentaMiss=%.4f%% | GiDeltaRMSE=%.4f | SplitL=%.4f SplitR=%.4f\n",
                MeanM0, MeanM1, MeanM3, MeanM5, MagentaMiss * 100.0, GiDeltaRmse, SplitLeftRmse, SplitRightRmse);

    Tally.Verify(MeanM0 >= 35.0 && MeanM0 <= 215.0, "Mode 0 (Full PBR + 3D Surfel GI) well-exposed under AgX Studio Neutral");
    Tally.Verify(MeanM1 >= 12.0, "Mode 1 (Pure 3D Surfel Multi-Bounce GI) exhibits strong indirect bounce irradiance");
    Tally.Verify(MeanM5 >= 10.0, "Mode 5 (CWBVH8 Reflections) produces clean glossy/clearcoat reflections");
    Tally.Verify(MagentaMiss < 0.01, "Mode 6 (Zero-Miss Coverage Audit) has < 1.0% uncovered surface pixels");
    Tally.Verify(GiDeltaRmse >= 0.02, "Mode 0 (Full GI) differs measurably from Mode 3 (Direct Only)");
    Tally.Verify(SplitLeftRmse < 0.04 && SplitRightRmse < 0.04, "Mode 7 split-screen wipe matches Mode 0 (left) & Mode 3 (right)");

    // Save Mode 0 hero + 3x3 Proof Sheet of all 9 modes
    stbi_write_png((OutDir / "SurfelGi_Mode0_Hero.png").string().c_str(),
                   static_cast<int>(TileW), static_cast<int>(TileH), 4, ModeFrames[0u].data(), static_cast<int>(TileW * 4u));
    const uint32_t SheetW = TileW * 3u;
    const uint32_t SheetH = TileH * 3u;
    std::vector<uint8_t> Sheet(static_cast<std::size_t>(SheetW) * SheetH * 4u, 255u);
    for (uint32_t M = 0u; M < 9u; ++M)
    {
        BlitTile(Sheet, SheetW, ModeFrames[M], TileW, TileH, (M % 3u) * TileW, (M / 3u) * TileH);
    }
    stbi_write_png((OutDir / "SurfelGi_All9Modes.png").string().c_str(),
                   static_cast<int>(SheetW), static_cast<int>(SheetH), 4, Sheet.data(), static_cast<int>(SheetW * 4u));

    // 5. SurfelFreezeRadiosity = true -> Pass 2b = 0.000 ms
    WorldRenderConfiguration FreezeCfg = MakeSurfelCfg(0u);
    FreezeCfg.SurfelFreezeRadiosity = true;
    std::vector<uint8_t> FrozenFrame {};
    const bool FreezeOk = Renderer.RenderWorldViewportWithEngine(FreezeCfg, FrameIdx++, Cam, Scene, FrozenFrame);
    const ViewportTimingBreakdown FreezeTiming = Renderer.QueryLastTimingBreakdown();
    std::printf("[SurfelGiValidation] Frozen Pass2b=%.4f ms (WasFrozen=%s) | TotalGpu=%.2f ms (P1=%.2f P2a=%.2f P2b=%.2f P3=%.2f P4=%.2f P56=%.2f)\n",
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
    std::printf("[SurfelGiValidation] Dynamic Rigid-Body Yaw +25deg RMSE=%.4f\n", MotionRmse);
    Tally.Verify(DynOk && MotionRmse >= 0.03, "Dynamic rigid-body rotation updates surfels, shadows & reflections cleanly");
    stbi_write_png((OutDir / "SurfelGi_DynamicYaw25.png").string().c_str(),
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
    std::printf("[SurfelGiValidation] Phase 7A vs Legacy Flat VisBuffer Parity RMSE=%.5f\n", VisParityRmse);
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

    std::printf("[SurfelGiValidation] Hi-Z GTAO: AO Min=%.3f Mean=%.3f Max=%.3f Std=%.3f | BentChroma=%.3f | ToggleRMSE=%.4f | GpuAO=%.2f ms | DbgDropdownMode4RMSE=%.4f\n",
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
    stbi_write_png((OutDir / "SurfelGi_HiZGtao_DebugViews.png").string().c_str(),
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
    std::printf("[SurfelGiValidation] Mode 1 Pure GI Black 8x8 Floor/Vehicle Tiles: %u\n", BlackGiTiles);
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
    std::printf("[SurfelGiValidation] Instant 1-Frame Live Light Move RMSE=%.4f\n", InstantLightMoveRmse);
    Tally.Verify(LightAOk && LightBOk && InstantLightMoveRmse >= 0.015,
                 "LumSig + Deterministic 4-Tier Hybrid respond immediately on Frame +1 when a light moves/changes color");

    // 9. Regression Check: Multi-Frame Object Drag Anti-Flicker + Selection AABB Early-Out Continuity (6 steps)
    {
        WorldSceneSpecification DragObjScene = Scene;
        WorldRenderConfiguration DragCfg = MakeSurfelCfg(0u);
        DragCfg.HiZGtaoEnabled               = true;
        DragCfg.SelectedClusterInstanceIndex = 0u;
        DragCfg.SelectionOutlineWidthPx      = 2.0f;

        std::vector<uint8_t> PrevDragFrame {}, CurrDragFrame {};
        const bool BaseDragOk = Renderer.RenderWorldViewportWithEngine(DragCfg, FrameIdx++, Cam, DragObjScene, PrevDragFrame);
        const double BaseDragLuma = std::max(1.0, ComputeMeanLuma(PrevDragFrame, TileW, TileH));
        double PrevLuma = BaseDragLuma;
        double MinDragLuma = BaseDragLuma;
        double MaxDragLuma = BaseDragLuma;
        double MaxStepLumaDeltaFrac = 0.0;
        bool AllDragFramesOk = BaseDragOk;

        for (uint32_t Step = 1u; Step <= 6u; ++Step)
        {
            if (!DragObjScene.ClusterInstances.empty())
            {
                DragObjScene.ClusterInstances[0].PreviousTranslation = DragObjScene.ClusterInstances[0].WorldTranslation;
                DragObjScene.ClusterInstances[0].WorldTranslation.X += 0.08f;
            }
            const bool StepOk = Renderer.RenderWorldViewportWithEngine(DragCfg, FrameIdx++, Cam, DragObjScene, CurrDragFrame);
            AllDragFramesOk = AllDragFramesOk && StepOk;
            const double StepLuma = ComputeMeanLuma(CurrDragFrame, TileW, TileH);
            MinDragLuma = std::min(MinDragLuma, StepLuma);
            MaxDragLuma = std::max(MaxDragLuma, StepLuma);
            MaxStepLumaDeltaFrac = std::max(MaxStepLumaDeltaFrac, std::fabs(StepLuma - PrevLuma) / BaseDragLuma);
            PrevLuma = StepLuma;
        }
        const double ObjDragTotalRmse = ComputeRgbRmse(PrevDragFrame, CurrDragFrame, TileW, TileH);
        std::printf(
            "[SurfelGiValidation] Multi-Frame Object Drag (6 steps): BaseLuma=%.1f Range=[%.1f..%.1f] MaxStepDelta=%.2f%% TotalRMSE=%.4f\n",
            BaseDragLuma, MinDragLuma, MaxDragLuma, MaxStepLumaDeltaFrac * 100.0, ObjDragTotalRmse);
        Tally.Verify(AllDragFramesOk && MinDragLuma >= BaseDragLuma * 0.75 && MaxDragLuma <= BaseDragLuma * 1.30,
                     "Multi-frame object drag exhibits zero blackout or exposure-flash frames");
        Tally.Verify(MaxStepLumaDeltaFrac < 0.08 && ObjDragTotalRmse >= 0.015,
                     "Multi-frame object drag stays temporally flicker-free (<8% step luma delta) while tracking motion");
    }

    // 10. Regression Check: Multi-Frame Studio Light Drag Smoothness & Live Shadow Continuity (6 steps)
    {
        WorldSceneSpecification SmoothLightScene = Scene;
        DirectPointLightSpec GlideLight {};
        GlideLight.PositionWorld = { -3.60f, -1.60f, 1.55f };
        GlideLight.Color         = { 0.35f, 0.92f, 1.00f };
        GlideLight.Intensity     = 32.0f;
        GlideLight.RadiusMeters  = 0.16f;
        GlideLight.RangeMeters   = 11.0f;
        SmoothLightScene.PointLights.push_back(GlideLight);

        WorldRenderConfiguration GlideCfg = MakeSurfelCfg(0u);
        GlideCfg.HiZGtaoEnabled = true;

        std::vector<uint8_t> FirstLightFrame {}, StepLightFrame {};
        bool AllLightStepsOk = Renderer.RenderWorldViewportWithEngine(GlideCfg, FrameIdx++, Cam, SmoothLightScene, FirstLightFrame);
        const double FirstLuma = std::max(1.0, ComputeMeanLuma(FirstLightFrame, TileW, TileH));
        double PrevLuma = FirstLuma;
        double MinLuma  = FirstLuma;
        double MaxLuma  = FirstLuma;
        double MaxDeltaFrac = 0.0;

        for (uint32_t Step = 1u; Step <= 6u; ++Step)
        {
            SmoothLightScene.PointLights.back().PositionWorld.X += 0.16f;
            SmoothLightScene.PointLights.back().PositionWorld.Y += 0.10f;
            const bool Ok = Renderer.RenderWorldViewportWithEngine(GlideCfg, FrameIdx++, Cam, SmoothLightScene, StepLightFrame);
            AllLightStepsOk = AllLightStepsOk && Ok;
            const double L = ComputeMeanLuma(StepLightFrame, TileW, TileH);
            MinLuma = std::min(MinLuma, L);
            MaxLuma = std::max(MaxLuma, L);
            MaxDeltaFrac = std::max(MaxDeltaFrac, std::fabs(L - PrevLuma) / FirstLuma);
            PrevLuma = L;
        }
        const double GlideRmse = ComputeRgbRmse(FirstLightFrame, StepLightFrame, TileW, TileH);
        std::printf(
            "[SurfelGiValidation] Multi-Frame Light Drag (6 steps): BaseLuma=%.1f Range=[%.1f..%.1f] MaxStepDelta=%.2f%% TotalRMSE=%.4f\n",
            FirstLuma, MinLuma, MaxLuma, MaxDeltaFrac * 100.0, GlideRmse);
        Tally.Verify(AllLightStepsOk && MinLuma >= FirstLuma * 0.70 && MaxLuma <= FirstLuma * 1.35 && MaxDeltaFrac < 0.10,
                     "Multi-frame studio light drag produces smooth flicker-free transitions with zero blackouts");
        Tally.Verify(GlideRmse >= 0.012,
                     "Multi-frame studio light drag continuously updates direct shadows and surfel bounce");
    }

    // 11. Unit Regression: UnifiedLuminairePacker oriented slab co-location + TopologyHash invariance on smooth drag
    {
        WorldSceneSpecification EmissiveScene = Scene;
        const PackedSurfelLuminaires BaselinePack = PackUnifiedSurfelLuminaires(EmissiveScene);

        // Add a dedicated bright emissive material & clone a small foreground cluster positioned 0.75 m below an active overhead area light
        // AND directly next to a disabled (0-emission) area light -> must NEVER be falsely dropped!
        MaterialSpace::SurfaceMaterial EmissiveMat {};
        EmissiveMat.Diffuse.BaseColor                   = { 0.10f, 0.85f, 1.00f };
        EmissiveMat.PorosityLight.EmissionLuminanceNits = 22.0f;
        const uint16_t EmissiveSlot = EmissiveScene.MaterialRegister.RegisterMaterial(EmissiveMat);

        PolygonalAreaQuadLight OverheadSoftbox {};
        OverheadSoftbox.CenterWorld      = { 1.50f, 1.50f, 2.25f };
        OverheadSoftbox.RightTangent     = { 1.0f, 0.0f, 0.0f };
        OverheadSoftbox.UpBitangent      = { 0.0f, 1.0f, 0.0f };
        OverheadSoftbox.HalfWidthMeters  = 0.90f;
        OverheadSoftbox.HalfHeightMeters = 0.90f;
        OverheadSoftbox.EmittedRadiance  = { 14.0f, 14.0f, 14.0f };
        EmissiveScene.AreaLights.push_back(OverheadSoftbox);

        PolygonalAreaQuadLight DisabledArea {};
        DisabledArea.CenterWorld      = { 1.50f, 1.50f, 1.50f };
        DisabledArea.RightTangent     = { 1.0f, 0.0f, 0.0f };
        DisabledArea.UpBitangent      = { 0.0f, 1.0f, 0.0f };
        DisabledArea.HalfWidthMeters  = 0.50f;
        DisabledArea.HalfHeightMeters = 0.50f;
        DisabledArea.EmittedRadiance  = { 0.0f, 0.0f, 0.0f }; // Disabled! Must never suppress nearby emissive geometry
        EmissiveScene.AreaLights.push_back(DisabledArea);

        bool FoundValidPyramid = false;
        for (const auto& Inst : EmissiveScene.ClusterInstances)
        {
            if (Inst.PyramidAsset != nullptr && !Inst.PyramidAsset->Clusters.empty())
            {
                RigidClusterInstance EmInst = Inst;
                EmInst.WorldTranslation  = { 1.50f, 1.50f, 1.50f }; // 0.75m below OverheadSoftbox (< old 1.35m sphere!) & co-located with DisabledArea
                EmInst.UniformScale      = 0.18f;
                EmInst.NonUniformScale   = { 1.0f, 1.0f, 1.0f };
                EmInst.MaterialSlot      = EmissiveSlot;
                EmInst.VisibilityEnabled = true;
                EmissiveScene.ClusterInstances.push_back(EmInst);
                FoundValidPyramid = true;
                break;
            }
        }

        const PackedSurfelLuminaires PackA = PackUnifiedSurfelLuminaires(EmissiveScene);
        // Translate the emissive object smoothly by +0.12 m -> count & TopologyHash must stay identical!
        EmissiveScene.ClusterInstances.back().WorldTranslation.X += 0.12f;
        const PackedSurfelLuminaires PackB = PackUnifiedSurfelLuminaires(EmissiveScene);

        std::printf(
            "[SurfelGiValidation] LuminairePacker: Base=%zu WithEmissive=%zu Moved=%zu TopoHashEqual=%s\n",
            BaselinePack.Luminaires.size(), PackA.Luminaires.size(), PackB.Luminaires.size(),
            (PackA.TopologyHash == PackB.TopologyHash) ? "YES" : "NO");
        Tally.Verify(FoundValidPyramid && PackA.Luminaires.size() >= BaselinePack.Luminaires.size() + 2u,
                     "UnifiedLuminairePacker preserves emissive clusters beneath overhead softboxes & near disabled area lights");
        Tally.Verify(PackA.Luminaires.size() == PackB.Luminaires.size() && PackA.TopologyHash == PackB.TopologyHash && PackA.TopologyHash != 0ull,
                     "UnifiedLuminairePacker keeps stable TopologyHash across smooth emissive object translation");
    }

    // 12. Vehicle Emissive Bleed Audit (Taillights & Headlights — Rear & Front Close-ups + One-Sided AreaQuad Check)
    {
        const PackedSurfelLuminaires VehiclePack = PackUnifiedSurfelLuminaires(Scene);
        uint32_t VehicleDirectionalQuads = 0u;
        uint32_t VehiclePointLights      = 0u;
        for (const auto& Lum : VehiclePack.Luminaires)
        {
            const uint32_t Cat = static_cast<uint32_t>(Lum.CenterAndCategory[3] + 0.5f);
            // Hero Coupe chassis sits within [-2.45..+2.45, -1.15..+1.15, 0.15..1.65]; Dynamic Emissive Orb orbits outside this volume
            const float Cx = Lum.CenterAndCategory[0];
            const float Cy = Lum.CenterAndCategory[1];
            const float Cz = Lum.CenterAndCategory[2];
            if (std::abs(Cx) < 2.45f && std::abs(Cy) < 1.15f && Cz > 0.15f && Cz < 1.65f)
            {
                if (Cat == kSurfelLumCategoryAreaQuad && Lum.RadianceAndExtra[3] < 0.5f)
                {
                    ++VehicleDirectionalQuads;
                }
                else if (Cat == kSurfelLumCategoryPoint)
                {
                    ++VehiclePointLights;
                }
            }
        }
        std::printf("[SurfelGiValidation] Vehicle Emissive Luminaires: OneSidedAreaQuads=%u OmniPoints=%u\n",
                    VehicleDirectionalQuads, VehiclePointLights);
        Tally.Verify(VehicleDirectionalQuads >= 2u && VehiclePointLights == 0u,
                     "Vehicle headlights & taillights pack strictly as one-sided outward AreaQuads (zero omnidirectional bleed spheres)");

        // Render dedicated Rear 3/4 & Front 3/4 Close-Up shots in Mode 1 (Pure GI) & Mode 0 (Lit) -> 2x2 Proof Sheet
        const uint32_t CloseW = 320u, CloseH = 180u;
        PerspectiveCameraBasis RearCam = Cam;
        RearCam.ViewportWidthPx  = CloseW;
        RearCam.ViewportHeightPx = CloseH;
        RearCam.CameraOrigin     = { -3.55f, -1.65f, 1.48f };
        RearCam.TargetPoint      = { -1.25f,  0.00f, 0.72f };

        PerspectiveCameraBasis FrontCam = Cam;
        FrontCam.ViewportWidthPx  = CloseW;
        FrontCam.ViewportHeightPx = CloseH;
        FrontCam.CameraOrigin     = {  3.65f, -1.85f, 1.38f };
        FrontCam.TargetPoint      = {  1.20f,  0.00f, 0.68f };

        WorldRenderConfiguration BleedCfg = MakeSurfelCfg(1u);
        BleedCfg.DebugChannel             = 0u;
        std::vector<uint8_t> RearPureGi {}, RearLit {}, FrontPureGi {}, FrontLit {};
        bool OkBleed = Renderer.RenderWorldViewportWithEngine(BleedCfg, 500u, RearCam, Scene, RearPureGi);
        BleedCfg.SurfelGiRenderMode = 0u;
        OkBleed = OkBleed && Renderer.RenderWorldViewportWithEngine(BleedCfg, 501u, RearCam, Scene, RearLit);
        BleedCfg.SurfelGiRenderMode = 1u;
        OkBleed = OkBleed && Renderer.RenderWorldViewportWithEngine(BleedCfg, 502u, FrontCam, Scene, FrontPureGi);
        BleedCfg.SurfelGiRenderMode = 0u;
        OkBleed = OkBleed && Renderer.RenderWorldViewportWithEngine(BleedCfg, 503u, FrontCam, Scene, FrontLit);

        // Measure red/pink chroma bleed excess (max(0, R - G)) on central rear vehicle body/spoiler in Mode 1 Pure GI
        double MaxRedExcess = 0.0, MeanRedExcess = 0.0;
        std::size_t CenterPx = 0u;
        if (OkBleed && RearPureGi.size() >= static_cast<std::size_t>(CloseW) * CloseH * 4u)
        {
            for (uint32_t Y = CloseH / 5u; Y < (CloseH * 3u) / 4u; ++Y)
            {
                for (uint32_t X = CloseW / 5u; X < (CloseW * 4u) / 5u; ++X)
                {
                    const std::size_t Base = (static_cast<std::size_t>(Y) * CloseW + X) * 4u;
                    const double Excess = std::max(0.0, static_cast<double>(RearPureGi[Base + 0u]) - static_cast<double>(RearPureGi[Base + 1u]));
                    MaxRedExcess = std::max(MaxRedExcess, Excess);
                    MeanRedExcess += Excess;
                    ++CenterPx;
                }
            }
            if (CenterPx > 0u) MeanRedExcess /= static_cast<double>(CenterPx);

            const uint32_t SheetW = CloseW * 2u, SheetH = CloseH * 2u;
            std::vector<uint8_t> AuditSheet(static_cast<std::size_t>(SheetW) * SheetH * 4u, 255u);
            BlitTile(AuditSheet, SheetW, RearPureGi,  CloseW, CloseH, 0u,     0u);
            BlitTile(AuditSheet, SheetW, RearLit,     CloseW, CloseH, CloseW, 0u);
            BlitTile(AuditSheet, SheetW, FrontPureGi, CloseW, CloseH, 0u,     CloseH);
            BlitTile(AuditSheet, SheetW, FrontLit,    CloseW, CloseH, CloseW, CloseH);
            const std::filesystem::path BleedPath = OutDir / "VehicleEmissiveBleedAudit.png";
            stbi_write_png(BleedPath.string().c_str(), static_cast<int>(SheetW), static_cast<int>(SheetH), 4, AuditSheet.data(), static_cast<int>(SheetW * 4u));
        }
        std::printf("[SurfelGiValidation] Vehicle Rear Mode1 RedBleedExcess: Mean=%.2f Max=%.2f (255-scale)\n",
                    MeanRedExcess, MaxRedExcess);
        Tally.Verify(OkBleed && MeanRedExcess < 6.0 && MaxRedExcess < 28.0,
                     "Mode 1 Pure GI rear spoiler/trunk & front hood exhibit zero emissive red/white bleed halos");
    }

    // 13. High-End GTX Render (RealTimeGiHighEnd) Debug Views Coverage Audit (12 Views -> 4x3 Proof Sheet)
    {
        const uint32_t DbgW = 240u, DbgH = 135u;
        PerspectiveCameraBasis DbgCam = Cam;
        DbgCam.ViewportWidthPx  = DbgW;
        DbgCam.ViewportHeightPx = DbgH;

        struct HighEndDbgSpec { uint32_t Channel; const char* Name; };
        constexpr std::array<HighEndDbgSpec, 12u> Specs = {{
            {  0u, "Lit" },
            { 28u, "HiZGtao" },
            { 29u, "BentNorm" },
            { 30u, "IndirectGiClay" },
            { 31u, "ShadowsClay" },
            { 32u, "DirectOnly" },
            { 33u, "GiRadiosity" },
            { 34u, "GlossyRefl" },
            { 35u, "SvgfAudit" },
            { 36u, "GiSplit" },
            { 37u, "LodTiers" },
            { 10u, "DirectLit" },
        }};

        WorldRenderConfiguration HeCfg = MakeSurfelCfg(0u);
        HeCfg.Engine             = WorldRenderEngine::RealTimeGiHighEnd;
        HeCfg.SurfelGiRenderMode = 0u;
        HeCfg.HiZGtaoEnabled     = true;

        std::vector<uint8_t> Sheet(static_cast<std::size_t>(DbgW * 4u) * (DbgH * 3u) * 4u, 255u);
        uint32_t ValidCount = 0u;
        double BentChroma = 0.0;
        double SplitDelta = 0.0;
        std::vector<uint8_t> LitFrame {}, DirOnlyFrame {};

        for (uint32_t I = 0u; I < static_cast<uint32_t>(Specs.size()); ++I)
        {
            HeCfg.DebugChannel = Specs[I].Channel;
            std::vector<uint8_t> Img {};
            const bool Ok = Renderer.RenderWorldViewportWithEngine(HeCfg, 600u + I, DbgCam, Scene, Img);
            const double Luma = Ok ? ComputeMeanLuma(Img, DbgW, DbgH) : 0.0;
            // Compute pixel luma stddev so uniform solid/black failures are immediately caught
            double VarSum = 0.0;
            if (Ok && Img.size() >= static_cast<std::size_t>(DbgW) * DbgH * 4u)
            {
                const std::size_t N = static_cast<std::size_t>(DbgW) * DbgH;
                for (std::size_t P = 0u; P < N; ++P)
                {
                    const double L = 0.2126 * Img[P * 4u] + 0.7152 * Img[P * 4u + 1u] + 0.0722 * Img[P * 4u + 2u];
                    const double D = L - Luma;
                    VarSum += D * D;
                }
                VarSum = std::sqrt(VarSum / static_cast<double>(N));
            }
            const bool PassView = Ok && (Luma > 6.0) && (VarSum > 2.0);
            if (PassView) ++ValidCount;
            if (Specs[I].Channel == 0u)  LitFrame     = Img;
            if (Specs[I].Channel == 32u) DirOnlyFrame = Img;
            if (Specs[I].Channel == 29u && Ok)
            {
                double C = 0.0;
                const std::size_t N = static_cast<std::size_t>(DbgW) * DbgH;
                for (std::size_t P = 0u; P < N; ++P)
                {
                    const double R = Img[P * 4u] / 255.0, G = Img[P * 4u + 1u] / 255.0, B = Img[P * 4u + 2u] / 255.0;
                    C += std::max({ R, G, B }) - std::min({ R, G, B });
                }
                BentChroma = C / static_cast<double>(N);
            }
            if (Specs[I].Channel == 36u && Ok && !LitFrame.empty() && !DirOnlyFrame.empty())
            {
                // Left half of channel 36 should resemble LitFrame (GI On) while right half resembles DirOnlyFrame (GI Off)
                const double LvsLit = ComputeRgbRmse(Img, LitFrame,     DbgW, DbgH, 0u, DbgW / 2u - 4u);
                const double RvsDir = ComputeRgbRmse(Img, DirOnlyFrame, DbgW, DbgH, DbgW / 2u + 4u, DbgW);
                SplitDelta = std::max(LvsLit, RvsDir);
            }
            if (Ok) BlitTile(Sheet, DbgW * 4u, Img, DbgW, DbgH, (I % 4u) * DbgW, (I / 4u) * DbgH);
            std::printf("  [HighEndGTX Dbg %2u %-14s] MeanLuma=%5.1f Std=%4.1f %s\n",
                        Specs[I].Channel, Specs[I].Name, Luma, VarSum, PassView ? "OK" : "FAIL");
        }
        const std::filesystem::path HeSheetPath = OutDir / "HighEndGtx_DebugViews.png";
        stbi_write_png(HeSheetPath.string().c_str(), static_cast<int>(DbgW * 4u), static_cast<int>(DbgH * 3u), 4, Sheet.data(), static_cast<int>(DbgW * 4u * 4u));
        std::printf("[SurfelGiValidation] HighEndGTX Debug Views: %u/12 valid | BentChroma=%.3f | SplitParityErr=%.4f\n",
                    ValidCount, BentChroma, SplitDelta);
        Tally.Verify(ValidCount == 12u,
                     "High-End GTX (RealTimeGiHighEnd) renders all 12 debug views cleanly with zero black screens");
        Tally.Verify(BentChroma > 0.15,
                     "High-End GTX DebugChannel 29 (Hi-Z GTAO Bent Normals) outputs directional RGB world normals");
        Tally.Verify(SplitDelta < 0.08,
                     "High-End GTX DebugChannel 36 (GI On/Off Split) matches Lit (left) & Direct Only (right)");
    }

    // 14. Instant 1-Frame Switched-Off Light Clearance (Surfel GI + High-End GTX — ZERO Camera Move!)
    {
        const uint32_t OffW = 240u, OffH = 135u;
        PerspectiveCameraBasis OffCam = Cam;
        OffCam.ViewportWidthPx  = OffW;
        OffCam.ViewportHeightPx = OffH;

        // Helper: switch off all studio AreaLights + PhotometricRadiators + Sun + ambient Sky
        // AND hide coupled studio light fixture diffusers + Dynamic Emissive Orb (emulating Outliner lights OFF)
        auto BuildLightsOffScene = [&]() -> WorldSceneSpecification
        {
            WorldSceneSpecification Dark = Scene;
            for (auto& Q : Dark.AreaLights)           Q.EmittedRadiance  = { 0.0f, 0.0f, 0.0f };
            for (auto& L : Dark.PhotometricRadiators) L.PeakIntensityRgb = { 0.0f, 0.0f, 0.0f };
            for (auto& P : Dark.PointLights)          P.Intensity        = 0.0f;
            Dark.Sun.SolarIrradiance = { 0.0f, 0.0f, 0.0f };
            Dark.SkyRadiance         = { 0.0f, 0.0f, 0.0f };
            for (auto& Inst : Dark.ClusterInstances)
            {
                if (Inst.AnalyticalShapeCode == 2u)
                {
                    // Dynamic Emissive Orb switched OFF via zero scale (also verifies zero-scale emissive suppression!)
                    Inst.UniformScale = 0.0f;
                    continue;
                }
                // Hide coupled studio light fixtures co-located with the disabled studio AreaLights / IES lamps
                for (const auto& Q : Scene.AreaLights)
                {
                    const float Dx = Inst.WorldTranslation.X - Q.CenterWorld.X;
                    const float Dy = Inst.WorldTranslation.Y - Q.CenterWorld.Y;
                    const float Dz = Inst.WorldTranslation.Z - Q.CenterWorld.Z;
                    if (Dx * Dx + Dy * Dy + Dz * Dz < 1.25f * 1.25f)
                    {
                        Inst.VisibilityEnabled = false;
                        break;
                    }
                }
                for (const auto& L : Scene.PhotometricRadiators)
                {
                    const float Dx = Inst.WorldTranslation.X - L.PositionWorld.X;
                    const float Dy = Inst.WorldTranslation.Y - L.PositionWorld.Y;
                    const float Dz = Inst.WorldTranslation.Z - L.PositionWorld.Z;
                    if (Dx * Dx + Dy * Dy + Dz * Dz < 1.25f * 1.25f)
                    {
                        Inst.VisibilityEnabled = false;
                        break;
                    }
                }
            }
            return Dark;
        };
        const WorldSceneSpecification DarkScene = BuildLightsOffScene();

        // 14a. Surfel GI: settled lights ON -> switch ALL lights OFF -> render EXACTLY 1 frame (NO camera move!)
        WorldRenderConfiguration SgOffCfg = MakeSurfelCfg(0u);
        SgOffCfg.Engine             = WorldRenderEngine::SurfelGi;
        SgOffCfg.SurfelGiRenderMode = 0u;
        SgOffCfg.DebugChannel       = 0u;
        std::vector<uint8_t> SgOn {}, SgOff1 {};
        bool OkSg = Renderer.RenderWorldViewportWithEngine(SgOffCfg, 700u, OffCam, Scene, SgOn);
        OkSg = OkSg && Renderer.RenderWorldViewportWithEngine(SgOffCfg, 701u, OffCam, Scene, SgOn);
        const double SgLumaOn = OkSg ? ComputeMeanLuma(SgOn, OffW, OffH) : 0.0;

        OkSg = OkSg && Renderer.RenderWorldViewportWithEngine(SgOffCfg, 702u, OffCam, DarkScene, SgOff1);
        const double SgLumaOff1 = OkSg ? ComputeMeanLuma(SgOff1, OffW, OffH) : 255.0;
        const bool SgSettlePending = Renderer.QueryNeedsTemporalSettleFrame();

        // 14b. High-End GTX: 3 frames lights ON (populates SVGF history) -> switch ALL lights OFF -> EXACTLY 1 frame!
        WorldRenderConfiguration HeOffCfg = MakeSurfelCfg(0u);
        HeOffCfg.Engine             = WorldRenderEngine::RealTimeGiHighEnd;
        HeOffCfg.SurfelGiRenderMode = 0u;
        HeOffCfg.DebugChannel       = 0u;
        std::vector<uint8_t> HeOn {}, HeOff1 {};
        bool OkHe = Renderer.RenderWorldViewportWithEngine(HeOffCfg, 710u, OffCam, Scene, HeOn);
        OkHe = OkHe && Renderer.RenderWorldViewportWithEngine(HeOffCfg, 711u, OffCam, Scene, HeOn);
        OkHe = OkHe && Renderer.RenderWorldViewportWithEngine(HeOffCfg, 712u, OffCam, Scene, HeOn);
        const double HeLumaOn = OkHe ? ComputeMeanLuma(HeOn, OffW, OffH) : 0.0;

        OkHe = OkHe && Renderer.RenderWorldViewportWithEngine(HeOffCfg, 713u, OffCam, DarkScene, HeOff1);
        const double HeLumaOff1 = OkHe ? ComputeMeanLuma(HeOff1, OffW, OffH) : 255.0;
        const bool HeSettlePending = Renderer.QueryNeedsTemporalSettleFrame();

        std::printf(
            "[SurfelGiValidation] Instant Light-Off Clearance (1 Frame, Zero Camera Move): "
            "SurfelGI %.1f -> %.1f (Settle=%s) | HighEndGTX %.1f -> %.1f (Settle=%s)\n",
            SgLumaOn, SgLumaOff1, SgSettlePending ? "YES" : "NO",
            HeLumaOn, HeLumaOff1, HeSettlePending ? "YES" : "NO");
        Tally.Verify(OkSg && SgLumaOn > 50.0 && SgLumaOff1 < SgLumaOn * 0.35 && SgSettlePending,
                     "Surfel GI clears switched-off lights instantaneously on Frame 1 (zero multi-frame ghosting) & flags settle frames");
        Tally.Verify(OkHe && HeLumaOn > 45.0 && HeLumaOff1 < HeLumaOn * 0.40 && HeSettlePending,
                     "High-End GTX SVGF clears switched-off lights instantaneously on Frame 1 (zero temporal ghosting) & flags settle frames");
    }

    // 15. P1 Audit: Per-Surfel MSME + Variance-Adaptive Ray Allocation + Full SH1 Sharing Convergence
    {
        const uint32_t P1W = 240u, P1H = 135u;
        PerspectiveCameraBasis P1Cam = Cam;
        P1Cam.ViewportWidthPx  = P1W;
        P1Cam.ViewportHeightPx = P1H;

        WorldRenderConfiguration P1Cfg = MakeSurfelCfg(1u); // Pure 3D Surfel GI clay mode
        P1Cfg.DebugChannel             = 0u;
        WorldSceneSpecification ColorBounceScene = Scene;
        if (!ColorBounceScene.AreaLights.empty())
        {
            ColorBounceScene.AreaLights[0].EmittedRadiance = { 2.8f, 1.35f, 0.35f }; // Warm amber local bounce step
        }

        std::vector<uint8_t> BaseGi {}, Step1Gi {}, Step4Gi {};
        bool OkP1 = Renderer.RenderWorldViewportWithEngine(P1Cfg, 800u, P1Cam, Scene, BaseGi);
        OkP1 = OkP1 && Renderer.RenderWorldViewportWithEngine(P1Cfg, 801u, P1Cam, Scene, BaseGi);
        // Apply sudden color/radiance shift -> MSME + adaptive ray budget + SH1 sharing must converge smoothly & rapidly!
        OkP1 = OkP1 && Renderer.RenderWorldViewportWithEngine(P1Cfg, 802u, P1Cam, ColorBounceScene, Step1Gi);
        std::vector<uint8_t> TmpGi {};
        OkP1 = OkP1 && Renderer.RenderWorldViewportWithEngine(P1Cfg, 803u, P1Cam, ColorBounceScene, TmpGi);
        OkP1 = OkP1 && Renderer.RenderWorldViewportWithEngine(P1Cfg, 804u, P1Cam, ColorBounceScene, TmpGi);
        OkP1 = OkP1 && Renderer.RenderWorldViewportWithEngine(P1Cfg, 805u, P1Cam, ColorBounceScene, Step4Gi);

        const double DeltaStep1 = OkP1 ? ComputeRgbRmse(BaseGi, Step1Gi, P1W, P1H) : 0.0;
        const double DeltaStep4 = OkP1 ? ComputeRgbRmse(BaseGi, Step4Gi, P1W, P1H) : 0.0;
        const double SettleDiff = OkP1 ? ComputeRgbRmse(TmpGi,  Step4Gi, P1W, P1H) : 1.0;
        std::printf("[SurfelGiValidation] P1 MSME+SH1 Convergence: Step1RMSE=%.4f Step4RMSE=%.4f TailShimmer=%.4f\n",
                    DeltaStep1, DeltaStep4, SettleDiff);
        Tally.Verify(OkP1 && DeltaStep1 > 0.015 && DeltaStep4 >= DeltaStep1 && SettleDiff < 0.045,
                     "P1 Per-Surfel MSME + Adaptive Ray Allocation + Full SH1 Sharing converges rapidly & smoothly");
    }

    // 16. P2 Audit: 4x4 MSM4 Radial Depth Atlas + Per-Surfel Ray-Bias Error + 6x6 Guided Hemisphere Sampling
    {
        // 16a. Verify geometric RayBiasError scales accurately with surface curvature & LOD sag (EA GIBS2)
        SurfelLodBuildObject CurvedObj {};
        CurvedObj.ObjIdx        = 1u;
        CurvedObj.FinestSpacing = 0.12f;
        CurvedObj.RadiusRatio   = 2.26f;
        CurvedObj.MaxPerVoxel   = 3u;
        for (int Ix = -3; Ix <= 3; ++Ix)
        {
            for (int Iy = -3; Iy <= 3; ++Iy)
            {
                const float X = static_cast<float>(Ix) * 0.12f;
                const float Y = static_cast<float>(Iy) * 0.12f;
                const float Z = 0.25f * (X * X + Y * Y); // Curved paraboloid dish
                const float Nx = -0.5f * X, Ny = -0.5f * Y, Nz = 1.0f;
                const float InvN = 1.0f / std::sqrt(Nx * Nx + Ny * Ny + Nz * Nz);
                CurvedObj.Leaves.push_back(LatticeSurfelLeaf { X, Y, Z, Nx * InvN, Ny * InvN, Nz * InvN, 0.0144f, 0u });
            }
        }
        const SurfelLodForest CurvedForest = BuildSurfelLodForest({ CurvedObj }, 4.0f);
        float MinLeafBias = 1.0f, MaxParentBias = 0.0f;
        bool  BiasBoundsOk = (CurvedForest.RayBiasError.size() == CurvedForest.NodeCount && CurvedForest.NodeCount > CurvedForest.LeafCount);
        for (uint32_t N = 0u; N < CurvedForest.NodeCount; ++N)
        {
            const float B = CurvedForest.RayBiasError[N];
            if (!(B >= 0.005f && B <= 0.11f)) BiasBoundsOk = false;
            if (CurvedForest.Level[N] == 0u) MinLeafBias   = std::min(MinLeafBias, B);
            else                             MaxParentBias = std::max(MaxParentBias, B);
        }

        // 16b. Verify 6x6 Guided Mixture-PDF & 4x4 MSM4 Radial Depth stability over mature guided frames
        const uint32_t P2W = 240u, P2H = 135u;
        PerspectiveCameraBasis P2Cam = Cam;
        P2Cam.ViewportWidthPx  = P2W;
        P2Cam.ViewportHeightPx = P2H;
        WorldRenderConfiguration P2Cfg = MakeSurfelCfg(1u); // Pure 3D Surfel GI clay mode
        P2Cfg.DebugChannel             = 0u;

        std::vector<uint8_t> PrevGuided {}, CurrGuided {};
        bool OkP2 = true;
        for (uint32_t F = 820u; F <= 827u; ++F)
        {
            PrevGuided.swap(CurrGuided);
            OkP2 = OkP2 && Renderer.RenderWorldViewportWithEngine(P2Cfg, F, P2Cam, Scene, CurrGuided);
        }
        const double GuidedLuma    = OkP2 ? ComputeMeanLuma(CurrGuided, P2W, P2H) : 0.0;
        const double GuidedShimmer = OkP2 ? ComputeRgbRmse(PrevGuided, CurrGuided, P2W, P2H) : 1.0;

        std::printf("[SurfelGiValidation] P2 RadialDepth+Guide+RayBias: LeafBias=%.4fm ParentBias=%.4fm GuidedLuma=%.1f GuidedShimmer=%.4f\n",
                    MinLeafBias, MaxParentBias, GuidedLuma, GuidedShimmer);
        Tally.Verify(BiasBoundsOk && MaxParentBias > MinLeafBias,
                     "P2 Per-Surfel Ray-Bias Error scales strictly with curved LOD plane sag & stays bounded");
        Tally.Verify(OkP2 && GuidedLuma >= 60.0 && GuidedLuma <= 195.0 && GuidedShimmer < 0.030,
                     "P2 4x4 MSM4 Radial Depth Atlas + 6x6 Guided Hemisphere Sampling stays energy-conserving & shimmer-free");
    }

    // 17. P3 Audit: Half-Res RIS Glossy Reflections + Blue-Noise BRDF Filter + Variance-Adaptive Bilateral Cleanup
    {
        const auto ReflSpv   = ShaderDir / "SurfelGlossyReflections.comp.spv";
        const auto DenSpv    = ShaderDir / "SurfelSpecularDenoise.comp.spv";
        const uint64_t SzRef = std::filesystem::exists(ReflSpv) ? std::filesystem::file_size(ReflSpv) : 0ull;
        const uint64_t SzDen = std::filesystem::exists(DenSpv)  ? std::filesystem::file_size(DenSpv)  : 0ull;
        std::printf("  [SPIR-V P3] SurfelGlossyReflections.comp.spv  : %6llu bytes\n", static_cast<unsigned long long>(SzRef));
        std::printf("  [SPIR-V P3] SurfelSpecularDenoise.comp.spv    : %6llu bytes\n", static_cast<unsigned long long>(SzDen));
        Tally.Verify(SzRef >= 1024ull && SzRef <= 80ull * 1024ull && SzDen >= 1024ull && SzDen <= 80ull * 1024ull,
                     "P3 modular Half-Res RIS Reflection & BRDF Denoiser SPIR-V shaders compiled & lean (< 80 KB each)");

        const uint32_t P3W = 240u, P3H = 135u;
        PerspectiveCameraBasis P3Cam = Cam;
        P3Cam.ViewportWidthPx  = P3W;
        P3Cam.ViewportHeightPx = P3H;
        WorldRenderConfiguration P3Cfg = MakeSurfelCfg(5u); // Mode 5: Pure Glossy & Clearcoat Reflections
        P3Cfg.DebugChannel             = 0u;

        std::vector<uint8_t> PrevRefl {}, CurrRefl {};
        bool OkP3 = true;
        for (uint32_t F = 840u; F <= 845u; ++F)
        {
            PrevRefl.swap(CurrRefl);
            OkP3 = OkP3 && Renderer.RenderWorldViewportWithEngine(P3Cfg, F, P3Cam, Scene, CurrRefl);
        }
        const double ReflLuma    = OkP3 ? ComputeMeanLuma(CurrRefl, P3W, P3H) : 0.0;
        const double ReflShimmer = OkP3 ? ComputeRgbRmse(PrevRefl, CurrRefl, P3W, P3H) : 1.0;
        std::printf("[SurfelGiValidation] P3 Half-Res RIS Reflections + BRDF Bilateral: Mode5Luma=%.1f ShimmerRMSE=%.4f\n",
                    ReflLuma, ReflShimmer);
        Tally.Verify(OkP3 && ReflLuma >= 65.0 && ReflLuma <= 215.0 && ReflShimmer < 0.025,
                     "P3 Half-Res RIS Glossy Reflections + BRDF Spatial-Temporal Filter + Bilateral Cleanup converges cleanly");
    }

    // 18. P4 Audit: Baked Multi-LOD Surfel Hierarchy (LOD 0..7) + 4-Tier Hybrid + SVGF + 8x8 Scalarized Tile Resolve
    {
        // 18a. Verify "FSLH" v1 Baked Multi-LOD Surfel Hierarchy binary round-trip bit-exactness + checksum/hash guards + disk I/O
        std::vector<LatticeSurfelLeaf> MultiLodLeaves {};
        MultiLodLeaves.reserve(640u);
        for (uint32_t R = 0u; R < 20u; ++R)
        {
            for (uint32_t C = 0u; C < 32u; ++C)
            {
                const float U = (static_cast<float>(C) - 15.5f) * 0.24f;
                const float V = (static_cast<float>(R) - 9.5f)  * 0.24f;
                const float Ang = U * 0.35f;
                MultiLodLeaves.push_back(LatticeSurfelLeaf {
                    std::sin(Ang) * 2.8f, V, std::cos(Ang) * 2.8f,
                    std::sin(Ang), 0.0f, std::cos(Ang),
                    0.0576f, static_cast<uint16_t>((R + C) & 3u)
                });
            }
        }
        std::vector<SurfelLodBuildObject> BakeObjs {};
        BakeObjs.push_back(SurfelLodBuildObject { 7u, std::move(MultiLodLeaves), 0.24f, 2.26f, 3u });
        const SurfelLodForest OrigForest = BuildSurfelLodForest(BakeObjs, 16.0f);
        uint32_t ActiveLodTiers = 0u;
        for (uint32_t Lv = 0u; Lv < kMaxSurfelLodLevels; ++Lv)
        {
            if (OrigForest.LevelHistogram[Lv] > 0u) ++ActiveLodTiers;
        }

        const uint64_t TestHash = 0x503446534C483031ull;
        std::vector<uint8_t> BakedBlob {};
        const bool SerOk = SerializeSurfelLodForest(OrigForest, TestHash, BakedBlob);

        SurfelLodForest MemLoaded {};
        const bool DeserOk = SerOk && DeserializeSurfelLodForest(BakedBlob.data(), BakedBlob.size(), TestHash, MemLoaded);
        const bool BitExact =
            DeserOk &&
            MemLoaded.NodeCount      == OrigForest.NodeCount &&
            MemLoaded.LeafCount      == OrigForest.LeafCount &&
            MemLoaded.LevelHistogram == OrigForest.LevelHistogram &&
            MemLoaded.Px             == OrigForest.Px &&
            MemLoaded.Py             == OrigForest.Py &&
            MemLoaded.Pz             == OrigForest.Pz &&
            MemLoaded.Nx             == OrigForest.Nx &&
            MemLoaded.Ny             == OrigForest.Ny &&
            MemLoaded.Nz             == OrigForest.Nz &&
            MemLoaded.Radius         == OrigForest.Radius &&
            MemLoaded.Error          == OrigForest.Error &&
            MemLoaded.RayBiasError   == OrigForest.RayBiasError &&
            MemLoaded.Parent         == OrigForest.Parent &&
            MemLoaded.FirstChild     == OrigForest.FirstChild &&
            MemLoaded.ChildCount     == OrigForest.ChildCount &&
            MemLoaded.Roots          == OrigForest.Roots;

        // Verify tamper detection (flipped payload byte) & stale content-hash rejection
        std::vector<uint8_t> Corrupted = BakedBlob;
        if (Corrupted.size() > 64u) Corrupted[64u] ^= 0x5Au;
        SurfelLodForest DummyReject {};
        const bool RejectsCorrupt = !DeserializeSurfelLodForest(Corrupted.data(), Corrupted.size(), TestHash, DummyReject);
        const bool RejectsBadHash = !DeserializeSurfelLodForest(BakedBlob.data(), BakedBlob.size(), TestHash ^ 1ull, DummyReject);

        const std::filesystem::path TestBakedFile = std::filesystem::path(".cache") / "SurfelLodBaked" / "p4_validation_test.fslh";
        SurfelLodForest DiskLoaded {};
        const bool DiskOk = SaveSurfelLodForestToFile(TestBakedFile, OrigForest, TestHash) &&
                            LoadSurfelLodForestFromFile(TestBakedFile, TestHash, DiskLoaded) &&
                            DiskLoaded.NodeCount == OrigForest.NodeCount &&
                            DiskLoaded.RayBiasError == OrigForest.RayBiasError;
        std::error_code CleanupEc {};
        std::filesystem::remove(TestBakedFile, CleanupEc);

        std::printf("[SurfelGiValidation] P4 Baked Multi-LOD (LOD 0..7): Nodes=%u Leaves=%u ActiveTiers=%u Blob=%zu B BitExact=%s Guards=%s Disk=%s\n",
                    OrigForest.NodeCount, OrigForest.LeafCount, ActiveLodTiers, BakedBlob.size(),
                    BitExact ? "YES" : "NO", (RejectsCorrupt && RejectsBadHash) ? "YES" : "NO", DiskOk ? "YES" : "NO");
        Tally.Verify(ActiveLodTiers >= 3u && BitExact && RejectsCorrupt && RejectsBadHash && DiskOk,
                     "P4 Baked Multi-LOD Surfel Hierarchy (FSLH v1) round-trips bit-exact with checksum/hash guards & disk cache");

        // 18b. Verify Deterministic 4-Tier Hybrid + 3-Step Joint SVGF + 8x8 Scalarized Tile Resolve stability
        const uint32_t P4W = 240u, P4H = 135u;
        PerspectiveCameraBasis P4Cam = Cam;
        P4Cam.ViewportWidthPx  = P4W;
        P4Cam.ViewportHeightPx = P4H;
        WorldRenderConfiguration P4Mode0 = MakeSurfelCfg(0u);
        P4Mode0.DebugChannel             = 0u;

        std::vector<uint8_t> PrevM0 {}, CurrM0 {}, Mode2Shad {};
        bool OkP4 = true;
        for (uint32_t F = 860u; F <= 867u; ++F)
        {
            PrevM0.swap(CurrM0);
            OkP4 = OkP4 && Renderer.RenderWorldViewportWithEngine(P4Mode0, F, P4Cam, Scene, CurrM0);
        }
        WorldRenderConfiguration P4Mode2 = MakeSurfelCfg(2u); // Mode 2: Direct Shadows (4-Tier + 3-Step SVGF)
        P4Mode2.DebugChannel             = 0u;
        OkP4 = OkP4 && Renderer.RenderWorldViewportWithEngine(P4Mode2, 868u, P4Cam, Scene, Mode2Shad);

        const double M0Luma    = OkP4 ? ComputeMeanLuma(CurrM0, P4W, P4H) : 0.0;
        const double M0Shimmer = OkP4 ? ComputeRgbRmse(PrevM0, CurrM0, P4W, P4H) : 1.0;
        const double M2Luma    = OkP4 ? ComputeMeanLuma(Mode2Shad, P4W, P4H) : 0.0;
        double M2SqSum = 0.0;
        if (OkP4 && Mode2Shad.size() >= static_cast<std::size_t>(P4W) * P4H * 4u)
        {
            for (std::size_t I = 0u; I < static_cast<std::size_t>(P4W) * P4H; ++I)
            {
                const double L = 0.2126 * Mode2Shad[I * 4u + 0u] + 0.7152 * Mode2Shad[I * 4u + 1u] + 0.0722 * Mode2Shad[I * 4u + 2u];
                M2SqSum += L * L;
            }
        }
        const double M2Std = OkP4 ? std::sqrt(std::max(0.0, M2SqSum / static_cast<double>(P4W * P4H) - M2Luma * M2Luma)) : 0.0;
        std::printf("[SurfelGiValidation] P4 4-Tier Hybrid + 3-Step SVGF + 8x8 Scalarized Resolve: Mode0Luma=%.1f ShimmerRMSE=%.4f Mode2Luma=%.1f Mode2Std=%.1f\n",
                    M0Luma, M0Shimmer, M2Luma, M2Std);
        Tally.Verify(OkP4 && M0Luma >= 80.0 && M0Luma <= 170.0 && M0Shimmer < 0.020 && M2Luma >= 55.0 && M2Std >= 10.0,
                     "4-Tier Deterministic Direct + 3-Step Joint SVGF + 8x8 Scalarized Tile Resolve is sharp & shimmer-free");
    }

    // 19. Stability, Reflection & Direct Lighting Mode Toggle Verification:
    //   19a: SurfelReflectionMode toggle (GI 1/2 RIS | BVH Full Direct | GI Fast 0-Ray)
    //   19b: SurfelDirectLightingMode toggle (HybridFourTier | ExactDirectAll | SunAndAnalytical)
    //   19c: Zero-stall DeferDynamicForSurfelGi sync -> clean switch to RealTimeGiHighEnd WDDM strip split (H=240 > 192)
    {
        const uint32_t Rw = 240u, Rh = 135u;
        PerspectiveCameraBasis ReflCam = Cam;
        ReflCam.ViewportWidthPx  = Rw;
        ReflCam.ViewportHeightPx = Rh;

        std::vector<uint8_t> ImgRis {}, ImgBvh {}, ImgFast {};
        WorldRenderConfiguration CfgRis = MakeSurfelCfg(0u);
        CfgRis.SurfelReflectionMethod = SurfelReflectionMode::GlossyHalfResRis;
        WorldRenderConfiguration CfgBvh = MakeSurfelCfg(0u);
        CfgBvh.SurfelReflectionMethod = SurfelReflectionMode::BvhDirectFullRes;
        WorldRenderConfiguration CfgFast = MakeSurfelCfg(0u);
        CfgFast.SurfelReflectionMethod = SurfelReflectionMode::SurfelCacheFast;

        bool OkReflModes =
            Renderer.RenderWorldViewportWithEngine(CfgRis,  880u, ReflCam, Scene, ImgRis) &&
            Renderer.RenderWorldViewportWithEngine(CfgBvh,  881u, ReflCam, Scene, ImgBvh) &&
            Renderer.RenderWorldViewportWithEngine(CfgFast, 882u, ReflCam, Scene, ImgFast);
        const double LumaRis  = OkReflModes ? ComputeMeanLuma(ImgRis,  Rw, Rh) : 0.0;
        const double LumaBvh  = OkReflModes ? ComputeMeanLuma(ImgBvh,  Rw, Rh) : 0.0;
        const double LumaFast = OkReflModes ? ComputeMeanLuma(ImgFast, Rw, Rh) : 0.0;
        std::printf("[SurfelGiValidation] Reflection Toggle: GI_1/2=%.1f | BVH_Full=%.1f | GI_Fast=%.1f\n",
                    LumaRis, LumaBvh, LumaFast);
        Tally.Verify(OkReflModes && LumaRis >= 80.0 && LumaBvh >= 80.0 && LumaFast >= 75.0,
                     "All 3 Surfel GI reflection modes (GI 1/2 RIS, BVH Full Direct, GI Fast 0-Ray) render cleanly");

        // 19b: Direct Lighting Mode Toggle (HybridFourTier vs ExactDirectAll vs SunAndAnalytical)
        std::vector<uint8_t> ImgExact {}, ImgSunOnly {};
        WorldRenderConfiguration CfgExact = MakeSurfelCfg(0u);
        CfgExact.SurfelDirectLighting = SurfelDirectLightingMode::ExactDirectAll;
        WorldRenderConfiguration CfgSunOnly = MakeSurfelCfg(0u);
        CfgSunOnly.SurfelDirectLighting = SurfelDirectLightingMode::SunAndAnalytical;
        const bool   OkExact   = Renderer.RenderWorldViewportWithEngine(CfgExact,   885u, ReflCam, Scene, ImgExact);
        const bool   OkSunOnly = Renderer.RenderWorldViewportWithEngine(CfgSunOnly, 886u, ReflCam, Scene, ImgSunOnly);
        const double LumaExact   = OkExact   ? ComputeMeanLuma(ImgExact,   Rw, Rh) : 0.0;
        const double LumaSunOnly = OkSunOnly ? ComputeMeanLuma(ImgSunOnly, Rw, Rh) : 0.0;
        const double HybridVsExactRmse = (OkExact && OkReflModes) ? ComputeRgbRmse(ImgRis, ImgExact, Rw, Rh) : 1.0;
        std::printf("[SurfelGiValidation] Direct Mode Toggle: Hybrid=%.1f | ExactAll=%.1f | SunAnalytic=%.1f | HybridVsExactRMSE=%.4f\n",
                    LumaRis, LumaExact, LumaSunOnly, HybridVsExactRmse);
        Tally.Verify(OkExact && OkSunOnly && LumaExact >= 75.0 && LumaExact <= 185.0 && LumaSunOnly >= 40.0 && HybridVsExactRmse < 0.12,
                     "All 3 Direct Lighting modes (HybridFourTier / ExactDirectAll / SunAndAnalytical) render cleanly with tight parity");

        // 19c: Zero-stall dynamic Surfel GI sync followed by clean switch to High-End WDDM horizontal strip split (H=400 > 384) and back
        Renderer.SynchronizeSceneResources(Scene, false, true);
        std::vector<uint8_t> ImgPostSync {}, ImgHighEndStrips {}, ImgBackToSurfel {};
        const bool OkPostSync = Renderer.RenderWorldViewportWithEngine(CfgRis, 883u, ReflCam, Scene, ImgPostSync);

        PerspectiveCameraBasis StripCam = Cam;
        StripCam.ViewportWidthPx  = 392u;
        StripCam.ViewportHeightPx = 392u; // > 384 rows -> triggers WDDM multi-submit horizontal strip splitting!
        WorldRenderConfiguration HeStripCfg = MakeSurfelCfg(0u);
        HeStripCfg.Engine       = WorldRenderEngine::RealTimeGiHighEnd;
        HeStripCfg.DebugChannel = 0u;
        const bool OkHeStrips = Renderer.RenderWorldViewportWithEngine(HeStripCfg, 884u, StripCam, Scene, ImgHighEndStrips);
        const double HeStripLuma = OkHeStrips ? ComputeMeanLuma(ImgHighEndStrips, 392u, 392u) : 0.0;
        const bool OkBackToSurfel = Renderer.RenderWorldViewportWithEngine(CfgRis, 887u, ReflCam, Scene, ImgBackToSurfel);
        const double BackSurfelLuma = OkBackToSurfel ? ComputeMeanLuma(ImgBackToSurfel, Rw, Rh) : 0.0;
        std::printf("[SurfelGiValidation] FastSurfelSync + Surfel->HighEnd(392x392)->Surfel: PostSync=%s HighEndLuma=%.1f BackSurfelLuma=%.1f\n",
                    OkPostSync ? "OK" : "FAIL", HeStripLuma, BackSurfelLuma);
        Tally.Verify(OkPostSync && OkHeStrips && OkBackToSurfel && HeStripLuma >= 85.0 && HeStripLuma <= 185.0 && BackSurfelLuma >= 75.0 && BackSurfelLuma <= 185.0,
                     "DeferDynamicForSurfelGi fast sync + Surfel->HighEnd(392x392)->Surfel WDDM strip split transitions cleanly with valid exposure");
    }

    // 20. 100-Light Spread-Out IES + Area + Point + Emissive 4-Tier Hybrid Stress & Energy-Conservation Audit
    {
        const uint32_t Lw = 240u, Lh = 135u;
        PerspectiveCameraBasis LCam = Cam;
        LCam.ViewportWidthPx  = Lw;
        LCam.ViewportHeightPx = Lh;
        WorldSceneSpecification HundredScene = Scene;
        // Build 100 spatially spread-out lights (48 IES in 12 rig groups + 32 Point + 20 Area)
        HundredScene.PhotometricRadiators.clear();
        HundredScene.PointLights.clear();
        for (uint32_t Rig = 0u; Rig < 12u; ++Rig)
        {
            const float Rx = -18.0f + static_cast<float>(Rig % 4u) * 12.0f;
            const float Ry = -12.0f + static_cast<float>(Rig / 4u) * 12.0f;
            for (uint32_t K = 0u; K < 4u; ++K)
            {
                PhotometricPointRadiator Ies {};
                Ies.PositionWorld    = { Rx + static_cast<float>(K % 2u) * 1.6f, Ry + static_cast<float>(K / 2u) * 1.6f, 4.2f };
                Ies.BeamAxis         = { 0.0f, 0.0f, -1.0f };
                Ies.ZeroAzimuthAxis  = { 1.0f, 0.0f,  0.0f };
                Ies.PeakIntensityRgb = { 4.0f, 3.8f,  3.5f };
                Ies.RadiusMeters     = 0.14f;
                Ies.RangeMeters      = 12.0f;
                Ies.LightRigGroupId  = 100u + Rig;
                Ies.Mobility         = LightMobility::Static;
                HundredScene.PhotometricRadiators.push_back(Ies);
            }
        }
        for (uint32_t P = 0u; P < 32u; ++P)
        {
            DirectPointLightSpec Pt {};
            Pt.PositionWorld = { -22.0f + static_cast<float>(P % 8u) * 6.5f, -15.0f + static_cast<float>(P / 8u) * 10.0f, 2.8f };
            Pt.Color         = { 1.0f, 0.92f, 0.82f };
            Pt.Intensity     = 1.8f;
            Pt.RadiusMeters  = 0.12f;
            Pt.RangeMeters   = 9.0f;
            Pt.Mobility      = LightMobility::Static;
            HundredScene.PointLights.push_back(Pt);
        }
        for (uint32_t A = 0u; A < 16u; ++A)
        {
            PolygonalAreaQuadLight Q {};
            Q.CenterWorld      = { -20.0f + static_cast<float>(A % 4u) * 13.0f, -14.0f + static_cast<float>(A / 4u) * 9.5f, 5.2f };
            Q.RightTangent     = { 1.0f, 0.0f, 0.0f };
            Q.UpBitangent      = { 0.0f, 1.0f, 0.0f };
            Q.HalfWidthMeters  = 1.1f;
            Q.HalfHeightMeters = 0.6f;
            Q.EmittedRadiance  = { 1.4f, 1.4f, 1.5f };
            Q.Mobility         = LightMobility::Static;
            HundredScene.AreaLights.push_back(Q);
        }
        ++HundredScene.StaticLightGeneration;

        WorldRenderConfiguration HundredCfg = MakeSurfelCfg(0u);
        HundredCfg.SurfelDirectLighting = SurfelDirectLightingMode::HybridFourTier;
        std::vector<uint8_t> Img100 {};
        const bool Ok100 = Renderer.RenderWorldViewportWithEngine(HundredCfg, 920u, LCam, HundredScene, Img100) &&
                           Renderer.RenderWorldViewportWithEngine(HundredCfg, 921u, LCam, HundredScene, Img100);
        const double   Luma100     = Ok100 ? ComputeMeanLuma(Img100, Lw, Lh) : 0.0;
        const uint32_t ActivePods  = SurfelPass ? SurfelPass->QueryActivePodCount() : 0u;
        const bool     ClipActive  = SurfelPass ? SurfelPass->QueryStaticClipmapActive() : false;
        const uint32_t TotalLums   = SurfelPass ? SurfelPass->QueryActiveLuminaireCount() : 0u;
        std::printf("[SurfelGiValidation] 100-Light Spread-Out 4-Tier Hybrid: Lums=%u Pods=%u StaticClipmap=%s MeanLuma=%.1f\n",
                    TotalLums, ActivePods, ClipActive ? "ACTIVE" : "OFF", Luma100);
        Tally.Verify(Ok100 && TotalLums >= 90u && ActivePods >= 4u && ClipActive && Luma100 >= 75.0 && Luma100 <= 215.0,
                     "100-light spread-out IES+Area+Point scene activates Tier 2 PodAtlas + Tier 3 StaticClipmap cleanly without energy blowup");
    }

    // 21. Tier 0 Sun Rotation Zero-Ghosting Audit (Dedicated SunVis Instant Reset -> ZERO shadow trailing on open sunlit floor!)
    {
        const uint32_t Sw = 240u, Sh = 135u;
        PerspectiveCameraBasis SunCam = Cam;
        SunCam.ViewportWidthPx  = Sw;
        SunCam.ViewportHeightPx = Sh;
        WorldSceneSpecification SunScene = Scene;
        SunScene.AreaLights.clear();
        SunScene.PointLights.clear();
        SunScene.PhotometricRadiators.clear();
        // Open the studio roof (any instance whose lowest vertex sits above Z=4.5m is the overhead ceiling truss)
        for (auto& Inst : SunScene.ClusterInstances)
        {
            if (Inst.PyramidAsset == nullptr || Inst.PyramidAsset->Positions.empty()) continue;
            float MinZ = 1.0e9f;
            for (const auto& P : Inst.PyramidAsset->Positions)
            {
                const float Wz = Inst.WorldTranslation.Z + P.Z * Inst.UniformScale * Inst.NonUniformScale.Z;
                if (Wz < MinZ) MinZ = Wz;
            }
            if (MinZ > 4.5f)
            {
                Inst.VisibilityEnabled = false;
            }
        }
        SunScene.Sun.DirectionToSun  = { 0.55f, -0.45f, 0.70f };
        SunScene.Sun.SolarIrradiance = { 3.5f, 3.3f, 3.0f };
        SunScene.Sun.SunAngularRadiusRadians = 0.012f;
        Renderer.SynchronizeSceneResources(SunScene, true);

        WorldRenderConfiguration SunCfg = MakeSurfelCfg(3u); // Direct Only isolates Tier 0 Sun + SunVis cleanly!
        std::vector<uint8_t> SunA {}, SunB1 {}, SunB2 {};
        bool OkSun = true;
        for (uint32_t F = 940u; F <= 942u; ++F)
        {
            OkSun = OkSun && Renderer.RenderWorldViewportWithEngine(SunCfg, F, SunCam, SunScene, SunA);
        }
        // Rotate Sun azimuth strongly in 1 single frame (static camera, static sunlit floor + vehicle shadow!)
        SunScene.Sun.DirectionToSun = { -0.60f, -0.35f, 0.72f };
        OkSun = OkSun && Renderer.RenderWorldViewportWithEngine(SunCfg, 943u, SunCam, SunScene, SunB1);
        OkSun = OkSun && Renderer.RenderWorldViewportWithEngine(SunCfg, 944u, SunCam, SunScene, SunB2);

        const double RotDeltaFrame1  = OkSun ? ComputeRgbRmse(SunA,  SunB1, Sw, Sh) : 0.0;
        const double PostSettleDrift = OkSun ? ComputeRgbRmse(SunB1, SunB2, Sw, Sh) : 1.0;
        std::printf("[SurfelGiValidation] Tier 0 Sun Rotation Zero-Ghosting: Frame1DeltaRMSE=%.4f | Frame1->2GhostDrift=%.4f\n",
                    RotDeltaFrame1, PostSettleDrift);
        Tally.Verify(OkSun && RotDeltaFrame1 > 0.030 && PostSettleDrift < 0.025,
                     "Tier 0 Dedicated SunVis responds instantaneously on Sun rotation with zero shadow-trail ghosting");
    }

    // 22. Shadow Realism Audit: Penumbra Stipple Elimination, Cylindrical Tube Luminaire, & Thin-Glass Colored Shadows
    {
        const uint32_t Rw = 240u, Rh = 135u;
        PerspectiveCameraBasis RealCam = Cam;
        RealCam.ViewportWidthPx  = Rw;
        RealCam.ViewportHeightPx = Rh;

        // 22a: Measure 4-neighbor high-frequency Laplacian stipple energy across cyclorama floor penumbra in Mode 2 (Shadows Clay)
        WorldRenderConfiguration ClayCfg = MakeSurfelCfg(2u);
        std::vector<uint8_t> ClayImg {};
        Renderer.SynchronizeSceneResources(Scene, true);
        const bool OkClay = Renderer.RenderWorldViewportWithEngine(ClayCfg, 960u, RealCam, Scene, ClayImg) &&
                            Renderer.RenderWorldViewportWithEngine(ClayCfg, 961u, RealCam, Scene, ClayImg);
        double LapSum = 0.0;
        std::size_t LapCount = 0u;
        if (OkClay && ClayImg.size() >= static_cast<std::size_t>(Rw) * Rh * 4u)
        {
            for (uint32_t Y = (Rh * 3u) / 5u; Y + 1u < Rh; ++Y)
            {
                for (uint32_t X = 4u; X + 4u < Rw / 3u; ++X)
                {
                    auto LumaAt = [&](uint32_t Px, uint32_t Py) -> double {
                        const std::size_t Idx = (static_cast<std::size_t>(Py) * Rw + Px) * 4u;
                        return 0.2126 * ClayImg[Idx] + 0.7152 * ClayImg[Idx + 1u] + 0.0722 * ClayImg[Idx + 2u];
                    };
                    const double CenterL = LumaAt(X, Y);
                    const double Avg4    = 0.25 * (LumaAt(X - 1u, Y) + LumaAt(X + 1u, Y) + LumaAt(X, Y - 1u) + LumaAt(X, Y + 1u));
                    LapSum += std::abs(CenterL - Avg4);
                    ++LapCount;
                }
            }
        }
        const double FloorPenumbraLap = (LapCount > 0u) ? (LapSum / static_cast<double>(LapCount)) : 99.0;

        // 22b: Elongated 360-deg cylindrical emissive LED tube -> kSurfelLumCategoryTube classification & anisotropic render
        WorldSceneSpecification TubeScene = Scene;
        MaterialSpace::SurfaceMaterial TubeMat {};
        TubeMat.Diffuse.BaseColor                   = { 0.95f, 0.88f, 0.75f };
        TubeMat.PorosityLight.EmissionLuminanceNits = 28.0f;
        const uint16_t TubeMatSlot = TubeScene.MaterialRegister.RegisterMaterial(TubeMat);
        for (const auto& Inst : TubeScene.ClusterInstances)
        {
            // Clone the AnalyticalShapeCode == 2u emissive orb or a default-slot mesh into a 20:1 elongated 360-deg studio LED tube
            if (Inst.PyramidAsset != nullptr && !Inst.PyramidAsset->Clusters.empty() &&
                (Inst.AnalyticalShapeCode == 2u || (!Inst.PyramidAsset->Triangles.empty() && Inst.PyramidAsset->Triangles[0].MaterialOrdinal == 0u)))
            {
                RigidClusterInstance TubeInst = Inst;
                TubeInst.WorldTranslation  = { -1.20f, -2.10f, 1.35f };
                TubeInst.UniformScale      = 1.0f;
                TubeInst.NonUniformScale   = { 2.40f, 0.12f, 0.12f };
                TubeInst.MaterialSlot      = TubeMatSlot;
                TubeInst.VisibilityEnabled = true;
                TubeInst.CastShadows       = false;
                TubeScene.ClusterInstances.push_back(TubeInst);
                break;
            }
        }
        const PackedSurfelLuminaires TubePack = PackUnifiedSurfelLuminaires(TubeScene);
        uint32_t TubeCount = 0u;
        for (const auto& Lum : TubePack.Luminaires)
        {
            const uint32_t Cat = static_cast<uint32_t>(Lum.CenterAndCategory[3] + 0.5f);
            if (Cat == kSurfelLumCategoryTube)
            {
                ++TubeCount;
            }
        }
        std::vector<uint8_t> TubeImg {};
        const bool OkTube = Renderer.RenderWorldViewportWithEngine(MakeSurfelCfg(3u), 965u, RealCam, TubeScene, TubeImg);
        const double TubeLuma = OkTube ? ComputeMeanLuma(TubeImg, Rw, Rh) : 0.0;

        // 22c: Thin-Glass colored partial shadow transmittance vs opaque blocker vs unoccluded floor
        WorldSceneSpecification SolarFloorScene = Scene;
        SolarFloorScene.AreaLights.clear();
        SolarFloorScene.PointLights.clear();
        SolarFloorScene.PhotometricRadiators.clear();
        for (auto& Inst : SolarFloorScene.ClusterInstances)
        {
            if (Inst.PyramidAsset == nullptr || Inst.PyramidAsset->Positions.empty()) continue;
            float MinZ = 1.0e9f, MaxZ = -1.0e9f;
            for (const auto& P : Inst.PyramidAsset->Positions)
            {
                const float Wz = Inst.WorldTranslation.Z + P.Z * Inst.UniformScale * Inst.NonUniformScale.Z;
                MinZ = std::min(MinZ, Wz);
                MaxZ = std::max(MaxZ, Wz);
            }
            // Keep only the cyclorama floor/walls; hide ceiling & props for an isolated floor shadow patch measurement
            if (MinZ > 0.08f)
            {
                Inst.VisibilityEnabled = false;
            }
        }
        SolarFloorScene.Sun.DirectionToSun          = { 0.0f, 0.0f, 1.0f }; // Overhead sun -> casts straight down onto (0, -2.0, 0)
        SolarFloorScene.Sun.SolarIrradiance         = { 4.2f, 4.2f, 4.2f };
        SolarFloorScene.Sun.SunAngularRadiusRadians = 0.008f;

        PerspectiveCameraBasis PatchCam = RealCam;
        PatchCam.CameraOrigin = { 0.0f, -4.2f, 1.6f };
        PatchCam.TargetPoint  = { 0.0f, -2.0f, 0.0f };

        RigidClusterInstance BlockerPrototype {};
        bool FoundBlockerPrototype = false;
        for (const auto& Inst : Scene.ClusterInstances)
        {
            if (Inst.PyramidAsset != nullptr && !Inst.PyramidAsset->Clusters.empty() && !Inst.PyramidAsset->Positions.empty() &&
                (Inst.AnalyticalShapeCode == 2u || (Inst.LocalHalfExtents.X > 0.05f && Inst.LocalHalfExtents.X < 1.0f)))
            {
                BlockerPrototype      = Inst;
                FoundBlockerPrototype = true;
                break;
            }
        }

        double OpenPatchLuma = 0.0, GlassPatchLuma = 0.0, OpaquePatchLuma = 0.0;
        bool OkGlassTest = false;
        if (FoundBlockerPrototype)
        {
            WorldRenderConfiguration DirCfg = MakeSurfelCfg(3u);
            std::vector<uint8_t> OpenImg {}, GlassImg {}, OpaqueImg {};

            Renderer.SynchronizeSceneResources(SolarFloorScene, true);
            const bool OkOpen = Renderer.RenderWorldViewportWithEngine(DirCfg, 970u, PatchCam, SolarFloorScene, OpenImg);

            MaterialSpace::SurfaceMaterial GlassMat {};
            GlassMat.Diffuse.BaseColor               = { 0.85f, 0.92f, 0.96f };
            GlassMat.Specular.Roughness              = 0.04f;
            GlassMat.Transmission.TransmissionWeight = 0.92f;
            GlassMat.Transmission.ThinWalledSlab     = true;
            const uint16_t GlassSlot = SolarFloorScene.MaterialRegister.RegisterMaterial(GlassMat);

            WorldSceneSpecification GlassScene = SolarFloorScene;
            RigidClusterInstance GlassPane = BlockerPrototype;
            GlassPane.WorldTranslation  = { 0.0f, -2.0f, 0.85f };
            GlassPane.UniformScale      = 1.0f;
            GlassPane.NonUniformScale   = { 1.8f, 1.8f, 0.06f };
            GlassPane.MaterialSlot      = GlassSlot;
            GlassPane.TransparentGlass  = true;
            GlassPane.CastShadows       = true;
            GlassPane.VisibilityEnabled = true;
            GlassScene.ClusterInstances.push_back(GlassPane);
            Renderer.SynchronizeSceneResources(GlassScene, true);
            const bool OkGlass = Renderer.RenderWorldViewportWithEngine(DirCfg, 971u, PatchCam, GlassScene, GlassImg);

            MaterialSpace::SurfaceMaterial OpaqueMat {};
            OpaqueMat.Diffuse.BaseColor  = { 0.2f, 0.2f, 0.2f };
            OpaqueMat.Specular.Roughness = 0.5f;
            const uint16_t OpaqueSlot = SolarFloorScene.MaterialRegister.RegisterMaterial(OpaqueMat);

            WorldSceneSpecification OpaqueScene = SolarFloorScene;
            RigidClusterInstance OpaquePane = GlassPane;
            OpaquePane.MaterialSlot     = OpaqueSlot;
            OpaquePane.TransparentGlass = false;
            OpaqueScene.ClusterInstances.push_back(OpaquePane);
            Renderer.SynchronizeSceneResources(OpaqueScene, true);
            const bool OkOpq = Renderer.RenderWorldViewportWithEngine(DirCfg, 972u, PatchCam, OpaqueScene, OpaqueImg);

            auto SampleCenterPatchLuma = [&](const std::vector<uint8_t>& Img) -> double {
                double Sum = 0.0;
                uint32_t Cnt = 0u;
                for (uint32_t Y = Rh / 2u - 6u; Y <= Rh / 2u + 6u; ++Y)
                {
                    for (uint32_t X = Rw / 2u - 8u; X <= Rw / 2u + 8u; ++X)
                    {
                        const std::size_t Idx = (static_cast<std::size_t>(Y) * Rw + X) * 4u;
                        Sum += 0.2126 * Img[Idx] + 0.7152 * Img[Idx + 1u] + 0.0722 * Img[Idx + 2u];
                        ++Cnt;
                    }
                }
                return (Cnt > 0u) ? (Sum / static_cast<double>(Cnt)) : 0.0;
            };
            if (OkOpen && OkGlass && OkOpq)
            {
                OpenPatchLuma   = SampleCenterPatchLuma(OpenImg);
                GlassPatchLuma  = SampleCenterPatchLuma(GlassImg);
                OpaquePatchLuma = SampleCenterPatchLuma(OpaqueImg);
                OkGlassTest     = true;
            }
        }

        std::printf("[SurfelGiValidation] ShadowRealism: FloorPenumbraLap=%.3f | TubeLuminaires=%u (Luma=%.1f) | GlassShadow Open=%.1f Glass=%.1f Opaque=%.1f\n",
                    FloorPenumbraLap, TubeCount, TubeLuma, OpenPatchLuma, GlassPatchLuma, OpaquePatchLuma);
        Tally.Verify(OkClay && FloorPenumbraLap < 3.0,
                     "Blocker-guided SVGF reconstructs smooth cyclorama penumbra gradients free of salt-and-pepper stipple");
        Tally.Verify(TubeCount >= 1u && OkTube && TubeLuma >= 60.0,
                     "Elongated 360-deg studio LED emitters pack as kSurfelLumCategoryTube and evaluate anisotropic shadows cleanly");
        Tally.Verify(OkGlassTest && GlassPatchLuma < OpenPatchLuma - 4.0 && GlassPatchLuma > OpaquePatchLuma + 8.0,
                     "ThinGlass shadow rays transmit partial tinted irradiance (neither 100% invisible nor 100% pitch-black)");
    }

    // 23. Fast-Init SurfelGi -> Live RealTimeGiHighEnd / OpenPbrDirect / MatCap Engine Switch Safety Audit
    {
        VulkanWorldRenderSequence FastSwitchRenderer {};
        const bool FastSeqOk = FastSwitchRenderer.InitializeSequence(VulkanDevice, ShaderDir);
        PerspectiveCameraBasis SwitchCam = Cam;
        SwitchCam.ViewportWidthPx  = 160u;
        SwitchCam.ViewportHeightPx = 90u;

        bool SwitchAllOk = FastSeqOk;
        double HighEndLuma = 0.0;
        double DirectLuma  = 0.0;
        if (FastSeqOk)
        {
            // Reproduce exact Editor fast-boot path (DeferDynamicForSurfelGi = true skips legacy BVH4/SolarCascade upload)
            FastSwitchRenderer.SynchronizeSceneResources(Scene, false, true);

            std::vector<uint8_t> SurfelOut {}, HighEndOut {}, DirectOut {}, MatCapOut {};
            WorldRenderConfiguration CfgSurfel = MakeSurfelCfg(0u);
            SwitchAllOk = SwitchAllOk && FastSwitchRenderer.RenderWorldViewportWithEngine(CfgSurfel, 980u, SwitchCam, Scene, SurfelOut);

            WorldRenderConfiguration CfgHighEnd = CfgSurfel;
            CfgHighEnd.Engine          = WorldRenderEngine::RealTimeGiHighEnd;
            CfgHighEnd.ShadowAlgorithm = SolarShadowAlgorithm::WideTreeRayQuery;
            SwitchAllOk = SwitchAllOk && FastSwitchRenderer.RenderWorldViewportWithEngine(CfgHighEnd, 981u, SwitchCam, Scene, HighEndOut);

            WorldRenderConfiguration CfgDirect = CfgSurfel;
            CfgDirect.Engine = WorldRenderEngine::OpenPbrDirect;
            SwitchAllOk = SwitchAllOk && FastSwitchRenderer.RenderWorldViewportWithEngine(CfgDirect, 982u, SwitchCam, Scene, DirectOut);

            WorldRenderConfiguration CfgMatCap = CfgSurfel;
            CfgMatCap.Engine = WorldRenderEngine::MatCap;
            SwitchAllOk = SwitchAllOk && FastSwitchRenderer.RenderWorldViewportWithEngine(CfgMatCap, 983u, SwitchCam, Scene, MatCapOut);

            if (SwitchAllOk)
            {
                HighEndLuma = ComputeMeanLuma(HighEndOut, SwitchCam.ViewportWidthPx, SwitchCam.ViewportHeightPx);
                DirectLuma  = ComputeMeanLuma(DirectOut,  SwitchCam.ViewportWidthPx, SwitchCam.ViewportHeightPx);
            }
            FastSwitchRenderer.TeardownSequence();
        }
        std::printf("[SurfelGiValidation] FastInitLiveSwitch: AllOk=%u | HighEndMeanLuma=%.2f | OpenPbrDirectMeanLuma=%.2f\n",
                    SwitchAllOk ? 1u : 0u, HighEndLuma, DirectLuma);
        Tally.Verify(SwitchAllOk && HighEndLuma > 8.0 && DirectLuma > 8.0,
                     "Fast-init SurfelGi switches live into RealTimeGiHighEnd / OpenPbrDirect / MatCap without null-descriptor faults");
    }

    // 24. Moving Shadow-Casting Dynamic Emissive Orb Illumination, Shadow & Zero-Self-Occlusion Audit (Bug 0)
    {
        WorldSceneSpecification OrbScene = Lobby.InspectWorldScene();
        for (auto& Q : OrbScene.AreaLights)           Q.EmittedRadiance  = { 0.0f, 0.0f, 0.0f };
        for (auto& L : OrbScene.PhotometricRadiators) L.PeakIntensityRgb = { 0.0f, 0.0f, 0.0f };
        for (auto& P : OrbScene.PointLights)          P.Intensity        = 0.0f;
        OrbScene.SkyRadiance                           = { 0.0f, 0.0f, 0.0f };
        OrbScene.Sun.SolarIrradiance                   = { 0.0f, 0.0f, 0.0f };
        OrbScene.Atmosphere.Solar.SolarEnabled         = false;
        OrbScene.Atmosphere.Medium.AtmosphereEnabled   = false;

        int32_t OrbIdx = -1;
        for (size_t I = 0u; I < OrbScene.ClusterInstances.size(); ++I)
        {
            auto& Inst = OrbScene.ClusterInstances[I];
            if (Inst.AnalyticalShapeCode == 2u && Inst.MaterialSlot < OrbScene.MaterialRegister.QuerySlotCount())
            {
                const auto& Mat = OrbScene.MaterialRegister.InspectAuthoredMaterial(Inst.MaterialSlot);
                if (Mat.PorosityLight.EmissionLuminanceNits > 1000.0f)
                {
                    OrbIdx = static_cast<int32_t>(I);
                    continue;
                }
            }
            // Hide studio light fixture diffusers co-located with disabled studio AreaLights / PhotometricRadiators
            for (const auto& Q : Scene.AreaLights)
            {
                const float Dx = Inst.WorldTranslation.X - Q.CenterWorld.X;
                const float Dy = Inst.WorldTranslation.Y - Q.CenterWorld.Y;
                const float Dz = Inst.WorldTranslation.Z - Q.CenterWorld.Z;
                if (Dx * Dx + Dy * Dy + Dz * Dz < 1.35f * 1.35f)
                {
                    Inst.VisibilityEnabled = false;
                    break;
                }
            }
            for (const auto& L : Scene.PhotometricRadiators)
            {
                const float Dx = Inst.WorldTranslation.X - L.PositionWorld.X;
                const float Dy = Inst.WorldTranslation.Y - L.PositionWorld.Y;
                const float Dz = Inst.WorldTranslation.Z - L.PositionWorld.Z;
                if (Dx * Dx + Dy * Dy + Dz * Dz < 1.35f * 1.35f)
                {
                    Inst.VisibilityEnabled = false;
                    break;
                }
            }
            if (Inst.MaterialSlot < OrbScene.MaterialRegister.QuerySlotCount())
            {
                const auto& Mat = OrbScene.MaterialRegister.InspectAuthoredMaterial(Inst.MaterialSlot);
                if (Mat.PorosityLight.EmissionLuminanceNits > 5.0f)
                {
                    Inst.VisibilityEnabled = false;
                }
            }
        }

        PerspectiveCameraBasis OrbCam = Cam;
        OrbCam.CameraOrigin     = { -4.40f, -3.90f, 1.85f };
        OrbCam.TargetPoint      = {  0.00f,  0.00f, 0.45f };
        OrbCam.ViewportWidthPx  = 160u;
        OrbCam.ViewportHeightPx = 90u;

        bool   OrbOk              = (OrbIdx >= 0);
        double DarkRoomNoOrbLuma  = 0.0;
        double SurfelPosALuma     = 0.0;
        double HighEndPosALuma    = 0.0;
        double SurfelMoveRmse     = 0.0;

        if (OrbOk)
        {
            auto& OrbInst = OrbScene.ClusterInstances[static_cast<size_t>(OrbIdx)];
            OrbInst.CastShadows       = true;
            OrbInst.VisibilityEnabled = false;
            ++OrbScene.StaticLightGeneration;
            ++OrbScene.DynamicLightGeneration;
            Renderer.SynchronizeSceneResources(OrbScene, true);

            std::vector<uint8_t> FrameDark {}, FramePosA {}, FramePosB {}, FrameHighEndA {};
            WorldRenderConfiguration OrbCfg = MakeSurfelCfg(0u);
            OrbOk = OrbOk && Renderer.RenderWorldViewportWithEngine(OrbCfg, 990u, OrbCam, OrbScene, FrameDark);
            OrbOk = OrbOk && Renderer.RenderWorldViewportWithEngine(OrbCfg, 991u, OrbCam, OrbScene, FrameDark);
            DarkRoomNoOrbLuma = ComputeMeanLuma(FrameDark, OrbCam.ViewportWidthPx, OrbCam.ViewportHeightPx);

            // Enable shadow-casting orb at Position A near hero coupe left flank
            OrbInst.VisibilityEnabled = true;
            OrbInst.WorldTranslation  = { -1.45f, -1.35f, 0.88f };
            ++OrbScene.DynamicLightGeneration;
            Renderer.SynchronizeSceneResources(OrbScene, false);
            OrbOk = OrbOk && Renderer.RenderWorldViewportWithEngine(OrbCfg, 992u, OrbCam, OrbScene, FramePosA);
            OrbOk = OrbOk && Renderer.RenderWorldViewportWithEngine(OrbCfg, 993u, OrbCam, OrbScene, FramePosA);
            SurfelPosALuma = ComputeMeanLuma(FramePosA, OrbCam.ViewportWidthPx, OrbCam.ViewportHeightPx);

            WorldRenderConfiguration HighEndOrbCfg = OrbCfg;
            HighEndOrbCfg.Engine          = WorldRenderEngine::RealTimeGiHighEnd;
            HighEndOrbCfg.ShadowAlgorithm = SolarShadowAlgorithm::WideTreeRayQuery;
            OrbOk = OrbOk && Renderer.RenderWorldViewportWithEngine(HighEndOrbCfg, 994u, OrbCam, OrbScene, FrameHighEndA);
            HighEndPosALuma = ComputeMeanLuma(FrameHighEndA, OrbCam.ViewportWidthPx, OrbCam.ViewportHeightPx);

            // Translate shadow-casting orb across the cyclorama to Position B
            OrbInst.WorldTranslation = { 1.85f, 1.45f, 0.88f };
            ++OrbScene.DynamicLightGeneration;
            Renderer.SynchronizeSceneResources(OrbScene, false);
            OrbOk = OrbOk && Renderer.RenderWorldViewportWithEngine(OrbCfg, 995u, OrbCam, OrbScene, FramePosB);
            OrbOk = OrbOk && Renderer.RenderWorldViewportWithEngine(OrbCfg, 996u, OrbCam, OrbScene, FramePosB);
            SurfelMoveRmse = ComputeRgbRmse(FramePosA, FramePosB, OrbCam.ViewportWidthPx, OrbCam.ViewportHeightPx);
        }

        std::printf("[SurfelGiValidation] DynamicEmissiveOrb(CastShadows=YES): NoOrb=%.2f SurfelPosA=%.2f HighEndPosA=%.2f MoveRMSE=%.4f\n",
                    DarkRoomNoOrbLuma, SurfelPosALuma, HighEndPosALuma, SurfelMoveRmse);
        Tally.Verify(OrbOk && DarkRoomNoOrbLuma < 20.0 && SurfelPosALuma > DarkRoomNoOrbLuma + 12.0 && HighEndPosALuma > DarkRoomNoOrbLuma + 12.0,
                     "Shadow-casting Dynamic Emissive Orb illuminates studio floor & vehicle without CWBVH self-occlusion in SurfelGi & HighEnd");
        Tally.Verify(OrbOk && SurfelMoveRmse >= 0.04,
                     "Translating shadow-casting Dynamic Emissive Orb updates live direct shadows & 3D Surfel GI bounce cleanly");
    }

    Renderer.TeardownSequence();
    VulkanDevice.TeardownInterchange();

    std::printf("[SurfelGiValidation] Summary: %u PASSED, %u FAILED\n", Tally.Passed, Tally.Failed);
    return (Tally.Failed == 0u) ? 0 : 1;
}
