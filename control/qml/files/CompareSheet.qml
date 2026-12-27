pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import BArch.Ui
import BArch.Kit

// what changed from one text to another
Popup {
    id: box
    property var lines: []
    property string before
    property string after
    property string note
    property bool busy: false
    readonly property int added: lines.filter(l => l.kind === "+").length
    readonly property int gone: lines.filter(l => l.kind === "-").length
    function show(old, now, oldName, nowName) {
        lines = []; note = ""; busy = true; before = oldName; after = nowName
        open(); list.forceActiveFocus()
        Desk.compare(old, now, (all, error) => { busy = false; lines = all; note = error !== "" ? error : all.length === 0 ? "They are the same" : "" })
    }
    // a version kept by the snapshots, git or the backup, against the file of today
    function version(path, of) {
        lines = []; note = ""; busy = true; before = of.when + "  (" + of.what + ")"; after = "Now"
        open(); list.forceActiveFocus()
        Desk.versionFile(path, of.kind, of.id, (file, error) => { if (error !== "" || file === "") { busy = false; note = error || "It could not be read"; return } show(file, path, before, after) })
    }
    anchors.centerIn: parent
    width: Math.min(parent.width - 80, 1100); height: parent.height - 100
    padding: 18
    modal: true; focus: true
    background: Rectangle { color: Ui.raised; border.width: 1; border.color: Ui.surface; radius: 12 }
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.5) }
    contentItem: Item {
        Row {
            id: head
            width: parent.width; height: 34
            spacing: 14
            Txt { text: box.before; color: Ui.red; elide: Text.ElideMiddle; width: Math.min(implicitWidth, parent.width * 0.4) }
            Glyph { text: "\u{F0054}" }
            Txt { text: box.after; color: Ui.green; elide: Text.ElideMiddle; width: Math.min(implicitWidth, parent.width * 0.4) }
        }
        Txt { anchors.right: parent.right; text: box.lines.length ? "+" + box.added + "  −" + box.gone : ""; color: Ui.subtext }
        ListView {
            id: list
            anchors { fill: parent; topMargin: 40 }
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: box.lines
            ScrollBar.vertical: Bar {}
            Keys.onPressed: e => {
                const page = height * 0.9, step = { [Qt.Key_Down]: 60, [Qt.Key_Up]: -60, [Qt.Key_PageDown]: page, [Qt.Key_PageUp]: -page, [Qt.Key_Space]: page }[e.key]
                if (step === undefined) return
                e.accepted = true
                contentY = Math.max(0, Math.min(Math.max(0, contentHeight - height), contentY + step))
            }
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property bool cut: modelData.kind === "@"
                width: ListView.view.width; height: Math.max(20, words.implicitHeight + 3)
                color: modelData.kind === "+" ? Qt.rgba(Ui.green.r, Ui.green.g, Ui.green.b, 0.13) : modelData.kind === "-" ? Qt.rgba(Ui.red.r, Ui.red.g, Ui.red.b, 0.13) : cut ? Ui.sunken : "transparent"
                Txt { x: 6; width: 44; horizontalAlignment: Text.AlignRight; text: row.modelData.a; color: Ui.overlay; font.family: Ui.monoFont; font.pixelSize: 12 }
                Txt { x: 54; width: 44; horizontalAlignment: Text.AlignRight; text: row.modelData.b; color: Ui.overlay; font.family: Ui.monoFont; font.pixelSize: 12 }
                Txt { x: 108; text: row.cut ? "" : row.modelData.kind; font.family: Ui.monoFont; font.pixelSize: 12; color: row.modelData.kind === "+" ? Ui.green : Ui.red }
                Text { id: words; x: 124; width: parent.width - 140; text: row.modelData.text; textFormat: Text.PlainText; wrapMode: Text.WrapAnywhere; color: row.cut ? Ui.subtext : Ui.text; font.family: Ui.monoFont; font.pixelSize: 12 }
            }
        }
        Txt { anchors.centerIn: parent; visible: box.busy || box.note !== ""; text: box.busy ? "Reading…" : box.note; color: Ui.subtext }
    }
}
