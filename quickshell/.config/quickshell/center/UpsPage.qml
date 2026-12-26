pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Quickshell.Io

// the UPS (agent/ups.py, barch-ups.service): what it says now (~/.local/state/barch/ups.json), every power cut it kept
// (ups-cuts.json), the month its battery was put in, and the ups.* metrics barch-events keeps
Item {
    id: page
    // Windows (BArch Control, House): barch-reportd runs agent/ups.py and the collector keeps the metrics
    readonly property bool windows: Qt.platform.os === "windows"
    readonly property string service: windows ? "barch-reportd" : "barch-ups.service"
    property string range: "24h"
    readonly property var ranges: ["1h", "6h", "24h", "7d", "30d"]

    property var last: ({})
    property var cuts: []             // newest first
    property real now: Date.now()
    readonly property bool stale: last.ok === true && now / 1000 - last.at > 45
    readonly property bool answers: last.ok === true && !stale
    readonly property bool cutNow: answers && last.on_battery === true
    // two 12 V lead batteries in series are empty near 10.5 V each. The charge is only an estimate, and on mains the
    // voltage is the charger's: how low it fell in a real cut is what tells a worn battery
    readonly property real emptyV: 21
    readonly property var lastCut: cuts.length ? cuts[0] : null
    readonly property bool sank: lastCut !== null && !!lastCut.end && typeof lastCut.min_v === "number" && lastCut.min_v < emptyV

    function n(v, unit, d) { return v === null || v === undefined ? "—" : Number(v).toFixed(d || 0) + (unit || "") }
    function lasted(s) {
        s = Math.max(0, Math.round(s))
        return s < 60 ? s + " s" : s < 3600 ? Math.floor(s / 60) + " min " + s % 60 + " s" : Math.floor(s / 3600) + " h " + Math.floor(s % 3600 / 60) + " min"
    }
    function age(m) {
        if (typeof m !== "number") return "—"
        const y = Math.floor(m / 12), r = m % 12
        return [y ? y + (y === 1 ? " year" : " years") : "", r || !y ? r + (r === 1 ? " month" : " months") : ""].filter(x => x).join(" ")
    }
    readonly property var warnings: {
        const w = []
        if (!answers) return w
        if (last.replace) w.push("The UPS asks for a new battery.")
        if (last.low) w.push("The charge is ending: save your work and shut down.")
        if (last.overload) w.push("Overload: unplug something from it.")
        if (last.alarm) w.push(last.alarm)
        if (sank) w.push("In the last power cut the battery fell to " + n(lastCut.min_v, " V", 1) + " in " + lasted(lastCut.end - lastCut.start)
                         + " (empty is about " + emptyV + " V): it may not hold this load.")
        return w
    }

    FileView {
        id: file
        path: Store.state + "/ups.json"
        printErrors: false
        watchChanges: true
        onFileChanged: reload()
        onLoaded: {
            const d = Store.json(text(), null)
            if (d) { page.last = d; page.now = Date.now() }
        }
    }
    FileView {
        id: cutsFile
        path: Store.state + "/ups-cuts.json"
        printErrors: false
        watchChanges: true
        onFileChanged: reload()
        onLoaded: page.cuts = Store.json(text(), []).slice().reverse()
    }
    // the reload: files born after the page
    Timer { interval: 10000; running: Store.active; repeat: true; onTriggered: { page.now = Date.now(); file.reload(); cutsFile.reload() } }

    function setBattery(month) {
        Store.run([Store.barch, "--json", "ups", "battery", month], (out, err, code) => {
            Store.say(code === 0 ? "battery since " + month : "battery: " + (err.trim() || "failed"), code !== 0)
        })
    }

    component Tile: Rectangle {
        id: tile
        property string label: ""
        property string value: ""
        property string sub: ""
        property real fraction: -1
        property color tint: Ui.text
        width: 196; height: 80; radius: Ui.radius
        color: Ui.sunken; border.width: 1; border.color: Ui.surface
        ColumnLayout {
            anchors.fill: parent; anchors.margins: 10; spacing: 1
            Text { text: tile.label; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
            Text { Layout.fillWidth: true; text: tile.value; color: tile.tint; font.family: Ui.font; font.pixelSize: Ui.fontSize + 3; font.bold: true; elide: Text.ElideRight }
            Text { Layout.fillWidth: true; text: tile.sub; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 3; elide: Text.ElideRight }
            Rectangle {
                Layout.fillWidth: true; Layout.topMargin: 3
                visible: tile.fraction >= 0
                implicitHeight: 4; radius: 2; color: Ui.surface
                Rectangle { width: parent.width * Math.max(0, Math.min(1, tile.fraction)); height: parent.height; radius: 2; color: tile.tint === Ui.text ? Ui.accent : tile.tint }
            }
        }
    }
    component Cell: Text {
        color: Ui.text
        font.family: Ui.font
        font.pixelSize: Ui.fontSize - 1
        elide: Text.ElideRight
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: parent.width
            spacing: 12

            Card {
                Layout.margins: 12; Layout.bottomMargin: 0
                title: page.last.model || "UPS"
                subtitle: page.answers ? (page.cutNow ? "Power cut: on battery" : page.last.charging ? "On mains, charging" : "On mains")
                        : page.stale ? "No reading for a while (" + page.service + ")" : (page.last.error || "Never read on this machine (" + page.service + ")")
                headerItems: [
                    UiButton { visible: !page.windows; icon: "󰌱"; label: "Journal"; small: true; onClicked: Store.showJournal("user", "barch-ups.service") }
                ]
                Repeater {
                    model: page.warnings
                    Text {
                        required property var modelData
                        Layout.fillWidth: true
                        text: modelData
                        color: Ui.red
                        wrapMode: Text.Wrap
                        font.family: Ui.font; font.pixelSize: Ui.fontSize
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    visible: page.answers
                    spacing: 10
                    Tile {
                        label: "Charge"
                        value: page.n(page.last.charge, " %")
                        sub: "estimated by the driver"
                        fraction: (page.last.charge || 0) / 100
                        tint: page.last.low ? Ui.red : page.cutNow ? Ui.yellow : Ui.text
                    }
                    Tile {
                        label: "Battery"
                        value: page.n(page.last.battery_v, " V", 1)
                        sub: page.cutNow ? "empty at about " + page.emptyV + " V" : "on mains: the charger's voltage"
                        tint: page.cutNow && page.last.battery_v < page.emptyV ? Ui.red : Ui.text
                    }
                    Tile {
                        label: "Load"
                        value: page.n(page.last.load_pct, " %") + "  ·  " + page.n(page.last.load_va, " VA")
                        sub: "of " + page.n(page.last.max_va, " VA") + " / " + page.n(page.last.max_w, " W")
                        fraction: (page.last.load_pct || 0) / 100
                        tint: page.last.load_pct >= 90 ? Ui.red : page.last.load_pct >= 75 ? Ui.yellow : Ui.text
                    }
                    Tile {
                        label: "Mains"
                        value: page.cutNow ? "out" : page.n(page.last.mains_v, " V")
                        sub: "output " + page.n(page.last.out_v, " V")
                        tint: page.cutNow ? Ui.red : Ui.text
                    }
                    Tile { label: "Temperature"; value: page.n(page.last.temp, " °C"); sub: "inside the UPS" }
                    Tile {
                        label: "Battery age"
                        value: page.age(page.last.battery_months)
                        sub: "they last some 2 to 4 years"
                        tint: page.last.battery_old ? Ui.yellow : Ui.text
                    }
                }
            }

            Card {
                Layout.leftMargin: 12; Layout.rightMargin: 12
                title: "Power cuts"
                subtitle: page.cuts.length ? "The last " + page.cuts.length + ", newest first. A cut that takes this PC down with it may be missing or end early."
                                           : "None recorded yet"
                RowLayout {
                    visible: page.cuts.length > 0
                    Layout.fillWidth: true
                    spacing: 12
                    Cell { Layout.preferredWidth: 150; text: "When"; color: Ui.subtext }
                    Cell { Layout.preferredWidth: 90; text: "Lasted"; color: Ui.subtext }
                    Cell { Layout.preferredWidth: 120; text: "Charge"; color: Ui.subtext }
                    Cell { Layout.preferredWidth: 130; text: "Lowest voltage"; color: Ui.subtext }
                    Cell { Layout.fillWidth: true; text: "Highest load"; color: Ui.subtext }
                }
                Repeater {
                    model: page.cuts
                    RowLayout {
                        id: cut
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 12
                        Cell { Layout.preferredWidth: 150; text: Qt.formatDateTime(new Date(cut.modelData.start * 1000), "d MMM yyyy, HH:mm") }
                        Cell { Layout.preferredWidth: 90; text: cut.modelData.end ? page.lasted(cut.modelData.end - cut.modelData.start) : "now" }
                        Cell { Layout.preferredWidth: 120; text: page.n(cut.modelData.from_pct) + " → " + page.n(cut.modelData.to_pct, " %") }
                        Cell {
                            Layout.preferredWidth: 130
                            text: page.n(cut.modelData.min_v, " V", 1)
                            color: typeof cut.modelData.min_v === "number" && cut.modelData.min_v < page.emptyV ? Ui.red : Ui.text
                        }
                        Cell { Layout.fillWidth: true; text: page.n(cut.modelData.max_load_pct, " %") }
                    }
                }
            }

            Card {
                Layout.leftMargin: 12; Layout.rightMargin: 12
                title: "New battery"
                subtitle: "The month it was put in, for its age here and in the bar"
                RowLayout {
                    spacing: 8
                    UiField {
                        id: month
                        Layout.preferredWidth: 110
                        text: Qt.formatDate(new Date(), "yyyy-MM")
                        placeholderText: "YYYY-MM"
                        bad: !/^\d{4}-(0[1-9]|1[0-2])$/.test(text)
                    }
                    UiButton { label: "Set"; small: true; enabled: !month.bad; onClicked: page.setBattery(month.text) }
                }
            }

            RowLayout {
                Layout.leftMargin: 12; Layout.rightMargin: 12
                spacing: 6
                Text { text: "Range"; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
                Repeater {
                    model: page.ranges
                    UiButton { required property var modelData; label: modelData; small: true; primary: page.range === modelData; onClicked: page.range = modelData }
                }
                Item { Layout.fillWidth: true }
                Text { text: "a sample every " + (page.windows ? "minute" : "30 s") + ": a short cut shows only in the list above"; color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 3 }
            }
            GridLayout {
                Layout.leftMargin: 12; Layout.rightMargin: 12; Layout.bottomMargin: 12
                columns: width > 1100 ? 2 : 1
                columnSpacing: 12; rowSpacing: 12
                MetricChart { range: page.range; title: "Load"; unit: "%"; fixedMin: 0; fixedMax: 100; metrics: ["ups.load.pct"]; labels: ["load"] }
                MetricChart { range: page.range; title: "Charge"; unit: "%"; fixedMin: 0; fixedMax: 100; metrics: ["ups.charge"]; labels: ["charge"] }
                MetricChart { range: page.range; title: "Mains"; unit: "V"; metrics: ["ups.mains.v"]; labels: ["mains"] }
                MetricChart { range: page.range; title: "Battery voltage"; unit: "V"; metrics: ["ups.battery.v"]; labels: ["battery"] }
                MetricChart { range: page.range; title: "Temperature"; unit: "°C"; metrics: ["ups.temp"]; labels: ["UPS"] }
            }
        }
    }
}
