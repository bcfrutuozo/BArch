// StepsPage.qml — what to change first, the stats next to the top 50's, and the whole of it in Claude's words.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: page
    readonly property var s: Store.sheet
    readonly property var glyph: ({ enchant: "󰂓", gem: "󰮋", item: "󰞇", upgrade: "󰁞", stats: "󰄧" })
    readonly property var stats: (s.best.order ?? []).filter(n => s.best.stats && s.best.stats[n])
    spacing: 14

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
            }
        }
    }

    Card {
        visible: page.s.set !== null && page.stats.length > 0
        title: "Secondary stats"
        subtitle: "Yours and, in gray, the average of the top 50" + (page.s.mode === "raid" ? " in Mythic+" : "") + ". Their order: " + page.stats.join(" > ") + "."
        GridLayout {
            Layout.fillWidth: true
            columns: 2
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
                    best: page.s.best.stats[modelData].rating
                    widest: Math.max(...page.stats.map(n => Math.max(page.s.set?.stats[n] ?? 0, page.s.best.stats[n].rating)))
                }
            }
        }
    }

    Card {
        title: "Full analysis"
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
