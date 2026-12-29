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
                Glyph { x: 14; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 20; text: item.modelData.icon; color: page.at === item.index ? Ui.accent : Ui.subtext }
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
                Layout.fillWidth: true; Layout.fillHeight: true
                radius: Ui.cardRadius; color: Ui.raised
                ListView {
                    id: list
                    anchors { fill: parent; margins: 16 }
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: Bar {}
                    model: page.rows
                    delegate: Item {
                        id: row
                        required property var modelData
                        required property int index
                        width: ListView.view.width; height: Math.max(modelData.head ? (index ? 44 : 30) : 28, value.implicitHeight + 10 + (note.visible ? note.implicitHeight + 2 : 0))
                        Txt { visible: row.modelData.head === true; anchors { left: parent.left; right: parent.right; bottom: parent.bottom; bottomMargin: 6 } text: row.modelData.k; font.bold: true }
                        Txt { visible: !row.modelData.head; y: 5; width: Math.min(300, row.width * 0.4); text: row.modelData.k; color: Ui.subtext; wrapMode: Text.Wrap; maximumLineCount: 1 }
                        Txt { id: value; visible: !row.modelData.head; x: Math.min(312, row.width * 0.4 + 12); y: 5; width: row.width - x - 12; text: row.modelData.v; wrapMode: Text.Wrap; elide: Text.ElideNone }
                        Txt { id: note; visible: !!row.modelData.bad; x: value.x; y: value.y + value.height + 2; width: value.width; text: row.modelData.bad || ""; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.yellow; font.pixelSize: 12 }
                    }
                    Txt { anchors.centerIn: parent; visible: list.count === 0; color: Ui.subtext; text: parts.busy ? "Reading…" : finder.text !== "" ? "Nothing like that in it" : "" }
                }
            }
        }
    }
}
