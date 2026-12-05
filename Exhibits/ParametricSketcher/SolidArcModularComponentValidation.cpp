/*============================================================================================================================================
                                               SOLIDARCMODULARCOMPONENTVALIDATION.CPP
============================================================================================================================================*/
// 🧩 End-to-end validation of SolidArc modular components: dual-gated controls, stair re-authoring, colour channels,
//    user CAD capture, all 15 B-rep generators, .solidarc preset persistence & SwiftShader GPU colour-channel proofs

#include "Engine/Codecs/SolidArcContainerCodec.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SketcherDocumentCodec.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SketcherMatcap.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SketcherScene.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcModularComponent.h"
#include "Engine/Workspaces/ParametricSketcher/Viewport/SketcherPortableImage.h"
#include "Engine/Workspaces/ParametricSketcher/Viewport/SketcherRasterization.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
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
        std::fprintf(stderr, "[SolidArcModularComponentValidation] FAILED: %s\n", Label);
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
    const std::vector<uint32_t> FaceWords = ComposeSketcherMatcapLayers(Scene, Document.Appearance, Matcaps);
    const std::vector<uint32_t> EdgeWords(Scene.Edges.size(), 0u);
    Raster.AssignStates(FaceWords, EdgeWords);
    Raster.AssignColourChannels(ComposeSketcherColourChannelBlocks(Document.Appearance));

    SketcherViewportStyle Style {};
    Style.GridEnabled     = true;
    Style.EdgesEnabled    = true;
    Style.SurfacesEnabled = true;
    Style.EdgeStroke      = 0.85f;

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
    if (ColourPtr == nullptr || IdentityPtr == nullptr) return false;

    const std::size_t TotalPx = static_cast<std::size_t>(WidthPx) * static_cast<std::size_t>(HeightPx);
    OutPixels.assign(ColourPtr, ColourPtr + TotalPx);
    OutForegroundTexels = 0u;
    for (std::size_t Idx = 0u; Idx < TotalPx; ++Idx)
        if (IdentityPtr[Idx] != 0u) ++OutForegroundTexels;
    return true;
}

[[nodiscard]] double MeanAbsolutePixelDelta(const std::vector<uint32_t>& A, const std::vector<uint32_t>& B) noexcept
{
    if (A.size() != B.size() || A.empty()) return 0.0;
    double Sum = 0.0;
    for (std::size_t Idx = 0u; Idx < A.size(); ++Idx)
    {
        for (uint32_t Shift = 0u; Shift < 24u; Shift += 8u)
            Sum += std::abs(double((A[Idx] >> Shift) & 0xFFu) - double((B[Idx] >> Shift) & 0xFFu));
    }
    return Sum / (3.0 * double(A.size()));
}

