// VoiceWidget.qml — o microfone da barra (serviço barch-voice): apagado em repouso, na cor de destaque pulsando
// enquanto ouve um comando (Super+B), fixo enquanto entende e pulsando devagar enquanto o Claude resolve, verde
// enquanto fala, vermelho pulsando durante o ditado (Super+D) e vermelho cortado quando falta algo (whisper.cpp,
// microfone). Nunca mostra texto: nem o que entendeu nem o ditado. Clique (qualquer botão) abre um painel com o
// idioma dos comandos (lista com filtro: todos os do whisper; fora do português tudo vai ao Claude) e o do ditado
// (o mesmo ou outro, na mesma lista). Nada na barra desliga o serviço. Estado no singleton Voice (voice/Voice.qml).

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Hyprland
import "../theme"

Item {
    id: root

    readonly property Item island: {
        let p = root.parent
        while (p && p.radius === undefined) p = p.parent
        return p || root
    }
    function glyph(cp) { return String.fromCodePoint(cp) }

    visible: Voice.running
    onVisibleChanged: if (!visible) Popups.hide(popup)

    // a lista de idiomas aberta no painel: o filtro precisa do teclado (shell.qml); langFor diz
    // de quem é a escolha: "voice" (o idioma em que escuta) ou "dictation" (o do Super+D)
    property bool chooseLang: false
    property string langFor: "voice"
    property string langFilter: ""
    readonly property bool wantsKeyboard: chooseLang && popup.visible
    readonly property var langList: {
        const q = langFilter.trim().toLowerCase()
        const all = langFor === "dictation"
            ? [{ code: "follow", name: "Same as the commands", native: Voice.languageLabel(Voice.language), voice: "-" }].concat(Voice.languages)
            : Voice.languages
        if (q === "") return all
        return all.filter(l => (l.name + " " + l.native + " " + l.code).toLowerCase().includes(q))
    }
    readonly property string currentLang: langFor === "dictation" ? Voice.dictationLanguage : Voice.language
    function pickLang(code) {
        if (langFor === "dictation") Voice.setDictationLanguage(code); else Voice.setLanguage(code)
        chooseLang = false; langFilter = ""; langField.text = ""
    }
    function openLangs(target) {
        chooseLang = !(chooseLang && langFor === target)
        langFor = target
        langFilter = ""; langField.text = ""
        if (chooseLang) langField.forceActiveFocus()
    }
    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight

    readonly property color tone: Voice.degraded ? Theme.red
                                : Voice.dictating ? Theme.red
                                : Voice.speaking ? Theme.good
                                : Voice.awake ? Theme.accent
                                : Theme.subtext

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 5
        Text {
            id: mic
            anchors.verticalCenter: parent.verticalCenter
            text: Voice.degraded ? root.glyph(0xF036D) : root.glyph(0xF036C)   // microphone_off / microphone
            color: root.tone
            font.family: Theme.iconFont
            font.pixelSize: Theme.fontSize + 2
            Behavior on color { ColorAnimation { duration: 150 } }
            SequentialAnimation on opacity {
                running: Voice.state === "hearing" || Voice.state === "thinking" || Voice.dictating; loops: Animation.Infinite
                NumberAnimation { to: Voice.state === "thinking" ? 0.55 : 0.25; duration: Voice.state === "thinking" ? 900 : 500 }
                NumberAnimation { to: 1; duration: Voice.state === "thinking" ? 900 : 500 }
                onRunningChanged: if (!running) mic.opacity = 1
            }
        }
    }
    MouseArea {
        anchors.fill: parent
        anchors.margins: -4
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: Popups.toggle(popup)
    }

    PopupWindow {
        id: popup
        PanelAnim { win: popup }
        Connections {
            target: popup
            function onVisibleChanged() { popup.visible ? Popups.opened(popup) : Popups.closed(popup) }
        }
        visible: false
        anchor.item: root.island
        anchor.rect.x: root.island.width - Theme.popupInset
        anchor.rect.y: root.island.height + Theme.popupGap
        anchor.rect.width: 1
        anchor.rect.height: 1
        anchor.edges: Edges.Top | Edges.Left
        anchor.gravity: Edges.Bottom | Edges.Left
        implicitWidth: 300
        implicitHeight: panel.implicitHeight + 28
        color: "transparent"

        HyprlandFocusGrab { windows: [popup]; active: popup.visible; onCleared: Popups.hide(popup) }
        onVisibleChanged: if (!visible) { root.chooseLang = false; root.langFilter = ""; langField.text = "" }

        Rectangle {
            anchors.fill: parent
            radius: Theme.popupRadius
            color: Theme.bg
            border.color: Theme.popupBorder
            border.width: Theme.popupBorderWidth

            ColumnLayout {
                id: panel
                anchors.fill: parent
                anchors.margins: 14
                spacing: 8

                RowLayout {
                    spacing: 10
                    Text {
                        text: mic.text
                        color: root.tone
                        font.family: Theme.iconFont; font.pixelSize: Theme.fontSize + 6
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Text {
                            text: "Voice"
                            color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSize; font.bold: true
                        }
                        Text {
                            text: Voice.label + (Voice.model ? "  ·  " + Voice.model.replace(/^ggml-|\.bin$/g, "") : "")
                            color: Theme.dim; font.family: Theme.font; font.pixelSize: Theme.fontSize - 2
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }
                // idioma: o atual num campo; clique abre a lista com filtro
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Text { text: "Commands (Super+B)"; color: Theme.dim; font.family: Theme.font; font.pixelSize: Theme.fontSize - 3 }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 32
                        radius: Theme.buttonRadius
                        color: langMouse.containsMouse ? Theme.hover : Theme.surface
                        border.width: 1
                        border.color: root.chooseLang && root.langFor === "voice" ? Theme.accent : "transparent"
                        RowLayout {
                            anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                            spacing: 8
                            Text { text: root.glyph(0xF05CA); color: Theme.dim; font.family: Theme.iconFont; font.pixelSize: Theme.fontSize }   // translate
                            Text {
                                text: Voice.languageLabel(Voice.language)
                                color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSize - 1
                                elide: Text.ElideRight; Layout.fillWidth: true
                            }
                            Text {
                                text: root.glyph(root.chooseLang && root.langFor === "voice" ? 0xF0143 : 0xF0140)   // chevron_up / chevron_down
                                color: Theme.dim; font.family: Theme.iconFont; font.pixelSize: Theme.fontSize
                            }
                        }
                        MouseArea {
                            id: langMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.openLangs("voice")
                        }
                    }
                    Text {
                        visible: text !== ""
                        text: Voice.downloading !== "" ? "downloading the voice " + Voice.downloading + "…"
                            : Voice.language !== "pt" && Voice.language !== "auto" && !Voice.voiceReady ? "no voice for this language: answers go to notifications"
                            : Voice.language === "auto" ? "Portuguese uses the command table, other languages go to Claude"
                            : Voice.language !== "pt" ? "every sentence goes to Claude (the command table is Portuguese)"
                            : ""
                        color: Voice.downloading !== "" || !Voice.voiceReady ? Theme.warn : Theme.dim
                        font.family: Theme.font; font.pixelSize: Theme.fontSize - 3
                        wrapMode: Text.Wrap; Layout.fillWidth: true
                    }

                    // idioma do ditado (Super+D): o mesmo da voz, ou um fixo; a mesma lista abaixo
                    Text { text: "Dictation (Super+D)"; color: Theme.dim; font.family: Theme.font; font.pixelSize: Theme.fontSize - 3; Layout.topMargin: 4 }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 32
                        radius: Theme.buttonRadius
                        color: dictMouse.containsMouse ? Theme.hover : Theme.surface
                        border.width: 1
                        border.color: root.chooseLang && root.langFor === "dictation" ? Theme.accent : "transparent"
                        RowLayout {
                            anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                            spacing: 8
                            Text { text: root.glyph(0xF036C); color: Voice.dictating ? Theme.red : Theme.dim; font.family: Theme.iconFont; font.pixelSize: Theme.fontSize }   // microphone
                            Text {
                                text: Voice.dictationLanguage === "follow"
                                    ? "Same as the commands · " + Voice.languageLabel(Voice.language)
                                    : Voice.languageLabel(Voice.dictationLanguage)
                                color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSize - 1
                                elide: Text.ElideRight; Layout.fillWidth: true
                            }
                            Text {
                                text: root.glyph(root.chooseLang && root.langFor === "dictation" ? 0xF0143 : 0xF0140)   // chevron_up / chevron_down
                                color: Theme.dim; font.family: Theme.iconFont; font.pixelSize: Theme.fontSize
                            }
                        }
                        MouseArea {
                            id: dictMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.openLangs("dictation")
                        }
                    }

                    ColumnLayout {
                        visible: root.chooseLang
                        Layout.fillWidth: true
                        spacing: 6
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 30
                            radius: Theme.buttonRadius
                            color: Theme.surface
                            border.width: 1
                            border.color: langField.activeFocus ? Theme.accent : "transparent"
                            RowLayout {
                                anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                                spacing: 8
                                Text { text: root.glyph(0xF0349); color: Theme.dim; font.family: Theme.iconFont; font.pixelSize: Theme.fontSize }   // magnify
                                TextInput {
                                    id: langField
                                    Layout.fillWidth: true
                                    color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSize - 1
                                    clip: true
                                    onTextChanged: root.langFilter = text
                                    Keys.onEscapePressed: { root.chooseLang = false; text = "" }
                                    Keys.onReturnPressed: if (root.langList.length > 0) root.pickLang(root.langList[0].code)
                                    Text {
                                        anchors.fill: parent; verticalAlignment: Text.AlignVCenter
                                        visible: langField.text === ""
                                        text: "Filter languages (" + Math.max(0, Voice.languages.length - 1) + ")"
                                        color: Theme.overlay; font.family: Theme.font; font.pixelSize: Theme.fontSize - 1
                                    }
                                }
                            }
                        }
                        ListView {
                            id: langView
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.min(contentHeight, 240)
                            clip: true
                            model: root.langList
                            boundsBehavior: Flickable.StopAtBounds
                            delegate: Rectangle {
                                id: langRow
                                required property var modelData
                                readonly property bool selected: root.currentLang === modelData.code
                                width: langView.width
                                implicitHeight: 30
                                radius: Theme.buttonRadius
                                color: rowMouse.containsMouse ? Theme.hover : "transparent"
                                RowLayout {
                                    anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                                    spacing: 8
                                    Text {
                                        text: langRow.modelData.code === "auto" ? "Automatic" : langRow.modelData.name
                                        color: langRow.selected ? Theme.accent : Theme.fg
                                        font.family: Theme.font; font.pixelSize: Theme.fontSize - 1; font.bold: langRow.selected
                                        elide: Text.ElideRight; Layout.fillWidth: true
                                    }
                                    Text {
                                        text: langRow.modelData.native
                                        color: Theme.dim; font.family: Theme.font; font.pixelSize: Theme.fontSize - 3
                                        elide: Text.ElideRight; Layout.maximumWidth: 110
                                    }
                                    Text {
                                        // sem voz do Piper: a resposta vira notificação
                                        visible: langRow.modelData.code !== "auto" && !langRow.modelData.voice
                                        text: root.glyph(0xF0581)   // volume_off
                                        color: Theme.overlay; font.family: Theme.iconFont; font.pixelSize: Theme.fontSize - 2
                                    }
                                }
                                MouseArea {
                                    id: rowMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.pickLang(langRow.modelData.code)
                                }
                            }
                        }
                    }
                }
                Text {
                    visible: !Voice.tts
                    text: "piper-tts not installed: answers go to notifications"
                    color: Theme.warn; font.family: Theme.font; font.pixelSize: Theme.fontSize - 3
                    wrapMode: Text.Wrap; Layout.fillWidth: true
                }
            }
        }
    }
}
