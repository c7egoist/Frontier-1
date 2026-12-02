/*============================================================================================================================================
                                                            SHOWCASEGALLERYSCENE.H
============================================================================================================================================*/
// 🧩 Default & Blank World Scenes, EditorCamera, and OutlinerPanel bidirectional registration

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Components/Panes/OutlinerPanel.h"
#include "Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.h"
#include "Engine/GeometrySpace/Network/PolygonNetwork.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace Frontier
{
class ThumbnailSheetRepository;
}

namespace Frontier::GeometricRaster
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class ShowcasePrimitiveShape : uint8_t
{
    Box      = 0u, // [-] - Analytical box / slab primitive
    Sphere   = 1u, // [-] - Analytical UV sphere primitive
    Cylinder = 2u, // [-] - Analytical cylinder frustum (equal top & foot radii)
    Cone     = 3u, // [-] - Analytical cone frustum (tapered apex)
    Torus    = 4u, // [-] - Analytical torus ring primitive
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct ShowcaseGeometryAsset
{
    GeometrySpace::PolygonNetwork                  Network  {}; // [-] - Authored polygon network primitive
    SpatialAcceleration::ClusterPyramid            Pyramid  {}; // [-] - Built 3-level cluster pyramid
};

struct CachedLocalSmoothTriangle
{
    Mathematics::Axis3D Corner0 {};                     // [m]   - Local-space triangle vertex 0 (centered at object origin)
    Mathematics::Axis3D Corner1 {};                     // [m]   - Local-space triangle vertex 1
    Mathematics::Axis3D Corner2 {};                     // [m]   - Local-space triangle vertex 2
    Mathematics::Axis3D Normal0 { 0.0f, 0.0f, 1.0f };   // [-]   - Precomputed creased smooth normal at Corner0
    Mathematics::Axis3D Normal1 { 0.0f, 0.0f, 1.0f };   // [-]   - Precomputed creased smooth normal at Corner1
    Mathematics::Axis3D Normal2 { 0.0f, 0.0f, 1.0f };   // [-]   - Precomputed creased smooth normal at Corner2
    uint16_t            MaterialSlotOverride = 0xFFFFu; // [idx] - Optional per-triangle CompactMaterialRegister slot (0xFFFF = Obj.MaterialSlot)
};

struct ShowcaseWorldAssetEntry
{
    std::string            Title                  {};                        // [-]   - Outliner & scene entry title
    std::string            StableIdentifier       {};                        // [-]   - Stable scene outliner row identifier
    std::string            ParentStableIdentifier {};                        // [-]   - Optional parent StableIdentifier for hierarchy
    std::string            MaterialTitle          {};                        // [-]   - Assigned OpenPBR material identifier
    std::string            Subtitle             {};                          // [-]   - Outliner secondary summary caption
    std::string            AuthorNotes          {};                          // [-]   - Authored inspector documentation
    Mathematics::Axis3D    CenterWorld          {};                          // [m]   - World-space center coordinate
    Mathematics::Scalar3D  DimensionsMeters     {};                          // [m]   - Full X/Y/Z extent in meters
    Mathematics::Scalar3D  AuthoredDimensions   {};                          // [m]   - Base unscaled X/Y/Z extent in meters
    float                  RotationXDegrees     = 0.0f;                      // [deg] - Rigid roll rotation around +X axis
    float                  RotationYDegrees     = 0.0f;                      // [deg] - Rigid pitch rotation around +Y axis
    float                  RotationZDegrees     = 0.0f;                      // [deg] - Rigid yaw rotation around +Z axis
    uint16_t               MaterialSlot         = 0u;                        // [idx] - CompactMaterialRegister slot
    uint32_t               ClusterInstanceIndex = 0u;                        // [idx] - Index in Scene.ClusterInstances
    bool                   GlassShell           = false;                     // [-]   - True for 2-layer Abbe glass peel
    bool                   SphericalPrimitive   = false;                     // [-]   - Sphere vs box primitive marker
    bool                   DedicatedMaterial    = false;                     // [-]   - True once given an isolated material slot
    ShowcasePrimitiveShape PrimitiveShape       = ShowcasePrimitiveShape::Box; // [-] - Underlying analytical primitive shape
    OutlinerSlotToken      SlotToken            {};                          // [id]  - Registered OutlinerPanel slot token
    std::vector<CachedLocalSmoothTriangle> LocalSmoothTriangles {};          // [-]   - Cached local triangles & 49-deg smooth normals
};

struct ShowcaseAreaLightLink
{
    OutlinerSlotToken      SlotToken                  {};                        // [id]  - Bound OutlinerPanel light slot token
    uint32_t               AreaLightIndex             = 0u;                      // [idx] - Index in Scene.AreaLights
    Mathematics::LinearRGB BaseEmittedRadiance        { 7.5f, 6.6f, 5.4f };      // [nit] - Enabled radiance when visible
    int32_t                CoupledDiffuserEntryIndex  = -1;                      // [idx] - Optional physical luminaire diffuser mesh coupled to this light
    bool                   DiffuserSuppressedByLight  = false;                   // [-]   - True while light hide/delete suppressed the coupled diffuser
};

struct ShowcasePhotometricLightLink
{
    OutlinerSlotToken      SlotToken                  {};                        // [id]  - Bound OutlinerPanel photometric IES light slot token
    uint32_t               RadiatorIndex              = 0u;                      // [idx] - Index in Scene.PhotometricRadiators
    Mathematics::LinearRGB BasePeakIntensityRgb       { 16.0f, 15.0f, 13.0f };   // [cd]  - Enabled peak intensity when visible
    int32_t                CoupledDiffuserEntryIndex  = -1;                      // [idx] - Optional physical luminaire fixture mesh coupled to this lamp
    bool                   DiffuserSuppressedByLight  = false;                   // [-]   - True while lamp hide/delete suppressed the coupled fixture
};

struct ShowcaseHierarchyPoseSnapshot
{
    OutlinerSlotToken   Token       {};
    Mathematics::Axis3D Position    { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D RotationDeg { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D Scale       { 1.0f, 1.0f, 1.0f };
};

struct ShowcaseWorldSceneBundle
{
    std::array<ShowcaseGeometryAsset, 8u>                  GeometryAssets          {}; // [-] - Persistent canonical cluster pyramid owners
    std::vector<std::unique_ptr<ShowcaseGeometryAsset>>    DynamicGeometryAssets   {}; // [-] - Heap-stable dynamically constructed geometry
    WorldSceneSpecification                                Scene                   {}; // [-] - Complete world scene specification
    PerspectiveCameraBasis                                 EditorCamera            {}; // [-] - Canonical EditorCamera navigation frame
    std::vector<ShowcaseWorldAssetEntry>                   Objects                 {}; // [-] - Registered gallery & constructed geometry
    std::vector<ShowcaseAreaLightLink>                     AreaLightBindings       {}; // [-] - Registered LTC polygonal area lights
    std::vector<ShowcasePhotometricLightLink>              PhotometricLightBindings{}; // [-] - Registered IES photometric radiators
    std::vector<ShowcaseHierarchyPoseSnapshot>             HierarchyPoseSnapshots  {}; // [-] - Cached Outliner transforms for fast child propagation

    OutlinerSlotToken                                      ShowcaseFolderToken  {}; // [id] - "Showcase" collection folder token
    OutlinerSlotToken                                      CamerasFolderToken   {}; // [id] - "Cameras" collection folder token
    OutlinerSlotToken                                      WorldFolderToken     {}; // [id] - "World" collection folder token
    OutlinerSlotToken                                      LightingFolderToken  {}; // [id] - "Lighting" collection folder token
    OutlinerSlotToken                                      EditorCameraToken     {}; // [id] - "Editor Camera" entry token
    OutlinerSlotToken                                      SunEmitterToken       {}; // [id] - "Sun" directional emitter token
    OutlinerSlotToken                                      MoonBodyToken         {}; // [id] - "Moon" multi-instance lunar disc token
    OutlinerSlotToken                                      StarfieldToken        {}; // [id] - "Stars" procedural starfield token
    OutlinerSlotToken                                      VolumetricCloudsToken {}; // [id] - "Volumetric Clouds" planetary cloud deck token
    OutlinerSlotToken                                      LocalCloudToken       {}; // [id] - "Local Cloud" bounded 3D cloud box token
    OutlinerSlotToken                                      CeilingSoftboxToken   {}; // [id] - "Ceiling Softbox" LTC quad light token
};

//------------------------------------------------------------------------------------------------------------------------
//                                                  FUNCTION PROTOTYPES
//------------------------------------------------------------------------------------------------------------------------

// Constructs a blank scene: single Ground Plane under a clear daylight sky (used for new projects)
void BuildBlankPlaneSkyScene(
    ShowcaseWorldSceneBundle& OutBundle,
    uint32_t                  ViewportWidthPx  = 640u,
    uint32_t                  ViewportHeightPx = 336u);

// Constructs the minimal Default Editor Scene: ControlVehicle ONLY, Clear Sky, and Ground Plane
void BuildVehicleClearSkyDefaultScene(
    ShowcaseWorldSceneBundle& OutBundle,
    uint32_t                  ViewportWidthPx  = 640u,
    uint32_t                  ViewportHeightPx = 336u);

// Loads any .WorldSpace scene hierarchy + linked .GeometrySpace/.MaterialSpace/.PhotometrySpace/.VolumetricSpace assets
[[nodiscard]] bool LoadWorldSceneFromSpaceFile(
    const std::filesystem::path& WorldSpacePath,
    const std::filesystem::path& RepositoryRoot,
    ShowcaseWorldSceneBundle&    OutBundle,
    uint32_t                     ViewportWidthPx,
    uint32_t                     ViewportHeightPx,
    std::string&                 OutDiagnostic);

// Registers all Showcase Gallery folders, 10 geometry entries, EditorCamera, Sun, and Ceiling Softbox in OutlinerPanel
void RegisterShowcaseGalleryInOutliner(
    OutlinerPanel&            TargetOutliner,
    ShowcaseWorldSceneBundle& InOutBundle,
    bool                      PreserveConstructTemplates = false);

// Synchronizes OutlinerPanel visibility, shadow-caster switches, and transforms back into ShowcaseWorldSceneBundle
bool SynchronizeShowcaseGalleryFromOutliner(
    const OutlinerPanel&      SourceOutliner,
    ShowcaseWorldSceneBundle& InOutBundle,
    bool                      DeferCpuAcceleration = false);

// Propagates parent Outliner transform deltas (3D rotation, scale, translation) top-down to nested children.
// When `PhysicsOwnsRigidGeometry` is true, only non-rigid children (lights/cameras) inherit parent motion unless
// `GizmoDraggedRoot` is an ancestor of the child.
bool PropagateShowcaseOutlinerHierarchyPoses(
    OutlinerPanel&            InOutOutliner,
    ShowcaseWorldSceneBundle& InOutBundle,
    bool                      PhysicsOwnsRigidGeometry = false,
    OutlinerSlotToken         GizmoDraggedRoot         = {},
    std::vector<OutlinerSlotToken>* OptionalOutMovedSlots = nullptr);

// Live bidirectional sync: adopts newly constructed Outliner entries, prunes deleted entries, and reports BVH rebuild need
bool SynchronizeShowcaseGallerySceneLive(
    OutlinerPanel&            InOutOutliner,
    ShowcaseWorldSceneBundle& InOutBundle,
    bool&                     OutRequiresAccelerationRebuild,
    bool                      DeferCpuAccelerationForGpuDynamic = false,
    bool                      PhysicsOwnsRigidGeometry          = false,
    OutlinerSlotToken         GizmoDraggedRoot                  = {});

// Rebuilds SceneTree (WideBoundingTree) across all visible opaque geometry
void RebuildShowcaseSceneAcceleration(ShowcaseWorldSceneBundle& InOutBundle);

// Constructs a new analytical primitive directly in Showcase folder + OutlinerPanel and compiles its geometry
OutlinerSlotToken ConstructShowcasePrimitiveInOutliner(
    OutlinerPanel&            InOutOutliner,
    ShowcaseWorldSceneBundle& InOutBundle,
    ShowcasePrimitiveShape    Shape,
    Mathematics::Axis3D       WorldPosition);

// Assigns an sRGB ColourCodex swatch to the target entry's OpenPBR BaseColor (or FolderTint on folders)
bool AssignShowcaseEntryBaseColor(
    OutlinerPanel&            InOutOutliner,
    ShowcaseWorldSceneBundle& InOutBundle,
    OutlinerSlotToken         TargetSlot,
    ColorRgba                 SrgbSwatchColor,
    std::string_view          SwatchAlias = {});

// Assigns an authored OpenPBR SurfaceMaterial preset to the target entry (with optional glass shell toggle)
bool AssignShowcaseEntryMaterial(
    OutlinerPanel&                        InOutOutliner,
    ShowcaseWorldSceneBundle&             InOutBundle,
    OutlinerSlotToken                     TargetSlot,
    const MaterialSpace::SurfaceMaterial& NextMaterial,
    std::string_view                      MaterialAlias = {});

// Builds an OpenPBR SurfaceMaterial matching a ContentBrowser material preset title and sRGB preview tint
[[nodiscard]] MaterialSpace::SurfaceMaterial BuildMaterialFromContentPreset(
    std::string_view DisplayTitle,
    ColorRgba        PreviewTint) noexcept;

// Constructs a named ContentBrowser geometry/camera/photometry model at WorldPosition in Outliner + ShowcaseWorldSceneBundle
OutlinerSlotToken ConstructShowcaseModelInOutliner(
    OutlinerPanel&            InOutOutliner,
    ShowcaseWorldSceneBundle& InOutBundle,
    std::string_view          DisplayTitle,
    ColorRgba                 PreviewTint,
    Mathematics::Axis3D       WorldPosition,
    OutlinerSlotToken         ExplicitEnclosure = {});

// Exact triangle-level 3D ray pick against visible Showcase geometry and area lights for NormalizedU/V in [0, 1]
[[nodiscard]] OutlinerSlotToken PickShowcaseGalleryEntryAtUv(
    const OutlinerPanel&            SourceOutliner,
    const ShowcaseWorldSceneBundle& Bundle,
    float                           NormalizedU,
    float                           NormalizedV,
    float*                          OutHitDistanceMeters = nullptr) noexcept;

// Depth-gated analytical pick against visible AreaLight quad handles; wins only if strictly closer than MaxDistanceMeters
[[nodiscard]] OutlinerSlotToken PickShowcaseAreaLightAtUv(
    const OutlinerPanel&            SourceOutliner,
    const ShowcaseWorldSceneBundle& Bundle,
    float                           NormalizedU,
    float                           NormalizedV,
    float                           MaxDistanceMeters,
    float*                          OutHitDistanceMeters = nullptr) noexcept;

// Raycasts the gallery floor / scene surfaces at NormalizedU/V in [0, 1] for Z-up (+Z) surface placement
[[nodiscard]] Mathematics::Axis3D RaycastShowcasePlacementAtUv(
    const ShowcaseWorldSceneBundle& Bundle,
    float                           NormalizedU,
    float                           NormalizedV,
    float                           HalfHeightMeters) noexcept;

// Captures real GPU OpenPBR 128x128 mesh screenshots for placed GeometryVolume rows in OutlinerPanel;
// lights, cameras, folders, layers, and environment rows retain OutlinerNoIconTile (crisp SVG icons).
uint32_t BakeShowcaseOutlinerIcons(
    OutlinerPanel&                  InOutOutliner,
    const ShowcaseWorldSceneBundle& Bundle,
    ThumbnailSheetRepository&       InOutRepository);

// Captures or refreshes a single placed GeometryVolume row's GPU OpenPBR mesh screenshot icon
bool BakeSingleShowcaseOutlinerIcon(
    OutlinerPanel&                  InOutOutliner,
    const ShowcaseWorldSceneBundle& Bundle,
    ThumbnailSheetRepository&       InOutRepository,
    OutlinerSlotToken               TargetToken);

} // namespace Frontier::GeometricRaster
