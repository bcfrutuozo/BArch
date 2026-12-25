// LockChip.qml — a small widget of the lock screen: an icon and a word, and a window with the rest while the mouse is over it.
// One window at a time (host.openChip), and it stays while the mouse goes from the widget to it. The keyboard is always
// the password's; only the music's buttons take a click.

import QtQuick

Rectangle {
    id: chip
    required property var ctl
    required property var host              // LockScreen: { openChip }
    property color tint: ctl.accent
    required property string icon
    property string label: ""
    property bool more: true                // there is something to open
    property bool dot: false
    property bool up: false                 // the window opens above it
    required property real middle           // of the screen, in this item's coordinates: every window opens there
    readonly property bool open: host.openChip === chip && more && visible && !ctl.resting && !ctl.unlocking
    readonly property bool hovered: hover.hovered || popupHover.hovered
    onHoveredChanged: {
        if (hover.hovered) host.openChip = chip
        else if (!hovered) closeTimer.restart()
    }
    Timer { id: closeTimer; interval: 250; onTriggered: if (!chip.hovered && chip.host.openChip === chip) chip.host.openChip = null }
    default property alias content: inside.data

    implicitWidth: row.implicitWidth + 34
    implicitHeight: 42
    radius: height / 2
    color: open ? Qt.tint(ctl.ground, Qt.alpha(ctl.code, 0.22)) : ctl.ground
    border.width: 1
    border.color: Qt.alpha(open ? ctl.accent : ctl.code, open ? 0.9 : 0.5)
    Behavior on color { ColorAnimation { duration: 120 } }
    Behavior on border.color { ColorAnimation { duration: 120 } }
    HoverHandler { id: hover; cursorShape: Qt.ArrowCursor }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 9
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: chip.icon
            color: chip.tint; font.family: chip.ctl.iconFont; font.pixelSize: 19
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: chip.label !== ""
            text: chip.label
            width: Math.min(implicitWidth, 190); elide: Text.ElideRight; textFormat: Text.PlainText
            color: chip.ctl.fg; font.family: chip.ctl.font; font.pixelSize: 16
        }
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            visible: chip.dot
            width: 7; height: 7; radius: 4
            color: chip.ctl.accent
        }
    }

    Rectangle {
        id: popup
        x: Math.round(chip.middle - width / 2)
        property real gap: chip.open ? 12 : 4
        y: chip.up ? -height - gap : chip.height + gap
        z: 10
        width: inside.childrenRect.width + 40
        height: inside.childrenRect.height + 36
        radius: 16
        color: Qt.tint(chip.ctl.ground, Qt.alpha(chip.ctl.code, chip.ctl.dark ? 0.12 : 0.08))
        border.width: 1
        border.color: Qt.alpha(chip.ctl.code, 0.6)
        opacity: chip.open ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 140 } }
        HoverHandler { id: popupHover; enabled: chip.open; cursorShape: Qt.ArrowCursor }
        Behavior on gap { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        Item { id: inside; x: 20; y: 18; width: childrenRect.width; height: childrenRect.height }
    }
}
