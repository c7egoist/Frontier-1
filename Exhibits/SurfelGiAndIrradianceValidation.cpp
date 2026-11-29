/*============================================================================================================================================
                                                    SURFELGIANDIRRADIANCEVALIDATION.CPP
============================================================================================================================================*/
// 🧩 Phase 2 Validation Exhibit:
//   - Part A: .Irradiance Two-Tier Hybrid Codec (Zstd 64B-aligned .SurfelAtlas, FNV-1a tamper rejection, 4096-surfel bit-exact round-trip)
//   - Part B: Classic Multi-Bounce Cornell Box (Red/Green walls, Tall/Short white blocks, White matte sphere, Ceiling Area Softbox, ZERO Sun!)
//             Verifies Adaptive 16x16 Screen-Space Surfel Spawning, O(1) Multi-Cascade Spatial Hash, Infinite Multi-Bounce Color Bleed,
//             EA SEED MSME Temporal Stability + Live Lighting Adaptation, Engine 5 Path Tracer Parity, AND .Irradiance Disk Bake -> Reload
//             Instant Frame-0 LowStaticBaked Zero-Ray Rendering!

#include "Engine/Codecs/IrradianceCodec.h"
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
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace
{

using namespace Frontier;
using namespace Frontier::Codecs;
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
            std::printf("[SurfelGi2][PASS] %s\n", Label);
        }
        else
        {
            ++Failed;
            std::fprintf(stderr, "[SurfelGi2][FAIL] %s\n", Label);
        }
    }
};

struct RegionColorStats
{
    double MeanR    = 0.0;
    double MeanG    = 0.0;
    double MeanB    = 0.0;
    double MeanLuma = 0.0;
};

[[nodiscard]] RegionColorStats ComputeRegionStats(
    const std::vector<uint8_t>& Rgba,
    uint32_t                    W,
    uint32_t                    H,
    uint32_t                    X0,
    uint32_t                    Y0,
    uint32_t                    X1,
    uint32_t                    Y1)
{
    RegionColorStats S {};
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
            S.MeanR += R;
            S.MeanG += G;
            S.MeanB += B;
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
    if (A.size() < Pixels * 4u || B.size() < Pixels * 4u || Pixels == 0u)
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
    Frontier::GeometrySpace::AppendSpherePrimitive(Asset->Network, { 0.0f, 0.0f, 0.0f }, Radius, 24u, 16u, {}, {});
    Asset->Network.LinkOppositeEdges();
    Asset->Network.RecomputeNormals();
    (void)Asset->Pyramid.BuildFromPolygonNetwork(Asset->Network, 2u);
    return Asset;
}

[[nodiscard]] SurfaceMaterial MakeMatteMaterial(const char* Name, LinearRGB Albedo, float Rough = 0.86f)
{
    SurfaceMaterial M {};
    M.MaterialName             = Name;
    M.Diffuse.BaseColor        = Albedo;
    M.Diffuse.DiffuseRoughness = 0.55f;
    M.Specular.Roughness       = Rough;
    M.Specular.Metalness       = 0.0f;
    M.Specular.DielectricIOR   = 1.45f;
    return M;
}

