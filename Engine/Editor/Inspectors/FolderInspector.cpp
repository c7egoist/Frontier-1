/*============================================================================================================================================
                                                           FOLDERINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Folder / Collection Inspector (FolderInspector.jsx)

#include "Engine/Editor/Inspectors/FolderInspector.h"
#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace Frontier
{

namespace
{

[[nodiscard]] std::string ToLowerAscii(std::string_view S)
{
    std::string Out(S);
    for (char& C : Out) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
    return Out;
}

[[nodiscard]] std::string SlugifyId(std::string_view S)
{
    std::string Out{};
    bool LastDash = false;
    for (char Ch : S)
    {
        if (std::isalnum(static_cast<unsigned char>(Ch)))
        {
            Out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(Ch))));
            LastDash = false;
        }
        else if (!Out.empty() && !LastDash)
        {
            Out.push_back('-');
            LastDash = true;
        }
    }
    while (!Out.empty() && Out.back() == '-') Out.pop_back();
    return Out.empty() ? "collection" : Out;
}

[[nodiscard]] std::string ResolveCollectionTypeLabel(const OutlinerRecordEntry& E)
{
    if (E.Category == ConstructSlotCategory::Folder) return "Folder";
    const std::string Tag = ToLowerAscii(E.DomainTag);
    const std::string Ttl = ToLowerAscii(E.Title);

    if (Tag.find("localcloud") != std::string::npos || Tag.find("local-cloud") != std::string::npos || Ttl == "local cloud") return "Local cloud";
    if (Tag.find("cloud")      != std::string::npos || Ttl == "clouds")            return "Cloud layer";
    if (Tag.find("wind")       != std::string::npos || Ttl == "wind")              return "Wind";
    if (Tag.find("aerial")     != std::string::npos || Ttl == "atmospheric fog" || (Tag.find("atmo") != std::string::npos && Tag.find("fog") != std::string::npos)) return "Atmospheric fog";
    if (Tag.find("localfog")   != std::string::npos || Tag.find("local-fog") != std::string::npos || Ttl == "local fog") return "Local fog";
    if (Tag.find("fog")        != std::string::npos || Ttl == "height fog" || Ttl == "fog")  return "Fog";
    if (Tag.find("atmo")       != std::string::npos || Ttl == "atmosphere")        return "Atmosphere";
    if (Tag.find("sun")        != std::string::npos || Ttl == "sun")               return "Sun";
    if (Tag.find("moon")       != std::string::npos || Ttl == "moon")              return "Moon";
    if (Tag.find("star")       != std::string::npos || Ttl == "stars")             return "Stars";
    if (Tag.find("rainbow")    != std::string::npos || Ttl == "rainbow")           return "Rainbow";
    if (Tag.find("godray")     != std::string::npos || Ttl == "god rays")          return "God rays";
    if (Tag.find("precip")     != std::string::npos || Ttl == "precipitation")     return "Precipitation";
    if (Tag.find("envlight")   != std::string::npos || Ttl.find("environment") != std::string::npos) return "Environment light";
    if (Tag.find("light")      != std::string::npos || E.Category == ConstructSlotCategory::PointLuminaire) return "Light";
    if (Tag.find("camera")     != std::string::npos || E.Category == ConstructSlotCategory::OpticsCamera)   return "Camera";
    if (Tag.find("flare") != std::string::npos || Tag.find("blur") != std::string::npos ||
        Tag.find("exposure") != std::string::npos || Tag.find("post") != std::string::npos)                 return "Effect";
    return E.CategoryLabel.empty() ? "Object" : E.CategoryLabel;
}

void ConstructFolderOutlineIcon(PixelSpace& Surface, Rectangle2D Box, ColorRgba Accent) noexcept
{
    Surface.FillRectangle(Box, ColorRgba{ 27u, 29u, 31u, 255u }, 7.0f);
    Surface.StrokeRectangle(Box, ColorRgba{ 255u, 255u, 255u, 20u }, 7.0f, 1.0f);
    const Point2D C = Box.Center();
    const Rectangle2D Body { C.X - 6.5f, C.Y - 3.2f, 13.0f, 8.8f };
    Surface.FillRectangle({ Body.X, Body.Y - 2.0f, 5.4f, 3.0f }, ColorRgba{ Accent.Red, Accent.Green, Accent.Blue, 52u }, 1.5f);
    Surface.FillRectangle(Body, ColorRgba{ Accent.Red, Accent.Green, Accent.Blue, 42u }, 2.0f);
    Surface.StrokeRectangle(Body, Accent, 2.0f, 1.25f);
    Surface.StrokeLine({ Body.X + 0.8f, Body.Y - 2.0f }, { Body.X + 5.2f, Body.Y - 2.0f }, Accent, 1.25f);
}

void ConstructEntryMiniGlyph(PixelSpace& Surface, Point2D C, std::string_view TypeLabel, ColorRgba Ink) noexcept
{
    if (TypeLabel == "Sun")
    {
        Surface.StrokeCircle(C, 3.4f, Ink, 1.25f);
        for (int I = 0; I < 8; ++I)
        {
            const float A = static_cast<float>(I) * (Frontier::Constants::PiFloat * 0.25f);
            Surface.StrokeLine({ C.X + std::cos(A) * 5.0f, C.Y + std::sin(A) * 5.0f },
                               { C.X + std::cos(A) * 6.8f, C.Y + std::sin(A) * 6.8f }, Ink, 1.1f);
        }
    }
    else if (TypeLabel == "Moon")
    {
        Surface.StrokeCircle(C, 5.2f, Ink, 1.25f);
        Surface.FillCircle({ C.X + 2.2f, C.Y - 1.4f }, 4.2f, ColorRgba{ 26u, 27u, 28u, 255u });
    }
    else if (TypeLabel == "Stars")
    {
        Surface.StrokeLine({ C.X - 5.2f, C.Y }, { C.X + 5.2f, C.Y }, Ink, 1.2f);
        Surface.StrokeLine({ C.X, C.Y - 5.2f }, { C.X, C.Y + 5.2f }, Ink, 1.2f);
        Surface.StrokeLine({ C.X - 2.8f, C.Y - 2.8f }, { C.X + 2.8f, C.Y + 2.8f }, Ink, 1.0f);
        Surface.StrokeLine({ C.X + 2.8f, C.Y - 2.8f }, { C.X - 2.8f, C.Y + 2.8f }, Ink, 1.0f);
    }
    else if (TypeLabel == "Cloud layer" || TypeLabel == "Local cloud")
    {
        Surface.StrokeCircle({ C.X - 2.2f, C.Y + 0.8f }, 3.2f, Ink, 1.2f);
        Surface.StrokeCircle({ C.X + 1.8f, C.Y - 0.8f }, 3.8f, Ink, 1.2f);
        Surface.FillRectangle({ C.X - 5.0f, C.Y + 1.0f, 10.4f, 3.6f }, ColorRgba{ 26u, 27u, 28u, 255u }, 0.0f);
        Surface.StrokeLine({ C.X - 5.4f, C.Y + 3.8f }, { C.X + 5.8f, C.Y + 3.8f }, Ink, 1.25f);
    }
    else if (TypeLabel == "Wind")
    {
        Surface.StrokeLine({ C.X - 6.0f, C.Y - 2.2f }, { C.X + 4.4f, C.Y - 2.2f }, Ink, 1.25f);
        Surface.StrokeLine({ C.X - 6.0f, C.Y + 1.2f }, { C.X + 6.2f, C.Y + 1.2f }, Ink, 1.25f);
        Surface.StrokeLine({ C.X - 4.0f, C.Y + 4.4f }, { C.X + 2.8f, C.Y + 4.4f }, Ink, 1.25f);
    }
    else if (TypeLabel == "Fog" || TypeLabel == "Atmospheric fog" || TypeLabel == "Local fog")
    {
        Surface.StrokeLine({ C.X - 6.0f, C.Y - 3.0f }, { C.X + 6.0f, C.Y - 3.0f }, Ink, 1.25f);
        Surface.StrokeLine({ C.X - 4.5f, C.Y + 0.5f }, { C.X + 6.0f, C.Y + 0.5f }, Ink, 1.25f);
        Surface.StrokeLine({ C.X - 6.0f, C.Y + 4.0f }, { C.X + 4.2f, C.Y + 4.0f }, Ink, 1.25f);
    }
    else if (TypeLabel == "Precipitation")
    {
        Surface.StrokeLine({ C.X - 3.6f, C.Y - 3.8f }, { C.X - 5.6f, C.Y + 4.2f }, Ink, 1.25f);
        Surface.StrokeLine({ C.X + 0.6f, C.Y - 4.4f }, { C.X - 1.4f, C.Y + 4.6f }, Ink, 1.25f);
        Surface.StrokeLine({ C.X + 4.8f, C.Y - 3.4f }, { C.X + 2.8f, C.Y + 4.0f }, Ink, 1.25f);
    }
    else if (TypeLabel == "Rainbow")
    {
        for (int R = 0; R < 2; ++R)
        {
            const float Rad = 6.0f - static_cast<float>(R) * 2.4f;
            for (int S = 0; S < 8; ++S)
            {
                const float A0 = Frontier::Constants::PiFloat + (static_cast<float>(S) / 8.0f) * Frontier::Constants::PiFloat;
                const float A1 = Frontier::Constants::PiFloat + (static_cast<float>(S + 1) / 8.0f) * Frontier::Constants::PiFloat;
                Surface.StrokeLine({ C.X + std::cos(A0) * Rad, C.Y + 3.2f + std::sin(A0) * Rad },
                                   { C.X + std::cos(A1) * Rad, C.Y + 3.2f + std::sin(A1) * Rad }, Ink, 1.2f);
            }
        }
    }
    else if (TypeLabel == "God rays")
    {
        Surface.StrokeLine({ C.X - 2.0f, C.Y - 5.4f }, { C.X - 5.8f, C.Y + 5.2f }, Ink, 1.2f);
        Surface.StrokeLine({ C.X,        C.Y - 5.4f }, { C.X,        C.Y + 5.4f }, Ink, 1.2f);
        Surface.StrokeLine({ C.X + 2.0f, C.Y - 5.4f }, { C.X + 5.8f, C.Y + 5.2f }, Ink, 1.2f);
    }
    else if (TypeLabel == "Folder")
    {
        Surface.StrokeRectangle({ C.X - 5.8f, C.Y - 3.2f, 11.6f, 8.0f }, Ink, 1.8f, 1.2f);
    }
    else
    {
        Surface.StrokeCircle(C, 4.8f, Ink, 1.25f);
        Surface.FillCircle(C, 1.6f, Ink);
    }
}

void ConstructSectionHeadWithDot(
    PixelSpace& Surface, float CardX, float CardY, float CardW,
    ColorRgba DotInk, const char* Title, const char* RightBadge = nullptr) noexcept
{
    Surface.FillCircle({ CardX + 20.0f, CardY + 25.0f }, 3.2f, DotInk);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { CardX + 31.0f, CardY + 17.5f }, 12.6f,
        ColorRgba{ 234u, 236u, 238u, 255u }, Title);
    if (RightBadge != nullptr && RightBadge[0] != '\0')
    {
        const float BW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.2f, RightBadge);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { CardX + CardW - 18.0f - BW, CardY + 19.0f }, 10.2f,
            InspectorMetrics::DimInk, RightBadge);
    }
}

void ConstructFilterDropdownPill(
    PixelSpace& Surface, Rectangle2D Box, const char* Label, const char* ValueText,
    const PaneInputReading& Input, bool& OutClicked) noexcept
{
    OutClicked = false;
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Box.X, Box.Y }, 9.6f, InspectorMetrics::DimInk, Label);
    const Rectangle2D Pill { Box.X, Box.Y + 15.0f, Box.Width, 30.0f };
    const Point2D Cursor { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    const bool Hovered = Pill.Contains(Cursor);
    Surface.FillRectangle(Pill, Hovered ? ColorRgba{ 30u, 32u, 34u, 255u } : ColorRgba{ 22u, 23u, 24u, 255u }, 9.0f);
    Surface.StrokeRectangle(Pill, ColorRgba{ 255u, 255u, 255u, 18u }, 9.0f, 1.0f);

    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { Pill.X + 10.0f, Pill.Y + 8.5f }, 10.8f,
        ColorRgba{ 230u, 232u, 234u, 255u }, ValueText);

    const float CX = Pill.Right() - 12.0f, CY = Pill.Center().Y;
    Surface.StrokeLine({ CX - 3.2f, CY - 1.4f }, { CX, CY + 2.0f }, InspectorMetrics::MutedInk, 1.25f);
    Surface.StrokeLine({ CX, CY + 2.0f }, { CX + 3.2f, CY - 1.4f }, InspectorMetrics::MutedInk, 1.25f);

    if (Hovered && Input.PrimaryPointer.Pressed) OutClicked = true;
}

struct DescendantItem
{
    const OutlinerRecordEntry* Entry        = nullptr;
    std::string                TypeLabel    {};
    std::string                ParentTitle  {};
    uint32_t                   DepthBelow   = 1u;
    bool                       EffectiveVis = true;
    bool                       InheritedHid = false;
};

} // namespace

float FolderInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& FolderEntry, OutlinerPanel& Outliner,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    OutPageSwitched = false;
    FolderCollectionState& State = States[FolderEntry.Token.Identifier];
    if (!State.AccentInitialized)
    {
        State.CollectionAccent  = ColorRgba{ 155u, 172u, 180u, 255u }; // #9BACB4 Project Zero default
        State.AccentInitialized = true;
    }

    const Point2D Cursor { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    float CursorY = TopY;

    // ── Collect live descendant inventory under FolderEntry.Token ──
    const auto AllEntries = Outliner.QueryEntries();
    std::vector<DescendantItem> Descendants{};
    Descendants.reserve(AllEntries.size());

    uint32_t DirectChildren = 0u;
    uint32_t NestedFolders  = 0u;
    uint32_t MaxDepthBelow  = 0u;
    uint32_t VisibleTotal   = 0u;
    uint32_t HiddenTotal    = 0u;

    std::vector<std::pair<std::string, uint32_t>> TypeCounts{};
    for (const auto& Candidate : AllEntries)
    {
        if (Candidate.Token == FolderEntry.Token) continue;

        uint32_t Depth = 0u;
        bool AncestorHidden = !FolderEntry.VisibilityEnabled;
        OutlinerSlotToken Walk = Candidate.EnclosingToken;
        bool InsideFolder = false;
        std::string DirectParentTitle = FolderEntry.Title;

        if (const OutlinerRecordEntry* DirectP = Outliner.FindEntry(Candidate.EnclosingToken))
        {
            DirectParentTitle = DirectP->Title;
        }

        uint32_t Guard = 0u;
        while (Walk.Valid() && Guard++ < 64u)
        {
            ++Depth;
            if (Walk == FolderEntry.Token)
            {
                InsideFolder = true;
                break;
            }
            const OutlinerRecordEntry* Anc = Outliner.FindEntry(Walk);
            if (Anc == nullptr) break;
            if (!Anc->VisibilityEnabled) AncestorHidden = true;
            Walk = Anc->EnclosingToken;
        }
        if (!InsideFolder) continue;

        if (Depth == 1u) ++DirectChildren;
        if (Candidate.Category == ConstructSlotCategory::Folder) ++NestedFolders;
        MaxDepthBelow = std::max(MaxDepthBelow, Depth);

        const bool EffVis = Candidate.VisibilityEnabled && !AncestorHidden;
        if (EffVis) ++VisibleTotal;
        else        ++HiddenTotal;

        const std::string TLabel = ResolveCollectionTypeLabel(Candidate);
        auto Existing = std::find_if(TypeCounts.begin(), TypeCounts.end(),
            [&](const auto& Pair) { return Pair.first == TLabel; });
        if (Existing != TypeCounts.end()) ++Existing->second;
        else                              TypeCounts.emplace_back(TLabel, 1u);

        Descendants.push_back(DescendantItem{
            &Candidate, TLabel, DirectParentTitle, Depth, EffVis, AncestorHidden && Candidate.VisibilityEnabled
        });
    }

    // ── 1. .collection-heading ──
    std::string TopBread = InspectorInstanceRegister::ResolveEnclosingBreadcrumb(Outliner, FolderEntry.Token);
    for (char& Ch : TopBread) Ch = static_cast<char>(std::toupper(static_cast<unsigned char>(Ch)));
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX, CursorY }, 9.2f, InspectorMetrics::DimInk, TopBread.c_str());
    CursorY += 20.0f;

    // "COLLECTION" pill + "SCENE INVENTORY"
    const ColorRgba Accent = State.CollectionAccent;
    const Rectangle2D CollBadge { LeftX, CursorY, 76.0f, 19.0f };
    Surface.FillRectangle(CollBadge, ColorRgba{ Accent.Red, Accent.Green, Accent.Blue, 34u }, 9.5f);
    Surface.StrokeRectangle(CollBadge, ColorRgba{ Accent.Red, Accent.Green, Accent.Blue, 76u }, 9.5f, 1.0f);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Medium, { CollBadge.X + 9.0f, CollBadge.Y + 4.5f }, 8.6f,
        ColorRgba{ 214u, 224u, 230u, 255u }, "COLLECTION");
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { CollBadge.Right() + 8.0f, CollBadge.Y + 4.5f }, 8.8f,
        InspectorMetrics::DimInk, "SCENE INVENTORY");
    CursorY += 29.0f;

    // Folder icon + Title ("World")
    ConstructFolderOutlineIcon(Surface, { LeftX, CursorY + 2.0f, 28.0f, 28.0f }, Accent);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Light, { LeftX + 38.0f, CursorY - 2.0f }, 30.0f,
        ColorRgba{ 244u, 245u, 246u, 255u }, FolderEntry.Title.c_str());
    CursorY += 40.0f;

    // Subtitle
    const char* SubText = (!FolderEntry.Subtitle.empty())
        ? FolderEntry.Subtitle.c_str()
        : ((ToLowerAscii(FolderEntry.Title) == "world") ? "Atmospheric, celestial and weather layers" : "Scene collection");
    CursorY = InspectorPrimitives::ConstructWrappedParagraph(
        Surface, LeftX, CursorY, InnerWidth, 12.0f, 16.5f, InspectorMetrics::MutedInk, SubText);
    CursorY += 8.0f;

    // "+ Add notes" pill button
    const char* NotesBtnLabel = State.NotesExpanded ? "Hide notes" : "+ Add notes";
    const float NBW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.6f, NotesBtnLabel);
    const Rectangle2D AddNotesBtn { LeftX, CursorY, NBW + 24.0f, 26.0f };
    const bool AddNotesHov = AddNotesBtn.Contains(Cursor);
    Surface.FillRectangle(AddNotesBtn, AddNotesHov ? ColorRgba{ 34u, 36u, 38u, 255u } : ColorRgba{ 24u, 25u, 26u, 255u }, 13.0f);
    Surface.StrokeRectangle(AddNotesBtn, ColorRgba{ 255u, 255u, 255u, 20u }, 13.0f, 1.0f);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { AddNotesBtn.X + 12.0f, AddNotesBtn.Y + 6.5f }, 10.6f,
        ColorRgba{ 218u, 222u, 226u, 255u }, NotesBtnLabel);
    if (AddNotesHov && Input.PrimaryPointer.Pressed) State.NotesExpanded = !State.NotesExpanded;
    CursorY = AddNotesBtn.Bottom() + 14.0f;

    if (State.NotesExpanded)
    {
        CursorY = InspectorPrimitives::ConstructInteractiveNotesCard(
            Surface, LeftX, CursorY, InnerWidth,
            State.NoteCards, FolderEntry.AuthorNotes, Input, OutMutated);
    }

    // ── 2. .collection-trail (clickable ancestor folder pills + active folder pill) ──
    std::vector<const OutlinerRecordEntry*> Trail{};
    {
        const OutlinerRecordEntry* Cur = &FolderEntry;
        uint32_t Guard = 0u;
        while (Cur != nullptr && Guard++ < 16u)
        {
            Trail.push_back(Cur);
            Cur = Cur->EnclosingToken.Valid() ? Outliner.FindEntry(Cur->EnclosingToken) : nullptr;
        }
        std::reverse(Trail.begin(), Trail.end());
    }
    float TrailX = LeftX;
    for (std::size_t I = 0u; I < Trail.size(); ++I)
    {
        const OutlinerRecordEntry* Node = Trail[I];
        const bool IsSelf = (I + 1u == Trail.size());
        const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.8f, Node->Title.c_str());
        const Rectangle2D Pill { TrailX, CursorY, TW + 22.0f, 25.0f };
        Surface.FillRectangle(Pill, IsSelf ? ColorRgba{ 33u, 36u, 39u, 255u } : ColorRgba{ 24u, 25u, 26u, 255u }, 12.5f);
        Surface.StrokeRectangle(Pill, IsSelf ? ColorRgba{ Accent.Red, Accent.Green, Accent.Blue, 90u } : ColorRgba{ 255u, 255u, 255u, 18u }, 12.5f, 1.0f);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { Pill.X + 11.0f, Pill.Y + 6.0f }, 10.8f,
            IsSelf ? ColorRgba{ 238u, 240u, 242u, 255u } : InspectorMetrics::MutedInk, Node->Title.c_str());
        if (!IsSelf && Pill.Contains(Cursor) && Input.PrimaryPointer.Pressed)
        {
            Outliner.SelectSingle(Node->Token);
        }
        TrailX = Pill.Right() + 6.0f;
    }
    CursorY += 37.0f;

    // ── 3. Card 1: Collection contents (259px) ──
    const uint32_t TotalCount = static_cast<uint32_t>(Descendants.size());
    const Rectangle2D ContentsCard { LeftX, CursorY, InnerWidth, 259.0f };
    Surface.FillRectangle(ContentsCard, InspectorMetrics::SectionFill, InspectorMetrics::SectionRadius);
    Surface.StrokeRectangle(ContentsCard, InspectorMetrics::SectionBorder, InspectorMetrics::SectionRadius, 1.0f);
    ConstructSectionHeadWithDot(Surface, ContentsCard.X, ContentsCard.Y, ContentsCard.Width, Accent, "Collection contents");

    char TotalStr[24]{};
    std::snprintf(TotalStr, sizeof(TotalStr), "%u", TotalCount);
    (void)InspectorPrimitives::ConstructMetricReadout(Surface, LeftX + 18.0f, ContentsCard.Y + 56.0f, TotalStr, "entries", nullptr, 38.0f);

    const auto DrawStatRow = [&](float RowY, uint32_t Val, const char* Label, bool TopRule)
    {
        if (TopRule)
        {
            Surface.StrokeLine({ LeftX + 18.0f, RowY }, { LeftX + InnerWidth - 18.0f, RowY }, ColorRgba{ 255u, 255u, 255u, 14u }, 1.0f);
        }
        char VBuf[24]{};
        std::snprintf(VBuf, sizeof(VBuf), "%u", Val);
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { LeftX + 18.0f, RowY + 11.0f }, 13.0f, ColorRgba{ 238u, 240u, 242u, 255u }, VBuf);
        const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.0f, Label);
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftX + InnerWidth - 18.0f - LW, RowY + 12.0f }, 11.0f, InspectorMetrics::MutedInk, Label);
    };
    DrawStatRow(ContentsCard.Y + 124.0f, DirectChildren, "Direct children", true);
    DrawStatRow(ContentsCard.Y + 166.0f, NestedFolders,  "Nested folders",  true);
    DrawStatRow(ContentsCard.Y + 208.0f, MaxDepthBelow,  "Levels below",    true);
    CursorY = ContentsCard.Bottom() + 12.0f;

    // ── 4. Side-by-side interactive Visible / Hidden cards (110px) ──
    {
        const float Gap  = 10.0f;
        const float ColW = (InnerWidth - Gap) * 0.5f;
        const Rectangle2D VisCard { LeftX,              CursorY, ColW, 110.0f };
        const Rectangle2D HidCard { LeftX + ColW + Gap, CursorY, ColW, 110.0f };

        const int VisPct = (TotalCount > 0u) ? static_cast<int>(std::lround(100.0 * static_cast<double>(VisibleTotal) / static_cast<double>(TotalCount))) : 0;
        const int HidPct = (TotalCount > 0u) ? (100 - VisPct) : 0;

        for (int C = 0; C < 2; ++C)
        {
            const Rectangle2D& Box = (C == 0) ? VisCard : HidCard;
            const uint32_t TargetMode = (C == 0) ? 1u : 2u;
            const bool ActiveFilter = (State.VisibilityMode == TargetMode);
            const bool Hovered      = Box.Contains(Cursor);
            Surface.FillRectangle(Box, ActiveFilter ? ColorRgba{ 36u, 40u, 42u, 255u } : (Hovered ? ColorRgba{ 34u, 35u, 36u, 255u } : InspectorMetrics::SectionFill), InspectorMetrics::SectionRadius);
            Surface.StrokeRectangle(Box, ActiveFilter ? ColorRgba{ Accent.Red, Accent.Green, Accent.Blue, 130u } : InspectorMetrics::SectionBorder, InspectorMetrics::SectionRadius, 1.0f);

            Surface.FillCircle({ Box.X + 18.0f, Box.Y + 21.0f }, 3.5f, (C == 0) ? ColorRgba{ 138u, 198u, 148u, 255u } : ColorRgba{ 126u, 132u, 138u, 255u });
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Box.X + 28.0f, Box.Y + 14.0f }, 12.0f, ColorRgba{ 232u, 234u, 236u, 255u }, (C == 0) ? "Visible" : "Hidden");

            char NumBuf[24]{}, SubBuf[36]{};
            std::snprintf(NumBuf, sizeof(NumBuf), "%u", (C == 0) ? VisibleTotal : HiddenTotal);
            std::snprintf(SubBuf, sizeof(SubBuf), "%d%% of collection", (C == 0) ? VisPct : HidPct);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { Box.X + 16.0f, Box.Y + 42.0f }, 28.0f, ColorRgba{ 242u, 244u, 246u, 255u }, NumBuf);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Box.X + 16.0f, Box.Bottom() - 23.0f }, 9.8f, InspectorMetrics::DimInk, SubBuf);

            if (Hovered && Input.PrimaryPointer.Pressed)
            {
                State.VisibilityMode = ActiveFilter ? 0u : TargetMode;
                State.PageIndex      = 0u;
            }
        }
        CursorY = VisCard.Bottom() + 12.0f;
    }

    // ── 5. Card 3: Composition (stacked bar + 2-col clickable type pills + caption) ──
    {
        static constexpr std::array<ColorRgba, 5u> SwatchPalette = {{
            ColorRgba{ 185u, 199u, 174u, 255u }, // #b9c7ae
            ColorRgba{ 156u, 171u, 185u, 255u }, // #9cabb9
            ColorRgba{ 209u, 184u, 152u, 255u }, // #d1b898
            ColorRgba{ 166u, 161u, 152u, 255u }, // #a6a198
            ColorRgba{ 135u, 156u, 147u, 255u }, // #879c93
        }};
        const uint32_t TypeRowCount = static_cast<uint32_t>((TypeCounts.size() + 1u) / 2u);
        const float CompH = 148.0f + static_cast<float>(TypeRowCount) * 34.0f;
        const Rectangle2D CompCard { LeftX, CursorY, InnerWidth, CompH };
        Surface.FillRectangle(CompCard, InspectorMetrics::SectionFill, InspectorMetrics::SectionRadius);
        Surface.StrokeRectangle(CompCard, InspectorMetrics::SectionBorder, InspectorMetrics::SectionRadius, 1.0f);
        ConstructSectionHeadWithDot(Surface, CompCard.X, CompCard.Y, CompCard.Width, ColorRgba{ 185u, 199u, 174u, 255u }, "Composition");

        const float BX = LeftX + 18.0f;
        const float BW = InnerWidth - 36.0f;
        float BarX = BX;
        const float BarY = CompCard.Y + 50.0f;
        if (TotalCount > 0u)
        {
            for (std::size_t I = 0u; I < TypeCounts.size(); ++I)
            {
                const float Frac = static_cast<float>(TypeCounts[I].second) / static_cast<float>(TotalCount);
                const float SegW = (I + 1u == TypeCounts.size()) ? (BX + BW - BarX) : std::max(3.0f, std::floor(BW * Frac) - 1.5f);
                Surface.FillRectangle({ BarX, BarY, std::max(2.0f, SegW), 8.0f }, SwatchPalette[I % SwatchPalette.size()], 3.0f);
                BarX += SegW + 1.5f;
            }
        }
        else
        {
            Surface.FillRectangle({ BX, BarY, BW, 8.0f }, ColorRgba{ 255u, 255u, 255u, 18u }, 3.0f);
        }

        const float ColGap = 8.0f;
        const float PillW  = (BW - ColGap) * 0.5f;
        const float GridTopY = BarY + 20.0f;
        for (std::size_t I = 0u; I < TypeCounts.size(); ++I)
        {
            const std::size_t Col = I % 2u;
            const std::size_t Row = I / 2u;
            const Rectangle2D Pill {
                BX + static_cast<float>(Col) * (PillW + ColGap),
                GridTopY + static_cast<float>(Row) * 34.0f,
                PillW,
                28.0f
            };
            const bool Selected = (State.TypeFilter == TypeCounts[I].first);
            const bool Hovered  = Pill.Contains(Cursor);
            Surface.FillRectangle(Pill, Selected ? ColorRgba{ 40u, 44u, 48u, 255u } : (Hovered ? ColorRgba{ 30u, 32u, 34u, 255u } : ColorRgba{ 23u, 24u, 25u, 255u }), 9.0f);
            Surface.StrokeRectangle(Pill, Selected ? ColorRgba{ Accent.Red, Accent.Green, Accent.Blue, 130u } : ColorRgba{ 255u, 255u, 255u, 15u }, 9.0f, 1.0f);

            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { Pill.X + 10.0f, Pill.Y + 7.5f }, 10.2f,
                ColorRgba{ 214u, 218u, 222u, 255u }, TypeCounts[I].first.c_str());

            char CntStr[16]{};
            std::snprintf(CntStr, sizeof(CntStr), "%u", TypeCounts[I].second);
            const float CW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 10.4f, CntStr);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Medium, { Pill.Right() - 10.0f - CW, Pill.Y + 7.5f }, 10.4f,
                ColorRgba{ 238u, 240u, 242u, 255u }, CntStr);

            if (Hovered && Input.PrimaryPointer.Pressed)
            {
                State.TypeFilter = Selected ? std::string{} : TypeCounts[I].first;
                State.PageIndex  = 0u;
            }
        }

        const float NoteY = GridTopY + static_cast<float>(TypeRowCount) * 34.0f + 8.0f;
        (void)InspectorPrimitives::ConstructWrappedParagraph(
            Surface, BX, NoteY, BW, 9.8f, 14.2f, InspectorMetrics::DimInk,
            "0 constructed preview markers \xC2\xB7 visibility includes ancestor folders. Counts are scene records, not render workload or memory usage.");
        CursorY = CompCard.Bottom() + 12.0f;
    }

    // ── 6. Filter + sort descendants for Browse contents ──
    const std::string QueryLower = ToLowerAscii(State.SearchQuery);
    std::vector<DescendantItem> Filtered{};
    Filtered.reserve(Descendants.size());
    for (const auto& Item : Descendants)
    {
        if (State.ScopeMode == 1u && Item.DepthBelow != 1u) continue;
        if (!State.TypeFilter.empty() && Item.TypeLabel != State.TypeFilter) continue;
        if (State.VisibilityMode == 1u && !Item.EffectiveVis) continue;
        if (State.VisibilityMode == 2u &&  Item.EffectiveVis) continue;
        if (!QueryLower.empty())
        {
            const std::string Hay = ToLowerAscii(Item.Entry->Title + " " + Item.TypeLabel + " " + Item.Entry->Subtitle);
            if (Hay.find(QueryLower) == std::string::npos) continue;
        }
        Filtered.push_back(Item);
    }

    std::sort(Filtered.begin(), Filtered.end(), [&](const DescendantItem& A, const DescendantItem& B)
    {
        if (State.SortMode == 1u && A.TypeLabel != B.TypeLabel) return A.TypeLabel < B.TypeLabel;
        if (State.SortMode == 2u && A.DepthBelow != B.DepthBelow) return A.DepthBelow < B.DepthBelow;
        return ToLowerAscii(A.Entry->Title) < ToLowerAscii(B.Entry->Title);
    });

    static constexpr std::array<uint32_t, 3u> PageSizes = {{ 25u, 50u, 100u }};
    const uint32_t PageSize   = PageSizes[std::min<uint32_t>(2u, State.PageSizeIndex)];
    const uint32_t TotalPages = std::max(1u, static_cast<uint32_t>((Filtered.size() + PageSize - 1u) / PageSize));
    State.PageIndex           = std::min(State.PageIndex, TotalPages - 1u);
    const std::size_t BeginIdx = static_cast<std::size_t>(State.PageIndex) * PageSize;
    const std::size_t EndIdx   = std::min(Filtered.size(), BeginIdx + PageSize);
    const std::size_t ShownCnt = (EndIdx > BeginIdx) ? (EndIdx - BeginIdx) : 0u;

    // ── 7. Card 4: Browse contents (search + 4 filter pills + live descendant rows + pagination) ──
    {
        const float RowStep = 58.0f;
        const float ListH   = Filtered.empty() ? 56.0f : (static_cast<float>(ShownCnt) * RowStep);
        const float BrowseH = 266.0f + ListH;
        const Rectangle2D BrowseCard { LeftX, CursorY, InnerWidth, BrowseH };
        Surface.FillRectangle(BrowseCard, InspectorMetrics::SectionFill, InspectorMetrics::SectionRadius);
        Surface.StrokeRectangle(BrowseCard, InspectorMetrics::SectionBorder, InspectorMetrics::SectionRadius, 1.0f);

        char MatchBadge[32]{};
        std::snprintf(MatchBadge, sizeof(MatchBadge), "%zu matches", Filtered.size());
        ConstructSectionHeadWithDot(Surface, BrowseCard.X, BrowseCard.Y, BrowseCard.Width, Accent, "Browse contents", MatchBadge);

        const float BX = LeftX + 18.0f;
        const float BW = InnerWidth - 36.0f;
        float BY = BrowseCard.Y + 48.0f;

        // Search box ("Find an entry" + "Name, ID or description…")
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BX, BY }, 9.6f, InspectorMetrics::DimInk, "Find an entry");
        const Rectangle2D SearchBox { BX, BY + 15.0f, BW, 32.0f };
        if (Input.PrimaryPointer.Pressed) State.SearchFocused = SearchBox.Contains(Cursor);
        if (State.SearchFocused)
        {
            for (char Ch : Input.TypedUtf8)
            {
                if (Ch >= 32 && Ch < 127 && State.SearchQuery.size() < 48u)
                {
                    State.SearchQuery.push_back(Ch);
                    State.PageIndex = 0u;
                }
            }
            if (Input.BackspacePressed && !State.SearchQuery.empty())
            {
                State.SearchQuery.pop_back();
                State.PageIndex = 0u;
            }
            if (Input.EscapePressed || Input.EnterPressed) State.SearchFocused = false;
        }
        Surface.FillRectangle(SearchBox, ColorRgba{ 16u, 17u, 18u, 255u }, 10.0f);
        Surface.StrokeRectangle(SearchBox, State.SearchFocused ? ColorRgba{ Accent.Red, Accent.Green, Accent.Blue, 165u } : ColorRgba{ 255u, 255u, 255u, 18u }, 10.0f, 1.0f);
        const bool EmptySearch = State.SearchQuery.empty();
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { SearchBox.X + 11.0f, SearchBox.Y + 9.5f }, 10.8f,
            EmptySearch ? InspectorMetrics::DimInk : ColorRgba{ 234u, 236u, 238u, 255u },
            EmptySearch ? "Name, ID or description\xE2\x80\xA6" : State.SearchQuery.c_str());
        BY = SearchBox.Bottom() + 10.0f;

        // 2x2 Filter selects: Scope, Type, Visibility, Sort
        const float FGap = 8.0f;
        const float FW   = (BW - FGap) * 0.5f;
        bool Clicked = false;

        ConstructFilterDropdownPill(
            Surface, { BX, BY, FW, 45.0f }, "Scope",
            State.ScopeMode == 0u ? "All descendants" : "Direct children", Input, Clicked);
        if (Clicked) { State.ScopeMode = (State.ScopeMode + 1u) % 2u; State.PageIndex = 0u; }

        ConstructFilterDropdownPill(
            Surface, { BX + FW + FGap, BY, FW, 45.0f }, "Type",
            State.TypeFilter.empty() ? "All types" : State.TypeFilter.c_str(), Input, Clicked);
        if (Clicked && !TypeCounts.empty())
        {
            if (State.TypeFilter.empty()) State.TypeFilter = TypeCounts.front().first;
            else
            {
                auto It = std::find_if(TypeCounts.begin(), TypeCounts.end(), [&](const auto& P) { return P.first == State.TypeFilter; });
                if (It == TypeCounts.end() || std::next(It) == TypeCounts.end()) State.TypeFilter.clear();
                else State.TypeFilter = std::next(It)->first;
            }
            State.PageIndex = 0u;
        }
        BY += 52.0f;

        static constexpr std::array<const char*, 3u> VisNames  = {{ "All entries", "Visible", "Hidden" }};
        static constexpr std::array<const char*, 3u> SortNames = {{ "Name A\xE2\x80\x93Z", "Type", "Hierarchy depth" }};

        ConstructFilterDropdownPill(Surface, { BX, BY, FW, 45.0f }, "Visibility", VisNames[State.VisibilityMode % 3u], Input, Clicked);
        if (Clicked) { State.VisibilityMode = (State.VisibilityMode + 1u) % 3u; State.PageIndex = 0u; }

        ConstructFilterDropdownPill(Surface, { BX + FW + FGap, BY, FW, 45.0f }, "Sort", SortNames[State.SortMode % 3u], Input, Clicked);
        if (Clicked) { State.SortMode = (State.SortMode + 1u) % 3u; State.PageIndex = 0u; }
        BY += 56.0f;

        // Live descendant list
        if (Filtered.empty())
        {
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BX, BY + 10.0f }, 11.0f, InspectorMetrics::MutedInk, "No matching entries.");
            const Rectangle2D ClearBtn { BX + BW - 92.0f, BY + 4.0f, 92.0f, 26.0f };
            Surface.FillRectangle(ClearBtn, ColorRgba{ 28u, 30u, 32u, 255u }, 13.0f);
            Surface.StrokeRectangle(ClearBtn, ColorRgba{ 255u, 255u, 255u, 20u }, 13.0f, 1.0f);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ClearBtn.X + 14.0f, ClearBtn.Y + 6.5f }, 10.4f, ColorRgba{ 226u, 228u, 230u, 255u }, "Clear filters");
            if (ClearBtn.Contains(Cursor) && Input.PrimaryPointer.Pressed)
            {
                State.SearchQuery.clear();
                State.TypeFilter.clear();
                State.ScopeMode      = 0u;
                State.VisibilityMode = 0u;
                State.PageIndex      = 0u;
            }
            BY += 56.0f;
        }
        else
        {
            for (std::size_t Idx = BeginIdx; Idx < EndIdx; ++Idx)
            {
                const DescendantItem& Item = Filtered[Idx];
                const Rectangle2D RowRect { BX, BY, BW, 53.0f };
                const Rectangle2D EyeHit  { RowRect.Right() - 32.0f, RowRect.Y + 9.0f, 28.0f, 35.0f };
                const bool EyeHov = EyeHit.Contains(Cursor);
                const bool RowHov = RowRect.Contains(Cursor) && !EyeHov;

                Surface.FillRectangle(RowRect, RowHov ? ColorRgba{ 30u, 32u, 34u, 255u } : ColorRgba{ 24u, 25u, 26u, 255u }, 11.0f);
                Surface.StrokeRectangle(RowRect, ColorRgba{ 255u, 255u, 255u, 13u }, 11.0f, 1.0f);

                ConstructEntryMiniGlyph(Surface, { RowRect.X + 18.0f, RowRect.Center().Y }, Item.TypeLabel, ColorRgba{ 194u, 202u, 210u, 235u });

                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Medium, { RowRect.X + 36.0f, RowRect.Y + 7.0f }, 11.4f,
                    ColorRgba{ 238u, 240u, 242u, 255u }, Item.Entry->Title.c_str());

                char Line1[96]{};
                std::snprintf(Line1, sizeof(Line1), "%s \xC2\xB7 level %u", Item.TypeLabel.c_str(), Item.DepthBelow);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { RowRect.X + 36.0f, RowRect.Y + 22.5f }, 9.4f,
                    InspectorMetrics::MutedInk, Line1);

                const char* VisWord = Item.InheritedHid ? "Hidden by ancestor" : (Item.EffectiveVis ? "Visible" : "Hidden");
                char Line2[112]{};
                std::snprintf(Line2, sizeof(Line2), "%s \xC2\xB7 %s", VisWord, Item.ParentTitle.c_str());
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { RowRect.X + 36.0f, RowRect.Y + 35.5f }, 9.2f,
                    InspectorMetrics::DimInk, Line2);

                // Visibility status dot button
                const Point2D DotC = EyeHit.Center();
                if (EyeHov) Surface.FillCircle(DotC, 9.0f, ColorRgba{ 255u, 255u, 255u, 16u });
                Surface.FillCircle(DotC, 4.0f, Item.EffectiveVis ? ColorRgba{ 138u, 198u, 148u, 255u } : ColorRgba{ 108u, 114u, 120u, 185u });

                if (EyeHov && Input.PrimaryPointer.Pressed && !Item.Entry->VisibilityLocked)
                {
                    if (OutlinerRecordEntry* MutableRow = Outliner.AccessEntry(Item.Entry->Token))
                    {
                        MutableRow->VisibilityEnabled = !MutableRow->VisibilityEnabled;
                        OutMutated                    = true;
                    }
                }
                else if (RowHov && Input.PrimaryPointer.Pressed)
                {
                    Outliner.SelectSingle(Item.Entry->Token);
                }

                BY += RowStep;
            }
        }

        // Pagination footer ("1–13 of 13" | [<-] "1 / 1" [->] [25 v])
        Surface.StrokeLine({ BX, BY + 4.0f }, { BX + BW, BY + 4.0f }, ColorRgba{ 255u, 255u, 255u, 14u }, 1.0f);
        const float FootY = BY + 12.0f;
        char RangeStr[80]{};
        if (Filtered.empty()) std::snprintf(RangeStr, sizeof(RangeStr), "0\xE2\x80\x93" "0 of 0");
        else                  std::snprintf(RangeStr, sizeof(RangeStr), "%zu\xE2\x80\x93%zu of %zu", BeginIdx + 1u, EndIdx, Filtered.size());
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BX, FootY + 5.5f }, 9.8f, InspectorMetrics::MutedInk, RangeStr);

        const Rectangle2D SizeBtn { BX + BW - 44.0f, FootY, 44.0f, 24.0f };
        const Rectangle2D NextBtn { SizeBtn.X - 30.0f, FootY, 24.0f, 24.0f };
        char PageStr[24]{};
        std::snprintf(PageStr, sizeof(PageStr), "%u / %u", State.PageIndex + 1u, TotalPages);
        const float PW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.8f, PageStr);
        const Rectangle2D PrevBtn { NextBtn.X - PW - 36.0f, FootY, 24.0f, 24.0f };

        const bool CanPrev = (State.PageIndex > 0u);
        const bool CanNext = (State.PageIndex + 1u < TotalPages);
        Surface.FillRectangle(PrevBtn, ColorRgba{ 23u, 24u, 25u, 255u }, 7.0f);
        Surface.StrokeRectangle(PrevBtn, ColorRgba{ 255u, 255u, 255u, 16u }, 7.0f, 1.0f);
        const Point2D PC = PrevBtn.Center();
        const ColorRgba PrevInk = CanPrev ? ColorRgba{ 222u, 226u, 230u, 255u } : ColorRgba{ 110u, 114u, 118u, 120u };
        Surface.StrokeLine({ PC.X + 3.5f, PC.Y }, { PC.X - 3.5f, PC.Y }, PrevInk, 1.25f);
        Surface.StrokeLine({ PC.X - 3.5f, PC.Y }, { PC.X - 0.8f, PC.Y - 2.6f }, PrevInk, 1.25f);
        Surface.StrokeLine({ PC.X - 3.5f, PC.Y }, { PC.X - 0.8f, PC.Y + 2.6f }, PrevInk, 1.25f);
        if (CanPrev && PrevBtn.Contains(Cursor) && Input.PrimaryPointer.Pressed) --State.PageIndex;

        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { PrevBtn.Right() + 6.0f, FootY + 5.5f }, 9.8f, InspectorMetrics::MutedInk, PageStr);

        Surface.FillRectangle(NextBtn, ColorRgba{ 23u, 24u, 25u, 255u }, 7.0f);
        Surface.StrokeRectangle(NextBtn, ColorRgba{ 255u, 255u, 255u, 16u }, 7.0f, 1.0f);
        const Point2D NC = NextBtn.Center();
        const ColorRgba NextInk = CanNext ? ColorRgba{ 222u, 226u, 230u, 255u } : ColorRgba{ 110u, 114u, 118u, 120u };
        Surface.StrokeLine({ NC.X - 3.5f, NC.Y }, { NC.X + 3.5f, NC.Y }, NextInk, 1.25f);
        Surface.StrokeLine({ NC.X + 3.5f, NC.Y }, { NC.X + 0.8f, NC.Y - 2.6f }, NextInk, 1.25f);
        Surface.StrokeLine({ NC.X + 3.5f, NC.Y }, { NC.X + 0.8f, NC.Y + 2.6f }, NextInk, 1.25f);
        if (CanNext && NextBtn.Contains(Cursor) && Input.PrimaryPointer.Pressed) ++State.PageIndex;

        Surface.FillRectangle(SizeBtn, ColorRgba{ 23u, 24u, 25u, 255u }, 7.0f);
        Surface.StrokeRectangle(SizeBtn, ColorRgba{ 255u, 255u, 255u, 16u }, 7.0f, 1.0f);
        char SzStr[12]{};
        std::snprintf(SzStr, sizeof(SzStr), "%u", PageSize);
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { SizeBtn.X + 8.0f, SizeBtn.Y + 5.5f }, 9.8f, ColorRgba{ 226u, 228u, 230u, 255u }, SzStr);
        const float SX2 = SizeBtn.Right() - 10.0f, SY2 = SizeBtn.Center().Y;
        Surface.StrokeLine({ SX2 - 2.6f, SY2 - 1.2f }, { SX2, SY2 + 1.6f }, InspectorMetrics::MutedInk, 1.2f);
        Surface.StrokeLine({ SX2, SY2 + 1.6f }, { SX2 + 2.6f, SY2 - 1.2f }, InspectorMetrics::MutedInk, 1.2f);
        if (SizeBtn.Contains(Cursor) && Input.PrimaryPointer.Pressed)
        {
            State.PageSizeIndex = (State.PageSizeIndex + 1u) % 3u;
            State.PageIndex     = 0u;
        }

        CursorY = BrowseCard.Bottom() + 12.0f;
    }

    // ── 8. Card 5: Collection notes (Collection accent #9BACB4 + ID · world) ──
    {
        const Rectangle2D NotesCard { LeftX, CursorY, InnerWidth, 168.0f };
        Surface.FillRectangle(NotesCard, InspectorMetrics::SectionFill, InspectorMetrics::SectionRadius);
        Surface.StrokeRectangle(NotesCard, InspectorMetrics::SectionBorder, InspectorMetrics::SectionRadius, 1.0f);
        ConstructSectionHeadWithDot(Surface, NotesCard.X, NotesCard.Y, NotesCard.Width, ColorRgba{ 209u, 184u, 152u, 255u }, "Collection notes");

        const float BX = LeftX + 18.0f;
        const float BW = InnerWidth - 36.0f;
        const Rectangle2D TintRow { BX, NotesCard.Y + 48.0f, BW, 36.0f };
        const bool TintHov = TintRow.Contains(Cursor);
        Surface.FillRectangle(TintRow, TintHov ? ColorRgba{ 29u, 31u, 33u, 255u } : ColorRgba{ 23u, 24u, 25u, 255u }, 10.0f);
        Surface.StrokeRectangle(TintRow, ColorRgba{ 255u, 255u, 255u, 16u }, 10.0f, 1.0f);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { TintRow.X + 12.0f, TintRow.Y + 10.5f }, 11.2f,
            ColorRgba{ 230u, 232u, 234u, 255u }, "Collection accent");

        const Rectangle2D Swatch { TintRow.Right() - 38.0f, TintRow.Y + 6.0f, 28.0f, 24.0f };
        Surface.FillRectangle(Swatch, State.CollectionAccent, 6.0f);
        Surface.StrokeRectangle(Swatch, ColorRgba{ 255u, 255u, 255u, 45u }, 6.0f, 1.0f);
        if (TintHov && Input.PrimaryPointer.Pressed)
        {
            static constexpr std::array<ColorRgba, 6u> AccentPresets = {{
                ColorRgba{ 155u, 172u, 180u, 255u }, // #9bacb4
                ColorRgba{ 185u, 199u, 174u, 255u }, // #b9c7ae
                ColorRgba{ 209u, 184u, 152u, 255u }, // #d1b898
                ColorRgba{ 166u, 161u, 152u, 255u }, // #a6a198
                ColorRgba{ 135u, 156u, 147u, 255u }, // #879c93
                ColorRgba{ 200u, 154u, 148u, 255u }, // #c89a94
            }};
            State.AccentPresetIndex = (State.AccentPresetIndex + 1u) % static_cast<uint32_t>(AccentPresets.size());
            State.CollectionAccent  = AccentPresets[State.AccentPresetIndex];
            FolderEntry.FolderTint  = State.CollectionAccent;
            OutMutated              = true;
        }

        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { BX, NotesCard.Y + 98.0f }, 10.6f,
            InspectorMetrics::MutedInk, "Identity colour only \xC2\xB7 child objects are unchanged.");

        const std::string IdLine = "ID \xC2\xB7 " + SlugifyId(FolderEntry.Title);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::Regular, { BX, NotesCard.Y + 126.0f }, 10.4f,
            InspectorMetrics::DimInk, IdLine.c_str());

        CursorY = NotesCard.Bottom() + InspectorMetrics::SectionGap;
    }

    return CursorY;
}

} // namespace Frontier
