// TalentsPage.qml — the hero tree the best play, my closest loadout, what it has different, and builds to copy.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Quickshell

ColumnLayout {
    id: page
    readonly property var s: Store.sheet
    readonly property var t: s.talents
    readonly property var builds: (s.guide.builds ?? []).filter(b => b.for.includes(s.mode))
    property string copied: ""
    spacing: 14

    Card {
        title: "Hero talents"
        subtitle: "How many of the top 50 play each."
        Repeater {
            model: Object.keys(page.t.heroes ?? {})
            RowLayout {
                id: hero
                required property string modelData
                Layout.fillWidth: true
                Label { text: hero.modelData; font.bold: hero.modelData === page.t.hero; Layout.fillWidth: true }
                Label { text: page.t.heroes[hero.modelData] + " of 50"; color: hero.modelData === page.t.hero ? Ui.green : Ui.subtext }
            }
        }
        Label { visible: (page.s.guide.talents ?? "") !== "" && (page.s.mode === "raid" || page.s.mode === "mm"); text: "Method: " + (page.s.guide.talents ?? ""); color: Ui.subtext; Layout.fillWidth: true }
    }
    Card {
        visible: page.t.mine !== undefined
        title: "Your closest loadout: number " + (page.t.mine?.n ?? 0) + " in the list (" + (page.t.mine?.hero ?? "") + ")"
        subtitle: (page.t.mine?.lack ?? []).length + (page.t.mine?.extra ?? []).length === 0 ? "The same as the best." : "What it has different from the top 50."
        Picks { Layout.fillWidth: true; title: "They take it, you do not"; items: page.t.mine?.lack ?? [] }
        Picks { Layout.fillWidth: true; title: "You take it, almost none of them do"; items: page.t.mine?.extra ?? [] }
    }
    Card {
        visible: page.builds.length > 0
        title: "Method's builds"
        subtitle: "Copy and paste in the game: Talents, Import."
        Repeater {
            model: page.builds
            RowLayout {
                id: build
                required property var modelData
                Layout.fillWidth: true
                Label { text: build.modelData.name; Layout.fillWidth: true }
                UiButton {
                    small: true
                    label: page.copied === build.modelData.code ? "Copied" : "Copy"
                    onClicked: { Quickshell.clipboardText = build.modelData.code; page.copied = build.modelData.code }
                }
            }
        }
    }
    Card {
        title: "Most used talents"
        GridLayout {
            Layout.fillWidth: true
            columns: Math.max(1, Math.floor(page.width / 250))
            columnSpacing: 18
            rowSpacing: 6
            Repeater {
                model: page.t.top.filter(x => x.count >= 25)
                RowLayout {
                    id: tal
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: 8
                    Hint { ability: tal.modelData.name }
                    Icon { source: tal.modelData.icon; size: 26 }
                    Label { text: tal.modelData.name; Layout.fillWidth: true }
                    Label { text: tal.modelData.count; color: Ui.subtext }
                }
            }
        }
    }
}
