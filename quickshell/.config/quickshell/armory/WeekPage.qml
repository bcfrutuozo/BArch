// WeekPage.qml — the game resets every Tuesday: what changed since the week before among the best of a spec (mine or any other of
// the game), what they wear now, and how every spec moved (agent/wow_week.py).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: page
    readonly property var w: Store.week
    readonly property bool raid: Store.mode === "raid"
    readonly property var best: w?.best ?? null
    readonly property string mine: Store.mySpec
    readonly property var sims: (w?.sims ?? {})[(Store.sheet?.character.id ?? "") + " " + (w?.spec ?? "")] ?? []
    readonly property var roles: [{ id: "dps", label: "Damage" }, { id: "healer", label: "Healers" }, { id: "tank", label: "Tanks" }]
    readonly property string modeName: Store.modes.find(m => m.id === Store.mode)?.label ?? ""
    spacing: 14

    function day(text) { const [y, m, d] = text.split("-"); return new Date(+y, +m - 1, +d).toLocaleDateString(Qt.locale("en_US"), "MMMM d") }

    Card {
        title: page.w?.week ? "Week of " + page.day(page.w.week) : "The week was not read yet"
        subtitle: "Every Tuesday, after the reset, the best of all 40 specs are read again: Mythic+ and each PvP bracket (top 50), and for raid Method's guide and SimulationCraft."
        stackBelow: 640
        headerItems: [
            UiCombo {
                implicitWidth: 230
                entries: (page.w?.specs ?? []).map(s => ({ label: s.name, value: s.id }))
                value: page.w?.spec
                onPicked: v => Store.watch(v)
            },
            UiButton { visible: (page.w?.spec ?? page.mine) !== page.mine; label: "Mine"; onClicked: Store.watch("") }
        ]
        Label { visible: Store.updating; text: "Reading this week: " + (Store.weekStep ? Store.weekStep.text + " (" + Store.weekStep.done + " of " + Store.weekStep.of + ")" : "starting…"); color: Ui.accent; Layout.fillWidth: true }
        Label { visible: Store.weekError !== ""; text: Store.weekError; color: Ui.red; Layout.fillWidth: true }
        Label {
            visible: page.w !== null && page.w.week !== "" && page.w.before === ""
            text: "This is the first week kept. What changes shows here from the next reset, " + new Date((page.w?.next ?? 0) * 1000).toLocaleDateString(Qt.locale("en_US"), "dddd, MMMM d") + "."
            color: Ui.subtext
            Layout.fillWidth: true
        }
    }

    Card {
        visible: page.sims.length > 0 && page.raid
        title: "Your own gear, simulated again"
        subtitle: "What SimulationCraft says with this week's changes and did not say the week before."
        Changes { items: page.sims }
    }
    Card {
        visible: page.w !== null && page.w.before !== ""
        title: "What changed since " + (page.w?.before ? page.day(page.w.before) : "") + " in " + page.modeName
        subtitle: page.raid ? "In Method's guide and SimulationCraft's profile." : "Among the top 50: fewer than 8 of them changing their minds does not count."
        Label { visible: (page.w?.changes ?? []).length === 0; text: page.best ? "Nothing: what was best still is." : "This spec could not be read for this mode."; color: Ui.green }
        Changes { items: page.w?.changes ?? []; book: page.w?.abilities ?? null }
    }

    Card {
        visible: page.best !== null
        title: "The best of the spec now, in " + page.modeName
        subtitle: page.best && page.best.order.length > 0 ? "Stats: " + page.best.order.join(" > ") + "." : ""
        Label {
            readonly property var hero: page.best?.hero ?? ({})
            visible: Object.keys(hero).length > 0
            text: "Hero talents: " + Object.keys(hero).sort((a, b) => hero[b] - hero[a]).map(h => h + " " + hero[h]).join(", ") + " (of 50)"
            Layout.fillWidth: true
        }
        GridLayout {
            Layout.fillWidth: true
            columns: page.width < 620 ? 1 : 2
            columnSpacing: 28
            rowSpacing: 7
            Repeater {
                model: Object.keys(page.best?.slots ?? {})
                RowLayout {
                    id: slot
                    required property string modelData
                    readonly property var rows: page.best?.slots[modelData] ?? []
                    readonly property bool pair: modelData === "Rings" || modelData === "Trinkets"
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    spacing: 10
                    Label { text: slot.modelData; color: Ui.subtext; Layout.preferredWidth: 90; Layout.alignment: Qt.AlignTop }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Repeater {
                            model: slot.rows.slice(0, slot.pair ? 2 : 1)
                            RowLayout {
                                id: piece
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 8
                                Hint { item: Store.goalOf(piece.modelData, Store.sheet?.set?.ilvl) }
                                Icon { visible: source !== ""; source: piece.modelData.icon ?? ""; size: 22 }
                                Label { text: piece.modelData.name + (piece.modelData.count ? " · " + piece.modelData.count : ""); Layout.fillWidth: true }
                            }
                        }
                    }
                }
            }
        }
    }

    Repeater {
        model: page.roles.filter(r => (page.w?.moves[r.id] ?? []).length > 0)
        Card {
            id: role
            required property var modelData
            title: modelData.label + " in " + (page.raid ? "Mythic+" : page.modeName)
            subtitle: (page.raid ? "No site publishes a raid ranking to programs. " : "") + "By the rating of the best players; click one to see it."
            GridLayout {
                Layout.fillWidth: true
                columns: Math.max(1, Math.floor(page.width / 230))
                columnSpacing: 18
                rowSpacing: 2
                Repeater {
                    model: page.w?.moves[role.modelData.id] ?? []
                    Rectangle {
                        id: spec
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitHeight: 28
                        radius: Ui.radius
                        color: sm.containsMouse ? Ui.faint : "transparent"
                        RowLayout {
                            anchors { fill: parent; leftMargin: 6; rightMargin: 6 }
                            spacing: 8
                            Label { text: spec.modelData.place; color: Ui.subtext; Layout.preferredWidth: 22; horizontalAlignment: Text.AlignRight }
                            Label { text: spec.modelData.name; color: spec.modelData.id === page.w?.spec ? Ui.accent : Ui.text; Layout.fillWidth: true; wrapMode: Text.NoWrap; elide: Text.ElideRight }
                            Label { visible: spec.modelData.up !== 0; text: (spec.modelData.up > 0 ? "▲ " : "▼ ") + Math.abs(spec.modelData.up); color: spec.modelData.up > 0 ? Ui.green : Ui.red }
                        }
                        MouseArea { id: sm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; enabled: spec.modelData.id !== ""; onClicked: Store.watch(spec.modelData.id) }
                    }
                }
            }
        }
    }
    Label { visible: (page.w?.missing ?? []).length > 0; text: "Not readable this week: " + (page.w?.missing ?? []).join(", ") + "."; color: Ui.overlay; Layout.fillWidth: true }
}
