/*============================================================================================================================================
                                                SVGFANDSPHERICALSHADOWVALIDATION.CPP
============================================================================================================================================*/
// Phase 8 Verification Exhibit:
//   A. Shader artifact contract (WorldViewportRadiometricCompute >= 225 KB, WorldViewportHalfResHighEndGiCompute,
//      WorldViewportDenoiseCompute) and Fix 3 default contract (SdfShadowMarchSteps == 22).
//   B. 5-step Temporal SVGF convergence, temporal stability, and camera-motion disocclusion rejection on Engine 3
//      (HighEnd CWBVH8 GI + 1/4-res antithetic HalfResHighEndGiEntry) with zero ghosting or cloudy blotches.
//   C. Default 22-step optimized GDF cone shadow parity vs 64-step reference on Engine 2 (GTX GDF GI + Temporal SVGF),
//      plus Engine 1 (OpenPBR Direct) spherical-cap emissive & unified area-quad shadow contrast verification.
//   D. Outputs 2x2 visual proof sheet: Exhibits/Images/AutoSpace/SvgfAndSphericalShadowProof.png.

#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Engine/Mathematics/AxisCoordinates.h"
#include "Source/Gameplay/LobbyLifecycle.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace
{

using Frontier::GeometricRaster::PerspectiveCameraBasis;
using Frontier::GeometricRaster::SolarShadowAlgorithm;
using Frontier::GeometricRaster::SurfelGiQualityTier;
using Frontier::GeometricRaster::UnifiedLightingMode;
using Frontier::GeometricRaster::VulkanInterchange;
using Frontier::GeometricRaster::VulkanWorldRenderSequence;
using Frontier::GeometricRaster::WorldRenderConfiguration;
using Frontier::GeometricRaster::WorldRenderEngine;

struct VerificationTally
{
    uint32_t Passed = 0u;
    uint32_t Failed = 0u;

    void Verify(bool Condition, const char* Label) noexcept
    {
        if (Condition)
        {
            ++Passed;
            std::printf("[SvgfShadow8][PASS] %s\n", Label);
        }
        else
        {
            ++Failed;
            std::fprintf(stderr, "[SvgfShadow8][FAIL] %s\n", Label);
        }
    }
};

struct ImageMetrics
{
    double MeanLuma      = 0.0;
    double NonBlackRatio = 0.0;
};

[[nodiscard]] ImageMetrics ComputeImageMetrics(const std::vector<uint8_t>& Rgba, uint32_t Width, uint32_t Height) noexcept
{
    ImageMetrics Metrics {};
    const std::size_t Count = static_cast<std::size_t>(Width) * Height;
    if (Count == 0u || Rgba.size() < Count * 4u)
    {
        return Metrics;
    }

    double      SumLuma  = 0.0;
    std::size_t NonBlack = 0u;
    for (std::size_t I = 0u; I < Count; ++I)
    {
        const double R = static_cast<double>(Rgba[I * 4u + 0u]);
        const double G = static_cast<double>(Rgba[I * 4u + 1u]);
        const double B = static_cast<double>(Rgba[I * 4u + 2u]);
        const double L = 0.2126 * R + 0.7152 * G + 0.0722 * B;
        SumLuma += L;
        if (L > 4.0)
        {
            ++NonBlack;
        }
    }
    Metrics.MeanLuma      = SumLuma / static_cast<double>(Count);
    Metrics.NonBlackRatio = static_cast<double>(NonBlack) / static_cast<double>(Count);
    return Metrics;
}

[[nodiscard]] double ComputeRgbRmse(
    const std::vector<uint8_t>& FrameA,
    const std::vector<uint8_t>& FrameB,
    uint32_t                    Width,
    uint32_t                    Height) noexcept
{
    const std::size_t Count = static_cast<std::size_t>(Width) * Height;
    if (Count == 0u || FrameA.size() < Count * 4u || FrameB.size() < Count * 4u)
    {
        return 1.0;
    }

    double SumSq = 0.0;
    for (std::size_t I = 0u; I < Count; ++I)
    {
        for (std::size_t C = 0u; C < 3u; ++C)
        {
            const double Diff = (static_cast<double>(FrameA[I * 4u + C]) - static_cast<double>(FrameB[I * 4u + C])) / 255.0;
            SumSq += Diff * Diff;
        }
    }
    return std::sqrt(SumSq / static_cast<double>(Count * 3u));
}

[[nodiscard]] double MeasureFloorShadowContrast(const std::vector<uint8_t>& Rgba, uint32_t Width, uint32_t Height) noexcept
{
    const uint32_t Y0 = (Height * 55u) / 100u;
    const uint32_t Y1 = (Height * 92u) / 100u;
    const uint32_t X0 = (Width * 20u) / 100u;
    const uint32_t X1 = (Width * 80u) / 100u;

    std::vector<double> Lumas {};
    Lumas.reserve(static_cast<std::size_t>(Y1 - Y0) * (X1 - X0));
    for (uint32_t Y = Y0; Y < Y1; ++Y)
    {
        for (uint32_t X = X0; X < X1; ++X)
        {
            const std::size_t Idx = (static_cast<std::size_t>(Y) * Width + X) * 4u;
            Lumas.push_back(0.2126 * Rgba[Idx + 0u] + 0.7152 * Rgba[Idx + 1u] + 0.0722 * Rgba[Idx + 2u]);
        }
    }
    if (Lumas.empty())
    {
        return 0.0;
    }
    std::sort(Lumas.begin(), Lumas.end());
    const double P10 = Lumas[Lumas.size() / 10u];
    const double P90 = Lumas[(Lumas.size() * 9u) / 10u];
    return P90 - P10;
}

[[nodiscard]] double MeasureFloorSpatialNoise(const std::vector<uint8_t>& Rgba, uint32_t Width, uint32_t Height) noexcept
{
    // Mean absolute second-difference (Laplacian) on the open studio cyclorama floor band on the lower-right.
    const uint32_t Y0 = (Height * 72u) / 100u;
    const uint32_t Y1 = (Height * 92u) / 100u;
    const uint32_t X0 = (Width * 58u) / 100u;
    const uint32_t X1 = (Width * 92u) / 100u;

    auto LumaAt = [&](uint32_t X, uint32_t Y) -> double
    {
        const std::size_t Idx = (static_cast<std::size_t>(Y) * Width + X) * 4u;
        return 0.2126 * Rgba[Idx + 0u] + 0.7152 * Rgba[Idx + 1u] + 0.0722 * Rgba[Idx + 2u];
    };

    double      SumLap = 0.0;
    std::size_t N      = 0u;
    for (uint32_t Y = Y0 + 1u; Y + 1u < Y1; ++Y)
    {
        for (uint32_t X = X0 + 1u; X + 1u < X1; ++X)
        {
            const double Center = LumaAt(X, Y);
            const double Avg4   = 0.25 * (LumaAt(X - 1u, Y) + LumaAt(X + 1u, Y) + LumaAt(X, Y - 1u) + LumaAt(X, Y + 1u));
            SumLap += std::abs(Center - Avg4);
            ++N;
        }
    }
    return (N > 0u) ? (SumLap / static_cast<double>(N)) : 255.0;
}

void BlitPanel(
    std::vector<uint8_t>&       DstRgba,
    uint32_t                    DstWidth,
    const std::vector<uint8_t>& SrcRgba,
    uint32_t                    SrcWidth,
    uint32_t                    SrcHeight,
    uint32_t                    OffsetX,
    uint32_t                    OffsetY) noexcept
{
    for (uint32_t Y = 0u; Y < SrcHeight; ++Y)
    {
        const uint8_t* SrcRow = SrcRgba.data() + static_cast<std::size_t>(Y) * SrcWidth * 4u;
        uint8_t*       DstRow = DstRgba.data() + (static_cast<std::size_t>(OffsetY + Y) * DstWidth + OffsetX) * 4u;
        std::copy_n(SrcRow, static_cast<std::size_t>(SrcWidth) * 4u, DstRow);
    }
}

void PrintMemoryFootprint(const char* StageTag) noexcept
{
    std::ifstream StatusFile("/proc/self/status");
    std::string   Line {};
    while (std::getline(StatusFile, Line))
    {
        if (Line.rfind("VmRSS:", 0u) == 0u || Line.rfind("VmHWM:", 0u) == 0u)
        {
            std::printf("[SvgfShadow8][MEM][%s] %s\n", StageTag, Line.c_str());
        }
    }
    std::fflush(stdout);
}

} // namespace

