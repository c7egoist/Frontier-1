/*============================================================================================================================================
                                                          VALIDATEMEGAPLANT.MJS
============================================================================================================================================*/
// 🧩 Real Chromium/WebGL 2 validation of the portable factory, equipment motion, navigation, touch input and PNG export.

import Assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { existsSync, readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { resolve, join, dirname } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { brotliDecompressSync } from 'node:zlib';

const RepositoryRoot = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const BrowserRoot = resolve(RepositoryRoot, process.argv[2] || 'Build/MegaPlantBrowser');
const { chromium: BrowserLaunch } = await import(pathToFileURL(join(BrowserRoot, 'node_modules/playwright/index.mjs')));
const { default: Chromium } = await import(pathToFileURL(join(BrowserRoot, 'node_modules/@sparticuz/chromium/build/index.js')));
const LibraryRoot = join(BrowserRoot, 'ChromiumLibraries');
if (!existsSync(join(LibraryRoot, 'lib/libnspr4.so')))
{
    mkdirSync(LibraryRoot, { recursive: true });
    const CompressedPath = join(BrowserRoot, 'node_modules/@sparticuz/chromium/bin/al2023.tar.br');
    const TarPath = join(BrowserRoot, 'ChromiumLibraries.tar');
    writeFileSync(TarPath, brotliDecompressSync(readFileSync(CompressedPath)));
    execFileSync('tar', ['-xf', TarPath, '-C', LibraryRoot]);
}

const ScreenshotRoot = join(RepositoryRoot, 'Exhibits/Images/MegaPlant');
mkdirSync(ScreenshotRoot, { recursive: true });
const Completed = [];
const Faults = [];
const NetworkRequests = [];
const ConsoleWarnings = new Set();
const Browser = await BrowserLaunch.launch({
    executablePath: await Chromium.executablePath(),
    args: Chromium.args.filter(Argument => ![
        '--disable-web-security', '--allow-running-insecure-content', '--disable-site-isolation-trials'
    ].includes(Argument)),
    env: { ...process.env, LD_LIBRARY_PATH: `${join(LibraryRoot, 'lib')}:${process.env.LD_LIBRARY_PATH || ''}` },
    headless: true
});
const Desktop = await Browser.newContext({ viewport: { width: 1600, height: 1000 }, deviceScaleFactor: 1, acceptDownloads: true });
await Desktop.setOffline(true);
const Page = await Desktop.newPage();
const PageUrl = `${pathToFileURL(join(RepositoryRoot, 'MegaPlant.html')).href}?capture=1`;

function RegisterDiagnostics(Target)
{
    Target.on('pageerror', Error => Faults.push(Error.message.slice(0, 900)));
    Target.on('console', Message =>
    {
        if (Message.type() === 'error') Faults.push(Message.text().slice(0, 900));
        if (Message.type() === 'warning') ConsoleWarnings.add(Message.text().slice(0, 300));
    });
    Target.on('request', Request =>
    {
        const Address = Request.url();
        if (!Address.startsWith('data:')) NetworkRequests.push(Address.slice(0, 160));
    });
}
RegisterDiagnostics(Page);

function Verified(Title, Condition = true)
{
    Assert.ok(Condition, Title);
    Completed.push(Title);
    console.log(`PASS ${String(Completed.length).padStart(2, '0')} ${Title}`);
}

async function Settle(Target = Page)
{
    await Target.waitForFunction(() => window.Ferro?.Ready && Ferro.QueryViewSettled(), null, { timeout: 150000 });
}

async function Open(Target)
{
    await Target.goto(PageUrl, { waitUntil: 'load', timeout: 120000 });
    await Target.waitForFunction(() => window.Ferro, null, { timeout: 120000 });
    const Ready = await Target.evaluate(() => Ferro.Ready);
    Assert.ok(Ready, await Target.evaluate(() => Ferro.Diagnostic || 'WebGL 2 initialization failed'));
    await Target.waitForFunction(() => getComputedStyle(document.querySelector('#LoadingScreen')).opacity === '0', null, { timeout: 120000 });
    await Settle(Target);
}

async function Capture(Name, Target = Page, Publish = true)
{
    await Settle(Target);
    const Path = join(Publish ? ScreenshotRoot : BrowserRoot, `${Name}.png`);
    await Target.screenshot({ path: Path, animations: 'disabled', timeout: 150000 });
    const Bytes = readFileSync(Path);
    Assert.equal(Bytes.subarray(1, 4).toString(), 'PNG');
    return Path;
}

async function Machine(Token)
{
    return Page.evaluate(Token =>
    {
        const Machine = Ferro.Equipment.find(Entry => Entry.Token === Token);
        return {
            Enabled: Machine.Enabled, Clock: Machine.Clock || 0, Calibration: Machine.Calibration,
            CalibrationCount: Machine.CalibrationCount, Shoulder: Machine.Shoulder?.rotation.z,
            Forearm: Machine.Arms?.[0].Forearm.rotation.x, Ram: Machine.Ram?.position.y,
            Parcel: Machine.Parcels?.[0].position.z, Length: Machine.Length,
            Rotor: Machine.Rotors?.[0].rotation.z, Cutter: Machine.Spindles?.[0].userData.Cutter.rotation.y,
            Carrier: Machine.Spindles?.[0].position.x,
            Travel: Machine.Travel, Traverse: Machine.Traverse, Hoist: Machine.Hoist,
            RailPosition: Machine.Root.position.z, Trolley: Machine.Trolley?.position.x,
            Load: Machine.Load?.position.y, TransferClock: Machine.TransferClock,
            RopeTop: Machine.Cables?.[0].position.y + Machine.Cables?.[0].scale.y * 0.5,
            RopeBottom: Machine.Cables?.[0].position.y - Machine.Cables?.[0].scale.y * 0.5
        };
    }, Token);
}

async function Select(Token)
{
    await Page.evaluate(Token => Ferro.SelectEquipment(Token), Token);
    Assert.equal(await Page.evaluate(() => Ferro.Inspect().Selected), Token);
}

async function Freeze()
{
    await Page.evaluate(() => Ferro.ConfigurePause(true));
}

async function Step(Seconds)
{
    await Page.evaluate(Seconds =>
    {
        Ferro.ConfigurePause(false);
        Ferro.TickMachines(Seconds);
        Ferro.ConfigurePause(true);
    }, Seconds);
}

try
{
    await Open(Page);
    let Reading = await Page.evaluate(() => Ferro.Inspect());
    Verified('Standalone file initializes offline with ordinary browser origin security', Reading.Ready);
    Verified('Sixteen independent inspectable equipment entries', Reading.EquipmentCount === 16);
    Verified('Equipment identifiers are unique', await Page.evaluate(() => new Set(Ferro.Equipment.map(Entry => Entry.Token)).size === 16));
    Verified('The 3D renderer submits actual facility triangles', Reading.Triangles > 100000);
    Verified('WebGL 2 and four-sample rendering are available', await Page.evaluate(() => Ferro.Renderer.getContext() instanceof WebGL2RenderingContext && Ferro.Renderer.capabilities.maxSamples >= 4));
    Verified('All embedded fonts load without external resources', await Page.evaluate(() => document.fonts.check('600 16px Chakra') && document.fonts.check('400 16px DMSans')));
    const Names = ['Production', 'Fabrication', 'Engineering', 'Gantry'];
    for (let Index = 0; Index < 4; ++Index)
    {
        if (Index) await Page.locator(`[data-level="${Index}"]`).click();
        await Settle();
        Reading = await Page.evaluate(() => Ferro.Inspect());
        const Expected = await Page.evaluate(Index => Ferro.Levels[Index], Index);
        Verified(`Level ${Index + 1} reaches its actual camera elevation`, Reading.ActiveLevel === Index && Math.abs(Reading.Camera[1] - Expected.Eye[1]) < 0.01);
        Verified(`Level ${Index + 1} selects its equipment group`, Reading.Selected === Expected.Selection);
        await Capture(Names[Index]);
    }
    await Page.locator('#EquipmentToggle').click();
    Verified('Directory exposes all equipment controls', await Page.locator('.EquipmentEntry').count() === 16);
    await Capture('EquipmentDirectory', Page, false);
    await Page.locator('[data-equipment="PRS-01"]').click();
    Verified('Directory selection opens equipment inspection', await Page.evaluate(() => Ferro.Inspect().Selected === 'PRS-01') && !(await Page.locator('#EquipmentDrawer').isVisible()));
    await Settle();

    // Geometry assertions use deliberate simulation steps, not nominal motor/pressure ratings.
    await Page.setViewportSize({ width: 900, height: 650 });
    await Freeze();
    await Select('LFT-02');
    const Neutral = await Machine('LFT-02');
    await Page.locator('#MachineOperate').click();
    await Freeze();
    Verified('Robot button initiates calibration', (await Machine('LFT-02')).Calibration > 0);
    await Step(2.8);
    const Calibrating = await Machine('LFT-02');
    Verified('Robot calibration changes articulated forearm geometry', Math.abs(Calibrating.Forearm - Neutral.Forearm) > 0.4);
    await Page.evaluate(() => Ferro.ConfigureLevel(0, true));
    await Page.setViewportSize({ width: 1280, height: 800 });
    await Capture('RobotCalibration');
    await Step(4);
    const Calibrated = await Machine('LFT-02');
    Verified('Robot cycle finishes and returns its joints', Calibrated.Calibration === 0 && Calibrated.CalibrationCount === Neutral.CalibrationCount + 1 && Math.abs(Calibrated.Forearm + 0.2) < 0.001);
    await Page.setViewportSize({ width: 900, height: 650 });

    for (const [Token, Property, Seconds] of [
        ['ARM-01', 'Shoulder', 0.8], ['PRS-01', 'Ram', 1], ['PMP-01', 'Rotor', 0.3], ['CNC-01', 'Cutter', 0.3]
    ])
    {
        await Select(Token);
        const Before = await Machine(Token);
        await Page.locator('#MachineOperate').click();
        await Freeze();
        const Suspended = await Machine(Token);
        Verified(`${Token} operation control suspends the selected machine`, !Suspended.Enabled);
        await Step(Seconds);
        Assert.equal((await Machine(Token))[Property], Suspended[Property]);
        Verified(`${Token} suspended mechanical part holds its pose`);
        await Page.locator('#MachineOperate').click();
        await Freeze();
        const Resumed = await Machine(Token);
        await Step(Seconds);
        Verified(`${Token} resume moves its actual mechanical part`, (await Machine(Token))[Property] !== Resumed[Property]);
    }
    await Select('CNV-01');
    const Conveyor = await Machine('CNV-01');
    await Step(1);
    const ExpectedParcel = Conveyor.Parcel + 0.45 > Conveyor.Length * 0.5 - 1.8 ? -Conveyor.Length * 0.5 + 1.8 : Conveyor.Parcel + 0.45;
    Verified('Conveyor advances its physical cargo by the commanded metre distance', Math.abs((await Machine('CNV-01')).Parcel - ExpectedParcel) < 0.00001);
    const Frozen = await Machine('PRS-01');
    await Page.evaluate(() => Ferro.TickMachines(3));
    Verified('Global pause freezes mechanical geometry', (await Machine('PRS-01')).Ram === Frozen.Ram);

    await Select('CRN-01');
    const HeldCrane = await Machine('CRN-01');
    await Page.locator('#CraneTravel').focus();
    await Page.keyboard.press('ArrowRight');
    Verified('Crane range is operable with the keyboard', (await Machine('CRN-01')).Travel === HeldCrane.Travel + 0.5);
    await Page.evaluate(() =>
    {
        for (const [Token, Reading] of [['CraneTravel', 20], ['CraneTraverse', 18], ['CraneHoist', 8]])
        {
            const Input = document.getElementById(Token);
            Input.value = Reading;
            Input.dispatchEvent(new Event('input', { bubbles: true }));
        }
    });
    const CraneCommand = await Machine('CRN-01');
    Verified('All three crane ranges route their numeric targets', CraneCommand.Travel === 20 && CraneCommand.Traverse === 18 && CraneCommand.Hoist === 8);
    Verified('Paused crane accepts targets without silently moving', CraneCommand.RailPosition === HeldCrane.RailPosition);
    await Step(3);
    const CraneMoved = await Machine('CRN-01');
    Verified('Crane moves its rail carriage, trolley and hoist geometry', Math.abs(CraneMoved.RailPosition - 20) < 0.01 && Math.abs(CraneMoved.Trolley - 18) < 0.01 && Math.abs(CraneMoved.Load + 8) < 0.01);
    Verified('Four-fall rope geometry remains connected to the moving load', Math.abs(CraneMoved.RopeTop - 1.5) < 0.00001 && Math.abs(CraneMoved.RopeBottom - (CraneMoved.Load + 0.75)) < 0.00001);
    await Page.locator('#MachineOperate').click();
    await Freeze();
    await Step(4.6);
    const CraneLifting = await Machine('CRN-01');
    Verified('Crane lift sequence raises and traverses the actual coupler', CraneLifting.Hoist < 5 && CraneLifting.Traverse > 19);
    await Step(6);
    Verified('Crane lift sequence finishes at its working drop', (await Machine('CRN-01')).TransferClock === 0 && Math.abs((await Machine('CRN-01')).Hoist - 8) < 0.01);
    await Page.locator('#MachineOperate').click();
    await Freeze();
    await Step(1);
    await Page.waitForTimeout(100);
    Verified('Automatic crane motion updates the displayed hoist target', Math.abs(Number.parseFloat(await Page.locator('#HoistReading').textContent()) - (await Machine('CRN-01')).Hoist) < 0.11);
    await Page.locator('#CraneTraverse').focus();
    await Page.keyboard.press('ArrowLeft');
    Verified('Manual crane input cancels its automatic lift sequence', (await Machine('CRN-01')).TransferClock === 0);
    Verified('Manual crane control restores the run-sequence button', (await Page.locator('#MachineOperateText').textContent()) === 'Run lift sequence');

    await Page.locator('#InspectorClose').click();
    Verified('Inspector minimizes without discarding equipment selection', !(await Page.locator('#Inspector').isVisible()) && await Page.locator('#InspectorRestore').isVisible());
    await Page.locator('#InspectorRestore').click();
    Verified('Inspector restores the selected equipment', await Page.locator('#CraneTravel').isVisible());
    await Page.locator('#StructureToggle').click();
    Verified('Section control removes real roof geometry', !(await Page.evaluate(() => Ferro.Architecture.RoofRoot.visible)));
    await Page.locator('#StructureToggle').click();
    Verified('Roof geometry is restored', await Page.evaluate(() => Ferro.Architecture.RoofRoot.visible));
    await Page.evaluate(() => Ferro.ConfigureLevel(0, true));
    await Settle();
    const CanvasDay = await Page.locator('#Viewport canvas').evaluate(Canvas => Canvas.toDataURL());
    await Page.locator('#LightingToggle').click();
    await Settle();
    const CanvasNight = await Page.locator('#Viewport canvas').evaluate(Canvas => Canvas.toDataURL());
    Verified('Lighting control changes actual rendered pixels', CanvasDay !== CanvasNight && await Page.evaluate(() => Ferro.Inspect().NightLighting));
    await Page.setViewportSize({ width: 1280, height: 800 });
    await Capture('NightShift');
    await Page.locator('#LightingToggle').click();
    await Page.setViewportSize({ width: 900, height: 650 });

    const OrbitOrigin = await Page.evaluate(() => Ferro.Camera.position.toArray());
    await Page.mouse.move(465, 300);
    await Page.mouse.down();
    await Page.mouse.move(560, 330, { steps: 6 });
    await Page.mouse.up();
    await Settle();
    Verified('Pointer drag orbits the real 3D camera', await Page.evaluate(Origin => Ferro.Camera.position.distanceTo({ x: Origin[0], y: Origin[1], z: Origin[2] }) > 0.5, OrbitOrigin));
    const ZoomOrigin = await Page.evaluate(() => Ferro.Camera.position.toArray());
    await Page.mouse.wheel(0, -250);
    await Settle();
    Verified('Mouse wheel changes the actual viewing distance', await Page.evaluate(Origin => Ferro.Camera.position.distanceTo({ x: Origin[0], y: Origin[1], z: Origin[2] }) > 0.5, ZoomOrigin));
    await Page.locator('#ExploreMode').click();
    await Page.locator('#Viewport canvas').focus();
    const FlightOrigin = await Page.evaluate(() => Ferro.Camera.position.toArray());
    await Page.keyboard.down('KeyW');
    await Page.waitForTimeout(220);
    await Page.keyboard.up('KeyW');
    Verified('WASD free flight moves the inspection camera', await Page.evaluate(Origin => Ferro.Inspect().ExploreEnabled && Ferro.Camera.position.distanceTo({ x: Origin[0], y: Origin[1], z: Origin[2] }) > 0.05, FlightOrigin));
    const FlightHeight = await Page.evaluate(() => Ferro.Camera.position.y);
    await Page.keyboard.down('KeyE');
    await Page.waitForTimeout(160);
    await Page.keyboard.up('KeyE');
    Verified('Free-flight elevation responds to E', await Page.evaluate(Height => Ferro.Camera.position.y > Height, FlightHeight));
    await Page.keyboard.press('Escape');
    Verified('Escape returns from free flight to orbit', !(await Page.evaluate(() => Ferro.Inspect().ExploreEnabled)));
    await Page.locator('[data-plan="2"]').click();
    await Settle();
    Verified('Clickable facility plan travels to the engineering deck', await Page.evaluate(() => Ferro.Inspect().ActiveLevel === 2));
    await Page.locator('#Viewport canvas').focus();
    await Page.keyboard.press('Digit1');
    await Settle();
    Verified('Number shortcut returns to the production level', await Page.evaluate(() => Ferro.Inspect().ActiveLevel === 0));
    await Page.keyboard.press('Space');
    Verified('Space resumes paused machinery', !(await Page.evaluate(() => Ferro.Inspect().Paused)));
    await Page.keyboard.press('Space');
    await Freeze();
    await Page.locator('#HelpToggle').click();
    Verified('Navigation help opens as an accessible modal', await Page.evaluate(() => document.getElementById('HelpDialog').open));
    await Capture('NavigationHelp', Page, false);
    await Page.keyboard.press('Escape');
    Verified('Escape closes the navigation modal', !(await Page.evaluate(() => document.getElementById('HelpDialog').open)));
    await Page.locator('#ResetView').click();
    await Settle();
    Verified('Reset returns the current level to its prescribed view', await Page.evaluate(() => Ferro.Camera.position.distanceTo({x:25,y:7.8,z:31}) < 0.01));
    await Page.locator('#FullscreenToggle').click();
    await Page.waitForFunction(() => !!document.fullscreenElement || document.getElementById('Toast').textContent.includes('restricted'), null, { timeout: 10000 });
    Verified('Fullscreen either opens or reports browser permission restrictions', await Page.evaluate(() => !!document.fullscreenElement || document.getElementById('Toast').textContent.includes('restricted')));
    await Page.evaluate(async () => { if (document.fullscreenElement) await document.exitFullscreen(); });
    await Settle();

    // Pick a projected point on the lifter torso, not a DOM marker.
    await Page.locator('#InspectorClose').click();
    await Page.evaluate(() => Ferro.SelectEquipment('ARM-01'));
    await Page.locator('#InspectorClose').click();
    const TorsoPoint = await Page.evaluate(async () =>
    {
        const Machine = Ferro.Equipment.find(Entry => Entry.Token === 'LFT-02');
        const Point = Machine.Anchor.clone();
        Point.set(0, 15.5, -25);
        Point.project(Ferro.Camera);
        return [(Point.x * 0.5 + 0.5) * innerWidth, (0.5 - Point.y * 0.5) * innerHeight];
    });
    await Page.mouse.click(TorsoPoint[0], TorsoPoint[1]);
    Verified('Ray picking a 3D machine selects its equipment token', await Page.evaluate(() => Ferro.Inspect().Selected === 'LFT-02'));

    const DownloadPromise = Page.waitForEvent('download', { timeout: 150000 });
    await Page.locator('#CaptureButton').click();
    const Download = await DownloadPromise;
    const DownloadPath = join(BrowserRoot, 'RenderedExport.png');
    await Download.saveAs(DownloadPath);
    const Png = readFileSync(DownloadPath);
    Verified('Capture exports a real PNG at the drawing-buffer resolution', Png.subarray(1, 4).toString() === 'PNG' && Png.readUInt32BE(16) === 900 && Png.readUInt32BE(20) === 650);

    const Mobile = await Browser.newContext({ viewport: { width: 390, height: 844 }, deviceScaleFactor: 1, isMobile: true, hasTouch: true });
    await Mobile.setOffline(true);
    const MobilePage = await Mobile.newPage();
    RegisterDiagnostics(MobilePage);
    await Open(MobilePage);
    Verified('Narrow touch layout has no horizontal page overflow', await MobilePage.evaluate(() => document.documentElement.scrollWidth === innerWidth));
    Verified('Narrow layout initially leaves the 3D scene unobstructed by inspection', !(await MobilePage.locator('#Inspector').isVisible()));
    await Capture('MobileProduction', MobilePage);
    await MobilePage.locator('#InspectorRestore').tap();
    Verified('Equipment inspection opens on a touch display', await MobilePage.locator('#MachineOperate').isVisible());
    await MobilePage.locator('#InspectorClose').tap();
    await MobilePage.locator('#ExploreMode').tap();
    Verified('Touch free-flight movement controls are available', await MobilePage.locator('[data-movement="KeyW"]').isVisible());
    const TouchOrigin = await MobilePage.evaluate(() => Ferro.Camera.position.toArray());
    const Movement = await MobilePage.locator('[data-movement="KeyW"]').boundingBox();
    const Touch = await Mobile.newCDPSession(MobilePage);
    await Touch.send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x: Movement.x + Movement.width / 2, y: Movement.y + Movement.height / 2 }] });
    await MobilePage.waitForTimeout(250);
    await Touch.send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
    Verified('Held touch movement moves the actual inspection camera', await MobilePage.evaluate(Origin => Ferro.Camera.position.distanceTo({ x: Origin[0], y: Origin[1], z: Origin[2] }) > 0.05, TouchOrigin));
    Verified('Touch release clears its held movement control', !(await MobilePage.locator('[data-movement="KeyW"]').evaluate(Button => Button.classList.contains('Active'))));
    await MobilePage.locator('#OrbitMode').tap();
    await MobilePage.locator('[data-level="2"]').tap();
    await Settle(MobilePage);
    Verified('Touch level navigation reaches the engineering deck', await MobilePage.evaluate(() => Ferro.Inspect().ActiveLevel === 2));
    await Mobile.close();

    Verified('Portable page makes no HTTP, HTTPS or CDN requests', NetworkRequests.every(Address => Address.startsWith('file:')));
    Verified('No JavaScript, shader compilation or missing-resource errors', Faults.length === 0);
    const Verification = {
        Result: 'Passed', Checks: Completed.length, Cases: Completed,
        Browser: await Browser.version(), Rendering: 'Chromium WebGL 2 / SwiftShader; not a physical-GPU benchmark',
        ConsoleWarnings: [...ConsoleWarnings], Faults, NetworkRequests,
        Screenshots: ['Production', 'Fabrication', 'Engineering', 'Gantry', 'RobotCalibration', 'NightShift', 'MobileProduction'],
        Scope: 'Kinematic visual environment; nominal equipment specifications; no structural, collision or industrial safety certification.'
    };
    writeFileSync(join(BrowserRoot, 'Verification.json'), JSON.stringify(Verification, null, 2) + '\n');
    const PublishedVerification = {
        ...Verification,
        HtmlSha256: createHash('sha256').update(readFileSync(join(RepositoryRoot, 'MegaPlant.html'))).digest('hex'),
        NetworkRequests: NetworkRequests.map(Address => Address.startsWith('file:') ? 'file:MegaPlant.html?capture=1' : Address),
        Captures: Verification.Screenshots.map(Name =>
        {
            const Bytes = readFileSync(join(ScreenshotRoot, `${Name}.png`));
            return { Name, Width: Bytes.readUInt32BE(16), Height: Bytes.readUInt32BE(20), Bytes: Bytes.length };
        })
    };
    writeFileSync(join(ScreenshotRoot, 'Verification.json'), JSON.stringify(PublishedVerification, null, 2) + '\n');
    console.log(JSON.stringify(Verification, null, 2));
}
catch (Error)
{
    console.error('FACTORY VALIDATION FAILED:', Error.message.slice(0, 1600));
    console.error('Browser errors:', Faults);
    writeFileSync(join(BrowserRoot, 'Verification.json'), JSON.stringify({ Result: 'Failed', Completed, Error: Error.message.slice(0, 1600), Faults }, null, 2));
    process.exitCode = 1;
}
finally
{
    await Browser.close();
}
