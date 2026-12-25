pragma Singleton
import QtQuick

// The fork's TV look (app/gui/TvTheme.qml). Sizes are for a 1080p screen, and
// Main.qml scales the whole scene from there.
QtObject {
    readonly property color background: "#0B0D12"
    readonly property color backgroundTop: "#11141C"
    readonly property color backgroundBottom: "#0A0C10"
    readonly property color surface: "#151923"
    readonly property color raised: "#1E2331"
    readonly property color stroke: "#2B3142"
    readonly property color scrim: "#B8050609"

    readonly property color text: "#EEF1F6"
    readonly property color secondary: "#A7AEBD"
    readonly property color tertiary: "#858DA0"
    readonly property color accent: "#8AA4FF"
    readonly property color accentText: "#0B0D12"
    readonly property color glow: "#478AA4FF"

    readonly property color online: "#52C48A"
    readonly property color attention: "#F2B84B"
    readonly property color error: "#F0707A"

    property bool still: false // Tsuki's "Reduce interface motion"
    readonly property int fast: still ? 0 : 120
    readonly property int normal: still ? 0 : 200

    readonly property string display: sora.name
    readonly property string body: figtree.name
    readonly property FontLoader sora: FontLoader { source: "fonts/Sora-SemiBold.ttf" }
    readonly property FontLoader figtree: FontLoader { source: "fonts/Figtree-Regular.ttf" }
    readonly property list<FontLoader> weights: [
        FontLoader { source: "fonts/Figtree-Medium.ttf" },
        FontLoader { source: "fonts/Figtree-SemiBold.ttf" },
        FontLoader { source: "fonts/Figtree-Bold.ttf" }
    ]
}
