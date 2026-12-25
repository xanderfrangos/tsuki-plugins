import QtQuick

// Stands in for Tsuki's launcher program. It keeps a list of what was asked.
Item {
    id: mocks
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
        property var calibration: null
        property var plugins: QtObject {
            property var settingsPages: []
            property var installed: []
            property var available: []
            property var repositories: []
            property var providers: []
            property var choices: []
            property bool busy: false
            property bool loaded: false
            property bool ok: true
            property string action: ""
            property string target: ""
            property string message: ""
            property string code: ""
            property string phase: ""
            property int percent: -1
            property var preview: ({})
            property int opened: 0
            signal changed
            function showSettings() { ++opened; }
            function run() {}
            function cancel() {}
        }
        property var activePluginIds: []
        property var activePluginNames: []
        property var activePluginRevisions: ({})
        signal snapshot(string name, var games, string selected)
        signal streamConnected
        signal launchWarning(string code)
        signal stageChanged(string stage)
        signal availability(string ep, string state, string identity)
        signal pairingPin(string pin)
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
        function videoProfile(ep) { return profiles[ep] || ({}); }
        function saveVideo(ep, values) { profiles[ep] = values; log("save " + ep); }
        function vrr(ep) { return vrrSaved[ep] || "0,1000,9950,120,500,1"; }
        function saveVrr(ep, value) { vrrSaved[ep] = value; }
        function preference(ep, name) { return flags[name] === true; }
        function savePreference(ep, name, value) {}
        function diagnosticsDir() { return "C:/diagnostics"; }
        function autoDiscovery() { return false; }
        function exitingViewer() { return exiting; }
        function viewerConnected() { return true; }
        function disconnectLocal() { log("disconnect"); }
        function cancelPair() { log("cancel pair"); }
        function reducedMotion() { return false; }
    }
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
        function download() {}
    }
}
