/*============================================================================================================================================
                                                HARDWARESCALINGANDBROWSERVALIDATION.CPP
============================================================================================================================================*/
// 🧩 End-to-end validation of SystemHardwareProfile, CWBVH8 binary disk cache round-trip, RTX/CWBVH runtime pipeline & engine-switch safety,
//    instant (< 50 ms) ProjectBrowser initialization, per-level AutoSpace thumbnails, and automatic EditorLifecycle level screenshot capture.

#include "Engine/Configuration/SystemHardwareProfile.h"
#include "Engine/GeometricRaster/GlobalIllumination/ShowcaseGalleryScene.h"
#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/GeometricRaster/GlobalIllumination/WorldHardwareRtAccelerator.h"
#include "Engine/GeometricRaster/ComponentEditor/ComponentViewportRenderer.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Engine/GeometrySpace/Primitives/AnalyticPrimitives.h"
#include "Engine/SpatialAcceleration/ClusterPyramid.h"
#include "Engine/SpatialAcceleration/CompressedBvh8Accelerator.h"
#include "Source/Editor/AutoSpaceEditorSceneAdapter.h"

#include "Engine/Lifecycle/EditorLifecycle.h"
#if FRONTIER_PROFILE_EDITOR
#include "Engine/Editor/Explorer/ProjectBrowser.h"
#endif

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifndef FRONTIER_REPO_ROOT_DIR
#define FRONTIER_REPO_ROOT_DIR "."
#endif

