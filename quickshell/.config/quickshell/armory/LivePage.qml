// LivePage.qml — the damage meter outside the game (agent/wow_live.py reads the combat log as the game writes it, in blocks): the
// fight of now or the last, or one of those kept, who did what, and of the chosen player its line over time, its spells and its targets; the deaths.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: page
    readonly property var f: Store.shownFight
    // the deep dive is of one fight: a new one that begins goes back to the summary
    readonly property bool diving: Store.deepFight !== null && f !== null && Store.deepFight.id === f.id
    readonly property bool wide: width >= 980
    readonly property real seconds: Math.max(1, f?.seconds ?? 1)
    readonly property var kinds: [{ id: "damage", label: "Damage", unit: "DPS" }, { id: "healing", label: "Healing", unit: "HPS" }, { id: "taken", label: "Damage taken", unit: "taken/s" },
        { id: "deaths", label: "Deaths", unit: "" }, { id: "stops", label: "Interrupts and dispels", unit: "" }]
    property string kind: "damage"
    readonly property bool counted: ["damage", "healing", "taken"].includes(kind)
    readonly property string unit: kinds.find(k => k.id === kind)?.unit ?? ""
    property string chosen: ""                       // a player's id; empty: me
    readonly property var players: f?.players ?? []
    readonly property var me: players.find(p => p.me) ?? null
    readonly property var who: players.find(p => p.id === chosen) ?? me ?? players[0] ?? null
    readonly property string about: counted ? kind : "damage"             // what the player's card tells
    readonly property var rows: counted ? players.filter(p => p[kind].total > 0).sort((a, b) => b[kind].total - a[kind].total)
        : kind === "stops" ? players.filter(p => p.interrupts.length + p.dispels.length > 0).sort((a, b) => stops(b) - stops(a)) : []
    readonly property real whole: counted ? rows.reduce((a, p) => a + p[kind].total, 0) : 0
    spacing: 14
    Component.onCompleted: Store.watchLive()

    // the game's own colors of its classes
    readonly property var classes: ({ "death-knight": "#c41e3a", "demon-hunter": "#a330c9", druid: "#ff7c0a", evoker: "#33937f", hunter: "#aad372", mage: "#3fc7eb", monk: "#00ff98",
        paladin: "#f48cba", priest: "#d8d8d8", rogue: "#fff468", shaman: "#0070dd", warlock: "#8788ee", warrior: "#c69b6d" })
    // on a light theme the pale ones go down until they show
    function tint(cls) {
        const c = Qt.color(classes[cls] ?? Ui.overlay)
        return Ui.dark ? c : Qt.darker(c, cls === "priest" ? 1.6 : 1 + 0.6 * Math.max(0, 0.3 * c.r + 0.59 * c.g + 0.11 * c.b - 0.4))
    }
    function clock(s) { return Math.floor(s / 60) + ":" + String(Math.floor(s) % 60).padStart(2, "0") }
    function num(n) {
        const v = Math.abs(n)
        return v >= 1e9 ? (n / 1e9).toFixed(2) + "B" : v >= 1e6 ? (n / 1e6).toFixed(v >= 1e8 ? 0 : v >= 1e7 ? 1 : 2) + "M" : v >= 1e4 ? Math.round(n / 1000) + "K" : v >= 1000 ? (n / 1000).toFixed(1) + "K" : String(Math.round(n))
    }
    function stops(p) { return p.interrupts.concat(p.dispels).reduce((a, x) => a + x[1], 0) }
    function rate(p, k) { return p ? p[k].total / seconds : 0 }
    function rank(k) { return me ? players.filter(p => p[k].total > me[k].total).length + 1 : 0 }
    function sum(k) { return players.reduce((a, p) => a + p[k].total, 0) }
    function names(list) { return list.map(x => x[0] + (x[1] > 1 ? " ×" + x[1] : "")).join(", ") }
    function result(x) { return x.kill === true ? "kill" : x.kill === false ? (x.left !== null ? "wipe at " + x.left + "%" : "wipe") : "" }
    // a line over time, each point the average of the ten seconds around it; the last step is still being filled
    function averaged(line, step) {
        const r = Math.max(0, Math.round(5 / step)), n = Math.max(1, line.length - 1), out = []
        for (let i = 0; i < n; i++) {
            const a = Math.max(0, i - r), b = Math.min(n - 1, i + r)
            let t = 0
            for (let k = a; k <= b; k++) t += line[k]
            out.push({ t: i * step, v: t / (b - a + 1) })
        }
        return out
    }
    readonly property var alike: who ? players.filter(p => p.id !== who.id && p[about].total > 0 && (about === "damage" ? p.role !== "healer" && who.role !== "healer" || p.role === who.role : p.role === who.role)) : []
    readonly property var overTime: {
        if (!who || !f) return []
        const out = [{ label: who.name, color: tint(who.class), points: averaged(who[about].line, f.step) }]
        if (alike.length > 1) {
            const mean = who[about].line.map((_, i) => alike.reduce((a, p) => a + (p[about].line[i] ?? 0), 0) / alike.length)
            out.unshift({ label: "Average of the others", color: Ui.overlay, points: averaged(mean, f.step) })
        }
        return out
    }

    component Figure: ColumnLayout {
        id: figure
        property string value: ""
        property string name: ""
        spacing: 0
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Label { text: figure.value; font.pixelSize: 22; font.bold: true; wrapMode: Text.NoWrap }
        Label { text: figure.name; color: Ui.subtext; font.pixelSize: Ui.fontSize - 1; wrapMode: Text.NoWrap; elide: Text.ElideRight; Layout.fillWidth: true }
    }
    component Cell: Label {
        property int wide: 52
        Layout.preferredWidth: wide
        horizontalAlignment: Text.AlignRight
        wrapMode: Text.NoWrap
        font.pixelSize: Ui.fontSize
        font.features: { "tnum": 1 }
    }

    // ---- which fight, and how it goes ----
    Card {
        title: page.f ? page.f.name + (page.f.difficulty ? " · " + page.f.difficulty : "") : "No fight yet"
        subtitle: Store.liveError !== "" ? Store.liveError : Store.deepError !== "" ? Store.deepError
            : Store.liveState?.reading != null ? "Reading what the game wrote before: " + Store.liveState.reading + "%"
            : page.f ? (page.f.live ? "Now · " + page.clock(page.f.seconds) + (page.f.left !== null ? " · boss at " + page.f.left + "%" : "")
                : Qt.formatDateTime(new Date(page.f.start * 1000), "dd/MM HH:mm") + " · " + page.clock(page.f.seconds) + (page.result(page.f) ? " · " + page.result(page.f) : ""))
            : "Every fight of the group shows here as the game writes it, in blocks and at the end. The BArch Export addon keeps the combat log on; without it, type /combatlog in the game."
        stackBelow: 700
        headerItems: [
            Rectangle { visible: page.f?.live ?? false; implicitWidth: 8; implicitHeight: 8; radius: 4; color: Ui.red },
            UiButton {
                visible: page.f !== null && !page.f.live
                primary: !page.diving
                enabledBtn: !Store.deepBusy
                icon: page.diving ? "󰁍" : "󰍉"
                label: page.diving ? "Summary" : Store.deepBusy ? "Reading…" : "Deep dive"
                onClicked: if (page.diving) Store.deepFight = null; else Store.dive(page.f.id)
            },
            UiCombo {
                visible: Store.fights.length > 0
                implicitWidth: 250
                value: Store.livePick
                entries: [{ label: "Now, or the last one", value: 0 }].concat(Store.fights.slice().reverse().map(x => ({
                    label: Qt.formatDateTime(new Date(x.start * 1000), "dd/MM HH:mm") + " · " + x.name + (page.result(x) ? " · " + page.result(x) : " · " + page.clock(x.seconds)), value: x.id })))
                onPicked: v => Store.pickFight(v)
            }
        ]
        RowLayout {
            visible: page.f !== null
            Layout.fillWidth: true
            spacing: 12
            Figure { visible: page.me !== null; value: page.num(page.rate(page.me, "damage")); name: "my DPS, " + page.rank("damage") + " of " + page.players.length }
            Figure { visible: page.me !== null; value: page.num(page.rate(page.me, "healing")); name: "my HPS, " + page.rank("healing") + " of " + page.players.length }
            Figure { value: page.num(page.sum("damage") / page.seconds); name: "group DPS" }
            Figure { value: page.num(page.sum("healing") / page.seconds); name: "group HPS" }
            Figure { value: String(page.f?.deaths.length ?? 0); name: "deaths" }
        }
    }

    Loader {
        Layout.fillWidth: true
        active: page.diving
        visible: active
        sourceComponent: DeepView { look: page }
    }
    GridLayout {
        visible: page.f !== null && !page.diving
        Layout.fillWidth: true
        columns: page.wide ? 2 : 1
        columnSpacing: 14
        rowSpacing: 14

        // ---- everybody ----
        Card {
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: 1
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: page.kinds
                    UiButton {
                        required property var modelData
                        small: true
                        label: modelData.label
                        primary: page.kind === modelData.id
                        onClicked: page.kind = modelData.id
                    }
                }
            }
            // a number as the model: the rows stay and only what they say changes
            Repeater {
                model: page.rows.length
                Rectangle {
                    id: row
                    required property int index
                    readonly property var p: page.rows[index] ?? null
                    readonly property bool dead: (p?.dead ?? false) && page.f?.kill !== false       // after a wipe everybody is
                    readonly property real value: p ? page.counted ? p[page.kind].total : page.stops(p) : 0
                    readonly property real first: page.rows[0] ? page.counted ? page.rows[0][page.kind].total : page.stops(page.rows[0]) : 1
                    Layout.fillWidth: true
                    implicitHeight: 28
                    radius: 4
                    color: Ui.sunken
                    border.width: p && page.who && p.id === page.who.id ? 1 : 0
                    border.color: Ui.accent
                    Rectangle {
                        x: 1; y: 1
                        height: parent.height - 2
                        width: Math.max(4, (parent.width - 2) * row.value / Math.max(1, row.first))
                        radius: 4
                        color: page.tint(row.p?.class ?? "")
                        opacity: row.p?.me ? 0.6 : 0.32
                        Behavior on width { NumberAnimation { duration: 250 } }
                    }
                    RowLayout {
                        anchors { fill: parent; leftMargin: 8; rightMargin: 8 }
                        spacing: 8
                        Cell { text: String(row.index + 1); wide: 18; color: Ui.subtext }
                        Label { text: row.p?.name ?? ""; font.bold: row.p?.me ?? false; font.pixelSize: Ui.fontSize; wrapMode: Text.NoWrap; elide: Text.ElideRight; Layout.fillWidth: true; Layout.minimumWidth: 60; opacity: row.dead ? 0.6 : 1 }
                        Label { visible: row.dead; text: "󰯈"; font.family: Ui.iconFont; font.pixelSize: Ui.fontSize; color: Ui.red }
                        Label { visible: page.kind === "stops"; text: row.p ? page.names(row.p.interrupts.concat(row.p.dispels)) : ""; font.pixelSize: Ui.fontSize - 1; wrapMode: Text.NoWrap; elide: Text.ElideRight; Layout.fillWidth: true; Layout.preferredWidth: 160; horizontalAlignment: Text.AlignRight }
                        Cell { visible: page.counted; text: page.num(row.value) }
                        Cell { text: page.counted ? page.num(row.value / page.seconds) : String(row.value); wide: 46; font.bold: true }
                        Cell { visible: page.counted; text: (100 * row.value / Math.max(1, page.whole)).toFixed(1) + "%"; wide: 46 }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: if (row.p) page.chosen = row.p.id }
                }
            }
            Label { visible: page.kind === "stops" && page.rows.length === 0; text: "Nobody interrupted or dispelled anything."; color: Ui.subtext }
            Label { visible: page.kind === "deaths" && page.f?.deaths.length === 0; text: "Nobody died."; color: Ui.subtext }
            Repeater {
                model: page.kind === "deaths" ? page.f?.deaths.length ?? 0 : 0
                Death { required property int index; d: page.f?.deaths[index] ?? null }
            }
        }

        // ---- one of them ----
        ColumnLayout {
            visible: page.who !== null
            Layout.alignment: Qt.AlignTop
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 14
            Card {
                title: page.who ? page.who.name + (page.who.spec !== "Unknown" ? " · " + page.who.spec : "") : ""
                subtitle: page.who ? page.num(page.rate(page.who, page.about)) + " " + (page.kinds.find(k => k.id === page.about)?.unit ?? "") + ", " + page.num(page.who[page.about].total) + " in all"
                    + (page.about === "healing" && page.who.healing.over > 0 ? ", " + Math.round(100 * page.who.healing.over / (page.who.healing.over + page.who.healing.total)) + "% overhealing" : "") : ""
                headerItems: UiButton { visible: page.me !== null && page.who?.id !== page.me?.id; small: true; label: "Back to me"; onClicked: page.chosen = "" }
                Flow {
                    visible: page.overTime.length > 1
                    Layout.fillWidth: true
                    spacing: 14
                    Repeater {
                        model: page.overTime
                        Row {
                            id: key
                            required property var modelData
                            spacing: 6
                            Rectangle { width: 14; height: 3; radius: 1; color: key.modelData.color; anchors.verticalCenter: parent.verticalCenter }
                            Label { text: key.modelData.label; color: Ui.subtext; font.pixelSize: Ui.fontSize - 1 }
                        }
                    }
                }
                Chart {
                    Layout.fillWidth: true
                    series: page.overTime
                    from: 0
                    to: Math.max(10, page.f?.seconds ?? 10)
                    format: v => page.num(v)
                    timeFormat: t => page.clock(t)
                    markT: page.f?.deaths.find(d => d.id === page.who?.id)?.at ?? NaN
                    markLabel: "died"
                }
            }
            Card {
                title: "Spells"
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Label { text: "Spell"; color: Ui.subtext; font.pixelSize: Ui.fontSize - 1; Layout.fillWidth: true }
                    Repeater {
                        model: ["Total", "%", "Hits", "Crit", "Average", "Biggest"]
                        Cell { required property string modelData; text: modelData; color: Ui.subtext; font.pixelSize: Ui.fontSize - 1; wide: ["%", "Hits", "Crit"].includes(modelData) ? 40 : 52 }
                    }
                }
                Repeater {
                    model: Math.min(25, page.who?.[page.about].spells.length ?? 0)
                    Item {
                        id: spell
                        required property int index
                        readonly property var s: page.who?.[page.about].spells[index] ?? null
                        readonly property real largest: page.who?.[page.about].spells[0]?.total ?? 1
                        Layout.fillWidth: true
                        implicitHeight: 26
                        Rectangle { anchors { left: parent.left; bottom: parent.bottom } height: 3; radius: 1; width: parent.width * (spell.s?.total ?? 0) / Math.max(1, spell.largest); color: page.tint(page.who?.class ?? ""); opacity: 0.7 }
                        RowLayout {
                            anchors { fill: parent; bottomMargin: 3 }
                            spacing: 8
                            Label { text: spell.s ? spell.s.name + (spell.s.pet ? " (" + spell.s.pet + ")" : "") : ""; font.pixelSize: Ui.fontSize; wrapMode: Text.NoWrap; elide: Text.ElideRight; Layout.fillWidth: true }
                            Cell { text: page.num(spell.s?.total ?? 0) }
                            Cell { text: (100 * (spell.s?.total ?? 0) / Math.max(1, page.who?.[page.about].total ?? 1)).toFixed(1); wide: 40; font.bold: true }
                            Cell { text: String(spell.s?.hits ?? 0); wide: 40 }
                            Cell { text: Math.round(100 * (spell.s?.crits ?? 0) / Math.max(1, spell.s?.hits ?? 1)) + "%"; wide: 40 }
                            Cell { text: page.num((spell.s?.total ?? 0) / Math.max(1, spell.s?.hits ?? 1)) }
                            Cell { text: page.num(spell.s?.most ?? 0) }
                        }
                        HoverHandler { id: over }
                        Tip {
                            when: over.hovered
                            text: !spell.s ? "" : [spell.s.name, spell.s.casts > 0 ? spell.s.casts + " casts, " + page.num(spell.s.total / spell.s.casts) + " each, one every " + (page.seconds / spell.s.casts).toFixed(1) + " s" : "",
                                spell.s.over > 0 ? Math.round(100 * spell.s.over / (spell.s.over + spell.s.total)) + "% overhealing" : ""].filter(x => x).join(" · ")
                        }
                    }
                }
            }
            Card {
                title: page.about === "damage" ? "Targets" : page.about === "healing" ? "Who it healed" : "What hit"
                Repeater {
                    model: page.who?.[page.about].others.length ?? 0
                    RowLayout {
                        id: other
                        required property int index
                        readonly property var o: page.who?.[page.about].others[index] ?? ["", 0]
                        Layout.fillWidth: true
                        Label { text: other.o[0]; font.pixelSize: Ui.fontSize; wrapMode: Text.NoWrap; elide: Text.ElideRight; Layout.fillWidth: true }
                        Cell { text: page.num(other.o[1]) }
                        Cell { text: (100 * other.o[1] / Math.max(1, page.who?.[page.about].total ?? 1)).toFixed(1) + "%"; font.bold: true }
                    }
                }
            }
        }
    }

    // a death, and on a click its last seconds
    component Death: ColumnLayout {
        id: death
        property var d: null
        property bool open: d?.me ?? false
        Layout.fillWidth: true
        spacing: 2
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 28
            radius: 4
            color: dm.containsMouse ? Ui.surface : Ui.sunken
            Rectangle { width: 4; height: parent.height; radius: 2; color: page.tint(death.d?.class ?? "") }
            RowLayout {
                anchors { fill: parent; leftMargin: 10; rightMargin: 8 }
                spacing: 8
                Cell { text: page.clock(death.d?.at ?? 0); wide: 34; color: Ui.subtext }
                Label { text: death.d?.name ?? ""; font.bold: death.d?.me ?? false; font.pixelSize: Ui.fontSize; wrapMode: Text.NoWrap; elide: Text.ElideRight; Layout.fillWidth: true; Layout.preferredWidth: 100 }
                Label { text: death.d ? death.d.to + (death.d.by ? " (" + death.d.by + ")" : "") : ""; font.pixelSize: Ui.fontSize; wrapMode: Text.NoWrap; elide: Text.ElideRight; Layout.fillWidth: true; Layout.preferredWidth: 200; horizontalAlignment: Text.AlignRight }
            }
            MouseArea { id: dm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: death.open = !death.open }
        }
        Repeater {
            model: death.open ? death.d?.recap ?? [] : []
            RowLayout {
                id: moment
                required property var modelData
                Layout.fillWidth: true
                Layout.leftMargin: 14; Layout.rightMargin: 8
                spacing: 8
                Cell { text: "-" + moment.modelData.before.toFixed(1); wide: 34; color: Ui.subtext }
                Label { text: moment.modelData.name + (moment.modelData.by ? " (" + moment.modelData.by + ")" : ""); font.pixelSize: Ui.fontSize; wrapMode: Text.NoWrap; elide: Text.ElideRight; Layout.fillWidth: true }
                Label { visible: moment.modelData.absorbed > 0; text: page.num(moment.modelData.absorbed) + " absorbed"; color: Ui.subtext; font.pixelSize: Ui.fontSize - 1; wrapMode: Text.NoWrap }
                Cell { text: (moment.modelData.amount > 0 ? "+" : "") + page.num(moment.modelData.amount); color: moment.modelData.amount > 0 ? Ui.green : Ui.red; wide: 60 }
                Cell { text: moment.modelData.health === null ? "" : moment.modelData.health + "%"; wide: 40 }
            }
        }
    }
}
