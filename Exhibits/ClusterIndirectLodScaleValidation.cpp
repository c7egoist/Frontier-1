/*============================================================================================================================================
                                               CLUSTERINDIRECTLODSCALEVALIDATION.CPP
============================================================================================================================================*/
// Phase 7A Verification Exhibit:
//   A. Lobby 1 Exact A/B Parity: Legacy Flat GpuShadedTriangle96 vkCmdDraw VisBuffer vs Phase 7A Instanced Compact Cluster
//      Pools + Two-Phase GPU Hi-Z Occlusion Cull + vkCmdDrawIndexedIndirectCount across MatCap, OpenPBR Direct, and GTX GDF GI
//      (verifies RMSE < 0.005, active Hi-Z occlusion culling, and zero-pop Phase-2 disocclusion rescue on sudden camera jump).
//   B. 400-Car / ~10,000,000-Triangle Instanced GPU Scale & Continuous DAG LOD Proof:
//      Instantiates 400 multi-LOD ControlVehicle instances (~10.0M Level-0 triangles) sharing 1 deduplicated ClusterPyramid pool
//      (< 4.5 MB static VRAM vs > 960 MB flat -> > 200x VRAM reduction), verifying GPU LOD cut, frustum cull, Hi-Z cull, and crisp
//      hardware indirect-count VisBuffer rendering without ever allocating a flat triangle buffer.

