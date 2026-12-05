/*============================================================================================================================================
                                                           CONTENTBROWSERPANEL.CPP
============================================================================================================================================*/
// 🧩 Implementation of ContentBrowser drawer, pre-baked ThumbnailSheet rendering, SSD/HDD streaming, workspace masks & ThemeRepository styling

#include "Engine/Components/ContentBrowser/ContentBrowserPanel.h"
#include "Engine/ColourSpace/ColourRampSampler.h"
#include "Engine/ColourSpace/TransferFunction.h"
#include "Engine/Codecs/ColourCodec.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Components/VectorIcons/VectorIconRepository.h"
#include "Engine/Input/InputExtension.h"
#include "Engine/Constants/EngineConstants.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace Frontier
{

namespace
{

[[nodiscard]] float TargetRatioForExtent(ContentShelfExtent Extent, bool ColourMatCapLocked) noexcept
{
    switch (Extent)
    {
        case ContentShelfExtent::Closed:     return 0.0f;
        case ContentShelfExtent::SplitHalf:  return ColourMatCapLocked ? 0.38f : 0.48f;
        case ContentShelfExtent::FullHeight: return 0.94f;
    }
    return 0.0f;
}

[[nodiscard]] ColorRgba BlendRgba(ColorQuad Left, ColorQuad Right, float Ratio, float AlphaScale = 1.0f) noexcept
{
    ColorQuad Mixed = ColorQuad::Blend(Left, Right, std::clamp(Ratio, 0.0f, 1.0f));
    Mixed.Alpha     = std::clamp(Mixed.Alpha * AlphaScale, 0.0f, 1.0f);
    return Mixed.ToRgba8();
}

void ConstructSmoothColourRampStrip(
    PixelSpace&                               Canvas,
    Rectangle2D                               StripRect,
    const ColourSpace::ColourRampPresetEntry& Preset,
    float                                     CornerRadius) noexcept
{
    if (StripRect.Width <= 1.0f || StripRect.Height <= 1.0f)
    {
        return;
    }

    ImDrawList* DrawList = Canvas.QueryCanvasBuffer();
    if (DrawList == nullptr)
    {
        return;
    }

    Canvas.PushClip(StripRect);
    const Rectangle2D Phys = Canvas.ToPhysical(StripRect);
    constexpr uint32_t Segments = 48u;
    const float SegWidth = Phys.Width / static_cast<float>(Segments);

    const auto ToImCol = [](ColourSpace::SrgbRgba8 Srgb) noexcept -> ImU32 {
        return IM_COL32(Srgb.Red, Srgb.Green, Srgb.Blue, Srgb.Alpha);
    };

    for (uint32_t I = 0u; I < Segments; ++I)
    {
        const float T0 = static_cast<float>(I) / static_cast<float>(Segments);
        const float T1 = static_cast<float>(I + 1u) / static_cast<float>(Segments);
        const auto  C0 = ColourSpace::ConvertLinearToSrgb8(
            ColourSpace::SampleColourStopsAt(Preset.Stops, T0, Preset.DefaultRange),
            ColourSpace::TransferCurveCategory::PureGamma22);
        const auto  C1 = ColourSpace::ConvertLinearToSrgb8(
            ColourSpace::SampleColourStopsAt(Preset.Stops, T1, Preset.DefaultRange),
            ColourSpace::TransferCurveCategory::PureGamma22);
        const ImU32 LeftCol  = ToImCol(C0);
        const ImU32 RightCol = ToImCol(C1);
        const float X0 = Phys.X + static_cast<float>(I) * SegWidth;
        const float X1 = (I + 1u == Segments) ? (Phys.X + Phys.Width) : (X0 + SegWidth + 0.5f);
        DrawList->AddRectFilledMultiColor(
            ImVec2(X0, Phys.Y),
            ImVec2(X1, Phys.Y + Phys.Height),
            LeftCol,
            RightCol,
            RightCol,
            LeftCol);
    }

    Canvas.PopClip();
    if (CornerRadius > 0.0f)
    {
        Canvas.StrokeRectangle(StripRect, { 255u, 255u, 255u, 44u }, CornerRadius, 1.0f);
    }
}

[[nodiscard]] std::pair<std::string, std::string> SplitUppercaseTileHeading(std::string_view Name)
{
    std::string Upper;
    Upper.reserve(Name.size());
    for (const char Ch : Name)
    {
        Upper.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(Ch))));
    }
    const std::size_t SpacePos = Upper.find(' ');
    if (SpacePos == std::string::npos)
    {
        return { Upper, {} };
    }
    return { Upper.substr(0u, SpacePos), Upper.substr(SpacePos + 1u) };
}

void PopulateEditBufferFromString(TextEditBuffer& Destination, std::string_view SourceText) noexcept
{
    const bool PriorActive    = Destination.Active;
    Destination.Length        = 0u;
    const std::size_t MaxCopy = std::min<std::size_t>(SourceText.size(), TextEditBuffer::Capacity - 1u);
    for (std::size_t Idx = 0u; Idx < MaxCopy; ++Idx)
    {
        Destination.Text[Idx]    = SourceText[Idx];
        Destination.Restore[Idx] = SourceText[Idx];
    }
    Destination.Text[MaxCopy]    = '\0';
    Destination.Restore[MaxCopy] = '\0';
    Destination.Length           = static_cast<uint32_t>(MaxCopy);
    Destination.Caret            = Destination.Length;
    Destination.SelectionAnchor  = Destination.Caret;
    Destination.Active           = PriorActive;
}

bool ConstructCapsuleControl(
    PixelSpace&                       Canvas,
    Rectangle2D                       Bounds,
    const char*                       Label,
    bool                              Selected,
    const ContentBrowserPointerInput& Input,
    const ControlColorSet&            AppearanceColors,
    float                             FontSize      = 10.0f,
    bool                              AccentPrimary = false,
    ControlIcon                       LeadingIcon   = ControlIcon::Count)
{
    const Point2D Cursor{ Input.CursorX, Input.CursorY };
    const bool    Hovered = Bounds.Contains(Cursor);

    ColorRgba Fill   = AppearanceColors.Inset.ToRgba8();
    ColorRgba Border = AppearanceColors.Stroke.ToRgba8();
    ColorRgba Ink    = AppearanceColors.TextDim.ToRgba8();
    ColorRgba IconInk = Ink;

    if (AccentPrimary)
    {
        if (!AppearanceColors.LightSurface)
        {
            Fill    = Hovered ? ColorRgba{ 250u, 250u, 250u, 255u } : ColorRgba{ 237u, 237u, 237u, 255u };
            Border  = Fill;
            Ink     = ColorRgba{ 20u, 20u, 20u, 255u };
            IconInk = Ink;
        }
        else
        {
            Fill    = Hovered
                          ? BlendRgba(AppearanceColors.Accent, AppearanceColors.Primary, 0.16f)
                          : AppearanceColors.Accent.ToRgba8();
            Border  = Fill;
            Ink     = AppearanceColors.AccentInk.ToRgba8();
            IconInk = Ink;
        }
    }
    else if (Selected)
    {
        if (!AppearanceColors.LightSurface)
        {
            Fill    = ColorRgba{ 46u, 43u, 38u, 255u };
            Border  = ColorRgba{ 148u, 128u, 98u, 255u };
            Ink     = AppearanceColors.Text.ToRgba8();
            IconInk = ColorRgba{ 238u, 186u, 114u, 255u };
        }
        else
        {
            Fill    = BlendRgba(AppearanceColors.Selected, AppearanceColors.Accent, 0.16f);
            Border  = BlendRgba(AppearanceColors.StrokeStrong, AppearanceColors.Accent, 0.68f);
            Ink     = AppearanceColors.Text.ToRgba8();
            IconInk = BlendRgba(AppearanceColors.Accent, AppearanceColors.Text, 0.28f);
        }
    }
    else if (Hovered)
    {
        Fill    = AppearanceColors.Raised.ToRgba8();
        Border  = AppearanceColors.StrokeStrong.ToRgba8();
        Ink     = AppearanceColors.Text.ToRgba8();
        IconInk = Ink;
    }

    const float Radius = std::min(14.0f, Bounds.Height * 0.5f);
    Canvas.FillRectangle(Bounds, Fill, Radius);
    Canvas.StrokeRectangle(Bounds, Border, Radius, 1.0f);

    const bool LabelNonEmpty = (Label != nullptr && Label[0] != '\0');
    if (LeadingIcon != ControlIcon::Count && !LabelNonEmpty)
    {
        const float IconSize = std::min(14.0f, Bounds.Height - 10.0f);
        VectorIconRepository::ConstructControl(
            Canvas,
            LeadingIcon,
            VectorIconPlacement{
                Bounds.Center().X - IconSize * 0.5f,
                Bounds.Center().Y - IconSize * 0.5f,
                IconSize,
                IconInk,
                1.95f,
            });
    }
    else if (LeadingIcon != ControlIcon::Count && LabelNonEmpty)
    {
        const float IconSize  = 13.0f;
        const float TextWidth = Canvas.MeasureTextWidth(FontSize, Label);
        const float TotalW    = IconSize + 6.0f + TextWidth;
        const float StartX    = Bounds.X + std::max(8.0f, (Bounds.Width - TotalW) * 0.5f);

        VectorIconRepository::ConstructControl(
            Canvas,
            LeadingIcon,
            VectorIconPlacement{
                StartX,
                Bounds.Center().Y - IconSize * 0.5f,
                IconSize,
                IconInk,
                1.90f,
            });
        Canvas.Text(
            { StartX + IconSize + 6.0f, Bounds.Y + (Bounds.Height - FontSize) * 0.5f - 0.5f },
            FontSize,
            Ink,
            Label);
    }
    else if (LabelNonEmpty)
    {
        Canvas.TextCentered(Bounds, FontSize, Ink, Label);
    }

    return Hovered && Input.Pressed;
}

void ConstructSegmentedTrack(
    PixelSpace&            Canvas,
    Rectangle2D            TrackBounds,
    const ControlColorSet& AppearanceColors) noexcept
{
    const ColorRgba TrackFill = AppearanceColors.LightSurface
                                    ? BlendRgba(AppearanceColors.Inset, AppearanceColors.StrokeStrong, 0.48f)
                                    : BlendRgba(AppearanceColors.Field, AppearanceColors.TabBackground, 0.55f);
    const ColorRgba TrackBorder = AppearanceColors.Stroke.ToRgba8();
    const float     Radius      = TrackBounds.Height * 0.5f;
    Canvas.FillRectangle(TrackBounds, TrackFill, Radius);
    Canvas.StrokeRectangle(TrackBounds, TrackBorder, Radius, 1.0f);
}

bool ConstructSegmentedOption(
    PixelSpace&                       Canvas,
    Rectangle2D                       Bounds,
    const char*                       Label,
    bool                              Selected,
    const ContentBrowserPointerInput& Input,
    const ControlColorSet&            AppearanceColors,
    float                             FontSize    = 9.5f,
    ControlIcon                       LeadingIcon = ControlIcon::Count)
{
    const Point2D Cursor{ Input.CursorX, Input.CursorY };
    const bool    Hovered = Bounds.Contains(Cursor);
    const float   Radius  = Bounds.Height * 0.5f;

    ColorRgba Ink     = AppearanceColors.TextDim.ToRgba8();
    ColorRgba IconInk = Ink;

    if (Selected)
    {
        const ColorRgba ActiveFill   = !AppearanceColors.LightSurface
                                           ? ColorRgba{ 48u, 48u, 52u, 255u }
                                           : BlendRgba(AppearanceColors.Selected, AppearanceColors.Accent, 0.22f);
        const ColorRgba ActiveBorder = !AppearanceColors.LightSurface
                                           ? ColorRgba{ 84u, 84u, 90u, 255u }
                                           : BlendRgba(AppearanceColors.StrokeStrong, AppearanceColors.Accent, 0.45f);
        Canvas.FillRectangle(Bounds, ActiveFill, Radius);
        Canvas.StrokeRectangle(Bounds, ActiveBorder, Radius, 1.0f);
        Ink     = AppearanceColors.Text.ToRgba8();
        IconInk = !AppearanceColors.LightSurface
                      ? ColorRgba{ 238u, 186u, 114u, 255u }
                      : BlendRgba(AppearanceColors.Accent, AppearanceColors.Text, 0.28f);
    }
    else if (Hovered)
    {
        Canvas.FillRectangle(Bounds, AppearanceColors.Raised.Faded(0.65f).ToRgba8(), Radius);
        Ink     = AppearanceColors.Text.ToRgba8();
        IconInk = Ink;
    }

    const bool LabelNonEmpty = (Label != nullptr && Label[0] != '\0');
    if (LeadingIcon != ControlIcon::Count && LabelNonEmpty)
    {
        const float IconSize  = 12.5f;
        const float TextWidth = Canvas.MeasureTextWidth(FontSize, Label);
        const float TotalW    = IconSize + 6.0f + TextWidth;
        const float StartX    = Bounds.X + std::max(8.0f, (Bounds.Width - TotalW) * 0.5f);

        VectorIconRepository::ConstructControl(
            Canvas,
            LeadingIcon,
            VectorIconPlacement{
                StartX,
                Bounds.Center().Y - IconSize * 0.5f,
                IconSize,
                IconInk,
                1.90f,
            });
        Canvas.Text(
            { StartX + IconSize + 6.0f, Bounds.Y + (Bounds.Height - FontSize) * 0.5f - 0.5f },
            FontSize,
            Ink,
            Label);
    }
    else if (LabelNonEmpty)
    {
        Canvas.TextCentered(Bounds, FontSize, Ink, Label);
    }

    return Hovered && Input.Pressed;
}

constexpr std::array<ContentCategory, 14> OrderedRailCategories = {{
    ContentCategory::All,
    ContentCategory::Materials,
    ContentCategory::Colours,
    ContentCategory::Geometry,
    ContentCategory::UVLayouts,
    ContentCategory::Textures,
    ContentCategory::Images,
    ContentCategory::Vectors,
    ContentCategory::Fonts,
    ContentCategory::Simulations,
    ContentCategory::Volumetrics,
    ContentCategory::Photometry,
    ContentCategory::Audio,
    ContentCategory::Shaders,
}};

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                           CONTENTBROWSERPANEL IMPLEMENTATION
//------------------------------------------------------------------------------------------------------------------------

ContentBrowserPanel::ContentBrowserPanel()
    : ShelfAxis(ShelfSpring.RegisterAxis(0.0, 240.0, 26.0))
{
    (void)StreamChannelThread.Initialize({}, Threading::StorageHardwareTier::AutoDetect, nullptr);
}

ContentBrowserPanel::~ContentBrowserPanel() noexcept
{
    WorkspaceAppearance::ReleasePanePointerOwnership(this);
    StreamChannelThread.Finalize();
}

void ContentBrowserPanel::ConfigureShelfExtent(ContentShelfExtent RequestedExtent, bool Immediate) noexcept
{
    TargetExtent              = RequestedExtent;
    ShelfDragContact          = false;
    ShelfDragFromNotch        = false;
    ShelfDragExceededDeadzone = false;
    const double Ratio = static_cast<double>(TargetRatioForExtent(RequestedExtent, ColourMatCapLocked));
    if (Immediate)
    {
        ShelfSpring.Axis(ShelfAxis).ConfigurePosition(Ratio);
    }
    else
    {
        ShelfSpring.Axis(ShelfAxis).Depart(Ratio);
    }
}

bool ContentBrowserPanel::QueryCategoryAllowedInMode(ContentCategory Candidate) const noexcept
{
    if (ColourMatCapLocked)
    {
        return Candidate == ContentCategory::Colours || Candidate == ContentCategory::Materials;
    }
    return ThumbnailSheetRepository::QueryCategoryPermitted(ActiveWorkspace, Candidate);
}

void ContentBrowserPanel::ConfigureColourMatCapLock(bool Locked) noexcept
{
    ColourMatCapLocked = Locked;
    RepositoryScrollY     = 0.0f;
    if (ColourMatCapLocked)
    {
        if (Category != ContentCategory::Colours && Category != ContentCategory::Materials)
        {
            Category = ContentCategory::Colours;
        }
        const auto MatEntries = ThumbnailRepository.QueryFilteredEntries(
            ActiveWorkspace,
            ContentCategory::Materials,
            OriginScope,
            SearchBuffer,
            true);
        if (!MatEntries.empty() &&
            std::find(MatEntries.begin(), MatEntries.end(), SelectedContentIndex) == MatEntries.end())
        {
            SelectedContentIndex = MatEntries.front();
        }
    }
    if (TargetExtent != ContentShelfExtent::Closed)
    {
        const double UpdatedRatio = static_cast<double>(TargetRatioForExtent(TargetExtent, ColourMatCapLocked));
        if (std::abs(ShelfSpring.Axis(ShelfAxis).Target - UpdatedRatio) > 1.0e-4)
        {
            ShelfSpring.Axis(ShelfAxis).Depart(UpdatedRatio);
        }
    }
}

void ContentBrowserPanel::ConfigureWorkspaceDomain(WorkspaceCategory Workspace) noexcept
{
    ActiveWorkspace   = Workspace;
    RepositoryScrollY = 0.0f;

    // 🔴 Snap active category if newly entered workspace blocks previous selection
    if (!QueryCategoryAllowedInMode(Category))
    {
        Category = ColourMatCapLocked ? ContentCategory::Colours : ContentCategory::All;
    }

    const auto ValidEntries = ThumbnailRepository.QueryFilteredEntries(
        ActiveWorkspace,
        ColourMatCapLocked ? ContentCategory::Materials : ContentCategory::All,
        OriginScope,
        SearchBuffer,
        ColourMatCapLocked);
    if (!ValidEntries.empty() && std::find(ValidEntries.begin(), ValidEntries.end(), SelectedContentIndex) == ValidEntries.end())
    {
        SelectedContentIndex = ValidEntries.front();
    }
}

bool ContentBrowserPanel::ActivateCategory(ContentCategory NextCategory) noexcept
{
    if (!QueryCategoryAllowedInMode(NextCategory))
    {
        StatusMessage = ColourMatCapLocked
                            ? (std::string("UV Palette Drawer exposes Colours & MatCap Materials only (blocked: ") +
                               ThumbnailSheetRepository::QueryCategoryTitle(NextCategory) + ")")
                            : (std::string("Blocked in ") + ThumbnailSheetRepository::QueryWorkspaceTitle(ActiveWorkspace) +
                               " workspace: " + ThumbnailSheetRepository::QueryCategoryTitle(NextCategory));
        return false;
    }
    Category          = NextCategory;
    RepositoryScrollY = 0.0f;
    const auto ValidEntries = ThumbnailRepository.QueryFilteredEntries(
        ActiveWorkspace,
        Category,
        OriginScope,
        SearchBuffer,
        ColourMatCapLocked);
    if (!ValidEntries.empty())
    {
        SelectedContentIndex = ValidEntries.front();
    }
    return true;
}

void ContentBrowserPanel::ConfigureOriginFilter(ContentOriginFilter NextOrigin) noexcept
{
    OriginScope       = NextOrigin;
    RepositoryScrollY = 0.0f;
}

void ContentBrowserPanel::ConfigureStandardLayout(StandardRepositoryLayout NextLayout) noexcept
{
    StandardLayout = NextLayout;
}

void ContentBrowserPanel::ConfigureColourLayout(ColourRepositoryLayout NextLayout) noexcept
{
    ColourLayout      = NextLayout;
    RepositoryScrollY = 0.0f;
}

void ContentBrowserPanel::ConfigureColourFilter(ColourFilterGroup NextFilter) noexcept
{
    ColourFilter      = NextFilter;
    RepositoryScrollY = 0.0f;
    const auto Filtered = CodexLibrary.QueryFilteredIndices(ColourFilter, ColourSort, SearchBuffer);
    if (!Filtered.empty() && std::find(Filtered.begin(), Filtered.end(), SelectedColourIndex) == Filtered.end())
    {
        SelectedColourIndex = Filtered.front();
    }
}

void ContentBrowserPanel::ConfigureColourSort(ColourSortOrder NextOrder) noexcept
{
    ColourSort = NextOrder;
}

void ContentBrowserPanel::ConfigureColourCollectionScope(ColourCollectionScope Scope) noexcept
{
    ColourScope       = Scope;
    RepositoryScrollY = 0.0f;
}

void ContentBrowserPanel::ConfigureSearchQuery(std::string_view SearchText)
{
    SearchBuffer      = std::string(SearchText);
    RepositoryScrollY = 0.0f;
    PopulateEditBufferFromString(SearchEditor, SearchBuffer);
}

void ContentBrowserPanel::ConfigureStorageHardwareTier(
    Threading::StorageHardwareTier RequestedTier,
    const std::filesystem::path&   MountTarget) noexcept
{
    StreamChannelThread.ConfigureHardwareTierOverride(RequestedTier, MountTarget);
}

void ContentBrowserPanel::ConfigureImportDestination(const ImportIntakeConfiguration& Policy)
{
    ThumbnailRepository.ConfigureImportPolicy(Policy);
}

