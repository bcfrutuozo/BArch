pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Machine

// everything over time, from the collector: this PC under both its systems, the NAS, the firewalls, and what happened
Item {
    id: page
    property string range: "24h"
    readonly property var ranges: ["1h", "6h", "24h", "7d", "30d", "1y"]
    readonly property int span: parseInt(range) * ({ h: 3600, d: 86400, y: 366 * 86400 })[range.slice(-1)]
    readonly property var seriesColors: [Ui.accent, Ui.green, Ui.yellow, Ui.red, Ui.text, Ui.overlay]
    readonly property var mine: Store.metricList.filter(m => m.source === Report.host)
    readonly property real lastMine: mine.reduce((t, m) => Math.max(t, m.ts), 0)
    readonly property var sources: Array.from(new Set(Store.metricList.map(m => m.source)))
    // which of the PSU's two 12V-2x6 outputs the GPU hangs on (only those with current are sent)
    readonly property int gpuCable: {
        const last = n => { const m = mine.find(x => x.metric === "psu.c" + n + ".max"); return m ? m.ts : 0 }
        return last(2) > last(1) ? 2 : 1
    }
    onRangeChanged: Store.eventsRange = range

    component MetricChart: Card {
        id: mc
        property string source: Report.host
        property var metrics: []
        property var labels: []
        property bool peaks: false          // the maximum of each moment, not its average
        property string unit: ""
        property real fixedMin: NaN
        property real fixedMax: NaN
        property int decimals: 1
        property var series: []
        property real axisFrom: NaN
        property real axisTo: NaN
        property int pending: 0
        property int generation: 0
        Layout.alignment: Qt.AlignTop
        // loads overlap: only the newest one publishes, with all of its answers in
        function load() {
            const mine = ++generation
            const list = metrics, out = new Array(list.length)
            const to = Date.now() / 1000, from = to - page.span
            let left = list.length
            pending = left
            if (left === 0) { series = []; return }
            list.forEach((m, i) => Store.seriesOf(source, m, page.range, d => {
                if (mine !== generation) return
                out[i] = { label: labels[i] || m, color: page.seriesColors[i % page.seriesColors.length],
                           points: (d.points || []).map(p => ({ t: p.t, v: peaks ? p.max : p.v })) }
                pending = --left
                if (left === 0) { axisFrom = from; axisTo = to; series = out }
            }))
        }
        Component.onCompleted: load()
        onMetricsChanged: load()
        onSourceChanged: load()
        Connections { target: page; function onRangeChanged() { mc.load() } }
        Connections { target: Store; function onStatusChanged() { if (mc.pending === 0) mc.load() } }
        Chart { Layout.fillWidth: true; series: mc.series; unit: mc.unit; decimals: mc.decimals; fixedMin: mc.fixedMin; fixedMax: mc.fixedMax; from: mc.axisFrom; to: mc.axisTo; padL: 56 }
        RowLayout {
            spacing: 14
            visible: mc.series.length > 1
            Repeater {
                model: mc.series
                RowLayout {
                    id: legend
                    required property var modelData
                    spacing: 5
                    Rectangle { width: 10; height: 3; radius: 1; color: legend.modelData.color }
                    Text { text: legend.modelData.label; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 3 }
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

            Card {
                Layout.margins: 12; Layout.bottomMargin: 0
                title: "This PC  ·  " + Report.host
                subtitle: page.lastMine ? "last heard of " + Store.ago(page.lastMine * 1000) : "nothing received yet"
                RowLayout {
                    visible: Report.available
                    Layout.fillWidth: true
                    spacing: 14
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Text { Layout.fillWidth: true; text: "Send the power supply's readings to the NAS, and notify"; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize }
                        Text {
                            Layout.fillWidth: true; wrapMode: Text.Wrap
                            text: (Report.enabled && !Report.running ? "The service is not running. " : "") + "Read every 5 s, sent once a minute, with this window closed too and at every logon. What happens to the NAS and the firewalls comes back as Windows notifications."
                            color: Report.enabled && !Report.running ? Ui.red : Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2
                        }
                    }
                    UiButton { visible: Report.enabled && !Report.running; label: "Start"; small: true; onClicked: Report.setEnabled(true) }
                    UiSwitch { checked: Report.enabled; onToggled: v => Report.setEnabled(v) }
                }
                // which system it was running
                Rectangle {
                    id: strip
                    readonly property real to: Date.now() / 1000
                    readonly property var rows: Store.spans.filter(x => x.host === Report.host)
                    visible: rows.length > 0
                    Layout.fillWidth: true
                    implicitHeight: 14; radius: 4
                    color: Ui.sunken
                    clip: true
                    Repeater {
                        model: strip.rows
                        Rectangle {
                            id: piece
                            required property var modelData
                            readonly property real a: Math.max(0, 1 - (strip.to - modelData.start) / page.span)
                            readonly property real b: Math.min(1, 1 - (strip.to - modelData.end) / page.span)
                            x: strip.width * a
                            width: Math.max(2, strip.width * (b - a))
                            visible: b > 0
                            height: strip.height
                            color: modelData.system === "linux" ? Ui.green : Ui.accent
                            MouseArea { id: pm; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
                            Tip { text: piece.modelData.system + "  ·  " + Qt.formatDateTime(new Date(piece.modelData.start * 1000), "dd/MM HH:mm") + " – " + Qt.formatDateTime(new Date(piece.modelData.end * 1000), "dd/MM HH:mm"); when: pm.containsMouse }
                        }
                    }
                }
                RowLayout {
                    visible: strip.visible
                    spacing: 14
                    Repeater {
                        model: [{ label: "Windows", tint: Ui.accent }, { label: "Linux", tint: Ui.green }]
                        RowLayout {
                            id: key
                            required property var modelData
                            spacing: 5
                            Rectangle { width: 10; height: 3; radius: 1; color: key.modelData.tint }
                            Text { text: key.modelData.label; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 3 }
                        }
                    }
                }
            }

            RowLayout {
                Layout.leftMargin: 14; Layout.rightMargin: 12
                spacing: 6
                Text { text: "Range"; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
                Repeater {
                    model: page.ranges
                    UiButton { required property var modelData; label: modelData; small: true; primary: page.range === modelData; onClicked: page.range = modelData }
                }
                Item { Layout.fillWidth: true }
                Text { text: "samples for a week, hourly averages after that"; color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 3 }
            }

            GridLayout {
                Layout.leftMargin: 12; Layout.rightMargin: 12
                columns: width > 900 ? 2 : 1
                columnSpacing: 12; rowSpacing: 12
                uniformCellWidths: true
                MetricChart { title: "Power"; subtitle: "this PC"; unit: "W"; decimals: 0; metrics: ["psu.in_w", "psu.out_w", "psu.c" + page.gpuCable + ".watts"]; labels: ["from the wall", "to the PC", "GPU cable"] }
                MetricChart { title: "Power, peaks"; subtitle: "the highest reading of each moment"; peaks: true; unit: "W"; decimals: 0; metrics: ["psu.out_w", "psu.c" + page.gpuCable + ".watts"]; labels: ["to the PC", "GPU cable"] }
                MetricChart { title: "GPU cable, per wire"; subtitle: "peaks; a wire is rated 9.5 A"; peaks: true; unit: "A"; decimals: 2; metrics: [1, 2, 3, 4, 5, 6].map(i => "psu.c" + page.gpuCable + ".p" + i); labels: ["1", "2", "3", "4", "5", "6"] }
                MetricChart { title: "Power supply temperature"; unit: "°C"; decimals: 0; metrics: ["psu.temp"] }
                MetricChart { title: "GPU clock"; subtitle: "this PC, read every second"; unit: "MHz"; decimals: 0; metrics: ["gpu.clock"]; labels: ["core"] }
                MetricChart { title: "GPU clock, peaks"; subtitle: "the highest reading of each moment"; peaks: true; unit: "MHz"; decimals: 0; metrics: ["gpu.clock"]; labels: ["core"] }
                MetricChart { title: "GPU power and temperature"; unit: ""; decimals: 0; metrics: ["gpu.power", "gpu.temp", "gpu.util"]; labels: ["W", "°C", "use %"] }
                MetricChart { title: "GPU driver errors"; subtitle: "nvlddmkm errors and recoveries (Display 4101), per moment"; peaks: true; unit: ""; fixedMin: 0; decimals: 0; metrics: ["gpu.errors"]; labels: ["errors"] }
                MetricChart { title: "NAS load"; source: "nas"; unit: "%"; fixedMin: 0; fixedMax: 100; metrics: ["nas.cpu.pct", "nas.ram.pct"]; labels: ["cpu", "ram"] }
                MetricChart { title: "NAS, hottest disk"; source: "nas"; unit: "°C"; metrics: ["nas.disk.temp"] }
                MetricChart {
                    id: any
                    title: "Any metric"
                    source: "nas"
                    property string metric: "nas.array.pct"
                    metrics: [metric]
                    headerItems: [
                        UiCombo {
                            entries: page.sources.map(s => ({ value: s, label: s })); value: any.source
                            onPicked: v => { const m = Store.metricList.filter(x => x.source === v)[0]; any.source = v; if (m) any.metric = m.metric }
                        },
                        UiCombo { entries: Store.metricList.filter(m => m.source === any.source).map(m => ({ value: m.metric, label: m.metric })); value: any.metric; onPicked: v => any.metric = v }
                    ]
                }
            }

            Card {
                Layout.margins: 12; Layout.topMargin: 0
                title: "Events"
                subtitle: "the NAS and the firewalls, kept for 180 days"
                Text { visible: Store.events.length === 0; text: "none in this range"; color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
                Repeater {
                    model: Store.events
                    RowLayout {
                        id: ev
                        required property var modelData
                        readonly property var d: modelData.data
                        spacing: 10
                        Text { Layout.preferredWidth: 90; text: Qt.formatDateTime(new Date(ev.modelData.ts * 1000), "dd/MM HH:mm"); color: Ui.overlay; font.family: Ui.monoFont; font.pixelSize: Ui.fontSize - 2 }
                        Badge { text: ev.modelData.event; tint: /\.(down|auth|disk)$/.test(ev.modelData.event) ? Ui.red : /\.up$/.test(ev.modelData.event) ? Ui.green : Ui.yellow }
                        Text {
                            Layout.fillWidth: true; elide: Text.ElideRight
                            text: Object.keys(ev.d).filter(k => k !== "text").map(k => k + " " + ev.d[k]).join("  ·  ")
                            color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1
                        }
                    }
                }
            }
        }
    }
}