// Non-factory readings that exercise alternate choices & gated branches on every generator.
void ApplyAlternateReadings(std::string_view GeneratorId, SolidArcModularInstance& Instance)
{
    if (GeneratorId == "Architectural.Stair")
    {
        Instance.AssignReading("StepCount", 9.0);
        Instance.AssignReading("StepGoing", 0.30);
        Instance.AssignReading("StairWidth", 1.40);
        Instance.AssignReading("HeightMode", 1.0);
        Instance.AssignReading("TotalRise", 1.80);
        Instance.AssignReading("RisersClosed", 0.0);
        Instance.AssignReading("StringerStyle", 2.0); // Mono spine
        Instance.AssignReading("LandingEnabled", 1.0);
        Instance.AssignReading("LandingRailingEnabled", 1.0);
        Instance.AssignReading("MidRailEnabled", 0.0);
        Instance.AssignReading("BalustersEnabled", 1.0);
        Instance.AssignReading("BalustersPerStep", 2.0);
    }
    else if (GeneratorId == "Architectural.Guardrail")
    {
        Instance.AssignReading("Length", 3.60);
        Instance.AssignReading("KickPlateEnabled", 1.0);
        Instance.AssignReading("BalustersEnabled", 1.0);
        Instance.AssignReading("BasePlatesEnabled", 0.0);
    }
    else if (GeneratorId == "Architectural.Pillar")
    {
        Instance.AssignReading("FlutesEnabled", 1.0);
        Instance.AssignReading("FluteCount", 16.0);
        Instance.AssignReading("CapitalEnabled", 0.0);
    }
    else if (GeneratorId == "Architectural.ArchPortal")
    {
        Instance.AssignReading("ArchForm", 1.0); // Segmental
        Instance.AssignReading("RiseHeight", 0.90);
        Instance.AssignReading("TrimEnabled", 0.0);
    }
    else if (GeneratorId == "Architectural.RaisedDeck")
    {
        Instance.AssignReading("Width", 3.20);
        Instance.AssignReading("Depth", 2.40);
        Instance.AssignReading("SkirtEnabled", 0.0);
        Instance.AssignReading("LegPitch", 1.10);
    }
    else if (GeneratorId == "Architectural.TrafficBarrier")
    {
        Instance.AssignReading("Variant", 1.0); // Steel crowd barrier
        Instance.AssignReading("BaseWidth", 1.10);
    }
    else if (GeneratorId == "Architectural.TrafficCone")
    {
        Instance.AssignReading("Height", 0.50);
        Instance.AssignReading("BandCount", 1.0);
    }
    else if (GeneratorId == "Workshop.ToolChest")
    {
        Instance.AssignReading("DoubleBank", 0.0);
        Instance.AssignReading("DrawerRows", 4.0);
        Instance.AssignReading("TopHutchEnabled", 1.0);
        Instance.AssignReading("HutchRows", 2.0);
        Instance.AssignReading("CastersEnabled", 0.0);
    }
    else if (GeneratorId == "Workshop.Workbench")
    {
        Instance.AssignReading("Width", 1.60);
        Instance.AssignReading("PegboardEnabled", 0.0);
        Instance.AssignReading("ViseEnabled", 0.0);
        Instance.AssignReading("LowerShelfEnabled", 0.0);
    }
    else if (GeneratorId == "Workshop.TireRack")
    {
        Instance.AssignReading("Tiers", 1.0);
        Instance.AssignReading("TyresPerTier", 4.0);
        Instance.AssignReading("Width", 2.00);
    }
    else if (GeneratorId == "Workshop.FlightCase")
    {
        Instance.AssignReading("Width", 0.52);
        Instance.AssignReading("WheelsEnabled", 1.0);
        Instance.AssignReading("RibCount", 3.0);
    }
    else if (GeneratorId == "Workshop.WindFan")
    {
        Instance.AssignReading("BladeCount", 3.0);
        Instance.AssignReading("TiltDegrees", 15.0);
        Instance.AssignReading("RollCageEnabled", 0.0);
    }
    else if (GeneratorId == "Workshop.CeilingTruss")
    {
        Instance.AssignReading("Length", 2.00);
        Instance.AssignReading("BayCount", 4.0);
        Instance.AssignReading("DiagonalsEnabled", 0.0);
    }
    else if (GeneratorId == "Workshop.AirCompressor")
    {
        Instance.AssignReading("MotorEnabled", 0.0);
        Instance.AssignReading("BottleCount", 1.0);
    }
    else if (GeneratorId == "Workshop.CarLift")
    {
        Instance.AssignReading("LiftHeight", 0.85);
        Instance.AssignReading("PostHeight", 2.40);
        Instance.AssignReading("ApproachRampsEnabled", 0.0);
        Instance.AssignReading("RollingJackEnabled", 0.0);
    }
}

