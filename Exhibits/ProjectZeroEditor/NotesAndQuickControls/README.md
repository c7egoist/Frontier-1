# Quick controls and notes — HTML editor

- `sun-quick-controls.png`: shared World/Sun overview tiles in the object-card style.
- `sun-notes-editing.png`: two named notes with the per-card formatting controls open and styled text.
- `camera-settings-quick-controls.png`: the Camera Settings overview's renderer-specific toggles.

These are Chromium captures of the ProjectZeroEditor HTML UI, not native Editor or Vulkan screenshots. The note text is test data. The UI saves browser drafts per instance.

Validation: `npm run build`, `npm run test:fern`, and `npm run test:notes` passed. The real-Chromium notes check covers live quick toggles, selection and typing formats, note add/remove and titles, reload persistence, camera isolation, plain-note migration, and sanitization of stored markup. See `Experimental/ProjectZeroEditor/CheckNotesCards.mjs` for setup and coverage.
