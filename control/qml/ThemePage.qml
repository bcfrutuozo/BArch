pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Machine
import BArch.Ui

// the palettes of the theme, dark and light: a click pins one on its side (Looks, lookmodel.h); the pinned palette of
// the mode in use paints the apps, the accent, the terminal and the wallpaper
ColumnLayout {
    id: page
    property string title: ""
    spacing: 0

    component Swatches: Row {
        id: sw
        required property var colors
        spacing: 0
        Repeater {
            model: ["base", "surface", "overlay", "text", "accent", "green", "yellow", "red"]
            Rectangle {
                required property string modelData
                width: 22; height: 22
                color: sw.colors[modelData] || "transparent"
            }
        }
    }

    component Tile: Rectangle {
        id: tile
        required property var modelData
        readonly property bool pinned: modelData.id === (modelData.dark ? Looks.darkPick : Looks.lightPick)
        readonly property bool inUse: modelData.id === Looks.current
        width: 212; height: 76
        radius: Ui.radius
        color: hover.hovered ? Ui.faint : "transparent"
        border.width: pinned ? 2 : 1
        border.color: pinned ? Ui.accent : Ui.surface
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: Looks.pin(tile.modelData.id) }
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: tile.modelData.label; elide: Text.ElideRight
                    color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize; font.bold: tile.pinned
                }
                Text {
                    visible: tile.inUse
                    text: "in use"; color: Ui.accent; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2
                }
            }
            Rectangle {
                Layout.alignment: Qt.AlignLeft
                implicitWidth: swatches.width; implicitHeight: swatches.height
                radius: 4; clip: true; color: "transparent"
                Swatches { id: swatches; colors: tile.modelData.colors }
            }
        }
    }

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
            Repeater {
                model: [true, false]
                Card {
                    id: group
                    required property bool modelData
                    Layout.margins: 12; Layout.bottomMargin: 0
                    title: modelData ? "Dark" : "Light"
                    subtitle: (modelData ? "what Dark mode shows" : "what Light mode shows") +
                              (modelData === Looks.dark ? " (now)" : "") + ": a click pins it"
                    Flow {
                        Layout.fillWidth: true
                        spacing: 10
                        Repeater {
                            model: Looks.palettes.filter(p => p.dark === group.modelData)
                            Tile {}
                        }
                    }
                }
            }
            Item { Layout.preferredHeight: 12 }
        }
    }
}
