pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// one game on Windows next to the same game on Linux, kernel by kernel: all its sessions put together
ScrollView {
    id: page
    readonly property var g: Store.compared
    readonly property var rows: g ? g[Store.by] : []
    readonly property var mine: Store.sessions.filter(s => g && s.game === g.game && s.frames > 0).slice().reverse()
    readonly property real top_: Math.max(1, ...rows.map(r => r.fps))
    function best(key, least) { const v = rows.map(r => r[key]).filter(x => x !== null && x !== undefined); return rows.length > 1 && v.length ? (least ? Math.min(...v) : Math.max(...v)) : NaN }
    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    component Cell: Text {
        property bool head: false
        property bool win: false
        Layout.preferredWidth: 74
        horizontalAlignment: Text.AlignRight
        color: head ? Ui.subtext : Ui.text
        font.family: Ui.font; font.pixelSize: head ? Ui.fontSize - 2 : Ui.fontSize; font.bold: win
    }

    ColumnLayout {
        width: page.availableWidth
        spacing: 12
        Card {
            Layout.margins: 12; Layout.bottomMargin: 0
            stackBelow: 620
            title: page.g ? page.g.game : "Nothing to compare yet"
            subtitle: page.g ? "every session together, the newest system first; the best frames in bold" : "play a game for a minute on each system"
            headerItems: [
                UiCombo { visible: Store.games.length > 1; implicitWidth: 230; entries: Store.games.map(x => ({ label: x.game, value: x.game })); value: Store.game; onPicked: v => Store.game = v },
                UiButton { label: "Each kernel"; small: true; primary: Store.by === "kernel"; onClicked: Store.by = "kernel" },
                UiButton { label: "Windows × Linux"; small: true; primary: Store.by === "system"; onClicked: Store.by = "system" }
            ]
            RowLayout {
                visible: page.rows.length > 0
                Layout.fillWidth: true
                spacing: 8
                Cell { head: true; Layout.preferredWidth: 220; horizontalAlignment: Text.AlignLeft; text: "System" }
                Cell { head: true; Layout.fillWidth: true; horizontalAlignment: Text.AlignLeft; text: "Average FPS" }
                Repeater { model: ["1% low", "0.1% low", "Hitches/h", "CPU cores", "Memory", "GPU", "Power"]; Cell { required property var modelData; head: true; text: modelData } }
            }
            Repeater {
                model: page.rows
                ColumnLayout {
                    id: r
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 6
                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Ui.surface }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        ColumnLayout {
                            Layout.preferredWidth: 220; Layout.maximumWidth: 220
                            spacing: 1
                            RowLayout {
                                spacing: 6
                                Text { text: Store.systemIcon(r.modelData.system); color: Store.tint(r.modelData.system); font.family: Ui.iconFont; font.pixelSize: Ui.fontSize + 1 }
                                Text { Layout.fillWidth: true; text: r.modelData.name; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize; font.bold: true; elide: Text.ElideRight }
                            }
                            Text {
                                text: Store.lasted(r.modelData.seconds) + " in " + r.modelData.sessions + (r.modelData.sessions === 1 ? " session" : " sessions")
                                color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3
                            Text {
                                text: Store.n(r.modelData.fps, 1) + (r.modelData.sessions > 1 ? "   (sessions from " + Store.n(r.modelData.fps_from) + " to " + Store.n(r.modelData.fps_to) + ")" : "")
                                color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize; font.bold: r.modelData.fps === page.best("fps", false)
                            }
                            Item {
                                Layout.fillWidth: true; implicitHeight: 8
                                Rectangle { height: parent.height; radius: 4; width: Math.max(4, parent.width * r.modelData.fps / page.top_); color: Store.tint(r.modelData.system) }
                            }
                        }
                        Cell { text: Store.n(r.modelData.low1); win: r.modelData.low1 === page.best("low1", false) }
                        Cell { text: Store.n(r.modelData.low01); win: r.modelData.low01 === page.best("low01", false) }
                        Cell { text: Store.n(r.modelData.hitches_hour); win: r.modelData.hitches_hour === page.best("hitches_hour", true) }
                        Cell { text: Store.n(r.modelData.cpu, 1) }
                        Cell { text: Store.gb(r.modelData.ram) }
                        Cell { text: r.modelData.gpu === null ? "—" : Store.n(r.modelData.gpu) + "%" }
                        Cell { text: r.modelData.watts === null ? "—" : Store.n(r.modelData.watts) + " W" }
                    }
                }
            }
            Repeater {
                model: page.g ? page.g.differences : []
                RowLayout {
                    id: diff
                    required property var modelData
                    Layout.fillWidth: true
                    Text { text: "󰀦"; color: Ui.yellow; font.family: Ui.iconFont; font.pixelSize: Ui.fontSize }
                    Text { Layout.fillWidth: true; text: "Not alike in " + diff.modelData; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1; wrapMode: Text.Wrap }
                }
            }
            Text {
                Layout.fillWidth: true
                visible: page.rows.length > 0
                text: "Everyday play is never the same scene twice: a difference smaller than the spread of one system's own sessions says nothing."
                color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2; wrapMode: Text.Wrap
            }
        }
        Card {
            Layout.margins: 12; Layout.topMargin: 0
            visible: page.mine.length > 1
            title: "Session by session"
            subtitle: "average FPS of each, the oldest on the left, in the color of its system; a click opens it"
            headerItems: [ Badge { text: "Windows"; tint: Store.tint("windows") }, Badge { text: "Linux"; tint: Store.tint("linux") } ]
            Row {
                id: strip
                readonly property var shown: page.mine.slice(-60)
                readonly property real most: Math.max(1, ...shown.map(s => s.fps))
                readonly property real slot: Math.min(64, width / Math.max(1, shown.length))
                Layout.fillWidth: true
                Layout.preferredHeight: 190
                Repeater {
                    model: strip.shown
                    Item {
                        id: bar
                        required property var modelData
                        width: strip.slot; height: 190
                        Rectangle {
                            id: fill
                            anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
                            width: Math.max(2, Math.min(40, parent.width - 4))
                            height: Math.max(4, 166 * bar.modelData.fps / strip.most)
                            radius: Math.min(4, width / 2)
                            color: Store.tint(bar.modelData.system)
                            opacity: over.containsMouse ? 1 : 0.8
                        }
                        Text {
                            anchors { bottom: fill.top; bottomMargin: 3; horizontalCenter: parent.horizontalCenter }
                            visible: strip.slot > 26
                            text: Store.n(bar.modelData.fps)
                            color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2
                        }
                        MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { Store.pick(bar.modelData.id); Store.navigate("sessions") } }
                        Tip { text: Store.n(bar.modelData.fps, 1) + " FPS  ·  1% low " + Store.n(bar.modelData.low1) + "  ·  " + Store.systemOf(bar.modelData) + "  ·  " + Store.day(bar.modelData.began); when: over.containsMouse }
                    }
                }
            }
        }
    }
}
