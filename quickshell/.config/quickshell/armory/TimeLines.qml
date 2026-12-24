// TimeLines.qml — the deep dive's chart: some players' lines over the fight, the moments worth a mark, and a stretch chosen by
// dragging. Its left margin and its times are the same as Lanes.qml's, so what is under it lines up.
pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: chart
    property var lines: []                           // [{ name, color, dash: 0..2, points: [a number each second] }]
    property var marks: []                           // [{ t, color }]
    property real from: 0
    property real to: 60
    property real hoverT: -1
    property real padL: 150
    readonly property real padR: 8
    readonly property real padB: 20
    property var num: v => String(Math.round(v))
    property var clock: t => String(Math.round(t))
    property real grabbed: -1                        // where a drag began, in seconds
    signal hovered(real t)
    signal chosen(real a, real b)
    implicitHeight: 280

    readonly property real most: {
        let m = 1
        for (const l of lines) for (let i = Math.max(0, Math.floor(from)); i < Math.min(l.points.length, Math.ceil(to)); i++) if (l.points[i] > m) m = l.points[i]
        return m * 1.05
    }
    function place(t) { return padL + (t - from) / Math.max(1, to - from) * (width - padL - padR) }
    function moment(px) { return Math.max(from, Math.min(to, from + (px - padL) / Math.max(1, width - padL - padR) * (to - from))) }
    function css(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }
    onLinesChanged: canvas.requestPaint()
    onMarksChanged: canvas.requestPaint()
    onFromChanged: canvas.requestPaint()
    onToChanged: canvas.requestPaint()
    onMostChanged: canvas.requestPaint()
    Connections { target: Ui; function onThemeChanged() { canvas.requestPaint() } }

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const h = height - chart.padB, y = v => 6 + (h - 6) * (1 - v / chart.most)
            ctx.font = "11px '" + Ui.font + "'"
            ctx.textBaseline = "middle"
            ctx.lineWidth = 1
            for (let i = 0; i <= 4; i++) {
                const v = chart.most * i / 4, yy = Math.round(y(v)) + 0.5
                ctx.strokeStyle = chart.css(Ui.text, 0.08)
                ctx.beginPath(); ctx.moveTo(chart.padL, yy); ctx.lineTo(width - chart.padR, yy); ctx.stroke()
                ctx.fillStyle = Ui.subtext
                ctx.textAlign = "right"
                ctx.fillText(chart.num(v), chart.padL - 8, yy)
            }
            const span = chart.to - chart.from, step = [1, 2, 5, 10, 15, 30, 60, 120, 300, 600].find(s => span / s <= Math.max(3, (width - chart.padL) / 70)) ?? 1200
            ctx.textAlign = "center"
            for (let at = Math.ceil(chart.from / step) * step; at <= chart.to; at += step) ctx.fillText(chart.clock(at), Math.min(width - 16, chart.place(at)), height - chart.padB / 2)
            for (const m of chart.marks) {
                if (m.t < chart.from || m.t > chart.to) continue
                ctx.strokeStyle = chart.css(m.color, 0.55)
                ctx.setLineDash([3, 3])
                ctx.beginPath(); ctx.moveTo(chart.place(m.t), 6); ctx.lineTo(chart.place(m.t), h); ctx.stroke()
            }
            ctx.lineJoin = "round"
            for (const l of chart.lines) {
                ctx.strokeStyle = l.color
                ctx.lineWidth = l.first ? 2.4 : 1.6
                ctx.setLineDash([[], [7, 4], [2, 3]][l.dash] ?? [])
                ctx.beginPath()
                let on = false
                for (let i = Math.max(0, Math.floor(chart.from)); i < l.points.length && i <= Math.ceil(chart.to); i++) {
                    const px = Math.max(chart.padL, Math.min(width - chart.padR, chart.place(i + 0.5)))
                    if (on) ctx.lineTo(px, y(l.points[i])); else ctx.moveTo(px, y(l.points[i]))
                    on = true
                }
                ctx.stroke()
            }
        }
    }
    Rectangle { visible: chart.hoverT >= chart.from && chart.hoverT <= chart.to; x: chart.place(chart.hoverT); y: 6; width: 1; height: chart.height - chart.padB - 6; color: Ui.text; opacity: 0.35 }
    Rectangle {
        visible: chart.grabbed >= 0
        x: chart.place(Math.min(chart.grabbed, chart.hoverT)); y: 6
        width: Math.abs(chart.place(chart.hoverT) - chart.place(chart.grabbed)); height: chart.height - chart.padB - 6
        color: Ui.accent; opacity: 0.18
    }
    // what each line says under the pointer
    Rectangle {
        id: told
        readonly property int second: Math.floor(chart.hoverT)
        visible: over.containsMouse && chart.hoverT >= 0 && chart.lines.length > 0
        readonly property real at: chart.place(chart.hoverT)
        x: at + 14 + width > chart.width ? at - width - 14 : at + 14
        y: 10
        width: list.implicitWidth + 20; height: list.implicitHeight + 14
        radius: Ui.radius
        color: Ui.raised
        border.width: 1
        border.color: Ui.surface
        Column {
            id: list
            x: 10; y: 7
            spacing: 3
            Label { text: chart.clock(told.second); color: Ui.subtext; font.pixelSize: Ui.fontSize - 1 }
            Repeater {
                model: told.visible ? chart.lines : []
                Row {
                    id: one
                    required property var modelData
                    spacing: 7
                    Rectangle { width: 10; height: 3; radius: 1; color: one.modelData.color; anchors.verticalCenter: parent.verticalCenter }
                    Label { text: one.modelData.name + "  " + chart.num(one.modelData.points[told.second] ?? 0); font.pixelSize: Ui.fontSize; font.bold: one.modelData.first ?? false }
                }
            }
        }
    }
    MouseArea {
        id: over
        anchors { fill: parent; leftMargin: chart.padL }
        hoverEnabled: true
        preventStealing: true
        cursorShape: Qt.CrossCursor
        onPositionChanged: m => chart.hovered(chart.moment(m.x + chart.padL))
        onExited: if (!pressed) chart.hovered(-1)
        onPressed: m => { const t = chart.moment(m.x + chart.padL); chart.hovered(t); chart.grabbed = t }
        onReleased: m => {
            const a = Math.min(chart.grabbed, chart.moment(m.x + chart.padL)), b = Math.max(chart.grabbed, chart.moment(m.x + chart.padL))
            chart.grabbed = -1
            if (b - a >= 2) chart.chosen(Math.floor(a), Math.ceil(b))
        }
        onCanceled: chart.grabbed = -1
    }
}
