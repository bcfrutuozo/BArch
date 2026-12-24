// ArmoryView.qml — all of the Armory's window: the character, its specs and the modes on the left, the tabs beside them. What
// it shows is worked out by agent/wow_armory.py. The window around it is control/qml/armory/Main.qml, the same program on Linux and Windows (`barch armory`).

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as C      // has a Label of its own
import QtQuick.Layouts

Rectangle {
    id: root

    property string page: "steps"
    readonly property var pages: [{ id: "steps", label: "Summary", icon: "󰄬" }, { id: "live", label: "Live", icon: "󰀃" }, { id: "week", label: "This week", icon: "󰃭" }, { id: "mine", label: "My week", icon: "󰃯" }, { id: "progress", label: "Progress", icon: "󰄪" }, { id: "gear", label: "Gear", icon: "󰒘" },
        { id: "sim", label: "Simulation", icon: "󰃬" }, { id: "shop", label: "Consumables", icon: "󰂖" }, { id: "talents", label: "Talents", icon: "󰙅" }, { id: "patch", label: "The spec in the patch", icon: "󰈙" }, { id: "collection", label: "Collection", icon: "󰩘" }]
    readonly property var s: Store.sheet
    // narrow: the side bar stays closed and opens over the page
    readonly property bool narrow: width < 860
    readonly property int wide: 236
    readonly property int closed: 62
    readonly property int beside: narrow || !Store.sideOpen ? closed : wide
    readonly property int pane: width - beside                  // what is left for the page
    readonly property bool tight: pane < 900                    // the tabs closer together, Refresh only its glyph
    readonly property bool slim: pane < 700                     // the tabs too are only their glyphs
    readonly property int least: 340                            // a page narrower than this scrolls sideways
    property bool peek: false
    onNarrowChanged: peek = false
    color: Ui.base

    // "raid", "raid/gear" or "": the mode, the tab; opening asks the character's page again
    function open(where) {
        const [mode, tab] = where.split("/")
        if (pages.some(p => p.id === tab)) page = tab
        if (Store.modes.some(m => m.id === mode)) Store.choose("mode", mode)
        Store.load(true)
        Store.readMine()
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Item { Layout.fillHeight: true; Layout.preferredWidth: root.beside }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: root.slim ? 10 : 18
                Layout.bottomMargin: 8
                spacing: root.slim ? 2 : 6
                // never wider than its place, or it would push the whole page out of the window: what does not fit scrolls
                Flickable {
                    id: strip
                    Layout.fillWidth: true
                    implicitHeight: tabs.implicitHeight
                    contentWidth: tabs.implicitWidth
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    onWidthChanged: contentX = Math.max(0, Math.min(contentX, contentWidth - width))
                    WheelHandler {
                        enabled: strip.contentWidth > strip.width
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        onWheel: e => strip.contentX = Math.max(0, Math.min(strip.contentWidth - strip.width, strip.contentX - (e.angleDelta.x || e.angleDelta.y) / 2))
                    }
                    Row {
                        id: tabs
                        spacing: root.slim ? 2 : 6
                        Repeater {
                            model: root.pages
                            Rectangle {
                                id: tab
                                required property var modelData
                                readonly property bool current: root.page === modelData.id
                                // the open tab is always in sight
                                function show() { if (current) strip.contentX = Math.max(0, Math.min(x, Math.max(strip.contentX, x + width - strip.width))) }
                                onCurrentChanged: Qt.callLater(show)
                                onXChanged: Qt.callLater(show)
                                onWidthChanged: Qt.callLater(show)
                                implicitWidth: tl.implicitWidth + (root.tight ? 18 : 26)
                                implicitHeight: 34
                                radius: Ui.radius
                                color: current ? Ui.surface : tm.containsMouse ? Ui.faint : "transparent"
                                Label { id: tl; anchors.centerIn: parent; text: root.slim && !tab.current ? tab.modelData.icon : tab.modelData.label; font.family: root.slim && !tab.current ? Ui.iconFont : Ui.font; font.pixelSize: root.slim && !tab.current ? 18 : Ui.fontSize + 1; color: tab.current ? Ui.accent : Ui.text; wrapMode: Text.NoWrap }
                                MouseArea { id: tm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { root.page = tab.modelData.id; flick.contentY = 0; flick.contentX = 0 } }
                                Tip { text: root.slim && !tab.current ? tab.modelData.label : ""; when: tm.containsMouse; delay: 250 }
                            }
                        }
                    }
                }
                UiButton { label: root.tight ? "" : Store.busy ? "Loading…" : "Refresh"; tooltip: root.tight ? "Refresh" : ""; icon: "󰑐"; enabledBtn: !Store.busy; onClicked: { Store.load(true); Store.readMine(); if (root.page === "live") Store.watchLive() } }
            }
            Label {
                Layout.leftMargin: 20; Layout.rightMargin: 20; Layout.bottomMargin: 8
                Layout.fillWidth: true
                visible: root.page !== "live" && (root.s !== null || Store.error !== "")
                color: Store.error !== "" ? Ui.red : Ui.subtext
                text: Store.error !== "" ? Store.error
                    : root.s?.set ? "Item level " + root.s.set.ilvl + " · gear seen " + Store.when(root.s.set.at) + (root.s.set.from === "game" ? ", from the game" : root.s.set.from === "log" ? ", at the last pull" : ", at your last logout")
                    : "Showing only what is recommended for this spec and mode."
            }
            Flickable {
                id: flick
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: Math.max(width, root.least + 2 * body.x)
                contentHeight: body.implicitHeight + 36
                boundsBehavior: Flickable.StopAtBounds
                C.ScrollBar.vertical: C.ScrollBar {}
                C.ScrollBar.horizontal: C.ScrollBar { policy: flick.contentWidth > flick.width ? C.ScrollBar.AlwaysOn : C.ScrollBar.AlwaysOff }
                WheelHandler {                                  // Shift and the wheel: sideways
                    enabled: flick.contentWidth > flick.width
                    acceptedModifiers: Qt.ShiftModifier
                    onWheel: e => flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, flick.contentX - (e.angleDelta.x || e.angleDelta.y) / 2))
                }
                opacity: Store.busy && root.s !== null && root.page !== "live" ? 0.5 : 1
                Loader {
                    id: body
                    x: root.slim ? 10 : 18
                    width: flick.contentWidth - 2 * x
                    sourceComponent: root.page === "live" ? liveC : root.s === null ? null : root.page === "gear" ? gearC : root.page === "week" ? weekC : root.page === "mine" ? mineC : root.page === "progress" ? progressC : root.page === "collection" ? collectionC : root.page === "sim" ? simC : root.page === "shop" ? shopC : root.page === "talents" ? talentsC : root.page === "patch" ? patchC : stepsC
                }
                Component { id: stepsC; StepsPage {} }
                Component { id: liveC; LivePage {} }
                Component { id: gearC; GearPage {} }
                Component { id: weekC; WeekPage {} }
                Component { id: mineC; MinePage {} }
                Component { id: progressC; ProgressPage {} }
                Component { id: collectionC; CollectionPage {} }
                Component { id: simC; SimPage {} }
                Component { id: shopC; PatchPage { shopping: true } }
                Component { id: talentsC; TalentsPage {} }
                Component { id: patchC; PatchPage {} }
            }
            Label {
                Layout.margins: 10; Layout.leftMargin: 20
                Layout.fillWidth: true
                visible: root.s !== null
                color: Ui.overlay
                font.pixelSize: Ui.fontSize - 2
                text: "Sources: the official WoW site, your combat log, murlok.io (" + (root.s?.best.updated || "no date") + "), Method (" + (root.s?.guide.date || "no date") + "), Wowhead, SimulationCraft" + (root.s?.raiders ? ", Warcraft Logs" : "") + "."
            }
        }
    }
    MouseArea { anchors.fill: parent; visible: root.peek; onClicked: root.peek = false }
    Side {
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        open: root.narrow ? root.peek : Store.sideOpen
        width: open ? root.wide : root.closed
        onToggled: root.narrow ? root.peek = !root.peek : Store.setSide(!Store.sideOpen)
        onChosen: root.peek = false
    }
    HintCard {}
    Label { anchors.centerIn: parent; visible: root.s === null && Store.busy && root.page !== "live"; text: "Looking for your character…"; color: Ui.subtext; font.pixelSize: 18 }
}
