pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Machine
import BArch.Ui

// the wallpapers: for each mode, all of its photos in turn or the one that stays; a click puts it on the desktop and the
// lock screen (Looks, lookmodel.h)
ColumnLayout {
    id: page
    property string title: ""
    property int tick: 0                    // the photo in turn changes by the clock, with nothing written anywhere
    spacing: 0
    Timer { interval: 15000; repeat: true; running: page.visible; onTriggered: page.tick++ }

    component Photo: Rectangle {
        property alias source: image.source
        color: Ui.sunken; clip: true
        Image {
            id: image
            anchors.fill: parent
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            sourceSize.width: 480
        }
    }
    component Tile: Rectangle {
        id: tile
        property string label: ""
        property string detail: ""
        property bool chosen: false
        default property alias picture: frame.data
        signal picked()
        width: 252; height: 196
        radius: Ui.radius
        color: hover.hovered ? Ui.faint : "transparent"
        border.width: chosen ? 2 : 1
        border.color: chosen ? Ui.accent : Ui.surface
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: tile.picked() }
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 4
            Item { id: frame; Layout.preferredWidth: 236; Layout.preferredHeight: 133 }
            Text {
                Layout.fillWidth: true
                text: tile.label; elide: Text.ElideRight
                color: tile.chosen ? Ui.accent : Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize; font.bold: tile.chosen
            }
            Text {
                Layout.fillWidth: true
                text: tile.detail; elide: Text.ElideRight
                color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2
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
                model: Looks.dark ? [true, false] : [false, true]       // the mode in use first
                Card {
                    id: mode
                    required property bool modelData
                    readonly property bool dark: modelData
                    readonly property var photos: Looks.scenes.filter(s => s.side === (dark ? "dark" : "light"))
                    readonly property string choice: dark ? Looks.night : Looks.day
                    readonly property string showing: { page.tick; mode.choice; return Looks.showing(dark) }
                    Layout.margins: 12
                    title: dark ? "Night" : "Day"
                    subtitle: photos.length === 0 ? "preparing the photos…"
                            : (dark === Looks.dark ? "in use now" : "from the next change of mode") + "; on the desktop and the lock screen"
                    Flow {
                        Layout.fillWidth: true
                        spacing: 12
                        visible: mode.photos.length > 0
                        Tile {
                            label: "All of them in turn"
                            detail: "a new one every half hour"
                            chosen: mode.choice === "rotate"
                            onPicked: Looks.setScene(mode.dark, "rotate")
                            Row {
                                anchors.fill: parent
                                spacing: 2
                                Repeater {
                                    model: mode.photos
                                    Photo {
                                        required property var modelData
                                        width: (236 - 2 * (mode.photos.length - 1)) / mode.photos.length; height: 133
                                        source: modelData.thumb
                                    }
                                }
                            }
                        }
                        Repeater {
                            model: mode.photos
                            Tile {
                                id: one
                                required property var modelData
                                label: modelData.label
                                detail: mode.dark === Looks.dark && modelData.id === mode.showing ? "on the desktop now" : modelData.description
                                chosen: modelData.id === mode.choice
                                onPicked: Looks.setScene(mode.dark, modelData.id)
                                Photo { anchors.fill: parent; radius: 4; source: one.modelData.thumb }
                            }
                        }
                    }
                }
            }
        }
    }
}
