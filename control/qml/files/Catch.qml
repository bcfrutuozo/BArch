pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui
import BArch.Kit

// where files can be let go: a folder, a pane, a place of the sidebar, a tab
DropArea {
    id: area
    property string dir
    property int corner: Ui.radius
    property bool line: true
    signal fell(var paths, string dir, real x, real y)          // the place in the window, for the question
    anchors.fill: parent
    keys: ["text/uri-list"]
    onDropped: drop => {
        const paths = Ops.dropped(drop.getDataAsString("text/uri-list")), at = mapToItem(null, drop.x, drop.y)
        if (!paths.length) return
        drop.accept(Qt.CopyAction)          // whatever is chosen is done here: the program it came from has nothing to remove
        fell(paths, dir, at.x, at.y)
    }
    Rectangle { visible: area.line && area.containsDrag; anchors.fill: parent; radius: area.corner; color: Qt.rgba(Ui.accent.r, Ui.accent.g, Ui.accent.b, 0.12); border.width: 1; border.color: Ui.accent }
}
