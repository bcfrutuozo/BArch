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

    // ---- written on it: the values of its fields, and what is put over the pages, in points
    property bool filling: false
    property string tool: "text"          // text, tick, cross, date, sign, highlight; "" moves
    property var values: ({})
    property var marks: []
    property int at: -1          // the one chosen
    property real letters: 12
    property string pen: "#101c5c"
    readonly property bool touched: marks.length > 0 || Object.keys(values).length > 0
    readonly property bool writing: filling && !!Window.activeFocusItem && Window.activeFocusItem.isWriting === true
    signal keep()
    signal signWanted()
    signal menuAsked(var items, real x, real y)
    function fill(on) { filling = on; at = -1; if (on) { turn = 0; night = false; tool = pdf.fields.length ? "" : "text" } takeFocus() }
    function discard() { values = ({}); marks = []; at = -1; filling = false }
    function setValue(f, v) { const o = Object.assign({}, values); if (f.kind === "radio" && v) for (const g of pdf.fields) if (g.kind === "radio" && g.name === f.name) o[g.id] = false; o[f.id] = v; values = o }
    function valueOf(f) { return values[f.id] !== undefined ? values[f.id] : f.value }
    function change(i, by) { const l = marks.slice(); l[i] = Object.assign({}, l[i], by); marks = l }
    function erase() { if (at < 0) return; const l = marks.slice(); l.splice(at, 1); at = -1; marks = l }
    function put(i, x, y) {
        const s = pdf.pageSize(i), h = letters * 1.5
        let m = null
        if (tool === "text") m = { kind: "text", x: x, y: y - h / 2, w: 40, h: h, text: "" }
        else if (tool === "tick" || tool === "cross") m = { kind: "text", x: x - letters / 2, y: y - h / 2, w: letters * 1.6, h: h, text: tool === "tick" ? "\u2713" : "\u2715" }
        else if (tool === "date") m = { kind: "text", x: x, y: y - h / 2, w: letters * 6, h: h, text: Qt.formatDate(new Date(), "dd/MM/yyyy") }
        else if (tool === "sign") {
            if (pdf.signature === "") { signWanted(); return }
            const z = pdf.signatureSize(), w = 150
            m = { kind: "picture", x: x - w / 2, y: y - w * z.height / z.width / 2, w: w, h: w * z.height / z.width, text: pdf.signature }
        }
        if (!m) { at = -1; return }
        m.page = i; m.size = letters; m.color = pen
        m.x = Math.max(0, Math.min(s.width - m.w, m.x)); m.y = Math.max(0, Math.min(s.height - m.h, m.y))
        marks = marks.concat([m]); at = marks.length - 1
        if (tool !== "tick" && tool !== "cross") tool = ""
    }
    function shine() {          // the words selected, line by line
        const l = []
        if (span) for (let i = span[0].page; i <= span[1].page; ++i) {
            const r = chosen(i)
            let b = null
            if (r) for (let k = r[0]; k <= r[1]; ++k) {
                const w = known[i][k]
                if (b && Math.abs(w.y - b.y) < b.h * 0.6 && w.x >= b.x) { const right = Math.max(b.x + b.w, w.x + w.w), foot = Math.max(b.y + b.h, w.y + w.h); b.y = Math.min(b.y, w.y); b.w = right - b.x; b.h = foot - b.y }
                else { b = { kind: "highlight", page: i, x: w.x, y: w.y, w: w.w, h: w.h, text: "", size: 0, color: "#ffe14d" }; l.push(b) }
            }
        }
        to = null
        if (l.length) marks = marks.concat(l)
    }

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
        function onPathChanged() { page.discard(); page.known = ({}); page.from = page.to = null; page.turn = 0; page.hit = -1 }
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
                        onReleased: if (page.filling && page.tool === "highlight" && dragging) page.shine()
                        cursorShape: page.filling && page.tool !== "" && page.tool !== "highlight" ? Qt.CrossCursor : link !== "" ? Qt.PointingHandCursor : page.onWord(leaf.index, mouseX / page.unit, mouseY / page.unit) >= 0 ? Qt.IBeamCursor : Qt.ArrowCursor
                        onPressed: e => { list.forceActiveFocus(); if (e.button !== Qt.LeftButton) return; down = Qt.point(e.x, e.y); dragging = false; page.to = null }
                        onPositionChanged: e => {
                            const w = page.onWord(leaf.index, e.x / page.unit, e.y / page.unit), t = w >= 0 ? page.known[leaf.index][w].t : ""
                            link = /^(https?:\/\/|www\.)\S+\.\S+/.test(t) ? t.replace(/[.,;)\]]+$/, "") : ""
                            if (!(pressedButtons & Qt.LeftButton) || (page.filling && page.tool !== "highlight" && page.tool !== "")) return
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
                            if (page.filling) { if (!dragging && page.tool !== "highlight") page.put(leaf.index, e.x / page.unit, e.y / page.unit); return }
                            if (link !== "" && !dragging) Sys.open(link.startsWith("www.") ? "https://" + link : link)
                        }
                        Tip { text: touch.link; when: touch.link !== "" }
                    }
                    Repeater {          // the fields of a form
                        model: page.filling ? page.pdf.fields.filter(f => f.page === leaf.index && !f.fixed) : []
                        Rectangle {
                            id: field
                            required property var modelData
                            readonly property var now: page.valueOf(modelData)
                            x: modelData.x * page.unit; y: modelData.y * page.unit; width: modelData.w * page.unit; height: modelData.h * page.unit
                            color: page.values[modelData.id] !== undefined ? "white" : Qt.rgba(0.35, 0.55, 1, 0.16); border.width: 1; border.color: words.activeFocus ? "#3584e4" : Qt.rgba(0.2, 0.4, 0.9, 0.5)
                            TextEdit {
                                id: words
                                readonly property bool isWriting: true
                                visible: field.modelData.kind === "text"
                                anchors { fill: parent; leftMargin: 3 }
                                clip: true
                                color: "#101010"; font.family: "Noto Sans"
                                font.pixelSize: Math.max(6, (field.modelData.size > 0 ? field.modelData.size : field.modelData.many ? 11 : Math.min(12, field.modelData.h * 0.7)) * page.unit)
                                verticalAlignment: field.modelData.many ? TextEdit.AlignTop : TextEdit.AlignVCenter
                                wrapMode: field.modelData.many ? TextEdit.Wrap : TextEdit.NoWrap
                                selectByMouse: true
                                Component.onCompleted: if (field.modelData.kind === "text") text = field.now || ""
                                onTextChanged: if (activeFocus && text !== field.now) page.setValue(field.modelData, text)
                                KeyNavigation.priority: KeyNavigation.BeforeItem
                                Keys.onPressed: e => { if (e.key === Qt.Key_Tab || (e.key === Qt.Key_Return && !field.modelData.many)) { e.accepted = true; nextItemInFocusChain(true).forceActiveFocus() } else if (e.key === Qt.Key_Backtab) { e.accepted = true; nextItemInFocusChain(false).forceActiveFocus() } else if (e.key === Qt.Key_Escape) { e.accepted = true; page.takeFocus() } }
                                activeFocusOnTab: field.modelData.kind === "text"
                            }
                            Text { visible: (field.modelData.kind === "check" || field.modelData.kind === "radio") && field.now === true; anchors.centerIn: parent; text: field.modelData.kind === "check" ? "\u2713" : "\u25CF"; font.pixelSize: parent.height * 0.9; color: "#101010" }
                            Text { visible: field.modelData.kind === "choice"; anchors { fill: parent; leftMargin: 3 } verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; text: field.now || ""; font.pixelSize: Math.min(12, field.modelData.h * 0.7) * page.unit; font.family: "Noto Sans"; color: "#101010" }
                            MouseArea {
                                anchors.fill: parent
                                enabled: field.modelData.kind !== "text"
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    const f = field.modelData
                                    if (f.kind === "check") page.setValue(f, field.now !== true)
                                    else if (f.kind === "radio") page.setValue(f, true)
                                    else if (f.kind === "choice") { const p = mapToItem(null, 0, height); page.menuAsked(Array.from(f.options).map(o => ({ label: o, icon: "", run: () => page.setValue(f, o) })), p.x, p.y) }
                                    else if (f.kind === "sign") { page.tool = "sign"; page.put(leaf.index, f.x + f.w / 2, f.y + f.h / 2) }
                                }
                            }
                        }
                    }
                    Repeater {          // what was put on it
                        model: page.turn === 0 ? page.marks.length : 0
                        Item {
                            id: mark
                            required property int index
                            readonly property var m: page.marks[index] || ({ page: -1, x: 0, y: 0, w: 1, h: 1 })
                            readonly property bool on: page.at === index
                            visible: m.page === leaf.index
                            x: m.x * page.unit; y: m.y * page.unit; width: m.w * page.unit; height: m.h * page.unit
                            onOnChanged: if (on && m.kind === "text" && m.text === "") Qt.callLater(() => own.forceActiveFocus())
                            Component.onCompleted: if (on && m.page === leaf.index && m.kind === "text" && m.text === "") own.forceActiveFocus()
                            Rectangle { visible: mark.m.kind === "highlight"; anchors.fill: parent; color: "#ffe14d"; opacity: 0.45 }
                            Image { visible: mark.m.kind === "picture"; anchors.fill: parent; source: mark.m.kind === "picture" ? "image://pic/" + encodeURIComponent(mark.m.text) + "?" + page.pdf.id_ : ""; mipmap: true }
                            MouseArea {
                                anchors { fill: parent; margins: -4 }
                                enabled: page.filling
                                cursorShape: Qt.SizeAllCursor
                                preventStealing: true
                                property point from
                                onPressed: e => { page.at = mark.index; from = mapToItem(paper, e.x, e.y) }
                                onPositionChanged: e => { const p = mapToItem(paper, e.x, e.y); page.change(mark.index, { x: mark.m.x + (p.x - from.x) / page.unit, y: mark.m.y + (p.y - from.y) / page.unit }); from = p }
                                onDoubleClicked: if (mark.m.kind === "text") own.forceActiveFocus()
                            }
                            TextEdit {
                                id: own
                                readonly property bool isWriting: true
                                visible: mark.m.kind === "text"
                                enabled: page.filling && (mark.on || activeFocus)
                                x: 2 * page.unit
                                color: mark.m.color || "black"; font.family: "Noto Sans"; font.pixelSize: Math.max(4, (mark.m.size || 12) * page.unit)
                                selectByMouse: true
                                Component.onCompleted: text = mark.m.text || ""
                                // the box is what the words take, as they will be in the file
                                function fit() { page.change(mark.index, { text: text, w: Math.max(12, implicitWidth / page.unit + 8), h: Math.max(mark.m.size * 1.5, implicitHeight / page.unit + 2) }) }
                                onTextChanged: if (activeFocus) fit()
                                onActiveFocusChanged: if (!activeFocus && text === "" && mark.m.kind === "text" && mark.on) page.erase()
                                Keys.onEscapePressed: page.takeFocus()
                            }
                            Rectangle { visible: page.filling && mark.on; anchors { fill: parent; margins: -3 } color: "transparent"; border.width: 1; border.color: "#3584e4"; radius: 3 }
                            Rectangle {          // smaller, bigger
                                visible: page.filling && mark.on && mark.m.kind === "picture"
                                width: 12; height: 12; radius: 6; color: "#3584e4"; anchors { horizontalCenter: parent.right; verticalCenter: parent.bottom }
                                MouseArea { anchors { fill: parent; margins: -6 } cursorShape: Qt.SizeFDiagCursor; preventStealing: true; onPositionChanged: e => { const p = mapToItem(mark, e.x, e.y), w = Math.max(20, p.x / page.unit); page.change(mark.index, { w: w, h: w * mark.m.h / mark.m.w }) } }
                            }
                        }
                    }
                }
            }
        }
    }
    Rectangle {          // what to write with
        visible: page.filling
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 16 }
        width: tray.implicitWidth + 24; height: 48; radius: 12
        color: Ui.raised; border.width: 1; border.color: Ui.surface
        MouseArea { anchors.fill: parent }
        Row {
            id: tray
            anchors.centerIn: parent
            spacing: 5
            Repeater {
                model: [["", "\u{F01C0}", "Move what is there"], ["text", "\u{F0284}", "Text: click where it goes"], ["tick", "\u{F012C}", "A tick"], ["cross", "\u{F0156}", "A cross"], ["date", "\u{F00ED}", "Today's date"], ["highlight", "\u{F0652}", "Highlight: drag over the words"], ["sign", "\u{F0DFB}", "Your signature"]]
                Tool { required property var modelData; anchors.verticalCenter: parent?.verticalCenter; icon: modelData[1]; hint: modelData[2]; on: page.tool === modelData[0]; onHit: { if (modelData[0] === "sign" && page.pdf.signature === "") page.signWanted(); page.tool = modelData[0]; page.takeFocus() } }
            }
            Tool { anchors.verticalCenter: parent.verticalCenter; icon: "\u{F0450}"; hint: "Another signature"; off: page.pdf.signature === ""; onHit: page.signWanted() }
            Txt { anchors.verticalCenter: parent.verticalCenter; text: Math.round(page.letters); color: Ui.subtext; font.pixelSize: 12 }
            UiSlider { anchors.verticalCenter: parent.verticalCenter; width: 80; from: 6; to: 36; step: 1; value: page.letters; onMoved: v => { page.letters = v; const m = page.marks[page.at]; if (m && m.kind === "text") page.change(page.at, { size: v, w: m.w * v / m.size, h: m.h * v / m.size }) } }
            Repeater {
                model: ["#101c5c", "#101010", "#c01c28"]
                Rectangle { id: drop; required property string modelData; anchors.verticalCenter: parent?.verticalCenter; width: 20; height: 20; radius: 10; color: modelData; border.width: page.pen === modelData ? 3 : 1; border.color: page.pen === modelData ? Ui.accent : Ui.overlay; MouseArea { anchors.fill: parent; onClicked: { page.pen = drop.modelData; const m = page.marks[page.at]; if (m && m.kind === "text") page.change(page.at, { color: drop.modelData }) } } }
            }
            Tool { anchors.verticalCenter: parent.verticalCenter; icon: "\u{F01B4}"; hint: "Take this one away (Del)"; off: page.at < 0; onHit: page.erase() }
            UiButton { anchors.verticalCenter: parent.verticalCenter; label: "Cancel"; onClicked: page.discard() }
            UiButton { anchors.verticalCenter: parent.verticalCenter; label: "Save…"; primary: true; enabledBtn: page.touched; tooltip: "In a new file; this one stays as it is"; onClicked: page.keep() }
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
