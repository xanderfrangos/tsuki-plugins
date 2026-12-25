import QtQuick

// A button with an icon, words, or both.
Rectangle {
    id: pill
    property string text
    property url icon
    property real turn: 0 // the icon, in degrees
    property bool compact: false // only the icon
    property bool available: true
    property bool lit: activeFocus // drawn as focused
    property Item ringItem: pill
    property string hint: qsTr("Select")
    default property alias extra: more.data // after the words
    readonly property color ink: !available ? Theme.tertiary : lit ? Theme.accentText : Theme.text
    signal clicked
    width: row.width + (label.visible || more.width > 0 ? 48 : 26); height: 56; radius: 28
    color: lit ? Theme.accent : Theme.raised
    opacity: available ? 1 : 0.5
    Behavior on color { ColorAnimation { duration: Theme.fast } }
    Accessible.role: Accessible.Button
    Accessible.name: text
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 12
        Icon { visible: !!pill.icon.toString(); anchors.verticalCenter: parent.verticalCenter; source: pill.icon; color: pill.ink; rotation: pill.turn }
        Label { id: label; visible: !!pill.text && !pill.compact; anchors.verticalCenter: parent.verticalCenter; text: pill.text; font.weight: Font.DemiBold; color: pill.ink }
        Row { id: more; visible: width > 0; anchors.verticalCenter: parent.verticalCenter; spacing: 12 }
    }
    MouseArea { anchors.fill: parent; enabled: pill.available; onClicked: { pill.forceActiveFocus(); pill.clicked(); } }
    Keys.onReturnPressed: event => { if (!event.isAutoRepeat && available) clicked(); }
    Keys.onEnterPressed: event => { if (!event.isAutoRepeat && available) clicked(); }
}
