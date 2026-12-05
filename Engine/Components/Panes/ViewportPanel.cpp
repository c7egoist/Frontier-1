/*============================================================================================================================================
                                                              VIEWPORTPANEL.CPP
============================================================================================================================================*/
// 🧩 Workspace Viewport pane with Edit/Simulate/Play-Pause strip, Construct sheet, Split Viewport, Diagnostics, and Settings

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Panes/ViewportPanel.h"
#include "Engine/Components/Controls/DropdownSelector.h"
#include "Engine/Components/Controls/ExclusiveSelector.h"
#include "Engine/Components/Controls/ExecutionModeStrip.h"
#include "Engine/Components/Diagnostics/DiagnosticsOverlay.h"
#include "Engine/Components/VectorIcons/VectorIconRepository.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numeric>
#include <vector>

namespace Frontier
{

namespace
{

//------------------------------------------------------------------------------------------------------------------------
//                                                    INTERNAL HELPERS
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] bool CaseInsensitiveMatch(std::string_view Haystack, std::string_view Needle) noexcept
{
    if (Needle.empty())
    {
        return true;
    }
    if (Haystack.size() < Needle.size())
    {
        return false;
    }

    for (std::size_t Offset = 0u; Offset + Needle.size() <= Haystack.size(); ++Offset)
    {
        bool Match = true;
        for (std::size_t Index = 0u; Index < Needle.size(); ++Index)
        {
            const auto Left  = static_cast<unsigned char>(Haystack[Offset + Index]);
            const auto Right = static_cast<unsigned char>(Needle[Index]);
            if (std::tolower(Left) != std::tolower(Right))
            {
                Match = false;
                break;
            }
        }
        if (Match)
        {
            return true;
        }
    }
    return false;
}

[[nodiscard]] const char* QueryQualityTierName(uint32_t Tier) noexcept
{
    constexpr std::array<const char*, 5> Names = {{ "Low", "Medium", "Standard", "High", "Ultra" }};
    return Names[std::min<std::size_t>(Tier, Names.size() - 1u)];
}

struct DebugDropdownEntry
{
    uint32_t    ChannelId   = 0u;
    const char* ShortLabel  = "Off";
    const char* HeaderLabel = "00 · Lit (Off)";
    const char* SheetLabel  = "Debug View: Off";
};

constexpr std::array<DebugDropdownEntry, 28u> kDebugDropdownEntries = {{
    {  0u, "Off",                    "Lit (Off)",                            "Debug View: Off" },
    { 28u, "Hi-Z GTAO",              "Hi-Z GTAO · Occlusion",                "Debug View: Hi-Z GTAO Occlusion" },
    { 29u, "GTAO Bent Nrm",          "Hi-Z GTAO · Bent Normals",             "Debug View: Hi-Z GTAO Bent Normals" },
    { 30u, "GI Only (Clay)",         "GI · Indirect GI (Clay)",              "Debug View: Indirect GI (Clay)" },
    { 31u, "Shadows (Clay)",         "GI · Shadows Only (Clay)",             "Debug View: Shadows Only (Clay)" },
    { 32u, "Direct Only",            "GI · Direct Only (GI Off)",            "Debug View: Direct Only (GI Off)" },
    { 33u, "GI Radiosity",           "GI · Surfel Discs / GI Field",         "Debug View: Surfel Discs / GI Radiosity" },
    { 34u, "Glossy Refl",            "GI · Glossy Reflections",              "Debug View: Glossy Reflections" },
    { 35u, "Coverage / SVGF",        "GI · Coverage / SVGF Audit",           "Debug View: Coverage / SVGF Heatmap" },
    { 36u, "GI Split View",          "GI · GI On / Off Split",               "Debug View: GI On / Off Split" },
    { 37u, "GI LOD Tiers",           "GI · Adaptive LOD Levels",             "Debug View: Adaptive GI LOD Tiers" },
    {  1u, "Depth",                  "G-Buffer · Depth",                     "Debug View: Depth" },
    {  2u, "Albedo",                 "G-Buffer · Albedo",                    "Debug View: Albedo" },
    {  3u, "Shading Nrm",            "G-Buffer · Shading Normal",            "Debug View: Shading Normal" },
    {  4u, "Roughness",              "G-Buffer · Roughness",                 "Debug View: Roughness" },
    {  5u, "Metalness",              "G-Buffer · Metalness",                 "Debug View: Metalness" },
    {  6u, "Cluster ID",             "G-Buffer · Material / Cluster ID",     "Debug View: Material / Cluster ID" },
    {  7u, "Geom Nrm",               "G-Buffer · Geometric Normal",          "Debug View: Geometric Normal" },
    {  8u, "Direct Shadow",          "Lighting · Direct Shadow",             "Debug View: Direct Shadow" },
    {  9u, "Ambient Occl",           "Lighting · Ambient Occlusion",         "Debug View: Ambient Occlusion" },
    { 10u, "Direct Lit",             "Lighting · Direct Lighting",           "Debug View: Direct Lighting" },
    { 11u, "Specular",               "Lighting · Specular & Reflections",    "Debug View: Specular & Reflections" },
    { 17u, "Nanite LOD Level",       "Nanite · LOD Level",                   "Debug View: Nanite LOD Level" },
    { 18u, "Nanite Clusters",        "Nanite · Clusters",                    "Debug View: Nanite Clusters" },
    { 19u, "Nanite Groups",          "Nanite · Groups",                      "Debug View: Nanite Groups" },
    { 20u, "Nanite Triangles",       "Nanite · Triangles",                   "Debug View: Nanite Triangles" },
    { 21u, "Nanite Error",           "Nanite · Error",                       "Debug View: Nanite Error" },
    { 22u, "Nanite UV Seams",        "Nanite · UV Seams",                    "Debug View: Nanite UV Seams" },
}};

[[nodiscard]] bool QueryDebugChannelSupportedForEngine(uint32_t EngineIdx, uint32_t ChannelId) noexcept
{
    if (ChannelId == 0u)
    {
        return true;
    }
    const bool IsGBufferBasic = (ChannelId == 1u || ChannelId == 2u || ChannelId == 3u || ChannelId == 6u || ChannelId == 7u);
    const bool IsGBufferFull  = (ChannelId >= 1u && ChannelId <= 7u);
    const bool IsLighting     = (ChannelId >= 8u && ChannelId <= 11u);
    const bool IsNanite       = (ChannelId >= 17u && ChannelId <= 22u);
    const bool IsHiZGtao      = (ChannelId == 28u || ChannelId == 29u);
    const bool IsGiMode       = (ChannelId >= 30u && ChannelId <= 37u);

    switch (EngineIdx)
    {
    case 0u: // MatCap — geometry, normals & Nanite only (no shadows, reflections, GTAO, or GI)
        return IsGBufferBasic || IsNanite;
    case 1u: // OpenPBR Direct — G-Buffer, direct lighting, Hi-Z GTAO, Nanite (no GI modes)
        return IsGBufferFull || IsLighting || IsHiZGtao || IsNanite;
    case 2u: // 3D Surfel GI — native Surfel GI modes, Hi-Z GTAO, G-Buffer, Direct/Shadow/Specular
        return IsGBufferFull || IsLighting || IsHiZGtao || IsGiMode;
    case 3u: // HighEnd CWBVH8 GI — full GI modes, Hi-Z GTAO, G-Buffer, Lighting, Nanite
        return IsGBufferFull || IsLighting || IsHiZGtao || IsGiMode || IsNanite;
    case 4u: // Path Tracer Realtime — G-Buffer inspection only
    case 5u: // Path Tracer Final
        return IsGBufferFull;
    default:
        return IsGBufferFull;
    }
}

[[nodiscard]] std::vector<const DebugDropdownEntry*> CollectDebugEntriesForEngine(uint32_t EngineIdx)
{
    std::vector<const DebugDropdownEntry*> Entries;
    Entries.reserve(kDebugDropdownEntries.size());
    for (const DebugDropdownEntry& Entry : kDebugDropdownEntries)
    {
        if (QueryDebugChannelSupportedForEngine(EngineIdx, Entry.ChannelId))
        {
            Entries.push_back(&Entry);
        }
    }
    return Entries;
}

[[nodiscard]] uint32_t FindDebugDropdownRowForChannel(uint32_t Channel) noexcept
{
    for (uint32_t I = 0u; I < static_cast<uint32_t>(kDebugDropdownEntries.size()); ++I)
    {
        if (kDebugDropdownEntries[I].ChannelId == Channel)
        {
            return I;
        }
    }
    return 0u;
}

[[nodiscard]] const char* QueryDebugChannelName(uint32_t Channel) noexcept
{
    return kDebugDropdownEntries[FindDebugDropdownRowForChannel(Channel)].ShortLabel;
}

[[nodiscard]] const char* QueryRenderEngineName(uint32_t EngineIdx) noexcept
{
    constexpr std::array<const char*, 6> Names = {{
        "MatCap",
        "OpenPBR Direct",
        "Surfel GI",
        "HighEnd CWBVH8 GI",
        "Path Tracer (Real-Time)",
        "Path Tracer (Final)",
    }};
    return Names[std::min<std::size_t>(EngineIdx, Names.size() - 1u)];
}

[[nodiscard]] const char* QueryShadowAlgorithmName(uint32_t AlgIdx) noexcept
{
    constexpr std::array<const char*, 5> Names = {{ "Contact PCSS", "PCSS + Filter", "SMRT", "PCF 3x3", "CWBVH8 Ray" }};
    return Names[std::min<std::size_t>(AlgIdx, Names.size() - 1u)];
}

[[nodiscard]] const char* QuerySurfelGiTierName(uint32_t ModeIdx) noexcept
{
    constexpr std::array<const char*, 3> Names = {{
        "Low (Baked .Irradiance)",
        "Mid (Dynamic + Hi-Z GTAO)",
        "High (Full Dynamic + Specular GI)",
    }};
    return Names[std::min<std::size_t>(ModeIdx, Names.size() - 1u)];
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                             LIFECYCLE & MODE CONFIGURATION
//------------------------------------------------------------------------------------------------------------------------

ViewportPanel::ViewportPanel() noexcept
{
    for (std::size_t Index = 0u; Index < IntervalHistoryMs.size(); ++Index)
    {
        const float Phase         = static_cast<float>(Index) * 0.19f;
        IntervalHistoryMs[Index] = 16.67f + 0.75f * std::sin(Phase) + 0.28f * std::cos(Phase * 2.3f);
    }
}

ViewportPanel::~ViewportPanel() noexcept
{
    CanvasRasterTexture.DestroyPixels();
    WorkspaceAppearance::ReleasePanePointerOwnership(this);
}

void ViewportPanel::AdvanceDebugChannelCycle() noexcept
{
    const auto Entries = CollectDebugEntriesForEngine(DisplaySettings.RenderEngineIndex);
    if (Entries.empty())
    {
        DisplaySettings.DebugChannelIndex = 0u;
        return;
    }
    uint32_t Row = 0u;
    for (uint32_t I = 0u; I < static_cast<uint32_t>(Entries.size()); ++I)
    {
        if (Entries[I]->ChannelId == DisplaySettings.DebugChannelIndex)
        {
            Row = I;
            break;
        }
    }
    const uint32_t Next = (Row + 1u) % static_cast<uint32_t>(Entries.size());
    DisplaySettings.DebugChannelIndex = Entries[Next]->ChannelId;
}

void ViewportPanel::AssignCanvasRasterImage(const uint8_t* RgbaPixels, uint32_t WidthPx, uint32_t HeightPx)
{
    if (RgbaPixels == nullptr || WidthPx == 0u || HeightPx == 0u)
    {
        return;
    }

    CanvasGpuTextureHandle = 0ull;
    CanvasGpuWidthPx       = 0u;
    CanvasGpuHeightPx      = 0u;

    const bool NeedsCreate =
        CanvasRasterTexture.Width != static_cast<int>(WidthPx) ||
        CanvasRasterTexture.Height != static_cast<int>(HeightPx) ||
        CanvasRasterTexture.Pixels == nullptr;
    if (NeedsCreate)
    {
        CanvasRasterTexture.DestroyPixels();
        CanvasRasterTexture.SetStatus(ImTextureStatus_Destroyed);
        CanvasRasterTexture.Create(ImTextureFormat_RGBA32, static_cast<int>(WidthPx), static_cast<int>(HeightPx));
    }

    std::memcpy(
        CanvasRasterTexture.Pixels,
        RgbaPixels,
        static_cast<std::size_t>(WidthPx) * static_cast<std::size_t>(HeightPx) * 4u);

    if (!NeedsCreate && CanvasRasterTexture.Status == ImTextureStatus_OK)
    {
        CanvasRasterTexture.UpdateRect = {
            0u,
            0u,
            static_cast<unsigned short>(WidthPx),
            static_cast<unsigned short>(HeightPx),
        };
        CanvasRasterTexture.SetStatus(ImTextureStatus_WantUpdates);
    }
}

void ViewportPanel::AssignCanvasGpuTexture(uint64_t NativeTextureHandle, uint32_t WidthPx, uint32_t HeightPx) noexcept
{
    CanvasGpuTextureHandle = NativeTextureHandle;
    CanvasGpuWidthPx       = (NativeTextureHandle != 0ull) ? WidthPx : 0u;
    CanvasGpuHeightPx      = (NativeTextureHandle != 0ull) ? HeightPx : 0u;
}

void ViewportPanel::ClearCanvasRasterImage() noexcept
{
    CanvasGpuTextureHandle = 0ull;
    CanvasGpuWidthPx       = 0u;
    CanvasGpuHeightPx      = 0u;
    CanvasRasterTexture.DestroyPixels();
    CanvasRasterTexture.SetStatus(ImTextureStatus_Destroyed);
}

void ViewportPanel::ConfigureSceneTitle(std::string_view Title)
{
    SceneTitle.assign(Title.begin(), Title.end());
}

void ViewportPanel::ConfigureWorkspaceSwitchCallback(WorkspaceSwitchCallback Callback)
{
    WorkspaceSelectionCallback = std::move(Callback);
    WorkspaceDropdownOpen = false;
}

void ViewportPanel::ConfigureConstructCanvasDropCallback(ConstructCanvasDropCallback Callback)
{
    OnConstructCanvasDrop = std::move(Callback);
}

void ViewportPanel::ConfigureOpenContentBrowserCallback(std::function<void()> Callback)
{
    OpenContentBrowserCallback = std::move(Callback);
}

void ViewportPanel::ConfigureExecutionMode(ViewportExecutionMode Mode, bool Paused) noexcept
{
    ExecutionMode = Mode;
    PlayPaused    = (Mode == ViewportExecutionMode::Play) ? Paused : false;
}

void ViewportPanel::TogglePlayPause() noexcept
{
    if (ExecutionMode != ViewportExecutionMode::Play)
    {
        ExecutionMode = ViewportExecutionMode::Play;
        PlayPaused    = false;
    }
    else
    {
        PlayPaused = !PlayPaused;
    }
}

void ViewportPanel::ConfigureSplitViewport(bool SplitEnabled) noexcept
{
    SplitViewportEnabled = SplitEnabled;
    if (!SplitViewportEnabled)
    {
        ActivePaneIndex = 0u;
    }
}

void ViewportPanel::ConfigureDiagnosticsVisible(bool Visible) noexcept
{
    DiagnosticsVisible = Visible;
}

void ViewportPanel::ConfigureRenderSettingsSheetOpen(bool Open) noexcept
{
    RenderSettingsSheetOpen = Open;
    if (Open)
    {
        ConstructSheetOpen      = false;
        ProjectionDropdownOpen  = false;
        WorkspaceDropdownOpen   = false;
        HeaderDebugDropdownOpen = false;
    }
}

void ViewportPanel::ConfigureConstructSheetOpen(bool Open) noexcept
{
    ConstructSheetOpen = Open;
    if (Open)
    {
        RenderSettingsSheetOpen = false;
        ProjectionDropdownOpen  = false;
        WorkspaceDropdownOpen   = false;
        HeaderDebugDropdownOpen = false;
        ConstructStage          = ConstructModalStage::Entities;
        ConstructSelectedKey.clear();
        ConstructGridScrollY    = 0.0f;
        ConstructSearchEditor.Active = false;
        ConstructTitleEditor.Active  = false;
    }
}

void ViewportPanel::ConfigureConstructRegistry(std::vector<ConstructRegistryEntry> Entries)
{
    ConstructRegistry = std::move(Entries);
}

void ViewportPanel::ConfigureConstructApplyCallback(ConstructApplyCallback Callback)
{
    OnConstructApply = std::move(Callback);
}

void ViewportPanel::ConfigureConstructRail(ConstructCategoryRail Rail) noexcept
{
    ConstructRail        = Rail;
    ConstructGridScrollY = 0.0f;
}

void ViewportPanel::SelectConstructPreviewEntry(std::string_view RegistryKey)
{
    for (const ConstructRegistryEntry& Entry : ConstructRegistry)
    {
        if (Entry.RegistryKey == RegistryKey && !Entry.Disabled)
        {
            ConstructSelectedKey = Entry.RegistryKey;
            const std::string& InitialName = Entry.DefaultTitle.empty() ? Entry.Title : Entry.DefaultTitle;
            ConstructTitleEditor.Begin(InitialName.c_str());
            ConstructTitleEditor.Active = false;
            ConstructStage              = ConstructModalStage::Properties;
            return;
        }
    }
}

void ViewportPanel::ConfigureRasterCallback(ViewportPaneRasterCallback Callback)
{
    RasterCallback = std::move(Callback);
}

void ViewportPanel::ConfigureInteractionCallback(ViewportPaneInteractionCallback Callback)
{
    InteractionCallback = std::move(Callback);
}

void ViewportPanel::ConfigureViewportTimingBreakdown(const ViewportTimingBreakdown& Breakdown) noexcept
{
    LastViewportTiming = Breakdown;
}

void ViewportPanel::ConfigurePhysicsTelemetry(const PhysicsTelemetryReading& Reading)
{
    LastPhysicsTelemetry = Reading;
    if (!DiagnosticsPaused)
    {
        PhysicsStepHistoryMs[PhysicsHistoryCursor % PhysicsStepHistoryMs.size()] =
            std::clamp(Reading.StepComputeMs, 0.0f, 33.3f);
        PhysicsHistoryCursor = (PhysicsHistoryCursor + 1u) % static_cast<uint32_t>(PhysicsStepHistoryMs.size());
    }
}

void ViewportPanel::ConfigureProbeReadoutText(std::string_view ReadoutText)
{
    ProbeReadoutText.assign(ReadoutText.begin(), ReadoutText.end());
}

void ViewportPanel::ConfigurePrimaryProjection(ViewportProjectionPreset Preset) noexcept
{
    PrimaryProjection = Preset;
}

void ViewportPanel::ConfigureSecondaryProjection(ViewportProjectionPreset Preset) noexcept
{
    SecondaryProjection = Preset;
}

void ViewportPanel::PushDiagnosticsSample(double Δt) noexcept
{
    if (DiagnosticsPaused)
    {
        return;
    }

    const float MeasuredWorkMs = (LastViewportTiming.TotalFrameMs > 0.01f)
        ? LastViewportTiming.TotalFrameMs
        : ((Δt > 1.0e-5) ? static_cast<float>(Δt * 1000.0) : 16.67f);
    const float SampleDurationMs = std::clamp(MeasuredWorkMs, 0.05f, 250.0f);
    IntervalHistoryMs[HistoryWriteCursor % IntervalHistoryMs.size()] = SampleDurationMs;
    ++HistoryWriteCursor;
    HistoryPendingMs      = SampleDurationMs;
    HistoryPendingSeconds = 0.0f;
    HistoryPendingFrames  = std::min<uint32_t>(HistoryWriteCursor, static_cast<uint32_t>(IntervalHistoryMs.size()));
}

//------------------------------------------------------------------------------------------------------------------------
//                                      CANVAS, DIAGNOSTICS & OVERLAY SUB-RENDERERS
//------------------------------------------------------------------------------------------------------------------------

void ViewportPanel::RenderCanvasPane(
    PixelSpace&              Surface,
    Rectangle2D              PaneBounds,
    ViewportProjectionPreset Projection,
    uint32_t                 PaneIndex,
    uint32_t                 ConstructedCount,
    const PaneInputReading&  Input,
    bool                     OverlayCoversCanvas)
{
    if (PaneBounds.Width <= 4.0f || PaneBounds.Height <= 4.0f)
    {
        return;
    }

    const Point2D Cursor{ Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    Surface.PushClip(PaneBounds);

    bool RenderedLiveSurface = false;
    if (RasterCallback)
    {
        ViewportPaneSurfaceSpecification Spec{};
        Spec.PaneIndex     = PaneIndex;
        Spec.WidthPx       = static_cast<uint32_t>(std::max(1.0f, std::round(PaneBounds.Width)));
        Spec.HeightPx      = static_cast<uint32_t>(std::max(1.0f, std::round(PaneBounds.Height)));
        Spec.Projection    = Projection;
        Spec.ExecutionMode = ExecutionMode;
        Spec.PlayPaused    = PlayPaused;
        Spec.Display       = DisplaySettings;

        const ViewportRasterSurface LiveSurface = RasterCallback(Spec);
        if (LiveSurface.SoftwareTextureData != nullptr || LiveSurface.NativeTextureHandle != 0ull)
        {
            Surface.FillTexturedRectangle(
                PaneBounds,
                LiveSurface.SoftwareTextureData,
                LiveSurface.NativeTextureHandle,
                ColorRgba{ 255u, 255u, 255u, 255u });
            RenderedLiveSurface = true;
        }
    }

    if (!RenderedLiveSurface && CanvasGpuTextureHandle != 0ull && CanvasGpuWidthPx > 0u && CanvasGpuHeightPx > 0u)
    {
        Surface.FillRectangle(PaneBounds, ColorRgba{ 14, 15, 18, 255 });
        const float SourceAspect = static_cast<float>(CanvasGpuWidthPx) / static_cast<float>(CanvasGpuHeightPx);
        const float TargetAspect = PaneBounds.Width / std::max(1.0f, PaneBounds.Height);
        Point2D     UvMin{ 0.0f, 0.0f };
        Point2D     UvMax{ 1.0f, 1.0f };
        if (TargetAspect > SourceAspect)
        {
            const float CropH = SourceAspect / TargetAspect;
            UvMin.Y           = 0.5f * (1.0f - CropH);
            UvMax.Y           = 1.0f - UvMin.Y;
        }
        else if (SourceAspect > TargetAspect)
        {
            const float CropW = TargetAspect / SourceAspect;
            UvMin.X           = 0.5f * (1.0f - CropW);
            UvMax.X           = 1.0f - UvMin.X;
        }
        Surface.FillTexturedRectangle(
            PaneBounds,
            nullptr,
            CanvasGpuTextureHandle,
            ColorRgba{ 255u, 255u, 255u, 255u },
            UvMin,
            UvMax);
        RenderedLiveSurface = true;
    }

    if (!RenderedLiveSurface && CanvasRasterTexture.Pixels != nullptr && CanvasRasterTexture.Width > 0 && CanvasRasterTexture.Height > 0)
    {
        Surface.FillRectangle(PaneBounds, ColorRgba{ 14, 15, 18, 255 });
        const float SourceAspect = static_cast<float>(CanvasRasterTexture.Width) / static_cast<float>(CanvasRasterTexture.Height);
        const float TargetAspect = PaneBounds.Width / std::max(1.0f, PaneBounds.Height);
        Point2D     UvMin{ 0.0f, 0.0f };
        Point2D     UvMax{ 1.0f, 1.0f };
        if (TargetAspect > SourceAspect)
        {
            const float CropH = SourceAspect / TargetAspect;
            UvMin.Y           = 0.5f * (1.0f - CropH);
            UvMax.Y           = 1.0f - UvMin.Y;
        }
        else if (SourceAspect > TargetAspect)
        {
            const float CropW = TargetAspect / SourceAspect;
            UvMin.X           = 0.5f * (1.0f - CropW);
            UvMax.X           = 1.0f - UvMin.X;
        }
        Surface.FillTexturedRectangle(PaneBounds, &CanvasRasterTexture, UvMin, UvMax);
        RenderedLiveSurface = true;
    }

    if (!RenderedLiveSurface)
    {
        Surface.FillRectangle(PaneBounds, ColorRgba{ 22, 22, 24, 255 });
    }

    bool ProjectionChipConsumed = false;
    if (SplitViewportEnabled || RenderedLiveSurface)
    {
        // Active pane perimeter & top-left projection chip
        if (SplitViewportEnabled && ActivePaneIndex == PaneIndex)
        {
            Surface.StrokeRectangle(PaneBounds.Inset(0.5f), ColorRgba{ 191, 162, 122, 115 }, 0.0f, 1.0f);
        }

        const char*       ProjName = WorkspaceAppearance::QueryProjectionPresetLabel(Projection);
        const float       ChipW    = std::max(122.0f, WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.0f, ProjName) + 52.0f);
        const Rectangle2D ProjChip{ PaneBounds.X + 10.0f, PaneBounds.Y + 10.0f, ChipW, 28.0f };

        const ControlContact ChipHit = DropdownSelector::ConstructButton(Surface, ProjChip, ProjName, ProjectionDropdownOpen, Input.PrimaryPointer);
        if (ChipHit.Pressed)
        {
            ProjectionChipConsumed       = true;
            ActivePaneIndex              = PaneIndex;
            ActiveProjectionAnchorBounds = ProjChip;
            ProjectionDropdownOpen       = !ProjectionDropdownOpen;
            ConstructSheetOpen           = false;
            RenderSettingsSheetOpen      = false;
            DebugDropdownOpen            = false;
        }
        else if (!OverlayCoversCanvas && PaneBounds.Contains(Cursor) &&
                 (Input.PrimaryPointer.Pressed || Input.SecondaryPressed))
        {
            ActivePaneIndex = PaneIndex;
        }
    }

    const bool ImGuiMouseActive =
        (ImGui::GetCurrentContext() != nullptr) &&
        (ImGui::IsMouseDown(ImGuiMouseButton_Left) ||
         ImGui::IsMouseDown(ImGuiMouseButton_Right) ||
         ImGui::IsMouseDown(ImGuiMouseButton_Middle));
    const bool AnyMouseHeld = ImGuiMouseActive || Input.PrimaryPointer.Down;

    if (CapturedInteractionPaneIndex < 0 &&
        !OverlayCoversCanvas &&
        !ProjectionChipConsumed &&
        PaneBounds.Contains(Cursor) &&
        AnyMouseHeld)
    {
        CapturedInteractionPaneIndex = static_cast<int32_t>(PaneIndex);
        ActivePaneIndex              = PaneIndex;
    }

    const bool CapturedHere = (CapturedInteractionPaneIndex == static_cast<int32_t>(PaneIndex));
    if (InteractionCallback &&
        ((!OverlayCoversCanvas && !ProjectionChipConsumed && PaneBounds.Contains(Cursor)) || CapturedHere))
    {
        InteractionCallback(PaneIndex, PaneBounds, Input);
    }
    if (CapturedHere && !AnyMouseHeld)
    {
        CapturedInteractionPaneIndex = -1;
    }

    if (!RenderedLiveSurface)
    {
        // Center quiet empty-scene prompt when 0 constructed (exact reference layout)
        if (ConstructedCount == 0u)
        {
            const char* LineOne = "No constructed entries";
            const char* LineTwo = "Ctrl+A to construct";
            const float W1      = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 12.5f, LineOne);
            const float W2      = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, LineTwo);
            const float MidY    = PaneBounds.Center().Y;

            WorkspaceAppearance::ConstructWeightedText(
                Surface,
                FontWeightClass::Regular,
                { PaneBounds.Center().X - W1 * 0.5f, MidY - 12.0f },
                12.5f,
                ColorRgba{ 118, 118, 118, 255 },
                LineOne);
            WorkspaceAppearance::ConstructWeightedText(
                Surface,
                FontWeightClass::Regular,
                { PaneBounds.Center().X - W2 * 0.5f, MidY + 8.0f },
                10.5f,
                ColorRgba{ 86, 86, 86, 255 },
                LineTwo);
        }
        else
        {
            char SummaryLine[96]{};
            std::snprintf(
                SummaryLine,
                sizeof(SummaryLine),
                "%u constructed %s in workspace",
                ConstructedCount,
                (ConstructedCount == 1u) ? "entry" : "entries");
            const float SumW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.5f, SummaryLine);
            WorkspaceAppearance::ConstructWeightedText(
                Surface,
                FontWeightClass::Regular,
                { PaneBounds.Center().X - SumW * 0.5f, PaneBounds.Center().Y - 6.0f },
                11.5f,
                ColorRgba{ 118, 118, 118, 255 },
                SummaryLine);
        }

