/*============================================================================================================================================
                                                CENTERCONSOLEHMIENCODER.JS
============================================================================================================================================*/
// 🧩 Full-bleed Android 14 / Material You Tablet OS & Application Suite Encoder for Surface 3 (1280x720)
//    1:1 WebGL2 mirror of Engine/Components/Instrumentation/CenterConsoleHmiEncoder.{h,cpp}

import { GaugeComponents, SpringDamperSolver } from "../Runtime/ModularGaugeComponents.js";
import { ApplicationIconMotif, GraphicalInterfaceWidgets } from "../Runtime/GraphicalInterfaceWidgets.js";
import { VehiclePaintPresets } from "../Runtime/VehicleStudioShowcase.js";

const kPi = Math.PI;

export const HmiPageId = Object.freeze({
    RouteNavigation:      0,
    VehicleDynamics:      1,
    CabinClimate:         2,
    CameraTelemetry:      3,
    MediaAcoustics:       4,
    AppLauncherHome:      5,
    VehicleCustomizerApp: 6,
    EditorialFeedApp:     7,
    ApplicationMarketApp: 8,
    ArcadeRacerApp:       9,
    AppearanceThemeApp:   10,
    ThemeStudioApp:       10, // Alias for UI compatibility
    TelemetryStorageApp:  11,
    RecentAppsOverview:   12,
    MessagingChatApp:     13,
    VehicleSensorsApp:    14,
    TyreDiagnosticsApp:   15,
    OsSettingsApp:        16,
});

export const HmiCommand = Object.freeze({
    None:                       0,
    SelectPageNavigation:       1,
    SelectPageDynamics:         2,
    SelectPageClimate:          3,
    SelectPageCamera:           4,
    SelectPageMedia:            5,
    SelectDriveComfort:         6,
    SelectProfileComfort:       6,
    SelectDriveSport:           7,
    SelectProfileSport:         7,
    SelectDriveTrack:           8,
    SelectProfileTrack:         8,
    SelectDriveDrift:           9,
    SelectProfileDrift:         9,
    CycleClusterTheme:          10,
    ToggleStabilityEsc:         11,
    ToggleTractionTcs:          12,
    ToggleAeroWing:             13,
    ToggleWindshieldHud:        14,
    DriverTempUp:               15,
    DriverTempDown:             16,
    PassengerTempUp:            17,
    PassengerTempDown:          18,
    FanSpeedStep:               19,
    FanSpeedCycle:              19,
    ToggleSeatHeatLeft:         20,
    ToggleSeatHeatRight:        21,
    MediaPlayPause:             22,
    MediaNextTrack:             23,
    NavigationZoomIn:           24,
    NavigationZoomOut:          25,
    SoundstagePadTouch:         26,
    OpenAppLauncherGrid:        27,
    AndroidNavigateBack:        28,
    OpenRecentAppsOverview:     29,
    LaunchCarCustomizerApp:     30,
    LaunchEditorialFeedApp:     31,
    LaunchApplicationMarket:    32,
    LaunchAppMarketStore:       32,
    LaunchArcadeGameApp:        33,
    LaunchAppearanceApp:        34,
    LaunchThemeStudioApp:       34,
    LaunchStorageFilesApp:      35,
    SelectCustomizerLighting:   36,
    SelectCustomizerSuspension: 37,
    SelectCustomizerSeating:    38,
    CycleHeadlampMode:          39,
    SelectHeadlampOff:          40,
    SelectHeadlampLow:          41,
    SelectHeadlampMatrix:       42,
    SelectHeadlampLaser:        43,
    ToggleDaytimeSignature:     44,
    ToggleWelcomeCarpet:        45,
    SelectAmbientSwatch0:       46,
    SelectAmbientSwatch1:       47,
    SelectAmbientSwatch2:       48,
    SelectAmbientSwatch3:       49,
    SelectAmbientSwatch4:       50,
    SelectRideHeightLow:        51,
    SelectRideHeightNormal:     52,
    SelectRideHeightLift:       53,
    SuspensionSoften:           54,
    SuspensionStiffen:          55,
    ToggleAntiRollBar:          56,
    SelectSeatingSport:         57,
    SelectSeatingLounge:        58,
    SelectSeatingCargo:         59,
    SelectSeatingCamp:          60,
    SeatReclineDecrease:        61,
    SeatReclineIncrease:        62,
    SeatSlideForward:           63,
    SeatSlideRearward:          64,
    CycleSeatMassageMode:       65,
    FeedPreviousStory:          66,
    FeedNextStory:              67,
    FeedSelectStory0:           68,
    FeedSelectStory1:           69,
    FeedSelectStory2:           70,
    FeedSelectStory3:           71,
    FeedToggleLike:             72,
    FeedToggleBookmark:         73,
    FeedToggleReader:           74,
    MarketFilterAll:            75,
    MarketFilterDriving:        76,
    MarketFilterMedia:          77,
    MarketTriggerSlot0:         78,
    MarketTriggerSlot1:         79,
    MarketTriggerSlot2:         80,
    MarketTriggerSlot3:         81,
    MarketTriggerSlot4:         82,
    MarketTriggerSlot5:         83,
    ArcadeSteerLeft:            84,
    ArcadeSteerRight:           85,
    ArcadeSelectLane0:          86,
    ArcadeSelectLane1:          87,
    ArcadeSelectLane2:          88,
    ArcadeTriggerBoost:         89,
    ArcadePlayAgain:            90,
    ThemeSelectCluster0:        91,
    ThemeSelectCluster1:        92,
    ThemeSelectCluster2:        93,
    ThemeSelectCluster3:        94,
    ThemeSelectCluster4:        95,
    ThemeCycleDashWidgets:      96,
    RadioStepStationDown:       97,
    RadioStepStationUp:         98,
    StorageSelectSlot0:         99,
    StorageSelectSlot1:         100,
    StorageSelectSlot2:         101,
    StorageSelectSlot3:         102,
    StorageSelectSlot4:         103,
    CameraSourceFront:          104,
    CameraSourceRear:           105,
    CameraSourceBirdsEye:       106,
    // Interactive continuous slider scrubbing zones (WebGL2 pointer enhancement)
    SliderDamperScrub:          107,
    SliderSeatReclineScrub:     108,
    SliderSeatSlideScrub:       109,
    SliderMediaProgressScrub:   110,
    OpenAndroidHomeScreen:      111,
    OpenAllAppsDrawer:          112,
    RideHeightDecrease:         113,
    RideHeightIncrease:         114,
    ToggleSuspensionBounceDemo: 115,
    SliderRideHeightScrub:      116,
    ArcadeSelectGameOutrun:     117,
    ArcadeSelectGameDrift:      118,
    ArcadeSelectGameSlalom:     119,
    ArcadeToggleGearReverse:    120,
    MediaPrevTrack:             121,
    ToggleMediaShuffle:         122,
    ToggleMediaMute:            123,
    ToggleMediaRepeat:          124,
    LaunchMessagingApp:         125,
    MessengerSelectThread0:     126,
    MessengerSelectThread1:     127,
    MessengerSelectThread2:     128,
    MessengerSelectThread3:     129,
    MessengerSelectThread4:     130,
    MessengerSelectThread5:     131,
    MessengerSelectThread6:     132,
    MessengerSelectThread7:     133,
    MessengerToggleLightTheme:  134,
    MessengerCycleAccentTint:   135,
    MessengerCycleEmojiSymbol:  136,
    MessengerSendQuickMessage:  137,
    MessengerToggleVoiceCall:   138,
    MessengerToggleVideoCall:   139,
    MessengerCyclePhotoOffset:  140,
    // Android OS Lifecycle, Gestures, Control Centre & OS Settings
    SystemUnlockScreen:         141,
    SystemWakeFromScreensaver:  142,
    SystemReplayBoot:           143,
    SystemToggleControlCentre:  144,
    SystemCloseControlCentre:   145,
    SystemSelectHomePage0:      146,
    SystemSelectHomePage1:      147,
    SystemSelectHomePage2:      148,
    SystemOpenOsSettings:       149,
    SystemCycleAnimSpeed:       150,
    SystemToggleMicroAnim:      151,
    SystemCycleWallpaper:       152,
    SystemCycleScreensaverTime: 153,
    SystemTriggerScreensaver:   154,
    SystemLockScreenNow:        155,
    SystemToggleWifi:           156,
    SystemToggleBluetooth:      157,
    SystemToggleDnd:            158,
    SystemToggleAutoHold:       159,
    SystemSliderBrightness:     160,
    SystemSliderMediaVol:       161,
    SystemDismissNotif0:        162,
    SystemDismissNotif1:        163,
    // Car Configurator: Paint Studio (Drag & Drop Expanding Circle)
    SelectCustomizerPaint:      164,
    SelectPaintPreset0:         165,
    SelectPaintPreset1:         166,
    SelectPaintPreset2:         167,
    SelectPaintPreset3:         168,
    SelectPaintPreset4:         169,
    SelectPaintPreset5:         170,
    SelectPaintPreset6:         171,
    SelectPaintPreset7:         172,
    LaunchPaintStudioApp:       173,
    // Car Configurator: Sensors, Doors, Parktronic & X-Ray Scanline
    LaunchVehicleSensorsApp:    174,
    SensorsToggleLocks:         175,
    SensorsToggleHood:          176,
    SensorsToggleTrunk:         177,
    SensorsToggleXrayScanline:  178,
    SensorsToggleOverheadCam:   179,
    SensorsSliderFrontSteer:    180,
    SensorsSliderRearSteer:     181,
    SensorsCycleParkAlert:      182,
    // Car Configurator: Tyre Condition & TPMS Diagnostics
    LaunchTyreDiagnosticsApp:   183,
    TyreSelectFL:               184,
    TyreSelectFR:               185,
    TyreSelectRL:               186,
    TyreSelectRR:               187,
    TyreAdjustPressureDown:     188,
    TyreAdjustPressureUp:       189,
    TyreResetCalibration:       190,
    // Car Configurator: Powertrain Gears & Chassis
    DynamicsSelectGearP:        191,
    DynamicsSelectGearR:        192,
    DynamicsSelectGearN:        193,
    DynamicsSelectGearD:        194,
    DynamicsCycleRegen:         195,
    DynamicsCycleSteerWeight:   196,
});

const kEditorialArticles = [
    {
        categoryTag:    "Powertrain",
        readTimeTag:    "4 min read  |  Nov 30",
        headlineText:   "Inside the 800V Silicon-Carbide Twin Inverter",
        shortListTitle: "800V Silicon-Carbide Inverter",
        summaryLine0:   "Dual-sided sintered silver cooling cuts switching losses by 38%",
        summaryLine1:   "under track load while enabling 350 kW peak DC fast charging.",
        summaryLine2:   "Torque vectoring updates every 1.2 ms across all four wheels.",
        extendedLine0:  "Hairpin copper stators and oil-immersed rotor sleeves sustain peak",
        extendedLine1:  "thermal output across twelve consecutive grand-prix laps without",
        extendedLine2:  "derating cabin climate capacity or regenerative braking.",
        baseLikeCount:  248,
    },
    {
        categoryTag:    "Aerodynamics",
        readTimeTag:    "5 min read  |  Nov 30",
        headlineText:   "Active Ground-Effect Diffuser & Venturi Tunnels",
        shortListTitle: "Active Venturi Ground-Effect",
        summaryLine0:   "Underbody strakes pair with a twin-actuator wing to balance 420 kg",
        summaryLine1:   "of downforce without penalizing highway grand-touring efficiency.",
        summaryLine2:   "In cruise mode, motorized gill louvers seal flush in 180 ms.",
        extendedLine0:  "Under threshold braking above 140 km/h, the rear wing pitches to",
        extendedLine1:  "34 degrees as an airbrake that shifts aero balance four percent",
        extendedLine2:  "rearward to stabilize high-speed corner entry.",
        baseLikeCount:  319,
    },
    {
        categoryTag:    "Acoustics",
        readTimeTag:    "3 min read  |  Nov 29",
        headlineText:   "Spatial 24-Channel Beryllium Cabin Soundstage",
        shortListTitle: "24-Channel Beryllium Audio",
        summaryLine0:   "Headrest near-field transducers isolate navigation prompts solely",
        summaryLine1:   "to the driver seat while passengers enjoy 24-bit studio masters.",
        summaryLine2:   "Road accelerometers cancel tyre cavity noise by 18 dB on tarmac.",
        extendedLine0:  "Wavefront synthesis reconstructs concert hall reflections matched",
        extendedLine1:  "to the exact seating recline angle chosen in Car Settings.",
        extendedLine2:  "Zero phase smear is maintained across all cabin seats.",
        baseLikeCount:  194,
    },
    {
        categoryTag:    "Graphics",
        readTimeTag:    "6 min read  |  Nov 28",
        headlineText:   "Zero-Readback GPU Slang Cockpit Rendering",
        shortListTitle: "GPU Slang Cockpit Renderer",
        summaryLine0:   "Every dial, Material surface, Bezier route, and TrueType glyph draws",
        summaryLine1:   "from a compact 96-byte instanced SDF stream in under 20 microseconds.",
        summaryLine2:   "Analytic anti-aliasing keeps typography sharp at any viewing angle.",
        extendedLine0:  "All four cockpit displays share one unified C++20 and Slang pipeline,",
        extendedLine1:  "eliminating off-screen texture bloat while keeping instant touch",
        extendedLine2:  "response across 3D cockpit and HiDPI tablet views.",
        baseLikeCount:  412,
    },
];

const kMarketPackages = [
    { titleText: "Track Chrono Pro",     developerText: "Frontier Motorsport", ratingSizeText: "4.9     |  48 MB", categoryGroup: 1, iconMotif: ApplicationIconMotif.ChronoGauge },
    { titleText: "Tidal Lossless HiFi",  developerText: "TIDAL Audio",         ratingSizeText: "4.8     |  64 MB", categoryGroup: 2, iconMotif: ApplicationIconMotif.HeadphoneAudio },
    { titleText: "Alpine Weather Radar", developerText: "MeteoSwiss Labs",     ratingSizeText: "4.7     |  39 MB", categoryGroup: 1, iconMotif: ApplicationIconMotif.WeatherSunCloud },
    { titleText: "Cinema Lounge HDR",    developerText: "Dolby Cabin Media",   ratingSizeText: "4.9     |  92 MB", categoryGroup: 2, iconMotif: ApplicationIconMotif.VideoCinema },
    { titleText: "PlugShare Route EV",   developerText: "Recargo Network",     ratingSizeText: "4.8     |  51 MB", categoryGroup: 1, iconMotif: ApplicationIconMotif.ChargingBolt },
    { titleText: "V2X Hazard Shield",    developerText: "Autotalks Safety",    ratingSizeText: "4.9     |  34 MB", categoryGroup: 1, iconMotif: ApplicationIconMotif.RadarShield },
];

const kAudioPlaylist = [
    { title: "Midnight City",    artist: "M83",              codec: "Lossless" },
    { title: "Nightcall",        artist: "Kavinsky",         codec: "24-bit FLAC" },
    { title: "Veridis Quo",      artist: "Daft Punk",        codec: "Dolby Atmos" },
    { title: "Genesis",          artist: "Justice",          codec: "Hi-Res PCM" },
];

function nextLcgSeed(seed)
{
    return (Math.imul(seed >>> 0, 1664525) + 1013904223) >>> 0;
}

function appendRowSettingContainer(buf, typeface, cx, cy, widthPx, heightPx, titleText, subtitleText)
{
    GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
        centerX: cx, centerY: cy, widthPx, heightPx,
        cornerRadiusPx: 20.0,
        primaryTint: [0.094, 0.098, 0.114, 0.96],
        secondaryTint: [0.074, 0.078, 0.092, 0.96],
        elevatedShadow: false,
    });

    const leftTextX = cx - 0.5 * widthPx + 24.0;
    if (subtitleText)
    {
        GaugeComponents.appendText(buf, typeface, titleText, leftTextX, cy - 10.0, 15.0, [0.95, 0.97, 0.99, 1.0], "left", 0.2);
        GaugeComponents.appendText(buf, typeface, subtitleText, leftTextX, cy + 13.0, 12.0, [0.64, 0.68, 0.76, 0.92], "left", 0.15);
    }
    else
    {
        GaugeComponents.appendText(buf, typeface, titleText, leftTextX, cy, 15.0, [0.95, 0.97, 0.99, 1.0], "left", 0.2);
    }
}

function navigateToPage(config, nextPage)
{
    if (!Array.isArray(config.navigationBackStack))
        config.navigationBackStack = [];
    if (nextPage !== HmiPageId.AppLauncherHome)
        config.launcherAllAppsOpen = false;
    if (config.activePage !== nextPage)
    {
        if (nextPage === HmiPageId.AppLauncherHome)
        {
            config.navigationBackStack.length = 0;
        }
        else if (config.activePage !== HmiPageId.RecentAppsOverview)
        {
            config.navigationBackStack.push(config.activePage);
            if (config.navigationBackStack.length > 12)
                config.navigationBackStack.shift();
        }
        config.activePage = nextPage;
    }
}

export class CenterConsoleHmiEncoder
{
    static WidthPx          = 1280;
    static HeightPx         = 720;
    static WaveformSamples  = 64;
    static WaveformChannels = 4;

    constructor()
    {
        this.waveformRgba8 = new Uint8Array(64 * 4 * 4);
        for (let i = 0; i < 64 * 4; i++)
        {
            this.waveformRgba8[i * 4]     = 128;
            this.waveformRgba8[i * 4 + 1] = 128;
            this.waveformRgba8[i * 4 + 2] = 128;
            this.waveformRgba8[i * 4 + 3] = 255;
        }
        this.sampleAccumSec   = 0.0;
        this.hitRegions       = [];
        this.arcadeLaneSpring = new SpringDamperSolver(26.0, 0.88, 1.0);
    }

    static ensureAppConfigDefaults(config)
    {
        if (config.clusterTheme === undefined)               config.clusterTheme = 2;
        if (config.activePage === undefined)                 config.activePage = HmiPageId.AppLauncherHome;
        if (config.driveProfile === undefined)               config.driveProfile = 1;
        if (config.widgetLayout === undefined)               config.widgetLayout = 2;
        if (config.driverCabinCelsius === undefined)         config.driverCabinCelsius = 20.5;
        if (config.passengerCabinCelsius === undefined)      config.passengerCabinCelsius = 21.5;
        if (config.blowerFanLevel === undefined)             config.blowerFanLevel = 3;
        if (config.driverSeatHeatLevel === undefined)        config.driverSeatHeatLevel = 1;
        if (config.passengerSeatHeatLevel === undefined)     config.passengerSeatHeatLevel = 0;
        if (config.windshieldHudEnabled === undefined)       config.windshieldHudEnabled = true;
        if (config.stabilityControlEnabled === undefined)    config.stabilityControlEnabled = true;
        if (config.tractionControlEnabled === undefined)     config.tractionControlEnabled = true;
        if (config.activeAeroEnabled === undefined)          config.activeAeroEnabled = true;
        if (config.mediaPlaying === undefined)               config.mediaPlaying = true;
        if (config.mediaTrackIndex === undefined)            config.mediaTrackIndex = 0;
        if (config.mediaTrackProgress01 === undefined)       config.mediaTrackProgress01 = 0.38;
        if (config.cabinBalanceX === undefined)              config.cabinBalanceX = 0.0;
        if (config.cabinFadeY === undefined)                 config.cabinFadeY = -0.08;
        if (config.navigationZoom === undefined)             config.navigationZoom = 1.0;
        if (config.cameraSource === undefined)               config.cameraSource = 1;
        if (config.hoveredCommand === undefined)             config.hoveredCommand = HmiCommand.None;
        if (config.launcherAllAppsOpen === undefined)        config.launcherAllAppsOpen = false;
        if (config.vehicleStudioYawRad === undefined)        config.vehicleStudioYawRad = 0.0;
        if (config.vehicleStudioPitchRad === undefined)      config.vehicleStudioPitchRad = 0.0;

        if (config.customizerSection === undefined)          config.customizerSection = 0; // 0=Lights, 1=Suspension, 2=Seating
        if (config.headlampMode === undefined)               config.headlampMode = 2;      // 0=Off, 1=Low, 2=Matrix, 3=Laser
        if (config.daytimeSignatureAmber === undefined)      config.daytimeSignatureAmber = false;
        if (config.welcomeLightCarpetActive === undefined)   config.welcomeLightCarpetActive = true;
        if (config.cabinAmbientColorIndex === undefined)     config.cabinAmbientColorIndex = 0;
        if (config.rideHeightPreset === undefined)           config.rideHeightPreset = 1;  // 0=-25mm, 1=0mm, 2=+45mm
        if (config.rideHeightMillimeters === undefined)      config.rideHeightMillimeters = 0.0;
        if (config.suspensionBounceDemoActive === undefined) config.suspensionBounceDemoActive = false;
        if (config.suspensionHeaveMeters === undefined)      config.suspensionHeaveMeters = 0.0;
        if (config.suspensionPitchRad === undefined)         config.suspensionPitchRad = 0.0;
        if (config.suspensionBouncePhaseRad === undefined)   config.suspensionBouncePhaseRad = 0.0;
        if (config.suspensionStiffness01 === undefined)      config.suspensionStiffness01 = 0.62;
        if (config.antiRollFirmActive === undefined)         config.antiRollFirmActive = true;
        if (config.mediaShuffleEnabled === undefined)        config.mediaShuffleEnabled = true;
        if (config.mediaMuted === undefined)                 config.mediaMuted = false;
        if (config.mediaRepeatEnabled === undefined)         config.mediaRepeatEnabled = false;
        if (config.seatingPreset === undefined)              config.seatingPreset = 0;     // 0=Sport, 1=Lounge, 2=Cargo, 3=Camp
        if (config.seatReclineDegrees === undefined)         config.seatReclineDegrees = 22.0;
        if (config.seatSlideNormalized === undefined)        config.seatSlideNormalized = 0.50;
        if (config.seatMassageMode === undefined)            config.seatMassageMode = 1;
        if (config.feedArticleIndex === undefined)           config.feedArticleIndex = 0;
        if (config.feedReaderExpanded === undefined)         config.feedReaderExpanded = false;
        if (config.feedLikedMask === undefined)              config.feedLikedMask = 0x02;
        if (config.feedSavedMask === undefined)              config.feedSavedMask = 0x01;
        if (config.marketCategoryIndex === undefined)        config.marketCategoryIndex = 0;
        if (config.marketInstalledMask === undefined)        config.marketInstalledMask = 0x05;
        if (config.marketDownloadingSlot === undefined)      config.marketDownloadingSlot = -1;
        if (config.marketDownloadProgress01 === undefined)   config.marketDownloadProgress01 = 0.0;
        if (config.arcadeSelectedGame === undefined)         config.arcadeSelectedGame = 0; // 0=HighwayOutrun, 1=TougeDriftArena, 2=ParktronicSlalom
        if (config.arcadePlayerLane === undefined)           config.arcadePlayerLane = 1;
        if (config.arcadeLateralMeters === undefined)        config.arcadeLateralMeters = 0.0;
        if (config.arcadeSteerAnalog === undefined)          config.arcadeSteerAnalog = 0.0;
        if (config.arcadeShieldCount === undefined)          config.arcadeShieldCount = 3;
        if (config.arcadeRoundOver === undefined)            config.arcadeRoundOver = false;
        if (config.arcadeScorePoints === undefined)          config.arcadeScorePoints = 0;
        if (config.arcadeHighScorePoints === undefined)      config.arcadeHighScorePoints = 1280;
        if (config.arcadeComboMultiplier === undefined)      config.arcadeComboMultiplier = 1;
        if (config.arcadeComboTimerSec === undefined)        config.arcadeComboTimerSec = 0.0;
        if (config.arcadeNearMissFlashSec === undefined)     config.arcadeNearMissFlashSec = 0.0;
        if (config.arcadeHitCooldownSec === undefined)       config.arcadeHitCooldownSec = 0.0;
        if (config.arcadeRoadScrollPhase === undefined)      config.arcadeRoadScrollPhase = 0.0;
        if (config.arcadeBoostRemainingSec === undefined)    config.arcadeBoostRemainingSec = 0.0;
        if (config.arcadeRandomSeed === undefined)           config.arcadeRandomSeed = 0xA341316C;
        if (!Array.isArray(config.arcadeObstacleLane))       config.arcadeObstacleLane = [0, 2, 1];
        if (!Array.isArray(config.arcadeObstacleProgress))   config.arcadeObstacleProgress = [0.12, 0.46, 0.78];
        if (config.arcadeEnergyOrbLane === undefined)        config.arcadeEnergyOrbLane = 1;
        if (config.arcadeEnergyOrbProgress === undefined)    config.arcadeEnergyOrbProgress = 0.62;
        if (config.arcadeDriftPosX === undefined)            config.arcadeDriftPosX = 0.0;
        if (config.arcadeDriftPosY === undefined)            config.arcadeDriftPosY = -10.6;
        if (config.arcadeDriftVelX === undefined)            config.arcadeDriftVelX = 11.5;
        if (config.arcadeDriftVelY === undefined)            config.arcadeDriftVelY = 0.0;
        if (config.arcadeDriftHeadingRad === undefined)      config.arcadeDriftHeadingRad = 0.48;
        if (config.arcadeDriftSlipDeg === undefined)         config.arcadeDriftSlipDeg = 27.5;
        if (config.arcadeDriftTargetZone === undefined)      config.arcadeDriftTargetZone = 0;
        if (config.arcadeSlalomPosX === undefined)           config.arcadeSlalomPosX = -13.0;
        if (config.arcadeSlalomPosY === undefined)           config.arcadeSlalomPosY = -2.4;
        if (config.arcadeSlalomHeadingRad === undefined)     config.arcadeSlalomHeadingRad = 0.0;
        if (config.arcadeSlalomSpeedMps === undefined)       config.arcadeSlalomSpeedMps = 5.4;
        if (config.arcadeSlalomReverseGear === undefined)    config.arcadeSlalomReverseGear = false;
        if (config.arcadeSlalomStageIndex === undefined)     config.arcadeSlalomStageIndex = 0;
        if (config.arcadeSlalomFrontProx01 === undefined)    config.arcadeSlalomFrontProx01 = 0.25;
        if (config.arcadeSlalomRearProx01 === undefined)     config.arcadeSlalomRearProx01 = 0.18;
        if (config.radioFrequencyMhz === undefined)          config.radioFrequencyMhz = 98.4;
        if (config.storageSelectedIndex === undefined)       config.storageSelectedIndex = 0;
        if (!Array.isArray(config.navigationBackStack))      config.navigationBackStack = [];
        if (config.messengerSelectedThread === undefined)    config.messengerSelectedThread = 3; // Default 3 = "Alamos Apartment"
        if (config.messengerLightTheme === undefined)        config.messengerLightTheme = false;
        if (config.messengerAccentTintIndex === undefined)   config.messengerAccentTintIndex = 0; // 0 = #0084FF Messenger Azure
        if (config.messengerEmojiIndex === undefined)        config.messengerEmojiIndex = 0;
        if (config.messengerSentMessageCount === undefined)  config.messengerSentMessageCount = 0;
        if (config.messengerPhotoPageOffset === undefined)   config.messengerPhotoPageOffset = 0;
        if (config.messengerVoiceCallActive === undefined)   config.messengerVoiceCallActive = false;
        if (config.messengerVideoCallActive === undefined)   config.messengerVideoCallActive = false;
        if (config.messengerCallTimerSec === undefined)      config.messengerCallTimerSec = 0.0;
        if (config.messengerDraftText === undefined)         config.messengerDraftText = "";
        if (config.messengerLastSentText === undefined)      config.messengerLastSentText = "";

        // Android OS Lifecycle, Gestures, Control Centre & Personalization
        if (config.osLifecycleMode === undefined)            config.osLifecycleMode = "boot"; // "boot" | "lock" | "active" | "screensaver"
        if (config.bootElapsedSec === undefined)             config.bootElapsedSec = 0.0;
        if (config.lockSwipeProgress01 === undefined)        config.lockSwipeProgress01 = 0.0;
        if (config.osWallpaperIndex === undefined)           config.osWallpaperIndex = 0;
        if (config.osAnimSpeedMode === undefined)            config.osAnimSpeedMode = 1; // 0=Off, 1=1.0x, 2=1.6x, 3=0.6x
        if (config.osMicroAnimEnabled === undefined)         config.osMicroAnimEnabled = true;
        if (config.osScreensaverTimeoutMode === undefined)   config.osScreensaverTimeoutMode = 1; // 0=Off, 1=30s, 2=120s
        if (config.osIdleSeconds === undefined)              config.osIdleSeconds = 0.0;
        if (config.controlCentreOpen === undefined)          config.controlCentreOpen = false;
        if (config.controlCentreSlide01 === undefined)       config.controlCentreSlide01 = 0.0;
        if (config.osBrightness01 === undefined)             config.osBrightness01 = 0.94;
        if (config.osMediaVolume01 === undefined)            config.osMediaVolume01 = 0.74;
        if (config.osWifiEnabled === undefined)              config.osWifiEnabled = true;
        if (config.osBluetoothEnabled === undefined)         config.osBluetoothEnabled = true;
        if (config.osDndEnabled === undefined)               config.osDndEnabled = false;
        if (config.osAutoHoldEnabled === undefined)          config.osAutoHoldEnabled = true;
        if (config.homePageIndex === undefined)              config.homePageIndex = 0; // 0=Hero 3D, 1=All Apps, 2=Split Widgets
        if (config.homeSlideVisual === undefined)            config.homeSlideVisual = 0.0;
        if (config.edgeBackGestureProgress01 === undefined)  config.edgeBackGestureProgress01 = 0.0;
        if (config.edgeBackGestureSide === undefined)        config.edgeBackGestureSide = 0;
        if (config.unreadNotificationMask === undefined)     config.unreadNotificationMask = 0x03;

        // Paint & Material Drag-and-Drop Expanding Circle
        if (config.vehiclePaintPresetIndex === undefined)    config.vehiclePaintPresetIndex = 0;
        if (config.prevPaintPresetIndex === undefined)       config.prevPaintPresetIndex = 0;
        if (!Array.isArray(config.paintWaveOrigin))          config.paintWaveOrigin = [0.25, 0.45, 0.86];
        if (config.paintWaveRadius === undefined)            config.paintWaveRadius = 6.5;
        if (config.paintWaveActive === undefined)            config.paintWaveActive = false;
        if (config.paintDragActive === undefined)            config.paintDragActive = false;
        if (config.paintDragPresetIndex === undefined)       config.paintDragPresetIndex = 0;
        if (config.paintDragPx === undefined)                config.paintDragPx = 0.0;
        if (config.paintDragPy === undefined)                config.paintDragPy = 0.0;
        if (config.paintDragOverCar === undefined)           config.paintDragOverCar = false;

        // Sensors, Doors, Parktronic & Tyre TPMS
        if (config.doorsLocked === undefined)                config.doorsLocked = true;
        if (config.hoodOpen === undefined)                   config.hoodOpen = false;
        if (config.tailgateOpen === undefined)               config.tailgateOpen = false;
        if (config.sensorXrayActive === undefined)           config.sensorXrayActive = false;
        if (config.sensorOverheadMode === undefined)         config.sensorOverheadMode = false;
        if (config.sensorScanlineX === undefined)            config.sensorScanlineX = -2.4;
        if (config.studioFrontSteerDegrees === undefined)    config.studioFrontSteerDegrees = 0.0;
        if (config.studioRearSteerDegrees === undefined)     config.studioRearSteerDegrees = 0.0;
        if (config.parkAlertSensitivity === undefined)       config.parkAlertSensitivity = 1;
        if (config.selectedTyreIndex === undefined)          config.selectedTyreIndex = 0;
        if (!Array.isArray(config.tyrePressuresBar))         config.tyrePressuresBar = [2.5, 2.5, 2.4, 2.4];
        if (!Array.isArray(config.tyreTempsC))               config.tyreTempsC = [41, 42, 39, 40];
        if (!Array.isArray(config.tyreTreadMm))              config.tyreTreadMm = [6.8, 6.7, 6.4, 6.5];
        if (config.selectedGearOverride === undefined)       config.selectedGearOverride = 0; // 0=P, -1=R, 1=D, 2=N
        if (config.regenLevel === undefined)                 config.regenLevel = 2;
        if (config.steeringWeightMode === undefined)         config.steeringWeightMode = 1;
    }

    advanceWaveformSamples(reading)
    {
        const dt = reading.deltaSeconds ?? (1.0 / 60.0);
        this.sampleAccumSec += dt;
        if (this.sampleAccumSec < (1.0 / 30.0)) return false;
        this.sampleAccumSec = 0.0;

        for (let row = 0; row < 4; row++)
        {
            for (let x = 0; x < 63; x++)
            {
                const dst = (row * 64 + x) * 4;
                const src = (row * 64 + x + 1) * 4;
                this.waveformRgba8[dst]     = this.waveformRgba8[src];
                this.waveformRgba8[dst + 1] = this.waveformRgba8[src + 1];
                this.waveformRgba8[dst + 2] = this.waveformRgba8[src + 2];
                this.waveformRgba8[dst + 3] = 255;
            }
        }

        const ch = [
            Math.max(0, Math.min(1, (reading.speedKph ?? 0.0) / 300.0)),
            Math.max(0, Math.min(1, reading.throttle01 ?? 0.0)),
            Math.max(0, Math.min(1, 0.5 + 0.35 * (reading.lateralG ?? 0.0))),
            Math.max(0, Math.min(1, 0.5 + 0.35 * (reading.longitudinalG ?? 0.0))),
        ];
        for (let row = 0; row < 4; row++)
        {
            const q = Math.round(ch[row] * 255.0);
            const dst = (row * 64 + 63) * 4;
            this.waveformRgba8[dst]     = q;
            this.waveformRgba8[dst + 1] = q;
            this.waveformRgba8[dst + 2] = q;
            this.waveformRgba8[dst + 3] = 255;
        }
        return true;
    }

