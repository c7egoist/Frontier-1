/*============================================================================================================================================
                                                              PROJECTBROWSER.CPP
============================================================================================================================================*/
// 🧩 Implementation of ProjectBrowser matching Experimental/ProjectBrowser 1:1 using PixelSpace, Studio Controls, & TieredWorldRenderSequence

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Editor/Explorer/ProjectBrowser.h"

#include "Engine/Components/Controls/CapsuleButton.h"
#include "Engine/Components/Controls/DropdownSelector.h"
#include "Engine/Components/Controls/ExclusiveSelector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Configuration/ProjectSpaceRepository.h"
#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Engine/Lifecycle/ProjectEditorSceneRegistry.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SketcherDocumentCodec.h"

#include <imgui.h>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include <stb_image.h>
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <fstream>
#include <cstdio>
#include <cstring>

#if defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <shobjidl.h>
    #include <windows.h>
#endif

namespace Frontier::Editor::Explorer
{

namespace
{

struct BrowserSwatchScheme
{
    ColorRgba MainBg     {};
    ColorRgba PanelBg    {};
    ColorRgba TileBg     {};
    ColorRgba NestedBg   {};
    ColorRgba CardFace   {};
    ColorRgba CardEdge   {};
    ColorRgba Line       {};
    ColorRgba Ink        {};
    ColorRgba Muted      {};
    ColorRgba Faint      {};
    ColorRgba Control    {};
    ColorRgba Selected   {};
    ColorRgba Accent     {};
    ColorRgba PzSelect   { 255u, 180u, 84u,  255u }; // #ffb454
    ColorRgba PzOn       { 91u,  219u, 135u, 255u }; // #5bdb87
    ColorRgba ButtonBg   { 236u, 236u, 236u, 255u }; // #ececec
    ColorRgba ButtonInk  { 18u,  18u,  18u,  255u }; // #121212
    ColorRgba PillOpen   { 52u,  52u,  58u,  255u }; // #34343a
    ColorRgba NumberBg   { 42u,  42u,  46u,  255u }; // #2a2a2e
    ColorRgba InputBg    { 0u,   0u,   0u,   255u };
    ColorRgba DotProj    { 164u, 186u, 176u, 255u };
    ColorRgba DotCad     { 158u, 175u, 194u, 255u };
    ColorRgba DotGeom    { 180u, 167u, 189u, 255u };
};

[[nodiscard]] BrowserSwatchScheme QueryBrowserPalette(ThemePreset Preset) noexcept
{
    BrowserSwatchScheme P {};
    switch (Preset)
    {
    case ThemePreset::Light:
        P.MainBg    = { 231u, 234u, 238u, 255u }; // #e7eaee
        P.PanelBg   = { 246u, 247u, 249u, 255u }; // #f6f7f9
        P.TileBg    = { 255u, 255u, 255u, 255u };
        P.NestedBg  = { 233u, 236u, 240u, 255u }; // #e9ecf0
        P.CardFace  = { 252u, 253u, 254u, 255u };
        P.CardEdge  = { 223u, 227u, 232u, 255u }; // #dfe3e8
        P.Line      = { 15u,  23u,  42u,  22u  };
        P.Ink       = { 22u,  25u,  29u,  255u }; // #16191d
        P.Muted     = { 98u,  106u, 117u, 255u }; // #626a75
        P.Faint     = { 138u, 146u, 156u, 255u }; // #8a929c
        P.Control   = { 15u,  23u,  42u,  10u  };
        P.Selected  = { 255u, 255u, 255u, 255u };
        P.Accent    = { 217u, 134u, 28u,  255u };
        P.PzSelect  = { 228u, 143u, 31u,  255u }; // #e48f1f
        P.PzOn      = { 34u,  160u, 90u,  255u }; // #22a05a
        P.ButtonBg  = { 22u,  25u,  29u,  255u };
        P.ButtonInk = { 255u, 255u, 255u, 255u };
        P.PillOpen  = { 255u, 255u, 255u, 255u };
        P.NumberBg  = { 227u, 231u, 236u, 255u };
        P.InputBg   = { 255u, 255u, 255u, 255u };
        break;

    case ThemePreset::Dark:
        P.MainBg    = { 20u,  20u,  20u,  255u }; // #141414
        P.PanelBg   = { 26u,  26u,  26u,  255u }; // #1a1a1a
        P.TileBg    = { 35u,  35u,  35u,  255u }; // #232323
        P.NestedBg  = { 46u,  46u,  46u,  255u }; // #2e2e2e
        P.CardFace  = { 41u,  41u,  41u,  255u }; // #292929
        P.CardEdge  = { 58u,  58u,  58u,  255u }; // #3a3a3a
        P.Line      = { 255u, 255u, 255u, 18u  };
        P.Ink       = { 240u, 240u, 240u, 255u };
        P.Muted     = { 154u, 154u, 154u, 255u };
        P.Faint     = { 255u, 255u, 255u, 82u  };
        P.Control   = { 255u, 255u, 255u, 12u  };
        P.Selected  = { 46u,  46u,  46u,  255u };
        P.Accent    = { 255u, 180u, 84u,  255u };
        P.InputBg   = { 16u,  16u,  16u,  255u };
        break;

    case ThemePreset::Oled:
    default:
        P.MainBg    = { 9u,   9u,   9u,   255u }; // #090909
        P.PanelBg   = { 17u,  17u,  17u,  255u }; // #111111
        P.TileBg    = { 27u,  27u,  27u,  255u }; // #1b1b1b
        P.NestedBg  = { 38u,  38u,  38u,  255u }; // #262626
        P.CardFace  = { 34u,  34u,  34u,  255u }; // #222222
        P.CardEdge  = { 52u,  52u,  52u,  255u }; // #343434
        P.Line      = { 255u, 255u, 255u, 16u  }; // #ffffff10
        P.Ink       = { 240u, 240u, 240u, 255u }; // #f0f0f0
        P.Muted     = { 154u, 154u, 154u, 255u }; // #9a9a9a
        P.Faint     = { 255u, 255u, 255u, 77u  }; // #ffffff4d
        P.Control   = { 255u, 255u, 255u, 10u  };
        P.Selected  = { 38u,  38u,  38u,  255u }; // #262626
        P.Accent    = { 255u, 180u, 84u,  255u }; // #ffb454
        P.InputBg   = { 0u,   0u,   0u,   255u }; // #000000
        break;
    }
    return P;
}

// Vector icons matching ProjectZeroLook.css (Frontier mountain-sun, SolidArc CAD isometric cube, Grid, Clock, Folder)
void DrawFrontierAppGlyph(PixelSpace& Surface, Point2D Center, float Radius, ColorRgba Ink) noexcept
{
    const float W = Radius * 1.55f, H = Radius * 1.15f;
    Surface.StrokeRectangle({ Center.X - W * 0.5f, Center.Y - H * 0.5f, W, H }, Ink, 2.2f, 1.25f);
    Surface.FillCircle({ Center.X - W * 0.20f, Center.Y - H * 0.16f }, Radius * 0.16f, Ink);
    Surface.StrokeLine({ Center.X - W * 0.40f, Center.Y + H * 0.36f }, { Center.X - W * 0.06f, Center.Y - H * 0.02f }, Ink, 1.25f);
    Surface.StrokeLine({ Center.X - W * 0.06f, Center.Y - H * 0.02f }, { Center.X + W * 0.16f, Center.Y + H * 0.22f }, Ink, 1.25f);
    Surface.StrokeLine({ Center.X + W * 0.16f, Center.Y + H * 0.22f }, { Center.X + W * 0.40f, Center.Y - H * 0.06f }, Ink, 1.25f);
}

void DrawSolidArcAppGlyph(PixelSpace& Surface, Point2D Center, float Radius, ColorRgba Ink) noexcept
{
    const float R = Radius * 0.84f;
    const Point2D Top   { Center.X,            Center.Y - R };
    const Point2D Right { Center.X + R * 0.86f, Center.Y - R * 0.46f };
    const Point2D BotR  { Center.X + R * 0.86f, Center.Y + R * 0.46f };
    const Point2D Bot   { Center.X,            Center.Y + R };
    const Point2D BotL  { Center.X - R * 0.86f, Center.Y + R * 0.46f };
    const Point2D Left  { Center.X - R * 0.86f, Center.Y - R * 0.46f };
    Surface.StrokeLine(Top, Right, Ink, 1.25f);
    Surface.StrokeLine(Right, BotR, Ink, 1.25f);
    Surface.StrokeLine(BotR, Bot, Ink, 1.25f);
    Surface.StrokeLine(Bot, BotL, Ink, 1.25f);
    Surface.StrokeLine(BotL, Left, Ink, 1.25f);
    Surface.StrokeLine(Left, Top, Ink, 1.25f);
    Surface.StrokeLine(Left, Center, Ink, 1.15f);
    Surface.StrokeLine(Right, Center, Ink, 1.15f);
    Surface.StrokeLine(Bot, Center, Ink, 1.15f);
}

void DrawGrid2x2Glyph(PixelSpace& Surface, Point2D Center, float HalfSpan, ColorRgba Ink) noexcept
{
    const float S = HalfSpan * 0.78f;
    Surface.StrokeRectangle({ Center.X - S, Center.Y - S, S - 1.0f, S - 1.0f }, Ink, 1.2f, 1.2f);
    Surface.StrokeRectangle({ Center.X + 1.0f, Center.Y - S, S - 1.0f, S - 1.0f }, Ink, 1.2f, 1.2f);
    Surface.StrokeRectangle({ Center.X - S, Center.Y + 1.0f, S - 1.0f, S - 1.0f }, Ink, 1.2f, 1.2f);
    Surface.StrokeRectangle({ Center.X + 1.0f, Center.Y + 1.0f, S - 1.0f, S - 1.0f }, Ink, 1.2f, 1.2f);
}

void DrawClockGlyph(PixelSpace& Surface, Point2D Center, float Radius, ColorRgba Ink) noexcept
{
    Surface.StrokeCircle(Center, Radius, Ink, 1.2f);
    Surface.StrokeLine(Center, { Center.X, Center.Y - Radius * 0.55f }, Ink, 1.2f);
    Surface.StrokeLine(Center, { Center.X + Radius * 0.45f, Center.Y + Radius * 0.18f }, Ink, 1.2f);
}

void DrawFolderGlyph(PixelSpace& Surface, Point2D Center, float Radius, ColorRgba Ink) noexcept
{
    const float W = Radius * 1.65f, H = Radius * 1.18f;
    Surface.StrokeRectangle({ Center.X - W * 0.5f, Center.Y - H * 0.36f, W, H * 0.86f }, Ink, 1.8f, 1.2f);
    Surface.StrokeLine({ Center.X - W * 0.42f, Center.Y - H * 0.36f }, { Center.X - W * 0.10f, Center.Y - H * 0.54f }, Ink, 1.2f);
    Surface.StrokeLine({ Center.X - W * 0.42f, Center.Y - H * 0.54f }, { Center.X - W * 0.10f, Center.Y - H * 0.54f }, Ink, 1.2f);
}

void DrawChevronDownGlyph(PixelSpace& Surface, Point2D Center, float HalfWidth, ColorRgba Ink) noexcept
{
    Surface.StrokeLine({ Center.X - HalfWidth, Center.Y - HalfWidth * 0.55f }, { Center.X, Center.Y + HalfWidth * 0.55f }, Ink, 1.35f);
    Surface.StrokeLine({ Center.X, Center.Y + HalfWidth * 0.55f }, { Center.X + HalfWidth, Center.Y - HalfWidth * 0.55f }, Ink, 1.35f);
}

// Word-wrapped paragraph helper returning total rendered height
float DrawWrappedLines(
    PixelSpace&     Surface,
    Point2D         Origin,
    float           MaxWidth,
    float           FontSize,
    float           LineHeight,
    ColorRgba       Color,
    std::string_view Text) noexcept
{
    if (Text.empty() || MaxWidth <= 1.0f)
    {
        return 0.0f;
    }
    float Y = Origin.Y;
    std::string CurrentLine {};
    std::size_t Pos = 0u;
    while (Pos < Text.size())
    {
        while (Pos < Text.size() && Text[Pos] == ' ') ++Pos;
        if (Pos >= Text.size()) break;
        std::size_t End = Pos;
        while (End < Text.size() && Text[End] != ' ') ++End;
        const std::string_view Word = Text.substr(Pos, End - Pos);
        std::string Candidate = CurrentLine.empty() ? std::string(Word) : (CurrentLine + " " + std::string(Word));
        if (!CurrentLine.empty() && Surface.MeasureTextWidth(FontSize, Candidate.c_str()) > MaxWidth)
        {
            Surface.Text({ Origin.X, Y }, FontSize, Color, CurrentLine.c_str());
            Y += LineHeight;
            CurrentLine = std::string(Word);
        }
        else
        {
            CurrentLine = std::move(Candidate);
        }
        Pos = End;
    }
    if (!CurrentLine.empty())
    {
        Surface.Text({ Origin.X, Y }, FontSize, Color, CurrentLine.c_str());
        Y += LineHeight;
    }
    return Y - Origin.Y;
}

// ProjectZeroLook.css numbered inspector tab strip: [ (1) Details | (2) Comments | (3) History ]
bool ConstructNumberedInspectorTabs(
    PixelSpace&                 Surface,
    Rectangle2D                 Bounds,
    BrowserInspectorTab         ActiveTab,
    const BrowserSwatchScheme&  P,
    const ControlPointer&       Pointer,
    BrowserInspectorTab&        OutTab) noexcept
{
    Surface.FillRectangle(Bounds, P.InputBg, Bounds.Height * 0.5f);
    Surface.StrokeRectangle(Bounds, P.Line, Bounds.Height * 0.5f, 1.0f);

    static constexpr std::array<const char*, 3u> Names = {{ "Details", "Comments", "History" }};
    const float Pad = 3.0f;
    const float TabW = (Bounds.Width - Pad * 2.0f) / 3.0f;
    const float TabH = Bounds.Height - Pad * 2.0f;
    bool Changed = false;
    OutTab = ActiveTab;

    for (uint32_t I = 0u; I < 3u; ++I)
    {
        const Rectangle2D TabRect { Bounds.X + Pad + static_cast<float>(I) * TabW, Bounds.Y + Pad, TabW, TabH };
        const bool Selected = (static_cast<uint32_t>(ActiveTab) == I);
        const bool Hovered  = TabRect.Contains({ Pointer.X, Pointer.Y });
        if (Selected)
        {
            Surface.FillRectangle(TabRect, P.PillOpen, TabH * 0.5f);
            Surface.StrokeRectangle(TabRect, { 255u, 255u, 255u, 24u }, TabH * 0.5f, 1.0f);
        }
        else if (Hovered)
        {
            Surface.FillRectangle(TabRect, P.Control, TabH * 0.5f);
        }

        const Point2D NumC { TabRect.X + 12.0f, TabRect.Y + TabRect.Height * 0.5f };
        Surface.FillCircle(NumC, 8.0f, Selected ? P.ButtonBg : P.NumberBg);
        char NumStr[4] = { static_cast<char>('1' + I), '\0' };
        Surface.TextCentered({ NumC.X - 8.0f, NumC.Y - 8.0f, 16.0f, 16.0f }, 8.8f, Selected ? P.ButtonInk : P.Muted, NumStr);

        WorkspaceAppearance::ConstructTruncatedText(
            Surface, Selected ? FontWeightClass::Medium : FontWeightClass::Regular,
            { TabRect.X + 24.0f, TabRect.Y + (TabH - 10.0f) * 0.5f },
            std::max(12.0f, TabRect.Width - 27.0f), 10.0f, Selected ? P.Ink : P.Muted, Names[I]);

        if (Hovered && Pointer.Pressed && !Selected)
        {
            OutTab  = static_cast<BrowserInspectorTab>(I);
            Changed = true;
        }
    }
    return Changed;
}

// ProjectZeroLook.css pill button helper (Primary = #ececec/#121212, Secondary = #262626/#f0f0f0)
bool ConstructPzPillButton(
    PixelSpace&                Surface,
    Rectangle2D                Bounds,
    const char*                Label,
    bool                       Primary,
    const BrowserSwatchScheme& P,
    const ControlPointer&      Pointer,
    int                        LeadingAppIcon = -1) noexcept // -1=none, 0=Frontier, 1=SolidArc, 2=Folder
{
    const bool Hovered = Bounds.Contains({ Pointer.X, Pointer.Y });
    ColorRgba Fill = Primary ? P.ButtonBg : P.NestedBg;
    if (Hovered)
    {
        Fill.Red   = static_cast<uint8_t>(std::clamp(static_cast<int>(Fill.Red)   + (Primary ? -12 : 12), 0, 255));
        Fill.Green = static_cast<uint8_t>(std::clamp(static_cast<int>(Fill.Green) + (Primary ? -12 : 12), 0, 255));
        Fill.Blue  = static_cast<uint8_t>(std::clamp(static_cast<int>(Fill.Blue)  + (Primary ? -12 : 12), 0, 255));
    }
    const ColorRgba Ink = Primary ? P.ButtonInk : (Hovered ? P.Ink : P.Muted);
    const float Radius  = Bounds.Height * 0.5f;
    Surface.FillRectangle(Bounds, Fill, Radius);
    if (!Primary)
    {
        Surface.StrokeRectangle(Bounds, { 255u, 255u, 255u, 20u }, Radius, 1.0f);
    }

    const float TextW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.8f, Label);
    const float IconExtra = (LeadingAppIcon >= 0) ? 19.0f : 0.0f;
    const float StartX = Bounds.X + (Bounds.Width - (TextW + IconExtra)) * 0.5f;
    if (LeadingAppIcon == 0)
    {
        DrawFrontierAppGlyph(Surface, { StartX + 6.5f, Bounds.Center().Y }, 5.6f, Ink);
    }
    else if (LeadingAppIcon == 1)
    {
        DrawSolidArcAppGlyph(Surface, { StartX + 6.5f, Bounds.Center().Y }, 5.6f, Ink);
    }
    else if (LeadingAppIcon == 2)
    {
        DrawFolderGlyph(Surface, { StartX + 6.5f, Bounds.Center().Y }, 5.4f, Primary ? Ink : P.Ink);
    }
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular,
        { StartX + IconExtra, Bounds.Y + (Bounds.Height - 11.0f) * 0.5f },
        10.8f, Primary ? P.ButtonInk : P.Ink, Label);
    return Hovered && Pointer.Pressed;
}

[[nodiscard]] std::string LowercaseString(std::string_view Text)
{
    std::string Out(Text);
    for (char& Ch : Out)
    {
        Ch = static_cast<char>(std::tolower(static_cast<unsigned char>(Ch)));
    }
    return Out;
}

