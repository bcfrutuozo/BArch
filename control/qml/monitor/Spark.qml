pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui

// the last minutes as a filled line; `full`: what the height is worth, 0 for the most there was
Canvas {
    id: spark
    property var values: []
    property var second: []          // a second line, thinner
    property color color: Ui.accent
    property real full: 1
    property int slots: 90
    property real worth: 0          // with it, the line moves between its own least and most, and this is the least that height is worth: a voltage is not a block of color
    readonly property var ends: { if (worth <= 0 || !values || !values.length) return [0, most]; const lo = Math.min(...values), hi = Math.max(...values), more = Math.max(0, worth - (hi - lo)) / 2 + (hi - lo) * 0.15; return [Math.max(0, lo - more), hi + more] }
    readonly property real most: full > 0 ? full : Math.max(1, ...values, ...(second || []))
    onValuesChanged: requestPaint()
    onColorChanged: requestPaint()
    onWidthChanged: requestPaint()
    onPaint: {
        const g = getContext("2d")
        g.reset()
        const line = (l, fill, wide) => {
            if (!l || l.length < 2) return
            const dx = width / (slots - 1), x0 = width - (l.length - 1) * dx
            g.beginPath()
            for (let i = 0; i < l.length; ++i) { const y = height - 1 - Math.max(0, Math.min(1, (l[i] - ends[0]) / ((ends[1] - ends[0]) || 1))) * (height - 3); if (i) g.lineTo(x0 + i * dx, y); else g.moveTo(x0, y) }
            g.strokeStyle = color; g.lineWidth = wide; g.lineJoin = "round"
            g.stroke()
            if (!fill) return
            g.lineTo(width, height); g.lineTo(x0, height); g.closePath()
            g.fillStyle = Qt.rgba(color.r, color.g, color.b, 0.16)
            g.fill()
        }
        line(values, true, 1.6)
        line(second, false, 0.9)
    }
}
