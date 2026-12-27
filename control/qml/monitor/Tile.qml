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
    property bool adds: false          // it can be seen together with others: Ctrl+click, Shift+click up to it, or its corner
    signal hit()
    signal added()
    signal reached(bool more)          // Shift: all up to this one; more: with the ones there were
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
    MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: e => { if (tile.adds && (e.modifiers & Qt.ShiftModifier)) tile.reached((e.modifiers & Qt.ControlModifier) !== 0); else if (tile.adds && (e.modifiers & Qt.ControlModifier)) tile.added(); else tile.hit() } }
    Tool { visible: tile.adds && (over.containsMouse || corner.hovered); anchors { right: parent.right; bottom: parent.bottom; margins: 3 } icon: tile.on ? "\u{F0374}" : "\u{F0415}"; hint: tile.on ? "Take it away (Ctrl+click)" : "See it with the others (Ctrl+click; Shift+click takes all up to it)"; onHit: tile.added(); HoverHandler { id: corner } }
}
