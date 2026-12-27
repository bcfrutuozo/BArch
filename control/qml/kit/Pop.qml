pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import BArch.Ui

// a menu at the pointer: entries [{ label, icon, keys, run }], with { line: true } between groups
Popup {
    id: pop
    property var entries: []
    property int at: -1
    function openAt(px, py, list) {
        entries = list; at = -1
        const h = list.reduce((s, e) => s + (e.line ? 9 : 30), 0) + 10
        x = Math.max(4, Math.min(px, parent.width - width - 4)); y = Math.max(4, Math.min(py, parent.height - h - 4))
        open()
    }
    function step(by) { let i = at; do { i += by } while (i >= 0 && i < entries.length && entries[i].line); if (i >= 0 && i < entries.length) at = i }
    function run(i) { const e = entries[i]; if (!e || e.line) return; close(); e.run() }
    width: 262
    padding: 5
    modal: true; dim: false; focus: true
    background: Rectangle { color: Ui.raised; border.width: 1; border.color: Ui.surface; radius: Ui.cardRadius }
    contentItem: Column {
        focus: true
        Keys.onDownPressed: pop.step(1)
        Keys.onUpPressed: pop.step(-1)
        Keys.onReturnPressed: pop.run(pop.at)
        Keys.onEnterPressed: pop.run(pop.at)
        Repeater {
            model: pop.entries
            Item {
                id: entry
                required property var modelData
                required property int index
                width: pop.availableWidth
                height: modelData.line ? 9 : 30
                Rectangle { visible: !!entry.modelData.line; anchors.centerIn: parent; width: parent.width - 12; height: 1; color: Ui.surface }
                Rectangle {
                    visible: !entry.modelData.line
                    anchors.fill: parent
                    radius: 6
                    color: pop.at === entry.index ? Ui.surface : "transparent"
                    Glyph { x: 10; width: 18; anchors.verticalCenter: parent.verticalCenter; text: entry.modelData.icon || "" }
                    Txt { x: 38; width: parent.width - 48 - keys.width; anchors.verticalCenter: parent.verticalCenter; text: entry.modelData.label || "" }
                    Txt { id: keys; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: entry.modelData.keys || ""; color: Ui.subtext; font.pixelSize: 11 }
                    MouseArea { anchors.fill: parent; hoverEnabled: true; onEntered: pop.at = entry.index; onClicked: pop.run(entry.index) }
                }
            }
        }
    }
}
