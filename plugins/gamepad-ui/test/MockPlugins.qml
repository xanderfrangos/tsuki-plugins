import QtQuick

// Stands in for Tsuki's plugin manager. The pages are the real ones, from the
// files our plugins come with.
QtObject {
    id: manager
    property var files: ["controllers/controller-source.xanderfrangos.pads", "controllers/video-draw.xanderfrangos.moonlight-menu", "scaler/video-draw.xanderfrangos.scaler",
        "timestamp-pacing/video-pacing.xanderfrangos.timestamp", "audio-buffer/audio-output.xanderfrangos.buffer", "graphs/video-draw.xanderfrangos.graphs"]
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
    property bool refuse: false // the next change
    property string refused: "" // or the next change to this plugin
    property bool broken: false // can't be read
    property var saves: []
    signal changed
    signal asked(string what)
    property string shown: ""
    function showSettings(id) { ++opened; shown = id || ""; }
    property var switched: [] // true for Tsuki's plugin page, false for its updates
    property var openBuiltIn: plugins => { switched = switched.concat([plugins]); } // older versions of Tsuki don't have it
    function cancel() {}
    function read(file) {
        const r = new XMLHttpRequest();
        r.open("GET", (file.startsWith("file:") ? "" : "@PLUGINS_URL@/") + file + ".json", false);
        r.send();
        return JSON.parse(r.responseText);
    }
    function plugin(id, name, more) {
        return Object.assign({id: id, name: name, description: "What " + name + " does.", details: "", publisher: "Someone", version: "1.0", latestVersion: "1.1", contract: "post-process/luma-lut/1", repo: "https://example.org/c", repoName: "Collection",
            sha256: "a".repeat(64), platforms: [], dependencies: [], conflicts: [], min_version: "", enabled: false, compatible: true, installable: true, updateAvailable: false, updateCompatible: true, updateReason: "", reason: "", packageStatus: "verified"}, more);
    }
    function fill() {
        installed = [plugin("some.lift", "Shadow Lift", {enabled: true, updateAvailable: true, conflictingPreference: "grayscale"}),
            plugin("some.tint", "Evening Tint", {updateAvailable: true, review: {contract: "sandbox/video-filter/1", pin: "d".repeat(64)}})];
        available = [plugin("some.paper", "Evening Paper"), plugin("some.old", "Old Thing", {installable: false, compatible: false, reason: "Needs a newer Tsuki."})];
        repositories = [{address: "moonlight:collection", name: "Moonlight Collection", description: "", fingerprint: "b".repeat(64), official: true, pluginCount: 3}];
        providers = settingsPages.map(p => ({id: p.id, name: p.name, contract: p.contract, version: "0.2.0", packaged: true})).concat([{id: "core.video-decoder", name: "Video decoder", contract: "video-decode/1", version: "7", packaged: false}]);
        choices = [{claim: "controllers", title: "Controller input", needed: true, active: [], options: [{id: "core.controller-source.xanderfrangos.pads", runs: ["core.controller-source.xanderfrangos.pads"]}, {id: "core.video-decoder", runs: ["core.video-decoder"]}]}];
    }
    function pages() {
        return files.map(file => {
            const from = read(file), config = {};
            for (const s of from.settings) { config[s.key] = s.default; s.help = s.help || ""; s.choices = s.choices || []; }
            // On Linux the launcher asks for frame pacing with it, which test_pacing_is_asked_for looks at. Off, all options are the same as Tsuki's
            if (Qt.platform.os === "linux" && "pacing" in config) config.pacing = false;
            return {id: from.id, name: from.name, contract: from.contract, settings: from.settings, config: config, overridden: [], revision: "0".repeat(64), invalid: false};
        });
    }
    function run(action_, args) {
        if (busy) return;
        action = action_; busy = true; ok = true; message = ""; code = "ok";
        asked("plugins " + [action_].concat(args || []).join(" "));
        Qt.callLater(finish, args || []);
    }
    function finish(args) {
        if (refuse && action !== "state" || refused && args[0] === refused) { refuse = false; refused = ""; ok = false; code = "stale"; message = "Something else changed this plugin."; }
        else if (action === "state" && broken) { ok = false; code = "unavailable"; message = "Plugin settings are unavailable."; }
        else if (action === "state" && !loaded) { settingsPages = pages(); fill(); loaded = true; }
        else if (action === "save-settings") {
            const given = JSON.parse(args[2]);
            saves = saves.concat([[args[0], given]]);
            settingsPages = settingsPages.map(p => {
                if (p.id !== args[0]) return p;
                const config = {};
                for (const s of p.settings) config[s.key] = s.key in given ? given[s.key] : s.default;
                return Object.assign({}, p, {config: config, overridden: Object.keys(given), revision: String(saves.length).padStart(64, "0")});
            });
        }
        else if (action === "enable" || action === "disable") installed = installed.map(p => p.id === args[0] ? Object.assign({}, p, {enabled: action === "enable"}) : p);
        else if (action === "uninstall") installed = installed.filter(p => p.id !== args[0]);
        else if (action === "install") { installed = installed.concat(available.filter(p => p.id === args[1])); available = available.filter(p => p.id !== args[1]); }
        else if (action === "choose") choices = choices.map(c => Object.assign({}, c, {needed: false, active: [args[1]]}));
        else if (action === "preview") preview = {address: args[0], name: "Kit", description: "Things", fingerprint: "c".repeat(64), official: false, pluginCount: 2};
        else if (action === "trust") repositories = repositories.concat([preview]);
        else if (action === "remove-repo") repositories = repositories.filter(r => r.address !== args[0]);
        busy = false;
        changed();
    }
}