bool ContentBrowserPanel::SelectColourByName(std::string_view AliasName) noexcept
{
    const std::size_t Found = CodexLibrary.FindEntryByName(AliasName);
    if (Found >= CodexLibrary.QueryEntries().size())
    {
        return false;
    }
    SelectedColourIndex = Found;
    return true;
}

ImportIntakeResult ContentBrowserPanel::IntakeExternalAssetDrop(const std::filesystem::path& DroppedSourceFile)
{
    ImportIntakeResult Result = ThumbnailRepository.IntakeExternalAssetDrop(DroppedSourceFile, ActiveWorkspace);
    StatusMessage             = Result.DiagnosticMessage;
    if (!Result.Accepted)
    {
        return Result;
    }

    if (Result.DetectedCategory == ContentCategory::Colours)
    {
        std::string Diagnostic{};
        std::size_t AddedColourIdx = 0u;
        if (Codecs::ColourDecoder::MatchesRampExtension(DroppedSourceFile))
        {
            if (CodexLibrary.LoadSingleRampFile(DroppedSourceFile, Diagnostic, &AddedColourIdx))
            {
                SelectedRampIndex = AddedColourIdx;
                ColourScope       = ColourCollectionScope::Ramps;
            }
        }
        else if (ColourSwatchBrowserView::MatchesSwatchSuffix(DroppedSourceFile))
        {
            if (CodexLibrary.LoadSingleSwatchFile(DroppedSourceFile, Diagnostic, &AddedColourIdx))
            {
                SelectedColourIndex = AddedColourIdx;
            }
        }
        else
        {
            (void)CodexLibrary.LoadFromTomlFile(DroppedSourceFile, Diagnostic, true);
        }
    }

    OriginScope          = ContentOriginFilter::Imported;
    Category             = Result.DetectedCategory;
    SelectedContentIndex = Result.RepositoryIndex;
    return Result;
}

void ContentBrowserPanel::ClearColourSlots() noexcept
{
    RegisteredSlots.clear();
}

void ContentBrowserPanel::RegisterColourSlot(const ColourSlotRegistration& Registration)
{
    for (ColourSlotRegistration& Existing : RegisteredSlots)
    {
        if (Existing.SlotIdentifier == Registration.SlotIdentifier)
        {
            Existing = Registration;
            return;
        }
    }
    RegisteredSlots.push_back(Registration);
    if (FocusedSlotId.empty())
    {
        FocusedSlotId = Registration.SlotIdentifier;
    }
}

void ContentBrowserPanel::FocusColourSlot(std::string_view SlotIdentifier) noexcept
{
    FocusedSlotId = std::string(SlotIdentifier);
}

void ContentBrowserPanel::UpdateColourSlotBounds(std::string_view SlotIdentifier, Rectangle2D UpdatedScreenBounds) noexcept
{
    for (ColourSlotRegistration& Existing : RegisteredSlots)
    {
        if (Existing.SlotIdentifier == SlotIdentifier)
        {
            Existing.ScreenBounds = UpdatedScreenBounds;
            return;
        }
    }
}

void ContentBrowserPanel::ClearColourRampSlots() noexcept
{
    RegisteredRampSlots.clear();
}

void ContentBrowserPanel::RegisterColourRampSlot(const ColourRampSlotRegistration& Registration)
{
    for (ColourRampSlotRegistration& Existing : RegisteredRampSlots)
    {
        if (Existing.SlotIdentifier == Registration.SlotIdentifier)
        {
            Existing = Registration;
            return;
        }
    }
    RegisteredRampSlots.push_back(Registration);
    if (FocusedRampSlotId.empty())
    {
        FocusedRampSlotId = Registration.SlotIdentifier;
    }
}

void ContentBrowserPanel::UpdateColourRampSlotBounds(std::string_view SlotIdentifier, Rectangle2D UpdatedScreenBounds) noexcept
{
    for (ColourRampSlotRegistration& Existing : RegisteredRampSlots)
    {
        if (Existing.SlotIdentifier == SlotIdentifier)
        {
            Existing.ScreenBounds = UpdatedScreenBounds;
            return;
        }
    }
}

void ContentBrowserPanel::FocusColourRampSlot(std::string_view SlotIdentifier) noexcept
{
    FocusedRampSlotId = std::string(SlotIdentifier);
}

void ContentBrowserPanel::ClearMatCapSlots() noexcept
{
    RegisteredMatCapSlots.clear();
}

void ContentBrowserPanel::RegisterMatCapSlot(const MatCapSlotRegistration& Registration)
{
    for (MatCapSlotRegistration& Existing : RegisteredMatCapSlots)
    {
        if (Existing.SlotIdentifier == Registration.SlotIdentifier)
        {
            Existing = Registration;
            return;
        }
    }
    RegisteredMatCapSlots.push_back(Registration);
}

void ContentBrowserPanel::ClearContentDropZones() noexcept
{
    RegisteredDropZones.clear();
}

void ContentBrowserPanel::RegisterContentDropZone(const ContentDropZoneRegistration& Registration)
{
    for (ContentDropZoneRegistration& Existing : RegisteredDropZones)
    {
        if (Existing.SlotIdentifier == Registration.SlotIdentifier)
        {
            Existing = Registration;
            return;
        }
    }
    RegisteredDropZones.push_back(Registration);
}

void ContentBrowserPanel::UpdateContentDropZoneBounds(std::string_view SlotIdentifier, Rectangle2D UpdatedScreenBounds) noexcept
{
    for (ContentDropZoneRegistration& Existing : RegisteredDropZones)
    {
        if (Existing.SlotIdentifier == SlotIdentifier)
        {
            Existing.ScreenBounds = UpdatedScreenBounds;
            return;
        }
    }
}

void ContentBrowserPanel::AttachOutlinerFallback(OutlinerPanel* TargetOutliner) noexcept
{
    FallbackOutliner = TargetOutliner;
}

void ContentBrowserPanel::AssignContentActivationCallback(std::function<void(const ContentRepositoryEntry&)> Callback)
{
    ContentActivationCallback = std::move(Callback);
}

bool ContentBrowserPanel::ActivateContentEntryAt(std::size_t EntryIndex)
{
    const ContentRepositoryEntry* Entry = ThumbnailRepository.QueryEntryAt(EntryIndex);
    if (Entry == nullptr)
    {
        return false;
    }
    SelectedContentIndex = EntryIndex;
    StatusMessage        = "Opened " + Entry->DisplayTitle + " (" + Entry->ContainerFormat + ")";
    if (ContentActivationCallback)
    {
        ContentActivationCallback(*Entry);
    }
    return true;
}

void ContentBrowserPanel::AttachThemeRepository(const ThemeRepository* SourceTheme) noexcept
{
    AttachedTheme = SourceTheme;
}

ControlColorSet ContentBrowserPanel::ResolveActiveColorSet() const noexcept
{
    if (AttachedTheme != nullptr)
    {
        return ControlAppearance::ConstructColorSet(*AttachedTheme);
    }
    return ControlAppearance::Colors();
}

float ContentBrowserPanel::ResolveCornerRadius() const noexcept
{
    if (AttachedTheme != nullptr)
    {
        return std::clamp(AttachedTheme->QueryCornerRadius(), 6.0f, 22.0f);
    }
    return 15.0f;
}

bool ContentBrowserPanel::ApplySelectedColourToActiveSlot()
{
    return ApplyColourIndexToSlot(SelectedColourIndex, FocusedSlotId);
}

bool ContentBrowserPanel::ApplySelectedRampToActiveSlot()
{
    return ApplyRampPresetToSlot(SelectedRampIndex, FocusedRampSlotId);
}

bool ContentBrowserPanel::ApplyRampPresetToSlot(
    std::size_t      RampIndex,
    std::string_view TargetSlotIdentifier,
    Point2D          DropLogicalPos)
{
    const ColourSpace::ColourRampPresetEntry* Preset = CodexLibrary.QueryRampPresetAt(RampIndex);
    if (Preset == nullptr)
    {
        return false;
    }

    ColourRampSlotRegistration* ChosenSlot = nullptr;
    if (!TargetSlotIdentifier.empty())
    {
        for (ColourRampSlotRegistration& Slot : RegisteredRampSlots)
        {
            if (Slot.SlotIdentifier == TargetSlotIdentifier)
            {
                ChosenSlot = &Slot;
                break;
            }
        }
    }
    if (ChosenSlot == nullptr && !FocusedRampSlotId.empty())
    {
        for (ColourRampSlotRegistration& Slot : RegisteredRampSlots)
        {
            if (Slot.SlotIdentifier == FocusedRampSlotId)
            {
                ChosenSlot = &Slot;
                break;
            }
        }
    }
    if (ChosenSlot == nullptr && !RegisteredRampSlots.empty())
    {
        ChosenSlot = &RegisteredRampSlots.front();
    }

    if (ChosenSlot == nullptr)
    {
        StatusMessage = "Selected ramp " + Preset->DisplayTitle + " (register a Colour Ramp slot to assign)";
        return false;
    }

    const ColourSpace::ColourSourceProfile Profile = ColourSpace::ConstructProfileFromRampPreset(*Preset);
    if (ChosenSlot->TargetProfile != nullptr)
    {
        *ChosenSlot->TargetProfile = Profile;
    }
    if (ChosenSlot->NotifyRampAssignedAt)
    {
        ChosenSlot->NotifyRampAssignedAt(Profile, Preset->Identifier, DropLogicalPos);
    }
    else if (ChosenSlot->NotifyRampAssigned)
    {
        ChosenSlot->NotifyRampAssigned(Profile, Preset->Identifier);
    }
    FocusedRampSlotId = ChosenSlot->SlotIdentifier;
    StatusMessage     = "Assigned ramp " + Preset->DisplayTitle + " -> " + ChosenSlot->DisplayTitle;
    return true;
}

bool ContentBrowserPanel::ApplyColourIndexToSlot(
    std::size_t      ColourIndex,
    std::string_view TargetSlotIdentifier,
    Point2D          DropLogicalPos)
{
    const ColourSwatchEntry* Entry = CodexLibrary.QueryEntryAt(ColourIndex);
    if (Entry == nullptr)
    {
        return false;
    }

    ColourSlotRegistration* ChosenSlot = nullptr;
    if (!TargetSlotIdentifier.empty())
    {
        for (ColourSlotRegistration& Slot : RegisteredSlots)
        {
            if (Slot.SlotIdentifier == TargetSlotIdentifier)
            {
                ChosenSlot = &Slot;
                break;
            }
        }
    }
    if (ChosenSlot == nullptr && !FocusedSlotId.empty())
    {
        for (ColourSlotRegistration& Slot : RegisteredSlots)
        {
            if (Slot.SlotIdentifier == FocusedSlotId)
            {
                ChosenSlot = &Slot;
                break;
            }
        }
    }
    if (ChosenSlot == nullptr && !RegisteredSlots.empty())
    {
        ChosenSlot = &RegisteredSlots.front();
    }

    if (ChosenSlot != nullptr)
    {
        if (ChosenSlot->TargetColour != nullptr)
        {
            *ChosenSlot->TargetColour = Entry->FillColour;
        }
        if (ChosenSlot->NotifyColourAssignedAt)
        {
            ChosenSlot->NotifyColourAssignedAt(Entry->FillColour, *Entry, DropLogicalPos);
        }
        else if (ChosenSlot->NotifyColourAssigned)
        {
            ChosenSlot->NotifyColourAssigned(Entry->FillColour, *Entry);
        }
        FocusedSlotId = ChosenSlot->SlotIdentifier;
        StatusMessage = "Applied " + Entry->AliasName + " (" + Entry->HexUpper + ") -> " + ChosenSlot->DisplayTitle;
        return true;
    }

    if (FallbackOutliner != nullptr)
    {
        const auto SelectedTokens = FallbackOutliner->QuerySelectedTokens();
        if (!SelectedTokens.empty())
        {
            if (OutlinerRecordEntry* OutlinerEntry = FallbackOutliner->AccessEntry(SelectedTokens.front()))
            {
                OutlinerEntry->FolderTint = Entry->FillColour;
                StatusMessage             = "Applied " + Entry->AliasName + " (" + Entry->HexUpper + ") -> " + OutlinerEntry->Title;
                return true;
            }
        }
    }
    return false;
}

bool ContentBrowserPanel::ApplyMatCapEntryToSlot(std::size_t EntryIndex, std::string_view TargetSlotIdentifier)
{
    const ContentRepositoryEntry* Entry = ThumbnailRepository.QueryEntryAt(EntryIndex);
    if (Entry == nullptr || Entry->IndexHeader.MatCapPresetMarker == 0u)
    {
        return false;
    }

    const MatCapSlotRegistration* ChosenSlot = nullptr;
    if (!TargetSlotIdentifier.empty())
    {
        for (const MatCapSlotRegistration& Slot : RegisteredMatCapSlots)
        {
            if (Slot.SlotIdentifier == TargetSlotIdentifier)
            {
                ChosenSlot = &Slot;
                break;
            }
        }
    }
    if (ChosenSlot == nullptr && !RegisteredMatCapSlots.empty())
    {
        ChosenSlot = &RegisteredMatCapSlots.front();
    }

    if (ChosenSlot != nullptr && ChosenSlot->NotifyMatCapAssigned)
    {
        ChosenSlot->NotifyMatCapAssigned(Entry->IndexHeader.MatCapSlotOrdinal, *Entry);
        StatusMessage = "Applied MatCap " + Entry->DisplayTitle + " -> " + ChosenSlot->DisplayTitle;
        return true;
    }

    if (ContentActivationCallback)
    {
        ContentActivationCallback(*Entry);
        StatusMessage = "Applied MatCap " + Entry->DisplayTitle + " to active surface";
        return true;
    }
    return false;
}

bool ContentBrowserPanel::ApplyContentEntryToDropZone(
    std::size_t      EntryIndex,
    std::string_view TargetSlotIdentifier,
    Point2D          DropLogicalPos)
{
    const ContentRepositoryEntry* Entry = ThumbnailRepository.QueryEntryAt(EntryIndex);
    if (Entry == nullptr)
    {
        return false;
    }
    const auto EntryCat = static_cast<ContentCategory>(Entry->IndexHeader.CategoryCode);

    const ContentDropZoneRegistration* ChosenZone = nullptr;
    for (const ContentDropZoneRegistration& Zone : RegisteredDropZones)
    {
        const bool CategoryAccepted =
            (Zone.AcceptedCategory == ContentCategory::All) || (Zone.AcceptedCategory == EntryCat);
        if (!CategoryAccepted)
        {
            continue;
        }
        if (TargetSlotIdentifier.empty() || Zone.SlotIdentifier == TargetSlotIdentifier)
        {
            ChosenZone = &Zone;
            break;
        }
    }

    if (ChosenZone != nullptr && ChosenZone->NotifyContentDropped)
    {
        ChosenZone->NotifyContentDropped(*Entry, DropLogicalPos);
        StatusMessage = "Dropped " + Entry->DisplayTitle + " -> " + ChosenZone->DisplayTitle;
        return true;
    }
    return false;
}

ContentBrowserReading ContentBrowserPanel::InspectReading() const noexcept
{
    uint32_t PermittedCount = 0u;
    for (const ContentCategory Candidate : OrderedRailCategories)
    {
        if (Candidate != ContentCategory::All && QueryCategoryAllowedInMode(Candidate))
        {
            ++PermittedCount;
        }
    }

    ContentBrowserReading Reading{};
    Reading.ShelfExtent            = TargetExtent;
    Reading.ShelfProgress          = std::clamp(static_cast<float>(ShelfSpring.Axis(ShelfAxis).Current), 0.0f, 1.0f);
    Reading.ActiveWorkspace        = ActiveWorkspace;
    Reading.ActiveCategory         = Category;
    Reading.ActiveOrigin           = OriginScope;
    Reading.ActiveColourLayout       = ColourLayout;
    Reading.ActiveColourScope        = ColourScope;
    Reading.ActiveStandardLayout     = StandardRepositoryLayout(StandardLayout);
    Reading.ActiveColourFilter       = ColourFilter;
    Reading.ActiveColourSort         = ColourSort;
    Reading.ActiveStorageTier        = StreamChannelThread.QueryResolvedTier();
    Reading.ActiveImportMode         = ThumbnailRepository.QueryImportPolicy().Mode;
    Reading.PermittedCategoryCount   = PermittedCount;
    Reading.VisibleEntryCount        = LastVisibleCount;
    Reading.ColourFiltersVisible     = (Category == ContentCategory::Colours);
    Reading.DraggingColourActive     = DraggingColour;
    Reading.DraggingColourRampActive = DraggingColourRamp;
    Reading.DraggingMatCapActive     = DraggingMatCap;
    if (const ColourSwatchEntry* Selected = CodexLibrary.QueryEntryAt(SelectedColourIndex))
    {
        Reading.SelectedColourAlias = Selected->AliasName;
    }
    if (const ColourSpace::ColourRampPresetEntry* SelectedRamp = CodexLibrary.QueryRampPresetAt(SelectedRampIndex))
    {
        Reading.SelectedRampIdentifier = SelectedRamp->Identifier;
    }
    Reading.LastStatusMessage = StatusMessage;
    return Reading;
}

bool ContentBrowserPanel::QueryOpen() const noexcept
{
    return TargetExtent != ContentShelfExtent::Closed || ShelfSpring.Axis(ShelfAxis).Current > 0.005;
}

bool ContentBrowserPanel::QueryBlocksUnderlyingWorkspace() const noexcept
{
    return TargetExtent == ContentShelfExtent::FullHeight && !DraggingColour && !DraggingColourRamp && !DraggingMatCap && !DraggingContentEntry;
}

float ContentBrowserPanel::QueryVisibleDrawerHeightRatio() const noexcept
{
    return std::clamp(static_cast<float>(ShelfSpring.Axis(ShelfAxis).Current), 0.0f, 1.0f);
}

void ContentBrowserPanel::SynchronizeHostBounds(Rectangle2D HostBoundsPhysical, float ScaleFactor) noexcept
{
    LastHostBoundsPhysical = HostBoundsPhysical;
    LastSafeScale          = std::clamp(ScaleFactor, 0.75f, 2.0f);
}

Rectangle2D ContentBrowserPanel::QueryDrawerPhysicalBounds() const noexcept
{
    if (ShelfDragContact)
    {
        return LastHostBoundsPhysical;
    }
    const float SafeScale      = std::max(0.25f, LastSafeScale);
    const float LogicalHeight  = LastHostBoundsPhysical.Height / SafeScale;
    const float Progress       = QueryVisibleDrawerHeightRatio();
    const float DrawerHLogical = (Progress > 0.005f) ? std::round(LogicalHeight * Progress) : 0.0f;
    if (DrawerHLogical <= 2.0f)
    {
        return {};
    }
    const float DrawerHPhys = DrawerHLogical * SafeScale;
    return {
        LastHostBoundsPhysical.X,
        LastHostBoundsPhysical.Bottom() - DrawerHPhys,
        LastHostBoundsPhysical.Width,
        DrawerHPhys,
    };
}

Rectangle2D ContentBrowserPanel::QueryNotchPhysicalBounds() const noexcept
{
    if (DraggingColour || DraggingMatCap)
    {
        return {};
    }
    const float SafeScale = std::max(0.25f, LastSafeScale);
    const Rectangle2D LogicalViewport{
        0.0f,
        0.0f,
        LastHostBoundsPhysical.Width / SafeScale,
        LastHostBoundsPhysical.Height / SafeScale,
    };
    const Rectangle2D LogicalNotch = QueryNotchTabBounds(LogicalViewport);
    return {
        LastHostBoundsPhysical.X + LogicalNotch.X * SafeScale,
        LastHostBoundsPhysical.Y + LogicalNotch.Y * SafeScale,
        LogicalNotch.Width * SafeScale,
        LogicalNotch.Height * SafeScale,
    };
}

float ContentBrowserPanel::QueryDrawerTopPhysicalY() const noexcept
{
    const float SafeScale      = std::max(0.25f, LastSafeScale);
    const float LogicalHeight  = LastHostBoundsPhysical.Height / SafeScale;
    const float Progress       = QueryVisibleDrawerHeightRatio();
    const float DrawerHLogical = (Progress > 0.005f) ? std::round(LogicalHeight * Progress) : 0.0f;
    return LastHostBoundsPhysical.Bottom() - DrawerHLogical * SafeScale;
}

Rectangle2D ContentBrowserPanel::MapPhysicalToLogicalBounds(Rectangle2D PhysicalBounds) const noexcept
{
    const float SafeScale = std::max(0.25f, LastSafeScale);
    return {
        (PhysicalBounds.X - LastHostBoundsPhysical.X) / SafeScale,
        (PhysicalBounds.Y - LastHostBoundsPhysical.Y) / SafeScale,
        PhysicalBounds.Width / SafeScale,
        PhysicalBounds.Height / SafeScale,
    };
}

