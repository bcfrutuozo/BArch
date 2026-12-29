pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui

// the ground of a card, the same in every program
Rectangle {
    property bool lit: false          // chosen
    property bool warm: false          // the pointer is over it
    radius: Ui.cardRadius
    color: Ui.raised
    border.width: lit ? 2 : 1
    border.color: lit ? Ui.accent : warm ? Ui.overlay : Ui.surface
    Behavior on border.color { ColorAnimation { duration: Ui.quick } }
}
