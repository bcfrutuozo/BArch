pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// a card with a chart of some metrics.db metrics over `range` ("1h", "24h", "7d"...): the History and
// GPU pages. Loads again when the range changes and when Store's summary is refreshed.
Card {
    id: mc
    property var metrics: []
    property var labels: []
    property string unit: ""
    property string range: "24h"
    property real fixedMin: NaN
    property real fixedMax: NaN
    property var series: []
    property int pending: 0
    property real axisFrom: NaN
    property real axisTo: NaN
    property int generation: 0
    readonly property var seriesColors: [Ui.accent, Ui.green, Ui.yellow, Ui.red, Ui.overlay, Ui.text]
    Layout.alignment: Qt.AlignTop

    // "24h" -> seconds: the chart spans the whole range, the data sitting where it belongs in it
    function spanOf(r) { return parseInt(r) * (r.slice(-1) === "d" ? 86400 : 3600) }
    // loads overlap (creation, a new range, every refresh of the summary): only the newest one may
    // publish, and only when all of its own answers are in, or a chart is left with a series missing
    function load() {
        if (!metrics.length) { series = []; return }
        const mine = ++generation
        const out = new Array(metrics.length)
        const to = Date.now() / 1000, from = to - spanOf(range)
        let left = metrics.length
        pending = left
        metrics.forEach((m, i) => Store.series(m, mc.range, d => {
            if (mine !== mc.generation) return
            out[i] = { label: mc.labels[i] || m, color: mc.seriesColors[i % mc.seriesColors.length], points: d.points || [] }
            mc.pending = --left
            if (left === 0) { mc.axisFrom = from; mc.axisTo = to; mc.series = out }
        }))
    }
    Component.onCompleted: load()
    onRangeChanged: load()
    onMetricsChanged: load()
    Connections { target: Store; function onSummaryChanged() { if (mc.pending === 0) mc.load() } }

    Chart { Layout.fillWidth: true; series: mc.series; unit: mc.unit; fixedMin: mc.fixedMin; fixedMax: mc.fixedMax; from: mc.axisFrom; to: mc.axisTo }
    RowLayout {
        spacing: 14
        visible: mc.series.length > 1
        Repeater {
            model: mc.series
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
