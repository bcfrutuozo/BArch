// StepsPage.qml — what to change first, the stats next to the top 50's, and the whole of it in Claude's words.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: page
    readonly property var s: Store.sheet
    readonly property var glyph: ({ enchant: "󰂓", gem: "󰮋", item: "󰞇", upgrade: "󰁞", stats: "󰄧" })
    // raid and Mythic+ ask for different stats: the mode's own first, the other a click away
    property string against: ""
    readonly property var references: s.references ?? []
    readonly property var aim: references.find(r => r.id === against) ?? references.find(r => r.id === s.mode) ?? references[0] ?? null
    readonly property var stats: aim ? Object.keys(aim.stats).sort((a, b) => aim.stats[b] - aim.stats[a]) : []
    onSChanged: against = ""
    spacing: 14

    Card {
        readonly property var news: Store.week && Store.week.spec === Store.mySpec && Store.week.mode === page.s.mode ? Store.week.changes : []
        visible: news.length > 0
        title: "New this week among the best"
        subtitle: "The heaviest changes since the last reset; the rest is in This week."
        Changes { items: Store.week?.changes.slice(0, 3) ?? [] }
    }

    Card {
        title: page.s.set ? "What to do first" : "No gear seen yet"
        subtitle: page.s.set ? "From what matters most to what matters least." : ""
        Label {
            visible: !page.s.set
            Layout.fillWidth: true
            text: "You have not been seen playing this yet. Do a pull with /combatlog on, or log out wearing this gear, and refresh. The other tabs already show what is recommended."
            color: Ui.subtext
        }
        Label { visible: page.s.set !== null && page.s.steps.length === 0; text: "Nothing to fix: the same as the best."; color: Ui.green }
        Repeater {
            model: page.s.steps
            RowLayout {
                id: step
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 14
                Text {
                    text: page.glyph[step.modelData.kind] ?? "•"
                    color: step.index < 3 ? Ui.accent : Ui.subtext
                    font.family: Ui.iconFont
                    font.pixelSize: 22
                    Layout.preferredWidth: 28
                    horizontalAlignment: Text.AlignHCenter
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    Label { text: step.modelData.title; font.bold: true; font.pixelSize: Ui.fontSize + 2; Layout.fillWidth: true }
                    Label { text: step.modelData.why; color: Ui.subtext; Layout.fillWidth: true }
                }
                Icon { visible: source !== ""; source: step.modelData.item?.icon ?? ""; size: 34 }
                Hint { item: Store.goalOf(step.modelData.item ?? null, 0) }
            }
        }
    }

    Card {
        visible: page.s.set !== null && page.stats.length > 0
        title: "Secondary stats"
        stackBelow: 520
        subtitle: page.aim ? "Yours and, in gray, " + page.aim.who + ". Its order: " + page.stats.join(" > ") + "." : ""
        headerItems: Repeater {
            model: page.references.length > 1 ? page.references : []
            UiButton {
                required property var modelData
                small: true
                label: modelData.label
                primary: page.aim?.id === modelData.id
                onClicked: page.against = modelData.id
            }
        }
        GridLayout {
            Layout.fillWidth: true
            columns: page.width < 520 ? 1 : 2
            columnSpacing: 28
            rowSpacing: 12
            Repeater {
                model: page.stats
                Bar {
                    required property string modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    name: modelData
                    mine: page.s.set?.stats[modelData] ?? 0
                    best: page.aim?.stats[modelData] ?? 0
                    widest: Math.max(...page.stats.map(n => Math.max(page.s.set?.stats[n] ?? 0, page.aim?.stats[n] ?? 0)))
                }
            }
        }
    }

    Card {
        title: "Full analysis"
        stackBelow: 480
        subtitle: "Claude explains your spec in the patch and each step, only from what is in this sheet. Takes about 20 seconds."
        headerItems: UiButton {
            label: Store.telling ? "Writing…" : Store.told ? "Done" : "Explain"
            icon: "󰚩"
            primary: !Store.told
            enabledBtn: !Store.telling && !Store.told
            onClicked: Store.explain()
        }
        Label { visible: Store.toldError !== ""; text: Store.toldError; color: Ui.red; Layout.fillWidth: true }
        Label { visible: Store.told !== ""; text: Store.told; textFormat: Text.MarkdownText; Layout.fillWidth: true; lineHeight: 1.15 }
    }
}
