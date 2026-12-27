pragma ComponentBehavior: Bound
// every open task of every note: ticked here, opened where it was written
import QtQuick
import QtQuick.Controls
import BArch.Ui
import BArch.Kit

ListView {
    id: all
    required property Vault vault
    signal wanted(string path, int line)
    signal ticked(string path, int line, string task)
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    topMargin: 20; bottomMargin: 40
    model: vault.tasks
    ScrollBar.vertical: Bar {}
    readonly property real edge: Math.max(24, (width - 780) / 2)
    delegate: Column {
        id: row
        required property var modelData
        required property int index
        readonly property var before: index > 0 ? all.vault.tasks[index - 1] : null
        // with a day first, by day; the others by note
        readonly property string head: modelData.due !== "" ? (modelData.late ? "Late" : modelData.now ? "Today" : "Later") : modelData.title
        readonly property string was: !before ? "" : before.due !== "" ? (before.late ? "Late" : before.now ? "Today" : "Later") : before.title
        readonly property bool first: !before || head !== was || (modelData.due === "") !== (before.due === "") || (modelData.due === "" && before.path !== modelData.path)
        width: all.width; leftPadding: all.edge; rightPadding: all.edge
        Txt { visible: row.first; topPadding: row.index ? 16 : 0; bottomPadding: 6; text: row.head; font.bold: true; font.pixelSize: 14; color: row.modelData.late ? Ui.red : row.modelData.due !== "" ? Ui.accent : Ui.text }
        Rectangle {
            width: all.width - all.edge * 2; height: Math.max(34, words.implicitHeight + 14); radius: Ui.radius
            color: over.containsMouse || box.containsMouse ? Ui.faint : "transparent"
            MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: all.wanted(row.modelData.path, row.modelData.line) }
            Rectangle {
                x: 8; y: 9; width: 16; height: 16; radius: 4
                color: box.containsMouse ? Ui.surface : "transparent"; border.width: 1; border.color: box.containsMouse ? Ui.accent : Ui.overlay
                Glyph { anchors.centerIn: parent; visible: box.containsMouse; text: "\u{F012C}"; font.pixelSize: 12 }
                MouseArea { id: box; anchors.fill: parent; anchors.margins: -7; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: all.ticked(row.modelData.path, row.modelData.line, row.modelData.text) }
            }
            Txt { id: words; x: 36; y: 7; width: parent.width - 46 - from.width; text: row.modelData.text; wrapMode: Text.Wrap }
            Txt { id: from; visible: row.modelData.due !== ""; anchors { right: parent.right; rightMargin: 10 } y: 8; width: visible ? Math.min(200, implicitWidth) : 0; text: row.modelData.title; color: Ui.subtext; font.pixelSize: 12 }
        }
    }
    Column {
        anchors.centerIn: parent
        visible: all.count === 0
        spacing: 12
        Glyph { anchors.horizontalCenter: parent.horizontalCenter; text: "\u{F05E1}"; font.pixelSize: 54 }
        Txt { anchors.horizontalCenter: parent.horizontalCenter; text: all.vault.query !== "" || all.vault.tag !== "" || all.vault.within !== "" ? "No open task there" : "No open tasks"; color: Ui.subtext }
        Txt { anchors.horizontalCenter: parent.horizontalCenter; text: "Ctrl+Enter makes a line a task; a day in it (2026-12-31) puts it in order"; color: Ui.overlay; font.pixelSize: 12 }
    }
}
