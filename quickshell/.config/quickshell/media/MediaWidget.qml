// MediaWidget.qml — player de mídia (MPRIS) para a ilha do relógio
// Na barra: aparece ao lado da data só quando algo está tocando ou pausado (em qualquer player),
// e a ilha do relógio cresce para acomodá-lo (como uma "ilha dinâmica").
//   Clique: painel com capa, progresso e controles · Clique do meio: tocar/pausar
// Funciona com Spotify, navegadores, mpv e qualquer app que fale MPRIS.

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import Quickshell.Widgets
import Quickshell.Hyprland
import Quickshell.Services.Mpris
import "../theme"

Item {
    id: root

    // ilha onde o widget está (a do relógio); o painel se centraliza nela
    readonly property Item island: {
        let p = root.parent
        while (p && p.radius === undefined) p = p.parent
        return p || root
    }

    // ---------- aparência (o shell.qml passa as cores do tema) ----------
    property color fg: Theme.fg
    property color dim: Theme.dim
    property color accent: Theme.accent
    property color bg: Theme.bg
    property color border: Theme.border
    property color hover: Theme.hover
    property color track: Theme.track
    property string fontFamily: Theme.font
    property string iconFont: Theme.iconFont
    property int fontSize: Theme.fontSize
    property var iphone: null           // IPhoneWidget: where the phone's sound plays, and moving it
    property int maxTitleWidth: 260     // largura máxima do título na barra
    // what the widget takes besides the title (divider, note, spacing): shell.qml gives the title the rest
    readonly property real chromeWidth: 1 + barRow.spacing * 2 + note.implicitWidth

    // ---------- escolha do player ----------
    // playerctld is no player: it repeats the last active one under the same name (any playerctl-like call may start it)
    readonly property var players: Mpris.players.values.filter(p => !/playerctld$/.test(p.dbusName || ""))
    property var lastPlaying: null      // o último que estava tocando
    property var pinned: null           // escolhido à mão no painel

    readonly property var player: {
        if (pinned && players.includes(pinned)) return pinned
        const playing = players.find(p => p.isPlaying && titled(p))
        if (playing) return playing
        if (lastPlaying && players.includes(lastPlaying) && titled(lastPlaying)) return lastPlaying
        return players.find(titled) || players[0] || null
    }
    function titled(p) { return (p.trackTitle || "") !== "" }
    readonly property bool hasTrack: player !== null && titled(player)
    // stays while any player has something, not only the chosen one: with an idle one chosen by hand (the iPhone), the
    // buttons to go back to the others are in this panel
    readonly property bool shown: players.some(titled)
    readonly property bool playing: hasTrack && player.isPlaying

    // Nothing left in any player: the widget leaves the bar, and the panel (which would be orphaned) and the choice go with it
    onShownChanged: if (!shown) { Popups.hide(popup); pinned = null }
    onPlayersChanged: if (pinned && !players.includes(pinned)) pinned = null

    // ---------- names ----------
    // WhatsApp's window is a Brave with a profile of its own (bin/.local/lib/barch/whatsapp_page.py), so it says "Brave
    // Origin" like the browser: told apart by its process, whose id is in the name on the bus
    property var whatsapp: []           // process ids
    readonly property string pids: players.map(p => (/\.instance(\d+)$/.exec(p.dbusName || "") || [])[1]).filter(x => x).join(" ")
    onPidsChanged: { whatsappCheck.running = false; if (pids) whatsappCheck.running = true; else whatsapp = [] }
    Process {
        id: whatsappCheck
        command: ["sh", "-c", 'for p in $1; do tr "\\0" "\\n" < "/proc/$p/cmdline" 2>/dev/null | grep -q -- "^--user-data-dir=.*/barch/whatsapp$" && echo "$p"; done; true', "sh", root.pids]
        stdout: StdioCollector { onStreamFinished: root.whatsapp = text.trim().split("\n") }
    }
    function nameOf(p) {
        if (!p) return ""
        const pid = (/\.instance(\d+)$/.exec(p.dbusName || "") || [])[1]
        if (pid && whatsapp.includes(pid)) return "WhatsApp"
        return /blueferry/.test(p.dbusName || "") ? (iphone ? iphone.phoneName : "iPhone") : p.identity || "Player"
    }

    // this computer's own first, then what comes from outside
    function outside(p) { return /\.(blueferry|barch_phone)_/.test(p.dbusName || "") }
    readonly property var ordered: players.filter(p => !outside(p)).concat(players.filter(outside))

    // ---------- the other phones (iphone/OtherPhones.qml) ----------
    readonly property var others: iphone && iphone.others ? iphone.others : null
    // the address of the phone the chosen player is, "" for anything else (agent/phone_player.py names them)
    readonly property string droid: others && player ? ((/\.barch_phone_([0-9A-F_]{17})$/.exec(player.dbusName || "") || [])[1] || "").replace(/_/g, ":") : ""

    // ---------- the iPhone ----------
    // Apple's media service sends no cover and takes no position, only "skip forward/back" (how far is the app's choice: Plexamp 30 s and 10 s)
    readonly property bool phone: player !== null && /blueferry/.test(player.dbusName || "")
    property var phoneCommands: []
    function askPhone() { if (phone && popup.visible) phoneStatus.running = true }
    onPhoneChanged: askPhone()
    readonly property string phoneTrack: phone ? player.trackTitle || "" : ""
    onPhoneTrackChanged: askPhone()          // another app may be what plays now
    Process {
        id: phoneStatus
        command: ["sh", "-c", 'exec timeout 8 python3 "$(readlink -f "$1")/../../../agent/phone_seek.py" can', "sh", Quickshell.shellDir]
        stdout: StdioCollector {
            onStreamFinished: {
                let d = {}
                try { d = JSON.parse(text) } catch (e) {}
                root.phoneCommands = d.commands || []
                root.phoneSeeks = d.seek === true
            }
        }
    }
    // dragging its bar (agent/phone_seek.py): to the second in Spotify, once connected (agent/spotify.py), else as near as
    // the app's skips go; the bar is held at the place asked for meanwhile
    property bool phoneSeeks: false
    readonly property bool canSeek: hasTrack && (player.canSeek || (phone && phoneSeeks))
    property real seekingTo: -1          // 0..1, -1: nowhere
    function seekTo(at) {
        if (!canSeek) return
        if (player.canSeek) { player.position = at * player.length; return }
        phoneSeek.running = false
        seekingTo = at
        phoneSeek.command = phoneSeek.line.concat(String(at * player.length))
        phoneSeek.running = true
    }
    Process {
        id: phoneSeek
        readonly property var line: ["sh", "-c", 'exec timeout 30 python3 "$(readlink -f "$1")/../../../agent/phone_seek.py" "$2"', "sh", Quickshell.shellDir]
        onRunningChanged: if (!running) { root.seekingTo = -1; if (root.player) root.player.positionChanged() }
    }
    function skip(way) { Quickshell.execDetached(["blueferry", "media", "skip-" + way]) }

    // a player with no cover of its own: from the NAS's library, else a public catalog (agent/track_cover.py)
    readonly property string artWanted: hasTrack && !player.trackArtUrl && player.trackArtist && player.trackAlbum
        ? [player.trackArtist, player.trackAlbum, player.trackTitle].join("\n") : ""
    property string artFound: ""
    onArtWantedChanged: { artFound = ""; artFind.running = false; if (artWanted) artStart.restart() }
    Timer { id: artStart; interval: 300; onTriggered: if (root.artWanted) { artFind.command = artFind.line.concat(root.artWanted.split("\n")); artFind.running = true } }
    Process {
        id: artFind
        readonly property var line: ["sh", "-c", 'd=$(readlink -f "$1"); shift; exec timeout 20 python3 "$d/../../../agent/track_cover.py" "$@"', "sh", Quickshell.shellDir]
        stdout: StdioCollector { onStreamFinished: { const f = text.trim(); if (f && root.artWanted === artFind.command.slice(-3).join("\n")) root.artFound = "file://" + f } }
    }

    // lembra quem tocou por último, para continuar mostrando ao pausar
    Timer {
        interval: 1000
        running: true
        repeat: true
        onTriggered: {
            const p = root.players.find(p => p.isPlaying)
            if (p) root.lastPlaying = p
        }
    }

    // o MPRIS não avisa o progresso sozinho; pede a posição a cada segundo com o painel aberto
    Timer {
        interval: 1000
        running: popup.visible && root.playing
        repeat: true
        onTriggered: root.player.positionChanged()
    }

    // ---------- utilidades ----------
    function glyph(cp) { return String.fromCodePoint(cp) }
    function time(s) {
        s = Math.max(0, Math.floor(s || 0))
        const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), r = s % 60
        const mm = h > 0 ? String(m).padStart(2, "0") : String(m)
        return (h > 0 ? h + ":" : "") + mm + ":" + String(r).padStart(2, "0")
    }
    function barText() {
        if (!hasTrack) return nameOf(player)
        const a = player.trackArtist || ""
        return a ? player.trackTitle + "  ·  " + a : player.trackTitle
    }

    visible: shown
    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight

    // ---------- na barra ----------
    Row {
        id: barRow
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8

        // divisória discreta entre data e música
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 1
            height: 14
            color: root.border
        }

        Text {
            id: note
            anchors.verticalCenter: parent.verticalCenter
            text: root.glyph(0xF0F74)   // nf-md-music_note_outline
            color: root.playing ? root.accent : root.dim
            font.family: root.iconFont
            font.pixelSize: root.fontSize + 1
            Behavior on color { ColorAnimation { duration: 200 } }
        }

        Text {
            id: titleText
            anchors.verticalCenter: parent.verticalCenter
            visible: root.maxTitleWidth >= 40       // squeezed between the islands: only the note
            width: Math.min(implicitWidth, root.maxTitleWidth)
            text: root.barText()
            elide: Text.ElideRight
            color: root.playing ? root.fg : root.dim
            font.family: root.fontFamily
            font.pixelSize: root.fontSize
            Behavior on color { ColorAnimation { duration: 200 } }
        }
    }

    MouseArea {
        anchors.fill: parent
        anchors.margins: -4
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
        onClicked: mouse => {
            if (mouse.button === Qt.MiddleButton) {
                if (root.player && root.player.canTogglePlaying) root.player.togglePlaying()
            } else {
                Popups.toggle(popup)
            }
        }
    }

    // ---------- painel ----------
    PopupWindow {
        id: popup
        PanelAnim { win: popup }
        // só um painel aberto por vez na barra
        Connections {
            target: popup
            function onVisibleChanged() { popup.visible ? Popups.opened(popup) : Popups.closed(popup) }
        }
        visible: false
        // centralizado embaixo da ilha do relógio, popupGap abaixo dela (como o calendário)
        anchor.item: root.island
        anchor.rect.x: root.island.width / 2
        anchor.rect.y: root.island.height + Theme.popupGap
        anchor.rect.width: 1
        anchor.rect.height: 1
        anchor.edges: Edges.Top
        anchor.gravity: Edges.Bottom
        implicitWidth: Math.max(360, chips.visible ? chips.implicitWidth + 28 : 0)       // wider with more players to choose from
        implicitHeight: panel.implicitHeight + 28
        color: "transparent"

        onVisibleChanged: if (visible && root.player) { root.player.positionChanged(); root.askPhone() }

        HyprlandFocusGrab {
            windows: [popup]
            active: popup.visible
            onCleared: Popups.hide(popup)
        }

        Rectangle {
            anchors.fill: parent
            radius: Theme.popupRadius
            color: root.bg
            border.color: Theme.popupBorder
            border.width: Theme.popupBorderWidth

            ColumnLayout {
                id: panel
                anchors.fill: parent
                anchors.margins: 14
                spacing: 12

                // --- capa + informações ---
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 14

                    ClippingRectangle {
                        Layout.preferredWidth: 84
                        Layout.preferredHeight: 84
                        radius: 10
                        color: root.hover

                        Image {
                            id: art
                            anchors.fill: parent
                            source: root.hasTrack ? (root.player.trackArtUrl || root.artFound) : ""
                            sourceSize.width: 168
                            sourceSize.height: 168
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            visible: status === Image.Ready
                        }
                        Text {
                            anchors.centerIn: parent
                            visible: art.status !== Image.Ready
                            text: root.glyph(0xF0F74)
                            color: root.dim
                            font.family: root.iconFont
                            font.pixelSize: 32
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3

                        Text {
                            Layout.fillWidth: true
                            text: root.hasTrack ? root.player.trackTitle : root.droid ? "Its sound is on the phone" : "Nothing playing"
                            color: root.fg
                            font.family: root.fontFamily
                            font.pixelSize: root.fontSize + 1
                            font.bold: true
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: root.hasTrack ? (root.player.trackArtist || "") : ""
                            color: root.fg
                            font.family: root.fontFamily
                            font.pixelSize: root.fontSize - 1
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: root.hasTrack ? (root.player.trackAlbum || "") : ""
                            color: root.dim
                            font.family: root.fontFamily
                            font.pixelSize: root.fontSize - 2
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.topMargin: 2
                            text: root.nameOf(root.player)
                            color: root.dim
                            font.family: root.fontFamily
                            font.pixelSize: root.fontSize - 3
                        }
                    }
                }

                // --- progresso (clique ou arraste, quando o app permite) ---
                ColumnLayout {
                    id: progress
                    visible: root.hasTrack && root.player.lengthSupported && root.player.length > 0
                    Layout.fillWidth: true
                    spacing: 4

                    readonly property real frac: seek.pressed ? seek.at : root.seekingTo >= 0 ? root.seekingTo : root.hasTrack && root.player.length > 0
                        ? Math.max(0, Math.min(1, root.player.position / root.player.length)) : 0

                    Item {
                        Layout.fillWidth: true
                        implicitHeight: 12

                        Rectangle {
                            id: seekTrack
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            height: 4
                            radius: 2
                            color: root.track

                            Rectangle {
                                width: seekTrack.width * progress.frac
                                height: parent.height
                                radius: 2
                                color: root.accent
                                Behavior on width { enabled: !seek.pressed; NumberAnimation { duration: 900 } }
                            }
                        }

                        Rectangle {
                            visible: seek.enabled && (seek.containsMouse || seek.pressed)
                            x: seekTrack.width * progress.frac - width / 2
                            anchors.verticalCenter: parent.verticalCenter
                            width: 12; height: 12; radius: 6
                            color: root.accent
                        }
                        MouseArea {
                            id: seek
                            property real at: 0          // where it is being dragged to, 0..1: sent once, when let go
                            function follow(x) { at = Math.max(0, Math.min(1, x / width)) }
                            anchors.fill: parent
                            anchors.topMargin: -4; anchors.bottomMargin: -4
                            hoverEnabled: true
                            preventStealing: true
                            enabled: root.canSeek
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onPressed: mouse => follow(mouse.x)
                            onPositionChanged: mouse => { if (pressed) follow(mouse.x) }
                            onReleased: root.seekTo(at)
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: root.hasTrack ? root.time(seek.pressed || root.seekingTo >= 0 ? progress.frac * root.player.length : root.player.position) : ""
                            color: root.dim
                            font.family: root.fontFamily
                            font.pixelSize: root.fontSize - 3
                        }
                        Text {
                            text: root.hasTrack ? root.time(root.player.length) : ""
                            color: root.dim
                            font.family: root.fontFamily
                            font.pixelSize: root.fontSize - 3
                        }
                    }
                }

                // --- controles ---
                Row {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 22

                    // anterior
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        readonly property bool ok: root.player !== null && root.player.canGoPrevious
                        text: root.glyph(0xF04AE)   // skip_previous
                        color: !ok ? root.border : prevMouse.containsMouse ? root.accent : root.fg
                        font.family: root.iconFont
                        font.pixelSize: 22
                        MouseArea {
                            id: prevMouse
                            anchors.fill: parent
                            anchors.margins: -6
                            hoverEnabled: true
                            enabled: parent.ok
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.player.previous()
                        }
                    }

                    // the iPhone's skips: rewind and fast forward
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.phone && root.phoneCommands.includes("skip-backward")
                        text: root.glyph(0xF045F)
                        color: backwardMouse.containsMouse ? root.accent : root.fg
                        font.family: root.iconFont
                        font.pixelSize: 20
                        MouseArea {
                            id: backwardMouse
                            anchors.fill: parent
                            anchors.margins: -6
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.skip("backward")
                        }
                    }

                    // tocar / pausar (círculo em contorno)
                    Rectangle {
                        width: 46
                        height: 46
                        radius: 23
                        color: playMouse.containsMouse ? root.hover : "transparent"
                        border.width: 1.5
                        border.color: root.accent

                        Text {
                            anchors.centerIn: parent
                            text: root.playing ? root.glyph(0xF03E4) : root.glyph(0xF040A)   // pause / play
                            color: root.accent
                            font.family: root.iconFont
                            font.pixelSize: 24
                        }
                        MouseArea {
                            id: playMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: if (root.player && root.player.canTogglePlaying) root.player.togglePlaying()
                        }
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.phone && root.phoneCommands.includes("skip-forward")
                        text: root.glyph(0xF0211)
                        color: forwardMouse.containsMouse ? root.accent : root.fg
                        font.family: root.iconFont
                        font.pixelSize: 20
                        MouseArea {
                            id: forwardMouse
                            anchors.fill: parent
                            anchors.margins: -6
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.skip("forward")
                        }
                    }

                    // próxima
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        readonly property bool ok: root.player !== null && root.player.canGoNext
                        text: root.glyph(0xF04AD)   // skip_next
                        color: !ok ? root.border : nextMouse.containsMouse ? root.accent : root.fg
                        font.family: root.iconFont
                        font.pixelSize: 22
                        MouseArea {
                            id: nextMouse
                            anchors.fill: parent
                            anchors.margins: -6
                            hoverEnabled: true
                            enabled: parent.ok
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.player.next()
                        }
                    }
                }

                // --- the phone's sound: on the phone (off) or on this machine's output (on) ---
                Rectangle {
                    id: soundHere
                    readonly property bool on: root.droid ? root.others.chosen === root.droid : root.iphone !== null && root.iphone.soundHere
                    readonly property bool moving: root.droid ? root.others.moving === root.droid : root.iphone !== null && root.iphone.soundMoving
                    visible: root.droid !== "" || (root.phone && root.iphone !== null && root.iphone.connected)
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: soundRow.implicitWidth + 28
                    implicitHeight: 30
                    radius: 15
                    color: on ? Qt.alpha(root.accent, 0.18) : soundMouse.containsMouse ? root.hover : "transparent"
                    border.width: 1
                    border.color: on ? root.accent : root.border
                    opacity: moving ? 0.6 : 1
                    Row {
                        id: soundRow
                        anchors.centerIn: parent
                        spacing: 8
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: root.glyph(soundHere.on ? 0xF04C3 : 0xF011C)          // speaker / cellphone
                            color: soundHere.on ? root.accent : root.dim
                            font.family: root.iconFont
                            font.pixelSize: root.fontSize + 2
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: soundHere.moving ? "Moving the sound…" : soundHere.on ? "Playing on this PC" : "Play on this PC"
                            color: soundHere.on ? root.accent : root.fg
                            font.family: root.fontFamily
                            font.pixelSize: root.fontSize - 2
                        }
                    }
                    MouseArea {
                        id: soundMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !soundHere.moving
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.droid ? root.others.setSound(root.droid, !soundHere.on) : root.iphone.setSound(!soundHere.on)
                    }
                }

                // --- outros players (só aparece com mais de um) ---
                Row {
                    id: chips
                    visible: root.players.length > 1
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 6

                    Repeater {
                        model: root.ordered

                        Rectangle {
                            id: chip
                            required property var modelData
                            readonly property bool current: modelData === root.player
                            width: chipText.implicitWidth + 20
                            height: 24
                            radius: 12
                            color: chipMouse.containsMouse ? root.hover : "transparent"
                            border.width: 1
                            border.color: current ? root.accent : root.border

                            Text {
                                id: chipText
                                anchors.centerIn: parent
                                text: root.nameOf(chip.modelData)
                                color: chip.current ? root.accent : root.dim
                                font.family: root.fontFamily
                                font.pixelSize: root.fontSize - 3
                            }
                            MouseArea {
                                id: chipMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.pinned = chip.modelData
                            }
                        }
                    }
                }
            }
        }
    }
}
