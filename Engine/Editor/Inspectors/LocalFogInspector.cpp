/*============================================================================================================================================
                                                          LOCALFOGINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Local Fog Inspector (FogOverviewStats + FogGraph + FogBeamChamber + complete FogShapePanel.jsx)

#include "Engine/Editor/Inspectors/LocalFogInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace Frontier
{

namespace
{

struct Point3F { float X, Y, Z; };

[[nodiscard]] uint8_t ClampByteLF(float V) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(V), 0l, 255l));
}

// Exact 8 FogShapes from FogShape.js:
// 0=Box, 1=Sphere, 2=Ellipsoid, 3=Diamond, 4=Cylinder, 5=Cone, 6=Prism, 7=Custom
[[nodiscard]] const char* ShapeChoiceLabel(uint32_t ChoiceIdx) noexcept
{
    static constexpr std::array<const char*, 8u> Labels = {{
        "Box / rectangular volume",
        "Sphere",
        "Ellipsoid",
        "Diamond / octahedron",
        "Cylinder",
        "Cone",
        "Regular polygon prism",
        "Custom polygon extrusion",
    }};
    return Labels[ChoiceIdx % 8u];
}

[[nodiscard]] const char* ShapeChoiceTag(uint32_t ChoiceIdx) noexcept
{
    static constexpr std::array<const char*, 8u> Tags = {{
        "BOX", "SPHERE", "ELLIPSOID", "DIAMOND", "CYLINDER", "CONE", "PRISM", "CUSTOM"
    }};
    return Tags[ChoiceIdx % 8u];
}

[[nodiscard]] GeometricRaster::AtmosphericVolumeShape MapChoiceToEngineShape(uint32_t ChoiceIdx) noexcept
{
    switch (ChoiceIdx % 8u)
    {
        case 0u: return GeometricRaster::AtmosphericVolumeShape::Box;
        case 1u: return GeometricRaster::AtmosphericVolumeShape::Sphere;
        case 2u: return GeometricRaster::AtmosphericVolumeShape::Ellipsoid;
        case 3u: return GeometricRaster::AtmosphericVolumeShape::Diamond;
        case 4u: return GeometricRaster::AtmosphericVolumeShape::Cylinder;
        case 5u: return GeometricRaster::AtmosphericVolumeShape::Cone;
        case 6u: return GeometricRaster::AtmosphericVolumeShape::Prism;
        default: return GeometricRaster::AtmosphericVolumeShape::Prism;
    }
}

void DrawGreekSigmaLF(PixelSpace& Surface, Point2D Origin, float FontSize, ColorRgba Ink) noexcept
{
    const float R  = FontSize * 0.26f;
    const float CX = Origin.X + R + 0.8f;
    const float CY = Origin.Y + FontSize * 0.64f;
    Surface.StrokeCircle({ CX, CY }, R, Ink, 1.15f);
    Surface.StrokeLine({ CX - R * 0.2f, CY - R }, { CX + R * 1.45f, CY - R }, Ink, 1.15f);
}

void DrawResetCircularArrow(PixelSpace& Surface, Point2D Center, float Radius, ColorRgba Ink) noexcept
{
    // Counter-clockwise 285-degree arc + arrowhead matching ↺
    constexpr int Segs = 14;
    const float StartA = -0.35f;
    const float EndA   = StartA + 4.95f;
    for (int I = 0; I < Segs; ++I)
    {
        const float A0 = StartA + (EndA - StartA) * (static_cast<float>(I) / static_cast<float>(Segs));
        const float A1 = StartA + (EndA - StartA) * (static_cast<float>(I + 1) / static_cast<float>(Segs));
        Surface.StrokeLine(
            { Center.X + std::cos(A0) * Radius, Center.Y + std::sin(A0) * Radius },
            { Center.X + std::cos(A1) * Radius, Center.Y + std::sin(A1) * Radius },
            Ink, 1.25f);
    }
    const Point2D Tip { Center.X + std::cos(StartA) * Radius, Center.Y + std::sin(StartA) * Radius };
    Surface.StrokeLine(Tip, { Tip.X - 2.6f, Tip.Y - 1.2f }, Ink, 1.25f);
    Surface.StrokeLine(Tip, { Tip.X + 0.6f, Tip.Y - 2.8f }, Ink, 1.25f);
}

[[nodiscard]] float ConstructLocalOverviewStats(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    const char* VisText, const char* CovText) noexcept
{
    const float Gap   = 10.0f;
    const float TileW = (InnerWidth - Gap) * 0.5f;
    const float TileH = 66.0f;

    const Rectangle2D LeftBox { LeftX, TopY, TileW, TileH };
    Surface.FillRectangle(LeftBox, ColorRgba{ 26u, 27u, 28u, 255u }, 16.0f);
    Surface.StrokeRectangle(LeftBox, ColorRgba{ 255u, 255u, 255u, 14u }, 16.0f, 1.0f);
    {
        const Point2D TC { LeftBox.X + 16.5f, LeftBox.Y + 18.0f };
        const std::array<Point2D, 4u> Tri = {{
            { TC.X, TC.Y - 4.8f }, { TC.X + 4.8f, TC.Y + 4.0f }, { TC.X - 4.8f, TC.Y + 4.0f }, { TC.X, TC.Y - 4.8f }
        }};
        Surface.StrokePolyline(Tri, ColorRgba{ 218u, 126u, 108u, 235u }, 1.1f, false);
    }
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LeftBox.X + 12.0f, LeftBox.Bottom() - 21.0f }, 10.2f, ColorRgba{ 138u, 142u, 146u, 255u }, "Visibility");
    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 19.5f, VisText);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { LeftBox.Right() - 12.0f - VW, LeftBox.Bottom() - 27.5f }, 19.5f, ColorRgba{ 242u, 244u, 242u, 255u }, VisText);

    const Rectangle2D RightBox { LeftBox.Right() + Gap, TopY, TileW, TileH };
    Surface.FillRectangle(RightBox, ColorRgba{ 26u, 27u, 28u, 255u }, 16.0f);
    Surface.StrokeRectangle(RightBox, ColorRgba{ 255u, 255u, 255u, 14u }, 16.0f, 1.0f);
    {
        const Point2D CC { RightBox.X + 16.5f, RightBox.Y + 18.0f };
        Surface.StrokeCircle(CC, 4.6f, ColorRgba{ 126u, 192u, 218u, 225u }, 1.1f);
        Surface.FillCircle(CC, 2.3f, ColorRgba{ 136u, 206u, 232u, 245u });
    }
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { RightBox.X + 12.0f, RightBox.Bottom() - 21.0f }, 10.2f, ColorRgba{ 138u, 142u, 146u, 255u }, "Coverage");
    const float CW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Light, 19.5f, CovText);
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { RightBox.Right() - 12.0f - CW, RightBox.Bottom() - 27.5f }, 19.5f, ColorRgba{ 242u, 244u, 242u, 255u }, CovText);

    float Y = LeftBox.Bottom() + 8.0f;
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { LeftX + 1.0f, Y }, 9.8f,
        ColorRgba{ 133u, 137u, 133u, 255u }, "Authored preview estimate \xC2\xB7 not native renderer telemetry.");
    return Y + 22.0f;
}

// Exact FogGeometry from FogShape.js across all 8 shapes (vertices, edges, faces, and min/max bounds)
void BuildVolumeGeometry(
    uint32_t ChoiceIdx,
    float HalfX, float HalfY, float HalfZ, uint32_t PrismSides,
    std::vector<Point3F>& OutVerts,
    std::vector<std::pair<std::size_t, std::size_t>>& OutEdges,
    std::vector<std::vector<std::size_t>>& OutFaces,
    Point3F& OutMin, Point3F& OutMax)
{
    OutVerts.clear();
    OutEdges.clear();
    OutFaces.clear();
    const float HX = std::max(0.05f, HalfX);
    const float HY = std::max(0.05f, HalfY);
    const float HZ = std::max(0.05f, HalfZ);
    const uint32_t Kind = ChoiceIdx % 8u;

    auto ExtrudePolygon = [&](const std::vector<Point2D>& Poly)
    {
        const std::size_t N = Poly.size();
        for (const auto& P : Poly) OutVerts.push_back({ P.X, P.Y, -HZ });
        for (const auto& P : Poly) OutVerts.push_back({ P.X, P.Y,  HZ });
        for (std::size_t I = 0u; I < N; ++I)
        {
            const std::size_t J = (I + 1u) % N;
            OutEdges.push_back({ I, J });
            OutEdges.push_back({ I + N, J + N });
            OutEdges.push_back({ I, I + N });
            OutFaces.push_back({ I, J, J + N, I + N });
        }
        std::vector<std::size_t> Bot(N), Top(N);
        for (std::size_t I = 0u; I < N; ++I) { Bot[I] = I; Top[I] = I + N; }
        OutFaces.push_back(std::move(Bot));
        OutFaces.push_back(std::move(Top));
    };

    if (Kind == 0u) // Box
    {
        ExtrudePolygon({ { -HX, -HY }, { HX, -HY }, { HX, HY }, { -HX, HY } });
    }
    else if (Kind == 7u) // Custom polygon extrusion
    {
        ExtrudePolygon({
            { -HX, -HY * 0.7f }, { HX * 0.3f, -HY }, { HX, -HY * 0.1f },
            { HX * 0.5f, HY },   { -HX * 0.8f, HY * 0.6f }
        });
    }
    else if (Kind == 4u || Kind == 6u) // Cylinder (48) or Prism (Sides)
    {
        const uint32_t N = (Kind == 6u) ? std::clamp(PrismSides, 3u, 16u) : 48u;
        std::vector<Point2D> Poly;
        Poly.reserve(N);
        for (uint32_t I = 0u; I < N; ++I)
        {
            const float A = (static_cast<float>(I) / static_cast<float>(N)) * Frontier::Constants::TauFloat;
            Poly.push_back({ HX * std::cos(A), HX * std::sin(A) });
        }
        ExtrudePolygon(Poly);
    }
    else if (Kind == 5u) // Cone
    {
        constexpr uint32_t N = 48u;
        for (uint32_t I = 0u; I < N; ++I)
        {
            const float A = (static_cast<float>(I) / static_cast<float>(N)) * Frontier::Constants::TauFloat;
            OutVerts.push_back({ HX * std::cos(A), HX * std::sin(A), -HZ });
        }
        OutVerts.push_back({ 0.0f, 0.0f, HZ });
        for (uint32_t I = 0u; I < N; ++I)
        {
            OutEdges.push_back({ I, (I + 1u) % N });
            if ((I % 6u) == 0u) OutEdges.push_back({ I, N });
            OutFaces.push_back({ I, (I + 1u) % N, N });
        }
    }
    else if (Kind == 3u) // Diamond / octahedron
    {
        OutVerts = {
            {  HX, 0.0f, 0.0f }, { 0.0f,  HY, 0.0f },
            { -HX, 0.0f, 0.0f }, { 0.0f, -HY, 0.0f },
            { 0.0f, 0.0f,  HZ }, { 0.0f, 0.0f, -HZ },
        };
        for (std::size_t I = 0u; I < 4u; ++I)
        {
            const std::size_t J = (I + 1u) % 4u;
            OutEdges.push_back({ I, J });
            OutEdges.push_back({ I, 4u });
            OutEdges.push_back({ I, 5u });
            OutFaces.push_back({ I, J, 4u });
            OutFaces.push_back({ I, J, 5u });
        }
    }
    else // Sphere (1) or Ellipsoid (2)
    {
        const float RX = HX;
        const float RY = (Kind == 1u) ? HX : HY;
        const float RZ = (Kind == 1u) ? HX : HZ;
        for (uint32_t Lat = 0u; Lat <= 12u; ++Lat)
        {
            const float A = (static_cast<float>(Lat) * Frontier::Constants::PiFloat) / 12.0f;
            for (uint32_t Lon = 0u; Lon < 24u; ++Lon)
            {
                const float B = (static_cast<float>(Lon) * Frontier::Constants::PiFloat) / 12.0f;
                OutVerts.push_back({
                    RX * std::sin(A) * std::cos(B),
                    RY * std::sin(A) * std::sin(B),
                    RZ * std::cos(A),
                });
                const std::size_t I = static_cast<std::size_t>(Lat) * 24u + Lon;
                const std::size_t J = static_cast<std::size_t>(Lat) * 24u + ((Lon + 1u) % 24u);
                OutEdges.push_back({ I, J });
                if (Lat < 12u && (Lon % 3u) == 0u) OutEdges.push_back({ I, I + 24u });
            }
        }
    }

    OutMin = {  1.0e9f,  1.0e9f,  1.0e9f };
    OutMax = { -1.0e9f, -1.0e9f, -1.0e9f };
    for (const auto& V : OutVerts)
    {
        OutMin.X = std::min(OutMin.X, V.X); OutMax.X = std::max(OutMax.X, V.X);
        OutMin.Y = std::min(OutMin.Y, V.Y); OutMax.Y = std::max(OutMax.Y, V.Y);
        OutMin.Z = std::min(OutMin.Z, V.Z); OutMax.Z = std::max(OutMax.Z, V.Z);
    }
}

void ConstructInteractiveDimensionBox(
    PixelSpace& Surface, float X, float Y, float W, uint32_t DragId,
    const char* Label, float& InOutValue, float MinVal, float MaxVal, float DragScale,
    uint32_t& ActiveDragId, const PaneInputReading& Input, bool& OutMutated) noexcept
{
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { X, Y }, 11.2f, InspectorMetrics::MutedInk, Label);
    const Rectangle2D Box { X, Y + 21.0f, W, 34.0f };
    InspectorPrimitives::RegisterInteractiveRect(Box);
    Surface.FillRectangle(Box, ColorRgba{ 20u, 22u, 23u, 255u }, 9.0f);
    Surface.StrokeRectangle(Box, ColorRgba{ 255u, 255u, 255u, 16u }, 9.0f, 1.0f);

    const Point2D Cur { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    if (Input.PrimaryPointer.Enabled && Input.PrimaryPointer.Pressed && Box.Contains(Cur) && ActiveDragId == 0u)
    {
        ActiveDragId = DragId;
    }
    if (ActiveDragId == DragId)
    {
        if (Input.PrimaryPointer.Down)
        {
            const float Frac = std::clamp((Cur.X - Box.X) / std::max(1.0f, Box.Width), 0.0f, 1.0f);
            const float Next = std::clamp(std::round(MinVal + Frac * DragScale), MinVal, MaxVal);
            if (std::fabs(Next - InOutValue) > 0.5f)
            {
                InOutValue = Next;
                OutMutated = true;
            }
        }
        else
        {
            ActiveDragId = 0u;
        }
    }

    char ValBuf[32]{};
    std::snprintf(ValBuf, sizeof(ValBuf), "%.0f", std::round(InOutValue));
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Box.X + 12.0f, Box.Y + 10.5f }, 12.2f, ColorRgba{ 230u, 232u, 234u, 255u }, ValBuf);
}

void ConstructCentreAxisBox(
    PixelSpace& Surface, Rectangle2D Box, uint32_t DragId,
    float& InOutAxisValue, uint32_t& ActiveDragId,
    const PaneInputReading& Input, bool& OutMutated) noexcept
{
    InspectorPrimitives::RegisterInteractiveRect(Box);
    Surface.FillRectangle(Box, ColorRgba{ 16u, 17u, 18u, 255u }, 8.0f);
    Surface.StrokeRectangle(Box, ColorRgba{ 255u, 255u, 255u, 16u }, 8.0f, 1.0f);

    const Point2D Cur { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    if (Input.PrimaryPointer.Enabled && Input.PrimaryPointer.Pressed && Box.Contains(Cur) && ActiveDragId == 0u)
    {
        ActiveDragId = DragId;
    }
    if (ActiveDragId == DragId)
    {
        if (Input.PrimaryPointer.Down)
        {
            const float Signed = ((Cur.X - Box.Center().X) / std::max(1.0f, Box.Width * 0.5f)) * 250.0f;
            const float Next   = std::clamp(std::round(Signed), -100000.0f, 100000.0f);
            if (std::fabs(Next - InOutAxisValue) > 0.5f)
            {
                InOutAxisValue = Next;
                OutMutated     = true;
            }
        }
        else
        {
            ActiveDragId = 0u;
        }
    }

    char ValBuf[24]{};
    const float Clean = (std::fabs(InOutAxisValue) < 0.005f) ? 0.0f : InOutAxisValue;
    std::snprintf(ValBuf, sizeof(ValBuf), "%.0f", std::round(Clean));
    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 12.0f, ValBuf);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { Box.Center().X - VW * 0.5f, Box.Y + 9.0f }, 12.0f,
        ColorRgba{ 230u, 232u, 234u, 255u }, ValBuf);
}

} // namespace

void LocalFogInspector::UpdateShapeGlowSurface(const LocalFogInstanceData& Instance)
{
    uint64_t Key = 0x54A9E10Cu;
    Key ^= static_cast<uint64_t>(Instance.ShapeChoiceIndex) * 0x9E3779B97F4A7C15ull;

    const uint32_t W = 444u, H = 348u;
    InspectorGpuBakeSpec GpuSpec { InspectorGpuBakeMode::FogLayer, 5u, { 0.35f, 1.0f, 0.0f, 0.0f } };
    ShapeGlowPreview.EnsureUpdatedGpu(Key, W, H, GpuSpec, [&](std::vector<uint8_t>& Pixels)
    {
        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            const float Ny = ((static_cast<float>(Y) + 0.5f) / static_cast<float>(H) - 0.5f) / (112.0f / 250.0f);
            for (uint32_t X = 0u; X < W; ++X)
            {
                const float Nx = ((static_cast<float>(X) + 0.5f) / static_cast<float>(W) - 0.5f) / (155.0f / 320.0f);
                const float D  = std::sqrt(Nx * Nx + Ny * Ny);
                const float G  = std::max(0.0f, 1.0f - D) * 0.16f;
                const float R  = 21.0f + (173.0f - 21.0f) * G;
                const float Gr = 27.0f + (203.0f - 27.0f) * G;
                const float B  = 29.0f + (214.0f - 29.0f) * G;
                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteLF(R);
                Pixels[Off + 1u] = ClampByteLF(Gr);
                Pixels[Off + 2u] = ClampByteLF(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

float LocalFogInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, LocalFogInstanceData& Instance,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    static constexpr std::array<const char*, 3u> Pages = {{ "Overview", "Medium", "Shape" }};
    const float PageTopY = InspectorPrimitives::ConstructPageStrip(
        Surface, LeftX, TopY, InnerWidth, Pages, Carousel, Input, OutPageSwitched);

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, PageTopY, InnerWidth, 3u, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t PageIndex, float PageLeftX, const PaneInputReading& PageInput) -> float
    {
        auto& Vol = Instance.LocalFog;
        const float PadX  = 24.0f;
        const float BodyX = PageLeftX + PadX;
        const float BodyW = std::max(100.0f, InnerWidth - PadX * 2.0f);
        const float Sigma = 0.01f * std::max(0.0f, Vol.Density) * std::clamp(Vol.Coverage, 0.0f, 1.0f);
        const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };
        float CursorY = PageTopY;

        if (PageIndex == 0u)
        {
            // ========================================================================================================
            // TAB 1: OVERVIEW — FogOverviewStats + Visibility through fog + Quick controls + Tags + Notes
            // ========================================================================================================
            const float RangeM = (Sigma > 1.0e-9f) ? (3.912f / Sigma) : 1.0e9f;
            char VisOverview[32]{}, CovOverview[32]{};
            if (!std::isfinite(RangeM) || RangeM > 1.0e8f) std::snprintf(VisOverview, sizeof(VisOverview), "Clear");
            else if (RangeM >= 1000.0f)                    std::snprintf(VisOverview, sizeof(VisOverview), "%.1f km", RangeM / 1000.0f);
            else                                           std::snprintf(VisOverview, sizeof(VisOverview), "%.0f m", std::round(RangeM));
            std::snprintf(CovOverview, sizeof(CovOverview), "%d%%", static_cast<int>(std::lround(std::clamp(Vol.Coverage, 0.0f, 1.0f) * 100.0f)));

            CursorY = ConstructLocalOverviewStats(Surface, PageLeftX, CursorY, InnerWidth, VisOverview, CovOverview);

            const Rectangle2D S { PageLeftX, CursorY, InnerWidth, 629.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, S, "Visibility through fog");

            const bool Live = Entry.VisibilityEnabled;
            const ColorRgba DotInk = Live ? ColorRgba{ 67u, 201u, 102u, 255u } : ColorRgba{ 217u, 103u, 103u, 255u };
            Surface.FillCircle({ BodyX + 4.5f, S.Y + 66.0f }, 3.8f, DotInk);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { BodyX + 14.0f, S.Y + 61.5f }, 9.5f, ColorRgba{ 148u, 152u, 146u, 255u },
                Live ? "LIVE AUTHORING PROBE" : "AUTHORED PREVIEW \xC2\xB7 MEDIUM DISABLED");

            const float ProbeClamped = std::clamp(ProbeDistanceMeters, 0.0f, 2000.0f);
            const float TransPct     = std::exp(-Sigma * ProbeClamped) * 100.0f;
            char PctBuf[24]{};
            std::snprintf(PctBuf, sizeof(PctBuf), "%.2f", TransPct);
            (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, S.Y + 95.0f, PctBuf, "%", nullptr, 40.0f);

            (void)InspectorPrimitives::ConstructWrappedParagraph(
                Surface, BodyX, S.Y + 152.0f, BodyW, 12.0f, 16.5f, InspectorMetrics::MutedInk,
                Live ? "Light transmitted after the selected in-medium distance"
                     : "Preview light transmitted after the selected in-medium distance");

            const std::array<InspectorPrimitives::InspectorLivePlotSeries, 1u> Series = {{
                {
                    "Transmission",
                    ColorRgba{ 216u, 203u, 176u, 255u },
                    [Sigma](float DistM) noexcept -> float { return std::exp(-Sigma * std::max(0.0f, DistM)) * 100.0f; },
                },
            }};
            (void)InspectorPrimitives::ConstructLivePlot(
                Surface, BodyX, S.Y + 204.0f, BodyW, 6301u,
                0.0f, 2000.0f, 0.0f, 100.0f, Series, ProbeDistanceMeters,
                "m", "%", "", ActiveDragId, PageInput, OutMutated);

            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { BodyX, S.Y + 461.0f }, 11.2f, InspectorMetrics::MutedInk,
                "Drag to sample \xC2\xB7 arrow keys for precision");

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, S.Y + 486.0f }, 10.8f, InspectorMetrics::MutedInk, "Distance \xC2\xB7 m");
            const Rectangle2D DistBox { BodyX, S.Y + 506.0f, BodyW, 30.0f };
            InspectorPrimitives::RegisterInteractiveRect(DistBox);
            Surface.FillRectangle(DistBox, ColorRgba{ 20u, 21u, 22u, 255u }, 7.0f);
            Surface.StrokeRectangle(DistBox, ColorRgba{ 255u, 255u, 255u, 16u }, 7.0f, 1.0f);
            if (PageInput.PrimaryPointer.Enabled && PageInput.PrimaryPointer.Pressed && DistBox.Contains(Cursor) && ActiveDragId == 0u)
            {
                ActiveDragId = 6302u;
            }
            if (ActiveDragId == 6302u)
            {
                if (PageInput.PrimaryPointer.Down)
                {
                    const float NextDist = std::round(std::clamp((Cursor.X - DistBox.X) / std::max(1.0f, DistBox.Width), 0.0f, 1.0f) * 2000.0f);
                    if (std::fabs(NextDist - ProbeDistanceMeters) > 0.5f)
                    {
                        ProbeDistanceMeters = NextDist;
                        OutMutated          = true;
                    }
                }
                else
                {
                    ActiveDragId = 0u;
                }
            }
            char DistVal[24]{};
            std::snprintf(DistVal, sizeof(DistVal), "%.0f", std::round(ProbeDistanceMeters));
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { DistBox.X + 10.0f, DistBox.Y + 8.5f }, 11.8f, ColorRgba{ 230u, 230u, 230u, 255u }, DistVal);

            // 3-line bottom note with crisp vector Greek sigma (σ)
            const float NoteY = S.Y + 548.0f;
            const char* Prefix = "Homogeneous authoring probe: ";
            const float PrefW  = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.0f, Prefix);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, NoteY }, 11.0f, InspectorMetrics::MutedInk, Prefix);
            DrawGreekSigmaLF(Surface, { BodyX + PrefW + 0.5f, NoteY }, 11.0f, InspectorMetrics::MutedInk);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + PrefW + 9.0f, NoteY }, 11.0f, InspectorMetrics::MutedInk, " = 0.01 \xC3\x97");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, NoteY + 16.0f }, 11.0f, InspectorMetrics::MutedInk, "density \xC3\x97 coverage / m. Does not integrate");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, NoteY + 32.0f }, 11.0f, InspectorMetrics::MutedInk, "the volume shape.");

            CursorY = S.Bottom() + InspectorMetrics::SectionGap;

            const std::array<InspectorQuickSwitchSpec, 1u> Quick = {{
                { "Enabled", InspectorSwitchSymbol::Fog, Entry.VisibilityEnabled, false },
            }};
            int32_t Clicked = -1;
            CursorY = InspectorPrimitives::ConstructWorldPresenceQuickControls(Surface, PageLeftX, CursorY, InnerWidth, Quick, PageInput, Clicked);
            if (Clicked == 0)
            {
                Entry.VisibilityEnabled = !Entry.VisibilityEnabled;
                Vol.Enabled             = Entry.VisibilityEnabled;
                OutMutated              = true;
            }

            CursorY = InspectorPrimitives::ConstructInteractiveTagsCard(Surface, PageLeftX, CursorY, InnerWidth, Instance.Tags, PageInput, OutMutated);
            CursorY = InspectorPrimitives::ConstructInteractiveNotesCard(Surface, PageLeftX, CursorY, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
        }
        else if (PageIndex == 1u)
        {
            // ========================================================================================================
            // TAB 2: MEDIUM — Density, Coverage, Feature Scale, Anisotropy + FogBeamChamber
            // ========================================================================================================
            const Rectangle2D S { PageLeftX, CursorY, InnerWidth, 530.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, S, "Medium");

            float FY = S.Y + 72.0f;
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6310u, "Density",       "x", "%.2g",  0.0f,   4.0f, Vol.Density,            ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6311u, "Coverage",      "",         "%.2g",  0.0f,   1.0f, Vol.Coverage,           ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6312u, "Feature Scale", "m",        "%.0f", 10.0f, 600.0f, Vol.FeatureScaleMeters, ActiveDragId, PageInput, OutMutated);
            FY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, FY, BodyW, 6313u, "Anisotropy",    "",         "%.2g", -0.9f,   0.9f, Vol.AnisotropyG,        ActiveDragId, PageInput, OutMutated);

            const Rectangle2D Box { BodyX, S.Y + 358.0f, BodyW, 150.0f };
            Surface.FillRectangle(Box, ColorRgba{ 23u, 23u, 23u, 255u }, 16.0f);
            Surface.StrokeRectangle(Box, ColorRgba{ 255u, 255u, 255u, 14u }, 16.0f, 1.0f);

            const bool  Live    = Entry.VisibilityEnabled;
            const float Preview = Live ? 1.0f : 0.82f;
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Box.X + 12.0f, Box.Y + 14.0f }, 9.8f, ColorRgba{ 146u, 148u, 144u, 255u }, "BEAM CHAMBER");
            const char* LiveStr = Live ? "LIVE" : "PREVIEW";
            const float LW      = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 9.8f, LiveStr);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { Box.Right() - 12.0f - LW, Box.Y + 14.0f }, 9.8f, ColorRgba{ 232u, 234u, 232u, 255u }, LiveStr);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Box.X + 12.0f, Box.Y + 29.0f }, 9.8f, ColorRgba{ 118u, 120u, 118u, 255u }, "Interior 2 m layer");

            const float SvgW = Box.Width - 24.0f;
            const float SvgH = SvgW * (102.0f / 300.0f);
            const Rectangle2D Svg { Box.X + 12.0f, S.Y + 397.0f + (102.0f - SvgH) * 0.5f, SvgW, SvgH };
            const float SX = Svg.Width  / 300.0f;
            const float SY = Svg.Height / 102.0f;
            auto VX = [&](float X) noexcept -> float { return Svg.X + X * SX; };
            auto VY = [&](float Y) noexcept -> float { return Svg.Y + Y * SY; };

            for (float YTick : { 26.0f, 51.0f, 76.0f })
            {
                InspectorPrimitives::ConstructDashedSegment(Surface, { VX(12.0f), VY(YTick) }, { VX(288.0f), VY(YTick) }, ColorRgba{ 255u, 255u, 255u, 18u }, 2.0f, 5.0f, 1.0f);
            }

            const float Spread      = std::max(0.0f, Vol.AnisotropyG);
            const float DistanceMax = 400.0f;
            const ColorRgba Tint { 212u, 227u, 236u, 255u };
            for (int Idx = 0; Idx < 70; ++Idx)
            {
                const float Frac     = static_cast<float>(Idx) / 69.0f;
                const float Dist     = Frac * DistanceMax;
                const float Physical = std::exp(-Sigma * Dist);
                const float Exposure = 0.32f + 0.68f * std::pow(Physical, 0.15f);
                const float HalfH    = 3.0f + Frac * Frac * (11.0f + Spread * 24.0f);
                const float Alpha    = Preview * (0.10f + Spread * 0.20f) * Exposure;
                Surface.FillRectangle(
                    { VX(12.0f + Frac * 272.0f), VY(51.0f - HalfH), 4.2f * SX, (HalfH * 2.0f) * SY },
                    Tint.WithAlpha(static_cast<uint8_t>(std::clamp(Alpha * 255.0f, 2.0f, 255.0f))), 0.0f);
            }

            const uint8_t EnvAlpha = static_cast<uint8_t>(std::clamp(Preview * 0.42f * 255.0f, 10.0f, 255.0f));
            const uint8_t CenAlpha = static_cast<uint8_t>(std::clamp(Preview * 0.82f * 255.0f, 10.0f, 255.0f));
            Surface.StrokeLine({ VX(12.0f), VY(51.0f) }, { VX(288.0f), VY(40.0f - Spread * 10.0f) }, Tint.WithAlpha(EnvAlpha), 1.0f);
            Surface.StrokeLine({ VX(12.0f), VY(51.0f) }, { VX(288.0f), VY(62.0f + Spread * 10.0f) }, Tint.WithAlpha(EnvAlpha), 1.0f);
            Surface.StrokeLine({ VX(12.0f), VY(51.0f) }, { VX(288.0f), VY(51.0f) }, Tint.WithAlpha(CenAlpha), 1.5f);

            const float RangeM = (Sigma > 1.0e-9f) ? (-std::log(0.02f) / Sigma) : 1.0e9f;
            if (RangeM < 1.0e8f)
            {
                const float MarkerX = 12.0f + std::clamp(RangeM / DistanceMax, 0.0f, 1.0f) * 276.0f;
                InspectorPrimitives::ConstructDashedSegment(Surface, { VX(MarkerX), VY(18.0f) }, { VX(MarkerX), VY(84.0f) }, ColorRgba{ 237u, 143u, 143u, 200u }, 3.0f, 3.0f, 1.0f);
            }
            Surface.FillCircle({ VX(12.0f), VY(51.0f) }, 3.2f, ColorRgba{ 255u, 241u, 202u, static_cast<uint8_t>(Preview * 255.0f) });

            char LeftLbl[48]{}, RightLbl[48]{}, BotLbl[48]{};
            std::snprintf(LeftLbl, sizeof(LeftLbl), "ANISOTROPY \xC2\xB7 %.2f", Spread);
            if (RangeM >= 1.0e8f)       std::snprintf(RightLbl, sizeof(RightLbl), "2%% \xC2\xB7 CLEAR");
            else if (RangeM >= 1000.0f) std::snprintf(RightLbl, sizeof(RightLbl), "2%% \xC2\xB7 %.1f km", RangeM / 1000.0f);
            else                        std::snprintf(RightLbl, sizeof(RightLbl), "2%% \xC2\xB7 %.0f m", std::round(RangeM));
            const int Phys400 = static_cast<int>(std::lround(std::exp(-Sigma * DistanceMax) * 100.0f));
            std::snprintf(BotLbl, sizeof(BotLbl), "%d%% PHYSICAL AT %.0f m", Phys400, DistanceMax);

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { VX(10.0f), VY(6.0f) }, 7.8f, ColorRgba{ 158u, 162u, 158u, 255u }, LeftLbl);
            const float RW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.8f, RightLbl);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { VX(290.0f) - RW, VY(6.0f) }, 7.8f, ColorRgba{ 158u, 162u, 158u, 255u }, RightLbl);
            const float BW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.8f, BotLbl);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { VX(290.0f) - BW, VY(88.0f) }, 7.8f, ColorRgba{ 148u, 152u, 148u, 255u }, BotLbl);

            CursorY = S.Bottom() + InspectorMetrics::SectionGap;
        }
        else
        {
            // ========================================================================================================
            // TAB 3: SHAPE — Fog volume shape (8-shape dropdown + isometric mesh + dimensions + Transform + Bounds)
            // ========================================================================================================
            UpdateShapeGlowSurface(Instance);

            const uint32_t Kind = Instance.ShapeChoiceIndex % 8u;
            // Dynamic dimension block height based on active shape (2 rows for Box/Ellipsoid/Diamond/Prism, 1 row for Sphere/Cylinder/Cone, 0 for Custom)
            const uint32_t DimRows = (Kind == 1u) ? 1u : (Kind == 4u || Kind == 5u) ? 1u : (Kind == 7u) ? 0u : 2u;
            const float DimBlockH  = static_cast<float>(DimRows) * 68.0f;
            const float CardH      = 898.0f + DimBlockH;

            const Rectangle2D S { PageLeftX, CursorY, InnerWidth, CardH };
            InspectorPrimitives::ConstructSectionSurface(Surface, S, "Fog volume shape");

            // 1. Shape selector dropdown pill
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, S.Y + 62.0f }, 12.0f, InspectorMetrics::MutedInk, "Shape");
            const Rectangle2D DropRect { BodyX, S.Y + 84.0f, BodyW, 34.0f };
            InspectorPrimitives::RegisterInteractiveRect(DropRect);
            Surface.FillRectangle(DropRect, ColorRgba{ 2u, 2u, 2u, 255u }, InspectorMetrics::ControlRadius);
            Surface.StrokeRectangle(DropRect, ColorRgba{ 255u, 255u, 255u, 18u }, InspectorMetrics::ControlRadius, 1.0f);
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { DropRect.X + 16.0f, DropRect.Y + 10.5f }, 12.2f,
                ColorRgba{ 230u, 232u, 232u, 255u }, ShapeChoiceLabel(Kind));
            const float Cx = DropRect.Right() - 16.0f, Cy = DropRect.Center().Y;
            Surface.StrokeLine({ Cx - 4.0f, Cy - 2.0f }, { Cx, Cy + 2.5f }, ColorRgba{ 216u, 218u, 218u, 255u }, 1.6f);
            Surface.StrokeLine({ Cx, Cy + 2.5f }, { Cx + 4.0f, Cy - 2.0f }, ColorRgba{ 216u, 218u, 218u, 255u }, 1.6f);
            if (DropRect.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
            {
                Instance.ShapeChoiceIndex = (Kind + 1u) % 8u;
                Vol.Shape                 = MapChoiceToEngineShape(Instance.ShapeChoiceIndex);
                OutMutated                = true;
            }

            // 2. Isometric wireframe preview (viewBox 320 x 250)
            const float PrevH = std::round(BodyW * (250.0f / 320.0f));
            const Rectangle2D PrevRect { BodyX, S.Y + 136.0f, BodyW, PrevH };
            ShapeGlowPreview.Present(Surface, PrevRect, 14.0f);
            Surface.StrokeRectangle(PrevRect, ColorRgba{ 255u, 255u, 255u, 16u }, 14.0f, 1.0f);

            std::vector<Point3F> Verts;
            std::vector<std::pair<std::size_t, std::size_t>> Edges;
            std::vector<std::vector<std::size_t>> Faces;
            Point3F MeshMin{}, MeshMax{};
            BuildVolumeGeometry(Kind, Vol.HalfExtentMeters.X, Vol.HalfExtentMeters.Y, Vol.HalfExtentMeters.Z, Vol.PrismSides, Verts, Edges, Faces, MeshMin, MeshMax);

            if (!Verts.empty())
            {
                const float SqrtHalf = 0.70710678f;
                const float InvSqrt6 = 0.40824829f;
                const float Sqrt23   = 0.81649658f;
                std::vector<Point2D> Raw;
                Raw.reserve(Verts.size());
                float MinX = 1e9f, MaxX = -1e9f, MinY = 1e9f, MaxY = -1e9f;
                for (const auto& P : Verts)
                {
                    const float Px = (P.X - P.Y) * SqrtHalf;
                    const float Py = (P.X + P.Y) * InvSqrt6 - P.Z * Sqrt23;
                    Raw.push_back({ Px, Py });
                    MinX = std::min(MinX, Px); MaxX = std::max(MaxX, Px);
                    MinY = std::min(MinY, Py); MaxY = std::max(MaxY, Py);
                }
                const float Scale = std::min(270.0f / std::max(0.001f, MaxX - MinX), 190.0f / std::max(0.001f, MaxY - MinY));
                const float SX    = PrevRect.Width  / 320.0f;
                const float SY    = PrevRect.Height / 250.0f;
                std::vector<Point2D> ScreenPts;
                ScreenPts.reserve(Raw.size());
                for (const auto& R : Raw)
                {
                    const float SvgX = 160.0f + (R.X - 0.5f * (MinX + MaxX)) * Scale;
                    const float SvgY = 120.0f + (R.Y - 0.5f * (MinY + MaxY)) * Scale;
                    ScreenPts.push_back({ PrevRect.X + SvgX * SX, PrevRect.Y + SvgY * SY });
                }

                // Translucent polygon faces (#b8d9e107)
                std::vector<Point2D> FacePoly;
                for (const auto& F : Faces)
                {
                    if (F.size() < 3u) continue;
                    FacePoly.clear();
                    for (std::size_t VIdx : F) FacePoly.push_back(ScreenPts[VIdx]);
                    Surface.FillPolygon(FacePoly, ColorRgba{ 184u, 217u, 225u, 9u });
                }

                const uint8_t EdgeAlpha = (Kind == 1u || Kind == 2u) ? 102u : 162u;
                const ColorRgba WireInk { 175u, 206u, 218u, EdgeAlpha };
                for (const auto& [A, B] : Edges)
                {
                    Surface.StrokeLine(ScreenPts[A], ScreenPts[B], WireInk, 0.85f);
                }
            }

            char CapBuf[64]{};
            std::snprintf(CapBuf, sizeof(CapBuf), "%s \xC2\xB7 Z UP \xC2\xB7 FIT TO VOLUME", ShapeChoiceTag(Kind));
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { PrevRect.X + 11.0f, PrevRect.Bottom() - 16.5f }, 7.4f,
                ColorRgba{ 129u, 150u, 159u, 255u }, CapBuf);

            // 3. Interactive Dimensions (2-column layout matching FogShapePanel.jsx)
            float DY = PrevRect.Bottom() + 18.0f;
            const float HalfCol = std::floor((BodyW - 14.0f) * 0.5f);
            float WidthM  = Vol.HalfExtentMeters.X * 2.0f;
            float DepthM  = Vol.HalfExtentMeters.Y * 2.0f;
            float HeightM = Vol.HalfExtentMeters.Z * 2.0f;
            float RadiusM = Vol.HalfExtentMeters.X;
            float SidesF  = static_cast<float>(Vol.PrismSides);

            if (Kind == 1u) // Sphere: Radius (m)
            {
                ConstructInteractiveDimensionBox(Surface, BodyX, DY, HalfCol, 6320u, "Radius (m)", RadiusM, 1.0f, 100000.0f, 500.0f, ActiveDragId, PageInput, OutMutated);
                Vol.HalfExtentMeters = { RadiusM, RadiusM, RadiusM };
                DY += 68.0f;
            }
            else if (Kind == 4u || Kind == 5u) // Cylinder / Cone: Radius (m) | Height (m)
            {
                ConstructInteractiveDimensionBox(Surface, BodyX,                  DY, HalfCol, 6320u, "Radius (m)", RadiusM, 1.0f, 100000.0f, 500.0f, ActiveDragId, PageInput, OutMutated);
                ConstructInteractiveDimensionBox(Surface, BodyX + HalfCol + 14.0f, DY, HalfCol, 6322u, "Height (m)", HeightM, 1.0f, 200000.0f, 800.0f, ActiveDragId, PageInput, OutMutated);
                Vol.HalfExtentMeters = { RadiusM, RadiusM, HeightM * 0.5f };
                DY += 68.0f;
            }
            else if (Kind == 6u) // Prism: Radius (m) | Height (m) + Sides
            {
                ConstructInteractiveDimensionBox(Surface, BodyX,                  DY, HalfCol, 6320u, "Radius (m)", RadiusM, 1.0f, 100000.0f, 500.0f, ActiveDragId, PageInput, OutMutated);
                ConstructInteractiveDimensionBox(Surface, BodyX + HalfCol + 14.0f, DY, HalfCol, 6322u, "Height (m)", HeightM, 1.0f, 200000.0f, 800.0f, ActiveDragId, PageInput, OutMutated);
                ConstructInteractiveDimensionBox(Surface, BodyX,                  DY + 68.0f, HalfCol, 6323u, "Sides", SidesF, 3.0f, 16.0f, 13.0f, ActiveDragId, PageInput, OutMutated);
                Vol.HalfExtentMeters = { RadiusM, RadiusM, HeightM * 0.5f };
                Vol.PrismSides       = static_cast<uint32_t>(std::clamp(std::lround(SidesF), 3l, 16l));
                DY += 136.0f;
            }
            else if (Kind != 7u) // Box / Ellipsoid / Diamond: Width (m) | Depth (m) + Height (m)
            {
                ConstructInteractiveDimensionBox(Surface, BodyX,                  DY, HalfCol, 6320u, "Width (m)",  WidthM,  1.0f, 200000.0f, 800.0f, ActiveDragId, PageInput, OutMutated);
                ConstructInteractiveDimensionBox(Surface, BodyX + HalfCol + 14.0f, DY, HalfCol, 6321u, "Depth (m)",  DepthM,  1.0f, 200000.0f, 800.0f, ActiveDragId, PageInput, OutMutated);
                ConstructInteractiveDimensionBox(Surface, BodyX,                  DY + 68.0f, HalfCol, 6322u, "Height (m)", HeightM, 1.0f, 200000.0f, 800.0f, ActiveDragId, PageInput, OutMutated);
                Vol.HalfExtentMeters = { WidthM * 0.5f, DepthM * 0.5f, HeightM * 0.5f };
                DY += 136.0f;
            }

            // Recompute bounds if dimensions were dragged this frame
            BuildVolumeGeometry(Kind, Vol.HalfExtentMeters.X, Vol.HalfExtentMeters.Y, Vol.HalfExtentMeters.Z, Vol.PrismSides, Verts, Edges, Faces, MeshMin, MeshMax);

            // 4. Transform (WORLD SPACE) — exact TransformPanel.jsx layout
            DY += 12.0f;
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Light, { BodyX, DY }, 14.5f, ColorRgba{ 216u, 216u, 214u, 255u }, "Transform");
            const float WSW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.2f, "WORLD SPACE");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - WSW, DY + 16.0f }, 9.2f, InspectorMetrics::DimInk, "WORLD SPACE");

            const float ColY    = DY + 58.0f;
            const float AxesX   = BodyX + 64.0f;
            const float AxesGap = 6.0f;
            const float AxisW   = std::floor((BodyW - 64.0f - AxesGap * 2.0f) / 3.0f);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, ColY }, 9.5f, InspectorMetrics::DimInk, "Component");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { AxesX + AxisW * 0.5f - 3.5f,                       ColY }, 10.2f, ColorRgba{ 216u, 134u, 126u, 255u }, "X");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { AxesX + AxisW + AxesGap + AxisW * 0.5f - 3.5f,     ColY }, 10.2f, ColorRgba{ 148u, 186u, 138u, 255u }, "Y");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { AxesX + (AxisW + AxesGap) * 2.0f + AxisW * 0.5f - 3.5f, ColY }, 10.2f, ColorRgba{ 126u, 168u, 218u, 255u }, "Z");

            const float RowY = ColY + 22.0f;
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, RowY + 3.0f }, 11.2f, ColorRgba{ 218u, 220u, 220u, 255u }, "Centre");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, RowY + 17.5f }, 9.5f, InspectorMetrics::DimInk, "m");
            ConstructCentreAxisBox(Surface, { AxesX,                              RowY, AxisW, 30.0f }, 6330u, Vol.VolumeCenterMeters.X, ActiveDragId, PageInput, OutMutated);
            ConstructCentreAxisBox(Surface, { AxesX + AxisW + AxesGap,            RowY, AxisW, 30.0f }, 6331u, Vol.VolumeCenterMeters.Y, ActiveDragId, PageInput, OutMutated);
            ConstructCentreAxisBox(Surface, { AxesX + (AxisW + AxesGap) * 2.0f,   RowY, AxisW, 30.0f }, 6332u, Vol.VolumeCenterMeters.Z, ActiveDragId, PageInput, OutMutated);

            // Reset "↺ Centre" full-width pill button
            const Rectangle2D ResetBtn { BodyX, RowY + 42.0f, BodyW, 28.0f };
            InspectorPrimitives::RegisterInteractiveRect(ResetBtn);
            Surface.FillRectangle(ResetBtn, ColorRgba{ 24u, 25u, 26u, 255u }, 14.0f);
            Surface.StrokeRectangle(ResetBtn, ColorRgba{ 255u, 255u, 255u, 18u }, 14.0f, 1.0f);
            {
                const float CW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.0f, "Centre");
                const float GroupX = ResetBtn.Center().X - (CW + 14.0f) * 0.5f;
                DrawResetCircularArrow(Surface, { GroupX + 4.5f, ResetBtn.Center().Y }, 4.2f, ColorRgba{ 222u, 224u, 224u, 255u });
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { GroupX + 13.0f, ResetBtn.Y + 7.5f }, 11.0f,
                    ColorRgba{ 228u, 230u, 230u, 255u }, "Centre");
            }
            if (ResetBtn.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
            {
                Vol.VolumeCenterMeters = { 0.0f, 0.0f, 0.0f };
                OutMutated             = true;
            }

            float TY = ResetBtn.Bottom() + 12.0f;
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY },         9.6f, InspectorMetrics::DimInk, "Type or drag values \xC2\xB7 Shift for precision.");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY + 14.0f }, 9.6f, InspectorMetrics::DimInk, "Browser transform draft; native scene unchanged.");

            const float DivY = TY + 38.0f;
            Surface.StrokeLine({ BodyX, DivY }, { BodyX + BodyW, DivY }, ColorRgba{ 255u, 255u, 255u, 15u }, 1.0f);

            // 5. Calculated world bounds table (Metres | X | Y | Z; Min, Max, Size)
            const float BoundsY = DivY + 18.0f;
            WorkspaceAppearance::ConstructWeightedText(
                Surface, FontWeightClass::Regular, { BodyX, BoundsY }, 11.2f,
                ColorRgba{ 166u, 170u, 168u, 255u }, "C a l c u l a t e d   w o r l d   b o u n d s");

            const float THeadY = BoundsY + 24.0f;
            const std::array<float, 3u> ColRight = {{
                BodyX + BodyW * 0.49f,
                BodyX + BodyW * 0.75f,
                BodyX + BodyW,
            }};
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, THeadY }, 10.5f, InspectorMetrics::DimInk, "Metres");
            static constexpr std::array<const char*, 3u> AxisHdr = {{ "X", "Y", "Z" }};
            for (std::size_t A = 0u; A < 3u; ++A)
            {
                const float HW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 10.5f, AxisHdr[A]);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { ColRight[A] - HW, THeadY }, 10.5f, ColorRgba{ 218u, 220u, 220u, 255u }, AxisHdr[A]);
            }

            const std::array<float, 3u> WorldMin = {{
                MeshMin.X + Vol.VolumeCenterMeters.X,
                MeshMin.Y + Vol.VolumeCenterMeters.Y,
                MeshMin.Z + Vol.VolumeCenterMeters.Z,
            }};
            const std::array<float, 3u> WorldMax = {{
                MeshMax.X + Vol.VolumeCenterMeters.X,
                MeshMax.Y + Vol.VolumeCenterMeters.Y,
                MeshMax.Z + Vol.VolumeCenterMeters.Z,
            }};
            const std::array<float, 3u> WorldSize = {{
                MeshMax.X - MeshMin.X,
                MeshMax.Y - MeshMin.Y,
                MeshMax.Z - MeshMin.Z,
            }};

            auto DrawBoundRow = [&](float RY, const char* RowName, const std::array<float, 3u>& Vals)
            {
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, RY }, 10.5f, InspectorMetrics::DimInk, RowName);
                for (std::size_t A = 0u; A < 3u; ++A)
                {
                    char Num[24]{};
                    const float V = (std::fabs(Vals[A]) < 0.005f) ? 0.0f : Vals[A];
                    std::snprintf(Num, sizeof(Num), "%.0f", std::round(V));
                    const float NW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.8f, Num);
                    WorkspaceAppearance::ConstructWeightedText(
                        Surface, FontWeightClass::Regular, { ColRight[A] - NW, RY }, 10.8f,
                        ColorRgba{ 222u, 224u, 224u, 255u }, Num);
                }
            };
            DrawBoundRow(THeadY + 26.0f, "Min",  WorldMin);
            DrawBoundRow(THeadY + 52.0f, "Max",  WorldMax);
            DrawBoundRow(THeadY + 78.0f, "Size", WorldSize);

            // Closing explanation paragraph
            (void)InspectorPrimitives::ConstructWrappedParagraph(
                Surface, BodyX, THeadY + 114.0f, BodyW, 11.4f, 16.5f, InspectorMetrics::MutedInk,
                "Shape and dimensions determine the bounds - not a fixed box. The preview fits its volume; centre changes update the world bounds. HTML authoring only; native fog masking is deferred.");

            CursorY = S.Bottom() + InspectorMetrics::SectionGap;
        }

        return CursorY;
    });
}

} // namespace Frontier
