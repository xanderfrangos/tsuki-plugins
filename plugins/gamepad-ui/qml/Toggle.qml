import QtQuick

// On or off.
Rectangle {
    id: toggle
    property bool on: false
    property bool available: true
    width: 72; height: 40; radius: 20
    opacity: available ? 1 : 0.4
    color: on ? Theme.accent : Theme.stroke
    Behavior on color { ColorAnimation { duration: Theme.fast } }
    Rectangle {
        x: toggle.on ? parent.width - width - 5 : 5
        anchors.verticalCenter: parent.verticalCenter
        width: 30; height: 30; radius: 15
        color: toggle.on ? Theme.accentText : Theme.secondary
        Behavior on x { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutCubic } }
    }
}
