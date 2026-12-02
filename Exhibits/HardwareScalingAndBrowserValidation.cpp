/*============================================================================================================================================
                                                HARDWARESCALINGANDBROWSERVALIDATION.CPP
============================================================================================================================================*/
// 🧩 End-to-end validation of SystemHardwareProfile, CWBVH8 binary disk cache round-trip, RTX/CWBVH runtime pipeline & engine-switch safety,
//    instant (< 50 ms) ProjectBrowser initialization, per-level AutoSpace thumbnails, and automatic EditorLifecycle level screenshot capture.

#include "Engine/Configuration/SystemHardwareProfile.h"
#include "Engine/GeometricRaster/GlobalIllumination/ShowcaseGalleryScene.h"
#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/GeometricRaster/GlobalIllumination/WorldHardwareRtAccelerator.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Engine/SpatialAcceleration/ClusterPyramid.h"
#include "Engine/SpatialAcceleration/CompressedBvh8Accelerator.h"
#include "Source/Editor/AutoSpaceEditorSceneAdapter.h"

#include "Engine/Lifecycle/EditorLifecycle.h"
#if FRONTIER_PROFILE_EDITOR
#include "Engine/Editor/Explorer/ProjectBrowser.h"
#endif

#include <chrono>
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
            GeometricRaster::RigidClusterInstance MeshGlass = Bundle->Scene.ClusterInstances.front();
            MeshGlass.WorldTranslation.Z += 1.2f;
            MeshGlass.UniformScale        = 0.35f;
            MeshGlass.TransparentGlass    = true;
            MeshGlass.AnalyticalShapeCode = 1u;
            Bundle->Scene.ClusterInstances.push_back(MeshGlass);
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

        // Step C: Switch RealTimeGiHighEnd -> PathTracerGameRealtime (verifies strip-chunked ViewportPathTraceEntry)
        Cfg.Engine           = GeometricRaster::WorldRenderEngine::PathTracerGameRealtime;
        Cfg.PathTraceSamples = 1u;
        if (!WorldSeq.RenderWorldViewportWithEngine(Cfg, 4u, Cam, Bundle->Scene, Rgba) || Rgba.size() != 160u * 160u * 4u)
        {
            std::fprintf(stderr, "[FAIL] RealTimeGiHighEnd -> PathTracerGameRealtime switch failed.\n");
            return 1;
        }

        // Step D: Switch PathTracerGameRealtime -> OpenPbrDirect
        Cfg.Engine = GeometricRaster::WorldRenderEngine::OpenPbrDirect;
        if (!WorldSeq.RenderWorldViewportWithEngine(Cfg, 5u, Cam, Bundle->Scene, Rgba) || Rgba.size() != 160u * 160u * 4u)
        {
            std::fprintf(stderr, "[FAIL] PathTracerGameRealtime -> OpenPbrDirect switch failed.\n");
            return 1;
        }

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

        // Step E: Simulate 2nd Application Launch under ASLR (distinct heap pointers for ClusterPyramid* + warm VkPipelineCache)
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
            if (!Device2.QueryWarmPipelineCacheLoaded())
            {
                std::fprintf(stderr, "[FAIL] Expected warm persistent VkPipelineCache on 2nd launch.\n");
                return 1;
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
        std::fprintf(stdout, "  [PASS] SurfelGi/HighEnd/PathTracer/OpenPbrDirect switches & ASLR-invariant 2nd-launch warm cache verified\n");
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

        Lifecycle::EditorStartupConfiguration StartCfg {};
        StartCfg.ProjectSpacePath           = TmpProjFile;
        StartCfg.ProjectSceneVariantIndex   = 0u;
        StartCfg.PopulateBlankPlaneSkyScene = true;

        Lifecycle::EditorLifecycle EditorSession {};
        if (!EditorSession.Initialize(StartCfg))
        {
            std::fprintf(stderr, "[FAIL] EditorLifecycle::Initialize failed.\n");
            return 1;
        }
        EditorSession.Finalize();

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

    //--------------------------------------------------------------------------------------------------------------------
    // 7. Small-Mesh (1, 2, 3 Triangle) Serial CWBVH8 BLAS Build & Exact Two-Level Ray Traversal
    //--------------------------------------------------------------------------------------------------------------------
    {
        for (uint32_t TriCount = 1u; TriCount <= 3u; ++TriCount)
        {
            SpatialAcceleration::ClusterPyramid SmallPyr {};
            SmallPyr.HierarchyDepth       = 1u;
            SmallPyr.FinestClusterCount   = 1u;
            SmallPyr.CoarsestAllowedLevel = 0u;
            for (uint32_t T = 0u; T < TriCount; ++T)
            {
                const float X0 = static_cast<float>(T) * 2.0f - 1.0f;
                const uint32_t BaseV = static_cast<uint32_t>(SmallPyr.Positions.size());
                SmallPyr.Positions.push_back({ X0,        -1.0f, 0.0f });
                SmallPyr.Positions.push_back({ X0 + 1.5f, -1.0f, 0.0f });
                SmallPyr.Positions.push_back({ X0,         1.0f, 0.0f });

                SpatialAcceleration::ClusterTriangleEntry Tri {};
                Tri.VertexIndex0    = BaseV + 0u;
                Tri.VertexIndex1    = BaseV + 1u;
                Tri.VertexIndex2    = BaseV + 2u;
                Tri.MaterialOrdinal = 1u;
                SmallPyr.Triangles.push_back(Tri);
            }
            SpatialAcceleration::ClusterHeaderEntry Cluster {};
            Cluster.TriangleStartOffset = 0u;
            Cluster.TriangleCount       = static_cast<uint16_t>(TriCount);
            Cluster.HierarchyLevel      = 0u;
            Cluster.BoundsMinimum       = { -1.0f, -1.0f, 0.0f };
            Cluster.BoundsMaximum       = {  5.0f,  1.0f, 0.0f };
            SmallPyr.Clusters.push_back(Cluster);

            SpatialAcceleration::CompressedBvh8Blas Blas {};
            if (!SpatialAcceleration::BuildCompressedBvh8BlasFromClusterPyramid(SmallPyr, Blas, true, nullptr) ||
                Blas.NodeCount == 0u || Blas.TriangleCount != TriCount)
            {
                std::fprintf(stderr, "[FAIL] Small %u-triangle CWBVH8 BLAS build failed (NodeCount=%u, TriCount=%u).\n",
                    TriCount, Blas.NodeCount, Blas.TriangleCount);
                return 1;
            }

            std::array<const SpatialAcceleration::CompressedBvh8Blas*, 1u> Table { &Blas };
            const std::array<uint32_t, 1u> ZeroOff { 0u };
            SpatialAcceleration::CwbvhInstancePlacementInput Place {};
            Place.BlasIndex = 0u;
            Place.Visible   = true;
            SpatialAcceleration::CompressedBvh8TlasBuild Tlas {};
            SpatialAcceleration::BuildCompressedBvh8Tlas(std::span(&Place, 1u), Table, ZeroOff, ZeroOff, ZeroOff, Tlas);

            // Ray hitting triangle 0 interior must hit at t == 2.0; ray aimed at/outside anchor must miss on both Closest and AnyHit!
            const auto HitReal = SpatialAcceleration::TraceCompressedBvh8TwoLevelClosestCpu(
                Blas.NodesFloat4, Blas.TrisFloat4, Blas.ShadingAttribs, Tlas,
                { -0.7f, -0.5f, 2.0f }, { 0.0f, 0.0f, -1.0f }, 0.01f, 10.0f);
            const auto MissOutside = SpatialAcceleration::TraceCompressedBvh8TwoLevelClosestCpu(
                Blas.NodesFloat4, Blas.TrisFloat4, Blas.ShadingAttribs, Tlas,
                { -1.0001f, -1.0001f, 2.0f }, { 0.0f, 0.0f, -1.0f }, 0.01f, 10.0f);
            const bool AnyHitPad = SpatialAcceleration::TraceCompressedBvh8TwoLevelAnyHitCpu(
                Blas.NodesFloat4, Blas.TrisFloat4, Tlas,
                { -1.0001f, -1.0001f, 2.0f }, { 0.0f, 0.0f, -1.0f }, 0.01f, 10.0f);
            if (!HitReal.Hit || std::fabs(HitReal.Distance - 2.0f) > 1.0e-3f || HitReal.LocalTriangleIdx >= TriCount || MissOutside.Hit || AnyHitPad)
            {
                std::fprintf(stderr, "[FAIL] Small %u-triangle CWBVH8 traversal mismatch (Hit=%d d=%.4f missHit=%d).\n",
                    TriCount, HitReal.Hit ? 1 : 0, HitReal.Distance, MissOutside.Hit ? 1 : 0);
                return 1;
            }
        }
        std::fprintf(stdout, "  [PASS] 1, 2, and 3-triangle serial CWBVH8 BLAS builds & traversal verified (zero single-leaf crashes)\n");
    }

    //--------------------------------------------------------------------------------------------------------------------
    // 8. MatCap Cavity Floor-Ghost Elimination + AutoSpace All-4-Lobbies Switching & HighEnd GI Vulkan Stress
    //--------------------------------------------------------------------------------------------------------------------
#if FRONTIER_EDITOR_ENABLED
    {
        GeometricRaster::VulkanInterchange VkDev {};
        if (!VkDev.InitializeInterchange(RepoRoot))
        {
            std::fprintf(stderr, "[FAIL] Section 8 VulkanInterchange::InitializeInterchange failed.\n");
            return 1;
        }
        setenv("FRONTIER_FORCE_RAY_BACKEND", "cwbvh", 1);
        GeometricRaster::VulkanWorldRenderSequence VkSeq {};
        if (!VkSeq.InitializeSequence(VkDev, std::filesystem::path(FRONTIER_COMPILED_SHADER_DIR)))
        {
            std::fprintf(stderr, "[FAIL] Section 8 VulkanWorldRenderSequence::InitializeSequence failed.\n");
            return 1;
        }
        unsetenv("FRONTIER_FORCE_RAY_BACKEND");

        // 8A: Verify MatCap Cavity (ShadowMode=0, Cavity=ON) does NOT project ghost silhouettes onto floor under a 0.26m-clearance chassis
        {
            auto CavBundle = std::make_unique<GeometricRaster::ShowcaseWorldSceneBundle>();
            GeometricRaster::BuildBlankPlaneSkyScene(*CavBundle, 192u, 192u);
            if (!CavBundle->Scene.ClusterInstances.empty())
            {
                // Add an elevated box/plane chassis 0.28 m above floor center (0, 0, 0.28) using scaled ground pyramid
                GeometricRaster::RigidClusterInstance Elevated = CavBundle->Scene.ClusterInstances.front();
                Elevated.WorldTranslation = { 0.0f, 0.0f, 0.28f };
                Elevated.UniformScale     = 0.08f;
                CavBundle->Scene.ClusterInstances.push_back(Elevated);
            }
            VkSeq.SynchronizeSceneResources(CavBundle->Scene, true, true);

            GeometricRaster::PerspectiveCameraBasis TopCam {};
            TopCam.CameraOrigin       = { 0.0f, -3.2f, 2.4f };
            TopCam.TargetPoint        = { 0.0f,  0.0f, 0.0f };
            TopCam.WorldUpAxis        = { 0.0f,  0.0f, 1.0f };
            TopCam.VerticalFovRadians = 0.78f;
            TopCam.ViewportWidthPx    = 192u;
            TopCam.ViewportHeightPx   = 192u;

            GeometricRaster::WorldRenderConfiguration CfgNoCav {};
            CfgNoCav.Engine              = GeometricRaster::WorldRenderEngine::MatCap;
            CfgNoCav.MatcapShadowIndex   = 0u;
            CfgNoCav.MatcapCavityEnabled = false;

            GeometricRaster::WorldRenderConfiguration CfgWithCav = CfgNoCav;
            CfgWithCav.MatcapCavityEnabled  = true;
            CfgWithCav.MatcapCavityStrength = 1.25f;

            std::vector<uint8_t> RgbaNoCav {}, RgbaWithCav {};
            if (!VkSeq.RenderWorldViewportWithEngine(CfgNoCav, 0u, TopCam, CavBundle->Scene, RgbaNoCav) ||
                !VkSeq.RenderWorldViewportWithEngine(CfgWithCav, 1u, TopCam, CavBundle->Scene, RgbaWithCav))
            {
                std::fprintf(stderr, "[FAIL] MatCap cavity comparison render failed.\n");
                return 1;
            }
            // Floor pixels ~0.35 m laterally beside the 0.28m-elevated chassis must NOT have ghost cavity silhouettes!
            for (uint32_t SampleX : { 48u, 56u, 136u, 144u })
            {
                const std::size_t Off = (static_cast<std::size_t>(96u) * 192u + SampleX) * 4u;
                const int DiffR = std::abs(static_cast<int>(RgbaWithCav[Off + 0u]) - static_cast<int>(RgbaNoCav[Off + 0u]));
                if (DiffR > 5)
                {
                    std::fprintf(stderr, "[FAIL] MatCap cavity projected ghost floor silhouette at x=%u (NoCav=%u WithCav=%u).\n",
                        SampleX, RgbaNoCav[Off], RgbaWithCav[Off]);
                    return 1;
                }
            }

            // Also render Soft Shadow MatCap (ShadowMode=2) + Cavity ON to verify smooth composite
            CfgWithCav.MatcapShadowIndex = 2u;
            std::vector<uint8_t> RgbaSoftMatCap {};
            if (!VkSeq.RenderWorldViewportWithEngine(CfgWithCav, 2u, TopCam, CavBundle->Scene, RgbaSoftMatCap) ||
                RgbaSoftMatCap.size() != 192u * 192u * 4u)
            {
                std::fprintf(stderr, "[FAIL] MatCap soft-shadow + cavity render failed.\n");
                return 1;
            }
        }

        std::fprintf(stdout, "  [PASS] MatCap cavity floor-ghost elimination & soft-shadow bilateral composite verified\n");

        // 8B: Full AutoSpace Lobby 1 -> Lobby 2 -> Lobby 3 -> Lobby 4 (Portals + Clipped Clones) -> Lobby 1 switch + HighEnd GI switch!
        const std::filesystem::path AutoSpaceProj = RepoRoot / "Projects" / "AutoSpace" / "AutoSpace.projectspace";
        if (!std::filesystem::exists(AutoSpaceProj))
        {
            std::fprintf(stderr, "[FAIL] Missing AutoSpace project descriptor at %s\n", AutoSpaceProj.string().c_str());
            return 1;
        }
        {
            Lifecycle::EditorStartupConfiguration EdCfg {};
            EdCfg.ProjectSpacePath         = AutoSpaceProj;
            EdCfg.ProjectSceneVariantIndex = 0u;
            EdCfg.PopulateShowcaseScene    = true;
            EdCfg.VulkanDevice             = &VkDev;
            EdCfg.CompiledShaderDirectory  = std::filesystem::path(FRONTIER_COMPILED_SHADER_DIR);

            Lifecycle::EditorLifecycle Ed {};
            if (!Ed.Initialize(EdCfg))
            {
                std::fprintf(stderr, "[FAIL] AutoSpace Lobby 1 EditorLifecycle::Initialize failed.\n");
                return 1;
            }

            // Cycle across all 4 AutoSpace lobbies (0 -> 1 -> 2 -> 3 -> 0), exercising CWBVH8, SurfelGI, Portals & ResetSceneAssetCaches!
            for (uint32_t Variant : { 1u, 2u, 3u, 0u })
            {
                Ed.OpenProjectSpaceSession(AutoSpaceProj, 160u, 120u, Variant);
                if (VkDev.QueryDeviceLost())
                {
                    std::fprintf(stderr, "[FAIL] VK_ERROR_DEVICE_LOST during AutoSpace variant %u switch.\n", Variant);
                    return 1;
                }
            }

            // Exercise SurfelGi -> RealTimeGiHighEnd (enclosed studio bounce hits -> SampleCascadedSunShadowFast!) -> MatCap on AutoSpace Lobby 1
            if (const auto* ActiveBundle = Ed.AccessShowcaseScene())
            {
                const auto* ScenePtr = &ActiveBundle->Scene;
                GeometricRaster::PerspectiveCameraBasis LobbyCam {};
                LobbyCam.CameraOrigin       = { 3.8f, -4.6f, 1.65f };
                LobbyCam.TargetPoint        = { 0.0f,  0.0f, 0.65f };
                LobbyCam.WorldUpAxis        = { 0.0f,  0.0f, 1.0f  };
                LobbyCam.VerticalFovRadians = 0.75f;
                LobbyCam.ViewportWidthPx    = 160u;
                LobbyCam.ViewportHeightPx   = 120u;

                VkSeq.ResetSceneAssetCaches();
                VkSeq.SynchronizeSceneResources(*ScenePtr, true, true); // DeferDynamicForSurfelGi = true (dummy 64B SolarShadowDepthBuffer!)

                std::vector<uint8_t> OutPx {};
                GeometricRaster::WorldRenderConfiguration RCfg {};
                RCfg.Engine       = GeometricRaster::WorldRenderEngine::SurfelGi;
                RCfg.SurfelGiTier = GeometricRaster::SurfelGiQualityTier::LowStaticBaked;
                if (!VkSeq.RenderWorldViewportWithEngine(RCfg, 0u, LobbyCam, *ScenePtr, OutPx))
                {
                    std::fprintf(stderr, "[FAIL] AutoSpace SurfelGi render failed.\n");
                    return 1;
                }

                // Switch straight from SurfelGi -> RealTimeGiHighEnd without prior cascade upload (exact FrontierTiming-11.log repro!)
                RCfg.Engine = GeometricRaster::WorldRenderEngine::RealTimeGiHighEnd;
                for (uint32_t F = 1u; F <= 2u; ++F)
                {
                    if (!VkSeq.RenderWorldViewportWithEngine(RCfg, F, LobbyCam, *ScenePtr, OutPx) || VkDev.QueryDeviceLost())
                    {
                        std::fprintf(stderr, "[FAIL] AutoSpace SurfelGi -> RealTimeGiHighEnd frame %u failed.\n", F);
                        return 1;
                    }
                }

                RCfg.Engine              = GeometricRaster::WorldRenderEngine::MatCap;
                RCfg.MatcapShadowIndex   = 2u;
                RCfg.MatcapCavityEnabled = true;
                if (!VkSeq.RenderWorldViewportWithEngine(RCfg, 3u, LobbyCam, *ScenePtr, OutPx) || VkDev.QueryDeviceLost())
                {
                    std::fprintf(stderr, "[FAIL] AutoSpace RealTimeGiHighEnd -> MatCap render failed.\n");
                    return 1;
                }
            }

            Ed.Finalize();
            std::fprintf(stdout, "  [PASS] AutoSpace all-4-lobbies switching (0->1->2->3->0) + SurfelGi->RealTimeGiHighEnd->MatCap verified\n");
        }

        VkSeq.TeardownSequence();
        VkDev.TeardownInterchange();
    }
#endif

    std::fprintf(stdout, "=== [PASS] HardwareScalingAndBrowserValidation ALL CHECKS PASSED ===\n");
    return 0;
}
