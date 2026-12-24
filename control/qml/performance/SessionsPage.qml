pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// every session recorded, and one of them along the time; each chart says which system it was
RowLayout {
    id: page
    readonly property var d: Store.detail
    readonly property var s: d ? d.summary : ({})
    readonly property var lines: d ? d.lines : ({})
    readonly property color tint: Store.tint(s.system)
    spacing: 0

    component Label: Text { color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
    component Tile: Rectangle {
        id: tile
        property string label: ""
        property string value: ""
        property string sub: ""
        width: 158; height: 72; radius: Ui.radius
        color: Ui.sunken; border.width: 1; border.color: Ui.surface
        ColumnLayout {
            anchors.fill: parent; anchors.margins: 10; spacing: 1
            Label { text: tile.label; font.pixelSize: Ui.fontSize - 2 }
            Text { Layout.fillWidth: true; text: tile.value; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 3; font.bold: true; elide: Text.ElideRight }
            Label { Layout.fillWidth: true; text: tile.sub; font.pixelSize: Ui.fontSize - 3; elide: Text.ElideRight }
        }
    }
    component Line: Card {
        id: line
        property string of: ""
        property string unit: ""
        property int decimals: 0
        property real scale_: 1
        property bool percent: false
        visible: (page.lines[of] || []).length > 0
        Layout.alignment: Qt.AlignTop
        headerItems: Badge { text: page.s.system === "linux" ? "Linux " + (page.s.kernel || "") : page.s.os || "Windows"; tint: page.tint }
        Chart {
            Layout.fillWidth: true
            implicitHeight: 150
            series: [{ label: "", color: page.tint, points: (page.lines[line.of] || []).map(p => ({ t: p.t, v: p.v * line.scale_ })) }]
            unit: line.unit; decimals: line.decimals; padL: 62
            fixedMin: line.percent ? 0 : NaN; fixedMax: line.percent ? 100 : NaN
        }
    }

    ListView {
        id: list
        Layout.preferredWidth: 300
        Layout.fillHeight: true
        Layout.margins: 12
        clip: true
        spacing: 6
        model: Store.sessions
        ScrollBar.vertical: ScrollBar {}
        delegate: Rectangle {
            id: row
            required property var modelData
            readonly property bool current: Store.picked === modelData.id
            width: list.width - 10
            height: 74
            radius: Ui.radius
            color: current ? Ui.surface : area.containsMouse ? Ui.faint : Ui.raised
            border.width: 1; border.color: current ? Ui.accent : Ui.surface
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 9; spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    Text { Layout.fillWidth: true; text: row.modelData.game; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize; font.bold: true; elide: Text.ElideRight }
                    Badge { visible: row.modelData.live; text: "recording"; tint: Ui.green }
                    Text { text: Store.n(row.modelData.fps) + " FPS"; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize; font.bold: true }
                }
                Label { text: Store.day(row.modelData.began) + "  ·  " + Store.lasted(row.modelData.seconds) }
                RowLayout {
                    spacing: 5
                    Text { text: Store.systemIcon(row.modelData.system); color: Store.tint(row.modelData.system); font.family: Ui.iconFont; font.pixelSize: Ui.fontSize }
                    Label { Layout.fillWidth: true; text: Store.systemOf(row.modelData); elide: Text.ElideRight }
                }
            }
            MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Store.pick(row.modelData.id) }
        }
    }
    Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Ui.surface }

    ScrollView {
        id: scroll
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: availableWidth
        clip: true
        visible: page.d !== null
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: scroll.availableWidth
            spacing: 12
            Card {
                Layout.margins: 12; Layout.bottomMargin: 0
                title: page.s.game || ""
                subtitle: Store.day(page.s.began) + "  ·  " + Store.lasted(page.s.seconds) + " with the game in front"
                stackBelow: 620
                headerItems: [
                    UiButton {
                        readonly property bool skipped: Store.never.indexOf(page.s.exe) >= 0
                        label: skipped ? "Record this game" : "Stop recording this game"; small: true
                        onClicked: Store.skip(page.s.exe, !skipped)
                    },
                    UiButton {
                        id: gone
                        label: armed ? "Delete it?" : "Delete"; icon: "󰩺"; small: true; danger: true
                        enabledBtn: !(Store.live && Store.live.id === Store.picked)
                        onClicked: { if (armed) Store.remove(Store.picked); armed = !armed }
                        Timer { interval: 4000; running: gone.armed; onTriggered: gone.armed = false }
                    }
                ]
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Badge { text: Store.systemOf(page.s); tint: page.tint }
                    Badge { visible: !!page.s.driver; text: "NVIDIA " + (page.s.driver || ""); tint: Ui.subtext }
                    Badge { visible: !!page.s.proton; text: page.s.proton || ""; tint: Ui.subtext }
                    Badge { visible: !!page.s.width; text: page.s.width + "×" + page.s.height + (page.s.hz ? " @ " + page.s.hz + " Hz" : ""); tint: Ui.subtext }
                    Badge { visible: page.s.hdr !== undefined && page.s.hdr !== null; text: page.s.hdr ? "HDR" : "SDR"; tint: Ui.subtext }
                    Badge { visible: !!page.s.version; text: "game " + (page.s.version || ""); tint: Ui.subtext }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 10
                    Tile { label: "Average"; value: Store.n(page.s.fps, 1) + " FPS"; sub: "with the game in front" }
                    Tile { label: "1% low"; value: Store.n(page.s.low1) + " FPS"; sub: "its slowest hundredth" }
                    Tile { label: "0.1% low"; value: Store.n(page.s.low01) + " FPS"; sub: "its slowest thousandth" }
                    Tile { label: "Hitches"; value: String(page.s.hitches || 0); sub: Store.n(page.s.seconds ? page.s.hitches * 3600 / page.s.seconds : null) + " an hour, over 25 ms" }
                    Tile { label: "Game's processor"; value: Store.n(page.s.cpu, 1) + " cores"; sub: "the whole PC at " + Store.n(page.s.all) + "%" }
                    Tile { label: "Game's memory"; value: Store.gb(page.s.ram); sub: "at most " + Store.gb(page.s.ram_top) }
                    Tile { label: "Graphics card"; value: Store.n(page.s.gpu) + "%"; sub: "full " + Store.n(page.s.gpu_full) + "% of the time" }
                    Tile { label: "Its power"; value: Store.n(page.s.watts) + " W"; sub: Store.n(page.s.mhz) + " MHz, " + Store.n(page.s.temp) + " °C" }
                }
            }
            GridLayout {
                Layout.leftMargin: 12; Layout.rightMargin: 12; Layout.bottomMargin: 12
                columns: width > 820 ? 2 : 1
                columnSpacing: 12; rowSpacing: 12
                uniformCellWidths: true
                Line { of: "fps"; title: "Frames a second"; unit: "FPS" }
                Line { of: "worst"; title: "Longest frame"; subtitle: ""; unit: "ms" }
                Line { of: "cpu"; title: "Processor, the game"; unit: "cores"; decimals: 1 }
                Line { of: "all"; title: "Processor, the whole PC"; unit: "%"; percent: true }
                Line { of: "ram"; title: "Memory, the game"; unit: "GB"; decimals: 1; scale_: 1 / 1024 }
                Line { of: "vram"; title: "Video memory, the whole PC"; unit: "GB"; decimals: 1; scale_: 1 / 1024 }
                Line { of: "gpu"; title: "Graphics card"; unit: "%"; percent: true }
                Line { of: "mhz"; title: "Its clock"; unit: "MHz" }
                Line { of: "watts"; title: "Its power"; unit: "W" }
                Line { of: "temp"; title: "Its temperature"; unit: "°C" }
            }
        }
    }
    Item {
        Layout.fillWidth: true; Layout.fillHeight: true
        visible: page.d === null
        Label { anchors.centerIn: parent; text: !Store.loaded || Store.picked ? "reading…" : "No game recorded yet: play one and it shows up here within two minutes." }
    }
}