void UploadRgbaToTextureData(ImTextureData& Tex, const uint8_t* RgbaPixels, uint32_t WidthPx, uint32_t HeightPx)
{
    if (RgbaPixels == nullptr || WidthPx == 0u || HeightPx == 0u)
    {
        return;
    }
    const bool Recreate =
        Tex.Width != static_cast<int>(WidthPx) ||
        Tex.Height != static_cast<int>(HeightPx) ||
        Tex.Pixels == nullptr;
    if (Recreate)
    {
        Tex.DestroyPixels();
        Tex.SetStatus(ImTextureStatus_Destroyed);
        Tex.Create(ImTextureFormat_RGBA32, static_cast<int>(WidthPx), static_cast<int>(HeightPx));
    }
    std::memcpy(Tex.Pixels, RgbaPixels, static_cast<std::size_t>(WidthPx) * static_cast<std::size_t>(HeightPx) * 4u);
    if (!Recreate && Tex.Status == ImTextureStatus_OK)
    {
        Tex.UpdateRect = { 0u, 0u, static_cast<unsigned short>(WidthPx), static_cast<unsigned short>(HeightPx) };
        Tex.SetStatus(ImTextureStatus_WantUpdates);
    }
}

[[nodiscard]] std::filesystem::path InvokeNativeOsDialog(bool SelectDirectory)
{
#if defined(_WIN32)
    std::filesystem::path SelectedPath {};
    const HRESULT CoHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileOpenDialog* Dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&Dialog))) && Dialog != nullptr)
    {
        DWORD Options = 0;
        if (SUCCEEDED(Dialog->GetOptions(&Options)))
        {
            Options |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST;
            if (SelectDirectory)
            {
                Options |= FOS_PICKFOLDERS;
            }
            (void)Dialog->SetOptions(Options);
        }
        if (SUCCEEDED(Dialog->Show(nullptr)))
        {
            IShellItem* ResultItem = nullptr;
            if (SUCCEEDED(Dialog->GetResult(&ResultItem)) && ResultItem != nullptr)
            {
                PWSTR RawFilePath = nullptr;
                if (SUCCEEDED(ResultItem->GetDisplayName(SIGDN_FILESYSPATH, &RawFilePath)) && RawFilePath != nullptr)
                {
                    SelectedPath = std::filesystem::path(RawFilePath);
                    CoTaskMemFree(RawFilePath);
                }
                ResultItem->Release();
            }
        }
        Dialog->Release();
    }
    if (SUCCEEDED(CoHr))
    {
        CoUninitialize();
    }
    return SelectedPath;
#else
    (void)SelectDirectory;
    return {};
#endif
}

void ConstructStarPolygon(PixelSpace& Surface, Rectangle2D Box, bool Filled, ColorRgba StrokeInk) noexcept
{
    constexpr std::array<Point2D, 10> UnitStar = {{
        { 12.0f,  3.0f },
        { 14.7f,  8.6f },
        { 20.9f,  9.5f },
        { 16.4f, 13.8f },
        { 17.5f, 20.0f },
        { 12.0f, 17.1f },
        {  6.5f, 20.0f },
        {  7.6f, 13.8f },
        {  3.1f,  9.5f },
        {  9.3f,  8.6f },
    }};
    const float Scale = std::min(Box.Width, Box.Height) * 0.56f / 24.0f;
    const float OrigX = Box.X + (Box.Width - 24.0f * Scale) * 0.5f;
    const float OrigY = Box.Y + (Box.Height - 24.0f * Scale) * 0.5f;

    std::array<Point2D, 10> Pts {};
    for (std::size_t Idx = 0u; Idx < UnitStar.size(); ++Idx)
    {
        Pts[Idx] = { OrigX + UnitStar[Idx].X * Scale, OrigY + UnitStar[Idx].Y * Scale };
    }
    if (Filled)
    {
        const Point2D Center { OrigX + 12.0f * Scale, OrigY + 12.2f * Scale };
        const ColorRgba FillTint = StrokeInk.WithAlpha(92u);
        for (std::size_t Idx = 0u; Idx < Pts.size(); ++Idx)
        {
            const std::array<Point2D, 3> Tri = {{ Center, Pts[Idx], Pts[(Idx + 1u) % Pts.size()] }};
            Surface.FillPolygon(Tri, FillTint);
        }
    }
    Surface.StrokePolyline(Pts, StrokeInk, 1.35f, true);
}

[[nodiscard]] const char* QueryCategoryCaption(BrowserEntryCategory Cat) noexcept
{
    switch (Cat)
    {
    case BrowserEntryCategory::Project:  return "Project";
    case BrowserEntryCategory::Cad:      return "CAD";
    case BrowserEntryCategory::Geometry: return "Geometry";
    }
    return "Project";
}

