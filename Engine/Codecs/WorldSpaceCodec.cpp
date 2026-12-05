/*============================================================================================================================================
                                                           WORLDSPACECODEC.CPP
============================================================================================================================================*/
// 🧩 Implementation of .WorldSpace Two-Tier Hybrid encoder & decoder (TOML world hierarchy + 64B-aligned packed placement transforms)

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Codecs/WorldSpaceCodec.h"
#include "Engine/Constants/MathConstants.h"

#include <cstring>

namespace Frontier::Codecs
{

namespace
{

[[nodiscard]] toml::array PackWorldVec3(float X, float Y, float Z)
{
    return toml::array{ static_cast<double>(X), static_cast<double>(Y), static_cast<double>(Z) };
}

void UnpackWorldVec3(const toml::node_view<const toml::node>& Node, float& OutX, float& OutY, float& OutZ) noexcept
{
    if (const auto* Arr = Node.as_array(); Arr != nullptr && Arr->size() >= 3u)
    {
        OutX = static_cast<float>((*Arr)[0u].value_or(static_cast<double>(OutX)));
        OutY = static_cast<float>((*Arr)[1u].value_or(static_cast<double>(OutY)));
        OutZ = static_cast<float>((*Arr)[2u].value_or(static_cast<double>(OutZ)));
    }
}

struct PackedWorldPlacementBinaryRow
{
    float    CenterX          = 0.0f;
    float    CenterY          = 0.0f;
    float    CenterZ          = 0.0f;
    float    RotationZDegrees = 0.0f;
    float    ExtentX          = 1.0f;
    float    ExtentY          = 1.0f;
    float    ExtentZ          = 1.0f;
    uint32_t FlagsMask        = 0u;
};
static_assert(sizeof(PackedWorldPlacementBinaryRow) == 32u, "PackedWorldPlacementBinaryRow must equal 32 bytes.");

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                  WORLD SPACE ENCODER
//------------------------------------------------------------------------------------------------------------------------

SpaceContainerPayload WorldSpaceEncoder::BuildPayload(
    const WorldSpaceDocumentModel&     Model,
    const Workspaces::RevisionTracker* OptionalRevision)
{
    SpaceContainerPayload Payload{};
    Payload.SuffixCategory     = SpaceSuffixCategory::WorldSpace;
    Payload.SchemaVersion      = 1u;
    Payload.DocumentTitle      = Model.DocumentTitle.empty() ? "VehicleClearSkyDefault" : Model.DocumentTitle;
    Payload.AuthoringWorkspace = "Frontier.WorldWorkspace";

    toml::table ReferencesSection{};
    ReferencesSection.insert_or_assign("SolarPhotometryPath", Model.SolarPhotometryPath);
    ReferencesSection.insert_or_assign("EnvironmentVolumetricPath", Model.EnvironmentVolumetricPath);
    ReferencesSection.insert_or_assign("RenderSettingsPath", Model.RenderSettingsPath);
    ReferencesSection.insert_or_assign("GeometryPlacementCount", static_cast<int64_t>(Model.GeometryPlacements.size()));
    ReferencesSection.insert_or_assign("AreaLuminaireCount", static_cast<int64_t>(Model.AreaLuminairePlacements.size()));
    ReferencesSection.insert_or_assign("MeasuredLuminaireCount", static_cast<int64_t>(Model.MeasuredLuminairePlacements.size()));
    Payload.DomainManifest.insert_or_assign(".WorldReferences", std::move(ReferencesSection));

    toml::table CameraTbl{};
    CameraTbl.insert_or_assign("CameraOrigin", PackWorldVec3(Model.EditorCamera.CameraOrigin.X, Model.EditorCamera.CameraOrigin.Y, Model.EditorCamera.CameraOrigin.Z));
    CameraTbl.insert_or_assign("TargetPoint", PackWorldVec3(Model.EditorCamera.TargetPoint.X, Model.EditorCamera.TargetPoint.Y, Model.EditorCamera.TargetPoint.Z));
    CameraTbl.insert_or_assign("WorldUpAxis", PackWorldVec3(Model.EditorCamera.WorldUpAxis.X, Model.EditorCamera.WorldUpAxis.Y, Model.EditorCamera.WorldUpAxis.Z));
    CameraTbl.insert_or_assign("VerticalFovRadians", static_cast<double>(Model.EditorCamera.VerticalFovRadians));
    CameraTbl.insert_or_assign("NearClipMeters", static_cast<double>(Model.EditorCamera.NearClipMeters));
    CameraTbl.insert_or_assign("FarClipMeters", static_cast<double>(Model.EditorCamera.FarClipMeters));
    Payload.DomainManifest.insert_or_assign(".EditorCamera", std::move(CameraTbl));

    if (Model.SkyRadianceAuthored || Model.SolarAtmosphereEnabled || Model.SkyAtmosphereEnabled || Model.VolumetricCloudsEnabled)
    {
        toml::table EnvTbl{};
        EnvTbl.insert_or_assign("SkyRadiance", PackWorldVec3(Model.SkyRadiance.R, Model.SkyRadiance.G, Model.SkyRadiance.B));
        EnvTbl.insert_or_assign("SolarAtmosphereEnabled", Model.SolarAtmosphereEnabled);
        EnvTbl.insert_or_assign("SkyAtmosphereEnabled", Model.SkyAtmosphereEnabled);
        EnvTbl.insert_or_assign("VolumetricCloudsEnabled", Model.VolumetricCloudsEnabled);
        Payload.DomainManifest.insert_or_assign(".WorldEnvironment", std::move(EnvTbl));
    }

    if (!Model.MaterialPalettePaths.empty())
    {
        toml::array MatArr{};
        for (const std::string& MatPath : Model.MaterialPalettePaths)
        {
            MatArr.push_back(MatPath);
        }
        Payload.DomainManifest.insert_or_assign("MaterialPalette", std::move(MatArr));
    }

    if (!Model.CameraPresets.empty())
    {
        toml::array CamArr{};
        for (const WorldCameraPresetEntry& Preset : Model.CameraPresets)
        {
            toml::table PTbl{};
            PTbl.insert_or_assign("Label", Preset.Label);
            PTbl.insert_or_assign("CameraOrigin", PackWorldVec3(Preset.Camera.CameraOrigin.X, Preset.Camera.CameraOrigin.Y, Preset.Camera.CameraOrigin.Z));
            PTbl.insert_or_assign("TargetPoint", PackWorldVec3(Preset.Camera.TargetPoint.X, Preset.Camera.TargetPoint.Y, Preset.Camera.TargetPoint.Z));
            PTbl.insert_or_assign("WorldUpAxis", PackWorldVec3(Preset.Camera.WorldUpAxis.X, Preset.Camera.WorldUpAxis.Y, Preset.Camera.WorldUpAxis.Z));
            PTbl.insert_or_assign("VerticalFovRadians", static_cast<double>(Preset.Camera.VerticalFovRadians));
            PTbl.insert_or_assign("NearClipMeters", static_cast<double>(Preset.Camera.NearClipMeters));
            PTbl.insert_or_assign("FarClipMeters", static_cast<double>(Preset.Camera.FarClipMeters));
            CamArr.push_back(std::move(PTbl));
        }
        Payload.DomainManifest.insert_or_assign("CameraPresets", std::move(CamArr));
    }

    if (!Model.GeometryPlacements.empty())
    {
        toml::array PlacementArr{};
        std::vector<PackedWorldPlacementBinaryRow> BinaryRows;
        BinaryRows.reserve(Model.GeometryPlacements.size());

        for (const WorldGeometryPlacementEntry& Entry : Model.GeometryPlacements)
        {
            toml::table Tbl{};
            Tbl.insert_or_assign("PlacementTitle", Entry.PlacementTitle);
            Tbl.insert_or_assign("StableIdentifier", Entry.StableIdentifier);
            if (!Entry.ParentStableIdentifier.empty())
            {
                Tbl.insert_or_assign("ParentStableIdentifier", Entry.ParentStableIdentifier);
            }
            Tbl.insert_or_assign("Subtitle", Entry.Subtitle);
            Tbl.insert_or_assign("AuthorNotes", Entry.AuthorNotes);
            Tbl.insert_or_assign("GeometrySpacePath", Entry.GeometrySpacePath);
            if (!Entry.ComponentSpacePath.empty())
            {
                Tbl.insert_or_assign("ComponentSpacePath", Entry.ComponentSpacePath);
            }
            Tbl.insert_or_assign("PrimaryMaterialPath", Entry.PrimaryMaterialPath);
            Tbl.insert_or_assign("CenterWorld", PackWorldVec3(Entry.CenterWorld.X, Entry.CenterWorld.Y, Entry.CenterWorld.Z));
            Tbl.insert_or_assign("DimensionsMeters", PackWorldVec3(Entry.DimensionsMeters.X, Entry.DimensionsMeters.Y, Entry.DimensionsMeters.Z));
            Tbl.insert_or_assign("RotationXDegrees", static_cast<double>(Entry.RotationXDegrees));
            Tbl.insert_or_assign("RotationYDegrees", static_cast<double>(Entry.RotationYDegrees));
            Tbl.insert_or_assign("RotationZDegrees", static_cast<double>(Entry.RotationZDegrees));
            Tbl.insert_or_assign("UniformScale", static_cast<double>(Entry.UniformScale));
            Tbl.insert_or_assign("NonUniformScale", PackWorldVec3(Entry.NonUniformScale.X, Entry.NonUniformScale.Y, Entry.NonUniformScale.Z));
            Tbl.insert_or_assign("AnalyticalShapeCode", static_cast<int64_t>(Entry.AnalyticalShapeCode));
            Tbl.insert_or_assign("PrimitiveShapeOrdinal", static_cast<int64_t>(Entry.PrimitiveShapeOrdinal));
            Tbl.insert_or_assign("SphericalPrimitive", Entry.SphericalPrimitive);
            Tbl.insert_or_assign("GlassShell", Entry.GlassShell);
            Tbl.insert_or_assign("VisibilityEnabled", Entry.VisibilityEnabled);
            Tbl.insert_or_assign("CastShadows", Entry.CastShadows);
            PlacementArr.push_back(std::move(Tbl));

            PackedWorldPlacementBinaryRow Row{};
            Row.CenterX          = Entry.CenterWorld.X;
            Row.CenterY          = Entry.CenterWorld.Y;
            Row.CenterZ          = Entry.CenterWorld.Z;
            Row.RotationZDegrees = Entry.RotationZDegrees;
            Row.ExtentX          = Entry.DimensionsMeters.X;
            Row.ExtentY          = Entry.DimensionsMeters.Y;
            Row.ExtentZ          = Entry.DimensionsMeters.Z;
            Row.FlagsMask        = (Entry.VisibilityEnabled ? 1u : 0u) |
                                   (Entry.CastShadows ? 2u : 0u) |
                                   (Entry.SphericalPrimitive ? 4u : 0u) |
                                   (Entry.GlassShell ? 8u : 0u);
            BinaryRows.push_back(Row);
        }
        Payload.DomainManifest.insert_or_assign(".WorldPlacement", std::move(PlacementArr));

        BinarySectionBlock TransformBlock{};
        TransformBlock.SectionIdentifier = "WorldPlacementTransforms";
        TransformBlock.SubFormatTag      = ".WorldPlacement";
        const std::size_t ByteLength     = BinaryRows.size() * sizeof(PackedWorldPlacementBinaryRow);
        TransformBlock.PayloadBytes.resize(ByteLength);
        std::memcpy(TransformBlock.PayloadBytes.data(), BinaryRows.data(), ByteLength);
        Payload.BinarySections.push_back(std::move(TransformBlock));
    }

    if (!Model.AreaLuminairePlacements.empty())
    {
        toml::array AreaArr{};
        for (const WorldAreaLuminairePlacement& Area : Model.AreaLuminairePlacements)
        {
            toml::table Tbl{};
            Tbl.insert_or_assign("PlacementTitle", Area.PlacementTitle);
            Tbl.insert_or_assign("PhotometrySpacePath", Area.PhotometrySpacePath);
            Tbl.insert_or_assign("CenterWorld", PackWorldVec3(Area.CenterWorld.X, Area.CenterWorld.Y, Area.CenterWorld.Z));
            Tbl.insert_or_assign("VisibilityEnabled", Area.VisibilityEnabled);
            AreaArr.push_back(std::move(Tbl));
        }
        Payload.DomainManifest.insert_or_assign("AreaLuminaires", std::move(AreaArr));
    }

    if (!Model.MeasuredLuminairePlacements.empty())
    {
        toml::array MeasArr{};
        for (const WorldMeasuredLuminairePlacement& Lum : Model.MeasuredLuminairePlacements)
        {
            toml::table Tbl{};
            Tbl.insert_or_assign("PlacementTitle", Lum.PlacementTitle);
            Tbl.insert_or_assign("PhotometrySpacePath", Lum.PhotometrySpacePath);
            Tbl.insert_or_assign("PositionWorld", PackWorldVec3(Lum.PositionWorld.X, Lum.PositionWorld.Y, Lum.PositionWorld.Z));
            Tbl.insert_or_assign("BeamAxis", PackWorldVec3(Lum.BeamAxis.X, Lum.BeamAxis.Y, Lum.BeamAxis.Z));
            Tbl.insert_or_assign("ZeroAzimuthAxis", PackWorldVec3(Lum.ZeroAzimuthAxis.X, Lum.ZeroAzimuthAxis.Y, Lum.ZeroAzimuthAxis.Z));
            Tbl.insert_or_assign("PeakIntensityRgb", PackWorldVec3(Lum.PeakIntensityRgb.R, Lum.PeakIntensityRgb.G, Lum.PeakIntensityRgb.B));
            Tbl.insert_or_assign("RangeMeters", static_cast<double>(Lum.RangeMeters));
            Tbl.insert_or_assign("RadiusMeters", static_cast<double>(Lum.RadiusMeters));
            MeasArr.push_back(std::move(Tbl));
        }
        Payload.DomainManifest.insert_or_assign("MeasuredLuminaires", std::move(MeasArr));
    }

    if (!Model.Portals.empty())
    {
        auto PackEndpoint = [&](const World::PortalEndpointPose& Ep) -> toml::table
        {
            toml::table T{};
            T.insert_or_assign("CenterWorld", PackWorldVec3(Ep.CenterWorld.X, Ep.CenterWorld.Y, Ep.CenterWorld.Z));
            T.insert_or_assign("RightAxisWorld", PackWorldVec3(Ep.RightAxisWorld.X, Ep.RightAxisWorld.Y, Ep.RightAxisWorld.Z));
            T.insert_or_assign("UpAxisWorld", PackWorldVec3(Ep.UpAxisWorld.X, Ep.UpAxisWorld.Y, Ep.UpAxisWorld.Z));
            T.insert_or_assign("NormalAxisWorld", PackWorldVec3(Ep.NormalAxisWorld.X, Ep.NormalAxisWorld.Y, Ep.NormalAxisWorld.Z));
            T.insert_or_assign("WorldRegionOrdinal", static_cast<int64_t>(Ep.WorldRegionOrdinal));
            T.insert_or_assign("SkyUpperRgb", PackWorldVec3(Ep.SkyUpperRgb.R, Ep.SkyUpperRgb.G, Ep.SkyUpperRgb.B));
            T.insert_or_assign("SkyLowerRgb", PackWorldVec3(Ep.SkyLowerRgb.R, Ep.SkyLowerRgb.G, Ep.SkyLowerRgb.B));
            T.insert_or_assign("SunDirectionWorld", PackWorldVec3(Ep.SunDirectionWorld.X, Ep.SunDirectionWorld.Y, Ep.SunDirectionWorld.Z));
            T.insert_or_assign("SunRadianceRgb", PackWorldVec3(Ep.SunRadianceRgb.R, Ep.SunRadianceRgb.G, Ep.SunRadianceRgb.B));
            T.insert_or_assign("SurfaceFrictionMultiplier", static_cast<double>(Ep.SurfaceFrictionMultiplier));
            T.insert_or_assign("GravityScale", static_cast<double>(Ep.GravityScale));
            return T;
        };

        toml::array PortalArr{};
        for (const World::PortalPairSpecification& P : Model.Portals)
        {
            toml::table Tbl{};
            Tbl.insert_or_assign("Enabled", P.Enabled);
            Tbl.insert_or_assign("Bidirectional", P.Bidirectional);
            Tbl.insert_or_assign("Shape", static_cast<int64_t>(P.Shape));
            Tbl.insert_or_assign("HalfWidthMeters", static_cast<double>(P.HalfWidthMeters));
            Tbl.insert_or_assign("HalfHeightMeters", static_cast<double>(P.HalfHeightMeters));
            Tbl.insert_or_assign("PolygonSides", static_cast<int64_t>(P.PolygonSides));
            Tbl.insert_or_assign("RimThicknessMeters", static_cast<double>(P.RimThicknessMeters));
            Tbl.insert_or_assign("RimColorEntryRgb", PackWorldVec3(P.RimColorEntryRgb.R, P.RimColorEntryRgb.G, P.RimColorEntryRgb.B));
            Tbl.insert_or_assign("RimColorExitRgb", PackWorldVec3(P.RimColorExitRgb.R, P.RimColorExitRgb.G, P.RimColorExitRgb.B));
            if (!P.CustomPolygonUv.empty())
            {
                toml::array UvArr{};
                for (const auto& Uv : P.CustomPolygonUv)
                {
                    toml::array Pair{};
                    Pair.push_back(static_cast<double>(Uv.X));
                    Pair.push_back(static_cast<double>(Uv.Y));
                    UvArr.push_back(std::move(Pair));
                }
                Tbl.insert_or_assign("CustomPolygonUv", std::move(UvArr));
            }
            Tbl.insert_or_assign("Entry", PackEndpoint(P.Entry));
            Tbl.insert_or_assign("Exit", PackEndpoint(P.Exit));
            PortalArr.push_back(std::move(Tbl));
        }
        Payload.DomainManifest.insert_or_assign("Portals", std::move(PortalArr));
    }

    if (OptionalRevision != nullptr)
    {
        RevisionEncoder::AttachRevisionSections(*OptionalRevision, Payload);
    }
    return Payload;
}

bool WorldSpaceEncoder::EncodeToBytes(
    const WorldSpaceDocumentModel&     Model,
    std::vector<std::byte>&            OutContainerBytes,
    std::string&                       OutDiagnostic,
    const Workspaces::RevisionTracker* OptionalRevision)
{
    return SpaceContainerEncoder::EncodeToBytes(BuildPayload(Model, OptionalRevision), OutContainerBytes, OutDiagnostic);
}

bool WorldSpaceEncoder::EncodeToFile(
    const std::filesystem::path&       TargetPath,
    const WorldSpaceDocumentModel&     Model,
    std::string&                       OutDiagnostic,
    const Workspaces::RevisionTracker* OptionalRevision)
{
    SpaceContainerPayload Payload = BuildPayload(Model, OptionalRevision);
    SpaceSuffixCategory   PathCat{};
    std::string           CanonExt{};
    std::string           IgnoreDiag{};
    if (SpaceContainerDecoder::ResolveSuffixCaseInsensitive(TargetPath.extension().string(), PathCat, CanonExt, IgnoreDiag) &&
        (PathCat == SpaceSuffixCategory::WorldSpace || PathCat == SpaceSuffixCategory::InstanceSpace))
    {
        Payload.SuffixCategory = PathCat;
    }
    return SpaceContainerEncoder::EncodeToFile(TargetPath, Payload, OutDiagnostic);
}

//------------------------------------------------------------------------------------------------------------------------
//                                                  WORLD SPACE DECODER
//------------------------------------------------------------------------------------------------------------------------

bool WorldSpaceDecoder::ExtractModel(
    const SpaceContainerPayload& Payload,
    WorldSpaceDocumentModel&     OutModel,
    std::string&                 OutDiagnostic,
    Workspaces::RevisionTracker* OptionalOutRevision)
{
    if (Payload.SuffixCategory != SpaceSuffixCategory::WorldSpace &&
        Payload.SuffixCategory != SpaceSuffixCategory::InstanceSpace)
    {
        OutDiagnostic = "Expected .WorldSpace container category.";
        return false;
    }

    OutModel               = WorldSpaceDocumentModel{};
    OutModel.DocumentTitle = Payload.DocumentTitle;

    const auto* ReferencesSection = Payload.DomainManifest[".WorldReferences"].as_table();
    if (ReferencesSection == nullptr)
    {
        ReferencesSection = Payload.DomainManifest[".WorldHierarchy"].as_table();
    }
    if (ReferencesSection != nullptr)
    {
        OutModel.SolarPhotometryPath       = (*ReferencesSection)["SolarPhotometryPath"].value_or(std::string{});
        OutModel.EnvironmentVolumetricPath = (*ReferencesSection)["EnvironmentVolumetricPath"].value_or(std::string{});
        OutModel.RenderSettingsPath        = (*ReferencesSection)["RenderSettingsPath"].value_or(std::string{});
    }

    if (const auto* CameraTbl = Payload.DomainManifest[".EditorCamera"].as_table())
    {
        UnpackWorldVec3((*CameraTbl)["CameraOrigin"], OutModel.EditorCamera.CameraOrigin.X, OutModel.EditorCamera.CameraOrigin.Y, OutModel.EditorCamera.CameraOrigin.Z);
        UnpackWorldVec3((*CameraTbl)["TargetPoint"], OutModel.EditorCamera.TargetPoint.X, OutModel.EditorCamera.TargetPoint.Y, OutModel.EditorCamera.TargetPoint.Z);
        UnpackWorldVec3((*CameraTbl)["WorldUpAxis"], OutModel.EditorCamera.WorldUpAxis.X, OutModel.EditorCamera.WorldUpAxis.Y, OutModel.EditorCamera.WorldUpAxis.Z);
        OutModel.EditorCamera.VerticalFovRadians = static_cast<float>((*CameraTbl)["VerticalFovRadians"].value_or(Frontier::Constants::QuarterPi));
        OutModel.EditorCamera.NearClipMeters     = static_cast<float>((*CameraTbl)["NearClipMeters"].value_or(0.10));
        OutModel.EditorCamera.FarClipMeters      = static_cast<float>((*CameraTbl)["FarClipMeters"].value_or(5000.0));
    }

    if (const auto* EnvTbl = Payload.DomainManifest[".WorldEnvironment"].as_table())
    {
        UnpackWorldVec3((*EnvTbl)["SkyRadiance"], OutModel.SkyRadiance.R, OutModel.SkyRadiance.G, OutModel.SkyRadiance.B);
        OutModel.SkyRadianceAuthored     = true;
        OutModel.SolarAtmosphereEnabled  = (*EnvTbl)["SolarAtmosphereEnabled"].value_or(false);
        OutModel.SkyAtmosphereEnabled    = (*EnvTbl)["SkyAtmosphereEnabled"].value_or(false);
        OutModel.VolumetricCloudsEnabled = (*EnvTbl)["VolumetricCloudsEnabled"].value_or(false);
    }

    if (const auto* MatArr = Payload.DomainManifest["MaterialPalette"].as_array())
    {
        for (const toml::node& Elem : *MatArr)
        {
            if (const auto S = Elem.value<std::string>(); S.has_value())
            {
                OutModel.MaterialPalettePaths.push_back(*S);
            }
        }
    }

    if (const auto* CamArr = Payload.DomainManifest["CameraPresets"].as_array())
    {
        for (const toml::node& Elem : *CamArr)
        {
            if (const auto* PTbl = Elem.as_table())
            {
                WorldCameraPresetEntry Preset{};
                Preset.Label = (*PTbl)["Label"].value_or(std::string{ "Camera" });
                UnpackWorldVec3((*PTbl)["CameraOrigin"], Preset.Camera.CameraOrigin.X, Preset.Camera.CameraOrigin.Y, Preset.Camera.CameraOrigin.Z);
                UnpackWorldVec3((*PTbl)["TargetPoint"], Preset.Camera.TargetPoint.X, Preset.Camera.TargetPoint.Y, Preset.Camera.TargetPoint.Z);
                UnpackWorldVec3((*PTbl)["WorldUpAxis"], Preset.Camera.WorldUpAxis.X, Preset.Camera.WorldUpAxis.Y, Preset.Camera.WorldUpAxis.Z);
                Preset.Camera.VerticalFovRadians = static_cast<float>((*PTbl)["VerticalFovRadians"].value_or(Frontier::Constants::QuarterPi));
                Preset.Camera.NearClipMeters     = static_cast<float>((*PTbl)["NearClipMeters"].value_or(0.10));
                Preset.Camera.FarClipMeters      = static_cast<float>((*PTbl)["FarClipMeters"].value_or(5000.0));
                OutModel.CameraPresets.push_back(std::move(Preset));
            }
        }
    }

    if (const auto* PlacementArr = Payload.DomainManifest[".WorldPlacement"].as_array())
    {
        for (const toml::node& Elem : *PlacementArr)
        {
            const auto* Tbl = Elem.as_table();
            if (Tbl == nullptr)
            {
                continue;
            }
            WorldGeometryPlacementEntry Entry{};
            Entry.PlacementTitle         = (*Tbl)["PlacementTitle"].value_or(std::string{ "Placement" });
            Entry.StableIdentifier       = (*Tbl)["StableIdentifier"].value_or(std::string{});
            Entry.ParentStableIdentifier = (*Tbl)["ParentStableIdentifier"].value_or(std::string{});
            Entry.Subtitle               = (*Tbl)["Subtitle"].value_or(std::string{});
            Entry.AuthorNotes           = (*Tbl)["AuthorNotes"].value_or(std::string{});
            Entry.GeometrySpacePath     = (*Tbl)["GeometrySpacePath"].value_or(std::string{});
            Entry.ComponentSpacePath    = (*Tbl)["ComponentSpacePath"].value_or(std::string{});
            Entry.PrimaryMaterialPath   = (*Tbl)["PrimaryMaterialPath"].value_or(std::string{});
            UnpackWorldVec3((*Tbl)["CenterWorld"], Entry.CenterWorld.X, Entry.CenterWorld.Y, Entry.CenterWorld.Z);
            UnpackWorldVec3((*Tbl)["DimensionsMeters"], Entry.DimensionsMeters.X, Entry.DimensionsMeters.Y, Entry.DimensionsMeters.Z);
            Entry.RotationXDegrees      = static_cast<float>((*Tbl)["RotationXDegrees"].value_or(0.0));
            Entry.RotationYDegrees      = static_cast<float>((*Tbl)["RotationYDegrees"].value_or(0.0));
            Entry.RotationZDegrees      = static_cast<float>((*Tbl)["RotationZDegrees"].value_or(0.0));
            Entry.UniformScale          = static_cast<float>((*Tbl)["UniformScale"].value_or(1.0));
            UnpackWorldVec3((*Tbl)["NonUniformScale"], Entry.NonUniformScale.X, Entry.NonUniformScale.Y, Entry.NonUniformScale.Z);
            Entry.AnalyticalShapeCode   = static_cast<uint32_t>((*Tbl)["AnalyticalShapeCode"].value_or(int64_t{ 0 }));
            Entry.PrimitiveShapeOrdinal = static_cast<uint32_t>((*Tbl)["PrimitiveShapeOrdinal"].value_or(int64_t{ 0 }));
            Entry.SphericalPrimitive    = (*Tbl)["SphericalPrimitive"].value_or(false);
            Entry.GlassShell            = (*Tbl)["GlassShell"].value_or(false);
            Entry.VisibilityEnabled     = (*Tbl)["VisibilityEnabled"].value_or(true);
            Entry.CastShadows           = (*Tbl)["CastShadows"].value_or(true);
            OutModel.GeometryPlacements.push_back(std::move(Entry));
        }
    }

    if (const auto* AreaArr = Payload.DomainManifest["AreaLuminaires"].as_array())
    {
        for (const toml::node& Elem : *AreaArr)
        {
            if (const auto* Tbl = Elem.as_table())
            {
                WorldAreaLuminairePlacement Area{};
                Area.PlacementTitle      = (*Tbl)["PlacementTitle"].value_or(std::string{ "AreaLuminaire" });
                Area.PhotometrySpacePath = (*Tbl)["PhotometrySpacePath"].value_or(std::string{});
                UnpackWorldVec3((*Tbl)["CenterWorld"], Area.CenterWorld.X, Area.CenterWorld.Y, Area.CenterWorld.Z);
                Area.VisibilityEnabled   = (*Tbl)["VisibilityEnabled"].value_or(true);
                OutModel.AreaLuminairePlacements.push_back(std::move(Area));
            }
        }
    }

    if (const auto* MeasArr = Payload.DomainManifest["MeasuredLuminaires"].as_array())
    {
        for (const toml::node& Elem : *MeasArr)
        {
            if (const auto* Tbl = Elem.as_table())
            {
                WorldMeasuredLuminairePlacement Lum{};
                Lum.PlacementTitle      = (*Tbl)["PlacementTitle"].value_or(std::string{ "MeasuredLuminaire" });
                Lum.PhotometrySpacePath = (*Tbl)["PhotometrySpacePath"].value_or(std::string{});
                UnpackWorldVec3((*Tbl)["PositionWorld"], Lum.PositionWorld.X, Lum.PositionWorld.Y, Lum.PositionWorld.Z);
                UnpackWorldVec3((*Tbl)["BeamAxis"], Lum.BeamAxis.X, Lum.BeamAxis.Y, Lum.BeamAxis.Z);
                UnpackWorldVec3((*Tbl)["ZeroAzimuthAxis"], Lum.ZeroAzimuthAxis.X, Lum.ZeroAzimuthAxis.Y, Lum.ZeroAzimuthAxis.Z);
                UnpackWorldVec3((*Tbl)["PeakIntensityRgb"], Lum.PeakIntensityRgb.R, Lum.PeakIntensityRgb.G, Lum.PeakIntensityRgb.B);
                Lum.RangeMeters  = static_cast<float>((*Tbl)["RangeMeters"].value_or(24.0));
                Lum.RadiusMeters = static_cast<float>((*Tbl)["RadiusMeters"].value_or(0.06));
                OutModel.MeasuredLuminairePlacements.push_back(std::move(Lum));
            }
        }
    }

    if (const auto* PortalArr = Payload.DomainManifest["Portals"].as_array())
    {
        auto UnpackEndpoint = [&](const toml::table* T, World::PortalEndpointPose& Ep)
        {
            if (T == nullptr)
            {
                return;
            }
            UnpackWorldVec3((*T)["CenterWorld"], Ep.CenterWorld.X, Ep.CenterWorld.Y, Ep.CenterWorld.Z);
            UnpackWorldVec3((*T)["RightAxisWorld"], Ep.RightAxisWorld.X, Ep.RightAxisWorld.Y, Ep.RightAxisWorld.Z);
            UnpackWorldVec3((*T)["UpAxisWorld"], Ep.UpAxisWorld.X, Ep.UpAxisWorld.Y, Ep.UpAxisWorld.Z);
            UnpackWorldVec3((*T)["NormalAxisWorld"], Ep.NormalAxisWorld.X, Ep.NormalAxisWorld.Y, Ep.NormalAxisWorld.Z);
            Ep.WorldRegionOrdinal = static_cast<uint32_t>((*T)["WorldRegionOrdinal"].value_or(int64_t{ 0 }));
            UnpackWorldVec3((*T)["SkyUpperRgb"], Ep.SkyUpperRgb.R, Ep.SkyUpperRgb.G, Ep.SkyUpperRgb.B);
            UnpackWorldVec3((*T)["SkyLowerRgb"], Ep.SkyLowerRgb.R, Ep.SkyLowerRgb.G, Ep.SkyLowerRgb.B);
            UnpackWorldVec3((*T)["SunDirectionWorld"], Ep.SunDirectionWorld.X, Ep.SunDirectionWorld.Y, Ep.SunDirectionWorld.Z);
            UnpackWorldVec3((*T)["SunRadianceRgb"], Ep.SunRadianceRgb.R, Ep.SunRadianceRgb.G, Ep.SunRadianceRgb.B);
            Ep.SurfaceFrictionMultiplier = static_cast<float>((*T)["SurfaceFrictionMultiplier"].value_or(1.0));
            Ep.GravityScale              = static_cast<float>((*T)["GravityScale"].value_or(1.0));
        };

        for (const toml::node& Elem : *PortalArr)
        {
            if (const auto* Tbl = Elem.as_table())
            {
                World::PortalPairSpecification P{};
                P.Enabled            = (*Tbl)["Enabled"].value_or(true);
                P.Bidirectional      = (*Tbl)["Bidirectional"].value_or(true);
                P.Shape              = static_cast<World::PortalApertureShapeCategory>((*Tbl)["Shape"].value_or(int64_t{ 0 }));
                P.HalfWidthMeters    = static_cast<float>((*Tbl)["HalfWidthMeters"].value_or(2.60));
                P.HalfHeightMeters   = static_cast<float>((*Tbl)["HalfHeightMeters"].value_or(1.65));
                P.PolygonSides       = static_cast<uint32_t>((*Tbl)["PolygonSides"].value_or(int64_t{ 6 }));
                P.RimThicknessMeters = static_cast<float>((*Tbl)["RimThicknessMeters"].value_or(0.12));
                UnpackWorldVec3((*Tbl)["RimColorEntryRgb"], P.RimColorEntryRgb.R, P.RimColorEntryRgb.G, P.RimColorEntryRgb.B);
                UnpackWorldVec3((*Tbl)["RimColorExitRgb"], P.RimColorExitRgb.R, P.RimColorExitRgb.G, P.RimColorExitRgb.B);
                if (const auto* UvArr = (*Tbl)["CustomPolygonUv"].as_array())
                {
                    for (const toml::node& UvElem : *UvArr)
                    {
                        if (const auto* Pair = UvElem.as_array(); Pair != nullptr && Pair->size() >= 2u)
                        {
                            P.CustomPolygonUv.push_back({
                                static_cast<float>((*Pair)[0].value_or(0.0)),
                                static_cast<float>((*Pair)[1].value_or(0.0)),
                            });
                        }
                    }
                }
                UnpackEndpoint((*Tbl)["Entry"].as_table(), P.Entry);
                UnpackEndpoint((*Tbl)["Exit"].as_table(), P.Exit);
                P.NormalizeAxes();
                OutModel.Portals.push_back(std::move(P));
            }
        }
    }

    for (const BinarySectionBlock& Section : Payload.BinarySections)
    {
        if (Section.SectionIdentifier == "WorldPlacementTransforms" && Section.SubFormatTag == ".WorldPlacement")
        {
            if (Section.PayloadBytes.size() != OutModel.GeometryPlacements.size() * sizeof(PackedWorldPlacementBinaryRow))
            {
                OutDiagnostic = "WorldPlacementTransforms binary row count mismatch inside .WorldSpace.";
                return false;
            }
        }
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

bool WorldSpaceDecoder::DecodeFromBytes(
    std::span<const std::byte>   ContainerBytes,
    WorldSpaceDocumentModel&     OutModel,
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

bool WorldSpaceDecoder::DecodeFromFile(
    const std::filesystem::path& SourcePath,
    WorldSpaceDocumentModel&     OutModel,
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
