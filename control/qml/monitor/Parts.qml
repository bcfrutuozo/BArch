pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

// what the machine is made of
Item {
    id: page
    property int at: 0          // 0 is all of them, one below the other
    readonly property var list: [{ title: "Everything", about: parts.parts.length + " parts", icon: "\u{F0279}", rows: [] }].concat(parts.parts)
    property alias filter: finder.text
    readonly property bool typing: finder.activeFocus
    signal told(string text, bool bad)
    function find() { finder.forceActiveFocus(); finder.selectAll() }
    Component.onCompleted: parts.look()          // the overview takes the names from here
    readonly property var found: parts.parts
    readonly property bool done: !parts.busy && parts.parts.length > 0
    Hardware { id: parts }
    readonly property var rows: {
        const words = finder.text.toLowerCase().split(" ").filter(w => w)
        if (!words.length && at > 0) return page.list[at] ? page.list[at].rows : []
        const l = []
        for (const p of parts.parts) {
            let under = "", said = ""          // the disk or the stick a row is of
            for (const r of p.rows) {
                if (r.head) { under = r.k; continue }
                if (!words.every(w => (p.title + " " + under + " " + r.k + " " + r.v).toLowerCase().includes(w))) continue
                const head = under ? p.title + ": " + under : p.title
                if (head !== said) l.push({ k: head, v: "", head: true })
                said = head
                l.push(r)
            }
        }
        return l
    }
    signal jump(string id)          // to its card
    property string open: ""          // the card with all it has to say
    // ---- how a part is told
    function inkOf(title) { return Ui.parts[({ Processor: "cpu", Memory: "memory", "Graphics card": "gpu", Screens: "gpu", Disks: "disk", Network: "net", Sound: "net" })[title] || "board"] }
    // a part's own rows, before what it has many of
    function ownOf(p) { const i = p.rows.findIndex(r => r.head); return i < 0 ? p.rows : p.rows.slice(0, i) }
    function itemsOf(p) {
        const l = []
        p.rows.forEach((r, i) => { if (r.head) l.push({ id: p.title + i, title: p.title, name: r.k, picture: r.picture || "", vendor: r.vendor || "", maker: r.maker || (r.vendor || "").split(" ")[0], glyph: r.glyph || "", group: r.group || "", rows: [] }); else if (l.length) l[l.length - 1].rows.push(r) })
        return l
    }
    function groupsOf(p) {
        const l = []
        for (const o of itemsOf(p)) { let g = l.find(g => g.name === o.group); if (!g) { g = { name: o.group, items: [] }; l.push(g) } g.items.push(o) }
        return l
    }
    // what is worth being seen first, of each kind of part
    readonly property var firsts: ({ System: ["Kernel", "Desktop", "Secure Boot", "TPM"], Processor: ["Cores and threads", "Clock", "Design", "Known flaws"], Memory: ["Runs at", "Size", "Running at", "Slots", "EXPO 1", "Made by"], Board: ["BIOS", "Chipset", "Socket", "Revision"],
        "Graphics card": ["CUDA cores", "Memory bandwidth", "Power limit", "Link", "Driver"], Screens: ["Panel", "Now", "HDR", "Colors"], Disks: ["Health", "Written", "On for", "Temperature", "Link", "Is"], Network: ["Speed", "Is", "Driver", "Firmware"], Sound: ["Connected by", "Chips"], USB: ["Speed", "Port", "May take"], PCIe: ["Link", "Driver", "At"] })
    function mainOf(p) {          // of a part, or of one thing it has
        const rows = p.name === undefined ? ownOf(p) : p.rows
        return (firsts[p.title] || []).map(k => rows.find(r => r.k === k)).filter(r => r).slice(0, 4)
    }
    function gistOf(p) {          // four lines of it: its own, or the names of what it has
        const own = mainOf(p), many = itemsOf(p)
        return own.concat(many.slice(0, 4 - own.length - (many.length > 4 - own.length ? 1 : 0)).map(o => ({ k: tidy(o.name), v: (mainOf(o)[0] || { v: "" }).v }))).concat(many.length > 4 - own.length ? [{ k: "and " + (many.length - 3 + own.length) + " more", v: "" }] : [])
    }
    // its maker said once, and without its company
    function tidy(name, maker) {          // maker: its logo is beside it, and says it already
        const plain = name.replace(/Micro-Star International( Co\., Ltd\.?)?/, "MSI").replace(/,? (Inc|Co|Ltd|Corp|LLC)\.?(?=[ ,]|$)/g, "").replace(/\s+/g, " ").trim()
        const w = (maker && plain.toLowerCase().startsWith(maker.toLowerCase() + " ") ? plain.slice(maker.length + 1) : plain).split(" ")
        return w.filter((x, i) => i !== 0 || w.length < 2 || !w.slice(1).some(y => y.toLowerCase() === x.toLowerCase())).join(" ")
    }
    function save() { Sys.pick({ kind: "save", title: "Save the report", folder: Sys.home() + "/Documents", name: "This machine.md" }, p => { if (p.length) { const ok = parts.save(p[0]); page.told(ok ? "Saved" : "It could not be written", !ok) } }) }

    RowLayout {
        anchors.fill: parent
        spacing: 12
        ListView {
            Layout.preferredWidth: page.width > 1100 ? 250 : 210; Layout.fillHeight: true
            clip: true; spacing: 4
            boundsBehavior: Flickable.StopAtBounds
            model: parts.parts.length ? page.list : []
            delegate: Rectangle {
                id: item
                required property var modelData
                required property int index
                readonly property int bad: modelData.rows.filter(r => r.bad).length
                width: ListView.view.width; height: 50; radius: Ui.radius
                color: page.at === index && finder.text === "" ? Ui.surface : over.containsMouse ? Ui.faint : "transparent"
                Rectangle { x: 8; anchors.verticalCenter: parent.verticalCenter; width: 32; height: 32; radius: 8; color: item.index ? Ui.alpha(page.inkOf(item.modelData.title), 0.14) : "transparent"; Glyph { anchors.centerIn: parent; font.pixelSize: 18; text: item.modelData.icon; color: item.index ? page.inkOf(item.modelData.title) : Ui.subtext } }
                Txt { x: 50; y: 7; text: item.modelData.title }
                Txt { x: 50; y: 26; width: parent.width - 84; text: item.modelData.about; color: Ui.subtext; font.pixelSize: 11 }
                Glyph { visible: item.bad > 0; anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } text: "\u{F0026}"; color: Ui.yellow }
                MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: { page.at = item.index; finder.text = "" } }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: 10
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                UiField { id: finder; Layout.fillWidth: true; Layout.maximumWidth: 320; implicitHeight: 32; placeholderText: "Find in all of it (Ctrl+F)"; Keys.onEscapePressed: { text = ""; page.forceActiveFocus() } }
                Item { Layout.fillWidth: true }
                UiButton { icon: "\u{F0450}"; label: "Read again"; enabledBtn: !parts.busy; onClicked: parts.look() }
                UiButton { icon: "\u{F018F}"; label: "Copy"; tooltip: "The whole report, as text; no serial number nor address is in it"; enabledBtn: parts.parts.length > 0; onClicked: { Sys.copyText(parts.text()); page.told("Copied", false) } }
                UiButton { icon: "\u{F0193}"; label: "Save…"; enabledBtn: parts.parts.length > 0; onClicked: page.save() }
            }
            Flickable {          // drawn: all the parts, or one of them
                id: drawn
                visible: finder.text === "" && page.list.length > 1
                Layout.fillWidth: true; Layout.fillHeight: true
                contentHeight: body.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: Bar {}
                Connections { target: page; function onAtChanged() { drawn.contentY = 0; page.open = "" } }
                Column {
                    id: body
                    width: drawn.width - 8
                    spacing: 12
                    // ---- everything: a card each
                    Grid {
                        id: all
                        visible: page.at === 0
                        width: parent.width
                        columns: Math.max(1, Math.floor(width / 300)); spacing: 12
                        Repeater {
                            model: page.at === 0 ? parts.parts : []
                            Panel {
                                id: one
                                required property var modelData
                                required property int index
                                readonly property color ink: page.inkOf(modelData.title)
                                width: (all.width - (all.columns - 1) * all.spacing) / all.columns; height: 172
                                warm: oneOver.containsMouse
                                Rectangle { x: 16; y: 16; width: 40; height: 40; radius: 10; color: Ui.alpha(one.ink, 0.14); Glyph { anchors.centerIn: parent; text: one.modelData.icon; color: one.ink; font.pixelSize: 22 } }
                                Txt { x: 68; y: 15; width: parent.width - 80 - (onePlate.visible ? 100 : 0); text: one.modelData.title; color: Ui.subtext; font.pixelSize: 12 }
                                Txt { x: 68; y: 33; width: parent.width - 80 - (onePlate.visible ? 100 : 0); text: one.modelData.about; font.bold: true; font.pixelSize: 14 }
                                Plate { id: onePlate; anchors { right: parent.right; top: parent.top; margins: 16 } picture: one.modelData.picture || "" }
                                Column {
                                    x: 16; y: 72; width: parent.width - 32; spacing: 6
                                    Repeater { model: page.gistOf(one.modelData); Item { id: fact; required property var modelData; width: one.width - 32; height: 17; Txt { id: what; text: fact.modelData.k; color: Ui.subtext; font.pixelSize: 12; width: Math.min(implicitWidth, parent.width * 0.55) } Txt { anchors { right: parent.right; left: what.right; leftMargin: 10 } horizontalAlignment: Text.AlignRight; text: fact.modelData.v; font.pixelSize: 12 } } }
                                }
                                MouseArea { id: oneOver; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.at = one.index + 1 }
                            }
                        }
                    }
                    // ---- one part: its name, its maker, and what matters of it
                    Panel {
                        id: whole
                        readonly property var part: page.at > 0 ? page.list[page.at] || null : null
                        readonly property color ink: page.inkOf(part ? part.title : "")
                        readonly property var main: part ? page.mainOf(part) : []
                        visible: part !== null
                        width: parent.width; height: heads.y + (heads.visible ? heads.height + 18 : 0)
                        Rectangle { id: sign; x: 18; y: 18; width: 60; height: 60; radius: 14; color: Ui.alpha(whole.ink, 0.14); Glyph { anchors.centerIn: parent; text: whole.part ? whole.part.icon : ""; color: whole.ink; font.pixelSize: 34 } }
                        Txt { x: 94; y: 20; text: whole.part ? whole.part.title : ""; color: Ui.subtext }
                        Txt { x: 94; y: 40; width: parent.width - 110 - (big.visible ? big.width + 16 : 0); text: whole.part ? whole.part.about : ""; font.bold: true; font.pixelSize: 22 }
                        Plate { id: big; anchors { right: parent.right; top: parent.top; margins: 18 } width: 150; height: 60; picture: whole.part ? whole.part.picture || "" : "" }
                        Row {
                            id: heads
                            visible: whole.main.length > 0
                            x: 18; y: 96; width: parent.width - 36; spacing: 10
                            Repeater {
                                model: whole.main
                                Rectangle {
                                    id: fact2
                                    required property var modelData
                                    width: (heads.width - (whole.main.length - 1) * 10) / whole.main.length; height: 62; radius: Ui.radius; color: Ui.sunken
                                    Txt { x: 12; y: 9; width: parent.width - 24; text: fact2.modelData.k; color: Ui.subtext; font.pixelSize: 11 }
                                    Txt { x: 12; y: 28; width: parent.width - 24; text: fact2.modelData.v; font.bold: true; font.pixelSize: 15; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 11 }
                                }
                            }
                        }
                    }
                    Panel {          // the processor, by its chiplets and their caches
                        id: chips
                        readonly property var l: whole.part ? whole.part.rows.filter(r => /^Chiplet \d/.test(r.k)).map(r => ({ name: r.k, l3: (/(\d+) MB/.exec(r.v) || ["", "0"])[1], cache: r.v.includes("V-Cache") })) : []
                        readonly property real most: Math.max(1, ...l.map(c => Number(c.l3)))
                        readonly property int cores: { const r = whole.part ? whole.part.rows.find(r => r.k === "Cores and threads") : null; const m = r ? /(\d+) cores/.exec(r.v) : null; return m ? Number(m[1]) / Math.max(1, l.length) : 0 }
                        readonly property string l2: { const r = whole.part ? whole.part.rows.find(r => r.k.startsWith("L2 cache")) : null; return r ? r.v.split(",")[0] : "" }
                        visible: l.length > 0
                        width: parent.width; height: 210
                        Txt { x: 18; y: 14; text: "Its chiplets: the cores, each with its L2, and the L3 they share"; color: Ui.subtext; font.pixelSize: 12 }
                        Row {
                            id: chipRow
                            x: 18; y: 42; width: parent.width - 36; spacing: 14
                            Repeater {
                                model: chips.l
                                Rectangle {
                                    id: chip
                                    required property var modelData
                                    width: (chipRow.width - (chips.l.length - 1) * 14) / chips.l.length; height: 150; radius: Ui.radius; color: Ui.sunken; border.width: 1; border.color: Ui.alpha(Ui.parts.cpu, 0.4)
                                    Txt { x: 12; y: 8; text: chip.modelData.name; font.pixelSize: 12; font.bold: true }
                                    Row { id: coreRow; x: 12; y: 32; spacing: 5; Repeater { model: chips.cores; Rectangle { required property int index; width: (chip.width - 24 - (chips.cores - 1) * 5) / chips.cores; height: 54; radius: 4; color: Ui.alpha(Ui.parts.cpu, 0.16); Txt { anchors.horizontalCenter: parent.horizontalCenter; y: 6; text: "core"; font.pixelSize: 10; color: Ui.subtext; visible: parent.width > 34 } Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 3 } height: 20; radius: 3; color: Ui.alpha(Ui.parts.cpu, 0.35); Txt { anchors.centerIn: parent; text: chips.l2; font.pixelSize: 10; visible: parent.width > 30 } } } } }
                                    Rectangle { x: 12; y: 96; height: 40; radius: 4; width: (chip.width - 24) * Number(chip.modelData.l3) / chips.most; color: Ui.parts.cpu; opacity: Ui.dark ? 0.8 : 0.85 }
                                    Txt { x: 22; y: 96; height: 40; text: chip.modelData.l3 + " MB of L3" + (chip.modelData.cache ? ", 3D V-Cache" : ""); font.pixelSize: 12; font.bold: true; color: Ui.dark ? Ui.crust : "white" }
                                }
                            }
                        }
                    }
                    Panel {          // the memory's slots, as they are on the board
                        id: slots
                        readonly property int many: { const r = whole.part && whole.part.title === "Memory" ? whole.part.rows.find(r => r.k === "Slots") : null; return r ? parseInt(r.v) || 0 : 0 }
                        readonly property var sticks: many ? page.itemsOf(whole.part) : []
                        // DIMMA2 is the second of the first channel; without such a name, in the order they came
                        function stickAt(i) { return sticks.find((s, k) => { const m = /DIMM_?([A-D])(\d)/i.exec(s.name); return (m ? (m[1].toUpperCase().charCodeAt(0) - 65) * (many / 2) + Number(m[2]) - 1 : k) === i }) }
                        visible: many > 0
                        width: parent.width; height: 32 + many * 34 + 8
                        Repeater {
                            model: slots.many
                            Item {
                                id: slot
                                required property int index
                                readonly property var stick: slots.stickAt(index)
                                x: 18; y: 20 + index * 34; width: slots.width - 36; height: 26
                                Rectangle { anchors.fill: parent; radius: 4; color: Ui.sunken; border.width: 1; border.color: slot.stick ? Ui.alpha(Ui.parts.memory, 0.6) : Ui.surface }
                                Rectangle { visible: !!slot.stick; anchors { fill: parent; margins: 3 } radius: 3; color: Ui.alpha(Ui.parts.memory, 0.22) }
                                Row { visible: !!slot.stick; anchors.verticalCenter: parent.verticalCenter; anchors.right: parent.right; anchors.rightMargin: 14; spacing: 9; Repeater { model: 8; Rectangle { width: 22; height: 14; radius: 2; color: Ui.alpha(Ui.text, 0.6) } } }
                                Txt { x: 14; height: parent.height; font.pixelSize: 12; text: slot.stick ? slot.stick.name : "Slot " + (slot.index + 1) + ", empty"; color: slot.stick ? Ui.text : Ui.subtext }
                            }
                        }
                    }
                    Wires {          // USB: what hangs from what
                        id: usb
                        readonly property var items: whole.part && whole.part.wires ? page.itemsOf(whole.part) : []
                        function cardOf(port) { return items.find(o => o.rows.some(r => r.k === "Port" && r.v === port)) }
                        width: parent.width
                        wires: whole.part ? whole.part.wires || [] : []
                        tell: (name, maker) => page.tidy(name, maker)
                        logoOf: port => { const o = cardOf(port); return o ? o.picture : "" }
                        onChosen: port => { const o = cardOf(port); if (o) { page.open = o.id; page.jump(o.id) } }
                    }
                    // ---- what it has many of: a card each, by where they hang
                    Repeater {
                        model: whole.part ? page.groupsOf(whole.part) : []
                        Column {
                            id: group
                            required property var modelData
                            readonly property int lines: Math.max(1, ...modelData.items.map(o => page.mainOf(o).length))
                            width: body.width
                            spacing: 8
                            Row { visible: group.modelData.name !== ""; spacing: 8; Glyph { text: group.modelData.name.startsWith("Behind") ? "\u{F0553}" : "\u{F0697}"; font.pixelSize: 15 } Txt { text: group.modelData.name; font.bold: true } Txt { text: String(group.modelData.items.length); color: Ui.subtext } }
                            Flow {
                                id: cards
                                width: parent.width; spacing: 10
                                readonly property int columns: Math.max(1, Math.min(whole.part && page.itemsOf(whole.part).length > 2 ? 3 : 2, Math.floor(width / 290)))
                                Repeater {
                                    model: group.modelData.items
                                    Panel {
                                        id: card
                                        required property var modelData
                                        readonly property bool open: page.open === modelData.id
                                        readonly property var short: page.mainOf(modelData)
                                        readonly property var rest: modelData.rows.filter(r => !short.some(s => s.k === r.k) && r.k !== "Kind")
                                        readonly property string bad: { const r = modelData.rows.find(r => r.bad); return r ? r.bad : "" }
                                        width: open ? cards.width : (cards.width - (cards.columns - 1) * 10) / cards.columns
                                        height: open ? details.y + details.height + 16 : 66 + group.lines * 20 + 12
                                        Behavior on height { NumberAnimation { duration: Ui.quick; easing.type: Easing.OutCubic } }
                                        clip: true
                                        Connections { target: page; function onJump(id) { if (id === card.modelData.id) late.start() } }
                                        Timer { id: late; interval: Ui.quick + 40; onTriggered: drawn.contentY = Math.max(0, Math.min(card.mapToItem(body, 0, 0).y - 20, drawn.contentHeight - drawn.height)) }
                                        warm: cardOver.containsMouse
                                        MouseArea { id: cardOver; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.open = card.open ? "" : card.modelData.id }
                                        Rectangle { x: 14; y: 14; width: 38; height: 38; radius: 10; color: Ui.alpha(whole.ink, 0.14); Glyph { anchors.centerIn: parent; text: card.modelData.glyph || whole.part?.icon || ""; color: whole.ink; font.pixelSize: 21 } }
                                        Txt { x: 62; y: 13; width: card.width - 74 - (mark.visible ? mark.width + 10 : 0); text: page.tidy(card.modelData.name, mark.visible ? card.modelData.vendor || card.modelData.maker : ""); font.bold: true; font.pixelSize: 13 }
                                        Row {
                                            x: 62; y: 33; spacing: 8
                                            Txt { text: { const r = card.modelData.rows.find(r => r.k === "Kind"); return r ? r.v : "" } visible: text !== ""; width: Math.min(implicitWidth, card.width - 74 - (mark.visible ? mark.width + 10 : 0)); color: Ui.subtext; font.pixelSize: 12 }
                                            Glyph { visible: card.bad !== ""; text: "\u{F0026}"; color: Ui.yellow; font.pixelSize: 14 }
                                        }
                                        Plate { id: mark; anchors { right: parent.right; top: parent.top; margins: 14 } width: 78; height: 30; picture: card.modelData.picture || ""; maker: card.modelData.maker }
                                        Tip { text: card.bad; when: cardOver.containsMouse && card.bad !== "" }
                                        component Said: Item {
                                            id: said
                                            property var fact: ({ k: "", v: "", bad: "" })
                                            height: 20
                                            Txt { id: saidWhat; height: 20; text: said.fact.k; color: Ui.subtext; font.pixelSize: 12; width: Math.min(implicitWidth, said.width * 0.5) }
                                            Lanes { visible: said.fact.k === "Link" && now.n > 0; link: said.fact.v; tint: whole.ink; x: saidWhat.width + 10; anchors.verticalCenter: parent.verticalCenter }
                                            Txt { height: 20; anchors { right: parent.right; left: saidWhat.right; leftMargin: 10 } horizontalAlignment: Text.AlignRight; text: said.fact.k === "Link" ? said.fact.v.replace(/( of|, up to) PCIe /, " of ").replace("PCIe ", "") : said.fact.v; font.pixelSize: 12; color: said.fact.bad ? Ui.yellow : Ui.text }
                                        }
                                        Column { x: 14; y: 62; width: card.open ? Math.min(420, card.width - 28) : card.width - 28; Repeater { model: card.short; Said { required property var modelData; fact: modelData; width: card.open ? Math.min(420, card.width - 28) : card.width - 28 } } }
                                        Grid {
                                            id: details
                                            visible: card.open
                                            x: 14; y: 62 + card.short.length * 20 + 10; width: card.width - 28
                                            columns: width > 640 ? 2 : 1; columnSpacing: 28
                                            Repeater { model: card.open ? card.rest : []; Said { required property var modelData; fact: modelData; width: (details.width - (details.columns - 1) * 28) / details.columns } }
                                        }
                                    }
                                }
                            }
                        }
                    }
                    Panel {          // the rest it says of itself
                        id: tail
                        readonly property var l: whole.part ? page.ownOf(whole.part).filter(r => !whole.main.some(m => m.k === r.k)) : []
                        visible: l.length > 0
                        width: parent.width; height: tailGrid.height + 32
                        Column {
                            id: tailGrid
                            x: 18; y: 16; width: parent.width - 36
                            Repeater {
                                model: tail.l
                                Item {
                                    id: line
                                    required property var modelData
                                    required property int index
                                    width: tailGrid.width; height: lineSays.height + 12
                                    Rectangle { visible: line.index > 0; width: parent.width; height: 1; color: Ui.alpha(Ui.text, 0.06) }
                                    Txt { y: 6; width: Math.min(260, parent.width * 0.36); text: line.modelData.k; color: Ui.subtext }
                                    Txt { id: lineSays; y: 6; x: Math.min(276, parent.width * 0.36 + 14); width: parent.width - x; text: line.modelData.v + (line.modelData.bad ? "\n" + line.modelData.bad : ""); color: line.modelData.bad ? Ui.yellow : Ui.text; wrapMode: Text.Wrap; elide: Text.ElideNone }
                                    MouseArea { anchors.fill: parent; acceptedButtons: Qt.RightButton; onClicked: { Sys.copyText(line.modelData.v); page.told("Copied", false) } }
                                }
                            }
                        }
                    }
                }
            }
            Panel {          // what was looked for, wherever it is
                visible: !drawn.visible
                Layout.fillWidth: true; Layout.fillHeight: true
                ListView {
                    id: list
                    anchors { fill: parent; margins: 16 }
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: Bar {}
                    model: page.rows
                    currentIndex: -1
                    // Up/Down move the selection (ListView's own doing); Ctrl+C copies its value
                    Keys.onPressed: event => {
                        if (event.key === Qt.Key_C && (event.modifiers & Qt.ControlModifier) && list.currentIndex >= 0) {
                            const r = page.rows[list.currentIndex]
                            Sys.copyText(r.v !== "" ? r.v : r.k)
                            page.told("Copied", false)
                            event.accepted = true
                        }
                    }
                    delegate: Item {
                        id: row
                        required property var modelData
                        required property int index
                        readonly property bool pictured: modelData.head === true && !!modelData.picture
                        width: ListView.view.width
                        height: modelData.head ? (row.pictured ? 48 : (index ? 44 : 30)) : Math.max(28, value.implicitHeight + 10 + (note.visible ? note.implicitHeight + 2 : 0))
                        Rectangle { anchors.fill: parent; radius: Ui.radius; visible: !row.modelData.head; color: list.currentIndex === row.index ? Ui.surface : "transparent" }
                        RowLayout {
                            visible: row.modelData.head === true
                            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; bottomMargin: 4 }
                            spacing: 8
                            Rectangle {
                                visible: row.pictured
                                Layout.preferredWidth: 56; Layout.preferredHeight: 32; radius: Ui.radius; color: Ui.surface; clip: true
                                Image { anchors.fill: parent; anchors.margins: 4; source: row.modelData.picture ? "file://" + row.modelData.picture : ""; fillMode: Image.PreserveAspectFit }
                            }
                            Txt { Layout.fillWidth: true; text: row.modelData.k; font.bold: true }
                        }
                        Txt { visible: !row.modelData.head; y: 5; width: Math.min(300, row.width * 0.4); text: row.modelData.k; color: Ui.subtext; wrapMode: Text.Wrap; maximumLineCount: 1 }
                        Txt { id: value; visible: !row.modelData.head; x: Math.min(312, row.width * 0.4 + 12); y: 5; width: row.width - x - 12; text: row.modelData.v; wrapMode: Text.Wrap; elide: Text.ElideNone }
                        Txt { id: note; visible: !!row.modelData.bad; x: value.x; y: value.y + value.height + 2; width: value.width; text: row.modelData.bad || ""; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.yellow; font.pixelSize: 12 }
                        MouseArea {
                            visible: !row.modelData.head
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: mouse => {
                                list.forceActiveFocus()
                                list.currentIndex = row.index
                                if (mouse.button === Qt.RightButton) { Sys.copyText(row.modelData.v !== "" ? row.modelData.v : row.modelData.k); page.told("Copied", false) }
                            }
                        }
                    }
                    Txt { anchors.centerIn: parent; visible: list.count === 0; color: Ui.subtext; text: parts.busy ? "Reading…" : finder.text !== "" ? "Nothing like that in it" : "" }
                }
            }
        }
    }
}