        // Bottom-left analytical caption (matching reference layout)
        if (PaneIndex == 0u)
        {
            WorkspaceAppearance::ConstructWeightedText(
                Surface,
                FontWeightClass::Regular,
                { PaneBounds.X + 12.0f, PaneBounds.Bottom() - 20.0f },
                8.5f,
                ColorRgba{ 92, 92, 92, 255 },
                "NATIVE VIEWPORT  -  ANALYTICAL MARKERS");
        }
    }
    else if (PaneIndex == 0u)
    {
        WorkspaceAppearance::ConstructWeightedText(
            Surface,
            FontWeightClass::Regular,
            { PaneBounds.X + 12.0f, PaneBounds.Bottom() - 20.0f },
            8.5f,
            ColorRgba{ 138, 148, 160, 210 },
            "VULKAN 1.3 (+Z UP)  -  GPU ANALYTICAL RASTER");
    }

    // Bottom-right reusable + | - | Fit navigation capsule above 3D X/Y/Z orientation triad sign
    if (!SplitViewportEnabled || ActivePaneIndex == PaneIndex)
    {
        LastCanvasPaneBounds = PaneBounds;
        const Point2D Origin = Surface.QueryOrigin();
        const float   Scale  = std::max(0.25f, Surface.QueryScale());
        LastCanvasPhysicalBounds = {
            Origin.X + PaneBounds.X * Scale,
            Origin.Y + PaneBounds.Y * Scale,
            PaneBounds.Width * Scale,
            PaneBounds.Height * Scale,
        };
    }
    if (PaneBounds.Width >= 140.0f && PaneBounds.Height >= 186.0f &&
        (!SplitViewportEnabled || ActivePaneIndex == PaneIndex))
    {
        ControlPointer NavPointer = Input.PrimaryPointer;
        if (ConstructSheetOpen || RenderSettingsSheetOpen)
        {
            NavPointer = {};
        }
        const ViewportNavigationDirective NavDirective =
            CapsuleButton::ConstructViewportNavigationCapsule(
                Surface,
                PaneBounds,
                NavPointer,
                ViewportNavigationCapsuleSpec{
                    "Zoom viewport in.",
                    "Zoom viewport out.",
                    "Fit active scene view.",
                    12.0f,
                    68.0f,
                });
        if (NavDirective == ViewportNavigationDirective::ZoomIn)
        {
            ViewportZoomScale = std::clamp(ViewportZoomScale * 1.15f, 0.25f, 4.0f);
        }
        else if (NavDirective == ViewportNavigationDirective::ZoomOut)
        {
            ViewportZoomScale = std::clamp(ViewportZoomScale / 1.15f, 0.25f, 4.0f);
        }
        else if (NavDirective == ViewportNavigationDirective::FitView)
        {
            ViewportZoomScale = 1.0f;
        }
        if (NavDirective != ViewportNavigationDirective::None && OnNavigationDirective)
        {
            OnNavigationDirective(NavDirective);
        }
    }

    // Bottom-right 3D X/Y/Z orientation triad sign
    WorkspaceAppearance::ConstructOrientationAxesSign(Surface, PaneBounds, Projection);

    Surface.PopClip();
}

void ViewportPanel::RenderDiagnosticsPanel(
    PixelSpace&             Surface,
    Rectangle2D             CanvasBounds,
    uint32_t                ConstructedCount,
    uint32_t                VisibleCount,
    const PaneInputReading& Input)
{
    const uint32_t ActiveTabIdx    = std::min<uint32_t>(static_cast<uint32_t>(DiagnosticsCategory), 5u);
    const bool     PopulateAllTabs = Input.PrimaryPointer.Pressed;

    auto FormatMs = [](float V) -> std::string
    {
        char Buf[24]{};
        std::snprintf(Buf, sizeof(Buf), "%.2f ms", V);
        return std::string(Buf);
    };
    auto FormatCount = [](uint32_t V) -> std::string
    {
        char Buf[24]{};
        std::snprintf(Buf, sizeof(Buf), "%u", V);
        return std::string(Buf);
    };

    const std::size_t RingSize = IntervalHistoryMs.size();
    const float CurMs = (LastViewportTiming.TotalFrameMs > 0.01f && !DiagnosticsPaused)
        ? LastViewportTiming.TotalFrameMs
        : IntervalHistoryMs[(HistoryWriteCursor + RingSize - 1u) % RingSize];

    std::array<DiagnosticsMetricChannel, 6> Channels = {{
        DiagnosticsMetricChannel{ "Frame time",           "Timing"   },
        DiagnosticsMetricChannel{ "Scene inventory",      "Scene"    },
        DiagnosticsMetricChannel{ "Render configuration", "Render"   },
        DiagnosticsMetricChannel{ "Stage profiler",       "Profiler" },
        DiagnosticsMetricChannel{ "Jolt physics",         "Physics"  },
        DiagnosticsMetricChannel{ "Vehicle dynamics",     "Vehicle"  },
    }};

    if (PopulateAllTabs || ActiveTabIdx == 0u)
    {
        const std::size_t ActiveSampleCount = (HistoryPendingFrames > 0u)
            ? std::min<std::size_t>(HistoryPendingFrames, RingSize)
            : RingSize;
        std::array<float, 600u> ScratchRing {};
        const std::size_t SafeCount = std::min<std::size_t>(ActiveSampleCount, ScratchRing.size());
        float MinMs = 1.0e9f;
        float MaxMs = 0.0f;
        float SumMs = 0.0f;
        for (std::size_t Step = 0u; Step < SafeCount; ++Step)
        {
            const float SampleVal = IntervalHistoryMs[(HistoryWriteCursor + RingSize - 1u - Step) % RingSize];
            ScratchRing[Step] = SampleVal;
            MinMs = std::min(MinMs, SampleVal);
            MaxMs = std::max(MaxMs, SampleVal);
            SumMs += SampleVal;
        }
        const float AvgMs = (SafeCount > 0u) ? (SumMs / static_cast<float>(SafeCount)) : CurMs;
        const std::size_t P95Idx = (SafeCount > 1u) ? std::min<std::size_t>(SafeCount - 1u, (SafeCount * 95u) / 100u) : 0u;
        if (SafeCount > 0u)
        {
            std::nth_element(ScratchRing.begin(), ScratchRing.begin() + P95Idx, ScratchRing.begin() + SafeCount);
        }
        const float P95Ms = (SafeCount > 0u) ? ScratchRing[P95Idx] : CurMs;

        char WholeMs[16]{};
        char FracMs[16]{};
        const int WholeInt = static_cast<int>(CurMs);
        const int Tenths   = std::clamp(static_cast<int>(std::round((CurMs - static_cast<float>(WholeInt)) * 10.0f)), 0, 9);
        std::snprintf(WholeMs, sizeof(WholeMs), "%d", WholeInt);
        std::snprintf(FracMs, sizeof(FracMs), ".%d", Tenths);

        const uint32_t WindowSamples = std::clamp(DiagnosticsSession.HistorySeconds, 15u, 60u) * 10u;
        std::vector<float> OrderedSamples(WindowSamples);
        for (std::size_t Step = 0u; Step < OrderedSamples.size(); ++Step)
        {
            const std::size_t Back = OrderedSamples.size() - 1u - Step;
            OrderedSamples[Step] = IntervalHistoryMs[(HistoryWriteCursor + RingSize - 1u - (Back % RingSize)) % RingSize];
        }

        char FpsText[24]{};
        std::snprintf(FpsText, sizeof(FpsText), "%.1f fps", 1000.0f / std::max(0.05f, AvgMs));
        const float RealFps = 1000.0f / std::max(0.05f, CurMs);
        char FpsUnitBuf[32]{};
        std::snprintf(FpsUnitBuf, sizeof(FpsUnitBuf), "ms  (%.1f fps)", RealFps);

        auto& Ch = Channels[0];
        Ch.PrimaryWhole    = WholeMs;
        Ch.PrimaryFraction = FracMs;
        Ch.PrimaryUnit     = FpsUnitBuf;
        Ch.Samples         = std::move(OrderedSamples);
        Ch.PlotMinBound    = 0.0f;
        Ch.PlotMaxBound    = 33.3f;
        Ch.BudgetThreshold = 16.67f;
        Ch.HasBudgetLine   = true;
        Ch.FixedPlotScale  = true;
        Ch.AccentColor     = ColorRgba{ 142, 198, 152, 240 };
        Ch.Rows            = {
            { "Current",   FormatMs(CurMs) },
            { "Average",   FormatMs(AvgMs) },
            { "FPS (avg)", FpsText         },
            { "Minimum",   FormatMs(MinMs) },
            { "95th pct",  FormatMs(P95Ms) },
            { "Maximum",   FormatMs(MaxMs) },
        };
    }

    if (PopulateAllTabs || ActiveTabIdx == 1u)
    {
        char BigCnt[24]{};
        std::snprintf(BigCnt, sizeof(BigCnt), "%u", ConstructedCount);
        char VisSummary[64]{};
        std::snprintf(VisSummary, sizeof(VisSummary), "Visible: %u   Hidden: %u", VisibleCount, ConstructedCount - VisibleCount);

        auto& Ch = Channels[1];
        Ch.PrimaryWhole  = BigCnt;
        Ch.PrimaryUnit   = "slots";
        Ch.SourceCaption = VisSummary;
        Ch.AccentColor   = ColorRgba{ 142, 198, 152, 240 };
        Ch.Rows         = {
            { "Constructed", FormatCount(ConstructedCount) },
            { "Visible",     FormatCount(VisibleCount)     },
            { "Hidden",      FormatCount(ConstructedCount - VisibleCount) },
        };
    }

    if (PopulateAllTabs || ActiveTabIdx == 2u)
    {
        char ResolutionText[32]{};
        std::snprintf(ResolutionText, sizeof(ResolutionText), "%u x %u", LastViewportTiming.RenderWidthPx, LastViewportTiming.RenderHeightPx);
        char ScaleText[48]{};
        std::snprintf(ScaleText, sizeof(ScaleText), "%.0f", DisplaySettings.RenderScalePercent);

        auto& Ch = Channels[2];
        Ch.PrimaryWhole  = ScaleText;
        Ch.PrimaryUnit   = "%";
        Ch.SourceCaption = QueryQualityTierName(DisplaySettings.QualityTier);
        Ch.AccentColor   = ColorRgba{ 142, 198, 152, 240 };
        Ch.Rows         = {
            { "Engine",     QueryRenderEngineName(DisplaySettings.RenderEngineIndex) },
            { "Debug View", QueryDebugChannelName(DisplaySettings.DebugChannelIndex) },
            { "Quality",    QueryQualityTierName(DisplaySettings.QualityTier)        },
            { "Resolution", ResolutionText                                           },
        };
    }

    if (PopulateAllTabs || ActiveTabIdx == 3u)
    {
        const float ProfMs = (LastViewportTiming.TotalFrameMs > 0.0f)
            ? LastViewportTiming.TotalFrameMs
            : CurMs;
        char ProfWhole[16]{};
        char ProfFrac[16]{};
        const int ProfWholeInt = static_cast<int>(ProfMs);
        const int ProfTenths   = std::clamp(static_cast<int>(std::round((ProfMs - static_cast<float>(ProfWholeInt)) * 10.0f)), 0, 9);
        std::snprintf(ProfWhole, sizeof(ProfWhole), "%d", ProfWholeInt);
        std::snprintf(ProfFrac, sizeof(ProfFrac), ".%d", ProfTenths);

        char ProfSub[64]{};
        std::snprintf(
            ProfSub,
            sizeof(ProfSub),
            "%ux%u  |  %s / %s",
            LastViewportTiming.RenderWidthPx,
            LastViewportTiming.RenderHeightPx,
            QueryEngineShortLabel(LastViewportTiming.EngineMode),
            QueryEngineShadowShortLabel(LastViewportTiming.EngineMode, LastViewportTiming.ShadowAlgorithm));

        char ProfDebug[80]{};
        std::snprintf(
            ProfDebug,
            sizeof(ProfDebug),
            "Log: FrontierTiming.log  |  Scene sync: %.2f ms",
            LastViewportTiming.SceneSyncGpuMs);

        auto& Ch = Channels[3];
        Ch.PrimaryWhole    = ProfWhole;
        Ch.PrimaryFraction = ProfFrac;
        Ch.PrimaryUnit     = "ms  (frame)";
        Ch.SourceCaption   = ProfSub;
        Ch.DebugSummary    = ProfDebug;
        Ch.AccentColor     = ColorRgba{ 142, 198, 152, 240 };
        Ch.Rows            = {
            { "GPU World",       FormatMs(LastViewportTiming.GpuPrimaryTraceMs) },
            { "GPU Denoise",     FormatMs(LastViewportTiming.GpuDenoiseMs)      },
            { "GPU Clouds+Sky",  FormatMs(LastViewportTiming.GpuCloudsMs + LastViewportTiming.GpuSkyLutMs) },
            { "GPU Readback",    FormatMs(LastViewportTiming.GpuReadbackCopyMs) },
            { "GPU Frame Total", FormatMs(LastViewportTiming.GpuTotalPassMs)    },
            { "OS Event Poll",   FormatMs(LastViewportTiming.DesktopEventPollMs) },
            { "UI + Gizmo",      FormatMs(LastViewportTiming.DesktopPollAndUiMs + LastViewportTiming.GizmoOverlayMs) },
            { "Present / Swap",  FormatMs(LastViewportTiming.SwapchainPresentMs) },
            { "P99 / 1% Low",    FormatMs(LastViewportTiming.P99FrameMs)        },
        };
    }

    if (PopulateAllTabs || ActiveTabIdx == 4u)
    {
        const auto& Phys = LastPhysicsTelemetry;
        char PhysWhole[16]{};
        char PhysFrac[16]{};
        const int PhysWholeInt = static_cast<int>(Phys.StepComputeMs);
        const int PhysHundred  = std::clamp(static_cast<int>(std::round((Phys.StepComputeMs - static_cast<float>(PhysWholeInt)) * 100.0f)), 0, 99);
        std::snprintf(PhysWhole, sizeof(PhysWhole), "%d", PhysWholeInt);
        std::snprintf(PhysFrac, sizeof(PhysFrac), ".%02d", PhysHundred);

        char PhysUnit[32]{};
        std::snprintf(PhysUnit, sizeof(PhysUnit), "ms  (@ %.0f Hz)", Phys.FixedStepHz);
        char PhysSub[80]{};
        std::snprintf(
            PhysSub,
            sizeof(PhysSub),
            "Jolt: %u bodies  |  %u constraints  |  %u triggers",
            Phys.ActiveBodies,
            Phys.ActiveConstraints,
            Phys.ActiveTriggerOverlaps);

        std::vector<float> OrderedPhysSamples(PhysicsStepHistoryMs.size());
        for (std::size_t Step = 0u; Step < OrderedPhysSamples.size(); ++Step)
        {
            const std::size_t Back = OrderedPhysSamples.size() - 1u - Step;
            OrderedPhysSamples[Step] = PhysicsStepHistoryMs[(PhysicsHistoryCursor + PhysicsStepHistoryMs.size() - 1u - (Back % PhysicsStepHistoryMs.size())) % PhysicsStepHistoryMs.size()];
        }

        char PhysBodiesBuf[40]{};
        std::snprintf(PhysBodiesBuf, sizeof(PhysBodiesBuf), "%u / %u", Phys.ActiveBodies, Phys.ActiveConstraints);
        char PhysStepsBuf[40]{};
        std::snprintf(PhysStepsBuf, sizeof(PhysStepsBuf), "%llu  (%llu logs)", static_cast<unsigned long long>(Phys.CompletedSteps), static_cast<unsigned long long>(Phys.DebugLogSequence));

        std::vector<DiagnosticsStatRow> PhysRows {
            { "Bodies / Constraints", PhysBodiesBuf                         },
            { "Trigger Overlaps",     FormatCount(Phys.ActiveTriggerOverlaps) },
            { "Materials",            FormatCount(Phys.RegisteredMaterials) },
            { "Sim Steps / Logs",     PhysStepsBuf                          },
        };
        const std::size_t MaxLogRows = std::min<std::size_t>(Phys.RecentLogLines.size(), 3u);
        for (std::size_t L = 0u; L < MaxLogRows; ++L)
        {
            char TagBuf[16]{};
            std::snprintf(TagBuf, sizeof(TagBuf), "Log #%zu", L + 1u);
            PhysRows.push_back({ TagBuf, Phys.RecentLogLines[Phys.RecentLogLines.size() - 1u - L] });
        }

        auto& Ch = Channels[4];
        Ch.PrimaryWhole    = PhysWhole;
        Ch.PrimaryFraction = PhysFrac;
        Ch.PrimaryUnit     = PhysUnit;
        Ch.SourceCaption   = PhysSub;
        Ch.DebugSummary    = Phys.LatestLogSummary.empty() ? "PhysicsDebugLog: idle" : Phys.LatestLogSummary;
        Ch.Samples         = std::move(OrderedPhysSamples);
        Ch.PlotMinBound    = 0.0f;
        Ch.PlotMaxBound    = 8.33f;
        Ch.BudgetThreshold = 2.0f;
        Ch.HasBudgetLine   = true;
        Ch.FixedPlotScale  = true;
        Ch.AccentColor     = ColorRgba{ 118, 196, 232, 240 };
        Ch.Rows            = std::move(PhysRows);
    }

    if (PopulateAllTabs || ActiveTabIdx == 5u)
    {
        const auto& Phys = LastPhysicsTelemetry;
        char VehWhole[16]{};
        char VehFrac[16]{};
        const int VehWholeInt = static_cast<int>(Phys.SpeedKmh);
        const int VehTenths   = std::clamp(static_cast<int>(std::round((Phys.SpeedKmh - static_cast<float>(VehWholeInt)) * 10.0f)), 0, 9);
        std::snprintf(VehWhole, sizeof(VehWhole), "%d", VehWholeInt);
        std::snprintf(VehFrac, sizeof(VehFrac), ".%d", VehTenths);

        char VehSub[80]{};
        std::snprintf(
            VehSub,
            sizeof(VehSub),
            "G%d  |  %.0f RPM  |  %+.2f bar  |  %u/4 wheels",
            Phys.ActiveGear,
            Phys.EngineRpm,
            Phys.BoostBar,
            Phys.WheelsInContact);
        char VehDebug[96]{};
        std::snprintf(
            VehDebug,
            sizeof(VehDebug),
            "Contact: %s  |  Surface: %s (%.2fx)",
            Phys.WheelContactModeLabel.c_str(),
            Phys.ActiveSurfaceLabel.c_str(),
            Phys.AvgSurfaceGrip);
        char VehEngBuf[48]{};
        std::snprintf(VehEngBuf, sizeof(VehEngBuf), "%.0f RPM  (%+.2f bar)", Phys.EngineRpm, Phys.BoostBar);
        char VehSurfBuf[48]{};
        std::snprintf(VehSurfBuf, sizeof(VehSurfBuf), "%s  (%.2fx)", Phys.ActiveSurfaceLabel.c_str(), Phys.AvgSurfaceGrip);
        char VehDfBuf[32]{};
        std::snprintf(VehDfBuf, sizeof(VehDfBuf), "%.0f N", Phys.DownforceNewtons);
        char VehFuelBuf[36]{};
        std::snprintf(VehFuelBuf, sizeof(VehFuelBuf), "%.1f / %.0f L", Phys.FuelLiters, Phys.FuelCapacityLiters);
        char VehTempBuf[28]{};
        std::snprintf(VehTempBuf, sizeof(VehTempBuf), "%.1f C", Phys.AvgTreadTempC);
        char VehAssistBuf[32]{};
        std::snprintf(
            VehAssistBuf,
            sizeof(VehAssistBuf),
            "%s / %s / %s",
            Phys.AbsActive ? "ABS" : "--",
            Phys.TcsActive ? "TCS" : "--",
            Phys.EscActive ? "ESC" : "--");

        auto& Ch = Channels[5];
        Ch.PrimaryWhole    = VehWhole;
        Ch.PrimaryFraction = VehFrac;
        Ch.PrimaryUnit     = "km/h";
        Ch.SourceCaption   = VehSub;
        Ch.DebugSummary    = VehDebug;
        Ch.AccentColor     = ColorRgba{ 238, 178, 96, 240 };
        Ch.Rows            = {
            { "Engine / Boost", VehEngBuf                 },
            { "Contact Mode",   Phys.WheelContactModeLabel },
            { "Surface / Grip", VehSurfBuf                },
            { "Aero Downforce", VehDfBuf                  },
            { "Fuel Remaining", VehFuelBuf                },
            { "Tire Tread",     VehTempBuf                },
            { "Assists",        VehAssistBuf              },
        };
    }

    DiagnosticsSession.Visible            = DiagnosticsVisible;
    DiagnosticsSession.Paused             = DiagnosticsPaused;
    DiagnosticsSession.ActiveChannelIndex = static_cast<uint32_t>(DiagnosticsCategory);

    DiagnosticsOverlaySpec Spec {};
    Spec.Title                   = "Diagnostics";
    Spec.ShortcutBadge           = "F3";
    Spec.FooterSampleLabel       = "Live per-tick";
    Spec.AllowDragResize         = false;
    Spec.ShowViewSpanControls    = true;
    Spec.DefaultWidthPx          = 388.0f;
    Spec.DefaultHeightPx         = 468.0f;
    Spec.Channels                = Channels;

    ControlPointer Pointer {};
    Pointer.X        = Input.PrimaryPointer.X;
    Pointer.Y        = Input.PrimaryPointer.Y;
    Pointer.Down     = Input.PrimaryPointer.Down;
    Pointer.Pressed  = Input.PrimaryPointer.Pressed;
    Pointer.Released = Input.PrimaryPointer.Released;

    const DiagnosticsOverlayResult OverlayOut = DiagnosticsOverlay::Construct(Surface, CanvasBounds, Spec, DiagnosticsSession, Pointer);
    DiagnosticsVisible  = DiagnosticsSession.Visible;
    DiagnosticsPaused   = DiagnosticsSession.Paused;
    DiagnosticsCategory = static_cast<DiagnosticsTabCategory>(OverlayOut.SelectedChannel);
}

