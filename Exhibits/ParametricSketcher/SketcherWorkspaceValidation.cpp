/*============================================================================================================================================
                                                    SKETCHERWORKSPACEVALIDATION.CPP
============================================================================================================================================*/
// 🧩 End-to-end validation of SketcherWorkspaceHost (docked Outliner/Viewport/DrawingSheet/Construct/Inspector + Vulkan B-rep + SVG icons + ProjectBrowser capability)

#include "Engine/Components/Appearance/ThemeRepository.h"
#include "Engine/Components/Appearance/TypographyRepository.h"
#include "Engine/Components/Controls/ControlAppearance.h"
#include "Engine/Components/Docking/WorkspaceDockContainer.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Engine/Input/ImGuiInputAdapter.h"
#include "Engine/Input/InputExchange.h"
#include "Engine/Input/InputExtension.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SketcherDocument.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SketcherImagePlane.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcModularComponent.h"
#include "Exhibits/SoftwareCanvasRasterizer.h"
#include "Engine/Workspaces/ParametricSketcher/Interface/SketcherIcons.h"
#include "Engine/Workspaces/ParametricSketcher/Interface/SketcherProjectBrowser.h"
#include "Engine/Workspaces/ParametricSketcher/Interface/SketcherStyleSheet.h"
#include "Engine/Workspaces/ParametricSketcher/Interface/SketcherWorkspaceHost.h"
#include "Engine/Workspaces/WorkspaceCapabilityRegister.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#ifndef FRONTIER_REPO_ROOT_DIR
#define FRONTIER_REPO_ROOT_DIR "."
#endif

#ifndef FRONTIER_COMPILED_SHADER_DIR
#define FRONTIER_COMPILED_SHADER_DIR "CompiledShaders"
#endif

namespace
{

using namespace Frontier;
using namespace Frontier::Workspaces;
using namespace Frontier::Workspaces::Sketcher;

bool VerifyCheck(bool Condition, const char* Message) noexcept
{
    if (!Condition)
    {
        std::fprintf(stderr, "[SketcherWorkspaceValidation] FAILED: %s\n", Message);
        return false;
    }
    return true;
}

std::filesystem::path ResolveShaderDir(const std::filesystem::path& RepoRoot)
{
    if (const char* Env = std::getenv("FRONTIER_COMPILED_SHADER_DIR"))
    {
        if (*Env != '\0' && std::filesystem::exists(std::filesystem::path(Env) / "SketcherSurface.frag.spv"))
        {
            return std::filesystem::path(Env);
        }
    }
    if (std::filesystem::exists(std::filesystem::path(FRONTIER_COMPILED_SHADER_DIR) / "SketcherSurface.frag.spv"))
    {
        return std::filesystem::path(FRONTIER_COMPILED_SHADER_DIR);
    }
    return RepoRoot / "Build/CompiledShaders";
}

} // namespace

