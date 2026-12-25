import QtQuick
import QtQuick.Effects

Item {
    id: card
    property string name
    property string art
    property bool running: false
    property bool picked: false
    readonly property bool canShade: GraphicsInfo.api !== GraphicsInfo.Software
    width: 240; height: 360
    Accessible.role: Accessible.Button
    Accessible.name: running ? qsTr("%1, running").arg(name) : name

    Rectangle { x: -4; y: 8; width: parent.width + 8; height: parent.height + 6; radius: 10; color: "black"; opacity: 0.2 }
    Rectangle { y: 4; width: parent.width; height: parent.height; radius: 6; color: "black"; opacity: 0.35 }
    Glow { on: card.picked }
    Rectangle { // what shows without box art
        anchors.fill: parent; radius: 6
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.stroke }
            GradientStop { position: 1; color: Theme.raised }
        }
        Label {
            anchors.fill: parent; anchors.margins: 20
            visible: picture.status !== Image.Ready
            text: card.name; font.pixelSize: 30; font.weight: Font.DemiBold
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        }
    }
    Image {
        id: picture
        anchors.fill: parent
        source: card.art
        sourceSize: Qt.size(480, 720)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        layer.enabled: card.canShade && status === Image.Ready
        layer.smooth: true
        layer.effect: MultiEffect { maskEnabled: true; maskSource: corners; maskThresholdMin: 0.5; maskSpreadAtMin: 1 }
    }
    Item {
        id: corners
        anchors.fill: parent
        visible: false
        layer.enabled: card.canShade
        Rectangle { anchors.fill: parent; radius: 6 }
    }
    Rectangle {
        visible: card.running
        x: 10; y: 10; width: mark.implicitWidth + 24; height: 32; radius: 16
        color: Theme.accent
        Label { id: mark; anchors.centerIn: parent; text: qsTr("Running"); font.pixelSize: 18; font.bold: true; color: Theme.accentText }
    }
    Label {
        x: -20; y: parent.height + 16; width: parent.width + 40
        text: card.name
        horizontalAlignment: Text.AlignHCenter
        opacity: card.picked ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.normal } }
    }
}
