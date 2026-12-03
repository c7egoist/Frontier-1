/*============================================================================================================================================
                                                   SHAREDACCELERATIONBAKECACHE.CPP
============================================================================================================================================*/

#include "Engine/SpatialAcceleration/SharedAccelerationBakeCache.h"
#include "Engine/Configuration/SystemHardwareProfile.h"
#include "Engine/GeometricRaster/SurfelGi/SurfelLatticeSampler.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <numeric>
#include <thread>

namespace Frontier::SpatialAcceleration
{

namespace
{

[[nodiscard]] inline uint64_t MixHash64(uint64_t Seed, uint64_t Value) noexcept
{
    Value ^= Value >> 30u;
    Value *= 0xBF58476D1CE4E5B9ull;
    Value ^= Value >> 27u;
    Value *= 0x94D049BB133111EBull;
    Value ^= Value >> 31u;
    return Seed ^ (Value + 0x9E3779B97F4A7C15ull + (Seed << 6u) + (Seed >> 2u));
}

#pragma pack(push, 1)
struct Cwbvh8FileHeader64
{
    uint32_t Magic             = kCwbvh8BakedMagic;
    uint32_t Version           = kCwbvh8BakedFormatVer;
    uint64_t ContentHash       = 0ull;
    uint32_t NodeCount         = 0u;
    uint32_t TriangleCount     = 0u;
    uint32_t NodesFloat4Count  = 0u;
    uint32_t TrisFloat4Count   = 0u;
    uint32_t ShadingCount      = 0u;
    uint32_t Flags             = 0u; // bit0 = UsedSpatialSplits
    float    LocalMin[3]       { 0.0f, 0.0f, 0.0f };
    float    LocalMax[3]       { 0.0f, 0.0f, 0.0f };
};
static_assert(sizeof(Cwbvh8FileHeader64) == 64u, "Cwbvh8FileHeader64 must be 64 bytes.");

struct BakePackRecordHeader32
{
    uint32_t Magic        = kBakePackMagic;
    uint32_t Version      = kBakePackFormatVer;
    uint64_t ContentHash  = 0ull;
    uint64_t PayloadBytes = 0ull;
    uint8_t  Kind         = 0u;
    uint8_t  Reserved[7]  {};
};
static_assert(sizeof(BakePackRecordHeader32) == 32u, "BakePackRecordHeader32 must be 32 bytes.");
#pragma pack(pop)

void AppendTimingLogLine(const std::string& Line)
{
    std::error_code Ec {};
    std::filesystem::create_directories("Logs", Ec);
    std::ofstream Out(std::filesystem::path("Logs") / "FrontierTiming.log", std::ios::app);
    if (Out.is_open())
    {
        Out << Line << "\n";
    }
}

} // namespace

uint64_t ComputeClusterPyramidCwbvhHash(
    const ClusterPyramid& Pyramid,
    uint64_t              MaterialOpaqueSignature) noexcept
{
    uint64_t H = 0xCBF29CE484222325ull;
    H = MixHash64(H, MaterialOpaqueSignature);
    H = MixHash64(H, static_cast<uint64_t>(Pyramid.Positions.size()));
    H = MixHash64(H, static_cast<uint64_t>(Pyramid.Triangles.size()));
    H = MixHash64(H, static_cast<uint64_t>(Pyramid.Clusters.size()));
    H = MixHash64(H, static_cast<uint64_t>(Pyramid.HierarchyDepth));

    const std::size_t PosCount = Pyramid.Positions.size();
    if (PosCount > 0u)
    {
        const std::size_t Step = std::max<std::size_t>(1u, PosCount / 512u);
        for (std::size_t I = 0u; I < PosCount; I += Step)
        {
            const auto& P = Pyramid.Positions[I];
            const uint64_t Word = (static_cast<uint64_t>(std::bit_cast<uint32_t>(P.X)) << 32u) |
                                  static_cast<uint64_t>(std::bit_cast<uint32_t>(P.Y));
            H = MixHash64(H, Word);
            H = MixHash64(H, static_cast<uint64_t>(std::bit_cast<uint32_t>(P.Z)));
        }
        const auto& LastP = Pyramid.Positions.back();
        H = MixHash64(H, (static_cast<uint64_t>(std::bit_cast<uint32_t>(LastP.X)) << 32u) |
                         static_cast<uint64_t>(std::bit_cast<uint32_t>(LastP.Z)));
    }

    const std::size_t TriCount = Pyramid.Triangles.size();
    if (TriCount > 0u)
    {
        const std::size_t Step = std::max<std::size_t>(1u, TriCount / 512u);
        for (std::size_t I = 0u; I < TriCount; I += Step)
        {
            const auto& T = Pyramid.Triangles[I];
            const uint64_t IdxPack = (static_cast<uint64_t>(T.VertexIndex0) << 32u) | static_cast<uint64_t>(T.VertexIndex1);
            const uint64_t MetaPack = (static_cast<uint64_t>(T.VertexIndex2) << 16u) | static_cast<uint64_t>(T.MaterialOrdinal);
            H = MixHash64(H, IdxPack);
            H = MixHash64(H, MetaPack);
        }
        const auto& LastT = Pyramid.Triangles.back();
        H = MixHash64(H, (static_cast<uint64_t>(LastT.VertexIndex0) << 32u) | static_cast<uint64_t>(LastT.VertexIndex2));
    }
    return H;
}

bool SerializeCompressedBvh8Blas(
    const CompressedBvh8Blas& Blas,
    uint64_t                  ContentHash,
    std::vector<uint8_t>&     OutBytes)
{
    if (Blas.NodeCount == 0u || Blas.NodesFloat4.empty() || Blas.TrisFloat4.empty())
    {
        return false;
    }

    Cwbvh8FileHeader64 Hdr {};
    Hdr.ContentHash      = ContentHash;
    Hdr.NodeCount        = Blas.NodeCount;
    Hdr.TriangleCount    = Blas.TriangleCount;
    Hdr.NodesFloat4Count = static_cast<uint32_t>(Blas.NodesFloat4.size());
    Hdr.TrisFloat4Count  = static_cast<uint32_t>(Blas.TrisFloat4.size());
    Hdr.ShadingCount     = static_cast<uint32_t>(Blas.ShadingAttribs.size());
    Hdr.Flags            = Blas.UsedSpatialSplits ? 1u : 0u;
    Hdr.LocalMin[0]      = Blas.LocalBoundsMin.X;
    Hdr.LocalMin[1]      = Blas.LocalBoundsMin.Y;
    Hdr.LocalMin[2]      = Blas.LocalBoundsMin.Z;
    Hdr.LocalMax[0]      = Blas.LocalBoundsMax.X;
    Hdr.LocalMax[1]      = Blas.LocalBoundsMax.Y;
    Hdr.LocalMax[2]      = Blas.LocalBoundsMax.Z;

    const std::size_t NodesBytes   = Blas.NodesFloat4.size() * sizeof(std::array<float, 4u>);
    const std::size_t TrisBytes    = Blas.TrisFloat4.size() * sizeof(std::array<float, 4u>);
    const std::size_t ShadingBytes = Blas.ShadingAttribs.size() * sizeof(GpuCwbvhTriShading64);
    const std::size_t TotalBytes   = sizeof(Cwbvh8FileHeader64) + NodesBytes + TrisBytes + ShadingBytes;

    OutBytes.resize(TotalBytes);
    std::size_t Offset = 0u;
    std::memcpy(OutBytes.data() + Offset, &Hdr, sizeof(Hdr));
    Offset += sizeof(Hdr);
    std::memcpy(OutBytes.data() + Offset, Blas.NodesFloat4.data(), NodesBytes);
    Offset += NodesBytes;
    std::memcpy(OutBytes.data() + Offset, Blas.TrisFloat4.data(), TrisBytes);
    Offset += TrisBytes;
    if (ShadingBytes > 0u)
    {
        std::memcpy(OutBytes.data() + Offset, Blas.ShadingAttribs.data(), ShadingBytes);
    }
    return true;
}

bool DeserializeCompressedBvh8Blas(
    const uint8_t*      Data,
    std::size_t         ByteCount,
    uint64_t            ExpectedContentHash,
    CompressedBvh8Blas& OutBlas)
{
    if (Data == nullptr || ByteCount < sizeof(Cwbvh8FileHeader64))
    {
        return false;
    }

    Cwbvh8FileHeader64 Hdr {};
    std::memcpy(&Hdr, Data, sizeof(Hdr));
    if (Hdr.Magic != kCwbvh8BakedMagic ||
        Hdr.Version != kCwbvh8BakedFormatVer ||
        Hdr.ContentHash != ExpectedContentHash ||
        Hdr.NodeCount == 0u ||
        Hdr.NodesFloat4Count != Hdr.NodeCount * 5u ||
        Hdr.TrisFloat4Count == 0u)
    {
        return false;
    }

    const std::size_t NodesBytes   = static_cast<std::size_t>(Hdr.NodesFloat4Count) * sizeof(std::array<float, 4u>);
    const std::size_t TrisBytes    = static_cast<std::size_t>(Hdr.TrisFloat4Count) * sizeof(std::array<float, 4u>);
    const std::size_t ShadingBytes = static_cast<std::size_t>(Hdr.ShadingCount) * sizeof(GpuCwbvhTriShading64);
    if (ByteCount != sizeof(Cwbvh8FileHeader64) + NodesBytes + TrisBytes + ShadingBytes)
    {
        return false;
    }

    OutBlas = {};
    OutBlas.NodeCount         = Hdr.NodeCount;
    OutBlas.TriangleCount     = Hdr.TriangleCount;
    OutBlas.UsedSpatialSplits = (Hdr.Flags & 1u) != 0u;
    OutBlas.LocalBoundsMin    = { Hdr.LocalMin[0], Hdr.LocalMin[1], Hdr.LocalMin[2] };
    OutBlas.LocalBoundsMax    = { Hdr.LocalMax[0], Hdr.LocalMax[1], Hdr.LocalMax[2] };
    OutBlas.NodesFloat4.resize(Hdr.NodesFloat4Count);
    OutBlas.TrisFloat4.resize(Hdr.TrisFloat4Count);
    OutBlas.ShadingAttribs.resize(Hdr.ShadingCount);

    std::size_t Offset = sizeof(Cwbvh8FileHeader64);
    std::memcpy(OutBlas.NodesFloat4.data(), Data + Offset, NodesBytes);
    Offset += NodesBytes;
    std::memcpy(OutBlas.TrisFloat4.data(), Data + Offset, TrisBytes);
    Offset += TrisBytes;
    if (ShadingBytes > 0u)
    {
        std::memcpy(OutBlas.ShadingAttribs.data(), Data + Offset, ShadingBytes);
    }
    return true;
}

SharedAccelerationBakeCache::SharedAccelerationBakeCache()
    : CacheDir(std::filesystem::path("Saved") / "DerivedBakeCache")
{
}

SharedAccelerationBakeCache& SharedAccelerationBakeCache::Instance()
{
    static SharedAccelerationBakeCache Singleton {};
    return Singleton;
}

void SharedAccelerationBakeCache::ConfigureCacheDirectory(const std::filesystem::path& Directory, bool ForceSequentialBakePack)
{
    std::scoped_lock Lock(CacheMutex);
    if (CacheDir != Directory)
    {
        CacheDir   = Directory;
        PackLoaded = false;
        PackIndex.clear();
    }
    ForcePack = ForceSequentialBakePack;
}

std::filesystem::path SharedAccelerationBakeCache::QueryCacheDirectory() const
{
    std::scoped_lock Lock(CacheMutex);
    return CacheDir;
}

void SharedAccelerationBakeCache::ClearMemoryCacheForTesting()
{
    std::scoped_lock Lock(CacheMutex);
    CwbvhMemoryCache.clear();
    SurfelMemoryCache.clear();
    PackLoaded = false;
    PackIndex.clear();
}

void SharedAccelerationBakeCache::EnsurePackIndexLoadedLocked()
{
    if (PackLoaded)
    {
        return;
    }
    PackLoaded = true;
    PackIndex.clear();

    const std::filesystem::path PackFile = CacheDir / "SharedAcceleration.FrontierBakePack";
    std::ifstream In(PackFile, std::ios::binary);
    if (!In.is_open())
    {
        return;
    }

    In.seekg(0, std::ios::end);
    const std::streamoff TotalSize = In.tellg();
    if (TotalSize <= 0)
    {
        return;
    }
    In.seekg(0, std::ios::beg);

    uint64_t Cursor = 0ull;
    while (Cursor + sizeof(BakePackRecordHeader32) <= static_cast<uint64_t>(TotalSize))
    {
        BakePackRecordHeader32 Rec {};
        In.seekg(static_cast<std::streamoff>(Cursor), std::ios::beg);
        if (!In.read(reinterpret_cast<char*>(&Rec), sizeof(Rec)))
        {
            break;
        }
        if (Rec.Magic != kBakePackMagic || Rec.Version != kBakePackFormatVer || Rec.PayloadBytes == 0ull)
        {
            break;
        }
        const uint64_t PayloadStart = Cursor + sizeof(BakePackRecordHeader32);
        if (PayloadStart + Rec.PayloadBytes > static_cast<uint64_t>(TotalSize))
        {
            break;
        }
        PackIndexKey Key {};
        Key.ContentHash = Rec.ContentHash;
        Key.Kind        = static_cast<BakePayloadKind>(Rec.Kind);
        PackIndex[Key]  = PackEntrySpan { PayloadStart, Rec.PayloadBytes };
        Cursor          = PayloadStart + Rec.PayloadBytes;
    }
}

bool SharedAccelerationBakeCache::TryLoadPayloadFromDisk(BakePayloadKind Kind, uint64_t ContentHash, std::vector<uint8_t>& OutBytes)
{
    const auto Profile   = Configuration::SystemHardwareProfile::QueryProcessProfile();
    const bool UsePack   = ForcePack || Profile.PreferSequentialBakePack;

    if (UsePack)
    {
        std::filesystem::path PackFile {};
        PackEntrySpan         Span     {};
        bool                  Found    = false;
        {
            std::scoped_lock Lock(CacheMutex);
            EnsurePackIndexLoadedLocked();
            PackFile = CacheDir / "SharedAcceleration.FrontierBakePack";
            const auto It = PackIndex.find(PackIndexKey { ContentHash, Kind });
            if (It != PackIndex.end())
            {
                Span  = It->second;
                Found = true;
            }
        }
        if (Found && Span.ByteLength > 0ull)
        {
            std::ifstream In(PackFile, std::ios::binary);
            if (In.is_open())
            {
                OutBytes.resize(static_cast<std::size_t>(Span.ByteLength));
                In.seekg(static_cast<std::streamoff>(Span.ByteOffset), std::ios::beg);
                if (In.read(reinterpret_cast<char*>(OutBytes.data()), static_cast<std::streamsize>(Span.ByteLength)))
                {
                    return true;
                }
            }
        }
    }

    std::filesystem::path BaseDir {};
    {
        std::scoped_lock Lock(CacheMutex);
        BaseDir = CacheDir;
    }
    char FileName[48] {};
    const char* Ext = (Kind == BakePayloadKind::Cwbvh8Blas) ? ".cwbvh8" : ".fslh";
    std::snprintf(FileName, sizeof(FileName), "%016llx%s", static_cast<unsigned long long>(ContentHash), Ext);
    const std::filesystem::path Path = BaseDir / FileName;
    std::ifstream In(Path, std::ios::binary | std::ios::ate);
    if (!In.is_open())
    {
        return false;
    }
    const std::streamoff Size = In.tellg();
    if (Size <= 0)
    {
        return false;
    }
    OutBytes.resize(static_cast<std::size_t>(Size));
    In.seekg(0, std::ios::beg);
    return static_cast<bool>(In.read(reinterpret_cast<char*>(OutBytes.data()), Size));
}

void SharedAccelerationBakeCache::PersistPayloadsToDisk(
    std::span<const std::pair<PackIndexKey, std::vector<uint8_t>>> NewPayloads)
{
    if (NewPayloads.empty())
    {
        return;
    }
    const auto Profile = Configuration::SystemHardwareProfile::QueryProcessProfile();
    const bool UsePack = ForcePack || Profile.PreferSequentialBakePack;

    std::filesystem::path BaseDir {};
    {
        std::scoped_lock Lock(CacheMutex);
        BaseDir = CacheDir;
    }
    std::error_code Ec {};
    std::filesystem::create_directories(BaseDir, Ec);

    if (UsePack)
    {
        std::scoped_lock Lock(CacheMutex);
        EnsurePackIndexLoadedLocked();
        const std::filesystem::path PackFile = CacheDir / "SharedAcceleration.FrontierBakePack";
        std::ofstream Out(PackFile, std::ios::binary | std::ios::app);
        if (!Out.is_open())
        {
            return;
        }
        Out.seekp(0, std::ios::end);
        uint64_t Offset = static_cast<uint64_t>( std::max<std::streamoff>(0, Out.tellp()) );
        for (const auto& [Key, Payload] : NewPayloads)
        {
            if (Payload.empty() || PackIndex.find(Key) != PackIndex.end())
            {
                continue;
            }
            BakePackRecordHeader32 Rec {};
            Rec.ContentHash  = Key.ContentHash;
            Rec.PayloadBytes = static_cast<uint64_t>(Payload.size());
            Rec.Kind         = static_cast<uint8_t>(Key.Kind);
            Out.write(reinterpret_cast<const char*>(&Rec), sizeof(Rec));
            Out.write(reinterpret_cast<const char*>(Payload.data()), static_cast<std::streamsize>(Payload.size()));
            if (Out.good())
            {
                PackIndex[Key] = PackEntrySpan { Offset + sizeof(Rec), static_cast<uint64_t>(Payload.size()) };
                Offset += sizeof(Rec) + static_cast<uint64_t>(Payload.size());
            }
        }
        return;
    }

    for (const auto& [Key, Payload] : NewPayloads)
    {
        if (Payload.empty()) continue;
        char FileName[48] {};
        const char* Ext = (Key.Kind == BakePayloadKind::Cwbvh8Blas) ? ".cwbvh8" : ".fslh";
        std::snprintf(FileName, sizeof(FileName), "%016llx%s", static_cast<unsigned long long>(Key.ContentHash), Ext);
        const std::filesystem::path FinalPath = BaseDir / FileName;
        if (std::filesystem::exists(FinalPath, Ec))
        {
            continue;
        }
        std::ofstream Out(FinalPath, std::ios::binary | std::ios::trunc);
        if (Out.is_open())
        {
            Out.write(reinterpret_cast<const char*>(Payload.data()), static_cast<std::streamsize>(Payload.size()));
        }
    }
}

void SharedAccelerationBakeCache::ResolveOrBakeCwbvhBlasBatch(
    std::span<const ClusterPyramid* const>                 UniqueAssets,
    uint64_t                                               MaterialOpaqueSignature,
    const std::vector<uint8_t>*                            MaterialOpaqueFlags,
    std::vector<std::shared_ptr<const CompressedBvh8Blas>>& OutResolvedBlas,
    SharedBakeBatchStats*                                  OutStats)
{
    const auto TStart = std::chrono::steady_clock::now();
    SharedBakeBatchStats Stats {};
    const std::size_t Count = UniqueAssets.size();
    OutResolvedBlas.assign(Count, nullptr);
    if (Count == 0u)
    {
        if (OutStats) *OutStats = Stats;
        return;
    }

    std::vector<uint64_t>    Hashes(Count, 0ull);
    std::vector<std::size_t> MissIndices {};
    MissIndices.reserve(Count);

    for (std::size_t I = 0u; I < Count; ++I)
    {
        const ClusterPyramid* Asset = UniqueAssets[I];
        if (Asset == nullptr || Asset->Triangles.empty())
        {
            continue;
        }
        const uint64_t Hash = ComputeClusterPyramidCwbvhHash(*Asset, MaterialOpaqueSignature);
        Hashes[I] = Hash;

        {
            std::scoped_lock Lock(CacheMutex);
            const auto It = CwbvhMemoryCache.find(Hash);
            if (It != CwbvhMemoryCache.end() && It->second && It->second->NodeCount > 0u)
            {
                OutResolvedBlas[I] = It->second;
                ++Stats.MemoryHits;
                continue;
            }
        }

        std::vector<uint8_t> DiskBytes {};
        if (TryLoadPayloadFromDisk(BakePayloadKind::Cwbvh8Blas, Hash, DiskBytes))
        {
            auto Loaded = std::make_shared<CompressedBvh8Blas>();
            if (DeserializeCompressedBvh8Blas(DiskBytes.data(), DiskBytes.size(), Hash, *Loaded) && Loaded->NodeCount > 0u)
            {
                {
                    std::scoped_lock Lock(CacheMutex);
                    CwbvhMemoryCache[Hash] = Loaded;
                }
                OutResolvedBlas[I] = std::move(Loaded);
                ++Stats.DiskHits;
                continue;
            }
        }

        MissIndices.push_back(I);
    }

    if (!MissIndices.empty())
    {
        // LPT (Longest-Processing-Time-First): sort misses descending by triangle count so heavy meshes start at T=0!
        std::sort(MissIndices.begin(), MissIndices.end(), [&](std::size_t A, std::size_t B)
        {
            return UniqueAssets[A]->Triangles.size() > UniqueAssets[B]->Triangles.size();
        });

        const auto Profile        = Configuration::SystemHardwareProfile::QueryProcessProfile();
        const uint32_t MaxWorkers = std::max(1u, Profile.RecommendedBakeWorkerCount);
        const uint32_t Workers    = std::min<uint32_t>(MaxWorkers, static_cast<uint32_t>(MissIndices.size()));
        Stats.WorkerCount         = Workers;
        Stats.BakedMisses         = static_cast<uint32_t>(MissIndices.size());

        std::vector<std::shared_ptr<CompressedBvh8Blas>>             BuiltResults(MissIndices.size());
        std::vector<std::pair<PackIndexKey, std::vector<uint8_t>>>   NewDiskPayloads(MissIndices.size());
        std::atomic<std::size_t>                                     NextRank { 0u };

        auto WorkerFn = [&]()
        {
            while (true)
            {
                const std::size_t Rank = NextRank.fetch_add(1u, std::memory_order_relaxed);
                if (Rank >= MissIndices.size())
                {
                    break;
                }
                const std::size_t OrigIdx = MissIndices[Rank];
                auto Fresh = std::make_shared<CompressedBvh8Blas>();
                if (BuildCompressedBvh8BlasFromClusterPyramid(*UniqueAssets[OrigIdx], *Fresh, true, MaterialOpaqueFlags) &&
                    Fresh->NodeCount > 0u)
                {
                    std::vector<uint8_t> Serialized {};
                    if (SerializeCompressedBvh8Blas(*Fresh, Hashes[OrigIdx], Serialized))
                    {
                        NewDiskPayloads[Rank] = { PackIndexKey { Hashes[OrigIdx], BakePayloadKind::Cwbvh8Blas }, std::move(Serialized) };
                    }
                    BuiltResults[Rank] = std::move(Fresh);
                }
            }
        };

        if (Workers <= 1u)
        {
            WorkerFn();
        }
        else
        {
            std::vector<std::thread> Pool {};
            Pool.reserve(Workers - 1u);
            for (uint32_t W = 1u; W < Workers; ++W)
            {
                Pool.emplace_back(WorkerFn);
            }
            WorkerFn();
            for (auto& T : Pool)
            {
                T.join();
            }
        }

        {
            std::scoped_lock Lock(CacheMutex);
            for (std::size_t Rank = 0u; Rank < MissIndices.size(); ++Rank)
            {
                const std::size_t OrigIdx = MissIndices[Rank];
                if (BuiltResults[Rank])
                {
                    CwbvhMemoryCache[Hashes[OrigIdx]] = BuiltResults[Rank];
                    OutResolvedBlas[OrigIdx]          = BuiltResults[Rank];
                }
            }
        }

        PersistPayloadsToDisk(NewDiskPayloads);
    }

    const auto TEnd  = std::chrono::steady_clock::now();
    Stats.WallTimeMs = std::chrono::duration<double, std::milli>(TEnd - TStart).count();
    if (OutStats)
    {
        *OutStats = Stats;
    }

    if (Stats.DiskHits > 0u || Stats.BakedMisses > 0u)
    {
        char Buf[256] {};
        std::snprintf(
            Buf, sizeof(Buf),
            "[SharedAccelerationBakeCache] CWBVH8 Batch=%zu | MemHits=%u DiskHits=%u Baked=%u (LPT Workers=%u) | %.2f ms",
            Count, Stats.MemoryHits, Stats.DiskHits, Stats.BakedMisses, Stats.WorkerCount, Stats.WallTimeMs);
        AppendTimingLogLine(Buf);
    }
}

void SharedAccelerationBakeCache::ResolveOrBakeSurfelForestBatch(
    std::span<const SurfelForestBakeRequest>                              Requests,
    const MaterialSpace::CompactMaterialRegister&                         MaterialRegister,
    std::vector<std::shared_ptr<const GeometricRaster::SurfelLodForest>>& OutForests,
    SharedBakeBatchStats*                                                 OutStats)
{
    const auto TStart = std::chrono::steady_clock::now();
    SharedBakeBatchStats Stats {};
    const std::size_t Count = Requests.size();
    OutForests.assign(Count, nullptr);
    if (Count == 0u)
    {
        if (OutStats) *OutStats = Stats;
        return;
    }

    std::vector<uint64_t>    Hashes(Count, 0ull);
    std::vector<std::size_t> MissIndices {};
    MissIndices.reserve(Count);

    for (std::size_t I = 0u; I < Count; ++I)
    {
        const auto& Req = Requests[I];
        if (Req.Pyramid == nullptr || Req.Pyramid->Triangles.empty())
        {
            continue;
        }
        const uint64_t Hash = GeometricRaster::ComputeSurfelLodContentHash(
            *Req.Pyramid, Req.DefaultMatSlot, Req.LocalSpacing, Req.RadiusRatio, Req.MaxPerVoxel, Req.MaxSpacingM);
        Hashes[I] = Hash;

        {
            std::scoped_lock Lock(CacheMutex);
            const auto It = SurfelMemoryCache.find(Hash);
            if (It != SurfelMemoryCache.end() && It->second && It->second->NodeCount > 0u)
            {
                OutForests[I] = It->second;
                ++Stats.MemoryHits;
                continue;
            }
        }

        std::vector<uint8_t> DiskBytes {};
        if (TryLoadPayloadFromDisk(BakePayloadKind::SurfelLodForest, Hash, DiskBytes))
        {
            auto Loaded = std::make_shared<GeometricRaster::SurfelLodForest>();
            if (GeometricRaster::DeserializeSurfelLodForest(DiskBytes.data(), DiskBytes.size(), Hash, *Loaded) &&
                Loaded->NodeCount > 0u)
            {
                {
                    std::scoped_lock Lock(CacheMutex);
                    SurfelMemoryCache[Hash] = Loaded;
                }
                OutForests[I] = std::move(Loaded);
                ++Stats.DiskHits;
                continue;
            }
        }

        MissIndices.push_back(I);
    }

    if (!MissIndices.empty())
    {
        // LPT Largest-First ordering by triangle count
        std::sort(MissIndices.begin(), MissIndices.end(), [&](std::size_t A, std::size_t B)
        {
            return Requests[A].Pyramid->Triangles.size() > Requests[B].Pyramid->Triangles.size();
        });

        const auto Profile        = Configuration::SystemHardwareProfile::QueryProcessProfile();
        const uint32_t MaxWorkers = std::max(1u, Profile.RecommendedBakeWorkerCount);
        const uint32_t Workers    = std::min<uint32_t>(MaxWorkers, static_cast<uint32_t>(MissIndices.size()));
        Stats.WorkerCount         = Workers;
        Stats.BakedMisses         = static_cast<uint32_t>(MissIndices.size());

        std::vector<std::shared_ptr<GeometricRaster::SurfelLodForest>> BuiltResults(MissIndices.size());
        std::vector<std::pair<PackIndexKey, std::vector<uint8_t>>>     NewDiskPayloads(MissIndices.size());
        std::atomic<std::size_t>                                       NextRank { 0u };

        auto WorkerFn = [&]()
        {
            while (true)
            {
                const std::size_t Rank = NextRank.fetch_add(1u, std::memory_order_relaxed);
                if (Rank >= MissIndices.size())
                {
                    break;
                }
                const std::size_t OrigIdx = MissIndices[Rank];
                const auto& Req           = Requests[OrigIdx];
                auto Leaves = GeometricRaster::GenerateLatticeSurfelsForPyramid(
                    *Req.Pyramid, MaterialRegister, Req.DefaultMatSlot, Req.LocalSpacing, Req.MaxPerVoxel);
                if (!Leaves.empty())
                {
                    std::vector<GeometricRaster::SurfelLodBuildObject> BuildObjs {};
                    BuildObjs.push_back(GeometricRaster::SurfelLodBuildObject {
                        0u,
                        std::move(Leaves),
                        Req.LocalSpacing,
                        Req.RadiusRatio,
                        Req.MaxPerVoxel,
                    });
                    auto Fresh = std::make_shared<GeometricRaster::SurfelLodForest>(
                        GeometricRaster::BuildSurfelLodForest(BuildObjs, Req.MaxSpacingM));
                    if (Fresh->NodeCount > 0u)
                    {
                        std::vector<uint8_t> Serialized {};
                        if (GeometricRaster::SerializeSurfelLodForest(*Fresh, Hashes[OrigIdx], Serialized))
                        {
                            NewDiskPayloads[Rank] = { PackIndexKey { Hashes[OrigIdx], BakePayloadKind::SurfelLodForest }, std::move(Serialized) };
                        }
                        BuiltResults[Rank] = std::move(Fresh);
                    }
                }
            }
        };

        if (Workers <= 1u)
        {
            WorkerFn();
        }
        else
        {
            std::vector<std::thread> Pool {};
            Pool.reserve(Workers - 1u);
            for (uint32_t W = 1u; W < Workers; ++W)
            {
                Pool.emplace_back(WorkerFn);
            }
            WorkerFn();
            for (auto& T : Pool)
            {
                T.join();
            }
        }

        {
            std::scoped_lock Lock(CacheMutex);
            for (std::size_t Rank = 0u; Rank < MissIndices.size(); ++Rank)
            {
                const std::size_t OrigIdx = MissIndices[Rank];
                if (BuiltResults[Rank])
                {
                    SurfelMemoryCache[Hashes[OrigIdx]] = BuiltResults[Rank];
                    OutForests[OrigIdx]                = BuiltResults[Rank];
                }
            }
        }

        PersistPayloadsToDisk(NewDiskPayloads);
    }

    const auto TEnd  = std::chrono::steady_clock::now();
    Stats.WallTimeMs = std::chrono::duration<double, std::milli>(TEnd - TStart).count();
    if (OutStats)
    {
        *OutStats = Stats;
    }

    if (Stats.DiskHits > 0u || Stats.BakedMisses > 0u)
    {
        char Buf[256] {};
        std::snprintf(
            Buf, sizeof(Buf),
            "[SharedAccelerationBakeCache] SurfelLOD Batch=%zu | MemHits=%u DiskHits=%u Baked=%u (LPT Workers=%u) | %.2f ms",
            Count, Stats.MemoryHits, Stats.DiskHits, Stats.BakedMisses, Stats.WorkerCount, Stats.WallTimeMs);
        AppendTimingLogLine(Buf);
    }
}

} // namespace Frontier::SpatialAcceleration
