// Side.qml — the left of the window: my characters, the specs, the modes and the progress. Closed, the same as pictures, with
// their words on the mouse.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Rectangle {
    id: side
    property bool open: true
    readonly property var s: Store.sheet
    readonly property var raids: (s?.character.raids ?? []).filter(r => r.best !== "")
    // the raid's number under its mode: the one with the most bosses
    readonly property var main: raids.reduce((a, r) => !a || bosses(r) >= bosses(a) ? r : a, null)
    signal toggled()
    signal chosen()
    color: Ui.raised
    clip: true

    function bosses(r) { return +(r.best.split(" ")[0].split("/")[1] ?? 0) }
    function tone(best) { return /Mythic/.test(best) ? "#ff8000" : /Heroic/.test(best) ? "#c45cff" : Ui.accent }

    // one line: a picture or a glyph, and beside it its words when open
    component Entry: Rectangle {
        id: entry
        property bool current: false
        property string tip: ""
        default property alias inside: line.data
        signal clicked()
        Layout.fillWidth: true
        implicitHeight: Math.max(36, line.implicitHeight + 8)
        radius: Ui.radius
        color: current ? Ui.surface : mouse.containsMouse ? Ui.faint : "transparent"
        RowLayout {
            id: line
            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; leftMargin: side.open ? 8 : 0; rightMargin: side.open ? 8 : 0 }
            spacing: 10
        }
        MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: entry.clicked() }
        Tip { text: side.open ? "" : entry.tip; when: mouse.containsMouse; delay: 250; x: entry.width + 8; y: (entry.height - height) / 2 }
    }
    component Title: Label {
        visible: side.open
        color: Ui.subtext
        font.pixelSize: Ui.fontSize - 1
        Layout.topMargin: 10
        Layout.leftMargin: 8
    }
    component Rule: Rectangle { visible: !side.open; Layout.fillWidth: true; Layout.margins: 6; implicitHeight: 1; color: Ui.surface }

    Flickable {
        anchors { fill: parent; margins: 8 }
        contentHeight: col.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ColumnLayout {
            id: col
            width: parent.width
            spacing: 3

            Entry {
                tip: "Show the names"
                onClicked: side.toggled()
                Text { text: side.open ? "󰅁" : "󰅂"; color: Ui.subtext; font.family: Ui.iconFont; font.pixelSize: 20; Layout.fillWidth: !side.open; horizontalAlignment: Text.AlignHCenter }
                Label { visible: side.open; text: "WoW Armory"; font.bold: true; Layout.fillWidth: true }
            }

            Title { text: "Characters" }
            Repeater {
                model: side.s?.characters ?? []
                Entry {
                    id: who
                    required property var modelData
                    readonly property string about: [modelData.level ? modelData.level : "", modelData.spec, modelData.class].filter(x => x).join(" ")
                    current: side.s?.character.id === modelData.id
                    tip: modelData.name + (about ? " · " + about : "")
                    onClicked: { Store.choose("who", modelData.id); side.chosen() }
                    Rectangle {
                        implicitWidth: 42; implicitHeight: 42
                        radius: 8
                        color: Ui.sunken
                        border.width: 2
                        border.color: who.current ? Ui.accent : Ui.surface
                        Layout.alignment: Qt.AlignCenter
                        Layout.fillWidth: false
                        Label { anchors.centerIn: parent; text: who.modelData.name[0]; font.bold: true; color: Ui.subtext }
                        Image { anchors { fill: parent; margins: 2 } source: who.modelData.avatar ?? ""; asynchronous: true; fillMode: Image.PreserveAspectCrop }
                    }
                    ColumnLayout {
                        visible: side.open
                        Layout.fillWidth: true
                        spacing: 0
                        Label { text: who.modelData.name; font.bold: who.current; color: who.current ? Ui.accent : Ui.text; Layout.fillWidth: true }
                        Label { visible: text !== ""; text: who.about; color: Ui.subtext; font.pixelSize: Ui.fontSize - 1; wrapMode: Text.NoWrap; elide: Text.ElideRight; Layout.fillWidth: true }
                    }
                }
            }

            Rule {}
            Title { text: "Spec" }
            Repeater {
                model: side.s?.specs ?? []
                Entry {
                    id: spec
                    required property var modelData
                    readonly property bool used: side.s?.character.now === modelData.id
                    current: side.s?.spec === modelData.id
                    tip: modelData.name + (used ? " (in use)" : "")
                    onClicked: { Store.choose("spec", modelData.id); side.chosen() }
                    Icon { source: spec.modelData.icon; size: 30; edge: spec.current ? Ui.accent : spec.used ? Ui.green : Ui.surface; Layout.alignment: Qt.AlignCenter }
                    Label { visible: side.open; text: spec.modelData.name; color: spec.current ? Ui.accent : Ui.text; Layout.fillWidth: true }
                    Badge { visible: side.open && spec.used; text: "in use"; tint: Ui.green }
                }
            }

            Rule {}
            Title { text: "Mode" }
            Repeater {
                model: Store.modes
                Entry {
                    id: mode
                    required property var modelData
                    readonly property string score: modelData.id === "raid" ? side.main?.best.split(" ")[0] ?? "" : String(side.s?.character[modelData.id] || "")
                    current: Store.mode === modelData.id
                    tip: modelData.label + (score ? " · " + score : "")
                    onClicked: { Store.choose("mode", modelData.id); side.chosen() }
                    ColumnLayout {
                        spacing: 0
                        Layout.preferredWidth: 30
                        Layout.alignment: Qt.AlignCenter
                        Text { text: mode.modelData.icon; color: mode.current ? Ui.accent : Ui.subtext; font.family: Ui.iconFont; font.pixelSize: 18; Layout.alignment: Qt.AlignHCenter }
                        Label { visible: !side.open; text: mode.score || mode.modelData.tag; color: mode.current ? Ui.accent : Ui.subtext; font.pixelSize: 10; wrapMode: Text.NoWrap; Layout.alignment: Qt.AlignHCenter }
                    }
                    Label { visible: side.open; text: mode.modelData.label; color: mode.current ? Ui.accent : Ui.text; Layout.fillWidth: true }
                    Label { visible: side.open && mode.score !== ""; text: mode.score; color: Ui.subtext }
                }
            }

            Rule { opacity: side.raids.length > 0 ? 1 : 0 }
            Title { visible: side.open && side.raids.length > 0; text: "Raid progress" }
            Repeater {
                model: side.raids
                ColumnLayout {
                    id: raid
                    required property var modelData
                    readonly property string number: modelData.best.split(" ")[0]
                    readonly property string level: modelData.best.split(" ").slice(1).join(" ")
                    readonly property color tint: side.tone(modelData.best)
                    Layout.fillWidth: true
                    Layout.leftMargin: side.open ? 8 : 2
                    Layout.rightMargin: side.open ? 8 : 2
                    Layout.topMargin: 5
                    spacing: 3
                    Label { visible: side.open; text: raid.modelData.name; Layout.fillWidth: true }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: raid.number + (side.open ? "" : " " + raid.level[0]); color: raid.tint; font.bold: true; font.pixelSize: side.open ? Ui.fontSize : 11; wrapMode: Text.NoWrap; Layout.fillWidth: true; horizontalAlignment: side.open ? Text.AlignLeft : Text.AlignHCenter }
                        Label { visible: side.open; text: raid.level; color: Ui.subtext; font.pixelSize: Ui.fontSize - 1 }
                    }
                    Rectangle {
                        id: track
                        Layout.fillWidth: true
                        implicitHeight: 4
                        radius: 2
                        color: Ui.sunken
                        Rectangle { width: track.width * (+raid.number.split("/")[0]) / Math.max(1, side.bosses(raid.modelData)); height: 4; radius: 2; color: raid.tint }
                    }
                    HoverHandler { id: over }
                    Tip { text: side.open ? "" : raid.modelData.name + " · " + raid.modelData.best; when: over.hovered; delay: 250; x: raid.width + 8 }
                }
            }
        }
    }
    Rectangle { anchors { right: parent.right; top: parent.top; bottom: parent.bottom } width: 1; color: Ui.surface }
}
