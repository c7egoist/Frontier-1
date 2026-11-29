/*============================================================================================================================================
                                                              IRRADIANCECODEC.H
============================================================================================================================================*/
// 🧩 .Irradiance Two-Tier Hybrid encoder & decoder for Adaptive 3D Surfel GI baking, Zstd-compressed 64B-aligned SurfelAtlas persistence

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Codecs/RevisionCodec.h"
#include "Engine/Codecs/SpaceContainerCodec.h"

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace Frontier::Codecs
{

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

// Compact 64-byte baked 3D surfel record persisted inside .Irradiance (.SurfelAtlas binary section).
struct alignas(16) BakedIrradianceSurfel64
{
    float    Position[3]      { 0.0f, 0.0f, 0.0f }; // [m]    - World-space surfel center
    float    Radius           = 0.25f;              // [m]    - Adaptive surfel disk radius (> 0 = valid)
    float    Normal[3]        { 0.0f, 1.0f, 0.0f }; // [-]    - Unit surface normal
    float    SampleConfidence = 0.0f;               // [-]    - Converged MSME frame weight / confidence
    float    IrradianceRgb[3] { 0.0f, 0.0f, 0.0f }; // [rad]  - Cosine-averaged incoming radiance (E/pi)
    float    VarianceLuma     = 0.0f;               // [-]    - Converged MSME scalar variance
    float    AlbedoRgb[3]     { 0.5f, 0.5f, 0.5f }; // [-]    - Surface diffuse albedo at surfel location
    uint32_t CascadeAndFlags  = 0u;                 // [mask] - bits 0..7=CascadeLevel, bit8=BakedStatic, bits 16..31=MaterialSlot
};
static_assert(sizeof(BakedIrradianceSurfel64) == 64u, "BakedIrradianceSurfel64 must be exactly 64 bytes");

struct IrradianceDocumentModel
{
    std::string                          DocumentTitle          { "UntitledIrradiance" };
    uint64_t                             SceneGeometrySignature = 0ull;
    uint64_t                             SceneLightingSignature = 0ull;
    uint32_t                             BounceDepth            = 4u;
    uint32_t                             BakeFramesAccumulated  = 16u;
    float                                WorldBoundsMin[3]      { 0.0f, 0.0f, 0.0f };
    float                                WorldBoundsMax[3]      { 0.0f, 0.0f, 0.0f };
    std::vector<BakedIrradianceSurfel64> Surfels                {};
};

class IrradianceEncoder
{
public:
    [[nodiscard]] static SpaceContainerPayload BuildPayload(
        const IrradianceDocumentModel&     Model,
        const Workspaces::RevisionTracker* OptionalRevision = nullptr);

    [[nodiscard]] static bool EncodeToBytes(
        const IrradianceDocumentModel&     Model,
        std::vector<std::byte>&            OutContainerBytes,
        std::string&                       OutDiagnostic,
        const Workspaces::RevisionTracker* OptionalRevision = nullptr);

    [[nodiscard]] static bool EncodeToFile(
        const std::filesystem::path&       TargetPath,
        const IrradianceDocumentModel&     Model,
        std::string&                       OutDiagnostic,
        const Workspaces::RevisionTracker* OptionalRevision = nullptr);
};

class IrradianceDecoder
{
public:
    [[nodiscard]] static bool ExtractModel(
        const SpaceContainerPayload& Payload,
        IrradianceDocumentModel&     OutModel,
        std::string&                 OutDiagnostic,
        Workspaces::RevisionTracker* OptionalOutRevision = nullptr);

    [[nodiscard]] static bool DecodeFromBytes(
        std::span<const std::byte>   ContainerBytes,
        IrradianceDocumentModel&     OutModel,
        std::string&                 OutDiagnostic,
        Workspaces::RevisionTracker* OptionalOutRevision = nullptr);

    [[nodiscard]] static bool DecodeFromFile(
        const std::filesystem::path& SourcePath,
        IrradianceDocumentModel&     OutModel,
        std::string&                 OutDiagnostic,
        Workspaces::RevisionTracker* OptionalOutRevision = nullptr);
};

} // namespace Frontier::Codecs