Rectangle2D ViewportPanel::QueryConstructDialogBounds(Rectangle2D Bounds) const noexcept
{
    if (!ConstructRegistry.empty())
    {
        const float DialogW = std::min(860.0f, std::max(460.0f, Bounds.Width - 48.0f));
        const float DialogH = std::min(760.0f, std::max(380.0f, Bounds.Height - 48.0f));
        return {
            Bounds.Center().X - DialogW * 0.5f,
            Bounds.Center().Y - DialogH * 0.5f,
            DialogW,
            DialogH,
        };
    }
    const float DialogW = std::min(532.0f, std::max(300.0f, Bounds.Width - 36.0f));
    const float DialogH = std::min(346.0f, std::max(240.0f, Bounds.Height - 70.0f));
    return { Bounds.Center().X - DialogW * 0.5f, Bounds.Y + 94.0f, DialogW, DialogH };
}

void ViewportPanel::RenderConstructDialog(
    PixelSpace&             Overlay,
    Rectangle2D             Bounds,
    const PaneInputReading& Input,
    double                  Δt)
{
    const Rectangle2D Dialog = QueryConstructDialogBounds(Bounds);
    const Point2D     Cursor{ Input.PrimaryPointer.X, Input.PrimaryPointer.Y };

    // 1:1 HTML ProjectZeroEditor Construct Modal when ConstructRegistry is populated
    if (!ConstructRegistry.empty())
    {
        // Translucent dark backdrop behind the centered 860x760 modal
        Overlay.FillRectangle(Bounds, ColorRgba{ 8u, 8u, 8u, 152u }, 0.0f);

        // Modal shell: #171717, 1px #373737, 12px radius (HtmlMeasurements.json)
        Overlay.FillRectangle(Dialog, ColorRgba{ 23u, 23u, 23u, 255u }, 12.0f);
        Overlay.StrokeRectangle(Dialog, ColorRgba{ 55u, 55u, 55u, 255u }, 12.0f, 1.0f);

        Overlay.PushClip(Dialog);

        // Step 01 / 02 top header bar (64px height)
        const float HeaderH = 64.0f;
        Overlay.StrokeLine(
            { Dialog.X, Dialog.Y + HeaderH },
            { Dialog.Right(), Dialog.Y + HeaderH },
            ColorRgba{ 42u, 42u, 42u, 255u },
            1.0f);

        const bool InStepTwo = (ConstructStage == ConstructModalStage::Properties);

        // Breadcrumb: "01  Entities"  >  "02  Properties"
        const Rectangle2D StepOneBtn{ Dialog.X + 20.0f, Dialog.Y + 16.0f, 118.0f, 32.0f };
        const bool        StepOneHover = InStepTwo && StepOneBtn.Contains(Cursor);
        if (StepOneHover)
        {
            Overlay.FillRectangle(StepOneBtn, ColorRgba{ 36u, 36u, 36u, 255u }, 8.0f);
        }
        Overlay.FillRectangle(
            { StepOneBtn.X + 4.0f, StepOneBtn.Y + 6.0f, 22.0f, 20.0f },
            !InStepTwo ? ColorRgba{ 244u, 244u, 244u, 255u } : ColorRgba{ 44u, 44u, 44u, 255u },
            5.0f);
        WorkspaceAppearance::ConstructWeightedText(
            Overlay,
            FontWeightClass::Medium,
            { StepOneBtn.X + 8.5f, StepOneBtn.Y + 9.5f },
            10.0f,
            !InStepTwo ? ColorRgba{ 18u, 18u, 18u, 255u } : ColorRgba{ 176u, 176u, 176u, 255u },
            "01");
        WorkspaceAppearance::ConstructWeightedText(
            Overlay,
            FontWeightClass::Medium,
            { StepOneBtn.X + 34.0f, StepOneBtn.Y + 8.5f },
            13.0f,
            !InStepTwo ? ColorRgba{ 244u, 244u, 244u, 255u } : ColorRgba{ 156u, 156u, 156u, 255u },
            "Entities");
        if (StepOneHover && Input.PrimaryPointer.Pressed)
        {
            ConstructStage              = ConstructModalStage::Entities;
            ConstructTitleEditor.Active = false;
        }

        // Chevron separator
        WorkspaceAppearance::ConstructWeightedText(
            Overlay,
            FontWeightClass::Regular,
            { StepOneBtn.Right() + 8.0f, Dialog.Y + 23.0f },
            13.0f,
            ColorRgba{ 86u, 86u, 86u, 255u },
            ">");

        const Rectangle2D StepTwoBadge{ StepOneBtn.Right() + 28.0f, Dialog.Y + 16.0f, 132.0f, 32.0f };
        Overlay.FillRectangle(
            { StepTwoBadge.X + 4.0f, StepTwoBadge.Y + 6.0f, 22.0f, 20.0f },
            InStepTwo ? ColorRgba{ 244u, 244u, 244u, 255u } : ColorRgba{ 36u, 36u, 36u, 255u },
            5.0f);
        WorkspaceAppearance::ConstructWeightedText(
            Overlay,
            FontWeightClass::Medium,
            { StepTwoBadge.X + 8.5f, StepTwoBadge.Y + 9.5f },
            10.0f,
            InStepTwo ? ColorRgba{ 18u, 18u, 18u, 255u } : ColorRgba{ 112u, 112u, 112u, 255u },
            "02");
        WorkspaceAppearance::ConstructWeightedText(
            Overlay,
            FontWeightClass::Medium,
            { StepTwoBadge.X + 34.0f, StepTwoBadge.Y + 8.5f },
            13.0f,
            InStepTwo ? ColorRgba{ 244u, 244u, 244u, 255u } : ColorRgba{ 112u, 112u, 112u, 255u },
            "Properties");

        // Close button + optional Content Browser pill
        const Rectangle2D CloseBtn{ Dialog.Right() - 44.0f, Dialog.Y + 18.0f, 28.0f, 28.0f };
        const bool        CloseHov = CloseBtn.Contains(Cursor);
        Overlay.FillCircle(CloseBtn.Center(), 14.0f, CloseHov ? ColorRgba{ 48u, 48u, 48u, 255u } : ColorRgba{ 34u, 34u, 34u, 255u });
        VectorIconRepository::ConstructControl(
            Overlay,
            ControlIcon::CloseCross,
            VectorIconPlacement{ CloseBtn.X + 7.5f, CloseBtn.Y + 7.5f, 13.0f, ColorRgba{ 184u, 184u, 184u, 255u }, 1.85f });
        if (CloseHov && Input.PrimaryPointer.Pressed)
        {
            ConstructSheetOpen = false;
        }

        if (OpenContentBrowserCallback)
        {
            const Rectangle2D BrowserBtn{ CloseBtn.X - 138.0f, Dialog.Y + 19.0f, 126.0f, 26.0f };
            const bool        BrowserHov = BrowserBtn.Contains(Cursor);
            Overlay.FillRectangle(BrowserBtn, BrowserHov ? ColorRgba{ 46u, 42u, 34u, 255u } : ColorRgba{ 32u, 32u, 34u, 255u }, 13.0f);
            Overlay.StrokeRectangle(BrowserBtn, BrowserHov ? WorkspaceSurfaceColors::SelectionAmber : ColorRgba{ 62u, 62u, 66u, 255u }, 13.0f, 1.0f);
            WorkspaceAppearance::ConstructWeightedText(
                Overlay,
                FontWeightClass::Medium,
                { BrowserBtn.X + 15.0f, BrowserBtn.Y + 6.5f },
                10.5f,
                BrowserHov ? WorkspaceSurfaceColors::SelectionAmber : ColorRgba{ 214u, 214u, 218u, 255u },
                "Content Browser");
            if (BrowserHov && Input.PrimaryPointer.Pressed)
            {
                ConstructSheetOpen = false;
                OpenContentBrowserCallback();
            }
        }

        if (!InStepTwo)
        {
            // Step 01: 7-category left rail (138px) + Search bar + scrollable 161x116 entity grid
            WorkspaceAppearance::ForwardInputToTextBuffer(ConstructSearchEditor, Input, Δt);

            const float RailW = 138.0f;
            Overlay.StrokeLine(
                { Dialog.X + RailW, Dialog.Y + HeaderH },
                { Dialog.X + RailW, Dialog.Bottom() },
                ColorRgba{ 42u, 42u, 42u, 255u },
                1.0f);

            const std::array<std::pair<const char*, ConstructCategoryRail>, 7> Rails = {{
                { "All",         ConstructCategoryRail::All         },
                { "Environment", ConstructCategoryRail::Environment },
                { "Weather",     ConstructCategoryRail::Weather     },
                { "Cameras",     ConstructCategoryRail::Cameras     },
                { "Geometry",    ConstructCategoryRail::Geometry    },
                { "Lighting",    ConstructCategoryRail::Lighting    },
                { "Vehicle",     ConstructCategoryRail::Vehicle     },
            }};

            for (std::size_t Idx = 0u; Idx < Rails.size(); ++Idx)
            {
                const Rectangle2D RailRow{
                    Dialog.X + 12.0f,
                    Dialog.Y + HeaderH + 16.0f + static_cast<float>(Idx) * 38.0f,
                    RailW - 24.0f,
                    32.0f,
                };
                const bool Active  = (ConstructRail == Rails[Idx].second);
                const bool Hovered = RailRow.Contains(Cursor);
                if (Active)
                {
                    Overlay.FillRectangle(RailRow, ColorRgba{ 244u, 244u, 244u, 255u }, 8.0f);
                }
                else if (Hovered)
                {
                    Overlay.FillRectangle(RailRow, ColorRgba{ 36u, 36u, 36u, 255u }, 8.0f);
                }

                WorkspaceAppearance::ConstructWeightedText(
                    Overlay,
                    Active ? FontWeightClass::Medium : FontWeightClass::Regular,
                    { RailRow.X + 12.0f, RailRow.Y + 9.0f },
                    11.5f,
                    Active ? ColorRgba{ 18u, 18u, 18u, 255u } : ColorRgba{ 168u, 168u, 168u, 255u },
                    Rails[Idx].first);

                if (Hovered && Input.PrimaryPointer.Pressed)
                {
                    ConstructRail        = Rails[Idx].second;
                    ConstructGridScrollY = 0.0f;
                }
            }

            // Right content area: Search input (38px height) + Grid
            const float ContentX = Dialog.X + RailW + 18.0f;
            const float ContentW = std::max(180.0f, Dialog.Right() - 18.0f - ContentX);

            const Rectangle2D SearchBox{ ContentX, Dialog.Y + HeaderH + 16.0f, ContentW, 38.0f };
            Overlay.FillRectangle(SearchBox, ColorRgba{ 30u, 30u, 30u, 255u }, 10.0f);
            Overlay.StrokeRectangle(
                SearchBox,
                ConstructSearchEditor.Active ? ColorRgba{ 126u, 132u, 146u, 255u } : ColorRgba{ 52u, 52u, 52u, 255u },
                10.0f,
                1.0f);
            VectorIconRepository::ConstructControl(
                Overlay,
                ControlIcon::SearchGlass,
                VectorIconPlacement{ SearchBox.X + 12.0f, SearchBox.Y + 11.5f, 15.0f, ColorRgba{ 118u, 118u, 118u, 255u }, 1.85f });

            if (Input.PrimaryPointer.Pressed)
            {
                if (SearchBox.Contains(Cursor))
                {
                    if (!ConstructSearchEditor.Active)
                    {
                        ConstructSearchEditor.Active          = true;
                        ConstructSearchEditor.Caret           = ConstructSearchEditor.Length;
                        ConstructSearchEditor.SelectionAnchor = ConstructSearchEditor.Caret;
                    }
                }
                else if (ConstructSearchEditor.Active)
                {
                    ConstructSearchEditor.Finalize();
                }
            }

            const std::string_view SearchView(ConstructSearchEditor.Text, ConstructSearchEditor.Length);
            if (SearchView.empty() && !ConstructSearchEditor.Active)
            {
                WorkspaceAppearance::ConstructWeightedText(
                    Overlay,
                    FontWeightClass::Regular,
                    { SearchBox.X + 36.0f, SearchBox.Y + 12.0f },
                    11.5f,
                    ColorRgba{ 110u, 110u, 110u, 255u },
                    "Search entities...");
            }
            else
            {
                WorkspaceAppearance::ConstructTruncatedText(
                    Overlay,
                    FontWeightClass::Regular,
                    { SearchBox.X + 36.0f, SearchBox.Y + 12.0f },
                    SearchBox.Width - 54.0f,
                    11.5f,
                    WorkspaceSurfaceColors::PrimaryInk,
                    SearchView);
            }

            // Filter registry entries by active rail & search query
            std::vector<const ConstructRegistryEntry*> Filtered{};
            Filtered.reserve(ConstructRegistry.size());
            for (const ConstructRegistryEntry& Entry : ConstructRegistry)
            {
                if (ConstructRail != ConstructCategoryRail::All && Entry.Rail != ConstructRail)
                {
                    continue;
                }
                if (!SearchView.empty() &&
                    !CaseInsensitiveMatch(Entry.Title, SearchView) &&
                    !CaseInsensitiveMatch(Entry.CategoryLabel, SearchView))
                {
                    continue;
                }
                Filtered.push_back(&Entry);
            }

            const Rectangle2D GridViewport{
                ContentX,
                SearchBox.Bottom() + 14.0f,
                ContentW,
                std::max(80.0f, Dialog.Bottom() - 16.0f - (SearchBox.Bottom() + 14.0f)),
            };

            const float    CellGap = 12.0f;
            const uint32_t Columns = std::max(1u, static_cast<uint32_t>((GridViewport.Width + CellGap) / (161.0f + CellGap)));
            const float    TileW   = std::floor((GridViewport.Width - static_cast<float>(Columns - 1u) * CellGap) / static_cast<float>(Columns));
            const float    TileH   = 116.0f;
            const uint32_t RowCount = (static_cast<uint32_t>(Filtered.size()) + Columns - 1u) / Columns;
            const float    ContentH = static_cast<float>(RowCount) * TileH +
                                      static_cast<float>(RowCount > 0u ? RowCount - 1u : 0u) * CellGap;
            const float    MaxScroll = std::max(0.0f, ContentH - GridViewport.Height);

            if (GridViewport.Contains(Cursor) && std::fabs(Input.WheelDeltaY) > 1.0e-4f)
            {
                ConstructGridScrollY -= Input.WheelDeltaY * 40.0f;
            }
            ConstructGridScrollY = std::clamp(ConstructGridScrollY, 0.0f, MaxScroll);

            const char* HoveredDisabledTip = nullptr;

            Overlay.PushClip(GridViewport);
            for (std::size_t Idx = 0u; Idx < Filtered.size(); ++Idx)
            {
                const ConstructRegistryEntry& Entry = *Filtered[Idx];
                const uint32_t Col   = static_cast<uint32_t>(Idx) % Columns;
                const uint32_t Row   = static_cast<uint32_t>(Idx) / Columns;
                const float    CellX = GridViewport.X + static_cast<float>(Col) * (TileW + CellGap);
                const float    CellY = GridViewport.Y + static_cast<float>(Row) * (TileH + CellGap) - ConstructGridScrollY;

                if (CellY + TileH < GridViewport.Y || CellY > GridViewport.Bottom())
                {
                    continue;
                }

                const Rectangle2D Cell{ CellX, CellY, TileW, TileH };
                const bool        Hovered = GridViewport.Contains(Cursor) && Cell.Contains(Cursor);
                const float       TileAlpha = Entry.Disabled ? 0.38f : 1.0f;

                if (Entry.Disabled)
                {
                    Overlay.FillRectangle(Cell, ColorRgba{ 26u, 26u, 26u, 255u }, 10.0f);
                    Overlay.StrokeRectangle(Cell, ColorRgba{ 40u, 40u, 40u, 255u }, 10.0f, 1.0f);
                    if (Hovered && !Entry.DisabledReason.empty())
                    {
                        HoveredDisabledTip = Entry.DisabledReason.c_str();
                    }
                }
                else
                {
                    Overlay.FillRectangle(Cell, Hovered ? ColorRgba{ 44u, 44u, 44u, 255u } : ColorRgba{ 32u, 32u, 32u, 255u }, 10.0f);
                    Overlay.StrokeRectangle(
                        Cell,
                        Hovered ? ColorRgba{ 92u, 92u, 92u, 255u } : ColorRgba{ 48u, 48u, 48u, 255u },
                        10.0f,
                        1.0f);
                }

                // Centered 46px vector icon
                const float   IconSide = 46.0f;
                const Point2D IconPos{ Cell.Center().X - IconSide * 0.5f, Cell.Y + 18.0f };
                if (Entry.Symbol != EnvironmentSymbolCategory::None)
                {
                    WorkspaceAppearance::ConstructEnvironmentSymbolIcon(Overlay, Entry.Symbol, IconPos, IconSide, TileAlpha);
                }
                else
                {
                    WorkspaceAppearance::ConstructSlotCategoryIcon(
                        Overlay,
                        Entry.FallbackIcon,
                        IconPos,
                        IconSide,
                        WorkspaceSurfaceColors::SageCollection,
                        TileAlpha);
                }

                // Optional top-right status pill ("Added", "1 / 6", "Soon")
                if (!Entry.BadgeText.empty())
                {
                    const float BadgeTextW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Medium, 9.0f, Entry.BadgeText);
                    const Rectangle2D BadgeRect{
                        Cell.Right() - BadgeTextW - 18.0f,
                        Cell.Y + 8.0f,
                        BadgeTextW + 10.0f,
                        16.0f,
                    };
                    Overlay.FillRectangle(
                        BadgeRect,
                        Entry.Disabled ? ColorRgba{ 36u, 36u, 36u, 255u } : ColorRgba{ 44u, 46u, 52u, 255u },
                        8.0f);
                    WorkspaceAppearance::ConstructWeightedText(
                        Overlay,
                        FontWeightClass::Medium,
                        { BadgeRect.X + 5.0f, BadgeRect.Y + 3.0f },
                        9.0f,
                        Entry.Disabled ? ColorRgba{ 138u, 138u, 138u, 255u } : ColorRgba{ 196u, 206u, 224u, 255u },
                        Entry.BadgeText);
                }

                // Centered tile title
                const float MaxTitleW = Cell.Width - 16.0f;
                const float TitleW    = std::min(
                    MaxTitleW,
                    WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 12.0f, Entry.Title));
                WorkspaceAppearance::ConstructTruncatedText(
                    Overlay,
                    FontWeightClass::Regular,
                    { Cell.Center().X - TitleW * 0.5f, Cell.Bottom() - 28.0f },
                    MaxTitleW,
                    12.0f,
                    Entry.Disabled ? ColorRgba{ 120u, 120u, 120u, 255u } : WorkspaceSurfaceColors::PrimaryInk,
                    Entry.Title);

                if (!Entry.Disabled && Hovered && Input.PrimaryPointer.Pressed)
                {
                    SelectConstructPreviewEntry(Entry.RegistryKey);
                }
            }
            Overlay.PopClip();

            // Hover tooltip for disabled Construct tiles
            if (HoveredDisabledTip != nullptr && HoveredDisabledTip[0] != '\0')
            {
                const float TipTextW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 10.0f, HoveredDisabledTip);
                const float TipW     = std::clamp(TipTextW + 18.0f, 96.0f, 260.0f);
                const Rectangle2D TipRect{
                    std::clamp(Cursor.X + 12.0f, Dialog.X + 8.0f, Dialog.Right() - TipW - 8.0f),
                    std::clamp(Cursor.Y + 14.0f, Dialog.Y + 8.0f, Dialog.Bottom() - 32.0f),
                    TipW,
                    24.0f,
                };
                Overlay.FillRectangle(TipRect, ColorRgba{ 16u, 16u, 16u, 248u }, 6.0f);
                Overlay.StrokeRectangle(TipRect, ColorRgba{ 68u, 68u, 68u, 255u }, 6.0f, 1.0f);
                WorkspaceAppearance::ConstructWeightedText(
                    Overlay,
                    FontWeightClass::Regular,
                    { TipRect.X + 9.0f, TipRect.Y + 6.5f },
                    10.0f,
                    ColorRgba{ 196u, 196u, 196u, 255u },
                    HoveredDisabledTip);
            }
        }
        else
        {
            // Step 02: Properties preview + editable display name + Cancel / "Add to scene +"
            WorkspaceAppearance::ForwardInputToTextBuffer(ConstructTitleEditor, Input, Δt);

            const ConstructRegistryEntry* SelectedEntry = nullptr;
            for (const ConstructRegistryEntry& Entry : ConstructRegistry)
            {
                if (Entry.RegistryKey == ConstructSelectedKey)
                {
                    SelectedEntry = &Entry;
                    break;
                }
            }

            if (SelectedEntry == nullptr)
            {
                ConstructStage = ConstructModalStage::Entities;
            }
            else
            {
                const float BodyPadX  = 32.0f;
                const float BodyTopY  = Dialog.Y + HeaderH + 28.0f;
                const float BodyW     = Dialog.Width - BodyPadX * 2.0f;

                // Preview header block
                const Rectangle2D PreviewBox{ Dialog.X + BodyPadX, BodyTopY, BodyW, 108.0f };
                Overlay.FillRectangle(PreviewBox, ColorRgba{ 30u, 30u, 30u, 255u }, 12.0f);
                Overlay.StrokeRectangle(PreviewBox, ColorRgba{ 48u, 48u, 48u, 255u }, 12.0f, 1.0f);

                const Point2D PreviewIconPos{ PreviewBox.X + 24.0f, PreviewBox.Center().Y - 28.0f };
                if (SelectedEntry->Symbol != EnvironmentSymbolCategory::None)
                {
                    WorkspaceAppearance::ConstructEnvironmentSymbolIcon(Overlay, SelectedEntry->Symbol, PreviewIconPos, 56.0f, 1.0f);
                }
                else
                {
                    WorkspaceAppearance::ConstructSlotCategoryIcon(Overlay, SelectedEntry->FallbackIcon, PreviewIconPos, 56.0f);
                }

                WorkspaceAppearance::ConstructWeightedText(
                    Overlay,
                    FontWeightClass::Medium,
                    { PreviewBox.X + 96.0f, PreviewBox.Y + 22.0f },
                    17.0f,
                    WorkspaceSurfaceColors::PrimaryInk,
                    SelectedEntry->Title);

                const std::string Subtitle = SelectedEntry->FolderCaption.empty()
                                                 ? SelectedEntry->CategoryLabel
                                                 : (SelectedEntry->CategoryLabel + "  •  Folder: " + SelectedEntry->FolderCaption);
                WorkspaceAppearance::ConstructWeightedText(
                    Overlay,
                    FontWeightClass::Regular,
                    { PreviewBox.X + 96.0f, PreviewBox.Y + 46.0f },
                    11.0f,
                    ColorRgba{ 148u, 152u, 160u, 255u },
                    Subtitle);

                if (!SelectedEntry->Description.empty())
                {
                    WorkspaceAppearance::ConstructTruncatedText(
                        Overlay,
                        FontWeightClass::Regular,
                        { PreviewBox.X + 96.0f, PreviewBox.Y + 68.0f },
                        PreviewBox.Width - 116.0f,
                        11.0f,
                        ColorRgba{ 176u, 176u, 176u, 255u },
                        SelectedEntry->Description);
                }

                // Editable Name field
                const float FieldY = PreviewBox.Bottom() + 28.0f;
                WorkspaceAppearance::ConstructWeightedText(
                    Overlay,
                    FontWeightClass::Medium,
                    { Dialog.X + BodyPadX, FieldY },
                    11.5f,
                    ColorRgba{ 186u, 186u, 186u, 255u },
                    "Name");

                const Rectangle2D NameBox{ Dialog.X + BodyPadX, FieldY + 22.0f, BodyW, 40.0f };
                Overlay.FillRectangle(NameBox, ColorRgba{ 28u, 28u, 28u, 255u }, 10.0f);
                Overlay.StrokeRectangle(
                    NameBox,
                    ConstructTitleEditor.Active ? ColorRgba{ 138u, 144u, 158u, 255u } : ColorRgba{ 54u, 54u, 54u, 255u },
                    10.0f,
                    1.0f);

                if (Input.PrimaryPointer.Pressed)
                {
                    if (NameBox.Contains(Cursor))
                    {
                        if (!ConstructTitleEditor.Active)
                        {
                            ConstructTitleEditor.Active          = true;
                            ConstructTitleEditor.Caret           = ConstructTitleEditor.Length;
                            ConstructTitleEditor.SelectionAnchor = ConstructTitleEditor.Caret;
                        }
                    }
                    else if (ConstructTitleEditor.Active)
                    {
                        ConstructTitleEditor.Finalize();
                    }
                }

                const std::string_view NameView(ConstructTitleEditor.Text, ConstructTitleEditor.Length);
                WorkspaceAppearance::ConstructTruncatedText(
                    Overlay,
                    FontWeightClass::Regular,
                    { NameBox.X + 14.0f, NameBox.Y + 12.5f },
                    NameBox.Width - 28.0f,
                    12.5f,
                    WorkspaceSurfaceColors::PrimaryInk,
                    NameView.empty() ? std::string_view(SelectedEntry->Title) : NameView);

                // Footer action bar (66px height)
                const float FooterY = Dialog.Bottom() - 66.0f;
                Overlay.StrokeLine(
                    { Dialog.X, FooterY },
                    { Dialog.Right(), FooterY },
                    ColorRgba{ 42u, 42u, 42u, 255u },
                    1.0f);

                const Rectangle2D CancelBtn{ Dialog.X + BodyPadX, FooterY + 14.0f, 96.0f, 38.0f };
                const bool        CancelHov = CancelBtn.Contains(Cursor);
                Overlay.FillRectangle(CancelBtn, CancelHov ? ColorRgba{ 44u, 44u, 44u, 255u } : ColorRgba{ 32u, 32u, 32u, 255u }, 10.0f);
                Overlay.StrokeRectangle(CancelBtn, ColorRgba{ 54u, 54u, 54u, 255u }, 10.0f, 1.0f);
                WorkspaceAppearance::ConstructWeightedText(
                    Overlay,
                    FontWeightClass::Medium,
                    { CancelBtn.X + 26.0f, CancelBtn.Y + 12.0f },
                    12.0f,
                    ColorRgba{ 212u, 212u, 212u, 255u },
                    "Cancel");

                const Rectangle2D AddBtn{ Dialog.Right() - BodyPadX - 156.0f, FooterY + 14.0f, 156.0f, 38.0f };
                const bool        AddHov = AddBtn.Contains(Cursor);
                Overlay.FillRectangle(AddBtn, AddHov ? ColorRgba{ 255u, 255u, 255u, 255u } : ColorRgba{ 238u, 238u, 238u, 255u }, 10.0f);
                WorkspaceAppearance::ConstructWeightedText(
                    Overlay,
                    FontWeightClass::Medium,
                    { AddBtn.X + 26.0f, AddBtn.Y + 12.0f },
                    12.0f,
                    ColorRgba{ 18u, 18u, 18u, 255u },
                    "Add to scene +");

                if (CancelHov && Input.PrimaryPointer.Pressed)
                {
                    ConstructStage              = ConstructModalStage::Entities;
                    ConstructTitleEditor.Active = false;
                }
                else if ((AddHov && Input.PrimaryPointer.Pressed) || (Input.EnterPressed && ConstructStage == ConstructModalStage::Properties))
                {
                    const std::string_view FinalTitle = NameView.empty()
                                                            ? std::string_view(SelectedEntry->DefaultTitle.empty() ? SelectedEntry->Title : SelectedEntry->DefaultTitle)
                                                            : NameView;
                    const std::string KeyCopy(SelectedEntry->RegistryKey);
                    const std::string TitleCopy(FinalTitle);
                    ConstructSheetOpen          = false;
                    ConstructStage              = ConstructModalStage::Entities;
                    ConstructTitleEditor.Active = false;
                    if (OnConstructApply)
                    {
                        OnConstructApply(KeyCopy, TitleCopy);
                    }
                }
            }
        }

        Overlay.PopClip();
        return;
    }

    Overlay.FillRectangle(Dialog, ColorRgba{ 23, 23, 23, 254 }, 14.0f);
    Overlay.StrokeRectangle(Dialog, ColorRgba{ 58, 58, 58, 255 }, 14.0f, 1.0f);

    Overlay.PushClip(Dialog);

    // Header
    WorkspaceAppearance::ConstructConstructIcon(Overlay, { Dialog.X + 18.0f, Dialog.Y + 16.0f }, 18.0f, WorkspaceSurfaceColors::PrimaryInk);
    WorkspaceAppearance::ConstructWeightedText(Overlay, FontWeightClass::Regular, { Dialog.X + 44.0f, Dialog.Y + 16.0f }, 14.0f, WorkspaceSurfaceColors::PrimaryInk, "Construct");
    WorkspaceAppearance::ConstructWeightedText(Overlay, FontWeightClass::Regular, { Dialog.X + 118.0f, Dialog.Y + 19.0f }, 9.5f, WorkspaceSurfaceColors::FaintInk, "Ctrl+A");

    const Rectangle2D CloseBtn{ Dialog.Right() - 38.0f, Dialog.Y + 12.0f, 26.0f, 26.0f };
    if (CloseBtn.Contains(Cursor))
    {
        Overlay.FillCircle(CloseBtn.Center(), 13.0f, ColorRgba{ 44, 44, 44, 255 });
    }
    VectorIconRepository::ConstructControl(Overlay, ControlIcon::CloseCross, VectorIconPlacement{ CloseBtn.X + 6.5f, CloseBtn.Y + 6.5f, 13.0f, ColorRgba{ 168, 168, 168, 255 }, 1.85f });
    if (CloseBtn.Contains(Cursor) && Input.PrimaryPointer.Pressed)
    {
        ConstructSheetOpen = false;
    }

    if (OpenContentBrowserCallback)
    {
        const Rectangle2D BrowserBtn{ CloseBtn.X - 134.0f, Dialog.Y + 12.0f, 124.0f, 26.0f };
        const bool        BrowserHov = BrowserBtn.Contains(Cursor);
        Overlay.FillRectangle(BrowserBtn, BrowserHov ? ColorRgba{ 46, 42, 34, 255 } : ColorRgba{ 32, 32, 34, 255 }, 13.0f);
        Overlay.StrokeRectangle(BrowserBtn, BrowserHov ? WorkspaceSurfaceColors::SelectionAmber : ColorRgba{ 62, 62, 66, 255 }, 13.0f, 1.0f);
        WorkspaceAppearance::ConstructWeightedText(
            Overlay,
            FontWeightClass::Medium,
            { BrowserBtn.X + 14.0f, BrowserBtn.Y + 6.5f },
            10.5f,
            BrowserHov ? WorkspaceSurfaceColors::SelectionAmber : ColorRgba{ 214, 214, 218, 255 },
            "Content Browser");
        if (BrowserHov && Input.PrimaryPointer.Pressed)
        {
            ConstructSheetOpen = false;
            OpenContentBrowserCallback();
        }
    }

    Overlay.StrokeLine({ Dialog.X, Dialog.Y + 48.0f }, { Dialog.Right(), Dialog.Y + 48.0f }, WorkspaceSurfaceColors::HairlineLight, 1.0f);

    {
        // Generic minimal layout preserved 1:1 for WorkspacePanesValidation
        const float RailW = 128.0f;
        Overlay.StrokeLine({ Dialog.X + RailW, Dialog.Y + 48.0f }, { Dialog.X + RailW, Dialog.Bottom() }, WorkspaceSurfaceColors::HairlineLight, 1.0f);

        const std::array<std::pair<const char*, ConstructCategoryRail>, 3> Rails = {{
            { "All",          ConstructCategoryRail::All          },
            { "Items",        ConstructCategoryRail::ScenePrimitives },
            { "Organization", ConstructCategoryRail::Organization },
        }};
        for (std::size_t Idx = 0u; Idx < Rails.size(); ++Idx)
        {
            const Rectangle2D RailRow{ Dialog.X + 10.0f, Dialog.Y + 60.0f + static_cast<float>(Idx) * 32.0f, RailW - 20.0f, 28.0f };
            const bool        Active = (ConstructRail == Rails[Idx].second);
            if (Active || RailRow.Contains(Cursor))
            {
                Overlay.FillRectangle(RailRow, Active ? ColorRgba{ 44, 44, 44, 255 } : ColorRgba{ 33, 33, 33, 255 }, 8.0f);
            }
            WorkspaceAppearance::ConstructWeightedText(
                Overlay,
                FontWeightClass::Regular,
                { RailRow.X + 10.0f, RailRow.Y + 7.5f },
                11.0f,
                Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 158, 158, 158, 255 },
                Rails[Idx].first);
            if (RailRow.Contains(Cursor) && Input.PrimaryPointer.Pressed)
            {
                ConstructRail = Rails[Idx].second;
            }
        }

        const float    GridX    = Dialog.X + RailW + 14.0f;
        const float    GridW    = std::max(96.0f, Dialog.Right() - 14.0f - GridX);
        const float    CellGap  = 10.0f;
        const uint32_t Columns  = std::max(1u, static_cast<uint32_t>((GridW + CellGap) / (108.0f + CellGap)));
        const float    TileSide = std::floor((GridW - static_cast<float>(Columns - 1u) * CellGap) / static_cast<float>(Columns));

        struct ConstructEntryView
        {
            std::string_view      Label;
            std::string_view      Caption;
            ConstructSlotCategory Category;
            int32_t               TemplateIndex;
        };
        std::vector<ConstructEntryView> Choices{};

        if (ConstructRail != ConstructCategoryRail::Organization)
        {
            if (AttachedOutliner != nullptr)
            {
                const auto Templates = AttachedOutliner->QueryConstructTemplates();
                for (std::size_t Idx = 0u; Idx < Templates.size(); ++Idx)
                {
                    if (CaseInsensitiveMatch(Templates[Idx].DropdownLabel, std::string_view(ConstructSearchEditor.Text, ConstructSearchEditor.Length)))
                    {
                        Choices.push_back({ Templates[Idx].DropdownLabel, Templates[Idx].CategoryTitle, Templates[Idx].Category, static_cast<int32_t>(Idx) });
                    }
                }
            }
            else
            {
                Choices.push_back({ "Add Item 1", "Type 1", ConstructSlotCategory::GeometryVolume, 0 });
                Choices.push_back({ "Add Item 2", "Type 2", ConstructSlotCategory::LayerGroup, 1 });
                Choices.push_back({ "Add Item 3", "Type 3", ConstructSlotCategory::PointLuminaire, 2 });
                Choices.push_back({ "Add Item 4", "Type 4", ConstructSlotCategory::OpticsCamera, 3 });
            }
        }
        if (ConstructRail != ConstructCategoryRail::ScenePrimitives)
        {
            Choices.push_back({ "+ Add Folder", "Collection", ConstructSlotCategory::Folder, -1 });
        }

        for (std::size_t Idx = 0u; Idx < Choices.size(); ++Idx)
        {
            const uint32_t Col   = static_cast<uint32_t>(Idx) % Columns;
            const uint32_t Row   = static_cast<uint32_t>(Idx) / Columns;
            const float    CellX = GridX + static_cast<float>(Col) * (TileSide + CellGap);
            const float    CellY = Dialog.Y + 60.0f + static_cast<float>(Row) * (TileSide + CellGap);
            if (CellY + TileSide > Dialog.Bottom() - 8.0f)
            {
                break;
            }
            const Rectangle2D Cell{ CellX, CellY, TileSide, TileSide };
            const bool        Hovered = Cell.Contains(Cursor);

            Overlay.FillRectangle(Cell, Hovered ? ColorRgba{ 43, 43, 43, 255 } : ColorRgba{ 32, 32, 32, 255 }, 12.0f);
            Overlay.StrokeRectangle(Cell, Hovered ? WorkspaceSurfaceColors::SelectionAmber : ColorRgba{ 58, 58, 58, 255 }, 12.0f, 1.0f);

            const float IconSide = std::clamp(TileSide * 0.38f, 28.0f, 46.0f);
            WorkspaceAppearance::ConstructSlotCategoryIcon(
                Overlay,
                Choices[Idx].Category,
                { Cell.Center().X - IconSide * 0.5f, Cell.Y + TileSide * 0.16f },
                IconSide);

            const float LabelMaxW = TileSide - 14.0f;
            const float LabelW    = std::min(
                LabelMaxW,
                WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 11.5f, Choices[Idx].Label));
            WorkspaceAppearance::ConstructTruncatedText(
                Overlay,
                FontWeightClass::Regular,
                { Cell.Center().X - LabelW * 0.5f, Cell.Bottom() - 34.0f },
                LabelMaxW,
                11.5f,
                WorkspaceSurfaceColors::PrimaryInk,
                Choices[Idx].Label);

            const float CapW = std::min(
                LabelMaxW,
                WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 9.0f, Choices[Idx].Caption));
            WorkspaceAppearance::ConstructTruncatedText(
                Overlay,
                FontWeightClass::Regular,
                { Cell.Center().X - CapW * 0.5f, Cell.Bottom() - 18.0f },
                LabelMaxW,
                9.0f,
                WorkspaceSurfaceColors::MutedInk,
                Choices[Idx].Caption);

            if (Hovered && Input.PrimaryPointer.Pressed)
            {
                if (AttachedOutliner != nullptr)
                {
                    if (Choices[Idx].TemplateIndex >= 0)
                    {
                        AttachedOutliner->ConstructFromTemplate(static_cast<uint32_t>(Choices[Idx].TemplateIndex));
                    }
                    else
                    {
                        AttachedOutliner->ConstructFolder("Folder");
                    }
                }
                ConstructSheetOpen = false;
            }
        }

        Overlay.PopClip();
        return;
    }
}

