// HintCard.qml — the tooltip of the item or talent under the mouse, as the game shows it: always on a dark ground, whatever the theme.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Rectangle {
    id: card
    readonly property var on: Store.hinted
    readonly property var item: on?.item ?? null
    readonly property var tip: item ? Store.tips[Store.tipKey(item)] ?? null : null
    // a set lists its bonuses for every spec of the class: only those of the spec on the page
    readonly property var lines: {
        const all = tip?.lines ?? [], spec = (Store.sheet?.spec ?? "").replace("-", " ")
        const of = l => (/\(\d\) Set ([A-Z][A-Za-z ]+):/.exec(l.left) ?? ["", ""])[1].toLowerCase()
        return all.some(l => of(l) === spec) ? all.filter(l => of(l) === "" || of(l) === spec) : all
    }
    readonly property var words: on && !item ? (on.book ?? Store.sheet?.abilities ?? {})[on.ability] ?? null : null
    readonly property point at: on ? on.point.scenePosition : Qt.point(0, 0)
    property bool due: false
    z: 100
    visible: on !== null && due
    width: Math.min(360, parent.width - 16)
    height: body.implicitHeight + 22
    x: Math.max(8, at.x + 18 + width <= parent.width - 8 ? at.x + 18 : at.x - 18 - width)
    y: at.y + 18 + height <= parent.height - 8 ? at.y + 18 : Math.max(8, at.y - 12 - height)
    radius: Ui.radius
    color: "#101119"
    border.width: 1
    border.color: "#5a5f7d"
    onOnChanged: { due = false; if (on) wait.restart() }
    Timer { id: wait; interval: 250; onTriggered: { card.due = true; if (card.item) Store.fetchTip(card.item) } }

    component Line: Text {
        color: "#ffffff"
        font.family: Ui.font
        font.pixelSize: Ui.fontSize
        wrapMode: Text.Wrap
        textFormat: Text.StyledText
    }

    ColumnLayout {
        id: body
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 11 }
        spacing: 2
        RowLayout {
            visible: card.on !== null && card.item === null
            spacing: 10
            Icon { visible: source !== ""; source: card.words?.icon ?? ""; size: 36 }
            Line { text: card.on?.ability ?? ""; font.bold: true; font.pixelSize: Ui.fontSize + 2; Layout.fillWidth: true }
        }
        Line { visible: (card.words?.how ?? "") !== ""; text: card.words?.how ?? ""; color: "#a9adc6"; Layout.fillWidth: true }
        Line { visible: card.on !== null && card.item === null; textFormat: Text.PlainText; text: card.words ? card.words.text : "No description found."; color: "#ffd100"; Layout.fillWidth: true; Layout.topMargin: 4 }

        Line { visible: card.item !== null && card.tip === null; text: "Loading…"; color: "#a9adc6" }
        Line { visible: (card.tip?.error ?? "") !== ""; text: "The tooltip could not be read."; color: "#a9adc6"; Layout.fillWidth: true }
        Repeater {
            model: card.lines
            RowLayout {
                id: line
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 12
                Icon { visible: line.index === 0; source: card.tip?.icon ?? ""; size: 36 }
                Line { visible: line.modelData.left !== ""; text: line.modelData.left; font.pixelSize: line.index === 0 ? Ui.fontSize + 2 : Ui.fontSize; Layout.fillWidth: true }
                Line { visible: line.modelData.right !== ""; text: line.modelData.right }
            }
        }
    }
}
