pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

// everything about one file or folder (agent/fileinfo.py). Any value can be selected and copied
Popup {
    id: box
    property string path
    property var info: ({})
    property string inside          // of a folder: what is in it, added up
    property string hash
    property bool hashing: false
    signal say(string text)
    function show(of) {
        path = of; info = ({}); inside = ""; hash = ""; hashing = false
        view.contentY = 0
        open()
        Desk.details("show", of, a => {
            if (box.path !== of) return
            box.info = a
            if (a.folder) { box.inside = "Adding up…"; Desk.details("size", of, s => { if (box.path === of) box.inside = s.text || s.error || "" }) }
        })
    }
    function work() { const of = path; hashing = true; Desk.details("hash", of, a => { if (box.path !== of) return; box.hashing = false; box.hash = a.sha256 || a.error || "" }) }
    readonly property var rights: info.permissions || null

    component Value: TextEdit {
        Layout.fillWidth: true
        readOnly: true
        selectByMouse: true
        wrapMode: TextEdit.WrapAnywhere
        textFormat: TextEdit.PlainText
        color: Ui.text
        selectionColor: Ui.accent; selectedTextColor: Ui.crust
        font.family: Ui.font; font.pixelSize: 12
    }
    component Row_: RowLayout {
        property string name
        property alias value: val.text
        Layout.fillWidth: true
        spacing: 10
        Txt { Layout.preferredWidth: 104; Layout.alignment: Qt.AlignTop; text: parent.name; color: Ui.subtext; font.pixelSize: 12 }
        Value { id: val }
    }
    component Head: Txt { Layout.topMargin: 10; font.bold: true; color: Ui.accent }
    component Mark: Glyph {
        property bool on: false
        Layout.preferredWidth: 74
        text: on ? "\u{F012C}" : "\u{F0374}"
        color: on ? Ui.green : Ui.overlay
    }

    anchors.centerIn: parent
    width: Math.min(620, parent.width - 40)
    height: Math.min(parent.height - 60, view.contentHeight + 104)
    padding: 0
    modal: true; focus: true
    background: Rectangle { color: Ui.raised; border.width: 1; border.color: Ui.surface; radius: 12 }
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.5) }
    contentItem: Item {
        Txt { x: 22; y: 18; width: parent.width - 80; text: box.info.title || box.path.split("/").pop() || box.path; font.pixelSize: 16; font.bold: true; elide: Text.ElideMiddle }
        Tool { anchors { right: parent.right; rightMargin: 12 } y: 14; icon: "\u{F0156}"; hint: "Close (Esc)"; onHit: box.close() }
        Flickable {
            id: view
            anchors { fill: parent; leftMargin: 22; rightMargin: 10; topMargin: 52; bottomMargin: 18 }
            contentHeight: body.implicitHeight
            clip: true
            acceptedButtons: Qt.NoButton          // a drag selects text
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Bar {}
            ColumnLayout {
                id: body
                width: view.width - 14
                spacing: 6
                Txt { visible: !!box.info.error; Layout.fillWidth: true; text: box.info.error || ""; color: Ui.red; wrapMode: Text.Wrap }
                Repeater {
                    model: box.info.sections || []
                    ColumnLayout {
                        id: part
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: 6
                        Head { text: part.modelData.title; Layout.topMargin: part.index ? 10 : 0 }
                        Repeater {
                            model: part.modelData.rows
                            Row_ { id: one; required property var modelData; name: modelData[0]; value: modelData[1] }
                        }
                        Row_ { visible: part.index === 0 && box.inside !== ""; name: "Inside"; value: box.inside }
                        Item {
                            visible: part.index === 0 && box.info.file === true
                            Layout.fillWidth: true
                            implicitHeight: box.hash !== "" ? sum.implicitHeight : 24
                            Row_ { id: sum; visible: box.hash !== ""; width: parent.width; name: "SHA-256"; value: box.hash }
                            UiButton { visible: box.hash === ""; x: 114; small: true; enabledBtn: !box.hashing; label: box.hashing ? "Reading the file…" : "Work out its SHA-256"; onClicked: box.work() }
                        }
                    }
                }
                Head { visible: box.rights !== null; text: "Permissions" }
                Row_ { visible: box.rights !== null; name: "Owner"; value: box.rights ? box.rights.owner : "" }
                Row_ { visible: box.rights !== null; name: "Group"; value: box.rights ? box.rights.group : "" }
                Row_ { visible: box.rights !== null; name: "You may"; value: box.rights ? box.rights.you : "" }
                Row_ { visible: box.rights !== null; name: "Mode"; value: box.rights ? box.rights.octal + "   " + box.rights.text + (box.rights.special.length ? "   " + box.rights.special.join(", ") : "") : "" }
                Rectangle {
                    visible: box.rights !== null
                    Layout.fillWidth: true; Layout.topMargin: 4
                    implicitHeight: table.implicitHeight + 20
                    radius: Ui.radius
                    color: Ui.sunken
                    border.width: 1; border.color: Ui.surface
                    ColumnLayout {
                        id: table
                        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 10; leftMargin: 14 }
                        spacing: 6
                        RowLayout {
                            spacing: 8
                            Txt { Layout.preferredWidth: 90; text: "" }
                            Repeater {
                                model: ["Read", "Write", box.rights && box.rights.folder ? "Enter" : "Run"]
                                Txt { required property string modelData; Layout.preferredWidth: 74; horizontalAlignment: Text.AlignHCenter; text: modelData; color: Ui.subtext; font.pixelSize: 12 }
                            }
                        }
                        Repeater {
                            model: box.rights ? box.rights.who : []
                            RowLayout {
                                id: who
                                required property var modelData
                                spacing: 8
                                Txt { Layout.preferredWidth: 90; text: who.modelData.who; font.pixelSize: 12 }
                                Mark { on: who.modelData.read }
                                Mark { on: who.modelData.write }
                                Mark { on: who.modelData.run }
                            }
                        }
                    }
                }
            }
        }
    }
}
