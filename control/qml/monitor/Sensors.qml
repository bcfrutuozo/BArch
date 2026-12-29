pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

// every sensor, with the least and the most it said, and the ones chosen as charts beside
Item {
    id: page
    required property var board          // Board
    required property var say          // Say
    property var pinned: Keep.get("pinned", []) || []
    property string chosen: ""
    onPinnedChanged: board.first = Array.from(pinned)
    property var inBar: Array.from(Keep.get("bar", []) || [])          // [{key, name, kind}]: the bar reads them from there
    function toBar(row) {
        const l = inBar.filter(o => o.key !== row.key)
        if (l.length === inBar.length) l.push({ key: row.key, name: row.device + ", " + row.name, kind: row.kind })
        inBar = l.slice(-3); Keep.set("bar", inBar)
        told(l.some(o => o.key === row.key) ? "It is in the bar, beside the system's" : "It is no longer in the bar", false)
    }
    // what a folded group says in a line: the first of its loads, its hottest, its power, its fans
    function summary(d) {
        const l = board.of(d), out = []
        for (const kind of ["load", "temp", "watt", "clock", "fan", "data", "amp", "rate"]) {
            const v = l.filter(r => r.kind === kind)
            if (!v.length || out.length > 3) continue
            if (kind === "temp") out.push((v.length > 1 ? "up to " : "") + Math.round(Math.max(...v.map(r => r.value))) + " °C")
            else if (kind === "fan" && v.length > 1) out.push(v.length + " fans, up to " + say.value(kind, Math.max(...v.map(r => r.value))))
            else if (d === "Threads" || d === "Cores") out.push(v.length + ", " + say.value(kind, Math.min(...v.map(r => r.value))) + " to " + say.value(kind, Math.max(...v.map(r => r.value))))
            else out.push(say.value(kind, v[0].value))
        }
        return out.join("   ")
    }
    property real moment: NaN
    property int range: Keep.get("range", 300)
    readonly property bool old: range > 3600
    onRangeChanged: tick.c++
    readonly property var shown: { const l = Array.from(pinned); if (chosen !== "" && !l.includes(chosen)) l.unshift(chosen); return l }
    readonly property bool typing: finder.activeFocus || limit.opened || naming.opened
    signal told(string text, bool bad)
    signal menuAsked(var items, real x, real y)

    // ---- sets of favorites: with a name, one click changes to them. A ready one says which it takes, by what this machine has
    property var sets: Keep.get("sets", null) || [{ name: "Game", ready: "game" }, { name: "Temperatures", ready: "temp" }, { name: "Power", ready: "watt" }, { name: "Fans", ready: "fan" }]
    readonly property var every: { const l = []; for (const d of board.devices) l.push(...board.of(d)); return l }
    function has(row, ready) {
        if (ready === "temp") return row.kind === "temp" && row.device !== "Board" && !/^(Sensor|PHY|MAC)/.test(row.name)
        if (ready !== "game") return row.kind === ready
        const card = every.some(r => r.device === row.device && r.name === "Memory controller")
        return row.device === "Processor" ? /^(Busiest|Tctl|Power)/.test(row.name) || row.kind === "temp" && !every.some(r => r.name.startsWith("Tctl")) : row.device === "Memory" ? row.name === "Used" : card && ["Core", "Temperature", "Power", "Memory used"].includes(row.name)
    }
    function keysOf(s) { return s.ready ? every.filter(r => has(r, s.ready)).map(r => r.key) : s.keys || [] }
    readonly property int current: sets.findIndex(s => { const k = keysOf(s); return k.length > 0 && k.length === pinned.length && k.every(x => pinned.includes(x)) })
    function setSets(l) { sets = l; Keep.set("sets", l) }
    function use(i) {
        const keys = keysOf(sets[i])
        if (!keys.length) { told("This machine has none of them", true); return }
        if (current < 0 && pinned.length) before = Array.from(pinned)          // chosen by hand and in no set: they can come back
        taking = false; anchor = ""; chosen = ""; setPins(keys)
    }
    function keepAs(name) { const l = Array.from(sets), s = { name: name, keys: Array.from(pinned) }, i = l.findIndex(o => o.name.toLowerCase() === name.toLowerCase()); if (i >= 0) l[i] = s; else l.push(s); setSets(l) }
    function setMenu(i, x, y) {
        const l = []
        if (pinned.length && current !== i) l.push({ label: "Put the favorites of now in it", icon: "\u{F0193}", run: () => page.keepAs(page.sets[i].name) })
        l.push({ label: "Another name…", icon: "\u{F03EB}", run: () => naming.ask(i) }, { line: true }, { label: "Delete this set", icon: "\u{F01B4}", run: () => page.setSets(page.sets.filter((s, k) => k !== i)) })
        menuAsked(l, x, y)
    }
    property string anchor: ""          // where a Shift+click begins
    property bool taking: false          // the last click took one away: Shift+click takes away too
    property bool above: false          // the last click was in Favorites, not in the sensor's own group
    property var before: []          // what Clear took, to bring it back
    function setPins(l) { pinned = l; Keep.set("pinned", l) }
    function pin(key) { const l = Array.from(pinned), i = l.indexOf(key); if (i >= 0) l.splice(i, 1); else l.push(key); taking = i >= 0; anchor = key; before = []; setPins(l) }
    function clear() { before = Array.from(pinned); taking = false; anchor = ""; chosen = ""; setPins([]) }
    function isAbove(index) { for (let i = index; i >= 0; --i) { const r = board.data(board.index(i, 0), Qt.UserRole); if (r.head) return r.device === "Favorites" } return false }
    function reach(key, up) {          // all between the two, folded ones aside: a favorite is in the list twice, so only the part clicked counts
        const keys = []
        let fav = false
        for (let i = 0; i < board.rowCount(); ++i) { const r = board.data(board.index(i, 0), Qt.UserRole); if (r.head) fav = r.device === "Favorites"; else if (fav === up) keys.push(r.key) }
        const b = keys.indexOf(key), a = keys.includes(anchor) && (above === up || !up) ? keys.indexOf(anchor) : b
        const those = keys.slice(Math.min(a, b), Math.max(a, b) + 1)
        const away = taking || those.every(k => pinned.includes(k))
        setPins(away ? Array.from(pinned).filter(k => !those.includes(k)) : Array.from(pinned).concat(those.filter(k => !pinned.includes(k))))
        anchor = key; above = up; taking = away; before = []
    }
    function find() { finder.forceActiveFocus(); finder.selectAll() }
    function record() { if (board.log !== "") { const f = board.log; board.stopLog(); told("Saved in " + f, false); Sys.show(f) } else if (!board.startLog(Sys.home() + "/Documents/BArch Monitor")) told("The file could not be made", true); else told("Writing every reading to a file, until it is stopped", false) }
    function menuFor(row, x, y) {
        const l = [{ label: pinned.includes(row.key) ? "No longer a favorite" : "Favorite: on top, with its chart", icon: "\u{F04CE}", run: () => page.pin(row.key) },
            { label: row.limit !== undefined ? "Change the warning…" : "Warn me above…", icon: "\u{F009A}", run: () => limit.ask(row) }]
        if (!windows) l.splice(1, 0, inBar.some(o => o.key === row.key) ? { label: "Take it from the bar", icon: "\u{F0403}", run: () => page.toBar(row) } : { label: "Show it in the bar", icon: "\u{F0403}", run: () => page.toBar(row) })
        if (row.limit !== undefined) l.push({ label: "No more warning", icon: "\u{F009B}", run: () => page.warn(row.key, undefined) })
        l.push({ line: true }, { label: "Copy", icon: "\u{F018F}", run: () => { Sys.copyText(row.device + ", " + row.name + ": " + page.say.value(row.kind, row.value)); page.told("Copied", false) } })
        menuAsked(l, x, y)
    }
    function warn(key, at) { const l = Object.assign({}, board.limits); if (at === undefined) delete l[key]; else l[key] = at; board.limits = l; Keep.set("limits", l) }
    readonly property bool windows: Qt.platform.os === "windows"
    Component.onCompleted: { board.first = Array.from(pinned); board.limits = Keep.get("limits", {}) || {}; board.closed = Keep.get("closed", ["Threads", "Cores"]) }

    RowLayout {
        anchors.fill: parent
        spacing: 12
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: 10
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                UiField { id: finder; Layout.fillWidth: true; Layout.maximumWidth: 260; implicitHeight: 32; placeholderText: "Find a sensor (Ctrl+F)"; onTextChanged: page.board.filter = text; Keys.onEscapePressed: { text = ""; list.forceActiveFocus() } }
                Tool { icon: page.board.closed.length ? "\u{F0140}" : "\u{F0143}"; hint: page.board.closed.length ? "Open every group" : "Fold every group"; onHit: { page.board.foldAll(!page.board.closed.length); Keep.set("closed", page.board.closed) } }
                UiButton { visible: page.before.length > 0 && (page.pinned.length === 0 || page.current >= 0); icon: "\u{F054C}"; label: "Bring back"; tooltip: "The " + page.before.length + " favorites of before"; onClicked: { page.setPins(page.before); page.before = [] } }
                Item { Layout.fillWidth: true }
                Txt { color: Ui.subtext; font.pixelSize: 12; text: page.board.since ? "since " + Qt.formatDateTime(new Date(page.board.since * 1000), "HH:mm") : "" }
                UiButton { icon: "\u{F0450}"; label: "Reset"; tooltip: "The least, the most and the average begin again now"; onClicked: page.board.reset() }
                UiButton { icon: page.board.log !== "" ? "\u{F04DB}" : "\u{F044A}"; label: page.board.log !== "" ? "Stop" : "Record"; danger: page.board.log !== ""; tooltip: page.board.log !== "" ? "Writing to " + page.board.log : "Every reading to a CSV file, as long as the window is open"; onClicked: page.record() }
                UiButton { icon: "\u{F018F}"; label: "Copy"; tooltip: "All of it, as text"; onClicked: { Sys.copyText(page.board.text()); page.told("Copied", false) } }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: page.sets
                    UiButton {
                        id: set
                        required property var modelData
                        required property int index
                        small: true; label: modelData.name; primary: page.current === index
                        tooltip: page.keysOf(modelData).length + " favorites; right click to change it"
                        onClicked: page.use(index)
                        MouseArea { anchors.fill: parent; acceptedButtons: Qt.RightButton; onClicked: e => { const p = mapToItem(null, e.x, e.y); page.setMenu(set.index, p.x, p.y) } }
                    }
                }
                UiButton { visible: page.pinned.length > 0 && page.current < 0; small: true; icon: "\u{F0415}"; label: "Save as a set"; tooltip: "The " + page.pinned.length + " favorites of now, with a name"; onClicked: naming.ask(-1) }
            }
            Panel {
                Layout.fillWidth: true; Layout.fillHeight: true
                id: sheet
                readonly property real gauge: width > 760 ? 150 : width > 600 ? 74 : 0          // the bar between the least and the most
                readonly property int col: width > 760 ? 98 : 78
                readonly property bool wide: width > 560
                Row {
                    anchors { right: parent.right; rightMargin: 12 }
                    height: 32
                    Repeater { model: sheet.wide ? ["Now", "Least", "Most", "Average"] : ["Now", "Most"]; Txt { required property string modelData; width: sheet.col; height: 32; horizontalAlignment: Text.AlignRight; text: modelData; color: Ui.subtext; font.pixelSize: 12 } }
                }
                Line { y: 32; width: parent.width }
                ListView {
                    id: list
                    anchors { fill: parent; topMargin: 33; margins: 1 }
                    clip: true; focus: true; reuseItems: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: page.board
                    ScrollBar.vertical: Bar {}
                    delegate: Rectangle {
                        id: line
                        required property var row
                        required property int index
                        readonly property bool twice: !row.head && index <= page.pinned.length && page.pinned.length > 0 && page.board.filter === "" && page.pinned.includes(row.key)          // up here it says whose it is
                        width: ListView.view.width; height: row.head ? 34 : 28
                        color: !row.head && page.chosen === row.key ? Ui.surface : over.containsMouse || star.containsMouse ? Ui.faint : "transparent"
                        MouseArea {
                            id: over
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: e => {
                                list.forceActiveFocus()
                                if (line.row.head) { page.board.fold(line.row.device); Keep.set("closed", page.board.closed); return }
                                if (e.button === Qt.LeftButton && (e.modifiers & Qt.ShiftModifier)) { page.reach(line.row.key, page.isAbove(line.index)); return }
                                page.anchor = line.row.key; page.above = page.isAbove(line.index); page.taking = false
                                if (e.button === Qt.LeftButton && (e.modifiers & Qt.ControlModifier)) { page.pin(line.row.key); return }
                                page.chosen = line.row.key
                                if (e.button === Qt.RightButton) { const p = mapToItem(null, e.x, e.y); page.menuFor(line.row, p.x, p.y) }
                            }
                            onDoubleClicked: e => { if (!line.row.head && !(e.modifiers & (Qt.ShiftModifier | Qt.ControlModifier))) page.pin(line.row.key) }
                        }
                        MouseArea {          // the star: one click keeps it, one click takes it away
                            id: star
                            readonly property bool on: !line.row.head && page.pinned.includes(line.row.key)
                            visible: !line.row.head; width: 32; height: parent.height
                            hoverEnabled: true
                            onClicked: e => {
                                list.forceActiveFocus()
                                const up = page.isAbove(line.index)
                                if (e.modifiers & Qt.ShiftModifier) page.reach(line.row.key, up)
                                else { page.above = up; page.pin(line.row.key) }
                            }
                            Glyph { anchors.centerIn: parent; visible: star.on || over.containsMouse || star.containsMouse; font.pixelSize: 15; text: star.on ? "\u{F04CE}" : "\u{F04D2}"; color: star.on ? Ui.accent : Ui.subtext; opacity: star.on && !star.containsMouse ? 0.75 : 1 }
                        }
                        UiButton { id: wipe; visible: line.row.head === true && line.row.device === "Favorites"; anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } small: true; label: "Clear"; tooltip: "None of the " + page.pinned.length + " is a favorite any more"; onClicked: page.clear() }
                        Glyph { visible: line.row.head === true; x: 10; anchors.verticalCenter: parent.verticalCenter; text: line.row.closed ? "\u{F0142}" : "\u{F0140}" }
                        Rectangle { visible: line.row.head === true; x: 34; width: 8; height: 8; radius: 2; anchors.verticalCenter: parent.verticalCenter; color: line.row.head ? line.row.device === "Favorites" ? Ui.accent : page.say.part(line.row.device) : "transparent" }
                        Txt { visible: line.row.head === true; x: 50; anchors.verticalCenter: parent.verticalCenter; text: line.row.device; font.bold: true; color: page.say.ink(line.row.state) }
                        Txt { id: gist; visible: line.row.head === true && line.row.closed === true; anchors { right: parent.right; rightMargin: wipe.visible ? wipe.width + 24 : 16; verticalCenter: parent.verticalCenter } font.pixelSize: 12; color: Ui.subtext; text: line.row.head && line.row.closed ? page.summary(line.row.device) : "" }
                        Glyph { visible: !line.row.head; x: 34; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 14; text: line.row.head ? "" : page.say.icon(line.row.kind); color: line.row.head ? Ui.subtext : page.say.part(line.row.device) }
                        Txt { visible: !line.row.head; x: 60; width: Math.max(0, numbers.x - 70 - (sheet.gauge ? sheet.gauge + 14 : 0)); anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 13; text: (line.twice ? line.row.device + ", " : "") + (line.row.name || "") + (page.inBar.some(o => o.key === line.row.key) ? "  \u2191" : "") + (line.row.limit !== undefined ? "   warns above " + page.say.value(line.row.kind, line.row.limit) : "") }
                        Item {          // where it is between the least and the most it said
                            visible: !line.row.head && sheet.gauge > 0 && line.row.top > line.row.low
                            x: numbers.x - width - 4; width: sheet.gauge; height: 5; anchors.verticalCenter: parent.verticalCenter
                            readonly property real part: line.row.top > line.row.low ? (line.row.value - line.row.low) / (line.row.top - line.row.low) : 0
                            readonly property color ink: line.row.state ? page.say.ink(line.row.state) : page.say.part(line.row.device)
                            Rectangle { anchors.fill: parent; radius: 3; color: Ui.alpha(Ui.text, 0.08) }
                            Rectangle { width: Math.max(5, parent.width * parent.part); height: 5; radius: 3; color: parent.ink; opacity: line.row.state ? 0.7 : 0.35 }
                            Rectangle { x: (parent.width - 9) * parent.part; y: -2; width: 9; height: 9; radius: 5; color: parent.ink; border.width: 2; border.color: Ui.raised }
                        }
                        Row {
                            id: numbers
                            visible: !line.row.head
                            anchors { right: parent.right; rightMargin: 12 }
                            height: parent.height
                            component Cell: Txt { width: sheet.col; height: line.height; horizontalAlignment: Text.AlignRight; font.pixelSize: 12 }
                            Cell { text: line.row.head ? "" : page.say.value(line.row.kind, line.row.value); font.bold: true; color: page.say.ink(line.row.state) }
                            Cell { visible: sheet.wide; text: line.row.head ? "" : page.say.value(line.row.kind, line.row.low); color: Ui.subtext }
                            Cell { text: line.row.head ? "" : page.say.value(line.row.kind, line.row.top); color: line.row.high !== undefined && line.row.top >= line.row.high && line.row.kind !== "rate" ? Ui.red : Ui.subtext }
                            Cell { visible: sheet.wide; text: line.row.head ? "" : page.say.value(line.row.kind, line.row.average); color: Ui.subtext }
                        }
                    }
                    Txt { anchors.centerIn: parent; visible: list.count === 0; text: page.board.filter !== "" ? "No sensor with that name" : "Reading the sensors…"; color: Ui.subtext }
                }
            }
        }
        ColumnLayout {
            visible: page.width > 860
            Layout.preferredWidth: Math.min(460, page.width * 0.33); Layout.fillHeight: true
            spacing: 10
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater { model: page.say.ranges; UiButton { required property var modelData; small: true; label: modelData[1]; primary: page.range === modelData[0]; onClicked: { page.range = modelData[0]; Keep.set("range", modelData[0]) } } }
                UiButton { visible: page.pinned.length > 0; small: true; label: "Clear"; tooltip: "None of the " + page.pinned.length + " is a favorite any more"; onClicked: page.clear() }
            }
            ListView {
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true; spacing: 10
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: Bar {}
                model: page.shown
                delegate: Panel {
                    id: card
                    required property string modelData
                    readonly property var at: { page.board.count; page.board.since; tick.n; return page.board.at(modelData) }
                    width: ListView.view.width; height: 178
                    Txt { x: 14; y: 10; width: parent.width - 150; text: (card.at.device || card.modelData.split("/")[0]) + ", " + (card.at.name || ""); font.pixelSize: 12; color: Ui.subtext }
                    Txt { anchors { right: parent.right; rightMargin: 44 } y: 8; text: page.say.value(card.at.kind, card.at.value); font.bold: true; color: page.say.ink(card.at.state || 0) }
                    Tool { anchors { right: parent.right; rightMargin: 6 } y: 2; icon: "\u{F04CE}"; on: page.pinned.includes(card.modelData); hint: on ? "Take it away" : "Keep it here"; onHit: page.pin(card.modelData) }
                    Chart {
                        anchors { fill: parent; topMargin: 34; leftMargin: 6; rightMargin: 6; bottomMargin: 4 }
                        padL: 64
                        moment: page.moment
                        onLooked: t => page.moment = t
                        series: { tick.c; return [{ label: "", color: page.say.part(card.at.device), points: page.old ? page.board.longer(card.modelData, page.range) : page.board.past(card.modelData, page.range) }] }
                        format: v => page.say.value(card.at.kind, v)
                        marks: page.board.marks; band: card.at.kind === "clock"
                        seconds: true
                        gap: page.old ? 0 : 75
                        least: page.say.least(card.at.kind)
                        from: { tick.c; return Date.now() / 1000 - page.range } to: { tick.c; return Date.now() / 1000 }
                        visible: !lost.visible
                    }
                    Txt { id: lost; anchors.centerIn: parent; visible: { tick.n; return page.old && !page.board.kept(card.modelData) } text: "Only its last hour is kept"; color: Ui.subtext; font.pixelSize: 12 }
                }
                Txt { anchors.centerIn: parent; width: parent.width - 40; visible: page.shown.length === 0; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.subtext; text: "Click a sensor to see its chart.\nIts star keeps it here, as many as\nyou want, and takes it away again.\nShift+click does it to all from the\nlast one clicked to it." }
            }
        }
    }
    QtObject { id: tick; property int n: 0; property int c: 0 }
    Connections { target: page.board; enabled: page.visible; function onChanged() { tick.n++; if (!page.old || tick.n % 60 === 0) tick.c++ } function onLongerCame() { tick.c++ } }

    Sheet {
        id: naming
        property int at: -1          // which one gets another name; -1: a new one
        readonly property string said: called.text.trim()
        readonly property bool taken: page.sets.some((s, i) => i !== at && s.name.toLowerCase() === said.toLowerCase())
        function ask(i) { at = i; title = i < 0 ? "Save the favorites as a set" : "Another name"; called.text = i < 0 ? "" : page.sets[i].name; open(); called.forceActiveFocus(); called.selectAll() }
        function done() { if (said === "" || at >= 0 && taken) return; if (at < 0) page.keepAs(said); else page.setSets(page.sets.map((s, i) => i === at ? Object.assign({}, s, { name: said }) : s)); close() }
        UiField { id: called; width: parent.width; implicitHeight: 36; placeholderText: "Its name"; Keys.onReturnPressed: naming.done(); Keys.onEnterPressed: naming.done() }
        Txt { visible: naming.taken; text: naming.at < 0 ? "There is one with this name: it is replaced" : "There is one with this name"; color: Ui.yellow; font.pixelSize: 12 }
        Row { anchors.right: parent.right; spacing: 8; UiButton { label: "Cancel"; onClicked: naming.close() } UiButton { label: "Save"; primary: true; enabledBtn: naming.said !== "" && !(naming.at >= 0 && naming.taken); onClicked: naming.done() } }
    }
    Sheet {
        id: limit
        property var row: ({})
        function ask(r) { row = r; title = "Warn me about “" + r.name + "”"; amount.text = String(r.limit !== undefined ? r.limit : r.high !== undefined ? r.high : Math.ceil(r.top * 1.1)); open(); amount.forceActiveFocus(); amount.selectAll() }
        function done() { const v = parseFloat(amount.text.replace(",", ".")); if (isNaN(v)) return; page.warn(row.key, v); close(); page.told("It warns when it stays above " + page.say.value(row.kind, v), false) }
        Txt { width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.subtext; text: "A notification when it stays above this for three readings, as long as this window is open. Now it says " + page.say.value(limit.row.kind, limit.row.value) + "." }
        Row { spacing: 8; UiField { id: amount; width: 160; implicitHeight: 36; Keys.onReturnPressed: limit.done(); Keys.onEnterPressed: limit.done() } Txt { height: 36; text: page.say.units[limit.row.kind] || "" } }
        Row { anchors.right: parent.right; spacing: 8; UiButton { label: "Cancel"; onClicked: limit.close() } UiButton { label: "Warn me"; primary: true; onClicked: limit.done() } }
    }
}
