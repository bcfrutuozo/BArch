// CollectionPage.qml — the mounts that still drop somewhere, with who can try this week, and the achievements nearly done
// (agent/wow_collection.py, from the BArch Export addon).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: page
    readonly property var c: Store.collection
    readonly property bool ready: c?.ready === true
    readonly property var places: (c?.places ?? []).filter(p => kind === "all" || (kind === "raid") === p.raid)
    readonly property var other: (c?.others ?? []).find(o => o.source === source) ?? c?.others?.[0] ?? null
    property string kind: "all"
    property string source: ""
    property int most: 15                            // places shown
    property int more: 25                            // of the other mounts
    property bool prized: false
    readonly property var near: (c?.nearly ?? []).filter(a => !prized || a.reward !== "")
    spacing: 14
    Component.onCompleted: Store.readMine()

    NoAddon {}
    Card {
        visible: page.ready
        title: page.c?.scanned ? page.c.have + " mounts collected, " + page.c.missing + " missing" : "The mounts were not read yet"
        subtitle: page.c?.scanned ? "Read " + Store.when(page.c.at) + "." : "Stay half a minute in the open world, outside combat, then /reload. /barchexport does it at once."
        Label {
            readonly property var bad: Object.keys(page.c?.errors ?? {})
            visible: bad.length > 0
            text: "The addon could not read: " + bad.join(", ") + ". A patch may have changed the game."
            color: Ui.yellow
            Layout.fillWidth: true
        }
    }
    Card {
        visible: page.ready && (page.c?.places ?? []).length > 0
        title: "Mounts to drop this week"
        subtitle: "Raids and dungeons, the ones still open first; the current season's at the end. Whoever did the boss already is crossed until the reset."
        stackBelow: 520
        headerItems: UiCombo {
            implicitWidth: 170
            entries: [{ label: "Raids and dungeons", value: "all" }, { label: "Raids", value: "raid" }, { label: "Dungeons", value: "dungeon" }]
            value: page.kind
            onPicked: v => page.kind = v
        }
        Repeater {
            model: page.places.slice(0, page.most)
            ColumnLayout {
                id: place
                required property var modelData
                Layout.fillWidth: true
                Layout.topMargin: 6
                spacing: 4
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Label { text: place.modelData.name; font.bold: true; Layout.fillWidth: true }
                    Badge { visible: place.modelData.current; text: "THIS SEASON"; tint: Ui.yellow }
                    Badge { text: place.modelData.raid ? "RAID" : "DUNGEON" }
                }
                Repeater {
                    model: place.modelData.mounts
                    ColumnLayout {
                        id: mount
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.leftMargin: 10
                        spacing: 0
                        Label { text: mount.modelData.name; Layout.fillWidth: true }
                        Label {
                            text: [mount.modelData.boss, mount.modelData.note, mount.modelData.open.length ? "open: " + mount.modelData.open.join(", ") : "nobody left to try"].filter(x => x).join(" · ")
                            color: mount.modelData.open.length ? Ui.subtext : Ui.overlay
                            font.pixelSize: Ui.fontSize - 1
                            Layout.fillWidth: true
                        }
                        Label { visible: mount.modelData.done.length > 0; text: "<s>" + mount.modelData.done.join(", ") + "</s>"; textFormat: Text.StyledText; color: Ui.overlay; font.pixelSize: Ui.fontSize - 1; Layout.fillWidth: true }
                    }
                }
            }
        }
        UiButton { visible: page.places.length > page.most; label: "Show the other " + (page.places.length - page.most); onClicked: page.most = 999 }
    }
    Card {
        visible: page.ready && (page.c?.nearly ?? []).length > 0
        title: "Achievements nearly done"
        subtitle: "The closest first."
        stackBelow: 420
        headerItems: UiButton { small: true; label: "With a reward"; primary: page.prized; onClicked: page.prized = !page.prized }
        Label { visible: page.near.length === 0; text: "None of them gives a reward."; color: Ui.subtext }
        Repeater {
            model: page.near.slice(0, 30)
            ColumnLayout {
                id: ach
                required property var modelData
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 3
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: ach.modelData.name; font.bold: true; Layout.fillWidth: true }
                    Label { text: ach.modelData.percent + "%"; color: ach.modelData.percent >= 90 ? Ui.green : Ui.subtext }
                }
                Rectangle {
                    id: track
                    Layout.fillWidth: true
                    implicitHeight: 5
                    radius: 2
                    color: Ui.sunken
                    Rectangle { width: track.width * ach.modelData.percent / 100; height: parent.height; radius: 2; color: ach.modelData.percent >= 90 ? Ui.green : Ui.accent }
                }
                Label { visible: ach.modelData.reward !== ""; text: ach.modelData.reward; color: Ui.yellow; Layout.fillWidth: true }
                Label { text: ach.modelData.missing.length ? "Missing: " + ach.modelData.missing.join(", ") : ach.modelData.about; color: Ui.subtext; font.pixelSize: Ui.fontSize - 1; Layout.fillWidth: true }
            }
        }
    }
    Card {
        visible: page.ready && page.other !== null
        title: "The other mounts missing"
        subtitle: "Without the shop's and the promotions'."
        stackBelow: 420
        headerItems: UiCombo {
            implicitWidth: 190
            entries: (page.c?.others ?? []).map(o => ({ label: o.source + " (" + o.mounts.length + ")", value: o.source }))
            value: page.other?.source
            onPicked: v => { page.source = v; page.more = 25 }
        }
        Repeater {
            model: (page.other?.mounts ?? []).slice(0, page.more)
            ColumnLayout {
                id: rest
                required property var modelData
                Layout.fillWidth: true
                spacing: 0
                Label { text: rest.modelData.name; Layout.fillWidth: true }
                Label { visible: text !== ""; text: rest.modelData.how; color: Ui.subtext; font.pixelSize: Ui.fontSize - 1; Layout.fillWidth: true }
            }
        }
        UiButton { visible: (page.other?.mounts.length ?? 0) > page.more; label: "Show more"; onClicked: page.more += 50 }
    }
}
