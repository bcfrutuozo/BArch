pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Packages

// what is installed, the pending updates and .pacnew, the pacman log, the repo's lists (quickshell/packages)
ColumnLayout {
    id: section
    property string page: "installed"
    property string title: ""
    readonly property var marks: ({ installed: Store.orphans.length, updates: Store.updates.length + Store.pacnew.length + Store.unsavedCount })
    spacing: 0

    // asked for only while it is on the screen
    Binding { target: Store; property: "active"; restoreMode: Binding.RestoreNone; value: section.Window.visibility !== Window.Minimized && section.Window.visibility !== Window.Hidden }
    Component.onDestruction: Store.active = false

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 16; Layout.bottomMargin: 4
        spacing: 10
        Text { Layout.fillWidth: true; text: section.title; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true; elide: Text.ElideRight }
        Text { text: Store.ready ? Store.all.length + " installed" : "…"; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
        UiButton { label: "Refresh"; icon: "󰑐"; small: true; onClicked: Store.refreshAll() }
    }
    Loader {
        Layout.fillWidth: true
        Layout.fillHeight: true
        sourceComponent: section.page === "updates" ? updatesC : section.page === "history" ? historyC : installedC
    }
    Component { id: installedC; InstalledPage {} }
    Component { id: updatesC; UpdatesPage {} }
    Component { id: historyC; HistoryPage {} }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 30
        color: Ui.raised
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14
            spacing: 14
            Text { Layout.fillWidth: true; text: Store.status; color: Store.statusBad ? Ui.red : Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; elide: Text.ElideRight }
            Text { text: Store.explicitNames.length + " explicit · " + Store.foreignNames.length + " AUR · " + Store.orphans.length + " orphans"; color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
        }
    }
}
