pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui
import BArch.Kit

// USB as it is plugged: the chips on the left, the hubs in between, each thing at the end of its cable; thicker is faster
Panel {
    id: map
    property var wires: []          // wiresOf()
    property var tell: (name, maker) => name          // a name without its maker's company
    property var logoOf: port => ""
    signal chosen(string port)
    readonly property int step: 44
    readonly property int levels: Math.max(1, ...wires.filter(w => w.hub).map(w => w.level + 1))          // columns before the last
    readonly property real last: Math.min(360, Math.max(230, width * 0.34))
    readonly property real room: (width - 36 - last) / levels          // of a column, with its gap
    readonly property real wide: Math.min(150, room - 34)
    // everything with its place: what hangs in rows, what they hang from in the middle of them
    readonly property var placed: {
        const l = wires.map(w => Object.assign({ y: -1 }, w)), by = {}
        let row = 0
        for (const w of l) by[w.id] = w
        for (const w of l) if (!l.some(o => o.up === w.id)) w.y = 50 + step * (row++ + 0.5)
        for (let i = l.length - 1; i >= 0; --i) if (l[i].y < 0) { const k = l.filter(o => o.up === l[i].id); l[i].y = (k[0].y + k[k.length - 1].y) / 2 }
        for (const w of l) { w.x = w.hub ? 18 + w.level * room : width - 18 - last; w.w = w.hub ? wide : last; w.from = by[w.up] || null }
        return { list: l, rows: row }
    }
    property string over: ""
    readonly property var lit: { const l = []; let w = placed.list.find(o => o.id === over); while (w) { l.push(w.id); w = w.from } return l }          // the way from it to its chip
    function speed(s) { return s >= 1000 ? s / 1000 + " Gb/s" : s + " Mb/s" }
    function fast(s) { return s >= 5000 }
    visible: wires.length > 0
    height: 50 + placed.rows * step + 14
    Txt { x: 18; y: 14; width: parent.width - 330; text: "How it is plugged"; font.bold: true }
    Row {
        anchors { right: parent.right; rightMargin: 18 }
        y: 14; spacing: 14
        Repeater {
            model: [["up to 480 Mb/s", 480], ["5 Gb/s and more", 5000]]
            Row { id: key; required property var modelData; spacing: 6; Rectangle { width: 22; height: map.thick(key.modelData[1]); radius: height / 2; anchors.verticalCenter: parent.verticalCenter; color: map.ink(key.modelData[1]) } Txt { text: key.modelData[0]; color: Ui.subtext; font.pixelSize: 12 } }
        }
    }
    function thick(s) { return s >= 10000 ? 9 : s >= 5000 ? 7 : s >= 480 ? 4 : 2.5 }
    function ink(s) { return fast(s) ? Ui.parts.disk : Ui.parts.board }
    Repeater {
        model: map.placed.list.filter(w => w.from)
        Cable {
            required property var modelData
            readonly property real mid: modelData.from.x + modelData.from.w + (map.room - map.wide) / 2
            points: Math.abs(modelData.y - modelData.from.y) < 1 ? [[modelData.from.x + modelData.from.w, modelData.y], [modelData.x, modelData.y]] : [[modelData.from.x + modelData.from.w, modelData.from.y], [mid, modelData.from.y], [mid, modelData.y], [modelData.x, modelData.y]]
            wide: map.thick(modelData.speed); tint: map.ink(modelData.speed)
            opacity: map.lit.length === 0 || map.lit.includes(modelData.id) ? 1 : 0.25
            Behavior on opacity { NumberAnimation { duration: Ui.quick } }
        }
    }
    Repeater {
        model: map.placed.list
        Rectangle {
            id: node
            required property var modelData
            readonly property bool chip: modelData.level === 0
            readonly property bool device: !modelData.hub
            x: modelData.x; y: modelData.y - height / 2
            width: modelData.w; height: 36; radius: Ui.radius
            color: Ui.mix(Ui.raised, chip ? Ui.parts.board : Ui.text, chip ? 0.16 : 0.04)
            border.width: 1; border.color: map.lit.includes(modelData.id) ? Ui.accent : Ui.surface
            opacity: map.lit.length === 0 || map.lit.includes(modelData.id) ? 1 : 0.55
            Behavior on opacity { NumberAnimation { duration: Ui.quick } }
            Glyph { id: sign; x: 8; width: 22; horizontalAlignment: Text.AlignHCenter; anchors.verticalCenter: parent.verticalCenter; text: node.modelData.glyph || (node.chip ? "\u{F061A}" : "\u{F0553}"); font.pixelSize: 17; color: node.chip ? Ui.text : Ui.subtext }
            Txt { visible: node.width > 90; anchors { left: sign.right; leftMargin: 7; right: node.device ? rate.left : parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } text: node.device ? map.tell(node.modelData.name, node.modelData.maker) : node.modelData.name; font.pixelSize: 12; font.bold: node.chip }
            Txt { id: rate; visible: node.device; anchors { right: mark.left; rightMargin: 9; verticalCenter: parent.verticalCenter } text: node.device ? map.speed(node.modelData.speed) : ""; font.pixelSize: 11; color: Ui.subtext }
            Plate { id: mark; visible: node.device && (drawn || maker !== ""); anchors { right: parent.right; rightMargin: 5; verticalCenter: parent.verticalCenter } width: 62; height: 26; picture: node.device ? map.logoOf(node.modelData.id) : ""; maker: node.modelData.maker }
            MouseArea { id: touch; anchors.fill: parent; hoverEnabled: true; cursorShape: node.device ? Qt.PointingHandCursor : Qt.ArrowCursor; onContainsMouseChanged: if (containsMouse) map.over = node.modelData.id; else if (map.over === node.modelData.id) map.over = ""; onClicked: if (node.device) map.chosen(node.modelData.id) }
            Tip { when: touch.containsMouse; text: (node.device ? (node.modelData.maker && !node.modelData.name.toLowerCase().startsWith(node.modelData.maker.toLowerCase()) ? node.modelData.maker + ", " : "") + node.modelData.name + ", port " + node.modelData.id : node.chip ? "In the " + node.modelData.name + ", PCIe " + node.modelData.id : node.modelData.name + ", port " + node.modelData.id + ", " + map.speed(node.modelData.speed) + (map.wires.some(w => w.up === node.modelData.id) ? "" : ", nothing plugged in it")) }
        }
    }
}
