/*============================================================================================================================================
                                                    SIMULATIONWORKSPACEUIEXHIBIT.CPP
============================================================================================================================================*/
// 🧩 Production C++20 Simulation Workspace UI Exhibit using Frontier PixelSpace, ImGui (PatchA-H), TypographyRepository (Inter OFL),
//    ThemeRepository, ControlAppearance, ScalarSlider, Vector3CapsuleInput, PolarDirectionDial, ColourRampEditor, DropdownSelector,
//    ExclusiveSelector, CapsuleButton, SmoothScrollView, WorkspaceTabStrip, and SoftwareRasterCanvas (5 Full 1440x900 Views).

#include "Engine/Components/Appearance/ThemeRepository.h"
#include "Engine/Components/Appearance/TypographyRepository.h"
#include "Engine/Components/Controls/ControlAppearance.h"
#include "Engine/Workspaces/Simulation/SimulationWorkspaceHost.h"
#include "Exhibits/SoftwareCanvasRasterizer.h"

#include <imgui.h>

#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>

int main()
{
    using namespace Frontier;
    using namespace Frontier::Workspaces::Simulation;

    constexpr uint32_t CanvasW = 1440u;
    constexpr uint32_t CanvasH = 900u;

    IMGUI_CHECKVERSION();
    ImGuiContext* Gui = ImGui::CreateContext();
    ImGui::SetCurrentContext(Gui);
    ImGuiIO& Io = ImGui::GetIO();
    Io.IniFilename = nullptr;
    Io.LogFilename = nullptr;

    TypographyRepository Typefaces {};
    const uint32_t LoadedGroups = Typefaces.LoadRepository("EngineContent/FontsArchives");
    if (LoadedGroups == 0u)
    {
        std::cerr << "FAIL: Could not load EngineContent/FontsArchives/FontRepository.FontSpace\n";
        ImGui::DestroyContext(Gui);
        return 1;
    }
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

    SimulationWorkspaceHost Host {};
    std::string LoadError {};
    if (!Host.Initialize("EngineContent/Simulation/ParticlePresets", &LoadError))
    {
        std::cerr << "FAIL: SimulationWorkspaceHost::Initialize failed: " << LoadError << "\n";
        ImGui::DestroyContext(Gui);
        return 1;
    }

    auto& Session = Host.AccessSession();
    if (Session.QueryPresetRegistry().QueryPresetCount() != 102u)
    {
        std::cerr << "FAIL: Expected 102 presets, got " << Session.QueryPresetRegistry().QueryPresetCount() << "\n";
        ImGui::DestroyContext(Gui);
        return 1;
    }

    const std::filesystem::path OutDir = "/tmp/frontier_sim_ui_v2";
    std::filesystem::create_directories(OutDir);
    const Rectangle2D WindowBounds { 0.0f, 0.0f, static_cast<float>(CanvasW), static_cast<float>(CanvasH) };
    PaneInputReading Idle {};

    auto Capture = [&](const char* FileName) -> bool {
        for (int Tick = 0; Tick < 2; ++Tick)
        {
            Io.DisplaySize = ImVec2(static_cast<float>(CanvasW), static_cast<float>(CanvasH));
            Io.DeltaTime   = 1.0f / 60.0f;
            ImGui::NewFrame();
            PixelSpace Surface(ImGui::GetForegroundDrawList(), { 0.0f, 0.0f }, 1.0f);
            Host.RenderWorkspace(Surface, WindowBounds, Idle, 1.0 / 60.0);
            ImGui::Render();
        }
        Exhibits::SoftwareRasterCanvas Canvas(CanvasW, CanvasH, Components::RgbaColor8 { 9u, 9u, 11u, 255u });
        Canvas.RasterizeImGuiBatches(ImGui::GetDrawData());
        return Canvas.WritePngFile(OutDir / FileName);
    };

    // View 1: Fluid Region Stack Inspector (A) + Outliner + Timeline + StatusBar
    Session.StepSimulation(0.25f);
    Session.Select(SelectionCategoryOrdinal::FluidRegion, Session.QueryFluidRegion().RegionId);
    Session.SetFluidInspectorPage(0u);
    Session.SetDrawerOpen(false);
    if (!Capture("view1_fluid_stack.png")) { ImGui::DestroyContext(Gui); return 1; }

    // View 2: Fluid Region Grid Inspector (B: Isometric Schematic + ScalarSlider + Vector3CapsuleInput)
    Session.SetFluidInspectorPage(1u);
    if (!Capture("view2_fluid_grid.png")) { ImGui::DestroyContext(Gui); return 1; }

    // View 3: Particle Cloud Inspector — Bokeh Stream Ribbons (Effect Page A + ScalarSlider + ExclusiveSelector + ColourRampEditor)
    Session.Select(SelectionCategoryOrdinal::ParticleCloud, "particle-cloud-1");
    Session.SetParticleInspectorPage(0u);
    Session.StepSimulation(0.35f);
    if (!Capture("view3_particle_bokeh.png")) { ImGui::DestroyContext(Gui); return 1; }

    // View 4: Mograph / Effector Grid Cubes — EFF A OFF -> 0 displaced, then EFF A ON while PAUSED -> live displacement + gizmo gating + Wind & FX (PolarDirectionDial)
    Session.SetPlaying(false);
    Session.Select(SelectionCategoryOrdinal::ParticleCloud, "particle-cloud-3");
    Session.ToggleParticleEffectorA("particle-cloud-3", false, 0.0f);
    Session.ToggleParticleEffectorB("particle-cloud-3", false, 0.0f);
    const auto GizmosBefore = Session.QueryGizmoTargets();
    const WorkspaceParticleCloudEntry* GridCloud = Session.FindParticleCloud("particle-cloud-3");
    if (GridCloud == nullptr || GridCloud->Simulator.QuerySummary().DisplacedGridCount != 0u)
    {
        std::cerr << "FAIL: Expected 0 displaced grid cubes when EFF A/B OFF\n";
        ImGui::DestroyContext(Gui);
        return 1;
    }
    Session.ToggleParticleEffectorA("particle-cloud-3", true, 1.35f);
    Session.MoveParticleEffectorA("particle-cloud-3", { 0.45f, 0.55f, 0.0f });
    const auto GizmosAfter = Session.QueryGizmoTargets();
    const uint32_t DisplacedCount = GridCloud->Simulator.QuerySummary().DisplacedGridCount;
    if (GizmosAfter.size() != GizmosBefore.size() + 1u || DisplacedCount == 0u)
    {
        std::cerr << "FAIL: EFF A live paused displacement or gizmo gating failed\n";
        ImGui::DestroyContext(Gui);
        return 1;
    }
    Session.SetParticleInspectorPage(1u); // Wind & FX (PolarDirectionDial + 17 Bounded Force Models)
    if (!Capture("view4_wind_effector.png")) { ImGui::DestroyContext(Gui); return 1; }

    // View 5: Content Directory Drawer Open (102 Particle Presets Grid) + Force Field Transform Inspector (Vector3CapsuleInput)
    Session.SetPlaying(true);
    Session.Select(SelectionCategoryOrdinal::FluidForce, "force-wind-1");
    Session.SetForceInspectorPage(0u);
    Session.SetDrawerOpen(true);
    Session.SetDrawerTab(1u);
    if (!Capture("view5_drawer_force.png")) { ImGui::DestroyContext(Gui); return 1; }

    ImGui::DestroyContext(Gui);
    std::printf(
        "PASS SimulationWorkspaceUiExhibit (PixelSpace+Engine/Components+OFL-Fonts): fonts=%u presets=%u gizmos=%zu->%zu displaced=%u/576 views=5\n",
        LoadedGroups,
        Session.QueryPresetRegistry().QueryPresetCount(),
        GizmosBefore.size(), GizmosAfter.size(),
        DisplacedCount);
    return 0;
}