    resolveTouch(normU, normV)
    {
        const px = Math.max(0.0, Math.min(1280.0, normU * 1280.0));
        const py = Math.max(0.0, Math.min(720.0, normV * 720.0));
        for (let i = this.hitRegions.length - 1; i >= 0; i--)
        {
            const r = this.hitRegions[i];
            if (px >= r.minX && px <= r.maxX && py >= r.minY && py <= r.maxY)
            {
                const localU = Math.max(0.0, Math.min(1.0, (px - r.minX) / Math.max(1.0, r.maxX - r.minX)));
                const localV = Math.max(0.0, Math.min(1.0, (py - r.minY) / Math.max(1.0, r.maxY - r.minY)));
                return { command: r.command, u: normU, v: normV, px, py, localU, localV };
            }
        }
        return { command: HmiCommand.None, u: normU, v: normV, px, py, localU: 0.5, localV: 0.5 };
    }

    static triggerPaintWave(config, presetIndex, origin = null)
    {
        const idx = ((presetIndex >>> 0) % VehiclePaintPresets.length);
        config.prevPaintPresetIndex    = config.vehiclePaintPresetIndex ?? 0;
        config.vehiclePaintPresetIndex = idx;
        config.paintWaveOrigin         = origin ? [...origin] : [0.35, 0.55, 0.88];
        config.paintWaveRadius         = 0.05;
        config.paintWaveActive         = true;
        if (config.osAnimSpeedMode === 0)
        {
            config.paintWaveRadius = 6.5;
            config.paintWaveActive = false;
            config.prevPaintPresetIndex = idx;
        }
    }

    static advanceApplicationTimeline(dt, config)
    {
        this.ensureAppConfigDefaults(config);
        const clampedDt = Math.max(0.0, Math.min(0.1, dt));
        const animSpeedLookup = [0.0, 1.0, 1.65, 0.55];
        const animScale = animSpeedLookup[config.osAnimSpeedMode ?? 1] ?? 1.0;

        // OS Boot Sequence -> Wallpaper Lock Screen
        if (config.osLifecycleMode === "boot")
        {
            const stepDt = clampedDt * (animScale > 0.05 ? animScale : 3.5);
            config.bootElapsedSec += stepDt;
            if (config.bootElapsedSec >= 2.65)
            {
                config.osLifecycleMode     = "lock";
                config.lockSwipeProgress01 = 0.0;
                config.osIdleSeconds       = 0.0;
            }
        }
        else if (config.osLifecycleMode === "active")
        {
            const timeouts = [0.0, 30.0, 120.0];
            const limitSec = timeouts[config.osScreensaverTimeoutMode ?? 1] ?? 30.0;
            if (limitSec > 0.0)
            {
                config.osIdleSeconds += clampedDt;
                if (config.osIdleSeconds >= limitSec)
                {
                    config.osLifecycleMode   = "screensaver";
                    config.controlCentreOpen = false;
                }
            }
        }

        // Control Centre Shade smooth spring slide
        const targetShade = config.controlCentreOpen ? 1.0 : 0.0;
        if (animScale <= 0.01)
            config.controlCentreSlide01 = targetShade;
        else
            config.controlCentreSlide01 += (targetShade - config.controlCentreSlide01) * Math.min(1.0, clampedDt * 12.0 * animScale);

        // Home Page horizontal smooth slide indicator
        const targetHome = config.launcherAllAppsOpen ? 1.0 : (config.homePageIndex ?? 0);
        if (animScale <= 0.01)
            config.homeSlideVisual = targetHome;
        else
            config.homeSlideVisual += (targetHome - config.homeSlideVisual) * Math.min(1.0, clampedDt * 11.0 * animScale);

        // 3D ControlVehicle Expanding-Circle Paint Wave Transition
        if (config.paintWaveActive)
        {
            const waveRate = 4.6 * Math.max(0.5, animScale);
            config.paintWaveRadius += clampedDt * waveRate;
            if (config.paintWaveRadius >= 5.85)
            {
                config.paintWaveActive      = false;
                config.paintWaveRadius      = 6.5;
                config.prevPaintPresetIndex = config.vehiclePaintPresetIndex;
            }
        }

        // X-Ray Cutaway Scanline Sweep across ControlVehicle
        if (config.sensorXrayActive)
        {
            const t = (performance.now() * 0.001) * Math.max(0.4, animScale);
            config.sensorScanlineX = Math.sin(t * 1.15) * 2.45;
        }

        if (config.mediaPlaying)
        {
            config.mediaTrackProgress01 += clampedDt * 0.012;
            if (config.mediaTrackProgress01 > 1.0)
            {
                config.mediaTrackProgress01 -= 1.0;
                config.mediaTrackIndex = (config.mediaTrackIndex + 1) % kAudioPlaylist.length;
            }
        }

        if (config.marketDownloadingSlot >= 0 && config.marketDownloadingSlot < 6)
        {
            config.marketDownloadProgress01 += clampedDt * 1.15;
            if (config.marketDownloadProgress01 >= 1.0)
            {
                config.marketInstalledMask |= (1 << config.marketDownloadingSlot);
                config.marketDownloadingSlot    = -1;
                config.marketDownloadProgress01 = 0.0;
            }
        }

        if (config.messengerVoiceCallActive || config.messengerVideoCallActive)
        {
            config.messengerCallTimerSec += clampedDt;
        }

        // Live Pneumatic Air Suspension Heave & Active Bounce Demonstration
        {
            const targetLiftM = (config.rideHeightMillimeters / 45.0) * 0.21;
            let goalHeaveM    = targetLiftM;
            if (config.suspensionBounceDemoActive)
            {
                config.suspensionBouncePhaseRad = (config.suspensionBouncePhaseRad + clampedDt * 3.8) % (Math.PI * 20.0);
                const ph = config.suspensionBouncePhaseRad;
                goalHeaveM += 0.145 * Math.sin(ph) + 0.032 * Math.sin(ph * 2.0);
                config.suspensionPitchRad = 0.028 * Math.cos(ph);
            }
            else
            {
                const diff = goalHeaveM - config.suspensionHeaveMeters;
                config.suspensionPitchRad = Math.max(-0.045, Math.min(0.045, diff * 0.22));
            }
            const blend = Math.min(1.0, clampedDt * 7.5);
            config.suspensionHeaveMeters += (goalHeaveM - config.suspensionHeaveMeters) * blend;
        }

        // Live 60-FPS 3-Game 3D ControlVehicle Motorsport Arcade Suite
        if (config.activePage === HmiPageId.ArcadeRacerApp && !config.arcadeRoundOver)
        {
            if (config.arcadeBoostRemainingSec > 0.0)
                config.arcadeBoostRemainingSec = Math.max(0.0, config.arcadeBoostRemainingSec - clampedDt);
            if (config.arcadeHitCooldownSec > 0.0)
                config.arcadeHitCooldownSec = Math.max(0.0, config.arcadeHitCooldownSec - clampedDt);
            if (config.arcadeNearMissFlashSec > 0.0)
                config.arcadeNearMissFlashSec = Math.max(0.0, config.arcadeNearMissFlashSec - clampedDt);
            if (config.arcadeComboTimerSec > 0.0)
            {
                config.arcadeComboTimerSec = Math.max(0.0, config.arcadeComboTimerSec - clampedDt);
                if (config.arcadeComboTimerSec <= 0.0) config.arcadeComboMultiplier = 1;
            }

            if (config.arcadeSelectedGame === 0)
            {
                // Game 0: Wangan Outrun GT (3D Highway Night Weaver + Near-Miss Slipstream!)
                const targetY = -(config.arcadePlayerLane - 1.0) * 3.35 + (config.arcadeSteerAnalog ?? 0.0) * -2.2;
                config.arcadeLateralMeters += (targetY - config.arcadeLateralMeters) * Math.min(1.0, clampedDt * 14.0);

                const boostActive = config.arcadeBoostRemainingSec > 0.0;
                const speedMul    = boostActive ? 1.85 : 1.0;
                const combo       = Math.max(1, config.arcadeComboMultiplier);
                config.arcadeRoadScrollPhase = (config.arcadeRoadScrollPhase + clampedDt * 2.1 * speedMul) % 1.0;
                config.arcadeScorePoints += Math.max(1, Math.round(clampedDt * 90.0 * speedMul * combo));
                if (config.arcadeScorePoints > config.arcadeHighScorePoints)
                    config.arcadeHighScorePoints = config.arcadeScorePoints;

                config.arcadeEnergyOrbProgress += clampedDt * 0.52 * speedMul;
                if (config.arcadeEnergyOrbProgress >= 0.82 && config.arcadeEnergyOrbProgress <= 0.96 &&
                    config.arcadeEnergyOrbLane === config.arcadePlayerLane)
                {
                    config.arcadeScorePoints += 200 * combo;
                    config.arcadeBoostRemainingSec = Math.min(3.0, config.arcadeBoostRemainingSec + 1.4);
                    if (config.arcadeScorePoints > config.arcadeHighScorePoints)
                        config.arcadeHighScorePoints = config.arcadeScorePoints;
                    config.arcadeEnergyOrbProgress = 1.25;
                }
                if (config.arcadeEnergyOrbProgress > 1.15)
                {
                    config.arcadeEnergyOrbProgress = -0.08;
                    config.arcadeRandomSeed = nextLcgSeed(config.arcadeRandomSeed);
                    config.arcadeEnergyOrbLane = (config.arcadeRandomSeed >>> 18) % 3;
                }

                for (let i = 0; i < 3; i++)
                {
                    const prevProg = config.arcadeObstacleProgress[i];
                    const laneRate = (0.46 + 0.07 * i) * speedMul;
                    config.arcadeObstacleProgress[i] += clampedDt * laneRate;
                    const prog = config.arcadeObstacleProgress[i];

                    if (prog >= 0.82 && prog <= 0.95 && config.arcadeHitCooldownSec <= 0.0)
                    {
                        const laneDiff = Math.abs(config.arcadeObstacleLane[i] - config.arcadePlayerLane);
                        if (laneDiff === 0)
                        {
                            if (boostActive)
                            {
                                config.arcadeScorePoints += 180 * combo;
                                config.arcadeObstacleProgress[i] = 1.22;
                            }
                            else
                            {
                                config.arcadeHitCooldownSec  = 0.85;
                                config.arcadeComboMultiplier = 1;
                                if (config.arcadeShieldCount > 0) config.arcadeShieldCount -= 1;
                                if (config.arcadeShieldCount === 0) config.arcadeRoundOver = true;
                            }
                        }
                        else if (laneDiff === 1 && prevProg < 0.88 && prog >= 0.88)
                        {
                            config.arcadeComboMultiplier = Math.min(8, config.arcadeComboMultiplier + 1);
                            config.arcadeComboTimerSec   = 3.8;
                            config.arcadeNearMissFlashSec = 0.75;
                            config.arcadeScorePoints += 250 * config.arcadeComboMultiplier;
                            if (config.arcadeScorePoints > config.arcadeHighScorePoints)
                                config.arcadeHighScorePoints = config.arcadeScorePoints;
                        }
                    }
                    if (config.arcadeObstacleProgress[i] > 1.12)
                    {
                        config.arcadeObstacleProgress[i] -= 1.18;
                        config.arcadeRandomSeed = nextLcgSeed(config.arcadeRandomSeed);
                        config.arcadeObstacleLane[i] = (config.arcadeRandomSeed >>> 16) % 3;
                    }
                }
            }
            else if (config.arcadeSelectedGame === 1)
            {
                // Game 1: Touge Drift Arena (Real 2D Slip-Angle Counter-Steer Powerslide + 4 Apex Clipping Zones!)
                config.arcadeRoadScrollPhase = (config.arcadeRoadScrollPhase + clampedDt * 1.4) % 1.0;
                const curRadius = Math.max(3.5, Math.hypot(config.arcadeDriftPosX, config.arcadeDriftPosY));
                const curTheta  = Math.atan2(config.arcadeDriftPosY, config.arcadeDriftPosX);
                const steerCmd  = (config.arcadePlayerLane - 1) + (config.arcadeSteerAnalog ?? 0.0);
                const targetR   = Math.max(6.8, Math.min(14.2, 10.6 + steerCmd * 2.8));
                const nextR     = curRadius + (targetR - curRadius) * Math.min(1.0, clampedDt * 4.5);
                const omega     = (config.arcadeBoostRemainingSec > 0.0) ? 1.48 : 1.08;
                const nextTheta = curTheta + clampedDt * omega;

                const nextX = nextR * Math.cos(nextTheta);
                const nextY = nextR * Math.sin(nextTheta);
                config.arcadeDriftVelX = (nextX - config.arcadeDriftPosX) / Math.max(clampedDt, 1.0e-3);
                config.arcadeDriftVelY = (nextY - config.arcadeDriftPosY) / Math.max(clampedDt, 1.0e-3);
                config.arcadeDriftPosX = nextX;
                config.arcadeDriftPosY = nextY;

                const velHeading = Math.atan2(config.arcadeDriftVelY, config.arcadeDriftVelX);
                const slipKick   = ((config.arcadeBoostRemainingSec > 0.0) ? 0.72 : 0.48) - steerCmd * 0.16;
                config.arcadeDriftHeadingRad = velHeading + slipKick;
                config.arcadeDriftSlipDeg    = Math.abs(slipKick) * (180.0 / Math.PI);

                const combo = Math.max(1, config.arcadeComboMultiplier);
                if (config.arcadeDriftSlipDeg > 14.0)
                    config.arcadeScorePoints += Math.max(1, Math.round(clampedDt * config.arcadeDriftSlipDeg * 3.4 * combo));

                const zoneAng = (config.arcadeDriftTargetZone % 4) * (0.5 * Math.PI);
                const zoneX   = 10.6 * Math.cos(zoneAng);
                const zoneY   = 10.6 * Math.sin(zoneAng);
                if (Math.hypot(nextX - zoneX, nextY - zoneY) < 3.4)
                {
                    config.arcadeDriftTargetZone  = (config.arcadeDriftTargetZone + 1) % 4;
                    config.arcadeComboMultiplier  = Math.min(8, config.arcadeComboMultiplier + 1);
                    config.arcadeComboTimerSec    = 4.5;
                    config.arcadeNearMissFlashSec = 0.80;
                    config.arcadeScorePoints     += 350 * config.arcadeComboMultiplier;
                }
                if (config.arcadeScorePoints > config.arcadeHighScorePoints)
                    config.arcadeHighScorePoints = config.arcadeScorePoints;
            }
            else
            {
                // Game 2: Parktronic Slalom & Target Bay Challenge (Live Ultrasonic Proximity!)
                const gearSign  = config.arcadeSlalomReverseGear ? -1.0 : 1.0;
                const targetSpd = gearSign * ((config.arcadeBoostRemainingSec > 0.0) ? 8.2 : 5.4);
                config.arcadeSlalomSpeedMps += (targetSpd - config.arcadeSlalomSpeedMps) * Math.min(1.0, clampedDt * 6.0);

                const steerNorm = -(config.arcadePlayerLane - 1) - (config.arcadeSteerAnalog ?? 0.0);
                config.arcadeSlalomHeadingRad += steerNorm * (config.arcadeSlalomSpeedMps * 0.14) * clampedDt;
                config.arcadeSlalomPosX       += Math.cos(config.arcadeSlalomHeadingRad) * config.arcadeSlalomSpeedMps * clampedDt;
                config.arcadeSlalomPosY       += Math.sin(config.arcadeSlalomHeadingRad) * config.arcadeSlalomSpeedMps * clampedDt;
                config.arcadeSlalomPosY        = Math.max(-6.2, Math.min(6.2, config.arcadeSlalomPosY));
                config.arcadeSlalomPosX        = Math.max(-15.0, Math.min(15.5, config.arcadeSlalomPosX));
                config.arcadeRoadScrollPhase   = (config.arcadeRoadScrollPhase + clampedDt * 0.9) % 1.0;

                const stageShift = (config.arcadeSlalomStageIndex % 3) * 0.85;
                const pylons = [
                    [-5.0,  2.1 - stageShift],
                    [ 1.2, -2.2 + stageShift],
                    [ 7.2,  1.9 - stageShift * 0.5],
                ];
                const ch = Math.cos(config.arcadeSlalomHeadingRad);
                const sh = Math.sin(config.arcadeSlalomHeadingRad);
                const fx = config.arcadeSlalomPosX + ch * 2.8, fy = config.arcadeSlalomPosY + sh * 2.8;
                const rx = config.arcadeSlalomPosX - ch * 2.8, ry = config.arcadeSlalomPosY - sh * 2.8;

                let minFront = 12.0, minRear = 12.0;
                for (const [px, py] of pylons)
                {
                    const df = Math.hypot(fx - px, fy - py);
                    const dr = Math.hypot(rx - px, ry - py);
                    minFront = Math.min(minFront, df);
                    minRear  = Math.min(minRear,  dr);
                    if (Math.min(df, dr) < 1.35 && config.arcadeHitCooldownSec <= 0.0)
                    {
                        config.arcadeHitCooldownSec  = 0.95;
                        config.arcadeComboMultiplier = 1;
                        if (config.arcadeShieldCount > 0) config.arcadeShieldCount -= 1;
                        if (config.arcadeShieldCount === 0) config.arcadeRoundOver = true;
                    }
                }
                config.arcadeSlalomFrontProx01 = Math.max(0.08, Math.min(1.0, 1.0 - (minFront - 1.4) / 6.5));
                config.arcadeSlalomRearProx01  = Math.max(0.08, Math.min(1.0, 1.0 - (minRear  - 1.4) / 6.5));

                if (Math.hypot(config.arcadeSlalomPosX - 12.8, config.arcadeSlalomPosY) < 2.8)
                {
                    config.arcadeComboMultiplier  = Math.min(8, config.arcadeComboMultiplier + 1);
                    config.arcadeComboTimerSec    = 6.0;
                    config.arcadeNearMissFlashSec = 1.0;
                    config.arcadeScorePoints     += 1000 * config.arcadeComboMultiplier;
                    if (config.arcadeScorePoints > config.arcadeHighScorePoints)
                        config.arcadeHighScorePoints = config.arcadeScorePoints;
                    config.arcadeSlalomStageIndex = (config.arcadeSlalomStageIndex + 1) % 3;
                    config.arcadeSlalomPosX       = -13.0;
                    config.arcadeSlalomPosY       = (config.arcadeSlalomStageIndex === 1) ? 2.6 : -2.6;
                    config.arcadeSlalomHeadingRad = 0.0;
                }
            }
        }
    }

    static applyTouchResult(hitOrCommand, config)
    {
        this.ensureAppConfigDefaults(config);
        const cmd    = (typeof hitOrCommand === "number") ? hitOrCommand : (hitOrCommand?.command ?? HmiCommand.None);
        const localU = (typeof hitOrCommand === "object" && hitOrCommand !== null) ? (hitOrCommand.localU ?? 0.5) : 0.5;
        const localV = (typeof hitOrCommand === "object" && hitOrCommand !== null) ? (hitOrCommand.localV ?? 0.5) : 0.5;

        const triggerMarketSlot = slot => {
            const bit = 1 << slot;
            if ((config.marketInstalledMask & bit) !== 0)
            {
                const targets = [
                    HmiPageId.VehicleDynamics,
                    HmiPageId.MediaAcoustics,
                    HmiPageId.CabinClimate,
                    HmiPageId.MediaAcoustics,
                    HmiPageId.RouteNavigation,
                    HmiPageId.CameraTelemetry,
                ];
                navigateToPage(config, targets[slot % 6]);
            }
            else if (config.marketDownloadingSlot === slot)
            {
                config.marketDownloadingSlot    = -1;
                config.marketDownloadProgress01 = 0.0;
            }
            else
            {
                config.marketDownloadingSlot    = slot;
                config.marketDownloadProgress01 = 0.06;
            }
        };

        switch (cmd)
        {
            case HmiCommand.OpenAppLauncherGrid:
            case HmiCommand.OpenAndroidHomeScreen:
                config.launcherAllAppsOpen = false;
                config.homePageIndex       = 0;
                config.controlCentreOpen   = false;
                navigateToPage(config, HmiPageId.AppLauncherHome);
                break;
            case HmiCommand.OpenAllAppsDrawer:
                config.launcherAllAppsOpen = true;
                config.homePageIndex       = 1;
                config.controlCentreOpen   = false;
                navigateToPage(config, HmiPageId.AppLauncherHome);
                break;
            case HmiCommand.OpenRecentAppsOverview:   navigateToPage(config, HmiPageId.RecentAppsOverview); break;
            case HmiCommand.AndroidNavigateBack:
                if (config.activePage === HmiPageId.AppLauncherHome && config.launcherAllAppsOpen)
                {
                    config.launcherAllAppsOpen = false;
                }
                else if (Array.isArray(config.navigationBackStack) && config.navigationBackStack.length > 0)
                {
                    config.activePage = config.navigationBackStack.pop();
                }
                else
                {
                    config.activePage          = HmiPageId.AppLauncherHome;
                    config.launcherAllAppsOpen = false;
                }
                break;

            case HmiCommand.SelectPageNavigation:     navigateToPage(config, HmiPageId.RouteNavigation); break;
            case HmiCommand.SelectPageDynamics:       navigateToPage(config, HmiPageId.VehicleDynamics); break;
            case HmiCommand.SelectPageClimate:        navigateToPage(config, HmiPageId.CabinClimate); break;
            case HmiCommand.SelectPageCamera:         navigateToPage(config, HmiPageId.CameraTelemetry); break;
            case HmiCommand.SelectPageMedia:          navigateToPage(config, HmiPageId.MediaAcoustics); break;
            case HmiCommand.LaunchCarCustomizerApp:   navigateToPage(config, HmiPageId.VehicleCustomizerApp); break;
            case HmiCommand.LaunchEditorialFeedApp:   navigateToPage(config, HmiPageId.EditorialFeedApp); break;
            case HmiCommand.LaunchApplicationMarket:  navigateToPage(config, HmiPageId.ApplicationMarketApp); break;
            case HmiCommand.LaunchArcadeGameApp:      navigateToPage(config, HmiPageId.ArcadeRacerApp); break;
            case HmiCommand.LaunchAppearanceApp:      navigateToPage(config, HmiPageId.AppearanceThemeApp); break;
            case HmiCommand.LaunchStorageFilesApp:    navigateToPage(config, HmiPageId.TelemetryStorageApp); break;
            case HmiCommand.LaunchMessagingApp:       navigateToPage(config, HmiPageId.MessagingChatApp); break;

            case HmiCommand.SelectDriveComfort:       config.driveProfile = 0; break;
            case HmiCommand.SelectDriveSport:         config.driveProfile = 1; break;
            case HmiCommand.SelectDriveTrack:         config.driveProfile = 2; break;
            case HmiCommand.SelectDriveDrift:         config.driveProfile = 3; break;

            case HmiCommand.CycleClusterTheme:        config.clusterTheme = (config.clusterTheme + 1) % 5; break;
            case HmiCommand.ToggleStabilityEsc:       config.stabilityControlEnabled = !config.stabilityControlEnabled; break;
            case HmiCommand.ToggleTractionTcs:        config.tractionControlEnabled  = !config.tractionControlEnabled; break;
            case HmiCommand.ToggleAeroWing:           config.activeAeroEnabled       = !config.activeAeroEnabled; break;
            case HmiCommand.ToggleWindshieldHud:      config.windshieldHudEnabled    = !config.windshieldHudEnabled; break;

            case HmiCommand.DriverTempUp:             config.driverCabinCelsius    = Math.min(28.0, config.driverCabinCelsius + 0.5); break;
            case HmiCommand.DriverTempDown:           config.driverCabinCelsius    = Math.max(16.0, config.driverCabinCelsius - 0.5); break;
            case HmiCommand.PassengerTempUp:          config.passengerCabinCelsius = Math.min(28.0, config.passengerCabinCelsius + 0.5); break;
            case HmiCommand.PassengerTempDown:        config.passengerCabinCelsius = Math.max(16.0, config.passengerCabinCelsius - 0.5); break;
            case HmiCommand.FanSpeedStep:             config.blowerFanLevel        = (config.blowerFanLevel + 1) % 8; break;
            case HmiCommand.ToggleSeatHeatLeft:       config.driverSeatHeatLevel    = (config.driverSeatHeatLevel + 1) % 4; break;
            case HmiCommand.ToggleSeatHeatRight:      config.passengerSeatHeatLevel = (config.passengerSeatHeatLevel + 1) % 4; break;

            case HmiCommand.MediaPlayPause:           config.mediaPlaying = !config.mediaPlaying; break;
            case HmiCommand.MediaPrevTrack:
                config.mediaTrackIndex      = (config.mediaTrackIndex + kAudioPlaylist.length - 1) % kAudioPlaylist.length;
                config.mediaTrackProgress01 = 0.08;
                break;
            case HmiCommand.MediaNextTrack:
                config.mediaTrackIndex      = (config.mediaTrackIndex + 1) % kAudioPlaylist.length;
                config.mediaTrackProgress01 = 0.08;
                break;
            case HmiCommand.ToggleMediaShuffle:       config.mediaShuffleEnabled = !config.mediaShuffleEnabled; break;
            case HmiCommand.ToggleMediaMute:          config.mediaMuted          = !config.mediaMuted; break;
            case HmiCommand.ToggleMediaRepeat:        config.mediaRepeatEnabled  = !config.mediaRepeatEnabled; break;
            case HmiCommand.SliderMediaProgressScrub:
                config.mediaTrackProgress01 = Math.max(0.0, Math.min(1.0, localU));
                break;

            case HmiCommand.NavigationZoomIn:         config.navigationZoom = Math.min(2.5, config.navigationZoom + 0.25); break;
            case HmiCommand.NavigationZoomOut:        config.navigationZoom = Math.max(0.5, config.navigationZoom - 0.25); break;
            case HmiCommand.SoundstagePadTouch:
                config.cabinBalanceX = Math.max(-1.0, Math.min(1.0, (localU - 0.5) * 2.0));
                config.cabinFadeY    = Math.max(-1.0, Math.min(1.0, (localV - 0.5) * 2.0));
                break;

            case HmiCommand.SelectCustomizerLighting:   config.customizerSection = 0; break;
            case HmiCommand.SelectCustomizerSuspension: config.customizerSection = 1; break;
            case HmiCommand.SelectCustomizerSeating:    config.customizerSection = 2; break;
            case HmiCommand.SelectCustomizerPaint:      config.customizerSection = 3; break;
            case HmiCommand.LaunchPaintStudioApp:
                config.customizerSection = 3;
                navigateToPage(config, HmiPageId.VehicleCustomizerApp);
                break;
            case HmiCommand.SelectPaintPreset0:
            case HmiCommand.SelectPaintPreset1:
            case HmiCommand.SelectPaintPreset2:
            case HmiCommand.SelectPaintPreset3:
            case HmiCommand.SelectPaintPreset4:
            case HmiCommand.SelectPaintPreset5:
            case HmiCommand.SelectPaintPreset6:
            case HmiCommand.SelectPaintPreset7:
                this.triggerPaintWave(config, cmd - HmiCommand.SelectPaintPreset0);
                break;

            case HmiCommand.CycleHeadlampMode:          config.headlampMode = (config.headlampMode + 1) % 4; break;
            case HmiCommand.SelectHeadlampOff:          config.headlampMode = 0; break;
            case HmiCommand.SelectHeadlampLow:          config.headlampMode = 1; break;
            case HmiCommand.SelectHeadlampMatrix:       config.headlampMode = 2; break;
            case HmiCommand.SelectHeadlampLaser:        config.headlampMode = 3; break;
            case HmiCommand.ToggleDaytimeSignature:     config.daytimeSignatureAmber    = !config.daytimeSignatureAmber; break;
            case HmiCommand.ToggleWelcomeCarpet:        config.welcomeLightCarpetActive = !config.welcomeLightCarpetActive; break;
            case HmiCommand.SelectAmbientSwatch0:       config.cabinAmbientColorIndex = 0; break;
            case HmiCommand.SelectAmbientSwatch1:       config.cabinAmbientColorIndex = 1; break;
            case HmiCommand.SelectAmbientSwatch2:       config.cabinAmbientColorIndex = 2; break;
            case HmiCommand.SelectAmbientSwatch3:       config.cabinAmbientColorIndex = 3; break;
            case HmiCommand.SelectAmbientSwatch4:       config.cabinAmbientColorIndex = 4; break;

            case HmiCommand.SelectRideHeightLow:
                config.rideHeightPreset           = 0;
                config.rideHeightMillimeters      = -25.0;
                config.suspensionBounceDemoActive = false;
                config.suspensionStiffness01      = 0.84;
                break;
            case HmiCommand.SelectRideHeightNormal:
                config.rideHeightPreset           = 1;
                config.rideHeightMillimeters      = 0.0;
                config.suspensionBounceDemoActive = false;
                config.suspensionStiffness01      = 0.54;
                break;
            case HmiCommand.SelectRideHeightLift:
                config.rideHeightPreset           = 2;
                config.rideHeightMillimeters      = 45.0;
                config.suspensionBounceDemoActive = false;
                config.suspensionStiffness01      = 0.36;
                break;
            case HmiCommand.RideHeightDecrease:
                config.suspensionBounceDemoActive = false;
                config.rideHeightMillimeters      = Math.max(-45.0, config.rideHeightMillimeters - 10.0);
                config.rideHeightPreset           = config.rideHeightMillimeters <= -15.0 ? 0 : (config.rideHeightMillimeters >= 15.0 ? 2 : 1);
                break;
            case HmiCommand.RideHeightIncrease:
                config.suspensionBounceDemoActive = false;
                config.rideHeightMillimeters      = Math.min(65.0, config.rideHeightMillimeters + 10.0);
                config.rideHeightPreset           = config.rideHeightMillimeters <= -15.0 ? 0 : (config.rideHeightMillimeters >= 15.0 ? 2 : 1);
                break;
            case HmiCommand.SliderRideHeightScrub:
                config.suspensionBounceDemoActive = false;
                config.rideHeightMillimeters      = -45.0 + Math.max(0.0, Math.min(1.0, localU)) * 110.0;
                config.rideHeightPreset           = config.rideHeightMillimeters <= -15.0 ? 0 : (config.rideHeightMillimeters >= 15.0 ? 2 : 1);
                break;
            case HmiCommand.ToggleSuspensionBounceDemo:
                config.suspensionBounceDemoActive = !config.suspensionBounceDemoActive;
                break;
            case HmiCommand.SuspensionSoften:
                config.suspensionStiffness01 = Math.max(0.10, config.suspensionStiffness01 - 0.12);
                break;
            case HmiCommand.SuspensionStiffen:
                config.suspensionStiffness01 = Math.min(1.00, config.suspensionStiffness01 + 0.12);
                break;
            case HmiCommand.SliderDamperScrub:
                config.suspensionStiffness01 = Math.max(0.05, Math.min(1.0, localU));
                break;
            case HmiCommand.ToggleAntiRollBar:
                config.antiRollFirmActive = !config.antiRollFirmActive;
                break;

            case HmiCommand.SelectSeatingSport:
                config.seatingPreset       = 0;
                config.seatReclineDegrees  = 18.0;
                config.seatSlideNormalized = 0.44;
                break;
            case HmiCommand.SelectSeatingLounge:
                config.seatingPreset       = 1;
                config.seatReclineDegrees  = 42.0;
                config.seatSlideNormalized = 0.82;
                break;
            case HmiCommand.SelectSeatingCargo:
                config.seatingPreset       = 2;
                config.seatReclineDegrees  = 20.0;
                config.seatSlideNormalized = 0.36;
                break;
            case HmiCommand.SelectSeatingCamp:
                config.seatingPreset       = 3;
                config.seatReclineDegrees  = 64.0;
                config.seatSlideNormalized = 0.92;
                break;
            case HmiCommand.SeatReclineDecrease:
                config.seatReclineDegrees = Math.max(14.0, config.seatReclineDegrees - 4.0);
                break;
            case HmiCommand.SeatReclineIncrease:
                config.seatReclineDegrees = Math.min(64.0, config.seatReclineDegrees + 4.0);
                break;
            case HmiCommand.SliderSeatReclineScrub:
                config.seatReclineDegrees = 14.0 + Math.max(0.0, Math.min(1.0, localU)) * 50.0;
                break;
            case HmiCommand.SeatSlideForward:
                config.seatSlideNormalized = Math.max(0.0, config.seatSlideNormalized - 0.10);
                break;
            case HmiCommand.SeatSlideRearward:
                config.seatSlideNormalized = Math.min(1.0, config.seatSlideNormalized + 0.10);
                break;
            case HmiCommand.SliderSeatSlideScrub:
                config.seatSlideNormalized = Math.max(0.0, Math.min(1.0, localU));
                break;
            case HmiCommand.CycleSeatMassageMode:
                config.seatMassageMode = (config.seatMassageMode + 1) % 3;
                break;

            case HmiCommand.FeedPreviousStory:  config.feedArticleIndex = (config.feedArticleIndex + 3) % 4; break;
            case HmiCommand.FeedNextStory:      config.feedArticleIndex = (config.feedArticleIndex + 1) % 4; break;
            case HmiCommand.FeedSelectStory0:   config.feedArticleIndex = 0; break;
            case HmiCommand.FeedSelectStory1:   config.feedArticleIndex = 1; break;
            case HmiCommand.FeedSelectStory2:   config.feedArticleIndex = 2; break;
            case HmiCommand.FeedSelectStory3:   config.feedArticleIndex = 3; break;
            case HmiCommand.FeedToggleLike:     config.feedLikedMask ^= (1 << (config.feedArticleIndex % 4)); break;
            case HmiCommand.FeedToggleBookmark: config.feedSavedMask ^= (1 << (config.feedArticleIndex % 4)); break;
            case HmiCommand.FeedToggleReader:   config.feedReaderExpanded = !config.feedReaderExpanded; break;

            case HmiCommand.MarketFilterAll:     config.marketCategoryIndex = 0; break;
            case HmiCommand.MarketFilterDriving: config.marketCategoryIndex = 1; break;
            case HmiCommand.MarketFilterMedia:   config.marketCategoryIndex = 2; break;
            case HmiCommand.MarketTriggerSlot0:  triggerMarketSlot(0); break;
            case HmiCommand.MarketTriggerSlot1:  triggerMarketSlot(1); break;
            case HmiCommand.MarketTriggerSlot2:  triggerMarketSlot(2); break;
            case HmiCommand.MarketTriggerSlot3:  triggerMarketSlot(3); break;
            case HmiCommand.MarketTriggerSlot4:  triggerMarketSlot(4); break;
            case HmiCommand.MarketTriggerSlot5:  triggerMarketSlot(5); break;

            case HmiCommand.ArcadeSelectGameOutrun:
            case HmiCommand.ArcadeSelectGameDrift:
            case HmiCommand.ArcadeSelectGameSlalom:
                config.arcadeSelectedGame       = (cmd === HmiCommand.ArcadeSelectGameOutrun) ? 0 : ((cmd === HmiCommand.ArcadeSelectGameDrift) ? 1 : 2);
                config.arcadeRoundOver          = false;
                config.arcadeShieldCount        = 3;
                config.arcadePlayerLane         = 1;
                config.arcadeComboMultiplier    = 1;
                config.arcadeComboTimerSec      = 0.0;
                config.arcadeNearMissFlashSec   = 0.0;
                config.arcadeBoostRemainingSec  = 0.0;
                config.arcadeHitCooldownSec     = 0.0;
                config.arcadeSlalomPosX         = -13.0;
                config.arcadeSlalomPosY         = -2.4;
                config.arcadeSlalomHeadingRad   = 0.0;
                config.arcadeSlalomReverseGear  = false;
                break;
            case HmiCommand.ArcadeToggleGearReverse:
                config.arcadeSlalomReverseGear = !config.arcadeSlalomReverseGear;
                break;
            case HmiCommand.ArcadeSteerLeft:
                if (!config.arcadeRoundOver && config.arcadePlayerLane > 0) config.arcadePlayerLane -= 1;
                break;
            case HmiCommand.ArcadeSteerRight:
                if (!config.arcadeRoundOver && config.arcadePlayerLane < 2) config.arcadePlayerLane += 1;
                break;
            case HmiCommand.ArcadeSelectLane0:
                if (!config.arcadeRoundOver) config.arcadePlayerLane = 0;
                break;
            case HmiCommand.ArcadeSelectLane1:
                if (!config.arcadeRoundOver) config.arcadePlayerLane = 1;
                break;
            case HmiCommand.ArcadeSelectLane2:
                if (!config.arcadeRoundOver) config.arcadePlayerLane = 2;
                break;
            case HmiCommand.ArcadeTriggerBoost:
                if (!config.arcadeRoundOver) config.arcadeBoostRemainingSec = 2.4;
                break;
            case HmiCommand.ArcadePlayAgain:
                config.arcadeRoundOver          = false;
                config.arcadeShieldCount        = 3;
                config.arcadeScorePoints        = 0;
                config.arcadePlayerLane         = 1;
                config.arcadeComboMultiplier    = 1;
                config.arcadeComboTimerSec      = 0.0;
                config.arcadeNearMissFlashSec   = 0.0;
                config.arcadeBoostRemainingSec  = 0.0;
                config.arcadeHitCooldownSec     = 0.0;
                config.arcadeObstacleLane       = [0, 2, 1];
                config.arcadeObstacleProgress   = [0.05, 0.42, 0.76];
                config.arcadeEnergyOrbLane      = 1;
                config.arcadeEnergyOrbProgress  = 0.58;
                config.arcadeSlalomPosX         = -13.0;
                config.arcadeSlalomPosY         = -2.4;
                config.arcadeSlalomHeadingRad   = 0.0;
                config.arcadeSlalomReverseGear  = false;
                break;

            case HmiCommand.ThemeSelectCluster0:   config.clusterTheme = 0; break;
            case HmiCommand.ThemeSelectCluster1:   config.clusterTheme = 1; break;
            case HmiCommand.ThemeSelectCluster2:   config.clusterTheme = 2; break;
            case HmiCommand.ThemeSelectCluster3:   config.clusterTheme = 3; break;
            case HmiCommand.ThemeSelectCluster4:   config.clusterTheme = 4; break;
            case HmiCommand.ThemeCycleDashWidgets: config.widgetLayout = (config.widgetLayout + 1) % 6; break;

            case HmiCommand.RadioStepStationDown:
                config.radioFrequencyMhz -= 0.4;
                if (config.radioFrequencyMhz < 88.0) config.radioFrequencyMhz = 107.6;
                break;
            case HmiCommand.RadioStepStationUp:
                config.radioFrequencyMhz += 0.4;
                if (config.radioFrequencyMhz > 107.8) config.radioFrequencyMhz = 88.4;
                break;

            case HmiCommand.StorageSelectSlot0: config.storageSelectedIndex = 0; break;
            case HmiCommand.StorageSelectSlot1: config.storageSelectedIndex = 1; break;
            case HmiCommand.StorageSelectSlot2: config.storageSelectedIndex = 2; break;
            case HmiCommand.StorageSelectSlot3: config.storageSelectedIndex = 3; break;
            case HmiCommand.StorageSelectSlot4: config.storageSelectedIndex = 4; break;

            case HmiCommand.CameraSourceFront:    config.cameraSource = 0; break;
            case HmiCommand.CameraSourceRear:     config.cameraSource = 1; break;
            case HmiCommand.CameraSourceBirdsEye: config.cameraSource = 2; break;

            case HmiCommand.MessengerSelectThread0:
            case HmiCommand.MessengerSelectThread1:
            case HmiCommand.MessengerSelectThread2:
            case HmiCommand.MessengerSelectThread3:
            case HmiCommand.MessengerSelectThread4:
            case HmiCommand.MessengerSelectThread5:
            case HmiCommand.MessengerSelectThread6:
            case HmiCommand.MessengerSelectThread7:
                config.messengerSelectedThread   = cmd - HmiCommand.MessengerSelectThread0;
                config.messengerSentMessageCount = 0;
                config.messengerLastSentText     = "";
                break;
            case HmiCommand.MessengerToggleLightTheme:
                config.messengerLightTheme = !config.messengerLightTheme;
                break;
            case HmiCommand.MessengerCycleAccentTint:
                config.messengerAccentTintIndex = ((config.messengerAccentTintIndex ?? 0) + 1) % 5;
                break;
            case HmiCommand.MessengerCycleEmojiSymbol:
                config.messengerEmojiIndex = ((config.messengerEmojiIndex ?? 0) + 1) % 4;
                break;
            case HmiCommand.MessengerSendQuickMessage:
                if (config.messengerDraftText && config.messengerDraftText.trim().length > 0)
                {
                    config.messengerLastSentText = config.messengerDraftText.trim();
                    config.messengerDraftText    = "";
                }
                else
                {
                    config.messengerLastSentText = "";
                }
                config.messengerSentMessageCount = (config.messengerSentMessageCount ?? 0) + 1;
                break;
            case HmiCommand.MessengerToggleVoiceCall:
                config.messengerVoiceCallActive = !config.messengerVoiceCallActive;
                if (config.messengerVoiceCallActive) config.messengerVideoCallActive = false;
                else config.messengerCallTimerSec = 0.0;
                break;
            case HmiCommand.MessengerToggleVideoCall:
                config.messengerVideoCallActive = !config.messengerVideoCallActive;
                if (config.messengerVideoCallActive) config.messengerVoiceCallActive = false;
                else config.messengerCallTimerSec = 0.0;
                break;
            case HmiCommand.MessengerCyclePhotoOffset:
                config.messengerPhotoPageOffset = ((config.messengerPhotoPageOffset ?? 0) + 1) % 3;
                break;

            // --- Android OS Lifecycle, Control Centre, Gestures & Settings ---
            case HmiCommand.SystemUnlockScreen:
                config.osLifecycleMode     = "active";
                config.lockSwipeProgress01 = 0.0;
                config.osIdleSeconds       = 0.0;
                break;
            case HmiCommand.SystemWakeFromScreensaver:
                config.osLifecycleMode     = "lock";
                config.lockSwipeProgress01 = 0.0;
                config.osIdleSeconds       = 0.0;
                break;
            case HmiCommand.SystemReplayBoot:
                config.osLifecycleMode     = "boot";
                config.bootElapsedSec      = 0.0;
                config.controlCentreOpen   = false;
                break;
            case HmiCommand.SystemToggleControlCentre:
                config.controlCentreOpen = !config.controlCentreOpen;
                break;
            case HmiCommand.SystemCloseControlCentre:
                config.controlCentreOpen = false;
                break;
            case HmiCommand.SystemSelectHomePage0:
                config.homePageIndex       = 0;
                config.launcherAllAppsOpen = false;
                navigateToPage(config, HmiPageId.AppLauncherHome);
                break;
            case HmiCommand.SystemSelectHomePage1:
                config.homePageIndex       = 1;
                config.launcherAllAppsOpen = true;
                navigateToPage(config, HmiPageId.AppLauncherHome);
                break;
            case HmiCommand.SystemSelectHomePage2:
                config.homePageIndex       = 2;
                config.launcherAllAppsOpen = false;
                navigateToPage(config, HmiPageId.AppLauncherHome);
                break;
            case HmiCommand.SystemOpenOsSettings:
                config.controlCentreOpen = false;
                navigateToPage(config, HmiPageId.OsSettingsApp);
                break;
            case HmiCommand.SystemCycleAnimSpeed:
                config.osAnimSpeedMode = ((config.osAnimSpeedMode ?? 1) + 1) % 4;
                break;
            case HmiCommand.SystemToggleMicroAnim:
                config.osMicroAnimEnabled = !config.osMicroAnimEnabled;
                break;
            case HmiCommand.SystemCycleWallpaper:
                config.osWallpaperIndex = ((config.osWallpaperIndex ?? 0) + 1) % 4;
                break;
            case HmiCommand.SystemCycleScreensaverTime:
                config.osScreensaverTimeoutMode = ((config.osScreensaverTimeoutMode ?? 1) + 1) % 3;
                break;
            case HmiCommand.SystemTriggerScreensaver:
                config.osLifecycleMode   = "screensaver";
                config.controlCentreOpen = false;
                break;
            case HmiCommand.SystemLockScreenNow:
                config.osLifecycleMode     = "lock";
                config.lockSwipeProgress01 = 0.0;
                config.controlCentreOpen   = false;
                break;
            case HmiCommand.SystemToggleWifi:
                config.osWifiEnabled = !config.osWifiEnabled;
                break;
            case HmiCommand.SystemToggleBluetooth:
                config.osBluetoothEnabled = !config.osBluetoothEnabled;
                break;
            case HmiCommand.SystemToggleDnd:
                config.osDndEnabled = !config.osDndEnabled;
                break;
            case HmiCommand.SystemToggleAutoHold:
                config.osAutoHoldEnabled = !config.osAutoHoldEnabled;
                break;
            case HmiCommand.SystemSliderBrightness:
                config.osBrightness01 = Math.max(0.25, Math.min(1.0, localU));
                break;
            case HmiCommand.SystemSliderMediaVol:
                config.osMediaVolume01 = Math.max(0.0, Math.min(1.0, localU));
                break;
            case HmiCommand.SystemDismissNotif0:
                config.unreadNotificationMask &= ~0x01;
                break;
            case HmiCommand.SystemDismissNotif1:
                config.unreadNotificationMask &= ~0x02;
                break;

            // --- Car Configurator: Sensors, Doors, Parktronic & X-Ray ---
            case HmiCommand.LaunchVehicleSensorsApp:
                config.controlCentreOpen = false;
                navigateToPage(config, HmiPageId.VehicleSensorsApp);
                break;
            case HmiCommand.SensorsToggleLocks:
                config.doorsLocked = !config.doorsLocked;
                break;
            case HmiCommand.SensorsToggleHood:
                config.hoodOpen = !config.hoodOpen;
                break;
            case HmiCommand.SensorsToggleTrunk:
                config.tailgateOpen = !config.tailgateOpen;
                break;
            case HmiCommand.SensorsToggleXrayScanline:
                config.sensorXrayActive = !config.sensorXrayActive;
                break;
            case HmiCommand.SensorsToggleOverheadCam:
                config.sensorOverheadMode = !config.sensorOverheadMode;
                break;
            case HmiCommand.SensorsSliderFrontSteer:
                config.studioFrontSteerDegrees = -32.0 + Math.max(0.0, Math.min(1.0, localU)) * 64.0;
                break;
            case HmiCommand.SensorsSliderRearSteer:
                config.studioRearSteerDegrees = -12.0 + Math.max(0.0, Math.min(1.0, localU)) * 24.0;
                break;
            case HmiCommand.SensorsCycleParkAlert:
                config.parkAlertSensitivity = ((config.parkAlertSensitivity ?? 1) + 1) % 3;
                break;

            // --- Car Configurator: Tyre Condition & TPMS ---
            case HmiCommand.LaunchTyreDiagnosticsApp:
                config.controlCentreOpen = false;
                navigateToPage(config, HmiPageId.TyreDiagnosticsApp);
                break;
            case HmiCommand.TyreSelectFL: config.selectedTyreIndex = 0; break;
            case HmiCommand.TyreSelectFR: config.selectedTyreIndex = 1; break;
            case HmiCommand.TyreSelectRL: config.selectedTyreIndex = 2; break;
            case HmiCommand.TyreSelectRR: config.selectedTyreIndex = 3; break;
            case HmiCommand.TyreAdjustPressureDown:
            {
                const idx = (config.selectedTyreIndex ?? 0) % 4;
                config.tyrePressuresBar[idx] = Math.max(1.6, Number((config.tyrePressuresBar[idx] - 0.1).toFixed(1)));
                break;
            }
            case HmiCommand.TyreAdjustPressureUp:
            {
                const idx = (config.selectedTyreIndex ?? 0) % 4;
                config.tyrePressuresBar[idx] = Math.min(3.4, Number((config.tyrePressuresBar[idx] + 0.1).toFixed(1)));
                break;
            }
            case HmiCommand.TyreResetCalibration:
                config.tyrePressuresBar = [2.5, 2.5, 2.4, 2.4];
                config.tyreTempsC       = [41, 42, 39, 40];
                break;

            // --- Car Configurator: Powertrain Gears & Chassis ---
            case HmiCommand.DynamicsSelectGearP: config.selectedGearOverride = 0; break;
            case HmiCommand.DynamicsSelectGearR: config.selectedGearOverride = -1; break;
            case HmiCommand.DynamicsSelectGearN: config.selectedGearOverride = 2; break;
            case HmiCommand.DynamicsSelectGearD: config.selectedGearOverride = 1; break;
            case HmiCommand.DynamicsCycleRegen:
                config.regenLevel = ((config.regenLevel ?? 2) + 1) % 3;
                break;
            case HmiCommand.DynamicsCycleSteerWeight:
                config.steeringWeightMode = ((config.steeringWeightMode ?? 1) + 1) % 3;
                break;

            default: break;
        }
    }