[[nodiscard]] ColorRgba QueryCategoryDot(BrowserEntryCategory Cat, const BrowserSwatchScheme& P) noexcept
{
    switch (Cat)
    {
    case BrowserEntryCategory::Project:  return P.DotProj;
    case BrowserEntryCategory::Cad:      return P.DotCad;
    case BrowserEntryCategory::Geometry: return P.DotGeom;
    }
    return P.DotProj;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                             PROJECTBROWSER IMPLEMENTATION
//------------------------------------------------------------------------------------------------------------------------

ProjectBrowser::ProjectBrowser()
{
    SearchInput.Begin("");
    SearchInput.Active = false;
    CommentInput.Begin("");
    CommentInput.Active = false;
    DraftProjectNameInput.Begin("AeroGallery");
    DraftProjectNameInput.Active = false;
    DraftDestinationDirInput.Begin("");
    DraftDestinationDirInput.Active = false;
    DiskPathInput.Begin("");
    DiskPathInput.Active = false;
}

ProjectBrowser::~ProjectBrowser()
{
    ReleaseGpuTextures();
}

void ProjectBrowser::ReleaseGpuTextures() noexcept
{
    for (auto& Entry : Collection)
    {
        if (Entry.ThumbnailTex != nullptr)
        {
            Entry.ThumbnailTex->DestroyPixels();
            Entry.ThumbnailTex->SetStatus(ImTextureStatus_Destroyed);
            Entry.ThumbnailTex.reset();
        }
    }
    if (ReaderPreviewTex != nullptr)
    {
        ReaderPreviewTex->DestroyPixels();
        ReaderPreviewTex->SetStatus(ImTextureStatus_Destroyed);
        ReaderPreviewTex.reset();
    }
    for (auto& ViewTex : ReaderViewThumbs)
    {
        if (ViewTex != nullptr)
        {
            ViewTex->DestroyPixels();
            ViewTex->SetStatus(ImTextureStatus_Destroyed);
            ViewTex.reset();
        }
    }
    ReaderViewThumbs.clear();
    GpuPreviewRenderer.reset();
}

void ProjectBrowser::AttachVulkanWorldRenderer(
    GeometricRaster::VulkanInterchange* DeviceInterchange,
    const std::filesystem::path&        CompiledShaderDirectory)
{
    GpuPreviewRenderer.reset();
    AttachedVulkanDevice = (DeviceInterchange != nullptr && DeviceInterchange->Ready()) ? DeviceInterchange : nullptr;
    AttachedShaderDir    = CompiledShaderDirectory;
}

void ProjectBrowser::AssignLaunchWorkspaceCallback(LaunchWorkspaceCallback Callback)
{
    LaunchCallback = std::move(Callback);
}

void ProjectBrowser::ConfigureThemePreset(ThemePreset Preset) noexcept
{
    ActiveTheme = Preset;
}

void ProjectBrowser::EnsurePreviewRendererReady()
{
    if (GpuPreviewRenderer == nullptr && AttachedVulkanDevice != nullptr && AttachedVulkanDevice->Ready())
    {
        auto Candidate = std::make_unique<GeometricRaster::VulkanWorldRenderSequence>();
        if (Candidate->InitializeSequence(*AttachedVulkanDevice, AttachedShaderDir))
        {
            GpuPreviewRenderer = std::move(Candidate);
            if (PreviewSceneBundle != nullptr)
            {
                GpuPreviewRenderer->SynchronizeSceneResources(PreviewSceneBundle->Scene, true);
            }
        }
        else
        {
            AttachedVulkanDevice = nullptr;
        }
    }

    if (PreviewSceneBundle == nullptr || PreviewWorldRenderer == nullptr)
    {
        PreviewSceneBundle   = std::make_unique<GeometricRaster::ShowcaseWorldSceneBundle>();
        PreviewWorldRenderer = std::make_unique<GeometricRaster::TieredWorldRenderSequence>();
        GeometricRaster::BuildBlankPlaneSkyScene(*PreviewSceneBundle, 320u, 194u);
        if (GpuPreviewRenderer != nullptr && GpuPreviewRenderer->QueryReady())
        {
            GpuPreviewRenderer->SynchronizeSceneResources(PreviewSceneBundle->Scene, true);
        }
        else
        {
            PreviewWorldRenderer->PrepareWorldScene(PreviewSceneBundle->Scene);
        }
    }
}

[[nodiscard]] bool MatchesSolidArcSketchSuffix(const std::string& ExtLower) noexcept
{
    return ExtLower == ".solidarc" || ExtLower == ".sketch" || ExtLower == ".sketcher";
}

[[nodiscard]] bool LoadSolidArcPreviewRgba(
    const std::filesystem::path& FilePath,
    std::vector<uint8_t>&        OutRgba,
    uint32_t&                    OutWidth,
    uint32_t&                    OutHeight)
{
    std::string Title, Description;
    std::vector<uint8_t> PngBytes;
    if (!Workspaces::Sketcher::LoadSketcherPreviewHeader(FilePath.string(), Title, Description, PngBytes) || PngBytes.empty())
    {
        return false;
    }
    int W = 0, H = 0, Channels = 0;
    stbi_uc* Pixels = stbi_load_from_memory(PngBytes.data(), static_cast<int>(PngBytes.size()), &W, &H, &Channels, 4);
    if (!Pixels || W <= 0 || H <= 0)
    {
        if (Pixels) stbi_image_free(Pixels);
        return false;
    }
    OutWidth  = static_cast<uint32_t>(W);
    OutHeight = static_cast<uint32_t>(H);
    OutRgba.assign(Pixels, Pixels + static_cast<size_t>(W) * static_cast<size_t>(H) * 4u);
    stbi_image_free(Pixels);
    return true;
}

[[nodiscard]] bool LoadDiskPngPreviewRgba(
    const std::filesystem::path& PngPath,
    std::vector<uint8_t>&        OutRgba,
    uint32_t&                    OutWidth,
    uint32_t&                    OutHeight)
{
    std::error_code ExistEc {};
    if (PngPath.empty() || !std::filesystem::exists(PngPath, ExistEc))
    {
        return false;
    }
    std::ifstream Stream(PngPath, std::ios::binary | std::ios::ate);
    if (!Stream.is_open())
    {
        return false;
    }
    const std::streamsize ByteCount = Stream.tellg();
    if (ByteCount <= 0 || ByteCount > 64 * 1024 * 1024)
    {
        return false;
    }
    Stream.seekg(0, std::ios::beg);
    std::vector<uint8_t> PngBytes(static_cast<std::size_t>(ByteCount));
    if (!Stream.read(reinterpret_cast<char*>(PngBytes.data()), ByteCount))
    {
        return false;
    }
    int W = 0, H = 0, Channels = 0;
    stbi_uc* Pixels = stbi_load_from_memory(PngBytes.data(), static_cast<int>(PngBytes.size()), &W, &H, &Channels, 4);
    if (!Pixels || W <= 0 || H <= 0)
    {
        if (Pixels) stbi_image_free(Pixels);
        return false;
    }
    OutWidth  = static_cast<uint32_t>(W);
    OutHeight = static_cast<uint32_t>(H);
    OutRgba.assign(Pixels, Pixels + static_cast<size_t>(W) * static_cast<size_t>(H) * 4u);
    stbi_image_free(Pixels);
    return true;
}

// Fast (< 0.25 ms) procedural studio placeholder card when no saved project screenshot PNG exists on disk yet.
// Eliminates the heavy CPU/GPU dummy scene rasterizer in ProjectBrowser so opening the browser is instant.
void SynthesizeInstantPlaceholderCardRgba(
    uint32_t              Width,
    uint32_t              Height,
    uint32_t              VariantSeed,
    BrowserEntryCategory  Category,
    std::vector<uint8_t>& OutRgba)
{
    Width  = std::max(16u, Width);
    Height = std::max(16u, Height);
    OutRgba.resize(static_cast<std::size_t>(Width) * static_cast<std::size_t>(Height) * 4u);

    float AccentR = 0.20f, AccentG = 0.42f, AccentB = 0.72f;
    if (Category == BrowserEntryCategory::Cad)
    {
        AccentR = 0.16f; AccentG = 0.56f; AccentB = 0.64f;
    }
    else if (Category == BrowserEntryCategory::Geometry)
    {
        AccentR = 0.52f; AccentG = 0.36f; AccentB = 0.68f;
    }
    else
    {
        switch (VariantSeed % 4u)
        {
            case 1u: AccentR = 0.24f; AccentG = 0.50f; AccentB = 0.44f; break;
            case 2u: AccentR = 0.58f; AccentG = 0.38f; AccentB = 0.24f; break;
            case 3u: AccentR = 0.36f; AccentG = 0.38f; AccentB = 0.62f; break;
            default: break;
        }
    }

    const float InvW = 1.0f / static_cast<float>(Width);
    const float InvH = 1.0f / static_cast<float>(Height);
    const float HorizonV = 0.58f;

    for (uint32_t Y = 0u; Y < Height; ++Y)
    {
        const float V = (static_cast<float>(Y) + 0.5f) * InvH;
        for (uint32_t X = 0u; X < Width; ++X)
        {
            const float U = (static_cast<float>(X) + 0.5f) * InvW;
            const float Dx = U - 0.5f;
            const float Dy = V - 0.44f;
            const float Radial = std::sqrt(Dx * Dx + Dy * Dy * 1.35f);
            const float Vignette = std::clamp(1.06f - Radial * 0.72f, 0.35f, 1.0f);

            float R = 0.0f, G = 0.0f, B = 0.0f;
            if (V < HorizonV)
            {
                const float T = V / HorizonV;
                const float SkyGlow = std::exp(-((U - 0.62f) * (U - 0.62f) * 5.0f + (V - 0.30f) * (V - 0.30f) * 9.0f));
                R = (0.09f + 0.13f * T + AccentR * 0.30f * SkyGlow) * Vignette;
                G = (0.11f + 0.16f * T + AccentG * 0.30f * SkyGlow) * Vignette;
                B = (0.15f + 0.21f * T + AccentB * 0.32f * SkyGlow) * Vignette;
            }
            else
            {
                const float Depth = std::max(0.035f, V - HorizonV);
                const float PerspX = (U - 0.5f) / Depth * 0.38f;
                const float PerspZ = 0.32f / Depth;
                const float GridX = std::abs(PerspX - std::round(PerspX));
                const float GridZ = std::abs(PerspZ - std::round(PerspZ));
                const float LineFade = std::exp(-Depth * 3.8f) * std::clamp((Depth - 0.035f) * 18.0f, 0.0f, 1.0f);
                const float LineMask = (GridX < 0.035f || GridZ < 0.045f) ? LineFade : 0.0f;
                const float FloorT = (V - HorizonV) / (1.0f - HorizonV);
                R = (0.13f - 0.05f * FloorT + AccentR * 0.42f * LineMask) * Vignette;
                G = (0.15f - 0.06f * FloorT + AccentG * 0.42f * LineMask) * Vignette;
                B = (0.18f - 0.06f * FloorT + AccentB * 0.46f * LineMask) * Vignette;
            }

            if (std::abs(V - HorizonV) < InvH * 1.25f)
            {
                R += AccentR * 0.28f;
                G += AccentG * 0.28f;
                B += AccentB * 0.32f;
            }

            const std::size_t Off = (static_cast<std::size_t>(Y) * Width + X) * 4u;
            OutRgba[Off + 0u] = static_cast<uint8_t>(std::clamp(R * 255.0f, 0.0f, 255.0f));
            OutRgba[Off + 1u] = static_cast<uint8_t>(std::clamp(G * 255.0f, 0.0f, 255.0f));
            OutRgba[Off + 2u] = static_cast<uint8_t>(std::clamp(B * 255.0f, 0.0f, 255.0f));
            OutRgba[Off + 3u] = 255u;
        }
    }
}

void PopulateDefaultProjectScreenshotPaths(BrowserCollectionEntry& Entry)
{
    if (Entry.FilePath.empty() || !Entry.ViewThumbnailPaths.empty())
    {
        return;
    }
    const std::string ExtLower = LowercaseString(Entry.FilePath.extension().string());
    if (ExtLower != ".projectspace")
    {
        return;
    }
    const std::filesystem::path ProjectDir = Entry.FilePath.parent_path();
    if (ProjectDir.empty())
    {
        return;
    }
    const std::filesystem::path ScreenshotsDir = ProjectDir / "Saved" / "Screenshots";
    const std::size_t ViewCount = std::max<std::size_t>(1u, Entry.ViewTitles.size());
    Entry.ViewThumbnailPaths.reserve(ViewCount);
    for (std::size_t VIdx = 0u; VIdx < ViewCount; ++VIdx)
    {
        Entry.ViewThumbnailPaths.push_back(ScreenshotsDir / ("Level_" + std::to_string(VIdx) + ".png"));
    }
}

void ProjectBrowser::RenderThumbnailForEntry(BrowserCollectionEntry& Entry, uint32_t ViewOrdinal)
{
    if (!Entry.ViewThumbnailPaths.empty())
    {
        for (std::size_t Try = 0u; Try < Entry.ViewThumbnailPaths.size(); ++Try)
        {
            const std::size_t PathIdx = (static_cast<std::size_t>(ViewOrdinal) + Try) % Entry.ViewThumbnailPaths.size();
            const std::filesystem::path& ThumbPath = Entry.ViewThumbnailPaths[PathIdx];
            std::vector<uint8_t> DiskRgba {};
            uint32_t DiskW = 0u, DiskH = 0u;
            if (LoadDiskPngPreviewRgba(ThumbPath, DiskRgba, DiskW, DiskH))
            {
                Entry.ThumbnailRgba = std::move(DiskRgba);
                Entry.ThumbnailW    = DiskW;
                Entry.ThumbnailH    = DiskH;
                if (Entry.ThumbnailTex == nullptr)
                {
                    Entry.ThumbnailTex = std::make_unique<ImTextureData>();
                }
                UploadRgbaToTextureData(*Entry.ThumbnailTex, Entry.ThumbnailRgba.data(), Entry.ThumbnailW, Entry.ThumbnailH);
                return;
            }
        }
    }

    if (Entry.Category == BrowserEntryCategory::Cad && !Entry.FilePath.empty())
    {
        const std::string ExtLower = LowercaseString(Entry.FilePath.extension().string());
        std::vector<uint8_t> EmbeddedRgba {};
        uint32_t EmbeddedW = 0u, EmbeddedH = 0u;
        if (MatchesSolidArcSketchSuffix(ExtLower) && LoadSolidArcPreviewRgba(Entry.FilePath, EmbeddedRgba, EmbeddedW, EmbeddedH))
        {
            Entry.ThumbnailRgba = std::move(EmbeddedRgba);
            Entry.ThumbnailW    = EmbeddedW;
            Entry.ThumbnailH    = EmbeddedH;
            if (Entry.ThumbnailTex == nullptr)
            {
                Entry.ThumbnailTex = std::make_unique<ImTextureData>();
            }
            UploadRgbaToTextureData(*Entry.ThumbnailTex, Entry.ThumbnailRgba.data(), Entry.ThumbnailW, Entry.ThumbnailH);
            return;
        }
    }

    SynthesizeInstantPlaceholderCardRgba(
        264u,
        160u,
        Entry.CameraPresetIdx + ViewOrdinal,
        Entry.Category,
        Entry.ThumbnailRgba);
    Entry.ThumbnailW = 264u;
    Entry.ThumbnailH = 160u;
    if (Entry.ThumbnailTex == nullptr)
    {
        Entry.ThumbnailTex = std::make_unique<ImTextureData>();
    }
    UploadRgbaToTextureData(*Entry.ThumbnailTex, Entry.ThumbnailRgba.data(), Entry.ThumbnailW, Entry.ThumbnailH);
}

void ProjectBrowser::RefreshReaderPreviewTexture()
{
    if (ActiveEntryIndex < 0 || static_cast<std::size_t>(ActiveEntryIndex) >= Collection.size())
    {
        return;
    }
    const auto& ActiveCadEntry = Collection[static_cast<std::size_t>(ActiveEntryIndex)];
    if (!ActiveCadEntry.ViewThumbnailPaths.empty())
    {
        std::vector<uint8_t> MainDiskRgba {};
        uint32_t MainDiskW = 0u, MainDiskH = 0u;
        bool LoadedMain = false;
        for (std::size_t Try = 0u; Try < ActiveCadEntry.ViewThumbnailPaths.size(); ++Try)
        {
            const std::size_t PathIdx =
                (static_cast<std::size_t>(ActiveViewIndex) + Try) % ActiveCadEntry.ViewThumbnailPaths.size();
            if (LoadDiskPngPreviewRgba(ActiveCadEntry.ViewThumbnailPaths[PathIdx], MainDiskRgba, MainDiskW, MainDiskH))
            {
                LoadedMain = true;
                break;
            }
        }
        if (LoadedMain)
        {
            ReaderPreviewRgba = std::move(MainDiskRgba);
            ReaderPreviewW    = MainDiskW;
            ReaderPreviewH    = MainDiskH;
            if (ReaderPreviewTex == nullptr)
            {
                ReaderPreviewTex = std::make_unique<ImTextureData>();
            }
            UploadRgbaToTextureData(*ReaderPreviewTex, ReaderPreviewRgba.data(), ReaderPreviewW, ReaderPreviewH);
            if (ReaderViewThumbs.size() < ActiveCadEntry.ViewTitles.size())
            {
                ReaderViewThumbs.resize(ActiveCadEntry.ViewTitles.size());
            }
            for (std::size_t VIdx = 0u; VIdx < ActiveCadEntry.ViewTitles.size(); ++VIdx)
            {
                if (ReaderViewThumbs[VIdx] == nullptr)
                {
                    ReaderViewThumbs[VIdx] = std::make_unique<ImTextureData>();
                }
                const std::filesystem::path& ViewPath =
                    ActiveCadEntry.ViewThumbnailPaths[VIdx % ActiveCadEntry.ViewThumbnailPaths.size()];
                std::vector<uint8_t> ViewRgba {};
                uint32_t ViewW = 0u, ViewH = 0u;
                if (LoadDiskPngPreviewRgba(ViewPath, ViewRgba, ViewW, ViewH))
                {
                    UploadRgbaToTextureData(*ReaderViewThumbs[VIdx], ViewRgba.data(), ViewW, ViewH);
                }
                else
                {
                    UploadRgbaToTextureData(*ReaderViewThumbs[VIdx], ReaderPreviewRgba.data(), ReaderPreviewW, ReaderPreviewH);
                }
            }
            return;
        }
    }

    if (ActiveCadEntry.Category == BrowserEntryCategory::Cad && !ActiveCadEntry.FilePath.empty())
    {
        const std::string ExtLower = LowercaseString(ActiveCadEntry.FilePath.extension().string());
        std::vector<uint8_t> EmbeddedRgba {};
        uint32_t EmbeddedW = 0u, EmbeddedH = 0u;
        if (MatchesSolidArcSketchSuffix(ExtLower) && LoadSolidArcPreviewRgba(ActiveCadEntry.FilePath, EmbeddedRgba, EmbeddedW, EmbeddedH))
        {
            ReaderPreviewRgba = std::move(EmbeddedRgba);
            ReaderPreviewW    = EmbeddedW;
            ReaderPreviewH    = EmbeddedH;
            if (ReaderPreviewTex == nullptr)
            {
                ReaderPreviewTex = std::make_unique<ImTextureData>();
            }
            UploadRgbaToTextureData(*ReaderPreviewTex, ReaderPreviewRgba.data(), ReaderPreviewW, ReaderPreviewH);
            if (ReaderViewThumbs.size() < ActiveCadEntry.ViewTitles.size())
            {
                ReaderViewThumbs.resize(ActiveCadEntry.ViewTitles.size());
            }
            for (std::size_t VIdx = 0u; VIdx < ActiveCadEntry.ViewTitles.size(); ++VIdx)
            {
                if (ReaderViewThumbs[VIdx] == nullptr)
                {
                    ReaderViewThumbs[VIdx] = std::make_unique<ImTextureData>();
                }
                UploadRgbaToTextureData(*ReaderViewThumbs[VIdx], ReaderPreviewRgba.data(), ReaderPreviewW, ReaderPreviewH);
            }
            return;
        }
    }

    SynthesizeInstantPlaceholderCardRgba(
        560u,
        384u,
        ActiveCadEntry.CameraPresetIdx + ActiveViewIndex,
        ActiveCadEntry.Category,
        ReaderPreviewRgba);
    ReaderPreviewW = 560u;
    ReaderPreviewH = 384u;
    if (ReaderPreviewTex == nullptr)
    {
        ReaderPreviewTex = std::make_unique<ImTextureData>();
    }
    UploadRgbaToTextureData(*ReaderPreviewTex, ReaderPreviewRgba.data(), ReaderPreviewW, ReaderPreviewH);

    if (ReaderViewThumbs.size() < ActiveCadEntry.ViewTitles.size())
    {
        ReaderViewThumbs.resize(ActiveCadEntry.ViewTitles.size());
    }
    for (std::size_t VIdx = 0u; VIdx < ActiveCadEntry.ViewTitles.size(); ++VIdx)
    {
        std::vector<uint8_t> ThumbRgba {};
        uint32_t ThumbW = 220u, ThumbH = 148u;
        bool LoadedDiskThumb = false;
        if (!ActiveCadEntry.ViewThumbnailPaths.empty())
        {
            const std::filesystem::path& ViewPath =
                ActiveCadEntry.ViewThumbnailPaths[VIdx % ActiveCadEntry.ViewThumbnailPaths.size()];
            LoadedDiskThumb = LoadDiskPngPreviewRgba(ViewPath, ThumbRgba, ThumbW, ThumbH);
        }
        if (!LoadedDiskThumb)
        {
            SynthesizeInstantPlaceholderCardRgba(
                220u,
                148u,
                ActiveCadEntry.CameraPresetIdx + static_cast<uint32_t>(VIdx),
                ActiveCadEntry.Category,
                ThumbRgba);
            ThumbW = 220u;
            ThumbH = 148u;
        }
        if (ReaderViewThumbs[VIdx] == nullptr)
        {
            ReaderViewThumbs[VIdx] = std::make_unique<ImTextureData>();
        }
        UploadRgbaToTextureData(*ReaderViewThumbs[VIdx], ThumbRgba.data(), ThumbW, ThumbH);
    }
}

void ProjectBrowser::InitializeDefaultCollection(
    const std::filesystem::path& DefaultProjectsDirectory,
    const std::filesystem::path& FrontierRootDirectory,
    const std::filesystem::path& FrontierBinariesDirectory)
{
    DefaultProjectsDir  = DefaultProjectsDirectory.empty() ? std::filesystem::current_path() / "Projects" : DefaultProjectsDirectory;
    FrontierRootDir     = FrontierRootDirectory.empty() ? std::filesystem::current_path() : FrontierRootDirectory;
    FrontierBinariesDir = FrontierBinariesDirectory.empty() ? (FrontierRootDir / "Binaries" / "Win64") : FrontierBinariesDirectory;

    DraftDestinationDirInput.Begin(DefaultProjectsDir.generic_string().c_str());
    DraftDestinationDirInput.Active = false;
    DiskPathInput.Begin(DefaultProjectsDir.generic_string().c_str());
    DiskPathInput.Active = false;

    for (auto& Entry : Collection)
    {
        if (Entry.ThumbnailTex != nullptr)
        {
            Entry.ThumbnailTex->DestroyPixels();
            Entry.ThumbnailTex->SetStatus(ImTextureStatus_Destroyed);
            Entry.ThumbnailTex.reset();
        }
    }
    if (ReaderPreviewTex != nullptr)
    {
        ReaderPreviewTex->DestroyPixels();
        ReaderPreviewTex->SetStatus(ImTextureStatus_Destroyed);
        ReaderPreviewTex.reset();
    }
    for (auto& ViewTex : ReaderViewThumbs)
    {
        if (ViewTex != nullptr)
        {
            ViewTex->DestroyPixels();
            ViewTex->SetStatus(ImTextureStatus_Destroyed);
            ViewTex.reset();
        }
    }
    ReaderViewThumbs.clear();
    Collection.clear();

    auto AddSample = [&](
        std::string          Id,
        std::string          Title,
        std::string          Ext,
        BrowserEntryCategory Cat,
        std::string          Summary,
        std::string          Desc,
        std::string          Opened,
        std::filesystem::path Path,
        std::vector<std::string> Views,
        std::vector<std::string> Revs,
        std::vector<BrowserReviewNote> Notes,
        bool                 Starred,
        uint32_t             CamPreset)
    {
        BrowserCollectionEntry Entry {};
        Entry.Identifier      = std::move(Id);
        Entry.Title           = std::move(Title);
        Entry.Suffix       = std::move(Ext);
        Entry.Category        = Cat;
        Entry.SummaryCaption  = std::move(Summary);
        Entry.Description     = std::move(Desc);
        Entry.LastOpenedText  = std::move(Opened);
        Entry.FilePath        = std::move(Path);
        Entry.ViewTitles      = std::move(Views);
        Entry.RevisionTitles  = std::move(Revs);
        Entry.Notes           = std::move(Notes);
        Entry.Starred         = Starred;
        Entry.CameraPresetIdx = CamPreset;
        PopulateDefaultProjectScreenshotPaths(Entry);
        RenderThumbnailForEntry(Entry, 0u);
        Collection.push_back(std::move(Entry));
    };

    // Default Project (scaffolded on disk when missing) is the only built-in library entry
    const std::filesystem::path DefaultProjectSpaceFile =
        DefaultProjectsDir / "DefaultProject" / "DefaultProject.projectspace";
    {
        std::error_code ExistsEc {};
        if (!std::filesystem::exists(DefaultProjectSpaceFile, ExistsEc))
        {
            Configuration::ProjectScaffoldSpecification DefaultSpec {};
            DefaultSpec.DisplayName          = "Default Project";
            DefaultSpec.DestinationDirectory = DefaultProjectsDir;
            DefaultSpec.FrontierRootPath     = FrontierRootDir;
            DefaultSpec.FrontierBinariesPath = FrontierBinariesDir;
            DefaultSpec.InitialTheme         = ActiveTheme;
            DefaultSpec.EnableFrontierWorld  = true;
            DefaultSpec.EnableUvWorkspace    = false;
            (void)Configuration::ProjectGenerator::GenerateProject(DefaultSpec);
        }
    }

    AddSample(
        "default",
        "Default Project",
        ".projectspace",
        BrowserEntryCategory::Project,
        "Blank Scene \u00B7 Ground Plane & Clear Sky",
        "Default Frontier project. Opens in Frontier with a blank scene: one ground plane under a clear daylight sky.",
        "Just now",
        DefaultProjectSpaceFile,
        { "Blank Scene", "Ground Plane", "Clear Sky" },
        { "Blank plane & sky scene", "Initial default project" },
        { { "Frontier", "F", "Default project \u2014 use + New Project to create another blank plane & sky project.", "Just now" } },
        true,
        0u);

    // Built-in compiled SolidArc vehicle reference sketches (open strictly in SolidArc)
    const std::filesystem::path VehiclesDir = FrontierRootDir / "Content" / "SolidArc" / "Vehicles";
    std::error_code VehEc {};
    if (std::filesystem::exists(VehiclesDir, VehEc))
    {
        const std::array<const char*, 3> VehicleOrder = {{ "Egoist", "Liger", "Quicksilver" }};
        uint32_t PresetIdx = 1u;
        for (const char* Name : VehicleOrder)
        {
            const std::filesystem::path SketchFile = VehiclesDir / (std::string(Name) + ".solidarc");
            if (!std::filesystem::exists(SketchFile, VehEc)) continue;
            std::string HeaderTitle, HeaderDesc;
            std::vector<uint8_t> UnusedPng;
            (void)Workspaces::Sketcher::LoadSketcherPreviewHeader(SketchFile.string(), HeaderTitle, HeaderDesc, UnusedPng);
            AddSample(
                "solidarc_" + LowercaseString(Name),
                HeaderTitle.empty() ? std::string(Name) : HeaderTitle,
                ".solidarc",
                BrowserEntryCategory::Cad,
                "SolidArc Vehicle Sketch \u00B7 Opens in SolidArc",
                HeaderDesc.empty()
                    ? ("Compiled SolidArc vehicle sketch (" + SketchFile.filename().string() + "). Opens in SolidArc for Class-A NURBS surfacing.")
                    : HeaderDesc,
                "Compiled",
                SketchFile,
                { "Studio 3/4", "Reference Buck", "Retopology" },
                { "Compiled Blender 5.2 vehicle · Embedded BVH & creases" },
                { { "SolidArc", "S", "Pre-compiled reference vehicle — select Open with SolidArc to inspect Zebra curvature and trace NURBS panels.", "Compiled" } },
                true,
                PresetIdx++);
        }
    }

    std::error_code Ec {};
    if (std::filesystem::exists(DefaultProjectsDir, Ec))
    {
        (void)ScanFolderForEntries(DefaultProjectsDir);
    }
}

void ProjectBrowser::OpenNewProjectSheet(std::string_view InitialName, const std::filesystem::path& DestinationFolder)
{
    DraftProjectNameInput.Begin(std::string(InitialName).c_str());
    if (!DestinationFolder.empty())
    {
        DraftDestinationDirInput.Begin(DestinationFolder.generic_string().c_str());
    }
    else if (DraftDestinationDirInput.Length == 0u)
    {
        DraftDestinationDirInput.Begin(DefaultProjectsDir.generic_string().c_str());
    }
    NewProjectModalOpen = true;
    DiskPathModalOpen   = false;
}

Configuration::ProjectScaffoldOutcome ProjectBrowser::TriggerCreateProjectFromDraft(bool LaunchImmediately)
{
    Configuration::ProjectScaffoldSpecification Spec {};
    Spec.DisplayName          = DraftProjectNameInput.Text;
    Spec.DestinationDirectory = std::filesystem::path(DraftDestinationDirInput.Text);
    Spec.FrontierRootPath     = FrontierRootDir;
    Spec.FrontierBinariesPath = FrontierBinariesDir;
    Spec.InitialTheme         = ActiveTheme;
    Spec.EnableFrontierWorld  = true;
    Spec.EnableUvWorkspace    = false;

    auto Outcome = Configuration::ProjectGenerator::GenerateProject(Spec);
    if (Outcome.Succeeded)
    {
        NewProjectModalOpen   = false;
        StatusBannerMessage   = "Created project " + Outcome.PascalIdentifier + " at " + Outcome.ProjectRootDirectory.generic_string();
        StatusBannerRemaining = 5.0;
        (void)RegisterDiskPathInCollection(Outcome.ProjectSpaceFile, !LaunchImmediately);

        if (LaunchImmediately && LaunchCallback)
        {
            BrowserWorkspaceLaunchDirective Directive {};
            Directive.TargetWorkspace    = Workspaces::HostWorkspaceTarget::FrontierWorld;
            Directive.ProjectTitle       = Outcome.PascalIdentifier;
            Directive.SelectedFilePath   = Outcome.ProjectSpaceFile;
            Directive.BlankPlaneSkyScene = true;
            LaunchCallback(Directive);
        }
    }
    else
    {
        StatusBannerMessage   = Outcome.Diagnostic;
        StatusBannerRemaining = 5.0;
    }
    return Outcome;
}

bool ProjectBrowser::RegisterDiskPathInCollection(const std::filesystem::path& DiskPath, bool ActivateInReader)
{
    if (DiskPath.empty())
    {
        return false;
    }

    std::error_code Ec {};
    if (std::filesystem::is_directory(DiskPath, Ec))
    {
        const std::filesystem::path CandidateSpace = DiskPath / (DiskPath.filename().string() + ProjectSpaceRepository::ContainerSuffix);
        if (std::filesystem::exists(CandidateSpace, Ec))
        {
            return RegisterDiskPathInCollection(CandidateSpace, ActivateInReader);
        }
        return ScanFolderForEntries(DiskPath) > 0u;
    }

    for (std::size_t Idx = 0u; Idx < Collection.size(); ++Idx)
    {
        if (Collection[Idx].FilePath == DiskPath)
        {
            if (ActivateInReader)
            {
                ActivateEntryByIndex(static_cast<int32_t>(Idx));
            }
            return true;
        }
    }

    const std::string ExtLower = LowercaseString(DiskPath.extension().string());
    BrowserEntryCategory Cat   = BrowserEntryCategory::Project;
    if (MatchesSolidArcSketchSuffix(ExtLower) || ExtLower == ".step" || ExtLower == ".stp" || ExtLower == ".iges" || ExtLower == ".igs")
    {
        Cat = BrowserEntryCategory::Cad;
    }
    else if (ExtLower == ".obj" || ExtLower == ".uvspace" || ExtLower == ".geometryspace" || ExtLower == ".geometry")
    {
        Cat = BrowserEntryCategory::Geometry;
    }

    std::string Title = DiskPath.stem().string();
    std::string EmbeddedDesc {};
    if (ExtLower == ".projectspace")
    {
        ProjectSpaceDocument LoadedDoc {};
        std::string          Diag      {};
        if (ProjectSpaceRepository::Load(DiskPath, LoadedDoc, Diag) && !LoadedDoc.ProjectTitle.empty())
        {
            Title = LoadedDoc.ProjectTitle;
        }
    }
    else if (MatchesSolidArcSketchSuffix(ExtLower))
    {
        std::string HeaderTitle;
        std::vector<uint8_t> UnusedPng;
        if (Workspaces::Sketcher::LoadSketcherPreviewHeader(DiskPath.string(), HeaderTitle, EmbeddedDesc, UnusedPng) && !HeaderTitle.empty())
        {
            Title = HeaderTitle;
        }
    }

    BrowserCollectionEntry Entry {};
    Entry.Identifier      = "disk_" + std::to_string(Collection.size() + 1u);
    Entry.Title           = Title.empty() ? "LocalEntry" : Title;
    Entry.Suffix       = DiskPath.extension().empty() ? ".projectspace" : DiskPath.extension().string();
    Entry.Category        = Cat;
    Entry.SummaryCaption  = (Cat == BrowserEntryCategory::Cad)
                                ? "SolidArc Parametric Sketch · Opens in SolidArc"
                                : (Cat == BrowserEntryCategory::Geometry)
                                      ? "Local Geometry · UVWorkspace & Frontier"
                                      : "Local C++20 Frontier Project · 3 Targets";
    Entry.Description     = !EmbeddedDesc.empty()
                                ? EmbeddedDesc
                                : ("Mounted from local filesystem (" + DiskPath.generic_string() + ").");
    Entry.LastOpenedText  = "Just now";
    Entry.FilePath        = DiskPath;
    Entry.ViewTitles      = (Cat == BrowserEntryCategory::Cad)
                                ? std::vector<std::string>{ "Isometric", "Front", "Drawing Sheet" }
                                : (Cat == BrowserEntryCategory::Geometry)
                                      ? std::vector<std::string>{ "Geometry", "UV layout", "Surface" }
                                      : std::vector<std::string>{ "Studio", "Courtyard", "Workshop" };
    Entry.RevisionTitles  = { "Local working tree · Current" };
    Entry.Starred         = true;
    Entry.LocalDiskEntry  = true;
    Entry.CameraPresetIdx = static_cast<uint32_t>(Collection.size() % 5u);

    if (ExtLower == ".projectspace")
    {
        if (const auto* SceneAdapter = Lifecycle::ProjectEditorSceneRegistry::FindMatchingAdapter(DiskPath);
            SceneAdapter != nullptr && SceneAdapter->QueryBrowserDescriptor)
        {
            Lifecycle::ProjectBrowserDisplayDescriptor Desc {};
            if (SceneAdapter->QueryBrowserDescriptor(DiskPath, FrontierRootDir, Desc))
            {
                if (!Desc.SummaryCaption.empty())
                {
                    Entry.SummaryCaption = std::move(Desc.SummaryCaption);
                }
                if (!Desc.Description.empty())
                {
                    Entry.Description = std::move(Desc.Description);
                }
                if (!Desc.ViewTitles.empty())
                {
                    Entry.ViewTitles = std::move(Desc.ViewTitles);
                }
                if (!Desc.ViewThumbnailPaths.empty())
                {
                    Entry.ViewThumbnailPaths = std::move(Desc.ViewThumbnailPaths);
                }
            }
        }
        PopulateDefaultProjectScreenshotPaths(Entry);
    }

    RenderThumbnailForEntry(Entry, 0u);

    Collection.insert(Collection.begin(), std::move(Entry));
    if (ActivateInReader)
    {
        ActivateEntryByIndex(0);
    }
    return true;
}

uint32_t ProjectBrowser::ScanFolderForEntries(const std::filesystem::path& FolderPath)
{
    std::error_code Ec {};
    if (FolderPath.empty() || !std::filesystem::exists(FolderPath, Ec))
    {
        return 0u;
    }

    uint32_t Added = 0u;
    auto InspectFile = [&](const std::filesystem::path& Candidate)
    {
        const std::string Ext = LowercaseString(Candidate.extension().string());
        if (Ext == ".projectspace" || MatchesSolidArcSketchSuffix(Ext) || Ext == ".obj" || Ext == ".uvspace" || Ext == ".geometryspace")
        {
            if (RegisterDiskPathInCollection(Candidate, false))
            {
                ++Added;
            }
        }
    };

    for (const auto& DirEntry : std::filesystem::directory_iterator(FolderPath, Ec))
    {
        if (Ec)
        {
            break;
        }
        if (DirEntry.is_regular_file(Ec))
        {
            InspectFile(DirEntry.path());
        }
        else if (DirEntry.is_directory(Ec))
        {
            for (const auto& Sub : std::filesystem::directory_iterator(DirEntry.path(), Ec))
            {
                if (!Ec && Sub.is_regular_file(Ec))
                {
                    InspectFile(Sub.path());
                }
            }
        }
    }
    return Added;
}

void ProjectBrowser::ActivateEntryByIndex(int32_t EntryIndex) noexcept
{
    if (EntryIndex < 0 || static_cast<std::size_t>(EntryIndex) >= Collection.size())
    {
        ActiveEntryIndex = -1;
        return;
    }
    ActiveEntryIndex     = EntryIndex;
    ActiveViewIndex      = 0u;
    ActiveRevisionIndex  = 0u;
    ReaderZoomPercent    = 100.0f;
    ActiveInspectorTab   = BrowserInspectorTab::Details;
    RevisionDropdownOpen = false;
    RefreshReaderPreviewTexture();
}

void ProjectBrowser::ReturnToLibrary() noexcept
{
    ActiveEntryIndex     = -1;
    RevisionDropdownOpen = false;
}

void ProjectBrowser::RefreshEntryThumbnailsFromDisk()
{
    for (auto& Entry : Collection)
    {
        if (!Entry.FilePath.empty() && LowercaseString(Entry.FilePath.extension().string()) == ".projectspace")
        {
            if (const auto* SceneAdapter = Lifecycle::ProjectEditorSceneRegistry::FindMatchingAdapter(Entry.FilePath);
                SceneAdapter != nullptr && SceneAdapter->QueryBrowserDescriptor)
            {
                Lifecycle::ProjectBrowserDisplayDescriptor Desc {};
                if (SceneAdapter->QueryBrowserDescriptor(Entry.FilePath, FrontierRootDir, Desc) &&
                    !Desc.ViewThumbnailPaths.empty())
                {
                    Entry.ViewThumbnailPaths = std::move(Desc.ViewThumbnailPaths);
                }
            }
        }
        PopulateDefaultProjectScreenshotPaths(Entry);
        if (!Entry.ViewThumbnailPaths.empty())
        {
            RenderThumbnailForEntry(Entry, 0u);
        }
    }
    if (ActiveEntryIndex >= 0 && static_cast<std::size_t>(ActiveEntryIndex) < Collection.size())
    {
        RefreshReaderPreviewTexture();
    }
}

void ProjectBrowser::Render(Rectangle2D ViewportBounds, double DeltaSeconds, float DpiScale)
{
    if (ImGui::GetCurrentContext() == nullptr || ViewportBounds.Width < 64.0f || ViewportBounds.Height < 64.0f)
    {
        return;
    }
    if (Collection.empty())
    {
        InitializeDefaultCollection();
    }

    ThemeRepository BrowserThemeRepo {};
    BrowserThemeRepo.ConfigureTheme(ActiveTheme);
    ControlAppearance::ConfigureTheme(BrowserThemeRepo);

    const float SafeScale = (DpiScale > 0.5f) ? DpiScale : 1.0f;
    PixelSpace  Surface(ImGui::GetBackgroundDrawList(), Point2D{ ViewportBounds.X, ViewportBounds.Y }, SafeScale);

    const Rectangle2D LogicalBounds {
        0.0f,
        0.0f,
        ViewportBounds.Width / SafeScale,
        ViewportBounds.Height / SafeScale,
    };

    const Point2D MousePos = Surface.QueryMousePosition();
    ControlPointer Pointer {};
    Pointer.X        = MousePos.X;
    Pointer.Y        = MousePos.Y;
    Pointer.Down     = Surface.QueryMouseDown(0);
    Pointer.Pressed  = Surface.QueryMouseClicked(0);
    Pointer.Released = Surface.QueryMouseReleased(0);

    // Block background click-through when modal sheets are open
    ControlPointer BackgroundPointer = Pointer;
    if (NewProjectModalOpen || DiskPathModalOpen)
    {
        BackgroundPointer.Down     = false;
        BackgroundPointer.Pressed  = false;
        BackgroundPointer.Released = false;
        BackgroundPointer.Enabled  = false;
    }

    if (StatusBannerRemaining > 0.0)
    {
        StatusBannerRemaining = std::max(0.0, StatusBannerRemaining - std::max(0.0, DeltaSeconds));
    }

    ImDrawList*   BgList        = ImGui::GetBackgroundDrawList();
    const ImGuiIO& Io           = ImGui::GetIO();
    const Point2D PhysicalMouse { Io.MousePos.x, Io.MousePos.y };

    uint64_t BrowserSig = 14695981039346656037ull;
    BrowserSig = RetainedCanvasCache::MixHash(BrowserSig, static_cast<uint64_t>(ActiveTheme));
    BrowserSig = RetainedCanvasCache::MixHash(BrowserSig, static_cast<uint64_t>(ActiveFilter));
    BrowserSig = RetainedCanvasCache::MixHash(BrowserSig, static_cast<uint64_t>(ActiveInspectorTab));
    BrowserSig = RetainedCanvasCache::MixHash(BrowserSig, static_cast<uint64_t>(static_cast<uint32_t>(ActiveEntryIndex + 1)));
    BrowserSig = RetainedCanvasCache::MixHash(BrowserSig, static_cast<uint64_t>(ActiveViewIndex));
    BrowserSig = RetainedCanvasCache::MixHash(BrowserSig, static_cast<uint64_t>(ActiveRevisionIndex));
    BrowserSig = RetainedCanvasCache::MixHash(BrowserSig, static_cast<uint64_t>(SortModeIndex));
    BrowserSig = RetainedCanvasCache::MixHash(BrowserSig, static_cast<uint64_t>(static_cast<int32_t>(ReaderZoomPercent * 10.0f)));
    BrowserSig = RetainedCanvasCache::MixHash(BrowserSig, static_cast<uint64_t>(static_cast<int32_t>(LibraryScrollY * 4.0f)));
    BrowserSig = RetainedCanvasCache::MixHash(BrowserSig, Collection.size());
    BrowserSig = RetainedCanvasCache::MixHash(
        BrowserSig,
        (LeftRailCollapsed ? 1ull : 0ull) |
        (RightPaneCollapsed ? 2ull : 0ull) |
        (SortDropdownOpen ? 4ull : 0ull) |
        (RevisionDropdownOpen ? 8ull : 0ull) |
        (ThemeDropdownOpen ? 16ull : 0ull) |
        (static_cast<uint64_t>(FormatPreferredApp[0]) << 8u) |
        (static_cast<uint64_t>(FormatPreferredApp[1]) << 12u) |
        (static_cast<uint64_t>(FormatPreferredApp[2]) << 16u));
    for (std::size_t I = 0u; I < SearchInput.Length; ++I)
    {
        BrowserSig = RetainedCanvasCache::MixHash(BrowserSig, static_cast<uint8_t>(SearchInput.Text[I]));
    }
    for (std::size_t I = 0u; I < CommentInput.Length; ++I)
    {
        BrowserSig = RetainedCanvasCache::MixHash(BrowserSig, static_cast<uint8_t>(CommentInput.Text[I]));
    }

    const bool ForceBrowserRebuild =
        NewProjectModalOpen ||
        DiskPathModalOpen ||
        SortDropdownOpen ||
        RevisionDropdownOpen ||
        ThemeDropdownOpen ||
        SearchInput.Active ||
        CommentInput.Active ||
        Pointer.Down ||
        Pointer.Pressed ||
        Pointer.Released ||
        std::fabs(Io.MouseWheel) > 1.0e-4f ||
        Io.WantTextInput;

    const bool ReplayedBackground =
        RetainedCanvas.QueryReusableStationary(BrowserSig, ViewportBounds, PhysicalMouse, ForceBrowserRebuild) &&
        RetainedCanvas.ReplayInto(BgList, PhysicalMouse);

    if (!ReplayedBackground)
    {
        RetainedCanvas.BeginCapture(BgList);
        if (ActiveEntryIndex >= 0 && static_cast<std::size_t>(ActiveEntryIndex) < Collection.size())
        {
            RenderReaderMode(Surface, LogicalBounds, BackgroundPointer, DeltaSeconds);
        }
        else
        {
            RenderLibraryMode(Surface, LogicalBounds, BackgroundPointer, DeltaSeconds);
        }
        if (!ForceBrowserRebuild)
        {
            RetainedCanvas.EndCapture(BgList, BrowserSig, ViewportBounds, PhysicalMouse);
        }
        else
        {
            RetainedCanvas.Invalidate();
        }
    }

    if (NewProjectModalOpen)
    {
        PixelSpace ModalSurface(ImGui::GetForegroundDrawList(), Point2D{ ViewportBounds.X, ViewportBounds.Y }, SafeScale);
        RenderNewProjectModal(ModalSurface, LogicalBounds, Pointer);
    }
    else if (DiskPathModalOpen)
    {
        PixelSpace ModalSurface(ImGui::GetForegroundDrawList(), Point2D{ ViewportBounds.X, ViewportBounds.Y }, SafeScale);
        RenderDiskPathModal(ModalSurface, LogicalBounds, Pointer);
    }

    if (StatusBannerRemaining > 0.0 && !StatusBannerMessage.empty())
    {
        const BrowserSwatchScheme P = QueryBrowserPalette(ActiveTheme);
        PixelSpace ToastSurface(ImGui::GetForegroundDrawList(), Point2D{ ViewportBounds.X, ViewportBounds.Y }, SafeScale);
        const float ToastW = std::min(560.0f, LogicalBounds.Width - 40.0f);
        const Rectangle2D ToastRect { (LogicalBounds.Width - ToastW) * 0.5f, LogicalBounds.Height - 54.0f, ToastW, 34.0f };
        ToastSurface.FillRectangle(ToastRect, P.NestedBg, 9.0f);
        ToastSurface.StrokeRectangle(ToastRect, P.Line, 9.0f, 1.0f);
        ToastSurface.TextCentered(ToastRect, 11.0f, P.Ink, StatusBannerMessage.c_str());
    }
}

void ProjectBrowser::RenderLibraryMode(
    PixelSpace&           Surface,
    Rectangle2D           LogicalBounds,
    const ControlPointer& Pointer,
    double                DeltaSeconds)
{
    (void)DeltaSeconds;
    const BrowserSwatchScheme P = QueryBrowserPalette(ActiveTheme);
    Surface.FillRectangle(LogicalBounds, P.MainBg, 0.0f);

    constexpr float HeaderH = 64.0f;
    const float     LeftW   = LeftRailCollapsed ? 44.0f : 204.0f;
    const float     RightW  = RightPaneCollapsed ? 44.0f : 302.0f;
    const float     MainX   = LeftW;
    const float     MainW   = std::max(260.0f, LogicalBounds.Width - LeftW - RightW);
    const float     RightX  = MainX + MainW;

    auto FormatIndexForCategory = [](BrowserEntryCategory Cat) noexcept -> std::size_t
    {
        switch (Cat)
        {
        case BrowserEntryCategory::Cad:      return 1u;
        case BrowserEntryCategory::Geometry: return 2u;
        case BrowserEntryCategory::Project:
        default:                             return 0u;
        }
    };

    // Tally counts for left ProjectZeroLook.css summary tiles
    uint32_t ProjectsCount = 0u;
    uint32_t StarredCount  = 0u;
    for (const auto& E : Collection)
    {
        if (E.Category == BrowserEntryCategory::Project) ++ProjectsCount;
        if (E.Starred) ++StarredCount;
    }

    // 1. Left Outliner Rail (204px / 44px collapsed) — ProjectZeroLook.css
    const Rectangle2D LeftPane { 0.0f, 0.0f, LeftW, LogicalBounds.Height };
    Surface.FillRectangle(LeftPane, P.PanelBg, 0.0f);
    Surface.StrokeLine({ LeftW, 0.0f }, { LeftW, LogicalBounds.Height }, P.Line, 1.0f);
    Surface.StrokeLine({ 0.0f, HeaderH }, { LeftW, HeaderH }, P.Line, 1.0f);

    if (LeftRailCollapsed)
    {
        ButtonDescriptor ExpandBtn {};
        ExpandBtn.Label    = ">";
        ExpandBtn.Tone     = ButtonTone::Ghost;
        ExpandBtn.FontSize = 13.0f;
        if (CapsuleButton::Construct(Surface, { 8.0f, 18.0f, 28.0f, 28.0f }, ExpandBtn, Pointer).Pressed)
        {
            LeftRailCollapsed = false;
        }
    }
    else
    {
        // Header pill: [ • Files ] + circular < collapse button
        const Rectangle2D FilesPill { 14.0f, 17.0f, 70.0f, 30.0f };
        Surface.FillRectangle(FilesPill, P.NestedBg, 11.0f);
        Surface.StrokeRectangle(FilesPill, P.Line, 11.0f, 1.0f);
        Surface.FillCircle({ FilesPill.X + 13.0f, FilesPill.Center().Y }, 3.0f, P.PzSelect);
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { FilesPill.X + 23.0f, FilesPill.Y + 8.5f }, 11.5f, P.Ink, "Files");

        const Rectangle2D CollapseRect { LeftW - 40.0f, 18.0f, 28.0f, 28.0f };
        const bool CollapseHov = CollapseRect.Contains({ Pointer.X, Pointer.Y });
        Surface.FillRectangle(CollapseRect, CollapseHov ? P.NestedBg : P.TileBg, 14.0f);
        Surface.StrokeRectangle(CollapseRect, P.Line, 14.0f, 1.0f);
        Surface.TextCentered(CollapseRect, 11.5f, CollapseHov ? P.Ink : P.Muted, "<");
        if (CollapseHov && Pointer.Pressed)
        {
            LeftRailCollapsed = true;
        }

        float NavY = HeaderH + 14.0f;

        // 2-column .pz-tally-grid (Projects + Starred)
        {
            const float TileGap = 8.0f;
            const float TallyW  = (LeftW - 24.0f - TileGap) * 0.5f;
            const float TallyH  = 78.0f;
            auto DrawTallyTile = [&](float TX, ColorRgba BadgeBg, bool IsStar, const char* Label, uint32_t Count, BrowserFilterMode TargetFilter)
            {
                const Rectangle2D TRect { TX, NavY, TallyW, TallyH };
                const bool THov = TRect.Contains({ Pointer.X, Pointer.Y });
                Surface.FillRectangle(TRect, P.CardFace, 16.0f);
                Surface.StrokeRectangle(TRect, THov ? P.PzSelect : P.CardEdge, 16.0f, 1.0f);

                const Point2D IconC { TRect.X + 22.0f, TRect.Y + 23.0f };
                Surface.FillCircle(IconC, 13.0f, BadgeBg);
                if (IsStar)
                {
                    ConstructStarPolygon(Surface, { IconC.X - 8.5f, IconC.Y - 8.5f, 17.0f, 17.0f }, false, { 18u, 18u, 18u, 255u });
                }
                else
                {
                    DrawGrid2x2Glyph(Surface, IconC, 6.2f, { 18u, 18u, 18u, 255u });
                }

                Surface.Text({ TRect.X + 11.0f, TRect.Y + 43.0f }, 9.5f, P.Muted, Label);
                char CBuf[16]{};
                std::snprintf(CBuf, sizeof(CBuf), "%u", Count);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { TRect.X + 11.0f, TRect.Y + 57.0f }, 13.5f, P.Ink, CBuf);

                if (THov && Pointer.Pressed)
                {
                    ActiveFilter   = TargetFilter;
                    LibraryScrollY = 0.0f;
                }
            };
            DrawTallyTile(12.0f,                    P.PzOn,     false, "Projects", ProjectsCount, BrowserFilterMode::Projects);
            DrawTallyTile(12.0f + TallyW + TileGap, P.PzSelect, true,  "Starred",  StarredCount,  BrowserFilterMode::Starred);
            NavY += TallyH + 18.0f;
        }

        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { 18.0f, NavY }, 9.0f, P.Faint, "WORKSPACE");
        NavY += 18.0f;

        auto ConstructNavRow = [&](const char* Label, BrowserFilterMode Mode, const ColorRgba* FormatDot, int WorkspaceGlyph, int32_t TrailingCount)
        {
            const Rectangle2D RowRect { 10.0f, NavY, LeftW - 20.0f, 34.0f };
            const bool Active  = (ActiveFilter == Mode);
            const bool Hovered = RowRect.Contains({ Pointer.X, Pointer.Y });
            if (Active || Hovered)
            {
                Surface.FillRectangle(RowRect, Active ? P.Selected : P.Control, 10.0f);
                if (Active)
                {
                    Surface.StrokeRectangle(RowRect, P.CardEdge, 10.0f, 1.0f);
                    Surface.FillRectangle({ RowRect.X + 2.0f, RowRect.Y + 8.0f, 3.0f, RowRect.Height - 16.0f }, P.PzSelect, 1.5f);
                }
            }
            float TextX = RowRect.X + 10.0f;
            if (FormatDot != nullptr)
            {
                Surface.FillRectangle({ TextX + 3.0f, RowRect.Y + 12.5f, 9.0f, 9.0f }, *FormatDot, 3.0f);
                TextX += 21.0f;
            }
            else if (WorkspaceGlyph >= 0)
            {
                const Rectangle2D Seat { TextX, RowRect.Y + 4.5f, 25.0f, 25.0f };
                Surface.FillRectangle(Seat, Active ? P.CardEdge : P.NestedBg, 7.0f);
                const ColorRgba IconInk = Active ? P.Ink : P.Muted;
                if (WorkspaceGlyph == 0)      DrawGrid2x2Glyph(Surface, Seat.Center(), 5.6f, IconInk);
                else if (WorkspaceGlyph == 1) DrawClockGlyph(Surface, Seat.Center(), 5.6f, IconInk);
                else                          ConstructStarPolygon(Surface, { Seat.X + 5.0f, Seat.Y + 5.0f, 15.0f, 15.0f }, false, IconInk);
                TextX += 33.0f;
            }
            WorkspaceAppearance::ConstructWeightedText(
                Surface, Active ? FontWeightClass::Medium : FontWeightClass::Regular,
                { TextX, RowRect.Y + 10.0f }, 11.2f, Active ? P.Ink : P.Muted, Label);
            if (TrailingCount >= 0)
            {
                char CountBuf[16]{};
                std::snprintf(CountBuf, sizeof(CountBuf), "%d", TrailingCount);
                Surface.TextRightAligned({ RowRect.X, RowRect.Y, RowRect.Width - 10.0f, RowRect.Height }, 10.0f, P.Faint, CountBuf);
            }
            if (Hovered && Pointer.Pressed)
            {
                ActiveFilter   = Mode;
                LibraryScrollY = 0.0f;
            }
            NavY += 37.0f;
        };

        ConstructNavRow("All files", BrowserFilterMode::AllFiles, nullptr, 0, static_cast<int32_t>(Collection.size()));
        ConstructNavRow("Recent",    BrowserFilterMode::Recent,   nullptr, 1, -1);
        ConstructNavRow("Starred",   BrowserFilterMode::Starred,  nullptr, 2, -1);

        NavY += 14.0f;
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { 18.0f, NavY }, 9.0f, P.Faint, "FORMATS");
        NavY += 18.0f;
        ConstructNavRow("Projects", BrowserFilterMode::Projects, &P.DotProj, -1, -1);
        ConstructNavRow("CAD",      BrowserFilterMode::Cad,      &P.DotCad,  -1, -1);
        ConstructNavRow("Geometry", BrowserFilterMode::Geometry, &P.DotGeom, -1, -1);

        // Clean ProjectZeroLook.css bottom rail link (removed obsolete "Your files. Your folders." copy)
        const float BrowseFootY = std::max(NavY + 18.0f, LogicalBounds.Height - 44.0f);
        Surface.StrokeLine({ 12.0f, BrowseFootY - 8.0f }, { LeftW - 12.0f, BrowseFootY - 8.0f }, P.Line, 1.0f);
        const Rectangle2D BrowseLinkRect { 12.0f, BrowseFootY, LeftW - 24.0f, 28.0f };
        const bool BrowseHov = BrowseLinkRect.Contains({ Pointer.X, Pointer.Y });
        if (BrowseHov)
        {
            Surface.FillRectangle(BrowseLinkRect, P.Control, 8.0f);
        }
        Surface.Text({ BrowseLinkRect.X + 8.0f, BrowseLinkRect.Y + 7.0f }, 10.5f, BrowseHov ? P.Ink : P.Muted, "Browse files \xE2\x86\x97");
        if (BrowseHov && Pointer.Pressed)
        {
            const auto ChosenDir = InvokeNativeOsDialog(true);
            if (!ChosenDir.empty())
            {
                const uint32_t Count = ScanFolderForEntries(ChosenDir);
                StatusBannerMessage   = "Scanned folder (" + std::to_string(Count) + " entries mounted)";
                StatusBannerRemaining = 4.0;
            }
            else
            {
                DiskPathModalOpen = true;
            }
        }
    }

    // 2. Center Header (64px) — Project browser + FRONTIER · SOLIDARC badge + OLED dropdown + + New Project + Open from disk
    Surface.FillRectangle({ MainX, 0.0f, MainW, HeaderH }, P.PanelBg, 0.0f);
    Surface.StrokeLine({ MainX, HeaderH }, { MainX + MainW, HeaderH }, P.Line, 1.0f);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { MainX + 24.0f, 22.0f }, 16.0f, P.Ink, "Project browser");

    const float BrandTitleW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::SemiBold, 16.0f, "Project browser");
    const Rectangle2D SuiteBadge { MainX + 24.0f + BrandTitleW + 12.0f, 21.0f, 128.0f, 22.0f };
    if (SuiteBadge.Right() < MainX + MainW - 360.0f)
    {
        Surface.FillRectangle(SuiteBadge, { P.PzSelect.Red, P.PzSelect.Green, P.PzSelect.Blue, 26u }, 11.0f);
        Surface.StrokeRectangle(SuiteBadge, { P.PzSelect.Red, P.PzSelect.Green, P.PzSelect.Blue, 118u }, 11.0f, 1.0f);
        WorkspaceAppearance::ConstructWeightedText(
            Surface, FontWeightClass::SemiBold,
            { SuiteBadge.X + 10.0f, SuiteBadge.Y + 5.5f }, 8.6f, P.PzSelect, "FRONTIER \xC2\xB7 SOLIDARC");
    }

    const float HeaderRight = MainX + MainW - 22.0f;
    const Rectangle2D OpenDiskRect  { HeaderRight - 134.0f, 16.0f, 134.0f, 32.0f };
    const Rectangle2D NewProjRect   { OpenDiskRect.X - 130.0f, 16.0f, 122.0f, 32.0f };
    const Rectangle2D ThemeDropRect { NewProjRect.X - 88.0f, 16.0f, 78.0f, 32.0f };

    constexpr std::array<const char*, 3> ThemeLabels = {{ "OLED", "Dark", "Light" }};
    const uint32_t ActiveThemeIdx = (ActiveTheme == ThemePreset::Oled) ? 0u : ((ActiveTheme == ThemePreset::Dark) ? 1u : 2u);
    if (ThemeDropRect.X > MainX + 180.0f)
    {
        const bool THov = ThemeDropRect.Contains({ Pointer.X, Pointer.Y });
        Surface.FillRectangle(ThemeDropRect, THov ? P.CardEdge : P.NestedBg, 16.0f);
        Surface.StrokeRectangle(ThemeDropRect, P.Line, 16.0f, 1.0f);
        Surface.Text({ ThemeDropRect.X + 14.0f, ThemeDropRect.Y + 9.5f }, 10.5f, P.Ink, ThemeLabels[ActiveThemeIdx]);
        DrawChevronDownGlyph(Surface, { ThemeDropRect.Right() - 15.0f, ThemeDropRect.Center().Y + 0.5f }, 3.4f, P.Muted);
        if (THov && Pointer.Pressed)
        {
            ThemeDropdownOpen = !ThemeDropdownOpen;
            SortDropdownOpen  = false;
        }
    }

    if (ConstructPzPillButton(Surface, NewProjRect, "+  New Project", true, P, Pointer, -1))
    {
        OpenNewProjectSheet();
    }
    if (ConstructPzPillButton(Surface, OpenDiskRect, "Open from disk", false, P, Pointer, 2))
    {
        const auto ChosenFile = InvokeNativeOsDialog(false);
        if (!ChosenFile.empty())
        {
            (void)RegisterDiskPathInCollection(ChosenFile, true);
        }
        else
        {
            DiskPathModalOpen = true;
        }
    }

    // 3. Filter & Sort Collection
    const std::string QueryLower = LowercaseString(SearchInput.Text);
    std::vector<std::size_t> FilteredIndices {};
    FilteredIndices.reserve(Collection.size());
    for (std::size_t Idx = 0u; Idx < Collection.size(); ++Idx)
    {
        const auto& E = Collection[Idx];
        if (!QueryLower.empty())
        {
            const std::string Haystack = LowercaseString(E.Title + " " + E.Suffix + " " + QueryCategoryCaption(E.Category));
            if (Haystack.find(QueryLower) == std::string::npos)
            {
                continue;
            }
        }
        if (ActiveFilter == BrowserFilterMode::Starred && !E.Starred) continue;
        if (ActiveFilter == BrowserFilterMode::Projects && E.Category != BrowserEntryCategory::Project) continue;
        if (ActiveFilter == BrowserFilterMode::Cad && E.Category != BrowserEntryCategory::Cad) continue;
        if (ActiveFilter == BrowserFilterMode::Geometry && E.Category != BrowserEntryCategory::Geometry) continue;
        FilteredIndices.push_back(Idx);
    }
    if (SortModeIndex == 1u)
    {
        std::sort(
            FilteredIndices.begin(),
            FilteredIndices.end(),
            [&](std::size_t A, std::size_t B) { return Collection[A].Title < Collection[B].Title; });
    }

    // 4. Center Library Body
    const Rectangle2D MainBody { MainX, HeaderH, MainW, LogicalBounds.Height - HeaderH };
    Surface.PushClip(MainBody);

    if (MainBody.Contains({ Pointer.X, Pointer.Y }))
    {
        const float Wheel = Surface.QueryMouseWheelY();
        if (std::fabs(Wheel) > 0.01f)
        {
            LibraryScrollY = std::max(0.0f, LibraryScrollY - Wheel * 38.0f);
        }
    }

    const float PadX     = std::clamp(MainW * 0.04f, 22.0f, 40.0f);
    const float ContentX = MainX + PadX;
    const float ContentW = MainW - PadX * 2.0f;
    const float HeadingY = HeaderH + 26.0f - LibraryScrollY;

    const bool AllAreProjects = !FilteredIndices.empty() &&
        std::all_of(FilteredIndices.begin(), FilteredIndices.end(), [&](std::size_t I) { return Collection[I].Category == BrowserEntryCategory::Project; });
    const char* SectionTitle = (ActiveFilter == BrowserFilterMode::AllFiles && AllAreProjects) ? "Projects" : "All files";
    switch (ActiveFilter)
    {
    case BrowserFilterMode::Recent:   SectionTitle = "Recently opened"; break;
    case BrowserFilterMode::Starred:  SectionTitle = "Starred files";   break;
    case BrowserFilterMode::Projects: SectionTitle = "Projects";        break;
    case BrowserFilterMode::Cad:      SectionTitle = "CAD";             break;
    case BrowserFilterMode::Geometry: SectionTitle = "Geometry";        break;
    default: break;
    }
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { ContentX, HeadingY + 3.0f }, 19.0f, P.Ink, SectionTitle);

    char CountCaption[48]{};
    const bool UseProjectNoun = (std::strcmp(SectionTitle, "Projects") == 0);
    std::snprintf(
        CountCaption,
        sizeof(CountCaption),
        "%zu %s",
        FilteredIndices.size(),
        UseProjectNoun ? (FilteredIndices.size() == 1u ? "project" : "projects")
                       : (FilteredIndices.size() == 1u ? "file" : "files"));
    const float TitleWidth = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::SemiBold, 19.0f, SectionTitle);
    Surface.Text({ ContentX + TitleWidth + 12.0f, HeadingY + 9.0f }, 11.0f, P.Muted, CountCaption);

    const Rectangle2D SortBtnRect   { ContentX + ContentW - 126.0f, HeadingY, 126.0f, 32.0f };
    const Rectangle2D SearchBoxRect { SortBtnRect.X - 210.0f, HeadingY, 200.0f, 32.0f };

    // Pill search field + '/' shortcut badge
    Surface.FillRectangle(SearchBoxRect, P.InputBg, 16.0f);
    Surface.StrokeRectangle(SearchBoxRect, SearchInput.Active ? P.PzSelect : P.CardEdge, 16.0f, 1.0f);
    (void)TextInputField::Construct(Surface, { SearchBoxRect.X + 8.0f, SearchBoxRect.Y + 1.0f, SearchBoxRect.Width - 36.0f, SearchBoxRect.Height - 2.0f }, SearchInput, Pointer, 11.0f);
    if (!SearchInput.Active && SearchInput.Length == 0u)
    {
        Surface.Text({ SearchBoxRect.X + 16.0f, SearchBoxRect.Y + 9.5f }, 10.8f, P.Faint, "Search files...");
    }
    const Rectangle2D KbdPill { SearchBoxRect.Right() - 25.0f, SearchBoxRect.Y + 7.0f, 17.0f, 18.0f };
    Surface.FillRectangle(KbdPill, P.NestedBg, 5.0f);
    Surface.TextCentered(KbdPill, 9.0f, P.Muted, "/");

    constexpr std::array<const char*, 2> SortLabels = {{ "Last opened", "Name A-Z" }};
    {
        const bool SortHov = SortBtnRect.Contains({ Pointer.X, Pointer.Y });
        Surface.FillRectangle(SortBtnRect, SortHov ? P.CardEdge : P.NestedBg, 16.0f);
        Surface.StrokeRectangle(SortBtnRect, P.Line, 16.0f, 1.0f);
        Surface.Text({ SortBtnRect.X + 14.0f, SortBtnRect.Y + 9.5f }, 10.8f, P.Ink, SortLabels[SortModeIndex]);
        DrawChevronDownGlyph(Surface, { SortBtnRect.Right() - 15.0f, SortBtnRect.Center().Y + 0.5f }, 3.4f, P.Muted);
        if (SortHov && Pointer.Pressed)
        {
            SortDropdownOpen  = !SortDropdownOpen;
            ThemeDropdownOpen = false;
        }
    }

    // 2-Column ProjectZeroLook.css Tile Grid (.file-card { border-radius: 22px; padding: 8px })
    const float GridTopY = HeadingY + 52.0f;
    const float Gap      = 22.0f;
    const uint32_t Columns = (ContentW >= 520.0f) ? 2u : 1u;
    const float TileW    = (ContentW - Gap * static_cast<float>(Columns - 1u)) / static_cast<float>(Columns);
    const float PreviewH = std::round((TileW - 16.0f) / 1.62f);
    const float TileH    = PreviewH + 140.0f;

    ControlPointer GridPointer = Pointer;
    if (SortDropdownOpen || ThemeDropdownOpen)
    {
        GridPointer.Pressed = false;
    }

    float GridBottomY = GridTopY;

    if (FilteredIndices.empty())
    {
        const Rectangle2D EmptyBox { ContentX, GridTopY + 30.0f, ContentW, 130.0f };
        Surface.TextCentered({ EmptyBox.X, EmptyBox.Y, EmptyBox.Width, 28.0f }, 15.0f, P.Ink, "No matching files");
        Surface.TextCentered({ EmptyBox.X, EmptyBox.Y + 30.0f, EmptyBox.Width, 22.0f }, 11.5f, P.Muted, "Try another name or choose a different format.");
        if (ConstructPzPillButton(Surface, { ContentX + (ContentW - 124.0f) * 0.5f, EmptyBox.Y + 66.0f, 124.0f, 32.0f }, "Clear search", false, P, GridPointer))
        {
            SearchInput.Begin("");
            ActiveFilter = BrowserFilterMode::AllFiles;
        }
        GridBottomY = EmptyBox.Bottom() + 20.0f;
    }
    else
    {
        for (std::size_t Pos = 0u; Pos < FilteredIndices.size(); ++Pos)
        {
            const std::size_t EntryIdx = FilteredIndices[Pos];
            auto& Entry                = Collection[EntryIdx];

            const uint32_t Col = static_cast<uint32_t>(Pos) % Columns;
            const uint32_t Row = static_cast<uint32_t>(Pos) / Columns;
            const Rectangle2D TileRect {
                ContentX + static_cast<float>(Col) * (TileW + Gap),
                GridTopY + static_cast<float>(Row) * (TileH + Gap),
                TileW,
                TileH,
            };
            GridBottomY = std::max(GridBottomY, TileRect.Bottom());

            if (TileRect.Y + TileRect.Height < HeaderH || TileRect.Y > LogicalBounds.Height)
            {
                continue;
            }

            const Rectangle2D ImgRect  { TileRect.X + 8.0f, TileRect.Y + 8.0f, TileRect.Width - 16.0f, PreviewH };
            const Rectangle2D StarRect { ImgRect.Right() - 36.0f, ImgRect.Y + 8.0f, 28.0f, 28.0f };

            const float OpenRowY = TileRect.Bottom() - 41.0f;
            const float OpenBtnW = (TileRect.Width - 28.0f - 8.0f) * 0.5f;
            const Rectangle2D OpenFrontierRect { TileRect.X + 14.0f, OpenRowY, OpenBtnW, 29.0f };
            const Rectangle2D OpenSolidArcRect { OpenFrontierRect.Right() + 8.0f, OpenRowY, OpenBtnW, 29.0f };

            const bool StarHover     = StarRect.Contains({ GridPointer.X, GridPointer.Y });
            const bool OpenBtnHover  = OpenFrontierRect.Contains({ GridPointer.X, GridPointer.Y }) ||
                                       OpenSolidArcRect.Contains({ GridPointer.X, GridPointer.Y });
            const bool TileHover     = TileRect.Contains({ GridPointer.X, GridPointer.Y }) && !StarHover && !OpenBtnHover;

            Surface.FillRectangle(TileRect, P.CardFace, 22.0f);
            Surface.StrokeRectangle(TileRect, TileHover ? P.PzSelect : P.CardEdge, 22.0f, 1.0f);

            Surface.FillRectangle(ImgRect, P.TileBg, 15.0f);
            if (Entry.ThumbnailTex != nullptr)
            {
                Surface.FillTexturedRectangle(ImgRect, Entry.ThumbnailTex.get(), { 0.0f, 0.0f }, { 1.0f, 1.0f }, 15.0f);
            }
            Surface.StrokeRectangle(ImgRect, P.Line, 15.0f, 1.0f);

            if (Entry.LocalDiskEntry)
            {
                const Rectangle2D LocalTag { ImgRect.X + 10.0f, ImgRect.Bottom() - 26.0f, 72.0f, 18.0f };
                Surface.FillRectangle(LocalTag, { 0u, 0u, 0u, 175u }, 9.0f);
                Surface.TextCentered(LocalTag, 8.5f, { 240u, 240u, 240u, 235u }, "LOCAL FILE");
            }

            // Star toggle button
            Surface.FillRectangle(StarRect, { 12u, 12u, 14u, 175u }, 14.0f);
            Surface.StrokeRectangle(StarRect, { 255u, 255u, 255u, 42u }, 14.0f, 1.0f);
            ConstructStarPolygon(
                Surface,
                { StarRect.X + 1.0f, StarRect.Y + 1.0f, StarRect.Width - 2.0f, StarRect.Height - 2.0f },
                Entry.Starred,
                Entry.Starred ? P.PzSelect : ColorRgba{ 255u, 255u, 255u, 190u });

            // Card text block: Title + .projectspace pill badge
            const float TextY = ImgRect.Bottom() + 12.0f;
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { TileRect.X + 14.0f, TextY }, 13.5f, P.Ink, Entry.Title.c_str());

            const float SuffixW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.5f, Entry.Suffix.c_str()) + 16.0f;
            const Rectangle2D ExtBadge { TileRect.Right() - 14.0f - SuffixW, TextY - 1.0f, SuffixW, 19.0f };
            Surface.FillRectangle(ExtBadge, P.NestedBg, 9.5f);
            Surface.StrokeRectangle(ExtBadge, P.Line, 9.5f, 1.0f);
            Surface.TextCentered(ExtBadge, 9.2f, P.Muted, Entry.Suffix.c_str());

            WorkspaceAppearance::ConstructTruncatedText(
                Surface, FontWeightClass::Regular,
                { TileRect.X + 14.0f, TextY + 21.0f }, TileRect.Width - 28.0f, 10.2f, P.Muted, Entry.SummaryCaption.c_str());

            const float MetaLineY = TextY + 43.0f;
            Surface.StrokeLine({ TileRect.X + 14.0f, MetaLineY }, { TileRect.Right() - 14.0f, MetaLineY }, P.Line, 1.0f);
            Surface.FillRectangle({ TileRect.X + 14.0f, MetaLineY + 11.0f, 6.5f, 6.5f }, QueryCategoryDot(Entry.Category, P), 2.5f);
            Surface.Text({ TileRect.X + 26.0f, MetaLineY + 7.5f }, 9.8f, P.Muted, QueryCategoryCaption(Entry.Category));
            Surface.TextRightAligned({ TileRect.X, MetaLineY + 7.5f, TileRect.Width - 14.0f, 16.0f }, 9.8f, P.Faint, Entry.LastOpenedText.c_str());

            // 2-column .card-open bar: [ Frontier ] [ SolidArc ]
            const uint8_t PreferredApp = FormatPreferredApp[FormatIndexForCategory(Entry.Category)];
            const bool LaunchFrontier = ConstructPzPillButton(Surface, OpenFrontierRect, "Frontier", PreferredApp == 0u, P, GridPointer, 0);
            const bool LaunchSolidArc = ConstructPzPillButton(Surface, OpenSolidArcRect, "SolidArc", PreferredApp == 1u, P, GridPointer, 1);

            if ((LaunchFrontier || LaunchSolidArc) && LaunchCallback)
            {
                BrowserWorkspaceLaunchDirective Directive {};
                Directive.TargetWorkspace   = LaunchSolidArc ? Workspaces::HostWorkspaceTarget::SketcherWorkspace
                                                             : Workspaces::HostWorkspaceTarget::FrontierWorld;
                Directive.ProjectTitle      = Entry.Title;
                Directive.SelectedFilePath  = Entry.FilePath;
                Directive.SceneVariantIndex = 0u;
                Surface.PopClip();
                LaunchCallback(Directive);
                return;
            }
            if (StarHover && GridPointer.Pressed)
            {
                Entry.Starred = !Entry.Starred;
            }
            else if (TileHover && GridPointer.Pressed)
            {
                ActivateEntryByIndex(static_cast<int32_t>(EntryIdx));
            }
        }
    }

    // Bottom right "Browse a folder" pill + prototype footer note matching 01-catalogue-default.png
    {
        const Rectangle2D BrowseFolderBtn { ContentX + ContentW - 144.0f, GridBottomY + 18.0f, 144.0f, 32.0f };
        if (BrowseFolderBtn.Bottom() > HeaderH && BrowseFolderBtn.Y < LogicalBounds.Height)
        {
            if (ConstructPzPillButton(Surface, BrowseFolderBtn, "Browse a folder", false, P, GridPointer, 2))
            {
                const auto ChosenDir = InvokeNativeOsDialog(true);
                if (!ChosenDir.empty())
                {
                    const uint32_t Count = ScanFolderForEntries(ChosenDir);
                    StatusBannerMessage   = "Scanned folder (" + std::to_string(Count) + " entries mounted)";
                    StatusBannerRemaining = 4.0;
                }
                else
                {
                    DiskPathModalOpen = true;
                }
            }
        }
        const float NoteY = std::max(GridBottomY + 68.0f, LogicalBounds.Height - 40.0f);
        if (NoteY < LogicalBounds.Height - 12.0f)
        {
            Surface.StrokeLine({ ContentX, NoteY - 12.0f }, { ContentX + ContentW, NoteY - 12.0f }, P.Line, 1.0f);
            Surface.Text({ ContentX, NoteY }, 10.0f, P.Faint, "Pick a card to open the reader, or launch straight into Frontier or SolidArc.");
        }
    }

    if (SortDropdownOpen)
    {
        uint32_t ChosenSort = SortModeIndex;
        const auto DropContact = DropdownSelector::ConstructOptionSheet(
            Surface, SortBtnRect, SortLabels.data(), 2u, SortModeIndex, Pointer, ChosenSort);
        if (DropContact.Pressed)
        {
            SortModeIndex    = ChosenSort;
            SortDropdownOpen = false;
        }
        else if (Pointer.Pressed && !SortBtnRect.Contains({ Pointer.X, Pointer.Y }))
        {
            SortDropdownOpen = false;
        }
    }

    Surface.PopClip();

    // Theme dropdown overlay
    if (ThemeDropdownOpen)
    {
        uint32_t ChosenTheme = ActiveThemeIdx;
        const auto ThemeContact = DropdownSelector::ConstructOptionSheet(
            Surface, ThemeDropRect, ThemeLabels.data(), 3u, ActiveThemeIdx, Pointer, ChosenTheme);
        if (ThemeContact.Pressed)
        {
            ActiveTheme       = (ChosenTheme == 0u) ? ThemePreset::Oled : ((ChosenTheme == 1u) ? ThemePreset::Dark : ThemePreset::Light);
            ThemeDropdownOpen = false;
        }
        else if (Pointer.Pressed && !ThemeDropRect.Contains({ Pointer.X, Pointer.Y }))
        {
            ThemeDropdownOpen = false;
        }
    }

    // 5. Right Project Zero Inspector Pane (302px / 44px collapsed) — Open with + Editors + Format defaults
    const Rectangle2D RightPane { RightX, 0.0f, RightW, LogicalBounds.Height };
    Surface.FillRectangle(RightPane, P.PanelBg, 0.0f);
    Surface.StrokeLine({ RightX, 0.0f }, { RightX, LogicalBounds.Height }, P.Line, 1.0f);
    Surface.StrokeLine({ RightX, HeaderH }, { RightX + RightW, HeaderH }, P.Line, 1.0f);

    if (RightPaneCollapsed)
    {
        ButtonDescriptor ExpandRight {};
        ExpandRight.Label    = "<";
        ExpandRight.Tone     = ButtonTone::Ghost;
        ExpandRight.FontSize = 13.0f;
        if (CapsuleButton::Construct(Surface, { RightX + 8.0f, 18.0f, 28.0f, 28.0f }, ExpandRight, Pointer).Pressed)
        {
            RightPaneCollapsed = false;
        }
    }
    else
    {
        BrowserInspectorTab NextTab = ActiveInspectorTab;
        if (ConstructNumberedInspectorTabs(Surface, { RightX + 12.0f, 16.0f, RightW - 54.0f, 32.0f }, ActiveInspectorTab, P, Pointer, NextTab))
        {
            ActiveInspectorTab = NextTab;
        }

        const Rectangle2D CollapseRRect { RightX + RightW - 36.0f, 18.0f, 28.0f, 28.0f };
        const bool CollapseRHov = CollapseRRect.Contains({ Pointer.X, Pointer.Y });
        Surface.FillRectangle(CollapseRRect, CollapseRHov ? P.NestedBg : P.TileBg, 14.0f);
        Surface.StrokeRectangle(CollapseRRect, P.Line, 14.0f, 1.0f);
        Surface.TextCentered(CollapseRRect, 11.5f, CollapseRHov ? P.Ink : P.Muted, ">");
        if (CollapseRHov && Pointer.Pressed)
        {
            RightPaneCollapsed = true;
        }

        Surface.PushClip({ RightX, HeaderH, RightW, LogicalBounds.Height - HeaderH });
        const float InspX = RightX + 16.0f;
        const float InspW = RightW - 32.0f;
        float       InspY = HeaderH + 18.0f;

        // Breadcrumb: Inspector / Library
        Surface.Text({ InspX, InspY }, 10.0f, P.Faint, "Inspector  /");
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { InspX + 62.0f, InspY }, 10.0f, P.Ink, "Library");
        InspY += 22.0f;

        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { InspX, InspY }, 22.0f, P.Ink, "Open with");
        InspY += 30.0f;
        InspY += DrawWrappedLines(
            Surface, { InspX, InspY }, InspW, 10.2f, 14.5f, P.Muted,
            "Choose the editor each format opens in. Cards and the reader follow this choice.") + 14.0f;

        // .pz-card 1: Editors (Frontier + SolidArc)
        {
            const Rectangle2D EditorsCard { InspX, InspY, InspW, 186.0f };
            Surface.FillRectangle(EditorsCard, P.CardFace, 22.0f);
            Surface.StrokeRectangle(EditorsCard, P.CardEdge, 22.0f, 1.0f);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { EditorsCard.X + 14.0f, EditorsCard.Y + 13.0f }, 11.5f, P.Ink, "Editors");

            auto DrawEditorTile = [&](float TY, bool IsSolidArc, const char* Name, const char* Desc)
            {
                const Rectangle2D AppRect { EditorsCard.X + 10.0f, TY, EditorsCard.Width - 20.0f, 66.0f };
                Surface.FillRectangle(AppRect, P.TileBg, 15.0f);
                Surface.StrokeRectangle(AppRect, P.Line, 15.0f, 1.0f);

                const Rectangle2D IconSeat { AppRect.X + 10.0f, AppRect.Y + 14.0f, 38.0f, 38.0f };
                const ColorRgba SeatColor = IsSolidArc ? ColorRgba{ 132u, 190u, 252u, 255u } : ColorRgba{ 246u, 186u, 108u, 255u };
                Surface.FillRectangle(IconSeat, SeatColor, 11.0f);
                if (IsSolidArc) DrawSolidArcAppGlyph(Surface, IconSeat.Center(), 9.5f, { 22u, 36u, 54u, 255u });
                else            DrawFrontierAppGlyph(Surface, IconSeat.Center(), 9.5f, { 44u, 28u, 10u, 255u });

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { AppRect.X + 58.0f, AppRect.Y + 12.0f }, 12.0f, P.Ink, Name);
                (void)DrawWrappedLines(Surface, { AppRect.X + 58.0f, AppRect.Y + 29.0f }, AppRect.Width - 68.0f, 9.5f, 12.5f, P.Muted, Desc);
            };
            DrawEditorTile(EditorsCard.Y + 38.0f,  false, "Frontier", "Game editor \xC2\xB7 Scenes, levels, lighting and play");
            DrawEditorTile(EditorsCard.Y + 110.0f, true,  "SolidArc", "CAD modelling \xC2\xB7 Parts, sketches and assemblies");
            InspY += EditorsCard.Height + 12.0f;
        }

        // .pz-card 2: Format defaults (Projects, CAD, Geometry)
        {
            const Rectangle2D DefaultsCard { InspX, InspY, InspW, 246.0f };
            Surface.FillRectangle(DefaultsCard, P.CardFace, 22.0f);
            Surface.StrokeRectangle(DefaultsCard, P.CardEdge, 22.0f, 1.0f);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { DefaultsCard.X + 14.0f, DefaultsCard.Y + 13.0f }, 11.5f, P.Ink, "Format defaults");

            struct FormatRowSpec { const char* Name; ColorRgba Dot; std::size_t Idx; };
            const std::array<FormatRowSpec, 3u> Rows = {{
                { "Projects", P.DotProj, 0u },
                { "CAD",      P.DotCad,  1u },
                { "Geometry", P.DotGeom, 2u },
            }};

            float RowY = DefaultsCard.Y + 40.0f;
            for (const auto& R : Rows)
            {
                Surface.FillRectangle({ DefaultsCard.X + 14.0f, RowY + 3.0f, 8.0f, 8.0f }, R.Dot, 2.5f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { DefaultsCard.X + 28.0f, RowY }, 10.5f, P.Ink, R.Name);

                const float ChoiceY = RowY + 20.0f;
                const float ChoiceW = (DefaultsCard.Width - 28.0f - 8.0f) * 0.5f;
                for (uint8_t App = 0u; App < 2u; ++App)
                {
                    const Rectangle2D CRect { DefaultsCard.X + 14.0f + static_cast<float>(App) * (ChoiceW + 8.0f), ChoiceY, ChoiceW, 30.0f };
                    const bool Selected = (FormatPreferredApp[R.Idx] == App);
                    const bool CHov     = CRect.Contains({ Pointer.X, Pointer.Y });
                    Surface.FillRectangle(CRect, Selected ? P.PillOpen : (CHov ? P.NestedBg : P.TileBg), 10.0f);
                    Surface.StrokeRectangle(CRect, Selected ? ColorRgba{ 240u, 240u, 240u, 175u } : P.CardEdge, 10.0f, 1.0f);

                    const Rectangle2D KeyBox { CRect.X + 7.0f, CRect.Y + 6.0f, 18.0f, 18.0f };
                    Surface.FillRectangle(KeyBox, Selected ? ColorRgba{ 255u, 59u, 48u, 255u } : P.NumberBg, 5.0f);
                    Surface.TextCentered(KeyBox, 9.0f, Selected ? ColorRgba{ 255u, 255u, 255u, 255u } : P.Muted, App == 0u ? "A" : "B");
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, Selected ? FontWeightClass::Medium : FontWeightClass::Regular,
                        { CRect.X + 31.0f, CRect.Y + 8.5f }, 10.2f, Selected ? P.Ink : P.Muted, App == 0u ? "Frontier" : "SolidArc");

                    if (CHov && Pointer.Pressed)
                    {
                        FormatPreferredApp[R.Idx] = App;
                    }
                }
                RowY += 66.0f;
            }
        }
        Surface.PopClip();
    }
}

