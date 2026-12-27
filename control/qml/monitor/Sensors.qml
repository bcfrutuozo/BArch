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
    property real moment: NaN
    property int range: Keep.get("range", 300)
    readonly property bool old: range > 3600
    onRangeChanged: tick.c++
    readonly property var shown: { const l = Array.from(pinned); if (chosen !== "" && !l.includes(chosen)) l.unshift(chosen); return l }
    readonly property bool typing: finder.activeFocus || limit.opened
    signal told(string text, bool bad)
    signal menuAsked(var items, real x, real y)

    function pin(key) { const l = Array.from(pinned), i = l.indexOf(key); if (i >= 0) l.splice(i, 1); else l.push(key); pinned = l; Keep.set("pinned", l) }
    property string anchor: ""          // where a Shift+click begins
    function setPins(l) { pinned = l; Keep.set("pinned", l) }
    function reach(key) {          // the charts of all between the two, folded ones aside
        const keys = []
        for (let i = 0; i < board.rowCount(); ++i) { const r = board.data(board.index(i, 0), Qt.UserRole); if (!r.head) keys.push(r.key) }
        const b = keys.indexOf(key), a = anchor !== "" && keys.includes(anchor) ? keys.indexOf(anchor) : b
        setPins(Array.from(pinned).concat(keys.slice(Math.min(a, b), Math.max(a, b) + 1).filter(k => !pinned.includes(k))))
    }
    function find() { finder.forceActiveFocus(); finder.selectAll() }
    function record() { if (board.log !== "") { const f = board.log; board.stopLog(); told("Saved in " + f, false); Sys.show(f) } else if (!board.startLog(Sys.home() + "/Documents/BArch Monitor")) told("The file could not be made", true); else told("Writing every reading to a file, until it is stopped", false) }
    function menuFor(row, x, y) {
        const l = [{ label: pinned.includes(row.key) ? "Take its chart away" : "Keep its chart", icon: "\u{F0403}", run: () => page.pin(row.key) },
            { label: row.limit !== undefined ? "Change the warning…" : "Warn me above…", icon: "\u{F009A}", run: () => limit.ask(row) }]
        if (row.limit !== undefined) l.push({ label: "No more warning", icon: "\u{F009B}", run: () => page.warn(row.key, undefined) })
        l.push({ line: true }, { label: "Copy", icon: "\u{F018F}", run: () => { Sys.copyText(row.device + ", " + row.name + ": " + page.say.value(row.kind, row.value)); page.told("Copied", false) } })
        menuAsked(l, x, y)
    }
    function warn(key, at) { const l = Object.assign({}, board.limits); if (at === undefined) delete l[key]; else l[key] = at; board.limits = l; Keep.set("limits", l) }
    Component.onCompleted: { board.limits = Keep.get("limits", {}) || {}; board.closed = Keep.get("closed", ["Threads", "Cores"]) }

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
                Item { Layout.fillWidth: true }
                Txt { color: Ui.subtext; font.pixelSize: 12; text: page.board.since ? "since " + Qt.formatDateTime(new Date(page.board.since * 1000), "HH:mm") : "" }
                UiButton { icon: "\u{F0450}"; label: "Reset"; tooltip: "The least, the most and the average begin again now"; onClicked: page.board.reset() }
                UiButton { icon: page.board.log !== "" ? "\u{F04DB}" : "\u{F044A}"; label: page.board.log !== "" ? "Stop" : "Record"; danger: page.board.log !== ""; tooltip: page.board.log !== "" ? "Writing to " + page.board.log : "Every reading to a CSV file, as long as the window is open"; onClicked: page.record() }
                UiButton { icon: "\u{F018F}"; label: "Copy"; tooltip: "All of it, as text"; onClicked: { Sys.copyText(page.board.text()); page.told("Copied", false) } }
            }
            Rectangle {
                Layout.fillWidth: true; Layout.fillHeight: true
                radius: Ui.cardRadius
                color: Ui.raised
                clip: true
                id: sheet
                readonly property int col: width > 700 ? 98 : 84
                readonly property bool wide: width > 560
                Row {
                    anchors { right: parent.right; rightMargin: 12 }
                    height: 32
                    Repeater { model: sheet.wide ? ["Now", "Least", "Most", "Average"] : ["Now", "Most"]; Txt { required property string modelData; width: sheet.col; height: 32; horizontalAlignment: Text.AlignRight; text: modelData; color: Ui.subtext; font.pixelSize: 12 } }
                }
                Line { y: 32; width: parent.width }
                ListView {
                    id: list
                    anchors { fill: parent; topMargin: 33 }
                    clip: true; focus: true; reuseItems: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: page.board
                    ScrollBar.vertical: Bar {}
                    delegate: Rectangle {
                        id: line
                        required property var row
                        width: ListView.view.width; height: row.head ? 34 : 28
                        color: !row.head && page.chosen === row.key ? Ui.surface : over.containsMouse ? Ui.faint : "transparent"
                        MouseArea {
                            id: over
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: e => {
                                list.forceActiveFocus()
                                if (line.row.head) { page.board.fold(line.row.device); Keep.set("closed", page.board.closed); return }
                                if (e.button === Qt.LeftButton && (e.modifiers & Qt.ShiftModifier)) { page.reach(line.row.key); return }
                                page.anchor = line.row.key
                                if (e.button === Qt.LeftButton && (e.modifiers & Qt.ControlModifier)) { page.pin(line.row.key); return }
                                page.chosen = line.row.key
                                if (e.button === Qt.RightButton) { const p = mapToItem(null, e.x, e.y); page.menuFor(line.row, p.x, p.y) }
                            }
                            onDoubleClicked: e => { if (!line.row.head && !(e.modifiers & (Qt.ShiftModifier | Qt.ControlModifier))) page.pin(line.row.key) }
                        }
                        Glyph { visible: line.row.head === true; x: 10; anchors.verticalCenter: parent.verticalCenter; text: line.row.closed ? "\u{F0142}" : "\u{F0140}" }
                        Txt { visible: line.row.head === true; x: 34; anchors.verticalCenter: parent.verticalCenter; text: line.row.device; font.bold: true; color: page.say.ink(line.row.state) }
                        Glyph { visible: !line.row.head; x: 34; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 14; text: line.row.head ? "" : page.say.icon(line.row.kind); color: line.row.head ? Ui.subtext : page.say.tint(line.row.kind); opacity: 0.8 }
                        Txt { visible: !line.row.head; x: 60; width: Math.max(0, numbers.x - 70); anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 13; text: (line.row.name || "") + (page.pinned.includes(line.row.key) ? "  \u25C6" : "") + (line.row.limit !== undefined ? "   warns above " + page.say.value(line.row.kind, line.row.limit) : "") }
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
            Layout.preferredWidth: Math.min(460, page.width * 0.36); Layout.fillHeight: true
            spacing: 10
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater { model: page.say.ranges; UiButton { required property var modelData; small: true; label: modelData[1]; primary: page.range === modelData[0]; onClicked: { page.range = modelData[0]; Keep.set("range", modelData[0]) } } }
                UiButton { visible: page.pinned.length > 1; small: true; label: "Clear"; tooltip: "Takes the " + page.pinned.length + " charts away"; onClicked: page.setPins([]) }
            }
            ListView {
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true; spacing: 10
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: Bar {}
                model: page.shown
                delegate: Rectangle {
                    id: card
                    required property string modelData
                    readonly property var at: { page.board.count; page.board.since; tick.n; return page.board.at(modelData) }
                    width: ListView.view.width; height: 178
                    radius: Ui.cardRadius
                    color: Ui.raised
                    Txt { x: 14; y: 10; width: parent.width - 150; text: (card.at.device || card.modelData.split("/")[0]) + ", " + (card.at.name || ""); font.pixelSize: 12; color: Ui.subtext }
                    Txt { anchors { right: parent.right; rightMargin: 44 } y: 8; text: page.say.value(card.at.kind, card.at.value); font.bold: true; color: page.say.ink(card.at.state || 0) }
                    Tool { anchors { right: parent.right; rightMargin: 6 } y: 2; icon: "\u{F0403}"; on: page.pinned.includes(card.modelData); hint: on ? "Take it away" : "Keep it here"; onHit: page.pin(card.modelData) }
                    Chart {
                        anchors { fill: parent; topMargin: 34; leftMargin: 6; rightMargin: 6; bottomMargin: 4 }
                        padL: 64
                        moment: page.moment
                        onLooked: t => page.moment = t
                        series: { tick.c; return [{ label: "", color: page.say.tint(card.at.kind), points: page.old ? page.board.longer(card.modelData, page.range) : page.board.past(card.modelData, page.range) }] }
                        format: v => page.say.value(card.at.kind, v)
seconds: true
                        gap: page.old ? 0 : 75
                        least: page.say.least(card.at.kind)
                        from: { tick.c; return Date.now() / 1000 - page.range } to: { tick.c; return Date.now() / 1000 }
                        visible: !lost.visible
                    }
                    Txt { id: lost; anchors.centerIn: parent; visible: { tick.n; return page.old && !page.board.kept(card.modelData) } text: "Only its last hour is kept"; color: Ui.subtext; font.pixelSize: 12 }
                }
                Txt { anchors.centerIn: parent; width: parent.width - 40; visible: page.shown.length === 0; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.subtext; text: "Click a sensor to see its chart.\nCtrl+click or two clicks keep it here,\nas many as you want. Shift+click keeps\nall from the last one clicked to it." }
            }
        }
    }
    QtObject { id: tick; property int n: 0; property int c: 0 }
    Connections { target: page.board; enabled: page.visible; function onChanged() { tick.n++; if (!page.old || tick.n % 60 === 0) tick.c++ } function onLongerCame() { tick.c++ } }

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
