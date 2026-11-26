import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";
import { ArraySettings, ArrayTransforms } from "./ArrayModifier.js";
import { WorkspaceMembership, DirectLayers } from "./EditWorkspaces.js";

assert.equal(ArraySettings({ Count: 999 }).Count, 64);
assert.equal(ArraySettings({ Count: 0 }).Count, 1);
assert.deepEqual(ArrayTransforms({ Count: 3, Offset: [2, 0, -1] }).map((T) => T.Offset), [[0, 0, 0], [2, 0, -1], [4, 0, -2]]);
const Circular = ArrayTransforms({ Mode: "circular", Count: 4, Radius: 2, Angle: 360 });
assert(Math.abs(Circular[1].Offset[0] + 2) < 1e-6 && Math.abs(Circular[1].Offset[2] - 2) < 1e-6);
assert(Math.abs(Circular[3].Offset[2] + 2) < 1e-6);
assert.equal(ArrayTransforms({ Mode: "circular", Count: 3, Angle: 90, Rotate: false })[2].Turn, 0);
const Rows = [{ Id: "root", Panel: "group" }, { Id: "fern", Parent: "root", Panel: "fern" }, { Id: "cube", Parent: "root", Panel: "geometry" }, { Id: "world", Panel: "group" }, { Id: "sun", Parent: "world", Panel: "sun" }, { Id: "cameras", Panel: "group" }, { Id: "camera", Parent: "cameras", Panel: "camera" }, { Id: "field", Panel: "forcefield" }];
let Members = WorkspaceMembership(Rows, "foliage");
assert(Members.has("fern") && Members.has("root") && Members.has("sun") && Members.has("camera") && Members.has("field") && !Members.has("cube"));
assert.deepEqual(DirectLayers({ Panel: "fern", WorkspaceLayers: [] }), []);
assert(WorkspaceMembership([{ Id: "foreign", Panel: "group", WorkspaceLayerOwner: "object-uv" }, { Id: "camera", Parent: "foreign", Panel: "camera" }], "object-sdf").has("camera"), "the permanent editor camera survives foreign collection boundaries");
Rows[0].WorkspaceLayers = ["foliage"];
assert(WorkspaceMembership(Rows, "foliage").has("cube"), "folder membership includes children");

