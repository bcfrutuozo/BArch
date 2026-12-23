// Store.qml — the sheet agent/wow_armory.py works out, for the character, spec and mode chosen.
pragma Singleton
pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: store

    property string who: ""                          // realm/name; empty: the one that played last
    property string spec: ""                         // empty: the one in use
    property string mode: "raid"
    readonly property var modes: [
        { id: "raid", label: "Raid", icon: "󰞇" }, { id: "mm", label: "Mythic+", icon: "󰔛" },
        { id: "solo", label: "Solo Shuffle", icon: "󰓥" }, { id: "2v2", label: "Arena 2v2", icon: "󰓥" },
        { id: "3v3", label: "Arena 3v3", icon: "󰓥" }, { id: "blitz", label: "Blitz", icon: "󰓥" }
    ]
    property var sheet: null
    property string error: ""
    property string told: ""                         // Claude's words about this sheet
    property string toldError: ""
    readonly property bool busy: ask.running
    readonly property string shown: [who, spec, mode].join(" ")
    property string tellingOf: ""                     // what the running explanation is about
    readonly property bool telling: tell.running && tellingOf === shown
    property bool tellAgain: false
    property bool again: false                       // chosen again while the last one was on its way
    property bool fresh: true                        // opening asks the site; changing spec or mode does not

    readonly property string script: Quickshell.env("BARCH_REPO") + "/agent/wow_armory.py"
    function args(what) {
        return ["python3", "-I", script, what, "--mode", mode].concat(who ? ["--character", who] : [], spec ? ["--spec", spec] : [])
    }
    function load(asking) {
        if (asking) fresh = true
        if (ask.running) { again = true; return }
        ask.command = args("sheet").concat(fresh ? ["--fresh"] : [])
        fresh = false
        ask.running = true
    }
    function choose(what, value) {
        if (store[what] === value) return
        store[what] = value
        if (what === "who") spec = ""
        told = ""; toldError = ""
        tellAgain = false
        tell.running = false                         // Windows may let it finish: its answer is dropped below
        load(false)
    }
    function explain() {
        if (telling) return
        toldError = ""
        if (tell.running) { tellAgain = true; return }
        tellingOf = shown
        tell.command = args("explain")
        tell.running = true
    }

    // ---- the simulation (agent/wow_sim.py) ----
    property var sim: null                           // {ready, source, why, paste, result}: what there is to simulate and the last result
    property string simError: ""
    property var simStep: null                       // {done, of, text} while it runs
    readonly property bool simulating: runSim.running
    readonly property bool simReading: readSim.running
    property bool readAgain: false
    readonly property string simulator: Quickshell.env("BARCH_REPO") + "/agent/wow_sim.py"
    function simOf(what) {
        return ["python3", "-I", simulator, what].concat(sheet ? ["--character", sheet.character.id, "--spec", sheet.spec] : [])
    }
    function readLast() {
        if (readSim.running) { readAgain = true; return }
        readSim.command = simOf("last")
        readSim.running = true
    }
    function simulate(pasted) {
        if (simulating || !sim) return
        simError = ""
        simStep = null
        if (pasted) {
            const text = Quickshell.clipboardText
            if (!/^talents=/m.test(text)) { simError = "The clipboard does not have the text of /simc: type /simc in the game, press Ctrl+C, and click here again."; return }
            paste.path = sim.paste
            paste.setText(text)
        }
        runSim.command = simOf("run").concat(pasted ? ["--file", sim.paste] : [])
        runSim.running = true
    }
    function stopSim() { runSim.running = false }

    function when(epoch) {
        const min = Math.round((Date.now() / 1000 - epoch) / 60)
        return min < 2 ? "just now" : min < 90 ? min + " min ago" : min < 48 * 60 ? Math.round(min / 60) + " h ago" : Math.round(min / 1440) + " days ago"
    }

    Process {
        id: ask
        stdout: StdioCollector {
            onStreamFinished: {
                if (store.again) return                                  // an answer to what is no longer asked
                let r = { ok: false, error: "no answer" }
                try { r = JSON.parse(text) } catch (e) {}
                store.error = r.ok ? "" : r.error
                if (r.ok) store.sheet = r
            }
        }
        onExited: if (store.again) { store.again = false; Qt.callLater(() => store.load(false)) }
    }
    FileView { id: paste; blockLoading: true; printErrors: false }
    Process {
        id: readSim
        stdout: StdioCollector {
            onStreamFinished: {
                if (store.readAgain) return
                try { store.sim = JSON.parse(text) } catch (e) {}
            }
        }
        onExited: if (store.readAgain) { store.readAgain = false; Qt.callLater(store.readLast) }
    }
    Process {
        id: runSim
        stdout: SplitParser {
            onRead: line => {
                let e = null
                try { e = JSON.parse(line) } catch (x) { return }
                if (e.type === "progress") store.simStep = e
                else if (e.type === "error") store.simError = e.error
            }
        }
        onExited: { store.simStep = null; store.readLast() }
    }
    Process {
        id: tell
        stdout: StdioCollector {
            onStreamFinished: {
                if (text === "" || store.tellingOf !== store.shown) return     // something else was chosen meanwhile
                let r = { ok: false, error: "no answer" }
                try { r = JSON.parse(text) } catch (e) {}
                if (r.ok) store.told = r.text
                else store.toldError = r.error
            }
        }
        onExited: if (store.tellAgain) { store.tellAgain = false; Qt.callLater(store.explain) }
    }
}
