/*============================================================================================================================================
                                                             IRRADIANCECODEC.CPP
============================================================================================================================================*/
// 🧩 Implementation of .Irradiance Two-Tier Hybrid encoder & decoder (PascalCase TOML manifest + Zstd 64B-aligned .SurfelAtlas)

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Codecs/IrradianceCodec.h"

#include <cstring>
#include <limits>
#include <zstd.h>

namespace Frontier::Codecs
{

namespace
{

constexpr uint32_t SurfelAtlasMagic      = 0x46525341u; // "FRSA" - Frontier Surfel Atlas
constexpr uint32_t SurfelAtlasVersion    = 1u;
constexpr uint32_t SurfelAtlasFlagZstd   = 1u;

struct SurfelAtlasHeader16
{
    uint32_t Magic             = SurfelAtlasMagic;
    uint32_t VersionAndFlags   = SurfelAtlasVersion | (SurfelAtlasFlagZstd << 16u);
    uint32_t SurfelCount       = 0u;
    uint32_t UncompressedBytes = 0u;
};
static_assert(sizeof(SurfelAtlasHeader16) == 16u, "SurfelAtlasHeader16 must be 16 bytes");

[[nodiscard]] toml::array PackFloat3(const float V[3])
{
    return toml::array{ static_cast<double>(V[0]), static_cast<double>(V[1]), static_cast<double>(V[2]) };
}

void UnpackFloat3(const toml::node_view<const toml::node>& Node, float OutV[3]) noexcept
{
    if (const auto* Arr = Node.as_array(); Arr != nullptr && Arr->size() >= 3u)
    {
        OutV[0] = static_cast<float>((*Arr)[0u].value_or(static_cast<double>(OutV[0])));
        OutV[1] = static_cast<float>((*Arr)[1u].value_or(static_cast<double>(OutV[1])));
        OutV[2] = static_cast<float>((*Arr)[2u].value_or(static_cast<double>(OutV[2])));
    }
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                   IRRADIANCE ENCODER
//------------------------------------------------------------------------------------------------------------------------

SpaceContainerPayload IrradianceEncoder::BuildPayload(
    const IrradianceDocumentModel&     Model,
    const Workspaces::RevisionTracker* OptionalRevision)
{
    SpaceContainerPayload Payload{};
    Payload.SuffixCategory     = SpaceSuffixCategory::Irradiance;
    Payload.SchemaVersion      = 1u;
    Payload.DocumentTitle      = Model.DocumentTitle.empty() ? "UntitledIrradiance" : Model.DocumentTitle;
    Payload.AuthoringWorkspace = "Frontier.GlobalIlluminationWorkspace";

    toml::table MetaTbl{};
    MetaTbl.insert_or_assign("SceneGeometrySignature", static_cast<int64_t>(Model.SceneGeometrySignature));
    MetaTbl.insert_or_assign("SceneLightingSignature", static_cast<int64_t>(Model.SceneLightingSignature));
    MetaTbl.insert_or_assign("SurfelCount",            static_cast<int64_t>(Model.Surfels.size()));
    MetaTbl.insert_or_assign("SurfelStrideBytes",      static_cast<int64_t>(sizeof(BakedIrradianceSurfel64)));
    MetaTbl.insert_or_assign("BounceDepth",            static_cast<int64_t>(Model.BounceDepth));
    MetaTbl.insert_or_assign("BakeFramesAccumulated",  static_cast<int64_t>(Model.BakeFramesAccumulated));
    MetaTbl.insert_or_assign("WorldBoundsMin",         PackFloat3(Model.WorldBoundsMin));
    MetaTbl.insert_or_assign("WorldBoundsMax",         PackFloat3(Model.WorldBoundsMax));
    MetaTbl.insert_or_assign("CompressionCodec",       std::string("Zstd"));
    Payload.DomainManifest.insert_or_assign("SurfelIrradiance", std::move(MetaTbl));

    if (!Model.Surfels.empty())
    {
        const std::size_t RawBytes = Model.Surfels.size() * sizeof(BakedIrradianceSurfel64);
        const std::size_t Bound    = ZSTD_compressBound(RawBytes);

        std::vector<std::byte> CompBuf(Bound);
        const std::size_t CompSize = ZSTD_compress(
            CompBuf.data(),
            CompBuf.size(),
            Model.Surfels.data(),
            RawBytes,
            6);

        BinarySectionBlock AtlasBlock{};
        AtlasBlock.SectionIdentifier = "SurfelAtlas64";
        AtlasBlock.SubFormatTag      = ".SurfelAtlas";

        SurfelAtlasHeader16 Header{};
        Header.Magic             = SurfelAtlasMagic;
        Header.SurfelCount       = static_cast<uint32_t>(Model.Surfels.size());
        Header.UncompressedBytes = static_cast<uint32_t>(RawBytes);

        if (!ZSTD_isError(CompSize) && CompSize < RawBytes)
        {
            Header.VersionAndFlags = SurfelAtlasVersion | (SurfelAtlasFlagZstd << 16u);
            AtlasBlock.PayloadBytes.resize(sizeof(Header) + CompSize);
            std::memcpy(AtlasBlock.PayloadBytes.data(), &Header, sizeof(Header));
            std::memcpy(AtlasBlock.PayloadBytes.data() + sizeof(Header), CompBuf.data(), CompSize);
        }
        else
        {
            Header.VersionAndFlags = SurfelAtlasVersion;
            AtlasBlock.PayloadBytes.resize(sizeof(Header) + RawBytes);
            std::memcpy(AtlasBlock.PayloadBytes.data(), &Header, sizeof(Header));
            std::memcpy(AtlasBlock.PayloadBytes.data() + sizeof(Header), Model.Surfels.data(), RawBytes);
        }

        Payload.BinarySections.push_back(std::move(AtlasBlock));
    }

    if (OptionalRevision != nullptr)
    {
        RevisionEncoder::AttachRevisionSections(*OptionalRevision, Payload);
    }

    return Payload;
}

bool IrradianceEncoder::EncodeToBytes(
    const IrradianceDocumentModel&     Model,
    std::vector<std::byte>&            OutContainerBytes,
    std::string&                       OutDiagnostic,
    const Workspaces::RevisionTracker* OptionalRevision)
{
    const SpaceContainerPayload Payload = BuildPayload(Model, OptionalRevision);
    return SpaceContainerEncoder::EncodeToBytes(Payload, OutContainerBytes, OutDiagnostic);
}

bool IrradianceEncoder::EncodeToFile(
    const std::filesystem::path&       TargetPath,
    const IrradianceDocumentModel&     Model,
    std::string&                       OutDiagnostic,
    const Workspaces::RevisionTracker* OptionalRevision)
{
    const SpaceContainerPayload Payload = BuildPayload(Model, OptionalRevision);
    return SpaceContainerEncoder::EncodeToFile(TargetPath, Payload, OutDiagnostic);
}

//------------------------------------------------------------------------------------------------------------------------
//                                                   IRRADIANCE DECODER
//------------------------------------------------------------------------------------------------------------------------

bool IrradianceDecoder::ExtractModel(
    const SpaceContainerPayload& Payload,
    IrradianceDocumentModel&     OutModel,
    std::string&                 OutDiagnostic,
    Workspaces::RevisionTracker* OptionalOutRevision)
{
    if (Payload.SuffixCategory != SpaceSuffixCategory::Irradiance)
    {
        OutDiagnostic = "Expected .Irradiance container suffix category.";
        return false;
    }

    OutModel = IrradianceDocumentModel{};
    OutModel.DocumentTitle = Payload.DocumentTitle;

    uint32_t ManifestSurfelCount = 0u;
    if (const auto* MetaTbl = Payload.DomainManifest["SurfelIrradiance"].as_table(); MetaTbl != nullptr)
    {
        OutModel.SceneGeometrySignature = static_cast<uint64_t>((*MetaTbl)["SceneGeometrySignature"].value_or(int64_t{ 0 }));
        OutModel.SceneLightingSignature = static_cast<uint64_t>((*MetaTbl)["SceneLightingSignature"].value_or(int64_t{ 0 }));
        ManifestSurfelCount             = static_cast<uint32_t>((*MetaTbl)["SurfelCount"].value_or(int64_t{ 0 }));
        OutModel.BounceDepth            = static_cast<uint32_t>((*MetaTbl)["BounceDepth"].value_or(int64_t{ 4 }));
        OutModel.BakeFramesAccumulated  = static_cast<uint32_t>((*MetaTbl)["BakeFramesAccumulated"].value_or(int64_t{ 16 }));
        UnpackFloat3((*MetaTbl)["WorldBoundsMin"], OutModel.WorldBoundsMin);
        UnpackFloat3((*MetaTbl)["WorldBoundsMax"], OutModel.WorldBoundsMax);
    }

    bool FoundAtlas = false;
    for (const BinarySectionBlock& Section : Payload.BinarySections)
    {
        if (Section.SectionIdentifier == "SurfelAtlas64" && Section.SubFormatTag == ".SurfelAtlas")
        {
            if (Section.PayloadBytes.size() < sizeof(SurfelAtlasHeader16))
            {
                OutDiagnostic = "Truncated SurfelAtlas64 header inside .Irradiance container.";
                return false;
            }
            SurfelAtlasHeader16 Header{};
            std::memcpy(&Header, Section.PayloadBytes.data(), sizeof(Header));

            const uint32_t Ver   = Header.VersionAndFlags & 0xFFFFu;
            const uint32_t Flags = Header.VersionAndFlags >> 16u;
            if (Header.Magic != SurfelAtlasMagic || Ver != SurfelAtlasVersion)
            {
                OutDiagnostic = "Invalid SurfelAtlas64 magic or unsupported schema version inside .Irradiance.";
                return false;
            }

            const std::size_t ExpectedRawBytes = static_cast<std::size_t>(Header.SurfelCount) * sizeof(BakedIrradianceSurfel64);
            if (ExpectedRawBytes != static_cast<std::size_t>(Header.UncompressedBytes) || Header.SurfelCount > 262144u)
            {
                OutDiagnostic = "SurfelAtlas64 uncompressed byte length mismatch or out-of-range surfel count.";
                return false;
            }

            OutModel.Surfels.resize(Header.SurfelCount);
            const std::byte*  DataPtr   = Section.PayloadBytes.data() + sizeof(Header);
            const std::size_t DataBytes = Section.PayloadBytes.size() - sizeof(Header);

            if ((Flags & SurfelAtlasFlagZstd) != 0u)
            {
                const std::size_t DecBytes = ZSTD_decompress(
                    OutModel.Surfels.data(),
                    ExpectedRawBytes,
                    DataPtr,
                    DataBytes);
                if (ZSTD_isError(DecBytes) || DecBytes != ExpectedRawBytes)
                {
                    OutDiagnostic = "Zstd decompression failure in SurfelAtlas64 section of .Irradiance.";
                    return false;
                }
            }
            else
            {
                if (DataBytes != ExpectedRawBytes)
                {
                    OutDiagnostic = "Uncompressed SurfelAtlas64 payload byte length mismatch inside .Irradiance.";
                    return false;
                }
                if (ExpectedRawBytes > 0u)
                {
                    std::memcpy(OutModel.Surfels.data(), DataPtr, ExpectedRawBytes);
                }
            }
            FoundAtlas = true;
        }
    }

    if (ManifestSurfelCount > 0u && !FoundAtlas)
    {
        OutDiagnostic = "Manifest declares surfels but .Irradiance container is missing SurfelAtlas64 section.";
        return false;
    }

    if (OptionalOutRevision != nullptr)
    {
        if (!RevisionDecoder::ExtractRevisionSections(Payload, *OptionalOutRevision, OutDiagnostic))
        {
            return false;
        }
    }

    OutDiagnostic.clear();
    return true;
}

bool IrradianceDecoder::DecodeFromBytes(
    std::span<const std::byte>   ContainerBytes,
    IrradianceDocumentModel&     OutModel,
    std::string&                 OutDiagnostic,
    Workspaces::RevisionTracker* OptionalOutRevision)
{
    SpaceContainerPayload Payload{};
    if (!SpaceContainerDecoder::DecodeFromBytes(ContainerBytes, Payload, OutDiagnostic))
    {
        return false;
    }
    return ExtractModel(Payload, OutModel, OutDiagnostic, OptionalOutRevision);
}

bool IrradianceDecoder::DecodeFromFile(
    const std::filesystem::path& SourcePath,
    IrradianceDocumentModel&     OutModel,
    std::string&                 OutDiagnostic,
    Workspaces::RevisionTracker* OptionalOutRevision)
{
    SpaceContainerPayload Payload{};
    if (!SpaceContainerDecoder::DecodeFromFile(SourcePath, Payload, OutDiagnostic))
    {
        return false;
    }
    return ExtractModel(Payload, OutModel, OutDiagnostic, OptionalOutRevision);
}

} // namespace Frontier::Codecs
