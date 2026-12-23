// ProgressPage.qml — the nights put together (agent/wow_progress.py): each boss try by try, the mistakes that come back, and
// the arenas by the composition met.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: page
    readonly property var p: Store.progress
    readonly property bool arena: ["solo", "2v2", "3v3"].includes(Store.mode)
    readonly property var record: p?.arenas[Store.mode] ?? null
    spacing: 14
    Component.onCompleted: Store.readMine()

    function clock(s) { return Math.floor(s / 60) + ":" + String(Math.floor(s) % 60).padStart(2, "0") }
    function shortNumber(n) { return n >= 1e6 ? (n / 1e6).toFixed(2) + "M" : Math.round(n / 1000) + "k" }

    // the mistakes by how often; green when the last fights no longer have them
    component Mistakes: ColumnLayout {
        id: list
        property var items: []
        Layout.fillWidth: true
        spacing: 3
        Repeater {
            model: list.items
            RowLayout {
                id: one
                required property var modelData
                Layout.fillWidth: true
                Label { text: one.modelData.name; Layout.fillWidth: true }
                Label { text: one.modelData.count + " of " + one.modelData.of; color: Ui.subtext }
                Label {
                    visible: one.modelData.of >= 4
                    text: one.modelData.late === 0 ? "gone lately" : one.modelData.late + " of the last " + one.modelData.late_of
                    color: one.modelData.late === 0 ? Ui.green : 2 * one.modelData.late >= one.modelData.late_of ? Ui.red : Ui.yellow
                    Layout.preferredWidth: 100
                    horizontalAlignment: Text.AlignRight
                }
            }
        }
    }

    Card {
        visible: page.arena
        title: page.record ? page.record.won + " won, " + page.record.lost + " lost" : "No match kept yet"
        subtitle: page.record ? (Store.mode === "solo" ? "Each round of the Solo Shuffle counts as one." : page.record.matches + " matches kept.")
            : "Play with the combat log on: the BArch Export addon turns it on by itself in the arena."
        Mistakes { items: page.record?.mistakes ?? [] }
    }
    Card {
        visible: page.arena && page.record !== null
        title: "Against each composition"
        subtitle: "The ones met most first."
        Repeater {
            model: page.record?.versus.slice(0, 20) ?? []
            RowLayout {
                id: versus
                required property var modelData
                Layout.fillWidth: true
                spacing: 10
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Label { text: versus.modelData.vs || "Unknown"; Layout.fillWidth: true }
                    Label {
                        text: page.clock(versus.modelData.seconds) + " on average · " + versus.modelData.control + " s controlled" + (versus.modelData.died ? " · died " + versus.modelData.died + (versus.modelData.killer ? ", most to " + versus.modelData.killer : "") : "")
                        color: Ui.subtext; font.pixelSize: Ui.fontSize - 1; Layout.fillWidth: true
                    }
                }
                Label { text: versus.modelData.won + "–" + versus.modelData.lost; font.bold: true; color: versus.modelData.won > versus.modelData.lost ? Ui.green : versus.modelData.won < versus.modelData.lost ? Ui.red : Ui.text }
            }
        }
    }
    Card {
        visible: page.arena && page.record !== null
        title: "The last matches"
        Repeater {
            model: page.record?.last ?? []
            ColumnLayout {
                id: match
                required property var modelData
                Layout.fillWidth: true
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: match.modelData.vs; Layout.fillWidth: true }
                    Label { text: match.modelData.won === null ? "—" : match.modelData.won ? "Won" : "Lost"; color: match.modelData.won ? Ui.green : Ui.red }
                    Label { text: page.clock(match.modelData.seconds); color: Ui.subtext }
                }
                Label { text: match.modelData.tips[0]; color: Ui.subtext; font.pixelSize: Ui.fontSize - 1; Layout.fillWidth: true }
            }
        }
    }

    Card {
        visible: !page.arena
        title: page.p === null ? "Reading…" : page.p.fights ? "What comes back" : "No boss fight kept yet"
        subtitle: page.p?.fights ? "The mistakes of the last " + page.p.fights + " boss fights, and whether the later half still has them." : "They are read from the combat log while the game is open on Linux."
        Mistakes { items: page.p?.mistakes ?? [] }
    }
    Repeater {
        model: page.arena ? [] : page.p?.bosses ?? []
        Card {
            id: boss
            required property var modelData
            readonly property var b: modelData
            property int picked: b.fights.length - 1
            readonly property var fight: b.fights[picked] ?? null
            title: b.boss
            subtitle: [b.difficulty, b.spec, b.tries + (b.tries === 1 ? " try" : " tries"), b.kills ? b.kills + (b.kills === 1 ? " kill" : " kills") : b.closest !== null ? "closest at " + b.closest + "%" : "",
                "best " + page.shortNumber(b.best) + (b.healer ? " healing" : " damage"), b.fastest ? "fastest " + page.clock(b.fastest) : ""].filter(x => x).join(" · ")

            // one column a try: as high as the boss's health taken; the one under the mouse is told below
            Row {
                id: tries
                Layout.fillWidth: true
                Layout.preferredHeight: 74
                visible: boss.b.fights.length > 1
                spacing: 3
                Repeater {
                    model: boss.b.fights
                    Item {
                        id: bar
                        required property var modelData
                        required property int index
                        width: Math.min(34, (tries.width - 3 * (boss.b.fights.length - 1)) / boss.b.fights.length)
                        height: 74
                        Rectangle { anchors { fill: parent } radius: 4; color: bar.index === boss.picked ? Ui.faint : "transparent" }
                        Rectangle {
                            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                            height: Math.max(3, parent.height * (bar.modelData.kill ? 1 : 1 - (bar.modelData.left ?? 100) / 100))
                            radius: 4
                            color: bar.modelData.kill ? Ui.green : Ui.accent
                            opacity: bar.index === boss.picked ? 1 : 0.65
                        }
                        HoverHandler { onHoveredChanged: if (hovered) boss.picked = bar.index }
                    }
                }
            }
            Label {
                visible: boss.fight !== null
                text: boss.fight ? new Date(boss.fight.start * 1000).toLocaleDateString(Qt.locale("en_US"), "MMMM d") + ": " + (boss.fight.kill ? "kill" : boss.fight.left !== null ? "wipe at " + boss.fight.left + "%" : "wipe") + " in " + page.clock(boss.fight.seconds)
                    + ", " + page.shortNumber(boss.fight.score) + " (#" + boss.fight.rank + " of " + boss.fight.of + "), " + boss.fight.dead + (boss.fight.dead === 1 ? " death" : " deaths") + (boss.fight.died ? ", one was yours" : "") : ""
                Layout.fillWidth: true
            }
            Label { visible: boss.fight !== null; text: boss.fight?.tips.join(" ") ?? ""; color: Ui.subtext; Layout.fillWidth: true }
            Mistakes { visible: boss.b.tries >= 4; items: boss.b.mistakes }
        }
    }
}
