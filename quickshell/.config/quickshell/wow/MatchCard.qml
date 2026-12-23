// MatchCard.qml — one arena match as agent/wow.py tells it: what to do better first, then what killed me and what controlled me.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: card
    required property var fight
    signal closed()
    readonly property var names: ({ solo: "Solo Shuffle", skirmish: "Skirmish" })
    function clock(s) { return Math.floor(s / 60) + ":" + String(Math.floor(s) % 60).padStart(2, "0") }
    function short(n) { return n >= 1e6 ? (n / 1e6).toFixed(1) + "M" : Math.round(n / 1000) + "k" }

    implicitHeight: body.implicitHeight + 40
    color: Theme.base
    radius: Theme.popupRadius
    border.color: Theme.popupBorder
    border.width: Theme.popupBorderWidth

    component Label: Text {
        color: Theme.fg
        font.family: Theme.font
        font.pixelSize: Theme.fontSize + 2
        wrapMode: Text.WordWrap
    }

    ColumnLayout {
        id: body
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
        spacing: 14
        RowLayout {
            Layout.fillWidth: true
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Label { text: "vs " + card.fight.vs.join(" + "); font.pixelSize: Theme.fontSize + 6; font.bold: true; Layout.fillWidth: true }
                Label {
                    text: (card.fight.won === null ? "No result" : card.fight.won ? "Won" : "Lost") + " · " + card.clock(card.fight.seconds) + " · " + (card.names[card.fight.bracket] ?? card.fight.bracket)
                        + (card.fight.round ? " round " + card.fight.round : "")
                    color: card.fight.won ? Theme.green : card.fight.won === null ? Theme.dim : Theme.red
                }
            }
            Label {
                text: "✕"
                color: over.hovered ? Theme.fg : Theme.dim
                Layout.alignment: Qt.AlignTop
                HoverHandler { id: over; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: card.closed() }
            }
        }
        Repeater {
            model: card.fight.tips
            RowLayout {
                id: tip
                required property string modelData
                required property int index
                Layout.fillWidth: true
                spacing: 12
                Label { text: tip.index + 1; color: Theme.accent; font.pixelSize: Theme.fontSize + 9; font.bold: true; Layout.alignment: Qt.AlignTop }
                Label { text: tip.modelData; font.pixelSize: Theme.fontSize + 5; Layout.fillWidth: true; Layout.alignment: Qt.AlignVCenter }
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.surface }
        Repeater {
            model: [
                "Damage " + card.short(card.fight.dps) + "/s   ·   healing " + card.short(card.fight.hps) + "/s   ·   " + card.fight.kicked + " interrupts",
                "Defensives: " + (card.fight.saves.map(s => s.name + " " + s.at.map(card.clock).join(", ")).join("   ·   ") || "none used") + (card.fight.trinket.length ? "   ·   trinket " + card.fight.trinket.map(card.clock).join(", ") : ""),
                card.fight.control.times ? "Controlled " + card.fight.control.seconds + " s: " + card.fight.control.longest.map(c => c.name + " " + c.s + " s at " + card.clock(c.at)).join(", ") : "",
                card.fight.my_death ? "What killed you: " + card.fight.my_death.hits.map(h => h.name + " " + card.short(h.amount)).join(", ") : "",
                card.fight.deaths.length ? "Deaths: " + card.fight.deaths.map(d => (d.side === "me" ? "you" : d.spec) + " " + card.clock(d.at)).join(", ") : ""
            ].filter(x => x)
            Label { required property string modelData; text: modelData; color: Theme.dim; Layout.fillWidth: true }
        }
    }
}
