// Carry.qml — a spec's consumables: what for, the items, and the guide's own words when it depends on something.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: carry
    property var bag: null                          // {list: [{kind, items, detail}], notes}
    property bool small: false
    spacing: small ? 5 : 9
    Repeater {
        model: carry.bag?.list ?? []
        RowLayout {
            id: row
            required property var modelData
            Layout.fillWidth: true
            spacing: 10
            Label { text: row.modelData.kind; color: Ui.subtext; Layout.preferredWidth: carry.width < 480 ? 74 : 110 }
            Repeater {
                model: row.modelData.items
                Icon {
                    id: food
                    required property var modelData
                    Hint { item: food.modelData }
                    source: modelData.icon ?? ""
                    size: carry.small ? 22 : 30
                }
            }
            Label { text: row.modelData.detail || row.modelData.items.map(i => i.name).join(" or "); font.bold: !carry.small; Layout.fillWidth: true
                Hint { item: row.modelData.items[0] ?? null }
            }
        }
    }
    Repeater {
        model: carry.bag?.notes ?? []
        Label {
            required property string modelData
            text: modelData
            color: Ui.yellow
            Layout.fillWidth: true
            Layout.topMargin: 4
        }
    }
}
