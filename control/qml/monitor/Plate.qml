pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui
import BArch.Kit

// a maker's logo: always on the same light ground and in the same room, so that black ones are seen by night and none is bigger than the next
Rectangle {
    id: plate
    property string picture
    property string maker          // written when there is no logo of it
    readonly property bool drawn: picture !== "" && logo.status !== Image.Error
    visible: drawn || maker !== ""
    Txt { visible: !plate.drawn; anchors { fill: parent; leftMargin: 4; rightMargin: 4 } horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; text: plate.maker; font.bold: true; font.pixelSize: 13; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 8; color: "#4a5160" }
    implicitWidth: 92; implicitHeight: 34
    radius: 6
    color: Ui.dark ? "#e4e7ee" : "#f6f7f9"
    border.width: Ui.dark ? 0 : 1; border.color: Ui.surface
    Image { id: logo; anchors { fill: parent; leftMargin: parent.width * 0.09; rightMargin: parent.width * 0.09; topMargin: parent.height * 0.17; bottomMargin: parent.height * 0.17 } source: plate.picture ? "file://" + plate.picture : ""; sourceSize: Qt.size(width * 2, height * 2); fillMode: Image.PreserveAspectFit; asynchronous: true; mipmap: true }
}
