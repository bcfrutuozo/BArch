// The mouse's panel (MouseWidget.qml): level, charging or not.

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root

    required property int battery
    required property int lastLevel         // the last one read through the receiver, -1 = none yet
    required property bool charging
    required property color tint
    required property string glyph

    // on the cable 100 % may only mean "plugged in"; anything under it is the real level
    readonly property bool levelKnown: !charging || (battery >= 0 && battery < 100)

    implicitHeight: body.implicitHeight + 24
    color: Theme.bg
    border.color: Theme.popupBorder
    border.width: Theme.popupBorderWidth
    radius: Theme.popupRadius

    component Label: Text {
        color: Theme.fg
        font.family: Theme.font
        font.pixelSize: Theme.fontSize
    }

    ColumnLayout {
        id: body
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Label { text: root.glyph; font.pixelSize: Theme.fontSize + 8; color: root.tint }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Label { text: "Scimitar"; font.bold: true }
                Label {
                    text: root.charging ? "Charging, on its cable" : "On battery, through the receiver"
                    color: Theme.dim
                    font.pixelSize: Theme.fontSize - 2
                }
            }
            Label {
                visible: root.levelKnown
                text: root.battery < 0 ? "…" : root.battery + "%"
                font.pixelSize: Theme.fontSize + 4
                color: root.tint
            }
        }
        Rectangle {
            visible: root.levelKnown
            Layout.fillWidth: true
            implicitHeight: 4
            radius: 2
            color: Theme.border
            Rectangle {
                width: parent.width * Math.max(0, root.battery) / 100
                height: parent.height
                radius: 2
                color: root.tint
            }
        }
        Label {
            visible: !root.levelKnown
            Layout.fillWidth: true
            text: (root.lastLevel >= 0 ? "It was at " + root.lastLevel + "% when plugged in. " : "")
                + "On its cable it may say 100% before it is full."
            color: Theme.dim
            font.pixelSize: Theme.fontSize - 2
            wrapMode: Text.Wrap
        }
    }
}