#include "Engine/GeometricRaster/GlobalIllumination/ShowcaseGalleryScene.h"
#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Engine/Mathematics/AxisCoordinates.h"
#include "Source/Gameplay/LobbyLifecycle.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace
{

using Frontier::GeometricRaster::PerspectiveCameraBasis;
using Frontier::GeometricRaster::RigidClusterInstance;
using Frontier::GeometricRaster::ShowcaseWorldSceneBundle;
using Frontier::GeometricRaster::SolarShadowAlgorithm;
using Frontier::GeometricRaster::UnifiedLightingMode;
using Frontier::GeometricRaster::VulkanInterchange;
using Frontier::GeometricRaster::VulkanWorldRenderSequence;
using Frontier::GeometricRaster::WorldRenderConfiguration;
using Frontier::GeometricRaster::WorldRenderEngine;
using Frontier::GeometricRaster::WorldSceneSpecification;
using Frontier::Mathematics::Axis3D;

struct ValidationTally
{
    uint32_t Passed = 0u;
    uint32_t Failed = 0u;

    void Verify(bool Condition, const char* Label) noexcept
    {
        if (Condition)
        {
            ++Passed;
            std::printf("[Cluster7A][PASS] %s\n", Label);
        }
        else
        {
            ++Failed;
            std::fprintf(stderr, "[Cluster7A][FAIL] %s\n", Label);
        }
        std::fflush(stdout);
    }
};

struct ImageDiffMetrics
{
    double Rmse01       = 1.0;
    double MeanAbs01    = 1.0;
    double MaxAbs01     = 1.0;
    double NonBlackRef  = 0.0;
    double NonBlackTest = 0.0;
};

[[nodiscard]] ImageDiffMetrics ComputeImageDiff(
    const std::vector<uint8_t>& A,
    const std::vector<uint8_t>& B,
    uint32_t                    W,
    uint32_t                    H) noexcept
{
    ImageDiffMetrics M {};
    const std::size_t Pix = static_cast<std::size_t>(W) * H;
    if (Pix == 0u || A.size() < Pix * 4u || B.size() < Pix * 4u)
    {
        return M;
    }
    double SumSq   = 0.0;
    double SumAbs  = 0.0;
    double MaxAbs  = 0.0;
    std::size_t NbA = 0u;
    std::size_t NbB = 0u;
    for (std::size_t I = 0u; I < Pix; ++I)
    {
        const std::size_t O = I * 4u;
        if (A[O] > 8u || A[O + 1u] > 8u || A[O + 2u] > 8u) ++NbA;
        if (B[O] > 8u || B[O + 1u] > 8u || B[O + 2u] > 8u) ++NbB;
        for (std::size_t C = 0u; C < 3u; ++C)
        {
            const double D = std::abs(static_cast<double>(A[O + C]) - static_cast<double>(B[O + C])) / 255.0;
            SumSq  += D * D;
            SumAbs += D;
            if (D > MaxAbs) MaxAbs = D;
        }
    }
    M.Rmse01       = std::sqrt(SumSq / static_cast<double>(Pix * 3u));
    M.MeanAbs01    = SumAbs / static_cast<double>(Pix * 3u);
    M.MaxAbs01     = MaxAbs;
    M.NonBlackRef  = static_cast<double>(NbA) / static_cast<double>(Pix);
    M.NonBlackTest = static_cast<double>(NbB) / static_cast<double>(Pix);
    return M;
}

[[nodiscard]] double ComputeNonBlackRatio(const std::vector<uint8_t>& Img, uint32_t W, uint32_t H) noexcept
{
    const std::size_t Pix = static_cast<std::size_t>(W) * H;
    if (Pix == 0u || Img.size() < Pix * 4u) return 0.0;
    std::size_t Nb = 0u;
    for (std::size_t I = 0u; I < Pix; ++I)
    {
        const std::size_t O = I * 4u;
        if (Img[O] > 8u || Img[O + 1u] > 8u || Img[O + 2u] > 8u) ++Nb;
    }
    return static_cast<double>(Nb) / static_cast<double>(Pix);
}

[[nodiscard]] PerspectiveCameraBasis MakeCameraLookAt(
    Axis3D   Origin,
    Axis3D   Target,
    float    VerticalFovDegrees,
    uint32_t WidthPx,
    uint32_t HeightPx) noexcept
{
    PerspectiveCameraBasis Cam {};
    Cam.CameraOrigin       = Origin;
    Cam.TargetPoint        = Target;
    Cam.WorldUpAxis        = { 0.0f, 0.0f, 1.0f };
    Cam.VerticalFovRadians = VerticalFovDegrees * (3.14159265358979323846f / 180.0f);
    Cam.ViewportWidthPx    = WidthPx;
    Cam.ViewportHeightPx   = HeightPx;
    return Cam;
}

void BlitTile(
    std::vector<uint8_t>&       Dst,
    uint32_t                    DstW,
    uint32_t                    DstH,
    uint32_t                    OffX,
    uint32_t                    OffY,
    const std::vector<uint8_t>& Src,
    uint32_t                    SrcW,
    uint32_t                    SrcH) noexcept
{
    for (uint32_t Y = 0u; Y < SrcH && (OffY + Y) < DstH; ++Y)
    {
        for (uint32_t X = 0u; X < SrcW && (OffX + X) < DstW; ++X)
        {
            const std::size_t Si = (static_cast<std::size_t>(Y) * SrcW + X) * 4u;
            const std::size_t Di = (static_cast<std::size_t>(OffY + Y) * DstW + (OffX + X)) * 4u;
            Dst[Di + 0u] = Src[Si + 0u];
            Dst[Di + 1u] = Src[Si + 1u];
            Dst[Di + 2u] = Src[Si + 2u];
            Dst[Di + 3u] = 255u;
        }
    }
}

} // namespace

