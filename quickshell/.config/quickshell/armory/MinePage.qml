// MinePage.qml — my week, character by character: the Great Vault, the raids done, the keystone, the quests and the currencies
// still to earn (agent/wow_collection.py, from the BArch Export addon).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: page
    readonly property var c: Store.collection
    readonly property var people: c?.characters ?? []
    spacing: 14
    Component.onCompleted: Store.readMine()

    NoAddon {}
    Repeater {
        model: page.people
        Card {
            id: who
            required property var modelData
            readonly property var m: modelData
            title: m.name
            subtitle: "Seen " + Store.when(m.at) + (m.key ? " · Keystone: " + m.key.name + " +" + m.key.level : "")
            headerItems: Badge { visible: who.m.slots > 0; text: who.m.open + " OF " + who.m.slots; tint: who.m.open > 0 ? Ui.green : Ui.overlay; tip: "Great Vault rewards open" }

            Label { visible: who.m.waiting; text: "The Great Vault has rewards to collect."; color: Ui.yellow; Layout.fillWidth: true }
            Label { visible: who.m.old; text: "Not logged in since the reset: this week starts from zero."; color: Ui.subtext; Layout.fillWidth: true }
            Repeater {
                model: who.m.vault
                RowLayout {
                    id: row
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 8
                    Label { text: row.modelData.name; color: Ui.subtext; Layout.preferredWidth: 80 }
                    Repeater {
                        model: row.modelData.slots
                        Rectangle {
                            id: slot
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            implicitHeight: 32
                            radius: Ui.radius
                            color: Ui.sunken
                            border.width: 1
                            border.color: modelData.open ? Ui.green : Ui.surface
                            Label {
                                anchors.centerIn: parent
                                wrapMode: Text.NoWrap
                                text: slot.modelData.open ? (slot.modelData.ilvl ? "󰄬 " + slot.modelData.ilvl : "󰄬") : slot.modelData.have + " / " + slot.modelData.need
                                font.family: slot.modelData.open ? Ui.iconFont : Ui.font
                                color: slot.modelData.open ? Ui.green : slot.modelData.have > 0 ? Ui.text : Ui.overlay
                            }
                        }
                    }
                }
            }
            Label { visible: who.m.vault.length === 0; text: "The game did not tell the Great Vault yet: open it once, or log in again."; color: Ui.subtext; Layout.fillWidth: true }

            Repeater {
                model: [
                    { name: "Raids", text: who.m.raids.map(r => r.name + " " + r.level + " " + r.done + "/" + r.of).join(", ") },
                    { name: "To hand in", text: who.m.quests.filter(q => q.ready).map(q => q.name).join(", ") },
                    { name: "Quests", text: who.m.quests.filter(q => !q.ready).map(q => q.name + (q.todo.length ? " (" + q.todo[0] + ")" : "")).join(", ") },
                    { name: "Done", text: who.m.done.join(", ") },
                    { name: "To earn", text: who.m.currencies.map(k => k.name + " " + k.earned + "/" + k.cap + (k.weekly ? "" : " this season")).join(", ") }
                ].filter(l => l.text !== "")
                RowLayout {
                    id: line
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 8
                    Label { text: line.modelData.name; color: Ui.subtext; Layout.preferredWidth: 80; Layout.alignment: Qt.AlignTop }
                    Label { text: line.modelData.text; color: line.modelData.name === "To hand in" ? Ui.yellow : Ui.text; Layout.fillWidth: true }
                }
            }
        }
    }
    Label { visible: page.people.length > 0; text: "Only the characters of the highest level. The game writes this at /reload and at logout."; color: Ui.overlay; Layout.fillWidth: true }
}
