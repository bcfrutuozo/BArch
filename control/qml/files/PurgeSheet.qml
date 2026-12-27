pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import BArch.Ui
import BArch.Kit

// asks before deleting for good, out of the trash or, with `outside`, where there is no trash. It opens on Cancel: Enter pressed
// by habit deletes nothing
Popup {
    id: box
    property var names: []
    property bool everything: false
    property bool busy: false
    property bool outside: false
    property string why: ""
    signal say(string text, bool bad)
    function ask(paths, all) { names = paths; everything = all; outside = false; why = ""; busy = false; open(); keep.forceActiveFocus() }
    function askOutside(paths, reason) { names = paths; everything = false; outside = true; why = reason; busy = false; open(); keep.forceActiveFocus() }
    function run() {
        if (busy) return
        if (outside) { close(); Ops.erase(names); return }
        busy = true
        Desk.purge(names, (done, failed) => { box.busy = false; box.close(); box.say(failed !== "" ? failed : done === 1 ? "1 item deleted for good" : done + " items deleted for good", failed !== "") })
    }
    readonly property string things: names.length === 1 ? "“" + names[0].split("/").pop() + "”" : names.length + " items"
    anchors.centerIn: parent
    width: 440
    padding: 22
    modal: true; focus: true
    closePolicy: busy ? Popup.NoAutoClose : Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle { color: Ui.raised; border.width: 1; border.color: Ui.surface; radius: 12 }
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.5) }
    contentItem: Column {
        spacing: 14
        Txt { width: parent.width; text: box.everything ? "Empty the trash?" : "Delete forever?"; font.pixelSize: 16; font.bold: true }
        Txt { width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.3; color: Ui.subtext; text: box.busy ? "Deleting " + box.things + "…" : box.things + (box.names.length === 1 ? " is" : " are") + " deleted for good. This cannot be undone." + (box.why !== "" ? " " + box.why : "") }
        Row {
            anchors.right: parent.right
            spacing: 8
            UiButton {
                id: keep
                enabledBtn: !box.busy
                label: "Cancel"
                border.color: activeFocus ? Ui.accent : Ui.surface
                onClicked: box.close()
                Keys.onReturnPressed: box.close()
                Keys.onEnterPressed: box.close()
                KeyNavigation.right: drop
                KeyNavigation.tab: drop
            }
            UiButton {
                id: drop
                danger: true
                armed: activeFocus
                enabledBtn: !box.busy
                icon: "\u{F0A7A}"
                label: "Delete forever"
                onClicked: box.run()
                Keys.onReturnPressed: box.run()
                Keys.onEnterPressed: box.run()
                KeyNavigation.left: keep
                KeyNavigation.tab: keep
            }
        }
    }
}
