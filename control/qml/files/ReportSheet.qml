pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import BArch.Ui
import BArch.Kit

// what did not go, and why
Sheet {
    id: box
    property var fails: []
    signal goTo(string path)
    function show(what, list) { title = what; fails = list; open(); shut.forceActiveFocus() }
    width: 640
    ListView {
        width: parent.width; height: Math.min(contentHeight, 340)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: box.fails
        ScrollBar.vertical: Bar {}
        delegate: Item {
            id: row
            required property var modelData
            width: ListView.view.width; height: 46
            Txt { y: 4; width: parent.width - 16; text: row.modelData.path; elide: Text.ElideMiddle }
            Txt { y: 24; width: parent.width - 16; text: row.modelData.why; color: Ui.subtext; font.pixelSize: 12 }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { box.close(); box.goTo(row.modelData.path) } }
        }
    }
    Row {
        anchors.right: parent.right
        spacing: 8
        UiButton { label: "Copy the list"; onClicked: Desk.copyText(box.fails.map(f => f.path + "\t" + f.why).join("\n")) }
        UiButton { id: shut; label: "Close"; onClicked: box.close(); Keys.onReturnPressed: box.close(); Keys.onEnterPressed: box.close() }
    }
}
