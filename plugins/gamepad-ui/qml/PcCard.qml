import QtQuick

Item {
    id: card
    property string name
    property string address
    property string status
    property bool picked: false
    readonly property alias says: words.text
    readonly property var kinds: ({
        checking: [qsTr("Checking..."), Theme.tertiary], unavailable: [qsTr("Offline"), Theme.tertiary],
        candidate: [qsTr("Not paired"), Theme.attention], unverified: [qsTr("Pair again"), Theme.attention],
        unsupported: [qsTr("Not supported"), Theme.attention], paired: [qsTr("Online"), Theme.online]
    })
    readonly property var kind: kinds[status] || kinds.checking
    width: 312; height: 354
    opacity: status === "unavailable" && !picked ? 0.6 : 1
    Behavior on opacity { NumberAnimation { duration: Theme.normal } }
    Accessible.role: Accessible.Button
    Accessible.name: name
    Accessible.description: kind[0]

    Rectangle { anchors.fill: parent; radius: 24; color: card.picked ? Theme.raised : Theme.surface }
    Glow { on: card.picked; corner: 24 }
    Image {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 36; width: 132; height: 132
        sourceSize: Qt.size(264, 264)
        source: card.status === "unavailable" ? "art/pc_offline.svg" :
                card.status === "candidate" || card.status === "unverified" ? "art/pc_unpaired.svg" : "art/pc.svg"
    }
    Label {
        x: 16; y: 200; width: parent.width - 32
        text: card.name; font.pixelSize: 28; font.weight: Font.DemiBold
        horizontalAlignment: Text.AlignHCenter
    }
    Label {
        x: 16; y: 238; width: parent.width - 32
        visible: card.address !== card.name
        text: card.address; font.pixelSize: 21; color: Theme.secondary
        horizontalAlignment: Text.AlignHCenter
    }
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 284; width: words.implicitWidth + 70; height: 42; radius: 21
        color: card.picked ? Theme.background : Theme.raised
        Rectangle { x: 24; anchors.verticalCenter: parent.verticalCenter; width: 12; height: 12; radius: 6; color: card.kind[1] }
        Label { id: words; x: 46; anchors.verticalCenter: parent.verticalCenter; text: card.kind[0]; font.pixelSize: 21; font.weight: Font.DemiBold }
    }
}
