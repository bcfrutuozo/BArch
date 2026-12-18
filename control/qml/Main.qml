// Main.qml — the window: a sidebar of sections and their pages, and the section on show. A new section
// is an entry in `sections` and a component next to torrentsC.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Machine
import BArch.Ui

Window {
    id: win
    property string startPage: ""
    property string section: "torrents"
    property string page: "overview"
    readonly property var sections: [
        { id: "torrents", label: "Torrents", pages: [
            { id: "overview", label: "Overview", icon: "󰄪" },
            { id: "sources", label: "Sources", icon: "󰒍" },
            { id: "torrents", label: "All torrents", icon: "󰈙" }
        ] },
        { id: "music", label: "Music", pages: [
            { id: "review", label: "Review", icon: "󰀦" },
            { id: "albums", label: "Albums", icon: "󰀥" },
            { id: "covers", label: "Covers", icon: "󰋩" },
            { id: "library", label: "Library", icon: "󰌱" },
            { id: "artists", label: "Artists", icon: "󰠃" },
            { id: "lidarr", label: "Lidarr & scan", icon: "󰒓" }
        ] },
        { id: "video", label: "Video", pages: [
            { id: "search", label: "Search", icon: "󰍉" },
            { id: "movies", label: "Movies", icon: "󰎁" },
            { id: "series", label: "Series", icon: "󰟞" },
            { id: "downloads", label: "Downloads", icon: "󰇚" },
            { id: "dub", label: "PT-BR dub", icon: "󰗊" }
        ] },
        { id: "house", label: "House", pages: [
            { id: "nas", label: "NAS", icon: "\u{F048B}" },
            { id: "firewalls", label: "Firewalls", icon: "\u{F0498}" },
            { id: "history", label: "History", icon: "\u{F02DA}" }
        ] },
        { id: "machine", label: "Machine", pages: [
            { id: "psu", label: "Power supply", icon: "󰚥" },
            { id: "lighting", label: "Lighting", icon: "󰌵" },
            { id: "screen", label: "Board screen", icon: "\u{F0379}" },
            { id: "keys", label: "Keys and buttons", icon: "\u{F030C}" }
        ] },
        { id: "look", label: "Look", pages: [
            { id: "theme", label: "Theme", icon: "\u{F03D8}" },
            { id: "wallpaper", label: "Wallpaper", icon: "\u{F0E09}" }
        ] }
    ]
    readonly property string pageLabel: (current.pages.filter(p => p.id === page)[0] || { label: "" }).label
    function open(where) {       // "section/page"
        const [s, p] = where.split("/")
        const found = sections.filter(x => x.id === s)[0]
        if (!found) return
        section = s
        page = found.pages.some(x => x.id === p) ? p : found.pages[0].id
    }
    readonly property var current: sections.filter(s => s.id === section)[0]

    title: "BArch Control"
    width: 1400; height: 900
    minimumWidth: 1040; minimumHeight: 600
    visible: true
    color: Ui.base
    Component.onCompleted: if (startPage) open(startPage)

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 210
            color: Ui.raised
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 2
                RowLayout {
                    Layout.leftMargin: 6; Layout.topMargin: 4; Layout.bottomMargin: 10
                    spacing: 8
                    Text { text: "󰒓"; color: Ui.accent; font.family: Ui.iconFont; font.pixelSize: 22 }
                    Text { text: "BArch Control"; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 2; font.bold: true }
                }
                // the pages scroll when they do not fit the window's height
                Flickable {
                    id: navList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentHeight: navColumn.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ColumnLayout {
                        id: navColumn
                        width: navList.width
                        spacing: 2
                        Repeater {
                            model: win.sections
                            ColumnLayout {
                                id: group
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    Layout.leftMargin: 10; Layout.topMargin: 6; Layout.bottomMargin: 2
                                    text: group.modelData.label
                                    color: Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2; font.bold: true
                                }
                                Repeater {
                                    model: group.modelData.pages
                                    NavItem {
                                        required property var modelData
                                        label: modelData.label
                                        icon: modelData.icon
                                        current: win.section === group.modelData.id && win.page === modelData.id
                                        onPicked: win.open(group.modelData.id + "/" + modelData.id)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Ui.surface }
        Loader {
            Layout.fillWidth: true
            Layout.fillHeight: true
            sourceComponent: win.section === "music" ? musicC : win.section === "video" ? videoC : win.section === "house" ? houseC : win.section === "look" ? (win.page === "wallpaper" ? wallpaperC : themeC) : win.section !== "machine" ? torrentsC : win.page === "lighting" ? lightingC : win.page === "screen" ? screenC : win.page === "keys" ? keysC : psuC
        }
    }
    Component { id: houseC; HouseSection { page: win.page; title: win.pageLabel } }
    Component { id: musicC; MusicSection { page: win.page; title: win.pageLabel } }
    Component { id: videoC; VideoSection { page: win.page; title: win.pageLabel; onNavigate: p => win.open("video/" + p) } }
    Component { id: psuC; PsuPage { title: win.pageLabel } }
    Component { id: lightingC; LightingPage { title: win.pageLabel } }
    Component { id: screenC; ScreenPage { title: win.pageLabel } }
    Component { id: keysC; KeysPage { title: win.pageLabel } }
    Component { id: themeC; ThemePage { title: win.pageLabel } }
    Component { id: wallpaperC; WallpaperPage { title: win.pageLabel } }
    // the lights follow the theme, whatever page is open
    Binding {
        target: Lights
        property: "palette"
        value: { const m = {}; for (const t of ["accent", "green", "yellow", "red", "text", "subtext", "overlay", "surface"]) m[t] = String(Ui[t]); return m }
    }
    Component {
        id: torrentsC
        TorrentsSection {
            page: win.page
            title: win.pageLabel
            onNavigate: p => win.open("torrents/" + p)
        }
    }
}
