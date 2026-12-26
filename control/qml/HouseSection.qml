pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.House

// the NAS, the firewalls and the history, from the collector on the NAS: the first two pages are the System
// Center's (quickshell/center), told by this app's own Store
ColumnLayout {
    id: section
    property string page: ""
    property string title: ""
    spacing: 0

    Binding { target: Store; property: "page"; restoreMode: Binding.RestoreNone; value: section.page }
    // asked for only while it is on the screen
    Binding { target: Store; property: "active"; restoreMode: Binding.RestoreNone; value: section.Window.visibility !== Window.Minimized && section.Window.visibility !== Window.Hidden }
    Component.onDestruction: Store.active = false

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 16; Layout.bottomMargin: 4
        spacing: 8
        Text { Layout.fillWidth: true; text: section.title; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true }
        Text {
            text: !Store.configured ? "no collector in " + Store.confPath : Store.problem
            color: Ui.red; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1
        }
    }
    Card {
        Layout.margins: 12
        visible: section.page === "firewalls" && Store.reachable && Store.fwSites === 0
        title: "No firewalls yet"
        subtitle: "the collector has no pfsense.json. Let the NAS's address into each pfSense's REST API access list, then run server/collector/install-windows.ps1 -Firewalls (install.sh --firewalls on Linux)"
    }
    Loader {
        Layout.fillWidth: true
        Layout.fillHeight: true
        sourceComponent: Store.shown === "history" ? historyC : Store.shown === "firewalls" ? (Store.fwSites ? firewallC : emptyC) : Store.shown === "nas" ? nasC : Store.shown === "ups" ? upsC : emptyC
    }
    Component { id: nasC; NasPage {} }
    Component { id: firewallC; FirewallPage {} }
    Component { id: upsC; UpsPage {} }
    Component { id: historyC; HistoryPage {} }
    Component { id: emptyC; Item {} }
}
