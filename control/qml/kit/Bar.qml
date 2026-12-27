pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import BArch.Ui

ScrollBar {
    id: bar
    minimumSize: 0.06
    padding: 2
    contentItem: Rectangle {
        implicitWidth: 6; implicitHeight: 6; radius: 3
        color: bar.pressed ? Ui.accent : Ui.overlay
        opacity: bar.size < 1 ? (bar.hovered || bar.pressed ? 0.9 : 0.45) : 0
    }
    background: null
}
