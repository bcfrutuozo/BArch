pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// a line chart on a Canvas: series = [{ label, color, points: [{ t, v }] }], theme colors, hover readout.
// `format` (v => text) replaces the number + unit of the axis and the readout (bytes, rates).
// The lines are a picture, painted again only when they change; the pointer is items over it, so that moving it costs nothing
// however many charts show the same moment.
// `from`/`to` pin the time axis to a period (the data then sits where it belongs in it, however short),
// `markT` draws a dashed line at a moment with `markLabel` (where the data begins).
Item {
    id: chart
    property var series: []
    property string unit: ""
    property real fixedMin: NaN          // set both to pin the y axis (percentages: 0..100)
    property real fixedMax: NaN
    property int decimals: 1
    property var format: null
    property real least: unit === "°C" ? 10 : 0          // the smallest height the y axis is worth: a temperature that moves half a degree is a flat line, not a mountain
    property real gap: 0                 // seconds between two samples past which the line breaks; 0: a few times their usual spacing
    property bool seconds: false         // the moment under the pointer with its seconds
    property var timeFormat: null        // (t => text) replaces the clock of the time axis: a fight's own seconds
    property real from: NaN
    property real to: NaN
    property real markT: NaN
    property string markLabel: ""
    property real moment: NaN            // charts side by side: the pointer over one (`looked`) shows the same moment in all
    signal looked(real t)                // NaN when it leaves
    readonly property bool pinned: !isNaN(from) && !isNaN(to) && to > from
    implicitHeight: 190

    property real padL: 46
    readonly property real padR: 10
    readonly property real padT: 8
    readonly property real padB: 22
    property int hoverX: -1

    readonly property var bounds: {
        let lo = Infinity, hi = -Infinity, t0 = Infinity, t1 = -Infinity
        for (const s of lines) for (const p of s.pts) {
            if (p.v < lo) lo = p.v
            if (p.v > hi) hi = p.v
            if (p.t < t0) t0 = p.t
            if (p.t > t1) t1 = p.t
        }
        if (!isFinite(lo)) return null
        if (!isNaN(fixedMin) && !isNaN(fixedMax)) { lo = fixedMin; hi = fixedMax }
        else {
            const lowest = lo
            const span = (hi - lo) || Math.max(1, Math.abs(hi) * 0.1)
            const some = Math.max(0, least - span) / 2
            lo = lo - span * 0.08 - some; hi = hi + span * 0.08 + some
            if (lo < 0 && lowest >= 0) lo = 0
            const step = round((hi - lo) / 4)          // from a round number to a round number
            lo = Math.floor(lo / step + 1e-6) * step; hi = Math.ceil(hi / step - 1e-6) * step
        }
        if (pinned) { t0 = from; t1 = to }
        if (t1 === t0) t1 = t0 + 60
        return { lo: lo, hi: hi, t0: t0, t1: t1 }
    }
    // each line without its holes, and how far apart its samples may be
    readonly property var lines: series.map(s => { const pts = (s.points || []).filter(p => p.v !== null && p.v !== undefined); return { label: s.label || "", color: s.color || Ui.accent, pts: pts, gap: gapOf(pts) } })
    onSeriesChanged: canvas.requestPaint()
    onBoundsChanged: { canvas.requestPaint(); if (hoverX >= 0) tell() }          // time goes on under a pointer that rests
    function tell() { const b = bounds, w = width - padL - padR; if (b && w > 0) looked(b.t0 + (hoverX - padL) / w * (b.t1 - b.t0)) }
    onMarkTChanged: canvas.requestPaint()
    Connections { target: Ui; function onThemeChanged() { canvas.requestPaint() } }

    // the first of 1, 2, 2.5, 5, 10... that is not below v
    function round(v) {
        const by = Math.pow(10, Math.floor(Math.log10(v)))
        return [1, 2, 2.5, 5, 10].find(k => k * by >= v * 0.999) * by
    }
    // the moments worth a label: whole seconds, minutes, hours or days
    function moments(t0, t1, most) {
        const steps = [1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600, 7200, 10800, 21600, 43200, 86400, 172800, 604800, 1209600, 2592000]
        const step = steps.find(s => (t1 - t0) / s <= most) || steps[steps.length - 1]
        const away = timeFormat ? 0 : new Date(t1 * 1000).getTimezoneOffset() * 60
        const l = []
        for (let t = Math.ceil((t0 - away) / step) * step + away; t <= t1; t += step) l.push(t)
        return { step: step, at: l }
    }
    function css(c, a) { return "rgba(" + Math.round(c.r * 255) + "," + Math.round(c.g * 255) + "," + Math.round(c.b * 255) + "," + (a === undefined ? c.a : a) + ")" }
    function fmt(v) {
        if (v === undefined || v === null) return ""
        if (format) return format(v)
        return (Math.abs(v) >= 100 ? Math.round(v) : v.toFixed(decimals)) + (unit ? " " + unit : "")
    }
    function timeLabel(t, span) {          // span: how far apart the labels are
        if (timeFormat) return timeFormat(t)
        const d = new Date(t * 1000)
        return Qt.formatDateTime(d, span >= 86400 ? "dd/MM" : span > 0 && span < 60 ? "HH:mm:ss" : "HH:mm")
    }
    // how far apart two samples may be and still belong to the same line: a few times their usual spacing
    function gapOf(pts) {
        if (gap > 0) return gap
        if (pts.length < 3) return Infinity
        const d = []
        for (let i = 1; i < pts.length; i++) d.push(pts[i].t - pts[i - 1].t)
        d.sort((a, b) => a - b)
        return Math.max(1, d[Math.floor(d.length / 2)]) * 4
    }
    function nearest(pts, t) {          // they are in order
        if (!pts.length) return null
        let a = 0, b = pts.length - 1
        while (b - a > 1) { const m = (a + b) >> 1; if (pts[m].t < t) a = m; else b = m }
        return Math.abs(pts[a].t - t) <= Math.abs(pts[b].t - t) ? pts[a] : pts[b]
    }

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.clearRect(0, 0, width, height)
            const b = chart.bounds
            const w = width - chart.padL - chart.padR, h = height - chart.padT - chart.padB
            ctx.font = "10px '" + Ui.font + "', '" + Ui.monoFont + "'"
            ctx.textBaseline = "middle"
            if (!b || w <= 0 || h <= 0) {
                ctx.fillStyle = chart.css(Ui.overlay)
                ctx.textAlign = "center"
                ctx.fillText(chart.series.length ? "no data in this range" : "loading…", width / 2, height / 2)
                return
            }
            const x = t => chart.padL + (t - b.t0) / (b.t1 - b.t0) * w
            const y = v => chart.padT + (1 - (v - b.lo) / (b.hi - b.lo)) * h
            // grid + y labels
            ctx.strokeStyle = chart.css(Ui.text, 0.08)
            ctx.fillStyle = chart.css(Ui.subtext)
            ctx.textAlign = "right"
            ctx.lineWidth = 1
            const step = chart.round((b.hi - b.lo) / 4 * 0.99)
            for (let v = Math.ceil(b.lo / step - 1e-6) * step; v <= b.hi + step * 1e-6; v += step) {
                const yy = Math.round(y(v)) + 0.5
                ctx.beginPath(); ctx.moveTo(chart.padL, yy); ctx.lineTo(width - chart.padR, yy); ctx.stroke()
                ctx.fillText(chart.fmt(Math.abs(v) < step * 1e-6 ? 0 : v), chart.padL - 6, yy)
            }
            // x labels
            const span = b.t1 - b.t0
            const marks = chart.moments(b.t0, b.t1, Math.max(2, Math.min(7, Math.floor(w / 70))))
            for (const t of marks.at) {
                const text = chart.timeLabel(t, marks.step), half = ctx.measureText(text).width / 2
                ctx.textAlign = "center"
                ctx.fillText(text, Math.max(half, Math.min(width - half, x(t))), height - chart.padB / 2)
            }
            // where the data begins
            if (!isNaN(chart.markT) && chart.markT > b.t0 && chart.markT < b.t1) {
                const mx = Math.round(x(chart.markT)) + 0.5
                ctx.save()
                ctx.strokeStyle = chart.css(Ui.text, 0.3)
                ctx.setLineDash([3, 3])
                ctx.beginPath(); ctx.moveTo(mx, chart.padT); ctx.lineTo(mx, chart.padT + h); ctx.stroke()
                ctx.restore()
                ctx.fillStyle = chart.css(Ui.overlay)
                ctx.textAlign = mx > chart.padL + w / 2 ? "right" : "left"
                ctx.fillText(chart.markLabel, mx + (mx > chart.padL + w / 2 ? -6 : 6), chart.padT + h - 8)
            }
            // series: a line stops where the sampling stopped (the machine slept, the service was down)
            // instead of running straight across the hole; a lone sample is a dot
            for (const s of chart.lines) {
                const pts = s.pts, col = s.color, gap = s.gap
                if (!pts.length) continue
                const runs = [[pts[0]]]
                for (let i = 1; i < pts.length; i++) {
                    if (pts[i].t - pts[i - 1].t > gap) runs.push([])
                    runs[runs.length - 1].push(pts[i])
                }
                ctx.lineWidth = 1.6
                ctx.lineJoin = "round"
                for (const run of runs) {
                    if (run.length === 1) {
                        ctx.fillStyle = chart.css(col)
                        ctx.beginPath(); ctx.arc(x(run[0].t), y(run[0].v), runs.length === 1 ? 3 : 1.2, 0, 2 * Math.PI); ctx.fill()
                        continue
                    }
                    ctx.strokeStyle = chart.css(col)
                    ctx.beginPath()
                    run.forEach((p, i) => { if (i === 0) ctx.moveTo(x(p.t), y(p.v)); else ctx.lineTo(x(p.t), y(p.v)) })
                    ctx.stroke()
                    if (chart.series.length === 1) {
                        ctx.lineTo(x(run[run.length - 1].t), chart.padT + h)
                        ctx.lineTo(x(run[0].t), chart.padT + h)
                        ctx.closePath()
                        ctx.fillStyle = chart.css(col, 0.12)
                        ctx.fill()
                    }
                }
            }
        }
    }
    Item {          // the pointer, or the moment the others show
        id: pointer
        anchors.fill: parent
        readonly property var b: chart.bounds
        readonly property real w: width - chart.padL - chart.padR
        readonly property real h: height - chart.padT - chart.padB
        readonly property int at: chart.hoverX >= 0 ? chart.hoverX : isNaN(chart.moment) || !b ? -1 : Math.round(chart.padL + (chart.moment - b.t0) / (b.t1 - b.t0) * w)
        visible: !!b && w > 0 && h > 0 && at >= chart.padL && at <= width - chart.padR
        readonly property var read: {
            if (!visible) return { text: "", dots: [] }
            const span = b.t1 - b.t0, t = b.t0 + (at - chart.padL) / w * span
            let text = (span > 86400 && !chart.timeFormat ? chart.timeLabel(t, 86400) + " " : "") + chart.timeLabel(t, chart.seconds && span <= 3600 ? 1 : 0)
            const dots = chart.lines.map(s => {
                const p = chart.nearest(s.pts, t)
                if (!p || Math.abs(p.t - t) > Math.max(span * 0.03, Math.min(90, s.gap))) return null     // nothing sampled around here
                text += "   " + (s.label ? s.label + " " : "") + chart.fmt(p.v)
                return { x: chart.padL + (p.t - b.t0) / span * w, y: chart.padT + (1 - (p.v - b.lo) / (b.hi - b.lo)) * h, color: s.color }
            })
            return { text: text, dots: dots }
        }
        Rectangle { x: pointer.at; y: chart.padT; width: 1; height: pointer.h; color: Ui.text; opacity: 0.25 }
        Repeater {
            model: chart.lines.length
            Rectangle {
                required property int index
                readonly property var dot: pointer.read.dots[index] || null
                visible: dot !== null
                x: dot ? dot.x - 3 : 0; y: dot ? dot.y - 3 : 0
                width: 6; height: 6; radius: 3
                color: dot ? dot.color : "transparent"
            }
        }
        Text {          // on the side with more room, and never past the edge
            x: Math.max(2, pointer.at > pointer.width / 2 ? pointer.at - 8 - implicitWidth : Math.min(pointer.at + 8, pointer.width - implicitWidth - 2))
            y: chart.padT + 8 - height / 2
            text: pointer.read.text
            textFormat: Text.PlainText
            color: Ui.text; font.family: Ui.font; font.pixelSize: 10
        }
    }
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
        onPositionChanged: m => {
            chart.hoverX = m.x
            chart.tell()
        }
        onExited: { chart.hoverX = -1; chart.looked(NaN) }
    }
}
