pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import BArch.Machine
import BArch.Ui

// the wallpapers: for each mode, all of its photos in turn or the one that stays; a click puts it on the desktop and the
// lock screen (Looks, lookmodel.h). The user's own are added with the last tile, or dropped on a mode's card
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
    // a small button over a picture
    component Over: Rectangle {
        id: over
        property string glyph: ""
        property string hint: ""
        property bool hot: false
        signal clicked()
        width: hot ? hotText.implicitWidth + 16 : 26; height: 26; radius: 13
        color: hot ? Ui.red : Qt.rgba(0, 0, 0, overMouse.containsMouse ? 0.85 : 0.6)
        Text {
            id: hotText
            anchors.centerIn: parent
            text: over.hot ? "Remove?" : over.glyph
            color: over.hot ? Ui.crust : "white"
            font.family: over.hot ? Ui.font : Ui.iconFont; font.pixelSize: over.hot ? Ui.fontSize - 2 : Ui.fontSize + 1; font.bold: over.hot
        }
        MouseArea { id: overMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: over.clicked() }
        Tip { when: overMouse.containsMouse; text: over.hint }
    }
    component Tile: Rectangle {
        id: tile
        property string label: ""
        property string detail: ""
        property bool chosen: false
        readonly property bool hovered: hover.hovered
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
    Text {
        Layout.fillWidth: true
        Layout.leftMargin: 16; Layout.rightMargin: 16
        visible: text !== ""
        text: Looks.busy ? "preparing the photos…" : Looks.problem
        color: Looks.busy ? Ui.subtext : Ui.red; font.family: Ui.font; font.pixelSize: Ui.fontSize; wrapMode: Text.Wrap
    }
    FileDialog {
        id: dialog
        property bool dark: true
        title: dark ? "Photos for the night" : "Photos for the day"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Pictures (*.jpg *.jpeg *.png *.webp *.avif *.tif *.tiff *.bmp)"]
        onAccepted: Looks.addPhotos(dark, selectedFiles)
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
                    readonly property var turning: photos.filter(s => s.turn)
                    readonly property string choice: dark ? Looks.night : Looks.day
                    readonly property string showing: { page.tick; mode.choice; return Looks.showing(dark) }
                    Layout.margins: 12
                    border.color: drop.containsDrag ? Ui.accent : Ui.surface
                    title: dark ? "Night" : "Day"
                    subtitle: photos.length === 0 ? "preparing the photos…"
                            : (dark === Looks.dark ? "in use now" : "from the next change of mode") + "; on the desktop and the lock screen"
                    DropArea {
                        id: drop
                        parent: mode
                        anchors.fill: parent
                        keys: ["text/uri-list"]
                        onDropped: d => { Looks.addPhotos(mode.dark, d.urls); d.accept(Qt.CopyAction) }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 12
                        visible: mode.photos.length > 0
                        Tile {
                            label: mode.turning.length === mode.photos.length ? "All of them in turn" : mode.turning.length + " of them in turn"
                            detail: "a new one every half hour"
                            chosen: mode.choice === "rotate"
                            onPicked: Looks.setScene(mode.dark, "rotate")
                            Row {
                                anchors.fill: parent
                                spacing: 2
                                Repeater {
                                    id: strips
                                    model: mode.turning.slice(0, 8)
                                    Photo {
                                        required property var modelData
                                        width: (236 - 2 * (strips.count - 1)) / strips.count; height: 133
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
                                Photo { anchors.fill: parent; radius: 4; source: one.modelData.thumb; opacity: one.modelData.turn || one.chosen ? 1 : 0.45 }
                                Row {
                                    anchors { right: parent.right; top: parent.top; margins: 6 }
                                    spacing: 6
                                    layoutDirection: Qt.RightToLeft
                                    Over {
                                        visible: one.hovered || !one.modelData.turn
                                        glyph: one.modelData.turn ? "\u{F0456}" : "\u{F0457}"
                                        hint: one.modelData.turn ? "Takes turns with the others: click to take it out of the rotation" : "Out of the rotation: click to put it back"
                                        onClicked: Looks.setTurn(one.modelData.id, !one.modelData.turn)
                                    }
                                    Over {
                                        id: bin
                                        visible: one.modelData.mine && (one.hovered || hot)
                                        glyph: "\u{F0A7A}"
                                        hint: hot ? "" : "Remove it from here"
                                        onClicked: { if (hot) Looks.removePhoto(one.modelData.id); hot = !hot }
                                        Timer { running: bin.hot; interval: 3000; onTriggered: bin.hot = false }
                                    }
                                }
                            }
                        }
                        Tile {
                            label: "Add photos…"
                            detail: "or drop them here"
                            opacity: Looks.busy ? 0.5 : 1
                            onPicked: if (!Looks.busy) { dialog.dark = mode.dark; dialog.open() }
                            Rectangle {
                                anchors.fill: parent
                                radius: 4; color: Ui.sunken
                                Text { anchors.centerIn: parent; text: "\u{F0415}"; color: Ui.subtext; font.family: Ui.iconFont; font.pixelSize: 34 }
                            }
                        }
                    }
                }
            }
        }
    }
}
