/*============================================================================================================================================
                                                SOLIDARCPRODUCTIONEQUIPMENTVALIDATION.CPP
============================================================================================================================================*/
// 🧩 Validation exhibit authoring, B-rep auditing, GPU MatCap rendering, and encoding all 12 commercial SolidArc equipment containers

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Codecs/SolidArcContainerCodec.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SketcherDocumentCodec.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SketcherMatcap.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SketcherScene.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcProductionEquipment.h"
#include "Engine/Workspaces/ParametricSketcher/Viewport/SketcherPortableImage.h"
#include "Engine/Workspaces/ParametricSketcher/Viewport/SketcherRasterization.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace
{

using namespace Frontier;
using namespace Frontier::Codecs;
using namespace Frontier::GeometrySpace::Parametric;
using namespace Frontier::Workspaces::Sketcher;

bool VerifyCondition(bool Condition, const char* Label)
{
    if (!Condition)
    {
        std::fprintf(stderr, "[SolidArcProductionEquipmentValidation] FAILED: %s\n", Label);
        return false;
    }
    return true;
}

void ComputeSceneBounds(
    const SketcherScene&   Scene,
    std::array<double, 3>& OutLow,
    std::array<double, 3>& OutHigh) noexcept
{
    if (Scene.Corners.empty())
    {
        OutLow  = { -0.5, -0.5, -0.5 };
        OutHigh = { +0.5, +0.5, +0.5 };
        return;
    }
    OutLow  = { +1.0e30, +1.0e30, +1.0e30 };
    OutHigh = { -1.0e30, -1.0e30, -1.0e30 };
    for (const SketcherSceneCorner& Corner : Scene.Corners)
    {
        for (std::size_t Axis = 0u; Axis < 3u; ++Axis)
        {
            const double Coord = static_cast<double>(Corner.Position[Axis]);
            OutLow[Axis]       = std::min(OutLow[Axis], Coord);
            OutHigh[Axis]      = std::max(OutHigh[Axis], Coord);
        }
    }
}

bool RenderDocumentViewToBuffer(
    GeometricRaster::VulkanInterchange& Device,
    SketcherRasterization&              Raster,
    const SketcherDocument&             Document,
    const SketcherScene&                Scene,
    const SketcherMatcapLibrary&        Matcaps,
    double                              AzimuthRadians,
    double                              ElevationRadians,
    double                              DistanceScale,
    uint32_t                            WidthPx,
    uint32_t                            HeightPx,
    std::vector<uint32_t>&              OutPixels,
    uint32_t&                           OutForegroundTexels)
{
    std::array<double, 3> Low {};
    std::array<double, 3> High {};
    ComputeSceneBounds(Scene, Low, High);

    OrbitCamera Cam {};
    Cam.Azimuth     = AzimuthRadians;
    Cam.Elevation   = ElevationRadians;
    Cam.FieldOfView = 0.62;
    FitOrbitCamera(Cam, Low, High);
    Cam.Distance *= DistanceScale;

    const OrbitCameraBasis Basis = FrameOrbitCamera(Cam, static_cast<double>(WidthPx), static_cast<double>(HeightPx));

    Raster.Resize(WidthPx, HeightPx);
    Raster.UploadScene(Scene);

    const std::vector<uint32_t> FaceLayers = ComposeSketcherMatcapLayers(Scene, Document.Appearance, Matcaps);
    const std::vector<uint32_t> EdgeStates(Scene.Edges.size(), 0u);
    Raster.AssignStates(FaceLayers, EdgeStates);
    Raster.AssignColourChannels(ComposeSketcherColourChannelBlocks(Document.Appearance));

    SketcherViewportStyle Style {};
    Style.GridEnabled     = true;
    Style.EdgesEnabled    = true;
    Style.SurfacesEnabled = true;
    Style.EdgeStroke      = 1.45f;

    VkCommandBuffer Cmd = Device.BeginSingleTimeCommands();
    Raster.Record(Cmd, Basis, Style, true, static_cast<int>(WidthPx / 2u), static_cast<int>(HeightPx / 2u));
    vkEndCommandBuffer(Cmd);

    const uint64_t Tick = Device.DispatchCommandBufferAsync(Cmd);
    if (!Device.AwaitTimelineTick(Tick))
    {
        Device.FreeCommandBuffer(Cmd);
        return false;
    }
    Device.FreeCommandBuffer(Cmd);

    const uint32_t* ColourPtr   = Raster.ReadbackColour();
    const uint32_t* IdentityPtr = Raster.ReadbackIdentity();
    if (ColourPtr == nullptr || IdentityPtr == nullptr)
    {
        return false;
    }

    const std::size_t TotalPx = static_cast<std::size_t>(WidthPx) * static_cast<std::size_t>(HeightPx);
    OutPixels.assign(ColourPtr, ColourPtr + TotalPx);

    OutForegroundTexels = 0u;
    for (std::size_t Idx = 0u; Idx < TotalPx; ++Idx)
    {
        if (IdentityPtr[Idx] != 0u)
        {
            ++OutForegroundTexels;
        }
    }
    return true;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENTRY POINT
//------------------------------------------------------------------------------------------------------------------------

int main()
{
    const std::filesystem::path RepoRoot     = FRONTIER_REPO_ROOT_DIR;
    const std::filesystem::path ShaderDir    = FRONTIER_COMPILED_SHADER_DIR;
    const std::filesystem::path ContainerDir = RepoRoot / "Content/SolidArc/ProductionEquipment";
    const std::filesystem::path ImageDir     = RepoRoot / "Exhibits/Images/SolidArcProductionEquipment";

    std::filesystem::create_directories(ContainerDir);
    std::filesystem::create_directories(ImageDir);

    GeometricRaster::VulkanInterchange Device {};
    std::string VulkanDiag {};
    const bool GpuReady = Device.InitializeInterchange(RepoRoot, &VulkanDiag);
    if (!GpuReady)
    {
        std::fprintf(stderr, "[SolidArcProductionEquipmentValidation] FAILED Vulkan init: %s\n", VulkanDiag.c_str());
        return 1;
    }

    SketcherRasterization Raster {};
    std::string RasterRefusal {};
    if (!VerifyCondition(Raster.Create(Device, ShaderDir, RasterRefusal), "Initialize SketcherRasterization SPIR-V pipelines"))
    {
        std::fprintf(stderr, "Raster refusal: %s\n", RasterRefusal.c_str());
        return 1;
    }

    SketcherAppearance DefaultAppearance {};
    const SketcherMatcapLibrary Matcaps = AssembleSketcherMatcaps(DefaultAppearance);
    Raster.UploadMatcaps(Matcaps.Pictures);

    constexpr uint32_t TileW  = 480u;
    constexpr uint32_t TileH  = 320u;
    constexpr uint32_t SheetW = TileW * 4u;
    constexpr uint32_t SheetH = TileH * 3u;
    std::vector<uint32_t> ContactSheetPixels(static_cast<std::size_t>(SheetW) * static_cast<std::size_t>(SheetH), 0xFF181A1Eu);

    const auto& Descriptors = QueryProductionEquipmentDescriptors();
    uint32_t ValidatedCount = 0u;

    for (std::size_t Index = 0u; Index < Descriptors.size(); ++Index)
    {
        const ProductionEquipmentDescriptor& Desc = Descriptors[Index];
        std::string BuildDiag {};
        SketcherDocument Document = ConstructProductionEquipmentDocument(Desc.Ordinal, BuildDiag);
        if (!BuildDiag.empty())
        {
            std::fprintf(stderr, "[%s] Build failure: %s\n", std::string(Desc.Identifier).c_str(), BuildDiag.c_str());
            return 1;
        }
        if (!VerifyCondition(Document.Summary.PresentCondition && Document.Summary.SoundCondition, "Manifold B-rep SoundCondition"))
        {
            return 1;
        }

        // Verify deterministic TOML roundtrip of the parametric FeatureTree
        const std::string EncodedToml    = EncodeSketcherDocument(Document);
        const SketcherDocumentFile Parsed = DecodeSketcherDocument(EncodedToml);
        if (!VerifyCondition(Parsed.Refusal.empty() && Parsed.Tree.Steps.size() == Document.Tree.Steps.size(),
                             "Parametric TOML FeatureTree roundtrips cleanly"))
        {
            std::fprintf(stderr, "[%s] TOML parse refusal: %s\n", std::string(Desc.Identifier).c_str(), Parsed.Refusal.c_str());
            return 1;
        }

        const SketcherScene Scene = BuildSketcherScene(Document);
        if (!VerifyCondition(!Scene.Corners.empty() && !Scene.Faces.empty() && !Scene.Edges.empty(),
                             "BuildSketcherScene produces non-empty faces and curves"))
        {
            return 1;
        }

        // 1. Render 480x320 thumbnail for both ContactSheet and embedded .solidarc PreviewPngBytes
        std::vector<uint32_t> TilePixels {};
        uint32_t TileHits = 0u;
        if (!VerifyCondition(
                RenderDocumentViewToBuffer(
                    Device,
                    Raster,
                    Document,
                    Scene,
                    Matcaps,
                    Desc.OrbitYawRadians,
                    Desc.OrbitPitchRadians,
                    0.94,
                    TileW,
                    TileH,
                    TilePixels,
                    TileHits) && TileHits > 500u,
                "Render GPU MatCap preview tile"))
        {
            return 1;
        }

        const uint32_t TileCol = static_cast<uint32_t>(Index % 4u);
        const uint32_t TileRow = static_cast<uint32_t>(Index / 4u);
        for (uint32_t Row = 0u; Row < TileH; ++Row)
        {
            std::memcpy(
                &ContactSheetPixels[(static_cast<std::size_t>(TileRow * TileH + Row) * SheetW) + TileCol * TileW],
                &TilePixels[static_cast<std::size_t>(Row) * TileW],
                sizeof(uint32_t) * TileW);
        }

        // 2. Render 960x600 hero inspection frame
        std::vector<uint32_t> HeroPixels {};
        uint32_t HeroHits = 0u;
        if (!VerifyCondition(
                RenderDocumentViewToBuffer(
                    Device,
                    Raster,
                    Document,
                    Scene,
                    Matcaps,
                    Desc.OrbitYawRadians,
                    Desc.OrbitPitchRadians,
                    0.92,
                    960u,
                    600u,
                    HeroPixels,
                    HeroHits) && HeroHits > 2000u,
                "Render 960x600 GPU MatCap hero frame"))
        {
            return 1;
        }
        const std::filesystem::path HeroPath = ImageDir / (std::string(Desc.Identifier) + "_Hero.png");
        if (!VerifyCondition(WriteSketcherPng(HeroPath.string(), 960u, 600u, HeroPixels.data()), "Write Hero PNG"))
        {
            return 1;
        }

        // Render reverse-quarter engineering views for key multi-sided assemblies
        if (Desc.Ordinal == ProductionEquipmentOrdinal::CinemaCamera ||
            Desc.Ordinal == ProductionEquipmentOrdinal::AssembledTrackCameraRig ||
            Desc.Ordinal == ProductionEquipmentOrdinal::BarnDoorFresnel ||
            Desc.Ordinal == ProductionEquipmentOrdinal::LedRimPanel)
        {
            std::vector<uint32_t> RearPixels {};
            uint32_t RearHits = 0u;
            if (RenderDocumentViewToBuffer(
                    Device,
                    Raster,
                    Document,
                    Scene,
                    Matcaps,
                    Desc.OrbitYawRadians + 2.85,
                    0.30,
                    0.92,
                    960u,
                    600u,
                    RearPixels,
                    RearHits) && RearHits > 1200u)
            {
                const std::filesystem::path RearPath = ImageDir / (std::string(Desc.Identifier) + "_RearQuarter.png");
                (void)WriteSketcherPng(RearPath.string(), 960u, 600u, RearPixels.data());
            }
        }

        // 3a. Audit exact 'BSDF' CompiledSurfaceDistanceField sign accuracy in RAM
        SolidArcCompileSettings BsdfAuditSettings {};
        BsdfAuditSettings.TessellationSagRatio     = 1.8e-2;
        BsdfAuditSettings.TargetMacroGridBudget    = 96u;
        BsdfAuditSettings.AuditSampleCount         = 64u;
        BsdfAuditSettings.BakeSurfaceDistanceField = true;
        BsdfAuditSettings.BuildSpatialStructures   = false;
        BsdfAuditSettings.BakeVoxelVolume          = false;

        SolidArcFieldAuditMetrics Audit {};
        std::vector<std::byte> BsdfVerifyBytes {};
        std::string BsdfDiag {};
        if (!VerifyCondition(
                SolidArcContainerEncoder::EncodeDocumentToBytes(
                    Document,
                    BsdfAuditSettings,
                    {},
                    BsdfVerifyBytes,
                    &Audit,
                    BsdfDiag) && Audit.SignAgreementPercent >= 95.0,
                "Compile & audit exact BSDF signed distance field"))
        {
            std::fprintf(stderr, "[%s] BSDF compile error: %s\n", std::string(Desc.Identifier).c_str(), BsdfDiag.c_str());
            return 1;
        }

        // 3b. Persist compact runtime .solidarc container (TOML FeatureTree + GeometrySpace + ParametricCurves)
        const std::filesystem::path ContainerPath = ContainerDir / std::string(Desc.ContainerFilename);
        SolidArcCompileSettings DiskSettings = BsdfAuditSettings;
        DiskSettings.BakeSurfaceDistanceField = false;

        std::string EncodeDiag {};
        if (!VerifyCondition(
                SolidArcContainerEncoder::EncodeDocumentToFile(
                    Document,
                    ContainerPath,
                    DiskSettings,
                    {},
                    nullptr,
                    EncodeDiag),
                "Encode unified .solidarc container"))
        {
            std::fprintf(stderr, "[%s] Container encode error: %s\n", std::string(Desc.Identifier).c_str(), EncodeDiag.c_str());
            return 1;
        }

        // 4. Decode back & verify GeometrySpace PolygonNetwork + SurfaceSlots + ParametricCurves
        SolidArcRuntimeDocument RuntimeDoc {};
        std::string DecodeDiag {};
        if (!VerifyCondition(
                SolidArcContainerDecoder::DecodeFromFile(ContainerPath, RuntimeDoc, DecodeDiag),
                "Decode unified .solidarc container"))
        {
            std::fprintf(stderr, "[%s] Container decode error: %s\n", std::string(Desc.Identifier).c_str(), DecodeDiag.c_str());
            return 1;
        }
        if (!VerifyCondition(
                RuntimeDoc.GeometryPresent &&
                !RuntimeDoc.Geometry.Network.Faces.empty() &&
                !RuntimeDoc.Geometry.Network.Vertices.empty() &&
                RuntimeDoc.Geometry.SurfaceSlots.size() == Document.Summary.Bodies.size() &&
                RuntimeDoc.CurvesPresent,
                "Decoded .solidarc carries watertight GeometrySpace, body SurfaceSlots, and ParametricCurves"))
        {
            return 1;
        }

        std::printf(
            "[SolidArcEquipment] %-24s | steps=%3zu bodies=%2zu faces=%4d edges=%4d tris=%5zu sign=%5.1f%% size=%6.1f KB\n",
            std::string(Desc.Identifier).c_str(),
            Document.Tree.Steps.size(),
            Document.Summary.Bodies.size(),
            Document.Summary.Faces,
            Document.Summary.Edges,
            RuntimeDoc.Geometry.Network.Faces.size(),
            Audit.SignAgreementPercent,
            static_cast<double>(std::filesystem::file_size(ContainerPath)) / 1024.0);
        std::fflush(stdout);

        ++ValidatedCount;
    }

    const std::filesystem::path SheetPath = ImageDir / "CommercialProductionSuiteSheet.png";
    if (!VerifyCondition(WriteSketcherPng(SheetPath.string(), SheetW, SheetH, ContactSheetPixels.data()),
                         "Write 4x3 CommercialProductionSuiteSheet.png"))
    {
        return 1;
    }

    Raster.Destroy();
    Device.TeardownInterchange();

    std::printf("[SolidArcProductionEquipmentValidation] ALL %u COMMERCIAL SOLIDARC DOCUMENTS VALIDATED.\n", ValidatedCount);
    return 0;
}