bool ContentBrowserPanel::QueryBlocksPointerAt(Point2D PhysicalCursor) const noexcept
{
    if (ShelfDragContact)
    {
        return true;
    }
    const float SafeScale = std::max(0.25f, LastSafeScale);
    const Rectangle2D LogicalViewport{
        0.0f,
        0.0f,
        LastHostBoundsPhysical.Width / SafeScale,
        LastHostBoundsPhysical.Height / SafeScale,
    };
    const Point2D LogicalCursor{
        (PhysicalCursor.X - LastHostBoundsPhysical.X) / SafeScale,
        (PhysicalCursor.Y - LastHostBoundsPhysical.Y) / SafeScale,
    };
    const float Progress = QueryVisibleDrawerHeightRatio();
    const float DrawerH  = std::round(LogicalViewport.Height * Progress);
    if (DrawerH > 2.0f)
    {
        const Rectangle2D DrawerRect{
            LogicalViewport.X,
            LogicalViewport.Bottom() - DrawerH,
            LogicalViewport.Width,
            DrawerH,
        };
        if (DrawerRect.Contains(LogicalCursor))
        {
            return true;
        }
    }
    if (!DraggingColour && !DraggingColourRamp && !DraggingMatCap && !DraggingContentEntry && QueryNotchTabBounds(LogicalViewport).Contains(LogicalCursor))
    {
        return true;
    }
    return false;
}

Rectangle2D ContentBrowserPanel::QueryNotchTabBounds(Rectangle2D ViewportLogicalBounds) const noexcept
{
    const float Progress   = std::clamp(static_cast<float>(ShelfSpring.Axis(ShelfAxis).Current), 0.0f, 1.0f);
    const float ShelfH     = std::round(ViewportLogicalBounds.Height * Progress);
    const float DrawerTopY = ViewportLogicalBounds.Bottom() - ShelfH;
    const float NotchW     = 220.0f;
    const float NotchH     = (ShelfH > 2.0f) ? 24.0f : 32.0f;
    return {
        ViewportLogicalBounds.X + (ViewportLogicalBounds.Width - NotchW) * 0.5f,
        std::max(ViewportLogicalBounds.Y, DrawerTopY - NotchH),
        NotchW,
        NotchH,
    };
}

Rectangle2D ContentBrowserPanel::QuerySearchFieldBounds() const noexcept
{
    return LastSearchBounds;
}

Rectangle2D ContentBrowserPanel::QueryRenderedColourCellBounds(std::size_t ColourIndex) const noexcept
{
    for (const RecordedCellHitbox& Hitbox : LastColourHitboxes)
    {
        if (Hitbox.EntryIndex == ColourIndex)
        {
            return Hitbox.Bounds;
        }
    }
    return {};
}

Rectangle2D ContentBrowserPanel::QueryRenderedRampCellBounds(std::size_t RampIndex) const noexcept
{
    for (const RecordedCellHitbox& Hitbox : LastRampHitboxes)
    {
        if (Hitbox.EntryIndex == RampIndex)
        {
            return Hitbox.Bounds;
        }
    }
    return {};
}

Rectangle2D ContentBrowserPanel::QueryRenderedContentCellBounds(std::size_t EntryIndex) const noexcept
{
    for (const RecordedCellHitbox& Hitbox : LastContentHitboxes)
    {
        if (Hitbox.EntryIndex == EntryIndex)
        {
            return Hitbox.Bounds;
        }
    }
    return {};
}

ColourSwatchBrowserView& ContentBrowserPanel::AccessColourSwatchBrowser() noexcept
{
    return CodexLibrary;
}

const ColourSwatchBrowserView& ContentBrowserPanel::QueryColourSwatchBrowser() const noexcept
{
    return CodexLibrary;
}

ThumbnailSheetRepository& ContentBrowserPanel::AccessThumbnailRepository() noexcept
{
    return ThumbnailRepository;
}

const ThumbnailSheetRepository& ContentBrowserPanel::QueryThumbnailRepository() const noexcept
{
    return ThumbnailRepository;
}

Threading::AssetStreamThread& ContentBrowserPanel::AccessStreamThread() noexcept
{
    return StreamChannelThread;
}

const Threading::AssetStreamThread& ContentBrowserPanel::QueryStreamThread() const noexcept
{
    return StreamChannelThread;
}

void ContentBrowserPanel::RenderBottomNotchHandle(
    PixelSpace&            Canvas,
    Rectangle2D            NotchBounds,
    bool                   Hovered,
    const ControlColorSet& AppearanceColors) const noexcept
{
    const ColorRgba TabFill = !AppearanceColors.LightSurface
                                  ? (Hovered ? ColorRgba{ 44u, 44u, 46u, 255u } : ColorRgba{ 36u, 36u, 38u, 255u })
                                  : (Hovered ? BlendRgba(AppearanceColors.TabBackground, AppearanceColors.Raised, 0.65f)
                                             : BlendRgba(AppearanceColors.TabBackground, AppearanceColors.Panel, 0.35f));
    const ColorRgba TabStroke = Hovered
                                    ? (!AppearanceColors.LightSurface ? ColorRgba{ 255u, 180u, 84u, 145u }
                                                                      : BlendRgba(AppearanceColors.StrokeStrong, AppearanceColors.Accent, 0.55f))
                                    : AppearanceColors.StrokeStrong.ToRgba8();
    const ColorRgba TabInk = Hovered
                                 ? AppearanceColors.Text.ToRgba8()
                                 : AppearanceColors.TextDim.ToRgba8();

    // Project Zero DrawerPanel.jsx curved bottom tab (clean rounded top pill, no chevron caret)
    Canvas.PushClip(NotchBounds);
    const Rectangle2D PillShape { NotchBounds.X, NotchBounds.Y, NotchBounds.Width, NotchBounds.Height + 14.0f };
    Canvas.FillRectangle(PillShape, TabFill, 13.0f);
    Canvas.StrokeRectangle(PillShape, TabStroke, 13.0f, 1.0f);
    Canvas.PopClip();

    if (QueryOpen())
    {
        const Rectangle2D GripBar { NotchBounds.Center().X - 19.0f, NotchBounds.Y + 7.0f, 38.0f, 3.5f };
        Canvas.FillRectangle(GripBar, TabInk, 1.75f);
        Canvas.TextCentered({ NotchBounds.X, NotchBounds.Y + 11.0f, NotchBounds.Width, 12.0f }, 8.6f, TabInk, "ContentBrowser");
    }
    else
    {
        WorkspaceAppearance::ConstructWeightedText(
            Canvas,
            FontWeightClass::Medium,
            { NotchBounds.Center().X - WorkspaceAppearance::MeasureWeightedTextWidth(Canvas, FontWeightClass::Medium, 11.0f, "ContentBrowser") * 0.5f,
              NotchBounds.Y + (NotchBounds.Height - 11.0f) * 0.5f },
            11.0f,
            TabInk,
            "ContentBrowser");
    }
}

void ContentBrowserPanel::RenderColourSlotHighlights(
    PixelSpace&            Canvas,
    Point2D                Cursor,
    float                  VisibleBottomY,
    const ControlColorSet& AppearanceColors) const noexcept
{
    if (!DraggingColour)
    {
        return;
    }
    const ColorRgba ActiveRing = AppearanceColors.Accent.ToRgba8();
    const ColorRgba IdleRing   = AppearanceColors.Accent.Faded(0.68f).ToRgba8();
    for (const ColourSlotRegistration& Slot : RegisteredSlots)
    {
        if (Slot.ScreenBounds.Width <= 1.0f || Slot.ScreenBounds.Height <= 1.0f || Slot.ScreenBounds.Y >= VisibleBottomY)
        {
            continue;
        }
        Rectangle2D ClippedBounds = Slot.ScreenBounds;
        if (ClippedBounds.Bottom() > VisibleBottomY)
        {
            ClippedBounds.Height = std::max(0.0f, VisibleBottomY - ClippedBounds.Y);
        }
        if (ClippedBounds.Height <= 2.0f)
        {
            continue;
        }
        const bool Hovered = ClippedBounds.Contains(Cursor);
        Canvas.StrokeRectangle(
            ClippedBounds.Inset(-3.0f),
            Hovered ? ActiveRing : IdleRing,
            8.0f,
            Hovered ? 2.2f : 1.35f);
    }
}

void ContentBrowserPanel::RenderMatCapSlotHighlights(
    PixelSpace&            Canvas,
    Point2D                Cursor,
    float                  VisibleBottomY,
    const ControlColorSet& AppearanceColors) const noexcept
{
    if (!DraggingMatCap)
    {
        return;
    }
    const ColorRgba ActiveRing = AppearanceColors.Accent.ToRgba8();
    const ColorRgba IdleRing   = AppearanceColors.Accent.Faded(0.68f).ToRgba8();
    for (const MatCapSlotRegistration& Slot : RegisteredMatCapSlots)
    {
        if (Slot.ScreenBounds.Width <= 1.0f || Slot.ScreenBounds.Height <= 1.0f || Slot.ScreenBounds.Y >= VisibleBottomY)
        {
            continue;
        }
        Rectangle2D ClippedBounds = Slot.ScreenBounds;
        if (ClippedBounds.Bottom() > VisibleBottomY)
        {
            ClippedBounds.Height = std::max(0.0f, VisibleBottomY - ClippedBounds.Y);
        }
        if (ClippedBounds.Height <= 2.0f)
        {
            continue;
        }
        const bool Hovered = ClippedBounds.Contains(Cursor);
        Canvas.StrokeRectangle(
            ClippedBounds.Inset(-3.0f),
            Hovered ? ActiveRing : IdleRing,
            8.0f,
            Hovered ? 2.2f : 1.35f);
    }
}

void ContentBrowserPanel::RenderContentDropZoneHighlights(
    PixelSpace&            Canvas,
    Point2D                Cursor,
    float                  VisibleBottomY,
    const ControlColorSet& AppearanceColors) const noexcept
{
    if (!DraggingContentEntry)
    {
        return;
    }
    const ContentRepositoryEntry* Entry = ThumbnailRepository.QueryEntryAt(DraggedContentIndex);
    if (Entry == nullptr)
    {
        return;
    }
    const auto DragCat = static_cast<ContentCategory>(Entry->IndexHeader.CategoryCode);

    const ColorRgba ActiveRing = AppearanceColors.Accent.ToRgba8();
    const ColorRgba IdleRing   = AppearanceColors.Accent.Faded(0.68f).ToRgba8();
    for (const ContentDropZoneRegistration& Zone : RegisteredDropZones)
    {
        if (Zone.AcceptedCategory != ContentCategory::All && Zone.AcceptedCategory != DragCat)
        {
            continue;
        }
        if (Zone.ScreenBounds.Width <= 1.0f || Zone.ScreenBounds.Height <= 1.0f || Zone.ScreenBounds.Y >= VisibleBottomY)
        {
            continue;
        }
        Rectangle2D ClippedBounds = Zone.ScreenBounds;
        if (ClippedBounds.Bottom() > VisibleBottomY)
        {
            ClippedBounds.Height = std::max(0.0f, VisibleBottomY - ClippedBounds.Y);
        }
        if (ClippedBounds.Height <= 2.0f)
        {
            continue;
        }
        const bool Hovered = ClippedBounds.Contains(Cursor);
        Canvas.StrokeRectangle(
            ClippedBounds.Inset(-3.0f),
            Hovered ? ActiveRing : IdleRing,
            8.0f,
            Hovered ? 2.2f : 1.35f);
    }
}

void ContentBrowserPanel::RenderColourRampSlotHighlights(
    PixelSpace&            Canvas,
    Point2D                Cursor,
    float                  VisibleBottomY,
    const ControlColorSet& AppearanceColors) const noexcept
{
    if (!DraggingColourRamp)
    {
        return;
    }

    const ColorRgba ActiveRing = AppearanceColors.Accent.ToRgba8();
    const ColorRgba IdleRing   = AppearanceColors.Accent.Faded(0.72f).ToRgba8();
    for (const ColourRampSlotRegistration& Slot : RegisteredRampSlots)
    {
        if (Slot.ScreenBounds.Width <= 1.0f || Slot.ScreenBounds.Height <= 1.0f || Slot.ScreenBounds.Y >= VisibleBottomY)
        {
            continue;
        }
        Rectangle2D Clipped = Slot.ScreenBounds;
        if (Clipped.Bottom() > VisibleBottomY)
        {
            Clipped.Height = std::max(0.0f, VisibleBottomY - Clipped.Y);
        }
        if (Clipped.Height <= 2.0f)
        {
            continue;
        }
        const bool Hovered = Clipped.Contains(Cursor);
        Canvas.StrokeRectangle(Clipped.Inset(-3.0f), Hovered ? ActiveRing : IdleRing, 8.0f, Hovered ? 2.4f : 1.5f);
    }
}

void ContentBrowserPanel::RenderColourRampsRepository(
    PixelSpace&                       Canvas,
    Rectangle2D                       RepositoryArea,
    const ContentBrowserPointerInput& PointerInput,
    const ControlColorSet&            AppearanceColors,
    float                             SectionRadius)
{
    LastRampHitboxes.clear();
    LastColourHitboxes.clear();
    LastContentHitboxes.clear();

    const Point2D Cursor { PointerInput.CursorX, PointerInput.CursorY };
    const auto AllRamps = CodexLibrary.QueryRampPresets();
    std::vector<std::size_t> FilteredRamps {};

    std::string LowerQuery {};
    LowerQuery.reserve(SearchBuffer.size());
    for (char Ch : SearchBuffer)
    {
        LowerQuery.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(Ch))));
    }

    for (std::size_t Idx = 0u; Idx < AllRamps.size(); ++Idx)
    {
        const ColourSpace::ColourRampPresetEntry& Entry = AllRamps[Idx];
        if (OriginScope == ContentOriginFilter::Engine && !Entry.ReadOnlyEngineEntry) continue;
        if (OriginScope == ContentOriginFilter::Imported && Entry.ReadOnlyEngineEntry) continue;
        if (!LowerQuery.empty())
        {
            std::string Combined = Entry.DisplayTitle + " " + Entry.Identifier + " " + Entry.SeriesTitle;
            for (char& Ch : Combined) Ch = static_cast<char>(std::tolower(static_cast<unsigned char>(Ch)));
            if (Combined.find(LowerQuery) == std::string::npos) continue;
        }
        FilteredRamps.push_back(Idx);
    }
    LastVisibleCount = static_cast<uint32_t>(FilteredRamps.size());

    if (FilteredRamps.empty())
    {
        Canvas.TextCentered(RepositoryArea, 13.0f, AppearanceColors.TextDim.ToRgba8(), "No .ColourRamp presets match active filter");
        return;
    }

    Canvas.PushClip(RepositoryArea);
    if (RepositoryArea.Contains(Cursor) && std::fabs(PointerInput.WheelDeltaY) > 1.0e-4f)
    {
        RepositoryScrollY = std::max(0.0f, RepositoryScrollY - PointerInput.WheelDeltaY * 38.0f);
    }

    constexpr float Gap       = 10.0f;
    constexpr float TileH     = 84.0f;
    const uint32_t  Columns   = std::max(1u, static_cast<uint32_t>((RepositoryArea.Width + Gap) / 224.0f));
    const float     TileW     = (RepositoryArea.Width - Gap * static_cast<float>(Columns - 1u)) / static_cast<float>(Columns);
    const uint32_t  Rows      = static_cast<uint32_t>((FilteredRamps.size() + Columns - 1u) / Columns);
    const float     MaxScroll = std::max(0.0f, static_cast<float>(Rows) * (TileH + Gap) - RepositoryArea.Height);
    RepositoryScrollY         = std::min(RepositoryScrollY, MaxScroll);

    const ColorRgba IdleFill     = AppearanceColors.SectionSurface.ToRgba8();
    const ColorRgba HoverFill    = AppearanceColors.Raised.ToRgba8();
    const ColorRgba SelectedFill = BlendRgba(AppearanceColors.Selected, AppearanceColors.Accent, 0.16f);
    const ColorRgba IdleStroke   = AppearanceColors.Stroke.ToRgba8();
    const ColorRgba SelStroke    = AppearanceColors.Accent.ToRgba8();

    for (std::size_t Order = 0u; Order < FilteredRamps.size(); ++Order)
    {
        const std::size_t RampIdx = FilteredRamps[Order];
        const ColourSpace::ColourRampPresetEntry& Entry = AllRamps[RampIdx];
        const uint32_t Col = static_cast<uint32_t>(Order) % Columns;
        const uint32_t Row = static_cast<uint32_t>(Order) / Columns;
        const Rectangle2D TileRect {
            RepositoryArea.X + static_cast<float>(Col) * (TileW + Gap),
            RepositoryArea.Y + static_cast<float>(Row) * (TileH + Gap) - RepositoryScrollY,
            TileW,
            TileH,
        };
        if (TileRect.Bottom() < RepositoryArea.Y || TileRect.Y > RepositoryArea.Bottom())
        {
            continue;
        }

        const bool Selected = (SelectedRampIndex == RampIdx);
        const bool Hovered  = RepositoryArea.Contains(Cursor) && TileRect.Contains(Cursor);

        Canvas.FillRectangle(TileRect, Selected ? SelectedFill : (Hovered ? HoverFill : IdleFill), SectionRadius);
        Canvas.StrokeRectangle(TileRect, Selected ? SelStroke : IdleStroke, SectionRadius, Selected ? 1.5f : 1.0f);

        const Rectangle2D StripRect { TileRect.X + 8.0f, TileRect.Y + 8.0f, TileRect.Width - 16.0f, 34.0f };
        ConstructSmoothColourRampStrip(Canvas, StripRect, Entry, 6.0f);

        // Stop position ticks beneath gradient bar
        for (const ColourSpace::ColourStop& Stop : Entry.Stops)
        {
            const float TickX = StripRect.X + std::clamp(Stop.Position01, 0.0f, 1.0f) * StripRect.Width;
            const auto  Srgb  = ColourSpace::ConvertLinearToSrgb8(Stop.LinearTint, ColourSpace::TransferCurveCategory::PureGamma22);
            Canvas.FillCircle({ TickX, StripRect.Bottom() + 5.0f }, 2.6f, { Srgb.Red, Srgb.Green, Srgb.Blue, 255u });
            Canvas.StrokeCircle({ TickX, StripRect.Bottom() + 5.0f }, 2.6f, AppearanceColors.StrokeStrong.ToRgba8(), 0.8f);
        }

        Canvas.Text({ TileRect.X + 10.0f, StripRect.Bottom() + 13.0f }, 10.4f, AppearanceColors.Text.ToRgba8(), Entry.DisplayTitle.c_str());
        const std::string Meta = Entry.SeriesTitle + " · " + std::to_string(Entry.Stops.size()) + " stops · .ColourRamp";
        Canvas.Text({ TileRect.X + 10.0f, StripRect.Bottom() + 27.0f }, 8.6f, AppearanceColors.TextDim.ToRgba8(), Meta.c_str());

        LastRampHitboxes.push_back({ RampIdx, TileRect });

        if (Hovered)
        {
            if (PointerInput.DoubleClicked)
            {
                SelectedRampIndex = RampIdx;
                (void)ApplyRampPresetToSlot(RampIdx);
            }
            else if (PointerInput.Pressed)
            {
                SelectedRampIndex = RampIdx;
                PotentialRampDrag = true;
                DraggedRampIndex  = RampIdx;
                DragPressOrigin   = Cursor;
            }
        }
    }
    Canvas.PopClip();
}

