pragma ComponentBehavior: Bound
// finds, and changes, words in the note being written
import QtQuick
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

Rectangle {
    id: bar
    required property TextEdit page
    required property Vault vault
    property bool changing: false
    property int at: -1
    readonly property string word: visible ? field.text : ""
    readonly property var l: visible && field.text !== "" ? vault.placesIn(page.text, field.text) : []
    visible: false
    implicitHeight: changing ? 80 : 44
    color: Ui.raised

    function start(change) {
        const s = page.selectedText
        changing = change; visible = true
        if (s !== "" && !/[\n\u2029]/.test(s)) field.text = s
        field.forceActiveFocus(); field.selectAll()
        first()
    }
    function end() { visible = false; page.forceActiveFocus() }
    function first() { at = l.findIndex(i => i >= page.selectionStart); if (at < 0) at = l.length ? 0 : -1; show() }
    function show() { if (at >= 0 && at < l.length) page.select(l[at], l[at] + field.text.length) }
    function go(by) { if (!l.length) return; at = (at + by + l.length) % l.length; show() }
    function change() {
        if (at < 0 || at >= l.length) return
        const i = l[at]
        page.remove(i, i + field.text.length); page.insert(i, other.text)
        page.cursorPosition = i + other.text.length
        first()
    }
    function changeAll() {          // one step to undo, however many there are
        const n = l.length
        if (!n) return
        const t = page.text, a = l[0], b = l[n - 1] + field.text.length
        let out = "", last = a
        for (const i of l) { out += t.slice(last, i) + other.text; last = i + field.text.length }
        page.remove(a, b); page.insert(a, out)
        at = -1
        done(n)
    }
    signal done(int n)

    ColumnLayout {
        anchors { fill: parent; leftMargin: 14; rightMargin: 10; topMargin: 6; bottomMargin: 6 }
        spacing: 4
        RowLayout {
            spacing: 6
            UiField {
                id: field
                Layout.preferredWidth: 300; implicitHeight: 30
                placeholderText: "Find in this note"
                onTextEdited: bar.first()
                Keys.onEscapePressed: bar.end()
                Keys.onPressed: e => { if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { e.accepted = true; bar.go(e.modifiers & Qt.ShiftModifier ? -1 : 1) } else if (e.key === Qt.Key_Tab && bar.changing) { e.accepted = true; other.forceActiveFocus() } }
            }
            Txt { Layout.preferredWidth: 80; text: field.text === "" ? "" : bar.l.length ? (bar.at + 1) + " of " + bar.l.length : "Not here"; color: Ui.subtext; font.pixelSize: 12 }
            Tool { icon: "\u{F0143}"; hint: "The one before (Shift+Enter)"; off: !bar.l.length; onHit: bar.go(-1) }
            Tool { icon: "\u{F0140}"; hint: "The next one (Enter)"; off: !bar.l.length; onHit: bar.go(1) }
            Tool { icon: "\u{F06D4}"; hint: "Change it for something else (Ctrl+R)"; on: bar.changing; onHit: bar.changing = !bar.changing }
            Item { Layout.fillWidth: true }
            Tool { icon: "\u{F0156}"; hint: "Close (Esc)"; onHit: bar.end() }
        }
        RowLayout {
            visible: bar.changing
            spacing: 6
            UiField { id: other; Layout.preferredWidth: 300; implicitHeight: 30; placeholderText: "Change it to"; Keys.onEscapePressed: bar.end(); Keys.onReturnPressed: { bar.change(); other.forceActiveFocus() } }
            UiButton { small: true; label: "Change"; enabledBtn: bar.l.length > 0; onClicked: bar.change() }
            UiButton { small: true; label: "All of them"; enabledBtn: bar.l.length > 0; onClicked: bar.changeAll() }
        }
    }
    Line { anchors.bottom: parent.bottom; width: parent.width }
}
