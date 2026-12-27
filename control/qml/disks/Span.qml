pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui
import BArch.Kit

// how much of the room a partition takes: its end is dragged, or typed in GB
Column {
    id: span
    property real least: 0
    property real most: 1
    property real used: 0
    property real was: -1          // the size it has now, if it has one
    property real value: most
    property color tint: Ui.accent
    readonly property bool typing: field.activeFocus
    signal done()
    function set(v) { value = Math.max(least, Math.min(most, Math.round(v / 1048576) * 1048576)) }
    function show() { field.text = (value / 1e9).toFixed(value < 1e10 ? 2 : 1) }
    onValueChanged: if (!field.activeFocus) show()
    Component.onCompleted: show()
    spacing: 10
    Item {
        width: parent.width; height: 46
        Rectangle { anchors.fill: parent; radius: 6; color: "transparent"; border.width: 1; border.color: Ui.surface }
        Rectangle {
            id: box
            width: Math.max(8, parent.width * span.value / span.most); height: parent.height; radius: 6
            color: Qt.rgba(span.tint.r, span.tint.g, span.tint.b, 0.2); border.width: 1; border.color: span.tint
            Rectangle { visible: span.used > 0; width: Math.min(parent.width, parent.parent.width * span.used / span.most); height: parent.height; radius: 6; color: span.tint; opacity: 0.35 }
            Txt { x: 10; anchors.verticalCenter: parent.verticalCenter; width: Math.max(0, parent.width - 24); text: Sys.size(span.value); font.bold: true }
        }
        Rectangle { visible: span.was > 0 && span.was < span.most; x: parent.width * span.was / span.most - 1; width: 2; height: parent.height; color: Ui.subtext; opacity: 0.6 }
        Rectangle { x: box.width - 5; anchors.verticalCenter: parent.verticalCenter; width: 6; height: 24; radius: 3; color: Ui.text; scale: drag.containsMouse || drag.pressed ? 1.2 : 1 }
        MouseArea { id: drag; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.SizeHorCursor; preventStealing: true; onPositionChanged: e => { if (pressed) span.set(e.x / width * span.most) } onPressed: e => span.set(e.x / width * span.most) }
    }
    Row {
        spacing: 8
        UiField { id: field; width: 100; onTextEdited: { const v = parseFloat(text.replace(",", ".")); if (!isNaN(v)) span.set(v * 1e9) } onActiveFocusChanged: if (!activeFocus) span.show(); Keys.onReturnPressed: { span.show(); span.done() } Keys.onEnterPressed: { span.show(); span.done() } }
        Txt { height: 30; text: "GB" }
        UiButton { visible: span.least > 0 && span.least < span.most; label: "Smallest"; onClicked: span.set(span.least) }
        UiButton { label: "All the room"; onClicked: span.set(span.most) }
        UiButton { visible: span.was > 0; label: "As it is"; onClicked: span.set(span.was) }
    }
    Txt { width: parent.width; color: Ui.subtext; font.pixelSize: 12; text: (span.least > 0 ? "from " + Sys.size(span.least) + " " : "") + "up to " + Sys.size(span.most) }
}
