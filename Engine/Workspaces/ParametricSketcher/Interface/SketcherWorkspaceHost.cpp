/*============================================================================================================================================
                                                       SKETCHERWORKSPACEHOST.CPP
============================================================================================================================================*/
// 🧩 Implementation of SketcherWorkspaceHost: Vulkan offscreen B-rep rasterization + ImTextureData upload + 5 dockable tabs

#include "Engine/Workspaces/ParametricSketcher/Interface/SketcherWorkspaceHost.h"

#include "Engine/Workspaces/ParametricSketcher/Document/SketcherDocumentCodec.h"
#include "Engine/Workspaces/ParametricSketcher/Interface/SketcherIcons.h"
#include "Engine/Workspaces/ParametricSketcher/Interface/SketcherProjectBrowser.h"
#include "Engine/Constants/EngineConstants.h"

#include <volk.h>

#include <algorithm>
#include <chrono>
#include <cstring>

namespace Frontier::Workspaces
{

SketcherWorkspaceHost::~SketcherWorkspaceHost() noexcept
{
    Finalize();
}

bool SketcherWorkspaceHost::Initialize(
    GeometricRaster::VulkanInterchange* Interchange,
    const std::filesystem::path&        CompiledShaderDir,
    const std::filesystem::path&        IconsRoot,
    const std::string&                  InitialDocumentPath,
    std::string*                        OutDiagnostic)
{
    Finalize();

    Device  = Interchange;
    Options = Sketcher::SketcherOptions{};
    if (!InitialDocumentPath.empty())
    {
        Options.DocumentPath = InitialDocumentPath;
    }

    if (ImGui::GetCurrentContext() != nullptr)
    {
        SketcherIconPresentation::Attach(IconsRoot);
        Sketcher::ConfigureSketcherInterface(Options);
    }
    Sketcher::InitialiseSketcherWorkspace(State, Options);

    if (!InitialDocumentPath.empty() && std::filesystem::exists(InitialDocumentPath))
    {
        (void)OpenDocumentPath(InitialDocumentPath, OutDiagnostic);
    }

    if (Device != nullptr)
    {
        std::string RasterDiag {};
        if (Rasterizer.Create(*Device, CompiledShaderDir, RasterDiag, 1u))
        {
            Rasterizer.Resize(640u, 360u);
            RasterReady = true;
            State.DeviceLabel = std::string(Device->QueryAdapterName());
            Sketcher::RefreshSketcherMatcaps(State);
            RenderViewportTarget();
        }
        else if (OutDiagnostic != nullptr)
        {
            *OutDiagnostic = RasterDiag;
        }
    }

    Initialized = true;
    return true;
}

void SketcherWorkspaceHost::Finalize() noexcept
{
    ViewportTexture.DestroyPixels();
    for (auto& Thumbnail : State.Matcaps.Thumbnails)
    {
        if (!Thumbnail) continue;
        Thumbnail->DestroyPixels();
        Thumbnail->SetStatus(ImTextureStatus_Destroyed);
    }
    Sketcher::ReleaseSketcherProjectBrowserTextures(State);
    DirectGpuTextureId          = 0ull;
    UploadedMatcapGen           = 0u;
    LastViewportRenderSignature = 0ull;
    LastProbeX                  = -1;
    LastProbeY                  = -1;

    if (RasterReady)
    {
        Rasterizer.Destroy();
        RasterReady = false;
    }
    Device      = nullptr;
    Initialized = false;
}

void SketcherWorkspaceHost::AttachContentBrowserPanel(ContentBrowserPanel* TargetPanel) noexcept
{
    BoundBrowser = TargetPanel;
    if (BoundBrowser != nullptr)
    {
        BoundBrowser->ConfigureWorkspaceDomain(WorkspaceCategory::GeometryCad);
    }
}

void SketcherWorkspaceHost::AttachImGuiPresenter(GeometricRaster::ImGuiOverlayRasterization* Presenter) noexcept
{
    ImGuiPresenter     = Presenter;
    DirectGpuTextureId = 0ull;
    LastViewportRenderSignature = 0ull;
}

ImTextureRef SketcherWorkspaceHost::QueryViewportTextureRef() noexcept
{
    if (DirectGpuTextureId != 0ull)
    {
        return ImTextureRef(static_cast<ImTextureID>(DirectGpuTextureId));
    }
    return (ViewportTexture.Pixels != nullptr) ? ViewportTexture.GetTexRef() : ImTextureRef();
}

void SketcherWorkspaceHost::SynchronizeHostScale(float ScaleFactor) noexcept
{
    HostScaleFactor = std::clamp(ScaleFactor, 0.25f, 4.0f);
}

void SketcherWorkspaceHost::RegisterDockPanes(Components::HeadlessWorkspaceDockContainer& DockContainer)
{
    using Components::DockPlacementDirection;
    using Components::PaneDirectiveMask;
    using Components::WorkspaceDockPaneDescriptor;

    RegisteredTabCount = 0u;

    (void)DockContainer.RegisterPane(WorkspaceDockPaneDescriptor{
        "Outliner",
        DockPlacementDirection::SplitLeft,
        0.20f,
        PaneDirectiveMask::StandardPaneDirectives,
        [this]() { Sketcher::DrawSketcherOutlinerPanel(State); },
    });
    ++RegisteredTabCount;

    (void)DockContainer.RegisterPane(WorkspaceDockPaneDescriptor{
        "Viewport",
        DockPlacementDirection::CenterTabGroup,
        0.57f,
        PaneDirectiveMask::CentralViewportDirectives,
        [this]()
        {
            RenderViewportTarget();
            Sketcher::DrawSketcherViewportPanel(State, QueryViewportTextureRef());
        },
    });
    ++RegisteredTabCount;

    (void)DockContainer.RegisterPane(WorkspaceDockPaneDescriptor{
        "Drawing Sheet",
        DockPlacementDirection::CenterTabGroup,
        0.57f,
        PaneDirectiveMask::StandardPaneDirectives,
        [this]() { Sketcher::DrawSketcherDrawingSheetPanel(State); },
    });
    ++RegisteredTabCount;

    (void)DockContainer.RegisterPane(WorkspaceDockPaneDescriptor{
        "Construct",
        DockPlacementDirection::CenterTabGroup,
        0.57f,
        PaneDirectiveMask::StandardPaneDirectives,
        [this]() { Sketcher::DrawSketcherConstructPanel(State); },
    });
    ++RegisteredTabCount;

    (void)DockContainer.RegisterPane(WorkspaceDockPaneDescriptor{
        "Inspector",
        DockPlacementDirection::SplitRight,
        0.23f,
        PaneDirectiveMask::StandardPaneDirectives,
        [this]() { Sketcher::DrawSketcherInspectorPanel(State); },
    });
    ++RegisteredTabCount;
}

void SketcherWorkspaceHost::BeginFrame(double DeltaSeconds)
{
    LastDeltaSeconds = std::max(1.0e-4, DeltaSeconds);
    Sketcher::BeginSketcherHostedFrame(State);
}

void SketcherWorkspaceHost::RenderFullscreenViewport(float WidthPx, float HeightPx)
{
    const float FullW = std::max(120.0f, WidthPx);
    const float FullH = std::max(120.0f, HeightPx);
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(FullW, FullH), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    constexpr ImGuiWindowFlags FullscreenFlags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoDocking;
    if (ImGui::Begin("##SolidArcFullscreenViewport", nullptr, FullscreenFlags))
    {
        RenderViewportTarget();
        Sketcher::DrawSketcherViewportPanel(State, QueryViewportTextureRef());
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
}

void SketcherWorkspaceHost::EndFrame(double DeltaSeconds, bool DrawFloatingOverlays, bool HostedOverlayMode)
{
    Sketcher::EndSketcherHostedFrame(State, std::max(1.0e-4, DeltaSeconds), DrawFloatingOverlays, HostedOverlayMode);
    // ApplyShortcuts runs in EndSketcherHostedFrame. Recompose once afterward so the
    // CPU pick geometry and the next GPU frame agree immediately after hotkeys.
    const bool Single = State.SplitView.Layout == Sketcher::SketcherViewportLayout::Single;
    const auto& Rect = Single ? State.ViewportRect : State.SplitView.FullRect;
    const uint32_t Width = static_cast<uint32_t>(std::max(1.0f, Rect[2]));
    // RenderViewportTarget already populates State.Style.Gizmo when RasterReady is true;
    // only compose panes here in headless / non-raster mode to avoid duplicating work every frame.
    if (!RasterReady)
    {
        const uint32_t Height = static_cast<uint32_t>(std::max(1.0f, Rect[3]));
        const auto Panes = Sketcher::ComposeSketcherRasterPanes(State, Width, Height);
        State.Style.Gizmo = Panes.empty() ? GizmoGeometry{} : Panes.front().Style.Gizmo;
    }
    Sketcher::ConcludeSketcherFrame(State);
}

bool SketcherWorkspaceHost::OpenDocumentPath(const std::string& DocumentPath, std::string* OutDiagnostic)
{
    if (DocumentPath.empty() || !std::filesystem::exists(DocumentPath))
    {
        if (OutDiagnostic != nullptr) *OutDiagnostic = "Document path does not exist: " + DocumentPath;
        return false;
    }

    std::string Ext = std::filesystem::path(DocumentPath).extension().string();
    for (char& Ch : Ext) Ch = static_cast<char>(std::tolower(static_cast<unsigned char>(Ch)));

    if (Ext == ".solidarc" || Ext == ".sketch" || Ext == ".sketcher")
    {
        const Sketcher::SketcherDocumentFile File = Sketcher::LoadSketcherDocumentFile(DocumentPath);
        if (!File.Refusal.empty())
        {
            if (OutDiagnostic != nullptr) *OutDiagnostic = File.Refusal;
            return false;
        }
        State.Document.Title             = File.Title;
        State.Document.ImagePlanes       = File.ImagePlanes;
        State.Document.ReferenceSurfaces = File.ReferenceSurfaces;
        ++State.Document.ReferenceRevision;
        State.Document.PreviewPngBytes   = File.PreviewPngBytes;
        State.Document.Appearance        = File.Appearance;
        State.Document.Modular           = File.Modular;
        State.Document.DrawingSheet      = File.DrawingSheet;
        State.Document.Dimensions        = File.Dimensions;
        (void)Sketcher::ReplaceSketcherTree(State.Document, File.Tree, File.Captions, {});
        State.DocumentPath = DocumentPath;
        State.FocusedReference = State.Document.ReferenceSurfaces.empty() ? std::string{} : State.Document.ReferenceSurfaces.front().Name;
        Sketcher::RefreshSketcherScene(State, false);
        if (!State.Scene.Faces.empty())
        {
            Sketcher::ConfigureSketcherStartupViews(State);
        }
        else if (!State.Document.ReferenceSurfaces.empty())
        {
            std::array<double, 3> Low  {  1.0e30,  1.0e30,  1.0e30 };
            std::array<double, 3> High { -1.0e30, -1.0e30, -1.0e30 };
            bool AnyRef = false;
            for (const Sketcher::SketcherReferenceSurface& Surf : State.Document.ReferenceSurfaces)
            {
                if (!Surf.Geometry || Surf.Geometry->Corners.empty()) continue;
                for (int A = 0; A < 3; ++A) { Low[A] = std::min(Low[A], Surf.MinBound[A]); High[A] = std::max(High[A], Surf.MaxBound[A]); }
                AnyRef = true;
            }
            if (AnyRef) Frontier::FitOrbitCamera(State.Camera, Low, High);
            if (State.Document.Tree.Steps.empty()) State.SurfaceTraceEnabled = true;
        }
        if (RasterReady) RenderViewportTarget();
        return true;
    }

    const bool Dropped = Sketcher::IntakeSketcherDroppedFile(State, DocumentPath, OutDiagnostic);
    if (Dropped && RasterReady) RenderViewportTarget();
    return Dropped;
}

bool SketcherWorkspaceHost::IntakeExternalFileDrop(const std::string& FilePath, std::string* OutDiagnostic)
{
    return Sketcher::IntakeSketcherDroppedFile(State, FilePath, OutDiagnostic);
}

void SketcherWorkspaceHost::RenderViewportTarget()
{
    if (!RasterReady || Device == nullptr)
    {
        return;
    }

    try
    {
        using Clock = std::chrono::steady_clock;
        auto ElapsedMs = [](Clock::time_point Start) noexcept -> double
        {
            return std::chrono::duration<double, std::milli>(Clock::now() - Start).count();
        };

        const Clock::time_point UploadStart = Clock::now();
        const bool Single = State.SplitView.Layout == Sketcher::SketcherViewportLayout::Single;
        const auto& TargetRect = Single ? State.ViewportRect : State.SplitView.FullRect;
        const uint32_t TargetW = std::clamp(static_cast<uint32_t>(std::max(320.0f, TargetRect[2])), 320u, 1920u);
        const uint32_t TargetH = std::clamp(static_cast<uint32_t>(std::max(200.0f, TargetRect[3])), 200u, 1080u);
        bool TargetResized = false;
        if (TargetW != Rasterizer.Width() || TargetH != Rasterizer.Height())
        {
            Rasterizer.Resize(TargetW, TargetH);
            TargetResized = true;
            LastViewportRenderSignature = 0ull;
        }

        if (UploadedMatcapGen != State.Matcaps.Generation)
        {
            Rasterizer.UploadMatcaps(State.Matcaps.Library.Pictures);
            UploadedMatcapGen = State.Matcaps.Generation;
            LastViewportRenderSignature = 0ull;
        }

        const auto& Scene = Sketcher::DisplayedSketcherScene(State);
        if (Scene.Generation != Rasterizer.SceneGeneration())
        {
            Rasterizer.UploadScene(Scene);
            LastViewportRenderSignature = 0ull;
        }

        if (State.Document.ReferenceRevision != Rasterizer.ReferenceRevision())
        {
            Rasterizer.UploadReferenceSurfaces(State.Document.ReferenceSurfaces, State.Document.ReferenceRevision);
            LastViewportRenderSignature = 0ull;
        }
        else if (!State.Document.ReferenceSurfaces.empty())
        {
            Rasterizer.SyncReferenceDisplay(State.Document.ReferenceSurfaces);
        }

        // Decode each distinct image-plane source only when its path set changes,
        // then rebuild the lightweight draw quads from current document placement.
        std::string PictureKey;
        std::vector<std::string> PicturePaths;
        for (const Sketcher::SketcherImagePlane& Plane : State.Document.ImagePlanes)
        {
            if (std::find(PicturePaths.begin(), PicturePaths.end(), Plane.Path) == PicturePaths.end())
                PicturePaths.push_back(Plane.Path);
        }
        for (const std::string& Path : PicturePaths) PictureKey += Path + "\n";
        if (PictureKey != State.Pictures.Key)
        {
            std::vector<Sketcher::SketcherPicture> Pictures;
            State.Pictures = {};
            State.Pictures.Key = PictureKey;
            for (const std::string& Path : PicturePaths)
            {
                Pictures.push_back(Sketcher::DecodeSketcherPicture(Path));
                State.Pictures.Paths.push_back(Path);
                State.Pictures.Widths.push_back(Pictures.back().Width);
                State.Pictures.Heights.push_back(Pictures.back().Height);
                State.Pictures.Refusals.push_back(Pictures.back().Refusal);
            }
            Rasterizer.UploadPictures(Pictures);
            LastViewportRenderSignature = 0ull;
        }

        State.Style.ImagePlanes.clear();
        if (State.ImagePlanesEnabled)
        {
            for (const Sketcher::SketcherImagePlane& Plane : State.Document.ImagePlanes)
            {
                const auto Found = std::find(State.Pictures.Paths.begin(), State.Pictures.Paths.end(), Plane.Path);
                const size_t Index = static_cast<size_t>(Found - State.Pictures.Paths.begin());
                if (!Plane.VisibleCondition || Found == State.Pictures.Paths.end() || !State.Pictures.Refusals[Index].empty()) continue;
                const float Width  = static_cast<float>(State.Pictures.Widths[Index]);
                const float Height = static_cast<float>(State.Pictures.Heights[Index]);
                if (Width <= 0.0f || Height <= 0.0f) continue;
                const bool Whole = Plane.Crop[2] <= Plane.Crop[0] || Plane.Crop[3] <= Plane.Crop[1];
                Sketcher::SketcherImagePlaneQuad Draw;
                Draw.Picture = static_cast<uint32_t>(Index);
                Draw.Corner  = { Plane.Corner.X, Plane.Corner.Y, Plane.Corner.Z };
                Draw.Right   = { Plane.Right.X, Plane.Right.Y, Plane.Right.Z };
                Draw.Down    = { Plane.Down.X, Plane.Down.Y, Plane.Down.Z };
                if (!Whole) Draw.Crop = { Plane.Crop[0] / Width, Plane.Crop[1] / Height, Plane.Crop[2] / Width, Plane.Crop[3] / Height };
                if (Plane.FlipAcrossCondition) std::swap(Draw.Crop[0], Draw.Crop[2]);
                if (Plane.FlipDownCondition) std::swap(Draw.Crop[1], Draw.Crop[3]);
                Draw.Opacity = static_cast<float>(Plane.Opacity);
                Draw.Mode = Plane.PhotoCondition ? 1.0f : 0.0f;
                Draw.FrontOnlyCondition = Plane.FrontOnlyCondition;
                State.Style.ImagePlanes.push_back(Draw);
            }
        }
        const OrbitCameraBasis ActiveFrame = FrameOrbitCamera(State.Camera, 1.0, 1.0);
        State.Pictures.Drawn = static_cast<int>(std::count_if(State.Style.ImagePlanes.begin(), State.Style.ImagePlanes.end(),
            [&](const Sketcher::SketcherImagePlaneQuad& Draw) { return Sketcher::FacesSketcherImagePlane(Draw, ActiveFrame); }));
        State.Profile.UploadMs = ElapsedMs(UploadStart);

        const Clock::time_point StateStart = Clock::now();
        const auto States = Sketcher::DisplayedSketcherStates(State);
        Rasterizer.AssignStates(States.Faces, States.Edges);
        Rasterizer.AssignColourChannels(Sketcher::ComposeSketcherColourChannelBlocks(Sketcher::DisplayedSketcherAppearance(State)));
        State.Profile.StateUploadMs = ElapsedMs(StateStart);
        State.Style.EdgeStroke = State.Options.EdgeStroke;

        const auto Panes = Sketcher::ComposeSketcherRasterPanes(State, Rasterizer.Width(), Rasterizer.Height());
        State.Style.Gizmo = Panes.empty() ? GizmoGeometry{} : Panes.front().Style.Gizmo;

        int ProbeX = -1;
        int ProbeY = -1;
        if (State.ViewportHovered && ImGui::GetCurrentContext() != nullptr && TargetRect[2] > 1.0f && TargetRect[3] > 1.0f)
        {
            const ImVec2 Mouse = ImGui::GetIO().MousePos;
            const float U = (Mouse.x - TargetRect[0]) / TargetRect[2];
            const float V = (Mouse.y - TargetRect[1]) / TargetRect[3];
            if (U >= 0.0f && U < 1.0f && V >= 0.0f && V < 1.0f)
            {
                ProbeX = std::clamp(static_cast<int>(U * float(Rasterizer.Width())), 0, int(Rasterizer.Width()) - 1);
                ProbeY = std::clamp(static_cast<int>(V * float(Rasterizer.Height())), 0, int(Rasterizer.Height()) - 1);
            }
        }

        // Compute deterministic 64-bit FNV-1a dirty signature of everything that affects the rendered pixels.
        auto Mix64 = [](uint64_t H, uint64_t V) noexcept -> uint64_t
        {
            H ^= V;
            H *= Frontier::Constants::Fnv1a64Prime;
            return H;
        };
        auto MixBytes = [&](uint64_t H, const void* Ptr, size_t Count) noexcept -> uint64_t
        {
            const auto* Bytes = static_cast<const uint8_t*>(Ptr);
            for (size_t I = 0u; I < Count; ++I)
            {
                H ^= Bytes[I];
                H *= Frontier::Constants::Fnv1a64Prime;
            }
            return H;
        };
        uint64_t Signature = Frontier::Constants::Fnv1a64OffsetBasis;
        Signature = Mix64(Signature, TargetW);
        Signature = Mix64(Signature, TargetH);
        Signature = Mix64(Signature, Scene.Generation);
        Signature = Mix64(Signature, State.Document.ReferenceRevision);
        Signature = Mix64(Signature, UploadedMatcapGen);
        Signature = MixBytes(Signature, State.Style.Background, sizeof(State.Style.Background));
        Signature = Mix64(Signature, static_cast<uint64_t>(States.Faces.size()));
        if (!States.Faces.empty()) Signature = MixBytes(Signature, States.Faces.data(), States.Faces.size() * sizeof(uint32_t));
        Signature = Mix64(Signature, static_cast<uint64_t>(States.Edges.size()));
        if (!States.Edges.empty()) Signature = MixBytes(Signature, States.Edges.data(), States.Edges.size() * sizeof(uint32_t));
        for (const Sketcher::SketcherReferenceSurface& Surf : State.Document.ReferenceSurfaces)
        {
            Signature = Mix64(Signature, static_cast<uint64_t>(Surf.VisibleCondition ? 1u : 0u));
            Signature = Mix64(Signature, static_cast<uint64_t>(Surf.WireframeCondition ? 1u : 0u));
            Signature = MixBytes(Signature, &Surf.Opacity, sizeof(Surf.Opacity));
            Signature = Mix64(Signature, static_cast<uint64_t>(Surf.MatcapLayer));
            for (const Sketcher::SketcherReferencePart& Part : Surf.Parts)
            {
                Signature = Mix64(Signature, static_cast<uint64_t>(Part.VisibleCondition ? 1u : 0u));
                Signature = MixBytes(Signature, Part.SurfaceColour.data(), sizeof(Part.SurfaceColour));
            }
        }
        Signature = Mix64(Signature, static_cast<uint64_t>(Panes.size()));
        for (const Sketcher::SketcherRasterPane& Pane : Panes)
        {
            Signature = Mix64(Signature, static_cast<uint64_t>(Pane.OffsetX));
            Signature = Mix64(Signature, static_cast<uint64_t>(Pane.OffsetY));
            Signature = Mix64(Signature, static_cast<uint64_t>(Pane.Width));
            Signature = Mix64(Signature, static_cast<uint64_t>(Pane.Height));
            Signature = MixBytes(Signature, Pane.Frame.ClipFromWorld.data(), sizeof(Pane.Frame.ClipFromWorld));
            Signature = MixBytes(Signature, Pane.Frame.Eye.data(), sizeof(Pane.Frame.Eye));
            Signature = MixBytes(Signature, &Pane.Style.EdgeStroke, sizeof(Pane.Style.EdgeStroke));
            Signature = MixBytes(Signature, &Pane.Style.EdgeDepthMargin, sizeof(Pane.Style.EdgeDepthMargin));
            Signature = Mix64(Signature, static_cast<uint64_t>(Pane.Style.GridEnabled ? 1u : 0u));
            Signature = Mix64(Signature, static_cast<uint64_t>(Pane.Style.GridPlane));
            Signature = Mix64(Signature, static_cast<uint64_t>(Pane.Style.EdgesEnabled ? 1u : 0u));
            Signature = Mix64(Signature, static_cast<uint64_t>(Pane.Style.SurfacesEnabled ? 1u : 0u));
            Signature = MixBytes(Signature, &Pane.Style.ZebraStripes, sizeof(Pane.Style.ZebraStripes));
            Signature = Mix64(Signature, static_cast<uint64_t>(Pane.Style.XRayEnabled ? 1u : 0u));
            Signature = MixBytes(Signature, &Pane.Style.XRayOpacity, sizeof(Pane.Style.XRayOpacity));
            Signature = Mix64(Signature, static_cast<uint64_t>(Pane.Style.SectionEnabled ? 1u : 0u));
            Signature = MixBytes(Signature, Pane.Style.SectionPlane.data(), sizeof(Pane.Style.SectionPlane));
            Signature = Mix64(Signature, static_cast<uint64_t>(Pane.Style.ImagePlanes.size()));
            for (const Sketcher::SketcherImagePlaneQuad& Quad : Pane.Style.ImagePlanes)
            {
                Signature = MixBytes(Signature, &Quad, sizeof(Quad));
            }
            const auto& GizmoVerts = Pane.Style.Gizmo.Vertices;
            Signature = Mix64(Signature, static_cast<uint64_t>(GizmoVerts.size()));
            Signature = Mix64(Signature, static_cast<uint64_t>(Pane.Style.Gizmo.OpaqueCount));
            if (!GizmoVerts.empty())
            {
                const size_t Step = std::max<size_t>(1u, GizmoVerts.size() / 64u);
                for (size_t I = 0u; I < GizmoVerts.size(); I += Step)
                {
                    Signature = MixBytes(Signature, &GizmoVerts[I], sizeof(GizmoVertex));
                }
                Signature = MixBytes(Signature, &GizmoVerts.back(), sizeof(GizmoVertex));
            }
        }
        if (Signature == 0ull) Signature = 1ull;

        // Mirror Frontier Editor's zero-copy GPU viewport path: bind the offscreen VkImageView directly to ImGui
        // via RegisterOrUpdateExternalImage, eliminating 25+ MB/frame of VRAM->CPU readback & CPU->VRAM re-upload!
        if (ImGuiPresenter != nullptr && Rasterizer.ColourView() != VK_NULL_HANDLE)
        {
            DirectGpuTextureId = ImGuiPresenter->RegisterOrUpdateExternalImage(
                0x534F4C41524331ull,
                Rasterizer.TargetGeneration(),
                Rasterizer.ColourView());
        }
        else
        {
            DirectGpuTextureId = 0ull;
        }
        const bool DirectGpuMode = (DirectGpuTextureId != 0ull);

        const bool CacheValid =
            !TargetResized &&
            Signature == LastViewportRenderSignature &&
            (DirectGpuMode
                ? true
                : (ViewportTexture.GetTexID() != ImTextureID_Invalid && Rasterizer.ReadbackIdentity() != nullptr));
        if (CacheValid)
        {
            if (DirectGpuMode)
            {
                if (!State.ViewportHovered || ProbeX < 0 || ProbeY < 0 ||
                    static_cast<uint32_t>(ProbeX) >= Rasterizer.Width() ||
                    static_cast<uint32_t>(ProbeY) >= Rasterizer.Height())
                {
                    State.HoverIdentity = 0u;
                    LastProbeX = -1;
                    LastProbeY = -1;
                    State.Profile.GpuRecordMs    = 0.0;
                    State.Profile.GpuWaitMs      = 0.0;
                    State.Profile.ReadbackCopyMs = 0.0;
                }
                else if (ProbeX != LastProbeX || ProbeY != LastProbeY)
                {
                    // Static scene + moved cursor: issue a 4-byte identity pixel copy only (zero render pass!).
                    const Clock::time_point ProbeRecStart = Clock::now();
                    VkCommandBuffer ProbeCmd = Device->BeginSingleTimeCommands();
                    if (ProbeCmd != VK_NULL_HANDLE)
                    {
                        Rasterizer.RecordIdentityProbe(ProbeCmd, ProbeX, ProbeY);
                        const uint64_t ProbeTick = Device->DispatchCommandBufferAsync(ProbeCmd);
                        Rasterizer.NotifySubmittedTick(ProbeTick);
                        State.Profile.GpuRecordMs = ElapsedMs(ProbeRecStart);
                        const Clock::time_point ProbeWaitStart = Clock::now();
                        const bool ProbeDone = Device->AwaitTimelineTick(ProbeTick);
                        State.Profile.GpuWaitMs = ElapsedMs(ProbeWaitStart);
                        if (ProbeDone)
                        {
                            State.HoverIdentity = Rasterizer.ProbedIdentity();
                            LastProbeX = ProbeX;
                            LastProbeY = ProbeY;
                        }
                        Device->FreeCommandBuffer(ProbeCmd);
                    }
                    State.Profile.ReadbackCopyMs = 0.0;
                }
                else
                {
                    State.Profile.GpuRecordMs    = 0.0;
                    State.Profile.GpuWaitMs      = 0.0;
                    State.Profile.ReadbackCopyMs = 0.0;
                }
            }
            else
            {
                // Headless/CPU fallback fast path: probe hover identity directly from cached CPU readback buffer in ~5 ns.
                if (State.ViewportHovered && ProbeX >= 0 && ProbeY >= 0 &&
                    static_cast<uint32_t>(ProbeX) < Rasterizer.Width() &&
                    static_cast<uint32_t>(ProbeY) < Rasterizer.Height())
                {
                    const size_t PixelIndex = static_cast<size_t>(ProbeY) * static_cast<size_t>(Rasterizer.Width()) + static_cast<size_t>(ProbeX);
                    State.HoverIdentity = Rasterizer.ReadbackIdentity()[PixelIndex];
                }
                else
                {
                    State.HoverIdentity = 0u;
                }
                State.Profile.GpuRecordMs    = 0.0;
                State.Profile.GpuWaitMs      = 0.0;
                State.Profile.ReadbackCopyMs = 0.0;
            }
            State.Profile.LastFrameCached = true;
            ++State.Profile.ViewportCacheHits;
            return;
        }

        const Clock::time_point RecordStart = Clock::now();
        VkCommandBuffer Cmd = Device->BeginSingleTimeCommands();
        if (Cmd == VK_NULL_HANDLE) return;
        // Direct GPU mode skips the 16.6 MB full-target readback completely (copies only the 4-byte cursor probe!).
        Rasterizer.RecordPanes(Cmd, Panes, State.Style.Background, !DirectGpuMode, ProbeX, ProbeY);

        // DispatchCommandBufferAsync ends Cmd internally; do not call vkEndCommandBuffer twice.
        const uint64_t Tick = Device->DispatchCommandBufferAsync(Cmd);
        Rasterizer.NotifySubmittedTick(Tick);
        State.Profile.GpuRecordMs = ElapsedMs(RecordStart);

        const Clock::time_point WaitStart = Clock::now();
        const bool Completed = Device->AwaitTimelineTick(Tick);
        State.Profile.GpuWaitMs = ElapsedMs(WaitStart);

        const Clock::time_point CopyStart = Clock::now();
        if (Completed)
        {
            State.HoverIdentity = State.ViewportHovered ? Rasterizer.ProbedIdentity() : 0u;
            LastProbeX = State.ViewportHovered ? ProbeX : -1;
            LastProbeY = State.ViewportHovered ? ProbeY : -1;
            if (!DirectGpuMode)
            {
                UploadViewportPixels(Rasterizer.ReadbackColour(), Rasterizer.Width(), Rasterizer.Height());
            }
            LastViewportRenderSignature = Signature;
        }
        State.Profile.ReadbackCopyMs = ElapsedMs(CopyStart);
        State.Profile.LastFrameCached = false;
        ++State.Profile.ViewportDraws;
        Device->FreeCommandBuffer(Cmd);
    }
    catch (const std::exception& Failure)
    {
        std::fprintf(stderr, "[SketcherWorkspaceHost] RenderViewportTarget error: %s\n", Failure.what());
        RasterReady = false;
    }
}

void SketcherWorkspaceHost::UploadViewportPixels(const uint32_t* Pixels, uint32_t Width, uint32_t Height)
{
    if (Pixels == nullptr || Width == 0u || Height == 0u)
    {
        return;
    }

    const bool NeedsCreate =
        ViewportTexture.Width != static_cast<int>(Width) ||
        ViewportTexture.Height != static_cast<int>(Height) ||
        ViewportTexture.Pixels == nullptr;

    if (NeedsCreate)
    {
        ViewportTexture.DestroyPixels();
        ViewportTexture.SetStatus(ImTextureStatus_Destroyed);
        ViewportTexture.Create(ImTextureFormat_RGBA32, static_cast<int>(Width), static_cast<int>(Height));
    }

    if (ViewportTexture.Pixels != nullptr)
    {
        std::memcpy(ViewportTexture.GetPixels(), Pixels, static_cast<size_t>(Width) * Height * 4u);
        if (!NeedsCreate)
        {
            ViewportTexture.UpdateRect = { 0u, 0u, static_cast<unsigned short>(Width), static_cast<unsigned short>(Height) };
        }
        ViewportTexture.SetStatus(NeedsCreate ? ImTextureStatus_WantCreate : ImTextureStatus_WantUpdates);
    }
}

} // namespace Frontier::Workspaces