const URL = process.env.FRONTIER_EDITOR_URL || "http://127.0.0.1:8092/";
const Proof = process.env.FRONTIER_PROOF_FOLDER;
if (Proof) fs.mkdirSync(Proof, { recursive: true });
const Browser = await chromium.launch({ executablePath: process.env.FRONTIER_BROWSER_EXECUTABLE || "/tmp/chromium", args: ["--no-sandbox", "--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader"] });
const Page = await Browser.newPage({ viewport: { width: 1600, height: 900 }, reducedMotion: "reduce" });
Page.setDefaultTimeout(25000);
const Errors = [];
Page.on("pageerror", (Error) => Errors.push(Error.message));
try {
  await Page.goto(URL, { waitUntil: "domcontentloaded" });
  await Page.evaluate(() => localStorage.clear());
  await Page.goto(`${URL}?inspect=cube`, { waitUntil: "domcontentloaded" });
  await Page.locator(".inspector-scroll > [data-panel]").waitFor();
  const Canvas = Page.locator(".viewport-3d-canvas");
  await Canvas.waitFor();
  await Page.waitForFunction(() => document.querySelector('.viewport-3d-canvas')?.dataset.arrayCopies === '5');
  const Camera = Page.locator('[data-outliner-row="camera"]');
  await Page.getByLabel("Toggle Cameras visibility").click();
  await Page.getByLabel("Search outliner").fill("not a camera");
  assert.equal(await Camera.count(), 1, "editor camera is pinned even during search");
  await Page.getByLabel("Search outliner").clear();
  for (const Id of ["scene", "foliage", "hair", "landscape", "spline", "forcefield", "object-uv", "object-sdf", "object-paint", "object-bake", "object-lod"]) {
    await Page.getByLabel("Edit workspace").selectOption(Id);
    assert.equal(await Camera.count(), 1, `editor camera is present in ${Id}`);
    assert.equal(await Camera.getByLabel("Toggle Editor Camera visibility").isDisabled(), true);
    if (Id !== "scene") {
      await Page.getByRole("button", { name: "Isolate workspace in viewport" }).click();
      assert.equal(await Camera.count(), 1, `editor camera is present in isolated ${Id}`);
      await Page.getByRole("button", { name: "Isolate workspace in viewport" }).click();
    }
  }
  await Page.getByLabel("Edit workspace").selectOption("scene");
  await Page.getByLabel("Toggle Cameras visibility").click();
  await Page.locator('.stats button').nth(1).click();
  assert.equal(await Camera.evaluate((Node) => Node.classList.contains("hidden-row")), false, "hide all keeps the editor camera visible");
  await Page.locator('.stats button').first().click();
  await Page.getByRole("tab", { name: "Components", exact: true }).first().click();
  await Page.getByRole("button", { name: "+ Array", exact: true }).last().click();
  await Page.waitForFunction(() => document.querySelector('.viewport-3d-canvas')?.dataset.arrayCopies === '8');
  await Page.locator('.oc-stack [data-component="Array"] .oc-open').click();
  await Page.getByLabel("Array count").fill("5");
  await Page.waitForFunction(() => document.querySelector('.viewport-3d-canvas')?.dataset.arrayCopies === '9');
  await Page.getByRole("radio", { name: "Circular" }).click();
  await Page.getByLabel("Array radius").fill("3");
  assert.equal(await Page.getByRole("radio", { name: "Circular" }).getAttribute("aria-checked"), "true");
  if (Proof) {
    await Page.locator('[data-card="Array modifier"]').screenshot({ path: path.join(Proof, "array-modifier.png"), timeout: 60000 });
    await Page.locator('.scene-image').screenshot({ path: path.join(Proof, "circular-array-viewport.png"), timeout: 60000 });
  }
  await Page.getByRole("button", { name: "Components", exact: true }).last().click();
  await Page.getByRole("switch", { name: "Switch off Array" }).click();
  await Page.waitForFunction(() => document.querySelector('.viewport-3d-canvas')?.dataset.arrayCopies === '5');
  await Page.getByRole("switch", { name: "Switch on Array" }).click();
  await Page.waitForFunction(() => document.querySelector('.viewport-3d-canvas')?.dataset.arrayCopies === '9');

  await Page.getByLabel("Edit workspace").selectOption("foliage");
  assert.equal(await Page.locator('[data-workspace-toolbar="foliage"]').count(), 1);
  assert.equal(await Page.locator('[data-outliner-row="cube"]').count(), 0);
  assert.equal(await Page.locator('[data-outliner-row="sun"]').count(), 1);
  assert.equal(await Page.getByRole("button", { name: "Paint", exact: true }).isDisabled(), true);
  if (Proof) await Page.locator('[data-workspace-toolbar="foliage"]').screenshot({ path: path.join(Proof, "foliage-toolbar.png"), timeout: 60000 });
  await Page.getByRole("button", { name: "Edit Foliage layer" }).click();
  await Page.getByLabel("Include Cube in Foliage layer", { exact: true }).check();
  await Page.getByLabel("Include Pickup Truck in Foliage layer", { exact: true }).check();
  const Vehicles = Page.getByLabel(/Include .* in Foliage layer/);
  assert((await Vehicles.count()) > 10);
  if (Proof) await Page.getByRole("dialog", { name: "Foliage layer objects" }).screenshot({ path: path.join(Proof, "foliage-layer-editor.png"), timeout: 60000 });
  await Page.getByRole("button", { name: "Done" }).click();
  assert.equal(await Page.locator('[data-outliner-row="cube"]').count(), 1);
  assert.equal(await Page.locator('[data-outliner-row="sphere"]').count(), 0);
  assert.equal(await Page.locator('[data-outliner-row="pickup-truck"]').count(), 1);
  await Page.getByRole("button", { name: "Isolate workspace in viewport" }).click();
  await Page.waitForFunction(() => document.querySelector('.viewport-3d-canvas')?.dataset.arrayCopies === '5' && document.querySelector('.viewport-3d-canvas')?.dataset.vehicles?.includes('pickup-truck'));
  await Page.reload({ waitUntil: "domcontentloaded" });
  await Page.locator('[data-workspace-toolbar="foliage"]').waitFor();
  assert.equal(await Page.locator('[data-outliner-row="cube"]').count(), 1);
  assert.equal(await Page.getByRole("button", { name: "Isolate workspace in viewport" }).getAttribute("aria-pressed"), "true");
  await Page.getByLabel("Edit workspace").selectOption("scene");
  await Page.waitForFunction(() => document.querySelector('.viewport-3d-canvas')?.dataset.arrayCopies === '9');
  await Page.getByLabel("Edit workspace").selectOption("forcefield");
  await Page.getByRole("button", { name: "Create", exact: true }).click();
  await Page.locator('[data-panel="forcefield"]').waitFor();
  await Page.getByLabel("Field radius").fill("4");
  await Page.getByLabel("Field strength").fill("2");
  await Page.waitForFunction(() => document.querySelector('.viewport-3d-canvas')?.dataset.forcefields?.length > 0);
  const FieldId = await Page.locator('.viewport-3d-canvas').getAttribute('data-forcefields');
  await Page.waitForFunction((Id) => JSON.parse(localStorage.getItem("Frontier.ProjectZeroHtml.v1"))?.Values?.[Id]?.Forcefield?.Radius === 4, FieldId);
  if (Proof) await Page.locator('[data-card="Force field"]').screenshot({ path: path.join(Proof, "force-field.png"), timeout: 60000 });
  await Page.getByLabel("Edit workspace").selectOption("foliage");
  assert.equal(await Page.locator(`[data-outliner-row="${FieldId}"]`).count(), 1, "force fields are shared workspace context");
  assert.deepEqual(Errors, []);
  console.log("PASS: array maths, viewport copies and enable/disable; workspace filtering, shared context, folder layers, isolation, force-field authoring and reload (HTML preview).");
} finally { await Browser.close(); }