void ContentBrowserPanel::RenderColoursRepository(
    PixelSpace&                       Canvas,
    Rectangle2D                       RepositoryArea,
    const ContentBrowserPointerInput& PointerInput,
    const ControlColorSet&            AppearanceColors,
    float                             SectionRadius)
{
    LastColourHitboxes.clear();
    LastContentHitboxes.clear();

    const Point2D Cursor{ PointerInput.CursorX, PointerInput.CursorY };
    std::vector<std::size_t> FilteredIndices;
    const auto AllEntries = CodexLibrary.QueryEntries();
    for (const std::size_t Idx : CodexLibrary.QueryFilteredIndices(ColourFilter, ColourSort, SearchBuffer))
    {
        const ColourSwatchEntry& Entry = AllEntries[Idx];
        if (OriginScope == ContentOriginFilter::Engine && !Entry.ReadOnlyEngineEntry)
        {
            continue;
        }
        // 📝 Project origin searches both Project colours AND EngineContent stock colours
        if (OriginScope == ContentOriginFilter::Imported && Entry.ReadOnlyEngineEntry)
        {
            continue;
        }
        FilteredIndices.push_back(Idx);
    }
    LastVisibleCount = static_cast<uint32_t>(FilteredIndices.size());

    if (FilteredIndices.empty())
    {
        Canvas.TextCentered(RepositoryArea, 13.0f, AppearanceColors.TextDim.ToRgba8(), "No .ColourSwatch entries match active filter");
        return;
    }

    if (ColourLayout == ColourRepositoryLayout::VerticalStrips)
    {
        Canvas.FillRectangle(RepositoryArea, AppearanceColors.SectionSurface.ToRgba8(), SectionRadius);
        Canvas.PushClip(RepositoryArea);

        const float StripCount = static_cast<float>(FilteredIndices.size());
        const float StripW     = std::max(44.0f, RepositoryArea.Width / StripCount);

        for (std::size_t OrderIdx = 0u; OrderIdx < FilteredIndices.size(); ++OrderIdx)
        {
            const std::size_t       EntryIdx = FilteredIndices[OrderIdx];
            const ColourSwatchEntry& Entry    = AllEntries[EntryIdx];
            const float             LeftX    = RepositoryArea.X + std::floor(static_cast<float>(OrderIdx) * StripW);
            const float             RightX   = (OrderIdx + 1u == FilteredIndices.size())
                                                   ? RepositoryArea.Right()
                                                   : (RepositoryArea.X + std::floor(static_cast<float>(OrderIdx + 1u) * StripW));
            const Rectangle2D StripRect{ LeftX, RepositoryArea.Y, std::max(1.0f, RightX - LeftX), RepositoryArea.Height };

            Canvas.FillRectangle(StripRect, Entry.FillColour, 0.0f);
            const ColourContrastInk Ink = ColourSwatchBrowserView::QueryContrastInk(Entry.FillColour);

            if (EntryIdx == SelectedColourIndex)
            {
                Canvas.FillCircle({ StripRect.Center().X, StripRect.Y + 16.0f }, 4.0f, Ink.PrimaryInk);
            }

            const Point2D TextExtent = Canvas.MeasureText(14.5f, Entry.HexCompact.c_str());
            const Point2D RotatedAnchor{
                StripRect.X + (StripRect.Width - TextExtent.Y) * 0.5f,
                StripRect.Bottom() - 18.0f,
            };
            Canvas.TextVerticalUp(RotatedAnchor, 14.5f, Ink.PrimaryInk, Entry.HexCompact.c_str());

            LastColourHitboxes.push_back({ EntryIdx, StripRect });

            if (RepositoryArea.Contains(Cursor) && StripRect.Contains(Cursor))
            {
                if (PointerInput.DoubleClicked)
                {
                    SelectedColourIndex = EntryIdx;
                    (void)ApplyColourIndexToSlot(EntryIdx);
                }
                else if (PointerInput.Pressed)
                {
                    SelectedColourIndex = EntryIdx;
                    PotentialColourDrag = true;
                    DraggedColourIndex  = EntryIdx;
                    DragPressOrigin     = Cursor;
                }
            }
        }

        const ColourContrastInk FirstInk = ColourSwatchBrowserView::QueryContrastInk(AllEntries[FilteredIndices.front()].FillColour);
        const char* BannerTitle =
            (ColourFilter == ColourFilterGroup::All) ? "ColourSwatchBrowserView Spectrum" : ColourSwatchBrowserView::QueryFilterGroupTitle(ColourFilter);
        Canvas.Text({ RepositoryArea.X + 24.0f, RepositoryArea.Y + 22.0f }, 14.0f, FirstInk.PrimaryInk, BannerTitle);

        Canvas.PopClip();
        Canvas.StrokeRectangle(RepositoryArea, AppearanceColors.StrokeStrong.ToRgba8(), SectionRadius, 1.0f);
        return;
    }

    if (ColourLayout == ColourRepositoryLayout::HorizontalStrips)
    {
        Canvas.FillRectangle(RepositoryArea, AppearanceColors.SectionSurface.ToRgba8(), SectionRadius);
        Canvas.PushClip(RepositoryArea);

        if (RepositoryArea.Contains(Cursor) && std::fabs(PointerInput.WheelDeltaY) > 1.0e-4f)
        {
            RepositoryScrollY = std::max(0.0f, RepositoryScrollY - PointerInput.WheelDeltaY * 36.0f);
        }

        const float BandH     = std::max(40.0f, RepositoryArea.Height / std::min<float>(10.0f, static_cast<float>(FilteredIndices.size())));
        const float MaxScroll = std::max(0.0f, BandH * static_cast<float>(FilteredIndices.size()) - RepositoryArea.Height);
        RepositoryScrollY     = std::min(RepositoryScrollY, MaxScroll);

        for (std::size_t OrderIdx = 0u; OrderIdx < FilteredIndices.size(); ++OrderIdx)
        {
            const std::size_t       EntryIdx = FilteredIndices[OrderIdx];
            const ColourSwatchEntry& Entry    = AllEntries[EntryIdx];
            const float             BandY    = RepositoryArea.Y + static_cast<float>(OrderIdx) * BandH - RepositoryScrollY;
            const Rectangle2D       BandRect{ RepositoryArea.X, BandY, RepositoryArea.Width, std::ceil(BandH) };
            if (BandRect.Bottom() < RepositoryArea.Y || BandRect.Y > RepositoryArea.Bottom())
            {
                continue;
            }

            Canvas.FillRectangle(BandRect, Entry.FillColour, 0.0f);
            const ColourContrastInk Ink = ColourSwatchBrowserView::QueryContrastInk(Entry.FillColour);

            if (EntryIdx == SelectedColourIndex)
            {
                Canvas.FillRectangle({ BandRect.X, BandRect.Y, 5.0f, BandRect.Height }, Ink.PrimaryInk, 0.0f);
            }

            Canvas.Text(
                { BandRect.X + 20.0f, BandRect.Y + (BandRect.Height - 14.0f) * 0.5f },
                13.0f,
                Ink.PrimaryInk,
                Entry.AliasName.c_str());

            const std::string RightSpec = Entry.HexCompact + "   RGB " + ColourSwatchBrowserView::FormatRgbTriplet(Entry.FillColour);
            Canvas.TextRightAligned(
                { BandRect.X, BandRect.Y, BandRect.Width - 20.0f, BandRect.Height },
                12.5f,
                Ink.PrimaryInk,
                RightSpec.c_str());

            LastColourHitboxes.push_back({ EntryIdx, BandRect });

            if (RepositoryArea.Contains(Cursor) && BandRect.Contains(Cursor))
            {
                if (PointerInput.DoubleClicked)
                {
                    SelectedColourIndex = EntryIdx;
                    (void)ApplyColourIndexToSlot(EntryIdx);
                }
                else if (PointerInput.Pressed)
                {
                    SelectedColourIndex = EntryIdx;
                    PotentialColourDrag = true;
                    DraggedColourIndex  = EntryIdx;
                    DragPressOrigin     = Cursor;
                }
            }
        }

        Canvas.PopClip();
        Canvas.StrokeRectangle(RepositoryArea, AppearanceColors.StrokeStrong.ToRgba8(), SectionRadius, 1.0f);
        return;
    }

    // GridCircles: Multi-column flat circular .ColourSwatch cells
    Canvas.PushClip(RepositoryArea);
    if (RepositoryArea.Contains(Cursor) && std::fabs(PointerInput.WheelDeltaY) > 1.0e-4f)
    {
        RepositoryScrollY = std::max(0.0f, RepositoryScrollY - PointerInput.WheelDeltaY * 38.0f);
    }

    constexpr float CellGap  = 10.0f;
    constexpr float CellH    = 128.0f;
    const uint32_t  Columns  = std::max(1u, static_cast<uint32_t>((RepositoryArea.Width + CellGap) / 124.0f));
    const float     CellW    = (RepositoryArea.Width - CellGap * static_cast<float>(Columns - 1u)) / static_cast<float>(Columns);
    const uint32_t  RowCount = static_cast<uint32_t>((FilteredIndices.size() + Columns - 1u) / Columns);
    const float     TotalH   = static_cast<float>(RowCount) * (CellH + CellGap);
    RepositoryScrollY        = std::min(RepositoryScrollY, std::max(0.0f, TotalH - RepositoryArea.Height));

    const ColorRgba IdleFill     = AppearanceColors.SectionSurface.ToRgba8();
    const ColorRgba HoverFill    = BlendRgba(AppearanceColors.SectionSurface, AppearanceColors.Raised, 0.55f);
    const ColorRgba SelectedFill = !AppearanceColors.LightSurface
                                       ? ColorRgba{ 43u, 40u, 36u, 255u }
                                       : BlendRgba(AppearanceColors.SectionSubtle, AppearanceColors.Accent, 0.14f);
    const ColorRgba IdleStroke   = AppearanceColors.Stroke.ToRgba8();
    const ColorRgba SelStroke    = !AppearanceColors.LightSurface
                                       ? ColorRgba{ 140u, 122u, 98u, 255u }
                                       : BlendRgba(AppearanceColors.StrokeStrong, AppearanceColors.Accent, 0.72f);
    const ColorRgba TitleInk     = AppearanceColors.Text.ToRgba8();
    const ColorRgba SubInk       = AppearanceColors.TextDim.ToRgba8();
    const ColorRgba RingStroke   = BlendRgba(AppearanceColors.StrokeStrong, AppearanceColors.Text, 0.22f);

    for (std::size_t OrderIdx = 0u; OrderIdx < FilteredIndices.size(); ++OrderIdx)
    {
        const std::size_t       EntryIdx = FilteredIndices[OrderIdx];
        const ColourSwatchEntry& Entry    = AllEntries[EntryIdx];
        const uint32_t          Col      = static_cast<uint32_t>(OrderIdx) % Columns;
        const uint32_t          Row      = static_cast<uint32_t>(OrderIdx) / Columns;
        const Rectangle2D       CellRect{
            RepositoryArea.X + static_cast<float>(Col) * (CellW + CellGap),
            RepositoryArea.Y + static_cast<float>(Row) * (CellH + CellGap) - RepositoryScrollY,
            CellW,
            CellH,
        };
        if (CellRect.Bottom() < RepositoryArea.Y || CellRect.Y > RepositoryArea.Bottom())
        {
            continue;
        }

        const bool Hovered  = RepositoryArea.Contains(Cursor) && CellRect.Contains(Cursor);
        const bool Selected = (EntryIdx == SelectedColourIndex);
        Canvas.FillRectangle(CellRect, Selected ? SelectedFill : (Hovered ? HoverFill : IdleFill), SectionRadius);
        Canvas.StrokeRectangle(CellRect, Selected ? SelStroke : IdleStroke, SectionRadius, Selected ? 1.25f : 1.0f);

        const Point2D CircleCenter{ CellRect.Center().X, CellRect.Y + 46.0f };
        Canvas.FillCircle(CircleCenter, 26.0f, Entry.FillColour);
        Canvas.StrokeCircle(CircleCenter, 26.0f, RingStroke, 1.0f);

        Canvas.TextCentered({ CellRect.X + 4.0f, CellRect.Y + 84.0f, CellRect.Width - 8.0f, 16.0f }, 10.5f, TitleInk, Entry.AliasName.c_str());
        Canvas.TextCentered({ CellRect.X + 4.0f, CellRect.Y + 102.0f, CellRect.Width - 8.0f, 14.0f }, 9.0f, SubInk, Entry.HexUpper.c_str());

        LastColourHitboxes.push_back({ EntryIdx, CellRect });

        if (Hovered)
        {
            if (PointerInput.DoubleClicked)
            {
                SelectedColourIndex = EntryIdx;
                (void)ApplyColourIndexToSlot(EntryIdx);
            }
            else if (PointerInput.Pressed)
            {
                SelectedColourIndex = EntryIdx;
                PotentialColourDrag = true;
                DraggedColourIndex  = EntryIdx;
                DragPressOrigin     = Cursor;
            }
        }
    }
    Canvas.PopClip();
}

void ContentBrowserPanel::RenderNonColoursRepository(
    PixelSpace&                       Canvas,
    Rectangle2D                       RepositoryArea,
    const ContentBrowserPointerInput& PointerInput,
    const ControlColorSet&            AppearanceColors,
    float                             SectionRadius)
{
    LastColourHitboxes.clear();
    LastContentHitboxes.clear();

    uint64_t FilterSig = 14695981039346656037ull;
    FilterSig = RetainedCanvasCache::MixHash(FilterSig, static_cast<uint64_t>(ActiveWorkspace));
    FilterSig = RetainedCanvasCache::MixHash(FilterSig, static_cast<uint64_t>(Category));
    FilterSig = RetainedCanvasCache::MixHash(FilterSig, static_cast<uint64_t>(OriginScope));
    FilterSig = RetainedCanvasCache::MixHash(FilterSig, ColourMatCapLocked ? 1ull : 0ull);
    FilterSig = RetainedCanvasCache::MixHash(FilterSig, ThumbnailRepository.QueryAllEntries().size());
    for (const char Ch : SearchBuffer)
    {
        FilterSig ^= static_cast<uint8_t>(Ch);
        FilterSig *= 1099511628211ull;
    }
    if (FilterSig != CachedFilterSignature)
    {
        CachedFilteredIndices =
            ThumbnailRepository.QueryFilteredEntries(ActiveWorkspace, Category, OriginScope, SearchBuffer, ColourMatCapLocked);
        CachedFilterSignature = FilterSig;
    }
    const std::vector<std::size_t>& Filtered = CachedFilteredIndices;
    LastVisibleCount = static_cast<uint32_t>(Filtered.size());

    if (Filtered.empty())
    {
        Canvas.TextCentered(RepositoryArea, 12.5f, AppearanceColors.TextDim.ToRgba8(), "No compatible entries match active search/workspace");
        return;
    }

    const Point2D Cursor{ PointerInput.CursorX, PointerInput.CursorY };
    Canvas.PushClip(RepositoryArea);
    if (RepositoryArea.Contains(Cursor) && std::fabs(PointerInput.WheelDeltaY) > 1.0e-4f)
    {
        RepositoryScrollY = std::max(0.0f, RepositoryScrollY - PointerInput.WheelDeltaY * 38.0f);
    }

    const ColorRgba IdleFill     = AppearanceColors.SectionSurface.ToRgba8();
    const ColorRgba HoverFill    = BlendRgba(AppearanceColors.SectionSurface, AppearanceColors.Raised, 0.55f);
    const ColorRgba SelectedFill = !AppearanceColors.LightSurface
                                       ? ColorRgba{ 43u, 40u, 36u, 255u }
                                       : BlendRgba(AppearanceColors.SectionSubtle, AppearanceColors.Accent, 0.14f);
    const ColorRgba IdleStroke   = AppearanceColors.Stroke.ToRgba8();
    const ColorRgba SelStroke    = !AppearanceColors.LightSurface
                                       ? ColorRgba{ 140u, 122u, 98u, 255u }
                                       : BlendRgba(AppearanceColors.StrokeStrong, AppearanceColors.Accent, 0.72f);
    const ColorRgba TitleInk     = AppearanceColors.Text.ToRgba8();
    const ColorRgba SubInk       = AppearanceColors.TextDim.ToRgba8();

    if (StandardLayout == StandardRepositoryLayout::List)
    {
        const float MaxScroll = std::max(0.0f, static_cast<float>(Filtered.size()) * 52.0f - RepositoryArea.Height);
        RepositoryScrollY     = std::min(RepositoryScrollY, MaxScroll);

        const std::size_t FirstOrd = static_cast<std::size_t>(std::max(0.0f, std::floor(RepositoryScrollY / 52.0f)));
        const std::size_t MaxRows  = static_cast<std::size_t>(std::ceil(RepositoryArea.Height / 52.0f)) + 3u;
        const std::size_t EndOrd   = std::min(Filtered.size(), FirstOrd + MaxRows);
        if (EndOrd > FirstOrd)
        {
            ThumbnailRepository.RequestVisibleTileStreaming(
                std::span<const std::size_t>(Filtered).subspan(FirstOrd, EndOrd - FirstOrd),
                StreamChannelThread);
        }

        for (std::size_t OrderIdx = FirstOrd; OrderIdx < EndOrd; ++OrderIdx)
        {
            const std::size_t             EntryIdx = Filtered[OrderIdx];
            const ContentRepositoryEntry* Entry    = ThumbnailRepository.QueryEntryAt(EntryIdx);
            if (Entry == nullptr)
            {
                continue;
            }
            const Rectangle2D RowRect{ RepositoryArea.X, RepositoryArea.Y + static_cast<float>(OrderIdx) * 52.0f - RepositoryScrollY, RepositoryArea.Width, 48.0f };
            if (RowRect.Bottom() < RepositoryArea.Y || RowRect.Y > RepositoryArea.Bottom())
            {
                continue;
            }
            const bool Hovered  = RepositoryArea.Contains(Cursor) && RowRect.Contains(Cursor);
            const bool Selected = (SelectedContentIndex == EntryIdx);
            const bool IsMatCap = (Entry->IndexHeader.MatCapPresetMarker != 0u);
            Canvas.FillRectangle(RowRect, Selected ? SelectedFill : (Hovered ? HoverFill : IdleFill), 0.0f);
            Canvas.StrokeRectangle(RowRect, Selected ? SelStroke : IdleStroke, 0.0f, 1.0f);
            if (Selected)
            {
                Canvas.FillRectangle({ RowRect.X, RowRect.Y, 3.0f, RowRect.Height }, AppearanceColors.Accent.ToRgba8(), 0.0f);
            }

            const ThumbnailUvQuad TileUv = ThumbnailRepository.QueryTileUv(EntryIdx);
            const Rectangle2D     IconBox{ RowRect.X + 8.0f, RowRect.Y + 6.0f, 36.0f, 36.0f };
            if (TileUv.Valid)
            {
                Canvas.FillTexturedRectangle(IconBox, TileUv.TexturePointer, TileUv.UvMin, TileUv.UvMax, IsMatCap ? 18.0f : 8.0f);
            }

            const auto  EntryCat    = static_cast<ContentCategory>(Entry->IndexHeader.CategoryCode);
            const auto  EntryOrigin = static_cast<ContentOriginFilter>(Entry->IndexHeader.OriginCode);
            const char* OriginTag   = (EntryOrigin == ContentOriginFilter::Engine) ? "Engine" : ((EntryOrigin == ContentOriginFilter::Imported) ? "Imported" : "Project");
            char MetaLine[160] {};
            if (IsMatCap)
            {
                std::snprintf(
                    MetaLine,
                    sizeof(MetaLine),
                    "%s  ·  Studio MatCap #%u  ·  %s",
                    Entry->ContainerFormat.c_str(),
                    static_cast<unsigned>(Entry->IndexHeader.MatCapSlotOrdinal),
                    OriginTag);
            }
            else
            {
                const std::string_view CatTitle = ThumbnailSheetRepository::QueryCategoryTitle(EntryCat);
                std::snprintf(
                    MetaLine,
                    sizeof(MetaLine),
                    "%s  ·  %.*s  ·  %s",
                    Entry->ContainerFormat.c_str(),
                    static_cast<int>(CatTitle.size()),
                    CatTitle.data(),
                    OriginTag);
            }

            Canvas.Text({ RowRect.X + 54.0f, RowRect.Y + 10.0f }, 11.5f, TitleInk, Entry->DisplayTitle.c_str());
            Canvas.Text({ RowRect.X + 54.0f, RowRect.Y + 27.0f }, 9.2f, SubInk, MetaLine);

            LastContentHitboxes.push_back({ EntryIdx, RowRect });

            if (Hovered)
            {
                if (PointerInput.DoubleClicked)
                {
                    SelectedContentIndex = EntryIdx;
                    if (IsMatCap)
                    {
                        (void)ApplyMatCapEntryToSlot(EntryIdx);
                    }
                    else
                    {
                        (void)ActivateContentEntryAt(EntryIdx);
                    }
                }
                else if (PointerInput.Pressed)
                {
                    SelectedContentIndex = EntryIdx;
                    if (IsMatCap)
                    {
                        PotentialMatCapDrag = true;
                        DraggedMatCapIndex  = EntryIdx;
                        DragPressOrigin     = Cursor;
                    }
                    else
                    {
                        PotentialContentDrag = true;
                        DraggedContentIndex  = EntryIdx;
                        DragPressOrigin      = Cursor;
                    }
                }
            }
        }
    }
    else
    {
        constexpr float CellGap  = 10.0f;
        constexpr float CellH    = 134.0f;
        const uint32_t  Columns  = std::max(1u, static_cast<uint32_t>((RepositoryArea.Width + CellGap) / 136.0f));
        const float     CellW    = (RepositoryArea.Width - CellGap * static_cast<float>(Columns - 1u)) / static_cast<float>(Columns);
        const uint32_t  RowCount = static_cast<uint32_t>((Filtered.size() + Columns - 1u) / Columns);
        RepositoryScrollY        = std::min(RepositoryScrollY, std::max(0.0f, static_cast<float>(RowCount) * (CellH + CellGap) - RepositoryArea.Height));

        const uint32_t    FirstRow = static_cast<uint32_t>(std::max(0.0f, std::floor(RepositoryScrollY / (CellH + CellGap))));
        const uint32_t    VisRows  = static_cast<uint32_t>(std::ceil(RepositoryArea.Height / (CellH + CellGap))) + 2u;
        const std::size_t FirstOrd = std::min(Filtered.size(), static_cast<std::size_t>(FirstRow) * static_cast<std::size_t>(Columns));
        const std::size_t EndOrd   = std::min(Filtered.size(), FirstOrd + static_cast<std::size_t>(VisRows) * static_cast<std::size_t>(Columns));
        if (EndOrd > FirstOrd)
        {
            ThumbnailRepository.RequestVisibleTileStreaming(
                std::span<const std::size_t>(Filtered).subspan(FirstOrd, EndOrd - FirstOrd),
                StreamChannelThread);
        }

        for (std::size_t OrderIdx = FirstOrd; OrderIdx < EndOrd; ++OrderIdx)
        {
            const std::size_t             EntryIdx = Filtered[OrderIdx];
            const ContentRepositoryEntry* Entry    = ThumbnailRepository.QueryEntryAt(EntryIdx);
            if (Entry == nullptr)
            {
                continue;
            }
            const uint32_t    Col = static_cast<uint32_t>(OrderIdx) % Columns;
            const uint32_t    Row = static_cast<uint32_t>(OrderIdx) / Columns;
            const Rectangle2D CellRect{
                RepositoryArea.X + static_cast<float>(Col) * (CellW + CellGap),
                RepositoryArea.Y + static_cast<float>(Row) * (CellH + CellGap) - RepositoryScrollY,
                CellW,
                CellH,
            };
            if (CellRect.Bottom() < RepositoryArea.Y || CellRect.Y > RepositoryArea.Bottom())
            {
                continue;
            }

            const bool Selected = (SelectedContentIndex == EntryIdx);
            const bool Hovered  = RepositoryArea.Contains(Cursor) && CellRect.Contains(Cursor);
            const bool IsMatCap = (Entry->IndexHeader.MatCapPresetMarker != 0u);
            Canvas.FillRectangle(CellRect, Selected ? SelectedFill : (Hovered ? HoverFill : IdleFill), SectionRadius);
            Canvas.StrokeRectangle(CellRect, Selected ? SelStroke : IdleStroke, SectionRadius, Selected ? 1.25f : 1.0f);

            // Single textured quad sampled directly from pre-baked 1024x1024 ThumbnailSheet page
            const ThumbnailUvQuad TileUv = ThumbnailRepository.QueryTileUv(EntryIdx);
            const Rectangle2D     ThumbRect{ CellRect.Center().X - 31.0f, CellRect.Y + 12.0f, 62.0f, 62.0f };
            if (TileUv.Valid)
            {
                Canvas.FillTexturedRectangle(ThumbRect, TileUv.TexturePointer, TileUv.UvMin, TileUv.UvMax, IsMatCap ? 31.0f : 12.0f);
            }
            if (IsMatCap)
            {
                Canvas.StrokeCircle(ThumbRect.Center(), 31.0f, BlendRgba(AppearanceColors.StrokeStrong, AppearanceColors.Text, 0.22f), 1.0f);
            }

            Canvas.TextCentered({ CellRect.X + 5.0f, CellRect.Y + 82.0f, CellRect.Width - 10.0f, 16.0f }, 10.0f, TitleInk, Entry->DisplayTitle.c_str());

            const auto EntryCat    = static_cast<ContentCategory>(Entry->IndexHeader.CategoryCode);
            const auto EntryOrigin = static_cast<ContentOriginFilter>(Entry->IndexHeader.OriginCode);
            const char* OriginTag  = (EntryOrigin == ContentOriginFilter::Engine) ? "Engine" : ((EntryOrigin == ContentOriginFilter::Imported) ? "Imported" : "Project");
            char Sub[128] {};
            if (IsMatCap)
            {
                std::snprintf(Sub, sizeof(Sub), "MatCap #%u · Studio", static_cast<unsigned>(Entry->IndexHeader.MatCapSlotOrdinal));
            }
            else
            {
                const std::string_view CatTitle = ThumbnailSheetRepository::QueryCategoryTitle(EntryCat);
                std::snprintf(Sub, sizeof(Sub), "%.*s · %s", static_cast<int>(CatTitle.size()), CatTitle.data(), OriginTag);
            }
            Canvas.TextCentered({ CellRect.X + 5.0f, CellRect.Y + 102.0f, CellRect.Width - 10.0f, 14.0f }, 8.8f, SubInk, Sub);

            LastContentHitboxes.push_back({ EntryIdx, CellRect });

            if (Hovered)
            {
                if (PointerInput.DoubleClicked)
                {
                    SelectedContentIndex = EntryIdx;
                    if (IsMatCap)
                    {
                        (void)ApplyMatCapEntryToSlot(EntryIdx);
                    }
                    else
                    {
                        (void)ActivateContentEntryAt(EntryIdx);
                    }
                }
                else if (PointerInput.Pressed)
                {
                    SelectedContentIndex = EntryIdx;
                    if (IsMatCap)
                    {
                        PotentialMatCapDrag = true;
                        DraggedMatCapIndex  = EntryIdx;
                        DragPressOrigin     = Cursor;
                    }
                    else
                    {
                        PotentialContentDrag = true;
                        DraggedContentIndex  = EntryIdx;
                        DragPressOrigin      = Cursor;
                    }
                }
            }
        }
    }
    Canvas.PopClip();
}

