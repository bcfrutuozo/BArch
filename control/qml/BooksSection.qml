pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Books

// the book stack on the NAS: Hardcover search and Want to Read through Shelfmark, the requests the automatic download
// could not settle, the downloads; the pages, the Store and books.py are in quickshell/books
ColumnLayout {
    id: section
    property string page: "search"
    property string title: ""
    readonly property var marks: ({ requests: Store.pendingCount, downloads: Store.status.active || 0 })
    spacing: 0

    // asked for only while it is on the screen
    Binding { target: Store; property: "active"; restoreMode: Binding.RestoreNone; value: section.Window.visibility !== Window.Minimized && section.Window.visibility !== Window.Hidden }
    Component.onDestruction: Store.active = false

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 16; Layout.bottomMargin: 4
        spacing: 10
        Text { Layout.fillWidth: true; text: section.title; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true; elide: Text.ElideRight }
        UiButton { label: "Sync now"; icon: "󰓦"; small: true; tooltip: "Hardcover Sync: Want to Read -> requests -> downloads"; onClicked: Store.sync() }
        UiButton { label: "Refresh"; icon: "󰑓"; small: true; onClicked: Store.refresh() }
    }
    Loader {
        Layout.fillWidth: true
        Layout.fillHeight: true
        sourceComponent: section.page === "shelf" ? shelfC : section.page === "requests" ? requestsC : section.page === "rejected" ? rejectedC : section.page === "downloads" ? downloadsC : searchC
    }
    Component { id: searchC; SearchPage {} }
    Component { id: shelfC; ShelfPage {} }
    Component { id: requestsC; RequestsPage {} }
    Component { id: rejectedC; RequestsPage { fixedFilter: "rejected" } }
    Component { id: downloadsC; DownloadsPage {} }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 30
        color: Ui.raised
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14
            spacing: 14
            Text { Layout.fillWidth: true; text: Store.statusText; color: Store.statusBad ? Ui.red : Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; elide: Text.ElideRight }
            Text { visible: Store.busy > 0; text: "…"; color: Ui.yellow; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
            Text { visible: !Store.reachable; text: "Shelfmark not reachable"; color: Ui.red; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
            Text { text: Store.pendingCount + " pending"; color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
        }
    }
}
