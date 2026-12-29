pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Quickshell.Io

// the graphics card (NVIDIA): live values from barch-sensors, the one reader of the machine (every second while the
// page is open; nvidia-smi on Windows), why the clock is held back, the offsets barch-gpu applied, what uses the VRAM, and the gpu.*
// and psu.* metrics barch-events keeps
Item {
    id: page
    property string range: "24h"
    readonly property var ranges: ["1h", "6h", "24h", "7d", "30d"]

    // ---------- live ----------
    readonly property var fields: [
        "utilization.gpu", "utilization.memory", "temperature.gpu", "temperature.gpu.tlimit", "fan.speed",
        "clocks.gr", "clocks.mem", "clocks.max.gr", "clocks.max.mem", "power.draw", "enforced.power.limit",
        "pstate", "pcie.link.gen.current", "pcie.link.width.current", "pcie.link.gen.max", "pcie.link.width.max",
        "memory.used", "memory.total", "utilization.encoder", "utilization.decoder",
        "clocks_event_reasons.sw_power_cap", "clocks_event_reasons.hw_slowdown",
        "clocks_event_reasons.hw_thermal_slowdown", "clocks_event_reasons.hw_power_brake_slowdown",
        "clocks_event_reasons.sw_thermal_slowdown", "clocks_event_reasons.gpu_idle"
    ]
    property var g: ({})              // field -> value of the last line
    property bool live: false
    property string info: ""          // name · VBIOS · driver
    property var offsets: []          // barch-gpu status lines
    property var procs: []            // nvidia-smi pmon
    // the last two minutes, for the live charts
    readonly property int keep: 120
    property var hist: ({ util: [], mem: [], temp: [], power: [], clock: [] })
    property real liveNow: Date.now() / 1000

    function num(k) { const v = parseFloat(g[k]); return isNaN(v) ? null : v }
    function n(v, d) { return v === null || v === undefined ? "—" : Number(v).toFixed(d === undefined ? 0 : d) }
    function active(k) { return g[k] === "Active" }
    readonly property var limits: [
        { k: "clocks_event_reasons.sw_power_cap", label: "power limit", bad: false, tip: "the card reached its power limit (normal under full load)" },
        { k: "clocks_event_reasons.hw_slowdown", label: "HW slowdown", bad: true, tip: "the board slowed the clock: heat or a power input out of range" },
        { k: "clocks_event_reasons.hw_thermal_slowdown", label: "HW thermal", bad: true, tip: "too hot: the hardware is holding the clock down" },
        { k: "clocks_event_reasons.hw_power_brake_slowdown", label: "power brake", bad: true, tip: "the power supply asked the card to brake (external signal)" },
        { k: "clocks_event_reasons.sw_thermal_slowdown", label: "thermal", bad: true, tip: "the driver is holding the clock down for temperature" },
        { k: "clocks_event_reasons.gpu_idle", label: "idle", bad: false, tip: "nothing to do: the clock is low on purpose" }
    ]
    readonly property var activeLimits: limits.filter(l => active(l.k))
    function tempTint(t) { return t === null ? Ui.text : t >= 83 ? Ui.red : t >= 75 ? Ui.yellow : Ui.text }

    function push(key, v) {
        const t = Date.now() / 1000
        const a = (hist[key] || []).concat(v === null ? [] : [{ t: t, v: v }]).filter(p => p.t > t - keep)
        const h = Object.assign({}, hist); h[key] = a; hist = h
    }

    Process {
        id: smi
        running: Store.active && !restart.running
        readonly property bool shared: Qt.platform.os === "linux"
        command: shared ? [Store.repo + "/control/build/linux/barch-sensors", "--follow", "card", "1000", "BArch Control, the graphics card"]
            : ["nvidia-smi", "--query-gpu=" + page.fields.join(","), "--format=csv,noheader,nounits", "-lms", "1000"]
        stdout: SplitParser {
            onRead: line => {
                let o = {}
                if (smi.shared) {
                    o = JSON.parse(line)
                    if (o["utilization.gpu"] === undefined) return
                } else {
                    const f = line.split(",").map(s => s.trim())
                    if (f.length !== page.fields.length) return
                    page.fields.forEach((k, i) => o[k] = f[i])
                }
                page.g = o
                page.live = true
                page.liveNow = Date.now() / 1000
                page.push("util", page.num("utilization.gpu"))
                page.push("mem", page.num("utilization.memory"))
                page.push("temp", page.num("temperature.gpu"))
                page.push("power", page.num("power.draw"))
                page.push("clock", page.num("clocks.gr"))
            }
        }
        // the driver went away (an update, a resume): try again
        onExited: { page.live = false; restart.start() }
    }
    Timer { id: restart; interval: 5000 }

    function refreshStatic() {
        Store.run(["nvidia-smi", "--query-gpu=name,vbios_version,driver_version", "--format=csv,noheader"], out => {
            const f = out.trim().split(",").map(s => s.trim())
            if (f.length === 3) page.info = f[0] + "  ·  VBIOS " + f[1] + "  ·  driver " + f[2]
        })
        Store.run(["sh", "-c", "command -v barch-gpu >/dev/null && barch-gpu status"], out => {
            page.offsets = out.trim().split("\n").slice(1).filter(l => /^P\d+:/.test(l))
        })
    }
    function refreshProcs() {
        // pmon: gpu pid type sm mem enc dec jpg ofa fb ccpm command
        Store.run(["nvidia-smi", "pmon", "-c", "1", "-s", "um"], out => {
            const rows = []
            for (const l of out.split("\n")) {
                if (!l.trim() || l.startsWith("#")) continue
                const c = l.trim().split(/\s+/)
                if (c.length < 12) continue
                const v = x => x === "-" ? null : parseFloat(x)
                rows.push({ pid: c[1], type: c[2] === "C" ? "compute" : c[2] === "G" ? "graphics" : c[2],
                            sm: v(c[3]), enc: v(c[5]), dec: v(c[6]), fb: v(c[9]) || 0, name: c.slice(11).join(" ") })
            }
            // one row per process name: Quickshell runs a few
            const by = {}
            for (const r of rows) {
                const k = r.name
                if (!by[k]) by[k] = Object.assign({ count: 0 }, r, { fb: 0, sm: null })
                by[k].count++
                by[k].fb += r.fb
                if (r.sm !== null) by[k].sm = (by[k].sm || 0) + r.sm
            }
            page.procs = Object.values(by).sort((a, b) => b.fb - a.fb)
        })
    }
    Timer { interval: 3000; running: Store.active; repeat: true; triggeredOnStart: true; onTriggered: page.refreshProcs() }
    Component.onCompleted: refreshStatic()

    // which of the PSU's two 12V-2x6 outputs the GPU hangs on (agent/psu.py samples only those with current)
    readonly property int gpuCable: {
        const last = c => { const m = Store.metricList.find(x => x.metric === "psu.c" + c + ".max"); return m ? m.ts || 1 : 0 }
        return last(2) > last(1) ? 2 : 1
    }

    component Tile: Rectangle {
        id: tile
        property string label: ""
        property string value: ""
        property string sub: ""
        property real fraction: -1
        property color tint: Ui.text
        width: 196; height: 80; radius: Ui.radius
        color: Ui.sunken; border.width: 1; border.color: Ui.surface
        ColumnLayout {
            anchors.fill: parent; anchors.margins: 10; spacing: 1
            Text { text: tile.label; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
            Text { text: tile.value; color: tile.tint; font.family: Ui.font; font.pixelSize: Ui.fontSize + 3; font.bold: true; elide: Text.ElideRight; Layout.fillWidth: true }
            Text { text: tile.sub; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 3; elide: Text.ElideRight; Layout.fillWidth: true }
            Rectangle {
                visible: tile.fraction >= 0
                Layout.fillWidth: true; Layout.topMargin: 3; height: 4; radius: 2; color: Ui.surface
                Rectangle { width: parent.width * Math.min(1, Math.max(0, tile.fraction)); height: parent.height; radius: 2; color: tile.tint === Ui.text ? Ui.accent : tile.tint }
            }
        }
    }
    component LiveChart: Card {
        id: lc
        property var series: []
        property string unit: ""
        property real fixedMin: NaN
        property real fixedMax: NaN
        Layout.alignment: Qt.AlignTop
        Chart { Layout.fillWidth: true; implicitHeight: 150; series: lc.series; unit: lc.unit; fixedMin: lc.fixedMin; fixedMax: lc.fixedMax
                from: page.liveNow - page.keep; to: page.liveNow }
        RowLayout {
            spacing: 14
            visible: lc.series.length > 1
            Repeater {
                model: lc.series
                RowLayout {
                    id: key
                    required property var modelData
                    spacing: 5
                    Rectangle { width: 10; height: 3; radius: 1; color: key.modelData.color }
                    Text { text: key.modelData.label; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 3 }
                }
            }
        }
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: parent.width
            spacing: 12

            // ---------- now ----------
            Card {
                Layout.margins: 12; Layout.bottomMargin: 0
                title: page.info || "GPU"
                subtitle: page.live ? "live, every second" : "the card is not answering: the driver may be loading, or barch-sensors is not running"
                Flow {
                    Layout.fillWidth: true
                    spacing: 10
                    Tile {
                        label: "Load"
                        value: page.n(page.num("utilization.gpu")) + " %"
                        sub: "memory controller " + page.n(page.num("utilization.memory")) + " %"
                        fraction: (page.num("utilization.gpu") || 0) / 100
                    }
                    Tile {
                        label: "Temperature"
                        value: page.n(page.num("temperature.gpu")) + " °C"
                        sub: page.num("temperature.gpu.tlimit") !== null ? page.n(page.num("temperature.gpu.tlimit")) + " °C below the slowdown point" : ""
                        tint: page.tempTint(page.num("temperature.gpu"))
                        fraction: (page.num("temperature.gpu") || 0) / 90
                    }
                    Tile {
                        label: "Power"
                        value: page.n(page.num("power.draw")) + " W"
                        sub: "limit " + page.n(page.num("enforced.power.limit")) + " W"
                        fraction: (page.num("power.draw") || 0) / (page.num("enforced.power.limit") || 1)
                    }
                    Tile {
                        label: "Core clock"
                        value: page.n(page.num("clocks.gr")) + " MHz"
                        sub: "max " + page.n(page.num("clocks.max.gr")) + " MHz  ·  " + (page.g.pstate || "—")
                        fraction: (page.num("clocks.gr") || 0) / (page.num("clocks.max.gr") || 1)
                    }
                    Tile {
                        label: "Memory clock"
                        value: page.n(page.num("clocks.mem")) + " MHz"
                        sub: "max " + page.n(page.num("clocks.max.mem")) + " MHz"
                        fraction: (page.num("clocks.mem") || 0) / (page.num("clocks.max.mem") || 1)
                    }
                    Tile {
                        label: "VRAM"
                        value: page.n((page.num("memory.used") || 0) / 1024, 1) + " GB"
                        sub: "of " + page.n((page.num("memory.total") || 0) / 1024, 1) + " GB"
                        fraction: (page.num("memory.used") || 0) / (page.num("memory.total") || 1)
                    }
                    Tile {
                        label: "Fan"
                        value: page.num("fan.speed") === null ? "—" : page.num("fan.speed") === 0 ? "stopped" : page.n(page.num("fan.speed")) + " %"
                        sub: page.num("fan.speed") === 0 ? "zero RPM mode, cool enough" : "of its top speed"
                        fraction: (page.num("fan.speed") || 0) / 100
                    }
                    Tile {
                        label: "PCIe"
                        value: "Gen " + (page.g["pcie.link.gen.current"] || "—") + " x" + (page.g["pcie.link.width.current"] || "—")
                        sub: "up to Gen " + (page.g["pcie.link.gen.max"] || "—") + " x" + (page.g["pcie.link.width.max"] || "—") + "  ·  drops when idle"
                        tint: page.g["pcie.link.width.current"] && page.g["pcie.link.width.current"] !== page.g["pcie.link.width.max"] ? Ui.yellow : Ui.text
                    }
                    Tile {
                        label: "Video engines"
                        value: "enc " + page.n(page.num("utilization.encoder")) + " %  ·  dec " + page.n(page.num("utilization.decoder")) + " %"
                        sub: "NVENC (replay, OBS)  ·  NVDEC (mpv)"
                    }
                }
                RowLayout {
                    spacing: 6
                    Text { text: "Clock held back by"; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
                    Text { visible: page.activeLimits.length === 0; text: "nothing"; color: Ui.green; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
                    Repeater {
                        model: page.activeLimits
                        Badge { required property var modelData; text: modelData.label; tip: modelData.tip; tint: modelData.bad ? Ui.red : Ui.subtext }
                    }
                }
            }

            // ---------- last two minutes ----------
            GridLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 12; Layout.rightMargin: 12
                columns: width > 1100 ? 3 : 1
                columnSpacing: 12; rowSpacing: 12
                LiveChart { title: "Load, last 2 min"; unit: "%"; fixedMin: 0; fixedMax: 100
                            series: [{ label: "GPU", color: Ui.parts.gpu, points: page.hist.util }, { label: "memory", color: Ui.parts.memory, points: page.hist.mem }] }
                LiveChart { title: "Temperature, last 2 min"; unit: "°C"; series: [{ label: "GPU", color: Ui.parts.gpu, points: page.hist.temp }] }
                LiveChart { title: "Power, last 2 min"; unit: "W"; fixedMin: 0; series: [{ label: "GPU", color: Ui.parts.gpu, points: page.hist.power }] }
            }

            // ---------- processes and tuning ----------
            GridLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 12; Layout.rightMargin: 12
                columns: width > 1100 ? 2 : 1
                columnSpacing: 12; rowSpacing: 12
                Card {
                    id: procCard
                    Layout.alignment: Qt.AlignTop
                    title: "Using the card"
                    subtitle: "VRAM per program (nvidia-smi pmon, every 3 s)"
                    readonly property real most: page.procs.length ? Math.max(1, page.procs[0].fb) : 1
                    Text { visible: page.procs.length === 0; text: "nothing"; color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
                    Repeater {
                        model: page.procs
                        RowLayout {
                            id: prow
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 10
                            Text { Layout.preferredWidth: 150; text: prow.modelData.name + (prow.modelData.count > 1 ? " ×" + prow.modelData.count : ""); color: Ui.text; font.family: Ui.monoFont; font.pixelSize: Ui.fontSize - 2; elide: Text.ElideRight }
                            Badge { text: prow.modelData.type; tint: prow.modelData.type === "compute" ? Ui.yellow : Ui.accent }
                            Rectangle {
                                Layout.fillWidth: true; height: 8; radius: 4; color: Ui.sunken
                                Rectangle { width: parent.width * Math.max(0.01, prow.modelData.fb / procCard.most); height: parent.height; radius: 4; color: Ui.accent }
                            }
                            Text { Layout.preferredWidth: 70; horizontalAlignment: Text.AlignRight; text: prow.modelData.fb >= 1024 ? page.n(prow.modelData.fb / 1024, 1) + " GB" : prow.modelData.fb + " MB"; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
                            Text { Layout.preferredWidth: 50; horizontalAlignment: Text.AlignRight; text: prow.modelData.sm === null ? "" : prow.modelData.sm + " %"; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
                        }
                    }
                }
                Card {
                    Layout.alignment: Qt.AlignTop
                    title: "Tuning"
                    subtitle: page.offsets.length ? "offsets barch-gpu applied at boot (docs/machine.md \"GPU tuning\")" : "barch-gpu is not installed or did not answer"
                    Repeater {
                        model: page.offsets
                        Text { required property var modelData; text: modelData; color: Ui.text; font.family: Ui.monoFont; font.pixelSize: Ui.fontSize - 2 }
                    }
                }
            }

            // ---------- history ----------
            RowLayout {
                Layout.leftMargin: 12; Layout.rightMargin: 12
                spacing: 6
                Text { text: "History"; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
                Repeater {
                    model: page.ranges
                    UiButton { required property var modelData; label: modelData; small: true; primary: page.range === modelData; onClicked: page.range = modelData }
                }
                Item { Layout.fillWidth: true }
                Text { text: "barch-events, every 30 s"; color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 3 }
            }
            GridLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 12; Layout.rightMargin: 12; Layout.bottomMargin: 12
                columns: width > 1100 ? 2 : 1
                columnSpacing: 12; rowSpacing: 12
                MetricChart { range: page.range; title: "Temperature"; unit: "°C"; metrics: ["gpu.temp"]; labels: ["GPU"] }
                MetricChart { range: page.range; title: "Load"; unit: "%"; fixedMin: 0; fixedMax: 100; metrics: ["gpu.util", "gpu.vram_pct", "gpu.fan"]; labels: ["GPU", "VRAM", "fan"] }
                MetricChart { range: page.range; title: "Power"; unit: "W"; fixedMin: 0; metrics: ["gpu.power", "psu.c" + page.gpuCable + ".watts"]; labels: ["GPU (its own reading)", "12V-2x6 cable (PSU)"] }
                MetricChart { range: page.range; title: "Clocks"; unit: "MHz"; fixedMin: 0; metrics: ["gpu.clock", "gpu.mem_clock"]; labels: ["core", "memory"] }
                MetricChart { range: page.range; title: "12V-2x6 cable, per wire"; unit: "A"; fixedMin: 0; metrics: [1, 2, 3, 4, 5, 6].map(i => "psu.c" + page.gpuCable + ".p" + i); labels: ["1", "2", "3", "4", "5", "6"] }
            }
        }
    }
}
