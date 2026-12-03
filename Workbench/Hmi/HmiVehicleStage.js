/*============================================================================================================================================*/
/*                                                      HMIVEHICLESTAGE.JS                                                                   */
/*============================================================================================================================================*/
// 🧩 Factory for a telemetry-bound 3D vehicle stage: creates the WebGL2 viewport inside a container, binds the
//    shared ControlVehicle geometry, mirrors the persisted configuration + body electrics into the viewport,
//    and reports loading / failure states inline.

import { el } from "./HmiDom.js";
import { telemetry } from "./HmiKernel.js";
import { sharedVehicleGeometry } from "./HmiVehicleGeometry.js";
import { VehicleViewport, ViewMode } from "./HmiVehicleViewport.js";

export function createVehicleStage(container, options = {})
{
    const canvas = el("canvas");
    container.appendChild(canvas);
    const stage = { viewport: null, ready: false, dispose() {} };

    let viewport;
    try
    {
        viewport = new VehicleViewport(canvas, {
            mode: options.mode ?? ViewMode.Shaded,
            onPick: options.onPick ?? null,
        });
    }
    catch (error)
    {
        container.appendChild(el("div", { class: "veh-stage-status error", text: `WebGL2 unavailable for this view: ${error.message}` }));
        return stage;
    }
    stage.viewport = viewport;
    if (options.preset) viewport.setViewPreset(options.preset, true);
    if (options.orthographic) viewport.setProjection(true);
    if (options.autoOrbit) viewport.setAutoOrbit(true);
    viewport.setPaint(telemetry.viewportPaint());
    viewport.setLights(telemetry.viewportLights());

    let disposed = false;
    const unsubscribe = telemetry.subscribe((reason) =>
    {
        if (disposed) return;
        if (reason === "configuration") viewport.setPaint(telemetry.viewportPaint());
        if (reason === "body") viewport.setLights(telemetry.viewportLights());
    });

    const status = el("div", { class: "veh-stage-status", text: "Loading ControlVehicle geometry…" });
    container.appendChild(status);

    sharedVehicleGeometry().then((geometry) =>
    {
        if (disposed) return;
        viewport.setGeometry(geometry);
        status.remove();
        stage.ready = true;
        viewport.start((dt) =>
        {
            const spin = options.spinWheels ? telemetry.simulator.wheelSpin : 0;
            const steer = options.liveSteer ? telemetry.reading.steeringNormalized * 0.45 : 0;
            viewport.setWheelMotion(spin, steer);
            if (options.onTick) options.onTick(dt, viewport);
        });
        if (options.onReady) options.onReady(viewport);
    }).catch((error) =>
    {
        if (disposed) return;
        status.textContent = `Vehicle geometry failed to load: ${error.message}`;
        status.classList.add("error");
    });

    stage.dispose = () =>
    {
        disposed = true;
        unsubscribe();
        viewport.dispose();
        canvas.remove();
        status.remove();
    };
    return stage;
}
