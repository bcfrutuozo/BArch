// Changes.qml — a list of what changed in a week: [{kind, title, why}].
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: list
    required property var items
    property var book: null                         // the talents' texts, when they are another spec's
    readonly property var glyph: ({ talents: "󰙅", stats: "󰄧", item: "󰞇", enchant: "󰂓", gem: "󰮋", carry: "󰂖", sim: "󰐊" })
    Layout.fillWidth: true
    spacing: 10
    Repeater {
        model: list.items
        RowLayout {
            id: row
            required property var modelData
            Layout.fillWidth: true
            spacing: 14
            Hint { item: Store.goalOf(row.modelData.item ?? null, Store.sheet?.set?.ilvl) }
            Text { text: list.glyph[row.modelData.kind] ?? "•"; color: Ui.accent; font.family: Ui.iconFont; font.pixelSize: 20; Layout.preferredWidth: 28; horizontalAlignment: Text.AlignHCenter }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Label { text: row.modelData.title; font.bold: true; Layout.fillWidth: true }
                Label { visible: !row.modelData.talents; text: row.modelData.why; color: Ui.subtext; Layout.fillWidth: true }
                Flow {
                    visible: (row.modelData.talents ?? []).length > 0
                    Layout.fillWidth: true
                    spacing: 14
                    Repeater {
                        model: row.modelData.talents ?? []
                        Label {
                            id: talent
                            required property string modelData
                            text: modelData + " " + (row.modelData.why.split(modelData + " (")[1] ?? "").split(")")[0]
                            color: / -/.test(text) ? Ui.red : Ui.green
                            Hint { ability: talent.modelData; book: list.book }
                        }
                    }
                }
            }
        }
    }
}
