import QtQuick
import "tsuki" as Tsuki

// The settings as one list, with its sections on the right. Left and right change
// a value, Select opens it, and L1 and R1 go from section to section.
FocusScope {
    id: page
    required property var model // a SettingsRows
    required property var sheet
    required property var keypad
    readonly property alias view: list
    property var byKey: ({})
    property var sections: []
    property int section: 0
    readonly property var row: byKey[keys.count && list.currentIndex >= 0 && list.currentIndex < keys.count ? keys.get(list.currentIndex).key : ""] || null
    readonly property bool resettable: !!row && list.activeFocus && model.apart(row)
    signal leftTop

    ListModel { id: keys }
    readonly property var rows: model.rows
    onRowsChanged: sync()
    function sync() { // keeps the rows that stay, so focus and scrolling do too
        const to = {}, names = [];
        for (const row of rows) { to[row.key] = row; if (row.kind === "head") names.push(row.label); }
        byKey = to;
        for (let i = keys.count - 1; i >= 0; --i) if (!to[keys.get(i).key]) keys.remove(i);
        for (let i = 0; i < rows.length; ++i) {
            if (i < keys.count && keys.get(i).key === rows[i].key) continue;
            let at = i;
            while (at < keys.count && keys.get(at).key !== rows[i].key) ++at;
            if (at < keys.count) keys.move(at, i, 1); else keys.insert(i, {key: rows[i].key});
        }
        if (JSON.stringify(names) !== JSON.stringify(sections)) sections = names;
        if (list.currentIndex < 0 || !usable(list.currentIndex)) step(1);
        locate();
    }
    function open() { list.currentIndex = -1; step(1); list.positionViewAtBeginning(); }
    function usable(i) { const row = rows[i]; return !!row && row.kind !== "head" && row.kind !== "sub"; }
    function step(by) {
        for (let i = list.currentIndex + by; i >= 0 && i < rows.length; i += by) if (usable(i)) { list.currentIndex = i; return true; }
        return false;
    }
    function locate() { let at = -1; for (let i = 0; i <= list.currentIndex && i < rows.length; ++i) if (rows[i].kind === "head") ++at; section = Math.max(0, at); }
    function goTo(index) {
        const head = rows.findIndex(row => row.kind === "head" && row.label === sections[Math.max(0, Math.min(sections.length - 1, index))]);
        list.currentIndex = head; step(1);
        list.positionViewAtIndex(head, ListView.Beginning);
    }
    function change(row, by) { // left or right
        if (!row || row.off) return;
        if (row.kind === "flag") { if (row.value !== by > 0 || row.mixed) row.set(by > 0); }
        else if (row.kind === "pick") {
            const at = row.list.findIndex(one => one[0] === row.value), to = at < 0 ? 0 : Math.max(0, Math.min(row.list.length - 1, at + by));
            if (to !== at) row.set(row.list[to][0]);
        } else if (row.kind === "number") {
            const free = "automatic" in row;
            if (free && row.value === row.automatic) { if (by > 0) row.set(Math.min(row.to, Math.ceil(row.start / row.step) * row.step)); return; }
            const to = (by > 0 ? Math.floor(row.value / row.step) + 1 : Math.ceil(row.value / row.step) - 1) * row.step;
            if (free && to < Math.max(row.from, row.step)) row.set(row.automatic);
            else row.set(Math.max(row.from, Math.min(row.to, to)));
        }
    }
    function press(row) {
        if (!row || row.off) return;
        if (row.kind === "flag") row.set(!row.value);
        else if (row.kind === "action" || row.kind === "away") row.run();
        else if (row.kind === "pick") {
            const rows = row.list.map(one => ({label: one[1], on: one[0] === row.value, run: () => row.set(one[0])}));
            if (row.custom) rows.push({label: qsTr("Other..."), run: () => keypad.ask(row.custom)});
            sheet.show({title: row.label, rows: rows, row: Math.max(0, row.list.findIndex(one => one[0] === row.value))});
        } else if (row.kind === "number") {
            const unit = row.unit || 1, take = text => Math.round(Number(text) * unit);
            keypad.ask({title: row.title || row.label, hint: String((row.value || row.start || 0) / unit), left: unit > 1 ? "." : "",
                valid: text => /^\d+(\.\d+)?$/.test(text) && take(text) >= row.from && take(text) <= row.to, then: text => row.set(take(text))});
        }
    }
    readonly property string hint: !row ? "" : row.off ? "" : row.kind === "flag" ? (row.value ? qsTr("Turn off") : qsTr("Turn on")) : row.kind === "pick" ? qsTr("Choose") : row.kind === "number" ? qsTr("Type a number") : row.kind === "away" ? row.away : row.kind === "text" ? "" : qsTr("Select")

    ListView { // sections
        id: side
        visible: page.sections.length > 1 && page.width >= 1450 // the rows need the room
        x: parent.width - width - 24; y: 24; width: visible ? 330 : 0; height: parent.height - 48
        model: page.sections
        interactive: contentHeight > height
        clip: true
        currentIndex: page.section
        highlightMoveDuration: Theme.normal
        delegate: Item {
            id: entry
            required property int index
            required property string modelData
            readonly property bool here: page.section === index
            width: side.width; height: 54
            Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 5; height: 26; radius: 3; color: Theme.accent; opacity: entry.here ? 1 : 0; Behavior on opacity { NumberAnimation { duration: Theme.fast } } }
            Label { x: 24; width: parent.width - 32; anchors.verticalCenter: parent.verticalCenter; text: entry.modelData; font.weight: entry.here ? Font.DemiBold : Font.Normal; color: entry.here ? Theme.text : Theme.secondary }
            MouseArea { anchors.fill: parent; onClicked: { page.goTo(entry.index); list.forceActiveFocus(); } }
        }
    }
    ListView {
        id: list
        objectName: "settingsList"
        readonly property Item ringItem: currentItem?.card ?? null
        readonly property string hint: page.hint
        focus: true
        anchors { left: parent.left; right: side.left; rightMargin: 24; top: parent.top; bottom: foot.top }
        clip: true
        model: keys
        keyNavigationEnabled: false
        highlightRangeMode: ListView.ApplyRange
        preferredHighlightBegin: 130; preferredHighlightEnd: Math.max(131, height - 130)
        highlightMoveDuration: Theme.normal
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: 400
        onCurrentIndexChanged: page.locate()
        function keep() { if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain); }
        onHeightChanged: Qt.callLater(keep) // the interface size or the window changed
        footer: Item { width: 1; height: 24 }
        Keys.onPressed: event => {
            const once = !event.isAutoRepeat;
            switch (event.key) {
            case Qt.Key_Up: if (!page.step(-1) && once) page.leftTop(); break;
            case Qt.Key_Down: page.step(1); break;
            case Qt.Key_Left: page.change(page.row, -1); break;
            case Qt.Key_Right: page.change(page.row, 1); break;
            case Qt.Key_PageUp: page.goTo(page.section - 1); break;
            case Qt.Key_PageDown: page.goTo(page.section + 1); break;
            case Qt.Key_Home: page.goTo(0); break;
            case Qt.Key_Return: case Qt.Key_Enter: case Qt.Key_Space: if (once) page.press(page.row); break;
            case Qt.Key_Menu: if (once && page.resettable) page.model.reset(page.row); break;
            default: return;
            }
            event.accepted = true;
        }
        delegate: Item {
            id: line
            required property int index
            required property string key
            property var row: ({kind: "", label: ""})
            readonly property var fresh: page.byKey[key]
            onFreshChanged: if (fresh) row = fresh // a row on its way out keeps its last look
            readonly property bool heading: row.kind === "head" || row.kind === "sub"
            readonly property Item card: back
            readonly property bool current: ListView.isCurrentItem && list.activeFocus
            readonly property string status: row.trouble || page.model.status(row)
            width: list.width; height: row.kind === "head" ? 92 : row.kind === "sub" ? 64 : Math.max(status ? 92 : 76, names.height + 34)
            Label { visible: line.heading; x: 32; anchors.bottom: parent.bottom; anchors.bottomMargin: 14; text: line.row.label; font.family: line.row.kind === "head" ? Theme.display : Theme.body; font.pixelSize: line.row.kind === "head" ? 28 : 24; font.weight: Font.DemiBold; color: line.row.kind === "head" ? Theme.text : Theme.secondary }
            Rectangle {
                id: back
                visible: !line.heading
                x: 8; y: 3; width: parent.width - 16; height: parent.height - 6; radius: 19
                color: line.current ? Theme.raised : "transparent"
                MouseArea {
                    anchors.fill: parent
                    onClicked: { list.currentIndex = line.index; list.forceActiveFocus(); if (["flag", "action", "away"].includes(line.row.kind)) page.press(line.row); }
                }
                Column {
                    id: names
                    x: 24; anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - control.width - 72
                    opacity: line.row.off ? 0.5 : 1
                    Label { width: parent.width; text: line.row.label; font.pixelSize: 25 }
                    Label { visible: !!text; width: parent.width; text: line.status; font.pixelSize: 19; wrapMode: Text.Wrap; color: line.row.trouble ? Theme.attention : page.model.apart(line.row) ? Theme.accent : Theme.secondary }
                }
                Row {
                    id: control
                    anchors { right: parent.right; rightMargin: 24; verticalCenter: parent.verticalCenter }
                    spacing: 4
                    component Arrow: Item {
                        property int by
                        visible: !line.row.off && (line.row.kind === "pick" || line.row.kind === "number")
                        width: 48; height: 56; opacity: line.current ? 1 : 0.35
                        Icon { anchors.centerIn: parent; size: 22; source: "art/chevron.svg"; color: Theme.accent; rotation: parent.by < 0 ? 0 : 180 }
                        MouseArea { anchors.fill: parent; onClicked: { list.currentIndex = line.index; list.forceActiveFocus(); page.change(line.row, parent.by); } }
                    }
                    Label { // with a controller, the hint at the bottom says this. With a keyboard too, if there is little room
                        visible: (Tsuki.LauncherNavigation.pointer || Tsuki.LauncherNavigation.inputMethod !== "controller" && list.width >= 1200) && (!!line.row.say || ("fallback" in line.row && line.current)) && page.model.apart(line.row)
                        anchors.verticalCenter: parent.verticalCenter
                        rightPadding: 24
                        text: page.model.resetText(line.row); font.pixelSize: 21; font.weight: Font.DemiBold; color: Theme.accent
                        MouseArea { anchors.fill: parent; onClicked: page.model.reset(line.row) }
                    }
                    Arrow { by: -1 }
                    Label {
                        visible: line.row.kind !== "flag" || !!line.row.off
                        anchors.verticalCenter: parent.verticalCenter
                        width: line.row.kind === "pick" || line.row.kind === "number" ? line.row.off ? 372 : Math.min(320, list.width / 3.5) : line.row.kind === "away" ? Math.min(implicitWidth, list.width / 3) : implicitWidth
                        horizontalAlignment: line.row.off ? Text.AlignRight : Text.AlignHCenter
                        text: line.row.off || line.row.text || ""; font.weight: Font.DemiBold; color: line.row.off || line.row.kind === "text" ? Theme.tertiary : Theme.text
                        MouseArea { anchors.fill: parent; onClicked: { list.currentIndex = line.index; list.forceActiveFocus(); page.press(line.row); } }
                    }
                    Arrow { by: 1 }
                    Label { visible: line.row.kind === "away"; anchors.verticalCenter: parent.verticalCenter; leftPadding: 20; rightPadding: 4; text: line.row.away || ""; font.pixelSize: 21; font.weight: Font.DemiBold; color: Theme.accent }
                    Toggle { visible: line.row.kind === "flag" && !line.row.off; on: line.row.value === true }
                    Icon { visible: (line.row.kind === "action" || line.row.kind === "away") && !line.row.off; anchors.verticalCenter: parent.verticalCenter; size: 22; source: "art/chevron.svg"; rotation: 180; color: Theme.secondary }
                }
            }
        }
    }
    Item { // what the focused row does
        id: foot
        anchors { left: list.left; right: list.right; bottom: parent.bottom }
        readonly property int lines: width >= 1300 ? 2 : width >= 1000 ? 3 : 4
        height: 40 + lines * 26
        Rectangle { x: 32; width: parent.width - 64; height: 1; color: Theme.stroke }
        Label {
            x: 32; y: 16; width: parent.width - 64
            text: [page.row?.help, page.model.elsewhere(page.row)].filter(part => part).join(" ")
            font.pixelSize: 21; color: Theme.secondary; wrapMode: Text.Wrap; maximumLineCount: foot.lines
        }
    }
}
