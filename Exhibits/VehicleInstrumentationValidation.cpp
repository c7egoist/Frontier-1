/*============================================================================================================================================
                                                VEHICLEINSTRUMENTATIONVALIDATION.CPP
============================================================================================================================================*/
// 🧩 Deterministic C++20 validation, 1000-tick latency benchmark & exact .slang SDF/MSDF reference PNG emitter for Vehicle Instrumentation

#include "Engine/Components/Instrumentation/CenterConsoleHmiEncoder.h"
#include "Engine/Components/Instrumentation/DashboardWidgetOverlayEncoder.h"
#include "Engine/Components/Instrumentation/InstrumentClusterEncoder.h"
#include "Engine/Components/Instrumentation/ModularGaugeComponents.h"
#include "Engine/Components/Instrumentation/ReusableClusterWidgets.h"
#include "Engine/Components/Instrumentation/WindshieldOpticalHudEncoder.h"
#include "Engine/GeometricRaster/Instrumentation/CockpitSurfaceRegister.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <vector>

using namespace Frontier::Components::Instrumentation;
using namespace Frontier::GeometricRaster::Instrumentation;

namespace
{

//------------------------------------------------------------------------------------------------------------------------
//                                             SELF-CONTAINED DETERMINISTIC PNG WRITER
//------------------------------------------------------------------------------------------------------------------------

uint32_t EvaluateCrc32(const uint8_t* Bytes, std::size_t Length) noexcept
{
    uint32_t Crc = 0xFFFFFFFFu;
    for (std::size_t Idx = 0u; Idx < Length; ++Idx)
    {
        Crc ^= Bytes[Idx];
        for (int Bit = 0; Bit < 8; ++Bit)
        {
            Crc = (Crc >> 1u) ^ (0xEDB88320u & (0u - (Crc & 1u)));
        }
    }
    return ~Crc;
}

uint32_t EvaluateAdler32(const uint8_t* Bytes, std::size_t Length) noexcept
{
    uint32_t SumA = 1u;
    uint32_t SumB = 0u;
    for (std::size_t Idx = 0u; Idx < Length; ++Idx)
    {
        SumA = (SumA + Bytes[Idx]) % 65521u;
        SumB = (SumB + SumA) % 65521u;
    }
    return (SumB << 16u) | SumA;
}

void AppendBigEndian32(std::vector<uint8_t>& Out, uint32_t Word)
{
    Out.push_back(static_cast<uint8_t>((Word >> 24u) & 0xFFu));
    Out.push_back(static_cast<uint8_t>((Word >> 16u) & 0xFFu));
    Out.push_back(static_cast<uint8_t>((Word >> 8u) & 0xFFu));
    Out.push_back(static_cast<uint8_t>(Word & 0xFFu));
}

void AppendPngChunk(std::vector<uint8_t>& Out, const char Tag[4], const std::vector<uint8_t>& Payload)
{
    AppendBigEndian32(Out, static_cast<uint32_t>(Payload.size()));
    const std::size_t TagStart = Out.size();
    Out.push_back(static_cast<uint8_t>(Tag[0]));
    Out.push_back(static_cast<uint8_t>(Tag[1]));
    Out.push_back(static_cast<uint8_t>(Tag[2]));
    Out.push_back(static_cast<uint8_t>(Tag[3]));
    Out.insert(Out.end(), Payload.begin(), Payload.end());
    const uint32_t Crc = EvaluateCrc32(Out.data() + TagStart, 4u + Payload.size());
    AppendBigEndian32(Out, Crc);
}

bool WriteUncompressedRgbaPng(
    const std::filesystem::path& FilePath,
    uint32_t                     WidthPx,
    uint32_t                     HeightPx,
    std::span<const uint8_t>     RgbaPixels)
{
    if (RgbaPixels.size() < static_cast<std::size_t>(WidthPx) * HeightPx * 4u)
    {
        return false;
    }

    std::vector<uint8_t> FileBytes { 137u, 80u, 78u, 71u, 13u, 10u, 26u, 10u };

    std::vector<uint8_t> Ihdr {};
    AppendBigEndian32(Ihdr, WidthPx);
    AppendBigEndian32(Ihdr, HeightPx);
    Ihdr.push_back(8u); // 8-bit
    Ihdr.push_back(6u); // RGBA
    Ihdr.push_back(0u);
    Ihdr.push_back(0u);
    Ihdr.push_back(0u);
    AppendPngChunk(FileBytes, "IHDR", Ihdr);

    const std::size_t RowStride = static_cast<std::size_t>(WidthPx) * 4u + 1u;
    std::vector<uint8_t> RawScanlines(RowStride * HeightPx, 0u);
    for (uint32_t Y = 0u; Y < HeightPx; ++Y)
    {
        RawScanlines[Y * RowStride] = 0u;
        std::copy_n(
            RgbaPixels.data() + static_cast<std::size_t>(Y) * WidthPx * 4u,
            static_cast<std::size_t>(WidthPx) * 4u,
            RawScanlines.data() + Y * RowStride + 1u);
    }

    std::vector<uint8_t> ZlibStream { 0x78u, 0x01u };
    std::size_t Offset = 0u;
    while (Offset < RawScanlines.size())
    {
        const std::size_t BlockLen = std::min<std::size_t>(65535u, RawScanlines.size() - Offset);
        const bool FinalBlock      = (Offset + BlockLen >= RawScanlines.size());
        ZlibStream.push_back(FinalBlock ? 0x01u : 0x00u);
        const uint16_t Len16  = static_cast<uint16_t>(BlockLen);
        const uint16_t Nlen16 = static_cast<uint16_t>(~Len16);
        ZlibStream.push_back(static_cast<uint8_t>(Len16 & 0xFFu));
        ZlibStream.push_back(static_cast<uint8_t>((Len16 >> 8u) & 0xFFu));
        ZlibStream.push_back(static_cast<uint8_t>(Nlen16 & 0xFFu));
        ZlibStream.push_back(static_cast<uint8_t>((Nlen16 >> 8u) & 0xFFu));
        ZlibStream.insert(
            ZlibStream.end(),
            RawScanlines.begin() + static_cast<std::ptrdiff_t>(Offset),
            RawScanlines.begin() + static_cast<std::ptrdiff_t>(Offset + BlockLen));
        Offset += BlockLen;
    }
    AppendBigEndian32(ZlibStream, EvaluateAdler32(RawScanlines.data(), RawScanlines.size()));
    AppendPngChunk(FileBytes, "IDAT", ZlibStream);
    AppendPngChunk(FileBytes, "IEND", {});

    std::filesystem::create_directories(FilePath.parent_path());
    std::ofstream OutStream(FilePath, std::ios::binary);
    if (!OutStream)
    {
        return false;
    }
    OutStream.write(reinterpret_cast<const char*>(FileBytes.data()), static_cast<std::streamsize>(FileBytes.size()));
    return OutStream.good();
}

//------------------------------------------------------------------------------------------------------------------------
//                              CPU REFERENCE EVALUATOR MATCHING INSTRUMENTPRIMITIVERASTERIZATION.SLANG
//------------------------------------------------------------------------------------------------------------------------

float WrapAngle(float Rad) noexcept
{
    constexpr float TwoPi = 6.28318530718f;
    constexpr float Pi    = 3.14159265359f;
    return Rad - TwoPi * std::floor((Rad + Pi) / TwoPi);
}

float RoundedBoxSdf(float Lx, float Ly, float Hx, float Hy, float Radius) noexcept
{
    const float R  = std::min(Radius, std::min(Hx, Hy));
    const float Qx = std::fabs(Lx) - (Hx - R);
    const float Qy = std::fabs(Ly) - (Hy - R);
    const float Ox = std::max(Qx, 0.0f);
    const float Oy = std::max(Qy, 0.0f);
    return std::sqrt(Ox * Ox + Oy * Oy) + std::min(std::max(Qx, Qy), 0.0f) - R;
}

float SegmentDist(float Px, float Py, float Ax, float Ay, float Bx, float By) noexcept
{
    const float Dx = Bx - Ax;
    const float Dy = By - Ay;
    const float T  = std::clamp(((Px - Ax) * Dx + (Py - Ay) * Dy) / std::max(Dx * Dx + Dy * Dy, 1.0e-6f), 0.0f, 1.0f);
    return std::hypot((Px - Ax) - Dx * T, (Py - Ay) - Dy * T);
}

float RegularOctagonSdf(float PosX, float PosY, float ApothemR) noexcept
{
    constexpr float Kx = -0.9238795325f;
    constexpr float Ky =  0.3826834323f;
    constexpr float Kz =  0.4142135623f;
    float Px = std::fabs(PosX);
    float Py = std::fabs(PosY);
    const float D1 = 2.0f * std::min(Kx * Px + Ky * Py, 0.0f);
    Px -= D1 * Kx; Py -= D1 * Ky;
    const float D2 = 2.0f * std::min(-Kx * Px + Ky * Py, 0.0f);
    Px -= D2 * (-Kx); Py -= D2 * Ky;
    Px -= std::clamp(Px, -Kz * ApothemR, Kz * ApothemR);
    Py -= ApothemR;
    return std::hypot(Px, Py) * (Py < 0.0f ? -1.0f : 1.0f);
}

float EqTriangleUpSdf(float PosX, float PosY, float Rad) noexcept
{
    constexpr float K = 1.7320508f;
    float Px = std::fabs(PosX) - Rad;
    float Py = -PosY + Rad / K;
    if (Px + K * Py > 0.0f)
    {
        const float Nx = (Px - K * Py) * 0.5f;
        const float Ny = (-K * Px - Py) * 0.5f;
        Px = Nx; Py = Ny;
    }
    Px -= std::clamp(Px, -2.0f * Rad, 0.0f);
    return -std::hypot(Px, Py) * (Py < 0.0f ? -1.0f : 1.0f);
}

float UnevenDropSdf(float PosX, float PosY, float R1, float R2, float SpanH) noexcept
{
    const float Px = std::fabs(PosX);
    const float Py = -PosY;
    const float B  = (R1 - R2) / std::max(SpanH, 1.0e-4f);
    const float A  = std::sqrt(std::max(0.0f, 1.0f - B * B));
    const float K  = -B * Px + A * Py;
    if (K < 0.0f) return std::hypot(Px, Py) - R1;
    if (K > A * SpanH) return std::hypot(Px, Py - SpanH) - R2;
    return A * Px + B * Py - R1;
}

float LightningPolygonSdf(float PosX, float PosY) noexcept
{
    constexpr float Vx[6] {  0.16f, -0.54f, -0.04f, -0.18f,  0.54f,  0.06f };
    constexpr float Vy[6] { -0.84f,  0.08f,  0.08f,  0.86f, -0.06f, -0.06f };
    float MinD2 = (PosX - Vx[0]) * (PosX - Vx[0]) + (PosY - Vy[0]) * (PosY - Vy[0]);
    float Sgn   = 1.0f;
    for (int I = 0; I < 6; ++I)
    {
        const int   J  = (I + 5) % 6;
        const float Ex = Vx[J] - Vx[I], Ey = Vy[J] - Vy[I];
        const float Wx = PosX - Vx[I],  Wy = PosY - Vy[I];
        const float T  = std::clamp((Wx * Ex + Wy * Ey) / std::max(Ex * Ex + Ey * Ey, 1.0e-6f), 0.0f, 1.0f);
        const float Bx = Wx - Ex * T,   By = Wy - Ey * T;
        MinD2 = std::min(MinD2, Bx * Bx + By * By);
        const bool C1 = (PosY >= Vy[I]);
        const bool C2 = (PosY <  Vy[J]);
        const bool C3 = (Ex * Wy > Ey * Wx);
        if ((C1 && C2 && C3) || (!C1 && !C2 && !C3)) Sgn = -Sgn;
    }
    return Sgn * std::sqrt(MinD2);
}

float CroppedLightningBoltSdf(float Px, float Py, float Hx, float Hy) noexcept
{
    constexpr float Nvx[7] {  0.52f,  1.28f,  0.62f,  1.26f, -0.06f,  0.28f, -0.16f };
    constexpr float Nvy[7] { -1.08f, -1.08f, -0.10f, -0.10f,  1.12f,  0.16f,  0.16f };
    const float V0x = Nvx[0] * Hx, V0y = Nvy[0] * Hy;
    float MinD2 = (Px - V0x) * (Px - V0x) + (Py - V0y) * (Py - V0y);
    float Sgn   = 1.0f;
    for (int I = 0; I < 7; ++I)
    {
        const int   J   = (I + 6) % 7;
        const float Vix = Nvx[I] * Hx, Viy = Nvy[I] * Hy;
        const float Vjx = Nvx[J] * Hx, Vjy = Nvy[J] * Hy;
        const float Ex  = Vjx - Vix,   Ey  = Vjy - Viy;
        const float Wx  = Px - Vix,    Wy  = Py - Viy;
        const float T   = std::clamp((Wx * Ex + Wy * Ey) / std::max(Ex * Ex + Ey * Ey, 1.0e-6f), 0.0f, 1.0f);
        const float Bx  = Wx - Ex * T, By  = Wy - Ey * T;
        MinD2 = std::min(MinD2, Bx * Bx + By * By);
        const bool C1 = (Py >= Viy);
        const bool C2 = (Py <  Vjy);
        const bool C3 = (Ex * Wy > Ey * Wx);
        if ((C1 && C2 && C3) || (!C1 && !C2 && !C3)) Sgn = -Sgn;
    }
    return Sgn * std::sqrt(MinD2) - std::min(Hx, Hy) * 0.032f;
}

float ArcStrokeSdf(float Px, float Py, float ArcRad, float MidAngle, float HalfSpan, float HalfWidth) noexcept
{
    const float RelA = std::fabs(WrapAngle(std::atan2(Py, Px) - MidAngle));
    if (RelA <= HalfSpan)
    {
        return std::fabs(std::hypot(Px, Py) - ArcRad) - HalfWidth;
    }
    const float CapAx = std::cos(MidAngle - HalfSpan) * ArcRad;
    const float CapAy = std::sin(MidAngle - HalfSpan) * ArcRad;
    const float CapBx = std::cos(MidAngle + HalfSpan) * ArcRad;
    const float CapBy = std::sin(MidAngle + HalfSpan) * ArcRad;
    return std::min(std::hypot(Px - CapAx, Py - CapAy), std::hypot(Px - CapBx, Py - CapBy)) - HalfWidth;
}

float FiveVertexPolySdf(
    float Px, float Py,
    float X0, float Y0,
    float X1, float Y1,
    float X2, float Y2,
    float X3, float Y3,
    float X4, float Y4) noexcept
{
    const float Vx[5] { X0, X1, X2, X3, X4 };
    const float Vy[5] { Y0, Y1, Y2, Y3, Y4 };
    float MinD2 = (Px - Vx[0]) * (Px - Vx[0]) + (Py - Vy[0]) * (Py - Vy[0]);
    float Sgn   = 1.0f;
    for (int I = 0; I < 5; ++I)
    {
        const int   J  = (I + 4) % 5;
        const float Ex = Vx[J] - Vx[I], Ey = Vy[J] - Vy[I];
        const float Wx = Px - Vx[I],    Wy = Py - Vy[I];
        const float T  = std::clamp((Wx * Ex + Wy * Ey) / std::max(Ex * Ex + Ey * Ey, 1.0e-6f), 0.0f, 1.0f);
        const float Bx = Wx - Ex * T,   By = Wy - Ey * T;
        MinD2 = std::min(MinD2, Bx * Bx + By * By);
        const bool C1 = (Py >= Vy[I]);
        const bool C2 = (Py <  Vy[J]);
        const bool C3 = (Ex * Wy > Ey * Wx);
        if ((C1 && C2 && C3) || (!C1 && !C2 && !C3)) Sgn = -Sgn;
    }
    return Sgn * std::sqrt(MinD2);
}

float TelltalePictogramSdf(uint32_t Kind, float Px, float Py, float SubMode) noexcept
{
    constexpr float PiF = 3.14159265359f;
    constexpr float W   = 0.070f;
    if (Kind == 0u)
    {
        float D = std::min({
            std::fabs(std::hypot(Px, Py) - 0.56f) - W,
            ArcStrokeSdf(Px, Py, 0.78f, 0.0f, 0.66f, W),
            ArcStrokeSdf(Px, Py, 0.78f, PiF,  0.66f, W) });
        if (SubMode > 1.5f && SubMode < 2.5f)
        {
            D = std::min({ D,
                SegmentDist(Px, Py, 0.0f, -0.26f, 0.0f, 0.06f) - W * 1.15f,
                std::hypot(Px, Py - 0.25f) - W * 1.25f });
        }
        else if (SubMode >= 2.5f)
        {
            D = std::min({ D,
                SegmentDist(Px, Py, -0.28f,  0.06f, -0.10f,  0.28f) - W * 0.95f,
                SegmentDist(Px, Py, -0.14f,  0.14f,  0.28f, -0.16f) - W * 1.25f,
                SegmentDist(Px, Py,  0.18f, -0.10f,  0.26f, -0.32f) - W * 1.15f });
        }
        return D;
    }
    if (Kind == 1u)
    {
        float D = std::fabs(std::hypot(Px, Py) - 0.54f) - W;
        for (int K = -1; K <= 1; ++K)
        {
            const float Off = static_cast<float>(K) * 0.50f;
            D = std::min(D, ArcStrokeSdf(Px, Py, 0.78f, Off,       0.14f, W));
            D = std::min(D, ArcStrokeSdf(Px, Py, 0.78f, PiF + Off, 0.14f, W));
        }
        return D;
    }
    if (Kind == 2u)
    {
        const float Head    = std::hypot(Px, Py + 0.60f) - 0.18f;
        const float Shld    = RoundedBoxSdf(Px, Py + 0.10f, 0.32f, 0.24f, 0.12f);
        const float Legs    = RoundedBoxSdf(Px, Py - 0.46f, 0.22f, 0.22f, 0.06f);
        const float BeltGap = SegmentDist(Px, Py, -0.56f, -0.44f, 0.54f, 0.26f) - 0.125f;
        const float LapGap  = std::fabs(Py - 0.20f) - 0.095f;
        const float Body    = std::max(std::min({ Head, Shld, Legs }), -std::min(BeltGap, LapGap));
        const float StrapA  = SegmentDist(Px, Py, -0.54f, -0.42f, 0.52f, 0.24f) - 0.052f;
        const float LapB    = SegmentDist(Px, Py, -0.46f,  0.20f, 0.46f, 0.20f) - 0.050f;
        return std::min({ Body, StrapA, LapB });
    }
    if (Kind == 3u)
    {
        return std::min({
            std::fabs(RoundedBoxSdf(Px, Py - 0.10f, 0.76f, 0.46f, 0.05f)) - W * 0.92f,
            RoundedBoxSdf(Px + 0.42f, Py + 0.44f, 0.13f, 0.08f, 0.02f),
            RoundedBoxSdf(Px - 0.42f, Py + 0.44f, 0.13f, 0.08f, 0.02f),
            SegmentDist(Px, Py, -0.52f,  0.08f, -0.24f, 0.08f) - W * 0.85f,
            SegmentDist(Px, Py,  0.24f,  0.08f,  0.52f, 0.08f) - W * 0.85f,
            SegmentDist(Px, Py,  0.38f, -0.06f,  0.38f, 0.22f) - W * 0.85f });
    }
    if (Kind == 4u)
    {
        return std::min({
            std::fabs(RoundedBoxSdf(Px, Py, 0.38f, 0.72f, 0.16f)) - W * 0.92f,
            std::fabs(RoundedBoxSdf(Px, Py - 0.04f, 0.25f, 0.34f, 0.08f)) - W * 0.72f,
            SegmentDist(Px, Py, -0.38f, -0.22f, -0.78f, 0.18f) - W * 0.95f,
            SegmentDist(Px, Py,  0.38f, -0.22f,  0.78f, 0.18f) - W * 0.95f });
    }
    if (Kind == 5u)
    {
        const float CanPoly = FiveVertexPolySdf(Px, Py, -0.46f, -0.06f, 0.06f, -0.06f, 0.82f, -0.20f, 0.24f, 0.34f, -0.46f, 0.34f);
        const float CanBody = (SubMode >= 0.5f) ? CanPoly : (std::fabs(CanPoly) - W * 0.88f);
        return std::min({
            CanBody,
            UnevenDropSdf(Px - 0.80f, Py - 0.20f, 0.105f, 0.020f, 0.20f),
            SegmentDist(Px, Py, -0.18f, -0.06f, -0.18f, -0.22f) - W * 0.85f,
            SegmentDist(Px, Py, -0.33f, -0.22f, -0.03f, -0.22f) - W * 0.85f,
            SegmentDist(Px, Py, -0.46f, -0.04f, -0.76f, -0.14f) - W * 0.82f,
            SegmentDist(Px, Py, -0.76f, -0.14f, -0.70f,  0.16f) - W * 0.82f,
            SegmentDist(Px, Py, -0.70f,  0.16f, -0.46f,  0.16f) - W * 0.82f });
    }
    if (Kind == 6u)
    {
        const float Wave1 = (std::fabs(Px) <= 0.74f) ? (std::fabs(Py - (0.52f + 0.065f * std::sin(Px * 8.5f))) - W * 0.82f) : 1.0f;
        const float Wave2 = (std::fabs(Px) >= 0.25f && std::fabs(Px) <= 0.74f) ? (std::fabs(Py - (0.24f + 0.065f * std::sin(Px * 8.5f))) - W * 0.82f) : 1.0f;
        return std::min({
            SegmentDist(Px, Py, 0.0f, -0.74f, 0.0f, 0.16f) - W * 0.92f,
            std::hypot(Px, Py - 0.18f) - 0.15f,
            SegmentDist(Px, Py, 0.0f, -0.62f, 0.28f, -0.62f) - W * 0.78f,
            SegmentDist(Px, Py, 0.0f, -0.42f, 0.28f, -0.42f) - W * 0.78f,
            SegmentDist(Px, Py, 0.0f, -0.22f, 0.28f, -0.22f) - W * 0.78f,
            Wave1, Wave2 });
    }
    if (Kind == 7u)
    {
        const float Ang   = std::atan2(Py, Px);
        const float Tooth = std::clamp(std::cos(Ang * 12.0f) * 2.4f, -1.0f, 1.0f);
        return std::min({
            std::fabs(std::hypot(Px, Py) - (0.68f + 0.075f * Tooth)) - W * 0.90f,
            SegmentDist(Px, Py, 0.0f, -0.30f, 0.0f, 0.06f) - W * 1.15f,
            std::hypot(Px, Py - 0.26f) - W * 1.25f });
    }
    if (Kind == 8u)
    {
        const float Cx = -0.18f, Cy = 0.02f;
        return std::min({
            std::fabs(std::hypot(Px - Cx, Py - Cy) - 0.58f) - W * 0.92f,
            std::fabs(std::hypot(Px - Cx, Py - Cy) - 0.18f) - W * 0.82f,
            SegmentDist(Px, Py, Cx - 0.58f, Cy, Cx - 0.18f, Cy) - W * 0.82f,
            SegmentDist(Px, Py, Cx + 0.18f, Cy, Cx + 0.58f, Cy) - W * 0.82f,
            SegmentDist(Px, Py, Cx, Cy + 0.18f, Cx, Cy + 0.58f) - W * 0.82f,
            SegmentDist(Px, Py, 0.64f, -0.38f, 0.64f, 0.10f) - W * 1.15f,
            std::hypot(Px - 0.64f, Py - 0.34f) - W * 1.25f });
    }
    if (Kind == 9u)
    {
        return std::min({
            std::fabs(RoundedBoxSdf(Px, Py + 0.10f, 0.66f, 0.32f, 0.18f)) - W * 0.92f,
            SegmentDist(Px, Py, -0.44f, -0.38f, -0.44f, 0.18f) - W * 0.75f,
            SegmentDist(Px, Py, -0.22f,  0.28f,  0.18f, 0.66f) - W * 1.05f });
    }
    if (Kind == 10u)
    {
        const float Hood  = (SubMode < 0.5f)
            ? (SegmentDist(Px, Py, -0.32f, 0.02f, -0.72f, -0.28f) - W * 0.95f)
            : (SegmentDist(Px, Py, -0.74f, 0.04f, -0.32f,  0.02f) - W * 0.85f);
        const float Trunk = (SubMode >= 0.5f)
            ? (SegmentDist(Px, Py,  0.40f, 0.02f,  0.72f, -0.28f) - W * 0.95f)
            : (SegmentDist(Px, Py,  0.40f, 0.02f,  0.74f,  0.04f) - W * 0.85f);
        return std::min({
            std::fabs(std::hypot(Px + 0.44f, Py - 0.26f) - 0.16f) - W * 0.85f,
            std::fabs(std::hypot(Px - 0.44f, Py - 0.26f) - 0.16f) - W * 0.85f,
            SegmentDist(Px, Py, -0.26f,  0.26f,  0.26f,  0.26f) - W * 0.85f,
            SegmentDist(Px, Py, -0.76f,  0.24f, -0.62f,  0.24f) - W * 0.85f,
            SegmentDist(Px, Py, -0.76f,  0.24f, -0.74f,  0.04f) - W * 0.85f,
            SegmentDist(Px, Py,  0.62f,  0.24f,  0.76f,  0.24f) - W * 0.85f,
            SegmentDist(Px, Py,  0.76f,  0.24f,  0.74f,  0.04f) - W * 0.85f,
            SegmentDist(Px, Py, -0.32f,  0.02f, -0.14f, -0.24f) - W * 0.85f,
            SegmentDist(Px, Py, -0.14f, -0.24f,  0.22f, -0.24f) - W * 0.85f,
            SegmentDist(Px, Py,  0.22f, -0.24f,  0.40f,  0.02f) - W * 0.85f,
            Hood, Trunk });
    }
    if (Kind == 11u || Kind == 12u)
    {
        const float Qx   = Px;
        const float Qy   = (Kind == 11u && SubMode >= 0.5f) ? (Py + 0.24f) : Py;
        const float K    = (Kind == 11u && SubMode >= 0.5f) ? 0.74f : 0.92f;
        const float Cx   = Qx / K, Cy = Qy / K;
        const float Body = RoundedBoxSdf(Cx, Cy - 0.10f, 0.68f, 0.22f, 0.10f);
        const float CabW = std::clamp(0.46f - (Cy + 0.22f) * 0.30f, 0.28f, 0.56f);
        const float Cab  = RoundedBoxSdf(Cx, Cy + 0.22f, CabW, 0.20f, 0.08f);
        const float Tire = RoundedBoxSdf(std::fabs(Cx) - 0.52f, Cy - 0.36f, 0.13f, 0.14f, 0.04f);
        const float Hull = std::min({ Body, Cab, Tire });
        if (Kind == 12u)
        {
            const float Bolt = LightningPolygonSdf(Cx / 0.46f, (Cy + 0.02f) / 0.46f) * 0.46f;
            return std::max(Hull, -Bolt) * K;
        }
        const float WinW = std::clamp(0.35f - (Cy + 0.22f) * 0.22f, 0.20f, 0.44f);
        const float Win  = RoundedBoxSdf(Cx, Cy + 0.22f, WinW, 0.11f, 0.04f);
        const float Lamp = std::hypot(std::fabs(Cx) - 0.44f, Cy + 0.08f) - 0.085f;
        const float CarD = std::max(Hull, -std::min(Win, Lamp)) * K;
        if (SubMode >= 0.5f)
        {
            const float Sx   = 0.13f * std::sin((Py - 0.16f) * 9.5f);
            const float Skid = (Py >= 0.16f && Py <= 0.74f)
                ? (std::min(std::fabs(Px - (-0.34f + Sx)), std::fabs(Px - (0.34f + Sx))) - W * 0.92f)
                : 1.0f;
            return std::min(CarD, Skid);
        }
        return CarD;
    }
    if (Kind == 13u)
    {
        float D = std::min({
            ArcStrokeSdf(Px, Py, 0.68f, 0.0f, 0.72f, W * 0.92f),
            ArcStrokeSdf(Px, Py, 0.68f, PiF,  0.72f, W * 0.92f),
            SegmentDist(Px, Py, -0.46f,  0.52f,  0.46f,  0.52f) - W * 0.92f,
            SegmentDist(Px, Py, -0.50f, -0.46f, -0.32f, -0.46f) - W * 0.92f,
            SegmentDist(Px, Py,  0.32f, -0.46f,  0.50f, -0.46f) - W * 0.92f });
        for (int K = -2; K <= 2; ++K)
        {
            const float Cx = static_cast<float>(K) * 0.19f;
            D = std::min(D, SegmentDist(Px, Py, Cx, 0.52f, Cx, 0.64f) - W * 0.75f);
        }
        if (SubMode >= 0.5f)
        {
            D = std::min({ D,
                SegmentDist(Px, Py, 0.0f, -0.30f, 0.0f, 0.08f) - W * 1.15f,
                std::hypot(Px, Py - 0.30f) - W * 1.25f });
        }
        return D;
    }
    if (Kind == 14u)
    {
        const float Qx   = (SubMode >= 1.5f) ? -Px : Px;
        const float Qy   = Py;
        const float Lens = SegmentDist(Qx, Qy, 0.06f, -0.46f, 0.06f, 0.46f) - W * 0.90f;
        const float Dome = ArcStrokeSdf((Qx - 0.06f) * 0.76f, Qy, 0.46f, 0.0f, 1.5708f, W * 0.85f) / 0.88f;
        float D = std::min(Lens, Dome);
        if (SubMode < 0.5f)
        {
            for (int K = -2; K <= 2; ++K)
            {
                const float Ry = static_cast<float>(K) * 0.19f;
                D = std::min(D, SegmentDist(Qx, Qy, -0.74f, Ry, -0.12f, Ry) - W * 0.80f);
            }
        }
        else
        {
            for (int K = -1; K <= 1; ++K)
            {
                const float Ry = static_cast<float>(K) * 0.27f;
                D = std::min(D, SegmentDist(Qx, Qy, -0.74f, Ry + 0.16f, -0.12f, Ry) - W * 0.82f);
            }
            const float FogW = (std::fabs(Qy) <= 0.54f) ? (std::fabs(Qx - (-0.42f + 0.075f * std::sin(Qy * 8.5f))) - W * 0.82f) : 1.0f;
            D = std::min(D, FogW);
        }
        return D;
    }
    if (Kind == 15u)
    {
        float D = std::min({
            std::fabs(std::hypot(Px, Py - 0.04f) - 0.38f) - W * 0.88f,
            std::fabs(RoundedBoxSdf(Px, Py + 0.44f, 0.18f, 0.12f, 0.03f)) - W * 0.82f,
            SegmentDist(Px, Py, 0.0f, -0.14f, 0.0f, 0.08f) - W * 1.05f,
            std::hypot(Px, Py - 0.24f) - W * 1.15f });
        for (int K = 0; K < 7; ++K)
        {
            const float A  = -0.52f + static_cast<float>(K) * 0.698f;
            const float Ux = std::cos(A), Uy = std::sin(A);
            D = std::min(D, SegmentDist(Px, Py - 0.04f, Ux * 0.50f, Uy * 0.50f, Ux * 0.68f, Uy * 0.68f) - W * 0.75f);
        }
        return D;
    }
    if (Kind == 16u)
    {
        return std::min({
            std::fabs(RoundedBoxSdf(Px - 0.02f, Py - 0.08f, 0.40f, 0.28f, 0.06f)) - W * 0.88f,
            SegmentDist(Px, Py, -0.18f,  0.46f,  0.28f,  0.46f) - W * 0.85f,
            SegmentDist(Px, Py, -0.18f,  0.36f, -0.18f,  0.46f) - W * 0.85f,
            SegmentDist(Px, Py,  0.28f,  0.36f,  0.28f,  0.46f) - W * 0.85f,
            SegmentDist(Px, Py,  0.0f,  -0.20f,  0.0f,  -0.38f) - W * 0.85f,
            SegmentDist(Px, Py, -0.24f, -0.38f,  0.24f, -0.38f) - W * 0.85f,
            SegmentDist(Px, Py, -0.38f,  0.06f, -0.58f,  0.06f) - W * 0.85f,
            SegmentDist(Px, Py, -0.58f, -0.20f, -0.58f,  0.32f) - W * 0.85f,
            std::fabs(RoundedBoxSdf(Px - 0.54f, Py - 0.10f, 0.12f, 0.18f, 0.03f)) - W * 0.85f });
    }
    if (Kind == 17u)
    {
        return std::min({
            std::fabs(std::hypot(Px + 0.18f, Py - 0.10f) - 0.21f) - W * 0.88f,
            std::fabs(std::hypot(Px - 0.18f, Py - 0.10f) - 0.21f) - W * 0.88f,
            SegmentDist(Px, Py, -0.46f, -0.11f, 0.46f, -0.11f) - W * 0.88f,
            ArcStrokeSdf(Px + 0.46f, Py - 0.14f, 0.25f, -2.30f, 0.78f, W * 0.88f),
            ArcStrokeSdf(Px - 0.46f, Py - 0.14f, 0.25f, -0.84f, 0.78f, W * 0.88f) });
    }
    if (Kind == 18u)
    {
        float D = std::min({
            std::fabs(RoundedBoxSdf(Px, Py, 0.46f, 0.34f, 0.08f)) - W * 0.88f,
            SegmentDist(Px, Py, -0.78f, -0.12f, -0.46f, -0.12f) - W * 0.88f,
            SegmentDist(Px, Py,  0.46f,  0.12f,  0.76f,  0.12f) - W * 0.88f });
        for (int Ix = -1; Ix <= 1; ++Ix)
        {
            for (int Iy = -1; Iy <= 1; ++Iy)
            {
                D = std::min(D, std::hypot(Px - static_cast<float>(Ix) * 0.22f, Py - static_cast<float>(Iy) * 0.16f) - 0.048f);
            }
        }
        return D;
    }
    if (Kind == 19u)
    {
        return std::min({
            std::hypot(Px + 0.24f, Py + 0.30f) - 0.26f,
            std::hypot(Px - 0.24f, Py + 0.44f) - 0.14f,
            SegmentDist(Px, Py,  0.22f, -0.22f,  0.06f,  0.16f) - W * 1.35f,
            SegmentDist(Px, Py,  0.06f,  0.16f, -0.32f,  0.16f) - W * 1.25f,
            SegmentDist(Px, Py, -0.32f,  0.16f, -0.52f,  0.54f) - W * 1.20f,
            SegmentDist(Px, Py,  0.42f, -0.26f,  0.22f,  0.38f) - W * 0.90f });
    }
    if (Kind == 20u)
    {
        return std::min({
            ArcStrokeSdf(Px, Py - 0.48f, 0.92f, -1.5708f, 0.66f, W * 0.82f),
            ArcStrokeSdf(Px, Py - 0.48f, 0.40f, -1.5708f, 0.66f, W * 0.82f),
            SegmentDist(Px, Py - 0.48f, -0.25f, -0.31f, -0.56f, -0.73f) - W * 0.82f,
            SegmentDist(Px, Py - 0.48f,  0.25f, -0.31f,  0.56f, -0.73f) - W * 0.82f,
            SegmentDist(Px, Py, 0.0f, 0.42f, 0.0f, -0.58f) - W * 0.78f,
            ArcStrokeSdf(Px + 0.28f, Py + 0.36f, 0.28f, -0.95f, 1.05f, W * 0.78f),
            ArcStrokeSdf(Px - 0.28f, Py + 0.36f, 0.28f, -2.19f, 1.05f, W * 0.78f) });
    }
    if (Kind == 21u)
    {
        const float Cx   = (SubMode >= 0.5f) ? (Px - 0.10f) : Px;
        const float Cy   = Py;
        const float BoxR = RoundedBoxSdf(Cx + 0.10f, Cy - 0.02f, 0.28f, 0.52f, 0.06f);
        const float WinR = RoundedBoxSdf(Cx + 0.10f, Cy + 0.24f, 0.17f, 0.15f, 0.03f);
        const float Base = RoundedBoxSdf(Cx + 0.10f, Cy - 0.56f, 0.36f, 0.05f, 0.02f);
        const float CabD = (SubMode >= 0.5f)
            ? std::min(std::max(BoxR, -WinR), Base)
            : std::min({ std::fabs(BoxR) - W * 0.85f, std::fabs(WinR) - W * 0.75f, Base });
        float D = std::min({
            CabD,
            SegmentDist(Cx, Cy, 0.18f, -0.02f, 0.42f,  0.08f) - W * 0.82f,
            SegmentDist(Cx, Cy, 0.42f,  0.08f, 0.42f,  0.42f) - W * 0.82f,
            SegmentDist(Cx, Cy, 0.42f,  0.42f, 0.26f,  0.42f) - W * 0.82f,
            SegmentDist(Cx, Cy, 0.24f, -0.34f, 0.42f, -0.18f) - W * 0.85f });
        if (SubMode >= 0.5f)
        {
            D = std::min(D, FiveVertexPolySdf(Px + 0.56f, Py - 0.04f, -0.20f, 0.0f, 0.06f, -0.18f, 0.06f, 0.18f, 0.06f, 0.18f, -0.20f, 0.0f));
        }
        return D;
    }
    if (Kind == 22u)
    {
        return std::min({
            SegmentDist(Px, Py, -0.68f, 0.54f, -0.30f, -0.52f) - W * 1.05f,
            SegmentDist(Px, Py,  0.68f, 0.54f,  0.30f, -0.52f) - W * 1.05f,
            SegmentDist(Px, Py,  0.0f, -0.50f,  0.0f,  -0.28f) - W * 0.90f,
            SegmentDist(Px, Py,  0.0f, -0.10f,  0.0f,   0.14f) - W * 0.90f,
            SegmentDist(Px, Py,  0.0f,  0.32f,  0.0f,   0.56f) - W * 0.90f });
    }
    if (Kind == 23u)
    {
        const float Qx    = std::fabs(Px) - 0.46f;
        const float Shaft = RoundedBoxSdf(Qx + 0.13f, Py, 0.16f, 0.14f, 0.01f);
        const float Head  = FiveVertexPolySdf(Qx, Py, 0.0f, -0.32f, 0.34f, 0.0f, 0.0f, 0.32f, 0.0f, 0.14f, 0.0f, -0.14f);
        return std::fabs(std::min(Shaft, Head)) - W * 0.78f;
    }
    if (SubMode < 0.5f)
    {
        return std::min({
            ArcStrokeSdf(Px - 0.06f, Py - 0.08f, 0.58f, -1.5708f, 2.25f, W * 0.90f),
            SegmentDist(Px, Py,  0.06f,  0.08f, -0.26f, -0.24f) - W * 0.95f,
            SegmentDist(Px, Py, -0.72f, -0.72f, -0.42f, -0.42f) - W * 0.95f,
            SegmentDist(Px, Py, -0.42f, -0.42f, -0.62f, -0.42f) - W * 0.85f,
            SegmentDist(Px, Py, -0.42f, -0.42f, -0.42f, -0.62f) - W * 0.85f });
    }
    const float Rx   = Px - 0.02f, Ry = Py - 0.14f;
    const float Crx  = Rx * 0.94f + Ry * 0.34f;
    const float Cry  = -Rx * 0.34f + Ry * 0.94f;
    return std::min({
        SegmentDist(Px, Py, -0.74f, 0.18f, 0.68f, 0.68f) - W * 0.90f,
        ArcStrokeSdf(Px + 0.46f, Py + 0.44f, 0.24f, -1.5708f, 2.10f, W * 0.75f),
        std::fabs(RoundedBoxSdf(Crx, Cry, 0.38f, 0.13f, 0.06f)) - W * 0.80f,
        std::fabs(RoundedBoxSdf(Crx, Cry + 0.16f, 0.22f, 0.10f, 0.05f)) - W * 0.75f });
}

float SampleBilinearRed01(std::span<const uint8_t> Texels, uint32_t W, uint32_t H, float U, float V) noexcept
{
    const float Fx = std::clamp(U, 0.0f, 1.0f) * static_cast<float>(W - 1u);
    const float Fy = std::clamp(V, 0.0f, 1.0f) * static_cast<float>(H - 1u);
    const uint32_t X0 = static_cast<uint32_t>(Fx);
    const uint32_t Y0 = static_cast<uint32_t>(Fy);
    const uint32_t X1 = std::min(W - 1u, X0 + 1u);
    const uint32_t Y1 = std::min(H - 1u, Y0 + 1u);
    const float Tx = Fx - static_cast<float>(X0);
    const float Ty = Fy - static_cast<float>(Y0);
    auto At = [&](uint32_t X, uint32_t Y) -> float
    {
        return static_cast<float>(Texels[(static_cast<std::size_t>(Y) * W + X) * 4u]) / 255.0f;
    };
    const float Top = At(X0, Y0) * (1.0f - Tx) + At(X1, Y0) * Tx;
    const float Bot = At(X0, Y1) * (1.0f - Tx) + At(X1, Y1) * Tx;
    return Top * (1.0f - Ty) + Bot * Ty;
}

void SampleBilinearRgba01(
    std::span<const uint8_t> Texels,
    uint32_t                 W,
    uint32_t                 H,
    float                    U,
    float                    V,
    float&                   OutR,
    float&                   OutG,
    float&                   OutB,
    float&                   OutA) noexcept
{
    const float Fx = std::clamp(U, 0.0f, 1.0f) * static_cast<float>(W - 1u);
    const float Fy = std::clamp(V, 0.0f, 1.0f) * static_cast<float>(H - 1u);
    const uint32_t X0 = static_cast<uint32_t>(Fx);
    const uint32_t Y0 = static_cast<uint32_t>(Fy);
    const uint32_t X1 = std::min(W - 1u, X0 + 1u);
    const uint32_t Y1 = std::min(H - 1u, Y0 + 1u);
    const float Tx = Fx - static_cast<float>(X0);
    const float Ty = Fy - static_cast<float>(Y0);
    auto SampleChan = [&](uint32_t C) -> float
    {
        const float P00 = static_cast<float>(Texels[(static_cast<std::size_t>(Y0) * W + X0) * 4u + C]) / 255.0f;
        const float P10 = static_cast<float>(Texels[(static_cast<std::size_t>(Y0) * W + X1) * 4u + C]) / 255.0f;
        const float P01 = static_cast<float>(Texels[(static_cast<std::size_t>(Y1) * W + X0) * 4u + C]) / 255.0f;
        const float P11 = static_cast<float>(Texels[(static_cast<std::size_t>(Y1) * W + X1) * 4u + C]) / 255.0f;
        const float Top = P00 * (1.0f - Tx) + P10 * Tx;
        const float Bot = P01 * (1.0f - Tx) + P11 * Tx;
        return Top * (1.0f - Ty) + Bot * Ty;
    };
    OutR = SampleChan(0u);
    OutG = SampleChan(1u);
    OutB = SampleChan(2u);
    OutA = SampleChan(3u);
}

//------------------------------------------------------------------------------------------------------------------------
//                          3D CONTROLVEHICLE (.FACE) BINARY LOADER & 2X2 SSAA STUDIO RASTERIZER
//------------------------------------------------------------------------------------------------------------------------

struct Vec3f
{
    float X = 0.0f;
    float Y = 0.0f;
    float Z = 0.0f;
};

inline Vec3f Add3(Vec3f A, Vec3f B) noexcept { return { A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
inline Vec3f Sub3(Vec3f A, Vec3f B) noexcept { return { A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
inline Vec3f Scale3(Vec3f A, float S) noexcept { return { A.X * S, A.Y * S, A.Z * S }; }
inline float Dot3(Vec3f A, Vec3f B) noexcept { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
inline Vec3f Cross3(Vec3f A, Vec3f B) noexcept
{
    return {
        A.Y * B.Z - A.Z * B.Y,
        A.Z * B.X - A.X * B.Z,
        A.X * B.Y - A.Y * B.X
    };
}
inline Vec3f Normalize3(Vec3f V) noexcept
{
    const float L = std::sqrt(Dot3(V, V));
    return (L > 1.0e-7f) ? Scale3(V, 1.0f / L) : Vec3f { 0.0f, 0.0f, 1.0f };
}

struct StudioTriangle
{
    Vec3f    P[3] {};
    Vec3f    N[3] {};
    uint32_t Family = 0u;
};

struct DecodedFacetMesh
{
    std::vector<StudioTriangle> Triangles {};
};

bool LoadFacetBinaryMesh(const std::filesystem::path& FilePath, Vec3f PositionOffset, float UniformScale, DecodedFacetMesh& OutMesh)
{
    std::ifstream In(FilePath, std::ios::binary | std::ios::ate);
    if (!In) return false;
    const std::streamsize TotalBytes = In.tellg();
    if (TotalBytes < 48) return false;
    In.seekg(0, std::ios::beg);
    std::vector<uint8_t> Bytes(static_cast<std::size_t>(TotalBytes));
    if (!In.read(reinterpret_cast<char*>(Bytes.data()), TotalBytes)) return false;

    if (Bytes[0] != 'F' || Bytes[1] != 'C' || Bytes[2] != 'T' || Bytes[3] != '1') return false;

    auto ReadU32 = [&](std::size_t Off) -> uint32_t
    {
        uint32_t V = 0u;
        std::memcpy(&V, Bytes.data() + Off, sizeof(uint32_t));
        return V;
    };
    auto ReadF32 = [&](std::size_t Off) -> float
    {
        float V = 0.0f;
        std::memcpy(&V, Bytes.data() + Off, sizeof(float));
        return V;
    };

    const uint32_t VertexCount = ReadU32(4u);
    const uint32_t FaceCount   = ReadU32(8u);
    const uint32_t Flags       = ReadU32(12u);

    std::size_t Cursor = 48u;
    const std::size_t PosBytes = static_cast<std::size_t>(VertexCount) * 12u;
    const std::size_t IdxBytes = static_cast<std::size_t>(FaceCount) * 12u;
    const std::size_t FamBytes = static_cast<std::size_t>(FaceCount) * 4u;
    if (Cursor + PosBytes + IdxBytes + FamBytes > Bytes.size()) return false;

    std::vector<Vec3f> Positions(VertexCount);
    for (uint32_t V = 0u; V < VertexCount; ++V)
    {
        Positions[V] = {
            ReadF32(Cursor + V * 12u + 0u) * UniformScale + PositionOffset.X,
            ReadF32(Cursor + V * 12u + 4u) * UniformScale + PositionOffset.Y,
            ReadF32(Cursor + V * 12u + 8u) * UniformScale + PositionOffset.Z
        };
    }
    Cursor += PosBytes;

    std::vector<std::array<uint32_t, 3>> Faces(FaceCount);
    for (uint32_t F = 0u; F < FaceCount; ++F)
    {
        Faces[F][0] = ReadU32(Cursor + F * 12u + 0u);
        Faces[F][1] = ReadU32(Cursor + F * 12u + 4u);
        Faces[F][2] = ReadU32(Cursor + F * 12u + 8u);
    }
    Cursor += IdxBytes;

    std::vector<uint32_t> Families(FaceCount);
    for (uint32_t F = 0u; F < FaceCount; ++F)
    {
        Families[F] = ReadU32(Cursor + F * 4u);
    }
    Cursor += FamBytes;

    const bool HasCornerNormals = ((Flags & 1u) != 0u) && (Cursor + static_cast<std::size_t>(FaceCount) * 36u <= Bytes.size());

    std::vector<Vec3f> FaceNormals(FaceCount);
    std::vector<std::vector<uint32_t>> VertexAdj(VertexCount);
    if (!HasCornerNormals)
    {
        for (uint32_t F = 0u; F < FaceCount; ++F)
        {
            const Vec3f A = Positions[Faces[F][0]];
            const Vec3f B = Positions[Faces[F][1]];
            const Vec3f C = Positions[Faces[F][2]];
            FaceNormals[F] = Normalize3(Cross3(Sub3(B, A), Sub3(C, A)));
            VertexAdj[Faces[F][0]].push_back(F);
            VertexAdj[Faces[F][1]].push_back(F);
            VertexAdj[Faces[F][2]].push_back(F);
        }
    }

    const float CosCrease = std::cos(38.0f * 3.14159265f / 180.0f);
    OutMesh.Triangles.resize(FaceCount);
    for (uint32_t F = 0u; F < FaceCount; ++F)
    {
        StudioTriangle Tri {};
        Tri.Family = Families[F];
        for (int C = 0; C < 3; ++C)
        {
            const uint32_t Vi = Faces[F][static_cast<std::size_t>(C)];
            Tri.P[C] = Positions[Vi];
            if (HasCornerNormals)
            {
                const std::size_t Noff = Cursor + (static_cast<std::size_t>(F) * 3u + static_cast<std::size_t>(C)) * 12u;
                Tri.N[C] = Normalize3({ ReadF32(Noff + 0u), ReadF32(Noff + 4u), ReadF32(Noff + 8u) });
            }
            else
            {
                const Vec3f RefN = FaceNormals[F];
                Vec3f Sum {};
                for (uint32_t Other : VertexAdj[Vi])
                {
                    if (Families[Other] == Tri.Family && Dot3(RefN, FaceNormals[Other]) >= CosCrease)
                    {
                        Sum = Add3(Sum, FaceNormals[Other]);
                    }
                }
                Tri.N[C] = Normalize3((Dot3(Sum, Sum) > 1.0e-6f) ? Sum : RefN);
            }
        }
        OutMesh.Triangles[F] = Tri;
    }
    return true;
}

void AppendRoundedBoxTriangles(
    std::vector<StudioTriangle>& Out,
    float Cx, float Cy, float Cz,
    float Hx, float Hy, float Hz,
    float TiltPitchRad,
    uint32_t Family)
{
    const float Cp = std::cos(TiltPitchRad);
    const float Sp = std::sin(TiltPitchRad);
    auto Xform = [&](float X, float Y, float Z) -> Vec3f
    {
        return { Cx + (X * Cp - Z * Sp), Cy + Y, Cz + (X * Sp + Z * Cp) };
    };
    auto Nform = [&](float Nx, float Ny, float Nz) -> Vec3f
    {
        return Normalize3({ Nx * Cp - Nz * Sp, Ny, Nx * Sp + Nz * Cp });
    };
    struct FaceDef { float N[3]; float C[4][3]; };
    const FaceDef BoxFaces[6] = {
        { {  0,  0,  1 }, { { -Hx, -Hy,  Hz }, {  Hx, -Hy,  Hz }, {  Hx,  Hy,  Hz }, { -Hx,  Hy,  Hz } } },
        { {  0,  0, -1 }, { { -Hx,  Hy, -Hz }, {  Hx,  Hy, -Hz }, {  Hx, -Hy, -Hz }, { -Hx, -Hy, -Hz } } },
        { {  1,  0,  0 }, { {  Hx, -Hy, -Hz }, {  Hx,  Hy, -Hz }, {  Hx,  Hy,  Hz }, {  Hx, -Hy,  Hz } } },
        { { -1,  0,  0 }, { { -Hx,  Hy, -Hz }, { -Hx, -Hy, -Hz }, { -Hx, -Hy,  Hz }, { -Hx,  Hy,  Hz } } },
        { {  0,  1,  0 }, { { -Hx,  Hy, -Hz }, { -Hx,  Hy,  Hz }, {  Hx,  Hy,  Hz }, {  Hx,  Hy, -Hz } } },
        { {  0, -1,  0 }, { { -Hx, -Hy,  Hz }, { -Hx, -Hy, -Hz }, {  Hx, -Hy, -Hz }, {  Hx, -Hy,  Hz } } },
    };
    for (const auto& F : BoxFaces)
    {
        const Vec3f N = Nform(F.N[0], F.N[1], F.N[2]);
        const Vec3f P0 = Xform(F.C[0][0], F.C[0][1], F.C[0][2]);
        const Vec3f P1 = Xform(F.C[1][0], F.C[1][1], F.C[1][2]);
        const Vec3f P2 = Xform(F.C[2][0], F.C[2][1], F.C[2][2]);
        const Vec3f P3 = Xform(F.C[3][0], F.C[3][1], F.C[3][2]);
        Out.push_back({ { P0, P1, P2 }, { N, N, N }, Family });
        Out.push_back({ { P0, P2, P3 }, { N, N, N }, Family });
    }
}

struct VehicleStudioAssets
{
    DecodedFacetMesh Body {};
    DecodedFacetMesh Rim {};
    DecodedFacetMesh Tyre {};
    DecodedFacetMesh SeatCushion {};
    DecodedFacetMesh SeatBackrest {};
    DecodedFacetMesh CabinTub {};
    DecodedFacetMesh UnitBoxMetal {};
    DecodedFacetMesh UnitBoxEmber {};

    bool LoadFromDisk()
    {
        constexpr float BodyZOffset   = 0.41715f;
        constexpr float RimToHubScale = 0.34460f / 0.344818f;
        if (!LoadFacetBinaryMesh("Content/Geometry/Vehicles/ControlVehicleBody.face", { 0.0f, 0.0f, BodyZOffset }, 1.0f, Body)) return false;
        if (!LoadFacetBinaryMesh("Content/Geometry/Vehicles/ControlVehicleRim.face",  { 0.0f, 0.0f, 0.0f }, RimToHubScale, Rim)) return false;
        if (!LoadFacetBinaryMesh("Content/Geometry/Vehicles/ControlVehicleTyre.face", { 0.0f, 0.0f, 0.0f }, 1.0f, Tyre)) return false;

        AppendRoundedBoxTriangles(SeatCushion.Triangles,  0.0f,  0.0f,   0.07f, 0.27f, 0.25f, 0.065f, -0.06f, 20u);
        AppendRoundedBoxTriangles(SeatCushion.Triangles,  0.02f,  0.235f, 0.12f, 0.24f, 0.045f, 0.055f, -0.06f, 21u);
        AppendRoundedBoxTriangles(SeatCushion.Triangles,  0.02f, -0.235f, 0.12f, 0.24f, 0.045f, 0.055f, -0.06f, 21u);

        AppendRoundedBoxTriangles(SeatBackrest.Triangles, 0.0f,  0.0f,   0.31f, 0.062f, 0.235f, 0.29f, 0.0f, 20u);
        AppendRoundedBoxTriangles(SeatBackrest.Triangles, 0.03f,  0.225f, 0.27f, 0.065f, 0.048f, 0.21f, 0.0f, 21u);
        AppendRoundedBoxTriangles(SeatBackrest.Triangles, 0.03f, -0.225f, 0.27f, 0.065f, 0.048f, 0.21f, 0.0f, 21u);
        AppendRoundedBoxTriangles(SeatBackrest.Triangles, 0.01f,  0.0f,   0.69f, 0.050f, 0.125f, 0.095f, 0.08f, 21u);

        AppendRoundedBoxTriangles(CabinTub.Triangles, -0.15f, 0.0f, 0.45f, 1.32f, 0.90f, 0.035f, 0.0f, 22u);
        AppendRoundedBoxTriangles(CabinTub.Triangles, -0.05f, 0.0f, 0.59f, 0.84f, 0.12f, 0.115f, 0.0f, 22u);
        AppendRoundedBoxTriangles(CabinTub.Triangles,  0.76f, 0.0f, 0.92f, 0.22f, 0.86f, 0.15f, -0.16f, 22u);

        AppendRoundedBoxTriangles(UnitBoxMetal.Triangles, 0.0f, 0.0f, 0.0f, 0.08f, 0.08f, 0.14f, 0.0f, 10u);
        AppendRoundedBoxTriangles(UnitBoxEmber.Triangles, 0.0f, 0.0f, 0.0f, 0.10f, 0.10f, 0.14f, 0.0f, 23u);
        return true;
    }
};

void RenderControlVehicleStudioRgba8(
    const VehicleStudioAssets&         Assets,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Config,
    uint32_t                           OutW,
    uint32_t                           OutH,
    std::vector<uint8_t>&              OutRgba8)
{
    const uint32_t SsW = OutW * 2u;
    const uint32_t SsH = OutH * 2u;
    const std::size_t TotalSs = static_cast<std::size_t>(SsW) * SsH;
    std::vector<float> ColorSs(TotalSs * 4u, 0.0f);
    std::vector<float> DepthSs(TotalSs, 1.0e9f);

    static constexpr float AmbientPalette[6][3] = {
        { 0.95f, 0.35f, 0.16f }, // 0: Obsidian Ember
        { 0.40f, 0.80f, 1.00f }, // 1: Ice Cyan
        { 0.98f, 0.80f, 0.40f }, // 2: Champagne Gold
        { 0.30f, 0.90f, 0.68f }, // 3: Emerald Mint
        { 0.74f, 0.52f, 1.00f }, // 4: Ultraviolet
        { 0.68f, 0.46f, 1.00f },
    };
    const uint32_t AmbIdx = std::min<uint32_t>(Config.CabinAmbientColorIndex, 5u);
    const Vec3f AmbientCol { AmbientPalette[AmbIdx][0], AmbientPalette[AmbIdx][1], AmbientPalette[AmbIdx][2] };

    float RideHeightM = Config.SuspensionHeaveMeters;
    if (std::fabs(RideHeightM) < 1.0e-4f && std::fabs(Config.RideHeightMillimeters) > 0.5f)
    {
        RideHeightM = (Config.RideHeightMillimeters / 45.0f) * 0.21f;
    }

    float HeadPower = 0.72f;
    if (Config.HeadlampMode == ExteriorHeadlampMode::Off)             HeadPower = 0.0f;
    else if (Config.HeadlampMode == ExteriorHeadlampMode::LowBeam)    HeadPower = 0.42f;
    else if (Config.HeadlampMode == ExteriorHeadlampMode::MatrixAuto) HeadPower = 0.78f;
    else if (Config.HeadlampMode == ExteriorHeadlampMode::LaserHigh)  HeadPower = 1.18f;

    int   FloorMode  = 2;
    bool  XrayCabin  = false;
    float Yaw        = 0.58f + Config.VehicleStudioYawRad;
    float Pitch      = 0.22f + Config.VehicleStudioPitchRad;
    float Dist       = 8.65f;
    Vec3f Target     { 0.06f, 0.0f, 0.74f };
    float FovDeg     = 25.0f;
    float ViewAspect = static_cast<float>(OutW) / static_cast<float>(OutH);

    if (Config.ActivePage == HmiPageCategory::AppLauncherHome)
    {
        FloorMode  = 1; // Transparent alpha-composited stage over Android wallpaper!
        Yaw        = 0.58f + Config.VehicleStudioYawRad;
        Pitch      = std::clamp(0.18f + Config.VehicleStudioPitchRad, 0.05f, 0.68f);
        Dist       = 8.65f;
        Target     = { 0.06f, 0.0f, 0.74f };
        FovDeg     = 25.0f;
        ViewAspect = 1060.0f / 424.0f;
    }
    else if (Config.ActivePage == HmiPageCategory::VehicleCustomizerApp)
    {
        ViewAspect = 952.0f / 304.0f;
        if (Config.CustomizerSection == VehicleCustomizerSection::ExteriorCabinLighting)
        {
            FloorMode = 2;
            Yaw       = 0.56f + Config.VehicleStudioYawRad;
            Pitch     = std::clamp(0.34f + Config.VehicleStudioPitchRad, 0.08f, 0.82f);
            Dist      = 9.60f;
            Target    = { 0.95f, 0.0f, 0.62f };
            FovDeg    = 22.0f;
        }
        else if (Config.CustomizerSection == VehicleCustomizerSection::AdaptiveAirSuspension)
        {
            FloorMode = 3;
            Yaw       = 1.38f + Config.VehicleStudioYawRad;
            Pitch     = std::clamp(0.09f + Config.VehicleStudioPitchRad, 0.03f, 0.58f);
            Dist      = 7.95f;
            Target    = { 0.04f, 0.0f, 0.78f };
            FovDeg    = 21.0f;
        }
        else
        {
            FloorMode = 6;
            XrayCabin = true;
            Yaw       = 1.18f + Config.VehicleStudioYawRad;
            Pitch     = std::clamp(0.31f + Config.VehicleStudioPitchRad, 0.10f, 0.85f);
            Dist      = 7.45f;
            Target    = { -0.08f, 0.0f, 0.82f };
            FovDeg    = 22.5f;
        }
    }
    else if (Config.ActivePage == HmiPageCategory::CabinClimate)
    {
        FloorMode  = 6;
        XrayCabin  = true;
        Yaw        = 1.32f + Config.VehicleStudioYawRad;
        Pitch      = 0.42f;
        Dist       = 7.40f;
        Target     = { -0.02f, 0.0f, 0.88f };
        FovDeg     = 22.5f;
        ViewAspect = 600.0f / 332.0f;
    }
    else if (Config.ActivePage == HmiPageCategory::CameraTelemetry)
    {
        FloorMode  = 4;
        Yaw        = 3.14159265f - 0.42f;
        Pitch      = 0.24f;
        Dist       = 8.20f;
        Target     = { -0.40f, 0.0f, 0.72f };
        FovDeg     = 28.0f;
        ViewAspect = 836.0f / 456.0f;
    }
    else if (Config.ActivePage == HmiPageCategory::ArcadeRacerApp)
    {
        if (Config.ArcadeSelectedGame == ArcadeGameSelection::TougeDriftArena)       FloorMode = 7;
        else if (Config.ArcadeSelectedGame == ArcadeGameSelection::ParktronicSlalom) FloorMode = 8;
        else                                                                         FloorMode = 5;
        FovDeg     = (FloorMode == 5) ? 38.0f : 34.0f;
        ViewAspect = 1232.0f / 608.0f;
    }

    Vec3f Eye {};
    if (FloorMode == 5)
    {
        const float PlayerY = Config.ArcadeLateralMeters;
        Eye    = { -9.40f, PlayerY * 0.55f, 3.35f };
        Target = { 10.50f, PlayerY * 0.28f, 0.75f };
    }
    else if (FloorMode == 7)
    {
        const float VelAng = std::atan2(Config.ArcadeDriftVelY, Config.ArcadeDriftVelX);
        Eye    = { Config.ArcadeDriftPosX - std::cos(VelAng - 0.32f) * 11.8f, Config.ArcadeDriftPosY - std::sin(VelAng - 0.32f) * 11.8f, 5.40f };
        Target = { Config.ArcadeDriftPosX + std::cos(VelAng) * 3.2f,          Config.ArcadeDriftPosY + std::sin(VelAng) * 3.2f,          0.75f };
    }
    else if (FloorMode == 8)
    {
        Eye    = { Config.ArcadeSlalomPosX - 10.6f, Config.ArcadeSlalomPosY * 0.55f - 4.2f, 6.80f };
        Target = { Config.ArcadeSlalomPosX +  4.8f, Config.ArcadeSlalomPosY * 0.35f,        0.65f };
    }
    else
    {
        Eye = {
            Target.X + Dist * std::cos(Pitch) * std::cos(Yaw),
            Target.Y + Dist * std::cos(Pitch) * std::sin(Yaw),
            Target.Z + Dist * std::sin(Pitch)
        };
    }

    const Vec3f CamFwd   = Normalize3(Sub3(Target, Eye));
    const Vec3f CamRight = Normalize3(Cross3(CamFwd, { 0.0f, 0.0f, 1.0f }));
    const Vec3f CamUp    = Cross3(CamRight, CamFwd);
    const float TanHalfFovY = std::tan(0.5f * FovDeg * 3.14159265f / 180.0f);
    const float TanHalfFovX = TanHalfFovY * ViewAspect;

    // 1. Analytic ray-traced studio backdrop + floor ground plane (Z = 0.0) in 2x2 SSAA!
    for (uint32_t Py = 0u; Py < SsH; ++Py)
    {
        // OpenGL bottom-up convention (row 0 = bottom, row SsH-1 = top) to match InstrumentPrimitiveShaders!
        const float NdcY = ((static_cast<float>(Py) + 0.5f) / static_cast<float>(SsH)) * 2.0f - 1.0f;
        for (uint32_t Px = 0u; Px < SsW; ++Px)
        {
            const float NdcX = ((static_cast<float>(Px) + 0.5f) / static_cast<float>(SsW)) * 2.0f - 1.0f;
            const std::size_t Idx = static_cast<std::size_t>(Py) * SsW + Px;

            const Vec3f RayDir = Normalize3(Add3(CamFwd, Add3(Scale3(CamRight, NdcX * TanHalfFovX), Scale3(CamUp, NdcY * TanHalfFovY))));

            float BgR = 0.0f, BgG = 0.0f, BgB = 0.0f, BgA = 0.0f;
            if (FloorMode != 1)
            {
                const float SkyT = std::clamp(NdcY * 0.5f + 0.5f, 0.0f, 1.0f);
                if (FloorMode == 5)
                {
                    BgR = 0.020f + 0.035f * (1.0f - SkyT);
                    BgG = 0.042f + 0.095f * (1.0f - SkyT);
                    BgB = 0.095f + 0.165f * (1.0f - SkyT);
                }
                else
                {
                    BgR = 0.024f + 0.032f * SkyT;
                    BgG = 0.034f + 0.048f * SkyT;
                    BgB = 0.052f + 0.074f * SkyT;
                }
                BgA = 1.0f;
            }

            // Intersect Z = 0 studio floor / highway asphalt
            if (RayDir.Z < -1.0e-4f && Eye.Z > 0.0f)
            {
                const float HitT = -Eye.Z / RayDir.Z;
                if (HitT > 0.1f && HitT < 90.0f)
                {
                    const float Wx = Eye.X + RayDir.X * HitT;
                    const float Wy = Eye.Y + RayDir.Y * HitT;
                    const float R  = std::hypot(Wx, Wy);

                    if (FloorMode == 1)
                    {
                        // Transparent Android Home plinth + soft ambient contact shadow + welcome carpet!
                        const float Shadow = std::exp(-std::pow(Wx / 2.75f, 2.0f) - std::pow(Wy / 1.18f, 2.0f));
                        const float Ring1  = std::clamp(1.0f - std::fabs(R - 3.38f) / 0.055f, 0.0f, 1.0f);
                        const float Ring2  = std::clamp(1.0f - std::fabs(R - 2.68f) / 0.035f, 0.0f, 1.0f);
                        const float Disc   = std::clamp(1.0f - (R - 2.8f) / 1.4f, 0.0f, 1.0f) * 0.24f;
                        float Carpet = 0.0f;
                        if (Config.WelcomeLightCarpetActive)
                        {
                            const float SdX = std::fabs(Wx + 0.10f) - 1.55f;
                            const float SdY = std::fabs(std::fabs(Wy) - 1.55f) - 0.34f;
                            if (SdX < 0.0f && SdY < 0.0f)
                            {
                                const float Chev = 0.55f + 0.45f * std::sin(Wx * 9.0f - std::fabs(Wy) * 4.0f);
                                Carpet = Chev * 0.46f;
                            }
                        }
                        float HeadPool = 0.0f;
                        if (HeadPower > 0.05f && Wx > 2.6f)
                        {
                            const float Dx = Wx - 2.95f;
                            const float Spread = 0.45f + Dx * 0.32f;
                            HeadPool = (std::exp(-std::pow((Wy - 0.84f) / Spread, 2.0f)) + std::exp(-std::pow((Wy + 0.84f) / Spread, 2.0f)))
                                     * std::exp(-Dx * 0.30f) * HeadPower * 0.40f;
                        }
                        const float Alpha = std::clamp(Shadow * 0.68f + Disc + Ring1 * 0.55f + Ring2 * 0.32f + Carpet + HeadPool * 0.72f, 0.0f, 0.90f);
                        if (Alpha > 1.0e-3f)
                        {
                            const float GlowW = Ring1 * 0.62f + Ring2 * 0.34f + Carpet;
                            const float Pr = 0.015f * Shadow + AmbientCol.X * GlowW + 0.90f * HeadPool;
                            const float Pg = 0.022f * Shadow + AmbientCol.Y * GlowW + 0.96f * HeadPool;
                            const float Pb = 0.036f * Shadow + AmbientCol.Z * GlowW + 1.00f * HeadPool;
                            BgR = Pr;
                            BgG = Pg;
                            BgB = Pb;
                            BgA = Alpha; // Premultiplied RGB!
                        }
                    }
                    else if (FloorMode == 5 && std::fabs(Wy) < 8.4f && Wx > -14.0f && Wx < 72.0f)
                    {
                        DepthSs[Idx] = HitT;
                        const float RoadMask = std::clamp((6.6f - std::fabs(Wy)) * 3.0f, 0.0f, 1.0f);
                        float Fr = 0.055f * RoadMask + 0.022f * (1.0f - RoadMask);
                        float Fg = 0.068f * RoadMask + 0.032f * (1.0f - RoadMask);
                        float Fb = 0.092f * RoadMask + 0.048f * (1.0f - RoadMask);
                        const float EdgeLine = std::clamp(1.0f - std::fabs(std::fabs(Wy) - 6.30f) / 0.10f, 0.0f, 1.0f);
                        Fr += 0.22f * EdgeLine; Fg += 0.74f * EdgeLine; Fb += 0.96f * EdgeLine;
                        const float ScrollX = Wx + Config.ArcadeRoadScroll01 * 5.0f;
                        const float DashOn = (std::fmod(std::fabs(ScrollX), 5.0f) < 2.2f) ? 1.0f : 0.0f;
                        for (float Ly : { -1.68f, 1.68f })
                        {
                            const float Lm = std::clamp(1.0f - std::fabs(Wy - Ly) / 0.075f, 0.0f, 1.0f) * DashOn;
                            Fr += 0.62f * Lm; Fg += 0.72f * Lm; Fb += 0.86f * Lm;
                        }
                        const float Fog = std::clamp((HitT - 24.0f) / 54.0f, 0.0f, 1.0f);
                        BgR = Fr * (1.0f - Fog) + BgR * Fog;
                        BgG = Fg * (1.0f - Fog) + BgG * Fog;
                        BgB = Fb * (1.0f - Fog) + BgB * Fog;
                        BgA = 1.0f;
                    }
                    else if (FloorMode == 7 && R < 28.0f)
                    {
                        DepthSs[Idx] = HitT;
                        float Fr = 0.038f, Fg = 0.040f, Fb = 0.048f;
                        if (R > 6.0f && R < 15.2f)
                        {
                            Fr = 0.062f; Fg = 0.065f; Fb = 0.076f;
                            const float Groove = std::exp(-std::pow((R - 9.85f) * 3.0f, 2.0f)) * 0.35f
                                               + std::exp(-std::pow((R - 11.25f) * 3.0f, 2.0f)) * 0.35f;
                            Fr *= (1.0f - Groove); Fg *= (1.0f - Groove); Fb *= (1.0f - Groove);
                            const float Kerb = std::max(std::clamp(1.0f - std::fabs(R - 6.2f) / 0.24f, 0.0f, 1.0f),
                                                        std::clamp(1.0f - std::fabs(R - 14.8f) / 0.24f, 0.0f, 1.0f));
                            Fr += AmbientCol.X * Kerb * 0.85f; Fg += AmbientCol.Y * Kerb * 0.85f; Fb += AmbientCol.Z * Kerb * 0.85f;
                        }
                        for (int Z = 0; Z < 4; ++Z)
                        {
                            const float Za = static_cast<float>(Z) * 1.5707963f;
                            const float Zd = std::hypot(Wx - std::cos(Za) * 10.6f, Wy - std::sin(Za) * 10.6f);
                            const float Ring = std::clamp(1.0f - std::fabs(Zd - 2.35f) / 0.16f, 0.0f, 1.0f);
                            const bool Act = (static_cast<int>(Config.ArcadeDriftTargetZone % 4u) == Z);
                            const float Fill = Act ? (std::clamp(1.0f - Zd / 2.35f, 0.0f, 1.0f) * 0.36f) : 0.0f;
                            Fr += (Act ? AmbientCol.X : 0.42f) * (Ring + Fill);
                            Fg += (Act ? AmbientCol.Y : 0.45f) * (Ring + Fill);
                            Fb += (Act ? AmbientCol.Z : 0.52f) * (Ring + Fill);
                        }
                        BgR = std::min(1.0f, Fr); BgG = std::min(1.0f, Fg); BgB = std::min(1.0f, Fb); BgA = 1.0f;
                    }
                    else if (FloorMode == 8 && std::fabs(Wy) < 12.0f && Wx > -22.0f && Wx < 24.0f)
                    {
                        DepthSs[Idx] = HitT;
                        float Fr = 0.056f, Fg = 0.060f, Fb = 0.070f;
                        const float Gx = std::fabs(Wx * 0.5f - std::round(Wx * 0.5f));
                        const float Gy = std::fabs(Wy * 0.5f - std::round(Wy * 0.5f));
                        const float Grid = std::max(std::clamp(1.0f - Gx / 0.02f, 0.0f, 1.0f), std::clamp(1.0f - Gy / 0.02f, 0.0f, 1.0f)) * 0.14f;
                        Fr += Grid; Fg += Grid; Fb += Grid * 1.2f;
                        const float Wall = std::clamp(1.0f - std::fabs(std::fabs(Wy) - 6.5f) / 0.16f, 0.0f, 1.0f);
                        Fr += AmbientCol.X * Wall * 0.8f; Fg += AmbientCol.Y * Wall * 0.8f; Fb += AmbientCol.Z * Wall * 0.8f;
                        const float BayBox = std::max(std::fabs(Wx - 12.8f) - 3.3f, std::fabs(Wy) - 1.75f);
                        const float BayEdge = std::clamp(1.0f - std::fabs(BayBox) / 0.16f, 0.0f, 1.0f);
                        const float BayFill = (BayBox < 0.0f) ? 0.24f : 0.0f;
                        Fr += 0.24f * (BayEdge + BayFill); Fg += 0.94f * (BayEdge + BayFill); Fb += 0.64f * (BayEdge + BayFill);
                        BgR = std::min(1.0f, Fr); BgG = std::min(1.0f, Fg); BgB = std::min(1.0f, Fb); BgA = 1.0f;
                    }
                    else if (FloorMode != 5 && R < 16.0f)
                    {
                        DepthSs[Idx] = HitT;
                        const float Falloff = std::clamp(1.0f - (R - 3.5f) / 11.5f, 0.0f, 1.0f);
                        const float Shadow  = std::exp(-std::pow(Wx / 2.75f, 2.0f) - std::pow(Wy / 1.18f, 2.0f));
                        float Fr = (0.046f + 0.022f * Falloff) * (1.0f - 0.68f * Shadow);
                        float Fg = (0.058f + 0.030f * Falloff) * (1.0f - 0.68f * Shadow);
                        float Fb = (0.080f + 0.044f * Falloff) * (1.0f - 0.68f * Shadow);

                        const float Gx = std::fabs(Wx - std::round(Wx));
                        const float Gy = std::fabs(Wy - std::round(Wy));
                        const float Grid = std::max(std::clamp(1.0f - Gx / 0.018f, 0.0f, 1.0f), std::clamp(1.0f - Gy / 0.018f, 0.0f, 1.0f)) * Falloff * 0.22f;
                        Fr += AmbientCol.X * Grid; Fg += AmbientCol.Y * Grid; Fb += AmbientCol.Z * Grid;

                        if (FloorMode == 3)
                        {
                            // Ride height ground laser datum line
                            const float Laser = std::clamp(1.0f - std::fabs(Wy + 1.30f) / 0.032f, 0.0f, 1.0f) * std::clamp(1.0f - std::fabs(Wx) / 3.4f, 0.0f, 1.0f);
                            Fr += 0.20f * Laser; Fg += 0.88f * Laser; Fb += 1.00f * Laser;
                        }
                        if (HeadPower > 0.05f && Wx > 2.7f)
                        {
                            const float Dx = Wx - 2.95f;
                            const float Spread = 0.42f + Dx * (Config.HeadlampMode == ExteriorHeadlampMode::LaserHigh ? 0.24f : 0.36f);
                            const float Pool = (std::exp(-std::pow((Wy - 0.84f) / Spread, 2.0f)) + std::exp(-std::pow((Wy + 0.84f) / Spread, 2.0f)))
                                             * std::exp(-Dx * (Config.HeadlampMode == ExteriorHeadlampMode::LaserHigh ? 0.15f : 0.28f)) * HeadPower;
                            Fr += 0.78f * Pool; Fg += 0.91f * Pool; Fb += 1.00f * Pool;
                        }
                        if (Wx < -2.75f)
                        {
                            const float Dx = -2.95f - Wx;
                            const float Tail = std::exp(-std::pow(Wy / (0.85f + Dx * 0.35f), 2.0f)) * std::exp(-Dx * 0.55f) * 0.42f;
                            Fr += 0.95f * Tail; Fg += 0.12f * Tail; Fb += 0.16f * Tail;
                        }
                        if (Config.WelcomeLightCarpetActive && FloorMode == 2)
                        {
                            const float SdX = std::fabs(Wx + 0.10f) - 1.55f;
                            const float SdY = std::fabs(std::fabs(Wy) - 1.55f) - 0.34f;
                            if (SdX < 0.0f && SdY < 0.0f)
                            {
                                const float Chev = (0.55f + 0.45f * std::sin(Wx * 9.5f - std::fabs(Wy) * 4.0f)) * 0.55f;
                                Fr += AmbientCol.X * Chev; Fg += AmbientCol.Y * Chev; Fb += AmbientCol.Z * Chev;
                            }
                        }
                        BgR = std::min(1.0f, Fr);
                        BgG = std::min(1.0f, Fg);
                        BgB = std::min(1.0f, Fb);
                        BgA = 1.0f;
                    }
                }
            }

            ColorSs[Idx * 4u + 0u] = BgR;
            ColorSs[Idx * 4u + 1u] = BgG;
            ColorSs[Idx * 4u + 2u] = BgB;
            ColorSs[Idx * 4u + 3u] = BgA;
        }
    }

    // 2. Rasterize 3D triangles with perspective-correct depth + PBR clearcoat studio shading!
    const Vec3f KeyDir  = Normalize3({ 0.48f, 0.52f, 0.71f });
    const Vec3f FillDir = Normalize3({ -0.62f, -0.44f, 0.65f });

    auto RasterizeMeshInstance = [&](
        const DecodedFacetMesh& Mesh,
        Vec3f Translate,
        float YawInst,
        float RollSpin,
        float MirrorY,
        float PitchInst,
        Vec3f BodyPaintOverride,
        bool  UseBodyOverride,
        bool  ApplyXrayCutaway)
    {
        const float Cy = std::cos(YawInst), Sy = std::sin(YawInst);
        const float Cr = std::cos(RollSpin), Sr = std::sin(RollSpin);
        const float Cp = std::cos(PitchInst), Sp = std::sin(PitchInst);

        auto TransformPos = [&](Vec3f P) -> Vec3f
        {
            P.Y *= MirrorY;
            // Pitch around Y (for seat recline or wheel spin!)
            const float X1 = P.X * Cp + P.Z * Sp;
            const float Z1 = -P.X * Sp + P.Z * Cp;
            // Wheel spin around Y if RollSpin != 0
            const float X2 = X1 * Cr - Z1 * Sr;
            const float Z2 = X1 * Sr + Z1 * Cr;
            // Yaw around Z
            const float X3 = X2 * Cy - P.Y * Sy;
            const float Y3 = X2 * Sy + P.Y * Cy;
            return { X3 + Translate.X, Y3 + Translate.Y, Z2 + Translate.Z };
        };
        auto TransformNrm = [&](Vec3f N) -> Vec3f
        {
            N.Y *= MirrorY;
            const float X1 = N.X * Cp + N.Z * Sp;
            const float Z1 = -N.X * Sp + N.Z * Cp;
            const float X2 = X1 * Cr - Z1 * Sr;
            const float Z2 = X1 * Sr + Z1 * Cr;
            const float X3 = X2 * Cy - N.Y * Sy;
            const float Y3 = X2 * Sy + N.Y * Cy;
            return Normalize3({ X3, Y3, Z2 });
        };

        for (const StudioTriangle& SrcTri : Mesh.Triangles)
        {
            const uint32_t Fam = SrcTri.Family;
            if (ApplyXrayCutaway && (Fam == 6u || Fam == 7u || Fam == 9u))
            {
                const float AvgZ = (SrcTri.P[0].Z + SrcTri.P[1].Z + SrcTri.P[2].Z) / 3.0f;
                const float AvgX = (SrcTri.P[0].X + SrcTri.P[1].X + SrcTri.P[2].X) / 3.0f;
                const float AvgY = (SrcTri.P[0].Y + SrcTri.P[1].Y + SrcTri.P[2].Y) / 3.0f;
                if (AvgZ > 1.06f && AvgX > -1.30f && AvgX < 1.15f) continue;
                if (AvgY > 0.36f && AvgZ > 0.56f && AvgX > -1.10f && AvgX < 0.98f) continue;
            }

            Vec3f Wp[3];
            Vec3f Wn[3];
            float CamZ[3];
            float Sx[3], SyPx[3];
            bool Behind = false;
            for (int K = 0; K < 3; ++K)
            {
                const int Idx = (MirrorY < 0.0f) ? (K == 1 ? 2 : (K == 2 ? 1 : 0)) : K;
                Wp[K] = TransformPos(SrcTri.P[Idx]);
                Wn[K] = TransformNrm(SrcTri.N[Idx]);
                const Vec3f Rel = Sub3(Wp[K], Eye);
                const float Cz  = Dot3(Rel, CamFwd);
                if (Cz <= 0.18f) { Behind = true; break; }
                CamZ[K] = Cz;
                const float NdcX = Dot3(Rel, CamRight) / (Cz * TanHalfFovX);
                const float NdcY = Dot3(Rel, CamUp)    / (Cz * TanHalfFovY);
                Sx[K]   = (NdcX * 0.5f + 0.5f) * static_cast<float>(SsW);
                SyPx[K] = (NdcY * 0.5f + 0.5f) * static_cast<float>(SsH);
            }
            if (Behind) continue;

            const float Area2 = (Sx[1] - Sx[0]) * (SyPx[2] - SyPx[0]) - (SyPx[1] - SyPx[0]) * (Sx[2] - Sx[0]);
            if (std::fabs(Area2) < 1.0e-4f) continue;
            // Allow double-sided rendering in X-ray cutaway so inner B-pillar/door shell shades cleanly; cull backfaces otherwise
            if (!ApplyXrayCutaway && Area2 < 0.0f) continue;
            const float InvArea2 = 1.0f / Area2;

            const int MinX = std::max(0, static_cast<int>(std::floor(std::min({ Sx[0], Sx[1], Sx[2] }))));
            const int MaxX = std::min(static_cast<int>(SsW) - 1, static_cast<int>(std::ceil(std::max({ Sx[0], Sx[1], Sx[2] }))));
            const int MinY = std::max(0, static_cast<int>(std::floor(std::min({ SyPx[0], SyPx[1], SyPx[2] }))));
            const int MaxY = std::min(static_cast<int>(SsH) - 1, static_cast<int>(std::ceil(std::max({ SyPx[0], SyPx[1], SyPx[2] }))));
            if (MinX > MaxX || MinY > MaxY) continue;

            for (int Py = MinY; Py <= MaxY; ++Py)
            {
                const float Fy = static_cast<float>(Py) + 0.5f;
                for (int Px = MinX; Px <= MaxX; ++Px)
                {
                    const float Fx = static_cast<float>(Px) + 0.5f;
                    const float W0 = ((Sx[1] - Fx) * (SyPx[2] - Fy) - (SyPx[1] - Fy) * (Sx[2] - Fx)) * InvArea2;
                    const float W1 = ((Sx[2] - Fx) * (SyPx[0] - Fy) - (SyPx[2] - Fy) * (Sx[0] - Fx)) * InvArea2;
                    const float W2 = 1.0f - W0 - W1;
                    if (W0 < 0.0f || W1 < 0.0f || W2 < 0.0f) continue;

                    const float InvZ = W0 / CamZ[0] + W1 / CamZ[1] + W2 / CamZ[2];
                    const float HitDist = 1.0f / InvZ;
                    const std::size_t PIdx = static_cast<std::size_t>(Py) * SsW + static_cast<std::size_t>(Px);
                    if (HitDist >= DepthSs[PIdx]) continue;
                    DepthSs[PIdx] = HitDist;

                    const float B0 = (W0 / CamZ[0]) * HitDist;
                    const float B1 = (W1 / CamZ[1]) * HitDist;
                    const float B2 = (W2 / CamZ[2]) * HitDist;

                    const Vec3f WorldP = Add3(Scale3(Wp[0], B0), Add3(Scale3(Wp[1], B1), Scale3(Wp[2], B2)));
                    Vec3f N = Normalize3(Add3(Scale3(Wn[0], B0), Add3(Scale3(Wn[1], B1), Scale3(Wn[2], B2))));
                    const Vec3f V = Normalize3(Sub3(Eye, WorldP));
                    if (Dot3(N, V) < 0.0f) N = Scale3(N, -1.0f);

                    Vec3f Albedo { 0.18f, 0.24f, 0.34f };
                    float Rough = 0.28f;
                    float Metal = 0.65f;
                    float Coat  = 0.85f;
                    Vec3f Emiss {};

                    if (Fam == 6u) // Liquid Titanium-Sapphire Body Coat
                    {
                        Albedo = UseBodyOverride ? BodyPaintOverride : Vec3f { 0.16f, 0.29f, 0.48f };
                        Rough  = 0.16f; Metal = 0.78f; Coat = 1.0f;
                    }
                    else if (Fam == 7u) // Smoked Acoustic Glass Canopy
                    {
                        Albedo = { 0.03f, 0.06f, 0.10f };
                        Rough  = 0.06f; Metal = 0.10f; Coat = 1.0f;
                        Emiss  = Scale3(AmbientCol, 0.08f);
                    }
                    else if (Fam == 8u || Fam == 15u) // Carbon Aero Splitters & Diffuser
                    {
                        Albedo = { 0.048f, 0.055f, 0.068f };
                        Rough  = 0.36f; Metal = 0.35f; Coat = 0.38f;
                    }
                    else if (Fam == 9u) // Satin Graphite / Tyre Sidewall
                    {
                        const bool IsTyre = (&Mesh == &Assets.Tyre);
                        Albedo = IsTyre ? Vec3f { 0.032f, 0.035f, 0.040f } : Vec3f { 0.085f, 0.100f, 0.125f };
                        Rough  = IsTyre ? 0.72f : 0.32f;
                        Metal  = IsTyre ? 0.08f : 0.65f;
                        Coat   = IsTyre ? 0.05f : 0.35f;
                    }
                    else if (Fam == 10u || Fam == 12u) // Machined Forged Alloy Rims & Grille Trim
                    {
                        Albedo = { 0.66f, 0.71f, 0.79f };
                        Rough  = 0.18f; Metal = 0.92f; Coat = 0.65f;
                    }
                    else if (Fam == 13u) // Matrix / Laser Headlight LEDs
                    {
                        Albedo = { 0.12f, 0.16f, 0.22f };
                        Rough  = 0.08f; Coat = 1.0f;
                        Emiss  = Scale3({ 0.84f, 0.95f, 1.00f }, HeadPower * 1.45f);
                    }
                    else if (Fam == 14u) // Full-Width Crimson Taillight Bar
                    {
                        Albedo = { 0.22f, 0.03f, 0.04f };
                        Rough  = 0.10f; Coat = 1.0f;
                        Emiss  = { 1.00f, 0.14f, 0.18f };
                    }
                    else if (Fam == 20u) // Perforated Nappa Leather Seat Center + Massage/Thermal Glow
                    {
                        Albedo = { 0.15f, 0.18f, 0.24f };
                        Rough  = 0.44f; Metal = 0.08f; Coat = 0.16f;
                        if (Config.SeatMassageMode > 0u)
                        {
                            const float Wave = 0.5f + 0.5f * std::sin(WorldP.Z * 22.0f - static_cast<float>(Reading.ElapsedSeconds) * 4.0f);
                            Emiss = Scale3(AmbientCol, 0.18f * Wave * (static_cast<float>(Config.SeatMassageMode) / 2.0f));
                        }
                        if (Config.LeftSeatHeatLevel > 0u)
                        {
                            Emiss = Add3(Emiss, Scale3({ 0.96f, 0.42f, 0.22f }, 0.06f * static_cast<float>(Config.LeftSeatHeatLevel)));
                        }
                    }
                    else if (Fam == 21u) // Seat Bolster + Ambient Piping
                    {
                        Albedo = { 0.22f, 0.26f, 0.34f };
                        Rough  = 0.38f; Metal = 0.12f; Coat = 0.22f;
                        Emiss  = Scale3(AmbientCol, 0.09f);
                    }
                    else if (Fam == 22u) // Cabin Tub & Ambient Footwell Wash
                    {
                        Albedo = { 0.048f, 0.056f, 0.072f };
                        Rough  = 0.55f; Metal = 0.18f; Coat = 0.12f;
                        const float Wash = std::clamp(1.0f - std::fabs(WorldP.Z - 0.54f) * 2.6f, 0.0f, 1.0f);
                        Emiss  = Scale3(AmbientCol, 0.24f * Wash);
                    }
                    else if (Fam == 23u) // Glowing Pneumatic Air-Spring Sleeve & Pylon Beacon
                    {
                        Albedo = AmbientCol;
                        Rough  = 0.12f; Metal = 0.25f; Coat = 1.0f;
                        Emiss  = Scale3(AmbientCol, 1.15f);
                    }

                    const float NdL1  = std::max(Dot3(N, KeyDir), 0.0f);
                    const float NdL2  = std::max(Dot3(N, FillDir), 0.0f);
                    const float NdV   = std::max(Dot3(N, V), 0.02f);
                    const float Fres  = std::pow(1.0f - NdV, 4.0f);
                    const Vec3f H1    = Normalize3(Add3(KeyDir, V));
                    const Vec3f H2    = Normalize3(Add3(FillDir, V));
                    const float SpecP = 18.0f + (1.0f - Rough) * 140.0f;
                    const float Spec1 = std::pow(std::max(Dot3(N, H1), 0.0f), SpecP) * (0.35f + 0.95f * Coat);
                    const float Spec2 = std::pow(std::max(Dot3(N, H2), 0.0f), SpecP * 0.55f) * 0.38f;

                    // Overhead softbox reflection strip on clearcoat!
                    const Vec3f Refl  = Sub3(Scale3(N, 2.0f * Dot3(N, V)), V);
                    const float Strip1 = std::clamp((Refl.Z - 0.36f) / 0.42f, 0.0f, 1.0f)
                                       * std::clamp(1.0f - std::fabs(Refl.Y) / 0.68f, 0.0f, 1.0f) * Coat;
                    const float Strip2 = std::clamp(1.0f - std::fabs(Refl.Z - 0.16f) / 0.11f, 0.0f, 1.0f) * Coat * 0.52f;

                    const float Hemi = 0.5f + 0.5f * N.Z;
                    const Vec3f SkyAmb = {
                        0.06f + (0.20f - 0.06f) * Hemi,
                        0.08f + (0.28f - 0.08f) * Hemi,
                        0.12f + (0.42f - 0.12f) * Hemi
                    };
                    const Vec3f Diff = Scale3(Albedo, 1.0f - 0.55f * Metal);
                    Vec3f Col {};
                    Col.X = Diff.X * (SkyAmb.X + 0.95f * NdL1 + 0.34f * NdL2) + (Albedo.X * Metal + 0.38f) * (Spec1 + Spec2) + (0.78f * Strip1 + 0.55f * Strip2) + AmbientCol.X * Fres * 0.42f + Emiss.X;
                    Col.Y = Diff.Y * (SkyAmb.Y + 0.97f * NdL1 + 0.38f * NdL2) + (Albedo.Y * Metal + 0.40f) * (Spec1 + Spec2) + (0.88f * Strip1 + 0.72f * Strip2) + AmbientCol.Y * Fres * 0.42f + Emiss.Y;
                    Col.Z = Diff.Z * (SkyAmb.Z + 1.00f * NdL1 + 0.46f * NdL2) + (Albedo.Z * Metal + 0.44f) * (Spec1 + Spec2) + (1.00f * Strip1 + 0.95f * Strip2) + AmbientCol.Z * Fres * 0.42f + Emiss.Z;

                    // Soft Filmic ACES-like tone map so highlights stay crisp without clipping
                    auto Tone = [](float X) -> float { return std::clamp((X * (2.51f * X + 0.03f)) / (X * (2.43f * X + 0.59f) + 0.14f), 0.0f, 1.0f); };
                    ColorSs[PIdx * 4u + 0u] = Tone(Col.X);
                    ColorSs[PIdx * 4u + 1u] = Tone(Col.Y);
                    ColorSs[PIdx * 4u + 2u] = Tone(Col.Z);
                    ColorSs[PIdx * 4u + 3u] = 1.0f;
                }
            }
        }
    };

    auto DrawCompleteVehicle = [&](Vec3f Pos, float CarYaw, float RideZ, float WheelSpin, Vec3f PaintCol, bool UseOverride, bool Cutaway, float BodyPitch = 0.0f, bool ShowStruts = false)
    {
        RasterizeMeshInstance(Assets.Body, { Pos.X, Pos.Y, Pos.Z + RideZ }, CarYaw, 0.0f, 1.0f, BodyPitch, PaintCol, UseOverride, Cutaway);

        static constexpr struct { float X; float Y; float Z; float MirrorY; } Hubs[4] = {
            {  1.7274f,  1.0475f, 0.50855f,  1.0f },
            {  1.7274f, -1.0475f, 0.50855f, -1.0f },
            { -1.6686f,  1.0475f, 0.50855f,  1.0f },
            { -1.6686f, -1.0475f, 0.50855f, -1.0f },
        };
        const float Cy = std::cos(CarYaw), Sy = std::sin(CarYaw);
        for (const auto& H : Hubs)
        {
            const Vec3f HubWorld {
                Pos.X + (H.X * Cy - H.Y * Sy),
                Pos.Y + (H.X * Sy + H.Y * Cy),
                Pos.Z + H.Z
            };
            RasterizeMeshInstance(Assets.Tyre, HubWorld, CarYaw, WheelSpin, H.MirrorY, 0.0f, PaintCol, false, false);
            RasterizeMeshInstance(Assets.Rim,  HubWorld, CarYaw, WheelSpin, H.MirrorY, 0.0f, PaintCol, false, false);

            if (ShowStruts)
            {
                const float StrutY = H.Y - H.MirrorY * 0.18f;
                const Vec3f StrutBase {
                    Pos.X + (H.X * Cy - StrutY * Sy),
                    Pos.Y + (H.X * Sy + StrutY * Cy),
                    Pos.Z + H.Z + 0.14f
                };
                const Vec3f StrutTop {
                    StrutBase.X,
                    StrutBase.Y,
                    std::max(Pos.Z + H.Z + 0.22f, Pos.Z + 0.82f + RideZ)
                };
                RasterizeMeshInstance(Assets.UnitBoxMetal, StrutBase, CarYaw, 0.0f, 1.0f, 0.0f, PaintCol, false, false);
                RasterizeMeshInstance(Assets.UnitBoxEmber, StrutTop,  CarYaw, 0.0f, 1.0f, 0.0f, PaintCol, false, false);
            }
        }

        if (Cutaway)
        {
            RasterizeMeshInstance(Assets.CabinTub, { Pos.X, Pos.Y, Pos.Z + RideZ }, CarYaw, 0.0f, 1.0f, 0.0f, PaintCol, false, false);
            const float SlideM     = (Config.SeatSlideNormalized - 0.5f) * 0.22f;
            const float ReclineRad = -(Config.SeatReclineDegrees * 3.14159265f / 180.0f);
            const float FrontX     = 0.08f - SlideM;
            for (float SideY : { 0.43f, -0.43f })
            {
                RasterizeMeshInstance(Assets.SeatCushion,  { Pos.X + FrontX,        Pos.Y + SideY, Pos.Z + RideZ + 0.50f }, CarYaw, 0.0f, 1.0f, 0.0f,       PaintCol, false, false);
                RasterizeMeshInstance(Assets.SeatBackrest, { Pos.X + FrontX - 0.21f, Pos.Y + SideY, Pos.Z + RideZ + 0.55f }, CarYaw, 0.0f, 1.0f, ReclineRad, PaintCol, false, false);
            }
            const float RearRec = -0.30f;
            for (float SideY : { 0.42f, -0.42f })
            {
                RasterizeMeshInstance(Assets.SeatCushion,  { Pos.X - 0.84f, Pos.Y + SideY, Pos.Z + RideZ + 0.53f }, CarYaw, 0.0f, 1.0f, 0.0f,    PaintCol, false, false);
                RasterizeMeshInstance(Assets.SeatBackrest, { Pos.X - 1.05f, Pos.Y + SideY, Pos.Z + RideZ + 0.58f }, CarYaw, 0.0f, 1.0f, RearRec, PaintCol, false, false);
            }
        }
    };

    if (FloorMode == 5)
    {
        const float PlayerY   = Config.ArcadeLateralMeters;
        const float SpinAngle = Config.ArcadeRoadScroll01 * 6.2831853f;
        DrawCompleteVehicle({ 0.0f, PlayerY, 0.0f }, 0.0f, -0.04f, SpinAngle, { 0.82f, 0.84f, 0.88f }, true, false);

        static constexpr Vec3f RivalPaints[3] = {
            { 0.92f, 0.24f, 0.18f },
            { 0.24f, 0.62f, 0.94f },
            { 0.92f, 0.72f, 0.22f },
        };
        for (std::size_t R = 0u; R < 3u; ++R)
        {
            const float Prog = Config.ArcadeTrafficProgress01[R];
            if (Prog < 0.0f || Prog > 1.08f) continue;
            const float RivalX = 54.0f * (0.90f - Prog);
            const float RivalY = -(static_cast<float>(Config.ArcadeTrafficLane[R]) - 1.0f) * 3.35f;
            DrawCompleteVehicle({ RivalX, RivalY, 0.0f }, 0.0f, 0.0f, SpinAngle * 0.8f, RivalPaints[R], true, false);
        }
    }
    else if (FloorMode == 7)
    {
        const float SpinAngle = Config.ArcadeRoadScroll01 * 6.2831853f;
        DrawCompleteVehicle(
            { Config.ArcadeDriftPosX, Config.ArcadeDriftPosY, 0.0f },
            Config.ArcadeDriftHeadingRad, -0.05f, SpinAngle,
            { 0.95f, 0.35f, 0.16f }, true, false, -0.015f, false);
    }
    else if (FloorMode == 8)
    {
        const float StageShift = static_cast<float>(Config.ArcadeSlalomStageIndex % 3u) * 0.85f;
        const std::array<std::pair<float, float>, 3u> Pylons {{
            { -5.0f,  2.1f - StageShift },
            {  1.2f, -2.2f + StageShift },
            {  7.2f,  1.9f - StageShift * 0.5f },
        }};
        for (const auto& Pyl : Pylons)
        {
            for (int Stack = 0; Stack < 4; ++Stack)
            {
                RasterizeMeshInstance(
                    (Stack == 3) ? Assets.UnitBoxEmber : Assets.UnitBoxMetal,
                    { Pyl.first, Pyl.second, 0.20f + static_cast<float>(Stack) * 0.30f },
                    0.0f, 0.0f, 1.0f, 0.0f, {}, false, false);
            }
        }
        const float SpinAngle = Config.ArcadeRoadScroll01 * 6.2831853f;
        DrawCompleteVehicle(
            { Config.ArcadeSlalomPosX, Config.ArcadeSlalomPosY, 0.0f },
            Config.ArcadeSlalomHeadingRad, 0.0f, SpinAngle,
            { 0.78f, 0.82f, 0.88f }, true, false);
    }
    else
    {
        DrawCompleteVehicle(
            { 0.0f, 0.0f, 0.0f }, 0.0f, RideHeightM, 0.0f,
            {}, false, XrayCabin, Config.SuspensionPitchRad, (FloorMode == 3));
    }

    // 3. 2x2 SSAA Box Downsample into OutRgba8 (OpenGL bottom-up row order)
    OutRgba8.resize(static_cast<std::size_t>(OutW) * OutH * 4u);
    for (uint32_t Y = 0u; Y < OutH; ++Y)
    {
        for (uint32_t X = 0u; X < OutW; ++X)
        {
            float Sum[4] { 0.0f, 0.0f, 0.0f, 0.0f };
            for (uint32_t Dy = 0u; Dy < 2u; ++Dy)
            {
                for (uint32_t Dx = 0u; Dx < 2u; ++Dx)
                {
                    const std::size_t SIdx = (static_cast<std::size_t>(Y * 2u + Dy) * SsW + (X * 2u + Dx)) * 4u;
                    Sum[0] += ColorSs[SIdx + 0u];
                    Sum[1] += ColorSs[SIdx + 1u];
                    Sum[2] += ColorSs[SIdx + 2u];
                    Sum[3] += ColorSs[SIdx + 3u];
                }
            }
            const std::size_t DIdx = (static_cast<std::size_t>(Y) * OutW + X) * 4u;
            for (int C = 0; C < 4; ++C)
            {
                OutRgba8[DIdx + static_cast<std::size_t>(C)] = static_cast<uint8_t>(std::lround(std::clamp(Sum[C] * 0.25f, 0.0f, 1.0f) * 255.0f));
            }
        }
    }
}

void RasterizePrimitiveStreamReference(
    const InstrumentPrimitiveBuffer& Buffer,
    const ProceduralTypefaceSheet&   Typeface,
    std::span<const uint8_t>         WaveformTexels,
    const RgbaColor&                 BackdropClear,
    std::vector<uint8_t>&            OutRgba8,
    std::span<const uint8_t>         StudioTexels = {},
    uint32_t                         StudioWidth  = 0u,
    uint32_t                         StudioHeight = 0u)
{
    const uint32_t W = Buffer.QueryWidthPx();
    const uint32_t H = Buffer.QueryHeightPx();
    std::vector<float> Accum(static_cast<std::size_t>(W) * H * 4u, 0.0f);
    for (std::size_t P = 0u; P < static_cast<std::size_t>(W) * H; ++P)
    {
        Accum[P * 4u + 0u] = BackdropClear.Red;
        Accum[P * 4u + 1u] = BackdropClear.Green;
        Accum[P * 4u + 2u] = BackdropClear.Blue;
        Accum[P * 4u + 3u] = BackdropClear.Alpha;
    }

    const auto SheetTexels = Typeface.InspectRgba8Texels();

    for (const InstrumentPrimitiveEntry& E : Buffer.InspectEntries())
    {
        const uint32_t Cat = static_cast<uint32_t>(E.ShapeParameters0[0] + 0.5f);
        const float HaloPad = (Cat == 0u || Cat == 1u) ? std::max(0.0f, E.ShapeParameters1[1]) : 6.0f;
        const float Dilate  = 3.0f + HaloPad;
        const float Cx      = E.BoundsCenterHalf[0];
        const float Cy      = E.BoundsCenterHalf[1];
        const float Hx      = E.BoundsCenterHalf[2];
        const float Hy      = E.BoundsCenterHalf[3];
        const float MaxSpan = (Cat != 5u && Cat != 1u && Cat != 2u && Cat != 3u && std::fabs(E.ShapeParameters0[1]) > 1.0e-4f)
            ? std::hypot(Hx + Dilate, Hy + Dilate)
            : 0.0f;

        const int MinX = std::max(0, static_cast<int>(std::floor(std::max(E.ClipScissorRect[0], Cx - (MaxSpan > 0.0f ? MaxSpan : (Hx + Dilate))))));
        const int MaxX = std::min(static_cast<int>(W) - 1, static_cast<int>(std::ceil(std::min(E.ClipScissorRect[2], Cx + (MaxSpan > 0.0f ? MaxSpan : (Hx + Dilate))))));
        const int MinY = std::max(0, static_cast<int>(std::floor(std::max(E.ClipScissorRect[1], Cy - (MaxSpan > 0.0f ? MaxSpan : (Hy + Dilate))))));
        const int MaxY = std::min(static_cast<int>(H) - 1, static_cast<int>(std::ceil(std::min(E.ClipScissorRect[3], Cy + (MaxSpan > 0.0f ? MaxSpan : (Hy + Dilate))))));

        const float RotAngle = (Cat != 5u && Cat != 1u && Cat != 2u && Cat != 3u) ? E.ShapeParameters0[1] : 0.0f;
        const float CosR     = std::cos(-RotAngle);
        const float SinR     = std::sin(-RotAngle);

        for (int Py = MinY; Py <= MaxY; ++Py)
        {
            const float SurfY = static_cast<float>(Py) + 0.5f;
            for (int Px = MinX; Px <= MaxX; ++Px)
            {
                const float SurfX = static_cast<float>(Px) + 0.5f;
                const float ClipD = std::max(
                    std::max(E.ClipScissorRect[0] - SurfX, SurfX - E.ClipScissorRect[2]),
                    std::max(E.ClipScissorRect[1] - SurfY, SurfY - E.ClipScissorRect[3]));
                const float ScissorW = std::clamp(0.5f - ClipD, 0.0f, 1.0f);
                if (ScissorW <= 1.0e-4f) continue;

                const float RawX = SurfX - Cx;
                const float RawY = SurfY - Cy;
                const float Lx   = (std::fabs(RotAngle) > 1.0e-4f) ? (RawX * CosR - RawY * SinR) : RawX;
                const float Ly   = (std::fabs(RotAngle) > 1.0e-4f) ? (RawX * SinR + RawY * CosR) : RawY;

                float OutR = 0.0f, OutG = 0.0f, OutB = 0.0f, OutA = 0.0f;

                if (Cat == 0u)
                {
                    float Sd = 0.0f;
                    if (E.ShapeParameters1[3] >= 0.5f)
                    {
                        const float Ch   = std::min(E.ShapeParameters0[2], std::min(Hx, Hy));
                        const float Ax   = std::fabs(Lx);
                        const float Ay   = std::fabs(Ly);
                        const float BoxD = std::max(Ax - Hx, Ay - Hy);
                        const float BevD = ((Ax - Hx) + (Ay - Hy) + Ch) * 0.70710678f;
                        Sd = (Ch > 0.01f) ? std::max(BoxD, BevD) : BoxD;
                    }
                    else
                    {
                        Sd = RoundedBoxSdf(Lx, Ly, Hx, Hy, E.ShapeParameters0[2]);
                    }
                    const float OuterOp = std::clamp(0.5f - Sd, 0.0f, 1.0f);
                    float GradT = 0.0f;
                    if (E.ShapeParameters1[0] > 0.5f && E.ShapeParameters1[0] < 1.5f)
                        GradT = std::clamp((Ly + Hy) / std::max(2.0f * Hy, 1.0f), 0.0f, 1.0f);
                    else if (E.ShapeParameters1[0] >= 1.5f && E.ShapeParameters1[0] < 2.5f)
                        GradT = std::clamp((Lx + Hx) / std::max(2.0f * Hx, 1.0f), 0.0f, 1.0f);
                    else if (E.ShapeParameters1[0] >= 2.5f)
                        GradT = std::clamp(std::hypot(Lx / std::max(Hx, 1.0f), Ly / std::max(Hy, 1.0f)), 0.0f, 1.0f);

                    float Ir = (E.ShapeParameters0[3] > 0.05f) ? E.PrimaryRgba[0] : (E.PrimaryRgba[0] + (E.SecondaryRgba[0] - E.PrimaryRgba[0]) * GradT);
                    float Ig = (E.ShapeParameters0[3] > 0.05f) ? E.PrimaryRgba[1] : (E.PrimaryRgba[1] + (E.SecondaryRgba[1] - E.PrimaryRgba[1]) * GradT);
                    float Ib = (E.ShapeParameters0[3] > 0.05f) ? E.PrimaryRgba[2] : (E.PrimaryRgba[2] + (E.SecondaryRgba[2] - E.PrimaryRgba[2]) * GradT);
                    float Ia = (E.ShapeParameters0[3] > 0.05f) ? E.PrimaryRgba[3] : (E.PrimaryRgba[3] + (E.SecondaryRgba[3] - E.PrimaryRgba[3]) * GradT);

                    if (E.ShapeParameters1[2] > 1.25f)
                    {
                        const float Pitch = E.ShapeParameters1[2];
                        const float Gx = std::fmod(SurfX + 512.0f, Pitch) / Pitch - 0.5f;
                        const float Gy = std::fmod(SurfY + 512.0f, Pitch) / Pitch - 0.5f;
                        const float Dd = std::hypot(Gx, Gy) * Pitch - (Pitch * 0.28f);
                        const float Dm = std::clamp(0.5f - Dd / 0.80f, 0.0f, 1.0f);
                        Ir = (Ir * 0.14f) + (Ir - Ir * 0.14f) * Dm;
                        Ig = (Ig * 0.14f) + (Ig - Ig * 0.14f) * Dm;
                        Ib = (Ib * 0.14f) + (Ib - Ib * 0.14f) * Dm;
                        Ia = (Ia * 0.92f) + (Ia - Ia * 0.92f) * Dm;
                    }

                    float Fr = Ir, Fg = Ig, Fb = Ib, Fa = Ia;
                    if (E.ShapeParameters0[3] > 0.05f)
                    {
                        const float Bm = std::clamp(0.5f + (Sd + E.ShapeParameters0[3]), 0.0f, 1.0f);
                        Fr = Ir + (E.SecondaryRgba[0] - Ir) * Bm;
                        Fg = Ig + (E.SecondaryRgba[1] - Ig) * Bm;
                        Fb = Ib + (E.SecondaryRgba[2] - Ib) * Bm;
                        Fa = Ia + (E.SecondaryRgba[3] - Ia) * Bm;
                    }
                    const float Halo = (E.ShapeParameters1[1] > 0.25f && Sd > 0.0f)
                        ? std::exp(-Sd / std::max(E.ShapeParameters1[1] * 0.45f, 0.5f)) * 0.35f * E.PrimaryRgba[3]
                        : 0.0f;
                    OutA = std::clamp(Fa * OuterOp + Halo, 0.0f, 1.0f);
                    OutR = Fr; OutG = Fg; OutB = Fb;
                }
                else if (Cat == 1u)
                {
                    const float FiligreeMode = E.ShapeParameters0[1];
                    const float InR   = E.ShapeParameters0[2];
                    const float OutRad= E.ShapeParameters0[3];
                    const float MeanR = 0.5f * (InR + OutRad);
                    const float HalfW = std::max(0.5f, 0.5f * (OutRad - InR));
                    const float SAng  = E.ShapeParameters1[0];
                    const float Swp   = E.ShapeParameters1[1];
                    const float AbsSw = std::clamp(std::fabs(Swp), 1.0e-4f, 6.2830f);
                    const float RelM  = WrapAngle(std::atan2(Ly, Lx) - (SAng + 0.5f * Swp));
                    const float Prog  = std::clamp((Swp >= 0.0f ? (RelM + 0.5f * AbsSw) : (0.5f * AbsSw - RelM)) / AbsSw, 0.0f, 1.0f);
                    float Sd = 0.0f;
                    if (std::fabs(RelM) <= 0.5f * AbsSw)
                    {
                        Sd = std::fabs(std::hypot(Lx, Ly) - MeanR) - HalfW;
                    }
                    else
                    {
                        const float Ea = SAng, Eb = SAng + Swp;
                        if (E.ShapeParameters1[3] >= 0.5f)
                        {
                            Sd = std::min(
                                std::hypot(Lx - std::cos(Ea) * MeanR, Ly - std::sin(Ea) * MeanR),
                                std::hypot(Lx - std::cos(Eb) * MeanR, Ly - std::sin(Eb) * MeanR)) - HalfW;
                        }
                        else
                        {
                            Sd = std::min(
                                SegmentDist(Lx, Ly, std::cos(Ea) * InR, std::sin(Ea) * InR, std::cos(Ea) * OutRad, std::sin(Ea) * OutRad),
                                SegmentDist(Lx, Ly, std::cos(Eb) * InR, std::sin(Eb) * InR, std::cos(Eb) * OutRad, std::sin(Eb) * OutRad)) - 0.5f;
                        }
                    }
                    const float Core = std::clamp(0.5f - Sd, 0.0f, 1.0f);
                    if (FiligreeMode >= 0.5f)
                    {
                        const float SpanR = std::max(OutRad - InR, 1.0f);
                        const float Rad   = std::hypot(Lx, Ly);
                        const float Ur    = std::clamp((Rad - InR) / SpanR, 0.0f, 1.0f);
                        const float Theta = std::atan2(Ly, Lx);
                        constexpr float HalfPi = 1.57079632679f;
                        constexpr float TwoPi  = 6.28318530718f;

                        const float RingDist = std::min({
                            std::fabs(Ur - 0.018f), std::fabs(Ur - 0.048f),
                            std::fabs(Ur - 0.258f), std::fabs(Ur - 0.288f), std::fabs(Ur - 0.982f) }) * SpanR;
                        float LineMask = std::clamp(1.15f - RingDist, 0.0f, 1.0f);

                        if (Ur > 0.048f && Ur < 0.258f)
                        {
                            const float ScrollCoord = (Theta + HalfPi) * (28.0f / TwoPi);
                            const float ScrollIdx   = std::floor(ScrollCoord);
                            const float Su          = (ScrollCoord - ScrollIdx) - 0.5f;
                            const float Sv          = (Ur - 0.153f) / 0.105f;
                            const float Chiral      = (std::fmod(std::fabs(ScrollIdx), 2.0f) < 1.0f) ? 1.0f : -1.0f;
                            const float Ex          = Su * 1.65f;
                            const float Ey          = Sv * 0.88f + 0.08f;
                            const float Rho         = std::hypot(Ex, Ey);
                            const float Phi         = std::atan2(Ey, Ex * Chiral);
                            const float RawWave     = Rho * 2.35f - Phi / TwoPi;
                            const float Coil        = std::fabs((RawWave - std::floor(RawWave)) - 0.5f) * 2.0f;
                            const float CoilPx      = (1.0f - Coil) * 3.4f;
                            const float SmoothFade  = std::clamp((1.18f - Rho) / 0.36f, 0.0f, 1.0f);
                            const float SMask       = std::clamp(1.10f - CoilPx, 0.0f, 1.0f) * SmoothFade;
                            const float StemPx      = std::fabs(std::fabs(Su) - 0.48f) * (Rad * TwoPi / 28.0f);
                            LineMask = std::max(LineMask, std::max(SMask, std::clamp(0.95f - StemPx, 0.0f, 1.0f) * 0.75f));
                        }

                        const float SectorCoord   = (Theta + HalfPi) * (14.0f / TwoPi) + 0.5f;
                        const float SectorFrac    = SectorCoord - std::floor(SectorCoord);
                        const float AsVal         = std::fabs(SectorFrac - 0.5f) * 2.0f;
                        const float SectorWidthPx = std::max(Rad * (TwoPi / 14.0f) * 0.5f, 4.0f);

                        if (Ur >= 0.288f && Ur <= 0.982f)
                        {
                            const float ArchOuter = 0.915f - 0.627f * std::pow(std::max(AsVal, 1.0e-4f), 0.88f);
                            const float ArchMid   = 0.815f - 0.527f * std::pow(std::max(AsVal, 1.0e-4f), 0.88f);
                            const float ArchInner = 0.665f - 0.377f * std::pow(std::max(AsVal, 1.0e-4f), 0.90f);
                            const float DOuter    = std::fabs(Ur - ArchOuter) * SpanR * 0.72f;
                            const float DMid      = std::fabs(Ur - ArchMid)   * SpanR * 0.72f;
                            const float DInner    = std::fabs(Ur - ArchInner) * SpanR * 0.72f;
                            float AStroke = std::clamp(1.15f - std::min({ DOuter, DMid, DInner }), 0.0f, 1.0f);

                            if (Ur < ArchOuter && Ur > ArchMid)
                            {
                                const float Rw = (Ur + AsVal * 0.35f) * 24.0f;
                                const float RungWave = std::fabs((Rw - std::floor(Rw)) - 0.5f) * 2.0f;
                                AStroke = std::max(AStroke, std::clamp((RungWave - 0.66f) * 3.0f, 0.0f, 1.0f) * 0.78f);
                            }
                            if (Ur < ArchMid && Ur > ArchInner && AsVal < 0.42f)
                            {
                                const float Hx = (AsVal - 0.14f) * 3.2f;
                                const float Hy = (Ur - (ArchInner + 0.07f)) * 9.5f;
                                const float Hr = std::fabs(std::hypot(Hx, Hy) - 0.42f) * 5.2f;
                                AStroke = std::max(AStroke, std::clamp(1.10f - Hr, 0.0f, 1.0f) * 0.90f);
                            }
                            if (Ur < ArchInner)
                            {
                                const float SpinePx = AsVal * SectorWidthPx;
                                const float Rw2 = (Ur - AsVal * 0.22f) * 30.0f;
                                const float RibWave = std::fabs((Rw2 - std::floor(Rw2)) - 0.5f) * 2.0f;
                                AStroke = std::max(AStroke, std::clamp(0.95f - SpinePx, 0.0f, 1.0f) * 0.85f);
                                AStroke = std::max(AStroke, std::clamp((RibWave - 0.68f) * 3.2f, 0.0f, 1.0f) * 0.72f);
                            }

                            const float Bs       = 1.0f - AsVal;
                            const float SpireOut = 0.835f - 0.547f * std::pow(std::max(Bs, 1.0e-4f), 0.90f);
                            const float SpireIn  = 0.725f - 0.437f * std::pow(std::max(Bs, 1.0e-4f), 0.90f);
                            if (Ur > ArchOuter)
                            {
                                const float DSpire = std::min(std::fabs(Ur - SpireOut), std::fabs(Ur - SpireIn)) * SpanR * 0.74f;
                                AStroke = std::max(AStroke, std::clamp(1.10f - DSpire, 0.0f, 1.0f));
                                const float Rw3 = AsVal * 7.0f;
                                const float RayWave = std::fabs((Rw3 - std::floor(Rw3)) - 0.5f) * 2.0f;
                                const float ValSpine = Bs * SectorWidthPx;
                                if (Ur <= SpireOut)
                                {
                                    AStroke = std::max(AStroke, std::clamp(0.95f - ValSpine, 0.0f, 1.0f));
                                }
                                AStroke = std::max(AStroke, std::clamp((RayWave - 0.68f) * 3.0f, 0.0f, 1.0f) * 0.68f);
                            }
                            LineMask = std::max(LineMask, AStroke);
                        }

                        const float PipDx = AsVal * SectorWidthPx;
                        const float PipDy = std::fabs(Ur - 0.942f) * SpanR;
                        const float DiamondPip = std::clamp(0.85f - ((PipDx + PipDy * 0.85f) - 3.4f), 0.0f, 1.0f);

                        if (FiligreeMode < 1.5f)
                        {
                            const float EdgeT   = std::clamp(std::min(Prog, 1.0f - Prog) / 0.13f, 0.0f, 1.0f);
                            const float EndFade = EdgeT * EdgeT * (3.0f - 2.0f * EdgeT);
                            const float Lr = E.PrimaryRgba[0] + (E.SecondaryRgba[0] - E.PrimaryRgba[0]) * LineMask;
                            const float Lg = E.PrimaryRgba[1] + (E.SecondaryRgba[1] - E.PrimaryRgba[1]) * LineMask;
                            const float Lb = E.PrimaryRgba[2] + (E.SecondaryRgba[2] - E.PrimaryRgba[2]) * LineMask;
                            float Mr = 0.032f + (Lr - 0.032f) * (LineMask * 0.92f);
                            float Mg = 0.038f + (Lg - 0.038f) * (LineMask * 0.92f);
                            float Mb = 0.056f + (Lb - 0.056f) * (LineMask * 0.92f);
                            Mr += (0.74f - Mr) * (DiamondPip * 0.90f);
                            Mg += (0.59f - Mg) * (DiamondPip * 0.90f);
                            Mb += (0.38f - Mb) * (DiamondPip * 0.90f);
                            OutR = Mr; OutG = Mg; OutB = Mb;
                            OutA = Core * EndFade * E.PrimaryRgba[3];
                        }
                        else
                        {
                            const float StartT    = std::clamp((Prog * std::max(AbsSw / 4.468f, 0.20f)) / 0.16f, 0.0f, 1.0f);
                            const float StartFade = StartT * StartT * (3.0f - 2.0f * StartT);
                            const float NGlow     = std::pow(Prog, 2.2f);
                            const float GoldMix   = std::clamp(0.25f + 0.75f * NGlow, 0.0f, 1.0f);
                            const float Gr = E.PrimaryRgba[0] + (E.SecondaryRgba[0] - E.PrimaryRgba[0]) * GoldMix;
                            const float Gg = E.PrimaryRgba[1] + (E.SecondaryRgba[1] - E.PrimaryRgba[1]) * GoldMix;
                            const float Gb = E.PrimaryRgba[2] + (E.SecondaryRgba[2] - E.PrimaryRgba[2]) * GoldMix;
                            const float Vr = 0.045f + 0.10f * NGlow;
                            const float Vg = 0.036f + 0.07f * NGlow;
                            const float Vb = 0.030f + 0.04f * NGlow;
                            float Mr = Vr + (Gr - Vr) * LineMask;
                            float Mg = Vg + (Gg - Vg) * LineMask;
                            float Mb = Vb + (Gb - Vb) * LineMask;
                            Mr += (1.00f - Mr) * DiamondPip;
                            Mg += (0.95f - Mg) * DiamondPip;
                            Mb += (0.84f - Mb) * DiamondPip;
                            OutR = Mr; OutG = Mg; OutB = Mb;
                            OutA = Core * StartFade * E.PrimaryRgba[3];
                        }
                    }
                    else
                    {
                        const float Halo = (E.ShapeParameters1[2] > 0.25f && Sd > 0.0f)
                            ? std::exp(-Sd / std::max(E.ShapeParameters1[2] * 0.42f, 0.5f)) * 0.38f
                            : 0.0f;
                        OutR = E.PrimaryRgba[0] + (E.SecondaryRgba[0] - E.PrimaryRgba[0]) * Prog;
                        OutG = E.PrimaryRgba[1] + (E.SecondaryRgba[1] - E.PrimaryRgba[1]) * Prog;
                        OutB = E.PrimaryRgba[2] + (E.SecondaryRgba[2] - E.PrimaryRgba[2]) * Prog;
                        const float BaseA = E.PrimaryRgba[3] + (E.SecondaryRgba[3] - E.PrimaryRgba[3]) * Prog;
                        OutA = std::clamp(BaseA * Core + Halo * BaseA, 0.0f, 1.0f);
                    }
                }
                else if (Cat == 2u)
                {
                    const float MajIn  = E.ShapeParameters0[2];
                    const float OutRad = E.ShapeParameters0[3];
                    const float SAng   = E.ShapeParameters1[0];
                    const float Swp    = E.ShapeParameters1[1];
                    const float TCount = std::max(2.0f, E.ShapeParameters1[2]);
                    const float Stride = std::max(1.0f, std::floor(E.ShapeParameters1[3]));
                    const float RedF   = E.ShapeParameters1[3] - Stride;
                    const float AbsSw  = std::max(std::fabs(Swp), 1.0e-4f);
                    const float RelM   = WrapAngle(std::atan2(Ly, Lx) - (SAng + 0.5f * Swp));
                    const float NormU  = (Swp >= 0.0f ? (RelM + 0.5f * AbsSw) : (0.5f * AbsSw - RelM)) / AbsSw;
                    const float NearI  = std::clamp(std::round(NormU * (TCount - 1.0f)), 0.0f, TCount - 1.0f);
                    const float TFrac  = NearI / (TCount - 1.0f);
                    const float TAng   = SAng + Swp * TFrac;
                    const bool  Major  = std::fabs(NearI - Stride * std::round(NearI / Stride)) < 0.25f;
                    const float InR    = Major ? MajIn : (OutRad + (MajIn - OutRad) * 0.52f);
                    const float Hw     = Major ? E.ShapeParameters0[1] : E.ShapeParameters0[1] * 0.56f;
                    const float Dx     = std::cos(TAng), Dy = std::sin(TAng);
                    const float Proj   = std::clamp(Lx * Dx + Ly * Dy, InR, OutRad);
                    const float Sd     = std::hypot(Lx - Dx * Proj, Ly - Dy * Proj) - Hw;
                    const float Op     = std::clamp(0.5f - Sd, 0.0f, 1.0f);
                    const float* Col   = (TFrac >= RedF - 1.0e-3f) ? E.SecondaryRgba : E.PrimaryRgba;
                    OutR = Col[0]; OutG = Col[1]; OutB = Col[2];
                    OutA = Col[3] * Op * ((!Major && TFrac < RedF) ? 0.65f : 1.0f);
                }
                else if (Cat == 3u)
                {
                    const float Ang  = E.ShapeParameters0[1];
                    const float RootW= E.ShapeParameters0[2];
                    const float TipR = E.ShapeParameters0[3];
                    const float InR  = E.ShapeParameters1[2];
                    const float TipW = std::max(0.6f, E.ShapeParameters1[3]);
                    const float Dx   = std::cos(Ang), Dy = std::sin(Ang);
                    const float Al   = std::clamp(Lx * Dx + Ly * Dy, InR, TipR);
                    const float Hw   = RootW + (TipW - RootW) * std::clamp((Al - InR) / std::max(TipR - InR, 1.0f), 0.0f, 1.0f);
                    const float Sd   = std::hypot(Lx - Dx * Al, Ly - Dy * Al) - Hw;
                    const float Core = std::clamp(0.5f - Sd, 0.0f, 1.0f);
                    OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                    OutA = Core * E.PrimaryRgba[3];
                }
                else if (Cat == 4u)
                {
                    const float Arm = E.ShapeParameters0[2];
                    const float Hw  = E.ShapeParameters0[3];
                    const float Apx = E.ShapeParameters1[0];
                    const float Sd  = SegmentDist(Lx, std::fabs(Ly), -Apx, Arm, Apx, 0.0f) - Hw;
                    OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                    OutA = std::clamp(0.5f - Sd, 0.0f, 1.0f) * E.PrimaryRgba[3];
                }
                else if (Cat == 5u)
                {
                    const float Ax = E.ShapeParameters0[1], Ay = E.ShapeParameters0[2];
                    const float Hw = E.ShapeParameters0[3];
                    const float Bx = E.ShapeParameters1[0], By = E.ShapeParameters1[1];
                    const float Cx2= E.ShapeParameters1[2], Cy2= E.ShapeParameters1[3];
                    float BestD = 1.0e9f, BestT = 0.0f;
                    float PrevX = Ax, PrevY = Ay;
                    for (int S = 1; S <= 16; ++S)
                    {
                        const float T = static_cast<float>(S) / 16.0f;
                        const float Om = 1.0f - T;
                        const float Qx = Om * Om * Ax + 2.0f * Om * T * Bx + T * T * Cx2;
                        const float Qy = Om * Om * Ay + 2.0f * Om * T * By + T * T * Cy2;
                        const float D  = SegmentDist(Lx, Ly, PrevX, PrevY, Qx, Qy);
                        if (D < BestD) { BestD = D; BestT = T; }
                        PrevX = Qx; PrevY = Qy;
                    }
                    const float Sd = BestD - Hw;
                    OutR = E.PrimaryRgba[0] + (E.SecondaryRgba[0] - E.PrimaryRgba[0]) * BestT;
                    OutG = E.PrimaryRgba[1] + (E.SecondaryRgba[1] - E.PrimaryRgba[1]) * BestT;
                    OutB = E.PrimaryRgba[2] + (E.SecondaryRgba[2] - E.PrimaryRgba[2]) * BestT;
                    OutA = std::clamp(0.5f - Sd, 0.0f, 1.0f) * (E.PrimaryRgba[3] + (E.SecondaryRgba[3] - E.PrimaryRgba[3]) * BestT);
                }
                else if (Cat == 6u)
                {
                    const float Qu = std::clamp((Lx + Hx) / std::max(2.0f * Hx, 1.0e-3f), 0.0f, 1.0f);
                    const float Qv = std::clamp((Ly + Hy) / std::max(2.0f * Hy, 1.0e-3f), 0.0f, 1.0f);
                    const float Su = E.ShapeParameters0[2] + (E.ShapeParameters1[0] - E.ShapeParameters0[2]) * Qu;
                    const float Sv = E.ShapeParameters0[3] + (E.ShapeParameters1[1] - E.ShapeParameters0[3]) * Qv;
                    const float Sample = SampleBilinearRed01(
                        SheetTexels, Typeface.QueryActiveSheetWidthPx(), Typeface.QueryActiveSheetHeightPx(), Su, Sv);
                    const float CellTexH = std::max(1.0f, (E.ShapeParameters1[1] - E.ShapeParameters0[3]) * static_cast<float>(Typeface.QueryActiveSheetHeightPx()));
                    const float ScaleRatio = (2.0f * Hy) / CellTexH;
                    const float PxDist = (Sample - 0.5f + E.ShapeParameters1[2]) * ProceduralTypefaceSheet::DistanceRangePx * std::max(ScaleRatio, 0.65f);
                    const float Op = std::clamp(PxDist + 0.5f, 0.0f, 1.0f);
                    OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                    OutA = E.PrimaryRgba[3] * Op;
                }
                else if (Cat == 7u)
                {
                    const float Segs  = std::max(1.0f, std::round(E.ShapeParameters0[2]));
                    const float Ratio = std::clamp(E.ShapeParameters0[3], 0.0f, 1.0f);
                    const float Gap   = E.ShapeParameters1[0];
                    const bool  Vert  = (E.ShapeParameters1[2] >= 0.5f);
                    const float Nu    = std::clamp((Lx + Hx) / std::max(2.0f * Hx, 1.0f), 0.0f, 0.9999f);
                    const float Nv    = std::clamp((Ly + Hy) / std::max(2.0f * Hy, 1.0f), 0.0f, 0.9999f);
                    const float AxisC = Vert ? (1.0f - Nv) : Nu;
                    const float Span  = Vert ? (2.0f * Hy) : (2.0f * Hx);
                    const float Pitch = Span / Segs;
                    const float CIdx  = std::floor(AxisC * Segs);
                    const float CCtr  = Vert ? (0.5f * Span - (CIdx + 0.5f) * Pitch) : (-0.5f * Span + (CIdx + 0.5f) * Pitch);
                    const float LocA  = (Vert ? Ly : Lx) - CCtr;
                    const float Chalf = std::max(0.8f, 0.5f * Pitch - 0.5f * Gap);
                    const float Sd    = Vert
                        ? RoundedBoxSdf(Lx, LocA, Hx, Chalf, E.ShapeParameters1[1])
                        : RoundedBoxSdf(LocA, Ly, Chalf, Hy, E.ShapeParameters1[1]);
                    const float Op    = std::clamp(0.5f - Sd, 0.0f, 1.0f);
                    const float Frac  = (CIdx + 0.5f) / Segs;
                    const bool  Lit   = (CIdx < std::round(Ratio * Segs));
                    OutR = Lit ? (E.PrimaryRgba[0] + (E.SecondaryRgba[0] - E.PrimaryRgba[0]) * Frac) : E.PrimaryRgba[0] * 0.18f;
                    OutG = Lit ? (E.PrimaryRgba[1] + (E.SecondaryRgba[1] - E.PrimaryRgba[1]) * Frac) : E.PrimaryRgba[1] * 0.18f;
                    OutB = Lit ? (E.PrimaryRgba[2] + (E.SecondaryRgba[2] - E.PrimaryRgba[2]) * Frac) : E.PrimaryRgba[2] * 0.18f;
                    OutA = Op * (Lit ? 1.0f : 0.30f);
                }
                else if (Cat == 8u)
                {
                    const float Orad = E.ShapeParameters0[2];
                    const float Hw   = E.ShapeParameters0[3];
                    const float Rlen = std::hypot(Lx, Ly);
                    const float Ring = std::min(std::fabs(Rlen - Orad) - Hw, std::fabs(Rlen - Orad * 0.52f) - Hw * 0.75f);
                    const float DotD = std::hypot(Lx - E.ShapeParameters1[0], Ly - E.ShapeParameters1[1]) - E.ShapeParameters1[2];
                    const float Ga   = std::clamp(0.5f - Ring, 0.0f, 1.0f) * E.PrimaryRgba[3];
                    const float Da   = std::clamp(0.5f - DotD, 0.0f, 1.0f) * E.SecondaryRgba[3];
                    OutA = std::max(Ga, Da);
                    OutR = (Da > Ga) ? E.SecondaryRgba[0] : E.PrimaryRgba[0];
                    OutG = (Da > Ga) ? E.SecondaryRgba[1] : E.PrimaryRgba[1];
                    OutB = (Da > Ga) ? E.SecondaryRgba[2] : E.PrimaryRgba[2];
                }
                else if (Cat == 9u && !WaveformTexels.empty())
                {
                    const float Nu   = std::clamp((Lx + Hx) / std::max(2.0f * Hx, 1.0f), 0.0f, 1.0f);
                    const float Smp  = SampleBilinearRed01(WaveformTexels, 64u, 4u, Nu, E.ShapeParameters0[2]);
                    const float Wy   = Hy * 0.80f - Smp * (2.0f * Hy * 0.80f);
                    const float Dist = std::fabs(Ly - Wy) - E.ShapeParameters0[3];
                    const float La   = std::clamp(0.5f - Dist, 0.0f, 1.0f);
                    const float Fill = (Ly >= Wy) ? E.ShapeParameters1[0] * 0.5f : 0.0f;
                    OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                    OutA = std::clamp(std::max(La, Fill), 0.0f, 1.0f);
                }
                else if (Cat == 10u)
                {
                    const float Sd               = RoundedBoxSdf(Lx, Ly, Hx, Hy, E.ShapeParameters0[2]);
                    const float VignetteStrength = E.ShapeParameters0[3];
                    const bool  TransparentStage = (E.ShapeParameters1[0] >= 0.5f);
                    const bool  PreserveHorizUv  = (E.ShapeParameters1[1] >= 0.5f);
                    const float Nu = std::clamp((Lx + Hx) / std::max(2.0f * Hx, 1.0f), 0.0f, 1.0f);
                    const float Nv = std::clamp((Ly + Hy) / std::max(2.0f * Hy, 1.0f), 0.0f, 1.0f);
                    const float Op = std::clamp(0.5f - Sd, 0.0f, 1.0f);

                    if (!StudioTexels.empty() && StudioWidth > 0u && StudioHeight > 0u)
                    {
                        const float SampleU = PreserveHorizUv ? Nu : (1.0f - Nu);
                        const float SampleV = PreserveHorizUv ? (1.0f - Nv) : Nv;
                        float Tr = 0.0f, Tg = 0.0f, Tb = 0.0f, Ta = 1.0f;
                        SampleBilinearRgba01(StudioTexels, StudioWidth, StudioHeight, SampleU, SampleV, Tr, Tg, Tb, Ta);
                        const float Vig = 1.0f - VignetteStrength * ((Nu - 0.5f) * (Nu - 0.5f) + (Nv - 0.5f) * (Nv - 0.5f)) * 1.4f;
                        if (TransparentStage)
                        {
                            auto SmoothStep = [](float E0, float E1, float X) -> float
                            {
                                const float T = std::clamp((X - E0) / (E1 - E0), 0.0f, 1.0f);
                                return T * T * (3.0f - 2.0f * T);
                            };
                            const float EdgeUx       = std::fabs(Nu - 0.5f) * 2.0f;
                            const float EdgeUy       = std::fabs(Nv - 0.5f) * 2.0f;
                            const float StageFeather = (1.0f - SmoothStep(0.76f, 0.99f, EdgeUx)) * (1.0f - SmoothStep(0.74f, 0.99f, EdgeUy));
                            const float InvTa        = 1.0f / std::max(Ta, 1.0e-4f);
                            OutR = std::min(1.0f, Tr * InvTa) * E.PrimaryRgba[0];
                            OutG = std::min(1.0f, Tg * InvTa) * E.PrimaryRgba[1];
                            OutB = std::min(1.0f, Tb * InvTa) * E.PrimaryRgba[2];
                            OutA = Op * E.PrimaryRgba[3] * Ta * StageFeather;
                        }
                        else
                        {
                            OutR = Tr * E.PrimaryRgba[0] * Vig;
                            OutG = Tg * E.PrimaryRgba[1] * Vig;
                            OutB = Tb * E.PrimaryRgba[2] * Vig;
                            OutA = Op * E.PrimaryRgba[3];
                        }
                    }
                    else
                    {
                        const bool Sky = (Nv < 0.44f);
                        OutR = Sky ? (0.12f + 0.16f * Nv) : (0.14f + 0.05f * std::sin(Nu * 40.0f));
                        OutG = Sky ? (0.20f + 0.22f * Nv) : (0.16f + 0.05f * std::sin(Nu * 40.0f));
                        OutB = Sky ? (0.34f + 0.24f * Nv) : (0.19f + 0.05f * std::sin(Nu * 40.0f));
                        OutA = Op;
                    }
                }
                else if (Cat == 11u)
                {
                    const float Ny    = Ly / std::max(Hy, 1.0f);
                    const float Taper = 0.74f - 0.12f * Ny * Ny + 0.08f * std::sin(Ny * 2.6f);
                    const float Bd    = RoundedBoxSdf(Lx, Ly, Hx * Taper, Hy * 0.94f, std::min(Hx, Hy) * 0.34f);
                    const float Fill  = std::clamp(0.5f - Bd, 0.0f, 1.0f);
                    const float Brd   = std::clamp(1.0f - std::fabs(Bd) * 0.65f, 0.0f, 1.0f);
                    OutR = E.PrimaryRgba[0] + (E.SecondaryRgba[0] - E.PrimaryRgba[0]) * Brd;
                    OutG = E.PrimaryRgba[1] + (E.SecondaryRgba[1] - E.PrimaryRgba[1]) * Brd;
                    OutB = E.PrimaryRgba[2] + (E.SecondaryRgba[2] - E.PrimaryRgba[2]) * Brd;
                    OutA = std::clamp(Fill * E.PrimaryRgba[3] + Brd * E.SecondaryRgba[3], 0.0f, 1.0f);
                }
                else if (Cat == 12u)
                {
                    const uint32_t Variant = static_cast<uint32_t>(E.ShapeParameters0[2] + 0.5f);
                    const float    ParamA  = E.ShapeParameters0[3];
                    const float    ParamB  = E.ShapeParameters1[0];
                    const float    ParamC  = E.ShapeParameters1[1];
                    const float    Rad     = std::max(std::min(Hx, Hy), 1.0f);
                    auto Aa = [](float Sd) -> float { return std::clamp(0.5f - Sd / 1.05f, 0.0f, 1.0f); };
                    auto Lerp = [](float A, float B, float T) -> float { return A + (B - A) * std::clamp(T, 0.0f, 1.0f); };

                    if (Variant == 0u)
                    {
                        const float Cr    = Rad * 0.14f;
                        const float OutD  = RegularOctagonSdf(Lx, Ly, Rad * 0.92f - Cr) - Cr;
                        const float InnD  = RegularOctagonSdf(Lx, Ly, Rad * 0.72f - Cr * 0.8f) - Cr * 0.8f;
                        const float InnM  = Aa(InnD);
                        const float Bevel = std::clamp(1.0f - std::fabs(InnD) / 1.6f, 0.0f, 1.0f) * 0.25f;
                        OutR = Lerp(E.PrimaryRgba[0], E.SecondaryRgba[0], InnM) + Bevel;
                        OutG = Lerp(E.PrimaryRgba[1], E.SecondaryRgba[1], InnM) + Bevel * 0.6f;
                        OutB = Lerp(E.PrimaryRgba[2], E.SecondaryRgba[2], InnM) + Bevel * 0.5f;
                        OutA = Aa(OutD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 1u)
                    {
                        const float SphereD = std::hypot(Lx, Ly) - Rad * 0.96f;
                        const float NormX   = Lx / (Rad * 0.96f);
                        const float NormY   = Ly / (Rad * 0.96f);
                        const float Fill01  = std::clamp(ParamA, 0.04f, 0.96f);
                        const float BaseY   = (0.86f - 1.72f * Fill01) * (Rad * 0.96f);
                        const float WaveB   = BaseY + std::sin(NormX * 3.4f - ParamB * 1.15f + 0.9f) * (Rad * 0.055f);
                        const float WaveF   = BaseY + std::sin(NormX * 3.1f + ParamB) * (Rad * 0.065f);
                        const float Gt      = std::clamp(0.5f - 0.5f * NormY, 0.0f, 1.0f);
                        float Cr = Lerp(0.075f, 0.115f, Gt), Cg = Lerp(0.105f, 0.160f, Gt), Cb = Lerp(0.145f, 0.215f, Gt);
                        const float Bm = std::clamp(0.5f + (Ly - WaveB) / 1.3f, 0.0f, 1.0f) * 0.58f;
                        Cr = Lerp(Cr, 0.28f, Bm); Cg = Lerp(Cg, 0.68f, Bm); Cb = Lerp(Cb, 0.88f, Bm);
                        const float Fm = std::clamp(0.5f + (Ly - WaveF) / 1.3f, 0.0f, 1.0f) * 0.92f;
                        const float Dt = std::clamp((Ly - WaveF) / std::max(Rad * 1.1f, 1.0f), 0.0f, 1.0f);
                        Cr = Lerp(Cr, Lerp(0.15f, 0.06f, Dt), Fm);
                        Cg = Lerp(Cg, Lerp(0.50f, 0.20f, Dt), Fm);
                        Cb = Lerp(Cb, Lerp(0.72f, 0.32f, Dt), Fm);
                        const float Men = std::exp(-std::fabs(Ly - WaveF) * 0.65f) * 0.42f;
                        const float Rim = std::clamp(1.0f - std::fabs(SphereD + 1.1f) / 1.6f, 0.0f, 1.0f) * (0.22f + 0.14f * std::max(0.0f, -NormY));
                        OutR = std::min(1.0f, Cr + 0.45f * Men + 0.55f * Rim);
                        OutG = std::min(1.0f, Cg + 0.85f * Men + 0.75f * Rim);
                        OutB = std::min(1.0f, Cb + 1.00f * Men + 0.92f * Rim);
                        OutA = Aa(SphereD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 2u)
                    {
                        const float DropD = UnevenDropSdf(Lx, Ly - Rad * 0.24f, Rad * 0.48f, Rad * 0.055f, Rad * 0.84f);
                        const float Spec  = std::clamp(1.0f - std::hypot(Lx + Rad * 0.14f, Ly - Rad * 0.20f) / (Rad * 0.22f), 0.0f, 1.0f) * 0.22f;
                        OutR = std::min(1.0f, E.PrimaryRgba[0] + Spec);
                        OutG = std::min(1.0f, E.PrimaryRgba[1] + Spec);
                        OutB = std::min(1.0f, E.PrimaryRgba[2] + Spec);
                        OutA = Aa(DropD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 3u)
                    {
                        const float DialD = std::hypot(Lx, Ly) - Rad * 0.96f;
                        const float Ox = 0.0f, Oy = Rad * 0.48f;
                        const float Rx = Lx - Ox, Ry = Ly - Oy;
                        const float DistO = std::hypot(Rx, Ry);
                        const float Ang   = WrapAngle(std::atan2(Rx, -Ry) - ParamA);
                        float Cr = 0.082f, Cg = 0.096f, Cb = 0.110f;
                        const float R1 = std::clamp(1.15f - std::fabs(DistO - Rad * 0.46f), 0.0f, 1.0f);
                        const float R2 = std::clamp(1.15f - std::fabs(DistO - Rad * 0.88f), 0.0f, 1.0f);
                        const float R3 = std::clamp(1.15f - std::fabs(DistO - Rad * 1.30f), 0.0f, 1.0f);
                        const float Rm = std::max({ R1, R2, R3 }) * (DistO >= Rad * 0.20f ? 1.0f : 0.0f);
                        Cr = Lerp(Cr, 0.19f, Rm); Cg = Lerp(Cg, 0.22f, Rm); Cb = Lerp(Cb, 0.25f, Rm);

                        const float FanM = std::clamp((0.56f - std::fabs(Ang)) / 0.055f, 0.0f, 1.0f)
                            * std::clamp((DistO - Rad * 0.16f) / (Rad * 0.08f), 0.0f, 1.0f)
                            * std::clamp((Rad * 1.34f - DistO) / (Rad * 0.08f), 0.0f, 1.0f);
                        const float Rf = Lerp(0.32f, 0.78f, std::clamp(DistO / (Rad * 1.28f), 0.0f, 1.0f));
                        Cr = Lerp(Cr, 0.22f * Rf, FanM * 0.62f) + 0.22f * Rm * FanM * 0.52f;
                        Cg = Lerp(Cg, 0.86f * Rf, FanM * 0.62f) + 0.86f * Rm * FanM * 0.52f;
                        Cb = Lerp(Cb, 0.36f * Rf, FanM * 0.62f) + 0.36f * Rm * FanM * 0.52f;

                        if (ParamB > 0.5f)
                        {
                            const float Bx = Ox + std::sin(ParamA + 0.12f) * (Rad * 0.88f);
                            const float By = Oy - std::cos(ParamA + 0.12f) * (Rad * 0.88f);
                            const float Bm = Aa(std::hypot(Lx - Bx, Ly - By) - Rad * 0.075f);
                            Cr = Lerp(Cr, 0.75f, Bm); Cg = Lerp(Cg, 1.0f, Bm); Cb = Lerp(Cb, 0.80f, Bm);
                        }
                        const float BullGap = Aa(DistO - Rad * 0.10f);
                        const float BullLit = std::max(Aa(std::fabs(DistO - Rad * 0.125f) - Rad * 0.022f), Aa(DistO - Rad * 0.055f));
                        Cr = Lerp(Lerp(Cr, 0.06f, BullGap), 0.34f, BullLit);
                        Cg = Lerp(Lerp(Cg, 0.08f, BullGap), 0.94f, BullLit);
                        Cb = Lerp(Lerp(Cb, 0.09f, BullGap), 0.46f, BullLit);
                        const float Rim = std::clamp(1.0f - std::fabs(DialD + 0.8f) / 1.4f, 0.0f, 1.0f) * 0.18f;
                        OutR = std::min(1.0f, Cr + Rim); OutG = std::min(1.0f, Cg + Rim); OutB = std::min(1.0f, Cb + Rim);
                        OutA = Aa(DialD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 4u)
                    {
                        const float OuterD = std::hypot(Lx, Ly) - Rad * 0.96f;
                        const float WellM  = Aa(std::hypot(Lx, Ly) - Rad * 0.80f);
                        const float Vig    = std::clamp(std::hypot(Lx, Ly) / (Rad * 0.80f), 0.0f, 1.0f);
                        float Cr = Lerp(0.11f, Lerp(0.04f, 0.02f, Vig * Vig), WellM);
                        float Cg = Lerp(0.63f, Lerp(0.43f, 0.30f, Vig * Vig), WellM);
                        float Cb = Lerp(1.00f, Lerp(0.90f, 0.72f, Vig * Vig), WellM);

                        const float Bx = Lx, By = Ly + Rad * 0.04f;
                        const float BodyD = RoundedBoxSdf(Bx, By, Rad * 0.43f, Rad * 0.33f, Rad * 0.14f);
                        const float TailD = SegmentDist(Lx, Ly, -Rad * 0.15f, Rad * 0.20f, -Rad * 0.25f, Rad * 0.40f) - Rad * 0.065f;
                        const float BubD  = std::min(BodyD, TailD);
                        float CarveD = 1.0e4f;
                        if (ParamA < 0.5f)
                        {
                            CarveD = std::min(
                                SegmentDist(Bx, By, -Rad * 0.15f, 0.0f, Rad * 0.15f, 0.0f) - Rad * 0.046f,
                                SegmentDist(Bx, By, 0.0f, -Rad * 0.15f, 0.0f, Rad * 0.15f) - Rad * 0.046f);
                        }
                        else
                        {
                            const float W1 = SegmentDist(Bx, By, -Rad * 0.16f, -Rad * 0.09f, -Rad * 0.16f, Rad * 0.09f) - Rad * 0.036f;
                            const float W2 = SegmentDist(Bx, By,  0.0f,        -Rad * 0.16f,  0.0f,        Rad * 0.16f) - Rad * 0.036f;
                            const float W3 = SegmentDist(Bx, By,  Rad * 0.16f, -Rad * 0.11f,  Rad * 0.16f, Rad * 0.11f) - Rad * 0.036f;
                            CarveD = std::min({ W1, W2, W3 });
                        }
                        const float Bm = Aa(std::max(BubD, -CarveD));
                        OutR = Lerp(Cr, 0.98f, Bm); OutG = Lerp(Cg, 0.99f, Bm); OutB = Lerp(Cb, 1.00f, Bm);
                        OutA = Aa(OuterD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 5u)
                    {
                        const float OuterD = std::hypot(Lx, Ly) - Rad * 0.96f;
                        const float InnerM = Aa(std::hypot(Lx, Ly) - Rad * 0.81f);
                        const float Vig    = std::clamp(std::hypot(Lx, Ly) / (Rad * 0.81f), 0.0f, 1.0f);
                        float Cr = Lerp(0.98f, Lerp(0.28f, 0.11f, Vig), InnerM);
                        float Cg = Lerp(0.18f, Lerp(0.07f, 0.03f, Vig), InnerM);
                        float Cb = Lerp(0.18f, Lerp(0.08f, 0.04f, Vig), InnerM);

                        const float Tx = Lx - Rad * 0.24f, Ty = Ly - Rad * 0.24f;
                        const float TriD = EqTriangleUpSdf(Tx, Ty, Rad * 0.27f) - Rad * 0.048f;
                        const float CamL = std::hypot(Lx + Rad * 0.10f, Ly + Rad * 0.08f);
                        const float SensD = std::max(
                            std::min({ std::fabs(CamL - Rad * 0.31f) - Rad * 0.052f, CamL - Rad * 0.135f,
                                       SegmentDist(Lx, Ly, -Rad * 0.10f, Rad * 0.23f, -Rad * 0.10f, Rad * 0.39f) - Rad * 0.042f,
                                       SegmentDist(Lx, Ly, -Rad * 0.28f, Rad * 0.39f,  Rad * 0.06f, Rad * 0.39f) - Rad * 0.042f }),
                            -(TriD - Rad * 0.065f));
                        const float Sm = Aa(SensD);
                        Cr = Lerp(Cr, 0.76f, Sm); Cg = Lerp(Cg, 0.78f, Sm); Cb = Lerp(Cb, 0.82f, Sm);

                        const float BangD = std::min(
                            SegmentDist(Tx, Ty, 0.0f, -Rad * 0.11f, 0.0f, Rad * 0.04f) - Rad * 0.028f,
                            std::hypot(Tx, Ty - Rad * 0.125f) - Rad * 0.030f);
                        const float Tm = Aa(std::max(TriD, -BangD));
                        OutR = Lerp(Cr, 0.99f, Tm); OutG = Lerp(Cg, 0.99f, Tm); OutB = Lerp(Cb, 1.00f, Tm);
                        OutA = Aa(OuterD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 6u)
                    {
                        const float Nx = Lx / Rad, Ny = Ly / Rad;
                        const float PolyD = LightningPolygonSdf(Nx, Ny) * Rad - Rad * 0.022f;
                        const float Mask  = Aa(PolyD);
                        const float EdgeT = std::clamp((0.98f - std::hypot(Nx, Ny)) / 0.63f, 0.0f, 1.0f);
                        const float EdgeF = EdgeT * EdgeT * (3.0f - 2.0f * EdgeT);
                        const float Bloom = std::exp(-std::hypot(Nx - 0.04f, Ny - 0.08f) * 2.1f) * 0.38f * EdgeF;
                        const float Split = std::clamp((Ny + Nx * 0.18f + 0.02f) * 14.0f, 0.0f, 1.0f);
                        const float Lt    = std::clamp((Ny + 0.1f) * 0.95f, 0.0f, 1.0f);
                        const float Br = Lerp(0.46f, Lerp(1.00f, 0.95f, Lt), Split);
                        const float Bg = Lerp(0.34f, Lerp(0.72f, 0.48f, Lt), Split);
                        const float Bb = Lerp(0.23f, Lerp(0.20f, 0.08f, Lt), Split);
                        OutR = Lerp(0.95f, Br, Mask); OutG = Lerp(0.56f, Bg, Mask); OutB = Lerp(0.14f, Bb, Mask);
                        OutA = std::clamp(std::max(Mask, Bloom), 0.0f, 1.0f) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 7u)
                    {
                        const float Lh = std::max(2.0f, ParamA), Rh = std::max(2.0f, ParamB);
                        const float Nx = std::clamp((Lx + Hx) / std::max(2.0f * Hx, 1.0f), 0.0f, 1.0f);
                        const float CurH = Lerp(Lh, Rh, Nx);
                        const float Cr   = std::min(std::min(Lh, Rh) * 0.55f, 5.5f);
                        const float ShiftY = std::max(Lh, Rh) - CurH;
                        const float TrapD  = RoundedBoxSdf(Lx, Ly - ShiftY, Hx, CurH, Cr);
                        OutR = Lerp(E.PrimaryRgba[0], E.SecondaryRgba[0], Nx);
                        OutG = Lerp(E.PrimaryRgba[1], E.SecondaryRgba[1], Nx);
                        OutB = Lerp(E.PrimaryRgba[2], E.SecondaryRgba[2], Nx);
                        OutA = Aa(TrapD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 8u)
                    {
                        const float Cr    = Hy;
                        const float TrackD= RoundedBoxSdf(Lx, Ly, Hx, Hy, Cr);
                        const float Nx    = std::clamp((Lx + Hx) / std::max(2.0f * Hx, 1.0f), 0.0f, 1.0f);
                        const float Fill01= std::clamp(ParamA, 0.04f, 0.96f);
                        float ColR = 0.165f, ColG = 0.165f, ColB = 0.205f;
                        if (ParamB < 0.5f)
                        {
                            const float Zone = (Nx >= 0.45f && Nx <= 0.94f) ? 1.0f : 0.0f;
                            const float Strp = std::clamp((std::sin((Lx + Ly) * 1.15f) - 0.15f) / 0.40f, 0.0f, 1.0f);
                            const float Zm   = Zone * Strp * 0.85f;
                            ColR = Lerp(ColR, 0.32f, Zm); ColG = Lerp(ColG, 0.27f, Zm); ColB = Lerp(ColB, 0.46f, Zm);
                            const float Kx = Lerp(-Hx + Cr, Hx - Cr, Fill01);
                            const float Kd = std::hypot(Lx - Kx, Ly);
                            const float Hl = std::exp(-Kd * 0.22f) * 0.55f;
                            ColR += 0.58f * Hl; ColG += 0.46f * Hl; ColB += 0.95f * Hl;
                            const float Cm = Aa(Kd - Cr * 0.42f);
                            const float Rm = Aa(std::fabs(Kd - Cr * 0.68f) - 1.6f);
                            ColR = Lerp(Lerp(ColR, 0.12f, Cm), 0.95f, Rm);
                            ColG = Lerp(Lerp(ColG, 0.11f, Cm), 0.92f, Rm);
                            ColB = Lerp(Lerp(ColB, 0.16f, Cm), 1.00f, Rm);
                        }
                        else
                        {
                            const float Fw = std::max(Cr, Hx * Fill01);
                            const float Fm = Aa(RoundedBoxSdf(Lx - (-Hx + Fw), Ly, Fw, Hy, Cr));
                            const float Gt = std::clamp(Nx / std::max(Fill01, 0.05f), 0.0f, 1.0f);
                            const float Gr = (Gt < 0.5f) ? Lerp(0.16f, 0.18f, Gt * 2.0f) : Lerp(0.18f, 0.34f, (Gt - 0.5f) * 2.0f);
                            const float Gg = (Gt < 0.5f) ? Lerp(0.64f, 0.86f, Gt * 2.0f) : Lerp(0.86f, 0.92f, (Gt - 0.5f) * 2.0f);
                            const float Gb = (Gt < 0.5f) ? Lerp(0.98f, 0.78f, Gt * 2.0f) : Lerp(0.78f, 0.62f, (Gt - 0.5f) * 2.0f);
                            ColR = Lerp(ColR, Gr, Fm); ColG = Lerp(ColG, Gg, Fm); ColB = Lerp(ColB, Gb, Fm);
                        }
                        OutR = std::min(1.0f, ColR); OutG = std::min(1.0f, ColG); OutB = std::min(1.0f, ColB);
                        OutA = Aa(TrackD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 9u)
                    {
                        const float Nx = Lx / Rad, Ny = Ly / Rad;
                        float MinD = 1.0e4f;
                        if (std::fabs(Ny) <= 0.78f)
                        {
                            for (int K = -1; K <= 1; ++K)
                            {
                                const float Wx = static_cast<float>(K) * 0.42f + std::sin(Ny * 4.2f + 0.4f) * 0.11f;
                                MinD = std::min(MinD, std::fabs(Nx - Wx) * Rad / 1.12f - Rad * 0.075f);
                            }
                        }
                        else
                        {
                            const float Cy = std::clamp(Ny, -0.78f, 0.78f);
                            for (int K = -1; K <= 1; ++K)
                            {
                                const float Wx = static_cast<float>(K) * 0.42f + std::sin(Cy * 4.2f + 0.4f) * 0.11f;
                                MinD = std::min(MinD, std::hypot(Lx - Wx * Rad, Ly - Cy * Rad) - Rad * 0.075f);
                            }
                        }
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(MinD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 10u)
                    {
                        const float MinD = std::min({
                            std::fabs(std::hypot(Lx, Ly) - Rad * 0.78f) - Rad * 0.11f,
                            SegmentDist(Lx, Ly, 0.0f, Rad * 0.08f, -Rad * 0.42f, -Rad * 0.36f) - Rad * 0.10f,
                            std::hypot(Lx, Ly - Rad * 0.08f) - Rad * 0.16f });
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(MinD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 11u)
                    {
                        const float Rx = (Lx + Ly) * 0.70710678f, Ry = (Ly - Lx) * 0.70710678f;
                        const float MinD = std::min({
                            std::fabs(RoundedBoxSdf(Rx, Ry, Rad * 0.56f, Rad * 0.56f, Rad * 0.18f)) - Rad * 0.095f,
                            std::hypot(Lx, Ly) - Rad * 0.17f,
                            std::hypot(std::fabs(Lx) - Rad * 0.72f, std::fabs(Ly)) - Rad * 0.10f,
                            std::hypot(std::fabs(Lx), std::fabs(Ly) - Rad * 0.72f) - Rad * 0.10f });
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(MinD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 12u)
                    {
                        const float ShD = std::min({
                            SegmentDist(Lx, Ly, 0.0f, -Rad * 0.68f, 0.0f,  Rad * 0.62f) - Rad * 0.11f,
                            SegmentDist(Lx, Ly, 0.0f, -Rad * 0.12f, -Rad * 0.64f, Rad * 0.20f) - Rad * 0.085f,
                            SegmentDist(Lx, Ly, 0.0f, -Rad * 0.12f,  Rad * 0.64f, Rad * 0.20f) - Rad * 0.085f,
                            SegmentDist(Lx, Ly, 0.0f,  Rad * 0.46f, -Rad * 0.30f, Rad * 0.64f) - Rad * 0.075f,
                            SegmentDist(Lx, Ly, 0.0f,  Rad * 0.46f,  Rad * 0.30f, Rad * 0.64f) - Rad * 0.075f });
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(ParamA > 0.5f ? ShD : (std::fabs(ShD) - Rad * 0.038f)) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 13u)
                    {
                        const float MinD = std::min({
                            SegmentDist(Lx, Ly, 0.0f, -Rad * 0.72f, -Rad * 0.68f, -Rad * 0.12f) - Rad * 0.068f,
                            SegmentDist(Lx, Ly, 0.0f, -Rad * 0.72f,  Rad * 0.68f, -Rad * 0.12f) - Rad * 0.068f,
                            SegmentDist(Lx, Ly, -Rad * 0.68f, -Rad * 0.12f, -Rad * 0.68f, Rad * 0.68f) - Rad * 0.068f,
                            SegmentDist(Lx, Ly,  Rad * 0.68f, -Rad * 0.12f,  Rad * 0.68f, Rad * 0.68f) - Rad * 0.068f,
                            SegmentDist(Lx, Ly, -Rad * 0.68f,  Rad * 0.68f,  Rad * 0.68f, Rad * 0.68f) - Rad * 0.068f,
                            SegmentDist(Lx, Ly, -Rad * 0.24f,  Rad * 0.40f,  Rad * 0.24f, Rad * 0.40f) - Rad * 0.068f });
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(MinD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 14u)
                    {
                        const float BoxD = RoundedBoxSdf(Lx, Ly, Rad * 0.74f, Rad * 0.74f, Rad * 0.28f);
                        const float Bars = std::min({
                            SegmentDist(Lx, Ly, -Rad * 0.30f,  Rad * 0.04f, -Rad * 0.30f, Rad * 0.34f) - Rad * 0.072f,
                            SegmentDist(Lx, Ly,  0.0f,        -Rad * 0.28f,  0.0f,        Rad * 0.34f) - Rad * 0.072f,
                            SegmentDist(Lx, Ly,  Rad * 0.30f, -Rad * 0.08f,  Rad * 0.30f, Rad * 0.34f) - Rad * 0.072f });
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(std::max(BoxD, -Bars)) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 15u)
                    {
                        const float Phx = Hx * 0.80f, Phy = Hy * 0.80f;
                        const float PillD = RoundedBoxSdf(Lx, Ly, Phx, Phy, Phy);
                        const float PillM = Aa(PillD);
                        const float Bloom = std::exp(-std::max(0.0f, PillD) * 0.16f) * 0.48f;
                        const float Ny    = Ly / std::max(Phy, 1.0f);
                        float Or = (Ny < 0.15f) ? Lerp(0.68f, 0.48f, (Ny + 1.0f) / 1.15f) : Lerp(0.48f, 0.94f, (Ny - 0.15f) / 0.85f);
                        float Og = (Ny < 0.15f) ? Lerp(0.52f, 0.26f, (Ny + 1.0f) / 1.15f) : Lerp(0.26f, 0.44f, (Ny - 0.15f) / 0.85f);
                        float Ob = (Ny < 0.15f) ? Lerp(1.00f, 0.96f, (Ny + 1.0f) / 1.15f) : Lerp(0.96f, 0.56f, (Ny - 0.15f) / 0.85f);
                        const float Rim = std::clamp(1.0f - std::fabs(PillD + 1.0f) / 1.5f, 0.0f, 1.0f) * Lerp(0.55f, 0.18f, Ny * 0.5f + 0.5f);
                        Or += 0.85f * Rim; Og += 0.78f * Rim; Ob += 1.00f * Rim;
                        const float MoonM = Aa(std::max(
                            std::hypot(Lx + Phy * 0.04f, Ly) - Phy * 0.38f,
                            -(std::hypot(Lx - Phy * 0.16f, Ly + Phy * 0.12f) - Phy * 0.33f)));
                        Or = Lerp(Or, 1.0f, MoonM); Og = Lerp(Og, 1.0f, MoonM); Ob = Lerp(Ob, 1.0f, MoonM);
                        const float Bt = std::clamp(Ny * 0.5f + 0.5f, 0.0f, 1.0f);
                        OutR = std::min(1.0f, Lerp(Lerp(0.55f, 0.96f, Bt), Or, PillM));
                        OutG = std::min(1.0f, Lerp(Lerp(0.32f, 0.46f, Bt), Og, PillM));
                        OutB = std::min(1.0f, Lerp(Lerp(0.98f, 0.42f, Bt), Ob, PillM));
                        OutA = std::clamp(std::max(PillM, Bloom), 0.0f, 1.0f) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 16u)
                    {
                        const float MinD = std::min({
                            std::fabs(std::hypot(Lx, Ly) - Rad * 0.74f) - Rad * 0.062f,
                            std::fabs(std::hypot(Lx, Ly + Rad * 0.16f) - Rad * 0.21f) - Rad * 0.058f,
                            std::max(std::fabs(std::hypot(Lx, Ly - Rad * 0.68f) - Rad * 0.46f) - Rad * 0.058f, std::hypot(Lx, Ly) - Rad * 0.74f) });
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(MinD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 17u)
                    {
                        float Alpha = Aa(std::hypot(Lx, Ly) - Rad * 0.095f);
                        const float Ax = std::fabs(Lx), Ay = std::fabs(Ly);
                        const float Pr = std::hypot(Lx, Ly);
                        const float AngX = std::atan2(Ay, std::max(Ax, 1.0e-4f));
                        for (int K = 1; K <= 4; ++K)
                        {
                            const float Wr   = Rad * (0.22f * static_cast<float>(K));
                            const float MaxA = 0.54f + 0.045f * static_cast<float>(K);
                            const float Ad   = (AngX <= MaxA) ? std::fabs(Pr - Wr) : std::hypot(Ax - std::cos(MaxA) * Wr, Ay - std::sin(MaxA) * Wr);
                            Alpha = std::max(Alpha, Aa(Ad - Rad * 0.056f) * Lerp(1.0f, 0.32f, static_cast<float>(K - 1) / 3.0f));
                        }
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Alpha * E.PrimaryRgba[3];
                    }
                    else if (Variant == 18u)
                    {
                        if (ParamA < 0.5f)
                        {
                            const float DialD = std::hypot(Lx, Ly) - Rad * 0.96f;
                            const float Gx = Lx / std::max(Rad, 1.0f), Gy = (Ly - Rad * 0.34f) / std::max(Rad, 1.0f);
                            const float Gt = std::exp(-(Gx * Gx + Gy * Gy) * 1.65f);
                            OutR = Lerp(0.028f, 0.38f, Gt);
                            OutG = Lerp(0.020f, 0.068f, Gt);
                            OutB = Lerp(0.024f, 0.074f, Gt);
                            OutA = Aa(DialD) * Gt * E.PrimaryRgba[3];
                        }
                        else
                        {
                            const float Sr = Rad * 1.28f;
                            const float Px2 = std::fabs(Lx) / Sr, Py2 = -Ly / Sr + 0.50f;
                            float Hd = 0.0f;
                            if (Py2 + Px2 > 1.0f)
                            {
                                Hd = (std::hypot(Px2 - 0.25f, Py2 - 0.75f) - 0.35355339f) * Sr;
                            }
                            else
                            {
                                const float D1 = (Px2 * Px2) + (Py2 - 1.0f) * (Py2 - 1.0f);
                                const float Mv = 0.5f * std::max(Px2 + Py2, 0.0f);
                                const float D2 = (Px2 - Mv) * (Px2 - Mv) + (Py2 - Mv) * (Py2 - Mv);
                                Hd = std::sqrt(std::min(D1, D2)) * ((Px2 - Py2 >= 0.0f) ? 1.0f : -1.0f) * Sr;
                            }
                            OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                            OutA = Aa(std::fabs(Hd + Rad * 0.04f) - Rad * 0.088f) * E.PrimaryRgba[3];
                        }
                    }
                    else if (Variant == 19u)
                    {
                        const float OutRingD = std::fabs(std::hypot(Lx, Ly) - Rad * 0.94f) - Rad * 0.032f;
                        const float DiscD    = std::hypot(Lx, Ly) - Rad * 0.84f;
                        float CwAng = std::atan2(Lx, -Ly);
                        if (CwAng < 0.0f) CwAng += 6.283185307f;
                        const float SweepRad = std::clamp(ParamA, 0.05f, 0.98f) * 6.283185307f;
                        const float Seg0 = SegmentDist(Lx, Ly, 0.0f, 0.0f, 0.0f, -Rad * 0.84f);
                        const float Seg1 = SegmentDist(Lx, Ly, 0.0f, 0.0f, std::sin(SweepRad) * Rad * 0.84f, -std::cos(SweepRad) * Rad * 0.84f);
                        const float EdgeD = std::min(Seg0, Seg1);
                        const float SectorSd = std::max(DiscD, (CwAng <= SweepRad) ? -EdgeD : EdgeD);

                        float Cr = 0.055f, Cg = 0.034f, Cb = 0.110f;
                        const float MixT = std::clamp((CwAng / std::max(SweepRad, 0.01f)) * 0.72f + (std::hypot(Lx, Ly) / std::max(Rad * 0.84f, 1.0f)) * 0.28f, 0.0f, 1.0f);
                        const float Hl = std::clamp(1.2f - Seg0, 0.0f, 1.0f) * (Ly <= 0.0f ? 0.35f : 0.0f);
                        const float Pr = Lerp(0.70f, 0.35f, MixT) + 0.28f * Hl;
                        const float Pg = Lerp(0.54f, 0.19f, MixT) + 0.22f * Hl;
                        const float Pb = Lerp(1.00f, 0.72f, MixT) + 0.40f * Hl;
                        const float Pm = Aa(SectorSd);
                        const float Rm = Aa(OutRingD);
                        Cr = Lerp(Lerp(Cr, Pr, Pm), 0.62f, Rm);
                        Cg = Lerp(Lerp(Cg, Pg, Pm), 0.38f, Rm);
                        Cb = Lerp(Lerp(Cb, Pb, Pm), 0.99f, Rm);
                        OutR = std::min(1.0f, Cr); OutG = std::min(1.0f, Cg); OutB = std::min(1.0f, Cb);
                        OutA = std::clamp(std::max(Aa(DiscD), Rm), 0.0f, 1.0f) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 20u)
                    {
                        const float StartA = 2.4783675f, SweepA = 4.4680429f;
                        const float InR = Rad * 0.74f, OutRad = Rad * 0.94f;
                        const float MeanR = 0.5f * (InR + OutRad), HalfW = 0.5f * (OutRad - InR);
                        const float RelMid = WrapAngle(std::atan2(Ly, Lx) - (StartA + 0.5f * SweepA));
                        const float Prog = std::clamp((RelMid + 0.5f * SweepA) / SweepA, 0.0f, 1.0f);
                        const float ArcSd = (std::fabs(RelMid) <= 0.5f * SweepA)
                            ? (std::fabs(std::hypot(Lx, Ly) - MeanR) - HalfW)
                            : (std::min(std::hypot(Lx - std::cos(StartA) * MeanR, Ly - std::sin(StartA) * MeanR),
                                        std::hypot(Lx - std::cos(StartA + SweepA) * MeanR, Ly - std::sin(StartA + SweepA) * MeanR)) - HalfW);

                        float Cr = (Prog < 0.5f) ? Lerp(0.20f, 0.74f, Prog * 2.0f) : Lerp(0.74f, 0.98f, (Prog - 0.5f) * 2.0f);
                        float Cg = (Prog < 0.5f) ? Lerp(0.84f, 0.52f, Prog * 2.0f) : Lerp(0.52f, 0.18f, (Prog - 0.5f) * 2.0f);
                        float Cb = (Prog < 0.5f) ? Lerp(0.97f, 0.88f, Prog * 2.0f) : Lerp(0.88f, 0.35f, (Prog - 0.5f) * 2.0f);

                        const float DotAng = StartA + SweepA * std::clamp(ParamA, 0.04f, 0.94f);
                        const float DotD   = std::hypot(Lx - std::cos(DotAng) * MeanR, Ly - std::sin(DotAng) * MeanR);
                        const float BeadD  = DotD - HalfW * 0.92f;
                        const float FinalD = std::min(std::max(ArcSd, -(DotD - (HalfW + 2.4f))), BeadD);
                        const float Bm     = Aa(BeadD) * 0.65f;
                        OutR = Lerp(Cr, 0.20f, Bm); OutG = Lerp(Cg, 0.84f, Bm); OutB = Lerp(Cb, 0.97f, Bm);
                        OutA = Aa(FinalD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 21u)
                    {
                        const float CubeR = Rad * 0.78f;
                        const float Apoth = CubeR * 0.8660254f;
                        const float Qx = std::fabs(Lx), Qy = std::fabs(Ly);
                        const float HexD = std::max(Qx - Apoth, Qx * 0.5f + Qy * 0.8660254f - Apoth);
                        const float Sw   = Rad * 0.055f;
                        const float Seams = std::min({
                            SegmentDist(Lx, Ly, 0.0f, 0.0f, 0.0f, CubeR) - Sw,
                            SegmentDist(Lx, Ly, 0.0f, 0.0f, -Apoth, -0.5f * CubeR) - Sw,
                            SegmentDist(Lx, Ly, 0.0f, 0.0f,  Apoth, -0.5f * CubeR) - Sw,
                            SegmentDist(Lx, Ly, -0.48f * Apoth, -0.74f * CubeR, 0.48f * Apoth, -0.24f * CubeR) - Sw * 0.88f,
                            SegmentDist(Lx, Ly,  0.48f * Apoth, -0.24f * CubeR, 0.48f * Apoth,  0.02f * CubeR) - Sw * 0.85f });
                        if (Ly < -Qx * 0.57735f) { OutR = 0.99f; OutG = 0.99f; OutB = 1.00f; }
                        else if (Lx < 0.0f)      { OutR = 0.94f; OutG = 0.95f; OutB = 0.99f; }
                        else                     { OutR = 0.85f; OutG = 0.87f; OutB = 0.93f; }
                        OutA = Aa(std::max(HexD, -Seams)) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 22u)
                    {
                        if (ParamA < 0.5f)
                        {
                            const float BowlD = std::max(
                                std::hypot(Lx, Ly + Rad * 0.04f) - Rad * 0.86f,
                                RoundedBoxSdf(Lx, Ly - Rad * 0.38f, Rad * 0.88f, Rad * 0.50f, Rad * 0.22f));
                            const float LipD  = RoundedBoxSdf(Lx, Ly + Rad * 0.21f, Rad * 0.62f, Rad * 0.028f, Rad * 0.028f);
                            const float BowlM = Aa(BowlD);
                            const float LipM  = Aa(LipD) * (1.0f - BowlM);
                            const float Gy    = std::clamp((Ly + Rad * 0.12f) / std::max(Rad * 0.95f, 1.0f), 0.0f, 1.0f);
                            OutR = Lerp(0.56f, Lerp(0.99f, 0.86f, Gy), BowlM);
                            OutG = Lerp(0.36f, Lerp(0.66f, 0.49f, Gy), BowlM);
                            OutB = Lerp(0.08f, Lerp(0.13f, 0.04f, Gy), BowlM);
                            OutA = std::clamp(BowlM + LipM * 0.85f, 0.0f, 1.0f) * E.PrimaryRgba[3];
                        }
                        else
                        {
                            const float HeadD = std::hypot(Lx, Ly + Rad * 0.34f) - Rad * 0.25f;
                            const float BodyD = std::max(std::hypot(Lx, Ly - Rad * 0.54f) - Rad * 0.52f, Ly - Rad * 0.52f);
                            OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                            OutA = Aa(std::min(HeadD, BodyD)) * E.PrimaryRgba[3];
                        }
                    }
                    else if (Variant == 23u)
                    {
                        const float EquipM = Aa(std::min({
                            SegmentDist(Lx, Ly, -Rad * 0.62f, -Rad * 0.08f, Rad * 0.20f, Rad * 0.74f) - Rad * 0.045f,
                            SegmentDist(Lx, Ly, -Rad * 0.72f,  Rad * 0.06f, Rad * 0.08f, Rad * 0.84f) - Rad * 0.042f,
                            SegmentDist(Lx, Ly,  Rad * 0.46f, -Rad * 0.14f, Rad * 0.46f, Rad * 0.54f) - Rad * 0.038f }));
                        const float BodyM = Aa(std::min({
                            SegmentDist(Lx, Ly, -Rad * 0.10f, -Rad * 0.30f,  Rad * 0.22f, -Rad * 0.16f) - Rad * 0.095f,
                            SegmentDist(Lx, Ly, -Rad * 0.06f, -Rad * 0.20f, -Rad * 0.18f,  Rad * 0.24f) - Rad * 0.075f,
                            SegmentDist(Lx, Ly, -Rad * 0.18f,  Rad * 0.24f,  Rad * 0.02f,  Rad * 0.46f) - Rad * 0.068f,
                            SegmentDist(Lx, Ly,  Rad * 0.12f, -Rad * 0.24f,  Rad * 0.46f, -Rad * 0.14f) - Rad * 0.055f,
                            SegmentDist(Lx, Ly, -Rad * 0.10f, -Rad * 0.32f, -Rad * 0.44f, -Rad * 0.34f) - Rad * 0.050f,
                            std::hypot(Lx - Rad * 0.24f, Ly + Rad * 0.44f) - Rad * 0.125f }));
                        OutR = Lerp(0.36f, 0.92f, BodyM);
                        OutG = Lerp(0.86f, 0.98f, BodyM);
                        OutB = Lerp(0.98f, 1.00f, BodyM);
                        OutA = std::clamp(std::max(EquipM, BodyM), 0.0f, 1.0f) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 24u)
                    {
                        const float Rpx = Lx, Rpy = Ly + Rad * 0.04f;
                        const float Rx = Rad * 0.84f, RyTop = Rad * 0.15f;
                        const float Gnx = Lx / (Rad * 0.44f), Gny = (Ly + Rad * 0.10f) / (Rad * 0.34f);
                        const float Et = std::clamp((0.98f - std::hypot(Lx, Ly) / std::max(Rad, 1.0f)) / 0.66f, 0.0f, 1.0f);
                        const float EdgeF = Et * Et * (3.0f - 2.0f * Et);
                        const float CoreG = std::exp(-(Gnx * Gnx + Gny * Gny) * 1.15f) * EdgeF;

                        const float SphD   = std::hypot(Rpx, Rpy) - Rx;
                        const float InBowl = Aa(std::max(SphD, -Rpy - RyTop * 0.2f));
                        const float OutArc = Aa(std::fabs(SphD) - Rad * 0.032f) * (Rpy >= 0.0f ? 1.0f : 0.0f);
                        const float TopRm  = Aa(std::fabs(std::hypot(Rpx / Rx, Rpy / RyTop) - 1.0f) * RyTop * 1.35f - Rad * 0.030f);
                        const float Lat1   = std::fabs(std::hypot(Rpx / (Rx * 0.96f), Rpy / (Rx * 0.46f)) - 1.0f) * (Rx * 0.46f) - Rad * 0.024f;
                        const float Lat2   = std::fabs(std::hypot(Rpx / (Rx * 0.88f), Rpy / (Rx * 0.72f)) - 1.0f) * (Rx * 0.72f) - Rad * 0.024f;
                        const float LatM   = std::max(Aa(Lat1), Aa(Lat2)) * (Rpy >= 0.0f ? 1.0f : 0.0f) * InBowl;

                        float Cr = 0.24f * InBowl + Lerp(0.68f, 1.00f, CoreG) * CoreG * 0.92f;
                        float Cg = 0.03f * InBowl + Lerp(0.10f, 0.38f, CoreG) * CoreG * 0.92f;
                        float Cb = 0.06f * InBowl + Lerp(0.18f, 0.48f, CoreG) * CoreG * 0.92f;
                        const float Wr = (Rpy >= 0.0f ? 0.86f : 0.52f) + 0.14f * CoreG;
                        const float Wg = (Rpy >= 0.0f ? 0.22f : 0.12f) + 0.12f * CoreG;
                        const float Wb = (Rpy >= 0.0f ? 0.28f : 0.16f) + 0.12f * CoreG;
                        const float Wm = std::max(TopRm, std::max(OutArc * 0.85f, LatM * 0.65f));
                        OutR = std::min(1.0f, Lerp(Cr, Wr, Wm));
                        OutG = std::min(1.0f, Lerp(Cg, Wg, Wm));
                        OutB = std::min(1.0f, Lerp(Cb, Wb, Wm));
                        OutA = std::clamp(std::max({ InBowl * 0.78f, Wm, CoreG * 0.90f }), 0.0f, 1.0f) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 25u)
                    {
                        const float Tx = Lx, Ty = Ly - Rad * 0.22f;
                        const float TriD  = EqTriangleUpSdf(Tx, Ty, Rad * 0.68f) - Rad * 0.13f;
                        const float BangD = std::min(
                            SegmentDist(Tx, Ty, 0.0f, -Rad * 0.30f, 0.0f, Rad * 0.06f) - Rad * 0.068f,
                            std::hypot(Tx, Ty - Rad * 0.26f) - Rad * 0.074f);
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(std::max(TriD, -BangD)) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 26u)
                    {
                        const float CircD = std::hypot(Lx, Ly) - Rad * 0.86f;
                        const float ArrD  = std::min({
                            SegmentDist(Lx, Ly, 0.0f, -Rad * 0.42f,  0.0f,       Rad * 0.44f) - Rad * 0.105f,
                            SegmentDist(Lx, Ly, 0.0f, -Rad * 0.44f, -Rad * 0.36f, -Rad * 0.06f) - Rad * 0.105f,
                            SegmentDist(Lx, Ly, 0.0f, -Rad * 0.44f,  Rad * 0.36f, -Rad * 0.06f) - Rad * 0.105f });
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(std::max(CircD, -ArrD)) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 27u)
                    {
                        const float CornerR  = (ParamC > 0.5f) ? ParamC : (std::min(Hx, Hy) * 0.24f);
                        const float CardSd   = RoundedBoxSdf(Lx, Ly, Hx, Hy, CornerR);
                        const float CardMask = Aa(CardSd);
                        if (CardMask > 0.0f)
                        {
                            float Cr = E.SecondaryRgba[0];
                            float Cg = E.SecondaryRgba[1];
                            float Cb = E.SecondaryRgba[2];
                            if (E.SecondaryRgba[3] > 0.5f)
                            {
                                const float Gs = std::max(Hy * 0.38f, 12.0f);
                                const float Uv = (Ly + Hy) / Gs + 0.5f;
                                const float Gl = std::fabs((Uv - std::floor(Uv)) - 0.5f) * Gs;
                                const float Gm = std::clamp(1.1f - Gl, 0.0f, 1.0f);
                                Cr += 0.025f * Gm; Cg += 0.028f * Gm; Cb += 0.030f * Gm;
                            }
                            const float Charge01 = std::clamp(ParamA, 0.04f, 0.98f);
                            const float WaveBase = Lerp(0.68f, -0.66f, Charge01) * Hy;
                            const float WaveY    = WaveBase + std::sin(Lx / std::max(Hx * 0.28f, 1.0f) + ParamB) * (Hy * 0.088f);
                            const float BoltSd   = CroppedLightningBoltSdf(Lx, Ly, Hx, Hy);
                            const float BoltMask = Aa(BoltSd);
                            const float LiqMask  = std::clamp(0.5f - (WaveY - Ly) / 1.25f, 0.0f, 1.0f);

                            const float TopShade = 0.92f + 0.08f * std::clamp(-Ly / std::max(Hy, 1.0f), 0.0f, 1.0f);
                            const float Dr = 0.25f * TopShade, Dg = 0.26f * TopShade, Db = 0.28f * TopShade;
                            const float Crest = std::exp(-std::fabs(Ly - WaveY) / std::max(Hy * 0.035f, 1.0f)) * 0.42f;
                            const float Lr = Lerp(E.PrimaryRgba[0], std::min(1.0f, E.PrimaryRgba[0] + 0.20f), Crest);
                            const float Lg = Lerp(E.PrimaryRgba[1], std::min(1.0f, E.PrimaryRgba[1] + 0.20f), Crest);
                            const float Lb = Lerp(E.PrimaryRgba[2], std::min(1.0f, E.PrimaryRgba[2] + 0.18f), Crest);
                            const float Br = Lerp(Dr, Lr, LiqMask);
                            const float Bg = Lerp(Dg, Lg, LiqMask);
                            const float Bb = Lerp(Db, Lb, LiqMask);

                            const float Zt  = std::clamp((Ly - (WaveY - Hy * 0.14f)) / std::max(Hy * 0.36f, 1.0f), 0.0f, 1.0f);
                            const float Cz  = Zt * Zt * (3.0f - 2.0f * Zt);
                            const float Amb = std::exp(-std::max(BoltSd, 0.0f) / std::max(Hx * 0.22f, 1.0f)) * Cz * 0.28f * (1.0f - BoltMask);
                            Cr = Lerp(Cr + E.PrimaryRgba[0] * Amb, Br, BoltMask);
                            Cg = Lerp(Cg + E.PrimaryRgba[1] * Amb, Bg, BoltMask);
                            Cb = Lerp(Cb + E.PrimaryRgba[2] * Amb, Bb, BoltMask);

                            const float RimM = Aa(std::fabs(CardSd + 0.75f) - 0.75f) * 0.55f;
                            OutR = std::min(1.0f, Cr + 0.08f * RimM);
                            OutG = std::min(1.0f, Cg + 0.09f * RimM);
                            OutB = std::min(1.0f, Cb + 0.10f * RimM);
                            OutA = CardMask * E.PrimaryRgba[3];
                        }
                    }
                    else if (Variant == 28u)
                    {
                        const uint32_t Kind    = static_cast<uint32_t>(std::clamp(std::round(ParamB), 0.0f, 24.0f));
                        const float    ScalePx = std::max(Rad * 0.62f, 1.0f);
                        const float    SdPx    = TelltalePictogramSdf(Kind, Lx / ScalePx, Ly / ScalePx, ParamC) * ScalePx;
                        const float    CoreM   = Aa(SdPx);
                        const float    GlowInt = std::clamp(ParamA, 0.0f, 1.30f);
                        const float    Qt      = std::clamp((0.98f - std::hypot(Lx, Ly) / std::max(Rad, 1.0f)) / 0.64f, 0.0f, 1.0f);
                        const float    QuadAtt = Qt * Qt * (3.0f - 2.0f * Qt);
                        const float    HaloA   = std::exp(-std::max(SdPx, 0.0f) / std::max(Rad * 0.25f, 1.0f)) * 0.70f * GlowInt * QuadAtt;
                        const float    HotMix  = CoreM * std::clamp(GlowInt, 0.0f, 1.0f) * 0.30f;
                        OutR = Lerp(E.PrimaryRgba[0], 1.00f, HotMix);
                        OutG = Lerp(E.PrimaryRgba[1], 0.98f, HotMix);
                        OutB = Lerp(E.PrimaryRgba[2], 0.94f, HotMix);
                        OutA = std::clamp(std::max(CoreM, HaloA), 0.0f, 1.0f) * E.PrimaryRgba[3];
                    }
                }

                OutA *= ScissorW;
                if (OutA <= 1.0e-4f) continue;

                const std::size_t Base = (static_cast<std::size_t>(Py) * W + static_cast<std::size_t>(Px)) * 4u;
                const float InvA = 1.0f - OutA;
                Accum[Base + 0u] = OutR * OutA + Accum[Base + 0u] * InvA;
                Accum[Base + 1u] = OutG * OutA + Accum[Base + 1u] * InvA;
                Accum[Base + 2u] = OutB * OutA + Accum[Base + 2u] * InvA;
                Accum[Base + 3u] = OutA + Accum[Base + 3u] * InvA;
            }
        }
    }

    OutRgba8.resize(static_cast<std::size_t>(W) * H * 4u);
    for (std::size_t Idx = 0u; Idx < OutRgba8.size(); ++Idx)
    {
        OutRgba8[Idx] = static_cast<uint8_t>(std::lround(std::clamp(Accum[Idx], 0.0f, 1.0f) * 255.0f));
    }
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                VALIDATION ENTRYPOINT
//------------------------------------------------------------------------------------------------------------------------

int main()
{
    ProceduralTypefaceSheet Typeface {};
    Typeface.InitializeGeometricTypeface();
    if (!Typeface.QueryInitialized())
    {
        std::cerr << "[FAIL] Typeface sheet failed initialization.\n";
        return 1;
    }

    WindshieldOpticalHudEncoder HudEncoder {};
    InstrumentClusterEncoder    ClusterEncoder {};
    CenterConsoleHmiEncoder     HmiEncoder {};
    CockpitSurfaceRegister      SurfaceRegister {};

    HudEncoder.Initialize();
    ClusterEncoder.Initialize();
    HmiEncoder.Initialize();
    SurfaceRegister.ConfigureControlVehicleDefaults();

    InstrumentPrimitiveBuffer HudBuffer {};
    InstrumentPrimitiveBuffer ClusterBuffer {};
    InstrumentPrimitiveBuffer HmiBuffer {};
    HudBuffer.ConfigureSurface(WindshieldOpticalHudEncoder::DefaultWidthPx, WindshieldOpticalHudEncoder::DefaultHeightPx);
    ClusterBuffer.ConfigureSurface(InstrumentClusterEncoder::DefaultWidthPx, InstrumentClusterEncoder::DefaultHeightPx);
    HmiBuffer.ConfigureSurface(CenterConsoleHmiEncoder::DefaultWidthPx, CenterConsoleHmiEncoder::DefaultHeightPx);

    VehicleInstrumentReading    Reading {};
    HmiInteractiveConfiguration Config {};

    // 1. Benchmark 1,000 live simulated driving ticks across ALL THREE displays + 3D surface register!
    const auto BenchStart = std::chrono::steady_clock::now();
    for (uint32_t Tick = 0u; Tick < 1000u; ++Tick)
    {
        const float TimeS           = static_cast<float>(Tick) * (1.0f / 60.0f);
        Reading.ElapsedSeconds      = TimeS;
        Reading.DeltaSeconds        = 1.0f / 60.0f;
        Reading.SpeedKph            = 168.0f + 42.0f * std::sin(TimeS * 0.9f);
        Reading.EngineRpm           = 5400.0f + 2150.0f * std::sin(TimeS * 1.7f);
        Reading.ActiveGear          = 4;
        Reading.Throttle01          = 0.84f;
        Reading.Brake01             = 0.0f;
        Reading.SteeringNormalized  = 0.28f * std::sin(TimeS * 1.2f);
        Reading.TurboBoostBar       = 1.18f;
        Reading.EngineTorqueNm      = 585.0f;
        Reading.EnginePowerKw       = 368.0f;
        Reading.LateralG            = 0.76f * std::sin(TimeS * 1.2f);
        Reading.LongitudinalG       = 0.42f;
        Reading.AeroDownforceNewtons= 1480.0f;
        Reading.Corners[0]          = { 86.0f, 340.0f, 2.38f, 0.08f, 3620.0f };
        Reading.Corners[1]          = { 91.0f, 355.0f, 2.41f, 0.11f, 4120.0f };
        Reading.Corners[2]          = { 96.0f, 320.0f, 2.36f, 0.16f, 3890.0f };
        Reading.Corners[3]          = { 102.0f, 330.0f, 2.40f, 0.21f, 4340.0f };
        Reading.FuelFraction01      = 0.09f; // Trigger low-fuel interactive HUD + AR fuel route!
        Reading.AugmentedHud.RoadCarpetEnabled        = true;
        Reading.AugmentedHud.FuelStationNearby        = true;
        Reading.AugmentedHud.FuelStationForwardMeters = 52.0f;
        Reading.AugmentedHud.FuelStationLateralMeters = -5.6f;
        Reading.AugmentedHud.LeadVehicleDetected      = true;
        Reading.AugmentedHud.LeadVehicleForwardMeters = 75.0f;
        Reading.AugmentedHud.LeadVehicleLateralMeters = 0.34f;
        Config.FuelStationRouteActive                 = true;

        HmiEncoder.AdvanceWaveformSamples(Reading);
        HudEncoder.EncodeSurface(HudBuffer, Typeface, Reading, Config);
        ClusterEncoder.EncodeSurface(ClusterBuffer, Typeface, Reading, Config);
        HmiEncoder.EncodeSurface(HmiBuffer, Typeface, Reading, Config);
        (void)SurfaceRegister.ConstructWorldSurfaceDescriptors({ 12.0f, -4.0f, 0.0f }, 0.35f, { 11.8f, -3.7f, 1.40f });
    }
    const auto   BenchEnd   = std::chrono::steady_clock::now();
    const double AvgTickUs  = std::chrono::duration<double, std::micro>(BenchEnd - BenchStart).count() / 1000.0;

    std::cout
        << "[PASS] 1000-Tick CPU Primitive Encoding Benchmark (All 3 Surfaces + 3D Projection):\n"
        << "       Mean CPU Latency = " << AvgTickUs << " us / tick (" << (AvgTickUs / 1000.0) << " ms)\n"
        << "       Windshield HUD Instances     = " << HudBuffer.QueryInstanceCount() << " ("
        << (HudBuffer.QueryInstanceCount() * sizeof(InstrumentPrimitiveEntry)) << " B)\n"
        << "       Instrument Cluster Instances = " << ClusterBuffer.QueryInstanceCount() << " ("
        << (ClusterBuffer.QueryInstanceCount() * sizeof(InstrumentPrimitiveEntry)) << " B)\n"
        << "       Center-Console HMI Instances = " << HmiBuffer.QueryInstanceCount() << " ("
        << (HmiBuffer.QueryInstanceCount() * sizeof(InstrumentPrimitiveEntry)) << " B)\n";

    if (AvgTickUs > 1500.0)
    {
        std::cerr << "[FAIL] CPU encoding exceeded budget.\n";
        return 1;
    }

    // 2. Verify 3D Ray-Quad Touch Hit Solver & Interactive HMI Command Routing
    const SpatialVector3D DriverEye { -0.18f, 0.34f, 1.40f };
    const SpatialVector3D HmiCenter {  0.65f, -0.07f, 1.115f };
    const SpatialVector3D AimRay {
        HmiCenter.X - DriverEye.X,
        HmiCenter.Y - DriverEye.Y,
        HmiCenter.Z - DriverEye.Z,
    };
    const CockpitRayTouchResult TouchHit = SurfaceRegister.EvaluateTouchRayIntersection(
        DriverEye, AimRay, { 0.0f, 0.0f, 0.0f }, 0.0f);
    if (!TouchHit.SurfaceHit || std::fabs(TouchHit.NormalizedU - 0.5f) > 0.06f || std::fabs(TouchHit.NormalizedV - 0.5f) > 0.06f)
    {
        std::cerr << "[FAIL] 3D HMI ray-quad touch intersection failed.\n";
        return 1;
    }

    // Verify default VehicleInstrumentReading starts at 0 speed, 0 RPM, and Neutral (ActiveGear == 0)
    {
        const VehicleInstrumentReading DefaultReading {};
        if (DefaultReading.SpeedKph != 0.0f || DefaultReading.EngineRpm != 0.0f || DefaultReading.ActiveGear != 0)
        {
            std::cerr << "[FAIL] VehicleInstrumentReading must default to 0 speed, 0 RPM, and Neutral (0)!\n";
            return 1;
        }
    }

    // Verify opening All-Apps Drawer from Android Home Dock (900, 616) -> tapping Climate squircle (190, 412) activates CabinClimate
    const HmiTouchCommand OpenAllAppsBtn = HmiEncoder.ResolveTouchCommand(900.0f / 1280.0f, 616.0f / 720.0f);
    CenterConsoleHmiEncoder::ApplyTouchCommand(OpenAllAppsBtn, Config);
    HmiEncoder.EncodeSurface(HmiBuffer, Typeface, Reading, Config);
    const HmiTouchCommand ClimateBtn = HmiEncoder.ResolveTouchCommand(190.0f / 1280.0f, 412.0f / 720.0f);
    CenterConsoleHmiEncoder::ApplyTouchCommand(ClimateBtn, Config);
    if (Config.ActivePage != HmiPageCategory::CabinClimate)
    {
        std::cerr << "[FAIL] HMI touch command routing did not activate CabinClimate page.\n";
        return 1;
    }

    // Verify interactive 3D Right Dashboard Widget Display touch hit-testing
    const SpatialVector3D WidgetCenter { 0.665f, -0.465f, 1.172f };
    const SpatialVector3D WidgetRay {
        WidgetCenter.X - DriverEye.X,
        WidgetCenter.Y - DriverEye.Y,
        WidgetCenter.Z - DriverEye.Z,
    };
    const CockpitRayTouchResult WidgetTouch = SurfaceRegister.EvaluateTouchRayIntersection(
        DriverEye, WidgetRay, { 0.0f, 0.0f, 0.0f }, 0.0f);
    if (!WidgetTouch.SurfaceHit || WidgetTouch.HitSurface != CockpitSurfaceOrdinal::DashboardWidgetDisplay)
    {
        std::cerr << "[FAIL] 3D Dashboard Widget Display ray-quad touch intersection failed.\n";
        return 1;
    }

    // Verify interactive 3D Collimated Windshield HUD touch hit-testing & fuel command routing
    const SpatialVector3D HudCenter { 0.97f, 0.34f, 1.355f };
    const SpatialVector3D HudRay {
        HudCenter.X - DriverEye.X,
        HudCenter.Y - DriverEye.Y,
        HudCenter.Z - DriverEye.Z,
    };
    const CockpitRayTouchResult HudTouch = SurfaceRegister.EvaluateTouchRayIntersection(
        DriverEye, HudRay, { 0.0f, 0.0f, 0.0f }, 0.0f);
    if (!HudTouch.SurfaceHit || HudTouch.HitSurface != CockpitSurfaceOrdinal::WindshieldOpticalHud)
    {
        std::cerr << "[FAIL] 3D Collimated Windshield HUD ray intersection failed.\n";
        return 1;
    }
    const HudTouchCommand FuelHudCmd = HudEncoder.ResolveTouchCommand(188.0f / 1024.0f, 184.0f / 512.0f);
    if (FuelHudCmd != HudTouchCommand::RefuelVehicleReserve)
    {
        std::cerr << "[FAIL] Interactive Windshield HUD fuel button hit-test failed.\n";
        return 1;
    }

    // 3. Emit Deterministic High-Res Reference PNG Visual Renders
    const std::filesystem::path OutDir = "Exhibits/Images/VehicleInstrumentation";
    std::vector<uint8_t> RgbaOut {};

    // Render 1A: Interactive AR Windshield HUD (Road Carpet + Fuel Station Exit Path + 75M Lead Lock + Low-Fuel Prompt)
    Config.ActivePage             = HmiPageCategory::VehicleDynamics;
    Config.DriveProfile           = VehicleDriveProfile::Sport;
    Config.FuelStationRouteActive = true;
    Config.HoveredHudCommand      = HudTouchCommand::RefuelVehicleReserve;
    Reading.FuelFraction01        = 0.08f;
    HudEncoder.EncodeSurface(HudBuffer, Typeface, Reading, Config);
    RasterizePrimitiveStreamReference(HudBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.025f, 0.045f, 0.070f, 1.0f }, RgbaOut);
    if (!WriteUncompressedRgbaPng(OutDir / "WindshieldOpticalHudRender.png", HudBuffer.QueryWidthPx(), HudBuffer.QueryHeightPx(), RgbaOut))
    {
        return 1;
    }

    // Render 1B: AR Windshield Hazard Alert Mode (Oncoming Lane Warning + Bio-LiDAR Animal Crossing Stag Animation!)
    Reading.FuelFraction01                           = 0.76f;
    Config.FuelStationRouteActive                    = false;
    Config.HoveredHudCommand                         = HudTouchCommand::None;
    Reading.AugmentedHud.LeadVehicleDetected         = false;
    Reading.AugmentedHud.OncomingLaneThreatActive    = true;
    Reading.AugmentedHud.OncomingForwardMeters       = 68.0f;
    Reading.AugmentedHud.OncomingLateralMeters       = 3.4f;
    Reading.AugmentedHud.OncomingTimeToCollisionSec  = 1.6f;
    Reading.AugmentedHud.AnimalCrossingActive        = true;
    Reading.AugmentedHud.AnimalForwardMeters         = 34.0f;
    Reading.AugmentedHud.AnimalLateralMeters         = -1.8f;
    Reading.AugmentedHud.AnimalStridePhase           = 0.8f;
    HudEncoder.EncodeSurface(HudBuffer, Typeface, Reading, Config);
    RasterizePrimitiveStreamReference(HudBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.025f, 0.045f, 0.070f, 1.0f }, RgbaOut);
    if (!WriteUncompressedRgbaPng(OutDir / "WindshieldArHazardAlertRender.png", HudBuffer.QueryWidthPx(), HudBuffer.QueryHeightPx(), RgbaOut))
    {
        return 1;
    }

    static_assert(static_cast<uint8_t>(ClusterDesignTheme::Count) == 5u, "Expected 5 cluster themes.");

    // Render 2: Cluster Theme 0 (Sport Chrono & G-Meter Cluster)
    {
        InstrumentClusterEncoder FreshSportCluster {};
        FreshSportCluster.Initialize();
        VehicleInstrumentReading SportRead = Reading;
        SportRead.SpeedKph           = 0.0f;
        SportRead.EngineRpm          = 750.0f;
        SportRead.ActiveGear         = 0;
        SportRead.FuelFraction01     = 0.62f;
        SportRead.CoolantTempCelsius = 90.0f;
        SportRead.LateralG           = 0.0f;
        SportRead.LongitudinalG      = 0.0f;
        SportRead.DeltaSeconds       = 0.05f;
        HmiInteractiveConfiguration SportCfg = Config;
        SportCfg.ClusterTheme = ClusterDesignTheme::SportChronoGForce;
        SportCfg.DriveProfile = VehicleDriveProfile::Sport;
        for (int Warm = 0; Warm < 24; ++Warm)
        {
            FreshSportCluster.EncodeSurface(ClusterBuffer, Typeface, SportRead, SportCfg);
        }
        RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.03f, 0.035f, 0.045f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "ClusterSportGForceRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
    }

    // Render 6: Cluster Theme 4 (Apex Hockey-Stick Ribbon Cluster — matching reference 2)
    {
        InstrumentClusterEncoder FreshHockeyCluster {};
        FreshHockeyCluster.Initialize();
        VehicleInstrumentReading HockeyRead = Reading;
        HockeyRead.EngineRpm          = 5150.0f;
        HockeyRead.SpeedKph           = 110.0f / 0.621371f;
        HockeyRead.ActiveGear         = 5;
        HockeyRead.FuelFraction01     = 0.56f;
        HockeyRead.EstimatedRangeKm   = 173.0f / 0.621371f;
        HockeyRead.CoolantTempCelsius = (200.0f - 32.0f) / 1.8f;
        HockeyRead.OdometerKm         = 248.7f / 0.621371f;
        HockeyRead.DeltaSeconds       = 0.05f;
        HmiInteractiveConfiguration HockeyCfg = Config;
        HockeyCfg.ClusterTheme = ClusterDesignTheme::ApexHockeyRibbon;
        HockeyCfg.DriveProfile = VehicleDriveProfile::Sport;
        for (int Warm = 0; Warm < 24; ++Warm)
        {
            FreshHockeyCluster.EncodeSurface(ClusterBuffer, Typeface, HockeyRead, HockeyCfg);
        }
        RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.01f, 0.01f, 0.014f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "ClusterApexHockeyRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
    }

    // Render 7: Instrument Cluster Theme 5 — LuxuryFiligreeMedallion (98 km/h)
    {
        InstrumentClusterEncoder FreshMandalaCluster {};
        FreshMandalaCluster.Initialize();
        VehicleInstrumentReading MandalaRead = Reading;
        MandalaRead.EngineRpm    = 3100.0f;
        MandalaRead.SpeedKph     = 98.0f;
        MandalaRead.DeltaSeconds = 0.05f;
        HmiInteractiveConfiguration MandalaCfg = Config;
        MandalaCfg.ClusterTheme = ClusterDesignTheme::LuxuryFiligreeMedallion;
        for (int Warm = 0; Warm < 24; ++Warm)
        {
            FreshMandalaCluster.EncodeSurface(ClusterBuffer, Typeface, MandalaRead, MandalaCfg);
        }
        RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.012f, 0.010f, 0.014f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "ClusterLuxuryFiligreeRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
    }

    // Render 8: Instrument Cluster Theme 6 — CobaltDualDialShowcase (69 Km/h, 3.5 x 1000rmp, 15874 Km)
    {
        InstrumentClusterEncoder FreshCobaltCluster {};
        FreshCobaltCluster.Initialize();
        VehicleInstrumentReading CobaltRead = Reading;
        CobaltRead.EngineRpm          = 3500.0f;
        CobaltRead.SpeedKph           = 69.0f;
        CobaltRead.ActiveGear         = 4;
        CobaltRead.FuelFraction01     = 0.80f;
        CobaltRead.CoolantTempCelsius = 92.0f;
        CobaltRead.OdometerKm         = 15874.0f;
        CobaltRead.EscIntervening     = false;
        CobaltRead.DeltaSeconds       = 0.05f;
        HmiInteractiveConfiguration CobaltCfg = Config;
        CobaltCfg.ClusterTheme = ClusterDesignTheme::CobaltDualDialShowcase;
        for (int Warm = 0; Warm < 24; ++Warm)
        {
            FreshCobaltCluster.EncodeSurface(ClusterBuffer, Typeface, CobaltRead, CobaltCfg);
        }
        RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.018f, 0.028f, 0.044f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "ClusterCobaltDualDialRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
    }

    // Render 8B: Instrument Cluster Theme 4 — GrandTourerQuadWing (0..10 x1000 RPM Brushed Titanium Bezel + 4 Concentric Wing Arcs)
    {
        InstrumentClusterEncoder FreshGtCluster {};
        FreshGtCluster.Initialize();
        VehicleInstrumentReading GtRead = Reading;
        GtRead.EngineRpm          = 0.0f;
        GtRead.SpeedKph           = 0.0f;
        GtRead.ActiveGear         = 0;
        GtRead.FuelFraction01     = 0.92f;
        GtRead.CoolantTempCelsius = 88.0f; // ~190 °F
        GtRead.TurboBoostBar      = 0.0f;
        GtRead.OdometerKm         = 0.0f;
        GtRead.DeltaSeconds       = 0.05f;
        HmiInteractiveConfiguration GtCfg = Config;
        GtCfg.ClusterTheme = ClusterDesignTheme::GrandTourerQuadWing;
        for (int Warm = 0; Warm < 24; ++Warm)
        {
            FreshGtCluster.EncodeSurface(ClusterBuffer, Typeface, GtRead, GtCfg);
        }
        RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.0f, 0.0f, 0.0f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "ClusterGrandTourerQuadWingRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
    }

    // Render 9: Center-Console HMI Tablet (Vehicle Dynamics + Dyno + Chassis Thermal Page)
    Config.ActivePage   = HmiPageCategory::VehicleDynamics;
    Config.DriveProfile = VehicleDriveProfile::Sport;
    // Render 9: Interactive Android Center-Console HMI + Full Application Suite using TrueType Poppins-Medium
    ProceduralTypefaceSheet AndroidTypeface {};
    AndroidTypeface.InitializeGeometricTypeface();
    if (!AndroidTypeface.LoadTrueTypeFile("Workbench/Fonts/Poppins-Medium.ttf", false))
    {
        std::cerr << "[FAIL] Could not load Workbench/Fonts/Poppins-Medium.ttf for Android HMI renders!\n";
        return 1;
    }

    HmiEncoder.EncodeSurface(HmiBuffer, AndroidTypeface, Reading, Config);
    RasterizePrimitiveStreamReference(HmiBuffer, AndroidTypeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
    if (!WriteUncompressedRgbaPng(OutDir / "CenterConsoleHmiPagesRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
    {
        return 1;
    }

    // Render 9B..9I + Android 14 Material You App Suite & 3D ControlVehicle Studio Verification
    {
        VehicleStudioAssets StudioAssets {};
        if (!StudioAssets.LoadFromDisk())
        {
            std::cerr << "[FAIL] Could not load Content/Geometry/Vehicles/ControlVehicle{Body,Rim,Tyre}.face!\n";
            return 1;
        }
        std::cout << "[PASS] Loaded 3D ControlVehicle binary .face meshes ("
                  << StudioAssets.Body.Triangles.size() << " body + "
                  << StudioAssets.Rim.Triangles.size()  << " rim + "
                  << StudioAssets.Tyre.Triangles.size() << " tyre faces).\n";

        constexpr uint32_t StudioW = 960u;
        constexpr uint32_t StudioH = 540u;
        std::vector<uint8_t> StudioRgba {};

        CenterConsoleHmiEncoder AppHmi {};
        AppHmi.Initialize();
        HmiInteractiveConfiguration AppCfg {};
        AppCfg.ActivePage          = HmiPageCategory::AppLauncherHome;
        AppCfg.LauncherAllAppsOpen = false;
        VehicleInstrumentReading AppRead {}; // Default parked at 0 km/h, 0 RPM, Neutral!
        AppRead.DeltaSeconds   = 0.05f;
        AppRead.ElapsedSeconds = 2.4;

        // Screen 1: Spacious Android Home Screen with 3D ControlVehicle centerpiece + Favorites Dock
        for (int Warm = 0; Warm < 18; ++Warm)
        {
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiAndroidHomeRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Screen 2: Tap All-Apps Drawer button (900, 616 in bottom Favorites Dock) -> Clean 6x2 Squircle App Grid!
        const HmiTouchCommand OpenDrawerCmd = AppHmi.ResolveTouchCommand(900.0f / 1280.0f, 616.0f / 720.0f);
        CenterConsoleHmiEncoder::ApplyTouchCommand(OpenDrawerCmd, AppCfg);
        if (!AppCfg.LauncherAllAppsOpen)
        {
            std::cerr << "[FAIL] Tapping AppDrawerDots in Favorites Dock did not open All-Apps Drawer!\n";
            return 1;
        }
        for (int Warm = 0; Warm < 8; ++Warm)
        {
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiAppLauncherGridRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Verify tapping the first squircle icon (Car settings at 190, 226) in the All-Apps Drawer launches VehicleCustomizerApp
        const HmiTouchCommand LaunchCustomCmd = AppHmi.ResolveTouchCommand(190.0f / 1280.0f, 226.0f / 720.0f);
        CenterConsoleHmiEncoder::ApplyTouchCommand(LaunchCustomCmd, AppCfg);
        if (AppCfg.ActivePage != HmiPageCategory::VehicleCustomizerApp || AppCfg.LauncherAllAppsOpen)
        {
            std::cerr << "[FAIL] Tapping Car settings squircle did not launch VehicleCustomizerApp!\n";
            return 1;
        }

        // Car Settings Tab 1: Lights & ambient (3D ControlVehicle + Laser High + Ice Cyan Ambient + Welcome Carpet)
        AppCfg.CustomizerSection      = VehicleCustomizerSection::ExteriorCabinLighting;
        AppCfg.HeadlampMode           = ExteriorHeadlampMode::LaserHigh;
        AppCfg.CabinAmbientColorIndex = 0u;
        for (int Warm = 0; Warm < 14; ++Warm)
        {
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiCarConfigLightingRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Car Settings Tab 2: Air suspension — verify BOTH Slammed (-45 mm) & Lifted (+55 mm) + Active Bounce Heave!
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectCustomizerSuspension, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectRideHeightLow, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::RideHeightDecrease, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::RideHeightDecrease, AppCfg);
        for (int Step = 0; Step < 28; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
        }
        const float SlammedHeaveM = AppCfg.SuspensionHeaveMeters;
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng("/tmp/suspension_slammed.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Now Lift to +55 mm and verify huge positive heave delta (> 0.35 m total 3D vertical chassis travel!)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectRideHeightLift, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::RideHeightIncrease, AppCfg);
        for (int Step = 0; Step < 28; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
        }
        const float LiftedHeaveM = AppCfg.SuspensionHeaveMeters;
        if ((LiftedHeaveM - SlammedHeaveM) < 0.36f)
        {
            std::cerr << "[FAIL] Air suspension 3D vertical travel too small (" << (LiftedHeaveM - SlammedHeaveM) << " m)!\n";
            return 1;
        }
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiCarConfigSuspensionRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Verify Active Bounce Demo pumps chassis vertically!
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ToggleSuspensionBounceDemo, AppCfg);
        float MinBounce = +10.0f, MaxBounce = -10.0f;
        for (int Step = 0; Step < 40; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
            MinBounce = std::min(MinBounce, AppCfg.SuspensionHeaveMeters);
            MaxBounce = std::max(MaxBounce, AppCfg.SuspensionHeaveMeters);
        }
        if ((MaxBounce - MinBounce) < 0.16f)
        {
            std::cerr << "[FAIL] ToggleSuspensionBounceDemo did not oscillate chassis vertically!\n";
            return 1;
        }
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ToggleSuspensionBounceDemo, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectRideHeightNormal, AppCfg);

        // Car Settings Tab 3: Seats & cabin (3D ControlVehicle X-ray cutaway + articulating 3D Lounge seats + Lumbar Wave)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectCustomizerSeating, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectSeatingLounge, AppCfg);
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiCarConfigSeatingRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Discover Feed & Magazine App (verify direct story selection + like)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::LaunchEditorialFeedApp, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::FeedSelectStory1, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::FeedSelectStory0, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::FeedToggleLike, AppCfg);
        for (int Warm = 0; Warm < 14; ++Warm)
        {
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RasterizePrimitiveStreamReference(HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(), { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiFeedMagazineRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Play Store: Trigger live package download on Slot 1 (Tidal Lossless HiFi), capture mid-download, then finish install!
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::LaunchApplicationMarket, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::MarketTriggerSlot1, AppCfg);
        for (int Step = 0; Step < 14; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RasterizePrimitiveStreamReference(HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(), { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiAppMarketStoreRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
        for (int Step = 0; Step < 24; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
        }
        if ((AppCfg.MarketInstalledMask & (1u << 1u)) == 0u || AppCfg.MarketDownloadingSlot != -1)
        {
            std::cerr << "[FAIL] Play Store live download did not transition to Installed!\n";
            return 1;
        }

        // Playable 3-Game 3D ControlVehicle Motorsport Suite Verification!
        // Game 1/3: Wangan Outrun GT (3D Highway Night Weaver + Twin Nitro)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::LaunchArcadeGameApp, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeSelectGameOutrun, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeTriggerBoost, AppCfg);
        for (int Step = 0; Step < 28; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiArcadeGameCenterRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Game 2/3: Touge Drift Arena (Real 2D Slip-Angle Powerslide + 4 Apex Clipping Zones)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeSelectGameDrift, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeTriggerBoost, AppCfg);
        for (int Step = 0; Step < 32; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        if (AppCfg.ArcadeDriftSlipDeg < 15.0f || AppCfg.ArcadeScorePoints == 0u)
        {
            std::cerr << "[FAIL] TougeDriftArena did not produce valid slip angle & drift score!\n";
            return 1;
        }
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng("/tmp/arcade_drift.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Game 3/3: Parktronic Slalom & Precision Bay (Ultrasonic Radar + 3D Pylons)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadeSelectGameSlalom, AppCfg);
        for (int Step = 0; Step < 26; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
            AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        }
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng("/tmp/arcade_slalom.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Also capture upgraded Climate (dual SeatClimateMedallions + 3D ControlVehicle) & Entertainment (56-bar Soundwave)
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectPageClimate, AppCfg);
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        RenderControlVehicleStudioRgba8(StudioAssets, AppRead, AppCfg, StudioW, StudioH, StudioRgba);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut, StudioRgba, StudioW, StudioH);
        if (!WriteUncompressedRgbaPng("/tmp/hmi_climate.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::SelectPageMedia, AppCfg);
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng("/tmp/hmi_media.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::LaunchArcadeGameApp, AppCfg);

        AppCfg.ArcadeRoundOver   = true;
        AppCfg.ArcadeShieldCount = 0u;
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::ArcadePlayAgain, AppCfg);
        if (AppCfg.ArcadeRoundOver || AppCfg.ArcadeShieldCount != 3u || AppCfg.ArcadeScorePoints != 0u)
        {
            std::cerr << "[FAIL] Arcade Play Again command did not cleanly reset round!\n";
            return 1;
        }

        // Verify Android Recents button (at 748, 692) opens RecentAppsOverview, and Android Back returns to clean Android Home
        const HmiTouchCommand RecentsCmd = AppHmi.ResolveTouchCommand(748.0f / 1280.0f, 692.0f / 720.0f);
        CenterConsoleHmiEncoder::ApplyTouchCommand(RecentsCmd, AppCfg);
        if (AppCfg.ActivePage != HmiPageCategory::RecentAppsOverview)
        {
            std::cerr << "[FAIL] Android Recents button did not open RecentAppsOverview!\n";
            return 1;
        }
        CenterConsoleHmiEncoder::ApplyTouchCommand(HmiTouchCommand::AndroidNavigateBack, AppCfg);
        if (AppCfg.ActivePage != HmiPageCategory::AppLauncherHome || AppCfg.LauncherAllAppsOpen)
        {
            std::cerr << "[FAIL] Android Back navigation did not return to AppLauncherHome!\n";
            return 1;
        }

        // Verify Messenger App launch directly from Android Favorites Dock (662, 602), 3-column layout, Dark/Light mode, Call & Quick Send!
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        const HmiTouchCommand DockMsgCmd = AppHmi.ResolveTouchCommand(662.0f / 1280.0f, 602.0f / 720.0f);
        if (DockMsgCmd != HmiTouchCommand::LaunchMessagingApp)
        {
            std::cerr << "[FAIL] Expected Messenger Favorites Dock icon at (662, 602) to resolve LaunchMessagingApp!\n";
            return 1;
        }
        CenterConsoleHmiEncoder::ApplyTouchCommand(DockMsgCmd, AppCfg);
        if (AppCfg.ActivePage != HmiPageCategory::MessagingChatApp || AppCfg.MessengerSelectedThread != 3u)
        {
            std::cerr << "[FAIL] LaunchMessagingApp did not open MessagingChatApp on default thread 3 (Alamos Apartment)!\n";
            return 1;
        }
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        if (HmiBuffer.QueryInstanceCount() < 220u)
        {
            std::cerr << "[FAIL] MessagingChatApp produced fewer than expected SDF primitives!\n";
            return 1;
        }
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "HmiMessengerAppRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Test interactive touch commands inside Messenger: Light Mode toggle, Change Color, Call Group timer, Send Quick Message, Thread switch
        const HmiTouchCommand LightCmd = AppHmi.ResolveTouchCommand(54.0f / 1280.0f, 622.0f / 720.0f);
        const HmiTouchCommand TintCmd  = AppHmi.ResolveTouchCommand(1115.0f / 1280.0f, 320.0f / 720.0f);
        const HmiTouchCommand CallCmd  = AppHmi.ResolveTouchCommand(1048.0f / 1280.0f, 234.0f / 720.0f);
        const HmiTouchCommand SendCmd  = AppHmi.ResolveTouchCommand(150.0f / 1280.0f, 616.0f / 720.0f);
        const HmiTouchCommand Thd0Cmd  = AppHmi.ResolveTouchCommand(150.0f / 1280.0f, 158.0f / 720.0f);
        CenterConsoleHmiEncoder::ApplyTouchCommand(LightCmd, AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(TintCmd,  AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(CallCmd,  AppCfg);
        CenterConsoleHmiEncoder::ApplyTouchCommand(SendCmd,  AppCfg);
        for (int Step = 0; Step < 25; ++Step)
        {
            CenterConsoleHmiEncoder::AdvanceApplicationTimeline(0.05f, AppCfg);
        }
        if (!AppCfg.MessengerLightTheme ||
            AppCfg.MessengerAccentTintIndex != 1u ||
            !AppCfg.MessengerVoiceCallActive ||
            AppCfg.MessengerCallTimerSec < 1.0f ||
            AppCfg.MessengerSentMessageCount != 1u)
        {
            std::cerr << "[FAIL] Messenger interactive Light Mode / Accent / Voice Call / Quick Send state transitions failed!\n";
            return 1;
        }
        AppHmi.EncodeSurface(HmiBuffer, AndroidTypeface, AppRead, AppCfg);
        RasterizePrimitiveStreamReference(
            HmiBuffer, AndroidTypeface, AppHmi.InspectWaveformTexelsRgba8(),
            { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng("/tmp/messenger_light_interactive.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
        CenterConsoleHmiEncoder::ApplyTouchCommand(Thd0Cmd, AppCfg);
        if (AppCfg.MessengerSelectedThread != 0u || AppCfg.MessengerSentMessageCount != 0u)
        {
            std::cerr << "[FAIL] Selecting Messenger thread 0 did not switch active conversation!\n";
            return 1;
        }

        std::cout << "[PASS] Android 14 Material You Tablet Suite verified (3D Android Home -> Clean 12-App Drawer -> Messenger Chat App -> 3D Car Settings -> Discover -> Play Store -> 3D Apex GT Rush -> Recents).\n";
    }

    // Render 10 & 11 + Popup Self-Destruction Lifecycle Proof: On-Screen Dashboard Widgets & 1-5s Transient Popups
    {
        InstrumentPrimitiveBuffer WidgetBuf {};
        WidgetBuf.ConfigureSurface(1280u, 720u);
        DashboardWidgetOverlayEncoder WidgetOverlay {};
        WidgetOverlay.Initialize();

        VehicleInstrumentReading WRead = Reading;
        WRead.FuelFraction01    = 0.68f;
        WRead.CoolantTempCelsius= 91.0f;
        WRead.TurboBoostBar     = 0.92f;
        WRead.HeadingDegrees    = 149.0f;
        WRead.EscIntervening    = false;
        WRead.AugmentedHud.OncomingLaneThreatActive = false;
        WRead.AugmentedHud.AnimalCrossingActive     = false;
        WRead.DeltaSeconds      = 0.10f;
        WRead.ElapsedSeconds    = 1.25;

        HmiInteractiveConfiguration WCfg = Config;
        WCfg.WidgetLayout         = DashboardWidgetLayout::CircularComplications;
        WCfg.PopupLifetimeSeconds = 3.5f;

        WidgetOverlay.SpawnPopup(DashboardPopupKind::FuelLowWarning, "Fuel Reserve Low", "6.2L Left  -  32 km Range  -  Oasis 168 m", 2.0f);
        WidgetOverlay.SpawnPopup(DashboardPopupKind::CrewChatMessage, "Convoy Crew Chat", "Lead Car: Sector 2 clear, apex line open", 3.8f);

        // Advance 0.6s into animation so spring pop-in has settled and countdown arcs are visibly draining
        for (int Step = 0; Step < 6; ++Step)
        {
            WidgetOverlay.EncodeSurface(WidgetBuf, Typeface, WRead, WCfg);
        }
        if (WidgetOverlay.InspectActivePopupCount() != 2u)
        {
            std::cerr << "[FAIL] Expected 2 active transient popups at t=0.6s!\n";
            return 1;
        }
        RasterizePrimitiveStreamReference(WidgetBuf, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.015f, 0.018f, 0.025f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "DashboardWidgetsComplicationsRender.png", WidgetBuf.QueryWidthPx(), WidgetBuf.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Advance another 1.6s (total 2.2s > 2.0s) -> FuelLowWarning MUST self-destruct, leaving CrewChatMessage (1 popup)
        for (int Step = 0; Step < 16; ++Step)
        {
            WidgetOverlay.EncodeSurface(WidgetBuf, Typeface, WRead, WCfg);
        }
        if (WidgetOverlay.InspectActivePopupCount() != 1u)
        {
            std::cerr << "[FAIL] Expected FuelLowWarning to self-destruct after 2.0s!\n";
            return 1;
        }

        // Advance another 1.8s (total 4.0s > 3.8s) -> ALL transient popups MUST be destroyed (0 active)
        for (int Step = 0; Step < 18; ++Step)
        {
            WidgetOverlay.EncodeSurface(WidgetBuf, Typeface, WRead, WCfg);
        }
        if (WidgetOverlay.InspectActivePopupCount() != 0u)
        {
            std::cerr << "[FAIL] Expected all transient popups to self-destruct after 3.8s!\n";
            return 1;
        }
        std::cout << "[PASS] Transient Dashboard Popup 1-5s Self-Destruction Lifecycle verified (2 -> 1 -> 0 active).\n";

        // Render Bento Telemetry Cards + Active Hazard & SOS Popups
        InstrumentPrimitiveBuffer BentoBuf {};
        BentoBuf.ConfigureSurface(1280u, 720u);
        WCfg.WidgetLayout = DashboardWidgetLayout::BentoTelemetryCards;
        WidgetOverlay.SpawnPopup(DashboardPopupKind::HazardProximityAlert, "Forward Hazard Alert", "Closing on 75 m vehicle - check braking", 3.5f);
        WidgetOverlay.SpawnPopup(DashboardPopupKind::EmergencySosReady, "SOS Telematics Armed", "5G eSIM emergency beacon locked", 4.5f);
        for (int Step = 0; Step < 5; ++Step)
        {
            WidgetOverlay.EncodeSurface(BentoBuf, Typeface, WRead, WCfg);
        }
        RasterizePrimitiveStreamReference(BentoBuf, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.015f, 0.018f, 0.025f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "DashboardWidgetsBentoRender.png", BentoBuf.QueryWidthPx(), BentoBuf.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Render 13: All 16 Horological & Biometric Watch-Ultra Complications (4x4 Matrix) + 5-Slot Bottom Dock
        DashboardWidgetOverlayEncoder ChronoOverlay {};
        ChronoOverlay.Initialize();
        InstrumentPrimitiveBuffer ChronoBuf {};
        ChronoBuf.ConfigureSurface(1280u, 720u);
        VehicleInstrumentReading CRead = WRead;
        CRead.FuelFraction01      = 0.5714f; // -> 1.2L on compact scale!
        CRead.EstimatedRangeKm    = 343.75f; // -> 8h 15m endurance!
        CRead.EngineRpm           = 2520.0f; // -> 90dB acoustic meter!
        CRead.EnginePowerKw       = 42.0f;   // -> inner yellow activity ring ~36%!
        CRead.Throttle01          = 0.0f;    // -> BPM 72, 18% plasma bowl!
        CRead.LongitudinalG       = 0.0f;
        CRead.LateralG            = 0.0f;
        CRead.ChassisPitchDegrees = 0.0f;    // -> 36% H emerald elevation!
        CRead.ElapsedSeconds    = 0.0;
        HmiInteractiveConfiguration CCfg = WCfg;
        CCfg.WidgetLayout      = DashboardWidgetLayout::HorologicalComplications;
        CCfg.DriverTempCelsius = 20.5f;    // -> 10 C^ 3-stop gradient arc!
        ChronoOverlay.EncodeSurface(ChronoBuf, Typeface, CRead, CCfg);

        const DashboardWidgetTouchResult ChronoTabHit   = ChronoOverlay.EvaluateTouchNormalized(0.22f, 0.95f);
        const DashboardWidgetTouchResult EvTabHit       = ChronoOverlay.EvaluateTouchNormalized(0.345f, 0.95f);
        const DashboardWidgetTouchResult TelltaleTabHit = ChronoOverlay.EvaluateTouchNormalized(0.655f, 0.95f);
        if (!ChronoTabHit.LayoutModeCycled || ChronoTabHit.SelectedLayoutIndex != 1u ||
            !EvTabHit.LayoutModeCycled || EvTabHit.SelectedLayoutIndex != 2u ||
            !TelltaleTabHit.LayoutModeCycled || TelltaleTabHit.SelectedLayoutIndex != 3u)
        {
            std::cerr << "[FAIL] Expected 7-slot dock tabs to select Horological (1), EvDynamics (2), Telltales (3)!\n";
            return 1;
        }

        RasterizePrimitiveStreamReference(ChronoBuf, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.015f, 0.018f, 0.025f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "DashboardWidgetsHorological16Render.png", ChronoBuf.QueryWidthPx(), ChronoBuf.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Render 14: EV Charging, Emerald Fuel Ring, Amber Oil Service, Roll Clinometer & Liquid-Lightning Cards
        DashboardWidgetOverlayEncoder EvOverlay {};
        EvOverlay.Initialize();
        InstrumentPrimitiveBuffer EvBuf {};
        EvBuf.ConfigureSurface(1280u, 720u);
        VehicleInstrumentReading EvRead = WRead;
        EvRead.FuelFraction01     = 0.60f;
        EvRead.EstimatedRangeKm   = 320.0f;
        EvRead.SpeedKph           = 120.0f;
        EvRead.ChassisRollDegrees = -10.0f;
        EvRead.ElapsedSeconds     = 0.25;
        HmiInteractiveConfiguration EvCfg = WCfg;
        EvCfg.WidgetLayout = DashboardWidgetLayout::EvDynamicsCards;
        EvOverlay.EncodeSurface(EvBuf, Typeface, EvRead, EvCfg);

        RasterizePrimitiveStreamReference(EvBuf, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.015f, 0.018f, 0.025f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "DashboardWidgetsEvDynamicsRender.png", EvBuf.QueryWidthPx(), EvBuf.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }

        // Render 15: 43-Item Glowing ISO Vehicle Informational Status Telltale Matrix
        DashboardWidgetOverlayEncoder TelltaleOverlay {};
        TelltaleOverlay.Initialize();
        InstrumentPrimitiveBuffer TelltaleBuf {};
        TelltaleBuf.ConfigureSurface(1280u, 720u);
        VehicleInstrumentReading TRead = WRead;
        TRead.FuelFraction01     = 0.68f;
        TRead.CoolantTempCelsius = 92.0f;
        TRead.OilTempCelsius     = 98.0f;
        TRead.SpeedKph           = 0.0f;
        TRead.ElapsedSeconds     = 0.0;
        HmiInteractiveConfiguration TCfg = WCfg;
        TCfg.WidgetLayout = DashboardWidgetLayout::VehicleTelltaleGrid;
        TelltaleOverlay.EncodeSurface(TelltaleBuf, Typeface, TRead, TCfg);

        RasterizePrimitiveStreamReference(TelltaleBuf, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.015f, 0.018f, 0.025f, 1.0f }, RgbaOut);
        if (!WriteUncompressedRgbaPng(OutDir / "DashboardWidgetsTelltale43Render.png", TelltaleBuf.QueryWidthPx(), TelltaleBuf.QueryHeightPx(), RgbaOut))
        {
            return 1;
        }
    }

    // 4. Verify Standalone ReusableClusterWidgets Composition & Custom TrueType (.ttf) File Loading
    {
        InstrumentPrimitiveBuffer ModularSandbox {};
        ModularSandbox.ConfigureSurface(1280u, 480u);
        ModularSandbox.ResetEntries();

        ConcentricSportDialDescriptor StandaloneDial {};
        StandaloneDial.CenterX          = 320.0f;
        StandaloneDial.CenterY          = 240.0f;
        StandaloneDial.SmoothedRpm      = 6400.0f;
        StandaloneDial.SmoothedSpeedKph = 186.0f;
        StandaloneDial.ActiveGear       = 5;
        StandaloneDial.DriveProfile     = VehicleDriveProfile::Track;
        ReusableClusterWidgets::AppendConcentricSportDial(ModularSandbox, Typeface, StandaloneDial);

        LateralLoadTargetDescriptor StandaloneTarget {};
        StandaloneTarget.CenterX               = 960.0f;
        StandaloneTarget.CenterY               = 240.0f;
        StandaloneTarget.SmoothedLateralG      = 0.85f;
        StandaloneTarget.SmoothedLongitudinalG = -0.45f;
        StandaloneTarget.PeakCombinedG         = 1.12f;
        ReusableClusterWidgets::AppendLateralLoadTarget(ModularSandbox, Typeface, StandaloneTarget);
        if (ModularSandbox.QueryInstanceCount() < 40u)
        {
            std::cerr << "[FAIL] Standalone ReusableClusterWidgets composition produced insufficient primitives!\n";
            return 1;
        }

        ProceduralTypefaceSheet MichromaSheet {};
        if (!MichromaSheet.LoadTrueTypeFile("Workbench/Fonts/Michroma-Regular.ttf", false))
        {
            std::cerr << "[FAIL] ProceduralTypefaceSheet::LoadTrueTypeFile failed for Michroma-Regular.ttf!\n";
            return 1;
        }
        if (!MichromaSheet.QueryCustomTypefaceActive() ||
            MichromaSheet.QueryActiveSheetWidthPx() != 1024u ||
            MichromaSheet.QueryCharacterMetric('W').AdvanceRatio <= 0.85f ||
            !MichromaSheet.QueryCharacterMetric('^').Populated)
        {
            std::cerr << "[FAIL] Michroma-Regular.ttf SDF sheet metrics failed verification!\n";
            return 1;
        }

        ProceduralTypefaceSheet PoppinsSheet {};
        if (!PoppinsSheet.LoadTrueTypeFile("Workbench/Fonts/Poppins-Medium.ttf", false))
        {
            std::cerr << "[FAIL] ProceduralTypefaceSheet::LoadTrueTypeFile failed for Poppins-Medium.ttf!\n";
            return 1;
        }

        InstrumentClusterEncoder CustomFontCluster {};
        CustomFontCluster.Initialize();
        VehicleInstrumentReading CustomRead = Reading;
        CustomRead.EngineRpm  = 5400.0f;
        CustomRead.SpeedKph   = 148.0f;
        CustomRead.ActiveGear = 5;
        HmiInteractiveConfiguration CustomCfg = Config;
        CustomCfg.ClusterTheme = ClusterDesignTheme::SportChronoGForce;
        for (int Warm = 0; Warm < 16; ++Warm)
        {
            CustomFontCluster.EncodeSurface(ClusterBuffer, MichromaSheet, CustomRead, CustomCfg);
        }
        std::vector<uint8_t> CustomRgba {};
        RasterizePrimitiveStreamReference(ClusterBuffer, MichromaSheet, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.03f, 0.035f, 0.045f, 1.0f }, CustomRgba);
        if (CustomRgba.size() != static_cast<std::size_t>(ClusterBuffer.QueryWidthPx() * ClusterBuffer.QueryHeightPx() * 4u))
        {
            std::cerr << "[FAIL] Custom Michroma font rasterization failed!\n";
            return 1;
        }
        std::cout << "[PASS] Modular ReusableClusterWidgets & Custom TrueType (.ttf) SDF Font Loader verified ("
                  << MichromaSheet.InspectActiveTypefaceLabel() << " & "
                  << PoppinsSheet.InspectActiveTypefaceLabel() << ", 1024x1024 SDF).\n";

        // 5. Verify 5 Bespoke Pure-Black OS Startup Screens (0.00..2.35 s) -> Unobstructed Cluster Load-In & Calibration (2.35..4.00 s)
        const ClusterDesignTheme AllThemes[5] = {
            ClusterDesignTheme::SportChronoGForce,
            ClusterDesignTheme::ApexHockeyRibbon,
            ClusterDesignTheme::LuxuryFiligreeMedallion,
            ClusterDesignTheme::CobaltDualDialShowcase,
            ClusterDesignTheme::GrandTourerQuadWing,
        };
        uint32_t StartupCountsAtMidpoint[5] {};

        for (int ThemeIdx = 0; ThemeIdx < 5; ++ThemeIdx)
        {
            InstrumentClusterEncoder BootEncoder {};
            BootEncoder.Initialize();
            BootEncoder.BeginBootSequence();
            if (!BootEncoder.QueryBootSequenceActive() ||
                BootEncoder.QueryActiveBootPhase() != ClusterBootPhase::BlackScreenStartup)
            {
                std::cerr << "[FAIL] BeginBootSequence did not enter BlackScreenStartup!\n";
                return 1;
            }

            VehicleInstrumentReading BootRead = Reading;
            BootRead.EngineRpm          = 2850.0f;
            BootRead.SpeedKph           = 96.0f;
            BootRead.ActiveGear         = 4;
            BootRead.FuelFraction01     = 0.68f;
            BootRead.CoolantTempCelsius = 90.0f;
            BootRead.DeltaSeconds       = 0.05f;

            HmiInteractiveConfiguration BootConfiguration = Config;
            BootConfiguration.ClusterTheme = AllThemes[ThemeIdx];

            bool SawBlackStartup    = false;
            bool SawMaterialize     = false;
            bool SawGaugeCalibSweep = false;

            for (int Tick = 0; Tick < 86; ++Tick)
            {
                BootRead.ElapsedSeconds = static_cast<double>(Tick) * 0.05;
                BootEncoder.EncodeSurface(ClusterBuffer, Typeface, BootRead, BootConfiguration);

                const auto Entries = ClusterBuffer.InspectEntries();
                if (Entries.empty())
                {
                    std::cerr << "[FAIL] Empty primitive buffer during boot sequence!\n";
                    return 1;
                }
                for (const auto& Entry : Entries)
                {
                    const float* Floats = Entry.BoundsCenterHalf;
                    for (int F = 0; F < 24; ++F)
                    {
                        if (!std::isfinite(Floats[F]))
                        {
                            std::cerr << "[FAIL] Non-finite float in boot sequence primitive!\n";
                            return 1;
                        }
                    }
                }

                const ClusterBootPhase Phase = BootEncoder.QueryActiveBootPhase();
                if (Phase == ClusterBootPhase::BlackScreenStartup)
                {
                    SawBlackStartup = true;
                    // Verify pure #000000 black OLED canvas (no cluster rendered behind)
                    if (Entries[0].PrimaryRgba[0] != 0.0f ||
                        Entries[0].PrimaryRgba[1] != 0.0f ||
                        Entries[0].PrimaryRgba[2] != 0.0f ||
                        Entries[0].PrimaryRgba[3] < 0.999f)
                    {
                        std::cerr << "[FAIL] BlackScreenStartup first primitive is not pure #000000 black!\n";
                        return 1;
                    }
                }
                if (Phase == ClusterBootPhase::ClusterMaterialize)    SawMaterialize     = true;
                if (Phase == ClusterBootPhase::GaugeCalibrationSweep) SawGaugeCalibSweep = true;

                // Capture all 4 bespoke pure-black OS startup screens at T = 1.45 s (Tick == 29)
                if (Tick == 29)
                {
                    StartupCountsAtMidpoint[ThemeIdx] = ClusterBuffer.QueryInstanceCount();
                    RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.0f, 0.0f, 0.0f, 1.0f }, RgbaOut);
                    const std::filesystem::path PreviewPath = std::filesystem::path("/tmp") / ("startup_theme_" + std::to_string(ThemeIdx) + ".png");
                    if (!WriteUncompressedRgbaPng(PreviewPath, ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
                    {
                        return 1;
                    }
                    if (ThemeIdx == 0 && !WriteUncompressedRgbaPng(OutDir / "ClusterBootDiagnosticsRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
                    {
                        return 1;
                    }
                }

                // Capture unobstructed post-startup cluster load-in & full-scale gauge calibration at T = 3.10 s (Tick == 62)
                if (ThemeIdx == 3 && Tick == 62)
                {
                    RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.018f, 0.028f, 0.044f, 1.0f }, RgbaOut);
                    if (!WriteUncompressedRgbaPng(OutDir / "ClusterBootCalibrationSweepRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
                    {
                        return 1;
                    }
                }
            }

            if (!SawBlackStartup || !SawMaterialize || !SawGaugeCalibSweep || BootEncoder.QueryBootSequenceActive())
            {
                std::cerr << "[FAIL] Two-stage OS startup -> cluster load-in lifecycle failed for theme index " << ThemeIdx << "!\n";
                return 1;
            }
        }

        // Verify all 5 themes have distinct bespoke OS startup compositions (not a shared template)
        for (int A = 0; A < 5; ++A)
        {
            for (int B = A + 1; B < 5; ++B)
            {
                if (StartupCountsAtMidpoint[A] == StartupCountsAtMidpoint[B])
                {
                    std::cerr << "[FAIL] Themes " << A << " and " << B << " produced identical startup primitive counts!\n";
                    return 1;
                }
            }
        }
        std::cout << "[PASS] 5 Bespoke Pure-Black OS Startup Screens -> Unobstructed Cluster Load-In verified ("
                  << StartupCountsAtMidpoint[0] << ", " << StartupCountsAtMidpoint[1] << ", "
                  << StartupCountsAtMidpoint[2] << ", " << StartupCountsAtMidpoint[3] << ", "
                  << StartupCountsAtMidpoint[4] << " startup primitives).\n";
    }

    std::cout << "[PASS] Emitted 16 deterministic PNG renders in " << OutDir.string() << "\n";
    return 0;
}
