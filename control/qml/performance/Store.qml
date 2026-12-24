// Store.qml — the games' sessions barch-lightsd recorded, as agent/perf.py tells them (docs/performance.md)
pragma Singleton
pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: store

    property bool active: false          // on the screen
    property bool loaded: false
    property string problem: ""
    property bool record: true
    property var never: []
    property string folder: ""
    property var sessions: []
    property var games: []
    property string picked: ""           // a session's id
    property var detail: null            // what `perf.py show` answered for it
    property string game: ""             // the one compared
    property string by: "kernel"         // or "system"

    readonly property var compared: games.filter(g => g.game === game)[0] || null
    readonly property var live: sessions.filter(s => s.live)[0] || null

    signal navigate(string page)

    function tint(system) { return system === "linux" ? Ui.yellow : Ui.accent }
    function systemIcon(system) { return system === "linux" ? "\u{F033D}" : "\u{F05B3}" }
    function systemOf(s) { return s.system === "linux" ? "Linux " + (s.kernel || "") : (s.os || "Windows") + (s.kernel ? " (" + s.kernel + ")" : "") }
    function n(v, digits) { return v === undefined || v === null ? "—" : Number(v).toFixed(digits || 0) }
    function gb(v) { return v === undefined || v === null ? "—" : (v / 1024).toFixed(1) + " GB" }
    function lasted(s) { return s >= 3600 ? Math.floor(s / 3600) + " h " + String(Math.floor(s / 60) % 60).padStart(2, "0") + " min" : Math.max(1, Math.round(s / 60)) + " min" }
    function day(t) { return Qt.formatDateTime(new Date(t * 1000), "dd/MM/yyyy HH:mm") }

    Component {
        id: procComp
        Process {
            id: p
            property var cb: null
            property string out: ""
            stdout: StdioCollector { onStreamFinished: p.out = text }
            onExited: { if (p.cb) p.cb(p.out); p.destroy() }
        }
    }
    function ask(args, cb) {
        const p = procComp.createObject(store, { command: ["python3", "-I", Quickshell.env("BARCH_REPO") + "/agent/perf.py"].concat(args), cb: out => {
            let d = null
            try { d = JSON.parse(out) } catch (e) {}
            store.problem = d && d.ok ? "" : d && d.error ? d.error : "agent/perf.py did not answer"
            if (d && d.ok && cb) cb(d)
        } })
        p.running = true
    }

    function refresh() {
        ask(["list"], d => {
            record = d.record
            never = d.never
            folder = d.folder
            sessions = d.sessions
            games = d.games
            loaded = true
            if (!games.some(g => g.game === game)) game = games.length ? games[0].game : ""
            if (!sessions.some(s => s.id === picked)) pick(sessions.length ? sessions[0].id : "")
            else if (live && live.id === picked) show()
        })
    }
    function pick(id) {
        if (picked === id) return
        picked = id
        detail = null
        show()
    }
    function show() {
        const id = picked
        if (id) ask(["show", id], d => { if (d.id === picked) detail = d })
    }
    function remove(id) { ask(["delete", id], () => refresh()) }
    function setRecord(on) { record = on; ask(["record", on ? "on" : "off"], () => refresh()) }
    function skip(exe, yes) { ask([yes ? "skip" : "unskip", exe], () => refresh()) }

    // a recording grows a line a minute; only the files that changed are read
    Timer { interval: 20000; repeat: true; triggeredOnStart: true; running: store.active; onTriggered: store.refresh() }
}
