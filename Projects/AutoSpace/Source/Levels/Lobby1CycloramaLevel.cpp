/*============================================================================================================================================
                                                       LOBBY1CYCLORAMALEVEL.CPP
============================================================================================================================================*/
// 🧩 Lobby 1 · Studio Lobby · Cyclorama population inside single MainWorld.WorldSpace level

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Source/Levels/StudioLobbyWorldBuilder.h"

#include "Engine/Constants/MathConstants.h"

namespace AutoSpace
{

void BuildLobby1CycloramaLevel(IStudioLobbySceneBuilderContext& Ctx, const LobbyPolicy& Policy)
{
    using namespace Frontier;
    using namespace Frontier::GeometricRaster;
    using namespace Frontier::Mathematics;
    using namespace Frontier::World;

    const auto& Palette         = Ctx.InspectMaterialPalette();
    auto&       Scene           = Ctx.AccessWorldScene();

    const Axis3D HeroAimHtml { 0.0f, 0.88f, -0.15f };
    const Axis3D HeroAimZUp  = ConvertHtmlPositionToWorldZUp(HeroAimHtml.X, HeroAimHtml.Y, HeroAimHtml.Z);

    // 1. Vehicles Folder (3 vehicles matching StudioLobbyRows — each split into Chassis + 4 articulated Wheels)
    const InstanceToken VehiclesFolder = Ctx.CreateFolderEntry("Vehicles", "Studio vehicle lineup · 3 vehicles", {});
    {
        const uint16_t HeroPaint = RegisterVehicleBodyPaintMaterial(Scene.MaterialRegister, "ObsidianGloss", SrgbHexToLinearRgb(0x111319), 0.84f, 0.13f, 1.00f);
        const uint16_t HeroBrake = RegisterVehicleBodyPaintMaterial(Scene.MaterialRegister, "HeroCrimsonCaliper", SrgbHexToLinearRgb(0xb81d24), 0.35f, 0.20f, 0.85f);
        AppendSplitControlVehicleToLobby(
            Ctx,
            "vehicle-hero",
            "Hero Coupe · Cyclorama",
            "ControlledIntegrator · Center hero vehicle under overhead softbox",
            ConvertHtmlPositionToWorldZUp(0.0f, 0.026f, -0.15f),
            { 0.76f, -16.0f, 0.0f, 0.0f },
            HeroPaint,
            HeroBrake,
            VehiclesFolder,
            true);
        Ctx.IncrementVehicleCount();

        const uint16_t Gt3Paint = RegisterVehicleBodyPaintMaterial(Scene.MaterialRegister, "AlpineGT3White", SrgbHexToLinearRgb(0xeceff3), 0.18f, 0.16f, 0.98f);
        AppendSplitControlVehicleToLobby(
            Ctx,
            "vehicle-gt3",
            "Alpine GT · Outer Left Bay",
            "ControlledIntegrator · Parked outside cyclorama on outer slate floor",
            ConvertHtmlPositionToWorldZUp(-12.2f, 0.0f, 4.8f),
            { 0.74f, -24.0f, 0.0f, 0.0f },
            Gt3Paint,
            HeroBrake,
            VehiclesFolder,
            true);
        Ctx.IncrementVehicleCount();

        const uint16_t TourerPaint = RegisterVehicleBodyPaintMaterial(Scene.MaterialRegister, "LiquidTitanium", SrgbHexToLinearRgb(0x9ca5b4), 0.92f, 0.18f, 0.96f);
        const uint16_t GoldBrake   = RegisterVehicleBodyPaintMaterial(Scene.MaterialRegister, "GoldCaliper", SrgbHexToLinearRgb(0xd49b24), 0.55f, 0.22f, 0.88f);
        AppendSplitControlVehicleToLobby(
            Ctx,
            "vehicle-tourer",
            "Liquid Tourer · Outer Right Bay",
            "ControlledIntegrator · Parked outside cyclorama on outer slate floor",
            ConvertHtmlPositionToWorldZUp(12.2f, 0.0f, 4.8f),
            { 0.74f, -156.0f, 0.0f, 0.0f },
            TourerPaint,
            GoldBrake,
            VehiclesFolder,
            true);
        Ctx.IncrementVehicleCount();
    }

    // 2. Studio Architecture Folder
    const InstanceToken ArchFolder = Ctx.CreateFolderEntry("Studio Architecture", "Cyclorama cove, glossy slate floor, ceiling truss", {});
    {
        (void)Ctx.AppendSurfaceEntity(
            "studio-cyclorama", "Cyclorama Infinity Cove",
            "Procedural studio.cyclorama · seamless matte cove",
            BuildCycloramaSurface({ 18.0f, 13.5f, 7.0f, 2.2f, true }, Palette),
            ConvertHtmlPositionToWorldZUp(0.0f, 0.0f, -0.8f),
            Palette.Resolve(StudioMaterialCode::Cyclorama), ArchFolder, true);

        (void)Ctx.AppendSurfaceEntity(
            "studio-floor", "Glossy Slate Studio Floor",
            "Procedural studio.tiled_floor · uniform dark reflective slate floor",
            BuildTiledFloorSurface({ 48.0f, 40.0f, 1.5f, false }, Palette),
            ConvertHtmlPositionToWorldZUp(0.0f, 0.0f, 0.0f),
            Palette.Resolve(StudioMaterialCode::TiledFloor), ArchFolder, false);

        (void)Ctx.AppendSurfaceEntity(
            "studio-ceiling", "Ribbed Ceiling & Truss",
            "Procedural studio.ceiling_truss · overhead grid & steel ribs",
            BuildCeilingTrussSurface({ 34.0f, 28.0f, 7.25f, 16u, true }, Palette),
            ConvertHtmlPositionToWorldZUp(0.0f, 0.0f, -0.5f),
            Palette.Resolve(StudioMaterialCode::CeilingRib), ArchFolder, false);
    }

    // 3. Lighting Rigs Folder (5 physical SolidArc B-rep rigs + 3 Area + 2 IES luminaires)
    const InstanceToken LightingFolder = Ctx.CreateFolderEntry("Lights", "Hierarchical SolidArc CAD stands, modifiers & native lights", {});
    if (Policy.EnableStudioLightingRigs)
    {
        // Overhead Softbox Bank -> Rect Area Light
        {
            const InstanceToken SbParentTok = Ctx.AppendSurfaceEntity(
                "rig-softbox-fixture", "Overhead Softbox Bank",
                "SolidArc B-rep CAD OverheadSoftboxBank.solidarc · suspended silk overhead softbox",
                ConstructSolidArcEquipmentSurface("OverheadSoftboxBank.solidarc", Palette),
                ConvertHtmlPositionToWorldZUp(0.0f, 3.98f, -0.25f),
                Palette.Resolve(StudioMaterialCode::DarkMetal), LightingFolder, false);

            const Axis3D LightPos = ConvertHtmlPositionToWorldZUp(0.0f, 3.98f, -0.25f);
            const auto OverheadQuad = MakeAimedAreaQuadLight(
                LightPos, ConvertHtmlPositionToWorldZUp(0.0f, 0.4f, -0.25f), 7.2f, 4.0f, { 0.95f, 1.00f, 1.08f }, false);
            Scene.AreaLights.push_back(OverheadQuad);
            (void)Ctx.AppendLuminaireEntity(
                "Overhead Softbox Area Light", "Rect Area Light · 7.2 x 4.0 m suspended silk diffuser", "light:area",
                LightPos, { 2u, 0.95f, 1.00f, 1.08f, 22.0f, 125.0f, true }, SbParentTok,
                ComputeAreaQuadEulerDegrees(OverheadQuad));
        }

        // Key Fresnel Stand -> Barn-Door Fresnel -> Key Fresnel IES Light
        {
            const Axis3D KeyTripodHtml { -3.65f, 0.0f, 1.55f };
            constexpr float MountH = 1.86f;
            const HtmlAimAngles Aim = ComputeHtmlAimAngles({ KeyTripodHtml.X, MountH, KeyTripodHtml.Z }, HeroAimHtml);
            const Axis3D RigEuler = ConvertHtmlBakeRotationToWorldEulerDegrees({ 1.0f, Aim.YawDeg, 0.0f, 0.0f });

            const InstanceToken TripodTok = Ctx.AppendSurfaceEntity(
                "rig-key-tripod", "Key Fresnel Tripod",
                "SolidArc B-rep CAD WheeledLightStand.solidarc · 3-riser wheeled junior light stand",
                ConstructSolidArcEquipmentSurface("WheeledLightStand.solidarc", Palette),
                ConvertHtmlPositionToWorldZUp(KeyTripodHtml.X, KeyTripodHtml.Y, KeyTripodHtml.Z),
                Palette.Resolve(StudioMaterialCode::DarkMetal), LightingFolder, true, RigEuler);

            const Axis3D FixPos = ConvertHtmlPositionToWorldZUp(KeyTripodHtml.X, MountH, KeyTripodHtml.Z);
            const InstanceToken FixTok = Ctx.AppendSurfaceEntity(
                "rig-key-fixture", "Barn-Door Fresnel Fixture",
                "SolidArc B-rep CAD BarnDoorFresnel.solidarc · HMI Fresnel with 4-leaf barn doors",
                ConstructSolidArcEquipmentSurface("BarnDoorFresnel.solidarc", Palette, Aim.PitchDeg, 0.34f),
                FixPos, Palette.Resolve(StudioMaterialCode::DarkMetal), TripodTok, false, RigEuler);

            const Axis3D AimDir  = NormalizeAxis(HeroAimZUp - FixPos, { 0.0f, 0.0f, -1.0f });
            const Axis3D LampPos = FixPos + Axis3D{ 0.0f, 0.0f, 0.34f } + AimDir * 0.36f;
            const auto KeyLamp   = MakeAimedPhotometricSpotLight(LampPos, HeroAimZUp, { 16.5f, 15.2f, 13.4f }, 22.0f, 2u);
            Scene.PhotometricRadiators.push_back(KeyLamp);
            (void)Ctx.AppendLuminaireEntity(
                "Key Fresnel IES Light", "IES Photometric · 5400 K Fresnel lobe aimed at Hero Coupe", "light:ies",
                LampPos, { 3u, 16.5f, 15.2f, 13.4f, 22.0f, 46.0f, true }, FixTok,
                ComputePhotometricEulerDegrees(KeyLamp));
        }

        // Umbrella Fill Stand -> Parabolic Umbrella -> Umbrella Bounce Area Light
        {
            const Axis3D UmbTripodHtml { 3.45f, 0.0f, 1.85f };
            constexpr float MountH = 1.86f;
            const HtmlAimAngles Aim = ComputeHtmlAimAngles({ UmbTripodHtml.X, MountH, UmbTripodHtml.Z }, HeroAimHtml);
            const Axis3D RigEuler = ConvertHtmlBakeRotationToWorldEulerDegrees({ 1.0f, Aim.YawDeg, 0.0f, 0.0f });

            const InstanceToken TripodTok = Ctx.AppendSurfaceEntity(
                "rig-umbrella-tripod", "Umbrella Fill Tripod",
                "SolidArc B-rep CAD WheeledLightStand.solidarc · wheeled silver fill stand",
                ConstructSolidArcEquipmentSurface("WheeledLightStand.solidarc", Palette),
                ConvertHtmlPositionToWorldZUp(UmbTripodHtml.X, UmbTripodHtml.Y, UmbTripodHtml.Z),
                Palette.Resolve(StudioMaterialCode::DarkMetal), LightingFolder, true, RigEuler);

            const Axis3D FixPos = ConvertHtmlPositionToWorldZUp(UmbTripodHtml.X, MountH, UmbTripodHtml.Z);
            const InstanceToken FixTok = Ctx.AppendSurfaceEntity(
                "rig-umbrella-fixture", "Parabolic Umbrella Modifier",
                "SolidArc B-rep CAD ParabolicUmbrella.solidarc · 16-facet deep silver bounce modifier",
                ConstructSolidArcEquipmentSurface("ParabolicUmbrella.solidarc", Palette, Aim.PitchDeg, 0.78f),
                FixPos, Palette.Resolve(StudioMaterialCode::UmbrellaSilver), TripodTok, false, RigEuler);

            const Axis3D AimDir  = NormalizeAxis(HeroAimZUp - FixPos, { 0.0f, 0.0f, -1.0f });
            const Axis3D LampPos = FixPos + Axis3D{ 0.0f, 0.0f, 0.72f } + AimDir * 0.34f;
            const auto UmbQuad   = MakeAimedAreaQuadLight(LampPos, HeroAimZUp, 1.55f, 1.55f, { 1.45f, 1.55f, 1.72f }, false);
            Scene.AreaLights.push_back(UmbQuad);
            (void)Ctx.AppendLuminaireEntity(
                "Umbrella Bounce Area Light", "Rect Area Light · soft 5800 K silver parabolic bounce fill", "light:area",
                LampPos, { 2u, 1.45f, 1.55f, 1.72f, 18.0f, 135.0f, true }, FixTok,
                ComputeAreaQuadEulerDegrees(UmbQuad));
        }

        // Back-Left Rim Stand -> Studio LED Panel -> Rim LED Area Light
        {
            const Axis3D RimTripodHtml { -4.35f, 0.0f, -2.65f };
            constexpr float MountH = 1.86f;
            const HtmlAimAngles Aim = ComputeHtmlAimAngles({ RimTripodHtml.X, MountH, RimTripodHtml.Z }, HeroAimHtml);
            const Axis3D RigEuler = ConvertHtmlBakeRotationToWorldEulerDegrees({ 1.0f, Aim.YawDeg, 0.0f, 0.0f });

            const InstanceToken TripodTok = Ctx.AppendSurfaceEntity(
                "rig-rim-tripod", "Back-Left Rim Tripod",
                "SolidArc B-rep CAD WheeledLightStand.solidarc · wheeled rim light stand",
                ConstructSolidArcEquipmentSurface("WheeledLightStand.solidarc", Palette),
                ConvertHtmlPositionToWorldZUp(RimTripodHtml.X, RimTripodHtml.Y, RimTripodHtml.Z),
                Palette.Resolve(StudioMaterialCode::DarkMetal), LightingFolder, true, RigEuler);

            const Axis3D FixPos = ConvertHtmlPositionToWorldZUp(RimTripodHtml.X, MountH, RimTripodHtml.Z);
            const InstanceToken FixTok = Ctx.AppendSurfaceEntity(
                "rig-rim-fixture", "Rim LED Panel Fixture",
                "SolidArc B-rep CAD LedRimPanel.solidarc · RGBWW LED rim panel with louver & DMX",
                ConstructSolidArcEquipmentSurface("LedRimPanel.solidarc", Palette, Aim.PitchDeg, 0.48f),
                FixPos, Palette.Resolve(StudioMaterialCode::DarkMetal), TripodTok, false, RigEuler);

            const Axis3D AimDir  = NormalizeAxis(HeroAimZUp - FixPos, { 0.0f, 0.0f, -1.0f });
            const Axis3D LampPos = FixPos + Axis3D{ 0.0f, 0.0f, 0.48f } + AimDir * 0.24f;
            const auto RimQuad   = MakeAimedAreaQuadLight(LampPos, HeroAimZUp, 1.15f, 0.68f, { 2.50f, 2.85f, 3.45f }, false);
            Scene.AreaLights.push_back(RimQuad);
            (void)Ctx.AppendLuminaireEntity(
                "Rim LED Area Light", "Rect Area Light · cool 6300 K contour rim separation", "light:area",
                LampPos, { 2u, 2.50f, 2.85f, 3.45f, 18.0f, 110.0f, true }, FixTok,
                ComputeAreaQuadEulerDegrees(RimQuad));
        }

        // Back-Right Accent Stand -> Octa Softbox Strobe -> Accent Strobe IES Light
        {
            const Axis3D AccTripodHtml { 4.55f, 0.0f, -2.40f };
            constexpr float MountH = 1.86f;
            const HtmlAimAngles Aim = ComputeHtmlAimAngles({ AccTripodHtml.X, MountH, AccTripodHtml.Z }, HeroAimHtml);
            const Axis3D RigEuler = ConvertHtmlBakeRotationToWorldEulerDegrees({ 1.0f, Aim.YawDeg, 0.0f, 0.0f });

            const InstanceToken TripodTok = Ctx.AppendSurfaceEntity(
                "rig-accent-tripod", "Back-Right Accent Tripod",
                "SolidArc B-rep CAD WheeledLightStand.solidarc · wheeled accent strobe stand",
                ConstructSolidArcEquipmentSurface("WheeledLightStand.solidarc", Palette),
                ConvertHtmlPositionToWorldZUp(AccTripodHtml.X, AccTripodHtml.Y, AccTripodHtml.Z),
                Palette.Resolve(StudioMaterialCode::DarkMetal), LightingFolder, true, RigEuler);

            const Axis3D FixPos = ConvertHtmlPositionToWorldZUp(AccTripodHtml.X, MountH, AccTripodHtml.Z);
            const InstanceToken FixTok = Ctx.AppendSurfaceEntity(
                "rig-accent-fixture", "Octa Softbox Strobe",
                "SolidArc B-rep CAD OctabankStrobe.solidarc · 8-sided studio octabank strobe",
                ConstructSolidArcEquipmentSurface("OctabankStrobe.solidarc", Palette, Aim.PitchDeg, 0.56f),
                FixPos, Palette.Resolve(StudioMaterialCode::DarkMetal), TripodTok, false, RigEuler);

            const Axis3D AimDir  = NormalizeAxis(HeroAimZUp - FixPos, { 0.0f, 0.0f, -1.0f });
            const Axis3D LampPos = FixPos + Axis3D{ 0.0f, 0.0f, 0.56f } + AimDir * 0.34f;
            const auto AccLamp   = MakeAimedPhotometricSpotLight(LampPos, HeroAimZUp, { 12.5f, 13.0f, 14.5f }, 22.0f, 2u);
            Scene.PhotometricRadiators.push_back(AccLamp);
            (void)Ctx.AppendLuminaireEntity(
                "Accent Strobe IES Light", "IES Photometric · focused 5600 K cyclorama rim strobe", "light:ies",
                LampPos, { 3u, 12.5f, 13.0f, 14.5f, 22.0f, 42.0f, true }, FixTok,
                ComputePhotometricEulerDegrees(AccLamp));
        }
    }

    // 4. Camera Rigs Folder
    const InstanceToken CameraFolder = Ctx.CreateFolderEntry("Camera Rigs", "Editor camera, fluid-head tripods & modular cinema dolly track rig", {});
    {
        (void)Ctx.AppendCameraEntity(
            "Editor Camera", "Permanent editor navigation camera · Orbit/Pan/Zoom",
            ConvertHtmlPositionToWorldZUp(5.75f, 1.62f, 6.45f), { 35.0f, 36.0f, 0.10f, 2500.0f, true }, CameraFolder, true);

        if (Policy.EnableCameraRigs)
        {
            // Cinema Fluid-Head Tripod A + Cinema Camera A (stage-left foreground)
            const Axis3D CamATripodHtml { -3.25f, 0.0f, 5.75f };
            constexpr float MountHA = 1.38f;
            const HtmlAimAngles AimA = ComputeHtmlAimAngles({ CamATripodHtml.X, MountHA, CamATripodHtml.Z }, HeroAimHtml);
            const Axis3D CamAEuler = ConvertHtmlBakeRotationToWorldEulerDegrees({ 1.0f, AimA.YawDeg, 0.0f, 0.0f });

            const InstanceToken TripodATok = Ctx.AppendSurfaceEntity(
                "rig-cam-a-tripod", "Cinema Tripod A",
                "SolidArc B-rep CAD FluidHeadTripod.solidarc · twin-tube carbon tripod & fluid head",
                ConstructSolidArcEquipmentSurface("FluidHeadTripod.solidarc", Palette),
                ConvertHtmlPositionToWorldZUp(CamATripodHtml.X, CamATripodHtml.Y, CamATripodHtml.Z),
                Palette.Resolve(StudioMaterialCode::DarkMetal), CameraFolder, true, CamAEuler);

            const Axis3D CamABodyPos = ConvertHtmlPositionToWorldZUp(CamATripodHtml.X, MountHA, CamATripodHtml.Z);
            const InstanceToken BodyATok = Ctx.AppendSurfaceEntity(
                "rig-cam-a-body", "Cinema Camera A",
                "SolidArc B-rep CAD CinemaCamera.solidarc · CNC cinema body, PL prime, matte box & SDI monitor",
                ConstructSolidArcEquipmentSurface("CinemaCamera.solidarc", Palette, AimA.PitchDeg, 0.0f),
                CamABodyPos, Palette.Resolve(StudioMaterialCode::DarkMetal), TripodATok, true, CamAEuler);

            (void)Ctx.AppendCameraEntity(
                "Car Configurator Camera", "Configurator camera · 6 automotive studio presets",
                CamABodyPos, { 36.0f, 36.0f, 0.10f, 2000.0f, false }, BodyATok);

            // Modular Cinema Dolly Track Rig: Straight + 45-deg Curved Twin-Rail Track + 4-Bogie Carriage + Cinema Camera
            {
                const Axis3D TrackOriginHtml { 1.45f, 0.0f, 4.55f };
                constexpr float TrackYawDeg = 88.0f;
                const StudioMeshBakeTransform TrackXf { 1.0f, TrackYawDeg, 0.0f, 0.0f };
                const Axis3D TrackEuler     = ConvertHtmlBakeRotationToWorldEulerDegrees(TrackXf);
                const Axis3D TrackOriginZUp = ConvertHtmlPositionToWorldZUp(TrackOriginHtml.X, TrackOriginHtml.Y, TrackOriginHtml.Z);

                const InstanceToken StraightTrackTok = Ctx.AppendSurfaceEntity(
                    "rig-dolly-track-straight", "Straight Cinema Dolly Track",
                    "SolidArc B-rep CAD StraightDollyTrack.solidarc · 2.40 m Ø38 mm stainless twin-rail track",
                    ConstructSolidArcEquipmentSurface("StraightDollyTrack.solidarc", Palette),
                    TrackOriginZUp, Palette.Resolve(StudioMaterialCode::ChromeMetal), CameraFolder, true, TrackEuler);

                const Axis3D CurvedJointZUp = TrackOriginZUp + ConvertHtmlYUpToWorldZUp({ 0.0f, 0.0f, -1.20f }, TrackXf);
                (void)Ctx.AppendSurfaceEntity(
                    "rig-dolly-track-curved", "Curved 45-Deg Cinema Dolly Track",
                    "SolidArc B-rep CAD CurvedDollyTrack.solidarc · R=3.20 m 45-deg car-reveal twin-rail arc",
                    ConstructSolidArcEquipmentSurface("CurvedDollyTrack.solidarc", Palette),
                    CurvedJointZUp, Palette.Resolve(StudioMaterialCode::ChromeMetal), StraightTrackTok, true, TrackEuler);

                const Axis3D CarriagePosZUp = TrackOriginZUp + ConvertHtmlYUpToWorldZUp({ 0.0f, 0.0f, -0.45f }, TrackXf);
                const InstanceToken CarriageTok = Ctx.AppendSurfaceEntity(
                    "rig-dolly-carriage", "4-Bogie Cinema Dolly Carriage & Bazooka",
                    "SolidArc B-rep CAD TrackDollyCarriage.solidarc · 16-wheel V-groove skate bogies, push bar & bazooka column",
                    ConstructSolidArcEquipmentSurface("TrackDollyCarriage.solidarc", Palette),
                    CarriagePosZUp, Palette.Resolve(StudioMaterialCode::DarkMetal), StraightTrackTok, true, TrackEuler);

                const Axis3D DollyCamPosZUp = CarriagePosZUp + Axis3D{ 0.0f, 0.0f, 0.90f };
                const Axis3D DollyCamHtml   = ConvertVectorBetweenBases(
                    DollyCamPosZUp, WorldCoordinateBasis::RightHandedZUp, WorldCoordinateBasis::RightHandedYUp);
                const HtmlAimAngles DollyAim   = ComputeHtmlAimAngles(DollyCamHtml, HeroAimHtml);
                const Axis3D        DollyEuler = ConvertHtmlBakeRotationToWorldEulerDegrees({ 1.0f, DollyAim.YawDeg, 0.0f, 0.0f });

                (void)Ctx.AppendSurfaceEntity(
                    "rig-dolly-camera", "Dolly Track Cinema Camera",
                    "SolidArc B-rep CAD CinemaCamera.solidarc · rolling car-reveal production camera on bazooka riser",
                    ConstructSolidArcEquipmentSurface("CinemaCamera.solidarc", Palette, DollyAim.PitchDeg, 0.0f),
                    DollyCamPosZUp, Palette.Resolve(StudioMaterialCode::DarkMetal), CarriageTok, true, DollyEuler);
            }

            // Cinema Fluid-Head Tripod B + Cinema Camera B (stage-right foreground)
            const Axis3D CamBTripodHtml { 3.95f, 0.0f, 5.75f };
            constexpr float MountHB = 1.38f;
            const HtmlAimAngles AimB = ComputeHtmlAimAngles({ CamBTripodHtml.X, MountHB, CamBTripodHtml.Z }, HeroAimHtml);
            const Axis3D CamBEuler = ConvertHtmlBakeRotationToWorldEulerDegrees({ 1.0f, AimB.YawDeg, 0.0f, 0.0f });

            const InstanceToken TripodBTok = Ctx.AppendSurfaceEntity(
                "rig-cam-b-tripod", "Cinema Tripod B",
                "SolidArc B-rep CAD FluidHeadTripod.solidarc · foreground tether fluid-head tripod",
                ConstructSolidArcEquipmentSurface("FluidHeadTripod.solidarc", Palette),
                ConvertHtmlPositionToWorldZUp(CamBTripodHtml.X, CamBTripodHtml.Y, CamBTripodHtml.Z),
                Palette.Resolve(StudioMaterialCode::DarkMetal), CameraFolder, true, CamBEuler);

            const Axis3D CamBBodyPos = ConvertHtmlPositionToWorldZUp(CamBTripodHtml.X, MountHB, CamBTripodHtml.Z);
            const InstanceToken BodyBTok = Ctx.AppendSurfaceEntity(
                "rig-cam-b-body", "Medium Format Camera B",
                "SolidArc B-rep CAD CinemaCamera.solidarc · secondary angle cinema camera",
                ConstructSolidArcEquipmentSurface("CinemaCamera.solidarc", Palette, AimB.PitchDeg, 0.0f),
                CamBBodyPos, Palette.Resolve(StudioMaterialCode::DarkMetal), TripodBTok, true, CamBEuler);

            (void)Ctx.AppendCameraEntity(
                "Profile 65mm Camera", "Side elevation 65 mm optical study camera",
                CamBBodyPos, { 65.0f, 36.0f, 0.10f, 2000.0f, false }, BodyBTok);
        }
    }

    // 5. Studio Props & Crew Folder
    const InstanceToken PropsFolder = Ctx.CreateFolderEntry("Studio Props & Crew", "Tether workstation, Pelican flight cases, cable runs & mats", {});
    if (Policy.EnableCrewProps)
    {
        (void)Ctx.AppendSurfaceEntity(
            "prop-workstation", "Tether Workstation & Desk",
            "Procedural studio.workstation · hairpin desk, laptop & flight cases",
            BuildWorkstationSurface({ 1.48f, 0.72f, 0.78f, true, true, true }, Palette, { 1.0f, 0.0f, 0.0f, 0.0f }),
            ConvertHtmlPositionToWorldZUp(5.9f, 0.0f, 6.45f), Palette.Resolve(StudioMaterialCode::DarkMetal), PropsFolder, true,
            ConvertHtmlBakeRotationToWorldEulerDegrees({ 1.0f, -28.0f, 0.0f, 0.0f }));

        (void)Ctx.AppendSurfaceEntity(
            "prop-grip-cases", "Grip Cases & Floor Mats",
            "Procedural studio.workstation · stage-left Pelican cases & cables",
            BuildWorkstationSurface({ 1.0f, 0.55f, 0.65f, false, true, true }, Palette, { 1.0f, 0.0f, 0.0f, 0.0f }),
            ConvertHtmlPositionToWorldZUp(-6.4f, 0.0f, 6.25f), Palette.Resolve(StudioMaterialCode::PelicanCase), PropsFolder, true,
            ConvertHtmlBakeRotationToWorldEulerDegrees({ 1.0f, 24.0f, 0.0f, 0.0f }));
    }

    // 6. World Atmosphere (Darkroom indoor stage)
    const InstanceToken WorldFolder = Ctx.CreateFolderEntry("World", "Interior studio ambient & tone balance", {});
    Ctx.AppendAtmosphereEntity(
        "Studio Ambient", "Interior darkroom exposure, bounce fill & floor reflection strength",
        { 8000.0f, 1200.0f, 1.0f, 120.0f, false }, WorldFolder);

    Scene.Atmosphere.Medium.AtmosphereEnabled = false;
    Scene.Atmosphere.Solar.SolarEnabled       = false;
    Scene.Atmosphere.Clouds.CloudsEnabled     = false;
    Scene.Atmosphere.Stars.StarfieldEnabled   = false;
    for (auto& Moon : Scene.Atmosphere.Moons)
    {
        Moon.Visible = false;
    }
    Scene.Sun.DirectionToSun                   = NormalizeAxis({ 0.25f, -0.45f, 0.85f }, { 0.0f, 0.0f, 1.0f });
    Scene.Sun.SolarIrradiance                  = { 0.0f, 0.0f, 0.0f };
    Scene.SkyRadiance                          = { 0.014f, 0.018f, 0.026f };

    const auto AddPreset = [&](std::string Id, std::string Label, Axis3D HtmlEye, Axis3D HtmlTarget, float FovDeg)
    {
        PerspectiveCameraBasis Cam {};
        Cam.CameraOrigin       = ConvertHtmlPositionToWorldZUp(HtmlEye.X, HtmlEye.Y, HtmlEye.Z);
        Cam.TargetPoint        = ConvertHtmlPositionToWorldZUp(HtmlTarget.X, HtmlTarget.Y, HtmlTarget.Z);
        Cam.WorldUpAxis        = { 0.0f, 0.0f, 1.0f };
        Cam.VerticalFovRadians = FovDeg * Constants::DegToRadFloat;
        Cam.ViewportWidthPx    = 1280u;
        Cam.ViewportHeightPx   = 720u;
        Cam.NearClipMeters     = 0.10f;
        Ctx.AppendCameraPreset({ std::move(Id), std::move(Label), Cam });
    };
    AddPreset("hero-34",        "Hero 3/4",       {  5.75f, 1.62f, 6.45f }, {  0.05f, 0.78f, -0.15f }, 35.0f);
    AddPreset("low-front",      "Low Front",      {  3.85f, 0.85f, 5.15f }, { -0.10f, 0.72f,  0.00f }, 32.0f);
    AddPreset("rear-quarter",   "Rear Quarter",   { -5.45f, 1.54f, 5.45f }, {  0.15f, 0.76f, -0.25f }, 36.0f);
    AddPreset("profile-65",     "Profile 65mm",   {  0.15f, 1.22f, 8.25f }, {  0.00f, 0.78f, -0.15f }, 25.0f);
    AddPreset("overhead-crane", "Overhead Crane", {  5.40f, 4.45f, 8.10f }, {  0.00f, 0.70f, -0.40f }, 40.0f);
    AddPreset("crew-bts",       "Crew BTS",       { -7.40f, 1.92f, 8.85f }, {  0.25f, 1.12f, -0.40f }, 42.0f);
}

} // namespace AutoSpace
