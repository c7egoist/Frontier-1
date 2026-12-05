/*============================================================================================================================================
                                                             CONTROLCENTREPANEL.H
============================================================================================================================================*/
// 🧩 Top-notch pull-down Control Centre, Appearance/Input/Notifications/Workspace settings, toast overlay, and modal dialogues

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Appearance/ThemeRepository.h"
#include "Engine/Components/Appearance/TypographyRepository.h"
#include "Engine/Components/Controls/ExclusiveSelector.h"
#include "Engine/Components/Controls/CapsuleButton.h"
#include "Engine/Components/Controls/ConfirmationDialogue.h"
#include "Engine/Components/Controls/ControlAppearance.h"
#include "Engine/Components/Controls/ControlTooltip.h"
#include "Engine/Components/Controls/DropdownSelector.h"
#include "Engine/Components/Controls/NotificationSequence.h"
#include "Engine/Components/Controls/ScalarSlider.h"
#include "Engine/Components/Controls/ThemePreviewTile.h"
#include "Engine/Components/Motion/SpringIntegrator.h"
#include "Engine/Components/Notch/PanelExpansionTab.h"
#include "Engine/Configuration/InputSettings.h"
#include "Engine/Configuration/ProjectSpaceRepository.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace Frontier
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class ControlCentrePage : uint8_t
{
    QuickControls  = 0, // [-] - Top-level quick tiles and notification stream
    Settings       = 1, // [-] - 5-row settings directory
    Appearance     = 2, // [-] - Display scale, Typography, and Theme inspector
    Input          = 3, // [-] - Shortcut profile, chords, and pointer sensitivity
    Notifications  = 4, // [-] - Rate overlay and interface alert preferences
    Workspace      = 5, // [-] - Detached OS window toggle and layout reset
    RenderSettings = 6, // [-] - Swapchain present mode (MAILBOX/FIFO) and host frame-rate cap
};

enum class AppearanceSectionTab : uint8_t
{
    Display    = 0, // [-] - Interface scaling section
    Typography = 1, // [-] - Typeface strip, specimen playground, and 6-slot type scale
    Theme      = 2, // [-] - 8 color schemes, corner radius, accents, and semantic swatches
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

class ControlCentrePanel
{
public:
    ControlCentrePanel() noexcept;

    void AttachTypefaces(TypographyRepository* Repository) noexcept;
    bool AttachProjectSpace(const std::filesystem::path& RepositoryPath, std::string* OutDiagnostic = nullptr) noexcept;
    bool SaveToProjectSpace(std::string* OutDiagnostic = nullptr) noexcept;

    void ConfigureWorkspaceCallbacks(
        std::function<void(bool)> OnDetachedWindowsChanged,
        std::function<void()>     OnResetLayoutRequested) noexcept;

    void ConfigureRenderSettingsCallback(
        std::function<void(const RenderPresentationSettings&)> OnRenderSettingsChanged) noexcept;

    void ConfigureRenderSettings(const RenderPresentationSettings& Settings, bool PersistAndNotify = true) noexcept;

    void ConfigureDetent(DrawerDetentStop RequestedDetent, bool Immediate = false) noexcept;
    void ConfigureOpen(bool OpenRequested, bool Immediate = false) noexcept;
    void ActivatePage(ControlCentrePage Page, bool Immediate = false) noexcept;
    void ActivateAppearanceTab(AppearanceSectionTab Tab) noexcept;
    void SynchronizeHostBounds(Rectangle2D HostBoundsPhysical, float ScaleFactor) noexcept;

    void ApplyDraftAppearanceImmediate() noexcept;
    void ApplyDraftInputImmediate() noexcept;
    void ApplyDraftNotificationsImmediate() noexcept;

    bool OpenConfirmationModal(const ConfirmationSpecification& Specification);

    void Render(Rectangle2D HostBoundsPhysical, double Δt, float RefreshRateHertz = 60.0f);

