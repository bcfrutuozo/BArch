pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui

// a square button of the bars: only its glyph
Rectangle {
    id: tool
    property string icon
    property string hint
    property bool on: false
    property bool off: false
    signal hit()
    implicitWidth: 32; implicitHeight: 30
    radius: Ui.radius
    color: on ? Ui.surface : area.containsMouse && !off ? Ui.faint : "transparent"
    Behavior on color { ColorAnimation { duration: Ui.quick } }
    Glyph { anchors.centerIn: parent; text: tool.icon; color: tool.on ? Ui.accent : Ui.text; opacity: tool.off ? 0.35 : 1 }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: if (!tool.off) tool.hit() }
    Tip { text: tool.hint; when: area.containsMouse }
}
