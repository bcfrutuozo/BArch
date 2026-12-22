// Voice.qml — estado do controle por voz (voice.py, serviço barch-voice.service) para a barra:
// lê ~/.local/state/barch/voice/state.json, que o daemon reescreve a cada mudança (ready, hearing, processing,
// thinking, speaking, dictating, transcribing, error, off), e pergunta ao systemd se o serviço está ligado.
// Super+B grava um comando (`voice.py command`), Super+D um ditado; o que o daemon quer confirmar vem em
// "confirm" e é a janela VoiceConfirm que responde. Usado pelo VoiceWidget (ilha da barra), pelo tile Voice do
// Control Center e pelo barch (IPC "voice").
// O idioma (languages.json: os do whisper, com a voz do Piper de cada um) vem no state.json e é
// trocado por `voice.py language <code>`. O ditado (Super+D, `voice.py dictate`) tem os estados
// dictating e transcribing e um idioma próprio: "follow" (o mesmo da voz) ou um código.
pragma Singleton

pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root

    readonly property string script: Quickshell.shellDir + "/voice/voice.py"
    readonly property string stateFile: Quickshell.env("HOME") + "/.local/state/barch/voice/state.json"
    readonly property string unit: "barch-voice.service"

    property bool running: false            // o serviço está ativo
    property bool enabled: false            // o serviço está habilitado (liga com a sessão)
    property string state: "off"            // o que o daemon está fazendo
    property var question: null            // { id, text }: something waiting for a yes or a no
    property string heard: ""               // a última frase entendida
    property string said: ""                // a última resposta falada
    property string error: ""
    property bool whisper: false            // whisper.cpp e o modelo encontrados
    property bool tts: false                // piper encontrado
    property string model: ""
    property real changed: 0                // quando o estado mudou (ms), para o texto sumir sozinho
    property string language: "pt"          // o idioma em que escuta e responde (código do whisper, ou "auto")
    property string languageName: "Portuguese"
    property string languageNative: "Português"
    property bool voiceReady: true          // a voz do Piper desse idioma está baixada
    property string downloading: ""         // a voz sendo baixada agora
    property string dictationLanguage: "follow"     // "follow" = o mesmo idioma em que escuta
    property string dictationName: "Portuguese"     // o idioma que o ditado usa de fato
    property var languages: []              // languages.json: [{ code, name, native, voice, latin }]
    property bool busy: false

    // o que o daemon diz só vale com o serviço de pé (o state.json fica para trás quando ele morre)
    readonly property string current: running ? state : "off"
    readonly property bool active: running && state !== "off"
    readonly property bool awake: state === "hearing" || state === "processing" || state === "thinking"
    readonly property bool speaking: state === "speaking"
    readonly property bool dictating: running && (state === "dictating" || state === "transcribing")
    readonly property bool degraded: running && (state === "error" || !whisper)

    readonly property string label: !running ? "Off"
                                  : state === "error" ? (error || "Error")
                                  : !whisper ? "whisper.cpp missing"
                                  : state === "dictating" ? "Dictating… (Super+D to end)"
                                  : state === "transcribing" ? "Writing the dictation…"
                                  : state === "hearing" ? "Listening… (Super+B to end)"
                                  : state === "processing" ? "Understanding…"
                                  : state === "thinking" ? "Asking Claude…"
                                  : state === "speaking" ? "Speaking"
                                  : state === "starting" ? "Starting…"
                                  : "Super+B, then say it"

    FileView {
        id: stateView
        path: root.stateFile
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: {
            try {
                const s = JSON.parse(text())
                root.state = s.state || "off"
                root.question = s.confirm || null
                root.heard = s.heard || ""
                root.said = s.said || ""
                root.error = s.error || ""
                root.whisper = s.whisper === true
                root.tts = s.tts === true
                root.model = s.model || ""
                if (s.language) {
                    root.language = s.language
                    root.languageName = s.language_name || s.language
                    root.languageNative = s.language_native || ""
                    root.voiceReady = s.voice_ready !== false
                    root.downloading = s.downloading || ""
                    root.dictationLanguage = s.dictation_language || "follow"
                    root.dictationName = s.dictation_language_name || root.languageName
                }
                root.changed = Date.now()
            } catch (e) {}
        }
    }

    FileView {
        path: Quickshell.shellDir + "/voice/languages.json"
        printErrors: false
        onLoaded: { try { root.languages = JSON.parse(text()).languages || [] } catch (e) {} }
    }
    function languageLabel(code) {
        const e = languages.find(l => l.code === code)
        return !e ? code : e.code === "auto" ? "Automatic" : e.name === e.native ? e.name : e.name + " · " + e.native
    }

    Process {
        id: unitProc
        command: ["sh", "-c", "systemctl --user is-active " + root.unit + "; systemctl --user is-enabled " + root.unit]
        stdout: StdioCollector {
            onStreamFinished: {
                const l = text.trim().split("\n")
                const was = root.running
                root.running = l[0] === "active" || l[0] === "activating"
                root.enabled = (l[1] || "").trim() === "enabled"
                if (root.running && !was) stateView.reload()     // the daemon's first state.json may predate the watch
            }
        }
    }
    Timer { interval: root.busy ? 1000 : 5000; running: true; repeat: true; triggeredOnStart: true; onTriggered: root.refresh() }
    Timer { id: later; interval: 1500; onTriggered: root.refresh() }

    function refresh() { if (!unitProc.running) unitProc.running = true }

    Process {
        id: action
        onExited: { root.busy = false; root.refresh(); later.restart() }
    }
    function control(args) {
        if (action.running) return
        root.busy = true
        action.command = args
        action.running = true
    }
    function start() { control(["systemctl", "--user", "start", unit]) }
    function stop() { control(["systemctl", "--user", "stop", unit]) }
    function toggleService() { if (running) stop(); else start() }
    // through barch: it starts the service when it is stopped
    function command(action) { Quickshell.execDetached([Quickshell.env("HOME") + "/.local/bin/barch", "voice", "command", action || "toggle"]) }
    function answer(yes) {
        if (!question) return
        Quickshell.execDetached(["python3", "-I", script, "confirm", yes ? "yes" : "no", String(question.id)])
        question = null
    }
    function say(text) { Quickshell.execDetached(["python3", "-I", script, "say", text]) }
    function setLanguage(code) {
        if (!languages.some(l => l.code === code)) return false
        root.language = code                  // na hora; o state.json confirma
        root.languageName = (languages.find(l => l.code === code) || {}).name || code
        control(["python3", "-I", script, "language", code])
        return true
    }

    function dictate(action) { Quickshell.execDetached(["python3", "-I", script, "dictate", action || "toggle"]) }
    function setDictationLanguage(code) {
        if (code !== "follow" && !languages.some(l => l.code === code)) return false
        root.dictationLanguage = code
        control(["python3", "-I", script, "dictation-language", code])
        return true
    }

    // ---- IPC (barch voice ...) ----
    function status() {
        return { ok: true, running: running, enabled: enabled, state: current, question: question, heard: heard, said: said,
                 error: error, whisper: whisper, tts: tts, model: model, label: label,
                 language: language, language_name: languageName, voice_ready: voiceReady, downloading: downloading,
                 dictating: dictating, dictation_language: dictationLanguage, dictation_language_name: dictationName }
    }
    IpcHandler {
        target: "voice"
        function status(): string { root.refresh(); return JSON.stringify(root.status()) }
        function on(): string { root.start(); return JSON.stringify(root.status()) }
        function off(): string { root.stop(); return JSON.stringify(root.status()) }
        function toggle(): string { root.toggleService(); return JSON.stringify(root.status()) }
        function command(action: string): string { root.command(action); return JSON.stringify({ ok: true }) }
        function answer(yes: bool): string { const was = root.question !== null; root.answer(yes); return JSON.stringify({ ok: was }) }
        function language(code: string): string {
            if (!root.setLanguage(code)) return JSON.stringify({ ok: false, error: "unknown language " + code })
            return JSON.stringify(root.status())
        }
        function dictate(action: string): string { root.dictate(action); return JSON.stringify({ ok: true }) }
        function dictationLanguage(code: string): string {
            if (!root.setDictationLanguage(code)) return JSON.stringify({ ok: false, error: "unknown language " + code })
            return JSON.stringify(root.status())
        }
        function languages(): string {
            return JSON.stringify({ ok: true, language: root.language, languages: root.languages.map(l => ({ code: l.code, name: l.name, native: l.native, voice: l.voice })) })
        }
    }
}
