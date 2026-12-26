// The UPS as the bar shows it: a small tower in the color of its charge. Beside it, the mode: a bolt while it charges, a cut
// plug on battery (blinking once the charge is ending). A battery with an exclamation mark takes the tower's place when
// it asks for a new battery.

pragma ComponentBehavior: Bound
import QtQuick
import "../theme"

Row {
    id: root

    property real size: Theme.fontSize + 2
    property color tint: Theme.fg
    property bool replace: false
    property bool charging: false
    property bool onBattery: false
    property bool low: false

    spacing: 2

    Item {
        anchors.verticalCenter: parent.verticalCenter
        width: root.replace ? alert.implicitWidth : tower.width
        height: root.size

        Text {
            id: alert
            anchors.centerIn: parent
            visible: root.replace
            text: String.fromCodePoint(0xF10CC)          // md-battery_alert_variant
            color: Theme.red
            font.family: Theme.font
            font.pixelSize: root.size
        }
        Rectangle {
            id: tower
            visible: !root.replace
            anchors.verticalCenter: parent.verticalCenter
            width: Math.round(root.size * 0.72)
            height: Math.round(root.size * 0.94)
            radius: Math.max(2, root.size * 0.14)
            color: "transparent"
            border.color: root.tint
            border.width: Math.max(1.5, root.size * 0.1)
            Behavior on border.color { ColorAnimation { duration: 200 } }
            // its display, and the button under it
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Math.round(parent.height * 0.25)
                width: Math.round(parent.width * 0.46)
                height: Math.max(2, Math.round(parent.height * 0.2))
                color: root.tint
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Math.round(parent.height * 0.62)
                width: Math.max(2, Math.round(parent.width * 0.24))
                height: width
                radius: width / 2
                color: root.tint
            }
        }
    }
    Text {
        id: mode
        anchors.verticalCenter: parent.verticalCenter
        visible: root.onBattery || root.charging
        text: String.fromCodePoint(root.onBattery ? 0xF06A6 : 0xF140B)          // md-power_plug_off, md-lightning_bolt
        color: root.tint
        font.family: Theme.font
        font.pixelSize: root.size - (root.onBattery ? 2 : 4)
        SequentialAnimation on opacity {
            running: root.onBattery && root.low
            loops: Animation.Infinite
            alwaysRunToEnd: true
            NumberAnimation { to: 0.2; duration: 700 }
            NumberAnimation { to: 1; duration: 700 }
        }
    }
}
