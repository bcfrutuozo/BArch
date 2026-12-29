// SysMonitor.qml — monitor de recursos para a barra do Quickshell
// Na barra (barStyle): um ícone e cinco barrinhas, uma por recurso, na ordem do painel: CPU, RAM, GPU, disco (o mais ocupado)
// e rede (o maior entre download e upload) ("bars", padrão), só o ícone ("icon") ou as porcentagens ("numbers").
// O ícone é um chip enquanto está tudo bem; com carga ou temperatura alta vira o do recurso que aperta, amarelo ou vermelho.
// Mouse parado em cima: uma linha com os nomes e os números.
// Clique esquerdo: painel com detalhes (temperaturas, VRAM, swap, consumo da GPU, velocidade da rede).
// Clique direito: abre o BArch Monitor (`barch monitor`).
// Os números vêm do barch-sensors (control/src/sensors), o único que lê a máquina, para a barra, o BArch Monitor,
// o Control e o histórico; aqui só se escuta o soquete dele.
// Rede: soma das interfaces físicas ativas (as que têm /sys/class/net/X/device: cabo e Wi-Fi), então
// lo, virbr/vnet, Docker e o túnel da VPN ficam de fora e nada conta duas vezes. A barrinha é
// logarítmica, de 1 KB/s até a velocidade do link, para um tráfego pequeno já aparecer.
// Discos: todos somados, sejam quantos forem; a barrinha de uso é a do mais ocupado (tempo com trabalho). Amarela: ele não
// para; vermelha: e os programas estão esperando por ele. Qual disco e o quê, no BArch Monitor.

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import Quickshell.Hyprland
import "../theme"