    [[nodiscard]] bool                           QueryOpen() const noexcept;
    [[nodiscard]] DrawerDetentStop               QueryDetent() const noexcept;
    [[nodiscard]] bool                           QueryActiveContact() const noexcept;
    [[nodiscard]] bool                           QueryFullScreenBlocking() const noexcept;
    [[nodiscard]] Rectangle2D                    QueryShadePhysicalBounds() const noexcept;
    [[nodiscard]] Rectangle2D                    QueryTabPhysicalBounds() const noexcept;
    [[nodiscard]] float                          QueryShadeProgress() const noexcept;
    [[nodiscard]] ControlCentrePage              QueryActivePage() const noexcept;
    [[nodiscard]] AppearanceSectionTab           QueryAppearanceTab() const noexcept;
    [[nodiscard]] float                          QueryInterfaceScaleFactor() const noexcept;
    [[nodiscard]] const ThemeRepository&            QueryThemeRepository() const noexcept;
    [[nodiscard]] const AppearanceSettings&      QueryAppliedAppearance() const noexcept;
    [[nodiscard]] AppearanceSettings&            AccessDraftAppearance() noexcept;
    [[nodiscard]] const InputPreferences&        QueryAppliedInput() const noexcept;
    [[nodiscard]] InputPreferences&              AccessDraftInput() noexcept;
    [[nodiscard]] const NotificationPreferences& QueryAppliedNotifications() const noexcept;
    [[nodiscard]] NotificationPreferences&       AccessDraftNotifications() noexcept;
    [[nodiscard]] const RenderPresentationSettings& QueryAppliedRenderSettings() const noexcept;
    [[nodiscard]] NotificationSequence&          AccessNotificationStream() noexcept;
    [[nodiscard]] ConfirmationDialogue&          AccessConfirmationModal() noexcept;
    [[nodiscard]] bool                           QueryDetachedWindowsAllowed() const noexcept;

    void ConfigureDetachedWindowsAllowed(bool Allowed) noexcept;
    void ConfigureScrollOffset(float Offset) noexcept;
    void BeginInputShortcutCapture(uint32_t SlotIndex) noexcept;

private:
    enum class PendingDialogueIntent : uint8_t
    {
        None                      = 0,
        ConfirmApplyAppearance    = 1,
        ConfirmApplyInput         = 2,
        ConfirmApplyNotifications = 3,
        ConfirmDiscardChanges     = 4,
        ExternalCustom            = 5,
    };

    void               SyncAppliedControlColors() noexcept;
    void               RequestBackNavigation() noexcept;
    [[nodiscard]] bool QueryCurrentPageDirty() const noexcept;
    void               ResolveConfirmationResponse(DialogueResponse Response);

    void ConstructPageContents(
        PixelSpace&           Surface,
        ControlCentrePage     Page,
        Rectangle2D           ContainerBounds,
        const ControlPointer& Pointer,
        float                 Opacity);

    void ConstructQuickControlsPage(
        PixelSpace&           Surface,
        Rectangle2D           ContainerBounds,
        const ControlPointer& Pointer,
        float                 Opacity);

    void ConstructSettingsDirectoryPage(
        PixelSpace&           Surface,
        Rectangle2D           ContainerBounds,
        const ControlPointer& Pointer,
        float                 Opacity);

    void ConstructSubPageContainer(
        PixelSpace&           Surface,
        ControlCentrePage     Page,
        Rectangle2D           ContainerBounds,
        const ControlPointer& Pointer,
        float                 Opacity);

    float ConstructAppearanceDisplayBody(
        PixelSpace&           Surface,
        Rectangle2D           BodyBounds,
        float                 ScrollY,
        const ControlPointer& Pointer,
        float                 Opacity);

    float ConstructAppearanceTypographyBody(
        PixelSpace&           Surface,
        Rectangle2D           BodyBounds,
        float                 ScrollY,
        const ControlPointer& Pointer,
        float                 Opacity);

    float ConstructAppearanceThemeBody(
        PixelSpace&           Surface,
        Rectangle2D           BodyBounds,
        float                 ScrollY,
        const ControlPointer& Pointer,
        float                 Opacity);

    float ConstructInputSettingsBody(
        PixelSpace&           Surface,
        Rectangle2D           BodyBounds,
        float                 ScrollY,
        const ControlPointer& Pointer,
        float                 Opacity);

    void ConstructInputProfileOverlay(
        PixelSpace&           Surface,
        const ControlPointer& Pointer,
        float                 Opacity);

