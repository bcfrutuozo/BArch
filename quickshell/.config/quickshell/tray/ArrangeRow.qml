// ArrangeRow.qml: the right island's icons, tray apps and the bar's own widgets alike, in the order Bruno chose.
// Every child with an objectName is placed by this row (no RowLayout): left to right in the saved order,
// the ones not in it after the others as they are declared (tray apps where the tray Repeater is).
//
// Arrange mode (right click on the power button, or `barch tray arrange`): the island's border lights up, a
// drag moves any icon, a right click or two idle minutes end it. The order is kept in
// ~/.local/state/quickshell/tray-order.json: a JSON list of keys ("wifi", "volume", "tray:nextcloud"... as
// `barch tray` lists them), editable by hand (read again on save) or set with `barch tray order`.
//
// The row never grows past maxWidth (shell.qml keeps the islands apart): past it, the wheel scrolls the icons
// and an arrow says some are out of sight.
pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import "../theme"

Item {
    id: root
    property real maxWidth: 1e6
    property int spacing: 12
    property bool ipcEnabled: true
    property bool arranging: false

    readonly property string orderPath: Quickshell.env("HOME") + "/.local/state/quickshell/tray-order.json"
    property var order: []                    // saved keys
    property var shown: []                    // the visible keyed children, in order (set by relayout)
    property real naturalWidth: 0
    property real contentHeight: 16
    property real scroll: 0
    property Item dragItem: null
    property var hooked: []                   // children whose size and visibility already call relayout

    readonly property bool overflow: naturalWidth > maxWidth + 0.5
    readonly property real maxScroll: Math.max(0, naturalWidth - width + (overflow ? 16 : 0))
    onMaxScrollChanged: if (scroll > maxScroll) scroll = maxScroll

    implicitWidth: Math.max(0, Math.min(naturalWidth, maxWidth))
    implicitHeight: contentHeight
    clip: true

    // ---------- order and layout ----------
    function keyed() {
        const a = []
        for (let i = 0; i < root.children.length; i++) {
            const c = root.children[i]
            if (c.objectName) a.push({ c: c, i: i })
        }
        return a
    }
    function sortedAll() {
        const rank = k => { const i = root.order.indexOf(k); return i < 0 ? 1e6 : i }
        return root.keyed().sort((a, b) => rank(a.c.objectName) - rank(b.c.objectName) || a.i - b.i).map(x => x.c)
    }
    function hook() {
        const h = root.hooked.slice()
        for (const x of root.keyed()) {
            if (h.indexOf(x.c) >= 0) continue
            x.c.widthChanged.connect(root.schedule)
            x.c.heightChanged.connect(root.schedule)
            x.c.visibleChanged.connect(root.schedule)
            x.c.objectNameChanged.connect(root.schedule)
            h.push(x.c)
        }
        root.hooked = h.filter(c => { for (let i = 0; i < root.children.length; i++) if (root.children[i] === c) return true; return false })
    }
    function schedule() { Qt.callLater(root.relayout) }
    function relayout() {
        const list = root.sortedAll().filter(c => c.visible)
        let x = 0, h = 0
        for (const c of list) h = Math.max(h, c.height)
        root.contentHeight = Math.max(16, h)
        for (const c of list) {
            c.x = x - root.scroll
            c.y = Math.round((root.contentHeight - c.height) / 2)
            x += c.width + root.spacing
        }
        root.shown = list
        root.naturalWidth = list.length > 0 ? x - root.spacing : 0
    }
    onChildrenChanged: { hook(); schedule() }
    onOrderChanged: schedule()
    onScrollChanged: schedule()
    Component.onCompleted: { hook(); relayout() }

    function save(keys) {
        root.order = keys
        Theme.writeFile(root.orderPath, JSON.stringify(keys, null, 1) + "\n")
    }
    // every key in display order, `k` moved in front of the visible item `before` (null: after the last visible)
    function moved(k, before) {
        const all = root.sortedAll().map(c => c.objectName).filter(x => x !== k)
        const vis = root.shown.map(c => c.objectName).filter(x => x !== k)
        let at
        if (before) at = all.indexOf(before)
        else at = vis.length > 0 ? all.indexOf(vis[vis.length - 1]) + 1 : all.length
        all.splice(at < 0 ? all.length : at, 0, k)
        return all.concat(root.order.filter(x => all.indexOf(x) < 0))   // apps not running now keep their place
    }
    function setArranging(on) {
        root.arranging = on
        if (on) Quickshell.execDetached(["notify-send", "-a", "BArch", "-i", "preferences-desktop",
            "Arrange the bar", "Drag the icons of the right island; right-click to finish."])
    }

    FileView {
        path: root.orderPath
        printErrors: false                    // no file until the first arrangement
        watchChanges: true
        onFileChanged: reload()
        onLoaded: {
            try {
                const v = JSON.parse(text())
                root.order = Array.isArray(v) ? v.map(x => String(x).toLowerCase()) : []
            } catch (e) { root.order = [] }
        }
        onLoadFailed: root.order = []
    }

    IpcHandler {
        target: "tray"
        enabled: root.ipcEnabled
        function list(): string {
            return JSON.stringify({ ok: true, saved: root.order, arranging: root.arranging,
                items: root.sortedAll().map(c => ({ key: c.objectName, visible: c.visible,
                                                      saved: root.order.indexOf(c.objectName) >= 0 })) })
        }
        // keys separated by commas or spaces, first to last; "" forgets the order
        function setOrder(keys: string): string {
            const k = keys.split(/[\s,]+/).map(x => x.trim().toLowerCase()).filter(x => x !== "")
            root.save(k)
            return JSON.stringify({ ok: true, saved: k })
        }
        function arrange(on: string): string {
            root.setArranging(on === "toggle" ? !root.arranging : on !== "off")
            return JSON.stringify({ ok: true, arranging: root.arranging })
        }
    }

    Timer {                                   // arrange mode ends by itself
        id: idle
        interval: 120000
        running: root.arranging && !root.dragItem
        onTriggered: root.arranging = false
    }

    // past the right edge: the wheel scrolls, an arrow says some icons are out of sight
    WheelHandler {
        enabled: root.overflow
        onWheel: event => {
            const d = (event.angleDelta.y || event.angleDelta.x) > 0 ? -28 : 28
            root.scroll = Math.max(0, Math.min(root.maxScroll, root.scroll + d))
        }
    }
    Rectangle {
        visible: root.overflow
        z: 50
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: 16
        height: root.height
        color: Theme.base
        Text {
            anchors.centerIn: parent
            text: String.fromCodePoint(root.scroll < root.maxScroll ? 0xF0142 : 0xF0141)   // chevron right / left
            color: Theme.dim
            font.family: Theme.iconFont
            font.pixelSize: Theme.fontSize
        }
        MouseArea {
            anchors.fill: parent
            onClicked: root.scroll = root.scroll < root.maxScroll ? root.maxScroll : 0
        }
    }

    // arrange mode: over every icon, so a drag never reaches the widgets
    Rectangle {                               // where the dragged icon is
        visible: root.dragItem !== null
        z: 99
        x: root.dragItem ? root.dragItem.x - 4 : 0
        y: root.dragItem ? root.dragItem.y - 3 : 0
        width: root.dragItem ? root.dragItem.width + 8 : 0
        height: root.dragItem ? root.dragItem.height + 6 : 0
        radius: Theme.islandRadius
        color: "transparent"
        border.width: 1
        border.color: Theme.accent
    }
    MouseArea {
        z: 100
        anchors.fill: parent
        visible: root.arranging
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: root.dragItem ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        function itemAt(x) {
            for (const c of root.shown) if (x >= c.x - root.spacing / 2 && x < c.x + c.width + root.spacing / 2) return c
            return null
        }
        onPressed: m => {
            if (m.button === Qt.RightButton) { root.arranging = false; return }
            root.dragItem = itemAt(m.x)
        }
        onPositionChanged: m => {
            const d = root.dragItem
            if (!d) return
            // in front of the first other icon whose middle is right of the pointer
            let before = null
            for (const c of root.shown) {
                if (c === d) continue
                if (m.x < c.x + c.width / 2) { before = c.objectName; break }
            }
            const next = root.moved(d.objectName, before)
            if (JSON.stringify(next) !== JSON.stringify(root.order)) root.order = next
        }
        onReleased: {
            if (root.dragItem) root.save(root.order.length ? root.order : root.sortedAll().map(c => c.objectName))
            root.dragItem = null
        }
    }
}
