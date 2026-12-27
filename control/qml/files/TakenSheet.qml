pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import BArch.Ui
import BArch.Kit

// a name that is already there: nothing is replaced without this answer
Sheet {
    id: box
    readonly property var q: Ops.question
    readonly property bool has: q.id !== undefined
    readonly property bool folders: has && !q.replaceable
    readonly property var none: ({ size: "", when: "", path: "", dir: false })
    property bool all: false
    function give(choice) { const more = all; all = false; Ops.answer(choice, more) }
    width: 560
    closePolicy: Popup.NoAutoClose
    title: !has ? "" : "“" + q.name + "” is already there"
    onHasChanged: if (has) { all = false; open(); skip.forceActiveFocus() } else close()
    component Side: Rectangle {
        id: side
        property string head
        required property var of
        property bool newer: false
        width: (parent.width - 12) / 2; height: 104; radius: Ui.cardRadius
        color: Ui.sunken
        Column {
            anchors { fill: parent; margins: 12 }
            spacing: 5
            Txt { width: parent.width; text: side.head; color: Ui.subtext; font.pixelSize: 11; font.bold: true }
            Txt { width: parent.width; text: side.of.size; font.bold: true }
            Txt { width: parent.width; text: side.of.when + (side.newer ? "  ·  newer" : ""); color: side.newer ? Ui.green : Ui.text; font.pixelSize: 12 }
            Txt { width: parent.width; text: side.of.path; color: Ui.subtext; font.pixelSize: 11; elide: Text.ElideMiddle }
        }
    }
    Row {
        width: parent.width
        spacing: 12
        Side { head: box.has && box.q.move ? "THE ONE BEING MOVED" : "THE ONE BEING COPIED"; of: box.has ? box.q.from : box.none; newer: box.has && box.q.newer && !box.q.same }
        Side { head: "THE ONE THERE"; of: box.has ? box.q.there : box.none; newer: box.has && !box.q.newer && !box.q.same }
    }
    Txt { visible: box.has && box.q.same; width: parent.width; text: "Same size and same date: they are probably the same file."; color: Ui.subtext; font.pixelSize: 12 }
    Txt { visible: box.folders; width: parent.width; wrapMode: Text.Wrap; text: "One is a folder and the other is not, so neither can take the other's place."; color: Ui.subtext; font.pixelSize: 12 }
    Item {
        visible: box.has && box.q.left > 0
        width: parent.width; height: 24
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: box.all = !box.all }
        UiSwitch { id: every; checked: box.all; onToggled: box.all = !box.all; anchors.verticalCenter: parent.verticalCenter }
        Txt { anchors { left: every.right; leftMargin: 10; verticalCenter: parent.verticalCenter } text: "The same for the other " + (box.has ? box.q.left : 0) }
    }
    Row {
        anchors.right: parent.right
        spacing: 8
        UiButton { label: "Cancel all"; onClicked: box.give("stop") }
        UiButton { id: skip; label: "Skip"; border.color: activeFocus ? Ui.accent : Ui.surface; onClicked: box.give("skip"); Keys.onReturnPressed: box.give("skip"); Keys.onEnterPressed: box.give("skip"); Keys.onEscapePressed: box.give("stop") }
        UiButton { label: "Keep both"; tooltip: "The new one gets a number"; onClicked: box.give("both") }
        UiButton { visible: !box.folders; label: "Only if newer"; tooltip: "Replaces what is older than the one coming"; onClicked: box.give("newer") }
        UiButton { visible: !box.folders; danger: true; label: "Replace"; tooltip: "The one there is gone for good"; onClicked: box.give("replace") }
    }
}