void ProjectBrowser::RenderReaderMode(
    PixelSpace&           Surface,
    Rectangle2D           LogicalBounds,
    const ControlPointer& Pointer,
    double                DeltaSeconds)
{
    (void)DeltaSeconds;
    auto& Entry = Collection[static_cast<std::size_t>(ActiveEntryIndex)];
    const BrowserSwatchScheme P = QueryBrowserPalette(ActiveTheme);
    Surface.FillRectangle(LogicalBounds, P.MainBg, 0.0f);

    constexpr float HeaderH = 64.0f;
    const float     LeftW   = LeftRailCollapsed ? 44.0f : 204.0f;
    const float     RightW  = RightPaneCollapsed ? 44.0f : 302.0f;
    const float     MainX   = LeftW;
    const float     MainW   = std::max(280.0f, LogicalBounds.Width - LeftW - RightW);
    const float     RightX  = MainX + MainW;

    const std::size_t FmtIdx = (Entry.Category == BrowserEntryCategory::Cad) ? 1u
                             : ((Entry.Category == BrowserEntryCategory::Geometry) ? 2u : 0u);
    uint8_t& PreferredApp = FormatPreferredApp[FmtIdx];

    // 1. Left Sequence Rail (Levels / Views) — ProjectZeroLook.css
    Surface.FillRectangle({ 0.0f, 0.0f, LeftW, LogicalBounds.Height }, P.PanelBg, 0.0f);
    Surface.StrokeLine({ LeftW, 0.0f }, { LeftW, LogicalBounds.Height }, P.Line, 1.0f);
    Surface.StrokeLine({ 0.0f, HeaderH }, { LeftW, HeaderH }, P.Line, 1.0f);

    if (LeftRailCollapsed)
    {
        ButtonDescriptor ExpandBtn {};
        ExpandBtn.Label = ">";
        ExpandBtn.Tone  = ButtonTone::Ghost;
        if (CapsuleButton::Construct(Surface, { 8.0f, 18.0f, 28.0f, 28.0f }, ExpandBtn, Pointer).Pressed)
        {
            LeftRailCollapsed = false;
        }
    }
    else
    {
        const char* RailHeading = (Entry.Category == BrowserEntryCategory::Geometry) ? "Views" : "Levels";
        const Rectangle2D LevelsPill { 14.0f, 17.0f, 78.0f, 30.0f };
        Surface.FillRectangle(LevelsPill, P.NestedBg, 11.0f);
        Surface.StrokeRectangle(LevelsPill, P.Line, 11.0f, 1.0f);
        Surface.FillCircle({ LevelsPill.X + 13.0f, LevelsPill.Center().Y }, 3.0f, P.PzSelect);
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { LevelsPill.X + 23.0f, LevelsPill.Y + 8.5f }, 11.2f, P.Ink, RailHeading);

        char SeqCount[16]{};
        std::snprintf(SeqCount, sizeof(SeqCount), "%zu", Entry.ViewTitles.size());
        Surface.Text({ LevelsPill.Right() + 8.0f, 25.0f }, 10.5f, P.Faint, SeqCount);

        const Rectangle2D CollapseRect { LeftW - 40.0f, 18.0f, 28.0f, 28.0f };
        const bool CollapseHov = CollapseRect.Contains({ Pointer.X, Pointer.Y });
        Surface.FillRectangle(CollapseRect, CollapseHov ? P.NestedBg : P.TileBg, 14.0f);
        Surface.StrokeRectangle(CollapseRect, P.Line, 14.0f, 1.0f);
        Surface.TextCentered(CollapseRect, 11.5f, CollapseHov ? P.Ink : P.Muted, "<");
        if (CollapseHov && Pointer.Pressed)
        {
            LeftRailCollapsed = true;
        }

        float SeqY = HeaderH + 16.0f;
        const float CardW  = LeftW - 24.0f;
        const float ThumbW = CardW - 12.0f;
        const float ThumbH = std::round(ThumbW / 1.52f);
        for (std::size_t VIdx = 0u; VIdx < Entry.ViewTitles.size(); ++VIdx)
        {
            const Rectangle2D PageCard { 12.0f, SeqY, CardW, ThumbH + 34.0f };
            const Rectangle2D ThumbRect { PageCard.X + 6.0f, PageCard.Y + 6.0f, ThumbW, ThumbH };
            const bool Current = (ActiveViewIndex == VIdx);
            const bool Hovered = PageCard.Contains({ Pointer.X, Pointer.Y });

            Surface.FillRectangle(PageCard, Current ? P.CardFace : P.TileBg, 14.0f);
            Surface.StrokeRectangle(PageCard, Current ? P.PzSelect : (Hovered ? P.CardEdge : P.Line), 14.0f, Current ? 1.8f : 1.0f);

            Surface.FillRectangle(ThumbRect, P.TileBg, 9.0f);
            ImTextureData* SeqTex = (VIdx < ReaderViewThumbs.size() && ReaderViewThumbs[VIdx] != nullptr)
                                        ? ReaderViewThumbs[VIdx].get()
                                        : Entry.ThumbnailTex.get();
            if (SeqTex != nullptr)
            {
                Surface.FillTexturedRectangle(ThumbRect, SeqTex, { 0.0f, 0.0f }, { 1.0f, 1.0f }, 9.0f);
            }
            char PageCap[96]{};
            std::snprintf(PageCap, sizeof(PageCap), "%zu   %s", VIdx + 1u, Entry.ViewTitles[VIdx].c_str());
            WorkspaceAppearance::ConstructTruncatedText(
                Surface, Current ? FontWeightClass::Medium : FontWeightClass::Regular,
                { PageCard.X + 10.0f, ThumbRect.Bottom() + 8.0f }, CardW - 18.0f, 10.0f, Current ? P.Ink : P.Muted, PageCap);

            if (Hovered && Pointer.Pressed)
            {
                ActiveViewIndex = static_cast<uint32_t>(VIdx);
                RefreshReaderPreviewTexture();
            }
            SeqY += PageCard.Height + 10.0f;
        }
    }

    // 2. Center Reader Header + ProjectZeroLook.css Launch Controls
    Surface.FillRectangle({ MainX, 0.0f, MainW, HeaderH }, P.PanelBg, 0.0f);
    Surface.StrokeLine({ MainX, HeaderH }, { MainX + MainW, HeaderH }, P.Line, 1.0f);

    if (ConstructPzPillButton(Surface, { MainX + 16.0f, 17.0f, 36.0f, 30.0f }, "<-", false, P, Pointer))
    {
        ReturnToLibrary();
        return;
    }

    const std::string FullName = Entry.Title + Entry.Suffix;
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { MainX + 62.0f, 16.0f }, 12.5f, P.Ink, FullName.c_str());

    // Revision dropdown right under the filename (matching 02-reader-view.png)
    const Rectangle2D RevBtnRect { MainX + 62.0f, 33.0f, 132.0f, 18.0f };
    if (!Entry.RevisionTitles.empty())
    {
        char RevCaption[56]{};
        const std::size_t RevNumber = Entry.RevisionTitles.size() - std::min<std::size_t>(ActiveRevisionIndex, Entry.RevisionTitles.size() - 1u);
        std::snprintf(RevCaption, sizeof(RevCaption), "Version %zu%s", RevNumber, ActiveRevisionIndex == 0u ? " \xC2\xB7 Current" : "");
        const bool RevHov = RevBtnRect.Contains({ Pointer.X, Pointer.Y });
        Surface.Text({ RevBtnRect.X, RevBtnRect.Y + 2.0f }, 9.8f, RevHov ? P.Ink : P.Muted, RevCaption);
        const float RevTextW = Surface.MeasureTextWidth(9.8f, RevCaption);
        DrawChevronDownGlyph(Surface, { RevBtnRect.X + RevTextW + 9.0f, RevBtnRect.Y + 8.5f }, 2.9f, RevHov ? P.Ink : P.Muted);
        if (RevHov && Pointer.Pressed)
        {
            RevisionDropdownOpen = !RevisionDropdownOpen;
        }
    }

    // Right side of reader header: [ ☆ ] + [ Frontier | SolidArc ] + [ Open in <App> ]
    float ActionRightX = MainX + MainW - 18.0f;
    const char* PrimaryOpenLabel = (PreferredApp == 1u) ? "Open in SolidArc" : "Open in Frontier";
    const Rectangle2D PrimaryLaunchRect { ActionRightX - 142.0f, 16.0f, 142.0f, 32.0f };
    if (ConstructPzPillButton(Surface, PrimaryLaunchRect, PrimaryOpenLabel, true, P, Pointer, PreferredApp == 1u ? 1 : 0) && LaunchCallback)
    {
        BrowserWorkspaceLaunchDirective Directive {};
        Directive.TargetWorkspace   = (PreferredApp == 1u) ? Workspaces::HostWorkspaceTarget::SketcherWorkspace
                                                           : Workspaces::HostWorkspaceTarget::FrontierWorld;
        Directive.ProjectTitle      = Entry.Title;
        Directive.SelectedFilePath  = Entry.FilePath;
        Directive.SceneVariantIndex = ActiveViewIndex;
        LaunchCallback(Directive);
        return;
    }
    ActionRightX = PrimaryLaunchRect.X - 10.0f;

    // Compact [ Frontier | SolidArc ] app switcher pill
    const Rectangle2D AppSwitchRect { ActionRightX - 154.0f, 16.0f, 154.0f, 32.0f };
    if (AppSwitchRect.X > MainX + 230.0f)
    {
        Surface.FillRectangle(AppSwitchRect, P.InputBg, 16.0f);
        Surface.StrokeRectangle(AppSwitchRect, P.Line, 16.0f, 1.0f);
        for (uint8_t App = 0u; App < 2u; ++App)
        {
            const Rectangle2D Opt { AppSwitchRect.X + 3.0f + static_cast<float>(App) * 74.0f, AppSwitchRect.Y + 3.0f, 74.0f, 26.0f };
            const bool Sel = (PreferredApp == App);
            const bool Hov = Opt.Contains({ Pointer.X, Pointer.Y });
            if (Sel)
            {
                Surface.FillRectangle(Opt, P.PillOpen, 13.0f);
            }
            Surface.TextCentered(Opt, 10.0f, Sel ? P.Ink : (Hov ? P.Ink : P.Muted), App == 0u ? "Frontier" : "SolidArc");
            if (Hov && Pointer.Pressed)
            {
                PreferredApp = App;
            }
        }
        ActionRightX = AppSwitchRect.X - 8.0f;
    }

    // Header Star button
    const Rectangle2D HeaderStarRect { ActionRightX - 32.0f, 16.0f, 32.0f, 32.0f };
    if (HeaderStarRect.X > MainX + 200.0f)
    {
        const bool SHov = HeaderStarRect.Contains({ Pointer.X, Pointer.Y });
        Surface.FillRectangle(HeaderStarRect, SHov ? P.CardEdge : P.NestedBg, 16.0f);
        Surface.StrokeRectangle(HeaderStarRect, P.Line, 16.0f, 1.0f);
        ConstructStarPolygon(
            Surface,
            { HeaderStarRect.X + 4.0f, HeaderStarRect.Y + 4.0f, 24.0f, 24.0f },
            Entry.Starred,
            Entry.Starred ? P.PzSelect : P.Muted);
        if (SHov && Pointer.Pressed)
        {
            Entry.Starred = !Entry.Starred;
        }
    }

    // 3. Center Reader Preview Canvas & Zoom Toolbar (02-reader-view.png)
    const float PadX     = std::clamp(MainW * 0.04f, 20.0f, 40.0f);
    const float PreviewX = MainX + PadX;
    const float PreviewW = MainW - PadX * 2.0f;
    const float EyebrowY = HeaderH + 20.0f;

    const char* BadgeLabel = (Entry.Category == BrowserEntryCategory::Cad) ? "SOLIDARC CAD" : "REFERENCE GTX";
    const float BadgeW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::SemiBold, 8.5f, BadgeLabel) + 18.0f;
    const Rectangle2D EyebrowPill { PreviewX, EyebrowY, BadgeW, 20.0f };
    Surface.FillRectangle(EyebrowPill, { P.PzSelect.Red, P.PzSelect.Green, P.PzSelect.Blue, 28u }, 10.0f);
    Surface.StrokeRectangle(EyebrowPill, { P.PzSelect.Red, P.PzSelect.Green, P.PzSelect.Blue, 110u }, 10.0f, 1.0f);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { EyebrowPill.X + 9.0f, EyebrowPill.Y + 5.0f }, 8.5f, P.PzSelect, BadgeLabel);

    const char* ViewName = (ActiveViewIndex < Entry.ViewTitles.size()) ? Entry.ViewTitles[ActiveViewIndex].c_str() : Entry.Title.c_str();
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { PreviewX, EyebrowY + 26.0f }, 21.0f, P.Ink, ViewName);

    char RightMetaBuf[64]{};
    std::snprintf(
        RightMetaBuf, sizeof(RightMetaBuf), "%s %u of %zu \xC2\xB7 Version %zu",
        (Entry.Category == BrowserEntryCategory::Geometry) ? "View" : "Level",
        ActiveViewIndex + 1u,
        std::max<std::size_t>(1u, Entry.ViewTitles.size()),
        Entry.RevisionTitles.empty() ? std::size_t{ 1u } : (Entry.RevisionTitles.size() - ActiveRevisionIndex));
    Surface.TextRightAligned({ PreviewX, EyebrowY + 32.0f, PreviewW, 18.0f }, 10.5f, P.Muted, RightMetaBuf);

    const float CanvasTopY = EyebrowY + 58.0f;
    const float MaxCanvasH = std::max(210.0f, LogicalBounds.Height - CanvasTopY - 110.0f);
    const float CanvasH    = std::min(MaxCanvasH, std::round(PreviewW / 1.54f));
    const Rectangle2D CanvasRect { PreviewX, CanvasTopY, PreviewW, CanvasH };

    Surface.FillRectangle(CanvasRect, P.CardFace, 20.0f);
    if (ReaderPreviewTex != nullptr)
    {
        const float ZoomFactor = std::clamp(ReaderZoomPercent / 100.0f, 0.5f, 2.0f);
        const float HalfSpan   = 0.5f / ZoomFactor;
        const Point2D UvMin { std::clamp(0.5f - HalfSpan, 0.0f, 0.45f), std::clamp(0.5f - HalfSpan, 0.0f, 0.45f) };
        const Point2D UvMax { std::clamp(0.5f + HalfSpan, 0.55f, 1.0f), std::clamp(0.5f + HalfSpan, 0.55f, 1.0f) };
        Surface.FillTexturedRectangle(CanvasRect, ReaderPreviewTex.get(), UvMin, UvMax, 20.0f);
    }
    Surface.StrokeRectangle(CanvasRect, P.CardEdge, 20.0f, 1.0f);

    // Floating dark pill render-controls overlay inside bottom of preview canvas
    {
        const float PillW = std::min(276.0f, CanvasRect.Width - 28.0f);
        const Rectangle2D RenderPill { CanvasRect.X + (CanvasRect.Width - PillW) * 0.5f, CanvasRect.Bottom() - 40.0f, PillW, 28.0f };
        Surface.FillRectangle(RenderPill, { 14u, 14u, 16u, 224u }, 14.0f);
        Surface.StrokeRectangle(RenderPill, { 255u, 255u, 255u, 28u }, 14.0f, 1.0f);
        Surface.FillCircle({ RenderPill.X + 14.0f, RenderPill.Center().Y }, 3.5f, P.PzOn);
        Surface.Text({ RenderPill.X + 24.0f, RenderPill.Y + 8.0f }, 9.8f, { 238u, 238u, 238u, 240u },
            (Entry.Category == BrowserEntryCategory::Cad) ? "SolidArc Embedded Preview" : "Tier 1 GTX Calibrated Preview");
    }

    const float CaptionY = CanvasRect.Bottom() + 10.0f;
    WorkspaceAppearance::ConstructTruncatedText(Surface, FontWeightClass::Regular, { PreviewX, CaptionY }, PreviewW, 9.8f, P.Faint, Entry.Description.c_str());

    // Viewer navigation & zoom pill bar (<- | 1 / 3 | -> | - | 100% | + | Fit page)
    const float BarW = 326.0f;
    const Rectangle2D BarRect { MainX + (MainW - BarW) * 0.5f, CaptionY + 22.0f, BarW, 34.0f };
    Surface.FillRectangle(BarRect, P.CardFace, 17.0f);
    Surface.StrokeRectangle(BarRect, P.CardEdge, 17.0f, 1.0f);

    ButtonDescriptor PrevBtn { "<-", ButtonTone::Ghost, 10.5f, 6.0f };
    if (CapsuleButton::Construct(Surface, { BarRect.X + 6.0f, BarRect.Y + 4.0f, 30.0f, 26.0f }, PrevBtn, Pointer).Pressed && !Entry.ViewTitles.empty())
    {
        ActiveViewIndex = (ActiveViewIndex == 0u) ? static_cast<uint32_t>(Entry.ViewTitles.size() - 1u) : (ActiveViewIndex - 1u);
        RefreshReaderPreviewTexture();
    }
    char StepBuf[24]{};
    std::snprintf(StepBuf, sizeof(StepBuf), "%u / %zu", ActiveViewIndex + 1u, std::max<std::size_t>(1u, Entry.ViewTitles.size()));
    Surface.TextCentered({ BarRect.X + 38.0f, BarRect.Y, 46.0f, BarRect.Height }, 10.0f, P.Ink, StepBuf);

    ButtonDescriptor NextBtn { "->", ButtonTone::Ghost, 10.5f, 6.0f };
    if (CapsuleButton::Construct(Surface, { BarRect.X + 86.0f, BarRect.Y + 4.0f, 30.0f, 26.0f }, NextBtn, Pointer).Pressed && !Entry.ViewTitles.empty())
    {
        ActiveViewIndex = (ActiveViewIndex + 1u) % static_cast<uint32_t>(Entry.ViewTitles.size());
        RefreshReaderPreviewTexture();
    }

    Surface.StrokeLine({ BarRect.X + 122.0f, BarRect.Y + 8.0f }, { BarRect.X + 122.0f, BarRect.Y + 26.0f }, P.Line, 1.0f);

    ButtonDescriptor ZoomOutBtn { "-", ButtonTone::Ghost, 12.0f, 6.0f };
    if (CapsuleButton::Construct(Surface, { BarRect.X + 128.0f, BarRect.Y + 4.0f, 28.0f, 26.0f }, ZoomOutBtn, Pointer).Pressed)
    {
        ReaderZoomPercent = std::max(50.0f, ReaderZoomPercent - 25.0f);
    }
    char ZoomBuf[16]{};
    std::snprintf(ZoomBuf, sizeof(ZoomBuf), "%.0f%%", ReaderZoomPercent);
    Surface.TextCentered({ BarRect.X + 158.0f, BarRect.Y, 48.0f, BarRect.Height }, 10.0f, P.Ink, ZoomBuf);

    ButtonDescriptor ZoomInBtn { "+", ButtonTone::Ghost, 12.0f, 6.0f };
    if (CapsuleButton::Construct(Surface, { BarRect.X + 208.0f, BarRect.Y + 4.0f, 28.0f, 26.0f }, ZoomInBtn, Pointer).Pressed)
    {
        ReaderZoomPercent = std::min(200.0f, ReaderZoomPercent + 25.0f);
    }

    Surface.StrokeLine({ BarRect.X + 242.0f, BarRect.Y + 8.0f }, { BarRect.X + 242.0f, BarRect.Y + 26.0f }, P.Line, 1.0f);
    ButtonDescriptor FitBtn { "Fit page", ButtonTone::Ghost, 9.8f, 8.0f };
    if (CapsuleButton::Construct(Surface, { BarRect.X + 248.0f, BarRect.Y + 4.0f, 72.0f, 26.0f }, FitBtn, Pointer).Pressed)
    {
        ReaderZoomPercent = 100.0f;
    }

    // 4. Right Project Zero Inspector (① Details | ② Comments | ③ History) — 02-reader-view.png
    Surface.FillRectangle({ RightX, 0.0f, RightW, LogicalBounds.Height }, P.PanelBg, 0.0f);
    Surface.StrokeLine({ RightX, 0.0f }, { RightX, LogicalBounds.Height }, P.Line, 1.0f);
    Surface.StrokeLine({ RightX, HeaderH }, { RightX + RightW, HeaderH }, P.Line, 1.0f);

    if (RightPaneCollapsed)
    {
        ButtonDescriptor ExpandRight {};
        ExpandRight.Label = "<";
        ExpandRight.Tone  = ButtonTone::Ghost;
        if (CapsuleButton::Construct(Surface, { RightX + 8.0f, 18.0f, 28.0f, 28.0f }, ExpandRight, Pointer).Pressed)
        {
            RightPaneCollapsed = false;
        }
    }
    else
    {
        BrowserInspectorTab NextTab = ActiveInspectorTab;
        if (ConstructNumberedInspectorTabs(Surface, { RightX + 12.0f, 16.0f, RightW - 54.0f, 32.0f }, ActiveInspectorTab, P, Pointer, NextTab))
        {
            ActiveInspectorTab = NextTab;
        }

        const Rectangle2D CollapseRRect { RightX + RightW - 36.0f, 18.0f, 28.0f, 28.0f };
        const bool CollapseRHov = CollapseRRect.Contains({ Pointer.X, Pointer.Y });
        Surface.FillRectangle(CollapseRRect, CollapseRHov ? P.NestedBg : P.TileBg, 14.0f);
        Surface.StrokeRectangle(CollapseRRect, P.Line, 14.0f, 1.0f);
        Surface.TextCentered(CollapseRRect, 11.5f, CollapseRHov ? P.Ink : P.Muted, ">");
        if (CollapseRHov && Pointer.Pressed)
        {
            RightPaneCollapsed = true;
        }

        Surface.PushClip({ RightX, HeaderH, RightW, LogicalBounds.Height - HeaderH });
        const float InspX = RightX + 16.0f;
        const float InspW = RightW - 32.0f;
        float       InspY = HeaderH + 16.0f;

        if (ActiveInspectorTab == BrowserInspectorTab::Details)
        {
            // Breadcrumb + Hero Heading
            Surface.Text({ InspX, InspY }, 10.0f, P.Faint, "Inspector  /");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { InspX + 62.0f, InspY }, 10.0f, P.Ink, QueryCategoryCaption(Entry.Category));
            InspY += 20.0f;

            WorkspaceAppearance::ConstructTruncatedText(Surface, FontWeightClass::SemiBold, { InspX, InspY }, InspW, 20.0f, P.Ink, Entry.Title.c_str());
            InspY += 25.0f;
            const std::string SubLine = Entry.Suffix + " \xC2\xB7 " + Entry.LastOpenedText;
            Surface.Text({ InspX, InspY }, 10.0f, P.Muted, SubLine.c_str());
            InspY += 22.0f;

            // .pz-card 1: Page preview card
            if (Entry.ThumbnailTex != nullptr)
            {
                const float ImgH = std::round((InspW - 16.0f) / 1.88f);
                const Rectangle2D PagePreviewCard { InspX, InspY, InspW, ImgH + 34.0f };
                Surface.FillRectangle(PagePreviewCard, P.CardFace, 20.0f);
                Surface.StrokeRectangle(PagePreviewCard, P.CardEdge, 20.0f, 1.0f);

                const Rectangle2D HeroRect { InspX + 8.0f, InspY + 8.0f, InspW - 16.0f, ImgH };
                Surface.FillTexturedRectangle(HeroRect, Entry.ThumbnailTex.get(), { 0.0f, 0.0f }, { 1.0f, 1.0f }, 13.0f);
                Surface.StrokeRectangle(HeroRect, P.Line, 13.0f, 1.0f);

                char PageCap[48]{};
                std::snprintf(PageCap, sizeof(PageCap), "Page %u of %zu", ActiveViewIndex + 1u, std::max<std::size_t>(1u, Entry.ViewTitles.size()));
                Surface.Text({ InspX + 14.0f, HeroRect.Bottom() + 7.0f }, 9.5f, P.Muted, PageCap);
                InspY += PagePreviewCard.Height + 12.0f;
            }

            // .pz-card 2: Open with (hero + A/B choice + primary white Open in <App> -> pill)
            {
                const Rectangle2D OwCard { InspX, InspY, InspW, 186.0f };
                Surface.FillRectangle(OwCard, P.CardFace, 20.0f);
                Surface.StrokeRectangle(OwCard, P.CardEdge, 20.0f, 1.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { OwCard.X + 14.0f, OwCard.Y + 12.0f }, 11.2f, P.Ink, "Open with");

                const Rectangle2D HeroBox { OwCard.X + 10.0f, OwCard.Y + 34.0f, OwCard.Width - 20.0f, 56.0f };
                Surface.FillRectangle(HeroBox, P.TileBg, 14.0f);
                Surface.StrokeRectangle(HeroBox, P.Line, 14.0f, 1.0f);

                const bool UseSolidArc = (PreferredApp == 1u);
                const Rectangle2D IconSeat { HeroBox.X + 9.0f, HeroBox.Y + 9.0f, 38.0f, 38.0f };
                Surface.FillRectangle(IconSeat, UseSolidArc ? ColorRgba{ 132u, 190u, 252u, 255u } : ColorRgba{ 246u, 186u, 108u, 255u }, 11.0f);
                if (UseSolidArc) DrawSolidArcAppGlyph(Surface, IconSeat.Center(), 9.0f, { 22u, 36u, 54u, 255u });
                else             DrawFrontierAppGlyph(Surface, IconSeat.Center(), 9.0f, { 44u, 28u, 10u, 255u });

                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::SemiBold, { HeroBox.X + 56.0f, HeroBox.Y + 11.0f }, 12.0f, P.Ink, UseSolidArc ? "SolidArc" : "Frontier");
                WorkspaceAppearance::ConstructTruncatedText(
                    Surface, FontWeightClass::Regular, { HeroBox.X + 56.0f, HeroBox.Y + 29.0f }, HeroBox.Width - 64.0f, 9.5f, P.Muted,
                    UseSolidArc ? "CAD modelling \xC2\xB7 Parts & sketches" : "Game editor \xC2\xB7 Scenes, levels & play");

                const float ChoiceY = HeroBox.Bottom() + 8.0f;
                const float ChoiceW = (OwCard.Width - 20.0f - 8.0f) * 0.5f;
                for (uint8_t App = 0u; App < 2u; ++App)
                {
                    const Rectangle2D CRect { OwCard.X + 10.0f + static_cast<float>(App) * (ChoiceW + 8.0f), ChoiceY, ChoiceW, 30.0f };
                    const bool Selected = (PreferredApp == App);
                    const bool CHov     = CRect.Contains({ Pointer.X, Pointer.Y });
                    Surface.FillRectangle(CRect, Selected ? P.PillOpen : (CHov ? P.NestedBg : P.TileBg), 10.0f);
                    Surface.StrokeRectangle(CRect, Selected ? ColorRgba{ 240u, 240u, 240u, 175u } : P.CardEdge, 10.0f, 1.0f);

                    const Rectangle2D KeyBox { CRect.X + 7.0f, CRect.Y + 6.0f, 18.0f, 18.0f };
                    Surface.FillRectangle(KeyBox, Selected ? ColorRgba{ 255u, 59u, 48u, 255u } : P.NumberBg, 5.0f);
                    Surface.TextCentered(KeyBox, 9.0f, Selected ? ColorRgba{ 255u, 255u, 255u, 255u } : P.Muted, App == 0u ? "A" : "B");
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, Selected ? FontWeightClass::Medium : FontWeightClass::Regular,
                        { CRect.X + 31.0f, CRect.Y + 8.5f }, 10.2f, Selected ? P.Ink : P.Muted, App == 0u ? "Frontier" : "SolidArc");
                    if (CHov && Pointer.Pressed)
                    {
                        PreferredApp = App;
                    }
                }

                const Rectangle2D LaunchBtnRect { OwCard.X + 10.0f, ChoiceY + 38.0f, OwCard.Width - 20.0f, 34.0f };
                const char* LaunchCta = UseSolidArc ? "Open in SolidArc   ->" : "Open in Frontier   ->";
                if (ConstructPzPillButton(Surface, LaunchBtnRect, LaunchCta, true, P, Pointer, UseSolidArc ? 1 : 0) && LaunchCallback)
                {
                    BrowserWorkspaceLaunchDirective Directive {};
                    Directive.TargetWorkspace   = UseSolidArc ? Workspaces::HostWorkspaceTarget::SketcherWorkspace
                                                              : Workspaces::HostWorkspaceTarget::FrontierWorld;
                    Directive.ProjectTitle      = Entry.Title;
                    Directive.SelectedFilePath  = Entry.FilePath;
                    Directive.SceneVariantIndex = ActiveViewIndex;
                    Surface.PopClip();
                    LaunchCallback(Directive);
                    return;
                }
                InspY += OwCard.Height + 12.0f;
            }

            // .pz-card 3: Details card (Format, Category, Last opened, Source path)
            {
                const Rectangle2D DetCard { InspX, InspY, InspW, 168.0f };
                Surface.FillRectangle(DetCard, P.CardFace, 20.0f);
                Surface.StrokeRectangle(DetCard, P.CardEdge, 20.0f, 1.0f);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { DetCard.X + 14.0f, DetCard.Y + 12.0f }, 11.2f, P.Ink, "Details");

                float DY = DetCard.Y + 36.0f;
                auto ConstructDetailPair = [&](const char* Key, const char* Val)
                {
                    Surface.Text({ DetCard.X + 14.0f, DY }, 9.8f, P.Muted, Key);
                    Surface.TextRightAligned({ DetCard.X + 14.0f, DY, DetCard.Width - 28.0f, 15.0f }, 9.8f, P.Ink, Val);
                    DY += 22.0f;
                };
                ConstructDetailPair("Format", Entry.Suffix.c_str());
                ConstructDetailPair("Category", QueryCategoryCaption(Entry.Category));
                ConstructDetailPair("Last opened", Entry.LastOpenedText.c_str());

                const Rectangle2D PathBox { DetCard.X + 12.0f, DY + 6.0f, DetCard.Width - 24.0f, 34.0f };
                Surface.FillRectangle(PathBox, P.TileBg, 10.0f);
                Surface.StrokeRectangle(PathBox, P.Line, 10.0f, 1.0f);
                const std::string PathStr = Entry.FilePath.generic_string();
                WorkspaceAppearance::ConstructTruncatedText(
                    Surface, FontWeightClass::Regular, { PathBox.X + 10.0f, PathBox.Y + 11.0f }, PathBox.Width - 20.0f, 9.0f, P.Muted, PathStr.c_str());
            }
        }
        else if (ActiveInspectorTab == BrowserInspectorTab::Comments)
        {
            for (const auto& Note : Entry.Notes)
            {
                const Rectangle2D NoteCard { InspX, InspY, InspW, 54.0f };
                Surface.FillRectangle(NoteCard, P.CardFace, 14.0f);
                Surface.StrokeRectangle(NoteCard, P.CardEdge, 14.0f, 1.0f);
                const Rectangle2D Avatar { NoteCard.X + 10.0f, NoteCard.Y + 10.0f, 24.0f, 24.0f };
                Surface.FillRectangle(Avatar, P.NestedBg, 12.0f);
                Surface.TextCentered(Avatar, 9.5f, P.Ink, Note.Initial.c_str());
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { NoteCard.X + 42.0f, NoteCard.Y + 10.0f }, 10.0f, P.Ink, Note.AuthorName.c_str());
                Surface.TextRightAligned({ NoteCard.X, NoteCard.Y + 11.0f, NoteCard.Width - 12.0f, 14.0f }, 8.5f, P.Faint, Note.Timestamp.c_str());
                WorkspaceAppearance::ConstructTruncatedText(Surface, FontWeightClass::Regular, { NoteCard.X + 42.0f, NoteCard.Y + 28.0f }, NoteCard.Width - 54.0f, 9.5f, P.Muted, Note.BodyText.c_str());
                InspY += 62.0f;
            }

            const float FormY = LogicalBounds.Height - 104.0f;
            Surface.StrokeLine({ RightX, FormY - 12.0f }, { RightX + RightW, FormY - 12.0f }, P.Line, 1.0f);
            Surface.Text({ InspX, FormY }, 9.5f, P.Muted, "Add a review note");
            (void)TextInputField::Construct(Surface, { InspX, FormY + 18.0f, InspW - 68.0f, 30.0f }, CommentInput, Pointer, 10.5f);
            if ((ConstructPzPillButton(Surface, { InspX + InspW - 62.0f, FormY + 18.0f, 62.0f, 30.0f }, "Send", true, P, Pointer) ||
                 CommentInput.Finalized) &&
                CommentInput.Length > 0u)
            {
                Entry.Notes.push_back({ "You", "Y", CommentInput.Text, "Just now" });
                CommentInput.Begin("");
            }
        }
        else
        {
            for (std::size_t RIdx = 0u; RIdx < Entry.RevisionTitles.size(); ++RIdx)
            {
                const Rectangle2D RevRow { InspX, InspY, InspW, 54.0f };
                const bool SelectedRev = (ActiveRevisionIndex == RIdx);
                const bool HoveredRev  = RevRow.Contains({ Pointer.X, Pointer.Y });
                Surface.FillRectangle(RevRow, SelectedRev ? P.CardFace : P.TileBg, 14.0f);
                Surface.StrokeRectangle(RevRow, SelectedRev ? P.PzSelect : (HoveredRev ? P.CardEdge : P.Line), 14.0f, 1.0f);
                char VerTitle[48]{};
                std::snprintf(
                    VerTitle,
                    sizeof(VerTitle),
                    "Version %zu%s",
                    Entry.RevisionTitles.size() - RIdx,
                    RIdx == 0u ? " \xC2\xB7 CURRENT" : "");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { RevRow.X + 12.0f, RevRow.Y + 10.0f }, 10.5f, P.Ink, VerTitle);
                Surface.Text({ RevRow.X + 12.0f, RevRow.Y + 28.0f }, 9.5f, P.Muted, Entry.RevisionTitles[RIdx].c_str());
                if (HoveredRev && Pointer.Pressed)
                {
                    ActiveRevisionIndex = static_cast<uint32_t>(RIdx);
                    RefreshReaderPreviewTexture();
                }
                InspY += 62.0f;
            }
        }
        Surface.PopClip();
    }

    if (RevisionDropdownOpen && !Entry.RevisionTitles.empty())
    {
        std::vector<const char*> RevPtrs {};
        RevPtrs.reserve(Entry.RevisionTitles.size());
        for (const auto& R : Entry.RevisionTitles)
        {
            RevPtrs.push_back(R.c_str());
        }
        uint32_t ChosenRev = ActiveRevisionIndex;
        if (DropdownSelector::ConstructOptionSheet(
                Surface,
                RevBtnRect,
                RevPtrs.data(),
                static_cast<uint32_t>(RevPtrs.size()),
                ActiveRevisionIndex,
                Pointer,
                ChosenRev).Pressed)
        {
            ActiveRevisionIndex  = ChosenRev;
            RevisionDropdownOpen = false;
            RefreshReaderPreviewTexture();
        }
        else if (Pointer.Pressed && !RevBtnRect.Contains({ Pointer.X, Pointer.Y }))
        {
            RevisionDropdownOpen = false;
        }
    }
}

