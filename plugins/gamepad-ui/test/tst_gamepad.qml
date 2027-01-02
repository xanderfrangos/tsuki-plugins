import QtQuick
import QtTest
import "../scene" as Gamepad
import "../scene/tsuki" as Shared
import "@TSUKI_URL@/ui/windows" as Stock

// Uses the launcher with a controller, with made-up PCs instead of a backend.
TestCase {
    id: test
    name: "GamepadUi"
    when: windowShown
    Component {
        id: launcher
        Mocks {
            id: mocks
            property alias window: main
            Gamepad.Main { id: main; startFullScreen: false; width: 1920; height: 1080; cliRequest: mocks.request; launcherPreferences: mocks.prefs; launcherUpdates: mocks.updates }
        }
    }
    Component {
        id: original
        Mocks {
            id: mocks
            property alias window: main
            Stock.Main { id: main; cliRequest: ({}); launcherPreferences: mocks.prefs; launcherUpdates: mocks.updates }
        }
    }
    property var services
    property var win
    property var backend
    function init() {
        services = createTemporaryObject(launcher, test);
        win = services.window; backend = services.backend;
        win.requestActivate();
        tryCompare(win, "active", true);
        tryCompare(item("pcGrid"), "columns", 5);
        waitForPolish(win);
    }
    // What Tsuki's program does with a controller button
    function pad(...buttons) {
        for (const button of buttons) {
            const key = win.helper?.readsControllers ? win.padKey("xbox", button) : win.routePadButton("xbox", button);
            if (key) keyClick(key);
            wait(0);
        }
    }
    function item(name) { return findChild(win.contentItem, name); }
    // Uses the made-up helper, which reads two controllers
    function hands() {
        services.keys = key => keyClick(key);
        win.helper = services.hands;
        tryVerify(() => backend.plugins.loaded);
        return services.hands;
    }
    function games() {
        return [{appid: "1", name: "Desktop", running: false, boxart: ""}, {appid: "2", name: "Night Signal", running: false, boxart: ""},
                {appid: "3", name: "Orbit Relay", running: false, boxart: ""}, {appid: "4", name: "Driftline", running: false, boxart: ""}];
    }
    function online() { for (const ep in backend.pcs) backend.availability(ep, ep === "192.0.2.12" ? "unavailable" : ep === "192.0.2.13" ? "candidate" : "paired", "abcd"); }
    function open(running) {
        online();
        item("pcGrid").currentIndex = 3; // Studio PC, last by name
        keyClick(Qt.Key_Return);
        compare(win.task, "ui-library-v3");
        const list = games();
        if (running) list[running - 1].running = true;
        backend.idle = !running;
        backend.snapshot("Studio PC", list, "2");
        backend.done(true);
        compare(win.route, "games");
    }
    function sheetRows() { return item("sheet").rows.map(row => row.label); }

    function test_pc_list() {
        const grid = item("pcGrid");
        compare(grid.view.count, 4);
        compare(grid.view.model.get(0).label, "Bedroom");
        verify(grid.activeFocus);
        compare(grid.currentIndex, 3, "starts on the last used PC");
        compare(grid.view.currentItem.face.says, "Checking...");
        online();
        compare(grid.view.currentItem.face.says, "Online");
        compare(grid.view.itemAtIndex(0).face.says, "Not paired");
        compare(grid.view.itemAtIndex(2).face.says, "Offline");
        pad("left", "left", "left");
        compare(grid.currentIndex, 0);
        pad("up");
        verify(!grid.activeFocus, "up from the first row goes to the top bar");
        pad("down");
        verify(grid.activeFocus);
        pad("right", "right"); // Office is off
        pad("south");
        verify(sheetRows().includes("Wake the PC"));
        pad("south");
        verify(backend.calls.includes("wake 192.0.2.12"));
        verify(!item("sheet").visible);
        tryVerify(() => grid.activeFocus, 1000, "focus returns to the list");
        pad("east");
        verify(item("sheet").visible, "back asks before exiting");
        pad("east");
        verify(!item("sheet").visible);
    }
    function test_pairing() {
        online();
        item("pcGrid").currentIndex = 0;
        pad("south");
        compare(win.task, "", "nothing is paired without asking");
        pad("south");
        compare(win.task, "pair");
        backend.pairingPin("4821");
        compare(item("sheet").big, "4821");
        backend.done(true);
        compare(win.task, "ui-library-v3", "a paired PC opens");
        backend.done(false);
        pad("east");
        compare(win.route, "pcs");
        backend.availability("192.0.2.13", "candidate", "");
        pad("south", "south", "east");
        verify(backend.calls.includes("cancel pair"));
        backend.message("Cancelled");
        backend.done(false);
        compare(win.task, "");
    }
    function test_add_by_address() {
        pad("up", "south");
        const keys = item("keypad");
        verify(keys.visible);
        pad("south", "right", "south", "south"); // 1 2 2
        compare(keys.value, "122");
        pad("left", "down", "down", "down", "down", "south"); // backspace
        compare(keys.value, "12");
        for (const c of ".0.0.9") keyClick(c);
        compare(keys.value, "12.0.0.9");
        keyClick(Qt.Key_Return);
        verify(!keys.visible);
        verify(backend.calls.includes("remember 12.0.0.9") && backend.calls.includes("check 12.0.0.9"));
        backend.availability("12.0.0.9", "unavailable", "");
        verify(win.note.includes("didn't answer"));
    }
    function test_play() {
        open();
        const grid = item("gameGrid");
        tryVerify(() => grid.activeFocus);
        compare(grid.currentIndex, 1, "starts on the last game");
        pad("right", "south");
        compare(win.task, "stream");
        compare(backend.lastArgs[0], "3");
        compare(backend.lastArgs[1], "--launch");
        verify(win.sessionOwnsInput);
        compare(win.routePadButton("xbox", "south"), 0, "controllers are the stream's now");
        backend.stageChanged("Connecting");
        backend.streamConnected();
        verify(!win.visible, "the launcher hides behind the stream");
        backend.done(true);
        verify(win.visible);
        compare(win.task, "refresh-library");
        const list = games(); list[2].running = true;
        backend.snapshot("Studio PC", list, "1");
        backend.done(true);
        compare(grid.currentIndex, 2, "a refresh keeps the place in the list");
        win.requestActivate();
        tryCompare(win, "active", true);
        tryVerify(() => grid.activeFocus);
        pad("south");
        compare(sheetRows()[0], "Resume");
        pad("south");
        compare(backend.lastArgs[1], "--resume");
        backend.message("The PC went away");
        backend.done(false);
        compare(win.note, "The PC went away", "an error stays on screen while the list refreshes");
    }
    function test_steam_overlay_message() {
        const overlay = "ERROR: ld.so: object '/home/deck/.local/share/Steam/steamrt32/gameoverlayrenderer.so' from LD_PRELOAD cannot be preloaded (wrong ELF class: ELFCLASS32): ignored.";
        open();
        win.note = "";
        backend.message(overlay);
        compare(win.note, "", "Steam's overlay is not an error");
        backend.message("The PC went away");
        backend.message(overlay);
        compare(win.note, "The PC went away", "a real error stays");
        backend.exported(false, overlay + "\n" + overlay + "\nThe disk is full");
        compare(win.note, "The disk is full");
        backend.exported(false, overlay);
        verify(win.note.includes("Could not export"));
        backend.calibration.message = overlay + "\nNo decoder";
        compare(item("calibration").message, "No decoder");
        backend.calibration.message = overlay;
        verify(item("calibration").message.includes("didn't work"));
        backend.calibration.message = "";
        compare(item("calibration").message, "");
        backend.message("ERROR: ld.so: object 'other.so' from LD_PRELOAD cannot be preloaded: ignored.");
        verify(win.note.includes("other.so"), "only the overlay is left out");
    }
    function test_another_game_is_running() {
        open(3);
        pad("south");
        compare(sheetRows()[0], "Quit and play");
        pad("south");
        compare(win.task, "ui-quit-session-v1");
        compare(backend.lastArgs[0], "3");
        backend.done(true);
        compare(win.task, "refresh-library");
        backend.snapshot("Studio PC", games(), "2");
        backend.done(true);
        compare(win.task, "stream");
        compare(backend.lastArgs[0], "2");
        keyClick(Qt.Key_Escape);
        verify(backend.calls.includes("disconnect"));
    }
    function test_hide_and_direct() {
        open();
        tryVerify(() => item("gameGrid").activeFocus);
        pad("west");
        const rows = sheetRows();
        const hide = rows.indexOf("Hide from the list");
        for (let i = 0; i < hide; ++i) pad("down");
        pad("south");
        compare(item("gameGrid").view.count, 3);
        compare(backend.hidden[0], "2");
        pad("east");
        backend.direct = "4";
        pad("south");
        backend.snapshot("Studio PC", games(), "1");
        backend.done(true);
        compare(win.task, "stream", "the chosen game starts with the PC");
        compare(backend.lastArgs[0], "4");
    }
    function test_controllers() {
        compare(win.hasControllersPage, false, "no page before the plugin is known");
        const pads = hands();
        verify(win.hasControllersPage);
        compare(win.routePadButton("xbox", "south"), 0, "Tsuki's controller buttons would come twice");
        verify(pads.active && !pads.released);
        win.go("controllers");
        const list = item("controllersPage").view;
        verify(list.activeFocus);
        compare(list.count, 2);
        const says = () => pads.controllers.map(pad => pad.name.split(" ")[0] + " " + pad.player).join(", ");
        pads.press("playstation", "south");
        verify(backend.calls.includes("identify a"));
        compare(list.hint, "Identify");
        for (const b of ["right", "right"]) pads.press("playstation", b); // over the switch to the arrow down, since up can't be used
        compare(item("controllersPage").column, 3);
        pads.press("playstation", "south");
        compare(says(), "Xbox 1, DualSense 2");
        compare(list.currentIndex, 1, "focus goes along with the controller");
        compare(item("controllersPage").column, 2, "on the button that still works");
        pads.press("playstation", "left"); pads.press("playstation", "south");
        compare(says(), "Xbox 1, DualSense 0");
        compare(list.hint, "Turn on");
        pads.press("playstation", "up"); pads.press("playstation", "left");
        compare(item("controllersPage").column, 1, "a controller that can't rumble has no Identify");
        pads.controllers = [pads.controllers[0]];
        compare(list.count, 1);
        pads.controllers = [];
        compare(list.count, 0);
        pads.press("playstation", "east");
        compare(win.route, "pcs");
        compare(win.trail.length, 1);
    }
    function test_helper_while_streaming() {
        const pads = hands();
        open();
        tryVerify(() => item("gameGrid").activeFocus);
        pads.press("xbox", "right"); pads.press("xbox", "right", true);
        compare(item("gameGrid").currentIndex, 3, "holding a direction moves on");
        pads.press("xbox", "south");
        compare(win.task, "stream");
        pads.press("xbox", "south");
        verify(!backend.calls.includes("disconnect"));
        pads.press("xbox", "east");
        verify(backend.calls.includes("disconnect"), "B cancels a stream that is starting");
        backend.streamConnected();
        verify(pads.released && !pads.active, "the stream gets the controllers");
        pads.press("xbox", "east");
        backend.done(true);
        verify(!pads.released);
    }
    function test_top_bar() {
        open();
        tryVerify(() => item("gameGrid").activeFocus);
        compare(item("title").text.replace(/<[^>]*>/g, ""), "Computers  ›  Studio PC");
        pad("up", "right");
        pad("down");
        verify(item("gameGrid").activeFocus);
        compare(win.held.hint, "Play");
        pad("up", "left", "left", "left", "left");
        compare(win.held.hint, "Select");
        pad("south");
        compare(win.route, "pcs", "the button at the far left goes back");
        keyClick(Qt.Key_F1);
        verify(item("sheet").text.includes("Select"));
        pad("down", "south");
        verify(backend.calls.includes("setup guide"));
    }
    function test_backdrop() {
        const backdrop = item("backdrop"), art = "@TSUKI_URL@/ui/windows/tests/covers/orbit-relay.svg";
        backdrop.art = art;
        tryVerify(() => backdrop.front?.art === art);
        // Qt loads pictures at the lowest priority, which takes long while other tests keep every core busy
        tryVerify(() => backdrop.front.ready && backdrop.front.opacity > 0, 60000, "the picture shows");
    }
    function test_saving_plugin_settings() {
        tryVerify(() => backend.plugins.loaded);
        const store = win.plugins, scaler = "core.video-draw.xanderfrangos.scaler", menu = "core.video-draw.xanderfrangos.moonlight-menu";
        verify(store.runs(scaler));
        store.set(scaler, "upscaler", "MAKO");
        store.set(scaler, "dithering", "Fast");
        store.set(menu, "shortcut", "Hold Select");
        compare(store.value(scaler, "upscaler"), "MAKO", "shows at once");
        tryVerify(() => !store.waiting.length && !store.saving.length);
        compare(backend.plugins.saves.length, 3);
        compare(JSON.stringify(backend.plugins.saves[1]), JSON.stringify([scaler, {upscaler: "MAKO", dithering: "Fast"}]), "keeps what was saved before");
        store.set(scaler, "upscaler", "FSR1");
        tryCompare(backend.plugins, "busy", false);
        tryVerify(() => !store.saving.length);
        compare(JSON.stringify(backend.plugins.saves[3][1]), JSON.stringify({dithering: "Fast"}), "a default isn't kept");
        backend.plugins.refuse = true;
        store.set(scaler, "dithering", "Balanced");
        tryVerify(() => win.note.includes("Something else"));
        tryVerify(() => backend.calls.filter(c => c === "plugins state").length === 2, 1000, "reads again after a refusal");
        compare(store.value(scaler, "dithering"), "Fast");
        store.set(menu, "enabled", false);
        verify(!store.runs(menu), "a plugin that is off isn't in the stream");
    }
    // Goes to a row of the settings page the way a controller would
    function row(key) {
        const page = item("settingsPage"), to = page.rows.findIndex(row => row.key === key);
        verify(to >= 0, "there is a row " + key);
        for (let i = 0; i < 200 && page.view.currentIndex !== to; ++i) keyClick(page.view.currentIndex < to ? Qt.Key_Down : Qt.Key_Up);
        compare(page.row.key, key);
        return page.row;
    }
    function rowKeys() { return item("settingsPage").rows.map(row => row.key); }
    function saved(ep) { return backend.videoProfile(ep); }
    readonly property string studio: "192.0.2.10"
    readonly property string living: "192.0.2.11"
    function test_settings() {
        online();
        pad("north");
        compare(win.route, "settings");
        const list = item("settingsList"), page = item("settingsPage");
        verify(list.activeFocus);
        compare(page.row.key, "size");
        pad("right");
        compare(backend.profiles[""].width, 1920);
        verify(!backend.profiles[studio], "a PC without settings follows by itself");
        row("kbps"); pad("right");
        compare(saved("").kbps, 20000, "from automatic to the value it stood for");
        pad(...Array(12).fill("left"));
        compare(saved("").kbps, 0, "left of the lowest bitrate is automatic");
        pad("south"); // type it
        for (const c of "72.5") keyClick(c);
        keyClick(Qt.Key_Return);
        compare(saved("").kbps, 72500);
        row("hdr"); pad("south");
        verify(!saved("").hdr, "HDR waits for a codec that has it");
        row("codec"); pad("south");
        compare(sheetRows().join(), "Automatic,H.264,HEVC,AV1,PyroWave");
        pad("down", "down", "south");
        row("hdr"); pad("south");
        compare(saved("").codec, "hevc10");
        row("rate"); pad("south", "up", "up", "up", "up", "up", "up");
        pad(...Array(8).fill("down"), "south"); // Other...
        for (const c of "75") keyClick(c);
        keyClick(Qt.Key_Return);
        compare(saved("").fpsPreset + saved("").fps, "custom75");
        verify(!rowKeys().includes("vrrBuffer"));
        row("vrr"); pad("south");
        verify(rowKeys().includes("vrrBuffer"));
        compare(page.row.key, "vrr", "focus stays when rows come and go");
        row("vrrPreset"); pad("right");
        compare(backend.vrr(""), Qt.platform.os === "linux" ? "1,16ms,9995,120,500,1" : "1,16ms,9995,300,500,1");
        row("vrrBuffer"); pad("left");
        compare(backend.vrr("").split(",")[1], "15ms");
        compare(page.row.text, "15 ms");
        compare(page.rows.find(row => row.key === "vrrPreset").value, "custom");
        row("grayscale"); pad("south");
        verify(backend.preference(studio, "grayscale") || backend.calls.includes("flag  grayscale true"));
        keyClick(Qt.Key_PageDown);
        compare(page.row.key, "display", "L1 and R1 go from section to section");
        keyClick(Qt.Key_PageUp);
        compare(page.row.key, "size");
        pad("up");
        verify(!list.activeFocus);
        pad("east");
        compare(win.route, "pcs");
    }
    function test_settings_for_one_pc() {
        backend.profiles = {"192.0.2.11": {width: 1280, height: 720, fps: 60, fpsPreset: "fixed", codec: "av1", custom: "kept"}};
        online();
        pad("west"); // Studio PC's menu
        verify(sheetRows().includes("Stream settings for this PC"));
        item("sheet").pick(sheetRows().indexOf("Stream settings for this PC"));
        compare(win.route, "settings");
        verify(item("title").text.includes("Settings for Studio PC"));
        const page = item("settingsPage");
        verify(!rowKeys().includes("motion"), "only what a PC can have");
        compare(page.model.status(page.row), "Uses the global setting");
        row("codec"); pad("right", "right");
        compare(saved(studio).codec, "hevc");
        compare(page.model.status(page.row), "Set for this PC. Global setting: Automatic");
        verify(!backend.profiles[""], "other PCs aren't touched");
        verify(page.resettable);
        pad("east");
        // All PCs
        pad("north");
        row("channels"); pad("right");
        compare([studio, living, ""].map(ep => saved(ep).channels).join(), "6,6,6", "PCs that had the same go along");
        compare(saved(living).custom, "kept", "also what we don't know");
        row("codec");
        compare(page.model.elsewhere(page.row), "Different for Studio PC, Living Room.");
        pad("right");
        compare([studio, living, ""].map(ep => saved(ep).codec).join(), "hevc,av1,h264", "PCs that had another keep it");
        pad("east", "west");
        item("sheet").pick(sheetRows().indexOf("Stream settings for this PC"));
        row("codec"); pad("west");
        compare(saved(studio).codec, "h264", "back to the global setting");
        compare(page.model.status(page.row), "Uses the global setting");
    }
    function test_settings_for_one_game() {
        open();
        const pads = hands();
        tryVerify(() => item("gameGrid").activeFocus);
        pads.press("xbox", "west");
        item("sheet").pick(sheetRows().indexOf("Stream settings for this game"));
        verify(item("title").text.includes("Settings for Night Signal"));
        const page = item("settingsPage");
        row("vsync"); pads.press("xbox", "south");
        row("size"); pads.press("xbox", "right"); pads.press("xbox", "right");
        compare(JSON.stringify(pads.files.games), JSON.stringify({abcd: {"2": {name: "Night Signal", settings: {vsync: false, size: "2560x1440"}}}}));
        compare(page.model.status(page.row), "Set for this game. PC setting: 1280 × 720");
        verify(!backend.profiles[studio]);
        pads.press("xbox", "west");
        compare(Object.keys(pads.files.games.abcd["2"].settings).join(), "vsync");
        pads.press("xbox", "east");
        pads.press("xbox", "south");
        verify(backend.lastArgs.includes("--presentation=fullscreen,0,0"), "the game's");
        verify(backend.lastArgs.includes("--mode=1280x720x60"), "and the PC's");
        backend.streamConnected(); backend.done(true); backend.done(true);
        pads.press("xbox", "right"); pads.press("xbox", "south");
        verify(backend.lastArgs.includes("--presentation=fullscreen,1,0"), "another game isn't affected");
    }
    function test_changed_in_the_stream() {
        open();
        const pads = hands();
        tryVerify(() => item("gameGrid").activeFocus);
        win.scopes.save({kind: "game", endpoint: studio, identity: "abcd", id: "2", name: "Night Signal"}, Object.assign(win.scopes.values({kind: "pc", endpoint: studio}), {vsync: false}));
        pads.press("xbox", "south");
        compare(pads.told.app + pads.told.name + pads.told.default_bitrate + pads.told.vrr_possible, "2Night Signal10000true");
        backend.streamConnected();
        pads.wants = {bitrate: 30000, vsync: true};
        backend.done(true);
        compare(win.task, "refresh-library");
        const list = games(); list[1].running = true;
        backend.snapshot("Studio PC", list, "2");
        backend.done(true);
        compare(win.task, "stream", "it connects again");
        verify(backend.lastArgs.includes("--resume") && backend.lastArgs.includes("--bitrate=30000") && backend.lastArgs.includes("--presentation=fullscreen,1,0"));
        verify(!backend.profiles[studio], "the PC's settings stay");
        compare(JSON.stringify(pads.files.games.abcd["2"].settings), '{"kbps":30000}', "V-Sync was the game's, and now is like the PC's again");
        backend.streamConnected(); backend.done(true); backend.done(true);
        compare(win.task, "", "only once");
    }
    function test_plugin_settings() {
        tryVerify(() => backend.plugins.loaded);
        pad("north");
        const has = key => rowKeys().includes(key), scaler = "core.video-draw.xanderfrangos.scaler/", graphs = "core.video-draw.xanderfrangos.graphs/", menu = "core.video-draw.xanderfrangos.moonlight-menu/";
        const heads = () => item("settingsPage").sections.join();
        compare(heads(), "Video,Display and timing,Timestamp pacing,Scaling and picture,Audio,Game PC,Mouse and keyboard,Controllers,Stats and graphs,In-stream menu,Interface,Network,Diagnostics,About");
        verify(has(scaler + "fsr1_sharpness") && !has(scaler + "mako_sharpness") && !has(scaler + "temporal"));
        row(scaler + "upscaler"); pad("right");
        verify(has(scaler + "mako_sharpness") && !has(scaler + "fsr1_sharpness"), "the sharpness of the one in use");
        row(scaler + "mako_sharpness"); pad("left");
        row(menu + "shortcut"); pad("south", "down", "south");
        row(graphs + "enabled"); pad("south");
        verify(has(graphs + "enabled") && !has(graphs + "chips"), "only the switch of a plugin that is off");
        tryVerify(() => !win.plugins.waiting.length && !win.plugins.saving.length);
        const kept = id => backend.plugins.settingsPages.find(page => page.id === id.slice(0, -1)).config;
        compare(kept(scaler).upscaler + kept(scaler).mako_sharpness + kept(menu).shortcut + kept(graphs).enabled, "MAKO75Start+Selectfalse");
        // Without our plugins
        backend.plugins.settingsPages = [];
        compare(heads(), "Video,Display and timing,Audio,Game PC,Mouse and keyboard,Controllers,Stats and graphs,Interface,Network,Diagnostics,About");
        compare(rowKeys().filter(key => key.includes("/")).length, 0);
    }
    // On Linux our plugins take the place of parts of Tsuki, which has no settings for them
    function test_own_parts() {
        const time = "core.vrr.xanderfrangos.timestamp", sound = "core.audio-output.xanderfrangos.buffer", fsr = "core.video-repair.fsr3", vrr = "core.vrr", made = backend.plugins;
        tryVerify(() => made.loaded);
        const others = ["timestamp-pacing/video-pacing.xanderfrangos.timestamp", "audio-buffer/audio-output.xanderfrangos.buffer"].map(made.read);
        const smoothing = {id: fsr, name: "FSR Frame Smoothing", contract: "video-repair/1", settings: [{key: "enabled", kind: "boolean", label: "Enable", help: "", default: false, choices: []}], config: {enabled: true}, overridden: [], revision: "0".repeat(64), invalid: false};
        made.settingsPages = [smoothing];
        made.providers = [{id: vrr, name: "VRR", contract: "video-pacing/1", version: "1.9.7", packaged: true}, {id: fsr, name: "FSR", contract: "video-repair/1", version: "0.3.22", packaged: true}, {id: "core.opus-sdl", name: "Opus", contract: "audio-output/1", version: "7.0.0-dev.0", packaged: false}];
        win.plugins.linux = true;
        const files = hands().files, store = win.plugins;
        win.openSettings();
        const at = key => item("settingsPage").rows.find(row => row.key === key);
        verify(!store.page(time) && !store.page(sound), "Tsuki's parts are in place");
        verify(at(fsr + "/enabled").value);
        made.providers = made.providers.map(p => p.id === fsr ? p : Object.assign({}, p, {version: "100.20261225.120000", packaged: true}));
        verify(store.page(time) && store.page(sound));
        verify(!at(time + "/pacing").value && !at(time + "/smoothing") && !at("pacing").off);
        row(time + "/pacing"); pad("south");
        settled();
        verify(at(time + "/pacing").value && at(time + "/smoothing"));
        verify(at(fsr + "/enabled").value, "both can be on");
        verify(at("pacing").off, "Timestamp Pacing does that");
        compare(JSON.stringify(files.settings), JSON.stringify({[time]: {pacing: true}}));
        row(time + "/smoothing"); pad("right");
        row(sound + "/buffer"); pad("right", "right");
        compare(JSON.stringify(files.settings), JSON.stringify({[time]: {pacing: true, smoothing: "Standard"}, [sound]: {buffer: "15 ms"}}));
        row(time + "/smoothing"); pad("left");
        compare(files.settings[time].smoothing, undefined, "a default isn't kept");
        pad("right");
        row(fsr + "/enabled"); pad("south");
        settled();
        verify(!at(fsr + "/enabled").value && at(time + "/pacing").value);
        row(time + "/pacing"); pad("south");
        settled();
        verify(!at(time + "/pacing").value && !at(time + "/smoothing") && files.settings[time].smoothing === "Standard");
        files.settings = {[time]: {smoothing: "Off"}, other: {kept: 1}}; // changed by a stream
        store.set(time, "pacing", true);
        compare(JSON.stringify(files.settings), JSON.stringify({[time]: {smoothing: "Off", pacing: true}, other: {kept: 1}}), "keeps what something else changed");
        // The same keys and limits as the Windows plugins, which read them with the same code
        for (const page of store.own) {
            const other = others.find(o => o.id === page.id);
            for (const s of page.settings) {
                const o = other.settings.find(one => one.key === s.key);
                verify(o && o.kind === s.kind, page.id + " " + s.key);
                if (s.key !== "pacing") compare(s.default, o.default);
                compare([s.min, s.max].join(), [o.min, o.max].join());
                if (s.kind === "choice" && s.key !== "backend") compare(s.choices.join(), o.choices.join());
            }
        }
    }
    // Tsuki on Linux only asks for a time with VRR, or with V-Sync and frame pacing. On Windows that stays the user's choice
    function test_pacing_is_asked_for_data() {
        return [
            {tag: "off", on: false, profile: {}, ends: ",1,0"}, {tag: "as a plugin, off", plugin: true, on: false, profile: {}, ends: ",1,0"},
            {tag: "as a plugin, on", plugin: true, on: true, profile: {}, ends: Qt.platform.os === "linux" ? ",1,1" : ",1,0"}, {tag: "on", on: true, profile: {}, ends: Qt.platform.os === "linux" ? ",1,1" : ",1,0"},
            {tag: "without V-Sync", on: true, profile: {vsync: false}, ends: ",0,0"},
            {tag: "Ultra Low Latency", on: true, profile: {ultraLowLatency: true}, ends: ",1,0"},
            {tag: "VRR", on: true, profile: {}, vrr: "1,1000,9950,120,500,1", ends: ",1,0"}
        ];
    }
    function test_pacing_is_asked_for(data) {
        const time = "core.vrr.xanderfrangos.timestamp";
        backend.profiles = {"192.0.2.10": data.profile}; backend.vrrSaved = data.vrr ? {"192.0.2.10": data.vrr} : {};
        const files = hands().files;
        if (data.plugin) backend.plugins.settingsPages = backend.plugins.settingsPages.map(p => p.id === time ? Object.assign({}, p, {config: Object.assign({}, p.config, {pacing: data.on})}) : p);
        else {
            backend.plugins.providers = [{id: "core.vrr", name: "VRR", contract: "video-pacing/1", version: "100.20261225.120000", packaged: true}];
            files.settings = {[time]: {pacing: data.on}};
        }
        win.plugins.refresh();
        open();
        win.play("2");
        verify(backend.lastArgs.find(one => one.startsWith("--presentation=")).endsWith(data.ends), backend.lastArgs.join(" "));
    }
    function settled() { tryVerify(() => !backend.plugins.busy && !win.plugins.asking && !win.plugins.queue.length && !win.plugins.waiting.length && !win.plugins.saving.length); wait(0); }
    function plugins() { win.go("plugins"); settled(); const page = item("pluginsPage"); verify(page.view.activeFocus); return page; }
    function choose(label) { const rows = sheetRows(); verify(rows.includes(label), label + " in " + rows); item("sheet").pick(rows.indexOf(label)); }
    function plugin(page, title) { page.view.currentIndex = page.rows.findIndex(row => row.title === title); compare(page.row.title, title); return page.row; }
    function test_plugins() {
        const page = plugins(), titles = () => page.rows.map(row => row.title).join(), asked = what => backend.calls.includes("plugins " + what);
        compare(page.rows[0].title + page.rows[0].state, "Controller inputNeeds a choice", "an open question comes first");
        pad("south");
        compare(item("sheet").rows.length, 2);
        pad("south");
        settled();
        verify(asked("choose controllers core.controller-source.xanderfrangos.pads"));
        verify(!titles().includes("Controller input"));
        // One from a repository
        plugin(page, "Shadow Lift"); compare(page.row.state, "Update available");
        pad("left"); settled();
        verify(asked("disable some.lift") && page.row.on === false);
        pad("right"); settled();
        verify(page.row.on === true);
        pad("south"); choose("Update to 1.1"); settled();
        verify(asked("update some.lift"));
        pad("south"); choose("Uninstall..."); pad("south");
        verify(!asked("uninstall some.lift"), "Cancel comes first");
        pad("south"); choose("Uninstall..."); choose("Uninstall"); settled();
        verify(asked("uninstall some.lift") && !titles().includes("Shadow Lift"));
        // One whose update may do something else
        plugin(page, "Evening Tint"); pad("south"); choose("Update to 1.1");
        verify(item("sheet").text.includes("video frames") && item("sheet").text.includes("brightness"), "says what it may do, and could do before");
        pad("south"); settled();
        verify(!backend.calls.some(call => call.startsWith("plugins update some.tint")), "Cancel comes first");
        pad("south"); choose("Update to 1.1"); choose("Update"); settled();
        verify(asked("update some.tint " + "d".repeat(64)));
        // One of ours
        plugin(page, "In-Stream Menu (xanderfrangos)");
        pad("south");
        compare(win.route, "plugin");
        verify(item("title").text.includes("In-Stream Menu"));
        const settings = item("settingsPage");
        compare(settings.rows.length, 4);
        pad("down", "right"); settled();
        compare(settings.row.text, "Start+Select");
        verify(settings.resettable);
        pad("west"); settled();
        compare(settings.row.text, "Start+Select+L1+R1", "back to its default");
        pad("east");
        compare(win.route, "plugins");
        // Getting one
        pad("r");
        compare(page.tab, 1);
        pad("south"); pad("south"); settled();
        verify(asked("install https://example.org/c some.paper") && titles() === "Old Thing");
        verify(page.said.includes("Evening Paper"));
        pad("south");
        verify(!sheetRows().includes("Install"));
        pad("east", "r");
        compare(titles().split(",")[0], "Controller input");
        plugin(page, "Video decoder"); pad("south");
        verify(item("sheet").text.includes("video-decode/1"));
        pad("east", "l", "l");
        verify(titles().includes("Evening Paper"));
        backend.plugins.refuse = true;
        plugin(page, "Evening Paper"); pad("right"); settled();
        verify(page.said.includes("Something else"), "says what went wrong");
        verify(page.row.on === false);
    }
    function test_grayscale_conflict() {
        backend.flags = {grayscale: true};
        const page = plugins();
        plugin(page, "Shadow Lift");
        verify(page.row.attention && page.row.text.includes("Grayscale"));
        pad("left"); settled(); pad("right"); settled();
        verify(page.row.on === false, "can't be turned on again");
    }
    function test_repositories() {
        const page = plugins();
        pad("r", "r", "r");
        compare(page.rows.map(row => row.title).join(), "Add a repository,Moonlight Collection");
        pad("south");
        const text = item("textPad");
        verify(text.visible && !text.usable);
        pad("right", "left", "south"); // q
        compare(item("textPadInput").text, "https://q");
        for (const c of ".org/Kit") keyClick(c);
        keyClick(Qt.Key_Backspace); keyClick("t");
        compare(item("textPadInput").text, "https://q.org/Kit");
        keyClick(Qt.Key_Return);
        settled();
        verify(backend.calls.includes("plugins preview https://q.org/Kit"));
        compare(item("sheet").title, "Trust Kit?");
        verify(item("sheet").text.includes("cccc"));
        pad("south"); settled();
        verify(!backend.calls.some(call => call.startsWith("plugins trust")), "Cancel comes first");
        compare(page.rows.length, 2);
        page.addRepository("https://q.org/Kit");
        pad("north"); // Done
        settled(); choose("Trust and add"); settled();
        verify(backend.calls.includes("plugins trust https://q.org/Kit " + "c".repeat(64)));
        plugin(page, "Kit"); pad("south"); choose("Remove..."); choose("Remove"); settled();
        compare(page.rows.length, 2);
        pad("down", "south");
        verify(!sheetRows().includes("Remove..."), "Tsuki's own stays");
    }
    function test_text_pad() {
        let got = "";
        const text = item("textPad"), at = () => text.lines[text.line][text.key].text;
        text.ask({title: "Name", valid: name => name.length > 1, then: name => got = name});
        pad("south", "down", "down", "down");
        compare(at(), "⇧");
        pad("south", "up"); compare(at(), "Z"); pad("south"); compare(at(), "z", "one capital");
        pad("down", "right", "right"); compare(at(), "Space"); pad("south", "west");
        compare(item("textPadInput").text, "qZ", "X deletes");
        pad("right", "right"); compare(at(), "Done"); pad("up"); compare(at(), "_", "goes to the closest key"); pad("down");
        compare(at(), "Done");
        pad("south");
        compare(got, "qZ"); verify(!text.visible);
    }
    function test_pc_actions() {
        online();
        backend.infos = {"192.0.2.10": {name: "STUDIO", mac: "02:00:00:00:00:01", sleep: true}};
        pad("west"); choose("Details");
        verify(item("sheet").text.includes("STUDIO") && item("sheet").text.includes("192.0.2.10") && item("sheet").text.includes("MAC: 02:00"));
        pad("south", "west"); choose("Rename...");
        keyClick("!"); keyClick(Qt.Key_Return);
        verify(backend.calls.includes("remember 192.0.2.10"));
        compare(win.pcName(studio), "Studio PC!");
        pad("west"); choose("Test the network");
        compare(win.task, "test-network");
        backend.message("Everything arrived."); backend.done(true);
        compare(item("sheet").text, "Everything arrived.");
        pad("south", "west"); choose("Put the PC to sleep..."); pad("south");
        compare(win.task, "", "Cancel comes first");
        pad("west"); choose("Put the PC to sleep..."); choose("Put to sleep");
        compare(win.task, "ui-library-v3");
        backend.snapshot("Studio PC", games(), "2"); backend.done(true);
        compare(win.task, "sleep"); compare(win.route, "pcs");
        backend.done(true);
        verify(win.note.includes("going to sleep"));
    }
    function test_calibration() {
        backend.profiles = {"": {codec: "pyrowave", fps: 120, fpsPreset: "fixed"}};
        online();
        pad("west"); choose("Stream settings for this PC");
        row("calibrate"); pad("south");
        const page = item("calibration"), bridge = backend.calibration, cell = (tier, more) => Object.assign({state: "measured", wire: 400000, tier: tier, quality: 0}, more);
        verify(page.visible);
        verify(backend.calls.includes("calibrate 192.0.2.10 abcd 120 1"));
        pad("up", "right");
        verify(backend.calls.includes("calibrate 192.0.2.10 abcd 120 2"));
        pad("down", "right", "south");
        verify(!backend.calls.includes("test decoder"), "the network first");
        pad("left", "south");
        verify(backend.calls.includes("test bandwidth"));
        compare(page.buttons[0].label, "Stop");
        bridge.busy = false; bridge.bandwidthReady = true; bridge.budget = {rate: 900000, received: 10, expected: 10, usable: 800000, target: 500000, pace: 900};
        pad("right", "south");
        verify(backend.calls.includes("test decoder") && page.second);
        bridge.busy = false; bridge.resultsReady = true; bridge.cells = Array.from({length: 16}, (_, i) => i === 5 ? cell(0) : i === 6 ? cell(1, {quality: 1}) : {state: "hdr"});
        pad("up", "up", "up", "up"); // 4K
        compare(page.row, 0); pad("south");
        verify(!backend.calls.some(call => call.startsWith("apply")), "only formats that were measured");
        pad("down", "right");
        compare(page.says(page.cell(1, 2)), "Needs VRR · less detail");
        pad("south");
        verify(backend.calls.includes("apply 5") && !page.visible);
        verify(win.note.includes("Saved for Studio PC"));
        verify(item("settingsList").activeFocus);
        row("calibrate"); pad("south", "east");
        verify(!page.visible && backend.calls.includes("calibration closed"));
        compare(win.route, "settings");
    }
    function test_update_notice() {
        const pills = () => { const all = []; pad("up"); for (let i = 0; i < 9; ++i) pad("left"); for (let i = 0; i < 9; ++i) { if (!all.includes(win.activeFocusItem.text)) all.push(win.activeFocusItem.text); pad("right"); } pad("down"); return all; };
        verify(!pills().includes("Update"));
        services.updates.pendingVersion = "9"; services.updates.stateName = "Available";
        verify(pills().includes("Update"));
        pad("up"); for (let i = 0; i < 9; ++i) pad("left");
        pad("south");
        compare(item("sheet").title, "Tsuki 9 is available");
        pad("south");
        verify(backend.calls.includes("download"));
    }
    // Commands
    property var exits: []
    function command(request, busy) {
        services.destroy(); wait(0);
        services = createTemporaryObject(launcher, test, {request: request});
        win = services.window; backend = services.backend; exits = [];
        win.commands.exit = code => exits = exits.concat([code]);
        win.requestActivate(); tryCompare(win, "active", true);
        wait(0);
        if (request.command === "pair") return;
        if (!request.endpoint) { online(); keyClick(Qt.Key_Return); }
        tryCompare(win, "task", "ui-library-v3");
        const list = games();
        if (busy) list[busy - 1].running = true;
        backend.idle = !busy;
        backend.snapshot("Studio PC", list, "2"); backend.done(true);
    }
    function test_command_start() {
        command({command: "start", endpoint: "192.0.2.10", selector: "Orbit Relay"});
        compare(win.task, "stream"); compare(backend.lastArgs[0], "3");
        backend.streamConnected(); backend.done(true);
        compare(exits.join(), "0", "closes after the stream");
        command({command: "start", endpoint: "192.0.2.10", selector: "2"});
        compare(backend.lastArgs[0], "2", "by number");
        backend.message("No picture."); backend.done(false);
        compare(item("sheet").text, "No picture."); compare(exits.length, 0);
        pad("south"); compare(exits.join(), "1");
        command({command: "start", endpoint: "", selector: "Nothing"});
        verify(item("sheet").text.includes("no game called Nothing"));
        pad("east"); compare(exits.join(), "1");
        command({command: "start", endpoint: "192.0.2.10", selector: "Desktop"}, 3);
        compare(sheetRows().join(), "Quit and play,Cancel");
        pad("down", "south"); compare(exits.join(), "1");
    }
    function test_command_start_with_other_settings() {
        command({command: "start", endpoint: "192.0.2.10", selector: "Orbit Relay"});
        win.helper = services.hands;
        backend.streamConnected();
        services.hands.wants = {bitrate: 30000};
        backend.done(true);
        compare(exits.length, 0, "it isn't over yet"); compare(win.task, "refresh-library");
        const list = games(); list[2].running = true;
        backend.snapshot("Studio PC", list, "3"); backend.done(true);
        compare(win.task, "stream"); verify(backend.lastArgs.includes("--bitrate=30000"));
        backend.streamConnected(); backend.done(true);
        compare(exits.join(), "0");
    }
    function test_command_quit_and_pair() {
        command({command: "quit", endpoint: "192.0.2.10"}, 3);
        compare(item("sheet").title, "Quit Orbit Relay?");
        pad("south"); compare(win.task, "ui-quit-session-v1"); backend.done(true);
        compare(item("sheet").text, "The game was quit."); pad("south"); compare(exits.join(), "0");
        command({command: "quit", endpoint: "192.0.2.10"});
        verify(item("sheet").text.includes("Nothing is running")); pad("south"); compare(exits.join(), "1");
        command({command: "pair", endpoint: "192.0.2.77"});
        tryCompare(win, "task", "pair");
        backend.pairingPin("4821"); compare(item("sheet").big, "4821");
        backend.done(true);
        verify(item("sheet").text.includes("Paired with")); pad("south"); compare(exits.join(), "0");
        command({command: "pair", endpoint: "nonsense"});
        verify(item("sheet").text.includes("valid address"));
    }
    function test_menu_tip() {
        tryVerify(() => backend.plugins.loaded);
        open(); win.play("2");
        const tip = item("menuTip");
        Shared.LauncherNavigation.inputMethod = "controller";
        compare(tip.text, "Start+Select+L1+R1 opens the menu.");
        win.plugins.set("core.video-draw.xanderfrangos.moonlight-menu", "shortcut", "Hold Select");
        compare(tip.text, "Hold Select to open the menu.");
        Shared.LauncherNavigation.inputMethod = "keyboard";
        compare(tip.text, "Ctrl+Alt+Shift+O opens the menu.");
        backend.plugins.settingsPages = [];
        compare(tip.text, "Ctrl+Alt+Shift+Q disconnects.");
    }
    // Whatever is pressed, there are no script errors and something has the focus
    function test_random_presses_data() { return [{tag: "seed 1", seed: 1}, {tag: "seed 2", seed: 2}, {tag: "seed 3", seed: 3}, {tag: "in the sandbox", seed: 4, away: true}, {tag: "with Tsuki's settings for games", seed: 5, keeps: true}]; }
    function test_random_presses(data) {
        failOnWarning(/Error|binding loop|undefined|Cannot|Unable/i);
        let state = data.seed * 7919;
        const next = below => { state = (state * 48271) % 2147483647; return state % below; }, seen = new Set(), pressed = [];
        const buttons = ["up", "down", "down", "left", "right", "right", "south", "south", "south", "west", "north", "east", "l", "r"];
        hands(); if (data.away) asked(); else if (data.keeps) backend.actions = backend.asker;
        online();
        backend.profiles = {"": {codec: "pyrowave", fps: 120, fpsPreset: "fixed"}};
        backend.infos = {"192.0.2.10": {name: "STUDIO", mac: "02:00:00:00:00:01", sleep: true}};
        win.commands.exit = () => {};
        for (let i = 0; i < 600; ++i) {
            if (i % 200 === 100 && !win.task && !item("sheet").visible && !item("textPad").visible && !item("calibration").visible) win.go(["plugins", "controllers"][(i / 200 | 0) % 2]);
            const button = buttons[next(buttons.length)], sheet = item("sheet");
            pressed.push(button);
            if (sheet.visible && sheet.title === "Exit Tsuki?") sheet.close(); else pad(button);
            const did = win.task;
            if (did === "ui-library-v3" || did === "refresh-library") { backend.snapshot("Studio PC", games(), "2"); backend.done(true); }
            else if (did === "stream") { backend.streamConnected(); backend.done(next(2) === 1); }
            else if (did) backend.done(next(2) === 1);
            const ask = backend.actions?.asked; // Tsuki, or the user in its window, answers at some point
            if (ask && next(2)) ask.action === "controllers" ? backend.asker.reply(false) : backend.asker.answer(next(4) > 0);
            backend.calibration.busy = false; backend.calibration.bandwidthReady = backend.calibration.endpoint !== "";
            wait(0); // the focus can move a moment later
            seen.add(win.route);
            if (!win.activeFocusItem || win.activeFocusItem === win.contentItem) tryVerify(() => win.activeFocusItem && win.activeFocusItem !== win.contentItem, 500, "nothing has the focus on " + win.route + " after " + pressed.slice(-8));
            verify(win.trail[0] === "pcs" && !win.trail.includes(undefined));
        }
        verify(seen.size >= 3, "got around: " + [...seen]);
    }
    function test_interface_size_keeps_the_game() {
        hands(); open();
        const grid = item("gameGrid"), shown = () => { const at = grid.view.currentItem?.mapToItem(grid, 0, 0); return !!at && at.y >= 0 && at.y + grid.cardHeight * grid.grow <= grid.height; };
        win.catalog = Array.from({length: 40}, (_, i) => ({appid: String(i + 1), name: "Game " + i, running: false, hidden: false, boxart: ""}));
        win.rebuild("30");
        tryVerify(shown);
        for (const size of [150, 80, 120]) {
            win.openSettings(); win.resize(size); win.back();
            compare(grid.currentIndex, 29);
            tryVerify(shown, 1000, "the selected game is on screen at " + size + "%");
        }
    }
    function test_interface_size() {
        win.openSettings();
        compare(rowKeys().includes("interface"), !!win.helper, "only when it can be kept");
        win.back();
        const pads = hands(), grid = item("pcGrid"), list = item("settingsList");
        compare(win.size, 100);
        win.openSettings();
        row("interface"); pad("right", "right");
        compare(win.size, 120, "at once");
        compare(JSON.stringify(pads.files.interface), '{"size":120}');
        compare(item("settingsPage").row.key, "interface", "focus stays");
        verify(item("settingsPage").resettable);
        pad(...Array(9).fill("right"));
        compare(win.size, 150, "no further");
        tryVerify(() => { const at = list.currentItem.mapToItem(list, 0, 0); return at.y >= 0 && at.y + list.currentItem.height <= list.height; }, 1000, "the row stays on screen");
        pad("east");
        tryCompare(grid, "columns", 3);
        pad("north"); row("interface"); pad("west");
        compare(win.size, 100, "back to the default");
        pad("left", "left", "left", "left");
        compare(win.size, 80);
        pads.refuse = true;
        pad("right");
        compare(win.size, 80); verify(win.note.includes("Could not save"));
    }
    function test_interface_size_is_kept() {
        if (!win.helper) skip("needs the helper");
        const sizes = [];
        for (const kept of [130, 5, 900, "big", 100]) { // the last one is what the other tests start with
            verify(win.helper.save("interface", {size: kept}));
            services.destroy(); wait(0);
            services = createTemporaryObject(launcher, test); win = services.window; backend = services.backend;
            sizes.push(win.size);
        }
        compare(sizes.join(), "130,80,150,100,100");
    }
    function test_in_the_sandbox() { // only what Tsuki does or keeps for it is offered
        win.isolated = true;
        const pads = hands(), gone = ["controllers", "calibrate", "tracing", "export", "folder", "update", "prerelease", "guide", "community"];
        win.openSettings();
        compare(rowKeys().filter(key => gone.includes(key)).join(), "");
        verify(rowKeys().includes("tools") && rowKeys().includes("version") && rowKeys().includes("demo"));
        row("interface"); pad("right");
        compare(win.size, 110);
        verify(!pads.files.interface, "Tsuki keeps it");
        win.back();
        open();
        pad("west");
        verify(sheetRows().includes("Play") && !sheetRows().includes("Stream settings for this game"));
    }
    // The newer sandbox, where Tsuki does more, and asks the user about some of it
    function asked() {
        backend.actions = backend.asker;
        backend.sandboxed = win.isolated = true;
        verify(win.canAsk);
        return backend.asker;
    }
    function saves() { return backend.calls.filter(call => call.startsWith("save ")); }
    function test_sandbox_saves() {
        backend.profiles = {[studio]: {codec: "hevc", vsync: true}, "192.0.2.11": {vsync: false, fps: 30, fpsPreset: "fixed"}};
        asked();
        online();
        win.openSettings();
        verify(["calibrate", "tracing"].every(key => !rowKeys().includes(key)) && rowKeys().includes("controllers"));
        row("size"); pad("right");
        row("stats"); pad("right");
        row("absolute"); pad("right");
        const page = item("settingsPage"), size = page.model.now.size.split("x").map(Number);
        verify(page.model.now.stats && !saves().length, "changes made together are saved together");
        compare(page.model.others.find(pc => pc.name === "Studio PC").flat.stats, true, "PCs that had the same go along");
        tryVerify(() => saves().length === 1, 1000, "without leaving the page");
        row("codec"); pad("right"); wait(400);
        compare(saves().length, 1, "more waits for the answer"); verify(!win.scopes.settled);
        pad("left");
        compare(JSON.stringify(JSON.parse(saves()[0].slice(9))), JSON.stringify({width: size[0], height: size[1], stats: true, input: {absolute: true}}), "only what changed");
        backend.streamProfileChanged("", true);
        compare(saves().map(call => call.split(" ")[1]).join(), ["all", studio, "192.0.2.11"].sort((a, b) => a === "all" ? -1 : b === "all" ? 1 : saves().findIndex(c => c.includes(a)) - saves().findIndex(c => c.includes(b))).join());
        compare(backend.profiles[studio].codec, "hevc"); verify(backend.profiles[studio].stats && !backend.profiles["192.0.2.11"].vsync);
        for (const ep of [studio, "192.0.2.11"]) backend.streamProfileChanged(ep, true);
        wait(400); for (const ep of ["", studio, "192.0.2.11"]) backend.streamProfileChanged(ep, true);
        verify(win.scopes.settled); pad("east");
        win.openSettings(); row("stats"); pad("left"); pad("east");
        backend.profiles = {}; // Tsuki refused
        const before = saves().length;
        backend.streamProfileChanged("", false);
        compare(saves().length, before, "no answer changes nothing else");
        win.openSettings(); verify(!item("settingsPage").model.now.stats);
        // Closing Tsuki right after a change
        let closed = 0; win.closing.connect(event => { ++closed; event.accepted = false; });
        row("stats"); pad("right"); win.askExit(); choose("Exit");
        compare(saves().length, before + 1); compare(closed, 0, "waits for the answer");
        backend.streamProfileChanged("", true);
        for (const ep of Object.keys(win.scopes.sent)) backend.streamProfileChanged(ep, true);
        compare(closed, 1);
    }
    function test_sandbox_without_answers() {
        const tsuki = asked();
        tryVerify(() => backend.plugins.loaded);
        win.openSettings();
        row("stats"); pad("right");
        tryVerify(() => saves().length === 1, 1000);
        win.scopes.asked -= 5000;
        row("absolute"); pad("right");
        tryVerify(() => saves().length === 2, 1000, "one lost answer doesn't keep the rest from being saved");
        tsuki.busy = true; row("vsync"); pad("left"); wait(700);
        compare(saves().length, 2, "Tsuki does one thing at a time"); win.scopes.asked -= 5000;
        tsuki.busy = false;
        tryVerify(() => saves().length === 3, 1000);
    }
    function test_sandbox_games() {
        const tsuki = asked();
        tsuki.games = {"2": {video: {vsync: false}}};
        open();
        tryVerify(() => item("gameGrid").activeFocus);
        pad("west"); choose("Stream settings for this game");
        compare(tsuki.asked.action, "loadStream"); compare(win.route, "games");
        tsuki.answer(true);
        compare(win.route, "settings");
        const page = item("settingsPage");
        row("vsync"); compare(page.model.status(page.row), "Set for this game. PC setting: On");
        row("hdr"); row("stats"); pad("right");
        row("vrr"); pad("right");
        verify(!tsuki.busy); pad("east");
        compare(tsuki.asked.action, "saveStream"); compare(tsuki.asked.app, "2");
        compare(JSON.stringify(tsuki.asked.patch), JSON.stringify({vrr: "1,8ms,9950,120,500,1", video: {stats: true, vsync: false}}));
        tsuki.answer(true);
        pad("south"); // play
        compare(win.task, ""); compare(tsuki.asked.action, "loadStream");
        pad("south"); // once is enough
        tsuki.answer(true);
        compare(win.task, "stream"); verify(backend.lastArgs.includes("--stats") && backend.lastArgs.includes("--vrr=1,8ms,9950,120,500,1"));
        backend.done(false); backend.done(true);
        pad("west"); choose("Stream settings for this game"); tsuki.answer(true);
        row("vsync"); pad("west"); row("stats"); pad("west"); row("vrr"); pad("west"); pad("east");
        compare(tsuki.asked.action, "clearGame"); tsuki.reply(false);
        choose("Discard the changes"); compare(tsuki.asked.action, "loadStream"); tsuki.answer(true);
        tryVerify(() => item("gameGrid").activeFocus);
        pad("right", "south"); tsuki.reply(false);
        compare(win.task, "stream", "it still starts if Tsuki doesn't tell"); verify(!backend.lastArgs.includes("--stats"));
    }
    function test_sandbox_games_keep_their_settings() { // also with the next game opened while Tsuki still saves
        const tsuki = asked(), video = id => tsuki.games[id]?.video || {}, next = (action, id) => { tryVerify(() => tsuki.asked?.action === action, 1000, action); compare(tsuki.asked.app, id); tsuki.answer(true); };
        tsuki.games = {"2": {video: {vsync: false, kbps: 30000}}, "3": {video: {muteHost: false}}};
        open();
        tryVerify(() => item("gameGrid").activeFocus);
        pad("west"); choose("Stream settings for this game"); next("loadStream", "2");
        row("stats"); pad("right");
        tryVerify(() => tsuki.asked?.action === "saveStream", 1000);
        row("optimize"); pad("left"); pad("east"); // once more while that is being saved
        pad("right", "west"); choose("Stream settings for this game");
        compare(win.route, "games", "Tsuki has to tell what the next game has first");
        tsuki.answer(true); next("saveStream", "2");
        compare(JSON.stringify(video("2")), JSON.stringify({kbps: 30000, optimize: false, stats: true, vsync: false}));
        next("loadStream", "3");
        compare(win.route, "settings"); compare(item("settingsPage").model.now.muteHost, false); compare(item("settingsPage").model.now.vsync, true);
        row("stats"); pad("right");
        tryVerify(() => tsuki.asked?.action === "saveStream", 1000);
        row("optimize"); pad("left"); pad("east");
        pad("west"); choose("Stream settings for this game"); tryVerify(() => item("gameGrid").activeFocus); pad("left", "south"); // plays the other one after all
        tsuki.answer(true); next("saveStream", "3"); next("loadStream", "2");
        compare(win.route, "games"); compare(win.task, "stream"); verify(backend.lastArgs.includes("--bitrate=30000"));
        compare(JSON.stringify(video("3")), JSON.stringify({muteHost: false, optimize: false, stats: true}));
        backend.done(false); backend.done(true);
        pad("west"); choose("Stream settings for this game"); tsuki.reply(false);
        compare(win.route, "games", "changing unknown settings would replace them"); verify(win.note.includes("Could not read"));
    }
    // Tsuki's settings for games, in its sandbox and without it
    function modes() { return [{tag: "here", away: false}, {tag: "in the sandbox", away: true}]; }
    function keeper(data, games) { // answers everything until "next" is used
        const tsuki = data.away ? asked() : (backend.actions = backend.asker);
        tsuki.games = games || {};
        open();
        tryVerify(() => item("gameGrid").activeFocus);
        return tsuki;
    }
    function next(action, ok) { const tsuki = backend.asker; tryVerify(() => tsuki.asked?.action === action, 1000, action + ", not " + tsuki.asked?.action); const what = tsuki.asked; ok === false ? tsuki.reply(false) : tsuki.answer(true); return what; }
    function settingsOf(name) { pad("west"); choose("Stream settings for this game"); next("loadStream"); compare(win.route, "settings"); verify(item("title").text.includes(name)); return item("settingsPage"); }
    function same(got, want, why) { compare(JSON.stringify(got), JSON.stringify(want), why); }
    function test_games_data() { return modes(); }
    function test_games(data) {
        const pads = hands(), tsuki = keeper(data, {"2": {video: {vsync: false}}}), page = settingsOf("Night Signal");
        row("vsync"); compare(page.model.status(page.row), "Set for this game. PC setting: On");
        row("size"); pad("right"); next("saveStream");
        row("stats"); pad("right"); pad("east", "south"); // and plays right away
        same(next("saveStream").patch, {video: {width: 1920, height: 1080, stats: true, vsync: false}});
        next("loadStream");
        compare(win.task, "stream"); verify(["--mode=1920x1080x60", "--stats", "--presentation=fullscreen,0,0"].every(arg => backend.lastArgs.includes(arg)));
        verify(!pads.files.games && !backend.profiles[studio], "only Tsuki keeps them");
        backend.done(false); backend.done(true);
        pad("west"); next("loadStream"); verify(item("sheet").text.includes("only for this game")); pad("east");
        pad("right", "west"); next("loadStream"); compare(item("sheet").text, ""); pad("east", "left");
        settingsOf("Night Signal"); row("reset"); pad("south"); choose("Remove them");
        compare(next("clearGame").app, "2"); verify(row("reset").off); compare(page.model.now.vsync, true);
    }
    function test_games_like_the_pc_data() { return modes(); }
    function test_games_like_the_pc(data) { // now, which can change
        const all = {vrr: "1,1500,9950,120,500,1", grayscale: false, video: {width: 1280, height: 720, fps: 60, fpsPreset: "fixed", codec: "hevc10", hdr: true, kbps: 30000, vsync: true, input: {swapPad: false}}};
        backend.profiles = {"": {codec: "hevc", kbps: 30000}};
        const tsuki = keeper(data, {"2": all}), page = settingsOf("Night Signal");
        same(Object.keys(page.model.own).sort(), ["grayscale", "hdr", "kbps", "rate", "size", "swapPad", "vrr", "vrrBuffer", "vsync"]);
        row("kbps"); verify(page.resettable); compare(page.model.status(page.row), "Set for this game. PC setting: 30 Mbps");
        row("stats"); pad("right");
        const patch = next("saveStream").patch;
        compare(patch.vrr, all.vrr, "an older buffer stays as it is");
        for (const key in all.video) same(patch.video[key], all.video[key], key);
        row("kbps"); pad("west"); verify(!("kbps" in next("saveStream").patch.video)); verify(!page.resettable);
        row("hdr"); pad("west"); const left = next("saveStream").patch.video; verify(!("hdr" in left) && !("codec" in left) && left.vsync);
    }
    function test_automatic_bitrate_data() { return modes(); }
    function test_automatic_bitrate(data) { // for a game on a PC without it. Tsuki would stream at 8 Mbps
        backend.profiles = {"": {kbps: 50000}};
        const tsuki = keeper(data), page = settingsOf("Night Signal"), now = () => { const at = row("kbps"); return at.text + (page.resettable ? " for this game" : ""); };
        compare(now(), "50 Mbps"); page.row.set(0);
        compare(now(), "Automatic, 10 Mbps for this game"); same(next("saveStream").patch, {video: {kbps: 10000}});
        row("size"); pad("right"); same(next("saveStream").patch.video, {width: 1920, height: 1080, kbps: 20000}, "it goes along");
        compare(now(), "Automatic, 20 Mbps for this game"); pad("east");
        settingsOf("Night Signal"); compare(now(), "Automatic, 20 Mbps for this game", "also when it is read again"); pad("east");
        pad("south"); next("loadStream"); verify(backend.lastArgs.includes("--bitrate=20000"));
        backend.done(false); backend.done(true);
        settingsOf("Night Signal"); row("kbps"); pad("west"); verify(!("kbps" in next("saveStream").patch.video)); compare(now(), "50 Mbps");
    }
    function test_misread_by_tsuki_data() {
        const all = [];
        const set = {video: {kbps: 0, vsync: false}}, on = "1,8ms,9950,120,500,1";
        for (const mode of modes()) for (const more of [{kbps: 50000, set: set, patch: {video: {kbps: 10000, vsync: false}}}, {kbps: 0, set: set, patch: {video: {vsync: false}}}, {kbps: 50000, set: set, refused: true, patch: {video: {kbps: 10000, vsync: false}}},
            {kbps: 0, set: {vrr: on}, patch: {vrr: on, video: {unlocked: false}}}])
            all.push(Object.assign({}, mode, more, {tag: [mode.tag, Object.keys(more.set), more.kbps, more.refused ? "refused" : "saved"].join(" ")}));
        return all;
    }
    function test_misread_by_tsuki(data) { // as its controls or the in-stream menu saved it. It is mended before the game starts
        backend.profiles = {"": {kbps: data.kbps}};
        keeper(data, {"2": data.set});
        pad("south"); next("loadStream"); compare(win.task, "");
        same(next("saveStream", !data.refused).patch, data.patch);
        next("loadStream"); compare(win.task, "stream", "tried once"); verify(!item("sheet").visible);
        verify(backend.lastArgs.includes("--bitrate=10000"));
        backend.done(false); backend.done(true);
        pad("south"); next("loadStream"); compare(win.task, data.refused ? "" : "stream", "and only then");
    }
    function test_games_with_vrr_only_data() { return modes(); }
    function test_games_with_vrr_only(data) { // Tsuki doesn't start a game that has no video settings
        keeper(data); const page = settingsOf("Night Signal");
        row("vrr"); pad("right"); same(next("saveStream").patch, {vrr: "1,8ms,9950,120,500,1", video: {unlocked: false}}); pad("east");
        settingsOf("Night Signal"); same(page.model.own, {vrr: true}, "what was added doesn't show");
        row("vrr"); pad("west"); next("clearGame");
    }
    function test_games_from_either_launcher() { // Tsuki's leaves out what the PC's settings have no use for
        backend.profiles = {"": {codec: "h264", hdr: true, pace: 500, pacing: true}}; backend.vrrSaved = {"": "1,8ms,9950,120,500,1"};
        const engine = win.scopes.engine, patch = own => engine.gamePatch(studio, own);
        same(patch({codec: "hevc"}), {video: {codec: "hevc10", hdr: true}});
        same(patch({codec: "pyrowave", hdr: false}), {video: {codec: "pyrowave", hdr: false, pace: 500}});
        same(patch({vrr: false}), {vrr: "0,8ms,9950,120,500,1", video: {pacing: true}});
    }
    function test_games_not_saved_data() { return modes(); }
    function test_games_not_saved(data) {
        const tsuki = keeper(data, {"2": {video: {stats: true}}}), page = settingsOf("Night Signal"), sheet = item("sheet");
        row("vsync"); pad("left"); next("saveStream", false);
        verify(sheet.visible && sheet.title.includes("Night Signal")); compare(page.model.now.vsync, false, "the change is still there");
        choose("Try again"); next("saveStream", false);
        choose("Discard the changes"); next("loadStream"); tryVerify(() => item("settingsList").activeFocus);
        compare(page.model.now.vsync, true); compare(page.model.now.stats, true); same(tsuki.games["2"], {video: {stats: true}});
        row("vsync"); pad("left"); pad("east", "south"); next("saveStream", false);
        compare(win.task, "", "doesn't play with other settings than the ones on screen"); verify(sheet.visible && sheet.activeFocus);
        pad("south"); next("saveStream"); next("loadStream");
        compare(win.task, "stream"); verify(backend.lastArgs.includes("--presentation=fullscreen,0,0"));
    }
    function test_old_games() { // from a file of ours, before Tsuki kept them
        const pads = hands(), old = {abcd: {"2": {name: "Night Signal", settings: {vsync: false, size: "2560x1440", kbps: 50000}}, "3": {name: "Orbit Relay", settings: {stats: true}}}};
        pads.files = {games: old};
        const tsuki = keeper({away: false}, {"3": {video: {muteHost: false}}});
        pad("south"); next("loadStream"); same(next("saveStream").patch, {video: {width: 2560, height: 1440, kbps: 50000, vsync: false}}); next("loadStream");
        verify(["--mode=2560x1440x60", "--bitrate=50000"].every(arg => backend.lastArgs.includes(arg)));
        backend.done(false); backend.done(true);
        pad("right"); const page = settingsOf("Orbit Relay"); verify(!page.model.now.stats && !page.model.now.muteHost, "Tsuki's go first");
        row("reset"); pad("south"); choose("Remove them"); next("clearGame"); pad("east");
        pad("left"); settingsOf("Night Signal"); row("reset"); pad("south"); choose("Remove them"); next("clearGame"); pad("east");
        for (const name of ["Night Signal", "Orbit Relay"]) { settingsOf(name); same(page.model.own, {}, "they don't come back"); pad("east", "right"); }
        same(pads.files.games, old, "the file stays");
    }
    function test_old_games_not_saved() {
        const pads = hands();
        pads.files = {games: {abcd: {"2": {name: "Night Signal", settings: {stats: true}}}}};
        keeper({away: false});
        pad("south"); next("loadStream"); next("saveStream", false); next("loadStream");
        compare(win.task, "stream"); verify(backend.lastArgs.includes("--stats")); verify(!pads.files.copied, "it is tried again the next time");
    }
    function test_changed_in_the_stream_with_tsuki() {
        const pads = hands(), tsuki = keeper({away: false}, {"2": {video: {kbps: 20000}}});
        pad("south"); next("loadStream"); backend.streamConnected();
        pads.wants = {bitrate: 30000, vsync: false};
        backend.done(true);
        wait(400); verify(!tsuki.asked, "Tsuki doesn't listen while it reads the library"); compare(win.task, "refresh-library");
        const list = games(); list[1].running = true;
        backend.snapshot("Studio PC", list, "2"); backend.done(true);
        same(next("saveStream").patch, {video: {kbps: 30000, vsync: false}}); next("loadStream");
        compare(win.task, "stream"); verify(["--resume", "--bitrate=30000", "--presentation=fullscreen,0,0"].every(arg => backend.lastArgs.includes(arg)));
        verify(!backend.profiles[studio]);
    }
    function test_sandbox_controllers() {
        const tsuki = asked(), page = item("controllersPage"), pads = () => page.pads.map(p => p.id + (p.enabled ? "" : " off") + (p.shares ? " shared" : "")).join();
        win.go("controllers");
        compare(tsuki.asked.action, "controllers"); compare(page.pads.length, 0);
        tsuki.reply(false); verify(page.helper.status.includes("again"));
        win.back(); verify(!tsuki.busy); win.go("controllers");
        const one = (id, family, can) => ({id: id, family: family, visible: true, telemetry: false, telemetryAvailable: can});
        tsuki.reply(true, {controllers: [one("a", "playstation", true), one("b", "xbox", false)]});
        compare(pads(), "a,b"); compare(page.hint, "Share"); compare(page.pads[0].name, "PlayStation controller");
        pad("south"); compare(pads(), "a shared,b"); compare(page.hint, "Stop sharing");
        page.press(1, 0); compare(pads(), "a shared,b", "one with nothing to share");
        verify(page.pads[1].details.includes("serial number") && !page.pads[0].details.includes("serial"));
        backend.plugins.settingsPages.find(p => p.id === win.pads).config.enabled = false; backend.plugins.settingsPages = backend.plugins.settingsPages.slice();
        tryVerify(() => page.pads[1].details.includes("Controllers plugin"), 1000, "nothing to share with");
        backend.plugins.settingsPages.find(p => p.id === win.pads).config.enabled = true; backend.plugins.settingsPages = backend.plugins.settingsPages.slice();
        page.press(1, 2); compare(pads(), "b,a shared");
        page.press(0, 1); compare(pads(), "b off,a shared"); compare(page.pads[1].player, 1);
        verify(!tsuki.busy); win.back();
        compare(JSON.stringify(tsuki.asked.rows), JSON.stringify([{id: "b", visible: false, telemetry: false}, {id: "a", visible: true, telemetry: true}]));
        tsuki.reply(false); verify(win.note.includes("not saved"));
        win.go("controllers"); tsuki.reply(true, {controllers: [one("c", "xbox", true)]}); compare(win.note, "");
        tsuki.controllersChanged(); compare(tsuki.asked.action, "controllers", "a new one is asked about while the page is open"); compare(win.note, "", "nothing was lost");
        tsuki.reply(true, {controllers: [one("d", "steam", true)]}); compare(pads(), "d");
        pad("south"); compare(pads(), "d shared"); tsuki.controllersChanged();
        verify(win.note.includes("not saved"), "says that the change is gone"); compare(pads(), "");
        tsuki.reply(true, {controllers: [one("e", "steam", true)]}); compare(pads(), "e", "and doesn't make it again");
        win.back(); verify(!tsuki.busy, "nothing changed");
        // by hand
        win.go("controllers"); tsuki.reply(false);
        pad("up"); verify(item("refreshButton").activeFocus, "the way out of an empty page"); pad("south"); compare(tsuki.asked.action, "controllers");
        keyClick(Qt.Key_F5); verify(page.helper.status.includes("busy"), "one at a time");
        tsuki.reply(true, {controllers: [one("f", "xbox", true), one("g", "xbox", true)]}); compare(pads(), "f,g");
        page.press(0, 3); compare(pads(), "g,f");
        keyClick(Qt.Key_F5); compare(tsuki.asked.action, "controllers"); verify(win.note.includes("new list")); compare(pads(), "");
        tsuki.reply(true, {controllers: [one("h", "xbox", true)]}); compare(pads(), "h");
        win.back(); verify(!tsuki.busy); verify(!item("refreshButton").visible);
    }
    function test_sandbox_pc_actions() {
        const tsuki = asked();
        backend.profiles = {"": {codec: "pyrowave"}};
        backend.infos = {"192.0.2.12": {canWake: true, mac: true}};
        online();
        win.pcMenu("192.0.2.12"); choose("Details");
        verify(!item("sheet").text.includes("MAC"), "the sandbox only says that there is one"); item("sheet").close();
        win.pcMenu("192.0.2.12"); choose("Wake the PC");
        verify(backend.calls.includes("wake 192.0.2.12"));
        win.pcMenu(studio); verify(sheetRows().includes("Test the network")); choose("Remove from the list"); choose("Remove");
        verify(win.pcAt(studio) >= 0, "Tsuki asks first");
        tsuki.finished("forgetPc", true, {ep: studio, present: false}); compare(win.pcAt(studio), -1);
        tsuki.finished("renamePc", true, {ep: "192.0.2.11", present: true, label: "Den"}); compare(win.pcName("192.0.2.11"), "Den");
        win.openSettings({kind: "pc", endpoint: "192.0.2.11", name: "Den"}); verify(rowKeys().includes("calibrate"));
        win.back();
    }
    // There, Tsuki changes the settings of plugins. The rows only say what is saved, and open its window
    function test_sandbox_plugin_settings() {
        const made = backend.plugins, page = item("settingsPage"), at = key => page.rows.find(row => row.key === key), again = () => { win.toTsuki.last = 0; };
        const sound = "core.audio-output.xanderfrangos.buffer", graphs = "core.video-draw.xanderfrangos.graphs", scaler = "core.video-draw.xanderfrangos.scaler", pads = "core.controller-source.xanderfrangos.pads";
        made.files = made.files.concat(["scaler/video-filter.xanderfrangos.scaler"]);
        asked();
        tryVerify(() => made.loaded);
        win.openSettings();
        const keys = rowKeys().filter(key => key.includes("/"));
        compare(keys.filter(key => !key.includes("/tsuki")).join(), "");
        compare(keys.length, 8, "one for each, and the menu's shortcut"); compare(at(sound + "/tsuki").text, "On · Automatic"); compare(at(graphs + "/tsuki").text, "On · Text and graphs");
        compare(at(pads + "/tsuki shortcut").text, "Start+Select+L1+R1"); verify(!at("sandbox"));
        for (const key of keys) {
            again(); row(key); pad("left", "right", "west"); compare(page.hint, "Change in Tsuki");
            const before = made.opened; pad("south", "south");
            compare(made.opened, before + 1, "once"); compare(made.shown, key.split("/")[0]);
        }
        compare(made.saves.length, 0);
        row(sound + "/tsuki"); again(); pad("south"); // the user changes it in Tsuki's window
        made.settingsPages = made.settingsPages.map(p => p.id === sound ? Object.assign({}, p, {config: Object.assign({}, p.config, {buffer: "30 ms"})}) : p); made.changed();
        compare(page.row.key, sound + "/tsuki", "stays on its row"); compare(page.row.text, "On · 30 ms");
        const before = made.opened; row(graphs + "/tsuki"); pad("south"); wait(300);
        compare(made.opened, before, "Tsuki skips one that comes too soon"); win.toTsuki.last -= 2000;
        tryVerify(() => made.opened === before + 1, 1000); compare(made.shown, graphs);
        // What was changed here is saved before Tsuki's window has the focus
        again(); row("stats"); pad("right"); row(scaler + "/tsuki"); pad("south"); wait(200);
        compare(saves().length, 1); compare(made.opened, before + 1);
        backend.streamProfileChanged("", true); for (const ep of Object.keys(win.scopes.sent)) backend.streamProfileChanged(ep, true);
        tryVerify(() => made.opened === before + 2, 1000);
        again(); row("absolute"); pad("right"); row(sound + "/tsuki"); pad("south", "east"); wait(400);
        compare(made.opened, before + 2, "not after leaving the page");
    }
    function test_sandbox_plugins_page() {
        const made = backend.plugins, page = item("tsukiPage"), at = key => page.rows.find(row => row.key === key), to = key => { page.view.currentIndex = page.rows.findIndex(row => row.key === key); compare(page.row.key, key); };
        asked();
        tryVerify(() => made.loaded);
        const other = {id: "core.video-draw.someone.frames", name: "<b>Frames</b>", contract: "video-draw/1", settings: [{key: "width", kind: "integer", label: "Width", help: "", min: 1, max: 9, default: 2, choices: []}, {key: "ink", kind: "color", label: "Ink", help: "", default: "red", choices: []}], config: {width: 3, ink: "red"}, overridden: ["width"], invalid: false};
        made.settingsPages = made.settingsPages.concat([other, Object.assign({}, other, {id: "core.vrr", name: "VRR", invalid: true})]);
        made.providers = made.providers.concat([{id: other.id, name: other.name, packaged: true}, {id: "core.vrr", name: "VRR", packaged: false}]);
        win.go("plugins");
        verify(page.visible && page.view.activeFocus && !item("pluginsPage").visible);
        compare(page.sections.join(), "Timing,Scaling and picture,Audio,Controllers and menu,Stats and graphs,Other plugins,Built into Tsuki,More in Tsuki");
        compare(at(other.id + "/tsuki").label, other.name); compare(at(other.id + "/tsuki").help, "Width: 3 · Ink: red"); compare(at("core.vrr/tsuki").text, "Can't be read");
        to(other.id + "/tsuki"); pad("south"); compare(made.shown, other.id);
        win.toTsuki.last = 0; to("manage"); pad("south"); verify(sheetRows().includes("Switch")); pad("east"); compare(made.switched.length, 0);
        pad("south", "south"); compare(JSON.stringify(made.switched), "[true]");
        pad("east"); compare(win.route, "pcs");
        win.toTsuki.last = 0; win.help(); verify(item("sheet").text.includes("Tsuki's launcher tools")); verify(!sheetRows().includes("Setup guide in the browser"));
        choose("Tsuki's launcher"); choose("Switch"); tryVerify(() => made.switched.length === 2); compare(JSON.stringify(made.switched), "[true,false]");
        made.openBuiltIn = undefined; compare(win.canSwitch, false);
    }
    // The scaler and its frame copy are two plugins for Tsuki, and one switch here
    function test_scaler_pair() {
        const made = backend.plugins, store = win.plugins, scaler = store.scaler, frames = store.frames, at = key => item("settingsPage").rows.find(row => row.key === key);
        const sets = () => made.saves.map(one => (one[0] === scaler ? "scaler " : one[0] === frames ? "frames " : one[0] + " ") + (one[1].enabled ?? true)).join(), fresh = () => { settled(); made.saves = []; win.note = ""; };
        const put = (id, config) => { made.settingsPages = made.settingsPages.map(p => p.id === id ? Object.assign({}, p, {config: Object.assign({}, p.config, config)}) : p); };
        tryVerify(() => made.loaded);
        win.openSettings();
        verify(at("scaling").trouble.includes("other half is missing"), "only the scaler is there");
        made.settingsPages = made.settingsPages.concat([made.read("scaler/video-filter.xanderfrangos.scaler")].map(p => Object.assign({config: {enabled: true}, overridden: [], revision: "0".repeat(64), invalid: false}, p)));
        made.fill(); made.changed();
        verify(at("scaling").value && !at("scaling").trouble);
        row("scaling"); pad("left"); settled(); compare(sets(), "frames false,scaler false"); verify(!at("scaling").value && !at("scaling").trouble && !at(scaler + "/upscaler")); compare(win.note, "");
        fresh(); pad("right"); settled(); compare(sets(), "frames true,scaler true");
        // Tsuki refuses the first, so the second isn't tried
        fresh(); made.refuse = true; pad("left"); settled(); compare(sets(), ""); verify(at("scaling").value); verify(win.note.includes("Something else changed"));
        // or only the second
        fresh(); made.refused = scaler; pad("left"); settled(); compare(sets(), "frames false");
        verify(win.note.includes("one half") && win.note.includes("Something else changed")); verify(at("scaling").trouble.includes("does nothing") && !at("scaling").value);
        fresh(); made.refuse = true; pad("right"); settled(); verify(win.note.includes("one half"), "still only one"); compare(sets(), "");
        fresh(); pad("left"); settled(); compare(sets(), "scaler false", "either way out works"); verify(!at("scaling").trouble);
        fresh(); pad("right"); settled(); verify(at("scaling").value);
        // LS1, and another plugin that draws over it
        put(scaler, {upscaler: "LS1"}); verify(!at(scaler + "/upscaler").trouble); row("codec"); pad("right", "right"); row("hdr"); pad("right"); verify(at(scaler + "/upscaler").trouble.includes("HDR"));
        made.settingsPages = made.settingsPages.concat([{id: store.repair, name: "FSR Frame Smoothing", contract: "video-repair/1", settings: [{key: "enabled", kind: "boolean", label: "Enable", help: "", default: false, choices: []}], config: {enabled: true}, overridden: [], revision: "0".repeat(64), invalid: false}]);
        verify(at("scaling").trouble.includes("FSR Frame Smoothing") && at(store.repair + "/enabled").trouble.includes("Upscalers"));
        fresh(); row(store.repair + "/enabled"); pad("left"); settled(); verify(!at("scaling").trouble && !at(store.repair + "/enabled").trouble); pad("east");
        // The same on the Plugins page, and on the page of each half
        made.fill();
        const page = plugins(); verify(!page.rows.some(one => one.title.includes("frame copy")), "one row for both");
        plugin(page, "Upscalers and Picture Effects (xanderfrangos)"); fresh(); pad("left"); settled(); compare(sets(), "frames false,scaler false"); verify(!page.row.on);
        put(frames, {enabled: true}); verify(page.row.attention && page.row.text.includes("does nothing"));
        fresh(); pad("left"); settled(); compare(sets(), "frames false"); fresh(); pad("right"); settled(); verify(page.row.on);
        win.openPlugin(scaler); fresh(); row(scaler + "/enabled"); pad("left"); settled(); compare(sets(), "frames false,scaler false");
        // and in the sandbox, where each has a row
        put(scaler, {enabled: true, upscaler: "LS1"}); pad("east", "east"); asked(); win.openSettings();
        verify(at(scaler + "/tsuki").trouble.includes("does nothing") && at(frames + "/tsuki").trouble); verify(at("scaler card").help.includes("GPU for custom shaders") && at("scaler files").help.includes("after each update"));
        put(scaler, {upscaler: "FSR1"}); verify(at("scaler card") && !at("scaler files")); put(scaler, {enabled: false}); verify(!at("scaler card") && !at(frames + "/tsuki").trouble);
    }
    // Tsuki uses no pacing plugin until the user chose one
    function test_pacing_choice() {
        const made = backend.plugins, time = "core.vrr.xanderfrangos.timestamp", store = win.plugins, at = key => item("settingsPage").rows.find(row => row.key === key);
        store.linux = false;
        tryVerify(() => made.loaded);
        made.settingsPages = made.settingsPages.map(p => p.id === time ? Object.assign({}, p, {config: Object.assign({}, p.config, {pacing: true})}) : p);
        win.openSettings();
        verify(!at("pacing plugin")); compare(at(time + "/pacing").trouble, "Needs Frame pacing.");
        row("pacing"); pad("right"); compare(at(time + "/pacing").trouble, "");
        row("ultraLowLatency"); pad("right"); verify(at(time + "/pacing").trouble.includes("Ultra Low Latency")); pad("left");
        row("vrr"); pad("right"); verify(at(time + "/pacing").trouble.includes("V-Sync")); store.linux = true; compare(at(time + "/pacing").trouble, "", "fine on Linux"); store.linux = false; pad("left");
        row("vsync"); pad("left"); verify(at(time + "/pacing").trouble.includes("V-Sync or VRR")); pad("right"); row("pacing"); pad("left");
        store.linux = true; verify(at("pacing").off, "asked for on Linux"); compare(at(time + "/pacing").trouble, "");
        const choice = (needed, active) => { made.choices = [{claim: "video-pacing", title: "Frame timing", needed: needed, active: active, options: [{id: "core.vrr", runs: ["core.vrr"]}, {id: time, runs: [time]}]}]; };
        made.providers = made.providers.concat([{id: "core.vrr", name: "VRR timing", contract: "video-pacing/1", version: "2", packaged: false}]);
        choice(true, []);
        compare(at("pacing plugin").text, "Needs a choice"); verify(at("pacing plugin").trouble.includes("none")); verify(at(time + "/pacing").trouble.includes("until you choose"));
        verify(!at("pacing").off, "the user's setting stays theirs");
        row("pacing plugin"); pad("south"); choose("VRR timing"); settled();
        compare(at("pacing plugin").text, "VRR timing"); compare(win.note, "Used from the next stream on."); verify(at(time + "/pacing").trouble.includes("VRR timing")); verify(!at("pacing").off);
        row("pacing plugin"); pad("south"); compare(item("sheet").rows[0].on, true); choose("Timestamp Pacing (xanderfrangos)"); settled();
        compare(at(time + "/pacing").trouble, ""); verify(!at("pacing plugin").trouble && at("pacing").off);
        made.refuse = true; row("pacing plugin"); pad("south"); choose("VRR timing"); settled(); verify(win.note.includes("Something else changed"), "says when it didn't work");
        // The sandbox doesn't tell who does it
        pad("east"); made.choices = []; asked(); win.openSettings();
        compare(at("pacing plugin").text, "Not known here"); compare(at("pacing").off, "On for Timestamp Pacing");
    }
    function test_plugins_that_cant_be_read_data() { return [{tag: "here", away: false}, {tag: "in the sandbox", away: true}]; }
    function test_plugins_that_cant_be_read(data) {
        const made = backend.plugins, at = key => item("settingsPage").rows.find(row => row.key === key);
        made.broken = true; if (data.away) asked();
        win.openSettings();
        if (!win.plugins.unread) compare(at("plugins").text, "Reading...");
        tryVerify(() => win.plugins.unread); compare(at("plugins").text, "Could not be read"); verify(at("size"), "the rest still works");
        row("plugins");
        if (data.away) { pad("south"); compare(made.opened, 1); compare(made.shown, ""); return; }
        made.broken = false; pad("south"); tryVerify(() => made.loaded); verify(!at("plugins"));
    }
    function test_other_plugin_settings() { // what the in-stream menu changed, and a kind of setting that isn't known here
        const made = backend.plugins, sound = "core.audio-output.xanderfrangos.buffer", reads = () => backend.calls.filter(call => call === "plugins state").length;
        tryVerify(() => made.loaded);
        made.settingsPages = made.settingsPages.map(p => p.id === sound ? Object.assign({}, p, {settings: p.settings.concat([{key: "tone", kind: "curve", label: "Tone", help: "", default: "flat", choices: []}]), config: Object.assign({}, p.config, {tone: "flat"})}) : p);
        win.openSettings(); row(sound + "/tone"); compare(item("settingsPage").row.kind, "text"); pad("left", "right", "south", "west"); compare(made.saves.length, 0); pad("east");
        open(); const before = reads(); win.play("2"); backend.streamConnected(); compare(reads(), before); backend.done(true);
        tryVerify(() => reads() === before + 1);
    }
    function test_other_rows() {
        pad("north");
        row("demo"); pad("south");
        compare(win.task, "demo-video");
        verify(backend.calls.includes("demo-video ") && !win.visible);
        backend.done(true);
        verify(win.visible && !win.playing);
        services.updates.stateName = "Available"; services.updates.pendingVersion = "9";
        compare(row("update").label, "Download update 9");
        pad("south");
        verify(backend.calls.includes("download"));
        row("dismiss"); pad("south");
        verify(!rowKeys().includes("dismiss"));
        row("motion"); pad("right");
        verify(backend.calls.includes("motion true"));
    }
    function test_same_options_as_tsuki_data() {
        const input = {absolute: true, grab: 2, swapPad: true, forcePad: false, padMouse: false};
        return [
            {tag: "nothing saved", profile: {}},
            {tag: "HDR HEVC with VRR", vrr: "1,1000,9950,120,500,1", profile: {codec: "hevc10", hdr: true, width: 3840, height: 2160, fps: 232, fpsPreset: "maximum", display: "borderless", stats: true}},
            {tag: "VRR with a chosen buffer", vrr: "1,12ms,9900,60,500,0", profile: {codec: "hevc"}},
            {tag: "VRR with a buffer in frames", vrr: "1,750,9950,120,500,1", profile: {codec: "hevc"}},
            {tag: "PyroWave", vrr: "0,500,9900,60,500,0", profile: {codec: "pyrowave10-444", hdr: true, pace: 800, kbps: 250000, width: 2560, height: 1440, fps: 120, fpsPreset: "fixed", vsync: false, pacing: true}},
            {tag: "low latency and audio", profile: {codec: "av1", ultraLowLatency: true, channels: 8, muteHost: false, muteInactive: true, optimize: false, decoder: "hardware", tracing: true, input}},
            {tag: "H.264", profile: {codec: "h264"}},
            {tag: "FSR Frame Smoothing", smooth: true, profile: {codec: "hevc"}},
            {tag: "FSR Frame Smoothing with VRR", smooth: true, vrr: "1,1000,9950,120,750,1", profile: {codec: "av1"}},
            {tag: "older profile", profile: {codec: "h264-444", hdr: true, fps: 240, kbps: 1234, unlocked: true, display: "windowed", pacing: true}, flags: {grayscale: true, overlay: true}}
        ];
    }
    function test_same_options_as_tsuki(data) {
        const theirs = createTemporaryObject(original, test);
        for (const side of [backend, theirs.backend]) {
            side.profiles = {"192.0.2.10": data.profile}; side.vrrSaved = data.vrr ? {"192.0.2.10": data.vrr} : {}; side.flags = data.flags || {};
        }
        if (data.smooth) for (const manager of [backend.plugins, theirs.backend.plugins]) {
            manager.files = manager.files.concat(["@TSUKI_URL@/sdk/modules/client/core-repair/video-repair"]);
            manager.settingsPages = manager.pages();
        }
        win.requestActivate();
        tryCompare(win, "active", true);
        open();
        win.play("2");
        theirs.window.selectHost(""); // likewise
        theirs.window.browse("192.0.2.10", false, true);
        theirs.backend.snapshot("Studio PC", games(), "2");
        theirs.backend.done(true);
        verify(theirs.window.play("2"));
        compare(backend.lastArgs.join(" "), theirs.backend.lastArgs.join(" "));
        verify(backend.lastArgs.length >= 10);
        const linux = Qt.platform.os === "linux";
        compare(backend.lastArgs.filter(one => one.startsWith("--decoder")).length, 1);
        compare(backend.lastArgs.some(one => one.startsWith("--repair-tolerance-us")), linux && !!data.smooth);
    }
}
