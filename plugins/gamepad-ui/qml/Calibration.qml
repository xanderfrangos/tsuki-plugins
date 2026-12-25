import QtQuick

// Measures the network and this PC's graphics card for PyroWave, then saves the
// format that is picked. Tsuki does the measuring (backend.calibration).
FocusScope {
    id: page
    property var bridge: null
    property string endpoint
    property string identity
    property string name
    property int fps: 60
    property int quality: 1
    property bool second: false
    property int row: 0
    property int column: 0
    readonly property string hint: second && row < 4 ? qsTr("Save this format") : row === 0 && !second ? qsTr("Next") : qsTr("Select")
    readonly property var qualities: [qsTr("Lowest"), qsTr("Recommended"), qsTr("Moderate (60% of the connection)"), qsTr("Highest the connection allows")]
    readonly property var formats: [qsTr("4:4:4 HDR"), qsTr("4:4:4"), qsTr("HDR"), qsTr("Standard")]
    readonly property var sizes: ["4K", "1440p", "1080p", "720p"]
    readonly property bool busy: bridge?.busy === true
    readonly property var buttons: second ? [
        {label: busy ? qsTr("Stop") : qsTr("Test again"), on: busy ? !bridge?.stopping : bridge?.bandwidthReady === true, run: () => busy ? bridge.stop() : bridge.testDecoder()},
        {label: qsTr("Back"), on: !busy, run: () => { bridge.back(); second = false; row = 0; column = 0; }}] : [
        {label: busy ? qsTr("Stop") : qsTr("Test the network"), on: busy ? !bridge?.stopping : bridge?.canProbe === true, run: () => busy ? bridge.stop() : bridge.testBandwidth()},
        {label: qsTr("Test the graphics card"), on: !busy && bridge?.bandwidthReady === true, run: () => { if (bridge.testDecoder()) { second = true; row = 4; column = 0; } }}]
    signal closed
    signal saved(string endpoint)
    anchors.fill: parent
    visible: false

    function open(pc, speed) { endpoint = pc.endpoint; identity = pc.identity; name = pc.label; fps = speed; quality = 1; second = false; row = 1; column = 0; configure(); visible = true; forceActiveFocus(); }
    function configure() { bridge.configure(endpoint, identity, fps, quality); }
    function close() { if (!visible) return; visible = false; bridge.closeWizard(); closed(); }
    function press() {
        if (second && row < 4) { if (bridge.resultsReady && cell(row, column)?.state === "measured") bridge.apply(row * 4 + column); }
        else if (row === 0 && !second) turn(1);
        else if (buttons[column]?.on) buttons[column].run();
    }
    function turn(by) { if (busy) return; quality = (quality + by + 4) % 4; configure(); }
    function cell(row, column) { return bridge?.cells?.[row * 4 + column]; }
    function says(c) {
        switch (c?.state) {
        case "testing": return qsTr("Testing...");
        case "hdr": return qsTr("No HDR display");
        case "host": return qsTr("Not on this PC");
        case "budget": return qsTr("Too slow a network");
        case "decoder": return qsTr("Test failed");
        case "measured": return [qsTr("Any display"), qsTr("Needs VRR"), qsTr("VRR, Smooth"), qsTr("Can't keep up")][c.tier] + ["", qsTr(" · less detail"), qsTr(" · little detail")][c.quality];
        }
        return "–";
    }
    Connections { target: page.bridge; function onProfileApplied(ep) { if (!page.visible) return; page.saved(ep); page.close(); } }
    Keys.onPressed: event => {
        const last = second ? 4 : 1, wide = second && row < 4 ? 3 : 1;
        switch (event.key) {
        case Qt.Key_Left: if (!second && row === 0) turn(-1); else column = Math.max(0, column - 1); break;
        case Qt.Key_Right: if (!second && row === 0) turn(1); else column = Math.min(wide, column + 1); break;
        case Qt.Key_Up: row = Math.max(0, row - 1); break;
        case Qt.Key_Down: if (row < last && ++row === last && second) column = Math.min(1, column); break;
        case Qt.Key_Return: case Qt.Key_Enter: if (!event.isAutoRepeat) press(); break;
        case Qt.Key_Escape: case Qt.Key_Back: close(); break;
        case Qt.Key_F11: return;
        }
        event.accepted = true;
    }
    Rectangle { anchors.fill: parent; color: Theme.scrim }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: {} }
    Rectangle {
        anchors.centerIn: parent
        width: 1240; height: content.height + 86; radius: 29
        color: Theme.surface; border.width: 1; border.color: Theme.stroke
        Column {
            id: content
            x: 43; y: 43; width: parent.width - 86; spacing: 20
            Label { width: parent.width; text: qsTr("Calibrate PyroWave for %1").arg(page.name); font.family: Theme.display; font.pixelSize: 31 }
            Label {
                width: parent.width; font.pixelSize: 22; color: Theme.secondary; wrapMode: Text.Wrap
                text: page.second ? qsTr("How well this PC's graphics card keeps up at %1 FPS. Pick a format to save it for this PC. Sending, drawing and the display aren't part of this test.").arg(page.fps)
                    : page.fps > 500 ? qsTr("This works up to 500 FPS. Lower the frame rate in Settings first.") : qsTr("Finds out what your network and graphics card can do at %1 FPS. Best on wired Ethernet, with nothing running on the game PC.").arg(page.fps)
            }
            Rectangle {
                visible: !page.second
                width: parent.width; height: 72; radius: 19
                color: page.row === 0 ? Theme.raised : "transparent"; border.width: page.row === 0 ? 3 : 0; border.color: Theme.accent
                Label { x: 24; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Quality") }
                Label { anchors { right: parent.right; rightMargin: 24; verticalCenter: parent.verticalCenter } text: "‹  " + page.qualities[page.quality] + "  ›"; font.weight: Font.DemiBold }
                MouseArea { anchors.fill: parent; onClicked: { page.row = 0; page.turn(1); } }
            }
            Grid {
                visible: page.second
                columns: 5; spacing: 10
                Repeater {
                    model: 25
                    Item {
                        id: slot
                        required property int index
                        readonly property int down: Math.floor(index / 5) - 1
                        readonly property int across: index % 5 - 1
                        readonly property var what: down >= 0 && across >= 0 ? page.cell(down, across) : null
                        readonly property bool good: what?.state === "measured"
                        readonly property bool picked: page.second && page.row === down && page.column === across
                        width: across < 0 ? 110 : 250; height: down < 0 ? 40 : 84
                        Label { visible: slot.down < 0 || slot.across < 0; anchors.centerIn: parent; text: slot.down < 0 ? slot.across < 0 ? "" : page.formats[slot.across] : page.sizes[slot.down]; color: Theme.secondary; font.pixelSize: 21 }
                        Rectangle {
                            visible: slot.down >= 0 && slot.across >= 0
                            anchors.fill: parent; radius: 16
                            color: slot.picked ? Theme.accent : Theme.raised; opacity: slot.good || slot.picked ? 1 : 0.6
                            Column {
                                anchors.centerIn: parent; width: parent.width - 16
                                readonly property color ink: slot.picked ? Theme.accentText : Theme.text
                                Label { visible: slot.good; width: parent.width; horizontalAlignment: Text.AlignHCenter; text: slot.good ? qsTr("%1 Mbps").arg(slot.what.wire / 1000) : ""; font.weight: Font.DemiBold; color: parent.ink }
                                Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: page.says(slot.what); font.pixelSize: 19; color: slot.picked ? Theme.accentText : Theme.secondary }
                            }
                            MouseArea { anchors.fill: parent; onClicked: { page.row = slot.down; page.column = slot.across; page.press(); } }
                        }
                    }
                }
            }
            Label {
                readonly property var b: page.bridge?.budget
                visible: !page.second && !!b?.rate
                width: parent.width; wrapMode: Text.Wrap; font.pixelSize: 22
                text: b?.rate ? qsTr("The network passed %1 Mbps, with %2 of %3 packets arriving. %4 Mbps can be used, and this quality needs %5 Mbps.").arg(b.rate / 1000).arg(b.received).arg(b.expected).arg(b.usable / 1000).arg(b.target / 1000) : ""
            }
            Label { width: parent.width; visible: !!text; wrapMode: Text.Wrap; font.pixelSize: 22; color: Theme.attention; text: page.bridge?.stopping ? qsTr("Stopping...") : page.bridge?.message || "" }
            Row {
                spacing: 16
                Repeater {
                    model: 2
                    Pill {
                        required property int index
                        text: page.buttons[index].label; available: page.buttons[index].on === true
                        lit: page.row === (page.second ? 4 : 1) && page.column === index
                        activeFocusOnTab: false
                        onClicked: { page.row = page.second ? 4 : 1; page.column = index; page.press(); page.forceActiveFocus(); }
                    }
                }
            }
        }
    }
}
