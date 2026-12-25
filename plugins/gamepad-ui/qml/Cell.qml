import QtQuick

// One place in a CardGrid. The card inside is drawn at its design size and
// scaled to fit the page, and a little more while it has focus.
Item {
    id: cell
    required property int index
    required property var grid
    default property alias card: holder.data
    readonly property Item face: holder.children[0] || null
    readonly property bool picked: GridView.isCurrentItem && grid.activeFocus
    width: grid.view.cellWidth; height: grid.view.cellHeight
    z: picked ? 1 : 0
    Item {
        id: holder
        width: cell.grid.cardWidth; height: cell.grid.cardHeight
        x: width * (cell.grid.grow - 1) / 2; y: height * (cell.grid.grow - 1) / 2
        scale: cell.grid.grow * (cell.picked ? 1.06 : 1)
        Behavior on scale { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
    }
    MouseArea {
        width: cell.grid.cardWidth * cell.grid.grow; height: cell.grid.cardHeight * cell.grid.grow
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: event => cell.grid.press(cell.index, event.button === Qt.RightButton)
        onPressAndHold: cell.grid.press(cell.index, true)
    }
}