int main()
{
    uint32_t Passed = 0u;
    const std::filesystem::path RepoRoot = std::filesystem::path(FRONTIER_REPO_ROOT_DIR);

    // 1. Verify WorkspaceCapabilityRegister routes .solidarc and .step files to SketcherWorkspace first
    {
        WorkspaceCapabilityRegister Register {};
        const auto SolidArcCaps = Register.QueryPermittedForPath("Bracket.solidarc");
        const auto StepCaps     = Register.QueryPermittedForPath("Housing.step");
        if (!VerifyCheck(!SolidArcCaps.empty() && SolidArcCaps.front().Target == HostWorkspaceTarget::SketcherWorkspace,
                         ".solidarc routes to SketcherWorkspace") ||
            !VerifyCheck(!StepCaps.empty() && StepCaps.front().Target == HostWorkspaceTarget::SketcherWorkspace,
                         ".step routes to SketcherWorkspace"))
        {
            return 1;
        }
        ++Passed;
    }

    // 2. Verify all 66 SVG icons exist on disk
    {
        size_t SvgCount = 0u;
        const std::filesystem::path IconDir = RepoRoot / "EngineContent/Icons/Sketcher";
        if (std::filesystem::exists(IconDir))
        {
            for (const auto& Entry : std::filesystem::directory_iterator(IconDir))
            {
                if (Entry.is_regular_file() && Entry.path().extension() == ".svg")
                {
                    ++SvgCount;
                }
            }
        }
        if (!VerifyCheck(SvgCount == static_cast<size_t>(IconSymbol::Count), "All 66 Sketcher SVG icons present"))
        {
            return 1;
        }
        ++Passed;
    }

    // 3. Initialize VulkanInterchange + ImGui + HeadlessWorkspaceDockContainer + SketcherWorkspaceHost
    GeometricRaster::VulkanInterchange Device {};
    std::string VkDiag {};
    bool HasVulkan = Device.InitializeInterchange(RepoRoot, &VkDiag);
    if (!HasVulkan)
    {
#if defined(_WIN32)
        std::printf("[SKIP] No Vulkan ICD available on headless Windows runner (%s); running host/ImGui/CAD checks without GPU raster.\n", VkDiag.c_str());
#else
        std::fprintf(stderr, "[SketcherWorkspaceValidation] FAILED: VulkanInterchange initialization: %s\n", VkDiag.c_str());
        return 1;
#endif
    }

    ImGuiContext* Gui = ImGui::CreateContext();
    ImGui::SetCurrentContext(Gui);
    ImGuiIO& Io = ImGui::GetIO();
    Io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    Io.DisplaySize = ImVec2(1440.0f, 900.0f);
    Io.DeltaTime   = 1.0f / 60.0f;
    Io.IniFilename = nullptr;

    TypographyRepository Typefaces {};
    (void)Typefaces.LoadRepository(RepoRoot / "EngineContent/FontsArchives");
    TypographyRepository::AssignCurrent(&Typefaces);
    if (ImFont* DefaultFace = Typefaces.QueryFont(0u, FontWeightClass::Regular))
    {
        Io.FontDefault = DefaultFace;
    }
    unsigned char* FontPixels = nullptr;
    int FontW = 0, FontH = 0;
    Io.Fonts->GetTexDataAsRGBA32(&FontPixels, &FontW, &FontH);

    ThemeRepository Theme {};
    Theme.ConfigureTheme(ThemePreset::Dark);
    Theme.ConfigureAccent(AccentPreset::Blue);
    ControlAppearance::ConfigureTheme(Theme);

    Components::HeadlessWorkspaceDockContainer Dock {};
    if (!VerifyCheck(Dock.Initialize(Windowing::WindowConfigurationDescriptor::ConstructApplicationWindow("Sketcher Validation", 1440u, 900u)),
                     "HeadlessWorkspaceDockContainer initialization"))
    {
        ImGui::DestroyContext(Gui);
        return 1;
    }
    Components::ConfigureImGuiWorkspaceStyle(Dock.ActiveTabMetrics());
    Components::ConfigureImGuiWorkspaceTheme(Dock.ActiveTabMetrics(), Theme);

    SketcherWorkspaceHost Host {};
    std::string HostDiag {};
    const std::filesystem::path ShaderDir = ResolveShaderDir(RepoRoot);
    if (!VerifyCheck(Host.Initialize(HasVulkan ? &Device : nullptr, ShaderDir, RepoRoot / "EngineContent/Icons", {}, &HostDiag),
                     "SketcherWorkspaceHost initialization"))
    {
        std::fprintf(stderr, "Host diag: %s\n", HostDiag.c_str());
        Dock.Finalize();
        ImGui::DestroyContext(Gui);
        return 1;
    }
    Host.AccessState().WelcomeOpen = false;
    Host.RegisterDockPanes(Dock);
    if (!VerifyCheck(Host.QueryRegisteredTabCount() == 5u, "5 dockable Sketcher panes registered"))
    {
        Host.Finalize();
        Dock.Finalize();
        ImGui::DestroyContext(Gui);
        return 1;
    }
    ++Passed;

    // 4. Build a Block - Cylinder cut solid inside the host document and step 2 docked ImGui frames
    {
        auto& Doc = Host.AccessState().Document;
        SketcherConstructRequest BoxReq {};
        BoxReq.Kind     = SketcherConstructCategory::Block;
        BoxReq.Position = { -1.2, -0.9, -0.6 };
        BoxReq.Width    = 2.4;
        BoxReq.Depth    = 1.8;
        BoxReq.Height   = 1.2;
        if (!VerifyCheck(ConstructSketcherPrimitive(Doc, BoxReq).AcceptedCondition, "Construct Block in host"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }

        SketcherDrawingRequest CircleReq {};
        CircleReq.Kind            = SketcherDrawingCategory::Circle;
        CircleReq.GridPlane       = 0;
        CircleReq.CentreCondition = true;
        CircleReq.FillCondition   = true;
        CircleReq.Points          = { { 0.0, 0.0 }, { 0.45, 0.0 } };
        if (!VerifyCheck(DrawSketcherSketch(Doc, CircleReq).AcceptedCondition, "Draw Circle sketch in host"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        const std::string SketchLabel = Doc.Tree.Steps.back().Label;
        if (!VerifyCheck(ExtrudeSketcherSketch(Doc, SketchLabel, 3.0, GeometrySpace::Parametric::FeatureCombination::Difference).AcceptedCondition,
                         "Extrude Difference cut in host"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }

        RefreshSketcherScene(Host.AccessState(), false);
        ConfigureSketcherStartupViews(Host.AccessState());
    }

    for (int FrameIdx = 0; FrameIdx < 2; ++FrameIdx)
    {
        ImGui::NewFrame();
        Host.BeginFrame(1.0 / 60.0);
        Dock.PresentWindowImGuiPanes(Components::HostWindowToken{ 0u });
        Host.EndFrame(1.0 / 60.0, true, true);
        ImGui::Render();
    }

    const auto& Scene = DisplayedSketcherScene(Host.InspectState());
    const ImDrawData* DrawData = ImGui::GetDrawData();
    if (!VerifyCheck(!Scene.Faces.empty() && !Scene.Edges.empty(), "Host scene populated with B-rep faces and edges") ||
        !VerifyCheck(DrawData != nullptr && DrawData->CmdListsCount > 0, "Docked ImGui draw lists generated"))
    {
        Host.Finalize();
        Dock.Finalize();
        ImGui::DestroyContext(Gui);
        return 1;
    }
    ++Passed;

    // 5. InputExchange -> InputExtension -> ImGuiInputAdapter validation (numpad keys, punctuation, no stuck modifiers, overlay shield)
    {
        Input::InputExtension InputExt {};
        InputExt.Initialize();
        uint64_t Ts = 1'000'000ull;

        auto EmitKey = [&](Input::InputLogicalKey Key, Input::ButtonTransitionCategory Transition, uint16_t Mods)
        {
            Input::InputSignalPacket Pkt {};
            Pkt.TimestampNanoseconds = (Ts += 100'000ull);
            Pkt.Category             = Input::InputSignalCategory::KeyboardKey;
            Pkt.LogicalKey           = Key;
            Pkt.Transition           = Transition;
            Pkt.ModifierBitmask      = Mods;
            (void)InputExt.IntakeHardwareSignal(Pkt);
        };

        InputExt.BeginTick();
        EmitKey(Input::InputLogicalKey::LeftControl, Input::ButtonTransitionCategory::Pressed, Input::InputModifierBits::Control);
        EmitKey(Input::InputLogicalKey::Keypad1, Input::ButtonTransitionCategory::Pressed, 0u);
        EmitKey(Input::InputLogicalKey::LeftBracket, Input::ButtonTransitionCategory::Pressed, 0u);
        EmitKey(Input::InputLogicalKey::KeypadAdd, Input::ButtonTransitionCategory::Pressed, 0u);
        EmitKey(Input::InputLogicalKey::Minus, Input::ButtonTransitionCategory::Pressed, 0u);
        (void)InputExt.TickExchange();
        Input::InputExtension::AssignActiveExtension(&InputExt);

        if (!VerifyCheck(InputExt.InspectEditorSnapshot().ControlHeld &&
                             InputExt.InspectEditorSnapshot().QueryKeyPressed(Input::InputLogicalKey::Keypad1, false) &&
                             InputExt.InspectEditorSnapshot().QueryKeyPressed(Input::InputLogicalKey::LeftBracket, false) &&
                             InputExt.InspectEditorSnapshot().QueryKeyPressed(Input::InputLogicalKey::KeypadAdd, false) &&
                             InputExt.InspectEditorSnapshot().QueryKeyPressed(Input::InputLogicalKey::Minus, false),
                         "InputExtension records Keypad1, LeftBracket, KeypadAdd, Minus, ControlHeld"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        const std::size_t Forwarded = Input::ImGuiInputAdapter::ForwardEditorExchangeToImGui(InputExt, Io);
        ImGui::NewFrame();
        if (!VerifyCheck(Forwarded == 5u, "ImGuiInputAdapter drained 5 editor packets") ||
            !VerifyCheck(Io.KeyCtrl, "ImGuiInputAdapter sets Io.KeyCtrl") ||
            !VerifyCheck(ImGui::IsKeyPressed(ImGuiKey_Keypad1, false), "ImGuiInputAdapter propagates Keypad1") ||
            !VerifyCheck(ImGui::IsKeyPressed(ImGuiKey_LeftBracket, false), "ImGuiInputAdapter propagates LeftBracket") ||
            !VerifyCheck(ImGui::IsKeyPressed(ImGuiKey_KeypadAdd, false), "ImGuiInputAdapter propagates KeypadAdd") ||
            !VerifyCheck(ImGui::IsKeyPressed(ImGuiKey_Minus, false), "ImGuiInputAdapter propagates Minus"))
        {
            ImGui::EndFrame();
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        ImGui::EndFrame();

        // Release LeftControl even when OS reports stale Control bit in ModifierBitmask: ControlHeld must clear cleanly
        InputExt.BeginTick();
        EmitKey(Input::InputLogicalKey::LeftControl, Input::ButtonTransitionCategory::Released, Input::InputModifierBits::Control);
        (void)InputExt.TickExchange();
        (void)Input::ImGuiInputAdapter::ForwardEditorExchangeToImGui(InputExt, Io);
        ImGui::NewFrame();
        if (!VerifyCheck(!InputExt.InspectEditorSnapshot().ControlHeld && !Io.KeyCtrl,
                         "Modifier release clears ControlHeld/KeyCtrl without sticking"))
        {
            ImGui::EndFrame();
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        ImGui::EndFrame();

        WorkspaceAppearance::AssignOverlayPointerShield(Rectangle2D { 10.0f, 10.0f, 120.0f, 80.0f });
        const bool BlockedInside  = WorkspaceAppearance::QueryOverlayPointerBlockedAt(Point2D { 40.0f, 40.0f });
        const bool ClearOutside   = !WorkspaceAppearance::QueryOverlayPointerBlockedAt(Point2D { 300.0f, 300.0f });
        WorkspaceAppearance::ClearOverlayPointerShield();
        Input::InputExtension::AssignActiveExtension(nullptr);
        if (!VerifyCheck(BlockedInside && ClearOutside, "WorkspaceAppearance overlay pointer shield blocks/passes properly"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        ++Passed;
    }

    // 6. CAD controls & UX: Ctrl+E menu, E last extrude mode, Ctrl+B bevel, C chamfer, G/R/S + .ImageSpace drop + Snap filter
    {
        auto StepHostedFrame = [&](auto&& InjectBeforeNewFrame)
        {
            InjectBeforeNewFrame();
            ImGui::NewFrame();
            Host.BeginFrame(1.0 / 60.0);
            Dock.PresentWindowImGuiPanes(Components::HostWindowToken{ 0u });
            Host.EndFrame(1.0 / 60.0, true, true);
            ImGui::Render();
        };

        auto& State = Host.AccessState();
        const size_t ResidentMatcapPreviews = std::count_if(State.Matcaps.Thumbnails.begin(), State.Matcaps.Thumbnails.end(), [](const auto& Texture) { return Texture && Texture->Pixels; });
        if (!VerifyCheck(!State.Scene.Faces.empty() && !State.Scene.Edges.empty(), "Scene has faces and edges for CAD controls") ||
            !VerifyCheck(ResidentMatcapPreviews == State.Matcaps.Library.Names.size() && ResidentMatcapPreviews >= 30,
                         "Material section has a baked preview texture for every MatCap"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }

        // Ctrl+E opens ExtrudeTypeContextMenu (without triggering Export)
        State.Document.Selection = {};
        State.Document.Selection.Faces = { State.Scene.Faces.front().Name };
        if (!VerifyCheck(!ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel),
                         "No popup open before Ctrl+E"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        StepHostedFrame([&]()
        {
            Io.AddMousePosEvent(500.0f, 360.0f);
            Io.AddKeyEvent(ImGuiMod_Ctrl, true);
            Io.AddKeyEvent(ImGuiKey_E, true);
        });
        if (!VerifyCheck(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) &&
                             !State.ExtrudeMenuRequest &&
                             State.PopupRequest.empty(),
                         "Ctrl+E opens ExtrudeTypeContextMenu instead of Export"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_E, false);
            Io.AddKeyEvent(ImGuiMod_Ctrl, false);
            Io.AddKeyEvent(ImGuiKey_Escape, true);
        });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Escape, false); });
        if (!VerifyCheck(!ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel),
                         "Escape closes ExtrudeTypeContextMenu"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }

        // Set LastExtrudeMode = Symmetric and press E -> opens Extrude session with Symmetric mode
        State.Document.Selection.Faces = { State.Scene.Faces.front().Name };
        State.LastExtrudeMode = SketcherExtrudeMode::Symmetric;
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_E, true); });
        const bool ExtrudeOpened = State.Bevel.ActiveCondition &&
                                   State.Bevel.Verb == SketcherSessionVerb::Extrude &&
                                   State.Bevel.ExtrudeMode == SketcherExtrudeMode::Symmetric;
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_E, false); });
        if (!VerifyCheck(ExtrudeOpened, "E starts Extrude with LastExtrudeMode (Symmetric)"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Escape, true); });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Escape, false); });

        // Ctrl+B opens Bevel Fillet; C with edge selected opens Chamfer
        State.Document.Selection = {};
        State.Document.Selection.Edges = { State.Scene.Edges.front().Name };
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiMod_Ctrl, true);
            Io.AddKeyEvent(ImGuiKey_B, true);
        });
        const bool CtrlBFillet = State.Bevel.ActiveCondition &&
                                 State.Bevel.Verb == SketcherSessionVerb::Blend &&
                                 State.Bevel.Shape == GeometrySpace::Parametric::BlendProfile::Fillet;
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_B, false);
            Io.AddKeyEvent(ImGuiMod_Ctrl, false);
            Io.AddKeyEvent(ImGuiKey_Escape, true);
        });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Escape, false); });

        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_C, true); });
        const bool CChamfer = State.Bevel.ActiveCondition &&
                              State.Bevel.Verb == SketcherSessionVerb::Blend &&
                              State.Bevel.Shape == GeometrySpace::Parametric::BlendProfile::Chamfer;
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_C, false); });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Escape, true); });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Escape, false); });

        State.Document.Selection = {};
        State.Document.Selection.Vertices = { State.Scene.Vertices.front().Name };
        State.PickMode = SketcherPickMode::ControlPoint;
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_B, true); });
        const bool VertexBevel = State.Bevel.ActiveCondition && State.Bevel.VertexCondition
                              && State.Bevel.VertexNames.size() == 1 && State.Document.Selection.Edges.size() >= 2;
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_B, false); Io.AddKeyEvent(ImGuiKey_Escape, true); });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Escape, false); });
        const bool VertexSelectionRestored = !State.Bevel.ActiveCondition && State.Document.Selection.Edges.empty()
                                          && State.Document.Selection.Vertices.size() == 1;
        if (!VerifyCheck(CtrlBFillet && CChamfer, "Ctrl+B starts Fillet and C on edge starts Chamfer") ||
            !VerifyCheck(VertexBevel && VertexSelectionRestored, "B bevels selected body vertices and cancel restores their selection"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }

        // .ImageSpace drop intake + G (Move) transform on focused ImagePlane
        SketcherPicture DropPic {};
        DropPic.Width  = 2u;
        DropPic.Height = 2u;
        DropPic.Pixels.assign(2u * 2u * 4u, 220u);
        const std::filesystem::path DropPath =
            std::filesystem::temp_directory_path() / "SketcherWsDropRef.ImageSpace";
        std::string DropDiag {};
        if (!VerifyCheck(ExportSketcherPictureAsImageSpace(DropPic, DropPath, DropDiag, "WsDropPlane"),
                         "Create .ImageSpace drop fixture"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        const bool DroppedOk = Host.IntakeExternalFileDrop(DropPath.string(), &DropDiag);
        std::filesystem::remove(DropPath);
        if (!VerifyCheck(DroppedOk && State.Document.ImagePlanes.size() == 1u,
                         "IntakeExternalFileDrop adds .ImageSpace ImagePlane"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        const double OrigCornerX = State.Document.ImagePlanes[0].Corner.X;
        State.Document.Selection = {};
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_G, true); });
        const bool GrabStarted = State.Transform.ActiveCondition &&
                                 State.Transform.Verb == SketcherTransformVerb::Move &&
                                 State.Transform.TargetKind == SketcherTransformTarget::ImagePlanes;
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_G, false);
            Io.AddKeyEvent(ImGuiKey_X, true);
        });
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_X, false);
            Io.AddKeyEvent(ImGuiKey_0, true);
        });
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_0, false);
            Io.AddKeyEvent(ImGuiKey_Period, true);
        });
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_Period, false);
            Io.AddKeyEvent(ImGuiKey_5, true);
        });
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_5, false);
            Io.AddKeyEvent(ImGuiKey_Enter, true);
        });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Enter, false); });
        const double MovedCornerX = State.Document.ImagePlanes[0].Corner.X;
        if (!VerifyCheck(GrabStarted, "G starts Move transform on .ImageSpace ImagePlane") ||
            !VerifyCheck(std::abs((MovedCornerX - OrigCornerX) - 0.5) < 1.0e-5,
                         "G + X + 0.5 + Enter moves .ImageSpace plane by +0.5 m"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }

        // Verify R and S start Rotate & Scale sessions on body
        State.Document.Selection.Bodies = { State.Document.Summary.Bodies.front().Key };
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_R, true); });
        const bool RotateOk = State.Transform.ActiveCondition && State.Transform.Verb == SketcherTransformVerb::Rotate;
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_R, false);
            Io.AddKeyEvent(ImGuiKey_Escape, true);
        });
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_Escape, false);
            Io.AddKeyEvent(ImGuiKey_S, true);
        });
        const bool ScaleOk = State.Transform.ActiveCondition && State.Transform.Verb == SketcherTransformVerb::Scale;
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_S, false);
            Io.AddKeyEvent(ImGuiKey_Escape, true);
        });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Escape, false); });
        if (!VerifyCheck(RotateOk && ScaleOk, "R starts Rotate and S starts Scale on selected body"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }

        // Blender modal contract: pointer movement adjusts, LMB confirms, RMB cancels.
        State.Document.Selection = {};
        State.Document.Selection.Bodies = { State.Document.Summary.Bodies.front().Key };
        const uint64_t BeforeLmb = State.Document.Revision;
        StepHostedFrame([&]()
        {
            Io.AddMousePosEvent(620.0f, 360.0f);
            Io.AddKeyEvent(ImGuiKey_G, true);
        });
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_G, false);
            Io.AddMousePosEvent(680.0f, 360.0f);
        });
        StepHostedFrame([&]() { Io.AddMouseButtonEvent(ImGuiMouseButton_Left, true); });
        StepHostedFrame([&]() { Io.AddMouseButtonEvent(ImGuiMouseButton_Left, false); });
        const bool LmbConfirmed = !State.Transform.ActiveCondition && State.Document.Revision > BeforeLmb;

        const uint64_t BeforeRmb = State.Document.Revision;
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_G, true); });
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_G, false);
            Io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
        });
        StepHostedFrame([&]() { Io.AddMouseButtonEvent(ImGuiMouseButton_Right, false); });
        const bool RmbCancelled = !State.Transform.ActiveCondition && State.Document.Revision == BeforeRmb;

        // B follows free pointer motion immediately; no bevel-gizmo grab is required.
        State.Document.Selection = {};
        State.Document.Selection.Edges = { State.Scene.Edges.front().Name };
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_B, true); });
        const bool BevelPointerArmed = State.Bevel.ActiveCondition && !State.Bevel.PinnedCondition;
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_B, false);
            Io.AddMousePosEvent(600.0f, 360.0f);
        });
        StepHostedFrame([&]() { Io.AddMouseButtonEvent(ImGuiMouseButton_Right, true); });
        StepHostedFrame([&]() { Io.AddMouseButtonEvent(ImGuiMouseButton_Right, false); });
        const bool BevelRmbCancelled = !State.Bevel.ActiveCondition;

        if (!VerifyCheck(LmbConfirmed && RmbCancelled && BevelPointerArmed && BevelRmbCancelled,
                         "Blender gestures: B arms free-pointer bevel, LMB confirms, RMB cancels"))
        {
            std::fprintf(stderr, "LmbConfirmed=%d RmbCancelled=%d BevelPointerArmed=%d BevelCancelled=%d BeforeLmb=%llu BeforeRmb=%llu Revision=%llu\n",
                         LmbConfirmed ? 1 : 0, RmbCancelled ? 1 : 0,
                         BevelPointerArmed ? 1 : 0, BevelRmbCancelled ? 1 : 0,
                         static_cast<unsigned long long>(BeforeLmb), static_cast<unsigned long long>(BeforeRmb),
                         static_cast<unsigned long long>(State.Document.Revision));
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }

        // A completed bevel keeps the result selected and places the standard gizmo at the edited feature. Plain V is
        // deliberately unassigned (Point and variable bevel are chosen from UI controls instead).
        State.Document.Selection = {};
        State.Document.Selection.Edges = { State.Scene.Edges.front().Name };
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_B, true); });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_B, false); });
        State.Bevel.Size = 0.02;
        State.Bevel.PinnedCondition = true;
        std::snprintf(State.Bevel.SizeText.data(), State.Bevel.SizeText.size(), "0.02");
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Enter, true); });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Enter, false); });
        const bool BevelGizmoPlaced = !State.Bevel.ActiveCondition && State.Gizmo.OperationOriginCondition
                                   && State.Document.Selection.Bodies.size() == 1;
        const bool PersistentBevelActive = State.BevelControls.ActiveCondition
                                        && !State.BevelControls.StepLabel.empty()
                                        && State.BevelControls.Handles.size() >= 3u;
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_V, true); });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_V, false); });
        const bool VUnassigned = !State.Trim.ActiveCondition && !State.Bevel.ActiveCondition;

        // Verify F3 live per-operation & frame profiler toggle + recorded operation stats.
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_F3, true); });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_F3, false); });
        const bool ProfilerToggledOn = State.ProfilerShown && !State.Profile.OperationStats.empty();
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_F3, true); });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_F3, false); });
        const bool ProfilerToggledOff = !State.ProfilerShown;

        // Verify Snap Filter & ContextAwareSnap defaults and Shift+A Line drawing mode
        if (!VerifyCheck(BevelGizmoPlaced, "Completed bevel places the gizmo at the edited feature") ||
            !VerifyCheck(PersistentBevelActive, "Completed bevel keeps persistent blue + white variable-bevel controls active") ||
            !VerifyCheck(ProfilerToggledOn && ProfilerToggledOff, "F3 toggles live per-operation profiler HUD with recorded timings") ||
            !VerifyCheck(VUnassigned, "Plain V has no assigned tool hotkey") ||
            !VerifyCheck(State.Picker.Enabled && State.Picker.ContextAwareSnap && State.Picker.Filter.CurveEnabled && State.Picker.Filter.EndpointEnabled,
                         "Snap Filter & ContextAwareSnap enabled by default"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiMod_Shift, true);
            Io.AddKeyEvent(ImGuiKey_A, true);
        });
        const bool LineDrawingStarted = State.Drawing.ActiveCondition && State.Drawing.Kind == SketcherDrawingCategory::Line;
        const bool BevelControlsDismissedOnToolChange = !State.BevelControls.ActiveCondition;
        if (!VerifyCheck(BevelControlsDismissedOnToolChange, "Changing active tool dismisses persistent variable-bevel controls"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        const uint64_t BeforeLine = State.Document.Revision;
        StepHostedFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_A, false);
            Io.AddKeyEvent(ImGuiMod_Shift, false);
            Io.AddMousePosEvent(540.0f, 420.0f);
            Io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        });
        StepHostedFrame([&]() { Io.AddMouseButtonEvent(ImGuiMouseButton_Left, false); });
        StepHostedFrame([&]()
        {
            Io.AddMousePosEvent(660.0f, 420.0f);
            Io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        });
        StepHostedFrame([&]() { Io.AddMouseButtonEvent(ImGuiMouseButton_Left, false); });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Enter, true); });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Enter, false); });
        const bool LineToolRearmed = State.Document.Revision > BeforeLine && State.Drawing.ActiveCondition
                                  && State.Drawing.Kind == SketcherDrawingCategory::Line && State.Drawing.Points.empty();
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Escape, true); });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Escape, false); });

        // Empty viewport RMB opens Construct at the pointer (a drag remains viewport pan).
        State.Document.Selection = {};
        State.SketchPoints.Points.clear();
        StepHostedFrame([&]()
        {
            Io.AddMousePosEvent(620.0f, 360.0f);
            Io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
        });
        StepHostedFrame([&]() { Io.AddMouseButtonEvent(ImGuiMouseButton_Right, false); });
        const bool EmptyRmbConstruct = State.ConstructMenuRequest && State.ConstructMenuAtPointer
                                    && std::abs(State.ConstructMenuPointer[0] - 620.0f) < 0.5f
                                    && std::abs(State.ConstructMenuPointer[1] - 360.0f) < 0.5f;
        StepHostedFrame([&]() {});                                                           // Consume the request and open the popup
        State.ConstructSection = 3;
        State.ContextToolPage = 3;
        State.ContextToolSlide = 1.0f;
        StepHostedFrame([&]() {});
        const bool ContextToolOptions = State.ContextToolPage == 3 && State.ContextToolSlide < 1.0f;
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Escape, true); });
        StepHostedFrame([&]() { Io.AddKeyEvent(ImGuiKey_Escape, false); });
        if (!VerifyCheck(LineDrawingStarted, "Shift+A starts Line drawing session") ||
            !VerifyCheck(LineToolRearmed, "Completed Construct sketch keeps its drawing tool active") ||
            !VerifyCheck(EmptyRmbConstruct, "Empty viewport RMB requests Construct menu at pointer") ||
            !VerifyCheck(ContextToolOptions, "Context tool selection slides to options without closing the menu"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        ++Passed;
    }

    // 9. Typography weights (Regular vs Light, never Thin), Fullscreen viewport toggle, and Inspector zero-overflow bounds
    {
        auto& State = Host.AccessState();
        const auto& Faces = QuerySketcherTypefaces();
        bool TypographyWeightsValid = true;
        if (Typefaces.QueryGroupCount() > 0u)
        {
            const std::string RegName = Faces.Regular ? static_cast<ImFont*>(Faces.Regular)->GetDebugName() : "";
            const std::string LgtName = Faces.Light   ? static_cast<ImFont*>(Faces.Light)->GetDebugName()   : "";
            std::string RegLow = RegName;
            for (char& Ch : RegLow) Ch = static_cast<char>(std::tolower(static_cast<unsigned char>(Ch)));
            TypographyWeightsValid = (Faces.Regular != nullptr) && (Faces.Light != nullptr)
                                  && (RegLow.find("thin") == std::string::npos)
                                  && (RegLow.find("regular") != std::string::npos);
        }

        // Fullscreen viewport toggle expands ViewportRect to full display width and exits cleanly
        const float DockedWidth = State.ViewportRect[2];
        State.ViewportMaximizedEnabled = true;
        for (int F = 0; F < 2; ++F)
        {
            ImGui::NewFrame();
            Host.BeginFrame(1.0 / 60.0);
            Host.RenderFullscreenViewport(1440.0f, 900.0f);
            Host.EndFrame(1.0 / 60.0, true, true);
            ImGui::Render();
        }
        const bool FullscreenExpanded = Host.QueryViewportMaximized() && State.ViewportRect[2] >= 1400.0f && State.ViewportRect[2] > DockedWidth + 200.0f;
        State.ViewportMaximizedEnabled = false;
        for (int F = 0; F < 2; ++F)
        {
            ImGui::NewFrame();
            Host.BeginFrame(1.0 / 60.0);
            Dock.PresentWindowImGuiPanes(Components::HostWindowToken{ 0u });
            Host.EndFrame(1.0 / 60.0, true, true);
            ImGui::Render();
        }
        const bool FullscreenRestored = !Host.QueryViewportMaximized() && State.ViewportRect[2] < 1200.0f;

        // Inspector zero-overflow bounds check at 330 px width with focused reference surface + Opacity slider
        SketcherReferenceSurface MockRef {};
        MockRef.Name        = "Egoist";
        MockRef.SummaryNote = "Blender 5.02 · 44 parts · 240068 tris · 82 modifiers · 550 ms";
        MockRef.Opacity     = 0.85f;
        MockRef.VisibleCondition = true;
        State.Document.ReferenceSurfaces.push_back(MockRef);
        State.FocusedReference    = "Egoist";
        State.SurfaceTraceEnabled = false;
        State.InspectorTab        = SketcherInspectorTab::Geometry;
        const ImVec2 SavedDisplay = Io.DisplaySize;
        Io.DisplaySize = ImVec2(330.0f, 3600.0f);
        for (int F = 0; F < 2; ++F)
        {
            ImGui::NewFrame();
            Host.BeginFrame(1.0 / 60.0);
            ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
            ImGui::SetNextWindowSize(ImVec2(330.0f, 3600.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            if (ImGui::Begin("##ValidationInspector", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize))
                DrawSketcherInspectorPanel(State);
            ImGui::End();
            ImGui::PopStyleVar();
            Host.EndFrame(1.0 / 60.0, false, true);
            ImGui::Render();
        }
        Io.DisplaySize = SavedDisplay;
        const ImVec4* VisRect = State.Widgets.Find("RefVisible0");
        const ImVec4* NameRect = State.Widgets.Find("RefName0");
        const ImVec4* RemRect = State.Widgets.Find("RefRemove0");
        const ImVec4* SliderRect = State.Widgets.Find("RefOpacity");
        const bool InspectorBoundsClean = (VisRect != nullptr && NameRect != nullptr && RemRect != nullptr && SliderRect != nullptr)
                                       && (VisRect->z < NameRect->x)
                                       && (NameRect->z <= RemRect->x)
                                       && (RemRect->z <= 330.0f)
                                       && (SliderRect->z <= 330.0f)
                                       && (NameRect->z - NameRect->x >= 60.0f);
        State.Document.ReferenceSurfaces.pop_back();
        State.FocusedReference.clear();

        if (!VerifyCheck(TypographyWeightsValid, "Typography resolves Regular (400) + Light (300) without Thin fallback") ||
            !VerifyCheck(FullscreenExpanded && FullscreenRestored, "Fullscreen viewport button expands to full display and restores docked layout") ||
            !VerifyCheck(InspectorBoundsClean, "Inspector Reference toggle/name/remove row and Opacity slider stay strictly within 330 px"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        ++Passed;
    }

    // 10. In-app SolidArc Project Browser: PC folder navigation (no OS popup), .solidarc-only filter, project folder CAD previews,
    //     MatCap+B&W / B&W CAD / MatCap render modes, and opening .solidarc into SolidArc
    {
        auto& State = Host.AccessState();
        const std::filesystem::path SolidArcRoot = RepoRoot / "Content/SolidArc";
        const std::filesystem::path VehiclesDir  = SolidArcRoot / "Vehicles";
        if (std::filesystem::is_directory(VehiclesDir))
        {
            OpenSketcherProjectBrowser(State, SolidArcRoot);
            for (int F = 0; F < 2; ++F)
            {
                ImGui::NewFrame();
                Host.BeginFrame(1.0 / 60.0);
                Dock.PresentWindowImGuiPanes(Components::HostWindowToken{ 0u });
                Host.EndFrame(1.0 / 60.0, true, true);
                ImGui::Render();
            }
            const SketcherBrowserDiagnostic FolderDiag = InspectSketcherProjectBrowser(State);
            const bool FolderPreviewOk = FolderDiag.OpenCondition && FolderDiag.ProjectFolders >= 1u && FolderDiag.RenderedPreviews >= 1u;

            // Navigate into Content/Geometry/Vehicles/Blends — must show ZERO .blend files (strictly .solidarc + folders only!)
            bool StrictFilterOk = true;
            const std::filesystem::path BlendsDir = RepoRoot / "Content/Geometry/Vehicles/Blends";
            if (std::filesystem::is_directory(BlendsDir))
            {
                (void)NavigateSketcherProjectBrowser(State, BlendsDir);
                const SketcherBrowserDiagnostic BlendsDiag = InspectSketcherProjectBrowser(State);
                StrictFilterOk = (BlendsDiag.VisibleSolidArcs == 0u);
            }

            // Navigate into Vehicles, verify every on-disk .solidarc file appears and renders (budget: 4 thumbnails/frame)
            size_t ExpectedVehicleSolidArcs = 0u;
            for (const auto& Entry : std::filesystem::directory_iterator(VehiclesDir))
                if (Entry.is_regular_file() && Entry.path().extension() == ".solidarc") ++ExpectedVehicleSolidArcs;
            (void)NavigateSketcherProjectBrowser(State, VehiclesDir);
            ConfigureSketcherBrowserPreviewStyle(State, SketcherCadPreviewStyle::MatcapOverlay);
            SketcherBrowserDiagnostic VehDiag {};
            for (int F = 0; F < 16; ++F)
            {
                ImGui::NewFrame();
                Host.BeginFrame(1.0 / 60.0);
                Dock.PresentWindowImGuiPanes(Components::HostWindowToken{ 0u });
                Host.EndFrame(1.0 / 60.0, true, true);
                ImGui::Render();
                VehDiag = InspectSketcherProjectBrowser(State);
                if (VehDiag.VisibleSolidArcs >= ExpectedVehicleSolidArcs && VehDiag.RenderedPreviews >= ExpectedVehicleSolidArcs) break;
            }

            std::vector<uint8_t> MatcapBwRgba {}, PureBwRgba {}, PureMatcapRgba {};
            const std::filesystem::path EgoistPath = VehiclesDir / "Egoist.solidarc";
            const bool RenderOk = RenderSolidArcCadPreviewRgba(EgoistPath, SketcherCadPreviewStyle::MatcapOverlay, 160u, 100u, true, false, -0.68f, 0.42f, 1.0f, MatcapBwRgba)
                               && RenderSolidArcCadPreviewRgba(EgoistPath, SketcherCadPreviewStyle::DraftingBw,    160u, 100u, true, false, -0.68f, 0.42f, 1.0f, PureBwRgba)
                               && RenderSolidArcCadPreviewRgba(EgoistPath, SketcherCadPreviewStyle::MatcapStudio,  160u, 100u, true, false, -0.68f, 0.42f, 1.0f, PureMatcapRgba)
                               && (MatcapBwRgba != PureBwRgba)
                               && (MatcapBwRgba != PureMatcapRgba);

            const bool SelectOpenOk = SelectSketcherBrowserEntry(State, EgoistPath)
                                   && ActivateSketcherBrowserSelection(State)
                                   && !State.ProjectBrowserOpen
                                   && !State.Document.ReferenceSurfaces.empty();

            if (!VerifyCheck(FolderPreviewOk, "Project folder containing .solidarc renders live CAD preview") ||
                !VerifyCheck(StrictFilterOk, "Browser hides non-.solidarc files (.blend/etc.) while allowing folder navigation") ||
                !VerifyCheck(ExpectedVehicleSolidArcs >= 1u && VehDiag.VisibleSolidArcs >= ExpectedVehicleSolidArcs && VehDiag.RenderedPreviews >= ExpectedVehicleSolidArcs, "Vehicles directory lists & previews all .solidarc files") ||
                !VerifyCheck(RenderOk, "CAD preview renderer produces distinct MatCap+B&W, B&W CAD, and MatCap outputs") ||
                !VerifyCheck(SelectOpenOk, "Activating a .solidarc file opens it into SolidArc and closes the browser"))
            {
                Host.Finalize();
                Dock.Finalize();
                ImGui::DestroyContext(Gui);
                return 1;
            }
        }
        ++Passed;
    }

    // 11. Blender-style GG vertex slide, rail switching, C unclamp, Mode 2 GG edge slide, and Mode 1 B-Rep vertex priority over consumed sketch
    {
        auto& State = Host.AccessState();
        auto StepFrame = [&](auto&& Inject)
        {
            Inject();
            ImGui::NewFrame();
            Host.BeginFrame(1.0 / 60.0);
            Dock.PresentWindowImGuiPanes(Components::HostWindowToken{ 0u });
            Host.EndFrame(1.0 / 60.0, true, true);
            ImGui::Render();
        };

        // Build a fresh document with a consumed sketch extruded into a box so sketch points & B-Rep vertices share Z = 0 corners.
        State.Document = CreateSketcherDocument("VertexSlideWs");
        SketcherDrawingRequest BaseRect {};
        BaseRect.Kind            = SketcherDrawingCategory::Rectangle;
        BaseRect.GridPlane       = 0;
        BaseRect.ClosedCondition = true;
        BaseRect.FillCondition   = true;
        BaseRect.Points          = { { -1.0, -0.8 }, { 1.0, 0.8 } };
        (void)DrawSketcherSketch(State.Document, BaseRect);
        const std::string RectLabel = State.Document.Tree.Steps.back().Label;
        (void)ExtrudeSketcherSketch(State.Document, RectLabel, 1.2, GeometrySpace::Parametric::FeatureCombination::New);
        RefreshSketcherScene(State, false);
        FitOrbitCamera(State.Camera, State.Scene.BoundsLow, State.Scene.BoundsHigh);
        State.PickMode           = SketcherPickMode::ControlPoint;
        State.FocusedStep        = {};
        State.Document.Selection = {};
        State.SketchPoints       = {};
        StepFrame([&]() {});
        StepFrame([&]() {});

        // Pick a visible B-Rep vertex at Z = 0 (coincident with the consumed rectangle sketch!) via recorded BodyVertex widget
        int    ChosenVertIdx = -1;
        ImVec4 VertBox {};
        for (size_t VIdx = 0; VIdx < State.Scene.Vertices.size(); ++VIdx)
        {
            if (std::abs(State.Scene.Vertices[VIdx].Position[2]) > 1.0e-4) continue;
            if (const ImVec4* Box = State.Widgets.Find("BodyVertex" + std::to_string(VIdx)))
            {
                VertBox       = *Box;
                ChosenVertIdx = int(VIdx);
                break;
            }
        }
        const float ClickX = 0.5f * (VertBox.x + VertBox.z);
        const float ClickY = 0.5f * (VertBox.y + VertBox.w);
        StepFrame([&]() { Io.AddMousePosEvent(ClickX, ClickY); });
        StepFrame([&]() { Io.AddMouseButtonEvent(ImGuiMouseButton_Left, true); });
        StepFrame([&]() { Io.AddMouseButtonEvent(ImGuiMouseButton_Left, false); });
        StepFrame([&]() {});

        const bool PickedBodyVertOverConsumedSketch =
            ChosenVertIdx >= 0 &&
            State.Document.Selection.Vertices.size() == 1u &&
            State.SketchPoints.Points.empty() &&
            State.Gizmo.Target == SketcherGizmoTarget::Shape &&
            State.Gizmo.VertexCondition;

        // Press G -> free Move with 3 incident slide rails; press G again (GG) -> enters SlideCondition!
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_G, true); });
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_G, false); });
        const bool FirstGHasRails = State.Transform.ActiveCondition && !State.Transform.SlideCondition &&
                                    State.Transform.SlideRails.size() == 3u;

        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_G, true); });
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_G, false); });
        const bool SecondGEntersSlide = State.Transform.ActiveCondition && State.Transform.SlideCondition;

        // Move cursor along the first rail's actual screen direction: 40% along -> (0, 1), then 250% along -> clamped < 1.0, then C -> > 1.0!
        // Probe a tiny step to see each rail's screen vector, or compute from two screen steps:
        // Try 4 cardinal diagonals to find one that advances strongly (> 0.25) along an incident rail:
        float BestDx = 60.0f, BestDy = 0.0f;
        double BestProbe = -1.0;
        for (const auto& Dir : std::array<std::pair<float, float>, 4>{{ { 80.0f, -30.0f }, { -80.0f, -30.0f }, { 80.0f, 30.0f }, { -80.0f, 30.0f } }})
        {
            StepFrame([&]() { Io.AddMousePosEvent(ClickX + Dir.first, ClickY + Dir.second); });
            if (State.Transform.SlideFactor > BestProbe)
            {
                BestProbe = State.Transform.SlideFactor;
                BestDx    = Dir.first;
                BestDy    = Dir.second;
            }
        }
        StepFrame([&]() { Io.AddMousePosEvent(ClickX + BestDx, ClickY + BestDy); });
        const int    FirstRail   = State.Transform.ActiveSlideRail;
        const double FirstFactor = State.Transform.SlideFactor;
        bool CollinearOnRail = false;
        if (FirstRail >= 0 && FirstRail < int(State.Transform.SlideRails.size()))
        {
            const SketcherSlideRail& R = State.Transform.SlideRails[size_t(FirstRail)];
            const GeometrySpace::Parametric::Vector3 Expected = R.Origin + (R.Target - R.Origin) * FirstFactor;
            CollinearOnRail = GeometrySpace::Parametric::Distance(State.Transform.DisplayPivot, Expected) < 1.0e-5;
        }

        // Move 12x along that exact rail screen direction to confirm default clamping (< 1.0), then press C to unclamp (> 1.0), then C again
        StepFrame([&]() { Io.AddMousePosEvent(ClickX + BestDx * 12.0f, ClickY + BestDy * 12.0f); });
        const double ClampedFar = State.Transform.SlideFactor;
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_C, true); });
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_C, false); });
        const double UnclampedFar = State.Transform.SlideFactor;
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_C, true); });
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_C, false); });

        // Move cursor back to the moderate offset along that rail and commit with Enter
        const uint64_t RevBeforeSlide = State.Document.Revision;
        StepFrame([&]() { Io.AddMousePosEvent(ClickX + BestDx * 0.5f, ClickY + BestDy * 0.5f); });
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_Enter, true); });
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_Enter, false); });
        RefreshSketcherScene(State, false);
        const bool VertexSlideCommitted = !State.Transform.ActiveCondition &&
                                          State.Document.Revision > RevBeforeSlide &&
                                          State.Document.Summary.SoundCondition &&
                                          !State.Scene.Edges.empty();

        // Mode 2 GG Edge Slide: select an edge, press G then G, slide, and commit
        State.PickMode = SketcherPickMode::Edge;
        State.Document.Selection = {};
        State.Document.Selection.Edges = { State.Scene.Edges.front().Name };
        StepFrame([&]() { Io.AddMousePosEvent(620.0f, 360.0f); });
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_G, true); });
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_G, false); });
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_G, true); });
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_G, false); });
        const bool EdgeSlideActive = State.Transform.ActiveCondition && State.Transform.SlideCondition &&
                                     !State.Transform.SlideRails.empty() && State.Transform.SlideRails.front().EdgePair;
        const uint64_t RevBeforeEdgeSlide = State.Document.Revision;
        for (const auto& Dir : std::array<std::pair<float, float>, 4>{{ { 55.0f, -25.0f }, { -55.0f, -25.0f }, { 55.0f, 25.0f }, { -55.0f, 25.0f } }})
        {
            StepFrame([&]() { Io.AddMousePosEvent(620.0f + Dir.first, 360.0f + Dir.second); });
            if (State.Transform.SlideFactor > 0.05) break;
        }
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_Enter, true); });
        StepFrame([&]() { Io.AddKeyEvent(ImGuiKey_Enter, false); });
        RefreshSketcherScene(State, false);
        const bool EdgeSlideCommitted = !State.Transform.ActiveCondition &&
                                        State.Document.Revision > RevBeforeEdgeSlide &&
                                        State.Document.Summary.SoundCondition;

        if (!VerifyCheck(PickedBodyVertOverConsumedSketch, "Mode 1 click picks 3D B-Rep vertex over coincident consumed sketch point") ||
            !VerifyCheck(FirstGHasRails && SecondGEntersSlide, "Pressing G then G (GG) enters incident-edge Vertex Slide mode") ||
            !VerifyCheck(CollinearOnRail && ClampedFar > 0.0 && ClampedFar < 1.0 && UnclampedFar > 1.0,
                         "GG slides collinearly along incident edge, clamps within (0, 1), and C unclamps past 1.0") ||
            !VerifyCheck(VertexSlideCommitted, "GG Vertex Slide commits a sound B-Rep reshape") ||
            !VerifyCheck(EdgeSlideActive && EdgeSlideCommitted, "Mode 2 GG Edge Slide slides edge along side rails and commits"))
        {
            Host.Finalize();
            Dock.Finalize();
            ImGui::DestroyContext(Gui);
            return 1;
        }
        ++Passed;
    }

    // 11. Modular procedural component Inspector: tab click, generator instantiate, gated toggle + undo, colour channels & UI captures
    {
        auto& State = Host.AccessState();
        auto StepModFrame = [&](auto&& InjectBeforeNewFrame)
        {
            InjectBeforeNewFrame();
            ImGui::NewFrame();
            Host.BeginFrame(1.0 / 60.0);
            Dock.PresentWindowImGuiPanes(Components::HostWindowToken{ 0u });
            Host.EndFrame(1.0 / 60.0, true, true);
            ImGui::Render();
        };

        auto ClickWidget = [&](const std::string& Key) -> bool
        {
            for (int Attempt = 0; Attempt < 30; ++Attempt)
            {
                const ImVec4* Rect = State.Widgets.Find(Key);
                if (Rect && !State.Widgets.ClippedCondition(Key) && State.Widgets.SettledCondition(Key))
                {
                    const float X = 0.5f * (Rect->x + Rect->z);
                    const float Y = 0.5f * (Rect->y + Rect->w);
                    StepModFrame([&]() { Io.AddMousePosEvent(X, Y); });
                    StepModFrame([&]() { Io.AddMouseButtonEvent(ImGuiMouseButton_Left, true); });
                    StepModFrame([&]() { Io.AddMouseButtonEvent(ImGuiMouseButton_Left, false); });
                    StepModFrame([]() {});
                    return true;
                }
                if (Rect) State.Widgets.RequestReveal(Key);
                StepModFrame([]() {});
            }
            return false;
        };

        State.InspectorTab = SketcherInspectorTab::Geometry;
        StepModFrame([]() {});
        const char* TabKeys[5] = { "InspectorGeometry", "InspectorTransform", "InspectorTopology", "InspectorModular", "InspectorHistory" };
        bool AllTabsFit = true;
        float PrevRight = -1.0f;
        for (const char* TabKey : TabKeys)
        {
            const ImVec4* R = State.Widgets.Find(TabKey);
            if (!R || R->x < PrevRight - 0.01f || R->z > 1440.0f || R->z <= R->x) AllTabsFit = false;
            else PrevRight = R->z;
        }
        const bool ClickMod1 = ClickWidget("InspectorModular") && State.InspectorTab == SketcherInspectorTab::Modular;
        const bool ClickHist = ClickWidget("InspectorHistory") && State.InspectorTab == SketcherInspectorTab::History;
        const bool ClickMod2 = ClickWidget("InspectorModular") && State.InspectorTab == SketcherInspectorTab::Modular;
        const bool TabClicked = AllTabsFit && ClickMod1 && ClickHist && ClickMod2;

        const bool WorkshopTab = ClickWidget("ModCat1") && State.Modular.LibraryCategory == 1;
        const bool BuiltChest  = ClickWidget("ModGen:Workshop.ToolChest") &&
                                 State.Document.Modular.ActiveCondition &&
                                 State.Document.Modular.GeneratorId == "Workshop.ToolChest" &&
                                 State.Document.Summary.SoundCondition &&
                                 State.Document.Appearance.ColourChannels.size() == 4u;

        StepModFrame([]() {});
        const bool ControlsVisible = State.Widgets.Find("ModScalar:Width") != nullptr &&
                                     State.Widgets.Find("ModScalar:DrawerRows") != nullptr &&
                                     State.Widgets.Find("ModToggle:DoubleBank") != nullptr &&
                                     State.Widgets.Find("ModToggle:TopHutchEnabled") != nullptr;
        // Gated: HutchRows must be hidden until TopHutchEnabled is toggled on; BankSplitRatio visible only while DoubleBank is on.
        const bool HutchGatedInitially = State.Widgets.Find("ModScalar:HutchRows") == nullptr;
        const bool SplitVisibleInitially = State.Widgets.Find("ModScalar:BankSplitRatio") != nullptr;

        const uint64_t RevBeforeToggle = State.Document.Revision;
        const size_t BodiesDoubleBank  = State.Document.Summary.Bodies.size();
        const bool ToggledSingleBank   = ClickWidget("ModToggle:DoubleBank") &&
                                         State.Document.Modular.QueryReading("DoubleBank", 1.0) < 0.5 &&
                                         State.Document.Revision > RevBeforeToggle &&
                                         State.Document.Summary.Bodies.size() < BodiesDoubleBank;
        StepModFrame([]() {});
        const bool SplitHiddenWhenSingle = State.Widgets.Find("ModScalar:BankSplitRatio") == nullptr;

        // Ctrl+Z restores DoubleBank = true
        StepModFrame([&]()
        {
            Io.AddKeyEvent(ImGuiMod_Ctrl, true);
            Io.AddKeyEvent(ImGuiKey_Z, true);
        });
        StepModFrame([&]()
        {
            Io.AddKeyEvent(ImGuiKey_Z, false);
            Io.AddKeyEvent(ImGuiMod_Ctrl, false);
        });
        RefreshSketcherScene(State, false);
        const bool UndoRestoredBank = State.Document.Modular.QueryReading("DoubleBank", 1.0) >= 0.5 &&
                                      State.Document.Summary.Bodies.size() == BodiesDoubleBank;

        // Scroll back to top so Modular Parameters + Colour Channels are captured in the Inspector proof frame.
        State.Widgets.RequestReveal("ModScalar:Width");
        for (int Tick = 0; Tick < 6; ++Tick) StepModFrame([]() {});
        const bool ColourUiPresent = State.Widgets.Find("ModColour:PaintBody") != nullptr &&
                                     State.Widgets.Find("ModMetal:ChromeTrim") != nullptr;

        const std::filesystem::path UiDir = RepoRoot / "Exhibits/Images/SolidArcModularComponents";
        Exhibits::SoftwareRasterCanvas Canvas(1440u, 900u, { 16u, 17u, 20u, 255u });
        Canvas.RasterizeImGuiBatches(ImGui::GetDrawData());
        const bool WroteChestPng = Canvas.WritePngFile(UiDir / "ModularInspector_ToolChest_UI.png");

        State.Widgets.RequestReveal("ModCat1");
        for (int Tick = 0; Tick < 8; ++Tick) StepModFrame([]() {});
        Exhibits::SoftwareRasterCanvas LibraryCanvas(1440u, 900u, { 16u, 17u, 20u, 255u });
        LibraryCanvas.RasterizeImGuiBatches(ImGui::GetDrawData());
        const bool WroteLibraryPng = LibraryCanvas.WritePngFile(UiDir / "ModularInspector_Library_UI.png");

        // Switch to Architecture → Modular Stair (dual-gated nested railing + stringer rules)
        const bool BuiltStair = ClickWidget("ModCat0") && ClickWidget("ModGen:Architectural.Stair") &&
                                State.Document.Modular.GeneratorId == "Architectural.Stair" &&
                                State.Document.Summary.SoundCondition;
        State.Widgets.RequestReveal("ModScalar:StepCount");
        for (int Tick = 0; Tick < 6; ++Tick) StepModFrame([]() {});
        Exhibits::SoftwareRasterCanvas StairCanvas(1440u, 900u, { 16u, 17u, 20u, 255u });
        StairCanvas.RasterizeImGuiBatches(ImGui::GetDrawData());
        const bool WroteStairPng = StairCanvas.WritePngFile(UiDir / "ModularInspector_Stair_UI.png");

        // Live preview routing: DisplayedSketcherScene / DisplayedSketcherAppearance follow staged modular preview.
        State.Modular.Preview = std::make_unique<SketcherDocument>(CloneSketcherDocument(State.Document));
        State.Modular.Preview->Appearance.ColourChannels.front().Emissive = 5.0f;
        State.Modular.PreviewScene = State.Scene;
        const bool PreviewRouted = &DisplayedSketcherScene(State) == &State.Modular.PreviewScene &&
                                   DisplayedSketcherAppearance(State).ColourChannels.front().Emissive == 5.0f;
        State.Modular.Preview.reset();
        const bool PreviewCleared = &DisplayedSketcherScene(State) == &State.Scene;

        if (!VerifyCheck(TabClicked, "Clicking 5th Inspector tab opens Modular panel") ||
            !VerifyCheck(WorkshopTab && BuiltChest, "Workshop.ToolChest instantiates from Component Library") ||
            !VerifyCheck(ControlsVisible && HutchGatedInitially && SplitVisibleInitially, "Modular scalar/count/toggle widgets register and obey visibility gate") ||
            !VerifyCheck(ToggledSingleBank && SplitHiddenWhenSingle, "DoubleBank toggle re-authors ToolChest and hides BankSplitRatio") ||
            !VerifyCheck(UndoRestoredBank, "Ctrl+Z restores modular reading and body count") ||
            !VerifyCheck(BuiltStair && ColourUiPresent && WroteChestPng && WroteLibraryPng && WroteStairPng, "Colour channel UI + Inspector PNG captures written") ||
            !VerifyCheck(PreviewRouted && PreviewCleared, "Staged modular preview routes scene + colour appearance"))
        {
            Host.Finalize();
            Dock.Finalize();
            TypographyRepository::AssignCurrent(nullptr);
            ImGui::DestroyContext(Gui);
            if (HasVulkan) Device.TeardownInterchange();
            return 1;
        }
        ++Passed;
    }

    Host.Finalize();
    Dock.Finalize();
    TypographyRepository::AssignCurrent(nullptr);
    ImGui::DestroyContext(Gui);
    if (HasVulkan)
    {
        Device.TeardownInterchange();
    }

    std::printf("[SketcherWorkspaceValidation] Passed=%u Failed=0 (Tabs=%u Faces=%zu Edges=%zu)\n",
                Passed, 5u, Scene.Faces.size(), Scene.Edges.size());
    return 0;
}
