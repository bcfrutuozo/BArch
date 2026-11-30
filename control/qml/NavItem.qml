pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Ui

// a page in the sidebar
Rectangle {
    id: nav
    property string label: ""
    property string icon: ""
    property bool current: false
    signal picked()

    Layout.fillWidth: true
    implicitHeight: 32
    radius: Ui.radius
    color: current ? Ui.surface : (mouse.containsMouse ? Ui.faint : "transparent")
    Behavior on color { ColorAnimation { duration: 110 } }
    RowLayout {
        anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
        spacing: 8
        Text { Layout.preferredWidth: 18; horizontalAlignment: Text.AlignHCenter; text: nav.icon; color: nav.current ? Ui.accent : Ui.subtext; font.family: Ui.iconFont; font.pixelSize: Ui.fontSize + 1 }
        Text { Layout.fillWidth: true; text: nav.label; color: nav.current ? Ui.accent : Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize; elide: Text.ElideRight }
    }
    MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: nav.picked() }
}
