pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import BArch.Ui

// a cable with its power going through: thicker and faster the more there is
Item {
    id: cable
    property var points: []          // corners, [x, y], from where it comes to where it goes
    property real watts: 0
    property real clock: 0
    property color tint: Ui.parts.power
    property real wide: Math.min(12, 3 + Math.sqrt(Math.max(0, watts)) / 2.6)
    property real at: 0          // how far the lights have gone
    property real was: 0
    onClockChanged: { const d = clock - was; was = clock; if (d > 0 && d < 0.5) at = (at + Math.min(170, 24 + (watts || 0) * 0.32) * d) % gap }
    readonly property real gap: 34
    anchors.fill: parent
    // the way with its corners rounded, as short straight steps: what is drawn and what the lights follow
    readonly property var way: {
        const p = points, out = []
        if (p.length < 2) return { at: [], length: 0 }
        out.push(p[0])
        for (let i = 1; i < p.length - 1; ++i) {
            const a = p[i - 1], b = p[i], c = p[i + 1], la = Math.hypot(b[0] - a[0], b[1] - a[1]), lc = Math.hypot(c[0] - b[0], c[1] - b[1]), r = Math.min(14, la / 2, lc / 2)
            if (r < 0.5) { out.push(b); continue }
            const s = [b[0] - (b[0] - a[0]) / la * r, b[1] - (b[1] - a[1]) / la * r], e = [b[0] + (c[0] - b[0]) / lc * r, b[1] + (c[1] - b[1]) / lc * r]
            for (let k = 0; k <= 6; ++k) { const t = k / 6, u = 1 - t; out.push([u * u * s[0] + 2 * u * t * b[0] + t * t * e[0], u * u * s[1] + 2 * u * t * b[1] + t * t * e[1]]) }
        }
        out.push(p[p.length - 1])
        let sum = 0
        const l = out.map((q, i) => { if (i) sum += Math.hypot(q[0] - out[i - 1][0], q[1] - out[i - 1][1]); return [q[0], q[1], sum] })
        return { at: l, length: sum }
    }
    function where(s) {
        const l = way.at
        let a = 0, b = l.length - 1
        while (b - a > 1) { const m = (a + b) >> 1; if (l[m][2] <= s) a = m; else b = m }
        const span = l[b][2] - l[a][2], t = span > 0 ? (s - l[a][2]) / span : 0
        return Qt.point(l[a][0] + (l[b][0] - l[a][0]) * t, l[a][1] + (l[b][1] - l[a][1]) * t)
    }
    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeWidth: cable.wide + 3; strokeColor: Ui.alpha(cable.tint, Ui.dark ? 0.14 : 0.13); fillColor: "transparent"; capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
            PathPolyline { path: cable.way.at.map(q => Qt.point(q[0], q[1])) }
        }
        ShapePath {
            strokeWidth: cable.wide; strokeColor: Ui.mix(Ui.base, cable.tint, 0.42); fillColor: "transparent"; capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
            PathPolyline { path: cable.way.at.map(q => Qt.point(q[0], q[1])) }
        }
    }
    Repeater {
        model: cable.watts > 0.5 ? Math.max(0, Math.floor(cable.way.length / cable.gap)) : 0
        Rectangle {
            required property int index
            readonly property real s: index * cable.gap + cable.at
            readonly property point p: cable.where(s)
            width: cable.wide * 0.72 + 1; height: width; radius: width / 2
            x: p.x - width / 2; y: p.y - height / 2
            color: Ui.dark ? Qt.lighter(cable.tint, 1.35) : cable.tint
            opacity: Math.min(1, s / 26, (cable.way.length - s) / 26)
        }
    }
}
