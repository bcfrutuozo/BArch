// Main.qml — the window: a sidebar of sections and their pages, and the section on show. A new section
// is an entry in `allSections` and its file: a section with its pages, or one file per page. Files load when opened, so what
// a system does not have (linux/) is never asked for there.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Machine
import BArch.Ui

Window {
    id: win
    property string startPage: ""
    property string section: sections[0].id
    property string page: ""
    readonly property var allSections: [
        { id: "system", label: "System", icon: "󰍛", file: "linux/SystemSection.qml", linux: true, pages: [
            { id: "overview", label: "Overview", icon: "󰋼" },
            { id: "gpu", label: "GPU", icon: "󰢮" },
            { id: "services", label: "Services", icon: "󰒓" },
            { id: "timers", label: "Timers", icon: "󰔛" },
            { id: "failures", label: "Failures", icon: "󰀦" },
            { id: "agent", label: "Agent", icon: "󰚩" },
            { id: "automation", label: "Automation", icon: "󱐋" },
            { id: "history", label: "Metrics", icon: "󰄨" },
            { id: "snapshots", label: "Snapshots", icon: "󰁯" },
            { id: "journal", label: "Journal", icon: "󰌱" }
        ] },
        { id: "hypr", label: "Hyprland", icon: "󰖲", file: "linux/HyprSection.qml", linux: true, pages: [
            { id: "options", label: "Options", icon: "󰒓" },
            { id: "monitors", label: "Monitors", icon: "󰍹" },
            { id: "binds", label: "Key binds", icon: "󰌌" },
            { id: "animations", label: "Animations", icon: "󰑓" },
            { id: "rules", label: "Rules", icon: "󰓆" },
            { id: "devices", label: "Devices", icon: "󰍽" },
            { id: "startup", label: "Startup", icon: "󰐊" },
            { id: "idle", label: "Idle & lock", icon: "󰒲" },
            { id: "nightlight", label: "Night light", icon: "󰖔" },
            { id: "files", label: "Files", icon: "󰈙" }
        ] },
        { id: "machine", label: "Machine", icon: "󰌵", file: "", pages: [
            { id: "psu", label: "Power supply", icon: "󰚥", file: "PsuPage.qml" },
            { id: "lighting", label: "Lighting", icon: "󰌵", file: "LightingPage.qml" },
            { id: "screen", label: "Board screen", icon: "\u{F0379}", file: "ScreenPage.qml" },
            { id: "keys", label: "Keys and buttons", icon: "\u{F030C}", file: "KeysPage.qml" }
        ] },
        { id: "performance", label: "Performance", icon: "\u{F04C5}", file: "PerformanceSection.qml", pages: [
            { id: "sessions", label: "Sessions", icon: "\u{F02DA}" },
            { id: "compare", label: "Windows × Linux", icon: "\u{F04E1}" }
        ] },
        { id: "look", label: "Look", icon: "\u{F03D8}", file: "", pages: [
            { id: "theme", label: "Theme", icon: "\u{F03D8}", file: "ThemePage.qml" },
            { id: "wallpaper", label: "Wallpaper", icon: "\u{F0E09}", file: "WallpaperPage.qml" }
        ] },
        { id: "packages", label: "Packages", icon: "󰏖", file: "linux/PackagesSection.qml", linux: true, pages: [
            { id: "installed", label: "Installed", icon: "󰏖" },
            { id: "updates", label: "Updates & lists", icon: "󰚰" },
            { id: "history", label: "History", icon: "󰋚" }
        ] },
        { id: "backup", label: "Backup", icon: "󰁯", file: "BackupSection.qml", pages: [
            { id: "status", label: "Status", icon: "󰋼" },
            { id: "snapshots", label: "Snapshots", icon: "󰆼" },
            { id: "browse", label: "Browse & restore", icon: "󰉋" }
        ] },
        { id: "house", label: "House", icon: "\u{F048B}", file: "HouseSection.qml", pages: [
            { id: "nas", label: "NAS", icon: "\u{F048B}" },
            { id: "firewalls", label: "Firewalls", icon: "\u{F0498}" },
            { id: "history", label: "History", icon: "\u{F02DA}" }
        ] },
        { id: "torrents", label: "Torrents", icon: "󰇚", file: "TorrentsSection.qml", pages: [
            { id: "overview", label: "Overview", icon: "󰄪" },
            { id: "sources", label: "Sources", icon: "󰒍" },
            { id: "torrents", label: "All torrents", icon: "󰈙" }
        ] },
        { id: "music", label: "Music", icon: "󰝚", file: "MusicSection.qml", pages: [
            { id: "review", label: "Review", icon: "󰀦" },
            { id: "albums", label: "Albums", icon: "󰀥" },
            { id: "covers", label: "Covers", icon: "󰋩" },
            { id: "library", label: "Library", icon: "󰌱" },
            { id: "artists", label: "Artists", icon: "󰠃" },
            { id: "lidarr", label: "Lidarr & scan", icon: "󰒓" }
        ] },
        { id: "video", label: "Video", icon: "󰎁", file: "VideoSection.qml", pages: [
            { id: "search", label: "Search", icon: "󰍉" },
            { id: "movies", label: "Movies", icon: "󰎁" },
            { id: "series", label: "Series", icon: "󰟞" },
            { id: "downloads", label: "Downloads", icon: "󰇚" },
            { id: "dub", label: "PT-BR dub", icon: "󰗊" }
        ] },
        { id: "books", label: "Books", icon: "󰂺", file: "BooksSection.qml", pages: [
            { id: "search", label: "Search", icon: "󰍉" },
            { id: "shelf", label: "Want to Read", icon: "󰃀" },
            { id: "requests", label: "Requests", icon: "󰀦" },
            { id: "rejected", label: "Rejected", icon: "󰜺" },
            { id: "downloads", label: "Downloads", icon: "󰇚" }
        ] }
    ]
    // the sections about this Arch are Linux's
    readonly property var sections: allSections.filter(s => !s.linux || Qt.platform.os === "linux")
    readonly property var current: sections.filter(s => s.id === section)[0]
    readonly property string pageLabel: (current.pages.filter(p => p.id === page)[0] || { label: "" }).label
    property var lastPages: ({})          // section -> the page it was left on
    readonly property var marks: host.item && host.item.marks ? host.item.marks : ({})

    // "section", "section/page" or "section/page/something the section knows" (hypr/options/decoration)
    function open(where) {
        const parts = where.split("/")
        const found = sections.filter(x => x.id === parts[0])[0]
        if (!found) return
        const p = found.pages.filter(x => x.id === parts[1])[0] || found.pages.filter(x => x.id === lastPages[found.id])[0] || found.pages[0]
        section = found.id
        page = p.id
        lastPages[found.id] = p.id
        const file = p.file || found.file
        if (file !== host.file) {
            host.file = file
            host.setSource(file, found.file ? { page: p.id, title: p.label } : { title: p.label })
        } else if (host.item && found.file) {
            host.item.page = p.id
            host.item.title = p.label
        }
        if (host.item && host.item.sub !== undefined) { host.item.sub = ""; host.item.sub = parts[2] || "" }
    }
    // another start of the program asks this one instead (main.cpp)
    function summon(where) {
        if (where) open(where)
        if (visibility === Window.Minimized || !visible) showNormal()
        raise()
        requestActivate()
    }

    title: "BArch Control"
    width: 1400; height: 900
    minimumWidth: 1040; minimumHeight: 600
    visible: true
    color: Ui.base
    Component.onCompleted: { open(section); if (startPage) open(startPage) }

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
                                readonly property bool open: win.section === modelData.id
                                Layout.fillWidth: true
                                spacing: 1
                                NavItem {
                                    label: group.modelData.label
                                    icon: group.modelData.icon
                                    header: true
                                    current: group.open
                                    onPicked: win.open(group.modelData.id)
                                }
                                Repeater {
                                    model: group.open ? group.modelData.pages : []
                                    NavItem {
                                        required property var modelData
                                        Layout.leftMargin: 14
                                        label: modelData.label
                                        icon: modelData.icon
                                        marks: win.marks[modelData.id] || 0
                                        current: win.page === modelData.id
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
            id: host
            property string file: ""
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }
    Connections {
        target: host.item
        ignoreUnknownSignals: true
        function onNavigate(p) { win.open(win.section + "/" + p) }
    }
    // the lights follow the theme, whatever page is open
    Binding {
        target: Lights
        property: "palette"
        value: { const m = {}; for (const t of ["accent", "green", "yellow", "red", "text", "subtext", "overlay", "surface"]) m[t] = String(Ui[t]); return m }
    }
}
