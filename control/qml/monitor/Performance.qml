pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

// one part of the machine at a time: its charts, big, and every number it gives
Item {
    id: page
    required property var board          // Board
    required property var say          // Say
    property string device: "Processor"
    property int range: Keep.get("range", 300)
    property int n: 0
    Connections { target: page.board; enabled: page.visible; function onChanged() { page.n++ } }
    // what each part shows small, and big; the rest of its readings goes below as numbers
    function mainOf(d) { return ({ Processor: "All of it/load", Memory: "Used/data", "Power supply": "Given to the PC/watt", UPS: "Load/load", Board: "Chipset 1/temp" })[d] || (d.startsWith("Network") ? "Received/rate" : d.startsWith("Graphics cable") ? "All of it/watt" : board.at(d + "/Core/load").key ? "Core/load" : "Read/rate") }
    function bigOf(d) {
        const has = l => l.filter(g => g.keys.every(k => page.board.at(d + "/" + k).key !== undefined))
        if (d === "Processor") return has([{ title: "Load", keys: ["All of it/load"], from: 0, to: 100 }, { title: "Temperature", keys: ["Tctl, what the fans follow/temp"] }, { title: "Clock", keys: ["Fastest core/clock", "Average of the cores/clock"] }, { title: "Power", keys: ["Power/watt"] }])
        if (d === "Memory") return has([{ title: "Used", keys: ["Used/data"], from: 0, to: page.board.at("Memory/Used/data").high }, { title: "Files kept in it", keys: ["Files kept in it/data"] }]).concat(temps(d))
        if (page.board.at(d + "/Core/load").key) return has([{ title: "Load", keys: ["Core/load"], from: 0, to: 100 }, { title: "Power", keys: ["Power/watt"] }, { title: "Temperature", keys: ["Temperature/temp"] }, { title: "Core clock", keys: ["Core clock/clock"] }, { title: "Memory used", keys: ["Memory used/data"] }, { title: "PCIe, received and sent", keys: ["PCIe received/rate", "PCIe sent/rate"] }])
        if (d.startsWith("Network")) return has([{ title: "Received and sent", keys: ["Received/rate", "Sent/rate"] }]).concat(temps(d))
        if (d === "Power supply") return has([{ title: "Given to the PC and taken from the wall", keys: ["Given to the PC/watt", "Taken from the wall/watt"] }, { title: "12 V", keys: ["12 V/volt"] }, { title: "Temperature", keys: ["Temperature/temp"] }, { title: "Fan", keys: ["Fan/fan"] }])
        if (d.startsWith("Graphics cable")) return has([{ title: "Each wire", keys: [1, 2, 3, 4, 5, 6].map(i => "Wire " + i + "/amp") }, { title: "Power", keys: ["All of it/watt"] }])
        if (d === "UPS") return has([{ title: "Load", keys: ["Load/load"] }, { title: "From the wall and to the PC", keys: ["From the wall/volt", "To the PC/volt"] }, { title: "Battery", keys: ["Battery/volt"] }, { title: "Battery charge", keys: ["Battery charge/load"], from: 0, to: 100 }])
        if (page.board.at(d + "/Read/rate").key) return has([{ title: "Read and written", keys: ["Read/rate", "Written/rate"] }, { title: "Time with work", keys: ["Time with work/load"], from: 0, to: 100 }]).concat(temps(d))
        return temps(d)
    }
    function temps(d) { const l = page.board.of(d).filter(r => r.kind === "temp").map(r => r.name + "/temp"); return l.length ? [{ title: "Temperature", keys: l.slice(0, 4) }] : [] }
    readonly property var devices: board.devices.filter(d => !["Cores", "Threads", "Waiting"].includes(d))
    readonly property var charts: { board.devices; return bigOf(device) }
    readonly property var inks: [Ui.accent, Ui.green, Ui.yellow, Ui.red, Ui.text, Ui.overlay]

    RowLayout {
        anchors.fill: parent
        spacing: 12
        ListView {
            id: side
            Layout.preferredWidth: page.width > 900 ? 250 : 190; Layout.fillHeight: true
            clip: true; spacing: 8
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Bar {}
            model: page.devices
            delegate: Tile {
                required property string modelData
                readonly property string key: modelData + "/" + page.mainOf(modelData)
                readonly property var at: { page.n; return page.board.at(key) }
                readonly property var warm: { page.n; return page.board.at(modelData + "/Temperature/temp") }
                width: ListView.view.width - 10; implicitHeight: 78
                label: modelData; big: page.say.value(at.kind, at.value)
                small: warm.value !== undefined && at.kind !== "temp" ? Math.round(warm.value) + " °C" : ""
                values: { page.n; return page.board.values(key, 90) }
                full: at.kind === "load" ? 100 : at.kind === "data" && at.high ? at.high : 0
                tint: page.say.tint(at.kind)
                on: page.device === modelData
                onHit: page.device = modelData
            }
        }
        Flickable {
            id: flick
            Layout.fillWidth: true; Layout.fillHeight: true
            contentHeight: all.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Bar {}
            Column {
                id: all
                width: flick.width - 8
                spacing: 12
                Item {
                    width: parent.width; height: 32
                    Txt { id: name; width: parent.width - ranges.width - 12; height: 32; text: page.device; font.pixelSize: 18; font.bold: true }
                    Txt { x: name.x + name.implicitWidth + 14; y: 6; width: Math.max(0, ranges.x - x - 10); visible: page.board.slowed !== "" && page.bigOf(page.device).some(g => g.title === "Core clock"); text: "Its clock now: " + page.board.slowed; color: Ui.subtext; font.pixelSize: 12 }
                    Row { id: ranges; anchors.right: parent.right; spacing: 6; Repeater { model: [[60, "1 min"], [300, "5 min"], [900, "15 min"], [3600, "1 h"]]; UiButton { required property var modelData; small: true; label: modelData[1]; primary: page.range === modelData[0]; onClicked: { page.range = modelData[0]; Keep.set("range", modelData[0]) } } } }
                }
                Grid {
                    id: grid
                    width: parent.width
                    columns: width > 760 ? 2 : 1
                    spacing: 12
                    Repeater {
                        model: page.charts
                        Rectangle {
                            id: card
                            required property var modelData
                            required property int index
                            readonly property var first: { page.n; return page.board.at(page.device + "/" + modelData.keys[0]) }
                            readonly property bool alone: grid.columns === 2 && index === page.charts.length - 1 && index % 2 === 0
                            width: alone ? grid.width : (grid.width - (grid.columns - 1) * grid.spacing) / grid.columns; height: 210
                            radius: Ui.cardRadius; color: Ui.raised
                            Txt { x: 14; y: 10; text: card.modelData.title; color: Ui.subtext; font.pixelSize: 12 }
                            Txt { anchors { right: parent.right; rightMargin: 14 } y: 7; text: { page.n; return card.modelData.keys.slice(0, 2).map(k => { const r = page.board.at(page.device + "/" + k); return page.say.value(r.kind, r.value) }).join("   ") } font.bold: true; color: page.say.ink(card.first.state || 0) }
                            Chart {
                                anchors { fill: parent; topMargin: 34; leftMargin: 6; rightMargin: 6; bottomMargin: 4 }
                                padL: 64
                                fixedMin: card.modelData.from !== undefined ? card.modelData.from : NaN
                                fixedMax: card.modelData.to !== undefined ? card.modelData.to : NaN
                                series: { page.n; return card.modelData.keys.map((k, i) => ({ label: card.modelData.keys.length > 1 ? k.split("/")[0] : "", color: i === 0 ? page.say.tint(card.first.kind) : page.inks[(i + 1) % page.inks.length], points: page.board.past(page.device + "/" + k, page.range) })) }
                                format: v => page.say.value(card.first.kind, v)
                                timeFormat: t => Qt.formatDateTime(new Date(t * 1000), page.range > 300 ? "HH:mm" : "HH:mm:ss")
                            }
                        }
                    }
                }
                Rectangle {          // each thread, by core
                    id: threads
                    visible: page.device === "Processor"
                    width: parent.width; height: visible ? cells.y + cells.height + 14 : 0
                    radius: Ui.cardRadius; color: Ui.raised
                    readonly property var clocks: { page.n; return visible ? page.board.of("Cores") : [] }
                    readonly property int cores: clocks.length
                    Txt { x: 14; y: 10; text: "Each core: its load, and its clock"; color: Ui.subtext; font.pixelSize: 12 }
                    Grid {
                        id: cells
                        x: 14; y: 36
                        width: parent.width - 28
                        columns: Math.max(4, Math.min(8, Math.floor(width / 110)))
                        spacing: 8
                        Repeater {
                            model: threads.cores
                            Rectangle {
                                id: core
                                required property int index
                                readonly property var at: threads.clocks[index] || ({})
                                readonly property var one: { page.n; return page.board.values("Threads/Thread " + index + "/load", 60) }
                                readonly property var two: { page.n; return page.board.values("Threads/Thread " + (index + threads.cores) + "/load", 60) }
                                width: (cells.width - (cells.columns - 1) * cells.spacing) / cells.columns; height: 62
                                radius: 6; color: Ui.base; clip: true
                                Spark { anchors { fill: parent; topMargin: 18; margins: 2 } values: core.one; second: core.two; full: 100; slots: 60; color: (core.at.name || "").endsWith("CCD 1") ? Ui.accent : Ui.green }
                                Txt { x: 7; y: 3; text: core.index; color: Ui.subtext; font.pixelSize: 11 }
                                Txt { anchors { right: parent.right; rightMargin: 7 } y: 3; text: core.at.value ? (core.at.value / 1000).toFixed(2) + " GHz" : ""; font.pixelSize: 11 }
                                MouseArea { id: coreOver; anchors.fill: parent; hoverEnabled: true }
                                Tip { text: (core.at.name || "") + ": " + Math.round(core.one[core.one.length - 1] || 0) + " %" + (core.two.length ? " and " + Math.round(core.two[core.two.length - 1]) + " %" : ""); when: coreOver.containsMouse }
                            }
                        }
                    }
                }
                Rectangle {          // everything else it says
                    width: parent.width; height: facts.height + 28
                    radius: Ui.cardRadius; color: Ui.raised
                    Grid {
                        id: facts
                        x: 14; y: 14
                        width: parent.width - 28
                        columns: Math.max(2, Math.floor(width / 190))
                        rowSpacing: 12; columnSpacing: 10
                        Repeater {
                            model: { page.n; return page.board.of(page.device).concat(page.device === "Processor" ? page.board.of("Waiting").map(r => Object.assign({}, r, { name: "Waited " + r.name.toLowerCase() })) : []) }
                            Column {
                                id: fact
                                required property var modelData
                                width: (facts.width - (facts.columns - 1) * facts.columnSpacing) / facts.columns
                                Txt { width: parent.width; text: fact.modelData.name; color: Ui.subtext; font.pixelSize: 11 }
                                Txt { text: page.say.value(fact.modelData.kind, fact.modelData.value); color: page.say.ink(fact.modelData.state) }
                                Txt { width: parent.width; text: "up to " + page.say.value(fact.modelData.kind, fact.modelData.top); color: Ui.subtext; font.pixelSize: 11 }
                            }
                        }
                    }
                }
            }
        }
    }
}
