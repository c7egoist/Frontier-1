/*============================================================================================================================================
                                                           CAMERAINSPECTOR.CPP
============================================================================================================================================*/
// 🧩 1:1 Project Zero parity port of Editor Camera (5 tabs) & Scene / Cine Camera (6 tabs with Mount)

#include "Engine/Editor/Inspectors/CameraInspector.h"
#include "Engine/Components/Panes/WorkspaceAppearance.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace Frontier
{

namespace
{

[[nodiscard]] uint8_t ClampByteCam(float V) noexcept
{
    return static_cast<uint8_t>(std::clamp(std::lround(V), 0l, 255l));
}

void ConstructResetArrowCam(PixelSpace& Surface, Point2D Center, ColorRgba Ink) noexcept
{
    constexpr int Segs = 12;
    const float R = 4.2f;
    for (int I = 0; I < Segs; ++I)
    {
        const float A0 = (-0.55f + static_cast<float>(I) / static_cast<float>(Segs) * 1.65f) * Frontier::Constants::PiFloat;
        const float A1 = (-0.55f + static_cast<float>(I + 1) / static_cast<float>(Segs) * 1.65f) * Frontier::Constants::PiFloat;
        Surface.StrokeLine(
            { Center.X + std::cos(A0) * R, Center.Y + std::sin(A0) * R },
            { Center.X + std::cos(A1) * R, Center.Y + std::sin(A1) * R },
            Ink, 1.35f);
    }
    const float TipA = -0.55f * Frontier::Constants::PiFloat;
    const Point2D Tip { Center.X + std::cos(TipA) * R, Center.Y + std::sin(TipA) * R };
    Surface.StrokeLine(Tip, { Tip.X + 2.8f, Tip.Y + 0.3f }, Ink, 1.35f);
    Surface.StrokeLine(Tip, { Tip.X + 0.5f, Tip.Y + 2.8f }, Ink, 1.35f);
}

void ConstructCompactCamNumberCell(
    PixelSpace& Surface, Rectangle2D Box, uint32_t DragId,
    float MinVal, float MaxVal, float StepPerPx, const char* Fmt,
    float& InOutVal, uint32_t& ActiveDragId, const PaneInputReading& Input, bool& OutMutated) noexcept
{
    const Point2D Cursor { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    if (Box.Contains(Cursor) && Input.PrimaryPointer.Pressed) ActiveDragId = DragId;
    if (ActiveDragId == DragId)
    {
        if (Input.PrimaryPointer.Down)
        {
            if (std::fabs(Input.PointerDeltaX) > 0.01f)
            {
                const float Next = std::clamp(std::round((InOutVal + Input.PointerDeltaX * StepPerPx) * 10.0f) * 0.1f, MinVal, MaxVal);
                if (std::fabs(Next - InOutVal) > 1.0e-4f)
                {
                    InOutVal   = Next;
                    OutMutated = true;
                }
            }
        }
        else
        {
            ActiveDragId = 0u;
        }
    }

    const bool Active = (ActiveDragId == DragId);
    Surface.FillRectangle(Box, ColorRgba{ 14u, 15u, 16u, 255u }, 9.0f);
    Surface.StrokeRectangle(Box, Active ? ColorRgba{ 144u, 182u, 218u, 180u } : ColorRgba{ 255u, 255u, 255u, 18u }, 9.0f, 1.0f);

    char ValBuf[24]{};
    std::snprintf(ValBuf, sizeof(ValBuf), Fmt, InOutVal);
    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.2f, ValBuf);
    WorkspaceAppearance::ConstructWeightedText(
        Surface, FontWeightClass::Regular, { Box.Center().X - VW * 0.5f, Box.Y + 8.5f }, 11.2f,
        ColorRgba{ 234u, 236u, 238u, 255u }, ValBuf);
}

[[nodiscard]] float ConstructInteractiveDropdownField(
    PixelSpace& Surface, float X, float Y, float W,
    const char* Label, const char* ValueText,
    const PaneInputReading& Input, bool& OutClicked) noexcept
{
    OutClicked = false;
    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { X, Y }, 11.2f, InspectorMetrics::MutedInk, Label);
    const Rectangle2D Drop { X, Y + 18.0f, W, 31.0f };
    const Point2D Cursor { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    const bool Hovered = Drop.Contains(Cursor);
    Surface.FillRectangle(Drop, Hovered ? ColorRgba{ 24u, 25u, 29u, 255u } : ColorRgba{ 12u, 12u, 12u, 255u }, 15.5f);
    Surface.StrokeRectangle(Drop, Hovered ? ColorRgba{ 255u, 255u, 255u, 52u } : ColorRgba{ 255u, 255u, 255u, 18u }, 15.5f, 1.0f);
    WorkspaceAppearance::ConstructTruncatedText(Surface, FontWeightClass::Regular, { Drop.X + 14.0f, Drop.Y + 9.0f }, Drop.Width - 36.0f, 11.8f, InspectorMetrics::HeadingInk, ValueText);
    const Point2D Ch { Drop.Right() - 15.0f, Drop.Center().Y };
    Surface.StrokeLine({ Ch.X - 4.0f, Ch.Y - 2.0f }, { Ch.X, Ch.Y + 2.5f }, InspectorMetrics::HeadingInk, 1.4f);
    Surface.StrokeLine({ Ch.X, Ch.Y + 2.5f }, { Ch.X + 4.0f, Ch.Y - 2.0f }, InspectorMetrics::HeadingInk, 1.4f);
    if (Hovered && Input.PrimaryPointer.Pressed) OutClicked = true;
    return Drop.Bottom() + 12.0f;
}

void ConstructCompactToggleCell(
    PixelSpace& Surface, Rectangle2D Box, const char* Label, bool& InOutVal,
    const PaneInputReading& Input, bool& OutMutated) noexcept
{
    const Point2D Cursor { Input.PrimaryPointer.X, Input.PrimaryPointer.Y };
    WorkspaceAppearance::ConstructTruncatedText(
        Surface, FontWeightClass::Regular, { Box.X, Box.Y + 6.0f }, Box.Width - 42.0f, 10.6f,
        InspectorMetrics::MutedInk, Label);
    const Rectangle2D Pill { Box.Right() - 36.0f, Box.Y + 3.0f, 34.0f, 20.0f };
    Surface.FillRectangle(Pill, InOutVal ? ColorRgba{ 72u, 201u, 108u, 255u } : ColorRgba{ 46u, 48u, 52u, 255u }, 10.0f);
    Surface.FillCircle({ InOutVal ? (Pill.Right() - 10.0f) : (Pill.X + 10.0f), Pill.Center().Y }, 7.5f, ColorRgba{ 250u, 250u, 250u, 255u });
    if (Box.Contains(Cursor) && Input.PrimaryPointer.Pressed)
    {
        InOutVal   = !InOutVal;
        OutMutated = true;
    }
}

// CameraMount.jsx MountPicture vector illustration (Tripod vs Floating)
void ConstructMountPicture(
    PixelSpace& Surface, Rectangle2D Box, bool Floating, float HeightM, bool Small) noexcept
{
    const float GroundY = Small ? (Box.Bottom() - 10.0f) : (Box.Bottom() - 56.0f);
    Surface.StrokeLine({ Box.X + (Small ? 8.0f : 18.0f), GroundY }, { Box.Right() - (Small ? 8.0f : 18.0f), GroundY }, ColorRgba{ 255u, 255u, 255u, 38u }, 1.0f);

    const float MaxLift = Small ? 24.0f : 72.0f;
    const float Scale   = Small ? 10.0f : (Floating ? 16.0f : 34.0f);
    const float CamY    = GroundY - std::clamp(HeightM * Scale, Small ? 10.0f : 24.0f, MaxLift);
    const float CamX    = Box.Center().X;

    if (Floating)
    {
        InspectorPrimitives::ConstructDashedSegment(
            Surface, { CamX, CamY + (Small ? 5.0f : 12.0f) }, { CamX, GroundY },
            ColorRgba{ 159u, 208u, 255u, 175u }, Small ? 2.0f : 3.5f, Small ? 2.0f : 3.5f, 1.1f);
        const float Rx = Small ? 7.0f : 20.0f, Ry = Small ? 2.2f : 4.8f;
        for (int S = 0; S < 16; ++S)
        {
            const float A0 = (static_cast<float>(S) / 16.0f) * 2.0f * Frontier::Constants::PiFloat;
            const float A1 = (static_cast<float>(S + 1) / 16.0f) * 2.0f * Frontier::Constants::PiFloat;
            Surface.StrokeLine({ CamX + std::cos(A0) * Rx, GroundY + std::sin(A0) * Ry },
                               { CamX + std::cos(A1) * Rx, GroundY + std::sin(A1) * Ry },
                               ColorRgba{ 159u, 208u, 255u, 175u }, 1.0f);
        }
        InspectorPrimitives::ConstructDashedSegment(
            Surface, { CamX - (Small ? 18.0f : 64.0f), CamY + (Small ? 8.0f : 22.0f) },
            { CamX - (Small ? 6.0f : 22.0f), CamY - (Small ? 2.0f : 4.0f) },
            ColorRgba{ 159u, 208u, 255u, 125u }, 2.5f, 3.0f, 1.0f);
    }
    else
    {
        const ColorRgba LegInk { 169u, 164u, 155u, 240u };
        const float LW   = Small ? 1.25f : 2.2f;
        const float Span = Small ? 11.0f : 34.0f;
        const float TopL = CamY + (Small ? 4.0f : 10.0f);
        Surface.StrokeLine({ CamX, TopL }, { CamX - Span, GroundY }, LegInk, LW);
        Surface.StrokeLine({ CamX, TopL }, { CamX + Span, GroundY }, LegInk, LW);
        Surface.StrokeLine({ CamX, TopL }, { CamX + (Small ? 2.5f : 6.0f), GroundY }, ColorRgba{ 169u, 164u, 155u, 150u }, LW);
    }

    // Film / cine camera silhouette at (CamX, CamY)
    const float BW = Small ? 12.0f : 30.0f, BH = Small ? 8.0f : 19.0f;
    Surface.FillRectangle({ CamX - BW * 0.5f, CamY - BH * 0.5f, BW, BH }, ColorRgba{ 217u, 212u, 202u, 255u }, Small ? 2.0f : 4.0f);
    Surface.FillRectangle({ CamX + BW * 0.5f, CamY - BH * 0.28f, Small ? 5.0f : 12.0f, BH * 0.56f }, ColorRgba{ 155u, 150u, 141u, 255u }, 1.5f);
    const float ReelR = Small ? 2.4f : 5.8f;
    Surface.StrokeCircle({ CamX - ReelR * 0.85f, CamY - BH * 0.5f - ReelR * 0.78f }, ReelR, ColorRgba{ 217u, 212u, 202u, 255u }, Small ? 1.2f : 2.1f);
    Surface.StrokeCircle({ CamX + ReelR * 1.05f, CamY - BH * 0.5f - ReelR * 0.78f }, ReelR, ColorRgba{ 217u, 212u, 202u, 255u }, Small ? 1.2f : 2.1f);

    if (!Small)
    {
        const float CalX = Box.Right() - 32.0f;
        const ColorRgba Gold { 255u, 211u, 138u, 220u };
        Surface.StrokeLine({ CalX, CamY }, { CalX, GroundY }, Gold, 1.1f);
        Surface.StrokeLine({ CalX - 4.5f, CamY }, { CalX + 4.5f, CamY }, Gold, 1.1f);
        Surface.StrokeLine({ CalX - 4.5f, GroundY }, { CalX + 4.5f, GroundY }, Gold, 1.1f);
        char HStr[24]{};
        std::snprintf(HStr, sizeof(HStr), "%.2f m", HeightM);
        const float HW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.6f, HStr);
        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { CalX - 7.0f - HW, (CamY + GroundY) * 0.5f - 5.0f }, 8.6f, Gold, HStr);
    }
}

struct AttachableCameraComponentSpec
{
    const char*           DomainTag;
    const char*           Title;
    const char*           CategoryLabel;
    const char*           Subtitle;
    ConstructSlotCategory SlotCategory;
    ColorRgba             AccentColor;
};

