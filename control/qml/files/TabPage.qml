pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui
import BArch.Kit

// a tab: one pane, or two side by side, each with its own folder and history
Item {
    id: page
    property string start
    property bool grid: false
    property bool two: false
    property int side: 0          // the pane in use
    readonly property Folder folder: side === 0 || !two ? left : right
    readonly property alias first: left
    readonly property Folder other: folder === left ? right : left
    readonly property FilePane pane: side === 0 || !two ? one : second
    readonly property string title: Places.roots && two ? Places.label(left.path) + "  |  " + Places.label(right.path) : Places.label(left.path)
    property bool hidden: false
    property string sortKey: "name"
    property bool descending: false
    signal opened(var file)
    signal openedAll()
    signal newTab(string path)
    signal menuAt(var folder, int row, real x, real y)
    signal look()
    signal fell(var paths, string dir, real x, real y)

    function setTwo(on) {
        if (on && right.path === "") right.open(left.path)
        two = on
        if (!on) side = 0
        pane.takeFocus()
    }
    function swap() { if (!two) return; side = 1 - side; pane.takeFocus() }
    onHiddenChanged: { left.hidden = hidden; right.hidden = hidden }
    Component.onCompleted: {
        for (const f of [left, right]) { f.hidden = hidden; f.order(sortKey, descending) }
        left.open(start)
    }

    Folder { id: left }
    Folder { id: right }
    Connections {
        target: Ops
        function onTouched(dirs) { for (const f of [left, right]) if (f.path !== "" && dirs.includes(f.path)) f.refresh() }
        function onMade(paths, dir) { if (page.folder.path === dir) page.folder.reveal(paths) }
    }
    component Part: FilePane {
        id: part
        property int mine
        height: page.height
        grid: page.grid && !page.two
        compact: page.two
        lit: !page.two || page.side === mine
        onTouched: page.side = mine
        onOpenedAll: page.openedAll()
        onOpened: row => page.opened(folder.at(row))
        onNewTab: path => page.newTab(path)
        onMenuAt: (row, x, y) => { const p = part.mapToItem(null, x, y); page.menuAt(part.folder, row, p.x, p.y) }
        onLook: page.look()
        onFell: (paths, dir, x, y) => page.fell(paths, dir, x, y)
    }
    Part { id: one; mine: 0; folder: left; width: page.two ? Math.floor(page.width / 2) : page.width; focus: true }
    Rectangle { visible: page.two; x: one.width; width: 1; height: page.height; color: Ui.surface }
    Part { id: second; mine: 1; folder: right; visible: page.two; x: one.width + 1; width: page.width - x }
}
