import QtQuick
import QtTest
import "../../../build/cmake/plugins/gamepad-ui/scene" as Gamepad
import "../../../build/cmake/plugins/gamepad-ui/scene/tsuki" as Shared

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
        wait(220); // no animations, only the backdrop takes a moment
        const backdrop = findChild(win.contentItem, "backdrop");
        tryVerify(() => backdrop.front?.ready ?? true);
        wait(60);
        grabImage(win.contentItem).save("gamepad-" + name + ".png");
    }
    function test_pictures() {
        mocks = createTemporaryObject(launcher, test);
        win = mocks.window;
        win.requestActivate();
        tryCompare(win, "active", true);
        Gamepad.Theme.still = true;
        const backend = mocks.backend, covers = "../../../../Tsuki/ui/windows/tests/covers/";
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
        key("right");
        key("west");
        shot("options");
        key("east");
        win.helper = mocks.hands;
        tryVerify(() => win.hasControllersPage);
        win.go("controllers");
        key("down");
        shot("controllers");
        key("up"); key("up");
        shot("top-bar");
        key("down"); key("east");
        key("north");
        for (let i = 0; i < 4; ++i) key("down");
        shot("settings");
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
        key("east");
        win.go("plugins");
        key("down");
        shot("plugins");
        findChild(win.contentItem, "pluginsPage").addRepository("");
        shot("text-pad");
        key("east"); key("east"); key("east"); key("up"); key("south");
        shot("address");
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
