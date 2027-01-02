import QtQuick
import QtQuick.Window
import "tsuki" as Tsuki

// A launcher for controllers and TVs, with the look of the fork's Gamepad UI.
// Tsuki's launcher program supplies backend, discovery and artwork, sets the
// required properties, and turns controller buttons into routePadButton calls.
Window {
    id: app
    required property var cliRequest
    required property var launcherPreferences
    required property var launcherUpdates
    property bool gamepadConnected: false
    readonly property bool sessionOwnsInput: task === "stream" || playing
    property var helper: nativeHalf.item // the native half, or null without it
    // Tsuki's sandbox runs this in a process without files, network or controllers, and does
    // the rest itself. It asks the user about some of it.
    property bool isolated: launcherPreferences.restrictedScene === true
    property bool startFullScreen: true
    property int size: 100 // of everything on screen, in percent of what fits a 1080p screen
    onHelperChanged: { const kept = helper?.load("interface").size; size = Number.isInteger(kept) ? Math.max(80, Math.min(150, kept)) : 100; }
    function resize(to) { // in the sandbox, Tsuki remembers the property "size"
        if (isolated || helper?.save("interface", {size: to})) size = to; else note = qsTr("Could not save this.");
    }

    property var trail: ["pcs"] // the page on screen, after the ones that back goes to
    readonly property string route: trail[trail.length - 1] // pcs, games, settings, controllers, plugins or plugin
    readonly property string pads: "core.controller-source.xanderfrangos.pads"
    // On Linux our controller code can take the place of Tsuki's, under Tsuki's name
    readonly property bool hasControllersPage: isolated ? canAsk : !!helper && (store.runs(pads) || store.replaced("core.sdl-gamepad"))
    readonly property bool keepsGames: backend.actions?.version === 1 // Tsuki does, with the settings for them
    readonly property bool canAsk: isolated && keepsGames
    property string task: "" // what the backend is working on
    property string note: ""
    // Steam adds a 32-bit and a 64-bit overlay to every program. Linux reports the one that doesn't fit, which isn't an error.
    function withoutOverlay(text, otherwise) {
        const rest = text.replace(/^ERROR: ld\.so: object .*gameoverlayrenderer\.so.* from LD_PRELOAD cannot be preloaded.*: ignored\.\s*/gm, "");
        return rest || (text ? otherwise : "");
    }
    property bool playing: false // the stream has the screen, and this window is hidden
    property int shownAs: Window.Windowed
    property bool leaving: false

    property string endpoint: ""
    property string hostName: ""
    property var catalog: []
    property bool showHidden: false
    property string runningId: ""
    property string wantOpen: "" // a PC to open once its check comes back
    property string wantPlay: "" // a game to start once the running one has quit
    property bool wantDirect: false
    property int polled: 0
    readonly property string runningName: catalog.find(game => game.appid === runningId)?.name || qsTr("Another game")

    title: qsTr("Tsuki")
    width: 1280; height: 720
    minimumWidth: 640; minimumHeight: 360
    color: Theme.background

    // What Tsuki's launcher program calls
    function markPhysicalInput(method) { if (!sessionOwnsInput) Tsuki.LauncherNavigation.inputMethod = method; }
    function routePadButton(family, button) { return helper?.readsControllers ? 0 : padKey(family, button); }
    function padKey(family, button) {
        if (playing || !visible || !active) return 0;
        const action = button === "start" ? "done" : Tsuki.LauncherNavigation.padAction(family || Tsuki.LauncherNavigation.family, button, app.swapPad);
        if (task === "stream" && action !== "back") return 0; // only the helper still reads controllers now
        return ({confirm: Qt.Key_Return, back: Qt.Key_Escape, options: Qt.Key_Menu, done: Qt.Key_F2,
                 up: Qt.Key_Up, down: Qt.Key_Down, left: Qt.Key_Left, right: Qt.Key_Right,
                 l: Qt.Key_PageUp, r: Qt.Key_PageDown})[action] || 0;
    }
    function smokeShelf() {
        const uses = ["run", "checkAddress", "savedPcs", "savedHost", "rememberedLibrary", "rememberPc", "forgetPc", "validEndpoint",
            "lastInfo", "wakePc", "libraryIdentity", "idleLibrary", "directApp", "setDirect", "hiddenApps", "setHidden", "selectApp",
            "videoProfile", "saveVideo", "vrr", "saveVrr", "preference", "diagnosticsDir", "autoDiscovery", "exitingViewer",
            "disconnectLocal", "cancelPair"].filter(name => typeof backend[name] !== "function");
        if (uses.length) console.error("Tsuki's launcher no longer has", uses.join(", "));
        library.sync([{appid: "4294967294", name: "Fixture", running: false, hidden: false, boxart: ""}]);
        if (nativeHalf.status !== Loader.Ready) console.error("The Gamepad UI runs without its helper");
        return !uses.length && gameGrid.view.count === 1 && options.args("1", false).length > 8 &&
            Theme.sora.status === FontLoader.Ready && Theme.figtree.status === FontLoader.Ready;
    }

    Loader { id: nativeHalf; source: "Native.qml" }
    Binding { target: app.helper; property: "active"; value: app.visible && app.active; when: !!app.helper }
    Binding { target: app.helper; property: "released"; value: app.playing; when: !!app.helper }
    Connections {
        target: app.helper
        function onPressed(family, button, again) { const key = app.padKey(family, button); if (key) app.helper.send(app, key, again); }
    }
    readonly property alias plugins: store
    // The control with focus. In a list that is the list, not the row.
    readonly property Item held: { let item = activeFocusItem; while (item && item.hint === undefined) item = item.parent; return item; }
    PluginStore { id: store; manager: backend.plugins; helper: app.helper; elsewhere: app.isolated; onFailed: why => app.note = why }
    onActiveChanged: if (active) store.load()

    // PCs
    ListModel { id: pcs }
    Tsuki.GameList { id: library }
    StreamOptions { id: options; refreshRates: app.launcherPreferences.refreshRates || []; paces: settingRows.paces; smoothsFrames: !!store.page(settingRows.repair)?.settings.some(s => s.key === "enabled"); sparing: app.canAsk }
    property bool swapPad: false // of the selected PC
    readonly property alias scopes: levels
    Scopes {
        id: levels
        engine: options; helper: app.helper; canKeepGames: app.keepsGames || (!app.isolated && !!app.helper); tsuki: app.keepsGames ? backend.actions : null; asks: app.canAsk
        ready: app.active && !app.task && !backend.calibration?.busy
        onFailed: why => app.note = why
        onRefused: game => app.notSaved(game)
        onSettledChanged: if (settled && goodbye.running) app.close()
        endpoints: () => { const all = Object.keys(backend.savedPcs()); for (let i = 0; i < pcs.count; ++i) if (!all.includes(pcs.get(i).endpoint)) all.push(pcs.get(i).endpoint); return all; }
    }
    SettingsRows {
        id: settingRows
        engine: options; scopes: levels; store: store; updates: app.launcherUpdates; preferences: app.launcherPreferences; app: app
        onStored: app.reread()
        onNoteChanged: if (note) app.note = note
        onReducedMotionChanged: Theme.still = reducedMotion
    }
    SharedPads { id: sharedPads; actions: app.canAsk ? backend.actions : null; runs: store.runs(app.pads); onFailed: why => app.note = why }
    onRouteChanged: { handover.stop(); if (route !== "settings") levels.store(); if (route !== "controllers") sharedPads.stop(); }
    // Tsuki keeps the settings of a game, and tells them without asking the user. It saves
    // what was changed for another game first, or that would be lost.
    property var loading: null // {scope, then, asked, mended}, the newest wish
    readonly property bool canLoad: keepsGames && !levels.heldGame && !levels.refusedGame && !backend.actions.busy
    onCanLoadChanged: Qt.callLater(load)
    function known(scope, then) { // then(whether they are known)
        if (!keepsGames) return then(true);
        const was = loading;
        if (was?.asked && was.scope.endpoint === scope.endpoint && was.scope.id === scope.id) loading = Object.assign({}, was, {then: ok => { was.then(ok); then(ok); }});
        else loading = {scope: scope, then: then, asked: false, mended: false};
        load();
    }
    function load() {
        if (!loading || loading.asked || !canLoad) return;
        const now = loading;
        now.asked = backend.actions.loadStream(now.scope.endpoint, now.scope.id);
        if (!now.asked) { loading = null; now.then(false); }
    }
    function notSaved(game) {
        if (leaving) return;
        const drop = () => { levels.discard(); if (!loading) known(game, () => { if (route === "settings") settingRows.refresh(); }); };
        sheet.show({title: qsTr("The settings for %1 were not saved").arg(game.name), text: qsTr("Tsuki did not accept them."),
            rows: [{label: qsTr("Try again"), run: () => levels.retry()}, {label: qsTr("Discard the changes"), run: drop}], cancelled: drop});
    }
    Connections {
        target: backend.actions ?? null
        ignoreUnknownSignals: true
        function onFinished(action, ok, value) {
            const at = value.ep ? app.pcAt(value.ep) : -1;
            if (action === "loadStream") {
                const was = app.loading;
                if (!was?.asked) return;
                if (ok && levels.loaded(was.scope, value.overrides || {}, !was.mended)) { app.loading = Object.assign({}, was, {asked: false, mended: true}); return; }
                app.loading = null; was.then(ok);
            } else if (action === "saveStream" || action === "clearGame") levels.answered(ok);
            else if (action === "forgetPc" && ok && at >= 0) pcs.remove(at);
            else if (action === "renamePc" && value.label && at >= 0) pcs.setProperty(at, "label", value.label);
            else if (action === "setAutoDiscovery") settingRows.discovers = backend.autoDiscovery();
        }
    }
    Connections {
        target: backend
        ignoreUnknownSignals: true // only the sandbox has them
        function onStreamProfileChanged(ep, ok) { levels.saved(ep, ok); app.reread(); if (app.route === "settings") settingRows.refresh(); }
        function onLibraryViewChanged() { const at = gameGrid.currentIndex; app.rebuild(at >= 0 && at < library.count ? library.get(at).appid : ""); }
    }
    // What only Tsuki can do there. It opens one thing every two seconds and says nothing about the
    // ones it skips. It saves nothing for us while another window has the focus, so changes go first.
    readonly property bool canShow: isolated && typeof backend.plugins.showSettings === "function"
    readonly property bool canSwitch: isolated && typeof backend.plugins.openBuiltIn === "function"
    function inTsuki(what, open) {
        const now = Date.now();
        if (handover.what === what && now - handover.last < handover.pause) return; // pressed twice
        levels.store();
        handover.what = what; handover.open = open; handover.since = now;
        handover.restart();
    }
    readonly property alias toTsuki: handover
    Timer {
        id: handover
        readonly property int pause: 2100
        property string what
        property var open
        property double since: 0
        property double last: 0
        interval: 50; repeat: true; triggeredOnStart: true
        onTriggered: {
            const now = Date.now();
            if (now - last < pause || (!levels.settled && now - since < 3000)) return; // or there is never an answer
            stop(); last = now; open();
        }
    }
    function askSwitch(plugins) {
        sheet.show({title: qsTr("Switch to Tsuki's launcher?"), text: qsTr("The Gamepad UI comes back when you start Tsuki again."),
            rows: [{label: qsTr("Switch"), run: () => inTsuki("switch", () => backend.plugins.openBuiltIn(plugins))}, {label: qsTr("Cancel")}]});
    }
    TsukiPlugins { id: tsukiPlugins; store: store; settings: settingRows }
    PluginRows { id: pluginRows; store: store; settings: settingRows }
    function pickPlugin(choice) { pluginsPage.showChoice(choice, text => note = text); } // which of several does a job
    function openPlugin(id) { pluginRows.plugin = id; go("plugin"); settingsPage.open(); }
    function reread() { swapPad = levels.read(endpoint).swapPad; }
    readonly property bool isFullScreen: visibility === Window.FullScreen
    function pcName(ep) { const at = pcAt(ep); return at >= 0 ? pcs.get(at).label : backend.savedPcs()[ep] || ep; }
    function pcAt(ep) {
        for (let i = 0; i < pcs.count; ++i) if (pcs.get(i).endpoint === ep) return i;
        return -1;
    }
    function addPc(ep, name) {
        const saved = backend.savedPcs()[ep], label = saved && saved !== ep ? saved : name || ep;
        const at = pcAt(ep);
        if (at >= 0) { if (label !== ep) pcs.setProperty(at, "label", label); return; }
        let to = 0;
        while (to < pcs.count && pcs.get(to).label.toLowerCase().localeCompare(label.toLowerCase()) <= 0) ++to;
        const focused = pcGrid.currentIndex;
        pcs.insert(to, {endpoint: ep, label: label, status: "checking", identity: ""});
        if (focused < 0) pcGrid.currentIndex = 0;
    }
    function select(ep) {
        if (endpoint === ep) return;
        endpoint = ep;
        reread();
    }
    function check(ep) {
        wantOpen = ep; note = "";
        pcs.setProperty(pcAt(ep), "status", "checking");
        backend.checkAddress(ep); // if another check is running, onAvailability tries again
    }
    function openPc(ep, all) {
        const pc = pcs.get(pcAt(ep));
        if (task || !pc) return;
        select(ep);
        if (cli.phase === "pc") cli.go(ep);
        else if (pc.status === "paired") browse(all);
        else if (pc.status === "candidate" || pc.status === "unverified") askPair(pc);
        else if (pc.status === "unsupported") note = qsTr("%1 doesn't offer a video format Tsuki can play.").arg(pc.label);
        else if (pc.status === "unavailable") pcMenu(ep);
        else check(ep);
    }
    function pcMenu(ep) {
        const pc = pcs.get(pcAt(ep));
        if (task || !pc) return;
        select(ep);
        const rows = [], label = pc.label, status = pc.status;
        if (status === "paired") rows.push({label: qsTr("Open"), run: () => openPc(ep)}, {label: qsTr("Show hidden games too"), run: () => openPc(ep, true)});
        if (status === "candidate" || status === "unverified") rows.push({label: qsTr("Pair"), run: () => openPc(ep)});
        if (status === "unavailable" && (isolated ? canAsk && backend.lastInfo(ep).canWake : backend.lastInfo(ep).mac)) rows.push({label: qsTr("Wake the PC"), run: () => {
            note = backend.wakePc(ep) ? qsTr("Waking %1. This can take a minute.").arg(label) : qsTr("Could not send the wake signal.");
        }});
        if (status !== "paired") rows.push({label: qsTr("Check again"), run: () => check(ep)});
        rows.push({label: qsTr("Stream settings for this PC"), run: () => openSettings({kind: "pc", endpoint: ep, name: label})});
        rows.push({label: qsTr("Rename..."), run: () => textPad.ask({title: qsTr("Rename %1").arg(label), start: label, valid: name => !!name.trim() && name.trim().length <= 64,
            then: name => { backend.rememberPc(ep, name.trim()); if (!canAsk) pcs.setProperty(pcAt(ep), "label", name.trim()); }})});
        if (status === "paired") {
            if (!isolated || canAsk) rows.push({label: qsTr("Test the network"), run: () => { if (run("test-network", [])) note = qsTr("Testing the network..."); }});
            if (backend.lastInfo(ep).sleep) rows.push({label: qsTr("Put the PC to sleep..."), run: () => sheet.show({title: qsTr("Put %1 to sleep?").arg(label), text: qsTr("Quit games on it first. You need a way to wake it again from here, such as Wake on LAN."), row: 1,
                rows: [{label: qsTr("Put to sleep"), run: () => { wantSleep = true; if (!run("ui-library-v3", [])) wantSleep = false; else note = qsTr("Contacting the PC..."); }}, {label: qsTr("Cancel")}]})});
        }
        if (Object.keys(backend.lastInfo(ep)).length) rows.push({label: qsTr("Details"), run: () => details(ep, label)});
        rows.push({label: qsTr("Remove from the list"), run: () => sheet.show({
            title: qsTr("Remove %1?").arg(label), text: qsTr("It stays paired, and comes back if it is found on the network."),
            rows: [{label: qsTr("Remove"), run: () => { backend.forgetPc(ep); if (!canAsk) pcs.remove(pcAt(ep)); }}, {label: qsTr("Cancel")}]
        })});
        sheet.show({title: label, text: ep, rows: rows});
    }
    property bool wantSleep: false // once Tsuki knows this PC again
    function details(ep, label) {
        const info = backend.lastInfo(ep), names = {name: qsTr("Name"), local: qsTr("Local address"), remote: qsTr("Remote address"), ipv6: "IPv6", mac: "MAC", httpsPort: qsTr("HTTPS port"), id: "ID"};
        sheet.show({title: label, text: [qsTr("Address in use: %1").arg(ep)].concat(Object.keys(names).filter(key => info[key] && info[key] !== true).map(key => names[key] + ": " + info[key])).join("\n"), rows: [{label: qsTr("Close")}]});
    }
    readonly property bool canCalibrate: !!backend.calibration
    function calibrate(scope) {
        const ready = [];
        for (let i = 0; i < pcs.count; ++i) { const pc = pcs.get(i); if (pc.status === "paired" && pc.identity && (scope.kind === "all" || pc.endpoint === scope.endpoint)) ready.push({endpoint: pc.endpoint, identity: pc.identity, label: pc.label}); }
        const start = pc => calibration.open(pc, options.inspect(levels.values({kind: "pc", endpoint: pc.endpoint})).fps);
        if (!ready.length) note = qsTr("The PC has to be online and paired for this.");
        else if (ready.length === 1) start(ready[0]);
        else sheet.show({title: qsTr("Calibrate for which PC?"), rows: ready.map(pc => ({label: pc.label, run: () => start(pc)}))});
    }

    // Tsuki.exe pair [PC], start PC GAME and quit PC. Without a PC, it is picked from the list.
    readonly property alias commands: cli
    QtObject {
        id: cli
        readonly property string command: app.cliRequest?.command || ""
        property string phase: "" // pc, pair, library, stream, quit, result
        function begin() {
            phase = "pc";
            if (app.cliRequest.endpoint) return go(app.cliRequest.endpoint);
            app.note = command === "pair" ? qsTr("Choose the PC to pair with.") : command === "quit" ? qsTr("Choose the PC whose game to quit.") : qsTr("Choose the PC to play on.");
            app.scan();
        }
        function go(ep) {
            if (!backend.validEndpoint(ep)) return end(false, qsTr("%1 isn't a valid address.").arg(ep));
            app.addPc(ep, ep); app.select(ep);
            pcGrid.currentIndex = app.pcAt(ep);
            phase = command === "pair" ? "pair" : "library";
            if (phase === "pair") return app.pair(app.pcName(ep));
            app.browse();
            app.wantDirect = false;
            starting.show({name: /^\d+$/.test(app.cliRequest.selector || "") || command === "quit" ? app.pcName(ep) : app.cliRequest.selector, boxart: ""}, qsTr("Contacting the PC..."));
        }
        function listed(ok) { // the PC's games are known
            starting.visible = false;
            if (!ok) return end(false, app.note || qsTr("The PC didn't answer."));
            if (command === "quit") {
                if (!app.runningId) return end(false, qsTr("Nothing is running on %1.").arg(app.hostName));
                phase = "quit";
                return app.askQuit();
            }
            const wanted = app.cliRequest.selector, found = app.catalog.filter(game => /^\d+$/.test(wanted) ? game.appid === wanted : game.name === wanted);
            if (found.length !== 1) return end(false, found.length ? qsTr("%1 has more than one game called %2. Use the number from list-apps.").arg(app.hostName).arg(wanted) : qsTr("%1 has no game called %2.").arg(app.hostName).arg(wanted));
            phase = "stream";
            app.play(found[0].appid);
        }
        property var exit: code => Qt.exit(code)
        function cancel() { if (phase) exit(1); }
        function end(ok, text) {
            phase = "result"; starting.visible = false;
            const leave = () => exit(ok ? 0 : 1);
            sheet.show({title: ok ? qsTr("Done") : qsTr("That didn't work"), text: text, rows: [{label: qsTr("Close"), run: leave}], cancelled: leave});
        }
    }
    function pair(label) {
        if (run("pair", [])) sheet.show({title: qsTr("Pairing with %1").arg(label), text: qsTr("Contacting the PC..."), rows: [{label: qsTr("Cancel"), run: () => backend.cancelPair()}], cancelled: () => backend.cancelPair()});
    }
    function askPair(pc) {
        const label = pc.label;
        sheet.show({title: qsTr("Pair with %1?").arg(label),
            text: pc.status === "unverified" ? qsTr("This PC was paired before, but could not be verified. Make sure it is the right one before pairing again.")
                                             : qsTr("You will get a PIN to enter on the PC."),
            rows: [{label: qsTr("Pair"), run: () => pair(label)}, {label: qsTr("Cancel")}]});
    }
    function scan() { if (!discoveryTimer.scanning) { discoveryTimer.scanning = true; discovery.scan(); } }

    // Games
    function run(command, args) {
        if (task || !endpoint) return false;
        task = command;
        if (backend.run(command, endpoint, args)) return true;
        task = "";
        note = qsTr("Tsuki could not start this.");
        return false;
    }
    function browse(all) {
        showHidden = all === true; wantDirect = !showHidden;
        catalog = []; library.clear(); runningId = ""; note = "";
        hostName = pcs.get(pcAt(endpoint)).label;
        artwork.reset("", "");
        trail = ["pcs", "games"];
        run("ui-library-v3", []);
        Qt.callLater(focusPage);
    }
    function rebuild(selected) {
        const hidden = backend.hiddenApps();
        for (const game of catalog) game.hidden = hidden.includes(game.appid);
        library.sync(catalog.filter(game => showHidden || !game.hidden || game.running));
        gameGrid.currentIndex = library.count ? Math.max(0, library.indexOfApp(selected)) : -1;
    }
    function play(id) {
        const game = catalog.find(entry => entry.appid === id);
        if (task || !game) return;
        if (runningId && runningId !== id) {
            sheet.show({title: qsTr("Quit %1?").arg(runningName), text: qsTr("Any unsaved progress will be lost. %1 will start once it has closed.").arg(game.name),
                rows: [{label: qsTr("Quit and play"), run: () => { if (quit()) wantPlay = id; }}, {label: qsTr("Cancel"), run: () => cli.cancel()}], cancelled: () => cli.cancel()});
            return;
        }
        note = "";
        streamed = id;
        starting.show(game, qsTr("Contacting the PC..."));
        const scope = {kind: "game", endpoint: endpoint, identity: backend.libraryIdentity(), id: id, name: game.name};
        known(scope, () => start(scope));
    }
    function start(scope) {
        const id = scope.id, game = scope, set = options.inspect(levels.values(scope));
        if (!starting.visible) return; // given up meanwhile
        if (helper) helper.announce({app: id, name: game.name, default_bitrate: set.recommended, min_bitrate: set.from, max_bitrate: set.to, vrr_possible: !noVrr});
        if (!run("stream", options.args(id, !!runningId))) { starting.visible = false; if (helper) helper.answer(); }
    }
    property bool noVrr: false // Tsuki said so when a stream started
    property string streamed: "" // the last game that was started
    property string wantResume: "" // to connect again with other settings
    function takeAnswer(id) { // what the in-stream menu wants changed
        const wants = helper ? helper.answer() : {}, set = {}, game = catalog.find(entry => entry.appid === id);
        if (Number.isInteger(wants.bitrate) && wants.bitrate >= 0) set.kbps = wants.bitrate;
        for (const key of ["vsync", "vrr"]) if (typeof wants[key] === "boolean") set[key] = wants[key];
        if (!Object.keys(set).length || !game) return;
        const scope = {kind: "game", endpoint: endpoint, identity: backend.libraryIdentity(), id: id, name: game.name};
        if (!levels.save(scope, Object.assign(levels.values(scope), set))) return note = qsTr("Could not save this.");
        wantResume = id;
    }
    function askReset(scope, then) {
        sheet.show({title: qsTr("Remove the settings for %1?").arg(scope.name), text: qsTr("It then streams with the settings for the PC."), rows: [{label: qsTr("Remove them"), run: then}, {label: qsTr("Cancel")}]});
    }
    function playDemo() {
        if (task) return;
        options.load(levels.values({kind: "all"}));
        task = "demo-video"; note = "";
        if (backend.run("demo-video", "", options.demoArgs())) { shownAs = visibility; playing = true; hide(); return; }
        task = ""; note = qsTr("Tsuki could not start this.");
    }
    function exportRecording() { note = backend.exportLatest() ? qsTr("Exporting...") : qsTr("There is nothing to export, or a stream is running."); }
    function askExit() {
        sheet.show({title: qsTr("Exit Tsuki?"), rows: [{label: qsTr("Exit"), run: exit}, {label: qsTr("Cancel")}]});
    }
    function exit() {
        leaving = true;
        levels.store();
        if (levels.settled) { close(); return; }
        note = qsTr("Saving...");
        goodbye.start();
    }
    Timer { id: goodbye; interval: 3000; onTriggered: app.close() } // without an answer
    function quit() {
        starting.show(catalog.find(entry => entry.appid === runningId) || {name: runningName, boxart: ""}, qsTr("Quitting the game..."));
        if (run("ui-quit-session-v1", [runningId])) return true;
        starting.visible = false;
        return false;
    }
    function askQuit() {
        sheet.show({title: qsTr("Quit %1?").arg(runningName), text: qsTr("Any unsaved progress will be lost."),
            rows: [{label: qsTr("Quit game"), run: quit}, {label: qsTr("Cancel"), run: () => cli.cancel()}], cancelled: () => cli.cancel()});
    }
    function gameMenu(index) {
        if (task || index < 0 || index >= library.count) return;
        const id = library.get(index).appid, game = catalog.find(entry => entry.appid === id), running = id === runningId;
        const direct = backend.directApp() === id, hidden = backend.hiddenApps().includes(id);
        const rows = [{label: running ? qsTr("Resume") : qsTr("Play"), run: () => play(id)}];
        if (running) rows.push({label: qsTr("Quit game"), run: askQuit});
        if (!hidden) rows.push({label: direct ? qsTr("Stop starting this with the PC") : qsTr("Start this when opening the PC"), run: () => backend.setDirect(direct ? "" : id)});
        if (hidden || (!running && !direct)) rows.push({label: hidden ? qsTr("Show in the list") : qsTr("Hide from the list"), run: () => { backend.setHidden(id, !hidden); rebuild(id); }});
        if (levels.canKeepGames) rows.push({label: qsTr("Stream settings for this game"), run: () => { const scope = {kind: "game", endpoint: endpoint, identity: backend.libraryIdentity(), id: id, name: game.name}; known(scope, ok => {
            if (route !== "games" || endpoint !== scope.endpoint) return; // gone elsewhere meanwhile
            if (ok) openSettings(scope); else note = qsTr("Could not read the game's settings. Please try again.");
        }); }});
        rows.push({label: qsTr("Stream settings for this PC"), run: () => openSettings({kind: "pc", endpoint: endpoint, name: hostName})});
        sheet.show({title: game.name, rows: rows});
        const scope = {kind: "game", endpoint: endpoint, identity: backend.libraryIdentity(), id: id, name: game.name};
        if (levels.canKeepGames) known(scope, ok => { if (ok && sheet.visible && sheet.rows === rows && Object.keys(levels.own(scope)).length) sheet.text = qsTr("Has settings that are only for this game."); });
    }

    // Moving around
    function focusPage() {
        if (playing) return;
        if (sheet.visible) sheet.forceActiveFocus();
        else if (keypad.visible) keypad.forceActiveFocus();
        else if (textPad.visible) textPad.forceActiveFocus();
        else if (calibration.visible) calibration.forceActiveFocus();
        else if (starting.visible) starting.forceActiveFocus();
        else if (route === "settings" || route === "plugin") settingsPage.forceActiveFocus();
        else if (route === "plugins") (isolated ? tsukiPage : pluginsPage).forceActiveFocus();
        else if (route === "controllers") controllersPage.forceActiveFocus();
        else if (route === "games") gameGrid.view.forceActiveFocus();
        else if (pcs.count) pcGrid.view.forceActiveFocus();
        else addButton.forceActiveFocus();
    }
    function openSettings(scope) {
        if (task) return;
        store.refresh();
        settingRows.open(scope || {kind: "all"});
        settingsPage.open();
        go("settings");
    }
    function go(page) { // or back to it, if it is further up the trail
        if (task || route === page) return;
        if (page === "controllers") { if (canAsk) sharedPads.start(); controllersPage.open(); }
        if (page === "plugins" && isolated) tsukiPage.open();
        else if (page === "plugins") { pluginsPage.now = options.read(""); pluginsPage.open(); }
        const at = trail.indexOf(page);
        trail = at >= 0 ? trail.slice(0, at + 1) : trail.concat([page]);
        note = "";
        focusPage();
    }
    readonly property var pageNames: ({pcs: qsTr("Computers"), games: hostName, settings: settingRows.all ? qsTr("Settings") : qsTr("Settings for %1").arg(settingRows.scope.name), controllers: qsTr("Controllers"), plugins: qsTr("Plugins"), plugin: pluginRows.page?.name || ""})
    function help() {
        const pad = Tsuki.LauncherNavigation.inputMethod === "controller", at = action => Tsuki.LauncherNavigation.label(action, app.swapPad);
        const more = !isolated ? [] : pad ? [qsTr("Start+Back+Y  Tsuki's launcher tools")] : [qsTr("F9  Tsuki's launcher tools"), qsTr("Ctrl+Shift+P  Plugin settings"), qsTr("F10  Tsuki's launcher")];
        sheet.show({title: qsTr("Help"), text: (pad ? [
                qsTr("%1  Select").arg(at("confirm")), qsTr("%1  Back").arg(at("back")), qsTr("%1  Options for a PC or game").arg(at("options")),
                qsTr("%1 or Start  Settings").arg(at("done")), qsTr("%1  Two rows up or down").arg(at("sections"))] : [
                qsTr("Enter  Select"), qsTr("Esc  Back"), qsTr("Menu  Options for a PC or game"), qsTr("F2  Settings"), qsTr("F5  Look for PCs"),
                qsTr("F11  Full screen"), qsTr("Page Up / Page Down  Two rows up or down")]).concat(more).join("\n"),
            rows: [{label: qsTr("Close")}].concat(!isolated ? [{label: qsTr("Setup guide in the browser"), run: () => launcherUpdates.openSetupGuide()}] : canSwitch ? [{label: qsTr("Tsuki's launcher"), run: () => askSwitch(false)}] : [])});
    }
    function back() {
        if (task) return;
        note = "";
        if (trail.length > 1) { if (route === "games") wantPlay = ""; trail = trail.slice(0, -1); }
        else { askExit(); return; }
        focusPage();
    }
    function toggleFullScreen() { visibility === Window.FullScreen ? showNormal() : showFullScreen(); }
    onClosing: event => {
        if (leaving || (!task && !playing)) return;
        event.accepted = false;
        note = qsTr("Wait for this to finish before closing Tsuki.");
    }
    Component.onCompleted: {
        startFullScreen ? showFullScreen() : show();
        Tsuki.LauncherNavigation.inputMethod = "keyboard";
        const saved = backend.savedPcs();
        for (const ep in saved) addPc(ep, saved[ep]);
        const last = backend.savedHost() || backend.rememberedLibrary();
        if (last) addPc(last, last);
        Theme.still = backend.reducedMotion();
        if (last || pcs.count) select(last || pcs.get(0).endpoint); else reread();
        pcGrid.currentIndex = pcs.count ? Math.max(0, pcAt(last)) : -1;
        focusPage();
        if (cli.command) { Qt.callLater(cli.begin); return; }
        if (backend.autoDiscovery()) scan();
    }
    Timer { // keeps every PC's state fresh, one check at a time
        interval: 2500; repeat: true; triggeredOnStart: true
        running: app.visible && app.active && !app.task && pcs.count > 0 && (!cli.phase || cli.phase === "pc")
        onTriggered: backend.checkAddress(app.wantOpen || (app.route === "games" ? app.endpoint : pcs.get(app.polled++ % pcs.count).endpoint))
    }
    Timer {
        id: discoveryTimer
        property bool scanning: false
        interval: 30000; repeat: true
        running: app.visible && app.active && app.route === "pcs" && backend.autoDiscovery()
        onTriggered: app.scan()
    }
    Connections {
        target: discovery
        function onCandidate(ep, name) {
            const first = !pcs.count;
            app.addPc(ep, name);
            if (first && app.route === "pcs") app.focusPage();
        }
        function onFinished() { discoveryTimer.scanning = false; }
    }
    Connections {
        target: artwork
        function onReady(id, url) {
            const at = library.indexOfApp(id);
            if (at >= 0) library.setProperty(at, "boxart", url);
            for (const game of app.catalog) if (game.appid === id) game.boxart = url;
        }
    }
    Connections {
        target: backend
        function onAvailability(ep, state, id) {
            const at = app.pcAt(ep);
            if (at >= 0) { pcs.setProperty(at, "status", state); pcs.setProperty(at, "identity", state === "paired" ? id || "" : ""); }
            if (app.task) return;
            if (app.wantOpen === ep) {
                app.wantOpen = "";
                if (app.route !== "pcs" || sheet.visible || keypad.visible || textPad.visible || calibration.visible || at < 0) return;
                if (state === "unavailable") app.note = qsTr("%1 didn't answer.").arg(pcs.get(at).label);
                else app.openPc(ep);
            } else if (app.wantOpen) backend.checkAddress(app.wantOpen);
            else if (app.route === "games" && ep === app.endpoint && !sheet.visible && (state !== "paired" || id !== backend.libraryIdentity())) {
                app.trail = ["pcs"];
                app.note = qsTr("%1 is no longer available.").arg(app.hostName);
                app.focusPage();
            }
        }
        function onSnapshot(name, list, selected) {
            const again = app.task === "refresh-library", old = new Map(app.catalog.map(game => [game.appid, game]));
            const at = app.pcAt(app.endpoint), focused = gameGrid.currentIndex;
            if (name) { app.hostName = name; if (at >= 0) pcs.setProperty(at, "label", backend.savedPcs()[app.endpoint] || name); }
            if (at >= 0) pcs.setProperty(at, "status", "paired");
            if (!again) artwork.reset(app.endpoint, backend.libraryIdentity());
            artwork.setRevisions(list);
            app.catalog = list.map(game => {
                const was = old.get(game.appid), kept = again && was && was.artworkRevision === game.artworkRevision ? was.boxart : "";
                return Object.assign({}, game, {boxart: kept || artwork.cached(game.appid) || game.boxart || ""});
            });
            const told = backend.lastInfo(app.endpoint).game;
            app.runningId = app.catalog.find(game => game.running)?.appid || (told && told !== "0" ? told : "");
            app.rebuild(again && focused >= 0 && focused < library.count ? library.get(focused).appid : selected);
            for (const game of app.catalog) if (!game.boxart) artwork.queue(game.appid);
        }
        function onPairingPin(pin) {
            if (app.task !== "pair" || !sheet.visible) return;
            sheet.big = pin;
            sheet.text = qsTr("Enter this PIN on the PC. In Sunshine and Apollo, it goes on the PIN page.");
        }
        function onMessage(text) { const told = app.withoutOverlay(text, ""); if (told) app.note = told; }
        function onExported(ok, result) { app.note = ok ? qsTr("Saved to %1").arg(result) : app.withoutOverlay(result, qsTr("Could not export this.")); }
        function onStageChanged(stage) { if (app.task === "stream" && !starting.stopping) starting.stage = stage; }
        function onLaunchWarning(code) {
            if (code.split(" ")[0] === "vrr") app.noVrr = true;
            const text = ({vrr: qsTr("VRR isn't available, so this stream won't use it."),
                "ultra-low-latency": qsTr("Ultra Low Latency isn't available on this display."),
                software: qsTr("Decoding without the graphics card. This can be slow."),
                "host-audio": qsTr("Sound could not start here, so it plays on the PC.")})[code.split(" ")[0]];
            if (text) starting.warning = text;
        }
        function onStreamConnected() {
            starting.visible = false;
            app.shownAs = app.visibility;
            app.playing = true;
            app.hide();
        }
        function onDone(ok) {
            const did = app.task;
            app.task = "";
            if (did === "ui-library-v3" && app.wantSleep) {
                app.wantSleep = false;
                app.catalog = []; library.clear(); app.runningId = "";
                if (ok && backend.lastInfo(app.endpoint).sleep && app.run("sleep", [])) { app.note = qsTr("Putting %1 to sleep...").arg(app.pcName(app.endpoint)); return; }
                if (!app.note || ok) app.note = qsTr("%1 can't be put to sleep from here.").arg(app.pcName(app.endpoint));
            } else if (did === "sleep") {
                if (ok) app.note = qsTr("%1 is going to sleep.").arg(app.pcName(app.endpoint));
            } else if (did === "test-network") {
                sheet.show({title: qsTr("Network test"), text: app.note, rows: [{label: qsTr("Close")}]});
                app.note = "";
            } else if (did === "ui-library-v3" && cli.phase === "library") {
                cli.listed(ok);
            } else if (did === "pair" && cli.phase === "pair") {
                sheet.close();
                cli.end(ok, ok ? qsTr("Paired with %1.").arg(app.pcName(app.endpoint)) : app.note);
                app.note = "";
            } else if (did === "ui-quit-session-v1" && cli.phase === "quit") {
                cli.end(ok, ok ? qsTr("The game was quit.") : app.note);
            } else if (did === "pair") {
                if (ok) { sheet.close(); app.browse(); }
                else if (sheet.visible) sheet.show({title: qsTr("Pairing didn't work"), text: app.note, rows: [{label: qsTr("Close")}]});
                app.note = "";
            } else if (did === "ui-library-v3" && ok && app.wantDirect && backend.directApp() && backend.idleLibrary()) {
                app.play(backend.directApp());
            } else if (did === "ui-quit-session-v1") {
                starting.visible = false;
                if (!ok) app.wantPlay = "";
                const why = app.note;
                app.run("refresh-library", []);
                app.note = why;
            } else if (did === "refresh-library") {
                const id = app.wantPlay, again = app.wantResume;
                app.wantPlay = app.wantResume = "";
                if (ok && id && !app.runningId) app.play(id);
                else if (ok && again && app.runningId === again) app.play(again);
                else if (again) app.note = qsTr("The new settings are saved, but the game is no longer running.");
            } else if (did === "demo-video") {
                app.playing = false;
                app.visibility = app.shownAs;
                app.requestActivate();
                store.reload();
            } else if (did === "stream") {
                starting.visible = false;
                store.reload();
                app.takeAnswer(app.streamed);
                if (cli.phase === "stream" && !app.wantResume) {
                    if (ok && app.playing) { cli.exit(0); return; }
                    if (app.playing) { app.playing = false; app.visibility = app.shownAs; }
                    cli.end(false, ok ? qsTr("The stream ended before it connected.") : app.note);
                    return;
                }
                if (app.playing) {
                    app.playing = false;
                    if (ok && backend.exitingViewer() && !app.wantResume) { app.leaving = true; app.close(); return; }
                    app.visibility = app.shownAs;
                    app.requestActivate();
                }
                const why = app.note;
                app.run("refresh-library", []);
                app.note = why;
            }
            app.focusPage();
        }
    }

    // Everything is laid out for a 1080p screen and scaled to the window. At 150%, that
    // leaves room for 1280x720 on a TV, and never less than 960x720.
    FocusScope {
        id: scene
        readonly property real unit: Math.max(0.2, Math.min(app.width / 1440, app.height / 1080)) * app.size / 100
        readonly property real side: width * 0.0375
        width: app.width / unit; height: app.height / unit
        scale: unit; transformOrigin: Item.TopLeft
        focus: true
        Keys.onPressed: event => {
            const menu = sheet.visible || keypad.visible || textPad.visible || calibration.visible || starting.visible;
            const grid = app.route === "games" ? gameGrid : app.route === "pcs" ? pcGrid : null;
            if (event.key === Qt.Key_F11) app.toggleFullScreen();
            else if (menu) return;
            else if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) app.back();
            else if (event.key === Qt.Key_F1) app.help();
            else if (event.key === Qt.Key_F2) app.openSettings();
            else if (event.key === Qt.Key_F5 && app.route === "pcs") app.scan();
            else if (event.key === Qt.Key_F5 && refreshButton.visible) refreshButton.clicked();
            else if (event.key === Qt.Key_Menu && grid) { if (grid.activeFocus && grid.view.usable()) grid.optionsRequested(grid.currentIndex); }
            else if ((event.key === Qt.Key_PageUp || event.key === Qt.Key_PageDown) && grid && grid.currentIndex >= 0)
                grid.currentIndex = Math.max(0, Math.min(grid.view.count - 1, grid.currentIndex + (event.key === Qt.Key_PageUp ? -2 : 2) * grid.columns));
            else return;
            event.accepted = true;
        }

        Backdrop {
            objectName: "backdrop"
            anchors.fill: parent
            helped: nativeHalf.status === Loader.Ready; unit: scene.unit
            art: !app.trail.includes("games") || gameGrid.currentIndex < 0 || gameGrid.currentIndex >= library.count ? "" : library.get(gameGrid.currentIndex).boxart
        }

        FocusScope {
            id: top
            readonly property list<Item> pills: [backButton, updateButton, helpButton, addButton, refreshButton, controllersButton, settingsButton, pluginButton]
            property Item last: null // where focus was before
            x: scene.side; y: 34; width: parent.width - 2 * x; height: 60
            function enter() {
                const usual = app.route === "pcs" ? addButton : app.route === "games" ? settingsButton : refreshButton.visible ? refreshButton : backButton;
                (last?.visible ? last : usual).forceActiveFocus();
            }
            function step(by) {
                for (let i = pills.findIndex(pill => pill.activeFocus) + by; i >= 0 && i < pills.length; i += by)
                    if (pills[i].visible) { last = pills[i]; last.forceActiveFocus(); return; }
            }
            Connections { target: app; function onRouteChanged() { top.last = null; } }
            Keys.onLeftPressed: step(-1)
            Keys.onRightPressed: step(1)
            Keys.onDownPressed: app.focusPage()
            Pill { id: backButton; visible: app.trail.length > 1; anchors.verticalCenter: parent.verticalCenter; icon: "art/arrow.svg"; Accessible.name: qsTr("Back"); onClicked: app.back() }
            Text { // where this is, with the way here in gray
                id: title
                objectName: "title"
                readonly property var names: app.trail.map(page => app.pageNames[page].replace(/&/g, "&amp;").replace(/</g, "&lt;"))
                anchors.verticalCenter: parent.verticalCenter
                x: backButton.visible ? backButton.width + 20 : 0; width: bar.x - x - 32
                TextMetrics { id: whole; font: title.font; text: app.trail.map(page => app.pageNames[page]).join("  ›  ") }
                readonly property var shown: names.length > 1 && whole.advanceWidth > width ? ["…", names[names.length - 1]] : names // the page matters most
                textFormat: Text.StyledText
                text: shown.length > 1 ? "<font color=\"" + Theme.secondary + "\">" + shown.slice(0, -1).join("  ›  ") + "  ›  </font>" + shown[shown.length - 1] : shown[0]
                font.family: Theme.display; font.pixelSize: 39; color: Theme.text; elide: Text.ElideRight
            }
            Row {
                id: bar
                readonly property bool compact: scene.width < 1700
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                spacing: 16
                Label { visible: app.route === "settings" && !bar.compact; anchors.verticalCenter: parent.verticalCenter; rightPadding: 8; text: qsTr("Tsuki %1").arg(app.launcherUpdates.version); font.pixelSize: 21; color: Theme.tertiary }
                Pill {
                    id: updateButton
                    visible: app.launcherUpdates.stateName === "Available"
                    icon: "art/update.svg"; text: qsTr("Update"); compact: bar.compact
                    onClicked: sheet.show({title: qsTr("Tsuki %1 is available").arg(app.launcherUpdates.pendingVersion), text: qsTr("This opens the download page. Installing it is up to you."), rows: [
                        {label: qsTr("Open the download page"), run: () => { if (!app.launcherUpdates.openDownload()) app.note = qsTr("Could not open the browser."); }},
                        {label: qsTr("Dismiss this update"), run: () => app.launcherUpdates.dismiss()}, {label: qsTr("Later")}]})
                }
                Pill { id: helpButton; icon: "art/help.svg"; Accessible.name: qsTr("Help"); onClicked: app.help() }
                Pill { id: addButton; visible: app.route === "pcs"; focus: true; icon: "art/add_pc.svg"; text: qsTr("Add PC"); compact: bar.compact; onClicked: if (!app.task) keypad.ask({title: qsTr("Add a PC by address"), hint: "192.168.1.10", done: qsTr("Add PC"), left: ".", right: ":", valid: address => backend.validEndpoint(address),
                    then: address => { app.addPc(address, address); backend.rememberPc(address, address); pcGrid.currentIndex = app.pcAt(address); app.check(address); }}) }
                Pill { id: refreshButton; objectName: "refreshButton"; visible: app.route === "controllers" && app.canAsk; text: qsTr("Refresh"); onClicked: { app.note = ""; sharedPads.ask(); } }
                Pill {
                    id: controllersButton
                    readonly property var pads: app.helper?.controllers || []
                    readonly property var levels: pads.map(pad => pad.battery).filter(level => level >= 0 && level <= 3)
                    visible: app.hasControllersPage && app.route !== "controllers"
                    icon: "art/gamepad.svg"; text: qsTr("Controllers"); compact: bar.compact
                    onClicked: app.go("controllers")
                    Label { visible: controllersButton.pads.length > 0; anchors.verticalCenter: parent.verticalCenter; text: controllersButton.pads.length; font.weight: Font.DemiBold; color: controllersButton.ink }
                    Battery { anchors.verticalCenter: parent.verticalCenter; level: controllersButton.levels.length ? Math.min(...controllersButton.levels) : -1; ink: controllersButton.lit ? Theme.accentText : Theme.secondary }
                }
                Pill { id: settingsButton; visible: app.route !== "settings"; icon: "art/settings.svg"; text: qsTr("Settings"); compact: bar.compact; onClicked: app.openSettings() }
                Pill { id: pluginButton; visible: app.route !== "plugins"; icon: "art/plugin.svg"; text: qsTr("Plugins"); compact: bar.compact; onClicked: app.go("plugins") }
                Label {
                    id: clock
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: 16
                    font.pixelSize: 28; color: Theme.secondary
                    function tell() { text = new Date().toLocaleTimeString(Qt.locale(), Locale.ShortFormat); }
                    Timer { interval: 5000; repeat: true; triggeredOnStart: true; running: app.visible; onTriggered: clock.tell() }
                }
            }
        }

        Item {
            id: page
            anchors { left: parent.left; right: parent.right; top: top.bottom; bottom: foot.top }
            Keys.onUpPressed: top.enter()
            ControllersPage {
                id: controllersPage
                objectName: "controllersPage"
                visible: app.route === "controllers"
                x: scene.side - 24; width: parent.width - 2 * x; height: parent.height
                helper: app.canAsk ? sharedPads : app.helper
                onLeftTop: top.enter()
            }

            CardGrid {
                id: pcGrid
                objectName: "pcGrid"
                visible: app.route === "pcs"
                x: scene.side - bleed; width: parent.width - 2 * x; height: parent.height
                cardWidth: 312; cardHeight: 354; gap: 46
                hint: currentIndex >= 0 && currentIndex < pcs.count ? ({paired: qsTr("Open"), candidate: qsTr("Pair"), unverified: qsTr("Pair")})[pcs.get(currentIndex).status] || qsTr("Select") : ""
                model: pcs
                onActivated: index => app.openPc(pcs.get(index).endpoint)
                onOptionsRequested: index => app.pcMenu(pcs.get(index).endpoint)
                delegate: Cell {
                    id: pcCell
                    required property string label
                    required property string status
                    grid: pcGrid
                    required property string endpoint
                    PcCard { name: pcCell.label; address: pcCell.endpoint; status: pcCell.status; picked: pcCell.picked }
                }
            }
            Column {
                visible: app.route === "pcs" && !pcs.count
                anchors.centerIn: parent
                spacing: 16
                Image { anchors.horizontalCenter: parent.horizontalCenter; source: "art/pc.svg"; sourceSize: Qt.size(160, 160); opacity: 0.25 }
                Label { anchors.horizontalCenter: parent.horizontalCenter; text: discoveryTimer.scanning ? qsTr("Looking for PCs on your network...") : qsTr("No PCs yet"); font.family: Theme.display; font.pixelSize: 39 }
                Label { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("If a PC doesn't show up, use Add PC at the top."); font.pixelSize: 28; color: Theme.secondary }
            }
            CardGrid {
                id: gameGrid
                objectName: "gameGrid"
                visible: app.route === "games"
                x: scene.side - bleed; width: parent.width - 2 * x; height: parent.height
                below: 44
                hint: currentIndex >= 0 && currentIndex < library.count && library.get(currentIndex).appid === app.runningId ? qsTr("Open") : qsTr("Play")
                model: library
                onActivated: index => { const id = library.get(index).appid; id === app.runningId ? app.gameMenu(index) : app.play(id); }
                onOptionsRequested: index => app.gameMenu(index)
                onCurrentIndexChanged: if (activeFocus && currentIndex >= 0 && currentIndex < library.count) backend.selectApp(library.get(currentIndex).appid)
                delegate: Cell {
                    id: gameCell
                    required property string name
                    required property string boxart
                    required property bool running
                    required property bool hidden
                    grid: gameGrid
                    opacity: hidden ? 0.4 : 1
                    GameCard { name: gameCell.name; art: gameCell.boxart; running: gameCell.running; picked: gameCell.picked }
                }
            }
            Label {
                visible: app.route === "games" && !library.count
                anchors.centerIn: parent
                text: app.task ? qsTr("Loading games...") : qsTr("No games to show")
                font.family: Theme.display; font.pixelSize: 39
            }
            SettingsPage {
                id: settingsPage
                objectName: "settingsPage"
                visible: app.route === "settings" || app.route === "plugin"
                x: scene.side - 24; width: parent.width - 2 * x; height: parent.height
                model: app.route === "plugin" ? pluginRows : settingRows; sheet: sheet; keypad: keypad
                onLeftTop: top.enter()
            }
            SettingsPage {
                id: tsukiPage
                objectName: "tsukiPage"
                visible: app.route === "plugins" && app.isolated
                x: scene.side - 24; width: parent.width - 2 * x; height: parent.height
                model: tsukiPlugins; sheet: sheet; keypad: keypad
                onLeftTop: top.enter()
            }
            PluginsPage {
                id: pluginsPage
                objectName: "pluginsPage"
                visible: app.route === "plugins" && !app.isolated
                x: scene.side - 24; width: parent.width - 2 * x; height: parent.height
                store: store; sheet: sheet; textPad: textPad
                onLeftTop: top.enter()
                onSettingsWanted: id => app.openPlugin(id)
            }
        }

        Item {
            id: foot
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 76
            z: hints.menu ? 1 : 0 // the hints stay readable over a menu
            Label {
                x: scene.side; width: hints.x - x - 32; anchors.verticalCenter: parent.verticalCenter
                text: app.note; font.pixelSize: 21; color: Theme.attention; wrapMode: Text.Wrap; maximumLineCount: 3
                lineHeightMode: Text.FixedHeight; lineHeight: 25 // so that three lines fit with any font
            }
            Row {
                id: hints
                objectName: "hints"
                readonly property bool menu: sheet.visible || keypad.visible || textPad.visible || calibration.visible
                anchors.right: parent.right; anchors.rightMargin: scene.side; anchors.verticalCenter: parent.verticalCenter
                spacing: 32
                opacity: Tsuki.LauncherNavigation.pointer || starting.visible ? 0 : 1
                Behavior on opacity { NumberAnimation { duration: Theme.normal } }
                Hint { action: "confirm"; swapped: app.swapPad; visible: app.held?.hint !== ""; text: app.held?.hint || qsTr("Select") }
                Hint { action: "options"; swapped: app.swapPad; visible: !hints.menu && (app.held === pcGrid.view || app.held === gameGrid.view); text: qsTr("Options") }
                Hint { action: "options"; swapped: app.swapPad; visible: !hints.menu && settingsPage.resettable; text: settingsPage.resettable ? settingsPage.model.resetText(settingsPage.row) : "" }
                Hint { action: "options"; swapped: app.swapPad; visible: textPad.visible; text: qsTr("Delete") }
                Hint { action: "sections"; swapped: app.swapPad; visible: !hints.menu && (app.held === pluginsPage.view || [settingsPage, tsukiPage].some(page => app.held === page.view && page.sections.length > 1)); text: app.held === pluginsPage.view ? qsTr("Pages") : qsTr("Sections") }
                Hint { action: "done"; swapped: app.swapPad; visible: textPad.visible || (!hints.menu && app.route !== "settings"); text: textPad.visible ? textPad.what.done || qsTr("Done") : qsTr("Settings") }
                Hint { action: "back"; swapped: app.swapPad; text: hints.menu ? qsTr("Close") : app.trail.length > 1 ? qsTr("Back") : qsTr("Exit") }
            }
        }

        FocusRing { holder: app.held; on: !Tsuki.LauncherNavigation.pointer }
        Sheet { id: sheet; objectName: "sheet"; z: 1; onVisibleChanged: if (!visible) Qt.callLater(app.focusPage) }
        Calibration {
            id: calibration
            objectName: "calibration"
            bridge: backend.calibration
            message: app.withoutOverlay(bridge.message, qsTr("The test didn't work. Please test the network again."))
            onClosed: Qt.callLater(app.focusPage)
            onSaved: ep => { app.reread(); if (app.route === "settings") settingRows.refresh(); app.note = qsTr("Saved for %1.").arg(app.pcName(ep)); }
        }
        TextPad { id: textPad; objectName: "textPad"; onVisibleChanged: if (!visible) Qt.callLater(app.focusPage) }
        Keypad {
            id: keypad
            objectName: "keypad"
            onVisibleChanged: if (!visible) Qt.callLater(app.focusPage)
        }

        FocusScope { // while a game starts or quits
            id: starting
            property string name
            property string art
            property string stage
            property string warning
            property bool stopping: false
            anchors.fill: parent
            visible: false
            function show(game, text) { name = game.name; art = game.boxart || ""; stage = text; warning = ""; stopping = false; visible = true; forceActiveFocus(); }
            Keys.onEscapePressed: if (app.task === "stream" && !stopping) { stopping = true; stage = qsTr("Stopping..."); backend.disconnectLocal(); }
            MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }
            Backdrop { anchors.fill: parent; helped: nativeHalf.status === Loader.Ready; unit: scene.unit; art: starting.art }
            Column {
                anchors.centerIn: parent
                width: parent.width - 4 * scene.side
                spacing: 24
                Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: starting.name; font.family: Theme.display; font.pixelSize: 54; wrapMode: Text.Wrap; maximumLineCount: 2 }
                Row { // three dots, taking turns
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 14
                    Repeater {
                        model: 3
                        Rectangle {
                            id: dot
                            required property int index
                            width: 14; height: 14; radius: 7; color: Theme.accent; opacity: 0.25
                            SequentialAnimation on opacity {
                                running: starting.visible; loops: Animation.Infinite
                                PauseAnimation { duration: dot.index * 200 }
                                NumberAnimation { to: 1; duration: 200 }
                                NumberAnimation { to: 0.25; duration: 400 }
                                PauseAnimation { duration: 400 - dot.index * 200 }
                            }
                        }
                    }
                }
                Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: starting.stage; font.pixelSize: 28; color: Theme.secondary }
                Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; visible: !!text; text: starting.warning; color: Theme.attention; wrapMode: Text.Wrap }
            }
            Label {
                objectName: "menuTip"
                anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 60
                visible: app.task === "stream"
                text: {
                    const pad = Tsuki.LauncherNavigation.inputMethod === "controller";
                    if (!store.runs(settingRows.menu)) return pad ? qsTr("Start+Select+L1+R1 disconnects.") : qsTr("Ctrl+Alt+Shift+Q disconnects.");
                    const how = !app.isolated ? store.value(settingRows.menu, "shortcut") : (store.value(app.pads, "sandbox_shortcut") || "Start+Y").replace("Only ", ""), hold = /^Hold (.*)$/.exec(how);
                    return !pad ? qsTr("Ctrl+Alt+Shift+O opens the menu.") : hold ? qsTr("Hold %1 to open the menu.").arg(hold[1]) : qsTr("%1 opens the menu.").arg(how);
                }
                font.pixelSize: 21; color: Theme.tertiary
            }
        }
    }
}
