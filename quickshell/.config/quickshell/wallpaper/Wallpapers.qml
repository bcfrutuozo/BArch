pragma Singleton

// Wallpapers.qml: which photo is on the desktop and on the lock screen, and its file for each monitor.
// tools/make_wallpapers.py puts them in ~/Pictures/Wallpapers/<scene>/ (primary.png for the landscape monitor,
// secondary.png for the portrait one, *-lock.png for the lock screen, thumb.png for the pickers) with scenes.json, the
// catalog: five for the dark mode, five for the light one, and the user's own (tools/my_wallpapers.py). It runs once at each start, and does nothing when all is there.
//
// Each mode has a choice of its own: one photo, or "rotate", all in turn but the ones taken out of it (pick.js: by the clock, so the desktop,
// the lock screen and Windows show the same one without telling each other). It is kept in
// ~/.local/state/quickshell/wallpaper.json, which the lock (quickshell/lock, another process) reads too.
// Pickers: BArch Control's Wallpaper page, the launcher's "b " (Launcher.qml), the Control Center's Wallpaper tile.
//   qs ipc call wallpaper status | list | set <scene|rotate|rotate-night|rotate-day> <desktop|lock|both> | render

pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import "../theme"
import "pick.js" as Pick

Singleton {
    id: root

    readonly property string dir: Quickshell.env("HOME") + "/Pictures/Wallpapers"
    readonly property string stateFile: Quickshell.env("HOME") + "/.local/state/quickshell/wallpaper.json"
    readonly property var names: ({ "DP-1": "primary" })      // the other monitors: secondary (portrait)

    property var catalog: ({ minutes: 30, scenes: [] })       // scenes: [{ id, label, description, side }]
    readonly property var scenes: Pick.side(catalog.scenes, Theme.isDark).concat(Pick.side(catalog.scenes, !Theme.isDark))   // the mode in use first
    property var choice: Pick.choices("{}")                   // { desktop: { dark, light }, lock: { dark, light } }

    SystemClock { id: clock; precision: SystemClock.Minutes }
    readonly property string desktop: Pick.scene(catalog, choice.desktop[Theme.isDark ? "dark" : "light"], Theme.isDark, clock.date.getTime())
    readonly property string lock: Pick.scene(catalog, choice.lock[Theme.isDark ? "dark" : "light"], Theme.isDark, clock.date.getTime())
    readonly property bool rotating: choice.desktop[Theme.isDark ? "dark" : "light"] === "rotate"

    FileView {
        id: catalogView
        path: root.dir + "/scenes.json"
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: {
            try {
                const c = JSON.parse(text())
                // the catalog of before 2026-12-25 has no sides: the generator is about to replace it
                if ((c.scenes || []).some(s => s.side) && JSON.stringify(c) !== JSON.stringify(root.catalog)) root.catalog = c
            } catch (e) { console.warn("wallpapers: invalid scenes.json:", e) }
        }
    }
    FileView {
        path: root.stateFile
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: {
            const c = Pick.choices(text())
            if (JSON.stringify(c) !== JSON.stringify(root.choice)) root.choice = c
        }
    }

    // the user's own photos: the script that adds one makes its files itself; this is for a list the other system sent
    FileView {
        path: Quickshell.env("HOME") + "/.local/share/barch/wallpapers/mine.json"
        watchChanges: true
        printErrors: false
        onFileChanged: { reload(); if (!root.render()) root.again = true }
    }

    // ---- the files: made when one is missing or the repo has a newer one (another system may have sent it) ----
    property bool rendering: false
    property bool again: false             // the list changed while it ran
    Process {
        id: renderProc
        command: ["sh", "-c", 'exec nice -n 10 python3 "$(readlink -f "$HOME/.config/quickshell")/../../../tools/make_wallpapers.py" "$1"', "sh", root.dir]
        stdout: StdioCollector {}
        stderr: StdioCollector { id: renderErr }
        onExited: code => {
            root.rendering = false
            catalogView.reload()
            if (root.again) { root.again = false; root.render() }
            // only a failure is notified: the wallpaper showing up says the rest (75: another one is running)
            if (code !== 0 && code !== 75) {
                console.warn("wallpapers: make_wallpapers.py failed:", renderErr.text)
                Quickshell.execDetached(["barch", "notify", "Wallpapers", "Preparing the photos failed (see the bar log).", "--app", "Wallpapers"])
            }
        }
    }
    function render() {
        if (rendering) return false
        rendering = true
        renderProc.running = true
        return true
    }
    Component.onCompleted: render()

    function path(screenName) { return desktop === "" ? "" : dir + "/" + desktop + "/" + (names[screenName] || "secondary") + ".png" }
    function thumb(id) { return dir + "/" + id + "/thumb.png" }
    function label(id) {
        if (id.startsWith("rotate")) return "All of them in turn"
        const s = catalog.scenes.find(s => s.id === id)
        return s ? s.label : id
    }
    // where a photo (or "rotate") is the choice of its mode: "Desktop & Lock Screen", "Desktop", "Lock Screen" or ""
    function usedIn(id) {
        const s = catalog.scenes.find(s => s.id === id)
        const at = t => s ? choice[t][s.side] === id : choice[t].dark === "rotate" && choice[t].light === "rotate"
        return at("desktop") && at("lock") ? "Desktop & Lock Screen" : at("desktop") ? "Desktop" : at("lock") ? "Lock Screen" : ""
    }

    // id: a photo (the choice of its own mode), "rotate" (both modes), "rotate-night" or "rotate-day"; target: "desktop" | "lock" | "both"
    function set(id, target) {
        const s = catalog.scenes.find(s => s.id === id)
        const sides = s ? [s.side] : id === "rotate" ? ["dark", "light"] : id === "rotate-night" ? ["dark"] : id === "rotate-day" ? ["light"] : []
        if (sides.length === 0) return false
        const c = JSON.parse(JSON.stringify(choice))
        for (const t of target === "both" ? ["desktop", "lock"] : [target])
            for (const side of sides) c[t][side] = s ? id : "rotate"
        choice = c
        Theme.writeFile(stateFile, JSON.stringify(c, null, 2) + "\n")
        return true
    }

    function state() {
        return { ok: true, desktop: desktop, lock: lock, rotating: rotating, minutes: catalog.minutes, choice: choice, rendering: rendering }
    }
    IpcHandler {
        target: "wallpaper"
        function status(): string { return JSON.stringify(root.state()) }
        function list(): string { return JSON.stringify(Object.assign(root.state(), { scenes: root.scenes })) }
        function set(scene: string, target: string): string {
            if (target !== "desktop" && target !== "lock" && target !== "both")
                return JSON.stringify({ ok: false, error: "target: desktop | lock | both" })
            if (!root.set(scene, target))
                return JSON.stringify({ ok: false, error: "unknown wallpaper: " + scene + " (rotate, rotate-night, rotate-day, " + root.catalog.scenes.map(s => s.id).join(", ") + ")" })
            return JSON.stringify(root.state())
        }
        // makes what is missing or old in ~/Pictures/Wallpapers
        function render(): string {
            return root.render() ? JSON.stringify(root.state()) : JSON.stringify({ ok: false, error: "already running" })
        }
    }
}
