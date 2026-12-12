pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Machine
import BArch.Ui

// the wallpaper scenes in the colors of the palette in use: a click puts one on the desktop and the lock screen (Looks, lookmodel.h)
ColumnLayout {
    id: page
    property string title: ""
    readonly property string paletteLabel: (Looks.palettes.filter(p => p.id === Looks.current)[0] || { label: Looks.current }).label
    spacing: 0

    Text {
        Layout.fillWidth: true
        Layout.margins: 16; Layout.bottomMargin: 4
        text: page.title; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true
    }
    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: availableWidth
        clip: true
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: parent.width
            spacing: 12
            Card {
                Layout.margins: 12
                title: "Scenes"
                subtitle: Looks.drawn ? "drawn in the colors of " + page.paletteLabel + ", the palette in use; they follow the mode and the pinned palettes"
                                      : "drawing the scenes in the colors of " + page.paletteLabel + " (about a minute)…"
                Flow {
                    Layout.fillWidth: true
                    spacing: 12
                    Repeater {
                        model: Looks.scenes
                        Rectangle {
                            id: tile
                            required property var modelData
                            readonly property bool chosen: modelData.id === Looks.scene
                            width: 252; height: 176
                            radius: Ui.radius
                            color: hover.hovered ? Ui.faint : "transparent"
                            border.width: chosen ? 2 : 1
                            border.color: chosen ? Ui.accent : Ui.surface
                            HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                            TapHandler { onTapped: Looks.setScene(tile.modelData.id) }
                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 6
                                Rectangle {
                                    Layout.preferredWidth: 236; Layout.preferredHeight: 133
                                    radius: 4; clip: true; color: Ui.sunken
                                    Image {
                                        anchors.fill: parent
                                        source: tile.modelData.thumb
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        cache: false
                                        sourceSize.width: 480
                                    }
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: tile.modelData.label + (tile.chosen ? "  ·  on the desktop" : "")
                                    elide: Text.ElideRight
                                    color: tile.chosen ? Ui.accent : Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
