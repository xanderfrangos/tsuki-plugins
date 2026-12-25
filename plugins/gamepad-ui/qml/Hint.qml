import QtQuick
import "tsuki" as Tsuki

// A button and what it does, drawn the way the controller in use labels it.
Row {
    id: hint
    property string action // confirm, back, options or done
    property string text
    property bool swapped: false
    readonly property bool pad: Tsuki.LauncherNavigation.inputMethod === "controller"
    readonly property string glyph: !pad && action === "done" ? "F2" : Tsuki.LauncherNavigation.label(action, swapped)
    readonly property color ink: !pad || Tsuki.LauncherNavigation.family === "nintendo" ? Theme.secondary : ({
        A: "#7ACB5C", B: "#F0707A", X: "#6BA8F2", Y: "#F2C94B",
        "×": "#8FB4F2", "○": "#F08A8A", "□": "#E5A3D6", "△": "#6FD1B0"
    })[glyph] || Theme.secondary
    readonly property bool shape: !/\w/.test(glyph)
    spacing: 12
    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: hint.shape ? height : Math.max(height, letter.implicitWidth + 22); height: 38; radius: 19
        color: Theme.raised
        border.width: 3; border.color: hint.ink
        Label { id: letter; anchors.centerIn: parent; text: hint.glyph; font.pixelSize: hint.shape ? 28 : 17; font.bold: true; color: hint.ink }
    }
    Label { anchors.verticalCenter: parent.verticalCenter; text: hint.text; font.pixelSize: 21 }
}
