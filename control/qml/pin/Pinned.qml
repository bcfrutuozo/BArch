pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui
import BArch.Kit

// one picture over the other windows (rules.lua floats and pins the class): drag it, the wheel changes its size, Ctrl+wheel how much it shows
Window {
    id: win
    property alias path: picture.path
    property real part: 1          // of its own size
    property real solid: 1
    readonly property size whole: Qt.size(picture.size_.width / Screen.devicePixelRatio, picture.size_.height / Screen.devicePixelRatio)
    title: "BArch Pin"
    visible: true
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint
    function sized(p) {
        if (whole.width <= 0) return
        const least = Math.max(80 / whole.width, 40 / whole.height), most = Math.min(Screen.width / whole.width, Screen.height / whole.height)
        part = Math.max(Math.min(least, most), Math.min(most, p))
        width = Math.round(whole.width * part); height = Math.round(whole.height * part)
    }
    // at its own size, unless it would take more than a third of the screen
    function fit() { sized(Math.min(1, Screen.width / 3 / whole.width, Screen.height / 2 / whole.height)) }
    Component.onCompleted: fit()

    Shortcut { sequences: ["Escape", "Delete"]; onActivated: win.close() }
    Shortcut { sequences: ["Ctrl+C"]; onActivated: picture.copy() }
    Picture { id: picture; anchors.fill: parent; opacity: win.solid }
    Txt { anchors.centerIn: parent; visible: picture.size_.width <= 0; text: "This picture could not be opened" }
    Rectangle { anchors.fill: parent; color: "transparent"; border.width: 1; border.color: over.hovered ? Ui.accent : Ui.surface }
    HoverHandler { id: over }
    DragHandler { target: null; onActiveChanged: if (active) win.startSystemMove() }
    TapHandler { acceptedButtons: Qt.MiddleButton; onTapped: win.close() }
    TapHandler { onDoubleTapped: win.sized(Math.abs(win.part - 1) < 0.01 ? 0.5 : 1) }
    WheelHandler { acceptedModifiers: Qt.NoModifier; onWheel: e => win.sized(win.part * (e.angleDelta.y > 0 ? 1.1 : 1 / 1.1)) }
    WheelHandler { acceptedModifiers: Qt.ControlModifier; onWheel: e => win.solid = Math.max(0.2, Math.min(1, win.solid + (e.angleDelta.y > 0 ? 0.1 : -0.1))) }
    Rectangle {
        visible: over.hovered && win.width > 90
        anchors { right: parent.right; top: parent.top; margins: 4 }
        width: tools.width; height: tools.height; radius: Ui.radius
        color: Ui.raised
        Row {
            id: tools
            Tool { icon: "\u{F018F}"; hint: "Copy (Ctrl+C)"; onHit: picture.copy() }
            Tool { icon: "\u{F0156}"; hint: "Close (Esc, or the middle button)"; onHit: win.close() }
        }
    }
}
