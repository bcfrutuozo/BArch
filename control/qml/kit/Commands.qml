pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import BArch.Ui

// Ctrl+K: every place and everything the window does, by a few letters
Popup {
    id: box
    property var entries: []
    readonly property var found: {
        const words = field.text.toLowerCase().split(" ").filter(w => w)
        return entries.filter(e => words.every(w => (e.label + " " + (e.also || "")).toLowerCase().includes(w))).slice(0, 12)
    }
    property int at: 0
    function show(list) { entries = list; field.text = ""; at = 0; open(); field.forceActiveFocus() }
    function run(i) { const e = found[i]; if (!e) return; close(); e.run() }
    onFoundChanged: at = 0
    x: Math.round((parent.width - width) / 2); y: 90
    width: 560
    padding: 8
    modal: true; focus: true
    background: Rectangle { color: Ui.raised; border.width: 1; border.color: Ui.surface; radius: 12 }
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.35) }
    contentItem: Column {
        spacing: 4
        UiField {
            id: field
            width: box.availableWidth
            implicitHeight: 38
            placeholderText: "Go to a place, or do something"
            Keys.onDownPressed: box.at = Math.min(box.found.length - 1, box.at + 1)
            Keys.onUpPressed: box.at = Math.max(0, box.at - 1)
            Keys.onReturnPressed: box.run(box.at)
            Keys.onEnterPressed: box.run(box.at)
        }
        Repeater {
            model: box.found
            Rectangle {
                id: entry
                required property var modelData
                required property int index
                width: box.availableWidth; height: 34; radius: Ui.radius
                color: box.at === index ? Ui.surface : "transparent"
                Glyph { x: 10; width: 20; anchors.verticalCenter: parent.verticalCenter; text: entry.modelData.icon; color: box.at === entry.index ? Ui.accent : Ui.subtext }
                Txt { x: 42; width: parent.width - 60 - keys.width; anchors.verticalCenter: parent.verticalCenter; text: entry.modelData.label }
                Txt { id: keys; anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } text: entry.modelData.keys || ""; color: Ui.subtext; font.pixelSize: 12 }
                MouseArea { anchors.fill: parent; hoverEnabled: true; onPositionChanged: box.at = entry.index; onClicked: box.run(entry.index) }
            }
        }
        Txt { visible: box.found.length === 0; width: parent.width; height: 34; horizontalAlignment: Text.AlignHCenter; text: "Nothing by that name"; color: Ui.subtext }
    }
}
