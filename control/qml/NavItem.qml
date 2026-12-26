pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Ui

// a section (header), a page or a search result (`detail`: where it is) in the sidebar
Rectangle {
    id: nav
    property string label: ""
    property string icon: ""
    property bool current: false
    property bool header: false
    property bool chosen: false
    property string detail: ""
    property int marks: 0
    signal picked()

    Layout.fillWidth: true
    implicitHeight: detail ? 42 : header ? 34 : 30
    radius: Ui.radius
    color: chosen || (current && !header) ? Ui.surface : (mouse.containsMouse ? Ui.faint : "transparent")
    Behavior on color { ColorAnimation { duration: 110 } }
    RowLayout {
        anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
        spacing: 8
        Text { Layout.preferredWidth: 18; horizontalAlignment: Text.AlignHCenter; text: nav.icon; color: nav.current ? Ui.accent : Ui.subtext; font.family: Ui.iconFont; font.pixelSize: Ui.fontSize + 1 }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Text { Layout.fillWidth: true; text: nav.label; color: nav.current || nav.chosen ? Ui.accent : Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize; font.bold: nav.header; elide: Text.ElideRight }
            Text { visible: nav.detail !== ""; Layout.fillWidth: true; text: nav.detail; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2; elide: Text.ElideRight }
        }
        Text { visible: nav.header; text: nav.current ? "󰅀" : "󰅂"; color: Ui.overlay; font.family: Ui.iconFont; font.pixelSize: Ui.fontSize }
        Rectangle {
            visible: nav.marks > 0
            implicitWidth: markText.implicitWidth + 10; implicitHeight: 16; radius: 8
            color: Ui.surface
            Text { id: markText; anchors.centerIn: parent; text: nav.marks; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize - 4; font.bold: true }
        }
    }
    MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: nav.picked() }
}
