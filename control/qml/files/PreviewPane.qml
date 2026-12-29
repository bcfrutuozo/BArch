pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

// the selected file at the side: what it looks like, its facts, what to do with it, its earlier versions
Rectangle {
    id: side
    property string path
    property int many: 0          // more than one is selected
    property string manyText
    property var picked: []
    readonly property var info: preview.info
    readonly property bool file: info.kind !== undefined && info.kind !== "folder"
    signal look()
    signal compare(string path, var version)
    signal phone(var paths)
    signal say(string text, bool bad)
    color: Ui.raised

    Preview { id: preview; path: side.visible && side.many < 2 ? late.path : ""; colors: ({ keyword: Ui.accent, name: Ui.green, string: Ui.yellow, comment: Ui.subtext, number: Ui.red }) }
    // going down a list with the key held does not read every file on the way
    Timer { id: late; property string path; interval: 90; onTriggered: path = side.path }
    onPathChanged: { late.restart(); clearVersions() }
    onVisibleChanged: if (visible) late.restart()

    property var local: []
    property var backup: []
    property bool backupAsked: false
    property bool backupBusy: false
    property string opening
    readonly property var versions: local.concat(backup).sort((a, b) => b.time - a.time)
    function clearVersions() { local = []; backup = []; backupAsked = false; backupBusy = false; opening = ""; versionsLater.restart() }
    Timer {
        id: versionsLater
        interval: 350
        onTriggered: { const p = side.path; if (side.visible && side.file && side.many < 2) Desk.versions(p, false, list => { if (p === side.path) side.local = list }) }
    }
    function askBackup() {
        const p = path
        backupAsked = true; backupBusy = true
        Desk.versions(p, true, list => { if (p !== side.path) return; side.backup = list; side.backupBusy = false })
    }

    Rectangle { width: 1; height: parent.height; color: Ui.surface }
    Flickable {
        anchors.fill: parent; anchors.margins: 16; anchors.rightMargin: 10
        contentHeight: body.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: Bar {}
        ColumnLayout {
            id: body
            width: parent.width - 6
            spacing: 8
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: side.info.kind === "text" && side.many < 2 ? 236 : 160
                radius: Ui.radius
                color: Ui.sunken
                border.width: 1; border.color: Ui.surface
                clip: true
                Image {
                    id: picture
                    readonly property bool has: ["image", "video", "pdf", "audio"].includes(side.info.kind) && side.many < 2
                    anchors.fill: parent; anchors.margins: 1
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    sourceSize: Qt.size(512, 512)
                    source: has ? "image://thumb/" + encodeURIComponent(side.info.path) + "?" + side.info.stamp : ""
                }
                FileIcon {
                    anchors.centerIn: parent
                    visible: picture.status !== Image.Ready && !text.visible
                    size: 88
                    icon: side.many > 1 ? "" : side.info.icon || ""
                    glyph: side.many > 1 ? "\u{F0222}" : side.info.glyph || ""
                    dir: side.many > 1 || side.info.kind === "folder"
                }
                Txt {          // why there is only the icon
                    visible: !!side.info.note && side.many < 2
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 8 }
                    horizontalAlignment: Text.AlignHCenter
                    text: side.info.note || ""; color: Ui.subtext; font.pixelSize: 11; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
                }
                Text {
                    id: text
                    anchors.fill: parent; anchors.margins: 10
                    visible: !!side.info.html && side.many < 2
                    clip: true
                    text: visible ? side.info.html : ""
                    textFormat: Text.StyledText
                    color: Ui.text
                    font.family: Ui.monoFont; font.pixelSize: 10
                    lineHeight: 1.25
                }
                Rectangle {          // it goes on
                    visible: !!side.info.html && side.many < 2 && (preview.rest !== "" || text.implicitHeight > text.height)
                    anchors { right: parent.right; bottom: parent.bottom; margins: 6 }
                    width: goes.implicitWidth + 14; height: 18; radius: 9
                    color: Ui.surface
                    Txt { id: goes; anchors.centerIn: parent; text: "only its beginning"; font.pixelSize: 10; color: Ui.subtext }
                }
                MouseArea { anchors.fill: parent; enabled: side.file && side.many < 2; cursorShape: Qt.PointingHandCursor; onClicked: side.look() }
            }
            Txt { Layout.fillWidth: true; Layout.topMargin: 4; text: side.many > 1 ? side.many + " selected" : side.info.name || ""; font.pixelSize: 15; font.bold: true; wrapMode: Text.WrapAnywhere; maximumLineCount: 3 }
            Txt { visible: side.many > 1; Layout.fillWidth: true; text: side.manyText; color: Ui.subtext; font.pixelSize: 12; wrapMode: Text.Wrap }
            Repeater {
                model: side.many > 1 ? [] : side.info.facts || []
                RowLayout {
                    id: fact
                    required property var modelData
                    Layout.fillWidth: true
                    Txt { Layout.preferredWidth: 78; Layout.alignment: Qt.AlignTop; text: fact.modelData.k; color: Ui.subtext; font.pixelSize: 12 }
                    Txt { Layout.fillWidth: true; text: fact.modelData.v; font.pixelSize: 12; wrapMode: Text.WrapAnywhere; maximumLineCount: 3 }
                }
            }
            Flow {
                Layout.fillWidth: true; Layout.topMargin: 4
                spacing: 6
                UiButton {
                    visible: side.file && side.many < 2
                    small: true; primary: true
                    label: side.info.kind === "text" ? "Open in Neovim" : side.info.kind === "video" || side.info.kind === "audio" ? "Play" : "Open"
                    onClicked: side.info.kind === "text" ? Desk.edit(side.path) : Desk.open(side.path)
                }
                UiButton { visible: Desk.linuxHere && side.info.locked === true && side.many < 2; small: true; icon: "\u{F0483}"; label: "As root"; tooltip: "Edit it in Neovim as root: asks for your password"; onClicked: Desk.editAsRoot(side.path) }
                UiButton { visible: Desk.linuxHere && (side.file || side.many > 1); small: true; icon: "\u{F011C}"; label: "iPhone"; tooltip: "Send to the iPhone: scan a code with its camera"; onClicked: side.phone(side.many > 1 ? side.picked : [side.path]) }
                UiButton { visible: side.info.kind === "folder" && side.many < 2; small: true; icon: "\u{F018D}"; label: "Terminal"; onClicked: Desk.terminal(side.path) }
            }
            Txt { visible: side.file && side.many < 2; Layout.topMargin: 8; text: "Earlier versions"; font.bold: true }
            Repeater {
                model: side.file && side.many < 2 ? side.versions : []
                Rectangle {
                    id: old
                    required property var modelData
                    readonly property string key: modelData.kind + modelData.id
                    Layout.fillWidth: true
                    implicitHeight: 40
                    radius: Ui.radius
                    color: over.containsMouse ? Ui.surface : Ui.sunken
                    border.width: 1; border.color: Ui.surface
                    Glyph { x: 10; anchors.verticalCenter: parent.verticalCenter; text: old.modelData.kind === "git" ? "\u{F02A2}" : old.modelData.kind === "backup" ? "\u{F08F3}" : "\u{F02DA}" }
                    Column {
                        x: 36; anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 36 - open.width - diff.width - 30
                        Txt { width: parent.width; text: old.modelData.when + (old.modelData.sizeText ? "  ·  " + old.modelData.sizeText : ""); font.pixelSize: 12 }
                        Txt { width: parent.width; text: old.modelData.what; font.pixelSize: 11; color: Ui.subtext }
                    }
                    Txt { id: open; anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } text: side.opening === old.key ? "Reading…" : "Open"; color: Ui.accent; font.pixelSize: 12 }
                    MouseArea {
                        id: over
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: { if (side.opening !== "") return; const s = side; s.opening = old.key; Desk.openVersion(s.path, old.modelData.kind, old.modelData.id, error => { s.opening = ""; if (error) s.say(error, true) }) }
                    }
                    Tip { text: "Opens a copy of it: the file of today stays as it is"; when: over.containsMouse && !differ.containsMouse }
                    Txt {
                        id: diff
                        visible: side.info.kind === "text"
                        width: visible ? implicitWidth : 0
                        anchors { right: open.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                        text: "Compare"; color: differ.containsMouse ? Ui.text : Ui.accent; font.pixelSize: 12
                        MouseArea { id: differ; anchors.fill: parent; anchors.margins: -6; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: side.compare(side.path, old.modelData) }
                        Tip { text: "What changed from it to today"; when: differ.containsMouse }
                    }
                }
            }
            Txt {
                visible: side.file && side.many < 2 && (side.backupAsked && !side.backupBusy ? side.versions.length === 0 : side.backupBusy)
                Layout.fillWidth: true
                text: side.backupBusy ? "Looking in the backup…" : "None kept"
                color: Ui.subtext; font.pixelSize: 12
            }
            UiButton { visible: side.file && side.many < 2 && !side.backupAsked; small: true; icon: "\u{F08F3}"; label: "Look in the backup"; onClicked: side.askBackup() }
        }
    }
}