void ContentBrowserPanel::RenderContentDetailsSidebar(
    PixelSpace&                       Canvas,
    Rectangle2D                       SidebarArea,
    const ContentBrowserPointerInput& PointerInput,
    const ControlColorSet&            AppearanceColors,
    float                             SectionRadius)
{
    Canvas.StrokeLine({ SidebarArea.X, SidebarArea.Y }, { SidebarArea.X, SidebarArea.Bottom() }, AppearanceColors.Divider.ToRgba8(), 1.0f);
    const Rectangle2D Inner{ SidebarArea.X + 18.0f, SidebarArea.Y + 6.0f, std::max(80.0f, SidebarArea.Width - 18.0f), SidebarArea.Height - 12.0f };
    Canvas.PushClip(Inner);

    const ColorRgba EyebrowInk = BlendRgba(AppearanceColors.Accent, AppearanceColors.TextDim, 0.48f);
    Canvas.Text({ Inner.X, Inner.Y }, 9.0f, EyebrowInk, "CONTENT DETAILS");

    if (Category == ContentCategory::Colours && ColourScope == ColourCollectionScope::Ramps)
    {
        if (const ColourSpace::ColourRampPresetEntry* Preset = CodexLibrary.QueryRampPresetAt(SelectedRampIndex))
        {
            const Rectangle2D PreviewRect { Inner.X, Inner.Y + 22.0f, Inner.Width, 64.0f };
            ConstructSmoothColourRampStrip(Canvas, PreviewRect, *Preset, 10.0f);

            Canvas.Text({ Inner.X, PreviewRect.Bottom() + 10.0f }, 13.0f, AppearanceColors.Text.ToRgba8(), Preset->DisplayTitle.c_str());
            const std::string Meta = Preset->SeriesTitle + " · " + std::to_string(Preset->Stops.size()) + " stops · ID: " + Preset->Identifier;
            Canvas.Text({ Inner.X, PreviewRect.Bottom() + 29.0f }, 9.4f, AppearanceColors.TextDim.ToRgba8(), Meta.c_str());

            float DotX = Inner.X + 8.0f;
            const float DotY = PreviewRect.Bottom() + 52.0f;
            for (const ColourSpace::ColourStop& Stop : Preset->Stops)
            {
                if (DotX + 10.0f > Inner.Right()) break;
                const auto Srgb = ColourSpace::ConvertLinearToSrgb8(Stop.LinearTint, ColourSpace::TransferCurveCategory::PureGamma22);
                Canvas.FillCircle({ DotX, DotY }, 7.0f, { Srgb.Red, Srgb.Green, Srgb.Blue, 255u });
                Canvas.StrokeCircle({ DotX, DotY }, 7.0f, AppearanceColors.StrokeStrong.ToRgba8(), 1.0f);
                DotX += 18.0f;
            }

            const Point2D Cursor { PointerInput.CursorX, PointerInput.CursorY };
            if (PreviewRect.Contains(Cursor))
            {
                if (PointerInput.DoubleClicked)
                {
                    (void)ApplyRampPresetToSlot(SelectedRampIndex);
                }
                else if (PointerInput.Pressed)
                {
                    PotentialRampDrag = true;
                    DraggedRampIndex  = SelectedRampIndex;
                    DragPressOrigin   = Cursor;
                }
            }

            std::string TargetLabel = "Active colour ramp slot";
            for (const ColourRampSlotRegistration& Slot : RegisteredRampSlots)
            {
                if (Slot.SlotIdentifier == FocusedRampSlotId)
                {
                    TargetLabel = Slot.DisplayTitle;
                    break;
                }
            }
            if (TargetLabel == "Active colour ramp slot" && !RegisteredRampSlots.empty())
            {
                TargetLabel = RegisteredRampSlots.front().DisplayTitle;
            }

            const std::string TargetSummary = "Target: " + TargetLabel + "  ·  .ColourRamp";
            Canvas.Text({ Inner.X, DotY + 18.0f }, 9.5f, AppearanceColors.TextDim.ToRgba8(), TargetSummary.c_str());

            const std::string ApplyBtnText = "Apply Ramp to " + TargetLabel;
            if (ConstructCapsuleControl(
                    Canvas,
                    { Inner.X, DotY + 38.0f, Inner.Width, 28.0f },
                    ApplyBtnText.c_str(),
                    false,
                    PointerInput,
                    AppearanceColors,
                    10.0f,
                    true))
            {
                (void)ApplyRampPresetToSlot(SelectedRampIndex);
            }
        }
    }
    else if (Category == ContentCategory::Colours)
    {
        if (const ColourSwatchEntry* Entry = CodexLibrary.QueryEntryAt(SelectedColourIndex))
        {
            const float             TileH  = std::clamp(Inner.Height - 96.0f, 84.0f, 268.0f);
            const float             TileR  = std::min(20.0f, SectionRadius + 4.0f);
            const Rectangle2D       TileRect{ Inner.X, Inner.Y + 20.0f, Inner.Width, TileH };
            const ColourContrastInk Ink = ColourSwatchBrowserView::QueryContrastInk(Entry->FillColour);

            Canvas.FillRectangle(TileRect, Entry->FillColour, TileR);
            Canvas.StrokeRectangle(TileRect, Ink.BorderInk, TileR, 1.0f);

            const auto [HeadingLine1, HeadingLine2] = SplitUppercaseTileHeading(Entry->AliasName);
            const float HeadingSize = (TileH < 130.0f) ? 15.0f : 22.0f;
            Canvas.Text({ TileRect.X + 16.0f, TileRect.Y + 12.0f }, HeadingSize, Ink.PrimaryInk, HeadingLine1.c_str());
            if (!HeadingLine2.empty() && TileH >= 110.0f)
            {
                Canvas.Text({ TileRect.X + 16.0f, TileRect.Y + 14.0f + HeadingSize + 4.0f }, HeadingSize, Ink.PrimaryInk, HeadingLine2.c_str());
            }

            const std::string HexLine  = "HEX: " + Entry->HexUpper;
            const std::string RgbLine  = "RGB: " + ColourSwatchBrowserView::FormatRgbTriplet(Entry->FillColour);
            const std::string CmykLine = "CMYK: " + ColourSwatchBrowserView::FormatCmykQuadruplet(Entry->CmykPercent);

            if (TileH >= 130.0f)
            {
                Canvas.Text({ TileRect.X + 16.0f, TileRect.Bottom() - 64.0f }, 11.5f, Ink.PrimaryInk, HexLine.c_str());
                Canvas.Text({ TileRect.X + 16.0f, TileRect.Bottom() - 45.0f }, 11.5f, Ink.PrimaryInk, RgbLine.c_str());
                Canvas.Text({ TileRect.X + 16.0f, TileRect.Bottom() - 26.0f }, 11.5f, Ink.PrimaryInk, CmykLine.c_str());
            }
            else
            {
                const std::string CompactSpec = Entry->HexUpper + " · RGB " + ColourSwatchBrowserView::FormatRgbTriplet(Entry->FillColour);
                Canvas.Text({ TileRect.X + 16.0f, TileRect.Bottom() - 26.0f }, 10.5f, Ink.PrimaryInk, CompactSpec.c_str());
            }

            const Point2D Cursor{ PointerInput.CursorX, PointerInput.CursorY };
            if (TileRect.Contains(Cursor))
            {
                if (PointerInput.DoubleClicked)
                {
                    (void)ApplyColourIndexToSlot(SelectedColourIndex);
                }
                else if (PointerInput.Pressed)
                {
                    PotentialColourDrag = true;
                    DraggedColourIndex  = SelectedColourIndex;
                    DragPressOrigin     = Cursor;
                }
            }

            std::string TargetLabel = "Active colour slot";
            for (const ColourSlotRegistration& Slot : RegisteredSlots)
            {
                if (Slot.SlotIdentifier == FocusedSlotId)
                {
                    TargetLabel = Slot.DisplayTitle;
                    break;
                }
            }
            if (TargetLabel == "Active colour slot" && !RegisteredSlots.empty())
            {
                TargetLabel = RegisteredSlots.front().DisplayTitle;
            }

            const std::string TargetSummary = "Target: " + TargetLabel + "  ·  .ColourSwatch";
            Canvas.Text({ Inner.X, TileRect.Bottom() + 9.0f }, 9.5f, AppearanceColors.TextDim.ToRgba8(), TargetSummary.c_str());

            const std::string ApplyBtnText = "Apply to " + TargetLabel;
            if (ConstructCapsuleControl(
                    Canvas,
                    { Inner.X, TileRect.Bottom() + 29.0f, Inner.Width, 28.0f },
                    ApplyBtnText.c_str(),
                    false,
                    PointerInput,
                    AppearanceColors,
                    10.2f,
                    true))
            {
                (void)ApplyColourIndexToSlot(SelectedColourIndex);
            }
        }
    }
    else
    {
        if (const ContentRepositoryEntry* Entry = ThumbnailRepository.QueryEntryAt(SelectedContentIndex))
        {
            const bool IsMatCap = (Entry->IndexHeader.MatCapPresetMarker != 0u);
            Canvas.Text({ Inner.X, Inner.Y + 20.0f }, 15.0f, AppearanceColors.Text.ToRgba8(), Entry->DisplayTitle.c_str());

            const float       PreviewH = std::clamp(Inner.Height - 134.0f, 72.0f, 148.0f);
            const Rectangle2D PreviewBox{ Inner.X, Inner.Y + 44.0f, Inner.Width, PreviewH };
            Canvas.FillRectangle(PreviewBox, AppearanceColors.SectionSurface.ToRgba8(), SectionRadius);
            Canvas.StrokeRectangle(PreviewBox, AppearanceColors.Stroke.ToRgba8(), SectionRadius, 1.0f);

            const ThumbnailUvQuad TileUv = ThumbnailRepository.QueryTileUv(SelectedContentIndex);
            if (TileUv.Valid)
            {
                const float       SphereS = std::clamp(PreviewH - 22.0f, 48.0f, 108.0f);
                const Rectangle2D BigThumb{ PreviewBox.Center().X - SphereS * 0.5f, PreviewBox.Center().Y - SphereS * 0.5f, SphereS, SphereS };
                Canvas.FillTexturedRectangle(BigThumb, TileUv.TexturePointer, TileUv.UvMin, TileUv.UvMax, IsMatCap ? SphereS * 0.5f : 16.0f);
                if (IsMatCap)
                {
                    Canvas.StrokeCircle(BigThumb.Center(), SphereS * 0.5f, BlendRgba(AppearanceColors.StrokeStrong, AppearanceColors.Text, 0.25f), 1.0f);
                }
            }

            const Point2D Cursor{ PointerInput.CursorX, PointerInput.CursorY };
            if (PreviewBox.Contains(Cursor))
            {
                if (IsMatCap)
                {
                    if (PointerInput.DoubleClicked)
                    {
                        (void)ApplyMatCapEntryToSlot(SelectedContentIndex);
                    }
                    else if (PointerInput.Pressed)
                    {
                        PotentialMatCapDrag = true;
                        DraggedMatCapIndex  = SelectedContentIndex;
                        DragPressOrigin     = Cursor;
                    }
                }
                else
                {
                    if (PointerInput.DoubleClicked)
                    {
                        (void)ActivateContentEntryAt(SelectedContentIndex);
                    }
                    else if (PointerInput.Pressed)
                    {
                        PotentialContentDrag = true;
                        DraggedContentIndex  = SelectedContentIndex;
                        DragPressOrigin      = Cursor;
                    }
                }
            }

            const auto  EntryCat    = static_cast<ContentCategory>(Entry->IndexHeader.CategoryCode);
            const auto  EntryOrigin = static_cast<ContentOriginFilter>(Entry->IndexHeader.OriginCode);
            const char* OriginName  = (EntryOrigin == ContentOriginFilter::Engine) ? "EngineContent (Read-Only)" : ((EntryOrigin == ContentOriginFilter::Imported) ? "Imported (.Space)" : "Project Content");

            const std::string FormatLine = IsMatCap
                                               ? ("Studio MatCap #" + std::to_string(Entry->IndexHeader.MatCapSlotOrdinal) + "  (" + Entry->ContainerFormat + ")")
                                               : ("Container: " + Entry->ContainerFormat + "  (" + ThumbnailSheetRepository::QueryCategoryTitle(EntryCat) + ")");
            const std::string OriginLine = std::string("Origin: ") + OriginName;
            const std::string SheetLine  = "Sheet Page #" + std::to_string(Entry->IndexHeader.SheetPageOrdinal) +
                                           " · Tile (" + std::to_string(Entry->IndexHeader.TileColumn) + ", " +
                                           std::to_string(Entry->IndexHeader.TileRow) + ") · 64B Index";

            Canvas.Text({ Inner.X, PreviewBox.Bottom() + 10.0f }, 9.8f, BlendRgba(AppearanceColors.Text, AppearanceColors.Accent, 0.25f), FormatLine.c_str());
            Canvas.Text({ Inner.X, PreviewBox.Bottom() + 26.0f }, 9.2f, AppearanceColors.TextDim.ToRgba8(), OriginLine.c_str());
            if (Inner.Height >= 220.0f)
            {
                Canvas.Text({ Inner.X, PreviewBox.Bottom() + 42.0f }, 9.0f, AppearanceColors.TextFaint.ToRgba8(), SheetLine.c_str());
            }

            const float BtnY = (Inner.Height >= 220.0f) ? (PreviewBox.Bottom() + 62.0f) : (PreviewBox.Bottom() + 44.0f);
            if (IsMatCap)
            {
                if (ConstructCapsuleControl(
                        Canvas,
                        { Inner.X, BtnY, Inner.Width, 28.0f },
                        "Apply MatCap to Surface",
                        false,
                        PointerInput,
                        AppearanceColors,
                        10.2f,
                        true))
                {
                    (void)ApplyMatCapEntryToSlot(SelectedContentIndex);
                }
            }
            else if (ContentActivationCallback &&
                ConstructCapsuleControl(
                    Canvas,
                    { Inner.X, BtnY, Inner.Width, 28.0f },
                    "Open in Workspace",
                    false,
                    PointerInput,
                    AppearanceColors,
                    10.2f,
                    true))
            {
                (void)ActivateContentEntryAt(SelectedContentIndex);
            }
        }
    }

    Canvas.PopClip();
}

