pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

// one row of the sidebar: a folder, a disk with its room, a thing plugged in
Rectangle {
    id: p
    required property var place
    property bool current: false
    signal hit(bool newTab)
    signal menu()
    signal eject()
    signal fell(var paths, string dir, real x, real y)
    readonly property bool bar: place.used >= 0
    Layout.fillWidth: true
    implicitHeight: bar ? 42 : 29
    radius: Ui.radius
    color: current ? Ui.surface : area.containsMouse ? Ui.faint : "transparent"
    opacity: place.mounted ? 1 : 0.7
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
        onClicked: e => { if (e.button === Qt.RightButton) p.menu(); else p.hit(e.button === Qt.MiddleButton || (e.modifiers & Qt.ControlModifier) !== 0) }
    }
    Loader { anchors.fill: parent; active: p.place.mounted && p.place.path !== ""; sourceComponent: Catch { dir: p.place.path; onFell: (paths, dir, x, y) => p.fell(paths, dir, x, y) } }
    Glyph { id: glyph; x: 10; width: 18; y: 6; text: p.place.icon; color: p.current ? Ui.accent : Ui.subtext }
    Txt { anchors { left: glyph.right; leftMargin: 9; right: note.left; rightMargin: 6 } y: 5; text: p.place.label; color: p.current ? Ui.accent : Ui.text }
    Txt { id: note; anchors { right: out.visible ? out.left : parent.right; rightMargin: out.visible ? 4 : 10 } y: 6; text: p.place.note; color: Ui.subtext; font.pixelSize: 11 }
    Glyph {
        id: out
        visible: p.place.removable && p.place.mounted && p.place.device !== ""
        anchors { right: parent.right; rightMargin: 8 }
        y: 5; width: 18
        text: p.place.locks ? "\u{F033E}" : "\u{F01EA}"
        font.pixelSize: 14
        color: ejectArea.containsMouse ? Ui.accent : Ui.subtext
        MouseArea { id: ejectArea; anchors.fill: parent; anchors.margins: -4; hoverEnabled: true; onClicked: p.eject() }
        Tip { text: p.place.locks ? "Lock it: the passphrase opens it again" : "Eject: safe to unplug after it"; when: ejectArea.containsMouse }
    }
    Rectangle {
        visible: p.bar
        anchors { left: glyph.right; leftMargin: 9; right: parent.right; rightMargin: 10; bottom: parent.bottom; bottomMargin: 8 }
        height: 4; radius: 2
        color: p.current ? Ui.sunken : Ui.surface
        Rectangle { height: 4; radius: 2; width: parent.width * Math.min(1, Math.max(0, p.place.used)); color: p.place.used > 0.95 ? Ui.red : p.place.used > 0.85 ? Ui.yellow : Ui.accent }
    }
}
