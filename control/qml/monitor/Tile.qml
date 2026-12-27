pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui
import BArch.Kit

// one of the numbers at the top: a click sorts the list by it
Rectangle {
    id: tile
    property string label
    property string big
    property string small
    property bool on: false
    property alias values: spark.values
    property alias second: spark.second
    property alias full: spark.full
    property color tint: Ui.accent
    signal hit()
    implicitHeight: 92
    radius: Ui.cardRadius
    color: Ui.raised
    border.width: on ? 2 : 1
    border.color: on ? Ui.accent : over.containsMouse ? Ui.overlay : Ui.surface
    clip: true
    Spark { id: spark; anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 2 } height: 44; color: tile.tint }
    Txt { x: 12; y: 8; text: tile.label; color: Ui.subtext; font.pixelSize: 12 }
    Txt { x: 12; y: 23; text: tile.big; font.pixelSize: 19; font.bold: true }
    Txt { anchors { right: parent.right; rightMargin: 12 } y: 9; width: Math.min(implicitWidth, tile.width - 80); text: tile.small; color: Ui.subtext; font.pixelSize: 11; horizontalAlignment: Text.AlignRight }
    MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: tile.hit() }
}
