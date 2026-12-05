# 🧩 `Engine/Components/Instrumentation/`

> **TL;DR**: Modular, zero-pixel-loop C++20 primitive & widget encoders emitting contiguous `96 B` `InstrumentPrimitiveEntry` buffers for GPU vertex-dilated SDF & TrueType SDF rasterization (`13` header/source files).

---

## Units

| Unit | Responsibility |
| :--- | :--- |
| `InstrumentPrimitiveBuffer` | `96 B` GPU instance layout (`static_assert`), scissor clip stack, procedural `512x512` geometric SDF typeface sheet (`InitializeGeometricTypeface`), and zero-dependency C++20 TrueType (`.ttf`) `1024x1024` signed-distance font loader (`LoadTrueTypeFile`, `LoadTrueTypeMemory`) |
| `InstrumentSpringMotion` | Sub-stepped 2nd-order spring-damper solver (`Position` + `Velocity` for needle trails) and `PeakHoldIndicator` |
| `ModularGaugeComponents` | Reusable low-level SDF primitives: `RoundedPanel`, `OrientedBar`, `RadialArc`, `PolarTickRing`, `TaperedNeedle`, `ChevronSignal`, `QuadraticBezier`, `CharacterRun`, `RollingSpeedReadout`, `SegmentedMeter`, `CollimatedReticle`, `OscilloscopeStrip`, `AuxiliaryCameraRegion`, `ChassisThermalZone`, `InteractiveTouchTile`, and `ComplicationMotif` |
| `ReusableClusterWidgets` | Composable high-level C++20 automotive UI widgets: `ConcentricSportDial`, `CurvedFlankGauge`, `CurvedSegmentArc`, `SegmentedLevelBar`, `LateralLoadTarget`, `VerticalIndicatorColumn`, `CurvedRibbonTachometer`, `EllipticalProfileSelector`, `OctagonalGearReadout`, `HorologicalMedallion`, `NeonRadarDial`, `CurvedGearArc`, `LinearGearRow`, `DirectionalHeaderStrip`, `IsoTelltaleStrip`, `BrushedCentralTachometer`, `ConcentricWingGauge`, `FuelDispenserIcon`, `CoolantThermometerIcon`, and `OilTemperatureIcon` |
| `GraphicalInterfaceWidgets` | Domain-agnostic Material 3 / Android 14 UI widget & vector illustration toolkit usable across any application: `SurfaceContainer`, `CommandCapsule`, `FilterChip`, `ToggleSwitch`, `ContinuousSlider`, `SearchFieldCapsule`, `TopStatusHeaderBar`, `BottomNavigationDockBar` (`◁ Back` / `○ Home` / `▢ Recents`), `SquircleApplicationIcon` (16 vector icon motifs), `VehicleLightingIllustration`, `VehicleSuspensionIllustration`, `CabinSeatingIllustration`, and `EditorialCoverIllustration` |
| `WindshieldOpticalHudEncoder` | Surface 1 (`1024x512`): Panoramic interactive AR HUD projecting 3D road carpets, curved Fuel Station routes, `75m` lead-vehicle radar locks, oncoming-lane collision shields, Bio-LiDAR animal crossing trackers, and interactive Low/Out-of-Fuel HUD touch actions |
| `InstrumentClusterEncoder` | Surface 2 (`1280x480`): Modular digital cluster (defaulting to `0` speed/RPM and `Neutral` `N` on startup) composing `ReusableClusterWidgets` across 5 live-switchable themes: `SportChronoGForce`, `ApexHockeyRibbon`, `LuxuryFiligreeMedallion`, `CobaltDualDialShowcase`, and `GrandTourerQuadWing` |
| `CenterConsoleHmiEncoder` | Surface 3 (`1280x720`): Full-bleed Android 14 / Material You Tablet OS built atop `GraphicalInterfaceWidgets` with TrueType `Poppins` typography, Home widgets & 12-app squircle launcher, `Car Settings` (`Lights & ambient`, `Air suspension`, `Seats & cabin`), `Discover` feed & magazine reader, `Play Store` with live download progress, playable `Apex GT Rush` 3-lane arcade racer, `Recent Applications` multitasking switcher, `Maps`, `Performance`, `Climate`, `Cameras`, `Bluetooth Music & Radio`, `Themes`, and `Files` |
| `DashboardWidgetOverlayEncoder` | Surface 4 (`1920x1080`): Switchable on-screen Watch-Ultra circular complications (`FuelLiquid`, `LidarRadar`, `ThermalTick`, `V2xChat`, `CompassEta`, `BoostPsi`, `SosOctagon`), dark-glass Bento telemetry cards (`FuelForecast`, `TractionRisk`, `BrakeReaction`, `RegenRecovery`, `PowertrainState`), and `1.0–5.0s` spring-animated auto-destroying dashboard popups |