    encodeSurface(buf, typeface, reading, config)
    {
        CenterConsoleHmiEncoder.ensureAppConfigDefaults(config);
        buf.resetCycle();
        this.hitRegions.length = 0;

        const accent = GraphicalInterfaceWidgets.queryAmbientAccentTint(config.cabinAmbientColorIndex);
        const dt = Math.max(0.001, Math.min(0.1, reading.deltaSeconds ?? (1.0 / 60.0)));
        this.arcadeLaneSpring.advance(config.arcadePlayerLane, dt);

        // 0A. Android Boot Sequence
        if (config.osLifecycleMode === "boot")
        {
            this.encodeBootSequenceOverlay(buf, typeface, config, accent);
            return;
        }

        // 0B. Ambient OLED Screensaver (3D overhead silhouette + dim telemetry)
        if (config.osLifecycleMode === "screensaver")
        {
            this.encodeScreensaverOverlay(buf, typeface, reading, config, accent);
            return;
        }

        // 1. Full-bleed Matte-Obsidian Vignette or Home Aurora Silk Wallpaper
        if (config.activePage === HmiPageId.AppLauncherHome || config.activePage === HmiPageId.RecentAppsOverview)
            GraphicalInterfaceWidgets.appendAuroraSilkWallpaper(buf, 0.0, 0.0, 1280.0, 720.0, accent, config.osWallpaperIndex ?? 0);
        else
            GraphicalInterfaceWidgets.appendObsidianVignetteCanvas(buf, 0.0, 0.0, 1280.0, 720.0, accent);

        // 2. Active full-bleed application page (y = 34..664)
        switch (config.activePage)
        {
            case HmiPageId.AppLauncherHome:      this.encodeAndroidHomeLauncher(buf, typeface, reading, config, accent); break;
            case HmiPageId.VehicleCustomizerApp: this.encodeVehicleCustomizerPage(buf, typeface, reading, config, accent); break;
            case HmiPageId.EditorialFeedApp:     this.encodeEditorialFeedPage(buf, typeface, config, accent); break;
            case HmiPageId.ApplicationMarketApp: this.encodeApplicationMarketPage(buf, typeface, config, accent); break;
            case HmiPageId.ArcadeRacerApp:       this.encodeArcadeRacerPage(buf, typeface, config, accent); break;
            case HmiPageId.RecentAppsOverview:   this.encodeRecentAppsOverviewPage(buf, typeface, config, accent); break;
            case HmiPageId.RouteNavigation:      this.encodeRouteNavigationPage(buf, typeface, reading, config, accent); break;
            case HmiPageId.VehicleDynamics:      this.encodeVehicleDynamicsPage(buf, typeface, reading, config, accent); break;
            case HmiPageId.CabinClimate:         this.encodeCabinClimatePage(buf, typeface, reading, config, accent); break;
            case HmiPageId.CameraTelemetry:      this.encodeCameraTelemetryPage(buf, typeface, reading, config, accent); break;
            case HmiPageId.MediaAcoustics:       this.encodeMediaAcousticsPage(buf, typeface, reading, config, accent); break;
            case HmiPageId.AppearanceThemeApp:   this.encodeAppearanceThemePage(buf, typeface, config, accent); break;
            case HmiPageId.TelemetryStorageApp:  this.encodeTelemetryStoragePage(buf, typeface, reading, config, accent); break;
            case HmiPageId.MessagingChatApp:     this.encodeMessagingChatPage(buf, typeface, reading, config); break;
            case HmiPageId.VehicleSensorsApp:    this.encodeVehicleSensorsPage(buf, typeface, reading, config, accent); break;
            case HmiPageId.TyreDiagnosticsApp:   this.encodeTyreDiagnosticsPage(buf, typeface, reading, config, accent); break;
            case HmiPageId.OsSettingsApp:        this.encodeOsSettingsPage(buf, typeface, config, accent); break;
            default:                             this.encodeAndroidHomeLauncher(buf, typeface, reading, config, accent); break;
        }

        // 3. Top Android 14 System Status Bar (tap or swipe down for Control Centre!)
        const speedKph = reading.speedKph ?? 0.0;
        const effGear  = (speedKph >= 0.5) ? (reading.activeGear ?? 0) : (config.selectedGearOverride ?? 0);
        let centerPill = effGear < 0 ? "0 km/h  |  Reverse" : (effGear === 1 ? "0 km/h  |  Drive" : (effGear === 2 ? "0 km/h  |  Neutral" : "Parked  |  P"));
        if (speedKph >= 0.5)
        {
            const gearStr = effGear < 0 ? "R" : (effGear === 0 ? "N" : `D${effGear}`);
            centerPill = `${Math.round(speedKph)} km/h  |  ${gearStr}`;
        }
        GraphicalInterfaceWidgets.appendTopStatusHeaderBar(buf, typeface, {
            originX: 0.0, originY: 0.0, widthPx: 1280.0,
            clockText: "10:24",
            dateText: "Mon, Nov 30",
            centerStatusText: centerPill,
            batteryPercent: Math.round(Math.max(5.0, Math.min(100.0, (reading.fuelLevel01 ?? 0.84) * 100.0))),
            wirelessConnected: config.osWifiEnabled !== false,
        });
        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.SystemToggleControlCentre, 640.0, 17.0, 1280.0, 34.0);

        // 4. Bottom Android 14 Taskbar & 3-Button System Navigation (◁ ○ ▢)
        GraphicalInterfaceWidgets.appendBottomNavigationDockBar(buf, this.hitRegions, typeface, {
            originX: 0.0, originY: 664.0, widthPx: 1280.0, heightPx: 56.0,
            driverTempCelsius: config.driverCabinCelsius,
            passengerTempCelsius: config.passengerCabinCelsius,
            cabinFanLevel: config.blowerFanLevel,
            homeActive: config.activePage === HmiPageId.AppLauncherHome,
            recentsActive: config.activePage === HmiPageId.RecentAppsOverview,
            backHovered: config.hoveredCommand === HmiCommand.AndroidNavigateBack,
            homeHovered: config.hoveredCommand === HmiCommand.OpenAppLauncherGrid,
            recentsHovered: config.hoveredCommand === HmiCommand.OpenRecentAppsOverview,
            driverDownHovered: config.hoveredCommand === HmiCommand.DriverTempDown,
            driverUpHovered: config.hoveredCommand === HmiCommand.DriverTempUp,
            passengerDownHovered: config.hoveredCommand === HmiCommand.PassengerTempDown,
            passengerUpHovered: config.hoveredCommand === HmiCommand.PassengerTempUp,
            fanHovered: config.hoveredCommand === HmiCommand.FanSpeedStep,
            accentTint: accent,
        }, HmiCommand);

