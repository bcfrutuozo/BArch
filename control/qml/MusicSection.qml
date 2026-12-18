pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Music

// the music pipeline on the NAS (what quickshell/music/shell.qml is in its own window): the review queue, the
// albums, the library's covers and artists, Lidarr; the pages and the Store are the ones shared with it
ColumnLayout {
    id: section
    property string page: "review"
    property string title: ""
    spacing: 0

    // asked for only while it is on the screen
    Binding { target: Store; property: "active"; restoreMode: Binding.RestoreNone; value: section.Window.visibility !== Window.Minimized && section.Window.visibility !== Window.Hidden }
    Component.onDestruction: Store.active = false

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 16; Layout.bottomMargin: 4
        spacing: 6
        Text { text: section.title; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true }
        Item { Layout.fillWidth: true }
        Text { visible: Store.status.running !== ""; text: "working on " + Store.status.running; color: Ui.accent; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; elide: Text.ElideMiddle; Layout.maximumWidth: 420 }
        Repeater {
            model: Store.states.filter(s => (Store.status.counts || {})[s] > 0)
            Text {
                required property var modelData
                text: Store.status.counts[modelData] + " " + modelData
                color: Store.stateColor(modelData); font.family: Ui.font; font.pixelSize: Ui.fontSize - 2
            }
        }
        UiButton { label: "Scan"; icon: "󰑐"; small: true; tooltip: "look for finished torrents and inbox folders now"; onClicked: Store.scan() }
        UiButton { label: "Refresh"; icon: "󰑓"; small: true; onClicked: Store.refresh() }
    }
    Loader {
        Layout.fillWidth: true
        Layout.fillHeight: true
        sourceComponent: section.page === "albums" ? albumsC : section.page === "covers" ? coversC : section.page === "library" ? libraryC
                       : section.page === "artists" ? artistsC : section.page === "lidarr" ? lidarrC : reviewC
    }
    Component { id: reviewC; JobsPage { fixedState: "review" } }
    Component { id: albumsC; JobsPage {} }
    Component { id: lidarrC; LidarrPage {} }
    Component { id: coversC; CoversPage {} }
    Component { id: libraryC; LibraryPage {} }
    Component { id: artistsC; ArtistsPage {} }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 30
        color: Ui.raised
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14
            spacing: 14
            Text {
                Layout.fillWidth: true
                text: !Store.configured ? "no " + Store.confPath + ": copy it from Linux (barch music install writes it there)" : Store.statusText
                color: !Store.configured || Store.statusBad ? Ui.red : Ui.subtext
                font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; elide: Text.ElideRight
            }
            Text { visible: Store.busy > 0; text: "…"; color: Ui.yellow; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
            Text { visible: !Store.reachable; text: "NAS not reachable"; color: Ui.red; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
            Text { text: Store.jobs.length + " jobs"; color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
        }
    }
}
