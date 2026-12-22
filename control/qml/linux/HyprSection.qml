pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Hypr

// every option of the running Hyprland, its monitors, key binds, animations, rules, devices and startup
// (quickshell/hypr): written to settings.json, never to the hand-written conf/*.lua
ColumnLayout {
    id: hypr
    property string page: "options"
    property string title: ""
    property string sub: ""                       // hypr/options/decoration
    onSubChanged: if (sub) { optionSection = sub; query = "" }
    property string optionSection: "general"
    property string query: ""
    signal navigate(string page)
    readonly property var marks: ({
        options: Store.overrideCount,
        monitors: Object.keys(Store.settings.monitors || {}).length,
        binds: Store.ownBinds.length + Store.unbinds.length,
        animations: Object.keys(Store.settings.animations || {}).length + Object.keys(Store.settings.curves || {}).length,
        rules: (Store.settings.window_rules || []).length + (Store.settings.layer_rules || []).length + (Store.settings.workspace_rules || []).length,
        devices: Object.keys(Store.settings.devices || {}).length,
        startup: (Store.settings.exec || []).length + Object.keys(Store.settings.env || {}).length + (Store.settings.gestures || []).length
    })
    spacing: 0

    // asked for only while it is on the screen
    Binding { target: Store; property: "active"; restoreMode: Binding.RestoreNone; value: hypr.Window.visibility !== Window.Minimized && hypr.Window.visibility !== Window.Hidden }
    Component.onDestruction: Store.active = false

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 16; Layout.bottomMargin: 4
        spacing: 10
        Text { Layout.fillWidth: true; text: hypr.page !== "options" ? hypr.title : hypr.query !== "" ? "Search: " + hypr.query : hypr.title + " · " + ((Store.sections.filter(s => s.id === hypr.optionSection)[0] || { label: "" }).label); color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true; elide: Text.ElideRight }
        Text { visible: Store.busy; text: "reloading…"; color: Ui.yellow; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
        UiButton { icon: "󰑐"; label: "Reload"; small: true; tooltip: "hyprctl reload: re-reads the files and settings.json"; onClicked: Store.reload() }
    }
    Loader {
        Layout.fillWidth: true
        Layout.fillHeight: true
        sourceComponent: hypr.page === "monitors" ? monitorsC : hypr.page === "binds" ? bindsC : hypr.page === "animations" ? animationsC : hypr.page === "rules" ? rulesC : hypr.page === "devices" ? devicesC : hypr.page === "startup" ? startupC : hypr.page === "idle" ? idleC : hypr.page === "nightlight" ? nightlightC : hypr.page === "files" ? filesC : optionsC
    }
    Component { id: optionsC; RowLayout {
            spacing: 0
            // the options' sections, or a search over all of them
            ColumnLayout {
                Layout.fillHeight: true
                Layout.fillWidth: false
                Layout.preferredWidth: 220
                Layout.margins: 12
                spacing: 6
                UiField {
                    id: search
                    Layout.fillWidth: true
                    placeholderText: "search options…"
                    text: hypr.query
                    onTextChanged: hypr.query = text
                    Keys.onEscapePressed: { text = ""; focus = false }
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 1
                    boundsBehavior: Flickable.StopAtBounds
                    model: Store.sections
                    delegate: Rectangle {
                        id: row
                        required property var modelData
                        readonly property bool current: hypr.query === "" && hypr.optionSection === modelData.id
                        width: ListView.view.width
                        height: 30
                        radius: Ui.radius
                        color: current ? Ui.surface : (rowMouse.containsMouse ? Ui.faint : "transparent")
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                            spacing: 8
                            Text { Layout.fillWidth: true; text: row.modelData.label; color: row.current ? Ui.accent : Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize; elide: Text.ElideRight }
                            Rectangle { visible: Object.keys(Store.overrides).some(n => n.split(":")[0] === row.modelData.id); implicitWidth: 8; implicitHeight: 8; radius: 4; color: Ui.accent }
                            Text { text: row.modelData.count; color: Ui.overlay; font.family: Ui.monoFont; font.pixelSize: Ui.fontSize - 3 }
                        }
                        MouseArea { id: rowMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { search.text = ""; hypr.optionSection = row.modelData.id } }
                    }
                }
            }
            Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Ui.surface }
            OptionsPage { Layout.fillWidth: true; Layout.fillHeight: true; section: hypr.optionSection; query: hypr.query }
        } }
    Component { id: monitorsC; MonitorsPage {} }
    Component { id: bindsC; BindsPage {} }
    Component { id: animationsC; AnimationsPage {} }
    Component { id: rulesC; RulesPage {} }
    Component { id: devicesC; DevicesPage {} }
    Component { id: startupC; StartupPage {} }
    Component { id: idleC; IdlePage {} }
    Component { id: nightlightC; SunsetPage {} }
    Component { id: filesC; FilesPage {} }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 30
        color: Ui.raised
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14
            spacing: 14
            Text { Layout.fillWidth: true; text: Store.status; color: Store.statusBad ? Ui.red : Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; elide: Text.ElideRight }
            Text { visible: Store.configErrors !== ""; text: "config errors"; color: Ui.red; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; font.bold: true
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: hypr.navigate("files") }
            }
            Text { visible: Store.applyErrors !== ""; text: "settings.json errors"; color: Ui.yellow; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; font.bold: true
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: hypr.navigate("files") }
            }
            Text { visible: Store.restartNeeded; text: "env: restart Hyprland"; color: Ui.yellow; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
            Text { text: "Hyprland " + (Store.version || "…") + " · " + Store.overrideCount + (Store.overrideCount === 1 ? " option saved" : " options saved"); color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
        }
    }
}
