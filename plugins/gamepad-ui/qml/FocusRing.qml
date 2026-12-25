import QtQuick

// The ring around what has focus. It glides to the next control, as in the fork
// (focusRing in its main.qml). Controls take part by having a ringItem.
Rectangle {
    id: ring
    required property Item holder // the item with focus
    property bool on: true
    readonly property Item target: on && holder && holder.ringItem ? holder.ringItem : null
    property bool inView: false
    property bool gliding: false
    visible: !!target && target.visible && inView
    color: "transparent"
    radius: (target?.radius ?? 8) + 4
    border.width: 3; border.color: Theme.accent
    component Glide: NumberAnimation { duration: Theme.fast; easing.type: Easing.OutCubic }
    Behavior on x { enabled: ring.gliding; Glide {} }
    Behavior on y { enabled: ring.gliding; Glide {} }
    Behavior on width { enabled: ring.gliding; Glide {} }
    Behavior on height { enabled: ring.gliding; Glide {} }
    Rectangle {
        anchors.fill: parent; anchors.margins: -6
        radius: parent.radius + 6
        color: "transparent"; border.width: 6; border.color: Theme.glow
    }
    function follow() {
        if (!target) { inView = false; return; }
        const from = target.mapToItem(parent, 0, 0), to = target.mapToItem(parent, target.width, target.height);
        let left = from.x - 4, top = from.y - 4, right = to.x + 4, bottom = to.y + 4;
        for (let item = target.parent; item; item = item.parent) { // a list that scrolls cuts it off
            if (!item.clip) continue;
            const a = item.mapToItem(parent, 0, 0), b = item.mapToItem(parent, item.width, item.height);
            left = Math.max(left, a.x); top = Math.max(top, a.y); right = Math.min(right, b.x); bottom = Math.min(bottom, b.y);
        }
        inView = right - left > 8 && bottom - top > 8;
        x = left; y = top; width = right - left; height = bottom - top;
    }
    onTargetChanged: {
        gliding = visible && !!target; // it doesn't fly in from an old place
        if (gliding) stop.restart();
        follow();
    }
    Timer { id: stop; interval: Theme.fast * 2; onTriggered: ring.gliding = false }
    Timer { interval: 16; repeat: true; running: !!ring.target; onTriggered: ring.follow() }
}
