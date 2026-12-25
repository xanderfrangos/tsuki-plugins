import QtQuick

// The settings of Tsuki's plugins, as its own plugin page has them. Changes show
// at once and are saved one page at a time.
QtObject {
    id: store
    required property var manager // backend.plugins
    property var waiting: [] // [{id, key, value}], oldest first
    property var saving: []
    property string error: ""
    signal failed(string why)

    function page(id) { return manager.settingsPages.find(page => page.id === id) || null; }
    // Installed and turned on. One that is off isn't part of a stream.
    function runs(id) { const p = page(id); return !!p && p.config.enabled !== false && value(id, "enabled") !== false; }
    function value(id, key) {
        for (const list of [waiting, saving]) for (let i = list.length - 1; i >= 0; --i) if (list[i].id === id && list[i].key === key) return list[i].value;
        return page(id)?.config[key];
    }
    function values(id) { const p = page(id), all = {}; if (p) for (const s of p.settings) all[s.key] = value(id, s.key); return all; }
    function set(id, key, to) {
        if (!page(id) || value(id, key) === to) return;
        waiting = waiting.filter(one => one.id !== id || one.key !== key).concat([{id: id, key: key, value: to}]);
        next();
    }
    function load() { if (!manager.loaded && !manager.busy) manager.run("state", []); }
    function next() {
        if (manager.busy || !waiting.length || !manager.loaded) return;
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
    readonly property Connections watch: Connections {
        target: store.manager
        function onChanged() {
            if (store.manager.busy) return;
            if (store.saving.length && store.manager.action === "save-settings") {
                store.saving = [];
                if (!store.manager.ok) { // someone else saved first, or Tsuki refused it
                    store.failed(store.manager.message);
                    Qt.callLater(() => store.manager.run("state", []));
                    return;
                }
            }
            Qt.callLater(store.next);
        }
    }
}
