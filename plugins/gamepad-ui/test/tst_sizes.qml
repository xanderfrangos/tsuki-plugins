import QtQuick
import QtTest
import "../scene" as Gamepad

// Goes through every page at several interface sizes and screen shapes, to see that nothing is cut off.
TestCase {
    id: test
    name: "Sizes"
    when: windowShown
    Component {
        id: launcher
        Mocks {
            id: mocks
            property alias window: main
            Gamepad.Main { id: main; startFullScreen: false; cliRequest: mocks.request; launcherPreferences: mocks.prefs; launcherUpdates: mocks.updates }
        }
    }
    property var win
    property var backend
    readonly property string studio: "192.0.2.10"
    readonly property string living: "192.0.2.11"
    function item(name) { return findChild(win.contentItem, name); }
    // What is cut off on the page that shows now: shortened texts, and whatever reaches out of the window, a dialog's box or a list
    function cut() {
        const found = [], place = it => { const a = it.mapToItem(null, 0, 0), b = it.mapToItem(null, it.width, it.height); return {l: a.x, t: a.y, r: b.x, b: b.y}; };
        const inside = (a, b) => a.l >= b.l - 1 && a.t >= b.t - 1 && a.r <= b.r + 1 && a.b <= b.b + 1;
        const screen = {l: 0, t: 0, r: win.width, b: win.height}, hints = place(item("hints"));
        const look = (it, box, scrolls) => {
            if (!it.visible || it.opacity < 0.01) return;
            const at = place(it), words = it.truncated !== undefined && it.objectName !== "title" && it.text || ""; // a long title is also at the top of its page
            if (words && it.truncated && (!scrolls || inside(at, box))) found.push("shortened: " + words);
            if (words && !scrolls && !inside(at, box)) found.push("outside: " + words);
            if (it.objectName === "panel") {
                if (!inside(at, screen)) found.push("dialog outside the window");
                if (at.b > hints.t) found.push("dialog over the hints");
                box = at;
            }
            if (it.clip) { scrolls = true; box = at; }
            for (const child of it.children) look(child, box, scrolls);
        };
        look(win.contentItem, screen, false);
        if (hints.l < 0) found.push("hints outside the window");
        const ring = win.held?.ringItem, list = win.held;
        if (ring && list.clip && !inside(place(ring), place(list))) found.push("focus outside its list");
        return found;
    }
    // Goes to every page and dialog. Returns what is cut off, by page. Most rows of one PC and one game were
    // already looked at for all PCs, and several show at once
    function tour() {
        const found = {}, sheet = item("sheet"), page = item("settingsPage"), plugins = item("pluginsPage"), pyro = item("calibration"), bridge = backend.calibration;
        const look = name => {
            waitForPolish(win);
            const scrolled = () => !cut().includes("focus outside its list");
            for (let i = 0; i < 20 && !scrolled(); ++i) wait(10);
            for (const what of cut()) (found[name] = found[name] || new Set()).add(what);
        };
        const every = (name, step) => { for (let i = 0; i < page.rows.length; i += step || 1) if (page.usable(i)) { page.view.currentIndex = i; look(name); } win.trail = ["pcs"]; };
        const shown = name => { look(name); sheet.close(); };
        win.trail = ["pcs"]; win.focusPage(); win.note = "Living Room doesn't offer a video format Tsuki can play."; look("computers");
        win.help(); shown("help");
        win.pcMenu(living); shown("PC menu");
        win.askPair({label: "Bedroom", status: "unverified"}); sheet.big = "4821"; shown("pairing");
        win.trail = ["pcs", "games"];
        win.focusPage();
        for (const at of [0, 5, 13]) { item("gameGrid").currentIndex = at; look("games"); }
        win.gameMenu(1); sheet.text = "Has settings that are only for this game."; shown("game menu");
        win.trail = ["pcs"];
        win.openSettings(); every("settings");
        // What the launcher says when a plugin can't work
        const made = backend.plugins, was = [made.settingsPages, made.choices];
        made.settingsPages = was[0].map(p => p.id === win.plugins.frames ? Object.assign({}, p, {config: {enabled: false}}) : p);
        made.choices = was[1].concat([["video-pacing", "core.vrr.xanderfrangos.timestamp"], ["picture.effect", win.plugins.scaler]].map(one => ({claim: one[0], title: one[0], needed: true, active: [], options: [{id: one[1], runs: [one[1]]}, {id: "core.video-decoder", runs: ["core.video-decoder"]}]})));
        for (let round = 0; round < 2; ++round) {
            win.openSettings();
            page.rows.forEach((row, i) => { if (row.trouble || row.key.endsWith(" plugin")) { page.view.currentIndex = i; look("settings with trouble"); } });
            win.trail = ["pcs"]; win.go("plugins"); look("plugins with trouble"); win.back();
            made.choices = made.choices.map(c => Object.assign({}, c, {needed: false, active: ["core.video-decoder"]}));
        }
        made.settingsPages = was[0]; made.choices = was[1];
        sheet.show({title: "Language", rows: Array(30).fill({label: "English"}), row: 29}); shown("long list");
        win.openSettings({kind: "pc", endpoint: studio, name: "Studio PC"}); every("settings for a PC", 3);
        win.openSettings({kind: "game", endpoint: studio, identity: "abcd", id: "2", name: "Night Signal"}); every("settings for a game", 3);
        win.openSettings({kind: "game", endpoint: studio, identity: "abcd", id: "2", name: "Night Signal"}); page.view.currentIndex = page.rows.length - 1; look("resetting a game"); win.trail = ["pcs"];
        win.askReset({name: "Night Signal"}, () => {}); shown("reset a game");
        win.notSaved({name: "Night Signal"}); shown("settings not saved");
        for (const one of backend.plugins.settingsPages) { win.openPlugin(one.id); every("plugin settings"); }
        win.go("controllers"); look("controllers"); win.back();
        win.go("plugins");
        for (let i = 0; i < 4; ++i) { plugins.turn(i); look("plugins"); }
        plugins.technical(backend.plugins.installed[0], () => {}); shown("plugin details");
        plugins.showRepository(backend.plugins.repositories[0]); shown("repository");
        plugins.addRepository(""); look("text entry"); item("textPad").close();
        win.back();
        item("keypad").ask({title: "Add a PC by address", hint: "192.168.1.10", done: "Add PC", left: ".", right: ":"}); look("number entry"); item("keypad").visible = false;
        pyro.open({endpoint: studio, identity: "abcd", label: "Studio PC"}, 120);
        bridge.bandwidthReady = true; bridge.budget = {rate: 942000, received: 5000, expected: 5000, usable: 850000, target: 620000, pace: 990};
        look("calibration");
        pyro.second = true; bridge.resultsReady = true; bridge.cells = Array(16).fill({state: "measured", wire: 400000, tier: 2, quality: 2});
        look("calibration results"); pyro.close();
        // In Tsuki's sandbox
        const tsuki = item("tsukiPage");
        backend.actions = backend.asker; backend.sandboxed = win.isolated = true;
        win.openSettings();
        page.rows.forEach((row, i) => { if (["tools", "updates"].includes(row.key)) { // the others are on the next page too
            page.view.currentIndex = i; look("settings in the sandbox");
        } });
        win.trail = ["pcs"]; win.go("plugins");
        tsuki.rows.forEach((row, i) => { if (tsuki.usable(i)) { tsuki.view.currentIndex = i; look("plugins in the sandbox"); } });
        win.trail = ["pcs"]; win.go("controllers"); look("controllers in the sandbox");
        backend.asker.reply(true, {controllers: [["a", "playstation", true], ["b", "xbox", false], ["c", "nintendo", false]].map(one => ({id: one[0], family: one[1], visible: true, telemetry: one[2], telemetryAvailable: one[2]}))});
        win.note = "A controller came or went, so this is a new list. Your changes were not saved."; look("controllers in the sandbox"); win.back();
        win.askSwitch(true); shown("switch to Tsuki");
        win.help(); shown("help in the sandbox");
        backend.actions = null; backend.sandboxed = win.isolated = false; win.trail = ["pcs"];
        return found;
    }
    function test_fits_data() {
        return [{tag: "TV", w: 1920, h: 1080}, {tag: "Steam Deck", w: 1280, h: 800}, {tag: "old monitor", w: 1024, h: 768}, {tag: "ultrawide", w: 3440, h: 1440}];
    }
    function test_fits(data) {
        failOnWarning(/Error|binding loop|undefined|Cannot|Unable/i);
        const services = createTemporaryObject(launcher, test), plugins = services.backend.plugins;
        plugins.files = plugins.files.concat(["scaler/video-filter.xanderfrangos.scaler", "picture-effects/video-draw.xanderfrangos.picture"]);
        win = services.window; backend = services.backend;
        win.width = data.w; win.height = data.h;
        win.requestActivate();
        tryCompare(win, "active", true);
        win.helper = services.hands;
        tryVerify(() => backend.plugins.loaded);
        Gamepad.Theme.still = true;
        for (const ep in backend.pcs) backend.availability(ep, ep === "192.0.2.12" ? "unavailable" : ep === "192.0.2.13" ? "candidate" : "paired", "abcd");
        backend.profiles = {"": {codec: "pyrowave", fps: 120, fpsPreset: "fixed"}, "192.0.2.10": {codec: "hevc", vsync: false}};
        backend.vrrSaved = {"": "1,8ms,9950,120,500,1"};
        win.catalog = Array.from({length: 14}, (_, i) => ({appid: String(i + 1), name: "Night Signal " + i, running: i === 3, hidden: false, boxart: ""}));
        win.rebuild("1"); win.hostName = "Studio PC";
        const all = [];
        for (const size of [80, 110, 120, 150]) {
            win.resize(size);
            compare(win.size, size);
            const found = tour();
            for (const page in found) for (const what of found[page]) all.push(size + "% " + page + ": " + what);
        }
        compare(all.join("\n"), "", "nothing is cut off");
    }
}
