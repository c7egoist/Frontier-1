/*============================================================================================================================================
                                                        TOROIDALSURFELCLIPMAP.CPP
============================================================================================================================================*/
// Adaptive (Nanite-style) Surfel Residency over a camera-centered 6-level 32^3 Toroidal Clipmap (1:1 HTML port).

#include "Engine/GeometricRaster/SurfelGi/ToroidalSurfelClipmap.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace Frontier::GeometricRaster
{
namespace
{

constexpr float    kRegistrationInflate     = 1.12f;
constexpr double   kRecenterHysteresisCells = 5.0; // 2.0m hysteresis at L0 (11 cells headroom in 32^3 clipmap) -> far fewer recenter spikes!
constexpr float    kLodErrorTolerance       = 1.04f;
constexpr float    kRefineSampleCap         = 6.0f;
constexpr float    kMergeSampleCap          = 20.0f;
constexpr uint32_t kKindRefine              = 1u;
constexpr uint32_t kKindMerge               = 2u;

[[nodiscard]] inline float PackSurfelMetaF32(uint32_t MatSlot, uint32_t LodLevel, uint32_t InstanceIdx) noexcept
{
    const uint32_t Word = (MatSlot & 0x0FFFu) | ((LodLevel & 0xFu) << 12u) | ((InstanceIdx & 0xFFFFu) << 16u);
    return std::bit_cast<float>(Word);
}

[[nodiscard]] inline bool PoseChanged(const SurfelInstancePose& A, const SurfelInstancePose& B) noexcept
{
    return A.Visible != B.Visible ||
           std::abs(A.WorldTranslation.X - B.WorldTranslation.X) > 1.0e-5f ||
           std::abs(A.WorldTranslation.Y - B.WorldTranslation.Y) > 1.0e-5f ||
           std::abs(A.WorldTranslation.Z - B.WorldTranslation.Z) > 1.0e-5f ||
           std::abs(A.Scale.X - B.Scale.X) > 1.0e-5f ||
           std::abs(A.Scale.Y - B.Scale.Y) > 1.0e-5f ||
           std::abs(A.Scale.Z - B.Scale.Z) > 1.0e-5f ||
           std::abs(A.YawRadians - B.YawRadians) > 1.0e-5f ||
           std::abs(A.EulerDegrees.X - B.EulerDegrees.X) > 1.0e-4f ||
           std::abs(A.EulerDegrees.Y - B.EulerDegrees.Y) > 1.0e-4f ||
           std::abs(A.EulerDegrees.Z - B.EulerDegrees.Z) > 1.0e-4f ||
           A.DefaultMatSlot != B.DefaultMatSlot;
}

} // namespace

void AdaptiveSurfelField::Initialize(
    std::vector<SurfelForestEntry>                Entries,
    const MaterialSpace::CompactMaterialRegister& Materials,
    uint32_t                                      PoolCapacity)
{
    (void)Materials;
    Capacity = std::max<uint32_t>(1024u, PoolCapacity);
    GeometryF32.assign(static_cast<std::size_t>(Capacity) * 12u, 0.0f);
    SlotForest.assign(Capacity, -1);
    SlotNode.assign(Capacity, 0);
    SlotRing.assign(Capacity, -1);
    SlotLvMin.assign(Capacity, -1);
    SlotLvMax.assign(Capacity, -2);
    HighWater     = 0u;
    ResidentCount = 0u;
    FreeList.clear();
    PendingFree.clear();

    Forests.clear();
    Forests.reserve(Entries.size());
    for (auto& E : Entries)
    {
        if (!E.Forest || E.Forest->NodeCount == 0u) continue;
        ForestState Fs {};
        Fs.Forest     = std::move(E.Forest);
        Fs.Pose       = E.Pose;
        Fs.LastPose   = E.Pose;
        Fs.ErrorScale = std::max(0.05f, E.ErrorScale);
        Fs.IsDynamic  = E.IsDynamic;
        Fs.SlotOf.assign(Fs.Forest->NodeCount, -1);
        Fs.SelEpoch.assign(Fs.Forest->NodeCount, 0u);
        Forests.push_back(std::move(Fs));
    }

    for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
    {
        const double Pow2 = static_cast<double>(1u << L);
        CellSize[L]        = static_cast<double>(kSurfelClipmapBaseCellSizeM) * Pow2;
        InvCellSize[L]     = 1.0 / CellSize[L];
        RingSpacing[L]     = static_cast<double>(kSurfelBaseRingSpacingM) * Pow2;
        LevelCounts[L].assign(kSurfelClipmapCellsPerLevel, 0u);
        LevelHeaders[L].assign(kSurfelClipmapCellsPerLevel * 2u, 0u);
        LevelIndices[L].resize(4096u, 0u);
        LevelEntryCount[L] = 0u;
        LevelCapacity[L]   = 0u;
        LevelPoolOffset[L] = 0u;
        StaticLevelCounts[L].assign(kSurfelClipmapCellsPerLevel, 0u);
        StaticPairCell[L].clear();
        StaticPairSlot[L].clear();
        PrevDynPairCell[L].clear();
        PrevDynPairSlot[L].clear();
        StaticLevelCacheValid[L] = false;
        DynLevelCacheValid[L]    = false;
    }
    Centers.fill(0);
    Origins.fill(0);
    CentersValid = false;
    PackedGridWords.clear();
    WriteHead.assign(kSurfelClipmapCellsPerLevel, 0u);
    PairCell.reserve(1u << 17u);
    PairSlot.reserve(1u << 17u);
    ScratchSelectStack.reserve(512u);

    Epoch         = 1u;
    LastLodDetail = -1.0f;
    AutoLodScale  = 1.0f;
    GeomDirtyMin  = 0x7FFFFFFF;
    GeomDirtyMax  = -1;
}

uint32_t AdaptiveSurfelField::UpdateCenters(Mathematics::Axis3D Cam, bool Force) noexcept
{
    uint32_t ShiftedMask = 0u;
    const double CamArr[3] = { Cam.X, Cam.Y, Cam.Z };
    for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
    {
        const double Inv = InvCellSize[L];
        bool Moved = false;
        for (uint32_t A = 0u; A < 3u; ++A)
        {
            const double   U   = CamArr[A] * Inv;
            const uint32_t Idx = L * 3u + A;
            if (Force || !CentersValid || std::abs(U - (static_cast<double>(Centers[Idx]) + 0.5)) > kRecenterHysteresisCells)
            {
                const int32_t Nc = static_cast<int32_t>(std::floor(U));
                if (Nc != Centers[Idx] || !CentersValid)
                {
                    Centers[Idx] = Nc;
                    Moved = true;
                }
            }
        }
        if (Moved)
        {
            ShiftedMask |= (1u << L);
            for (uint32_t A = 0u; A < 3u; ++A)
            {
                Origins[L * 3u + A] = Centers[L * 3u + A] - static_cast<int32_t>(kSurfelClipmapRes >> 1u);
            }
        }
    }
    CentersValid = true;
    return ShiftedMask;
}

int32_t AdaptiveSurfelField::RingOfPoint(float X, float Y, float Z) const noexcept
{
    for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
    {
        const double   Inv = InvCellSize[L];
        const uint32_t O   = L * 3u;
        const int32_t  Cx  = static_cast<int32_t>(std::floor(static_cast<double>(X) * Inv)) - Origins[O + 0u];
        if (Cx < 0 || Cx >= static_cast<int32_t>(kSurfelClipmapRes)) continue;
        const int32_t  Cy  = static_cast<int32_t>(std::floor(static_cast<double>(Y) * Inv)) - Origins[O + 1u];
        if (Cy < 0 || Cy >= static_cast<int32_t>(kSurfelClipmapRes)) continue;
        const int32_t  Cz  = static_cast<int32_t>(std::floor(static_cast<double>(Z) * Inv)) - Origins[O + 2u];
        if (Cz < 0 || Cz >= static_cast<int32_t>(kSurfelClipmapRes)) continue;
        return static_cast<int32_t>(L);
    }
    return -1;
}

bool AdaptiveSurfelField::SphereTouchesOuterWindow(float X, float Y, float Z, float R) const noexcept
{
    const uint32_t L  = kSurfelClipmapLevels - 1u;
    const double   Cs = CellSize[L];
    const double   V[3] = { X, Y, Z };
    for (uint32_t A = 0u; A < 3u; ++A)
    {
        const double Lo = static_cast<double>(Origins[L * 3u + A]) * Cs;
        const double Hi = Lo + static_cast<double>(kSurfelClipmapRes) * Cs;
        if (V[A] + static_cast<double>(R) < Lo || V[A] - static_cast<double>(R) > Hi) return false;
    }
    return true;
}

double AdaptiveSurfelField::SphereBoxDist2(float X, float Y, float Z, uint32_t L) const noexcept
{
    const double   Cs   = CellSize[L];
    const uint32_t O    = L * 3u;
    const double   V[3] = { X, Y, Z };
    double D2 = 0.0;
    for (uint32_t A = 0u; A < 3u; ++A)
    {
        const double Lo = static_cast<double>(Origins[O + A]) * Cs;
        const double Hi = Lo + static_cast<double>(kSurfelClipmapRes) * Cs;
        const double D  = (V[A] < Lo) ? (Lo - V[A]) : ((V[A] > Hi) ? (V[A] - Hi) : 0.0);
        D2 += D * D;
    }
    return D2;
}

bool AdaptiveSurfelField::SphereInsideWindow(float X, float Y, float Z, float R, uint32_t L) const noexcept
{
    const double   Cs   = CellSize[L];
    const uint32_t O    = L * 3u;
    const double   V[3] = { X, Y, Z };
    for (uint32_t A = 0u; A < 3u; ++A)
    {
        const double Lo = static_cast<double>(Origins[O + A]) * Cs;
        const double Hi = Lo + static_cast<double>(kSurfelClipmapRes) * Cs;
        if (V[A] - static_cast<double>(R) < Lo || V[A] + static_cast<double>(R) > Hi) return false;
    }
    return true;
}

void AdaptiveSurfelField::NodeWorldTransform(
    const ForestState& Fs, int32_t NodeIdx, float OutPos[3], float OutNorm[3], float& OutMaxScale) const noexcept
{
    const auto&    F   = *Fs.Forest;
    const uint32_t N   = static_cast<uint32_t>(NodeIdx);
    const auto&    P   = Fs.Pose;
    const float    Sx  = P.Scale.X;
    const float    Sy  = P.Scale.Y;
    const float    Sz  = P.Scale.Z;

    Mathematics::Axis3D Bx {}, By {}, Bz {};
    Mathematics::EvaluateEulerZyxBasisDegrees(P.EulerDegrees, Bx, By, Bz);

    const float Lx = F.Px[N] * Sx;
    const float Ly = F.Py[N] * Sy;
    const float Lz = F.Pz[N] * Sz;

    OutPos[0] = P.WorldTranslation.X + Bx.X * Lx + By.X * Ly + Bz.X * Lz;
    OutPos[1] = P.WorldTranslation.Y + Bx.Y * Lx + By.Y * Ly + Bz.Y * Lz;
    OutPos[2] = P.WorldTranslation.Z + Bx.Z * Lx + By.Z * Ly + Bz.Z * Lz;

    const float InvSx = (std::abs(Sx) > 1.0e-5f) ? (1.0f / Sx) : 1.0f;
    const float InvSy = (std::abs(Sy) > 1.0e-5f) ? (1.0f / Sy) : 1.0f;
    const float InvSz = (std::abs(Sz) > 1.0e-5f) ? (1.0f / Sz) : 1.0f;
    const float Nlx   = F.Nx[N] * InvSx;
    const float Nly   = F.Ny[N] * InvSy;
    const float Nlz   = F.Nz[N] * InvSz;

    float Wnx = Bx.X * Nlx + By.X * Nly + Bz.X * Nlz;
    float Wny = Bx.Y * Nlx + By.Y * Nly + Bz.Y * Nlz;
    float Wnz = Bx.Z * Nlx + By.Z * Nly + Bz.Z * Nlz;
    const float Nl = std::sqrt(Wnx * Wnx + Wny * Wny + Wnz * Wnz);
    if (Nl > 1.0e-6f)
    {
        Wnx /= Nl; Wny /= Nl; Wnz /= Nl;
    }
    else
    {
        Wnx = 0.0f; Wny = 0.0f; Wnz = 1.0f;
    }
    OutNorm[0]  = Wnx;
    OutNorm[1]  = Wny;
    OutNorm[2]  = Wnz;
    OutMaxScale = std::max({ std::abs(Sx), std::abs(Sy), std::abs(Sz), 1.0e-4f });
}

void AdaptiveSurfelField::WriteSlotGeometry(
    uint32_t Slot, const ForestState& Fs, int32_t NodeIdx, const MaterialSpace::CompactMaterialRegister& Materials) noexcept
{
    const auto&    F = *Fs.Forest;
    const uint32_t N = static_cast<uint32_t>(NodeIdx);
    float WPos[3] {}, WNorm[3] {}, MaxScale = 1.0f;
    NodeWorldTransform(Fs, NodeIdx, WPos, WNorm, MaxScale);

    const uint16_t RawSlot = F.MatSlot[N];
    const uint16_t MatSlot = (RawSlot != 0u) ? RawSlot : Fs.Pose.DefaultMatSlot;

    float AlbR = 0.72f, AlbG = 0.72f, AlbB = 0.72f, Rough = 0.55f, Metal = 0.0f;
    if (MatSlot < Materials.QuerySlotCount())
    {
        const auto& M = Materials.InspectAuthoredMaterial(MatSlot);
        AlbR  = M.Diffuse.BaseColor.R * M.Diffuse.BaseWeight;
        AlbG  = M.Diffuse.BaseColor.G * M.Diffuse.BaseWeight;
        AlbB  = M.Diffuse.BaseColor.B * M.Diffuse.BaseWeight;
        Rough = M.Specular.Roughness;
        Metal = M.Specular.Metalness;
    }
    const float DiffScale = 1.0f - Metal * 0.92f;
    const std::size_t B   = static_cast<std::size_t>(Slot) * 12u;

    const float WorldRad = F.Radius[N] * MaxScale;
    const float RawBias  = (N < F.RayBiasError.size()) ? (F.RayBiasError[N] * MaxScale) : (0.008f + WorldRad * 0.030f);
    const float RayBias  = std::clamp(RawBias, 0.005f, std::min(0.11f, WorldRad * 0.30f + 0.015f));
    (void)Rough;

    GeometryF32[B + 0u]  = WPos[0];
    GeometryF32[B + 1u]  = WPos[1];
    GeometryF32[B + 2u]  = WPos[2];
    GeometryF32[B + 3u]  = WorldRad;
    GeometryF32[B + 4u]  = WNorm[0];
    GeometryF32[B + 5u]  = WNorm[1];
    GeometryF32[B + 6u]  = WNorm[2];
    GeometryF32[B + 7u]  = RayBias; // P2: Per-surfel ray-bias error (EA GIBS2)
    GeometryF32[B + 8u]  = AlbR * DiffScale;
    GeometryF32[B + 9u]  = AlbG * DiffScale;
    GeometryF32[B + 10u] = AlbB * DiffScale;
    GeometryF32[B + 11u] = PackSurfelMetaF32(MatSlot, F.Level[N], Fs.Pose.InstanceIdx);
    MarkGeomDirty(Slot);
}

void AdaptiveSurfelField::MarkGeomDirty(uint32_t Slot) noexcept
{
    const int32_t S = static_cast<int32_t>(Slot);
    if (S < GeomDirtyMin) GeomDirtyMin = S;
    if (S > GeomDirtyMax) GeomDirtyMax = S;
}

void AdaptiveSurfelField::RefreshAllGeometry(const MaterialSpace::CompactMaterialRegister& Materials)
{
    for (const auto& Fs : Forests)
    {
        for (int32_t N : Fs.Resident)
        {
            const int32_t S = Fs.SlotOf[static_cast<std::size_t>(N)];
            if (S >= 0)
            {
                WriteSlotGeometry(static_cast<uint32_t>(S), Fs, N, Materials);
            }
        }
    }
}

void AdaptiveSurfelField::SelectForest(ForestState& Fs, uint32_t EpochVal, float LodDetail, std::vector<int32_t>& OutSel)
{
    OutSel.clear();
    if (!Fs.Pose.Visible)
    {
        return;
    }
    const auto& F = *Fs.Forest;
    ScratchSelectStack.clear();
    for (int32_t I = static_cast<int32_t>(F.Roots.size()) - 1; I >= 0; --I)
    {
        ScratchSelectStack.push_back(F.Roots[static_cast<std::size_t>(I)]);
    }

    const auto& P        = Fs.Pose;
    const float Sx       = P.Scale.X;
    const float Sy       = P.Scale.Y;
    const float Sz       = P.Scale.Z;
    Mathematics::Axis3D Bx {}, By {}, Bz {};
    Mathematics::EvaluateEulerZyxBasisDegrees(P.EulerDegrees, Bx, By, Bz);
    const float MaxScale = std::max({ std::abs(Sx), std::abs(Sy), std::abs(Sz), 1.0e-4f });
    const float Tx       = P.WorldTranslation.X;
    const float Ty       = P.WorldTranslation.Y;
    const float Tz       = P.WorldTranslation.Z;

    const float InvDetail = (kLodErrorTolerance / std::max(0.05f, LodDetail)) * Fs.ErrorScale;

    while (!ScratchSelectStack.empty())
    {
        const int32_t  N  = ScratchSelectStack.back();
        ScratchSelectStack.pop_back();
        const uint32_t Nu = static_cast<uint32_t>(N);

        const float Lx = F.Px[Nu] * Sx;
        const float Ly = F.Py[Nu] * Sy;
        const float Lz = F.Pz[Nu] * Sz;
        const float Wx = Tx + Bx.X * Lx + By.X * Ly + Bz.X * Lz;
        const float Wy = Ty + Bx.Y * Lx + By.Y * Ly + Bz.Y * Lz;
        const float Wz = Tz + Bx.Z * Lx + By.Z * Ly + Bz.Z * Lz;

        int32_t Ring = RingOfPoint(Wx, Wy, Wz);
        if (Ring < 0)
        {
            if (!SphereTouchesOuterWindow(Wx, Wy, Wz, F.Bound[Nu] * MaxScale))
            {
                continue;
            }
            Ring = static_cast<int32_t>(kSurfelClipmapLevels - 1u);
        }

        const float    Allowed = static_cast<float>(RingSpacing[static_cast<std::size_t>(Ring)]) * InvDetail;
        const uint16_t Cc      = F.ChildCount[Nu];
        if (Cc == 0u || F.Error[Nu] * MaxScale <= Allowed)
        {
            OutSel.push_back(N);
            Fs.SelEpoch[Nu] = EpochVal;
        }
        else
        {
            const int32_t Fc = F.FirstChild[Nu];
            for (int32_t C = Fc + static_cast<int32_t>(Cc) - 1; C >= Fc; --C)
            {
                ScratchSelectStack.push_back(C);
            }
        }
    }
}

void AdaptiveSurfelField::FindTransferSources(const ForestState& Fs, int32_t NodeIdx, TransferSourceInfo& OutInfo)
{
    const auto& F = *Fs.Forest;
    // 1. Refinement: nearest previously-resident ancestor
    int32_t A = F.Parent[static_cast<std::size_t>(NodeIdx)];
    while (A >= 0)
    {
        const int32_t S = Fs.SlotOf[static_cast<std::size_t>(A)];
        if (S >= 0)
        {
            OutInfo.Kind      = kKindRefine;
            OutInfo.Count     = 1u;
            OutInfo.Src[0]    = static_cast<uint32_t>(S);
            OutInfo.Weight[0] = 1.0f;
            return;
        }
        A = F.Parent[static_cast<std::size_t>(A)];
    }

    // 2. Coarsening: area-weighted average of previously-resident descendants (zero per-node heap allocs!)
    ScratchTransferFound.clear();
    ScratchTransferQueue.clear();
    auto& Found = ScratchTransferFound;
    auto& Queue = ScratchTransferQueue;
    const int32_t  Fc0 = F.FirstChild[static_cast<std::size_t>(NodeIdx)];
    const uint16_t Cc0 = F.ChildCount[static_cast<std::size_t>(NodeIdx)];
    for (uint16_t C = 0u; C < Cc0; ++C) Queue.push_back(Fc0 + static_cast<int32_t>(C));

    std::size_t Head = 0u;
    while (Head < Queue.size() && Head < 1024u)
    {
        const int32_t C = Queue[Head++];
        const int32_t S = Fs.SlotOf[static_cast<std::size_t>(C)];
        if (S >= 0)
        {
            Found.push_back(C);
        }
        else
        {
            const int32_t  Fc = F.FirstChild[static_cast<std::size_t>(C)];
            const uint16_t Cc = F.ChildCount[static_cast<std::size_t>(C)];
            for (uint16_t K = 0u; K < Cc; ++K) Queue.push_back(Fc + static_cast<int32_t>(K));
        }
    }

    if (Found.empty())
    {
        OutInfo.Kind  = 0u;
        OutInfo.Count = 0u;
        return;
    }

    const uint32_t TargetCnt = std::min<uint32_t>(kSurfelTransferMaxSources, static_cast<uint32_t>(Found.size()));
    const float    Step      = static_cast<float>(Found.size()) / static_cast<float>(TargetCnt);
    float WSum = 0.0f;
    for (uint32_t K = 0u; K < TargetCnt; ++K)
    {
        const std::size_t Idx = std::min<std::size_t>(Found.size() - 1u, static_cast<std::size_t>(static_cast<float>(K) * Step));
        const int32_t     C   = Found[Idx];
        OutInfo.Src[K]        = static_cast<uint32_t>(Fs.SlotOf[static_cast<std::size_t>(C)]);
        OutInfo.Weight[K]     = F.Area[static_cast<std::size_t>(C)];
        WSum += OutInfo.Weight[K];
    }
    const float InvW = 1.0f / std::max(1.0e-12f, WSum);
    for (uint32_t K = 0u; K < TargetCnt; ++K) OutInfo.Weight[K] *= InvW;
    OutInfo.Kind  = kKindMerge;
    OutInfo.Count = TargetCnt;
}

int32_t AdaptiveSurfelField::AllocSlot() noexcept
{
    if (!FreeList.empty())
    {
        const uint32_t S = FreeList.back();
        FreeList.pop_back();
        return static_cast<int32_t>(S);
    }
    if (HighWater < Capacity)
    {
        return static_cast<int32_t>(HighWater++);
    }
    return -1;
}

void AdaptiveSurfelField::ComputeSlotSpan(uint32_t Slot) noexcept
{
    const std::size_t B = static_cast<std::size_t>(Slot) * 12u;
    const float X = GeometryF32[B + 0u];
    const float Y = GeometryF32[B + 1u];
    const float Z = GeometryF32[B + 2u];
    const float R = GeometryF32[B + 3u] * kRegistrationInflate;
    const int32_t Ring = RingOfPoint(X, Y, Z);
    SlotRing[Slot] = static_cast<int8_t>(Ring);
    if (Ring < 0)
    {
        const uint32_t Outer   = kSurfelClipmapLevels - 1u;
        const bool     Touches = SphereBoxDist2(X, Y, Z, Outer) <= static_cast<double>(R) * static_cast<double>(R);
        SlotLvMin[Slot] = Touches ? static_cast<int8_t>(Outer) : -1;
        SlotLvMax[Slot] = Touches ? static_cast<int8_t>(Outer) : -2;
        return;
    }
    int32_t LvMin = Ring;
    while (LvMin > 0 && SphereBoxDist2(X, Y, Z, static_cast<uint32_t>(LvMin - 1)) <= static_cast<double>(R) * static_cast<double>(R))
    {
        --LvMin;
    }
    int32_t LvMax = Ring;
    while (LvMax + 1 < static_cast<int32_t>(kSurfelClipmapLevels) && !SphereInsideWindow(X, Y, Z, R, static_cast<uint32_t>(LvMax)))
    {
        ++LvMax;
    }
    SlotLvMin[Slot] = static_cast<int8_t>(LvMin);
    SlotLvMax[Slot] = static_cast<int8_t>(LvMax);
}

void AdaptiveSurfelField::SplatSlotIntoPairs(
    uint32_t Slot, uint32_t L, std::vector<uint32_t>& OutCell, std::vector<uint32_t>& OutSlot)
{
    const std::size_t B = static_cast<std::size_t>(Slot) * 12u;
    const double Px = GeometryF32[B + 0u];
    const double Py = GeometryF32[B + 1u];
    const double Pz = GeometryF32[B + 2u];
    const double R  = static_cast<double>(GeometryF32[B + 3u]) * static_cast<double>(kRegistrationInflate);
    if (R <= 0.0) return;
    const double Nx = GeometryF32[B + 4u];
    const double Ny = GeometryF32[B + 5u];
    const double Nz = GeometryF32[B + 6u];

    const double   Cs  = CellSize[L];
    const double   Inv = InvCellSize[L];
    const uint32_t O   = L * 3u;
    const int32_t  Ox  = Origins[O + 0u];
    const int32_t  Oy  = Origins[O + 1u];
    const int32_t  Oz  = Origins[O + 2u];

    const int32_t X0 = std::max(Ox, static_cast<int32_t>(std::floor((Px - R) * Inv)));
    const int32_t X1 = std::min(Ox + static_cast<int32_t>(kSurfelClipmapResMask), static_cast<int32_t>(std::floor((Px + R) * Inv)));
    const int32_t Y0 = std::max(Oy, static_cast<int32_t>(std::floor((Py - R) * Inv)));
    const int32_t Y1 = std::min(Oy + static_cast<int32_t>(kSurfelClipmapResMask), static_cast<int32_t>(std::floor((Py + R) * Inv)));
    const int32_t Z0 = std::max(Oz, static_cast<int32_t>(std::floor((Pz - R) * Inv)));
    const int32_t Z1 = std::min(Oz + static_cast<int32_t>(kSurfelClipmapResMask), static_cast<int32_t>(std::floor((Pz + R) * Inv)));
    if (X0 > X1 || Y0 > Y1 || Z0 > Z1) return;

    int32_t Ilx = 1, Ihx = 0, Ily = 1, Ihy = 0, Ilz = 1, Ihz = 0;
    if (L > 0u)
    {
        const uint32_t Io = (L - 1u) * 3u;
        Ilx = static_cast<int32_t>(std::ceil(static_cast<double>(Origins[Io + 0u]) * 0.5));
        Ihx = static_cast<int32_t>(std::floor(static_cast<double>(Origins[Io + 0u] + static_cast<int32_t>(kSurfelClipmapRes)) * 0.5));
        Ily = static_cast<int32_t>(std::ceil(static_cast<double>(Origins[Io + 1u]) * 0.5));
        Ihy = static_cast<int32_t>(std::floor(static_cast<double>(Origins[Io + 1u] + static_cast<int32_t>(kSurfelClipmapRes)) * 0.5));
        Ilz = static_cast<int32_t>(std::ceil(static_cast<double>(Origins[Io + 2u]) * 0.5));
        Ihz = static_cast<int32_t>(std::floor(static_cast<double>(Origins[Io + 2u] + static_cast<int32_t>(kSurfelClipmapRes)) * 0.5));
    }

    const float Hc       = 0.5f * static_cast<float>(Cs);
    const float CsF      = static_cast<float>(Cs);
    const float PxF      = static_cast<float>(Px);
    const float PyF      = static_cast<float>(Py);
    const float PzF      = static_cast<float>(Pz);
    const float NxF      = static_cast<float>(Nx);
    const float NyF      = static_cast<float>(Ny);
    const float NzF      = static_cast<float>(Nz);
    const float RSq      = static_cast<float>(R * R);
    const float SlabHalf = static_cast<float>(R) * (1.0f / 2.55f) + Hc * (std::abs(NxF) + std::abs(NyF) + std::abs(NzF)) + 0.02f;

    for (int32_t Z = Z0; Z <= Z1; ++Z)
    {
        const float    Dz      = (static_cast<float>(Z) + 0.5f) * CsF - PzF;
        const float    Ez      = std::max(0.0f, std::abs(Dz) - Hc);
        const bool     InsideZ = (Z >= Ilz && Z < Ihz);
        const uint32_t PzIdx   = (static_cast<uint32_t>(Z) & kSurfelClipmapResMask) * kSurfelClipmapRes;
        for (int32_t Y = Y0; Y <= Y1; ++Y)
        {
            const float Dy    = (static_cast<float>(Y) + 0.5f) * CsF - PyF;
            const float Ey    = std::max(0.0f, std::abs(Dy) - Hc);
            const float EyzSq = Ey * Ey + Ez * Ez;
            if (EyzSq > RSq) continue;
            const bool     InsideYZ = InsideZ && (Y >= Ily && Y < Ihy);
            const uint32_t PyzIdx   = (PzIdx + (static_cast<uint32_t>(Y) & kSurfelClipmapResMask)) * kSurfelClipmapRes;
            const float    PlaneYZ  = Dy * NyF + Dz * NzF;
            for (int32_t X = X0; X <= X1; ++X)
            {
                if (InsideYZ && X >= Ilx && X < Ihx) continue;
                const float Dx = (static_cast<float>(X) + 0.5f) * CsF - PxF;
                const float Ex = std::max(0.0f, std::abs(Dx) - Hc);
                if (Ex * Ex + EyzSq > RSq) continue;
                if (std::abs(Dx * NxF + PlaneYZ) > SlabHalf) continue;
                OutCell.push_back(PyzIdx + (static_cast<uint32_t>(X) & kSurfelClipmapResMask));
                OutSlot.push_back(Slot);
            }
        }
    }
}

bool AdaptiveSurfelField::RebuildLevel(
    uint32_t L, const std::vector<uint32_t>& CandDynamic, const std::vector<uint32_t>& CandStatic)
{
    // 1. Splat only dynamic surfels (typically 50..1,500 surfels, < 0.05 ms!)
    PairCell.clear();
    PairSlot.clear();
    for (uint32_t S : CandDynamic) SplatSlotIntoPairs(S, L, PairCell, PairSlot);

    // Exact delta short-circuit: if static cache is valid AND dynamic surfels occupy identical cells,
    // skip CSR rebuild + PackLevel + PCIe DMA upload completely (100% bit-for-bit identical!).
    if (StaticLevelCacheValid[L] && DynLevelCacheValid[L] &&
        PairCell.size() == PrevDynPairCell[L].size() &&
        (PairCell.empty() ||
         (std::memcmp(PairCell.data(), PrevDynPairCell[L].data(), PairCell.size() * sizeof(uint32_t)) == 0 &&
          std::memcmp(PairSlot.data(), PrevDynPairSlot[L].data(), PairSlot.size() * sizeof(uint32_t)) == 0)))
    {
        return false;
    }

    PrevDynPairCell[L]    = PairCell;
    PrevDynPairSlot[L]    = PairSlot;
    DynLevelCacheValid[L] = true;

    // 2. Rebuild cached static splats ONLY when static cache was invalidated (camera shift / init / static edit)
    auto& SC = StaticPairCell[L];
    auto& SS = StaticPairSlot[L];
    auto& SCounts = StaticLevelCounts[L];
    if (!StaticLevelCacheValid[L])
    {
        SC.clear();
        SS.clear();
        for (uint32_t S : CandStatic) SplatSlotIntoPairs(S, L, SC, SS);
        std::fill(SCounts.begin(), SCounts.end(), 0u);
        const std::size_t NS = SC.size();
        for (std::size_t I = 0u; I < NS; ++I) ++SCounts[SC[I]];
        StaticLevelCacheValid[L] = true;
    }

    // 3. Merge cached static counts + dynamic counts -> CSR prefix sum + scatter
    auto& Counts  = LevelCounts[L];
    auto& Headers = LevelHeaders[L];
    std::memcpy(Counts.data(), SCounts.data(), kSurfelClipmapCellsPerLevel * sizeof(uint32_t));
    const std::size_t ND = PairCell.size();
    for (std::size_t I = 0u; I < ND; ++I) ++Counts[PairCell[I]];

    uint32_t Running = 0u;
    for (uint32_t C = 0u; C < kSurfelClipmapCellsPerLevel; ++C)
    {
        Headers[C * 2u + 0u] = Running;
        Headers[C * 2u + 1u] = Counts[C];
        WriteHead[C]         = Running;
        Running += Counts[C];
    }
    if (Running > LevelIndices[L].size())
    {
        LevelIndices[L].resize(static_cast<std::size_t>(static_cast<double>(Running) * 1.3) + 1024u, 0u);
    }
    auto& Indices = LevelIndices[L];
    for (std::size_t I = 0u; I < ND; ++I)
    {
        Indices[WriteHead[PairCell[I]]++] = PairSlot[I];
    }
    const std::size_t NS = SC.size();
    for (std::size_t I = 0u; I < NS; ++I)
    {
        Indices[WriteHead[SC[I]]++] = SS[I];
    }
    LevelEntryCount[L] = Running;
    return true;
}

void AdaptiveSurfelField::PackLevel(uint32_t L)
{
    const auto&    Headers = LevelHeaders[L];
    const uint32_t HOff    = L * kSurfelClipmapCellsPerLevel * 2u;
    const uint32_t Base    = LevelPoolOffset[L];
    for (uint32_t C = 0u; C < kSurfelClipmapCellsPerLevel; ++C)
    {
        PackedGridWords[HOff + C * 2u + 0u] = Base + Headers[C * 2u + 0u];
        PackedGridWords[HOff + C * 2u + 1u] = Headers[C * 2u + 1u];
    }
    if (LevelEntryCount[L] > 0u)
    {
        std::copy(
            LevelIndices[L].begin(),
            LevelIndices[L].begin() + LevelEntryCount[L],
            PackedGridWords.begin() + kSurfelHeaderWordCount + Base);
    }
}

void AdaptiveSurfelField::RebuildDirtyLevels(
    uint32_t                            DirtyMask,
    uint32_t                            InvalidateStaticMask,
    std::vector<SurfelGridUploadSlice>& OutUploads)
{
    OutUploads.clear();
    if (DirtyMask == 0u) return;

    for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
    {
        ScratchCandDynamic[L].clear();
        ScratchCandStatic[L].clear();
        if (InvalidateStaticMask & (1u << L))
        {
            StaticLevelCacheValid[L] = false;
            DynLevelCacheValid[L]    = false;
        }
    }

    uint32_t NeedStaticScanMask = 0u;
    for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
    {
        if ((DirtyMask & (1u << L)) && !StaticLevelCacheValid[L])
        {
            NeedStaticScanMask |= (1u << L);
        }
    }

    if (NeedStaticScanMask != 0u)
    {
        // Full scan only when at least one dirty level needs its static splat cache rebuilt
        for (uint32_t S = 0u; S < HighWater; ++S)
        {
            const int32_t Fi = SlotForest[S];
            if (Fi < 0) continue;
            const bool   DynForest = Forests[static_cast<std::size_t>(Fi)].IsDynamic;
            const int8_t Hi        = SlotLvMax[S];
            for (int32_t L = std::max<int32_t>(0, SlotLvMin[S]); L <= static_cast<int32_t>(Hi); ++L)
            {
                const uint32_t Bit = 1u << static_cast<uint32_t>(L);
                if (DynForest)
                {
                    if (DirtyMask & Bit) ScratchCandDynamic[static_cast<std::size_t>(L)].push_back(S);
                }
                else
                {
                    if (NeedStaticScanMask & Bit) ScratchCandStatic[static_cast<std::size_t>(L)].push_back(S);
                }
            }
        }
    }
    else
    {
        // Fast drag path: iterate ONLY dynamic forests' resident slots (never touches 34k static slots!)
        for (const auto& Fs : Forests)
        {
            if (!Fs.IsDynamic) continue;
            for (int32_t N : Fs.Resident)
            {
                const int32_t SlotI = Fs.SlotOf[static_cast<std::size_t>(N)];
                if (SlotI < 0) continue;
                const uint32_t S  = static_cast<uint32_t>(SlotI);
                const int8_t   Hi = SlotLvMax[S];
                for (int32_t L = std::max<int32_t>(0, SlotLvMin[S]); L <= static_cast<int32_t>(Hi); ++L)
                {
                    if (DirtyMask & (1u << static_cast<uint32_t>(L)))
                    {
                        ScratchCandDynamic[static_cast<std::size_t>(L)].push_back(S);
                    }
                }
            }
        }
    }

    uint32_t ChangedMask = 0u;
    for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
    {
        if (DirtyMask & (1u << L))
        {
            if (RebuildLevel(L, ScratchCandDynamic[L], ScratchCandStatic[L]))
            {
                ChangedMask |= (1u << L);
            }
        }
    }

    bool Relayout = PackedGridWords.empty();
    for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
    {
        if (LevelEntryCount[L] > LevelCapacity[L]) Relayout = true;
    }

    if (!Relayout && ChangedMask == 0u)
    {
        return;
    }

    if (Relayout)
    {
        uint32_t Off = 0u;
        for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
        {
            LevelCapacity[L]   = static_cast<uint32_t>(std::ceil(static_cast<double>(LevelEntryCount[L]) * 2.0)) + 32768u;
            LevelPoolOffset[L] = Off;
            Off += LevelCapacity[L];
        }
        PackedGridWords.assign(kSurfelHeaderWordCount + Off, 0u);
        for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L) PackLevel(L);

        SurfelGridUploadSlice Full {};
        Full.WordSpan   = PackedGridWords.data();
        Full.WordOffset = 0u;
        Full.WordCount  = static_cast<uint32_t>(PackedGridWords.size());
        Full.FullUpload = true;
        OutUploads.push_back(Full);
    }
    else
    {
        for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
        {
            if (!(ChangedMask & (1u << L))) continue;
            PackLevel(L);

            const uint32_t HOff = L * kSurfelClipmapCellsPerLevel * 2u;
            SurfelGridUploadSlice HdrSlice {};
            HdrSlice.WordSpan   = PackedGridWords.data() + HOff;
            HdrSlice.WordOffset = HOff;
            HdrSlice.WordCount  = kSurfelClipmapCellsPerLevel * 2u;
            OutUploads.push_back(HdrSlice);

            if (LevelEntryCount[L] > 0u)
            {
                const uint32_t IOff = kSurfelHeaderWordCount + LevelPoolOffset[L];
                SurfelGridUploadSlice IdxSlice {};
                IdxSlice.WordSpan   = PackedGridWords.data() + IOff;
                IdxSlice.WordOffset = IOff;
                IdxSlice.WordCount  = LevelEntryCount[L];
                OutUploads.push_back(IdxSlice);
            }
        }
    }
}

