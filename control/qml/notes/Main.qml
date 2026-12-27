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
    readonly property bool free: !sure.opened && !menu.opened && !jump.opened && !past.opened && !where_.opened
    property bool listing: false          // every open task, in place of a note
    property bool index: Keep.get("index", false) === true          // the headings at the side
    property int goLine: -1          // once the note is open
    title: path === "" ? "BArch Notes" : (vault.titled(page.text) || "New note") + " - BArch Notes"
    width: 1120; height: 780
    minimumWidth: 480; minimumHeight: 360
    visible: true
    color: Ui.base

    function summon(to) { if (visibility === Window.Minimized || !visible) showNormal(); raise(); requestActivate(); if (to) go(to) }
    function go(to) { if (to === "new") create(""); else if (to === "today") today(); else if (to === "tasks") listing = true; else if (to.startsWith("/")) open(to); else { const p = vault.byTitle(to); if (p) open(p); else create(to) } }
    function today() { reading = false; open(vault.today()) }
    function toLine(n) { let at = 0; for (let i = 0; i < n; ++i) { const k = page.text.indexOf("\n", at); if (k < 0) break; at = k + 1 } const e = page.text.indexOf("\n", at); page.cursorPosition = e < 0 ? page.length : e; scroll.high(at) }
    function open(to) { listing = false; if (to === path) { page.forceActiveFocus(); return } leave(); path = to; loading = true; vault.open(to) }
    function create(title) { listing = false; leave(); reading = false; loading = true; path = vault.create(title) }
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
            if (win.goLine >= 0) { const n = win.goLine; win.goLine = -1; Qt.callLater(() => win.toLine(n)) }
            if (!finder.activeFocus) page.forceActiveFocus()
            if (again && !win.listing) toast.say("Changed elsewhere: this is the new version")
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
    Shortcut { sequences: ["Ctrl+T"]; onActivated: win.today() }
    Shortcut { sequences: ["Ctrl+Shift+T"]; onActivated: win.listing = !win.listing }
    Shortcut { sequences: ["Ctrl+Shift+O"]; onActivated: win.showIndex() }
    Shortcut { sequences: ["Ctrl+F"]; enabled: win.free; onActivated: { if (win.path === "" || win.listing) finder.forceActiveFocus(); else { win.reading = false; find.start(false) } } }
    Shortcut { sequences: ["Ctrl+R"]; enabled: win.free && win.path !== "" && !win.listing; onActivated: { win.reading = false; find.start(true) } }
    Shortcut { sequences: ["Ctrl+Shift+F"]; onActivated: { win.side = true; finder.forceActiveFocus(); finder.selectAll() } }
    Shortcut { sequences: ["Ctrl+P", "Ctrl+K"]; onActivated: jump.openWith() }
    Shortcut { sequences: ["Ctrl+E"]; onActivated: { win.reading = !win.reading; if (!win.reading) page.forceActiveFocus() } }
    Shortcut { sequences: ["Ctrl+\\", "F9"]; onActivated: { win.side = !win.side; Keep.set("side", win.side) } }
    Shortcut { sequences: ["Ctrl+S"]; onActivated: { win.flush(); toast.say("It saves by itself") } }
    Shortcut { sequences: ["Ctrl+W"]; onActivated: win.close() }
    Shortcut { sequences: ["Ctrl+Shift+Delete"]; enabled: win.path !== ""; onActivated: win.throwAway(win.path) }
    Shortcut { sequences: ["Ctrl+="]; onActivated: win.grow(1) }
    Shortcut { sequences: ["Ctrl+-"]; onActivated: win.grow(-1) }
    function showIndex() { index = !index; Keep.set("index", index) }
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
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    UiButton { Layout.fillWidth: true; small: true; icon: "\u{F00F6}"; label: "Today"; tooltip: "The day's note (Ctrl+T)"; onClicked: win.today() }
                    UiButton { Layout.fillWidth: true; small: true; primary: win.listing; icon: "\u{F0132}"; label: vault.tasks.length ? "Tasks  " + vault.tasks.length : "Tasks"; tooltip: "Every open one (Ctrl+Shift+T)"; onClicked: win.listing = !win.listing }
                }
                UiField {
                    id: finder
                    Layout.fillWidth: true; implicitHeight: 32
                    placeholderText: "Search every note (Ctrl+Shift+F)"
                    onTextChanged: vault.query = text
                    Keys.onEscapePressed: { text = ""; page.forceActiveFocus() }
                    Keys.onReturnPressed: { if (vault.list.length) win.open(vault.list[0].path) }
                    Keys.onDownPressed: { names.forceActiveFocus(); names.currentIndex = 0 }
                }
                Flow {
                    Layout.fillWidth: true
                    visible: vault.tags.length > 0 || vault.folders.length > 0
                    spacing: 5
                    Repeater {
                        model: vault.folders.slice(0, 12)
                        Rectangle {
                            id: dir
                            required property string modelData
                            readonly property bool on: vault.within === modelData
                            width: dirWord.implicitWidth + 16; height: 22; radius: 5
                            color: on ? Ui.accent : dirOver.containsMouse ? Ui.surface : Ui.raised
                            Txt { id: dirWord; anchors.centerIn: parent; text: "\u{F024B}  " + dir.modelData; font.family: Ui.monoFont; font.pixelSize: 11; color: dir.on ? Ui.crust : Ui.subtext }
                            MouseArea { id: dirOver; anchors.fill: parent; hoverEnabled: true; onClicked: vault.within = dir.on ? "" : dir.modelData }
                        }
                    }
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
                        Txt { x: 10; y: 32; width: parent.width - 20 - (tasks.visible ? tasks.width + 8 : 0); text: (note.modelData.folder ? note.modelData.folder + (note.modelData.about ? "  ·  " : "") : "") + note.modelData.about; font.pixelSize: 12; color: Ui.subtext }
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
                        visible: !win.reading && win.path !== "" && !win.listing
                        spacing: 2
                        Tool { icon: "\u{F0274}"; hint: "Heading (Ctrl+H)"; onHit: { win.edit("heading"); page.forceActiveFocus() } }
                        Tool { icon: "\u{F0264}"; hint: "Bold (Ctrl+B)"; onHit: { win.edit("wrap", "**"); page.forceActiveFocus() } }
                        Tool { icon: "\u{F0277}"; hint: "Italic (Ctrl+I)"; onHit: { win.edit("wrap", "*"); page.forceActiveFocus() } }
                        Tool { icon: "\u{F0174}"; hint: "Code (Ctrl+`)"; onHit: { win.edit("wrap", "`"); page.forceActiveFocus() } }
                        Tool { icon: "\u{F0132}"; hint: "Task: done, not done (Ctrl+Enter)"; onHit: { win.edit("tick"); page.forceActiveFocus() } }
                    }
                    Item { Layout.fillWidth: true }
                    Txt { visible: win.listing; Layout.leftMargin: 4; text: "Every open task"; font.bold: true }
                    Item { visible: win.listing; Layout.fillWidth: true }
                    Txt { visible: win.path !== "" && !win.listing; color: Ui.subtext; font.pixelSize: 11; text: (win.dirty ? "Writing…" : "Saved") + "  ·  " + count.n + (count.n === 1 ? " word" : " words") }
                    Item { width: 8; height: 1 }
                    Tool { icon: "\u{F0349}"; hint: "Find (Ctrl+F), change (Ctrl+R)"; off: win.path === "" || win.listing; on: find.visible; onHit: { if (find.visible) find.end(); else { win.reading = false; find.start(false) } } }
                    Tool { icon: "\u{F0836}"; hint: "Its headings (Ctrl+Shift+O)"; off: win.path === "" || win.listing; on: win.index; onHit: win.showIndex() }
                    Tool { icon: win.reading ? "\u{F03EB}" : "\u{F06D0}"; hint: win.reading ? "Write (Ctrl+E)" : "Read it as a page (Ctrl+E)"; on: win.reading; off: win.path === "" || win.listing; onHit: win.reading = !win.reading }
                    Tool { id: dots; icon: "\u{F01D9}"; hint: "More"; off: win.path === "" || win.listing; onHit: { const n = vault.list.find(n => n.path === win.path); if (n) win.menuFor(n, root.width - 270, 46) } }
                }
                Line { anchors.bottom: parent.bottom; width: parent.width }
            }
            QtObject { id: count; property int n: 0; property var heads: [] }
            Timer { id: counting; interval: 300; onTriggered: { count.n = vault.words(page.text); count.heads = vault.headingsIn(page.text) } }
            FindBar { id: find; Layout.fillWidth: true; page: page; vault: vault; onDone: n => toast.say(n + (n === 1 ? " changed" : " changed; Ctrl+Z undoes it")) }
            Tasks {
                Layout.fillWidth: true; Layout.fillHeight: true
                visible: win.listing
                vault: vault
                onWanted: (path, line) => { win.reading = false; if (path === win.path) { win.open(path); win.toLine(line) } else { win.goLine = line; win.open(path) } }
                onTicked: (path, line, task) => { win.flush(); vault.tickTask(path, line, task) }
            }
            Item {
                id: middle
                Layout.fillWidth: true; Layout.fillHeight: true
                visible: win.path !== "" && !win.listing
                Rectangle {          // its headings
                    id: heads
                    visible: win.index
                    anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
                    width: visible ? 220 : 0
                    color: Ui.sunken
                    ListView {
                        id: headList
                        anchors { fill: parent; margins: 8 }
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        model: count.heads
                        ScrollBar.vertical: Bar {}
                        delegate: Rectangle {
                            id: head
                            required property var modelData
                            required property int index
                            readonly property bool here: !win.reading && page.cursorPosition >= modelData.at && (index + 1 >= count.heads.length || page.cursorPosition < count.heads[index + 1].at)
                            width: ListView.view.width; height: 28; radius: 6
                            color: here ? Ui.surface : headOver.containsMouse ? Ui.faint : "transparent"
                            Txt { x: 8 + (head.modelData.level - 1) * 12; width: parent.width - x - 6; anchors.verticalCenter: parent.verticalCenter; text: head.modelData.text; font.pixelSize: 12; font.bold: head.modelData.level === 1; color: head.here ? Ui.accent : Ui.text }
                            MouseArea { id: headOver; anchors.fill: parent; hoverEnabled: true; onClicked: win.toHeading(head.index) }
                        }
                        Txt { anchors.centerIn: parent; visible: headList.count === 0; text: "No headings"; color: Ui.subtext; font.pixelSize: 12 }
                    }
                    Line { height: parent.height }
                }
                Flickable {
                    id: scroll
                    anchors { fill: parent; rightMargin: heads.width }
                    function high(at) { contentY = Math.max(0, Math.min(Math.max(0, contentHeight - height), page.positionToRectangle(at).y - 30)) }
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
                            else if (ctrl && e.key === Qt.Key_V) { const p = vault.keepPicture(win.path); if (p) page.insert(page.cursorPosition, p); else e.accepted = false }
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
                Look { document: page.textDocument; accent: Ui.accent; faint: Ui.overlay; good: Ui.green; code: Ui.yellow; under: Ui.faint; mono: Ui.monoFont; size: win.size; find: find.visible ? find.word : finder.text.trim() }
                Flickable {
                    id: paper
                    anchors { fill: parent; rightMargin: heads.width }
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
                        readonly property string source: win.reading ? page.text.replace(win.wiki, (m, a, b) => "[" + (b || a) + "](note:" + encodeURIComponent(a) + ")") : ""
                        function make() { if (win.reading) press.write(read.textDocument, source, win.beside(), { accent: Ui.accent, faint: Ui.subtext, code: Ui.yellow, under: Ui.faint }, Ui.monoFont, win.size) }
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
                visible: win.path === "" && !win.listing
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
    readonly property var wiki: /\[\[([^\]\n|]+)(?:\|([^\]\n]*))?\]\]/g
    function beside() { return "file://" + path.slice(0, path.lastIndexOf("/") + 1).split("/").map(encodeURIComponent).join("/") }
    function plain() { return page.text.replace(wiki, (m, a, b) => b || a) }          // for who has not the other notes
    function toHeading(i) {
        const h = count.heads[i]
        if (!reading) { page.cursorPosition = h.at; page.forceActiveFocus(); scroll.high(h.at); return }
        let at = -1          // read, the marks are gone: the same words, as many times as before it
        const t = read.getText(0, read.length)
        for (let k = 0; k <= i; ++k) { const f = t.indexOf(count.heads[k].text, at + 1); if (f >= 0) at = f }
        if (at >= 0) paper.contentY = Math.max(0, Math.min(Math.max(0, paper.contentHeight - paper.height), read.positionToRectangle(at).y - 20))
    }
    function toPdf() {
        const name = (vault.titled(page.text) || "Note").replace(/[\/:*?"<>|]/g, " ").trim()
        Sys.pick({ kind: "save", title: "Keep it as a PDF", folder: Keep.get("pdfs", "") || Sys.home() + "/Documents", name: name + ".pdf" }, paths => {
            if (!paths.length) return
            Keep.set("pdfs", paths[0].slice(0, paths[0].lastIndexOf("/")))
            const why = press.print(win.plain(), win.beside(), paths[0], name)
            toast.say(why || "Saved as “" + paths[0].split("/").pop() + "”", why !== "")
        })
    }
    function menuFor(n, x, y) {
        const l = [{ label: n.pinned ? "Let it go from the top" : "Keep it at the top", icon: "\u{F0403}", run: () => win.pin(n.path) }, { label: "Show its file", icon: "\u{F0770}", run: () => Sys.show(n.path) }, { label: "Copy a link to it", icon: "\u{F0337}", run: () => { Sys.copyText("[[" + n.title + "]]"); toast.say("Copied: paste it in another note") } }, { label: "Send to the iPhone", icon: "\u{F011C}", run: () => { win.flush(); vault.finish(); phone.send([n.path]) } }]
        if (n.path === win.path) l.push({ line: true }, { label: "Keep it as a PDF…", icon: "\u{F0226}", run: () => win.toPdf() }, { label: "Copy it with its looks", icon: "\u{F018F}", run: () => { press.copy(win.plain(), win.beside()); toast.say("Copied: paste it in a mail or a document") } })
        l.push({ line: true }, { label: "Earlier versions…", icon: "\u{F02DA}", run: () => { if (n.path !== win.path) win.open(n.path); else win.flush(); past.start(n.path) } })
        if (!n.quick) l.push({ label: "Move to a folder…", icon: "\u{F0252}", run: () => where_.start(n.path, n.folder) }, { line: true }, { label: "Move to the trash", icon: "\u{F01B4}", keys: "Ctrl+Shift+Del", run: () => win.throwAway(n.path) })
        menu.openAt(x, y, l)
    }
    Item {
        id: root
        anchors.fill: parent
        Pop { id: menu; onClosed: Qt.callLater(() => { if (win.free) page.forceActiveFocus() }) }
        Sure { id: sure; onClosed: page.forceActiveFocus() }
        Phone { id: phone }
        Toast { id: toast }
        Versions {
            id: past
            vault: vault
            onTold: (text, bad) => toast.say(text, bad)
            onBack: text => { win.reading = false; page.selectAll(); page.remove(0, page.length); page.insert(0, text); page.cursorPosition = 0; toast.say("It is as it was then; Ctrl+Z undoes it") }
            onClosed: page.forceActiveFocus()
        }
        Sheet {          // where a note goes
            id: where_
            title: "Move to a folder"
            property string path
            property string now
            readonly property string typed: dirField.text.trim().replace(/^\/+|\/+$/g, "")
            readonly property var l: [""].concat(vault.folders).filter(f => f !== now && f.toLowerCase().includes(typed.toLowerCase())).slice(0, 10)
            function start(p, folder) { path = p; now = folder; dirField.text = ""; open(); dirField.forceActiveFocus() }
            function go(f) { close(); if (path === win.path) win.flush(); vault.moveTo(path, f); toast.say(f === "" ? "Moved out of its folder" : "Moved to " + f) }
            onClosed: page.forceActiveFocus()
            UiField { id: dirField; width: parent.width; implicitHeight: 36; placeholderText: "Its name; a new one is made if there is none"; Keys.onReturnPressed: { if (where_.typed !== "") where_.go(vault.folders.find(f => f.toLowerCase() === where_.typed.toLowerCase()) || where_.typed) } }
            Column {
                width: parent.width
                Repeater {
                    model: where_.l
                    Rectangle {
                        id: place
                        required property string modelData
                        width: parent?.width ?? 0; height: 30; radius: 6; color: placeOver.containsMouse ? Ui.surface : "transparent"
                        Glyph { x: 10; anchors.verticalCenter: parent.verticalCenter; text: "\u{F024B}" }
                        Txt { x: 34; width: parent.width - 44; anchors.verticalCenter: parent.verticalCenter; text: place.modelData === "" ? "None: with the others" : place.modelData }
                        MouseArea { id: placeOver; anchors.fill: parent; hoverEnabled: true; onClicked: where_.go(place.modelData) }
                    }
                }
                Txt { visible: where_.typed !== "" && !vault.folders.some(f => f.toLowerCase() === where_.typed.toLowerCase()); height: 30; text: "Enter makes “" + where_.typed + "”"; color: Ui.subtext }
            }
        }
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