void ContentBrowserPanel::RenderWithInput(
    PixelSpace&                       Canvas,
    Rectangle2D                       ViewportLogicalBounds,
    const ContentBrowserPointerInput& PointerInput,
    double                            DeltaSeconds)
{
    const double SafeDt = DeltaSeconds > 0.0 ? DeltaSeconds : (1.0 / 60.0);
    if (!ShelfDragContact)
    {
        (void)ShelfSpring.Integrate(SafeDt);
    }
    if (SearchEditor.Active)
    {
        SearchEditor.BlinkPhase = std::fmod(SearchEditor.BlinkPhase + static_cast<float>(SafeDt), ControlMetrics::CaretBlinkSeconds);
    }

    const ControlColorSet AppearanceColors = ResolveActiveColorSet();
    const float           SectionRadius    = ResolveCornerRadius();
    const Point2D         Cursor{ PointerInput.CursorX, PointerInput.CursorY };

    // Unified 3-detent touch-like mouse drag from bottom notch + empty top header drag strip (6px deadzone, 1:1 elastic follow, flick settle)
    const bool DraggingAssetNow = DraggingColour || DraggingColourRamp || DraggingMatCap || DraggingContentEntry;
    if (!ShelfDragContact && PointerInput.Pressed && !DraggingAssetNow)
    {
        const float PreProgress = std::clamp(static_cast<float>(ShelfSpring.Axis(ShelfAxis).Current), 0.0f, 1.0f);
        const float PreDrawerH  = std::round(ViewportLogicalBounds.Height * PreProgress);
        const Rectangle2D PreNotchBounds = QueryNotchTabBounds(ViewportLogicalBounds);
        const bool OverPreNotch = PreNotchBounds.Contains(Cursor);

        bool OverEmptyHeaderStrip = false;
        if (!OverPreNotch && PreDrawerH > 24.0f)
        {
            const Rectangle2D HeaderStrip {
                ViewportLogicalBounds.X,
                ViewportLogicalBounds.Bottom() - PreDrawerH,
                ViewportLogicalBounds.Width,
                std::min(PreDrawerH, 54.0f),
            };
            if (HeaderStrip.Contains(Cursor))
            {
                bool OverInteractiveHeader = false;
                for (uint32_t Idx = 0u; Idx < LastHeaderInteractiveCount; ++Idx)
                {
                    if (LastHeaderInteractiveBounds[Idx].Contains(Cursor))
                    {
                        OverInteractiveHeader = true;
                        break;
                    }
                }
                OverEmptyHeaderStrip = !OverInteractiveHeader;
            }
        }

        if (OverPreNotch || OverEmptyHeaderStrip)
        {
            ShelfDragContact          = true;
            ShelfDragFromNotch        = OverPreNotch;
            ShelfDragExceededDeadzone = false;
            ShelfDragStartCursorY     = Cursor.Y;
            ShelfDragPreviousCursorY  = Cursor.Y;
            ShelfDragStartRatio       = PreProgress;
            ShelfDragStartExtent      = TargetExtent;
            ShelfDragDuration         = 0.0;
            ShelfDragRatePxPerSec     = 0.0;
            ShelfSpring.Axis(ShelfAxis).ConfigurePosition(static_cast<double>(PreProgress));
        }
    }

    if (ShelfDragContact)
    {
        ShelfDragDuration += SafeDt;
        if (SafeDt > 1.0e-5)
        {
            // Positive rate = dragging UP (opening the bottom drawer)
            ShelfDragRatePxPerSec = 0.60 * ShelfDragRatePxPerSec +
                                    0.40 * (static_cast<double>(ShelfDragPreviousCursorY - Cursor.Y) / SafeDt);
        }

        const float DragDeltaY = ShelfDragStartCursorY - Cursor.Y;
        ShelfDragExceededDeadzone = ShelfDragExceededDeadzone || (std::fabs(DragDeltaY) > 6.0f);

        if (ShelfDragExceededDeadzone)
        {
            const double FullRatio = static_cast<double>(TargetRatioForExtent(ContentShelfExtent::FullHeight, ColourMatCapLocked));
            const double RawRatio  = static_cast<double>(ShelfDragStartRatio) +
                                     static_cast<double>(DragDeltaY) / std::max(1.0, static_cast<double>(ViewportLogicalBounds.Height));
            const double Clamped   = std::clamp(EvaluateElasticClamp(RawRatio, 0.0, FullRatio, 0.05), 0.0, 0.99);
            ShelfSpring.Axis(ShelfAxis).ConfigurePosition(Clamped);
        }

        ShelfDragPreviousCursorY = Cursor.Y;

        if (PointerInput.Released || !PointerInput.HeldDown)
        {
            const bool IsShortTap = !ShelfDragExceededDeadzone && ShelfDragDuration <= 0.350;
            if (IsShortTap)
            {
                if (ShelfDragFromNotch)
                {
                    ConfigureShelfExtent(
                        ShelfDragStartExtent == ContentShelfExtent::Closed
                            ? (ColourMatCapLocked ? ContentShelfExtent::SplitHalf : ContentShelfExtent::FullHeight)
                            : ContentShelfExtent::Closed,
                        false);
                }
                else
                {
                    ConfigureShelfExtent(ShelfDragStartExtent, false);
                }
            }
            else
            {
                const float FullRatio = TargetRatioForExtent(ContentShelfExtent::FullHeight, ColourMatCapLocked);
                const float CurrentR  = std::clamp(static_cast<float>(ShelfSpring.Axis(ShelfAxis).Current), 0.0f, 1.0f);
                const float NormProg  = std::clamp(CurrentR / std::max(0.01f, FullRatio), 0.0f, 1.0f);
                const DrawerDetentStop StartStop =
                    (ShelfDragStartExtent == ContentShelfExtent::FullHeight)
                        ? DrawerDetentStop::Full
                        : ((ShelfDragStartExtent == ContentShelfExtent::SplitHalf)
                               ? DrawerDetentStop::Half
                               : DrawerDetentStop::Closed);
                const DrawerDetentStop ResolvedStop =
                    ResolveDrawerDetentOnRelease(NormProg, ShelfDragRatePxPerSec, 1.0f, StartStop);
                const ContentShelfExtent NextExtent =
                    (ResolvedStop == DrawerDetentStop::Full)
                        ? ContentShelfExtent::FullHeight
                        : ((ResolvedStop == DrawerDetentStop::Half)
                               ? ContentShelfExtent::SplitHalf
                               : ContentShelfExtent::Closed);
                ConfigureShelfExtent(NextExtent, false);
            }
        }
    }

    ContentBrowserPointerInput DrawerPointerInput = PointerInput;
    if (ShelfDragContact && ShelfDragExceededDeadzone)
    {
        DrawerPointerInput.Pressed       = false;
        DrawerPointerInput.HeldDown      = false;
        DrawerPointerInput.Released      = false;
        DrawerPointerInput.DoubleClicked = false;
    }

    const float Progress       = std::clamp(static_cast<float>(ShelfSpring.Axis(ShelfAxis).Current), 0.0f, 1.0f);
    const float DrawerH        = std::round(ViewportLogicalBounds.Height * Progress);
    const float VisibleBottomY = (DrawerH > 2.0f) ? (ViewportLogicalBounds.Bottom() - DrawerH) : ViewportLogicalBounds.Bottom();

    if (PotentialColourDrag && PointerInput.HeldDown && !DraggingColour)
    {
        const float Dx = Cursor.X - DragPressOrigin.X;
        const float Dy = Cursor.Y - DragPressOrigin.Y;
        if (std::hypot(Dx, Dy) > 5.0f)
        {
            DraggingColour = true;
            if (TargetExtent == ContentShelfExtent::FullHeight)
            {
                ConfigureShelfExtent(ContentShelfExtent::SplitHalf, false);
            }
        }
    }

    if (PotentialRampDrag && PointerInput.HeldDown && !DraggingColourRamp)
    {
        const float Dx = Cursor.X - DragPressOrigin.X;
        const float Dy = Cursor.Y - DragPressOrigin.Y;
        if (std::hypot(Dx, Dy) > 5.0f)
        {
            DraggingColourRamp = true;
            if (TargetExtent == ContentShelfExtent::FullHeight)
            {
                ConfigureShelfExtent(ContentShelfExtent::SplitHalf, false);
            }
        }
    }

    if (PotentialMatCapDrag && PointerInput.HeldDown && !DraggingMatCap)
    {
        const float Dx = Cursor.X - DragPressOrigin.X;
        const float Dy = Cursor.Y - DragPressOrigin.Y;
        if (std::hypot(Dx, Dy) > 5.0f)
        {
            DraggingMatCap = true;
            if (TargetExtent == ContentShelfExtent::FullHeight)
            {
                ConfigureShelfExtent(ContentShelfExtent::SplitHalf, false);
            }
        }
    }

    if (PotentialContentDrag && PointerInput.HeldDown && !DraggingContentEntry)
    {
        const float Dx = Cursor.X - DragPressOrigin.X;
        const float Dy = Cursor.Y - DragPressOrigin.Y;
        if (std::hypot(Dx, Dy) > 5.0f)
        {
            DraggingContentEntry = true;
            if (TargetExtent == ContentShelfExtent::FullHeight)
            {
                ConfigureShelfExtent(ContentShelfExtent::SplitHalf, false);
            }
        }
    }

    if (PointerInput.Released)
    {
        if (DraggingColour && Cursor.Y < VisibleBottomY)
        {
            for (const ColourSlotRegistration& Slot : RegisteredSlots)
            {
                if (Slot.ScreenBounds.Width > 1.0f &&
                    Slot.ScreenBounds.Height > 1.0f &&
                    Slot.ScreenBounds.Y < VisibleBottomY &&
                    Slot.ScreenBounds.Contains(Cursor))
                {
                    (void)ApplyColourIndexToSlot(DraggedColourIndex, Slot.SlotIdentifier, Cursor);
                    break;
                }
            }
        }
        if (DraggingColourRamp && Cursor.Y < VisibleBottomY)
        {
            for (const ColourRampSlotRegistration& Slot : RegisteredRampSlots)
            {
                if (Slot.ScreenBounds.Width > 1.0f &&
                    Slot.ScreenBounds.Height > 1.0f &&
                    Slot.ScreenBounds.Y < VisibleBottomY &&
                    Slot.ScreenBounds.Contains(Cursor))
                {
                    (void)ApplyRampPresetToSlot(DraggedRampIndex, Slot.SlotIdentifier, Cursor);
                    break;
                }
            }
        }
        if (DraggingMatCap && Cursor.Y < VisibleBottomY)
        {
            for (const MatCapSlotRegistration& Slot : RegisteredMatCapSlots)
            {
                if (Slot.ScreenBounds.Width > 1.0f &&
                    Slot.ScreenBounds.Height > 1.0f &&
                    Slot.ScreenBounds.Y < VisibleBottomY &&
                    Slot.ScreenBounds.Contains(Cursor))
                {
                    (void)ApplyMatCapEntryToSlot(DraggedMatCapIndex, Slot.SlotIdentifier);
                    break;
                }
            }
        }
        if (DraggingContentEntry && Cursor.Y < VisibleBottomY)
        {
            if (const ContentRepositoryEntry* Dragged = ThumbnailRepository.QueryEntryAt(DraggedContentIndex))
            {
                const auto DragCat = static_cast<ContentCategory>(Dragged->IndexHeader.CategoryCode);
                for (const ContentDropZoneRegistration& Zone : RegisteredDropZones)
                {
                    const bool Accepted =
                        (Zone.AcceptedCategory == ContentCategory::All) || (Zone.AcceptedCategory == DragCat);
                    if (Accepted &&
                        Zone.ScreenBounds.Width > 1.0f &&
                        Zone.ScreenBounds.Height > 1.0f &&
                        Zone.ScreenBounds.Y < VisibleBottomY &&
                        Zone.ScreenBounds.Contains(Cursor))
                    {
                        (void)ApplyContentEntryToDropZone(DraggedContentIndex, Zone.SlotIdentifier, Cursor);
                        break;
                    }
                }
            }
        }
        PotentialColourDrag  = false;
        DraggingColour       = false;
        PotentialRampDrag    = false;
        DraggingColourRamp   = false;
        PotentialMatCapDrag  = false;
        DraggingMatCap       = false;
        PotentialContentDrag = false;
        DraggingContentEntry = false;
    }

    if (PointerInput.Pressed && !QueryBlocksUnderlyingWorkspace() && Cursor.Y < VisibleBottomY)
    {
        for (const ColourSlotRegistration& Slot : RegisteredSlots)
        {
            if (Slot.ScreenBounds.Width > 1.0f &&
                Slot.ScreenBounds.Height > 1.0f &&
                Slot.ScreenBounds.Y < VisibleBottomY &&
                Slot.ScreenBounds.Contains(Cursor))
            {
                FocusedSlotId = Slot.SlotIdentifier;
                break;
            }
        }
    }

    RenderColourSlotHighlights(Canvas, Cursor, VisibleBottomY, AppearanceColors);
    RenderColourRampSlotHighlights(Canvas, Cursor, VisibleBottomY, AppearanceColors);
    RenderMatCapSlotHighlights(Canvas, Cursor, VisibleBottomY, AppearanceColors);
    RenderContentDropZoneHighlights(Canvas, Cursor, VisibleBottomY, AppearanceColors);

    const Rectangle2D NotchBounds = QueryNotchTabBounds(ViewportLogicalBounds);
    const bool        NotchHover  = NotchBounds.Contains(Cursor) || ShelfDragContact;

    RenderBottomNotchHandle(Canvas, NotchBounds, NotchHover, AppearanceColors);

    if (DrawerH <= 2.0f)
    {
        LastSearchBounds           = {};
        LastHeaderInteractiveCount = 0u;
        if (DraggingColour)
        {
            if (const ColourSwatchEntry* Dragged = CodexLibrary.QueryEntryAt(DraggedColourIndex))
            {
                Canvas.FillCircle(Cursor, 14.0f, Dragged->FillColour);
                Canvas.StrokeCircle(Cursor, 14.0f, AppearanceColors.Text.ToRgba8(), 2.0f);
            }
        }
        if (DraggingColourRamp)
        {
            if (const ColourSpace::ColourRampPresetEntry* DraggedRamp = CodexLibrary.QueryRampPresetAt(DraggedRampIndex))
            {
                const Rectangle2D GhostRect { Cursor.X - 64.0f, Cursor.Y - 18.0f, 128.0f, 36.0f };
                Canvas.FillRectangle(GhostRect, AppearanceColors.Raised.ToRgba8(), 8.0f);
                ConstructSmoothColourRampStrip(Canvas, { GhostRect.X + 4.0f, GhostRect.Y + 4.0f, GhostRect.Width - 8.0f, 18.0f }, *DraggedRamp, 4.0f);
                Canvas.TextCentered({ GhostRect.X + 4.0f, GhostRect.Y + 23.0f, GhostRect.Width - 8.0f, 11.0f }, 8.5f, AppearanceColors.Text.ToRgba8(), DraggedRamp->DisplayTitle.c_str());
                Canvas.StrokeRectangle(GhostRect, AppearanceColors.Accent.ToRgba8(), 8.0f, 1.8f);
            }
        }
        if (DraggingMatCap)
        {
            const ThumbnailUvQuad DragUv = ThumbnailRepository.QueryTileUv(DraggedMatCapIndex);
            if (DragUv.Valid)
            {
                Canvas.FillTexturedRectangle({ Cursor.X - 18.0f, Cursor.Y - 18.0f, 36.0f, 36.0f }, DragUv.TexturePointer, DragUv.UvMin, DragUv.UvMax, 18.0f);
                Canvas.StrokeCircle(Cursor, 18.5f, AppearanceColors.Accent.ToRgba8(), 2.0f);
            }
        }
        if (DraggingContentEntry)
        {
            if (const ContentRepositoryEntry* Dragged = ThumbnailRepository.QueryEntryAt(DraggedContentIndex))
            {
                const Rectangle2D TagRect{ Cursor.X - 18.0f, Cursor.Y - 18.0f, 152.0f, 36.0f };
                Canvas.FillRectangle(TagRect, AppearanceColors.Raised.ToRgba8(), 10.0f);
                Canvas.StrokeRectangle(TagRect, AppearanceColors.Accent.ToRgba8(), 10.0f, 1.8f);
                const ThumbnailUvQuad DragUv = ThumbnailRepository.QueryTileUv(DraggedContentIndex);
                if (DragUv.Valid)
                {
                    Canvas.FillTexturedRectangle({ TagRect.X + 4.0f, TagRect.Y + 4.0f, 28.0f, 28.0f }, DragUv.TexturePointer, DragUv.UvMin, DragUv.UvMax, 6.0f);
                }
                Canvas.Text({ TagRect.X + 38.0f, TagRect.Y + 11.0f }, 9.8f, AppearanceColors.Text.ToRgba8(), Dragged->DisplayTitle.c_str());
            }
        }
        return;
    }

    const Rectangle2D DrawerRect{
        ViewportLogicalBounds.X,
        ViewportLogicalBounds.Bottom() - DrawerH,
        ViewportLogicalBounds.Width,
        DrawerH,
    };

    Canvas.PushClip(DrawerRect);

    ColorQuad DrawerSurface = ColorQuad::Blend(AppearanceColors.Panel, AppearanceColors.TabBackground, AppearanceColors.LightSurface ? 0.08f : 0.18f);
    DrawerSurface.Alpha     = 0.985f;
    Canvas.FillRectangle(DrawerRect, DrawerSurface.ToRgba8(), 0.0f);
    Canvas.StrokeLine({ DrawerRect.X, DrawerRect.Y }, { DrawerRect.Right(), DrawerRect.Y }, AppearanceColors.StrokeStrong.ToRgba8(), 1.0f);

    const float     PadX       = 24.0f;
    float           CurY       = DrawerRect.Y + 14.0f;
    const ColorRgba EyebrowInk = BlendRgba(AppearanceColors.Accent, AppearanceColors.TextDim, 0.45f);

    // 1. Project Zero Header Bar (AssetPanel.jsx): CONTENT / LIBRARY + ContentBrowser + N items badge + Workspace Switcher + Action Pills
    const std::string Eyebrow = ColourMatCapLocked
                                    ? std::string("UV PALETTE  \xC2\xB7  COLOURS & MATCAP MATERIALS")
                                    : std::string("CONTENT / LIBRARY");
    WorkspaceAppearance::ConstructWeightedText(Canvas, FontWeightClass::SemiBold, { DrawerRect.X + PadX, CurY }, 8.5f, EyebrowInk, Eyebrow.c_str());
    WorkspaceAppearance::ConstructWeightedText(Canvas, FontWeightClass::SemiBold, { DrawerRect.X + PadX, CurY + 12.0f }, 20.5f, AppearanceColors.Text.ToRgba8(), "ContentBrowser");

    // Count badge next to ContentBrowser title (starting >= 238px from left so HeaderGrab at X=120 remains unobstructed)
    const std::size_t TotalLibraryItems = ThumbnailRepository.QueryFilteredEntries(
        ActiveWorkspace, ContentCategory::All, ContentOriginFilter::All, {}, ColourMatCapLocked).size() +
        CodexLibrary.QueryEntries().size();
    char TotalBadgeBuf[36]{};
    std::snprintf(TotalBadgeBuf, sizeof(TotalBadgeBuf), "%zu items", TotalLibraryItems);
    const float CountBadgeW = Canvas.MeasureTextWidth(9.2f, TotalBadgeBuf) + 18.0f;
    const Rectangle2D CountBadgeRect { DrawerRect.X + 206.0f, CurY + 11.0f, CountBadgeW, 22.0f };
    Canvas.FillRectangle(CountBadgeRect, AppearanceColors.Inset.ToRgba8(), 11.0f);
    Canvas.StrokeRectangle(CountBadgeRect, AppearanceColors.Stroke.ToRgba8(), 11.0f, 1.0f);
    Canvas.TextCentered(CountBadgeRect, 9.2f, AppearanceColors.TextDim.ToRgba8(), TotalBadgeBuf);

    LastHeaderInteractiveCount = 0u;
    if (ColourMatCapLocked)
    {
        const Rectangle2D LockBadge{ CountBadgeRect.Right() + 10.0f, CurY + 9.0f, 138.0f, 25.0f };
        Canvas.FillRectangle(LockBadge, BlendRgba(AppearanceColors.Selected, AppearanceColors.Accent, 0.20f), 12.5f);
        Canvas.StrokeRectangle(LockBadge, BlendRgba(AppearanceColors.StrokeStrong, AppearanceColors.Accent, 0.55f), 12.5f, 1.0f);
        Canvas.TextCentered(LockBadge, 9.2f, AppearanceColors.Text.ToRgba8(), "Colours & MatCap");
    }
    else
    {
        constexpr std::array<std::pair<WorkspaceCategory, const char*>, 5> QuickWorkspaces = {{
            { WorkspaceCategory::SceneWorld, "Scene"      },
            { WorkspaceCategory::UV,         "UV"         },
            { WorkspaceCategory::Material,   "Material"   },
            { WorkspaceCategory::Simulation, "Simulation" },
            { WorkspaceCategory::Audio,      "Audio"      },
        }};
        float WsTotalW = 6.0f;
        for (std::size_t Idx = 0u; Idx < QuickWorkspaces.size(); ++Idx)
        {
            WsTotalW += std::max(46.0f, Canvas.MeasureTextWidth(9.0f, QuickWorkspaces[Idx].second) + 14.0f);
            if (Idx + 1u < QuickWorkspaces.size())
            {
                WsTotalW += 2.0f;
            }
        }
        const Rectangle2D WsTrack{ CountBadgeRect.Right() + 12.0f, CurY + 7.0f, WsTotalW, 27.0f };
        if (WsTrack.Right() < DrawerRect.Right() - 470.0f)
        {
            LastHeaderInteractiveBounds[LastHeaderInteractiveCount++] = WsTrack;
            ConstructSegmentedTrack(Canvas, WsTrack, AppearanceColors);
            float WsX = WsTrack.X + 3.0f;
            for (const auto& [WsKind, WsLabel] : QuickWorkspaces)
            {
                const float SegmentW = std::max(46.0f, Canvas.MeasureTextWidth(9.0f, WsLabel) + 14.0f);
                if (ConstructSegmentedOption(Canvas, { WsX, WsTrack.Y + 3.0f, SegmentW, 21.0f }, WsLabel, ActiveWorkspace == WsKind, DrawerPointerInput, AppearanceColors, 9.0f))
                {
                    ConfigureWorkspaceDomain(WsKind);
                }
                WsX += SegmentW + 2.0f;
            }
        }
    }

    float RightBtnX = DrawerRect.Right() - PadX;
    RightBtnX -= 30.0f;
    const Rectangle2D CloseBtnRect { RightBtnX, CurY + 4.0f, 30.0f, 28.0f };
    LastHeaderInteractiveBounds[LastHeaderInteractiveCount++] = CloseBtnRect;
    if (ConstructCapsuleControl(
            Canvas,
            CloseBtnRect,
            "",
            false,
            DrawerPointerInput,
            AppearanceColors,
            10.0f,
            false,
            ControlIcon::CloseCross))
    {
        ConfigureShelfExtent(ContentShelfExtent::Closed, false);
    }

    RightBtnX -= 76.0f;
    const Rectangle2D SplitBtnRect { RightBtnX, CurY + 4.0f, 70.0f, 28.0f };
    LastHeaderInteractiveBounds[LastHeaderInteractiveCount++] = SplitBtnRect;
    const bool InSplit = (TargetExtent == ContentShelfExtent::SplitHalf);
    if (ConstructCapsuleControl(
            Canvas,
            SplitBtnRect,
            InSplit ? "Full" : "Split",
            InSplit,
            DrawerPointerInput,
            AppearanceColors,
            9.5f,
            false,
            ControlIcon::LayoutSplit))
    {
        ConfigureShelfExtent(InSplit ? ContentShelfExtent::FullHeight : ContentShelfExtent::SplitHalf, false);
    }

    // Primary light Project Zero pill: Import files (toggles Import Destination policy / notifies intake)
    RightBtnX -= 104.0f;
    const Rectangle2D ImportBtnRect { RightBtnX, CurY + 4.0f, 98.0f, 28.0f };
    LastHeaderInteractiveBounds[LastHeaderInteractiveCount++] = ImportBtnRect;
    const bool ScratchMode = (ThumbnailRepository.QueryImportPolicy().Mode == ImportDestinationMode::ScratchTempFolder);
    if (ConstructCapsuleControl(
            Canvas,
            ImportBtnRect,
            ScratchMode ? "Import: Temp" : "Import files",
            false,
            DrawerPointerInput,
            AppearanceColors,
            9.5f,
            true))
    {
        ImportIntakeConfiguration NextPolicy = ThumbnailRepository.QueryImportPolicy();
        NextPolicy.Mode = ScratchMode ? ImportDestinationMode::ProjectImportedFolder : ImportDestinationMode::ScratchTempFolder;
        ThumbnailRepository.ConfigureImportPolicy(NextPolicy);
        StatusMessage = ScratchMode
                            ? "Import destination -> Projects/<Project>/Content/Imported/"
                            : "Import destination -> Scratch Temp (Projects/_Scratch/Saved/Imported/)";
    }

    RightBtnX -= 90.0f;
    const Rectangle2D AddColourBtnRect { RightBtnX, CurY + 4.0f, 84.0f, 28.0f };
    LastHeaderInteractiveBounds[LastHeaderInteractiveCount++] = AddColourBtnRect;
    if (ConstructCapsuleControl(
            Canvas,
            AddColourBtnRect,
            "Colour",
            false,
            DrawerPointerInput,
            AppearanceColors,
            9.5f,
            false,
            ControlIcon::PlusAdd))
    {
        if (ThumbnailSheetRepository::QueryCategoryPermitted(ActiveWorkspace, ContentCategory::Colours))
        {
            const std::size_t Added = CodexLibrary.AddProjectColour("Project Swatch", "#2454FF", "Project");
            (void)ActivateCategory(ContentCategory::Colours);
            ConfigureColourFilter(ColourFilterGroup::All);
            SelectedColourIndex = Added;
            StatusMessage       = "Created Project Swatch (.ColourSwatch #2454FF)";
        }
    }

    RightBtnX -= 98.0f;
    const Rectangle2D AddMaterialBtnRect { RightBtnX, CurY + 4.0f, 92.0f, 28.0f };
    if (AddMaterialBtnRect.X > DrawerRect.X + 290.0f)
    {
        LastHeaderInteractiveBounds[LastHeaderInteractiveCount++] = AddMaterialBtnRect;
        if (ConstructCapsuleControl(
                Canvas,
                AddMaterialBtnRect,
                "Material",
                false,
                DrawerPointerInput,
                AppearanceColors,
                9.5f,
                false,
                ControlIcon::PlusAdd))
        {
            (void)ActivateCategory(ContentCategory::Materials);
            StatusMessage = "Selected Materials catalogue";
        }
    }

    RightBtnX -= 80.0f;
    const Rectangle2D StorageBtnRect { RightBtnX, CurY + 4.0f, 74.0f, 28.0f };
    if (StorageBtnRect.X > DrawerRect.X + 560.0f)
    {
        LastHeaderInteractiveBounds[LastHeaderInteractiveCount++] = StorageBtnRect;
        const bool RotationalActive = (StreamChannelThread.QueryResolvedTier() == Threading::StorageHardwareTier::RotationalSequentialIo);
        if (ConstructCapsuleControl(
                Canvas,
                StorageBtnRect,
                RotationalActive ? "I/O: HDD" : "I/O: SSD",
                RotationalActive,
                DrawerPointerInput,
                AppearanceColors,
                8.8f))
        {
            ConfigureStorageHardwareTier(
                RotationalActive ? Threading::StorageHardwareTier::FlashStorageRandomIo
                                 : Threading::StorageHardwareTier::RotationalSequentialIo);
        }
    }

    CurY += 44.0f;
    Canvas.StrokeLine({ DrawerRect.X + PadX, CurY }, { DrawerRect.Right() - PadX, CurY }, AppearanceColors.Divider.ToRgba8(), 1.0f);
    CurY += 9.0f;

    // 2. Origin Scope Tabs (Unified Recessed Outer Track: [ All  Project  Imported  Engine ]) + Search + Unified Layout Switcher
    constexpr std::array<std::pair<ContentOriginFilter, const char*>, 4> Origins = {{
        { ContentOriginFilter::All,      "All"      },
        { ContentOriginFilter::Project,  "Project"  },
        { ContentOriginFilter::Imported, "Imported" },
        { ContentOriginFilter::Engine,   "Engine"   },
    }};
    constexpr float OriginSegmentW = 68.0f;
    constexpr float OriginGap      = 3.0f;
    const float     OriginTrackW   = 6.0f + 4.0f * OriginSegmentW + 3.0f * OriginGap;
    const Rectangle2D OriginTrack{ DrawerRect.X + PadX, CurY, OriginTrackW, 30.0f };
    ConstructSegmentedTrack(Canvas, OriginTrack, AppearanceColors);

    float OriginX = OriginTrack.X + 3.0f;
    for (const auto& [ScopeEnum, Label] : Origins)
    {
        if (ConstructSegmentedOption(Canvas, { OriginX, OriginTrack.Y + 3.0f, OriginSegmentW, 24.0f }, Label, OriginScope == ScopeEnum, PointerInput, AppearanceColors, 9.5f))
        {
            ConfigureOriginFilter(ScopeEnum);
        }
        OriginX += OriginSegmentW + OriginGap;
    }
    OriginX = OriginTrack.Right();

    const float LayoutClusterWidth = (Category == ContentCategory::Colours) ? 286.0f : 165.0f;
    const float LayoutStartX       = DrawerRect.Right() - PadX - LayoutClusterWidth;

    // Interactive Search Capsule with leading SearchGlass icon and trailing CloseCross clear button
    const float SearchMinX = OriginX + 12.0f;
    const float SearchMaxW = std::max(140.0f, std::min(380.0f, LayoutStartX - 16.0f - SearchMinX));
    const float SearchX    = std::max(SearchMinX, LayoutStartX - 16.0f - SearchMaxW);
    const Rectangle2D SearchBounds{ SearchX, CurY, SearchMaxW, 30.0f };
    LastSearchBounds = SearchBounds;

    const bool SearchHover   = SearchBounds.Contains(Cursor);
    const Rectangle2D ClearBounds{ SearchBounds.Right() - 26.0f, SearchBounds.Y + 5.0f, 20.0f, 20.0f };
    const bool ClearHover    = (!SearchBuffer.empty() && ClearBounds.Contains(Cursor));

    if (PointerInput.Pressed)
    {
        if (ClearHover)
        {
            ConfigureSearchQuery({});
            SearchEditor.Active = true;
        }
        else if (SearchHover)
        {
            if (!SearchEditor.Active)
            {
                PopulateEditBufferFromString(SearchEditor, SearchBuffer);
                SearchEditor.Active     = true;
                SearchEditor.BlinkPhase = 0.0f;
            }
        }
        else if (SearchEditor.Active)
        {
            SearchEditor.Active = false;
        }
    }

    const ColorRgba SearchFill = BlendRgba(AppearanceColors.Field, AppearanceColors.Inset, AppearanceColors.LightSurface ? 0.35f : 0.55f);
    const ColorRgba SearchBorder = SearchEditor.Active
                                       ? AppearanceColors.Highlight.ToRgba8()
                                       : (SearchHover ? AppearanceColors.StrokeStrong.ToRgba8()
                                                      : BlendRgba(AppearanceColors.Stroke, AppearanceColors.TextDim, 0.28f));
    const ColorRgba SearchIconInk = SearchEditor.Active
                                        ? AppearanceColors.Accent.ToRgba8()
                                        : AppearanceColors.TextDim.ToRgba8();

    Canvas.FillRectangle(SearchBounds, SearchFill, 15.0f);
    Canvas.StrokeRectangle(SearchBounds, SearchBorder, 15.0f, SearchEditor.Active ? 1.35f : 1.0f);

    VectorIconRepository::ConstructControl(
        Canvas,
        ControlIcon::SearchGlass,
        VectorIconPlacement{
            SearchBounds.X + 11.0f,
            SearchBounds.Y + 8.0f,
            14.0f,
            SearchIconInk,
            1.9f,
        });

    Canvas.PushClip({ SearchBounds.X + 30.0f, SearchBounds.Y + 2.0f, std::max(24.0f, SearchBounds.Width - 58.0f), SearchBounds.Height - 4.0f });
    if (SearchBuffer.empty() && !SearchEditor.Active)
    {
        Canvas.Text(
            { SearchBounds.X + 31.0f, SearchBounds.Y + 9.0f },
            10.2f,
            AppearanceColors.TextDim.ToRgba8(),
            "Search ContentBrowser...   Ctrl+F");
    }
    else
    {
        Canvas.Text(
            { SearchBounds.X + 31.0f, SearchBounds.Y + 9.0f },
            10.4f,
            AppearanceColors.Text.ToRgba8(),
            SearchBuffer.c_str());

        if (SearchEditor.Active && SearchEditor.BlinkPhase < ControlMetrics::CaretBlinkSeconds * 0.5f)
        {
            const std::string_view PrefixView(SearchEditor.Text, std::min<std::size_t>(SearchEditor.Caret, SearchEditor.Length));
            const std::string      PrefixCopy(PrefixView);
            const float            CaretX = SearchBounds.X + 31.0f + Canvas.MeasureTextWidth(10.4f, PrefixCopy.c_str());
            Canvas.StrokeLine(
                { CaretX, SearchBounds.Y + 7.0f },
                { CaretX, SearchBounds.Bottom() - 7.0f },
                AppearanceColors.Accent.ToRgba8(),
                1.3f);
        }
    }
    Canvas.PopClip();

    if (!SearchBuffer.empty())
    {
        if (ClearHover)
        {
            Canvas.FillCircle(ClearBounds.Center(), 9.0f, AppearanceColors.Raised.ToRgba8());
        }
        VectorIconRepository::ConstructControl(
            Canvas,
            ControlIcon::CloseCross,
            VectorIconPlacement{
                ClearBounds.X + 4.5f,
                ClearBounds.Y + 4.5f,
                11.0f,
                ClearHover ? AppearanceColors.Text.ToRgba8() : AppearanceColors.TextDim.ToRgba8(),
                1.9f,
            });
    }

    // Layout View Switcher inside unified recessed track with Grid / List / Vertical / Horizontal vector icons
    const Rectangle2D LayoutTrack{ LayoutStartX, CurY, LayoutClusterWidth, 30.0f };
    ConstructSegmentedTrack(Canvas, LayoutTrack, AppearanceColors);

    if (Category == ContentCategory::Colours)
    {
        float LayoutX = LayoutTrack.X + 3.0f;
        if (ConstructSegmentedOption(
                Canvas,
                { LayoutX, LayoutTrack.Y + 3.0f, 76.0f, 24.0f },
                "Grid",
                ColourLayout == ColourRepositoryLayout::GridCircles,
                PointerInput,
                AppearanceColors,
                9.5f,
                ControlIcon::LayoutGrid))
        {
            ConfigureColourLayout(ColourRepositoryLayout::GridCircles);
        }
        LayoutX += 79.0f;
        if (ConstructSegmentedOption(
                Canvas,
                { LayoutX, LayoutTrack.Y + 3.0f, 92.0f, 24.0f },
                "Vertical",
                ColourLayout == ColourRepositoryLayout::VerticalStrips,
                PointerInput,
                AppearanceColors,
                9.5f,
                ControlIcon::LayoutColumns))
        {
            ConfigureColourLayout(ColourRepositoryLayout::VerticalStrips);
        }
        LayoutX += 95.0f;
        if (ConstructSegmentedOption(
                Canvas,
                { LayoutX, LayoutTrack.Y + 3.0f, 106.0f, 24.0f },
                "Horizontal",
                ColourLayout == ColourRepositoryLayout::HorizontalStrips,
                PointerInput,
                AppearanceColors,
                9.5f,
                ControlIcon::LayoutRows))
        {
            ConfigureColourLayout(ColourRepositoryLayout::HorizontalStrips);
        }
    }
    else
    {
        float LayoutX = LayoutTrack.X + 3.0f;
        if (ConstructSegmentedOption(
                Canvas,
                { LayoutX, LayoutTrack.Y + 3.0f, 78.0f, 24.0f },
                "Grid",
                StandardLayout == StandardRepositoryLayout::Grid,
                PointerInput,
                AppearanceColors,
                9.5f,
                ControlIcon::LayoutGrid))
        {
            ConfigureStandardLayout(StandardRepositoryLayout::Grid);
        }
        LayoutX += 81.0f;
        if (ConstructSegmentedOption(
                Canvas,
                { LayoutX, LayoutTrack.Y + 3.0f, 78.0f, 24.0f },
                "List",
                StandardLayout == StandardRepositoryLayout::List,
                PointerInput,
                AppearanceColors,
                9.5f,
                ControlIcon::LayoutList))
        {
            ConfigureStandardLayout(StandardRepositoryLayout::List);
        }
    }

    CurY += 37.0f;

    // 3. Dedicated Colour Filters Bar (ONLY visible when Colours category is active)
    if (Category == ContentCategory::Colours)
    {
        float ChipX = DrawerRect.X + PadX;
        WorkspaceAppearance::ConstructWeightedText(Canvas, FontWeightClass::SemiBold, { ChipX, CurY + 8.0f }, 8.5f, AppearanceColors.TextFaint.ToRgba8(), "COLOUR FILTERS");
        ChipX += 86.0f;

        const Rectangle2D ScopeTrack { ChipX, CurY - 1.0f, 134.0f, 27.0f };
        ConstructSegmentedTrack(Canvas, ScopeTrack, AppearanceColors);
        if (ConstructSegmentedOption(
                Canvas,
                { ScopeTrack.X + 3.0f, ScopeTrack.Y + 3.0f, 63.0f, 21.0f },
                "Swatches",
                ColourScope == ColourCollectionScope::Swatches,
                PointerInput,
                AppearanceColors,
                9.2f))
        {
            ConfigureColourCollectionScope(ColourCollectionScope::Swatches);
        }
        if (ConstructSegmentedOption(
                Canvas,
                { ScopeTrack.X + 68.0f, ScopeTrack.Y + 3.0f, 63.0f, 21.0f },
                "Ramps",
                ColourScope == ColourCollectionScope::Ramps,
                PointerInput,
                AppearanceColors,
                9.2f))
        {
            ConfigureColourCollectionScope(ColourCollectionScope::Ramps);
        }
        ChipX = ScopeTrack.Right() + 12.0f;

        if (ColourScope == ColourCollectionScope::Swatches)
        {
            constexpr std::array<ColourFilterGroup, 8> FilterOrder = {{
                ColourFilterGroup::All,
                ColourFilterGroup::WarmAmberNeutrals,
                ColourFilterGroup::CrimsonBerries,
                ColourFilterGroup::Yellows,
                ColourFilterGroup::Greens,
                ColourFilterGroup::Blues,
                ColourFilterGroup::Purples,
                ColourFilterGroup::Neutrals,
            }};

            for (const ColourFilterGroup Group : FilterOrder)
            {
                const std::size_t GroupCount = CodexLibrary.QueryFilteredIndices(Group, ColourSort, {}).size();
                char PillLabel[64]{};
                std::snprintf(PillLabel, sizeof(PillLabel), "%s  %zu", ColourSwatchBrowserView::QueryFilterGroupTitle(Group), GroupCount);
                const float BtnW  = std::max(54.0f, Canvas.MeasureTextWidth(9.2f, PillLabel) + 20.0f);
                if (ChipX + BtnW > DrawerRect.Right() - PadX - 122.0f)
                {
                    break;
                }
                if (ConstructCapsuleControl(Canvas, { ChipX, CurY, BtnW, 25.0f }, PillLabel, ColourFilter == Group, PointerInput, AppearanceColors, 9.2f))
                {
                    ConfigureColourFilter(Group);
                }
                ChipX += BtnW + 6.0f;
            }

            const std::string SortCaption = std::string("Sort: ") + ColourSwatchBrowserView::QuerySortOrderTitle(ColourSort);
            if (ConstructCapsuleControl(
                    Canvas,
                    { DrawerRect.Right() - PadX - 114.0f, CurY, 114.0f, 25.0f },
                    SortCaption.c_str(),
                    false,
                    PointerInput,
                    AppearanceColors,
                    9.5f))
            {
                const uint8_t NextSort = (static_cast<uint8_t>(ColourSort) + 1u) % 3u;
                ConfigureColourSort(static_cast<ColourSortOrder>(NextSort));
            }
        }
        else
        {
            Canvas.Text({ ChipX, CurY + 7.0f }, 9.4f, AppearanceColors.TextDim.ToRgba8(), "Drag any gradient strip onto a Colour Ramp slot in any workspace");
        }

        CurY += 33.0f;
    }

    Canvas.StrokeLine({ DrawerRect.X + PadX, CurY }, { DrawerRect.Right() - PadX, CurY }, AppearanceColors.Divider.ToRgba8(), 1.0f);
    CurY += 10.0f;

    // 4. Three-Column Body: Left Permitted-Only Category Rail | Centre Repository | Right Content Details Tile
    constexpr float FooterH  = 32.0f;
    const float     BodyH    = std::max(60.0f, DrawerRect.Bottom() - FooterH - CurY);
    const float     RailW    = 166.0f;
    const float     DetailsW = 286.0f;
    const float     CentreW  = std::max(160.0f, DrawerRect.Width - PadX * 2.0f - RailW - DetailsW - 32.0f);

    const Rectangle2D RailArea{ DrawerRect.X + PadX, CurY, RailW, BodyH };
    const Rectangle2D CentreArea{ RailArea.Right() + 16.0f, CurY, CentreW, BodyH };
    const Rectangle2D DetailsArea{ CentreArea.Right() + 16.0f, CurY, DetailsW, BodyH };

    const ColorRgba RailActiveFill = !AppearanceColors.LightSurface
                                         ? ColorRgba{ 43u, 40u, 36u, 255u }
                                         : BlendRgba(AppearanceColors.Selected, AppearanceColors.Accent, 0.14f);
    const ColorRgba RailHoverFill  = AppearanceColors.Raised.ToRgba8();
    const ColorRgba RailAccentBar  = !AppearanceColors.LightSurface
                                         ? ColorRgba{ 238u, 180u, 98u, 255u }
                                         : AppearanceColors.Accent.ToRgba8();
    const ColorRgba RailActiveInk  = AppearanceColors.Text.ToRgba8();
    const ColorRgba RailIdleInk    = AppearanceColors.TextDim.ToRgba8();

    Canvas.PushClip(RailArea);
    float RailY = RailArea.Y + 2.0f;
    const float RailListBottom = (RailArea.Height >= 220.0f) ? (RailArea.Bottom() - 26.0f) : RailArea.Bottom();
    for (const ContentCategory CategoryOption : OrderedRailCategories)
    {
        // 🔴 Completely exclude blocked categories in specialized workspaces or UV Palette lock
        if (!QueryCategoryAllowedInMode(CategoryOption))
        {
            continue;
        }
        if (RailY + 26.0f > RailListBottom)
        {
            break;
        }

        const Rectangle2D CatBtn{ RailArea.X, RailY, RailArea.Width - 6.0f, 26.0f };
        const bool        ActiveCat = (Category == CategoryOption);
        const bool        Hovered   = CatBtn.Contains(Cursor);
        if (ActiveCat || Hovered)
        {
            Canvas.FillRectangle(CatBtn, ActiveCat ? RailActiveFill : RailHoverFill, 7.0f);
            if (ActiveCat)
            {
                Canvas.StrokeRectangle(CatBtn, !AppearanceColors.LightSurface ? ColorRgba{ 140u, 122u, 98u, 180u } : AppearanceColors.Stroke.ToRgba8(), 7.0f, 1.0f);
            }
        }
        if (ActiveCat)
        {
            Canvas.FillRectangle({ CatBtn.X + 2.0f, CatBtn.Y + 5.0f, 3.0f, CatBtn.Height - 10.0f }, RailAccentBar, 1.5f);
        }
        const char* RailLabel =
            (ColourMatCapLocked && CategoryOption == ContentCategory::Materials)
                ? "MatCap Materials"
                : ThumbnailSheetRepository::QueryCategoryTitle(CategoryOption);
        WorkspaceAppearance::ConstructWeightedText(
            Canvas,
            ActiveCat ? FontWeightClass::Medium : FontWeightClass::Regular,
            { CatBtn.X + 12.0f, CatBtn.Y + 6.5f },
            10.2f,
            ActiveCat ? RailActiveInk : (Hovered ? RailActiveInk : RailIdleInk),
            RailLabel);

        // Per-category item count badge matching AssetPanel.jsx
        std::size_t CatCount = 0u;
        if (CategoryOption == ContentCategory::Colours)
        {
            CatCount = CodexLibrary.QueryEntries().size();
        }
        else if (CategoryOption == ContentCategory::All)
        {
            CatCount = ThumbnailRepository.QueryFilteredEntries(
                ActiveWorkspace, ContentCategory::All, OriginScope, SearchBuffer, ColourMatCapLocked).size() +
                (QueryCategoryAllowedInMode(ContentCategory::Colours) ? CodexLibrary.QueryEntries().size() : 0u);
        }
        else
        {
            CatCount = ThumbnailRepository.QueryFilteredEntries(
                ActiveWorkspace, CategoryOption, OriginScope, SearchBuffer, ColourMatCapLocked).size();
        }
        char CatCountBuf[16]{};
        std::snprintf(CatCountBuf, sizeof(CatCountBuf), "%zu", CatCount);
        Canvas.TextRightAligned(
            { CatBtn.X, CatBtn.Y + 7.0f, CatBtn.Width - 9.0f, 14.0f },
            9.2f,
            ActiveCat ? RailActiveInk : AppearanceColors.TextFaint.ToRgba8(),
            CatCountBuf);

        if (Hovered && DrawerPointerInput.Pressed)
        {
            (void)ActivateCategory(CategoryOption);
        }
        RailY += 27.0f;
    }
    if (RailArea.Height >= 220.0f)
    {
        Canvas.Text({ RailArea.X + 6.0f, RailArea.Bottom() - 16.0f }, 8.8f, AppearanceColors.TextFaint.ToRgba8(), "EngineContent is read-only");
    }
    Canvas.PopClip();
    Canvas.StrokeLine({ RailArea.Right(), RailArea.Y }, { RailArea.Right(), RailArea.Bottom() }, AppearanceColors.Divider.ToRgba8(), 1.0f);

    // Centre Catalogue Heading ("<Category>" + "N results" matching AssetPanel.jsx)
    const bool ShowCentreHeading = (CentreArea.Height >= 150.0f);
    const Rectangle2D RepoGridArea = ShowCentreHeading
                                         ? Rectangle2D{ CentreArea.X, CentreArea.Y + 26.0f, CentreArea.Width, CentreArea.Height - 26.0f }
                                         : CentreArea;

    if (Category == ContentCategory::Colours)
    {
        if (ColourScope == ColourCollectionScope::Ramps)
        {
            RenderColourRampsRepository(Canvas, RepoGridArea, DrawerPointerInput, AppearanceColors, SectionRadius);
        }
        else
        {
            RenderColoursRepository(Canvas, RepoGridArea, DrawerPointerInput, AppearanceColors, SectionRadius);
        }
    }
    else
    {
        RenderNonColoursRepository(Canvas, RepoGridArea, DrawerPointerInput, AppearanceColors, SectionRadius);
    }

    if (ShowCentreHeading)
    {
        const char* ActiveCatTitle =
            (Category == ContentCategory::Colours && ColourScope == ColourCollectionScope::Ramps)
                ? "Colour Ramps"
                : ((ColourMatCapLocked && Category == ContentCategory::Materials)
                       ? "MatCap Materials"
                       : ThumbnailSheetRepository::QueryCategoryTitle(Category));
        WorkspaceAppearance::ConstructWeightedText(
            Canvas, FontWeightClass::SemiBold, { CentreArea.X + 2.0f, CentreArea.Y + 2.0f }, 13.0f, AppearanceColors.Text.ToRgba8(), ActiveCatTitle);
        char ResultsBuf[48]{};
        std::snprintf(ResultsBuf, sizeof(ResultsBuf), "%u %s", LastVisibleCount, LastVisibleCount == 1u ? "result" : "results");
        Canvas.TextRightAligned({ CentreArea.X, CentreArea.Y + 4.0f, CentreArea.Width - 2.0f, 16.0f }, 9.8f, AppearanceColors.TextDim.ToRgba8(), ResultsBuf);
    }

    RenderContentDetailsSidebar(Canvas, DetailsArea, DrawerPointerInput, AppearanceColors, SectionRadius);

    // 5. Footer Status Bar
    const Rectangle2D FooterRect{ DrawerRect.X + PadX, DrawerRect.Bottom() - FooterH, DrawerRect.Width - PadX * 2.0f, FooterH };
    Canvas.StrokeLine({ FooterRect.X, FooterRect.Y }, { FooterRect.Right(), FooterRect.Y }, AppearanceColors.Divider.ToRgba8(), 1.0f);

    const char* DefaultHint =
        (Category == ContentCategory::Colours)
            ? (ColourScope == ColourCollectionScope::Ramps
                   ? "Drag any .ColourRamp gradient card onto a Colour Ramp slot or double-click to apply"
                   : "Drag any .ColourSwatch circle/strip onto a colour slot or double-click to apply")
            : (ColourMatCapLocked
                   ? "Drag any Studio MatCap sphere onto Shading MatCap grid or 3D Viewport, or double-click to apply"
                   : "Pre-baked 1024x1024 ThumbnailSheet + 64B ContentIndex · Drop external files to quarantine & import");
    Canvas.Text(
        { FooterRect.X, FooterRect.Y + 9.0f },
        9.5f,
        AppearanceColors.TextDim.ToRgba8(),
        StatusMessage.empty() ? DefaultHint : StatusMessage.c_str());

    const std::string RightMeta = std::string(Threading::AssetStreamThread::QueryHardwareTierTitle(StreamChannelThread.QueryResolvedTier())) +
                                  " · " + ThumbnailSheetRepository::QueryWorkspaceTitle(ActiveWorkspace) + " Mask";
    Canvas.TextRightAligned(FooterRect, 9.0f, AppearanceColors.TextFaint.ToRgba8(), RightMeta.c_str());

    Canvas.PopClip();

    // Cursor-tracked colour, colour ramp or Studio MatCap marker while dragging onto workspace targets
    if (DraggingColour)
    {
        if (const ColourSwatchEntry* Dragged = CodexLibrary.QueryEntryAt(DraggedColourIndex))
        {
            Canvas.FillCircle(Cursor, 15.0f, Dragged->FillColour);
            Canvas.StrokeCircle(Cursor, 15.0f, AppearanceColors.Text.ToRgba8(), 2.0f);
        }
    }
    if (DraggingColourRamp)
    {
        if (const ColourSpace::ColourRampPresetEntry* DraggedRamp = CodexLibrary.QueryRampPresetAt(DraggedRampIndex))
        {
            const Rectangle2D GhostRect { Cursor.X - 72.0f, Cursor.Y - 21.0f, 144.0f, 42.0f };
            Canvas.FillRectangle({ GhostRect.X + 2.0f, GhostRect.Y + 4.0f, GhostRect.Width, GhostRect.Height }, ColorRgba { 0u, 0u, 0u, 115u }, 8.0f);
            Canvas.FillRectangle(GhostRect, ColorRgba { 16u, 20u, 28u, 245u }, 8.0f);
            ConstructSmoothColourRampStrip(Canvas, { GhostRect.X + 4.0f, GhostRect.Y + 4.0f, GhostRect.Width - 8.0f, 20.0f }, *DraggedRamp, 4.0f);
            Canvas.TextCentered({ GhostRect.X + 4.0f, GhostRect.Y + 25.0f, GhostRect.Width - 8.0f, 14.0f }, 9.5f, AppearanceColors.Text.ToRgba8(), DraggedRamp->DisplayTitle.c_str());
            Canvas.StrokeRectangle(GhostRect, AppearanceColors.Accent.ToRgba8(), 8.0f, 1.8f);
        }
    }
    if (DraggingMatCap)
    {
        const ThumbnailUvQuad DragUv = ThumbnailRepository.QueryTileUv(DraggedMatCapIndex);
        if (DragUv.Valid)
        {
            Canvas.FillTexturedRectangle({ Cursor.X - 18.0f, Cursor.Y - 18.0f, 36.0f, 36.0f }, DragUv.TexturePointer, DragUv.UvMin, DragUv.UvMax, 18.0f);
            Canvas.StrokeCircle(Cursor, 18.5f, AppearanceColors.Accent.ToRgba8(), 2.0f);
        }
    }
    if (DraggingContentEntry)
    {
        if (const ContentRepositoryEntry* Dragged = ThumbnailRepository.QueryEntryAt(DraggedContentIndex))
        {
            const Rectangle2D TagRect{ Cursor.X - 18.0f, Cursor.Y - 18.0f, 152.0f, 36.0f };
            Canvas.FillRectangle(TagRect, AppearanceColors.Raised.ToRgba8(), 10.0f);
            Canvas.StrokeRectangle(TagRect, AppearanceColors.Accent.ToRgba8(), 10.0f, 1.8f);
            const ThumbnailUvQuad DragUv = ThumbnailRepository.QueryTileUv(DraggedContentIndex);
            if (DragUv.Valid)
            {
                Canvas.FillTexturedRectangle({ TagRect.X + 4.0f, TagRect.Y + 4.0f, 28.0f, 28.0f }, DragUv.TexturePointer, DragUv.UvMin, DragUv.UvMax, 6.0f);
            }
            Canvas.Text({ TagRect.X + 38.0f, TagRect.Y + 11.0f }, 9.8f, AppearanceColors.Text.ToRgba8(), Dragged->DisplayTitle.c_str());
        }
    }
}

