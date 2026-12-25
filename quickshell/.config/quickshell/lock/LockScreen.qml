// LockScreen.qml — o conteúdo de um monitor da tela de bloqueio: relógio de cifra (CipherClock.qml) sobre
// quase preto, que se desfaz no wallpaper (já desfocado) ao desbloquear, e o protetor de tela; data + clima, campo de senha, notificações enquanto fora, música tocando e usuário.
// Usado pelo WlSessionLockSurface (um por monitor) e pela janela de pré-visualização.
// Todo o estado (senha digitada, PAM, tema, dados) fica em `ctl`, o Lock.qml (shell.qml e
// preview.qml), para os monitores compartilharem o que foi digitado.

import QtQuick
import QtQuick.Effects
import Quickshell.Widgets

Item {
    id: screenRoot
    required property var ctl              // o Lock.qml que controla esta tela
    required property string screenName    // nome do monitor (DP-1, ...)
    readonly property bool primary: screenName === ctl.mainScreen
    property bool shown: false
    property var openChip: null            // o widget com a janela aberta (LockChip)
    Component.onCompleted: { shown = true; input.forceActiveFocus() }
    // tudo (papel de parede e conteúdo) aparece num fade só, quando a imagem já está pronta;
    // "pronta" inclui erro, para a tela nunca ficar sem o campo de senha por causa de um arquivo
    readonly property bool ready: shown && wall.status !== Image.Loading

    // ---- wallpaper (já desfocado) ----
    // <paleta>/<cena>/primary-lock.png / secondary-lock.png: 960x540 já com blur (tools/make_wallpapers.py);
    // a cena vem do wallpaper.json do bar (ctl.scene) e a paleta do theme.json (ctl.palette). Sem a pasta
    // da paleta, a padrão do lado (ctl.fallbackPalette); sem a versão lock, a imagem grande. Decodificam em poucos ms, síncronas, então o primeiro frame da
    // superfície já sai com o papel de parede; desfocar o PNG 4K aqui custava ~100 ms e entrava com um
    // pulo. Sem a versão lock (instalação antiga), cai para a imagem grande.
    Image {
        id: wall
        property int attempt: 0            // 0: paleta em uso · 1: paleta padrão · 2: paleta padrão, imagem grande
        readonly property string name: screenRoot.primary ? "primary" : "secondary"
        anchors.fill: parent
        source: "file://" + ctl.home + "/Pictures/Wallpapers/" + (attempt === 0 ? ctl.palette : ctl.fallbackPalette) + "/"
                + ctl.scene + "/" + name + (attempt === 2 ? "" : "-lock") + ".png"
        fillMode: Image.PreserveAspectCrop
        cache: false
        smooth: true
        opacity: screenRoot.ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 350; easing.type: Easing.OutCubic } }
        onStatusChanged: if (status === Image.Error && attempt < 2) { console.warn("lock: wallpaper missing:", source); attempt++ }
        Connections {
            target: ctl
            function onSceneChanged() { wall.attempt = 0 }
            function onPaletteChanged() { wall.attempt = 0 }
        }
    }

    // ---- fundo e relógio de cifra ----
    property bool bad: false                // senha errada: os dígitos em vermelho por um instante
    Timer { id: badTimer; interval: 1600; onTriggered: screenRoot.bad = false }
    Connections {
        target: ctl
        function onShake() { screenRoot.bad = true; badTimer.restart() }
        function onUnlockingChanged() { if (ctl.unlocking) leave.restart() }
    }
    Rectangle {
        anchors.fill: parent
        color: ctl.ground
        opacity: 1 - Math.max(0, cipher.leaving * 1.6 - 0.6)
    }
    CipherClock {
        id: cipher
        anchors.fill: parent
        transform: Translate { x: field.anchors.horizontalCenterOffset }
        now: ctl.now
        lit: screenRoot.bad ? ctl.failColor : ctl.unlocking ? ctl.okColor : ctl.accent
        Behavior on lit { ColorAnimation { duration: 180 } }
        code: ctl.code
        opacity: saverPage.opacity > 0 ? 1 - saverPage.opacity : 1
        visible: !failed && opacity > 0
        NumberAnimation { id: leave; target: cipher; property: "leaving"; from: 0; to: 1; duration: 480 }
    }

    // o cursor só aparece enquanto o mouse se mexe (ou está num widget); clique devolve o foco ao campo; mexer acorda do protetor
    MouseArea {
        id: mouseArea
        anchors.fill: parent
        property bool pointer: false
        Timer { id: pointerTimer; interval: 3000; onTriggered: mouseArea.pointer = false }
        cursorShape: pointer && !ctl.resting ? Qt.ArrowCursor : Qt.BlankCursor
        hoverEnabled: true
        property point last: Qt.point(-1, -1)
        onPositionChanged: mouse => {
            // o primeiro evento é só o cursor já estar ali quando a tela aparece
            if (last.x >= 0 && Math.abs(mouse.x - last.x) + Math.abs(mouse.y - last.y) > 3) { ctl.activity(); pointer = true; pointerTimer.restart() }
            if (last.x < 0 || !ctl.resting) last = Qt.point(mouse.x, mouse.y)
        }
        onClicked: { ctl.activity(); input.forceActiveFocus() }
    }

    Item {
        id: content
        anchors.fill: parent
        opacity: screenRoot.ready && !ctl.unlocking && !ctl.resting ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: ctl.unlocking ? 200 : 350; easing.type: Easing.OutCubic } }

        // ---- relógio simples, só se o de cifra não puder ser desenhado ----
        Text {
            visible: cipher.failed
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: -150
            text: Qt.formatTime(ctl.now, "HH:mm")
            color: ctl.fg
            font.family: ctl.font
            font.pixelSize: 84
            font.weight: Font.ExtraLight
            font.letterSpacing: -1
            layer.enabled: true
            layer.effect: MultiEffect { shadowEnabled: true; shadowBlur: 0.6; shadowColor: ctl.shadow; shadowVerticalOffset: 2 }
        }

        // ---- campo de senha ----
        Rectangle {
            id: field
            width: 320; height: 54; radius: height / 2
            anchors.horizontalCenter: parent.horizontalCenter
            y: cipher.digitsBottom + cipher.cellH * 2.2
            color: cipher.failed ? ctl.pill : ctl.ground
            border.width: 1
            border.color: ctl.unlocking ? ctl.okColor
                        : ctl.failText !== "" ? ctl.failColor
                        : ctl.busy ? ctl.accent : Qt.alpha(ctl.code, 0.7)
            Behavior on border.color { ColorAnimation { duration: 150 } }
            layer.enabled: true
            layer.effect: MultiEffect { shadowEnabled: true; shadowBlur: 0.5; shadowColor: ctl.shadow; shadowVerticalOffset: 2 }

            Connections {
                target: ctl
                function onShake() { shakeAnim.restart() }
            }
            SequentialAnimation {
                id: shakeAnim
                NumberAnimation { target: field; property: "anchors.horizontalCenterOffset"; to: -12; duration: 50 }
                NumberAnimation { target: field; property: "anchors.horizontalCenterOffset"; to: 12; duration: 80 }
                NumberAnimation { target: field; property: "anchors.horizontalCenterOffset"; to: -8; duration: 70 }
                NumberAnimation { target: field; property: "anchors.horizontalCenterOffset"; to: 0; duration: 60 }
            }

            Text {
                anchors.centerIn: parent
                visible: ctl.buffer === "" && !ctl.busy
                text: "Password"
                color: Qt.alpha(ctl.fg, 0.6)
                font.family: ctl.font; font.pixelSize: 17
            }
            Row {
                anchors.centerIn: parent
                spacing: 5
                Repeater {
                    model: Math.min(ctl.buffer.length, 24)
                    Rectangle {
                        width: 10; height: width; radius: width / 2
                        color: ctl.fg
                    }
                }
            }

            // entrada de teclado invisível (um TextInput de verdade, para dead keys e IME)
            TextInput {
                id: input
                anchors.fill: parent
                opacity: 0
                focus: true
                echoMode: TextInput.Password
                inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                readOnly: ctl.busy || ctl.unlocking
                onTextChanged: if (text !== ctl.buffer) ctl.buffer = text
                onAccepted: ctl.submit()
                Keys.onEscapePressed: ctl.buffer = ""
                Keys.onPressed: event => { ctl.activity(); event.accepted = false }
                Connections {
                    target: ctl
                    function onBufferChanged() { if (input.text !== ctl.buffer) input.text = ctl.buffer }
                }
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: field.bottom
            anchors.topMargin: 12
            visible: ctl.failText !== ""
            text: ctl.failText + " (" + ctl.attempts + ")"
            color: ctl.failColor
            font.family: ctl.font; font.pixelSize: 15
        }

        // ---- widgets: dia (e os próximos compromissos), tempo, sessões do Claude e notificações; o resto abre com o mouse em cima, no meio da tela ----
        Row {
            id: chips
            z: 1
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: field.bottom
            anchors.topMargin: 46
            spacing: 12

            LockChip {
                id: dayChip
                ctl: screenRoot.ctl
                host: screenRoot
                middle: chips.width / 2 - x
                icon: "󰃭"
                label: ctl.now.toLocaleDateString(Qt.locale("en_US"), "dddd")
                // the next events; with none, only the day
                more: ctl.nextEvents.length > 0
                dot: more
                Column {
                    spacing: 14
                    Repeater {
                        model: ctl.nextEvents
                        Row {
                            id: event
                            required property var modelData
                            spacing: 14
                            Rectangle { width: 4; height: parent.height; radius: 2; color: ctl.accent }
                            Column {
                                spacing: 2
                                Text {
                                    width: 320
                                    text: event.modelData.title
                                    color: ctl.fg; font.family: ctl.font; font.pixelSize: 16; font.weight: Font.Medium
                                    textFormat: Text.PlainText; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
                                }
                                Text {
                                    width: 320
                                    text: event.modelData.day + "  ·  " + event.modelData.time + (event.modelData.place ? "  ·  " + event.modelData.place : "")
                                    color: ctl.dim; font.family: ctl.font; font.pixelSize: 14
                                    textFormat: Text.PlainText; maximumLineCount: 1; elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }

            LockChip {
                visible: ctl.weather !== null
                ctl: screenRoot.ctl
                host: screenRoot
                middle: chips.width / 2 - x
                icon: ctl.weather?.icon ?? ""
                label: ctl.weather?.temp ?? ""
                Column {
                    spacing: 16
                    Row {
                        spacing: 16
                        Text {
                            text: ctl.weather?.icon ?? ""
                            color: ctl.accent; font.family: ctl.iconFont; font.pixelSize: 46
                        }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            Text {
                                text: (ctl.weather?.temp ?? "") + "  " + (ctl.weather?.text ?? "")
                                color: ctl.fg; font.family: ctl.font; font.pixelSize: 20; font.weight: Font.Medium
                            }
                            Text {
                                text: "Feels like " + (ctl.weather?.feels ?? "") + "  ·  Humidity " + (ctl.weather?.humidity ?? "") + "  ·  Wind " + (ctl.weather?.wind ?? "")
                                color: ctl.dim; font.family: ctl.font; font.pixelSize: 14
                            }
                        }
                    }
                    Row {
                        Repeater {
                            model: ctl.weather?.hours ?? []
                            Column {
                                id: hour
                                required property var modelData
                                width: 58
                                spacing: 4
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: hour.modelData.at; color: ctl.dim; font.family: ctl.font; font.pixelSize: 13 }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: hour.modelData.icon; color: ctl.fg; font.family: ctl.iconFont; font.pixelSize: 22 }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: hour.modelData.temp; color: ctl.fg; font.family: ctl.font; font.pixelSize: 15 }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: hour.modelData.rain > 0 ? hour.modelData.rain + "%" : " "; color: ctl.accent; font.family: ctl.font; font.pixelSize: 12 }
                            }
                        }
                    }
                    Rectangle { width: 348; height: 1; color: Qt.alpha(ctl.code, 0.35) }
                    Column {
                        spacing: 7
                        Repeater {
                            model: ctl.weather?.days ?? []
                            Row {
                                id: day
                                required property var modelData
                                required property int index
                                Text {
                                    width: 130
                                    text: day.index === 0 ? "Today" : new Date(day.modelData.date + "T12:00").toLocaleDateString(Qt.locale("en_US"), "dddd")
                                    color: ctl.fg; font.family: ctl.font; font.pixelSize: 15
                                }
                                Text { width: 44; text: day.modelData.icon; color: ctl.fg; font.family: ctl.iconFont; font.pixelSize: 18 }
                                Text { width: 64; text: day.modelData.rain > 0 ? day.modelData.rain + "%" : ""; color: ctl.accent; font.family: ctl.font; font.pixelSize: 14 }
                                Text { width: 55; horizontalAlignment: Text.AlignRight; text: day.modelData.min; color: ctl.dim; font.family: ctl.font; font.pixelSize: 15 }
                                Text { width: 55; horizontalAlignment: Text.AlignRight; text: day.modelData.max; color: ctl.fg; font.family: ctl.font; font.pixelSize: 15 }
                            }
                        }
                    }
                }
            }

            LockChip {
                id: claudeChip
                readonly property string what: ctl.sessions.length > 0 ? ctl.sessions[0].what : ""
                visible: what !== ""
                ctl: screenRoot.ctl
                host: screenRoot
                middle: chips.width / 2 - x
                icon: "󰚩"
                tint: what === "waiting" ? ctl.waitColor : what === "failed" ? ctl.failColor : ctl.accent
                label: ({ waiting: "Waiting for you", working: "Working", failed: "Failed", done: "Done" })[what] ?? ""
                Column {
                    spacing: 12
                    Repeater {
                        model: ctl.sessions
                        Row {
                            id: session
                            required property var modelData
                            readonly property string what: modelData.what
                            spacing: 12
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 9; height: 9; radius: 5
                                color: session.what === "waiting" ? ctl.waitColor : session.what === "working" ? ctl.accent : session.what === "failed" ? ctl.failColor : ctl.okColor
                            }
                            Column {
                                spacing: 1
                                Text {
                                    width: 320
                                    text: session.modelData.name
                                    color: ctl.fg; font.family: ctl.font; font.pixelSize: 16; font.weight: Font.Medium
                                    textFormat: Text.PlainText; elide: Text.ElideRight
                                }
                                Text {
                                    text: session.what === "waiting" ? "Waiting for you" : session.what === "working" ? "Working"
                                        : (session.what === "failed" ? "Failed" : "Done") + (session.modelData.now ? " while you were away" : "")
                                    color: ctl.dim; font.family: ctl.font; font.pixelSize: 14
                                }
                            }
                        }
                    }
                }
            }

            LockChip {
                visible: ctl.awayCount > 0
                ctl: screenRoot.ctl
                host: screenRoot
                middle: chips.width / 2 - x
                icon: "󰂚"
                label: String(ctl.awayCount)
                Text {
                    text: ctl.awayCount + (ctl.awayCount === 1 ? " notification" : " notifications") + " while you were away"
                    color: ctl.fg; font.family: ctl.font; font.pixelSize: 15
                }
            }
        }

        // ---- música: embaixo, acima do usuário; a janela abre para cima ----
        LockChip {
            id: musicChip
            readonly property var player: ctl.player
            readonly property bool timed: (player?.lengthSupported ?? false) && player.length > 0
            visible: (player?.trackTitle ?? "") !== ""
            ctl: screenRoot.ctl
            host: screenRoot
            middle: width / 2
            up: true
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: userRow.top
            anchors.bottomMargin: 18
            icon: player?.isPlaying ? "󰎇" : "󰏤"
            label: player?.trackTitle ?? ""
            function clock(s) { return Math.floor(s / 60) + ":" + String(Math.floor(s % 60)).padStart(2, "0") }
            // the position moves by itself only when it is asked
            Timer { interval: 1000; repeat: true; triggeredOnStart: true; running: musicChip.open && musicChip.player !== null; onTriggered: musicChip.player.positionChanged() }
            Row {
                spacing: 18
                ClippingRectangle {
                    width: 116; height: 116; radius: 12
                    color: Qt.alpha(ctl.code, 0.25)
                    Text { anchors.centerIn: parent; visible: cover.status !== Image.Ready; text: "󰎇"; color: ctl.dim; font.family: ctl.iconFont; font.pixelSize: 40 }
                    Image {
                        id: cover
                        anchors.fill: parent
                        source: musicChip.player?.trackArtUrl ?? ""
                        sourceSize: Qt.size(232, 232)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                }
                Column {
                    id: track
                    width: 270
                    spacing: 3
                    Text {
                        width: parent.width; text: musicChip.player?.trackTitle ?? ""
                        color: ctl.fg; font.family: ctl.font; font.pixelSize: 17; font.weight: Font.Medium
                        textFormat: Text.PlainText; elide: Text.ElideRight
                    }
                    Text {
                        width: parent.width; text: musicChip.player?.trackArtist ?? ""
                        color: ctl.dim; font.family: ctl.font; font.pixelSize: 14
                        textFormat: Text.PlainText; elide: Text.ElideRight
                    }
                    Item { width: 1; height: 6 }
                    Rectangle {
                        width: parent.width; height: 4; radius: 2
                        visible: musicChip.timed
                        color: Qt.alpha(ctl.code, 0.35)
                        Rectangle {
                            width: musicChip.timed ? parent.width * Math.max(0, Math.min(1, musicChip.player.position / musicChip.player.length)) : 0
                            height: parent.height; radius: 2; color: ctl.accent
                        }
                    }
                    Item {
                        width: parent.width; height: 46
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: musicChip.timed
                            text: musicChip.timed ? musicChip.clock(musicChip.player.position) + " / " + musicChip.clock(musicChip.player.length) : ""
                            color: ctl.dim; font.family: ctl.font; font.pixelSize: 13
                        }
                        Row {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 4
                            Repeater {
                                model: [{ icon: "󰒮", on: musicChip.player?.canGoPrevious ?? false, act: () => musicChip.player.previous() },
                                        { icon: musicChip.player?.isPlaying ? "󰏤" : "󰐊", on: musicChip.player?.canTogglePlaying ?? false, act: () => musicChip.player.togglePlaying() },
                                        { icon: "󰒭", on: musicChip.player?.canGoNext ?? false, act: () => musicChip.player.next() }]
                                Rectangle {
                                    id: button
                                    required property var modelData
                                    width: 40; height: 36; radius: 12
                                    opacity: modelData.on ? 1 : 0.35
                                    color: press.containsMouse && modelData.on ? Qt.alpha(ctl.accent, 0.25) : "transparent"
                                    Text { anchors.centerIn: parent; text: button.modelData.icon; color: ctl.fg; font.family: ctl.iconFont; font.pixelSize: 22 }
                                    MouseArea {
                                        id: press
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: button.modelData.on ? Qt.PointingHandCursor : Qt.ArrowCursor
                                        onClicked: { ctl.activity(); if (button.modelData.on) button.modelData.act() }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // ---- usuário ----
        Row {
            id: userRow
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 40
            spacing: 8
            Text { text: ""; color: ctl.dim; font.family: ctl.iconFont; font.pixelSize: 14 }
            Text { text: ctl.user; color: ctl.dim; font.family: ctl.font; font.pixelSize: 14 }
        }
    }

    // ---- protetor de tela: só a hora, fraca, passeando sobre preto ----
    Rectangle {
        id: saverPage
        anchors.fill: parent
        color: "black"
        opacity: 0
        visible: opacity > 0
        // devagar ao entrar, na hora ao acordar
        readonly property bool on: ctl.resting && !ctl.unlocking
        onOnChanged: { saverFade.to = on ? 1 : 0; saverFade.duration = on ? 2500 : 200; saverFade.restart() }
        NumberAnimation { id: saverFade; target: saverPage; property: "opacity" }
        CipherClock {
            anchors.fill: parent
            saver: true
            across: 62
            now: ctl.now
            lit: Qt.darker(ctl.accent, ctl.dark ? 2.1 : 1.6)
            code: "black"
        }
    }
}
