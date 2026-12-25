import QtQuick

// Enters a number or a PC's address with a controller, the keyboard or the mouse.
FocusScope {
    id: pad
    property string value
    property int key: 0
    property var what: ({}) // {title, hint, done, left, right, valid: text => bool, then: text => ()}
    readonly property var keys: ["1", "2", "3", "4", "5", "6", "7", "8", "9", what.left || "", "0", what.right || "", "⌫", what.done || qsTr("Done")]
    readonly property string hint: qsTr("Select")
    signal closed
    anchors.fill: parent
    visible: false

    function valid(text) { return !!what.valid && what.valid(text); }
    function ask(question) { what = question; value = ""; key = 0; typed = false; visible = true; forceActiveFocus(); }
    function press(index) {
        if (index === 12) value = value.slice(0, -1);
        else if (index < 12) { if (value.length < 21) value += keys[index]; }
        else if (valid(value)) { visible = false; what.then(value); }
    }
    Keys.onPressed: event => {
        const last = key >= 12;
        switch (event.key) {
        case Qt.Key_Left: if (last ? key === 13 : key % 3) --key; break;
        case Qt.Key_Right: if (last ? key === 12 : key % 3 < 2) ++key; break;
        case Qt.Key_Up: key = key === 13 ? 11 : key === 12 ? 9 : Math.max(key % 3, key - 3); break;
        case Qt.Key_Down: key = last ? key : key < 9 ? key + 3 : key === 9 ? 12 : 13; break;
        case Qt.Key_Return: case Qt.Key_Enter: if (!event.isAutoRepeat) press(typed && valid(value) ? 13 : key); break;
        case Qt.Key_Escape: case Qt.Key_Back: visible = false; closed(); break;
        case Qt.Key_Backspace: press(12); break;
        case Qt.Key_F11: return;
        default: {
            const at = keys.indexOf(event.text.replace(/[xX*]/, "×"));
            if (event.text && at >= 0 && at < 12) { typed = true; press(at); }
        }
        }
        if ([Qt.Key_Left, Qt.Key_Right, Qt.Key_Up, Qt.Key_Down].includes(event.key)) typed = false;
        event.accepted = true;
    }
    property bool typed: false // Enter adds the PC after typing, and presses the key after moving

    Rectangle { anchors.fill: parent; color: Theme.scrim }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onClicked: { pad.visible = false; pad.closed(); } onWheel: {} }
    Rectangle {
        anchors.centerIn: parent
        width: 624; height: 730; radius: 29
        color: Theme.surface; border.width: 1; border.color: Theme.stroke
        MouseArea { anchors.fill: parent }
        Label { x: 43; y: 43; width: 538; text: pad.what.title || ""; font.family: Theme.display; font.pixelSize: 31 }
        Rectangle {
            x: 43; y: 104; width: 538; height: 72; radius: 12; color: Theme.background
            border.width: 2; border.color: pad.valid(pad.value) ? Theme.accent : Theme.stroke
            Label { anchors.centerIn: parent; text: pad.value || pad.what.hint || ""; font.pixelSize: 31; color: pad.value ? Theme.text : Theme.tertiary }
        }
        Repeater {
            model: pad.keys
            delegate: Rectangle {
                id: cap
                required property int index
                required property string modelData
                readonly property bool picked: pad.key === index
                visible: !!modelData
                x: 43 + (index % 3) * 184; y: 200 + Math.floor(index / 3) * 98
                width: index === 13 ? 354 : 170; height: 84; radius: 19
                color: picked ? Theme.accent : Theme.raised
                opacity: index === 13 && !pad.valid(pad.value) ? 0.5 : 1
                Label { anchors.centerIn: parent; text: cap.modelData; font.pixelSize: 28; font.weight: Font.DemiBold; color: cap.picked ? Theme.accentText : Theme.text }
                MouseArea { anchors.fill: parent; onClicked: { pad.key = cap.index; pad.press(cap.index); } }
            }
        }
    }
}
