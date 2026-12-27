pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Machine
import BArch.Ui

// the lights of the keyboard, the mouse, the board (and what hangs on it), the fan hub, the graphics card and the
// memory: in a tone of the theme (and following it) or a color
ColumnLayout {
    id: page
    property string title: ""
    readonly property var tones: ["accent", "green", "yellow", "red", "text", "subtext", "overlay", "surface"]
    readonly property bool custom: Lights.color.startsWith("#")
    // colors that stay the same whatever the theme, by hue, then the whites and black
    readonly property var ready: [
        { name: "Red", hex: "#ff0000" }, { name: "Orange", hex: "#ff6a00" }, { name: "Amber", hex: "#ffa500" },
        { name: "Yellow", hex: "#ffe600" }, { name: "Lime", hex: "#a6ff00" }, { name: "Green", hex: "#00ff00" },
        { name: "Mint", hex: "#00ff95" }, { name: "Turquoise", hex: "#00e5cc" }, { name: "Cyan", hex: "#00ffff" },
        { name: "Sky blue", hex: "#00a2ff" }, { name: "Blue", hex: "#0000ff" }, { name: "Indigo", hex: "#5500ff" },
        { name: "Purple", hex: "#9d00ff" }, { name: "Magenta", hex: "#ff00ff" }, { name: "Pink", hex: "#ff4fb0" },
        { name: "Warm white", hex: "#ffd9a8" }, { name: "White", hex: "#ffffff" }, { name: "Black", hex: "#000000", tip: "Black: the lights go dark" }
    ]
    readonly property var effects: [
        { id: "static", label: "Static", hint: "every device in the color" },
        { id: "rainbow", label: "Rainbow", hint: "the board, the fan hub, the graphics card and the memory run it themselves (nothing for this PC to do); the mouse holds the color. The keyboard has its own: press Fn + F1 on it when it comes from a color" }
    ]
    spacing: 0

    component Swatch: Rectangle {
        id: swatch
        property color tint
        property string value: ""          // what rgb.json gets: a tone's name or #rrggbb
        property string tip: ""
        readonly property bool current: Lights.color === value
        implicitWidth: 28; implicitHeight: 28; radius: 14
        color: tint
        border.width: current ? 3 : 1
        border.color: current ? Ui.text : Ui.surface
        MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Lights.setColor(swatch.value) }
        Tip { text: swatch.tip; when: over.containsMouse }
    }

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
                Layout.margins: 12; Layout.bottomMargin: 0
                title: "Control"
                subtitle: "nothing is written to the devices' memory: unplugged or powered off, they forget it"
                Line {
                    label: "Control the lights"
                    hint: "Off, the mouse shows its own profile again; the keyboard keeps the last color until unplugged or its own lighting keys (Fn) are used, and the board, fans, graphics card and memory until the PC is powered off. On, the mouse's side buttons do what Keys and buttons says: nothing, until bound; its wheel click and DPI button do so once bound."
                    UiSwitch { checked: Lights.control; onToggled: v => Lights.setControl(v) }
                }
                RowLayout {
                    visible: Lights.control
                    spacing: 8
                    Rectangle { implicitWidth: 8; implicitHeight: 8; radius: 4; color: Lights.running ? Ui.green : Ui.red }
                    Text {
                        text: Lights.running ? "running, with this window closed too, and at every logon" : "the lights service is not running"
                        color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1
                    }
                    UiButton { visible: !Lights.running; label: "Start"; small: true; onClicked: Lights.startService() }
                }
            }
            Card {
                Layout.margins: 12; Layout.topMargin: 0
                title: "Color"
                subtitle: page.custom ? (page.ready.filter(c => c.hex === Lights.color)[0] || { name: "a color of your own" }).name : "the theme's " + Lights.color + ", and follows it"
                enabled: Lights.control
                opacity: enabled ? 1 : 0.45
                Line {
                    label: "Lights"
                    UiSwitch { checked: Lights.on; onToggled: v => Lights.setOn(v) }
                }
                Line {
                    label: "Effect"
                    hint: (page.effects.filter(e => e.id === Lights.effect)[0] || { hint: "" }).hint
                    Repeater {
                        model: page.effects
                        UiButton {
                            required property var modelData
                            label: modelData.label
                            primary: Lights.effect === modelData.id
                            onClicked: Lights.setEffect(modelData.id)
                        }
                    }
                }
                Line {
                    visible: Lights.effect === "rainbow"
                    label: "Speed"
                    hint: "1 is the slowest"
                    UiSlider { implicitWidth: 220; from: 1; to: 5; step: 1; value: Lights.speed; onMoved: v => Lights.setSpeed(v) }
                    Text { Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight; text: Lights.speed; color: Ui.subtext; font.family: Ui.monoFont; font.pixelSize: Ui.fontSize - 1 }
                }
                Line {
                    label: "Brightness"
                    UiSlider { implicitWidth: 220; from: 0; to: 100; step: 1; value: Lights.brightness; onMoved: v => Lights.setBrightness(v) }
                    Text { Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight; text: Lights.brightness + " %"; color: Ui.subtext; font.family: Ui.monoFont; font.pixelSize: Ui.fontSize - 1 }
                }
                Line {
                    label: "Keyboard and mouse"
                    hint: "their own brightness: the same tone, as bright as they go at 100 %, however dim the color"
                    UiSlider { implicitWidth: 220; from: 0; to: 100; step: 1; value: Lights.peripherals; onMoved: v => Lights.setPeripherals(v) }
                    Text { Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight; text: Lights.peripherals + " %"; color: Ui.subtext; font.family: Ui.monoFont; font.pixelSize: Ui.fontSize - 1 }
                }
                Line {
                    label: "Tone of the theme"
                    Repeater {
                        model: page.tones
                        Swatch {
                            required property string modelData
                            tint: Ui[modelData]
                            value: modelData
                            tip: modelData
                        }
                    }
                }
                Line {
                    label: "Ready colors"
                    hint: "the same whatever the theme"
                    GridLayout {
                        columns: 9
                        rowSpacing: 8; columnSpacing: 8
                        Repeater {
                            model: page.ready
                            Swatch {
                                required property var modelData
                                tint: modelData.hex
                                value: modelData.hex
                                tip: modelData.tip || modelData.name
                            }
                        }
                    }
                }
                Line {
                    label: "Color of your own"
                    ColorButton {
                        alpha: false
                        value: page.custom ? "#ff" + Lights.color.slice(1) : "#ff" + String(Ui.accent).slice(-6)
                        onPreviewed: q => Lights.setColor("#" + q.slice(-6))
                        onPicked: q => Lights.setColor("#" + q.slice(-6))
                    }
                }
            }
        }
    }
}
