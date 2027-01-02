import QtQuick
import QtTest
import "../scene" as Gamepad
import "../scene/tsuki" as Shared

// Saves a picture of each page, drawn by the real graphics card.
TestCase {
    id: test
    name: "Pictures"
    when: windowShown
    property var mocks
    property var win
    Component {
      id: launcher
      Mocks {
        id: services
        property alias window: main
        Gamepad.Main { id: main; startFullScreen: false; width: 1600; height: 900; flags: Qt.FramelessWindowHint; cliRequest: ({}); launcherPreferences: services.prefs; launcherUpdates: services.updates }
      }
    }
    function key(button) { win.requestActivate(); tryCompare(win, "active", true); keyClick(win.padKey("playstation", button)); }
    function shot(name) {
        verify(win.visible, "the launcher is still open"); // Qt crashes on pictures of a closed window
        win.requestActivate(); tryCompare(win, "active", true); // other windows can come to the front
        wait(220); // no animations, only the backdrop takes a moment
        const backdrop = findChild(win.contentItem, "backdrop");
        tryVerify(() => backdrop.front?.ready ?? true);
        wait(60);
        grabImage(win.contentItem).save("gamepad-" + name + ".jpg"); // much faster to write than PNG
    }
    // The same page at other screen sizes
    function sizes(name) {
        for (const size of [[1280, 720], [1280, 800], [3440, 1440], [3840, 2160]]) {
            win.width = size[0]; win.height = size[1];
            shot(name + "-" + size[0] + "x" + size[1]);
        }
        win.width = 1600; win.height = 900;
    }
    // and with the largest interface, on a TV and on a Steam Deck
    function large(name) {
        win.size = 150;
        for (const size of [[1920, 1080], [1280, 800]]) {
            win.width = size[0]; win.height = size[1];
            shot(name + "-150-" + size[0] + "x" + size[1]);
        }
        win.width = 1600; win.height = 900; win.size = 100;
    }
    function test_pictures() {
        mocks = createTemporaryObject(launcher, test);
        win = mocks.window;
        win.requestActivate();
        tryCompare(win, "active", true);
        Gamepad.Theme.still = true;
        const backend = mocks.backend, covers = "@TSUKI_URL@/ui/windows/tests/covers/";
        shot("checking");
        for (const ep in backend.pcs) backend.availability(ep, ep === "192.0.2.12" ? "unavailable" : ep === "192.0.2.13" ? "candidate" : "paired", "abcd");
        key("left");
        shot("pcs");
        key("right");
        key("south");
        const names = [["Desktop", ""], ["Night Signal", "night-signal"], ["Orbit Relay", "orbit-relay"], ["Driftline", "driftline"]];
        const list = [];
        for (let i = 0; i < 14; ++i) list.push({appid: String(i + 1), name: i < 4 ? names[i][0] : names[i % 4][0] + " " + Math.ceil(i / 4 + 1), running: i === 3, boxart: names[i % 4][1] ? Qt.resolvedUrl(covers + names[i % 4][1] + ".svg").toString() : ""});
        backend.snapshot("Studio PC", list, "2");
        backend.done(true);
        shot("games");
        sizes("games");
        large("games");
        key("right");
        key("west");
        shot("options");
        large("options");
        key("east");
        win.helper = mocks.hands;
        tryVerify(() => win.hasControllersPage);
        win.go("controllers");
        key("down");
        shot("controllers");
        large("controllers");
        key("up"); key("up");
        shot("top-bar");
        key("down"); key("east");
        key("north");
        for (let i = 0; i < 4; ++i) key("down");
        shot("settings");
        large("settings");
        key("south");
        shot("settings-choose");
        key("east");
        for (let i = 0; i < 3; ++i) keyClick(Qt.Key_PageDown);
        key("down");
        shot("settings-plugin");
        key("east");
        backend.profiles = {"192.0.2.10": {codec: "hevc", vsync: false}};
        win.openSettings({kind: "pc", endpoint: "192.0.2.10", name: "Studio PC"});
        for (let i = 0; i < 4; ++i) key("down");
        shot("settings-pc");
        sizes("settings-pc");
        large("settings-pc");
        const measured = (wire, tier, quality) => ({state: "measured", wire: wire * 1000, tier: tier, quality: quality, ms: 4, image: wire * 900});
        const pyro = findChild(win.contentItem, "calibration"), bridge = backend.calibration;
        pyro.open({endpoint: "192.0.2.10", identity: "abcd", label: "Studio PC"}, 120);
        bridge.bandwidthReady = true;
        bridge.budget = {rate: 942000, received: 5000, expected: 5000, usable: 850000, target: 620000, pace: 990};
        shot("calibration");
        pyro.second = true; pyro.row = 1; pyro.column = 1;
        bridge.resultsReady = true;
        bridge.cells = Array.from({length: 16}, (_, i) => i < 2 ? {state: "budget"} : i % 4 === 0 ? {state: "host"} : i === 15 ? {state: "testing"} : measured(700 - i * 30, Math.max(0, 3 - (i >> 2)), i % 3));
        shot("calibration-results");
        large("calibration-results");
        key("east");
        key("east");
        win.go("plugins");
        key("down");
        shot("plugins");
        const trail = win.trail;
        backend.actions = backend.asker; // Tsuki keeps the settings for games
        win.trail = ["pcs", "games"]; win.focusPage();
        const game = {kind: "game", endpoint: "192.0.2.10", identity: "abcd", id: "2", name: "Night Signal"};
        win.scopes.loaded(game, {video: {kbps: 40000, width: 2560, height: 1440, vsync: false}}, false);
        win.openSettings(game);
        for (let i = 0; i < 2; ++i) key("down");
        shot("settings-game");
        for (let i = 0; i < 9; ++i) keyClick(Qt.Key_PageDown);
        shot("settings-game-reset");
        large("settings-game-reset");
        key("south"); shot("settings-game-remove"); key("east");
        win.notSaved(game); shot("settings-game-not-saved"); key("south");
        backend.actions = backend.asker; backend.sandboxed = win.isolated = true; // in Tsuki's sandbox
        win.trail = ["pcs"]; win.go("plugins");
        shot("sandbox-plugins");
        large("sandbox-plugins");
        for (let i = 0; i < 3; ++i) keyClick(Qt.Key_PageDown);
        shot("sandbox-plugins-menu");
        for (let i = 0; i < 5; ++i) keyClick(Qt.Key_PageDown);
        shot("sandbox-plugins-more");
        key("south");
        shot("sandbox-switch");
        key("east"); key("north");
        for (let i = 0; i < 3; ++i) keyClick(Qt.Key_PageDown);
        shot("sandbox-settings");
        large("sandbox-settings");
        backend.actions = null; backend.sandboxed = win.isolated = false;
        win.trail = trail; win.focusPage();
        mocks.updates.pendingVersion = "9.0"; mocks.updates.stateName = "Available";
        findChild(win.contentItem, "pluginsPage").addRepository("");
        shot("text-pad");
        large("text-pad");
        key("east"); key("east"); key("east"); key("up"); key("south");
        shot("address");
        large("address");
        key("east");
        key("left"); key("left"); key("left"); key("south"); key("south");
        backend.pairingPin("4821");
        shot("pairing");
        key("east");
        backend.done(false);
        key("right"); key("right"); key("right"); key("south");
        backend.snapshot("Studio PC", list.slice(0, 3), "2");
        backend.done(true);
        key("south");
        backend.stageChanged("Starting video...");
        shot("starting");
    }
}
