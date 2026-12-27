pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui

// a question with one way out and one way on; `word`: what has to be typed first, for what cannot be undone
Sheet {
    id: box
    property string text
    property string button: "Yes"
    property bool danger: true
    property string word
    property var then: null
    function ask(what, why, label, done, typed) {
        title = what; text = why; button = label; then = done; word = typed || ""; field.text = ""
        open()
        if (word !== "") field.forceActiveFocus(); else no.forceActiveFocus()
    }
    function run() { if (word !== "" && field.text.trim() !== word) return; const f = then; close(); f() }
    Txt { width: parent.width; wrapMode: Text.Wrap; color: Ui.subtext; text: box.text; elide: Text.ElideNone }
    Txt { visible: box.word !== ""; text: "Type  " + box.word + "  to go on"; font.bold: true }
    UiField { id: field; visible: box.word !== ""; width: parent.width; implicitHeight: 36; Keys.onReturnPressed: box.run(); Keys.onEnterPressed: box.run() }
    Row {
        anchors.right: parent.right
        spacing: 8
        UiButton { id: no; label: "Cancel"; border.color: activeFocus ? Ui.accent : Ui.surface; onClicked: box.close(); Keys.onReturnPressed: box.close(); Keys.onRightPressed: yes.forceActiveFocus(); KeyNavigation.tab: yes }
        UiButton { id: yes; label: box.button; danger: box.danger; primary: !box.danger; armed: activeFocus; enabledBtn: box.word === "" || field.text.trim() === box.word; onClicked: box.run(); Keys.onReturnPressed: box.run(); Keys.onLeftPressed: no.forceActiveFocus(); KeyNavigation.tab: no }
    }
}