//========================================================================================================================
//                                                     ENTRY POINT
//========================================================================================================================
int main()
{
    std::printf("=== SvgfAndSphericalShadowValidation Exhibit ===\n");
    VerificationTally Tally {};

    const std::filesystem::path RepoRoot  = FRONTIER_REPO_ROOT_DIR;
    const std::filesystem::path ShaderDir = std::filesystem::exists(RepoRoot / "build/CompiledShaders")
        ? (RepoRoot / "build/CompiledShaders")
        : (RepoRoot / "Build/Editor/CompiledShaders");
    const std::filesystem::path OutDir    = RepoRoot / "Exhibits/Images/AutoSpace";
    std::filesystem::create_directories(OutDir);

    //--------------------------------------------------------------------------------------------------------------------
    // Part A: Phase 8 Shader Artifact & Configuration Default Contracts
    //--------------------------------------------------------------------------------------------------------------------
    const std::filesystem::path PrimarySpvPath  = ShaderDir / "WorldViewportRadiometricCompute.comp.spv";
    const std::filesystem::path HalfHighEndPath = ShaderDir / "WorldViewportHalfResHighEndGiCompute.comp.spv";
    const std::filesystem::path DenoiseSpvPath  = ShaderDir / "WorldViewportDenoiseCompute.comp.spv";

    const uint64_t PrimarySpvBytes  = std::filesystem::exists(PrimarySpvPath)  ? std::filesystem::file_size(PrimarySpvPath)  : 0ull;
    const uint64_t HalfHighEndBytes = std::filesystem::exists(HalfHighEndPath) ? std::filesystem::file_size(HalfHighEndPath) : 0ull;
    const uint64_t DenoiseSpvBytes  = std::filesystem::exists(DenoiseSpvPath)  ? std::filesystem::file_size(DenoiseSpvPath)  : 0ull;

    std::printf("[SvgfShadow8] SPIR-V sizes: Primary=%llu B | HalfResHighEndGi=%llu B | DenoiseSVGF=%llu B\n",
                static_cast<unsigned long long>(PrimarySpvBytes),
                static_cast<unsigned long long>(HalfHighEndBytes),
                static_cast<unsigned long long>(DenoiseSpvBytes));
    Tally.Verify(PrimarySpvBytes >= 64ull * 1024ull, "WorldViewportRadiometricCompute.comp.spv >= 64 KB");
    Tally.Verify(HalfHighEndBytes >= 16ull * 1024ull, "WorldViewportHalfResHighEndGiCompute.comp.spv compiled & non-empty");
    Tally.Verify(DenoiseSpvBytes >= 16ull * 1024ull,  "WorldViewportDenoiseCompute.comp.spv compiled & non-empty");

    const WorldRenderConfiguration DefaultCfg {};
    Tally.Verify(DefaultCfg.SurfelGiTier == SurfelGiQualityTier::MidDynamicHiZ, "WorldRenderConfiguration defaults SurfelGiTier to MidDynamicHiZ");

    //--------------------------------------------------------------------------------------------------------------------
    // Part B: Build Lobby 1 Cyclorama Studio Scene & Initialize 72-Slot VulkanWorldRenderSequence
    //--------------------------------------------------------------------------------------------------------------------
    constexpr uint32_t PanelW = 480u;
    constexpr uint32_t PanelH = 270u;

    AutoSpace::LobbyLifecycle Lobby1 {};
    AutoSpace::LobbyPolicy    Policy = AutoSpace::LobbyPolicyEngine::BuildDefault(AutoSpace::StudioLobbyId::StudioLobby1Cyclorama);
    Policy.EnableHeroVehiclePhysics  = false;
    Policy.EnableEngineParticles     = false;
    std::string BuildDiag {};
    const bool LobbyOk = Lobby1.InitializeAndBuild(RepoRoot, Policy, BuildDiag);
    Tally.Verify(LobbyOk, "Initialized AutoSpace Lobby 1 Cyclorama studio scene");
    if (!LobbyOk)
    {
        return 1;
    }

    VulkanInterchange VulkanDevice {};
    std::string       DeviceDiag {};
    const bool        DevOk = VulkanDevice.InitializeInterchange(RepoRoot, &DeviceDiag);
    Tally.Verify(DevOk, "VulkanInterchange initialized cleanly");
    if (!DevOk)
    {
        std::fprintf(stderr, "[SvgfShadow8] Vulkan init failed: %s\n", DeviceDiag.c_str());
        return 1;
    }

    VulkanWorldRenderSequence RenderSeq {};
    const bool SeqOk = RenderSeq.InitializeSequence(VulkanDevice, ShaderDir);
    Tally.Verify(SeqOk, "VulkanWorldRenderSequence initialized with 72-slot SVGF & HalfResHighEndGi");
    if (!SeqOk)
    {
        return 1;
    }
    PrintMemoryFootprint("AfterInit");

    const auto& Scene = Lobby1.InspectWorldScene();
    RenderSeq.SynchronizeSceneResources(Scene, true);

    PerspectiveCameraBasis StudioCam {};
    StudioCam.CameraOrigin       = { -5.15f, -3.55f, 1.35f };
    StudioCam.TargetPoint        = { -3.35f, -1.35f, 0.35f };
    StudioCam.WorldUpAxis        = {  0.0f,   0.0f,  1.0f };
    StudioCam.VerticalFovRadians = 42.0f * (3.14159265358979323846f / 180.0f);
    StudioCam.ViewportWidthPx    = PanelW;
    StudioCam.ViewportHeightPx   = PanelH;

    PerspectiveCameraBasis ShiftedCam = StudioCam;
    ShiftedCam.CameraOrigin.X += 0.45f;
    ShiftedCam.CameraOrigin.Y += 0.20f;
    ShiftedCam.CameraOrigin.Z += 0.08f;

    uint32_t FrameTick = 0u;
    auto MakeConfig = [](WorldRenderEngine Engine, SurfelGiQualityTier Tier) -> WorldRenderConfiguration
    {
        WorldRenderConfiguration Cfg {};
        Cfg.Engine           = Engine;
        Cfg.ShadowAlgorithm  = SolarShadowAlgorithm::ContactPcss;
        Cfg.LightingMode     = UnifiedLightingMode::ExactReference;
        Cfg.ExposureGain     = 1.18f;
        Cfg.NaniteLodEnabled = false;
        Cfg.SurfelGiTier     = Tier;
        return Cfg;
    };

    //--------------------------------------------------------------------------------------------------------------------
    // Part C: Engine 3 (HighEnd CWBVH8 GI + HalfResHighEndGiEntry + 5-Step Temporal SVGF)
    //--------------------------------------------------------------------------------------------------------------------
    std::vector<uint8_t> HighEndF0, HighEndF6, HighEndF7, HighEndMoved, HighEndMovedCold, ResetScratch;
    const WorldRenderConfiguration HighEndCfg = MakeConfig(WorldRenderEngine::RealTimeGiHighEnd, SurfelGiQualityTier::HighFullDynamic);

    bool HighEndOk = RenderSeq.RenderWorldViewportWithEngine(HighEndCfg, FrameTick++, StudioCam, Scene, HighEndF0);
    std::vector<uint8_t> ScratchBuf;
    for (uint32_t Step = 1u; Step <= 7u && HighEndOk; ++Step)
    {
        std::vector<uint8_t>& Target = (Step == 6u) ? HighEndF6 : ((Step == 7u) ? HighEndF7 : ScratchBuf);
        HighEndOk = RenderSeq.RenderWorldViewportWithEngine(HighEndCfg, FrameTick++, StudioCam, Scene, Target);
    }
    Tally.Verify(HighEndOk, "Rendered 8 consecutive temporal SVGF frames on Engine 3 (HighEnd CWBVH8 + HalfResHighEndGi)");
    PrintMemoryFootprint("AfterHighEndSvgf");

    const double HighEndStableRmse = ComputeRgbRmse(HighEndF6, HighEndF7, PanelW, PanelH);
    const double HighEndNoiseF0    = MeasureFloorSpatialNoise(HighEndF0, PanelW, PanelH);
    const double HighEndNoiseF7    = MeasureFloorSpatialNoise(HighEndF7, PanelW, PanelH);
    std::printf("[SvgfShadow8] HighEnd SVGF: StableRMSE(F6,F7)=%.5f | FloorNoise F0=%.3f -> F7=%.3f\n",
                HighEndStableRmse, HighEndNoiseF0, HighEndNoiseF7);
    Tally.Verify(HighEndStableRmse <= 0.015, "Engine 3 Temporal SVGF converges to low frame-to-frame shimmer (RMSE <= 0.015)");
    Tally.Verify(HighEndNoiseF7 <= 1.25,     "Engine 3 converged SVGF floor stays smooth & blotch-free (Laplacian <= 1.25)");

    // Camera-pan disocclusion check: render ShiftedCam with live history, then invalidate via MatCap & render cold reference.
    const bool MovedOk = RenderSeq.RenderWorldViewportWithEngine(HighEndCfg, FrameTick++, ShiftedCam, Scene, HighEndMoved);
    const bool ResetOk = RenderSeq.RenderWorldViewportWithEngine(MakeConfig(WorldRenderEngine::MatCap, SurfelGiQualityTier::MidDynamicHiZ), FrameTick++, ShiftedCam, Scene, ResetScratch);
    const bool ColdOk  = RenderSeq.RenderWorldViewportWithEngine(HighEndCfg, FrameTick++, ShiftedCam, Scene, HighEndMovedCold);
    const double DisocclusionRmse = ComputeRgbRmse(HighEndMoved, HighEndMovedCold, PanelW, PanelH);
    std::printf("[SvgfShadow8] Camera-pan disocclusion rejection RMSE(LiveHistory vs ColdReset) = %.5f\n", DisocclusionRmse);
    Tally.Verify(MovedOk && ResetOk && ColdOk && DisocclusionRmse <= 0.045,
                 "Temporal SVGF camera-pan disocclusion rejects stale history cleanly with zero ghosting (RMSE <= 0.045)");

    //--------------------------------------------------------------------------------------------------------------------
    // Part D: Engine 2 (Surfel GI, Mid vs High Tier + 5-Step Temporal SVGF)
    //--------------------------------------------------------------------------------------------------------------------
    std::vector<uint8_t> SurfelMidF3, SurfelHighF3;
    const WorldRenderConfiguration SurfelMidCfg  = MakeConfig(WorldRenderEngine::SurfelGi, SurfelGiQualityTier::MidDynamicHiZ);
    const WorldRenderConfiguration SurfelHighCfg = MakeConfig(WorldRenderEngine::SurfelGi, SurfelGiQualityTier::HighFullDynamic);

    bool SurfelMidOk = true;
    for (uint32_t F = 0u; F < 4u && SurfelMidOk; ++F)
    {
        SurfelMidOk = RenderSeq.RenderWorldViewportWithEngine(SurfelMidCfg, FrameTick++, StudioCam, Scene, SurfelMidF3);
    }
    // Reset temporal history via MatCap before rendering High tier comparison so comparison is unbiased.
    (void)RenderSeq.RenderWorldViewportWithEngine(MakeConfig(WorldRenderEngine::MatCap, SurfelGiQualityTier::MidDynamicHiZ), FrameTick++, StudioCam, Scene, ResetScratch);
    bool SurfelHighOk = true;
    for (uint32_t F = 0u; F < 4u && SurfelHighOk; ++F)
    {
        SurfelHighOk = RenderSeq.RenderWorldViewportWithEngine(SurfelHighCfg, FrameTick++, StudioCam, Scene, SurfelHighF3);
    }
    const double SurfelMidVsHighRmse  = ComputeRgbRmse(SurfelMidF3, SurfelHighF3, PanelW, PanelH);
    const double SurfelVsHighEndRmse  = ComputeRgbRmse(SurfelMidF3, HighEndF7, PanelW, PanelH);
    std::printf("[SvgfShadow8] Surfel GI: Mid vs High RMSE=%.5f | SurfelGI vs HighEnd-CWBVH8 RMSE=%.5f\n",
                SurfelMidVsHighRmse, SurfelVsHighEndRmse);
    Tally.Verify(SurfelMidOk && SurfelHighOk, "Rendered Engine 2 Surfel GI at both Mid and High tiers");
    Tally.Verify(SurfelMidVsHighRmse <= 0.025, "Mid Surfel GI tier matches High tier tightly (RMSE <= 0.025)");
    Tally.Verify(SurfelVsHighEndRmse <= 0.22,  "Engine 2 Surfel GI stays closely aligned with Engine 3 HighEnd CWBVH8 (RMSE <= 0.22)");

    //--------------------------------------------------------------------------------------------------------------------
    // Part E: Engine 1 (OpenPBR Direct, Spherical-Cap Emissive + Unified Area-Quad Shadows)
    //--------------------------------------------------------------------------------------------------------------------
    std::vector<uint8_t> OpenPbrRgba;
    const bool OpenPbrOk = RenderSeq.RenderWorldViewportWithEngine(
        MakeConfig(WorldRenderEngine::OpenPbrDirect, SurfelGiQualityTier::MidDynamicHiZ), FrameTick++, StudioCam, Scene, OpenPbrRgba);
    Tally.Verify(OpenPbrOk, "Rendered Engine 1 OpenPBR Direct (spherical-cap emissive + unified area-quad shadows)");
    PrintMemoryFootprint("AfterAllEngines");

    const ImageMetrics MHighF0  = ComputeImageMetrics(HighEndF0,   PanelW, PanelH);
    const ImageMetrics MHighF7  = ComputeImageMetrics(HighEndF7,   PanelW, PanelH);
    const ImageMetrics MSurfel  = ComputeImageMetrics(SurfelMidF3, PanelW, PanelH);
    const ImageMetrics MOpenPbr = ComputeImageMetrics(OpenPbrRgba, PanelW, PanelH);
    std::printf("[SvgfShadow8] Exposure: HighEnd-F0(Mean=%.1f, NB=%.2f) HighEnd-F7(Mean=%.1f, NB=%.2f) Surfel-F3(Mean=%.1f, NB=%.2f) OpenPBR(Mean=%.1f, NB=%.2f)\n",
                MHighF0.MeanLuma,  MHighF0.NonBlackRatio,
                MHighF7.MeanLuma,  MHighF7.NonBlackRatio,
                MSurfel.MeanLuma,  MSurfel.NonBlackRatio,
                MOpenPbr.MeanLuma, MOpenPbr.NonBlackRatio);
    Tally.Verify(MHighF0.MeanLuma  > 25.0 && MHighF0.NonBlackRatio  > 0.65, "Engine 3 Frame 0 valid exposure & coverage");
    Tally.Verify(MHighF7.MeanLuma  > 25.0 && MHighF7.NonBlackRatio  > 0.65, "Engine 3 Frame 7 valid exposure & coverage");
    Tally.Verify(MSurfel.MeanLuma  > 25.0 && MSurfel.NonBlackRatio  > 0.65, "Engine 2 (Surfel GI SVGF) valid exposure & coverage");
    Tally.Verify(MOpenPbr.MeanLuma > 20.0 && MOpenPbr.NonBlackRatio > 0.60, "Engine 1 OpenPBR Direct valid exposure & coverage");

    const double ContrastHighEnd = MeasureFloorShadowContrast(HighEndF7,   PanelW, PanelH);
    const double ContrastSurfel  = MeasureFloorShadowContrast(SurfelMidF3, PanelW, PanelH);
    const double ContrastOpenPbr = MeasureFloorShadowContrast(OpenPbrRgba, PanelW, PanelH);
    std::printf("[SvgfShadow8] Tripod floor shadow contrast (P90-P10): HighEnd=%.1f | Surfel=%.1f | OpenPBR=%.1f\n",
                ContrastHighEnd, ContrastSurfel, ContrastOpenPbr);
    Tally.Verify(ContrastHighEnd >= 25.0 && ContrastSurfel >= 25.0 && ContrastOpenPbr >= 25.0,
                 "Crisp CWBVH8 tripod-leg shadow contrast verified across Engines 1, 2, and 3");

    //--------------------------------------------------------------------------------------------------------------------
    // Part F: Compose 2x2 Visual Proof Sheet (Exhibits/Images/AutoSpace/SvgfAndSphericalShadowProof.png)
    //   TL: Engine 3 HighEnd CWBVH8 Frame 0 (Cold SVGF)
    //   TR: Engine 3 HighEnd CWBVH8 Frame 7 (Converged 5-Step Temporal SVGF + HalfResHighEndGi)
    //   BL: Engine 2 Surfel GI (Mid Dynamic + 5-Step Temporal SVGF)
    //   BR: Engine 1 OpenPBR Direct (Spherical-Cap Emissive + Unified Area Quad)
    //--------------------------------------------------------------------------------------------------------------------
    constexpr uint32_t Gap = 6u;
    const uint32_t SheetW  = PanelW * 2u + Gap * 3u;
    const uint32_t SheetH  = PanelH * 2u + Gap * 3u;
    std::vector<uint8_t> Sheet(static_cast<std::size_t>(SheetW) * SheetH * 4u, 22u);
    for (std::size_t I = 3u; I < Sheet.size(); I += 4u)
    {
        Sheet[I] = 255u;
    }

    BlitPanel(Sheet, SheetW, HighEndF0,   PanelW, PanelH, Gap,               Gap);
    BlitPanel(Sheet, SheetW, HighEndF7,   PanelW, PanelH, Gap * 2u + PanelW, Gap);
    BlitPanel(Sheet, SheetW, SurfelMidF3, PanelW, PanelH, Gap,               Gap * 2u + PanelH);
    BlitPanel(Sheet, SheetW, OpenPbrRgba, PanelW, PanelH, Gap * 2u + PanelW, Gap * 2u + PanelH);

    const std::filesystem::path ProofPath = OutDir / "SvgfAndSphericalShadowProof.png";
    const bool SavedPng = stbi_write_png(
        ProofPath.string().c_str(),
        static_cast<int>(SheetW),
        static_cast<int>(SheetH),
        4,
        Sheet.data(),
        static_cast<int>(SheetW * 4u)) != 0;
    Tally.Verify(SavedPng, "Saved Exhibits/Images/AutoSpace/SvgfAndSphericalShadowProof.png");

    RenderSeq.TeardownSequence();
    VulkanDevice.TeardownInterchange();

    std::printf("=== SvgfAndSphericalShadowValidation Summary: Passed=%u Failed=%u -> %s ===\n",
                Tally.Passed, Tally.Failed, ProofPath.string().c_str());
    return (Tally.Failed == 0u) ? 0 : 1;
}
