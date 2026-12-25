import QtQuick
import QtQuick.Effects
import QtQuick.Window

// The focused game's box art, dim and blurred behind the page. The old picture
// stays underneath until the new one has covered it.
Item {
    id: backdrop
    property string art
    property bool helped: false // the fork's blur is there
    property real unit: 1
    property Item front: null
    readonly property color dimTop: "#590B0D12"
    readonly property color dimBottom: "#E60B0D12"
    onArtChanged: settle.restart()

    Ramp { id: plain; anchors.fill: parent; above: Theme.backgroundTop; below: Theme.backgroundBottom; fine: backdrop.helped; unit: backdrop.unit }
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
        readonly property bool ready: !art || (backdrop.helped ? whole.status === Image.Ready : picture.status === Image.Ready)
        anchors.fill: parent
        opacity: shown && ready ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { enabled: blur.shown; NumberAnimation { duration: Theme.normal * 2 } }
        onReadyChanged: if (ready && shown) hide.restart()
        Ramp { anchors.fill: parent; above: Theme.backgroundTop; below: Theme.backgroundBottom; fine: backdrop.helped; unit: backdrop.unit }
        Image { // art, gradient and darkening in one picture, so it is only rounded once
            id: whole
            anchors.fill: parent
            visible: backdrop.helped
            sourceSize: Qt.size(Math.round(width * backdrop.unit * Screen.devicePixelRatio), Math.round(height * backdrop.unit * Screen.devicePixelRatio))
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            source: !backdrop.helped || !blur.art ? "" : "image://blurred/" + String(Qt.btoa(Uint8Array.from(unescape(encodeURIComponent(blur.art)), letter => letter.charCodeAt(0)).buffer)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "") +
                ".73." + [Theme.backgroundTop, Theme.backgroundBottom, backdrop.dimTop, backdrop.dimBottom].map(plain.hex).join(".")
        }
        Item { // without the helper: blurred small, then enlarged
            visible: !backdrop.helped
            width: parent.width / 4; height: parent.height / 4
            scale: 4; transformOrigin: Item.TopLeft
            opacity: 0.45
            Image {
                id: picture
                anchors.fill: parent
                visible: false
                source: backdrop.helped ? "" : blur.art; sourceSize.width: 160
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }
            MultiEffect { anchors.fill: parent; source: picture; blurEnabled: true; blur: 1; blurMax: 40; autoPaddingEnabled: false; visible: !backdrop.helped && !!blur.art }
        }
        Rectangle {
            anchors.fill: parent
            visible: !backdrop.helped
            gradient: Gradient {
                GradientStop { position: 0; color: backdrop.dimTop }
                GradientStop { position: 1; color: backdrop.dimBottom }
            }
        }
    }
    Blur { id: one }
    Blur { id: two }
}
