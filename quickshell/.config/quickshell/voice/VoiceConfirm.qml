// VoiceConfirm.qml — a janela de confirmação dos comandos de voz: o que o daemon não faz sem um sim (fechar janelas,
// desligar, sair da VPN, um agente que vai apagar algo). Mostra o que vai acontecer, com Cancel selecionado: a
// pergunta pode chegar enquanto se digita outra coisa, e um Enter perdido não pode confirmar. Setas ou Tab trocam,
// Enter escolhe, Esc cancela; some sozinha quando o prazo do daemon acaba (confirm_s).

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

    readonly property var question: Voice.running ? Voice.question : null
    property bool yes: false                 // the selected button
    onQuestionChanged: {
        root.yes = false
        if (question) {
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
        WlrLayershell.namespace: "barch-voice-confirm"
        WlrLayershell.keyboardFocus: win.visible ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

        Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.35) }

        FocusScope {
            id: keys
            anchors.fill: parent
            focus: true
            Keys.onPressed: event => {
                event.accepted = true
                if (event.key === Qt.Key_Escape) Voice.answer(false)
                else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) Voice.answer(root.yes)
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

                ColumnLayout {
                    id: col
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 22 }
                    spacing: 10

                    RowLayout {
                        spacing: 12
                        Text { text: String.fromCodePoint(0xF036C); color: Theme.accent; font.family: Theme.iconFont; font.pixelSize: 22 }   // microphone
                        Text {
                            text: "Confirm voice command"
                            color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fontSize + 2; font.bold: true
                            Layout.fillWidth: true
                        }
                    }
                    Text {
                        text: root.question ? root.question.text : ""
                        textFormat: Text.PlainText
                        color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fontSize
                        wrapMode: Text.Wrap
                        maximumLineCount: 12; elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    RowLayout {
                        Layout.topMargin: 6
                        Layout.alignment: Qt.AlignRight
                        spacing: 8
                        DialogButton { label: "Cancel"; primary: !root.yes; onClicked: Voice.answer(false) }
                        DialogButton { label: "Confirm"; primary: root.yes; onClicked: Voice.answer(true) }
                    }
                }
            }
        }
    }
}
