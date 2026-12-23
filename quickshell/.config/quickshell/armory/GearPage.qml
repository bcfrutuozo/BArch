// GearPage.qml — each slot: what is on, its enchantment and gems, and what the best wear there.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: page
    readonly property var s: Store.sheet
    readonly property var quality: ["#9d9d9d", "#ffffff", "#1eff00", "#0070dd", "#a335ee", "#ff8000", "#e6cc80", "#e6cc80"]
    readonly property var mark: ({ ok: Ui.green, other: Ui.yellow, missing: Ui.red, optional: Ui.subtext, none: Ui.subtext })
    readonly property var worn: s.rows.filter(r => r.item).map(r => r.item.id)
    spacing: 8

    Repeater {
        model: page.s.rows
        Rectangle {
            id: row
            required property var modelData
            readonly property var it: modelData.item
            // never what is on already, in the other ring or trinket either
            readonly property var goal: modelData.top.find(t => !page.worn.includes(t.id)) ?? null
            Layout.fillWidth: true
            implicitHeight: line.implicitHeight + 20
            radius: Ui.cardRadius
            color: Ui.raised
            border.width: 1
            border.color: Ui.surface
            GridLayout {
                id: line
                readonly property bool stacked: row.width < 640
                columns: stacked ? 2 : 4
                columnSpacing: 12
                rowSpacing: 6
                anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 12 }
                Icon { source: row.it?.icon ?? ""; size: 44; edge: row.it ? page.quality[row.it.quality] ?? Ui.surface : Ui.surface; Hint { item: Store.pieceOf(row.it) } }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 5
                    spacing: 1
                    Label { text: row.modelData.label + (row.it ? "  ·  " + row.it.ilvl + (row.it.track ? "  ·  " + row.it.track[0] + " " + row.it.track[1] + "/" + row.it.track[2] : "") : ""); color: Ui.subtext; font.pixelSize: Ui.fontSize - 1 }
                    Label { text: row.it ? row.it.name : "—"; font.bold: true; Layout.fillWidth: true; Hint { item: Store.pieceOf(row.it) } }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 5
                    Layout.column: line.stacked ? 1 : 2
                    Layout.row: line.stacked ? 1 : 0
                    spacing: 2
                    Label {
                        readonly property var e: row.modelData.enchant ?? null
                        visible: e !== null && (e.mine !== "" || e.state === "missing" || e.state === "optional")
                        Layout.fillWidth: true
                        text: !e ? "" : e.state === "missing" ? "No enchantment" : e.mine === "" ? "Enchantment optional" : e.mine.replace(/^Enchant [\w ]+? - /, "")
                        color: e ? page.mark[e.state] : Ui.subtext
                        Hint { item: Store.goalOf(row.modelData.enchants.find(x => x.name === parent.e?.mine) ?? null, 0) }
                    }
                    Repeater {
                        model: row.modelData.gems ?? []
                        RowLayout {
                            id: gem
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 6
                            Hint { item: gem.modelData }
                            Icon { source: gem.modelData.icon; size: 18 }
                            Label { text: gem.modelData.name; color: page.mark[gem.modelData.state]; Layout.fillWidth: true }
                        }
                    }
                    Label { visible: (row.modelData.empty ?? 0) > 0; text: "Empty socket"; color: Ui.red }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 6
                    Layout.column: line.stacked ? 1 : 3
                    Layout.row: line.stacked ? 2 : 0
                    spacing: 10
                    Hint { item: row.modelData.wanted === true ? null : Store.goalOf(row.goal, row.it?.ilvl) }
                    Label { visible: row.modelData.wanted === true; text: "Among the best"; color: Ui.green; Layout.fillWidth: true }
                    Icon { visible: row.modelData.wanted !== true && row.goal !== null; source: row.goal?.icon ?? ""; size: 32 }
                    ColumnLayout {
                        visible: row.modelData.wanted !== true && row.goal !== null
                        Layout.fillWidth: true
                        spacing: 0
                        Label { text: row.goal?.name ?? ""; Layout.fillWidth: true }
                        Label {
                            text: [row.goal?.count ? row.goal.count + " of " + (Store.sheet?.raiders?.players ?? 50) : "", row.goal?.source ?? ""].filter(x => x).join("  ·  ")
                            visible: text !== ""
                            color: Ui.subtext
                            font.pixelSize: Ui.fontSize - 1
                            Layout.fillWidth: true
                        }
                    }
                }
            }
        }
    }
}
