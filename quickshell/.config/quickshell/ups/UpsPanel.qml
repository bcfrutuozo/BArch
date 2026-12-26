// The UPS's panel (UpsWidget.qml): charge and mode, what it measures, the battery's age, the last power cuts.

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root

    required property var ups               // agent/ups.py's snapshot
    required property color tint

    readonly property bool answers: ups.ok === true
    readonly property var cuts: (ups.cuts || []).slice().reverse().slice(0, 4)

    implicitHeight: body.implicitHeight + 24
    color: Theme.bg
    border.color: Theme.popupBorder
    border.width: Theme.popupBorderWidth
    radius: Theme.popupRadius

    function n(x, unit, digits) { return x === undefined || x === null ? "?" : x.toFixed(digits || 0) + unit }
    function mode() {
        if (!root.answers) return "Not answering"
        if (root.ups.on_battery) return "Power cut: on battery"
        return root.ups.charging ? "On mains, charging" : "On mains"
    }
    function lasted(s) {
        s = Math.max(0, Math.round(s))
        return s < 60 ? s + " s" : s < 3600 ? Math.floor(s / 60) + " min" : Math.floor(s / 3600) + " h " + Math.floor(s % 3600 / 60) + " min"
    }
    function age(m) {
        const y = Math.floor(m / 12), r = m % 12
        return [y ? y + (y === 1 ? " year" : " years") : "", r || !y ? r + (r === 1 ? " month" : " months") : ""].filter(x => x).join(" ")
    }

    component Label: Text {
        color: Theme.fg
        font.family: Theme.font
        font.pixelSize: Theme.fontSize
    }
    component Line: RowLayout {
        id: line
        property string name: ""
        property string value: ""
        property color tone: Theme.fg
        Layout.fillWidth: true
        Label { text: line.name; color: Theme.dim; Layout.fillWidth: true }
        Label { text: line.value; color: line.tone }
    }
    component Warning: Label {
        Layout.fillWidth: true
        color: Theme.red
        wrapMode: Text.Wrap
    }

    ColumnLayout {
        id: body
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            UpsIcon { size: 24; tint: root.tint; replace: root.answers && root.ups.replace }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Label { Layout.fillWidth: true; text: "UPS"; font.bold: true }
                Label { Layout.fillWidth: true; text: root.mode(); color: root.ups.on_battery ? root.tint : Theme.dim; font.pixelSize: Theme.fontSize - 2 }
            }
            Label { visible: root.answers; text: root.n(root.ups.charge, "%"); font.pixelSize: Theme.fontSize + 4; color: root.tint }
        }
        Rectangle {
            visible: root.answers
            Layout.fillWidth: true
            implicitHeight: 4
            radius: 2
            color: Theme.border
            Rectangle {
                width: parent.width * Math.max(0, Math.min(100, root.ups.charge || 0)) / 100
                height: parent.height
                radius: 2
                color: root.tint
            }
        }

        Warning { visible: root.answers && root.ups.replace; text: "It asks for a new battery." }
        Warning { visible: root.answers && root.ups.low; text: "The charge is ending: save your work and shut down." }
        Warning { visible: root.answers && root.ups.overload; text: "Overload: unplug something from it." }
        Warning { visible: root.answers && !!root.ups.alarm; text: root.ups.alarm || "" }
        Label {
            visible: !root.answers
            Layout.fillWidth: true
            text: root.ups.error || ""
            color: Theme.dim
            wrapMode: Text.Wrap
        }

        ColumnLayout {
            visible: root.answers
            Layout.fillWidth: true
            spacing: 4
            Line { name: "Mains"; value: root.n(root.ups.mains_v, " V") }
            Line {
                name: "Load"
                value: root.n(root.ups.load_pct, "%") + " · " + root.n(root.ups.load_va, " VA")
                tone: root.ups.load_pct >= 90 ? Theme.red : root.ups.load_pct >= 75 ? Theme.yellow : Theme.fg
            }
            Line { name: "Battery"; value: root.n(root.ups.battery_v, " V", 1) }
            Line {
                visible: typeof root.ups.battery_months === "number"
                name: "Battery age"
                value: visible ? root.age(root.ups.battery_months) : ""
                tone: root.ups.battery_old ? Theme.yellow : Theme.fg
            }
            Line { name: "Temperature"; value: root.n(root.ups.temp, " °C") }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
        Label { text: root.cuts.length ? "Last power cuts" : "No power cut recorded yet"; color: Theme.dim; font.pixelSize: Theme.fontSize - 2 }
        Repeater {
            model: root.cuts
            Line {
                required property var modelData
                name: Qt.formatDateTime(new Date(modelData.start * 1000), "d MMM, HH:mm")
                value: (modelData.end ? root.lasted(modelData.end - modelData.start) : "now")
                    + " · " + root.n(modelData.from_pct, "") + " → " + root.n(modelData.to_pct, "%") + " · " + root.n(modelData.min_v, " V", 1)
            }
        }
    }
}
