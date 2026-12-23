// Icon.qml — an item's picture with its quality around it.
pragma ComponentBehavior: Bound
import QtQuick

Rectangle {
    id: box
    property string source: ""
    property int size: 40
    property color edge: Ui.surface
    implicitWidth: size
    implicitHeight: size
    radius: 6
    color: Ui.sunken
    border.width: 2
    border.color: edge
    Image {
        anchors { fill: parent; margins: 2 }
        source: box.source
        sourceSize: Qt.size(64, 64)
        asynchronous: true
        fillMode: Image.PreserveAspectCrop
    }
}
