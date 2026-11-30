import React from "react";
import { Box } from "lucide-react";
import "./studioTheme.css";

// Shared Texture Studio mesh-bake inspector. Embedded adapters declare which
// controls their baker implements; all others stay visible but disabled.
export default function MeshBakeInspector({ targets, settings, selectedMap, inspectMap, locked, patch, supported = () => true, embedded = false }) {
  return (
              <>
                <div className="bk-inspector-identity">
                  <div>
                    <Box size={24} />
                  </div>
                  <section>
                    <small>{embedded ? "SCENE OBJECT · SELF BAKE" : "STATIC HIGH → LOW"}</small>
                    <h1>Mesh map bake</h1>
                    <p>
                      {targets.length} selected texture set
                      {targets.length === 1 ? "" : "s"}
                    </p>
                  </section>
                </div>
                <div className="bk-section-caption">
                  OUTPUT <small>{embedded ? "8-bit preview maps" : "8-bit PNG + manifest"}</small>
                </div>
                <section className="bk-card">
                  <h2>
                    <i />
                    Texture settings
                  </h2>
                  <label className="bk-field">
                    <span>Resolution</span>
                    <select
                      aria-label="Mesh bake resolution"
                      disabled={locked || !supported("resolution")}
                      value={settings.resolution}
                      onChange={(e) =>
                        patch("resolution", Number(e.target.value))
                      }
                    >
                      {[64, 128, 256, 512, 1024].map((n) => (
                        <option key={n} value={n} disabled={!supported("resolution:" + n)}>
                          {n} × {n}
                        </option>
                      ))}
                    </select>
                  </label>
                  <label className="bk-field">
                    <span>Padding</span>
                    <input
                      aria-label="Mesh bake padding"
                      type="number"
                      min={0}
                      max={32}
                      value={settings.padding}
                      disabled={locked || !supported("padding")}
                      onChange={(e) => patch("padding", Number(e.target.value))}
                    />
                  </label>
                  <label className="bk-field">
                    <span>Normal format</span>
                    <select
                      aria-label="Mesh normal convention"
                      disabled={locked || !supported("normalY")}
                      value={settings.normalY}
                      onChange={(e) => patch("normalY", e.target.value)}
                    >
                      <option value="+Y">OpenGL +Y</option>
                      <option value="-Y">DirectX −Y</option>
                    </select>
                  </label>
                </section>
                <section className="bk-card bk-selected-map">
                  <h2>
                    <i className="cool" />
                    Map inspector
                  </h2>
                  <strong>{selectedMap.label}</strong>
                  <p>{selectedMap.description}</p>
                  <small>
                    {settings.channels.includes(inspectMap)
                      ? "Enabled · will be baked"
                      : "Disabled · click its tile on the left to enable"}
                  </small>
                  {["bevel-normal", "bevel-mask"].includes(inspectMap) && (
                    <>
                      <label className="bk-field">
                        <span>Bevel radius</span>
                        <input
                          aria-label="Bevel radius"
                          type="number"
                          min="0"
                          max="10"
                          step="0.005"
                          value={settings.bevelRadius}
                          disabled={locked || !supported("bevelRadius")}
                          onChange={(e) =>
                            patch("bevelRadius", Number(e.target.value))
                          }
                        />
                      </label>
                      <label className="bk-field">
                        <span>Bevel strength</span>
                        <input
                          aria-label="Bevel strength"
                          type="number"
                          min="0"
                          max="1"
                          step="0.1"
                          value={settings.bevelStrength}
                          disabled={locked || !supported("bevelStrength")}
                          onChange={(e) =>
                            patch("bevelStrength", Number(e.target.value))
                          }
                        />
                      </label>
                      <label className="bk-field">
                        <span>Bevel samples</span>
                        <select
                          aria-label="Bevel samples"
                          value={settings.bevelSamples}
                          disabled={locked || !supported("bevelSamples")}
                          onChange={(e) =>
                            patch("bevelSamples", Number(e.target.value))
                          }
                        >
                          {[4, 8, 12, 16].map((n) => (
                            <option key={n}>{n}</option>
                          ))}
                        </select>
                      </label>
                    </>
                  )}
                  {inspectMap === "dust" && (
                    <>
                      <label className="bk-field">
                        <span>Dust up axis</span>
                        <select
                          aria-label="Dust up axis"
                          value={settings.dustAxis}
                          disabled={locked || !supported("dustAxis")}
                          onChange={(e) => patch("dustAxis", e.target.value)}
                        >
                          {["+X", "-X", "+Y", "-Y", "+Z", "-Z"].map((n) => (
                            <option key={n}>{n}</option>
                          ))}
                        </select>
                      </label>
                      <label className="bk-field">
                        <span>Slope falloff</span>
                        <input
                          aria-label="Dust slope falloff"
                          type="number"
                          min="0.1"
                          max="16"
                          step="0.1"
                          value={settings.dustFalloff}
                          disabled={locked || !supported("dustFalloff")}
                          onChange={(e) =>
                            patch("dustFalloff", Number(e.target.value))
                          }
                        />
                      </label>
                    </>
                  )}
                  {inspectMap === "wireframe" && (
                    <label className="bk-field">
                      <span>Line width (px)</span>
                      <input
                        aria-label="UV wireframe width"
                        type="number"
                        min="0.25"
                        max="8"
                        step="0.25"
                        value={settings.wireWidth}
                        disabled={locked || !supported("wireWidth")}
                        onChange={(e) =>
                          patch("wireWidth", Number(e.target.value))
                        }
                      />
                    </label>
                  )}
                  {["convexity", "cavity", "dirt", "edge-wear"].includes(
                    inspectMap,
                  ) && (
                    <label className="bk-field">
                      <span>Mask strength</span>
                      <input
                        aria-label="Mesh mask strength"
                        type="number"
                        min="0"
                        max="16"
                        step="0.5"
                        value={settings.maskStrength}
                        disabled={locked || !supported("maskStrength")}
                        onChange={(e) =>
                          patch("maskStrength", Number(e.target.value))
                        }
                      />
                    </label>
                  )}
                </section>
                <section className="bk-card">
                  <h2>
                    <i className="warm" />
                    High-to-low projection
                  </h2>
                  <label className="bk-field">
                    <span>Method</span>
                    <select
                      aria-label="Mesh projection method"
                      value={settings.projection}
                      disabled={locked || !supported("projection")}
                      onChange={(e) => patch("projection", e.target.value)}
                    >
                      <option value="ray">Normal ray</option>
                      <option value="nearest">Nearest surface</option>
                    </select>
                  </label>
                  {[
                    ["front", "Front distance"],
                    ["back", "Back distance"],
                    ["aoDistance", "AO distance"],
                    ["secondaryAoDistance", "Secondary AO distance"],
                    ["thicknessRange", "Thickness range"],
                    ["curvatureRadius", "Curvature radius"],
                  ].map(([key, label]) => (
                    <label className="bk-field" key={key}>
                      <span>{label}</span>
                      <input
                        type="number"
                        aria-label={label}
                        min={0.0001}
                        step={0.01}
                        value={settings[key]}
                        disabled={locked || !supported(key)}
                        onChange={(e) => patch(key, Number(e.target.value))}
                      />
                    </label>
                  ))}
                  <label className="bk-field">
                    <span>AO samples</span>
                    <select
                      aria-label="AO samples"
                      value={settings.samples}
                      disabled={locked || !supported("samples")}
                      onChange={(e) => patch("samples", Number(e.target.value))}
                    >
                      {[4, 8, 16, 32, 64].map((n) => (
                        <option key={n}>{n}</option>
                      ))}
                    </select>
                  </label>
                  <label className="bk-check-field">
                    <input
                      aria-label="Match high meshes by name"
                      type="checkbox"
                      checked={settings.matchByName}
                      disabled={locked || !supported("matchByName")}
                      onChange={(e) => patch("matchByName", e.target.checked)}
                    />
                    <span>Match objects by name</span>
                  </label>
                  <p className="bk-note">
                    Distances use source scene units. Ray front/back limits act
                    as a uniform projection envelope, not a custom cage mesh.
                  </p>
                </section>
                <section className="bk-card bk-notes-card">
                  <h2>
                    <i />
                    Bake contract
                  </h2>
                  <p>
                    {embedded ? "The selected scene primitive is baked against itself through its UVs. Imported meshes and high-to-low projection are not connected here." : "Each low object is its own UV texture set. Imported UVs must be non-overlapping in 0–1. Misses, chart count and coverage are reported rather than hidden."}
                  </p>
                  <p>
                    Bevel softens normals only; curvature is an estimate. No
                    full Substance/Blender parity, MikkTSpace certification,
                    UDIM, animated geometry or material-texture transfer is
                    claimed.
                  </p>
                </section>
              </>
  );
}
