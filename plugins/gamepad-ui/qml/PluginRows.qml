import QtQuick

// The settings of one plugin, for the settings page.
QtObject {
    id: model
    required property var store
    required property var settings // the SettingsRows, which knows how to show them
    property string plugin: ""
    readonly property var page: store.page(plugin)
    readonly property var rows: page ? [{key: "head", kind: "head", label: page.name}].concat(settings.plugin(plugin)) : []
    function apart(row) { return settings.apart(row); }
    function reset(row) { settings.reset(row); }
    function resetText(row) { return qsTr("Use default"); }
    function status(row) { return ""; }
    function elsewhere(row) { return page?.invalid ? qsTr("The saved settings of this plugin can't be read, so these are its defaults.") : ""; }
}
