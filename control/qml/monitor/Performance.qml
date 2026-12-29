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
    Timer { interval: 30000; repeat: true; triggeredOnStart: true; running: page.visible; onTriggered: page.board.lookBack(Math.max(3600, page.begun ? Date.now() / 1000 - page.begun : page.range)) }          // what happened meanwhile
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
    readonly property var inks: ["power", "net", "cpu", "gpu", "memory", "disk", "board"].map(k => Ui.parts[k])
    function ink(d, i) { const own = say.part(d); return i === 0 ? own : inks.filter(c => c !== own)[(i - 1) % (inks.length - 1)] }          // the part's own first, and always the same after it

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
                tint: page.say.part(modelData); worth: full > 0 ? 0 : page.say.least(at.kind)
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
                        Panel {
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
                            
                            Txt { id: title; x: 14; y: 10; width: Math.min(implicitWidth, card.width - now.width - 70); text: (page.several ? card.modelData.device + ": " : "") + card.modelData.title; color: Ui.subtext; font.pixelSize: 12 }
                            Row {          // which line is which
                                id: legend
                                visible: card.modelData.keys.length > 1
                                x: 14; y: 27; spacing: 12
                                Repeater {
                                    model: legend.visible ? card.modelData.keys : []
                                    Row {
                                        id: entry
                                        required property string modelData
                                        required property int index
                                        spacing: 5
                                        Rectangle { width: 8; height: 8; radius: 2; anchors.verticalCenter: parent.verticalCenter; color: page.ink(card.modelData.device, entry.index) }
                                        Txt { text: (page.width > 1100 || card.modelData.keys.length < 4 ? entry.modelData.split("/")[0].replace("Average of the cores", "Average") : String(entry.index + 1)) + " "; color: Ui.subtext; font.pixelSize: 11 }
                                    }
                                }
                            }
                            Txt { visible: !legend.visible; x: 14; y: 27; width: card.width - 28; text: card.over.average === undefined ? "" : "average " + page.say.value(card.first.kind, card.over.average) + ",  least " + page.say.value(card.first.kind, card.over.low) + ",  most " + page.say.value(card.first.kind, card.over.top); color: Ui.subtext; font.pixelSize: 11 }
                            Tool { anchors { right: parent.right; rightMargin: 6 } y: 2; icon: "\u{F0403}"; on: card.stays; hint: on ? "No longer keep it" : "Keep it here, whatever else is chosen"; onHit: page.keep(card.modelData.id) }
                            Txt { id: now; anchors { right: parent.right; rightMargin: 42 } y: 7; text: { page.n; return card.modelData.keys.slice(0, 2).map(k => { const r = page.board.at(card.modelData.device + "/" + k); return page.say.value(r.kind, r.value) }).join("   ") } font.bold: true; color: page.say.ink(card.first.state || 0) }
                            Chart {
                                anchors { fill: parent; topMargin: 46; leftMargin: 6; rightMargin: 6; bottomMargin: 4 }
                                padL: 64
                                band: card.first.kind === "clock"; marks: page.board.marks
                                fixedMin: card.modelData.from !== undefined ? card.modelData.from : NaN
                                fixedMax: card.modelData.to !== undefined ? card.modelData.to : NaN
                                series: { if (!card.c) return []; return card.modelData.keys.filter(k => !page.old || page.board.kept(card.modelData.device + "/" + k)).map((k, i) => ({ label: card.modelData.keys.length > 1 ? k.split("/")[0] : "", color: page.ink(card.modelData.device, i), points: page.points(card.modelData.device + "/" + k) })) }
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
                Panel {          // the cores over time: a row each, the darker the busier
                    id: threads
                    visible: page.chosen.includes("Processor") && dies.length > 0
                    width: parent.width; height: visible ? map.y + map.height + 34 : 0
                    readonly property bool near: page.near(threads)
                    property int n: 0
                    Connections { target: page; enabled: threads.near && !flick.moving; function onCChanged() { threads.n++ } }
                    onNearChanged: n++
                    // [{name, clock, keys}], and the rows where another chiplet begins
                    readonly property var dies: {
                        page.devices
                        const cores = page.board.of("Cores"), all = cores.length ? cores : page.board.of("Threads"), two = page.board.of("Threads").length >= cores.length * 2
                        return all.map((r, i) => ({ name: r.name, die: r.name.split(", ")[1] || "", clock: cores.length ? r.key : "", keys: cores.length && two ? ["Threads/Thread " + i + "/load", "Threads/Thread " + (i + cores.length) + "/load"] : ["Threads/Thread " + i + "/load"] }))
                    }
                    readonly property real tall: dies.length > 24 ? 11 : 17
                    function rowAt(i) { let y = i * (tall + 2); for (let k = 1; k <= i; ++k) if (dies[k].die !== dies[k - 1].die) y += 12; return y }
                    readonly property var span: { n; const now = page.ended || Date.now() / 1000, most = Math.min(3600, page.period.to - page.period.from); return { from: now - most, to: now } }
                    readonly property int columns: Math.max(20, Math.floor((width - 150) / 6))
                    readonly property var seen: { n; return visible && near ? page.board.rows(dies.map(d => d.keys), span.from, span.to, Math.min(columns, Math.floor(span.to - span.from))) : [] }
                    Txt { x: 14; y: 10; text: "Each core over time" + (page.old ? ", its last hour" : "") + ": the stronger, the busier"; color: Ui.subtext; font.pixelSize: 12 }
                    Row {          // what a color means
                        anchors { right: parent.right; rightMargin: 14 } y: 10; spacing: 6
                        Txt { text: "0 %"; color: Ui.subtext; font.pixelSize: 11 }
                        Row { anchors.verticalCenter: parent.verticalCenter; Repeater { model: 12; Rectangle { required property int index; width: 9; height: 9; color: map.ink(index / 11) } } }
                        Txt { text: "100 %"; color: Ui.subtext; font.pixelSize: 11 }
                    }
                    Repeater {
                        model: threads.dies.length
                        Item {
                            id: label
                            required property int index
                            readonly property var d: threads.dies[index] || ({ name: "", die: "", clock: "" })
                            readonly property bool begins: index === 0 || threads.dies[index - 1]?.die !== d.die
                            y: map.y + threads.rowAt(index); width: threads.width; height: threads.tall
                            Txt { x: 14; width: 50; height: parent.height; visible: label.begins && label.d.die !== ""; text: label.d.die; font.pixelSize: 10; color: Ui.subtext }
                            Txt { x: 56; width: 20; height: parent.height; horizontalAlignment: Text.AlignRight; text: label.index; font.pixelSize: 10; color: Ui.subtext }
                            Txt { anchors { right: parent.right; rightMargin: 14 } height: parent.height; font.pixelSize: 11; text: { threads.n; const c = label.d.clock ? page.board.at(label.d.clock).value : undefined; return c === undefined ? "" : (c / 1000).toFixed(2) + " GHz" } }
                        }
                    }
                    Canvas {
                        id: map
                        x: 84; y: 36; width: threads.width - 84 - 74; height: threads.dies.length ? threads.rowAt(threads.dies.length - 1) + threads.tall : 0
                        function ink(v) { return Ui.mix(Ui.mix(Ui.raised, Ui.text, 0.06), Ui.parts.cpu, Math.pow(v, 0.7)) }          // what is little is still seen
                        property var inks: []
                        Connections { target: threads; function onSeenChanged() { map.requestPaint() } }
                        Connections { target: Ui; function onThemeChanged() { map.inks = []; map.requestPaint() } }
                        onPaint: {
                            const g = getContext("2d"), l = threads.seen
                            g.reset()
                            if (!l.length) return
                            if (!inks.length) { const all = []; for (let i = 0; i <= 20; ++i) all.push(String(ink(i / 20))); inks = all }
                            const n = l[0].length, w = width / n
                            for (let r = 0; r < l.length; ++r) {
                                const y = threads.rowAt(r)
                                for (let c = 0; c < n; ++c) { const v = l[r][c]; if (v < 0) continue; g.fillStyle = inks[Math.round(Math.min(100, v) / 5)]; g.fillRect(c * w, y, w - (w > 4 ? 1 : 0), threads.tall) }
                            }
                        }
                        MouseArea {
                            id: mapOver
                            anchors.fill: parent; hoverEnabled: true
                            readonly property var at: {
                                const l = threads.seen
                                if (!containsMouse || !l.length) return null
                                let r = 0
                                while (r + 1 < l.length && threads.rowAt(r + 1) <= mouseY) ++r
                                const c = Math.min(l[0].length - 1, Math.max(0, Math.floor(mouseX / width * l[0].length)))
                                return { row: r, v: l[r][c], t: threads.span.from + (c + 0.5) / l[0].length * (threads.span.to - threads.span.from) }
                            }
                            onAtChanged: page.moment = at ? at.t : NaN
                        }
                        Rectangle {          // what is under the pointer
                            visible: mapOver.at !== null && mapOver.at.v >= 0
                            x: Math.min(map.width - width, mapOver.mouseX + 12); y: Math.max(0, mapOver.mouseY - 30)
                            width: whatIs.implicitWidth + 16; height: 24; radius: 6; color: Ui.raised; border.width: 1; border.color: Ui.overlay
                            Txt { id: whatIs; anchors.centerIn: parent; font.pixelSize: 11; text: mapOver.at ? threads.dies[mapOver.at.row].name + ": " + Math.round(mapOver.at.v) + " % at " + Qt.formatDateTime(new Date(mapOver.at.t * 1000), "HH:mm:ss") : "" }
                        }
                    }
                    Repeater {
                        model: [0, 0.25, 0.5, 0.75, 1]
                        Txt { required property real modelData; y: map.y + map.height + 6; x: map.x + map.width * modelData - (modelData === 0 ? 0 : modelData === 1 ? width : width / 2); font.pixelSize: 10; color: Ui.subtext; text: Qt.formatDateTime(new Date((threads.span.from + (threads.span.to - threads.span.from) * modelData) * 1000), "HH:mm:ss") }
                    }
                }
                Panel {          // everything else it says
                    id: more
                    visible: page.device !== ""
                    width: parent.width; height: facts.height + 28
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
