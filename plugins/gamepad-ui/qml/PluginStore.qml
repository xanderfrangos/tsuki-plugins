import QtQuick

// Tsuki's plugin manager, which does one thing at a time. Changed settings show
// at once and are saved one plugin at a time. Everything else waits its turn.
QtObject {
    id: store
    required property var manager // backend.plugins
    property var waiting: [] // [{id, key, value}], oldest first
    property var saving: []
    property var queue: [] // [{action, args, then}]
    property var asking: null
    signal failed(string why)
    property bool elsewhere: false // in Tsuki's sandbox, only a window of Tsuki can change them
    property bool unread: false // Tsuki couldn't tell which plugins there are

    // On Linux our plugins can take the place of parts that Tsuki has no settings page
    // for. Those settings are in a file of the native half.
    property var helper: null
    property bool linux: Qt.platform.os === "linux"
    property var kept: ({}) // {id: {key: value}}
    onHelperChanged: refresh()
    function refresh() { kept = linux && helper ? helper.load("settings") : ({}); } // a stream can change them too
    readonly property OwnParts parts: OwnParts {}
    readonly property var own: !linux || !helper ? [] : parts.pages.filter(p => ours(p.takes)).map(p => {
        const config = {};
        for (const s of p.settings) config[s.key] = kept[p.id]?.[s.key] ?? s.default;
        return Object.assign({config: config, overridden: Object.keys(kept[p.id] || {}), revision: "", invalid: false}, p);
    })
    function page(id) { return own.find(page => page.id === id) || manager.settingsPages.find(page => page.id === id) || null; }
    function ours(id) { return (manager.providers || []).some(p => p.id === id && parseInt(p.version) >= 100); } // the version number of ours when they take the place of a part
    function keep(id, key, to) {
        refresh();
        const all = JSON.parse(JSON.stringify(kept)), one = all[id] || {};
        if (to === page(id).settings.find(s => s.key === key)?.default) delete one[key]; else one[key] = to;
        all[id] = one;
        if (helper.save("settings", all)) kept = all; else failed(qsTr("Could not save this."));
    }
    // Installed and turned on. One that is off isn't part of a stream.
    function runs(id) { const p = page(id); return !!p && p.config.enabled !== false && value(id, "enabled") !== false; }
    function replaced(id) { return (manager.providers || []).some(p => p.id === id && p.packaged); } // one of Tsuki's built-in parts
    function value(id, key) {
        for (const list of [waiting, saving]) for (let i = list.length - 1; i >= 0; --i) if (list[i].id === id && list[i].key === key) return list[i].value;
        return page(id)?.config[key];
    }
    function values(id) { const p = page(id), all = {}; if (p) for (const s of p.settings) all[s.key] = value(id, s.key); return all; }
    function set(id, key, to) {
        if (elsewhere || !page(id) || value(id, key) === to) return;
        if (own.some(page => page.id === id)) return keep(id, key, to);
        waiting = waiting.filter(one => one.id !== id || one.key !== key).concat([{id: id, key: key, value: to}]);
        next();
    }
    function load() { if (!manager.loaded && !asking && !queue.length) ask("state", []); }
    function reload() { refresh(); if (manager.loaded && !elsewhere) ask("state", []); } // the in-stream menu saves settings too
    // then(ok, message) is called when it is done
    function ask(action, args, then) { queue = queue.concat([{action: action, args: args, then: then}]); next(); }
    function next() {
        if (manager.busy || saving.length || asking) return;
        if (!waiting.length || !manager.loaded) {
            if (!queue.length) return;
            asking = queue[0]; queue = queue.slice(1);
            manager.run(asking.action, asking.args);
            if (!manager.busy) settle(); // turned down right away
            return;
        }
        const id = waiting[0].id, p = page(id), overrides = {};
        saving = waiting.filter(one => one.id === id);
        waiting = waiting.filter(one => one.id !== id);
        if (!p) { saving = []; return next(); }
        for (const key of p.overridden) overrides[key] = p.config[key];
        for (const one of saving) {
            if (one.value === p.settings.find(s => s.key === one.key)?.default) delete overrides[one.key];
            else overrides[one.key] = one.value;
        }
        manager.run("save-settings", [id, p.revision, JSON.stringify(overrides)]);
    }
    readonly property var unsure: ["timeout", "invalid_response", "backend_unavailable", "reload_required", "review_required", "stale_settings", "stale"]
    function settle() {
        if (manager.busy || (!asking && !saving.length)) return;
        const what = asking, ok = manager.ok && (!what || manager.action === what.action), why = ok ? "" : manager.message || qsTr("Tsuki could not do this. Please try again.");
        asking = null; saving = [];
        if (what?.action === "state") unread = !ok && !manager.loaded;
        // What is saved can differ from what is shown now, so look again
        if (!ok && (!what || what.action !== "state" && unsure.includes(manager.code))) queue = [{action: "state", args: []}].concat(queue);
        if (what?.then) what.then(ok, why); else if (!ok) failed(why);
        Qt.callLater(next);
    }
    readonly property string doing: {
        if (!manager.busy || manager.action === "save-settings") return "";
        const stage = ({downloading: qsTr("Downloading..."), verifying: qsTr("Checking..."), installing: qsTr("Installing..."), synchronizing: qsTr("Getting the list..."), saving: qsTr("Saving...")})[manager.phase] || qsTr("Working...");
        return manager.percent >= 0 ? stage + " " + manager.percent + "%" : stage;
    }
    readonly property Connections watch: Connections { target: store.manager; function onChanged() { store.settle(); Qt.callLater(store.next); } }
}
