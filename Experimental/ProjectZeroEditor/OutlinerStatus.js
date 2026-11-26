import { MaterialChannels, ResolveSlots, ShownChannel } from "./MaterialSpecification.js";

// Only report facts this browser editor can establish. Blank rows are not a health check.
// The bake store is session-wide, and a held map is not a guarantee that its settings are current.
export function OutlinerStatus(Row, Values = {}, Held = () => null, Mesh = null) {
  const Issues = [];
  if (Row.Panel === "atmosphere") {
    const Missing = ["Transmittance LUT", "Sky-view map"].filter((Name) => !Held(Name));
    if (Missing.length) Issues.push({ Severity: "caution", Message: `${Missing.join(" and ")} not baked in this browser session` });
  }
  if (Row.Panel === "geometry") {
    const Missing = [];
    for (const [Index, Material] of ResolveSlots(Values).entries()) {
      for (const Id of Material.Used) {
        const Channel = ShownChannel(Material.Channels[Id]);
        if (Channel?.Source === "Texture" && !Channel.Texture?.Data)
          Missing.push(`${MaterialChannels.find((Field) => Field.Id === Id)?.Label || Id} (slot ${Index + 1})`);
      }
    }
    if (Missing.length) Issues.push({ Severity: "error", Message: `Texture source has no usable image assigned: ${Missing.join(", ")}` });
    if (Row.Mesh && Mesh?.SourceUvs === false)
      Issues.push({ Severity: "warning", Message: "Imported source mesh has missing or incomplete UV coordinates (OBJ/glTF)" });
  }
  if (!Issues.length) return null;
  const Rank = { caution: 1, warning: 2, error: 3 };
  const Severity = Issues.reduce((Best, Issue) => Rank[Issue.Severity] > Rank[Best] ? Issue.Severity : Best, "caution");
  return { Severity, Message: Issues.map((Issue) => Issue.Message).join("; ") };
}
