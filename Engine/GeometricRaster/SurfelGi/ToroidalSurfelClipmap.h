/*============================================================================================================================================
                                                        TOROIDALSURFELCLIPMAP.H
============================================================================================================================================*/
// Adaptive (Nanite-style) Surfel Residency over a camera-centered 6-level 32^3 Toroidal Clipmap + 65,536-slot Persistent Pool.
// 1:1 C++ port of AutoSpace HTML ToroidalSurfelClipmap.js + SurfelResidencyCore.js.

#pragma once

#include "Engine/GeometricRaster/SurfelGi/SurfelLodHierarchy.h"
#include "Engine/MaterialSpace/CompactMaterialRegister.h"
#include "Engine/Mathematics/AxisCoordinates.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace Frontier::GeometricRaster
{

inline constexpr uint32_t kSurfelClipmapLevels          = 6u;
inline constexpr uint32_t kSurfelClipmapRes             = 32u;
inline constexpr uint32_t kSurfelClipmapResMask         = kSurfelClipmapRes - 1u;
inline constexpr uint32_t kSurfelClipmapCellsPerLevel   = kSurfelClipmapRes * kSurfelClipmapRes * kSurfelClipmapRes; // 32,768
inline constexpr uint32_t kSurfelClipmapTotalCells      = kSurfelClipmapCellsPerLevel * kSurfelClipmapLevels;        // 196,608
inline constexpr uint32_t kSurfelHeaderWordCount        = kSurfelClipmapTotalCells * 2u;                             // 393,216 u32
inline constexpr float    kSurfelClipmapBaseCellSizeM   = 0.40f; // level L cell size = 0.40 * 2^L
inline constexpr float    kSurfelBaseRingSpacingM       = 0.24f; // ring L allowed error = 0.24 * 2^L / detail
inline constexpr uint32_t kSurfelPoolCapacity           = 65536u;
inline constexpr uint32_t kSurfelTransferRecordWords    = 20u;   // [dst, count, sampleCap(f32), kind, src0..7, w0..7(f32)]
inline constexpr uint32_t kSurfelTransferMaxSources     = 8u;

struct SurfelInstancePose
{
    uint32_t            InstanceIdx      = 0u;
    Mathematics::Axis3D WorldTranslation { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D Scale            { 1.0f, 1.0f, 1.0f };
    float               YawRadians       = 0.0f;                 // Z-up rotation in radians
    Mathematics::Axis3D EulerDegrees     { 0.0f, 0.0f, 0.0f };   // Full 3D ZYX Euler degrees (Roll X, Pitch Y, Yaw Z)
    uint16_t            DefaultMatSlot   = 0u;
    bool                Visible          = true;
};

struct SurfelGridUploadSlice
{
    const uint32_t* WordSpan   = nullptr;
    uint32_t        WordOffset = 0u;
    uint32_t        WordCount  = 0u;
    bool            FullUpload = false;
};

struct SurfelResidencyDelta
{
    uint32_t                            HighWater           = 0u;
    uint32_t                            ResidentCount       = 0u;
    uint32_t                            HeaderWordCount     = kSurfelHeaderWordCount;
    std::array<int32_t, kSurfelClipmapLevels * 4u> Origins  {};
    bool                                GeometrySpanUpdated = false;
    uint32_t                            GeometryMinSlot     = 0u;
    const float*                        GeometryFloatSpan   = nullptr; // Zero-copy span into AdaptiveSurfelField::GeometryF32
    uint32_t                            GeometryFloatCount  = 0u;
    std::vector<SurfelGridUploadSlice>  GridUploads         {};        // Zero-copy slices into AdaptiveSurfelField::PackedGridWords
    uint32_t                            GridTotalWords      = 0u;
    std::vector<uint32_t>               TransferWords       {};        // 20 x u32 per record (retains capacity across updates)
    uint32_t                            TransferCount       = 0u;
    uint32_t                            AddedCount          = 0u;
    uint32_t                            RemovedCount        = 0u;
    uint32_t                            RefinedCount        = 0u;
    uint32_t                            MergedCount         = 0u;
    uint32_t                            DirtyLevelMask      = 0u;
    float                               AutoLodScale        = 1.0f;
};

struct SurfelForestEntry
{
    std::shared_ptr<const SurfelLodForest> Forest     {};
    SurfelInstancePose                     Pose       {};
    float                                  ErrorScale = 1.0f;
    bool                                   IsDynamic  = false;
};

class AdaptiveSurfelField
{
public:
    void Initialize(
        std::vector<SurfelForestEntry>                Entries,
        const MaterialSpace::CompactMaterialRegister& Materials,
        uint32_t                                      PoolCapacity = kSurfelPoolCapacity);

    void RefreshAllGeometry(const MaterialSpace::CompactMaterialRegister& Materials);

    [[nodiscard]] bool Update(
        Mathematics::Axis3D                           CameraPos,
        float                                         LodDetail,
        bool                                          FreezeLod,
        bool                                          Force,
        const std::vector<SurfelInstancePose>&        UpdatedPoses,
        const MaterialSpace::CompactMaterialRegister& Materials,
        SurfelResidencyDelta&                         OutDelta);

    [[nodiscard]] uint32_t QueryHighWater() const noexcept     { return HighWater; }
    [[nodiscard]] uint32_t QueryResidentCount() const noexcept { return ResidentCount; }
    [[nodiscard]] uint32_t QueryGridTotalWords() const noexcept { return static_cast<uint32_t>(PackedGridWords.size()); }

private:
    struct ForestState
    {
        std::shared_ptr<const SurfelLodForest> Forest      {};
        SurfelInstancePose                     Pose        {};
        SurfelInstancePose                     LastPose    {};
        float                                  ErrorScale  = 1.0f;
        bool                                   IsDynamic   = false;
        std::vector<int32_t>                   SlotOf      {};
        std::vector<uint32_t>                  SelEpoch    {};
        std::vector<int32_t>                   Resident    {};
    };

    struct TransferSourceInfo
    {
        uint32_t Kind  = 0u;
        uint32_t Count = 0u;
        std::array<uint32_t, kSurfelTransferMaxSources> Src {};
        std::array<float,    kSurfelTransferMaxSources> Weight {};
    };

    uint32_t UpdateCenters(Mathematics::Axis3D Cam, bool Force) noexcept;
    [[nodiscard]] int32_t RingOfPoint(float X, float Y, float Z) const noexcept;
    [[nodiscard]] bool SphereTouchesOuterWindow(float X, float Y, float Z, float R) const noexcept;
    [[nodiscard]] double SphereBoxDist2(float X, float Y, float Z, uint32_t L) const noexcept;
    [[nodiscard]] bool SphereInsideWindow(float X, float Y, float Z, float R, uint32_t L) const noexcept;
    void NodeWorldTransform(const ForestState& Fs, int32_t NodeIdx, float OutPos[3], float OutNorm[3], float& OutMaxScale) const noexcept;
    void WriteSlotGeometry(uint32_t Slot, const ForestState& Fs, int32_t NodeIdx, const MaterialSpace::CompactMaterialRegister& Materials) noexcept;
    void MarkGeomDirty(uint32_t Slot) noexcept;
    void SelectForest(ForestState& Fs, uint32_t EpochVal, float LodDetail, std::vector<int32_t>& OutSel);
    void FindTransferSources(const ForestState& Fs, int32_t NodeIdx, TransferSourceInfo& OutInfo);
    [[nodiscard]] int32_t AllocSlot() noexcept;
    void ComputeSlotSpan(uint32_t Slot) noexcept;
    void SplatSlotIntoPairs(uint32_t Slot, uint32_t L, std::vector<uint32_t>& OutCell, std::vector<uint32_t>& OutSlot);
    [[nodiscard]] bool RebuildLevel(uint32_t L, const std::vector<uint32_t>& CandDynamic, const std::vector<uint32_t>& CandStatic);
    void PackLevel(uint32_t L);
    void RebuildDirtyLevels(uint32_t DirtyMask, uint32_t InvalidateStaticMask, std::vector<SurfelGridUploadSlice>& OutUploads);

    uint32_t                      Capacity       = kSurfelPoolCapacity;
    std::vector<float>            GeometryF32    {};
    std::vector<int32_t>          SlotForest     {};
    std::vector<int32_t>          SlotNode       {};
    std::vector<int8_t>           SlotRing       {};
    std::vector<int8_t>           SlotLvMin      {};
    std::vector<int8_t>           SlotLvMax      {};
    uint32_t                      HighWater      = 0u;
    uint32_t                      ResidentCount  = 0u;
    std::vector<uint32_t>         FreeList       {};
    std::vector<uint32_t>         PendingFree    {};
    std::vector<ForestState>      Forests        {};

    std::array<double, kSurfelClipmapLevels>     CellSize    {};
    std::array<double, kSurfelClipmapLevels>     InvCellSize {};
    std::array<double, kSurfelClipmapLevels>     RingSpacing {};
    std::array<int32_t, kSurfelClipmapLevels * 3u> Centers   {};
    std::array<int32_t, kSurfelClipmapLevels * 3u> Origins   {};
    bool                          CentersValid   = false;

    std::array<std::vector<uint32_t>, kSurfelClipmapLevels> LevelCounts  {};
    std::array<std::vector<uint32_t>, kSurfelClipmapLevels> LevelHeaders {};
    std::array<std::vector<uint32_t>, kSurfelClipmapLevels> LevelIndices {};
    std::array<uint32_t, kSurfelClipmapLevels>              LevelEntryCount {};
    std::array<uint32_t, kSurfelClipmapLevels>              LevelCapacity   {};
    std::array<uint32_t, kSurfelClipmapLevels>              LevelPoolOffset {};
    std::vector<uint32_t>         PackedGridWords {};
    std::vector<uint32_t>         WriteHead       {};
    std::vector<uint32_t>         PairCell        {};
    std::vector<uint32_t>         PairSlot        {};

    uint32_t                      Epoch           = 1u;
    float                         LastLodDetail   = -1.0f;
    float                         AutoLodScale    = 1.0f;
    int32_t                       GeomDirtyMin    = 0x7FFFFFFF;
    int32_t                       GeomDirtyMax    = -1;

    // Persistent scratch buffers (avoids per-move heap allocations on camera orbits & dynamic drags!)
    struct ForestEntryPair
    {
        uint32_t ForestIdx = 0u;
        int32_t  EntryIdx  = 0;
    };
    struct PendingSlotAssignment
    {
        uint32_t ForestIdx = 0u;
        int32_t  EntryIdx  = 0;
        uint32_t SlotIdx   = 0u;
    };
    std::vector<uint8_t>                              ScratchNeedsReselect  {};
    std::vector<std::vector<int32_t>>                 ScratchSelections     {};
    std::vector<int32_t>                              ScratchSelectStack    {};
    std::vector<int32_t>                              ScratchTransferFound  {};
    std::vector<int32_t>                              ScratchTransferQueue  {};
    std::vector<uint32_t>                             ScratchMovedForests   {};
    std::vector<ForestEntryPair>                      ScratchAddedEntries   {};
    std::vector<ForestEntryPair>                      ScratchRemovedEntries {};
    std::vector<PendingSlotAssignment>                ScratchPendingSlots   {};
    std::array<std::vector<uint32_t>, kSurfelClipmapLevels> ScratchCandDynamic {};
    std::array<std::vector<uint32_t>, kSurfelClipmapLevels> ScratchCandStatic  {};

    // Per-level static surfel splat cache + dynamic cell-change delta cache (eliminates 14-18 ms drag CPU stalls!)
    std::array<std::vector<uint32_t>, kSurfelClipmapLevels> StaticPairCell        {};
    std::array<std::vector<uint32_t>, kSurfelClipmapLevels> StaticPairSlot        {};
    std::array<std::vector<uint32_t>, kSurfelClipmapLevels> StaticLevelCounts     {};
    std::array<bool, kSurfelClipmapLevels>                  StaticLevelCacheValid {};
    std::array<std::vector<uint32_t>, kSurfelClipmapLevels> PrevDynPairCell       {};
    std::array<std::vector<uint32_t>, kSurfelClipmapLevels> PrevDynPairSlot       {};
    std::array<bool, kSurfelClipmapLevels>                  DynLevelCacheValid    {};
};

} // namespace Frontier::GeometricRaster
