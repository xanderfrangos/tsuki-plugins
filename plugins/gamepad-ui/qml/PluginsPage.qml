import QtQuick
import Streaming.Ui 1.0 as Ui

// Tsuki's plugins: installing, turning on and off, updating, removing, and where
// they come from. It asks for the same confirmations as Tsuki's plugin page.
FocusScope {
    id: page
    required property var store
    required property var sheet
    required property var textPad
    property var now: ({}) // the global stream settings, for plugins that don't go with one
    readonly property var manager: store.manager
    readonly property var tabs: [["installed", qsTr("Installed")], ["available", qsTr("Available")], ["core", qsTr("Core")], ["repositories", qsTr("Repositories")]]
    property int tab: 0
    property string said: "" // how the last thing went
    readonly property alias view: list
    readonly property var row: list.currentIndex >= 0 ? rows[list.currentIndex] || null : null
    signal leftTop
    signal settingsWanted(string id)

    function open() { tab = 0; said = ""; list.currentIndex = 0; store.ask("state", [], (ok, why) => { if (!ok) said = why; }); }
    function turn(to) { if (to < 0 || to >= tabs.length || to === tab) return; tab = to; said = ""; list.currentIndex = 0; list.positionViewAtBeginning(); }
    function run(action, args, done) { said = ""; store.ask(action, args, (ok, why) => said = ok ? done || "" : why); }
    function nameOf(id) { return store.nameOf(id); }

    // Why a plugin can't be used, or nothing
    function trouble(p) {
        if (now.grayscale && p.conflictingPreference === "grayscale") return qsTr("Doesn't work together with Grayscale in Settings.");
        if (now.swapPad && p.conflictingPreference === "faceSwap") return qsTr("Doesn't work together with Swap A/B and X/Y in Settings.");
        return p.reason || "";
    }
    function facts(p) { return [p.publisher, p.version ? qsTr("Version %1").arg(p.version) : "", p.repoName].filter(part => part).join(" · "); }
    function technical(p, back) {
        const none = list => (list || []).join(", ") || qsTr("None");
        sheet.show({title: p.name, text: [p.id, p.contract, qsTr("Needs Tsuki %1").arg(p.min_version || qsTr("(any version)")), qsTr("Platforms: %1").arg((p.platforms || []).join(", ") || qsTr("All")),
            qsTr("Depends on: %1").arg(none(p.dependencies)), qsTr("Conflicts with: %1").arg(none(p.conflicts)), qsTr("From: %1").arg(p.repo), "SHA-256: " + p.sha256].join("\n"), rows: [{label: qsTr("Back"), run: back}], cancelled: back});
    }
    function showInstalled(p) {
        const why = trouble(p), can = p.compatible !== false && p.packageStatus !== "damaged" && !(why && p.conflictingPreference), rows = [];
        if (p.enabled || can) rows.push({label: p.enabled ? qsTr("Turn off") : qsTr("Turn on"), run: () => toggle(p)});
        if (store.page(p.id)) rows.push({label: qsTr("Settings"), run: () => settingsWanted(p.id)});
        if (p.updateAvailable && p.updateCompatible !== false) rows.push({label: qsTr("Update to %1").arg(p.latestVersion), run: () => update(p)});
        rows.push({label: qsTr("Technical details"), run: () => technical(p, () => showInstalled(p))});
        rows.push({label: qsTr("Uninstall..."), run: () => sheet.show({title: qsTr("Uninstall %1?").arg(p.name), text: qsTr("Its saved settings are removed too. You can install it again from its collection."), row: 1,
            rows: [{label: qsTr("Uninstall"), run: () => run("uninstall", [p.id], qsTr("%1 was uninstalled.").arg(p.name))}, {label: qsTr("Cancel")}]})});
        sheet.show({title: p.name, text: [p.details || p.description, facts(p), why, p.updateAvailable && p.updateCompatible === false ? p.updateReason : ""].filter(part => part).join("\n\n"), rows: rows});
    }
    // If the new version may do something else, Tsuki only installs it once the user has seen that
    function update(p) {
        const go = args => run("update", args, qsTr("%1 is up to date.").arg(p.name));
        if (!p.review) return go([p.id]);
        sheet.show({title: qsTr("Update %1?").arg(p.name), row: 1, rows: [{label: qsTr("Update"), run: () => go([p.id, p.review.pin])}, {label: qsTr("Cancel")}],
            text: [qsTr("Version %1 may do something else than the one you have.").arg(p.latestVersion), Ui.PluginPermissions.access(p.review.contract), qsTr("Until now: %1").arg(Ui.PluginPermissions.access(p.contract))].join("\n\n")});
    }
    function toggle(p) { run(p.enabled ? "disable" : "enable", [p.id], p.enabled ? qsTr("Off from the next stream on.") : qsTr("On from the next stream on.")); }
    function showAvailable(p) {
        const rows = p.installable ? [{label: qsTr("Install"), run: () => run("install", Ui.PluginPermissions.installArgs(p), qsTr("Installed %1. Turn it on under Installed.").arg(p.name))}] : [];
        rows.push({label: qsTr("Technical details"), run: () => technical(p, () => showAvailable(p))}, {label: qsTr("Close")});
        sheet.show({title: p.name, text: [p.details || p.description, p.review ? Ui.PluginPermissions.access(p.review.contract) : "", facts(p), trouble(p) || (p.installable ? "" : qsTr("This plugin can't be installed on this PC."))].filter(part => part).join("\n\n"), rows: rows});
    }
    function showProvider(p) {
        if (store.page(p.id)) return settingsWanted(p.id);
        sheet.show({title: p.name, text: [p.id, p.contract, p.version ? qsTr("Version %1").arg(p.version) : "", qsTr("It has no settings.")].filter(part => part).join("\n"), rows: [{label: qsTr("Close")}]});
    }
    function showChoice(c, tell) { // tell(what to say), or it says it here
        const pick = id => { said = ""; store.ask("choose", [c.claim, id], (ok, why) => { const text = ok ? qsTr("Used from the next stream on.") : why; if (tell) tell(text); else said = text; }); };
        const text = !c.needed ? qsTr("Only one of these plugins can do this.") : c.active.length ? qsTr("Only one of these plugins can do this. %1 does until you choose.").arg(c.active.map(nameOf).join(", ")) : qsTr("Only one of these plugins can do this. None does until you choose.");
        sheet.show({title: c.title, text: text, row: Math.max(0, c.options.findIndex(o => !c.needed && c.active[0] === o.id)), rows: c.options.map(o => ({
            label: nameOf(o.id) + (o.runs.length > 1 ? qsTr(" (with %1)").arg(o.runs.filter(id => id !== o.id).map(nameOf).join(", ")) : ""), on: !c.needed && c.active[0] === o.id,
            run: () => pick(o.id)}))});
    }
    function showRepository(r) {
        const rows = [{label: qsTr("Refresh"), run: () => run("refresh", [r.address], qsTr("%1 is up to date.").arg(r.name))}];
        if (!r.official) rows.push({label: qsTr("Remove..."), run: () => sheet.show({title: qsTr("Remove %1?").arg(r.name), text: qsTr("Its plugins no longer show under Available. Uninstall the ones you have from it first."), row: 1,
            rows: [{label: qsTr("Remove"), run: () => run("remove-repo", [r.address], qsTr("%1 was removed.").arg(r.name))}, {label: qsTr("Cancel")}]})});
        rows.push({label: qsTr("Close")});
        sheet.show({title: r.name, text: [r.description, r.address, qsTr("Signing fingerprint: %1").arg(r.fingerprint)].filter(part => part).join("\n\n"), rows: rows});
    }
    function addRepository(address) {
        textPad.ask({title: qsTr("Add a repository"), hint: "https://example.org/collection", start: address || "https://", done: qsTr("Continue"),
            valid: text => /^https:\/\/[^\s/?#@]+(?:\/[^\s?#]*)?$/i.test(text), then: text => {
                said = "";
                store.ask("preview", [text], (ok, why) => {
                    const p = ok ? Object.assign({}, manager.preview) : null;
                    if (!p?.address || !p.fingerprint || p.official) { said = why || qsTr("Could not tell whose repository this is."); return; }
                    sheet.show({title: qsTr("Trust %1?").arg(p.name), row: 1,
                        text: [p.address, p.description, qsTr("Plugins: %1").arg(p.pluginCount), qsTr("Signing fingerprint: %1").arg(p.fingerprint), qsTr("Only add this if you know the address and trust its owner. Plugins run as programs on this PC. Nothing is installed yet.")].filter(part => part).join("\n\n"),
                        rows: [{label: qsTr("Trust and add"), run: () => run("trust", [p.address, p.fingerprint], qsTr("Added %1. Its plugins are under Available.").arg(p.name))}, {label: qsTr("Cancel")}]});
                });
            }});
    }

    // {title, text, state, on (with a switch), attention, open()}
    readonly property var rows: {
        const which = tabs[tab][0], all = [], issue = c => ({title: c.title, text: c.needed ? qsTr("Choose which plugin does this") : nameOf(c.active[0] || ""), state: c.needed ? qsTr("Needs a choice") : qsTr("Change"), attention: c.needed, open: () => showChoice(c)});
        if (!manager.loaded) return [];
        if (which === "installed") {
            for (const c of manager.choices) if (c.needed) all.push(issue(c));
            for (const p of manager.installed) all.push({title: p.name, text: trouble(p) || p.description, attention: !!trouble(p) && p.enabled, on: p.enabled, state: p.updateAvailable ? qsTr("Update available") : "", change: () => { if (p.enabled || (p.compatible !== false && !trouble(p))) toggle(p); }, open: () => showInstalled(p)});
            for (const p of manager.providers) if (p.packaged && store.page(p.id)) {
                if (p.id === store.frames && store.page(store.scaler)) continue; // it goes with the scaler
                if (p.id === store.scaler || p.id === store.frames) {
                    const now = store.scaling;
                    all.push({title: p.name, text: now.trouble || [p.version ? qsTr("Version %1").arg(p.version) : "", qsTr("In Tsuki's plugin folder")].filter(part => part).join(" · "), attention: !!now.trouble,
                        on: now.on, mixed: now.mixed, state: "", change: to => store.scale(to ?? !now.on), open: () => settingsWanted(p.id)});
                    continue;
                }
                const has = store.page(p.id).settings.find(s => (s.key === "enabled" || p.id === "core.vrr.xanderfrangos.timestamp" && s.key === "pacing") && s.kind === "boolean")?.key;
                all.push({title: p.name, text: [p.version ? qsTr("Version %1").arg(p.version) : "", qsTr("In Tsuki's plugin folder")].filter(part => part).join(" · "), on: has ? store.value(p.id, has) : undefined, state: has ? "" : qsTr("Settings"),
                    change: has ? () => store.set(p.id, has, !store.value(p.id, has)) : undefined, open: () => settingsWanted(p.id)});
            }
        } else if (which === "available") {
            for (const p of manager.available) all.push({title: p.name, text: trouble(p) || p.description, state: p.installable ? qsTr("Install") : qsTr("Not for this PC"), open: () => showAvailable(p)});
        } else if (which === "core") {
            for (const c of manager.choices) all.push(issue(c));
            for (const p of manager.providers) all.push({title: p.name, text: [p.contract, p.version ? qsTr("Version %1").arg(p.version) : ""].filter(part => part).join(" · "), state: store.page(p.id) ? qsTr("Settings") : "", open: () => showProvider(p)});
        } else {
            all.push({title: qsTr("Add a repository"), text: qsTr("Plugins from someone else's collection, by its address"), state: "", add: true, open: () => addRepository("")});
            for (const r of manager.repositories) all.push({title: r.name, text: r.description || r.address, state: r.official ? qsTr("Built in") : qsTr("Plugins: %1").arg(r.pluginCount), open: () => showRepository(r)});
        }
        return all;
    }
    onRowsChanged: if (list.currentIndex >= rows.length || list.currentIndex < 0) list.currentIndex = Math.max(0, rows.length - 1)

    Row {
        id: bar
        x: 24; y: 24; spacing: 12
        Repeater {
            model: page.tabs
            Rectangle {
                id: one
                required property int index
                required property var modelData
                readonly property bool here: page.tab === index
                width: words.implicitWidth + 48; height: 52; radius: 26
                color: here ? Theme.raised : "transparent"
                border.width: here ? 2 : 0; border.color: Theme.accent
                Label { id: words; anchors.centerIn: parent; text: one.modelData[1]; font.weight: one.here ? Font.DemiBold : Font.Normal; color: one.here ? Theme.text : Theme.secondary }
                MouseArea { anchors.fill: parent; onClicked: { page.turn(one.index); list.forceActiveFocus(); } }
            }
        }
    }
    Label {
        anchors.centerIn: parent
        visible: !page.rows.length
        text: page.manager.busy || !page.manager.loaded && !page.said ? qsTr("Reading plugins...") : page.tab === 1 ? qsTr("You have every plugin from your repositories") : page.tab === 0 ? qsTr("No plugins installed") : ""
        font.family: Theme.display; font.pixelSize: 34; color: Theme.secondary
    }
    ListView {
        id: list
        objectName: "pluginList"
        readonly property Item ringItem: currentItem?.card ?? null
        readonly property string hint: page.rows.length ? qsTr("Select") : ""
        focus: true
        anchors { left: parent.left; right: parent.right; top: bar.bottom; topMargin: 16; bottom: foot.top }
        clip: true
        model: page.rows.length
        keyNavigationEnabled: false
        highlightRangeMode: ListView.ApplyRange
        preferredHighlightBegin: 110; preferredHighlightEnd: Math.max(111, height - 110)
        highlightMoveDuration: Theme.normal
        boundsBehavior: Flickable.StopAtBounds
        Keys.onPressed: event => {
            const once = !event.isAutoRepeat, row = page.row;
            switch (event.key) {
            case Qt.Key_Up: if (currentIndex > 0) --currentIndex; else if (once) page.leftTop(); break;
            case Qt.Key_Down: if (currentIndex + 1 < count) ++currentIndex; break;
            case Qt.Key_Left: if (row?.change && (row.on || row.mixed) && once) row.change(false); break;
            case Qt.Key_Right: if (row?.change && !row.on && once) row.change(true); break;
            case Qt.Key_PageUp: page.turn(page.tab - 1); break;
            case Qt.Key_PageDown: page.turn(page.tab + 1); break;
            case Qt.Key_Return: case Qt.Key_Enter: case Qt.Key_Space: case Qt.Key_Menu: if (row && once) row.open(); break;
            default: return;
            }
            event.accepted = true;
        }
        delegate: Item {
            id: line
            required property int index
            readonly property var row: page.rows[index] || ({title: "", text: ""})
            readonly property Item card: back
            width: list.width; height: 108
            Rectangle {
                id: back
                x: 24; y: 6; width: parent.width - 48; height: parent.height - 12; radius: 21
                color: line.ListView.isCurrentItem && list.activeFocus ? Theme.raised : Theme.surface
                MouseArea { anchors.fill: parent; onClicked: { list.currentIndex = line.index; list.forceActiveFocus(); line.row.open(); } }
                Icon { x: 28; anchors.verticalCenter: parent.verticalCenter; size: 40; source: line.row.add ? "art/plus.svg" : "art/plugin.svg"; opacity: 0.6 }
                Column {
                    x: 92; anchors.verticalCenter: parent.verticalCenter
                    width: right.x - x - 24; spacing: 4
                    Label { width: parent.width; text: line.row.title; font.pixelSize: 26; font.weight: Font.DemiBold }
                    Label { width: parent.width; text: line.row.text; font.pixelSize: 21; color: line.row.attention ? Theme.attention : Theme.secondary }
                }
                Row {
                    id: right
                    anchors { right: parent.right; rightMargin: 28; verticalCenter: parent.verticalCenter }
                    spacing: 24
                    Label { visible: !!text; anchors.verticalCenter: parent.verticalCenter; text: line.row.state || ""; font.pixelSize: 21; color: line.row.attention ? Theme.attention : Theme.secondary }
                    Toggle { visible: line.row.on !== undefined; on: line.row.on === true; MouseArea { anchors.fill: parent; onClicked: { list.currentIndex = line.index; list.forceActiveFocus(); line.row.change(); } } }
                    Icon { anchors.verticalCenter: parent.verticalCenter; size: 22; source: "art/chevron.svg"; rotation: 180; color: Theme.secondary }
                }
            }
        }
    }
    Item {
        id: foot
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 72
        Label { x: 24; width: parent.width - 48; anchors.verticalCenter: parent.verticalCenter; text: page.store.doing || page.said || qsTr("Changes apply to the next stream."); font.pixelSize: 21; color: Theme.secondary; wrapMode: Text.Wrap; maximumLineCount: 2 }
    }
}
