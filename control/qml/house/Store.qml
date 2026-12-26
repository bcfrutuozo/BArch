// Store.qml — the collector on the NAS (server/collector) through its HTTP API, for the pages of quickshell/center
// that show the NAS and the firewalls (they ask `barch` there: the same names here) and for this app's History.
pragma Singleton
pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import BArch.Machine

Singleton {
    id: store

    readonly property string confPath: Quickshell.env("HOME") + "/.config/barch/collector.json"
    property string url: ""
    property string token: ""
    readonly property bool configured: url !== "" && token !== ""
    property bool reachable: true
    property string problem: ""
    property int busy: 0

    // what the shared pages read
    property bool anon: false            // Anonymous Mode (Linux): the NAS is out of reach on purpose
    property var nas: ({})
    property real nasAt: 0               // ms
    readonly property bool nasBusy: busy > 0
    property var fw: ({})
    property real fwAt: 0
    readonly property bool fwBusy: busy > 0
    readonly property int fwSites: Object.keys(fw.sites || {}).length

    // what the UPS page (quickshell/center/UpsPage.qml) reads; it is here on Windows, on Linux in System
    readonly property string state: Quickshell.env("HOME") + "/.local/state/barch"
    readonly property string barch: Quickshell.env("HOME") + "/.local/bin/barch"
    property var summary: ({})          // new at each refresh: the charts load again
    function json(text, or) { try { return JSON.parse(text) } catch (e) { return or } }
    function showJournal(scope, unit) { }
    function say(text, bad) { problem = bad ? text : "" }
    property var ranDone: null
    Process {
        id: runner
        stdout: StdioCollector { id: ranOut }
        stderr: StdioCollector { id: ranErr }
        onExited: code => { const f = store.ranDone; store.ranDone = null; if (f) f(ranOut.text, ranErr.text, code) }
    }
    function run(command, cb) {
        if (runner.running) return
        ranDone = cb
        runner.command = command
        runner.running = true
    }

    // History
    property var metricList: []          // [{ source, metric, ts, value }]
    property var events: []
    property var spans: []
    property var status: ({})

    FileView {
        path: store.confPath
        blockLoading: true
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: {
            try { const c = JSON.parse(text()); store.url = (c.url || "").replace(/\/+$/, ""); store.token = c.token || "" } catch (e) {}
            store.refresh()
        }
    }

    Process {
        id: anonProc
        command: [Quickshell.env("HOME") + "/.local/bin/barch", "--json", "anon", "status"]
        stdout: StdioCollector { onStreamFinished: { try { store.anon = JSON.parse(text).on === true } catch (e) {} } }
    }

    // ask("GET", "/api/status", d => ..., () => ...): the second when there is no answer
    function ask(method, path, cb, failed) {
        if (!configured) { problem = "no collector in " + confPath; if (failed) failed(); return }
        busy++
        const mine = epoch
        const x = new XMLHttpRequest()
        x.timeout = 20000
        x.onreadystatechange = () => {
            if (x.readyState !== XMLHttpRequest.DONE) return
            busy--
            if (mine !== epoch) return          // the page that asked is gone
            let d = null
            try { d = JSON.parse(x.responseText) } catch (e) {}
            if (!d || !d.ok) {
                reachable = x.status !== 0
                problem = x.status === 401 ? "the collector refused the token" : x.status === 0 ? "the collector does not answer at " + url : (d && d.error) || "the collector answered " + x.status
                if (failed) failed()
                return
            }
            reachable = true
            problem = ""
            if (cb) cb(d)
        }
        x.open(method, url + path)
        x.setRequestHeader("X-Barch-Token", token)
        x.send()
    }

    function refresh() {
        if (!active || !configured) return
        if (Qt.platform.os === "linux") anonProc.running = true
        if (page === "nas") loadNas()
        else if (page === "firewalls") loadFw()
        else if (page === "ups") summary = {}
        else loadHistory()
    }
    function loadNas() {
        ask("GET", "/api/snapshot/nas", d => {
            nasAt = d.at * 1000
            const s = Object.assign({}, d.snapshot)
            s.configured = d.error !== "not configured"
            s.reachable = s.configured && d.error === "" && d.at > 0
            s.error = d.error
            nas = s
        }, () => { nas = { configured: true, reachable: false, error: problem } })
    }
    function loadFw() {
        ask("GET", "/api/snapshot/fw", d => {
            const sites = {}
            let at = 0
            for (const n of Object.keys(d.sites)) {
                const x = d.sites[n]
                sites[n] = Object.assign({}, x.snapshot, { site: n, reachable: x.error === "" && x.at > 0, auth: x.error !== "the API key was refused" && !/HTTP 40[13]/.test(x.error),
                                                           error: x.error || (x.at ? "" : "not asked yet") })
                at = Math.max(at, x.at)
            }
            fwAt = at * 1000
            fw = { configured: true, sites: sites, error: "" }
        }, () => { fw = { configured: true, sites: {}, error: problem } })
    }
    property string eventsRange: "7d"
    function loadHistory() {
        ask("GET", "/api/status", d => status = d)
        ask("GET", "/api/metrics", d => metricList = d.metrics)
        ask("GET", "/api/events?limit=100&range=" + eventsRange, d => events = d.events)
        ask("GET", "/api/hosts?range=" + eventsRange, d => spans = d.spans)
    }
    onEventsRangeChanged: if (active && page === "history") loadHistory()

    // Refresh on the pages: the collector asks again, then its answer is read
    function sampleNow() { ask("POST", "/api/sample", () => again.restart()) }
    function refreshNas(full) { sampleNow() }
    function refreshFw() { sampleNow() }
    Timer { id: again; interval: 4000; onTriggered: store.refresh() }

    function sourceOf(metric) { return /^(nas|cert)\./.test(metric) ? "nas" : /^fw\./.test(metric) ? "fw" : Report.host }
    function series(metric, since, cb) { seriesOf(sourceOf(metric), metric, since, cb) }
    function seriesOf(source, metric, since, cb) {
        ask("GET", "/api/series?source=" + encodeURIComponent(source) + "&metric=" + encodeURIComponent(metric) + "&range=" + since,
            d => cb(d), () => cb({ points: [] }))
    }

    // asked for only while it is on the screen
    property bool active: false
    property string page: ""          // asked for; `shown` follows it once the old page's requests are forgotten
    property string shown: ""
    property int epoch: 0
    onActiveChanged: { if (!active) { epoch++; shown = "" } else if (shown !== page) shown = page; refresh() }
    onPageChanged: { epoch++; shown = page; refresh() }
    Timer { interval: 60000; running: store.active; repeat: true; onTriggered: store.refresh() }

    function ago(ms) {
        if (!ms) return "never"
        const s = Math.max(0, Math.round((Date.now() - ms) / 1000))
        return s < 60 ? "just now" : s < 3600 ? Math.floor(s / 60) + " min ago" : s < 86400 ? Math.floor(s / 3600) + " h ago" : Math.floor(s / 86400) + " d ago"
    }
}
