// Ui.qml — colors and fonts of the BArch apps (quickshell/hypr, quickshell/center; linked into each), from the bar's theme state
// (~/.local/state/quickshell/theme.json, the same file the lock screen follows), live.
pragma Singleton
pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: ui

    readonly property string themePath: Quickshell.env("HOME") + "/.local/state/quickshell/theme.json"
    property var theme: ({})
    readonly property var c: theme.colors || ({})
    readonly property bool dark: theme.dark !== false

    readonly property color crust:   c.crust   || "#191a21"
    // by day the ground is a shade darker than the theme's and the cards are its white: on the same grey nothing stood out
    readonly property color base:    dark ? c.base || "#282a36" : Qt.darker(c.base || "#fafafa", 1.03)
    readonly property color surface: dark ? c.surface || "#44475a" : mix(c.surface || "#ececed", c.overlay || "#d4d4d6", 0.45)
    readonly property color overlay: dark ? c.overlay || "#6272a4" : mix(c.overlay || "#d4d4d6", c.subtext || "#696c77", 0.6)          // it writes dates and small notes too: by day the theme's own is hardly seen
    readonly property color subtext: c.subtext || "#8b94c3"
    readonly property color text:    c.text    || "#f8f8f2"
    readonly property color accent:  c.accent  || "#bd93f9"
    readonly property color green:   c.green   || "#50fa7b"
    readonly property color yellow:  c.yellow  || "#f1fa8c"
    readonly property color red:     c.red     || "#ff5555"

    // a slightly different ground for cards and the sidebar
    readonly property color raised: dark ? mix(base, c.surface || "#44475a", 0.3) : c.crust || "#ffffff"
    readonly property color sunken: dark ? Qt.darker(base, 1.12) : mix(raised, base, 0.75)
    readonly property color faint: Qt.rgba(text.r, text.g, text.b, 0.06)

    // a part of the machine has the same color in every app and in every theme; red and yellow are left for what is wrong.
    // Told apart by who does not see red or green too, but for the graphics card and the power: always with their name
    readonly property var parts: dark ? { cpu: "#4f8ff7", gpu: "#5fb845", memory: "#c58af5", disk: "#22c3c9", net: "#e860a8", power: "#f0b429", board: "#93a1b8" }
        : { cpu: "#2563d9", gpu: "#3f8f2a", memory: "#a03bc0", disk: "#0a9aa5", net: "#d0408a", power: "#b58100", board: "#66738a" }
    // the colors of a chart's lines, by the names of their metrics (gpu.temp, psu.in_w): each its part's, and another one when two are of the same part
    function inks(metrics) {
        const of = m => /ram|mem/.test(m) ? "memory" : /gpu|psu\.c\d/.test(m) ? "gpu" : /cpu/.test(m) ? "cpu" : /psu|ups/.test(m) ? "power" : /disk|nvme/.test(m) ? "disk" : /net|vpn|latency|_mb$/.test(m) ? "net" : "board"
        const order = ["cpu", "power", "net", "disk", "gpu", "memory", "board"], used = []
        return metrics.map(m => { const own = of(m), k = !used.includes(own) ? own : order.find(o => !used.includes(o) && !metrics.some(x => of(x) === o)) || order.find(o => !used.includes(o)) || own; used.push(k); return parts[k] })
    }
    readonly property int quick: 120          // milliseconds: what answers the hand
    readonly property int calm: 260          // what changes by itself
    function mix(a, b, part) { const x = Qt.color(a), y = Qt.color(b); return Qt.rgba(x.r + (y.r - x.r) * part, x.g + (y.g - x.g) * part, x.b + (y.b - x.b) * part, 1) }
    function alpha(color, a) { const c = Qt.color(color); return Qt.rgba(c.r, c.g, c.b, a) }

    readonly property string font: theme.font || "Noto Sans"
    readonly property string monoFont: "MonaspiceNe Nerd Font"
    readonly property string iconFont: theme.iconFont || "Symbols Nerd Font"
    readonly property int fontSize: 13
    readonly property int radius: 8
    readonly property int cardRadius: 10

    function read() {
        try { theme = JSON.parse(themeFile.text()) } catch (e) {}
    }
    FileView {
        id: themeFile
        path: ui.themePath
        blockLoading: true
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: ui.read()
    }
    Component.onCompleted: read()
}
