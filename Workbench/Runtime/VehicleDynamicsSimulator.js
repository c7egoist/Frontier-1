/*============================================================================================================================================
                                                VEHICLEDYNAMICSSIMULATOR.JS
============================================================================================================================================*/
// 🧩 Proving-Ground telemetry lap, 3D AR world entities (Fuel Oasis, 75m Lead Car, Oncoming Car, Crossing Stag) & 3D HUD/HMI ray solver

function vecAdd(a, b) { return [a[0] + b[0], a[1] + b[1], a[2] + b[2]]; }
function vecSub(a, b) { return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]; }
function vecScale(a, s) { return [a[0] * s, a[1] * s, a[2] * s]; }
function vecDot(a, b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
function vecCross(a, b)
{
    return [
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    ];
}
function vecNormalize(v)
{
    const l = Math.hypot(v[0], v[1], v[2]) || 1.0;
    return [v[0] / l, v[1] / l, v[2] / l];
}
function rotateYawZ(v, yaw)
{
    const c = Math.cos(yaw), s = Math.sin(yaw);
    return [v[0] * c - v[1] * s, v[0] * s + v[1] * c, v[2]];
}
function worldToVehicleLocal(worldPt, vehOrigin, vehYaw)
{
    const dx = worldPt[0] - vehOrigin[0];
    const dy = worldPt[1] - vehOrigin[1];
    const dz = worldPt[2] - vehOrigin[2];
    const c = Math.cos(-vehYaw), s = Math.sin(-vehYaw);
    return [dx * c - dy * s, dx * s + dy * c, dz];
}

// Exact ControlVehicle 3D Cockpit Display Coordinates (matches CockpitSurfaceRegister.cpp 1:1)
export const ControlVehicleSurfaces = [
    {
        slot: "windshieldHud",
        localCenter: [0.97, 0.34, 1.355],
        localRight:  [0.0, -1.0, 0.0],
        localUp:     [-0.55470, 0.0, 0.83205],
        halfSizeMeters: [0.27, 0.125], // Panoramic 0.54m x 0.25m AR Combiner
        collimated: true,
        focalDistanceMeters: 2.40,
        virtualScale: 2.45,
        luminanceGain: 1.38,
        glassTintOpacity: 0.22,
        interactiveTouch: true,
    },
    {
        slot: "instrumentCluster",
        localCenter: [0.72, 0.34, 1.155],
        localRight:  [0.0, -1.0, 0.0],
        localUp:     [0.20791, 0.0, 0.97815],
        halfSizeMeters: [0.18, 0.0675],
        collimated: false,
        focalDistanceMeters: 0.0,
        virtualScale: 1.0,
        luminanceGain: 1.10,
        glassTintOpacity: 0.08,
        interactiveTouch: false,
    },
    {
        slot: "centerConsoleHmi",
        localCenter: [0.65, -0.07, 1.115],
        localRight:  [-0.34202, -0.93969, 0.0],
        localUp:     [0.13156, -0.04788, 0.99015],
        halfSizeMeters: [0.185, 0.105],
        collimated: false,
        focalDistanceMeters: 0.0,
        virtualScale: 1.0,
        luminanceGain: 1.08,
        glassTintOpacity: 0.06,
        interactiveTouch: true,
    },
    {
        slot: "dashboardWidgets",
        localCenter: [0.665, -0.465, 1.172],
        localRight:  [-0.42262, -0.90631, 0.0],
        localUp:     [0.12689, -0.05917, 0.99015],
        halfSizeMeters: [0.175, 0.098],
        collimated: false,
        focalDistanceMeters: 0.0,
        virtualScale: 1.0,
        luminanceGain: 1.12,
        glassTintOpacity: 0.05,
        interactiveTouch: true,
    },
];

export const DriverEyeLocal  = [-0.18, 0.34, 1.40];
export const DriverLookLocal = [ 1.80, 0.14, 1.24];

export function buildWorldSurfaceDescriptors(vehicleOrigin, vehicleYaw)
{
    const driverWorldEye = vecAdd(vehicleOrigin, rotateYawZ(DriverEyeLocal, vehicleYaw));
    return ControlVehicleSurfaces.map(spec => {
        const wCenter = vecAdd(vehicleOrigin, rotateYawZ(spec.localCenter, vehicleYaw));
        const wRight  = vecNormalize(rotateYawZ(spec.localRight, vehicleYaw));
        const wUp     = vecNormalize(rotateYawZ(spec.localUp, vehicleYaw));
        const wNormal = vecNormalize(vecCross(wRight, wUp));

        let vOrigin = wCenter, vRight = wRight, vUp = wUp, vNormal = wNormal;
        let vHalf   = spec.halfSizeMeters;

        if (spec.collimated)
        {
            const sight = vecNormalize(vecSub(wCenter, driverWorldEye));
            vOrigin = vecAdd(driverWorldEye, vecScale(sight, spec.focalDistanceMeters));
            vNormal = sight;
            vRight  = vecNormalize(vecCross(sight, [0, 0, 1]));
            vUp     = vecNormalize(vecCross(vRight, sight));
            vHalf   = [spec.halfSizeMeters[0] * spec.virtualScale, spec.halfSizeMeters[1] * spec.virtualScale];
        }

        return {
            ...spec,
            worldCenter: wCenter,
            worldRight:  wRight,
            worldUp:     wUp,
            worldNormal: wNormal,
            virtualOrigin: vOrigin,
            virtualRight:  vRight,
            virtualUp:     vUp,
            virtualNormal: vNormal,
            virtualHalfMeters: vHalf,
        };
    });
}

// Tests BOTH 3D Center-Console HMI Tablet AND 3D Collimated Interactive Windshield HUD!
export function intersectRayWithCockpitSurfaces(rayOrigin, rayDir, worldSurfaces)
{
    const dir = vecNormalize(rayDir);
    let best = null;
    for (const s of worldSurfaces)
    {
        if (!s.interactiveTouch) continue;
        const denom = vecDot(dir, s.worldNormal);
        if (Math.abs(denom) < 1.0e-5) continue;
        const t = vecDot(vecSub(s.worldCenter, rayOrigin), s.worldNormal) / denom;
        if (t <= 0.01 || (best && t >= best.t)) continue;

        const hitPt = vecAdd(rayOrigin, vecScale(dir, t));
        const rel   = vecSub(hitPt, s.worldCenter);
        const lx    = vecDot(rel, s.worldRight);
        const ly    = vecDot(rel, s.worldUp);
        if (Math.abs(lx) > s.halfSizeMeters[0] || Math.abs(ly) > s.halfSizeMeters[1]) continue;

        let u = lx / (2.0 * s.halfSizeMeters[0]) + 0.5;
        let v = 0.5 - ly / (2.0 * s.halfSizeMeters[1]);

        if (s.collimated)
        {
            const vDenom = vecDot(dir, s.virtualNormal);
            if (Math.abs(vDenom) < 1.0e-5) continue;
            const vt = vecDot(vecSub(s.virtualOrigin, rayOrigin), s.virtualNormal) / vDenom;
            if (vt <= 0.0) continue;
            const vPt  = vecAdd(rayOrigin, vecScale(dir, vt));
            const vRel = vecSub(vPt, s.virtualOrigin);
            u = vecDot(vRel, s.virtualRight) / (2.0 * s.virtualHalfMeters[0]) + 0.5;
            v = 0.5 - vecDot(vRel, s.virtualUp) / (2.0 * s.virtualHalfMeters[1]);
            if (u < 0.0 || u > 1.0 || v < 0.0 || v > 1.0) continue;
        }

        best = { slot: s.slot, u, v, t };
    }
    return best;
}

//------------------------------------------------------------------------------------------------------------------------
//                                      LIVE POWERTRAIN & AR WORLD SCENARIO SIMULATOR
//------------------------------------------------------------------------------------------------------------------------

export class VehicleDynamicsSimulator
{
    constructor()
    {
        this.autoPilot = false;
        this.paused    = false;
        this.keys      = new Set();
        this.wheelSpin = 0.0;
        this.posX      = 0.0;
        this.posY      = -2.4; // Parked in right-hand lane
        this.yaw       = 0.0;
        this.prevSpeedMps = 0.0;

        // World positions of 3D AR entities rendered in the viewport
        this.worldEntities = {
            fuelStationPos: [72.0, -10.0, 0.0],
            leadCarPos:     [75.0, -2.4, 0.0],
            oncomingCarPos: [110.0, 2.8, 0.0],
            oncomingActive: false,
            stagPos:        [48.0, 1.5, 0.0],
            stagBounceZ:    0.0,
            stagActive:     false,
        };

        this.oncomingCycleDist = 92.0;
        this.animalCrossPhase  = 0.0;

        this.reading = {
            elapsedSeconds: 0.0,
            deltaSeconds: 1.0 / 60.0,
            speedKph: 0.0,
            engineRpm: 0.0,
            redlineRpm: 7500.0,
            maximumRpm: 8500.0,
            activeGear: 0,
            throttle01: 0.0,
            brake01: 0.0,
            steeringNormalized: 0.0,
            turboBoostBar: 0.0,
            engineTorqueNm: 0.0,
            enginePowerKw: 0.0,
            coolantCelsius: 89.0,
            oilCelsius: 94.0,
            fuelLevel01: 0.78,
            batteryState01: 0.84,
            lateralG: 0.0,
            longitudinalG: 0.0,
            chassisRollDegrees: 0.0,
            aeroDownforceNewtons: 0.0,
            odometerKm: 1284.4,
            estimatedRangeKm: 342.0,
            navTurnDeltaDeg: 38.0,
            navDistanceMeters: 280.0,
            speedLimitKph: 120.0,
            leadGapMeters: 75.0,
            leftSignalActive: false,
            rightSignalActive: false,
            corners: [
                { tyreSurfaceCelsius: 32, brakeRotorCelsius: 36, pressureBar: 2.35, slipRatio01: 0.0, verticalLoadNewtons: 3400 },
                { tyreSurfaceCelsius: 32, brakeRotorCelsius: 36, pressureBar: 2.35, slipRatio01: 0.0, verticalLoadNewtons: 3400 },
                { tyreSurfaceCelsius: 34, brakeRotorCelsius: 38, pressureBar: 2.35, slipRatio01: 0.0, verticalLoadNewtons: 3450 },
                { tyreSurfaceCelsius: 34, brakeRotorCelsius: 38, pressureBar: 2.35, slipRatio01: 0.0, verticalLoadNewtons: 3450 },
            ],
            arHud: {
                roadCarpetEnabled: true,
                egoLaneOffsetY: 0.34,
                laneCurveOffsetMeters: 0.0,
                fuelStationNearby: true,
                fuelStationForwardMeters: 72.0,
                fuelStationLateralMeters: -7.6,
                leadVehicleDetected: true,
                leadVehicleForwardMeters: 75.0,
                leadVehicleLateralMeters: 0.0,
                oncomingThreatActive: false,
                oncomingForwardMeters: 84.0,
                oncomingLateralMeters: 3.2,
                oncomingTtcSeconds: 1.8,
                animalCrossingActive: false,
                animalForwardMeters: 44.0,
                animalLateralMeters: 0.8,
                animalStridePhase: 0.0,
            },
        };
    }

    advance(dt, config)
    {
        const clampedDt = Math.min(Math.max(dt, 0.001), 0.05);
        if (this.paused)
        {
            this.reading.deltaSeconds = 0.0;
            return;
        }

        const r = this.reading;
        r.deltaSeconds   = clampedDt;
        r.elapsedSeconds += clampedDt;
        const t          = r.elapsedSeconds;

        // Fuel consumption & Out-of-Fuel simulation
        if (config.forceOutOfFuel)
        {
            r.fuelLevel01 = Math.max(0.0, r.fuelLevel01 - clampedDt * 0.035);
        }
        else
        {
            r.fuelLevel01 = Math.max(0.05, r.fuelLevel01 - clampedDt * 0.0006);
        }
        r.estimatedRangeKm = r.fuelLevel01 * 465.0;
        const outOfFuel    = r.fuelLevel01 <= 0.005;

        const gearRatios = [3.82, 2.36, 1.68, 1.31, 1.05, 0.86];
        const finalDrive = 3.70;
        const tyreRadius = 0.345;

        if (this.autoPilot)
        {
            const phase = (t % 20.0) / 20.0;
            let targetSpeed = 165.0;
            let desiredLaneY = -2.4;

            if (config.scenarioOncoming)
            {
                // Drift briefly toward oncoming left lane (+1.6m) then evade back right!
                desiredLaneY = 1.65 * Math.sin(t * 1.15);
                targetSpeed  = 148.0;
            }
            else if (config.scenarioAnimal)
            {
                // Bio-LiDAR automatic braking down to safe speed!
                targetSpeed = 88.0;
            }
            else if (phase < 0.45)
            {
                targetSpeed = 128.0 + (phase / 0.45) * 116.0;
            }
            else if (phase < 0.65)
            {
                const bp = (phase - 0.45) / 0.20;
                targetSpeed = 244.0 - bp * 118.0;
            }
            else
            {
                targetSpeed = 126.0 + ((phase - 0.65) / 0.35) * 48.0;
            }

            if (outOfFuel) targetSpeed = Math.max(24.0, r.speedKph - 28.0 * clampedDt);

            const speedDiff = targetSpeed - r.speedKph;
            r.throttle01 = outOfFuel ? 0.0 : Math.max(0.0, Math.min(0.96, 0.48 + speedDiff * 0.03));
            r.brake01    = speedDiff < -6.0 ? Math.min(0.92, -speedDiff * 0.025) : 0.0;

            const laneErr = desiredLaneY - this.posY;
            r.steeringNormalized += (Math.max(-0.55, Math.min(0.55, laneErr * 0.32)) - r.steeringNormalized) * Math.min(1.0, clampedDt * 5.0);
            r.speedKph += (targetSpeed - r.speedKph) * Math.min(1.0, clampedDt * 3.8);
        }
        else
        {
            const w = (this.keys.has("KeyW") || this.keys.has("ArrowUp")) && !outOfFuel;
            const s = this.keys.has("KeyS") || this.keys.has("ArrowDown") || this.keys.has("Space");
            const a = this.keys.has("KeyA") || this.keys.has("ArrowLeft");
            const d = this.keys.has("KeyD") || this.keys.has("ArrowRight");

            r.throttle01 += ((w ? 1.0 : 0.0) - r.throttle01) * Math.min(1.0, clampedDt * 9.0);
            r.brake01    += ((s ? 1.0 : 0.0) - r.brake01) * Math.min(1.0, clampedDt * 11.0);
            const stTarget = (a ? 0.65 : 0.0) + (d ? -0.65 : 0.0);
            r.steeringNormalized += (stTarget - r.steeringNormalized) * Math.min(1.0, clampedDt * 7.5);

            const drag = 0.00045 * r.speedKph * r.speedKph + 2.2;
            const accelKphPerSec = r.throttle01 * 52.0 - r.brake01 * 92.0 - drag * 0.28;
            r.speedKph = Math.max(0.0, Math.min(308.0, r.speedKph + accelKphPerSec * clampedDt));
        }

        const speedMps = r.speedKph / 3.6;
        const wheelRpm = (speedMps / (2.0 * Math.PI * tyreRadius)) * 60.0;
        let chosenGear = 1;
        for (let g = 1; g <= 6; g++)
        {
            chosenGear = g;
            if (wheelRpm * gearRatios[g - 1] * finalDrive < 7350.0) break;
        }
        const parkedNeutral = (r.speedKph < 0.8 && r.throttle01 < 0.03);
        r.activeGear = parkedNeutral ? 0 : chosenGear;

        if (parkedNeutral)
        {
            r.speedKph = 0.0;
            r.engineRpm += (0.0 - r.engineRpm) * Math.min(1.0, clampedDt * 12.0);
            if (r.engineRpm < 5.0) r.engineRpm = 0.0;
            r.turboBoostBar += (0.0 - r.turboBoostBar) * Math.min(1.0, clampedDt * 10.0);
            if (Math.abs(r.turboBoostBar) < 0.01) r.turboBoostBar = 0.0;
            r.engineTorqueNm = 0.0;
            r.enginePowerKw  = 0.0;
        }
        else
        {
            const mechRpm = outOfFuel
                ? Math.max(0.0, r.engineRpm - 1800.0 * clampedDt)
                : Math.max(920.0, wheelRpm * gearRatios[r.activeGear - 1] * finalDrive);
            r.engineRpm = Math.min(r.maximumRpm, mechRpm + r.brake01 * 360.0 * Math.max(0.0, Math.sin(t * 9.0)));

            const rpmFactor = Math.sin(Math.min(1.0, Math.max(0.0, (r.engineRpm - 800.0) / 7200.0)) * Math.PI * 0.86);
            const targetBoost = outOfFuel ? -0.6 : (-0.38 + r.throttle01 * (0.65 + 1.15 * Math.min(1.0, r.engineRpm / 5200.0)));
            r.turboBoostBar += (targetBoost - r.turboBoostBar) * Math.min(1.0, clampedDt * 7.0);
            r.engineTorqueNm = outOfFuel ? 0.0 : Math.max(95.0, (190.0 + 465.0 * rpmFactor) * (0.22 + 0.78 * r.throttle01));
            r.enginePowerKw  = (r.engineTorqueNm * r.engineRpm) / 9549.0;
        }

        const rawLonG = ((speedMps - this.prevSpeedMps) / clampedDt) / 9.81;
        this.prevSpeedMps = speedMps;
        r.longitudinalG += (Math.max(-1.45, Math.min(1.25, rawLonG)) - r.longitudinalG) * Math.min(1.0, clampedDt * 8.0);
        const targetLatG = r.steeringNormalized * Math.min(1.35, (speedMps * speedMps) / 2600.0);
        r.lateralG += (targetLatG - r.lateralG) * Math.min(1.0, clampedDt * 8.0);
        const camberRoll = parkedNeutral ? 0.0 : (-10.0 * Math.cos(t * 0.42));
        const targetRoll = Math.max(-35.0, Math.min(35.0, camberRoll + r.lateralG * 16.0));
        r.chassisRollDegrees += (targetRoll - (r.chassisRollDegrees ?? 0.0)) * Math.min(1.0, clampedDt * 5.5);
        r.aeroDownforceNewtons = (config.activeAeroEnabled ? 0.036 : 0.021) * r.speedKph * r.speedKph;

        for (let i = 0; i < 4; i++)
        {
            const c = r.corners[i];
            c.slipRatio01 = parkedNeutral ? 0.0 : Math.min(0.45, 0.02 + Math.abs(r.lateralG) * 0.12 + r.throttle01 * (i >= 2 ? 0.09 : 0.04));
            const targetTemp = 76.0 + c.slipRatio01 * 115.0 + (i >= 2 ? 5.0 : 0.0);
            c.tyreSurfaceCelsius += (targetTemp - c.tyreSurfaceCelsius) * Math.min(1.0, clampedDt * 0.8);
            c.pressureBar = 2.25 + (c.tyreSurfaceCelsius - 65.0) * 0.0045;
        }

        // Advance world X & lateral Y
        this.posX += speedMps * clampedDt;
        this.posY  = Math.max(-6.2, Math.min(6.2, this.posY + r.steeringNormalized * Math.max(6.0, speedMps * 0.22) * clampedDt));
        this.yaw   = r.steeringNormalized * 0.095;
        this.wheelSpin = (this.wheelSpin + (speedMps / tyreRadius) * clampedDt) % (Math.PI * 2.0);
        r.odometerKm += (speedMps * clampedDt) * 0.001;
        r.navDistanceMeters = 380.0 - ((this.posX * 0.75) % 350.0);

        //================================================================================================================
        // UPDATE 3D AUGMENTED-REALITY WORLD ENTITIES & PROJECT RELATIVE COORDINATES FOR AR WINDSHIELD HUD
        //================================================================================================================
        const vehOrigin = [this.posX, this.posY, 0.0];
        const ar = r.arHud;
        ar.roadCarpetEnabled = config.roadCarpetEnabled !== false;
        ar.egoLaneOffsetY    = (-2.4 - this.posY) * 0.35 + 0.34;
        ar.laneCurveOffsetMeters = Math.sin(this.posX * 0.008) * 1.1;

        // 1. Roadside 3D Fuel Station Oasis (placed every 180 m on right shoulder Y = -10.2 m)
        const stationSpacing = 180.0;
        const nextStationX   = Math.floor((this.posX + 16.0) / stationSpacing + 1.0) * stationSpacing;
        this.worldEntities.fuelStationPos = [nextStationX, -10.2, 0.0];
        const stationLocal = worldToVehicleLocal(this.worldEntities.fuelStationPos, vehOrigin, this.yaw);
        ar.fuelStationNearby         = true;
        ar.fuelStationForwardMeters  = Math.max(12.0, stationLocal[0]);
        ar.fuelStationLateralMeters  = stationLocal[1];

        // Automatic pit-pass refuel if Fuel Route active and passing right next to station!
        if (config.fuelStationRouteActive && stationLocal[0] < 18.0 && r.fuelLevel01 < 0.25)
        {
            r.fuelLevel01 = 0.95;
            config.forceOutOfFuel = false;
        }

        // 2. 3D Lead Vehicle ahead in right lane (~62..84 m ahead, centered around 75 m!)
        ar.leadVehicleDetected = Boolean(config.scenarioLeadCar);
        if (ar.leadVehicleDetected)
        {
            const leadDist = 73.0 + 9.0 * Math.sin(t * 0.55);
            this.worldEntities.leadCarPos = [this.posX + leadDist, -2.4 + 0.25 * Math.sin(t * 0.8), 0.0];
            const leadLocal = worldToVehicleLocal(this.worldEntities.leadCarPos, vehOrigin, this.yaw);
            ar.leadVehicleForwardMeters = Math.max(14.0, leadLocal[0]);
            ar.leadVehicleLateralMeters = leadLocal[1];
            r.leadGapMeters = ar.leadVehicleForwardMeters;
        }

        // 3. Oncoming Lane Threat (auto-activates if car crosses center line Y > +0.55m OR scenarioOncoming toggled!)
        const inWrongLane = this.posY > 0.55;
        ar.oncomingThreatActive = Boolean(config.scenarioOncoming || inWrongLane);
        this.worldEntities.oncomingActive = ar.oncomingThreatActive;
        if (ar.oncomingThreatActive)
        {
            this.oncomingCycleDist -= (speedMps + 36.0) * clampedDt;
            if (this.oncomingCycleDist < 22.0) this.oncomingCycleDist = 118.0;
            this.worldEntities.oncomingCarPos = [this.posX + this.oncomingCycleDist, 2.65, 0.0];
            const oncLocal = worldToVehicleLocal(this.worldEntities.oncomingCarPos, vehOrigin, this.yaw);
            ar.oncomingForwardMeters = Math.max(18.0, oncLocal[0]);
            ar.oncomingLateralMeters = oncLocal[1];
            ar.oncomingTtcSeconds    = Math.max(0.4, ar.oncomingForwardMeters / Math.max(15.0, speedMps + 36.0));
        }
        else
        {
            this.oncomingCycleDist = 104.0;
        }

        // 4. Animal Crossing Bio-LiDAR Stag (bounds laterally across road at ~38..52m ahead!)
        ar.animalCrossingActive = Boolean(config.scenarioAnimal);
        this.worldEntities.stagActive = ar.animalCrossingActive;
        if (ar.animalCrossingActive)
        {
            this.animalCrossPhase = (this.animalCrossPhase + clampedDt * 0.42) % 1.0;
            const stagY = 5.6 - this.animalCrossPhase * 11.2; // Crosses from left treeline (+5.6m) to right (-5.6m)
            const stagX = this.posX + 42.0 + 6.0 * Math.cos(t * 0.7);
            const hopZ  = Math.abs(Math.sin(t * 8.5)) * 0.28;
            this.worldEntities.stagPos     = [stagX, stagY, hopZ];
            this.worldEntities.stagBounceZ = hopZ;
            const stagLocal = worldToVehicleLocal(this.worldEntities.stagPos, vehOrigin, this.yaw);
            ar.animalForwardMeters = Math.max(16.0, stagLocal[0]);
            ar.animalLateralMeters = stagLocal[1];
            ar.animalStridePhase   = t * 8.5;
        }
    }
}
