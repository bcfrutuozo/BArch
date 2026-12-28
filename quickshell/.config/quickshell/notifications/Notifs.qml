pragma Singleton

// Notifs.qml — servidor de notificações da barra (substitui o swaync).
// Recebe as notificações de todos os apps (inclusive Brave/Chromium, que usam as notificações
// nativas do sistema), mostra os balões (NotificationPopups) e guarda o histórico (NotificationCenter).
//
//   popups   entradas visíveis como balão agora
//   list     histórico: TODAS as notificações, até você limpar (× na central ou Clear All).
//            Fica salvo em ~/.local/state/quickshell/notifications.json (sobrevive a reinícios).
//   dnd      não perturbe: nenhum balão nem som; tudo vai direto para o histórico
//   som      cada notificação toca um som (fora do não perturbe). Respeita o app quando ele
//            pede silêncio (suppress-sound) ou manda o próprio som (sound-file / sound-name).
//            O som próprio fica fora do repo (é da Microsoft, o repo é público): ~/.local/share/sounds/barch/
//            notify.wav (o "Windows Notify System Generic.wav" de C:\Windows\Media) e, opcional, critical.wav;
//            sem eles, o tema freedesktop (pacote sound-theme-freedesktop).
//
// Cada entrada do histórico é uma cópia própria da notificação. Enquanto o app mantém a
// notificação aberta, a entrada também guarda a original (notif) para a imagem e os botões;
// quando o app a fecha, a cópia continua no histórico.
//
// IPC:  qs ipc call notifs dnd | clear | test | dndSet <bool> | dndStatus | post <title> <body> <urgency> <app> <{actions: [...]}>
//       (as que respondem JSON são usadas pelo barch, em ~/.local/bin)

pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Hyprland
import Quickshell.Services.Notifications

