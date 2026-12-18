pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Video

// Radarr, Sonarr and the PT-BR pipeline (what quickshell/video/shell.qml is in its own window): search and add,
// the library, the downloads, the dub jobs; the pages, the Store and video.py are the ones shared with it
ColumnLayout {
    id: section
    property string page: "movies"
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
        spacing: 10
        Text { Layout.fillWidth: true; text: section.title; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true }
        Text {
            text: (Store.status.movies_with_file || 0) + "/" + (Store.status.movies || 0) + " movies on disk · " + (Store.status.series || 0) + " series"
                  + (Store.status.free_gb ? " · " + Store.status.free_gb + " GB free" : "")
            color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2
        }
        Text { visible: Store.dubReview > 0; text: Store.dubReview + " dub(s) to review"; color: Ui.yellow; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
        UiButton { label: "Refresh"; icon: "󰑓"; small: true; onClicked: { Store.refresh(); Store.loadMovies(); Store.loadSeries() } }
    }
    Loader {
        Layout.fillWidth: true
        Layout.fillHeight: true
        sourceComponent: section.page === "search" ? searchC : section.page === "series" ? seriesC : section.page === "downloads" ? queueC
                       : section.page === "dub" ? dubC : moviesC
    }
    Component { id: searchC; SearchPage {} }
    Component { id: moviesC; MoviesPage {} }
    Component { id: seriesC; SeriesPage {} }
    Component { id: queueC; QueuePage {} }
    Component { id: dubC; DubPage {} }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 30
        color: Ui.raised
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14
            spacing: 14
            Text {
                Layout.fillWidth: true
                text: Store.statusText
                color: Store.statusBad ? Ui.red : Ui.subtext
                font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; elide: Text.ElideRight
            }
            Text { visible: Store.busy > 0; text: "…"; color: Ui.yellow; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1 }
            Text { visible: !Store.reachable; text: "Radarr/Sonarr not reachable"; color: Ui.red; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
            Text { text: Store.queue.length + " downloading"; color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2 }
        }
    }
}
