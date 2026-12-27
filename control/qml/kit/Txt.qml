pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui

Text {
    color: Ui.text
    font.family: Ui.font
    font.pixelSize: Ui.fontSize
    elide: Text.ElideRight
    verticalAlignment: Text.AlignVCenter
    textFormat: Text.PlainText          // a file's name is never markup
}