void ProjectBrowser::RenderNewProjectModal(
    PixelSpace&           Surface,
    Rectangle2D           LogicalBounds,
    const ControlPointer& Pointer)
{
    const BrowserSwatchScheme P = QueryBrowserPalette(ActiveTheme);
    Surface.FillRectangle(LogicalBounds, { 0u, 0u, 0u, 175u }, 0.0f);

    const float ModalW = std::min(540.0f, LogicalBounds.Width - 40.0f);
    const float ModalH = 384.0f;
    const Rectangle2D Modal {
        (LogicalBounds.Width - ModalW) * 0.5f,
        (LogicalBounds.Height - ModalH) * 0.5f,
        ModalW,
        ModalH,
    };

    Surface.FillRectangle(Modal, P.CardFace, 22.0f);
    Surface.StrokeRectangle(Modal, P.CardEdge, 22.0f, 1.0f);

    const float X = Modal.X + 28.0f;
    const float W = Modal.Width - 56.0f;
    float       Y = Modal.Y + 24.0f;

    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { X, Y }, 9.0f, P.PzSelect, "NEW C++20 FRONTIER PROJECT");
    Y += 18.0f;
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { X, Y }, 20.0f, P.Ink, "Create Project");
    Y += 34.0f;

    Surface.Text({ X, Y }, 10.0f, P.Muted, "Project Name (generates namespace & 3 CMake targets)");
    Y += 18.0f;
    (void)TextInputField::Construct(Surface, { X, Y, W, 32.0f }, DraftProjectNameInput, Pointer, 12.0f);
    Y += 44.0f;

    Surface.Text({ X, Y }, 10.0f, P.Muted, "Destination Directory (no fixed folder required)");
    Y += 18.0f;
    (void)TextInputField::Construct(Surface, { X, Y, W - 92.0f, 32.0f }, DraftDestinationDirInput, Pointer, 11.5f);
    if (ConstructPzPillButton(Surface, { X + W - 84.0f, Y, 84.0f, 32.0f }, "Browse...", false, P, Pointer))
    {
        const auto Picked = InvokeNativeOsDialog(true);
        if (!Picked.empty())
        {
            DraftDestinationDirInput.Begin(Picked.generic_string().c_str());
        }
    }
    Y += 46.0f;

    // Projects always open in Frontier with a blank scene (single ground plane & clear sky)
    Surface.Text({ X, Y + 4.0f }, 11.0f, P.Ink, "Opens in Frontier \xC2\xB7 Blank Scene (Ground Plane & Clear Sky)");
    Y += 36.0f;

    const std::string Pascal = Configuration::ProjectGenerator::SanitizePascalIdentifier(DraftProjectNameInput.Text);
    const std::string TargetPreview =
        (std::filesystem::path(DraftDestinationDirInput.Text) / Pascal / (Pascal + ".projectspace")).generic_string();
    const Rectangle2D PreviewBox { X, Y, W, 44.0f };
    Surface.FillRectangle(PreviewBox, P.TileBg, 12.0f);
    Surface.StrokeRectangle(PreviewBox, P.Line, 12.0f, 1.0f);
    Surface.Text({ X + 10.0f, Y + 7.0f }, 9.0f, P.Faint, ("Targets: " + Pascal + " | " + Pascal + "Editor | " + Pascal + "Shipping  (SessionOutput/)").c_str());
    Surface.Text({ X + 10.0f, Y + 24.0f }, 9.5f, P.Muted, TargetPreview.c_str());
    Y += 60.0f;

    if (ConstructPzPillButton(Surface, { X, Y, 92.0f, 34.0f }, "Cancel", false, P, Pointer) ||
        Surface.QueryKeyPressed(InterfaceKey::Escape, false))
    {
        NewProjectModalOpen = false;
        return;
    }

    if (ConstructPzPillButton(Surface, { X + W - 292.0f, Y, 108.0f, 34.0f }, "Create Only", false, P, Pointer))
    {
        (void)TriggerCreateProjectFromDraft(false);
        return;
    }

    if (ConstructPzPillButton(Surface, { X + W - 176.0f, Y, 176.0f, 34.0f }, "Create & Open in Frontier", true, P, Pointer, 0))
    {
        (void)TriggerCreateProjectFromDraft(true);
        return;
    }
}

