import QtQuick

// The Plugins page in Tsuki's sandbox: every plugin with settings, and the way to what
// only Tsuki's launcher can do. Without the sandbox, PluginsPage.qml does all of that here.
QtObject {
    id: model
    required property var store
    required property var settings // the SettingsRows, which has the rows of each plugin
    readonly property var rows: settings.tsukiRows.timing ? build() : []
    function build() {
        const all = [], own = settings.tsukiRows, section = (label, rows) => { if (rows.length) all.push({key: "head " + label, kind: "head", label: label}, ...rows); };
        section(qsTr("Plugin settings"), settings.unread());
        section(qsTr("Timing"), [...own.timing, ...own.smoothing]);
        section(qsTr("Scaling and picture"), own.picture);
        section(qsTr("Audio"), own.sound);
        section(qsTr("Controllers and menu"), [...own.pads, ...own.menu]);
        section(qsTr("Stats and graphs"), own.graphs);
        const from = page => store.manager.providers.find(p => p.id === page.id)?.packaged, rest = settings.further, each = pages => [].concat(...pages.map(page => settings.handed(page.id)));
        section(qsTr("Other plugins"), each(rest.filter(from)));
        section(qsTr("Built into Tsuki"), each(rest.filter(page => !from(page))));
        section(qsTr("More in Tsuki"), [...settings.switching("manage", qsTr("Install and choose plugins"), qsTr("Also where you pick which of two plugins does a job, and a graphics card for shaders."), true), ...settings.tools]);
        return all;
    }
    function apart(row) { return false; }
    function reset(row) {}
    function resetText(row) { return ""; }
    function status(row) { return ""; }
    function elsewhere(row) { return ""; }
}
