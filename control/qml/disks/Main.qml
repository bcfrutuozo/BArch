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
    title: "BArch Disks"
    width: 1080; height: 760
    minimumWidth: 760; minimumHeight: 480
    visible: true
    color: Ui.base

    function summon(to) { if (visibility === Window.Minimized || !visible) showNormal(); raise(); requestActivate(); if (to) go(to) }
    function go(to) { if (to.startsWith("/dev/")) at = to; else writing.choose(to) }
    function size(b) { return Sys.size(b) }
    function kind(fs) { return { vfat: "FAT32", exfat: "exFAT", ntfs: "NTFS", ext4: "ext4", btrfs: "btrfs", xfs: "XFS", f2fs: "F2FS", swap: "Swap", crypto_LUKS: "Encrypted", BitLocker: "BitLocker", iso9660: "CD image", squashfs: "SquashFS" }[fs] || fs || "Unknown" }
    function tint(p) { return p.free ? "transparent" : { btrfs: Ui.accent, ext4: Ui.accent, vfat: Ui.yellow, exfat: Ui.yellow, ntfs: Ui.overlay, crypto_LUKS: Ui.red, swap: Ui.subtext }[p.fs] || Ui.green }
    function health(d) { return d ? store.health[d.path.split("/").pop().replace(/n\d+$/, "")] || null : null }
    function icon(d) { return d.loop ? "\u{F0E49}" : d.removable ? "\u{F129E}" : d.bus === "nvme" ? "\u{F035B}" : "\u{F02CA}" }
    onClosing: e => { if (busy && store.job.what !== "speed" && store.job.what !== "compare") { e.accepted = false; toast.say("A disk is being used: stop it first, or wait", true) } }
    Shortcut { sequences: ["Escape"]; enabled: !writing.opened && !making.opened && !sure.opened && !win.busy; onActivated: win.close() }
    Shortcut { sequences: ["F5"]; onActivated: store.look() }

    Store {
        id: store
        property bool begun: false
        kept: Array.from(Keep.get("kept", []) || [])
        onChanged: { if (list.length && !win.disk) win.at = list[0].path; if (!begun && list.length) { begun = true; if (win.where !== "") win.go(win.where) } }
        onTold: (text, bad) => toast.say(text, bad)
        onFinished: (what, path, ok, text) => {
            if (text) toast.say(text, !ok)
            if (what === "write" || what === "format" || what === "save") Sys.notify(ok ? "Disks" : "Disks: it did not work", text, "Disks")
        }
        onMeasured: (path, s) => { const d = list.find(d => d.path === path); if (!d) return; win.speeds = Object.assign({}, win.speeds, { [d.id]: s }); if (!win.busy || s.writeMany) Keep.set("speeds", win.speeds) }
        onCompared: (image, sum, want) => writing.result(image, sum, want)
    }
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
                Txt { text: "Disks"; font.pixelSize: 16; font.bold: true; height: 34 }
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
                        Label { text: win.disk ? [win.size(win.disk.size), { nvme: "NVMe", usb: "USB", sata: "SATA" }[win.disk.bus] || "", win.disk.path, win.disk.serial].filter(t => t).join("  ·  ") : ""; font.pixelSize: 12 }
                    }
                    UiButton { visible: !!win.disk && (win.disk.removable || win.disk.loop); icon: "\u{F01EA}"; label: "Eject"; enabledBtn: !win.busy; tooltip: "Lets go of everything on it, so that it can be pulled out"; onClicked: store.eject(win.disk.path) }
                }

                // ---- what is going on
                Sheet_ {
                    visible: win.busy
                    RowLayout {
                        Layout.fillWidth: true
                        Txt { Layout.fillWidth: true; font.bold: true; text: win.busy ? ({ write: { writing: "Writing the image", checking: "Reading it back, to be sure" }, format: { erasing: "Erasing everything: this takes as long as writing the whole disk", formatting: "Formatting" }, save: { reading: "Saving the disk to a file" }, compare: { reading: "Working out its sum" } }[store.job.what] || {})[store.job.stage] || (store.job.stage === "starting" ? "Getting ready" : store.job.stage) : "" }
                        Txt { color: Ui.subtext; text: store.job.all > 1 ? win.size(store.job.done) + " of " + win.size(store.job.all) + "  ·  " + Math.floor(store.job.done / store.job.all * 100) + " %" + pace.said : store.job.done > 1 ? win.size(store.job.done) : "" }
                        UiButton { visible: store.job.what !== "format"; label: "Stop"; small: true; onClicked: store.stop() }
                    }
                    Rectangle {
                        Layout.fillWidth: true; implicitHeight: 8; radius: 4; color: Ui.surface
                        Rectangle { id: fill; height: 8; radius: 4; color: Ui.accent; width: store.job.all > 0 ? parent.width * Math.min(1, store.job.done / store.job.all) : parent.width; opacity: store.job.all > 0 ? 1 : 0.5 }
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
                                border.width: 1; border.color: p.free ? Ui.surface : win.tint(p)
                                clip: true
                                Rectangle { visible: piece.p.used > 0; height: parent.height; radius: 6; width: parent.width * Math.min(1, piece.p.used / piece.p.size); color: win.tint(piece.p); opacity: 0.35 }
                                Txt { x: 8; y: 8; width: parent.width - 12; text: piece.p.free ? "Free" : piece.p.label || win.kind(piece.p.fs); font.pixelSize: 12; font.bold: !piece.p.free }
                                Label { x: 8; y: 28; width: parent.width - 12; color: Ui.text; opacity: 0.8; text: win.size(piece.p.size) }
                            }
                        }
                    }
                    Repeater {
                        model: map.l.filter(p => !p.free)
                        RowLayout {
                            id: line
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 10
                            Rectangle { implicitWidth: 10; implicitHeight: 10; radius: 5; color: win.tint(line.modelData) }
                            Column {
                                Layout.fillWidth: true
                                Txt { width: parent.width; text: line.modelData.label || line.modelData.about || win.kind(line.modelData.fs) }
                                Label { width: parent.width; text: [line.modelData.path, win.kind(line.modelData.fs) + (line.modelData.locked && line.modelData.fs !== "crypto_LUKS" ? ", encrypted" : ""), Array.from(line.modelData.mounts).slice(0, 3).join(", ") + (line.modelData.mounts.length > 3 ? " and " + (line.modelData.mounts.length - 3) + " more" : "")].filter(t => t).join("  ·  ") }
                            }
                            Txt { color: Ui.subtext; font.pixelSize: 12; text: line.modelData.used >= 0 ? win.size(line.modelData.size - line.modelData.used) + " free of " + win.size(line.modelData.size) : win.size(line.modelData.size) }
                            UiButton { visible: line.modelData.mounts.length > 0; small: true; label: "Open"; onClicked: Sys.show(line.modelData.mounts[0]) }
                            UiButton { visible: win.erasable && !line.modelData.locked && line.modelData.fs !== ""; small: true; label: line.modelData.mounts.length ? "Unmount" : "Mount"; onClicked: line.modelData.mounts.length ? store.unmount(line.modelData.path) : store.mount(line.modelData.path) }
                            UiButton { visible: win.erasable && !line.modelData.mounts.length && !line.modelData.locked && line.modelData.fs !== ""; small: true; label: "Check"; tooltip: "Looks for errors, changes nothing"; onClicked: store.check(line.modelData.path) }
                        }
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
                    readonly property string room: win.disk ? store.room(mounts) : ""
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
                    Txt { text: "Write on it"; font.bold: true }
                    RowLayout {
                        visible: !!win.disk && win.disk.guard !== ""
                        Layout.fillWidth: true
                        spacing: 10
                        Glyph { text: "\u{F033E}"; color: Ui.green; font.pixelSize: 18 }
                        Txt { Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.subtext; text: win.disk ? "Kept safe. " + win.disk.guard : "" }
                        UiButton { visible: !!win.disk && win.disk.guard === "You protected it."; small: true; label: "Let it go"; onClicked: win.keep(false) }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        UiButton { visible: !!win.disk && win.disk.guard === ""; icon: "\u{F05E8}"; label: "Write an image…"; enabledBtn: win.erasable; tooltip: "An ISO, or a saved disk: everything on it is lost"; onClicked: writing.choose("") }
                        UiButton { visible: !!win.disk && win.disk.guard === ""; icon: "\u{F01FE}"; label: "Format…"; danger: true; enabledBtn: win.erasable; onClicked: making.begin() }
                        UiButton { icon: "\u{F0193}"; label: "Save it to a file…"; enabledBtn: !win.busy && !!win.disk; tooltip: "The whole disk, as it is: it can be written back later"; onClicked: win.saveDisk() }
                        UiButton { visible: !!win.disk && win.disk.guard === ""; icon: "\u{F033E}"; label: "Protect"; tooltip: "It is never offered to be written again, until you let it go"; onClicked: win.keep(true) }
                    }
                }
            }
        }
    }
    function keep(on) { const l = Array.from(store.kept).filter(k => k !== disk.id); if (on) l.push(disk.id); store.kept = l; Keep.set("kept", l) }
    function saveDisk() { const d = disk; Sys.pick({ kind: "save", title: "Save the whole disk", folder: Sys.home(), name: d.model.replace(/[^\w -]/g, "") + ".img" }, p => { if (p.length) store.saveTo(d, p[0]) }) }

    Item {
        id: root
        anchors.fill: parent
        Sheet {          // format
            id: making
            property string fs: "vfat"
            property bool wipe: false
            readonly property var about: ({ vfat: "Everything reads it: TVs, cars, cameras. No file over 4 GB.", exfat: "Windows, Mac, TVs and phones, with files of any size.", ntfs: "Windows' own; Linux writes it too.", ext4: "Linux only.", btrfs: "Linux only, with snapshots.", xfs: "Linux only, for big files.", f2fs: "Linux only, made for flash." })
            function begin() { fs = store.formats.includes("exfat") && win.disk.size > 3.3e10 ? "exfat" : store.formats[0] || "vfat"; wipe = false; label.text = ""; open(); label.forceActiveFocus() }
            title: win.disk ? "Format “" + win.disk.model + "”" : ""
            Flow { width: parent.width; spacing: 6; Repeater { model: store.formats; UiButton { required property string modelData; small: true; label: win.kind(modelData); primary: making.fs === modelData; onClicked: making.fs = modelData } } }
            Txt { width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.subtext; text: (making.about[making.fs] || "") + (store.formats.includes("exfat") ? "" : "  (exFAT needs the package exfatprogs.)") }
            UiField { id: label; width: parent.width; implicitHeight: 36; placeholderText: "Its name"; maximumLength: making.fs === "vfat" ? 11 : 15 }
            Row { spacing: 10; UiSwitch { checked: making.wipe; onToggled: v => making.wipe = v } Txt { anchors.verticalCenter: parent.verticalCenter; text: "Write zeros over everything first (slow)" } }
            Row {
                anchors.right: parent.right; spacing: 8
                UiButton { label: "Cancel"; onClicked: making.close() }
                UiButton { label: "Format…"; danger: true; onClicked: { making.close(); const d = win.disk, fs = making.fs, name = fs === "vfat" ? label.text.toUpperCase() : label.text, wipe = making.wipe; sure.ask("Erase “" + d.model + "”?", win.lost(d), "Erase and format", () => store.format(d, fs, name, wipe), win.word(d)) } }
            }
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
        Sure { id: sure }
        Toast { id: toast }
    }
    function word(d) { return d.model }
    function lost(d) { const l = d.parts.filter(p => !p.free).map(p => p.label || kind(p.fs)); return "Everything in its " + size(d.size) + " (" + d.path + ") is lost for good" + (l.length ? ": " + l.join(", ") : "") + "." }
}
