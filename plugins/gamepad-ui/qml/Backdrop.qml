import QtQuick
import QtQuick.Effects

// The focused game's box art, dim and blurred behind the page. The old picture
// stays underneath until the new one has covered it.
Item {
    id: backdrop
    property string art
    property Item front: null
    onArtChanged: settle.restart()

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.backgroundTop }
            GradientStop { position: 1; color: Theme.backgroundBottom }
        }
    }
    Timer { // moving through a row of games shouldn't blur every one of them
        id: settle
        interval: 150
        onTriggered: {
            const next = backdrop.front === one ? two : one;
            if (backdrop.front) backdrop.front.z = 0;
            next.z = 1;
            next.shown = false;
            next.art = backdrop.art;
            next.shown = true;
            backdrop.front = next;
            hide.restart();
        }
    }
    Timer { id: hide; interval: Theme.normal * 3; onTriggered: (backdrop.front === one ? two : one).shown = false }
    component Blur: Item {
        id: blur
        property string art
        property bool shown: false
        anchors.fill: parent
        opacity: shown && (picture.status === Image.Ready || !art) ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { enabled: blur.shown; NumberAnimation { duration: Theme.normal * 2 } }
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: Theme.backgroundTop }
                GradientStop { position: 1; color: Theme.backgroundBottom }
            }
        }
        Item { // blurred small, then enlarged
            width: parent.width / 4; height: parent.height / 4
            scale: 4; transformOrigin: Item.TopLeft
            opacity: 0.45
            Image {
                id: picture
                anchors.fill: parent
                visible: false
                source: blur.art; sourceSize.width: 160
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }
            MultiEffect { anchors.fill: parent; source: picture; blurEnabled: true; blur: 1; blurMax: 40; autoPaddingEnabled: false; visible: !!blur.art }
        }
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: "#590B0D12" }
                GradientStop { position: 1; color: "#E60B0D12" }
            }
        }
    }
    Blur { id: one }
    Blur { id: two }
}
