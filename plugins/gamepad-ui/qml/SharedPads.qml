import QtQuick

// The controllers for the Controllers page in Tsuki's sandbox. Tsuki only says what
// kind each one is, and asks the user before it shares one's touch, motion and battery.
// So changes are saved together, when the page closes. Each list is only good until a
// controller comes or goes, and then the changes to it are lost.
QtObject {
    id: shared
    required property var actions // backend.actions
    readonly property bool asks: true
    property bool runs: true // the Controllers plugin, which the rest is shared with
    property bool open: false
    property var rows: [] // {id, family, visible, telemetry, telemetryAvailable}, in the order for the PC
    property string before: ""
    property string status: "" // why there are none
    readonly property var kinds: ({playstation: qsTr("PlayStation controller"), xbox: qsTr("Xbox controller"), nintendo: qsTr("Nintendo controller"), steam: qsTr("Steam controller")})
    readonly property var controllers: rows.map((pad, i) => ({
        id: pad.id, family: pad.family, name: kinds[pad.family] || qsTr("Controller"), enabled: pad.visible, player: pad.visible ? rows.slice(0, i + 1).filter(p => p.visible).length : 0,
        canIdentify: pad.visible && pad.telemetryAvailable, canMoveUp: i > 0, canMoveDown: i + 1 < rows.length, shares: pad.telemetry, battery: -1,
        details: pad.telemetry ? qsTr("Touchpad, motion and battery shared") : pad.telemetryAvailable ? "" : runs ? qsTr("Can't be shared, since it has no serial number") : qsTr("Sharing needs the Controllers plugin to be on")}))
    signal used(string id)
    signal failed(string why)

    function wanted() { return rows.map(pad => ({id: pad.id, visible: pad.visible, telemetry: pad.telemetry})); }
    function changed() { return rows.length > 0 && JSON.stringify(wanted()) !== before; }
    function start() { open = true; rows = []; ask(); }
    function ask() { // for a new list, which Tsuki may show to the user first
        if (!actions.requestControllers()) { status = qsTr("Tsuki is busy. Press Refresh in a moment."); if (rows.length) failed(status); return; }
        if (changed()) failed(qsTr("This is a new list, so your changes were not saved."));
        rows = []; status = qsTr("Looking for controllers...");
    }
    function stop() {
        if (!open) return;
        open = false;
        if (changed() && !actions.saveControllers(wanted())) failed(qsTr("Could not save this."));
    }
    function change(id, to) { rows = rows.map(pad => pad.id === id ? Object.assign({}, pad, to(pad)) : pad); }
    function setEnabled(id, on) { change(id, () => on ? {visible: true} : {visible: false, telemetry: false}); }
    function identify(id) { change(id, pad => ({telemetry: !pad.telemetry})); } // the first button shares it here
    function move(id, by) { const list = rows.slice(), at = list.findIndex(pad => pad.id === id); list.splice(at + by, 0, list.splice(at, 1)[0]); rows = list; }
    readonly property Connections answers: Connections {
        target: shared.actions
        ignoreUnknownSignals: true
        function onControllersChanged() { // the list is no longer good
            const lost = shared.open && shared.changed();
            shared.rows = [];
            if (shared.open) shared.ask();
            if (lost) shared.failed(qsTr("A controller came or went, so this is a new list. Your changes were not saved."));
        }
        function onFinished(action, ok, value) {
            if (action === "saveControllers" && !ok) shared.failed(qsTr("The controllers were not saved."));
            if (action !== "controllers") return;
            shared.rows = ok ? value.controllers || [] : [];
            shared.before = JSON.stringify(shared.wanted());
            shared.status = ok ? "" : qsTr("Tsuki didn't list the controllers. Press Refresh to try again.");
        }
    }
}
