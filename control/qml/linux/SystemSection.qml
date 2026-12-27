pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.System

// this machine: the health check, services and timers, the failures `barch failure` saved, the agent tasks, the rules and
// metrics of barch-events, the safety snapshots, the journal (quickshell/center; the NAS and the firewalls are in House)
ColumnLayout {
    id: section
    property string page: "overview"
    property string title: ""
    signal navigate(string page)
    readonly property var marks: ({ services: Store.failedNow.length, failures: Store.failuresNew.length, agent: Store.attention.length })
    spacing: 0

    // asked for only while it is on the screen
    Binding { target: Store; property: "active"; restoreMode: Binding.RestoreNone; value: section.Window.visibility !== Window.Minimized && section.Window.visibility !== Window.Hidden }
    Component.onDestruction: Store.active = false

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 16; Layout.bottomMargin: 4
        spacing: 10
        Text { Layout.fillWidth: true; text: section.title; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true; elide: Text.ElideRight }
        UiButton { label: "Refresh"; icon: "󰑐"; small: true; onClicked: Store.refreshAll() }
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 0
        Loader {
            Layout.fillWidth: true
            Layout.fillHeight: true
            sourceComponent: section.page === "gpu" ? gpuC : section.page === "ups" ? upsC : section.page === "phone" ? phoneC : section.page === "services" ? servicesC : section.page === "timers" ? timersC : section.page === "failures" ? failuresC : section.page === "agent" ? agentC : section.page === "automation" ? automationC : section.page === "history" ? historyC : section.page === "snapshots" ? snapshotsC : section.page === "journal" ? journalC : overviewC
        }
        LogPanel { Layout.rightMargin: 12; Layout.bottomMargin: 12 }
    }
    Component { id: overviewC; OverviewPage { onGo: p => section.navigate(p) } }
    Component { id: gpuC; GpuPage {} }
    Component { id: upsC; UpsPage {} }
    Component { id: phoneC; PhonePage {} }
    Component { id: servicesC; ServicesPage {} }
    Component { id: timersC; TimersPage {} }
    Component { id: failuresC; FailuresPage {} }
    Component { id: agentC; AgentPage {} }
    Component { id: automationC; AutomationPage {} }
    Component { id: historyC; HistoryPage {} }
    Component { id: snapshotsC; SnapshotsPage {} }
    Component { id: journalC; JournalPage {} }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 30
        color: Ui.raised
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14
            spacing: 14
            Text { Layout.fillWidth: true; text: Store.status; color: Store.statusBad ? Ui.red : Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; elide: Text.ElideRight }
            Text { text: Store.units.user.length + " user · " + Store.units.system.length + " system units"; color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
        }
    }
}
