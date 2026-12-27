pragma ComponentBehavior: Bound
// The window of BArch Disks (src/disks/main.cpp): the disks at the side, one of them in the middle
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

Window {
    id: win
    property string where: ""
    property string at: ""          // its path
    readonly property bool ready: store.list.length > 0
    readonly property var disk: store.list.find(d => d.path === at) || null
    readonly property bool busy: store.job.what !== undefined
    readonly property bool mineBusy: busy && !!disk && store.job.path === disk.path
    readonly property bool erasable: !!disk && disk.guard === "" && !busy
    property real sel: -1          // where the chosen partition begins
    readonly property var part: { const l = disk ? disk.parts : []; return l.find(p => p.start === sel) || l.find(p => !p.free) || l[0] || null }
    onAtChanged: sel = -1
    title: "BArch Disks"
    width: 1080; height: 760
    minimumWidth: 760; minimumHeight: 480
    visible: true
    color: Ui.base

    function summon(to) { if (visibility === Window.Minimized || !visible) showNormal(); raise(); requestActivate(); if (to) go(to) }
    function go(to) { if (to.startsWith("/dev/")) at = to; else writing.choose(to) }
    readonly property bool asking: writing.opened || making.opened || resizing.opened || naming.opened || opening.opened || sure.opened || menu.opened
    function size(b) { return Sys.size(b) }
    // what may be done to one of its pieces: the buttons under the map, and the menu of the right click
    function actions(p) {
        if (!p || busy) return []
        const d = disk, free = d.guard === "", mine = free || d.sealed, whole = p.path === d.path, l = []
        if (p.mounts.length) l.push({ label: "Open", icon: "\u{F0770}", run: () => Sys.show(p.mounts[0]) })
        if (p.free && free) {
            if (d.table) l.push({ label: "New partition…", icon: "\u{F104B}", main: true, run: () => making.begin("new", p) })
            else l.push({ label: "Format the disk…", icon: "\u{F01FE}", main: true, run: () => making.begin("disk", null) })
        }
        if (p.free || !mine) return l
        if (p.holder) { return l }
        const shut = p.locked && p.dev === p.path
        if (shut) l.push({ label: "Unlock…", icon: "\u{F0FC6}", main: true, run: () => opening.ask(p) })
        else if (p.fs && p.fs !== "swap") l.push(p.mounts.length ? { label: "Unmount", icon: "\u{F01EA}", run: () => store.unmount(p.dev) } : { label: "Mount", icon: "\u{F02CA}", run: () => store.mount(p.dev) })
        if (p.locked && !shut) l.push({ label: "Lock", icon: "\u{F033E}", run: () => store.lock(p) })
        if (!free) return l
        if (!whole && !p.locked && p.fs) l.push({ label: "Resize…", icon: "\u{F084E}", run: () => resizing.ask(p) })
        l.push({ label: p.fs && !p.locked && !whole ? "File system…" : "Format…", icon: "\u{F01FE}", run: () => making.begin(whole ? "disk" : "part", p) })
        if (!whole && !p.locked && p.fs) l.push({ label: "Rename…", icon: "\u{F0CB6}", run: () => naming.ask(p) })
        if (!p.locked && p.fs && !p.mounts.length) l.push({ label: "Check", icon: "\u{F04D9}", tip: "Looks for errors, changes nothing", run: () => store.check(p.dev) })
        if (!whole && !p.locked && p.fs) l.push({ label: "Repair", icon: "\u{F05B7}", tip: p.fs === "ntfs" ? "Only takes away the mark of an unfinished write: Windows' chkdsk is what really mends it" : "Looks for errors and mends them", run: () => store.repairPart(d, p) })
        if (!whole) l.push({ label: "Type…", icon: "\u{F04F1}", tip: "What the table says it is for", more: true, run: () => menu.openAt(menuX, menuY, [["data", "Files, for any system"], ["linux", "Linux"], ["efi", "Starts a computer (EFI)"]].map(k => ({ label: k[1], icon: "\u{F04F1}", run: () => store.typePart(d, p, k[0]) }))) })
        if (!whole) l.push({ label: "Delete…", icon: "\u{F09E7}", danger: true, run: () => sure.ask("Delete “" + named(p) + "”?", "The " + size(p.size) + " of " + p.path + (p.fs ? " and everything in them are" : " are") + " lost for good.", "Delete", () => store.removePart(d, p), p.fs ? word(p.label ? p : d) : "") })
        return l
    }
    property real menuX: 0
    property real menuY: 0
    function named(p) { return p.free ? "Free" : p.label || kind(p.fs) }
    function kind(fs) { return { vfat: "FAT32", exfat: "exFAT", ntfs: "NTFS", ext4: "ext4", btrfs: "btrfs", xfs: "XFS", f2fs: "F2FS", swap: "Swap", crypto_LUKS: "Encrypted", BitLocker: "BitLocker", iso9660: "CD image", squashfs: "SquashFS" }[fs] || fs || "Unknown" }
    function tint(p) { return p.free ? "transparent" : { btrfs: Ui.accent, ext4: Ui.accent, vfat: Ui.yellow, exfat: Ui.yellow, ntfs: Ui.overlay, crypto_LUKS: Ui.red, swap: Ui.subtext }[p.fs] || Ui.green }
    function health(d) { return d ? store.health[d.path.split("/").pop().replace(/n\d+$/, "")] || null : null }
    function icon(d) { return d.loop ? "\u{F0E49}" : d.removable ? "\u{F129E}" : d.bus === "nvme" ? "\u{F035B}" : "\u{F02CA}" }
    onClosing: e => { if (busy && store.job.what !== "speed" && store.job.what !== "compare") { e.accepted = false; toast.say("A disk is being used: stop it first, or wait", true) } }
    Shortcut { sequences: ["Escape"]; enabled: !win.asking && !win.busy; onActivated: win.close() }
    Shortcut { sequences: ["F5"]; onActivated: store.look() }

    Store {
        id: store
        property bool begun: false
        kept: Array.from(Keep.get("kept", []) || [])
        onChanged: { if (list.length && !win.disk) win.at = list[0].path; if (!begun && list.length) { begun = true; if (win.where !== "") win.go(win.where) } }
        onTold: (text, bad) => toast.say(text, bad)
        onFinished: (what, path, ok, text) => {
            win.wrong = ok ? null : { path: path, text: text }
            if (text && ok) toast.say(text, false)
            if (["write", "format", "save", "rebuild", "resize", "surface", "capacity"].includes(what)) Sys.notify(ok ? "Disks" : "Disks: it did not work", text, "Disks")
        }
        onMeasured: (path, s) => { const d = list.find(d => d.path === path); if (!d) return; win.speeds = Object.assign({}, win.speeds, { [d.id]: s }); if (!win.busy || s.writeMany) Keep.set("speeds", win.speeds) }
        onRoomKnown: (path, room) => resizing.known(path, room)
        onAttached: path => { win.at = path; toast.say("Opened as a disk", false) }
        onCompared: (image, sum, want) => writing.result(image, sum, want)
    }
    function doing(what, stage) {
        const t = ({ write: { writing: "Writing the image", checking: "Reading it back, to be sure" }, format: { erasing: "Erasing everything: this takes as long as writing the whole of it", formatting: "Formatting" }, save: { reading: "Saving the disk to a file" }, compare: { reading: "Working out its sum" } }[what] || {})[stage] || (stage === "starting" ? "Getting ready" : stage || "")
        return t.charAt(0).toUpperCase() + t.slice(1)
    }
    readonly property bool stoppable: busy && (["write", "save", "compare", "speed", "surface", "capacity"].includes(store.job.what) || (store.job.what === "rebuild" && ["looking at the files", "copying the files out", "checking the copy"].includes(store.job.stage)))
    property var wrong: null          // {path, text}: what did not work stays in sight until it is read
    property var speeds: Keep.get("speeds", {}) || {}

    // ---- pieces
    component Label: Txt { color: Ui.subtext; font.pixelSize: 11 }
    component Sheet_: Rectangle { default property alias inside: body.data; Layout.fillWidth: true; implicitHeight: body.implicitHeight + 32; radius: Ui.cardRadius; color: Ui.raised; ColumnLayout { id: body; anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 } spacing: 12 } }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillHeight: true; Layout.preferredWidth: 280
            color: Ui.sunken
            Column {
                anchors { fill: parent; margins: 12 }
                spacing: 4
                Item { width: parent.width; height: 34; Txt { text: "Disks"; font.pixelSize: 16; font.bold: true } Tool { anchors.right: parent.right; y: -6; icon: "\u{F0E49}"; hint: "Open an image as a disk"; onHit: Sys.pick({ title: "Open an image as a disk", folder: Sys.home(), filters: [{ name: "Images of disks", only: ["*.iso", "*.img", "*.raw"] }, { name: "Everything", only: ["*"] }], filter: 0 }, p => { if (p.length) store.attach(p[0], p[0].toLowerCase().endsWith(".iso")) }) } }
                Repeater {
                    model: store.list
                    Rectangle {
                        id: one
                        required property var modelData
                        readonly property real used: modelData.parts.reduce((s, p) => s + Math.max(0, p.used), 0)
                        width: parent?.width ?? 0; height: 66; radius: Ui.radius
                        color: win.at === modelData.path ? Ui.surface : over.containsMouse ? Ui.faint : "transparent"
                        MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: win.at = one.modelData.path }
                        Glyph { x: 10; y: 12; text: win.icon(one.modelData); font.pixelSize: 20 }
                        Txt { x: 42; y: 8; width: parent.width - 52; text: one.modelData.model; font.bold: true }
                        Txt { x: 42; y: 27; width: parent.width - 52; font.pixelSize: 12; color: Ui.subtext; text: win.size(one.modelData.size) + (one.modelData.parts.some(p => p.label) ? "  ·  " + one.modelData.parts.filter(p => p.label).map(p => p.label).join(", ") : "") }
                        Rectangle { x: 42; y: 50; width: parent.width - 52; height: 4; radius: 2; color: Ui.surface; Rectangle { height: 4; radius: 2; width: parent.width * Math.min(1, one.used / one.modelData.size); color: one.used / one.modelData.size > 0.9 ? Ui.red : Ui.accent } }
                    }
                }
            }
            Line { anchors.right: parent.right; height: parent.height }
        }
        Flickable {
            id: scroll
            Layout.fillWidth: true; Layout.fillHeight: true
            contentHeight: main.implicitHeight + 40
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Bar {}
            ColumnLayout {
                id: main
                visible: !!win.disk
                x: 20; y: 18
                width: scroll.width - 40
                spacing: 14
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Column {
                        Layout.fillWidth: true
                        Txt { width: parent.width; text: win.disk ? win.disk.model : ""; font.pixelSize: 20; font.bold: true }
                        Label { text: win.disk ? [win.size(win.disk.size), { nvme: "NVMe", usb: "USB", sata: "SATA" }[win.disk.bus] || "", { gpt: "GPT", dos: "MBR" }[win.disk.table] || "no table", win.disk.path, win.disk.serial].filter(t => t).join("  ·  ") : ""; font.pixelSize: 12 }
                    }
                    UiButton { visible: !!win.disk && (win.disk.removable || win.disk.loop); icon: "\u{F01EA}"; label: "Eject"; enabledBtn: !win.busy; tooltip: "Lets go of everything on it, so that it can be pulled out"; onClicked: store.eject(win.disk.path) }
                }

                // ---- what is going on
                Sheet_ {
                    visible: win.busy
                    RowLayout {
                        Layout.fillWidth: true
                        Txt { Layout.fillWidth: true; font.bold: true; text: win.busy ? win.doing(store.job.what, store.job.stage) : "" }
                        Txt { color: Ui.subtext; text: store.job.all > 1 ? win.size(store.job.done) + " of " + win.size(store.job.all) + "  ·  " + Math.floor(store.job.done / store.job.all * 100) + " %" + pace.said : store.job.done > 1 ? win.size(store.job.done) : "" }
                        UiButton { visible: win.stoppable; label: "Stop"; small: true; onClicked: store.stop() }
                    }
                    Rectangle {
                        Layout.fillWidth: true; implicitHeight: 8; radius: 4; color: Ui.surface
                        Rectangle { id: fill; height: 8; radius: 4; color: Ui.accent; width: store.job.all > 0 ? parent.width * Math.min(1, store.job.done / store.job.all) : parent.width; opacity: store.job.all > 0 ? 1 : 0.5 }
                    }
                }
                Sheet_ {
                    visible: !!win.wrong && !!win.disk && !win.busy && (win.wrong.path === win.disk.path || !store.list.some(d => d.path === win.wrong.path))
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Glyph { text: "\u{F0026}"; color: Ui.red; font.pixelSize: 18 }
                        Txt { Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone; text: win.wrong ? win.wrong.text : "" }
                        UiButton { small: true; label: "Copy"; onClicked: Sys.copyText(win.wrong.text) }
                        UiButton { small: true; label: "Dismiss"; onClicked: win.wrong = null }
                    }
                }
                QtObject { id: pace; property string stage; property real from; property real t0; property string said; function look() { const j = store.job, now = Date.now(); if (j.stage !== stage) { stage = j.stage || ""; from = j.done || 0; t0 = now; said = ""; return } const s = (now - t0) / 1000, v = (j.done - from) / s; if (s > 3 && v > 0 && j.all > 1) { const left = (j.all - j.done) / v; said = "  ·  " + win.size(v) + "/s  ·  " + (left > 90 ? Math.round(left / 60) + " min left" : Math.round(left) + " s left") } } }
                Connections { target: store; function onJobChanged() { pace.look() } }

                // ---- its partitions
                Sheet_ {
                    Row {
                        id: map
                        Layout.fillWidth: true; Layout.preferredHeight: 54
                        spacing: 3
                        readonly property var l: win.disk ? win.disk.parts : []
                        // small ones keep a width that can be seen
                        readonly property var widths: { const w = width - 3 * (l.length - 1), all = l.reduce((s, p) => s + p.size, 0) || 1, least = 46, raw = l.map(p => Math.max(least, w * p.size / all)), over = raw.reduce((s, v) => s + v, 0) - w, big = raw.reduce((s, v) => s + (v > least * 2 ? v : 0), 0); return raw.map(v => v > least * 2 && big > 0 ? v - over * v / big : v) }
                        Repeater {
                            model: map.l.length
                            Rectangle {
                                id: piece
                                required property int index
                                readonly property var p: map.l[index]
                                width: Math.max(4, map.widths[index] || 0); height: 54; radius: 6
                                color: p.free ? "transparent" : Qt.rgba(win.tint(p).r, win.tint(p).g, win.tint(p).b, 0.18)
                                readonly property bool on: !!win.part && win.part.start === p.start
                                border.width: on ? 2 : 1; border.color: on ? Ui.text : p.free ? Ui.surface : win.tint(p)
                                clip: true
                                Rectangle { visible: piece.p.used > 0; height: parent.height; radius: 6; width: parent.width * Math.min(1, piece.p.used / piece.p.size); color: win.tint(piece.p); opacity: 0.35 }
                                Txt { x: 8; y: 8; width: parent.width - 12; text: piece.p.free ? "Free" : piece.p.label || win.kind(piece.p.fs); font.pixelSize: 12; font.bold: !piece.p.free }
                                Label { x: 8; y: 28; width: parent.width - 12; color: Ui.text; opacity: 0.8; text: win.size(piece.p.size) }
                                MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton; onClicked: e => { win.sel = piece.p.start; if (e.button === Qt.RightButton) win.popAt(this, e.x, e.y) } }
                            }
                        }
                    }
                    Repeater {
                        model: map.l
                        Rectangle {
                            id: line
                            required property var modelData
                            readonly property bool on: !!win.part && win.part.start === modelData.start
                            Layout.fillWidth: true; implicitHeight: 44
                            radius: Ui.radius
                            color: on ? Ui.surface : lineOver.containsMouse ? Ui.faint : "transparent"
                            MouseArea { id: lineOver; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.LeftButton | Qt.RightButton; onClicked: e => { win.sel = line.modelData.start; if (e.button === Qt.RightButton) win.popAt(this, e.x, e.y) } onDoubleClicked: if (line.modelData.mounts.length) Sys.show(line.modelData.mounts[0]) }
                            Rectangle { x: 12; anchors.verticalCenter: parent.verticalCenter; width: 10; height: 10; radius: 5; color: win.tint(line.modelData); border.width: line.modelData.free ? 1 : 0; border.color: Ui.overlay }
                            Txt { x: 34; y: 5; width: parent.width - 34 - room.width - 24; text: line.modelData.free ? (line.modelData.path ? "Nothing in it" : "Free room") : line.modelData.label || line.modelData.about || win.kind(line.modelData.fs); color: line.modelData.free ? Ui.subtext : Ui.text }
                            Label { x: 34; y: 24; width: parent.width - 34 - room.width - 24; text: line.modelData.free ? "no partition uses it" : [line.modelData.path, win.kind(line.modelData.fs) + (line.modelData.locked && line.modelData.dev !== line.modelData.path ? ", encrypted, open" : ""), line.modelData.label ? line.modelData.about : "", Array.from(line.modelData.mounts).slice(0, 3).join(", ") + (line.modelData.mounts.length > 3 ? " and " + (line.modelData.mounts.length - 3) + " more" : "")].filter(t => t).join("  ·  ") }
                            Txt { id: room; anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } color: Ui.subtext; font.pixelSize: 12; text: line.modelData.used >= 0 ? win.size(line.modelData.size - line.modelData.used) + " free of " + win.size(line.modelData.size) : win.size(line.modelData.size) }
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        visible: deeds.count > 0
                        Repeater { id: deeds; model: win.actions(win.part); UiButton { id: deed; required property var modelData; icon: modelData.icon; label: modelData.label; primary: !!modelData.main; danger: !!modelData.danger; tooltip: modelData.tip || ""; onClicked: { const p = mapToItem(null, 0, height + 4); win.menuX = p.x; win.menuY = p.y; modelData.run() } } }
                    }
                }

                // ---- how well
                Sheet_ {
                    id: well
                    readonly property var h: { store.health; return win.health(win.disk) }
                    visible: !!h
                    RowLayout {
                        Layout.fillWidth: true
                        Glyph { text: well.h && well.h.passed ? "\u{F0E1E}" : "\u{F0026}"; color: well.h && well.h.passed ? Ui.green : Ui.red; font.pixelSize: 18 }
                        Txt { Layout.fillWidth: true; font.bold: true; text: !well.h ? "" : well.h.passed ? "It says it is well" : "It says it is failing: copy what matters from it now" }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 26
                        Repeater {
                            model: !well.h ? [] : [["Temperature", well.h.temp ? Math.round(well.h.temp) + " °C" : ""], ["Worn", well.h.wear_pct !== undefined ? well.h.wear_pct + " %" : ""], ["Spare left", well.h.spare_pct !== undefined ? well.h.spare_pct + " %" : ""], ["Written in its life", well.h.written_tb ? well.h.written_tb + " TB" : ""], ["Powered for", well.h.power_on_h ? Math.round(well.h.power_on_h / 24) + " days" : ""], ["Errors", well.h.media_errors !== undefined ? String(well.h.media_errors) : ""], ["Cut off", well.h.unsafe_shutdowns !== undefined ? well.h.unsafe_shutdowns + " times" : ""]].filter(f => f[1])
                            Column { id: fact; required property var modelData; Label { text: fact.modelData[0] } Txt { text: fact.modelData[1] } }
                        }
                    }
                }

                // ---- how fast
                Sheet_ {
                    id: fast
                    readonly property var s: win.disk ? win.speeds[win.disk.id] || null : null
                    readonly property var mounts: win.disk ? win.disk.parts.reduce((l, p) => l.concat(Array.from(p.mounts)), []) : []
                    readonly property string room: win.disk ? store.folder(mounts) : ""
                    RowLayout {
                        Layout.fillWidth: true
                        Txt { text: "Speed"; font.bold: true }
                        Label { Layout.fillWidth: true; text: fast.s && fast.s.when ? "measured on " + fast.s.when : fast.room !== "" ? "with a file of its own, some twenty seconds" : "it has to be mounted, somewhere you may write" }
                        UiButton { small: true; label: fast.s ? "Measure again" : "Measure"; enabledBtn: !win.busy && fast.room !== ""; onClicked: store.measure(win.disk.path, fast.room) }
                    }
                    GridLayout {
                        visible: !!fast.s
                        Layout.fillWidth: true
                        columns: 3; columnSpacing: 22; rowSpacing: 8
                        Repeater {
                            model: !fast.s ? [] : [["In a row", "", 0], ["Read", fast.s.read, 1], ["Write", fast.s.write, 1], ["Small pieces, one by one", "", 0], ["Read", fast.s.read1, 2], ["Write", fast.s.write1, 2], ["Small pieces, 32 at once", "", 0], ["Read", fast.s.readMany, 2], ["Write", fast.s.writeMany, 2]]
                            Item {
                                id: num
                                required property var modelData
                                Layout.fillWidth: true; Layout.preferredWidth: 1; implicitHeight: 36
                                Txt { visible: num.modelData[2] === 0; anchors.verticalCenter: parent.verticalCenter; width: parent.width; text: num.modelData[0]; color: Ui.subtext }
                                Label { visible: num.modelData[2] > 0; text: num.modelData[0] }
                                Txt { visible: num.modelData[2] > 0; y: 15; font.pixelSize: 15; font.bold: true; text: !num.modelData[1] ? "…" : num.modelData[2] === 1 ? win.size(num.modelData[1]) + "/s" : num.modelData[1] >= 1000 ? Math.round(num.modelData[1] / 1000) + " thousand/s" : Math.round(num.modelData[1]) + "/s" }
                            }
                        }
                    }
                }

                // ---- what cannot be undone
                Sheet_ {
                    Txt { text: "The whole disk"; font.bold: true }
                    RowLayout {
                        visible: !!win.disk && win.disk.guard !== ""
                        Layout.fillWidth: true
                        spacing: 10
                        Glyph { text: "\u{F033E}"; color: Ui.green; font.pixelSize: 18 }
                        Txt { Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.subtext; text: win.disk ? "Kept safe. " + win.disk.guard : "" }
                        UiButton { visible: !!win.disk && win.disk.guard === "You protected it."; small: true; label: "Let it go"; onClicked: win.keep(false) }
                        UiButton { visible: !!win.disk && win.disk.sealed; small: true; label: "Let it be erased…"; onClicked: { const d = win.disk; sure.ask("Let “" + d.model + "” be erased?", "Something in it is encrypted. Until this window closes it can be formatted and changed like any other disk; nothing is erased now.", "Let it be erased", () => store.letGo(d.id, true), win.word(d)) } }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        UiButton { visible: !!win.disk && win.disk.guard === ""; icon: "\u{F129E}"; label: "Write an image…"; enabledBtn: win.erasable; tooltip: "An ISO, or a saved disk: everything on it is lost"; onClicked: writing.choose("") }
                        UiButton { visible: !!win.disk && win.disk.guard === ""; icon: "\u{F01FE}"; label: "Format…"; danger: true; enabledBtn: win.erasable; tooltip: "One partition that takes all of it"; onClicked: making.begin("disk", null) }
                        UiButton { id: tables; visible: !!win.disk && win.disk.guard === ""; icon: "\u{F04F1}"; label: "New table…"; enabledBtn: win.erasable; tooltip: "Empties it, to make its partitions one by one"; onClicked: { const p = mapToItem(null, 0, height + 4), d = win.disk; menu.openAt(p.x, p.y, [["gpt", "GPT, today's"], ["dos", "MBR, for old things: 2 TB, 4 partitions"]].map(t => ({ label: t[1], icon: "\u{F04F1}", run: () => sure.ask("Empty “" + d.model + "”?", win.lost(d), "Empty it", () => store.table(d, t[0]), win.word(d)) }))) } }
                        UiButton { icon: "\u{F0193}"; label: "Save it to a file…"; enabledBtn: !win.busy && !!win.disk; tooltip: "The whole disk, as it is: it can be written back later"; onClicked: win.saveDisk() }
                        UiButton { icon: "\u{F0EAE}"; label: "Read all of it"; enabledBtn: !win.busy && !!win.disk; tooltip: "Finds places that cannot be read; changes nothing, and takes as long as copying the whole disk"; onClicked: store.surface(win.disk) }
                        UiButton { visible: !!win.disk && win.disk.guard === ""; icon: "\u{F05D1}"; label: "Is it a false one?…"; enabledBtn: win.erasable; tooltip: "Writes all along it and reads it back: false sticks say they are bigger than they are"; onClicked: { const p = mapToItem(null, 0, height + 4), d = win.disk; menu.openAt(p.x, p.y, [[false, "400 places along it: a few minutes"], [true, "Every place: as long as filling it"]].map(t => ({ label: t[1], icon: "\u{F05D1}", run: () => sure.ask("Write over “" + d.model + "”?", win.lost(d), "Erase and test", () => store.capacity(d, t[0]), win.word(d)) }))) } }
                        UiButton { visible: !!win.disk && win.disk.guard === ""; icon: "\u{F033E}"; label: "Protect"; tooltip: "It is never offered to be written again, until you let it go"; onClicked: win.keep(true) }
                    }
                }
            }
        }
    }
    function popAt(item, x, y) { const p = item.mapToItem(null, x, y); menuX = p.x; menuY = p.y; const l = actions(part); if (l.length) menu.openAt(p.x, p.y, l) }
    function keep(on) { const l = Array.from(store.kept).filter(k => k !== disk.id); if (on) l.push(disk.id); store.kept = l; Keep.set("kept", l) }
    function saveDisk() { const d = disk; Sys.pick({ kind: "save", title: "Save the whole disk", folder: Sys.home(), name: d.model.replace(/[^\w -]/g, "") + ".img" }, p => { if (p.length) store.saveTo(d, p[0]) }) }

    Item {
        id: root
        anchors.fill: parent
        Sheet {          // a file system: over the whole disk, in one partition, or in the free room
            id: making
            property string mode: "disk"
            property var p: null
            property string fs: "vfat"
            property bool wipe: false
            property bool keep: false          // the files go out and come back
            property bool seal: false
            readonly property bool linux: ["ext4", "btrfs", "xfs", "f2fs"].includes(fs)
            readonly property bool holds: mode === "part" && !!p && !p.locked && p.fs !== "" && p.fs !== "swap"          // there is something to be kept
            readonly property bool ready: !seal || !linux || (word1.text.length >= 8 && word1.text === word2.text)
            readonly property var about: ({ vfat: "Everything reads it: TVs, cars, cameras. No file over 4 GB.", exfat: "Windows, Mac, TVs and phones, with files of any size.", ntfs: "Windows' own; Linux writes it too.", ext4: "Linux only.", btrfs: "Linux only, with snapshots.", xfs: "Linux only, for big files.", f2fs: "Linux only, made for flash." })
            function begin(m, part) {
                mode = m; p = part
                const big = (part && m !== "disk" ? part.size : win.disk.size) > 3.3e10
                fs = store.formats.includes("exfat") && big ? "exfat" : store.formats[0] || "vfat"
                wipe = false; seal = false; word1.text = ""; word2.text = ""; label.text = m === "part" && part && part.label ? part.label : ""
                keep = holds
                if (m === "new") { span.most = part.size; span.value = part.size }
                open(); label.forceActiveFocus()
            }
            function go() {
                if (!ready) return
                const d = win.disk, p = making.p, mode = making.mode, kept = holds && keep, size = span.value >= span.most - 2e6 ? 0 : span.value
                const how = { fs: fs, label: store.labelFor(fs, label.text), pass: seal && linux ? word1.text : "", wipe: wipe && !kept && mode !== "new" }
                close(); word1.text = ""; word2.text = ""
                if (mode === "new") { store.addPart(d, p.start, size, how); return }
                if (kept) { sure.ask("Change “" + win.named(p) + "” to " + win.kind(fs) + "?", "Every file is copied to this machine and read back; only then it is formatted, and the files go back in and are compared once more. Leave the disk plugged until it ends. If anything fails, the copy stays in " + win.by.replace(Sys.home(), "~") + ".", "Change it", () => store.rebuildPart(d, p, how, 0, win.by), ""); return }
                if (mode === "part") sure.ask("Erase “" + win.named(p) + "”?", "Everything in the " + win.size(p.size) + " of " + p.path + " is lost for good. The other partitions stay as they are.", "Erase and format", () => store.formatPart(d, p, how), p.fs ? win.word(p.label ? p : d) : "")
                else sure.ask("Erase “" + d.model + "”?", win.lost(d), "Erase and format", () => store.format(d, how), win.word(d))
            }
            title: !win.disk ? "" : mode === "new" ? "New partition" : mode === "part" && p ? "File system of “" + win.named(p) + "”" : "Format “" + win.disk.model + "”"
            Span { id: span; visible: making.mode === "new"; width: parent.width; least: Math.min(1.7e7, most); onDone: making.go() }
            Flow { width: parent.width; spacing: 6; Repeater { model: store.formats; UiButton { required property string modelData; small: true; label: win.kind(modelData); primary: making.fs === modelData; onClicked: making.fs = modelData } } }
            Txt { width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.subtext; text: (making.about[making.fs] || "") + (store.formats.includes("exfat") ? "" : "  (exFAT needs the package exfatprogs.)") }
            UiField { id: label; width: parent.width; implicitHeight: 36; placeholderText: "Its name"; maximumLength: making.fs === "vfat" || making.fs === "exfat" ? 11 : 16; Keys.onReturnPressed: making.go(); Keys.onEnterPressed: making.go() }
            Row { visible: making.holds; spacing: 10; UiSwitch { checked: making.keep; onToggled: v => making.keep = v } Txt { anchors.verticalCenter: parent.verticalCenter; text: "Keep the files in it" } }
            Txt { visible: making.holds; width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; font.pixelSize: 12; color: making.keep ? Ui.subtext : Ui.red; text: making.keep ? "They are copied to this machine, read back, and put in again." + (making.linux ? "" : " Who owns each file and what may be run is not kept there.") : "Everything in it is lost." }
            Row { visible: making.linux; spacing: 10; UiSwitch { checked: making.seal; onToggled: v => { making.seal = v; if (v) word1.forceActiveFocus() } } Txt { anchors.verticalCenter: parent.verticalCenter; text: "Encrypt it (LUKS)" } }
            UiField { id: word1; visible: making.seal && making.linux; width: parent.width; implicitHeight: 36; echoMode: TextInput.Password; placeholderText: "Its password, 8 letters or more" }
            UiField { id: word2; visible: making.seal && making.linux; width: parent.width; implicitHeight: 36; echoMode: TextInput.Password; placeholderText: "Once more"; bad: text !== "" && text !== word1.text; Keys.onReturnPressed: making.go(); Keys.onEnterPressed: making.go() }
            Txt { visible: making.seal && making.linux; width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; font.pixelSize: 12; color: Ui.subtext; text: "Without it nobody opens what is inside, you included: keep it somewhere else too." }
            Row { visible: making.mode !== "new" && !(making.holds && making.keep); spacing: 10; UiSwitch { checked: making.wipe; onToggled: v => making.wipe = v } Txt { anchors.verticalCenter: parent.verticalCenter; text: "Write zeros over everything first (slow)" } }
            Row {
                anchors.right: parent.right; spacing: 8
                UiButton { label: "Cancel"; onClicked: making.close() }
                UiButton { label: making.mode === "new" ? "Make it" : making.holds && making.keep ? "Change…" : "Format…"; danger: making.mode !== "new" && !(making.holds && making.keep); primary: !danger; enabledBtn: making.ready; onClicked: making.go() }
            }
        }
        Sheet {          // another size
            id: resizing
            property var p: null
            property var room: null
            function ask(part) { p = part; room = null; open(); store.room(win.disk, part) }
            function known(path, r) { if (!opened || !p || p.path !== path) return; room = r; extent.most = r.most; extent.least = r.least; extent.value = p.size }
            function go() {
                const d = win.disk, part = p, r = room, v = extent.value
                if (!r || r.why || Math.abs(v - part.size) < 1.5e6) return
                close()
                if (r.rebuild) store.rebuildPart(d, part, { fs: part.fs, label: part.label }, v, win.by); else store.resizePart(d, part, v)
            }
            width: 540
            title: p ? "Size of “" + win.named(p) + "”" : ""
            Txt { visible: !resizing.room; width: parent.width; color: Ui.subtext; text: "Looking at how full it is…" }
            Txt { visible: !!resizing.room && resizing.room.why !== ""; width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.yellow; text: resizing.room ? resizing.room.why : "" }
            Span { id: extent; visible: !!resizing.room && resizing.room.why === ""; width: parent.width; used: resizing.room ? resizing.room.used : 0; was: resizing.p ? resizing.p.size : 0; tint: resizing.p ? win.tint(resizing.p) : Ui.accent; onDone: resizing.go() }
            Txt { visible: extent.visible; width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.subtext; font.pixelSize: 12
                text: (resizing.room && resizing.room.rebuild ? win.kind(resizing.p.fs) + " cannot be resized where it is: every file is copied to this machine and read back, the partition is made again, and the files go back in and are compared." : "The files stay where they are. Leave it plugged until it ends, and have a copy of what cannot be lost: a power cut half way is the one thing nothing protects from.") + (resizing.p && extent.most <= resizing.p.size + 2e6 ? " To grow it needs free room right after it." : "") }
            Row {
                anchors.right: parent.right; spacing: 8
                UiButton { label: "Cancel"; onClicked: resizing.close() }
                UiButton { visible: extent.visible; label: resizing.p && extent.value < resizing.p.size ? "Shrink it" : "Grow it"; primary: true; enabledBtn: !!resizing.p && Math.abs(extent.value - resizing.p.size) > 1.5e6; onClicked: resizing.go() }
            }
        }
        Sheet {
            id: naming
            property var p: null
            function ask(part) { p = part; newName.text = part.label; open(); newName.forceActiveFocus(); newName.selectAll() }
            function go() { const n = store.labelFor(p.fs, newName.text); close(); if (n !== p.label) store.labelPart(win.disk, p, n) }
            title: "Rename it"
            UiField { id: newName; width: parent.width; implicitHeight: 36; Keys.onReturnPressed: naming.go(); Keys.onEnterPressed: naming.go() }
            Row { anchors.right: parent.right; spacing: 8; UiButton { label: "Cancel"; onClicked: naming.close() } UiButton { label: "Rename"; primary: true; onClicked: naming.go() } }
        }
        Sheet {
            id: opening
            property var p: null
            function ask(part) { p = part; pass.text = ""; open(); pass.forceActiveFocus() }
            function go() { if (pass.text === "") return; const w = pass.text; pass.text = ""; close(); store.unlock(p.path, w) }
            onClosed: pass.text = ""
            title: p ? "Unlock “" + win.named(p) + "”" : ""
            UiField { id: pass; width: parent.width; implicitHeight: 36; echoMode: TextInput.Password; placeholderText: "Its password"; Keys.onReturnPressed: opening.go(); Keys.onEnterPressed: opening.go() }
            Row { anchors.right: parent.right; spacing: 8; UiButton { label: "Cancel"; onClicked: opening.close() } UiButton { label: "Unlock"; primary: true; onClicked: opening.go() } }
        }
        Sheet {          // an image onto it
            id: writing
            property var image: null
            property string sum
            property string want
            function choose(path) {
                if (path) { image = store.about(path); sum = ""; want = ""; open(); return }
                Sys.pick({ title: "The image to write", folder: Keep.get("images", Sys.home() + "/Downloads"), filters: [{ name: "Images of disks", only: ["*.iso", "*.img", "*.raw", "*.xz", "*.gz", "*.bz2", "*.zst"] }, { name: "Everything", only: ["*"] }], filter: 0 }, p => { if (p.length) { Keep.set("images", p[0].slice(0, p[0].lastIndexOf("/"))); choose(p[0]) } })
            }
            function result(path, s, w) { if (image && image.path === path) { sum = s; want = w } }
            title: "Write an image"
            width: 520
            Txt { width: parent.width; text: writing.image ? writing.image.name : ""; font.bold: true; elide: Text.ElideMiddle }
            Txt { width: parent.width; color: Ui.subtext; text: writing.image ? win.size(writing.image.size) + (writing.image.packed ? ", packed" + (writing.image.plain ? ": " + win.size(writing.image.plain) + " once written" : "") : "") : "" }
            Txt { visible: !!writing.image && writing.image.warn !== ""; width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.yellow; text: writing.image ? writing.image.warn : "" }
            Txt { visible: writing.sum !== ""; width: parent.width; wrapMode: Text.WrapAnywhere; elide: Text.ElideNone; font.pixelSize: 12; color: !writing.want ? Ui.subtext : writing.want === writing.sum ? Ui.green : Ui.red; text: (!writing.want ? "SHA-256: " : writing.want === writing.sum ? "Whole and untouched. SHA-256: " : "This is not the file it should be: download it again. SHA-256: ") + writing.sum }
            Label { text: "Onto" }
            Column {
                width: parent.width; spacing: 4
                Repeater {
                    model: store.list.filter(d => d.guard === "")
                    Rectangle { id: to; required property var modelData; width: parent?.width ?? 0; height: 40; radius: Ui.radius; color: win.at === modelData.path ? Ui.surface : "transparent"; border.width: 1; border.color: win.at === modelData.path ? Ui.accent : Ui.surface; Glyph { x: 10; anchors.verticalCenter: parent.verticalCenter; text: win.icon(to.modelData) } Txt { x: 38; width: parent.width - 48; anchors.verticalCenter: parent.verticalCenter; text: to.modelData.model + "  ·  " + win.size(to.modelData.size) + "  ·  " + to.modelData.path } MouseArea { anchors.fill: parent; onClicked: win.at = to.modelData.path } }
                }
                Txt { visible: !store.list.some(d => d.guard === ""); width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.subtext; text: "No disk here may be written over. Plug in a stick: the ones of this machine are kept safe." }
            }
            Row {
                anchors.right: parent.right; spacing: 8
                UiButton { label: "Check the file"; enabledBtn: !win.busy && writing.sum === ""; tooltip: "Its SHA-256, against the list beside it if there is one"; onClicked: store.compare(writing.image.path) }
                UiButton { label: "Cancel"; onClicked: writing.close() }
                UiButton { label: "Write…"; danger: true; enabledBtn: win.erasable && (!writing.want || writing.want === writing.sum); onClicked: { writing.close(); const d = win.disk, i = writing.image; sure.ask("Erase “" + d.model + "”?", win.lost(d) + " “" + i.name + "” goes in their place.", "Erase and write", () => store.write(d, i.path), win.word(d)) } }
            }
        }
        Pop { id: menu }
        Sure { id: sure }
        Toast { id: toast }
    }
    readonly property string by: Sys.home() + "/.local/share/barch/disks"          // where the files wait while their partition is made again
    function word(d) { return d.model || d.label }
    function lost(d) { const l = d.parts.filter(p => !p.free).map(p => p.label || kind(p.fs)); return "Everything in its " + size(d.size) + " (" + d.path + ") is lost for good" + (l.length ? ": " + l.join(", ") : "") + "." }
}
