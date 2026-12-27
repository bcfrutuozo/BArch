// A small named button of the Bluetooth panel's rows (Disconnect, Forget).

pragma ComponentBehavior: Bound
import QtQuick
import "../theme"

Rectangle {
    id: action
    property string label: ""
    property bool danger: false
    signal activated()
    implicitWidth: actionText.implicitWidth + 16
    implicitHeight: 24
    radius: Theme.buttonRadius
    color: actionMouse.containsMouse ? (danger ? Qt.alpha(Theme.crit, 0.15) : Theme.hover) : "transparent"
    border.width: 1
    border.color: danger && actionMouse.containsMouse ? Theme.crit : Theme.border
    Text {
        id: actionText
        anchors.centerIn: parent
        text: action.label
        color: action.danger ? Theme.crit : Theme.fg
        font.family: Theme.font
        font.pixelSize: Theme.fontSize - 3
    }
    MouseArea {
        id: actionMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: action.activated()
    }
}
