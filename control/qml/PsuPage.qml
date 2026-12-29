pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Machine
import BArch.Ui

// the power supply over USB: power, rails, temperature and the current of every wire of the two
// 12V-2x6 connectors. Read only.
ColumnLayout {
    id: page
    property string title: ""
    readonly property var s: Psu.snap
    readonly property bool has: s.model !== undefined
    readonly property var problems: s.problems || []
    readonly property var h: Psu.history
    spacing: 0

    // read only while the page is on the screen
    Binding { target: Psu; property: "active"; restoreMode: Binding.RestoreNone; value: page.Window.visibility !== Window.Minimized && page.Window.visibility !== Window.Hidden }
    Component.onDestruction: Psu.active = false

    function n(v, digits, unit) { return v === undefined || v === null ? "—" : v.toFixed(digits) + " " + unit }
    function wireTint(a) { return a >= s.pinRating ? Ui.red : a >= s.pinRating * 0.85 ? Ui.yellow : Ui.accent }
    function line(key) { return h.filter(p => p[key] !== undefined && p[key] !== null).map(p => ({ t: p.t, v: p[key] })) }
    readonly property list<color> wireColors: [Ui.accent, Ui.green, Ui.yellow, Ui.red, Ui.text, Ui.overlay]

    component Tile: Rectangle {
        id: tile
        property string label: ""
        property string value: ""
        property string sub: ""
        property color tint: Ui.text
        width: 180; height: 72; radius: Ui.radius
        color: Ui.sunken; border.width: 1; border.color: Ui.surface
        ColumnLayout {
            anchors.fill: parent; anchors.margins: 10; spacing: 1
            Text { text: tile.label; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
            Text { Layout.fillWidth: true; text: tile.value; color: tile.tint; font.family: Ui.font; font.pixelSize: Ui.fontSize + 3; font.bold: true; elide: Text.ElideRight }
            Text { Layout.fillWidth: true; text: tile.sub; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 3; elide: Text.ElideRight }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 16; Layout.bottomMargin: 4
        spacing: 8
        Text { Layout.fillWidth: true; text: page.title; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true }
        Text {
            text: Psu.error ? Psu.error : !page.has ? "reading…" : page.s.model
            color: Psu.error ? Ui.red : Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1
        }
        UiButton { label: "Reset peaks"; icon: "󰑓"; small: true; onClicked: Psu.resetPeaks() }
    }

    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: availableWidth
        clip: true
        visible: page.has
        opacity: Psu.error ? 0.5 : 1            // what is shown is the last reading that worked
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: parent.width
            spacing: 12

            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 12; Layout.rightMargin: 12; Layout.topMargin: 12
                visible: page.problems.length > 0
                implicitHeight: list.implicitHeight + 20
                radius: Ui.cardRadius
                color: Qt.rgba(Ui.red.r, Ui.red.g, Ui.red.b, 0.14)
                border.width: 1; border.color: Ui.red
                ColumnLayout {
                    id: list
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 10 }
                    Repeater {
                        model: page.problems
                        Text { required property var modelData; Layout.fillWidth: true; text: modelData; color: Ui.red; font.family: Ui.font; font.pixelSize: Ui.fontSize; font.bold: true; wrapMode: Text.Wrap }
                    }
                }
            }

            Card {
                Layout.margins: 12; Layout.bottomMargin: 0
                title: "At a glance"
                subtitle: "one reading per second, read only"
                Flow {
                    Layout.fillWidth: true
                    spacing: 10
                    Tile { label: "Output"; value: page.n(page.s.outW, 0, "W"); sub: "peak " + page.n(Psu.peaks.outW, 0, "W") }
                    Tile { label: "From the wall"; value: page.n(page.s.inW, 0, "W"); sub: "output ÷ efficiency" }
                    Tile { label: "Efficiency"; value: page.n(page.s.eff, 1, "%"); tint: Ui.green }
                    Tile { label: "Temperature"; value: page.n(page.s.temp, 0, "°C"); sub: "peak " + page.n(Psu.peaks.temp, 0, "°C"); tint: page.s.temp >= page.s.hotC ? Ui.red : Ui.text }
                    Tile { label: "Fan"; value: page.s.fan ? page.s.fan + " rpm" : "stopped" }
                    Repeater {
                        model: page.s.rails || []
                        Tile { required property var modelData; label: modelData.name + " rail"; value: page.n(modelData.volts, 2, "V"); sub: page.n(modelData.amps, 1, "A") + "  ·  " + page.n(modelData.volts * modelData.amps, 0, "W") }
                    }
                }
            }

            GridLayout {
                Layout.leftMargin: 12; Layout.rightMargin: 12; Layout.bottomMargin: 12
                columns: width > 900 ? 2 : 1
                columnSpacing: 12; rowSpacing: 12
                uniformCellWidths: true

                Repeater {
                    model: page.s.connectors || []
                    Card {
                        id: con
                        required property var modelData
                        Layout.fillHeight: true
                        title: "12V-2x6 connector " + modelData.n
                        subtitle: !modelData.inUse ? "no current"
                                  : page.n(modelData.watts, 0, "W") + "  ·  spread " + page.n(modelData.spread, 2, "A") + " (hottest: wire " + modelData.hot + ")"
                        headerItems: Badge {
                            visible: con.modelData.safeguard !== undefined && con.modelData.safeguard !== null
                            text: con.modelData.safeguard ? "Safeguard+ alert" : "Safeguard+ ok"
                            tint: con.modelData.safeguard ? Ui.red : Ui.green
                        }
                        Repeater {
                            model: con.modelData.inUse ? con.modelData.pins : []
                            RowLayout {
                                id: wire
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                spacing: 10
                                Text { Layout.preferredWidth: 46; text: "wire " + (wire.index + 1); color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: 8; radius: 4
                                    color: Ui.sunken
                                    Rectangle {
                                        height: parent.height; radius: 4
                                        width: parent.width * Math.min(1, wire.modelData / page.s.pinAlarm)
                                        color: page.wireTint(wire.modelData)
                                    }
                                    // the contact's rating
                                    Rectangle { x: parent.width * page.s.pinRating / page.s.pinAlarm; y: -3; width: 1; height: parent.height + 6; color: Ui.red; opacity: 0.7 }
                                }
                                Text { Layout.preferredWidth: 58; horizontalAlignment: Text.AlignRight; text: page.n(wire.modelData, 2, "A"); color: page.wireTint(wire.modelData); font.family: Ui.monoFont; font.pixelSize: Ui.fontSize - 1 }
                            }
                        }
                        Text {
                            visible: con.modelData.inUse
                            text: "rated " + page.n(page.s.pinRating, 1, "A") + " per wire  ·  peak " + page.n(Psu.peaks.wire, 2, "A") + ", spread " + page.n(Psu.peaks.spread, 2, "A")
                            color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2
                        }
                    }
                }
                Card {
                    Layout.fillHeight: true
                    title: "Power"
                    subtitle: "the last ten minutes: output, and from the wall"
                    Chart {
                        Layout.fillWidth: true
                        series: [{ label: "out", color: Ui.parts.power, points: page.line("out") }, { label: "wall", color: Ui.subtext, points: page.line("in") }]
                        unit: "W"; decimals: 0; padL: 56
                    }
                }
                Card {
                    Layout.fillHeight: true
                    title: "Wires"
                    subtitle: "current of each wire of the connector in use"
                    Chart {
                        Layout.fillWidth: true
                        series: [0, 1, 2, 3, 4, 5].map(i => ({ label: String(i + 1), color: page.wireColors[i],
                                    points: page.h.filter(p => p.pins.length === 6).map(p => ({ t: p.t, v: p.pins[i] })) }))
                        unit: "A"; decimals: 2; padL: 56
                    }
                }
                Card {
                    Layout.fillHeight: true
                    visible: !!page.s.config
                    readonly property var g: page.s.config || ({})
                    id: guard
                    title: "Safeguard+"
                    subtitle: "the PSU's own protection of the 12V-2x6 wires, as it is set"
                    Text {
                        text: guard.g.enabled ? "On" : "Off"
                        color: guard.g.enabled ? Ui.green : Ui.red; font.family: Ui.font; font.pixelSize: Ui.fontSize + 1; font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true; wrapMode: Text.Wrap
                        text: "A wire over " + page.n(guard.g.wireA, 1, "A") + " for " + guard.g.wireS + " s, or " + page.n(guard.g.unevenA, 1, "A")
                              + " between wires for " + guard.g.unevenS + " s; cuts the power after " + guard.g.cutoffS + " s."
                        color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1
                    }
                }
                Card {
                    Layout.fillHeight: true
                    title: "Temperature"
                    subtitle: "the last ten minutes"
                    Chart { Layout.fillWidth: true; series: [{ label: "", color: Ui.parts.power, points: page.line("temp") }]; unit: "°C"; decimals: 0; padL: 56 }
                }
            }
        }
    }
    Item { Layout.fillHeight: true; visible: !page.has }
}
