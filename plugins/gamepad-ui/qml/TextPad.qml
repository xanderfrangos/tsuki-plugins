import QtQuick
import "tsuki" as Tsuki

// Enters words or an address with a controller, the keyboard or the mouse.
FocusScope {
    id: pad
    property var what: ({}) // {title, hint, start, done, valid: text => bool, then: text => ()}
    property bool shift: false
    property int line: 0
    property int key: 0
    readonly property string hint: qsTr("Select")
    readonly property bool usable: !!what.valid && what.valid(input.text)
    readonly property var lines: ["1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._/"].map(text => text.split("").map(c => ({text: shift ? c.toUpperCase() : c, wide: 1})))
        .concat([[{text: "⇧", act: "shift", wide: 1.5}, {text: ":", wide: 1}, {text: qsTr("Space"), act: "space", wide: 3}, {text: "⌫", act: "delete", wide: 1.5}, {text: what.done || qsTr("Done"), act: "done", wide: 3}]])
    signal closed
    anchors.fill: parent
    visible: false

    function ask(question) { what = question; input.text = question.start || ""; input.cursorPosition = input.text.length; shift = false; line = 1; key = 0; typed = false; visible = true; forceActiveFocus(); }
    function close() { visible = false; closed(); }
    function done() { if (usable) { visible = false; what.then(input.text); } }
    function press(cap) {
        if (cap.act === "shift") shift = !shift;
        else if (cap.act === "delete") { if (input.cursorPosition > 0) input.remove(input.cursorPosition - 1, input.cursorPosition); }
        else if (cap.act === "done") done();
        else { input.insert(input.cursorPosition, cap.act === "space" ? " " : cap.text); shift = false; }
    }
    function center(row, at) { let x = 0; for (let i = 0; i < at; ++i) x += lines[row][i].wide; return x + lines[row][at].wide / 2; }
    function move(by) { // to the key closest above or below
        const to = Math.max(0, Math.min(lines.length - 1, line + by)), x = center(line, key);
        let best = 0;
        for (let i = 1; i < lines[to].length; ++i) if (Math.abs(center(to, i) - x) < Math.abs(center(to, best) - x)) best = i;
        line = to; key = best;
    }
    function take(event) { // before the text field gets it
        const along = typed && Tsuki.LauncherNavigation.inputMethod !== "controller"; // moves through the text
        switch (event.key) {
        case Qt.Key_Left: if (along) return; key = Math.max(0, key - 1); break;
        case Qt.Key_Right: if (along) return; key = Math.min(lines[line].length - 1, key + 1); break;
        case Qt.Key_Up: move(-1); typed = false; break;
        case Qt.Key_Down: move(1); typed = false; break;
        case Qt.Key_Return: case Qt.Key_Enter: if (!event.isAutoRepeat) typed ? done() : press(lines[line][key]); break;
        case Qt.Key_Menu: press({act: "delete"}); break; // X on a controller
        case Qt.Key_Escape: case Qt.Key_Back: close(); break;
        case Qt.Key_F2: if (!event.isAutoRepeat) done(); break;
        default: return;
        }
        event.accepted = true;
    }
    property bool typed: false // Enter is Done after typing, and presses the key after moving

    Rectangle { anchors.fill: parent; color: Theme.scrim }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onClicked: pad.close(); onWheel: {} }
    Rectangle {
        anchors.centerIn: parent
        width: 1066; height: 640; radius: 29
        color: Theme.surface; border.width: 1; border.color: Theme.stroke
        MouseArea { anchors.fill: parent }
        Label { x: 43; y: 40; width: parent.width - 86; text: pad.what.title || ""; font.family: Theme.display; font.pixelSize: 31 }
        Rectangle {
            x: 43; y: 98; width: parent.width - 86; height: 72; radius: 12; color: Theme.background; clip: true
            border.width: 2; border.color: pad.usable ? Theme.accent : Theme.stroke
            TextInput {
                id: input
                objectName: "textPadInput"
                focus: true
                anchors { fill: parent; leftMargin: 20; rightMargin: 20 }
                verticalAlignment: TextInput.AlignVCenter
                font.family: Theme.body; font.pixelSize: 28; color: Theme.text; selectionColor: Theme.accent; selectedTextColor: Theme.accentText
                maximumLength: 2048; selectByMouse: true; clip: true
                onTextEdited: pad.typed = true
                Keys.priority: Keys.BeforeItem
                Keys.onPressed: event => pad.take(event)
            }
            Label { visible: !input.text; anchors.verticalCenter: parent.verticalCenter; x: 20; text: pad.what.hint || ""; font.pixelSize: 28; color: Theme.tertiary }
        }
        Column {
            x: 43; y: 194; spacing: 10
            Repeater {
                model: pad.lines.length
                Row {
                    id: row
                    required property int index
                    readonly property int at: index
                    spacing: 10
                    Repeater {
                        model: pad.lines[row.at].length
                        Rectangle {
                            id: cap
                            required property int index
                            readonly property var what: pad.lines[row.at][index] || ({text: "", wide: 1})
                            readonly property bool picked: pad.line === row.at && pad.key === index
                            width: 98 * what.wide - 10; height: 72; radius: 16
                            color: picked ? Theme.accent : what.act === "shift" && pad.shift ? Theme.stroke : Theme.raised
                            opacity: what.act === "done" && !pad.usable ? 0.5 : 1
                            Label { anchors.centerIn: parent; text: cap.what.text; font.pixelSize: 28; font.weight: Font.DemiBold; color: cap.picked ? Theme.accentText : Theme.text }
                            MouseArea { anchors.fill: parent; onClicked: { pad.line = row.at; pad.key = cap.index; pad.press(cap.what); } }
                        }
                    }
                }
            }
        }
    }
}
