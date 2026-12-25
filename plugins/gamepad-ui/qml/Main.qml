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
    property var helper: native.item // the native half, or null without it
    property bool startFullScreen: true

    property var trail: ["pcs"] // the page on screen, after the ones that back goes to
    readonly property string route: trail[trail.length - 1] // pcs, games, settings or controllers
    readonly property string pads: "core.controller-source.xanderfrangos.pads"
    readonly property bool hasControllersPage: !!helper && store.runs(pads)
    property string task: "" // what the backend is working on
    property string note: ""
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
        const action = button === "start" ? "done" : Tsuki.LauncherNavigation.padAction(family || Tsuki.LauncherNavigation.family, button, options.swapPad);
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
        if (native.status !== Loader.Ready) console.error("The Gamepad UI runs without its helper");
        return !uses.length && gameGrid.view.count === 1 && options.args("1", false).length > 8 &&
            Theme.sora.status === FontLoader.Ready && Theme.figtree.status === FontLoader.Ready;
    }

    Loader { id: native; source: "Native.qml" }
    Binding { target: app.helper; property: "active"; value: app.visible && app.active; when: !!app.helper }
    Binding { target: app.helper; property: "released"; value: app.playing; when: !!app.helper }
    Binding { target: app.helper; property: "rules"; value: store.values(app.pads); when: !!app.helper }
    Connections {
        target: app.helper
        function onPressed(family, button, again) { const key = app.padKey(family, button); if (key) app.helper.send(app, key, again); }
    }
    readonly property alias plugins: store
    // The control with focus. In a list that is the list, not the row.
    readonly property Item held: { let item = activeFocusItem; while (item && item.hint === undefined) item = item.parent; return item; }
    PluginStore { id: store; manager: backend.plugins; onFailed: why => app.note = why }
    onActiveChanged: if (active) store.load()

    // PCs
    ListModel { id: pcs }
    Tsuki.GameList { id: library }
    StreamOptions { id: options; refreshRates: app.launcherPreferences.refreshRates || [] }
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
        pcs.insert(to, {endpoint: ep, label: label, status: "checking"});
        if (focused < 0) pcGrid.currentIndex = 0;
    }
    function select(ep) {
        if (endpoint === ep) return;
        endpoint = ep;
        options.restore(ep);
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
        if (pc.status === "paired") browse(all);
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
        if (status === "unavailable" && backend.lastInfo(ep).mac) rows.push({label: qsTr("Wake the PC"), run: () => {
            note = backend.wakePc(ep) ? qsTr("Waking %1. This can take a minute.").arg(label) : qsTr("Could not send the wake signal.");
        }});
        if (status !== "paired") rows.push({label: qsTr("Check again"), run: () => check(ep)});
        rows.push({label: qsTr("Stream settings"), run: () => openSettings()});
        rows.push({label: qsTr("Remove from the list"), run: () => sheet.show({
            title: qsTr("Remove %1?").arg(label), text: qsTr("It stays paired, and comes back if it is found on the network."),
            rows: [{label: qsTr("Remove"), run: () => { backend.forgetPc(ep); pcs.remove(pcAt(ep)); }}, {label: qsTr("Cancel")}]
        })});
        sheet.show({title: label, text: ep, rows: rows});
    }
    function askPair(pc) {
        const label = pc.label;
        sheet.show({title: qsTr("Pair with %1?").arg(label),
            text: pc.status === "unverified" ? qsTr("This PC was paired before, but could not be verified. Make sure it is the right one before pairing again.")
                                             : qsTr("You will get a PIN to enter on the PC."),
            rows: [{label: qsTr("Pair"), run: () => {
                if (run("pair", [])) sheet.show({title: qsTr("Pairing with %1").arg(label), text: qsTr("Contacting the PC..."), rows: [{label: qsTr("Cancel"), run: () => backend.cancelPair()}], cancelled: () => backend.cancelPair()});
            }}, {label: qsTr("Cancel")}]});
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
                rows: [{label: qsTr("Quit and play"), run: () => { if (quit()) wantPlay = id; }}, {label: qsTr("Cancel")}]});
            return;
        }
        note = "";
        starting.show(game, qsTr("Contacting the PC..."));
        if (!run("stream", options.args(id, !!runningId))) starting.visible = false;
    }
    function quit() {
        starting.show(catalog.find(entry => entry.appid === runningId) || {name: runningName, boxart: ""}, qsTr("Quitting the game..."));
        if (run("ui-quit-session-v1", [runningId])) return true;
        starting.visible = false;
        return false;
    }
    function askQuit() {
        sheet.show({title: qsTr("Quit %1?").arg(runningName), text: qsTr("Any unsaved progress will be lost."),
            rows: [{label: qsTr("Quit game"), run: quit}, {label: qsTr("Cancel")}]});
    }
    function gameMenu(index) {
        if (task || index < 0 || index >= library.count) return;
        const id = library.get(index).appid, game = catalog.find(entry => entry.appid === id), running = id === runningId;
        const direct = backend.directApp() === id, hidden = backend.hiddenApps().includes(id);
        const rows = [{label: running ? qsTr("Resume") : qsTr("Play"), run: () => play(id)}];
        if (running) rows.push({label: qsTr("Quit game"), run: askQuit});
        if (!hidden) rows.push({label: direct ? qsTr("Stop starting this with the PC") : qsTr("Start this when opening the PC"), run: () => backend.setDirect(direct ? "" : id)});
        if (hidden || (!running && !direct)) rows.push({label: hidden ? qsTr("Show in the list") : qsTr("Hide from the list"), run: () => { backend.setHidden(id, !hidden); rebuild(id); }});
        rows.push({label: qsTr("Stream settings"), run: openSettings});
        sheet.show({title: game.name, rows: rows});
    }

    // Moving around
    function focusPage() {
        if (playing) return;
        if (sheet.visible) sheet.forceActiveFocus();
        else if (keypad.visible) keypad.forceActiveFocus();
        else if (starting.visible) starting.forceActiveFocus();
        else if (route === "settings") settingsList.forceActiveFocus();
        else if (route === "controllers") controllersPage.forceActiveFocus();
        else if (route === "games") gameGrid.view.forceActiveFocus();
        else if (pcs.count) pcGrid.view.forceActiveFocus();
        else addButton.forceActiveFocus();
    }
    function openSettings() {
        settingsList.currentIndex = 0;
        go("settings");
    }
    function go(page) { // or back to it, if it is further up the trail
        if (task || route === page) return;
        if (page === "controllers") controllersPage.open();
        const at = trail.indexOf(page);
        trail = at >= 0 ? trail.slice(0, at + 1) : trail.concat([page]);
        note = "";
        focusPage();
    }
    readonly property var pageNames: ({pcs: qsTr("Computers"), games: hostName, settings: qsTr("Stream settings"), controllers: qsTr("Controllers")})
    function help() {
        const pad = Tsuki.LauncherNavigation.inputMethod === "controller", at = action => Tsuki.LauncherNavigation.label(action, options.swapPad);
        sheet.show({title: qsTr("Help"), text: (pad ? [
                qsTr("%1  Select").arg(at("confirm")), qsTr("%1  Back").arg(at("back")), qsTr("%1  Options for a PC or game").arg(at("options")),
                qsTr("%1 or Start  Settings").arg(at("done")), qsTr("%1  Two rows up or down").arg(at("sections"))] : [
                qsTr("Enter  Select"), qsTr("Esc  Back"), qsTr("Menu  Options for a PC or game"), qsTr("F2  Settings"), qsTr("F5  Look for PCs"),
                qsTr("F11  Full screen"), qsTr("Page Up / Page Down  Two rows up or down")]).join("\n"),
            rows: [{label: qsTr("Close")}, {label: qsTr("Setup guide in the browser"), run: () => launcherUpdates.openSetupGuide()}]});
    }
    function back() {
        if (task) return;
        note = "";
        if (trail.length > 1) { if (route === "games") wantPlay = ""; trail = trail.slice(0, -1); }
        else { sheet.show({title: qsTr("Exit Tsuki?"), rows: [{label: qsTr("Exit"), run: () => { leaving = true; close(); }}, {label: qsTr("Cancel")}]}); return; }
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
        if (cliRequest && cliRequest.command) { // left out of this proof of concept
            console.error("The Gamepad UI can't run launcher commands yet:", cliRequest.command);
            Qt.callLater(Qt.exit, 1);
            return;
        }
        const saved = backend.savedPcs();
        for (const ep in saved) addPc(ep, saved[ep]);
        const last = backend.savedHost() || backend.rememberedLibrary();
        if (last) addPc(last, last);
        if (last || pcs.count) select(last || pcs.get(0).endpoint); else options.restore("");
        pcGrid.currentIndex = pcs.count ? Math.max(0, pcAt(last)) : -1;
        if (backend.autoDiscovery()) scan();
        focusPage();
    }
    Timer { // keeps every PC's state fresh, one check at a time
        interval: 2500; repeat: true; triggeredOnStart: true
        running: app.visible && app.active && !app.task && pcs.count > 0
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
            if (at >= 0) pcs.setProperty(at, "status", state);
            if (app.task) return;
            if (app.wantOpen === ep) {
                app.wantOpen = "";
                if (app.route !== "pcs" || sheet.visible || keypad.visible || at < 0) return;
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
        function onMessage(text) { app.note = text; }
        function onStageChanged(stage) { if (app.task === "stream" && !starting.stopping) starting.stage = stage; }
        function onLaunchWarning(code) {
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
            if (did === "pair") {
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
                const id = app.wantPlay;
                app.wantPlay = "";
                if (ok && id && !app.runningId) app.play(id);
            } else if (did === "stream") {
                starting.visible = false;
                if (app.playing) {
                    app.playing = false;
                    if (ok && backend.exitingViewer()) { app.leaving = true; app.close(); return; }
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

    // Everything is laid out for a 1080p screen and scaled to the window.
    FocusScope {
        id: scene
        readonly property real unit: Math.max(0.2, Math.min(app.width / 1440, app.height / 1080))
        readonly property real side: width * 0.0375
        width: app.width / unit; height: app.height / unit
        scale: unit; transformOrigin: Item.TopLeft
        focus: true
        Keys.onPressed: event => {
            const menu = sheet.visible || keypad.visible || starting.visible;
            const grid = app.route === "games" ? gameGrid : app.route === "pcs" ? pcGrid : null;
            if (event.key === Qt.Key_F11) app.toggleFullScreen();
            else if (menu) return;
            else if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) app.back();
            else if (event.key === Qt.Key_F1) app.help();
            else if (event.key === Qt.Key_F2) app.openSettings();
            else if (event.key === Qt.Key_F5 && app.route === "pcs") app.scan();
            else if (event.key === Qt.Key_Menu && grid) { if (grid.activeFocus && grid.currentIndex >= 0) grid.optionsRequested(grid.currentIndex); }
            else if ((event.key === Qt.Key_PageUp || event.key === Qt.Key_PageDown) && grid && grid.currentIndex >= 0)
                grid.currentIndex = Math.max(0, Math.min(grid.view.count - 1, grid.currentIndex + (event.key === Qt.Key_PageUp ? -2 : 2) * grid.columns));
            else return;
            event.accepted = true;
        }

        Backdrop {
            objectName: "backdrop"
            anchors.fill: parent
            helped: native.status === Loader.Ready; unit: scene.unit
            art: !app.trail.includes("games") || gameGrid.currentIndex < 0 || gameGrid.currentIndex >= library.count ? "" : library.get(gameGrid.currentIndex).boxart
        }

        FocusScope {
            id: top
            readonly property list<Item> pills: [backButton, helpButton, addButton, controllersButton, settingsButton, pluginButton]
            property Item last: null // where focus was before
            x: scene.side; y: 34; width: parent.width - 2 * x; height: 60
            function enter() {
                const usual = app.route === "pcs" ? addButton : app.route === "games" ? settingsButton : backButton;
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
                textFormat: Text.StyledText
                text: names.length > 1 ? "<font color=\"" + Theme.secondary + "\">" + names.slice(0, -1).join("  ›  ") + "  ›  </font>" + names[names.length - 1] : names[0]
                font.family: Theme.display; font.pixelSize: 39; color: Theme.text; elide: Text.ElideRight
            }
            Row {
                id: bar
                readonly property bool compact: scene.width < 1700
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                spacing: 16
                Pill { id: helpButton; icon: "art/help.svg"; Accessible.name: qsTr("Help"); onClicked: app.help() }
                Pill { id: addButton; visible: app.route === "pcs"; focus: true; icon: "art/add_pc.svg"; text: qsTr("Add PC"); compact: bar.compact; onClicked: if (!app.task) keypad.show() }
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
                Pill { id: pluginButton; icon: "art/plugin.svg"; text: qsTr("Plugins"); compact: bar.compact; onClicked: backend.plugins.showSettings() }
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
                helper: app.helper; rules: store.values(app.pads)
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
            ListView {
                id: settingsList
                objectName: "settingsList"
                readonly property Item ringItem: currentItem
                readonly property string hint: qsTr("Change")
                visible: app.route === "settings"
                anchors.horizontalCenter: parent.horizontalCenter
                y: 24; width: Math.min(1100, parent.width - 2 * scene.side); height: parent.height - 24
                clip: true
                model: options.rows.length
                highlightRangeMode: ListView.ApplyRange
                preferredHighlightBegin: 80; preferredHighlightEnd: Math.max(81, height - 160)
                highlightMoveDuration: Theme.normal
                boundsBehavior: Flickable.StopAtBounds
                Keys.onLeftPressed: options.change(currentIndex, -1)
                Keys.onRightPressed: options.change(currentIndex, 1)
                Keys.onReturnPressed: event => { if (!event.isAutoRepeat) options.change(currentIndex, 0); }
                Keys.onEnterPressed: event => { if (!event.isAutoRepeat) options.change(currentIndex, 0); }
                header: Label {
                    width: settingsList.width; height: 56; leftPadding: 28
                    text: app.endpoint ? qsTr("For %1. Changes apply to the next stream.").arg(pcs.count && app.pcAt(app.endpoint) >= 0 ? pcs.get(app.pcAt(app.endpoint)).label : app.endpoint)
                                       : qsTr("For PCs without settings yet. Changes apply to the next stream.")
                    color: Theme.secondary; font.pixelSize: 21
                }
                delegate: Rectangle {
                    id: setting
                    required property int index
                    readonly property var row: options.rows[index]
                    readonly property bool picked: ListView.isCurrentItem && settingsList.activeFocus
                    width: settingsList.width; height: 72; radius: 19
                    color: picked ? Theme.raised : "transparent"
                    MouseArea { anchors.fill: parent; onClicked: { settingsList.currentIndex = setting.index; settingsList.forceActiveFocus(); } }
                    Label { x: 28; anchors.verticalCenter: parent.verticalCenter; text: setting.row.label; font.pixelSize: 28; opacity: setting.row.off ? 0.5 : 1 }
                    Row {
                        anchors.right: parent.right; anchors.rightMargin: 20; anchors.verticalCenter: parent.verticalCenter
                        spacing: 8
                        component Arrow: Label {
                            property int by
                            width: 48; height: 56; font.pixelSize: 34; color: Theme.accent
                            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                            opacity: setting.row.off ? 0 : setting.picked ? 1 : 0.35
                            MouseArea { anchors.fill: parent; onClicked: { settingsList.currentIndex = setting.index; settingsList.forceActiveFocus(); options.change(setting.index, parent.by); } }
                        }
                        Arrow { text: "‹"; by: -1 }
                        Label { anchors.verticalCenter: parent.verticalCenter; width: 380; horizontalAlignment: Text.AlignHCenter; text: setting.row.value; font.weight: Font.DemiBold; color: setting.row.off ? Theme.tertiary : Theme.text }
                        Arrow { text: "›"; by: 1 }
                    }
                }
            }
        }

        Item {
            id: foot
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 76
            z: hints.menu ? 1 : 0 // the hints stay readable over a menu
            Label {
                x: scene.side; width: hints.x - x - 32; anchors.verticalCenter: parent.verticalCenter
                text: app.note; font.pixelSize: 21; color: Theme.attention
            }
            Row {
                id: hints
                readonly property bool menu: sheet.visible || keypad.visible
                anchors.right: parent.right; anchors.rightMargin: scene.side; anchors.verticalCenter: parent.verticalCenter
                spacing: 32
                opacity: Tsuki.LauncherNavigation.pointer || starting.visible ? 0 : 1
                Behavior on opacity { NumberAnimation { duration: Theme.normal } }
                Hint { action: "confirm"; swapped: options.swapPad; text: app.held?.hint || qsTr("Select") }
                Hint { action: "options"; swapped: options.swapPad; visible: !hints.menu && (app.held === pcGrid.view || app.held === gameGrid.view); text: qsTr("Options") }
                Hint { action: "done"; swapped: options.swapPad; visible: !hints.menu && app.route !== "settings"; text: qsTr("Settings") }
                Hint { action: "back"; swapped: options.swapPad; text: hints.menu ? qsTr("Close") : app.trail.length > 1 ? qsTr("Back") : qsTr("Exit") }
            }
        }

        FocusRing { holder: app.held; on: !Tsuki.LauncherNavigation.pointer }
        Sheet { id: sheet; objectName: "sheet"; onVisibleChanged: if (!visible) Qt.callLater(app.focusPage) }
        Keypad {
            id: keypad
            objectName: "keypad"
            valid: address => backend.validEndpoint(address)
            onVisibleChanged: if (!visible) Qt.callLater(app.focusPage)
            onAccepted: address => { app.addPc(address, address); backend.rememberPc(address, address); pcGrid.currentIndex = app.pcAt(address); app.check(address); }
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
            Backdrop { anchors.fill: parent; helped: native.status === Loader.Ready; unit: scene.unit; art: starting.art }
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
                anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 60
                visible: app.task === "stream"
                text: qsTr("Start+Select+L1+R1 disconnects, or opens the in-stream menu if it is installed.")
                font.pixelSize: 21; color: Theme.tertiary
            }
        }
    }
}
