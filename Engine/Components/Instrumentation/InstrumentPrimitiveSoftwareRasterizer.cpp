/*============================================================================================================================================
                                          INSTRUMENTPRIMITIVESOFTWARERASTERIZER.CPP
============================================================================================================================================*/
// 🧩 Exact .slang-parity C++20 SDF/MSDF primitive software rasterizer & 3D ControlVehicle Studio / Arcade RGBA8 renderer

#include "Engine/Components/Instrumentation/InstrumentPrimitiveSoftwareRasterizer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

namespace Frontier::Components::Instrumentation
{

namespace
{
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

using Vec3f = StudioVec3f;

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

using StudioTriangle   = StudioFacetTriangle;
using DecodedFacetMesh = DecodedStudioFacetMesh;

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


} // namespace

namespace
{

std::filesystem::path ResolveVehicleFaceFilePath(
    const std::filesystem::path& RepositoryRoot,
    const char*                  FileName)
{
    std::vector<std::filesystem::path> Candidates {};
    if (!RepositoryRoot.empty())
    {
        Candidates.push_back(RepositoryRoot / "Content/Geometry/Vehicles" / FileName);
        Candidates.push_back(RepositoryRoot / "EngineContent/EnvironmentArchives/ControlVehicle" / FileName);
    }
    Candidates.push_back(std::filesystem::path("Content/Geometry/Vehicles") / FileName);
    Candidates.push_back(std::filesystem::path("EngineContent/EnvironmentArchives/ControlVehicle") / FileName);
    Candidates.push_back(std::filesystem::path("../Content/Geometry/Vehicles") / FileName);
    Candidates.push_back(std::filesystem::path("../../Content/Geometry/Vehicles") / FileName);
    Candidates.push_back(std::filesystem::path("../../../Content/Geometry/Vehicles") / FileName);

    for (const auto& Candidate : Candidates)
    {
        std::error_code Ec {};
        if (std::filesystem::exists(Candidate, Ec) && !Ec)
        {
            return Candidate;
        }
    }
    return std::filesystem::path("Content/Geometry/Vehicles") / FileName;
}

} // namespace

bool VehicleStudioAssets::LoadFromDisk(const std::filesystem::path& RepositoryRoot)
{
    Body.Triangles.clear();
    Rim.Triangles.clear();
    Tyre.Triangles.clear();
    SeatCushion.Triangles.clear();
    SeatBackrest.Triangles.clear();
    CabinTub.Triangles.clear();
    UnitBoxMetal.Triangles.clear();
    UnitBoxEmber.Triangles.clear();

    constexpr float BodyZOffset   = 0.41715f;
    constexpr float RimToHubScale = 0.34460f / 0.344818f;
    if (!LoadFacetBinaryMesh(ResolveVehicleFaceFilePath(RepositoryRoot, "ControlVehicleBody.face"), { 0.0f, 0.0f, BodyZOffset }, 1.0f, Body)) return false;
    if (!LoadFacetBinaryMesh(ResolveVehicleFaceFilePath(RepositoryRoot, "ControlVehicleRim.face"),  { 0.0f, 0.0f, 0.0f }, RimToHubScale, Rim)) return false;
    if (!LoadFacetBinaryMesh(ResolveVehicleFaceFilePath(RepositoryRoot, "ControlVehicleTyre.face"), { 0.0f, 0.0f, 0.0f }, 1.0f, Tyre)) return false;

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
    AppendRoundedBoxTriangles(UnitCube.Triangles,     0.0f, 0.0f, 0.0f, 0.50f, 0.50f, 0.50f, 0.0f, 25u);

    // Real 3D Helical Coil Spring Mesh (6.5 turns, unit height Z = -0.5..+0.5, radius R = 0.125 m, wire r = 0.024 m)
    CoilSpring.Triangles.clear();
    {
        constexpr int   Steps     = 64;
        constexpr int   RingSides = 6;
        constexpr float Turns     = 6.5f;
        constexpr float CoilR     = 0.125f;
        constexpr float WireR     = 0.024f;
        constexpr float TwoPi     = 6.2831853f;
        struct RingPt { Vec3f P; Vec3f N; };
        std::vector<std::array<RingPt, RingSides>> Rings(Steps + 1);
        for (int I = 0; I <= Steps; ++I)
        {
            const float U     = static_cast<float>(I) / static_cast<float>(Steps);
            const float Theta = U * Turns * TwoPi;
            const float Rx    = std::cos(Theta);
            const float Ry    = std::sin(Theta);
            const float Cx    = Rx * CoilR;
            const float Cy    = Ry * CoilR;
            const float Cz    = -0.5f + U;
            for (int S = 0; S < RingSides; ++S)
            {
                const float Phi = (static_cast<float>(S) / static_cast<float>(RingSides)) * TwoPi;
                const float Cp  = std::cos(Phi);
                const float Sp  = std::sin(Phi);
                const Vec3f Nrm { Rx * Cp, Ry * Cp, Sp };
                Rings[static_cast<std::size_t>(I)][static_cast<std::size_t>(S)] = {
                    { Cx + Nrm.X * WireR, Cy + Nrm.Y * WireR, Cz + Nrm.Z * WireR },
                    Nrm
                };
            }
        }
        for (int I = 0; I < Steps; ++I)
        {
            const auto& R0 = Rings[static_cast<std::size_t>(I)];
            const auto& R1 = Rings[static_cast<std::size_t>(I + 1)];
            for (int S = 0; S < RingSides; ++S)
            {
                const int Sn = (S + 1) % RingSides;
                CoilSpring.Triangles.push_back({ { R0[S].P, R1[S].P, R1[Sn].P }, { R0[S].N, R1[S].N, R1[Sn].N }, 24u });
                CoilSpring.Triangles.push_back({ { R0[S].P, R1[Sn].P, R0[Sn].P }, { R0[S].N, R1[Sn].N, R0[Sn].N }, 24u });
            }
        }
    }

    // Real 3D Unit Cylinder Mesh (radius 0.5, height Z = -0.5..+0.5) for Twin-Tube Dampers, Piston Rods, Perches & Driveshaft
    UnitCylinder.Triangles.clear();
    {
        constexpr int   Segs  = 12;
        constexpr float TwoPi = 6.2831853f;
        for (int S = 0; S < Segs; ++S)
        {
            const float A0 = (static_cast<float>(S) / static_cast<float>(Segs)) * TwoPi;
            const float A1 = (static_cast<float>(S + 1) / static_cast<float>(Segs)) * TwoPi;
            const float C0 = std::cos(A0), S0 = std::sin(A0);
            const float C1 = std::cos(A1), S1 = std::sin(A1);
            const Vec3f P00 { 0.5f * C0, 0.5f * S0, -0.5f };
            const Vec3f P01 { 0.5f * C1, 0.5f * S1, -0.5f };
            const Vec3f P10 { 0.5f * C0, 0.5f * S0,  0.5f };
            const Vec3f P11 { 0.5f * C1, 0.5f * S1,  0.5f };
            const Vec3f N0  { C0, S0, 0.0f };
            const Vec3f N1  { C1, S1, 0.0f };
            UnitCylinder.Triangles.push_back({ { P00, P01, P11 }, { N0, N1, N1 }, 25u });
            UnitCylinder.Triangles.push_back({ { P00, P11, P10 }, { N0, N1, N0 }, 25u });
        }
    }

    // Extract 3D architectural crease & silhouette wireframe edges from ControlVehicleBody for Ghost Holographic Wireframe mode
    BodyWireframeEdges.clear();
    {
        // Spatial quantized edge deduplication with dihedral crease filtering (~22 deg)
        struct QuantPt { int32_t X, Y, Z; };
        auto Quant = [](Vec3f P) -> uint64_t
        {
            const uint64_t Qx = static_cast<uint64_t>(static_cast<int32_t>(std::lround(P.X * 500.0f)) + 32768) & 0xFFFFFu;
            const uint64_t Qy = static_cast<uint64_t>(static_cast<int32_t>(std::lround(P.Y * 500.0f)) + 32768) & 0xFFFFFu;
            const uint64_t Qz = static_cast<uint64_t>(static_cast<int32_t>(std::lround(P.Z * 500.0f)) + 32768) & 0xFFFFFu;
            return (Qx << 40u) | (Qy << 20u) | Qz;
        };
        struct EdgeInfo { Vec3f A; Vec3f B; Vec3f N; bool Keep; uint32_t Count; };
        std::vector<std::pair<std::pair<uint64_t, uint64_t>, EdgeInfo>> EdgeList;
        EdgeList.reserve(Body.Triangles.size() * 3u);
        for (const auto& Tri : Body.Triangles)
        {
            const Vec3f Fn = Normalize3(Cross3(Sub3(Tri.P[1], Tri.P[0]), Sub3(Tri.P[2], Tri.P[0])));
            for (int E = 0; E < 3; ++E)
            {
                const Vec3f A = Tri.P[E];
                const Vec3f B = Tri.P[(E + 1) % 3];
                const uint64_t Ka = Quant(A);
                const uint64_t Kb = Quant(B);
                const auto Key = (Ka < Kb) ? std::make_pair(Ka, Kb) : std::make_pair(Kb, Ka);
                EdgeList.push_back({ Key, { A, B, Fn, false, 1u } });
            }
        }
        std::sort(EdgeList.begin(), EdgeList.end(), [](const auto& L, const auto& R) { return L.first < R.first; });
        for (std::size_t I = 0u; I < EdgeList.size(); )
        {
            std::size_t J = I + 1u;
            bool Keep = false;
            while (J < EdgeList.size() && EdgeList[J].first == EdgeList[I].first)
            {
                if (Dot3(EdgeList[I].second.N, EdgeList[J].second.N) < 0.91f) Keep = true;
                ++J;
            }
            if (Keep || (J - I) == 1u)
            {
                BodyWireframeEdges.push_back({ EdgeList[I].second.A, EdgeList[I].second.B });
            }
            I = J;
        }
    }
    return true;
}

void RenderControlVehicleStudioRgba8(
    const VehicleStudioAssets&         Assets,
    const VehicleInstrumentReading&    Reading,
    const HmiInteractiveConfiguration& Config,
    uint32_t                           OutW,
    uint32_t                           OutH,
    std::vector<uint8_t>&              OutRgba8,
    bool                               Supersample2x)
{
    const uint32_t SsFactor = Supersample2x ? 2u : 1u;
    const uint32_t SsW      = OutW * SsFactor;
    const uint32_t SsH      = OutH * SsFactor;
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

    int   FloorMode      = 2;
    bool  XrayCabin      = false;
    bool  GhostWireframe = false;
    float Yaw            = 0.58f + Config.VehicleStudioYawRad;
    float Pitch          = 0.22f + Config.VehicleStudioPitchRad;
    float Dist           = 8.65f;
    Vec3f Target         { 0.06f, 0.0f, 0.74f };
    float FovDeg         = 25.0f;
    float ViewAspect     = static_cast<float>(OutW) / static_cast<float>(OutH);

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
        ViewAspect = 1232.0f / 388.0f;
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
            FloorMode      = 3;
            GhostWireframe = true;
            Yaw            = 1.26f + Config.VehicleStudioYawRad;
            Pitch          = std::clamp(0.16f + Config.VehicleStudioPitchRad, 0.05f, 0.62f);
            Dist           = 7.85f;
            Target         = { 0.04f, 0.0f, 0.74f };
            FovDeg         = 21.5f;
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
        FloorMode      = 10;
        XrayCabin      = true;
        GhostWireframe = true;
        Yaw            = 3.14159265f + Config.VehicleStudioYawRad;
        Pitch          = std::clamp(1.28f + Config.VehicleStudioPitchRad, 0.25f, 1.48f);
        Dist           = 11.4f;
        Target         = { 0.0f, 0.0f, 0.55f };
        FovDeg         = 25.0f;
        ViewAspect     = 656.0f / 412.0f;
    }
    else if (Config.ActivePage == HmiPageCategory::VehicleDynamics)
    {
        FloorMode      = 9;
        GhostWireframe = true;
        Yaw            = 3.14159265f + Config.VehicleStudioYawRad;
        Pitch          = std::clamp(1.24f + Config.VehicleStudioPitchRad, 0.25f, 1.48f);
        Dist           = 15.6f;
        Target         = { 0.0f, 0.0f, 0.45f };
        FovDeg         = 28.0f;
        ViewAspect     = 560.0f / 492.0f;
    }
    else if (Config.ActivePage == HmiPageCategory::CameraTelemetry)
    {
        // ONE Unified Top-Down 3D Holographic Wireframe Vehicle + 100% 3D World-Floor Sensor & Steering Stage!
        FloorMode      = 4;
        GhostWireframe = true;
        Yaw            = 3.14159265f + Config.VehicleStudioYawRad;
        Pitch          = std::clamp(1.44f + Config.VehicleStudioPitchRad, 0.25f, 1.52f);
        Dist           = 25.5f;
        Target         = { 0.0f, 0.0f, 0.35f };
        FovDeg         = 28.0f;
        ViewAspect     = 900.0f / 536.0f;
    }
    else if (Config.ActivePage == HmiPageCategory::ArcadeRacerApp)
    {
        if (Config.ArcadeSelectedGame == ArcadeGameSelection::TougeDriftArena)        FloorMode = 7;
        else if (Config.ArcadeSelectedGame == ArcadeGameSelection::ParktronicSlalom)  FloorMode = 8;
        else if (Config.ArcadeSelectedGame == ArcadeGameSelection::LuminaSprints25D)  FloorMode = 11;
        else if (Config.ArcadeSelectedGame == ArcadeGameSelection::HyperWarpTube)     FloorMode = 12;
        else if (Config.ArcadeSelectedGame == ArcadeGameSelection::OrbitPrismBreaker) FloorMode = 13;
        else                                                                          FloorMode = 5;
        FovDeg     = (FloorMode == 5) ? 38.0f : ((FloorMode == 12) ? 54.0f : 34.0f);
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
    else if (FloorMode == 11)
    {
        // 2.5D ("3D in 2D") Side-Scrolling Perspective Camera for LUMINA SPRINTS!
        const float ScrollX = Config.ArcadeLuminaScrollX;
        const float CamZ    = 2.65f + std::clamp(Config.ArcadeLuminaPlayerZ * 0.32f, 0.0f, 2.2f);
        Eye    = { ScrollX + 3.2f, -15.6f, CamZ + 1.35f };
        Target = { ScrollX + 4.0f,   0.0f, CamZ };
    }
    else if (FloorMode == 12)
    {
        // First-Person Chase Perspective down the 3D Octagonal Warp Tunnel (+X forward)
        Eye    = { -5.2f, 0.0f, 0.0f };
        Target = { 26.0f, 0.0f, 0.0f };
    }
    else if (FloorMode == 13)
    {
        // Angled 3D Isometric Arena Camera for ORBIT PRISM BREAKER
        Eye    = { 0.0f, -16.8f, 13.8f };
        Target = { 0.0f,  -0.4f,  0.2f };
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
                else if (FloorMode == 11)
                {
                    // Lush Rayman-style Golden-Hour Sunset -> Deep Emerald-Teal Twilight Sky + Sun Disc + Valley Mist!
                    const float Horizon = std::pow(1.0f - SkyT, 1.75f);
                    BgR = 0.055f + 0.10f * (1.0f - SkyT) + 0.82f * Horizon;
                    BgG = 0.220f + 0.26f * (1.0f - SkyT) + 0.42f * Horizon;
                    BgB = 0.340f + 0.14f * (1.0f - SkyT) - 0.08f * Horizon;
                    // Glowing Golden Sun Disc at upper-right
                    const float SunD    = std::hypot((NdcX - 0.56f) * ViewAspect, NdcY - 0.44f);
                    const float SunCore = std::clamp(1.0f - (SunD - 0.12f) / 0.06f, 0.0f, 1.0f);
                    const float SunHalo = std::exp(-SunD * 2.4f) * 0.48f;
                    BgR = std::min(1.0f, BgR + 0.98f * (SunCore * 0.85f + SunHalo));
                    BgG = std::min(1.0f, BgG + 0.86f * (SunCore * 0.80f + SunHalo * 0.82f));
                    BgB = std::min(1.0f, BgB + 0.48f * (SunCore * 0.60f + SunHalo * 0.45f));
                    // Stylized layered parallax mist valley at bottom
                    const float MistWave = std::sin(NdcX * 4.5f + Config.ArcadeLuminaScrollX * 0.08f) * 0.06f - 0.58f;
                    if (NdcY < MistWave)
                    {
                        const float Mt = std::clamp((MistWave - NdcY) * 2.2f, 0.0f, 1.0f);
                        BgR = BgR * (1.0f - Mt) + 0.08f * Mt;
                        BgG = BgG * (1.0f - Mt) + 0.34f * Mt;
                        BgB = BgB * (1.0f - Mt) + 0.42f * Mt;
                    }
                }
                else if (FloorMode == 12)
                {
                    // Deep Cyber-Violet Warp Tunnel Abyss with blazing center portal glow
                    const float Rad  = std::hypot(NdcX * ViewAspect, NdcY);
                    const float Core = std::exp(-Rad * 2.8f);
                    BgR = 0.030f + 0.24f * Core;
                    BgG = 0.024f + 0.55f * Core;
                    BgB = 0.085f + 0.78f * Core;
                }
                else
                {
                    BgR = 0.024f + 0.032f * SkyT;
                    BgG = 0.034f + 0.048f * SkyT;
                    BgB = 0.052f + 0.074f * SkyT;
                }
                BgA = 1.0f;
            }

            // Intersect Z = 0 studio floor / highway asphalt (skipped on Lumina 2.5D sky-chasm & Warp Tube!)
            if (RayDir.Z < -1.0e-4f && Eye.Z > 0.0f && FloorMode != 11 && FloorMode != 12)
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
                    else if (FloorMode == 13 && std::fabs(Wx) < 7.2f && std::fabs(Wy) < 7.2f)
                    {
                        // Game 5: Orbit Prism Breaker 3D Isometric Neon Arena Floor
                        DepthSs[Idx] = HitT;
                        float Fr = 0.038f, Fg = 0.046f, Fb = 0.072f;
                        const float Gx = std::fabs(Wx - std::round(Wx));
                        const float Gy = std::fabs(Wy - std::round(Wy));
                        const float Grid = std::max(std::clamp(1.0f - Gx / 0.035f, 0.0f, 1.0f), std::clamp(1.0f - Gy / 0.035f, 0.0f, 1.0f)) * 0.22f;
                        Fr += 0.16f * Grid; Fg += 0.62f * Grid; Fb += 0.95f * Grid;
                        const float Border = std::max(
                            std::clamp(1.0f - std::fabs(std::fabs(Wx) - 6.6f) / 0.18f, 0.0f, 1.0f),
                            std::clamp(1.0f - std::fabs(Wy - 6.6f) / 0.18f, 0.0f, 1.0f));
                        Fr += 0.24f * Border; Fg += 0.88f * Border; Fb += 0.98f * Border;
                        // Subtle plasma orb floor reflection glow
                        const float OrbD = std::hypot(Wx - Config.ArcadePrismBallX, Wy - Config.ArcadePrismBallY);
                        const float OrbG = std::exp(-OrbD * 0.95f) * 0.45f;
                        Fr += 0.96f * OrbG; Fg += 0.42f * OrbG; Fb += 0.98f * OrbG;
                        BgR = std::min(1.0f, Fr); BgG = std::min(1.0f, Fg); BgB = std::min(1.0f, Fb); BgA = 1.0f;
                    }
                    else if (FloorMode != 5 && FloorMode != 13 && R < 16.0f)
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
                        if (FloorMode == 4)
                        {
                            // 100% 3D WORLD-FLOOR ULTRASONIC & LIDAR SENSOR RANGE STAGE (moves & tilts with vehicle/camera!)
                            const float RadCar = std::hypot(Wx, Wy);
                            const float Ang    = std::atan2(Wy, Wx);

                            // 4 concentric 3D ground ultrasonic range rings (25cm, 50cm, 75cm, 100cm bands)
                            for (int Ri = 0; Ri < 4; ++Ri)
                            {
                                const float TargetR  = 2.85f + static_cast<float>(Ri) * 1.00f;
                                const float RingMask = std::clamp(1.0f - std::fabs(RadCar - TargetR) / 0.052f, 0.0f, 1.0f);
                                const float W        = 0.28f + static_cast<float>(Ri) * 0.04f;
                                Fr += 0.32f * RingMask * W;
                                Fg += 0.76f * RingMask * W;
                                Fb += 0.90f * RingMask * W;
                            }

                            // 12 radial cardinal bearing ticks around outer 100cm ring (R = 5.85)
                            const float CardStep = 0.52359877f;
                            const float CardAng  = std::fabs(Ang - std::round(Ang / CardStep) * CardStep);
                            if (RadCar > 5.62f && RadCar < 6.02f && CardAng < 0.015f)
                            {
                                Fr += 0.26f; Fg += 0.30f; Fb += 0.35f;
                            }

                            // Forward emerald long-range LiDAR & ultrasonic clear-zone fan (+X is nose)
                            if (RadCar > 2.60f && RadCar < 5.75f && std::fabs(Ang) < 0.56f)
                            {
                                const float ConeEdge = std::clamp((0.56f - std::fabs(Ang)) / 0.18f, 0.0f, 1.0f);
                                const float FadeOut  = std::clamp((5.75f - RadCar) / 3.15f, 0.0f, 1.0f);
                                const float OuterRim = std::clamp(1.0f - std::fabs(RadCar - 5.70f) / 0.075f, 0.0f, 1.0f);
                                const float Em       = ConeEdge * (FadeOut * 0.34f + OuterRim * 0.68f);
                                Fr += 0.14f * Em; Fg += 0.88f * Em; Fb += 0.62f * Em;
                            }

                            // Front-left crimson ultrasonic obstacle detection wedge (+Y is left)
                            const float AngFL = std::fabs(Ang - 0.88f);
                            if (RadCar > 2.55f && RadCar < 4.95f && AngFL < 0.36f)
                            {
                                const float ObsEdge = std::clamp((0.36f - AngFL) / 0.12f, 0.0f, 1.0f);
                                const float ObsFill = std::clamp((4.95f - RadCar) / 2.40f, 0.0f, 1.0f) * 0.48f;
                                const float ObsRim  = std::clamp(1.0f - std::fabs(RadCar - 4.90f) / 0.085f, 0.0f, 1.0f) * 0.92f;
                                const float Cr      = ObsEdge * (ObsFill + ObsRim);
                                Fr += 0.96f * Cr; Fg += 0.16f * Cr; Fb += 0.26f * Cr;
                            }

                            // Rear amber parking proximity sector (-X is tail)
                            const float AngRear = std::fabs(std::fabs(Ang) - 3.14159265f);
                            if (RadCar > 2.55f && RadCar < 4.45f && AngRear < 0.50f)
                            {
                                const float RearEdge = std::clamp((0.50f - AngRear) / 0.16f, 0.0f, 1.0f);
                                const float RearFill = std::clamp((4.45f - RadCar) / 1.90f, 0.0f, 1.0f) * 0.32f;
                                const float RearRim  = std::clamp(1.0f - std::fabs(RadCar - 4.40f) / 0.08f, 0.0f, 1.0f) * 0.82f;
                                const float Am       = RearEdge * (RearFill + RearRim);
                                Fr += 0.98f * Am; Fg += 0.58f * Am; Fb += 0.14f * Am;
                            }

                            // 3D FLOOR GRADUATED STEERING ARC + ACTIVE CRIMSON STEERING SWEEP & POINTER RAY (ahead of nose)
                            const float SteerDeg = Reading.SteeringNormalized * 32.0f + 18.0f * std::cos(static_cast<float>(Reading.ElapsedSeconds) * 0.4f);
                            const float SAng     = std::clamp(-(SteerDeg / 35.0f) * 0.56f, -0.58f, 0.58f);
                            if (RadCar > 6.08f && RadCar < 6.68f && std::fabs(Ang) < 0.62f)
                            {
                                const float TickStep = 0.055f;
                                const float TickFrac = std::fabs(Ang - std::round(Ang / TickStep) * TickStep);
                                const bool  IsMajor  = (std::fabs(std::fmod(std::round(Ang / TickStep), 4.0f)) < 0.5f);
                                const float TInner   = IsMajor ? 6.18f : 6.34f;
                                if (RadCar > TInner && RadCar < 6.60f && TickFrac < 0.009f)
                                {
                                    const float Tw = IsMajor ? 0.62f : 0.32f;
                                    Fr += 0.68f * Tw; Fg += 0.74f * Tw; Fb += 0.82f * Tw;
                                }
                                const float LoS = std::min(0.0f, SAng);
                                const float HiS = std::max(0.0f, SAng);
                                if (Ang >= LoS && Ang <= HiS && RadCar > 6.22f && RadCar < 6.56f)
                                {
                                    Fr += 0.92f; Fg += 0.15f; Fb += 0.24f;
                                }
                                if (std::fabs(Ang) < 0.010f)
                                {
                                    Fr += 0.94f; Fg += 0.20f; Fb += 0.30f;
                                }
                            }
                            if (RadCar > 2.65f && RadCar < 6.68f && std::fabs(Ang - SAng) < (0.013f * 4.5f / std::max(RadCar, 2.5f)))
                            {
                                Fr += 0.94f; Fg += 0.18f; Fb += 0.28f;
                            }

                            // 3D FLOOR REAR HEADING COMPASS TICK ARC behind tail
                            if (RadCar > 6.14f && RadCar < 6.58f && AngRear < 0.52f)
                            {
                                const float CTick = std::fabs(AngRear - std::round(AngRear / 0.055f) * 0.055f);
                                if (CTick < 0.009f && RadCar > 6.24f && RadCar < 6.48f)
                                {
                                    Fr += 0.28f; Fg += 0.31f; Fb += 0.36f;
                                }
                                if (AngRear < 0.015f && RadCar > 6.16f && RadCar < 6.56f)
                                {
                                    Fr += 0.94f; Fg += 0.18f; Fb += 0.28f;
                                }
                            }
                        }
                        if (FloorMode == 9)
                        {
                            // 100% 3D WORLD-FLOOR CHASSIS TURNTABLE + CURVED TORQUE (LEFT) & TRACTION (RIGHT) ARCS
                            const float RadCar = std::hypot(Wx, Wy);
                            const float Ang    = std::atan2(Wy, Wx);

                            const float RInner = std::clamp(1.0f - std::fabs(RadCar - 3.18f) / 0.048f, 0.0f, 1.0f);
                            const float ROuter = std::clamp(1.0f - std::fabs(RadCar - 3.92f) / 0.048f, 0.0f, 1.0f);
                            Fr += 0.32f * (RInner * 0.36f + ROuter * 0.24f);
                            Fg += 0.72f * (RInner * 0.36f + ROuter * 0.24f);
                            Fb += 0.88f * (RInner * 0.36f + ROuter * 0.24f);

                            const float DStep = 0.1745329f;
                            const float DTick = std::fabs(Ang - std::round(Ang / DStep) * DStep);
                            if (RadCar > 3.82f && RadCar < 4.02f && DTick < 0.010f)
                            {
                                Fr += 0.18f; Fg += 0.22f; Fb += 0.26f;
                            }

                            const float TorqueFrac = std::clamp(Reading.EngineTorqueNm / 680.0f, 0.18f, 1.0f);
                            const float GripFrac   = std::clamp(0.84f - std::fabs(Reading.SteeringNormalized) * 0.25f, 0.25f, 1.0f);

                            // Left flank (+Y) 3D Floor TORQUE arc
                            if (RadCar > 3.38f && RadCar < 3.68f && Ang > 0.78f && Ang < 2.36f)
                            {
                                const float TProg = (2.36f - Ang) / 1.58f;
                                if (TProg <= TorqueFrac)
                                {
                                    Fr = 0.58f + (0.26f - 0.58f) * TProg;
                                    Fg = 0.66f + (0.88f - 0.66f) * TProg;
                                    Fb = 0.76f + (0.98f - 0.76f) * TProg;
                                }
                                else
                                {
                                    Fr = 0.14f; Fg = 0.16f; Fb = 0.20f;
                                }
                            }
                            // Right flank (-Y) 3D Floor TRACTION arc
                            if (RadCar > 3.38f && RadCar < 3.68f && Ang < -0.78f && Ang > -2.36f)
                            {
                                const float GProg = (Ang + 2.36f) / 1.58f;
                                if (GProg <= GripFrac)
                                {
                                    Fr = 0.88f + (0.96f - 0.88f) * GProg;
                                    Fg = 0.82f + (0.54f - 0.82f) * GProg;
                                    Fb = 0.72f + (0.14f - 0.72f) * GProg;
                                }
                                else
                                {
                                    Fr = 0.14f; Fg = 0.16f; Fb = 0.20f;
                                }
                            }
                            // 4 warm-amber cardinal floor markers
                            static constexpr float kCardX[4] = { 3.04f, -3.04f,  0.00f,  0.00f };
                            static constexpr float kCardY[4] = { 0.00f,  0.00f,  2.35f, -2.35f };
                            for (int Ci = 0; Ci < 4; ++Ci)
                            {
                                const float Cd = std::hypot(Wx - kCardX[Ci], Wy - kCardY[Ci]);
                                const float Cm = std::clamp(1.0f - (Cd - 0.06f) / 0.10f, 0.0f, 1.0f);
                                Fr += 0.98f * Cm * 0.90f; Fg += 0.56f * Cm * 0.90f; Fb += 0.14f * Cm * 0.90f;
                            }
                        }
                        if (FloorMode == 10)
                        {
                            // 100% 3D WORLD-FLOOR 4-ZONE CABIN THERMAL HEATMAP (locked to the 4 physical seats!)
                            const float AvgT = 0.5f * (Config.DriverTempCelsius + Config.PassengerTempCelsius);
                            const float Temps[4] = {
                                Config.DriverTempCelsius + static_cast<float>(Config.LeftSeatHeatLevel) * 1.4f,
                                Config.PassengerTempCelsius + static_cast<float>(Config.RightSeatHeatLevel) * 1.4f,
                                0.65f * Config.DriverTempCelsius + 0.35f * AvgT,
                                0.65f * Config.PassengerTempCelsius + 0.35f * AvgT,
                            };
                            static constexpr float kSeatX[4] = { 0.52f,  0.52f, -0.78f, -0.78f };
                            static constexpr float kSeatY[4] = { 0.62f, -0.62f,  0.62f, -0.62f };
                            float SumR = 0.0f, SumG = 0.0f, SumB = 0.0f, SumW = 0.0f;
                            for (int Zi = 0; Zi < 4; ++Zi)
                            {
                                const float T01 = std::clamp((Temps[Zi] - 16.0f) / 12.0f, 0.0f, 1.0f);
                                float Tr = 0.0f, Tg = 0.0f, Tb = 0.0f;
                                if (T01 < 0.5f)
                                {
                                    const float K = T01 * 2.0f;
                                    Tr = 0.08f + (0.14f - 0.08f) * K;
                                    Tg = 0.72f + (0.86f - 0.72f) * K;
                                    Tb = 0.98f + (0.60f - 0.98f) * K;
                                }
                                else
                                {
                                    const float K = (T01 - 0.5f) * 2.0f;
                                    Tr = 0.14f + (0.98f - 0.14f) * K;
                                    Tg = 0.86f + (0.34f - 0.86f) * K;
                                    Tb = 0.60f + (0.14f - 0.60f) * K;
                                }
                                const float D = std::hypot(Wx - kSeatX[Zi], Wy - kSeatY[Zi]);
                                const float W = std::exp(-D * D * 0.72f);
                                SumR += Tr * W; SumG += Tg * W; SumB += Tb * W; SumW += W;
                                const float Iso1 = std::clamp(1.0f - std::fabs(D - 0.72f) / 0.055f, 0.0f, 1.0f) * 0.35f;
                                const float Iso2 = std::clamp(1.0f - std::fabs(D - 1.28f) / 0.055f, 0.0f, 1.0f) * 0.22f;
                                Fr += Tr * (Iso1 + Iso2);
                                Fg += Tg * (Iso1 + Iso2);
                                Fb += Tb * (Iso1 + Iso2);
                            }
                            if (SumW > 0.001f)
                            {
                                const float Env = std::clamp(SumW * 0.58f, 0.0f, 0.85f) * 0.62f;
                                Fr += (SumR / SumW) * Env;
                                Fg += (SumG / SumW) * Env;
                                Fb += (SumB / SumW) * Env;
                            }
                            const float CabinBox = std::fabs(std::max(std::fabs(Wx + 0.10f) - 1.85f, std::fabs(Wy) - 1.38f));
                            const float BoxLine  = std::clamp(1.0f - CabinBox / 0.055f, 0.0f, 1.0f) * 0.30f;
                            Fr += 0.32f * BoxLine; Fg += 0.72f * BoxLine; Fb += 0.86f * BoxLine;
                        }
                        if (HeadPower > 0.05f && Wx > 2.7f && FloorMode != 4 && FloorMode != 9 && FloorMode != 10)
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
        bool  ApplyXrayCutaway,
        Vec3f ScaleVec         = { 1.0f, 1.0f, 1.0f },
        bool  GhostTransparent = false,
        float RollXInst        = 0.0f)
    {
        const float Cy = std::cos(YawInst), Sy = std::sin(YawInst);
        const float Cr = std::cos(RollSpin), Sr = std::sin(RollSpin);
        const float Cp = std::cos(PitchInst), Sp = std::sin(PitchInst);
        const float Cx = std::cos(RollXInst), SxR = std::sin(RollXInst);

        auto TransformPos = [&](Vec3f P) -> Vec3f
        {
            P.X *= ScaleVec.X;
            P.Y *= ScaleVec.Y * MirrorY;
            P.Z *= ScaleVec.Z;
            // Roll around X (for horizontal axles & wishbone arms)
            const float Y0 = P.Y * Cx - P.Z * SxR;
            const float Z0 = P.Y * SxR + P.Z * Cx;
            // Pitch around Y (for seat recline, driveshaft, or wheel spin)
            const float X1 = P.X * Cp + Z0 * Sp;
            const float Z1 = -P.X * Sp + Z0 * Cp;
            // Wheel spin around Y if RollSpin != 0
            const float X2 = X1 * Cr - Z1 * Sr;
            const float Z2 = X1 * Sr + Z1 * Cr;
            // Yaw around Z
            const float X3 = X2 * Cy - Y0 * Sy;
            const float Y3 = X2 * Sy + Y0 * Cy;
            return { X3 + Translate.X, Y3 + Translate.Y, Z2 + Translate.Z };
        };
        auto TransformNrm = [&](Vec3f N) -> Vec3f
        {
            N.Y *= MirrorY;
            const float Y0 = N.Y * Cx - N.Z * SxR;
            const float Z0 = N.Y * SxR + N.Z * Cx;
            const float X1 = N.X * Cp + Z0 * Sp;
            const float Z1 = -N.X * Sp + Z0 * Cp;
            const float X2 = X1 * Cr - Z1 * Sr;
            const float Z2 = X1 * Sr + Z1 * Cr;
            const float X3 = X2 * Cy - Y0 * Sy;
            const float Y3 = X2 * Sy + Y0 * Cy;
            return Normalize3({ X3, Y3, Z2 });
        };

        for (const StudioTriangle& SrcTri : Mesh.Triangles)
        {
            const uint32_t Fam = SrcTri.Family;
            if (ApplyXrayCutaway && !GhostTransparent && (Fam == 6u || Fam == 7u || Fam == 9u))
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

                    const float B0 = (W0 / CamZ[0]) * HitDist;
                    const float B1 = (W1 / CamZ[1]) * HitDist;
                    const float B2 = (W2 / CamZ[2]) * HitDist;

                    const Vec3f WorldP = Add3(Scale3(Wp[0], B0), Add3(Scale3(Wp[1], B1), Scale3(Wp[2], B2)));
                    Vec3f N = Normalize3(Add3(Scale3(Wn[0], B0), Add3(Scale3(Wn[1], B1), Scale3(Wn[2], B2))));
                    const Vec3f V = Normalize3(Sub3(Eye, WorldP));
                    if (Dot3(N, V) < 0.0f) N = Scale3(N, -1.0f);

                    if (GhostTransparent)
                    {
                        // Translucent Fresnel holographic ghost shell (lets 3D coilovers & AWD drivetrain shine right through!)
                        const float NdV = std::max(Dot3(N, V), 0.02f);
                        const float Fres = std::pow(1.0f - NdV, 2.6f);
                        const float Alpha = std::clamp(0.08f + Fres * 0.34f, 0.06f, 0.44f);
                        const float Gr = 0.14f + 0.18f * Fres;
                        const float Gg = 0.62f + 0.32f * Fres;
                        const float Gb = 0.78f + 0.22f * Fres;
                        const float InvA = 1.0f - Alpha;
                        ColorSs[PIdx * 4u + 0u] = std::min(1.0f, ColorSs[PIdx * 4u + 0u] * InvA + Gr * Alpha);
                        ColorSs[PIdx * 4u + 1u] = std::min(1.0f, ColorSs[PIdx * 4u + 1u] * InvA + Gg * Alpha);
                        ColorSs[PIdx * 4u + 2u] = std::min(1.0f, ColorSs[PIdx * 4u + 2u] * InvA + Gb * Alpha);
                        ColorSs[PIdx * 4u + 3u] = std::max(ColorSs[PIdx * 4u + 3u], Alpha);
                        continue;
                    }

                    DepthSs[PIdx] = HitDist;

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
                    else if (Fam == 24u) // Real 3D Helical Coilover Spring (motorsport amber/titanium!)
                    {
                        Albedo = UseBodyOverride ? BodyPaintOverride : Vec3f { 0.96f, 0.56f, 0.14f };
                        Rough  = 0.20f; Metal = 0.72f; Coat = 0.92f;
                        Emiss  = Scale3(Albedo, 0.34f);
                    }
                    else if (Fam == 25u) // Twin-Tube Damper, Wishbone A-Arms & Internal 3D AWD Drivetrain
                    {
                        Albedo = UseBodyOverride ? BodyPaintOverride : Vec3f { 0.62f, 0.68f, 0.76f };
                        Rough  = 0.22f; Metal = 0.78f; Coat = 0.65f;
                        Emiss  = UseBodyOverride ? Scale3(BodyPaintOverride, 0.22f) : Vec3f { 0.0f, 0.0f, 0.0f };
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

    auto RasterizeWireframeEdges = [&](Vec3f Translate, float YawInst, float PitchInst)
    {
        const float Cy = std::cos(YawInst), Sy = std::sin(YawInst);
        const float Cp = std::cos(PitchInst), Sp = std::sin(PitchInst);
        auto ProjectEdgePt = [&](Vec3f P, float& OutX, float& OutY, float& OutCz) -> bool
        {
            const float X1 = P.X * Cp + P.Z * Sp;
            const float Z1 = -P.X * Sp + P.Z * Cp;
            const float X2 = X1 * Cy - P.Y * Sy + Translate.X;
            const float Y2 = X1 * Sy + P.Y * Cy + Translate.Y;
            const float Z2 = Z1 + Translate.Z;
            const Vec3f Rel = Sub3({ X2, Y2, Z2 }, Eye);
            const float Cz = Dot3(Rel, CamFwd);
            if (Cz <= 0.22f) return false;
            OutCz = Cz;
            const float NdcX = Dot3(Rel, CamRight) / (Cz * TanHalfFovX);
            const float NdcY = Dot3(Rel, CamUp)    / (Cz * TanHalfFovY);
            OutX = (NdcX * 0.5f + 0.5f) * static_cast<float>(SsW);
            OutY = (NdcY * 0.5f + 0.5f) * static_cast<float>(SsH);
            return true;
        };

        for (const StudioWireEdge& E : Assets.BodyWireframeEdges)
        {
            float X0, Y0, Z0, X1, Y1, Z1;
            if (!ProjectEdgePt(E.A, X0, Y0, Z0) || !ProjectEdgePt(E.B, X1, Y1, Z1)) continue;
            const float Dx = X1 - X0, Dy = Y1 - Y0;
            const float Len = std::hypot(Dx, Dy);
            if (Len < 0.5f || Len > 2600.0f) continue;
            const int Steps = std::min(1600, static_cast<int>(std::ceil(Len * 1.15f)));
            for (int S = 0; S <= Steps; ++S)
            {
                const float T = static_cast<float>(S) / static_cast<float>(Steps);
                const int Px = static_cast<int>(std::lround(X0 + Dx * T));
                const int Py = static_cast<int>(std::lround(Y0 + Dy * T));
                if (Px < 0 || Py < 0 || Px >= static_cast<int>(SsW) || Py >= static_cast<int>(SsH)) continue;
                const float EdgeZ = Z0 + (Z1 - Z0) * T;
                const std::size_t PIdx = static_cast<std::size_t>(Py) * SsW + static_cast<std::size_t>(Px);
                const float Vis = (EdgeZ <= DepthSs[PIdx] + 0.28f) ? 0.62f : 0.18f;
                ColorSs[PIdx * 4u + 0u] = std::min(1.0f, ColorSs[PIdx * 4u + 0u] * (1.0f - Vis * 0.5f) + 0.24f * Vis);
                ColorSs[PIdx * 4u + 1u] = std::min(1.0f, ColorSs[PIdx * 4u + 1u] * (1.0f - Vis * 0.5f) + 0.88f * Vis);
                ColorSs[PIdx * 4u + 2u] = std::min(1.0f, ColorSs[PIdx * 4u + 2u] * (1.0f - Vis * 0.5f) + 0.98f * Vis);
                ColorSs[PIdx * 4u + 3u] = std::max(ColorSs[PIdx * 4u + 3u], Vis);
            }
        }
    };

    auto DrawCompleteVehicle = [&](Vec3f Pos, float CarYaw, float RideZ, float WheelSpin, Vec3f PaintCol, bool UseOverride, bool Cutaway, float BodyPitch = 0.0f, bool ShowStruts = false, bool GhostMode = false)
    {
        static constexpr struct { float X; float Y; float Z; float MirrorY; bool Front; } Hubs[4] = {
            {  1.7274f,  1.0475f, 0.50855f,  1.0f, true  },
            {  1.7274f, -1.0475f, 0.50855f, -1.0f, true  },
            { -1.6686f,  1.0475f, 0.50855f,  1.0f, false },
            { -1.6686f, -1.0475f, 0.50855f, -1.0f, false },
        };
        const float Cy = std::cos(CarYaw), Sy = std::sin(CarYaw);

        // 1. 4 Sculpted 3D Wheels planted on Z = 0
        for (const auto& H : Hubs)
        {
            const Vec3f HubWorld {
                Pos.X + (H.X * Cy - H.Y * Sy),
                Pos.Y + (H.X * Sy + H.Y * Cy),
                Pos.Z + H.Z
            };
            RasterizeMeshInstance(Assets.Tyre, HubWorld, CarYaw, WheelSpin, H.MirrorY, 0.0f, PaintCol, false, false);
            RasterizeMeshInstance(Assets.Rim,  HubWorld, CarYaw, WheelSpin, H.MirrorY, 0.0f, PaintCol, false, false);
        }

        // 2. Real 3D Helical Coilover Springs + Twin-Tube Dampers + Double-Wishbone A-Arms + Internal 3D AWD Drivetrain
        if (ShowStruts)
        {
            const float AxleFrontX = Hubs[0].X;
            const float AxleRearX  = Hubs[2].X;
            const float AxleZ      = Pos.Z + 0.44f + RideZ * 0.35f;
            const float DriveLen   = std::fabs(AxleFrontX - AxleRearX);
            const float DriveMidX  = 0.5f * (AxleFrontX + AxleRearX);
            const Vec3f DriveCol   = GhostMode ? Vec3f { 0.16f, 0.92f, 0.70f } : Vec3f { 0.56f, 0.62f, 0.70f };
            const Vec3f AxleCol    = GhostMode ? Vec3f { 0.14f, 0.84f, 0.78f } : Vec3f { 0.52f, 0.56f, 0.64f };

            // Central torque-tube driveshaft
            RasterizeMeshInstance(Assets.UnitCylinder, { Pos.X + DriveMidX * Cy, Pos.Y + DriveMidX * Sy, AxleZ + 0.04f },
                CarYaw, 0.0f, 1.0f, 1.5707963f, DriveCol, true, false, { 0.11f, 0.11f, DriveLen }, false, 0.0f);
            // Front & Rear half-shafts
            for (float AxX : { AxleFrontX, AxleRearX })
            {
                RasterizeMeshInstance(Assets.UnitCylinder, { Pos.X + AxX * Cy, Pos.Y + AxX * Sy, AxleZ },
                    CarYaw, 0.0f, 1.0f, 0.0f, AxleCol, true, false, { 0.09f, 0.09f, 1.88f }, false, 1.5707963f);
            }
            // Engine & Front Transaxle + Rear Differential
            RasterizeMeshInstance(Assets.UnitCube, { Pos.X + (AxleFrontX - 0.16f) * Cy, Pos.Y + (AxleFrontX - 0.16f) * Sy, AxleZ + 0.20f },
                CarYaw, 0.0f, 1.0f, 0.0f, GhostMode ? Vec3f { 0.14f, 0.76f, 0.58f } : Vec3f { 0.36f, 0.40f, 0.46f }, true, false, { 0.86f, 0.62f, 0.42f });
            RasterizeMeshInstance(Assets.UnitCube, { Pos.X + AxleRearX * Cy, Pos.Y + AxleRearX * Sy, AxleZ + 0.05f },
                CarYaw, 0.0f, 1.0f, 0.0f, DriveCol, true, false, { 0.42f, 0.40f, 0.28f });

            for (const auto& H : Hubs)
            {
                const float SignY  = H.MirrorY;
                const float HubZ   = H.Z;
                const float TopZ   = std::max(HubZ + 0.24f, 1.04f + RideZ + (H.Front ? -BodyPitch : BodyPitch) * 1.7f);
                const float SpanZ  = std::max(0.22f, TopZ - HubZ);
                const float StrutY = H.Y - SignY * 0.22f;
                const float Comp01 = std::clamp((0.76f - SpanZ) / 0.44f, 0.0f, 1.0f);
                const Vec3f CoilCol { 0.96f, 0.60f - 0.26f * Comp01, 0.14f };

                auto WorldPt = [&](float Lx, float Ly, float Lz) -> Vec3f
                {
                    return { Pos.X + (Lx * Cy - Ly * Sy), Pos.Y + (Lx * Sy + Ly * Cy), Pos.Z + Lz };
                };

                // Lower twin-tube damper & telescoping chrome piston rod
                RasterizeMeshInstance(Assets.UnitCylinder, WorldPt(H.X, StrutY, HubZ + SpanZ * 0.26f),
                    CarYaw, 0.0f, 1.0f, 0.0f, { 0.28f, 0.31f, 0.36f }, true, false, { 0.11f, 0.11f, SpanZ * 0.52f });
                RasterizeMeshInstance(Assets.UnitCylinder, WorldPt(H.X, StrutY, HubZ + SpanZ * 0.68f),
                    CarYaw, 0.0f, 1.0f, 0.0f, { 0.88f, 0.91f, 0.96f }, true, false, { 0.055f, 0.055f, SpanZ * 0.62f });

                // Upper & lower CNC spring perches
                const float CoilBotZ = HubZ + SpanZ * 0.18f;
                const float CoilTopZ = TopZ - SpanZ * 0.08f;
                const float CoilMidZ = 0.5f * (CoilBotZ + CoilTopZ);
                const float CoilLen  = std::max(0.14f, CoilTopZ - CoilBotZ);
                for (float Pz : { CoilBotZ, CoilTopZ })
                {
                    RasterizeMeshInstance(Assets.UnitCylinder, WorldPt(H.X, StrutY, Pz),
                        CarYaw, 0.0f, 1.0f, 0.0f, { 0.72f, 0.76f, 0.82f }, true, false, { 0.28f, 0.28f, 0.045f });
                }

                // REAL 3D HELICAL COIL SPRING (compresses & extends live with RideZ!)
                RasterizeMeshInstance(Assets.CoilSpring, WorldPt(H.X, StrutY, CoilMidZ),
                    CarYaw, 0.0f, 1.0f, 0.0f, CoilCol, true, false, { 1.0f, 1.0f, CoilLen });

                // Articulated Double-Wishbone Lower & Upper Control Arms
                const float InnerY   = StrutY - SignY * 0.42f;
                const float MidArmY  = 0.5f * (StrutY + InnerY);
                const float ArmSpanY = std::fabs(StrutY - InnerY);
                const float ArmDropZ = RideZ * 0.55f;
                const float ArmTiltX = std::atan2(ArmDropZ, ArmSpanY) * SignY;
                for (float ZOff : { -0.08f, 0.22f })
                {
                    RasterizeMeshInstance(Assets.UnitCube, WorldPt(H.X, MidArmY, HubZ + ZOff + ArmDropZ * 0.5f),
                        CarYaw, 0.0f, 1.0f, 0.0f, { 0.62f, 0.66f, 0.74f }, true, false, { 0.18f, ArmSpanY, 0.042f }, false, ArmTiltX);
                }
            }
        }

        // 3. Optional Articulating 3D Cabin Interior Seats
        if (Cutaway)
        {
            RasterizeMeshInstance(Assets.CabinTub, { Pos.X, Pos.Y, Pos.Z + RideZ }, CarYaw, 0.0f, 1.0f, 0.0f, PaintCol, false, false);
            const float SlideM     = (Config.SeatSlideNormalized - 0.5f) * 0.22f;
            const float ReclineRad = -(Config.SeatReclineDegrees * 3.14159265f / 180.0f);
            const float FrontX     = 0.08f - SlideM;
            for (float SideY : { 0.43f, -0.43f })
            {
                RasterizeMeshInstance(Assets.SeatCushion,  { Pos.X + FrontX,         Pos.Y + SideY, Pos.Z + RideZ + 0.50f }, CarYaw, 0.0f, 1.0f, 0.0f,       PaintCol, false, false);
                RasterizeMeshInstance(Assets.SeatBackrest, { Pos.X + FrontX - 0.21f, Pos.Y + SideY, Pos.Z + RideZ + 0.55f }, CarYaw, 0.0f, 1.0f, ReclineRad, PaintCol, false, false);
            }
            const float RearRec = -0.30f;
            for (float SideY : { 0.42f, -0.42f })
            {
                RasterizeMeshInstance(Assets.SeatCushion,  { Pos.X - 0.84f, Pos.Y + SideY, Pos.Z + RideZ + 0.53f }, CarYaw, 0.0f, 1.0f, 0.0f,    PaintCol, false, false);
                RasterizeMeshInstance(Assets.SeatBackrest, { Pos.X - 1.05f, Pos.Y + SideY, Pos.Z + RideZ + 0.58f }, CarYaw, 0.0f, 1.0f, RearRec, PaintCol, false, false);
            }
        }

        // 4. 3D ControlVehicle Chassis Body (either solid studio clearcoat OR translucent Ghost Holographic Wireframe!)
        if (GhostMode)
        {
            RasterizeMeshInstance(Assets.Body, { Pos.X, Pos.Y, Pos.Z + RideZ }, CarYaw, 0.0f, 1.0f, BodyPitch, PaintCol, UseOverride, true, { 1.0f, 1.0f, 1.0f }, true);
            RasterizeWireframeEdges({ Pos.X, Pos.Y, Pos.Z + RideZ }, CarYaw, BodyPitch);
        }
        else
        {
            RasterizeMeshInstance(Assets.Body, { Pos.X, Pos.Y, Pos.Z + RideZ }, CarYaw, 0.0f, 1.0f, BodyPitch, PaintCol, UseOverride, Cutaway);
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
    else if (FloorMode == 11)
    {
        //================================================================================================================
        // GAME 3: LUMINA SPRINTS 2.5D ("3D IN 2D") — RAYMAN-INSPIRED PLATFORMER STARRING PIPA IN SUNGLASS CANOPY!
        //================================================================================================================
        const float ScrollX = Config.ArcadeLuminaScrollX;
        const float Period  = 48.0f;
        const int   BaseCyc = static_cast<int>(std::floor(ScrollX / Period));
        const float Phase   = Config.ArcadeLuminaAnimPhase;

        // 1. Background 3D Parallax Carved Limestone & Crystal Aqueduct Arches + Floating Sky Islands (Y = +8..+15)
        for (int Ai = -1; Ai <= 6; ++Ai)
        {
            const float ArchX = std::floor(ScrollX / 12.0f) * 12.0f + static_cast<float>(Ai) * 12.0f;
            // Twin aqueduct columns + crown lintel + luminous turquoise waterfall ribbon
            RasterizeMeshInstance(Assets.UnitCube, { ArchX - 3.6f, 10.5f, 1.5f }, 0.0f, 0.0f, 1.0f, 0.0f, { 0.42f, 0.48f, 0.56f }, true, false, { 1.4f, 1.4f, 8.8f });
            RasterizeMeshInstance(Assets.UnitCube, { ArchX + 3.6f, 10.5f, 1.5f }, 0.0f, 0.0f, 1.0f, 0.0f, { 0.42f, 0.48f, 0.56f }, true, false, { 1.4f, 1.4f, 8.8f });
            RasterizeMeshInstance(Assets.UnitCube, { ArchX,        10.5f, 6.1f }, 0.0f, 0.0f, 1.0f, 0.0f, { 0.64f, 0.62f, 0.54f }, true, false, { 9.2f, 1.8f, 1.1f });
            RasterizeMeshInstance(Assets.UnitCube, { ArchX,        10.6f, 1.8f }, 0.0f, 0.0f, 1.0f, 0.0f, { 0.16f, 0.86f, 0.88f }, true, false, { 2.2f, 0.35f, 8.2f });
            // Floating distant mossy sky-island
            const float IslZ = 6.8f + std::sin(static_cast<float>(Ai) * 1.9f) * 1.4f;
            RasterizeMeshInstance(Assets.UnitCube, { ArchX + 6.0f, 14.5f, IslZ },        0.0f, 0.0f, 1.0f, 0.0f, { 0.36f, 0.42f, 0.50f }, true, false, { 4.2f, 2.2f, 1.2f });
            RasterizeMeshInstance(Assets.UnitCube, { ArchX + 6.0f, 14.5f, IslZ + 0.68f },0.0f, 0.0f, 1.0f, 0.0f, { 0.18f, 0.78f, 0.54f }, true, false, { 4.5f, 2.4f, 0.38f });
        }

        // 2. Interactive 3D-in-2D Playable Layer (Y = 0) across current & adjacent 48m course cycles
        struct LumPlatform { float X0, X1, Z; };
        static constexpr std::array<LumPlatform, 5u> kPlats {{
            {  0.0f, 10.6f, 1.4f },
            { 12.2f, 20.2f, 2.4f },
            { 21.8f, 28.8f, 3.6f },
            { 30.4f, 39.2f, 2.0f },
            { 40.8f, 47.4f, 1.5f },
        }};
        static constexpr std::array<std::pair<float, float>, 2u>  kMushrooms {{ { 18.6f, 2.4f }, { 37.8f, 2.0f } }};
        static constexpr std::array<std::pair<float, float>, 12u> kChimes {{
            {  4.0f, 2.6f }, {  6.0f, 3.1f }, {  8.0f, 2.6f },
            { 11.4f, 4.2f }, { 14.8f, 3.6f }, { 16.8f, 4.0f },
            { 20.8f, 5.4f }, { 25.0f, 4.9f }, { 29.6f, 4.5f },
            { 33.8f, 3.2f }, { 39.8f, 4.8f }, { 44.2f, 2.8f },
        }};
        static constexpr std::array<std::pair<float, float>, 3u>  kBeetles {{ { 7.6f, 1.4f }, { 15.8f, 2.4f }, { 34.6f, 2.0f } }};

        for (int Cyc = BaseCyc - 1; Cyc <= BaseCyc + 1; ++Cyc)
        {
            const float OffX = static_cast<float>(Cyc) * Period;
            // Beveled 3D Mossy-Jade & Sandstone Floating Platforms
            for (const auto& P : kPlats)
            {
                const float MidX = OffX + 0.5f * (P.X0 + P.X1);
                const float LenX = (P.X1 - P.X0);
                if (MidX + LenX * 0.5f < ScrollX - 10.0f || MidX - LenX * 0.5f > ScrollX + 20.0f) continue;
                // Thick sculpted sandstone rock underside + emerald moss cap + hanging crystal pillar
                RasterizeMeshInstance(Assets.UnitCube, { MidX, 0.0f, P.Z - 0.68f }, 0.0f, 0.0f, 1.0f, 0.0f, { 0.62f, 0.50f, 0.36f }, true, false, { LenX, 2.6f, 1.05f });
                RasterizeMeshInstance(Assets.UnitCube, { MidX, 0.0f, P.Z - 0.14f }, 0.0f, 0.0f, 1.0f, 0.0f, { 0.14f, 0.82f, 0.46f }, true, false, { LenX + 0.24f, 2.85f, 0.32f });
                RasterizeMeshInstance(Assets.UnitCube, { MidX, 0.0f, P.Z - 1.95f }, 0.0f, 0.0f, 1.0f, 0.0f, { 0.38f, 0.34f, 0.32f }, true, false, { LenX * 0.46f, 1.5f, 1.75f });
            }

            // Bouncy 3D Crimson-Spotted Mushroom-Drums
            for (const auto& M : kMushrooms)
            {
                const float Mx = OffX + M.first;
                if (Mx < ScrollX - 8.0f || Mx > ScrollX + 20.0f) continue;
                RasterizeMeshInstance(Assets.UnitCylinder, { Mx, 0.0f, M.second + 0.28f }, 0.0f, 0.0f, 1.0f, 0.0f, { 0.94f, 0.88f, 0.74f }, true, false, { 0.45f, 0.45f, 0.56f });
                RasterizeMeshInstance(Assets.UnitCylinder, { Mx, 0.0f, M.second + 0.64f }, 0.0f, 0.0f, 1.0f, 0.0f, { 0.96f, 0.22f, 0.28f }, true, false, { 1.38f, 1.38f, 0.30f });
                RasterizeMeshInstance(Assets.UnitCube,     { Mx, -0.35f, M.second + 0.82f }, 0.4f, 0.0f, 1.0f, 0.0f, { 1.0f, 0.96f, 0.84f }, true, false, { 0.30f, 0.25f, 0.10f });
            }

            // Spinning 3D Golden Sun-Chimes (Rayman-style Lums!)
            for (uint16_t Ci = 0u; Ci < 12u; ++Ci)
            {
                if (Cyc == BaseCyc && (Config.ArcadeLuminaChimeMask & static_cast<uint16_t>(1u << Ci)) != 0u) continue;
                const float Cx = OffX + kChimes[Ci].first;
                if (Cx < ScrollX - 8.0f || Cx > ScrollX + 20.0f) continue;
                const float BobZ = kChimes[Ci].second + std::sin(Phase * 1.4f + static_cast<float>(Ci) * 0.8f) * 0.24f;
                const float Spin = Phase * 1.2f + static_cast<float>(Ci) * 0.7f;
                RasterizeMeshInstance(Assets.UnitCube, { Cx, 0.0f, BobZ }, Spin, 0.0f, 1.0f, 0.785f, { 1.0f, 0.86f, 0.20f }, true, false, { 0.56f, 0.56f, 0.56f });
                RasterizeMeshInstance(Assets.UnitCube, { Cx, 0.0f, BobZ }, -Spin * 1.5f, 0.0f, 1.0f, 0.0f, { 0.36f, 0.98f, 0.82f }, true, false, { 0.30f, 0.30f, 0.82f });
            }

            // Patrolling 3D Obsidian Bramble-Beetles
            for (uint8_t Bi = 0u; Bi < 3u; ++Bi)
            {
                if (Cyc == BaseCyc && (Config.ArcadeLuminaBeetleMask & static_cast<uint8_t>(1u << Bi)) != 0u) continue;
                const float Bx = OffX + kBeetles[Bi].first + std::sin(Phase * 0.45f + Bi * 2.1f) * 1.4f;
                if (Bx < ScrollX - 8.0f || Bx > ScrollX + 20.0f) continue;
                const float Bz = kBeetles[Bi].second + 0.44f;
                RasterizeMeshInstance(Assets.UnitCube, { Bx, 0.0f, Bz },         0.0f, 0.0f, 1.0f, 0.0f, { 0.24f, 0.10f, 0.34f }, true, false, { 1.10f, 0.86f, 0.72f });
                RasterizeMeshInstance(Assets.UnitCube, { Bx, 0.0f, Bz + 0.42f }, 0.3f, 0.0f, 1.0f, 0.0f, { 0.98f, 0.58f, 0.14f }, true, false, { 0.52f, 0.32f, 0.28f });
                RasterizeMeshInstance(Assets.UnitCube, { Bx - 0.52f, -0.24f, Bz + 0.08f }, 0.0f, 0.0f, 1.0f, 0.0f, { 1.0f, 0.20f, 0.28f }, true, false, { 0.18f, 0.18f, 0.18f });
            }
        }

        // 3. ORIGINAL CHARACTER: "PIPA" THE FLOATING CERAMIC-JADE & GOLD LANTERN-SPRITE (Limbless Rayman-style 3D-in-2D charm!)
        const float Px    = ScrollX;
        const float Pz    = Config.ArcadeLuminaPlayerZ;
        const float RunS  = std::sin(Phase * 2.4f);
        const float RunC  = std::cos(Phase * 2.4f);
        const float Bob   = Config.ArcadeLuminaGrounded ? std::fabs(RunS) * 0.14f : 0.0f;
        const float Tilt  = (Config.ArcadeLuminaDashSec > 0.0f) ? 0.45f : (Config.ArcadeLuminaGliding ? -0.18f : 0.14f);

        // Floating Teardrop Ceramic-Jade Torso + Glowing Golden Star-Core
        RasterizeMeshInstance(Assets.UnitCylinder, { Px, 0.0f, Pz + 0.72f + Bob }, 0.0f, 0.0f, 1.0f, Tilt, { 0.12f, 0.80f, 0.70f }, true, false, { 0.68f, 0.62f, 0.82f });
        RasterizeMeshInstance(Assets.UnitCube,     { Px + 0.22f, -0.26f, Pz + 0.74f + Bob }, 0.785f, 0.0f, 1.0f, 0.785f, { 1.0f, 0.88f, 0.24f }, true, false, { 0.32f, 0.16f, 0.32f });

        // Floating Porcelain Lantern Head + Expressive Glowing Eyes + Spun-Gold Halo Crown
        const float HeadZ = Pz + 1.56f + Bob * 1.15f;
        RasterizeMeshInstance(Assets.UnitCylinder, { Px + 0.08f, 0.0f, HeadZ }, 0.0f, 0.0f, 1.0f, Tilt * 0.5f, { 0.98f, 0.95f, 0.88f }, true, false, { 0.68f, 0.66f, 0.60f });
        RasterizeMeshInstance(Assets.UnitCube,     { Px + 0.36f, -0.18f, HeadZ + 0.06f }, 0.0f, 0.0f, 1.0f, 0.0f, { 0.06f, 0.16f, 0.24f }, true, false, { 0.14f, 0.16f, 0.22f });
        RasterizeMeshInstance(Assets.UnitCube,     { Px + 0.41f, -0.18f, HeadZ + 0.10f }, 0.0f, 0.0f, 1.0f, 0.0f, { 0.34f, 0.98f, 0.90f }, true, false, { 0.08f, 0.10f, 0.10f });
        RasterizeMeshInstance(Assets.UnitCylinder, { Px + 0.05f, 0.0f, HeadZ + 0.42f }, 0.0f, 0.0f, 1.0f, 0.0f, { 1.0f, 0.82f, 0.22f }, true, false, { 0.72f, 0.72f, 0.10f });

        // Twin Floating Emerald Leaf-Fin Ear-Rotors (spin like a helicopter during Leaf-Rotor Glide!)
        const float RotorYaw = Config.ArcadeLuminaGliding ? (Phase * 8.0f) : 0.25f;
        for (int Side = -1; Side <= 1; Side += 2)
        {
            const float Lx = Px + std::cos(RotorYaw) * (Side * 0.62f);
            const float Ly = std::sin(RotorYaw) * (Side * 0.62f);
            RasterizeMeshInstance(Assets.UnitCube, { Lx, Ly, HeadZ + 0.54f }, RotorYaw, 0.0f, 1.0f, Config.ArcadeLuminaGliding ? 0.05f : (Side * 0.35f),
                { 0.16f, 0.92f, 0.58f }, true, false, { 0.92f, 0.34f, 0.10f });
        }

        // Animated 3-Segment Flowing Coral-Gold Ribbon Scarf trailing behind Pipa
        for (int Si = 1; Si <= 3; ++Si)
        {
            const float Sx = Px - 0.34f - static_cast<float>(Si) * 0.36f;
            const float Sz = Pz + 1.08f + Bob + std::sin(Phase * 3.2f - static_cast<float>(Si) * 0.9f) * 0.16f;
            RasterizeMeshInstance(Assets.UnitCube, { Sx, 0.08f, Sz }, 0.0f, 0.0f, 1.0f, 0.15f * std::cos(Phase * 3.0f),
                { 0.98f, 0.38f + Si * 0.08f, 0.24f }, true, false, { 0.38f, 0.16f, 0.20f });
        }

        // Floating Detached Golden-Cuff Hands (punching forward with a Golden Energy Orb during Dash-Smack!)
        const float HandReach = (Config.ArcadeLuminaDashSec > 0.0f) ? 1.15f : (0.38f + RunC * 0.32f);
        RasterizeMeshInstance(Assets.UnitCube, { Px + HandReach, -0.52f, Pz + 0.78f + Bob }, 0.3f, 0.0f, 1.0f, 0.0f, { 1.0f, 0.84f, 0.24f }, true, false, { 0.34f, 0.30f, 0.30f });
        RasterizeMeshInstance(Assets.UnitCube, { Px - HandReach * 0.6f, 0.52f, Pz + 0.72f + Bob }, -0.3f, 0.0f, 1.0f, 0.0f, { 1.0f, 0.84f, 0.24f }, true, false, { 0.32f, 0.28f, 0.28f });
        if (Config.ArcadeLuminaDashSec > 0.0f)
        {
            RasterizeMeshInstance(Assets.UnitCube, { Px + 1.38f, -0.15f, Pz + 0.84f },  Phase * 5.0f, 0.0f, 1.0f, 0.785f, { 1.0f, 0.88f, 0.24f }, true, false, { 0.58f, 0.58f, 0.58f });
            RasterizeMeshInstance(Assets.UnitCube, { Px + 1.38f, -0.15f, Pz + 0.84f }, -Phase * 6.5f, 0.0f, 1.0f, 0.0f,   { 0.32f, 0.98f, 0.88f }, true, false, { 0.38f, 0.38f, 0.76f });
        }

        // Floating Detached Winged Lantern Boots cycling joyfully underneath
        RasterizeMeshInstance(Assets.UnitCube, { Px + RunS * 0.44f, -0.26f, Pz + 0.18f + std::max(0.0f, RunC) * 0.24f }, 0.0f, 0.0f, 1.0f, RunS * 0.35f, { 0.98f, 0.46f, 0.20f }, true, false, { 0.46f, 0.28f, 0.24f });
        RasterizeMeshInstance(Assets.UnitCube, { Px - RunS * 0.44f,  0.26f, Pz + 0.18f + std::max(0.0f, -RunC) * 0.24f }, 0.0f, 0.0f, 1.0f, -RunS * 0.35f, { 0.98f, 0.46f, 0.20f }, true, false, { 0.46f, 0.28f, 0.24f });
    }
    else if (FloorMode == 12)
    {
        //================================================================================================================
        // GAME 4: HYPER WARP TUBE — 3D OCTAGONAL NEON WARP-TUNNEL RUNNER (+X forward)
        //================================================================================================================
        const float TubeR = 4.6f;
        const float DepthOff = std::fmod(Config.ArcadeWarpDepth, 4.0f);
        // 8 Longitudinal Cyan/Magenta Neon Guide Rails
        for (int Si = 0; Si < 8; ++Si)
        {
            const float A = static_cast<float>(Si) * 0.78539816f;
            const Vec3f RailCol = (Si % 2 == 0) ? Vec3f{ 0.16f, 0.86f, 0.98f } : Vec3f{ 0.88f, 0.24f, 0.92f };
            RasterizeMeshInstance(Assets.UnitCube, { 24.0f, std::cos(A) * TubeR, std::sin(A) * TubeR },
                0.0f, 0.0f, 1.0f, 0.0f, RailCol, true, false, { 56.0f, 0.16f, 0.16f });
        }
        // Scrolling Octagon Depth Rings
        for (int Di = 0; Di < 10; ++Di)
        {
            const float Rx = 4.0f + static_cast<float>(Di) * 4.0f - DepthOff;
            for (int Si = 0; Si < 8; ++Si)
            {
                const float A = (static_cast<float>(Si) + 0.5f) * 0.78539816f;
                RasterizeMeshInstance(Assets.UnitCube, { Rx, std::cos(A) * TubeR, std::sin(A) * TubeR },
                    0.0f, 0.0f, 1.0f, 0.0f, { 0.20f, 0.58f, 0.88f }, true, false, { 0.14f, 0.22f, 3.6f }, false, A);
            }
        }
        // 4 Approaching 3D Crimson Laser Barrier Rings (leaving 2-sector emerald safe gap!)
        for (size_t Ri = 0u; Ri < 4u; ++Ri)
        {
            const float Rz = Config.ArcadeWarpRingZ[Ri];
            if (Rz < 0.0f || Rz > 48.0f) continue;
            const uint8_t Gap  = Config.ArcadeWarpGapSector[Ri] % 8u;
            const uint8_t Gap2 = static_cast<uint8_t>((Gap + 1u) % 8u);
            for (uint8_t Si = 0u; Si < 8u; ++Si)
            {
                const bool IsGap = (Si == Gap || Si == Gap2);
                const float A = (static_cast<float>(Si) + 0.5f) * 0.78539816f;
                const float Rmid = IsGap ? (TubeR - 0.15f) : (TubeR - 1.15f);
                const Vec3f BCol = IsGap ? Vec3f{ 0.14f, 0.94f, 0.62f } : Vec3f{ 0.98f, 0.18f, 0.30f };
                RasterizeMeshInstance(Assets.UnitCube, { Rz, std::cos(A) * Rmid, std::sin(A) * Rmid },
                    0.0f, 0.0f, 1.0f, 0.0f, BCol, true, false,
                    IsGap ? Vec3f{ 0.24f, 0.22f, 3.2f } : Vec3f{ 0.42f, 1.95f, 3.3f }, false, A);
            }
        }
        // 3D Star-Interceptor Delta Craft hugging tunnel rim
        const float Pa = Config.ArcadeWarpAngleRad;
        const float Pr = TubeR - 1.05f;
        const Vec3f ShipCol = (Config.ArcadeWarpPhaseSec > 0.0f) ? Vec3f{ 1.0f, 0.88f, 0.28f } : Vec3f{ 0.22f, 0.94f, 0.98f };
        RasterizeMeshInstance(Assets.UnitCube, { 1.4f, std::cos(Pa) * Pr, std::sin(Pa) * Pr },
            0.0f, 0.0f, 1.0f, 0.0f, ShipCol, true, false, { 1.95f, 0.55f, 1.35f }, false, Pa);
        RasterizeMeshInstance(Assets.UnitCube, { 0.4f, std::cos(Pa) * Pr, std::sin(Pa) * Pr },
            0.0f, 0.0f, 1.0f, 0.0f, { 0.98f, 0.34f, 0.88f }, true, false, { 0.55f, 0.38f, 0.65f }, false, Pa);
    }
    else if (FloorMode == 13)
    {
        //================================================================================================================
        // GAME 5: ORBIT PRISM BREAKER — 3D ISOMETRIC CRYSTAL BRICK BREAKER
        //================================================================================================================
        static constexpr std::array<Vec3f, 4u> kRowCols {{
            { 0.16f, 0.92f, 0.64f },
            { 0.18f, 0.82f, 0.98f },
            { 0.98f, 0.68f, 0.18f },
            { 0.96f, 0.26f, 0.72f },
        }};
        for (uint32_t Rw = 0u; Rw < 4u; ++Rw)
        {
            for (uint32_t Cl = 0u; Cl < 6u; ++Cl)
            {
                if ((Config.ArcadePrismBrickMask & (1u << (Rw * 6u + Cl))) == 0u) continue;
                const float Bx = -5.0f + static_cast<float>(Cl) * 2.0f;
                const float By =  1.4f + static_cast<float>(Rw) * 1.25f;
                RasterizeMeshInstance(Assets.UnitCube, { Bx, By, 0.46f }, 0.0f, 0.0f, 1.0f, 0.0f, kRowCols[Rw], true, false, { 1.78f, 0.92f, 0.68f });
            }
        }
        // Metallic 3D Magnetic Paddle at Y = -5.2
        RasterizeMeshInstance(Assets.UnitCube, { Config.ArcadePrismPaddleX, -5.2f, 0.42f }, 0.0f, 0.0f, 1.0f, 0.0f, { 0.24f, 0.90f, 0.98f }, true, false, { 3.85f, 0.65f, 0.52f });
        // Blazing 3D Plasma Core Orb
        RasterizeMeshInstance(Assets.UnitCube, { Config.ArcadePrismBallX, Config.ArcadePrismBallY, 0.55f },
            static_cast<float>(Reading.ElapsedSeconds) * 4.0f, 0.0f, 1.0f, 0.785f, { 1.0f, 0.88f, 0.32f }, true, false, { 0.66f, 0.66f, 0.66f });
    }
    else
    {
        const bool ShowStruts = (FloorMode == 3 || Config.ActivePage == HmiPageCategory::VehicleDynamics);
        DrawCompleteVehicle(
            { 0.0f, 0.0f, 0.0f }, 0.0f, RideHeightM, 0.0f,
            {}, false, XrayCabin, Config.SuspensionPitchRad, ShowStruts, GhostWireframe);
    }

    // 3. SSAA Box Downsample into OutRgba8 (OpenGL bottom-up row order)
    OutRgba8.resize(static_cast<std::size_t>(OutW) * OutH * 4u);
    const float InvSamples = 1.0f / static_cast<float>(SsFactor * SsFactor);
    for (uint32_t Y = 0u; Y < OutH; ++Y)
    {
        for (uint32_t X = 0u; X < OutW; ++X)
        {
            float Sum[4] { 0.0f, 0.0f, 0.0f, 0.0f };
            for (uint32_t Dy = 0u; Dy < SsFactor; ++Dy)
            {
                for (uint32_t Dx = 0u; Dx < SsFactor; ++Dx)
                {
                    const std::size_t SIdx = (static_cast<std::size_t>(Y * SsFactor + Dy) * SsW + (X * SsFactor + Dx)) * 4u;
                    Sum[0] += ColorSs[SIdx + 0u];
                    Sum[1] += ColorSs[SIdx + 1u];
                    Sum[2] += ColorSs[SIdx + 2u];
                    Sum[3] += ColorSs[SIdx + 3u];
                }
            }
            const std::size_t DIdx = (static_cast<std::size_t>(Y) * OutW + X) * 4u;
            for (int C = 0; C < 4; ++C)
            {
                OutRgba8[DIdx + static_cast<std::size_t>(C)] = static_cast<uint8_t>(std::lround(std::clamp(Sum[C] * InvSamples, 0.0f, 1.0f) * 255.0f));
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
    std::span<const uint8_t>         StudioTexels,
    uint32_t                         StudioWidth,
    uint32_t                         StudioHeight)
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
                        const float Radial = std::clamp(1.0f - ((Nu - 0.5f) * (Nu - 0.5f) + (Nv - 0.5f) * (Nv - 0.5f)) * 2.2f, 0.0f, 1.0f);
                        OutR = 0.035f + 0.030f * Radial;
                        OutG = 0.037f + 0.032f * Radial;
                        OutB = 0.042f + 0.036f * Radial;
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


void RasterizePrimitiveStreamToPackedAtlas(
    const InstrumentPrimitiveBuffer& Buffer,
    const ProceduralTypefaceSheet&   Typeface,
    std::span<const uint8_t>         WaveformTexels,
    const RgbaColor&                 BackdropClear,
    uint32_t*                        OutPackedRgba8,
    std::span<const uint8_t>         StudioTexels,
    uint32_t                         StudioWidth,
    uint32_t                         StudioHeight)
{
    if (OutPackedRgba8 == nullptr)
    {
        return;
    }
    std::vector<uint8_t> RgbaBytes {};
    RasterizePrimitiveStreamReference(
        Buffer,
        Typeface,
        WaveformTexels,
        BackdropClear,
        RgbaBytes,
        StudioTexels,
        StudioWidth,
        StudioHeight);
    const std::size_t PixelCount = static_cast<std::size_t>(Buffer.QueryWidthPx()) * Buffer.QueryHeightPx();
    for (std::size_t P = 0u; P < PixelCount; ++P)
    {
        const std::size_t B = P * 4u;
        OutPackedRgba8[P] =
            static_cast<uint32_t>(RgbaBytes[B + 0u]) |
            (static_cast<uint32_t>(RgbaBytes[B + 1u]) << 8u) |
            (static_cast<uint32_t>(RgbaBytes[B + 2u]) << 16u) |
            (static_cast<uint32_t>(RgbaBytes[B + 3u]) << 24u);
    }
}

} // namespace Frontier::Components::Instrumentation
