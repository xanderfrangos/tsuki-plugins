import QtQuick

// A question or a menu over the page: a headline, some text, and a stack of
// buttons with the main one on top.
FocusScope {
    id: sheet
    property string title
    property string text
    property string big // a PIN
    property var rows: [] // [{label, run, on}], on for the current choice
    property var cancelled: null
    property int row: 0
    anchors.fill: parent
    visible: false

    function show(what) {
        title = what.title || ""; text = what.text || ""; big = what.big || "";
        rows = what.rows || []; cancelled = what.cancelled || null; row = what.row || 0;
        list.positionViewAtIndex(row, ListView.Contain);
        visible = true;
        forceActiveFocus();
    }
    function close() { visible = false; }
    function cancel() { const then = cancelled; close(); if (then) then(); }
    function pick(index) { const then = rows[index]?.run; close(); if (then) then(); }

    Keys.onPressed: event => {
        const count = rows.length;
        if (event.key === Qt.Key_Up || event.key === Qt.Key_Backtab) row = Math.max(0, row - 1);
        else if (event.key === Qt.Key_Down || event.key === Qt.Key_Tab) row = Math.min(count - 1, row + 1);
        else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !event.isAutoRepeat) { if (count) pick(row); }
        else if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) cancel();
        else if (event.key === Qt.Key_F11) return;
        event.accepted = true;
    }
    Rectangle { anchors.fill: parent; color: Theme.scrim }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onClicked: sheet.cancel(); onWheel: {} }
    Rectangle {
        anchors.centerIn: parent
        width: 624; height: column.height + 86; radius: 29
        color: Theme.surface; border.width: 1; border.color: Theme.stroke
        MouseArea { anchors.fill: parent }
        Column {
            id: column
            x: 43; y: 43; width: parent.width - 86; spacing: 17
            Label { width: parent.width; text: sheet.title; font.family: Theme.display; font.pixelSize: 31; wrapMode: Text.Wrap; maximumLineCount: 3 }
            Label { visible: !!text; width: parent.width; text: sheet.text; font.pixelSize: 22; color: Theme.secondary; wrapMode: Text.Wrap; maximumLineCount: 12 }
            Label { visible: !!text; width: parent.width; text: sheet.big; font.family: Theme.display; font.pixelSize: 90; font.letterSpacing: 16; horizontalAlignment: Text.AlignHCenter }
            Item { width: 1; height: 6 }
            ListView {
                id: list
                width: parent.width; height: Math.min(contentHeight, Math.max(200, sheet.height - 380))
                model: sheet.rows
                currentIndex: sheet.row
                spacing: 17
                clip: contentHeight > height
                interactive: clip
                boundsBehavior: Flickable.StopAtBounds
                highlightMoveDuration: Theme.fast
                keyNavigationEnabled: false
                delegate: Rectangle {
                    id: button
                    required property int index
                    required property var modelData
                    readonly property bool picked: sheet.row === index
                    width: list.width; height: 67; radius: 19
                    color: picked ? Theme.accent : Theme.raised
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.label
                    Label { anchors.centerIn: parent; width: parent.width - 96; horizontalAlignment: Text.AlignHCenter; text: button.modelData.label; font.weight: Font.DemiBold; color: button.picked ? Theme.accentText : Theme.text }
                    Rectangle { visible: button.modelData.on === true; anchors { right: parent.right; rightMargin: 26; verticalCenter: parent.verticalCenter } width: 12; height: 12; radius: 6; color: button.picked ? Theme.accentText : Theme.accent }
                    MouseArea { anchors.fill: parent; onClicked: sheet.pick(button.index) }
                }
            }
        }
    }
}
