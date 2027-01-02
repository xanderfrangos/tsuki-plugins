import QtQuick

// Which controller is which player, as on the fork's Controllers page. Left and
// right move along a controller's buttons, up and down between controllers.
FocusScope {
    id: page
    required property var helper
    readonly property var pads: helper?.controllers || []
    readonly property alias view: list
    property int column: 0
    readonly property bool narrow: width < 1400 // leaves more room for the names
    readonly property bool asks: helper?.asks === true // Tsuki's sandbox, see SharedPads.qml
    readonly property string hint: column === 1 ? (pads[list.currentIndex]?.enabled ? qsTr("Turn off") : qsTr("Turn on")) : column > 1 ? qsTr("Move") : first(pads[list.currentIndex])
    signal leftTop

    function can(row, column) { const pad = pads[row]; return !!pad && [pad.canIdentify, true, pad.canMoveUp, pad.canMoveDown][column]; }
    function first(pad) { return !asks ? qsTr("Identify") : pad?.shares ? qsTr("Stop sharing") : qsTr("Share"); }
    function nearest(row) { // a button that can be used, close to the one before
        for (let far = 0; far < 4; ++far) for (const c of [page.column + far, page.column - far]) if (c >= 0 && c < 4 && can(row, c)) return c;
        return page.column;
    }
    function open() { list.currentIndex = 0; column = 0; column = nearest(0); }
    function press(row, column) {
        const pad = pads[row];
        if (!can(row, column)) return;
        list.currentIndex = row; page.column = column;
        if (column === 0) helper.identify(pad.id);
        else if (column === 1) helper.setEnabled(pad.id, !pad.enabled);
        else {
            helper.move(pad.id, column === 2 ? -1 : 1);
            list.currentIndex = Math.max(0, pads.findIndex(other => other.id === pad.id)); // stay on this controller
            page.column = column;
        }
        page.column = nearest(list.currentIndex);
    }
    function battery(level) { return [qsTr("Battery empty"), qsTr("Battery low"), qsTr("Battery medium"), qsTr("Battery full"), qsTr("Wired")][level] || ""; }
    onPadsChanged: { if (list.currentIndex >= pads.length || list.currentIndex < 0) list.currentIndex = Math.max(0, pads.length - 1); column = nearest(list.currentIndex); }

    Label {
        id: about
        x: 24; width: parent.width - 48; y: 8
        text: qsTr("Controllers are passed to the PC in this order.") + " " + (!page.asks ? qsTr("Press a button on a controller to find its row.") :
            qsTr("Share one to use its touchpad and motion in games, and to see its battery. Tsuki asks about that when you leave the page. To find out which one is which, press Start+Select+X or Ctrl+Alt+Shift+I during a stream. Tsuki can identify them there."))
        font.pixelSize: 21; color: Theme.secondary; wrapMode: Text.Wrap
    }
    Label {
        anchors.centerIn: parent
        visible: !page.pads.length
        width: parent.width - 48; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
        text: page.helper?.status || qsTr("No controllers detected"); font.family: Theme.display; font.pixelSize: 39
    }
    ListView {
        id: list
        readonly property Item ringItem: page.pads.length ? currentItem?.buttons[page.column] ?? null : null
        readonly property string hint: page.hint
        focus: true
        anchors { fill: parent; topMargin: about.height + 24 }
        clip: true
        topMargin: 8; bottomMargin: 8; spacing: 16
        model: page.pads.length
        keyNavigationEnabled: false
        boundsBehavior: Flickable.StopAtBounds
        highlightMoveDuration: Theme.normal
        Keys.onPressed: event => {
            const step = event.key === Qt.Key_Left ? -1 : event.key === Qt.Key_Right ? 1 : 0;
            if (step) { for (let c = page.column + step; c >= 0 && c < 4; c += step) if (page.can(currentIndex, c)) { page.column = c; break; } }
            else if (event.key === Qt.Key_Up && currentIndex > 0) { --currentIndex; page.column = page.nearest(currentIndex); }
            else if (event.key === Qt.Key_Up) page.leftTop();
            else if (event.key === Qt.Key_Down) { if (currentIndex + 1 < count) { ++currentIndex; page.column = page.nearest(currentIndex); } }
            else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) { if (!event.isAutoRepeat) page.press(currentIndex, page.column); }
            else return;
            event.accepted = true;
        }
        delegate: Item {
            id: row
            required property int index
            readonly property var pad: page.pads[index] || ({})
            readonly property bool current: ListView.isCurrentItem && list.activeFocus
            readonly property list<Item> buttons: [identify, onOff, up, down]
            width: list.width; height: Math.max(128, names.height + 32)
            Rectangle { x: 24; width: parent.width - 48; height: parent.height; radius: 24; color: Theme.surface }
            Rectangle { // lights up when a button is pressed on this controller
                id: light
                x: 38; anchors.verticalCenter: parent.verticalCenter
                width: 6; height: parent.height - 48; radius: 3
                color: Theme.accent; opacity: 0.15
                SequentialAnimation {
                    id: flash
                    PropertyAction { target: light; property: "opacity"; value: 1 }
                    PauseAnimation { duration: 150 }
                    NumberAnimation { target: light; property: "opacity"; to: 0.15; duration: 600; easing.type: Easing.InQuad }
                }
                Connections { target: page.helper; function onUsed(id) { if (id === row.pad.id) flash.restart(); } }
            }
            Row {
                x: 62; anchors.verticalCenter: parent.verticalCenter
                width: controls.x - x - 24; spacing: 24
                opacity: row.pad.enabled ? 1 : 0.55
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 72; height: 72; radius: 36
                    color: row.pad.player ? Theme.accent : Theme.raised
                    Label { anchors.centerIn: parent; text: row.pad.player ? qsTr("P%1").arg(row.pad.player) : "–"; font.bold: true; color: row.pad.player ? Theme.accentText : Theme.tertiary }
                }
                Icon { visible: !page.narrow; anchors.verticalCenter: parent.verticalCenter; size: 56; source: "art/gamepad.svg"; opacity: 0.6 }
                Column {
                    id: names
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - (page.narrow ? 96 : 176); spacing: 6
                    Label { width: parent.width; text: row.pad.name || ""; font.pixelSize: 28; font.weight: Font.DemiBold; wrapMode: Text.Wrap; maximumLineCount: 2 }
                    Row {
                        width: parent.width; spacing: 10
                        Battery { id: charge; anchors.verticalCenter: parent.verticalCenter; level: row.pad.battery ?? -1 }
                        Label {
                            width: parent.width - (charge.visible ? 40 : 0); font.pixelSize: 21; color: Theme.secondary; wrapMode: Text.Wrap; maximumLineCount: 2
                            text: [row.pad.enabled ? "" : qsTr("Not passed to the PC"), page.battery(row.pad.battery), row.pad.details || ""].filter(part => part).join(" · ")
                        }
                    }
                }
            }
            Row {
                id: controls
                anchors { right: parent.right; rightMargin: 48; verticalCenter: parent.verticalCenter }
                spacing: 24
                component Button: Pill {
                    required property int at
                    lit: row.current && page.column === at
                    available: !!page.pads.length && page.can(row.index, at)
                    onClicked: { list.forceActiveFocus(); page.press(row.index, at); }
                }
                Button { id: identify; at: 0; text: page.first(row.pad) }
                Rectangle {
                    id: onOff
                    width: page.narrow ? 96 : 232; height: 56; radius: 28; color: "transparent"
                    Toggle { id: toggle; x: 12; anchors.verticalCenter: parent.verticalCenter; on: row.pad.enabled === true }
                    Label { visible: !page.narrow; x: 100; anchors.verticalCenter: parent.verticalCenter; text: row.pad.enabled ? qsTr("Enabled") : qsTr("Disabled"); font.weight: Font.DemiBold }
                    MouseArea { anchors.fill: parent; onClicked: { list.forceActiveFocus(); page.press(row.index, 1); } }
                }
                Button { id: up; at: 2; icon: "art/arrow.svg"; turn: 90; Accessible.name: qsTr("Move up") }
                Button { id: down; at: 3; icon: "art/arrow.svg"; turn: -90; Accessible.name: qsTr("Move down") }
            }
        }
    }
}