void ViewportPanel::RenderSettingsSheet(
    PixelSpace&             Overlay,
    Rectangle2D             Bounds,
    Point2D                 GearButtonRightBottom,
    const PaneInputReading& Input)
{
    const float SheetW = 286.0f;
    // Dedicated Render Settings panel: height adapts cleanly to both active section and active render engine.
    const uint32_t ActiveEngine = DisplaySettings.RenderEngineIndex;
    const float RenderSecH = (ActiveEngine == 0u) ? 420.0f
                           : (ActiveEngine >= 4u) ? 344.0f
                           : (ActiveEngine == 2u) ? 592.0f
                           : 560.0f;
    const float LightsSecH = (ActiveEngine == 2u) ? 236.0f
                           : (ActiveEngine == 1u || ActiveEngine == 3u) ? 168.0f
                           : 146.0f;
    const std::array<float, 5> SectionHeights = {{ RenderSecH, LightsSecH, 240.0f, 360.0f, 380.0f }};
    const float SheetH = std::min(
        SectionHeights[std::min(4u, RenderSettingsSection)],
        std::max(146.0f, Bounds.Height - 22.0f));
    const float SheetX = std::clamp(GearButtonRightBottom.X - SheetW, Bounds.X + 10.0f, std::max(Bounds.X + 10.0f, Bounds.Right() - SheetW - 10.0f));
    const float SheetY = GearButtonRightBottom.Y + 6.0f;
    const Rectangle2D Sheet{ SheetX, SheetY, SheetW, SheetH };

    const Point2D Cursor{ Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    Overlay.FillRectangle(Sheet, WorkspaceSurfaceColors::OverlaySheet, 16.0f);
    Overlay.StrokeRectangle(Sheet, ColorRgba{ 255, 255, 255, 30 }, 16.0f, 1.0f);

    WorkspaceAppearance::ConstructWeightedText(
        Overlay,
        FontWeightClass::Medium,
        { Sheet.X + 16.0f, Sheet.Y + 14.0f },
        9.5f,
        ColorRgba{ 138, 138, 138, 255 },
        "RENDER SETTINGS");

    // Section pills mirror the Render header menu (switch sections without reopening it)
    {
        constexpr std::array<const char*, 5> SectionLabels = {{ "Render", "Lights", "PT", "Nanite", "Sky" }};
        const float PillW = (SheetW - 32.0f - 16.0f) / 5.0f;
        for (uint32_t SecIdx = 0u; SecIdx < 5u; ++SecIdx)
        {
            const Rectangle2D Pill{ Sheet.X + 16.0f + static_cast<float>(SecIdx) * (PillW + 4.0f), Sheet.Y + 32.0f, PillW, 20.0f };
            const bool Active = (RenderSettingsSection == SecIdx);
            Overlay.FillRectangle(Pill, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 10.0f);
            Overlay.StrokeRectangle(Pill, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 10.0f, 1.0f);
            const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 8.5f, SectionLabels[SecIdx]);
            WorkspaceAppearance::ConstructWeightedText(
                Overlay, FontWeightClass::Regular, { Pill.Center().X - TW * 0.5f, Pill.Y + 5.0f }, 8.5f,
                Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 150, 150, 150, 255 }, SectionLabels[SecIdx]);
            if (Pill.Contains(Cursor) && Input.PrimaryPointer.Pressed)
            {
                RenderSettingsSection = SecIdx;
            }
        }
    }

    // Quality tier capsules (Low / Med / Std / High / Ultra) [Section: Renderer]
    float RowY = Sheet.Y + 62.0f;
    if (RenderSettingsSection == 0u)
    {
        constexpr std::array<const char*, 5> ShortLabels = {{ "Low", "Med", "Std", "High", "Ultra" }};
        const float CapsuleW = (Sheet.Width - 32.0f - 16.0f) / 5.0f;
        for (uint32_t Tier = 0u; Tier < 5u; ++Tier)
        {
            const Rectangle2D Capsule{ Sheet.X + 16.0f + static_cast<float>(Tier) * (CapsuleW + 4.0f), RowY, CapsuleW, 24.0f };
            const bool        Active = (DisplaySettings.QualityTier == Tier);
            Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 12.0f);
            Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 12.0f, 1.0f);
            const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 9.5f, ShortLabels[Tier]);
            WorkspaceAppearance::ConstructWeightedText(
                Overlay,
                FontWeightClass::Regular,
                { Capsule.Center().X - TW * 0.5f, Capsule.Y + 6.0f },
                9.5f,
                Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 },
                ShortLabels[Tier]);
            if (Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
            {
                DisplaySettings.QualityTier = Tier;
            }
        }
        RowY += 36.0f;
    }

    const bool AnyDropdownOpen = (EngineDropdownOpen || ShadowDropdownOpen || SurfelTierDropdownOpen || DebugDropdownOpen);

    // ExclusiveSelector rows for Global Illumination, Reflections, Anti-Aliasing, Raytracing
    auto ConstructToggleRow = [&](const char* Label, bool& ToggleRef)
    {
        WorkspaceAppearance::ConstructWeightedText(
            Overlay,
            FontWeightClass::Regular,
            { Sheet.X + 16.0f, RowY + 5.0f },
            11.5f,
            WorkspaceSurfaceColors::SecondaryInk,
            Label);
        const Rectangle2D SwitchRect{ Sheet.Right() - 16.0f - 44.0f, RowY + 1.0f, 44.0f, 22.0f };
        ControlPointer Ptr = Input.PrimaryPointer;
        if (AnyDropdownOpen) Ptr.Enabled = false;
        if (ExclusiveSelector::ConstructCompact(Overlay, SwitchRect, ToggleRef, Ptr, 1.0f).Clicked)
        {
            ToggleRef = !ToggleRef;
        }
        RowY += 32.0f;
    };

    if (RenderSettingsSection == 0u)
    {
    const bool IsMatCap      = (DisplaySettings.RenderEngineIndex == 0u);
    const bool IsSurfelGi    = (DisplaySettings.RenderEngineIndex == 2u);
    const bool IsPathTracer  = (DisplaySettings.RenderEngineIndex >= 4u);
    const bool IsDirectOrHi  = (DisplaySettings.RenderEngineIndex == 1u || DisplaySettings.RenderEngineIndex == 3u);

    if (IsMatCap)
    {
        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 5.0f }, 11.5f,
            WorkspaceSurfaceColors::SecondaryInk, "MatCap");
        constexpr std::array<const char*, 4> MatcapLabels = {{ "Clay", "Ceram", "Metal", "Norm" }};
        const float GroupW   = 176.0f;
        const float CapsuleW = (GroupW - 12.0f) / 4.0f;
        const float GroupX   = Sheet.Right() - 16.0f - GroupW;
        for (uint32_t Idx = 0u; Idx < 4u; ++Idx)
        {
            const Rectangle2D Capsule{ GroupX + static_cast<float>(Idx) * (CapsuleW + 4.0f), RowY + 1.0f, CapsuleW, 22.0f };
            const bool        Active = ((DisplaySettings.MatcapChannelIndex % 4u) == Idx);
            Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 11.0f);
            Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 11.0f, 1.0f);
            const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 8.8f, MatcapLabels[Idx]);
            WorkspaceAppearance::ConstructWeightedText(
                Overlay, FontWeightClass::Regular, { Capsule.Center().X - TW * 0.5f, Capsule.Y + 5.5f }, 8.8f,
                Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 }, MatcapLabels[Idx]);
            if (!AnyDropdownOpen && Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
            {
                DisplaySettings.MatcapChannelIndex = Idx;
            }
        }
        RowY += 32.0f;

        bool ShadowsOn = (DisplaySettings.MatcapShadowIndex != 0u);
        ConstructToggleRow("Shadows", ShadowsOn);
        DisplaySettings.MatcapShadowIndex = ShadowsOn
            ? (DisplaySettings.MatcapShadowIndex == 0u ? 1u : DisplaySettings.MatcapShadowIndex)
            : 0u;
        ConstructToggleRow("Cavity", DisplaySettings.MatcapCavityEnabled);
    }
    else if (IsSurfelGi)
    {
        // 3D Surfel GI native controls only (no unused OpenPBR AA/Raytracing switches)
        ConstructToggleRow("Reflections", DisplaySettings.ReflectionsEnabled);

        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 5.0f }, 11.5f,
            WorkspaceSurfaceColors::SecondaryInk, "Refl Method");
        constexpr std::array<const char*, 3> ReflLabels = {{ "GI 1/2", "BVH Full", "GI Fast" }};
        const float GroupW   = 156.0f;
        const float CapsuleW = (GroupW - 8.0f) / 3.0f;
        const float GroupX   = Sheet.Right() - 16.0f - GroupW;
        for (uint32_t ModeIdx = 0u; ModeIdx < 3u; ++ModeIdx)
        {
            const Rectangle2D Capsule{ GroupX + static_cast<float>(ModeIdx) * (CapsuleW + 4.0f), RowY + 1.0f, CapsuleW, 22.0f };
            const bool        Active = ((DisplaySettings.SurfelReflectionMethodIndex % 3u) == ModeIdx);
            Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 11.0f);
            Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 11.0f, 1.0f);
            const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 9.0f, ReflLabels[ModeIdx]);
            WorkspaceAppearance::ConstructWeightedText(
                Overlay, FontWeightClass::Regular, { Capsule.Center().X - TW * 0.5f, Capsule.Y + 5.5f }, 9.0f,
                Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 }, ReflLabels[ModeIdx]);
            if (!AnyDropdownOpen && Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
            {
                DisplaySettings.SurfelReflectionMethodIndex = ModeIdx;
            }
        }
        RowY += 32.0f;

        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 5.0f }, 11.5f,
            WorkspaceSurfaceColors::SecondaryInk, "Direct Light");
        constexpr std::array<const char*, 3> DirectLabels = {{ "4-Tier", "Exact", "Fast" }};
        for (uint32_t ModeIdx = 0u; ModeIdx < 3u; ++ModeIdx)
        {
            const Rectangle2D Capsule{ GroupX + static_cast<float>(ModeIdx) * (CapsuleW + 4.0f), RowY + 1.0f, CapsuleW, 22.0f };
            const bool        Active = ((DisplaySettings.SurfelDirectLightingIndex % 3u) == ModeIdx);
            Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 11.0f);
            Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 11.0f, 1.0f);
            const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 9.0f, DirectLabels[ModeIdx]);
            WorkspaceAppearance::ConstructWeightedText(
                Overlay, FontWeightClass::Regular, { Capsule.Center().X - TW * 0.5f, Capsule.Y + 5.5f }, 9.0f,
                Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 }, DirectLabels[ModeIdx]);
            if (!AnyDropdownOpen && Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
            {
                DisplaySettings.SurfelDirectLightingIndex = ModeIdx;
            }
        }
        RowY += 32.0f;

        ConstructToggleRow("Hi-Z GTAO", DisplaySettings.HiZGtaoEnabled);
        if (DisplaySettings.HiZGtaoEnabled)
        {
            WorkspaceAppearance::ConstructWeightedText(
                Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 5.0f }, 11.5f,
                WorkspaceSurfaceColors::SecondaryInk, "GTAO Strength");
            constexpr std::array<const char*, 4> StrLabels = {{ "0.5", "1.0", "1.5", "2.0" }};
            constexpr std::array<float, 4>       StrValues = {{ 0.5f, 1.0f, 1.5f, 2.0f }};
            const float StrGroupW   = 172.0f;
            const float StrCapsuleW = (StrGroupW - 12.0f) / 4.0f;
            const float StrGroupX   = Sheet.Right() - 16.0f - StrGroupW;
            for (uint32_t Idx = 0u; Idx < 4u; ++Idx)
            {
                const Rectangle2D Capsule{ StrGroupX + static_cast<float>(Idx) * (StrCapsuleW + 4.0f), RowY + 1.0f, StrCapsuleW, 22.0f };
                const bool        Active = (std::fabs(DisplaySettings.HiZGtaoStrength - StrValues[Idx]) < 0.01f);
                Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 11.0f);
                Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 11.0f, 1.0f);
                const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 9.0f, StrLabels[Idx]);
                WorkspaceAppearance::ConstructWeightedText(
                    Overlay, FontWeightClass::Regular, { Capsule.Center().X - TW * 0.5f, Capsule.Y + 5.0f }, 9.0f,
                    Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 }, StrLabels[Idx]);
                if (!AnyDropdownOpen && Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
                {
                    DisplaySettings.HiZGtaoStrength = StrValues[Idx];
                }
            }
            RowY += 32.0f;
        }
        ConstructToggleRow("Contact Crevice Ray", DisplaySettings.SurfelContactRayEnabled);
        ConstructToggleRow("Freeze GI (0 ms)",    DisplaySettings.SurfelFreezeRadiosity);
    }
    else if (IsDirectOrHi)
    {
        ConstructToggleRow("Reflections",         DisplaySettings.ReflectionsEnabled);
        ConstructToggleRow("Anti-aliasing",       DisplaySettings.AntiAliasingEnabled);
        ConstructToggleRow("Raytracing",          DisplaySettings.RaytracingEnabled);
        ConstructToggleRow("Hi-Z GTAO",           DisplaySettings.HiZGtaoEnabled);
        if (DisplaySettings.HiZGtaoEnabled)
        {
            WorkspaceAppearance::ConstructWeightedText(
                Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 5.0f }, 11.5f,
                WorkspaceSurfaceColors::SecondaryInk, "GTAO Strength");
            constexpr std::array<const char*, 4> StrLabels = {{ "0.5", "1.0", "1.5", "2.0" }};
            constexpr std::array<float, 4>       StrValues = {{ 0.5f, 1.0f, 1.5f, 2.0f }};
            const float StrGroupW   = 172.0f;
            const float StrCapsuleW = (StrGroupW - 12.0f) / 4.0f;
            const float StrGroupX   = Sheet.Right() - 16.0f - StrGroupW;
            for (uint32_t Idx = 0u; Idx < 4u; ++Idx)
            {
                const Rectangle2D Capsule{ StrGroupX + static_cast<float>(Idx) * (StrCapsuleW + 4.0f), RowY + 1.0f, StrCapsuleW, 22.0f };
                const bool        Active = (std::fabs(DisplaySettings.HiZGtaoStrength - StrValues[Idx]) < 0.01f);
                Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 11.0f);
                Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 11.0f, 1.0f);
                const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 9.0f, StrLabels[Idx]);
                WorkspaceAppearance::ConstructWeightedText(
                    Overlay, FontWeightClass::Regular, { Capsule.Center().X - TW * 0.5f, Capsule.Y + 5.0f }, 9.0f,
                    Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 }, StrLabels[Idx]);
                if (!AnyDropdownOpen && Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
                {
                    DisplaySettings.HiZGtaoStrength = StrValues[Idx];
                }
            }
            RowY += 32.0f;
        }

        bool BvhRefl = (DisplaySettings.ReflectionSourceIndex == 0u);
        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 5.0f }, 11.5f,
            WorkspaceSurfaceColors::SecondaryInk, "CWBVH8 Specular Trace");
        const Rectangle2D SwitchRect{ Sheet.Right() - 16.0f - 44.0f, RowY + 1.0f, 44.0f, 22.0f };
        ControlPointer Ptr = Input.PrimaryPointer;
        if (AnyDropdownOpen) Ptr.Enabled = false;
        if (ExclusiveSelector::ConstructCompact(Overlay, SwitchRect, BvhRefl, Ptr, 1.0f).Clicked)
        {
            DisplaySettings.ReflectionSourceIndex = BvhRefl ? 1u : 0u;
        }
        RowY += 32.0f;
    }
    else if (IsPathTracer)
    {
        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 4.0f }, 10.0f,
            ColorRgba{ 152, 156, 164, 255 }, "Physical MIS PT active (SPP & bounces in PT tab).");
        RowY += 24.0f;
    }

    // Trace Resolution capsules (Full / 1/2 / 1/4) for all render engines
    {
        WorkspaceAppearance::ConstructWeightedText(
            Overlay,
            FontWeightClass::Regular,
            { Sheet.X + 16.0f, RowY + 5.0f },
            11.5f,
            WorkspaceSurfaceColors::SecondaryInk,
            "Trace Res");

        constexpr std::array<const char*, 3> TraceLabels = {{ "Full", "1/2", "1/4" }};
        const float GroupW   = 138.0f;
        const float CapsuleW = (GroupW - 8.0f) / 3.0f;
        const float GroupX   = Sheet.Right() - 16.0f - GroupW;
        for (uint32_t ResIdx = 0u; ResIdx < 3u; ++ResIdx)
        {
            const Rectangle2D Capsule{ GroupX + static_cast<float>(ResIdx) * (CapsuleW + 4.0f), RowY + 1.0f, CapsuleW, 22.0f };
            const bool        Active = ((DisplaySettings.TraceResolutionIndex % 3u) == ResIdx);
            Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 11.0f);
            Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 11.0f, 1.0f);
            const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 9.5f, TraceLabels[ResIdx]);
            WorkspaceAppearance::ConstructWeightedText(
                Overlay,
                FontWeightClass::Regular,
                { Capsule.Center().X - TW * 0.5f, Capsule.Y + 5.0f },
                9.5f,
                Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 },
                TraceLabels[ResIdx]);
            if (!AnyDropdownOpen && Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
            {
                DisplaySettings.TraceResolutionIndex = ResIdx;
            }
        }
        RowY += 32.0f;
    }

    } // Section: Renderer (toggles)

    if (RenderSettingsSection == 2u)
    {
    // Progressive PT convergence (only on Path Tracer engines): target spp + per-frame batch
    if (DisplaySettings.RenderEngineIndex == 4u || DisplaySettings.RenderEngineIndex == 5u)
    {
        auto ConstructSppRow = [&](const char* Label, const char* const* Labels, const uint32_t* Values, uint32_t Count, uint32_t& Target)
        {
            WorkspaceAppearance::ConstructWeightedText(
                Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 5.0f }, 11.5f,
                WorkspaceSurfaceColors::SecondaryInk, Label);
            const float GroupW   = 204.0f;
            const float CapsuleW = (GroupW - static_cast<float>(Count - 1u) * 4.0f) / static_cast<float>(Count);
            const float GroupX   = Sheet.Right() - 16.0f - GroupW;
            for (uint32_t Idx = 0u; Idx < Count; ++Idx)
            {
                const Rectangle2D Capsule{ GroupX + static_cast<float>(Idx) * (CapsuleW + 4.0f), RowY + 1.0f, CapsuleW, 22.0f };
                const bool        Active = (Target == Values[Idx]);
                Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 11.0f);
                Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 11.0f, 1.0f);
                const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 9.0f, Labels[Idx]);
                WorkspaceAppearance::ConstructWeightedText(
                    Overlay, FontWeightClass::Regular, { Capsule.Center().X - TW * 0.5f, Capsule.Y + 5.0f }, 9.0f,
                    Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 }, Labels[Idx]);
                if (!AnyDropdownOpen && Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
                {
                    Target = Values[Idx];
                }
            }
            RowY += 32.0f;
        };
        constexpr std::array<const char*, 6> TargetLabels = {{ "64", "128", "256", "512", "1024", "Inf" }};
        constexpr std::array<uint32_t, 6>    TargetValues = {{ 64u, 128u, 256u, 512u, 1024u, 0u }};
        ConstructSppRow("PT Target SPP", TargetLabels.data(), TargetValues.data(), 6u, DisplaySettings.PathTraceTargetSpp);
        constexpr std::array<const char*, 4> BatchLabels = {{ "1", "2", "4", "8" }};
        constexpr std::array<uint32_t, 4>    BatchValues = {{ 1u, 2u, 4u, 8u }};
        ConstructSppRow("PT Batch / Frame", BatchLabels.data(), BatchValues.data(), 4u, DisplaySettings.PathTraceBatchSpp);
    }

    if (DisplaySettings.RenderEngineIndex != 4u && DisplaySettings.RenderEngineIndex != 5u)
    {
        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 5.0f }, 10.5f,
            WorkspaceSurfaceColors::SecondaryInk, "Select a Path Tracer engine");
        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 22.0f }, 10.5f,
            WorkspaceSurfaceColors::SecondaryInk, "(Renderer section) for SPP controls.");
        RowY += 48.0f;
    }
    } // Section: Path Tracing

    if (RenderSettingsSection == 3u)
    {
    // Nanite-like cluster LOD: viewport traces the per-camera LOD cut instead of full-res geometry
    {
        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 5.0f }, 11.5f,
            WorkspaceSurfaceColors::SecondaryInk, "Nanite LOD");
        constexpr std::array<const char*, 2> LodLabels = {{ "Off", "On" }};
        const float GroupW   = 102.0f;
        const float CapsuleW = (GroupW - 4.0f) / 2.0f;
        const float GroupX   = Sheet.Right() - 16.0f - GroupW;
        for (uint32_t Idx = 0u; Idx < 2u; ++Idx)
        {
            const Rectangle2D Capsule{ GroupX + static_cast<float>(Idx) * (CapsuleW + 4.0f), RowY + 1.0f, CapsuleW, 22.0f };
            const bool        Active = (DisplaySettings.ClusterLodEnabled == (Idx == 1u));
            Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 11.0f);
            Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 11.0f, 1.0f);
            const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 9.0f, LodLabels[Idx]);
            WorkspaceAppearance::ConstructWeightedText(
                Overlay, FontWeightClass::Regular, { Capsule.Center().X - TW * 0.5f, Capsule.Y + 5.0f }, 9.0f,
                Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 }, LodLabels[Idx]);
            if (!AnyDropdownOpen && Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
            {
                DisplaySettings.ClusterLodEnabled = (Idx == 1u);
            }
        }
        RowY += 32.0f;

        if (DisplaySettings.ClusterLodEnabled)
        {
            WorkspaceAppearance::ConstructWeightedText(
                Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 5.0f }, 11.5f,
                WorkspaceSurfaceColors::SecondaryInk, "LOD Error (px)");
            constexpr std::array<const char*, 4> ErrLabels = {{ "0.5", "1.25", "2.5", "5" }};
            constexpr std::array<float, 4>       ErrValues = {{ 0.5f, 1.25f, 2.5f, 5.0f }};
            const float ErrGroupW   = 204.0f;
            const float ErrCapsuleW = (ErrGroupW - 12.0f) / 4.0f;
            const float ErrGroupX   = Sheet.Right() - 16.0f - ErrGroupW;
            for (uint32_t Idx = 0u; Idx < 4u; ++Idx)
            {
                const Rectangle2D Capsule{ ErrGroupX + static_cast<float>(Idx) * (ErrCapsuleW + 4.0f), RowY + 1.0f, ErrCapsuleW, 22.0f };
                const bool        Active = (std::fabs(DisplaySettings.ClusterLodPixelError - ErrValues[Idx]) < 0.01f);
                Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 11.0f);
                Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 11.0f, 1.0f);
                const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 9.0f, ErrLabels[Idx]);
                WorkspaceAppearance::ConstructWeightedText(
                    Overlay, FontWeightClass::Regular, { Capsule.Center().X - TW * 0.5f, Capsule.Y + 5.0f }, 9.0f,
                    Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 }, ErrLabels[Idx]);
                if (!AnyDropdownOpen && Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
                {
                    DisplaySettings.ClusterLodPixelError = ErrValues[Idx];
                }
            }
            RowY += 32.0f;

            WorkspaceAppearance::ConstructWeightedText(
                Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 5.0f }, 11.5f,
                WorkspaceSurfaceColors::SecondaryInk, "Force LOD");
            constexpr std::array<const char*, 6> ForceLabels = {{ "Auto", "L0", "L1", "L2", "L3", "L4" }};
            constexpr std::array<int32_t, 6>     ForceLevels = {{ -1, 0, 1, 2, 3, 4 }};
            const float ForceGroupW   = 186.0f;
            const float ForceCapsuleW = (ForceGroupW - 20.0f) / 6.0f;
            const float ForceGroupX   = Sheet.Right() - 16.0f - ForceGroupW;
            for (uint32_t Idx = 0u; Idx < 6u; ++Idx)
            {
                const Rectangle2D Capsule{ ForceGroupX + static_cast<float>(Idx) * (ForceCapsuleW + 4.0f), RowY + 1.0f, ForceCapsuleW, 22.0f };
                const bool        Active = (DisplaySettings.ClusterForcedLodLevel == ForceLevels[Idx]);
                Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 11.0f);
                Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 11.0f, 1.0f);
                const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 8.5f, ForceLabels[Idx]);
                WorkspaceAppearance::ConstructWeightedText(
                    Overlay, FontWeightClass::Regular, { Capsule.Center().X - TW * 0.5f, Capsule.Y + 5.5f }, 8.5f,
                    Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 }, ForceLabels[Idx]);
                if (!AnyDropdownOpen && Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
                {
                    DisplaySettings.ClusterForcedLodLevel = ForceLevels[Idx];
                }
            }
            RowY += 32.0f;
        }

        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 5.0f }, 11.5f,
            WorkspaceSurfaceColors::SecondaryInk, "Wireframe");
        constexpr std::array<const char*, 2> WireLabels = {{ "Off", "On" }};
        const float WireGroupW   = 102.0f;
        const float WireCapsuleW = (WireGroupW - 4.0f) / 2.0f;
        const float WireGroupX   = Sheet.Right() - 16.0f - WireGroupW;
        for (uint32_t Idx = 0u; Idx < 2u; ++Idx)
        {
            const Rectangle2D Capsule{ WireGroupX + static_cast<float>(Idx) * (WireCapsuleW + 4.0f), RowY + 1.0f, WireCapsuleW, 22.0f };
            const bool        Active = (DisplaySettings.ClusterWireframeOverlay == (Idx == 1u));
            Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 11.0f);
            Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 11.0f, 1.0f);
            const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 9.0f, WireLabels[Idx]);
            WorkspaceAppearance::ConstructWeightedText(
                Overlay, FontWeightClass::Regular, { Capsule.Center().X - TW * 0.5f, Capsule.Y + 5.0f }, 9.0f,
                Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 }, WireLabels[Idx]);
            if (!AnyDropdownOpen && Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
            {
                DisplaySettings.ClusterWireframeOverlay = (Idx == 1u);
            }
        }
        RowY += 34.0f;

        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Medium, { Sheet.X + 16.0f, RowY }, 9.5f,
            ColorRgba{ 138, 138, 138, 255 }, "NANITE DEBUG VIEW");
        RowY += 18.0f;

        struct NaniteViewChoice
        {
            const char* Label   = "";
            uint32_t    Channel = 0u;
        };
        constexpr std::array<NaniteViewChoice, 7> NaniteViews = {{
            { "Shaded",    0u  },
            { "Clusters",  18u },
            { "Groups",    19u },
            { "LOD Level", 17u },
            { "Triangles", 20u },
            { "Error",     21u },
            { "UV Seams",  22u },
        }};
        const float GridW = Sheet.Width - 32.0f;
        const float ColW3 = (GridW - 8.0f) / 3.0f;
        const float ColW4 = (GridW - 12.0f) / 4.0f;
        for (uint32_t Idx = 0u; Idx < 7u; ++Idx)
        {
            const bool  FirstRow = (Idx < 3u);
            const float CellW    = FirstRow ? ColW3 : ColW4;
            const float CellX    = Sheet.X + 16.0f + static_cast<float>(FirstRow ? Idx : (Idx - 3u)) * (CellW + 4.0f);
            const float CellY    = FirstRow ? RowY : (RowY + 28.0f);
            const Rectangle2D Capsule{ CellX, CellY, CellW, 22.0f };
            const bool Active = (DisplaySettings.DebugChannelIndex == NaniteViews[Idx].Channel);
            Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 11.0f);
            Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 11.0f, 1.0f);
            const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 8.5f, NaniteViews[Idx].Label);
            WorkspaceAppearance::ConstructWeightedText(
                Overlay, FontWeightClass::Regular, { Capsule.Center().X - TW * 0.5f, Capsule.Y + 5.5f }, 8.5f,
                Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 }, NaniteViews[Idx].Label);
            if (!AnyDropdownOpen && Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
            {
                DisplaySettings.DebugChannelIndex = NaniteViews[Idx].Channel;
            }
        }
        RowY += 60.0f;
    }

    } // Section: Nanite

    if (RenderSettingsSection == 0u)
    {
    // Render Scale slider (50% .. 200%)
    RowY += 4.0f;
    WorkspaceAppearance::ConstructWeightedText(Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 4.0f }, 11.0f, WorkspaceSurfaceColors::SecondaryInk, "Render Scale");
    char ScaleLabel[24]{};
    std::snprintf(ScaleLabel, sizeof(ScaleLabel), "%.0f%%", DisplaySettings.RenderScalePercent);
    const float SW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 10.5f, ScaleLabel);
    WorkspaceAppearance::ConstructWeightedText(Overlay, FontWeightClass::Regular, { Sheet.Right() - 16.0f - SW, RowY + 4.0f }, 10.5f, WorkspaceSurfaceColors::PrimaryInk, ScaleLabel);

    const Rectangle2D ScaleTrack{ Sheet.X + 16.0f, RowY + 24.0f, Sheet.Width - 32.0f, 14.0f };
    const float       NormScale = std::clamp((DisplaySettings.RenderScalePercent - 50.0f) / 150.0f, 0.0f, 1.0f);
    Overlay.FillRectangle(ScaleTrack, ColorRgba{ 38, 38, 38, 255 }, 7.0f);
    Overlay.FillRectangle({ ScaleTrack.X, ScaleTrack.Y, std::max(10.0f, ScaleTrack.Width * NormScale), ScaleTrack.Height }, ColorRgba{ 82, 82, 82, 255 }, 7.0f);
    Overlay.FillCircle({ ScaleTrack.X + 7.0f + (ScaleTrack.Width - 14.0f) * NormScale, ScaleTrack.Center().Y }, 6.5f, WorkspaceSurfaceColors::PrimaryInk);
    if (!AnyDropdownOpen && ScaleTrack.Contains(Cursor) && Input.PrimaryPointer.Down)
    {
        const float NextT                  = std::clamp((Cursor.X - ScaleTrack.X) / ScaleTrack.Width, 0.0f, 1.0f);
        DisplaySettings.RenderScalePercent = std::round((50.0f + NextT * 150.0f) / 5.0f) * 5.0f;
    }
    RowY += 46.0f;

    // 1. Render Engine Dropdown Button
    const Rectangle2D EngineBtn{ Sheet.X + 16.0f, RowY - 2.0f, Sheet.Width - 32.0f, 28.0f };
    EngineButtonBounds      = EngineBtn;
    std::string EngineLabel = "Engine: ";
    EngineLabel += QueryRenderEngineName(DisplaySettings.RenderEngineIndex);
    {
        ControlPointer Ptr = Input.PrimaryPointer;
        if (AnyDropdownOpen) Ptr.Enabled = EngineBtn.Contains(Cursor);
        if (DropdownSelector::ConstructButton(Overlay, EngineBtn, EngineLabel.c_str(), EngineDropdownOpen, Ptr).Pressed)
        {
            EngineDropdownOpen      = !EngineDropdownOpen;
            ShadowDropdownOpen      = false;
            SurfelTierDropdownOpen  = false;
            DebugDropdownOpen       = false;
        }
    }
    RowY += 34.0f;

    } // Section: Renderer (scale, engine)

    if (RenderSettingsSection == 1u)
    {
    const uint32_t LightEng = DisplaySettings.RenderEngineIndex;
    if (LightEng == 0u)
    {
        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Medium, { Sheet.X + 16.0f, RowY + 4.0f }, 11.0f,
            WorkspaceSurfaceColors::PrimaryInk, "MatCap Studio Shading");
        RowY += 20.0f;
        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 4.0f }, 9.8f,
            ColorRgba{ 148, 152, 160, 255 }, "Uses normal/rim shading (no shadows or GI).");
        RowY += 24.0f;
        ShadowDropdownOpen     = false;
        SurfelTierDropdownOpen = false;
    }
    else if (LightEng == 1u)
    {
        // Solar Shadow Algorithm Dropdown Button (OpenPBR Direct only)
        const Rectangle2D ShadowBtn{ Sheet.X + 16.0f, RowY - 2.0f, Sheet.Width - 32.0f, 28.0f };
        ShadowButtonBounds      = ShadowBtn;
        std::string ShadowLabel = "Shadow: ";
        ShadowLabel += QueryShadowAlgorithmName(DisplaySettings.ShadowAlgorithmIndex);
        {
            ControlPointer Ptr = Input.PrimaryPointer;
            if (AnyDropdownOpen) Ptr.Enabled = ShadowBtn.Contains(Cursor);
            if (DropdownSelector::ConstructButton(Overlay, ShadowBtn, ShadowLabel.c_str(), ShadowDropdownOpen, Ptr).Pressed)
            {
                ShadowDropdownOpen      = !ShadowDropdownOpen;
                EngineDropdownOpen      = false;
                SurfelTierDropdownOpen  = false;
                DebugDropdownOpen       = false;
            }
        }
        RowY += 34.0f;
        SurfelTierDropdownOpen = false;
        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 4.0f }, 9.6f,
            ColorRgba{ 144, 148, 156, 255 },
            "Direct solar shading (no indirect GI).");
        RowY += 22.0f;
    }
    else if (LightEng == 3u)
    {
        // High-End CWBVH8 always traces exact solar cone rays against CWBVH8 (never raster PCSS shadow maps)
        ShadowDropdownOpen     = false;
        SurfelTierDropdownOpen = false;
        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Medium, { Sheet.X + 16.0f, RowY + 4.0f }, 11.0f,
            WorkspaceSurfaceColors::PrimaryInk, "Shadow: CWBVH8 Ray");
        RowY += 20.0f;
        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 4.0f }, 9.6f,
            ColorRgba{ 144, 148, 156, 255 },
            "CWBVH8 Stokes GI + Temporal SVGF active.");
        RowY += 22.0f;
    }
    else if (LightEng == 2u)
    {
        // 3D Surfel GI uses 4-Tier Deterministic Direct Lighting + 3-Step SVGF Denoiser (zero ReSTIR)
        ShadowDropdownOpen = false;
        const Rectangle2D SurfelTierBtn{ Sheet.X + 16.0f, RowY - 2.0f, Sheet.Width - 32.0f, 28.0f };
        SurfelTierButtonBounds      = SurfelTierBtn;
        std::string SurfelTierLabel = "Surfel Tier: ";
        SurfelTierLabel += QuerySurfelGiTierName(DisplaySettings.SurfelGiTierIndex);
        {
            ControlPointer Ptr = Input.PrimaryPointer;
            if (AnyDropdownOpen) Ptr.Enabled = SurfelTierBtn.Contains(Cursor);
            if (DropdownSelector::ConstructButton(Overlay, SurfelTierBtn, SurfelTierLabel.c_str(), SurfelTierDropdownOpen, Ptr).Pressed)
            {
                SurfelTierDropdownOpen  = !SurfelTierDropdownOpen;
                EngineDropdownOpen      = false;
                ShadowDropdownOpen      = false;
                DebugDropdownOpen       = false;
            }
        }
        RowY += 36.0f;

        auto ConstructScaleCapsules = [&](const char* Label, float& TargetRef)
        {
            WorkspaceAppearance::ConstructWeightedText(
                Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 5.0f }, 11.0f,
                WorkspaceSurfaceColors::SecondaryInk, Label);
            constexpr std::array<const char*, 4> CapsLabels = {{ "0.5", "1.0", "1.5", "2.0" }};
            constexpr std::array<float, 4>       CapsValues = {{ 0.5f, 1.0f, 1.5f, 2.0f }};
            const float GroupW   = 152.0f;
            const float CapsuleW = (GroupW - 12.0f) / 4.0f;
            const float GroupX   = Sheet.Right() - 16.0f - GroupW;
            for (uint32_t Idx = 0u; Idx < 4u; ++Idx)
            {
                const Rectangle2D Capsule{ GroupX + static_cast<float>(Idx) * (CapsuleW + 4.0f), RowY + 1.0f, CapsuleW, 22.0f };
                const bool        Active = (std::fabs(TargetRef - CapsValues[Idx]) < 0.05f);
                Overlay.FillRectangle(Capsule, Active ? ColorRgba{ 62, 62, 62, 255 } : ColorRgba{ 36, 36, 36, 255 }, 11.0f);
                Overlay.StrokeRectangle(Capsule, Active ? WorkspaceSurfaceColors::PreviewGoldInk : ColorRgba{ 255, 255, 255, 16 }, 11.0f, 1.0f);
                const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 9.0f, CapsLabels[Idx]);
                WorkspaceAppearance::ConstructWeightedText(
                    Overlay, FontWeightClass::Regular, { Capsule.Center().X - TW * 0.5f, Capsule.Y + 5.0f }, 9.0f,
                    Active ? WorkspaceSurfaceColors::PrimaryInk : ColorRgba{ 162, 162, 162, 255 }, CapsLabels[Idx]);
                if (!AnyDropdownOpen && Capsule.Contains(Cursor) && Input.PrimaryPointer.Pressed)
                {
                    TargetRef = CapsValues[Idx];
                }
            }
            RowY += 32.0f;
        };
        ConstructScaleCapsules("Shadow Soft", DisplaySettings.SurfelShadowSoftness);
        ConstructScaleCapsules("GI Bounce",   DisplaySettings.SurfelGiIntensity);

        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 4.0f }, 9.6f,
            ColorRgba{ 144, 148, 156, 255 }, "4-Tier Deterministic Direct + SVGF active.");
        RowY += 22.0f;
    }
    else
    {
        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Medium, { Sheet.X + 16.0f, RowY + 4.0f }, 11.0f,
            WorkspaceSurfaceColors::PrimaryInk, "Path Tracer Physical Lighting");
        RowY += 20.0f;
        WorkspaceAppearance::ConstructWeightedText(
            Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 4.0f }, 9.8f,
            ColorRgba{ 148, 152, 160, 255 }, "Exact MIS shadows & GI (configure in PT tab).");
        RowY += 24.0f;
        ShadowDropdownOpen     = false;
        SurfelTierDropdownOpen = false;
    }

    } // Section: Lighting

    if (RenderSettingsSection == 0u)
    {
    // 3. Debug View Dropdown Button
    const Rectangle2D DebugBtn{ Sheet.X + 16.0f, RowY - 2.0f, Sheet.Width - 32.0f, 28.0f };
    DebugButtonBounds      = DebugBtn;
    std::string DebugLabel = "Debug View: ";
    DebugLabel += QueryDebugChannelName(DisplaySettings.DebugChannelIndex);
    {
        ControlPointer Ptr = Input.PrimaryPointer;
        if (AnyDropdownOpen) Ptr.Enabled = DebugBtn.Contains(Cursor);
        if (DropdownSelector::ConstructButton(Overlay, DebugBtn, DebugLabel.c_str(), DebugDropdownOpen, Ptr).Pressed)
        {
            DebugDropdownOpen       = !DebugDropdownOpen;
            EngineDropdownOpen      = false;
            ShadowDropdownOpen      = false;
            SurfelTierDropdownOpen  = false;
        }
    }
    RowY += 36.0f;

    } // Section: Renderer (debug)

    if (RenderSettingsSection == 4u)
    {
    // 4. Atmosphere, Celestials & Volumetric Clouds Quick Controls
    if (RowY + 120.0f <= Sheet.Bottom())
    {
        WorkspaceAppearance::ConstructWeightedText(
            Overlay,
            FontWeightClass::Medium,
            { Sheet.X + 16.0f, RowY },
            9.5f,
            ColorRgba{ 138, 138, 138, 255 },
            "ATMOSPHERE & CLOUDS");
        RowY += 18.0f;

        if (RowY + 30.0f <= Sheet.Bottom()) ConstructToggleRow("Physical Sky",       DisplaySettings.AtmosphereSkyEnabled);
        if (RowY + 30.0f <= Sheet.Bottom()) ConstructToggleRow("Volumetric Clouds",  DisplaySettings.VolumetricCloudsEnabled);
        if (RowY + 30.0f <= Sheet.Bottom()) ConstructToggleRow("Cloud Shadows",      DisplaySettings.CloudShadowsEnabled);
        if (RowY + 30.0f <= Sheet.Bottom()) ConstructToggleRow("Sun, Moons & Stars", DisplaySettings.CelestialStarsEnabled);
        if (RowY + 30.0f <= Sheet.Bottom()) ConstructToggleRow("Day Cycle",          DisplaySettings.DayCyclePlaying);

        // Time of Day slider [0..24h]
        if (RowY + 36.0f <= Sheet.Bottom())
        {
            WorkspaceAppearance::ConstructWeightedText(Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 2.0f }, 10.5f, WorkspaceSurfaceColors::SecondaryInk, "Time of Day");
            const uint32_t TotalMins = static_cast<uint32_t>(std::round(std::clamp(DisplaySettings.SolarTimeOfDayHours, 0.0f, 24.0f) * 60.0f)) % 1440u;
            char TimeLabel[24]{};
            std::snprintf(TimeLabel, sizeof(TimeLabel), "%02u:%02u", TotalMins / 60u, TotalMins % 60u);
            const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 10.0f, TimeLabel);
            WorkspaceAppearance::ConstructWeightedText(Overlay, FontWeightClass::Regular, { Sheet.Right() - 16.0f - TW, RowY + 2.0f }, 10.0f, WorkspaceSurfaceColors::PrimaryInk, TimeLabel);

            const Rectangle2D Track{ Sheet.X + 16.0f, RowY + 20.0f, Sheet.Width - 32.0f, 12.0f };
            const float NormT = std::clamp(DisplaySettings.SolarTimeOfDayHours / 24.0f, 0.0f, 1.0f);
            Overlay.FillRectangle(Track, ColorRgba{ 38, 38, 38, 255 }, 6.0f);
            Overlay.FillRectangle({ Track.X, Track.Y, std::max(8.0f, Track.Width * NormT), Track.Height }, ColorRgba{ 82, 82, 82, 255 }, 6.0f);
            Overlay.FillCircle({ Track.X + 6.0f + (Track.Width - 12.0f) * NormT, Track.Center().Y }, 5.5f, WorkspaceSurfaceColors::PrimaryInk);
            if (!AnyDropdownOpen && Track.Contains(Cursor) && Input.PrimaryPointer.Down)
            {
                const float NextT = std::clamp((Cursor.X - Track.X) / Track.Width, 0.0f, 1.0f);
                DisplaySettings.SolarTimeOfDayHours = std::round(NextT * 240.0f) / 10.0f;
            }
            RowY += 38.0f;
        }

        // Cloud Cover slider [0..100%]
        if (RowY + 36.0f <= Sheet.Bottom())
        {
            WorkspaceAppearance::ConstructWeightedText(Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 2.0f }, 10.5f, WorkspaceSurfaceColors::SecondaryInk, "Cloud Cover");
            char CovLabel[24]{};
            std::snprintf(CovLabel, sizeof(CovLabel), "%.0f%%", std::clamp(DisplaySettings.CloudFraction, 0.0f, 1.0f) * 100.0f);
            const float CW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 10.0f, CovLabel);
            WorkspaceAppearance::ConstructWeightedText(Overlay, FontWeightClass::Regular, { Sheet.Right() - 16.0f - CW, RowY + 2.0f }, 10.0f, WorkspaceSurfaceColors::PrimaryInk, CovLabel);

            const Rectangle2D Track{ Sheet.X + 16.0f, RowY + 20.0f, Sheet.Width - 32.0f, 12.0f };
            const float NormC = std::clamp(DisplaySettings.CloudFraction, 0.0f, 1.0f);
            Overlay.FillRectangle(Track, ColorRgba{ 38, 38, 38, 255 }, 6.0f);
            Overlay.FillRectangle({ Track.X, Track.Y, std::max(8.0f, Track.Width * NormC), Track.Height }, ColorRgba{ 82, 82, 82, 255 }, 6.0f);
            Overlay.FillCircle({ Track.X + 6.0f + (Track.Width - 12.0f) * NormC, Track.Center().Y }, 5.5f, WorkspaceSurfaceColors::PrimaryInk);
            if (!AnyDropdownOpen && Track.Contains(Cursor) && Input.PrimaryPointer.Down)
            {
                const float NextT = std::clamp((Cursor.X - Track.X) / Track.Width, 0.0f, 1.0f);
                DisplaySettings.CloudFraction = std::round(NextT * 100.0f) / 100.0f;
            }
            RowY += 38.0f;
        }

        // Wind Speed slider [0..35 m/s]
        if (RowY + 36.0f <= Sheet.Bottom())
        {
            WorkspaceAppearance::ConstructWeightedText(Overlay, FontWeightClass::Regular, { Sheet.X + 16.0f, RowY + 2.0f }, 10.5f, WorkspaceSurfaceColors::SecondaryInk, "Wind Speed");
            char WindLabel[24]{};
            std::snprintf(WindLabel, sizeof(WindLabel), "%.0f m/s", std::clamp(DisplaySettings.CloudWindSpeedMps, 0.0f, 35.0f));
            const float WW = WorkspaceAppearance::MeasureWeightedTextWidth(Overlay, FontWeightClass::Regular, 10.0f, WindLabel);
            WorkspaceAppearance::ConstructWeightedText(Overlay, FontWeightClass::Regular, { Sheet.Right() - 16.0f - WW, RowY + 2.0f }, 10.5f, WorkspaceSurfaceColors::PrimaryInk, WindLabel);

            const Rectangle2D Track{ Sheet.X + 16.0f, RowY + 20.0f, Sheet.Width - 32.0f, 12.0f };
            const float NormW = std::clamp(DisplaySettings.CloudWindSpeedMps / 35.0f, 0.0f, 1.0f);
            Overlay.FillRectangle(Track, ColorRgba{ 38, 38, 38, 255 }, 6.0f);
            Overlay.FillRectangle({ Track.X, Track.Y, std::max(8.0f, Track.Width * NormW), Track.Height }, ColorRgba{ 82, 82, 82, 255 }, 6.0f);
            Overlay.FillCircle({ Track.X + 6.0f + (Track.Width - 12.0f) * NormW, Track.Center().Y }, 5.5f, WorkspaceSurfaceColors::PrimaryInk);
            if (!AnyDropdownOpen && Track.Contains(Cursor) && Input.PrimaryPointer.Down)
            {
                const float NextT = std::clamp((Cursor.X - Track.X) / Track.Width, 0.0f, 1.0f);
                DisplaySettings.CloudWindSpeedMps = std::round(NextT * 35.0f);
            }
        }
    }

    } // Section: Atmosphere

    // Active Option Sheet rendered last for clean z-ordering
    if (EngineDropdownOpen)
    {
        constexpr std::array<const char*, 6> EngineOptions = {{
            "Engine: MatCap",
            "Engine: OpenPBR Direct",
            "Engine: 3D Surfel GI",
            "Engine: HighEnd CWBVH8 GI",
            "Engine: Path Tracer (Real-Time)",
            "Engine: Path Tracer (Final)",
        }};
        const Rectangle2D DropBounds = DropdownSelector::QuerySheetBounds(
            Overlay, EngineButtonBounds, EngineOptions.data(), static_cast<uint32_t>(EngineOptions.size()));
        const uint32_t    CurIdx     = DisplaySettings.RenderEngineIndex % static_cast<uint32_t>(EngineOptions.size());
        uint32_t          ChosenIdx  = CurIdx;
        if (DropdownSelector::ConstructOptionSheet(
                Overlay, EngineButtonBounds, EngineOptions.data(), static_cast<uint32_t>(EngineOptions.size()),
                CurIdx, Input.PrimaryPointer, ChosenIdx).Clicked)
        {
            DisplaySettings.RenderEngineIndex = ChosenIdx;
            if (!QueryDebugChannelSupportedForEngine(ChosenIdx, DisplaySettings.DebugChannelIndex))
            {
                DisplaySettings.DebugChannelIndex = 0u;
            }
            EngineDropdownOpen     = false;
            ShadowDropdownOpen     = false;
            SurfelTierDropdownOpen = false;
        }
        else if (Input.PrimaryPointer.Pressed && !DropBounds.Contains(Cursor) && !EngineButtonBounds.Contains(Cursor))
        {
            EngineDropdownOpen = false;
        }
    }
    else if (ShadowDropdownOpen)
    {
        constexpr std::array<const char*, 5> ShadowOptions = {{
            "Shadow: Contact PCSS",
            "Shadow: PCSS + Filter",
            "Shadow: SMRT",
            "Shadow: PCF 3x3",
            "Shadow: CWBVH8 Ray",
        }};
        const Rectangle2D DropBounds = DropdownSelector::QuerySheetBounds(
            Overlay, ShadowButtonBounds, ShadowOptions.data(), static_cast<uint32_t>(ShadowOptions.size()));
        const uint32_t    CurIdx     = DisplaySettings.ShadowAlgorithmIndex % 5u;
        uint32_t          ChosenIdx  = CurIdx;
        if (DropdownSelector::ConstructOptionSheet(
                Overlay, ShadowButtonBounds, ShadowOptions.data(), static_cast<uint32_t>(ShadowOptions.size()),
                CurIdx, Input.PrimaryPointer, ChosenIdx).Clicked)
        {
            DisplaySettings.ShadowAlgorithmIndex = ChosenIdx;
            ShadowDropdownOpen                   = false;
        }
        else if (Input.PrimaryPointer.Pressed && !DropBounds.Contains(Cursor) && !ShadowButtonBounds.Contains(Cursor))
        {
            ShadowDropdownOpen = false;
        }
    }
    else if (SurfelTierDropdownOpen)
    {
        constexpr std::array<const char*, 3> TierOptions = {{
            "0. Low (Baked .Irradiance Surfels)",
            "1. Mid (Dynamic Surfels + Hi-Z GTAO)",
            "2. High (Full Dynamic + Specular GI)",
        }};
        const Rectangle2D DropBounds = DropdownSelector::QuerySheetBounds(
            Overlay, SurfelTierButtonBounds, TierOptions.data(), static_cast<uint32_t>(TierOptions.size()));
        const uint32_t    CurIdx     = DisplaySettings.SurfelGiTierIndex % static_cast<uint32_t>(TierOptions.size());
        uint32_t          ChosenIdx  = CurIdx;
        if (DropdownSelector::ConstructOptionSheet(
                Overlay, SurfelTierButtonBounds, TierOptions.data(), static_cast<uint32_t>(TierOptions.size()),
                CurIdx, Input.PrimaryPointer, ChosenIdx).Clicked)
        {
            DisplaySettings.SurfelGiTierIndex = ChosenIdx;
            SurfelTierDropdownOpen            = false;
        }
        else if (Input.PrimaryPointer.Pressed && !DropBounds.Contains(Cursor) && !SurfelTierButtonBounds.Contains(Cursor))
        {
            SurfelTierDropdownOpen = false;
        }
    }
    else if (DebugDropdownOpen)
    {
        const auto Filtered = CollectDebugEntriesForEngine(DisplaySettings.RenderEngineIndex);
        std::vector<const char*> DebugOptions;
        DebugOptions.reserve(Filtered.size());
        uint32_t CurrentRow = 0u;
        for (uint32_t I = 0u; I < static_cast<uint32_t>(Filtered.size()); ++I)
        {
            DebugOptions.push_back(Filtered[I]->SheetLabel);
            if (Filtered[I]->ChannelId == DisplaySettings.DebugChannelIndex)
            {
                CurrentRow = I;
            }
        }
        const Rectangle2D DropBounds = DropdownSelector::QuerySheetBounds(
            Overlay, DebugButtonBounds, DebugOptions.data(), static_cast<uint32_t>(DebugOptions.size()));
        uint32_t ChosenRow = CurrentRow;
        if (DropdownSelector::ConstructOptionSheet(
                Overlay,
                DebugButtonBounds,
                DebugOptions.data(),
                static_cast<uint32_t>(DebugOptions.size()),
                CurrentRow,
                Input.PrimaryPointer,
                ChosenRow).Clicked)
        {
            if (!Filtered.empty())
            {
                DisplaySettings.DebugChannelIndex = Filtered[ChosenRow % Filtered.size()]->ChannelId;
            }
            DebugDropdownOpen = false;
        }
        else if (Input.PrimaryPointer.Pressed && !DropBounds.Contains(Cursor) && !DebugButtonBounds.Contains(Cursor))
        {
            DebugDropdownOpen = false;
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                            TOP-LEVEL VIEWPORT PRESENTATION
//------------------------------------------------------------------------------------------------------------------------

void ViewportPanel::Render(
    PixelSpace&             Surface,
    Rectangle2D             Bounds,
    const PaneInputReading& IncomingInput,
    double                  Δt,
    PixelSpace*             OverlaySurface)
{
    if (Bounds.Width <= 4.0f || Bounds.Height <= 4.0f)
    {
        return;
    }

    const bool WorkspaceDropdownOpenAtEntry = WorkspaceDropdownOpen;
    PaneInputReading Input = IncomingInput;
    if (WorkspaceDropdownOpenAtEntry)
    {
        const float CursorX = Input.PrimaryPointer.X;
        const float CursorY = Input.PrimaryPointer.Y;
        Input = {};
        Input.PrimaryPointer.X       = CursorX;
        Input.PrimaryPointer.Y       = CursorY;
        Input.PrimaryPointer.Enabled = false;
        Input.EscapePressed = IncomingInput.EscapePressed;
    }

    PixelSpace&   ActiveOverlay     = (OverlaySurface != nullptr) ? *OverlaySurface : Surface;
    const Point2D Cursor = { IncomingInput.PrimaryPointer.X, IncomingInput.PrimaryPointer.Y };
    const bool OverlayOpenBefore =
        WorkspaceDropdownOpenAtEntry || ConstructSheetOpen || RenderSettingsSheetOpen || RenderMenuOpen ||
        ProjectionDropdownOpen || HeaderDebugDropdownOpen;

    PushDiagnosticsSample(Δt);
    WorkspaceAppearance::ForwardInputToTextBuffer(ConstructSearchEditor, Input, Δt);
    if (Input.ShortcutAll)
    {
        ConfigureConstructSheetOpen(!ConstructSheetOpen);
    }
    if (Input.EscapePressed)
    {
        ConstructSheetOpen           = false;
        RenderSettingsSheetOpen       = false;
        ProjectionDropdownOpen       = false;
        WorkspaceDropdownOpen        = false;
        HeaderDebugDropdownOpen      = false;
        ConstructSearchEditor.Active = false;
    }

    const uint32_t ConstructedCount = (AttachedOutliner != nullptr) ? AttachedOutliner->QueryTotalCount() : 0u;
    const uint32_t VisibleCount     = (AttachedOutliner != nullptr) ? AttachedOutliner->QueryVisibleCount() : 0u;

    Surface.PushClip(Bounds);
    Surface.FillRectangle(Bounds, WorkspaceAppearance::QueryDockedPaneBackground());

    // 1. Viewport Toolbar (.viewport-toolbar: 51px heading row + 40px secondary toolbar row)
    const float ToolbarLeft  = Bounds.X + 12.0f;
    const float ToolbarRight = Bounds.Right() - 12.0f;
    const float HeadingY     = Bounds.Y;

    static constexpr std::array<const char*, 2u> WorkspaceOptions {{ "Scene", "Fracture" }};
    float SceneIdentityLeft = ToolbarLeft;
    WorkspaceButtonBounds = {};
    if (WorkspaceSelectionCallback)
    {
        WorkspaceButtonBounds = { ToolbarLeft, HeadingY + 10.0f, 166.0f, 31.0f };
        ControlPointer WorkspacePointer = IncomingInput.PrimaryPointer;
        if (ConstructSheetOpen || RenderSettingsSheetOpen || RenderMenuOpen || ProjectionDropdownOpen || HeaderDebugDropdownOpen)
        {
            WorkspacePointer.Enabled = false;
        }
        if (DropdownSelector::ConstructButton(
                Surface,
                WorkspaceButtonBounds,
                "Workspace: Scene",
                WorkspaceDropdownOpen,
                WorkspacePointer,
                1.0f,
                ControlIcon::Count,
                OptionalTooltip::FromTitled("Workspace", "Switch between the Scene and Fracture workspaces.")).Pressed)
        {
            WorkspaceDropdownOpen = !WorkspaceDropdownOpen;
            if (WorkspaceDropdownOpen)
            {
                ConstructSheetOpen       = false;
                RenderSettingsSheetOpen  = false;
                RenderMenuOpen           = false;
                ProjectionDropdownOpen   = false;
                HeaderDebugDropdownOpen  = false;
            }
        }
        SceneIdentityLeft = WorkspaceButtonBounds.Right() + 10.0f;
    }
    else
    {
        WorkspaceDropdownOpen = false;
    }

    // 1a. Left Scene Identity (24px Showcase folder-scene icon + "Scene" / "0 constructed" + PREVIEW tag)
    WorkspaceAppearance::ConstructShowcaseFolderIcon(Surface, { SceneIdentityLeft, HeadingY + 13.5f }, 24.0f, WorkspaceSurfaceColors::ShowcaseSage, 1.0f);
    WorkspaceAppearance::ConstructWeightedText(
        Surface,
        FontWeightClass::Regular,
        { SceneIdentityLeft + 34.0f, HeadingY + 11.0f },
        13.0f,
        ColorRgba{ 226, 226, 226, 255 },
        SceneTitle);

    char ConstructedCaption[64]{};
    std::snprintf(ConstructedCaption, sizeof(ConstructedCaption), "%u constructed", ConstructedCount);
    WorkspaceAppearance::ConstructWeightedText(
        Surface,
        FontWeightClass::Regular,
        { SceneIdentityLeft + 34.0f, HeadingY + 28.0f },
        9.0f,
        WorkspaceSurfaceColors::FaintInk,
        ConstructedCaption);

    const float SceneNameW  = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 13.0f, SceneTitle);
    const float SubCaptionW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.0f, ConstructedCaption);
    const float TagX        = SceneIdentityLeft + 34.0f + std::max(SceneNameW, SubCaptionW) + 12.0f;

    if (TagX + 58.0f < ToolbarRight - 210.0f)
    {
        const Rectangle2D PreviewTag{ TagX, HeadingY + 15.0f, 52.0f, 20.0f };
        Surface.FillRectangle(PreviewTag, ColorRgba{ 185, 151, 86, 22 }, 5.0f);
        Surface.StrokeRectangle(PreviewTag, ColorRgba{ 185, 151, 86, 52 }, 5.0f, 1.0f);
        WorkspaceAppearance::ConstructWeightedText(
            Surface,
            FontWeightClass::Regular,
            { PreviewTag.X + 7.5f, PreviewTag.Y + 5.5f },
            8.0f,
            WorkspaceSurfaceColors::PreviewGoldInk,
            "PREVIEW");
    }

    // 1b. Right Execution Mode Capsule Strip (Reusable ExecutionModeStrip: Edit / Simulate / Play-Pause)
    {
        const float TotalW = ExecutionModeStrip::PreferredStripWidth(false);
        const Rectangle2D StripBounds{ ToolbarRight - TotalW, HeadingY + 10.0f, TotalW, ExecutionModeStrip::RecommendedHeightPx };

        ExecutionModeStripReading StripReading {};
        StripReading.ActivePhase          = static_cast<ExecutionStripPhase>(ExecutionMode);
        StripReading.PlayPaused           = PlayPaused;
        StripReading.ShowPauseWhenPlaying = true;
        StripReading.ShowRewindButton     = false;
        StripReading.OverlayBlockingInput = OverlayOpenBefore;

        ControlPointer Pointer {};
        Pointer.X        = Input.PrimaryPointer.X;
        Pointer.Y        = Input.PrimaryPointer.Y;
        Pointer.Down     = Input.PrimaryPointer.Down;
        Pointer.Pressed  = Input.PrimaryPointer.Pressed;
        Pointer.Released = Input.PrimaryPointer.Released;

        const ExecutionModeStripResult StripResult = ExecutionModeStrip::Construct(Surface, StripBounds, StripReading, Pointer);
        if (StripResult.PlayToggleRequested)
        {
            TogglePlayPause();
        }
        else if (StripResult.PhaseChanged)
        {
            ConfigureExecutionMode(static_cast<ViewportExecutionMode>(StripResult.SelectedPhase), false);
        }

        // Play/Pause/Step/Stop toolbar controls next to the execution strip while Play or Simulate is active
        if (ExecutionMode != ViewportExecutionMode::Edit)
        {
            float RightEdgeX = StripBounds.X - 8.0f;
            const Rectangle2D StopBtn{ RightEdgeX - 54.0f, StripBounds.Y, 54.0f, StripBounds.Height };
            const bool StopHover = !OverlayOpenBefore && StopBtn.Contains(Cursor);
            Surface.FillRectangle(
                StopBtn,
                StopHover ? ColorRgba{ 165, 52, 48, 235 } : ColorRgba{ 46, 30, 32, 225 },
                StripBounds.Height * 0.5f);
            Surface.StrokeRectangle(StopBtn, ColorRgba{ 235, 110, 100, 110 }, StripBounds.Height * 0.5f, 1.0f);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Medium, { StopBtn.X + 13.0f, StopBtn.Y + 7.5f }, 11.5f,
                ColorRgba{ 245, 228, 225, 255 }, "Stop");
            if (StopHover && Input.PrimaryPointer.Pressed)
            {
                ConfigureExecutionMode(ViewportExecutionMode::Edit, false);
            }

            if (PlayPaused)
            {
                RightEdgeX = StopBtn.X - 6.0f;
                const Rectangle2D StepBtn{ RightEdgeX - 54.0f, StripBounds.Y, 54.0f, StripBounds.Height };
                const bool StepHover = !OverlayOpenBefore && StepBtn.Contains(Cursor);
                Surface.FillRectangle(
                    StepBtn,
                    StepHover ? ColorRgba{ 58, 92, 138, 235 } : ColorRgba{ 30, 38, 52, 225 },
                    StripBounds.Height * 0.5f);
                Surface.StrokeRectangle(StepBtn, ColorRgba{ 130, 185, 245, 115 }, StripBounds.Height * 0.5f, 1.0f);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Medium, { StepBtn.X + 13.0f, StepBtn.Y + 7.5f }, 11.5f,
                    ColorRgba{ 225, 238, 255, 255 }, "Step");
                if (StepHover && Input.PrimaryPointer.Pressed)
                {
                    RequestSimulationStep();
                }
            }
        }
    }

    // 1c. Secondary Toolbar Row (31px capsule controls below subtle separator)
    const float ToolbarSepY = HeadingY + 51.0f;
    Surface.StrokeLine({ ToolbarLeft, ToolbarSepY }, { ToolbarRight, ToolbarSepY }, ColorRgba{ 255, 255, 255, 14 }, 1.0f);
    const float ToolsRowY = ToolbarSepY + 9.0f;

    // Construct Ctrl+A cream capsule button
    const Rectangle2D ConstructBtn{ ToolbarLeft, ToolsRowY, 134.0f, 31.0f };
    {
        const bool Hovered = ConstructBtn.Contains(Cursor);
        Surface.FillRectangle(
            ConstructBtn,
            Hovered ? ColorRgba{ 252, 252, 250, 255 } : WorkspaceSurfaceColors::ConstructCream,
            15.5f);
        Surface.StrokeRectangle(ConstructBtn, ColorRgba{ 238, 238, 235, 255 }, 15.5f, 1.0f);

        WorkspaceAppearance::ConstructConstructIcon(
            Surface,
            { ConstructBtn.X + 12.0f, ConstructBtn.Y + 7.5f },
            16.0f,
            WorkspaceSurfaceColors::ConstructDarkInk);
        WorkspaceAppearance::ConstructWeightedText(
            Surface,
            FontWeightClass::Regular,
            { ConstructBtn.X + 34.0f, ConstructBtn.Y + 8.5f },
            11.0f,
            WorkspaceSurfaceColors::ConstructDarkInk,
            "Construct");

        Surface.StrokeLine(
            { ConstructBtn.X + 91.0f, ConstructBtn.Y + 8.0f },
            { ConstructBtn.X + 91.0f, ConstructBtn.Bottom() - 8.0f },
            ColorRgba{ 0, 0, 0, 36 },
            1.0f);
        WorkspaceAppearance::ConstructWeightedText(
            Surface,
            FontWeightClass::Regular,
            { ConstructBtn.X + 98.0f, ConstructBtn.Y + 10.0f },
            9.0f,
            ColorRgba{ 112, 112, 112, 255 },
            "Ctrl+A");

        if (Hovered && Input.PrimaryPointer.Pressed)
        {
            ConfigureConstructSheetOpen(!ConstructSheetOpen);
        }
    }

    // Focus reticle capsule icon button (39x31)
    const Rectangle2D FocusBtn{ ConstructBtn.Right() + 6.0f, ToolsRowY, 39.0f, 31.0f };
    {
        const bool Hovered = !OverlayOpenBefore && FocusBtn.Contains(Cursor);
        Surface.FillRectangle(FocusBtn, Hovered ? ColorRgba{ 43, 43, 43, 255 } : ColorRgba{ 26, 26, 26, 255 }, 15.5f);
        Surface.StrokeRectangle(FocusBtn, ColorRgba{ 255, 255, 255, 20 }, 15.5f, 1.0f);
        WorkspaceAppearance::ConstructFocusIcon(
            Surface,
            { FocusBtn.X + 11.5f, FocusBtn.Y + 7.5f },
            16.0f,
            Hovered ? ColorRgba{ 222, 222, 222, 255 } : ColorRgba{ 147, 147, 147, 255 });
        if (Hovered && Input.PrimaryPointer.Pressed)
        {
            ViewportZoomScale = 1.0f;
            if (OnNavigationDirective)
            {
                OnNavigationDirective(ViewportNavigationDirective::FitView);
            }
        }
    }

    // Divider
    Surface.StrokeLine(
        { FocusBtn.Right() + 6.0f, ToolsRowY + 6.0f },
        { FocusBtn.Right() + 6.0f, ToolsRowY + 25.0f },
        ColorRgba{ 255, 255, 255, 20 },
        1.0f);

    // Projection selector dropdown (Reusable Studio Controls DropdownSelector style: Perspective / Orthographic / Top / Front / Right)
    const Rectangle2D ProjectionBtn{ FocusBtn.Right() + 13.0f, ToolsRowY, 158.0f, 31.0f };
    {
        const ViewportProjectionPreset ActivePreset =
            (SplitViewportEnabled && ActivePaneIndex == 1u) ? SecondaryProjection : PrimaryProjection;
        ControlPointer ProjPointer = Input.PrimaryPointer;
        if (ConstructSheetOpen || RenderSettingsSheetOpen)
        {
            ProjPointer.Enabled = false;
        }
        const ControlContact ProjHit = DropdownSelector::ConstructButton(
            Surface,
            ProjectionBtn,
            WorkspaceAppearance::QueryProjectionPresetLabel(ActivePreset),
            ProjectionDropdownOpen,
            ProjPointer,
            1.0f,
            ControlIcon::CameraBody);
        if (ProjHit.Pressed)
        {
            ActiveProjectionAnchorBounds = ProjectionBtn;
            ProjectionDropdownOpen       = !ProjectionDropdownOpen;
            ConstructSheetOpen           = false;
            RenderSettingsSheetOpen      = false;
            DebugDropdownOpen            = false;
        }
    }

    // Right-aligned secondary tools: Split Viewport, Diagnostics, Settings (each 39x31 capsule)
    const Rectangle2D RenderBtn{ ToolbarRight - 92.0f, ToolsRowY, 92.0f, 31.0f };
    const Rectangle2D DiagnosticsBtn{ RenderBtn.X - 5.0f - 39.0f, ToolsRowY, 39.0f, 31.0f };
    RenderMenuButtonBounds = RenderBtn;
    const Rectangle2D SplitBtn{ DiagnosticsBtn.X - 5.0f - 39.0f, ToolsRowY, 39.0f, 31.0f };

    // Header Debug View Dropdown Pill (1-click access to Lit + 15 modular debug views)
    {
        const float DebugStartX = ProjectionBtn.Right() + 8.0f;
        std::string HeaderDbgLabel = "Debug: ";
        HeaderDbgLabel += QueryDebugChannelName(DisplaySettings.DebugChannelIndex);
        const float DbgBtnW = std::clamp(
            WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.5f, HeaderDbgLabel) + 38.0f,
            102.0f, 156.0f);
        if (DebugStartX + DbgBtnW + 8.0f < SplitBtn.X)
        {
            const Rectangle2D HeaderDbgBtn{ DebugStartX, ToolsRowY, DbgBtnW, 31.0f };
            HeaderDebugButtonBounds = HeaderDbgBtn;
            ControlPointer DbgPtr   = Input.PrimaryPointer;
            if (ConstructSheetOpen || RenderSettingsSheetOpen || ProjectionDropdownOpen)
            {
                DbgPtr.Enabled = false;
            }
            if (DropdownSelector::ConstructButton(
                    Surface, HeaderDbgBtn, HeaderDbgLabel.c_str(), HeaderDebugDropdownOpen, DbgPtr).Pressed)
            {
                HeaderDebugDropdownOpen = !HeaderDebugDropdownOpen;
                ProjectionDropdownOpen  = false;
                ConstructSheetOpen      = false;
                RenderSettingsSheetOpen       = false;
            }

            // Gizmo Coordinate Space Pill: Local (default) / Global / World
            const float SpaceBtnX = HeaderDbgBtn.Right() + 6.0f;
            constexpr float SpaceBtnW = 92.0f;
            if (SpaceBtnX + SpaceBtnW + 8.0f < SplitBtn.X)
            {
                static constexpr std::array<const char*, 3> kGizmoSpaceNames = {{
                    "Space: Local",
                    "Space: Global",
                    "Space: World",
                }};
                const uint32_t SpaceIdx = DisplaySettings.GizmoCoordinateSpaceIndex % 3u;
                const Rectangle2D SpaceBtn{ SpaceBtnX, ToolsRowY, SpaceBtnW, 31.0f };
                const bool SpaceHovered = !OverlayOpenBefore && SpaceBtn.Contains(Cursor);
                const bool IsLocal      = (SpaceIdx == 0u);
                const ColorRgba SpaceBg = IsLocal
                    ? (SpaceHovered ? ColorRgba{ 48, 41, 32, 255 } : ColorRgba{ 36, 31, 25, 255 })
                    : (SpaceHovered ? ColorRgba{ 43, 43, 43, 255 } : ColorRgba{ 26, 26, 26, 255 });
                Surface.FillRectangle(SpaceBtn, SpaceBg, 15.5f);
                Surface.StrokeRectangle(
                    SpaceBtn,
                    IsLocal ? ColorRgba{ 191, 162, 122, 95 } : ColorRgba{ 255, 255, 255, 20 },
                    15.5f,
                    1.0f);
                const float LabelW = WorkspaceAppearance::MeasureWeightedTextWidth(
                    Surface, FontWeightClass::Regular, 10.2f, kGizmoSpaceNames[SpaceIdx]);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface,
                    FontWeightClass::Regular,
                    { SpaceBtn.X + (SpaceBtn.Width - LabelW) * 0.5f, SpaceBtn.Y + 9.0f },
                    10.2f,
                    IsLocal ? ColorRgba{ 226, 198, 154, 255 } : ColorRgba{ 208, 212, 218, 255 },
                    kGizmoSpaceNames[SpaceIdx]);
                if (SpaceHovered && Input.PrimaryPointer.Pressed)
                {
                    DisplaySettings.GizmoCoordinateSpaceIndex = (SpaceIdx + 1u) % 3u;
                }
            }
        }
    }

    auto ConstructSecondaryToolButton = [&](Rectangle2D Btn, bool ToggledOn, auto ConstructIconFn)
    {
        const bool      Hovered = Btn.Contains(Cursor);
        const ColorRgba BtnBg   = ToggledOn ? ColorRgba{ 46, 39, 30, 255 }
                                            : (Hovered ? ColorRgba{ 43, 43, 43, 255 } : ColorRgba{ 26, 26, 26, 255 });
        if (ToggledOn)
        {
            Surface.FillRectangle(Btn, BtnBg, 15.5f);
            Surface.StrokeRectangle(Btn, ColorRgba{ 191, 162, 122, 110 }, 15.5f, 1.0f);
        }
        else
        {
            Surface.FillRectangle(Btn, BtnBg, 15.5f);
            Surface.StrokeRectangle(Btn, ColorRgba{ 255, 255, 255, 20 }, 15.5f, 1.0f);
        }
        const ColorRgba Ink = ToggledOn ? ColorRgba{ 222, 193, 147, 255 }
                                        : (Hovered ? ColorRgba{ 222, 222, 222, 255 } : ColorRgba{ 147, 147, 147, 255 });
        ConstructIconFn(Point2D{ Btn.X + 11.5f, Btn.Y + 7.5f }, Ink, BtnBg);
        return Hovered && Input.PrimaryPointer.Pressed;
    };

    if (ConstructSecondaryToolButton(
            SplitBtn,
            SplitViewportEnabled,
            [&](Point2D Origin, ColorRgba Ink, ColorRgba BtnBg)
            { WorkspaceAppearance::ConstructSplitViewportIcon(Surface, Origin, 16.0f, Ink, BtnBg); }))
    {
        ConfigureSplitViewport(!SplitViewportEnabled);
    }

    if (ConstructSecondaryToolButton(
            DiagnosticsBtn,
            DiagnosticsVisible,
            [&](Point2D Origin, ColorRgba Ink, ColorRgba /*BtnBg*/)
            { WorkspaceAppearance::ConstructDiagnosticsIcon(Surface, Origin, 16.0f, Ink); }))
    {
        DiagnosticsVisible = !DiagnosticsVisible;
    }

    // Dedicated Render menu button (replaces the old gear/settings sheet trigger)
    {
        const bool MenuActive = RenderMenuOpen || RenderSettingsSheetOpen;
        const bool Hovered    = !OverlayOpenBefore && RenderBtn.Contains(Cursor);
        Surface.FillRectangle(RenderBtn, MenuActive ? ColorRgba{ 46, 39, 30, 255 } : (Hovered ? ColorRgba{ 43, 43, 43, 255 } : ColorRgba{ 26, 26, 26, 255 }), 15.5f);
        Surface.StrokeRectangle(RenderBtn, MenuActive ? ColorRgba{ 191, 162, 122, 110 } : ColorRgba{ 255, 255, 255, 20 }, 15.5f, 1.0f);
        const char* RenderLabel = "Render";
        const float RenderLabelW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 10.5f, RenderLabel);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Medium,
            { RenderBtn.Center().X - RenderLabelW * 0.5f - 5.0f, RenderBtn.Y + 9.0f }, 10.5f,
            MenuActive ? ColorRgba{ 222, 193, 147, 255 } : ColorRgba{ 190, 190, 190, 255 }, RenderLabel);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular,
            { RenderBtn.Center().X + RenderLabelW * 0.5f - 1.0f, RenderBtn.Y + 10.0f }, 9.0f,
            MenuActive ? ColorRgba{ 222, 193, 147, 255 } : ColorRgba{ 150, 150, 150, 255 }, "v");
        if (Hovered && Input.PrimaryPointer.Pressed)
        {
            RenderMenuOpen         = !RenderMenuOpen;
            ProjectionDropdownOpen = false;
            HeaderDebugDropdownOpen = false;
            ConstructSheetOpen     = false;
        }
    }

    // 2. Viewport Canvas (.scene-image) above 46px footer
    constexpr float   FooterHeight = 46.0f;
    const float       CanvasTopY   = ToolsRowY + 42.0f;
    const Rectangle2D CanvasBounds{
        ToolbarLeft,
        CanvasTopY,
         std::max(20.0f, ToolbarRight - ToolbarLeft),
        std::max(20.0f, Bounds.Bottom() - FooterHeight - CanvasTopY)
    };

    if (!SplitViewportEnabled)
    {
        RenderCanvasPane(Surface, CanvasBounds, PrimaryProjection, 0u, ConstructedCount, Input, OverlayOpenBefore);
    }
    else
    {
        const float       PaneGap = 2.0f;
        const float       HalfW   = (CanvasBounds.Width - PaneGap) * 0.5f;
        const Rectangle2D LeftPane{ CanvasBounds.X, CanvasBounds.Y, HalfW, CanvasBounds.Height };
        const Rectangle2D RightPane{ LeftPane.Right() + PaneGap, CanvasBounds.Y, HalfW, CanvasBounds.Height };

        Surface.FillRectangle(CanvasBounds, ColorRgba{ 38, 38, 38, 255 });
        RenderCanvasPane(Surface, LeftPane, PrimaryProjection, 0u, ConstructedCount, Input, OverlayOpenBefore);
        RenderCanvasPane(Surface, RightPane, SecondaryProjection, 1u, ConstructedCount, Input, OverlayOpenBefore);
    }

    if (DiagnosticsVisible)
    {
        RenderDiagnosticsPanel(Surface, CanvasBounds, ConstructedCount, VisibleCount, Input);
    }

    // 3. Viewport Footer (.viewport-footer: 46px height)
    const Rectangle2D FooterBounds{ ToolbarLeft, Bounds.Bottom() - FooterHeight, CanvasBounds.Width, FooterHeight };
    {
        float FootX = FooterBounds.X + 4.0f;
        const float FootY = FooterBounds.Y + 16.0f;

        const char* StatusWord = "READY";
        ColorRgba   StatusInk  = WorkspaceSurfaceColors::StatusGreen;
        if (ExecutionMode == ViewportExecutionMode::Simulate)
        {
            StatusWord = "SIMULATING";
            StatusInk  = WorkspaceSurfaceColors::PreviewGoldInk;
        }
        else if (ExecutionMode == ViewportExecutionMode::Play)
        {
            StatusWord = PlayPaused ? "PAUSED" : "PLAYING";
            StatusInk  = PlayPaused ? WorkspaceSurfaceColors::SelectionAmber : WorkspaceSurfaceColors::StatusGreen;
        }

        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { FootX, FootY }, 10.0f, StatusInk, StatusWord);
        FootX += WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.0f, StatusWord) + 8.0f;

        float RightReservedW = 4.0f;
        if (LastViewportTiming.SmoothedFps > 0.1f)
        {
            const float ActiveWorldMs = (LastViewportTiming.SmoothedFps > 0.1f)
                ? (1000.0f / LastViewportTiming.SmoothedFps)
                : LastViewportTiming.TotalFrameMs;
            char PerfSummary[96]{};
            if (LastViewportTiming.RenderWidthPx > 0u && LastViewportTiming.RenderHeightPx > 0u)
            {
                std::snprintf(
                    PerfSummary,
                    sizeof(PerfSummary),
                    "%.1f FPS  -  %.1f ms  -  %ux%u",
                    LastViewportTiming.SmoothedFps,
                    ActiveWorldMs,
                    LastViewportTiming.RenderWidthPx,
                    LastViewportTiming.RenderHeightPx);
            }
            else
            {
                std::snprintf(
                    PerfSummary,
                    sizeof(PerfSummary),
                    "%.1f FPS  -  %.1f ms",
                    LastViewportTiming.SmoothedFps,
                    ActiveWorldMs);
            }
            const float PerfW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 10.0f, PerfSummary);
            if (FooterBounds.Right() - PerfW - 8.0f > FootX + 64.0f)
            {
                const ColorRgba PerfInk = (LastViewportTiming.SmoothedFps >= 30.0f)
                    ? WorkspaceSurfaceColors::StatusGreen
                    : ((LastViewportTiming.SmoothedFps >= 20.0f)
                        ? WorkspaceSurfaceColors::SelectionAmber
                        : ColorRgba{ 226, 118, 104, 255 });
                WorkspaceAppearance::ConstructWeightedText(
                    Surface,
                    FontWeightClass::Medium,
                    { FooterBounds.Right() - PerfW - 6.0f, FootY },
                    10.0f,
                    PerfInk,
                    PerfSummary);
                RightReservedW = PerfW + 18.0f;
            }
        }

        char TailSummary[224]{};
        std::snprintf(
            TailSummary,
            sizeof(TailSummary),
            "-  CONSTRUCTED %u  -  %u visible  -  %s%s%s%s",
            ConstructedCount,
            VisibleCount,
            QueryQualityTierName(DisplaySettings.QualityTier),
            SplitViewportEnabled ? "  -  SPLIT VIEW" : "",
            ProbeReadoutText.empty() ? "" : "  -  ",
            ProbeReadoutText.c_str());
        WorkspaceAppearance::ConstructTruncatedText(
            Surface,
            FontWeightClass::Regular,
            { FootX, FootY },
            std::max(20.0f, FooterBounds.Right() - RightReservedW - FootX),
            10.0f,
            ColorRgba{ 118, 118, 118, 255 },
            TailSummary);
    }

    Surface.PopClip();

    // 4. Projection Dropdown (DropdownSelector::ConstructOptionSheet), Construct Dialog & Settings Sheet Overlays (zero shadow)
    if (ProjectionDropdownOpen)
    {
        const Rectangle2D ProjAnchor =
            (ActiveProjectionAnchorBounds.Width > 1.0f && ActiveProjectionAnchorBounds.Height > 1.0f)
                ? ActiveProjectionAnchorBounds
                : ProjectionBtn;
        constexpr std::array<const char*, 5> ProjectionOptions = {{
            "Perspective",
            "Orthographic",
            "Top",
            "Front",
            "Right",
        }};
        const ViewportProjectionPreset Current    =
            (SplitViewportEnabled && ActivePaneIndex == 1u) ? SecondaryProjection : PrimaryProjection;
        const uint32_t    CurrentIdx = static_cast<uint32_t>(Current);
        uint32_t          ChosenIdx  = CurrentIdx;
        const Rectangle2D DropSheet  = DropdownSelector::QuerySheetBounds(
            ActiveOverlay, ProjAnchor, ProjectionOptions.data(), static_cast<uint32_t>(ProjectionOptions.size()));

        if (DropdownSelector::ConstructOptionSheet(
                ActiveOverlay,
                ProjAnchor,
                ProjectionOptions.data(),
                static_cast<uint32_t>(ProjectionOptions.size()),
                CurrentIdx,
                Input.PrimaryPointer,
                ChosenIdx).Clicked)
        {
            const auto SelectedPreset = static_cast<ViewportProjectionPreset>(ChosenIdx);
            if (SplitViewportEnabled && ActivePaneIndex == 1u)
            {
                SecondaryProjection = SelectedPreset;
            }
            else
            {
                PrimaryProjection = SelectedPreset;
            }
            ProjectionDropdownOpen = false;
        }
        else if (OverlayOpenBefore && Input.PrimaryPointer.Pressed && !DropSheet.Contains(Cursor) && !ProjAnchor.Contains(Cursor) && !ProjectionBtn.Contains(Cursor))
        {
            ProjectionDropdownOpen = false;
        }
    }

    if (HeaderDebugDropdownOpen)
    {
        const auto Filtered = CollectDebugEntriesForEngine(DisplaySettings.RenderEngineIndex);
        std::vector<const char*> HeaderDebugOptions;
        HeaderDebugOptions.reserve(Filtered.size());
        uint32_t CurRow = 0u;
        for (uint32_t I = 0u; I < static_cast<uint32_t>(Filtered.size()); ++I)
        {
            HeaderDebugOptions.push_back(Filtered[I]->HeaderLabel);
            if (Filtered[I]->ChannelId == DisplaySettings.DebugChannelIndex)
            {
                CurRow = I;
            }
        }
        const Rectangle2D DropSheet = DropdownSelector::QuerySheetBounds(
            ActiveOverlay, HeaderDebugButtonBounds, HeaderDebugOptions.data(), static_cast<uint32_t>(HeaderDebugOptions.size()));
        uint32_t ChosenRow = CurRow;
        if (DropdownSelector::ConstructOptionSheet(
                ActiveOverlay, HeaderDebugButtonBounds, HeaderDebugOptions.data(),
                static_cast<uint32_t>(HeaderDebugOptions.size()), CurRow, Input.PrimaryPointer, ChosenRow).Clicked)
        {
            if (!Filtered.empty())
            {
                DisplaySettings.DebugChannelIndex = Filtered[ChosenRow % Filtered.size()]->ChannelId;
            }
            HeaderDebugDropdownOpen = false;
        }
        else if (OverlayOpenBefore && Input.PrimaryPointer.Pressed &&
                 !DropSheet.Contains(Cursor) && !HeaderDebugButtonBounds.Contains(Cursor))
        {
            HeaderDebugDropdownOpen = false;
        }
    }

    if (RenderMenuOpen)
    {
        // Dedicated Render Settings menu: pick a section, the dedicated panel opens on it.
        constexpr std::array<const char*, 5> RenderMenuOptions = {{
            "Renderer...",
            "Lighting & Shadows...",
            "Path Tracing...",
            "Nanite LOD...",
            "Atmosphere...",
        }};
        const Rectangle2D MenuSheet = DropdownSelector::QuerySheetBounds(
            ActiveOverlay, RenderMenuButtonBounds, RenderMenuOptions.data(), static_cast<uint32_t>(RenderMenuOptions.size()));
        uint32_t ChosenIdx = RenderSettingsSection;
        if (DropdownSelector::ConstructOptionSheet(
                ActiveOverlay, RenderMenuButtonBounds, RenderMenuOptions.data(),
                static_cast<uint32_t>(RenderMenuOptions.size()), RenderSettingsSection, Input.PrimaryPointer, ChosenIdx).Clicked)
        {
            RenderSettingsSection = ChosenIdx;
            RenderMenuOpen        = false;
            ConfigureRenderSettingsSheetOpen(true);
        }
        else if (OverlayOpenBefore && Input.PrimaryPointer.Pressed &&
                 !MenuSheet.Contains(Cursor) && !RenderMenuButtonBounds.Contains(Cursor))
        {
            RenderMenuOpen = false;
        }
    }

    if (ConstructSheetOpen)
    {
        RenderConstructDialog(ActiveOverlay, Bounds, Input, Δt);
        if (OverlayOpenBefore && Input.PrimaryPointer.Pressed && !ConstructBtn.Contains(Cursor) && !ConstructDragActive)
        {
            const Rectangle2D DialogRect = QueryConstructDialogBounds(Bounds);
            if (!DialogRect.Contains(Cursor))
            {
                ConstructSheetOpen = false;
            }
        }
    }

    if (RenderSettingsSheetOpen)
    {
        RenderSettingsSheet(ActiveOverlay, Bounds, { RenderBtn.Right(), RenderBtn.Bottom() }, Input);
        if (OverlayOpenBefore && Input.PrimaryPointer.Pressed && !RenderBtn.Contains(Cursor))
        {
            const float SheetW = 286.0f;
            const float SheetH = std::min(796.0f, std::max(426.0f, Bounds.Height - 22.0f));
            const float SheetX = std::clamp(RenderBtn.Right() - SheetW, Bounds.X + 10.0f, std::max(Bounds.X + 10.0f, Bounds.Right() - SheetW - 10.0f));
            const Rectangle2D SheetRect{ SheetX, RenderBtn.Bottom() + 6.0f, SheetW, SheetH };
            const uint32_t    FilteredDebugCnt     = static_cast<uint32_t>(CollectDebugEntriesForEngine(DisplaySettings.RenderEngineIndex).size());
            const Rectangle2D EngineSheetRect      = DropdownSelector::QuerySheetBounds(EngineButtonBounds, 6u);
            const Rectangle2D ShadowSheetRect      = DropdownSelector::QuerySheetBounds(ShadowButtonBounds, 5u);
            const Rectangle2D SurfelTierSheetRect  = DropdownSelector::QuerySheetBounds(SurfelTierButtonBounds, 3u);
            const Rectangle2D DebugSheetRect       = DropdownSelector::QuerySheetBounds(DebugButtonBounds, std::max(1u, FilteredDebugCnt));
            const bool InDropdown =
                (EngineDropdownOpen      && EngineSheetRect.Contains(Cursor)) ||
                (ShadowDropdownOpen      && ShadowSheetRect.Contains(Cursor)) ||
                (SurfelTierDropdownOpen  && SurfelTierSheetRect.Contains(Cursor)) ||
                (DebugDropdownOpen       && DebugSheetRect.Contains(Cursor));
            if (!SheetRect.Contains(Cursor) && !InDropdown)
            {
                RenderSettingsSheetOpen = false;
                EngineDropdownOpen      = false;
                ShadowDropdownOpen      = false;
                SurfelTierDropdownOpen  = false;
                DebugDropdownOpen       = false;
            }
        }
    }

    if (WorkspaceDropdownOpen && WorkspaceSelectionCallback)
    {
        const Rectangle2D WorkspaceSheetBounds = DropdownSelector::QuerySheetBounds(
            ActiveOverlay, WorkspaceButtonBounds, WorkspaceOptions.data(), static_cast<uint32_t>(WorkspaceOptions.size()));
        uint32_t ChosenWorkspace = 0u;
        const ControlContact Choice = DropdownSelector::ConstructOptionSheet(
            ActiveOverlay,
            WorkspaceButtonBounds,
            WorkspaceOptions.data(),
            static_cast<uint32_t>(WorkspaceOptions.size()),
            0u,
            IncomingInput.PrimaryPointer,
            ChosenWorkspace);
        if (Choice.Clicked && ChosenWorkspace < WorkspaceOptions.size())
        {
            WorkspaceDropdownOpen = false;
            WorkspaceSelectionCallback(ChosenWorkspace);
        }
        else if (IncomingInput.PrimaryPointer.Pressed &&
                 !WorkspaceSheetBounds.Contains(Cursor) && !WorkspaceButtonBounds.Contains(Cursor))
        {
            WorkspaceDropdownOpen = false;
        }
    }
}

