pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui

// what just happened, or why it did not
Rectangle {
    id: toast
    property string text
    property bool bad: false
    property real lift: 44
    function say(what, wrong) { text = what; bad = !!wrong; off.restart() }
    visible: text !== ""
    anchors { bottom: parent.bottom; bottomMargin: lift; horizontalCenter: parent.horizontalCenter }
    width: Math.min(told.implicitWidth + 32, parent.width - 80); height: 38; radius: 19
    color: Ui.raised
    border.width: 1; border.color: bad ? Ui.red : Ui.accent
    z: 50
    Txt { id: told; anchors.centerIn: parent; width: Math.min(implicitWidth, parent.width - 24); text: toast.text }
    Timer { id: off; interval: toast.bad ? 7000 : 3000; onTriggered: toast.text = "" }
}
