pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

// one folder: its list or its grid, with the keyboard and the mouse of a file manager
FocusScope {
    id: pane
    required property Folder folder
    property bool grid: false
    property bool lit: true          // the pane the keyboard goes to
    property bool compact: false     // two side by side: each with its own path
    readonly property var view: grid ? gridView : list
    signal opened(int row)
    signal openedAll()          // Enter with more than one selected
    signal newTab(string path)
    signal menuAt(int row, real x, real y)
    signal look()
    signal touched()
    signal fell(var paths, string dir, real x, real y)

    // ---- dragging over nothing selects what it goes over
    property bool banding: false
    property point from
    property point to
    readonly property real rowHeight: folder.count > 0 && !grid ? list.contentHeight / folder.count : 34
    function bandAt(item, x, y) { return item.mapToItem(view.contentItem, x, y) }
    function bandMove(item, x, y, keep) {
        const p = bandAt(item, x, y)
        if (!banding) { if (Math.abs(p.x - from.x) + Math.abs(p.y - from.y) < 8) return; folder.bandStart(keep); banding = true }
        to = p
        const top = Math.max(0, Math.min(from.y, p.y)), bottom = Math.max(from.y, p.y), h = grid ? gridView.cellHeight : rowHeight
        if (grid) folder.band(Math.floor(top / h), Math.floor(bottom / h), Math.floor(Math.max(0, Math.min(from.x, p.x)) / gridView.cellWidth), Math.min(gridView.columns - 1, Math.floor(Math.max(from.x, p.x) / gridView.cellWidth)), gridView.columns)
        else folder.band(Math.floor(top / h), Math.floor(bottom / h), 0, 0, 1)
        const at = item.mapToItem(view, x, y).y
        roll.by = at < 24 ? at - 24 : at > view.height - 24 ? at - view.height + 24 : 0
    }
    function bandEnd() { banding = false; roll.by = 0 }
    Timer {          // near the edge the list comes along
        id: roll
        property real by: 0
        interval: 16; repeat: true
        running: pane.banding && by !== 0
        onTriggered: {
            const v = pane.view, was = v.contentY
            v.contentY = Math.max(0, Math.min(Math.max(0, v.contentHeight - v.height), was + Math.max(-28, Math.min(28, by * 0.6))))
            if (v.contentY !== was) pane.to = Qt.point(pane.to.x, pane.to.y + v.contentY - was)
        }
    }

    function takeFocus() { view.forceActiveFocus() }
    function show(row) { if (row >= 0) { list.positionViewAtIndex(row, ListView.Contain); gridView.positionViewAtIndex(row, GridView.Contain) } }
    function step(by, extend) {
        if (!folder.count) return
        const to = Math.max(0, Math.min(folder.count - 1, folder.current < 0 ? 0 : folder.current + by))
        if (extend) folder.range(to); else folder.pick(to)
        show(to)
    }
    // by the keyboard: its first file is selected, so the arrows go on from there
    property bool entering: false
    function enter(row) { entering = folder.at(row).dir; opened(row) }
    Connections {
        target: pane.folder
        function onStateChanged() {
            if (!pane.entering || pane.folder.loading) return
            pane.entering = false
            if (pane.folder.current < 0 && pane.folder.count > 0) pane.folder.pick(0)
        }
    }
    Connections { target: pane.folder; function onSelectionChanged() { if (pane.folder.current >= 0 && !pane.banding) pane.show(pane.folder.current) } }

    property string letters: ""
    Timer { id: forget; interval: 900; onTriggered: pane.letters = "" }

    Keys.onPressed: e => {
        const shift = (e.modifiers & Qt.ShiftModifier) !== 0, plain = !(e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
        const across = grid ? gridView.columns : 1, page = Math.max(1, Math.floor(view.height / (grid ? gridView.cellHeight : 34)) - 1) * across
        if (!plain) return
        e.accepted = true
        switch (e.key) {
        case Qt.Key_Down: step(across, shift); return
        case Qt.Key_Up: step(-across, shift); return
        // side by side in the grid; in the list, into the folder and back out of it
        case Qt.Key_Right: if (grid) step(1, shift); else if (folder.current >= 0 && folder.at(folder.current).dir) enter(folder.current); return
        case Qt.Key_Left: if (grid) step(-1, shift); else if (folder.results) folder.clearSearch(); else folder.up(); return
        case Qt.Key_PageDown: step(page, shift); return
        case Qt.Key_PageUp: step(-page, shift); return
        case Qt.Key_Home: step(-folder.count, shift); return
        case Qt.Key_End: step(folder.count, shift); return
        case Qt.Key_Return: case Qt.Key_Enter: if (folder.selection.length > 1) openedAll(); else if (folder.current >= 0) enter(folder.current); return
        case Qt.Key_Backspace: folder.up(); return
        case Qt.Key_Space: if (letters === "" || folder.typed(letters + " ") < 0) { letters = ""; look(); return } break          // unless a name goes on with it
        }
        // letters go to the next name that begins with them
        if (e.text !== "" && e.text.charCodeAt(0) >= 32 && e.key !== Qt.Key_Delete) {
            letters = letters === e.text ? letters : letters + e.text
            forget.restart()
            const row = folder.typed(letters)
            if (row >= 0) folder.pick(row)
            return
        }
        e.accepted = false
    }

    // what every file answers to, in the list and in the grid
    component Touch: Item {
        id: touch
        required property int row
        required property string path
        required property bool picked
        property real handleFrom: 0          // from here to there it is the file that is dragged; the rest starts a selection
        property real handleTo: width
        property bool dir: false
        property bool held: false
        property alias hovered: area.containsMouse
        anchors.fill: parent
        Drag.dragType: Drag.Automatic
        Drag.supportedActions: Qt.CopyAction          // the program it is dropped on takes a copy; the file stays here
        MouseArea {
            id: area
            property bool alone: false
            property bool sweeping: false
            preventStealing: true
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
            onPressed: e => {
                pane.touched(); pane.takeFocus()
                alone = sweeping = false
                touch.held = touch.picked || (e.x >= touch.handleFrom && e.x <= touch.handleTo)
                if (e.button === Qt.LeftButton && !touch.held) { sweeping = true; pane.from = pane.bandAt(area, e.x, e.y) }
                if (e.button === Qt.MiddleButton) return
                if (e.button === Qt.RightButton) { if (!touch.picked) pane.folder.pick(touch.row); return }
                if (e.modifiers & Qt.ControlModifier) pane.folder.toggle(touch.row)
                else if (e.modifiers & Qt.ShiftModifier) pane.folder.range(touch.row)
                else if (touch.picked) alone = true          // it may be the start of a drag of all of them
                else pane.folder.pick(touch.row)
            }
            onPositionChanged: e => { if (pressed && sweeping) pane.bandMove(area, e.x, e.y, (e.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) !== 0) }
            onReleased: { if (pane.banding) alone = false; pane.bandEnd() }
            onCanceled: pane.bandEnd()
            onClicked: e => {
                if (e.button === Qt.RightButton) { const at = mapToItem(pane, e.x, e.y); pane.menuAt(touch.row, at.x, at.y) }
                else if (e.button === Qt.MiddleButton) { const f = pane.folder.at(touch.row); if (f.dir) pane.newTab(f.path) }
                else if (alone) pane.folder.pick(touch.row)
            }
            onDoubleClicked: e => { if (e.button === Qt.LeftButton && !(e.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))) pane.opened(touch.row) }
        }
        Loader { anchors.fill: parent; active: touch.dir && pane.folder.packed === ""; sourceComponent: Catch { dir: touch.path; onFell: (paths, dir, x, y) => pane.fell(paths, dir, x, y) } }
        DragHandler {
            target: null
            enabled: touch.held && pane.folder.packed === ""          // what is inside an archive is no file yet
            onActiveChanged: {
                if (active) touch.Drag.mimeData = { "text/uri-list": Desk.uris(touch.picked ? pane.folder.selection : [touch.path]) }
                touch.Drag.active = active
            }
        }
    }
    component Tagged: Rectangle {
        property string tag
        visible: tag !== ""
        implicitWidth: word.implicitWidth + 12; implicitHeight: 18; radius: 9
        color: Ui.surface
        Txt { id: word; anchors.centerIn: parent; text: parent.tag; font.pixelSize: 11; color: parent.tag === "new" ? Ui.green : Ui.accent }
    }
    component Column_: Txt {
        id: head
        property string key
        color: over.containsMouse ? Ui.text : Ui.subtext
        font.pixelSize: 12
        property string title
        text: title + (pane.folder.sortKey === key ? (pane.folder.descending ? "  \u2193" : "  \u2191") : "")
        MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: pane.folder.sortBy(head.key) }
    }

    Rectangle { anchors.fill: parent; color: Ui.base }
    MouseArea {          // the empty part
        id: empty
        anchors.fill: parent
        preventStealing: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPressed: e => { pane.touched(); pane.takeFocus(); if (!(e.modifiers & Qt.ControlModifier)) pane.folder.none(); pane.from = pane.bandAt(empty, e.x, e.y); if (e.button === Qt.RightButton) pane.menuAt(-1, e.x, e.y) }
        onPositionChanged: e => { if (pressedButtons & Qt.LeftButton) pane.bandMove(empty, e.x, e.y, (e.modifiers & Qt.ControlModifier) !== 0) }
        onReleased: pane.bandEnd()
        onCanceled: pane.bandEnd()
    }
    Catch { enabled: pane.folder.packed === ""; dir: pane.folder.path; corner: 0; onFell: (paths, dir, x, y) => pane.fell(paths, dir, x, y) }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            visible: pane.compact
            Layout.fillWidth: true; Layout.margins: 8
            spacing: 6
            Glyph { text: "\u{F024B}"; color: pane.lit ? Ui.accent : Ui.subtext }
            Txt { Layout.fillWidth: true; text: (Places.roots, Places.crumbs(pane.folder.path)).map(c => c.label).join("  ›  "); elide: Text.ElideLeft; font.bold: pane.lit; color: pane.lit ? Ui.text : Ui.subtext }
        }
        Rectangle { visible: pane.compact; Layout.fillWidth: true; implicitHeight: pane.lit ? 2 : 1; Layout.bottomMargin: pane.lit ? 0 : 1; color: pane.lit ? Ui.accent : Ui.surface }
        RowLayout {
            visible: !pane.grid
            Layout.fillWidth: true; Layout.leftMargin: 16; Layout.rightMargin: 18; Layout.preferredHeight: 32
            spacing: 10
            Column_ { Layout.fillWidth: true; key: "name"; title: "Name" }
            Column_ { Layout.preferredWidth: 122; key: "modified"; title: (Places.trash.all || []).some(t => t.path === pane.folder.path) ? "Deleted" : "Modified" }
            Column_ { Layout.preferredWidth: 72; horizontalAlignment: Text.AlignRight; key: "size"; title: "Size" }
        }
        ListView {
            id: list
            visible: !pane.grid
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: 8; Layout.rightMargin: 8
            clip: true
            acceptedButtons: Qt.NoButton          // a drag is of the files, not of the list
            keyNavigationEnabled: false          // the arrows move the selection (Keys above), not the view's own index
            boundsBehavior: Flickable.StopAtBounds
            reuseItems: true
            model: pane.grid ? null : pane.folder
            currentIndex: -1
            ScrollBar.vertical: Bar {}
            delegate: Rectangle {
                id: row
                required property int index
                required property string name
                required property string path
                required property bool dir
                required property bool link
                required property string size
                required property string modified
                required property string icon
                required property string glyph
                required property string tag
                required property string where
                required property string line
                required property bool picked
                required property bool dim
                required property real part
                width: ListView.view.width
                height: line !== "" ? 50 : 34
                radius: Ui.radius
                color: picked ? Qt.rgba(Ui.accent.r, Ui.accent.g, Ui.accent.b, pane.lit ? 0.22 : 0.10) : touch.hovered ? Ui.faint : "transparent"
                Rectangle { visible: row.part > 0; width: parent.width * row.part; height: parent.height; radius: Ui.radius; color: Qt.rgba(Ui.accent.r, Ui.accent.g, Ui.accent.b, 0.16) }          // what it takes, next to the biggest
                Touch { id: touch; row: row.index; path: row.path; picked: row.picked; dir: row.dir; handleTo: label.x + label.width + 12 }
                RowLayout {
                    anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: 8; rightMargin: 10 }
                    height: 34
                    spacing: 10
                    FileIcon { icon: row.icon; glyph: row.glyph; dir: row.dir; opacity: row.dim || Ops.cut.includes(row.path) ? 0.55 : 1 }
                    Txt { id: label; Layout.maximumWidth: implicitWidth + 1; Layout.fillWidth: true; text: row.name; color: row.dim ? Ui.subtext : Ui.text }
                    Glyph { visible: row.link; text: "\u{F0339}"; font.pixelSize: 12 }
                    Txt { Layout.fillWidth: true; Layout.preferredWidth: 1; text: row.where; color: Ui.subtext; font.pixelSize: 12; elide: Text.ElideMiddle }
                    Tagged { tag: row.tag }
                    Txt { Layout.preferredWidth: 122; text: row.modified; color: Ui.subtext; font.pixelSize: 12 }
                    Txt { Layout.preferredWidth: 72; horizontalAlignment: Text.AlignRight; text: row.size; color: Ui.subtext; font.pixelSize: 12 }
                }
                Txt { visible: row.line !== ""; x: 40; y: 29; width: parent.width - 56; text: row.line; font.family: Ui.monoFont; font.pixelSize: 11; color: Ui.subtext }
            }
        }
        GridView {
            id: gridView
            readonly property int columns: Math.max(1, Math.floor(width / 190))
            visible: pane.grid
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 12
            clip: true
            acceptedButtons: Qt.NoButton
            keyNavigationEnabled: false          // the arrows move the selection (Keys above), not the view's own index
            boundsBehavior: Flickable.StopAtBounds
            reuseItems: true
            cellWidth: Math.floor(width / columns); cellHeight: 158
            model: pane.grid ? pane.folder : null
            currentIndex: -1
            ScrollBar.vertical: Bar {}
            delegate: Item {
                id: cell
                required property int index
                required property string name
                required property string path
                required property bool dir
                required property string icon
                required property string glyph
                required property string tag
                required property string kind
                required property var stamp
                required property bool picked
                required property bool dim
                readonly property bool pictured: kind === "image" || kind === "video" || kind === "pdf"
                width: GridView.view.cellWidth; height: 158
                Rectangle {
                    anchors.fill: parent; anchors.margins: 5
                    radius: Ui.cardRadius
                    color: cell.picked ? Qt.rgba(Ui.accent.r, Ui.accent.g, Ui.accent.b, pane.lit ? 0.22 : 0.10) : cellTouch.hovered ? Ui.faint : "transparent"
                    Touch { id: cellTouch; row: cell.index; path: cell.path; picked: cell.picked; dir: cell.dir; handleFrom: width * 0.16; handleTo: width * 0.84 }
                    Image {
                        id: thumb
                        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
                        height: 108
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        sourceSize: Qt.size(400, 240)
                        source: cell.pictured ? "image://thumb/" + encodeURIComponent(cell.path) + "?" + cell.stamp : ""
                        opacity: cell.dim || Ops.cut.includes(cell.path) ? 0.55 : 1
                    }
                    FileIcon {
                        visible: thumb.status !== Image.Ready
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 22; size: 80
                        icon: cell.icon; glyph: cell.glyph; dir: cell.dir
                        opacity: cell.dim || Ops.cut.includes(cell.path) ? 0.55 : 1
                    }
                    Rectangle {
                        visible: cell.kind === "video" && thumb.status === Image.Ready
                        anchors.centerIn: thumb
                        width: 34; height: 34; radius: 17
                        color: Qt.rgba(0, 0, 0, 0.55)
                        Glyph { anchors.centerIn: parent; text: "\u{F040A}"; color: "#ffffff"; font.pixelSize: 18 }
                    }
                    Tagged { anchors { right: parent.right; top: parent.top; margins: 8 } tag: cell.tag }
                    Txt { anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 6 } horizontalAlignment: Text.AlignHCenter; text: cell.name; font.pixelSize: 12; elide: Text.ElideMiddle }
                }
            }
        }
    }
    Item {          // the band
        visible: pane.banding
        parent: pane.view.contentItem
        x: Math.min(pane.from.x, pane.to.x); y: Math.min(pane.from.y, pane.to.y)
        width: Math.abs(pane.from.x - pane.to.x); height: Math.abs(pane.from.y - pane.to.y)
        z: 5
        Rectangle { anchors.fill: parent; radius: 3; color: Qt.rgba(Ui.accent.r, Ui.accent.g, Ui.accent.b, 0.15); border.width: 1; border.color: Ui.accent }
    }
    Column {          // nothing to show, and why
        anchors.centerIn: parent
        width: parent.width - 60
        spacing: 10
        visible: pane.folder.count === 0 && !pane.folder.loading && !pane.folder.searching
        Glyph { width: parent.width; font.pixelSize: 44; color: Ui.overlay; text: pane.folder.error !== "" ? "\u{F0026}" : pane.folder.results ? "\u{F0349}" : "\u{F0256}" }
        Txt { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; color: Ui.subtext; text: pane.folder.error !== "" ? pane.folder.error : pane.folder.results ? "Nothing found here" : pane.folder.kept > 0 ? "Only hidden files here (Ctrl+H shows them)" : "This folder is empty" }
    }
    Txt { anchors.centerIn: parent; visible: waiting.late && pane.folder.loading; text: "Opening…"; color: Ui.subtext }
    Timer { id: waiting; property bool late: false; interval: 400; running: pane.folder.loading; onTriggered: late = true; onRunningChanged: if (!running) late = false }
}
