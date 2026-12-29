pragma ComponentBehavior: Bound
// The window of BArch Files (src/files/main.cpp). What it does to files goes through Ops (src/files/ops.h); deleting for good is always asked.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQml.Models
import BArch.Ui
import BArch.Kit

Window {
    id: win
    property string where: ""
    property string demo: ""          // --show, for a picture
    property bool keep: true          // a picture must not change what the window remembers
    property int at: 0
    property bool panel: Places.setting("panel", true) === true
    property bool showHidden: Places.setting("hidden", false) === true
    readonly property TabPage page: pages.count > at ? pages.itemAt(at) as TabPage : null
    readonly property Folder folder: page ? page.folder : null
    // a trash itself is open (each disk has its own), not a folder thrown into it: only what is directly in it can be deleted or put back
    readonly property var trashes: Places.trash.all || []
    readonly property bool inTrash: folder !== null && !folder.results && trashes.some(t => t.path === folder.path)
    readonly property bool working: page !== null && page.pane.activeFocus
    readonly property bool ready: folder !== null && !folder.loading && !folder.searching          // --grab waits for it

    title: Pick.on ? Pick.ask.title || "Choose a file" : page ? page.title + " - BArch Files" : "BArch Files"
    width: 1400; height: 860
    minimumWidth: 640; minimumHeight: 420
    visible: true
    color: Ui.base

    // another start of the program asks this one instead (appwindow.cpp)
    function summon(to) {
        leaving = false
        Places.refresh()          // the drive that asked for it may be new
        if (visibility === Window.Minimized || !visible) showNormal()
        raise()
        requestActivate()
        if (to) newTab(to)
        else if (!page) newTab(Places.home)
    }
    function save(key, value) { if (keep) Places.set(key, value) }

    ListModel { id: tabs }
    function newTab(path) {
        if (Pick.on && tabs.count) { go(path); return }          // a file dialog has one
        tabs.append({ start: path, title: "" })
        at = tabs.count - 1
        focusFiles()
    }
    function closeTab(i) {
        if (tabs.count === 1) { win.close(); return }
        tabs.remove(i)
        at = i < at || at >= tabs.count ? Math.max(0, at - 1) : at
        saveTabs()
        focusFiles()
    }
    readonly property bool asking: menu.opened || commands.opened || props.opened || purge.opened || naming.opened || password.opened || compares.opened || taken.opened || reports.opened || phone.opened || filters.opened || look.visible || pick.asking
    // not when what closed (the menu) left a question open: the Enter meant for it would open the selected folder
    function focusFiles() { Qt.callLater(() => { if (win.page && !win.asking) win.page.pane.takeFocus() }) }
    // the tabs as they were left, when it opens with nowhere to go
    function saveTabs() { tabsLater.restart() }
    Timer {
        id: tabsLater
        interval: 800
        onTriggered: { const l = []; for (let i = 0; i < pages.count; ++i) { const p = pages.itemAt(i) as TabPage; if (p) l.push(p.first.packed !== "" ? p.first.packed.slice(0, p.first.packed.lastIndexOf("/")) || "/" : p.first.path) } win.save("tabs", l); win.save("tab", win.at) }
    }
    onAtChanged: { focusFiles(); saveTabs() }
    Component.onCompleted: {
        const old = where === "" && keep && Places.setting("tabs", null) || [], last = Places.setting("tab", 0)
        for (const p of old) newTab(p)
        if (!old.length) newTab(where !== "" ? where : Places.home)
        else at = Math.min(Math.max(0, last), tabs.count - 1)
        if (Pick.on) Qt.callLater(() => { if (pick.only.length && pick.only.every(o => /^image\/|\.(png|jpe?g|webp|gif|avif)$/i.test(o))) page.grid = true; pick.start() })
        if (demo === "grid") Qt.callLater(() => setView(true))
        if (demo === "two") Qt.callLater(() => page.setTwo(true))
        if (demo === "look") demoLook.start()
        if (demo === "commands") Qt.callLater(palette)
        if (demo.startsWith("find:") || demo.startsWith("text:")) Qt.callLater(() => { finder.inside = demo.startsWith("text:"); finder.text = demo.slice(5); win.find() })
    }
    Timer { id: demoLook; interval: 800; onTriggered: { if (win.folder.current < 0) win.folder.pick(0); look.open(win.folder) } }

    function setView(grid) { if (!page) return; if (page.two) page.setTwo(false); page.grid = grid; save("grid", grid); page.pane.takeFocus() }
    function togglePanel() { panel = !panel; save("panel", panel) }
    function toggleHidden() { showHidden = !showHidden; save("hidden", showHidden) }
    function go(path) { if (page) { page.folder.open(path); page.pane.takeFocus() } }
    readonly property bool packed: folder !== null && folder.packed !== ""          // inside an archive: it is looked at and taken out of, not changed
    readonly property bool still: inTrash || packed          // where nothing is made or renamed
    function openFile(f) {
        if (Pick.on) { pick.open(f); return }
        if (f.dir) go(f.path)
        else if (packed) Ops.openInside(f.path)
        else if (Ops.isArchive(f.name)) { folder.enter(f.path); page.pane.takeFocus() }
        else Desk.open(f.path)
    }
    function picks(of) { return Array.from(of.selection) }          // a copy: the list itself would follow the selection while a question is open
    function openPicked() { if (Pick.on) { pick.accept(); return } const l = picks(folder); if (l.length === 1) openFile(folder.at(folder.current)); else for (const p of l) if (packed) Ops.openInside(p); else Desk.open(p) }
    readonly property string beside_: packed ? folder.packed.slice(0, folder.packed.lastIndexOf("/")) || "/" : ""          // the folder the archive is in
    function compress(paths) {
        const base = paths.length === 1 ? paths[0].split("/").pop() : (Places.label(folder.path) || "files")
        naming.ask("Compress " + count(paths) + ": .zip, .7z or .tar.zst", base + ".zip", "Create", base.length, name => {
            if (/\.(zip|7z|tar|tar\.(gz|xz|zst|bz2))$/i.test(name)) Ops.compress(paths, name); else Ops.compress(paths, name + ".zip")
        })
    }
    function count(paths) { return paths.length === 1 ? "“" + paths[0].split("/").pop() + "”" : paths.length + " items" }
    function clip(paths, cut) { if (!paths.length) return; if (packed) { cut = false; Ops.clipInside(folder.packed, paths) } else Ops.clip(paths, cut); say(count(paths) + (cut ? " to be moved: Ctrl+V where it goes" : " ready to paste"), false) }
    function paste(dir) { if (still && dir.startsWith(folder.path)) say(packed ? "Nothing is put into an archive: extract it, or compress it again" : "Nothing is pasted in the trash", true); else Ops.paste(dir) }
    function throwAway(paths) { if (paths.length && !packed) Ops.trash(paths) }
    function forever(paths) { if (paths.length && !packed) purge.askOutside(paths, "") }
    function rename(path, dir) {
        const old = path.split("/").pop(), tar = old.match(/\.tar\.\w+$/), dot = tar ? tar.index : old.lastIndexOf(".")
        naming.ask("Rename", old, "Rename", dir || dot <= 0 ? 0 : dot, name => Ops.rename(path, name))
    }
    function makeFolder(dir) { naming.ask("New folder", "New folder", "Create", 0, name => Ops.makeFolder(dir, name)) }
    function makeFile(dir) { naming.ask("New file", "New file.txt", "Create", 8, name => Ops.makeFile(dir, name)) }
    // to the other pane: the way of the two-pane file managers
    function across(move) {
        const paths = picks(folder), to = page.other.path
        if (!paths.length || page.other.packed !== "") return
        if (packed) { Ops.extract(folder.packed, paths, to); return }
        if (to === folder.path) { say("Both panes are in the same folder", true); return }
        if (move) Ops.move(paths, to); else Ops.copy(paths, to)
    }
    // let go over a folder: always asked, since the hand may slip
    function fell(paths, dir, x, y) {
        if (Pick.on && !paths.some(p => p.startsWith(folder.path + "/"))) { go(paths[0]); return }          // let go over a dialog: that is the one
        const own = paths.filter(p => p !== dir && p.slice(0, p.lastIndexOf("/") || 1) !== dir), name = dir === Places.home ? "Home" : Places.label(dir)
        if (!own.length) return
        if (trashes.some(t => t.path === dir)) { menu.openAt(x, y, [{ label: "Move " + count(own) + " to the trash", icon: "\u{F01B4}", run: () => Ops.trash(own) }, { label: "Cancel", icon: "\u{F0156}", run: () => {} }]); return }
        const move = { label: "Move to " + name, icon: "\u{F01BE}", run: () => Ops.move(own, dir) }, copy = { label: "Copy to " + name, icon: "\u{F018F}", run: () => Ops.copy(own, dir) }
        menu.openAt(x, y, (Ops.sameDisk(own[0], dir) ? [move, copy] : [copy, move]).concat([{ line: true }, { label: "Cancel", icon: "\u{F0156}", run: () => {} }]))
    }
    Connections {
        target: Ops
        function onSay(text, bad) { win.say(text, bad) }
        function onReport(title, fails) { reports.show(title, fails) }
        function onWantErase(paths) { purge.askOutside(paths, "There is no trash where " + (paths.length === 1 ? "it is." : "they are.")) }
        function onTouched() { Places.refresh() }
        function onFinished(text, bad, seconds) { if (seconds >= 10 && !win.active) Desk.notify(bad ? "The copy needs a look" : "Copy done", text) }
        function onOpened(file) { Desk.open(file) }
        function onWantPassword(archive, what, dir, again) { password.ask(archive.split("/").pop(), again, word => Ops.extract(archive, what, dir, word)) }
        function onQuestionChanged() { if (Ops.question.id !== undefined && !win.visible) win.summon("") }
        function onRunningChanged() { if (win.leaving && !Ops.busy) Qt.quit() }
    }
    // closed in the middle of a copy: the window goes, the copy goes on
    property bool leaving: false
    onClosing: e => {
        if (!Ops.busy) return
        e.accepted = false
        if (Ops.question.id !== undefined) return
        leaving = true
        hide()
        Desk.notify("Still copying", "BArch Files goes on in the background and closes when it is done.")
    }
    function say(text, bad) { toast.text = text; toast.bad = bad; toastOff.restart() }

    // ---- what the right click and Ctrl+K offer
    function menuFor(of, row, x, y) {
        const f = row >= 0 ? of.at(row) : null
        if (f && (f.kind === "text" || f.kind === "other") && of.selection.length === 1) Desk.editable(f.path, text => win.showMenu(of, row, x, y, text))
        else showMenu(of, row, x, y, false)
    }
    function showMenu(of, row, x, y, text) {
        const list = [], last = [], paths = picks(of), f = row >= 0 ? of.at(row) : null, one = paths.length === 1
        const files = f && paths.length > 0 && !(one && f.dir)
        if (f) {
            list.push({ label: "Open", icon: "\u{F03CC}", keys: "Enter", run: () => win.openPicked() })
            if (one && f.dir) list.push({ label: "Open in a new tab", icon: "\u{F0415}", run: () => win.newTab(f.path) })
            if (one && f.dir) list.push({ label: "Open in the second pane", icon: "\u{F0728}", run: () => win.beside(f.path) })
            if (text) list.push({ label: "Open in Neovim", icon: "\u{F0169}", run: () => Desk.edit(f.path) })
            if (text && Desk.linuxHere) list.push({ label: "Open in Neovim as root", icon: "\u{F0483}", run: () => Desk.editAsRoot(f.path) })
            if (one && !win.packed) list.push({ label: "Open with…", icon: "\u{F003B}", run: () => win.openWith(f, x, y) })
            if (one && !f.dir && !win.packed && Ops.isArchive(f.name)) list.push({ label: "Extract here", icon: "\u{F05C4}", run: () => Ops.extract(f.path, [], f.path.slice(0, f.path.lastIndexOf("/")) || "/") })
            if (win.packed) list.push({ label: "Extract beside the archive", icon: "\u{F05C4}", run: () => Ops.extract(of.packed, paths, win.beside_) })
            if (paths.length === 2 && !win.packed && !f.dir) list.push({ label: "Compare the two", icon: "\u{F08AA}", run: () => win.compare(of) })
            if (one && of.results) list.push({ label: "Show in its folder", icon: "\u{F0770}", run: () => win.go(f.path) })
            if (files && !win.packed) list.push({ label: "Preview", icon: "\u{F0208}", keys: "Space", run: () => look.open(of) })
            list.push({ line: true })
            if (win.inTrash) {
                if (Desk.linuxHere) list.push({ label: "Put back", icon: "\u{F054C}", run: () => Ops.restore(paths) })
                list.push({ label: "Delete forever…", icon: "\u{F0A7A}", keys: "Del", run: () => win.purgePicked() }, { line: true })
            }
            if (!win.packed) list.push({ label: "Cut", icon: "\u{F0190}", keys: "Ctrl+X", run: () => win.clip(paths, true) })
            list.push({ label: "Copy", icon: "\u{F018F}", keys: "Ctrl+C", run: () => win.clip(paths, false) })
            if (one && f.dir && Ops.canPaste && !win.packed) list.push({ label: "Paste into this folder", icon: "\u{F0192}", run: () => win.paste(f.path) })
            if (!win.still) {
                if (one) list.push({ label: "Rename…", icon: "\u{F0CB6}", keys: "F2", run: () => win.rename(f.path, f.dir) })
                list.push({ label: "Move to the trash", icon: "\u{F01B4}", keys: "Del", run: () => win.throwAway(paths) }, { label: "Compress…", icon: "\u{F05C4}", run: () => win.compress(paths) })
            }
            list.push({ line: true })
            if (files && Desk.linuxHere && !win.packed) list.push({ label: "Send to the iPhone", icon: "\u{F011C}", run: () => phone.send(paths) })
            list.push({ label: one ? "Copy its address" : "Copy their addresses", icon: "\u{F0337}", keys: "Ctrl+Shift+C", run: () => Desk.copyText(paths.join("\n")) })
            if (one && !win.packed) last.push({ line: true }, { label: "Properties", icon: "\u{F02FD}", keys: "Alt+Enter", run: () => props.show(f.path) })
            if (one && f.dir && !win.packed) list.push({ label: Places.isPinned(f.path) ? "Unpin" : "Pin to the sidebar", icon: "\u{F0403}", run: () => Places.isPinned(f.path) ? Places.unpin(f.path) : Places.pin(f.path) })
        } else {
            if (Ops.undoText !== "") list.push({ label: "Undo " + Ops.undoText, icon: "\u{F054C}", keys: "Ctrl+Z", run: () => Ops.undo() })
            if (!win.still) {
                if (Ops.canPaste) list.push({ label: "Paste", icon: "\u{F0192}", keys: "Ctrl+V", run: () => win.paste(of.path) })
                list.push({ label: "New folder…", icon: "\u{F0257}", keys: "Ctrl+Shift+N", run: () => win.makeFolder(of.path) }, { label: "New file…", icon: "\u{F0224}", run: () => win.makeFile(of.path) }, { line: true })
            }
            list.push({ label: "Terminal here", icon: "\u{F018D}", keys: "F4", run: () => Desk.terminal(of.path) })
            list.push({ label: "Select everything", icon: "\u{F0486}", keys: "Ctrl+A", run: () => of.all() })
            list.push({ label: win.showHidden ? "Hide hidden files" : "Show hidden files", icon: "\u{F0209}", keys: "Ctrl+H", run: () => win.toggleHidden() })
            if (!Places.isPinned(of.path)) list.push({ label: "Pin to the sidebar", icon: "\u{F0403}", run: () => Places.pin(of.path) })
            list.push({ line: true })
            list.push({ label: "Copy this folder's address", icon: "\u{F0337}", run: () => Desk.copyText(of.path) })
            last.push({ label: "Properties of this folder", icon: "\u{F02FD}", run: () => props.show(of.path) })
        }
        menu.openAt(x, y, list.concat(last))
    }
    // from the older to the newer
    function compare(of) {
        const two = of.byDate()
        compares.show(two[0], two[1], two[0].split("/").pop(), two[1].split("/").pop())
    }
    function openWith(f, x, y) {
        if (!Desk.linuxHere) { Desk.choose(f.path); return }
        Desk.apps(f.path, apps => {
            if (!apps.length) { win.say("No program is known for this kind of file", true); return }
            menu.openAt(x, y, apps.map(a => ({ label: a.name, icon: "\u{F0614}", run: () => Desk.openWith(a.id, [f.path]) })))
        })
    }
    function purgePicked() { if (inTrash && folder.selection.length) purge.ask(picks(folder), false) }
    function emptyTrash() { Desk.trashed(paths => { if (paths.length) purge.ask(paths, true) }) }
    function beside(path) { if (Pick.on) return; page.setTwo(true); page.side = 1; page.folder.open(path); page.pane.takeFocus() }
    function placeMenu(p) {
        if (!p.mounted) return
        if (p.path === Places.trash.path) { menu.openAt(hover.point.position.x, hover.point.position.y, [{ label: "Open", icon: "\u{F03CC}", run: () => win.go(p.path) }, { label: "Empty the trash…", icon: "\u{F0A7A}", run: () => win.emptyTrash() }]); return }
        const own = p.own === true
        const list = [{ label: "Open", icon: "\u{F03CC}", run: () => win.go(p.path) }, { label: "Open in a new tab", icon: "\u{F0415}", run: () => win.newTab(p.path) },
            { label: "Open in the second pane", icon: "\u{F0728}", run: () => win.beside(p.path) }]
        if (p.locks) list.push({ line: true }, { label: "Lock", icon: "\u{F033E}", run: () => sidebar.lock(p) })
        if (own) list.push({ line: true }, { label: "Unpin", icon: "\u{F0404}", run: () => Places.unpin(p.path) })
        menu.openAt(hover.point.position.x, hover.point.position.y, list)
    }
    function palette() {
        const list = []
        for (const group of [Places.pinned, Places.computer, Places.devices, Places.network]) for (const p of group)
            if (p.mounted) list.push({ label: p.label, icon: p.icon, also: "go to " + p.path, run: () => win.go(p.path) })
        list.push({ label: "List", icon: "\u{F0572}", keys: "Ctrl+1", also: "view", run: () => win.setView(false) }, { label: "Grid with pictures", icon: "\u{F0570}", keys: "Ctrl+2", also: "view thumbnails", run: () => win.setView(true) },
            { label: "What takes room", icon: "\u{F0126}", keys: "Ctrl+3", also: "size space disk usage biggest", run: () => win.folder.measuring = !win.folder.measuring }, { label: "Filters", icon: "\u{F0232}", also: "search kind type size date", run: () => filters.open() },
            { label: "Two panes", icon: "\u{F0728}", keys: "F3", also: "view second split", run: () => win.page.setTwo(!win.page.two) }, { label: "Side panel", icon: "\u{F0208}", keys: "F9", also: "preview", run: win.togglePanel },
            { label: win.showHidden ? "Hide hidden files" : "Show hidden files", icon: "\u{F0209}", keys: "Ctrl+H", run: win.toggleHidden },
            { label: "New folder", icon: "\u{F0257}", keys: "Ctrl+Shift+N", also: "create directory", run: () => win.makeFolder(win.folder.path) }, { label: "New file", icon: "\u{F0224}", also: "create text", run: () => win.makeFile(win.folder.path) },
            { label: "Paste", icon: "\u{F0192}", keys: "Ctrl+V", run: () => win.paste(win.folder.path) }, { label: "Undo" + (Ops.undoText !== "" ? " " + Ops.undoText : ""), icon: "\u{F054C}", keys: "Ctrl+Z", also: "take back", run: () => Ops.undo() },
            { label: "Empty the trash", icon: "\u{F0A7A}", also: "delete", run: () => win.emptyTrash() },
            { label: "New tab", icon: "\u{F0415}", keys: "Ctrl+T", run: () => win.newTab(win.folder.path) }, { label: "Search inside files", icon: "\u{F0349}", keys: "Ctrl+Shift+F", also: "text find", run: () => finder.start(true) },
            { label: "Search by name", icon: "\u{F0349}", keys: "Ctrl+F", also: "find", run: () => finder.start(false) }, { label: "Type an address", icon: "\u{F024B}", keys: "Ctrl+L", also: "path", run: () => bar.edit() },
            { label: "Terminal here", icon: "\u{F018D}", keys: "F4", run: () => Desk.terminal(win.folder.path) }, { label: "Properties", icon: "\u{F02FD}", keys: "Alt+Enter", also: "details permissions owner size btrfs", run: () => props.show(win.folder.currentPath || win.folder.path) }, { label: "Read the folder again", icon: "\u{F0450}", keys: "Ctrl+R", also: "refresh reload", run: () => win.folder.refresh() })
        for (const [key, name] of [["name", "Name"], ["modified", "Date"], ["size", "Size"]]) list.push({ label: "Sort by " + name.toLowerCase(), icon: "\u{F04BA}", also: "order", run: () => win.folder.sortBy(key) })
        commands.show(list)
    }

    // ---- searching
    function find() { if (!folder) return; if (finder.text.trim() === "") folder.clearSearch(); else if (finder.text.trim().length > 1 || !finder.inside) folder.search(finder.text, finder.inside) }
    Connections {          // another folder: the search was of the one before
        target: win.folder
        function onPathChanged() { finder.quiet = true; finder.text = ""; finder.quiet = false; findLater.stop() }
        function onStateChanged() { if (!win.folder.results && !findLater.running && finder.text !== "") { finder.quiet = true; finder.text = ""; finder.quiet = false } }
        function onOrderChanged() { win.save("sort", win.folder.sortKey); win.save("descending", win.folder.descending) }
    }
    Timer { id: findLater; interval: finder.inside ? 450 : 200; onTriggered: win.find() }

    Shortcut { sequences: ["Ctrl+T"]; onActivated: win.newTab(win.folder.path) }
    Shortcut { sequences: ["Ctrl+W"]; onActivated: win.closeTab(win.at) }
    Shortcut { sequences: ["Ctrl+Tab", "Ctrl+PgDown"]; onActivated: win.at = (win.at + 1) % tabs.count }
    Shortcut { sequences: ["Ctrl+Shift+Tab", "Ctrl+PgUp"]; onActivated: win.at = (win.at + tabs.count - 1) % tabs.count }
    Shortcut { sequences: ["Alt+Left", "Back"]; onActivated: win.folder.back() }
    Shortcut { sequences: ["Alt+Right", "Forward"]; onActivated: win.folder.forward() }
    Shortcut { sequences: ["Alt+Up"]; onActivated: win.folder.up() }
    Shortcut { sequences: ["Alt+Home"]; onActivated: win.go(Places.home) }
    Shortcut { sequences: ["Ctrl+L"]; onActivated: bar.edit() }
    Shortcut { sequences: ["F6"]; onActivated: if (win.page.two) win.across(true); else bar.edit() }
    Shortcut { sequences: ["F5"]; onActivated: if (win.page.two) win.across(false); else win.folder.refresh() }
    Shortcut { sequences: ["Ctrl+F"]; onActivated: finder.start(false) }
    Shortcut { sequences: ["Ctrl+Shift+F"]; onActivated: finder.start(true) }
    Shortcut { sequences: ["Ctrl+K"]; onActivated: win.palette() }
    Shortcut { sequences: ["Ctrl+H"]; onActivated: win.toggleHidden() }
    Shortcut { sequences: ["Ctrl+R"]; onActivated: win.folder.refresh() }
    Shortcut { sequences: ["Ctrl+1"]; onActivated: win.setView(false) }
    Shortcut { sequences: ["Ctrl+2"]; onActivated: win.setView(true) }
    Shortcut { sequences: ["Ctrl+3"]; onActivated: win.folder.measuring = !win.folder.measuring }
    Shortcut { sequences: ["F3"]; enabled: !Pick.on; onActivated: win.page.setTwo(!win.page.two) }
    Shortcut { sequences: ["F4"]; onActivated: Desk.terminal(win.folder.path) }
    Shortcut { sequences: ["F9"]; onActivated: win.togglePanel() }
    Shortcut { sequences: ["Tab"]; enabled: win.page !== null && win.page.two && win.page.pane.activeFocus; onActivated: win.page.swap() }
    Shortcut { sequences: ["Ctrl+A"]; enabled: win.page !== null && win.page.pane.activeFocus; onActivated: win.folder.all() }
    Shortcut { sequences: ["Ctrl+C"]; enabled: win.working; onActivated: win.clip(win.picks(win.folder), false) }
    Shortcut { sequences: ["Ctrl+X"]; enabled: win.working; onActivated: win.clip(win.picks(win.folder), true) }
    Shortcut { sequences: ["Ctrl+V"]; enabled: win.working; onActivated: win.paste(win.folder.path) }
    Shortcut { sequences: ["Ctrl+Z"]; enabled: win.working; onActivated: Ops.undo() }
    Shortcut { sequences: ["Ctrl+Shift+N"]; enabled: win.folder !== null && !win.still; onActivated: win.makeFolder(win.folder.path) }
    Shortcut { sequences: ["F2"]; enabled: win.working && !win.still; onActivated: if (win.folder.selection.length === 1) win.rename(win.folder.selection[0], win.folder.at(win.folder.current).dir) }
    Shortcut { sequences: ["Shift+Delete"]; enabled: win.working; onActivated: if (win.inTrash) win.purgePicked(); else win.forever(win.picks(win.folder)) }
    Shortcut { sequences: ["Ctrl+Shift+C"]; onActivated: { const l = win.picks(win.folder); Desk.copyText(l.length ? l.join("\n") : win.folder.path); win.say("Address copied", false) } }
    Shortcut { sequences: ["Alt+Return", "Alt+Enter"]; onActivated: props.show(win.folder.currentPath || win.folder.path) }
    Shortcut { sequences: ["Delete"]; enabled: win.working; onActivated: if (win.inTrash) win.purgePicked(); else win.throwAway(win.picks(win.folder)) }
    Shortcut { sequences: ["Escape"]; enabled: win.page !== null && win.page.pane.activeFocus; onActivated: if (win.folder.results) win.folder.clearSearch(); else if (Pick.on && !win.folder.selection.length) win.close(); else win.folder.none() }

    Item {
        id: root
        anchors.fill: parent
        HoverHandler { id: hover }
        TapHandler { acceptedButtons: Qt.BackButton; onTapped: win.folder.back() }
        TapHandler { acceptedButtons: Qt.ForwardButton; onTapped: win.folder.forward() }
        RowLayout {
            anchors.fill: parent
            spacing: 0
            SideBar {
                id: sidebar
                Layout.fillHeight: true; Layout.preferredWidth: 214
                here: win.folder ? win.folder.path : ""
                onGo: (path, newTab) => newTab ? win.newTab(path) : win.go(path)
                onMenuFor: place => win.placeMenu(place)
                onSay: (text, bad) => win.say(text, bad)
                onFell: (paths, dir, x, y) => win.fell(paths, dir, x, y)
            }
            ColumnLayout {
                Layout.fillWidth: true; Layout.fillHeight: true
                spacing: 0
                Rectangle {          // the tabs
                    id: strip
                    Layout.fillWidth: true; implicitHeight: 42
                    color: Ui.sunken
                    readonly property int each: Math.min(200, Math.floor((width - 56) / Math.max(1, tabs.count)) - 4)
                    Txt { visible: Pick.on; anchors.verticalCenter: parent.verticalCenter; x: 16; width: parent.width - 32; text: win.title; font.bold: true }
                    Row {
                        visible: !Pick.on
                        x: 8; y: 6
                        spacing: 4
                        Repeater {
                            model: tabs
                            Rectangle {
                                id: tab
                                required property int index
                                required property string title
                                readonly property bool on: win.at === index
                                width: strip.each; height: 36
                                topLeftRadius: 8; topRightRadius: 8
                                color: on ? Ui.base : over.containsMouse ? Ui.faint : "transparent"
                                MouseArea {
                                    id: over
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                                    onClicked: e => { if (e.button === Qt.MiddleButton) win.closeTab(tab.index); else win.at = tab.index }
                                }
                                Catch {
                                    dir: pages.count > tab.index && pages.itemAt(tab.index) ? (pages.itemAt(tab.index) as TabPage).folder.path : ""
                                    onFell: (paths, dir, x, y) => win.fell(paths, dir, x, y)
                                    onContainsDragChanged: if (containsDrag) linger.restart(); else linger.stop()
                                    Timer { id: linger; interval: 600; onTriggered: win.at = tab.index }
                                }
                                Glyph { x: 12; anchors.verticalCenter: parent.verticalCenter; text: "\u{F024B}"; color: tab.on ? Ui.accent : Ui.subtext }
                                Txt { x: 38; width: parent.width - 68; anchors.verticalCenter: parent.verticalCenter; text: tab.title; color: tab.on ? Ui.text : Ui.subtext }
                                Glyph {
                                    visible: over.containsMouse || shut.containsMouse || tab.on
                                    anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                                    text: "\u{F0156}"; font.pixelSize: 13
                                    color: shut.containsMouse ? Ui.red : Ui.subtext
                                    MouseArea { id: shut; anchors.fill: parent; anchors.margins: -5; hoverEnabled: true; onClicked: win.closeTab(tab.index) }
                                }
                            }
                        }
                        Tool { y: 3; icon: "\u{F0415}"; hint: "New tab (Ctrl+T)"; onHit: win.newTab(win.folder.path) }
                    }
                }
                RowLayout {          // the toolbar
                    Layout.fillWidth: true; Layout.margins: 8
                    spacing: 4
                    Tool { icon: "\u{F0141}"; hint: "Back (Alt+Left)"; off: !win.folder || !win.folder.canBack; onHit: win.folder.back() }
                    Tool { icon: "\u{F0142}"; hint: "Forward (Alt+Right)"; off: !win.folder || !win.folder.canForward; onHit: win.folder.forward() }
                    Tool { icon: "\u{F005D}"; hint: "Up (Backspace)"; off: !win.folder || !win.folder.canUp; onHit: win.folder.up() }
                    PathBar { id: bar; Layout.fillWidth: true; Layout.leftMargin: 4; path: win.folder ? win.folder.path : ""; onGo: path => win.go(path); onDone: win.focusFiles() }
                    UiField {
                        id: finder
                        property bool inside: false
                        property bool quiet: false
                        function start(text) { inside = text; forceActiveFocus(); selectAll() }
                        Layout.preferredWidth: 290; implicitHeight: 32
                        leftPadding: 34; rightPadding: 66
                        placeholderText: inside ? "Text inside files here" : "Search here (Ctrl+F)"
                        onTextChanged: if (!quiet) findLater.restart()
                        onInsideChanged: if (text !== "") win.find()
                        Keys.onEscapePressed: { text = ""; findLater.stop(); win.folder.clearSearch(); win.page.pane.takeFocus() }
                        Keys.onDownPressed: { win.page.pane.takeFocus(); win.page.pane.step(0, false) }
                        Keys.onReturnPressed: { findLater.stop(); win.find(); win.page.pane.takeFocus() }
                        Glyph { x: 10; anchors.verticalCenter: parent.verticalCenter; text: "\u{F0349}"; color: win.folder && win.folder.searching ? Ui.accent : Ui.subtext }
                        Rectangle {
                            anchors { right: parent.right; rightMargin: 5; verticalCenter: parent.verticalCenter }
                            width: word.implicitWidth + 16; height: 22; radius: 6
                            color: finder.inside ? Ui.accent : flip.containsMouse ? Ui.surface : Ui.faint
                            Txt { id: word; anchors.centerIn: parent; text: finder.inside ? "Text" : "Names"; font.pixelSize: 11; color: finder.inside ? Ui.crust : Ui.subtext }
                            MouseArea { id: flip; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: finder.inside = !finder.inside }
                            Tip { text: finder.inside ? "Looking for a piece of text inside the files" : "Looking at the names; click to look inside the files"; when: flip.containsMouse }
                        }
                    }
                    Tool {
                        icon: "\u{F0232}"; hint: "Filters: kind, size, date, and how deep it looks"
                        on: filters.used > 0
                        onHit: filters.open()
                        FilterPop { id: filters; folder: win.folder; y: parent.height + 6; x: parent.width - width; onClosed: win.focusFiles() }
                    }
                    Tool { icon: "\u{F0126}"; hint: "What takes room (Ctrl+3)"; on: win.folder !== null && win.folder.measuring; off: win.packed; onHit: win.folder.measuring = !win.folder.measuring }
                    Tool { Layout.leftMargin: 4; icon: "\u{F0572}"; hint: "List (Ctrl+1)"; on: win.page !== null && !win.page.grid && !win.page.two; onHit: win.setView(false) }
                    Tool { icon: "\u{F0570}"; hint: "Grid (Ctrl+2)"; on: win.page !== null && win.page.grid && !win.page.two; onHit: win.setView(true) }
                    Tool { visible: !Pick.on; icon: "\u{F0728}"; hint: "Two panes (F3)"; on: win.page !== null && win.page.two; onHit: win.page.setTwo(!win.page.two) }
                }
                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Ui.surface }
                Rectangle {          // the trash's own bar
                    visible: win.inTrash && (win.folder.count > 0 || win.trashes.some(t => t.count > 0))
                    Layout.fillWidth: true; implicitHeight: 46
                    color: Ui.sunken
                    RowLayout {
                        anchors { fill: parent; leftMargin: 16; rightMargin: 12 }
                        spacing: 8
                        Glyph { text: "\u{F0A7A}" }
                        Txt { Layout.fillWidth: true; text: "What you deleted waits here. Deleting it from the trash cannot be undone."; color: Ui.subtext; font.pixelSize: 12 }
                        Repeater {          // each disk keeps its own
                            model: win.trashes.filter(t => t.count > 0 || t.path === Places.trash.path)
                            UiButton {
                                required property var modelData
                                visible: win.trashes.some(t => t.count > 0 && t.path !== Places.trash.path)
                                small: true; primary: win.folder !== null && modelData.path === win.folder.path
                                label: modelData.label + " (" + modelData.count + ")"; tooltip: "What was deleted from this disk"
                                onClicked: win.go(modelData.path)
                            }
                        }
                        UiButton { visible: Desk.linuxHere; small: true; enabledBtn: win.folder !== null && win.folder.selection.length > 0; icon: "\u{F054C}"; label: "Put back"; tooltip: "To where it was"; onClicked: Ops.restore(win.picks(win.folder)) }
                        UiButton { small: true; danger: true; enabledBtn: win.folder !== null && win.folder.selection.length > 0; label: "Delete selected"; tooltip: "For good (Del)"; onClicked: win.purgePicked() }
                        UiButton { small: true; danger: true; icon: "\u{F0A7A}"; label: "Empty the trash"; onClicked: win.emptyTrash() }
                    }
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Ui.surface }
                }
                Rectangle {          // an archive's
                    visible: win.packed
                    Layout.fillWidth: true; implicitHeight: 46
                    color: Ui.sunken
                    RowLayout {
                        anchors { fill: parent; leftMargin: 16; rightMargin: 12 }
                        spacing: 8
                        Glyph { text: "\u{F05C4}" }
                        Txt { Layout.fillWidth: true; text: "Inside an archive: files open as a copy, and Ctrl+C takes them out."; color: Ui.subtext; font.pixelSize: 12 }
                        UiButton { small: true; enabledBtn: win.folder !== null && win.folder.selection.length > 0; label: "Extract selected"; tooltip: "Beside the archive"; onClicked: Ops.extract(win.folder.packed, win.picks(win.folder), win.beside_) }
                        UiButton { small: true; primary: true; icon: "\u{F05C4}"; label: "Extract everything"; tooltip: "Beside the archive, in a folder of its own"; onClicked: { const from = win.folder.packed; win.go(win.beside_); Ops.extract(from, [], win.folder.path) } }
                    }
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Ui.surface }
                }
                RowLayout {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    spacing: 0
                    Item {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        Repeater {
                            id: pages
                            model: tabs
                            TabPage {
                                required property int index
                                required property var model
                                anchors.fill: parent
                                visible: win.at === index
                                start: model.start
                                grid: Places.setting("grid", false) === true
                                hidden: win.showHidden
                                sortKey: Places.setting("sort", "name")
                                descending: Places.setting("descending", false) === true
                                onTitleChanged: { tabs.setProperty(index, "title", title); win.saveTabs() }
                                onOpenedAll: win.openPicked()
                                onOpened: file => win.openFile(file)
                                onNewTab: path => win.newTab(path)
                                onMenuAt: (of, row, x, y) => win.menuFor(of, row, x, y)
                                onLook: if (!win.packed) look.open(win.folder)
                                onFell: (paths, dir, x, y) => win.fell(paths, dir, x, y)
                            }
                        }
                    }
                    PreviewPane {
                        visible: win.panel && win.page !== null && !win.page.two && win.width > 900
                        Layout.fillHeight: true; Layout.preferredWidth: 300
                        path: !win.folder ? "" : win.packed ? win.folder.packed : win.folder.selection.length ? win.folder.currentPath : win.folder.path
                        picked: win.folder ? win.folder.selection : []
                        many: picked.length
                        manyText: win.folder ? win.folder.summary.split("  ·  ").pop() : ""
                        onLook: look.open(win.folder)
                        onPhone: paths => phone.send(paths)
                        onCompare: (path, version) => compares.version(path, version)
                        onSay: (text, bad) => win.say(text, bad)
                    }
                }
                Running { Layout.fillWidth: true }
                PickBar {
                    id: pick
                    visible: Pick.on
                    Layout.fillWidth: true
                    folder: win.folder; shut: win.packed || win.inTrash
                    onOnlyChanged: if (Pick.on && folder) folder.only = only
                    onFolderChanged: if (Pick.on && folder) folder.only = only
                    onGo: path => win.go(path)
                    onSay: (text, bad) => win.say(text, bad)
                    onDone: win.close()
                    onBack: win.focusFiles()
                }
                Rectangle {
                    visible: !Pick.on
                    Layout.fillWidth: true; implicitHeight: 28
                    color: Ui.sunken
                    Txt { x: 16; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 11; color: Ui.subtext; text: win.folder ? win.folder.summary : "" }
                    Txt {
                        anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                        font.pixelSize: 11; color: Ui.subtext
                        text: win.page && win.page.two ? "Tab  switch pane     F5  copy across     F6  move across     F3  one pane     Ctrl+K  commands" : "Space  preview     F3  second pane     Ctrl+K  commands"
                    }
                }
            }
        }
        BigLook { id: look; anchors.fill: parent; onClosed: win.focusFiles() }
        Pop { id: menu; onClosed: win.focusFiles() }
        Commands { id: commands; onClosed: if (!finder.activeFocus && !bar.typing) win.focusFiles() }
        Properties { id: props; onSay: text => win.say(text, false); onClosed: win.focusFiles() }
        PurgeSheet { id: purge; onSay: (text, bad) => { win.say(text, bad); Places.refresh() } onClosed: win.focusFiles() }
        NameSheet { id: naming; onClosed: win.focusFiles() }
        PasswordSheet { id: password; onClosed: win.focusFiles() }
        CompareSheet { id: compares; onClosed: win.focusFiles() }
        TakenSheet { id: taken; onClosed: win.focusFiles() }
        ReportSheet { id: reports; onGoTo: path => win.go(path); onClosed: win.focusFiles() }
        Phone { id: phone; onClosed: win.focusFiles() }
        Rectangle {          // what just happened, or why it did not
            id: toast
            property string text
            property bool bad: false
            visible: text !== ""
            anchors { bottom: parent.bottom; bottomMargin: Pick.on ? pick.height + 14 : 44; horizontalCenter: parent.horizontalCenter }
            width: Math.min(told.implicitWidth + 32, parent.width - 80); height: 38; radius: 19
            color: Ui.raised
            border.width: 1; border.color: bad ? Ui.red : Ui.accent
            Txt { id: told; anchors.centerIn: parent; width: Math.min(implicitWidth, parent.width - 24); text: toast.text }
            Timer { id: toastOff; interval: toast.bad ? 7000 : 3500; onTriggered: toast.text = "" }
        }
    }
}
