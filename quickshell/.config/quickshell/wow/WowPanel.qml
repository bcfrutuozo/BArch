// WowPanel.qml — World of Warcraft's boss fights on the side monitor: the plan while one runs (FightPlan), what to do
// better in the next pull when it ends (FightCard); after an arena match, the same of it (MatchCard).
// agent/wow.py follows the game's own combat log (/combatlog) while the game is open; the panel goes away by itself
// at the next pull. Never takes the keyboard. `barch wow show|hide|last|list`.
pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import "../theme"
import "../screens"

Scope {
    id: root

    property var fight: null
    property bool shown: false
    property var pull: null                         // {boss, at, plan} of the fight running
    readonly property bool playing: Hyprland.toplevels.values.some(t => t.title === "World of Warcraft"
        && (t.wayland?.appId ?? "").startsWith("steam_app"))
    // the side monitor: the one that is not at the origin (the only one when there is one)
    readonly property string monitor: Screens.names.find(n => { const s = Screens.byName(n); return s && (s.x !== 0 || s.y !== 0) }) ?? Screens.names[0] ?? ""

    function clock(s) { return Math.floor(s / 60) + ":" + String(Math.floor(s) % 60).padStart(2, "0") }
    function heard(line) {
        let e
        try { e = JSON.parse(line) } catch (err) { return }
        if (e.type === "start") {
            shown = false
            pull = Date.now() / 1000 - e.at < 1200 ? e : null      // an older one is only being read again
        } else if (e.type === "arena") {
            shown = false
            pull = null
        } else if (e.type === "plan") {
            if (pull && pull.at === e.at) pull = { boss: pull.boss, at: pull.at, plan: e.plan }
        } else if (e.type === "reset") pull = null
        else if (e.fight) {
            fight = e.fight
            pull = null
            if (e.type === "end") { shown = true; console.log("[wow]", e.fight.boss ?? "arena", "log", e.late, "s late") }
        }
    }

    Process {
        running: root.playing
        onRunningChanged: if (!running) root.pull = null
        command: ["python3", "-I", Quickshell.env("HOME") + "/BArch/agent/wow.py", "watch"]
        stdout: SplitParser { onRead: line => root.heard(line) }
    }

    Process {
        id: last
        command: ["python3", "-I", Quickshell.env("HOME") + "/BArch/agent/wow.py", "last"]
        stdout: StdioCollector {
            onStreamFinished: {
                const r = JSON.parse(text)
                if (r.ok) { root.fight = r.fight; root.shown = true }
            }
        }
    }

    IpcHandler {
        target: "wow"
        function open(): string { last.running = true; return JSON.stringify({ ok: true }) }
        function hide(): string { root.shown = false; root.pull = null; return JSON.stringify({ ok: true }) }
    }

    LazyLoader {
        active: root.shown && root.fight !== null && root.monitor !== ""
        SideWindow {
            screen: Screens.byName(root.monitor)
            implicitHeight: card.item?.implicitHeight ?? 1
            Loader {
                id: card
                anchors.fill: parent
                sourceComponent: root.fight?.arena ? matchC : fightC
            }
            Component { id: matchC; MatchCard { fight: root.fight; onClosed: root.shown = false } }
            Component { id: fightC; FightCard { fight: root.fight; onClosed: root.shown = false } }
        }
    }

    LazyLoader {
        active: root.pull !== null && root.monitor !== ""
        SideWindow {
            screen: Screens.byName(root.monitor)
            implicitHeight: plan.implicitHeight
            FightPlan {
                id: plan
                anchors.fill: parent
                boss: root.pull?.boss ?? ""
                start: root.pull?.at ?? 0
                plan: root.pull?.plan ?? ({ items: [], phases: [] })
            }
        }
    }
}
