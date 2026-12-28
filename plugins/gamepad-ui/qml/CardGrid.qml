import QtQuick

// A grid of cards that fills the page's width, with room for the focused card
// to grow and glow. A short last row keeps the same card size.
FocusScope {
    id: root
    property real cardWidth: 240
    property real cardHeight: 360
    property real gap: 30
    property real below: 0 // room under each card
    property string hint
    property alias model: grid.model
    property alias delegate: grid.delegate
    property alias currentIndex: grid.currentIndex
    readonly property alias view: grid
    readonly property int bleed: 24
    readonly property real space: width - 2 * bleed + gap
    readonly property int columns: Math.max(1, Math.floor(space / (cardWidth + gap)))
    readonly property real grow: Math.min(1.5, (space / columns - gap) / cardWidth)
    signal activated(int index)
    signal optionsRequested(int index)
    clip: true

    function press(index, options) { // a click or a tap
        currentIndex = index;
        grid.forceActiveFocus();
        options ? optionsRequested(index) : activated(index);
    }
    GridView {
        id: grid
        readonly property string hint: root.hint
        focus: true
        x: root.bleed
        width: root.columns * cellWidth + 1; height: parent.height
        cellWidth: root.space / root.columns
        cellHeight: (root.cardHeight + root.below) * root.grow + root.gap
        header: Item { width: 1; height: 40 }
        footer: Item { width: 1; height: 20 }
        boundsBehavior: Flickable.StopAtBounds
        highlightRangeMode: GridView.ApplyRange
        preferredHighlightBegin: 40
        preferredHighlightEnd: Math.max(41, height - 20)
        highlightMoveDuration: Theme.normal
        function keep() { if (usable()) { forceLayout(); positionViewAtIndex(currentIndex, GridView.Contain); } } // the cards have to be in their new places first
        onCellHeightChanged: Qt.callLater(keep) // the interface size or the window changed
        onHeightChanged: Qt.callLater(keep)
        // Not while a list loads. Changes to count are announced late, so this looks each time.
        function usable() { return currentIndex >= 0 && currentIndex < count; }
        Keys.onReturnPressed: event => { if (!event.isAutoRepeat && usable()) root.activated(currentIndex); }
        Keys.onEnterPressed: event => { if (!event.isAutoRepeat && usable()) root.activated(currentIndex); }
    }
}
