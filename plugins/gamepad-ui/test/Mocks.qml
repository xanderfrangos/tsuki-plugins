import QtQuick

// Stands in for Tsuki's launcher program. It keeps a list of what was asked.
Item {
    id: mocks
    property var request: ({}) // from the command line
    readonly property alias backend: client
    readonly property alias discovery: finder
    readonly property alias artwork: covers
    readonly property alias prefs: preferences
    QtObject {
        id: client
        property var calls: []
        property var lastArgs: []
        property var profiles: ({})
        property var vrrSaved: ({})
        property var flags: ({})
        property var pcs: ({"192.0.2.10": "Studio PC", "192.0.2.11": "Living Room", "192.0.2.12": "Office", "192.0.2.13": "Bedroom"})
        property var infos: ({"192.0.2.12": {mac: "02:00:00:00:00:01"}})
        property var hidden: []
        property string direct: ""
        property bool idle: true
        property bool exiting: false
        readonly property var calibration: QtObject {
            property bool busy: false
            property bool stopping: false
            property bool canProbe: endpoint !== ""
            property bool bandwidthReady: false
            property bool resultsReady: false
            property var budget: ({})
            property var cells: []
            property string message: ""
            property string endpoint: ""
            signal profileApplied(string endpoint)
            function configure(ep, id, fps, quality) { endpoint = ep; bandwidthReady = resultsReady = false; budget = {}; cells = []; client.log("calibrate " + [ep, id, fps, quality].join(" ")); }
            function testBandwidth() { busy = true; client.log("test bandwidth"); return true; }
            function testDecoder() { busy = true; client.log("test decoder"); return true; }
            function apply(i) { client.log("apply " + i); profileApplied(endpoint); return true; }
            function stop() { client.log("stop"); busy = false; }
            function back() { resultsReady = false; }
            function closeWizard() { client.log("calibration closed"); endpoint = ""; }
        }
        property var plugins: MockPlugins { onAsked: what => client.log(what) }
        property var activePluginIds: []
        property var activePluginNames: []
        property var activePluginRevisions: ({})
        signal snapshot(string name, var games, string selected)
        signal streamConnected
        signal launchWarning(string code)
        signal stageChanged(string stage)
        signal availability(string ep, string state, string identity)
        signal pairingPin(string pin)
        signal pairingQr(string modules, int side)
        signal done(bool ok)
        signal message(string text)
        signal exported(bool ok, string result)
        function log(what) { calls = calls.concat([what]); }
        function run(command, ep, args) { log(command + " " + ep); lastArgs = args; return true; }
        function checkAddress(ep) { log("check " + ep); return true; }
        function savedPcs() { return pcs; }
        function savedHost() { return "192.0.2.10"; }
        function rememberedLibrary() { return ""; }
        function rememberPc(ep, label) { log("remember " + ep); }
        function forgetPc(ep) { log("forget " + ep); }
        function validEndpoint(ep) { return /^\d{1,3}(\.\d{1,3}){3}(:\d{1,5})?$/.test(ep); }
        function lastInfo(ep) { return infos[ep] || ({}); }
        function wakePc(ep) { log("wake " + ep); return true; }
        function libraryIdentity() { return "abcd"; }
        function idleLibrary() { return idle; }
        function directApp() { return direct; }
        function setDirect(id) { direct = id; }
        function hiddenApps() { return hidden; }
        function setHidden(id, hide) { hidden = hide ? hidden.concat([id]) : hidden.filter(other => other !== id); }
        function recentIds() { return []; }
        function selectApp(id) {}
        // Tsuki's sandbox, once a test sets actions to asker. answer() is the user's.
        property var actions: null
        property bool sandboxed: false // or only the actions, as in Tsuki without it
        readonly property var asker: QtObject {
            readonly property int version: 1
            property bool busy: false
            property var asked: null
            property var games: ({}) // Tsuki's settings for them
            signal finished(string action, bool ok, var value)
            signal controllersChanged
            function ask(action, what) { if (busy) return false; busy = true; asked = Object.assign({action: action}, what); client.log(action); return true; }
            function reply(ok, value) { const a = asked; busy = false; asked = null; finished(a.action, ok, value || {}); }
            function answer(ok) {
                const a = asked;
                if (a.action === "saveStream" && ok) games[a.app] = a.patch;
                if (a.action === "clearGame" && ok) delete games[a.app];
                reply(ok, {ep: a.ep, app: a.app, overrides: games[a.app] || {}});
            }
            function loadStream(ep, app) { return ask("loadStream", {ep: ep, app: app}); }
            function saveStream(ep, app, patch) { return ask("saveStream", {ep: ep, app: app, patch: patch}); }
            function clearGame(ep, app) { return ask("clearGame", {ep: ep, app: app}); }
            function requestControllers() { return ask("controllers"); }
            function saveControllers(rows) { return ask("saveControllers", {rows: rows}); }
        }
        signal streamProfileChanged(string ep, bool saved)
        signal libraryViewChanged
        function videoProfile(ep) { return profiles[ep] || profiles[""] || ({}); }
        function saveVideo(ep, values) {
            if (!sandboxed) { profiles[ep] = values; log("save " + ep); return; }
            const p = videoProfile(ep); // the sandbox gets only what changed
            profiles[ep] = Object.assign({}, p, values, {input: Object.assign({}, p.input, values.input)});
            log("save " + (ep || "all") + " " + JSON.stringify(values));
        }
        function vrr(ep) { return vrrSaved[ep] || vrrSaved[""] || "0,8ms,9950,120,500,1"; }
        function saveVrr(ep, value) { vrrSaved[ep] = value; }
        function preference(ep, name) { return (flags[ep + name] ?? flags[name]) === true; }
        function savePreference(ep, name, value) { flags[ep + name] = value; log("flag " + ep + " " + name + " " + value); }
        function setReducedMotion(on) { log("motion " + on); }
        function setAutoDiscovery(on) { log("discovery " + on); }
        function exportLatest() { log("export"); return true; }
        function diagnosticsFolder() { return ""; }
        function diagnosticsDir() { return "C:/diagnostics"; }
        function autoDiscovery() { return false; }
        function exitingViewer() { return exiting; }
        function viewerConnected() { return true; }
        function disconnectLocal() { log("disconnect"); }
        function cancelPair() { log("cancel pair"); }
        function reducedMotion() { return false; }
        function launchOptions() { return ({}); }
        function setLaunchPreference(on) { return true; }
    }
    // Stands in for the native helper, with two controllers
    component Hands: QtObject {
        property bool active: false
        property bool released: false
        property bool readsControllers: true
        property var controllers: [
            {id: "a", name: "DualSense Wireless Controller", family: "playstation", details: "Bluetooth · VID 054C · PID 0CE6", enabled: true, player: 1, canMoveUp: false, canMoveDown: true, canIdentify: true, battery: 1},
            {id: "b", name: "Xbox Wireless Controller", family: "xbox", details: "USB · VID 045E · PID 0B12", enabled: true, player: 2, canMoveUp: true, canMoveDown: false, canIdentify: false, battery: 4}]
        property var files: ({})
        property var told: null
        property var wants: ({})
        signal pressed(string family, string button, bool repeat)
        signal used(string id)
        function press(family, button, again) { pressed(family, button, again === true); }
        function send(window, key, repeat) { client.log("key " + key + (repeat ? " again" : "")); mocks.keys(key); }
        function identify(id) { client.log("identify " + id); }
        function number() { let n = 0; controllers = controllers.map((pad, i) => Object.assign({}, pad, {player: pad.enabled ? ++n : 0, canMoveUp: i > 0, canMoveDown: i + 1 < controllers.length})); }
        function setEnabled(id, on) { controllers = controllers.map(pad => pad.id === id ? Object.assign({}, pad, {enabled: on}) : pad); number(); }
        function move(id, by) { const list = controllers.slice(), at = list.findIndex(pad => pad.id === id); list.splice(at + by, 0, list.splice(at, 1)[0]); controllers = list; number(); }
        function load(name) { return files[name] || ({}); }
        property bool refuse: false // to save
        function save(name, what) { if (refuse) return false; files[name] = JSON.parse(JSON.stringify(what)); return true; }
        function announce(stream) { told = stream; }
        function answer() { const w = wants; wants = {}; return w; }
    }
    property var keys: key => {}
    readonly property alias hands: held
    Hands { id: held }
    QtObject { id: finder; signal candidate(string endpoint, string name); signal finished; function scan() {} function stop() {} }
    QtObject {
        id: covers
        property var queued: []
        signal ready(string id, string url)
        function reset(ep, id) {}
        function setRevisions(games) {}
        function cached(id) { return ""; }
        function queue(id) { queued.push(id); }
    }
    QtObject {
        id: preferences
        property string uiProviderId: ""
        property var refreshRates: [240]
        property bool testMode: false
        property bool sandboxCorePlugins: false
        readonly property bool activeCoreSandbox: false
        property string language: "en"
        property var languages: []
        property string displayMode: "windowed"
        property bool controllerFullscreen: false
    }
    readonly property QtObject updates: QtObject {
        property string stateName: "Idle"
        property string version: "0"
        property string pendingVersion: ""
        property bool notifyPrereleases: false
        property string channel: "stable"
        function check() {}
        function dismiss() { stateName = "Dismissed"; }
        function openDownload() { client.log("download"); return true; }
        function openCommunity() { client.log("community"); return true; }
        function openSetupGuide() { client.log("setup guide"); return true; }
    }
}
