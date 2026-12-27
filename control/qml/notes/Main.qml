pragma ComponentBehavior: Bound
// The window of BArch Notes (src/notes/main.cpp): the notes at the side, the one being written in the middle
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

Window {
    id: win
    property string where: ""
    property string path: ""
    property bool loading: false
    property bool dirty: false
    property string kept          // as it is in the file
    property bool reading: false          // as a page, not as it is written
    property bool side: Keep.get("side", true) !== false
    readonly property bool ready: vault.ready
    readonly property bool free: !sure.opened && !menu.opened && !jump.opened
    title: path === "" ? "BArch Notes" : (vault.titled(page.text) || "New note") + " - BArch Notes"
    width: 1120; height: 780
    minimumWidth: 480; minimumHeight: 360
    visible: true
    color: Ui.base

    function summon(to) { if (visibility === Window.Minimized || !visible) showNormal(); raise(); requestActivate(); if (to) go(to) }
    function go(to) { if (to === "new") create(""); else if (to.startsWith("/")) open(to); else { const p = vault.byTitle(to); if (p) open(p); else create(to) } }
    function open(to) { if (to === path) { page.forceActiveFocus(); return } leave(); path = to; loading = true; vault.open(to) }
    function create(title) { leave(); reading = false; loading = true; path = vault.create(title) }
    function flush() { if (dirty && path !== "") { dirty = false; soon.stop(); kept = page.text; vault.write(path, page.text) } }
    function leave() { if (path === "") return; flush(); if (!loading) vault.settle(path, page.text); Keep.set("last", path) }
    function follow(to) {
        if (to.startsWith("[[")) { const t = to.slice(2).trim(), p = vault.byTitle(t); if (p) open(p); else create(t) }
        else if (/^[a-z]+:/.test(to)) Sys.open(to)
        else if (to !== "") Sys.open(vault.folder + "/" + decodeURIComponent(to))
    }
    onClosing: { leave(); vault.finish() }
    Component.onDestruction: vault.finish()

    Vault {
        id: vault
        property bool begun: false
        folder: Keep.get("folder", "") || Sys.home() + (Sys.has(Sys.home() + "/Nextcloud") ? "/Nextcloud/Notes" : "/Documents/Notes")
        extra: Sys.home() + "/Documents/Quick Notes.md"
        pinned: Array.from(Keep.get("pinned", []) || [])
        onListChanged: if (ready && !begun) { begun = true; if (win.where !== "") win.go(win.where); else { const last = Keep.get("last", ""); if (list.length) win.open(list.some(n => n.path === last) ? last : list[0].path) } }
        onOpened: (path, text) => {
            if (path !== win.path) return
            const again = !win.loading, at = page.cursorPosition
            if (again && win.dirty) return          // what is being written wins; the other version is kept beside it when this one is saved
            win.loading = true
            page.text = text
            win.loading = false; win.dirty = false
            page.cursorPosition = again ? Math.min(at, page.length) : win.fresh(path) ? page.length : 0
            if (!finder.activeFocus) page.forceActiveFocus()
            if (again) toast.say("Changed elsewhere: this is the new version")
        }
        onRenamed: (from, to) => { if (win.path === from) win.path = to; Keep.set("pinned", pinned) }
        onTold: (text, bad) => toast.say(text, bad)
    }
    function fresh(p) { return page.text.length < 200 }
    function pin(p) { const l = Array.from(vault.pinned), i = l.indexOf(p); if (i < 0) l.push(p); else l.splice(i, 1); vault.pinned = l; Keep.set("pinned", l) }
    function throwAway(p) { const n = vault.list.find(n => n.path === p); sure.ask("Move “" + (n ? n.title : "this note") + "” to the trash?", "It can be brought back from there.", "To the trash", () => { if (p === win.path) { win.dirty = false; win.path = ""; win.loading = true; page.text = ""; win.loading = false } vault.throwAway(p) }) }
    function edit(what, mark) {
        const e = vault.edit(what, page.text, page.selectionStart === page.selectionEnd ? page.cursorPosition : page.selectionStart, page.selectionEnd, mark || "")
        if (!e.any) return false
        page.remove(e.from, e.to); page.insert(e.from, e.with)
        if (e.end >= 0) page.select(e.cursor, e.end); else page.cursorPosition = e.cursor
        return true
    }
    Timer { id: soon; interval: 700; onTriggered: win.flush() }

    Shortcut { sequences: ["Ctrl+N"]; onActivated: win.create("") }
    Shortcut { sequences: ["Ctrl+F", "Ctrl+Shift+F"]; onActivated: { win.side = true; finder.forceActiveFocus(); finder.selectAll() } }
    Shortcut { sequences: ["Ctrl+P", "Ctrl+K"]; onActivated: jump.openWith() }
    Shortcut { sequences: ["Ctrl+E"]; onActivated: { win.reading = !win.reading; if (!win.reading) page.forceActiveFocus() } }
    Shortcut { sequences: ["Ctrl+\\", "F9"]; onActivated: { win.side = !win.side; Keep.set("side", win.side) } }
    Shortcut { sequences: ["Ctrl+S"]; onActivated: { win.flush(); toast.say("It saves by itself") } }
    Shortcut { sequences: ["Ctrl+W"]; onActivated: win.close() }
    Shortcut { sequences: ["Ctrl+Shift+Delete"]; enabled: win.path !== ""; onActivated: win.throwAway(win.path) }
    Shortcut { sequences: ["Ctrl+="]; onActivated: win.grow(1) }
    Shortcut { sequences: ["Ctrl+-"]; onActivated: win.grow(-1) }
    property int size: Keep.get("size", 15)
    function grow(by) { size = Math.max(11, Math.min(28, size + by)); Keep.set("size", size) }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            visible: win.side
            Layout.fillHeight: true; Layout.preferredWidth: 290
            color: Ui.sunken
            ColumnLayout {
                anchors { fill: parent; margins: 12; bottomMargin: 0 }
                spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    Txt { Layout.fillWidth: true; text: "Notes"; font.pixelSize: 16; font.bold: true }
                    Tool { icon: "\u{F0415}"; hint: "New note (Ctrl+N)"; onHit: win.create("") }
                }
                UiField {
                    id: finder
                    Layout.fillWidth: true; implicitHeight: 32
                    placeholderText: "Search every note (Ctrl+F)"
                    onTextChanged: vault.query = text
                    Keys.onEscapePressed: { text = ""; page.forceActiveFocus() }
                    Keys.onReturnPressed: { if (vault.list.length) win.open(vault.list[0].path) }
                    Keys.onDownPressed: { names.forceActiveFocus(); names.currentIndex = 0 }
                }
                Flow {
                    Layout.fillWidth: true
                    visible: vault.tags.length > 0
                    spacing: 5
                    Repeater {
                        model: vault.tags.slice(0, 12)
                        Rectangle {
                            id: tag
                            required property var modelData
                            readonly property bool on: vault.tag === modelData.name
                            width: word.implicitWidth + 16; height: 22; radius: 11
                            color: on ? Ui.accent : over.containsMouse ? Ui.surface : Ui.raised
                            Txt { id: word; anchors.centerIn: parent; text: "#" + tag.modelData.name; font.pixelSize: 11; color: tag.on ? Ui.crust : Ui.subtext }
                            MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: vault.tag = tag.on ? "" : tag.modelData.name }
                            Tip { text: tag.modelData.count + (tag.modelData.count === 1 ? " note" : " notes"); when: over.containsMouse }
                        }
                    }
                }
                ListView {
                    id: names
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true
                    spacing: 2
                    boundsBehavior: Flickable.StopAtBounds
                    model: vault.list
                    currentIndex: -1
                    ScrollBar.vertical: Bar {}
                    Keys.onReturnPressed: { const n = vault.list[currentIndex]; if (n) win.open(n.path) }
                    Keys.onDeletePressed: { const n = vault.list[currentIndex]; if (n) win.throwAway(n.path) }
                    delegate: Rectangle {
                        id: note
                        required property var modelData
                        required property int index
                        width: ListView.view.width; height: 58; radius: Ui.radius
                        color: modelData.path === win.path ? Ui.surface : noteOver.containsMouse ? Ui.faint : "transparent"
                        border.width: names.activeFocus && names.currentIndex === index ? 1 : 0; border.color: Ui.accent
                        MouseArea { id: noteOver; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.LeftButton | Qt.RightButton; onClicked: e => { if (e.button === Qt.LeftButton) { win.open(note.modelData.path); return } const p = mapToItem(root, e.x, e.y); win.menuFor(note.modelData, p.x, p.y) } }
                        Txt { x: 10; y: 9; width: parent.width - when.width - 26 - (mark.visible ? 18 : 0); text: note.modelData.title; font.bold: true }
                        Glyph { id: mark; visible: note.modelData.pinned || note.modelData.quick; anchors { right: when.left; rightMargin: 6; verticalCenter: when.verticalCenter } text: note.modelData.quick ? "\u{F140B}" : "\u{F0403}"; font.pixelSize: 12 }
                        Txt { id: when; anchors { right: parent.right; rightMargin: 10 } y: 10; text: note.modelData.when; font.pixelSize: 11; color: Ui.subtext }
                        Txt { x: 10; y: 32; width: parent.width - 20 - (tasks.visible ? tasks.width + 8 : 0); text: (note.modelData.folder ? note.modelData.folder + "  ·  " : "") + note.modelData.about; font.pixelSize: 12; color: Ui.subtext }
                        Txt { id: tasks; visible: note.modelData.tasks > 0; anchors { right: parent.right; rightMargin: 10 } y: 33; text: note.modelData.done + "/" + note.modelData.tasks; font.pixelSize: 11; color: note.modelData.done === note.modelData.tasks ? Ui.green : Ui.subtext }
                    }
                    Txt { anchors.centerIn: parent; visible: names.count === 0 && vault.ready; text: finder.text !== "" ? "No note says that" : "No notes yet"; color: Ui.subtext }
                }
            }
            Line { anchors.right: parent.right; height: parent.height }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: 0
            Item {
                Layout.fillWidth: true; implicitHeight: 46
                RowLayout {
                    anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                    spacing: 2
                    Tool { icon: "\u{F035C}"; hint: "The list (F9)"; on: win.side; onHit: { win.side = !win.side; Keep.set("side", win.side) } }
                    Item { width: 8; height: 1 }
                    RowLayout {
                        visible: !win.reading && win.path !== ""
                        spacing: 2
                        Tool { icon: "\u{F0274}"; hint: "Heading (Ctrl+H)"; onHit: { win.edit("heading"); page.forceActiveFocus() } }
                        Tool { icon: "\u{F0264}"; hint: "Bold (Ctrl+B)"; onHit: { win.edit("wrap", "**"); page.forceActiveFocus() } }
                        Tool { icon: "\u{F0277}"; hint: "Italic (Ctrl+I)"; onHit: { win.edit("wrap", "*"); page.forceActiveFocus() } }
                        Tool { icon: "\u{F0174}"; hint: "Code (Ctrl+`)"; onHit: { win.edit("wrap", "`"); page.forceActiveFocus() } }
                        Tool { icon: "\u{F0132}"; hint: "Task: done, not done (Ctrl+Enter)"; onHit: { win.edit("tick"); page.forceActiveFocus() } }
                    }
                    Item { Layout.fillWidth: true }
                    Txt { visible: win.path !== ""; color: Ui.subtext; font.pixelSize: 11; text: (win.dirty ? "Writing…" : "Saved") + "  ·  " + count.n + (count.n === 1 ? " word" : " words") }
                    Item { width: 8; height: 1 }
                    Tool { icon: win.reading ? "\u{F03EB}" : "\u{F06D0}"; hint: win.reading ? "Write (Ctrl+E)" : "Read it as a page (Ctrl+E)"; on: win.reading; off: win.path === ""; onHit: win.reading = !win.reading }
                    Tool { id: dots; icon: "\u{F01D9}"; hint: "More"; off: win.path === ""; onHit: { const n = vault.list.find(n => n.path === win.path); if (n) win.menuFor(n, root.width - 270, 46) } }
                }
                Line { anchors.bottom: parent.bottom; width: parent.width }
            }
            QtObject { id: count; property int n: 0 }
            Timer { id: counting; interval: 300; onTriggered: count.n = vault.words(page.text) }
            Item {
                Layout.fillWidth: true; Layout.fillHeight: true
                visible: win.path !== ""
                Flickable {
                    id: scroll
                    anchors.fill: parent
                    visible: !win.reading
                    contentWidth: width; contentHeight: page.height
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    interactive: false
                    ScrollBar.vertical: Bar {}
                    WheelHandler { acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad; onWheel: e => { scroll.contentY = Math.max(0, Math.min(Math.max(0, scroll.contentHeight - scroll.height), scroll.contentY - (e.pixelDelta.y || e.angleDelta.y * 0.8))) } }
                    function keepSeen(r) { if (r.y < contentY + 20) contentY = Math.max(0, r.y - 20); else if (r.y + r.height > contentY + height - 20) contentY = r.y + r.height - height + 20 }
                    TextEdit {
                        id: page
                        width: scroll.width
                        height: Math.max(scroll.height, implicitHeight)
                        leftPadding: Math.max(24, (width - 780) / 2); rightPadding: leftPadding; topPadding: 26; bottomPadding: 120
                        textFormat: TextEdit.PlainText
                        wrapMode: TextEdit.Wrap
                        color: Ui.text
                        selectionColor: Ui.accent; selectedTextColor: Ui.crust
                        selectByMouse: true
                        font.family: Ui.font; font.pixelSize: win.size
                        cursorDelegate: Rectangle { width: 2; color: Ui.accent; visible: page.cursorVisible }
                        onTextChanged: { counting.restart(); if (win.loading) win.kept = text; else if (text !== win.kept) { win.dirty = true; soon.restart() } }          // the colors count as a change too
                        onCursorRectangleChanged: scroll.keepSeen(cursorRectangle)
                        Keys.onPressed: e => {
                            const ctrl = e.modifiers & Qt.ControlModifier
                            e.accepted = true
                            if (ctrl && (e.key === Qt.Key_Return || e.key === Qt.Key_Enter)) win.edit("tick")
                            else if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && !(e.modifiers & Qt.ShiftModifier) && page.selectionStart === page.selectionEnd) e.accepted = win.edit("enter")
                            else if (e.key === Qt.Key_Tab) win.edit("indent")
                            else if (e.key === Qt.Key_Backtab) win.edit("back")
                            else if (ctrl && e.key === Qt.Key_B) win.edit("wrap", "**")
                            else if (ctrl && e.key === Qt.Key_I) win.edit("wrap", "*")
                            else if (ctrl && e.key === Qt.Key_QuoteLeft) win.edit("wrap", "`")
                            else if (ctrl && e.key === Qt.Key_H) win.edit("heading")
                            else if (ctrl && e.key === Qt.Key_V) { const p = vault.keepPicture(); if (p) page.insert(page.cursorPosition, p); else e.accepted = false }
                            else e.accepted = false
                        }
                        MouseArea {          // a task's box is ticked with a click, a link is followed with Ctrl
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton
                            hoverEnabled: true
                            property bool ctrl: false
                            cursorShape: spot(mouseX, mouseY) || (ctrl && link(mouseX, mouseY)) ? Qt.PointingHandCursor : Qt.IBeamCursor
                            function lineAt(at) { const a = page.text.lastIndexOf("\n", at - 1) + 1, b = page.text.indexOf("\n", at); return [a, page.text.slice(a, b < 0 ? undefined : b)] }
                            function spot(x, y) {
                                const at = page.positionAt(x, y), l = lineAt(at), m = /^\s*[-*+] \[[ xX]\]/.exec(l[1])
                                if (!m) return false
                                const r = page.positionToRectangle(l[0] + m[0].length - 3), s = page.positionToRectangle(l[0] + m[0].length)
                                return x >= r.x - 3 && x <= s.x + 3 && y >= r.y && y <= r.y + r.height
                            }
                            function link(x, y) { return vault.linkAt(page.text, page.positionAt(x, y)) }
                            onPositionChanged: e => ctrl = !!(e.modifiers & Qt.ControlModifier)
                            onPressed: e => {
                                if (spot(e.x, e.y)) { const was = page.cursorPosition; page.cursorPosition = page.positionAt(e.x, e.y); page.deselect(); win.edit("tick"); page.cursorPosition = was; return }
                                if (e.modifiers & Qt.ControlModifier) { const l = link(e.x, e.y); if (l) { win.follow(l); return } }
                                e.accepted = false
                            }
                        }
                        Txt { visible: page.text === "" && !win.loading; x: page.leftPadding; y: page.topPadding; text: "The first line is its name. It saves by itself."; color: Ui.overlay; font.pixelSize: win.size }
                    }
                }
                Look { document: page.textDocument; accent: Ui.accent; faint: Ui.overlay; good: Ui.green; code: Ui.yellow; under: Ui.faint; mono: Ui.monoFont; size: win.size; find: finder.text.trim() }
                Flickable {
                    id: paper
                    anchors.fill: parent
                    visible: win.reading
                    contentWidth: width; contentHeight: read.implicitHeight + from.height + 60
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: Bar {}
                    TextEdit {
                        id: read
                        width: parent.width
                        leftPadding: page.leftPadding; rightPadding: page.leftPadding; topPadding: 26
                        readOnly: true
                        selectByMouse: true
                        textFormat: TextEdit.RichText
                        wrapMode: TextEdit.Wrap
                        color: Ui.text; selectionColor: Ui.accent; selectedTextColor: Ui.crust
                        font.family: Ui.font; font.pixelSize: win.size
readonly property string source: win.reading ? page.text.replace(/\[\[([^\]\n|]+)(?:\|([^\]\n]*))?\]\]/g, (m, a, b) => "[" + (b || a) + "](note:" + encodeURIComponent(a) + ")") : ""
                        function make() { if (win.reading) press.write(read.textDocument, source, "file://" + win.path.slice(0, win.path.lastIndexOf("/") + 1).split("/").map(encodeURIComponent).join("/"), { accent: Ui.accent, faint: Ui.subtext, code: Ui.yellow, under: Ui.faint }, Ui.monoFont, win.size) }
                        onSourceChanged: make()
                        Connections { target: win; function onSizeChanged() { read.make() } }
                        Paper { id: press }
                        onLinkActivated: l => l.startsWith("note:") ? win.follow("[[" + decodeURIComponent(l.slice(5))) : win.follow(l)
                        HoverHandler { cursorShape: read.hoveredLink ? Qt.PointingHandCursor : Qt.IBeamCursor }
                    }
                    Column {          // who points here
                        id: from
                        x: page.leftPadding; y: read.implicitHeight + 24
                        spacing: 4
                        readonly property var l: { vault.list; return win.reading ? vault.linkedFrom(win.path) : [] }
                        Txt { visible: from.l.length > 0; text: "Linked from"; color: Ui.subtext; font.pixelSize: 12 }
                        Repeater { model: from.l; Txt { id: back; required property var modelData; text: modelData.title; color: Ui.accent; MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: win.open(back.modelData.path) } } }
                    }
                }
            }
            Item {
                Layout.fillWidth: true; Layout.fillHeight: true
                visible: win.path === ""
                Column {
                    anchors.centerIn: parent
                    spacing: 14
                    Glyph { anchors.horizontalCenter: parent.horizontalCenter; text: "\u{F039A}"; font.pixelSize: 54 }
                    Txt { anchors.horizontalCenter: parent.horizontalCenter; text: "Files in " + vault.folder.replace(Sys.home(), "~"); color: Ui.subtext }
                    UiButton { anchors.horizontalCenter: parent.horizontalCenter; label: "New note"; primary: true; onClicked: win.create("") }
                }
            }
        }
    }
    function menuFor(n, x, y) {
        const l = [{ label: n.pinned ? "Let it go from the top" : "Keep it at the top", icon: "\u{F0403}", run: () => win.pin(n.path) }, { label: "Show its file", icon: "\u{F0770}", run: () => Sys.show(n.path) }, { label: "Copy a link to it", icon: "\u{F0337}", run: () => { Sys.copyText("[[" + n.title + "]]"); toast.say("Copied: paste it in another note") } }, { label: "Send to the iPhone", icon: "\u{F011C}", run: () => { win.flush(); vault.finish(); phone.send([n.path]) } }]
        if (!n.quick) l.push({ line: true }, { label: "Move to the trash", icon: "\u{F01B4}", keys: "Ctrl+Shift+Del", run: () => win.throwAway(n.path) })
        menu.openAt(x, y, l)
    }
    Item {
        id: root
        anchors.fill: parent
        Pop { id: menu; onClosed: Qt.callLater(() => { if (win.free) page.forceActiveFocus() }) }
        Sure { id: sure; onClosed: page.forceActiveFocus() }
        Phone { id: phone }
        Toast { id: toast }
        Sheet {          // to any note, by a piece of its name
            id: jump
            title: "Go to a note"
            property int at: 0
            readonly property var l: { const w = field.text.toLowerCase().split(" ").filter(x => x); return vault.list.filter(n => w.every(x => n.title.toLowerCase().includes(x))).slice(0, 9) }
            function openWith() { finder.text = ""; vault.tag = ""; field.text = ""; at = 0; open(); field.forceActiveFocus() }
            function run() { const t = field.text.trim(); close(); if (l[at]) win.open(l[at].path); else if (t) win.create(t) }
            onClosed: page.forceActiveFocus()
            UiField { id: field; width: parent.width; implicitHeight: 36; placeholderText: "Its name; a new one is made if there is none"; onTextChanged: jump.at = 0; Keys.onDownPressed: jump.at = Math.min(jump.l.length - 1, jump.at + 1); Keys.onUpPressed: jump.at = Math.max(0, jump.at - 1); Keys.onReturnPressed: jump.run() }
            Column {
                width: parent.width
                Repeater {
                    model: jump.l
                    Rectangle { id: hit; required property var modelData; required property int index; width: parent?.width ?? 0; height: 30; radius: 6; color: jump.at === index ? Ui.surface : "transparent"; Txt { x: 10; width: parent.width - 20; anchors.verticalCenter: parent.verticalCenter; text: hit.modelData.title } MouseArea { anchors.fill: parent; hoverEnabled: true; onEntered: jump.at = hit.index; onClicked: jump.run() } }
                }
                Txt { visible: jump.l.length === 0 && field.text.trim() !== ""; height: 30; text: "Enter makes “" + field.text.trim() + "”"; color: Ui.subtext }
            }
        }
    }
}
