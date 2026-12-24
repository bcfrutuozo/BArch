// Sheet.qml — a table of numbers: the first column takes what is left, the others keep their width; one with `from` hides on a narrower page.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: sheet
    property var columns: []                         // [{ title, wide, from }]
    property var rows: []                            // [{ cells: [text], tint, part: 0..1, bold, on, id, colors: [color] }]
    property bool picks: false                       // a click on a row says which
    signal picked(var row)
    readonly property var seen: columns.map((c, i) => i).filter(i => !columns[i].from || width >= columns[i].from)
    Layout.fillWidth: true
    spacing: 2
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 8; Layout.rightMargin: 8
        spacing: 8
        Repeater {
            model: sheet.seen
            Label {
                required property int modelData
                text: sheet.columns[modelData].title
                color: Ui.subtext
                font.pixelSize: Ui.fontSize - 1
                wrapMode: Text.NoWrap
                Layout.fillWidth: modelData === 0
                Layout.preferredWidth: modelData === 0 ? -1 : sheet.columns[modelData].wide
                horizontalAlignment: modelData === 0 ? Text.AlignLeft : Text.AlignRight
            }
        }
    }
    Repeater {
        model: sheet.rows
        Rectangle {
            id: row
            required property var modelData
            Layout.fillWidth: true
            implicitHeight: 26
            radius: 4
            color: mouse.containsMouse && sheet.picks ? Ui.surface : Ui.sunken
            border.width: modelData.on ? 1 : 0
            border.color: Ui.accent
            Rectangle { x: 1; y: 1; height: parent.height - 2; width: (parent.width - 2) * Math.max(0, Math.min(1, row.modelData.part ?? 0)); radius: 4; color: row.modelData.tint ?? "transparent"; opacity: row.modelData.bold ? 0.55 : 0.3 }
            RowLayout {
                anchors { fill: parent; leftMargin: 8; rightMargin: 8 }
                spacing: 8
                Repeater {
                    model: sheet.seen
                    Label {
                        required property int modelData
                        text: row.modelData.cells[modelData] ?? ""
                        color: row.modelData.colors?.[modelData] ?? Ui.text
                        font.bold: modelData === 0 && (row.modelData.bold ?? false)
                        font.pixelSize: Ui.fontSize
                        font.features: { "tnum": 1 }
                        wrapMode: Text.NoWrap
                        elide: Text.ElideRight
                        Layout.fillWidth: modelData === 0
                        Layout.preferredWidth: modelData === 0 ? -1 : sheet.columns[modelData].wide
                        horizontalAlignment: modelData === 0 ? Text.AlignLeft : Text.AlignRight
                    }
                }
            }
            MouseArea { id: mouse; anchors.fill: parent; enabled: sheet.picks; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: sheet.picked(row.modelData) }
        }
    }
}