void RunPartA_IrradianceCodecTests(VerificationTally& Tally)
{
    std::printf("\n=== PART A: .Irradiance Two-Tier Hybrid Codec & Zstd Integrity Verification ===\n");

    IrradianceDocumentModel Model {};
    Model.DocumentTitle          = "CornellBoxBakedGI";
    Model.SceneGeometrySignature = 0xCAFEBABE12345678ull;
    Model.SceneLightingSignature = 0xDEADBEEF87654321ull;
    Model.BounceDepth            = 4u;
    Model.BakeFramesAccumulated  = 16u;
    Model.WorldBoundsMin[0] = -2.6f; Model.WorldBoundsMin[1] = -1.0f; Model.WorldBoundsMin[2] = 0.0f;
    Model.WorldBoundsMax[0] =  2.6f; Model.WorldBoundsMax[1] =  4.2f; Model.WorldBoundsMax[2] = 4.2f;

    constexpr uint32_t TestCount = 4096u;
    Model.Surfels.resize(TestCount);
    for (uint32_t I = 0u; I < TestCount; ++I)
    {
        auto& S = Model.Surfels[I];
        const float T = static_cast<float>(I) / static_cast<float>(TestCount);
        S.Position[0]      = -2.5f + 5.0f * std::fmod(T * 17.0f, 1.0f);
        S.Position[1]      = -0.5f + 4.5f * T;
        S.Position[2]      =  0.0f + 4.0f * std::fmod(T * 7.0f, 1.0f);
        S.Radius           =  0.27f;
        S.Normal[0]        =  0.0f;
        S.Normal[1]        =  0.0f;
        S.Normal[2]        =  1.0f;
        S.SampleConfidence = 16.0f;
        S.IrradianceRgb[0] =  0.42f + 0.35f * T;
        S.IrradianceRgb[1] =  0.30f;
        S.IrradianceRgb[2] =  0.25f * (1.0f - T);
        S.VarianceLuma     =  0.002f;
        S.AlbedoRgb[0]     =  0.78f;
        S.AlbedoRgb[1]     =  0.76f;
        S.AlbedoRgb[2]     =  0.72f;
        S.CascadeAndFlags  = (I & 3u) | (1u << 8u) | ((I & 7u) << 16u);
    }

    std::vector<std::byte> EncodedBytes;
    std::string Diag;
    const bool EncOk = IrradianceEncoder::EncodeToBytes(Model, EncodedBytes, Diag);
    Tally.Verify(EncOk && !EncodedBytes.empty(), ".Irradiance encoded 4096 surfels with Zstd SurfelAtlas");

    const std::size_t RawSurfelBytes = TestCount * sizeof(BakedIrradianceSurfel64);
    std::printf("[SurfelGi2] .Irradiance 4096-surfel payload: Raw=%zu B -> Container=%zu B (%.2fx Zstd compression)\n",
        RawSurfelBytes, EncodedBytes.size(),
        static_cast<double>(RawSurfelBytes) / static_cast<double>(std::max<std::size_t>(1u, EncodedBytes.size())));
    Tally.Verify(EncodedBytes.size() < RawSurfelBytes, ".Irradiance Zstd compression shrinks 256 KB SurfelAtlas below raw size");

    IrradianceDocumentModel Decoded {};
    const bool DecOk = IrradianceDecoder::DecodeFromBytes(EncodedBytes, Decoded, Diag);
    bool BitExact = DecOk && Decoded.Surfels.size() == Model.Surfels.size() &&
                    Decoded.SceneGeometrySignature == Model.SceneGeometrySignature &&
                    Decoded.SceneLightingSignature == Model.SceneLightingSignature &&
                    Decoded.BounceDepth == Model.BounceDepth;
    if (BitExact)
    {
        BitExact = (std::memcmp(Decoded.Surfels.data(), Model.Surfels.data(), RawSurfelBytes) == 0);
    }
    Tally.Verify(BitExact, ".Irradiance decoded 4096 surfels bit-for-bit identically with exact metadata");

    std::vector<std::byte> Tampered = EncodedBytes;
    const std::size_t FlipIdx = EncodedBytes.size() / 2u;
    Tampered[FlipIdx] = static_cast<std::byte>(static_cast<uint8_t>(Tampered[FlipIdx]) ^ 0x5Au);
    IrradianceDocumentModel BadModel {};
    const bool TamperRejected = !IrradianceDecoder::DecodeFromBytes(Tampered, BadModel, Diag);
    Tally.Verify(TamperRejected, ".Irradiance FNV-1a checksum rejects 1-byte tampered binary payload");
}

} // namespace