bool AdaptiveSurfelField::Update(
    Mathematics::Axis3D                           CameraPos,
    float                                         LodDetail,
    bool                                          FreezeLod,
    bool                                          Force,
    const std::vector<SurfelInstancePose>&        UpdatedPoses,
    const MaterialSpace::CompactMaterialRegister& Materials,
    SurfelResidencyDelta&                         OutDelta)
{
    OutDelta.HighWater           = 0u;
    OutDelta.ResidentCount       = 0u;
    OutDelta.HeaderWordCount     = kSurfelHeaderWordCount;
    OutDelta.Origins.fill(0);
    OutDelta.GeometrySpanUpdated = false;
    OutDelta.GeometryMinSlot     = 0u;
    OutDelta.GeometryFloatSpan   = nullptr;
    OutDelta.GeometryFloatCount  = 0u;
    OutDelta.GridUploads.clear();
    OutDelta.GridTotalWords      = 0u;
    OutDelta.TransferWords.clear();
    OutDelta.TransferCount       = 0u;
    OutDelta.AddedCount          = 0u;
    OutDelta.RemovedCount        = 0u;
    OutDelta.RefinedCount        = 0u;
    OutDelta.MergedCount         = 0u;
    OutDelta.DirtyLevelMask      = 0u;
    OutDelta.AutoLodScale        = 1.0f;
    if (Forests.empty()) return false;

    ScratchMovedForests.clear();
    auto& MovedForests = ScratchMovedForests;
    bool PromotedStaticForest = false;
    for (uint32_t Fi = 0u; Fi < static_cast<uint32_t>(Forests.size()); ++Fi)
    {
        auto& Fs = Forests[Fi];
        if (Fs.Pose.InstanceIdx < UpdatedPoses.size())
        {
            Fs.Pose = UpdatedPoses[Fs.Pose.InstanceIdx];
        }
        if (PoseChanged(Fs.Pose, Fs.LastPose))
        {
            Fs.LastPose = Fs.Pose;
            if (!Fs.IsDynamic)
            {
                Fs.IsDynamic         = true;
                PromotedStaticForest = true;
            }
            MovedForests.push_back(Fi);
        }
    }

    const uint32_t ShiftedMask  = (FreezeLod && !Force && CentersValid) ? 0u : UpdateCenters(CameraPos, Force);
    const bool     LodChanged   = std::abs(LodDetail - LastLodDetail) > 1.0e-4f;
    const bool     FullLodReset = Force || (LodChanged && !FreezeLod) || !PackedGridWords.size();
    const bool     ReselectAll  = FullLodReset || (ShiftedMask != 0u);

    if (!ReselectAll && MovedForests.empty() && GeomDirtyMax < 0)
    {
        return false;
    }
    if (ReselectAll) LastLodDetail = LodDetail;

    for (uint32_t S : PendingFree) FreeList.push_back(S);
    PendingFree.clear();

    uint32_t MaxShiftedLevel = 0u;
    if (ShiftedMask != 0u)
    {
        for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
        {
            if (ShiftedMask & (1u << L)) MaxShiftedLevel = L;
        }
    }
    const uint32_t GuardWindowLevel = std::min<uint32_t>(MaxShiftedLevel + 1u, kSurfelClipmapLevels - 1u);
    const double   ShiftGuardMargin = 2.5 * CellSize[MaxShiftedLevel];

    float LodScale = AutoLodScale;
    if (FullLodReset || AutoLodScale <= 0.0f)
    {
        LodScale = 1.0f;
    }
    else if (ShiftedMask != 0u && ResidentCount * 100u < Capacity * 70u)
    {
        LodScale = std::min(1.0f, AutoLodScale / 0.8f);
    }

    const bool UnshiftedForestCullingEnabled =
        !FullLodReset && (ShiftedMask != 0u) && (MaxShiftedLevel + 2u < kSurfelClipmapLevels) &&
        (std::abs(LodScale - AutoLodScale) <= 1.0e-6f);

    ScratchNeedsReselect.assign(Forests.size(), FullLodReset ? 1u : 0u);
    auto& NeedsReselect = ScratchNeedsReselect;
    for (uint32_t Fi : MovedForests) NeedsReselect[Fi] = 1u;

    if (!FullLodReset && ShiftedMask != 0u)
    {
        for (uint32_t Fi = 0u; Fi < static_cast<uint32_t>(Forests.size()); ++Fi)
        {
            if (NeedsReselect[Fi] != 0u) continue;
            if (!UnshiftedForestCullingEnabled)
            {
                NeedsReselect[Fi] = 1u;
                continue;
            }
            const auto& Fs = Forests[Fi];
            if (!Fs.Pose.Visible || Fs.Forest == nullptr)
            {
                continue;
            }
            const auto& F        = *Fs.Forest;
            const auto& P        = Fs.Pose;
            Mathematics::Axis3D Bx {}, By {}, Bz {};
            Mathematics::EvaluateEulerZyxBasisDegrees(P.EulerDegrees, Bx, By, Bz);
            const float MaxScale = std::max({ std::abs(P.Scale.X), std::abs(P.Scale.Y), std::abs(P.Scale.Z), 1.0e-4f });
            bool TouchesShifted  = false;
            for (int32_t RootIdx : F.Roots)
            {
                const uint32_t Ru = static_cast<uint32_t>(RootIdx);
                const float    Lx = F.Px[Ru] * P.Scale.X;
                const float    Ly = F.Py[Ru] * P.Scale.Y;
                const float    Lz = F.Pz[Ru] * P.Scale.Z;
                const float    Wx = P.WorldTranslation.X + Bx.X * Lx + By.X * Ly + Bz.X * Lz;
                const float    Wy = P.WorldTranslation.Y + Bx.Y * Lx + By.Y * Ly + Bz.Y * Lz;
                const float    Wz = P.WorldTranslation.Z + Bx.Z * Lx + By.Z * Ly + Bz.Z * Lz;
                const double   R  = static_cast<double>(F.Bound[Ru] * MaxScale) + ShiftGuardMargin;
                if (SphereBoxDist2(Wx, Wy, Wz, GuardWindowLevel) <= R * R)
                {
                    TouchesShifted = true;
                    break;
                }
            }
            if (TouchesShifted) NeedsReselect[Fi] = 1u;
        }
    }

    if (ScratchSelections.size() != Forests.size())
    {
        ScratchSelections.resize(Forests.size());
    }
    auto& Selections = ScratchSelections;
    for (uint32_t Attempt = 0u; Attempt < 10u; ++Attempt)
    {
        ++Epoch;
        uint32_t Total = 0u;
        const float EffDetail = std::max(0.05f, std::max(0.1f, LastLodDetail) * LodScale);
        for (uint32_t Fi = 0u; Fi < static_cast<uint32_t>(Forests.size()); ++Fi)
        {
            if (NeedsReselect[Fi] != 0u)
            {
                SelectForest(Forests[Fi], Epoch, EffDetail, Selections[Fi]);
                Total += static_cast<uint32_t>(Selections[Fi].size());
            }
            else
            {
                Total += static_cast<uint32_t>(Forests[Fi].Resident.size());
            }
        }
        if (Total <= Capacity) break;
        LodScale *= 0.8f;
        if (ReselectAll)
        {
            std::fill(NeedsReselect.begin(), NeedsReselect.end(), uint8_t(1u));
        }
    }
    AutoLodScale = LodScale;

    ScratchAddedEntries.clear();
    ScratchRemovedEntries.clear();
    auto& Added   = ScratchAddedEntries;
    auto& Removed = ScratchRemovedEntries;
    for (uint32_t Fi = 0u; Fi < static_cast<uint32_t>(Forests.size()); ++Fi)
    {
        if (NeedsReselect[Fi] == 0u) continue;
        const auto& Fs = Forests[Fi];
        for (int32_t N : Fs.Resident)
        {
            if (Fs.SelEpoch[static_cast<std::size_t>(N)] != Epoch)
            {
                Removed.push_back({ Fi, N });
            }
        }
        for (int32_t N : Selections[Fi])
        {
            if (Fs.SlotOf[static_cast<std::size_t>(N)] < 0)
            {
                Added.push_back({ Fi, N });
            }
        }
    }

    uint32_t DirtyMask           = 0u;
    uint32_t StaticSpanDirtyMask = 0u;
    auto SpanBitsFromRange = [](int8_t Lo, int8_t Hi) -> uint32_t
    {
        uint32_t Bits = 0u;
        for (int32_t L = std::max<int32_t>(0, Lo); L <= static_cast<int32_t>(Hi); ++L)
        {
            Bits |= (1u << static_cast<uint32_t>(L));
        }
        return Bits;
    };
    auto MarkSpanDirty = [&](uint32_t Slot, bool StaticSlot)
    {
        const uint32_t Bits = SpanBitsFromRange(SlotLvMin[Slot], SlotLvMax[Slot]);
        DirtyMask |= Bits;
        if (StaticSlot) StaticSpanDirtyMask |= Bits;
    };

    auto& TransferWords = OutDelta.TransferWords;
    TransferWords.assign(Added.size() * kSurfelTransferRecordWords, 0u);
    uint32_t TransferCount = 0u;
    uint32_t RefinedCount  = 0u;
    uint32_t MergedCount   = 0u;

    ScratchPendingSlots.clear();
    auto& PendingSlots = ScratchPendingSlots;
    PendingSlots.reserve(Added.size());

    TransferSourceInfo SrcInfo {};
    for (const auto& Pair : Added)
    {
        FindTransferSources(Forests[Pair.ForestIdx], Pair.EntryIdx, SrcInfo);
        const int32_t SlotI = AllocSlot();
        if (SlotI < 0) continue;
        const uint32_t Slot = static_cast<uint32_t>(SlotI);
        PendingSlots.push_back({ Pair.ForestIdx, Pair.EntryIdx, Slot });

        const std::size_t Rec = static_cast<std::size_t>(TransferCount) * kSurfelTransferRecordWords;
        TransferWords[Rec + 0u] = Slot;
        TransferWords[Rec + 1u] = SrcInfo.Count;
        TransferWords[Rec + 2u] = std::bit_cast<uint32_t>((SrcInfo.Kind == kKindRefine) ? kRefineSampleCap : kMergeSampleCap);
        TransferWords[Rec + 3u] = SrcInfo.Kind;
        for (uint32_t K = 0u; K < kSurfelTransferMaxSources; ++K)
        {
            TransferWords[Rec + 4u + K]  = (K < SrcInfo.Count) ? SrcInfo.Src[K] : 0u;
            TransferWords[Rec + 12u + K] = std::bit_cast<uint32_t>((K < SrcInfo.Count) ? SrcInfo.Weight[K] : 0.0f);
        }
        ++TransferCount;
        if (SrcInfo.Kind == kKindRefine) ++RefinedCount;
        else if (SrcInfo.Kind == kKindMerge) ++MergedCount;
    }

    for (const auto& Pair : Removed)
    {
        auto& Fs = Forests[Pair.ForestIdx];
        const int32_t SlotI = Fs.SlotOf[static_cast<std::size_t>(Pair.EntryIdx)];
        Fs.SlotOf[static_cast<std::size_t>(Pair.EntryIdx)] = -1;
        if (SlotI < 0) continue;
        const uint32_t Slot = static_cast<uint32_t>(SlotI);
        MarkSpanDirty(Slot, !Fs.IsDynamic);
        SlotForest[Slot] = -1;
        SlotRing[Slot]   = -1;
        SlotLvMin[Slot]  = -1;
        SlotLvMax[Slot]  = -2;
        GeometryF32[static_cast<std::size_t>(Slot) * 12u + 3u] = 0.0f;
        MarkGeomDirty(Slot);
        PendingFree.push_back(Slot);
    }

    for (const auto& P : PendingSlots)
    {
        Forests[P.ForestIdx].SlotOf[static_cast<std::size_t>(P.EntryIdx)] = static_cast<int32_t>(P.SlotIdx);
        SlotForest[P.SlotIdx] = static_cast<int32_t>(P.ForestIdx);
        SlotNode[P.SlotIdx]   = P.EntryIdx;
        SlotLvMin[P.SlotIdx]  = -1;
        SlotLvMax[P.SlotIdx]  = -2;
        WriteSlotGeometry(P.SlotIdx, Forests[P.ForestIdx], P.EntryIdx, Materials);
    }

    for (uint32_t Fi = 0u; Fi < static_cast<uint32_t>(Forests.size()); ++Fi)
    {
        if (NeedsReselect[Fi] == 0u) continue;
        auto& Fs = Forests[Fi];
        Fs.Resident.clear();
        Fs.Resident.reserve(Selections[Fi].size());
        for (int32_t N : Selections[Fi])
        {
            if (Fs.SlotOf[static_cast<std::size_t>(N)] >= 0)
            {
                Fs.Resident.push_back(N);
            }
        }
    }

    for (uint32_t Fi : MovedForests)
    {
        const auto& Fs = Forests[Fi];
        for (int32_t N : Fs.Resident)
        {
            const uint32_t Slot = static_cast<uint32_t>(Fs.SlotOf[static_cast<std::size_t>(N)]);
            MarkSpanDirty(Slot, PromotedStaticForest);
            WriteSlotGeometry(Slot, Fs, N, Materials);
        }
    }

    uint32_t ShiftedNeighborMask = 0u;
    for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
    {
        if (ShiftedMask & (1u << L))
        {
            ShiftedNeighborMask |= (1u << L);
            if (L + 1u < kSurfelClipmapLevels) ShiftedNeighborMask |= (1u << (L + 1u));
        }
    }
    DirtyMask |= ShiftedNeighborMask;

    const int8_t InvariantMinLevel = (!Force && ShiftedMask != 0u && MaxShiftedLevel + 2u < kSurfelClipmapLevels)
        ? static_cast<int8_t>(MaxShiftedLevel + 2u)
        : static_cast<int8_t>(127);

    if (ShiftedMask != 0u || Force)
    {
        for (uint32_t S = 0u; S < HighWater; ++S)
        {
            const int32_t Fi = SlotForest[S];
            if (Fi < 0) continue;
            const int8_t OldMin = SlotLvMin[S];
            const int8_t OldMax = SlotLvMax[S];
            if (!Force && OldMin >= InvariantMinLevel)
            {
                continue;
            }
            ComputeSlotSpan(S);
            if (!Force && OldMax >= 0 && (OldMin != SlotLvMin[S] || OldMax != SlotLvMax[S]))
            {
                const uint32_t DeltaBits = SpanBitsFromRange(OldMin, OldMax) | SpanBitsFromRange(SlotLvMin[S], SlotLvMax[S]);
                DirtyMask |= DeltaBits;
                if (!Forests[static_cast<std::size_t>(Fi)].IsDynamic)
                {
                    StaticSpanDirtyMask |= DeltaBits;
                }
            }
        }
    }
    for (const auto& P : PendingSlots)
    {
        if (!(ShiftedMask != 0u || Force)) ComputeSlotSpan(P.SlotIdx);
        MarkSpanDirty(P.SlotIdx, !Forests[P.ForestIdx].IsDynamic);
    }
    for (uint32_t Fi : MovedForests)
    {
        const auto& Fs = Forests[Fi];
        for (int32_t N : Fs.Resident)
        {
            const uint32_t Slot = static_cast<uint32_t>(Fs.SlotOf[static_cast<std::size_t>(N)]);
            if (!(ShiftedMask != 0u || Force) || SlotLvMin[Slot] >= InvariantMinLevel)
            {
                ComputeSlotSpan(Slot);
            }
            MarkSpanDirty(Slot, PromotedStaticForest);
        }
    }
    if (Force || PackedGridWords.empty()) DirtyMask = (1u << kSurfelClipmapLevels) - 1u;

    uint32_t InvalidateStaticMask = 0u;
    if (Force || PackedGridWords.empty())
    {
        InvalidateStaticMask = DirtyMask;
    }
    else
    {
        InvalidateStaticMask = (ShiftedNeighborMask | StaticSpanDirtyMask) & DirtyMask;
    }

    ResidentCount = 0u;
    for (const auto& Fs : Forests) ResidentCount += static_cast<uint32_t>(Fs.Resident.size());

    RebuildDirtyLevels(DirtyMask, InvalidateStaticMask, OutDelta.GridUploads);

    OutDelta.HighWater       = HighWater;
    OutDelta.ResidentCount   = ResidentCount;
    OutDelta.HeaderWordCount = kSurfelHeaderWordCount;
    for (uint32_t L = 0u; L < kSurfelClipmapLevels; ++L)
    {
        OutDelta.Origins[L * 4u + 0u] = Origins[L * 3u + 0u];
        OutDelta.Origins[L * 4u + 1u] = Origins[L * 3u + 1u];
        OutDelta.Origins[L * 4u + 2u] = Origins[L * 3u + 2u];
        OutDelta.Origins[L * 4u + 3u] = 0;
    }

    if (Force)
    {
        const std::size_t CountF     = static_cast<std::size_t>(std::max<uint32_t>(1u, HighWater)) * 12u;
        OutDelta.GeometrySpanUpdated = true;
        OutDelta.GeometryMinSlot     = 0u;
        OutDelta.GeometryFloatSpan   = GeometryF32.data();
        OutDelta.GeometryFloatCount  = static_cast<uint32_t>(CountF);
        GeomDirtyMin = 0x7FFFFFFF;
        GeomDirtyMax = -1;
    }
    else if (GeomDirtyMax >= 0)
    {
        const std::size_t FirstFloat = static_cast<std::size_t>(GeomDirtyMin) * 12u;
        const std::size_t EndFloat   = static_cast<std::size_t>(GeomDirtyMax + 1) * 12u;
        OutDelta.GeometrySpanUpdated = true;
        OutDelta.GeometryMinSlot     = static_cast<uint32_t>(GeomDirtyMin);
        OutDelta.GeometryFloatSpan   = GeometryF32.data() + FirstFloat;
        OutDelta.GeometryFloatCount  = static_cast<uint32_t>(EndFloat - FirstFloat);
        GeomDirtyMin = 0x7FFFFFFF;
        GeomDirtyMax = -1;
    }

    TransferWords.resize(static_cast<std::size_t>(TransferCount) * kSurfelTransferRecordWords);
    OutDelta.GridTotalWords  = static_cast<uint32_t>(PackedGridWords.size());
    OutDelta.TransferCount   = TransferCount;
    OutDelta.AddedCount      = TransferCount;
    OutDelta.RemovedCount    = static_cast<uint32_t>(Removed.size());
    OutDelta.RefinedCount    = RefinedCount;
    OutDelta.MergedCount     = MergedCount;
    OutDelta.DirtyLevelMask  = DirtyMask;
    OutDelta.AutoLodScale    = AutoLodScale;
    return true;
}

} // namespace Frontier::GeometricRaster
