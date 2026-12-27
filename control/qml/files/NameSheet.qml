pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui
import BArch.Kit

// a name: of something new, or another one for what is there
Sheet {
    id: box
    property var then: null
    property string was: ""
    property string word: "Create"
    readonly property string bad: field.text === "" ? "" : Ops.badName(field.text)
    function ask(what, name, button, stem, done) {
        title = what; was = name; word = button; then = done
        field.text = name
        open()
        field.forceActiveFocus()
        field.select(0, stem > 0 ? stem : name.length)
    }
    function run() { if (field.text === "" || bad !== "") return; close(); if (field.text !== was || word === "Create") then(field.text) }
    UiField { id: field; width: parent.width; implicitHeight: 36; Keys.onReturnPressed: box.run(); Keys.onEnterPressed: box.run() }
    Txt { visible: box.bad !== ""; width: parent.width; text: box.bad; color: Ui.red; font.pixelSize: 12 }
    Row {
        anchors.right: parent.right
        spacing: 8
        UiButton { label: "Cancel"; onClicked: box.close() }
        UiButton { label: box.word; primary: true; enabledBtn: field.text !== "" && box.bad === ""; onClicked: box.run() }
    }
}
