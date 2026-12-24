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
        { id: "raid", label: "Raid", icon: "󰞇", tag: "Raid" }, { id: "mm", label: "Mythic+", icon: "󰔛", tag: "M+" },
        { id: "solo", label: "Solo Shuffle", icon: "󰓥", tag: "Solo" }, { id: "2v2", label: "Arena 2v2", icon: "󰓥", tag: "2v2" },
        { id: "3v3", label: "Arena 3v3", icon: "󰓥", tag: "3v3" }, { id: "blitz", label: "Blitz", icon: "󰓥", tag: "Blitz" }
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
        if (what !== "mode") watched = ""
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

    // ---- the week (agent/wow_week.py) ----
    property var week: null                          // {week, before, due, changes, sims, best, moves, specs...}
    property string watched: ""                      // class/spec seen in This week; empty: mine
    readonly property string mySpec: sheet ? sheet.character.class.toLowerCase().replace(/ /g, "-") + "/" + sheet.spec : ""
    property var weekStep: null
    property string weekError: ""
    property bool weekTried: false                   // once for each time the program is open
    property bool weekAgain: false
    readonly property bool updating: runWeek.running
    readonly property bool weekReading: readWeek.running
    readonly property string weekly: Quickshell.env("BARCH_REPO") + "/agent/wow_week.py"
    onSheetChanged: Qt.callLater(showWeek)             // mySpec follows the sheet, after this
    function watch(id) { watched = id; showWeek() }
    function showWeek() {
        if (mySpec === "") return
        if (readWeek.running) { weekAgain = true; return }
        readWeek.command = ["python3", "-I", weekly, "show", "--mode", mode, "--spec", watched || mySpec]
        readWeek.running = true
    }

    // ---- the account: the addon's file (agent/wow_collection.py) and the nights kept (agent/wow.py) ----
    property var collection: null                    // {ready, places, others, nearly, characters...}
    property var progress: null                      // {bosses, arenas, mistakes, fights}
    property string mineError: ""
    function readMine() {
        if (!readCollection.running) readCollection.running = true
        if (!readProgress.running) readProgress.running = true
    }
    Process {
        id: readCollection
        command: ["python3", "-I", Quickshell.env("BARCH_REPO") + "/agent/wow_collection.py", "show"]
        stdout: StdioCollector {
            onStreamFinished: {
                let r = { ok: false, error: "no answer" }
                try { r = JSON.parse(text) } catch (e) {}
                store.mineError = r.ok ? "" : r.error
                if (r.ok) store.collection = r
            }
        }
    }
    Process {
        id: readProgress
        command: ["python3", "-I", Quickshell.env("BARCH_REPO") + "/agent/wow.py", "progress"]
        stdout: StdioCollector { onStreamFinished: { try { store.progress = JSON.parse(text) } catch (e) {} } }
    }

    // ---- the fights (agent/wow_live.py): counted from the combat log while the game writes it, once the Live tab was opened ----
    property var liveState: null                     // {reading: % of what was behind, at, log, written}
    property var liveFight: null                     // the one of now, or the last that ended
    property var pickedFight: null
    property var fights: []                          // the ones kept, the oldest first
    property int livePick: 0                         // one of them; 0: now
    property string liveError: ""
    readonly property var shownFight: livePick === 0 ? liveFight : pickedFight
    readonly property string live: Quickshell.env("BARCH_REPO") + "/agent/wow_live.py"
    function watchLive() { liveError = ""; readLive.running = true }
    function pickFight(id) {
        livePick = id
        deepFight = null
        deepError = ""
        if (id !== 0) readFight(id)
    }
    // ---- one of them in full (agent/wow_deep.py), read again from the log ----
    property var deepFight: null
    property string deepError: ""
    readonly property bool deepBusy: readDeep.running
    function dive(id) {
        if (readDeep.running) return
        deepError = ""
        readDeep.asked = id
        readDeep.command = ["python3", "-I", Quickshell.env("BARCH_REPO") + "/agent/wow_deep.py", String(id)]
        readDeep.running = true
    }
    Process {
        id: readDeep
        property int asked: 0
        stdout: StdioCollector {
            onStreamFinished: {
                let r = { ok: false, error: "no answer" }
                try { r = JSON.parse(text) } catch (e) {}
                if (store.shownFight?.id !== readDeep.asked) return          // another one was chosen meanwhile
                store.deepError = r.ok ? "" : "Deep dive: " + r.error + "."
                store.deepFight = r.ok ? r.fight : null
            }
        }
    }
    function readFight(id) {
        if (oneFight.running) { oneFight.next = id; return }
        oneFight.asked = id
        oneFight.command = ["python3", "-I", live, "show", String(id)]
        oneFight.running = true
    }
    Process {
        id: readLive
        command: ["python3", "-I", store.live, "watch"]
        stdout: SplitParser {
            onRead: line => {
                let e = null
                try { e = JSON.parse(line) } catch (x) { return }
                if (e.type === "state") store.liveState = e
                else if (e.type === "fight") store.liveFight = e.fight
                else if (e.type === "list") {
                    store.fights = e.fights
                    if (store.liveFight === null && e.fights.length > 0) store.readFight(e.fights[e.fights.length - 1].id)
                }
            }
        }
        onExited: store.liveError = "The combat log is no longer being read: press Refresh."
    }
    Process {
        id: oneFight
        property int asked: 0
        property int next: 0
        stdout: StdioCollector {
            onStreamFinished: {
                let r = { ok: false }
                try { r = JSON.parse(text) } catch (e) {}
                if (!r.ok) return
                if (store.livePick === oneFight.asked) store.pickedFight = r.fight
                else if (store.livePick === 0 && !store.liveFight?.live) store.liveFight = r.fight
            }
        }
        onExited: if (next !== 0) { const id = next; next = 0; Qt.callLater(() => store.readFight(id)) }
    }

    // the game wrote the addon's file (/barch, /reload, a logout): everything follows what is worn now
    FileView {
        path: store.collection?.file ?? ""
        watchChanges: true
        printErrors: false
        onFileChanged: written.restart()
    }
    Timer {
        id: written
        interval: 1500                                // the game writes some files one after the other
        onTriggered: {
            store.load(false)
            store.readMine()
            if (store.sim !== null) store.readLast()
        }
    }

    // the combat logs of days ago are packed (agent/wow_archive.py); on the cores away from the game, nobody waits for it
    Process { running: true; command: ["python3", "-I", Quickshell.env("BARCH_REPO") + "/agent/wow_archive.py", "pack"] }

    // ---- the window: the side bar open or closed, kept ----
    property bool sideOpen: true
    function setSide(open) { sideOpen = open; look.setText(JSON.stringify({ side: open })) }
    FileView {
        id: look
        path: Quickshell.env("HOME") + "/.local/state/barch/wow/window.json"
        blockLoading: true
        printErrors: false
    }
    Component.onCompleted: { try { sideOpen = JSON.parse(look.text()).side !== false } catch (e) {} }

    // ---- tooltips (Hint, HintCard) ----
    property var hinted: null                        // the Hint under the mouse
    property var tips: ({})                          // the items' already read
    property var tipWanted: null
    function hint(h) { hinted = h }
    function unhint(h) { if (hinted === h) hinted = null }
    function tipKey(i) { return JSON.stringify([i.id, i.bonus ?? [], i.ench ?? 0, i.gems ?? [], i.ilvl ?? 0]) }
    // a piece worn, as a tooltip wants it
    function pieceOf(it) { return it ? { id: it.id, bonus: it.bonus, ench: it.enchant, gems: it.gems, ilvl: it.ilvl } : null }
    // one of a list: shown at the item level I wear, so that both can be compared
    function goalOf(it, ilvl) { return it && it.id ? { id: it.id, ilvl: it.ilvl ?? ilvl ?? 0 } : null }
    // the number of a consumable, gem or enchantment known only by its name
    readonly property var named: {
        const out = {}
        for (const b of sheet?.carry ?? []) for (const k of b.list) for (const i of k.items) out[i.name] = i.id
        for (const k in sheet?.best.gems ?? {}) for (const g of sheet.best.gems[k]) out[g.name] = g.id
        return out
    }
    function fetchTip(i) {
        if (tips[tipKey(i)]) return
        tipWanted = i
        if (!askTip.running) nextTip()
    }
    function nextTip() {
        const i = tipWanted
        tipWanted = null
        if (!i || tips[tipKey(i)]) return
        askTip.key = tipKey(i)
        askTip.command = ["python3", "-I", script, "tip", "--ref", JSON.stringify(i)]
        askTip.running = true
    }
    Process {
        id: askTip
        property string key: ""
        stdout: StdioCollector {
            onStreamFinished: {
                let r = { error: "no answer" }
                try { r = JSON.parse(text) } catch (e) {}
                const all = Object.assign({}, store.tips)
                all[askTip.key] = r
                store.tips = all
            }
        }
        onExited: Qt.callLater(store.nextTip)
    }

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
    Process {
        id: readWeek
        stdout: StdioCollector {
            onStreamFinished: {
                if (store.weekAgain) return
                try { store.week = JSON.parse(text) } catch (e) { return }
                if (store.week.due && !store.weekTried) {         // the timer does it on Linux; Windows, and a week begun with the machine off, here
                    store.weekTried = true
                    store.weekError = ""
                    runWeek.command = ["python3", "-I", store.weekly, "update"]
                    runWeek.running = true
                }
            }
        }
        onExited: if (store.weekAgain) { store.weekAgain = false; Qt.callLater(store.showWeek) }
    }
    Process {
        id: runWeek
        stdout: SplitParser {
            onRead: line => {
                let e = null
                try { e = JSON.parse(line) } catch (x) { return }
                if (e.type === "progress") store.weekStep = e
                else if (e.type === "error") store.weekError = "This week: " + e.error + "."
            }
        }
        onExited: { store.weekStep = null; store.showWeek() }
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
