// Main.qml — the window: a sidebar of sections and their pages with a search over them, and the section on show. A new section
// is an entry in sections.js and its file: a section with its pages, or one file per page. Files load when opened, so what
// a system does not have (linux/) is never asked for there.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Machine
import BArch.Ui
import "sections.js" as Sections

Window {
    id: win
    property string startPage: ""
    property string startFind: ""
    property string section: sections[0].id
    property string page: ""
    // the sections about this Arch are Linux's
    readonly property var sections: Sections.all.filter(s => !s.linux || Qt.platform.os === "linux")
        .map(s => s.pages.some(p => p.windows) && Qt.platform.os !== "windows" ? Object.assign({}, s, { pages: s.pages.filter(p => !p.windows) }) : s)
    readonly property var found: Sections.find(sections, search.text)
    readonly property bool finding: search.text.trim() !== ""
    property int pick: 0                  // which of `found` Enter opens
    onFoundChanged: pick = 0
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
    // a place the search found: back to the sections, with that one open
    function go(where) {
        search.clear()
        open(where)
        host.forceActiveFocus()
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
    Component.onCompleted: { open(section); if (startPage) open(startPage); search.text = startFind }

    Shortcut {
        sequences: ["Ctrl+K", "Ctrl+F"]
        enabled: !(host.item && host.item.recording === true)          // Keys and buttons is taking a combination
        onActivated: { search.forceActiveFocus(); search.selectAll() }
    }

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
                UiField {
                    id: search
                    Layout.fillWidth: true
                    Layout.bottomMargin: 6
                    placeholderText: "Search (Ctrl+K)"
                    leftPadding: 30; rightPadding: 28
                    onAccepted: if (win.found.length) win.go(win.found[win.pick].where)
                    Keys.onPressed: e => {
                        const n = win.found.length
                        if (e.key === Qt.Key_Escape) { clear(); host.forceActiveFocus() }
                        else if (n && (e.key === Qt.Key_Down || e.key === Qt.Key_Tab)) win.pick = (win.pick + 1) % n
                        else if (n && (e.key === Qt.Key_Up || e.key === Qt.Key_Backtab)) win.pick = (win.pick + n - 1) % n
                        else return
                        e.accepted = true
                    }
                    Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: "\u{F0349}"; color: search.activeFocus ? Ui.accent : Ui.subtext; font.family: Ui.iconFont; font.pixelSize: Ui.fontSize + 1 }
                    Text {
                        visible: search.text !== ""
                        anchors.right: parent.right; anchors.rightMargin: 9; anchors.verticalCenter: parent.verticalCenter
                        text: "\u{F0156}"; color: Ui.subtext; font.family: Ui.iconFont; font.pixelSize: Ui.fontSize + 1
                        MouseArea { anchors.fill: parent; anchors.margins: -6; cursorShape: Qt.PointingHandCursor; onClicked: search.clear() }
                    }
                }
                // the pages scroll when they do not fit the window's height
                Flickable {
                    id: navList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentHeight: navColumn.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    // the item in use comes into view: a page the search opened, the result the arrows are on
                    property Item wanted: null
                    function reveal(item) { wanted = item; revealing.restart() }
                    Timer {
                        id: revealing
                        interval: 40          // once the column has laid its new items out
                        onTriggered: {
                            const item = navList.wanted
                            if (!item) return
                            const y = item.mapToItem(navColumn, 0, 0).y
                            if (y < navList.contentY) navList.contentY = y
                            else if (y + item.height > navList.contentY + navList.height) navList.contentY = y + item.height - navList.height
                        }
                    }
                    ColumnLayout {
                        id: navColumn
                        width: navList.width
                        spacing: 2
                        Repeater {
                            model: win.finding ? win.found : []
                            NavItem {
                                id: result
                                required property var modelData
                                required property int index
                                label: modelData.label
                                detail: modelData.under || "Section"
                                icon: modelData.icon
                                chosen: index === win.pick
                                onChosenChanged: if (chosen) navList.reveal(result)
                                onPicked: win.go(modelData.where)
                            }
                        }
                        Text {
                            visible: win.finding && !win.found.length
                            Layout.fillWidth: true; Layout.margins: 10
                            text: "Nothing with that name"
                            wrapMode: Text.Wrap
                            color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize
                        }
                        Repeater {
                            model: win.finding ? [] : win.sections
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
                                        id: pageItem
                                        required property var modelData
                                        Layout.leftMargin: 14
                                        label: modelData.label
                                        icon: modelData.icon
                                        marks: win.marks[modelData.id] || 0
                                        current: win.page === modelData.id
                                        onCurrentChanged: if (current) navList.reveal(pageItem)
                                        Component.onCompleted: if (current) navList.reveal(pageItem)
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
