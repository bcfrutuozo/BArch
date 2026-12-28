pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

// the charts of one part of the machine, or of several together, over the same time: the pointer over one shows that moment in all.
// A chart that is kept stays first whatever is chosen; a test is a period from its start to its end
Item {
    id: page
    required property var board          // Board
    required property var say          // Say
    property var chosen: { const l = Array.from(Keep.get("parts", []) || []); return l.length ? l : ["Processor"] }
    property var kept: Array.from(Keep.get("kept", []) || [])          // "device|title" of each chart
    readonly property string device: chosen.length === 1 ? chosen[0] : ""
    property int range: Keep.get("range", 300)
    property real begun: 0          // a test's start and end, 0 for none
    property real ended: 0
    property real moment: NaN
    property int n: 0          // the numbers, every reading; the charts, when they have something new (an old period changes once a minute)
    property int c: 0
    readonly property bool old: !begun && range > 3600
    function points(key) { return old ? board.longer(key, range) : board.between(key, period.from, period.to) }
    function said(key) { return old ? board.saidLonger(key, range) : board.said(key, period.from, period.to) }
    property string anchor: chosen[0] || ""          // where a Shift+click begins
    function reach(d, more) {
        const a = Math.max(0, devices.indexOf(anchor)), b = devices.indexOf(d), l = devices.slice(Math.min(a, b), Math.max(a, b) + 1)
        choose(more ? Array.from(chosen).concat(l.filter(x => !chosen.includes(x))) : l)
    }
    function all() { choose(devices.slice()) }
    function choose(l) { chosen = l; Keep.set("parts", l) }
    function add(d) { const l = Array.from(chosen), i = l.indexOf(d); if (i < 0) l.push(d); else if (l.length > 1) l.splice(i, 1); choose(l) }
    function keep(id) { const l = Array.from(kept), i = l.indexOf(id); if (i < 0) l.push(id); else l.splice(i, 1); kept = l; Keep.set("kept", l) }
    function test() { if (begun && !ended) ended = Date.now() / 1000; else { begun = Date.now() / 1000; ended = 0 } }
    readonly property var period: {
        c; range
        const now = ended || Date.now() / 1000, first = begun ? begun : now - range
        return { from: first, to: Math.max(now, first + 1) }
    }
    function flat(l) { return [].concat(...l) }          // QML has no Array.flat
    function length(s) { s = Math.round(s); return s >= 3600 ? Math.floor(s / 3600) + " h " + Math.floor(s % 3600 / 60) + " min" : s >= 60 ? Math.floor(s / 60) + " min " + s % 60 + " s" : s + " s" }
    function results() {
        const say_ = page.say
        return ["Test of " + length(period.to - period.from) + ", " + Qt.formatDateTime(new Date(period.from * 1000), "yyyy-MM-dd HH:mm:ss")].concat(flat(charts.map(c => c.keys.map(k => {
            const kind = board.at(c.device + "/" + k).kind, o = page.said(c.device + "/" + k)
            return o.average === undefined ? "" : c.device + ", " + k.split("/")[0] + ": average " + say_.value(kind, o.average) + ", least " + say_.value(kind, o.low) + ", most " + say_.value(kind, o.top)
        }))).filter(t => t)).join("\n")
    }
    // how many columns, and how high a chart: as big as the window lets all of them be seen at once, with what comes below them
    // when it fits too; too many for that: small ones, whole rows of them
    readonly property var shape: {
        const n = charts.length, w = grid.width, gap = 12, least = 220, high = flick.height - grid.y
        const below = [threads, more].reduce((s, p) => s + (p.visible ? p.height + gap : 0), 0)
        const room = Math.max(high - below, high * 0.65)
        const widest = n > 8 && w > 1800 ? 4 : n > 4 && w > 1250 ? 3 : w > 760 ? 2 : 1
        let best = null
        for (let c = 1; c <= widest; ++c) {
            const rows = Math.ceil(n / c), h = Math.floor((room - (rows - 1) * gap) / rows), size = Math.min((w - (c - 1) * gap) / c, h * 2.4)
            if (h >= least && (!best || size > best.size)) best = { columns: c, height: h, size: size }
        }
        if (best) return best
        const seen = Math.max(1, Math.floor((high + gap) / (least + gap)))
        return { columns: widest, height: Math.max(least, Math.floor((high - (seen - 1) * gap) / seen)) }
    }
    function near(item) { return item.visible && item.y + item.parent.y < flick.contentY + flick.height + 300 && item.y + item.parent.y + item.height > flick.contentY - 300 }
    signal told(string text, bool bad)
    Connections { target: page.board; enabled: page.visible; function onChanged() { page.n++; if (!page.old || page.n % 60 === 0) page.c++ } function onLongerCame() { page.c++ } }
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
        if (d === "Board") {
            const l = page.board.of(d), of = kind => l.filter(r => r.kind === kind).map(r => r.name + "/" + kind), hot = of("temp")
            return [{ title: "Chipset", keys: hot.filter(k => k.startsWith("Chipset")) }, { title: "Fans", keys: of("fan").slice(0, 6) }, { title: "Temperatures", keys: hot.filter(k => !k.startsWith("Chipset")).slice(0, 6) }].filter(g => g.keys.length)
        }
        return temps(d)
    }
    function temps(d) { const l = page.board.of(d).filter(r => r.kind === "temp").map(r => r.name + "/temp"); return l.length ? [{ title: "Temperature", keys: l.slice(0, 4) }] : [] }
    readonly property var devices: board.devices.filter(d => !["Cores", "Threads", "Waiting"].includes(d))
    readonly property var charts: {
        const all = flat(devices.map(d => bigOf(d).map(g => Object.assign({ device: d, id: d + "|" + g.title }, g))))
        return kept.map(id => all.find(g => g.id === id)).filter(g => g).concat(all.filter(g => chosen.includes(g.device) && !kept.includes(g.id)))
    }
    readonly property bool several: new Set(charts.map(c => c.device)).size > 1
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
                adds: true
                on: page.chosen.includes(modelData)
                onHit: { page.anchor = modelData; page.choose([modelData]) }
                onAdded: { page.anchor = modelData; page.add(modelData) }
                onReached: more => page.reach(modelData, more)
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
                    Txt { id: name; width: parent.width - ranges.width - 12; height: 32; text: page.devices.filter(d => page.chosen.includes(d)).join(" + "); font.pixelSize: 18; font.bold: true }
                    Txt { x: name.x + name.implicitWidth + 14; y: 6; width: Math.max(0, ranges.x - x - 10); visible: page.board.slowed !== "" && page.charts.some(g => g.title === "Core clock"); text: "Its clock now: " + page.board.slowed; color: Ui.subtext; font.pixelSize: 12 }
                    Row {
                        id: ranges
                        anchors.right: parent.right; spacing: 6
                        Txt { visible: page.begun > 0; height: 28; text: { page.n; return page.length(page.period.to - page.period.from) } color: page.ended ? Ui.subtext : Ui.red; font.pixelSize: 12 }
                        UiButton { small: true; danger: page.begun > 0 && !page.ended; label: page.begun && !page.ended ? "End the test" : "Test"; tooltip: page.begun && !page.ended ? "The charts stay on what was measured" : "Everything is measured from now until you end it: averages, least and most (Ctrl+T)"; onClicked: page.test() }
                        UiButton { small: true; visible: page.begun > 0; label: "Copy"; tooltip: "The result of these charts, as text"; onClicked: { Sys.copyText(page.results()); page.told("Copied", false) } }
                        Repeater { model: page.say.ranges; UiButton { required property var modelData; small: true; label: modelData[1]; primary: !page.begun && page.range === modelData[0]; onClicked: { page.begun = 0; page.ended = 0; page.range = modelData[0]; Keep.set("range", modelData[0]) } } }
                    }
                }
                Flow {          // not a Grid: the last one alone takes the whole row, and would widen a column
                    id: grid
                    width: parent.width
                    spacing: 12
                    Repeater {
                        model: page.charts
                        Rectangle {
                            id: card
                            required property var modelData
                            required property int index
                            readonly property var first: { page.n; return page.board.at(modelData.device + "/" + modelData.keys[0]) }
                            // what it draws is of the last time it was in sight, and waits for the page to stop: a hundred charts cost what is seen
                            readonly property bool near: page.near(card)
                            property var period: page.period
                            property int c: 0
                            function follow() { if (near && period !== page.period && !(flick.moving && c)) { period = page.period; c++ } }
                            onNearChanged: follow()
                            Component.onCompleted: { period = null; follow() }
                            Connections { target: page; function onPeriodChanged() { card.follow() } }
                            Connections { target: flick; function onMovingChanged() { card.follow() } }
                            readonly property var over: { c; return page.said(modelData.device + "/" + modelData.keys[0]) }
                            readonly property bool stays: page.kept.includes(modelData.id)
                            readonly property int rest: page.charts.length % page.shape.columns
                            readonly property int beside: index >= page.charts.length - rest ? rest : page.shape.columns          // the last row is shared by those in it
                            width: Math.floor((grid.width - (beside - 1) * grid.spacing) / beside); height: page.shape.height
                            radius: Ui.cardRadius; color: Ui.raised
                            Txt { id: title; x: 14; y: 10; width: Math.min(implicitWidth, card.width - now.width - 70); text: (page.several ? card.modelData.device + ": " : "") + card.modelData.title; color: Ui.subtext; font.pixelSize: 12 }
                            Txt { x: 14; y: 27; width: card.width - 28; text: card.over.average === undefined ? "" : "average " + page.say.value(card.first.kind, card.over.average) + ",  least " + page.say.value(card.first.kind, card.over.low) + ",  most " + page.say.value(card.first.kind, card.over.top); color: Ui.subtext; font.pixelSize: 11 }
                            Tool { anchors { right: parent.right; rightMargin: 6 } y: 2; icon: "\u{F0403}"; on: card.stays; hint: on ? "No longer keep it" : "Keep it here, whatever else is chosen"; onHit: page.keep(card.modelData.id) }
                            Txt { id: now; anchors { right: parent.right; rightMargin: 42 } y: 7; text: { page.n; return card.modelData.keys.slice(0, 2).map(k => { const r = page.board.at(card.modelData.device + "/" + k); return page.say.value(r.kind, r.value) }).join("   ") } font.bold: true; color: page.say.ink(card.first.state || 0) }
                            Chart {
                                anchors { fill: parent; topMargin: 46; leftMargin: 6; rightMargin: 6; bottomMargin: 4 }
                                padL: 64
                                fixedMin: card.modelData.from !== undefined ? card.modelData.from : NaN
                                fixedMax: card.modelData.to !== undefined ? card.modelData.to : NaN
                                series: { if (!card.c) return []; return card.modelData.keys.filter(k => !page.old || page.board.kept(card.modelData.device + "/" + k)).map((k, i) => ({ label: card.modelData.keys.length > 1 ? k.split("/")[0] : "", color: i === 0 ? page.say.tint(card.first.kind) : page.inks.filter(c => !Qt.colorEqual(c, page.say.tint(card.first.kind)))[(i - 1) % (page.inks.length - 1)], points: page.points(card.modelData.device + "/" + k) })) }
                                from: card.period ? card.period.from : NaN; to: card.period ? card.period.to : NaN
                                moment: page.moment
                                onLooked: t => page.moment = t
                                format: v => page.say.value(card.first.kind, v)
                                seconds: true
                                gap: page.old ? 0 : 75
                                least: page.say.least(card.first.kind)
                                visible: !lost.visible
                            }
                            Txt { id: lost; anchors.centerIn: parent; visible: { page.n; return page.old && !card.modelData.keys.some(k => page.board.kept(card.modelData.device + "/" + k)) } text: "Only its last hour is kept"; color: Ui.subtext; font.pixelSize: 12 }
                        }
                    }
                }
                Rectangle {          // each thread, by core
                    id: threads
                    visible: page.chosen.includes("Processor")
                    width: parent.width; height: visible ? cells.y + cells.height + 14 : 0
                    radius: Ui.cardRadius; color: Ui.raised
                    readonly property bool near: page.near(threads)
                    property int n: 0
                    Connections { target: page; enabled: threads.near && !flick.moving; function onNChanged() { threads.n++ } }
                    onNearChanged: n++
                    readonly property var clocks: { n; return visible ? page.board.of("Cores") : [] }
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
                                readonly property var one: { threads.n; return page.board.values("Threads/Thread " + index + "/load", 60) }
                                readonly property var two: { threads.n; return page.board.values("Threads/Thread " + (index + threads.cores) + "/load", 60) }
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
                    id: more
                    visible: page.device !== ""
                    width: parent.width; height: facts.height + 28
                    radius: Ui.cardRadius; color: Ui.raised
                    Grid {
                        id: facts
                        x: 14; y: 14
                        width: parent.width - 28
                        columns: Math.max(2, Math.floor(width / 190))
                        rowSpacing: 12; columnSpacing: 10
                        readonly property var all: { page.n; return page.device === "" ? [] : page.board.of(page.device).concat(page.device === "Processor" ? page.board.of("Waiting").map(r => Object.assign({}, r, { name: "Waited " + r.name.toLowerCase() })) : []) }
                        Repeater {
                            model: facts.all.length          // the same ones stay, with new numbers in them
                            Column {
                                id: fact
                                required property int index
                                readonly property var modelData: facts.all[index] || ({})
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