static constexpr std::array<AttachableCameraComponentSpec, 5u> AttachableCameraComponents = {{
    { "env:camera-settings", "Camera Settings", "Cameras / Render Engine", "PBR \xC2\xB7 Medium \xC2\xB7 100 %",   ConstructSlotCategory::OpticsCamera, ColorRgba{ 120u, 214u, 168u, 255u } },
    { "env:post-process",    "Post Process",    "Cameras / Post Process",  "Post processing",                       ConstructSlotCategory::LayerGroup,   ColorRgba{ 196u, 148u, 240u, 255u } },
    { "env:lens-flare",      "Lens Flare",      "Cameras / Lens Flare",    "Optical streaks, halos & ghosts",       ConstructSlotCategory::LayerGroup,   ColorRgba{ 242u, 178u, 76u,  255u } },
    { "env:motion-blur",     "Motion Blur",     "Cameras / Motion Blur",   "Shutter angle & camera velocity blur",  ConstructSlotCategory::LayerGroup,   ColorRgba{ 130u, 186u, 245u, 255u } },
    { "env:exposure",        "Exposure",        "Cameras / Exposure",      "EV compensation & display exposure",    ConstructSlotCategory::LayerGroup,   ColorRgba{ 234u, 206u, 108u, 255u } },
}};

[[nodiscard]] ColorRgba ResolveComponentAccent(std::string_view Tag) noexcept
{
    for (const auto& Spec : AttachableCameraComponents)
    {
        if (Tag == Spec.DomainTag) return Spec.AccentColor;
    }
    return ColorRgba{ 168u, 174u, 188u, 255u };
}

[[nodiscard]] std::string FormatComponentLayerSummary(
    const OutlinerRecordEntry& Child,
    const InspectorInstanceRegister& Instances)
{
    char Buf[96]{};
    if (Child.DomainTag == "env:camera-settings") return "PBR \xC2\xB7 Medium \xC2\xB7 100 %";
    if (Child.DomainTag == "env:lens-flare")
    {
        static constexpr std::array<const char*, 3u> Styles = {{ "Anamorphic", "Streaks", "Halos" }};
        if (const auto* LF = Instances.FindLensFlare(Child.Token))
        {
            const uint32_t S = std::min<uint32_t>(static_cast<uint32_t>(LF->Flare.Style), 2u);
            std::snprintf(Buf, sizeof(Buf), "%s \xC2\xB7 %.2f\xC3\x97", Styles[S], LF->Flare.FlareIntensity);
            return Buf;
        }
        return "Anamorphic \xC2\xB7 1.15\xC3\x97";
    }
    if (Child.DomainTag == "env:motion-blur")
    {
        static constexpr std::array<const char*, 3u> Modes = {{ "Camera", "Directional", "Radial" }};
        if (const auto* MB = Instances.FindMotionBlur(Child.Token))
        {
            const uint32_t M = std::min<uint32_t>(MB->StyleIndex, 2u);
            std::snprintf(Buf, sizeof(Buf), "%.0f\xC2\xB0 shutter \xC2\xB7 %s", MB->ShutterAngleDegrees, Modes[M]);
            return Buf;
        }
        return "180\xC2\xB0 shutter \xC2\xB7 Camera";
    }
    if (Child.DomainTag == "env:exposure")
    {
        if (const auto* Exp = Instances.FindExposure(Child.Token))
        {
            const float Gain = std::pow(2.0f, Exp->ExposureEv) * Exp->BiasMultiplier;
            std::snprintf(Buf, sizeof(Buf), "%+.2f EV (%.2f\xC3\x97)", Exp->ExposureEv, Gain);
            return Buf;
        }
        return "+0.00 EV (1.00\xC3\x97)";
    }
    if (Child.DomainTag == "env:post-process") return "Post processing";
    if (!Child.Subtitle.empty()) return Child.Subtitle;
    return "Camera component";
}

} // namespace

OutlinerSlotToken CameraInspector::AttachCameraComponent(
    OutlinerPanel&                                  Outliner,
    InspectorInstanceRegister&                      Instances,
    const GeometricRaster::WorldSceneSpecification& Scene,
    OutlinerSlotToken                               CameraToken,
    std::string_view                                ComponentTag)
{
    if (!CameraToken.Valid()) return {};

    const AttachableCameraComponentSpec* FoundSpec = nullptr;
    for (const auto& Spec : AttachableCameraComponents)
    {
        if (ComponentTag == Spec.DomainTag)
        {
            FoundSpec = &Spec;
            break;
        }
    }
    if (FoundSpec == nullptr) return {};

    if (OutlinerRecordEntry* Cam = Outliner.AccessEntry(CameraToken)) Cam->Expanded = true;

    OutlinerRecordEntry Record {};
    Record.EnclosingToken    = CameraToken;
    Record.Category          = FoundSpec->SlotCategory;
    Record.Title             = FoundSpec->Title;
    Record.DomainTag         = FoundSpec->DomainTag;
    Record.CategoryLabel     = FoundSpec->CategoryLabel;
    Record.Subtitle          = FoundSpec->Subtitle;
    Record.VisibilityEnabled = true;

    const OutlinerSlotToken ChildToken = Outliner.ConstructDirectEntry(std::move(Record));
    if (!ChildToken.Valid()) return {};

    if (ComponentTag == "env:lens-flare")
    {
        auto& LF = Instances.AccessLensFlare(ChildToken, Scene);
        LF.Flare.Enabled = true;
        if (LF.Flare.FlareIntensity < 0.05f) LF.Flare.FlareIntensity = 1.15f;
    }
    else if (ComponentTag == "env:motion-blur")  { Instances.AccessMotionBlur(ChildToken).Enabled = true; }
    else if (ComponentTag == "env:exposure")     { Instances.AccessExposure(ChildToken).Enabled = true; }
    else if (ComponentTag == "env:post-process") { Instances.AccessPostProcess(ChildToken).Enabled = true; }
    else if (ComponentTag == "env:camera-settings") { (void)Instances.AccessCameraSettings(ChildToken); }

    return ChildToken;
}

void CameraInspector::UpdateCameraBodySurface(uint32_t RigPresetIndex)
{
    const uint64_t Key = 0xCA003305ull ^ (static_cast<uint64_t>(RigPresetIndex) << 8u);
    const uint32_t W = 504u, H = 440u;
    InspectorGpuBakeSpec GpuSpec { InspectorGpuBakeMode::CameraBodyPreview, 0u, { static_cast<float>(RigPresetIndex), 0.0f, 0.0f, 0.0f } };
    BodyPreview.EnsureUpdatedGpu(Key, W, H, GpuSpec, [&](std::vector<uint8_t>& Pixels)
    {
        for (uint32_t Y = 0u; Y < H; ++Y)
        {
            const float V = static_cast<float>(Y) / static_cast<float>(H);
            for (uint32_t X = 0u; X < W; ++X)
            {
                const float U = static_cast<float>(X) / static_cast<float>(W);
                const float D = std::hypot((U - 0.50f) * 1.3f, (V - 0.42f) * 1.45f);
                const float Glow = std::exp(-D * D * 2.4f) * 26.0f;
                float R = 21.0f + Glow * 0.90f;
                float G = 23.0f + Glow * 1.00f;
                float B = 28.0f + Glow * 1.25f;

                // Ground drop shadow
                const float ShD = std::hypot((U - 0.48f) / 0.24f, (V - 0.66f) / 0.045f);
                if (ShD < 1.0f)
                {
                    const float Att = 1.0f - (1.0f - ShD * ShD) * 0.52f;
                    R *= Att; G *= Att; B *= Att;
                }

                // 3D studio-lit body block
                const float BX = (U - 0.55f) / 0.16f;
                const float BY = (V - 0.42f) / 0.14f;
                if (std::fabs(BX) < 1.0f && std::fabs(BY) < 1.0f)
                {
                    const float Shade = 0.55f + (0.5f - BY * 0.35f) * 0.55f - BX * 0.15f;
                    R = 46.0f * Shade; G = 50.0f * Shade; B = 60.0f * Shade;
                }
                // Pentaprism / top handle / film reels
                if (RigPresetIndex == 0u)
                {
                    const float R1 = std::hypot((U - 0.50f) / 0.065f, (V - 0.23f) / 0.075f);
                    const float R2 = std::hypot((U - 0.62f) / 0.065f, (V - 0.23f) / 0.075f);
                    if (R1 < 1.0f || R2 < 1.0f) { R = 64.0f; G = 68.0f; B = 78.0f; }
                }
                else if (RigPresetIndex == 1u)
                {
                    if (std::fabs(U - 0.55f) < 0.11f && std::fabs(V - 0.25f) < 0.025f) { R = 62.0f; G = 66.0f; B = 76.0f; }
                }
                else
                {
                    if (std::fabs(U - 0.54f) < 0.065f && std::fabs(V - 0.255f) < 0.032f) { R = 58.0f; G = 62.0f; B = 72.0f; }
                }

                // Multi-ring studio lens barrel + glass element
                const float LD = std::hypot((U - 0.40f) / 0.115f, (V - 0.46f) / 0.130f);
                if (LD < 1.0f)
                {
                    if (LD > 0.86f)      { R = 54.0f; G = 58.0f; B = 68.0f; }
                    else if (LD > 0.78f) { R = 186.0f; G = 152.0f; B = 84.0f; } // Gold focus ring
                    else if (LD > 0.66f) { R = 34.0f; G = 38.0f; B = 46.0f; }
                    else
                    {
                        const float Glint = std::exp(-std::hypot(U - 0.37f, V - 0.43f) * 32.0f) * 90.0f;
                        R = 16.0f + Glint * 0.55f; G = 26.0f + Glint * 0.78f; B = 48.0f + Glint;
                    }
                }

                const std::size_t Off = (static_cast<std::size_t>(Y) * W + X) * 4u;
                Pixels[Off + 0u] = ClampByteCam(R);
                Pixels[Off + 1u] = ClampByteCam(G);
                Pixels[Off + 2u] = ClampByteCam(B);
                Pixels[Off + 3u] = 255u;
            }
        }
    });
}

