pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import BArch.Ui
import BArch.Kit

// the machine as it stands in its case (MSI Maestro 900R, from the front): each part where it is and in the color of its heat, the fans
// at their speed and the air going through. Dark by day too: it is what is behind the glass
Item {
    id: page
    required property var board          // Board
    property bool live: false
    signal hit(string device)
    signal menuAsked(var items, real x, real y)

    // ---- the numbers
    property int n: 0
    Connections { target: page.board; enabled: page.visible; function onChanged() { page.n++ } }
    onVisibleChanged: { n++; lights = Sys.stateOf("rgb") }
    function at(key) { n; return board.at(key) }
    function num(key) { const v = at(key).value; return v === undefined ? NaN : v }
    function deg(v) { return isNaN(v) ? "" : Math.round(v) + "°" }
    function highest(keys) { return keys.reduce((m, k) => { const v = num(k); return isNaN(v) ? m : isNaN(m) || v > m ? v : m }, NaN) }
    readonly property string gpu: { n; return board.machine.gpuName || "" }
    readonly property var disks: board.devices.filter(d => board.at(d + "/Read/rate").key)
    function disk(what) { return disks.find(d => d.includes(what)) || "" }
    function keysOf(device, kind) { board.devices; return board.of(device).filter(r => r.kind === kind).map(r => r.key) }
    // the parts that say how hot they are: limit is where each has to slow down
    readonly property var heats: {
        const l = [
            { id: "cpu", name: "Processor", device: "Processor", value: num("Processor/Tctl, what the fans follow/temp"), limit: 95, watts: num("Processor/Power/watt") },
            { id: "gpu", name: gpu, device: gpu, value: num(gpu + "/Temperature/temp"), limit: 90, watts: num(gpu + "/Power/watt") },
            { id: "ram", name: "Memory", device: "Memory", value: highest(keysOf("Memory", "temp")), limit: 85, watts: NaN },
            { id: "m1", name: "SN8100, above the card", device: disk("SN8100"), value: num(disk("SN8100") + "/Temperature/temp"), limit: 84, watts: NaN },
            { id: "m2", name: "SN770, below the card", device: disk("SN770"), value: num(disk("SN770") + "/Temperature/temp"), limit: 84, watts: NaN },
            { id: "chip", name: "Chipset", device: "Board", value: highest(["Board/Chipset 1/temp", "Board/Chipset 2/temp"]), limit: 95, watts: NaN },
            { id: "psu", name: "Power supply, behind", device: "Power supply", value: num("Power supply/Temperature/temp"), limit: 80, watts: num("Power supply/Given to the PC/watt") }]
        return l.filter(h => !isNaN(h.value))
    }
    function heat(id) { return heats.find(h => h.id === id) || { value: NaN, limit: 90, watts: NaN } }
    function near(h) { return isNaN(h.value) ? 0 : Math.max(0, Math.min(1, (h.value - 30) / (h.limit - 30))) }          // 0 as cool as the room, 1 at its limit
    readonly property color cool: "#3f8cff"
    readonly property color warm: "#f0b429"
    readonly property color hot: "#f0443e"
    readonly property color mild: "#2fc6a8"
    function hue(f) { return f < 0.35 ? Ui.mix(cool, mild, f / 0.35) : f < 0.7 ? Ui.mix(mild, warm, (f - 0.35) / 0.35) : Ui.mix(warm, hot, (f - 0.7) / 0.3) }
    function inkOf(id) { return hue(near(heat(id))) }

    // ---- the fans: which of the board's each group is, and where it blows. The board only numbers them, so this is told once, here
    readonly property var first: ({ top: { fan: "Board/Fan 1/fan", out: true }, left: { fan: "Board/Fan 4/fan", out: true }, right: { fan: "Board/Fan 4/fan", out: false }, bottom: { fan: "Board/Fan 14/fan", out: false }, pump: { fan: "Board/Fan 2/fan" }, vrm: { fan: "Board/Fan 3/fan" } })
    property var told: Keep.get("case", {}) || {}
    function group(id) { return Object.assign({}, first[id], told[id] || {}) }
    function tell(id, what) { const t = Object.assign({}, told); t[id] = Object.assign({}, t[id] || {}, what); told = t; Keep.set("case", t) }
    function rpm(id) { const v = num(group(id).fan); return isNaN(v) ? 0 : v }
    readonly property var groups: [["top", "Radiator, above"], ["left", "Left side"], ["right", "Right side"], ["bottom", "Bottom"], ["pump", "Pump"], ["vrm", "On the cooler, for the board"]]
    function groupMenu(id, x, y) {
        const g = group(id), l = []
        if (g.out !== undefined) l.push({ label: g.out ? "It blows in" : "It blows out", icon: g.out ? "\u{F0042}" : "\u{F005D}", run: () => page.tell(id, { out: !g.out }) }, { line: true })
        for (const k of keysOf("Board", "fan")) l.push({ label: k.split("/")[1] + ", " + Math.round(num(k)) + " rpm", icon: k === g.fan ? "\u{F012C}" : "\u{F0210}", run: () => page.tell(id, { fan: k }) })
        menuAsked(l, x, y)
    }

    // ---- the lights, as the case has them now
    property var lights: Sys.stateOf("rgb")
    Timer { interval: 4000; repeat: true; running: page.live && page.visible; onTriggered: page.lights = Sys.stateOf("rgb") }
    readonly property bool lit: lights.enabled !== false && lights.color !== undefined
    readonly property bool rainbow: lit && lights.effect === "rainbow"
    readonly property color light: lit ? lights.color : "#5b6170"
    function glow(k) { return rainbow ? Qt.hsva((((k + clock * 0.06) % 1) + 1) % 1, 0.85, 1, 1) : light }

    property real clock: 0
    Timer { interval: 33; repeat: true; running: page.live && page.visible; property real was: 0; onRunningChanged: was = 0; onTriggered: { const t = Date.now() / 1000; if (was) page.clock += Math.min(0.2, t - was); was = t } }
    property string over: ""          // the part under the pointer, in the drawing or in the list

    component Said: Txt { color: "#eef1f7"; font.bold: true }
    component Mark: Rectangle { property string part; color: "transparent"; radius: 8; border.width: 2; border.color: "#ffffff"; opacity: page.over === part ? 0.9 : 0; Behavior on opacity { NumberAnimation { duration: Ui.quick } } }
    component Spot: MouseArea { property string part; property string device; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onContainsMouseChanged: if (containsMouse) page.over = part; else if (page.over === part) page.over = ""; onClicked: if (device !== "") page.hit(device) }
    // a fan with its lights behind the blades; flat: how much of its height is seen
    component Blower: Item {
        id: blow
        property string part
        property real rpm: 0
        property real k: 0          // its place in the rainbow
        property real flat: 1
        property bool struts: false          // the side the air comes out of
        property real size: 100
        width: size; height: size * flat
        Item {
            width: blow.size; height: blow.size
            transform: Scale { yScale: blow.flat }
            Rectangle { anchors.fill: parent; radius: width / 2; color: "#0b0d12" }
            Shape {
                visible: page.lit
                anchors.fill: parent
                opacity: 0.85
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeWidth: -1
                    fillGradient: ConicalGradient { centerX: blow.size / 2; centerY: blow.size / 2; angle: blow.k * 360
                        GradientStop { position: 0; color: page.glow(blow.k) } GradientStop { position: 0.25; color: page.glow(blow.k + 0.08) } GradientStop { position: 0.5; color: page.glow(blow.k + 0.18) } GradientStop { position: 0.75; color: page.glow(blow.k + 0.08) } GradientStop { position: 1; color: page.glow(blow.k) } }
                    PathAngleArc { centerX: blow.size / 2; centerY: blow.size / 2; radiusX: blow.size * 0.47; radiusY: radiusX; startAngle: 0; sweepAngle: 360 }
                }
            }
            Fan { anchors.fill: parent; rpm: blow.rpm; clock: page.clock; blades: 9; tint: page.lit ? "#10131a" : "#8791a5"; hub: "#0b0d12" }
            Shape {
                visible: blow.struts
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                ShapePath { strokeWidth: 3; strokeColor: "#0b0d12"; fillColor: "transparent"; PathSvg { path: { const c = blow.size / 2; let d = ""; for (let i = 0; i < 4; ++i) { const a = i * Math.PI / 2 + 0.6; d += "M" + (c + Math.cos(a) * c * 0.2) + " " + (c + Math.sin(a) * c * 0.2) + " Q" + (c + Math.cos(a + 0.5) * c * 0.65) + " " + (c + Math.sin(a + 0.5) * c * 0.65) + " " + (c + Math.cos(a + 0.6) * c * 0.98) + " " + (c + Math.sin(a + 0.6) * c * 0.98) + " " } return d } } }
            }
        }
    }

    // the lit lines at the corners of a side fan: two fans one over the other close a diamond
    component Corners: Shape {
        id: corners
        property real k: 0
        anchors.fill: parent
        opacity: page.lit ? 1 : 0.3
        preferredRendererType: Shape.CurveRenderer
        ShapePath { strokeWidth: 3; strokeColor: page.glow(corners.k); fillColor: "transparent"; PathSvg { path: "M0 25 L25 0 M79 111 L104 86" } }
        ShapePath { strokeWidth: 3; strokeColor: page.glow(corners.k + 0.14); fillColor: "transparent"; PathSvg { path: "M79 0 L104 25 M0 86 L25 111" } }
    }

    Item {
        id: stage
        width: 1250; height: 780
        scale: Math.min(page.width / width, page.height / height)
        transformOrigin: Item.TopLeft
        x: (page.width - width * scale) / 2; y: Math.max(0, (page.height - height * scale) / 2)

        // ---- the case
        Item {
            id: box
            x: 236; y: 0; width: 778; height: 780
            Rectangle { x: 14; y: 24; width: 750; height: 60; radius: 12; color: "#1d2129" }          // the vents under the cap
            Rectangle { x: 14; y: 40; width: 750; height: 700; radius: 26; color: "#0d0f14" }          // behind the glass
            Shape {          // the back wall, seen a little from the front
                x: 14; y: 40; width: 750; height: 700
                preferredRendererType: Shape.CurveRenderer
                ShapePath { strokeWidth: -1; fillGradient: LinearGradient { x1: 375; y1: 60; x2: 375; y2: 640; GradientStop { position: 0; color: "#1b1e27" } GradientStop { position: 0.55; color: "#14161d" } GradientStop { position: 1; color: "#1c1f28" } } PathSvg { path: "M92 78 H658 V540 H92 Z" } }
                ShapePath { strokeWidth: 1; strokeColor: "#2a2e39"; fillColor: "transparent"; PathSvg { path: "M92 78 L6 34 M658 78 L744 34 M92 540 L6 640 M658 540 L744 640 M92 78 V540 M658 78 V540 M92 540 H658" } }
            }
            // ---- the light each group throws
            Repeater {
                model: page.lit ? [[380, 150, 0.7, 330], [380, 640, 0.12, 360], [130, 370, 0.35, 240], [650, 370, 0.4, 240]] : []
                Shape {
                    id: thrown
                    required property var modelData
                    readonly property real r: modelData[3]
                    x: modelData[0] - r; y: modelData[1] - r; width: r * 2; height: r * 2
                    ShapePath { strokeWidth: -1; fillGradient: RadialGradient { centerX: thrown.r; centerY: thrown.r; focalX: centerX; focalY: centerY; centerRadius: thrown.r; GradientStop { position: 0; color: Ui.alpha(page.glow(thrown.modelData[2]), 0.16) } GradientStop { position: 1; color: "transparent" } } PathRectangle { x: Math.max(0, 16 - thrown.x); y: Math.max(0, 60 - thrown.y); width: Math.min(thrown.width, 762 - thrown.x) - x; height: Math.min(thrown.height, 738 - thrown.y) - y } }
                }
            }

            // ---- the radiator, and its three fans under it
            Rectangle { x: 128; y: 74; width: 522; height: 52; radius: 5; color: "#191c24"; border.width: 1; border.color: Ui.mix("#2b303c", page.inkOf("cpu"), 0.5)
                Row { x: 12; y: 8; spacing: 4; Repeater { model: 83; Rectangle { width: 2; height: 36; color: Ui.mix("#2b303c", page.inkOf("cpu"), 0.45) } } }
                Rectangle { anchors.centerIn: parent; width: 92; height: 20; radius: 4; color: "#191c24"; Said { anchors.centerIn: parent; text: "ARCTIC 420"; font.pixelSize: 11; color: "#9aa3b5" } }
            }
            Repeater { model: 3; Blower { required property int index; part: "top"; size: 158; flat: 0.3; x: 148 + index * 163; y: 130; rpm: page.rpm("top"); k: 0.85 + index * 0.12 } }
            // ---- the sides
            Repeater { model: 3; Rectangle { required property int index; x: 86; y: 212 + index * 112; width: 104; height: 110; radius: 12; color: "#101319"; Corners { k: 0.62 + parent.index * 0.05 } Blower { part: "left"; size: 98; x: 3; y: 6; rpm: page.rpm("left"); struts: !page.group("left").out; k: 0.28 + parent.index * 0.05 } } }
            Repeater { model: 3; Rectangle { required property int index; x: 588; y: 212 + index * 112; width: 104; height: 110; radius: 12; color: "#101319"; Corners { k: 0.62 + parent.index * 0.05 } Blower { part: "right"; size: 98; x: 3; y: 6; rpm: page.rpm("right"); struts: !page.group("right").out; k: 0.3 + parent.index * 0.05 } } }

            // ---- the board
            Rectangle {
                id: pcb
                x: 208; y: 198; width: 362; height: 378; radius: 8
                color: "#171a22"; border.width: 1; border.color: "#2f3441"
                Shape { anchors.fill: parent; preferredRendererType: Shape.CurveRenderer; ShapePath { strokeWidth: 1; strokeColor: "#2a2f3b"; fillColor: "transparent"; PathSvg { path: { let d = ""; for (let i = 0; i < 9; ++i) d += "M" + (196 + i * 4) + " 60 V150 "; for (let i = 0; i < 14; ++i) d += "M" + (292 + i * 9) + " 34 L" + (262 + i * 9) + " 150 "; return d } } } }
                Rectangle { x: 6; y: 8; width: 74; height: 152; radius: 6; color: "#20242e"; border.width: 1; border.color: "#343a48"          // over the ports: its lit plate
                    Said { anchors.centerIn: parent; text: "MEG"; font.pixelSize: 20; font.letterSpacing: 3; rotation: -90; color: page.lit ? page.glow(0.66) : "#4a5160" } }
                Rectangle { x: 88; y: 8; width: 118; height: 26; radius: 4; color: "#262b36"; border.width: 1; border.color: "#3a4150"; Said { anchors.centerIn: parent; text: "GODLIKE"; font.pixelSize: 11; font.letterSpacing: 4; color: "#9aa3b5" } }
                // the four slots, two with a stick
                Repeater { model: 4; Rectangle { id: stick; required property int index; readonly property bool there: index % 2 === 1; x: 214 + index * 10; y: 38; width: 7; height: 118; radius: 2; color: there ? page.inkOf("ram") : "#0e1016"; border.width: there ? 0 : 1; border.color: "#333947"
                    Rectangle { visible: stick.there; width: parent.width; height: parent.height * 0.5; radius: 2; color: page.lit ? page.glow(0.5 + stick.index * 0.12) : "transparent" } } }
                Rectangle {          // the board's own screen
                    x: 262; y: 34; width: 58; height: 122; radius: 5; color: "#05070a"; border.width: 1; border.color: "#3a4150"
                    Column { x: 7; y: 8; spacing: 3; Repeater { model: [["CPU", page.deg(page.heat("cpu").value)], ["GPU", page.deg(page.heat("gpu").value)], ["DDR", page.deg(page.heat("ram").value)]]; Column { id: line; required property var modelData; Said { text: line.modelData[0]; font.pixelSize: 8; color: "#8b93a5" } Said { text: line.modelData[1]; font.pixelSize: 15; color: "#ffc45c" } } } }
                }
                // the two disks and the chipset, where they are under their plates
                Repeater {
                    model: [["m1", 84, 144, 92, "SN8100"], ["m2", 92, 348, 100, "SN770"], ["chip", 214, 348, 84, "Chipset"]]
                    Rectangle {
                        id: chip
                        required property var modelData
                        visible: !isNaN(page.heat(modelData[0]).value)
                        x: modelData[1]; y: modelData[2]; width: modelData[3]; height: 22; radius: 4
                        color: Ui.mix("#1b1f28", page.inkOf(modelData[0]), 0.4); border.width: 1; border.color: page.inkOf(modelData[0])
                        Said { anchors { left: parent.left; leftMargin: 6; verticalCenter: parent.verticalCenter } text: chip.modelData[4]; font.pixelSize: 10; font.bold: false }
                        Said { anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } text: page.deg(page.heat(chip.modelData[0]).value); font.pixelSize: 11 }
                        Mark { part: chip.modelData[0]; anchors { fill: parent; margins: -3 } }
                        Spot { anchors.fill: parent; part: chip.modelData[0]; device: page.heat(chip.modelData[0]).device || "" }
                    }
                }
            }
            // ---- the graphics card, standing with its fans to the glass
            Item {
                id: card
                x: 178; y: 382; width: 416; height: 156
                Rectangle { x: 0; y: -4; width: 74; height: 164; radius: 4; color: "#242831"; border.width: 1; border.color: "#3a4150"; Said { x: 10; y: 138; text: "msi"; font.pixelSize: 13; font.italic: true; color: "#8b93a5" } }          // the bracket that holds it
                Shape {          // the warmth around it
                    x: -40; y: -60; width: 520; height: 280; opacity: 0.25 + Math.min(1, (page.heat("gpu").watts || 0) / 450) * 0.75
                    ShapePath { strokeWidth: -1; fillGradient: RadialGradient { centerX: 290; centerY: 140; focalX: 290; focalY: 140; centerRadius: 230; GradientStop { position: 0; color: Ui.alpha(page.inkOf("gpu"), 0.5) } GradientStop { position: 1; color: "transparent" } } PathRectangle { width: 520; height: 280 } }
                }
                Rectangle { x: 74; width: 342; height: 156; radius: 10; color: "#262a34"; border.width: 2; border.color: page.inkOf("gpu")
                    Rectangle { x: 10; y: 5; width: parent.width - 20; height: 18; radius: 4; color: Ui.mix("#262a34", page.inkOf("gpu"), 0.35) }
                    Said { x: 16; y: 6; text: "RTX 5090"; font.pixelSize: 11 }
                    Said { anchors { right: parent.right; rightMargin: 16 } y: 6; text: page.deg(page.heat("gpu").value) + (isNaN(page.heat("gpu").watts) ? "" : "   " + Math.round(page.heat("gpu").watts) + " W"); font.pixelSize: 11 }
                    Repeater { model: 3; Rectangle { required property int index; x: 9 + index * 110; y: 30; width: 104; height: 104; radius: 52; color: "#14171e" } }
                    Repeater { model: 3; Fan { required property int index; x: 9 + index * 110; y: 30; width: 104; height: 104; blades: 11; tint: "#7d8799"; hub: "#14171e"; clock: page.clock; rpm: page.num(page.gpu + "/Fan " + (index === 1 ? 2 : 1) + "/fan") || 0 } }
                    Rectangle { x: 10; anchors.bottom: parent.bottom; anchors.bottomMargin: 6; width: parent.width - 20; height: 9; radius: 3; color: "#3a404d" }
                }
                Mark { part: "gpu"; x: 70; y: -4; width: 350; height: 164; radius: 12 }
                Spot { x: 74; width: 342; height: 156; part: "gpu"; device: page.gpu }
            }
            // ---- the pump over the processor, and its tubes
            Shape {
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                ShapePath { strokeWidth: 15; strokeColor: "#05060a"; fillColor: "transparent"; capStyle: ShapePath.RoundCap; PathSvg { path: "M384 318 C 396 386, 440 380, 490 378 S 586 372, 588 290 S 590 170, 590 128 M392 308 C 404 370, 440 364, 490 362 S 568 356, 570 280 S 572 170, 572 128" } }
                ShapePath { strokeWidth: 11; strokeColor: "#262a35"; fillColor: "transparent"; capStyle: ShapePath.RoundCap; PathSvg { path: "M384 318 C 396 386, 440 380, 490 378 S 586 372, 588 290 S 590 170, 590 128" } }
                ShapePath { strokeWidth: 11; strokeColor: Ui.mix("#262a35", page.inkOf("cpu"), 0.25); fillColor: "transparent"; capStyle: ShapePath.RoundCap; PathSvg { path: "M392 308 C 404 370, 440 364, 490 362 S 568 356, 570 280 S 572 170, 572 128" } }
            }
            Item {
                x: 306; y: 236; width: 96; height: 96
                Rectangle { anchors.fill: parent; radius: 48; color: "#0b0d12"; border.width: 3; border.color: page.inkOf("cpu") }
                Shape { anchors.fill: parent; preferredRendererType: Shape.CurveRenderer
                    ShapePath { strokeWidth: 9; strokeColor: page.lit ? page.glow(0.2) : "#3a4150"; strokeStyle: ShapePath.DashLine; dashPattern: [0.5, 0.35]; fillColor: "transparent"; PathAngleArc { centerX: 48; centerY: 48; radiusX: 37; radiusY: 37; startAngle: 0; sweepAngle: 360 } } }
                Said { anchors.centerIn: parent; anchors.verticalCenterOffset: -4; text: page.deg(page.heat("cpu").value); font.pixelSize: 21 }
                Said { anchors.horizontalCenter: parent.horizontalCenter; y: 57; visible: !isNaN(page.heat("cpu").watts); text: Math.round(page.heat("cpu").watts) + " W"; font.pixelSize: 10; color: "#b5bccb" }
                Mark { part: "cpu"; anchors { fill: parent; margins: -4 } radius: 52 }
                Spot { anchors.fill: parent; part: "cpu"; device: "Processor" }
            }
            Mark { part: "ram"; x: 418; y: 230; width: 46; height: 130 }
            Spot { x: 420; y: 232; width: 42; height: 126; part: "ram"; device: "Memory" }
            // ---- the three of the bottom
            Repeater { model: 3; Blower { required property int index; part: "bottom"; size: 176; flat: 0.42; x: 116 + index * 185; y: 606; rpm: page.rpm("bottom"); k: 0.05 + index * 0.03 } }

            // ---- the air: in cool, out as warm as what it went through
            Repeater {
                model: 54
                Rectangle {
                    id: puff
                    required property int index
                    readonly property string from: ["bottom", "right", "left"][index % 3]
                    readonly property bool out: page.group(from).out === true
                    readonly property real own: (index * 0.61803) % 1
                    readonly property real speed: page.rpm(out ? "top" : from) / 9000
                    property real way: own
                    property real was: 0
                    readonly property real tick: page.clock
                    onTickChanged: { const d = tick - was; was = tick; if (d > 0 && d < 0.5) way = (way + d * speed) % 1 }
                    readonly property int nth: Math.floor(index / 3) % 3
                    // from where it comes in to where it leaves; a side that blows out takes what the bottom brings
                    readonly property point a: from === "bottom" || out ? Qt.point(204 + nth * 185 + (own - 0.5) * 120, 640) : Qt.point(from === "left" ? 120 : 658, 260 + nth * 112 + (own - 0.5) * 70)
                    readonly property point end: out ? Qt.point(from === "left" ? 60 : 718, 260 + nth * 112 + (own - 0.5) * 70) : Qt.point(227 + nth * 163 + (own - 0.5) * 100, 108)
                    readonly property point c: Qt.point((a.x + end.x) / 2 + (own - 0.5) * 220, out ? 540 : 330)
                    readonly property real u: 1 - way
                    x: u * u * a.x + 2 * u * way * c.x + way * way * end.x - width / 2; y: u * u * a.y + 2 * u * way * c.y + way * way * end.y - height / 2
                    visible: speed > 0
                    width: 5; height: 5; radius: 3
                    color: page.hue(way * Math.max(page.near(page.heat("cpu")), page.near(page.heat("gpu"))))
                    opacity: 0.75 * Math.min(1, way * 7, (1 - way) * 7)
                }
            }
            Repeater {          // in or out, at each opening
                model: [["top", 389, 62, 0], ["bottom", 389, 700, 0], ["left", 58, 380, 1], ["right", 720, 380, 1]]
                Glyph { required property var modelData; readonly property bool out: page.group(modelData[0]).out === true; x: modelData[1] - width / 2; y: modelData[2] - height / 2; font.pixelSize: 22; color: out ? page.warm : page.cool; text: modelData[3] ? ((modelData[0] === "left") === out ? "\u{F004D}" : "\u{F0054}") : (modelData[0] === "top") === out ? "\u{F005D}" : "\u{F0045}" }
            }

            // ---- the frame and the glass in front
            Rectangle { x: 14; y: 40; width: 750; height: 700; radius: 26; color: "transparent"; border.width: 2; border.color: "#3b414e" }
            Shape { anchors.fill: parent; preferredRendererType: Shape.CurveRenderer
                ShapePath { strokeWidth: -1; fillColor: Qt.rgba(1, 1, 1, 0.035); PathSvg { path: "M70 60 H230 L60 520 V70 Z M260 60 H300 L64 690 V600 Z" } }
                ShapePath { strokeWidth: 1; strokeColor: Qt.rgba(1, 1, 1, 0.14); fillColor: "transparent"; PathSvg { path: "M44 58 V722 M734 58 V722" } }
                ShapePath { strokeWidth: 1; strokeColor: "#3b414e"; fillColor: "#262a33"; PathSvg { path: "M18 0 H760 Q770 0 770 10 V32 H640 L560 56 H18 Q8 56 8 46 V10 Q8 0 18 0 Z" } }          // its cap
                ShapePath { strokeWidth: 1; strokeColor: "#3b414e"; fillColor: "#262a33"; PathSvg { path: "M14 716 H764 V758 Q764 772 750 772 H28 Q14 772 14 758 Z" } } }
            Said { x: 40; y: 16; text: "msi"; font.pixelSize: 21; font.italic: true; color: "#d9dde6" }
            Said { anchors.right: parent.right; anchors.rightMargin: 44; y: 734; text: "MEG MAESTRO 900R"; font.pixelSize: 11; font.letterSpacing: 2; color: "#c7a874" }
            Repeater { model: [["top", 128, 126, 522, 60], ["left", 82, 208, 100, 346], ["right", 602, 208, 100, 346], ["bottom", 108, 600, 566, 92]]
                Item { id: zone; required property var modelData; x: modelData[1]; y: modelData[2]; width: modelData[3]; height: modelData[4]; Mark { part: zone.modelData[0]; anchors.fill: parent; radius: 14 } Spot { anchors.fill: parent; part: zone.modelData[0]; acceptedButtons: Qt.LeftButton | Qt.RightButton; onClicked: e => { const p = mapToItem(null, e.x, e.y); page.groupMenu(part, p.x, p.y) } } } }
        }

        // ---- the air, in words
        Panel {
            x: 0; y: 40; width: 222; height: airs.height + 58
            Txt { x: 16; y: 14; text: "Fans and air"; font.bold: true }
            Column {
                id: airs
                x: 8; y: 42; width: parent.width - 16
                Repeater {
                    model: page.groups
                    Rectangle {
                        id: air
                        required property var modelData
                        readonly property var g: page.group(modelData[0])
                        width: airs.width; height: 46; radius: Ui.radius; color: page.over === modelData[0] ? Ui.faint : "transparent"
                        visible: page.rpm(modelData[0]) > 0
                        Fan { x: 8; y: 10; width: 26; height: 26; rpm: page.rpm(air.modelData[0]); clock: page.clock; tint: Ui.parts.board }
                        Txt { x: 44; y: 6; width: parent.width - 50; text: air.modelData[1]; font.pixelSize: 12; color: Ui.subtext }
                        Txt { x: 44; y: 23; text: Math.round(page.rpm(air.modelData[0])) + " rpm"; font.bold: true; font.pixelSize: 13 }
                        Txt { visible: air.g.out !== undefined; anchors { right: parent.right; rightMargin: 8 } y: 24; text: air.g.out ? "out" : "in"; font.pixelSize: 12; font.bold: true; color: air.g.out ? Ui.parts.power : Ui.parts.cpu }
                        Spot { id: airOver; anchors.fill: parent; part: air.modelData[0]; onClicked: e => { const p = mapToItem(null, e.x, e.y); page.groupMenu(part, p.x, p.y) } }
                        Tip { when: airOver.containsMouse; text: air.g.fan.split("/")[1] + " of the board. Click to say which it is, or where it blows" }
                    }
                }
            }
        }
        // ---- the heat, by how near each is to its limit
        Panel {
            x: 1028; y: 40; width: 222; height: warms.height + 88
            Txt { x: 16; y: 14; text: "Heat"; font.bold: true }
            Column {
                id: warms
                x: 8; y: 42; width: parent.width - 16
                Repeater {
                    model: ["cpu", "gpu", "ram", "m1", "m2", "chip", "psu"]
                    Rectangle {
                        id: warmth
                        required property string modelData
                        readonly property var h: page.heat(modelData)
                        visible: !isNaN(h.value)
                        width: warms.width; height: 50; radius: Ui.radius; color: page.over === modelData ? Ui.faint : "transparent"
                        Txt { x: 8; y: 6; width: parent.width - 64; text: warmth.h.name || ""; font.pixelSize: 12; color: Ui.subtext }
                        Txt { anchors { right: parent.right; rightMargin: 8 } y: 5; text: Math.round(warmth.h.value) + " °C"; font.bold: true; font.pixelSize: 13 }
                        Rectangle { x: 8; y: 31; width: parent.width - 16; height: 6; radius: 3; color: Ui.alpha(Ui.text, 0.08); Rectangle { width: Math.max(6, parent.width * page.near(warmth.h)); height: 6; radius: 3; color: page.hue(page.near(warmth.h)); Behavior on width { NumberAnimation { duration: 500 } } } }
                        Spot { id: warmOver; anchors.fill: parent; part: warmth.modelData; device: warmth.h.device || "" }
                        Tip { when: warmOver.containsMouse; text: "It slows down near " + warmth.h.limit + " °C" }
                    }
                }
            }
            Rectangle { x: 16; anchors { bottom: parent.bottom; bottomMargin: 30 } width: parent.width - 32; height: 6; radius: 3; gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: page.cool } GradientStop { position: 0.35; color: page.mild } GradientStop { position: 0.7; color: page.warm } GradientStop { position: 1; color: page.hot } } }
            Txt { x: 16; anchors { bottom: parent.bottom; bottomMargin: 10 } text: "cool"; font.pixelSize: 11; color: Ui.subtext }
            Txt { anchors { right: parent.right; rightMargin: 16; bottom: parent.bottom; bottomMargin: 10 } text: "at its limit"; font.pixelSize: 11; color: Ui.subtext }
        }
    }
}
