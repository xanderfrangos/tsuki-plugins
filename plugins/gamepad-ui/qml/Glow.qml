import QtQuick

// The ring and soft glow around whatever has focus.
Item {
    property bool on: false
    property real corner: 6
    anchors.fill: parent
    opacity: on ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Theme.normal } }
    Rectangle {
        anchors.fill: parent; anchors.margins: -9
        radius: parent.corner + 9
        color: "transparent"; border.width: 6; border.color: Theme.glow
    }
    Rectangle {
        anchors.fill: parent; anchors.margins: -3
        radius: parent.corner + 3
        color: "transparent"; border.width: 4; border.color: Theme.accent
    }
}