float CameraInspector::Construct(
    PixelSpace& Surface, float LeftX, float TopY, float InnerWidth,
    OutlinerRecordEntry& Entry, CameraInstanceData& Instance,
    OutlinerPanel& Outliner, InspectorInstanceRegister& Instances,
    const GeometricRaster::WorldSceneSpecification& Scene,
    ViewportDisplaySettings* DisplaySettings,
    const PaneInputReading& Input, bool& OutMutated, bool& OutPageSwitched)
{
    const OutlinerSlotToken CameraToken = Entry.Token;
    const bool IsEditorCam = (Entry.Title == "Editor Camera");
    if (!Instance.RigInitialized)
    {
        Instance.RigPresetIndex = IsEditorCam ? 2u : 0u; // Mirrorless for Editor Camera, Film for Cine/Scene cameras
        Instance.RigInitialized = true;
    }

    const auto SyncCameraOptics = [&]() {
        if (DisplaySettings == nullptr) return;
        DisplaySettings->CameraFocalLengthMm       = std::clamp(Instance.FocalLengthMm, 12.0f, 200.0f);
        DisplaySettings->CameraSensorWidthMm       = std::clamp(Instance.SensorWidthMm, 12.0f, 70.0f);
        DisplaySettings->CameraApertureFStop       = std::clamp(Instance.ApertureFStop, 1.2f, 22.0f);
        DisplaySettings->CameraFocusDistanceM      = std::clamp(Instance.FocusDistanceMeters, 0.3f, 100.0f);
        DisplaySettings->CameraRollDegrees         = std::clamp(Instance.CameraRollDegrees, -45.0f, 45.0f);
        DisplaySettings->CameraNearClipMeters      = std::clamp(Instance.NearClipM, 0.01f, 10.0f);
        DisplaySettings->CameraFarClipMeters       = std::clamp(Instance.FarClipM, 100.0f, 100000.0f);
        DisplaySettings->CameraFlySpeedMps         = std::clamp(Instance.FlySpeed * 6.0f, 0.5f, 120.0f);
        DisplaySettings->CameraSprintMultiplier    = std::clamp(Instance.SprintMultiplier, 1.0f, 10.0f);
        DisplaySettings->CameraPitchLimitDeg       = std::clamp(Instance.PitchLimitDeg, 30.0f, 89.5f);
        DisplaySettings->CameraLagAuthored         = Instance.LagAuthored;
        DisplaySettings->CameraLocationLagEnabled  = Instance.LocationLagEnabled;
        DisplaySettings->CameraLocationLagSpeed    = std::clamp(Instance.LocationLagSpeed, 1.0f, 30.0f);
        DisplaySettings->CameraRotationLagEnabled  = Instance.RotationLagEnabled;
        DisplaySettings->CameraRotationLagSpeed    = std::clamp(Instance.RotationLagSpeed, 1.0f, 30.0f);
        DisplaySettings->CameraMaxLagDistanceM     = std::clamp(Instance.MaxLagDistanceM, 0.0f, 20.0f);
    };

    float CursorY = TopY;
    if (IsEditorCam)
    {
        const Rectangle2D Banner { LeftX, CursorY, InnerWidth, 88.0f };
        Surface.FillRectangle(Banner, ColorRgba{ 24u, 25u, 27u, 255u }, 16.0f);
        Surface.StrokeRectangle(Banner, ColorRgba{ 255u, 255u, 255u, 22u }, 16.0f, 1.0f);
        (void)InspectorPrimitives::ConstructWrappedParagraph(
            Surface, Banner.X + 16.0f, Banner.Y + 14.0f, Banner.Width - 32.0f, 11.4f, 16.8f, InspectorMetrics::HeadingInk,
            "Editor navigation camera \xC2\xB7 always present. Cannot be deleted or hidden. Construct adds separate scene cameras.");
        CursorY = Banner.Bottom() + 18.0f;
    }

    static constexpr std::array<const char*, 5u> EditorPages = {{ "Overview", "Components", "Focus", "Body", "Render" }};
    static constexpr std::array<const char*, 6u> ScenePages  = {{ "Overview", "Components", "Mount", "Focus", "Body", "Render" }};
    const uint32_t PageCount = IsEditorCam ? 5u : 6u;
    if (Carousel.ActivePage >= PageCount) Carousel.ActivePage = PageCount - 1u;

    const float PageTopY = IsEditorCam
        ? InspectorPrimitives::ConstructPageStrip(Surface, LeftX, CursorY, InnerWidth, EditorPages, Carousel, Input, OutPageSwitched)
        : InspectorPrimitives::ConstructPageStrip(Surface, LeftX, CursorY, InnerWidth, ScenePages,  Carousel, Input, OutPageSwitched);

    return InspectorPrimitives::ConstructCarouselPages(
        Surface, LeftX, PageTopY, InnerWidth, PageCount, Carousel, ActiveDragId, Input, OutPageSwitched,
        [&](uint32_t RawPageIdx, float PageLeftX, const PaneInputReading& PageInput) -> float
        {
            // Normalize logical page: 0=Overview, 1=Components, 2=Mount (Scene only), 3=Focus, 4=Body, 5=Render
            const uint32_t LogicalPage = IsEditorCam ? (RawPageIdx >= 2u ? RawPageIdx + 1u : RawPageIdx) : RawPageIdx;
            float PY = PageTopY;
            const float PadX  = 22.0f;
            const float BodyX = PageLeftX + PadX;
            const float BodyW = InnerWidth - PadX * 2.0f;
            const Point2D Cursor { PageInput.PrimaryPointer.X, PageInput.PrimaryPointer.Y };

            const float Aspect  = 1.777778f;
            const float SensorW = std::clamp(Instance.SensorWidthMm, 12.0f, 70.0f);
            const float SensorH = SensorW / Aspect;
            const float FocalMm = std::max(10.0f, Instance.FocalLengthMm);
            const float VFovRad = 2.0f * std::atan(SensorH / (2.0f * FocalMm));
            const float HFovRad = 2.0f * std::atan(SensorW / (2.0f * FocalMm));
            const float VFovDeg = VFovRad * (180.0f / Frontier::Constants::PiFloat);
            const float HFovDeg = HFovRad * (180.0f / Frontier::Constants::PiFloat);
            const float SubjM   = std::max(0.3f, Instance.FocusDistanceMeters);
            const float FrameH  = 2.0f * SubjM * std::tan(VFovRad * 0.5f);
            const float FrameW  = FrameH * Aspect;
            const float FocalM  = FocalMm * 0.001f;
            const float HyperM  = (FocalM * FocalM) / std::max(1.0e-6f, Instance.ApertureFStop * 0.00003f) + FocalM;

            // ── TAB 1: OVERVIEW (Lens + field of view + Quick controls + Tags + Notes) ──
            if (LogicalPage == 0u)
            {
                const Rectangle2D LensCard { PageLeftX, PY, InnerWidth, 514.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, LensCard, "Lens + field of view");

                char FlBuf[16]{};
                std::snprintf(FlBuf, sizeof(FlBuf), "%.1f", Instance.FocalLengthMm);
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, LensCard.Y + 62.0f, FlBuf, "mm", nullptr, 36.0f);

                const float DiagY   = LensCard.Y + 158.0f;
                const float SensorX = BodyX + 22.0f;
                const float IrisX   = BodyX + 78.0f;
                const float PlaneX  = BodyX + BodyW - 18.0f;
                const float HalfH   = std::clamp(VFovDeg * 0.65f, 12.0f, 36.0f);
                Surface.StrokeRectangle({ SensorX - 4.0f, DiagY - 16.0f, 6.0f, 32.0f }, ColorRgba{ 140u, 152u, 178u, 165u }, 2.0f, 1.2f);
                Surface.FillRectangle({ IrisX - 2.0f, DiagY - 28.0f, 4.0f, 20.0f }, ColorRgba{ 186u, 174u, 224u, 215u }, 1.0f);
                Surface.FillRectangle({ IrisX - 2.0f, DiagY + 8.0f,  4.0f, 20.0f }, ColorRgba{ 186u, 174u, 224u, 215u }, 1.0f);
                Surface.StrokeLine({ SensorX + 2.0f, DiagY - 14.0f }, { IrisX, DiagY }, ColorRgba{ 165u, 158u, 198u, 90u }, 1.0f);
                Surface.StrokeLine({ SensorX + 2.0f, DiagY + 14.0f }, { IrisX, DiagY }, ColorRgba{ 165u, 158u, 198u, 90u }, 1.0f);
                Surface.StrokeLine({ IrisX, DiagY }, { PlaneX, DiagY - HalfH }, ColorRgba{ 176u, 168u, 214u, 190u }, 1.3f);
                Surface.StrokeLine({ IrisX, DiagY }, { PlaneX, DiagY + HalfH }, ColorRgba{ 176u, 168u, 214u, 190u }, 1.3f);
                Surface.StrokeLine({ PlaneX, DiagY - HalfH }, { PlaneX, DiagY + HalfH }, ColorRgba{ 212u, 206u, 232u, 190u }, 1.5f);

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, DiagY + 52.0f }, 9.4f, InspectorMetrics::DimInk, "Optical schematic \xC2\xB7 not to scale");
                char GateBuf[32]{};
                std::snprintf(GateBuf, sizeof(GateBuf), "%.1f mm / 1.778", SensorW);
                const float GW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.4f, GateBuf);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - GW, DiagY + 52.0f }, 9.4f, InspectorMetrics::DimInk, GateBuf);

                (void)InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, BodyX, LensCard.Y + 300.0f, BodyW, 11.2f, 16.4f, InspectorMetrics::MutedInk,
                    "Optical schematic \xC2\xB7 not to scale. Sensor height follows the viewport aspect for the live camera.");

                bool LocalOptics = false;
                (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, LensCard.Y + 378.0f, BodyW, 8401u, "Focal Length", "mm", "%.0f", 12.0f, 200.0f, Instance.FocalLengthMm, ActiveDragId, PageInput, LocalOptics);
                if (LocalOptics) { OutMutated = true; SyncCameraOptics(); }

                char FovBuf[112]{};
                std::snprintf(FovBuf, sizeof(FovBuf), "Vertical FOV %.1f\xC2\xB0 \xC2\xB7 frame at subject %.2f \xC3\x97 %.2f m", VFovDeg, FrameW, FrameH);
                (void)InspectorPrimitives::ConstructWrappedParagraph(Surface, BodyX, LensCard.Y + 452.0f, BodyW, 11.0f, 15.8f, InspectorMetrics::MutedInk, FovBuf);
                PY = LensCard.Bottom() + InspectorMetrics::SectionGap;

                // Quick controls (1 / 5 on: Tripod, Depth of field, Vignette, Location lag, Rotation lag)
                const std::array<InspectorQuickSwitchSpec, 5u> Quick = {{
                    { "Tripod",         InspectorSwitchSymbol::Tripod,      Instance.TripodMounted,       false },
                    { "Depth of field", InspectorSwitchSymbol::Focus,       Instance.DepthOfFieldEnabled, false },
                    { "Vignette",       InspectorSwitchSymbol::Vignette,    Instance.VignetteEnabled,     false },
                    { "Location lag",   InspectorSwitchSymbol::MotionTrack, Instance.LocationLagEnabled,  false },
                    { "Rotation lag",   InspectorSwitchSymbol::Orbit,       Instance.RotationLagEnabled,  false },
                }};
                int32_t Clicked = -1;
                PY = InspectorPrimitives::ConstructQuickSwitchSection(Surface, PageLeftX, PY, InnerWidth, Quick, PageInput, Clicked);
                if (Clicked == 0)      { Instance.TripodMounted       = !Instance.TripodMounted;       OutMutated = true; }
                else if (Clicked == 1) { Instance.DepthOfFieldEnabled = !Instance.DepthOfFieldEnabled; OutMutated = true; }
                else if (Clicked == 2) { Instance.VignetteEnabled     = !Instance.VignetteEnabled;     OutMutated = true; }
                else if (Clicked == 3) { Instance.LocationLagEnabled  = !Instance.LocationLagEnabled;  Instance.LagAuthored = true; OutMutated = true; }
                else if (Clicked == 4) { Instance.RotationLagEnabled  = !Instance.RotationLagEnabled;  Instance.LagAuthored = true; OutMutated = true; }

                PY = InspectorPrimitives::ConstructInteractiveTagsCard(
                    Surface, PageLeftX, PY, InnerWidth, Instance.Tags, PageInput, OutMutated);
                PY = InspectorPrimitives::ConstructInteractiveNotesCard(
                    Surface, PageLeftX, PY, InnerWidth, Instance.NoteCards, Entry.AuthorNotes, PageInput, OutMutated);
                return PY;
            }

            // ── TAB 2: COMPONENTS (Camera Settings + Post Process + stacked camera effects) ──
            if (LogicalPage == 1u)
            {
                struct CompRow
                {
                    OutlinerSlotToken Token;
                    std::string       Title;
                    std::string       Summary;
                    const char*       ScopeBadge;
                    bool              Visible;
                    bool              Removable;
                    ColorRgba         Accent;
                };
                std::vector<CompRow> Rows {};
                OutlinerSlotToken SharedPostToken {};
                bool HasCamSettings = false;

                for (const OutlinerRecordEntry& Cand : Outliner.QueryEntries())
                {
                    if (Cand.EnclosingToken == CameraToken && Cand.Category != ConstructSlotCategory::Folder)
                    {
                        if (Cand.DomainTag == "env:camera-settings" || Cand.Title == "Camera Settings") HasCamSettings = true;
                        Rows.push_back({
                            Cand.Token, Cand.Title, FormatComponentLayerSummary(Cand, Instances),
                            "This camera", Cand.VisibilityEnabled, Cand.DomainTag != "env:camera-settings",
                            ResolveComponentAccent(Cand.DomainTag)
                        });
                    }
                    else if (Cand.DomainTag == "env:post-process" || Cand.Title == "Post Process")
                    {
                        SharedPostToken = Cand.Token;
                    }
                }
                if (!HasCamSettings)
                {
                    Rows.insert(Rows.begin(), CompRow{
                        OutlinerSlotToken{}, "Camera Settings", "PBR \xC2\xB7 Medium \xC2\xB7 100 %",
                        "This camera", true, false, ColorRgba{ 120u, 214u, 168u, 255u }
                    });
                }
                Rows.push_back(CompRow{
                    SharedPostToken, "Post Process", "Post processing",
                    "All cameras", true, false, ColorRgba{ 196u, 148u, 240u, 255u }
                });

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { PageLeftX + 2.0f, PY + 6.0f }, 12.6f, ColorRgba{ 236u, 238u, 240u, 255u }, "Components");
                char CountStr[32]{};
                std::snprintf(CountStr, sizeof(CountStr), "%zu on this camera", Rows.size());
                const float CW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.2f, CountStr);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { PageLeftX + InnerWidth - 36.0f - CW, PY + 8.0f }, 10.2f, InspectorMetrics::DimInk, CountStr);

                const Rectangle2D CloseBtn { PageLeftX + InnerWidth - 28.0f, PY + 1.0f, 26.0f, 26.0f };
                Surface.FillRectangle(CloseBtn, ColorRgba{ 24u, 25u, 27u, 255u }, 8.0f);
                Surface.StrokeRectangle(CloseBtn, ColorRgba{ 255u, 255u, 255u, 18u }, 8.0f, 1.0f);
                const Point2D XC = CloseBtn.Center();
                Surface.StrokeLine({ XC.X - 3.5f, XC.Y - 3.5f }, { XC.X + 3.5f, XC.Y + 3.5f }, InspectorMetrics::MutedInk, 1.3f);
                Surface.StrokeLine({ XC.X + 3.5f, XC.Y - 3.5f }, { XC.X - 3.5f, XC.Y + 3.5f }, InspectorMetrics::MutedInk, 1.3f);
                PY += 36.0f;

                OutlinerSlotToken PendingSelect {};
                OutlinerSlotToken PendingRemove {};
                bool SpawnCamSettings = false;
                bool SpawnPostProcess = false;

                for (const auto& R : Rows)
                {
                    const Rectangle2D Card { PageLeftX, PY, InnerWidth, 62.0f };
                    const bool Hov = Card.Contains(Cursor);
                    Surface.FillRectangle(Card, Hov ? ColorRgba{ 30u, 32u, 35u, 255u } : ColorRgba{ 24u, 25u, 27u, 255u }, 14.0f);
                    Surface.StrokeRectangle(Card, ColorRgba{ 255u, 255u, 255u, 18u }, 14.0f, 1.0f);

                    // Left icon badge
                    const Point2D IC { Card.X + 26.0f, Card.Center().Y };
                    Surface.FillCircle(IC, 11.0f, ColorRgba{ 34u, 36u, 40u, 255u });
                    Surface.StrokeCircle(IC, 6.2f, R.Accent, 1.4f);

                    const bool CanRemove = R.Removable && R.Token.Valid();
                    const Rectangle2D RemoveBtn { Card.Right() - 52.0f, Card.Center().Y - 10.0f, 20.0f, 20.0f };
                    const bool RemoveHov = CanRemove && RemoveBtn.Contains(Cursor);

                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { Card.X + 46.0f, Card.Y + 13.0f }, 12.6f, ColorRgba{ 240u, 242u, 244u, 255u }, R.Title.c_str());
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Card.X + 46.0f, Card.Y + 33.0f }, 10.2f, InspectorMetrics::MutedInk, R.Summary.c_str());

                    const float RightOffset = CanRemove ? 58.0f : 32.0f;
                    const float SW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.2f, R.ScopeBadge);
                    const Rectangle2D ScopePill { Card.Right() - RightOffset - SW - 14.0f, Card.Center().Y - 10.0f, SW + 14.0f, 20.0f };
                    Surface.FillRectangle(ScopePill, ColorRgba{ 33u, 35u, 38u, 255u }, 10.0f);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ScopePill.X + 7.0f, ScopePill.Y + 4.5f }, 9.2f, InspectorMetrics::MutedInk, R.ScopeBadge);

                    if (CanRemove)
                    {
                        Surface.FillRectangle(RemoveBtn, RemoveHov ? ColorRgba{ 68u, 42u, 42u, 255u } : ColorRgba{ 36u, 38u, 42u, 255u }, 6.0f);
                        const Point2D RC = RemoveBtn.Center();
                        const ColorRgba XInk = RemoveHov ? ColorRgba{ 255u, 180u, 180u, 255u } : InspectorMetrics::MutedInk;
                        Surface.StrokeLine({ RC.X - 3.0f, RC.Y - 3.0f }, { RC.X + 3.0f, RC.Y + 3.0f }, XInk, 1.25f);
                        Surface.StrokeLine({ RC.X + 3.0f, RC.Y - 3.0f }, { RC.X - 3.0f, RC.Y + 3.0f }, XInk, 1.25f);
                    }

                    const Point2D Chev { Card.Right() - 16.0f, Card.Center().Y };
                    Surface.StrokeLine({ Chev.X - 2.5f, Chev.Y - 4.5f }, { Chev.X + 2.5f, Chev.Y }, ColorRgba{ 214u, 218u, 224u, 235u }, 1.4f);
                    Surface.StrokeLine({ Chev.X + 2.5f, Chev.Y }, { Chev.X - 2.5f, Chev.Y + 4.5f }, ColorRgba{ 214u, 218u, 224u, 235u }, 1.4f);

                    if (Hov && PageInput.PrimaryPointer.Pressed)
                    {
                        if (RemoveHov) PendingRemove = R.Token;
                        else if (R.Token.Valid()) PendingSelect = R.Token;
                        else if (R.Title == "Camera Settings") SpawnCamSettings = true;
                        else if (R.Title == "Post Process") SpawnPostProcess = true;
                    }
                    PY = Card.Bottom() + 10.0f;
                }

                PY = InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, PageLeftX + 2.0f, PY + 4.0f, InnerWidth - 4.0f, 10.8f, 16.0f, InspectorMetrics::MutedInk,
                    "Open a component to edit it here, live. Post Process is shared by every camera.");
                PY += 14.0f;

                // "+ Add component" button for stacking Lens Flare / Motion Blur / Exposure directly
                const Rectangle2D AddBtn { PageLeftX, PY, InnerWidth, 32.0f };
                const bool AddHov = AddBtn.Contains(Cursor);
                Surface.FillRectangle(AddBtn, AddHov ? ColorRgba{ 32u, 34u, 38u, 255u } : ColorRgba{ 24u, 25u, 27u, 255u }, 12.0f);
                Surface.StrokeRectangle(AddBtn, ColorRgba{ 255u, 255u, 255u, 18u }, 12.0f, 1.0f);
                const char* AddLbl = AddComponentDrawerOpen ? "Close component picker" : "+ Stack optical effect";
                const float ALW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.8f, AddLbl);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { AddBtn.Center().X - ALW * 0.5f, AddBtn.Y + 8.5f }, 10.8f, InspectorMetrics::MutedInk, AddLbl);
                if (AddHov && PageInput.PrimaryPointer.Pressed) AddComponentDrawerOpen = !AddComponentDrawerOpen;
                PY = AddBtn.Bottom() + 10.0f;

                std::string_view PendingAttachTag {};
                if (AddComponentDrawerOpen)
                {
                    for (std::size_t I = 2u; I < AttachableCameraComponents.size(); ++I)
                    {
                        const auto& Spec = AttachableCameraComponents[I];
                        const Rectangle2D Opt { PageLeftX, PY, InnerWidth, 36.0f };
                        const bool OptHov = Opt.Contains(Cursor);
                        Surface.FillRectangle(Opt, OptHov ? ColorRgba{ 34u, 36u, 42u, 255u } : ColorRgba{ 22u, 23u, 25u, 255u }, 10.0f);
                        Surface.StrokeRectangle(Opt, ColorRgba{ 255u, 255u, 255u, 14u }, 10.0f, 1.0f);
                        Surface.FillCircle({ Opt.X + 14.0f, Opt.Center().Y }, 4.0f, Spec.AccentColor);
                        WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { Opt.X + 26.0f, Opt.Y + 11.0f }, 11.0f, InspectorMetrics::HeadingInk, Spec.Title);
                        if (OptHov && PageInput.PrimaryPointer.Pressed) PendingAttachTag = Spec.DomainTag;
                        PY = Opt.Bottom() + 6.0f;
                    }
                }

                if (SpawnCamSettings)
                {
                    const OutlinerSlotToken NewTok = AttachCameraComponent(Outliner, Instances, Scene, CameraToken, "env:camera-settings");
                    if (NewTok.Valid()) { Outliner.SelectSingle(NewTok); OutMutated = true; }
                }
                else if (SpawnPostProcess)
                {
                    const OutlinerSlotToken NewTok = AttachCameraComponent(Outliner, Instances, Scene, CameraToken, "env:post-process");
                    if (NewTok.Valid()) { Outliner.SelectSingle(NewTok); OutMutated = true; }
                }
                else if (!PendingAttachTag.empty())
                {
                    const OutlinerSlotToken NewTok = AttachCameraComponent(Outliner, Instances, Scene, CameraToken, PendingAttachTag);
                    if (NewTok.Valid()) { AddComponentDrawerOpen = false; OutMutated = true; }
                }
                else if (PendingRemove.Valid())
                {
                    Instances.EraseEntry(PendingRemove);
                    (void)Outliner.DeleteSlot(PendingRemove);
                    OutMutated = true;
                }
                else if (PendingSelect.Valid())
                {
                    Outliner.SelectSingle(PendingSelect);
                }

                return PY + InspectorMetrics::SectionGap;
            }

            // ── TAB 3 (Scene / Cine Camera only): MOUNT (Mount + Position + angle) ──
            if (LogicalPage == 2u)
            {
                const bool Floating = !Instance.TripodMounted;
                const float MountCardH = Floating ? 554.0f : 482.0f;
                const Rectangle2D MountCard { PageLeftX, PY, InnerWidth, MountCardH };
                InspectorPrimitives::ConstructSectionSurface(Surface, MountCard, "Mount");

                const Rectangle2D Hero { BodyX, MountCard.Y + 62.0f, BodyW, 196.0f };
                Surface.FillRectangle(Hero, ColorRgba{ 19u, 21u, 25u, 255u }, 14.0f);
                Surface.StrokeRectangle(Hero, ColorRgba{ 255u, 255u, 255u, 16u }, 14.0f, 1.0f);
                ConstructMountPicture(Surface, Hero, Floating, Instance.MountHeightMeters, false);

                const char* HeroTitle = Floating ? "B \xC2\xB7 Floating" : "A \xC2\xB7 On tripod";
                const char* HeroSub   = Floating
                    ? "A moving camera \xC2\xB7 crane, rig, drone or handheld"
                    : "A fixed camera \xC2\xB7 the tripod's legs extend to the camera's height";
                const float HTW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 13.5f, HeroTitle);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { Hero.Center().X - HTW * 0.5f, Hero.Bottom() - 48.0f }, 13.5f, ColorRgba{ 246u, 246u, 246u, 255u }, HeroTitle);
                (void)InspectorPrimitives::ConstructWrappedParagraph(Surface, Hero.X + 14.0f, Hero.Bottom() - 30.0f, Hero.Width - 28.0f, 9.6f, 12.6f, InspectorMetrics::MutedInk, HeroSub);

                // Two choice cards: A On tripod | B Floating
                const float Gap = 8.0f;
                const float CW  = (BodyW - Gap) * 0.5f;
                const float ChoiceY = Hero.Bottom() + 10.0f;
                for (int M = 0; M < 2; ++M)
                {
                    const bool CardFloat = (M == 1);
                    const bool Sel       = (CardFloat == Floating);
                    const Rectangle2D CBox { BodyX + static_cast<float>(M) * (CW + Gap), ChoiceY, CW, 82.0f };
                    Surface.FillRectangle(CBox, ColorRgba{ 26u, 27u, 30u, 255u }, 12.0f);
                    Surface.StrokeRectangle(CBox, Sel ? ColorRgba{ 222u, 226u, 232u, 215u } : ColorRgba{ 255u, 255u, 255u, 18u }, 12.0f, Sel ? 1.3f : 1.0f);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { CBox.X + 8.0f, CBox.Y + 6.0f }, 9.2f, Sel ? ColorRgba{ 235u, 86u, 78u, 255u } : InspectorMetrics::DimInk, M == 0 ? "A" : "B");
                    ConstructMountPicture(Surface, { CBox.X + 12.0f, CBox.Y + 12.0f, CBox.Width - 24.0f, 48.0f }, CardFloat, CardFloat ? 2.2f : 1.3f, true);
                    const char* MName = (M == 0) ? "On tripod" : "Floating";
                    const float MNW   = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.0f, MName);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { CBox.Center().X - MNW * 0.5f, CBox.Bottom() - 18.0f }, 10.0f, Sel ? ColorRgba{ 242u, 242u, 242u, 255u } : InspectorMetrics::MutedInk, MName);
                    if (CBox.Contains(Cursor) && PageInput.PrimaryPointer.Pressed && !Sel)
                    {
                        Instance.TripodMounted = (M == 0);
                        if (Instance.TripodMounted && Instance.MountHeightMeters > 2.2f) Instance.MountHeightMeters = 2.2f;
                        Instance.MountPositionMeters.Y = Instance.MountHeightMeters;
                        OutMutated = true;
                    }
                }

                float MY = ChoiceY + 96.0f;
                bool HChanged = false;
                MY = InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, MY, BodyW, 8430u, Floating ? "Height" : "Tripod height", "m", "%.2g",
                    Floating ? 0.1f : 0.4f, Floating ? 20.0f : 2.2f, Instance.MountHeightMeters, ActiveDragId, PageInput, HChanged);
                if (HChanged)
                {
                    Instance.MountPositionMeters.Y = Instance.MountHeightMeters;
                    Entry.PositionZ                = Instance.MountHeightMeters;
                    OutMutated = true;
                }
                if (Floating)
                {
                    bool RChanged = false;
                    MY = InspectorPrimitives::ConstructScalarFieldRow(
                        Surface, BodyX, MY, BodyW, 8431u, "Roll", "\xC2\xB0", "%.0f", -45.0f, 45.0f, Instance.CameraRollDegrees, ActiveDragId, PageInput, RChanged);
                    if (RChanged)
                    {
                        Instance.MountAngleDegrees.Z = Instance.CameraRollDegrees;
                        Entry.RotationX              = Instance.CameraRollDegrees;
                        OutMutated = true;
                        SyncCameraOptics();
                    }
                }

                char MountNote[160]{};
                if (Floating)
                {
                    std::snprintf(MountNote, sizeof(MountNote), "No tripod: the camera floats at its height, with a drop line to a ring on the ground under it, ready to move.");
                }
                else
                {
                    std::snprintf(MountNote, sizeof(MountNote), "The tripod follows the camera: its legs extend to %.2f m and its feet stay on the ground (0.4\xE2\x80\x93" "2.2 m).", Instance.MountHeightMeters);
                }
                (void)InspectorPrimitives::ConstructWrappedParagraph(Surface, BodyX, MY + 2.0f, BodyW, 10.6f, 15.2f, InspectorMetrics::MutedInk, MountNote);
                PY = MountCard.Bottom() + InspectorMetrics::SectionGap;

                // Card 2: Position + angle
                const Rectangle2D PosCard { PageLeftX, PY, InnerWidth, 454.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, PosCard, "Position + angle");

                char HVal[16]{};
                std::snprintf(HVal, sizeof(HVal), "%.2f", Instance.MountHeightMeters);
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, PosCard.Y + 62.0f, HVal, "m high", nullptr, 36.0f);
                WorkspaceAppearance::ConstructWeightedText(
                    Surface, FontWeightClass::Regular, { BodyX, PosCard.Y + 114.0f }, 11.2f, InspectorMetrics::MutedInk,
                    Instance.MountPositionCustom ? "Placed by hand" : "On its arc in front of the Showcase");

                float TY = PosCard.Y + 146.0f;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY }, 12.0f, ColorRgba{ 234u, 236u, 238u, 255u }, "Camera");
                const char* SpaceTag = Instance.AimAtShowcase ? "AIMED AT SHOWCASE" : "WORLD SPACE";
                const float STW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.6f, SpaceTag);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - STW, TY + 13.0f }, 8.6f, InspectorMetrics::DimInk, SpaceTag);
                TY += 34.0f;

                const float LabelW  = 66.0f;
                const float CellGap = 5.0f;
                const float CellW   = (BodyW - LabelW - CellGap * 2.0f) / 3.0f;
                const std::array<const char*, 3u> AxNames = {{ "X", "Y", "Z" }};
                const std::array<ColorRgba, 3u>   AxInks  = {{
                    ColorRgba{ 214u, 128u, 118u, 255u },
                    ColorRgba{ 148u, 192u, 146u, 255u },
                    ColorRgba{ 132u, 168u, 214u, 255u },
                }};
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY }, 8.8f, InspectorMetrics::DimInk, "Component");
                for (uint32_t A = 0u; A < 3u; ++A)
                {
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + LabelW + static_cast<float>(A) * (CellW + CellGap) + CellW * 0.5f - 3.5f, TY }, 9.4f, AxInks[A], AxNames[A]);
                }
                TY += 20.0f;

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY + 1.0f }, 10.0f, ColorRgba{ 226u, 228u, 230u, 255u }, "Camera");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY + 12.5f }, 10.0f, ColorRgba{ 226u, 228u, 230u, 255u }, "Position");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY + 24.5f }, 8.2f, InspectorMetrics::DimInk, "m \xC2\xB7 y height");
                bool PosEdit = false;
                ConstructCompactCamNumberCell(Surface, { BodyX + LabelW + 0.0f * (CellW + CellGap), TY + 3.0f, CellW, 30.0f }, 8432u, -200.0f, 200.0f, 0.1f, "%.1f", Instance.MountPositionMeters.X, ActiveDragId, PageInput, PosEdit);
                ConstructCompactCamNumberCell(Surface, { BodyX + LabelW + 1.0f * (CellW + CellGap), TY + 3.0f, CellW, 30.0f }, 8433u,    0.1f,  20.0f, 0.05f,"%.1f", Instance.MountPositionMeters.Y, ActiveDragId, PageInput, PosEdit);
                ConstructCompactCamNumberCell(Surface, { BodyX + LabelW + 2.0f * (CellW + CellGap), TY + 3.0f, CellW, 30.0f }, 8434u, -200.0f, 200.0f, 0.1f, "%.1f", Instance.MountPositionMeters.Z, ActiveDragId, PageInput, PosEdit);
                if (PosEdit)
                {
                    Instance.MountHeightMeters   = Instance.MountPositionMeters.Y;
                    Instance.MountPositionCustom = true;
                    Entry.PositionX              = Instance.MountPositionMeters.X;
                    Entry.PositionY              = -Instance.MountPositionMeters.Z;
                    Entry.PositionZ              = Instance.MountPositionMeters.Y;
                    OutMutated                   = true;
                }
                TY += 42.0f;

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY + 3.0f }, 10.0f, ColorRgba{ 226u, 228u, 230u, 255u }, "Camera Angle");
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY + 16.5f }, 8.2f, InspectorMetrics::DimInk, "\xC2\xB0 tilt pan roll");
                bool AngEdit = false;
                ConstructCompactCamNumberCell(Surface, { BodyX + LabelW + 0.0f * (CellW + CellGap), TY, CellW, 30.0f }, 8435u, -360.0f, 360.0f, 0.5f, "%.0f", Instance.MountAngleDegrees.X, ActiveDragId, PageInput, AngEdit);
                ConstructCompactCamNumberCell(Surface, { BodyX + LabelW + 1.0f * (CellW + CellGap), TY, CellW, 30.0f }, 8436u, -360.0f, 360.0f, 0.5f, "%.0f", Instance.MountAngleDegrees.Y, ActiveDragId, PageInput, AngEdit);
                ConstructCompactCamNumberCell(Surface, { BodyX + LabelW + 2.0f * (CellW + CellGap), TY, CellW, 30.0f }, 8437u,  -45.0f,  45.0f, 0.5f, "%.0f", Instance.MountAngleDegrees.Z, ActiveDragId, PageInput, AngEdit);
                if (AngEdit)
                {
                    Instance.CameraRollDegrees = Instance.MountAngleDegrees.Z;
                    Instance.MountAngleCustom  = true;
                    Entry.RotationY            = Instance.MountAngleDegrees.X;
                    Entry.RotationZ            = Instance.MountAngleDegrees.Y;
                    Entry.RotationX            = Instance.MountAngleDegrees.Z;
                    OutMutated                 = true;
                    SyncCameraOptics();
                }
                TY += 40.0f;

                // Reset Position / Reset Angle pills
                const float BtnGap = 8.0f;
                const float BtnW   = (BodyW - BtnGap) * 0.5f;
                for (int B = 0; B < 2; ++B)
                {
                    const Rectangle2D RB { BodyX + static_cast<float>(B) * (BtnW + BtnGap), TY, BtnW, 28.0f };
                    const char* Lbl = (B == 0) ? "Camera Position" : "Camera Angle";
                    Surface.FillRectangle(RB, RB.Contains(Cursor) ? ColorRgba{ 34u, 36u, 38u, 255u } : ColorRgba{ 25u, 26u, 28u, 255u }, 14.0f);
                    Surface.StrokeRectangle(RB, ColorRgba{ 255u, 255u, 255u, 18u }, 14.0f, 1.0f);
                    const float LW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 9.6f, Lbl);
                    const float SX = RB.Center().X - (LW + 13.0f) * 0.5f;
                    ConstructResetArrowCam(Surface, { SX + 4.0f, RB.Center().Y }, ColorRgba{ 216u, 220u, 224u, 255u });
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { SX + 13.0f, RB.Y + 8.0f }, 9.6f, ColorRgba{ 226u, 228u, 230u, 255u }, Lbl);
                    if (RB.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
                    {
                        if (B == 0) { Instance.MountPositionMeters = { -2.5f, 1.3f, 1.7f }; Instance.MountHeightMeters = 1.3f; Instance.MountPositionCustom = false; }
                        else        { Instance.MountAngleDegrees   = { -8.0f, -34.0f, 0.0f }; Instance.CameraRollDegrees = 0.0f; Instance.MountAngleCustom = false; Instance.AimAtShowcase = true; }
                        OutMutated = true;
                    }
                }
                TY += 36.0f;
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, TY }, 9.5f, InspectorMetrics::DimInk, "Type or drag values \xC2\xB7 Shift for precision.");
                TY += 24.0f;

                TY = InspectorPrimitives::ConstructToggleFieldRow(Surface, BodyX, TY, BodyW, "Aim at Showcase", Instance.AimAtShowcase, PageInput, OutMutated);

                const Rectangle2D ArcBtn { BodyX, TY + 2.0f, 118.0f, 28.0f };
                Surface.FillRectangle(ArcBtn, ColorRgba{ 24u, 25u, 27u, 255u }, 14.0f);
                Surface.StrokeRectangle(ArcBtn, ColorRgba{ 255u, 255u, 255u, 16u }, 14.0f, 1.0f);
                ConstructResetArrowCam(Surface, { ArcBtn.X + 16.0f, ArcBtn.Center().Y }, InspectorMetrics::MutedInk);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { ArcBtn.X + 27.0f, ArcBtn.Y + 8.0f }, 10.0f, InspectorMetrics::MutedInk, "Back on its arc");
                if (ArcBtn.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
                {
                    Instance.MountPositionMeters = { -2.5f, 1.3f, 1.7f };
                    Instance.MountHeightMeters   = 1.3f;
                    Instance.MountAngleDegrees   = { -8.0f, -34.0f, 0.0f };
                    Instance.CameraRollDegrees   = 0.0f;
                    Instance.AimAtShowcase       = true;
                    Instance.MountPositionCustom = false;
                    Instance.MountAngleCustom    = false;
                    OutMutated                   = true;
                }
                return PosCard.Bottom() + InspectorMetrics::SectionGap;
            }

            // ── TAB 4: FOCUS (Card 1 Aperture study + Card 2 Subject plane + sharpness) ──
            if (LogicalPage == 3u)
            {
                // Card 1: Aperture study
                const Rectangle2D ApCard { PageLeftX, PY, InnerWidth, 468.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, ApCard, "Aperture study");

                char ApBuf[24]{};
                std::snprintf(ApBuf, sizeof(ApBuf), "f / %.1f", Instance.ApertureFStop);
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, ApCard.Y + 62.0f, ApBuf, "", nullptr, 36.0f);
                (void)InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, BodyX, ApCard.Y + 114.0f, BodyW, 11.0f, 16.0f, InspectorMetrics::MutedInk,
                    "Entrance pupil and acceptable-sharpness limits update together. No renderer exposure or blur is changed.");

                const Point2D IrisC { ApCard.Center().X, ApCard.Y + 258.0f };
                const float OuterR = 54.0f;
                const float InnerR = std::clamp(34.0f / std::max(1.2f, Instance.ApertureFStop), 7.0f, 34.0f);
                Surface.FillCircle(IrisC, OuterR, ColorRgba{ 58u, 58u, 64u, 255u });
                Surface.StrokeCircle(IrisC, OuterR + 6.0f, ColorRgba{ 255u, 255u, 255u, 36u }, 1.0f);
                for (int B = 0; B < 8; ++B)
                {
                    const float A = static_cast<float>(B) * Frontier::Constants::QuarterPiFloat;
                    Surface.StrokeLine(
                        { IrisC.X + std::cos(A) * InnerR, IrisC.Y + std::sin(A) * InnerR },
                        { IrisC.X + std::cos(A + 0.55f) * OuterR, IrisC.Y + std::sin(A + 0.55f) * OuterR },
                        ColorRgba{ 118u, 118u, 130u, 165u }, 1.1f);
                }
                Surface.FillCircle(IrisC, InnerR, ColorRgba{ 16u, 16u, 20u, 255u });
                Surface.StrokeCircle(IrisC, InnerR, ColorRgba{ 182u, 182u, 205u, 195u }, 1.2f);
                Surface.FillCircle(IrisC, 1.5f, ColorRgba{ 225u, 225u, 232u, 220u });

                bool ApChanged = false;
                float FY = InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, ApCard.Y + 344.0f, BodyW, 8410u, "Aperture", "f/", "%.2g", 1.4f, 16.0f, Instance.ApertureFStop, ActiveDragId, PageInput, ApChanged);
                if (ApChanged) { OutMutated = true; SyncCameraOptics(); }

                char PupBuf[64]{};
                std::snprintf(PupBuf, sizeof(PupBuf), "Pupil diameter %.1f mm", FocalMm / std::max(1.0f, Instance.ApertureFStop));
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, FY + 2.0f }, 11.2f, InspectorMetrics::MutedInk, PupBuf);
                PY = ApCard.Bottom() + InspectorMetrics::SectionGap;

                // Card 2: Subject plane + sharpness (interactive log-scale DepthOfField ruler!)
                const Rectangle2D SubjCard { PageLeftX, PY, InnerWidth, 408.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, SubjCard, "Subject plane + sharpness");

                char DistStr[16]{};
                std::snprintf(DistStr, sizeof(DistStr), "%.1f", SubjM);
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, SubjCard.Y + 62.0f, DistStr, "m", nullptr, 36.0f);
                (void)InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, BodyX, SubjCard.Y + 114.0f, BodyW, 11.0f, 16.0f, InspectorMetrics::MutedInk,
                    "Drag the subject plane. Thin-lens diagnostic \xC2\xB7 circle of confusion 0.03 mm.");

                // Log-scale [0.5 .. 100 m] DoF bar
                const Rectangle2D Ruler { BodyX, SubjCard.Y + 178.0f, BodyW, 56.0f };
                Surface.FillRectangle(Ruler, ColorRgba{ 20u, 22u, 26u, 255u }, 10.0f);
                Surface.StrokeRectangle(Ruler, ColorRgba{ 255u, 255u, 255u, 14u }, 10.0f, 1.0f);

                const float LogMin = std::log10(0.5f), LogMax = std::log10(100.0f);
                auto DistToX = [&](float D) noexcept -> float
                {
                    const float T = std::clamp((std::log10(std::max(0.5f, D)) - LogMin) / (LogMax - LogMin), 0.0f, 1.0f);
                    return Ruler.X + 8.0f + T * (Ruler.Width - 16.0f);
                };

                if (Ruler.Contains(Cursor) && PageInput.PrimaryPointer.Pressed) ActiveDragId = 8412u;
                if (ActiveDragId == 8412u)
                {
                    if (PageInput.PrimaryPointer.Down)
                    {
                        const float T = std::clamp((Cursor.X - (Ruler.X + 8.0f)) / std::max(1.0f, Ruler.Width - 16.0f), 0.0f, 1.0f);
                        const float NextD = std::clamp(std::round(std::pow(10.0f, LogMin + T * (LogMax - LogMin)) * 10.0f) * 0.1f, 0.5f, 100.0f);
                        if (std::fabs(NextD - Instance.FocusDistanceMeters) > 0.05f)
                        {
                            Instance.FocusDistanceMeters = NextD;
                            OutMutated = true;
                            SyncCameraOptics();
                        }
                    }
                    else
                    {
                        ActiveDragId = 0u;
                    }
                }

                const float NearM = (HyperM * SubjM) / (HyperM + std::max(0.0f, SubjM - FocalM));
                const bool  InfFar = (SubjM >= HyperM);
                const float FarM  = InfFar ? 100.0f : ((HyperM * SubjM) / std::max(0.05f, HyperM - (SubjM - FocalM)));
                const float NearX = DistToX(NearM);
                const float FarX  = DistToX(FarM);
                const float SubjX = DistToX(SubjM);

                Surface.FillRectangle({ NearX, Ruler.Y + 2.0f, std::max(2.0f, FarX - NearX), Ruler.Height - 4.0f }, ColorRgba{ 118u, 152u, 196u, 52u }, 4.0f);
                InspectorPrimitives::ConstructDashedSegment(Surface, { NearX, Ruler.Y + 2.0f }, { NearX, Ruler.Bottom() - 2.0f }, ColorRgba{ 164u, 192u, 224u, 145u }, 2.5f, 2.5f, 1.0f);
                if (!InfFar)
                {
                    InspectorPrimitives::ConstructDashedSegment(Surface, { FarX, Ruler.Y + 2.0f }, { FarX, Ruler.Bottom() - 2.0f }, ColorRgba{ 164u, 192u, 224u, 145u }, 2.5f, 2.5f, 1.0f);
                }
                for (int K = 0; K < 15; ++K)
                {
                    const float TX = Ruler.X + 14.0f + static_cast<float>(K) * ((Ruler.Width - 28.0f) / 14.0f);
                    Surface.StrokeLine({ TX, Ruler.Y + 14.0f }, { TX, Ruler.Bottom() - 14.0f }, ColorRgba{ 255u, 255u, 255u, 20u }, 1.0f);
                }
                Surface.StrokeLine({ SubjX, Ruler.Y - 4.0f }, { SubjX, Ruler.Bottom() + 2.0f }, ColorRgba{ 238u, 242u, 248u, 235u }, 1.3f);
                Surface.StrokeCircle({ SubjX, Ruler.Center().Y }, 5.0f, ColorRgba{ 238u, 242u, 248u, 235u }, 1.2f);
                Surface.FillCircle({ SubjX, Ruler.Center().Y }, 1.8f, ColorRgba{ 238u, 242u, 248u, 255u });

                static constexpr std::array<std::pair<float, const char*>, 5u> Ticks = {{
                    { 1.0f, "1 m" }, { 3.0f, "3 m" }, { 10.0f, "10 m" }, { 30.0f, "30 m" }, { 100.0f, "100 m" }
                }};
                for (const auto& [TD, TL] : Ticks)
                {
                    const float TX = DistToX(TD);
                    const float TW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 8.2f, TL);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { TX - TW * 0.5f, Ruler.Bottom() + 5.0f }, 8.2f, InspectorMetrics::DimInk, TL);
                }
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, Ruler.Bottom() + 19.0f }, 8.0f, InspectorMetrics::DimInk, "DISTANCE \xC2\xB7 LOG SCALE");

                bool DistChanged = false;
                float DY = InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, SubjCard.Y + 286.0f, BodyW, 8411u, "Subject Distance", "m", "%.2g", 0.5f, 100.0f, Instance.FocusDistanceMeters, ActiveDragId, PageInput, DistChanged);
                if (DistChanged) { OutMutated = true; SyncCameraOptics(); }

                char NearFarBuf[72]{};
                if (InfFar) std::snprintf(NearFarBuf, sizeof(NearFarBuf), "Near %.1f m / far infinity", NearM);
                else        std::snprintf(NearFarBuf, sizeof(NearFarBuf), "Near %.1f m / far %.1f m", NearM, FarM);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, DY + 2.0f }, 11.2f, InspectorMetrics::MutedInk, NearFarBuf);
                return SubjCard.Bottom() + InspectorMetrics::SectionGap;
            }

            // ── TAB 5: BODY (Camera body + Sensor crop & nested SensorFormats diagram) ──
            if (LogicalPage == 4u)
            {
                UpdateCameraBodySurface(Instance.RigPresetIndex);
                const Rectangle2D BodyCard { PageLeftX, PY, InnerWidth, 406.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, BodyCard, "Camera body");

                const Rectangle2D Hero { BodyX, BodyCard.Y + 62.0f, BodyW, 220.0f };
                BodyPreview.Present(Surface, Hero, 14.0f, { 255u, 255u, 255u, 255u }, InspectorPreviewFitMode::Cover);
                Surface.StrokeRectangle(Hero, ColorRgba{ 255u, 255u, 255u, 16u }, 14.0f, 1.0f);

                static constexpr std::array<const char*, 3u> HeroTitles = {{ "A \xC2\xB7 Film", "B \xC2\xB7 Digital", "C \xC2\xB7 Mirrorless" }};
                static constexpr std::array<const char*, 3u> HeroSubs   = {{ "35 mm cinema \xC2\xB7 prime lens", "Digital cinema \xC2\xB7 matte box", "Stills body \xC2\xB7 zoom lens" }};
                const uint32_t Preset = std::min(Instance.RigPresetIndex, 2u);
                const float HTW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Medium, 14.0f, HeroTitles[Preset]);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { Hero.Center().X - HTW * 0.5f, Hero.Bottom() - 44.0f }, 14.0f, ColorRgba{ 246u, 246u, 246u, 255u }, HeroTitles[Preset]);
                const float HSW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.4f, HeroSubs[Preset]);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { Hero.Center().X - HSW * 0.5f, Hero.Bottom() - 24.0f }, 10.4f, InspectorMetrics::MutedInk, HeroSubs[Preset]);

                static constexpr std::array<const char*, 3u> TileCodes = {{ "A", "B", "C" }};
                static constexpr std::array<const char*, 3u> TileNames = {{ "Film", "Digital", "Mirrorless" }};
                const float Gap = 8.0f;
                const float TW  = std::floor((BodyW - Gap * 2.0f) / 3.0f);
                for (uint32_t I = 0u; I < 3u; ++I)
                {
                    const Rectangle2D T { BodyX + static_cast<float>(I) * (TW + Gap), Hero.Bottom() + 10.0f, TW, 84.0f };
                    const bool Sel = (Preset == I);
                    Surface.FillRectangle(T, ColorRgba{ 30u, 31u, 34u, 255u }, 12.0f);
                    Surface.StrokeRectangle(T, Sel ? ColorRgba{ 216u, 220u, 228u, 215u } : ColorRgba{ 255u, 255u, 255u, 18u }, 12.0f, Sel ? 1.3f : 1.0f);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { T.X + 7.0f, T.Y + 6.0f }, 9.2f, Sel ? ColorRgba{ 235u, 86u, 78u, 255u } : InspectorMetrics::DimInk, TileCodes[I]);
                    Surface.FillRectangle({ T.Center().X - 10.0f, T.Y + 29.0f, 22.0f, 15.0f }, ColorRgba{ 68u, 74u, 88u, 255u }, 3.5f);
                    if (I == 0u)
                    {
                        Surface.StrokeCircle({ T.Center().X - 4.0f, T.Y + 24.5f }, 4.2f, ColorRgba{ 168u, 174u, 186u, 230u }, 1.3f);
                        Surface.StrokeCircle({ T.Center().X + 5.0f, T.Y + 24.5f }, 4.2f, ColorRgba{ 168u, 174u, 186u, 230u }, 1.3f);
                    }
                    else if (I == 1u)
                    {
                        Surface.FillRectangle({ T.Center().X - 16.0f, T.Y + 30.0f, 6.0f, 13.0f }, ColorRgba{ 44u, 48u, 58u, 255u }, 1.5f);
                    }
                    else
                    {
                        Surface.FillRectangle({ T.Center().X - 3.0f, T.Y + 25.0f, 9.0f, 4.0f }, ColorRgba{ 82u, 88u, 102u, 255u }, 1.5f);
                    }
                    Surface.FillCircle({ T.Center().X - 5.0f, T.Y + 37.5f }, 6.5f, ColorRgba{ 24u, 32u, 48u, 255u });
                    Surface.StrokeCircle({ T.Center().X - 5.0f, T.Y + 37.5f }, 6.5f, ColorRgba{ 186u, 152u, 84u, 195u }, 1.1f);
                    const float NW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 10.0f, TileNames[I]);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { T.Center().X - NW * 0.5f, T.Bottom() - 18.0f }, 10.0f, Sel ? ColorRgba{ 242u, 242u, 242u, 255u } : InspectorMetrics::MutedInk, TileNames[I]);
                    if (T.Contains(Cursor) && PageInput.PrimaryPointer.Pressed) { Instance.RigPresetIndex = I; OutMutated = true; }
                }
                PY = BodyCard.Bottom() + InspectorMetrics::SectionGap;

                // Card 2: Sensor (1.00 × crop + nested SensorFormats gate diagram + readouts)
                const Rectangle2D SensCard { PageLeftX, PY, InnerWidth, 518.0f };
                InspectorPrimitives::ConstructSectionSurface(Surface, SensCard, "Sensor");

                struct FormatSpec { const char* Name; float WidthMm; };
                static constexpr std::array<FormatSpec, 5u> Formats = {{
                    { "Medium format", 43.8f },
                    { "Full frame",    36.0f },
                    { "Super 35",      24.89f },
                    { "APS-C",         23.5f },
                    { "Micro 4/3",     17.3f },
                }};
                std::size_t BestFmt = 1u;
                for (std::size_t I = 0u; I < Formats.size(); ++I)
                {
                    if (std::fabs(Formats[I].WidthMm - SensorW) < std::fabs(Formats[BestFmt].WidthMm - SensorW)) BestFmt = I;
                }

                char CropStr[16]{};
                std::snprintf(CropStr, sizeof(CropStr), "%.2f", 36.0f / SensorW);
                (void)InspectorPrimitives::ConstructMetricReadout(Surface, BodyX, SensCard.Y + 62.0f, CropStr, "\xC3\x97 crop", nullptr, 36.0f);

                char CapStr[80]{};
                std::snprintf(CapStr, sizeof(CapStr), "%s \xC2\xB7 %.1f\xC2\xB0 horizontal field", Formats[BestFmt].Name, HFovDeg);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, SensCard.Y + 114.0f }, 11.2f, InspectorMetrics::MutedInk, CapStr);

                // Nested SensorFormats frames (clickable + clipped inside GateBox!)
                const Rectangle2D GateBox { BodyX, SensCard.Y + 144.0f, BodyW, 114.0f };
                Surface.FillRectangle(GateBox, ColorRgba{ 19u, 20u, 22u, 255u }, 10.0f);
                Surface.PushClip(GateBox, true);
                const Point2D GC = GateBox.Center();
                const float ScalePx = (GateBox.Width - 68.0f) / 48.0f;
                for (std::size_t I = 0u; I < Formats.size(); ++I)
                {
                    const float FW = Formats[I].WidthMm * ScalePx;
                    const float FH = (Formats[I].WidthMm / Aspect) * ScalePx;
                    const Rectangle2D FR { GC.X - FW * 0.5f, GC.Y - FH * 0.5f, FW, FH };
                    const bool Active = (I == BestFmt);
                    if (Active) Surface.FillRectangle(FR, ColorRgba{ 216u, 192u, 108u, 24u }, 2.0f);
                    Surface.StrokeRectangle(FR, Active ? ColorRgba{ 222u, 198u, 112u, 220u } : ColorRgba{ 255u, 255u, 255u, 36u }, 2.0f, Active ? 1.4f : 1.0f);
                    if (FR.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
                    {
                        Instance.SensorWidthMm = Formats[I].WidthMm;
                        OutMutated = true;
                        SyncCameraOptics();
                    }
                }
                const float AW = SensorW * ScalePx, AH = SensorH * ScalePx;
                Surface.StrokeCircle(GC, std::hypot(AW, AH) * 0.5f, ColorRgba{ 255u, 255u, 255u, 32u }, 1.0f);
                Surface.StrokeLine({ GC.X - 3.5f, GC.Y }, { GC.X + 3.5f, GC.Y }, ColorRgba{ 222u, 198u, 112u, 210u }, 1.1f);
                Surface.StrokeLine({ GC.X, GC.Y - 3.5f }, { GC.X, GC.Y + 3.5f }, ColorRgba{ 222u, 198u, 112u, 210u }, 1.1f);
                const float FNW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.6f, Formats[BestFmt].Name);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { GC.X - FNW * 0.5f, GC.Y - AH * 0.5f + 3.0f }, 7.6f, ColorRgba{ 222u, 198u, 112u, 210u }, Formats[BestFmt].Name);
                char DimLbl[32]{};
                std::snprintf(DimLbl, sizeof(DimLbl), "%.1f \xC3\x97 %.1f mm", SensorW, SensorH);
                const float DW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 7.6f, DimLbl);
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { GC.X - DW * 0.5f, GC.Y + AH * 0.5f - 10.5f }, 7.6f, ColorRgba{ 222u, 198u, 112u, 225u }, DimLbl);
                Surface.PopClip();
                Surface.StrokeRectangle(GateBox, ColorRgba{ 255u, 255u, 255u, 14u }, 10.0f, 1.0f);

                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, GateBox.Bottom() + 5.0f }, 7.6f, InspectorMetrics::DimInk, "click a frame to use that format \xC2\xB7 dashed: image circle");

                bool SensChanged = false;
                float SY = InspectorPrimitives::ConstructScalarFieldRow(
                    Surface, BodyX, SensCard.Y + 286.0f, BodyW, 8420u, "Sensor Width", "mm", "%.2g", 12.0f, 70.0f, Instance.SensorWidthMm, ActiveDragId, PageInput, SensChanged);
                if (SensChanged) { OutMutated = true; SyncCameraOptics(); }

                const auto DrawReadout = [&](const char* K, const char* V)
                {
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, SY }, 11.0f, InspectorMetrics::MutedInk, K);
                    const float VW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.0f, V);
                    WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - VW, SY }, 11.0f, ColorRgba{ 230u, 232u, 234u, 255u }, V);
                    SY += 27.0f;
                };
                char SHBuf[24]{}, AspBuf[24]{}, HypBuf[24]{};
                std::snprintf(SHBuf,  sizeof(SHBuf),  "%.2f mm", SensorH);
                std::snprintf(AspBuf, sizeof(AspBuf), "%.3f : 1", Aspect);
                std::snprintf(HypBuf, sizeof(HypBuf), "%.1f m",   HyperM);
                DrawReadout("Sensor height",       SHBuf);
                DrawReadout("Aspect",              AspBuf);
                DrawReadout("Hyperfocal distance", HypBuf);

                (void)InspectorPrimitives::ConstructWrappedParagraph(
                    Surface, BodyX, SY + 4.0f, BodyW, 10.6f, 15.2f, InspectorMetrics::MutedInk,
                    "Pinhole renderer: the sensor sets the field of view and depth of field, not exposure.");
                return SensCard.Bottom() + InspectorMetrics::SectionGap;
            }

            // ── TAB 6: RENDER (Render settings + TOGGLES + Render link + §9 Specification controls) ──
            const uint32_t EngIdx = DisplaySettings ? std::min<uint32_t>(DisplaySettings->RenderEngineIndex, 5u) : 1u;
            const Rectangle2D RenCard { PageLeftX, PY, InnerWidth, 684.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, RenCard, "Render settings");
            float RY = RenCard.Y + 68.0f;

            static constexpr std::array<const char*, 6u> EngineLabels = {{
                "0. MatCap Studio", "1. OpenPBR Direct", "2. 3D Surfel GI \xC2\xB7 Low-End",
                "3. RealTime GI \xC2\xB7 CWBVH8 High-End", "4. Path Tracer \xC2\xB7 Realtime", "5. Path Tracer \xC2\xB7 Final Render"
            }};
            static constexpr std::array<const char*, 5u> TierLabels   = {{ "Low", "Medium", "Standard", "High", "Ultra" }};
            static constexpr std::array<const char*, 5u> ShadowLabels = {{ "Contact PCSS", "Plane PCSS", "SMRT Raymarch", "PCF Filter", "BVH RayQuery" }};
            static constexpr std::array<const char*, 2u> ReflLabels   = {{ "WideTree", "Sky Environment" }};
            static constexpr std::array<const char*, 3u> TraceLabels  = {{ "Full", "Half (1/2)", "Quarter (1/4)" }};
            static constexpr std::array<float, 5u>       ScaleSteps   = {{ 50.0f, 75.0f, 100.0f, 125.0f, 150.0f }};

            const uint32_t TierIdx  = DisplaySettings ? std::min<uint32_t>(DisplaySettings->QualityTier, 4u) : 1u;
            const uint32_t ShadIdx  = DisplaySettings ? std::min<uint32_t>(DisplaySettings->ShadowAlgorithmIndex, 4u) : 0u;
            const uint32_t ReflIdx  = DisplaySettings ? std::min<uint32_t>(DisplaySettings->ReflectionSourceIndex, 1u) : 0u;
            const uint32_t TraceIdx = DisplaySettings ? std::min<uint32_t>(DisplaySettings->TraceResolutionIndex, 2u) : 0u;
            const float    ScalePct = DisplaySettings ? DisplaySettings->RenderScalePercent : 100.0f;
            char ScaleBuf[24]{};
            std::snprintf(ScaleBuf, sizeof(ScaleBuf), "%.0f %%", ScalePct);

            bool Clicked = false;
            RY = ConstructInteractiveDropdownField(Surface, BodyX, RY, BodyW, "Render engine",     EngineLabels[EngIdx],  PageInput, Clicked);
            if (Clicked && DisplaySettings) { DisplaySettings->RenderEngineIndex = (EngIdx + 1u) % 6u; DisplaySettings->DebugChannelIndex = 0u; OutMutated = true; }
            RY = ConstructInteractiveDropdownField(Surface, BodyX, RY, BodyW, "Quality tier",      TierLabels[TierIdx],   PageInput, Clicked);
            if (Clicked && DisplaySettings) { DisplaySettings->QualityTier = (TierIdx + 1u) % 5u; OutMutated = true; }
            RY = ConstructInteractiveDropdownField(Surface, BodyX, RY, BodyW, "Shadow algorithm",  ShadowLabels[ShadIdx], PageInput, Clicked);
            if (Clicked && DisplaySettings) { DisplaySettings->ShadowAlgorithmIndex = (ShadIdx + 1u) % 5u; OutMutated = true; }
            RY = ConstructInteractiveDropdownField(Surface, BodyX, RY, BodyW, "Reflection source", ReflLabels[ReflIdx],   PageInput, Clicked);
            if (Clicked && DisplaySettings) { DisplaySettings->ReflectionSourceIndex = (ReflIdx + 1u) % 2u; OutMutated = true; }
            RY = ConstructInteractiveDropdownField(Surface, BodyX, RY, BodyW, "Trace resolution",  TraceLabels[TraceIdx], PageInput, Clicked);
            if (Clicked && DisplaySettings) { DisplaySettings->TraceResolutionIndex = (TraceIdx + 1u) % 3u; OutMutated = true; }
            RY = ConstructInteractiveDropdownField(Surface, BodyX, RY, BodyW, "Render scale",      ScaleBuf,              PageInput, Clicked);
            if (Clicked && DisplaySettings)
            {
                uint32_t NextIdx = 0u;
                for (uint32_t S = 0u; S < ScaleSteps.size(); ++S) { if (ScalePct < ScaleSteps[S] - 1.0f) { NextIdx = S; break; } }
                DisplaySettings->RenderScalePercent = ScaleSteps[NextIdx];
                OutMutated = true;
            }

            // TOGGLES 2-col switch grid + XeGTAO strength
            RY += 4.0f;
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { BodyX, RY }, 9.0f, InspectorMetrics::DimInk, "TOGGLES");
            RY += 18.0f;
            const float TGap = 10.0f;
            const float TCol = (BodyW - TGap) * 0.5f;
            bool ToggleMut = false;
            ConstructCompactToggleCell(Surface, { BodyX,               RY, TCol, 28.0f }, "Reflections",   Instance.ToggleReflections,  PageInput, ToggleMut);
            ConstructCompactToggleCell(Surface, { BodyX + TCol + TGap, RY, TCol, 28.0f }, "Anti-aliasing", Instance.ToggleAntiAliasing, PageInput, ToggleMut);
            RY += 32.0f;
            ConstructCompactToggleCell(Surface, { BodyX,               RY, TCol, 28.0f }, "Raytracing",    Instance.ToggleRaytracing,   PageInput, ToggleMut);
            ConstructCompactToggleCell(Surface, { BodyX + TCol + TGap, RY, TCol, 28.0f }, "XeGTAO",        Instance.ToggleXeGtao,       PageInput, ToggleMut);
            RY += 32.0f;
            ConstructCompactToggleCell(Surface, { BodyX,               RY, TCol, 28.0f }, "Atmosphere",    Instance.ToggleAtmosphere,   PageInput, ToggleMut);
            ConstructCompactToggleCell(Surface, { BodyX + TCol + TGap, RY, TCol, 28.0f }, "Clouds",        Instance.ToggleClouds,       PageInput, ToggleMut);
            RY += 32.0f;
            ConstructCompactToggleCell(Surface, { BodyX,               RY, TCol, 28.0f }, "Cloud shadows", Instance.ToggleCloudShadows, PageInput, ToggleMut);
            ConstructCompactToggleCell(Surface, { BodyX + TCol + TGap, RY, TCol, 28.0f }, "Stars",         Instance.ToggleStars,        PageInput, ToggleMut);
            RY += 36.0f;

            bool GtaoStrengthMut = false;
            (void)InspectorPrimitives::ConstructScalarFieldRow(
                Surface, BodyX, RY, BodyW, 8440u, "XeGTAO strength", "x", "%.2f", 0.0f, 2.0f, Instance.XeGtaoStrength, ActiveDragId, PageInput, GtaoStrengthMut);
            if (ToggleMut || GtaoStrengthMut)
            {
                OutMutated = true;
                if (DisplaySettings != nullptr)
                {
                    DisplaySettings->ReflectionsEnabled      = Instance.ToggleReflections;
                    DisplaySettings->AntiAliasingEnabled     = Instance.ToggleAntiAliasing;
                    DisplaySettings->RaytracingEnabled       = Instance.ToggleRaytracing;
                    DisplaySettings->HiZGtaoEnabled          = Instance.ToggleXeGtao;
                    DisplaySettings->HiZGtaoStrength         = std::clamp(Instance.XeGtaoStrength, 0.0f, 2.0f);
                    DisplaySettings->AtmosphereSkyEnabled    = Instance.ToggleAtmosphere;
                    DisplaySettings->VolumetricCloudsEnabled = Instance.ToggleClouds;
                    DisplaySettings->CloudShadowsEnabled     = Instance.ToggleCloudShadows;
                    DisplaySettings->CelestialStarsEnabled   = Instance.ToggleStars;
                }
            }
            PY = RenCard.Bottom() + 14.0f;

            // Render component link card ("Render / 1 on this camera" -> Camera Settings)
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { PageLeftX + 2.0f, PY }, 10.6f, InspectorMetrics::MutedInk, "Render");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium,  { PageLeftX + 2.0f, PY + 14.0f }, 10.6f, ColorRgba{ 236u, 238u, 240u, 255u }, "1 on this camera");
            PY += 32.0f;
            const Rectangle2D LinkCard { PageLeftX, PY, InnerWidth, 54.0f };
            Surface.FillRectangle(LinkCard, LinkCard.Contains(Cursor) ? ColorRgba{ 30u, 32u, 35u, 255u } : ColorRgba{ 24u, 25u, 27u, 255u }, 14.0f);
            Surface.StrokeRectangle(LinkCard, ColorRgba{ 255u, 255u, 255u, 18u }, 14.0f, 1.0f);
            Surface.FillCircle({ LinkCard.X + 26.0f, LinkCard.Center().Y }, 9.0f, ColorRgba{ 34u, 40u, 44u, 255u });
            Surface.StrokeCircle({ LinkCard.X + 26.0f, LinkCard.Center().Y }, 5.0f, ColorRgba{ 120u, 214u, 168u, 255u }, 1.3f);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium,  { LinkCard.X + 46.0f, LinkCard.Y + 11.0f }, 11.8f, ColorRgba{ 240u, 242u, 244u, 255u }, "Camera Settings");
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { LinkCard.X + 46.0f, LinkCard.Y + 29.0f }, 9.8f,  InspectorMetrics::MutedInk, "PBR \xC2\xB7 Medium \xC2\xB7 100 %");
            const Point2D LC { LinkCard.Right() - 16.0f, LinkCard.Center().Y };
            Surface.StrokeLine({ LC.X - 2.5f, LC.Y - 4.0f }, { LC.X + 2.5f, LC.Y }, InspectorMetrics::MutedInk, 1.3f);
            Surface.StrokeLine({ LC.X + 2.5f, LC.Y }, { LC.X - 2.5f, LC.Y + 4.0f }, InspectorMetrics::MutedInk, 1.3f);
            if (LinkCard.Contains(Cursor) && PageInput.PrimaryPointer.Pressed)
            {
                OutlinerSlotToken ExistingCs {};
                for (const auto& Cand : Outliner.QueryEntries())
                {
                    if (Cand.EnclosingToken == CameraToken && Cand.DomainTag == "env:camera-settings") { ExistingCs = Cand.Token; break; }
                }
                if (!ExistingCs.Valid()) ExistingCs = AttachCameraComponent(Outliner, Instances, Scene, CameraToken, "env:camera-settings");
                if (ExistingCs.Valid()) Outliner.SelectSingle(ExistingCs);
            }
            PY = LinkCard.Bottom() + InspectorMetrics::SectionGap;

            // Card 3: §9 Specification controls
            const Rectangle2D SpecCard { PageLeftX, PY, InnerWidth, 1780.0f };
            InspectorPrimitives::ConstructSectionSurface(Surface, SpecCard, "Specification controls");
            float SY = SpecCard.Y + 62.0f;
            SY = InspectorPrimitives::ConstructWrappedParagraph(
                Surface, BodyX, SY, BodyW, 10.6f, 15.2f, InspectorMetrics::MutedInk,
                "\xC2\xA7" "9 Camera \xC2\xB7 Project Zero specification controls driving live viewport optics, navigation & lag.");
            SY += 12.0f;

            const auto DrawSubhead = [&](const char* Title)
            {
                WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Medium, { BodyX, SY }, 9.0f, InspectorMetrics::DimInk, Title);
                SY += 20.0f;
            };

            DrawSubhead("MODE");
            static constexpr std::array<const char*, 3u> CamModes = {{ "Orbit", "Fly", "Follow" }};
            static constexpr std::array<const char*, 2u> Projs    = {{ "Perspective", "Orthographic" }};
            static constexpr std::array<const char*, 5u> Presets  = {{ "Free", "Isometric", "Top", "Front", "Right" }};
            bool Changed = false;
            SY = InspectorPrimitives::ConstructSelectFieldRow(Surface, BodyX, SY, BodyW, "Camera mode",       CamModes, Instance.CameraModeIndex, PageInput, Changed); if (Changed) OutMutated = true;
            SY = InspectorPrimitives::ConstructSelectFieldRow(Surface, BodyX, SY, BodyW, "Projection",        Projs,    Instance.ProjectionIndex, PageInput, Changed); if (Changed) OutMutated = true;
            SY = InspectorPrimitives::ConstructSelectFieldRow(Surface, BodyX, SY, BodyW, "Projection preset", Presets,  Instance.ProjPresetIndex, PageInput, Changed); if (Changed) OutMutated = true;
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8450u, "Ortho width", "m", "%.0f", 1.0f, 500.0f, Instance.OrthoWidthM, ActiveDragId, PageInput, OutMutated, Instance.ProjectionIndex == 0u);

            DrawSubhead("OPTICS");
            static constexpr std::array<const char*, 5u> GateLabels = {{
                "Full frame 36 mm \xC2\xB7 36 mm", "Super 35 \xC2\xB7 24.89 mm", "Medium format \xC2\xB7 43.8 mm", "APS-C \xC2\xB7 23.5 mm", "Micro 4/3 \xC2\xB7 17.3 mm"
            }};
            static constexpr std::array<float, 5u> GateW = {{ 36.0f, 24.89f, 43.8f, 23.5f, 17.3f }};
            SY = InspectorPrimitives::ConstructSelectFieldRow(Surface, BodyX, SY, BodyW, "Sensor gate", GateLabels, Instance.SensorGateIndex, PageInput, Changed);
            if (Changed) { Instance.SensorWidthMm = GateW[std::min<uint32_t>(4u, Instance.SensorGateIndex)]; OutMutated = true; SyncCameraOptics(); }

            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX, SY + 2.0f }, 11.0f, InspectorMetrics::MutedInk, "Vertical FOV");
            char VFovStr[24]{};
            std::snprintf(VFovStr, sizeof(VFovStr), "%.1f\xC2\xB0", VFovDeg);
            const float VFW = WorkspaceAppearance::MeasureWeightedTextWidth(Surface, FontWeightClass::Regular, 11.0f, VFovStr);
            WorkspaceAppearance::ConstructWeightedText(Surface, FontWeightClass::Regular, { BodyX + BodyW - VFW, SY + 2.0f }, 11.0f, ColorRgba{ 230u, 232u, 234u, 255u }, VFovStr);
            SY += 30.0f;

            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8451u, "Near clip", "m", "%.2g",    0.01f,    10.0f, Instance.NearClipM, ActiveDragId, PageInput, OutMutated);
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8452u, "Far clip",  "m", "%.0f",  100.0f, 100000.0f, Instance.FarClipM,  ActiveDragId, PageInput, OutMutated);

            DrawSubhead("NAVIGATION");
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8453u, "Fly speed",         "x",   "%.2g", 0.1f, 20.0f, Instance.FlySpeed,         ActiveDragId, PageInput, OutMutated);
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8454u, "Sprint multiplier", "x",   "%.2g", 1.0f, 10.0f, Instance.SprintMultiplier, ActiveDragId, PageInput, OutMutated);
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8455u, "Pitch limit",       "deg", "%.0f", 30.0f, 89.0f, Instance.PitchLimitDeg,   ActiveDragId, PageInput, OutMutated);
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8456u, "Move smoothing",    "1/s", "%.0f", 1.0f, 30.0f, Instance.MoveSmoothing,    ActiveDragId, PageInput, OutMutated);
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8457u, "Look smoothing",    "1/s", "%.0f", 1.0f, 30.0f, Instance.LookSmoothing,    ActiveDragId, PageInput, OutMutated);
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8458u, "Follow spring",     "1/s", "%.0f", 1.0f, 30.0f, Instance.FollowSpring,     ActiveDragId, PageInput, OutMutated);

            DrawSubhead("CAMERA LAG");
            bool LagFieldMut = false;
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8459u, "Location lag speed",   "1/s", "%.0f", 1.0f, 30.0f, Instance.LocationLagSpeed, ActiveDragId, PageInput, LagFieldMut, !Instance.LocationLagEnabled);
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8460u, "Rotation lag speed",   "1/s", "%.0f", 1.0f, 30.0f, Instance.RotationLagSpeed, ActiveDragId, PageInput, LagFieldMut, !Instance.RotationLagEnabled);
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8461u, "Maximum lag distance", "m",   "%.2g", 0.0f, 20.0f, Instance.MaxLagDistanceM,  ActiveDragId, PageInput, LagFieldMut, !Instance.LocationLagEnabled);
            if (LagFieldMut)
            {
                Instance.LagAuthored = true;
                OutMutated           = true;
            }

            DrawSubhead("DEPTH OF FIELD");
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8462u, "Maximum blur radius", "px", "%.0f", 0.0f, 64.0f, Instance.MaxBlurRadiusPx, ActiveDragId, PageInput, OutMutated, !Instance.DepthOfFieldEnabled);
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8463u, "Bokeh blades",        "",   "%.0f", 0.0f, 12.0f, Instance.BokehBlades,     ActiveDragId, PageInput, OutMutated, !Instance.DepthOfFieldEnabled);

            DrawSubhead("VIGNETTE");
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8464u, "Vignette intensity",  "", "%.2g", 0.0f, 1.0f, Instance.VignetteIntensity,  ActiveDragId, PageInput, OutMutated, !Instance.VignetteEnabled);
            SY = InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8465u, "Vignette smoothness", "", "%.2g", 0.0f, 1.0f, Instance.VignetteSmoothness, ActiveDragId, PageInput, OutMutated, !Instance.VignetteEnabled);
            (void)InspectorPrimitives::ConstructScalarFieldRow(Surface, BodyX, SY, BodyW, 8466u, "Vignette roundness", "", "%.2g", 0.0f, 1.0f, Instance.VignetteRoundness,  ActiveDragId, PageInput, OutMutated, !Instance.VignetteEnabled);

            if (OutMutated)
            {
                SyncCameraOptics();
            }
            return SpecCard.Bottom() + InspectorMetrics::SectionGap;
        });
}

} // namespace Frontier
