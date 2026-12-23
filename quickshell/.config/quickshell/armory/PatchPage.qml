// PatchPage.qml — where the spec stands and why; and what to buy and carry: consumables, enchantments and gems.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: page
    property bool shopping: false                   // the consumables, enchantments and gems page
    readonly property var s: Store.sheet
    readonly property var g: s.guide
    readonly property bool pve: s.mode === "raid" || s.mode === "mm"
    readonly property var mine: s.carry.find(b => b.id === s.spec) ?? null
    readonly property var others: s.carry.filter(b => b.id !== s.spec && b.list.length > 0)
    function seen(list) { const done = {}; return list.filter(r => done[r.group] ? false : (done[r.group] = true)) }
    spacing: 14

    Card {
        visible: page.shopping
        title: "Consumables to carry" + (page.mine ? ": " + page.mine.name : "")
        subtitle: (page.pve ? "From Method's guide." : "From Method's guide, which is for raid and Mythic+: it has no PvP list.")
            + (page.s.leading ? " Your highest secondary stat in this gear: " + page.s.leading + "." : "")
        Carry { visible: page.mine !== null && page.mine.list.length > 0; Layout.fillWidth: true; bag: page.mine }
        Label { visible: page.mine === null || page.mine.list.length === 0; text: "The guide has no list for this spec."; color: Ui.subtext }
    }
    Card {
        visible: page.shopping
        title: "Enchantments"
        subtitle: page.s.mode === "raid" ? "The first is the raid guide's; the numbers are the top 50's in Mythic+." : "How many of the top 50 use each (rings count twice)."
        GridLayout {
            Layout.fillWidth: true
            columns: page.width < 560 ? 1 : 2
            columnSpacing: 28
            rowSpacing: 16
            Repeater {
                model: page.seen(page.s.rows).filter(r => r.enchants.length > 0)
                Picks {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    title: modelData.group === "Rings" ? "Rings" : modelData.label
                    items: modelData.enchants.map(e => ({ name: e.name.replace(/^Enchant [\w ]+? - /, ""), count: e.count, id: e.id }))
                }
            }
        }
    }
    Card {
        visible: page.shopping
        title: "Gems"
        Repeater {
            model: Object.keys(page.s.best.gems ?? {})
            Picks {
                required property string modelData
                Layout.fillWidth: true
                title: modelData === "Prismatic" ? "In the other sockets" : "Only one in the whole set"
                items: page.s.best.gems[modelData].slice(0, 4)
            }
        }
    }
    Card {
        visible: page.shopping && (page.s.best.embellishments ?? []).length > 0
        title: "Embellishments of crafted pieces"
        subtitle: "Two equipped at most."
        Picks { Layout.fillWidth: true; items: (page.s.best.embellishments ?? []).slice(0, 5) }
    }
    Card {
        visible: page.shopping && page.others.length > 0
        title: "Consumables of your other specs"
        Repeater {
            model: page.others
            ColumnLayout {
                id: other
                required property var modelData
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 8
                RowLayout {
                    spacing: 10
                    Icon { source: other.modelData.icon; size: 26 }
                    Label { text: other.modelData.name; font.bold: true }
                }
                Carry { Layout.fillWidth: true; Layout.leftMargin: page.width < 560 ? 0 : 36; bag: other.modelData; small: true }
            }
        }
    }

    Card {
        visible: !page.shopping && page.s.rank !== null
        title: page.s.rank ? "#" + page.s.rank.place + " of " + page.s.rank.of + " in " + page.s.rank.in : ""
        subtitle: page.s.rank ? "Among the specs of the same role, by the rating of the best players. In front: " + page.s.rank.first.join(", ") + "."
            + (page.s.mode === "raid" ? " There is no public raid ranking that can be read." : "") : ""
    }
    Card {
        visible: !page.shopping && (page.g.strengths ?? []).length > 0
        title: "Strengths and weaknesses"
        subtitle: "From Method's guide, which is about PvE."
        Repeater {
            model: (page.g.strengths ?? []).map(t => ({ t: t, good: true })).concat((page.g.weaknesses ?? []).map(t => ({ t: t, good: false })))
            RowLayout {
                id: point
                required property var modelData
                Layout.fillWidth: true
                spacing: 10
                Label { text: point.modelData.good ? "+" : "−"; color: point.modelData.good ? Ui.green : Ui.red; font.bold: true; Layout.alignment: Qt.AlignTop }
                Label { text: point.modelData.t; Layout.fillWidth: true }
            }
        }
    }
    Card {
        visible: !page.shopping && (page.g.tier ?? "") !== ""
        title: "Season set"
        subtitle: page.s.tier.wanted ? "You have " + page.s.tier.have + " pieces on." : ""
        Label { text: page.g.tier ?? ""; Layout.fillWidth: true; lineHeight: 1.15 }
    }
    Repeater {
        model: page.shopping ? [] : page.g.changes ?? []
        Card {
            id: change
            required property var modelData
            title: modelData.title
            Label { text: change.modelData.text.split(" · ").join("\n"); Layout.fillWidth: true; lineHeight: 1.15 }
        }
    }
}
