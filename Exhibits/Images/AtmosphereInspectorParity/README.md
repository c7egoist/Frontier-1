# Atmosphere Inspector · 1:1 Project Zero (`07302227`) vs Native C++ Visual Parity

 Plan: [`Plans/SceneWorkspaceWorldUIParityPlan.md`](../../../Plans/SceneWorkspaceWorldUIParityPlan.md)  
 Native C++ Implementation: [`Engine/Editor/Inspectors/AtmosphereInspector.cpp`](../../../Engine/Editor/Inspectors/AtmosphereInspector.cpp) & [`Engine/Components/Controls/InspectorSectionPrimitives.cpp`](../../../Engine/Components/Controls/InspectorSectionPrimitives.cpp)

---

## 1. Tab 1 — `Overview` (Sky Visibility & Light Duo, Interactive Sky Study Hero, 4-Pill Rail, Planet & Atmosphere Schematic, 3-Cell Quick Controls, Tags & Notes)
![Tab 1 Overview Side-by-Side](./01-atmosphere-overview-comparison.png)

---

## 2. Tab 2 — `Scattering` (`Atmospheric scattering` Rayleigh `λ⁻⁴` + Mie `λ⁻¹·³`, `Aerosol haze` Path Transmission, and `Ozone absorption` Chappuis Envelope)
![Tab 2 Scattering Side-by-Side](./02-atmosphere-scattering-comparison.png)

---

## 3. Tab 3 — `Density` (`Density falloff` Molecules & Aerosols Scale Heights `0..60,000 m` + `Planet and air` Synced Radius/Top & `Air Mass`)
![Tab 3 Density Side-by-Side](./03-atmosphere-density-comparison.png)

---

## 4. Tab 4 — `Sky colour` (`Sky Tint #FFFFFF`, `Sky Brightness`, `Horizon Glow`, `White Line`, and `Ground Albedo #796E60`)
![Tab 4 Sky Colour Side-by-Side](./04-atmosphere-colour-comparison.png)

---

## 5. Tab 5 — `View` (`Atmosphere from space` 20-Step Single-Scatter 3D Globe Raymarch + Orbit Drag + `Wind binding`)
![Tab 5 View Side-by-Side](./05-atmosphere-view-comparison.png)

---

## 6. Tab 6 — `Baking` (2-Slot `Atmosphere bake` Card: `Transmittance LUT` + `Sky-view map` Unbaked `0`-Upload, `2×2` Settings + Metadata, Both Baked, and `Baked atmosphere`)
![Tab 6 Baking States Side-by-Side](./06-atmosphere-baking-states-comparison.png)

---

## 7. Native C++ `PageCarousel` — `0.32s` Dual-Page Cubic-Bezier Horizontal Slide (`Overview → Scattering` at `18% / 45% / 78%`)
![Carousel Slide Progression](./07-atmosphere-carousel-slide-strip.png)
