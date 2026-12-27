pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui
import BArch.Kit

// an archive's password: it goes to the program that opens it and is kept nowhere
Sheet {
    id: box
    property var then: null
    property bool again: false
    function ask(name, wrong, done) { title = "“" + name + "” has a password"; again = wrong; then = done; field.text = ""; open(); field.forceActiveFocus() }
    function run() { if (field.text === "") return; const word = field.text; field.text = ""; close(); then(word) }
    onClosed: field.text = ""
    UiField { id: field; width: parent.width; implicitHeight: 36; echoMode: TextInput.Password; placeholderText: "Password"; Keys.onReturnPressed: box.run(); Keys.onEnterPressed: box.run() }
    Txt { visible: box.again; width: parent.width; text: "That one did not open it."; color: Ui.red; font.pixelSize: 12 }
    Row {
        anchors.right: parent.right
        spacing: 8
        UiButton { label: "Cancel"; onClicked: box.close() }
        UiButton { label: "Extract"; primary: true; enabledBtn: field.text !== ""; onClicked: box.run() }
    }
}
