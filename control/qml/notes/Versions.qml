pragma ComponentBehavior: Bound
// how a note was before: the disk's snapshots, git, the backup
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

Sheet {
    id: box
    required property Vault vault
    property string path
    property var near: []
    property var far: []
    property int busy: 0
    property bool asked: false          // the backup
    property string key
    property string text
    property bool got: false
    readonly property var l: near.concat(far).sort((a, b) => b.time - a.time)
    signal back(string text)
    signal told(string text, bool bad)
    title: "Earlier versions"
    width: Math.min(900, parent ? parent.width - 60 : 900)

    function start(p) { path = p; near = []; far = []; asked = false; key = ""; text = ""; got = false; open(); look(false) }
    function look(backup) {
        const p = path
        ++busy
        if (backup) asked = true
        vault.versions(p, backup, list => { --box.busy; if (p !== box.path) return; if (backup) box.far = list; else box.near = list; if (!box.key && list.length) box.show(box.l[0]) })
    }
    function show(v) {
        const k = v.kind + v.id, p = path
        key = k; got = false
        vault.version(p, v.kind, v.id, (t, error) => { if (k !== box.key || p !== box.path) return; if (error) { box.told(error, true); return } box.text = t; box.got = true })
    }
    RowLayout {
        width: parent.width; height: 420
        spacing: 12
        ColumnLayout {
            Layout.fillWidth: false; Layout.preferredWidth: 270; Layout.maximumWidth: 270; Layout.fillHeight: true
            ListView {
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true; spacing: 3
                boundsBehavior: Flickable.StopAtBounds
                model: box.l
                ScrollBar.vertical: Bar {}
                delegate: Rectangle {
                    id: old
                    required property var modelData
                    width: ListView.view.width; height: 44; radius: Ui.radius
                    color: box.key === modelData.kind + modelData.id ? Ui.surface : over.containsMouse ? Ui.faint : "transparent"
                    Glyph { x: 10; anchors.verticalCenter: parent.verticalCenter; text: old.modelData.kind === "git" ? "\u{F02A2}" : old.modelData.kind === "backup" ? "\u{F08F3}" : "\u{F02DA}" }
                    Txt { x: 36; y: 5; width: parent.width - 44; text: old.modelData.when; font.pixelSize: 13 }
                    Txt { x: 36; y: 23; width: parent.width - 44; text: old.modelData.what; font.pixelSize: 11; color: Ui.subtext }
                    MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: box.show(old.modelData) }
                }
                Txt { anchors.centerIn: parent; visible: box.l.length === 0; text: box.busy ? "Looking…" : "None kept"; color: Ui.subtext }
            }
            UiButton { visible: !box.asked; small: true; icon: "\u{F08F3}"; label: "Look in the backup"; onClicked: box.look(true) }
            Txt { visible: box.asked && box.busy > 0; text: "Looking in the backup…"; color: Ui.subtext; font.pixelSize: 12 }
        }
        Rectangle {
            Layout.fillWidth: true; Layout.fillHeight: true
            color: Ui.sunken; radius: Ui.radius
            Flickable {
                anchors { fill: parent; margins: 12 }
                clip: true
                contentWidth: width; contentHeight: shown.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: Bar {}
                TextEdit { id: shown; width: parent.width; readOnly: true; selectByMouse: true; textFormat: TextEdit.PlainText; wrapMode: TextEdit.Wrap; text: box.text; color: Ui.text; opacity: box.got ? 1 : 0.4; selectionColor: Ui.accent; selectedTextColor: Ui.crust; font.family: Ui.font; font.pixelSize: 13 }
            }
        }
    }
    Row {
        anchors.right: parent?.right
        spacing: 8
        UiButton { label: "Close"; onClicked: box.close() }
        UiButton { label: "Bring this one back"; primary: true; enabledBtn: box.got; tooltip: "In place of today's; Ctrl+Z undoes it"; onClicked: { const t = box.text; box.close(); box.back(t) } }
    }
}