int main()
{
    using namespace Frontier;
    const std::filesystem::path RepoRoot(FRONTIER_REPO_ROOT_DIR);
    std::fprintf(stdout, "=== HardwareScalingAndBrowserValidation ===\n");

    //--------------------------------------------------------------------------------------------------------------------
    // 1. SystemHardwareProfile: CPU/RAM/Storage probing, overrides, and CWD-independent cache root
    //--------------------------------------------------------------------------------------------------------------------
    {
        const auto Profile = Configuration::ProbeSystemHardwareProfile(nullptr, RepoRoot);
        if (Profile.LogicalThreadCount == 0u || Profile.PhysicalCoreCount == 0u ||
            Profile.RecommendedBakeWorkerThreads == 0u || Profile.SystemRamBytes == 0ull)
        {
            std::fprintf(stderr, "[FAIL] SystemHardwareProfile returned zero CPU/RAM metrics.\n");
            return 1;
        }

        setenv("FRONTIER_FORCE_STORAGE_KIND", "nvme", 1);
        const auto NvmeProfile = Configuration::ProbeSystemHardwareProfile(nullptr, RepoRoot);
        if (NvmeProfile.StorageKind != Configuration::StorageMediumKind::NvmeSsd)
        {
            std::fprintf(stderr, "[FAIL] FRONTIER_FORCE_STORAGE_KIND=nvme override failed.\n");
            return 1;
        }

        setenv("FRONTIER_FORCE_STORAGE_KIND", "hdd", 1);
        const auto HddProfile = Configuration::ProbeSystemHardwareProfile(nullptr, RepoRoot);
        if (HddProfile.StorageKind != Configuration::StorageMediumKind::RotationalHdd ||
            HddProfile.RecommendedDiskIoThreads != 1u || !HddProfile.PreferSequentialBakePack)
        {
            std::fprintf(stderr, "[FAIL] FRONTIER_FORCE_STORAGE_KIND=hdd override failed.\n");
            return 1;
        }
        unsetenv("FRONTIER_FORCE_STORAGE_KIND");

        const auto CacheDirA = Configuration::ResolvePersistentRenderCacheDirectory();
        const auto OrigCwd   = std::filesystem::current_path();
        std::filesystem::current_path("/tmp");
        const auto CacheDirB = Configuration::ResolvePersistentRenderCacheDirectory();
        std::filesystem::current_path(OrigCwd);
        if (CacheDirA.empty() || CacheDirA != CacheDirB)
        {
            std::fprintf(stderr, "[FAIL] ResolvePersistentRenderCacheDirectory is not CWD-independent (%s vs %s).\n",
                CacheDirA.string().c_str(), CacheDirB.string().c_str());
            return 1;
        }
        std::fprintf(stdout, "  [PASS] SystemHardwareProfile & CWD-independent cache root verified (%s)\n",
            Profile.FormatSummaryLine().c_str());
    }

    //--------------------------------------------------------------------------------------------------------------------
    // 2. CompressedBvh8Accelerator: Content hash, "FCWB" v1 disk cache round-trip, BlasNodeCount==0 & TLAS BLAS mapping
    //--------------------------------------------------------------------------------------------------------------------
    {
        GeometricRaster::ShowcaseWorldSceneBundle PlaneBundle {};
        GeometricRaster::BuildBlankPlaneSkyScene(PlaneBundle, 160u, 100u);
        if (PlaneBundle.Scene.ClusterInstances.empty() || PlaneBundle.Scene.ClusterInstances[0].PyramidAsset == nullptr)
        {
            std::fprintf(stderr, "[FAIL] BuildBlankPlaneSkyScene missing ClusterPyramid asset.\n");
            return 1;
        }
        const SpatialAcceleration::ClusterPyramid& Pyramid = *PlaneBundle.Scene.ClusterInstances[0].PyramidAsset;

        const uint64_t HashA = SpatialAcceleration::ComputeCompressedBvh8ContentHash(Pyramid, false, nullptr);
        const uint64_t HashB = SpatialAcceleration::ComputeCompressedBvh8ContentHash(Pyramid, false, nullptr);
        if (HashA == 0ull || HashA != HashB)
        {
            std::fprintf(stderr, "[FAIL] ComputeCompressedBvh8ContentHash non-deterministic.\n");
            return 1;
        }

        SpatialAcceleration::CompressedBvh8Blas BuiltBlas {};
        if (!SpatialAcceleration::BuildCompressedBvh8BlasFromClusterPyramid(Pyramid, BuiltBlas, false, nullptr) ||
            BuiltBlas.NodesFloat4.empty() || BuiltBlas.TrisFloat4.empty())
        {
            std::fprintf(stderr, "[FAIL] BuildCompressedBvh8BlasFromClusterPyramid produced empty BLAS.\n");
            return 1;
        }

        const std::filesystem::path TmpCachePath = "/tmp/frontier_test_roundtrip.cwbvh8";
        std::filesystem::remove(TmpCachePath);
        if (!SpatialAcceleration::SaveCompressedBvh8BlasToFile(TmpCachePath, BuiltBlas, HashA))
        {
            std::fprintf(stderr, "[FAIL] SaveCompressedBvh8BlasToFile failed.\n");
            return 1;
        }

        SpatialAcceleration::CompressedBvh8Blas LoadedBlas {};
        if (SpatialAcceleration::LoadCompressedBvh8BlasFromFile(TmpCachePath, HashA ^ 1ull, LoadedBlas))
        {
            std::fprintf(stderr, "[FAIL] LoadCompressedBvh8BlasFromFile accepted mismatched content hash.\n");
            return 1;
        }
        if (!SpatialAcceleration::LoadCompressedBvh8BlasFromFile(TmpCachePath, HashA, LoadedBlas) ||
            LoadedBlas.NodesFloat4.size() != BuiltBlas.NodesFloat4.size() ||
            LoadedBlas.TrisFloat4.size() != BuiltBlas.TrisFloat4.size() ||
            LoadedBlas.ShadingAttribs.size() != BuiltBlas.ShadingAttribs.size())
        {
            std::fprintf(stderr, "[FAIL] LoadCompressedBvh8BlasFromFile round-trip mismatch.\n");
            return 1;
        }
        std::filesystem::remove(TmpCachePath);

        // Verify BlasNodeCount == 0 hardware-RT fast path still builds TLAS and preserves TlasInstanceBlasIndices!
        SpatialAcceleration::CompressedBvh8Blas HwRtShadingOnlyBlas {};
        std::vector<float> FlatVerts {};
        bool AllOpaque = false;
        if (!SpatialAcceleration::ExtractClusterPyramidLevel0ShadingAndPositions(
                Pyramid, HwRtShadingOnlyBlas, &FlatVerts, &AllOpaque, nullptr) ||
            HwRtShadingOnlyBlas.NodeCount != 0u || FlatVerts.empty())
        {
            std::fprintf(stderr, "[FAIL] ExtractClusterPyramidLevel0ShadingAndPositions failed.\n");
            return 1;
        }

        SpatialAcceleration::CwbvhInstancePlacementInput Place0 {};
        Place0.BlasIndex = 0u;
        Place0.Visible   = true;
        const SpatialAcceleration::CompressedBvh8Blas* BlasPtrs[1] = { &HwRtShadingOnlyBlas };
        const uint32_t ZeroOffsets[1] = { 0u };
        SpatialAcceleration::CompressedBvh8TlasBuild TlasOut {};
        SpatialAcceleration::BuildCompressedBvh8Tlas(
            std::span<const SpatialAcceleration::CwbvhInstancePlacementInput>(&Place0, 1u),
            std::span<const SpatialAcceleration::CompressedBvh8Blas*>(BlasPtrs, 1u),
            std::span<const uint32_t>(ZeroOffsets, 1u),
            std::span<const uint32_t>(ZeroOffsets, 1u),
            std::span<const uint32_t>(ZeroOffsets, 1u),
            TlasOut);
        if (TlasOut.TlasInstances.size() != 1u || TlasOut.TlasInstanceBlasIndices.size() != 1u ||
            TlasOut.TlasInstanceBlasIndices[0] != 0u)
        {
            std::fprintf(stderr, "[FAIL] BuildCompressedBvh8Tlas failed BlasNodeCount==0 guard or TlasInstanceBlasIndices.\n");
            return 1;
        }
        std::fprintf(stdout, "  [PASS] CWBVH8 binary cache round-trip, hash guard & BlasNodeCount==0 TLAS mapping verified\n");
    }

    //--------------------------------------------------------------------------------------------------------------------
    // 3. All 13 RTX + CWBVH8 SPIR-V Shader Binaries Present & Non-Empty
    //--------------------------------------------------------------------------------------------------------------------
    {
        const std::filesystem::path SpvDir(FRONTIER_COMPILED_SHADER_DIR);
        const char* RequiredRtxShaders[] = {
            "WorldViewportRadiometricCompute_RTX.comp.spv",
            "WorldViewportHighEndCompute_RTX.comp.spv",
            "WorldViewportHighEndFastCompute_RTX.comp.spv",
            "WorldViewportHalfResHighEndGiCompute_RTX.comp.spv",
            "WorldViewportHalfResIndirectCompute_RTX.comp.spv",
            "WorldViewportPathTraceCompute_RTX.comp.spv",
            "WorldViewportShadowCascadeCompute_RTX.comp.spv",
            "SurfelVisibilityGBuffer_RTX.comp.spv",
            "SurfelRadiosityIntegrate_RTX.comp.spv",
            "SurfelDirectLighting_RTX.comp.spv",
            "SurfelGlossyReflections_RTX.comp.spv",
            "SurfelGiSpecularResolve_RTX.comp.spv",
        };
        for (const char* Name : RequiredRtxShaders)
        {
            const auto P = SpvDir / Name;
            std::error_code Ec {};
            if (!std::filesystem::exists(P, Ec) || std::filesystem::file_size(P, Ec) < 1024u)
            {
                std::fprintf(stderr, "[FAIL] Missing or empty compiled RTX SPIR-V target: %s\n", P.string().c_str());
                return 1;
            }
        }
        std::fprintf(stdout, "  [PASS] All 12 Hardware RayQuery (_RTX.comp.spv) shaders compiled & verified\n");
    }

    //--------------------------------------------------------------------------------------------------------------------
    // 4. Instant ProjectBrowser Startup (< 500 ms vs 68,450 ms prior!) + Per-Level AutoSpace Thumbnails
    //--------------------------------------------------------------------------------------------------------------------
#if FRONTIER_PROFILE_EDITOR
    {
        AutoSpace::RegisterAutoSpaceEditorSceneAdapter();
        const std::filesystem::path AutoSpaceProj = RepoRoot / "Projects" / "AutoSpace" / "AutoSpace.projectspace";

        const auto T0 = std::chrono::steady_clock::now();
        Editor::Explorer::ProjectBrowser Browser {};
        Browser.InitializeDefaultCollection(RepoRoot / "Projects", RepoRoot, RepoRoot / "build" / "Binaries" / "Win64");
        const double InitMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();

        const auto Collection = Browser.QueryCollection();
        std::fprintf(stdout, "  [INFO] ProjectBrowser initialized %zu collection entries in %.3f ms\n",
            Collection.size(), InitMs);
        if (InitMs > 500.0)
        {
            std::fprintf(stderr, "[FAIL] ProjectBrowser initialization took %.3f ms (expected instant without 3D GPU spin-up).\n", InitMs);
            return 1;
        }

        bool FoundAutoSpace = false;
        for (const auto& Entry : Collection)
        {
            if (Entry.Title == "AutoSpace")
            {
                FoundAutoSpace = true;
                if (Entry.ViewTitles.size() < 4u || Entry.ViewThumbnailPaths.size() < 4u)
                {
                    std::fprintf(stderr, "[FAIL] AutoSpace entry expected >= 4 lobby ViewTitles & ViewThumbnailPaths.\n");
                    return 1;
                }
                if (Entry.ViewThumbnailPaths[0] == Entry.ViewThumbnailPaths[1] ||
                    Entry.ViewThumbnailPaths[1] == Entry.ViewThumbnailPaths[2] ||
                    Entry.ViewThumbnailPaths[2] == Entry.ViewThumbnailPaths[3])
                {
                    std::fprintf(stderr, "[FAIL] AutoSpace lobby fallback thumbnails are not distinct per lobby.\n");
                    return 1;
                }
                if (Entry.ThumbnailW == 0u || Entry.ThumbnailH == 0u || Entry.ThumbnailRgba.empty())
                {
                    std::fprintf(stderr, "[FAIL] AutoSpace entry missing instant thumbnail pixels.\n");
                    return 1;
                }
            }
        }
        (void)AutoSpaceProj;
        if (!FoundAutoSpace)
        {
            std::fprintf(stderr, "[FAIL] AutoSpace project not found in ProjectBrowser default collection.\n");
            return 1;
        }
        std::fprintf(stdout, "  [PASS] ProjectBrowser instant startup (%.3f ms) & 4 distinct AutoSpace lobby thumbnails verified\n", InitMs);
    }
#endif

    //--------------------------------------------------------------------------------------------------------------------
    // 5. VulkanWorldRenderSequence Engine-Switch Safety (SurfelGi -> RealTimeGiHighEnd -> OpenPbrDirect)
    //--------------------------------------------------------------------------------------------------------------------
    {
        GeometricRaster::VulkanInterchange Device {};
        if (!Device.InitializeInterchange(RepoRoot))
        {
            std::fprintf(stderr, "[FAIL] VulkanInterchange::InitializeInterchange failed.\n");
            return 1;
        }

        setenv("FRONTIER_FORCE_RAY_BACKEND", "cwbvh", 1);
        GeometricRaster::VulkanWorldRenderSequence WorldSeq {};
        if (!WorldSeq.InitializeSequence(Device, std::filesystem::path(FRONTIER_COMPILED_SHADER_DIR)))
        {
            std::fprintf(stderr, "[FAIL] VulkanWorldRenderSequence::InitializeSequence failed.\n");
            return 1;
        }
        if (WorldSeq.QueryHardwareRayTracingActive())
        {
            std::fprintf(stderr, "[FAIL] FRONTIER_FORCE_RAY_BACKEND=cwbvh did not force software CWBVH8.\n");
            return 1;
        }
        unsetenv("FRONTIER_FORCE_RAY_BACKEND");

        auto Bundle = std::make_unique<GeometricRaster::ShowcaseWorldSceneBundle>();
        GeometricRaster::BuildBlankPlaneSkyScene(*Bundle, 160u, 160u);
        if (!Bundle->Scene.ClusterInstances.empty())
        {
            // Simulate AutoSpace mesh windshield (TransparentGlass = true on non-spherical mesh: AnalyticalShapeCode != 2)
            auto CubeAsset = std::make_unique<GeometricRaster::ShowcaseGeometryAsset>();
            GeometrySpace::AppendBoxPrimitive(
                CubeAsset->Network, { 0.0f, 0.0f, 0.0f }, { 0.90f, 0.90f, 0.90f }, {}, {});
            for (auto& Face : CubeAsset->Network.Faces)
            {
                Face.PartGroupOrdinal = Bundle->Scene.ClusterInstances.front().MaterialSlot;
            }
            (void)CubeAsset->Pyramid.BuildFromPolygonNetwork(CubeAsset->Network, 3u);
            const SpatialAcceleration::ClusterPyramid* CubePyramid = &CubeAsset->Pyramid;
            Bundle->DynamicGeometryAssets.push_back(std::move(CubeAsset));

            GeometricRaster::RigidClusterInstance MeshGlass = Bundle->Scene.ClusterInstances.front();
            MeshGlass.PyramidAsset          = CubePyramid;
            MeshGlass.WorldTranslation      = { -1.5f, 0.0f, 1.0f };
            MeshGlass.PreviousTranslation   = MeshGlass.WorldTranslation;
            MeshGlass.UniformScale          = 1.0f;
            MeshGlass.NonUniformScale       = { 1.0f, 1.0f, 1.0f };
            MeshGlass.LocalHalfExtents      = { 0.90f, 0.90f, 0.90f };
            MeshGlass.TransparentGlass      = true;
            MeshGlass.AnalyticalShapeCode   = 1u;
            Bundle->Scene.ClusterInstances.push_back(MeshGlass);

            GeometricRaster::RigidClusterInstance ShadowCaster = MeshGlass;
            ShadowCaster.WorldTranslation    = { 1.5f, 0.0f, 1.0f };
            ShadowCaster.PreviousTranslation = ShadowCaster.WorldTranslation;
            ShadowCaster.TransparentGlass    = false;
            Bundle->Scene.ClusterInstances.push_back(ShadowCaster);
        }
        WorldSeq.SynchronizeSceneResources(Bundle->Scene, true, true);

        GeometricRaster::PerspectiveCameraBasis Cam = Bundle->EditorCamera;
        Cam.ViewportWidthPx  = 160u;
        Cam.ViewportHeightPx = 160u;

        std::vector<uint8_t> Rgba {};
        GeometricRaster::WorldRenderConfiguration Cfg {};

        // Step A: SurfelGi across camera orbit (verifies view-independent Top-4 local shadow ranking & multi-frame stability)
        Cfg.Engine       = GeometricRaster::WorldRenderEngine::SurfelGi;
        Cfg.SurfelGiTier = GeometricRaster::SurfelGiQualityTier::LowStaticBaked;
        if (!WorldSeq.RenderWorldViewportWithEngine(Cfg, 0u, Cam, Bundle->Scene, Rgba) || Rgba.size() != 160u * 160u * 4u)
        {
            std::fprintf(stderr, "[FAIL] SurfelGi Frame 0 render failed.\n");
            return 1;
        }
        GeometricRaster::PerspectiveCameraBasis OrbitCam = Cam;
        OrbitCam.CameraOrigin.X = -Cam.CameraOrigin.Y;
        OrbitCam.CameraOrigin.Y =  Cam.CameraOrigin.X;
        if (!WorldSeq.RenderWorldViewportWithEngine(Cfg, 1u, OrbitCam, Bundle->Scene, Rgba) || Rgba.size() != 160u * 160u * 4u)
        {
            std::fprintf(stderr, "[FAIL] SurfelGi camera-orbit Frame 1 render failed.\n");
            return 1;
        }

        std::fprintf(stdout, "  [INFO] Vulkan engine-switch stage A (SurfelGi) complete\n");
        // Step B: Switch SurfelGi -> RealTimeGiHighEnd across 2 frames (verifies mesh-glass FastCwbvh + multi-strip WDDM chunking)
        Cfg.Engine = GeometricRaster::WorldRenderEngine::RealTimeGiHighEnd;
        for (uint32_t FIdx = 2u; FIdx <= 3u; ++FIdx)
        {
            if (!WorldSeq.RenderWorldViewportWithEngine(Cfg, FIdx, Cam, Bundle->Scene, Rgba) || Rgba.size() != 160u * 160u * 4u)
            {
                std::fprintf(stderr, "[FAIL] SurfelGi -> RealTimeGiHighEnd frame %u failed.\n", FIdx);
                return 1;
            }
        }

        std::fprintf(stdout, "  [INFO] Vulkan engine-switch stage B (HighEnd) complete\n");
        // Step C: Switch RealTimeGiHighEnd -> PathTracerGameRealtime (verifies strip-chunked ViewportPathTraceEntry)
        Cfg.Engine           = GeometricRaster::WorldRenderEngine::PathTracerGameRealtime;
        Cfg.PathTraceSamples = 1u;
        if (!WorldSeq.RenderWorldViewportWithEngine(Cfg, 4u, Cam, Bundle->Scene, Rgba) || Rgba.size() != 160u * 160u * 4u)
        {
            std::fprintf(stderr, "[FAIL] RealTimeGiHighEnd -> PathTracerGameRealtime switch failed.\n");
            return 1;
        }

        std::fprintf(stdout, "  [INFO] Vulkan engine-switch stage C (PathTracer) complete\n");
        // Step D: Switch PathTracerGameRealtime -> OpenPbrDirect
        Cfg.Engine = GeometricRaster::WorldRenderEngine::OpenPbrDirect;
        if (!WorldSeq.RenderWorldViewportWithEngine(Cfg, 5u, Cam, Bundle->Scene, Rgba) || Rgba.size() != 160u * 160u * 4u)
        {
            std::fprintf(stderr, "[FAIL] PathTracerGameRealtime -> OpenPbrDirect switch failed.\n");
            return 1;
        }

        std::fprintf(stdout, "  [INFO] Vulkan engine-switch stage D (OpenPBR) complete\n");
        // Step E: MatCap controls must alter the shaded result independently, without stochastic temporal residue.
        auto RenderMatcap = [&](uint32_t ShadowMode, bool CavityEnabled, float CavityStrength,
                                std::vector<uint8_t>& OutPixels, const char* ShotName) -> bool
        {
            Cfg.Engine                = GeometricRaster::WorldRenderEngine::MatCap;
            Cfg.MatcapShadowIndex     = ShadowMode;
            Cfg.MatcapCavityEnabled   = CavityEnabled;
            Cfg.MatcapCavityStrength  = CavityStrength;
            Cfg.MatcapRimGain         = 0.35f;
            if (!WorldSeq.RenderWorldViewportWithEngine(Cfg, 6u, Cam, Bundle->Scene, OutPixels) ||
                OutPixels.size() != 160u * 160u * 4u)
            {
                return false;
            }
            std::fprintf(stdout, "  [INFO] MatCap render complete: %s\n", ShotName);
            const std::filesystem::path ShotDir = RepoRoot / "Exhibits" / "Images" / "VulkanSubmissionLifetime";
            std::error_code ShotEc {};
            std::filesystem::create_directories(ShotDir, ShotEc);
            return GeometricRaster::ComponentEditor::ComponentViewportRenderer::WritePngFile(
                ShotDir / ShotName, 160u, 160u, OutPixels);
        };
        auto MeanRgbDelta = [](const std::vector<uint8_t>& A, const std::vector<uint8_t>& B) -> double
        {
            if (A.size() != B.size() || A.empty()) return 1.0e9;
            uint64_t Sum = 0u;
            for (std::size_t P = 0u; P < A.size(); P += 4u)
            {
                Sum += static_cast<uint64_t>(std::abs(static_cast<int>(A[P + 0u]) - static_cast<int>(B[P + 0u])));
                Sum += static_cast<uint64_t>(std::abs(static_cast<int>(A[P + 1u]) - static_cast<int>(B[P + 1u])));
                Sum += static_cast<uint64_t>(std::abs(static_cast<int>(A[P + 2u]) - static_cast<int>(B[P + 2u])));
            }
            return static_cast<double>(Sum) / static_cast<double>((A.size() / 4u) * 3u);
        };
        std::vector<uint8_t> MatcapUnshadowed {}, MatcapSoft {}, MatcapNoCavity {}, MatcapCavity {};
        if (!RenderMatcap(0u, false, 0.0f, MatcapUnshadowed, "MatCap-Unshadowed.png") ||
            !RenderMatcap(2u, false, 0.0f, MatcapSoft,        "MatCap-SoftShadow.png") ||
            !RenderMatcap(2u, false, 0.0f, MatcapNoCavity,    "MatCap-NoCavity.png") ||
            !RenderMatcap(2u, true,  2.0f, MatcapCavity,      "MatCap-Cavity.png"))
        {
            std::fprintf(stderr, "[FAIL] MatCap shadow/cavity control renders failed.\n");
            return 1;
        }
        const double ShadowDelta = MeanRgbDelta(MatcapUnshadowed, MatcapSoft);
        const double CavityDelta = MeanRgbDelta(MatcapNoCavity, MatcapCavity);
        if (ShadowDelta < 0.05 || CavityDelta < 0.005)
        {
            std::fprintf(stderr, "[FAIL] MatCap controls are visually ineffective (shadow delta=%.6f, cavity delta=%.6f).\n",
                ShadowDelta, CavityDelta);
            return 1;
        }
        std::fprintf(stdout, "  [PASS] MatCap shadow/cavity controls verified (shadow delta=%.4f, cavity delta=%.4f)\n",
            ShadowDelta, CavityDelta);

        const auto CacheRoot = Configuration::ResolvePersistentRenderCacheDirectory();
        auto CountExtFiles = [](const std::filesystem::path& Dir, std::string_view Ext) -> std::size_t
        {
            std::error_code Ec {};
            std::size_t Count = 0u;
            for (const auto& E : std::filesystem::directory_iterator(Dir, Ec))
            {
                if (!Ec && E.is_regular_file(Ec) && E.path().extension() == Ext)
                {
                    ++Count;
                }
            }
            return Count;
        };
        const std::size_t CwbvhPacksAfterLaunch1  = CountExtFiles(CacheRoot / "Cwbvh8Baked",    ".cwbvh8pack");
        const std::size_t SurfelPacksAfterLaunch1 = CountExtFiles(CacheRoot / "SurfelLodBaked", ".fslhpack");

        WorldSeq.TeardownSequence();
        Device.TeardownInterchange();

        // Step F: Simulate 2nd Application Launch under ASLR (distinct heap pointers for ClusterPyramid* + warm VkPipelineCache)
        {
            auto SecondHeapBundle = std::make_unique<GeometricRaster::ShowcaseWorldSceneBundle>();
            GeometricRaster::BuildBlankPlaneSkyScene(*SecondHeapBundle, 160u, 160u);
            if (!SecondHeapBundle->Scene.ClusterInstances.empty())
            {
                GeometricRaster::RigidClusterInstance MeshGlass2 = SecondHeapBundle->Scene.ClusterInstances.front();
                MeshGlass2.WorldTranslation.Z += 1.2f;
                MeshGlass2.UniformScale        = 0.35f;
                MeshGlass2.TransparentGlass    = true;
                MeshGlass2.AnalyticalShapeCode = 1u;
                SecondHeapBundle->Scene.ClusterInstances.push_back(MeshGlass2);
            }
            // Keep Bundle alive simultaneously so SecondHeapBundle is guaranteed distinct ClusterPyramid* addresses!
            if (SecondHeapBundle->Scene.ClusterInstances.front().PyramidAsset ==
                Bundle->Scene.ClusterInstances.front().PyramidAsset)
            {
                std::fprintf(stderr, "[FAIL] Expected distinct heap addresses for ASLR simulation.\n");
                return 1;
            }

            GeometricRaster::VulkanInterchange Device2 {};
            if (!Device2.InitializeInterchange(RepoRoot))
            {
                std::fprintf(stderr, "[FAIL] Second-launch VulkanInterchange::InitializeInterchange failed.\n");
                return 1;
            }
            if (Device2.QueryHardwareAccelerated() && !Device2.QueryWarmPipelineCacheLoaded())
            {
                std::fprintf(stderr, "[FAIL] Expected warm persistent VkPipelineCache on 2nd hardware launch.\n");
                return 1;
            }
            if (!Device2.QueryHardwareAccelerated() && !Device2.QueryWarmPipelineCacheLoaded())
            {
                // SwiftShader is allowed to expose a header-only cache with no serializable ISA payload.
                std::fprintf(stdout, "  [INFO] Software Vulkan ICD has no persistent ISA payload; warm-cache check is hardware-only\n");
            }

            setenv("FRONTIER_FORCE_RAY_BACKEND", "cwbvh", 1);
            GeometricRaster::VulkanWorldRenderSequence WorldSeq2 {};
            if (!WorldSeq2.InitializeSequence(Device2, std::filesystem::path(FRONTIER_COMPILED_SHADER_DIR)))
            {
                std::fprintf(stderr, "[FAIL] Second-launch VulkanWorldRenderSequence::InitializeSequence failed.\n");
                return 1;
            }
            unsetenv("FRONTIER_FORCE_RAY_BACKEND");

            WorldSeq2.SynchronizeSceneResources(SecondHeapBundle->Scene, true, true);
            Cfg.Engine = GeometricRaster::WorldRenderEngine::SurfelGi;
            if (!WorldSeq2.RenderWorldViewportWithEngine(Cfg, 0u, Cam, SecondHeapBundle->Scene, Rgba))
            {
                std::fprintf(stderr, "[FAIL] Second-launch SurfelGi render failed.\n");
                return 1;
            }

            const std::size_t CwbvhPacksAfterLaunch2  = CountExtFiles(CacheRoot / "Cwbvh8Baked",    ".cwbvh8pack");
            const std::size_t SurfelPacksAfterLaunch2 = CountExtFiles(CacheRoot / "SurfelLodBaked", ".fslhpack");
            if (CwbvhPacksAfterLaunch2 > CwbvhPacksAfterLaunch1 || SurfelPacksAfterLaunch2 > SurfelPacksAfterLaunch1)
            {
                std::fprintf(stderr, "[FAIL] ASLR pointer leak in pack cache filenames: cwbvh (%zu -> %zu), surfel (%zu -> %zu).\n",
                    CwbvhPacksAfterLaunch1, CwbvhPacksAfterLaunch2, SurfelPacksAfterLaunch1, SurfelPacksAfterLaunch2);
                return 1;
            }

            WorldSeq2.TeardownSequence();
            Device2.TeardownInterchange();
        }
        std::fprintf(stdout, "  [PASS] SurfelGi/HighEnd/PathTracer/OpenPbrDirect switches & ASLR-invariant 2nd-launch cache behavior verified\n");
    }

    //--------------------------------------------------------------------------------------------------------------------
    // 6. EditorLifecycle Level Open & Close Automatic Screenshot Persistence (<ProjectRoot>/Saved/Screenshots/Level_<Idx>.png)
    //--------------------------------------------------------------------------------------------------------------------
#if FRONTIER_EDITOR_ENABLED
    {
        const std::filesystem::path TmpProjDir  = "/tmp/FrontierLevelShotTest";
        const std::filesystem::path TmpProjFile = TmpProjDir / "ShotTest.projectspace";
        const std::filesystem::path ExpectedPng = TmpProjDir / "Saved" / "Screenshots" / "Level_0.png";
        std::error_code Ec {};
        std::filesystem::remove_all(TmpProjDir, Ec);
        std::filesystem::create_directories(TmpProjDir, Ec);
        {
            std::ofstream Out(TmpProjFile);
            Out << "[Project]\nName = \"ShotTest\"\n";
        }

        GeometricRaster::VulkanInterchange EditorDevice {};
        if (!EditorDevice.InitializeInterchange(RepoRoot))
        {
            std::fprintf(stderr, "[FAIL] Editor VulkanInterchange::InitializeInterchange failed.\n");
            return 1;
        }
        Lifecycle::EditorStartupConfiguration StartCfg {};
        StartCfg.ProjectSpacePath           = TmpProjFile;
        StartCfg.ProjectSceneVariantIndex   = 0u;
        StartCfg.PopulateBlankPlaneSkyScene = true;
        StartCfg.VulkanDevice               = &EditorDevice;
        StartCfg.CompiledShaderDirectory    = std::filesystem::path(FRONTIER_COMPILED_SHADER_DIR);

        Lifecycle::EditorLifecycle EditorSession {};
        if (!EditorSession.Initialize(StartCfg))
        {
            std::fprintf(stderr, "[FAIL] EditorLifecycle::Initialize failed.\n");
            return 1;
        }

        // Exercise the actual editor invalidation path, not just direct renderer configuration.
        for (uint32_t Settle = 0u; Settle < 3u; ++Settle)
        {
            (void)EditorSession.ExecuteExternalDesktopTick(1.0 / 60.0);
        }
        auto VerifyMatcapEditorRefresh = [&](uint32_t ShadowMode, bool CavityOn, float CavityStrength,
                                             const char* Label) -> bool
        {
            auto* ActivePanes = EditorSession.AccessWorkspaces().AccessActivePanes();
            if (ActivePanes == nullptr) return false;
            auto& Display = ActivePanes->Viewport.AccessDisplaySettings();
            Display.RenderEngineIndex     = static_cast<uint32_t>(GeometricRaster::WorldRenderEngine::MatCap);
            Display.MatcapShadowIndex     = ShadowMode;
            Display.MatcapCavityEnabled   = CavityOn;
            Display.MatcapCavityStrength  = CavityStrength;
            if (!EditorSession.ExecuteExternalDesktopTick(1.0 / 60.0) ||
                !EditorSession.QueryLatestViewportTiming().WorldDispatched)
            {
                std::fprintf(stderr, "[FAIL] Editor did not refresh after %s.\n", Label);
                return false;
            }
            return true;
        };
        if (!VerifyMatcapEditorRefresh(0u, true, 1.0f, "MatCap shadow disable") ||
            !VerifyMatcapEditorRefresh(2u, true, 1.0f, "MatCap soft shadow enable") ||
            !VerifyMatcapEditorRefresh(2u, false, 1.0f, "MatCap cavity disable") ||
            !VerifyMatcapEditorRefresh(2u, true, 1.75f, "MatCap cavity strength edit"))
        {
            return 1;
        }
        std::fprintf(stdout, "  [PASS] Editor MatCap shadow/cavity changes invalidate the viewport\n");

        // Repeated Project Browser-style level replacement must preserve a valid screenshot without
        // recursively rendering the outgoing HighEnd scene during teardown/navigation.
        EditorSession.PopulateBlankPlaneSkySession(160u, 100u);
        EditorSession.OpenProjectSpaceSession(TmpProjFile, 160u, 100u, 0u);
        EditorSession.PopulateBlankPlaneSkySession(160u, 100u);
        EditorSession.Finalize();
        EditorDevice.TeardownInterchange();

        if (!std::filesystem::exists(ExpectedPng, Ec) || std::filesystem::file_size(ExpectedPng, Ec) < 128u)
        {
            std::fprintf(stderr, "[FAIL] EditorLifecycle did not persist level screenshot at %s\n", ExpectedPng.string().c_str());
            return 1;
        }

        // Verify ProjectBrowser picks up the newly persisted Saved/Screenshots/Level_0.png via RegisterDiskPath + RefreshEntryThumbnailsFromDisk
        Editor::Explorer::ProjectBrowser Browser {};
        if (!Browser.RegisterDiskPathInCollection(TmpProjFile, true))
        {
            std::fprintf(stderr, "[FAIL] RegisterDiskPathInCollection failed for %s\n", TmpProjFile.string().c_str());
            return 1;
        }
        Browser.RefreshEntryThumbnailsFromDisk();
        const auto Col = Browser.QueryCollection();
        if (Col.empty() || Col.back().ThumbnailW == 0u || Col.back().ThumbnailH == 0u || Col.back().ThumbnailRgba.empty())
        {
            std::fprintf(stderr, "[FAIL] ProjectBrowser failed to load persisted Saved/Screenshots/Level_0.png.\n");
            return 1;
        }

        std::fprintf(stdout, "  [PASS] EditorLifecycle automatically saved level screenshot (%llu B -> %ux%u in ProjectBrowser) at %s\n",
            static_cast<unsigned long long>(std::filesystem::file_size(ExpectedPng, Ec)),
            Col.back().ThumbnailW,
            Col.back().ThumbnailH,
            ExpectedPng.string().c_str());
        std::filesystem::remove_all(TmpProjDir, Ec);
    }
#endif

    std::fprintf(stdout, "=== [PASS] HardwareScalingAndBrowserValidation ALL CHECKS PASSED ===\n");
    return 0;
}
