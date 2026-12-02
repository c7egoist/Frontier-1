/*============================================================================================================================================
                                                            FOLDERINSPECTOR.H
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Folder / Collection Inspector (FolderInspector.jsx)

#pragma once

#include "Engine/Components/Controls/InspectorSectionPrimitives.h"
#include "Engine/Components/Panes/OutlinerPanel.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace Frontier
{

struct FolderCollectionState
{
    bool                              AccentInitialized = false;
    ColorRgba                         CollectionAccent  { 155u, 172u, 180u, 255u }; // #9BACB4
    uint32_t                          AccentPresetIndex = 0u;
    bool                              NotesExpanded     = false;
    std::vector<InspectorNoteCardItem> NoteCards        { InspectorNoteCardItem{} };
    std::string                       SearchQuery       {};
    bool                              SearchFocused     = false;
    uint32_t                          ScopeMode         = 0u; // 0 = All descendants, 1 = Direct children
    std::string                       TypeFilter        {};   // "" = All types, else CollectionType label
    uint32_t                          VisibilityMode    = 0u; // 0 = All entries, 1 = Visible, 2 = Hidden
    uint32_t                          SortMode          = 0u; // 0 = Name A-Z, 1 = Type, 2 = Hierarchy depth
    uint32_t                          PageIndex         = 0u;
    uint32_t                          PageSizeIndex     = 0u; // 0 = 25, 1 = 50, 2 = 100
};

class FolderInspector
{
public:
    FolderInspector() noexcept = default;
    [[nodiscard]] static const char* QuerySubtitle() noexcept { return "Scene collection"; }

    [[nodiscard]] float Construct(
        PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
        OutlinerRecordEntry& FolderEntry, OutlinerPanel& Outliner,
        const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched);

    [[nodiscard]] FolderCollectionState& AccessState(uint64_t FolderTokenId) { return States[FolderTokenId]; }

private:
    std::unordered_map<uint64_t, FolderCollectionState> States {};
};

} // namespace Frontier
