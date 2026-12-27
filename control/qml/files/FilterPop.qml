pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import BArch.Ui
import BArch.Kit

// what a search looks for besides the name. It works with no name too: every picture of this week, every file past 1 GB
Popup {
    id: pop
    required property Folder folder
    readonly property var now: folder ? folder.filter : ({ type: "", size: "", when: "" })
    readonly property int used: (now.type !== "" ? 1 : 0) + (now.size !== "" ? 1 : 0) + (now.when !== "" ? 1 : 0) + (folder && !folder.deep ? 1 : 0)
    width: 420; focus: true
    padding: 16
    background: Rectangle { color: Ui.raised; border.width: 1; border.color: Ui.surface; radius: 12 }
    component Line: Column {
        id: line
        required property string title
        required property string key
        required property var choices          // [value, label]
        width: pop.availableWidth
        spacing: 6
        Txt { text: line.title; color: Ui.subtext; font.pixelSize: 11; font.bold: true }
        Flow {
            width: parent.width
            spacing: 6
            Repeater {
                model: line.choices
                UiButton {
                    required property var modelData
                    small: true
                    primary: pop.now[line.key] === modelData[0]
                    label: modelData[1]
                    onClicked: pop.folder.setFilter(line.key, modelData[0])
                }
            }
        }
    }
    contentItem: Column {
        spacing: 14
        Column {
            width: parent.width
            spacing: 6
            Txt { text: "WHERE"; color: Ui.subtext; font.pixelSize: 11; font.bold: true }
            Row {
                spacing: 6
                UiButton { small: true; primary: pop.folder !== null && pop.folder.deep; label: "Here and everything below"; onClicked: pop.folder.deep = true }
                UiButton { small: true; primary: pop.folder !== null && !pop.folder.deep; label: "Only this folder"; onClicked: pop.folder.deep = false }
            }
        }
        Line { title: "KIND"; key: "type"; choices: [["", "Any"], ["folder", "Folders"], ["image", "Pictures"], ["video", "Videos"], ["audio", "Music"], ["document", "Documents"], ["text", "Text and code"], ["archive", "Archives"]] }
        Line { title: "SIZE"; key: "size"; choices: [["", "Any"], ["small", "Under 1 MB"], ["1M", "Over 1 MB"], ["10M", "Over 10 MB"], ["100M", "Over 100 MB"], ["1G", "Over 1 GB"]] }
        Line { title: "CHANGED"; key: "when"; choices: [["", "Any time"], ["today", "Today"], ["week", "Last 7 days"], ["month", "Last month"], ["year", "Last year"]] }
    }
}
