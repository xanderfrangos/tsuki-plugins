import QtQuick
import QtQuick.Window

// A gradient from top to bottom. The helper draws it with fine noise, which hides
// the steps between such similar dark colors.
Item {
    id: ramp
    property color above
    property color below
    property bool fine: false // the helper is there
    function hex(c) { return [c.a, c.r, c.g, c.b].map(v => Math.round(v * 255).toString(16).padStart(2, "0")).join(""); }
    Rectangle {
        anchors.fill: parent
        visible: !ramp.fine
        gradient: Gradient {
            GradientStop { position: 0; color: ramp.above }
            GradientStop { position: 1; color: ramp.below }
        }
    }
    Image { // each dot on one dot of the screen, or scaling would undo the noise
        readonly property real dots: Screen.devicePixelRatio * ramp.unit
        visible: ramp.fine
        width: ramp.width * dots; height: ramp.height * dots
        scale: 1 / dots; transformOrigin: Item.TopLeft
        sourceSize.height: Math.round(height)
        source: ramp.fine && height > 0 ? "image://tvgradient/" + ramp.hex(ramp.above) + "-" + ramp.hex(ramp.below) : ""
        fillMode: Image.TileHorizontally; smooth: false
    }
    property real unit: 1 // how much the scene is scaled
}
