// Bar.qml — a secondary stat: mine against the top 50's.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: bar
    required property string name
    required property int mine
    required property int best
    required property int widest                     // the widest bar
    readonly property color tone: best === 0 ? Ui.overlay : mine < 0.75 * best ? Ui.red : mine > 1.35 * best ? Ui.yellow : Ui.green
    spacing: 3
    RowLayout {
        Layout.fillWidth: true
        Label { text: bar.name; Layout.fillWidth: true }
        Label { text: bar.mine; color: bar.tone; font.bold: true }
        Label { text: "/ " + bar.best; color: Ui.subtext }
    }
    Repeater {
        model: [{ v: bar.mine, c: bar.tone }, { v: bar.best, c: Ui.overlay }]
        Rectangle {
            id: line
            required property var modelData
            Layout.fillWidth: true
            implicitHeight: 7
            radius: 3
            color: Ui.sunken
            Rectangle {
                width: parent.width * Math.min(1, line.modelData.v / Math.max(1, bar.widest))
                height: parent.height
                radius: 3
                color: line.modelData.c
            }
        }
    }
}
