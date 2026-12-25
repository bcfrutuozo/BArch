// SessionAsk.qml — "Restore session?" in the middle of the screen after login (Session.asking), in place of a
// notification: no sound, nothing left in the history. Restore is the selected button; arrows or Tab change it,
// Enter chooses, Esc or a click outside is Not now. It waits for an answer.

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Hyprland
import Quickshell.Wayland
import "../theme"
import "../polkit"

Scope {
    id: root

    readonly property bool asking: Session.asking
    property bool yes: true                  // the selected button
    onAskingChanged: {
        if (asking) {
            root.yes = true
            const m = Hyprland.focusedMonitor
            win.screen = Quickshell.screens.find(s => m && s.name === m.name) || Quickshell.screens[0]
            win.visible = true
            keys.forceActiveFocus()
        } else win.visible = false
    }

    PanelWindow {
        id: win
        visible: false
        color: "transparent"
        anchors { top: true; bottom: true; left: true; right: true }
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.layer: WlrLayer.Overlay
        WlrLayershell.namespace: "barch-session-ask"
        WlrLayershell.keyboardFocus: win.visible ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

        Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.35) }
        MouseArea { anchors.fill: parent; onClicked: Session.answer(false) }

        FocusScope {
            id: keys
            anchors.fill: parent
            focus: true
            Keys.onPressed: event => {
                event.accepted = true
                if (event.isAutoRepeat) return          // the Enter that unlocked the screen, still held
                if (event.key === Qt.Key_Escape) Session.answer(false)
                else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) Session.answer(root.yes)
                else if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) root.yes = !root.yes
                else if (event.key === Qt.Key_Left) root.yes = false
                else if (event.key === Qt.Key_Right) root.yes = true
            }

            Rectangle {
                width: 460
                height: col.implicitHeight + 44
                anchors.centerIn: parent
                radius: Theme.popupRadius
                color: Theme.bg
                border.color: Theme.popupBorder
                border.width: Theme.popupBorderWidth
                MouseArea { anchors.fill: parent }          // a click on the card is not one outside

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
                        DialogButton { label: "Not now"; primary: !root.yes; onClicked: Session.answer(false) }
                        DialogButton { label: "Restore"; primary: root.yes; onClicked: Session.answer(true) }
                    }
                }
            }
        }
    }
}
