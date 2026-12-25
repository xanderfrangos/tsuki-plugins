import QtQuick
import QtTest
import "../../../build/cmake/plugins/gamepad-ui/scene" as Gamepad
import "../../../build/cmake/plugins/gamepad-ui/scene/tsuki" as Shared
import "../../../../Tsuki/ui/windows" as Stock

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
            Gamepad.Main { id: main; startFullScreen: false; width: 1920; height: 1080; cliRequest: ({}); launcherPreferences: mocks.prefs; launcherUpdates: mocks.updates }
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
            const key = win.routePadButton("xbox", button);
            if (key) keyClick(key);
            wait(0);
        }
    }
    function item(name) { return findChild(win.contentItem, name); }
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
    function test_settings() {
        online();
        pad("north");
        compare(win.route, "settings");
        const list = item("settingsList");
        verify(list.activeFocus);
        pad("right");
        compare(backend.profiles["192.0.2.10"].width, 1920);
        pad("down", "down", "right");
        verify(backend.profiles["192.0.2.10"].kbps > 0);
        pad("left", "left", "left", "left", "left", "left");
        compare(backend.profiles["192.0.2.10"].kbps, 0, "left of the lowest bitrate is automatic");
        pad("down", "down", "south");
        verify(!backend.profiles["192.0.2.10"].hdr, "HDR waits for a codec that has it");
        pad("up", "right", "right", "down", "south");
        compare(backend.profiles["192.0.2.10"].codec, "hevc10");
        pad("east");
        compare(win.route, "pcs");
    }
    // The stream must start exactly as it would from Tsuki's launcher.
    function test_same_options_as_tsuki_data() {
        const input = {absolute: true, grab: 2, swapPad: true, forcePad: false, padMouse: false};
        return [
            {tag: "nothing saved", profile: {}},
            {tag: "HDR HEVC with VRR", vrr: "1,1000,9950,120,500,1", profile: {codec: "hevc10", hdr: true, width: 3840, height: 2160, fps: 232, fpsPreset: "maximum", display: "borderless", stats: true}},
            {tag: "PyroWave", vrr: "0,500,9900,60,500,0", profile: {codec: "pyrowave10-444", hdr: true, pace: 800, kbps: 250000, width: 2560, height: 1440, fps: 120, fpsPreset: "fixed", vsync: false, pacing: true}},
            {tag: "low latency and audio", profile: {codec: "av1", ultraLowLatency: true, channels: 8, muteHost: false, muteInactive: true, optimize: false, decoder: "hardware", tracing: true, input}},
            {tag: "older profile", profile: {codec: "h264-444", hdr: true, fps: 240, kbps: 1234, unlocked: true, display: "windowed", pacing: true}, flags: {grayscale: true, overlay: true}}
        ];
    }
    function test_same_options_as_tsuki(data) {
        const theirs = createTemporaryObject(original, test);
        for (const side of [backend, theirs.backend]) {
            side.profiles = {"192.0.2.10": data.profile}; side.vrrSaved = data.vrr ? {"192.0.2.10": data.vrr} : {}; side.flags = data.flags || {};
        }
        win.endpoint = ""; // read the settings again
        win.select("192.0.2.10");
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
        verify(backend.lastArgs.length >= 11);
    }
}