void ProjectBrowser::RenderDiskPathModal(
    PixelSpace&           Surface,
    Rectangle2D           LogicalBounds,
    const ControlPointer& Pointer)
{
    const BrowserSwatchScheme P = QueryBrowserPalette(ActiveTheme);
    Surface.FillRectangle(LogicalBounds, { 0u, 0u, 0u, 175u }, 0.0f);

    const float ModalW = std::min(500.0f, LogicalBounds.Width - 40.0f);
    const float ModalH = 224.0f;
    const Rectangle2D Modal {
        (LogicalBounds.Width - ModalW) * 0.5f,
        (LogicalBounds.Height - ModalH) * 0.5f,
        ModalW,
        ModalH,
    };

    Surface.FillRectangle(Modal, P.CardFace, 22.0f);
    Surface.StrokeRectangle(Modal, P.CardEdge, 22.0f, 1.0f);

    const float X = Modal.X + 28.0f;
    const float W = Modal.Width - 56.0f;
    float       Y = Modal.Y + 24.0f;

    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { X, Y }, 9.0f, P.PzSelect, "LOCAL FILESYSTEM");
    Y += 18.0f;
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::SemiBold, { X, Y }, 18.0f, P.Ink, "Open file or folder from disk");
    Y += 32.0f;
    Surface.Text({ X, Y }, 10.0f, P.Muted, "Enter path to a .projectspace, .solidarc, .sketch, .obj, .UVSpace, or folder:");
    Y += 18.0f;
    (void)TextInputField::Construct(Surface, { X, Y, W, 32.0f }, DiskPathInput, Pointer, 11.5f);
    Y += 50.0f;

    if (ConstructPzPillButton(Surface, { X, Y, 92.0f, 34.0f }, "Cancel", false, P, Pointer) ||
        Surface.QueryKeyPressed(InterfaceKey::Escape, false))
    {
        DiskPathModalOpen = false;
        return;
    }

    if (ConstructPzPillButton(Surface, { X + W - 122.0f, Y, 122.0f, 34.0f }, "Open Path", true, P, Pointer, 2) ||
        DiskPathInput.Finalized)
    {
        const std::filesystem::path Candidate(DiskPathInput.Text);
        if (RegisterDiskPathInCollection(Candidate, true))
        {
            DiskPathModalOpen = false;
        }
        else
        {
            StatusBannerMessage   = "No .projectspace or geometry files found at: " + Candidate.generic_string();
            StatusBannerRemaining = 4.5;
        }
    }
}

} // namespace Frontier::Editor::Explorer
