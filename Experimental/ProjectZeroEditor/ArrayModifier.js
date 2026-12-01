// Array copies are viewport-only instances of the same authored object, never new scene rows.
export function ArraySettings(Value = {}) {
  const NumberIn = (N, Fallback, Min, Max) => Number.isFinite(+N) && N !== null && N !== "" ? Math.max(Min, Math.min(Max, +N)) : Fallback;
  return {
    Mode: Value?.Mode === "circular" ? "circular" : "linear",
    Count: Math.round(NumberIn(Value?.Count, 4, 1, 64)),
    Offset: [0, 1, 2].map((I) => NumberIn(Value?.Offset?.[I], I === 0 ? 1.5 : 0, -100, 100)),
    Radius: NumberIn(Value?.Radius, 2, 0, 100),
    Angle: NumberIn(Value?.Angle, 360, -360, 360),
    Rotate: Value?.Rotate !== false,
  };
}
// Offsets are in world axes relative to the source. Circular arrays orbit the Y axis; index zero stays in place.
export function ArrayTransforms(Value) {
  const S = ArraySettings(Value);
  return Array.from({ length: S.Count }, (_, Index) => {
    if (S.Mode === "linear") return { Offset: S.Offset.map((Axis) => Index === 0 ? 0 : Axis * Index), Turn: 0 };
    const Full = Math.abs(S.Angle) >= 359.999;
    const Angle = (S.Angle * Math.PI / 180) * Index / (Full ? S.Count : Math.max(1, S.Count - 1));
    return { Offset: [S.Radius * (Math.cos(Angle) - 1), 0, S.Radius * Math.sin(Angle)], Turn: S.Rotate ? -Angle : 0 };
  });
}
