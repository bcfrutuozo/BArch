pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui

// how full something is: a bar with round ends, and a notch where its limit is
Rectangle {
    id: level
    property real part: 0          // 0..1
    property color tint: Ui.accent
    property real notch: 0
    implicitWidth: 80; implicitHeight: 5
    radius: height / 2
    color: Ui.alpha(Ui.text, 0.09)
    Rectangle {
        width: level.part > 0 ? Math.max(level.height, level.width * Math.min(1, level.part)) : 0; height: parent.height; radius: level.radius; color: level.tint
        Behavior on width { NumberAnimation { duration: Ui.calm; easing.type: Easing.OutCubic } }
        Behavior on color { ColorAnimation { duration: Ui.calm } }
    }
    Rectangle { visible: level.notch > 0 && level.notch < 1; x: level.width * level.notch; width: 1; height: parent.height + 4; y: -2; color: Ui.subtext }
}