    float ConstructNotificationsBody(
        PixelSpace&           Surface,
        Rectangle2D           BodyBounds,
        float                 ScrollY,
        const ControlPointer& Pointer,
        float                 Opacity);

    float ConstructWorkspaceBody(
        PixelSpace&           Surface,
        Rectangle2D           BodyBounds,
        float                 ScrollY,
        const ControlPointer& Pointer,
        float                 Opacity);

    float ConstructRenderSettingsBody(
        PixelSpace&           Surface,
        Rectangle2D           BodyBounds,
        float                 ScrollY,
        const ControlPointer& Pointer,
        float                 Opacity);

    TypographyRepository*     Typefaces                 = nullptr;                        // [-]   - Attached font repository
    std::filesystem::path     AttachedRepositoryPath    {};                               // [-]   - Active .projectspace path
    ThemeRepository           AppliedTheme              {};                               // [-]   - Committed workspace theme
    AppearanceSettings        AppliedAppearance         {};                               // [-]   - Committed appearance preferences
    AppearanceSettings        DraftAppearance           {};                               // [-]   - Unsaved appearance edits
    InputPreferences          AppliedInput              {};                               // [-]   - Committed input preferences
    InputPreferences          DraftInput                {};                               // [-]   - Unsaved input edits
    NotificationPreferences   AppliedNotifications      {};                               // [-]   - Committed notification preferences
    NotificationPreferences   DraftNotifications        {};                               // [-]   - Unsaved notification edits
    RenderPresentationSettings AppliedRenderSettings    {};                               // [-]   - Committed swapchain & frame-cap settings
    bool                      DetachedWindowsAllowed    = false;                          // [-]   - Multi-window OS tear-off toggle
    PanelExpansionTab         Notch                     {};                               // [-]   - Top pull-down trapezoidal notch
    SpringIntegrator          SheetSprings              {};                               // [-]   - Width/height sheet spring solver
    uint32_t                  WidthSpringAxis           = 0u;                             // [idx] - Sheet width spring axis index
    uint32_t                  HeightSpringAxis          = 0u;                             // [idx] - Sheet height spring axis index
    bool                      SheetGeometrySeeded       = false;                          // [-]   - Initial spring seeding guard
    ControlCentrePage         ActivePage                = ControlCentrePage::QuickControls;// [-]  - Active tray page
    AppearanceSectionTab      ActiveAppearanceTab       = AppearanceSectionTab::Display;  // [-]   - Active Appearance tab
    float                     ScrollOffset              = 0.0f;                           // [px]  - Sub-page vertical scroll offset
    float                     LastContentHeight         = 0.0f;                           // [px]  - Measured sub-page content height
    float                     StreamScrollOffset        = 0.0f;                           // [px]  - Notification stream scroll offset
    float                     FontStripScroll           = 0.0f;                           // [px]  - Typeface strip horizontal offset
    float                     FontStripTarget           = 0.0f;                           // [px]  - Typeface strip target offset
    float                     FontStripContentWidth     = 0.0f;                           // [px]  - Total horizontal strip width
    float                     FontStripViewWidth        = 0.0f;                           // [px]  - Visible horizontal strip width
    int                       ActiveSliderOrdinal       = -1;                             // [idx] - Dragged slider identifier (-1 = none)
    bool                      InputProfileSelectorOpen  = false;                          // [-]   - Profile dropdown open toggle
    Rectangle2D               InputProfileBounds        {};                               // [px]  - Profile dropdown button bounds
    int                       CaptureShortcutSlot       = -1;                             // [idx] - Active chord capture slot (-1 = none)
    int                       PressedShortcutSlot       = -1;                             // [idx] - Pointer-down chord slot (-1 = none)
    Point2D                   PreviewPointerDelta       {};                               // [px]  - Transformed pointer delta preview
    std::string               StatusDiagnostic          {};                               // [-]   - Footer validation message
    NotificationSequence      Notifications             {};                               // [-]   - Toast & history sequence
    ConfirmationDialogue      Dialogue                  {};                               // [-]   - Modal confirmation dialogue
    PendingDialogueIntent     DialogueIntent            = PendingDialogueIntent::None;    // [-]   - Pending modal callback intent
    ControlCentrePage         DiscardTargetPage         = ControlCentrePage::Settings;    // [-]   - Target page after discard confirmation
    std::function<void(bool)> DetachedWindowsCallback   {};                               // [-]   - Host detached-window callback
    std::function<void()>     ResetLayoutCallback       {};                               // [-]   - Host layout-reset callback
    std::function<void(const RenderPresentationSettings&)> RenderSettingsCallback {};     // [-]   - Host swapchain & frame-pacer callback
    Rectangle2D               LastHostBoundsPhysical    {};                               // [px]  - Most recent physical host viewport rect
    float                     LastScaleFactor           = 1.0f;                           // [-]   - Most recent interface scale factor
    Rectangle2D               LastSheetLogicalBounds    {};                               // [px]  - Most recent active sheet logical bounds
    std::array<Rectangle2D, 8u> LastInteractiveBounds   {};                               // [px]  - Interactive QuickControls hitboxes
    uint32_t                  LastInteractiveCount      = 0u;                             // [cnt] - Recorded interactive hitbox count
};

//------------------------------------------------------------------------------------------------------------------------
//                                                 INLINE IMPLEMENTATIONS
//------------------------------------------------------------------------------------------------------------------------

inline void ControlCentrePanel::AttachTypefaces(TypographyRepository* Repository) noexcept
{
    Typefaces = Repository;
}

inline void ControlCentrePanel::ActivateAppearanceTab(AppearanceSectionTab Tab) noexcept
{
    ActiveAppearanceTab = Tab;
    ScrollOffset        = 0.0f;
}

inline bool ControlCentrePanel::QueryOpen() const noexcept
{
    return Notch.QueryOpen();
}

inline DrawerDetentStop ControlCentrePanel::QueryDetent() const noexcept
{
    return Notch.QueryDetent();
}

inline bool ControlCentrePanel::QueryActiveContact() const noexcept
{
    return Notch.QueryActiveContact();
}

inline float ControlCentrePanel::QueryShadeProgress() const noexcept
{
    return Notch.QueryProgress();
}

inline ControlCentrePage ControlCentrePanel::QueryActivePage() const noexcept
{
    return ActivePage;
}

inline AppearanceSectionTab ControlCentrePanel::QueryAppearanceTab() const noexcept
{
    return ActiveAppearanceTab;
}

inline float ControlCentrePanel::QueryInterfaceScaleFactor() const noexcept
{
    return std::clamp(AppliedAppearance.InterfaceScale / 100.0f, 0.75f, 1.50f);
}

inline const ThemeRepository& ControlCentrePanel::QueryThemeRepository() const noexcept
{
    return AppliedTheme;
}

inline const AppearanceSettings& ControlCentrePanel::QueryAppliedAppearance() const noexcept
{
    return AppliedAppearance;
}

inline AppearanceSettings& ControlCentrePanel::AccessDraftAppearance() noexcept
{
    return DraftAppearance;
}

inline const InputPreferences& ControlCentrePanel::QueryAppliedInput() const noexcept
{
    return AppliedInput;
}

inline InputPreferences& ControlCentrePanel::AccessDraftInput() noexcept
{
    return DraftInput;
}

inline const NotificationPreferences& ControlCentrePanel::QueryAppliedNotifications() const noexcept
{
    return AppliedNotifications;
}

inline NotificationPreferences& ControlCentrePanel::AccessDraftNotifications() noexcept
{
    return DraftNotifications;
}

inline const RenderPresentationSettings& ControlCentrePanel::QueryAppliedRenderSettings() const noexcept
{
    return AppliedRenderSettings;
}

inline NotificationSequence& ControlCentrePanel::AccessNotificationStream() noexcept
{
    return Notifications;
}

inline ConfirmationDialogue& ControlCentrePanel::AccessConfirmationModal() noexcept
{
    return Dialogue;
}

inline bool ControlCentrePanel::QueryDetachedWindowsAllowed() const noexcept
{
    return DetachedWindowsAllowed;
}

inline void ControlCentrePanel::ConfigureScrollOffset(float Offset) noexcept
{
    ScrollOffset = std::max(0.0f, Offset);
}

} // namespace Frontier
