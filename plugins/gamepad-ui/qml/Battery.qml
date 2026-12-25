import QtQuick

// Three bars in an outline, red when low. SDL only knows these steps: -1
// unknown, 0 empty, 1 low, 2 medium, 3 full, 4 wired.
Rectangle {
    id: battery
    property int level: -1
    property color ink: Theme.secondary
    readonly property bool known: level >= 0 && level <= 3
    readonly property color shown: level <= 1 ? Theme.error : ink
    visible: known
    width: 30; height: 16; radius: 4
    color: "transparent"; border.width: 2; border.color: shown
    Row {
        anchors.centerIn: parent
        spacing: 2
        Repeater {
            model: 3
            Rectangle { required property int index; width: 6; height: 8; radius: 1; color: index < battery.level ? battery.shown : Theme.stroke }
        }
    }
}