Item {
    id: root

    // Ilha da barra onde o widget está (primeiro ancestral com "radius"); os painéis se alinham a ela
    readonly property Item island: {
        let p = root.parent
        while (p && p.radius === undefined) p = p.parent
        return p || root
    }

    // ---------- aparência (o shell.qml passa as cores do tema) ----------
    property color fg: Theme.fg
    property color dim: Theme.dim
    property color accent: Theme.accent
    property color warn: Theme.warn
    property color crit: Theme.crit
    property color bg: Theme.bg
    property color border: Theme.border
    property color track: Theme.track
    property string fontFamily: Theme.font
    property int fontSize: Theme.fontSize
    // ---------- comportamento ----------
    property int interval: 2000                    // ms entre leituras (pedido ao barch-sensors)
    property var terminal: ["barch", "monitor"]  // clique direito

    // Limites (aviso, crítico)
    property var cpuLoadLimits: [70, 90]   // %
    property var cpuTempLimits: [75, 85]   // °C (o 5800X3D reduz o clock perto de 90)
    property var gpuTempLimits: [75, 83]   // °C
    property var ramLimits: [80, 92]       // %
    property int diskBusyLimit: 85         // % do tempo com trabalho
    property int diskWaitLimit: 15         // % do tempo com algum programa parado à espera de disco

    // ---------- estado ----------
    property real cpuUsage: 0      // 0..1
    property real cpuTemp: -1      // °C
    property real memTotal: 0      // KiB
    property real memUsed: 0
    property real swapTotal: 0
    property real swapUsed: 0
    property real gpuUsage: -1     // %
    property real gpuTemp: -1      // °C
    property real vramUsed: 0      // MiB
    property real vramTotal: 0
    property real gpuPower: -1     // W
    property real gpuPowerLimit: -1
    property var netIfaces: []     // interfaces físicas ativas
    property real netLinkMbps: 1000 // a maior velocidade de link entre elas (Wi-Fi não informa)
    property real netRx: 0         // bytes/s
    property real netTx: 0
    property real diskRead: 0      // bytes/s, todos os discos
    property real diskWrite: 0
    property real diskBusy: -1     // % do mais ocupado; -1: não informado
    property real diskWait: 0
    property string diskBusiest: ""

    readonly property real memUsage: memTotal > 0 ? memUsed / memTotal : 0
    readonly property bool hasGpu: gpuUsage >= 0
    readonly property bool hasNet: netIfaces.length > 0
    readonly property bool hasDisk: diskBusy >= 0

    // ---------- níveis: 0 normal, 1 aviso, 2 crítico ----------
    function level(v, lim) { return v >= lim[1] ? 2 : v >= lim[0] ? 1 : 0 }
    function levelColor(l, base) { return l === 2 ? crit : l === 1 ? warn : base }

    readonly property int cpuLoadLevel: level(cpuUsage * 100, cpuLoadLimits)
    readonly property int cpuTempLevel: cpuTemp < 0 ? 0 : level(cpuTemp, cpuTempLimits)
    readonly property int gpuTempLevel: gpuTemp < 0 ? 0 : level(gpuTemp, gpuTempLimits)
    readonly property int ramLevel: level(memUsage * 100, ramLimits)
    readonly property int diskLevel: diskBusy < diskBusyLimit ? 0 : diskWait < diskWaitLimit ? 1 : 2
    // GPU a 99% em jogo é normal, então na GPU só a temperatura gera alerta
    readonly property int cpuLevel: Math.max(cpuLoadLevel, cpuTempLevel)
    readonly property int gpuLevel: gpuTempLevel

    // ---------- formatação ----------
    function glyph(cp) { return String.fromCodePoint(cp) }
    function pct(v) { return String(Math.round(v)).padStart(2, " ") + "%" }
    function gib(kib) { return (kib / 1048576).toFixed(1) }
    function temp(v) { return v < 0 ? "—" : Math.round(v) + "°C" }
    function rate(b) {
        if (b < 1000) return Math.round(b) + " B/s"
        if (b < 1e6) return Math.round(b / 1e3) + " KB/s"
        if (b < 1e9) return (b / 1e6).toFixed(b < 1e7 ? 2 : 1) + " MB/s"
        return (b / 1e9).toFixed(2) + " GB/s"
    }
    function mbit(b) { return (b * 8 / 1e6).toFixed(b * 8 < 1e7 ? 2 : 0) + " Mb/s" }
    // 0 até 1 KB/s, 1 na velocidade do link, logarítmica no meio
    function netFraction(b) {
        const max = Math.max(1e5, netLinkMbps * 125000)
        return b <= 1000 ? 0 : Math.min(1, Math.log(b / 1000) / Math.log(max / 1000))
    }

    // 0 até 10 KB/s, 1 a 10 GB/s
    function diskFraction(b) { return b <= 1e4 ? 0 : Math.min(1, Math.log(b / 1e4) / Math.log(1e6)) }

    // ---------- leitura ----------
    function take(o) {
        cpuUsage = (o.cpu || 0) / 100
        cpuTemp = o.cpu_temp === undefined ? -1 : o.cpu_temp
        memTotal = (o.mem_all || 0) / 1024
        memUsed = (o.mem || 0) / 1024
        swapTotal = (o.swap_all || 0) / 1024
        swapUsed = (o.swap || 0) / 1024
        gpuUsage = o.gpu === undefined ? -1 : o.gpu
        gpuTemp = o.gpu_temp === undefined ? -1 : o.gpu_temp
        vramUsed = (o.vram || 0) / 1048576
        vramTotal = (o.vram_all || 0) / 1048576
        gpuPower = o.gpu_watts === undefined ? -1 : o.gpu_watts
        gpuPowerLimit = o.gpu_limit === undefined ? -1 : o.gpu_limit
        netRx = o.rx || 0
        netTx = o.tx || 0
        diskRead = o.disk_read || 0
        diskWrite = o.disk_write || 0
        diskBusy = o.disk_busy === undefined ? -1 : o.disk_busy
        diskWait = o.disk_wait || 0
        diskBusiest = o.disk_busiest || ""
        netLinkMbps = o.link > 0 ? o.link : 1000
        if (o.cards.join(",") !== netIfaces.join(",")) netIfaces = o.cards
    }

    Socket {
        id: sensors
        path: Quickshell.env("XDG_RUNTIME_DIR") + "/barch-sensors.sock"
        connected: true
        onConnectionStateChanged: {
            if (!connected) return
            write(JSON.stringify({ as: "the bar", want: "basic", every: root.interval }) + "\n")
            flush()
        }
        parser: SplitParser {
            onRead: line => { const o = JSON.parse(line); if (o.k === "basic") root.take(o) }
        }
    }
    // o serviço ainda não subiu, ou reiniciou
    Timer {
        interval: 3000
        running: !sensors.connected
        repeat: true
        onTriggered: sensors.connected = true
    }

    // ---------- os sensores que o BArch Monitor mandou para cá (Sensors, botão direito): [{key, name, kind}] ----------
    property var chosen: []
    property var chosenSaid: ({ v: ({}), high: ({}) })
    FileView {
        id: monitorKeeps
        path: Quickshell.env("HOME") + "/.local/state/barch/monitor.json"
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: {
            let l = []
            try { l = JSON.parse(text()).bar || [] } catch (e) {}
            if (JSON.stringify(l) !== JSON.stringify(root.chosen)) root.chosen = l
        }
    }
    onChosenChanged: { if (some.connected) some.ask() }
    Socket {
        id: some
        path: sensors.path
        connected: root.chosen.length > 0 && sensors.connected
        function ask() { write(JSON.stringify({ as: "the bar, chosen sensors", want: "some", keys: root.chosen.map(o => o.key), every: 3000 }) + "\n"); flush() }
        onConnectionStateChanged: if (connected) ask()
        parser: SplitParser {
            onRead: line => { const o = JSON.parse(line); if (o.k === "some") root.chosenSaid = o }
        }
    }
    function sensorText(o) {
        const v = chosenSaid.v[o.key]
        if (v === undefined) return "—"
        if (o.kind === "rate") return rate(v)
        if (o.kind === "data") return (v / 1e9).toFixed(1) + " GB"
        if (o.kind === "clock") return (v / 1000).toFixed(1) + " GHz"
        return (o.kind === "volt" || o.kind === "amp" ? v.toFixed(2) : Math.round(v)) + ({ temp: "°C", fan: " rpm", volt: " V", amp: " A", watt: " W", load: "%", count: "/s" }[o.kind] || "")
    }

    // ---------- na barra ----------
    // barStyle: "bars" (ícone e barrinhas, padrão), "icon" (só um ícone) ou "numbers" (porcentagens)
    property string barStyle: "bars"

    implicitWidth: barRow.implicitWidth
    implicitHeight: Math.max(barRow.implicitHeight, fontSize + 4)

    // pior nível entre CPU, GPU, RAM e disco (a cor do ícone)
    readonly property int worstLevel: Math.max(cpuLevel, gpuLevel, ramLevel, diskLevel)

    // o que o ícone mostra: o chip, ou o recurso em pior estado (o primeiro, se empatam)
    readonly property int iconGlyph: worstLevel === 0 ? 0xF4BC : cpuLevel === worstLevel ? 0xF0EE0 : ramLevel === worstLevel ? 0xF035B : gpuLevel === worstLevel ? 0xF08AE : 0xF02CA

    // uma barrinha por recurso, na ordem do painel
    readonly property var gauges: [
        { v: cpuUsage, l: cpuLevel, show: true },
        { v: memUsage, l: ramLevel, show: true },
        { v: gpuUsage / 100, l: gpuLevel, show: hasGpu },
        { v: diskBusy / 100, l: diskLevel, show: hasDisk },
        { v: netFraction(Math.max(netRx, netTx)), l: 0, show: hasNet }
    ]
    readonly property string summary: ["CPU " + Math.round(cpuUsage * 100) + "%", "RAM " + Math.round(memUsage * 100) + "%",
        hasGpu ? "GPU " + Math.round(gpuUsage) + "%" : "", hasDisk ? "Disk " + Math.round(diskBusy) + "%" : "",
        hasNet ? "Net " + rate(Math.max(netRx, netTx)) : ""].concat(chosen.map(o => o.name + " " + sensorText(o))).filter(s => s).join("  ·  ")

    function barColor(l) { return l === 2 ? crit : l === 1 ? warn : accent }

    Row {
        id: barRow
        anchors.verticalCenter: parent.verticalCenter
        spacing: 6

        // Ícone: o chip, ou o recurso que aperta na cor do alerta
        Text {
            visible: root.barStyle !== "numbers"
            anchors.verticalCenter: parent.verticalCenter
            text: root.glyph(root.iconGlyph)    // chip: nf-oct-cpu (contorno, melhor para OLED)
            color: root.levelColor(root.worstLevel,
                   popup.visible || barMouse.containsMouse ? root.accent : root.fg)
            font.family: root.fontFamily
            font.pixelSize: root.fontSize + 2
            Behavior on color { ColorAnimation { duration: 150 } }
        }

        // Barrinhas verticais: CPU, RAM, GPU, disco, rede
        Row {
            visible: root.barStyle === "bars"
            anchors.verticalCenter: parent.verticalCenter
            spacing: 3

            Repeater {
                model: root.gauges.length          // as mesmas barrinhas ficam, e só a altura anda

                Rectangle {
                    id: gauge
                    required property int index
                    readonly property var g: root.gauges[index]
                    visible: g.show
                    width: 4
                    height: root.fontSize + 1
                    radius: 2
                    color: root.track

                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: Math.max(2, gauge.height * Math.max(0, Math.min(1, gauge.g.v)))
                        radius: 2
                        color: root.barColor(gauge.g.l)
                        Behavior on height { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
                        Behavior on color { ColorAnimation { duration: 200 } }
                    }
                }
            }
        }

        // os sensores escolhidos no BArch Monitor
        Repeater {
            model: root.chosen
            Text {
                required property var modelData
                readonly property real high: root.chosenSaid.high[modelData.key] ?? NaN
                anchors.verticalCenter: parent.verticalCenter
                text: root.sensorText(modelData)
                color: high > 0 && root.chosenSaid.v[modelData.key] >= high ? root.crit : root.fg
                font.family: root.fontFamily
                font.pixelSize: root.fontSize
                font.features: { "tnum": 1 }
            }
        }

        // Estilo "numbers": porcentagens com ícones (o layout original)
        Row {
            visible: root.barStyle === "numbers"
            spacing: 10

            Row {
                spacing: 4
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.glyph(0xF0EE0)
                    color: root.levelColor(root.cpuLevel, root.dim)
                    font.family: root.fontFamily
                    font.pixelSize: root.fontSize + 1
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.pct(root.cpuUsage * 100)
                    color: root.levelColor(root.cpuLevel, root.fg)
                    font.family: root.fontFamily
                    font.pixelSize: root.fontSize
                }
            }
            Row {
                visible: root.hasGpu
                spacing: 4
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.glyph(0xF08AE)
                    color: root.levelColor(root.gpuLevel, root.dim)
                    font.family: root.fontFamily
                    font.pixelSize: root.fontSize + 1
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.pct(root.gpuUsage)
                    color: root.levelColor(root.gpuLevel, root.fg)
                    font.family: root.fontFamily
                    font.pixelSize: root.fontSize
                }
            }
            Row {
                spacing: 4
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.glyph(0xF035B)
                    color: root.levelColor(root.ramLevel, root.dim)
                    font.family: root.fontFamily
                    font.pixelSize: root.fontSize + 1
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.pct(root.memUsage * 100)
                    color: root.levelColor(root.ramLevel, root.fg)
                    font.family: root.fontFamily
                    font.pixelSize: root.fontSize
                }
            }
        }
    }

    MouseArea {
        id: barMouse
        anchors.fill: parent
        anchors.margins: -4
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onContainsMouseChanged: { hint.visible = false; containsMouse ? hintTimer.restart() : hintTimer.stop() }
        onClicked: mouse => {
            hintTimer.stop()
            hint.visible = false
            if (mouse.button === Qt.RightButton)
                Quickshell.execDetached(root.terminal)
            else
                Popups.toggle(popup)
        }
    }

    // ---------- mouse parado em cima: os nomes e os números ----------
    Timer { id: hintTimer; interval: 500; onTriggered: if (!popup.visible) hint.visible = true }
    PopupWindow {
        id: hint
        visible: false
        color: "transparent"
        anchor.item: root
        anchor.rect.x: root.width / 2
        anchor.rect.y: (root.height + root.island.height) / 2 + Theme.popupGap
        anchor.rect.width: 1
        anchor.rect.height: 1
        anchor.edges: Edges.Top | Edges.Left
        anchor.gravity: Edges.Bottom
        implicitWidth: hintText.implicitWidth + 24
        implicitHeight: hintText.implicitHeight + 14
        Rectangle {
            anchors.fill: parent
            radius: 8
            color: root.bg
            border.color: Theme.popupBorder
            border.width: Theme.popupBorderWidth
            Text {
                id: hintText
                anchors.centerIn: parent
                text: root.summary
                color: root.fg
                font.family: root.fontFamily
                font.pixelSize: root.fontSize - 1
            }
        }
    }

    // ---------- painel de detalhes ----------
    PopupWindow {
        id: popup
        PanelAnim { win: popup }
        // só um painel aberto por vez na barra
        Connections {
            target: popup
            function onVisibleChanged() { popup.visible ? Popups.opened(popup) : Popups.closed(popup) }
        }
        visible: false
        // ponto de ancoragem: canto inferior direito da ilha, popupGap abaixo dela;
        // o painel cresce para a esquerda e para baixo a partir dali
        anchor.item: root.island
        anchor.rect.x: root.island.width - Theme.popupInset
        anchor.rect.y: root.island.height + Theme.popupGap
        anchor.rect.width: 1
        anchor.rect.height: 1
        anchor.edges: Edges.Top | Edges.Left
        anchor.gravity: Edges.Bottom | Edges.Left
        implicitWidth: 280
        implicitHeight: panel.implicitHeight + 28
        color: "transparent"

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
                spacing: 8

                // --- CPU ---
                SectionTitle { widget: root; icon: root.glyph(0xF0EE0); title: "CPU" }
                StatRow {
                    widget: root
                    label: "Usage"
                    value: Math.round(root.cpuUsage * 100) + "%"
                    fraction: root.cpuUsage
                    tone: root.cpuLoadLevel
                }
                StatRow {
                    widget: root
                    label: "Temperature"
                    value: root.temp(root.cpuTemp)
                    fraction: root.cpuTemp < 0 ? -1 : root.cpuTemp / 95
                    tone: root.cpuTempLevel
                }

                // --- Memória ---
                SectionTitle { widget: root; icon: root.glyph(0xF035B); title: "Memory" }
                StatRow {
                    widget: root
                    label: "RAM"
                    value: root.gib(root.memUsed) + " / " + root.gib(root.memTotal) + " GB"
                    fraction: root.memUsage
                    tone: root.ramLevel
                }
                StatRow {
                    visible: root.swapTotal > 0
                    widget: root
                    label: "Swap"
                    value: root.gib(root.swapUsed) + " / " + root.gib(root.swapTotal) + " GB"
                    fraction: root.swapTotal > 0 ? root.swapUsed / root.swapTotal : 0
                }

                // --- GPU ---
                SectionTitle { visible: root.hasGpu; widget: root; icon: root.glyph(0xF08AE); title: "GPU" }
                StatRow {
                    visible: root.hasGpu
                    widget: root
                    label: "Usage"
                    value: Math.round(root.gpuUsage) + "%"
                    fraction: root.gpuUsage / 100
                }
                StatRow {
                    visible: root.hasGpu
                    widget: root
                    label: "Temperature"
                    value: root.temp(root.gpuTemp)
                    fraction: root.gpuTemp < 0 ? -1 : root.gpuTemp / 90
                    tone: root.gpuTempLevel
                }
                StatRow {
                    visible: root.hasGpu
                    widget: root
                    label: "VRAM"
                    value: (root.vramUsed / 1024).toFixed(1) + " / " + (root.vramTotal / 1024).toFixed(1) + " GB"
                    fraction: root.vramTotal > 0 ? root.vramUsed / root.vramTotal : 0
                }
                StatRow {
                    visible: root.hasGpu && root.gpuPower >= 0
                    widget: root
                    label: "Power"
                    value: Math.round(root.gpuPower) + (root.gpuPowerLimit > 0 ? " / " + Math.round(root.gpuPowerLimit) : "") + " W"
                    fraction: root.gpuPowerLimit > 0 ? root.gpuPower / root.gpuPowerLimit : -1
                }

                // --- Discos ---
                SectionTitle { visible: root.hasDisk; widget: root; icon: root.glyph(0xF02CA); title: "Disks" }
                StatRow {
                    visible: root.hasDisk
                    widget: root
                    label: "Read"
                    value: root.rate(root.diskRead)
                    fraction: root.diskFraction(root.diskRead)
                }
                StatRow {
                    visible: root.hasDisk
                    widget: root
                    label: "Written"
                    value: root.rate(root.diskWrite)
                    fraction: root.diskFraction(root.diskWrite)
                }
                StatRow {
                    visible: root.hasDisk
                    widget: root
                    label: "Busiest"
                    value: Math.round(root.diskBusy) + "%"
                    fraction: root.diskBusy / 100
                    tone: root.diskLevel
                }
                Text {
                    visible: root.hasDisk && root.diskLevel > 0
                    Layout.fillWidth: true
                    text: root.diskBusiest + (root.diskLevel === 2 ? "  ·  programs are waiting for it" : "")
                    color: root.levelColor(root.diskLevel, root.dim)
                    font.family: root.fontFamily
                    font.pixelSize: root.fontSize - 2
                    elide: Text.ElideRight
                }

                // --- Rede ---
                SectionTitle { visible: root.hasNet; widget: root; icon: root.glyph(0xF04E1); title: "Network" }
                StatRow {
                    visible: root.hasNet
                    widget: root
                    label: "Download"
                    value: root.rate(root.netRx) + "  ·  " + root.mbit(root.netRx)
                    fraction: root.netFraction(root.netRx)
                }
                StatRow {
                    visible: root.hasNet
                    widget: root
                    label: "Upload"
                    value: root.rate(root.netTx) + "  ·  " + root.mbit(root.netTx)
                    fraction: root.netFraction(root.netTx)
                }
                Text {
                    visible: root.hasNet
                    Layout.fillWidth: true
                    text: root.netIfaces.join(" + ") + "  ·  link " +
                          (root.netLinkMbps >= 1000 ? root.netLinkMbps / 1000 + " Gb/s" : root.netLinkMbps + " Mb/s")
                    color: root.dim
                    font.family: root.fontFamily
                    font.pixelSize: root.fontSize - 2
                    elide: Text.ElideRight
                }

                // --- rodapé ---
                Rectangle {
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    implicitHeight: 30
                    radius: 8
                    color: footMouse.containsMouse ? root.border : "transparent"

                    Text {
                        anchors.centerIn: parent
                        text: "Open BArch Monitor"
                        color: root.dim
                        font.family: root.fontFamily
                        font.pixelSize: root.fontSize - 1
                    }

                    MouseArea {
                        id: footMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            Popups.hide(popup)
                            Quickshell.execDetached(root.terminal)
                        }
                    }
                }
            }
        }
    }
}
