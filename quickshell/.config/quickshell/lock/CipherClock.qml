// CipherClock.qml — HH:MM drawn by the boot screen's ciphertext: a field of hex pairs where the ones that make the
// digits are lit. All of it is one shader (cipher.frag) over a strip with the sixteen characters, so locking creates one
// item instead of a thousand texts. `failed` tells LockScreen to show a plain clock instead.

import QtQuick

Item {
    id: clock
    required property date now
    required property color lit
    required property color code
    property bool saver: false              // the screensaver: smaller, only the digits, wandering on black
    property bool running: true
    property real leaving: 0                // 0..1, set by LockScreen as it unlocks
    property real across: 42                // cells in the whole width
    property real topAt: 0.2                 // of the height, where the digits start
    property vector4d quiet: Qt.vector4d(-9999, 0, 0, 0)
    readonly property bool failed: effect.status === ShaderEffect.Error
    readonly property real cellW: snap(width / across)
    readonly property real cellH: snap(width / across * 0.92)
    readonly property real digitsBottom: snap(height * topAt) + cellH * 7

    readonly property real dpr: Screen.devicePixelRatio
    function snap(v) { return Math.round(v * dpr) / dpr }

    // ---- the time as seven rows of bits, 5x7 digits ----
    readonly property var font: ["01110100011000110001100011000101110", "00100011000010000100001000010001110", "01110100010000100010001000100011111",
        "11111000100010000010000011000101110", "00010001100101010010111110001000010", "11111100001111000001000011000101110", "00110010001000011110100011000101110",
        "11111000010001000100010000100001000", "01110100011000101110100011000101110", "01110100011000101111000010001001100"]
    readonly property int columns: 25
    function rowsOf(time) {
        const rows = [0, 0, 0, 0, 0, 0, 0]
        let at = 0
        for (const c of time) {
            if (c === ":") { rows[2] |= 1 << at; rows[4] |= 1 << at; at += 2; continue }
            const bits = clock.font[Number(c)]
            for (let i = 0; i < 35; i++) if (bits[i] === "1") rows[Math.floor(i / 5)] |= 1 << (at + i % 5)
            at += 6
        }
        return rows
    }
    readonly property string time: Qt.formatTime(now, "HH:mm")
    property var rows: [0, 0, 0, 0, 0, 0, 0]
    property var before: rows
    onTimeChanged: show()
    Component.onCompleted: show()
    function show() {
        const next = rowsOf(time)
        if (String(next) === String(rows)) return
        before = effect.intro > 2 ? rows : next       // the first time comes with the intro, not as a change
        rows = next
        effect.flip = 0
        flipAnim.restart()
    }
    NumberAnimation { id: flipAnim; target: effect; property: "flip"; to: 1; duration: 900 }

    // ---- the characters ----
    Grid {
        id: strip
        visible: false
        columns: 16
        Repeater {
            model: 32
            Item {
                id: slot
                required property int index
                width: effect.glyph.x; height: effect.glyph.y
                clip: true                      // nothing of a character over its neighbor
                Text {
                    anchors.centerIn: parent
                    text: "0123456789ABCDEF"[slot.index % 16]
                    color: "white"
                    font.family: "MonaspiceNe Nerd Font"
                    font.pixelSize: clock.cellW * 0.6
                    font.weight: slot.index < 16 ? Font.Normal : Font.Bold
                }
            }
        }
    }
    ShaderEffectSource {
        id: texture
        sourceItem: strip
        visible: false
        textureSize: Qt.size(Math.round(strip.width * clock.dpr), Math.round(strip.height * clock.dpr))
    }

    ShaderEffect {
        id: effect
        anchors.fill: parent
        vertexShader: Qt.resolvedUrl("cipher.vert.qsb")
        fragmentShader: Qt.resolvedUrl("cipher.frag.qsb")
        property var glyphs: texture
        property real time: Math.random() * 600           // the screensaver starts anywhere
        property real intro: clock.saver ? 9 : 0
        property real leaving: clock.leaving
        property real flip: 1
        property real saver: clock.saver ? 1 : 0
        property real columns: clock.columns
        property size size: Qt.size(width, height)
        property size cell: Qt.size(clock.cellW, clock.cellH)
        property point glyph: Qt.point(Math.ceil(clock.cellW * 0.38 * clock.dpr) / clock.dpr, clock.snap(clock.cellW * 0.8))
        readonly property real digitsWidth: clock.columns * clock.cellW
        property point origin: clock.saver
            ? Qt.point((width - digitsWidth) * (0.5 + 0.42 * Math.sin(time * 0.031)), (height - 7 * clock.cellH) * (0.5 + 0.4 * Math.cos(time * 0.023)))
            : Qt.point(clock.snap((width - digitsWidth) / 2), clock.snap(height * clock.topAt))
        property vector4d quiet: clock.quiet
        property color lit: clock.lit
        property color code: clock.code
        property int r0: clock.rows[0]
        property int r1: clock.rows[1]
        property int r2: clock.rows[2]
        property int r3: clock.rows[3]
        property int r4: clock.rows[4]
        property int r5: clock.rows[5]
        property int r6: clock.rows[6]
        property int p0: clock.before[0]
        property int p1: clock.before[1]
        property int p2: clock.before[2]
        property int p3: clock.before[3]
        property int p4: clock.before[4]
        property int p5: clock.before[5]
        property int p6: clock.before[6]
    }

    // every frame only while something moves; then the codes change ten times a second, and the screensaver drifts at 30
    readonly property bool moving: effect.intro < 2.5 || flipAnim.running || leaving > 0
    FrameAnimation {
        running: clock.running && clock.visible && clock.moving
        onTriggered: clock.advance(Math.min(frameTime, 0.05))
    }
    Timer {
        interval: clock.saver ? 33 : 100
        repeat: true
        running: clock.running && clock.visible && !clock.moving
        onTriggered: clock.advance(interval / 1000)
    }
    function advance(s) {
        effect.time = (effect.time + s) % 3600
        if (effect.intro < 9) effect.intro += s
    }
}
