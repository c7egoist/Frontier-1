/*============================================================================================================================================
                                                    PORTALANDVEHICLEVERIFICATION.CPP
============================================================================================================================================*/
// 🧩 Automated verification of 2D multi-world portal math, half-through-portal vehicle straddle & clip planes,
//    all-lobby live vehicle driving (including Lobby 1 -> Lobby 4 hot-switch), and World A -> World B Jolt portal transit.

#include "Engine/Editor/Inspectors/InspectorInstanceRegister.h"
#include "Engine/Editor/WorldEnvironmentRegistry.h"
#include "Engine/GeometricRaster/GlobalIllumination/ShowcaseGalleryScene.h"
#include "Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.h"
#include "Engine/World/PortalSystem.h"
#include "Source/Gameplay/AutoSpaceLifecycle.h"
#include "Source/Gameplay/LobbyLifecycle.h"
#include "Source/Serialization/AutoSpaceSpaceResourceArchive.h"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>

namespace
{

bool CheckNear(float A, float B, float Tol, const char* Label)
{
    if (std::fabs(A - B) > Tol)
    {
        std::cerr << "[FAIL] " << Label << ": got " << A << ", expected " << B << " (tol=" << Tol << ")\n";
        return false;
    }
    return true;
}

bool VerifyPortalMathematics()
{
    using namespace Frontier::Mathematics;
    using namespace Frontier::World;

    PortalPairSpecification P {};
    P.Enabled            = true;
    P.Bidirectional      = true;
    P.Shape              = PortalApertureShapeCategory::Hexagon;
    P.HalfWidthMeters    = 2.85f;
    P.HalfHeightMeters   = 1.80f;
    P.RimThicknessMeters = 0.14f;
    P.Entry.CenterWorld     = { 11.5f, 0.0f, 1.56f };
    P.Entry.RightAxisWorld  = { 0.0f, -1.0f, 0.0f };
    P.Entry.UpAxisWorld     = { 0.0f,  0.0f, 1.0f };
    P.Entry.NormalAxisWorld = { -1.0f, 0.0f, 0.0f };
    P.Exit.CenterWorld      = { 0.0f, -680.0f, 1.56f };
    P.Exit.RightAxisWorld   = { 0.0f,  1.0f, 0.0f };
    P.Exit.UpAxisWorld      = { 0.0f,  0.0f, 1.0f };
    P.Exit.NormalAxisWorld  = { 1.0f,  0.0f, 0.0f };
    P.NormalizeAxes();

    // 1. Exact involution: Exit->Entry(Entry->Exit(X)) == X & det = +1 (zero handedness inversion!)
    const Axis3D SamplePoint { 10.2f, 0.65f, 1.95f };
    const Axis3D InWorldB  = P.TransformPointEntryToExit(SamplePoint);
    const Axis3D RoundTrip = P.TransformPointExitToEntry(InWorldB);
    if (!CheckNear(RoundTrip.X, SamplePoint.X, 1e-4f, "PointInvolution.X") ||
        !CheckNear(RoundTrip.Y, SamplePoint.Y, 1e-4f, "PointInvolution.Y") ||
        !CheckNear(RoundTrip.Z, SamplePoint.Z, 1e-4f, "PointInvolution.Z"))
    {
        return false;
    }

    const Axis3D TX = P.TransformVectorEntryToExit({ 1.0f, 0.0f, 0.0f });
    const Axis3D TY = P.TransformVectorEntryToExit({ 0.0f, 1.0f, 0.0f });
    const Axis3D TZ = P.TransformVectorEntryToExit({ 0.0f, 0.0f, 1.0f });
    const Axis3D Cxy {
        TX.Y * TY.Z - TX.Z * TY.Y,
        TX.Z * TY.X - TX.X * TY.Z,
        TX.X * TY.Y - TX.Y * TY.X
    };
    const float Det = Cxy.X * TZ.X + Cxy.Y * TZ.Y + Cxy.Z * TZ.Z;
    if (!CheckNear(Det, 1.0f, 1e-4f, "TransportDeterminantPlusOne"))
    {
        return false;
    }

    // 2. All 5 2D Planar Portal Aperture Shapes (center must be interior < 0, far point exterior > 0)
    const PortalApertureShapeCategory AllShapes[5] = {
        PortalApertureShapeCategory::Rectangle,
        PortalApertureShapeCategory::Circle,
        PortalApertureShapeCategory::Hexagon,
        PortalApertureShapeCategory::RegularPolygon,
        PortalApertureShapeCategory::CustomCutout,
    };
    P.PolygonSides = 8u;
    P.CustomPolygonUv = {
        { -2.45f, -1.85f }, {  2.45f, -1.85f }, {  2.75f,  0.15f },
        {  1.65f,  0.65f }, {  2.05f,  1.65f }, {  0.00f,  2.08f },
        { -2.05f,  1.65f }, { -1.65f,  0.65f }, { -2.75f,  0.15f },
    };
    for (const auto S : AllShapes)
    {
        P.Shape = S;
        const float CenterSdf = P.EvaluateShapeSignedDistance2D(0.0f, 0.0f);
        const float FarSdf    = P.EvaluateShapeSignedDistance2D(6.0f, 0.0f);
        if (!(CenterSdf < -0.5f && FarSdf > 1.0f))
        {
            std::cerr << "[FAIL] Shape " << static_cast<int>(S)
                      << " SDF check failed: center=" << CenterSdf << " far=" << FarSdf << "\n";
            return false;
        }
    }
    // Verify concave notch on CustomCutout is exterior (> 0) even though inside bounding box!
    P.Shape = PortalApertureShapeCategory::CustomCutout;
    const float ConcaveNotchSdf = P.EvaluateShapeSignedDistance2D(2.35f, 0.90f);
    if (!(ConcaveNotchSdf > 0.05f))
    {
        std::cerr << "[FAIL] Concave cutout notch should be exterior (>0), got " << ConcaveNotchSdf << "\n";
        return false;
    }

    // 3. Straddle evaluation right at portal threshold
    P.Shape = PortalApertureShapeCategory::Hexagon;
    const std::vector<PortalPairSpecification> PortalList { P };
    const auto Straddle = EvaluateVehiclePortalOverlap(
        PortalList,
        { 11.5f, 0.0f, 0.55f },
        0.0f,
        2.35f,
        0.96f,
        0.65f);
    if (!Straddle.OverlapActive ||
        !CheckNear(Straddle.ExposedFractionDst, 0.5f, 0.08f, "StraddleFractionHalf") ||
        !CheckNear(Straddle.ClonePositionWorld.Y, -680.0f, 0.1f, "CloneWorldBY"))
    {
        std::cerr << "[FAIL] Straddle evaluation failed: overlapping=" << Straddle.OverlapActive
                  << " frac=" << Straddle.ExposedFractionDst << "\n";
        return false;
    }

    std::cout << "[OK] Portal 2D shapes (5/5 incl. concave cutout), det=+1 involution, and half-straddle clip planes\n";
    return true;
}

bool VerifyLobbySwitchDrivingTransit()
{
    using namespace AutoSpace;
    using namespace Frontier::Mathematics;
    using namespace Frontier::SimulationSpace::PhysicsSpace;

    const std::filesystem::path ProjectRoot = std::filesystem::path(FRONTIER_REPO_ROOT_DIR) / "Projects" / "AutoSpace";
    AutoSpaceLifecycle Session {};
    std::string Diagnostic {};

    // Boot in Lobby 1 (reproducing the exact user workflow where Lobby 1 booted first, then switched to Lobby 4!)
    if (!Session.Initialize(ProjectRoot, /*HeadlessWindow=*/true, Diagnostic, StudioLobbyId::StudioLobby1Cyclorama))
    {
        std::cerr << "[FAIL] Session.Initialize(Lobby1) failed: " << Diagnostic << "\n";
        return false;
    }

    // 1. Verify Lobby 1 hero car actually drives!
    if (!Session.InspectLobbyLifecycle().QueryHeroVehiclePhysicsActive())
    {
        std::cerr << "[FAIL] Lobby 1 hero vehicle physics is inactive!\n";
        return false;
    }
    {
        auto& Lobby = Session.AccessLobbyLifecycle();
        Axis3D StartPos {};
        float  StartYaw = 0.0f;
        Lobby.QueryHeroVehicleWorldPose(StartPos, StartYaw);
        VehicleControlDirective Cmd {};
        Cmd.Category           = VehicleDirectiveCategory::DriverInput;
        Cmd.ThrottleNormalized = 1.0f;
        (void)Lobby.SubmitHeroVehicleDirective(Cmd);
        for (int Step = 0; Step < 90; ++Step)
        {
            Lobby.TickSimulation(1.0 / 60.0);
        }
        Axis3D EndPos {};
        float  EndYaw = 0.0f;
        Lobby.QueryHeroVehicleWorldPose(EndPos, EndYaw);
        const float Dist = std::hypot(EndPos.X - StartPos.X, EndPos.Y - StartPos.Y);
        if (Dist < 4.0f)
        {
            std::cerr << "[FAIL] Lobby 1 car barely moved: dist=" << Dist << " m\n";
            return false;
        }
        std::cout << "[OK] Lobby 1 live driving: moved " << Dist << " m (yaw=" << EndYaw << " deg)\n";
    }

    // 2. Hot-switch Lobby 1 -> Lobby 4 (the exact bug where physics stayed disabled after switching!)
    if (!Session.SelectStudioLobby(StudioLobbyId::StudioLobby4TrainingGround, Diagnostic))
    {
        std::cerr << "[FAIL] SelectStudioLobby(Lobby4) failed: " << Diagnostic << "\n";
        return false;
    }
    if (!Session.InspectLobbyLifecycle().QueryHeroVehiclePhysicsActive())
    {
        std::cerr << "[FAIL] Lobby 4 hero vehicle physics stayed disabled after hot-switch from Lobby 1!\n";
        return false;
    }
    // Verify fluid / smoke & particles are disabled in Level 4 (Training Ground)
    {
        const auto& Lobby4 = Session.InspectLobbyLifecycle();
        if (Lobby4.InspectPolicy().EnableEngineParticles ||
            !Lobby4.InspectParticleClouds().empty() ||
            !Lobby4.InspectWorldScene().Atmosphere.Fog.LocalFogs.empty())
        {
            std::cerr << "[FAIL] Level 4 fluid/particles should be disabled (policy="
                      << Lobby4.InspectPolicy().EnableEngineParticles
                      << ", clouds=" << Lobby4.InspectParticleClouds().size()
                      << ", localFogs=" << Lobby4.InspectWorldScene().Atmosphere.Fog.LocalFogs.size() << ")\n";
            return false;
        }
        std::cout << "[OK] Level 4 fluid, smoke & particle clouds disabled cleanly\n";
    }

    // 3. Drive straight into the World A 2D portal (X=11.5m) and confirm seamless World A -> World B Jolt transit!
    {
        auto& Lobby = Session.AccessLobbyLifecycle();
        VehicleControlDirective Cmd {};
        Cmd.Category           = VehicleDirectiveCategory::DriverInput;
        Cmd.ThrottleNormalized = 1.0f;
        (void)Lobby.SubmitHeroVehicleDirective(Cmd);
        bool  ObservedStraddle = false;
        bool  ObservedSplitWheelWorlds = false;
        float MaxPostTransitZ = -100.0f;
        for (int Step = 0; Step < 140; ++Step)
        {
            Lobby.TickSimulation(1.0 / 60.0);
            Axis3D CurPos {};
            float  CurYaw = 0.0f;
            Lobby.QueryHeroVehicleWorldPose(CurPos, CurYaw);
            if (Lobby.QueryHeroPortalTransitCount() >= 1u)
            {
                MaxPostTransitZ = std::max(MaxPostTransitZ, CurPos.Z);
            }
            const auto Ov = Frontier::World::EvaluateVehiclePortalOverlap(
                Lobby.InspectWorldScene().Portals, CurPos, CurYaw, 2.35f, 0.96f, 0.65f);
            if (Ov.OverlapActive)
            {
                ObservedStraddle = true;
            }
            if (Lobby.QueryHeroWheelPortalSide(0u) != Lobby.QueryHeroWheelPortalSide(2u))
            {
                ObservedSplitWheelWorlds = true;
            }
        }
        Axis3D FinalPos {};
        float  FinalYaw = 0.0f;
        Lobby.QueryHeroVehicleWorldPose(FinalPos, FinalYaw);
        if (!ObservedStraddle || !ObservedSplitWheelWorlds)
        {
            std::cerr << "[FAIL] Vehicle did not experience split-world straddle (straddle=" << ObservedStraddle
                      << ", splitWheels=" << ObservedSplitWheelWorlds << ")!\n";
            return false;
        }
        if (Lobby.QueryHeroPortalTransitCount() < 1u ||
            !(FinalPos.Y < -600.0f && FinalPos.Z > -0.15f && FinalPos.Z < 0.22f && MaxPostTransitZ < 0.22f))
        {
            std::cerr << "[FAIL] Vehicle did not cleanly transit onto World B deck without midair launch (transits="
                      << Lobby.QueryHeroPortalTransitCount() << ", maxPostTransitZ=" << MaxPostTransitZ
                      << ", pos=(" << FinalPos.X << ", " << FinalPos.Y << ", " << FinalPos.Z << "))\n";
            return false;
        }
        std::cout << "[OK] Lobby 1 -> Lobby 4 hot-switch driving + split-wheel dual-world physics + grounded World A -> World B transit: transits="
                  << Lobby.QueryHeroPortalTransitCount()
                  << " maxZ=" << MaxPostTransitZ
                  << " final=(" << FinalPos.X << ", " << FinalPos.Y << ", " << FinalPos.Z << ") m\n";

        // 4. Verify full 3D articulated 4-wheel rolling spin + non-pulsing held steering while accelerating!
        const auto& Instances = Lobby.InspectWorldScene().ClusterInstances;
        if (Instances.size() < 5u)
        {
            std::cerr << "[FAIL] Expected articulated chassis + 4 wheel instances in Lobby 4, got " << Instances.size() << "\n";
            return false;
        }

        auto MeasureWheelSteerDeg = [&](std::size_t WheelInstIdx) -> float
        {
            Axis3D CX {}, CY {}, CZ {};
            EvaluateEulerZyxBasisDegrees(
                { Instances[0u].RotationXDegrees, Instances[0u].RotationYDegrees, Instances[0u].RotationZDegrees },
                CX, CY, CZ);
            Axis3D WX {}, WY {}, WZ {};
            EvaluateEulerZyxBasisDegrees(
                { Instances[WheelInstIdx].RotationXDegrees, Instances[WheelInstIdx].RotationYDegrees, Instances[WheelInstIdx].RotationZDegrees },
                WX, WY, WZ);
            // Wheel local Y is its spin axle! Project axle onto chassis horizontal plane (Fwd = CX, Left = CY).
            const float AxleFwd  = EvaluateDot(WY, CX);
            const float AxleLeft = EvaluateDot(WY, CY);
            return std::atan2(AxleFwd, AxleLeft) * Frontier::Constants::RadToDegFloat;
        };

        auto MeasureWheelSpokeAngleRad = [&](std::size_t WheelInstIdx) -> float
        {
            Axis3D WX {}, WY {}, WZ {};
            EvaluateEulerZyxBasisDegrees(
                { Instances[WheelInstIdx].RotationXDegrees, Instances[WheelInstIdx].RotationYDegrees, Instances[WheelInstIdx].RotationZDegrees },
                WX, WY, WZ);
            const Axis3D Axle   = NormalizeAxis(WY, { 0.0f, 1.0f, 0.0f });
            const Axis3D UpRef  { 0.0f, 0.0f, 1.0f };
            const Axis3D RimFwd = NormalizeAxis(EvaluateCross(Axle, UpRef), { 1.0f, 0.0f, 0.0f });
            const Axis3D RimUp  = EvaluateCross(RimFwd, Axle);
            return std::atan2(EvaluateDot(WZ, RimFwd), EvaluateDot(WZ, RimUp));
        };

        VehicleControlDirective SteerCmd {};
        SteerCmd.Category           = VehicleDirectiveCategory::DriverInput;
        SteerCmd.ThrottleNormalized = 1.0f;
        SteerCmd.SteeringNormalized = 1.0f; // Full right lock + full throttle held simultaneously!
        (void)Lobby.SubmitHeroVehicleDirective(SteerCmd);

        float PrevSpokeRad[4] {};
        float CumulativeSpinDeg[4] { 0.0f, 0.0f, 0.0f, 0.0f };
        for (int W = 0; W < 4; ++W)
        {
            PrevSpokeRad[W] = MeasureWheelSpokeAngleRad(static_cast<std::size_t>(1 + W));
        }

        float MinSettledSteerDeg =  999.0f;
        float MaxSettledSteerDeg = -999.0f;
        float MaxAxleVerticalLeak = 0.0f;
        const float TwoPi = 2.0f * Frontier::Constants::PiFloat;
        for (int Step = 0; Step < 90; ++Step)
        {
            Lobby.TickSimulation(1.0 / 60.0);
            for (int W = 0; W < 4; ++W)
            {
                const float CurRad = MeasureWheelSpokeAngleRad(static_cast<std::size_t>(1 + W));
                float Delta = CurRad - PrevSpokeRad[W];
                while (Delta >  Frontier::Constants::PiFloat) Delta -= TwoPi;
                while (Delta < -Frontier::Constants::PiFloat) Delta += TwoPi;
                CumulativeSpinDeg[W] += Delta * Frontier::Constants::RadToDegFloat;
                PrevSpokeRad[W] = CurRad;

                Axis3D WX {}, WY {}, WZ {};
                const auto& WI = Instances[static_cast<std::size_t>(1 + W)];
                EvaluateEulerZyxBasisDegrees({ WI.RotationXDegrees, WI.RotationYDegrees, WI.RotationZDegrees }, WX, WY, WZ);
                MaxAxleVerticalLeak = std::max(MaxAxleVerticalLeak, std::fabs(WY.Z));
            }
            if (Step >= 30)
            {
                const float FlSteer = MeasureWheelSteerDeg(1u);
                MinSettledSteerDeg = std::min(MinSettledSteerDeg, FlSteer);
                MaxSettledSteerDeg = std::max(MaxSettledSteerDeg, FlSteer);
            }
        }

        const float SteerPulseSpanDeg = MaxSettledSteerDeg - MinSettledSteerDeg;
        const float RearSteerDeg      = std::fabs(MeasureWheelSteerDeg(3u));
        if (MinSettledSteerDeg < 18.0f || SteerPulseSpanDeg > 2.5f || RearSteerDeg > 1.0f || MaxAxleVerticalLeak > 0.25f)
        {
            std::cerr << "[FAIL] Steering pulsing or 90-deg wheel flip detected while accelerating! minSteer="
                      << MinSettledSteerDeg << " deg, maxSteer=" << MaxSettledSteerDeg
                      << " deg, pulseSpan=" << SteerPulseSpanDeg
                      << " deg, rearSteer=" << RearSteerDeg
                      << " deg, maxAxleVerticalLeak=" << MaxAxleVerticalLeak << "\n";
            return false;
        }
        for (int W = 0; W < 4; ++W)
        {
            if (CumulativeSpinDeg[W] < 360.0f)
            {
                std::cerr << "[FAIL] Wheel " << W << " stopped spinning or locked up during full-throttle cornering! cumulativeSpin="
                          << CumulativeSpinDeg[W] << " deg\n";
                return false;
            }
        }
        std::cout << "[OK] Full 3D articulated wheels: spin=("
                  << CumulativeSpinDeg[0] << ", " << CumulativeSpinDeg[1] << ", "
                  << CumulativeSpinDeg[2] << ", " << CumulativeSpinDeg[3]
                  << ") deg, settledSteer=[" << MinSettledSteerDeg << ", " << MaxSettledSteerDeg
                  << "] deg (pulse=" << SteerPulseSpanDeg << " deg, axleVert=" << MaxAxleVerticalLeak << ")\n";
    }

    Session.Finalize();
    return true;
}

bool VerifyWorldSpacePortalArchiveAndDefaultLevel()
{
    using namespace AutoSpace;
    using namespace Frontier;

    const std::filesystem::path RepoRoot    = std::filesystem::path(FRONTIER_REPO_ROOT_DIR);
    const std::filesystem::path ProjectRoot = RepoRoot / "Projects" / "AutoSpace";

    // 1. Bake Lobby 4 (.WorldSpace) with Portals and verify disk round-trip preserves Portals for PIE!
    {
        LobbyArchiveSummary BakeSummary {};
        std::string         Diag        {};
        if (!AutoSpaceSpaceResourceArchive::BakeLobbyToDisk(
                RepoRoot, ProjectRoot, StudioLobbyId::StudioLobby4TrainingGround, BakeSummary, Diag))
        {
            std::cerr << "[FAIL] BakeLobbyToDisk(Lobby4) failed: " << Diag << "\n";
            return false;
        }

        GeometricRaster::ShowcaseWorldSceneBundle LoadedBundle {};
        std::vector<LobbyLoadedCameraPreset>      ExtraCams    {};
        LobbyArchiveSummary                       LoadSummary  {};
        if (!AutoSpaceSpaceResourceArchive::LoadLobbyFromDisk(
                ProjectRoot, StudioLobbyId::StudioLobby4TrainingGround, 320u, 192u, LoadedBundle, ExtraCams, LoadSummary, Diag))
        {
            std::cerr << "[FAIL] LoadLobbyFromDisk(Lobby4) failed: " << Diag << "\n";
            return false;
        }
        if (LoadedBundle.Scene.Portals.size() != 1u || !LoadedBundle.Scene.Portals[0].Enabled)
        {
            std::cerr << "[FAIL] .WorldSpace round-trip lost Lobby 4 portal! count=" << LoadedBundle.Scene.Portals.size() << "\n";
            return false;
        }
        std::cout << "[OK] .WorldSpace portal persistence verified (Portals=" << LoadedBundle.Scene.Portals.size() << ")\n";
    }

    // 2. Verify Blank Default Level: adding Clouds, Lights (under "Lights" folder), and Primitives + MatCap Shadows & Cavity!
    {
        GeometricRaster::ShowcaseWorldSceneBundle BlankBundle {};
        GeometricRaster::BuildBlankPlaneSkyScene(BlankBundle, 160u, 96u);

        OutlinerPanel               Outliner {};
        ViewportDisplaySettings     Display  {};
        WorldEnvironmentRegistry    EnvReg   {};
        InspectorInstanceRegister   InspReg  {};

        Display.AtmosphereSkyEnabled    = BlankBundle.Scene.Atmosphere.Medium.AtmosphereEnabled;
        Display.VolumetricCloudsEnabled = BlankBundle.Scene.Atmosphere.Clouds.CloudsEnabled;
        Display.SolarTimeOfDayHours     = BlankBundle.Scene.Atmosphere.Solar.LocalHours;

        GeometricRaster::RegisterShowcaseGalleryInOutliner(Outliner, BlankBundle, true);
        EnvReg.AdoptInitialSceneState(Outliner, BlankBundle.Scene, &Display);

        // Add Clouds, Point Light, Spot Light, Area Light, Box, and Sphere into the Default Blank Level!
        const OutlinerSlotToken CloudsTok = EnvReg.RegisterFromRegistryKey("env:clouds",      "", Outliner, BlankBundle.Scene, &Display);
        const OutlinerSlotToken PtLight   = EnvReg.RegisterFromRegistryKey("light:point",     "", Outliner, BlankBundle.Scene, &Display);
        const OutlinerSlotToken SpLight   = EnvReg.RegisterFromRegistryKey("light:spot",      "", Outliner, BlankBundle.Scene, &Display);
        const OutlinerSlotToken ArLight   = EnvReg.RegisterFromRegistryKey("light:area",      "", Outliner, BlankBundle.Scene, &Display);
        const OutlinerSlotToken BoxTok    = EnvReg.RegisterFromRegistryKey("geometry:box",    "", Outliner, BlankBundle.Scene, &Display);
        const OutlinerSlotToken SphereTok = EnvReg.RegisterFromRegistryKey("geometry:sphere", "", Outliner, BlankBundle.Scene, &Display);

        if (!CloudsTok.Valid() || !PtLight.Valid() || !SpLight.Valid() || !ArLight.Valid() || !BoxTok.Valid() || !SphereTok.Valid())
        {
            std::cerr << "[FAIL] Failed to construct environment/lights/primitives in Blank Default Level!\n";
            return false;
        }
        if (!BlankBundle.Scene.Atmosphere.Clouds.CloudsEnabled)
        {
            std::cerr << "[FAIL] Adding Volumetric Clouds in Blank Level did not enable Clouds!\n";
            return false;
        }

        // Verify ALL constructed Lights are parented under the "Lights" folder!
        for (const OutlinerSlotToken LTok : { PtLight, SpLight, ArLight })
        {
            const OutlinerRecordEntry* LEntry = Outliner.FindEntry(LTok);
            const OutlinerRecordEntry* Parent = (LEntry != nullptr) ? Outliner.FindEntry(LEntry->EnclosingToken) : nullptr;
            if (Parent == nullptr || Parent->Title != "Lights")
            {
                std::cerr << "[FAIL] Light was not parented under 'Lights' folder (got '"
                          << (Parent ? Parent->Title : "<null>") << "')\n";
                return false;
            }
        }

        InspReg.CombineIntoScene(Outliner, BlankBundle.Scene, &Display);
        bool NeedsRebuild = false;
        (void)GeometricRaster::SynchronizeShowcaseGallerySceneLive(Outliner, BlankBundle, NeedsRebuild);

        if (BlankBundle.Scene.ClusterInstances.size() < 3u ||
            BlankBundle.Scene.PointLights.size() < 2u ||
            BlankBundle.Scene.AreaLights.size() < 1u)
        {
            std::cerr << "[FAIL] Blank Level scene sync incomplete: clusters=" << BlankBundle.Scene.ClusterInstances.size()
                      << " pointLights=" << BlankBundle.Scene.PointLights.size()
                      << " areaLights=" << BlankBundle.Scene.AreaLights.size() << "\n";
            return false;
        }

        // Render MatCap with Dynamic Shadows ON vs OFF and Cavity ON vs OFF
        GeometricRaster::TieredWorldRenderSequence CpuRenderer {};
        CpuRenderer.SynchronizeWorldAtmosphere(BlankBundle.Scene);
        CpuRenderer.PrepareWorldScene(BlankBundle.Scene);

        GeometricRaster::WorldRenderConfiguration CfgOn {};
        CfgOn.Engine              = GeometricRaster::WorldRenderEngine::MatCap;
        CfgOn.MatcapShadowIndex   = 1u;
        CfgOn.MatcapCavityEnabled = true;
        const auto FrameFull = CpuRenderer.RenderWorldFrameWithEngine(CfgOn, BlankBundle.EditorCamera, BlankBundle.EditorCamera, BlankBundle.Scene);

        GeometricRaster::WorldRenderConfiguration CfgNoShadow = CfgOn;
        CfgNoShadow.MatcapShadowIndex = 0u;
        const auto FrameNoShadow = CpuRenderer.RenderWorldFrameWithEngine(CfgNoShadow, BlankBundle.EditorCamera, BlankBundle.EditorCamera, BlankBundle.Scene);

        GeometricRaster::WorldRenderConfiguration CfgNoCavity = CfgOn;
        CfgNoCavity.MatcapCavityEnabled = false;
        const auto FrameNoCavity = CpuRenderer.RenderWorldFrameWithEngine(CfgNoCavity, BlankBundle.EditorCamera, BlankBundle.EditorCamera, BlankBundle.Scene);

        std::size_t ShadowDiffPixels = 0u;
        std::size_t CavityDiffPixels = 0u;
        for (std::size_t I = 0u; I + 3u < FrameFull.DisplayRgba8.size(); I += 4u)
        {
            if (std::abs(int(FrameFull.DisplayRgba8[I]) - int(FrameNoShadow.DisplayRgba8[I])) > 2)
            {
                ++ShadowDiffPixels;
            }
            if (std::abs(int(FrameFull.DisplayRgba8[I]) - int(FrameNoCavity.DisplayRgba8[I])) > 1)
            {
                ++CavityDiffPixels;
            }
        }
        if (ShadowDiffPixels == 0u || CavityDiffPixels == 0u)
        {
            std::cerr << "[FAIL] MatCap dynamic shadow or cavity toggle had zero effect! shadowDiff="
                      << ShadowDiffPixels << " cavityDiff=" << CavityDiffPixels << "\n";
            return false;
        }
        std::cout << "[OK] Default Blank Level (Clouds + 'Lights' folder + Point/Spot/Area + Box/Sphere) & MatCap Dynamic Shadows ("
                  << ShadowDiffPixels << " px) + Cavity (" << CavityDiffPixels << " px) verified!\n";
    }

    return true;
}

} // namespace

int main()
{
    if (!VerifyPortalMathematics())
    {
        return 1;
    }
    if (!VerifyLobbySwitchDrivingTransit())
    {
        return 2;
    }
    if (!VerifyWorldSpacePortalArchiveAndDefaultLevel())
    {
        return 3;
    }
    std::cout << "[ALL OK] PortalVehicleVerification succeeded!\n";
    return 0;
}
