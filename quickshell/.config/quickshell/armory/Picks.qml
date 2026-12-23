// Picks.qml — a list of items with how many of the top 50 use each.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: picks
    property string title: ""
    property var items: []
    spacing: 6
    visible: items.length > 0
    Label { text: picks.title; color: Ui.subtext; visible: text !== ""; font.pixelSize: Ui.fontSize }
    Repeater {
        model: picks.items
        RowLayout {
            id: row
            required property var modelData
            required property int index
            Layout.fillWidth: true
            spacing: 10
            Hint { item: Store.goalOf(row.modelData, Store.sheet?.set?.ilvl); ability: row.modelData.id ? "" : row.modelData.name }
            Icon { visible: (row.modelData.icon ?? "") !== ""; source: row.modelData.icon ?? ""; size: 28 }
            Label { text: row.modelData.name; font.bold: row.index === 0; Layout.fillWidth: true }
            Label { visible: (row.modelData.count ?? 0) > 0; text: row.modelData.count + "×"; color: Ui.subtext }
        }
    }
}
