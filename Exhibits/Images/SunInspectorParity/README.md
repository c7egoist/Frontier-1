# Sun Inspector · 1:1 Project Zero (`07302227`) vs Native C++ Visual Parity

 Plan: [`Plans/SceneWorkspaceWorldUIParityPlan.md`](../../../Plans/SceneWorkspaceWorldUIParityPlan.md)  
 Native C++ Implementation: [`Engine/Editor/Inspectors/SolarInspector.cpp`](../../../Engine/Editor/Inspectors/SolarInspector.cpp) & [`Engine/Components/Controls/InspectorSectionPrimitives.cpp`](../../../Engine/Components/Controls/InspectorSectionPrimitives.cpp)

---

## 1. Tab 1 — `Overview` (Full Scroll: Status, Solar Orbit Gizmo, Latitude Sync, Ephemeris Grid, Direction, Gain Plot, Quick Controls, Tags & Notes)
![Tab 1 Overview Side-by-Side](./01-sun-overview-comparison.png)

---

## 2. Tab 2 — `Temperature` (6500 K Metric, Colour Source, Planck Spectrum `0..1`, `1000..40000 K` Gradient Pill & Sun Tint)
![Tab 2 Temperature Side-by-Side](./02-sun-temperature-comparison.png)

---

## 3. Tab 3 — `Sun disc` (`0.53°` Metric, Borderless Glowing Solar Disc, Angular Diameter, Appearance & Flare / Glare)
![Tab 3 Sun Disc Side-by-Side](./03-sun-disc-comparison.png)

---

## 4. Tab 4 — `Dynamic` (Full Scroll: `15:30` Daylight Cycle, `x8` Dynamic Settings, 365-Day Noon Elevation & NOAA Ephemeris)
![Tab 4 Dynamic Side-by-Side](./04-sun-dynamic-comparison.png)

---

## 5. Tab 5 — `Baking` (All 3 Interactive States: Unbaked `0` Uploads, `2×2` Preset Settings + Metadata, and Live Baked LUTs)
![Tab 5 Baking States Side-by-Side](./05-sun-baking-states-comparison.png)

---

## 6. Native C++ `PageCarousel` — `0.32s` Dual-Page Cubic-Bezier Horizontal Slide (`0% → 18% → 45% → 78% → 100%`)
![Carousel Slide Progression](./06-sun-carousel-slide-strip.png)
