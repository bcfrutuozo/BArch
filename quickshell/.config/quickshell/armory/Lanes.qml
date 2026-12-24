// Lanes.qml — one row for each thing that happens along the fight: marks (casts), bars (buffs), how much of it (a color deeper
// or not each second) or a level (health), under the same times as TimeLines.qml.
pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: lanes
    property var rows: []                            // [{ label, color, note, at: [t], spans: [a, b, a, b], heat: [0..1 each second], level: [t, 0..100, ...] }]
    property real from: 0
    property real to: 60
    property real hoverT: -1
    property real padL: 150
    readonly property real padR: 8
    property int tall: 20
    property var clock: t => String(Math.round(t))
    property int under: -1                           // the row under the pointer
    signal hovered(real t)
    implicitHeight: rows.length * tall
    clip: true

    function place(t) { return padL + (t - from) / Math.max(1, to - from) * (width - padL - padR) }
    onRowsChanged: canvas.requestPaint()
    onFromChanged: canvas.requestPaint()
    onToChanged: canvas.requestPaint()
    Connections { target: Ui; function onThemeChanged() { canvas.requestPaint() } }

    Rectangle { visible: lanes.under >= 0; y: lanes.under * lanes.tall; width: parent.width; height: lanes.tall; color: Ui.faint; radius: 3 }
    Canvas {
        id: canvas
        anchors { fill: parent; leftMargin: lanes.padL }
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const w = width - lanes.padR, H = lanes.tall, X = t => Math.max(0, Math.min(w, lanes.place(t) - lanes.padL))
            lanes.rows.forEach((r, i) => {
                const y = i * H
                ctx.globalAlpha = 1
                ctx.fillStyle = Ui.sunken
                ctx.fillRect(0, y + 2, w, H - 4)
                ctx.fillStyle = r.color
                if (r.heat) for (let s = Math.max(0, Math.floor(lanes.from)); s < Math.min(r.heat.length, lanes.to); s++) {
                    if (r.heat[s] <= 0.01) continue
                    ctx.globalAlpha = 0.08 + 0.92 * Math.min(1, r.heat[s])
                    ctx.fillRect(Math.round(X(s)), y + 2, Math.round(X(s + 1)) - Math.round(X(s)), H - 4)
                }
                if (r.spans) {
                    ctx.globalAlpha = 0.7
                    for (let k = 0; k < r.spans.length; k += 2) if (r.spans[k + 1] >= lanes.from && r.spans[k] <= lanes.to) ctx.fillRect(X(r.spans[k]), y + 4, Math.max(1.5, X(r.spans[k + 1]) - X(r.spans[k])), H - 8)
                }
                if (r.level && r.level.length > 1) {
                    ctx.globalAlpha = 0.45
                    ctx.beginPath()
                    ctx.moveTo(X(r.level[0]), y + H - 2)
                    for (let k = 0; k < r.level.length; k += 2) ctx.lineTo(X(r.level[k]), y + 2 + (H - 4) * (1 - r.level[k + 1] / 100))
                    ctx.lineTo(X(r.level[r.level.length - 2]), y + H - 2)
                    ctx.closePath(); ctx.fill()
                }
                if (r.at) {
                    ctx.globalAlpha = 0.9
                    for (const t of r.at) if (t >= lanes.from && t <= lanes.to) ctx.fillRect(X(t), y + 3, 3, H - 6)
                }
            })
        }
    }
    Repeater {
        model: lanes.rows
        Item {
            id: name
            required property var modelData
            required property int index
            y: index * lanes.tall
            width: lanes.padL - 8; height: lanes.tall
            Label { id: note; anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: name.modelData.note ?? ""; color: Ui.subtext; font.pixelSize: Ui.fontSize - 2; wrapMode: Text.NoWrap }
            Label { anchors { left: parent.left; right: note.left; rightMargin: 6; verticalCenter: parent.verticalCenter } text: name.modelData.label; font.bold: name.modelData.first ?? false; font.pixelSize: Ui.fontSize - 1; wrapMode: Text.NoWrap; elide: Text.ElideRight }
        }
    }
    Rectangle { visible: lanes.hoverT >= lanes.from && lanes.hoverT <= lanes.to; x: lanes.place(lanes.hoverT); width: 1; height: parent.height; color: Ui.text; opacity: 0.35 }
    MouseArea {
        id: over
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
        onPositionChanged: m => {
            lanes.under = Math.min(lanes.rows.length - 1, Math.floor(m.y / lanes.tall))
            lanes.hovered(m.x < lanes.padL ? -1 : lanes.from + (m.x - lanes.padL) / Math.max(1, width - lanes.padL - lanes.padR) * (lanes.to - lanes.from))
        }
        onExited: { lanes.under = -1; lanes.hovered(-1) }
    }
    Tip {
        readonly property var r: lanes.rows[lanes.under] ?? null
        when: over.containsMouse && r !== null
        delay: 200
        x: Math.min(lanes.width - width, over.mouseX + 14); y: (lanes.under + 1) * lanes.tall + 2
        text: {
            if (!r) return ""
            const t = lanes.hoverT, out = [r.label + (r.tip ? " · " + r.tip : "")]
            if (t >= 0) {
                out.push(lanes.clock(t))
                if (r.at?.length) { const n = r.at.reduce((a, b) => Math.abs(b - t) < Math.abs(a - t) ? b : a); out.push("cast at " + lanes.clock(n)) }
                if (r.spans) for (let k = 0; k < r.spans.length; k += 2) if (r.spans[k] <= t && r.spans[k + 1] >= t) out.push("on from " + lanes.clock(r.spans[k]) + " to " + lanes.clock(r.spans[k + 1]))
                if (r.level) { let v = null; for (let k = 0; k < r.level.length && r.level[k] <= t; k += 2) v = r.level[k + 1]; if (v !== null) out.push(v + "%") }
                if (r.each) out.push(r.each(Math.floor(t)))
            }
            return out.join(" · ")
        }
    }
}
