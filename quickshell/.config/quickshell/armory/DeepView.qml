// DeepView.qml — a fight in full (agent/wow_deep.py), as on Warcraft Logs: the lines of whoever is chosen over the whole of it, a
// stretch taken by dragging that every number below follows, and under the same times the casts, buffs, enemies and deaths.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: deep
    readonly property var d: Store.deepFight
    required property var look                       // LivePage: its colors and numbers
    readonly property real whole: d?.seconds ?? 1
    readonly property var players: d?.players ?? []
    readonly property var me: players.find(p => p.me) ?? players[0] ?? null
    property string kind: "damage"
    readonly property string unit: kind === "damage" ? "DPS" : kind === "healing" ? "HPS" : "taken/s"
    property string tab: "everyone"
    readonly property var tabs: [{ id: "everyone", label: "Everyone" }, { id: "against", label: "Side by side" }, { id: "casts", label: "Casts" }, { id: "buffs", label: "Buffs and debuffs" },
        { id: "hurt", label: "What hit" }, { id: "better", label: "What to improve" }]
    property int averageOver: 10
    property real from: 0
    property real to: 60
    readonly property bool cut: from > 0 || to < Math.ceil(whole)
    readonly property real span: Math.max(1, Math.min(to, whole) - from)
    property real hoverT: -1
    property var drawn: []                           // the players with a line
    property string versus: ""
    readonly property var other: players.find(p => p.id === versus) ?? null
    readonly property real padL: width < 620 ? 96 : 168
    spacing: 14

    onDChanged: Qt.callLater(start)                  // players and me follow d, after this
    Component.onCompleted: start()
    function start() {
        if (!d) return
        from = 0; to = Math.ceil(whole)
        // healers look at healing, the rest at damage; next to me, who shares my spec, or else the best of my role
        kind = me?.role === "healer" ? "healing" : "damage"
        const rest = players.filter(p => p.id !== me?.id && p.role === me?.role).sort((a, b) => b[kind].total - a[kind].total)
        versus = (rest.find(p => p.spec === me?.spec) ?? rest[0] ?? players.find(p => p.id !== me?.id))?.id ?? ""
        drawn = [me?.id, ...rest.slice(0, 3).map(p => p.id)].filter((x, i, l) => x && l.indexOf(x) === i)
    }
    function toggle(id) { drawn = drawn.includes(id) ? drawn.filter(x => x !== id) : drawn.concat([id]).slice(-6) }

    // ---- the numbers of the stretch ----
    // sums[id][s]: everything up to that second, so that any stretch is one subtraction
    readonly property var sums: {
        const out = {}, n = Math.ceil(whole) + 2
        for (const p of players) {
            const each = new Array(n).fill(0)
            for (const s of p[kind].spells) for (let i = 0; i < s.v.length; i += w) each[Math.min(n - 1, s.v[i])] += s.v[i + 1]
            const up = [0]
            for (let i = 0; i < n; i++) up.push(up[i] + each[i])
            out[p.id] = up
        }
        return out
    }
    readonly property int w: kind === "healing" ? 5 : 4                  // numbers of each second in a spell's row
    function between(id, a, b) { const u = sums[id]; return u ? u[Math.max(0, Math.min(u.length - 1, b))] - u[Math.max(0, Math.min(u.length - 1, a))] : 0 }
    function total(p) { return p ? between(p.id, from, to) : 0 }
    function curve(id) {
        const out = [], r = averageOver / 2, n = Math.ceil(whole)
        for (let i = 0; i < n; i++) {
            const a = Math.max(0, Math.round(i + 0.5 - r)), b = Math.min(n, Math.max(a + 1, Math.round(i + 0.5 + r)))
            out.push(between(id, a, b) / (b - a))
        }
        return out
    }
    function piece(v, step) {                                            // [total, hits, crits, too much] of a spell in the stretch
        const out = [0, 0, 0, 0]
        for (let i = 0; i < v.length; i += step) if (v[i] >= from && v[i] < to) for (let k = 1; k < step; k++) out[k - 1] += v[i + k]
        return out
    }
    function inside(list) { return list.filter(t => t >= from && t < to) }
    function up(spans) { let t = 0; for (let i = 0; i < spans.length; i += 2) t += Math.max(0, Math.min(to, spans[i + 1]) - Math.max(from, spans[i])); return t / span }
    function pct(v) { return (100 * v).toFixed(v < 0.0995 ? 1 : 0) + "%" }
    function first(name) { return name.split(" ")[0] }
    // two of one class have the same color: the second is dashed, the third dotted
    readonly property var lines: drawn.map(id => players.find(p => p.id === id)).filter(p => p).map((p, i, l) => ({
        name: p.name, color: look.tint(p.class), first: p.me, dash: l.slice(0, i).filter(q => q.class === p.class).length, points: curve(p.id) }))
    readonly property var everyone: players.map(p => ({ p: p, v: total(p) })).filter(x => x.v > 0).sort((a, b) => b.v - a.v)
    readonly property real all: everyone.reduce((a, x) => a + x.v, 0)
    readonly property var deaths: (d?.deaths ?? []).filter(x => x.at >= from && x.at <= to)

    function spellsOf(p) {
        const out = {}
        if (p) for (const s of p[kind].spells) {
            const n = s.name + (s.pet ? " (" + s.pet + ")" : ""), v = piece(s.v, w)
            if (v[1] > 0) out[n] = { name: n, v: v, casts: s.pet ? 0 : inside(p.casts.find(c => c.name === s.name)?.at ?? []).length }
        }
        return out
    }
    readonly property var duel: {
        if (!me || tab !== "against") return []
        const a = spellsOf(me), b = spellsOf(other), names = Object.keys(a).concat(Object.keys(b).filter(n => !a[n])), none = { v: [0, 0, 0, 0], casts: 0 }
        return names.map(n => ({ n: n, a: a[n] ?? none, b: b[n] ?? none })).sort((x, y) => Math.max(y.a.v[0], y.b.v[0]) - Math.max(x.a.v[0], x.b.v[0])).slice(0, 40)
    }
    readonly property var goals: {
        if (!me || tab !== "against") return []
        const sum = p => (p?.[kind].others ?? []).reduce((all, o) => { all[o.name] = piece(o.v, 2)[0]; return all }, ({})), a = sum(me), b = sum(other)
        return [...new Set(Object.keys(a).concat(Object.keys(b)))].map(n => ({ n: n, a: a[n] ?? 0, b: b[n] ?? 0 })).filter(x => x.a + x.b > 0.002 * (total(me) + total(other))).sort((x, y) => y.a + y.b - x.a - x.b).slice(0, 15)
    }
    function gap(v) { return (v > 0 ? "+" : v < 0 ? "−" : "") + look.num(Math.abs(v)) }
    function tone(v, big) { return Math.abs(v) < 0.01 * big ? Ui.subtext : v > 0 ? Ui.green : Ui.red }

    component Lined: Lanes {
        Layout.fillWidth: true
        from: deep.from; to: deep.to; padL: deep.padL; hoverT: deep.hoverT
        clock: t => deep.look.clock(t)
        onHovered: t => deep.hoverT = t
    }
    component Pick: UiCombo {
        implicitWidth: 170
        value: deep.versus
        entries: deep.players.filter(p => p.id !== deep.me?.id).map(p => ({ label: p.name + " · " + p.spec, value: p.id }))
        onPicked: v => deep.versus = v
    }
    component Say: Label { color: Ui.subtext; font.pixelSize: Ui.fontSize - 1; Layout.fillWidth: true }

    // ---- the lines ----
    Card {
        title: "Over the fight"
        subtitle: deep.cut ? deep.look.clock(deep.from) + " to " + deep.look.clock(deep.to) + ": every number below is of this stretch." : "Drag over the lines to look at a stretch: every number below follows."
        stackBelow: 760
        headerItems: [
            UiButton { visible: deep.cut; small: true; primary: true; label: "Whole fight"; onClicked: { deep.from = 0; deep.to = Math.ceil(deep.whole) } },
            UiCombo { implicitWidth: 128; value: deep.kind; entries: [{ label: "Damage", value: "damage" }, { label: "Healing", value: "healing" }, { label: "Damage taken", value: "taken" }]; onPicked: v => deep.kind = v },
            UiCombo { implicitWidth: 128; value: deep.averageOver; entries: [{ label: "Each second", value: 1 }, { label: "Over 5 s", value: 5 }, { label: "Over 10 s", value: 10 }, { label: "Over 30 s", value: 30 }]; onPicked: v => deep.averageOver = v }
        ]
        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: deep.everyone
                Rectangle {
                    id: chip
                    required property var modelData
                    readonly property var line: deep.lines.find(l => l.name === modelData.p.name) ?? null
                    implicitWidth: cr.implicitWidth + 16; implicitHeight: 24
                    radius: 12
                    color: line ? Ui.surface : cm.containsMouse ? Ui.faint : "transparent"
                    border.width: 1; border.color: Ui.surface
                    Row {
                        id: cr
                        anchors.centerIn: parent
                        spacing: 6
                        Rectangle { width: 9; height: 9; radius: 5; color: deep.look.tint(chip.modelData.p.class); opacity: chip.line ? 1 : 0.4; anchors.verticalCenter: parent.verticalCenter }
                        Label { text: chip.modelData.p.name + (chip.line?.dash === 1 ? " - -" : chip.line?.dash === 2 ? " ···" : ""); color: chip.line ? Ui.text : Ui.subtext; font.bold: chip.modelData.p.me; font.pixelSize: Ui.fontSize - 1 }
                    }
                    MouseArea { id: cm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: deep.toggle(chip.modelData.p.id) }
                }
            }
        }
        TimeLines {
            Layout.fillWidth: true
            lines: deep.lines
            marks: (deep.d?.deaths ?? []).map(x => ({ t: x.at, color: x.me ? Ui.red : Ui.overlay }))
            from: deep.from; to: deep.to; padL: deep.padL; hoverT: deep.hoverT
            num: v => deep.look.num(v)
            clock: t => deep.look.clock(t)
            onHovered: t => deep.hoverT = t
            onChosen: (a, b) => { deep.from = a; deep.to = b }
        }
        Lined {
            tall: 24
            rows: (deep.d?.enemies ?? []).slice(0, 4).map(e => ({ label: e.name, color: Ui.red, level: e.v, note: "health" }))
                .concat([{ label: "Deaths", color: Ui.red, at: (deep.d?.deaths ?? []).map(x => x.at), note: String(deep.deaths.length),
                    each: s => (deep.d?.deaths ?? []).filter(x => Math.abs(x.at - s) <= 2).map(x => x.name + " (" + x.to + ")").join(", ") }])
        }
    }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: deep.tabs
            UiButton { required property var modelData; label: modelData.label; primary: deep.tab === modelData.id; onClicked: deep.tab = modelData.id }
        }
    }

    // ---- everyone ----
    Card {
        visible: deep.tab === "everyone"
        title: deep.kind === "damage" ? "Damage" : deep.kind === "healing" ? "Healing" : "Damage taken"
        subtitle: "A click draws or takes off a player's line."
        Sheet {
            picks: true
            columns: [{ title: "Player" }, { title: "Total", wide: 58 }, { title: deep.unit, wide: 54 }, { title: "%", wide: 46 }, { title: "Active", wide: 46, from: 560 }, { title: "Casts/min", wide: 62, from: 640 }, { title: "Crit", wide: 40, from: 700 }, { title: "Best 10 s", wide: 62, from: 760 }]
            rows: deep.tab !== "everyone" ? [] : deep.everyone.map((x, i) => {
                const p = x.p
                let hits = 0, crits = 0, best = 0
                for (const s of p[deep.kind].spells) { const v = deep.piece(s.v, deep.w); hits += v[1]; crits += v[2] }
                for (let s = deep.from; s + 10 <= deep.to; s++) best = Math.max(best, deep.between(p.id, s, s + 10) / 10)
                return { id: p.id, bold: p.me, on: deep.drawn.includes(p.id), tint: deep.look.tint(p.class), part: x.v / Math.max(1, deep.everyone[0].v),
                    cells: [(i + 1) + ".  " + p.name + (p.spec !== "Unknown" ? "  " + p.spec : ""), deep.look.num(x.v), deep.look.num(x.v / deep.span), deep.pct(x.v / Math.max(1, deep.all)), p.active + "%",
                        (deep.inside([].concat(...p.casts.map(c => c.at))).length * 60 / deep.span).toFixed(1), Math.round(100 * crits / Math.max(1, hits)) + "%", deep.look.num(best)] }
            })
            onPicked: r => deep.toggle(r.id)
        }
        Say { text: "Active is of the whole fight: the time spent on casts, at most a second and a half for each." }
    }
    Card {
        visible: deep.tab === "everyone"
        title: "Who did it when"
        subtitle: "Each second of the fight, the deeper the more; each player against their own best."
        Lined {
            rows: deep.tab !== "everyone" ? [] : deep.everyone.map(x => {
                const c = deep.curve(x.p.id), most = Math.max(1, ...c)
                return { label: x.p.name, first: x.p.me, color: deep.look.tint(x.p.class), heat: c.map(v => v / most), note: deep.look.num(x.v / deep.span), each: s => deep.look.num(c[s] ?? 0) + " " + deep.unit }
            })
        }
    }

    // ---- me and another ----
    Card {
        visible: deep.tab === "against"
        title: (deep.me?.name ?? "") + " and " + (deep.other?.name ?? "nobody")
        subtitle: deep.other ? deep.look.num(deep.total(deep.me) / deep.span) + " against " + deep.look.num(deep.total(deep.other) / deep.span) + " " + deep.unit
            + (deep.other.spec !== deep.me?.spec ? ". Another spec: compare the shape and the targets more than the spells." : "")
            + [deep.me, deep.other].map(p => ({ p: p, x: (deep.d?.deaths ?? []).find(x => x.id === p?.id) })).filter(x => x.x && x.x.at < deep.to).map(x => ". " + x.p.name + " died at " + deep.look.clock(x.x.at)).join("") : ""
        headerItems: Pick {}
        Sheet {
            columns: [{ title: "Spell" }, { title: "Mine", wide: 54 }, { title: "Casts", wide: 42, from: 620 }, { title: "Average", wide: 54, from: 760 }, { title: "Crit", wide: 40, from: 860 }, { title: deep.other?.name ?? "", wide: 74 }, { title: "Casts", wide: 42, from: 620 },
                { title: "Average", wide: 54, from: 760 }, { title: "Crit", wide: 40, from: 860 }, { title: "Difference", wide: 70 }]
            rows: deep.duel.map(x => {
                const a = x.a.v, b = x.b.v, g = (a[0] - b[0]) / deep.span, big = Math.max(deep.total(deep.me), deep.total(deep.other)) / deep.span
                return { tint: deep.look.tint(deep.me?.class ?? ""), part: a[0] / Math.max(1, deep.duel[0] ? Math.max(deep.duel[0].a.v[0], deep.duel[0].b.v[0]) : 1), colors: { 9: deep.tone(g, big) },
                    cells: [x.n, deep.look.num(a[0] / deep.span), x.a.casts || "", a[1] ? deep.look.num(a[0] / a[1]) : "", a[1] ? Math.round(100 * a[2] / a[1]) + "%" : "",
                        deep.look.num(b[0] / deep.span), x.b.casts || "", b[1] ? deep.look.num(b[0] / b[1]) : "", b[1] ? Math.round(100 * b[2] / b[1]) + "%" : "", deep.gap(g)] }
            })
        }
        Say { text: "Mine, the other's and the difference are " + deep.unit + "; the average is of each hit." }
    }
    Card {
        visible: deep.tab === "against"
        title: deep.kind === "damage" ? "Targets" : deep.kind === "healing" ? "Who was healed" : "Who hit"
        Sheet {
            columns: [{ title: "Name" }, { title: "Mine", wide: 60 }, { title: "%", wide: 46 }, { title: deep.other?.name ?? "", wide: 74 }, { title: "%", wide: 46 }]
            rows: deep.goals.map(x => ({ tint: deep.look.tint(deep.me?.class ?? ""), part: x.a / Math.max(1, deep.total(deep.me)),
                cells: [x.n, deep.look.num(x.a), deep.pct(x.a / Math.max(1, deep.total(deep.me))), deep.look.num(x.b), deep.pct(x.b / Math.max(1, deep.total(deep.other)))] }))
        }
    }

    // ---- casts ----
    Card {
        visible: deep.tab === "casts"
        title: "What the enemies cast"
        Lined { rows: deep.tab !== "casts" ? [] : (deep.d?.enemy_casts ?? []).map(e => ({ label: e.name, color: Ui.yellow, at: e.at, note: String(deep.inside(e.at).length), tip: e.by })) }
        Say { visible: (deep.d?.enemy_casts ?? []).length === 0; text: "Nothing." }
    }
    Repeater {
        model: deep.tab === "casts" ? [deep.me, deep.other].filter(p => p) : []
        Card {
            id: caster
            required property var modelData
            title: "Casts of " + modelData.name
            subtitle: modelData.cast + " in the fight, " + (modelData.cast * 60 / deep.whole).toFixed(1) + " a minute, active " + modelData.active + "% of the time. What the game casts by itself is here too."
            headerItems: Pick { visible: !caster.modelData.me }
            Lined { rows: caster.modelData.casts.map(c => ({ label: c.name, color: deep.look.tint(caster.modelData.class), at: c.at, note: String(deep.inside(c.at).length) })) }
        }
    }

    // ---- buffs ----
    Card {
        visible: deep.tab === "buffs"
        title: "How long each was on"
        subtitle: "Mine, and " + (deep.other?.name ?? "") + "'s beside it. One on since before the pull shows only if it ended."
        headerItems: Pick {}
    }
    Repeater {
        model: deep.tab === "buffs" ? [{ id: "buffs", title: "Buffs on me" }, { id: "debuffs", title: "My debuffs on the enemies" }, { id: "harms", title: "What the fight put on me" }] : []
        Card {
            id: auras
            required property var modelData
            title: modelData.title
            Lined {
                rows: (deep.me?.[auras.modelData.id] ?? []).map(b => ({ b: b, up: deep.up(b.spans) })).filter(x => x.up > 0).sort((x, y) => y.up - x.up).map(x => {
                    const o = deep.other?.[auras.modelData.id].find(y => y.name === x.b.name)
                    return { label: x.b.name, color: auras.modelData.id === "harms" ? Ui.red : deep.look.tint(deep.me.class), spans: x.b.spans, note: deep.pct(x.up) + (deep.padL > 150 && o ? " · " + deep.pct(deep.up(o.spans)) : ""),
                        tip: deep.pct(x.up) + " of the time" + (o ? ", " + deep.other.name + " " + deep.pct(deep.up(o.spans)) : "") }
                })
            }
        }
    }

    // ---- what hit ----
    Card {
        visible: deep.tab === "hurt"
        title: "What hit me"
        subtitle: "Beside it, what the middle player of the group took of the same."
        Sheet {
            columns: [{ title: "Spell" }, { title: "Total", wide: 58 }, { title: "Hits", wide: 40 }, { title: "Biggest", wide: 58, from: 560 }, { title: "The group", wide: 66 }, { title: "Difference", wide: 70 }]
            rows: {
                if (deep.tab !== "hurt" || !deep.me) return []
                const sum = (p, n) => { const s = p.taken.spells.find(x => x.name === n); return s ? deep.piece(s.v, 4)[0] : 0 }
                const mine = deep.me.taken.spells.map(s => ({ s: s, v: deep.piece(s.v, 4) })).filter(x => x.v[0] > 0).sort((a, b) => b.v[0] - a.v[0]), all = mine.reduce((a, x) => a + x.v[0], 0)
                return mine.slice(0, 25).map(x => {
                    const rest = deep.players.filter(p => p.id !== deep.me.id).map(p => sum(p, x.s.name)).sort((a, b) => a - b), middle = rest[Math.floor(rest.length / 2)] ?? 0, g = x.v[0] - middle
                    return { tint: Ui.red, part: x.v[0] / Math.max(1, mine[0].v[0]), colors: { 5: deep.tone(-g, all) }, cells: [x.s.name, deep.look.num(x.v[0]), String(x.v[1]), deep.look.num(x.s.most), deep.look.num(middle), deep.gap(g)] }
                })
            }
        }
    }
    Card {
        visible: deep.tab === "hurt"
        title: "Deaths"
        subtitle: deep.deaths.length === 0 ? "Nobody died here." : "In the order they happened; the last seconds of each are in the summary."
        Sheet {
            visible: deep.deaths.length > 0
            columns: [{ title: "Player" }, { title: "At", wide: 44 }, { title: "To", wide: 260 }]
            rows: deep.tab !== "hurt" ? [] : deep.deaths.map(x => ({ bold: x.me, tint: deep.look.tint(x.class), part: x.me ? 1 : 0, cells: [x.name, deep.look.clock(x.at), x.to + (x.by ? " (" + x.by + ")" : "")] }))
        }
    }

    // ---- what to improve ----
    Card {
        visible: deep.tab === "better"
        title: "What to improve"
        subtitle: deep.d?.advice ? "Of the whole fight, what weighs the most first." : "Worked out for boss fights only. The resources below are of any."
        Repeater {
            model: deep.d?.advice?.faults ?? []
            RowLayout {
                id: fault
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 10
                Label { text: String(fault.index + 1); color: Ui.accent; font.bold: true }
                Label { text: fault.modelData; Layout.fillWidth: true }
            }
        }
        Say { visible: deep.d?.advice?.faults.length === 0; text: "Nothing: a clean fight." }
    }
    Card {
        visible: deep.tab === "better" && (deep.d?.advice?.cooldowns.length ?? 0) + (deep.d?.advice?.pauses.length ?? 0) > 0
        title: "Cooldowns and pauses"
        Lined {
            tall: 24
            rows: {
                const a = deep.d?.advice
                if (!a || !deep.me) return []
                const c = deep.look.tint(deep.me.class)
                return a.cooldowns.map(x => ({ label: x.name, color: c, at: deep.me.casts.find(y => y.name === x.name)?.at ?? [], note: x.used + " of " + x.max, tip: x.max + " would fit" }))
                    .concat([{ label: "Pauses", color: Ui.yellow, spans: [].concat(...a.pauses.map(p => [p.at, p.at + p.s])), note: String(a.pauses.length), tip: "more than two and a half seconds with nothing cast" },
                        { label: "Defensives", color: Ui.green, at: a.defensives.map(x => x.at), note: String(a.defensives.length), each: s => a.defensives.filter(x => Math.abs(x.at - s) <= 2).map(x => x.name).join(", ") }])
            }
        }
    }
    Card {
        id: powers
        readonly property var list: (deep.me?.power ?? []).filter(x => x.gained > 0 && x.name !== "Mana")
        visible: deep.tab === "better" && list.length > 0
        title: "Resources"
        subtitle: list.map(x => x.name + ": " + x.gained + " gained, " + x.wasted + " wasted (" + deep.pct(x.wasted / Math.max(1, x.gained + x.wasted)) + ")").join(" · ")
        Sheet {
            columns: [{ title: "From" }, { title: "Gained", wide: 60 }, { title: "Wasted", wide: 60 }, { title: "%", wide: 46 }]
            rows: [].concat(...powers.list.map(x => x.by)).map(b => ({ tint: Ui.yellow, part: b[2] / Math.max(1, b[1] + b[2]), cells: [b[0], String(b[1]), String(b[2]), deep.pct(b[2] / Math.max(1, b[1] + b[2]))] }))
        }
    }
}
