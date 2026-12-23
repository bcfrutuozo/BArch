// FightPlan.qml — the running fight's plan (agent/wow_plan.py): the next button with its countdown, large enough for
// the corner of an eye, and the three things after it. The clock is the pull's, so it is right to the second.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: card
    required property string boss
    required property real start                    // the pull, seconds since the epoch
    required property var plan                      // {known, source, items: [{at, kind, text, detail, guessed}], phases}

    property real now: Date.now() / 1000 - start
    readonly property var coming: plan.items.filter(i => i.at > now - 3)      // stays 3 s on "now"
    readonly property var next: coming.find(i => i.kind !== "watch") ?? null
    readonly property var after: coming.filter(i => i !== next).slice(0, 3)
    readonly property real remaining: next ? next.at - now : 0
    readonly property bool soon: next !== null && remaining <= 5
    readonly property var phase: plan.phases.filter(p => p.at <= now).pop() ?? null

    function tone(kind) { return kind === "def" ? Theme.accent : kind === "burst" ? Theme.yellow : kind === "heal" ? Theme.green : Theme.dim }
    function clock(s) { s = Math.max(0, s); return Math.floor(s / 60) + ":" + String(Math.floor(s) % 60).padStart(2, "0") }
    function count(s) { return s > 60 ? clock(s) : Math.max(0, Math.ceil(s)) + " s" }

    Timer { interval: 200; repeat: true; running: true; onTriggered: card.now = Date.now() / 1000 - card.start }

    implicitHeight: 330                              // fixed: nothing moves while he plays
    color: Theme.base
    radius: Theme.popupRadius
    border.color: soon ? tone(next.kind) : Theme.popupBorder
    border.width: soon ? 4 : Theme.popupBorderWidth

    component Label: Text {
        color: Theme.fg
        font.family: Theme.font
        font.pixelSize: Theme.fontSize + 2
        elide: Text.ElideRight
    }

    ColumnLayout {
        anchors { fill: parent; margins: 20 }
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            Label { text: card.boss; font.bold: true; Layout.fillWidth: true }
            Label {
                text: (card.phase && card.phase.name !== "" ? card.phase.name + (card.phase.guessed ? " (estimated)" : "") + " · " : "") + card.clock(card.now)
                color: Theme.dim
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 128
            radius: Theme.popupRadius
            color: card.soon ? card.tone(card.next.kind) : Theme.surface
            RowLayout {
                anchors { fill: parent; leftMargin: 18; rightMargin: 18 }
                spacing: 18
                Label {
                    Layout.preferredWidth: 130
                    horizontalAlignment: Text.AlignHCenter
                    text: !card.next ? "–" : card.remaining <= 0 ? "NOW" : card.count(card.remaining)
                    color: card.soon ? Theme.crust : card.next ? card.tone(card.next.kind) : Theme.dim
                    font.pixelSize: 50
                    font.bold: true
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label {
                        Layout.fillWidth: true
                        text: card.next ? card.next.text : "Nothing planned"
                        color: card.soon ? Theme.crust : Theme.fg
                        font.pixelSize: 30
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: 18
                        font.bold: true
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: card.next ? card.next.detail + (card.next.guessed ? " (estimated time)" : "") : ""
                        color: card.soon ? Theme.crust : Theme.dim
                        font.pixelSize: Theme.fontSize + 3
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                    }
                }
            }
        }

        Repeater {
            model: 3
            RowLayout {
                id: row
                required property int index
                readonly property var item: card.after[index] ?? null
                Layout.fillWidth: true
                spacing: 14
                Label {
                    Layout.preferredWidth: 64
                    horizontalAlignment: Text.AlignRight
                    text: row.item ? (row.item.guessed ? "~" : "") + card.count(row.item.at - card.now) : ""
                    color: row.item ? card.tone(row.item.kind) : Theme.dim
                    font.pixelSize: Theme.fontSize + 4
                    font.bold: true
                }
                Label {
                    Layout.fillWidth: true
                    text: row.item ? row.item.text + (row.item.detail !== "" ? ": " + row.item.detail : "") : " "
                    color: row.item && row.item.kind !== "watch" ? Theme.fg : Theme.dim
                    font.pixelSize: Theme.fontSize + 4
                }
            }
        }
        Item { Layout.fillHeight: true }
    }
}
