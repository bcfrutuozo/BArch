pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Torrents

// qBittorrent's statistics over time (what quickshell/torrents/shell.qml is in its own window): the
// range, the page and a status line around the pages shared with it
ColumnLayout {
    id: section
    property string page: "overview"
    property string title: ""
    signal navigate(string page)
    spacing: 0

    // asked for only while it is on the screen
    Binding { target: Store; property: "active"; restoreMode: Binding.RestoreNone; value: section.Window.visibility !== Window.Minimized && section.Window.visibility !== Window.Hidden }
    Component.onDestruction: Store.active = false

    Connections { target: Store; function onNavigate(p) { section.navigate(p) } }

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 16; Layout.bottomMargin: 4
        spacing: 6
        Text { Layout.fillWidth: true; text: section.title; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true }
        Text { text: "Range"; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
        Repeater {
            model: Store.ranges
            UiButton { required property var modelData; label: modelData.label; small: true; primary: Store.range === modelData.value; onClicked: Store.range = modelData.value }
        }
        UiButton { label: "Sample now"; icon: "󰑓"; small: true; tooltip: "read qBittorrent's counters now instead of at the next five minutes"; onClicked: Store.sampleNow() }
    }
    Loader {
        Layout.fillWidth: true
        Layout.fillHeight: true
        sourceComponent: section.page === "sources" ? sourcesC : section.page === "torrents" ? torrentsC : overviewC
    }
    Component { id: overviewC; OverviewPage {} }
    Component { id: sourcesC; SourcesPage {} }
    Component { id: torrentsC; TorrentsPage {} }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 30
        color: Ui.raised
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14
            spacing: 14
            Text {
                Layout.fillWidth: true
                text: !Store.configured ? "no service in " + Store.confPath : Store.statusText
                color: !Store.configured || Store.statusBad ? Ui.red : Ui.subtext
                font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; elide: Text.ElideRight
            }
            Text { visible: Store.busy > 0; text: "…"; color: Ui.yellow; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
            Text {
                text: Store.status.torrents ? Store.status.live + " torrents in the client · " + (Store.status.torrents - Store.status.live) + " removed, still counted" : ""
                color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2
            }
            Text { text: Store.status.last ? "sampled " + Store.ago(Store.status.last) : ""; color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
        }
    }
}