void ContentBrowserPanel::Render(Rectangle2D HostBoundsPhysical, double DeltaSeconds, float ScaleFactor)
{
    if (ImGui::GetCurrentContext() == nullptr || HostBoundsPhysical.Width <= 4.0f || HostBoundsPhysical.Height <= 4.0f)
    {
        return;
    }

    const float       SafeScale = std::clamp(ScaleFactor, 0.75f, 2.0f);
    LastHostBoundsPhysical      = HostBoundsPhysical;
    LastSafeScale               = SafeScale;
    ImDrawList*       FgList    = ImGui::GetForegroundDrawList();
    PixelSpace        Canvas(FgList, { HostBoundsPhysical.X, HostBoundsPhysical.Y }, SafeScale);
    const Rectangle2D LogicalBounds{
        0.0f,
        0.0f,
        HostBoundsPhysical.Width / SafeScale,
        HostBoundsPhysical.Height / SafeScale,
    };

    const auto& Snapshot = Input::InputExtension::InspectActiveEditorSnapshot();
    if (Snapshot.ControlHeld && Snapshot.QueryKeyPressed(Input::InputLogicalKey::Space, false))
    {
        ConfigureShelfExtent(
            TargetExtent == ContentShelfExtent::Closed ? ContentShelfExtent::SplitHalf : ContentShelfExtent::Closed,
            false);
    }

    if (QueryOpen())
    {
        if (Snapshot.ControlHeld && Snapshot.QueryKeyPressed(Input::InputLogicalKey::F, false))
        {
            PopulateEditBufferFromString(SearchEditor, SearchBuffer);
            SearchEditor.Active     = true;
            SearchEditor.BlinkPhase = 0.0f;
            SearchEditor.SelectAll();
        }
        else if (!SearchEditor.Active && Snapshot.QueryKeyPressed(Input::InputLogicalKey::Escape, false))
        {
            ConfigureShelfExtent(ContentShelfExtent::Closed, false);
        }

        if (SearchEditor.Active)
        {
            bool BufferDirty = false;
            const std::string_view TypedText = Snapshot.QueryTypedUtf8();
            if (!TypedText.empty())
            {
                SearchEditor.Insert(Snapshot.TypedUtf8Buffer.data());
                BufferDirty = true;
            }
            if (Snapshot.QueryKeyPressed(Input::InputLogicalKey::Backspace, true))
            {
                SearchEditor.Backspace();
                BufferDirty = true;
            }
            if (Snapshot.QueryKeyPressed(Input::InputLogicalKey::Delete, true))
            {
                SearchEditor.DeleteForward();
                BufferDirty = true;
            }
            if (Snapshot.QueryKeyPressed(Input::InputLogicalKey::LeftArrow, true))
            {
                SearchEditor.MoveCaret(-1, Snapshot.ShiftHeld);
            }
            if (Snapshot.QueryKeyPressed(Input::InputLogicalKey::RightArrow, true))
            {
                SearchEditor.MoveCaret(1, Snapshot.ShiftHeld);
            }
            if (Snapshot.QueryKeyPressed(Input::InputLogicalKey::Home, false))
            {
                SearchEditor.MoveHome(Snapshot.ShiftHeld);
            }
            if (Snapshot.QueryKeyPressed(Input::InputLogicalKey::End, false))
            {
                SearchEditor.MoveEnd(Snapshot.ShiftHeld);
            }
            if (Snapshot.QueryKeyPressed(Input::InputLogicalKey::Enter, false) ||
                Snapshot.QueryKeyPressed(Input::InputLogicalKey::KeypadEnter, false))
            {
                SearchEditor.Active = false;
            }
            if (Snapshot.QueryKeyPressed(Input::InputLogicalKey::Escape, false))
            {
                ConfigureSearchQuery({});
                SearchEditor.Active = false;
            }
            if (BufferDirty)
            {
                SearchBuffer.assign(SearchEditor.Text, SearchEditor.Length);
                RepositoryScrollY = 0.0f;
            }
        }
    }

    ContentBrowserPointerInput Pointer{};
    const Point2D              PhysicalCursor{ Snapshot.PositionX, Snapshot.PositionY };
    const bool                 CursorOnDrawerOrNotch = Snapshot.PointerSeeded && QueryBlocksPointerAt(PhysicalCursor);
    if (CursorOnDrawerOrNotch && Snapshot.QueryButtonPressed(0u))
    {
        WorkspaceAppearance::ResetAllPanePointerOwnership();
    }
    const bool BlockedByOtherPane = !CursorOnDrawerOrNotch && WorkspaceAppearance::QueryPointerBlockedForPane(this);
    if (!BlockedByOtherPane)
    {
        Pointer.CursorX       = (Snapshot.PositionX - HostBoundsPhysical.X) / SafeScale;
        Pointer.CursorY       = (Snapshot.PositionY - HostBoundsPhysical.Y) / SafeScale;
        Pointer.Pressed       = Snapshot.QueryButtonPressed(0u);
        Pointer.HeldDown      = Snapshot.QueryButtonDown(0u);
        Pointer.Released      = Snapshot.QueryButtonReleased(0u);
        Pointer.DoubleClicked = Snapshot.QueryButtonDoubleClicked(0u);
        Pointer.WheelDeltaY   = Snapshot.ScrollDeltaY;
    }

    const Rectangle2D DrawerPhys = QueryDrawerPhysicalBounds();
    const Rectangle2D NotchPhys  = QueryNotchPhysicalBounds();
    Rectangle2D       ActiveBrowserBounds = NotchPhys;
    if (DrawerPhys.Height > 1.0f)
    {
        const float MinX = std::min(DrawerPhys.X, NotchPhys.X);
        const float MinY = std::min(DrawerPhys.Y, NotchPhys.Y);
        const float MaxX = std::max(DrawerPhys.Right(), NotchPhys.Right());
        const float MaxY = std::max(DrawerPhys.Bottom(), NotchPhys.Bottom());
        ActiveBrowserBounds = Rectangle2D{ MinX, MinY, MaxX - MinX, MaxY - MinY };
    }

    auto MixString = [](uint64_t Seed, std::string_view Text) noexcept -> uint64_t
    {
        uint64_t Fnv = Frontier::Constants::Fnv1a64OffsetBasis;
        for (const char Ch : Text)
        {
            Fnv ^= static_cast<uint8_t>(Ch);
            Fnv *= Frontier::Constants::Fnv1a64Prime;
        }
        return RetainedCanvasCache::MixHash(Seed, Fnv);
    };
    auto PackRgba = [](ColorRgba C) noexcept -> uint64_t
    {
        return (static_cast<uint64_t>(C.Red) << 24u) |
               (static_cast<uint64_t>(C.Green) << 16u) |
               (static_cast<uint64_t>(C.Blue) << 8u) |
               static_cast<uint64_t>(C.Alpha);
    };
    uint64_t Sig = RetainedCanvasCache::MixBounds(0xC07E17B2035E1109ull, HostBoundsPhysical, SafeScale);
    Sig = RetainedCanvasCache::MixHash(Sig, PackRgba(WorkspaceSurfaceColors::SectionSurface));
    Sig = RetainedCanvasCache::MixHash(Sig, PackRgba(WorkspaceSurfaceColors::PrimaryInk));
    Sig = RetainedCanvasCache::MixHash(Sig, static_cast<uint64_t>(std::llround(ResolveCornerRadius() * 16.0f)));
    Sig = RetainedCanvasCache::MixHash(Sig, static_cast<uint64_t>(TargetExtent));
    Sig = RetainedCanvasCache::MixHash(Sig, static_cast<uint64_t>(std::llround(ShelfSpring.Axis(ShelfAxis).Current * 4096.0)));
    Sig = RetainedCanvasCache::MixHash(Sig, static_cast<uint64_t>(ActiveWorkspace));
    Sig = RetainedCanvasCache::MixHash(Sig, static_cast<uint64_t>(Category));
    Sig = RetainedCanvasCache::MixHash(Sig, static_cast<uint64_t>(OriginScope));
    Sig = RetainedCanvasCache::MixHash(Sig, static_cast<uint64_t>(StandardLayout));
    Sig = RetainedCanvasCache::MixHash(Sig, static_cast<uint64_t>(ColourLayout));
    Sig = RetainedCanvasCache::MixHash(Sig, static_cast<uint64_t>(ColourScope));
    Sig = RetainedCanvasCache::MixHash(Sig, static_cast<uint64_t>(ColourFilter));
    Sig = RetainedCanvasCache::MixHash(Sig, static_cast<uint64_t>(ColourSort));
    Sig = RetainedCanvasCache::MixHash(Sig, SelectedColourIndex);
    Sig = RetainedCanvasCache::MixHash(Sig, SelectedRampIndex);
    Sig = RetainedCanvasCache::MixHash(Sig, SelectedContentIndex);
    Sig = RetainedCanvasCache::MixHash(Sig, static_cast<uint64_t>(std::llround(RepositoryScrollY * 4.0f)));
    Sig = RetainedCanvasCache::MixHash(Sig, ThumbnailRepository.QueryAllEntries().size());
    Sig = RetainedCanvasCache::MixHash(Sig, ThumbnailRepository.PageCount());
    Sig = RetainedCanvasCache::MixHash(Sig, ColourMatCapLocked ? 1ull : 0ull);
    Sig = MixString(Sig, SearchBuffer);
    Sig = MixString(Sig, StatusMessage);

    const bool AnyDragOrAnim =
        QueryShelfAnimating() ||
        SearchEditor.Active ||
        PotentialColourDrag || DraggingColour ||
        PotentialRampDrag || DraggingColourRamp ||
        PotentialMatCapDrag || DraggingMatCap ||
        PotentialContentDrag || DraggingContentEntry ||
        (CursorOnDrawerOrNotch && (Pointer.Pressed || Pointer.HeldDown || Pointer.Released ||
                                   Pointer.DoubleClicked || std::fabs(Pointer.WheelDeltaY) > 1.0e-4f));

    if (RetainedCanvas.QueryReusableStationary(Sig, ActiveBrowserBounds, PhysicalCursor, AnyDragOrAnim) &&
        RetainedCanvas.ReplayInto(FgList, PhysicalCursor))
    {
        WorkspaceAppearance::AssignExternalDragSuppression(false);
        return;
    }

    RetainedCanvas.BeginCapture(FgList);
    RenderWithInput(Canvas, LogicalBounds, Pointer, DeltaSeconds);
    if (!AnyDragOrAnim && !QueryShelfAnimating())
    {
        RetainedCanvas.EndCapture(FgList, Sig, ActiveBrowserBounds, PhysicalCursor);
    }
    else
    {
        RetainedCanvas.Invalidate();
    }
    WorkspaceAppearance::AssignExternalDragSuppression(DraggingColour || DraggingColourRamp || DraggingMatCap || DraggingContentEntry);
}

bool ContentBrowserPanel::QueryShelfAnimating() const noexcept
{
    if (ShelfDragContact)
    {
        return true;
    }
    const auto& Ax = ShelfSpring.Axis(ShelfAxis);
    return std::fabs(Ax.Current - Ax.Target) > 5.0e-4 || std::fabs(Ax.Velocity) > 2.0e-3;
}

} // namespace Frontier
