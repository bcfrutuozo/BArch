pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Backup

// the restic repository `barch backup` keeps on the NAS: the last run, the snapshots, the files inside each one and
// their restore into ~/Restore (quickshell/backup)
ColumnLayout {
    id: section
    property string page: "status"
    property string title: ""
    signal navigate(string page)
    property string browseId: ""
    readonly property var marks: ({ status: Store.last.ok === false ? 1 : 0 })
    spacing: 0

    // asked for only while it is on the screen
    Binding { target: Store; property: "active"; restoreMode: Binding.RestoreNone; value: section.Window.visibility !== Window.Minimized && section.Window.visibility !== Window.Hidden }
    Component.onDestruction: Store.active = false

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 16; Layout.bottomMargin: 4
        spacing: 10
        Text { Layout.fillWidth: true; text: section.title; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true; elide: Text.ElideRight }
        Text { visible: Store.busy > 0; text: "restic working…"; color: Ui.yellow; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
        UiButton { label: "Refresh"; icon: "󰑐"; small: true; onClicked: Store.refreshAll() }
    }
    Loader {
        Layout.fillWidth: true
        Layout.fillHeight: true
        sourceComponent: section.page === "snapshots" ? snapshotsC : section.page === "browse" ? browseC : statusC
    }
    Component { id: statusC; StatusPage {} }
    Component { id: snapshotsC; SnapshotsPage { onBrowse: id => { section.browseId = id; section.navigate("browse") } } }
    Component { id: browseC; BrowsePage { snapshot: section.browseId } }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 30
        color: Ui.raised
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14
            spacing: 14
            Text { Layout.fillWidth: true; text: Store.status; color: Store.statusBad ? Ui.red : Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; elide: Text.ElideRight }
            Text { text: Store.repo; color: Ui.overlay; font.family: Ui.monoFont; font.pixelSize: Ui.fontSize - 3; elide: Text.ElideMiddle; Layout.maximumWidth: 500 }
        }
    }
}
