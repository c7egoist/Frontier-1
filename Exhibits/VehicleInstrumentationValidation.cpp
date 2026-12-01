/*============================================================================================================================================
                                                VEHICLEINSTRUMENTATIONVALIDATION.CPP
============================================================================================================================================*/
// 🧩 Deterministic C++20 validation, 1000-tick latency benchmark & exact .slang SDF/MSDF reference PNG emitter for Vehicle Instrumentation

#include "Engine/Components/Instrumentation/CenterConsoleHmiEncoder.h"
#include "Engine/Components/Instrumentation/InstrumentClusterEncoder.h"
#include "Engine/Components/Instrumentation/ModularGaugeComponents.h"
#include "Engine/Components/Instrumentation/WindshieldOpticalHudEncoder.h"
#include "Engine/GeometricRaster/Instrumentation/CockpitSurfaceRegister.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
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

void RasterizePrimitiveStreamReference(
    const InstrumentPrimitiveBuffer& Buffer,
    const ProceduralTypefaceSheet&   Typeface,
    std::span<const uint8_t>         WaveformTexels,
    const RgbaColor&                 BackdropClear,
    std::vector<uint8_t>&            OutRgba8)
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
                    const float Sd      = RoundedBoxSdf(Lx, Ly, Hx, Hy, E.ShapeParameters0[2]);
                    const float OuterOp = std::clamp(0.5f - Sd, 0.0f, 1.0f);
                    float GradT = 0.0f;
                    if (E.ShapeParameters1[0] > 0.5f && E.ShapeParameters1[0] < 1.5f)
                        GradT = std::clamp((Ly + Hy) / std::max(2.0f * Hy, 1.0f), 0.0f, 1.0f);
                    else if (E.ShapeParameters1[0] >= 2.5f)
                        GradT = std::clamp(std::hypot(Lx / std::max(Hx, 1.0f), Ly / std::max(Hy, 1.0f)), 0.0f, 1.0f);

                    float Fr = E.PrimaryRgba[0] + (E.SecondaryRgba[0] - E.PrimaryRgba[0]) * GradT;
                    float Fg = E.PrimaryRgba[1] + (E.SecondaryRgba[1] - E.PrimaryRgba[1]) * GradT;
                    float Fb = E.PrimaryRgba[2] + (E.SecondaryRgba[2] - E.PrimaryRgba[2]) * GradT;
                    float Fa = E.PrimaryRgba[3] + (E.SecondaryRgba[3] - E.PrimaryRgba[3]) * GradT;
                    if (E.ShapeParameters0[3] > 0.05f)
                    {
                        const float Bm = std::clamp(0.5f + (Sd + E.ShapeParameters0[3]), 0.0f, 1.0f);
                        Fr = E.PrimaryRgba[0] + (E.SecondaryRgba[0] - E.PrimaryRgba[0]) * Bm;
                        Fg = E.PrimaryRgba[1] + (E.SecondaryRgba[1] - E.PrimaryRgba[1]) * Bm;
                        Fb = E.PrimaryRgba[2] + (E.SecondaryRgba[2] - E.PrimaryRgba[2]) * Bm;
                        Fa = E.PrimaryRgba[3] + (E.SecondaryRgba[3] - E.PrimaryRgba[3]) * Bm;
                    }
                    const float Halo = (E.ShapeParameters1[1] > 0.25f && Sd > 0.0f)
                        ? std::exp(-Sd / std::max(E.ShapeParameters1[1] * 0.45f, 0.5f)) * 0.35f * E.PrimaryRgba[3]
                        : 0.0f;
                    OutA = std::clamp(Fa * OuterOp + Halo, 0.0f, 1.0f);
                    OutR = Fr; OutG = Fg; OutB = Fb;
                }
                else if (Cat == 1u)
                {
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
                        Sd = std::min(
                            SegmentDist(Lx, Ly, std::cos(Ea) * InR, std::sin(Ea) * InR, std::cos(Ea) * OutRad, std::sin(Ea) * OutRad),
                            SegmentDist(Lx, Ly, std::cos(Eb) * InR, std::sin(Eb) * InR, std::cos(Eb) * OutRad, std::sin(Eb) * OutRad)) - 0.5f;
                    }
                    const float Core = std::clamp(0.5f - Sd, 0.0f, 1.0f);
                    const float Halo = (E.ShapeParameters1[2] > 0.25f && Sd > 0.0f)
                        ? std::exp(-Sd / std::max(E.ShapeParameters1[2] * 0.42f, 0.5f)) * 0.38f
                        : 0.0f;
                    OutR = E.PrimaryRgba[0] + (E.SecondaryRgba[0] - E.PrimaryRgba[0]) * Prog;
                    OutG = E.PrimaryRgba[1] + (E.SecondaryRgba[1] - E.PrimaryRgba[1]) * Prog;
                    OutB = E.PrimaryRgba[2] + (E.SecondaryRgba[2] - E.PrimaryRgba[2]) * Prog;
                    const float BaseA = E.PrimaryRgba[3] + (E.SecondaryRgba[3] - E.PrimaryRgba[3]) * Prog;
                    OutA = std::clamp(BaseA * Core + Halo * BaseA, 0.0f, 1.0f);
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
                        SheetTexels, ProceduralTypefaceSheet::SheetWidthPx, ProceduralTypefaceSheet::SheetHeightPx, Su, Sv);
                    const float ScaleRatio = (2.0f * Hx) / 36.0f;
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
                    const float Sd = RoundedBoxSdf(Lx, Ly, Hx, Hy, E.ShapeParameters0[2]);
                    const float Nu = std::clamp((Lx + Hx) / std::max(2.0f * Hx, 1.0f), 0.0f, 1.0f);
                    const float Nv = std::clamp((Ly + Hy) / std::max(2.0f * Hy, 1.0f), 0.0f, 1.0f);
                    const bool Sky = (Nv < 0.44f);
                    OutR = Sky ? (0.12f + 0.16f * Nv) : (0.14f + 0.05f * std::sin(Nu * 40.0f));
                    OutG = Sky ? (0.20f + 0.22f * Nv) : (0.16f + 0.05f * std::sin(Nu * 40.0f));
                    OutB = Sky ? (0.34f + 0.24f * Nv) : (0.19f + 0.05f * std::sin(Nu * 40.0f));
                    OutA = std::clamp(0.5f - Sd, 0.0f, 1.0f);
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

    // Verify touching Left Rail Climate button switches HMI page cleanly
    const HmiTouchCommand ClimateBtn = HmiEncoder.ResolveTouchCommand(100.0f / 1280.0f, 276.0f / 720.0f);
    CenterConsoleHmiEncoder::ApplyTouchCommand(ClimateBtn, Config);
    if (Config.ActivePage != HmiPageCategory::CabinClimate)
    {
        std::cerr << "[FAIL] HMI touch command routing did not activate CabinClimate page.\n";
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

    // Render 2: Cluster Theme 0 (Chrono Dual-Dial)
    Config.ClusterTheme = ClusterDesignTheme::ChronoDualDial;
    ClusterEncoder.EncodeSurface(ClusterBuffer, Typeface, Reading, Config);
    RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
    if (!WriteUncompressedRgbaPng(OutDir / "ClusterChronoDialRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
    {
        return 1;
    }

    // Render 3: Cluster Theme 1 (GT Horizontal Ribbon Tach)
    Config.ClusterTheme = ClusterDesignTheme::HorizontalRibbonTach;
    Config.DriveProfile = VehicleDriveProfile::Track;
    ClusterEncoder.EncodeSurface(ClusterBuffer, Typeface, Reading, Config);
    RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
    if (!WriteUncompressedRgbaPng(OutDir / "ClusterRibbonTachRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
    {
        return 1;
    }

    // Render 4: Cluster Theme 2 (Minimalist Performance Halo)
    Config.ClusterTheme = ClusterDesignTheme::MinimalistPerformanceHalo;
    Config.DriveProfile = VehicleDriveProfile::Comfort;
    ClusterEncoder.EncodeSurface(ClusterBuffer, Typeface, Reading, Config);
    RasterizePrimitiveStreamReference(ClusterBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
    if (!WriteUncompressedRgbaPng(OutDir / "ClusterHaloDialRender.png", ClusterBuffer.QueryWidthPx(), ClusterBuffer.QueryHeightPx(), RgbaOut))
    {
        return 1;
    }

    // Render 5: Center-Console HMI Tablet (Vehicle Dynamics + Dyno + Chassis Thermal Page)
    Config.ActivePage   = HmiPageCategory::VehicleDynamics;
    Config.DriveProfile = VehicleDriveProfile::Sport;
    HmiEncoder.EncodeSurface(HmiBuffer, Typeface, Reading, Config);
    RasterizePrimitiveStreamReference(HmiBuffer, Typeface, HmiEncoder.InspectWaveformTexelsRgba8(), { 0.02f, 0.025f, 0.03f, 1.0f }, RgbaOut);
    if (!WriteUncompressedRgbaPng(OutDir / "CenterConsoleHmiPagesRender.png", HmiBuffer.QueryWidthPx(), HmiBuffer.QueryHeightPx(), RgbaOut))
    {
        return 1;
    }

    std::cout << "[PASS] Emitted 5 deterministic PNG renders in " << OutDir.string() << "\n";
    return 0;
}
