import QtQuick

// The box of a dialog. It is drawn smaller when it would reach into the hints below.
Rectangle {
    objectName: "panel"
    readonly property real room: parent.height - 100 // the hints take 76
    anchors.centerIn: parent
    anchors.verticalCenterOffset: Math.min(0, parent.height / 2 - 88 - height * scale / 2)
    scale: Math.min(1, (parent.width - 48) / width, room / height)
    radius: 29
    color: Theme.surface; border.width: 1; border.color: Theme.stroke
    MouseArea { anchors.fill: parent }
}
