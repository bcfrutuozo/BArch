pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import BArch.Ui

// the frame of the questions in the middle of the window
Popup {
    id: box
    property string title
    default property alias inside: body.data
    anchors.centerIn: parent
    width: 460
    padding: 22
    modal: true; focus: true
    background: Rectangle { color: Ui.raised; border.width: 1; border.color: Ui.surface; radius: 12 }
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.5) }
    contentItem: Column {
        id: body
        spacing: 14
        Txt { width: parent.width; text: box.title; font.pixelSize: 16; font.bold: true }
    }
}
