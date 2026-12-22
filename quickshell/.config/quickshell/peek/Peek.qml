// Peek.qml: Super tapped twice (conf/peek.lua) or `barch peek on` brings the bar in front of
// everything, a fullscreen game included, and takes the focus from the window below. The bar follows
// `shown` with its layer (shell.qml); this file is the rest: an invisible window over each monitor that
// holds the keyboard and waits for a click. That click only gives the focus back (the game never
// receives it); moving the mouse over the game does not. Going to another workspace or opening a
// window also ends it, or the new window could not be typed in.

pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import Quickshell.Wayland
import "../screens"

Scope {
    id: root

    property bool shown: false
    required property var barScreens        // names of the monitors that have a bar
    required property int barHeight         // the strip left to it, so its icons take the clicks

    IpcHandler {
        target: "peek"
        function status(): string { return JSON.stringify({ ok: true, peek: root.shown }) }
        function set(on: bool): string { root.shown = on; return this.status() }
    }

    Connections {
        target: Hyprland
        enabled: root.shown
        function onRawEvent(event) {
            if (event.name === "workspace" || event.name === "openwindow") root.shown = false
        }
    }

    // The model is Screens.names, never Quickshell.screens: see screens/Screens.qml
    Variants {
        model: Screens.names

        PanelWindow {
            id: win
            required property string modelData
            readonly property bool hasBar: root.barScreens.includes(modelData)

            screen: Screens.byName(modelData)
            visible: root.shown
            color: "transparent"
            anchors { top: true; bottom: true; left: true; right: true }
            margins.top: hasBar ? root.barHeight : 0
            exclusionMode: ExclusionMode.Ignore
            WlrLayershell.layer: WlrLayer.Overlay
            WlrLayershell.namespace: "qs-peek"
            WlrLayershell.keyboardFocus: hasBar ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
                onClicked: root.shown = false
            }
        }
    }
}
