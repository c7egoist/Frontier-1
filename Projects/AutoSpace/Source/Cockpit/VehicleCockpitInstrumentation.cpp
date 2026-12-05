/*============================================================================================================================================
                                                VEHICLECOCKPITINSTRUMENTATION.CPP
============================================================================================================================================*/
// 🚘 Native automotive cockpit displays, 2nd-render-engine HMI compositor, optical windshield HUD, and 3D ray-plane picking

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Source/Cockpit/VehicleCockpitInstrumentation.h"

#include "Engine/Constants/MathConstants.h"
#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace AutoSpace
{
namespace
{

using Frontier::GeometricRaster::CockpitDisplaySurfaceSpec;
using Frontier::GeometricRaster::PerspectiveCameraBasis;
using Frontier::GeometricRaster::WorldRenderEngine;
using Frontier::Mathematics::Axis3D;

[[nodiscard]] constexpr uint32_t PackRgba8(uint8_t R, uint8_t G, uint8_t B, uint8_t A = 255u) noexcept
{
    return static_cast<uint32_t>(R) |
           (static_cast<uint32_t>(G) << 8u) |
           (static_cast<uint32_t>(B) << 16u) |
           (static_cast<uint32_t>(A) << 24u);
}

[[nodiscard]] uint32_t AlphaBlendOver(uint32_t Dst, uint32_t Src) noexcept
{
    const uint32_t Sa = (Src >> 24u) & 0xFFu;
    if (Sa == 0u) return Dst;
    if (Sa == 255u) return Src;
    const uint32_t Da = (Dst >> 24u) & 0xFFu;
    const uint32_t InvSa = 255u - Sa;
    const uint32_t OutA = Sa + ((Da * InvSa + 127u) / 255u);
    if (OutA == 0u) return 0u;
    auto BlendCh = [&](uint32_t Shift) -> uint32_t
    {
        const uint32_t Sc = (Src >> Shift) & 0xFFu;
        const uint32_t Dc = (Dst >> Shift) & 0xFFu;
        const uint32_t Num = Sc * Sa + ((Dc * Da * InvSa + 127u) / 255u);
        return std::min(255u, (Num + (OutA >> 1u)) / OutA);
    };
    return PackRgba8(
        static_cast<uint8_t>(BlendCh(0u)),
        static_cast<uint8_t>(BlendCh(8u)),
        static_cast<uint8_t>(BlendCh(16u)),
        static_cast<uint8_t>(std::min(255u, OutA)));
}

struct Canvas2D
{
    uint32_t* Pixels = nullptr;
    int32_t   W      = 0;
    int32_t   H      = 0;

    void Clear(uint32_t Color) const noexcept
    {
        const size_t Count = static_cast<size_t>(W) * static_cast<size_t>(H);
        for (size_t I = 0u; I < Count; ++I) Pixels[I] = Color;
    }

    void BlendPixel(int32_t X, int32_t Y, uint32_t Color) const noexcept
    {
        if (X < 0 || Y < 0 || X >= W || Y >= H) return;
        Pixels[Y * W + X] = AlphaBlendOver(Pixels[Y * W + X], Color);
    }

    void FillRect(int32_t X0, int32_t Y0, int32_t X1, int32_t Y1, uint32_t Color) const noexcept
    {
        const int32_t Cx0 = std::max(0, X0);
        const int32_t Cy0 = std::max(0, Y0);
        const int32_t Cx1 = std::min(W, X1);
        const int32_t Cy1 = std::min(H, Y1);
        for (int32_t Y = Cy0; Y < Cy1; ++Y)
        {
            uint32_t* Row = Pixels + Y * W;
            for (int32_t X = Cx0; X < Cx1; ++X)
            {
                Row[X] = AlphaBlendOver(Row[X], Color);
            }
        }
    }

    void PaintRectBorder(int32_t X0, int32_t Y0, int32_t X1, int32_t Y1, int32_t Thickness, uint32_t Color) const noexcept
    {
        FillRect(X0, Y0, X1, Y0 + Thickness, Color);
        FillRect(X0, Y1 - Thickness, X1, Y1, Color);
        FillRect(X0, Y0 + Thickness, X0 + Thickness, Y1 - Thickness, Color);
        FillRect(X1 - Thickness, Y0 + Thickness, X1, Y1 - Thickness, Color);
    }

    void PaintLine(float X0, float Y0, float X1, float Y1, float Thickness, uint32_t Color) const noexcept
    {
        const float Dx = X1 - X0;
        const float Dy = Y1 - Y0;
        const float Len = std::sqrt(Dx * Dx + Dy * Dy);
        const int32_t Steps = std::max(1, static_cast<int32_t>(std::ceil(Len * 1.5f)));
        const int32_t Rad = std::max(0, static_cast<int32_t>(std::floor(Thickness * 0.5f)));
        for (int32_t S = 0; S <= Steps; ++S)
        {
            const float T = static_cast<float>(S) / static_cast<float>(Steps);
            const int32_t Cx = static_cast<int32_t>(std::lround(X0 + Dx * T));
            const int32_t Cy = static_cast<int32_t>(std::lround(Y0 + Dy * T));
            if (Rad == 0)
            {
                BlendPixel(Cx, Cy, Color);
            }
            else
            {
                FillRect(Cx - Rad, Cy - Rad, Cx + Rad + 1, Cy + Rad + 1, Color);
            }
        }
    }

    // Anti-aliased circular gauge arc (angles in degrees, 0 = right, 90 = down, sweeping clockwise)
    void PaintGaugeArc(
        float    Cx,
        float    Cy,
        float    InnerR,
        float    OuterR,
        float    StartDeg,
        float    EndDeg,
        uint32_t Color) const noexcept
    {
        const int32_t MinX = std::max(0, static_cast<int32_t>(std::floor(Cx - OuterR - 2.0f)));
        const int32_t MaxX = std::min(W - 1, static_cast<int32_t>(std::ceil(Cx + OuterR + 2.0f)));
        const int32_t MinY = std::max(0, static_cast<int32_t>(std::floor(Cy - OuterR - 2.0f)));
        const int32_t MaxY = std::min(H - 1, static_cast<int32_t>(std::ceil(Cy + OuterR + 2.0f)));
        const float BaseA = static_cast<float>((Color >> 24u) & 0xFFu);
        const uint8_t R = static_cast<uint8_t>(Color & 0xFFu);
        const uint8_t G = static_cast<uint8_t>((Color >> 8u) & 0xFFu);
        const uint8_t B = static_cast<uint8_t>((Color >> 16u) & 0xFFu);

        float Span = EndDeg - StartDeg;
        if (Span <= 0.1f) return;

        const float MinRad   = std::max(0.0f, InnerR - 1.2f);
        const float MaxRad   = OuterR + 1.2f;
        const float MinRadSq = MinRad * MinRad;
        const float MaxRadSq = MaxRad * MaxRad;

        for (int32_t Y = MinY; Y <= MaxY; ++Y)
        {
            const float Dy   = static_cast<float>(Y) + 0.5f - Cy;
            const float DySq = Dy * Dy;
            for (int32_t X = MinX; X <= MaxX; ++X)
            {
                const float Dx     = static_cast<float>(X) + 0.5f - Cx;
                const float DistSq = Dx * Dx + DySq;
                if (DistSq < MinRadSq || DistSq > MaxRadSq) continue;

                const float Dist = std::sqrt(DistSq);
                float Deg = std::atan2(Dy, Dx) * Frontier::Constants::RadToDegFloat;
                while (Deg < StartDeg) Deg += 360.0f;
                while (Deg >= StartDeg + 360.0f) Deg -= 360.0f;
                if (Deg > StartDeg + Span) continue;

                const float CovIn  = std::clamp(Dist - (InnerR - 0.7f), 0.0f, 1.0f);
                const float CovOut = std::clamp((OuterR + 0.7f) - Dist, 0.0f, 1.0f);
                const float Cov    = CovIn * CovOut;
                if (Cov <= 0.02f) continue;

                const uint8_t A = static_cast<uint8_t>(std::clamp(BaseA * Cov, 0.0f, 255.0f));
                BlendPixel(X, Y, PackRgba8(R, G, B, A));
            }
        }
    }

    // Crisp built-in 5x7 uppercase/numeric automotive bitmap font
    static void QueryCharacterBitmap5x7(char Ch, uint8_t OutRows[7]) noexcept
    {
        const char C = static_cast<char>(std::toupper(static_cast<unsigned char>(Ch)));
        static constexpr uint8_t Blank[7] = { 0, 0, 0, 0, 0, 0, 0 };
        const uint8_t* Src = Blank;
        switch (C)
        {
            case '0': { static constexpr uint8_t G[7]={0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}; Src=G; break; }
            case '1': { static constexpr uint8_t G[7]={0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}; Src=G; break; }
            case '2': { static constexpr uint8_t G[7]={0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}; Src=G; break; }
            case '3': { static constexpr uint8_t G[7]={0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E}; Src=G; break; }
            case '4': { static constexpr uint8_t G[7]={0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}; Src=G; break; }
            case '5': { static constexpr uint8_t G[7]={0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}; Src=G; break; }
            case '6': { static constexpr uint8_t G[7]={0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}; Src=G; break; }
            case '7': { static constexpr uint8_t G[7]={0x1F,0x01,0x02,0x04,0x08,0x08,0x08}; Src=G; break; }
            case '8': { static constexpr uint8_t G[7]={0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}; Src=G; break; }
            case '9': { static constexpr uint8_t G[7]={0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}; Src=G; break; }
            case 'A': { static constexpr uint8_t G[7]={0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}; Src=G; break; }
            case 'B': { static constexpr uint8_t G[7]={0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}; Src=G; break; }
            case 'C': { static constexpr uint8_t G[7]={0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}; Src=G; break; }
            case 'D': { static constexpr uint8_t G[7]={0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}; Src=G; break; }
            case 'E': { static constexpr uint8_t G[7]={0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}; Src=G; break; }
            case 'F': { static constexpr uint8_t G[7]={0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}; Src=G; break; }
            case 'G': { static constexpr uint8_t G[7]={0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}; Src=G; break; }
            case 'H': { static constexpr uint8_t G[7]={0x11,0x11,0x11,0x1F,0x11,0x11,0x11}; Src=G; break; }
            case 'I': { static constexpr uint8_t G[7]={0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}; Src=G; break; }
            case 'J': { static constexpr uint8_t G[7]={0x07,0x02,0x02,0x02,0x12,0x12,0x0C}; Src=G; break; }
            case 'K': { static constexpr uint8_t G[7]={0x11,0x12,0x14,0x18,0x14,0x12,0x11}; Src=G; break; }
            case 'L': { static constexpr uint8_t G[7]={0x10,0x10,0x10,0x10,0x10,0x10,0x1F}; Src=G; break; }
            case 'M': { static constexpr uint8_t G[7]={0x11,0x1B,0x15,0x15,0x11,0x11,0x11}; Src=G; break; }
            case 'N': { static constexpr uint8_t G[7]={0x11,0x19,0x15,0x13,0x11,0x11,0x11}; Src=G; break; }
            case 'O': { static constexpr uint8_t G[7]={0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}; Src=G; break; }
            case 'P': { static constexpr uint8_t G[7]={0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}; Src=G; break; }
            case 'Q': { static constexpr uint8_t G[7]={0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}; Src=G; break; }
            case 'R': { static constexpr uint8_t G[7]={0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}; Src=G; break; }
            case 'S': { static constexpr uint8_t G[7]={0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}; Src=G; break; }
            case 'T': { static constexpr uint8_t G[7]={0x1F,0x04,0x04,0x04,0x04,0x04,0x04}; Src=G; break; }
            case 'U': { static constexpr uint8_t G[7]={0x11,0x11,0x11,0x11,0x11,0x11,0x0E}; Src=G; break; }
            case 'V': { static constexpr uint8_t G[7]={0x11,0x11,0x11,0x11,0x11,0x0A,0x04}; Src=G; break; }
            case 'W': { static constexpr uint8_t G[7]={0x11,0x11,0x11,0x15,0x15,0x1B,0x11}; Src=G; break; }
            case 'X': { static constexpr uint8_t G[7]={0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}; Src=G; break; }
            case 'Y': { static constexpr uint8_t G[7]={0x11,0x11,0x0A,0x04,0x04,0x04,0x04}; Src=G; break; }
            case 'Z': { static constexpr uint8_t G[7]={0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}; Src=G; break; }
            case ':': { static constexpr uint8_t G[7]={0x00,0x04,0x04,0x00,0x04,0x04,0x00}; Src=G; break; }
            case '.': { static constexpr uint8_t G[7]={0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}; Src=G; break; }
            case '-': { static constexpr uint8_t G[7]={0x00,0x00,0x00,0x1F,0x00,0x00,0x00}; Src=G; break; }
            case '+': { static constexpr uint8_t G[7]={0x00,0x04,0x04,0x1F,0x04,0x04,0x00}; Src=G; break; }
            case '/': { static constexpr uint8_t G[7]={0x01,0x02,0x02,0x04,0x08,0x08,0x10}; Src=G; break; }
            case '%': { static constexpr uint8_t G[7]={0x19,0x19,0x02,0x04,0x08,0x13,0x13}; Src=G; break; }
            case '|': { static constexpr uint8_t G[7]={0x04,0x04,0x04,0x04,0x04,0x04,0x04}; Src=G; break; }
            case '[': { static constexpr uint8_t G[7]={0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}; Src=G; break; }
            case ']': { static constexpr uint8_t G[7]={0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}; Src=G; break; }
            default:  break;
        }
        std::memcpy(OutRows, Src, 7u);
    }

    void PaintText(int32_t X, int32_t Y, std::string_view Text, int32_t Scale, uint32_t Color) const noexcept
    {
        int32_t CurX = X;
        const int32_t StepX = 6 * Scale;
        for (char Ch : Text)
        {
            uint8_t Rows[7] {};
            QueryCharacterBitmap5x7(Ch, Rows);
            for (int32_t R = 0; R < 7; ++R)
            {
                const uint8_t Bits = Rows[R];
                for (int32_t C = 0; C < 5; ++C)
                {
                    if ((Bits & (1u << (4 - C))) != 0u)
                    {
                        FillRect(CurX + C * Scale, Y + R * Scale, CurX + (C + 1) * Scale, Y + (R + 1) * Scale, Color);
                    }
                }
            }
            CurX += StepX;
        }
    }

    void PaintTextCentered(int32_t CenterX, int32_t Y, std::string_view Text, int32_t Scale, uint32_t Color) const noexcept
    {
        const int32_t PixelW = Text.empty() ? 0 : (static_cast<int32_t>(Text.size()) * 6 - 1) * Scale;
        PaintText(CenterX - PixelW / 2, Y, Text, Scale, Color);
    }
};

[[nodiscard]] Axis3D RotateYawZ(const Axis3D& V, float CosYaw, float SinYaw) noexcept
{
    return {
        V.X * CosYaw - V.Y * SinYaw,
        V.X * SinYaw + V.Y * CosYaw,
        V.Z
    };
}

[[nodiscard]] Axis3D TransformLocalPointToWorld(
    const Axis3D& Local,
    const Axis3D& VehiclePos,
    float         CosYaw,
    float         SinYaw) noexcept
{
    const Axis3D Rot = RotateYawZ(Local, CosYaw, SinYaw);
    return { VehiclePos.X + Rot.X, VehiclePos.Y + Rot.Y, VehiclePos.Z + Rot.Z };
}

[[nodiscard]] Axis3D CrossVec(const Axis3D& A, const Axis3D& B) noexcept
{
    return {
        A.Y * B.Z - A.Z * B.Y,
        A.Z * B.X - A.X * B.Z,
        A.X * B.Y - A.Y * B.X
    };
}

[[nodiscard]] float DotVec(const Axis3D& A, const Axis3D& B) noexcept
{
    return A.X * B.X + A.Y * B.Y + A.Z * B.Z;
}

[[nodiscard]] Axis3D NormalizeVec(const Axis3D& V) noexcept
{
    const float LenSq = DotVec(V, V);
    if (LenSq <= 1.0e-12f) return { 1.0f, 0.0f, 0.0f };
    const float Inv = 1.0f / std::sqrt(LenSq);
    return { V.X * Inv, V.Y * Inv, V.Z * Inv };
}

[[nodiscard]] std::string FormatGearLabel(int32_t Gear)
{
    if (Gear < 0) return "R";
    if (Gear == 0) return "N";
    return std::to_string(Gear);
}

} // namespace

namespace
{

std::filesystem::path ResolveWorkbenchFontFile(
    const std::filesystem::path& RepositoryRoot,
    const char*                  FontFileName)
{
    std::vector<std::filesystem::path> Candidates {};
    if (!RepositoryRoot.empty())
    {
        Candidates.push_back(RepositoryRoot / "Workbench/Fonts" / FontFileName);
    }
    Candidates.push_back(std::filesystem::path("Workbench/Fonts") / FontFileName);
    Candidates.push_back(std::filesystem::path("../Workbench/Fonts") / FontFileName);
    Candidates.push_back(std::filesystem::path("../../Workbench/Fonts") / FontFileName);
    Candidates.push_back(std::filesystem::path("../../../Workbench/Fonts") / FontFileName);

    for (const auto& Candidate : Candidates)
    {
        std::error_code Ec {};
        if (std::filesystem::exists(Candidate, Ec) && !Ec)
        {
            return Candidate;
        }
    }
    return {};
}

void FlipRgba8TopDownToBottomUp(
    const std::vector<uint8_t>& SrcTopDown,
    uint32_t                    WidthPx,
    uint32_t                    HeightPx,
    std::vector<uint8_t>&       DstBottomUp)
{
    const std::size_t RowBytes   = static_cast<std::size_t>(WidthPx) * 4u;
    const std::size_t TotalBytes = RowBytes * static_cast<std::size_t>(HeightPx);
    if (RowBytes == 0u || HeightPx == 0u || SrcTopDown.size() < TotalBytes)
    {
        DstBottomUp.clear();
        return;
    }
    DstBottomUp.resize(TotalBytes);
    for (uint32_t Y = 0u; Y < HeightPx; ++Y)
    {
        const uint32_t SrcY = (HeightPx - 1u) - Y;
        std::memcpy(
            DstBottomUp.data() + static_cast<std::size_t>(Y) * RowBytes,
            SrcTopDown.data() + static_cast<std::size_t>(SrcY) * RowBytes,
            RowBytes);
    }
}

[[nodiscard]] Frontier::Components::Instrumentation::CameraViewpointSource MapFeedModeToCameraSource(
    HmiCameraFeedMode FeedMode) noexcept
{
    using Frontier::Components::Instrumentation::CameraViewpointSource;
    switch (FeedMode)
    {
        case HmiCameraFeedMode::FrontBumperCam: return CameraViewpointSource::FrontSplitter;
        case HmiCameraFeedMode::DriftWheelCam:  return CameraViewpointSource::QuarterWheel;
        case HmiCameraFeedMode::RearBackupCam:
        case HmiCameraFeedMode::ChaseFollowCam:
        default:                                return CameraViewpointSource::RearReverse;
    }
}

[[nodiscard]] HmiCameraFeedMode MapCameraSourceToFeedMode(
    Frontier::Components::Instrumentation::CameraViewpointSource Source) noexcept
{
    using Frontier::Components::Instrumentation::CameraViewpointSource;
    switch (Source)
    {
        case CameraViewpointSource::FrontSplitter: return HmiCameraFeedMode::FrontBumperCam;
        case CameraViewpointSource::QuarterWheel:  return HmiCameraFeedMode::DriftWheelCam;
        case CameraViewpointSource::RearReverse:
        default:                                   return HmiCameraFeedMode::RearBackupCam;
    }
}

} // namespace

VehicleCockpitInstrumentation::VehicleCockpitInstrumentation()
    : Layout_(QueryControlVehicleCockpitLayout())
{
    HmiOffset_     = 0u;
    ClusterOffset_ = HmiOffset_ + HmiWidthPx * HmiHeightPx;
    WindOffset_    = ClusterOffset_ + ClusterWidthPx * ClusterHeightPx;
    OverlayOffset_ = WindOffset_ + WindshieldWidthPx * WindshieldHeightPx;
    TotalTexels_   = OverlayOffset_ + OverlayWidthPx * OverlayHeightPx;

    HmiEncoder_.Initialize();
    ClusterEncoder_.Initialize();
    HmiPrimitives_.ConfigureSurface(HmiWidthPx, HmiHeightPx);
    ClusterPrimitives_.ConfigureSurface(ClusterWidthPx, ClusterHeightPx);

    HmiTypeface_.InitializeGeometricTypeface();
    ClusterTypeface_.InitializeGeometricTypeface();

    // Default to full Android 14 Material You Tablet Home + Sport Chrono G-Force Cluster
    HmiConfig_.ActivePage   = Frontier::Components::Instrumentation::HmiPageCategory::AppLauncherHome;
    HmiConfig_.ClusterTheme = Frontier::Components::Instrumentation::ClusterDesignTheme::SportChronoGForce;

    // Try loading crisp DM Sans Light TrueType SDF font from Workbench/Fonts/ immediately (falls back cleanly to geometric SDF)
    for (const char* Candidate : { "DMSans-Light.ttf", "DMSans-Regular.ttf", "Poppins-Regular.ttf" })
    {
        if (const auto FontPath = ResolveWorkbenchFontFile({}, Candidate); !FontPath.empty())
        {
            if (HmiTypeface_.LoadTrueTypeFile(FontPath, false)) break;
        }
    }
    LoadClusterTypefaceByIndex(0u);

    // Seed initial Tablet HMI hit regions so touch hit-testing is ready on frame 0
    Frontier::Components::Instrumentation::VehicleInstrumentReading SeedReading {};
    HmiEncoder_.EncodeSurface(HmiPrimitives_, HmiTypeface_, SeedReading, HmiConfig_);
}

void VehicleCockpitInstrumentation::ConfigureRepositoryRoot(const std::filesystem::path& RepositoryRoot)
{
    RepositoryRoot_ = RepositoryRoot;
    for (const char* Candidate : { "DMSans-Light.ttf", "DMSans-Regular.ttf", "Poppins-Regular.ttf" })
    {
        if (const auto FontPath = ResolveWorkbenchFontFile(RepositoryRoot_, Candidate); !FontPath.empty())
        {
            if (HmiTypeface_.LoadTrueTypeFile(FontPath, false)) break;
        }
    }
    LoadClusterTypefaceByIndex(ClusterFontIndex_);
    StudioLoadTried_ = false;
    InteractiveDirty_ = true;
}

void VehicleCockpitInstrumentation::LoadClusterTypefaceByIndex(uint32_t FontIndex)
{
    static constexpr const char* kClusterFontFiles[5] = {
        "Rajdhani-SemiBold.ttf",
        "ChakraPetch-SemiBold.ttf",
        "Michroma-Regular.ttf",
        "Poppins-Medium.ttf",
        nullptr,
    };
    ClusterFontIndex_ = FontIndex % 5u;
    const char* FileName = kClusterFontFiles[ClusterFontIndex_];
    if (FileName != nullptr)
    {
        const auto FontPath = ResolveWorkbenchFontFile(RepositoryRoot_, FileName);
        if (!FontPath.empty() && ClusterTypeface_.LoadTrueTypeFile(FontPath, false))
        {
            InteractiveDirty_ = true;
            return;
        }
    }
    ClusterTypeface_.InitializeGeometricTypeface();
    InteractiveDirty_ = true;
}

void VehicleCockpitInstrumentation::EnsureStudioAssetsLoaded()
{
    if (StudioLoadTried_)
    {
        return;
    }
    StudioLoadTried_ = true;
    (void)StudioAssets_.LoadFromDisk(RepositoryRoot_);
}

const char* VehicleCockpitInstrumentation::FeedModeShortLabel(HmiCameraFeedMode Mode) noexcept
{
    switch (Mode)
    {
        case HmiCameraFeedMode::RearBackupCam:  return "REAR";
        case HmiCameraFeedMode::ChaseFollowCam: return "CHASE";
        case HmiCameraFeedMode::FrontBumperCam: return "BUMPER";
        case HmiCameraFeedMode::DriftWheelCam:  return "DRIFT";
        default:                                return "REAR";
    }
}

const char* VehicleCockpitInstrumentation::RenderEngineShortLabel(WorldRenderEngine Engine) noexcept
{
    switch (Engine)
    {
        case WorldRenderEngine::MatCap:                       return "MATCAP";
        case WorldRenderEngine::OpenPbrDirect:                return "PBR";
        case WorldRenderEngine::SurfelGi:                     return "SURFEL";
        case WorldRenderEngine::RealTimeGiHighEnd:            return "RT-GI";
        case WorldRenderEngine::PathTracerGameRealtime:       return "PATHTRACE";
        case WorldRenderEngine::PathTracerSceneFinalRender:   return "PATHTRACE";
        default:                                              return "SURFEL";
    }
}

const char* VehicleCockpitInstrumentation::ClusterThemeShortLabel(
    Frontier::Components::Instrumentation::ClusterDesignTheme Theme) noexcept
{
    using Frontier::Components::Instrumentation::ClusterDesignTheme;
    switch (Theme)
    {
        case ClusterDesignTheme::SportChronoGForce:       return "SPORT CHRONO";
        case ClusterDesignTheme::ApexHockeyRibbon:        return "APEX HOCKEY";
        case ClusterDesignTheme::LuxuryFiligreeMedallion: return "LUXURY FILIGREE";
        case ClusterDesignTheme::CobaltDualDialShowcase:  return "COBALT DUAL";
        case ClusterDesignTheme::GrandTourerQuadWing:     return "GT QUAD-WING 10K";
        default:                                          return "SPORT CHRONO";
    }
}

const char* VehicleCockpitInstrumentation::HmiPageShortLabel(
    Frontier::Components::Instrumentation::HmiPageCategory Page) noexcept
{
    using Frontier::Components::Instrumentation::HmiPageCategory;
    switch (Page)
    {
        case HmiPageCategory::RouteNavigation:      return "NAV";
        case HmiPageCategory::VehicleDynamics:      return "DYNAMICS";
        case HmiPageCategory::CabinClimate:         return "CLIMATE";
        case HmiPageCategory::CameraTelemetry:      return "CAMERA";
        case HmiPageCategory::MediaAcoustics:       return "MEDIA";
        case HmiPageCategory::AppLauncherHome:      return "HOME";
        case HmiPageCategory::VehicleCustomizerApp: return "CAR CONFIG";
        case HmiPageCategory::EditorialFeedApp:     return "FEED";
        case HmiPageCategory::ApplicationMarketApp: return "PLAY STORE";
        case HmiPageCategory::ArcadeRacerApp:       return "ARCADE";
        case HmiPageCategory::AppearanceThemeApp:   return "THEMES";
        case HmiPageCategory::TelemetryStorageApp:  return "FILES";
        case HmiPageCategory::RecentAppsOverview:   return "RECENTS";
        case HmiPageCategory::MessagingChatApp:     return "MESSENGER";
        default:                                    return "HOME";
    }
}

WorldRenderEngine VehicleCockpitInstrumentation::ResolveHmiRenderEngine(
    WorldRenderEngine MainEngine,
    HmiEngineSyncMode SyncMode) noexcept
{
    switch (SyncMode)
    {
        case HmiEngineSyncMode::SyncToMain:
            if (MainEngine == WorldRenderEngine::MatCap)
            {
                return WorldRenderEngine::MatCap;
            }
            return WorldRenderEngine::OpenPbrDirect;
        case HmiEngineSyncMode::ForceOpenPbr:    return WorldRenderEngine::OpenPbrDirect;
        case HmiEngineSyncMode::ForceSurfelGi:   return WorldRenderEngine::SurfelGi;
        case HmiEngineSyncMode::ForceMatCap:     return WorldRenderEngine::MatCap;
        case HmiEngineSyncMode::ForcePathTracer: return WorldRenderEngine::PathTracerGameRealtime;
        default:                                 return WorldRenderEngine::OpenPbrDirect;
    }
}

PerspectiveCameraBasis VehicleCockpitInstrumentation::BuildHmiFeedCamera(
    const Axis3D&     VehiclePosWorld,
    float             VehicleYawDeg,
    HmiCameraFeedMode FeedMode) noexcept
{
    const float YawRad = VehicleYawDeg * Frontier::Constants::DegToRadFloat;
    const float C = std::cos(YawRad);
    const float S = std::sin(YawRad);

    Axis3D LocalEye {};
    Axis3D LocalTarget {};
    float  FovDeg = 58.0f;
    switch (FeedMode)
    {
        case HmiCameraFeedMode::RearBackupCam:
            LocalEye    = { -3.25f, 0.00f, 0.98f };
            LocalTarget = { -14.50f, 0.00f, 0.35f };
            FovDeg      = 68.0f;
            break;
        case HmiCameraFeedMode::ChaseFollowCam:
            LocalEye    = { -6.40f, 0.00f, 2.25f };
            LocalTarget = {  2.00f, 0.00f, 0.90f };
            FovDeg      = 50.0f;
            break;
        case HmiCameraFeedMode::FrontBumperCam:
            LocalEye    = {  3.25f, 0.00f, 0.65f };
            LocalTarget = { 18.00f, 0.00f, 0.68f };
            FovDeg      = 60.0f;
            break;
        case HmiCameraFeedMode::DriftWheelCam:
        default:
            LocalEye    = { -4.40f, 2.75f, 1.10f };
            LocalTarget = { -1.10f, 0.25f, 0.55f };
            FovDeg      = 52.0f;
            break;
    }

    PerspectiveCameraBasis Cam {};
    Cam.CameraOrigin       = TransformLocalPointToWorld(LocalEye, VehiclePosWorld, C, S);
    Cam.TargetPoint        = TransformLocalPointToWorld(LocalTarget, VehiclePosWorld, C, S);
    Cam.WorldUpAxis        = { 0.0f, 0.0f, 1.0f };
    Cam.VerticalFovRadians = FovDeg * Frontier::Constants::DegToRadFloat;
    Cam.ViewportWidthPx    = 384u;
    Cam.ViewportHeightPx   = 216u;
    Cam.NearClipMeters     = 0.08f;
    return Cam;
}

std::array<CockpitDisplaySurfaceSpec, 4u> VehicleCockpitInstrumentation::BuildWorldDisplaySpecs(
    const Axis3D&          VehiclePosWorld,
    float                  VehicleYawDeg,
    const HmiControlPanel& HmiPanel,
    bool                   IncludeInCarDisplays) const noexcept
{
    const float YawRad = VehicleYawDeg * Frontier::Constants::DegToRadFloat;
    const float C = std::cos(YawRad);
    const float S = std::sin(YawRad);

    std::array<CockpitDisplaySurfaceSpec, 4u> Specs {};

    // Slot 0: Center-Console Android 14 Material You Tablet HMI (1280x720)
    Specs[0u].OriginWorld     = TransformLocalPointToWorld(Layout_.HmiOriginLocal, VehiclePosWorld, C, S);
    Specs[0u].RightAxisWorld  = RotateYawZ(Layout_.HmiRightLocal, C, S);
    Specs[0u].UpAxisWorld     = RotateYawZ(Layout_.HmiUpLocal, C, S);
    Specs[0u].WidthMeters     = Layout_.HmiWidthMeters;
    Specs[0u].HeightMeters    = Layout_.HmiHeightMeters;
    Specs[0u].LuminanceGain   = 1.65f;
    Specs[0u].WidthPx         = HmiWidthPx;
    Specs[0u].HeightPx        = HmiHeightPx;
    Specs[0u].TexelOffset     = HmiOffset_;
    Specs[0u].Enabled         = IncludeInCarDisplays;
    Specs[0u].AdditiveOptical = false;

    // Slot 1: Recessed Dashboard RPM Instrument Cluster (1280x480)
    Specs[1u].OriginWorld     = TransformLocalPointToWorld(Layout_.ClusterOriginLocal, VehiclePosWorld, C, S);
    Specs[1u].RightAxisWorld  = RotateYawZ(Layout_.ClusterRightLocal, C, S);
    Specs[1u].UpAxisWorld     = RotateYawZ(Layout_.ClusterUpLocal, C, S);
    Specs[1u].WidthMeters     = Layout_.ClusterWidthMeters;
    Specs[1u].HeightMeters    = Layout_.ClusterHeightMeters;
    Specs[1u].LuminanceGain   = 1.75f;
    Specs[1u].WidthPx         = ClusterWidthPx;
    Specs[1u].HeightPx        = ClusterHeightPx;
    Specs[1u].TexelOffset     = ClusterOffset_;
    Specs[1u].Enabled         = IncludeInCarDisplays;
    Specs[1u].AdditiveOptical = false;

    // Slot 2: Optical Windshield Glass HUD (preserved)
    Specs[2u].OriginWorld     = TransformLocalPointToWorld(Layout_.WindshieldOriginLocal, VehiclePosWorld, C, S);
    Specs[2u].RightAxisWorld  = RotateYawZ(Layout_.WindshieldRightLocal, C, S);
    Specs[2u].UpAxisWorld     = RotateYawZ(Layout_.WindshieldUpLocal, C, S);
    Specs[2u].WidthMeters     = Layout_.WindshieldWidthMeters;
    Specs[2u].HeightMeters    = Layout_.WindshieldHeightMeters;
    Specs[2u].LuminanceGain   = 2.60f;
    Specs[2u].WidthPx         = WindshieldWidthPx;
    Specs[2u].HeightPx        = WindshieldHeightPx;
    Specs[2u].TexelOffset     = WindOffset_;
    Specs[2u].Enabled         = IncludeInCarDisplays && HmiPanel.WindshieldHudEnabled;
    Specs[2u].AdditiveOptical = true;

    // Slot 3: On-Screen Overlay HUD (removed per user request — cockpit uses 3D Cluster + Tablet HMI + Windshield HUD)
    Specs[3u].LuminanceGain   = 1.0f;
    Specs[3u].WidthPx         = OverlayWidthPx;
    Specs[3u].HeightPx        = OverlayHeightPx;
    Specs[3u].TexelOffset     = OverlayOffset_;
    Specs[3u].Enabled         = false;
    Specs[3u].AdditiveOptical = false;

    return Specs;
}

HmiRayHitResult VehicleCockpitInstrumentation::EvaluateHmiRayHit(
    const PerspectiveCameraBasis& MainCamera,
    float                         CursorNormX,
    float                         CursorNormY,
    const Axis3D&                 VehiclePosWorld,
    float                         VehicleYawDeg) const noexcept
{
    HmiRayHitResult Out {};
    const Axis3D Fwd = NormalizeVec({
        MainCamera.TargetPoint.X - MainCamera.CameraOrigin.X,
        MainCamera.TargetPoint.Y - MainCamera.CameraOrigin.Y,
        MainCamera.TargetPoint.Z - MainCamera.CameraOrigin.Z
    });
    const Axis3D Right = NormalizeVec(CrossVec(Fwd, MainCamera.WorldUpAxis));
    const Axis3D Up    = CrossVec(Right, Fwd);

    const float Aspect   = static_cast<float>(std::max(1u, MainCamera.ViewportWidthPx)) /
                           static_cast<float>(std::max(1u, MainCamera.ViewportHeightPx));
    const float TanHalfY = std::tan(MainCamera.VerticalFovRadians * 0.5f);
    const float TanHalfX = TanHalfY * Aspect;

    const float NdcX = CursorNormX * 2.0f - 1.0f;
    const float NdcY = 1.0f - CursorNormY * 2.0f;
    const Axis3D RayDir = NormalizeVec({
        Fwd.X + Right.X * (NdcX * TanHalfX) + Up.X * (NdcY * TanHalfY),
        Fwd.Y + Right.Y * (NdcX * TanHalfX) + Up.Y * (NdcY * TanHalfY),
        Fwd.Z + Right.Z * (NdcX * TanHalfX) + Up.Z * (NdcY * TanHalfY)
    });

    const float YawRad = VehicleYawDeg * Frontier::Constants::DegToRadFloat;
    const float C = std::cos(YawRad);
    const float S = std::sin(YawRad);
    const Axis3D OriginW = TransformLocalPointToWorld(Layout_.HmiOriginLocal, VehiclePosWorld, C, S);
    const Axis3D RightW  = RotateYawZ(Layout_.HmiRightLocal, C, S);
    const Axis3D UpW     = RotateYawZ(Layout_.HmiUpLocal, C, S);
    const Axis3D PlaneN  = NormalizeVec(CrossVec(RightW, UpW));

    const float Denom = DotVec(RayDir, PlaneN);
    if (std::fabs(Denom) < 1.0e-5f) return Out;

    const Axis3D Delta {
        OriginW.X - MainCamera.CameraOrigin.X,
        OriginW.Y - MainCamera.CameraOrigin.Y,
        OriginW.Z - MainCamera.CameraOrigin.Z
    };
    const float T = DotVec(Delta, PlaneN) / Denom;
    if (T <= 0.04f || T > 6.0f) return Out;

    const Axis3D HitPos {
        MainCamera.CameraOrigin.X + RayDir.X * T,
        MainCamera.CameraOrigin.Y + RayDir.Y * T,
        MainCamera.CameraOrigin.Z + RayDir.Z * T
    };
    const Axis3D Rel { HitPos.X - OriginW.X, HitPos.Y - OriginW.Y, HitPos.Z - OriginW.Z };
    const float U = DotVec(Rel, RightW) / std::max(1.0e-4f, Layout_.HmiWidthMeters);
    const float V = 1.0f - (DotVec(Rel, UpW) / std::max(1.0e-4f, Layout_.HmiHeightMeters));
    if (U < 0.0f || U > 1.0f || V < 0.0f || V > 1.0f) return Out;

    Out.HitScreen    = true;
    Out.U            = U;
    Out.V            = V;
    Out.TouchCommand = HmiEncoder_.ResolveTouchCommand(U, V);
    return Out;
}

void VehicleCockpitInstrumentation::SetHoveredTouchCommand(
    Frontier::Components::Instrumentation::HmiTouchCommand Command) noexcept
{
    if (HmiConfig_.HoveredCommand != Command)
    {
        HmiConfig_.HoveredCommand = Command;
        InteractiveDirty_         = true;
    }
}

HmiVehicleSyncDelta VehicleCockpitInstrumentation::ApplyHmiTouchCommand(
    Frontier::Components::Instrumentation::HmiTouchCommand Command,
    float                                                  NormalizedV) noexcept
{
    using namespace Frontier::Components::Instrumentation;
    HmiVehicleSyncDelta Delta {};
    if (Command == HmiTouchCommand::None)
    {
        return Delta;
    }

    const bool                  PrevEsc   = HmiConfig_.StabilityEscEnabled;
    const bool                  PrevTcs   = HmiConfig_.TractionTcsEnabled;
    const bool                  PrevHud   = HmiConfig_.WindshieldHudEnabled;
    const CameraViewpointSource PrevCam   = HmiConfig_.CameraSource;
    const VehicleDriveProfile   PrevProf  = HmiConfig_.DriveProfile;

    HmiEncoder_.ApplyTouchCommandAt(Command, NormalizedV, HmiConfig_);
    InteractiveDirty_ = true;

    if (HmiConfig_.StabilityEscEnabled != PrevEsc ||
        HmiConfig_.TractionTcsEnabled != PrevTcs ||
        HmiConfig_.DriveProfile != PrevProf)
    {
        Delta.StabilityAssistChanged = true;
        Delta.StabilityAssistEnabled = HmiConfig_.StabilityEscEnabled && (HmiConfig_.DriveProfile != VehicleDriveProfile::Drift);
    }
    if (HmiConfig_.WindshieldHudEnabled != PrevHud)
    {
        Delta.WindshieldHudChanged = true;
        Delta.WindshieldHudEnabled = HmiConfig_.WindshieldHudEnabled;
    }
    if (HmiConfig_.CameraSource != PrevCam)
    {
        Delta.CameraFeedChanged = true;
        Delta.NewFeedMode       = MapCameraSourceToFeedMode(HmiConfig_.CameraSource);
    }
    return Delta;
}

void VehicleCockpitInstrumentation::ApplyHmiScroll(float NormalizedU, float NormalizedV, float DeltaYPx) noexcept
{
    if (HmiEncoder_.ApplyScrollDelta(NormalizedU, NormalizedV, DeltaYPx, HmiConfig_))
    {
        InteractiveDirty_ = true;
    }
}

void VehicleCockpitInstrumentation::ApplyHmiStudioDrag(float DeltaU, float DeltaV) noexcept
{
    if (!QueryStudioViewportActive())
    {
        return;
    }
    HmiConfig_.VehicleStudioYawRad   += DeltaU * 3.8f;
    HmiConfig_.VehicleStudioPitchRad  = std::clamp(HmiConfig_.VehicleStudioPitchRad + DeltaV * 2.2f, -0.35f, 0.55f);
    InteractiveDirty_                 = true;
}

void VehicleCockpitInstrumentation::SetClusterTheme(
    Frontier::Components::Instrumentation::ClusterDesignTheme Theme,
    bool                                                      TriggerBoot) noexcept
{
    HmiConfig_.ClusterTheme = Theme;
    if (TriggerBoot)
    {
        ClusterEncoder_.BeginBootSequence();
    }
    InteractiveDirty_ = true;
}

void VehicleCockpitInstrumentation::CycleClusterTheme(bool TriggerBoot) noexcept
{
    using Frontier::Components::Instrumentation::ClusterDesignTheme;
    const uint8_t NextIdx = static_cast<uint8_t>(
        (static_cast<uint8_t>(HmiConfig_.ClusterTheme) + 1u) %
        static_cast<uint8_t>(ClusterDesignTheme::Count));
    SetClusterTheme(static_cast<ClusterDesignTheme>(NextIdx), TriggerBoot);
}

void VehicleCockpitInstrumentation::TriggerClusterBootSequence() noexcept
{
    ClusterEncoder_.BeginBootSequence();
    InteractiveDirty_ = true;
}

void VehicleCockpitInstrumentation::SetHmiPage(
    Frontier::Components::Instrumentation::HmiPageCategory Page) noexcept
{
    HmiConfig_.ActivePage          = Page;
    HmiConfig_.LauncherAllAppsOpen = false;
    InteractiveDirty_              = true;
}

void VehicleCockpitInstrumentation::CycleQuickHmiPage() noexcept
{
    using Frontier::Components::Instrumentation::HmiPageCategory;
    static constexpr std::array<HmiPageCategory, 7u> kQuickCycle {{
        HmiPageCategory::AppLauncherHome,
        HmiPageCategory::MessagingChatApp,
        HmiPageCategory::VehicleCustomizerApp,
        HmiPageCategory::ArcadeRacerApp,
        HmiPageCategory::AppearanceThemeApp,
        HmiPageCategory::CameraTelemetry,
        HmiPageCategory::RouteNavigation,
    }};
    for (std::size_t I = 0u; I < kQuickCycle.size(); ++I)
    {
        if (kQuickCycle[I] == HmiConfig_.ActivePage)
        {
            SetHmiPage(kQuickCycle[(I + 1u) % kQuickCycle.size()]);
            return;
        }
    }
    SetHmiPage(HmiPageCategory::AppLauncherHome);
}

void VehicleCockpitInstrumentation::CycleClusterTypeface()
{
    LoadClusterTypefaceByIndex(ClusterFontIndex_ + 1u);
}

Frontier::Components::Instrumentation::VehicleInstrumentReading
VehicleCockpitInstrumentation::BuildInstrumentReading(
    const CockpitTelemetryReading& T) const noexcept
{
    using namespace Frontier::Components::Instrumentation;
    VehicleInstrumentReading R {};
    const float Dt = std::clamp(T.DeltaTimeSeconds, 1.0f / 240.0f, 0.1f);

    const bool IsGt10k = (HmiConfig_.ClusterTheme == ClusterDesignTheme::GrandTourerQuadWing);
    R.SpeedKph           = std::max(0.0f, T.SpeedKph);
    R.EngineRpm          = std::clamp(T.EngineRpm, 0.0f, 10000.0f);
    R.RedlineRpm         = IsGt10k ? 8500.0f : std::max(6500.0f, T.MaxRpm - 500.0f);
    R.MaximumRpm         = IsGt10k ? 10000.0f : std::max(8500.0f, T.MaxRpm);
    R.ActiveGear         = T.Gear;
    R.Throttle01         = std::clamp(T.Throttle01, 0.0f, 1.0f);
    R.Brake01            = std::clamp(T.Brake01, 0.0f, 1.0f);
    R.SteeringNormalized = std::clamp(T.SteerInput, -1.0f, 1.0f);
    R.LateralG           = std::clamp(T.LateralAccelG, -2.5f, 2.5f);
    R.LongitudinalG      = std::clamp(T.LongitudinalAccelG, -2.5f, 2.5f);
    const float RpmNorm  = std::clamp(R.EngineRpm / std::max(1000.0f, R.MaximumRpm), 0.0f, 1.0f);
    R.TurboBoostBar      = std::clamp(-0.35f + R.Throttle01 * 1.95f * std::max(0.15f, RpmNorm), -0.4f, 2.1f);
    R.EngineTorqueNm     = R.Throttle01 * (320.0f + 380.0f * std::sin(RpmNorm * 3.14159265f));
    R.EnginePowerKw      = (R.EngineTorqueNm * R.EngineRpm) / 9549.0f;
    R.FuelFraction01     = 0.78f;
    R.CoolantTempCelsius = 88.0f + RpmNorm * 8.0f;
    R.OilTempCelsius     = 94.0f + RpmNorm * 14.0f;
    R.HeadingDegrees     = std::fmod(std::fmod(-T.VehicleYawDeg, 360.0f) + 360.0f, 360.0f);
    R.AbsIntervening     = T.AbsActive;
    R.TcsIntervening     = T.StabilityAssistOn && (T.RearSlipRatio > 0.25f);
    R.EscIntervening     = T.StabilityAssistOn && (std::fabs(R.LateralG) > 1.15f);
    R.ElapsedSeconds     = ElapsedSeconds_;
    R.DeltaSeconds       = Dt;

    for (uint32_t W = 0u; W < 4u; ++W)
    {
        R.Corners[W].CombinedSlipRatio       = std::clamp(T.WheelSlipRatios[W], 0.0f, 1.0f);
        R.Corners[W].TreadTemperatureCelsius = WheelTreadTempC_[W];
        R.Corners[W].BrakeTemperatureCelsius = WheelBrakeTempC_[W];
        R.Corners[W].PressureBar             = (W < 2u) ? 2.40f : 2.35f;
        R.Corners[W].VerticalLoadNewtons     = 3400.0f;
    }

    return R;
}

void VehicleCockpitInstrumentation::RenderWindshieldHudCanvas(
    uint32_t*                       Dst,
    const CockpitTelemetryReading& T) const
{
    Canvas2D Cv { Dst, static_cast<int32_t>(WindshieldWidthPx), static_cast<int32_t>(WindshieldHeightPx) };
    // Fully transparent background so ONLY collimated HUD optics glow on the windshield glass!
    Cv.Clear(PackRgba8(0, 0, 0, 0));

    const uint32_t HudCyan  = PackRgba8(58, 252, 206, 245);
    const uint32_t HudSoft  = PackRgba8(48, 212, 178, 185);
    const uint32_t HudAmber = PackRgba8(255, 182, 48, 250);
    const uint32_t HudRed   = PackRgba8(255, 68, 62, 250);

    // 1. Top Heading Compass Tape (scrolls cleanly with live vehicle Yaw)
    Cv.FillRect(96, 30, 416, 32, HudSoft);
    Cv.FillRect(255, 20, 257, 36, HudCyan); // Center heading lubber line
    float HeadingDeg = std::fmod(-T.VehicleYawDeg, 360.0f);
    if (HeadingDeg < 0.0f) HeadingDeg += 360.0f;
    char HdgText[16] {};
    std::snprintf(HdgText, sizeof(HdgText), "HDG %03d", static_cast<int>(std::lround(HeadingDeg)) % 360);
    Cv.PaintTextCentered(256, 8, HdgText, 1, HudCyan);

    // Compass ticks every 15 deg across +/- 60 deg window
    for (int32_t Offset = -60; Offset <= 60; Offset += 15)
    {
        const int32_t TickDeg = (static_cast<int32_t>(std::lround(HeadingDeg / 15.0f)) * 15 + Offset + 360) % 360;
        const float Diff = static_cast<float>(TickDeg) - HeadingDeg;
        float WrappedDiff = Diff;
        if (WrappedDiff > 180.0f) WrappedDiff -= 360.0f;
        if (WrappedDiff < -180.0f) WrappedDiff += 360.0f;
        const int32_t Tx = 256 + static_cast<int32_t>(std::lround(WrappedDiff * 2.5f));
        if (Tx < 102 || Tx > 410) continue;
        const bool Cardinal = (TickDeg % 90 == 0);
        Cv.FillRect(Tx, 32, Tx + 2, Cardinal ? 42 : 38, HudSoft);
        if (Cardinal)
        {
            const char* CLabel = (TickDeg == 0) ? "N" : ((TickDeg == 90) ? "E" : ((TickDeg == 180) ? "S" : "W"));
            Cv.PaintTextCentered(Tx + 1, 44, CLabel, 1, HudCyan);
        }
    }

    // 2. Center Collimated Road Reticle Brackets
    Cv.FillRect(160, 126, 204, 128, HudSoft);
    Cv.FillRect(308, 126, 352, 128, HudSoft);
    Cv.FillRect(160, 118, 162, 136, HudSoft);
    Cv.FillRect(350, 118, 352, 136, HudSoft);

    // 3. Giant Optical Digital Speed & Gear Readout
    char SpdStr[16] {};
    std::snprintf(SpdStr, sizeof(SpdStr), "%d", static_cast<int>(std::clamp(std::lround(T.SpeedKph), 0l, 999l)));
    Cv.PaintTextCentered(234, 88, SpdStr, 5, HudCyan);
    Cv.PaintText(298, 92, "KM/H", 1, HudSoft);
    Cv.PaintRectBorder(298, 106, 336, 144, 2, HudCyan);
    Cv.PaintTextCentered(317, 114, FormatGearLabel(T.Gear), 3, HudCyan);

    // 4. Curved Horizontal Optical RPM Shift Bar
    const float RpmFrac = std::clamp(T.EngineRpm / std::max(1000.0f, T.MaxRpm), 0.0f, 1.0f);
    constexpr int32_t Segs = 20;
    for (int32_t I = 0; I < Segs; ++I)
    {
        const float Frac = static_cast<float>(I) / static_cast<float>(Segs - 1);
        const int32_t Sx = 116 + I * 14;
        const bool Lit = (RpmFrac >= Frac * 0.96f);
        uint32_t Col = PackRgba8(48, 160, 136, 75);
        if (Lit)
        {
            Col = (I >= 16) ? HudRed : ((I >= 12) ? HudAmber : HudCyan);
        }
        Cv.FillRect(Sx, 164, Sx + 10, 174, Col);
    }

    // 5. Optical Slip / Drift Alert Line
    if (T.RearSlipRatio > 0.22f)
    {
        Cv.PaintRectBorder(168, 190, 344, 214, 2, HudAmber);
        Cv.PaintTextCentered(
            256,
            197,
            "REAR TRACTION SLIP",
            1,
            HudAmber);
    }
    else
    {
        char ModeLine[48] {};
        std::snprintf(
            ModeLine,
            sizeof(ModeLine),
            "%s  |  %s",
            T.StabilityAssistOn ? "ESC ACTIVE" : "DRIFT MODE",
            T.AutomaticTransmission ? "AUTO" : "SEQ");
        Cv.PaintTextCentered(256, 197, ModeLine, 1, HudSoft);
    }
}

void VehicleCockpitInstrumentation::RenderOnScreenOverlayCanvas(
    uint32_t*                       Dst,
    const CockpitTelemetryReading& T) const
{
    Canvas2D Cv { Dst, static_cast<int32_t>(OverlayWidthPx), static_cast<int32_t>(OverlayHeightPx) };
    // Fully transparent everywhere except sleek automotive telemetry pods
    Cv.Clear(PackRgba8(0, 0, 0, 0));

    // 1. Top-Left Frosted Mode & Telemetry Pill
    Cv.FillRect(14, 12, 314, 54, PackRgba8(10, 16, 26, 196));
    Cv.PaintRectBorder(14, 12, 314, 54, 1, PackRgba8(66, 186, 236, 210));
    Cv.FillRect(14, 12, 18, 54, PackRgba8(58, 232, 255, 255));
    char TopTitle[64] {};
    std::snprintf(
        TopTitle,
        sizeof(TopTitle),
        "L4 TRAINING · %s",
        RenderEngineShortLabel(T.MainRenderEngine));
    Cv.PaintText(26, 18, TopTitle, 1, PackRgba8(236, 248, 255, 255));

    char CamHint[64] {};
    std::snprintf(
        CamHint,
        sizeof(CamHint),
        "CAM:%s | V:CAM H:HMI U:HUD",
        T.ActiveCameraLabel.empty() ? "DRIVE" : T.ActiveCameraLabel.c_str());
    Cv.PaintText(26, 34, CamHint, 1, PackRgba8(146, 212, 240, 235));

    // 2. Bottom-Right Compact GT Racing Speed/Tach Pod (hidden only if desired; kept ultra-compact in exterior & cockpit)
    if (!T.InteriorViewActive)
    {
        constexpr int32_t Px0 = 448;
        constexpr int32_t Py0 = 246;
        constexpr int32_t Px1 = 626;
        constexpr int32_t Py1 = 346;
        Cv.FillRect(Px0, Py0, Px1, Py1, PackRgba8(9, 14, 22, 204));
        Cv.PaintRectBorder(Px0, Py0, Px1, Py1, 1, PackRgba8(58, 174, 224, 220));

        // Compact Tachometer Arc
        const float RpmFrac = std::clamp(T.EngineRpm / std::max(1000.0f, T.MaxRpm), 0.0f, 1.0f);
        Cv.PaintGaugeArc(502.0f, 300.0f, 30.0f, 40.0f, 135.0f, 385.0f, PackRgba8(28, 40, 56, 230));
        const uint32_t TachC = (RpmFrac > 0.85f) ? PackRgba8(255, 68, 62, 255) : PackRgba8(56, 228, 255, 255);
        Cv.PaintGaugeArc(502.0f, 300.0f, 30.0f, 40.0f, 135.0f, 135.0f + 250.0f * RpmFrac, TachC);
        Cv.PaintTextCentered(502, 289, FormatGearLabel(T.Gear), 3, PackRgba8(255, 255, 255, 255));

        char Spd[16] {};
        std::snprintf(Spd, sizeof(Spd), "%03d", static_cast<int>(std::clamp(std::lround(T.SpeedKph), 0l, 999l)));
        Cv.PaintText(554, 260, Spd, 3, PackRgba8(245, 252, 255, 255));
        Cv.PaintText(556, 286, "KM/H", 1, PackRgba8(98, 218, 252, 255));

        // Throttle & Brake Bars
        const int32_t ThrW = static_cast<int32_t>(std::lround(std::clamp(T.Throttle01, 0.0f, 1.0f) * 62.0f));
        const int32_t BrkW = static_cast<int32_t>(std::lround(std::clamp(T.Brake01, 0.0f, 1.0f) * 62.0f));
        Cv.FillRect(554, 302, 616, 309, PackRgba8(26, 36, 48, 235));
        if (ThrW > 0) Cv.FillRect(554, 302, 554 + ThrW, 309, PackRgba8(58, 245, 146, 255));
        Cv.FillRect(554, 313, 616, 320, PackRgba8(26, 36, 48, 235));
        if (BrkW > 0) Cv.FillRect(554, 313, 554 + BrkW, 320, PackRgba8(255, 68, 64, 255));

        // Status chips
        Cv.PaintText(
            554,
            328,
            T.StabilityAssistOn ? "ESC ON" : "DRIFT",
            1,
            PackRgba8(130, 226, 248, 255));
    }
}

void VehicleCockpitInstrumentation::PublishCockpitDisplaysToScene(
    Frontier::GeometricRaster::WorldSceneSpecification&   Scene,
    const CockpitTelemetryReading&                        Telemetry,
    const HmiControlPanel&                                HmiPanel,
    const std::vector<uint8_t>&                           HmiFeedRgba8,
    uint32_t                                              HmiFeedW,
    uint32_t                                              HmiFeedH,
    const Axis3D&                                         VehiclePosWorld,
    float                                                 VehicleYawDeg,
    bool                                                  IncludeInCarDisplays,
    Frontier::GeometricRaster::VulkanWorldRenderSequence* OptionalGpuRenderer)
{
    using namespace Frontier::Components::Instrumentation;

    const bool FirstInit = (Scene.CockpitDisplayAtlasRgba8.size() != TotalTexels_);
    if (FirstInit)
    {
        Scene.CockpitDisplayAtlasRgba8.assign(TotalTexels_, 0u);
    }

    // Keep 3D world-space display quad anchors locked to the moving chassis every frame (< 1 us CPU!)
    Scene.CockpitDisplays = BuildWorldDisplaySpecs(VehiclePosWorld, VehicleYawDeg, HmiPanel, IncludeInCarDisplays);

    // Sync HUD/ESC/Camera panel states with Tablet HMI interactive config
    HmiConfig_.WindshieldHudEnabled = HmiPanel.WindshieldHudEnabled;
    HmiConfig_.StabilityEscEnabled  = Telemetry.StabilityAssistOn;
    HmiConfig_.TractionTcsEnabled   = Telemetry.StabilityAssistOn;
    if (HmiConfig_.ActivePage == HmiPageCategory::CameraTelemetry)
    {
        HmiConfig_.CameraSource = MapFeedModeToCameraSource(HmiPanel.FeedMode);
    }

    // Advance live physics-derived G-loads, thermal estimates, waveforms & Android app timelines
    const float Dt = std::clamp(Telemetry.DeltaTimeSeconds, 1.0f / 240.0f, 0.1f);
    ElapsedSeconds_ += static_cast<double>(Dt);

    CockpitTelemetryReading EnrichedTel = Telemetry;
    if (std::fabs(EnrichedTel.LongitudinalAccelG) < 1.0e-4f)
    {
        const float DvMps = (Telemetry.SpeedKph - LastSpeedKph_) / 3.6f;
        EnrichedTel.LongitudinalAccelG = std::clamp((DvMps / Dt) / 9.81f, -2.2f, 2.2f);
    }
    if (std::fabs(EnrichedTel.LateralAccelG) < 1.0e-4f)
    {
        float DyawDeg = Telemetry.VehicleYawDeg - LastYawDeg_;
        while (DyawDeg > 180.0f)  DyawDeg -= 360.0f;
        while (DyawDeg < -180.0f) DyawDeg += 360.0f;
        const float YawRateRad = (DyawDeg * Frontier::Constants::DegToRadFloat) / Dt;
        const float SpeedMps   = Telemetry.SpeedKph / 3.6f;
        EnrichedTel.LateralAccelG = std::clamp((SpeedMps * YawRateRad) / 9.81f, -2.4f, 2.4f);
    }
    LastSpeedKph_ = Telemetry.SpeedKph;
    LastYawDeg_   = Telemetry.VehicleYawDeg;

    for (uint32_t W = 0u; W < 4u; ++W)
    {
        const float TargetTread = 42.0f + Telemetry.WheelSlipRatios[W] * 58.0f + std::clamp(Telemetry.SpeedKph / 240.0f, 0.0f, 1.0f) * 18.0f;
        const float TargetBrake = 40.0f + Telemetry.Brake01 * 380.0f * std::clamp(Telemetry.SpeedKph / 120.0f, 0.15f, 1.0f);
        WheelTreadTempC_[W] += (TargetTread - WheelTreadTempC_[W]) * std::min(1.0f, Dt * 1.4f);
        WheelBrakeTempC_[W] += (TargetBrake - WheelBrakeTempC_[W]) * std::min(1.0f, Dt * 2.2f);
    }

    const VehicleInstrumentReading Reading = BuildInstrumentReading(EnrichedTel);
    CenterConsoleHmiEncoder::AdvanceApplicationTimeline(Dt, HmiConfig_);
    HmiEncoder_.AdvanceWaveformSamples(Reading);

    const double NowSec = std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();

    // ---------------------------------------------------------------------------------------------------------
    // Slots 0 (Tablet HMI 1280x720) & 1 (RPM Cluster Editor 1280x480): Native C++20 Encoders + Vulkan .slang GPU
    // ---------------------------------------------------------------------------------------------------------
    bool GpuRasterizedSlots01 = false;
    if (IncludeInCarDisplays)
    {
        HmiEncoder_.EncodeSurface(HmiPrimitives_, HmiTypeface_, Reading, HmiConfig_);
        ClusterEncoder_.EncodeSurface(ClusterPrimitives_, ClusterTypeface_, Reading, HmiConfig_);

        // Prepare AuxiliaryCameraTexture (Category 10):
        // - On CameraTelemetry page: live 2nd-engine Vulkan camera feed (flipped vertically for OpenGL/Slang UV convention)
        // - On Home / Car Customizer / Arcade: live 3D ControlVehicle Studio Showcase / 3D Arcade renderer
        std::span<const uint8_t> AuxBytes {};
        uint32_t AuxW = 0u;
        uint32_t AuxH = 0u;

        if (HmiConfig_.ActivePage == HmiPageCategory::CameraTelemetry &&
            !HmiFeedRgba8.empty() && HmiFeedW > 0u && HmiFeedH > 0u)
        {
            FlipRgba8TopDownToBottomUp(HmiFeedRgba8, HmiFeedW, HmiFeedH, FlippedFeedRgba8_);
            AuxBytes = FlippedFeedRgba8_;
            AuxW     = HmiFeedW;
            AuxH     = HmiFeedH;
        }
        else if (QueryStudioViewportActive())
        {
            EnsureStudioAssetsLoaded();
            if (StudioAssets_.QueryLoaded())
            {
                constexpr uint32_t kStudioW = 480u;
                constexpr uint32_t kStudioH = 270u;
                auto MixS = [](uint64_t H, uint64_t V) noexcept -> uint64_t { return (H ^ V) * 1099511628211ull; };
                uint64_t StudioSig = 14695981039346656037ull;
                StudioSig = MixS(StudioSig, static_cast<uint64_t>(HmiConfig_.ActivePage));
                StudioSig = MixS(StudioSig, static_cast<uint64_t>(HmiConfig_.CustomizerSection));
                StudioSig = MixS(StudioSig, static_cast<uint64_t>(HmiConfig_.HeadlampMode));
                StudioSig = MixS(StudioSig, static_cast<uint64_t>(HmiConfig_.CabinAmbientColorIndex));
                StudioSig = MixS(StudioSig, static_cast<uint64_t>(HmiConfig_.SeatingPreset));
                StudioSig = MixS(StudioSig, static_cast<uint64_t>(std::lround(HmiConfig_.VehicleStudioYawRad * 100.0f)));
                StudioSig = MixS(StudioSig, static_cast<uint64_t>(std::lround(HmiConfig_.VehicleStudioPitchRad * 100.0f)));
                StudioSig = MixS(StudioSig, static_cast<uint64_t>(std::lround(HmiConfig_.RideHeightMillimeters)));
                StudioSig = MixS(StudioSig, static_cast<uint64_t>(std::lround(HmiConfig_.SeatReclineDegrees)));
                StudioSig = MixS(StudioSig, static_cast<uint64_t>(HmiConfig_.ArcadeSelectedGame));

                const bool AnimatedStudio =
                    (HmiConfig_.ActivePage == HmiPageCategory::ArcadeRacerApp) ||
                    HmiConfig_.SuspensionBounceDemoActive;
                const bool NeedStudioRender =
                    StudioScratchRgba8_.empty() ||
                    (StudioSig != LastStudioSig_) ||
                    (AnimatedStudio && ((NowSec - LastStudioClockSec_) >= (1.0 / 20.0)));
                if (NeedStudioRender)
                {
                    RenderControlVehicleStudioRgba8(
                        StudioAssets_,
                        Reading,
                        HmiConfig_,
                        kStudioW,
                        kStudioH,
                        StudioScratchRgba8_,
                        /*Supersample2x=*/false);
                    LastStudioSig_      = StudioSig;
                    LastStudioClockSec_ = NowSec;
                }
                AuxBytes = StudioScratchRgba8_;
                AuxW     = kStudioW;
                AuxH     = kStudioH;
            }
        }

        const RgbaColor TabletClear  { 0.020f, 0.024f, 0.030f, 1.0f };
        const RgbaColor ClusterClear { 0.012f, 0.015f, 0.020f, 1.0f };

        if (OptionalGpuRenderer != nullptr)
        {
            const bool HmiOk = OptionalGpuRenderer->RasterizeCockpitInstrumentSlotToAtlas(
                0u,
                HmiPrimitives_,
                HmiTypeface_,
                HmiEncoder_.InspectWaveformTexelsRgba8(),
                CenterConsoleHmiEncoder::WaveformSampleCount,
                CenterConsoleHmiEncoder::WaveformChannelCount,
                AuxBytes,
                AuxW,
                AuxH,
                TabletClear,
                static_cast<float>(Reading.ElapsedSeconds),
                HmiOffset_,
                TotalTexels_);

            const bool ClusterOk = OptionalGpuRenderer->RasterizeCockpitInstrumentSlotToAtlas(
                1u,
                ClusterPrimitives_,
                ClusterTypeface_,
                {},
                0u,
                0u,
                {},
                0u,
                0u,
                ClusterClear,
                static_cast<float>(Reading.ElapsedSeconds),
                ClusterOffset_,
                TotalTexels_);

            GpuRasterizedSlots01 = (HmiOk && ClusterOk);
        }

        if (GpuRasterizedSlots01)
        {
            Scene.CockpitDisplayGpuOwnedSlotsMask = (1u << 0u) | (1u << 1u);
        }
        else
        {
            // Seamless exact C++20 software fallback when Vulkan GPU rasterizer is unavailable
            Scene.CockpitDisplayGpuOwnedSlotsMask = 0u;
            const bool NeedSoftwareSlot01 =
                FirstInit ||
                InteractiveDirty_ ||
                ((NowSec - LastRasterClockSec_) >= (1.0 / 30.0));
            if (NeedSoftwareSlot01)
            {
                uint32_t* Base = Scene.CockpitDisplayAtlasRgba8.data();
                RasterizePrimitiveStreamToPackedAtlas(
                    HmiPrimitives_,
                    HmiTypeface_,
                    HmiEncoder_.InspectWaveformTexelsRgba8(),
                    TabletClear,
                    Base + HmiOffset_,
                    AuxBytes,
                    AuxW,
                    AuxH);
                RasterizePrimitiveStreamToPackedAtlas(
                    ClusterPrimitives_,
                    ClusterTypeface_,
                    {},
                    ClusterClear,
                    Base + ClusterOffset_);
            }
        }
    }
    else
    {
        Scene.CockpitDisplayGpuOwnedSlotsMask = 0u;
    }

    // ---------------------------------------------------------------------------------------------------------
    // Slots 2 (Windshield Glass HUD) & 3 (On-Screen Overlay HUD): Preserved verbatim with dirty-gated 30 Hz sync
    // ---------------------------------------------------------------------------------------------------------
    auto MixHash = [](uint64_t H, uint64_t V) noexcept -> uint64_t
    {
        return (H ^ V) * 1099511628211ull;
    };
    uint64_t InteractiveSig = 14695981039346656037ull;
    InteractiveSig = MixHash(InteractiveSig, IncludeInCarDisplays ? 1ull : 0ull);
    InteractiveSig = MixHash(InteractiveSig, HmiPanel.WindshieldHudEnabled ? 1ull : 0ull);
    InteractiveSig = MixHash(InteractiveSig, HmiPanel.OnScreenHudEnabled ? 1ull : 0ull);
    InteractiveSig = MixHash(InteractiveSig, static_cast<uint64_t>(HmiPanel.FeedMode));
    InteractiveSig = MixHash(InteractiveSig, static_cast<uint64_t>(HmiPanel.EngineMode));
    InteractiveSig = MixHash(InteractiveSig, static_cast<uint64_t>(HmiConfig_.ActivePage));
    InteractiveSig = MixHash(InteractiveSig, static_cast<uint64_t>(HmiConfig_.ClusterTheme));
    InteractiveSig = MixHash(InteractiveSig, static_cast<uint64_t>(HmiConfig_.HoveredCommand));
    InteractiveSig = MixHash(InteractiveSig, static_cast<uint64_t>(Telemetry.MainRenderEngine));
    InteractiveSig = MixHash(InteractiveSig, static_cast<uint64_t>(Telemetry.ActiveHmiRenderEngine));

    uint64_t TelemetrySig = 14695981039346656037ull;
    TelemetrySig = MixHash(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.SpeedKph)));
    TelemetrySig = MixHash(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.EngineRpm * 0.04f)));
    TelemetrySig = MixHash(TelemetrySig, static_cast<uint64_t>(static_cast<int64_t>(Telemetry.Gear) + 16));
    TelemetrySig = MixHash(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.Throttle01 * 50.0f)));
    TelemetrySig = MixHash(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.Brake01 * 50.0f)));
    TelemetrySig = MixHash(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.SteerInput * 40.0f)));
    TelemetrySig = MixHash(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.RearSlipRatio * 50.0f)));
    TelemetrySig = MixHash(TelemetrySig, Telemetry.AbsActive ? 1ull : 0ull);
    TelemetrySig = MixHash(TelemetrySig, Telemetry.StabilityAssistOn ? 1ull : 0ull);
    TelemetrySig = MixHash(TelemetrySig, Telemetry.AutomaticTransmission ? 1ull : 0ull);

    const uint8_t* FeedPtr = HmiFeedRgba8.empty() ? nullptr : HmiFeedRgba8.data();
    const bool ImmediateDirty =
        FirstInit ||
        InteractiveDirty_ ||
        (InteractiveSig != LastInteractiveSig_) ||
        (IncludeInCarDisplays && FeedPtr != LastFeedPtr_);
    const bool ThrottledTelemetryDirty =
        (TelemetrySig != LastTelemetrySig_) &&
        ((NowSec - LastRasterClockSec_) >= (1.0 / 30.0));

    InteractiveDirty_ = false;

    if (!ImmediateDirty && !ThrottledTelemetryDirty)
    {
        Scene.CockpitDisplayAtlasGeneration = AtlasGen_;
        return;
    }

    LastInteractiveSig_ = InteractiveSig;
    LastTelemetrySig_   = TelemetrySig;
    LastFeedPtr_        = FeedPtr;
    LastRasterClockSec_ = NowSec;

    uint32_t* Base = Scene.CockpitDisplayAtlasRgba8.data();
    if (IncludeInCarDisplays && HmiPanel.WindshieldHudEnabled)
    {
        RenderWindshieldHudCanvas(Base + WindOffset_, Telemetry);
    }
    (void)OverlayOffset_;

    Scene.CockpitDisplayAtlasGeneration = ++AtlasGen_;
}

} // namespace AutoSpace
