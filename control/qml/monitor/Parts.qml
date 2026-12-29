pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

// what the machine is made of
Item {
    id: page
    property int at: 0          // 0 is all of them, one below the other
    readonly property var list: [{ title: "Everything", about: parts.parts.length + " parts", icon: "\u{F0279}", rows: [] }].concat(parts.parts)
    property alias filter: finder.text
    readonly property bool typing: finder.activeFocus
    signal told(string text, bool bad)
    function find() { finder.forceActiveFocus(); finder.selectAll() }
    onVisibleChanged: if (visible && !parts.parts.length) parts.look()
    Component.onCompleted: if (visible) parts.look()
    readonly property bool done: !parts.busy && parts.parts.length > 0
    Hardware { id: parts }
    readonly property var rows: {
        const words = finder.text.toLowerCase().split(" ").filter(w => w)
        if (!words.length && at > 0) return page.list[at] ? page.list[at].rows : []
        const l = []
        for (const p of parts.parts) {
            let under = "", said = ""          // the disk or the stick a row is of
            for (const r of p.rows) {
                if (r.head) { under = r.k; continue }
                if (!words.every(w => (p.title + " " + under + " " + r.k + " " + r.v).toLowerCase().includes(w))) continue
                const head = under ? p.title + ": " + under : p.title
                if (head !== said) l.push({ k: head, v: "", head: true })
                said = head
                l.push(r)
            }
        }
        return l
    }
    function save() { Sys.pick({ kind: "save", title: "Save the report", folder: Sys.home() + "/Documents", name: "This machine.md" }, p => { if (p.length) { const ok = parts.save(p[0]); page.told(ok ? "Saved" : "It could not be written", !ok) } }) }

    RowLayout {
        anchors.fill: parent
        spacing: 12
        ListView {
            Layout.preferredWidth: 270; Layout.fillHeight: true
            clip: true; spacing: 4
            boundsBehavior: Flickable.StopAtBounds
            model: parts.parts.length ? page.list : []
            delegate: Rectangle {
                id: item
                required property var modelData
                required property int index
                readonly property int bad: modelData.rows.filter(r => r.bad).length
                width: ListView.view.width; height: 50; radius: Ui.radius
                color: page.at === index && finder.text === "" ? Ui.surface : over.containsMouse ? Ui.faint : "transparent"
                Image { x: 10; y: 13; width: 24; height: 24; visible: !!item.modelData.picture; source: item.modelData.picture ? "file://" + item.modelData.picture : ""; fillMode: Image.PreserveAspectFit }
                Glyph { x: 14; anchors.verticalCenter: parent.verticalCenter; visible: !item.modelData.picture; font.pixelSize: 20; text: item.modelData.icon; color: page.at === item.index ? Ui.accent : Ui.subtext }
                Txt { x: 46; y: 7; text: item.modelData.title }
                Txt { x: 46; y: 26; width: parent.width - 80; text: item.modelData.about; color: Ui.subtext; font.pixelSize: 11 }
                Glyph { visible: item.bad > 0; anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } text: "\u{F0026}"; color: Ui.yellow }
                MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: { page.at = item.index; finder.text = "" } }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: 10
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                UiField { id: finder; Layout.fillWidth: true; Layout.maximumWidth: 320; implicitHeight: 32; placeholderText: "Find in all of it (Ctrl+F)"; Keys.onEscapePressed: { text = ""; page.forceActiveFocus() } }
                Item { Layout.fillWidth: true }
                UiButton { icon: "\u{F0450}"; label: "Read again"; enabledBtn: !parts.busy; onClicked: parts.look() }
                UiButton { icon: "\u{F018F}"; label: "Copy"; tooltip: "The whole report, as text; no serial number nor address is in it"; enabledBtn: parts.parts.length > 0; onClicked: { Sys.copyText(parts.text()); page.told("Copied", false) } }
                UiButton { icon: "\u{F0193}"; label: "Save…"; enabledBtn: parts.parts.length > 0; onClicked: page.save() }
            }
            Rectangle {
                id: whole
                readonly property var part: page.at > 0 ? page.list[page.at] : null
                visible: finder.text === "" && !!part && !!part.model
                Layout.fillWidth: true; Layout.preferredHeight: 80
                radius: Ui.cardRadius; color: Ui.raised
                RowLayout {
                    anchors.fill: parent; anchors.margins: 12; spacing: 12
                    Rectangle {
                        Layout.preferredWidth: 96; Layout.preferredHeight: 56; radius: Ui.radius; color: Ui.surface; clip: true
                        Image { anchors.fill: parent; anchors.margins: 8; visible: !!whole.part && !!whole.part.picture; source: whole.part && whole.part.picture ? "file://" + whole.part.picture : ""; fillMode: Image.PreserveAspectFit }
                        Glyph { anchors.centerIn: parent; visible: !whole.part || !whole.part.picture; text: whole.part ? whole.part.icon : ""; font.pixelSize: 24; color: Ui.subtext }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 2
                        Txt { text: whole.part ? whole.part.title : ""; font.bold: true }
                        Txt { text: whole.part ? whole.part.model : ""; color: Ui.subtext; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true }
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true; Layout.fillHeight: true
                radius: Ui.cardRadius; color: Ui.raised
                ListView {
                    id: list
                    anchors { fill: parent; margins: 16 }
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: Bar {}
                    model: page.rows
                    currentIndex: -1
                    // Up/Down move the selection (ListView's own doing); Ctrl+C copies its value
                    Keys.onPressed: event => {
                        if (event.key === Qt.Key_C && (event.modifiers & Qt.ControlModifier) && list.currentIndex >= 0) {
                            const r = page.rows[list.currentIndex]
                            Sys.copyText(r.v !== "" ? r.v : r.k)
                            page.told("Copied", false)
                            event.accepted = true
                        }
                    }
                    delegate: Item {
                        id: row
                        required property var modelData
                        required property int index
                        readonly property bool pictured: modelData.head === true && !!modelData.picture
                        width: ListView.view.width
                        height: modelData.head ? (row.pictured ? 48 : (index ? 44 : 30)) : Math.max(28, value.implicitHeight + 10 + (note.visible ? note.implicitHeight + 2 : 0))
                        Rectangle { anchors.fill: parent; radius: Ui.radius; visible: !row.modelData.head; color: list.currentIndex === row.index ? Ui.surface : "transparent" }
                        RowLayout {
                            visible: row.modelData.head === true
                            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; bottomMargin: 4 }
                            spacing: 8
                            Rectangle {
                                visible: row.pictured
                                Layout.preferredWidth: 56; Layout.preferredHeight: 32; radius: Ui.radius; color: Ui.surface; clip: true
                                Image { anchors.fill: parent; anchors.margins: 4; source: row.modelData.picture ? "file://" + row.modelData.picture : ""; fillMode: Image.PreserveAspectFit }
                            }
                            Txt { Layout.fillWidth: true; text: row.modelData.k; font.bold: true }
                        }
                        Txt { visible: !row.modelData.head; y: 5; width: Math.min(300, row.width * 0.4); text: row.modelData.k; color: Ui.subtext; wrapMode: Text.Wrap; maximumLineCount: 1 }
                        Txt { id: value; visible: !row.modelData.head; x: Math.min(312, row.width * 0.4 + 12); y: 5; width: row.width - x - 12; text: row.modelData.v; wrapMode: Text.Wrap; elide: Text.ElideNone }
                        Txt { id: note; visible: !!row.modelData.bad; x: value.x; y: value.y + value.height + 2; width: value.width; text: row.modelData.bad || ""; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.yellow; font.pixelSize: 12 }
                        MouseArea {
                            visible: !row.modelData.head
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: mouse => {
                                list.forceActiveFocus()
                                list.currentIndex = row.index
                                if (mouse.button === Qt.RightButton) { Sys.copyText(row.modelData.v !== "" ? row.modelData.v : row.modelData.k); page.told("Copied", false) }
                            }
                        }
                    }
                    Txt { anchors.centerIn: parent; visible: list.count === 0; color: Ui.subtext; text: parts.busy ? "Reading…" : finder.text !== "" ? "Nothing like that in it" : "" }
                }
            }
        }
    }
}
