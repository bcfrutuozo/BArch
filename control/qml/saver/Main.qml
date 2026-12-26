// The `ctl` of quickshell/lock/LockScreen.qml on Windows (there: lock/Lock.qml), with a window on each monitor. No password here:
// the session is locked by Windows, whose sign-in comes when this ends (src/saver/main.cpp).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import Quickshell
import Quickshell.Io
import BArch.Lock
import "pick.js" as Pick

Item {
    id: root
    property bool picture: false            // --grab: one window of 1920x1080

    readonly property string home: "/" + String(Quickshell.env("HOME")).replace(/\\/g, "/")          // LockScreen puts file:// before it
    readonly property string files: home.slice(1)
    readonly property string mainScreen: Application.screens[0].name

    // ---- the password's part of the screen: Windows' ----
    readonly property string hint: "Press any key"
    property string buffer: ""
    readonly property bool busy: false
    readonly property bool unlocking: false
    readonly property string failText: ""
    readonly property int attempts: 0
    signal shake()
    function submit() { }
    function activity() { }                 // Wake (main.cpp) ends the program

    property bool resting: false            // the dim clock alone, wandering on black
    Timer { interval: 30000; running: !root.picture; onTriggered: root.resting = true }

    // ---- theme and wallpaper, as in Lock.qml ----
    property var theme: ({
        dark: true, iconFont: "Symbols Nerd Font",
        colors: { crust: "#191a21", base: "#282a36", overlay: "#6272a4", text: "#f8f8f2", accent: "#bd93f9", green: "#50fa7b", yellow: "#f1fa8c", red: "#ff5555" }
    })
    FileView {
        path: root.files + "/.local/state/quickshell/theme.json"
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: {
            try {
                const t = JSON.parse(text())
                if (t && t.colors && t.colors.text) root.theme = t
            } catch (e) { }                 // half written: the next change brings the rest
        }
    }
    property var catalog: ({ minutes: 30, scenes: [] })
    property var choice: Pick.choices("{}")
    readonly property string scene: Pick.scene(catalog, choice.lock[dark ? "dark" : "light"], dark, now.getTime())
    FileView {
        path: root.files + "/Pictures/Wallpapers/scenes.json"
        printErrors: false
        onLoaded: { try { root.catalog = JSON.parse(text()) } catch (e) { } }
    }
    FileView {
        path: root.files + "/.local/state/quickshell/wallpaper.json"
        printErrors: false
        onLoaded: root.choice = Pick.choices(text())
    }
    readonly property bool dark: theme.dark
    readonly property color fg: theme.colors.text
    readonly property color dim: Qt.alpha(fg, dark ? 0.65 : 0.72)
    readonly property color base: theme.colors.base
    readonly property color accent: theme.colors.accent
    readonly property color okColor: theme.colors.green
    readonly property color failColor: theme.colors.red
    readonly property color waitColor: theme.colors.yellow
    readonly property color code: theme.colors.overlay
    readonly property color ground: dark ? Qt.darker(theme.colors.crust, 3.2) : base
    readonly property color pill: Qt.alpha(base, dark ? 0.45 : 0.6)
    readonly property color outline: Qt.alpha(fg, 0.14)
    readonly property color shadow: dark ? Qt.rgba(0, 0, 0, 0.4) : Qt.rgba(0, 0, 0, 0.1)
    readonly property string font: "Noto Sans"
    readonly property string iconFont: theme.iconFont ?? "Symbols Nerd Font"

    // ---- the widgets: their word only, since the mouse that would open one ends the screensaver ----
    property date now: new Date()
    Timer { interval: 1000; repeat: true; running: true; onTriggered: { const d = new Date(); if (d.getMinutes() !== root.now.getMinutes()) root.now = d } }
    readonly property var nextEvents: []
    readonly property int awayCount: 0

    NowPlaying { id: media }
    readonly property var player: media.title === "" ? null : { trackTitle: media.title, isPlaying: media.playing }

    // the bar's weather (weather/WeatherWidget.qml: the same city and icons)
    property var weather: null
    Process {
        id: weatherProc
        command: ["bash", Quickshell.env("BARCH_REPO") + "/quickshell/.config/quickshell/weather/weather.sh", "Tatuí", "BR"]
        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    const c = JSON.parse(text).current
                    if (c) root.weather = { icon: String.fromCodePoint(root.iconFor(c.code, c.day)), temp: Math.round(c.temp) + "°" }
                } catch (e) { }
            }
        }
    }
    Timer { interval: 900000; repeat: true; running: true; triggeredOnStart: true; onTriggered: weatherProc.running = true }
    function iconFor(code, day) {
        if (code === 0 || code === 1) return day ? 0xF0599 : 0xF0594
        if (code === 2) return day ? 0xF0595 : 0xF0F31
        if (code === 45 || code === 48) return 0xF0591
        if (code === 65 || code === 82) return 0xF0596
        if (code === 66 || code === 67) return 0xF067F
        if (code >= 71 && code <= 77 || code === 85 || code === 86) return 0xF0598
        if (code >= 51 && code <= 82) return 0xF0597
        if (code === 95) return 0xF067E
        if (code === 96 || code === 99) return 0xF0592
        return 0xF0590
    }

    // Claude Code's sessions, as in Lock.qml
    property var sessions: []
    property var wasBusy: ({})
    Process {
        id: sessionsProc
        command: ["claude", "agents", "--json", "--all"]
        stdout: StdioCollector { onStreamFinished: root.sessions = root.parseSessions(text) }
    }
    Timer { interval: 10000; repeat: true; running: !root.resting || root.picture; triggeredOnStart: true; onTriggered: sessionsProc.running = true }
    function parseSessions(out) {
        let list = []
        try { list = JSON.parse(out) } catch (e) { return [] }
        const order = ["waiting", "working", "failed", "done"]
        return list.map(s => {
            const what = s.status === "waiting" || s.state === "blocked" && s.status !== "busy" ? "waiting"
                : s.status === "busy" || s.state === "working" ? "working" : s.state === "failed" ? "failed" : "done"
            if (what === "working" || what === "waiting") root.wasBusy[s.sessionId] = true
            return { name: s.name || "Claude", what: what, now: root.wasBusy[s.sessionId] === true, open: s.pid !== undefined }
        }).filter(s => s.open || s.now).sort((a, b) => order.indexOf(a.what) - order.indexOf(b.what)).slice(0, 6)
    }

    readonly property string user: Quickshell.env("USERNAME") ?? ""

    Instantiator {
        model: root.picture ? Application.screens.slice(0, 1) : Application.screens
        Window {
            id: window
            required property var modelData
            title: "BArch lock"
            screen: modelData
            color: root.ground
            // on its monitor before it fills it: with the screen alone, every window opened on the main one
            x: root.picture ? 100 : modelData.virtualX
            y: root.picture ? 100 : modelData.virtualY
            width: root.picture ? 1920 : modelData.width
            height: root.picture ? 1080 : modelData.height
            flags: root.picture ? Qt.Window : Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
            visibility: root.picture ? Window.Windowed : Window.FullScreen
            LockScreen { anchors.fill: parent; ctl: root; screenName: window.modelData.name }
        }
    }
}
