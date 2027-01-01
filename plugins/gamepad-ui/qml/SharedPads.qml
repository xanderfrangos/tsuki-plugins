import QtQuick

// The controllers for the Controllers page in Tsuki's sandbox. Tsuki only says what
// kind each one is, and asks the user before it shares one's touch, motion and battery.
// So changes are saved together, when the page closes.
QtObject {
    id: shared
    required property var actions // backend.actions
    readonly property bool asks: true
    property bool open: false
    property var rows: [] // {id, family, visible, telemetry, telemetryAvailable}, in the order for the PC
    property string before: ""
    property string status: "" // why there are none
    readonly property var kinds: ({playstation: qsTr("PlayStation controller"), xbox: qsTr("Xbox controller"), nintendo: qsTr("Nintendo controller"), steam: qsTr("Steam controller")})
    readonly property var controllers: rows.map((pad, i) => ({
        id: pad.id, family: pad.family, name: kinds[pad.family] || qsTr("Controller"), enabled: pad.visible, player: pad.visible ? rows.slice(0, i + 1).filter(p => p.visible).length : 0,
        canIdentify: pad.visible && pad.telemetryAvailable, canMoveUp: i > 0, canMoveDown: i + 1 < rows.length, shares: pad.telemetry, battery: -1,
        details: pad.telemetry ? qsTr("Touch, motion and battery shared") : ""}))
    signal used(string id)
    signal failed(string why)

    function wanted() { return rows.map(pad => ({id: pad.id, visible: pad.visible, telemetry: pad.telemetry})); }
    function start() { open = true; ask(); }
    function ask() { rows = []; status = actions.requestControllers() ? qsTr("Looking for controllers...") : qsTr("Tsuki is busy. Open this page again in a moment."); }
    function stop() {
        if (!open) return;
        open = false;
        if (rows.length && JSON.stringify(wanted()) !== before && !actions.saveControllers(wanted())) failed(qsTr("Could not save this."));
    }
    function change(id, to) { rows = rows.map(pad => pad.id === id ? Object.assign({}, pad, to(pad)) : pad); }
    function setEnabled(id, on) { change(id, () => on ? {visible: true} : {visible: false, telemetry: false}); }
    function identify(id) { change(id, pad => ({telemetry: !pad.telemetry})); } // the first button shares it here
    function move(id, by) { const list = rows.slice(), at = list.findIndex(pad => pad.id === id); list.splice(at + by, 0, list.splice(at, 1)[0]); rows = list; }
    readonly property Connections answers: Connections {
        target: shared.actions
        ignoreUnknownSignals: true
        function onControllersChanged() { if (shared.open) shared.ask(); else shared.rows = []; }
        function onFinished(action, ok, value) {
            if (action === "saveControllers" && !ok) shared.failed(qsTr("The controllers were not saved."));
            if (action !== "controllers") return;
            shared.rows = ok ? value.controllers || [] : [];
            shared.before = JSON.stringify(shared.wanted());
            shared.status = ok ? "" : qsTr("Tsuki didn't list the controllers. Open this page again in a moment.");
        }
    }
}
