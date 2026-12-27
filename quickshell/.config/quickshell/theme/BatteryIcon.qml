// The bar item of everything with a battery (AirPods, gamepad, mouse, iPhone): only the icon, its color the
// level (green full, yellow half way, red near the end) and a small bolt beside it while charging. The number
// is in the panel the click opens.

pragma ComponentBehavior: Bound
import QtQuick
import "."

Row {
    id: root

    property string glyph: ""
    property string phone: ""               // "ios" or "android": the phone with that mark, instead of a glyph
    property int level: -1                  // -1 = not known: the bar's plain color
    property bool charging: false
    property color tint: Theme.batteryColor(level)

    spacing: 1

    PhoneIcon {
        anchors.verticalCenter: parent.verticalCenter
        visible: root.phone !== ""
        os: root.phone
        tint: root.tint
    }
    Text {
        anchors.verticalCenter: parent.verticalCenter
        visible: root.phone === ""
        text: root.glyph
        color: root.tint
        font.family: Theme.font
        font.pixelSize: Theme.fontSize + 2
        Behavior on color { ColorAnimation { duration: 200 } }
    }
    Text {
        anchors.verticalCenter: parent.verticalCenter
        visible: root.charging
        text: String.fromCodePoint(0xF140B)          // md-lightning_bolt
        color: root.tint
        font.family: Theme.font
        font.pixelSize: Theme.fontSize - 2
    }
}
