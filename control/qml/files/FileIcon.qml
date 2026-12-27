pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui
import BArch.Kit

// a file's picture: Papirus' where that theme is, a glyph elsewhere
Item {
    id: root
    property string icon
    property string glyph
    property bool dir: false
    property int size: 22
    implicitWidth: size; implicitHeight: size
    Image {
        anchors.fill: parent
        visible: root.icon !== ""
        source: root.icon === "" ? "" : "file:///usr/share/icons/Papirus/64x64/" + root.icon.replace("%1", Ui.dark ? "violet" : "blue")
        sourceSize: Qt.size(root.size * 2, root.size * 2)
        asynchronous: true
    }
    Glyph { anchors.centerIn: parent; visible: root.icon === ""; text: root.glyph; font.pixelSize: root.size * 0.9; color: root.dir ? Ui.accent : Ui.subtext }
}
