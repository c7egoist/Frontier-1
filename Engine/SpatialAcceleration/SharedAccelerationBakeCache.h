/*============================================================================================================================================
                                                    SHAREDACCELERATIONBAKECACHE.H
============================================================================================================================================*/
// 🧩 Process-wide content-addressed acceleration cache (ProjectBrowser <-> EditorLifecycle <-> Level Switch) with
//    LPT (Largest-First) multithreaded baking, persistent .cwbvh8 / .fslh codecs, and sequential .FrontierBakePack HDD storage.

#pragma once

#include "Engine/GeometricRaster/SurfelGi/SurfelLodHierarchy.h"
#include "Engine/MaterialSpace/CompactMaterialRegister.h"
#include "Engine/SpatialAcceleration/CompressedBvh8Accelerator.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <span>
#include <unordered_map>
#include <vector>

namespace Frontier::SpatialAcceleration
{

inline constexpr uint32_t kCwbvh8BakedMagic     = 0x38574346u; // "FCW8"
inline constexpr uint32_t kCwbvh8BakedFormatVer = 1u;
inline constexpr uint32_t kBakePackMagic        = 0x4B504246u; // "FBPK"
inline constexpr uint32_t kBakePackFormatVer    = 1u;

enum class BakePayloadKind : uint8_t
{
    Cwbvh8Blas      = 1u,
    SurfelLodForest = 2u,
};

struct SharedBakeBatchStats
{
    uint32_t MemoryHits     = 0u;
    uint32_t DiskHits       = 0u;
    uint32_t BakedMisses    = 0u;
    uint32_t WorkerCount    = 1u;
    double   WallTimeMs     = 0.0;
};

struct SurfelForestBakeRequest
{
    const ClusterPyramid* Pyramid        = nullptr;
    uint32_t              DefaultMatSlot = 0u;
    float                 LocalSpacing   = 0.24f;
    float                 RadiusRatio    = 2.26f;
    uint32_t              MaxPerVoxel    = 3u;
    float                 MaxSpacingM    = 16.0f;
};

// Deterministic 64-bit content hash for ClusterPyramid + material opacity signature
[[nodiscard]] uint64_t ComputeClusterPyramidCwbvhHash(
    const ClusterPyramid& Pyramid,
    uint64_t              MaterialOpaqueSignature) noexcept;

// Binary codec for CompressedBvh8Blas (.cwbvh8)
[[nodiscard]] bool SerializeCompressedBvh8Blas(
    const CompressedBvh8Blas& Blas,
    uint64_t                  ContentHash,
    std::vector<uint8_t>&     OutBytes);

[[nodiscard]] bool DeserializeCompressedBvh8Blas(
    const uint8_t*      Data,
    std::size_t         ByteCount,
    uint64_t            ExpectedContentHash,
    CompressedBvh8Blas& OutBlas);

class SharedAccelerationBakeCache
{
public:
    static SharedAccelerationBakeCache& Instance();

    void ConfigureCacheDirectory(const std::filesystem::path& Directory, bool ForceSequentialBakePack = false);
    [[nodiscard]] std::filesystem::path QueryCacheDirectory() const;

    void ClearMemoryCacheForTesting();

    // Resolves unique ClusterPyramid CWBVH8 BLAS assets via Process Memory -> Disk (.cwbvh8 or .FrontierBakePack) -> LPT Parallel Bake
    void ResolveOrBakeCwbvhBlasBatch(
        std::span<const ClusterPyramid* const>                 UniqueAssets,
        uint64_t                                               MaterialOpaqueSignature,
        const std::vector<uint8_t>*                            MaterialOpaqueFlags,
        std::vector<std::shared_ptr<const CompressedBvh8Blas>>& OutResolvedBlas,
        SharedBakeBatchStats*                                  OutStats = nullptr);

    // Resolves unique SurfelLodForest assets via Process Memory -> Disk (.fslh or .FrontierBakePack) -> LPT Parallel Bake
    void ResolveOrBakeSurfelForestBatch(
        std::span<const SurfelForestBakeRequest>                             Requests,
        const MaterialSpace::CompactMaterialRegister&                        MaterialRegister,
        std::vector<std::shared_ptr<const GeometricRaster::SurfelLodForest>>& OutForests,
        SharedBakeBatchStats*                                                OutStats = nullptr);

private:
    SharedAccelerationBakeCache();

    struct PackIndexKey
    {
        uint64_t        ContentHash = 0ull;
        BakePayloadKind Kind        = BakePayloadKind::Cwbvh8Blas;

        bool operator==(const PackIndexKey& Other) const noexcept
        {
            return ContentHash == Other.ContentHash && Kind == Other.Kind;
        }
    };

    struct PackIndexKeyHash
    {
        std::size_t operator()(const PackIndexKey& Key) const noexcept
        {
            return static_cast<std::size_t>(Key.ContentHash ^ (static_cast<uint64_t>(Key.Kind) * 0x9E3779B97F4A7C15ull));
        }
    };

    struct PackEntrySpan
    {
        uint64_t ByteOffset = 0ull;
        uint64_t ByteLength = 0ull;
    };

    void EnsurePackIndexLoadedLocked();
    [[nodiscard]] bool TryLoadPayloadFromDisk(BakePayloadKind Kind, uint64_t ContentHash, std::vector<uint8_t>& OutBytes);
    void PersistPayloadsToDisk(std::span<const std::pair<PackIndexKey, std::vector<uint8_t>>> NewPayloads);

    mutable std::mutex                                                                            CacheMutex {};
    std::filesystem::path                                                                         CacheDir   {};
    bool                                                                                          ForcePack  = false;
    bool                                                                                          PackLoaded = false;
    std::unordered_map<PackIndexKey, PackEntrySpan, PackIndexKeyHash>                             PackIndex  {};
    std::unordered_map<uint64_t, std::shared_ptr<const CompressedBvh8Blas>>                       CwbvhMemoryCache {};
    std::unordered_map<uint64_t, std::shared_ptr<const GeometricRaster::SurfelLodForest>>         SurfelMemoryCache {};
};

} // namespace Frontier::SpatialAcceleration
