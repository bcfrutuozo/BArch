// A phone with its maker's mark on the screen: Apple's for an iPhone, the robot for an Android. Drawn, since no font
// has it: the glyphs either are the bare phone or put the mark beside it.

pragma ComponentBehavior: Bound
import QtQuick
import "."

Rectangle {
    id: root

    property string os: ""                  // "ios", "android"
    property real size: Theme.fontSize + 4  // its height
    property color tint: Theme.fg

    implicitHeight: size
    implicitWidth: Math.round(size * 0.68)
    radius: size * 0.16
    color: "transparent"
    border.width: Math.max(1, size * 0.075)
    border.color: tint
    Behavior on tint { ColorAnimation { duration: 200 } }

    Text {
        anchors.centerIn: parent
        text: root.os === "ios" ? "\u{F0035}" : root.os === "android" ? "\u{F0032}" : ""        // md-apple / md-android
        color: root.tint
        font.family: Theme.iconFont
        font.pixelSize: root.size * 0.52
    }
}
