/*============================================================================================================================================
                                               SIMULATIONWORKSPACESESSIONVALIDATION.CPP
============================================================================================================================================*/
// 🧩 Regression coverage for Simulation Workspace per-frame playback and paused timeline single-step behavior.

#include "Engine/Workspaces/Simulation/SimulationWorkspaceHost.h"

#include <imgui.h>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

int main()
{
    using namespace Frontier;
    using namespace Frontier::Workspaces::Simulation;

    IMGUI_CHECKVERSION();
    ImGuiContext* context = ImGui::CreateContext();
    ImGui::SetCurrentContext(context);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.DisplaySize = ImVec2(1440.0f, 900.0f);
    io.DeltaTime = 1.0f / 60.0f;

    unsigned char* atlasPixels = nullptr;
    int atlasWidth = 0;
    int atlasHeight = 0;
    io.Fonts->GetTexDataAsRGBA32(&atlasPixels, &atlasWidth, &atlasHeight);

    SimulationWorkspaceHost host {};
    std::string loadError {};
    const std::filesystem::path presetDirectory =
        std::filesystem::path(FRONTIER_REPO_ROOT_DIR) / "EngineContent" / "Simulation" / "ParticlePresets";
    if (!host.Initialize(presetDirectory.string(), &loadError))
    {
        std::fprintf(stderr, "[FAIL] SimulationWorkspaceHost initialization: %s\n", loadError.c_str());
        ImGui::DestroyContext(context);
        return 1;
    }

    const Rectangle2D windowBounds { 0.0f, 0.0f, 1440.0f, 900.0f };
    const PaneInputReading idleInput {};
    auto renderFrame = [&](const double deltaSeconds, const PaneInputReading& input)
    {
        io.DisplaySize = ImVec2(1440.0f, 900.0f);
        io.DeltaTime = static_cast<float>(deltaSeconds);
        ImGui::NewFrame();
        PixelSpace surface(ImGui::GetForegroundDrawList(), { 0.0f, 0.0f }, 1.0f);
        host.RenderWorkspace(surface, windowBounds, input, deltaSeconds);
        ImGui::Render();
    };

    bool passed = true;
    auto verify = [&](const bool condition, const char* description)
    {
        std::printf("[%s] %s\n", condition ? "PASS" : "FAIL", description);
        passed = passed && condition;
    };

    constexpr float fixedDeltaSeconds = 1.0f / 60.0f;
    auto& session = host.AccessSession();
    session.SetTimeScale(1.0f);
    session.SetPlaying(true);
    renderFrame(fixedDeltaSeconds, idleInput);
    verify(
        session.QueryStepCount() == 1u && std::fabs(session.QueryElapsedSeconds() - fixedDeltaSeconds) < 1.0e-5f,
        "RenderWorkspace advances the playing session once per frame");

    session.SetPlaying(false);
    const uint32_t pausedStepCount = session.QueryStepCount();
    const float pausedElapsedSeconds = session.QueryElapsedSeconds();
    renderFrame(0.25, idleInput);
    verify(
        session.QueryStepCount() == pausedStepCount && session.QueryElapsedSeconds() == pausedElapsedSeconds,
        "RenderWorkspace evaluates a paused frame without advancing simulation time");

    PaneInputReading stepInput {};
    stepInput.PrimaryPointer.X = 372.0f;
    stepInput.PrimaryPointer.Y = 723.0f;
    stepInput.PrimaryPointer.Pressed = true;
    renderFrame(0.25, stepInput);
    verify(
        session.QueryStepCount() == pausedStepCount + 1u &&
            std::fabs(session.QueryElapsedSeconds() - (pausedElapsedSeconds + fixedDeltaSeconds)) < 1.0e-5f,
        "Timeline single-step advances exactly one fixed tick while paused");

    session.SetTimeScale(0.5f);
    session.SetPlaying(true);
    const uint32_t scaledStepCount = session.QueryStepCount();
    const float scaledElapsedSeconds = session.QueryElapsedSeconds();
    renderFrame(0.2, idleInput);
    verify(
        session.QueryStepCount() == scaledStepCount + 1u &&
            std::fabs(session.QueryElapsedSeconds() - (scaledElapsedSeconds + 0.1f)) < 1.0e-5f,
        "Per-frame playback respects TimeScale");

    ImGui::DestroyContext(context);
    return passed ? 0 : 1;
}