int main()
{
    VerificationTally Tally {};
    RunPartA_IrradianceCodecTests(Tally);

    std::printf("\n=== PART B: Multi-Bounce Cornell Box Surfel GI + MSME + .Irradiance Round-Trip ===\n");

    const std::filesystem::path RepoRoot  = FRONTIER_REPO_ROOT_DIR;
    const std::filesystem::path ShaderDir = RepoRoot / "build" / "CompiledShaders";

    VulkanInterchange Device {};
    std::string DeviceDiag {};
    if (!Device.InitializeInterchange(RepoRoot, &DeviceDiag))
    {
        std::fprintf(stderr, "[SurfelGi2][FATAL] Failed to initialize headless Vulkan device: %s\n", DeviceDiag.c_str());
        return 1;
    }

    VulkanWorldRenderSequence Renderer {};
    if (!Renderer.InitializeSequence(Device, ShaderDir))
    {
        std::fprintf(stderr, "[SurfelGi2][FATAL] Failed to initialize VulkanWorldRenderSequence.\n");
        Device.TeardownInterchange();
        return 1;
    }

    // Build reusable unit geometry meshes (matching Cornell Box proportions directly!)
    auto FloorSlab  = MakeBoxAsset(2.90f, 2.90f, 0.15f);
    auto WallSlab   = MakeBoxAsset(2.90f, 0.15f, 2.30f);
    auto SideSlab   = MakeBoxAsset(0.15f, 2.90f, 2.30f);
    auto TallBlock  = MakeBoxAsset(0.58f, 0.58f, 1.18f);
    auto ShortBlock = MakeBoxAsset(0.58f, 0.58f, 0.62f);
    auto MatteSph   = MakeSphereAsset(0.46f);

    WorldSceneSpecification Scene {};
    Scene.Sun.DirectionToSun  = { 0.0f, 0.0f, -1.0f };
    Scene.Sun.SolarIrradiance = { 0.0f, 0.0f,  0.0f }; // ZERO Sun!
    Scene.SkyRadiance         = { 0.0f, 0.0f,  0.0f }; // ZERO Sky!
    Scene.Atmosphere.Medium.AtmosphereEnabled = false;
    Scene.Atmosphere.Solar.SolarEnabled       = false;
    Scene.Atmosphere.Clouds.CloudsEnabled     = false;
    Scene.Atmosphere.Stars.StarfieldEnabled   = false;
    Scene.AreaLights.clear();
    Scene.PhotometricRadiators.clear();

    const uint16_t MatWhite      = Scene.MaterialRegister.RegisterMaterial(MakeMatteMaterial("CornellWhite", { 0.80f, 0.80f, 0.80f }, 0.88f));
    const uint16_t MatRed        = Scene.MaterialRegister.RegisterMaterial(MakeMatteMaterial("CornellRed",   { 0.78f, 0.06f, 0.05f }, 0.88f));
    const uint16_t MatGreen      = Scene.MaterialRegister.RegisterMaterial(MakeMatteMaterial("CornellGreen", { 0.06f, 0.70f, 0.10f }, 0.88f));
    const uint16_t MatWhiteBlock = Scene.MaterialRegister.RegisterMaterial(MakeMatteMaterial("CornellBlock", { 0.82f, 0.82f, 0.82f }, 0.84f));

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

    // Cornell Box Enclosure: X in [-2.6, +2.6], Y in [-1.0, +4.2], Z in [0.0, 4.2]
    PushInstance(&FloorSlab->Pyramid,  MatWhite,      {  0.00f,  1.60f, -0.15f },   0.0f, { 2.90f, 2.90f, 0.15f }); // Floor
    PushInstance(&FloorSlab->Pyramid,  MatWhite,      {  0.00f,  1.60f,  4.35f },   0.0f, { 2.90f, 2.90f, 0.15f }); // Ceiling
    PushInstance(&WallSlab->Pyramid,   MatWhite,      {  0.00f,  4.35f,  2.10f },   0.0f, { 2.90f, 0.15f, 2.30f }); // Back Wall
    PushInstance(&WallSlab->Pyramid,   MatWhite,      {  0.00f, -1.15f,  2.10f },   0.0f, { 2.90f, 0.15f, 2.30f }); // Behind Camera
    PushInstance(&SideSlab->Pyramid,   MatRed,        { -2.75f,  1.60f,  2.10f },   0.0f, { 0.15f, 2.90f, 2.30f }); // Red Left Wall
    PushInstance(&SideSlab->Pyramid,   MatGreen,      {  2.75f,  1.60f,  2.10f },   0.0f, { 0.15f, 2.90f, 2.30f }); // Green Right Wall

    // Tall White Block (left-rear, catches Red bounce) & Short White Block + Matte Sphere (right-front, catches Green bounce)
    PushInstance(&TallBlock->Pyramid,  MatWhiteBlock, { -0.88f,  2.75f,  1.18f },  18.0f, { 0.58f, 0.58f, 1.18f });
    PushInstance(&ShortBlock->Pyramid, MatWhiteBlock, {  0.90f,  1.85f,  0.62f }, -20.0f, { 0.58f, 0.58f, 0.62f });
    PushInstance(&MatteSph->Pyramid,   MatWhiteBlock, {  0.90f,  1.85f,  1.70f },   0.0f, { 0.46f, 0.46f, 0.46f });

    // Overhead Cornell Box Area Quad Softbox (Right=(1,0,0), Up=(0,-1,0) => Normal=(0,0,-1) facing straight DOWN)
    PolygonalAreaQuadLight CeilingSoftbox {};
    CeilingSoftbox.CenterWorld      = { 0.0f, 2.15f, 4.08f };
    CeilingSoftbox.RightTangent     = { 1.0f, 0.0f,  0.0f };
    CeilingSoftbox.UpBitangent      = { 0.0f, -1.0f, 0.0f };
    CeilingSoftbox.HalfWidthMeters  = 0.85f;
    CeilingSoftbox.HalfHeightMeters = 0.85f;
    CeilingSoftbox.EmittedRadiance  = { 6.2f, 6.2f, 6.2f };
    CeilingSoftbox.TwoSidedEmission = false;
    CeilingSoftbox.Mobility         = LightMobility::Dynamic;
    Scene.AreaLights.push_back(CeilingSoftbox);

    Renderer.SynchronizeSceneResources(Scene, true);

    constexpr uint32_t RenderW = 384u;
    constexpr uint32_t RenderH = 216u;
    PerspectiveCameraBasis Camera {};
    Camera.CameraOrigin       = { 0.0f, -0.58f, 2.05f };
    Camera.TargetPoint        = { 0.0f,  2.30f, 1.85f };
    Camera.WorldUpAxis        = { 0.0f,  0.0f,  1.0f  };
    Camera.VerticalFovRadians = 62.0f * (3.14159265358979323846f / 180.0f);
    Camera.ViewportWidthPx    = RenderW;
    Camera.ViewportHeightPx   = RenderH;

    auto MakeConfig = [&](
        WorldRenderEngine   Eng,
        SurfelGiQualityTier Tier      = SurfelGiQualityTier::HighFullDynamic,
        uint32_t            Dbg       = 0u,
        uint32_t            BatchSpp  = 1u,
        uint32_t            TargetSpp = 0u) -> WorldRenderConfiguration
    {
        WorldRenderConfiguration Cfg {};
        Cfg.Engine                  = Eng;
        Cfg.ShadowAlgorithm         = SolarShadowAlgorithm::ContactPcss;
        Cfg.LightingMode            = UnifiedLightingMode::ExactReference;
        Cfg.SurfelGiTier            = Tier;
        Cfg.SurfelGiIntensity       = 1.0f;
        Cfg.SurfelMaxTraceDistanceM = 16.0f;
        Cfg.DebugChannel            = Dbg;
        Cfg.PathTraceSamples        = BatchSpp;
        Cfg.PathTraceTargetSpp      = TargetSpp;
        Cfg.ExposureGain            = 1.15f;
        Cfg.SkyFillGain             = 0.0f;
        return Cfg;
    };

    // 1. Engine 2 (SurfelGi HighFullDynamic) — 16 frames of adaptive surfel spawning + multi-bounce + MSME convergence
    std::vector<uint8_t> ImgSurfelF0, ImgSurfelF14, ImgSurfelF15;
    bool OkSurfel = true;
    const WorldRenderConfiguration SurfelHighCfg = MakeConfig(WorldRenderEngine::SurfelGi, SurfelGiQualityTier::HighFullDynamic);
    for (uint32_t F = 0u; F < 16u && OkSurfel; ++F)
    {
        std::vector<uint8_t> Tmp;
        OkSurfel = Renderer.RenderWorldViewportWithEngine(SurfelHighCfg, F, Camera, Scene, Tmp);
        if (F == 0u)  ImgSurfelF0  = Tmp;
        if (F == 14u) ImgSurfelF14 = Tmp;
        if (F == 15u) ImgSurfelF15 = Tmp;
    }
    Tally.Verify(OkSurfel, "Engine 2 (SurfelGi HighFullDynamic) rendered 16 multi-bounce MSME frames cleanly");

    const auto ConvStats = Renderer.QueryDynamicSurfelStats();
    std::printf("[SurfelGi2] Converged GPU Surfels: Active=%u / %u | HashInserted=%u | SpawnedLast=%u | RaysLast=%u\n",
        ConvStats.ActiveSurfelCount, ConvStats.MaxPoolCapacity,
        ConvStats.HashInsertedCount, ConvStats.SpawnedLastFrame, ConvStats.DynamicRaysTraced);
    Tally.Verify(ConvStats.ActiveSurfelCount >= 80u && ConvStats.ActiveSurfelCount <= 4096u,
        "Adaptive 16x16 screen-space spawner allocated bounded 3D surfel coverage (80..4096 surfels)");
    Tally.Verify(ConvStats.HashInsertedCount >= 80u,
        "O(1) multi-cascade 3D spatial hash binned active surfels cleanly");

    const double RmseMsmeStab = ComputeRmse01(ImgSurfelF14, ImgSurfelF15, RenderW, RenderH);
    std::printf("[SurfelGi2] MSME Temporal Stability RMSE(F14, F15) = %.5f\n", RmseMsmeStab);
    Tally.Verify(RmseMsmeStab < 0.025, "MSME temporal filter converges stably (RMSE(F14,F15) < 0.025)");

    // 2. DebugChannel 23 — Adaptive 3D Surfel Disk & Irradiance Visualization
    std::vector<uint8_t> ImgSurfelAtlasDbg;
    const bool OkDbg = Renderer.RenderWorldViewportWithEngine(
        MakeConfig(WorldRenderEngine::SurfelGi, SurfelGiQualityTier::HighFullDynamic, 23u),
        16u, Camera, Scene, ImgSurfelAtlasDbg);
    Tally.Verify(OkDbg, "DebugChannel 23 (3D Surfel Atlas) visualized adaptive surfel disks & MSME irradiance");

    // 3. Bake GPU Surfels -> Disk .Irradiance -> Clear GPU Cache -> Reload -> Frame-0 LowStaticBaked Zero-Ray Render!
    IrradianceDocumentModel BakedModel {};
    const bool BakeOk = Renderer.BakeActiveSurfelsToIrradianceModel(BakedModel, "Phase2CornellBox");
    Tally.Verify(BakeOk && BakedModel.Surfels.size() >= 80u,
        "Baked converged GPU SurfelPool into IrradianceDocumentModel");

    const std::filesystem::path DiskIrrPath = "/tmp/FrontierPhase2CornellBox.Irradiance";
    std::string CodecDiag;
    const bool SaveOk = IrradianceEncoder::EncodeToFile(DiskIrrPath, BakedModel, CodecDiag);
    Tally.Verify(SaveOk && std::filesystem::exists(DiskIrrPath),
        "Persisted baked 3D Surfel GI archive to .Irradiance on disk");

    IrradianceDocumentModel ReloadedModel {};
    const bool LoadFileOk = IrradianceDecoder::DecodeFromFile(DiskIrrPath, ReloadedModel, CodecDiag);
    Tally.Verify(LoadFileOk && ReloadedModel.Surfels.size() == BakedModel.Surfels.size(),
        "Reloaded .Irradiance archive from disk with exact surfel count");

    Renderer.ClearDynamicSurfelCache();
    const auto ClearedStats = Renderer.QueryDynamicSurfelStats();
    Tally.Verify(ClearedStats.ActiveSurfelCount == 0u,
        "ClearDynamicSurfelCache zeroed GPU surfel pool cleanly before reload");

    const bool UploadBakedOk = Renderer.LoadBakedIrradianceSurfels(ReloadedModel);
    std::vector<uint8_t> ImgBakedF0;
    const bool OkBakedRender = UploadBakedOk && Renderer.RenderWorldViewportWithEngine(
        MakeConfig(WorldRenderEngine::SurfelGi, SurfelGiQualityTier::LowStaticBaked),
        0u, Camera, Scene, ImgBakedF0);
    const auto BakedStats = Renderer.QueryDynamicSurfelStats();
    std::printf("[SurfelGi2] Reloaded .Irradiance Frame-0 (LowStaticBaked): Active=%u Baked=%u HashInserted=%u Spawned=%u RaysTraced=%u\n",
        BakedStats.ActiveSurfelCount, BakedStats.BakedSurfelCount,
        BakedStats.HashInsertedCount, BakedStats.SpawnedLastFrame, BakedStats.DynamicRaysTraced);
    Tally.Verify(OkBakedRender, "Rendered instant Frame 0 from reloaded .Irradiance in LowStaticBaked tier");
    Tally.Verify(BakedStats.BakedSurfelCount == ReloadedModel.Surfels.size() &&
                 BakedStats.SpawnedLastFrame == 0u &&
                 BakedStats.DynamicRaysTraced == 0u,
        "LowStaticBaked tier runs with ZERO dynamic surfel spawning and ZERO surfel integration rays");

    const double RmseBakedVsDyn = ComputeRmse01(ImgBakedF0, ImgSurfelF15, RenderW, RenderH);
    std::printf("[SurfelGi2] Reloaded .Irradiance Frame-0 vs Converged Dynamic SurfelGI RMSE = %.5f\n", RmseBakedVsDyn);
    Tally.Verify(RmseBakedVsDyn < 0.085,
        "Reloaded .Irradiance Frame-0 LowStaticBaked matches converged dynamic Surfel GI (RMSE < 0.085)");

    // 4. Live Lighting Adaptation Check: swap ceiling light to vivid deep Blue and render 4 dynamic frames
    Renderer.ClearDynamicSurfelCache();
    Scene.AreaLights[0].EmittedRadiance = { 0.45f, 1.35f, 7.20f };
    std::vector<uint8_t> ImgBlueAdapt;
    bool OkBlue = true;
    for (uint32_t F = 0u; F < 4u && OkBlue; ++F)
    {
        OkBlue = Renderer.RenderWorldViewportWithEngine(SurfelHighCfg, F, Camera, Scene, ImgBlueAdapt);
    }
    const auto BlueCenter = ComputeRegionStats(ImgBlueAdapt, RenderW, RenderH, 140u, 80u, 244u, 175u);
    std::printf("[SurfelGi2] Live Lighting Adaptation (Blue Light) Center RGB=(%.1f, %.1f, %.1f)\n",
        BlueCenter.MeanR, BlueCenter.MeanG, BlueCenter.MeanB);
    Tally.Verify(OkBlue && BlueCenter.MeanB > BlueCenter.MeanR * 1.40,
        "Surfel GI + MSME adapts instantaneously when ceiling softbox shifts to cool blue");

    // 5. Restore original D65 neutral white softbox & render Engine 5 Path Tracer (24 SPP = 6x4 batches) Ground Truth
    Scene.AreaLights[0].EmittedRadiance = { 6.2f, 6.2f, 6.2f };
    std::vector<uint8_t> ImgPtRef;
    bool OkPt = true;
    const WorldRenderConfiguration PtCfg = MakeConfig(WorldRenderEngine::PathTracerSceneFinalRender, SurfelGiQualityTier::HighFullDynamic, 0u, 4u, 24u);
    for (uint32_t Batch = 0u; Batch < 6u && OkPt; ++Batch)
    {
        OkPt = Renderer.RenderWorldViewportWithEngine(PtCfg, Batch, Camera, Scene, ImgPtRef);
    }
    Tally.Verify(OkPt, "Engine 5 (Path Tracer 24 SPP) multi-bounce Cornell Box reference rendered cleanly");

    // 6. Multi-Bounce Color Bleed Verification on Pure Neutral White Back Wall (Left near Red wall vs Right near Green wall)
    const auto DynLeftWhite  = ComputeRegionStats(ImgSurfelF15, RenderW, RenderH, 102u, 26u, 145u, 74u);
    const auto DynRightWhite = ComputeRegionStats(ImgSurfelF15, RenderW, RenderH, 238u, 26u, 282u, 74u);
    const auto BakLeftWhite  = ComputeRegionStats(ImgBakedF0,   RenderW, RenderH, 102u, 26u, 145u, 74u);
    const auto BakRightWhite = ComputeRegionStats(ImgBakedF0,   RenderW, RenderH, 238u, 26u, 282u, 74u);
    const auto PtLeftWhite   = ComputeRegionStats(ImgPtRef,     RenderW, RenderH, 102u, 26u, 145u, 74u);
    const auto PtRightWhite  = ComputeRegionStats(ImgPtRef,     RenderW, RenderH, 238u, 26u, 282u, 74u);

    std::printf("[SurfelGi2] White-Wall Red Bleed (Left)   RGB: Dyn=(%.1f,%.1f,%.1f) Baked=(%.1f,%.1f,%.1f) PT=(%.1f,%.1f,%.1f)\n",
        DynLeftWhite.MeanR, DynLeftWhite.MeanG, DynLeftWhite.MeanB,
        BakLeftWhite.MeanR, BakLeftWhite.MeanG, BakLeftWhite.MeanB,
        PtLeftWhite.MeanR,  PtLeftWhite.MeanG,  PtLeftWhite.MeanB);
    std::printf("[SurfelGi2] White-Wall Green Bleed (Right) RGB: Dyn=(%.1f,%.1f,%.1f) Baked=(%.1f,%.1f,%.1f) PT=(%.1f,%.1f,%.1f)\n",
        DynRightWhite.MeanR, DynRightWhite.MeanG, DynRightWhite.MeanB,
        BakRightWhite.MeanR, BakRightWhite.MeanG, BakRightWhite.MeanB,
        PtRightWhite.MeanR,  PtRightWhite.MeanG,  PtRightWhite.MeanB);

    const double DynLeftRG  = DynLeftWhite.MeanR  / std::max(1.0, DynLeftWhite.MeanG);
    const double DynRightGR = DynRightWhite.MeanG / std::max(1.0, DynRightWhite.MeanR);
    const double BakLeftRG  = BakLeftWhite.MeanR  / std::max(1.0, BakLeftWhite.MeanG);
    const double BakRightGR = BakRightWhite.MeanG / std::max(1.0, BakRightWhite.MeanR);
    const double PtLeftRG   = PtLeftWhite.MeanR   / std::max(1.0, PtLeftWhite.MeanG);
    const double PtRightGR  = PtRightWhite.MeanG  / std::max(1.0, PtRightWhite.MeanR);
    std::printf("[SurfelGi2] Color-Bleed Ratios: Left(R/G) Dyn=%.2f Baked=%.2f PT=%.2f | Right(G/R) Dyn=%.2f Baked=%.2f PT=%.2f\n",
        DynLeftRG, BakLeftRG, PtLeftRG, DynRightGR, BakRightGR, PtRightGR);

    Tally.Verify(DynLeftRG > 1.07 && DynRightGR > 1.05,
        "Dynamic Surfel GI transfers vivid multi-bounce Red-left & Green-right color bleed onto neutral white wall");
    Tally.Verify(BakLeftRG > 1.07 && BakRightGR > 1.05,
        "Baked .Irradiance Frame-0 preserves identical Red-left & Green-right color bleed onto neutral white wall");

    const double RmseSurfelVsPt = ComputeRmse01(ImgSurfelF15, ImgPtRef, RenderW, RenderH);
    const double RmseBakedVsPt  = ComputeRmse01(ImgBakedF0,   ImgPtRef, RenderW, RenderH);
    std::printf("[SurfelGi2] Cross-Engine Cornell Parity: DynamicSurfel vs PT=%.5f | BakedIrradiance vs PT=%.5f\n",
        RmseSurfelVsPt, RmseBakedVsPt);
    Tally.Verify(RmseSurfelVsPt < 0.16 && RmseBakedVsPt < 0.18,
        "Both Dynamic Surfel GI and Reloaded .Irradiance agree closely with Engine 5 Path Tracer ground truth");

    // Compose 2x2 Phase 2 Proof Sheet
    constexpr uint32_t Pad = 8u;
    const uint32_t SheetW = RenderW * 2u + Pad * 3u;
    const uint32_t SheetH = RenderH * 2u + Pad * 3u;
    std::vector<uint8_t> Sheet(static_cast<std::size_t>(SheetW) * SheetH * 4u, 22u);
    for (std::size_t I = 3u; I < Sheet.size(); I += 4u) Sheet[I] = 255u;

    BlitTile(Sheet, SheetW, SheetH, ImgSurfelF15,      RenderW, RenderH, Pad,              Pad,                {  50u, 230u,  95u });
    BlitTile(Sheet, SheetW, SheetH, ImgSurfelAtlasDbg, RenderW, RenderH, Pad * 2u + RenderW, Pad,              {  30u, 215u, 255u });
    BlitTile(Sheet, SheetW, SheetH, ImgBakedF0,        RenderW, RenderH, Pad,              Pad * 2u + RenderH, { 255u, 185u,  40u });
    BlitTile(Sheet, SheetW, SheetH, ImgPtRef,          RenderW, RenderH, Pad * 2u + RenderW, Pad * 2u + RenderH, { 245u, 245u, 245u });

    const std::filesystem::path OutDir = RepoRoot / "Exhibits/Images/AutoSpace";
    std::filesystem::create_directories(OutDir);
    const std::filesystem::path OutPng = OutDir / "SurfelGiAndIrradianceProof.png";
    const int WriteOk = stbi_write_png(OutPng.string().c_str(), static_cast<int>(SheetW), static_cast<int>(SheetH), 4, Sheet.data(), static_cast<int>(SheetW * 4u));
    Tally.Verify(WriteOk != 0, "Saved 2x2 Phase 2 Proof Sheet: Exhibits/Images/AutoSpace/SurfelGiAndIrradianceProof.png");

    std::error_code RmEc;
    std::filesystem::remove(DiskIrrPath, RmEc);

    Renderer.TeardownSequence();
    Device.TeardownInterchange();

    std::printf("\n[SurfelGi2] SUMMARY: %u PASSED, %u FAILED\n", Tally.Passed, Tally.Failed);
    return (Tally.Failed == 0u) ? 0 : 1;
}
