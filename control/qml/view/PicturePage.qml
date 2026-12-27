pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui
import BArch.Kit

// a picture: the wheel goes nearer to where the pointer is, dragging moves it, two clicks go between the whole of it and its own size
Item {
    id: page
    required property Gallery gallery
    property bool cropping: false
    property int turn: 0
    property bool flip: false
    property real zoom: 0          // of a pixel of the picture on a pixel of the screen; 0: all of it in the window
    property point off: Qt.point(0, 0)
    property real ratio: 0          // of the piece to keep; 0: any
    readonly property real dpr: Screen.devicePixelRatio
    readonly property var pic: gallery.kind === "moving" ? moving : still
    readonly property bool bad: pic.status === Image.Error
    readonly property bool ready: pic.status === Image.Ready
    readonly property size full: Qt.size(pic.sourceSize.width, pic.sourceSize.height)
    readonly property size seen: turn % 2 ? Qt.size(full.height, full.width) : full
    readonly property real whole: seen.width > 0 ? Math.min(1, width * dpr / seen.width, height * dpr / seen.height) : 1
    readonly property real scaled: zoom > 0 ? zoom : whole
    property bool tuning: false          // its light and colors, with the sliders
    property var tune: ({ light: 0, contrast: 0, warm: 0, vivid: 0 })
    readonly property bool tinted: tune.light !== 0 || tune.contrast !== 0 || tune.warm !== 0 || tune.vivid !== 0
    property bool before: false          // as it was, while it is held
    function setTune(k, v) { tune = Object.assign({}, tune, { [k]: Math.abs(v) < 0.025 ? 0 : v }) }
    readonly property bool touched: turn !== 0 || flip || tinted || (cropping && (keep.x > 0 || keep.y > 0 || keep.width < 1 || keep.height < 1))
    property rect keep: Qt.rect(0, 0, 1, 1)
    readonly property rect crop: cropping ? keep : Qt.rect(0, 0, 1, 1)
    signal menu(real x, real y)
    signal step(int by)

    function reset() { turn = 0; flip = false; zoom = 0; off = Qt.point(0, 0); cropping = false; tuning = false; tune = { light: 0, contrast: 0, warm: 0, vivid: 0 }; keep = Qt.rect(0, 0, 1, 1) }
    function clamp(p) {
        const w = Math.max(0, (holder.width - width) / 2), h = Math.max(0, (holder.height - height) / 2)
        return Qt.point(Math.max(-w, Math.min(w, p.x)), Math.max(-h, Math.min(h, p.y)))
    }
    function zoomTo(z, x, y) {
        const was = scaled, to = Math.max(Math.min(whole, 0.05), Math.min(40, z))
        const cx = (x === undefined ? 0 : x - width / 2) - off.x, cy = (y === undefined ? 0 : y - height / 2) - off.y
        zoom = Math.abs(to - whole) < 0.001 ? 0 : to
        off = clamp(Qt.point(off.x + cx - cx * to / was, off.y + cy - cy * to / was))
    }
    function nearer(by) { zoomTo(scaled * by) }
    function spin(by) { turn = (turn + by + 4) % 4; zoom = 0; off = Qt.point(0, 0); keep = Qt.rect(0, 0, 1, 1) }
    function startCrop() { zoom = 0; off = Qt.point(0, 0); keep = Qt.rect(0, 0, 1, 1); cropping = true }
    function shape(r) {          // the largest piece of that shape, in the middle
        ratio = r
        if (r <= 0) return
        const own = seen.width / seen.height, w = r > own ? 1 : r / own, h = r > own ? own / r : 1
        keep = Qt.rect((1 - w) / 2, (1 - h) / 2, w, h)
    }
    Connections { target: page.gallery; function onChanged() { if (page.was !== page.gallery.path) { page.was = page.gallery.path; page.reset() } } }
    property string was

    clip: true
    Item {
        id: holder
        width: page.seen.width * page.scaled / page.dpr; height: page.seen.height * page.scaled / page.dpr
        x: Math.round((page.width - width) / 2 + page.off.x); y: Math.round((page.height - height) / 2 + page.off.y)
        Image {          // behind what has holes
            anchors.fill: parent; visible: page.ready && page.gallery.kind !== "pdf"; fillMode: Image.Tile; opacity: 0.25
            source: "data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' width='20' height='20'><rect width='10' height='10' fill='gray'/><rect x='10' y='10' width='10' height='10' fill='gray'/></svg>"
        }
        Image {
            id: still
            anchors.centerIn: parent
            width: page.turn % 2 ? parent.height : parent.width; height: page.turn % 2 ? parent.width : parent.height
            rotation: page.turn * 90
            mirror: page.flip
            source: page.gallery.kind === "picture" ? "image://pic/" + encodeURIComponent(page.gallery.path) + "?" + page.gallery.stamp : ""
            retainWhileLoading: true
            mipmap: true
            smooth: page.scaled < 4          // very near, the pixels themselves
        }
        Image {
            anchors.fill: still; rotation: still.rotation; mirror: page.flip
            visible: page.tinted && !page.before
            source: page.tinted ? "image://pic/" + encodeURIComponent(page.gallery.path) + "?" + page.gallery.stamp + "&" + [page.tune.light, page.tune.contrast, page.tune.warm, page.tune.vivid].map(v => v.toFixed(3)).join(",") : ""
            retainWhileLoading: true; mipmap: true; cache: false
        }
        AnimatedImage {
            id: moving
            anchors.fill: still; rotation: still.rotation; mirror: page.flip
            source: page.gallery.kind === "moving" ? "file://" + page.gallery.path.split("/").map(encodeURIComponent).join("/") : ""
        }
        // ---- the piece to keep
        Item {
            id: cut
            visible: page.cropping
            anchors.fill: parent
            readonly property rect r: Qt.rect(page.keep.x * width, page.keep.y * height, page.keep.width * width, page.keep.height * height)
            function move(l, t, rr, b) {          // the four sides, 0 to 1
                const least = 12
                l = Math.max(0, l); t = Math.max(0, t); rr = Math.min(1, rr); b = Math.min(1, b)
                if ((rr - l) * width < least || (b - t) * height < least) return
                page.keep = Qt.rect(l, t, rr - l, b - t)
            }
            component Shade: Rectangle { color: Qt.rgba(0, 0, 0, 0.6) }
            Shade { width: parent.width; height: cut.r.y }
            Shade { width: parent.width; y: cut.r.y + cut.r.height; height: parent.height - y }
            Shade { y: cut.r.y; height: cut.r.height; width: cut.r.x }
            Shade { y: cut.r.y; height: cut.r.height; x: cut.r.x + cut.r.width; width: parent.width - x }
            Rectangle {
                x: cut.r.x; y: cut.r.y; width: cut.r.width; height: cut.r.height
                color: "transparent"; border.width: 1; border.color: "white"
                Repeater { model: 2; Rectangle { required property int index; x: parent.width * (index + 1) / 3; width: 1; height: parent.height; color: Qt.rgba(1, 1, 1, 0.3) } }
                Repeater { model: 2; Rectangle { required property int index; y: parent.height * (index + 1) / 3; height: 1; width: parent.width; color: Qt.rgba(1, 1, 1, 0.3) } }
                MouseArea {
                    anchors.fill: parent; cursorShape: Qt.SizeAllCursor
                    property point from; property rect first
                    onPressed: e => { from = mapToItem(cut, e.x, e.y); first = page.keep }
                    onPositionChanged: e => {
                        const p = mapToItem(cut, e.x, e.y)
                        page.keep = Qt.rect(Math.max(0, Math.min(1 - first.width, first.x + (p.x - from.x) / cut.width)), Math.max(0, Math.min(1 - first.height, first.y + (p.y - from.y) / cut.height)), first.width, first.height)
                    }
                }
            }
            Repeater {          // corners and sides: -1, 0, 1 across and down
                model: [[-1, -1], [1, -1], [-1, 1], [1, 1], [0, -1], [0, 1], [-1, 0], [1, 0]]
                Rectangle {
                    id: grip
                    required property var modelData
                    readonly property int h: modelData[0]
                    readonly property int v: modelData[1]
                    visible: page.ratio <= 0 || (h !== 0 && v !== 0)
                    width: 12; height: 12; radius: 6; color: Ui.accent; border.width: 2; border.color: "white"
                    x: cut.r.x + cut.r.width * (h + 1) / 2 - 6; y: cut.r.y + cut.r.height * (v + 1) / 2 - 6
                    MouseArea {
                        anchors.fill: parent; anchors.margins: -8
                        cursorShape: grip.v === 0 ? Qt.SizeHorCursor : grip.h === 0 ? Qt.SizeVerCursor : grip.h === grip.v ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                        onPositionChanged: e => {
                            const p = mapToItem(cut, e.x, e.y), k = page.keep
                            let l = k.x, t = k.y, r = k.x + k.width, b = k.y + k.height
                            const px = Math.max(0, Math.min(1, p.x / cut.width)), py = Math.max(0, Math.min(1, p.y / cut.height))
                            if (grip.h < 0) l = px; if (grip.h > 0) r = px
                            if (grip.v < 0) t = py; if (grip.v > 0) b = py
                            if (page.ratio > 0) {          // the height follows the width, if there is room for it
                                const hh = (r - l) * cut.width / page.ratio / cut.height
                                if (grip.v < 0) t = b - hh; else b = t + hh
                                if (t < 0 || b > 1) return
                            }
                            cut.move(l, t, r, b)
                        }
                    }
                }
            }
        }
    }
    MouseArea {
        anchors.fill: parent
        z: page.cropping ? -1 : 1
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        cursorShape: holder.width > page.width || holder.height > page.height ? pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor : Qt.ArrowCursor
        property point from; property point first
        onPressed: e => { from = Qt.point(e.x, e.y); first = page.off }
        onPositionChanged: e => { if (pressedButtons & (Qt.LeftButton | Qt.MiddleButton)) page.off = page.clamp(Qt.point(first.x + e.x - from.x, first.y + e.y - from.y)) }
        onClicked: e => { if (e.button === Qt.RightButton) page.menu(e.x, e.y) }
        onDoubleClicked: e => { if (e.button === Qt.LeftButton) { if (page.zoom > 0) { page.zoom = 0; page.off = Qt.point(0, 0) } else page.zoomTo(1, e.x, e.y) } }
        onWheel: e => { if (!page.cropping) page.zoomTo(page.scaled * Math.pow(1.0016, e.angleDelta.y), e.x, e.y) }
    }
    Column {
        anchors.centerIn: parent
        visible: page.bad
        spacing: 10
        Glyph { anchors.horizontalCenter: parent.horizontalCenter; text: "\u{F0026}"; font.pixelSize: 40 }
        Txt { text: "This picture could not be opened: it is damaged, or of a kind this does not know"; color: Ui.subtext }
    }
}
