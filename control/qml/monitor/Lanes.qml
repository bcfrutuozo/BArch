pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui

// a PCIe link as what it is: as many lanes as it has, the stronger the newer; the ones it could have are empty
Row {
    id: lanes
    property string link          // "PCIe 3.0 x2 of PCIe 4.0 x2"
    property color tint: Ui.parts.board
    readonly property var now: { const m = /PCIe (\d)\.\d x(\d+)/.exec(link); return m ? { gen: Number(m[1]), n: Number(m[2]) } : { gen: 0, n: 0 } }
    readonly property int most: { const m = / (?:of|up to) (?:PCIe )?\d\.\d x(\d+)/.exec(link); return Math.max(now.n, m ? Number(m[1]) : 0) }
    visible: now.n > 0
    spacing: 2
    Repeater { model: lanes.most; Rectangle { required property int index; width: 5; height: 12; radius: 1.5; color: index < lanes.now.n ? Ui.alpha(lanes.tint, 0.25 + lanes.now.gen * 0.15) : Ui.alpha(Ui.text, 0.1) } }
}
