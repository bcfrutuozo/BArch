pragma ComponentBehavior: Bound
// The window of BArch Monitor (src/monitor/main.cpp): the machine at the top, who uses it below
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

Window {
    id: win
    property string where: ""
    readonly property bool ready: page === 1 ? table.count > 0 && readings.count > 0 : page === 4 || page === 0 ? parts.done && readings.count > 0 : readings.count > 0          // something to see
    readonly property var m: readings.machine          // read once, by barch-sensors, for this and everything else
    readonly property var t: table.machine
    function past(key) { readings.machine; return readings.values(key, 90) }
    property string chosen: ""
    readonly property bool windows: Qt.platform.os === "windows"
    readonly property var row: { table.count; t; return chosen === "" ? null : table.at(chosen) }
    readonly property bool some: !!row && row.name !== undefined
    readonly property bool calm: !finder.activeFocus && !sensors.typing && !parts.typing && !sure.opened && !menu.opened
    readonly property bool free: calm && page === 1          // the keys of the list
    property int page: 0
    readonly property var pages: ["overview", "processes", "performance", "sensors", "hardware"]
    property string look: Keep.get("look", "power")          // the overview: where the power goes, or the case with its heat
    readonly property bool cased: parts.found.some(p => p.title === "Board" && p.about.includes("X870E GODLIKE"))          // the machine it is a drawing of
    function show(what) { look = what; Keep.set("look", what) }
    function go(to) { if (to === "case") { show(to); to = "overview" } const i = pages.indexOf(to); if (i >= 0) { page = i; Keep.set("tab", i) } else if (to) { page = 1; by(to) } }
    title: "BArch Monitor"
    width: 1280; height: 860
    minimumWidth: 720; minimumHeight: 460
    visible: true
    color: Ui.base

    function summon(to) { if (visibility === Window.Minimized || !visible) showNormal(); raise(); requestActivate(); go(to) }
    function by(what) { if (table.sort === what) table.down = !table.down; else table.sort = what; Keep.set("sort", table.sort) }
    Component.onCompleted: { table.flat = Keep.get("flat", false) === true; table.sort = ["cpu", "memory", "gpu", "disk", "net"].includes(where) ? where : Keep.get("sort", "cpu"); if (where === "case") { page = 0; show(where) } else page = pages.includes(where) ? pages.indexOf(where) : where !== "" ? 1 : Keep.get("tab", 0); list.forceActiveFocus() }

    Say { id: say_ }
    Board { id: readings; running: win.visible; onCrossed: (name, kind, value, limit) => Sys.notify(name + ": " + say_.value(kind, value), "It stays above " + say_.value(kind, limit) + ", the limit you set.", "BArch Monitor") }
    Table { id: table; running: win.page === 1 && win.visible && win.visibility !== Window.Minimized; held: rest.running }
    Timer { id: rest; interval: 2500 }          // the hand over the list: nothing changes place under it

    // ---- how things are said
    function pct(v) { return v >= 9.95 ? Math.round(v) + " %" : v >= 0.05 ? v.toFixed(1) + " %" : "" }
    function size(b) { return b >= 1048576 ? Sys.size(b) : b > 0 ? "< 1 MB" : "" }
    function rate(b) { return b >= 1024 ? Sys.size(b) + "/s" : "" }
    function heat(part, tint) { return part > 0.02 ? Ui.alpha(tint, Math.min(0.5, 0.06 + part * 0.6)) : "transparent" }
    function ago(s) { const d = Math.floor(s / 86400), h = Math.floor(s % 86400 / 3600), n = Math.floor(s % 3600 / 60); return d ? d + " d " + h + " h" : h ? h + " h " + n + " min" : n + " min" }

    // ---- what to do to one
    function act(what) {
        if (!some || row.kind === "kernel") return
        const key = chosen, name = row.name, many = row.count > 1
        const go = () => table.act(key, what, error => {
            const did = { end: "Asked “" + name + "” to close", kill: "Ended “" + name + "”", pause: "“" + name + "” is paused", go: "“" + name + "” goes on", nicer: "“" + name + "” gives way to the others now", normal: "“" + name + "” has its priority back" }
            toast.say(error || did[what], error !== "")
        })
        const hard = what === "kill"
        if ((what === "end" || hard || what === "pause") && (row.danger || hard || (many && what === "end")))
            sure.ask((what === "pause" ? "Pause “" : hard ? "Force “" : "Close “") + name + (hard ? "” to end?" : "”?"), [row.danger, hard ? "It gets no chance to save anything." : what === "pause" ? "It stops where it is until it is told to go on." : "", many ? "It has " + row.count + " processes." : ""].filter(t => t).join(" "), what === "pause" ? "Pause" : hard ? "End it now" : "Close it", go, row.danger && what !== "pause" ? "yes" : "")
        else go()
    }
    function menuFor(x, y) {
        const paused = row.state === "T"
        const l = [{ label: "Close", icon: "\u{F0156}", keys: "Del", run: () => win.act("end") }, { label: "Force it to end", icon: "\u{F068C}", keys: "Shift+Del", run: () => win.act("kill") }, { line: true },
            paused ? { label: "Go on", icon: "\u{F040A}", keys: "P", run: () => win.act("go") } : { label: "Pause", icon: "\u{F03E4}", keys: "P", run: () => win.act("pause") },
            row.nice > 0 ? { label: "Normal priority", icon: "\u{F04C5}", run: () => win.act("normal") } : { label: "Give way to the others", icon: "\u{F04C5}", run: () => win.act("nicer") }, { line: true }]
        const file = win.fact("Program")
        if (file) l.push({ label: "Show the program's file", icon: "\u{F0770}", run: () => Sys.show(file) })
        if (win.fact("Works in")) l.push({ label: "Open the folder it works in", icon: "\u{F0770}", run: () => Sys.show(win.fact("Works in")) })
        l.push({ label: "Copy its command", icon: "\u{F018F}", keys: "Ctrl+C", run: win.copy })
        menu.openAt(x, y, l)
    }
    function copy() { if (!some) return; Sys.copyText(fact("Command") || row.about || row.name); toast.say("Copied") }
    property var facts: []
    function fact(k) { const f = facts.find(f => f.k === k); return f ? f.v : "" }
    onChosenChanged: { facts = []; if (chosen !== "") table.details(chosen, l => win.facts = l) }
    function move(by) { const i = Math.max(0, Math.min(table.count - 1, table.indexOf(chosen) + by)); chosen = table.keyAt(i); list.positionViewAtIndex(i, ListView.Contain); rest.restart() }

    Shortcut { sequences: ["Ctrl+F", "/"]; enabled: win.calm; onActivated: if (win.page === 3) sensors.find(); else if (win.page === 4) parts.find(); else if (win.page === 1) { finder.forceActiveFocus(); finder.selectAll() } }
    Shortcut { sequences: ["Ctrl+Tab", "Ctrl+PgDown"]; onActivated: win.go(win.pages[(win.page + 1) % 5]) }
    Shortcut { sequences: ["Ctrl+Shift+Tab", "Ctrl+PgUp"]; onActivated: win.go(win.pages[(win.page + 4) % 5]) }
    Shortcut { sequences: ["Ctrl+A"]; enabled: win.page === 2; onActivated: charts.all() }
    Shortcut { sequences: ["Ctrl+T"]; enabled: win.page === 2; onActivated: charts.test() }
    Shortcut { sequences: ["Escape"]; enabled: win.calm && win.page !== 1; onActivated: win.close() }
    Instantiator { model: win.pages; delegate: Shortcut { required property string modelData; required property int index; sequences: ["Ctrl+" + (index + 1)]; onActivated: win.go(modelData) } }
    Shortcut { sequences: ["Delete"]; enabled: win.free; onActivated: win.act("end") }
    Shortcut { sequences: ["Shift+Delete"]; enabled: win.free; onActivated: win.act("kill") }
    Shortcut { sequences: ["P"]; enabled: win.free; onActivated: if (win.some) win.act(win.row.state === "T" ? "go" : "pause") }
    Shortcut { sequences: ["Ctrl+C"]; enabled: win.free; onActivated: win.copy() }
    Shortcut { sequences: ["Tab"]; enabled: win.free; onActivated: tabs.turn() }
    Shortcut { sequences: ["Escape"]; enabled: win.free; onActivated: if (table.filter !== "") finder.text = ""; else if (win.chosen !== "") win.chosen = ""; else win.close() }
    Instantiator { model: ["cpu", "memory", "gpu", "disk", "net"]; delegate: Shortcut { required property string modelData; required property int index; sequences: [String(index + 1)]; enabled: win.free; onActivated: win.by(modelData) } }

    Row {
        id: tabsBar
        x: 14; y: 12
        spacing: 6
        Repeater {
            model: [["Overview", "\u{F0379}"], ["Processes", "\u{F0279}"], ["Performance", "\u{F0128}"], ["Sensors", "\u{F050F}"], ["Hardware", "\u{F061A}"]]
            UiButton { required property var modelData; required property int index; icon: modelData[1]; label: modelData[0]; primary: win.page === index; tooltip: "Ctrl+" + (index + 1); onClicked: win.go(win.pages[index]) }
        }
    }
    Txt { anchors { right: looks.visible ? looks.left : parent.right; rightMargin: 16 } y: 18; visible: win.width > 760; font.pixelSize: 12; color: readings.hot > 0 ? Ui.red : Ui.subtext; text: readings.alone && !win.windows ? "barch-sensors is not running: this window reads by itself" : readings.log !== "" ? "recording" : readings.hot > 0 ? (readings.hot === 1 ? "one sensor is at its limit" : readings.hot + " sensors are at their limits") : "" }
    Row {
        id: looks
        visible: win.page === 0 && win.cased
        anchors { right: parent.right; rightMargin: 14 } y: 12; spacing: 6
        UiButton { icon: "\u{F0241}"; label: "Power"; primary: win.look !== "case"; tooltip: "Where the power goes"; onClicked: win.show("power") }
        UiButton { icon: "\u{F07C0}"; label: "Case"; primary: win.look === "case"; tooltip: "Each part where it is, its heat and the air"; onClicked: win.show("case") }
    }
    Case { visible: win.page === 0 && win.cased && win.look === "case"; live: visible && win.active; anchors { fill: parent; margins: 14; topMargin: 56 } board: readings; onHit: d => { charts.choose([d]); win.go("performance") } onMenuAsked: (l, x, y) => menu.openAt(x, y, l) }
    Overview { visible: win.page === 0 && !(win.cased && win.look === "case"); live: visible && win.active; anchors { fill: parent; margins: 14; topMargin: 56 } board: readings; say: say_; parts: parts.found; onHit: d => { charts.choose([d]); win.go("performance") } }
    Performance { id: charts; onTold: (t, bad) => toast.say(t, bad); visible: win.page === 2; anchors { fill: parent; margins: 14; topMargin: 56 } board: readings; say: say_ }
    Sensors { id: sensors; visible: win.page === 3; anchors { fill: parent; margins: 14; topMargin: 56 } board: readings; say: say_; onTold: (t, bad) => toast.say(t, bad); onMenuAsked: (l, x, y) => menu.openAt(x, y, l) }
    Parts { id: parts; visible: win.page === 4; anchors { fill: parent; margins: 14; topMargin: 56 } onTold: (t, bad) => toast.say(t, bad) }
    ColumnLayout {
        visible: win.page === 1
        anchors { fill: parent; margins: 14; topMargin: 56 }
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            uniformCellSizes: true
            Tile { Layout.fillWidth: true; label: "Processor"; big: Math.round(win.m.cpu || 0) + " %"; small: win.m.temp ? Math.round(win.m.temp) + " °C" : ""; tint: Ui.parts.cpu; full: 100; values: win.past("Processor/All of it/load"); on: table.sort === "cpu"; onHit: win.by("cpu") }
            Tile { Layout.fillWidth: true; label: "Memory"; big: Sys.size(win.m.memory || 0); small: "of " + Sys.size(win.m.memoryAll || 0); tint: Ui.parts.memory; full: win.m.memoryAll || 1; values: win.past("Memory/Used/data"); on: table.sort === "memory"; onHit: win.by("memory") }
            Tile { visible: !!win.m.gpuName; Layout.fillWidth: true; label: "Graphics"; big: Math.round(win.m.gpu || 0) + " %"; small: Math.round(win.m.gpuTemp || 0) + " °C  " + Math.round(win.m.watts || 0) + " W"; tint: Ui.parts.gpu; full: 100; values: win.past((win.m.gpuName || "") + "/Core/load"); on: table.sort === "gpu"; onHit: win.by("gpu") }
            Tile { Layout.fillWidth: true; label: "Disks"; big: Sys.size((win.m.read || 0) + (win.m.write || 0)) + "/s"; small: ""; tint: Ui.parts.disk; full: 0; values: readings.flows.read || []; second: readings.flows.write || []; on: table.sort === "disk"; onHit: win.by("disk") }
            Tile { Layout.fillWidth: true; label: "Network"; big: Sys.size((win.m.download || 0) + (win.m.upload || 0)) + "/s"; small: ""; tint: Ui.parts.net; full: 0; values: readings.flows.download || []; second: readings.flows.upload || []; on: table.sort === "net"; onHit: win.by("net") }
        }
        Row {          // each thread of the processor
            id: cores
            Layout.fillWidth: true
            Layout.preferredHeight: 26
            readonly property var l: win.m.cores || []
            spacing: 3
            Repeater {
                model: cores.l.length
                Rectangle {
                    id: core
                    required property int index
                    readonly property real v: (cores.l[index] || 0) / 100
                    width: (cores.width - (cores.l.length - 1) * cores.spacing) / cores.l.length; height: 26; radius: 3
                    color: Ui.alpha(Ui.text, 0.06)
                    Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: Math.max(1, parent.height * core.v); radius: 3; color: Ui.parts.cpu; opacity: 0.35 + core.v * 0.65 }
                    MouseArea { id: coreOver; anchors.fill: parent; hoverEnabled: true }
                    Tip { text: "Thread " + core.index + ": " + Math.round(core.v * 100) + " %"; when: coreOver.containsMouse }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Row {
                id: tabs
                function turn() { table.flat = !table.flat; Keep.set("flat", table.flat); list.positionViewAtBeginning() }
                spacing: 6
                UiButton { label: "Programs"; primary: !table.flat; onClicked: if (table.flat) tabs.turn() }
                UiButton { label: "Processes"; primary: table.flat; onClicked: if (!table.flat) tabs.turn() }
            }
            UiField { id: finder; Layout.preferredWidth: 260; implicitHeight: 32; placeholderText: "Name, command or number (Ctrl+F)"; onTextChanged: table.filter = text; Keys.onEscapePressed: { text = ""; list.forceActiveFocus() } Keys.onReturnPressed: { list.forceActiveFocus(); win.move(0) } Keys.onDownPressed: { list.forceActiveFocus(); win.move(0) } }
            Item { Layout.fillWidth: true }
            Txt { color: Ui.subtext; font.pixelSize: 12; text: (win.t.processes || 0) + " processes, " + (win.t.threads || 0) + " threads" + (win.t.load >= 0 ? "  ·  load " + win.t.load.toFixed(2) : "") + (win.m.swap > 1e8 ? "  ·  swap " + Sys.size(win.m.swap) : "") + "  ·  on for " + win.ago(win.t.up || 0) }
        }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: 12
            Panel {
                Layout.fillWidth: true; Layout.fillHeight: true
                readonly property int col: width > 900 ? 92 : 80
                readonly property int last: width > 860 ? 96 : 0          // the little chart of each row
                id: sheet
                component Head: Item {
                    id: head
                    property string of
                    property string label
                    property string hint
                    width: sheet.col; height: 32
                    Txt { anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } text: (table.sort === head.of ? (table.down ? "\u25BE " : "\u25B4 ") : "") + head.label; color: table.sort === head.of ? Ui.accent : Ui.subtext; font.pixelSize: 12; font.bold: table.sort === head.of }
                    MouseArea { id: headOver; anchors.fill: parent; hoverEnabled: true; onClicked: win.by(head.of) }
                    Tip { text: head.hint; when: headOver.containsMouse && head.hint !== "" }
                }
                Item {
                    id: heads
                    width: parent.width; height: 32
                    Txt { x: 40; anchors.verticalCenter: parent.verticalCenter; text: (table.sort === "name" ? (table.down ? "\u25B4 " : "\u25BE ") : "") + "Name"; color: table.sort === "name" ? Ui.accent : Ui.subtext; font.pixelSize: 12; MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: win.by("name") } }
                    Row {
                        anchors.right: parent.right; anchors.rightMargin: 8
                        Head { of: "cpu"; label: "Processor"; hint: "100 % is one thread of the " + (win.m.cores || []).length + ", whole" }
                        Head { of: "memory"; label: "Memory"; hint: "Its own: what it shares with others is not counted" }
                        Head { visible: !!win.m.gpuName; of: "gpu"; label: "Graphics"; hint: "Of the graphics card; the memory it holds there is at the side" }
                        Head { of: "disk"; label: "Disk"; hint: win.windows ? "Everything it reads and writes: files, what is already in memory, and what it tells other programs" : "Read and written; root's programs do not tell" }
                        Head { of: "net"; label: "Network"; hint: win.windows ? "Sent and received, without what stays in this machine. barch-lightsd listens to it: with it off, nothing is here" : "Over TCP: video calls and some of the browser's traffic (UDP) are only in the total above" }
                    }
                    Line { anchors.bottom: parent.bottom; width: parent.width }
                }
                ListView {
                    id: list
                    anchors { fill: parent; margins: 1; topMargin: 33 }
                    clip: true
                    focus: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: table
                    reuseItems: true
                    ScrollBar.vertical: Bar {}
                    Keys.onDownPressed: win.move(1)
                    Keys.onUpPressed: win.move(-1)
                    Keys.onPressed: e => { if (e.key === Qt.Key_PageDown) win.move(15); else if (e.key === Qt.Key_PageUp) win.move(-15); else if (e.key === Qt.Key_Home) win.move(-1e6); else if (e.key === Qt.Key_End) win.move(1e6); else return; e.accepted = true }
                    Keys.onReturnPressed: table.toggle(win.chosen)
                    Keys.onRightPressed: if (win.some && !win.row.open) table.toggle(win.chosen)
                    Keys.onLeftPressed: if (win.some && win.row.open) table.toggle(win.chosen)
                    HoverHandler { onPointChanged: rest.restart() }
                    delegate: Rectangle {
                        id: line
                        required property var row
                        required property string key
                        required property int index
                        width: ListView.view.width; height: 34
                        color: win.chosen === key ? Ui.surface : over.containsMouse ? Ui.faint : "transparent"
                        // short in the list, whole here: to see what it was really started with
                        Tip { text: line.row.command && line.row.command !== line.row.name ? line.row.command : ""; when: over.containsMouse && over.mouseX < numbers.x }
                        MouseArea {
                            id: over
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: e => { list.forceActiveFocus(); win.chosen = line.key; if (e.button === Qt.RightButton) { const p = mapToItem(root, e.x, e.y); win.menuFor(p.x, p.y) } }
                            onDoubleClicked: table.toggle(line.key)
                        }
                        Glyph { x: 6; anchors.verticalCenter: parent.verticalCenter; visible: line.row.count > 1; text: line.row.open ? "\u{F0140}" : "\u{F0142}"; font.pixelSize: 16; MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: table.toggle(line.key) } }
                        Item {
                            id: face
                            x: 26 + line.row.depth * 26; width: 22; height: 22; anchors.verticalCenter: parent.verticalCenter
                            Image { id: pic; anchors.fill: parent; sourceSize: Qt.size(44, 44); source: !line.row.icon ? "" : line.row.icon.startsWith("image:") ? line.row.icon : "file://" + line.row.icon }
                            Glyph { anchors.centerIn: parent; visible: pic.status !== Image.Ready && line.row.depth === 0; font.pixelSize: 17; text: line.row.kind === "app" ? "\u{F08C6}" : line.row.kind === "kernel" ? (win.windows ? "\u{F05B3}" : "\u{F033D}") : "\u{F0493}" }
                        }
                        Txt { id: name; anchors.verticalCenter: parent.verticalCenter; x: face.x + 30; width: Math.min(implicitWidth, numbers.x - x - 8 - sheet.last); text: line.row.name; opacity: line.row.state === "T" ? 0.5 : 1 }
                        Txt { anchors.verticalCenter: parent.verticalCenter; x: name.x + name.width + 10; width: Math.max(0, numbers.x - x - 8 - sheet.last); color: Ui.subtext; font.pixelSize: 11; text: (line.row.state === "T" ? "paused  " : line.row.state === "Z" ? "ended, its parent has not noticed  " : "") + (line.row.count > 1 ? line.row.count + "  " : line.row.depth || table.flat ? line.row.pid + "  " : "") + line.row.about }
                        Spark {          // its last minute and a half, of what the list is sorted by
                            visible: sheet.last > 0
                            x: numbers.x - width - 6; y: 7; width: sheet.last - 14; height: 20; slots: 60
                            readonly property string what: ["memory", "gpu", "disk", "net"].includes(table.sort) ? table.sort : "cpu"
                            color: Ui.parts[what]
                            full: ({ cpu: 25, gpu: 25, disk: 1e6, net: 1e6, memory: 1 })[what]          // what is nothing stays flat; more than this fills it
                            readonly property var seen: { win.t; return table.history(line.key)[what] || [] }
                            values: { const most = Math.max(full, ...seen); return seen.map(v => v / most * full) }
                        }
                        Row {
                            id: numbers
                            anchors { right: parent.right; rightMargin: 8 }
                            height: parent.height
                            component Cell: Rectangle {
                                id: cell
                                property string text
                                property real part: 0
                                property color tint: Ui.accent
                                width: sheet.col; height: 34
                                color: win.heat(part, tint)
                                Txt { anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } text: cell.text; font.pixelSize: 12 }
                            }
                            Cell { text: win.pct(line.row.cpu); part: line.row.cpu / 400; tint: Ui.parts.cpu }
                            Cell { text: win.size(line.row.memory); part: line.row.memory / (win.m.memoryAll || 1) * 4; tint: Ui.parts.memory }
                            Cell { visible: !!win.m.gpuName; text: win.pct(line.row.gpu); part: line.row.gpu / 100; tint: Ui.parts.gpu }
                            Cell { text: win.rate(line.row.read + line.row.write); part: (line.row.read + line.row.write) / 2e8; tint: Ui.parts.disk }
                            Cell { text: win.rate(line.row.down + line.row.up); part: (line.row.down + line.row.up) / 5e7; tint: Ui.parts.net }
                        }
                    }
                    Txt { anchors.centerIn: parent; visible: list.count === 0 && table.filter !== ""; text: "Nothing with that name is running"; color: Ui.subtext }
                }
            }
            Panel {          // the chosen one
                visible: win.some
                Layout.preferredWidth: 290; Layout.fillHeight: true
                Flickable {
                    anchors { fill: parent; margins: 16; bottomMargin: 60 }
                    contentHeight: side.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: Bar {}
                    Column {
                        id: side
                        width: parent.width
                        spacing: 9
                        readonly property var past: { win.t; return table.history(win.chosen) }
                        Txt { width: parent.width; text: win.some ? win.row.name : ""; font.pixelSize: 16; font.bold: true }
                        component Bit: Column {
                            id: bit
                            property string label
                            property string big
                            property alias values: line_.values
                            property alias tint: line_.color
                            width: side.width
                            Row { spacing: 8; Txt { text: bit.label; color: Ui.subtext; font.pixelSize: 11 } Txt { text: bit.big; font.pixelSize: 11 } }
                            Spark { id: line_; width: parent.width; height: 34; full: 0; slots: 60 }
                        }
                        Bit { label: "Processor"; big: win.some ? win.pct(win.row.cpu) || "0 %" : ""; tint: Ui.parts.cpu; values: side.past.cpu || [] }
                        Bit { label: "Memory"; big: win.some ? win.size(win.row.memory) : ""; tint: Ui.parts.memory; values: side.past.memory || [] }
                        Bit { visible: win.some && (win.row.vram > 0 || win.row.gpu > 0); label: "Graphics"; big: win.some ? (win.pct(win.row.gpu) || "0 %") + ", holds " + Sys.size(win.row.vram) : ""; tint: Ui.parts.gpu; values: side.past.gpu || [] }
                        Txt { visible: win.some && win.row.read + win.row.write >= 1024; font.pixelSize: 12; text: win.some ? "Reads " + (win.rate(win.row.read) || "0") + ", writes " + (win.rate(win.row.write) || "0") : "" }
                        Txt { visible: win.some && win.row.down + win.row.up >= 1024; font.pixelSize: 12; text: win.some ? "Receives " + (win.rate(win.row.down) || "0") + ", sends " + (win.rate(win.row.up) || "0") : "" }
                        Repeater {
                            model: win.facts
                            Column {
                                id: f
                                required property var modelData
                                width: side.width
                                Txt { text: f.modelData.k; color: Ui.subtext; font.pixelSize: 11 }
                                Txt { width: parent.width; text: f.modelData.v; wrapMode: Text.WrapAnywhere; elide: Text.ElideRight; maximumLineCount: 6; font.pixelSize: 12 }
                            }
                        }
                    }
                }
                Row {
                    anchors { left: parent.left; bottom: parent.bottom; margins: 14 }
                    spacing: 8
                    UiButton { label: "Close"; danger: true; tooltip: win.windows ? "Asks its windows to close, it may save first (Del)" : "Asks it to end, it may save first (Del)"; enabledBtn: win.some && win.row.kind !== "kernel"; onClicked: win.act("end") }
                    UiButton { label: win.some && win.row.state === "T" ? "Go on" : "Pause"; enabledBtn: win.some && win.row.kind !== "kernel"; onClicked: win.act(win.row.state === "T" ? "go" : "pause") }
                    UiButton { id: others; label: "More"; enabledBtn: win.some && win.row.kind !== "kernel"; onClicked: { const p = others.mapToItem(root, 0, -210); win.menuFor(p.x, p.y) } }
                }
            }
        }
    }
    Item {
        id: root
        anchors.fill: parent
        Pop { id: menu; onClosed: Qt.callLater(() => { if (!sure.opened) list.forceActiveFocus() }) }
        Sure { id: sure; onClosed: list.forceActiveFocus() }
        Toast { id: toast }
    }
}
