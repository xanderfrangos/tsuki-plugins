import QtQuick

// Stands in for Tsuki's plugin manager. The pages are the real ones, from the
// files our plugins come with.
QtObject {
    id: manager
    property var files: ["controllers/controller-source.xanderfrangos.pads", "controllers/video-draw.xanderfrangos.moonlight-menu", "scaler/video-draw.xanderfrangos.scaler",
        "timestamp-pacing/video-pacing.xanderfrangos.timestamp", "audio-buffer/audio-output.xanderfrangos.buffer", "graphs/video-draw.xanderfrangos.graphs", "graphs/session-hooks.xanderfrangos.graphs"]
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
    property var saves: []
    signal changed
    signal asked(string what)
    function showSettings() { ++opened; }
    function cancel() {}
    function read(file) {
        const r = new XMLHttpRequest();
        r.open("GET", Qt.resolvedUrl("../../" + file + ".json"), false);
        r.send();
        return JSON.parse(r.responseText);
    }
    function pages() {
        return files.map(file => {
            const from = read(file), config = {};
            for (const s of from.settings) { config[s.key] = s.default; s.help = s.help || ""; s.choices = s.choices || []; }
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
        if (refuse && action !== "state") { refuse = false; ok = false; code = "stale"; message = "Something else changed this plugin."; }
        else if (action === "state" && !loaded) { settingsPages = pages(); providers = settingsPages.map(p => ({id: p.id, name: p.name, contract: p.contract, version: "0.2.0"})); loaded = true; }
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
        busy = false;
        changed();
    }
}