        // 5. Brightness Dimmer Layer (live Control Centre brightness slider!)
        const bright = config.osBrightness01 ?? 0.94;
        if (bright < 0.98)
        {
            const dimA = Math.max(0.0, Math.min(0.62, (1.0 - bright) * 0.72));
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: 640.0, centerY: 360.0, widthPx: 1280.0, heightPx: 720.0, cornerRadiusPx: 0.0,
                primaryColor: [0.0, 0.0, 0.0, dimA], secondaryColor: [0.0, 0.0, 0.0, dimA],
            });
        }

        // 6. Floating Paint Swatch Drag Orb (overlaid smoothly across UI during drag-and-drop!)
        if (config.paintDragActive)
        {
            const preset = VehiclePaintPresets[(config.paintDragPresetIndex ?? 0) % VehiclePaintPresets.length];
            const ox = config.paintDragPx ?? 640.0;
            const oy = config.paintDragPy ?? 360.0;
            const overCar = Boolean(config.paintDragOverCar);
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: ox, centerY: oy, widthPx: overCar ? 74.0 : 58.0, heightPx: overCar ? 74.0 : 58.0,
                cornerRadiusPx: overCar ? 37.0 : 29.0, haloRadiusPx: overCar ? 18.0 : 8.0,
                borderThicknessPx: 2.5,
                primaryColor: [preset.rgb[0], preset.rgb[1], preset.rgb[2], 0.96],
                secondaryColor: overCar ? [0.98, 0.99, 1.0, 1.0] : accent,
            });
            GaugeComponents.appendText(
                buf, typeface, overCar ? `Drop on car: ${preset.label}` : preset.label,
                ox, oy - 48.0, 12.5, [0.98, 0.99, 1.0, 0.98], "center", 0.3);
        }

        // 7. Android Control Centre & Notification Shade Overlay (slides down from top!)
        if ((config.controlCentreSlide01 ?? 0.0) > 0.02)
        {
            this.encodeControlCentreShade(buf, typeface, reading, config, accent);
        }

        // 8. Android Edge Predictive Back Swipe Pill
        if ((config.edgeBackGestureProgress01 ?? 0.0) > 0.02)
        {
            const p = Math.min(1.0, config.edgeBackGestureProgress01);
            const fromRight = config.edgeBackGestureSide === 1;
            const pillX = fromRight ? (1280.0 - p * 34.0) : (p * 34.0);
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: pillX, centerY: 360.0, widthPx: 44.0, heightPx: 92.0, cornerRadiusPx: 22.0,
                primaryColor: [0.14, 0.18, 0.26, 0.92 * p], secondaryColor: accent, borderThicknessPx: 1.5,
            });
            GaugeComponents.appendChevronSignal(buf, pillX, 360.0, 8.0, 2.5, 5.5, fromRight ? kPi : 0.0, 0.0, [1.0, 1.0, 1.0, p]);
        }

        // 9. Wallpaper Lock Screen (slides smoothly upward on swipe-up unlock!)
        if (config.osLifecycleMode === "lock")
        {
            this.encodeWallpaperLockScreen(buf, typeface, reading, config, accent);
        }
    }

    encodeAndroidHomeLauncher(buf, typeface, reading, config, accent)
    {
        const unreadMsg = ((config.unreadNotificationMask ?? 0) & 0x01) !== 0;
        const homeApps = [
            { motif: ApplicationIconMotif.PaintPalette,       cmd: HmiCommand.LaunchPaintStudioApp,    label: "Paint studio",    notify: false },
            { motif: ApplicationIconMotif.VehicleSliders,     cmd: HmiCommand.LaunchCarCustomizerApp,  label: "Car settings",    notify: false },
            { motif: ApplicationIconMotif.RadarShield,        cmd: HmiCommand.LaunchVehicleSensorsApp, label: "Sensors & doors", notify: false },
            { motif: ApplicationIconMotif.TyreDiagnostic,     cmd: HmiCommand.LaunchTyreDiagnosticsApp,label: "Tyre TPMS",       notify: false },
            { motif: ApplicationIconMotif.ClimateBreeze,      cmd: HmiCommand.SelectPageClimate,       label: "Climate",         notify: false },
            { motif: ApplicationIconMotif.ChronoGauge,        cmd: HmiCommand.SelectPageDynamics,      label: "Powertrain",      notify: false },
            { motif: ApplicationIconMotif.AppearanceSwatches, cmd: HmiCommand.LaunchAppearanceApp,     label: "Cluster & HUD",   notify: false },
            { motif: ApplicationIconMotif.RoutePin,           cmd: HmiCommand.SelectPageNavigation,    label: "Maps",            notify: false },
            { motif: ApplicationIconMotif.PrismMarket,        cmd: HmiCommand.LaunchApplicationMarket, label: "Play Store",      notify: false },
            { motif: ApplicationIconMotif.ArcadeGamepad,      cmd: HmiCommand.LaunchArcadeGameApp,     label: "Game center",     notify: false },
            { motif: ApplicationIconMotif.MessengerBubble,    cmd: HmiCommand.LaunchMessagingApp,      label: "Messenger",       notify: unreadMsg },
            { motif: ApplicationIconMotif.HeadphoneAudio,     cmd: HmiCommand.SelectPageMedia,         label: "Bluetooth music", notify: false },
            { motif: ApplicationIconMotif.CameraAperture,     cmd: HmiCommand.SelectPageCamera,        label: "360 Cameras",     notify: false },
            { motif: ApplicationIconMotif.EditorialLayers,    cmd: HmiCommand.LaunchEditorialFeedApp,  label: "Discover",        notify: false },
            { motif: ApplicationIconMotif.FolderDirectory,    cmd: HmiCommand.LaunchStorageFilesApp,   label: "Files",           notify: false },
            { motif: ApplicationIconMotif.SettingsGear,       cmd: HmiCommand.SystemOpenOsSettings,    label: "OS settings",     notify: false },
        ];

        const activeHp = config.launcherAllAppsOpen ? 1 : (config.homePageIndex ?? 0);

        const appendHomePaginationDots = (dotY) => {
            const dotCmds = [HmiCommand.SystemSelectHomePage0, HmiCommand.SystemSelectHomePage1, HmiCommand.SystemSelectHomePage2];
            for (let d = 0; d < 3; d++)
            {
                const dx = 612.0 + d * 28.0;
                const activeDot = (activeHp === d);
                GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, dotCmds[d], dx, dotY, 26.0, 24.0);
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: dx, centerY: dotY,
                    widthPx: activeDot ? 22.0 : 8.0, heightPx: 7.0, cornerRadiusPx: 3.5,
                    primaryColor: activeDot ? [0.95, 0.98, 1.0, 0.96] : [0.52, 0.62, 0.78, 0.72],
                    secondaryColor: activeDot ? accent : [0.52, 0.62, 0.78, 0.72],
                });
            }
        };

        if (activeHp === 0)
        {
            // --- PAGE 0: CLEAN ANDROID HOME HERO STAGE WITH 3D CONTROLVEHICLE CENTERPIECE ---
            GaugeComponents.appendStudioMeshViewport(buf, 640.0, 294.0, 1060.0, 424.0, 0.0, true, 0.0);

            GaugeComponents.appendText(buf, typeface, "10:24", 56.0, 84.0, 52.0, [0.98, 0.99, 1.0, 1.0], "left", 0.4);
            GaugeComponents.appendText(
                buf, typeface, "Monday, Nov 30  |  22.0 deg Clear sky  |  Swipe left/right",
                58.0, 130.0, 13.5, [0.76, 0.84, 0.95, 0.92], "left", 0.2);

            GraphicalInterfaceWidgets.appendSearchFieldCapsule(
                buf, this.hitRegions, typeface, HmiCommand.OpenAllAppsDrawer,
                1068.0, 82.0, 316.0, 42.0, "Search apps & vehicle",
                config.hoveredCommand === HmiCommand.OpenAllAppsDrawer);

            const beamShort = ["Lights: Off", "Lights: Low", "Lights: Matrix", "Lights: Laser"];
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.CycleHeadlampMode, {
                centerX: 248.0, centerY: 496.0, widthPx: 168.0, heightPx: 36.0,
                labelText: beamShort[(config.headlampMode ?? 2) % 4],
                selectedActive: (config.headlampMode ?? 2) > 0,
                hoveredFocus: config.hoveredCommand === HmiCommand.CycleHeadlampMode,
                accentTint: accent, textScalePx: 12.5,
            });

            const paintLabel = VehiclePaintPresets[(config.vehiclePaintPresetIndex ?? 0) % VehiclePaintPresets.length].label;
            const speedKph = reading.speedKph ?? 0.0;
            const gear     = reading.activeGear ?? 0;
            const stageCaption = (speedKph < 0.5 && gear === 0)
                ? `ControlVehicle GT  |  ${paintLabel}  |  Drag 360 deg`
                : `ControlVehicle GT  |  ${Math.round(speedKph)} km/h  |  ${Math.round(reading.engineRpm ?? 0)} rpm`;
            GaugeComponents.appendText(buf, typeface, stageCaption, 640.0, 496.0, 13.0, [0.74, 0.82, 0.94, 0.90], "center", 0.2);

            const track = kAudioPlaylist[(config.mediaTrackIndex ?? 0) % kAudioPlaylist.length];
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.MediaPlayPause, {
                centerX: 1030.0, centerY: 496.0, widthPx: 244.0, heightPx: 36.0,
                labelText: `${config.mediaPlaying ? "Playing" : "Paused"}  |  ${track.title}`,
                selectedActive: config.mediaPlaying,
                hoveredFocus: config.hoveredCommand === HmiCommand.MediaPlayPause,
                accentTint: [0.76, 0.62, 1.00, 1.0], textScalePx: 12.0,
            });

            appendHomePaginationDots(538.0);

            // Floating Frosted Android Favorites Dock (5 favorite apps + 9-dot All Apps launcher button)
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: 640.0, centerY: 602.0, widthPx: 616.0, heightPx: 84.0, cornerRadiusPx: 30.0,
                outlineThicknessPx: 1.0,
                primaryTint: [0.092, 0.114, 0.168, 0.78], secondaryTint: [0.064, 0.080, 0.124, 0.86],
            });
            GaugeComponents.appendOrientedBar(buf, 816.0, 578.0, 816.0, 626.0, 1.0, [0.42, 0.52, 0.68, 0.36], 0.0);

            const dockItems = [
                { motif: ApplicationIconMotif.RoutePin,        cmd: HmiCommand.SelectPageNavigation,    cx: 392.0, notify: false },
                { motif: ApplicationIconMotif.PaintPalette,    cmd: HmiCommand.LaunchPaintStudioApp,    cx: 482.0, notify: false },
                { motif: ApplicationIconMotif.PrismMarket,     cmd: HmiCommand.LaunchApplicationMarket, cx: 572.0, notify: false },
                { motif: ApplicationIconMotif.MessengerBubble, cmd: HmiCommand.LaunchMessagingApp,      cx: 662.0, notify: unreadMsg },
                { motif: ApplicationIconMotif.HeadphoneAudio,  cmd: HmiCommand.SelectPageMedia,         cx: 752.0, notify: false },
                { motif: ApplicationIconMotif.AppDrawerDots,   cmd: HmiCommand.OpenAllAppsDrawer,       cx: 876.0, notify: false },
            ];
            for (const item of dockItems)
            {
                GraphicalInterfaceWidgets.appendSquircleApplicationIcon(buf, this.hitRegions, typeface, item.cmd, {
                    centerX: item.cx, centerY: 602.0, dimensionPx: 58.0,
                    motif: item.motif, captionText: "",
                    hoveredFocus: config.hoveredCommand === item.cmd,
                    notificationDot: item.notify,
                });
            }
            return;
        }

        if (activeHp === 2)
        {
            // --- PAGE 2: SPLIT TELEMETRY & ANDROID WIDGET STACK DASHBOARD ---
            // Left Hero Card: Live 3D ControlVehicle + Quick Vehicle Actions
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: 342.0, centerY: 326.0, widthPx: 620.0, heightPx: 530.0, cornerRadiusPx: 28.0,
                primaryTint: [0.082, 0.098, 0.138, 0.90], secondaryTint: [0.054, 0.064, 0.092, 0.96],
            });
            GaugeComponents.appendStudioMeshViewport(buf, 342.0, 250.0, 588.0, 326.0, 22.0, true, 0.0);
            GaugeComponents.appendText(buf, typeface, "ControlVehicle GT  |  Live Telemetry", 56.0, 88.0, 16.0, [0.96, 0.98, 1.0, 1.0], "left", 0.2);
            GaugeComponents.appendText(
                buf, typeface,
                `${config.doorsLocked ? "Doors Locked" : "Doors Unlocked"}  |  Range ${Math.round(reading.estimatedRangeKm ?? 390)} km`,
                56.0, 112.0, 12.0, accent, "left", 0.15);

            const avgBar = ((config.tyrePressuresBar[0] + config.tyrePressuresBar[1] + config.tyrePressuresBar[2] + config.tyrePressuresBar[3]) * 0.25).toFixed(1);
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SensorsToggleLocks, {
                centerX: 146.0, centerY: 468.0, widthPx: 170.0, heightPx: 42.0,
                labelText: config.doorsLocked ? "Unlock Doors" : "Lock Doors",
                selectedActive: !config.doorsLocked, accentTint: accent, textScalePx: 12.5,
            });
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.LaunchPaintStudioApp, {
                centerX: 342.0, centerY: 468.0, widthPx: 184.0, heightPx: 42.0,
                labelText: "Paint & Wrap", filledPrimary: true, accentTint: accent, textScalePx: 12.5,
            });
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.LaunchTyreDiagnosticsApp, {
                centerX: 538.0, centerY: 468.0, widthPx: 170.0, heightPx: 42.0,
                labelText: `Tyres ${avgBar} bar`, accentTint: accent, textScalePx: 12.5,
            });
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.LaunchVehicleSensorsApp, {
                centerX: 244.0, centerY: 530.0, widthPx: 266.0, heightPx: 40.0,
                labelText: "Sensors & X-Ray Cutaway", accentTint: accent, textScalePx: 12.5,
            });
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SelectPageDynamics, {
                centerX: 520.0, centerY: 530.0, widthPx: 236.0, heightPx: 40.0,
                labelText: "Gears & Powertrain", accentTint: accent, textScalePx: 12.5,
            });

            // Right Top Card: Navigation Quick Widget
            GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.SelectPageNavigation, 960.0, 168.0, 560.0, 210.0);
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: 960.0, centerY: 168.0, widthPx: 560.0, heightPx: 210.0, cornerRadiusPx: 26.0,
                primaryTint: [0.088, 0.104, 0.146, 0.94], secondaryTint: [0.060, 0.072, 0.104, 0.96],
            });
            GaugeComponents.appendText(buf, typeface, "Navigation  |  Alpine Pass E35", 704.0, 96.0, 15.5, [0.96, 0.98, 1.0, 1.0], "left", 0.2);
            GaugeComponents.appendText(buf, typeface, "Turn right in 420 m  |  14 min ETA", 704.0, 122.0, 12.5, accent, "left", 0.15);
            GaugeComponents.appendQuadraticBezier(buf, 720.0, 232.0, 860.0, 170.0, 1180.0, 146.0, 4.0, accent, [0.4, 0.85, 1.0, 0.9]);
            GaugeComponents.appendChevronSignal(buf, 840.0, 194.0, 9.0, 2.5, 6.0, -0.35, 0.0, [1.0, 1.0, 1.0, 0.95]);

            // Right Middle Card: Audio & Waveform Widget
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: 960.0, centerY: 368.0, widthPx: 560.0, heightPx: 154.0, cornerRadiusPx: 24.0,
                primaryTint: [0.088, 0.104, 0.146, 0.94], secondaryTint: [0.060, 0.072, 0.104, 0.96],
            });
            const trk = kAudioPlaylist[(config.mediaTrackIndex ?? 0) % kAudioPlaylist.length];
            GaugeComponents.appendText(buf, typeface, `${trk.title}  -  ${trk.artist}`, 704.0, 318.0, 14.5, [0.96, 0.98, 1.0, 1.0], "left", 0.15);
            GraphicalInterfaceWidgets.appendSymmetricSoundwaveStrip(buf, 892.0, 374.0, 372.0, 42.0, reading.elapsedSeconds ?? 0.0, config.mediaPlaying && !config.mediaMuted, accent);
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.MediaPlayPause, {
                centerX: 1164.0, centerY: 374.0, widthPx: 110.0, heightPx: 40.0,
                labelText: config.mediaPlaying ? "Pause" : "Play", filledPrimary: true, accentTint: accent, textScalePx: 13.0,
            });

            // Right Bottom Card: Quick Apps & System Shortcuts
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: 960.0, centerY: 526.0, widthPx: 560.0, heightPx: 128.0, cornerRadiusPx: 24.0,
                primaryTint: [0.088, 0.104, 0.146, 0.94], secondaryTint: [0.060, 0.072, 0.104, 0.96],
            });
            const quickWidgets = [
                { motif: ApplicationIconMotif.ArcadeGamepad,   cmd: HmiCommand.LaunchArcadeGameApp,     cx: 744.0 },
                { motif: ApplicationIconMotif.MessengerBubble, cmd: HmiCommand.LaunchMessagingApp,      cx: 852.0 },
                { motif: ApplicationIconMotif.PrismMarket,     cmd: HmiCommand.LaunchApplicationMarket, cx: 960.0 },
                { motif: ApplicationIconMotif.ClimateBreeze,   cmd: HmiCommand.SelectPageClimate,       cx: 1068.0 },
                { motif: ApplicationIconMotif.SettingsGear,    cmd: HmiCommand.SystemOpenOsSettings,    cx: 1176.0 },
            ];
            for (const qw of quickWidgets)
            {
                GraphicalInterfaceWidgets.appendSquircleApplicationIcon(buf, this.hitRegions, typeface, qw.cmd, {
                    centerX: qw.cx, centerY: 526.0, dimensionPx: 64.0, motif: qw.motif,
                    hoveredFocus: config.hoveredCommand === qw.cmd,
                });
            }

            appendHomePaginationDots(620.0);
            return;
        }

        // --- PAGE 1: FULL-SCREEN ANDROID ALL-APPS DRAWER GRID (16 Apps in 6x3) ---
        GraphicalInterfaceWidgets.appendSearchFieldCapsule(
            buf, this.hitRegions, typeface, HmiCommand.LaunchApplicationMarket,
            640.0, 76.0, 460.0, 40.0, "Search apps, vehicle settings & Play Store",
            config.hoveredCommand === HmiCommand.LaunchApplicationMarket);

        for (let i = 0; i < homeApps.length; i++)
        {
            const col = i % 6;
            const row = Math.floor(i / 6);
            const app = homeApps[i];
            GraphicalInterfaceWidgets.appendSquircleApplicationIcon(buf, this.hitRegions, typeface, app.cmd, {
                centerX: 140.0 + col * 200.0,
                centerY: 170.0 + row * 158.0,
                dimensionPx: 74.0,
                motif: app.motif,
                captionText: app.label,
                hoveredFocus: config.hoveredCommand === app.cmd,
                notificationDot: app.notify,
            });
        }

        appendHomePaginationDots(624.0);
    }

    encodeVehicleCustomizerPage(buf, typeface, reading, config, accent)
    {
        // Left Android Settings Navigation Drawer
        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 154.0, centerY: 347.0, widthPx: 260.0, heightPx: 602.0, cornerRadiusPx: 26.0,
            primaryTint: [0.086, 0.102, 0.142, 0.98], secondaryTint: [0.072, 0.086, 0.120, 0.98],
        });
        GraphicalInterfaceWidgets.appendApplicationTopBar(
            buf, this.hitRegions, typeface, 36.0, 58.0, 236.0, "Car settings", "",
            config.hoveredCommand === HmiCommand.AndroidNavigateBack, HmiCommand.AndroidNavigateBack);

        const drawerTabs = [
            { sec: 3, cmd: HmiCommand.SelectCustomizerPaint,      label: "Paint & material" },
            { sec: 0, cmd: HmiCommand.SelectCustomizerLighting,   label: "Lights & ambient" },
            { sec: 1, cmd: HmiCommand.SelectCustomizerSuspension, label: "Air suspension" },
            { sec: 2, cmd: HmiCommand.SelectCustomizerSeating,    label: "Seats & cabin" },
        ];
        for (let i = 0; i < drawerTabs.length; i++)
        {
            const tab = drawerTabs[i];
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, tab.cmd, {
                centerX: 154.0, centerY: 142.0 + i * 52.0, widthPx: 228.0, heightPx: 44.0,
                labelText: tab.label,
                selectedActive: config.customizerSection === tab.sec,
                hoveredFocus: config.hoveredCommand === tab.cmd,
                accentTint: accent, textScalePx: 13.5,
            });
        }

        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.LaunchVehicleSensorsApp, {
            centerX: 154.0, centerY: 364.0, widthPx: 228.0, heightPx: 38.0,
            labelText: "Sensors & X-Ray ->", hoveredFocus: config.hoveredCommand === HmiCommand.LaunchVehicleSensorsApp,
            accentTint: [0.36, 0.84, 1.0, 1.0], textScalePx: 12.2,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.LaunchTyreDiagnosticsApp, {
            centerX: 154.0, centerY: 410.0, widthPx: 228.0, heightPx: 38.0,
            labelText: "Tyres & TPMS ->", hoveredFocus: config.hoveredCommand === HmiCommand.LaunchTyreDiagnosticsApp,
            accentTint: [0.34, 0.92, 0.66, 1.0], textScalePx: 12.2,
        });

        // Vehicle Summary Box at bottom of left drawer
        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 154.0, centerY: 552.0, widthPx: 228.0, heightPx: 154.0, cornerRadiusPx: 22.0,
            primaryTint: [0.11, 0.13, 0.18, 0.95], secondaryTint: [0.09, 0.11, 0.15, 0.95], elevatedShadow: false,
        });
        GaugeComponents.appendText(buf, typeface, "Frontier GT Coupe", 58.0, 504.0, 14.0, [0.95, 0.97, 1.0, 1.0], "left", 0.2);
        const gear = reading.activeGear ?? 0;
        GaugeComponents.appendText(
            buf, typeface,
            gear === 0 ? "Transmission: Neutral" : "Transmission: Engaged",
            58.0, 534.0, 12.0, accent, "left", 0.2);
        GaugeComponents.appendText(
            buf, typeface,
            `Range ${Math.round(reading.estimatedRangeKm ?? 342)} km  |  2.4 bar`,
            58.0, 560.0, 11.5, [0.68, 0.75, 0.86, 0.92], "left", 0.2);

        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.CycleClusterTheme, {
            centerX: 154.0, centerY: 600.0, widthPx: 196.0, heightPx: 34.0,
            labelText: "Switch cluster dial",
            hoveredFocus: config.hoveredCommand === HmiCommand.CycleClusterTheme,
            accentTint: accent, textScalePx: 12.0,
        });

        const rightCx = 780.0;
        const rightW  = 952.0;

        if (config.customizerSection === 3)
        {
            // --- PAINT & MATERIAL STUDIO: DRAG-AND-DROP EXPANDING CIRCLE SURFACE FILL ---
            GaugeComponents.appendStudioMeshViewport(buf, rightCx, 214.0, rightW, 336.0, 24.0, false, 0.14);
            const activePaint = VehiclePaintPresets[(config.vehiclePaintPresetIndex ?? 0) % VehiclePaintPresets.length];
            GaugeComponents.appendText(
                buf, typeface, `3D ControlVehicle Paint  |  ${activePaint.label}`,
                332.0, 74.0, 13.5, [0.94, 0.96, 1.0, 0.95], "left", 0.2);
            GaugeComponents.appendText(
                buf, typeface, config.paintWaveActive ? "Filling surface wave..." : "Drag any swatch onto the 3D car (or tap)",
                1228.0, 74.0, 12.0, accent, "right", 0.2);

            appendRowSettingContainer(buf, typeface, rightCx, 514.0, rightW, 248.0, "", "");
            GaugeComponents.appendText(
                buf, typeface, "Exterior Paint & Clearcoat Swatches",
                334.0, 418.0, 16.0, [0.96, 0.98, 1.0, 1.0], "left", 0.2);
            GaugeComponents.appendText(
                buf, typeface, "Drop a swatch anywhere on the 3D ControlVehicle to radiate a surface fill from the drop point",
                334.0, 442.0, 12.0, [0.68, 0.74, 0.84, 0.90], "left", 0.15);

            for (let p = 0; p < VehiclePaintPresets.length; p++)
            {
                const col = p % 4;
                const row = Math.floor(p / 4);
                const cx = 426.0 + col * 236.0;
                const cy = 502.0 + row * 82.0;
                const preset = VehiclePaintPresets[p];
                const cmd = HmiCommand.SelectPaintPreset0 + p;
                const sel = (config.vehiclePaintPresetIndex ?? 0) === p;
                const hov = config.hoveredCommand === cmd;

                GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, cmd, cx, cy, 214.0, 68.0);
                GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                    centerX: cx, centerY: cy, widthPx: 214.0, heightPx: 68.0, cornerRadiusPx: 20.0,
                    outlineThicknessPx: sel ? 2.0 : (hov ? 1.2 : 0.0),
                    primaryTint: sel ? [0.14, 0.17, 0.24, 0.98] : [0.10, 0.12, 0.16, 0.96],
                    secondaryTint: sel ? accent : [0.08, 0.095, 0.13, 0.96],
                    elevatedShadow: false,
                });
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: cx - 68.0, centerY: cy, widthPx: 42.0, heightPx: 42.0, cornerRadiusPx: 21.0,
                    borderThicknessPx: 1.5,
                    primaryColor: [preset.rgb[0], preset.rgb[1], preset.rgb[2], 1.0],
                    secondaryColor: [0.95, 0.97, 1.0, 0.75],
                });
                GaugeComponents.appendText(buf, typeface, preset.label, cx - 36.0, cy - 8.0, 12.5, [0.96, 0.98, 1.0, 0.98], "left", 0.15);
                GaugeComponents.appendText(
                    buf, typeface, preset.rough > 0.25 ? "Satin Matte" : "Metallic Clear",
                    cx - 36.0, cy + 11.0, 10.5, sel ? accent : [0.64, 0.70, 0.80, 0.88], "left", 0.1);
            }
        }
        else if (config.customizerSection === 0)
        {
            GaugeComponents.appendStudioMeshViewport(buf, rightCx, 198.0, rightW, 304.0, 24.0, false, 0.14);
            const lightingNames = [
                "3D ControlVehicle  |  Headlamps Off",
                "3D ControlVehicle  |  Low Beam LED",
                "3D ControlVehicle  |  Adaptive Matrix Beam",
                "3D ControlVehicle  |  Laser High-Throw",
            ];
            GaugeComponents.appendText(
                buf, typeface, lightingNames[(config.headlampMode ?? 2) % 4],
                332.0, 74.0, 13.0, [0.86, 0.92, 1.0, 0.92], "left", 0.2);
            GaugeComponents.appendText(
                buf, typeface, "Drag 360 deg to inspect",
                1228.0, 74.0, 12.0, accent, "right", 0.2);

            appendRowSettingContainer(buf, typeface, rightCx, 404.0, rightW, 74.0, "Exterior headlamps", "Adaptive matrix & laser projection");
            const beams = [
                { mode: 0, cmd: HmiCommand.SelectHeadlampOff,    text: "Off" },
                { mode: 1, cmd: HmiCommand.SelectHeadlampLow,    text: "Low beam" },
                { mode: 2, cmd: HmiCommand.SelectHeadlampMatrix, text: "Matrix auto" },
                { mode: 3, cmd: HmiCommand.SelectHeadlampLaser,  text: "Laser high" },
            ];
            for (let i = 0; i < beams.length; i++)
            {
                const b = beams[i];
                GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, b.cmd, {
                    centerX: 756.0 + i * 124.0, centerY: 404.0, widthPx: 114.0, heightPx: 40.0,
                    labelText: b.text, filledPrimary: config.headlampMode === b.mode,
                    hoveredFocus: config.hoveredCommand === b.cmd, accentTint: accent, textScalePx: 12.5,
                });
            }

            appendRowSettingContainer(buf, typeface, 534.0, 494.0, 460.0, 76.0, "Amber DRL signature", "Warm motorsport daytime light blades");
            GraphicalInterfaceWidgets.appendToggleSwitch(buf, this.hitRegions, HmiCommand.ToggleDaytimeSignature, {
                centerX: 720.0, centerY: 494.0,
                engagedActive: config.daytimeSignatureAmber,
                hoveredFocus: config.hoveredCommand === HmiCommand.ToggleDaytimeSignature,
                activeTrackTint: accent,
            });

            appendRowSettingContainer(buf, typeface, 1026.0, 494.0, 460.0, 76.0, "Welcome light carpet", "Projected ground chevrons on approach");
            GraphicalInterfaceWidgets.appendToggleSwitch(buf, this.hitRegions, HmiCommand.ToggleWelcomeCarpet, {
                centerX: 1212.0, centerY: 494.0,
                engagedActive: config.welcomeLightCarpetActive,
                hoveredFocus: config.hoveredCommand === HmiCommand.ToggleWelcomeCarpet,
                activeTrackTint: accent,
            });

            appendRowSettingContainer(buf, typeface, rightCx, 592.0, rightW, 86.0, "Cabin ambient lighting", "Syncs cabin fibre-optics & Material You accent");
            for (let sw = 0; sw < 5; sw++)
            {
                const swCmd  = HmiCommand.SelectAmbientSwatch0 + sw;
                const swTint = GraphicalInterfaceWidgets.queryAmbientAccentTint(sw);
                const swCx   = 944.0 + sw * 62.0;
                GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, swCmd, swCx, 592.0, 52.0, 52.0);
                if (config.cabinAmbientColorIndex === sw)
                {
                    GaugeComponents.appendCircularArc(buf, {
                        centerX: swCx, centerY: 592.0, innerRadiusPx: 20.5, outerRadiusPx: 23.5,
                        startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
                        startColor: [0.96, 0.98, 1.0, 1.0], endColor: [0.96, 0.98, 1.0, 1.0],
                    });
                }
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: swCx, centerY: 592.0, widthPx: 34.0, heightPx: 34.0, cornerRadiusPx: 17.0,
                    primaryColor: swTint, secondaryColor: swTint,
                });
            }
        }
        else if (config.customizerSection === 1)
        {
            GaugeComponents.appendStudioMeshViewport(buf, rightCx, 198.0, rightW, 304.0, 24.0, false, 0.14);
            const liveMm  = Math.round(((config.suspensionHeaveMeters ?? 0.0) / 0.21) * 45.0);
            const setMm   = Math.round(config.rideHeightMillimeters ?? 0.0);
            const fmtMm   = v => (v > 0 ? `+${v}` : `${v}`);
            const overlay = config.suspensionBounceDemoActive
                ? `3D ControlVehicle  |  Active Pneumatic Heave  ${fmtMm(liveMm)} mm`
                : `3D ControlVehicle  |  Air Suspension Height  ${fmtMm(setMm)} mm`;
            GaugeComponents.appendText(buf, typeface, overlay, 332.0, 74.0, 13.0, [0.92, 0.94, 0.98, 0.95], "left", 0.2);
            GaugeComponents.appendText(
                buf, typeface, "Drag up/down for height  |  Left/right to orbit",
                1228.0, 74.0, 12.0, accent, "right", 0.2);

            appendRowSettingContainer(buf, typeface, rightCx, 404.0, rightW, 74.0, "Air spring ride height", "Pneumatic springs & live heave");
            const heights = [
                { preset: 0, cmd: HmiCommand.SelectRideHeightLow,    label: "Track -25 mm" },
                { preset: 1, cmd: HmiCommand.SelectRideHeightNormal, label: "Normal  0 mm" },
                { preset: 2, cmd: HmiCommand.SelectRideHeightLift,   label: "Lift +45 mm" },
            ];
            for (let i = 0; i < heights.length; i++)
            {
                const h = heights[i];
                GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, h.cmd, {
                    centerX: 692.0 + i * 140.0, centerY: 404.0, widthPx: 130.0, heightPx: 40.0,
                    labelText: h.label,
                    filledPrimary: !config.suspensionBounceDemoActive && config.rideHeightPreset === h.preset,
                    hoveredFocus: config.hoveredCommand === h.cmd, accentTint: accent, textScalePx: 11.8,
                });
            }
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.ToggleSuspensionBounceDemo, {
                centerX: 1142.0, centerY: 404.0, widthPx: 152.0, heightPx: 40.0,
                labelText: config.suspensionBounceDemoActive ? "Heave active!" : "Bounce demo",
                filledPrimary: config.suspensionBounceDemoActive,
                selectedActive: !config.suspensionBounceDemoActive,
                hoveredFocus: config.hoveredCommand === HmiCommand.ToggleSuspensionBounceDemo,
                accentTint: accent, textScalePx: 12.0,
            });

            appendRowSettingContainer(buf, typeface, 634.0, 494.0, 660.0, 76.0, "Continuous height trim", "Scrub -45 mm to +65 mm lift");
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.RideHeightDecrease, {
                centerX: 636.0, centerY: 494.0, widthPx: 44.0, heightPx: 36.0,
                labelText: "-", hoveredFocus: config.hoveredCommand === HmiCommand.RideHeightDecrease, accentTint: accent, textScalePx: 17.0,
            });
            GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.SliderRideHeightScrub, 778.0, 494.0, 200.0, 40.0);
            GraphicalInterfaceWidgets.appendContinuousSlider(buf, {
                centerX: 778.0, centerY: 494.0, trackWidthPx: 200.0,
                normalizedFraction01: Math.max(0.0, Math.min(1.0, ((config.rideHeightMillimeters ?? 0.0) + 45.0) / 110.0)),
                activeTrackTint: accent,
            });
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.RideHeightIncrease, {
                centerX: 920.0, centerY: 494.0, widthPx: 44.0, heightPx: 36.0,
                labelText: "+", hoveredFocus: config.hoveredCommand === HmiCommand.RideHeightIncrease, accentTint: accent, textScalePx: 17.0,
            });

            appendRowSettingContainer(buf, typeface, 1118.0, 494.0, 276.0, 76.0, "48V Anti-roll", "Active roll control");
            GraphicalInterfaceWidgets.appendToggleSwitch(buf, this.hitRegions, HmiCommand.ToggleAntiRollBar, {
                centerX: 1216.0, centerY: 494.0,
                engagedActive: config.antiRollFirmActive,
                hoveredFocus: config.hoveredCommand === HmiCommand.ToggleAntiRollBar,
                activeTrackTint: accent,
            });

            appendRowSettingContainer(buf, typeface, rightCx, 592.0, rightW, 86.0, "Chassis drive mode", "Throttle, steering & damper profile");
            const drives = [
                { prof: 0, cmd: HmiCommand.SelectDriveComfort, name: "Comfort" },
                { prof: 1, cmd: HmiCommand.SelectDriveSport,   name: "Sport" },
                { prof: 2, cmd: HmiCommand.SelectDriveTrack,   name: "Track" },
                { prof: 3, cmd: HmiCommand.SelectDriveDrift,   name: "Drift" },
            ];
            for (let i = 0; i < drives.length; i++)
            {
                const d = drives[i];
                GraphicalInterfaceWidgets.appendFilterChip(
                    buf, this.hitRegions, typeface, d.cmd,
                    776.0 + i * 120.0, 592.0, 108.0, 38.0, d.name,
                    config.driveProfile === d.prof, config.hoveredCommand === d.cmd, accent);
            }
        }
        else
        {
            GaugeComponents.appendStudioMeshViewport(buf, rightCx, 198.0, rightW, 304.0, 24.0, false, 0.14);
            GaugeComponents.appendText(
                buf, typeface, `3D ControlVehicle X-Ray Cabin  |  ${Math.round(config.seatReclineDegrees ?? 22)} deg Recline`,
                332.0, 74.0, 13.0, [0.86, 0.92, 1.0, 0.92], "left", 0.2);
            GaugeComponents.appendText(
                buf, typeface, "Drag 360 deg to inspect",
                1228.0, 74.0, 12.0, accent, "right", 0.2);

            appendRowSettingContainer(buf, typeface, rightCx, 404.0, rightW, 74.0, "Cabin seating preset", "One-touch posture & cargo layout");
            const presets = [
                { p: 0, cmd: HmiCommand.SelectSeatingSport,  label: "Driver sport" },
                { p: 1, cmd: HmiCommand.SelectSeatingLounge, label: "Lounge recline" },
                { p: 2, cmd: HmiCommand.SelectSeatingCargo,  label: "Cargo flat" },
                { p: 3, cmd: HmiCommand.SelectSeatingCamp,   label: "Camp relax" },
            ];
            for (let i = 0; i < presets.length; i++)
            {
                const pr = presets[i];
                GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, pr.cmd, {
                    centerX: 706.0 + i * 144.0, centerY: 404.0, widthPx: 136.0, heightPx: 40.0,
                    labelText: pr.label, filledPrimary: config.seatingPreset === pr.p,
                    hoveredFocus: config.hoveredCommand === pr.cmd, accentTint: accent, textScalePx: 12.5,
                });
            }

            appendRowSettingContainer(buf, typeface, 534.0, 494.0, 460.0, 76.0, "Backrest recline", "14 to 64 deg tilt");
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SeatReclineDecrease, {
                centerX: 548.0, centerY: 494.0, widthPx: 40.0, heightPx: 34.0,
                labelText: "-", hoveredFocus: config.hoveredCommand === HmiCommand.SeatReclineDecrease, accentTint: accent, textScalePx: 16.0,
            });
            GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.SliderSeatReclineScrub, 640.0, 494.0, 112.0, 34.0);
            GraphicalInterfaceWidgets.appendContinuousSlider(buf, {
                centerX: 640.0, centerY: 494.0, trackWidthPx: 112.0,
                normalizedFraction01: (config.seatReclineDegrees - 14.0) / 50.0, activeTrackTint: accent,
            });
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SeatReclineIncrease, {
                centerX: 732.0, centerY: 494.0, widthPx: 40.0, heightPx: 34.0,
                labelText: "+", hoveredFocus: config.hoveredCommand === HmiCommand.SeatReclineIncrease, accentTint: accent, textScalePx: 16.0,
            });

            appendRowSettingContainer(buf, typeface, 1026.0, 494.0, 460.0, 76.0, "Fore & aft cushion", "Legroom travel");
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SeatSlideForward, {
                centerX: 1040.0, centerY: 494.0, widthPx: 40.0, heightPx: 34.0,
                labelText: "<", hoveredFocus: config.hoveredCommand === HmiCommand.SeatSlideForward, accentTint: accent, textScalePx: 16.0,
            });
            GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.SliderSeatSlideScrub, 1132.0, 494.0, 112.0, 34.0);
            GraphicalInterfaceWidgets.appendContinuousSlider(buf, {
                centerX: 1132.0, centerY: 494.0, trackWidthPx: 112.0,
                normalizedFraction01: config.seatSlideNormalized, activeTrackTint: accent,
            });
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SeatSlideRearward, {
                centerX: 1224.0, centerY: 494.0, widthPx: 40.0, heightPx: 34.0,
                labelText: ">", hoveredFocus: config.hoveredCommand === HmiCommand.SeatSlideRearward, accentTint: accent, textScalePx: 16.0,
            });

            const massageLabels = ["Massage: Off", "Massage: Wave", "Massage: Pulse"];
            appendRowSettingContainer(buf, typeface, rightCx, 592.0, rightW, 86.0, "Lumbar massage & warmth", "10-cell pneumatic cushion");
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.CycleSeatMassageMode, {
                centerX: 856.0, centerY: 592.0, widthPx: 164.0, heightPx: 40.0,
                labelText: massageLabels[config.seatMassageMode % 3],
                selectedActive: config.seatMassageMode > 0,
                hoveredFocus: config.hoveredCommand === HmiCommand.CycleSeatMassageMode,
                accentTint: accent, textScalePx: 12.5,
            });
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.ToggleSeatHeatLeft, {
                centerX: 1024.0, centerY: 592.0, widthPx: 138.0, heightPx: 40.0,
                labelText: `Driver heat ${config.driverSeatHeatLevel}`,
                selectedActive: config.driverSeatHeatLevel > 0,
                hoveredFocus: config.hoveredCommand === HmiCommand.ToggleSeatHeatLeft,
                accentTint: [1.00, 0.52, 0.36, 1.0], textScalePx: 12.5,
            });
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.ToggleSeatHeatRight, {
                centerX: 1174.0, centerY: 592.0, widthPx: 138.0, heightPx: 40.0,
                labelText: `Pass heat ${config.passengerSeatHeatLevel}`,
                selectedActive: config.passengerSeatHeatLevel > 0,
                hoveredFocus: config.hoveredCommand === HmiCommand.ToggleSeatHeatRight,
                accentTint: [1.00, 0.52, 0.36, 1.0], textScalePx: 12.5,
            });
        }
    }

    encodeEditorialFeedPage(buf, typeface, config, accent)
    {
        const storyIdx = config.feedArticleIndex % 4;
        const article  = kEditorialArticles[storyIdx];
        const bit      = 1 << storyIdx;
        const liked    = (config.feedLikedMask & bit) !== 0;
        const saved    = (config.feedSavedMask & bit) !== 0;

        GraphicalInterfaceWidgets.appendApplicationTopBar(
            buf, this.hitRegions, typeface, 28.0, 48.0, 1224.0,
            "Discover", "Personalized engineering & automotive feed",
            config.hoveredCommand === HmiCommand.AndroidNavigateBack, HmiCommand.AndroidNavigateBack, accent);

        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 400.0, centerY: 376.0, widthPx: 744.0, heightPx: 544.0, cornerRadiusPx: 28.0,
            primaryTint: [0.094, 0.112, 0.156, 0.98], secondaryTint: [0.076, 0.092, 0.130, 0.98],
        });

        const coverH  = config.feedReaderExpanded ? 116.0 : 186.0;
        const coverCy = 120.0 + 0.5 * coverH;
        GraphicalInterfaceWidgets.appendEditorialCoverIllustration(buf, 400.0, coverCy, 712.0, coverH, storyIdx, accent);

        const metaY = coverCy + 0.5 * coverH + 26.0;
        GaugeComponents.appendText(buf, typeface, article.categoryTag, 56.0, metaY, 13.0, accent, "left", 0.3);
        GaugeComponents.appendText(buf, typeface, article.readTimeTag, 164.0, metaY, 12.5, [0.62, 0.70, 0.82, 0.90], "left", 0.2);
        GaugeComponents.appendText(buf, typeface, article.headlineText, 56.0, metaY + 34.0, 20.5, [0.97, 0.98, 1.0, 1.0], "left", 0.2);

        GaugeComponents.appendText(buf, typeface, article.summaryLine0, 56.0, metaY + 72.0, 13.5, [0.82, 0.86, 0.94, 0.95], "left", 0.15);
        GaugeComponents.appendText(buf, typeface, article.summaryLine1, 56.0, metaY + 96.0, 13.5, [0.82, 0.86, 0.94, 0.95], "left", 0.15);
        GaugeComponents.appendText(buf, typeface, article.summaryLine2, 56.0, metaY + 120.0, 13.5, [0.74, 0.80, 0.90, 0.92], "left", 0.15);

        if (config.feedReaderExpanded)
        {
            GaugeComponents.appendText(buf, typeface, article.extendedLine0, 56.0, metaY + 154.0, 13.0, [0.76, 0.83, 0.94, 0.94], "left", 0.15);
            GaugeComponents.appendText(buf, typeface, article.extendedLine1, 56.0, metaY + 178.0, 13.0, [0.76, 0.83, 0.94, 0.94], "left", 0.15);
            GaugeComponents.appendText(buf, typeface, article.extendedLine2, 56.0, metaY + 202.0, 13.0, [0.76, 0.83, 0.94, 0.94], "left", 0.15);
        }

        const likeCount = article.baseLikeCount + (liked ? 1 : 0);
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.FeedToggleLike, {
            centerX: 118.0, centerY: 614.0, widthPx: 124.0, heightPx: 38.0,
            labelText: liked ? `Liked  ${likeCount}` : `Like  ${likeCount}`,
            selectedActive: liked, hoveredFocus: config.hoveredCommand === HmiCommand.FeedToggleLike,
            accentTint: [1.00, 0.42, 0.54, 1.0],
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.FeedToggleBookmark, {
            centerX: 252.0, centerY: 614.0, widthPx: 116.0, heightPx: 38.0,
            labelText: saved ? "Saved" : "Bookmark",
            selectedActive: saved, hoveredFocus: config.hoveredCommand === HmiCommand.FeedToggleBookmark,
            accentTint: accent,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.FeedToggleReader, {
            centerX: 404.0, centerY: 614.0, widthPx: 152.0, heightPx: 38.0,
            labelText: config.feedReaderExpanded ? "Compact view" : "Reader mode",
            filledPrimary: config.feedReaderExpanded, hoveredFocus: config.hoveredCommand === HmiCommand.FeedToggleReader,
            accentTint: accent,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.FeedPreviousStory, {
            centerX: 632.0, centerY: 614.0, widthPx: 56.0, heightPx: 38.0,
            labelText: "Prev", hoveredFocus: config.hoveredCommand === HmiCommand.FeedPreviousStory, accentTint: accent,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.FeedNextStory, {
            centerX: 704.0, centerY: 614.0, widthPx: 56.0, heightPx: 38.0,
            labelText: "Next", hoveredFocus: config.hoveredCommand === HmiCommand.FeedNextStory, accentTint: accent,
        });

        // Right Column: Directly-Clickable Story Stream
        GaugeComponents.appendText(buf, typeface, "Top stories for you", 798.0, 120.0, 15.0, [0.88, 0.92, 0.98, 0.96], "left", 0.2);
        for (let idx = 0; idx < 4; idx++)
        {
            const storyCmd = HmiCommand.FeedSelectStory0 + idx;
            const rowCy    = 200.0 + idx * 126.0;
            const selected = (idx === storyIdx);
            const hovered  = (config.hoveredCommand === storyCmd);

            GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, storyCmd, 1022.0, rowCy, 460.0, 112.0);
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: 1022.0, centerY: rowCy, widthPx: 460.0, heightPx: 112.0, cornerRadiusPx: 22.0,
                outlineThicknessPx: selected ? 1.6 : (hovered ? 1.0 : 0.0),
                primaryTint: selected ? [0.13, 0.18, 0.28, 0.98] : (hovered ? [0.12, 0.15, 0.22, 0.98] : [0.095, 0.114, 0.158, 0.96]),
                secondaryTint: selected ? accent : [0.095, 0.114, 0.158, 0.96],
                elevatedShadow: selected,
            });
            GraphicalInterfaceWidgets.appendEditorialCoverIllustration(buf, 850.0, rowCy, 86.0, 80.0, idx, accent);
            GaugeComponents.appendText(buf, typeface, kEditorialArticles[idx].categoryTag, 908.0, rowCy - 24.0, 11.5, accent, "left", 0.2);
            GaugeComponents.appendText(buf, typeface, kEditorialArticles[idx].shortListTitle, 908.0, rowCy + 2.0, 13.5, [0.95, 0.97, 1.0, 1.0], "left", 0.1);
            GaugeComponents.appendText(buf, typeface, kEditorialArticles[idx].readTimeTag, 908.0, rowCy + 26.0, 11.5, [0.60, 0.68, 0.80, 0.90], "left", 0.1);
        }
    }

    encodeApplicationMarketPage(buf, typeface, config, accent)
    {
        GraphicalInterfaceWidgets.appendApplicationTopBar(
            buf, this.hitRegions, typeface, 28.0, 48.0, 420.0, "Play Store", "",
            config.hoveredCommand === HmiCommand.AndroidNavigateBack, HmiCommand.AndroidNavigateBack, accent);

        GraphicalInterfaceWidgets.appendSearchFieldCapsule(
            buf, null, typeface, HmiCommand.None, 494.0, 72.0, 368.0, 40.0, "Search Android apps & games", false);

        GraphicalInterfaceWidgets.appendFilterChip(
            buf, this.hitRegions, typeface, HmiCommand.MarketFilterAll,
            796.0, 72.0, 144.0, 38.0, "Top charts",
            config.marketCategoryIndex === 0, config.hoveredCommand === HmiCommand.MarketFilterAll, accent);
        GraphicalInterfaceWidgets.appendFilterChip(
            buf, this.hitRegions, typeface, HmiCommand.MarketFilterDriving,
            960.0, 72.0, 160.0, 38.0, "Driving & HUD",
            config.marketCategoryIndex === 1, config.hoveredCommand === HmiCommand.MarketFilterDriving, accent);
        GraphicalInterfaceWidgets.appendFilterChip(
            buf, this.hitRegions, typeface, HmiCommand.MarketFilterMedia,
            1140.0, 72.0, 168.0, 38.0, "Media & audio",
            config.marketCategoryIndex === 2, config.hoveredCommand === HmiCommand.MarketFilterMedia, accent);

        // Featured Editors' Choice Banner
        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 640.0, centerY: 170.0, widthPx: 1224.0, heightPx: 124.0, cornerRadiusPx: 26.0,
            primaryTint: [0.08, 0.24, 0.38, 0.98], secondaryTint: [0.06, 0.14, 0.26, 0.98],
        });
        GraphicalInterfaceWidgets.appendSquircleApplicationIcon(buf, null, typeface, HmiCommand.None, {
            centerX: 94.0, centerY: 170.0, dimensionPx: 76.0, motif: ApplicationIconMotif.HeadphoneAudio,
        });
        GaugeComponents.appendText(buf, typeface, "Editors' Choice  |  Spatial Cabin Audio", 152.0, 136.0, 12.5, [0.44, 0.88, 0.98, 0.96], "left", 0.3);
        GaugeComponents.appendText(buf, typeface, "Tidal Lossless HiFi  —  24-bit Studio Masters", 152.0, 168.0, 20.0, [0.97, 0.99, 1.0, 1.0], "left", 0.2);
        GaugeComponents.appendText(buf, typeface, "Stream uncompressed FLAC & Dolby Atmos directly to the 24-channel soundstage.", 152.0, 198.0, 13.0, [0.76, 0.85, 0.95, 0.92], "left", 0.15);

        const tidalInstalled   = (config.marketInstalledMask & (1 << 1)) !== 0;
        const tidalDownloading = (config.marketDownloadingSlot === 1);
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.MarketTriggerSlot1, {
            centerX: 1154.0, centerY: 170.0, widthPx: 132.0, heightPx: 44.0,
            labelText: tidalInstalled ? "Open" : (tidalDownloading ? "Installing..." : "Install"),
            filledPrimary: !tidalDownloading,
            hoveredFocus: config.hoveredCommand === HmiCommand.MarketTriggerSlot1,
            accentTint: tidalInstalled ? accent : [0.22, 0.84, 0.62, 1.0],
        });

        // 6-Package Grid
        const visibleSlots = [];
        for (let s = 0; s < 6; s++)
        {
            if (config.marketCategoryIndex === 0 || kMarketPackages[s].categoryGroup === config.marketCategoryIndex)
                visibleSlots.push(s);
        }

        for (let idx = 0; idx < visibleSlots.length; idx++)
        {
            const slot    = visibleSlots[idx];
            const pkg     = kMarketPackages[slot];
            const col     = idx % 2;
            const row     = Math.floor(idx / 2);
            const cardCx  = 326.0 + col * 628.0;
            const cardCy  = 306.0 + row * 128.0;
            const slotCmd = HmiCommand.MarketTriggerSlot0 + slot;

            const installed   = (config.marketInstalledMask & (1 << slot)) !== 0;
            const downloading = (config.marketDownloadingSlot === slot);

            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: cardCx, centerY: cardCy, widthPx: 596.0, heightPx: 110.0, cornerRadiusPx: 24.0,
                primaryTint: [0.096, 0.116, 0.162, 0.97], secondaryTint: [0.080, 0.098, 0.138, 0.97],
            });
            GraphicalInterfaceWidgets.appendSquircleApplicationIcon(buf, this.hitRegions, typeface, slotCmd, {
                centerX: cardCx - 240.0, centerY: cardCy, dimensionPx: 68.0, motif: pkg.iconMotif,
            });
            GaugeComponents.appendText(buf, typeface, pkg.titleText, cardCx - 186.0, cardCy - 20.0, 16.0, [0.96, 0.98, 1.0, 1.0], "left", 0.2);
            GaugeComponents.appendText(buf, typeface, pkg.developerText, cardCx - 186.0, cardCy + 4.0, 12.5, [0.64, 0.72, 0.84, 0.92], "left", 0.15);

            if (downloading)
            {
                GraphicalInterfaceWidgets.appendContinuousSlider(buf, {
                    centerX: cardCx - 92.0, centerY: cardCy + 30.0, trackWidthPx: 184.0,
                    normalizedFraction01: config.marketDownloadProgress01,
                    activeTrackTint: [0.24, 0.86, 0.64, 1.0],
                });
            }
            else
            {
                GaugeComponents.appendText(buf, typeface, pkg.ratingSizeText, cardCx - 186.0, cardCy + 28.0, 12.0, [0.74, 0.80, 0.90, 0.92], "left", 0.15);
                GraphicalInterfaceWidgets.appendRatingStarGraphic(buf, cardCx - 157.0, cardCy + 28.0, 5.6, [1.00, 0.78, 0.22, 1.0]);
            }

            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, slotCmd, {
                centerX: cardCx + 224.0, centerY: cardCy, widthPx: 114.0, heightPx: 40.0,
                labelText: installed ? "Open" : (downloading ? `${Math.round(config.marketDownloadProgress01 * 100)}%` : "Install"),
                filledPrimary: !installed && !downloading,
                selectedActive: installed,
                hoveredFocus: config.hoveredCommand === slotCmd,
                accentTint: installed ? accent : [0.20, 0.82, 0.58, 1.0],
                textScalePx: 13.0,
            });
        }
    }

    encodeArcadeRacerPage(buf, typeface, config, accent)
    {
        // Full-screen 3D ControlVehicle Motorsport Viewport (rendered live by VehicleStudioShowcase!)
        GaugeComponents.appendStudioMeshViewport(buf, 640.0, 348.0, 1232.0, 608.0, 22.0, false, 0.08);

        if (!config.arcadeRoundOver)
        {
            for (let lane = 0; lane < 3; lane++)
            {
                const laneCx = 360.0 + lane * 280.0;
                GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.ArcadeSelectLane0 + lane, laneCx, 396.0, 250.0, 320.0);
            }
        }

        // Top Floating Matte-Obsidian Game Center Header Bar
        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 640.0, centerY: 80.0, widthPx: 1196.0, heightPx: 54.0, cornerRadiusPx: 27.0,
            primaryTint: [0.08, 0.085, 0.10, 0.90], secondaryTint: [0.05, 0.055, 0.07, 0.94], elevatedShadow: false,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.AndroidNavigateBack, {
            centerX: 92.0, centerY: 80.0, widthPx: 82.0, heightPx: 36.0,
            labelText: "Exit", hoveredFocus: config.hoveredCommand === HmiCommand.AndroidNavigateBack,
            accentTint: accent, textScalePx: 12.5,
        });

        const gameTabs = [
            { mode: 0, cmd: HmiCommand.ArcadeSelectGameOutrun, title: "Wangan Outrun" },
            { mode: 1, cmd: HmiCommand.ArcadeSelectGameDrift,  title: "Touge Drift" },
            { mode: 2, cmd: HmiCommand.ArcadeSelectGameSlalom, title: "Slalom Park" },
        ];
        for (let i = 0; i < gameTabs.length; i++)
        {
            const gt = gameTabs[i];
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, gt.cmd, {
                centerX: 244.0 + i * 158.0, centerY: 80.0, widthPx: 148.0, heightPx: 36.0,
                labelText: gt.title,
                filledPrimary: config.arcadeSelectedGame === gt.mode,
                hoveredFocus: config.hoveredCommand === gt.cmd,
                accentTint: accent, textScalePx: 11.8,
            });
        }

        const combo = Math.max(1, config.arcadeComboMultiplier ?? 1);
        const scoreLine = `Score ${config.arcadeScorePoints}   |   ${combo}x Chain   |   Best ${config.arcadeHighScorePoints}`;
        GaugeComponents.appendText(buf, typeface, scoreLine, 858.0, 80.0, 13.5, [0.98, 0.86, 0.42, 1.0], "center", 0.2);

        for (let sh = 0; sh < 3; sh++)
        {
            const intact = sh < config.arcadeShieldCount;
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: 1142.0 + sh * 30.0, centerY: 80.0, widthPx: 22.0, heightPx: 11.0, cornerRadiusPx: 5.5,
                primaryColor: intact ? accent : [0.22, 0.24, 0.28, 0.7],
                secondaryColor: intact ? accent : [0.22, 0.24, 0.28, 0.7],
            });
        }

        // Mode-Specific Precision Telemetry Overlay + Callouts
        if (config.arcadeSelectedGame === 0)
        {
            const arcadeSpeed = config.arcadeBoostRemainingSec > 0.0 ? 298.0 : 214.0;
            GraphicalInterfaceWidgets.appendFeatherCrescentSpeedo(
                buf, typeface, 128.0, 206.0, 72.0, arcadeSpeed, 320.0,
                Math.max(0.0, Math.min(1.0, 0.35 + (config.arcadeBoostRemainingSec ?? 0.0) * 0.26)), accent);
            if ((config.arcadeNearMissFlashSec ?? 0.0) > 0.0)
                GaugeComponents.appendText(buf, typeface, "NEAR MISS SLIPSTREAM  +250!", 640.0, 140.0, 18.0, accent, "center", 0.3);
        }
        else if (config.arcadeSelectedGame === 1)
        {
            const slipDeg = Math.round(config.arcadeDriftSlipDeg ?? 28.0);
            const zoneIdx = ((config.arcadeDriftTargetZone ?? 0) % 4) + 1;
            GaugeComponents.appendText(
                buf, typeface, `Slip Angle ${slipDeg} deg   |   Apex Zone ${zoneIdx} / 4`,
                640.0, 134.0, 15.5, [0.96, 0.97, 1.0, 0.95], "center", 0.2);
            if ((config.arcadeNearMissFlashSec ?? 0.0) > 0.0)
                GaugeComponents.appendText(buf, typeface, "APEX CLIPPING ZONE  +350!", 640.0, 162.0, 18.0, accent, "center", 0.3);
        }
        else
        {
            GraphicalInterfaceWidgets.appendUltrasonicParkRadar(
                buf, 122.0, 224.0, 76.0,
                config.arcadeSlalomFrontProx01 ?? 0.25, config.arcadeSlalomRearProx01 ?? 0.18, true, accent);
            const stageNames = [
                "Stage 1: Laser Chicane  ->  Target Bay",
                "Stage 2: Twin-Pylon Alley  ->  Target Bay",
                "Stage 3: Hairpin Dock  ->  Target Bay",
            ];
            GaugeComponents.appendText(
                buf, typeface, stageNames[(config.arcadeSlalomStageIndex ?? 0) % 3],
                640.0, 134.0, 15.0, [0.95, 0.97, 1.0, 0.95], "center", 0.2);
            if ((config.arcadeNearMissFlashSec ?? 0.0) > 0.0)
                GaugeComponents.appendText(buf, typeface, "PERFECT BAY PARK  +1000!", 640.0, 162.0, 18.5, [0.34, 0.94, 0.68, 1.0], "center", 0.3);
        }

        // Bottom Tactile Game Controls
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.ArcadeSteerLeft, {
            centerX: 144.0, centerY: 612.0, widthPx: 156.0, heightPx: 44.0,
            labelText: config.arcadeSelectedGame === 1 ? "< Tighten line" : "< Steer left",
            hoveredFocus: config.hoveredCommand === HmiCommand.ArcadeSteerLeft,
            accentTint: accent, textScalePx: 13.5,
        });
        if (config.arcadeSelectedGame === 2)
        {
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.ArcadeToggleGearReverse, {
                centerX: 842.0, centerY: 612.0, widthPx: 148.0, heightPx: 44.0,
                labelText: config.arcadeSlalomReverseGear ? "Gear: Reverse" : "Gear: Drive",
                selectedActive: config.arcadeSlalomReverseGear,
                hoveredFocus: config.hoveredCommand === HmiCommand.ArcadeToggleGearReverse,
                accentTint: accent, textScalePx: 13.0,
            });
        }
        const actionLabel = config.arcadeSelectedGame === 1
            ? (config.arcadeBoostRemainingSec > 0.0 ? "Angle Kick!" : "Drift Kick")
            : (config.arcadeSelectedGame === 2
                ? "Pulse Throttle"
                : (config.arcadeBoostRemainingSec > 0.0 ? "Nitro active!" : "Twin Nitro"));
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.ArcadeTriggerBoost, {
            centerX: 1002.0, centerY: 612.0, widthPx: 148.0, heightPx: 44.0,
            labelText: actionLabel, filledPrimary: true,
            hoveredFocus: config.hoveredCommand === HmiCommand.ArcadeTriggerBoost,
            accentTint: accent, textScalePx: 13.5,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.ArcadeSteerRight, {
            centerX: 1164.0, centerY: 612.0, widthPx: 152.0, heightPx: 44.0,
            labelText: config.arcadeSelectedGame === 1 ? "Swing wide >" : "Steer right >",
            hoveredFocus: config.hoveredCommand === HmiCommand.ArcadeSteerRight,
            accentTint: accent, textScalePx: 13.5,
        });

        if (config.arcadeRoundOver)
        {
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: 640.0, centerY: 356.0, widthPx: 440.0, heightPx: 228.0, cornerRadiusPx: 28.0,
                primaryTint: [0.10, 0.105, 0.125, 0.98], secondaryTint: [0.06, 0.065, 0.080, 0.99],
            });
            GaugeComponents.appendText(buf, typeface, "Session complete", 640.0, 294.0, 22.0, [0.98, 0.99, 1.0, 1.0], "center", 0.2);
            GaugeComponents.appendText(buf, typeface, scoreLine, 640.0, 336.0, 14.0, [0.84, 0.86, 0.92, 0.95], "center", 0.2);
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.ArcadePlayAgain, {
                centerX: 640.0, centerY: 408.0, widthPx: 196.0, heightPx: 46.0,
                labelText: "Play again", filledPrimary: true,
                hoveredFocus: config.hoveredCommand === HmiCommand.ArcadePlayAgain,
                accentTint: accent, textScalePx: 15.0,
            });
        }
    }

    encodeRecentAppsOverviewPage(buf, typeface, config, accent)
    {
        GaugeComponents.appendText(buf, typeface, "Recent applications", 640.0, 82.0, 19.0, [0.95, 0.97, 1.0, 1.0], "center", 0.2);

        const recents = [
            { cmd: HmiCommand.LaunchCarCustomizerApp,  motif: ApplicationIconMotif.VehicleSliders,  title: "Car settings", subtitle: "Lights, air suspension & cabin seats" },
            { cmd: HmiCommand.LaunchEditorialFeedApp,  motif: ApplicationIconMotif.EditorialLayers, title: "Discover",     subtitle: "Engineering & automotive magazine" },
            { cmd: HmiCommand.LaunchApplicationMarket, motif: ApplicationIconMotif.PrismMarket,     title: "Play Store",   subtitle: "Android automotive apps & media" },
            { cmd: HmiCommand.LaunchArcadeGameApp,     motif: ApplicationIconMotif.ArcadeGamepad,   title: "Apex GT Rush", subtitle: "3-lane highway arcade racer" },
        ];
        for (let i = 0; i < 4; i++)
        {
            const col   = i % 2;
            const row   = Math.floor(i / 2);
            const cx    = 360.0 + col * 560.0;
            const cy    = 236.0 + row * 224.0;
            const r     = recents[i];
            const hover = config.hoveredCommand === r.cmd;

            GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, r.cmd, cx, cy, 520.0, 196.0);
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: cx, centerY: cy, widthPx: 520.0, heightPx: 196.0, cornerRadiusPx: 26.0,
                outlineThicknessPx: hover ? 1.6 : 0.0,
                primaryTint: hover ? [0.13, 0.16, 0.23, 0.98] : [0.098, 0.118, 0.165, 0.96],
                secondaryTint: hover ? accent : [0.080, 0.096, 0.136, 0.98],
            });
            GraphicalInterfaceWidgets.appendSquircleApplicationIcon(buf, null, typeface, HmiCommand.None, {
                centerX: cx - 206.0, centerY: cy - 38.0, dimensionPx: 58.0, motif: r.motif,
            });
            GaugeComponents.appendText(buf, typeface, r.title, cx - 160.0, cy - 48.0, 18.0, [0.97, 0.98, 1.0, 1.0], "left", 0.2);
            GaugeComponents.appendText(buf, typeface, r.subtitle, cx - 160.0, cy - 22.0, 13.0, [0.66, 0.74, 0.86, 0.92], "left", 0.15);

            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cx, centerY: cy + 44.0, widthPx: 472.0, heightPx: 72.0, cornerRadiusPx: 16.0, gradientMode: 1.0,
                primaryColor: [0.13 + 0.03 * i, 0.18, 0.28, 0.90], secondaryColor: [0.07, 0.10, 0.16, 0.92],
            });
            GaugeComponents.appendText(buf, typeface, "Tap to resume", cx + 212.0, cy + 44.0, 12.5, accent, "right", 0.2);
        }

        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.OpenAppLauncherGrid, {
            centerX: 640.0, centerY: 608.0, widthPx: 168.0, heightPx: 42.0,
            labelText: "Return Home", hoveredFocus: config.hoveredCommand === HmiCommand.OpenAppLauncherGrid, accentTint: accent,
        });
    }

    encodeRouteNavigationPage(buf, typeface, reading, config, accent)
    {
        GraphicalInterfaceWidgets.appendApplicationTopBar(
            buf, this.hitRegions, typeface, 28.0, 48.0, 1224.0,
            "Navigation", "Minimalist obsidian route corridor & turn guidance",
            config.hoveredCommand === HmiCommand.AndroidNavigateBack, HmiCommand.AndroidNavigateBack, accent);

        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 420.0, centerY: 376.0, widthPx: 784.0, heightPx: 544.0, cornerRadiusPx: 28.0,
            primaryTint: [0.078, 0.082, 0.094, 0.98], secondaryTint: [0.052, 0.055, 0.064, 1.0],
        });

        buf.pushClipRegion(28.0, 104.0, 812.0, 648.0);
        const zoom = Math.max(0.6, Math.min(2.2, config.navigationZoom ?? 1.0));
        for (let g = -4; g <= 4; g++)
        {
            const off = g * 86.0 * zoom;
            GaugeComponents.appendOrientedBar(buf, 420.0 + off, 104.0, 420.0 + off - 48.0, 648.0, 1.2, [0.16, 0.17, 0.20, 0.62], 0.0);
            GaugeComponents.appendOrientedBar(buf, 28.0, 376.0 + off * 0.62, 812.0, 376.0 + off * 0.62 + 28.0, 1.2, [0.16, 0.17, 0.20, 0.62], 0.0);
        }
        GaugeComponents.appendQuadraticBezier(
            buf, 340.0, 608.0, 392.0, 340.0, 690.0, 178.0,
            12.0, [accent[0], accent[1], accent[2], 0.20], [accent[0], accent[1], accent[2], 0.04]);
        GaugeComponents.appendQuadraticBezier(
            buf, 340.0, 608.0, 392.0, 340.0, 690.0, 178.0,
            4.2, accent, [accent[0], accent[1], accent[2], 0.35]);
        GaugeComponents.appendChevronSignal(buf, 362.0, 512.0, 12.0, 3.2, 8.5, -0.44 * kPi, 3.0, [0.98, 0.99, 1.0, 1.0]);
        buf.popClipRegion();

        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.NavigationZoomIn, {
            centerX: 692.0, centerY: 604.0, widthPx: 52.0, heightPx: 38.0,
            labelText: "+", hoveredFocus: config.hoveredCommand === HmiCommand.NavigationZoomIn, accentTint: accent, textScalePx: 18.0,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.NavigationZoomOut, {
            centerX: 756.0, centerY: 604.0, widthPx: 52.0, heightPx: 38.0,
            labelText: "-", hoveredFocus: config.hoveredCommand === HmiCommand.NavigationZoomOut, accentTint: accent, textScalePx: 18.0,
        });

        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 1042.0, centerY: 376.0, widthPx: 420.0, heightPx: 544.0, cornerRadiusPx: 28.0,
            primaryTint: [0.078, 0.080, 0.092, 0.98], secondaryTint: [0.050, 0.052, 0.060, 1.0],
        });
        GraphicalInterfaceWidgets.appendMinimalistTurnCorridor(
            buf, typeface, 1042.0, 376.0, 368.0, 470.0,
            "Alpine Pass E35", "1 min", "0h : 14min",
            reading.elapsedSeconds ?? 0.0, accent);
    }

    encodeVehicleDynamicsPage(buf, typeface, reading, config, accent)
    {
        // Fusion of 91eb7711 (Topographic Dark Contour X-Ray 3D Stage + Amber Mountain Wireframe + Top-Right 4-Tyre TPMS + Bottom Dual Rotary & Gold Dock)
        // and f4a32b90 (Concentric 25/50/75/100cm Steer-Arc Radar + Dual Roll/Pitch Clinometers + Horizontal KM/H & RPM Segmented Bars)
        const tSec = reading.elapsedSeconds ?? 0.0;
        const speedKph = Math.max(0.0, reading.speedKph ?? 0.0);
        const rpm = Math.max(0.0, reading.engineRpm ?? 0.0);
        const powerKw = Math.max(0.0, reading.enginePowerKw ?? 0.0);
        const torqueNm = Math.max(0.0, reading.engineTorqueNm ?? 0.0);
        const boostKpa = 101.3 + Math.max(0.0, reading.turboBoostBar ?? 0.0) * 100.0;
        const steerNorm = reading.steeringNormalized ?? 0.0;
        const steerDeg = Math.round(steerNorm * 32.0 + (config.studioFrontSteerDegrees ?? 0.0) * 0.5);
        const headingDeg = Math.round(((reading.headingDegrees ?? 117.0) % 360 + 360) % 360);
        const rollDeg = reading.chassisRollDegrees ?? 0.0;
        const pitchDeg = reading.chassisPitchDegrees ?? 0.0;
        const amberGlow = [0.96, 0.58, 0.16, 1.0];
        const crimsonGlow = [0.94, 0.18, 0.24, 1.0];
        const warmGold = [0.88, 0.68, 0.36, 1.0];

        // 0. Subtle Topographic Terrain Contour Lines on Full-Bleed Dark Matte Obsidian Canvas
        for (let c = 0; c < 6; c++)
        {
            const yBase = 110.0 + c * 92.0;
            GaugeComponents.appendQuadraticBezier(
                buf, 16.0, yBase + 40.0, 340.0, yBase - 46.0 - c * 4.0, 620.0, yBase + 22.0,
                1.1, [0.22, 0.24, 0.28, 0.24], [0.14, 0.16, 0.20, 0.08]);
            GaugeComponents.appendQuadraticBezier(
                buf, 660.0, yBase + 18.0, 960.0, yBase - 38.0 + c * 5.0, 1264.0, yBase + 34.0,
                1.1, [0.22, 0.24, 0.28, 0.24], [0.14, 0.16, 0.20, 0.08]);
        }

        // Top Minimal Return Pill
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.AndroidNavigateBack, {
            centerX: 74.0, centerY: 58.0, widthPx: 88.0, heightPx: 30.0,
            labelText: "<  Home", hoveredFocus: config.hoveredCommand === HmiCommand.AndroidNavigateBack,
            accentTint: warmGold, textScalePx: 11.5,
        });

        // 1. CENTER: Concentric Distance Rings (25cm / 50cm / 75cm / 100cm) + Graduated Steer Arc (f4a32b90...)
        const radarCx = 640.0, radarCy = 304.0;
        const ringRadii = [116.0, 148.0, 180.0, 212.0];
        const ringLabels = ["25cm", "50cm", "75cm", "100cm"];
        for (let r = 0; r < ringRadii.length; r++)
        {
            const rr = ringRadii[r];
            GaugeComponents.appendCircularArc(buf, {
                centerX: radarCx, centerY: radarCy,
                innerRadiusPx: rr - 0.8, outerRadiusPx: rr + 0.8,
                startAngleRad: 0.0, sweepAngleRad: Math.PI * 2.0,
                startColor: [0.28, 0.30, 0.35, 0.42 - r * 0.06],
                endColor: [0.28, 0.30, 0.35, 0.42 - r * 0.06],
            });
            GaugeComponents.appendText(buf, typeface, ringLabels[r], radarCx, radarCy - rr + 9.0, 8.2, [0.58, 0.62, 0.70, 0.72], "center");
        }

        // Crimson/Amber Hatched Proximity Wedge Sector on front-left quadrant when steering or active
        const wedgeSweep = 0.56 + 0.12 * Math.sin(tSec * 2.2);
        GaugeComponents.appendCircularArc(buf, {
            centerX: radarCx, centerY: radarCy,
            innerRadiusPx: 118.0, outerRadiusPx: 180.0,
            startAngleRad: -2.45, sweepAngleRad: wedgeSweep,
            startColor: [0.85, 0.16, 0.22, 0.24], endColor: [0.85, 0.16, 0.22, 0.06],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: radarCx, centerY: radarCy,
            innerRadiusPx: 178.0, outerRadiusPx: 181.0,
            startAngleRad: -2.45, sweepAngleRad: wedgeSweep,
            startColor: crimsonGlow, endColor: [0.85, 0.16, 0.22, 0.45],
        });

        // Top Graduated Steer Scale (-40° .. +40°)
        const steerArcR = 232.0;
        GaugeComponents.appendCircularArc(buf, {
            centerX: radarCx, centerY: radarCy,
            innerRadiusPx: steerArcR - 1.0, outerRadiusPx: steerArcR + 1.0,
            startAngleRad: -Math.PI * 0.72, sweepAngleRad: Math.PI * 0.44,
            startColor: [0.36, 0.38, 0.44, 0.65], endColor: [0.36, 0.38, 0.44, 0.65],
        });
        for (let t = -16; t <= 16; t++)
        {
            const ang = -Math.PI * 0.5 + (t / 16.0) * 0.68;
            const maj = (t % 4 === 0);
            const r0 = steerArcR - (maj ? 9.0 : 5.0);
            const r1 = steerArcR + 2.0;
            GaugeComponents.appendOrientedBar(
                buf,
                radarCx + Math.cos(ang) * r0, radarCy + Math.sin(ang) * r0,
                radarCx + Math.cos(ang) * r1, radarCy + Math.sin(ang) * r1,
                maj ? 1.4 : 0.8, (t === 0) ? [0.96, 0.97, 1.0, 0.9] : [0.58, 0.62, 0.68, 0.65], 0.0);
        }
        const steerAng = (Math.max(-36, Math.min(36, steerDeg)) / 36.0) * 0.62;
        if (Math.abs(steerAng) > 0.02)
        {
            GaugeComponents.appendCircularArc(buf, {
                centerX: radarCx, centerY: radarCy,
                innerRadiusPx: steerArcR - 10.0, outerRadiusPx: steerArcR,
                startAngleRad: steerAng >= 0 ? -Math.PI * 0.5 : (-Math.PI * 0.5 + steerAng),
                sweepAngleRad: Math.abs(steerAng),
                startColor: crimsonGlow, endColor: amberGlow,
            });
        }
        const needleAng = -Math.PI * 0.5 + steerAng;
        GaugeComponents.appendOrientedBar(
            buf,
            radarCx + Math.cos(needleAng) * 165.0, radarCy + Math.sin(needleAng) * 165.0,
            radarCx + Math.cos(needleAng) * (steerArcR + 4.0), radarCy + Math.sin(needleAng) * (steerArcR + 4.0),
            2.0, crimsonGlow, 0.8);
        GaugeComponents.appendText(buf, typeface, `Steer  ${steerDeg >= 0 ? "+" : ""}${steerDeg} deg`, radarCx, 54.0, 14.0, [0.96, 0.97, 0.99, 0.96], "center", 0.2);

        // Seamless Alpha-Composited 3D X-Ray / Isometric ControlVehicle Showcase in the Center!
        GaugeComponents.appendStudioMeshViewport(buf, radarCx, 308.0, 740.0, 388.0, 0.0, true, 0.0);

        // Bottom Heading Compass Tape (f4a32b90...)
        const compY = 484.0;
        for (let k = -10; k <= 10; k++)
        {
            const tx = radarCx + k * 14.0;
            const maj = (k % 5 === 0);
            GaugeComponents.appendOrientedBar(buf, tx, compY - (maj ? 8.0 : 4.0), tx, compY + 4.0, maj ? 1.2 : 0.8, [0.56, 0.60, 0.68, 0.7], 0.0);
        }
        GaugeComponents.appendOrientedBar(buf, radarCx, compY - 12.0, radarCx, compY + 6.0, 2.4, crimsonGlow, 0.8);
        const dirs = ["N", "NE", "E", "SE", "S", "SW", "W", "NW"];
        const dirLabel = dirs[Math.round(headingDeg / 45.0) % 8];
        GaugeComponents.appendText(buf, typeface, `${String(headingDeg).padStart(3, "0")} deg ${dirLabel}`, radarCx, 460.0, 13.5, [0.96, 0.97, 0.99, 0.96], "center", 0.2);

        // 2. TOP-LEFT: 3D Amber Wireframe Mountain / Torque-Power Contour + Stacked Telemetry (91eb7711...)
        const ridgeX = 56.0, ridgeY = 166.0, ridgeW = 224.0;
        for (let layer = 0; layer < 5; layer++)
        {
            const ly = ridgeY - layer * 7.5;
            const pk = 48.0 - layer * 8.0;
            const a = 0.82 - layer * 0.13;
            GaugeComponents.appendQuadraticBezier(
                buf, ridgeX, ly + 8.0, ridgeX + ridgeW * 0.38, ly - pk, ridgeX + ridgeW * 0.72, ly + 4.0,
                1.4, [0.94, 0.62, 0.22, a], [0.76, 0.48, 0.16, a * 0.6]);
            GaugeComponents.appendQuadraticBezier(
                buf, ridgeX + ridgeW * 0.42, ly + 6.0, ridgeX + ridgeW * 0.70, ly - pk * 0.72, ridgeX + ridgeW, ly + 8.0,
                1.2, [0.88, 0.56, 0.20, a * 0.85], [0.52, 0.34, 0.14, 0.25]);
        }
        GaugeComponents.appendOrientedBar(buf, ridgeX, ridgeY + 14.0, ridgeX + ridgeW, ridgeY + 14.0, 1.0, [0.42, 0.36, 0.28, 0.55], 0.0);

        // Stacked Metrics (Boost kPa / Power kW / Torque Nm)
        const leftMetrics = [
            { val: `${boostKpa.toFixed(1)} kPa`, sub: "Inlet / Barometric" },
            { val: `${Math.round(powerKw)} kW`,  sub: `${Math.round(powerKw * 1.341)} hp  |  800V Output` },
            { val: `${Math.round(torqueNm)} Nm`, sub: "AWD Torque Vectoring" },
        ];
        for (let i = 0; i < leftMetrics.length; i++)
        {
            const my = 216.0 + i * 54.0;
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: 68.0, centerY: my - 4.0, widthPx: 14.0, heightPx: 14.0, cornerRadiusPx: 4.0,
                borderThicknessPx: 1.2, primaryColor: [0.16, 0.14, 0.12, 0.9], secondaryColor: warmGold,
            });
            GaugeComponents.appendText(buf, typeface, leftMetrics[i].val, 90.0, my - 5.0, 17.5, [0.95, 0.96, 0.99, 0.98], "left", 0.2);
            GaugeComponents.appendText(buf, typeface, leftMetrics[i].sub, 90.0, my + 14.0, 10.2, [0.58, 0.62, 0.70, 0.85], "left", 0.15);
        }

        // 3. TOP-RIGHT: Minimalist Top-Down Car Silhouette with 4 Glowing Amber Tyres + kPa / °C Callouts (91eb7711...)
        const tyCx = 1126.0, tyCy = 166.0;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: tyCx, centerY: tyCy, widthPx: 54.0, heightPx: 124.0, cornerRadiusPx: 22.0,
            borderThicknessPx: 1.2, primaryColor: [0.10, 0.11, 0.14, 0.92], secondaryColor: [0.34, 0.36, 0.42, 0.72],
        });
        const cornerCoords = [
            { x: tyCx - 28.0, y: tyCy - 34.0, tx: tyCx - 42.0, align: "right" },
            { x: tyCx + 28.0, y: tyCy - 34.0, tx: tyCx + 42.0, align: "left"  },
            { x: tyCx - 28.0, y: tyCy + 34.0, tx: tyCx - 42.0, align: "right" },
            { x: tyCx + 28.0, y: tyCy + 34.0, tx: tyCx + 42.0, align: "left"  },
        ];
        const corners = reading.corners || [{}, {}, {}, {}];
        for (let c = 0; c < 4; c++)
        {
            const cc = cornerCoords[c];
            const kpa = Math.round((corners[c]?.pressureBar ?? 2.54) * 100.0);
            const degC = Math.round(corners[c]?.treadTempCelsius ?? 28.0);
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cc.x, centerY: cc.y, widthPx: 11.0, heightPx: 26.0, cornerRadiusPx: 4.0,
                primaryColor: amberGlow, secondaryColor: [0.80, 0.36, 0.08, 1.0], glowRadiusPx: 6.0,
            });
            GaugeComponents.appendText(buf, typeface, `${kpa} kPa`, cc.tx, cc.y - 7.0, 11.8, [0.94, 0.95, 0.98, 0.95], cc.align);
            GaugeComponents.appendText(buf, typeface, `${degC} C`, cc.tx, cc.y + 9.0, 10.5, [0.72, 0.76, 0.82, 0.86], cc.align);
        }

        // 4. MIDDLE-RIGHT: Dual Circular Roll & Pitch Clinometer Dials + Drive Mode Badge (f4a32b90...)
        const clinoDials = [
            { cy: 318.0, label: "ROLL",  angDeg: rollDeg,  rearView: true },
            { cy: 422.0, label: "PITCH", angDeg: pitchDeg, rearView: false },
        ];
        for (const cd of clinoDials)
        {
            const cx = 1166.0, r = 42.0;
            GaugeComponents.appendCircularArc(buf, {
                centerX: cx, centerY: cd.cy, innerRadiusPx: r - 1.5, outerRadiusPx: r,
                startAngleRad: 0.0, sweepAngleRad: Math.PI * 2.0,
                startColor: [0.30, 0.33, 0.38, 0.85], endColor: [0.30, 0.33, 0.38, 0.85],
            });
            // Tilted red horizon bar
            const rad = (cd.angDeg * Math.PI) / 180.0;
            GaugeComponents.appendOrientedBar(
                buf, cx - Math.cos(rad) * (r - 6.0), cd.cy - Math.sin(rad) * (r - 6.0),
                cx + Math.cos(rad) * (r - 6.0), cd.cy + Math.sin(rad) * (r - 6.0),
                1.6, crimsonGlow, 0.6);
            // Compact vehicle silhouette box inside clinometer
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: cx, centerY: cd.cy - 4.0, widthPx: cd.rearView ? 32.0 : 48.0, heightPx: 18.0, cornerRadiusPx: 6.0,
                borderThicknessPx: 1.2, primaryColor: [0.16, 0.18, 0.22, 0.9], secondaryColor: [0.88, 0.90, 0.95, 0.9],
            });
            GaugeComponents.appendText(buf, typeface, `${cd.label} ${cd.angDeg >= 0 ? "+" : ""}${cd.angDeg.toFixed(1)} deg`, cx - 54.0, cd.cy, 10.5, [0.80, 0.84, 0.90, 0.90], "right");
        }

        // 5. BOTTOM FLOATING DOCK: Dual Crescent Rotary Gauges + Segmented KM/H & RPM Bars + Gold P/R/N/D Centerpiece
        // Bottom-Left Crescent Rotary Speedo + Horizontal Segmented KM/H Bar
        const lDialX = 112.0, lDialY = 582.0;
        GaugeComponents.appendCircularArc(buf, {
            centerX: lDialX, centerY: lDialY, innerRadiusPx: 40.0, outerRadiusPx: 50.0,
            startAngleRad: Math.PI * 0.36, sweepAngleRad: Math.PI * 1.28,
            startColor: [0.92, 0.94, 0.98, 0.92], endColor: [0.36, 0.40, 0.46, 0.45], roundCaps: true,
        });
        GaugeComponents.appendText(buf, typeface, `${Math.round(speedKph)}`, lDialX + 6.0, lDialY - 6.0, 20.0, [0.97, 0.98, 1.0, 1.0], "center");
        GaugeComponents.appendText(buf, typeface, "KM/H", lDialX + 6.0, lDialY + 14.0, 9.5, [0.68, 0.72, 0.80, 0.88], "center");
        const kphNorm = Math.min(1.0, speedKph / 240.0);
        for (let s = 0; s < 16; s++)
        {
            const sx = 184.0 + s * 9.5;
            const on = (s / 16.0) <= kphNorm;
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: sx, centerY: 598.0, widthPx: 6.5, heightPx: 14.0, cornerRadiusPx: 1.5,
                primaryColor: on ? crimsonGlow : [0.22, 0.24, 0.28, 0.75],
                secondaryColor: on ? amberGlow : [0.18, 0.20, 0.24, 0.75],
            });
        }
        GaugeComponents.appendText(buf, typeface, "0          100          200", 256.0, 578.0, 9.2, [0.64, 0.68, 0.76, 0.85], "center");

        // Bottom-Right Crescent Rotary RPM + Horizontal Segmented RPM Bar
        const rDialX = 1168.0, rDialY = 582.0;
        GaugeComponents.appendCircularArc(buf, {
            centerX: rDialX, centerY: rDialY, innerRadiusPx: 40.0, outerRadiusPx: 50.0,
            startAngleRad: -Math.PI * 0.64, sweepAngleRad: Math.PI * 1.28,
            startColor: [0.36, 0.40, 0.46, 0.45], endColor: [0.92, 0.94, 0.98, 0.92], roundCaps: true,
        });
        GaugeComponents.appendText(buf, typeface, `${Math.round(rpm)}`, rDialX - 6.0, rDialY - 6.0, 17.0, [0.97, 0.98, 1.0, 1.0], "center");
        GaugeComponents.appendText(buf, typeface, "RPM", rDialX - 6.0, rDialY + 14.0, 9.5, [0.68, 0.72, 0.80, 0.88], "center");
        const rpmNorm = Math.min(1.0, rpm / 8000.0);
        for (let s = 0; s < 16; s++)
        {
            const sx = 954.0 + s * 9.5;
            const on = (s / 16.0) <= rpmNorm;
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: sx, centerY: 598.0, widthPx: 6.5, heightPx: 14.0, cornerRadiusPx: 1.5,
                primaryColor: on ? crimsonGlow : [0.22, 0.24, 0.28, 0.75],
                secondaryColor: on ? amberGlow : [0.18, 0.20, 0.24, 0.75],
            });
        }
        GaugeComponents.appendText(buf, typeface, "2      4      6      8", 1026.0, 578.0, 9.2, [0.64, 0.68, 0.76, 0.85], "center");

        // Bottom-Center Glowing Gold Gear Selector Crest (91eb7711...) + Drive Mode Chips
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 562.0, widthPx: 236.0, heightPx: 44.0, cornerRadiusPx: 14.0,
            borderThicknessPx: 1.4, primaryColor: [0.28, 0.20, 0.10, 0.86], secondaryColor: warmGold, glowRadiusPx: 12.0,
        });
        const gears = [
            { val: 0,  cmd: HmiCommand.DynamicsSelectGearP, lbl: "P" },
            { val: -1, cmd: HmiCommand.DynamicsSelectGearR, lbl: "R" },
            { val: 2,  cmd: HmiCommand.DynamicsSelectGearN, lbl: "N" },
            { val: 1,  cmd: HmiCommand.DynamicsSelectGearD, lbl: "D" },
        ];
        const curGear = config.selectedGearOverride ?? 0;
        for (let g = 0; g < gears.length; g++)
        {
            const gr = gears[g];
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, gr.cmd, {
                centerX: 562.0 + g * 52.0, centerY: 562.0, widthPx: 44.0, heightPx: 30.0,
                labelText: gr.lbl, filledPrimary: curGear === gr.val,
                hoveredFocus: config.hoveredCommand === gr.cmd, accentTint: warmGold, textScalePx: 13.0,
            });
        }

        const modes = [
            { p: 0, cmd: HmiCommand.SelectDriveComfort, lbl: "Comfort" },
            { p: 1, cmd: HmiCommand.SelectDriveSport,   lbl: "Sport" },
            { p: 2, cmd: HmiCommand.SelectDriveTrack,   lbl: "Track" },
            { p: 3, cmd: HmiCommand.SelectDriveDrift,   lbl: "Drift" },
        ];
        for (let m = 0; m < modes.length; m++)
        {
            const md = modes[m];
            GraphicalInterfaceWidgets.appendFilterChip(
                buf, this.hitRegions, typeface, md.cmd,
                436.0 + m * 86.0, 614.0, 78.0, 28.0, md.lbl,
                config.driveProfile === md.p, config.hoveredCommand === md.cmd, warmGold);
        }
        const regenNames = ["Regen: Low", "Regen: Std", "1-Pedal"];
        const steerNames = ["Steer: Light", "Steer: Sport", "Steer: Track"];
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.DynamicsCycleRegen, {
            centerX: 794.0, centerY: 614.0, widthPx: 102.0, heightPx: 28.0,
            labelText: regenNames[(config.regenLevel ?? 2) % 3],
            selectedActive: (config.regenLevel ?? 2) > 0, accentTint: warmGold, textScalePx: 10.5,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.DynamicsCycleSteerWeight, {
            centerX: 902.0, centerY: 614.0, widthPx: 102.0, heightPx: 28.0,
            labelText: steerNames[(config.steeringWeightMode ?? 1) % 3],
            selectedActive: true, accentTint: warmGold, textScalePx: 10.5,
        });
    }

    encodeCabinClimatePage(buf, typeface, reading, config, accent)
    {
        GraphicalInterfaceWidgets.appendApplicationTopBar(
            buf, this.hitRegions, typeface, 28.0, 48.0, 1224.0,
            "Cabin climate", "Dual-zone seat thermal arcs & 3D cabin airflow",
            config.hoveredCommand === HmiCommand.AndroidNavigateBack, HmiCommand.AndroidNavigateBack, accent);

        GaugeComponents.appendStudioMeshViewport(buf, 640.0, 304.0, 600.0, 332.0, 26.0, false, 0.16);

        const tSec = reading.elapsedSeconds ?? 0.0;
        for (let st = -1; st <= 1; st++)
        {
            const baseY = 304.0 + st * 44.0;
            const wave  = 14.0 * Math.sin(tSec * 2.4 + st * 0.9);
            GaugeComponents.appendQuadraticBezier(
                buf, 420.0, baseY, 640.0, baseY + wave, 860.0, baseY - wave * 0.6,
                2.4, [accent[0], accent[1], accent[2], 0.55], [0.95, 0.97, 1.0, 0.35]);
        }

        GraphicalInterfaceWidgets.appendSeatClimateMedallion(
            buf, this.hitRegions, typeface, 178.0, 316.0, 96.0,
            config.driverCabinCelsius, config.driverSeatHeatLevel, config.blowerFanLevel,
            HmiCommand.DriverTempDown, HmiCommand.DriverTempUp, HmiCommand.ToggleSeatHeatLeft,
            config.hoveredCommand === HmiCommand.DriverTempDown,
            config.hoveredCommand === HmiCommand.DriverTempUp,
            accent);
        GaugeComponents.appendText(buf, typeface, "Driver zone", 178.0, 444.0, 13.5, [0.72, 0.76, 0.84, 0.90], "center");

        GraphicalInterfaceWidgets.appendSeatClimateMedallion(
            buf, this.hitRegions, typeface, 1102.0, 316.0, 96.0,
            config.passengerCabinCelsius, config.passengerSeatHeatLevel, config.blowerFanLevel,
            HmiCommand.PassengerTempDown, HmiCommand.PassengerTempUp, HmiCommand.ToggleSeatHeatRight,
            config.hoveredCommand === HmiCommand.PassengerTempDown,
            config.hoveredCommand === HmiCommand.PassengerTempUp,
            accent);
        GaugeComponents.appendText(buf, typeface, "Passenger zone", 1102.0, 444.0, 13.5, [0.72, 0.76, 0.84, 0.90], "center");

        appendRowSettingContainer(buf, typeface, 640.0, 566.0, 1224.0, 120.0, "HEPA cabin filtration & seat warmth", "Tap (-)/(+) on either seat dial or toggle heated bolsters");
        const controls = [
            { cmd: HmiCommand.ToggleSeatHeatLeft,  cx: 756.0,  w: 156.0, label: "Driver seat heat", on: config.driverSeatHeatLevel > 0, fill: false },
            { cmd: HmiCommand.ToggleSeatHeatRight, cx: 932.0,  w: 156.0, label: "Pass seat heat",   on: config.passengerSeatHeatLevel > 0, fill: false },
            { cmd: HmiCommand.FanSpeedStep,        cx: 1122.0, w: 176.0, label: `Blower (${config.blowerFanLevel})`, on: false, fill: true },
        ];
        for (const c of controls)
        {
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, c.cmd, {
                centerX: c.cx, centerY: 566.0, widthPx: c.w, heightPx: 42.0,
                labelText: c.label, selectedActive: c.on, filledPrimary: c.fill,
                hoveredFocus: config.hoveredCommand === c.cmd, accentTint: accent, textScalePx: 13.0,
            });
        }
    }

    encodeCameraTelemetryPage(buf, typeface, reading, config, accent)
    {
        // Exact Full-Bleed Orbital Parktronic Radar Surround Showcase matching 3821dd9a8488ef68b1ff380fc3b472c6.jpg
        const cx = 640.0, cy = 336.0;
        const amberMark = [0.92, 0.48, 0.10, 0.96];
        const hairlineSteel = [0.24, 0.26, 0.30, 0.82];
        const hairlineAmber = [0.46, 0.31, 0.16, 0.58];

        // Top Bar (subtle, transparent, zero heavy header box)
        GraphicalInterfaceWidgets.appendApplicationTopBar(
            buf, this.hitRegions, typeface, 28.0, 48.0, 1224.0,
            "Cameras & Parktronic", "360 Orbital surround radar & live ultrasonic clearance",
            config.hoveredCommand === HmiCommand.AndroidNavigateBack, HmiCommand.AndroidNavigateBack, accent);

        // Soft matte radial halo behind the orbital vehicle
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx, centerY: cy, widthPx: 420.0, heightPx: 420.0, cornerRadiusPx: 210.0,
            gradientMode: 3.0,
            primaryColor: [0.12, 0.13, 0.16, 0.55], secondaryColor: [0.03, 0.035, 0.045, 0.0],
        });

        // Outer & Inner Concentric Orbital Rings
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: 238.0, outerRadiusPx: 239.4,
            startAngleRad: 0.0, sweepAngleRad: Math.PI * 2.0,
            startColor: hairlineSteel, endColor: hairlineSteel,
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: 162.0, outerRadiusPx: 163.2,
            startAngleRad: 0.0, sweepAngleRad: Math.PI * 2.0,
            startColor: hairlineAmber, endColor: hairlineAmber,
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: 188.0, outerRadiusPx: 189.0,
            startAngleRad: 2.05, sweepAngleRad: 2.18,
            startColor: [0.22, 0.24, 0.28, 0.55], endColor: [0.22, 0.24, 0.28, 0.55],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: 188.0, outerRadiusPx: 189.0,
            startAngleRad: -1.09, sweepAngleRad: 2.18,
            startColor: [0.22, 0.24, 0.28, 0.55], endColor: [0.22, 0.24, 0.28, 0.55],
        });

        // Horizontal Datum Axis Lines + Terminal Square Ticks (---[]      []---)
        GaugeComponents.appendOrientedBar(buf, 118.0, cy, cx - 239.0, cy, 1.0, hairlineSteel, 0.0);
        GaugeComponents.appendOrientedBar(buf, cx + 239.0, cy, 1162.0, cy, 1.0, hairlineSteel, 0.0);
        for (const tx of [118.0, cx - 239.0, cx + 239.0, 1162.0])
        {
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: tx, centerY: cy, widthPx: 5.0, heightPx: 5.0, cornerRadiusPx: 1.0,
                primaryColor: [0.36, 0.38, 0.44, 0.90], secondaryColor: [0.36, 0.38, 0.44, 0.90],
            });
        }

        // Seamless Alpha-Composited 3D ControlVehicle Centered Inside the Orbital HUD!
        GaugeComponents.appendStudioMeshViewport(buf, cx, cy, 760.0, 500.0, 0.0, true, 0.0);

        // Steering Trajectory Guides when in Front Wide (0) or Rear Trajectory (1)
        const camSrc = config.cameraSource ?? 2;
        if (camSrc === 0 || camSrc === 1)
        {
            const steerOff = (reading.steeringNormalized ?? 0.0) * 110.0;
            GaugeComponents.appendQuadraticBezier(
                buf, 490.0, 520.0, 535.0 + steerOff * 0.45, 396.0, 580.0 + steerOff, 290.0,
                2.6, accent, [0.98, 0.92, 0.82, 0.45]);
            GaugeComponents.appendQuadraticBezier(
                buf, 790.0, 520.0, 745.0 + steerOff * 0.45, 396.0, 700.0 + steerOff, 290.0,
                2.6, accent, [0.98, 0.92, 0.82, 0.45]);
        }

        // 4 Cardinal Orange Alignment Triangles (N / S / W / E) around the vehicle
        GaugeComponents.appendChevronSignal(buf, cx, cy - 172.0, 7.0, 2.2, 4.5, Math.PI * 0.5, 1.5, amberMark);
        GaugeComponents.appendChevronSignal(buf, cx, cy + 172.0, 7.0, 2.2, 4.5, -Math.PI * 0.5, 1.5, amberMark);
        GaugeComponents.appendChevronSignal(buf, cx - 134.0, cy, 7.0, 2.2, 4.5, 0.0, 1.5, amberMark);
        GaugeComponents.appendChevronSignal(buf, cx + 134.0, cy, 7.0, 2.2, 4.5, Math.PI, 1.5, amberMark);

        // Left Sleek Swept Curved Crescent Wing
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: 196.0, outerRadiusPx: 215.0,
            startAngleRad: 2.38, sweepAngleRad: 1.52,
            startColor: [0.16, 0.17, 0.20, 0.94], endColor: [0.24, 0.26, 0.30, 0.92], roundCaps: true,
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: 214.0, outerRadiusPx: 215.8,
            startAngleRad: 2.38, sweepAngleRad: 1.52,
            startColor: [0.46, 0.49, 0.56, 0.85], endColor: [0.34, 0.37, 0.42, 0.85],
        });

        // Right Notched Curved Wing + Telemetry Callout Tab (3821dd9a...)
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: 196.0, outerRadiusPx: 215.0,
            startAngleRad: -0.76, sweepAngleRad: 1.52,
            startColor: [0.24, 0.26, 0.30, 0.92], endColor: [0.16, 0.17, 0.20, 0.94], roundCaps: true,
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: cx, centerY: cy, innerRadiusPx: 214.0, outerRadiusPx: 215.8,
            startAngleRad: -0.76, sweepAngleRad: 1.52,
            startColor: [0.46, 0.49, 0.56, 0.85], endColor: [0.34, 0.37, 0.42, 0.85],
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: cx + 225.0, centerY: cy, widthPx: 42.0, heightPx: 92.0, cornerRadiusPx: 14.0,
            borderThicknessPx: 1.2, primaryColor: [0.16, 0.17, 0.20, 0.94], secondaryColor: [0.42, 0.45, 0.52, 0.82],
        });
        GaugeComponents.appendText(buf, typeface, "0.6 m", cx + 225.0, cy - 12.0, 12.0, [0.95, 0.96, 0.99, 0.95], "center");
        GaugeComponents.appendText(buf, typeface, "CLEAR", cx + 225.0, cy + 8.0, 9.0, amberMark, "center", 0.3);

        // Subtle Orbital Star/Sensor Micro Dots
        for (const [dx, dy, dr] of [[496, 108, 3.0], [824, 118, 2.2], [446, 540, 2.8], [866, 526, 3.4], [1106, 464, 3.2]])
        {
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: dx, centerY: dy, widthPx: dr * 2.0, heightPx: dr * 2.0, cornerRadiusPx: dr,
                primaryColor: [0.32, 0.34, 0.40, 0.72], secondaryColor: [0.32, 0.34, 0.40, 0.72],
            });
        }

        // Clean Floating Camera Angle Pills along the bottom
        const views = [
            { src: 0, cmd: HmiCommand.CameraSourceFront,    label: "Front wide" },
            { src: 1, cmd: HmiCommand.CameraSourceRear,     label: "Rear trajectory" },
            { src: 2, cmd: HmiCommand.CameraSourceBirdsEye, label: "360 Orbital" },
        ];
        for (let i = 0; i < 3; i++)
        {
            const v = views[i];
            GraphicalInterfaceWidgets.appendFilterChip(
                buf, this.hitRegions, typeface, v.cmd,
                404.0 + i * 236.0, 616.0, 206.0, 38.0, v.label,
                camSrc === v.src, config.hoveredCommand === v.cmd, amberMark);
        }
    }

    encodeMediaAcousticsPage(buf, typeface, reading, config, accent)
    {
        GraphicalInterfaceWidgets.appendApplicationTopBar(
            buf, this.hitRegions, typeface, 28.0, 48.0, 1224.0,
            "Entertainment", "Lossless Bluetooth studio & digital FM tuner",
            config.hoveredCommand === HmiCommand.AndroidNavigateBack, HmiCommand.AndroidNavigateBack, accent);

        const track = kAudioPlaylist[config.mediaTrackIndex % kAudioPlaylist.length];

        // Left: Matte-Obsidian Entertainment Medallion + 56-Bar Symmetric Soundwave
        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 436.0, centerY: 374.0, widthPx: 816.0, heightPx: 540.0, cornerRadiusPx: 28.0,
            primaryTint: [0.082, 0.085, 0.098, 0.98], secondaryTint: [0.052, 0.054, 0.064, 1.0],
        });

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 436.0, centerY: 244.0, widthPx: 172.0, heightPx: 172.0, cornerRadiusPx: 86.0,
            borderThicknessPx: 1.5, primaryColor: [0.130, 0.135, 0.152, 0.98], secondaryColor: [0.25, 0.26, 0.30, 0.72],
        });
        GaugeComponents.appendOrientedBar(buf, 430.0, 228.0, 430.0, 194.0, 2.0, [0.96, 0.97, 1.0, 0.96], 0.0);
        GaugeComponents.appendOrientedBar(buf, 450.0, 223.0, 450.0, 189.0, 2.0, [0.96, 0.97, 1.0, 0.96], 0.0);
        GaugeComponents.appendOrientedBar(buf, 430.0, 194.0, 450.0, 189.0, 2.8, [0.96, 0.97, 1.0, 0.96], 0.0);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 425.0, centerY: 230.0, widthPx: 13.0, heightPx: 9.5, cornerRadiusPx: 4.7,
            primaryColor: [0.96, 0.97, 1.0, 0.96], secondaryColor: [0.96, 0.97, 1.0, 0.96],
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 445.0, centerY: 225.0, widthPx: 13.0, heightPx: 9.5, cornerRadiusPx: 4.7,
            primaryColor: [0.96, 0.97, 1.0, 0.96], secondaryColor: [0.96, 0.97, 1.0, 0.96],
        });
        GaugeComponents.appendText(buf, typeface, "15 Songs ( 1h : 2min )", 436.0, 278.0, 12.8, [0.80, 0.82, 0.88, 0.92], "center");

        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.MediaPrevTrack, {
            centerX: 256.0, centerY: 298.0, widthPx: 60.0, heightPx: 40.0,
            labelText: "|<", hoveredFocus: config.hoveredCommand === HmiCommand.MediaPrevTrack, accentTint: accent,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.MediaNextTrack, {
            centerX: 616.0, centerY: 298.0, widthPx: 60.0, heightPx: 40.0,
            labelText: ">|", hoveredFocus: config.hoveredCommand === HmiCommand.MediaNextTrack, accentTint: accent,
        });

        GaugeComponents.appendText(buf, typeface, `${track.title}  -  ${track.artist}`, 436.0, 372.0, 17.5, [0.96, 0.97, 0.99, 1.0], "center");
        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.SliderMediaProgressScrub, 436.0, 398.0, 280.0, 28.0);
        GaugeComponents.appendOrientedBar(buf, 296.0, 398.0, 576.0, 398.0, 1.4, [0.24, 0.25, 0.29, 0.90], 0.0);
        GaugeComponents.appendOrientedBar(buf, 296.0, 398.0, 296.0 + 280.0 * (config.mediaTrackProgress01 ?? 0.38), 398.0, 2.0, [0.97, 0.98, 1.0, 1.0], 0.0);

        GraphicalInterfaceWidgets.appendSymmetricSoundwaveStrip(
            buf, 436.0, 468.0, 680.0, 68.0,
            reading.elapsedSeconds ?? 0.0, config.mediaPlaying && !config.mediaMuted, accent);

        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.ToggleMediaShuffle, {
            centerX: 228.0, centerY: 576.0, widthPx: 112.0, heightPx: 42.0,
            labelText: "Shuffle", selectedActive: config.mediaShuffleEnabled,
            hoveredFocus: config.hoveredCommand === HmiCommand.ToggleMediaShuffle, accentTint: accent,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.MediaPlayPause, {
            centerX: 380.0, centerY: 576.0, widthPx: 148.0, heightPx: 42.0,
            labelText: config.mediaPlaying ? "Pause" : "Play", filledPrimary: true,
            hoveredFocus: config.hoveredCommand === HmiCommand.MediaPlayPause, accentTint: accent,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.ToggleMediaMute, {
            centerX: 524.0, centerY: 576.0, widthPx: 104.0, heightPx: 42.0,
            labelText: config.mediaMuted ? "Muted" : "Mute", selectedActive: config.mediaMuted,
            hoveredFocus: config.hoveredCommand === HmiCommand.ToggleMediaMute, accentTint: accent,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.ToggleMediaRepeat, {
            centerX: 654.0, centerY: 576.0, widthPx: 112.0, heightPx: 42.0,
            labelText: "Repeat", selectedActive: config.mediaRepeatEnabled,
            hoveredFocus: config.hoveredCommand === HmiCommand.ToggleMediaRepeat, accentTint: accent,
        });

        // Right: FM Digital Radio Tuner
        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 1058.0, centerY: 374.0, widthPx: 388.0, heightPx: 540.0, cornerRadiusPx: 28.0,
            primaryTint: [0.082, 0.085, 0.098, 0.98], secondaryTint: [0.052, 0.054, 0.064, 1.0],
        });
        GraphicalInterfaceWidgets.appendSquircleApplicationIcon(buf, null, typeface, HmiCommand.None, {
            centerX: 1058.0, centerY: 196.0, dimensionPx: 76.0, motif: ApplicationIconMotif.RadioDial,
        });
        GaugeComponents.appendText(
            buf, typeface, `${config.radioFrequencyMhz.toFixed(1)} MHz`,
            1058.0, 294.0, 38.0, [0.98, 0.99, 1.0, 1.0], "center", 0.4);
        GaugeComponents.appendText(buf, typeface, "DAB+ Digital  |  Frontier Lounge FM", 1058.0, 344.0, 13.5, accent, "center", 0.2);

        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.RadioStepStationDown, {
            centerX: 974.0, centerY: 424.0, widthPx: 138.0, heightPx: 46.0,
            labelText: "<  Seek", hoveredFocus: config.hoveredCommand === HmiCommand.RadioStepStationDown, accentTint: accent,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.RadioStepStationUp, {
            centerX: 1142.0, centerY: 424.0, widthPx: 138.0, heightPx: 46.0,
            labelText: "Seek  >", hoveredFocus: config.hoveredCommand === HmiCommand.RadioStepStationUp, accentTint: accent,
        });
    }

    encodeAppearanceThemePage(buf, typeface, config, accent)
    {
        GraphicalInterfaceWidgets.appendApplicationTopBar(
            buf, this.hitRegions, typeface, 28.0, 48.0, 1224.0,
            "Cluster & HUD Studio", "Instrument cluster dial style, HUD projection, Material You palette & wallpaper",
            config.hoveredCommand === HmiCommand.AndroidNavigateBack, HmiCommand.AndroidNavigateBack, accent);

        const clusterNames = ["Sport Chrono", "Apex Ribbon", "Luxury Filigree", "Cobalt Dual-Dial", "Grand Tourer"];
        const clusterColors = [
            [0.95, 0.35, 0.16, 1.0],
            [0.24, 0.86, 0.72, 1.0],
            [0.98, 0.78, 0.34, 1.0],
            [0.32, 0.66, 1.00, 1.0],
            [0.78, 0.56, 1.00, 1.0],
        ];
        for (let i = 0; i < 5; i++)
        {
            const cmd = HmiCommand.ThemeSelectCluster0 + i;
            const cx  = 164.0 + i * 238.0;
            const sel = config.clusterTheme === i;
            const cCol = clusterColors[i];
            GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, cmd, cx, 246.0, 220.0, 214.0);
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: cx, centerY: 246.0, widthPx: 220.0, heightPx: 214.0, cornerRadiusPx: 24.0,
                outlineThicknessPx: sel ? 2.0 : 0.0,
                primaryTint: sel ? [0.14, 0.19, 0.29, 0.98] : [0.095, 0.115, 0.16, 0.96],
                secondaryTint: sel ? accent : [0.08, 0.095, 0.135, 0.96],
            });
            // Miniature live vector Cluster Dial preview
            GaugeComponents.appendCircularArc(buf, {
                centerX: cx, centerY: 204.0, innerRadiusPx: 34.0, outerRadiusPx: 41.0,
                startAngleRad: 135.0 * Math.PI / 180.0, sweepAngleRad: 270.0 * Math.PI / 180.0,
                roundCaps: true, startColor: [0.22, 0.26, 0.34, 0.85], endColor: [0.22, 0.26, 0.34, 0.85],
            });
            GaugeComponents.appendCircularArc(buf, {
                centerX: cx, centerY: 204.0, innerRadiusPx: 34.0, outerRadiusPx: 41.0,
                startAngleRad: 135.0 * Math.PI / 180.0, sweepAngleRad: (145.0 + i * 22.0) * Math.PI / 180.0,
                roundCaps: true, startColor: cCol, endColor: [1.0, 1.0, 1.0, 0.95],
            });
            GaugeComponents.appendText(buf, typeface, `${110 + i * 18}`, cx, 204.0, 18.0, [0.97, 0.98, 1.0, 1.0], "center", 0.2);
            GaugeComponents.appendText(buf, typeface, clusterNames[i], cx, 282.0, 14.5, [0.96, 0.98, 1.0, 1.0], "center", 0.2);
            GaugeComponents.appendText(
                buf, typeface, sel ? "Active cluster" : "Tap to apply",
                cx, 312.0, 12.0, sel ? accent : [0.60, 0.68, 0.80, 0.9], "center", 0.2);
        }

        appendRowSettingContainer(buf, typeface, 640.0, 444.0, 1224.0, 92.0, "Material You dynamic color", "Applies across Android status pills, switches, sliders & cabin LEDs");
        for (let sw = 0; sw < 5; sw++)
        {
            const swCmd  = HmiCommand.SelectAmbientSwatch0 + sw;
            const swTint = GraphicalInterfaceWidgets.queryAmbientAccentTint(sw);
            const swCx   = 920.0 + sw * 68.0;
            GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, swCmd, swCx, 444.0, 54.0, 54.0);
            if (config.cabinAmbientColorIndex === sw)
            {
                GaugeComponents.appendCircularArc(buf, {
                    centerX: swCx, centerY: 444.0, innerRadiusPx: 21.0, outerRadiusPx: 24.0,
                    startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false,
                    startColor: [0.97, 0.99, 1.0, 1.0], endColor: [0.97, 0.99, 1.0, 1.0],
                });
            }
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: swCx, centerY: 444.0, widthPx: 36.0, heightPx: 36.0, cornerRadiusPx: 18.0,
                primaryColor: swTint, secondaryColor: swTint,
            });
        }

        const wallNames = ["Aurora Obsidian", "Cobalt Silk", "Ember Sunset", "Emerald Slate"];
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.ToggleWindshieldHud, {
            centerX: 256.0, centerY: 572.0, widthPx: 340.0, heightPx: 46.0,
            labelText: config.windshieldHudEnabled ? "AR Windshield HUD: Enabled" : "AR Windshield HUD: Off",
            selectedActive: config.windshieldHudEnabled, accentTint: accent,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SystemCycleWallpaper, {
            centerX: 640.0, centerY: 572.0, widthPx: 340.0, heightPx: 46.0,
            labelText: `Wallpaper: ${wallNames[(config.osWallpaperIndex ?? 0) % 4]}`,
            hoveredFocus: config.hoveredCommand === HmiCommand.SystemCycleWallpaper, accentTint: accent,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.ThemeCycleDashWidgets, {
            centerX: 1024.0, centerY: 572.0, widthPx: 340.0, heightPx: 46.0,
            labelText: `Dashboard Widget Layout #${(config.widgetLayout ?? 0) + 1}`,
            hoveredFocus: config.hoveredCommand === HmiCommand.ThemeCycleDashWidgets, accentTint: accent,
        });
    }

    encodeTelemetryStoragePage(buf, typeface, reading, config, accent)
    {
        GraphicalInterfaceWidgets.appendApplicationTopBar(
            buf, this.hitRegions, typeface, 28.0, 48.0, 1224.0,
            "Files & drive recorder", "NVMe dashcam clips & telemetry logs  (164 GB free of 256 GB)",
            config.hoveredCommand === HmiCommand.AndroidNavigateBack, HmiCommand.AndroidNavigateBack, accent);

        const files = [
            { name: "Alpine_Pass_HDR_FrontCam.mp4",    meta: "4K 60fps HEVC  |  1.84 GB  |  Today 10:18" },
            { name: "Telemetry_Session_Stint01.csv",   meta: "100 Hz CAN-FD  |  42 MB    |  Today 09:54" },
            { name: "Lossless_Cabin_Playlist.flac",    meta: "24-bit 96 kHz  |  612 MB   |  Nov 29" },
            { name: "Surround_Sentry_Event_04.mp4",    meta: "4-Cam Ring     |  920 MB   |  Nov 28" },
            { name: "Custom_Cluster_Profile_GT.json",  meta: "Theme Preset   |  18 KB    |  Nov 27" },
        ];
        for (let i = 0; i < 5; i++)
        {
            const cmd = HmiCommand.StorageSelectSlot0 + i;
            const cy  = 160.0 + i * 96.0;
            const sel = (config.storageSelectedIndex % 5) === i;
            GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, cmd, 434.0, cy, 812.0, 82.0);
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: 434.0, centerY: cy, widthPx: 812.0, heightPx: 82.0, cornerRadiusPx: 20.0,
                outlineThicknessPx: sel ? 1.6 : 0.0,
                primaryTint: sel ? [0.13, 0.18, 0.28, 0.98] : [0.095, 0.115, 0.16, 0.96],
                secondaryTint: sel ? accent : [0.08, 0.095, 0.135, 0.96],
                elevatedShadow: false,
            });
            GraphicalInterfaceWidgets.appendSquircleApplicationIcon(buf, null, typeface, HmiCommand.None, {
                centerX: 82.0, centerY: cy, dimensionPx: 50.0, motif: ApplicationIconMotif.FolderDirectory,
            });
            GaugeComponents.appendText(buf, typeface, files[i].name, 126.0, cy - 12.0, 15.0, [0.96, 0.98, 1.0, 1.0], "left", 0.2);
            GaugeComponents.appendText(buf, typeface, files[i].meta, 126.0, cy + 14.0, 12.0, [0.64, 0.72, 0.84, 0.92], "left", 0.15);
        }

        const selIdx = config.storageSelectedIndex % 5;
        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 1056.0, centerY: 352.0, widthPx: 392.0, heightPx: 468.0, cornerRadiusPx: 26.0,
            primaryTint: [0.095, 0.115, 0.162, 0.98], secondaryTint: [0.075, 0.092, 0.132, 0.98],
        });
        GraphicalInterfaceWidgets.appendSquircleApplicationIcon(buf, null, typeface, HmiCommand.None, {
            centerX: 1056.0, centerY: 208.0, dimensionPx: 84.0, motif: ApplicationIconMotif.FolderDirectory,
        });
        GaugeComponents.appendText(buf, typeface, files[selIdx].name, 1056.0, 286.0, 14.0, [0.96, 0.98, 1.0, 1.0], "center", 0.15);
        GaugeComponents.appendText(buf, typeface, files[selIdx].meta, 1056.0, 318.0, 12.0, accent, "center", 0.15);
        GraphicalInterfaceWidgets.appendContinuousSlider(buf, {
            centerX: 1056.0, centerY: 424.0, trackWidthPx: 312.0,
            normalizedFraction01: 0.36, activeTrackTint: accent,
        });
        GaugeComponents.appendText(buf, typeface, "NVMe storage: 92 GB used  |  164 GB free", 1056.0, 462.0, 12.5, [0.68, 0.76, 0.88, 0.92], "center", 0.15);
    }

    encodeMessagingChatPage(buf, typeface, reading, config)
    {
        const tints = [
            [0.00, 0.518, 1.00, 1.0],  // 0: Messenger Azure Blue (#0084FF)
            [0.95, 0.35,  0.16, 1.0],  // 1: Obsidian Ember
            [0.545, 0.361, 0.965, 1.0],// 2: Royal Violet
            [0.063, 0.725, 0.506, 1.0],// 3: Emerald Mint
            [0.925, 0.282, 0.600, 1.0],// 4: Rose Coral
        ];
        const chatAccent = tints[(config.messengerAccentTintIndex ?? 0) % tints.length];
        const lightTheme = Boolean(config.messengerLightTheme);

        const surfaceBg     = lightTheme ? [0.988, 0.990, 0.995, 1.0] : [0.141, 0.145, 0.153, 1.0];
        const topStripBg    = lightTheme ? [0.957, 0.962, 0.974, 1.0] : [0.120, 0.124, 0.132, 1.0];
        const hairlineTint  = lightTheme ? [0.10, 0.12, 0.16, 0.09]   : [0.92, 0.94, 0.98, 0.07];
        const primaryText   = lightTheme ? [0.10, 0.11, 0.13, 0.98]   : [0.95, 0.96, 0.98, 0.98];
        const mutedText     = lightTheme ? [0.42, 0.45, 0.50, 0.90]   : [0.58, 0.60, 0.65, 0.88];
        const subtleText    = lightTheme ? [0.52, 0.55, 0.60, 0.85]   : [0.46, 0.48, 0.53, 0.85];
        const incomingFill  = lightTheme ? [0.894, 0.902, 0.922, 1.0] : [0.227, 0.231, 0.239, 1.0];
        const incomingText  = lightTheme ? [0.11, 0.12, 0.14, 0.98]   : [0.89, 0.90, 0.93, 0.96];
        const buttonFill    = lightTheme ? [0.925, 0.935, 0.952, 1.0] : [0.200, 0.206, 0.216, 1.0];
        const inputWellFill = lightTheme ? [0.935, 0.942, 0.958, 1.0] : [0.192, 0.198, 0.208, 1.0];
        const rowSelectFill = lightTheme
            ? [chatAccent[0], chatAccent[1], chatAccent[2], 0.10]
            : [1.0, 1.0, 1.0, 0.045];

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 348.0, widthPx: 1252.0, heightPx: 620.0, cornerRadiusPx: 16.0,
            primaryColor: surfaceBg, secondaryColor: surfaceBg,
        });
        buf.pushClipRegion(14.0, 38.0, 1266.0, 658.0);

        // Top Header Bar
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 59.0, widthPx: 1252.0, heightPx: 42.0, cornerRadiusPx: 0.0,
            primaryColor: topStripBg, secondaryColor: topStripBg,
        });
        GaugeComponents.appendOrientedBar(buf, 14.0,  80.0,  1266.0, 80.0,  1.0, hairlineTint, 0.0);
        GaugeComponents.appendOrientedBar(buf, 286.0, 80.0,  286.0,  658.0, 1.0, hairlineTint, 0.0);
        GaugeComponents.appendOrientedBar(buf, 964.0, 80.0,  964.0,  658.0, 1.0, hairlineTint, 0.0);
        GaugeComponents.appendOrientedBar(buf, 286.0, 600.0, 964.0,  600.0, 1.0, hairlineTint, 0.0);

        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.AndroidNavigateBack, 44.0, 59.0, 44.0, 36.0);
        GraphicalInterfaceWidgets.appendMessengerBrandSymbol(buf, 44.0, 58.0, 12.5, chatAccent);

        GaugeComponents.appendCircularArc(buf, {
            centerX: 358.0, centerY: 57.5, innerRadiusPx: 4.4, outerRadiusPx: 5.8,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false, startColor: mutedText, endColor: mutedText,
        });
        GaugeComponents.appendOrientedBar(buf, 362.0, 61.5, 366.5, 66.0, 1.4, mutedText, 0.5);
        GaugeComponents.appendText(buf, typeface, "Search...", 378.0, 59.0, 11.2, mutedText, "left", 0.15);

        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.MessengerCycleAccentTint, 1196.0, 59.0, 34.0, 34.0);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 1196.0, centerY: 59.0, widthPx: 27.0, heightPx: 27.0, cornerRadiusPx: 13.5,
            primaryColor: buttonFill, secondaryColor: buttonFill,
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: 1196.0, centerY: 59.0, innerRadiusPx: 3.2, outerRadiusPx: 4.8,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false, startColor: mutedText, endColor: mutedText,
        });
        for (let sp = 0; sp < 6; sp++)
        {
            const ang = sp * (kPi / 3.0);
            GaugeComponents.appendOrientedBar(
                buf, 1196.0 + Math.cos(ang) * 4.5, 59.0 + Math.sin(ang) * 4.5,
                1196.0 + Math.cos(ang) * 7.2, 59.0 + Math.sin(ang) * 7.2, 1.4, mutedText, 0.4);
        }
        GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 1236.0, 59.0, 13.5, 0, true, topStripBg);

        // Column 1: Conversation Directory Sidebar
        GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 44.0, 104.0, 9.5, 2, false, surfaceBg);
        GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 35.0, 116.0, 9.5, 6, false, surfaceBg);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 51.0, centerY: 116.0, widthPx: 19.0, heightPx: 19.0, cornerRadiusPx: 9.5,
            primaryColor: [0.49, 0.36, 0.98, 1.0], secondaryColor: [0.49, 0.36, 0.98, 1.0],
        });
        GaugeComponents.appendText(buf, typeface, "6", 51.0, 116.0, 9.0, [1.0, 1.0, 1.0, 1.0], "center");
        GaugeComponents.appendText(buf, typeface, "New Message Requests", 72.0, 105.0, 10.6, primaryText, "left", 0.1);
        GaugeComponents.appendText(buf, typeface, "From Jane and Jenna",  72.0, 119.0, 9.2,  mutedText,   "left", 0.1);

        const threads = [
            { title: "iOS Team",            fullTitle: "iOS Cockpit Team",     preview: "Jordan sent a video - 20m",      a: 5, b: 4, group: true,  online: true,
              top: "Did everyone pull the latest CarPlay shader branch?",
              m0:  "Pushed the 120Hz scroll physics update before standup.",
              m1:  "Latency dropped under 15 microseconds on the bench rig.",
              m2:  "Let me know once QA signs off on the dark mode tokens!" },
            { title: "Madison Jones",       fullTitle: "Madison Jones",        preview: "What time was our mee... - 20m", a: 1, b: 1, group: false, online: true,
              top: "Morning! Are we still meeting at Blue Bottle?",
              m0:  "Bringing the leather & obsidian trim samples for review.",
              m1:  "Parking deck B has two EV chargers open near the lift.",
              m2:  "Text me when you arrive!" },
            { title: "Miguel Cohen",        fullTitle: "Miguel Cohen",         preview: "Hey rachel! Was great... - 20m", a: 3, b: 3, group: false, online: false,
              top: "Hey! Great catching up at the design studio yesterday.",
              m0:  "Sent over the lossless acoustic impulse stems.",
              m1:  "Try them on the 24-channel cabin soundstage preset.",
              m2:  "Let's grab tacos this Friday!" },
            { title: "Alamos Apartment",    fullTitle: "Los Alamos Apartment", preview: "Tina: Up for dinner to... - 20m",a: 0, b: 1, group: true,  online: true,
              top: "Hey, so I can grab the couch keys today???",
              m0:  "Droppin' bags off at home before my night shift - let me know",
              m1:  "if the garage gate is open so we can unload the studio gear.",
              m2:  "Wanna check out the terrace too, could you buzz me in?" },
            { title: "Lea Nor",             fullTitle: "Lea Nor",              preview: "Did Sarah ever reach... - 20m",  a: 2, b: 2, group: false, online: true,
              top: "Did Sarah ever reach out about the weekend coastal drive?",
              m0:  "Weather along Highway 1 looks crystal clear all Saturday.",
              m1:  "Thinking sunrise coffee in Malibu then lunch in Carmel.",
              m2:  "Count me in if you're taking the Grand Tourer!" },
            { title: "Jordan Smith",        fullTitle: "Jordan Smith",         preview: "Jordan sent a video - 20m",      a: 7, b: 7, group: false, online: false,
              top: "Check out the onboard telemetry clip from Turn 8!",
              m0:  "Air suspension in Track -25 mm held 1.24g flat.",
              m1:  "Zero body roll through the entire chicane sequence.",
              m2:  "Uploading the 4K dashcam clip to Shared Photos now." },
            { title: "Sunday Brunch Group", fullTitle: "Sunday Brunch Group",  preview: "Jenna: So excited to... - 20m",  a: 6, b: 1, group: true,  online: true,
              top: "Reservation confirmed for 11:15am on the sunlit patio!",
              m0:  "Jenna is bringing artisan sourdough & cold brew.",
              m1:  "Valet stand is right on Beethovenstr. 4 by the fountain.",
              m2:  "See everybody Sunday morning!" },
            { title: "Jared Ebere",         fullTitle: "Jared Ebere",          preview: "First to do it - 20m",           a: 4, b: 4, group: false, online: true,
              top: "First to hit 5,000 pts on Touge Drift Arena!",
              m0:  "Holding a 42-degree slip angle through all four zones.",
              m1:  "Bet you can't beat my 6x combo chain tonight.",
              m2:  "Send a screenshot if you top the leaderboard!" },
        ];

        const selIdx = (config.messengerSelectedThread ?? 3) % threads.length;
        const active = threads[selIdx];

        for (let i = 0; i < threads.length; i++)
        {
            const rowCy = 158.0 + i * 51.0;
            const sel   = (i === selIdx);
            const cmd   = HmiCommand.MessengerSelectThread0 + i;
            GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, cmd, 150.0, rowCy, 264.0, 48.0);

            if (sel || config.hoveredCommand === cmd)
            {
                GaugeComponents.appendRoundedPanel(buf, {
                    centerX: 152.0, centerY: rowCy, widthPx: 264.0, heightPx: 46.0, cornerRadiusPx: 8.0,
                    primaryColor: rowSelectFill, secondaryColor: rowSelectFill,
                });
            }
            if (sel)
            {
                GaugeComponents.appendOrientedBar(buf, 19.0, rowCy - 18.0, 19.0, rowCy + 18.0, 3.0, chatAccent, 1.5);
            }

            const avatarCut = sel
                ? (lightTheme ? [0.92, 0.95, 0.99, 1.0] : [0.18, 0.19, 0.20, 1.0])
                : surfaceBg;
            if (threads[i].group)
            {
                GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 38.0, rowCy, 12.5, threads[i].a, false, avatarCut);
                GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 53.0, rowCy, 12.5, threads[i].b, threads[i].online, avatarCut);
            }
            else
            {
                GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 44.0, rowCy, 15.5, threads[i].a, threads[i].online, avatarCut);
            }
            const textLeftX = threads[i].group ? 74.0 : 70.0;
            GaugeComponents.appendText(buf, typeface, threads[i].title, textLeftX, rowCy - 7.0, 10.8, primaryText, "left", 0.1);
            GaugeComponents.appendText(buf, typeface, threads[i].preview, textLeftX, rowCy + 8.0, 9.1, sel ? primaryText : mutedText, "left", 0.08);
        }

        // Bottom-Left Light/Dark Mode Toggle + Crescent Moon
        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.MessengerToggleLightTheme, 58.0, 622.0, 86.0, 52.0);
        const tipCol = lightTheme ? [0.16, 0.17, 0.20, 0.94] : [0.10, 0.105, 0.115, 0.96];
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 58.0, centerY: 608.0, widthPx: 80.0, heightPx: 22.0, cornerRadiusPx: 11.0,
            primaryColor: tipCol, secondaryColor: tipCol,
        });
        GaugeComponents.appendText(buf, typeface, lightTheme ? "Dark Mode" : "Light Mode", 58.0, 608.0, 8.8, [0.96, 0.97, 0.99, 0.96], "center", 0.1);

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 42.0, centerY: 636.0, widthPx: 14.0, heightPx: 14.0, cornerRadiusPx: 7.0,
            primaryColor: [0.98, 0.80, 0.16, 1.0], secondaryColor: [0.98, 0.80, 0.16, 1.0],
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 45.5, centerY: 633.5, widthPx: 11.5, heightPx: 11.5, cornerRadiusPx: 5.75,
            primaryColor: surfaceBg, secondaryColor: surfaceBg,
        });

        // Floating Circular (+) Button
        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.MessengerSendQuickMessage, 150.0, 616.0, 52.0, 52.0);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 150.0, centerY: 616.0, widthPx: 44.0, heightPx: 44.0, cornerRadiusPx: 22.0,
            haloRadiusPx: config.hoveredCommand === HmiCommand.MessengerSendQuickMessage ? 8.0 : 3.0,
            primaryColor: chatAccent, secondaryColor: chatAccent,
        });
        GaugeComponents.appendOrientedBar(buf, 142.5, 616.0, 157.5, 616.0, 1.8, [1.0, 1.0, 1.0, 1.0], 0.8);
        GaugeComponents.appendOrientedBar(buf, 150.0, 608.5, 150.0, 623.5, 1.8, [1.0, 1.0, 1.0, 1.0], 0.8);

        // Column 2: Active Chat Stream
        GaugeComponents.appendText(buf, typeface, active.title, 312.0, 108.0, 16.5, primaryText, "left", 0.15);

        if (config.messengerVoiceCallActive || config.messengerVideoCallActive)
        {
            const sec = Math.floor(config.messengerCallTimerSec ?? 0.0);
            const mm  = String(Math.floor(sec / 60) % 60).padStart(2, "0");
            const ss  = String(sec % 60).padStart(2, "0");
            const callTxt = `${config.messengerVideoCallActive ? "HD Video Live" : "Voice Call"}  ${mm}:${ss}`;
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: 636.0, centerY: 108.0, widthPx: 168.0, heightPx: 26.0, cornerRadiusPx: 13.0,
                primaryColor: [0.12, 0.72, 0.42, 0.95], secondaryColor: [0.12, 0.72, 0.42, 0.95],
            });
            GaugeComponents.appendText(buf, typeface, callTxt, 636.0, 108.0, 10.2, [1.0, 1.0, 1.0, 1.0], "center");
        }

        GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 882.0, 108.0, 13.0, active.a, false, surfaceBg);
        if (active.group)
            GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 904.0, 108.0, 13.0, active.b, false, surfaceBg);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 930.0, centerY: 108.0, widthPx: 26.0, heightPx: 26.0, cornerRadiusPx: 13.0,
            primaryColor: buttonFill, secondaryColor: buttonFill,
        });
        GaugeComponents.appendOrientedBar(buf, 925.5, 108.0, 934.5, 108.0, 1.3, mutedText, 0.4);
        GaugeComponents.appendOrientedBar(buf, 930.0, 103.5, 930.0, 112.5, 1.3, mutedText, 0.4);

        buf.pushClipRegion(290.0, 132.0, 960.0, 596.0);
        const sentCount    = config.messengerSentMessageCount ?? 0;
        const scrollShiftY = sentCount > 0 ? -58.0 : 0.0;
        const outWhite     = [0.99, 0.995, 1.0, 1.0];

        const appendBubble = (leftX, cy, w, h, fill) => {
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: leftX + 0.5 * w, centerY: cy, widthPx: w, heightPx: h, cornerRadiusPx: 15.0,
                primaryColor: fill, secondaryColor: fill,
            });
        };

        appendBubble(342.0, 137.0 + scrollShiftY, 326.0, 30.0, incomingFill);
        GaugeComponents.appendText(buf, typeface, active.top, 358.0, 138.0 + scrollShiftY, 9.6, incomingText, "left", 0.06);

        appendBubble(342.0, 194.0 + scrollShiftY, 488.0, 66.0, incomingFill);
        GaugeComponents.appendText(buf, typeface, active.m0, 358.0, 176.0 + scrollShiftY, 9.6, incomingText, "left", 0.06);
        GaugeComponents.appendText(buf, typeface, active.m1, 358.0, 194.0 + scrollShiftY, 9.6, incomingText, "left", 0.06);
        GaugeComponents.appendText(buf, typeface, active.m2, 358.0, 212.0 + scrollShiftY, 9.6, incomingText, "left", 0.06);
        GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 316.0, 220.0 + scrollShiftY, 12.0, active.b, false, surfaceBg);
        GaugeComponents.appendText(buf, typeface, "Message seen 1:22pm", 342.0, 241.0 + scrollShiftY, 8.8, subtleText, "left", 0.08);

        appendBubble(486.0, 278.0 + scrollShiftY, 428.0, 34.0, chatAccent);
        GaugeComponents.appendText(buf, typeface, "Grabbing espresso & fresh supplies on my way back now", 504.0, 278.0 + scrollShiftY, 9.6, outWhite, "left", 0.06);

        appendBubble(412.0, 330.0 + scrollShiftY, 502.0, 52.0, chatAccent);
        GaugeComponents.appendText(buf, typeface, "All set for tonight, been getting the apartment ready all afternoon", 430.0, 321.0 + scrollShiftY, 9.6, outWhite, "left", 0.06);
        GaugeComponents.appendText(buf, typeface, "I'll buzz you right in, just let me know when you pull up outside",   430.0, 339.0 + scrollShiftY, 9.6, outWhite, "left", 0.06);
        GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 936.0, 348.0 + scrollShiftY, 12.0, 0, false, surfaceBg);
        GaugeComponents.appendText(buf, typeface, "Message seen 1:28pm", 912.0, 369.0 + scrollShiftY, 8.8, subtleText, "right", 0.08);

        appendBubble(342.0, 424.0 + scrollShiftY, 456.0, 66.0, incomingFill);
        GaugeComponents.appendText(buf, typeface, "Too many crates of vinyl records in the trunk right now,",  358.0, 406.0 + scrollShiftY, 9.6, incomingText, "left", 0.06);
        GaugeComponents.appendText(buf, typeface, "parked right beside the silver coupe in visitor bay four.", 358.0, 424.0 + scrollShiftY, 9.6, incomingText, "left", 0.06);
        GaugeComponents.appendText(buf, typeface, "Brought sparkling cider & pastries for the housewarming!",  358.0, 442.0 + scrollShiftY, 9.6, incomingText, "left", 0.06);
        GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 316.0, 450.0 + scrollShiftY, 12.0, active.b, false, surfaceBg);
        GaugeComponents.appendText(buf, typeface, "Message seen 1:45pm", 342.0, 471.0 + scrollShiftY, 8.8, subtleText, "left", 0.08);

        appendBubble(462.0, 526.0 + scrollShiftY, 452.0, 52.0, chatAccent);
        GaugeComponents.appendText(buf, typeface, "Awesome timing - freight elevator goes straight to floor six", 480.0, 517.0 + scrollShiftY, 9.6, outWhite, "left", 0.06);
        GaugeComponents.appendText(buf, typeface, "Door's unlocked, come right up as soon as you park!",         480.0, 535.0 + scrollShiftY, 9.6, outWhite, "left", 0.06);

        if (sentCount === 0)
        {
            GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 936.0, 544.0, 12.0, 0, false, surfaceBg);
            GaugeComponents.appendText(buf, typeface, "Message sent 1:46pm", 912.0, 565.0, 8.8, subtleText, "right", 0.08);
        }
        else
        {
            const quickSent = [
                "On my way now - pulling up to the front gate!  [+1]",
                "Sounds awesome! Bringing espresso for the whole crew  [Fire]",
                "Parked downstairs in bay 2 - heading up now!  [Heart]",
                "Telemetry synced - see everyone in five minutes!  [Bolt]",
            ];
            const liveMsg = (config.messengerLastSentText && config.messengerLastSentText.length > 0)
                ? config.messengerLastSentText
                : quickSent[(sentCount - 1 + (config.messengerEmojiIndex ?? 0)) % 4];
            const msgW = Math.min(486.0, Math.max(190.0, liveMsg.length * 7.5 + 42.0));
            appendBubble(914.0 - msgW, 540.0, msgW, 36.0, chatAccent);
            GaugeComponents.appendText(buf, typeface, liveMsg, 914.0 - msgW + 18.0, 540.0, 9.6, outWhite, "left", 0.06);
            GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 936.0, 546.0, 12.0, 0, false, surfaceBg);
            GaugeComponents.appendText(buf, typeface, "Message sent just now", 912.0, 570.0, 8.8, subtleText, "right", 0.08);
        }
        buf.popClipRegion();

        // Bottom Composer Bar
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 330.0, centerY: 629.0, widthPx: 13.0, heightPx: 10.0, cornerRadiusPx: 2.5,
            borderThicknessPx: 1.3, primaryColor: [0, 0, 0, 0], secondaryColor: mutedText,
        });
        GaugeComponents.appendOrientedBar(buf, 337.0, 629.0, 341.0, 626.0, 1.3, mutedText, 0.3);
        GaugeComponents.appendOrientedBar(buf, 337.0, 629.0, 341.0, 632.0, 1.3, mutedText, 0.3);

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 358.0, centerY: 629.0, widthPx: 14.0, heightPx: 12.0, cornerRadiusPx: 2.5,
            borderThicknessPx: 1.3, primaryColor: [0, 0, 0, 0], secondaryColor: mutedText,
        });
        GaugeComponents.appendOrientedBar(buf, 353.0, 633.0, 357.5, 628.0, 1.2, mutedText, 0.3);
        GaugeComponents.appendOrientedBar(buf, 357.5, 628.0, 362.5, 633.0, 1.2, mutedText, 0.3);

        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.MessengerSendQuickMessage, 386.0, 629.0, 26.0, 26.0);
        GaugeComponents.appendCircularArc(buf, {
            centerX: 386.0, centerY: 629.0, innerRadiusPx: 5.8, outerRadiusPx: 7.1,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false, startColor: mutedText, endColor: mutedText,
        });
        GaugeComponents.appendOrientedBar(buf, 382.8, 629.0, 389.2, 629.0, 1.2, mutedText, 0.3);
        GaugeComponents.appendOrientedBar(buf, 386.0, 625.8, 386.0, 632.2, 1.2, mutedText, 0.3);

        GaugeComponents.appendCircularArc(buf, {
            centerX: 412.0, centerY: 629.0, innerRadiusPx: 3.8, outerRadiusPx: 5.1,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false, startColor: mutedText, endColor: mutedText,
        });

        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.MessengerSendQuickMessage, 624.0, 629.0, 384.0, 34.0);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 624.0, centerY: 629.0, widthPx: 384.0, heightPx: 32.0, cornerRadiusPx: 16.0,
            primaryColor: inputWellFill, secondaryColor: inputWellFill,
        });
        const draft = config.messengerDraftText || "";
        const cursorBlink = (Math.sin((reading.elapsedSeconds ?? 0.0) * 6.0) > 0.0) ? "|" : "";
        GaugeComponents.appendText(
            buf, typeface,
            draft.length > 0 ? `${draft}${cursorBlink}` : "Type something here...",
            448.0, 629.0, 10.2, draft.length > 0 ? primaryText : mutedText, "left", 0.1);

        GaugeComponents.appendCircularArc(buf, {
            centerX: 846.0, centerY: 629.0, innerRadiusPx: 6.5, outerRadiusPx: 7.8,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false, startColor: mutedText, endColor: mutedText,
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: 846.0, centerY: 629.0, innerRadiusPx: 3.0, outerRadiusPx: 4.2,
            startAngleRad: 0.35, sweepAngleRad: 2.44, roundCaps: false, startColor: mutedText, endColor: mutedText,
        });

        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.MessengerSendQuickMessage, 880.0, 629.0, 34.0, 32.0);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 880.0, centerY: 630.5, widthPx: 12.0, heightPx: 10.0, cornerRadiusPx: 3.0,
            borderThicknessPx: 1.4, primaryColor: [0, 0, 0, 0], secondaryColor: chatAccent,
        });
        GaugeComponents.appendOrientedBar(buf, 879.0, 625.5, 881.5, 620.5, 1.6, chatAccent, 0.6);

        // Column 3: Conversation Details & 4x3 Shared Photos
        if (active.group)
        {
            GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 1093.0, 134.0, 27.0, active.a, false, surfaceBg);
            GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 1137.0, 134.0, 27.0, active.b, true,  surfaceBg);
        }
        else
        {
            GraphicalInterfaceWidgets.appendPortraitAvatarDisc(buf, 1115.0, 134.0, 29.0, active.a, active.online, surfaceBg);
        }
        GaugeComponents.appendText(buf, typeface, active.fullTitle, 1115.0, 182.0, 12.8, primaryText, "center", 0.12);
        GaugeComponents.appendText(buf, typeface, active.online ? "active now" : "active 20m ago", 1115.0, 198.0, 9.6, mutedText, "center", 0.1);

        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.MessengerToggleVoiceCall, 1048.0, 234.0, 124.0, 32.0);
        const callFill = config.messengerVoiceCallActive ? chatAccent : buttonFill;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 1048.0, centerY: 234.0, widthPx: 124.0, heightPx: 32.0, cornerRadiusPx: 6.0,
            primaryColor: callFill, secondaryColor: callFill,
        });
        const callSymCol = config.messengerVoiceCallActive ? outWhite : primaryText;
        GaugeComponents.appendOrientedBar(buf, 1004.0, 231.0, 1011.0, 238.0, 2.0, callSymCol, 0.8);
        GaugeComponents.appendText(
            buf, typeface, active.group ? "Call Group" : "Audio Call",
            1058.0, 234.0, 9.8, callSymCol, "center", 0.1);

        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.MessengerToggleVideoCall, 1182.0, 234.0, 124.0, 32.0);
        const vidFill = config.messengerVideoCallActive ? chatAccent : buttonFill;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 1182.0, centerY: 234.0, widthPx: 124.0, heightPx: 32.0, cornerRadiusPx: 6.0,
            primaryColor: vidFill, secondaryColor: vidFill,
        });
        const vidIconCol = config.messengerVideoCallActive ? outWhite : primaryText;
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 1138.0, centerY: 234.0, widthPx: 10.0, heightPx: 7.5, cornerRadiusPx: 2.0,
            primaryColor: vidIconCol, secondaryColor: vidIconCol,
        });
        GaugeComponents.appendText(buf, typeface, "Video Chat", 1192.0, 234.0, 9.8, vidIconCol, "center", 0.1);

        // 3 Inspector Rows
        GaugeComponents.appendText(buf, typeface, "Search in Conversation", 984.0, 284.0, 9.8, mutedText, "left", 0.1);
        GaugeComponents.appendCircularArc(buf, {
            centerX: 1236.0, centerY: 283.0, innerRadiusPx: 4.0, outerRadiusPx: 5.3,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false, startColor: mutedText, endColor: mutedText,
        });
        GaugeComponents.appendOrientedBar(buf, 1240.0, 287.0, 1244.0, 291.0, 1.3, mutedText, 0.4);
        GaugeComponents.appendOrientedBar(buf, 984.0, 302.0, 1246.0, 302.0, 1.0, hairlineTint, 0.0);

        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.MessengerCycleAccentTint, 1115.0, 320.0, 264.0, 34.0);
        GaugeComponents.appendText(buf, typeface, "Change Color", 984.0, 320.0, 9.8, mutedText, "left", 0.1);
        GaugeComponents.appendCircularArc(buf, {
            centerX: 1238.0, centerY: 320.0, innerRadiusPx: 5.8, outerRadiusPx: 7.4,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false, startColor: chatAccent, endColor: chatAccent,
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 1238.0, centerY: 320.0, widthPx: 8.4, heightPx: 8.4, cornerRadiusPx: 4.2,
            primaryColor: chatAccent, secondaryColor: chatAccent,
        });
        GaugeComponents.appendOrientedBar(buf, 984.0, 338.0, 1246.0, 338.0, 1.0, hairlineTint, 0.0);

        const emojiNames = ["Change Emoji", "Change Emoji  [Fire]", "Change Emoji  [Heart]", "Change Emoji  [Bolt]"];
        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.MessengerCycleEmojiSymbol, 1115.0, 356.0, 264.0, 34.0);
        GaugeComponents.appendText(buf, typeface, emojiNames[(config.messengerEmojiIndex ?? 0) % 4], 984.0, 356.0, 9.8, mutedText, "left", 0.1);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 1238.0, centerY: 357.0, widthPx: 12.0, heightPx: 10.0, cornerRadiusPx: 3.0,
            borderThicknessPx: 1.4, primaryColor: [0, 0, 0, 0], secondaryColor: mutedText,
        });
        GaugeComponents.appendOrientedBar(buf, 1237.0, 352.0, 1239.5, 348.0, 1.4, mutedText, 0.5);
        GaugeComponents.appendOrientedBar(buf, 984.0, 374.0, 1246.0, 374.0, 1.0, hairlineTint, 0.0);

        // Shared Photos 4x3 Grid
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 991.0, centerY: 398.0, widthPx: 12.0, heightPx: 10.0, cornerRadiusPx: 2.5,
            borderThicknessPx: 1.3, primaryColor: [0, 0, 0, 0], secondaryColor: mutedText,
        });
        GaugeComponents.appendText(buf, typeface, "Shared photos", 1004.0, 398.0, 9.8, mutedText, "left", 0.1);

        const photoOff = (config.messengerPhotoPageOffset ?? 0) * 4;
        for (let row = 0; row < 3; row++)
        {
            for (let col = 0; col < 4; col++)
            {
                const tileCx = 1014.0 + col * 67.0;
                const tileCy = 438.0  + row * 50.0;
                GraphicalInterfaceWidgets.appendSharedGalleryTile(buf, tileCx, tileCy, 61.0, 44.0, photoOff + row * 4 + col);
            }
        }

        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.MessengerCyclePhotoOffset, 1115.0, 582.0, 110.0, 24.0);
        GaugeComponents.appendText(buf, typeface, "View More", 1115.0, 582.0, 9.5, chatAccent, "center", 0.1);

        GaugeComponents.appendCircularArc(buf, {
            centerX: 990.0, centerY: 636.0, innerRadiusPx: 4.5, outerRadiusPx: 5.6,
            startAngleRad: 0.0, sweepAngleRad: 2.0 * kPi, roundCaps: false, startColor: subtleText, endColor: subtleText,
        });
        GaugeComponents.appendText(buf, typeface, "i", 990.0, 636.0, 7.5, subtleText, "center");
        GaugeComponents.appendText(buf, typeface, "Privacy & Support", 1002.0, 636.0, 8.8, subtleText, "left", 0.08);

        buf.popClipRegion();
    }

    // ============================================================================================================
    //                      ANDROID OS LIFECYCLE (BOOT, LOCK SCREEN, SCREENSAVER, CONTROL CENTRE)
    // ============================================================================================================

    encodeBootSequenceOverlay(buf, typeface, config, accent)
    {
        const t = Math.max(0.0, Math.min(2.65, config.bootElapsedSec ?? 0.0));
        const prog01 = Math.min(1.0, t / 2.35);
        const fadeOut = (t > 2.25) ? Math.max(0.0, 1.0 - (t - 2.25) / 0.40) : 1.0;

        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 360.0, widthPx: 1280.0, heightPx: 720.0, cornerRadiusPx: 0.0,
            primaryColor: [0.018, 0.020, 0.028, 1.0], secondaryColor: [0.010, 0.012, 0.018, 1.0],
        });

        // Expanding glowing Automotive OS emblem rings
        const ringPulse = Math.min(1.0, t * 1.4);
        GaugeComponents.appendCircularArc(buf, {
            centerX: 640.0, centerY: 286.0, innerRadiusPx: 42.0 * ringPulse, outerRadiusPx: 48.0 * ringPulse,
            startAngleRad: (t * 2.2), sweepAngleRad: Math.PI * 1.45, roundCaps: true,
            haloRadiusPx: 14.0, startColor: accent, endColor: [0.36, 0.84, 1.0, fadeOut],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: 640.0, centerY: 286.0, innerRadiusPx: 24.0 * ringPulse, outerRadiusPx: 28.0 * ringPulse,
            startAngleRad: (-t * 2.8), sweepAngleRad: Math.PI * 1.2, roundCaps: true,
            startColor: [0.96, 0.98, 1.0, 0.9 * fadeOut], endColor: accent,
        });

        GaugeComponents.appendText(buf, typeface, "FRONTIER", 640.0, 384.0, 34.0, [0.96, 0.98, 1.0, fadeOut], "center", 0.5);
        GaugeComponents.appendText(buf, typeface, "ANDROID AUTOMOTIVE OS  |  CONTROLVEHICLE CORE 14", 640.0, 422.0, 12.0, [accent[0], accent[1], accent[2], 0.92 * fadeOut], "center", 0.3);

        // Animated progress bar
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 472.0, widthPx: 280.0, heightPx: 6.0, cornerRadiusPx: 3.0,
            primaryColor: [0.14, 0.16, 0.22, 0.9], secondaryColor: [0.14, 0.16, 0.22, 0.9],
        });
        const fillW = Math.max(12.0, 280.0 * prog01);
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 500.0 + 0.5 * fillW, centerY: 472.0, widthPx: fillW, heightPx: 6.0, cornerRadiusPx: 3.0,
            haloRadiusPx: 6.0, primaryColor: accent, secondaryColor: [0.40, 0.86, 1.0, fadeOut],
        });
        GaugeComponents.appendText(buf, typeface, "Initializing 3D Chassis Telemetry & Cockpit Slang Pipeline...", 640.0, 504.0, 11.5, [0.58, 0.65, 0.76, 0.85 * fadeOut], "center", 0.15);

        // Tap anywhere to skip boot
        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.SystemWakeFromScreensaver, 640.0, 360.0, 1280.0, 720.0);
    }

    encodeWallpaperLockScreen(buf, typeface, reading, config, accent)
    {
        const swipeOffY = -(Math.max(0.0, Math.min(1.0, config.lockSwipeProgress01 ?? 0.0)) * 720.0);
        const alphaScale = Math.max(0.1, 1.0 - (config.lockSwipeProgress01 ?? 0.0) * 0.85);

        GraphicalInterfaceWidgets.appendAuroraSilkWallpaper(buf, 0.0, swipeOffY, 1280.0, 720.0, accent, config.osWallpaperIndex ?? 0);

        // Top Lock Status & Padlock Emblem
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 68.0 + swipeOffY, widthPx: 22.0, heightPx: 18.0, cornerRadiusPx: 5.0,
            borderThicknessPx: 2.0, primaryColor: [0.1, 0.12, 0.16, 0.4], secondaryColor: [0.95, 0.97, 1.0, alphaScale],
        });
        GaugeComponents.appendCircularArc(buf, {
            centerX: 640.0, centerY: 59.0 + swipeOffY, innerRadiusPx: 5.5, outerRadiusPx: 7.5,
            startAngleRad: -Math.PI, sweepAngleRad: Math.PI, roundCaps: true,
            startColor: [0.95, 0.97, 1.0, alphaScale], endColor: [0.95, 0.97, 1.0, alphaScale],
        });

        // Large Centered Android 14 Lock Clock
        GaugeComponents.appendText(buf, typeface, "10:24", 640.0, 152.0 + swipeOffY, 84.0, [0.98, 0.99, 1.0, alphaScale], "center", 0.5);
        GaugeComponents.appendText(
            buf, typeface,
            `Mon, Nov 30  |  22 deg Clear  |  ${config.doorsLocked ? "Vehicle Locked" : "Vehicle Unlocked"}`,
            640.0, 218.0 + swipeOffY, 15.0, [0.80, 0.88, 0.98, 0.92 * alphaScale], "center", 0.2);

        // Synced Live Lock Screen Notification Cards
        const mask = config.unreadNotificationMask ?? 0x03;
        let cardY = 304.0 + swipeOffY;
        if ((mask & 0x01) !== 0)
        {
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: 640.0, centerY: cardY, widthPx: 520.0, heightPx: 74.0, cornerRadiusPx: 22.0,
                primaryTint: [0.10, 0.12, 0.17, 0.86 * alphaScale], secondaryTint: [0.08, 0.095, 0.14, 0.92 * alphaScale],
            });
            GraphicalInterfaceWidgets.appendMessengerBrandSymbol(buf, 418.0, cardY, 14.0, [0.0, 0.52, 1.0, alphaScale]);
            GaugeComponents.appendText(buf, typeface, "Messenger  |  Alamos Apartment", 452.0, cardY - 12.0, 13.5, [0.96, 0.98, 1.0, alphaScale], "left", 0.15);
            GaugeComponents.appendText(buf, typeface, "Door's unlocked, come right up as soon as you park!", 452.0, cardY + 12.0, 11.5, [0.72, 0.78, 0.88, 0.9 * alphaScale], "left", 0.1);
            cardY += 88.0;
        }
        if ((mask & 0x02) !== 0)
        {
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: 640.0, centerY: cardY, widthPx: 520.0, heightPx: 74.0, cornerRadiusPx: 22.0,
                primaryTint: [0.10, 0.12, 0.17, 0.86 * alphaScale], secondaryTint: [0.08, 0.095, 0.14, 0.92 * alphaScale],
            });
            GaugeComponents.appendRoundedPanel(buf, {
                centerX: 418.0, centerY: cardY, widthPx: 28.0, heightPx: 28.0, cornerRadiusPx: 14.0,
                primaryColor: [0.16, 0.82, 0.52, alphaScale], secondaryColor: [0.16, 0.82, 0.52, alphaScale],
            });
            GaugeComponents.appendText(
                buf, typeface, `Frontier Vehicle Telemetry  |  ${Math.round(reading.estimatedRangeKm ?? 390)} km Range`,
                452.0, cardY - 12.0, 13.5, [0.96, 0.98, 1.0, alphaScale], "left", 0.15);
            GaugeComponents.appendText(
                buf, typeface, `Tyres Nominal (2.5 bar)  |  Cabin ${config.driverCabinCelsius.toFixed(1)} deg C`,
                452.0, cardY + 12.0, 11.5, [0.72, 0.78, 0.88, 0.9 * alphaScale], "left", 0.1);
        }

        // Swipe-Up Unlock Capsule & Bottom Gesture Handle
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SystemUnlockScreen, {
            centerX: 640.0, centerY: 626.0 + swipeOffY, widthPx: 264.0, heightPx: 46.0,
            labelText: "^  Swipe up or tap to unlock", filledPrimary: true,
            hoveredFocus: config.hoveredCommand === HmiCommand.SystemUnlockScreen,
            accentTint: accent, textScalePx: 13.0,
        });
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 688.0 + swipeOffY, widthPx: 180.0, heightPx: 5.5, cornerRadiusPx: 2.75,
            primaryColor: [0.95, 0.97, 1.0, 0.75 * alphaScale], secondaryColor: [0.95, 0.97, 1.0, 0.75 * alphaScale],
        });
    }

    encodeScreensaverOverlay(buf, typeface, reading, config, accent)
    {
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 360.0, widthPx: 1280.0, heightPx: 720.0, cornerRadiusPx: 0.0,
            primaryColor: [0.006, 0.008, 0.012, 1.0], secondaryColor: [0.004, 0.005, 0.008, 1.0],
        });
        GaugeComponents.appendStudioMeshViewport(buf, 640.0, 390.0, 1080.0, 440.0, 0.0, true, 0.0);

        GaugeComponents.appendText(buf, typeface, "10:24", 640.0, 112.0, 62.0, [0.84, 0.88, 0.96, 0.72], "center", 0.4);
        GaugeComponents.appendText(
            buf, typeface,
            `Ambient OLED Standby  |  ${Math.round(reading.estimatedRangeKm ?? 390)} km Range  |  ${config.doorsLocked ? "Locked" : "Unlocked"}`,
            640.0, 166.0, 13.0, [accent[0], accent[1], accent[2], 0.76], "center", 0.2);

        GaugeComponents.appendText(buf, typeface, "Touch anywhere to wake", 640.0, 656.0, 13.0, [0.64, 0.72, 0.84, 0.65], "center", 0.2);
        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.SystemWakeFromScreensaver, 640.0, 360.0, 1280.0, 720.0);
    }

    encodeControlCentreShade(buf, typeface, reading, config, accent)
    {
        const s = Math.max(0.0, Math.min(1.0, config.controlCentreSlide01 ?? 1.0));
        const shiftY = -(1.0 - s) * 620.0;

        // Dimmed backdrop behind Control Centre (tap outside to close)
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 360.0, widthPx: 1280.0, heightPx: 720.0, cornerRadiusPx: 0.0,
            primaryColor: [0.01, 0.014, 0.022, 0.68 * s], secondaryColor: [0.01, 0.014, 0.022, 0.68 * s],
        });
        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.SystemCloseControlCentre, 640.0, 650.0, 1280.0, 140.0);

        // Main Frosted Control Centre Sheet
        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 640.0, centerY: 304.0 + shiftY, widthPx: 1216.0, heightPx: 572.0, cornerRadiusPx: 30.0,
            outlineThicknessPx: 1.2,
            primaryTint: [0.075, 0.088, 0.124, 0.96], secondaryTint: [0.052, 0.062, 0.090, 0.98],
        });

        GaugeComponents.appendText(buf, typeface, "10:24  |  Mon, Nov 30", 72.0, 64.0 + shiftY, 17.5, [0.96, 0.98, 1.0, 1.0], "left", 0.2);
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SystemOpenOsSettings, {
            centerX: 936.0, centerY: 64.0 + shiftY, widthPx: 146.0, heightPx: 34.0,
            labelText: "OS Settings", accentTint: accent, textScalePx: 12.0,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SystemCloseControlCentre, {
            centerX: 1106.0, centerY: 64.0 + shiftY, widthPx: 132.0, heightPx: 34.0,
            labelText: "Close ^", filledPrimary: true, accentTint: accent, textScalePx: 12.0,
        });

        // Left Panel: Brightness & Media Volume Sliders + 6 Android Quick Tiles
        appendRowSettingContainer(buf, typeface, 344.0, 140.0 + shiftY, 560.0, 70.0, "Display Brightness", `${Math.round((config.osBrightness01 ?? 0.94) * 100)}%`);
        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.SystemSliderBrightness, 464.0, 140.0 + shiftY, 270.0, 44.0);
        GraphicalInterfaceWidgets.appendContinuousSlider(buf, {
            centerX: 464.0, centerY: 140.0 + shiftY, trackWidthPx: 256.0,
            normalizedFraction01: config.osBrightness01 ?? 0.94, activeTrackTint: [1.0, 0.84, 0.36, 1.0],
        });

        appendRowSettingContainer(buf, typeface, 344.0, 224.0 + shiftY, 560.0, 70.0, "Media & Cabin Audio", `${Math.round((config.osMediaVolume01 ?? 0.74) * 100)}%`);
        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.SystemSliderMediaVol, 464.0, 224.0 + shiftY, 270.0, 44.0);
        GraphicalInterfaceWidgets.appendContinuousSlider(buf, {
            centerX: 464.0, centerY: 224.0 + shiftY, trackWidthPx: 256.0,
            normalizedFraction01: config.osMediaVolume01 ?? 0.74, activeTrackTint: accent,
        });

        const tiles = [
            { cmd: HmiCommand.SystemToggleWifi,        lbl: config.osWifiEnabled ? "Wi-Fi: Frontier 5G" : "Wi-Fi: Off",   on: config.osWifiEnabled },
            { cmd: HmiCommand.SystemToggleBluetooth,   lbl: config.osBluetoothEnabled ? "Bluetooth: Connected" : "BT Off", on: config.osBluetoothEnabled },
            { cmd: HmiCommand.CycleHeadlampMode,       lbl: ["Lights: Off", "Lights: Low", "Lights: Matrix", "Lights: Laser"][(config.headlampMode ?? 2) % 4], on: (config.headlampMode ?? 2) > 0 },
            { cmd: HmiCommand.SensorsToggleLocks,      lbl: config.doorsLocked ? "Doors: Locked" : "Doors: Unlocked",    on: !config.doorsLocked },
            { cmd: HmiCommand.SystemTriggerScreensaver,lbl: "Sleep / Screensaver",                                        on: false },
            { cmd: HmiCommand.SystemLockScreenNow,     lbl: "Lock Screen",                                                on: false },
        ];
        for (let i = 0; i < tiles.length; i++)
        {
            const col = i % 2;
            const row = Math.floor(i / 2);
            const t = tiles[i];
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, t.cmd, {
                centerX: 200.0 + col * 288.0, centerY: 312.0 + row * 68.0 + shiftY,
                widthPx: 272.0, heightPx: 54.0, labelText: t.lbl,
                filledPrimary: t.on, accentTint: accent, textScalePx: 13.0,
            });
        }

        // Right Panel: Now Playing + Live Notifications
        const trk = kAudioPlaylist[(config.mediaTrackIndex ?? 0) % kAudioPlaylist.length];
        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 932.0, centerY: 176.0 + shiftY, widthPx: 556.0, heightPx: 142.0, cornerRadiusPx: 24.0,
            primaryTint: [0.11, 0.13, 0.18, 0.96], secondaryTint: [0.08, 0.095, 0.14, 0.96], elevatedShadow: false,
        });
        GaugeComponents.appendText(buf, typeface, `${trk.title}  -  ${trk.artist}`, 682.0, 140.0 + shiftY, 15.0, [0.97, 0.98, 1.0, 1.0], "left", 0.2);
        GraphicalInterfaceWidgets.appendSymmetricSoundwaveStrip(buf, 830.0, 196.0 + shiftY, 290.0, 36.0, reading.elapsedSeconds ?? 0.0, config.mediaPlaying && !config.mediaMuted, accent);
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.MediaPlayPause, {
            centerX: 1054.0, centerY: 196.0 + shiftY, widthPx: 94.0, heightPx: 38.0,
            labelText: config.mediaPlaying ? "Pause" : "Play", filledPrimary: true, accentTint: accent, textScalePx: 12.5,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.MediaNextTrack, {
            centerX: 1152.0, centerY: 196.0 + shiftY, widthPx: 72.0, heightPx: 38.0,
            labelText: ">|", accentTint: accent, textScalePx: 13.0,
        });

        // Notifications Stack
        GaugeComponents.appendText(buf, typeface, "Notifications", 666.0, 274.0 + shiftY, 14.0, [0.76, 0.82, 0.92, 0.92], "left", 0.15);
        const mask = config.unreadNotificationMask ?? 0x03;
        let ny = 338.0 + shiftY;
        if ((mask & 0x01) !== 0)
        {
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: 932.0, centerY: ny, widthPx: 556.0, heightPx: 82.0, cornerRadiusPx: 22.0,
                primaryTint: [0.11, 0.13, 0.18, 0.95], secondaryTint: [0.09, 0.105, 0.145, 0.95], elevatedShadow: false,
            });
            GraphicalInterfaceWidgets.appendMessengerBrandSymbol(buf, 696.0, ny, 14.0, [0.0, 0.52, 1.0, 1.0]);
            GaugeComponents.appendText(buf, typeface, "Messenger: Alamos Apartment", 728.0, ny - 12.0, 13.5, [0.96, 0.98, 1.0, 1.0], "left", 0.15);
            GaugeComponents.appendText(buf, typeface, "Door's unlocked, come right up as soon as you park!", 728.0, ny + 12.0, 11.2, [0.70, 0.76, 0.86, 0.9], "left", 0.1);
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SystemDismissNotif0, {
                centerX: 1164.0, centerY: ny, widthPx: 68.0, heightPx: 32.0, labelText: "Clear", accentTint: accent, textScalePx: 11.0,
            });
            ny += 96.0;
        }
        if ((mask & 0x02) !== 0)
        {
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: 932.0, centerY: ny, widthPx: 556.0, heightPx: 82.0, cornerRadiusPx: 22.0,
                primaryTint: [0.11, 0.13, 0.18, 0.95], secondaryTint: [0.09, 0.105, 0.145, 0.95], elevatedShadow: false,
            });
            GaugeComponents.appendText(buf, typeface, "Vehicle Status: Paint & Firmware Ready", 682.0, ny - 12.0, 13.5, [0.96, 0.98, 1.0, 1.0], "left", 0.15);
            GaugeComponents.appendText(buf, typeface, "All 4 TPMS sensors calibrated  |  800V Pack Ready", 682.0, ny + 12.0, 11.2, [0.70, 0.76, 0.86, 0.9], "left", 0.1);
            GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SystemDismissNotif1, {
                centerX: 1164.0, centerY: ny, widthPx: 68.0, heightPx: 32.0, labelText: "Clear", accentTint: accent, textScalePx: 11.0,
            });
        }
        if (mask === 0)
        {
            GaugeComponents.appendText(buf, typeface, "No unread notifications", 932.0, 360.0 + shiftY, 13.5, [0.58, 0.64, 0.74, 0.85], "center", 0.15);
        }

        // Bottom Shade Handle Pill
        GaugeComponents.appendRoundedPanel(buf, {
            centerX: 640.0, centerY: 570.0 + shiftY, widthPx: 110.0, heightPx: 5.0, cornerRadiusPx: 2.5,
            primaryColor: [0.78, 0.84, 0.94, 0.65], secondaryColor: [0.78, 0.84, 0.94, 0.65],
        });
    }

    // ============================================================================================================
    //                        SPECIALIZED CAR CONFIGURATOR APPS & ANDROID OS SETTINGS
    // ============================================================================================================

    encodeVehicleSensorsPage(buf, typeface, reading, config, accent)
    {
        GraphicalInterfaceWidgets.appendApplicationTopBar(
            buf, this.hitRegions, typeface, 28.0, 48.0, 1224.0,
            "Sensors, Doors & X-Ray Telemetry", "Ultrasonic Parktronic, door/latch locks, axle steering & cutaway scanline",
            config.hoveredCommand === HmiCommand.AndroidNavigateBack, HmiCommand.AndroidNavigateBack, accent);

        // Left Column: Door/Hood/Trunk Locks + X-Ray Scanline + Steer Controls
        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 214.0, centerY: 376.0, widthPx: 372.0, heightPx: 544.0, cornerRadiusPx: 26.0,
            primaryTint: [0.086, 0.100, 0.138, 0.98], secondaryTint: [0.064, 0.074, 0.102, 0.98],
        });

        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SensorsToggleLocks, {
            centerX: 214.0, centerY: 146.0, widthPx: 324.0, heightPx: 46.0,
            labelText: config.doorsLocked ? "Central Locks: LOCKED" : "Central Locks: UNLOCKED",
            filledPrimary: !config.doorsLocked, accentTint: accent, textScalePx: 13.5,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SensorsToggleHood, {
            centerX: 130.0, centerY: 206.0, widthPx: 156.0, heightPx: 42.0,
            labelText: config.hoodOpen ? "Frunk: Open" : "Frunk: Closed",
            selectedActive: config.hoodOpen, accentTint: accent, textScalePx: 12.5,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SensorsToggleTrunk, {
            centerX: 298.0, centerY: 206.0, widthPx: 156.0, heightPx: 42.0,
            labelText: config.tailgateOpen ? "Tailgate: Open" : "Tailgate: Closed",
            selectedActive: config.tailgateOpen, accentTint: accent, textScalePx: 12.5,
        });

        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SensorsToggleXrayScanline, {
            centerX: 214.0, centerY: 266.0, widthPx: 324.0, heightPx: 44.0,
            labelText: config.sensorXrayActive ? "X-Ray Cutaway Scanline: ACTIVE" : "Enable X-Ray Cutaway Scanline",
            filledPrimary: config.sensorXrayActive, accentTint: [0.24, 0.84, 1.0, 1.0], textScalePx: 13.0,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SensorsToggleOverheadCam, {
            centerX: 214.0, centerY: 322.0, widthPx: 324.0, heightPx: 40.0,
            labelText: config.sensorOverheadMode ? "View: Overhead Radar" : "View: 3/4 Sensor Stage",
            selectedActive: config.sensorOverheadMode, accentTint: accent, textScalePx: 12.5,
        });

        // Front & Rear Wheel Steering Sliders (physically turns 3D wheels on ControlVehicle!)
        GaugeComponents.appendText(
            buf, typeface, `Front Axle Steer: ${Math.round(config.studioFrontSteerDegrees ?? 0)} deg`,
            54.0, 380.0, 13.0, [0.94, 0.96, 1.0, 0.96], "left", 0.15);
        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.SensorsSliderFrontSteer, 214.0, 412.0, 324.0, 40.0);
        GraphicalInterfaceWidgets.appendContinuousSlider(buf, {
            centerX: 214.0, centerY: 412.0, trackWidthPx: 312.0,
            normalizedFraction01: ((config.studioFrontSteerDegrees ?? 0.0) + 32.0) / 64.0,
            activeTrackTint: accent,
        });

        GaugeComponents.appendText(
            buf, typeface, `Rear-Wheel Steer: ${Math.round(config.studioRearSteerDegrees ?? 0)} deg`,
            54.0, 456.0, 13.0, [0.94, 0.96, 1.0, 0.96], "left", 0.15);
        GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, HmiCommand.SensorsSliderRearSteer, 214.0, 488.0, 324.0, 40.0);
        GraphicalInterfaceWidgets.appendContinuousSlider(buf, {
            centerX: 214.0, centerY: 488.0, trackWidthPx: 312.0,
            normalizedFraction01: ((config.studioRearSteerDegrees ?? 0.0) + 12.0) / 24.0,
            activeTrackTint: [0.34, 0.88, 1.0, 1.0],
        });

        const alertModes = ["Park Alert: Quiet", "Park Alert: Balanced", "Park Alert: Sensitive"];
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SensorsCycleParkAlert, {
            centerX: 214.0, centerY: 558.0, widthPx: 324.0, heightPx: 42.0,
            labelText: alertModes[(config.parkAlertSensitivity ?? 1) % 3],
            accentTint: accent, textScalePx: 12.5,
        });
        GaugeComponents.appendText(
            buf, typeface, `Pitch ${(reading.pitchDegrees ?? 0.4).toFixed(1)} deg   |   Roll ${(reading.rollDegrees ?? -0.2).toFixed(1)} deg`,
            214.0, 614.0, 12.5, [0.68, 0.76, 0.86, 0.92], "center", 0.15);

        // Right 3D ControlVehicle Sensor & Ultrasonic Viewport
        GaugeComponents.appendStudioMeshViewport(buf, 834.0, 322.0, 836.0, 436.0, 26.0, false, 0.14);
        GaugeComponents.appendText(
            buf, typeface, "3D ControlVehicle Ultrasonic Envelope  |  Drag 360 deg",
            442.0, 128.0, 13.0, [0.92, 0.95, 1.0, 0.92], "left", 0.2);

        // Bottom Telemetry Summary Strip
        appendRowSettingContainer(buf, typeface, 834.0, 598.0, 836.0, 96.0, "Active ADAS & Ultrasonic Ring", "12 Ultrasonic Sonars + 4 Corner Radar + 360 Surround LiDAR Online");
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.LaunchTyreDiagnosticsApp, {
            centerX: 1126.0, centerY: 598.0, widthPx: 212.0, heightPx: 42.0,
            labelText: "Open Tyre TPMS ->", filledPrimary: true, accentTint: accent, textScalePx: 12.5,
        });
    }

    encodeTyreDiagnosticsPage(buf, typeface, reading, config, accent)
    {
        GraphicalInterfaceWidgets.appendApplicationTopBar(
            buf, this.hitRegions, typeface, 28.0, 48.0, 1224.0,
            "Tyre Condition & TPMS Diagnostics", "Top-down 3D ControlVehicle wheel telemetry, carcass temp & tread depth",
            config.hoveredCommand === HmiCommand.AndroidNavigateBack, HmiCommand.AndroidNavigateBack, accent);

        // Center Top-Down 3D ControlVehicle Stage
        GaugeComponents.appendStudioMeshViewport(buf, 640.0, 336.0, 560.0, 440.0, 28.0, false, 0.12);

        const corners = [
            { idx: 0, cmd: HmiCommand.TyreSelectFL, title: "Front Left",  cx: 186.0, cy: 222.0 },
            { idx: 1, cmd: HmiCommand.TyreSelectFR, title: "Front Right", cx: 1094.0, cy: 222.0 },
            { idx: 2, cmd: HmiCommand.TyreSelectRL, title: "Rear Left",   cx: 186.0, cy: 452.0 },
            { idx: 3, cmd: HmiCommand.TyreSelectRR, title: "Rear Right",  cx: 1094.0, cy: 452.0 },
        ];
        const selIdx = (config.selectedTyreIndex ?? 0) % 4;
        for (const c of corners)
        {
            const sel = selIdx === c.idx;
            const bar = (config.tyrePressuresBar?.[c.idx] ?? 2.5);
            const psi = Math.round(bar * 14.5038);
            const tmp = Math.round(config.tyreTempsC?.[c.idx] ?? 40);
            const trd = (config.tyreTreadMm?.[c.idx] ?? 6.6).toFixed(1);
            const warn = bar < 2.1 || bar > 2.9;

            GraphicalInterfaceWidgets.registerInteractiveZone(this.hitRegions, c.cmd, c.cx, c.cy, 308.0, 200.0);
            GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
                centerX: c.cx, centerY: c.cy, widthPx: 308.0, heightPx: 200.0, cornerRadiusPx: 24.0,
                outlineThicknessPx: sel ? 2.2 : 0.0,
                primaryTint: sel ? [0.14, 0.18, 0.25, 0.98] : [0.09, 0.105, 0.145, 0.96],
                secondaryTint: sel ? (warn ? [1.0, 0.38, 0.20, 1.0] : accent) : [0.075, 0.09, 0.125, 0.96],
            });
            GaugeComponents.appendText(buf, typeface, c.title, c.cx - 126.0, c.cy - 68.0, 15.0, [0.96, 0.98, 1.0, 1.0], "left", 0.2);
            GaugeComponents.appendText(
                buf, typeface, `${bar.toFixed(1)} bar`,
                c.cx - 126.0, c.cy - 20.0, 32.0, warn ? [1.0, 0.44, 0.24, 1.0] : accent, "left", 0.3);
            GaugeComponents.appendText(
                buf, typeface, `${psi} PSI   |   ${tmp} deg C`,
                c.cx - 126.0, c.cy + 26.0, 13.5, [0.80, 0.86, 0.94, 0.94], "left", 0.15);
            GaugeComponents.appendText(
                buf, typeface, `Tread ${trd} mm  |  ${warn ? "Check Pressure" : "Grip Optimal"}`,
                c.cx - 126.0, c.cy + 62.0, 12.0, warn ? [1.0, 0.56, 0.32, 1.0] : [0.36, 0.92, 0.66, 0.95], "left", 0.15);
        }

        // Bottom TPMS Pressure Adjustment & Calibration Dock
        const selTitle = corners[selIdx].title;
        GraphicalInterfaceWidgets.appendSurfaceContainer(buf, {
            centerX: 640.0, centerY: 604.0, widthPx: 1216.0, heightPx: 76.0, cornerRadiusPx: 24.0,
            primaryTint: [0.092, 0.108, 0.146, 0.98], secondaryTint: [0.068, 0.080, 0.112, 0.98],
        });
        GaugeComponents.appendText(
            buf, typeface, `Selected Corner: ${selTitle} (${config.tyrePressuresBar[selIdx].toFixed(1)} bar)`,
            64.0, 604.0, 14.5, [0.96, 0.98, 1.0, 1.0], "left", 0.2);
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.TyreAdjustPressureDown, {
            centerX: 688.0, centerY: 604.0, widthPx: 148.0, heightPx: 42.0,
            labelText: "- 0.1 bar", accentTint: accent, textScalePx: 13.0,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.TyreAdjustPressureUp, {
            centerX: 856.0, centerY: 604.0, widthPx: 148.0, heightPx: 42.0,
            labelText: "+ 0.1 bar", accentTint: accent, textScalePx: 13.0,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.TyreResetCalibration, {
            centerX: 1086.0, centerY: 604.0, widthPx: 236.0, heightPx: 42.0,
            labelText: "Calibrate All TPMS", filledPrimary: true, accentTint: accent, textScalePx: 13.0,
        });
    }

    encodeOsSettingsPage(buf, typeface, config, accent)
    {
        GraphicalInterfaceWidgets.appendApplicationTopBar(
            buf, this.hitRegions, typeface, 28.0, 48.0, 1224.0,
            "Android OS Settings", "Animations, micro-interactions, wallpapers, screensaver & boot sequence",
            config.hoveredCommand === HmiCommand.AndroidNavigateBack, HmiCommand.AndroidNavigateBack, accent);

        const animLabels = ["Off (Instant)", "1.0x Normal", "1.6x Snappy", "0.6x Cinematic"];
        appendRowSettingContainer(buf, typeface, 640.0, 152.0, 1224.0, 82.0, "Window & Transition Animation Scale", "Controls spring velocity for Control Centre, Home pages & Paint wave");
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SystemCycleAnimSpeed, {
            centerX: 1086.0, centerY: 152.0, widthPx: 260.0, heightPx: 44.0,
            labelText: animLabels[(config.osAnimSpeedMode ?? 1) % 4],
            filledPrimary: true, accentTint: accent, textScalePx: 13.5,
        });

        appendRowSettingContainer(buf, typeface, 640.0, 248.0, 1224.0, 82.0, "Micro-Animations & Spring Physics", "Interactive capsule overshoot, icon hover scale & soundwave ripple");
        GraphicalInterfaceWidgets.appendToggleSwitch(buf, this.hitRegions, HmiCommand.SystemToggleMicroAnim, {
            centerX: 1176.0, centerY: 248.0,
            engagedActive: config.osMicroAnimEnabled !== false,
            hoveredFocus: config.hoveredCommand === HmiCommand.SystemToggleMicroAnim,
            activeTrackTint: accent,
        });

        const wallNames = ["Aurora Obsidian", "Cobalt Silk", "Ember Sunset", "Emerald Slate"];
        appendRowSettingContainer(buf, typeface, 640.0, 344.0, 1224.0, 82.0, "Lock Screen & Home Wallpaper", "Applies across Lock Screen, Home Hero Stage & App Drawer");
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SystemCycleWallpaper, {
            centerX: 1086.0, centerY: 344.0, widthPx: 260.0, heightPx: 44.0,
            labelText: wallNames[(config.osWallpaperIndex ?? 0) % 4],
            selectedActive: true, accentTint: accent, textScalePx: 13.5,
        });

        const saverLabels = ["Never", "30 Seconds", "2 Minutes"];
        appendRowSettingContainer(buf, typeface, 640.0, 440.0, 1224.0, 82.0, "Ambient OLED Screensaver Timeout", "Enters low-power 3D overhead silhouette mode after inactivity");
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SystemCycleScreensaverTime, {
            centerX: 1086.0, centerY: 440.0, widthPx: 260.0, heightPx: 44.0,
            labelText: saverLabels[(config.osScreensaverTimeoutMode ?? 1) % 3],
            selectedActive: (config.osScreensaverTimeoutMode ?? 1) > 0, accentTint: accent, textScalePx: 13.5,
        });

        // Quick Lifecycle Action Buttons
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SystemTriggerScreensaver, {
            centerX: 232.0, centerY: 560.0, widthPx: 360.0, heightPx: 50.0,
            labelText: "Start Screensaver Now", accentTint: accent, textScalePx: 14.0,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SystemLockScreenNow, {
            centerX: 640.0, centerY: 560.0, widthPx: 360.0, heightPx: 50.0,
            labelText: "Show Wallpaper Lock Screen", accentTint: accent, textScalePx: 14.0,
        });
        GraphicalInterfaceWidgets.appendCommandCapsule(buf, this.hitRegions, typeface, HmiCommand.SystemReplayBoot, {
            centerX: 1048.0, centerY: 560.0, widthPx: 360.0, heightPx: 50.0,
            labelText: "Replay OS Boot Sequence", filledPrimary: true, accentTint: accent, textScalePx: 14.0,
        });
    }
}
