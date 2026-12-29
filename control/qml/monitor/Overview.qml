pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Shapes
import BArch.Ui
import BArch.Kit

// the machine as it is inside the case, with what it does and the power that goes through it, now.
// What a machine does not say (Windows: the board's fans; no power supply on a cable) is not drawn
Flickable {
    id: page
    required property var board          // Board
    required property var say          // Say
    property var parts: []          // Hardware's, for the names
    property bool live: false          // things move only while the window is the one in use
    signal hit(string device)
    contentWidth: stage.width; contentHeight: stage.height
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    ScrollBar.vertical: Bar {}
    ScrollBar.horizontal: Bar {}

    // ---- the numbers
    property int n: 0
    Connections { target: page.board; enabled: page.visible; function onChanged() { page.n++ } }
    onVisibleChanged: n++
    function at(key) { n; return board.at(key) }
    function num(key) { const v = at(key).value; return v === undefined ? NaN : v }
    function told(key) { const r = at(key); return r.value === undefined ? "" : say.value(r.kind, r.value) }
    function whole(kind, v) { return isNaN(v) ? "" : Math.round(v) + (kind === "temp" ? " °C" : kind === "watt" ? " W" : kind === "load" ? " %" : "") }
    function ink(key) { return say.ink(at(key).state || 0) }
    function named(title) { const p = parts.find(p => p.title === title); return p ? p.about : "" }
    readonly property var devices: board.devices
    readonly property string gpu: { n; return board.machine.gpuName || "" }
    readonly property var disks: devices.filter(d => board.at(d + "/Read/rate").key)
    readonly property var networks: devices.filter(d => d.startsWith("Network"))
    readonly property string wires: devices.find(d => d.startsWith("Graphics cable")) || ""
    readonly property bool psu: devices.includes("Power supply")
    readonly property bool ups: devices.includes("UPS")
    readonly property var fans: { devices; return board.of("Board").filter(r => r.kind === "fan").map(r => r.key) }
    readonly property real out: num("Power supply/Given to the PC/watt")
    readonly property real wall: num("Power supply/Taken from the wall/watt")
    readonly property real cpuW: num("Processor/Power/watt")
    readonly property real gpuW: num(gpu + "/Power/watt")
    readonly property real restW: isNaN(out) ? NaN : Math.max(0, out - (cpuW || 0) - (gpuW || 0))
    // the cores by chiplet: [{name, cores: [{key, a, b}]}]; a machine whose cores do not say has its threads
    readonly property var dies: {
        devices
        const cores = board.of("Cores"), l = []
        const all = cores.length ? cores : board.of("Threads"), twice = cores.length > 0 && board.of("Threads").length >= cores.length * 2
        all.forEach((r, i) => {
            const name = r.name.includes(", ") ? r.name.split(", ")[1] : ""
            let d = l.find(d => d.name === name)
            if (!d) { d = { name: name, cores: [] }; l.push(d) }
            d.cores.push({ index: i, clock: cores.length ? r.key : "", a: "Threads/Thread " + i + "/load", b: twice ? "Threads/Thread " + (i + cores.length) + "/load" : "" })
        })
        return l
    }
    property real clock: 0
    Timer { interval: 33; repeat: true; running: page.live && page.visible; property real was: 0; onRunningChanged: was = 0; onTriggered: { const t = Date.now() / 1000; if (was) page.clock += Math.min(0.2, t - was); was = t } }

    component Title: Txt { color: Ui.subtext; font.pixelSize: 11; font.bold: true }
    component Small: Txt { color: Ui.subtext; font.pixelSize: 11 }
    component Big: Txt { font.pixelSize: 24; font.bold: true }
    // a part that can be opened
    component Part: Rectangle {
        id: part
        property string device
        property string hint
        property color tint: Ui.subtext
        radius: 10
        color: Ui.raised
        border.width: over.containsMouse ? 2 : 1
        border.color: over.containsMouse ? tint : Ui.mix(Ui.surface, tint, 0.35)
        Behavior on border.color { ColorAnimation { duration: Ui.quick } }
        MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.hit(part.device) }
        Tip { text: part.hint; when: over.containsMouse && part.hint !== "" }
    }
    // the warmth around what works hard
    component Glow: Shape {
        id: glow
        property color tint
        property real much: 0
        opacity: Math.min(1, much)
        Behavior on opacity { NumberAnimation { duration: 600 } }
        ShapePath {
            strokeWidth: -1
            fillGradient: RadialGradient { centerX: glow.width / 2; centerY: glow.height / 2; focalX: centerX; focalY: centerY; centerRadius: Math.max(glow.width, glow.height) / 2; GradientStop { position: 0; color: Ui.alpha(glow.tint, Ui.dark ? 0.55 : 0.4) } GradientStop { position: 1; color: Ui.alpha(glow.tint, 0) } }
            PathRectangle { width: glow.width; height: glow.height }
        }
    }

    Item {
        id: stage
        width: Math.max(page.width, 980); height: Math.max(page.height, 660)

        // ---- the board
        Rectangle {
            id: pcb
            width: parent.width; height: parent.height - (page.psu || page.ups ? power.height + 46 : 0)
            radius: 16
            color: Ui.dark ? Ui.mix(Ui.base, "#000000", 0.28) : Ui.mix(Ui.base, "#1c2740", 0.06)
            border.width: 1; border.color: Ui.mix(Ui.surface, Ui.overlay, 0.5)
            readonly property real pad: 20
            readonly property real lane: 30          // where the processor's cable goes up
            readonly property real upper: height * 0.6
            Shape {          // its copper: from the processor to what it talks to
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeWidth: 1; strokeColor: Ui.alpha(Ui.text, Ui.dark ? 0.1 : 0.12); fillColor: "transparent"
                    PathSvg {
                        path: {
                            let d = ""
                            const run = (y, n) => { for (let i = 0; i < n; ++i) d += "M" + (cpu.x + cpu.width) + " " + (y + i * 5) + " H" + sticks.x + " " }
                            run(cpu.y + 40, 14)
                            run(cpu.y + cpu.height - 130, 12)
                            for (let i = 0; i < 16; ++i) { const x = cpu.x + cpu.width * 0.42 + i * 6; d += "M" + x + " " + (cpu.y + cpu.height) + " V" + card.y + " " }
                            for (let i = 0; i < 6; ++i) { const y = cpu.y + cpu.height + 6 + i * 4; if (y < card.y - 3) d += "M" + (cpu.x + cpu.width * 0.75) + " " + y + " H" + (side.x + 20 + i * 5) + " " }
                            return d
                        }
                    }
                }
            }
            Repeater { model: 4; Rectangle { required property int index; width: 9; height: 9; radius: 5; x: index % 2 ? pcb.width - 15 : 6; y: index > 1 ? pcb.height - 15 : 6; color: "transparent"; border.width: 2; border.color: Ui.alpha(Ui.text, 0.18) } }

            // ---- the processor
            Glow { x: cpu.x - 70; y: cpu.y - 70; width: cpu.width + 140; height: cpu.height + 140; tint: Ui.parts.cpu; much: (page.cpuW || 0) / 200 }
            Row { x: cpu.x - 18; y: cpu.y + 16; Column { spacing: 5; Repeater { model: Math.max(0, Math.floor((cpu.height - 32) / 17)); Rectangle { width: 12; height: 12; radius: 2; color: Ui.alpha(Ui.text, 0.1); border.width: 1; border.color: Ui.alpha(Ui.text, 0.12) } } } }          // its phases
            Part {
                id: cpu
                device: "Processor"
                tint: Ui.parts.cpu
                x: pcb.pad + pcb.lane + 14; y: pcb.pad; width: Math.round(parent.width * 0.47); height: pcb.upper - pcb.pad
                Title { x: 16; y: 12; text: "PROCESSOR" }
                Small { x: 16; y: 28; width: parent.width - cpuNow.width - 40; text: page.named("Processor") }
                Row {
                    id: cpuNow
                    anchors { right: parent.right; rightMargin: 16 } y: 10
                    spacing: 18
                    Big { text: page.whole("load", page.num("Processor/All of it/load")) }
                    Big { visible: text !== ""; text: page.whole("temp", page.num("Processor/Tctl, what the fans follow/temp")); color: page.ink("Processor/Tctl, what the fans follow/temp") }
                    Big { visible: text !== ""; text: page.whole("watt", page.cpuW) }
                    Big { visible: text !== ""; text: { const v = page.num("Processor/Fastest core/clock"); return isNaN(v) ? "" : (v / 1000).toFixed(2) + " GHz" } }
                }
                Row {
                    id: dies
                    anchors { fill: parent; margins: 16; topMargin: 54; bottomMargin: 34 }
                    spacing: 12
                    Repeater {
                        model: page.dies
                        Rectangle {          // a chiplet
                            id: die
                            required property var modelData
                            readonly property var heat: { page.n; return page.board.of("Processor").find(r => r.kind === "temp" && modelData.name !== "" && r.name.startsWith(modelData.name)) }
                            readonly property int columns: Math.max(2, Math.ceil(Math.sqrt(modelData.cores.length * 1.8)))
                            readonly property int rows: Math.ceil(modelData.cores.length / columns)
                            width: (dies.width - (page.dies.length - 1) * dies.spacing) / page.dies.length; height: dies.height
                            radius: 6
                            color: Ui.mix(Ui.raised, Ui.text, Ui.dark ? 0.05 : 0.035)
                            border.width: 1; border.color: Ui.alpha(Ui.text, 0.13)
                            Small { x: 10; y: 6; visible: text !== ""; text: die.heat ? die.heat.name : die.modelData.name }
                            Txt { anchors { right: parent.right; rightMargin: 10 } y: 5; font.pixelSize: 12; text: die.heat ? Math.round(die.heat.value) + " °C" : ""; color: page.say.ink(die.heat ? die.heat.state : 0) }
                            Grid {
                                id: cells
                                anchors { fill: parent; margins: 8; topMargin: 26 }
                                columns: die.columns; spacing: 5
                                Repeater {
                                    model: die.modelData.cores
                                    Rectangle {
                                        id: core
                                        required property var modelData
                                        readonly property real a: page.num(modelData.a) || 0
                                        readonly property real b: modelData.b ? page.num(modelData.b) || 0 : a
                                        readonly property real ghz: modelData.clock ? page.num(modelData.clock) / 1000 : NaN
                                        readonly property real much: Math.max(a, b) / 100
                                        width: (cells.width - (die.columns - 1) * 5) / die.columns; height: (cells.height - (die.rows - 1) * 5) / die.rows
                                        radius: 4
                                        color: Ui.mix(Ui.raised, Ui.parts.cpu, 0.07 + much * 0.38)
                                        border.width: 1; border.color: Ui.alpha(Ui.parts.cpu, Math.min(1, 0.12 + much * 0.7 + (ghz > 1 ? ghz / 10 : 0)))
                                        Behavior on color { ColorAnimation { duration: 500 } }
                                        Row {          // its two threads
                                            anchors { fill: parent; margins: 3 }
                                            spacing: 2
                                            Repeater {
                                                model: core.modelData.b ? 2 : 1
                                                Item {
                                                    id: half
                                                    required property int index
                                                    width: core.modelData.b ? (core.width - 8) / 2 : core.width - 6; height: core.height - 6
                                                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; radius: 2; height: Math.max(2, parent.height * (half.index ? core.b : core.a) / 100); color: Ui.parts.cpu; opacity: Ui.dark ? 0.8 : 0.7; Behavior on height { NumberAnimation { duration: 500; easing.type: Easing.OutCubic } } }
                                                }
                                            }
                                        }
                                        Txt { x: 6; y: 3; visible: core.height > 26; text: core.modelData.index; font.pixelSize: 10; opacity: 0.6 }
                                        Txt { anchors { right: parent.right; rightMargin: 6 } y: 3; visible: core.width > 46 && core.height > 26 && !isNaN(core.ghz); text: isNaN(core.ghz) ? "" : core.ghz.toFixed(1); font.pixelSize: 10; font.bold: core.ghz > 3 }
                                        MouseArea { id: coreOver; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.hit("Processor") }
                                        Tip { text: "Core " + core.modelData.index + ": " + Math.round(core.a) + " %" + (core.modelData.b ? " and " + Math.round(core.b) + " %" : "") + (isNaN(core.ghz) ? "" : ", " + core.ghz.toFixed(2) + " GHz"); when: coreOver.containsMouse }
                                    }
                                }
                            }
                        }
                    }
                }
                Rectangle {          // the die that talks to the rest
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 16; bottomMargin: 9 }
                    height: 18; radius: 4
                    color: Ui.mix(Ui.raised, Ui.text, Ui.dark ? 0.05 : 0.035); border.width: 1; border.color: Ui.alpha(Ui.text, 0.13)
                    Small { anchors.centerIn: parent; font.pixelSize: 10; text: ["the processor", "memory", "a disk"].map((w, i) => { const v = page.num("Waiting/For " + w + "/load"); return isNaN(v) ? "" : (i ? "for " : "waited for ") + w + " " + v.toFixed(1) + " %" }).filter(t => t).join("   ·   ") }
                }
            }

            // ---- the memory
            Item {
                id: sticks
                x: cpu.x + cpu.width + 40; y: pcb.pad; width: Math.round(parent.width * 0.16); height: cpu.height
                readonly property var said: { page.n; return page.board.of("Memory").filter(r => r.kind === "temp" && r.name.startsWith("Module")) }
                readonly property real used: { page.n; return (page.board.machine.memory || 0) / (page.board.machine.memoryAll || 1) }
                Repeater {
                    model: 4
                    Item {
                        id: slot
                        required property int index
                        readonly property var stick: sticks.said.find(r => r.name === "Module " + (index + 1))
                        readonly property bool here: stick !== undefined || !sticks.said.length
                        readonly property real gap: 9
                        x: index * (width + gap); width: (sticks.width - 3 * gap) / 4; height: sticks.height - 56
                        Rectangle { anchors.fill: parent; radius: 4; color: Ui.alpha(Ui.text, 0.05); border.width: 1; border.color: Ui.alpha(Ui.text, 0.13) }
                        Rectangle {
                            visible: slot.here
                            anchors { fill: parent; margins: 3 }
                            radius: 3; clip: true
                            color: Ui.mix(Ui.raised, Ui.parts.memory, 0.1); border.width: 1; border.color: Ui.alpha(Ui.parts.memory, 0.6)
                            Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1 } height: (parent.height - 2) * sticks.used; radius: 2; color: Ui.parts.memory; opacity: Ui.dark ? 0.6 : 0.5; Behavior on height { NumberAnimation { duration: 500 } } }
                            Column { anchors.centerIn: parent; spacing: 6; Repeater { model: Math.max(2, Math.floor((slot.height - 40) / 34)); Rectangle { width: slot.width * 0.42; height: 24; radius: 2; color: Ui.alpha(Ui.text, Ui.dark ? 0.5 : 0.62) } } }
                            Txt { anchors.horizontalCenter: parent.horizontalCenter; y: 3; visible: !!slot.stick; text: slot.stick ? Math.round(slot.stick.value) + "°" : ""; font.pixelSize: 11; font.bold: true; color: page.say.ink(slot.stick ? slot.stick.state : 0) }
                        }
                    }
                }
                Txt { y: parent.height - 48; text: Sys.size(page.board.machine.memory || 0); font.pixelSize: 19; font.bold: true }
                Small { y: parent.height - 22; width: parent.width; text: "of " + Sys.size(page.board.machine.memoryAll || 0) }
                MouseArea { id: sticksOver; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.hit("Memory") }
                Tip { text: "Memory: " + page.told("Memory/Used/data") + " used, " + page.told("Memory/Files kept in it/data") + " of files kept in it. " + page.named("Memory"); when: sticksOver.containsMouse }
            }

            // ---- disks and network
            Column {
                id: side
                x: sticks.x + sticks.width + 28; y: pcb.pad; width: parent.width - x - pcb.pad; height: cpu.height
                spacing: 10
                readonly property int many: page.disks.length + page.networks.length
                readonly property real each: Math.min(230, (height - (many - 1) * spacing) / Math.max(1, many))
                Repeater {
                    model: page.disks.concat(page.networks)
                    Part {
                        id: drive
                        required property string modelData
                        readonly property bool net: modelData.startsWith("Network")
                        readonly property real into: page.num(modelData + (net ? "/Received/rate" : "/Read/rate")) || 0
                        readonly property real from: page.num(modelData + (net ? "/Sent/rate" : "/Written/rate")) || 0
                        readonly property string heat: modelData + (net ? "/PHY/temp" : "/Temperature/temp")
                        readonly property real busy: net ? Math.max(into, from) / 125e6 * 100 : page.num(modelData + "/Time with work/load") || 0
                        device: modelData
                        tint: net ? Ui.parts.net : Ui.parts.disk
                        width: side.width; height: side.each
                        Rectangle {          // the screw of an M.2, or the port
                            x: -5; anchors.verticalCenter: parent.verticalCenter; width: 9; height: Math.min(34, parent.height * 0.5); radius: 2; color: Ui.mix(Ui.raised, drive.tint, 0.5)
                        }
                        Rectangle { id: led; x: 16; y: 16; width: 7; height: 7; radius: 4; color: drive.tint; opacity: drive.busy > 0.5 ? (page.live ? 0.55 + 0.45 * Math.sin(page.clock * 14) : 1) : 0.25 }
                        Txt { x: 30; y: 9; width: parent.width - 90; text: drive.modelData.replace("Network ", ""); font.pixelSize: 12; font.bold: true }
                        Txt { anchors { right: parent.right; rightMargin: 14 } y: 9; font.pixelSize: 12; text: page.whole("temp", page.num(drive.heat)); color: page.ink(drive.heat) }
                        Row {
                            x: 16; y: 32; spacing: 14
                            Txt { width: (drive.width - 46) / 2; font.pixelSize: 13; text: (drive.net ? "\u2193 " : "R ") + page.say.value("rate", drive.into); opacity: drive.into >= 1024 ? 1 : 0.45 }
                            Txt { width: (drive.width - 46) / 2; font.pixelSize: 13; text: (drive.net ? "\u2191 " : "W ") + page.say.value("rate", drive.from); opacity: drive.from >= 1024 ? 1 : 0.45 }
                        }
                        Spark { visible: drive.height > 84; anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 16; rightMargin: 14; bottomMargin: 18 } height: drive.height - 78; color: drive.tint; full: 0; values: { page.n; return page.board.values(drive.modelData + (drive.net ? "/Received/rate" : "/Read/rate"), 90) } second: { page.n; return page.board.values(drive.modelData + (drive.net ? "/Sent/rate" : "/Written/rate"), 90) } }
                        Level { anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 16; rightMargin: 14; bottomMargin: 10 } height: 4; tint: drive.tint; part: drive.busy / 100 }
                    }
                }
            }

            // ---- the graphics card
            Glow { visible: card.visible; x: card.x - 60; y: card.y - 60; width: card.width + 120; height: card.height + 120; tint: Ui.parts.gpu; much: (page.gpuW || 0) / 450 }
            Rectangle { visible: card.visible; x: card.x + 90; y: card.y - 7; width: card.width * 0.5; height: 9; radius: 2; color: Ui.mix(Ui.raised, "#d9a83a", 0.7) }          // its contacts, in the slot
            Part {
                id: card
                visible: page.gpu !== ""
                device: page.gpu
                tint: Ui.parts.gpu
                x: cpu.x; y: pcb.upper + 26; width: Math.round(parent.width * 0.64) - 20; height: parent.height - y - pcb.pad
                Rectangle { x: -14; y: -10; width: 7; height: parent.height + 20; radius: 2; color: Ui.mix(Ui.raised, Ui.text, 0.28) }          // the bracket
                Row {
                    id: blades
                    readonly property real d: Math.min(parent.height - 28, (parent.width * 0.52 - 20) / 3)
                    x: 16; anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    Repeater { model: 3; Fan { required property int index; width: blades.d; height: blades.d; blades: 11; tint: Ui.parts.gpu; clock: page.clock; rpm: page.num(page.gpu + "/Fan " + (index === 1 ? 2 : 1) + "/fan") || 0 } }          // three, and it tells of two: the outer ones go together
                }
                Column {
                    id: cardSays
                    anchors { left: blades.right; leftMargin: 20; right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                    spacing: 7
                    Item {
                        width: parent.width; height: 34
                        Title { text: page.gpu.toUpperCase(); width: parent.width - cardNow.width - 8 }
                        Small { y: 16; width: parent.width - cardNow.width - 8; text: page.board.slowed && page.num(page.gpu + "/Core/load") > 50 ? page.board.slowed : page.told(page.gpu + "/Core clock/clock") }
                        Row { id: cardNow; anchors.right: parent.right; spacing: 14; Big { text: page.whole("load", page.num(page.gpu + "/Core/load")) } Big { text: page.whole("temp", page.num(page.gpu + "/Temperature/temp")); color: page.ink(page.gpu + "/Temperature/temp") } }
                    }
                    component Gauge: Item {
                        id: gauge
                        property string label
                        property string key
                        readonly property var r: page.at(key)
                        width: cardSays.width; height: 21; visible: r.value !== undefined
                        Small { text: gauge.label }
                        Txt { anchors.right: parent.right; font.pixelSize: 11; text: gauge.r.value === undefined ? "" : page.say.value(gauge.r.kind, gauge.r.value) + (gauge.r.high ? " of " + page.say.value(gauge.r.kind, gauge.r.high) : ""); color: page.say.ink(gauge.r.state || 0) }
                        Level { y: 16; width: parent.width; tint: Ui.parts.gpu; part: gauge.r.value === undefined ? 0 : gauge.r.value / (gauge.r.high || 100) }
                    }
                    Gauge { label: "Power"; key: page.gpu + "/Power/watt" }
                    Gauge { label: "Memory"; key: page.gpu + "/Memory used/data" }
                    Gauge { visible: r.value !== undefined && card.height > 150; label: "Memory controller"; key: page.gpu + "/Memory controller/load" }
                }
            }

            // ---- the chipset and the fans of the case
            Part {
                id: rest
                visible: page.devices.includes("Board")
                device: "Board"
                tint: Ui.parts.board
                x: page.gpu !== "" ? card.x + card.width + 28 : cpu.x; y: card.y; width: parent.width - x - pcb.pad; height: card.height
                readonly property var chips: { page.n; return page.board.of("Board").filter(r => r.kind === "temp" && r.name.startsWith("Chipset")) }
                Title { x: 16; y: 12; text: "BOARD" }
                Small { x: 16; y: 28; width: parent.width - 32 - chipsNow.width; text: page.named("Board") }
                Txt { id: chipsNow; anchors { right: parent.right; rightMargin: 16 } y: 12; font.pixelSize: 13; text: (rest.chips.length ? "chipset  " : "") + rest.chips.map(r => Math.round(r.value) + "°").join("  "); color: page.say.ink(Math.max(0, ...rest.chips.map(r => r.state))) }
                Row {
                    id: caseFans
                    readonly property int many: page.fans.length
                    readonly property real d: Math.min(parent.height - 84, (rest.width - 32 - (many - 1) * 10) / Math.max(1, many))
                    x: 16; y: 48 + (rest.height - 48 - 14 - d - 18) / 2
                    spacing: 10
                    Repeater {
                        model: page.fans
                        Column {
                            id: one
                            required property string modelData
                            readonly property var r: page.at(modelData)
                            width: caseFans.d; spacing: 5
                            Fan { width: parent.width; height: width; frame: true; clock: page.clock; rpm: one.r.value || 0; tint: Ui.parts.board; HoverHandler { id: fanOver } Tip { text: one.r.name + ": " + page.say.value("fan", one.r.value); when: fanOver.hovered } }
                            Small { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: Math.round(one.r.value || 0); font.pixelSize: 11 }
                        }
                    }
                }
            }
        }

        // ---- the power: from the wall to each part
        Item {
            id: power
            visible: page.psu || page.ups
            readonly property real mid: height / 2
            y: parent.height - height; width: parent.width; height: 148
            Part {
                id: socket
                device: page.ups ? "UPS" : "Power supply"
                tint: Ui.parts.power
                x: 0; anchors.verticalCenter: parent.verticalCenter; width: 92; height: 104
                Glyph { anchors.horizontalCenter: parent.horizontalCenter; y: 14; font.pixelSize: 30; color: Ui.parts.power; text: "\u{F0427}" }
                Txt { anchors.horizontalCenter: parent.horizontalCenter; y: 52; font.bold: true; text: isNaN(page.wall) ? "Wall" : page.whole("watt", page.wall) }
                Small { anchors.horizontalCenter: parent.horizontalCenter; y: 72; text: page.told("UPS/From the wall/volt").replace(/\.\d+/, "") || "wall" }
            }
            Part {
                id: battery
                visible: page.ups
                device: "UPS"
                tint: Ui.parts.power
                x: socket.width + 48; width: Math.round(power.width * 0.17); height: parent.height
                readonly property real charge: page.num("UPS/Battery charge/load")
                Title { x: 14; y: 12; text: "UPS" }
                Txt { anchors { right: parent.right; rightMargin: 14 } y: 11; font.pixelSize: 12; text: page.whole("temp", page.num("UPS/Temperature/temp")) }
                Rectangle {          // its battery
                    id: cell
                    x: 14; y: 36; width: parent.width - 34; height: 40; radius: 6; color: "transparent"; border.width: 2; border.color: Ui.alpha(Ui.text, 0.28)
                    Rectangle { x: 4; y: 4; height: parent.height - 8; radius: 3; width: (parent.width - 8) * Math.max(0, Math.min(1, (battery.charge || 0) / 100)); color: battery.charge < 40 ? Ui.red : Ui.parts.power; opacity: 0.55 }
                    Rectangle { x: parent.width + 1; anchors.verticalCenter: parent.verticalCenter; width: 4; height: 14; radius: 2; color: Ui.alpha(Ui.text, 0.28) }
                    Txt { anchors.centerIn: parent; font.pixelSize: 13; font.bold: true; text: page.whole("load", battery.charge) + "  " + page.told("UPS/Battery/volt").replace(/(\.\d)\d/, "$1") }
                }
                Small { x: 14; y: 88; text: "Load" }
                Txt { anchors { right: parent.right; rightMargin: 14 } y: 87; font.pixelSize: 13; font.bold: true; text: page.whole("load", page.num("UPS/Load/load")); color: page.ink("UPS/Load/load") }
                Level { x: 14; y: 112; width: parent.width - 28; height: 7; tint: page.at("UPS/Load/load").state ? page.ink("UPS/Load/load") : Ui.parts.power; part: page.num("UPS/Load/load") / 100; notch: 0.9 }
            }
            Part {
                id: supply
                visible: page.psu
                device: "Power supply"
                tint: Ui.parts.power
                x: page.ups ? battery.x + battery.width + 48 : socket.width + 48; width: Math.round(power.width * 0.24); height: parent.height
                Title { x: 14; y: 12; text: "POWER SUPPLY" }
                Big { x: 14; y: 28; font.pixelSize: 28; text: page.whole("watt", page.out) }
                Small { x: 14; y: 63; text: { const e = page.num("Power supply/Efficiency/load"); return isNaN(e) ? "" : e.toFixed(1) + " % efficient" } }
                Fan { id: psuFan; anchors { right: parent.right; rightMargin: 12 } y: 12; width: 62; height: 62; blades: 7; tint: Ui.parts.power; clock: page.clock; rpm: page.num("Power supply/Fan/fan") || 0 }
                Row { anchors { right: psuFan.left; rightMargin: 12 } y: 12; Txt { font.pixelSize: 12; text: page.whole("temp", page.num("Power supply/Temperature/temp")); color: page.ink("Power supply/Temperature/temp") } }
                Row {          // what each of its voltages carries
                    id: rails
                    x: 14; y: 94; spacing: 8
                    Repeater {
                        model: ["12 V", "5 V", "3.3 V"]
                        Column {
                            id: rail
                            required property string modelData
                            readonly property real w: page.num("Power supply/" + modelData + "/volt") * page.num("Power supply/" + modelData + "/amp")
                            width: (supply.width - 28 - 16) / 3; spacing: 4
                            Item { width: parent.width; height: 14; Small { text: rail.modelData } Txt { anchors.right: parent.right; font.pixelSize: 11; text: page.whole("watt", rail.w) } }
                            Level { width: parent.width; tint: Ui.parts.power; part: (rail.w || 0) / (page.out || 1) }
                        }
                    }
                }
            }
            Part {          // where it all goes
                id: goes
                visible: page.psu
                device: "Power supply"
                tint: Ui.parts.power
                x: supply.x + supply.width + 48; width: parent.width - x; height: parent.height
                readonly property var l: [{ name: "Graphics", w: page.gpuW, c: Ui.parts.gpu }, { name: "Processor", w: page.cpuW, c: Ui.parts.cpu }, { name: "Board, fans, lights, USB", w: page.restW, c: Ui.parts.board }, { name: "Lost as heat", w: isNaN(page.wall) ? NaN : Math.max(0, page.wall - page.out), c: Ui.mix(Ui.raised, Ui.text, 0.28) }].filter(o => !isNaN(o.w))
                readonly property real all: l.reduce((s, o) => s + o.w, 0) || 1
                Title { x: 14; y: 12; text: "WHERE IT GOES" }
                Small { anchors { right: parent.right; rightMargin: 14 } y: 12; text: { const v = page.at("Power supply/Taken from the wall/watt"); return v.top === undefined ? "" : "most " + Math.round(v.top) + " W, average " + Math.round(v.average) + " W" } }
                Row {
                    x: 14; y: 34; spacing: 2
                    Repeater { model: goes.l.length; Rectangle { required property int index; readonly property var o: goes.l[index] || ({ w: 0, c: "transparent" }); width: Math.max(2, (goes.width - 28 - (goes.l.length - 1) * 2) * o.w / goes.all); height: 22; radius: 4; color: o.c; Behavior on width { NumberAnimation { duration: Ui.calm } } } }
                }
                Grid {
                    x: 14; y: 66; columns: goes.width > 330 ? 2 : 1; columnSpacing: 18; rowSpacing: 3
                    Repeater {
                        model: goes.l.length
                        Item {
                            id: share
                            required property int index
                            readonly property var o: goes.l[index] || ({ w: 0, c: "transparent", name: "" })
                            width: goes.width > 330 ? (goes.width - 46) / 2 : goes.width - 28; height: 17
                            Rectangle { y: 5; width: 8; height: 8; radius: 2; color: share.o.c }
                            Small { x: 14; width: parent.width - 60; height: 17; text: share.o.name }
                            Txt { anchors.right: parent.right; height: 17; font.pixelSize: 12; font.bold: true; text: Math.round(share.o.w) + " W" }
                        }
                    }
                }
                Spark { anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 14; bottomMargin: 8 } height: 34; color: Ui.parts.power; full: 0; slots: 300; values: { page.n; return page.board.values("Power supply/Taken from the wall/watt", 300) } }
            }
        }

        // ---- the cables, over it all
        Cable { visible: page.ups; clock: page.clock; watts: page.wall || 1; points: [[socket.x + socket.width, power.y + power.mid], [battery.x, power.y + power.mid]] }
        Cable { visible: page.psu; clock: page.clock; watts: page.wall || 1; points: [[page.ups ? battery.x + battery.width : socket.x + socket.width, power.y + power.mid], [supply.x, power.y + power.mid]] }
        Cable { visible: page.psu; clock: page.clock; watts: page.out || 1; points: [[supply.x + supply.width, power.y + power.mid], [goes.x, power.y + power.mid]] }
        Cable { visible: page.psu && !isNaN(page.cpuW); tint: Ui.parts.cpu; clock: page.clock; watts: page.cpuW; points: [[supply.x + 40, power.y], [supply.x + 40, power.y - 24], [pcb.pad + 4, power.y - 24], [pcb.pad + 4, cpu.y + cpu.height * 0.35], [cpu.x, cpu.y + cpu.height * 0.35]] }
        Cable { id: gpuCable; visible: page.psu && !isNaN(page.gpuW); tint: Ui.parts.gpu; clock: page.clock; watts: page.gpuW; readonly property real plug: card.x + card.width * 0.62; points: [[supply.x + supply.width * 0.55, power.y], [supply.x + supply.width * 0.55, power.y - 24], [plug, power.y - 24], [plug, card.y + card.height]] }
        Cable { visible: page.psu && rest.visible; tint: Ui.parts.board; clock: page.clock; watts: page.restW || 1; points: [[supply.x + supply.width - 26, power.y], [supply.x + supply.width - 26, power.y - 14], [rest.x + rest.width / 2, power.y - 14], [rest.x + rest.width / 2, rest.y + rest.height]] }
        Rectangle {          // the plug of the graphics card, with what each of its wires carries
            visible: page.wires !== "" && gpuCable.visible
            x: gpuCable.plug - width / 2; y: card.y + card.height - 8; width: 62; height: 22; radius: 4
            color: Ui.raised; border.width: 1; border.color: Ui.parts.gpu
            Row {
                anchors.centerIn: parent; spacing: 3
                Repeater {
                    model: 6
                    Rectangle {
                        id: pin
                        required property int index
                        readonly property var r: page.at(page.wires + "/Wire " + (index + 1) + "/amp")
                        width: 6; height: 14; radius: 2; color: Ui.alpha(Ui.text, 0.1)
                        Rectangle { anchors.bottom: parent.bottom; width: 6; radius: 2; height: Math.max(2, parent.height * Math.min(1, (pin.r.value || 0) / 9.5)); color: pin.r.state ? page.say.ink(pin.r.state) : Ui.parts.gpu }
                    }
                }
            }
            MouseArea { id: plugOver; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.hit(page.wires) }
            Tip { text: { page.n; return "What each wire of the graphics card's cable carries: " + [1, 2, 3, 4, 5, 6].map(i => page.told(page.wires + "/Wire " + i + "/amp")).join(", ") } when: plugOver.containsMouse }
        }
    }
}
