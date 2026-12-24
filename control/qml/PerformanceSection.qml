pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Machine
import BArch.Performance

// what every game did on this PC, whichever system it ran on (docs/performance.md)
ColumnLayout {
    id: section
    property string page: "sessions"
    property string title: ""
    signal navigate(string page)
    spacing: 0

    Connections { target: Store; function onNavigate(p) { section.navigate(p) } }

    Binding { target: Store; property: "active"; restoreMode: Binding.RestoreNone; value: section.Window.visibility !== Window.Minimized && section.Window.visibility !== Window.Hidden }
    Component.onDestruction: Store.active = false

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 16; Layout.bottomMargin: 4
        spacing: 8
        Text { Layout.fillWidth: true; text: section.title; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true }
        Text {
            // barch-lightsd is who records
            text: Store.problem ? Store.problem : !Lights.running ? "not recording: the lights' service is off (Machine, Lighting)" : ""
            color: Ui.red; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1
        }
        Badge { visible: !!Store.live; text: "recording " + (Store.live ? Store.live.game : ""); tint: Ui.green }
        Text { text: "Record games"; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
        UiSwitch { checked: Store.record; onToggled: v => Store.setRecord(v) }
    }
    Loader {
        Layout.fillWidth: true
        Layout.fillHeight: true
        sourceComponent: section.page === "compare" ? compareC : sessionsC
    }
    Component { id: sessionsC; SessionsPage {} }
    Component { id: compareC; ComparePage {} }
}
