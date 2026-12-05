/*============================================================================================================================================
                                                SOLIDARCCOMPONENTVALIDATION.CPP
============================================================================================================================================*/
// 🧩 SolidArc procedural-component schema, stair reconstruction, conditional controls, colour channels, and container validation

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Codecs/SolidArcContainerCodec.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SketcherDocumentCodec.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SketcherScene.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcComponent.h"
#include "Engine/Workspaces/ParametricSketcher/Viewport/SketcherPortableImage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace
{

using namespace Frontier;
using namespace Frontier::Codecs;
using namespace Frontier::GeometrySpace::Parametric;
using namespace Frontier::Workspaces::Sketcher;

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct RasterVertex
{
    float X     = 0.0f;                                                                      // [px] - Horizontal image coordinate
    float Y     = 0.0f;                                                                      // [px] - Vertical image coordinate
    float Depth = 0.0f;                                                                      // [m]  - View-axis coordinate
};

//------------------------------------------------------------------------------------------------------------------------
//                                                    PRIVATE FUNCTIONS
//------------------------------------------------------------------------------------------------------------------------

bool VerifyCondition(bool Condition, const char* Description)
{
    if (!Condition)
    {
        std::fprintf(stderr, "[SolidArcComponentValidation] FAILED: %s\n", Description);
        return false;
    }
    return true;
}

[[nodiscard]] std::array<double, 3> Normalize(std::array<double, 3> Direction) noexcept
{
    const double Length = std::sqrt(Direction[0] * Direction[0] + Direction[1] * Direction[1] + Direction[2] * Direction[2]);
    return Length > 1.0e-12
         ? std::array<double, 3>{ Direction[0] / Length, Direction[1] / Length, Direction[2] / Length }
         : std::array<double, 3>{ 1.0, 0.0, 0.0 };
}

[[nodiscard]] std::array<double, 3> Cross(
    const std::array<double, 3>& First,
    const std::array<double, 3>& Second) noexcept
{
    return {
        First[1] * Second[2] - First[2] * Second[1],
        First[2] * Second[0] - First[0] * Second[2],
        First[0] * Second[1] - First[1] * Second[0],
    };
}

[[nodiscard]] double Dot(
    const std::array<double, 3>& First,
    const std::array<double, 3>& Second) noexcept
{
    return First[0] * Second[0] + First[1] * Second[1] + First[2] * Second[2];
}

[[nodiscard]] uint32_t PackColour(float Red, float Green, float Blue) noexcept
{
    const uint32_t R = static_cast<uint32_t>(std::lround(std::clamp(Red, 0.0f, 1.0f) * 255.0f));
    const uint32_t G = static_cast<uint32_t>(std::lround(std::clamp(Green, 0.0f, 1.0f) * 255.0f));
    const uint32_t B = static_cast<uint32_t>(std::lround(std::clamp(Blue, 0.0f, 1.0f) * 255.0f));
    return 0xff000000u | (B << 16u) | (G << 8u) | R;
}

[[nodiscard]] std::array<float, 4> ResolveBodyColour(
    const SolidArcComponentDefinition& Component,
    const std::string&                 BodyKey) noexcept
{
    for (const SolidArcColourChannel& Channel : Component.ColourChannels)
    {
        if (std::find(Channel.BodyKeys.begin(), Channel.BodyKeys.end(), BodyKey) != Channel.BodyKeys.end())
            return Channel.DisplayRgba;
    }
    return { 0.7f, 0.72f, 0.76f, 1.0f };
}

[[nodiscard]] bool RenderComponentImage(
    const SketcherDocument& Document,
    const std::filesystem::path& TargetPath,
    uint32_t Width,
    uint32_t Height)
{
    const SketcherScene Scene = BuildSketcherScene(Document, 8.0e-4, true);
    if (!Scene.Refusal.empty() || Scene.Corners.empty()) return false;

    const std::array<double, 3> Forward = Normalize({ -1.35, 1.55, -0.92 });
    const std::array<double, 3> Right   = Normalize(Cross(Forward, { 0.0, 0.0, 1.0 }));
    const std::array<double, 3> Up      = Normalize(Cross(Right, Forward));
    const std::array<double, 3> Centre  = {
        0.5 * (Scene.BoundsLow[0] + Scene.BoundsHigh[0]),
        0.5 * (Scene.BoundsLow[1] + Scene.BoundsHigh[1]),
        0.5 * (Scene.BoundsLow[2] + Scene.BoundsHigh[2]),
    };

    double LowX = std::numeric_limits<double>::infinity();
    double LowY = std::numeric_limits<double>::infinity();
    double HighX = -std::numeric_limits<double>::infinity();
    double HighY = -std::numeric_limits<double>::infinity();
    for (const SketcherSceneCorner& Corner : Scene.Corners)
    {
        const std::array<double, 3> Relative = {
            static_cast<double>(Corner.Position[0]) - Centre[0],
            static_cast<double>(Corner.Position[1]) - Centre[1],
            static_cast<double>(Corner.Position[2]) - Centre[2],
        };
        const double ProjectedX = Dot(Relative, Right);
        const double ProjectedY = Dot(Relative, Up);
        LowX = std::min(LowX, ProjectedX);
        LowY = std::min(LowY, ProjectedY);
        HighX = std::max(HighX, ProjectedX);
        HighY = std::max(HighY, ProjectedY);
    }
    const double SpanX = std::max(HighX - LowX, 1.0e-6);
    const double SpanY = std::max(HighY - LowY, 1.0e-6);
    const double Scale = 0.86 * std::min(static_cast<double>(Width) / SpanX, static_cast<double>(Height) / SpanY);
    const double CentreX = 0.5 * (LowX + HighX);
    const double CentreY = 0.5 * (LowY + HighY);

    std::vector<uint32_t> Pixels(static_cast<std::size_t>(Width) * Height, 0xff15171bu);
    std::vector<float> Depths(Pixels.size(), std::numeric_limits<float>::infinity());
    for (uint32_t Row = 0u; Row < Height; ++Row)
    {
        const float Fraction = static_cast<float>(Row) / static_cast<float>(std::max(Height - 1u, 1u));
        const float Shade = 0.075f + 0.035f * (1.0f - Fraction);
        const uint32_t Background = PackColour(Shade * 0.88f, Shade * 0.95f, Shade * 1.08f);
        std::fill_n(Pixels.begin() + static_cast<std::size_t>(Row) * Width, Width, Background);
    }

    const std::array<double, 3> Light = Normalize({ -0.45, -0.55, 0.80 });
    const auto Project = [&](const SketcherSceneCorner& Corner) -> RasterVertex
    {
        const std::array<double, 3> Relative = {
            static_cast<double>(Corner.Position[0]) - Centre[0],
            static_cast<double>(Corner.Position[1]) - Centre[1],
            static_cast<double>(Corner.Position[2]) - Centre[2],
        };
        return {
            static_cast<float>(0.5 * Width + (Dot(Relative, Right) - CentreX) * Scale),
            static_cast<float>(0.5 * Height - (Dot(Relative, Up) - CentreY) * Scale),
            static_cast<float>(Dot(Relative, Forward)),
        };
    };

    for (const SketcherSceneFace& Face : Scene.Faces)
    {
        if (Face.Body >= Scene.Bodies.size()) continue;
        const std::array<float, 4> Base = ResolveBodyColour(Document.Component, Scene.Bodies[Face.Body].Key);
        for (uint32_t CornerOffset = 0u; CornerOffset + 2u < Face.CornerCount; CornerOffset += 3u)
        {
            const SketcherSceneCorner& FirstCorner  = Scene.Corners[Face.FirstCorner + CornerOffset + 0u];
            const SketcherSceneCorner& SecondCorner = Scene.Corners[Face.FirstCorner + CornerOffset + 1u];
            const SketcherSceneCorner& ThirdCorner  = Scene.Corners[Face.FirstCorner + CornerOffset + 2u];
            const RasterVertex First  = Project(FirstCorner);
            const RasterVertex Second = Project(SecondCorner);
            const RasterVertex Third  = Project(ThirdCorner);
            const float Area = (Second.X - First.X) * (Third.Y - First.Y) - (Second.Y - First.Y) * (Third.X - First.X);
            if (std::abs(Area) < 1.0e-5f) continue;

            const int MinimumX = std::max(0, static_cast<int>(std::floor(std::min({ First.X, Second.X, Third.X }))));
            const int MaximumX = std::min(static_cast<int>(Width) - 1, static_cast<int>(std::ceil(std::max({ First.X, Second.X, Third.X }))));
            const int MinimumY = std::max(0, static_cast<int>(std::floor(std::min({ First.Y, Second.Y, Third.Y }))));
            const int MaximumY = std::min(static_cast<int>(Height) - 1, static_cast<int>(std::ceil(std::max({ First.Y, Second.Y, Third.Y }))));
            const std::array<double, 3> Normal = Normalize({
                static_cast<double>(FirstCorner.Normal[0] + SecondCorner.Normal[0] + ThirdCorner.Normal[0]),
                static_cast<double>(FirstCorner.Normal[1] + SecondCorner.Normal[1] + ThirdCorner.Normal[1]),
                static_cast<double>(FirstCorner.Normal[2] + SecondCorner.Normal[2] + ThirdCorner.Normal[2]),
            });
            const float Lighting = static_cast<float>(0.28 + 0.72 * std::max(0.0, Dot(Normal, Light)));
            const float Rim = static_cast<float>(0.10 * std::pow(1.0 - std::abs(Dot(Normal, Forward)), 2.0));
            const uint32_t Packed = PackColour(Base[0] * Lighting + Rim, Base[1] * Lighting + Rim, Base[2] * Lighting + Rim);

            for (int PixelY = MinimumY; PixelY <= MaximumY; ++PixelY)
            {
                for (int PixelX = MinimumX; PixelX <= MaximumX; ++PixelX)
                {
                    const float SampleX = static_cast<float>(PixelX) + 0.5f;
                    const float SampleY = static_cast<float>(PixelY) + 0.5f;
                    const float FirstWeight = ((Second.X - SampleX) * (Third.Y - SampleY) - (Second.Y - SampleY) * (Third.X - SampleX)) / Area;
                    const float SecondWeight = ((Third.X - SampleX) * (First.Y - SampleY) - (Third.Y - SampleY) * (First.X - SampleX)) / Area;
                    const float ThirdWeight = 1.0f - FirstWeight - SecondWeight;
                    if (FirstWeight < 0.0f || SecondWeight < 0.0f || ThirdWeight < 0.0f) continue;
                    const float Depth = FirstWeight * First.Depth + SecondWeight * Second.Depth + ThirdWeight * Third.Depth;
                    const std::size_t PixelIndex = static_cast<std::size_t>(PixelY) * Width + static_cast<std::size_t>(PixelX);
                    if (Depth >= Depths[PixelIndex]) continue;
                    Depths[PixelIndex] = Depth;
                    Pixels[PixelIndex] = Packed;
                }
            }
        }
    }

    std::filesystem::create_directories(TargetPath.parent_path());
    return WriteSketcherPng(TargetPath.string(), Width, Height, Pixels.data());
}

[[nodiscard]] bool BodyKeysResolve(const SketcherDocument& Document)
{
    std::set<std::string> Present;
    for (const SketcherBodyFigures& Figures : Document.Summary.Bodies) Present.insert(Figures.Key);
    for (const SolidArcColourChannel& Channel : Document.Component.ColourChannels)
    {
        for (const std::string& BodyKey : Channel.BodyKeys)
        {
            if (!Present.contains(BodyKey)) return false;
        }
    }
    return true;
}

[[nodiscard]] std::vector<uint8_t> ReadBinaryFile(const std::filesystem::path& Path)
{
    std::ifstream Input(Path, std::ios::binary | std::ios::ate);
    if (!Input) return {};
    const std::streamsize ByteCount = Input.tellg();
    if (ByteCount <= 0) return {};
    Input.seekg(0, std::ios::beg);
    std::vector<uint8_t> Bytes(static_cast<std::size_t>(ByteCount));
    if (!Input.read(reinterpret_cast<char*>(Bytes.data()), ByteCount)) return {};
    return Bytes;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                       ENTRY POINT
//------------------------------------------------------------------------------------------------------------------------

int main()
{
    uint32_t PassedChecks = 0u;
    const std::filesystem::path RepositoryRoot = FRONTIER_REPO_ROOT_DIR;
    const std::filesystem::path ImagePath = RepositoryRoot / "Exhibits/Images/SolidArcProceduralComponents/StraightStair.png";
    const std::filesystem::path ComponentPath = RepositoryRoot / "Content/SolidArc/Architecture/StraightStair.solidarc";

    SolidArcComponentDefinition Definition = CreateSolidArcStraightStairDefinition();
    if (!VerifyCondition(ValidateSolidArcComponentDefinition(Definition).empty(), "default stair definition validates")) return 1;
    if (!VerifyCondition(Definition.Controls.size() == 11u && Definition.ColourChannels.size() == 2u,
                         "stair exposes eleven controls and two colour channels")) return 1;
    ++PassedChecks;

    SolidArcComponentDefinition WithoutRailing = Definition;
    ResolveSolidArcControl(WithoutRailing, "StepCount")->Scalar = 6.0;
    ResolveSolidArcControl(WithoutRailing, "RailingEnabled")->Scalar = 0.0;
    const SolidArcControl* RailHeight = ResolveSolidArcControl(WithoutRailing, "RailHeight");
    const SolidArcColourChannel* RailColour = ResolveSolidArcColourChannel(WithoutRailing, "Railing");
    if (!VerifyCondition(RailHeight != nullptr && !QuerySolidArcControlVisible(WithoutRailing, *RailHeight),
                         "rail dimensions hide when railing is unavailable")) return 1;
    if (!VerifyCondition(RailColour != nullptr && !QuerySolidArcColourChannelVisible(WithoutRailing, *RailColour),
                         "rail colour hides when railing is unavailable")) return 1;
    std::string Diagnostic;
    SketcherDocument SixStepDocument = ConstructSolidArcComponentDocument(WithoutRailing, Diagnostic);
    if (!VerifyCondition(Diagnostic.empty() && SixStepDocument.Summary.SoundCondition && SixStepDocument.Summary.Bodies.size() == 6u,
                         "six-step no-railing component constructs six sound B-rep bodies"))
    {
        std::fprintf(stderr, "Diagnostic: %s\n", Diagnostic.c_str());
        return 1;
    }
    ++PassedChecks;

    SketcherDocument Stair = ConstructSolidArcComponentDocument(Definition, Diagnostic);
    if (!VerifyCondition(Diagnostic.empty() && Stair.Summary.SoundCondition, "default stair constructs sound B-rep bodies"))
    {
        std::fprintf(stderr, "Diagnostic: %s\n", Diagnostic.c_str());
        return 1;
    }
    const SolidArcColourChannel* TreadChannel = ResolveSolidArcColourChannel(Stair.Component, "Treads");
    const SolidArcColourChannel* RailingChannel = ResolveSolidArcColourChannel(Stair.Component, "Railing");
    if (!VerifyCondition(TreadChannel != nullptr && TreadChannel->BodyKeys.size() == 12u,
                         "tread colour channel owns every generated step body")) return 1;
    if (!VerifyCondition(RailingChannel != nullptr && RailingChannel->BodyKeys.size() == 12u,
                         "railing colour channel owns posts and both handrails")) return 1;
    if (!VerifyCondition(BodyKeysResolve(Stair), "every colour-channel body key resolves after construction")) return 1;
    ++PassedChecks;

    const std::string Encoded = EncodeSketcherDocument(Stair);
    const SketcherDocumentFile Decoded = DecodeSketcherDocument(Encoded);
    if (!VerifyCondition(Decoded.Refusal.empty() && Decoded.Component == Stair.Component,
                         "component controls and colour-channel body links round-trip through authoring TOML"))
    {
        std::fprintf(stderr, "Decode refusal: %s\n", Decoded.Refusal.c_str());
        return 1;
    }
    if (!VerifyCondition(Decoded.Appearance.ColourMatcaps == Stair.Appearance.ColourMatcaps,
                         "generated colour matcaps round-trip through appearance TOML")) return 1;
    ++PassedChecks;

    const std::size_t DefaultBodyCount = Stair.Summary.Bodies.size();
    const SketcherCommandOutcome CountOutcome = AssignSolidArcComponentControl(Stair, "StepCount", 8.0);
    if (!VerifyCondition(CountOutcome.AcceptedCondition && ResolveSolidArcControl(Stair.Component, "StepCount")->Scalar == 8.0 &&
                         Stair.Summary.Bodies.size() != DefaultBodyCount,
                         "whole-number control reconstructs stair geometry")) return 1;
    if (!VerifyCondition(UndoSketcherCommand(Stair) && Stair.Summary.Bodies.size() == DefaultBodyCount &&
                         ResolveSolidArcControl(Stair.Component, "StepCount")->Scalar == 12.0,
                         "undo restores component controls and generated geometry")) return 1;
    if (!VerifyCondition(RedoSketcherCommand(Stair) && ResolveSolidArcControl(Stair.Component, "StepCount")->Scalar == 8.0,
                         "redo reapplies component reconstruction")) return 1;
    if (!VerifyCondition(UndoSketcherCommand(Stair), "return to default component after reconstruction validation")) return 1;
    ++PassedChecks;

    const std::array<float, 4> RevisedTreadColour = { 0.18f, 0.32f, 0.62f, 1.0f };
    const SketcherCommandOutcome ColourOutcome = AssignSolidArcComponentColour(Stair, "Treads", RevisedTreadColour);
    if (!VerifyCondition(ColourOutcome.AcceptedCondition && ResolveSolidArcColourChannel(Stair.Component, "Treads")->DisplayRgba == RevisedTreadColour,
                         "colour channel edit updates component metadata")) return 1;
    if (!VerifyCondition(UndoSketcherCommand(Stair) && ResolveSolidArcColourChannel(Stair.Component, "Treads")->DisplayRgba != RevisedTreadColour,
                         "undo restores colour channel without rebuilding geometry")) return 1;
    ++PassedChecks;

    if (!VerifyCondition(RenderComponentImage(Stair, ImagePath, 1200u, 800u), "write deterministic straight-stair PNG exhibit")) return 1;
    Stair.PreviewPngBytes = ReadBinaryFile(ImagePath);
    if (!VerifyCondition(Stair.PreviewPngBytes.size() > 4096u, "embed rendered stair preview PNG")) return 1;

    GeometrySpace::Parametric::SolidArcCompileSettings CompileSettings {};
    CompileSettings.TessellationSagRatio     = 8.0e-3;
    CompileSettings.TargetMacroGridBudget    = 128u;
    CompileSettings.TargetVoxelBudget        = 32768u;
    CompileSettings.AuditSampleCount         = 64u;
    CompileSettings.BuildSpatialStructures   = false;
    CompileSettings.BakeSurfaceDistanceField = false;
    CompileSettings.BakeVoxelVolume          = false;
    GeometrySpace::Parametric::SolidArcFieldAuditMetrics Audit {};
    if (!VerifyCondition(SolidArcContainerEncoder::EncodeDocumentToFile(
            Stair,
            ComponentPath,
            CompileSettings,
            {},
            &Audit,
            Diagnostic),
            "save reusable stair as unified .solidarc container"))
    {
        std::fprintf(stderr, "Container diagnostic: %s\n", Diagnostic.c_str());
        return 1;
    }

    const SketcherDocumentFile Reloaded = LoadSketcherDocumentFile(ComponentPath.string());
    if (!VerifyCondition(Reloaded.Refusal.empty() && Reloaded.Component == Stair.Component && !Reloaded.PreviewPngBytes.empty(),
                         "reload .solidarc authoring controls, colour channels, and preview"))
    {
        std::fprintf(stderr, "Reload refusal: %s\n", Reloaded.Refusal.c_str());
        return 1;
    }
    SolidArcRuntimeDocument Runtime {};
    if (!VerifyCondition(SolidArcContainerDecoder::DecodeFromFile(ComponentPath, Runtime, Diagnostic),
                         "runtime decoder opens generated stair .solidarc"))
    {
        std::fprintf(stderr, "Runtime diagnostic: %s\n", Diagnostic.c_str());
        return 1;
    }
    if (!VerifyCondition(Runtime.ComponentPresent && Runtime.Component == Stair.Component && Runtime.GeometryPresent,
                         "runtime document exposes component metadata and compiled geometry")) return 1;
    ++PassedChecks;

    std::printf("[SolidArcComponentValidation] PASS: %u checks · %zu bodies · %zu bytes · %.2f ms compile\n",
                PassedChecks,
                Stair.Summary.Bodies.size(),
                static_cast<std::size_t>(std::filesystem::file_size(ComponentPath)),
                Audit.CompileMilliseconds);
    return 0;
}