Singleton {
    id: root

    property bool dnd: false
    property var popups: []                  // entradas em balão
    property var list: []                    // histórico, mais antigas primeiro
    readonly property int count: list.length
    property int maxHistory: 200

    property bool soundEnabled: true
    property real soundVolume: 1.0          // volume do som (1.0 = normal; até ~2.0 amplifica)
    property string soundDir: "/usr/share/sounds/freedesktop/stereo/"
    property string ownSoundDir: Quickshell.env("HOME") + "/.local/share/sounds/barch/"
    // candidatos em ordem: toca o primeiro que existir
    property var soundNormal: [ownSoundDir + "notify.wav", soundDir + "message-new-instant.oga"]
    property var soundCritical: [ownSoundDir + "critical.wav", ownSoundDir + "notify.wav", soundDir + "complete.oga"]
    property real lastSound: 0

    readonly property string stateDir: Quickshell.env("HOME") + "/.local/state/quickshell"
    readonly property string dndPath: stateDir + "/dnd"
    readonly property string historyPath: stateDir + "/notifications.json"

    // ---------- entrada do histórico ----------
    Component {
        id: entryComp
        QtObject {
            property QtObject notif: null     // a notificação original, enquanto o app a mantém
            property int nid: 0
            property string appName: ""
            property string appIcon: ""
            property string desktopEntry: ""
            property string summary: ""
            property string body: ""
            property string image: ""         // imagem enviada pelo app (só vale enquanto ela existe)
            property bool critical: false
            property bool low: false
            property real expireTimeout: 0
            property real time: Date.now()
            property var actions: []          // botões próprios (barch notify --action): [{text, cmd}]
        }
    }

    function makeEntry(props) { return entryComp.createObject(root, root.asPhone(root.asWebApp(props))) }

    // ---------- apps web com janela própria ----------
    // O navegador assina a notificação ("Brave Origin") e põe o endereço do site na primeira linha do
    // corpo. Estes são apps nossos: ganham o próprio nome e ícone, o endereço some, e o clique acha a
    // janela deles (desktopEntry faz parte da classe), não a do navegador.
    readonly property var webApps: [
        { site: "web.whatsapp.com", name: "WhatsApp", icon: "/usr/share/icons/Papirus/64x64/apps/whatsapp.svg" }
    ]
    // o endereço, sozinho ou como link, na primeira linha
    function siteOf(body) {
        const first = (body || "").split("\n")[0].replace(/<[^>]*>/g, "").trim()
        return first.replace(/^https?:\/\//, "").replace(/\/$/, "")
    }
    function webAppOf(body, entry) { return webApps.find(a => root.siteOf(body) === a.site || (entry || "").includes(a.site)) || null }
    function withoutSite(body) {
        return webApps.some(a => a.site === root.siteOf(body)) ? body.split("\n").slice(1).join("\n").trim() : body
    }
    function asWebApp(props) {
        const app = webAppOf(props.body, props.desktopEntry)
        return app ? Object.assign({}, props, { appName: app.name, appIcon: app.icon, desktopEntry: app.site,
                                                body: withoutSite(props.body) }) : props
    }
    function isWebApp(e) { return webApps.some(a => a.site === e.desktopEntry) }

    // ---------- iPhone (BlueFerry) ----------
    // Tudo chega assinado "BlueFerry", com o app no título: "📱 App · título", "💬 contato" (SMS e iMessage),
    // "📞 ligação". Aqui cada uma fica com o nome e o ícone do app do iPhone, como se viesse dele.
    // desktopEntry "iphone.messages" ou "iphone.app" marca de onde veio (o histórico guarda).
    // Os ícones são do Papirus pelo caminho (o Qt da barra não usa esse tema); phoneIcons são os de outro nome.
    readonly property string papirus: "/usr/share/icons/Papirus/64x64/"
    property var papirusApps: ({})
    Process {
        running: true
        command: ["ls", root.papirus + "apps"]
        stdout: StdioCollector {
            onStreamFinished: {
                const names = {}
                for (const f of text.split("\n")) if (f.endsWith(".svg")) names[f.slice(0, -4)] = true
                root.papirusApps = names
            }
        }
    }
    readonly property var phoneIcons: ({
        "mail": "internet-mail", "e-mail": "internet-mail", "calendário": "office-calendar", "calendar": "office-calendar",
        "relógio": "preferences-system-time",
        "mapas": "maps", "fotos": "multimedia-photo-viewer", "x": "twitter", "messages": "internet-chat"
    })
    function plainTitle(t) {
        return t.replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&quot;/g, '"').replace(/&#(x27|39);/g, "'").replace(/&amp;/g, "&")
    }
    function phoneIcon(app) {
        const name = app.toLowerCase()
        const icon = [phoneIcons[name], name.replace(/\s+/g, "-"), name.split(" ")[0]].find(i => papirusApps[i] === true)
        return papirus + (icon ? "apps/" + icon : "devices/phone") + ".svg"
    }
    function asPhone(props) {
        if (props.appName !== "BlueFerry") return props
        const m = /^(📱|💬|📞) ([\s\S]*)$/.exec(props.summary || "")
        const title = root.plainTitle(m ? m[2] : props.summary || "")
        let app = "iPhone", summary = title
        if (m && m[1] === "💬") app = "Messages"
        else if (m && m[1] === "📞") app = "Phone"
        else if (m) {
            const parts = title.split(" · ")
            app = parts[0]
            summary = parts.slice(1).join(" · ")
        }
        return Object.assign({}, props, {
            appName: app, summary: summary, appIcon: root.phoneIcon(app),
            image: (props.image || "").includes("phone-symbolic") ? "" : props.image || "",
            desktopEntry: app === "Messages" ? "iphone.messages" : "iphone.app"
        })
    }
    function isPhone(e) { return e.desktopEntry.startsWith("iphone.") }
    // a foto do contato vai redonda no lugar do ícone, e o ícone do app ao lado do nome
    function isContact(e) { return e.image !== "" && (isWebApp(e) || isPhone(e)) }

    function serialize() {
        return JSON.stringify(list.map(e => ({
            appName: e.appName, appIcon: e.appIcon, desktopEntry: e.desktopEntry,
            summary: e.summary, body: e.body, critical: e.critical, time: e.time, actions: e.actions
        })))
    }
    Timer { id: saveTimer; interval: 800; onTriggered: root.writeFile(root.historyPath, root.serialize()) }
    function save() { saveTimer.restart() }

    function writeFile(path, content) {
        Quickshell.execDetached(["sh", "-c", 'mkdir -p "$(dirname "$1")" && printf "%s" "$2" > "$1"',
                                 "sh", path, content])
    }

    FileView {
        path: root.historyPath
        onLoaded: {
            try {
                const saved = JSON.parse(text())
                root.list = saved.map(s => root.makeEntry(s)).concat(root.list)
            } catch (e) {}
            root.adoptAll()
        }
        onLoadFailed: root.adoptAll()
    }

    // ---------- servidor ----------
    function entryFor(n) {
        return root.makeEntry({
            notif: n, nid: n.id, appName: n.appName, appIcon: n.appIcon, desktopEntry: n.desktopEntry,
            summary: n.summary, body: n.body, image: n.image,
            critical: n.urgency === NotificationUrgency.Critical,
            low: n.urgency === NotificationUrgency.Low,
            expireTimeout: n.expireTimeout, time: Date.now()
        })
    }
    function follow(n, e) {
        // o app pode atualizar a notificação (ex.: progresso, nova mensagem na mesma conversa)
        n.summaryChanged.connect(() => { e.summary = root.asPhone({ appName: n.appName, summary: n.summary }).summary; root.save() })
        n.bodyChanged.connect(() => { e.body = root.withoutSite(n.body); root.save() })
        n.imageChanged.connect(() => e.image = n.image.includes("phone-symbolic") ? "" : n.image)
        // quando o app (ou um clique) fecha a notificação, a cópia fica no histórico
        n.closed.connect(() => { e.notif = null; e.image = ""; root.hidePopup(e) })
    }
    // The notifications still open when the bar reloaded, handed over by the server: each goes back to its entry of the
    // history (saved in the file, its actions work again). A transient one has none and has had its time.
    property var carried: []
    property bool restored: false            // the history file was read
    function adoptAll() {
        restored = true
        const all = carried
        carried = []
        for (const n of all) {
            const e = entryFor(n)
            if (n.transient && !isPhone(e)) { n.dismiss(); continue }
            const old = list.find(x => !x.notif && x.appName === e.appName && x.summary === e.summary && x.body === e.body)
            if (old) { old.notif = n; old.nid = n.id; old.image = e.image } else list = list.concat([e])
            follow(n, old || e)
        }
    }
    NotificationServer {
        id: server
        keepOnReload: true
        persistenceSupported: true
        bodySupported: true
        bodyMarkupSupported: true
        bodyHyperlinksSupported: false
        bodyImagesSupported: false
        actionsSupported: true
        actionIconsSupported: false
        imageSupported: true

        onNotification: n => {
            n.tracked = true
            // DIAG temporário (foto do WhatsApp): só os campos de ícone/imagem, sem corpo
            if (((n.body || "") + (n.desktopEntry || "")).includes("web.whatsapp.com"))
                console.log("[wa-diag] appIcon=", JSON.stringify(n.appIcon), "| image=", JSON.stringify(n.image),
                            "| hints=", JSON.stringify(Object.keys(n.hints || {})))
            // the bar only reloaded: it was shown already, no balloon and no sound again
            if (n.lastGeneration) {
                root.carried = root.carried.concat([n])
                if (root.restored) root.adoptAll()
                return
            }

            const e = root.entryFor(n)
            root.follow(n, e)

            // as dos apps do iPhone vêm "transient", mas são mensagens como as outras: ficam no histórico
            root.post(e, n.transient && !root.isPhone(e), n.hints || {})

            // mensagem nova: o ícone do WhatsApp na bandeja muda (barch-whatsapp)
            if (e.desktopEntry === "web.whatsapp.com")
                Quickshell.execDetached(["busctl", "--user", "call", "org.barch.WhatsApp", "/StatusNotifierItem", "org.barch.WhatsApp", "Message"])
        }
    }

    // Mostra uma entrada: histórico, balão e som. Usada pelo servidor (DBus) e pelo IPC (barch notify).
    // "transient" (ex.: aviso de volume) só aparece em balão, não vai para o histórico.
    function post(e, transient, hints) {
        if (!transient) {
            let l = list.concat([e])
            if (l.length > maxHistory) l = l.slice(l.length - maxHistory)
            list = l
            save()
        }
        if (!dnd) {
            popups = popups.concat([e])
            playSound(e.critical, hints)
        }
        console.log("[notifs]", e.appName, "|", e.summary, "| dnd:", dnd, "| popups:", popups.length)
    }

    // ---------- som ----------
    function playSound(critical, hints) {
        if (!soundEnabled) return
        const h = hints || {}
        if (h["suppress-sound"]) return
        const now = Date.now()
        if (now - lastSound < 400) return          // várias de uma vez: um som só
        lastSound = now

        let file = h["sound-file"] || ""
        if (file.startsWith("file://")) file = file.slice(7)
        if (!file && h["sound-name"])
            file = soundDir + h["sound-name"] + ".oga"
        const files = file ? [file] : (critical ? soundCritical : soundNormal)
        Quickshell.execDetached(["sh", "-c", 'v=$1; shift; for f; do [ -f "$f" ] && exec pw-play --volume "$v" "$f"; done',
                                 "sh", String(soundVolume)].concat(files))
    }

    // ---------- ações ----------
    // tira o balão da tela; continua no histórico
    function hidePopup(e) {
        if (popups.indexOf(e) >= 0) console.log("[notifs] hide popup:", e.summary)
        if (popups.indexOf(e) >= 0) popups = popups.filter(p => p !== e)
        // not in the history: nothing else would ever close it, and it would come back when the bar reloads
        if (e.notif && list.indexOf(e) < 0) e.notif.expire()
    }

    // remove do histórico (× na central)
    function remove(e) {
        hidePopup(e)
        list = list.filter(x => x !== e)
        if (e.notif) e.notif.dismiss()
        save()
    }

    function clearAll() {
        for (const e of list) if (e.notif) e.notif.dismiss()
        popups = []
        list = []
        save()
    }

    // tempo do balão na tela (ms); 0 = fica até você fechar
    function timeoutFor(e) {
        if (e.critical) return 0
        if (e.expireTimeout > 0) return Math.max(e.expireTimeout, 2000)
        return e.low ? 3500 : 6000
    }

    function timeText(e) {
        const m = Math.floor((Date.now() - e.time) / 60000)
        if (m < 1) return "now"
        if (m < 60) return m + "m"
        const h = Math.floor(m / 60)
        return h < 24 ? h + "h" : Math.floor(h / 24) + "d"
    }

    // our own notices (barch notify --app) that have a drawing of theirs
    readonly property var ownIcons: ({ "Calendar": Quickshell.shellDir + "/agenda/calendar.svg" })
    // ícone: a imagem que veio na notificação, o ícone do app, o do .desktop, ou o nosso
    function iconFor(e) {
        if (e.image) return e.image
        const ic = e.appIcon
        if (ic) return ic.startsWith("/") ? "file://" + ic
                     : ic.startsWith("file://") || ic.startsWith("image://") ? ic
                     : Quickshell.iconPath(ic, true)
        if (e.desktopEntry) {
            const d = DesktopEntries.byId(e.desktopEntry)
            if (d && d.icon) return Quickshell.iconPath(d.icon, true)
        }
        if (ownIcons[e.appName]) return "file://" + ownIcons[e.appName]
        return ""
    }

    // botões: os próprios da entrada (comandos, valem também no histórico) e os do app, enquanto
    // ele mantém a notificação aberta
    function actionsOf(e) {
        const out = (e.actions || []).slice()
        if (!e.notif) return out
        for (let i = 0; i < e.notif.actions.length; i++) {
            const a = e.notif.actions[i]
            if (a.identifier === "settings" && isWebApp(e)) continue     // as configurações do navegador
            if (a.identifier !== "default" && a.text !== "") out.push(a)
        }
        return out
    }

    // clique: avisa o app (o navegador troca para a aba certa) e traz a janela dele para a frente.
    // A entrada continua no histórico.
    function activate(e) {
        if (e.notif) {
            const acts = e.notif.actions
            for (let i = 0; i < acts.length; i++)
                if (acts[i].identifier === "default") { acts[i].invoke(); break }
        }
        hidePopup(e)
        if (isPhone(e)) {
            // não há janela do app aqui; uma mensagem antiga (já fechada pelo BlueFerry) abre a lista
            if (!e.notif && e.desktopEntry === "iphone.messages") Quickshell.execDetached(["uwsm", "app", "--", "blueferry-quickshell"])
            return
        }
        focusApp(e)
    }

    function invokeAction(e, action) {
        hidePopup(e)
        if (action.cmd) {                     // botão próprio: roda o comando
            Quickshell.execDetached(["sh", "-c", action.cmd])
            return
        }
        action.invoke()
        if (!isPhone(e)) focusApp(e)
    }

    property string focusKey: ""
    function focusApp(e) {
        const key = (e.desktopEntry || e.appName || "").toLowerCase()
        if (!key) return
        focusKey = key
        focusProc.running = true
    }
    Process {
        id: focusProc
        command: ["hyprctl", "clients", "-j"]
        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    const key = root.focusKey
                    const short = key.split(/[\s.-]/)[0]          // "brave-browser" -> "brave"
                    const clients = JSON.parse(text)
                    const c = clients.find(c => (c.class || "").toLowerCase() === key)
                           || clients.find(c => (c.class || "").toLowerCase().includes(key))
                           || clients.find(c => short.length > 2 && (c.class || "").toLowerCase().includes(short))
                    if (c) Hyprland.dispatch('hl.dsp.focus({ window = "address:' + c.address + '" })')
                } catch (err) {}
            }
        }
    }

    // ---------- não perturbe (lembrado entre reinícios) ----------
    FileView {
        path: root.dndPath
        onLoaded: root.dnd = text().trim() === "1"
    }
    function setDnd(on) {
        dnd = on
        if (on) popups = []
        writeFile(dndPath, on ? "1" : "0")
    }

    // relógio para atualizar os "5m", "2h"…
    property int tick: 0
    Timer { interval: 30000; running: root.count > 0; repeat: true; onTriggered: root.tick++ }

    IpcHandler {
        target: "notifs"
        function dnd(): string { root.setDnd(!root.dnd); return "dnd: " + (root.dnd ? "on" : "off") }
        function clear(): void { root.clearAll() }
        // quantas notificações chegaram desde <segundos desde 1970> (a tela de bloqueio usa)
        function awayCount(since: string): string {
            const t = Number(since) * 1000
            return String(root.list.filter(e => e.time >= t).length)
        }
        function dndSet(on: bool): string { root.setDnd(on); return JSON.stringify({ ok: true, dnd: root.dnd }) }
        function dndStatus(): string { return JSON.stringify({ ok: true, dnd: root.dnd }) }
        // notificação da própria barra, sem passar pelo DBus (barch notify). urgency: low | normal | critical
        // actions: JSON {"actions": [{"text": "Investigate", "cmd": "comando de shell"}]} ("" = nenhum botão).
        // Vai dentro de um objeto porque o "qs ipc call" tira os colchetes de um argumento "[...]".
        function post(summary: string, body: string, urgency: string, app: string, actions: string): string {
            if (summary === "") return JSON.stringify({ ok: false, error: "empty title" })
            if (urgency !== "low" && urgency !== "normal" && urgency !== "critical")
                return JSON.stringify({ ok: false, error: "urgency must be low, normal or critical" })
            let acts = []
            try { acts = actions ? JSON.parse(actions).actions : [] } catch (err) {
                return JSON.stringify({ ok: false, error: "actions: invalid JSON" })
            }
            if (!Array.isArray(acts) || acts.some(a => !a || typeof a.text !== "string" || typeof a.cmd !== "string"))
                return JSON.stringify({ ok: false, error: "actions: expected {\"actions\": [{text, cmd}]}" })
            root.post(root.makeEntry({
                appName: app || "barch", summary: summary, body: body, actions: acts,
                critical: urgency === "critical", low: urgency === "low", time: Date.now()
            }), false, {})
            return JSON.stringify({ ok: true, dnd: root.dnd })
        }
        function test(): void {
            Quickshell.execDetached(["notify-send", "-a", "Quickshell", "-i", "dialog-information",
                                     "Test notification", "This is how notifications look now."])
        }
    }
}
