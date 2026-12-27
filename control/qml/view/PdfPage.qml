pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

// a PDF: its pages one under the other, with the contents and the small pages at the side
Item {
    id: page
    required property Pdf pdf
    property bool night: false
    property bool side: true
    property int turn: 0
    property bool bare: false          // full screen: nothing but the page
    property real zoom: 0          // 1: as on paper, at 96 dots an inch; 0: as wide as the window; -1: a whole page
    readonly property real dpr: Screen.devicePixelRatio
    readonly property size first: pdf.count > 0 ? pdf.pageSize(0) : Qt.size(595, 842)
    function shape(i) { const s = pdf.pageSize(i); return turn % 2 ? Qt.size(s.height, s.width) : Qt.size(s.width, s.height) }
    // points to the window's pixels
    readonly property real unit: { const s = turn % 2 ? Qt.size(first.height, first.width) : first; return zoom > 0 ? zoom * 96 / 72 : zoom < 0 ? Math.min((list.height - 16) / s.height, (list.width - 40) / s.width) : Math.min((list.width - 40) / s.width, 2.2) }
    readonly property int current: list.count ? Math.max(0, list.indexAt(list.contentX + list.width / 2, list.contentY + list.height / 3)) : 0
    signal menu(real x, real y)

    // ---- where one is
    function goTo(i, y) { if (i < 0 || i >= pdf.count) return; list.positionViewAtIndex(i, ListView.Beginning); if (y) list.contentY = Math.min(list.contentY + y * unit - list.height / 3, Math.max(0, list.contentHeight - list.height)) }
    function setZoom(z) { const at = current; zoom = z; Qt.callLater(() => goTo(at)) }
    function nearer(by) { setZoom(Math.max(0.2, Math.min(6, unit * 72 / 96 * by))) }
    function scroll(by) { list.contentY = Math.max(list.originY, Math.min(list.originY + Math.max(0, list.contentHeight - list.height), list.contentY + by)) }
    function takeFocus() { list.forceActiveFocus() }

    // ---- what is selected: words of one page to words of another
    property var known: ({})          // page: its words
    property var from: null          // {page, word}
    property var to: null
    function wordAt(i, x, y) {
        const l = known[i]
        if (!l || !l.length) return -1
        let best = -1, far = 1e9
        for (let k = 0; k < l.length; ++k) {
            const w = l[k], dy = y < w.y ? w.y - y : y > w.y + w.h ? y - w.y - w.h : 0, dx = x < w.x ? w.x - x : x > w.x + w.w ? x - w.x - w.w : 0, d = dy * 4 + dx
            if (d < far) { far = d; best = k }
        }
        return best
    }
    function onWord(i, x, y) { const l = known[i]; return l ? l.findIndex(w => x >= w.x && x <= w.x + w.w && y >= w.y && y <= w.y + w.h) : -1 }
    readonly property var span: { if (!from || !to) return null; const a = from.page < to.page || (from.page === to.page && from.word <= to.word); return a ? [from, to] : [to, from] }
    function chosen(i) {          // the first and the last of the selected words of a page
        const l = known[i]
        if (!span || !l || i < span[0].page || i > span[1].page) return null
        return [i === span[0].page ? span[0].word : 0, i === span[1].page ? span[1].word : l.length - 1]
    }
    readonly property bool any: span !== null
    function text() {
        if (!span) return ""
        let out = ""
        for (let i = span[0].page; i <= span[1].page; ++i) {
            const r = chosen(i), l = known[i]
            if (!r) continue
            for (let k = r[0]; k <= r[1]; ++k) { const n = l[k + 1]; out += l[k].t + (k === r[1] ? "" : n && n.y > l[k].y + l[k].h * 0.6 ? "\n" : l[k].s ? " " : "") }
            if (i < span[1].page) out += "\n"
        }
        return out
    }
    function all(i) { pdf.words(i); from = { page: i, word: 0 }; to = { page: i, word: (known[i] || []).length - 1 } }
    Connections {
        target: page.pdf
        function onWordsReady(i, words) { const k = Object.assign({}, page.known); k[i] = words; page.known = k }
        function onPathChanged() { page.known = ({}); page.from = page.to = null; page.turn = 0; page.hit = -1 }
        function onHitsChanged() { if (!page.pdf.hits.length) page.hit = -1; else if (page.hit < 0) { const n = page.pdf.hits.findIndex(h => h.page >= page.current); page.show(Math.max(0, n)) } }
    }
    property int hit: -1
    function show(n) { const l = pdf.hits; if (!l.length) return; hit = (n + l.length) % l.length; goTo(l[hit].page, l[hit].y) }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            visible: page.side && !page.bare && page.pdf.count > 0
            Layout.fillHeight: true; Layout.preferredWidth: 210
            color: Ui.raised
            Row {
                id: heads
                x: 10; y: 8; spacing: 6
                visible: page.pdf.outline.length > 0
                UiButton { small: true; primary: !contents.on; label: "Pages"; onClicked: contents.on = false }
                UiButton { small: true; primary: contents.on; label: "Contents"; onClicked: contents.on = true }
            }
            ListView {
                id: contents
                property bool on: true
                visible: on && page.pdf.outline.length > 0
                anchors { fill: parent; topMargin: 44 }
                clip: true; boundsBehavior: Flickable.StopAtBounds
                model: page.pdf.outline
                ScrollBar.vertical: Bar {}
                delegate: Rectangle {
                    id: entry
                    required property var modelData
                    width: ListView.view.width; height: 28
                    color: over.containsMouse ? Ui.faint : "transparent"
                    Txt { x: 12 + Math.min(5, entry.modelData.depth) * 12; width: parent.width - x - 40; height: parent.height; text: entry.modelData.title; font.bold: entry.modelData.depth === 0; font.pixelSize: 12 }
                    Txt { anchors.right: parent.right; anchors.rightMargin: 12; height: parent.height; text: entry.modelData.page + 1; color: Ui.subtext; font.pixelSize: 11 }
                    MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: page.goTo(entry.modelData.page) }
                    Tip { text: entry.modelData.title; when: over.containsMouse && entry.modelData.title.length > 24 }
                }
            }
            ListView {
                id: small
                visible: !contents.visible
                anchors { fill: parent; topMargin: heads.visible ? 44 : 8 }
                clip: true; boundsBehavior: Flickable.StopAtBounds
                spacing: 6
                model: page.pdf.count
                currentIndex: page.current
                highlightFollowsCurrentItem: false
                onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
                ScrollBar.vertical: Bar {}
                delegate: Item {
                    id: mini
                    required property int index
                    readonly property size s: page.shape(index)
                    width: ListView.view.width; height: 130 * s.height / s.width + 22
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter; width: 134; height: parent.height - 18
                        color: "transparent"; radius: 3; border.width: 2; border.color: page.current === mini.index ? Ui.accent : "transparent"
                        Image { anchors.fill: parent; anchors.margins: 2; source: "image://page/" + page.pdf.id_ + "/" + mini.index + "/" + (page.night ? 1 : 0) + "/" + page.turn; sourceSize.width: 130 * page.dpr }
                    }
                    Txt { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom } text: mini.index + 1; font.pixelSize: 11; color: page.current === mini.index ? Ui.accent : Ui.subtext }
                    MouseArea { anchors.fill: parent; onClicked: page.goTo(mini.index) }
                }
            }
            Line { anchors.right: parent.right; height: parent.height }
        }
        ListView {
            id: list
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            focus: true
            boundsBehavior: Flickable.StopAtBounds
            spacing: 12
            topMargin: 8; bottomMargin: 8
            cacheBuffer: 1500
            interactive: false          // dragging selects
            contentWidth: Math.max(width, page.shape(0).width * page.unit + 40)
            flickableDirection: Flickable.HorizontalAndVerticalFlick
            model: page.pdf.count
            ScrollBar.vertical: Bar {}
            ScrollBar.horizontal: Bar {}
            Keys.onPressed: e => {
                const tall = height * 0.9
                const by = { [Qt.Key_Down]: 70, [Qt.Key_Up]: -70, [Qt.Key_PageDown]: tall, [Qt.Key_PageUp]: -tall, [Qt.Key_Space]: e.modifiers & Qt.ShiftModifier ? -tall : tall }[e.key]
                e.accepted = true
                if (by !== undefined) { if (page.zoom < 0 && Math.abs(by) === tall) page.goTo(page.current + Math.sign(by)); else page.scroll(by) }
                else if (e.key === Qt.Key_Right || e.key === Qt.Key_N) page.goTo(page.current + 1)
                else if (e.key === Qt.Key_Left || e.key === Qt.Key_P) page.goTo(page.current - 1)
                else if (e.key === Qt.Key_Home) page.goTo(0)
                else if (e.key === Qt.Key_End) page.goTo(page.pdf.count - 1)
                else e.accepted = false
            }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.NoButton
                onWheel: e => {
                    if (e.modifiers & Qt.ControlModifier) { page.nearer(Math.pow(1.0015, e.angleDelta.y)); return }
                    page.scroll(-(e.pixelDelta.y || e.angleDelta.y * 0.9))
                    if (e.angleDelta.x) list.contentX = Math.max(0, Math.min(list.contentWidth - list.width, list.contentX - e.angleDelta.x))
                }
            }
            delegate: Item {
                id: leaf
                required property int index
                readonly property size s: page.shape(index)
                width: list.contentWidth; height: s.height * page.unit
                Component.onCompleted: if (!page.known[index]) page.pdf.words(index)          // ready before the hand is
                Rectangle {
                    id: paper
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: leaf.s.width * page.unit; height: parent.height
                    color: page.night ? "#1e1e1e" : "white"
                    Image {
                        anchors.fill: parent
                        source: "image://page/" + page.pdf.id_ + "/" + leaf.index + "/" + (page.night ? 1 : 0) + "/" + page.turn
                        sourceSize.width: Math.round(paper.width * page.dpr)
                        retainWhileLoading: true
                    }
                    // the marks: only on a page as it stands
                    Repeater {
                        model: page.turn === 0 ? page.pdf.hits.filter(h => h.page === leaf.index) : []
                        Rectangle {
                            required property var modelData
                            readonly property bool now: page.hit >= 0 && page.pdf.hits[page.hit] === modelData || (page.hit >= 0 && page.pdf.hits[page.hit] !== undefined && page.pdf.hits[page.hit].page === modelData.page && page.pdf.hits[page.hit].x === modelData.x && page.pdf.hits[page.hit].y === modelData.y)
                            x: modelData.x * page.unit - 1; y: modelData.y * page.unit - 1; width: modelData.w * page.unit + 2; height: modelData.h * page.unit + 2
                            color: now ? "#ff8800" : "#ffd400"; opacity: 0.4; radius: 2
                        }
                    }
                    Repeater {
                        readonly property var r: page.turn === 0 ? page.chosen(leaf.index) : null
                        model: r ? page.known[leaf.index].slice(r[0], r[1] + 1) : []
                        Rectangle { required property var modelData; x: modelData.x * page.unit; y: modelData.y * page.unit; width: (modelData.w + (modelData.s ? 2.5 : 0)) * page.unit; height: modelData.h * page.unit; color: "#5b8dff"; opacity: 0.35 }
                    }
                    MouseArea {
                        id: touch
                        anchors.fill: parent
                        enabled: page.turn === 0
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        property point down
                        property bool dragging: false
                        property string link
                        onEntered: if (!page.known[leaf.index]) page.pdf.words(leaf.index)
                        cursorShape: link !== "" ? Qt.PointingHandCursor : page.onWord(leaf.index, mouseX / page.unit, mouseY / page.unit) >= 0 ? Qt.IBeamCursor : Qt.ArrowCursor
                        onPressed: e => { list.forceActiveFocus(); if (e.button !== Qt.LeftButton) return; down = Qt.point(e.x, e.y); dragging = false; page.to = null }
                        onPositionChanged: e => {
                            const w = page.onWord(leaf.index, e.x / page.unit, e.y / page.unit), t = w >= 0 ? page.known[leaf.index][w].t : ""
                            link = /^(https?:\/\/|www\.)\S+\.\S+/.test(t) ? t.replace(/[.,;)\]]+$/, "") : ""
                            if (!(pressedButtons & Qt.LeftButton)) return
                            if (!dragging) { if (Math.abs(e.x - down.x) + Math.abs(e.y - down.y) < 6 || !page.known[leaf.index]) return; dragging = true; const a = page.wordAt(leaf.index, down.x / page.unit, down.y / page.unit); page.from = a < 0 ? null : { page: leaf.index, word: a } }
                            // it may have gone on to another page
                            const p = mapToItem(list.contentItem, e.x, e.y), i = list.indexAt(p.x, p.y), item = i >= 0 ? list.itemAtIndex(i) : null
                            if (!item) return
                            if (!page.known[i]) { page.pdf.words(i); return }
                            const q = mapToItem(item, e.x, e.y), k = page.wordAt(i, (q.x - (item.width - page.shape(i).width * page.unit) / 2) / page.unit, q.y / page.unit)
                            if (k >= 0) page.to = { page: i, word: k }
                        }
                        onDoubleClicked: e => { const w = page.onWord(leaf.index, e.x / page.unit, e.y / page.unit); if (w >= 0) { page.from = { page: leaf.index, word: w }; page.to = page.from } }
                        onClicked: e => {
                            if (e.button === Qt.RightButton) { const p = mapToItem(page, e.x, e.y); page.menu(p.x, p.y); return }
                            if (link !== "" && !dragging) Sys.open(link.startsWith("www.") ? "https://" + link : link)
                        }
                        Tip { text: touch.link; when: touch.link !== "" }
                    }
                }
            }
        }
    }
    Column {
        anchors.centerIn: parent
        visible: page.pdf.state_ === "loading" || page.pdf.state_ === "error"
        spacing: 10
        Glyph { anchors.horizontalCenter: parent.horizontalCenter; text: page.pdf.state_ === "error" ? "\u{F0026}" : "\u{F0226}"; font.pixelSize: 40 }
        Txt { text: page.pdf.state_ === "error" ? page.pdf.error : "Opening…"; color: Ui.subtext }
    }
    Column {
        anchors.centerIn: parent
        visible: page.pdf.state_ === "locked" || page.pdf.state_ === "wrong"
        onVisibleChanged: if (visible) word.forceActiveFocus()
        spacing: 12
        Glyph { anchors.horizontalCenter: parent.horizontalCenter; text: "\u{F033E}"; font.pixelSize: 36 }
        Txt { anchors.horizontalCenter: parent.horizontalCenter; text: page.pdf.state_ === "wrong" ? "That one did not open it" : "It opens with a password"; color: page.pdf.state_ === "wrong" ? Ui.red : Ui.text }
        UiField { id: word; width: 260; implicitHeight: 36; echoMode: TextInput.Password; Keys.onReturnPressed: { page.pdf.unlock(text); text = "" } }
    }
}
