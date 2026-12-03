/*============================================================================================================================================
                                                VEHICLECOCKPITINSTRUMENTATION.CPP
============================================================================================================================================*/
// 🚘 Native automotive cockpit displays: C++20 TabletHMI + RPM Cluster Editor + Optical Windshield HUD + On-Screen HUD

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Source/Cockpit/VehicleCockpitInstrumentation.h"

#include "Engine/Components/Instrumentation/InstrumentPrimitiveSoftwareRasterizer.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace AutoSpace
{
namespace
{

using Frontier::Components::Instrumentation::CenterConsoleHmiEncoder;
using Frontier::Components::Instrumentation::ClusterBootPhase;
using Frontier::Components::Instrumentation::ClusterDesignTheme;
using Frontier::Components::Instrumentation::HmiInteractiveConfiguration;
using Frontier::Components::Instrumentation::HmiPageCategory;
using Frontier::Components::Instrumentation::HmiTouchCommand;
using Frontier::Components::Instrumentation::InstrumentClusterEncoder;
using Frontier::Components::Instrumentation::InstrumentRasterTargetSpec;
using Frontier::Components::Instrumentation::ProceduralTypefaceSheet;
using Frontier::Components::Instrumentation::RasterizeInstrumentPrimitiveBufferPacked;
using Frontier::Components::Instrumentation::RgbaColor;
using Frontier::Components::Instrumentation::SuspensionHeightPreset;
using Frontier::Components::Instrumentation::VehicleCustomizerSection;
using Frontier::Components::Instrumentation::VehicleDriveProfile;
using Frontier::Components::Instrumentation::VehicleInstrumentReading;
using Frontier::Components::Instrumentation::CameraViewpointSource;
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

[[nodiscard]] std::filesystem::path LocateFontPath(std::string_view RelativeFontPath)
{
    std::error_code Ec {};
    std::vector<std::filesystem::path> Roots {};
#ifdef FRONTIER_REPO_ROOT_DIR
    Roots.emplace_back(FRONTIER_REPO_ROOT_DIR);
#endif
#ifdef AUTOSPACE_PROJECT_ROOT_DIR
    Roots.emplace_back(std::filesystem::path(AUTOSPACE_PROJECT_ROOT_DIR).parent_path().parent_path());
#endif
    std::filesystem::path Cursor = std::filesystem::current_path(Ec);
    for (int Depth = 0; Depth < 5 && !Cursor.empty(); ++Depth)
    {
        Roots.push_back(Cursor);
        const auto Next = Cursor.parent_path();
        if (Next == Cursor) break;
        Cursor = Next;
    }

    for (const auto& Root : Roots)
    {
        const auto Candidate = Root / RelativeFontPath;
        if (std::filesystem::is_regular_file(Candidate, Ec))
        {
            return Candidate;
        }
    }
    return {};
}

void LoadTypefaceOrFallback(ProceduralTypefaceSheet& Sheet, std::string_view RelativeFontPath)
{
    const auto Path = LocateFontPath(RelativeFontPath);
    if (!Path.empty() && Sheet.LoadTrueTypeFile(Path, false))
    {
        return;
    }
    Sheet.InitializeGeometricTypeface();
}

[[nodiscard]] RgbaColor ResolveClusterBackdropColor(
    ClusterDesignTheme Theme,
    bool               BootActive,
    ClusterBootPhase   BootPhase) noexcept
{
    if (BootActive && BootPhase == ClusterBootPhase::BlackScreenStartup)
    {
        return { 0.0f, 0.0f, 0.0f, 1.0f };
    }
    switch (Theme)
    {
        case ClusterDesignTheme::SportChronoGForce:       return { 0.03f, 0.035f, 0.045f, 1.0f };
        case ClusterDesignTheme::ApexHockeyRibbon:        return { 0.01f, 0.01f, 0.014f, 1.0f };
        case ClusterDesignTheme::LuxuryFiligreeMedallion: return { 0.012f, 0.010f, 0.014f, 1.0f };
        case ClusterDesignTheme::CobaltDualDialShowcase:  return { 0.018f, 0.028f, 0.044f, 1.0f };
        case ClusterDesignTheme::GrandTourerQuadWing:     return { 0.0f, 0.0f, 0.0f, 1.0f };
        default:                                          return { 0.02f, 0.025f, 0.035f, 1.0f };
    }
}

[[nodiscard]] VehicleInstrumentReading BuildInstrumentReading(
    const CockpitTelemetryReading&     T,
    const HmiInteractiveConfiguration& Cfg) noexcept
{
    VehicleInstrumentReading Out {};
    Out.SpeedKph              = T.SpeedKph;
    Out.EngineRpm             = T.EngineRpm;
    Out.MaximumRpm            = std::max(7800.0f, T.MaxRpm);
    Out.RedlineRpm            = Out.MaximumRpm * 0.90f;
    Out.ActiveGear            = T.Gear;
    Out.ShiftInProgress       = false;
    Out.Throttle01            = T.Throttle01;
    Out.Brake01               = T.Brake01;
    Out.SteeringNormalized    = T.SteerInput;
    Out.TurboBoostBar         = T.TurboBoostBar;
    Out.EngineTorqueNm        = T.EngineTorqueNm;
    Out.EnginePowerKw         = T.EnginePowerKw;
    Out.CoolantTempCelsius    = T.CoolantTempCelsius;
    Out.OilTempCelsius        = T.OilTempCelsius;
    Out.FuelFraction01        = T.FuelFraction01;
    Out.EstimatedRangeKm      = T.EstimatedRangeKm;
    Out.OdometerKm            = T.OdometerKm;
    Out.LongitudinalG         = T.LongitudinalG;
    Out.LateralG              = T.LateralG;
    Out.HeadingDegrees        = T.VehicleYawDeg;
    Out.AeroDownforceNewtons  = T.AeroDownforceNewtons;
    Out.AbsIntervening        = T.AbsActive;
    Out.TcsIntervening        = T.TcsIntervening;
    Out.EscIntervening        = T.EscIntervening;
    Out.ElapsedSeconds        = T.ElapsedSeconds;
    Out.DeltaSeconds          = std::clamp(T.DeltaSeconds, 1.0f / 240.0f, 0.05f);

    for (size_t W = 0u; W < 4u; ++W)
    {
        Out.Corners[W].TreadTemperatureCelsius = T.WheelTreadTempC[W];
        Out.Corners[W].BrakeTemperatureCelsius = T.WheelBrakeTempC[W];
        Out.Corners[W].PressureBar             = 2.35f;
        Out.Corners[W].CombinedSlipRatio       = T.WheelSlipRatios[W];
        Out.Corners[W].VerticalLoadNewtons     = T.WheelVerticalLoadN[W];
    }

    Out.Navigation.SpeedLimitKph        = 120u;
    Out.Navigation.DistanceToTurnMeters = 280.0f;
    Out.Navigation.TurnAngleDegrees     = 42.0f;
    Out.Navigation.LeadVehicleMeters    = 38.0f;
    Out.AugmentedHud.RoadCarpetEnabled  = Cfg.WindshieldHudEnabled;
    return Out;
}

[[nodiscard]] HmiCameraFeedMode CameraSourceToFeedMode(CameraViewpointSource Src) noexcept
{
    switch (Src)
    {
        case CameraViewpointSource::RearReverse:   return HmiCameraFeedMode::RearBackupCam;
        case CameraViewpointSource::FrontSplitter: return HmiCameraFeedMode::FrontBumperCam;
        case CameraViewpointSource::QuarterWheel:  return HmiCameraFeedMode::DriftWheelCam;
        default:                                   return HmiCameraFeedMode::RearBackupCam;
    }
}

[[nodiscard]] CameraViewpointSource FeedModeToCameraSource(HmiCameraFeedMode Mode) noexcept
{
    switch (Mode)
    {
        case HmiCameraFeedMode::RearBackupCam:  return CameraViewpointSource::RearReverse;
        case HmiCameraFeedMode::FrontBumperCam: return CameraViewpointSource::FrontSplitter;
        case HmiCameraFeedMode::ChaseFollowCam:
        case HmiCameraFeedMode::DriftWheelCam:
        default:                                return CameraViewpointSource::QuarterWheel;
    }
}

[[nodiscard]] uint64_t MixHash64(uint64_t H, uint64_t V) noexcept
{
    return (H ^ V) * 1099511628211ull;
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
    HmiPrimitiveBuffer_.ConfigureSurface(HmiWidthPx, HmiHeightPx);
    ClusterBuffer_.ConfigureSurface(ClusterWidthPx, ClusterHeightPx);

    LoadTypefaceOrFallback(TabletTypeface_, "Workbench/Fonts/Poppins-Medium.ttf");
    LoadTypefaceOrFallback(ClusterTypeface_, "Workbench/Fonts/Michroma-Regular.ttf");

    HmiConfiguration_.ActivePage          = HmiPageCategory::AppLauncherHome;
    HmiConfiguration_.ClusterTheme        = ClusterDesignTheme::SportChronoGForce;
    HmiConfiguration_.LauncherAllAppsOpen = false;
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
        case WorldRenderEngine::MatCap:                     return "MATCAP";
        case WorldRenderEngine::OpenPbrDirect:              return "PBR";
        case WorldRenderEngine::SurfelGi:                   return "SURFEL";
        case WorldRenderEngine::RealTimeGiHighEnd:          return "RT-GI";
        case WorldRenderEngine::PathTracerGameRealtime:     return "PATHTRACE";
        case WorldRenderEngine::PathTracerSceneFinalRender: return "PATHTRACE";
        default:                                            return "SURFEL";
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
    Cam.ViewportWidthPx    = HmiFeedWidthPx;
    Cam.ViewportHeightPx   = HmiFeedHeightPx;
    Cam.NearClipMeters     = 0.08f;
    return Cam;
}

bool VehicleCockpitInstrumentation::QueryAuxiliaryFeedRequired() const noexcept
{
    switch (HmiConfiguration_.ActivePage)
    {
        case HmiPageCategory::AppLauncherHome:
            return !HmiConfiguration_.LauncherAllAppsOpen;
        case HmiPageCategory::CabinClimate:
        case HmiPageCategory::CameraTelemetry:
        case HmiPageCategory::VehicleCustomizerApp:
        case HmiPageCategory::ArcadeRacerApp:
            return true;
        default:
            return false;
    }
}

PerspectiveCameraBasis VehicleCockpitInstrumentation::BuildPageAwareHmiFeedCamera(
    const Axis3D&     VehiclePosWorld,
    float             VehicleYawDeg,
    HmiCameraFeedMode FallbackFeedMode) const noexcept
{
    if (HmiConfiguration_.ActivePage == HmiPageCategory::CameraTelemetry)
    {
        return BuildHmiFeedCamera(VehiclePosWorld, VehicleYawDeg, FallbackFeedMode);
    }
    if (HmiConfiguration_.ActivePage == HmiPageCategory::ArcadeRacerApp)
    {
        return BuildHmiFeedCamera(VehiclePosWorld, VehicleYawDeg, HmiCameraFeedMode::ChaseFollowCam);
    }

    const float YawRad = VehicleYawDeg * Frontier::Constants::DegToRadFloat;
    const float C = std::cos(YawRad);
    const float S = std::sin(YawRad);

    float BaseYawRad = 0.62f;
    float RadiusM    = 5.60f;
    float HeightM    = 1.45f;
    float TargetZ    = 0.72f;
    float FovDeg     = 42.0f;

    if (HmiConfiguration_.ActivePage == HmiPageCategory::VehicleCustomizerApp)
    {
        switch (HmiConfiguration_.CustomizerSection)
        {
            case VehicleCustomizerSection::ExteriorCabinLighting:
                BaseYawRad = 0.46f;
                RadiusM    = 5.20f;
                HeightM    = 1.25f;
                break;
            case VehicleCustomizerSection::AdaptiveAirSuspension:
                BaseYawRad = 1.57f;
                RadiusM    = 5.60f;
                HeightM    = 0.95f;
                TargetZ    = 0.68f;
                break;
            case VehicleCustomizerSection::CabinSeatingLayout:
                BaseYawRad = 0.95f;
                RadiusM    = 4.10f;
                HeightM    = 1.55f;
                TargetZ    = 0.86f;
                break;
            default:
                break;
        }
    }
    else if (HmiConfiguration_.ActivePage == HmiPageCategory::CabinClimate)
    {
        BaseYawRad = 0.72f;
        RadiusM    = 4.60f;
        HeightM    = 1.75f;
        TargetZ    = 0.80f;
    }

    const float OrbitYaw = BaseYawRad + HmiConfiguration_.VehicleStudioYawRad;
    const float EyeZ     = std::clamp(HeightM + HmiConfiguration_.VehicleStudioPitchRad * 1.4f, 0.45f, 3.80f);
    const Axis3D LocalEye { std::cos(OrbitYaw) * RadiusM, std::sin(OrbitYaw) * RadiusM, EyeZ };
    const Axis3D LocalTarget { 0.0f, 0.0f, TargetZ };

    PerspectiveCameraBasis Cam {};
    Cam.CameraOrigin       = TransformLocalPointToWorld(LocalEye, VehiclePosWorld, C, S);
    Cam.TargetPoint        = TransformLocalPointToWorld(LocalTarget, VehiclePosWorld, C, S);
    Cam.WorldUpAxis        = { 0.0f, 0.0f, 1.0f };
    Cam.VerticalFovRadians = FovDeg * Frontier::Constants::DegToRadFloat;
    Cam.ViewportWidthPx    = HmiFeedWidthPx;
    Cam.ViewportHeightPx   = HmiFeedHeightPx;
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

    // Slot 0: Center-Console In-Car TabletHMI Touchscreen (1280x720)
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

    // Slot 1: Recessed Dashboard Instrument Cluster (1280x480 RPM Cluster Editor themes)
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

    // Slot 2: Optical Windshield Glass HUD (retained intact from b1c3627)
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

    // Slot 3: On-Screen Overlay HUD (retained intact from b1c3627)
    Specs[3u].LuminanceGain   = 1.0f;
    Specs[3u].WidthPx         = OverlayWidthPx;
    Specs[3u].HeightPx        = OverlayHeightPx;
    Specs[3u].TexelOffset     = OverlayOffset_;
    Specs[3u].Enabled         = HmiPanel.OnScreenHudEnabled;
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

    Out.HitScreen      = true;
    Out.U              = U;
    Out.V              = V;
    Out.HoveredCommand = HmiEncoder_.ResolveTouchCommand(U, V);
    return Out;
}

HmiCommandSyncDirective VehicleCockpitInstrumentation::DispatchHmiTouchCommand(
    HmiTouchCommand  Command,
    HmiControlPanel& InOutPanel) noexcept
{
    HmiCommandSyncDirective Sync {};
    if (Command == HmiTouchCommand::None) return Sync;

    const ClusterDesignTheme PrevTheme = HmiConfiguration_.ClusterTheme;
    const bool PrevHudEnabled          = HmiConfiguration_.WindshieldHudEnabled;
    const CameraViewpointSource PrevCam = HmiConfiguration_.CameraSource;
    const bool PrevEsc                 = HmiConfiguration_.StabilityEscEnabled;
    const bool PrevTcs                 = HmiConfiguration_.TractionTcsEnabled;
    const VehicleDriveProfile PrevProf = HmiConfiguration_.DriveProfile;

    CenterConsoleHmiEncoder::ApplyTouchCommand(Command, HmiConfiguration_);
    HmiConfiguration_.TouchPulse01 = 1.0f;
    InOutPanel.LastClickedHmiCommand = Command;
    InOutPanel.ClickFlashSeconds     = 0.25f;

    if (HmiConfiguration_.ClusterTheme != PrevTheme)
    {
        ClusterEncoder_.BeginBootSequence();
    }
    if (HmiConfiguration_.WindshieldHudEnabled != PrevHudEnabled)
    {
        InOutPanel.WindshieldHudEnabled = HmiConfiguration_.WindshieldHudEnabled;
        Sync.SyncWindshieldHud          = true;
        Sync.WindshieldHudEnabled       = HmiConfiguration_.WindshieldHudEnabled;
    }
    if (HmiConfiguration_.CameraSource != PrevCam)
    {
        InOutPanel.FeedMode   = CameraSourceToFeedMode(HmiConfiguration_.CameraSource);
        Sync.SyncCameraFeedMode = true;
        Sync.FeedMode           = InOutPanel.FeedMode;
    }
    if (HmiConfiguration_.StabilityEscEnabled != PrevEsc ||
        HmiConfiguration_.TractionTcsEnabled != PrevTcs ||
        HmiConfiguration_.DriveProfile != PrevProf)
    {
        Sync.SyncDriverAssists   = true;
        Sync.StabilityEscEnabled = HmiConfiguration_.StabilityEscEnabled;
        Sync.TractionTcsEnabled  = HmiConfiguration_.TractionTcsEnabled;
    }

    LastTabletSig_ = 0ull;
    return Sync;
}

void VehicleCockpitInstrumentation::ReplayClusterBootSequence() noexcept
{
    ClusterEncoder_.BeginBootSequence();
    LastClusterSig_ = 0ull;
}

void VehicleCockpitInstrumentation::SkipClusterBootSequence() noexcept
{
    ClusterEncoder_.SkipBootSequence();
    LastClusterSig_ = 0ull;
}

void VehicleCockpitInstrumentation::CycleClusterTheme(bool ReplayBoot) noexcept
{
    const uint8_t NextIdx = (static_cast<uint8_t>(HmiConfiguration_.ClusterTheme) + 1u) %
                            static_cast<uint8_t>(ClusterDesignTheme::Count);
    SelectClusterTheme(static_cast<ClusterDesignTheme>(NextIdx), ReplayBoot);
}

void VehicleCockpitInstrumentation::SelectClusterTheme(ClusterDesignTheme Theme, bool ReplayBoot) noexcept
{
    HmiConfiguration_.ClusterTheme = Theme;
    if (ReplayBoot)
    {
        ClusterEncoder_.BeginBootSequence();
    }
    else
    {
        ClusterEncoder_.SkipBootSequence();
    }
    LastClusterSig_ = 0ull;
    LastTabletSig_  = 0ull;
}

void VehicleCockpitInstrumentation::SelectHmiPage(HmiPageCategory Page) noexcept
{
    HmiConfiguration_.ActivePage          = Page;
    HmiConfiguration_.LauncherAllAppsOpen = false;
    LastTabletSig_                        = 0ull;
}

void VehicleCockpitInstrumentation::OrbitAuxiliaryVehicleView(float DeltaYawRad, float DeltaPitchRad) noexcept
{
    HmiConfiguration_.VehicleStudioYawRad += DeltaYawRad;
    HmiConfiguration_.VehicleStudioPitchRad =
        std::clamp(HmiConfiguration_.VehicleStudioPitchRad + DeltaPitchRad, -0.60f, 0.80f);
    LastTabletSig_ = 0ull;
}

const HmiInteractiveConfiguration& VehicleCockpitInstrumentation::InspectHmiConfiguration() const noexcept
{
    return HmiConfiguration_;
}

HmiInteractiveConfiguration& VehicleCockpitInstrumentation::AccessHmiConfiguration() noexcept
{
    return HmiConfiguration_;
}

bool VehicleCockpitInstrumentation::QueryLiveTabletAnimationActive() const noexcept
{
    if (HmiConfiguration_.TouchPulse01 > 0.01f) return true;
    switch (HmiConfiguration_.ActivePage)
    {
        case HmiPageCategory::CabinClimate:
        case HmiPageCategory::CameraTelemetry:
            return true;
        case HmiPageCategory::MediaAcoustics:
            return HmiConfiguration_.MediaPlaying;
        case HmiPageCategory::ApplicationMarketApp:
            return HmiConfiguration_.MarketDownloadingSlot >= 0;
        case HmiPageCategory::ArcadeRacerApp:
            return !HmiConfiguration_.ArcadeRoundOver;
        case HmiPageCategory::VehicleCustomizerApp:
            return HmiConfiguration_.SuspensionBounceDemoActive || HmiConfiguration_.SeatMassageMode > 0u;
        case HmiPageCategory::MessagingChatApp:
            return HmiConfiguration_.MessengerVoiceCallActive || HmiConfiguration_.MessengerVideoCallActive;
        default:
            return false;
    }
}

void VehicleCockpitInstrumentation::RenderHmiCanvas(
    uint32_t*                       Dst,
    const VehicleInstrumentReading& InstrumentReading,
    const HmiControlPanel&          Panel,
    const std::vector<uint8_t>&     FeedRgba8,
    uint32_t                        FeedW,
    uint32_t                        FeedH)
{
    HmiConfiguration_.HoveredCommand = Panel.HoveredHmiCommand;
    HmiEncoder_.AdvanceWaveformSamples(InstrumentReading);
    HmiEncoder_.EncodeSurface(HmiPrimitiveBuffer_, TabletTypeface_, InstrumentReading, HmiConfiguration_);

    InstrumentRasterTargetSpec Spec {};
    Spec.Buffer                = &HmiPrimitiveBuffer_;
    Spec.Typeface              = &TabletTypeface_;
    Spec.WaveformTexels        = HmiEncoder_.InspectWaveformTexelsRgba8();
    Spec.BackdropClear         = { 0.02f, 0.025f, 0.03f, 1.0f };
    Spec.AuxiliaryRgba8        = FeedRgba8;
    Spec.AuxiliaryWidthPx      = FeedW;
    Spec.AuxiliaryHeightPx     = FeedH;
    Spec.AuxiliaryBottomUpRows = false;
    RasterizeInstrumentPrimitiveBufferPacked(Spec, Dst, &RasterScratch_);
}

void VehicleCockpitInstrumentation::RenderClusterCanvas(
    uint32_t*                       Dst,
    const VehicleInstrumentReading& InstrumentReading)
{
    ClusterEncoder_.EncodeSurface(ClusterBuffer_, ClusterTypeface_, InstrumentReading, HmiConfiguration_);

    InstrumentRasterTargetSpec Spec {};
    Spec.Buffer         = &ClusterBuffer_;
    Spec.Typeface       = &ClusterTypeface_;
    Spec.WaveformTexels = HmiEncoder_.InspectWaveformTexelsRgba8();
    Spec.BackdropClear  = ResolveClusterBackdropColor(
        HmiConfiguration_.ClusterTheme,
        ClusterEncoder_.QueryBootSequenceActive(),
        ClusterEncoder_.QueryActiveBootPhase());
    RasterizeInstrumentPrimitiveBufferPacked(Spec, Dst, &RasterScratch_);
}

void VehicleCockpitInstrumentation::RenderWindshieldHudCanvas(
    uint32_t*                      Dst,
    const CockpitTelemetryReading& T) const
{
    Canvas2D Cv { Dst, static_cast<int32_t>(WindshieldWidthPx), static_cast<int32_t>(WindshieldHeightPx) };
    // Pure transparent everywhere except crisp collimated green/cyan HUD symbology
    Cv.Clear(PackRgba8(0, 0, 0, 0));

    const uint32_t HudCyan  = PackRgba8(64, 244, 232, 235);
    const uint32_t HudSoft  = PackRgba8(58, 210, 178, 175);
    const uint32_t HudAmber = PackRgba8(255, 192, 48, 240);
    const uint32_t HudRed   = PackRgba8(255, 64, 64, 245);

    // 1. Top Heading Tape
    const int32_t HeadingDeg = ((static_cast<int32_t>(std::lround(T.VehicleYawDeg)) % 360) + 360) % 360;
    char HdgStr[24] {};
    std::snprintf(HdgStr, sizeof(HdgStr), "HDG %03d", HeadingDeg);
    Cv.PaintTextCentered(256, 22, HdgStr, 2, HudSoft);
    Cv.FillRect(148, 44, 364, 46, HudSoft);
    Cv.FillRect(255, 38, 257, 50, HudCyan);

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
        Cv.PaintTextCentered(256, 197, "REAR TRACTION SLIP", 1, HudAmber);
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
    uint32_t*                      Dst,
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

    // 2. Bottom-Right Compact GT Racing Speed/Tach Pod
    if (!T.InteriorViewActive)
    {
        constexpr int32_t Px0 = 448;
        constexpr int32_t Py0 = 246;
        constexpr int32_t Px1 = 626;
        constexpr int32_t Py1 = 346;
        Cv.FillRect(Px0, Py0, Px1, Py1, PackRgba8(9, 14, 22, 204));
        Cv.PaintRectBorder(Px0, Py0, Px1, Py1, 1, PackRgba8(58, 174, 224, 220));

        const float RpmFrac = std::clamp(T.EngineRpm / std::max(1000.0f, T.MaxRpm), 0.0f, 1.0f);
        Cv.PaintGaugeArc(502.0f, 300.0f, 30.0f, 40.0f, 135.0f, 385.0f, PackRgba8(28, 40, 56, 230));
        const uint32_t TachC = (RpmFrac > 0.85f) ? PackRgba8(255, 68, 62, 255) : PackRgba8(56, 228, 255, 255);
        Cv.PaintGaugeArc(502.0f, 300.0f, 30.0f, 40.0f, 135.0f, 135.0f + 250.0f * RpmFrac, TachC);
        Cv.PaintTextCentered(502, 289, FormatGearLabel(T.Gear), 3, PackRgba8(255, 255, 255, 255));

        char Spd[16] {};
        std::snprintf(Spd, sizeof(Spd), "%03d", static_cast<int>(std::clamp(std::lround(T.SpeedKph), 0l, 999l)));
        Cv.PaintText(554, 260, Spd, 3, PackRgba8(245, 252, 255, 255));
        Cv.PaintText(556, 286, "KM/H", 1, PackRgba8(98, 218, 252, 255));

        const int32_t ThrW = static_cast<int32_t>(std::lround(std::clamp(T.Throttle01, 0.0f, 1.0f) * 62.0f));
        const int32_t BrkW = static_cast<int32_t>(std::lround(std::clamp(T.Brake01, 0.0f, 1.0f) * 62.0f));
        Cv.FillRect(554, 302, 616, 309, PackRgba8(26, 36, 48, 235));
        if (ThrW > 0) Cv.FillRect(554, 302, 554 + ThrW, 309, PackRgba8(58, 245, 146, 255));
        Cv.FillRect(554, 313, 616, 320, PackRgba8(26, 36, 48, 235));
        if (BrkW > 0) Cv.FillRect(554, 313, 554 + BrkW, 320, PackRgba8(255, 68, 64, 255));

        Cv.PaintText(
            554,
            328,
            T.StabilityAssistOn ? "ESC ON" : "DRIFT",
            1,
            PackRgba8(130, 226, 248, 255));
    }
}

void VehicleCockpitInstrumentation::PublishCockpitDisplaysToScene(
    Frontier::GeometricRaster::WorldSceneSpecification& Scene,
    const CockpitTelemetryReading&                      Telemetry,
    const HmiControlPanel&                              HmiPanel,
    const std::vector<uint8_t>&                         HmiFeedRgba8,
    uint32_t                                            HmiFeedW,
    uint32_t                                            HmiFeedH,
    const Axis3D&                                       VehiclePosWorld,
    float                                               VehicleYawDeg,
    bool                                                IncludeInCarDisplays)
{
    const bool FirstInit = (Scene.CockpitDisplayAtlasRgba8.size() != TotalTexels_);
    if (FirstInit)
    {
        Scene.CockpitDisplayAtlasRgba8.assign(TotalTexels_, 0u);
    }

    // Keep 3D world-space display quad anchors locked to the moving chassis every tick
    Scene.CockpitDisplays = BuildWorldDisplaySpecs(VehiclePosWorld, VehicleYawDeg, HmiPanel, IncludeInCarDisplays);

    const double NowSec = std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    float TimelineDt = Telemetry.DeltaSeconds;
    if (LastTimelineClockSec_ > 0.0)
    {
        TimelineDt = static_cast<float>(std::clamp(NowSec - LastTimelineClockSec_, 1.0 / 240.0, 0.05));
    }
    LastTimelineClockSec_ = NowSec;

    // Sync AutoSpace panel & physics assists into HmiConfiguration_
    HmiConfiguration_.WindshieldHudEnabled = HmiPanel.WindshieldHudEnabled;
    HmiConfiguration_.StabilityEscEnabled  = Telemetry.StabilityAssistOn;
    HmiConfiguration_.TractionTcsEnabled   = Telemetry.TractionAssistOn;
    if (HmiConfiguration_.ActivePage == HmiPageCategory::CameraTelemetry)
    {
        HmiConfiguration_.CameraSource = FeedModeToCameraSource(HmiPanel.FeedMode);
    }

    CenterConsoleHmiEncoder::AdvanceApplicationTimeline(TimelineDt, HmiConfiguration_);

    // Build decoupled dirty signatures for TabletHMI, RPM Cluster, and Windshield/On-Screen HUD
    uint64_t TabletSig = 14695981039346656037ull;
    TabletSig = MixHash64(TabletSig, IncludeInCarDisplays ? 1ull : 0ull);
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiConfiguration_.ActivePage));
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiConfiguration_.ClusterTheme));
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiConfiguration_.DriveProfile));
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiConfiguration_.CameraSource));
    TabletSig = MixHash64(TabletSig, HmiConfiguration_.LauncherAllAppsOpen ? 1ull : 0ull);
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiConfiguration_.CustomizerSection));
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiConfiguration_.HeadlampMode));
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiConfiguration_.RideHeightPreset));
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiConfiguration_.SeatingPreset));
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiConfiguration_.CabinAmbientColorIndex));
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiConfiguration_.MessengerSelectedThread));
    TabletSig = MixHash64(TabletSig, HmiConfiguration_.MessengerLightTheme ? 1ull : 0ull);
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiConfiguration_.MessengerAccentTintIndex));
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiConfiguration_.MessengerSentMessageCount));
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiPanel.HoveredHmiCommand));
    TabletSig = MixHash64(TabletSig, static_cast<uint64_t>(HmiPanel.LastClickedHmiCommand));
    TabletSig = MixHash64(TabletSig, HmiPanel.WindshieldHudEnabled ? 1ull : 0ull);
    TabletSig = MixHash64(TabletSig, Telemetry.StabilityAssistOn ? 1ull : 0ull);

    uint64_t TelemetrySig = 14695981039346656037ull;
    TelemetrySig = MixHash64(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.SpeedKph)));
    TelemetrySig = MixHash64(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.EngineRpm * 0.04f)));
    TelemetrySig = MixHash64(TelemetrySig, static_cast<uint64_t>(static_cast<int64_t>(Telemetry.Gear) + 16));
    TelemetrySig = MixHash64(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.Throttle01 * 50.0f)));
    TelemetrySig = MixHash64(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.Brake01 * 50.0f)));
    TelemetrySig = MixHash64(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.SteerInput * 40.0f)));
    TelemetrySig = MixHash64(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.RearSlipRatio * 50.0f)));
    TelemetrySig = MixHash64(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.LateralG * 25.0f)));
    TelemetrySig = MixHash64(TelemetrySig, static_cast<uint64_t>(std::lround(Telemetry.LongitudinalG * 25.0f)));
    TelemetrySig = MixHash64(TelemetrySig, Telemetry.AbsActive ? 1ull : 0ull);
    TelemetrySig = MixHash64(TelemetrySig, Telemetry.StabilityAssistOn ? 1ull : 0ull);
    TelemetrySig = MixHash64(TelemetrySig, Telemetry.AutomaticTransmission ? 1ull : 0ull);

    uint64_t ClusterSig = 14695981039346656037ull;
    ClusterSig = MixHash64(ClusterSig, IncludeInCarDisplays ? 1ull : 0ull);
    ClusterSig = MixHash64(ClusterSig, static_cast<uint64_t>(HmiConfiguration_.ClusterTheme));
    ClusterSig = MixHash64(ClusterSig, static_cast<uint64_t>(HmiConfiguration_.DriveProfile));
    ClusterSig = MixHash64(ClusterSig, HmiConfiguration_.StabilityEscEnabled ? 1ull : 0ull);
    ClusterSig = MixHash64(ClusterSig, HmiConfiguration_.TractionTcsEnabled ? 1ull : 0ull);

    uint64_t HudSig = 14695981039346656037ull;
    HudSig = MixHash64(HudSig, IncludeInCarDisplays ? 1ull : 0ull);
    HudSig = MixHash64(HudSig, HmiPanel.WindshieldHudEnabled ? 1ull : 0ull);
    HudSig = MixHash64(HudSig, HmiPanel.OnScreenHudEnabled ? 1ull : 0ull);
    HudSig = MixHash64(HudSig, static_cast<uint64_t>(Telemetry.MainRenderEngine));
    HudSig = MixHash64(HudSig, Telemetry.InteriorViewActive ? 1ull : 0ull);

    const uint8_t* FeedPtr = HmiFeedRgba8.empty() ? nullptr : HmiFeedRgba8.data();
    const bool FeedChanged = IncludeInCarDisplays &&
        (FeedPtr != LastFeedPtr_ || HmiFeedW != LastFeedW_ || HmiFeedH != LastFeedH_);

    const bool TelemetryChanged = (TelemetrySig != LastTelemetrySig_);
    const bool TabletIntervalDue = (NowSec - LastTabletClockSec_) >= (1.0 / 30.0);
    const bool ClusterIntervalDue = (NowSec - LastClusterClockSec_) >= (1.0 / 30.0);
    const bool HudIntervalDue = (NowSec - LastHudClockSec_) >= (1.0 / 30.0);

    const bool RedrawTablet = IncludeInCarDisplays &&
        (FirstInit || (TabletSig != LastTabletSig_) || FeedChanged ||
         ((TelemetryChanged || QueryLiveTabletAnimationActive()) && TabletIntervalDue));
    const bool RedrawCluster = IncludeInCarDisplays &&
        (FirstInit || (ClusterSig != LastClusterSig_) ||
         ((TelemetryChanged || ClusterEncoder_.QueryBootSequenceActive()) && ClusterIntervalDue));
    const bool RedrawHud =
        FirstInit || (HudSig != LastHudSig_) || (TelemetryChanged && HudIntervalDue);

    if (!RedrawTablet && !RedrawCluster && !RedrawHud)
    {
        Scene.CockpitDisplayAtlasGeneration = AtlasGen_;
        return;
    }

    VehicleInstrumentReading InstrumentReading = BuildInstrumentReading(Telemetry, HmiConfiguration_);
    InstrumentReading.DeltaSeconds = TimelineDt;

    uint32_t* Base = Scene.CockpitDisplayAtlasRgba8.data();
    if (RedrawTablet)
    {
        RenderHmiCanvas(Base + HmiOffset_, InstrumentReading, HmiPanel, HmiFeedRgba8, HmiFeedW, HmiFeedH);
        LastTabletSig_      = TabletSig;
        LastFeedPtr_        = FeedPtr;
        LastFeedW_          = HmiFeedW;
        LastFeedH_          = HmiFeedH;
        LastTabletClockSec_ = NowSec;
    }
    if (RedrawCluster)
    {
        RenderClusterCanvas(Base + ClusterOffset_, InstrumentReading);
        LastClusterSig_      = ClusterSig;
        LastClusterClockSec_ = NowSec;
    }
    if (RedrawHud)
    {
        if (IncludeInCarDisplays && HmiPanel.WindshieldHudEnabled)
        {
            RenderWindshieldHudCanvas(Base + WindOffset_, Telemetry);
        }
        if (HmiPanel.OnScreenHudEnabled)
        {
            RenderOnScreenOverlayCanvas(Base + OverlayOffset_, Telemetry);
        }
        LastHudSig_      = HudSig;
        LastHudClockSec_ = NowSec;
    }

    LastTelemetrySig_ = TelemetrySig;
    Scene.CockpitDisplayAtlasGeneration = ++AtlasGen_;
}

} // namespace AutoSpace
