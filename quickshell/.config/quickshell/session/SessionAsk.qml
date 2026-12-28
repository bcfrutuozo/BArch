// SessionAsk.qml — "Restore session?" after login (Session.asking): a card under the bar, on the main monitor, in
// place of a notification: no sound, nothing left in the history. It waits for a click and stops nothing meanwhile: it
// never takes the keyboard, covers only its own size and stays under a fullscreen window. It once filled the focused
// monitor and held every key; that monitor was switched off, and the whole desktop seemed dead (2026-12-28).

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import "../theme"
import "../polkit"

Scope {
    PanelWindow {
        visible: Session.asking
        screen: Quickshell.screens.find(s => s.name === "DP-1") || Quickshell.screens[0]     // where the bar is
        color: "transparent"
        anchors.top: true                        // only the top: centered across
        margins.top: Theme.gap + Theme.islandHeight + Theme.popupGap
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.layer: WlrLayer.Top
        WlrLayershell.namespace: "barch-session-ask"
        WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
        implicitWidth: 460
        implicitHeight: col.implicitHeight + 44

        Rectangle {
            anchors.fill: parent
            radius: Theme.popupRadius
            color: Theme.bg
            border.color: Theme.popupBorder
            border.width: Theme.popupBorderWidth

            ColumnLayout {
                id: col
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 22 }
                spacing: 10

                RowLayout {
                    spacing: 12
                    Text { text: String.fromCodePoint(0xF099B); color: Theme.accent; font.family: Theme.iconFont; font.pixelSize: 22 }   // restore
                    Text {
                        text: "Restore session?"
                        color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fontSize + 2; font.bold: true
                        Layout.fillWidth: true
                    }
                }
                Text {
                    text: Session.savedApps
                    textFormat: Text.PlainText
                    color: Theme.subtext; font.family: Theme.font; font.pixelSize: Theme.fontSize
                    wrapMode: Text.Wrap
                    maximumLineCount: 6; elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                RowLayout {
                    Layout.topMargin: 6
                    Layout.alignment: Qt.AlignRight
                    spacing: 8
                    DialogButton { label: "Not now"; onClicked: Session.answer(false) }
                    DialogButton { label: "Restore"; primary: true; onClicked: Session.answer(true) }
                }
            }
        }
    }
}
