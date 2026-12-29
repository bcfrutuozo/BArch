pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui

Text {
    color: Ui.text
    font.family: Ui.font
    font.pixelSize: Ui.fontSize
    font.features: { "tnum": 1 }          // a number that changes does not move what is beside it, whatever the font
    elide: Text.ElideRight
    verticalAlignment: Text.AlignVCenter
    textFormat: Text.PlainText          // a file's name is never markup
}
