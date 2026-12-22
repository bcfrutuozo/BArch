pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import BArch.Machine
import BArch.Ui

// the board's own screen (BoardScreen, screenmodel.h): what it shows is drafted and drawn here, and only goes to the
// screen with Send; barch-lightsd keeps it fed (CPU, GPU and RAM use once a second, the time every minute)
ColumnLayout {
    id: page
    property string title: ""
    readonly property var d: BoardScreen.draft
    readonly property var modes: [
        { id: "monitor", label: "Monitoring", hint: "temperatures, fans and voltages the board reads itself; CPU, GPU and RAM use from this PC" },
        { id: "clock", label: "Clock", hint: "one of its own clocks, set from this PC's time" },
        { id: "animation", label: "Animation", hint: "one of its own animations" },
        { id: "media", label: "Video or image", hint: "one of yours, converted to what the screen plays" },
        { id: "off", label: "Off", hint: "the screen dark" }
    ]
    readonly property var groups: ["Temperatures", "Fans", "Other", "From this PC"]
    spacing: 0

    component Line: RowLayout {
        id: line
        property string label: ""
        property string hint: ""
        default property alias content: slot.data
        Layout.fillWidth: true
        spacing: 14
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 1
            Text { Layout.fillWidth: true; text: line.label; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize }
            Text { Layout.fillWidth: true; visible: text !== ""; text: line.hint; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2; wrapMode: Text.Wrap }
        }
        RowLayout { id: slot; spacing: 8 }
    }
    // a choice among pictures: the screen's own clocks and animations
    component Pick: Rectangle {
        id: pick
        property url source
        property bool chosen: false
        signal picked()
        implicitWidth: 92; implicitHeight: 199
        radius: 6
        color: Ui.sunken
        border.width: chosen ? 2 : 1
        border.color: chosen ? Ui.accent : hover.hovered ? Ui.overlay : Ui.surface
        AnimatedImage {
            anchors.fill: parent; anchors.margins: 4
            source: pick.source
            fillMode: Image.PreserveAspectFit
            playing: hover.hovered || pick.chosen
            asynchronous: true
        }
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: pick.picked() }
    }

    Text {
        Layout.fillWidth: true
        Layout.margins: 16; Layout.bottomMargin: 4
        text: page.title; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 0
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
                    Layout.margins: 12; Layout.bottomMargin: 0
                    title: "What it shows"
                    subtitle: (page.modes.filter(m => m.id === page.d.mode)[0] || { hint: "" }).hint
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: page.modes
                            UiButton {
                                required property var modelData
                                label: modelData.label
                                primary: page.d.mode === modelData.id
                                enabledBtn: modelData.id !== "media" || BoardScreen.draft.upload !== ""
                                tooltip: modelData.id === "media" && BoardScreen.draft.upload === "" ? "prepare a video or image below first" : ""
                                onClicked: BoardScreen.set("mode", modelData.id)
                            }
                        }
                    }
                    Line {
                        label: "Brightness"
                        UiSlider { implicitWidth: page.width < 760 ? 110 : 220; from: 0; to: 100; step: 5; value: page.d.brightness; onMoved: v => BoardScreen.set("brightness", v) }
                        Text { Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight; text: page.d.brightness + " %"; color: Ui.subtext; font.family: Ui.monoFont; font.pixelSize: Ui.fontSize - 1 }
                    }
                }

                Card {
                    visible: page.d.mode === "monitor"
                    Layout.margins: 12; Layout.topMargin: 0; Layout.bottomMargin: 0
                    title: "Monitoring"
                    subtitle: "six per page, up to five pages, which the screen turns by itself; the order is the order picked"
                    Line {
                        label: "Style"
                        Repeater {
                            model: 3
                            UiButton {
                                required property int index
                                label: String(index + 1)
                                small: true
                                primary: page.d.style === index + 1
                                onClicked: BoardScreen.set("style", index + 1)
                            }
                        }
                    }
                    Repeater {
                        model: page.groups
                        ColumnLayout {
                            id: group
                            required property string modelData
                            Layout.fillWidth: true
                            spacing: 4
                            Text { text: group.modelData; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2; font.bold: true }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: BoardScreen.items.filter(i => i.group === group.modelData)
                                    Rectangle {
                                        id: chip
                                        required property var modelData
                                        readonly property int order: page.d.items.indexOf(modelData.id)
                                        implicitWidth: chipRow.implicitWidth + 20; implicitHeight: 28
                                        radius: 14
                                        color: order >= 0 ? Qt.rgba(Ui.accent.r, Ui.accent.g, Ui.accent.b, 0.18) : chipHover.hovered ? Ui.faint : "transparent"
                                        border.width: 1
                                        border.color: order >= 0 ? Ui.accent : Ui.surface
                                        Row {
                                            id: chipRow
                                            anchors.centerIn: parent
                                            spacing: 6
                                            Text {
                                                visible: chip.order >= 0
                                                text: chip.order + 1
                                                color: Ui.accent; font.family: Ui.monoFont; font.pixelSize: Ui.fontSize - 2; font.bold: true
                                            }
                                            Text { text: chip.modelData.label; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
                                        }
                                        HoverHandler { id: chipHover; cursorShape: Qt.PointingHandCursor }
                                        TapHandler { onTapped: BoardScreen.toggleItem(chip.modelData.id) }
                                    }
                                }
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "The fans, temperatures and voltages show what the board's headers and sensors read: one with nothing plugged in shows 0."
                        color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2; wrapMode: Text.Wrap
                    }
                }

                Card {
                    visible: page.d.mode === "clock"
                    Layout.margins: 12; Layout.topMargin: 0; Layout.bottomMargin: 0
                    title: "Clock"
                    Line {
                        label: "24 hours"
                        UiSwitch { checked: page.d.hours24; onToggled: v => BoardScreen.set("hours24", v) }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: BoardScreen.clocks
                            Pick {
                                required property var modelData
                                required property int index
                                source: modelData
                                chosen: page.d.clock === index
                                onPicked: BoardScreen.set("clock", index)
                            }
                        }
                    }
                }

                Card {
                    visible: page.d.mode === "animation"
                    Layout.margins: 12; Layout.topMargin: 0; Layout.bottomMargin: 0
                    title: "Animation"
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: BoardScreen.animations
                            Pick {
                                required property var modelData
                                required property int index
                                source: modelData
                                chosen: page.d.animation === index
                                onPicked: BoardScreen.set("animation", index)
                            }
                        }
                    }
                }

                Card {
                    Layout.margins: 12; Layout.topMargin: 0
                    title: "Video or image of yours"
                    subtitle: BoardScreen.ffmpeg ? "cut to fill the screen (400 × 864, portrait), up to a minute; an image becomes ten seconds of itself. Written to the screen's storage once, when sent, never again at start"
                                                 : "needs ffmpeg, which is not installed (winget install Gyan.FFmpeg)"
                    RowLayout {
                        spacing: 10
                        UiButton {
                            label: BoardScreen.converting !== "" ? "Converting " + BoardScreen.converting + "…" : "Choose a file…"
                            icon: "󰈫"
                            enabledBtn: BoardScreen.ffmpeg && BoardScreen.converting === ""
                            onClicked: dialog.open()
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: BoardScreen.error !== ""
                            text: BoardScreen.error
                            color: Ui.red; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; wrapMode: Text.Wrap
                        }
                    }
                    FileDialog {
                        id: dialog
                        title: "A video or image for the board's screen"
                        nameFilters: ["Videos and images (*.mp4 *.mov *.mkv *.webm *.avi *.gif *.png *.jpg *.jpeg *.bmp *.webp)"]
                        onAccepted: BoardScreen.prepare(selectedFile)
                    }
                }
            }
        }

        // the screen as it will look, and Send
        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Ui.surface }
        ColumnLayout {
            Layout.preferredWidth: preview.implicitWidth + 40
            Layout.fillHeight: true
            Layout.margins: 16
            spacing: 10
            Text { text: "Preview"; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize; font.bold: true }
            Rectangle {
                id: preview
                // narrower with the window (tiled beside others), so the choices keep their room
                implicitWidth: Math.max(150, Math.min(300, page.width - 560))
                Layout.preferredWidth: implicitWidth; Layout.preferredHeight: implicitWidth * 2.16
                Layout.alignment: Qt.AlignHCenter
                radius: 10
                color: "black"
                border.width: 2
                border.color: Ui.surface
                clip: true
                Item {
                    anchors.fill: parent; anchors.margins: 2
                    opacity: page.d.mode === "monitor" ? 1 : 0.2 + 0.8 * page.d.brightness / 100
                    Image {
                        anchors.fill: parent
                        visible: page.d.mode === "monitor"
                        source: BoardScreen.picture
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                    }
                    AnimatedImage {
                        anchors.fill: parent
                        visible: page.d.mode === "clock" || page.d.mode === "animation"
                        source: page.d.mode === "clock" ? BoardScreen.clocks[page.d.clock] : page.d.mode === "animation" ? BoardScreen.animations[page.d.animation] : ""
                        fillMode: Image.PreserveAspectFit
                        playing: visible
                    }
                    Image {
                        anchors.fill: parent
                        visible: page.d.mode === "media"
                        source: BoardScreen.video
                        fillMode: Image.PreserveAspectFit
                        cache: false
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: BoardScreen.previews === "" && page.d.mode !== "off" && page.d.mode !== "media"
                    width: parent.width - 40
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: "MSI's preview pictures are not in ~/.local/share/barch/dashboard-previews"
                    color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1
                }
            }
            RowLayout {
                visible: page.d.mode === "monitor" && BoardScreen.pages > 1
                Layout.alignment: Qt.AlignHCenter
                spacing: 8
                UiButton { label: "‹"; small: true; enabledBtn: BoardScreen.page > 0; onClicked: BoardScreen.page = BoardScreen.page - 1 }
                Text { text: "page " + (BoardScreen.page + 1) + " of " + BoardScreen.pages; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
                UiButton { label: "›"; small: true; enabledBtn: BoardScreen.page < BoardScreen.pages - 1; onClicked: BoardScreen.page = BoardScreen.page + 1 }
            }
            Text {
                Layout.fillWidth: true
                text: page.d.mode === "monitor" ? "Sample values; on the screen they are live." : page.d.mode === "media" ? "The first frame of the converted file." : ""
                visible: text !== ""
                color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2; wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
            }
            Item { Layout.fillHeight: true }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    text: !BoardScreen.pending ? "This is what the screen shows."
                        : BoardScreen.draft.uploadHash !== BoardScreen.shown.uploadHash && page.d.mode === "media" ? "Not sent yet; the file goes to the screen's storage once."
                        : "Not sent yet."
                    color: BoardScreen.pending ? Ui.yellow : Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; wrapMode: Text.Wrap
                }
                UiButton { visible: BoardScreen.pending; label: "Discard"; onClicked: BoardScreen.discard() }
                UiButton { label: "Send to the screen"; primary: true; enabledBtn: BoardScreen.pending && BoardScreen.converting === ""; onClicked: BoardScreen.send() }
            }
        }
    }
}
