/*============================================================================================================================================
                                           INSTRUMENTPRIMITIVESOFTWARERASTERIZER.CPP
============================================================================================================================================*/
// 🧩 Deterministic C++20 SDF/MSDF primitive stream rasterizer matching InstrumentPrimitiveRasterization.slang

#include "Engine/Components/Instrumentation/InstrumentPrimitiveSoftwareRasterizer.h"

#include <algorithm>
#include <cmath>

namespace Frontier::Components::Instrumentation
{
namespace
{

float WrapAngleRad(float Rad) noexcept
{
    constexpr float TwoPi = 6.28318530718f;
    constexpr float Pi    = 3.14159265359f;
    return Rad - TwoPi * std::floor((Rad + Pi) / TwoPi);
}

float EvaluateRoundedBoxSdf(float Lx, float Ly, float Hx, float Hy, float Radius) noexcept
{
    const float R  = std::min(Radius, std::min(Hx, Hy));
    const float Qx = std::fabs(Lx) - (Hx - R);
    const float Qy = std::fabs(Ly) - (Hy - R);
    const float Ox = std::max(Qx, 0.0f);
    const float Oy = std::max(Qy, 0.0f);
    return std::sqrt(Ox * Ox + Oy * Oy) + std::min(std::max(Qx, Qy), 0.0f) - R;
}

float EvaluateSegmentDist(float Px, float Py, float Ax, float Ay, float Bx, float By) noexcept
{
    const float Dx = Bx - Ax;
    const float Dy = By - Ay;
    const float T  = std::clamp(((Px - Ax) * Dx + (Py - Ay) * Dy) / std::max(Dx * Dx + Dy * Dy, 1.0e-6f), 0.0f, 1.0f);
    return std::hypot((Px - Ax) - Dx * T, (Py - Ay) - Dy * T);
}

float EvaluateRegularOctagonSdf(float PosX, float PosY, float ApothemR) noexcept
{
    constexpr float Kx = -0.9238795325f;
    constexpr float Ky =  0.3826834323f;
    constexpr float Kz =  0.4142135623f;
    float Px = std::fabs(PosX);
    float Py = std::fabs(PosY);
    const float D1 = 2.0f * std::min(Kx * Px + Ky * Py, 0.0f);
    Px -= D1 * Kx;
    Py -= D1 * Ky;
    const float D2 = 2.0f * std::min(-Kx * Px + Ky * Py, 0.0f);
    Px -= D2 * (-Kx);
    Py -= D2 * Ky;
    Px -= std::clamp(Px, -Kz * ApothemR, Kz * ApothemR);
    Py -= ApothemR;
    return std::hypot(Px, Py) * (Py < 0.0f ? -1.0f : 1.0f);
}

float EvaluateEqTriangleUpSdf(float PosX, float PosY, float Rad) noexcept
{
    constexpr float K = 1.7320508f;
    float Px = std::fabs(PosX) - Rad;
    float Py = -PosY + Rad / K;
    if (Px + K * Py > 0.0f)
    {
        const float Nx = (Px - K * Py) * 0.5f;
        const float Ny = (-K * Px - Py) * 0.5f;
        Px = Nx;
        Py = Ny;
    }
    Px -= std::clamp(Px, -2.0f * Rad, 0.0f);
    return -std::hypot(Px, Py) * (Py < 0.0f ? -1.0f : 1.0f);
}

float EvaluateUnevenDropSdf(float PosX, float PosY, float R1, float R2, float SpanH) noexcept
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

float EvaluateLightningPolygonSdf(float PosX, float PosY) noexcept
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

float EvaluateCroppedLightningBoltSdf(float Px, float Py, float Hx, float Hy) noexcept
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

float EvaluateArcStrokeSdf(float Px, float Py, float ArcRad, float MidAngle, float HalfSpan, float HalfWidth) noexcept
{
    const float RelA = std::fabs(WrapAngleRad(std::atan2(Py, Px) - MidAngle));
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

float EvaluateFiveVertexPolySdf(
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

float EvaluateTelltalePictogramSdf(uint32_t CategoryIdx, float Px, float Py, float SubOption) noexcept
{
    constexpr float PiF = 3.14159265359f;
    constexpr float W   = 0.070f;
    if (CategoryIdx == 0u)
    {
        float D = std::min({
            std::fabs(std::hypot(Px, Py) - 0.56f) - W,
            EvaluateArcStrokeSdf(Px, Py, 0.78f, 0.0f, 0.66f, W),
            EvaluateArcStrokeSdf(Px, Py, 0.78f, PiF,  0.66f, W) });
        if (SubOption > 1.5f && SubOption < 2.5f)
        {
            D = std::min({ D,
                EvaluateSegmentDist(Px, Py, 0.0f, -0.26f, 0.0f, 0.06f) - W * 1.15f,
                std::hypot(Px, Py - 0.25f) - W * 1.25f });
        }
        else if (SubOption >= 2.5f)
        {
            D = std::min({ D,
                EvaluateSegmentDist(Px, Py, -0.28f,  0.06f, -0.10f,  0.28f) - W * 0.95f,
                EvaluateSegmentDist(Px, Py, -0.14f,  0.14f,  0.28f, -0.16f) - W * 1.25f,
                EvaluateSegmentDist(Px, Py,  0.18f, -0.10f,  0.26f, -0.32f) - W * 1.15f });
        }
        return D;
    }
    if (CategoryIdx == 1u)
    {
        float D = std::fabs(std::hypot(Px, Py) - 0.54f) - W;
        for (int K = -1; K <= 1; ++K)
        {
            const float Off = static_cast<float>(K) * 0.50f;
            D = std::min(D, EvaluateArcStrokeSdf(Px, Py, 0.78f, Off,       0.14f, W));
            D = std::min(D, EvaluateArcStrokeSdf(Px, Py, 0.78f, PiF + Off, 0.14f, W));
        }
        return D;
    }
    if (CategoryIdx == 2u)
    {
        const float Head    = std::hypot(Px, Py + 0.60f) - 0.18f;
        const float Shld    = EvaluateRoundedBoxSdf(Px, Py + 0.10f, 0.32f, 0.24f, 0.12f);
        const float Legs    = EvaluateRoundedBoxSdf(Px, Py - 0.46f, 0.22f, 0.22f, 0.06f);
        const float BeltGap = EvaluateSegmentDist(Px, Py, -0.56f, -0.44f, 0.54f, 0.26f) - 0.125f;
        const float LapGap  = std::fabs(Py - 0.20f) - 0.095f;
        const float Body    = std::max(std::min({ Head, Shld, Legs }), -std::min(BeltGap, LapGap));
        const float StrapA  = EvaluateSegmentDist(Px, Py, -0.54f, -0.42f, 0.52f, 0.24f) - 0.052f;
        const float LapB    = EvaluateSegmentDist(Px, Py, -0.46f,  0.20f, 0.46f, 0.20f) - 0.050f;
        return std::min({ Body, StrapA, LapB });
    }
    if (CategoryIdx == 3u)
    {
        return std::min({
            std::fabs(EvaluateRoundedBoxSdf(Px, Py - 0.10f, 0.76f, 0.46f, 0.05f)) - W * 0.92f,
            EvaluateRoundedBoxSdf(Px + 0.42f, Py + 0.44f, 0.13f, 0.08f, 0.02f),
            EvaluateRoundedBoxSdf(Px - 0.42f, Py + 0.44f, 0.13f, 0.08f, 0.02f),
            EvaluateSegmentDist(Px, Py, -0.52f,  0.08f, -0.24f, 0.08f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py,  0.24f,  0.08f,  0.52f, 0.08f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py,  0.38f, -0.06f,  0.38f, 0.22f) - W * 0.85f });
    }
    if (CategoryIdx == 4u)
    {
        return std::min({
            std::fabs(EvaluateRoundedBoxSdf(Px, Py, 0.38f, 0.72f, 0.16f)) - W * 0.92f,
            std::fabs(EvaluateRoundedBoxSdf(Px, Py - 0.04f, 0.25f, 0.34f, 0.08f)) - W * 0.72f,
            EvaluateSegmentDist(Px, Py, -0.38f, -0.22f, -0.78f, 0.18f) - W * 0.95f,
            EvaluateSegmentDist(Px, Py,  0.38f, -0.22f,  0.78f, 0.18f) - W * 0.95f });
    }
    if (CategoryIdx == 5u)
    {
        const float CanPoly = EvaluateFiveVertexPolySdf(Px, Py, -0.46f, -0.06f, 0.06f, -0.06f, 0.82f, -0.20f, 0.24f, 0.34f, -0.46f, 0.34f);
        const float CanBody = (SubOption >= 0.5f) ? CanPoly : (std::fabs(CanPoly) - W * 0.88f);
        return std::min({
            CanBody,
            EvaluateUnevenDropSdf(Px - 0.80f, Py - 0.20f, 0.105f, 0.020f, 0.20f),
            EvaluateSegmentDist(Px, Py, -0.18f, -0.06f, -0.18f, -0.22f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py, -0.33f, -0.22f, -0.03f, -0.22f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py, -0.46f, -0.04f, -0.76f, -0.14f) - W * 0.82f,
            EvaluateSegmentDist(Px, Py, -0.76f, -0.14f, -0.70f,  0.16f) - W * 0.82f,
            EvaluateSegmentDist(Px, Py, -0.70f,  0.16f, -0.46f,  0.16f) - W * 0.82f });
    }
    if (CategoryIdx == 6u)
    {
        const float Wave1 = (std::fabs(Px) <= 0.74f) ? (std::fabs(Py - (0.52f + 0.065f * std::sin(Px * 8.5f))) - W * 0.82f) : 1.0f;
        const float Wave2 = (std::fabs(Px) >= 0.25f && std::fabs(Px) <= 0.74f) ? (std::fabs(Py - (0.24f + 0.065f * std::sin(Px * 8.5f))) - W * 0.82f) : 1.0f;
        return std::min({
            EvaluateSegmentDist(Px, Py, 0.0f, -0.74f, 0.0f, 0.16f) - W * 0.92f,
            std::hypot(Px, Py - 0.18f) - 0.15f,
            EvaluateSegmentDist(Px, Py, 0.0f, -0.62f, 0.28f, -0.62f) - W * 0.78f,
            EvaluateSegmentDist(Px, Py, 0.0f, -0.42f, 0.28f, -0.42f) - W * 0.78f,
            EvaluateSegmentDist(Px, Py, 0.0f, -0.22f, 0.28f, -0.22f) - W * 0.78f,
            Wave1, Wave2 });
    }
    if (CategoryIdx == 7u)
    {
        const float Ang   = std::atan2(Py, Px);
        const float Tooth = std::clamp(std::cos(Ang * 12.0f) * 2.4f, -1.0f, 1.0f);
        return std::min({
            std::fabs(std::hypot(Px, Py) - (0.68f + 0.075f * Tooth)) - W * 0.90f,
            EvaluateSegmentDist(Px, Py, 0.0f, -0.30f, 0.0f, 0.06f) - W * 1.15f,
            std::hypot(Px, Py - 0.26f) - W * 1.25f });
    }
    if (CategoryIdx == 8u)
    {
        const float Cx = -0.18f, Cy = 0.02f;
        return std::min({
            std::fabs(std::hypot(Px - Cx, Py - Cy) - 0.58f) - W * 0.92f,
            std::fabs(std::hypot(Px - Cx, Py - Cy) - 0.18f) - W * 0.82f,
            EvaluateSegmentDist(Px, Py, Cx - 0.58f, Cy, Cx - 0.18f, Cy) - W * 0.82f,
            EvaluateSegmentDist(Px, Py, Cx + 0.18f, Cy, Cx + 0.58f, Cy) - W * 0.82f,
            EvaluateSegmentDist(Px, Py, Cx, Cy + 0.18f, Cx, Cy + 0.58f) - W * 0.82f,
            EvaluateSegmentDist(Px, Py, 0.64f, -0.38f, 0.64f, 0.10f) - W * 1.15f,
            std::hypot(Px - 0.64f, Py - 0.34f) - W * 1.25f });
    }
    if (CategoryIdx == 9u)
    {
        return std::min({
            std::fabs(EvaluateRoundedBoxSdf(Px, Py + 0.10f, 0.66f, 0.32f, 0.18f)) - W * 0.92f,
            EvaluateSegmentDist(Px, Py, -0.44f, -0.38f, -0.44f, 0.18f) - W * 0.75f,
            EvaluateSegmentDist(Px, Py, -0.22f,  0.28f,  0.18f, 0.66f) - W * 1.05f });
    }
    if (CategoryIdx == 10u)
    {
        const float Hood  = (SubOption < 0.5f)
            ? (EvaluateSegmentDist(Px, Py, -0.32f, 0.02f, -0.72f, -0.28f) - W * 0.95f)
            : (EvaluateSegmentDist(Px, Py, -0.74f, 0.04f, -0.32f,  0.02f) - W * 0.85f);
        const float Trunk = (SubOption >= 0.5f)
            ? (EvaluateSegmentDist(Px, Py,  0.40f, 0.02f,  0.72f, -0.28f) - W * 0.95f)
            : (EvaluateSegmentDist(Px, Py,  0.40f, 0.02f,  0.74f,  0.04f) - W * 0.85f);
        return std::min({
            std::fabs(std::hypot(Px + 0.44f, Py - 0.26f) - 0.16f) - W * 0.85f,
            std::fabs(std::hypot(Px - 0.44f, Py - 0.26f) - 0.16f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py, -0.26f,  0.26f,  0.26f,  0.26f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py, -0.76f,  0.24f, -0.62f,  0.24f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py, -0.76f,  0.24f, -0.74f,  0.04f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py,  0.62f,  0.24f,  0.76f,  0.24f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py,  0.76f,  0.24f,  0.74f,  0.04f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py, -0.32f,  0.02f, -0.14f, -0.24f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py, -0.14f, -0.24f,  0.22f, -0.24f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py,  0.22f, -0.24f,  0.40f,  0.02f) - W * 0.85f,
            Hood, Trunk });
    }
    if (CategoryIdx == 11u || CategoryIdx == 12u)
    {
        const float Qx   = Px;
        const float Qy   = (CategoryIdx == 11u && SubOption >= 0.5f) ? (Py + 0.24f) : Py;
        const float K    = (CategoryIdx == 11u && SubOption >= 0.5f) ? 0.74f : 0.92f;
        const float Cx   = Qx / K, Cy = Qy / K;
        const float Body = EvaluateRoundedBoxSdf(Cx, Cy - 0.10f, 0.68f, 0.22f, 0.10f);
        const float CabW = std::clamp(0.46f - (Cy + 0.22f) * 0.30f, 0.28f, 0.56f);
        const float Cab  = EvaluateRoundedBoxSdf(Cx, Cy + 0.22f, CabW, 0.20f, 0.08f);
        const float Tire = EvaluateRoundedBoxSdf(std::fabs(Cx) - 0.52f, Cy - 0.36f, 0.13f, 0.14f, 0.04f);
        const float Hull = std::min({ Body, Cab, Tire });
        if (CategoryIdx == 12u)
        {
            const float Bolt = EvaluateLightningPolygonSdf(Cx / 0.46f, (Cy + 0.02f) / 0.46f) * 0.46f;
            return std::max(Hull, -Bolt) * K;
        }
        const float WinW = std::clamp(0.35f - (Cy + 0.22f) * 0.22f, 0.20f, 0.44f);
        const float Win  = EvaluateRoundedBoxSdf(Cx, Cy + 0.22f, WinW, 0.11f, 0.04f);
        const float Lamp = std::hypot(std::fabs(Cx) - 0.44f, Cy + 0.08f) - 0.085f;
        const float CarD = std::max(Hull, -std::min(Win, Lamp)) * K;
        if (SubOption >= 0.5f)
        {
            const float Sx   = 0.13f * std::sin((Py - 0.16f) * 9.5f);
            const float Skid = (Py >= 0.16f && Py <= 0.74f)
                ? (std::min(std::fabs(Px - (-0.34f + Sx)), std::fabs(Px - (0.34f + Sx))) - W * 0.92f)
                : 1.0f;
            return std::min(CarD, Skid);
        }
        return CarD;
    }
    if (CategoryIdx == 13u)
    {
        float D = std::min({
            EvaluateArcStrokeSdf(Px, Py, 0.68f, 0.0f, 0.72f, W * 0.92f),
            EvaluateArcStrokeSdf(Px, Py, 0.68f, PiF,  0.72f, W * 0.92f),
            EvaluateSegmentDist(Px, Py, -0.46f,  0.52f,  0.46f,  0.52f) - W * 0.92f,
            EvaluateSegmentDist(Px, Py, -0.50f, -0.46f, -0.32f, -0.46f) - W * 0.92f,
            EvaluateSegmentDist(Px, Py,  0.32f, -0.46f,  0.50f, -0.46f) - W * 0.92f });
        for (int K = -2; K <= 2; ++K)
        {
            const float Cx = static_cast<float>(K) * 0.19f;
            D = std::min(D, EvaluateSegmentDist(Px, Py, Cx, 0.52f, Cx, 0.64f) - W * 0.75f);
        }
        if (SubOption >= 0.5f)
        {
            D = std::min({ D,
                EvaluateSegmentDist(Px, Py, 0.0f, -0.30f, 0.0f, 0.08f) - W * 1.15f,
                std::hypot(Px, Py - 0.30f) - W * 1.25f });
        }
        return D;
    }
    if (CategoryIdx == 14u)
    {
        const float Qx   = (SubOption >= 1.5f) ? -Px : Px;
        const float Qy   = Py;
        const float Lens = EvaluateSegmentDist(Qx, Qy, 0.06f, -0.46f, 0.06f, 0.46f) - W * 0.90f;
        const float Dome = EvaluateArcStrokeSdf((Qx - 0.06f) * 0.76f, Qy, 0.46f, 0.0f, 1.5708f, W * 0.85f) / 0.88f;
        float D = std::min(Lens, Dome);
        if (SubOption < 0.5f)
        {
            for (int K = -2; K <= 2; ++K)
            {
                const float Ry = static_cast<float>(K) * 0.19f;
                D = std::min(D, EvaluateSegmentDist(Qx, Qy, -0.74f, Ry, -0.12f, Ry) - W * 0.80f);
            }
        }
        else
        {
            for (int K = -1; K <= 1; ++K)
            {
                const float Ry = static_cast<float>(K) * 0.27f;
                D = std::min(D, EvaluateSegmentDist(Qx, Qy, -0.74f, Ry + 0.16f, -0.12f, Ry) - W * 0.82f);
            }
            const float FogW = (std::fabs(Qy) <= 0.54f) ? (std::fabs(Qx - (-0.42f + 0.075f * std::sin(Qy * 8.5f))) - W * 0.82f) : 1.0f;
            D = std::min(D, FogW);
        }
        return D;
    }
    if (CategoryIdx == 15u)
    {
        float D = std::min({
            std::fabs(std::hypot(Px, Py - 0.04f) - 0.38f) - W * 0.88f,
            std::fabs(EvaluateRoundedBoxSdf(Px, Py + 0.44f, 0.18f, 0.12f, 0.03f)) - W * 0.82f,
            EvaluateSegmentDist(Px, Py, 0.0f, -0.14f, 0.0f, 0.08f) - W * 1.05f,
            std::hypot(Px, Py - 0.24f) - W * 1.15f });
        for (int K = 0; K < 7; ++K)
        {
            const float A  = -0.52f + static_cast<float>(K) * 0.698f;
            const float Ux = std::cos(A), Uy = std::sin(A);
            D = std::min(D, EvaluateSegmentDist(Px, Py - 0.04f, Ux * 0.50f, Uy * 0.50f, Ux * 0.68f, Uy * 0.68f) - W * 0.75f);
        }
        return D;
    }
    if (CategoryIdx == 16u)
    {
        return std::min({
            std::fabs(EvaluateRoundedBoxSdf(Px - 0.02f, Py - 0.08f, 0.40f, 0.28f, 0.06f)) - W * 0.88f,
            EvaluateSegmentDist(Px, Py, -0.18f,  0.46f,  0.28f,  0.46f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py, -0.18f,  0.36f, -0.18f,  0.46f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py,  0.28f,  0.36f,  0.28f,  0.46f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py,  0.0f,  -0.20f,  0.0f,  -0.38f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py, -0.24f, -0.38f,  0.24f, -0.38f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py, -0.38f,  0.06f, -0.58f,  0.06f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py, -0.58f, -0.20f, -0.58f,  0.32f) - W * 0.85f,
            std::fabs(EvaluateRoundedBoxSdf(Px - 0.54f, Py - 0.10f, 0.12f, 0.18f, 0.03f)) - W * 0.85f });
    }
    if (CategoryIdx == 17u)
    {
        return std::min({
            std::fabs(std::hypot(Px + 0.18f, Py - 0.10f) - 0.21f) - W * 0.88f,
            std::fabs(std::hypot(Px - 0.18f, Py - 0.10f) - 0.21f) - W * 0.88f,
            EvaluateSegmentDist(Px, Py, -0.46f, -0.11f, 0.46f, -0.11f) - W * 0.88f,
            EvaluateArcStrokeSdf(Px + 0.46f, Py - 0.14f, 0.25f, -2.30f, 0.78f, W * 0.88f),
            EvaluateArcStrokeSdf(Px - 0.46f, Py - 0.14f, 0.25f, -0.84f, 0.78f, W * 0.88f) });
    }
    if (CategoryIdx == 18u)
    {
        float D = std::min({
            std::fabs(EvaluateRoundedBoxSdf(Px, Py, 0.46f, 0.34f, 0.08f)) - W * 0.88f,
            EvaluateSegmentDist(Px, Py, -0.78f, -0.12f, -0.46f, -0.12f) - W * 0.88f,
            EvaluateSegmentDist(Px, Py,  0.46f,  0.12f,  0.76f,  0.12f) - W * 0.88f });
        for (int Ix = -1; Ix <= 1; ++Ix)
        {
            for (int Iy = -1; Iy <= 1; ++Iy)
            {
                D = std::min(D, std::hypot(Px - static_cast<float>(Ix) * 0.22f, Py - static_cast<float>(Iy) * 0.16f) - 0.048f);
            }
        }
        return D;
    }
    if (CategoryIdx == 19u)
    {
        return std::min({
            std::hypot(Px + 0.24f, Py + 0.30f) - 0.26f,
            std::hypot(Px - 0.24f, Py + 0.44f) - 0.14f,
            EvaluateSegmentDist(Px, Py,  0.22f, -0.22f,  0.06f,  0.16f) - W * 1.35f,
            EvaluateSegmentDist(Px, Py,  0.06f,  0.16f, -0.32f,  0.16f) - W * 1.25f,
            EvaluateSegmentDist(Px, Py, -0.32f,  0.16f, -0.52f,  0.54f) - W * 1.20f,
            EvaluateSegmentDist(Px, Py,  0.42f, -0.26f,  0.22f,  0.38f) - W * 0.90f });
    }
    if (CategoryIdx == 20u)
    {
        return std::min({
            EvaluateArcStrokeSdf(Px, Py - 0.48f, 0.92f, -1.5708f, 0.66f, W * 0.82f),
            EvaluateArcStrokeSdf(Px, Py - 0.48f, 0.40f, -1.5708f, 0.66f, W * 0.82f),
            EvaluateSegmentDist(Px, Py - 0.48f, -0.25f, -0.31f, -0.56f, -0.73f) - W * 0.82f,
            EvaluateSegmentDist(Px, Py - 0.48f,  0.25f, -0.31f,  0.56f, -0.73f) - W * 0.82f,
            EvaluateSegmentDist(Px, Py, 0.0f, 0.42f, 0.0f, -0.58f) - W * 0.78f,
            EvaluateArcStrokeSdf(Px + 0.28f, Py + 0.36f, 0.28f, -0.95f, 1.05f, W * 0.78f),
            EvaluateArcStrokeSdf(Px - 0.28f, Py + 0.36f, 0.28f, -2.19f, 1.05f, W * 0.78f) });
    }
    if (CategoryIdx == 21u)
    {
        const float Cx   = (SubOption >= 0.5f) ? (Px - 0.10f) : Px;
        const float Cy   = Py;
        const float BoxR = EvaluateRoundedBoxSdf(Cx + 0.10f, Cy - 0.02f, 0.28f, 0.52f, 0.06f);
        const float WinR = EvaluateRoundedBoxSdf(Cx + 0.10f, Cy + 0.24f, 0.17f, 0.15f, 0.03f);
        const float Base = EvaluateRoundedBoxSdf(Cx + 0.10f, Cy - 0.56f, 0.36f, 0.05f, 0.02f);
        const float CabD = (SubOption >= 0.5f)
            ? std::min(std::max(BoxR, -WinR), Base)
            : std::min({ std::fabs(BoxR) - W * 0.85f, std::fabs(WinR) - W * 0.75f, Base });
        float D = std::min({
            CabD,
            EvaluateSegmentDist(Cx, Cy, 0.18f, -0.02f, 0.42f,  0.08f) - W * 0.82f,
            EvaluateSegmentDist(Cx, Cy, 0.42f,  0.08f, 0.42f,  0.42f) - W * 0.82f,
            EvaluateSegmentDist(Cx, Cy, 0.42f,  0.42f, 0.26f,  0.42f) - W * 0.82f,
            EvaluateSegmentDist(Cx, Cy, 0.24f, -0.34f, 0.42f, -0.18f) - W * 0.85f });
        if (SubOption >= 0.5f)
        {
            D = std::min(D, EvaluateFiveVertexPolySdf(Px + 0.56f, Py - 0.04f, -0.20f, 0.0f, 0.06f, -0.18f, 0.06f, 0.18f, 0.06f, 0.18f, -0.20f, 0.0f));
        }
        return D;
    }
    if (CategoryIdx == 22u)
    {
        return std::min({
            EvaluateSegmentDist(Px, Py, -0.68f, 0.54f, -0.30f, -0.52f) - W * 1.05f,
            EvaluateSegmentDist(Px, Py,  0.68f, 0.54f,  0.30f, -0.52f) - W * 1.05f,
            EvaluateSegmentDist(Px, Py,  0.0f, -0.50f,  0.0f,  -0.28f) - W * 0.90f,
            EvaluateSegmentDist(Px, Py,  0.0f, -0.10f,  0.0f,   0.14f) - W * 0.90f,
            EvaluateSegmentDist(Px, Py,  0.0f,  0.32f,  0.0f,   0.56f) - W * 0.90f });
    }
    if (CategoryIdx == 23u)
    {
        const float Qx    = std::fabs(Px) - 0.46f;
        const float Shaft = EvaluateRoundedBoxSdf(Qx + 0.13f, Py, 0.16f, 0.14f, 0.01f);
        const float Head  = EvaluateFiveVertexPolySdf(Qx, Py, 0.0f, -0.32f, 0.34f, 0.0f, 0.0f, 0.32f, 0.0f, 0.14f, 0.0f, -0.14f);
        return std::fabs(std::min(Shaft, Head)) - W * 0.78f;
    }
    if (SubOption < 0.5f)
    {
        return std::min({
            EvaluateArcStrokeSdf(Px - 0.06f, Py - 0.08f, 0.58f, -1.5708f, 2.25f, W * 0.90f),
            EvaluateSegmentDist(Px, Py,  0.06f,  0.08f, -0.26f, -0.24f) - W * 0.95f,
            EvaluateSegmentDist(Px, Py, -0.72f, -0.72f, -0.42f, -0.42f) - W * 0.95f,
            EvaluateSegmentDist(Px, Py, -0.42f, -0.42f, -0.62f, -0.42f) - W * 0.85f,
            EvaluateSegmentDist(Px, Py, -0.42f, -0.42f, -0.42f, -0.62f) - W * 0.85f });
    }
    const float Rx  = Px - 0.02f, Ry = Py - 0.14f;
    const float Crx = Rx * 0.94f + Ry * 0.34f;
    const float Cry = -Rx * 0.34f + Ry * 0.94f;
    return std::min({
        EvaluateSegmentDist(Px, Py, -0.74f, 0.18f, 0.68f, 0.68f) - W * 0.90f,
        EvaluateArcStrokeSdf(Px + 0.46f, Py + 0.44f, 0.24f, -1.5708f, 2.10f, W * 0.75f),
        std::fabs(EvaluateRoundedBoxSdf(Crx, Cry, 0.38f, 0.13f, 0.06f)) - W * 0.80f,
        std::fabs(EvaluateRoundedBoxSdf(Crx, Cry + 0.16f, 0.22f, 0.10f, 0.05f)) - W * 0.75f });
}

float SampleBilinearRedChannel(std::span<const uint8_t> Texels, uint32_t W, uint32_t H, float U, float V) noexcept
{
    if (Texels.empty() || W == 0u || H == 0u) return 0.0f;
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

void SampleBilinearRgbaChannels(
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

void RasterizeAccumFloatBuffer(
    const InstrumentRasterTargetSpec& Spec,
    std::vector<float>&               Accum)
{
    const uint32_t W = Spec.Buffer->QueryWidthPx();
    const uint32_t H = Spec.Buffer->QueryHeightPx();
    const std::size_t PixelCount = static_cast<std::size_t>(W) * static_cast<std::size_t>(H);
    Accum.resize(PixelCount * 4u);
    for (std::size_t P = 0u; P < PixelCount; ++P)
    {
        Accum[P * 4u + 0u] = Spec.BackdropClear.Red;
        Accum[P * 4u + 1u] = Spec.BackdropClear.Green;
        Accum[P * 4u + 2u] = Spec.BackdropClear.Blue;
        Accum[P * 4u + 3u] = Spec.BackdropClear.Alpha;
    }

    const std::span<const uint8_t> SheetTexels = Spec.Typeface ? Spec.Typeface->InspectRgba8Texels() : std::span<const uint8_t>{};
    const uint32_t SheetW = Spec.Typeface ? Spec.Typeface->QueryActiveSheetWidthPx() : 0u;
    const uint32_t SheetH = Spec.Typeface ? Spec.Typeface->QueryActiveSheetHeightPx() : 0u;

    for (const InstrumentPrimitiveEntry& E : Spec.Buffer->InspectEntries())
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
        if (MinX > MaxX || MinY > MaxY) continue;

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
                        Sd = EvaluateRoundedBoxSdf(Lx, Ly, Hx, Hy, E.ShapeParameters0[2]);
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
                    const float FiligreeOption = E.ShapeParameters0[1];
                    const float InR   = E.ShapeParameters0[2];
                    const float OutRad= E.ShapeParameters0[3];
                    const float MeanR = 0.5f * (InR + OutRad);
                    const float HalfW = std::max(0.5f, 0.5f * (OutRad - InR));
                    const float SAng  = E.ShapeParameters1[0];
                    const float Swp   = E.ShapeParameters1[1];
                    const float AbsSw = std::clamp(std::fabs(Swp), 1.0e-4f, 6.2830f);
                    const float RelM  = WrapAngleRad(std::atan2(Ly, Lx) - (SAng + 0.5f * Swp));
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
                                EvaluateSegmentDist(Lx, Ly, std::cos(Ea) * InR, std::sin(Ea) * InR, std::cos(Ea) * OutRad, std::sin(Ea) * OutRad),
                                EvaluateSegmentDist(Lx, Ly, std::cos(Eb) * InR, std::sin(Eb) * InR, std::cos(Eb) * OutRad, std::sin(Eb) * OutRad)) - 0.5f;
                        }
                    }
                    const float Core = std::clamp(0.5f - Sd, 0.0f, 1.0f);
                    if (FiligreeOption >= 0.5f)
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
                                const float Hx2 = (AsVal - 0.14f) * 3.2f;
                                const float Hy2 = (Ur - (ArchInner + 0.07f)) * 9.5f;
                                const float Hr  = std::fabs(std::hypot(Hx2, Hy2) - 0.42f) * 5.2f;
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

                        if (FiligreeOption < 1.5f)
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
                    const float RelM   = WrapAngleRad(std::atan2(Ly, Lx) - (SAng + 0.5f * Swp));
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
                    const float Sd  = EvaluateSegmentDist(Lx, std::fabs(Ly), -Apx, Arm, Apx, 0.0f) - Hw;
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
                        const float T  = static_cast<float>(S) / 16.0f;
                        const float Om = 1.0f - T;
                        const float Qx = Om * Om * Ax + 2.0f * Om * T * Bx + T * T * Cx2;
                        const float Qy = Om * Om * Ay + 2.0f * Om * T * By + T * T * Cy2;
                        const float D  = EvaluateSegmentDist(Lx, Ly, PrevX, PrevY, Qx, Qy);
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
                    const float Sample = SampleBilinearRedChannel(SheetTexels, SheetW, SheetH, Su, Sv);
                    const float CellTexH = std::max(1.0f, (E.ShapeParameters1[1] - E.ShapeParameters0[3]) * static_cast<float>(SheetH));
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
                        ? EvaluateRoundedBoxSdf(Lx, LocA, Hx, Chalf, E.ShapeParameters1[1])
                        : EvaluateRoundedBoxSdf(LocA, Ly, Chalf, Hy, E.ShapeParameters1[1]);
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
                else if (Cat == 9u && !Spec.WaveformTexels.empty())
                {
                    const float Nu   = std::clamp((Lx + Hx) / std::max(2.0f * Hx, 1.0f), 0.0f, 1.0f);
                    const float Smp  = SampleBilinearRedChannel(Spec.WaveformTexels, 64u, 4u, Nu, E.ShapeParameters0[2]);
                    const float Wy   = Hy * 0.80f - Smp * (2.0f * Hy * 0.80f);
                    const float Dist = std::fabs(Ly - Wy) - E.ShapeParameters0[3];
                    const float La   = std::clamp(0.5f - Dist, 0.0f, 1.0f);
                    const float Fill = (Ly >= Wy) ? E.ShapeParameters1[0] * 0.5f : 0.0f;
                    OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                    OutA = std::clamp(std::max(La, Fill), 0.0f, 1.0f);
                }
                else if (Cat == 10u)
                {
                    const float Sd                 = EvaluateRoundedBoxSdf(Lx, Ly, Hx, Hy, E.ShapeParameters0[2]);
                    const float VignetteStrength   = E.ShapeParameters0[3];
                    const bool  TransparentCutout  = (E.ShapeParameters1[0] >= 0.5f);
                    const bool  PreserveHorizUv    = (E.ShapeParameters1[1] >= 0.5f);
                    const float Nu = std::clamp((Lx + Hx) / std::max(2.0f * Hx, 1.0f), 0.0f, 1.0f);
                    const float Nv = std::clamp((Ly + Hy) / std::max(2.0f * Hy, 1.0f), 0.0f, 1.0f);
                    const float Op = std::clamp(0.5f - Sd, 0.0f, 1.0f);

                    if (!Spec.AuxiliaryRgba8.empty() && Spec.AuxiliaryWidthPx > 0u && Spec.AuxiliaryHeightPx > 0u)
                    {
                        const float SampleU = PreserveHorizUv ? Nu : (1.0f - Nu);
                        const float SampleV = Spec.AuxiliaryBottomUpRows
                            ? (PreserveHorizUv ? (1.0f - Nv) : Nv)
                            : Nv;
                        float Tr = 0.0f, Tg = 0.0f, Tb = 0.0f, Ta = 1.0f;
                        SampleBilinearRgbaChannels(
                            Spec.AuxiliaryRgba8,
                            Spec.AuxiliaryWidthPx,
                            Spec.AuxiliaryHeightPx,
                            SampleU,
                            SampleV,
                            Tr, Tg, Tb, Ta);
                        const float Vig = 1.0f - VignetteStrength * ((Nu - 0.5f) * (Nu - 0.5f) + (Nv - 0.5f) * (Nv - 0.5f)) * 1.4f;
                        if (TransparentCutout)
                        {
                            auto SmoothStep = [](float E0, float E1, float X) -> float
                            {
                                const float T = std::clamp((X - E0) / (E1 - E0), 0.0f, 1.0f);
                                return T * T * (3.0f - 2.0f * T);
                            };
                            const float EdgeUx       = std::fabs(Nu - 0.5f) * 2.0f;
                            const float EdgeUy       = std::fabs(Nv - 0.5f) * 2.0f;
                            const float EdgeFeather  = (1.0f - SmoothStep(0.76f, 0.99f, EdgeUx)) * (1.0f - SmoothStep(0.74f, 0.99f, EdgeUy));
                            const float InvTa        = 1.0f / std::max(Ta, 1.0e-4f);
                            OutR = std::min(1.0f, Tr * InvTa) * E.PrimaryRgba[0];
                            OutG = std::min(1.0f, Tg * InvTa) * E.PrimaryRgba[1];
                            OutB = std::min(1.0f, Tb * InvTa) * E.PrimaryRgba[2];
                            OutA = Op * E.PrimaryRgba[3] * Ta * EdgeFeather;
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
                    const float Bd    = EvaluateRoundedBoxSdf(Lx, Ly, Hx * Taper, Hy * 0.94f, std::min(Hx, Hy) * 0.34f);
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
                        const float OutD  = EvaluateRegularOctagonSdf(Lx, Ly, Rad * 0.92f - Cr) - Cr;
                        const float InnD  = EvaluateRegularOctagonSdf(Lx, Ly, Rad * 0.72f - Cr * 0.8f) - Cr * 0.8f;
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
                        const float DropD = EvaluateUnevenDropSdf(Lx, Ly - Rad * 0.24f, Rad * 0.48f, Rad * 0.055f, Rad * 0.84f);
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
                        const float Ang   = WrapAngleRad(std::atan2(Rx, -Ry) - ParamA);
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
                        const float BodyD = EvaluateRoundedBoxSdf(Bx, By, Rad * 0.43f, Rad * 0.33f, Rad * 0.14f);
                        const float TailD = EvaluateSegmentDist(Lx, Ly, -Rad * 0.15f, Rad * 0.20f, -Rad * 0.25f, Rad * 0.40f) - Rad * 0.065f;
                        const float BubD  = std::min(BodyD, TailD);
                        float CarveD = 1.0e4f;
                        if (ParamA < 0.5f)
                        {
                            CarveD = std::min(
                                EvaluateSegmentDist(Bx, By, -Rad * 0.15f, 0.0f, Rad * 0.15f, 0.0f) - Rad * 0.046f,
                                EvaluateSegmentDist(Bx, By, 0.0f, -Rad * 0.15f, 0.0f, Rad * 0.15f) - Rad * 0.046f);
                        }
                        else
                        {
                            const float W1 = EvaluateSegmentDist(Bx, By, -Rad * 0.16f, -Rad * 0.09f, -Rad * 0.16f, Rad * 0.09f) - Rad * 0.036f;
                            const float W2 = EvaluateSegmentDist(Bx, By,  0.0f,        -Rad * 0.16f,  0.0f,        Rad * 0.16f) - Rad * 0.036f;
                            const float W3 = EvaluateSegmentDist(Bx, By,  Rad * 0.16f, -Rad * 0.11f,  Rad * 0.16f, Rad * 0.11f) - Rad * 0.036f;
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
                        const float TriD = EvaluateEqTriangleUpSdf(Tx, Ty, Rad * 0.27f) - Rad * 0.048f;
                        const float CamL = std::hypot(Lx + Rad * 0.10f, Ly + Rad * 0.08f);
                        const float SensD = std::max(
                            std::min({ std::fabs(CamL - Rad * 0.31f) - Rad * 0.052f, CamL - Rad * 0.135f,
                                       EvaluateSegmentDist(Lx, Ly, -Rad * 0.10f, Rad * 0.23f, -Rad * 0.10f, Rad * 0.39f) - Rad * 0.042f,
                                       EvaluateSegmentDist(Lx, Ly, -Rad * 0.28f, Rad * 0.39f,  Rad * 0.06f, Rad * 0.39f) - Rad * 0.042f }),
                            -(TriD - Rad * 0.065f));
                        const float Sm = Aa(SensD);
                        Cr = Lerp(Cr, 0.76f, Sm); Cg = Lerp(Cg, 0.78f, Sm); Cb = Lerp(Cb, 0.82f, Sm);

                        const float BangD = std::min(
                            EvaluateSegmentDist(Tx, Ty, 0.0f, -Rad * 0.11f, 0.0f, Rad * 0.04f) - Rad * 0.028f,
                            std::hypot(Tx, Ty - Rad * 0.125f) - Rad * 0.030f);
                        const float Tm = Aa(std::max(TriD, -BangD));
                        OutR = Lerp(Cr, 0.99f, Tm); OutG = Lerp(Cg, 0.99f, Tm); OutB = Lerp(Cb, 1.00f, Tm);
                        OutA = Aa(OuterD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 6u)
                    {
                        const float Nx = Lx / Rad, Ny = Ly / Rad;
                        const float PolyD = EvaluateLightningPolygonSdf(Nx, Ny) * Rad - Rad * 0.022f;
                        const float Mask  = Aa(PolyD);
                        const float EdgeT = std::clamp((0.98f - std::hypot(Nx, Ny)) / 0.63f, 0.0f, 1.0f);
                        const float EdgeF = EdgeT * EdgeT * (3.0f - 2.0f * EdgeT);
                        const float Glare = std::exp(-std::hypot(Nx - 0.04f, Ny - 0.08f) * 2.1f) * 0.38f * EdgeF;
                        const float Split = std::clamp((Ny + Nx * 0.18f + 0.02f) * 14.0f, 0.0f, 1.0f);
                        const float Lt    = std::clamp((Ny + 0.1f) * 0.95f, 0.0f, 1.0f);
                        const float Br = Lerp(0.46f, Lerp(1.00f, 0.95f, Lt), Split);
                        const float Bg = Lerp(0.34f, Lerp(0.72f, 0.48f, Lt), Split);
                        const float Bb = Lerp(0.23f, Lerp(0.20f, 0.08f, Lt), Split);
                        OutR = Lerp(0.95f, Br, Mask); OutG = Lerp(0.56f, Bg, Mask); OutB = Lerp(0.14f, Bb, Mask);
                        OutA = std::clamp(std::max(Mask, Glare), 0.0f, 1.0f) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 7u)
                    {
                        const float Lh = std::max(2.0f, ParamA), Rh = std::max(2.0f, ParamB);
                        const float Nx = std::clamp((Lx + Hx) / std::max(2.0f * Hx, 1.0f), 0.0f, 1.0f);
                        const float CurH = Lerp(Lh, Rh, Nx);
                        const float Cr   = std::min(std::min(Lh, Rh) * 0.55f, 5.5f);
                        const float ShiftY = std::max(Lh, Rh) - CurH;
                        const float TrapD  = EvaluateRoundedBoxSdf(Lx, Ly - ShiftY, Hx, CurH, Cr);
                        OutR = Lerp(E.PrimaryRgba[0], E.SecondaryRgba[0], Nx);
                        OutG = Lerp(E.PrimaryRgba[1], E.SecondaryRgba[1], Nx);
                        OutB = Lerp(E.PrimaryRgba[2], E.SecondaryRgba[2], Nx);
                        OutA = Aa(TrapD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 8u)
                    {
                        const float Cr    = Hy;
                        const float TrackD= EvaluateRoundedBoxSdf(Lx, Ly, Hx, Hy, Cr);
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
                            const float Fm = Aa(EvaluateRoundedBoxSdf(Lx - (-Hx + Fw), Ly, Fw, Hy, Cr));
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
                            const float Cy2 = std::clamp(Ny, -0.78f, 0.78f);
                            for (int K = -1; K <= 1; ++K)
                            {
                                const float Wx = static_cast<float>(K) * 0.42f + std::sin(Cy2 * 4.2f + 0.4f) * 0.11f;
                                MinD = std::min(MinD, std::hypot(Lx - Wx * Rad, Ly - Cy2 * Rad) - Rad * 0.075f);
                            }
                        }
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(MinD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 10u)
                    {
                        const float MinD = std::min({
                            std::fabs(std::hypot(Lx, Ly) - Rad * 0.78f) - Rad * 0.11f,
                            EvaluateSegmentDist(Lx, Ly, 0.0f, Rad * 0.08f, -Rad * 0.42f, -Rad * 0.36f) - Rad * 0.10f,
                            std::hypot(Lx, Ly - Rad * 0.08f) - Rad * 0.16f });
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(MinD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 11u)
                    {
                        const float Rx = (Lx + Ly) * 0.70710678f, Ry = (Ly - Lx) * 0.70710678f;
                        const float MinD = std::min({
                            std::fabs(EvaluateRoundedBoxSdf(Rx, Ry, Rad * 0.56f, Rad * 0.56f, Rad * 0.18f)) - Rad * 0.095f,
                            std::hypot(Lx, Ly) - Rad * 0.17f,
                            std::hypot(std::fabs(Lx) - Rad * 0.72f, std::fabs(Ly)) - Rad * 0.10f,
                            std::hypot(std::fabs(Lx), std::fabs(Ly) - Rad * 0.72f) - Rad * 0.10f });
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(MinD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 12u)
                    {
                        const float ShD = std::min({
                            EvaluateSegmentDist(Lx, Ly, 0.0f, -Rad * 0.68f, 0.0f,  Rad * 0.62f) - Rad * 0.11f,
                            EvaluateSegmentDist(Lx, Ly, 0.0f, -Rad * 0.12f, -Rad * 0.64f, Rad * 0.20f) - Rad * 0.085f,
                            EvaluateSegmentDist(Lx, Ly, 0.0f, -Rad * 0.12f,  Rad * 0.64f, Rad * 0.20f) - Rad * 0.085f,
                            EvaluateSegmentDist(Lx, Ly, 0.0f,  Rad * 0.46f, -Rad * 0.30f, Rad * 0.64f) - Rad * 0.075f,
                            EvaluateSegmentDist(Lx, Ly, 0.0f,  Rad * 0.46f,  Rad * 0.30f, Rad * 0.64f) - Rad * 0.075f });
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(ParamA > 0.5f ? ShD : (std::fabs(ShD) - Rad * 0.038f)) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 13u)
                    {
                        const float MinD = std::min({
                            EvaluateSegmentDist(Lx, Ly, 0.0f, -Rad * 0.72f, -Rad * 0.68f, -Rad * 0.12f) - Rad * 0.068f,
                            EvaluateSegmentDist(Lx, Ly, 0.0f, -Rad * 0.72f,  Rad * 0.68f, -Rad * 0.12f) - Rad * 0.068f,
                            EvaluateSegmentDist(Lx, Ly, -Rad * 0.68f, -Rad * 0.12f, -Rad * 0.68f, Rad * 0.68f) - Rad * 0.068f,
                            EvaluateSegmentDist(Lx, Ly,  Rad * 0.68f, -Rad * 0.12f,  Rad * 0.68f, Rad * 0.68f) - Rad * 0.068f,
                            EvaluateSegmentDist(Lx, Ly, -Rad * 0.68f,  Rad * 0.68f,  Rad * 0.68f, Rad * 0.68f) - Rad * 0.068f,
                            EvaluateSegmentDist(Lx, Ly, -Rad * 0.24f,  Rad * 0.40f,  Rad * 0.24f, Rad * 0.40f) - Rad * 0.068f });
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(MinD) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 14u)
                    {
                        const float BoxD = EvaluateRoundedBoxSdf(Lx, Ly, Rad * 0.74f, Rad * 0.74f, Rad * 0.28f);
                        const float Bars = std::min({
                            EvaluateSegmentDist(Lx, Ly, -Rad * 0.30f,  Rad * 0.04f, -Rad * 0.30f, Rad * 0.34f) - Rad * 0.072f,
                            EvaluateSegmentDist(Lx, Ly,  0.0f,        -Rad * 0.28f,  0.0f,        Rad * 0.34f) - Rad * 0.072f,
                            EvaluateSegmentDist(Lx, Ly,  Rad * 0.30f, -Rad * 0.08f,  Rad * 0.30f, Rad * 0.34f) - Rad * 0.072f });
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(std::max(BoxD, -Bars)) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 15u)
                    {
                        const float Phx = Hx * 0.80f, Phy = Hy * 0.80f;
                        const float PillD = EvaluateRoundedBoxSdf(Lx, Ly, Phx, Phy, Phy);
                        const float PillM = Aa(PillD);
                        const float Glare = std::exp(-std::max(0.0f, PillD) * 0.16f) * 0.48f;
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
                        OutA = std::clamp(std::max(PillM, Glare), 0.0f, 1.0f) * E.PrimaryRgba[3];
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
                        const float Seg0 = EvaluateSegmentDist(Lx, Ly, 0.0f, 0.0f, 0.0f, -Rad * 0.84f);
                        const float Seg1 = EvaluateSegmentDist(Lx, Ly, 0.0f, 0.0f, std::sin(SweepRad) * Rad * 0.84f, -std::cos(SweepRad) * Rad * 0.84f);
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
                        const float RelMid = WrapAngleRad(std::atan2(Ly, Lx) - (StartA + 0.5f * SweepA));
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
                            EvaluateSegmentDist(Lx, Ly, 0.0f, 0.0f, 0.0f, CubeR) - Sw,
                            EvaluateSegmentDist(Lx, Ly, 0.0f, 0.0f, -Apoth, -0.5f * CubeR) - Sw,
                            EvaluateSegmentDist(Lx, Ly, 0.0f, 0.0f,  Apoth, -0.5f * CubeR) - Sw,
                            EvaluateSegmentDist(Lx, Ly, -0.48f * Apoth, -0.74f * CubeR, 0.48f * Apoth, -0.24f * CubeR) - Sw * 0.88f,
                            EvaluateSegmentDist(Lx, Ly,  0.48f * Apoth, -0.24f * CubeR, 0.48f * Apoth,  0.02f * CubeR) - Sw * 0.85f });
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
                                EvaluateRoundedBoxSdf(Lx, Ly - Rad * 0.38f, Rad * 0.88f, Rad * 0.50f, Rad * 0.22f));
                            const float LipD  = EvaluateRoundedBoxSdf(Lx, Ly + Rad * 0.21f, Rad * 0.62f, Rad * 0.028f, Rad * 0.028f);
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
                            EvaluateSegmentDist(Lx, Ly, -Rad * 0.62f, -Rad * 0.08f, Rad * 0.20f, Rad * 0.74f) - Rad * 0.045f,
                            EvaluateSegmentDist(Lx, Ly, -Rad * 0.72f,  Rad * 0.06f, Rad * 0.08f, Rad * 0.84f) - Rad * 0.042f,
                            EvaluateSegmentDist(Lx, Ly,  Rad * 0.46f, -Rad * 0.14f, Rad * 0.46f, Rad * 0.54f) - Rad * 0.038f }));
                        const float BodyM = Aa(std::min({
                            EvaluateSegmentDist(Lx, Ly, -Rad * 0.10f, -Rad * 0.30f,  Rad * 0.22f, -Rad * 0.16f) - Rad * 0.095f,
                            EvaluateSegmentDist(Lx, Ly, -Rad * 0.06f, -Rad * 0.20f, -Rad * 0.18f,  Rad * 0.24f) - Rad * 0.075f,
                            EvaluateSegmentDist(Lx, Ly, -Rad * 0.18f,  Rad * 0.24f,  Rad * 0.02f,  Rad * 0.46f) - Rad * 0.068f,
                            EvaluateSegmentDist(Lx, Ly,  Rad * 0.12f, -Rad * 0.24f,  Rad * 0.46f, -Rad * 0.14f) - Rad * 0.055f,
                            EvaluateSegmentDist(Lx, Ly, -Rad * 0.10f, -Rad * 0.32f, -Rad * 0.44f, -Rad * 0.34f) - Rad * 0.050f,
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

                        const float Cr = 0.24f * InBowl + Lerp(0.68f, 1.00f, CoreG) * CoreG * 0.92f;
                        const float Cg = 0.03f * InBowl + Lerp(0.10f, 0.38f, CoreG) * CoreG * 0.92f;
                        const float Cb = 0.06f * InBowl + Lerp(0.18f, 0.48f, CoreG) * CoreG * 0.92f;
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
                        const float TriD  = EvaluateEqTriangleUpSdf(Tx, Ty, Rad * 0.68f) - Rad * 0.13f;
                        const float BangD = std::min(
                            EvaluateSegmentDist(Tx, Ty, 0.0f, -Rad * 0.30f, 0.0f, Rad * 0.06f) - Rad * 0.068f,
                            std::hypot(Tx, Ty - Rad * 0.26f) - Rad * 0.074f);
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(std::max(TriD, -BangD)) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 26u)
                    {
                        const float CircD = std::hypot(Lx, Ly) - Rad * 0.86f;
                        const float ArrD  = std::min({
                            EvaluateSegmentDist(Lx, Ly, 0.0f, -Rad * 0.42f,  0.0f,       Rad * 0.44f) - Rad * 0.105f,
                            EvaluateSegmentDist(Lx, Ly, 0.0f, -Rad * 0.44f, -Rad * 0.36f, -Rad * 0.06f) - Rad * 0.105f,
                            EvaluateSegmentDist(Lx, Ly, 0.0f, -Rad * 0.44f,  Rad * 0.36f, -Rad * 0.06f) - Rad * 0.105f });
                        OutR = E.PrimaryRgba[0]; OutG = E.PrimaryRgba[1]; OutB = E.PrimaryRgba[2];
                        OutA = Aa(std::max(CircD, -ArrD)) * E.PrimaryRgba[3];
                    }
                    else if (Variant == 27u)
                    {
                        const float CornerR  = (ParamC > 0.5f) ? ParamC : (std::min(Hx, Hy) * 0.24f);
                        const float CardSd   = EvaluateRoundedBoxSdf(Lx, Ly, Hx, Hy, CornerR);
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
                            const float BoltSd   = EvaluateCroppedLightningBoltSdf(Lx, Ly, Hx, Hy);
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
                        const uint32_t CategoryIdx = static_cast<uint32_t>(std::clamp(std::round(ParamB), 0.0f, 24.0f));
                        const float    ScalePx     = std::max(Rad * 0.62f, 1.0f);
                        const float    SdPx        = EvaluateTelltalePictogramSdf(CategoryIdx, Lx / ScalePx, Ly / ScalePx, ParamC) * ScalePx;
                        const float    CoreM       = Aa(SdPx);
                        const float    GlowInt     = std::clamp(ParamA, 0.0f, 1.30f);
                        const float    Qt          = std::clamp((0.98f - std::hypot(Lx, Ly) / std::max(Rad, 1.0f)) / 0.64f, 0.0f, 1.0f);
                        const float    QuadAtt     = Qt * Qt * (3.0f - 2.0f * Qt);
                        const float    GlareA      = std::exp(-std::max(SdPx, 0.0f) / std::max(Rad * 0.25f, 1.0f)) * 0.70f * GlowInt * QuadAtt;
                        const float    HotMix      = CoreM * std::clamp(GlowInt, 0.0f, 1.0f) * 0.30f;
                        OutR = Lerp(E.PrimaryRgba[0], 1.00f, HotMix);
                        OutG = Lerp(E.PrimaryRgba[1], 0.98f, HotMix);
                        OutB = Lerp(E.PrimaryRgba[2], 0.94f, HotMix);
                        OutA = std::clamp(std::max(CoreM, GlareA), 0.0f, 1.0f) * E.PrimaryRgba[3];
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
}

} // namespace

void RasterizeInstrumentPrimitiveBufferPacked(
    const InstrumentRasterTargetSpec& Spec,
    uint32_t*                         OutPackedRgba8,
    std::vector<float>*               ScratchAccum)
{
    if (!Spec.Buffer || !OutPackedRgba8) return;
    const uint32_t W = Spec.Buffer->QueryWidthPx();
    const uint32_t H = Spec.Buffer->QueryHeightPx();
    const std::size_t PixelCount = static_cast<std::size_t>(W) * static_cast<std::size_t>(H);
    if (PixelCount == 0u) return;

    thread_local std::vector<float> LocalScratch {};
    std::vector<float>& Accum = ScratchAccum ? *ScratchAccum : LocalScratch;
    RasterizeAccumFloatBuffer(Spec, Accum);

    for (std::size_t P = 0u; P < PixelCount; ++P)
    {
        const uint32_t R = static_cast<uint32_t>(std::lround(std::clamp(Accum[P * 4u + 0u], 0.0f, 1.0f) * 255.0f));
        const uint32_t G = static_cast<uint32_t>(std::lround(std::clamp(Accum[P * 4u + 1u], 0.0f, 1.0f) * 255.0f));
        const uint32_t B = static_cast<uint32_t>(std::lround(std::clamp(Accum[P * 4u + 2u], 0.0f, 1.0f) * 255.0f));
        const uint32_t A = static_cast<uint32_t>(std::lround(std::clamp(Accum[P * 4u + 3u], 0.0f, 1.0f) * 255.0f));
        OutPackedRgba8[P] = R | (G << 8u) | (B << 16u) | (A << 24u);
    }
}

void RasterizeInstrumentPrimitiveBufferRgba8(
    const InstrumentRasterTargetSpec& Spec,
    std::vector<uint8_t>&             OutRgba8,
    std::vector<float>*               ScratchAccum)
{
    if (!Spec.Buffer) return;
    const uint32_t W = Spec.Buffer->QueryWidthPx();
    const uint32_t H = Spec.Buffer->QueryHeightPx();
    const std::size_t ByteCount = static_cast<std::size_t>(W) * static_cast<std::size_t>(H) * 4u;
    OutRgba8.resize(ByteCount);
    if (ByteCount == 0u) return;

    thread_local std::vector<float> LocalScratch {};
    std::vector<float>& Accum = ScratchAccum ? *ScratchAccum : LocalScratch;
    RasterizeAccumFloatBuffer(Spec, Accum);

    for (std::size_t Idx = 0u; Idx < ByteCount; ++Idx)
    {
        OutRgba8[Idx] = static_cast<uint8_t>(std::lround(std::clamp(Accum[Idx], 0.0f, 1.0f) * 255.0f));
    }
}

} // namespace Frontier::Components::Instrumentation
