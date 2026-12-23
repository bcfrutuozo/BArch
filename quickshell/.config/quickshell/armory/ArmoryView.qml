// ArmoryView.qml — all of the Armory's window: the character, its specs and the modes on the left, the tabs beside them. What
// it shows is worked out by agent/wow_armory.py. The window around it is control/qml/armory/Main.qml, the same program on Linux and Windows (`barch armory`).

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as C      // has a Label of its own
import QtQuick.Layouts

Rectangle {
    id: root

    property string page: "steps"
    readonly property var pages: [{ id: "steps", label: "Summary" }, { id: "gear", label: "Gear" },
        { id: "sim", label: "Simulation" }, { id: "shop", label: "Enchants, gems, consumables" }, { id: "talents", label: "Talents" }, { id: "patch", label: "The spec in the patch" }]
    readonly property var s: Store.sheet
    color: Ui.base

    // "raid", "raid/gear" or "": the mode, the tab; opening asks the character's page again
    function open(where) {
        const [mode, tab] = where.split("/")
        if (pages.some(p => p.id === tab)) page = tab
        if (Store.modes.some(m => m.id === mode)) Store.choose("mode", mode)
        Store.load(true)
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 250
            color: Ui.raised
            ColumnLayout {
                anchors { fill: parent; margins: 14 }
                spacing: 4
                RowLayout {
                    spacing: 12
                    Icon { source: root.s?.character.avatar ?? ""; size: 60; edge: Ui.accent }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Label { text: root.s?.character.name ?? "Armory"; font.pixelSize: Ui.fontSize + 6; font.bold: true; Layout.fillWidth: true }
                        Label { text: root.s ? root.s.character.realm + " · " + root.s.character.level : ""; color: Ui.subtext }
                    }
                }
                Label { visible: text !== ""; text: root.s?.character.guild ?? ""; color: Ui.subtext; Layout.topMargin: 4; Layout.fillWidth: true }

                Label { text: "Spec"; color: Ui.subtext; Layout.topMargin: 14 }
                Repeater {
                    model: root.s?.specs ?? []
                    Rectangle {
                        id: spec
                        required property var modelData
                        readonly property bool current: root.s?.spec === modelData.id
                        Layout.fillWidth: true
                        implicitHeight: 38
                        radius: Ui.radius
                        color: current ? Ui.surface : sm.containsMouse ? Ui.faint : "transparent"
                        RowLayout {
                            anchors { fill: parent; leftMargin: 8; rightMargin: 8 }
                            spacing: 10
                            Icon { source: spec.modelData.icon; size: 26 }
                            Label { text: spec.modelData.name; color: spec.current ? Ui.accent : Ui.text; Layout.fillWidth: true }
                            Badge { visible: root.s?.character.now === spec.modelData.id; text: "in use"; tint: Ui.green }
                        }
                        MouseArea { id: sm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Store.choose("spec", spec.modelData.id) }
                    }
                }

                Label { text: "Mode"; color: Ui.subtext; Layout.topMargin: 14 }
                Repeater {
                    model: Store.modes
                    Rectangle {
                        id: mode
                        required property var modelData
                        readonly property bool current: Store.mode === modelData.id
                        readonly property int score: root.s?.character[modelData.id] ?? 0
                        Layout.fillWidth: true
                        implicitHeight: 34
                        radius: Ui.radius
                        color: current ? Ui.surface : mm.containsMouse ? Ui.faint : "transparent"
                        RowLayout {
                            anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                            spacing: 10
                            Text { text: mode.modelData.icon; color: mode.current ? Ui.accent : Ui.subtext; font.family: Ui.iconFont; font.pixelSize: 16; Layout.preferredWidth: 20; horizontalAlignment: Text.AlignHCenter }
                            Label { text: mode.modelData.label; color: mode.current ? Ui.accent : Ui.text; Layout.fillWidth: true }
                            Label { visible: mode.score > 0; text: mode.score; color: Ui.subtext }
                        }
                        MouseArea { id: mm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Store.choose("mode", mode.modelData.id) }
                    }
                }

                Label { visible: raids.count > 0; text: "Progress"; color: Ui.subtext; Layout.topMargin: 14 }
                Repeater {
                    id: raids
                    model: (root.s?.character.raids ?? []).filter(r => r.best !== "")
                    Label {
                        required property var modelData
                        text: modelData.name + "\n" + modelData.best
                        font.pixelSize: Ui.fontSize
                        Layout.fillWidth: true
                    }
                }
                Item { Layout.fillHeight: true }
                Repeater {
                    model: (root.s?.characters ?? []).filter(c => c.id !== root.s?.character.id).slice(0, 4)
                    Rectangle {
                        id: other
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 28
                        radius: Ui.radius
                        color: om.containsMouse ? Ui.faint : "transparent"
                        Label { anchors { verticalCenter: parent.verticalCenter; left: parent.left; leftMargin: 10 } text: "See " + other.modelData.name; color: Ui.subtext }
                        MouseArea { id: om; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Store.choose("who", other.modelData.id) }
                    }
                }
            }
        }
        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Ui.surface }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 18
                Layout.bottomMargin: 8
                spacing: 6
                Repeater {
                    model: root.pages
                    Rectangle {
                        id: tab
                        required property var modelData
                        readonly property bool current: root.page === modelData.id
                        implicitWidth: tl.implicitWidth + 26
                        implicitHeight: 34
                        radius: Ui.radius
                        color: current ? Ui.surface : tm.containsMouse ? Ui.faint : "transparent"
                        Label { id: tl; anchors.centerIn: parent; text: tab.modelData.label; color: tab.current ? Ui.accent : Ui.text; wrapMode: Text.NoWrap }
                        MouseArea { id: tm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { root.page = tab.modelData.id; flick.contentY = 0 } }
                    }
                }
                Item { Layout.fillWidth: true }
                UiButton { label: Store.busy ? "Loading…" : "Refresh"; icon: "󰑐"; enabledBtn: !Store.busy; onClicked: Store.load(true) }
            }
            Label {
                Layout.leftMargin: 20; Layout.rightMargin: 20; Layout.bottomMargin: 8
                Layout.fillWidth: true
                visible: root.s !== null || Store.error !== ""
                color: Store.error !== "" ? Ui.red : Ui.subtext
                text: Store.error !== "" ? Store.error
                    : root.s?.set ? "Item level " + root.s.set.ilvl + " · gear seen " + Store.when(root.s.set.at) + (root.s.set.from === "log" ? ", at the last pull" : ", at your last logout")
                    : "Showing only what is recommended for this spec and mode."
            }
            Flickable {
                id: flick
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentHeight: body.implicitHeight + 36
                boundsBehavior: Flickable.StopAtBounds
                C.ScrollBar.vertical: C.ScrollBar {}
                opacity: Store.busy && root.s !== null ? 0.5 : 1
                Loader {
                    id: body
                    x: 18
                    width: flick.width - 36
                    active: root.s !== null
                    sourceComponent: root.page === "gear" ? gearC : root.page === "sim" ? simC : root.page === "shop" ? shopC : root.page === "talents" ? talentsC : root.page === "patch" ? patchC : stepsC
                }
                Component { id: stepsC; StepsPage {} }
                Component { id: gearC; GearPage {} }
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
                text: "Sources: the official WoW site, your combat log, murlok.io (" + (root.s?.best.updated || "no date") + "), Method (" + (root.s?.guide.date || "no date") + "), Wowhead, SimulationCraft."
            }
        }
    }
    Label { anchors.centerIn: parent; visible: root.s === null && Store.busy; text: "Looking for your character…"; color: Ui.subtext; font.pixelSize: 18 }
}
