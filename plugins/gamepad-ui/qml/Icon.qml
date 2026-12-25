import QtQuick
import QtQuick.Controls.impl

// A white SVG in any color.
IconImage {
    property real size: 30
    width: size; height: size
    sourceSize: Qt.size(size * 2, size * 2)
}