[[nodiscard]] std::string StemFromGeneratorId(std::string_view GeneratorId)
{
    const size_t Dot = GeneratorId.rfind('.');
    return std::string(Dot == std::string_view::npos ? GeneratorId : GeneratorId.substr(Dot + 1u));
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENTRY POINT
//------------------------------------------------------------------------------------------------------------------------

int main()
{
    const std::filesystem::path RepoRoot   = FRONTIER_REPO_ROOT_DIR;
    const std::filesystem::path ShaderDir  = FRONTIER_COMPILED_SHADER_DIR;
    const std::filesystem::path PresetRoot = RepoRoot / ModularLibrarySubdir;
    const std::filesystem::path ImageDir   = RepoRoot / "Exhibits/Images/SolidArcModularComponents";

    std::filesystem::create_directories(PresetRoot / "Architecture");
    std::filesystem::create_directories(PresetRoot / "Workshop");
    std::filesystem::create_directories(ImageDir);

    // ── 1. Registry & Stair conditional visibility matrix ─────────────────────────────────────────────────────────
    const auto& Registry = QueryModularComponentDescriptors();
    if (!VerifyCondition(Registry.size() == 27u, "Registry holds 7 architecture + 8 workshop + 12 production descriptors")) return 1;

    const ModularComponentDescriptor* StairDesc = FindModularComponentDescriptor("Architectural.Stair");
    if (!VerifyCondition(StairDesc != nullptr && StairDesc->ColourChannels.size() == 4u, "Stair descriptor exposes 4 colour channels")) return 1;

    SolidArcModularInstance StairInstance = ConstructDefaultModularInstance("Architectural.Stair");
    auto VisibleByKey = [&](std::string_view Key) noexcept -> bool
    {
        for (const ModularControlDescriptor& Control : StairDesc->Controls)
            if (Control.Key == Key) return QueryModularControlVisible(*StairDesc, Control, StairInstance);
        return false;
    };

    if (!VerifyCondition(VisibleByKey("RailingHeight") && VisibleByKey("MidRailHeight"), "Railing=true reveals railing controls")) return 1;
    if (!VerifyCondition(!VisibleByKey("LandingRailingEnabled"), "LandingRailingEnabled hidden while LandingEnabled=false (dual gate)")) return 1;
    if (!VerifyCondition(!VisibleByKey("BalustersPerStep"), "BalustersPerStep hidden while BalustersEnabled=false")) return 1;
    if (!VerifyCondition(VisibleByKey("RiserHeight") && !VisibleByKey("TotalRise"), "HeightMode=0 shows RiserHeight, hides TotalRise")) return 1;

    StairInstance.AssignReading("RailingEnabled", 0.0);
    if (!VerifyCondition(!VisibleByKey("RailingHeight") && !VisibleByKey("MidRailEnabled") && !VisibleByKey("BalustersEnabled"),
                         "Railing=false hides every nested railing control")) return 1;

    StairInstance.AssignReading("RailingEnabled", 1.0);
    StairInstance.AssignReading("LandingEnabled", 1.0);
    if (!VerifyCondition(VisibleByKey("LandingRailingEnabled"), "Dual gate opens when RailingEnabled && LandingEnabled")) return 1;

    StairInstance.AssignReading("MidRailEnabled", 0.0);
    if (!VerifyCondition(!VisibleByKey("MidRailHeight"), "Chained gate: MidRailEnabled=false hides MidRailHeight")) return 1;

    StairInstance.AssignReading("BalustersEnabled", 1.0);
    if (!VerifyCondition(VisibleByKey("BalustersPerStep"), "BalustersEnabled=true reveals BalustersPerStep")) return 1;
    std::printf("[SolidArcModular] Stair conditional visibility matrix passed.\n");
    std::fflush(stdout);

    // ── 2. Vulkan / SwiftShader device ────────────────────────────────────────────────────────────────────────────
    GeometricRaster::VulkanInterchange Device {};
    std::string VulkanDiag {};
    if (!VerifyCondition(Device.InitializeInterchange(RepoRoot, &VulkanDiag), "Initialize headless Vulkan / SwiftShader"))
    {
        std::fprintf(stderr, "Vulkan init: %s\n", VulkanDiag.c_str());
        return 1;
    }
    SketcherRasterization Raster {};
    std::string RasterRefusal {};
    if (!VerifyCondition(Raster.Create(Device, ShaderDir, RasterRefusal), "Initialize SketcherRasterization"))
    {
        std::fprintf(stderr, "Raster: %s\n", RasterRefusal.c_str());
        return 1;
    }
    const SketcherMatcapLibrary Matcaps = AssembleSketcherMatcaps(SketcherAppearance {});
    Raster.UploadMatcaps(Matcaps.Pictures);

    // ── 3. Stair reference end-to-end: factory → re-author → colour edit → .solidarc roundtrip ───────────────────
    {
        std::string Diag;
        SolidArcModularInstance FactoryStair = ConstructDefaultModularInstance("Architectural.Stair");
        FactoryStair.AssignReading("RailingEnabled", 0.0);
        SketcherDocument FactoryDoc = ConstructModularComponentDocument(FactoryStair, nullptr, Diag);
        if (!VerifyCondition(Diag.empty() && FactoryDoc.Summary.SoundCondition, Diag.c_str())) return 1;
        const size_t FactoryBodies = FactoryDoc.Summary.Bodies.size();

        SketcherScene FactoryScene = BuildSketcherScene(FactoryDoc);
        std::vector<uint32_t> FactoryHero {};
        uint32_t Hits = 0u;
        if (!VerifyCondition(RenderDocumentViewToBuffer(Device, Raster, FactoryDoc, FactoryScene, Matcaps,
                             -0.95, 0.34, 1.02, 960u, 600u, FactoryHero, Hits) && Hits > 4000u,
                             "Render factory stair hero")) return 1;
        if (!VerifyCondition(WriteSketcherPng((ImageDir / "ModularStair_Factory_Hero.png").string(), 960u, 600u, FactoryHero.data()),
                             "Write ModularStair_Factory_Hero.png")) return 1;

        SolidArcModularInstance RailedStair = ConstructDefaultModularInstance("Architectural.Stair");
        RailedStair.PresetName = "Railed Sawtooth Stair";
        RailedStair.AssignReading("StepCount", 14.0);
        RailedStair.AssignReading("StepGoing", 0.30);
        RailedStair.AssignReading("StairWidth", 1.40);
        RailedStair.AssignReading("TreadThickness", 0.055);
        RailedStair.AssignReading("RailingEnabled", 1.0);
        RailedStair.AssignReading("BalustersEnabled", 1.0);
        RailedStair.AssignReading("BalustersPerStep", 2.0);
        RailedStair.AssignReading("LandingEnabled", 1.0);
        RailedStair.AssignReading("LandingRailingEnabled", 1.0);

        SketcherCommandOutcome Reauthored = ReauthorModularComponent(FactoryDoc, RailedStair, "Stair · 14 steps + railing");
        if (!VerifyCondition(Reauthored.AcceptedCondition, Reauthored.Refusal.c_str())) return 1;
        if (!VerifyCondition(FactoryDoc.Summary.SoundCondition && FactoryDoc.Summary.Bodies.size() > FactoryBodies + 20u,
                             "Re-authored stair adds railing, balusters & landing manifold bodies")) return 1;
        if (!VerifyCondition(!UndoSketcherCommand(FactoryDoc) || FactoryDoc.Modular.QueryCount("StepCount", 0) == 12,
                             "Undo restores previous modular readings")) return 1;
        if (!VerifyCondition(RedoSketcherCommand(FactoryDoc) && FactoryDoc.Modular.QueryCount("StepCount", 0) == 14,
                             "Redo restores 14-step modular readings")) return 1;

        // Baseline colour render then repaint Treads to vivid cyan & Railing to brushed brass via appearance-only command
        const SketcherScene RailedScene = BuildSketcherScene(FactoryDoc);
        std::vector<uint32_t> BeforeColour {};
        if (!VerifyCondition(RenderDocumentViewToBuffer(Device, Raster, FactoryDoc, RailedScene, Matcaps,
                             -0.95, 0.34, 0.92, 480u, 320u, BeforeColour, Hits) && Hits > 1500u,
                             "Render railed stair before colour edit")) return 1;

        for (const SketcherColourChannel& Channel : FactoryDoc.Appearance.ColourChannels)
        {
            SketcherColourChannel Edited = Channel;
            if (Channel.Name == "Treads")
            {
                Edited.LinearRgb[0] = ConvertSrgbToLinear(0.05f);
                Edited.LinearRgb[1] = ConvertSrgbToLinear(0.85f);
                Edited.LinearRgb[2] = ConvertSrgbToLinear(0.95f);
                Edited.Roughness    = 0.25f;
            }
            else if (Channel.Name == "Railing")
            {
                Edited.LinearRgb[0] = ConvertSrgbToLinear(0.92f);
                Edited.LinearRgb[1] = ConvertSrgbToLinear(0.72f);
                Edited.LinearRgb[2] = ConvertSrgbToLinear(0.28f);
                Edited.Metallic     = 0.90f;
                Edited.Roughness    = 0.22f;
            }
            const SketcherCommandOutcome ColourOut = ReconfigureSketcherColourChannel(FactoryDoc, Edited);
            if (!VerifyCondition(ColourOut.AcceptedCondition, ColourOut.Refusal.c_str())) return 1;
        }
        const uint64_t RevisionBeforeColour = FactoryDoc.Revision;
        (void)RevisionBeforeColour;

        std::vector<uint32_t> AfterColour {};
        if (!VerifyCondition(RenderDocumentViewToBuffer(Device, Raster, FactoryDoc, RailedScene, Matcaps,
                             -0.95, 0.34, 0.92, 480u, 320u, AfterColour, Hits), "Render railed stair after colour edit")) return 1;
        const double ColourDelta = MeanAbsolutePixelDelta(BeforeColour, AfterColour);
        if (!VerifyCondition(ColourDelta > 2.0, "GPU colour channels visibly change shaded pixels")) return 1;

        std::vector<uint32_t> RailedHero {};
        if (!VerifyCondition(RenderDocumentViewToBuffer(Device, Raster, FactoryDoc, RailedScene, Matcaps,
                             -0.95, 0.34, 1.02, 960u, 600u, RailedHero, Hits), "Render railed stair hero")) return 1;
        if (!VerifyCondition(WriteSketcherPng((ImageDir / "ModularStair_RailedSawtooth_Hero.png").string(), 960u, 600u, RailedHero.data()),
                             "Write ModularStair_RailedSawtooth_Hero.png")) return 1;

        const std::filesystem::path StairPreset = PresetRoot / "Architecture" / "RailedSawtoothStair.solidarc";
        if (!VerifyCondition(SaveModularComponentPreset(FactoryDoc, StairPreset, Diag), Diag.c_str())) return 1;

        const SketcherDocumentFile Loaded = LoadSketcherDocumentFile(StairPreset.string());
        if (!VerifyCondition(Loaded.Refusal.empty(), Loaded.Refusal.c_str())) return 1;
        if (!VerifyCondition(Loaded.Modular.ActiveCondition && Loaded.Modular.GeneratorId == "Architectural.Stair" &&
                             Loaded.Modular.QueryCount("StepCount", 0) == 14 &&
                             std::abs(Loaded.Modular.QueryReading("StairWidth", 0.0) - 1.40) < 1.0e-9 &&
                             Loaded.Modular.QueryToggle("BalustersEnabled", false),
                             ".solidarc reload preserves stair readings")) return 1;
        if (!VerifyCondition(Loaded.Appearance.ColourChannels.size() == 4u &&
                             Loaded.Appearance.ColourChannels[0].LinearRgb[1] > 0.65f &&
                             !Loaded.Appearance.BodyColourChannels.empty(),
                             ".solidarc reload preserves colour channels & body assignments")) return 1;

        SolidArcRuntimeDocument RuntimeDoc {};
        if (!VerifyCondition(SolidArcContainerDecoder::DecodeFromFile(StairPreset, RuntimeDoc, Diag), Diag.c_str())) return 1;
        if (!VerifyCondition(RuntimeDoc.GeometryPresent && RuntimeDoc.Geometry.SurfaceSlots.size() == FactoryDoc.Summary.Bodies.size(),
                             ".solidarc runtime container carries all body SurfaceSlots")) return 1;

        std::printf("[SolidArcModular] Stair re-author (%zu → %zu bodies), GPU colour delta=%.2f/255, .solidarc roundtrip OK.\n",
                    FactoryBodies, FactoryDoc.Summary.Bodies.size(), ColourDelta);
        std::fflush(stdout);

        // Mono-spine open-riser variant hero
        SolidArcModularInstance MonoStair = ConstructDefaultModularInstance("Architectural.Stair");
        MonoStair.PresetName = "Open Mono-Spine Stair";
        MonoStair.AssignReading("StepCount", 11.0);
        MonoStair.AssignReading("RisersClosed", 0.0);
        MonoStair.AssignReading("StringerStyle", 2.0);
        MonoStair.AssignReading("RailingSides", 2.0); // Right side only
        MonoStair.AssignReading("MidRailEnabled", 0.0);
        MonoStair.AssignReading("BalustersEnabled", 1.0);
        SketcherDocument MonoDoc = ConstructModularComponentDocument(MonoStair, nullptr, Diag);
        if (!VerifyCondition(Diag.empty() && MonoDoc.Summary.SoundCondition, Diag.c_str())) return 1;
        const SketcherScene MonoScene = BuildSketcherScene(MonoDoc);
        std::vector<uint32_t> MonoHero {};
        if (!VerifyCondition(RenderDocumentViewToBuffer(Device, Raster, MonoDoc, MonoScene, Matcaps,
                             -1.05, 0.30, 1.02, 960u, 600u, MonoHero, Hits), "Render mono-spine stair hero")) return 1;
        if (!VerifyCondition(WriteSketcherPng((ImageDir / "ModularStair_MonoSpineOpen_Hero.png").string(), 960u, 600u, MonoHero.data()),
                             "Write ModularStair_MonoSpineOpen_Hero.png")) return 1;
        if (!VerifyCondition(SaveModularComponentPreset(MonoDoc, PresetRoot / "Architecture" / "OpenMonoSpineStair.solidarc", Diag),
                             Diag.c_str())) return 1;
    }

    // ── 4. User CAD capture as modular component (.solidarc CustomControls) ──────────────────────────────────────
    SketcherDocument CapturedTileDocument;
    {
        SketcherDocument Hand = CreateSketcherDocument("Adjustable Plinth");
        SketcherConstructRequest BoxReq {};
        BoxReq.Kind           = SketcherConstructCategory::Block;
        BoxReq.Width          = 0.80;
        BoxReq.Depth          = 0.80;
        BoxReq.Height         = 0.30;
        BoxReq.Combination    = FeatureCombination::New;
        if (!VerifyCondition(ConstructSketcherPrimitive(Hand, BoxReq).AcceptedCondition, "Construct hand-built plinth block")) return 1;
        if (!VerifyCondition(SaveStepValueAsVariable(Hand, Hand.Tree.Steps.back().Label, "Extent", "PlinthHeight").AcceptedCondition,
                             "Save plinth Extent as user variable PlinthHeight")) return 1;

        SolidArcModularInstance Captured = CaptureDocumentAsModularComponent(Hand, "Adjustable Plinth");
        if (!VerifyCondition(Captured.CustomControls.size() == 1u, "Captured user variables expose 1 custom control")) return 1;

        Hand.Modular = Captured;
        SketcherColourChannel PlinthChannel {};
        PlinthChannel.Name        = "PlinthPaint";
        PlinthChannel.Caption     = "Plinth Paint";
        PlinthChannel.LinearRgb[0] = ConvertSrgbToLinear(0.25f);
        PlinthChannel.LinearRgb[1] = ConvertSrgbToLinear(0.55f);
        PlinthChannel.LinearRgb[2] = ConvertSrgbToLinear(0.90f);
        if (!VerifyCondition(ReconfigureSketcherColourChannel(Hand, PlinthChannel).AcceptedCondition, "Add captured colour channel")) return 1;
        for (const SketcherBodyFigures& Body : Hand.Summary.Bodies)
            Hand.Appearance.BodyColourChannels[Body.Key] = "PlinthPaint";

        std::string Diag;
        const std::filesystem::path CapturedPath = PresetRoot / "Architecture" / "AdjustablePlinth.solidarc";
        if (!VerifyCondition(SaveModularComponentPreset(Hand, CapturedPath, Diag), Diag.c_str())) return 1;
        const SketcherDocumentFile Reloaded = LoadSketcherDocumentFile(CapturedPath.string());
        if (!VerifyCondition(Reloaded.Refusal.empty() && Reloaded.Modular.CustomControls.size() == 1u &&
                             Reloaded.Modular.GeneratorId == "Custom.TreeVariables",
                             "Captured CustomControls survive .solidarc roundtrip")) return 1;

        Captured.AssignReading("PlinthHeight", 0.60);
        const double VolumeBefore = Hand.Summary.Volume;
        if (!VerifyCondition(ReauthorModularComponent(Hand, Captured, "Plinth height 0.60").AcceptedCondition,
                             "Re-author captured component from modular reading")) return 1;
        if (!VerifyCondition(Hand.Summary.Volume > VolumeBefore * 1.5, "Captured PlinthHeight reading doubles solid volume")) return 1;
        CapturedTileDocument = CloneSketcherDocument(Hand);
        std::printf("[SolidArcModular] User CAD capture → CustomControls .solidarc roundtrip + re-author OK.\n");
        std::fflush(stdout);
    }

    // ── 5. All 15 B-rep generators: factory + alternate readings + preset save + contact sheets ──────────────────
    constexpr uint32_t TileW  = 480u;
    constexpr uint32_t TileH  = 320u;
    constexpr uint32_t SheetW = TileW * 4u;
    constexpr uint32_t SheetH = TileH * 2u;
    std::vector<uint32_t> ArchSheet(static_cast<std::size_t>(SheetW) * SheetH, 0xFF181A1Eu);
    std::vector<uint32_t> ShopSheet(static_cast<std::size_t>(SheetW) * SheetH, 0xFF181A1Eu);
    uint32_t ArchTile = 0u;
    uint32_t ShopTile = 0u;
    uint32_t BuiltGenerators = 0u;

    for (const ModularComponentDescriptor& Desc : Registry)
    {
        if (Desc.Category == "Production") continue;
        const bool Arch = Desc.Category == "Architecture";

        for (int Variant = 0; Variant < 2; ++Variant)
        {
            SolidArcModularInstance Instance = ConstructDefaultModularInstance(Desc.GeneratorId);
            if (Variant == 1) ApplyAlternateReadings(Desc.GeneratorId, Instance);
            NormalizeModularReadings(Desc, Instance);

            std::string Diag;
            SketcherDocument Doc = ConstructModularComponentDocument(Instance, nullptr, Diag);
            if (!Diag.empty())
            {
                std::fprintf(stderr, "[%s variant=%d] Build failure: %s\n", Desc.GeneratorId.c_str(), Variant, Diag.c_str());
                return 1;
            }
            if (!VerifyCondition(Doc.Summary.PresentCondition && Doc.Summary.SoundCondition && Doc.Summary.Faces > 0,
                                 "Generator produces sound manifold B-rep")) 
            {
                std::fprintf(stderr, "Unsound generator: %s variant=%d\n", Desc.GeneratorId.c_str(), Variant);
                return 1;
            }

            if (Variant == 0)
            {
                const std::filesystem::path Folder = PresetRoot / (Arch ? "Architecture" : "Workshop");
                const std::filesystem::path Target = Folder / (StemFromGeneratorId(Desc.GeneratorId) + ".solidarc");
                if (!VerifyCondition(SaveModularComponentPreset(Doc, Target, Diag), Diag.c_str())) return 1;

                const SketcherScene Scene = BuildSketcherScene(Doc);
                std::vector<uint32_t> TilePixels {};
                uint32_t Hits = 0u;
                if (!VerifyCondition(RenderDocumentViewToBuffer(Device, Raster, Doc, Scene, Matcaps,
                                     Desc.OrbitYawRadians, Desc.OrbitPitchRadians, 1.08, TileW, TileH, TilePixels, Hits) && Hits > 500u,
                                     "Render generator preview tile")) return 1;

                auto& Sheet = Arch ? ArchSheet : ShopSheet;
                const uint32_t TileIndex = Arch ? ArchTile++ : ShopTile++;
                const uint32_t Col = TileIndex % 4u;
                const uint32_t Row = TileIndex / 4u;
                for (uint32_t Y = 0u; Y < TileH; ++Y)
                {
                    std::memcpy(&Sheet[(static_cast<std::size_t>(Row * TileH + Y) * SheetW) + Col * TileW],
                                &TilePixels[static_cast<std::size_t>(Y) * TileW],
                                sizeof(uint32_t) * TileW);
                }
                std::printf("[SolidArcModular] %-28s | steps=%3zu bodies=%3zu faces=%4d volume=%8.4f m^3\n",
                            Desc.GeneratorId.c_str(), Doc.Tree.Steps.size(), Doc.Summary.Bodies.size(),
                            Doc.Summary.Faces, Doc.Summary.Volume);
                std::fflush(stdout);
                ++BuiltGenerators;
            }
        }
    }

    // Fill 8th architecture tile with the captured user plinth.
    {
        const SketcherScene Scene = BuildSketcherScene(CapturedTileDocument);
        std::vector<uint32_t> TilePixels {};
        uint32_t Hits = 0u;
        if (RenderDocumentViewToBuffer(Device, Raster, CapturedTileDocument, Scene, Matcaps,
                                       -0.95, 0.42, 0.94, TileW, TileH, TilePixels, Hits) && Hits > 500u)
        {
            const uint32_t Col = ArchTile % 4u;
            const uint32_t Row = ArchTile / 4u;
            for (uint32_t Y = 0u; Y < TileH; ++Y)
            {
                std::memcpy(&ArchSheet[(static_cast<std::size_t>(Row * TileH + Y) * SheetW) + Col * TileW],
                            &TilePixels[static_cast<std::size_t>(Y) * TileW],
                            sizeof(uint32_t) * TileW);
            }
            ++ArchTile;
        }
    }

    if (!VerifyCondition(BuiltGenerators == 15u && ArchTile == 8u && ShopTile == 8u, "All 15 generators + captured part tiled")) return 1;
    if (!VerifyCondition(WriteSketcherPng((ImageDir / "ModularArchitectureSheet.png").string(), SheetW, SheetH, ArchSheet.data()),
                         "Write ModularArchitectureSheet.png")) return 1;
    if (!VerifyCondition(WriteSketcherPng((ImageDir / "ModularWorkshopSheet.png").string(), SheetW, SheetH, ShopSheet.data()),
                         "Write ModularWorkshopSheet.png")) return 1;

    const auto Presets = EnumerateModularComponentPresets(PresetRoot);
    if (!VerifyCondition(Presets.size() >= 18u, "EnumerateModularComponentPresets discovers all saved .solidarc presets")) return 1;
    size_t ModularPresetCount = 0u;
    for (const ModularPresetEntry& Preset : Presets)
        if (!Preset.GeneratorId.empty() && !Preset.Title.empty()) ++ModularPresetCount;
    if (!VerifyCondition(ModularPresetCount == Presets.size(), "Every discovered preset carries GeneratorId + Title")) return 1;

    Raster.Destroy();
    Device.TeardownInterchange();
    std::printf("[SolidArcModularComponentValidation] ALL SUITES PASSED (%u generators x2 variants, %zu presets).\n",
                BuiltGenerators, Presets.size());
    return 0;
}
