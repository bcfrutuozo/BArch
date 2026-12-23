// SimPage.qml — SimulationCraft over everything the character owns (agent/wow_sim.py): for each fight of the mode, the best set,
// talents and consumables, and what each piece in the bags is worth.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Quickshell

ColumnLayout {
    id: page
    readonly property var s: Store.sheet
    readonly property var sim: Store.sim
    readonly property var from: sim?.source ?? null
    readonly property var result: sim?.result ?? null
    readonly property string group: s.mode === "mm" ? "mm" : s.mode === "raid" ? "raid" : ""
    readonly property var fights: (result?.fights ?? []).filter(f => f.group === group)
    readonly property var every: group === "" ? null : result?.rounded?.[group] ?? null
    readonly property string subject: s.character.id + " " + s.spec
    property string copied: ""
    spacing: 14
    onSubjectChanged: Store.readLast()
    Component.onCompleted: Store.readLast()

    function signed(n) { return (n > 0 ? "+" : "") + n.toFixed(1) + "%" }
    function shortNumber(n) { return n >= 1e6 ? (n / 1e6).toFixed(2) + "M" : (n / 1e3).toFixed(1) + "k" }

    // what to put on, and the talents to import
    component Advice: ColumnLayout {
        id: advice
        required property var changes
        required property var talents
        Layout.fillWidth: true
        spacing: 8
        Label { visible: advice.changes.length === 0; text: "󰄬  Keep the gear you are wearing"; font.family: Ui.iconFont; color: Ui.green }
        Repeater {
            model: advice.changes
            RowLayout {
                id: change
                required property var modelData
                Layout.fillWidth: true
                spacing: 10
                Icon { source: change.modelData.icon; size: 32; edge: Ui.accent; Hint { item: change.modelData.tip ?? null } }
                Label { text: change.modelData.slot; color: Ui.subtext; Layout.preferredWidth: page.width < 560 ? 66 : 90 }
                GridLayout {
                  Layout.fillWidth: true
                  columns: page.width < 640 ? 1 : 2
                  rowSpacing: 0
                Label { text: change.modelData.name + " (" + change.modelData.ilvl + ")" + (change.modelData.where === "bank" ? ", in the bank" : ""); font.bold: true; Layout.fillWidth: true; Layout.preferredWidth: 1; Hint { item: change.modelData.tip ?? null } }
                Label { visible: change.modelData.instead !== ""; text: "in place of " + change.modelData.instead + " (" + change.modelData.instead_ilvl + ")"; color: Ui.subtext; Layout.fillWidth: true; Layout.preferredWidth: 1; Hint { item: change.modelData.old ?? null } }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Label { text: "Talents"; color: Ui.subtext; Layout.preferredWidth: page.width < 560 ? 66 : 132 }
            Label { text: advice.talents.change ? advice.talents.name + (advice.talents.from === "game" ? ", saved in your game" : ", from " + advice.talents.from) : "Keep the ones in use"; font.bold: advice.talents.change; color: advice.talents.change ? Ui.text : Ui.green; Layout.fillWidth: true }
            UiButton {
                visible: advice.talents.change
                small: true
                label: page.copied === advice.talents.code ? "Copied" : "Copy"
                onClicked: { Quickshell.clipboardText = advice.talents.code; page.copied = advice.talents.code }
            }
        }
    }

    Card {
        title: "Simulate everything you own"
        stackBelow: 620
        subtitle: "SimulationCraft plays every combination of your pieces, your saved talents and the guide's builds, in raid and Mythic+ fights, and says which is best in each."
        headerItems: [
            UiButton { visible: !Store.simulating; label: "Paste /simc"; icon: "󰅌"; enabledBtn: page.sim?.ready ?? false; tooltip: "In the game: /simc, Ctrl+C; then click here"; onClicked: Store.simulate(true) },
            UiButton { visible: !Store.simulating; label: "Simulate"; icon: "󰐊"; primary: true; enabledBtn: (page.sim?.ready ?? false) && page.from !== null; onClicked: Store.simulate(false) },
            UiButton { visible: Store.simulating; label: "Stop"; icon: "󰓛"; onClicked: Store.stopSim() }
        ]
        Label { visible: page.sim !== null && !page.sim.ready; text: "SimulationCraft is not on this machine yet: barch armory simc builds it."; color: Ui.yellow; Layout.fillWidth: true }
        Label { visible: page.from === null && page.sim !== null; text: page.sim?.why ?? ""; color: Ui.yellow; Layout.fillWidth: true }
        Label {
            visible: page.from !== null
            Layout.fillWidth: true
            text: !page.from ? "" : "To simulate: " + page.from.worn + " pieces worn, " + page.from.bags + " in the bags" + (page.from.vault > 0 ? ", " + page.from.vault + " in the vault" : "") + ", " + page.from.loadouts + " loadouts · "
                + (page.from.from === "game" ? "from the game " : page.from.from === "log" ? "from the last pull " : "from the official page, at the last logout ") + Store.when(page.from.at)
        }
        Label {
            visible: page.from !== null && page.from.from === "game" && page.from.pve === 0
            Layout.fillWidth: true
            color: Ui.subtext
            text: "Changed something? Type /barch in the game: this window follows by itself."
        }
        Label {
            visible: page.from !== null && page.from.from !== "game"
            Layout.fillWidth: true
            color: Ui.yellow
            text: "Only what you wear is known. For the bags, the bank and the vault: the addon is loaded when the game starts, and /reload or a logout hands it over; or paste the text of /simc."
        }
        ColumnLayout {
            visible: Store.simulating
            Layout.fillWidth: true
            spacing: 4
            Label { text: Store.simStep?.text ?? "Starting…"; color: Ui.subtext; Layout.fillWidth: true }
            Rectangle {
                id: track
                Layout.fillWidth: true
                implicitHeight: 7
                radius: 3
                color: Ui.sunken
                Rectangle { width: track.width * (Store.simStep ? Store.simStep.done / Store.simStep.of : 0); height: track.height; radius: 3; color: Ui.accent }
            }
        }
        Label {
            visible: (Store.sim?.source?.pve ?? 0) > 0
            text: "You were in PvP gear when the game wrote this. The simulation starts from your last raid and dungeon set, seen " + Store.when(Store.sim?.source?.pve ?? 0) + "."
            color: Ui.yellow
            Layout.fillWidth: true
        }
        Label { visible: Store.simError !== ""; text: Store.simError; color: Ui.red; Layout.fillWidth: true }
        Label {
            visible: page.result !== null
            Layout.fillWidth: true
            color: Ui.subtext
            text: !page.result ? "" : "Last simulation: " + Store.when(page.result.at) + ", " + page.result.simulated + " sets and builds in " + page.result.seconds + " s, with " + page.result.source.bags + " pieces from the bags."
        }
    }

    Label { visible: page.group === "" && page.result !== null; text: "SimulationCraft only fights bosses and dungeon packs, not players: choose Raid or Mythic+ on the left."; color: Ui.subtext; Layout.fillWidth: true }

    Card {
        visible: page.every !== null
        title: page.group === "mm" ? "One set for the whole dungeon" : "One set for the whole raid"
        subtitle: !page.every ? "" : page.every.gain > 0.3 ? "The best on average over the fights below, for when you do not change between pulls: " + page.signed(page.every.gain) + " over what you use now."
            : "What you use now is already the best on average over the fights below."
        Advice { changes: page.every?.changes ?? []; talents: page.every?.talents ?? ({ change: false }) }
    }

    Repeater {
        model: page.fights
        Card {
            id: fight
            required property var modelData
            readonly property bool better: modelData.gain > modelData.error
            property bool open: false
            title: modelData.name
            stackBelow: 460
            subtitle: "What you use now: " + page.shortNumber(modelData.worn) + " damage per second" + (better ? ". The best: " + page.shortNumber(modelData.best) + "." : ".")
            headerItems: [
                Label { text: fight.better ? page.signed(fight.modelData.gain) : "Already the best"; color: Ui.green; font.bold: true; font.pixelSize: Ui.fontSize + 5 },
                UiButton { small: true; label: fight.open ? "Less" : "Details"; onClicked: fight.open = !fight.open }
            ]
            Advice { changes: fight.modelData.changes; talents: fight.modelData.talents }
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Label { text: "Drink"; color: Ui.subtext; Layout.preferredWidth: page.width < 560 ? 66 : 132 }
                Flow {
                    Layout.fillWidth: true
                    spacing: 16
                    Repeater {
                        model: [fight.modelData.drink.potion?.[0]?.name, fight.modelData.drink.flask?.[0]?.name].filter(x => x)
                        Label { id: drink; required property string modelData; text: modelData; Hint { item: Store.goalOf({ id: Store.named[drink.modelData] ?? 0 }, 0) } }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Label { text: "A point of"; color: Ui.subtext; Layout.preferredWidth: page.width < 560 ? 66 : 132 }
                Flow {
                  Layout.fillWidth: true
                  spacing: 14
                Repeater {
                    model: Object.keys(fight.modelData.weights).sort((a, b) => fight.modelData.weights[b] - fight.modelData.weights[a])
                    Label { required property string modelData; text: modelData + " " + fight.modelData.weights[modelData].toFixed(0); wrapMode: Text.NoWrap }
                }
                }
            }
            Label { visible: fight.open && fight.modelData.possible > 1; text: fight.modelData.possible > fight.modelData.simulated ? "There are " + fight.modelData.possible + " combinations: the " + fight.modelData.simulated + " allowed and most promising were simulated." : "All " + fight.modelData.possible + " combinations were simulated."; color: Ui.subtext; Layout.fillWidth: true }
            GridLayout {
                visible: fight.open
                Layout.fillWidth: true
                columns: page.width < 620 ? 1 : 2
                columnSpacing: 28
                rowSpacing: 5
                Label { text: "Talents, in the gear you wear"; font.bold: true; Layout.columnSpan: parent.columns }
                Repeater {
                    model: fight.open ? fight.modelData.loadouts : []
                    Worth { required property var modelData; name: modelData.name; gain: modelData.gain; edge: fight.modelData.error }
                }
                Label { visible: fight.modelData.singles.length > 0; text: "Each piece by itself, in place of the one worn"; font.bold: true; Layout.columnSpan: parent.columns; Layout.topMargin: 6 }
                Repeater {
                    model: fight.open ? fight.modelData.singles : []
                    Worth { required property var modelData; name: modelData.name + " (" + modelData.ilvl + ")" + (modelData.where === "vault" ? ", in the vault" : ""); gain: modelData.gain; edge: 0.3; item: modelData.tip ?? null }
                }
            }
        }
    }
    component Worth: RowLayout {
        id: worth
        required property string name
        required property real gain
        required property real edge                  // less than this is noise
        property var item: null
        Hint { item: worth.item }
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Label { text: worth.name; Layout.fillWidth: true }
        Label { text: page.signed(worth.gain); color: Math.abs(worth.gain) <= worth.edge ? Ui.subtext : worth.gain > 0 ? Ui.green : Ui.red }
    }
    Label {
        visible: page.fights.length > 0
        Layout.fillWidth: true
        color: Ui.overlay
        text: "The simulator never misses a button or moves late: a build a little better here can be worse for you if you do not know it. Differences under half a percent are noise."
    }
}
