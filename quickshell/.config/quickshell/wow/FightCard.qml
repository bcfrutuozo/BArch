// FightCard.qml — one boss fight as agent/wow.py tells it: the three things to do better first, the numbers below.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: card
    required property var fight
    signal closed()

    readonly property var before: fight.before
    readonly property color verdict: fight.kill ? Theme.green : Theme.red
    function clock(s) { return Math.floor(s / 60) + ":" + String(Math.floor(s) % 60).padStart(2, "0") }
    function short(n) { return n >= 1e6 ? (n / 1e6).toFixed(1) + "M" : Math.round(n / 1000) + "k" }
    function change(now, then, unit) {
        const d = Math.round(now - then)
        return d === 0 ? "same as the last" : (d > 0 ? "+" : "−") + Math.abs(d) + unit + " from the last"
    }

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
    component Stat: ColumnLayout {
        id: stat
        required property string name
        required property string value
        property string note: ""
        property color tone: Theme.fg
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Layout.alignment: Qt.AlignTop
        spacing: 0
        Label { text: stat.name; color: Theme.dim; font.pixelSize: Theme.fontSize - 1 }
        Label { text: stat.value; color: stat.tone; font.pixelSize: Theme.fontSize + 9; font.bold: true }
        Label { visible: text !== ""; text: stat.note; color: Theme.dim; font.pixelSize: Theme.fontSize - 1; Layout.fillWidth: true }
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
                Label { text: card.fight.boss; font.pixelSize: Theme.fontSize + 8; font.bold: true; Layout.fillWidth: true }
                Label {
                    text: (card.fight.kill ? "Kill" : "Wipe" + (card.fight.boss_hp !== null ? " at " + card.fight.boss_hp + "%" : ""))
                        + " · " + card.clock(card.fight.seconds) + " · try " + card.fight.try + " · " + card.fight.difficulty
                    color: card.verdict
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

        RowLayout {
            Layout.fillWidth: true
            spacing: 16
            Stat {
                name: "DPS"
                value: card.short(card.fight.dps)
                note: "#" + card.fight.rank + " of " + card.fight.players
                    + (card.before ? "\n" + card.change(card.fight.dps / 1000, card.before.dps / 1000, "k") : "")
            }
            Stat {
                visible: card.fight.holy_power.pct !== null
                name: "Holy Power wasted"
                value: card.fight.holy_power.pct + "%"
                tone: card.fight.holy_power.pct >= 30 ? Theme.red : card.fight.holy_power.pct >= 20 ? Theme.yellow : Theme.green
                note: card.before && card.before.pct !== null ? card.change(card.fight.holy_power.pct, card.before.pct, " pts") : ""
            }
            Stat {
                name: "Lowest health"
                value: card.fight.my_death ? "Died" : card.fight.lowest.pct + "%"
                tone: card.fight.my_death || card.fight.lowest.pct <= 25 ? Theme.red : card.fight.lowest.pct <= 40 ? Theme.yellow : Theme.green
                note: "at " + card.clock(card.fight.my_death ? card.fight.my_death.at : card.fight.lowest.at)
            }
            Stat {
                name: "Potion"
                value: card.fight.potion ? "Yes" : "No"
                tone: card.fight.potion ? Theme.green : Theme.red
            }
        }

        Label {
            visible: card.fight.cooldowns.length > 0
            Layout.fillWidth: true
            text: card.fight.cooldowns.map(c => c.name + " " + c.used + "/" + c.max).join("   ·   ")
            color: Theme.dim
        }
        Label {
            visible: (card.fight.my_death?.hits.length ?? 0) > 0
            Layout.fillWidth: true
            text: "What killed you: " + (card.fight.my_death?.hits ?? []).map(h => h.name + " " + card.short(h.amount)).join(", ")
        }
        Label {
            visible: card.fight.dead > 0
            Layout.fillWidth: true
            text: "Deaths in the raid: " + card.fight.deaths.map(d => d.name + " " + card.clock(d.at)).join(", ")
                + (card.fight.dead > card.fight.deaths.length ? " and " + (card.fight.dead - card.fight.deaths.length) + " more" : "")
            color: Theme.dim
        }
    }
}
