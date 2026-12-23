// SideWindow.qml — where the World of Warcraft panels sit: the bottom of the side monitor, never with the keyboard.
pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Wayland

PanelWindow {
    color: "transparent"
    anchors.bottom: true
    margins.bottom: 60
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.layer: WlrLayer.Top
    WlrLayershell.namespace: "qs-wow"
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
    implicitWidth: 640
}