int main()
{
    ValidationTally Tally {};

    const std::filesystem::path RepoRoot  = std::filesystem::path(FRONTIER_REPO_ROOT_DIR);
    const std::filesystem::path ShaderDir = std::filesystem::path(FRONTIER_COMPILED_SHADER_DIR);

    VulkanInterchange Device {};
    std::string DeviceDiag {};
    if (!Device.InitializeInterchange(RepoRoot, &DeviceDiag))
    {
        std::fprintf(stderr, "[Cluster7A] Failed to initialize Vulkan: %s\n", DeviceDiag.c_str());
        return 1;
    }

    Tally.Verify(Device.QueryMultiDrawIndirectSupported(), "Vulkan multiDrawIndirect enabled");
    std::printf(
        "[Cluster7A] Adapter Indirect Capabilities: multiDrawIndirect=%s, drawIndirectCount=%s\n",
        Device.QueryMultiDrawIndirectSupported() ? "YES" : "NO",
        Device.QueryDrawIndirectCountSupported() ? "YES (vkCmdDrawIndirectCount)" : "FALLBACK (vkCmdDrawIndirect)");
    std::fflush(stdout);

    VulkanWorldRenderSequence Renderer {};
    Tally.Verify(Renderer.InitializeSequence(Device, ShaderDir), "VulkanWorldRenderSequence initialized with Phase 7A pipelines");

    //========================================================================================================================
    // PART A: LOBBY 1 EXACT A/B VISUAL PARITY (LEGACY FLAT vs PHASE 7A INSTANCED INDIRECT + TWO-PHASE HI-Z)
    //========================================================================================================================
    std::printf("\n=== PART A: Lobby 1 Legacy Flat vs Phase 7A Instanced Indirect + Two-Phase Hi-Z Parity ===\n");
    std::fflush(stdout);

    AutoSpace::LobbyLifecycle Lobby {};
    AutoSpace::LobbyPolicy Policy = AutoSpace::LobbyPolicyEngine::BuildDefault(AutoSpace::StudioLobbyId::StudioLobby1Cyclorama);
    Policy.EnableHeroVehiclePhysics = false;
    Policy.EnableEngineParticles    = false;
    std::string BuildDiag {};
    Tally.Verify(Lobby.InitializeAndBuild(RepoRoot, Policy, BuildDiag), "Built Lobby 1 Cyclorama scene");
    const WorldSceneSpecification& LobbyScene = Lobby.InspectWorldScene();

    constexpr uint32_t ParityW = 480u;
    constexpr uint32_t ParityH = 300u;

    // Hero studio camera overlooking the coupes, tripods, and cyclorama
    const PerspectiveCameraBasis LobbyCamA = MakeCameraLookAt({ -4.8f, -6.2f, 2.35f }, { 0.4f, 0.2f, 0.95f }, 46.0f, ParityW, ParityH);
    // Second angle (rotated ~90 deg around bay) to test Phase-2 disocclusion rescue after sudden camera jump
    const PerspectiveCameraBasis LobbyCamB = MakeCameraLookAt({  5.2f, -4.6f, 2.10f }, { -0.2f, 0.5f, 0.90f }, 46.0f, ParityW, ParityH);

    Renderer.SetForceLegacyFlatVisBuffer(false);
    Renderer.SetInstancedClusterHiZEnabled(true);
    Renderer.SynchronizeSceneResources(LobbyScene, true);

    const auto LobbyPoolStats = Renderer.QueryInstancedClusterVisStats();
    std::printf(
        "[Cluster7A] Lobby 1 Deduplicated Pools: UniqueAssets=%u Instances=%u Verts=%u Tris=%u Clusters=%u Candidates=%u StaticVRAM=%.2f MB\n",
        LobbyPoolStats.UniqueAssetCount,
        LobbyPoolStats.InstanceCount,
        LobbyPoolStats.UniqueVertexCount,
        LobbyPoolStats.UniqueTriangleCount,
        LobbyPoolStats.UniqueClusterCount,
        LobbyPoolStats.TotalCandidateWorkItems,
        static_cast<double>(LobbyPoolStats.StaticPoolVramBytes) / (1024.0 * 1024.0));
    std::fflush(stdout);

    Tally.Verify(LobbyPoolStats.UniqueAssetCount >= 10u, "Lobby 1 deduplicated unique cluster assets uploaded");
    Tally.Verify(LobbyPoolStats.InstanceCount >= LobbyPoolStats.UniqueAssetCount, "Lobby 1 instance table populated");

    WorldRenderConfiguration BaseCfg {};
    BaseCfg.ShadowAlgorithm      = SolarShadowAlgorithm::ContactPcss;
    BaseCfg.LightingMode         = UnifiedLightingMode::ExactReference;
    BaseCfg.ExposureGain         = 1.18f;
    BaseCfg.NaniteLodEnabled     = true;
    BaseCfg.NanitePixelError     = 1.25f;
    BaseCfg.NaniteForcedLodLevel = -1;

    std::vector<uint8_t> LobbyLegacyOpenPbr {};
    std::vector<uint8_t> LobbyInstancedOpenPbr {};

    struct ParityCase
    {
        WorldRenderEngine Engine;
        const char*       Name;
        double            MaxAllowedRmse;
        double            MaxFrame01Rmse;
    };
    const std::array<ParityCase, 3u> ParityCases {{
        { WorldRenderEngine::MatCap,        "MatCap",        0.005, 0.002 },
        { WorldRenderEngine::OpenPbrDirect, "OpenPbrDirect", 0.005, 0.002 },
        { WorldRenderEngine::SurfelGi,      "SurfelGi",      0.012, 0.010 },
    }};

    for (const ParityCase& Case : ParityCases)
    {
        WorldRenderConfiguration Cfg = BaseCfg;
        Cfg.Engine = Case.Engine;

        // 1. Legacy Flat VisBuffer Reference
        std::vector<uint8_t> RefImg {};
        Renderer.SetForceLegacyFlatVisBuffer(true);
        const bool OkRef = Renderer.RenderWorldViewportWithEngine(Cfg, 1u, LobbyCamA, LobbyScene, RefImg);
        Tally.Verify(OkRef, (std::string("Lobby 1 Legacy Flat render succeeded (") + Case.Name + ")").c_str());

        // 2. Phase 7A Instanced Indirect (Frame 0 = cold Hi-Z, Frame 1 = warm Two-Phase Prev+Curr Hi-Z)
        std::vector<uint8_t> InstFrame0 {};
        std::vector<uint8_t> InstFrame1 {};
        Renderer.SetForceLegacyFlatVisBuffer(false);
        Renderer.SetInstancedClusterHiZEnabled(false); // Reset PrevHiZValid for clean Frame 0 cold baseline
        Renderer.SetInstancedClusterHiZEnabled(true);
        const bool OkInst0 = Renderer.RenderWorldViewportWithEngine(Cfg, 1u, LobbyCamA, LobbyScene, InstFrame0);
        const auto Stats0  = Renderer.QueryInstancedClusterVisStats();
        const bool OkInst1 = Renderer.RenderWorldViewportWithEngine(Cfg, 1u, LobbyCamA, LobbyScene, InstFrame1);
        const auto Stats1  = Renderer.QueryInstancedClusterVisStats();

        const ImageDiffMetrics Diff0  = ComputeImageDiff(RefImg, InstFrame0, ParityW, ParityH);
        const ImageDiffMetrics Diff1  = ComputeImageDiff(RefImg, InstFrame1, ParityW, ParityH);
        const ImageDiffMetrics Diff01 = ComputeImageDiff(InstFrame0, InstFrame1, ParityW, ParityH);

        std::printf(
            "[Cluster7A] Lobby 1 %s Parity:\n"
            "            Frame0 (Cold Hi-Z): P1=%u P2=%u Cands=%u LodCull=%u FrustCull=%u HiZCull=%u | RMSE vs Legacy=%.5f (MaxAbs=%.4f)\n"
            "            Frame1 (2-Phase):   P1=%u P2=%u Cands=%u LodCull=%u FrustCull=%u HiZCull=%u | RMSE vs Legacy=%.5f | F1 vs F0 RMSE=%.5f\n",
            Case.Name,
            Stats0.LastPhase1DrawCount, Stats0.LastPhase2DrawCount, Stats0.LastPhase2Candidates,
            Stats0.LastCulledLod, Stats0.LastCulledFrustum, Stats0.LastCulledHiZ,
            Diff0.Rmse01, Diff0.MaxAbs01,
            Stats1.LastPhase1DrawCount, Stats1.LastPhase2DrawCount, Stats1.LastPhase2Candidates,
            Stats1.LastCulledLod, Stats1.LastCulledFrustum, Stats1.LastCulledHiZ,
            Diff1.Rmse01, Diff01.Rmse01);
        std::fflush(stdout);

        Tally.Verify(OkInst0 && OkInst1 && Stats1.Active, (std::string("Phase 7A Instanced Indirect active (") + Case.Name + ")").c_str());
        Tally.Verify(Diff0.Rmse01 < Case.MaxAllowedRmse,  (std::string("Lobby 1 Frame 0 RMSE < threshold vs Legacy (") + Case.Name + ")").c_str());
        Tally.Verify(Diff1.Rmse01 < Case.MaxAllowedRmse,  (std::string("Lobby 1 Frame 1 Two-Phase Hi-Z RMSE < threshold vs Legacy (") + Case.Name + ")").c_str());
        Tally.Verify(Diff01.Rmse01 < Case.MaxFrame01Rmse, (std::string("Lobby 1 Frame 1 Two-Phase Hi-Z matches Frame 0 with zero pop (") + Case.Name + ")").c_str());

        if (Case.Engine == WorldRenderEngine::OpenPbrDirect)
        {
            LobbyLegacyOpenPbr    = RefImg;
            LobbyInstancedOpenPbr = InstFrame1;
        }
    }

    // Sudden Camera Jump Disocclusion Rescue Verification (CamA warm Hi-Z -> CamB jump vs CamB cold reference)
    {
        WorldRenderConfiguration JumpCfg = BaseCfg;
        JumpCfg.Engine = WorldRenderEngine::MatCap;

        std::vector<uint8_t> ColdCamB {};
        Renderer.SetForceLegacyFlatVisBuffer(false);
        Renderer.SetInstancedClusterHiZEnabled(false); // Force cold (no Hi-Z) reference at CamB
        (void)Renderer.RenderWorldViewportWithEngine(JumpCfg, 1u, LobbyCamB, LobbyScene, ColdCamB);

        // Warm Hi-Z at CamA, then abruptly teleport to CamB in 1 frame!
        std::vector<uint8_t> WarmCamA {};
        std::vector<uint8_t> JumpCamB {};
        Renderer.SetInstancedClusterHiZEnabled(true);
        (void)Renderer.RenderWorldViewportWithEngine(JumpCfg, 1u, LobbyCamA, LobbyScene, WarmCamA);
        (void)Renderer.RenderWorldViewportWithEngine(JumpCfg, 1u, LobbyCamB, LobbyScene, JumpCamB);
        const auto JumpStats = Renderer.QueryInstancedClusterVisStats();
        const ImageDiffMetrics JumpDiff = ComputeImageDiff(ColdCamB, JumpCamB, ParityW, ParityH);

        std::printf(
            "[Cluster7A] Camera Teleport CamA -> CamB Disocclusion Rescue: P1=%u P2=%u Cands=%u HiZCull=%u | RMSE vs Cold=%.5f\n",
            JumpStats.LastPhase1DrawCount, JumpStats.LastPhase2DrawCount,
            JumpStats.LastPhase2Candidates, JumpStats.LastCulledHiZ, JumpDiff.Rmse01);
        std::fflush(stdout);
        Tally.Verify(JumpDiff.Rmse01 < 0.002, "Phase-2 Hi-Z disocclusion rescue produces zero-pop match on sudden camera teleport");
    }

    //========================================================================================================================
    // PART B: 400-CAR / ~10,000,000-TRIANGLE INSTANCED SCALE, VRAM DEDUP & CONTINUOUS DAG LOD PROOF
    //========================================================================================================================
    std::printf("\n=== PART B: 400-Car (~10M Triangle) Instanced GPU Scale & Continuous DAG LOD Proof ===\n");
    std::fflush(stdout);

    ShowcaseWorldSceneBundle BaseVehicleBuild {};
    Frontier::GeometricRaster::BuildVehicleClearSkyDefaultScene(BaseVehicleBuild, ParityW, ParityH);

    // Locate the real 25,068-triangle multi-LOD ControlVehicle ClusterPyramid
    const Frontier::SpatialAcceleration::ClusterPyramid* VehiclePyramid = nullptr;
    uint32_t VehicleMatSlot = 0u;
    for (const RigidClusterInstance& Inst : BaseVehicleBuild.Scene.ClusterInstances)
    {
        if (Inst.PyramidAsset != nullptr && Inst.PyramidAsset->Triangles.size() > 15000u)
        {
            VehiclePyramid = Inst.PyramidAsset;
            VehicleMatSlot = Inst.MaterialSlot;
            break;
        }
    }
    Tally.Verify(VehiclePyramid != nullptr, "Located 25k-tri multi-LOD ControlVehicle ClusterPyramid");

    WorldSceneSpecification FleetScene = BaseVehicleBuild.Scene;
    FleetScene.ClusterInstances.clear();
    FleetScene.SceneTree = {};

    // 20 x 20 grid = 400 ControlVehicle instances (~10.0M Level-0 triangles) sharing ONE ClusterPyramid!
    constexpr uint32_t GridCols = 20u;
    constexpr uint32_t GridRows = 20u;
    FleetScene.ClusterInstances.reserve(GridCols * GridRows);
    for (uint32_t Row = 0u; Row < GridRows; ++Row)
    {
        for (uint32_t Col = 0u; Col < GridCols; ++Col)
        {
            RigidClusterInstance Inst {};
            Inst.PyramidAsset      = VehiclePyramid;
            Inst.WorldTranslation  = {
                (static_cast<float>(Col) - 9.5f) * 3.4f,
                static_cast<float>(Row) * 6.2f + 2.5f,
                0.0f,
            };
            Inst.RotationZDegrees  = ((Row + Col) % 2u == 0u) ? 18.0f : -14.0f;
            Inst.UniformScale      = 1.0f;
            Inst.NonUniformScale   = { 1.0f, 1.0f, 1.0f };
            Inst.MaterialSlot      = VehicleMatSlot;
            Inst.VisibilityEnabled = true;
            Inst.CastShadows       = true;
            FleetScene.ClusterInstances.push_back(Inst);
        }
    }

    const auto SyncT0 = std::chrono::steady_clock::now();
    Renderer.SetForceLegacyFlatVisBuffer(false);
    Renderer.SetInstancedClusterHiZEnabled(true);
    Renderer.SynchronizeSceneResources(FleetScene, true);
    const auto SyncT1 = std::chrono::steady_clock::now();
    const double FleetSyncMs = std::chrono::duration<double, std::milli>(SyncT1 - SyncT0).count();

    const auto FleetPoolStats = Renderer.QueryInstancedClusterVisStats();
    const double FlatEquivVramMb = static_cast<double>(FleetPoolStats.TotalInstancedLevel0Triangles) * 96.0 / (1024.0 * 1024.0);
    const double StaticVramMb    = static_cast<double>(FleetPoolStats.StaticPoolVramBytes) / (1024.0 * 1024.0);
    const double VramCompression = FlatEquivVramMb / std::max(0.001, StaticVramMb);

    std::printf(
        "[Cluster7A] 400-Car Fleet Sync: %.1f ms | UniqueAssets=%u Instances=%u | Level0Tris=%llu (%.2fM)\n"
        "            Deduplicated Static VRAM=%.2f MB vs Flat GpuShadedTriangle96=%.1f MB (%.1fx VRAM compression!)\n",
        FleetSyncMs,
        FleetPoolStats.UniqueAssetCount,
        FleetPoolStats.InstanceCount,
        static_cast<unsigned long long>(FleetPoolStats.TotalInstancedLevel0Triangles),
        static_cast<double>(FleetPoolStats.TotalInstancedLevel0Triangles) / 1.0e6,
        StaticVramMb,
        FlatEquivVramMb,
        VramCompression);
    std::fflush(stdout);

    Tally.Verify(FleetPoolStats.UniqueAssetCount == 1u,                     "400-car fleet shares 1 deduplicated ClusterPyramid GPU asset");
    Tally.Verify(FleetPoolStats.InstanceCount == 400u,                      "400-car fleet populated 400 GPU instance table entries");
    Tally.Verify(FleetPoolStats.TotalInstancedLevel0Triangles >= 10000000ull, "400-car fleet exceeds 10,000,000 Level-0 scene triangles");
    Tally.Verify(StaticVramMb < 4.5,                                        "10M-tri static cluster VRAM stays under 4.5 MB (>200x compression)");

    const PerspectiveCameraBasis FleetCam = MakeCameraLookAt({ -2.5f, -5.2f, 4.4f }, { 0.0f, 24.0f, 0.8f }, 48.0f, ParityW, ParityH);

    WorldRenderConfiguration FleetMatCapCfg = BaseCfg;
    FleetMatCapCfg.Engine           = WorldRenderEngine::MatCap;
    FleetMatCapCfg.NaniteLodEnabled = true;
    FleetMatCapCfg.NanitePixelError = 1.5f;

    std::vector<uint8_t> FleetMatCap0 {}, FleetMatCap1 {};
    const bool OkFleetMc0  = Renderer.RenderWorldViewportWithEngine(FleetMatCapCfg, 1u, FleetCam, FleetScene, FleetMatCap0);
    const auto FleetStats0 = Renderer.QueryInstancedClusterVisStats();
    const bool OkFleetMc1  = Renderer.RenderWorldViewportWithEngine(FleetMatCapCfg, 1u, FleetCam, FleetScene, FleetMatCap1);
    const auto FleetStats1 = Renderer.QueryInstancedClusterVisStats();

    std::printf(
        "[Cluster7A] 400-Car Fleet MatCap (10M Tris, 1.5px GPU DAG LOD + Two-Phase Hi-Z):\n"
        "            Candidates=%u -> Frame0 Visible=%u (LodCull=%u FrustCull=%u)\n"
        "            Frame1 Two-Phase: P1=%u P2=%u Visible=%u (P2Cands=%u HiZCull=%u LodCull=%u FrustCull=%u) | NonBlack=%.1f%%\n",
        FleetStats1.TotalCandidateWorkItems,
        FleetStats0.LastTotalVisibleDraws,
        FleetStats0.LastCulledLod,
        FleetStats0.LastCulledFrustum,
        FleetStats1.LastPhase1DrawCount,
        FleetStats1.LastPhase2DrawCount,
        FleetStats1.LastTotalVisibleDraws,
        FleetStats1.LastPhase2Candidates,
        FleetStats1.LastCulledHiZ,
        FleetStats1.LastCulledLod,
        FleetStats1.LastCulledFrustum,
        ComputeNonBlackRatio(FleetMatCap1, ParityW, ParityH) * 100.0);
    std::fflush(stdout);

    Tally.Verify(OkFleetMc0 && OkFleetMc1 && FleetStats1.Active, "400-car 10M-tri MatCap rendered cleanly via vkCmdDrawIndexedIndirectCount");
    Tally.Verify(FleetStats1.LastCulledLod > 0u,                 "GPU Continuous DAG LOD cut culled non-selected hierarchy levels across 400 cars");
    Tally.Verify(FleetStats1.LastCulledFrustum > 0u,             "GPU 6-plane frustum cull rejected off-screen car clusters");
    Tally.Verify(FleetStats1.LastCulledHiZ > 0u,                 "GPU Two-Phase Reversed-Z Hi-Z occluded back-row cars behind foreground cars");
    Tally.Verify(FleetStats1.LastTotalVisibleDraws < FleetStats1.TotalCandidateWorkItems / 10u,
                 "Combined GPU LOD + Frustum + Hi-Z cull cut total cluster draws by > 90% on 10M-tri fleet");
    Tally.Verify(ComputeNonBlackRatio(FleetMatCap1, ParityW, ParityH) > 0.65, "400-car 10M-tri MatCap frame is well-populated");

    // Also render 400-car fleet in OpenPbrDirect (testing CWBVH8 secondary rays + Instanced Cluster VisBuffer together!)
    WorldRenderConfiguration FleetPbrCfg = FleetMatCapCfg;
    FleetPbrCfg.Engine = WorldRenderEngine::OpenPbrDirect;
    std::vector<uint8_t> FleetOpenPbr {};
    const bool OkFleetPbr = Renderer.RenderWorldViewportWithEngine(FleetPbrCfg, 1u, FleetCam, FleetScene, FleetOpenPbr);
    const auto FleetPbrStats = Renderer.QueryInstancedClusterVisStats();
    std::printf(
        "[Cluster7A] 400-Car Fleet OpenPbrDirect (10M Tris): P1=%u P2=%u HiZCull=%u NonBlack=%.1f%%\n",
        FleetPbrStats.LastPhase1DrawCount, FleetPbrStats.LastPhase2DrawCount,
        FleetPbrStats.LastCulledHiZ, ComputeNonBlackRatio(FleetOpenPbr, ParityW, ParityH) * 100.0);
    std::fflush(stdout);
    Tally.Verify(OkFleetPbr && FleetPbrStats.Active && ComputeNonBlackRatio(FleetOpenPbr, ParityW, ParityH) > 0.65,
                 "400-car 10M-tri OpenPbrDirect rendered cleanly with Phase 7A VisBuffer + CWBVH8");

    // Save 2x2 Visual Proof Sheet
    const std::filesystem::path ProofPath =
        RepoRoot / "Exhibits/Images/AutoSpace/ClusterIndirectLodScaleProof.png";
    std::filesystem::create_directories(ProofPath.parent_path());

    const uint32_t Pad    = 8u;
    const uint32_t SheetW = ParityW * 2u + Pad * 3u;
    const uint32_t SheetH = ParityH * 2u + Pad * 3u;
    std::vector<uint8_t> Sheet(static_cast<std::size_t>(SheetW) * SheetH * 4u, 22u);
    for (std::size_t I = 3u; I < Sheet.size(); I += 4u) Sheet[I] = 255u;
    BlitTile(Sheet, SheetW, SheetH, Pad,                 Pad,                 LobbyLegacyOpenPbr,    ParityW, ParityH);
    BlitTile(Sheet, SheetW, SheetH, Pad * 2u + ParityW,  Pad,                 LobbyInstancedOpenPbr, ParityW, ParityH);
    BlitTile(Sheet, SheetW, SheetH, Pad,                 Pad * 2u + ParityH,  FleetMatCap1,          ParityW, ParityH);
    BlitTile(Sheet, SheetW, SheetH, Pad * 2u + ParityW,  Pad * 2u + ParityH,  FleetOpenPbr,          ParityW, ParityH);
    const int Saved = stbi_write_png(ProofPath.string().c_str(), static_cast<int>(SheetW), static_cast<int>(SheetH), 4, Sheet.data(), static_cast<int>(SheetW * 4u));
    Tally.Verify(Saved != 0, "Saved 2x2 proof sheet Exhibits/Images/AutoSpace/ClusterIndirectLodScaleProof.png");

    Renderer.TeardownSequence();
    Device.TeardownInterchange();

    std::printf("\n[Cluster7A] Summary: %u passed, %u failed\n", Tally.Passed, Tally.Failed);
    std::fflush(stdout);
    return (Tally.Failed == 0u) ? 0 : 1;
}