void ViewportPanel::PresentInImGuiPane(double Δt, float ScaleFactor)
{
    if (ImGui::GetCurrentContext() == nullptr)
    {
        return;
    }

    const float  SafeScale = std::max(0.25f, ScaleFactor);
    const ImVec2 WinPos    = ImGui::GetWindowPos();
    const ImVec2 WinSize   = ImGui::GetWindowSize();
    const ImVec2 CursorPos = ImGui::GetCursorScreenPos();
    const float  TopY      = CursorPos.y - ImGui::GetStyle().WindowPadding.y;
    const float  PaneH     = std::max(1.0f, (WinPos.y + WinSize.y) - TopY);

    ImGui::InvisibleButton("##FrontierViewportCanvas", ImVec2(std::max(1.0f, ImGui::GetContentRegionAvail().x), std::max(1.0f, ImGui::GetContentRegionAvail().y)));

    const Rectangle2D ScreenBounds{ WinPos.x, TopY, WinSize.x, PaneH };
    const Rectangle2D LogicalBounds{ 0.0f, 0.0f, WinSize.x / SafeScale, PaneH / SafeScale };

    PixelSpace WindowSurface(ImGui::GetWindowDrawList(), { ScreenBounds.X, ScreenBounds.Y }, SafeScale);
    PixelSpace ForegroundSurface(ImGui::GetForegroundDrawList(), { ScreenBounds.X, ScreenBounds.Y }, SafeScale);

    PaneInputReading Input = WorkspaceAppearance::CaptureImGuiPaneInput(ScreenBounds, SafeScale);
    WorkspaceAppearance::EnforcePanePointerOwnership(this, Input);
    Render(WindowSurface, LogicalBounds, Input, Δt, &ForegroundSurface);
    WorkspaceAppearance::UpdatePanePointerOwnership(this, ScreenBounds, SafeScale, Input, QueryWorkspaceDropdownOpen());
}

} // namespace Frontier
