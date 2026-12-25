import QtQuick

// A button in the top bar.
Rectangle {
    id: pill
    property string text
    signal clicked
    width: label.implicitWidth + 48; height: 56; radius: 28
    color: activeFocus ? Theme.accent : Theme.raised
    Behavior on color { ColorAnimation { duration: Theme.fast } }
    Accessible.role: Accessible.Button
    Accessible.name: text
    Label {
        id: label
        anchors.centerIn: parent
        text: pill.text; font.weight: Font.DemiBold
        color: pill.activeFocus ? Theme.accentText : Theme.text
    }
    MouseArea { anchors.fill: parent; onClicked: { pill.forceActiveFocus(); pill.clicked(); } }
    Keys.onReturnPressed: event => { if (!event.isAutoRepeat) clicked(); }
    Keys.onEnterPressed: event => { if (!event.isAutoRepeat) clicked(); }
}
