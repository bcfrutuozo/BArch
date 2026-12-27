// sections.js: the sections of BArch Control's sidebar and their pages (Main.qml), and the search over them.
// `words` is what else finds a page: what is on it, in English and Portuguese, lower case and without accents.
// `linux` and `windows`: only there (a section, or for `windows` a page: the UPS is in System on Linux).
// `parts` are places inside a page ("section/page/part", which the section's component knows as `sub`).
.pragma library

var all = [
    { id: "system", label: "System", words: "center sistema", icon: "󰍛", file: "linux/SystemSection.qml", linux: true, pages: [
        { id: "overview", label: "Overview", words: "health failed units reports next timers saude resumo visao geral", icon: "󰋼" },
        { id: "gpu", label: "GPU", words: "graphics card nvidia rtx vram clocks fan temperature overclock tuning nvenc 12v-2x6 cable placa de video ventoinha temperatura", icon: "󰢮" },
        { id: "ups", label: "UPS", words: "power cut outage battery mains voltage load ragtech nobreak no-break queda de energia luz bateria carga", icon: "\u{F06A5}" },
        { id: "phone", label: "Phone", words: "iphone android mobile cell imei iccid serial battery health storage operator signal celular telefone bateria armazenamento operadora sinal chip", icon: "\u{F011C}" },
        { id: "services", label: "Services", words: "systemd units daemon start stop restart servicos", icon: "󰒓" },
        { id: "timers", label: "Timers", words: "systemd schedule cron agendamentos temporizadores", icon: "󰔛" },
        { id: "failures", label: "Failures", words: "crash errors investigate ignored units falhas erros", icon: "󰀦" },
        { id: "agent", label: "Agent", words: "claude tasks reports ask ai scheduled agente tarefas relatorios", icon: "󰚩" },
        { id: "automation", label: "Automation", words: "events rules reactions automacao regras eventos", icon: "󱐋" },
        { id: "history", label: "Metrics", words: "history charts cpu load temperatures disk latency power claude cost metricas graficos processador custo", icon: "󰄨" },
        { id: "snapshots", label: "Snapshots", words: "snapper btrfs restore undo safety", icon: "󰁯" },
        { id: "journal", label: "Journal", words: "logs journalctl registro", icon: "󰌱" }
    ] },
    { id: "hypr", label: "Hyprland", words: "window manager compositor wm janelas", icon: "󰖲", file: "linux/HyprSection.qml", linux: true, pages: [
        { id: "options", label: "Options", words: "settings gaps borders opacity configuracoes opcoes ajustes", icon: "󰒓", parts: [
            { id: "general", label: "General", words: "gaps borders layout resize bordas espacos" },
            { id: "decoration", label: "Decoration", words: "blur rounding shadow opacity dim transparency desfoque sombra transparencia" },
            { id: "animations", label: "Animations", words: "enable animacoes" },
            { id: "input", label: "Input", words: "keyboard layout mouse sensitivity repeat numlock follow focus teclado" },
            { id: "gestures", label: "Gestures", words: "swipe touchpad gestos" },
            { id: "group", label: "Groups", words: "tabs tabbed groupbar grupos abas" },
            { id: "misc", label: "Misc", words: "vrr dpms splash logo swallow" },
            { id: "binds", label: "Binds", words: "scroll workspace pass mouse" },
            { id: "cursor", label: "Cursor", words: "pointer hide zoom inactive ponteiro" },
            { id: "render", label: "Render", words: "direct scanout tearing hdr color management" },
            { id: "xwayland", label: "XWayland", words: "x11 scaling" }
        ] },
        { id: "monitors", label: "Monitors", words: "display resolution refresh rate hz scale hdr sdr brightness vrr icc telas resolucao brilho", icon: "󰍹" },
        { id: "binds", label: "Key binds", words: "keybindings shortcuts hotkeys keyboard atalhos teclas teclado", icon: "󰌌" },
        { id: "animations", label: "Animations", words: "curves beziers springs speed animacoes curvas", icon: "󰑓" },
        { id: "rules", label: "Rules", words: "window workspace layer float opacity match regras janelas", icon: "󰓆" },
        { id: "devices", label: "Devices", words: "mouse sensitivity acceleration touchpad dispositivos sensibilidade", icon: "󰍽" },
        { id: "startup", label: "Startup", words: "autostart exec environment variables gestures inicializacao variaveis gestos", icon: "󰐊" },
        { id: "idle", label: "Idle & lock", words: "hypridle screen off suspend sleep timeout inhibitors lockscreen bloqueio tela suspender ocioso", icon: "󰒲" },
        { id: "nightlight", label: "Night light", words: "hyprsunset color temperature gamma warm blue luz noturna", icon: "󰖔" },
        { id: "files", label: "Files", words: "lua config settings.json editor arquivos", icon: "󰈙" }
    ] },
    { id: "machine", label: "Machine", words: "hardware maquina computador", icon: "󰌵", file: "", pages: [
        { id: "psu", label: "Power supply", words: "power consumption watts voltage wires 12v-2x6 safeguard fonte consumo energia", icon: "󰚥", file: "PsuPage.qml" },
        { id: "lighting", label: "Lighting", words: "lights rgb led colors effects brightness keyboard fans openrgb luzes iluminacao cores", icon: "󰌵", file: "LightingPage.qml" },
        { id: "screen", label: "Board screen", words: "dashboard display lcd clock monitoring video animation tela da placa painel relogio", icon: "\u{F0379}", file: "ScreenPage.qml" },
        { id: "keys", label: "Keys and buttons", words: "mouse scimitar macros battery side buttons corsair teclas botoes bateria", icon: "\u{F030C}", file: "KeysPage.qml" }
    ] },
    { id: "performance", label: "Performance", words: "games fps desempenho", icon: "\u{F04C5}", file: "PerformanceSection.qml", pages: [
        { id: "sessions", label: "Sessions", words: "games fps frames frametime benchmark recordings jogos sessoes quadros", icon: "\u{F02DA}" },
        { id: "compare", label: "Windows × Linux", words: "games fps kernels comparison benchmark jogos comparar", icon: "\u{F04E1}" }
    ] },
    { id: "look", label: "Look", words: "appearance aparencia visual", icon: "\u{F03D8}", file: "", pages: [
        { id: "theme", label: "Theme", words: "palette colors dracula catppuccin dark light mode accent tema paleta cores escuro claro", icon: "\u{F03D8}", file: "ThemePage.qml" },
        { id: "wallpaper", label: "Wallpaper", words: "background photos rotation lock screen papel de parede fundo fotos add own adicionar", icon: "\u{F0E09}", file: "WallpaperPage.qml" }
    ] },
    { id: "packages", label: "Packages", words: "pacman paru aur software programs pacotes programas", icon: "󰏖", file: "linux/PackagesSection.qml", linux: true, pages: [
        { id: "installed", label: "Installed", words: "apps uninstall remove orphans instalados", icon: "󰏖" },
        { id: "updates", label: "Updates & lists", words: "upgrade pacnew aur update all atualizacoes", icon: "󰚰" },
        { id: "history", label: "History", words: "pacman log historico", icon: "󰋚" }
    ] },
    { id: "backup", label: "Backup", words: "restic copia", icon: "󰁯", file: "BackupSection.qml", pages: [
        { id: "status", label: "Status", words: "restic repository run now estado", icon: "󰋼" },
        { id: "snapshots", label: "Snapshots", words: "restic versions copias", icon: "󰆼" },
        { id: "browse", label: "Browse & restore", words: "restic files find recover restaurar arquivos recuperar", icon: "󰉋" }
    ] },
    { id: "house", label: "House", words: "home network server casa rede servidor", icon: "\u{F048B}", file: "HouseSection.qml", pages: [
        { id: "nas", label: "NAS", words: "unraid array disks parity pools containers docker certificates server servidor discos", icon: "\u{F048B}" },
        { id: "ups", label: "UPS", words: "power cut outage battery mains voltage load ragtech nobreak no-break queda de energia luz bateria carga", icon: "\u{F06A5}", windows: true },
        { id: "firewalls", label: "Firewalls", words: "pfsense wan vpn ipsec dhcp clients dns network internet rede", icon: "\u{F0498}" },
        { id: "history", label: "History", words: "nas firewalls charts metrics latency historico graficos", icon: "\u{F02DA}" }
    ] },
    { id: "torrents", label: "Torrents", words: "qbittorrent seeding", icon: "󰇚", file: "TorrentsSection.qml", pages: [
        { id: "overview", label: "Overview", words: "ratio upload download speed velocidade", icon: "󰄪" },
        { id: "sources", label: "Sources", words: "trackers indexers fontes", icon: "󰒍" },
        { id: "torrents", label: "All torrents", words: "list seeding lista", icon: "󰈙" }
    ] },
    { id: "music", label: "Music", words: "flac songs musica musicas", icon: "󰝚", file: "MusicSection.qml", pages: [
        { id: "review", label: "Review", words: "decide pending queue musicbrainz pendentes revisar", icon: "󰀦" },
        { id: "albums", label: "Albums", words: "pipeline discos", icon: "󰀥" },
        { id: "covers", label: "Covers", words: "art images capas", icon: "󰋩" },
        { id: "library", label: "Library", words: "flac nas biblioteca", icon: "󰌱" },
        { id: "artists", label: "Artists", words: "bands artistas bandas", icon: "󰠃" },
        { id: "lidarr", label: "Lidarr & scan", words: "import new albums quality", icon: "󰒓" }
    ] },
    { id: "video", label: "Video", words: "plex radarr sonarr", icon: "󰎁", file: "VideoSection.qml", pages: [
        { id: "search", label: "Search", words: "find request radarr sonarr procurar buscar", icon: "󰍉" },
        { id: "movies", label: "Movies", words: "radarr films filmes", icon: "󰎁" },
        { id: "series", label: "Series", words: "sonarr tv shows episodes episodios", icon: "󰟞" },
        { id: "downloads", label: "Downloads", words: "queue fila baixando", icon: "󰇚" },
        { id: "dub", label: "PT-BR dub", words: "portuguese audio dubbing dublagem dublado", icon: "󰗊" }
    ] },
    { id: "books", label: "Books", words: "ebooks audiobooks shelfmark calibre reading livros leitura", icon: "󰂺", file: "BooksSection.qml", pages: [
        { id: "search", label: "Search", words: "find request procurar buscar", icon: "󰍉" },
        { id: "shelf", label: "Want to Read", words: "hardcover wishlist list lista quero ler", icon: "󰃀" },
        { id: "requests", label: "Requests", words: "queue releases pedidos fila", icon: "󰀦" },
        { id: "rejected", label: "Rejected", words: "refused recusados", icon: "󰜺" },
        { id: "downloads", label: "Downloads", words: "queue fila baixando", icon: "󰇚" }
    ] }
]

// lower case, no accents, only letters and digits
function plain(text) {
    return String(text).toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "").replace(/[^a-z0-9]+/g, " ").trim()
}

// one letter wrong, missing, extra or swapped with its neighbour, two in a long word
function near(typed, word) {
    const most = typed.length < 4 ? 0 : typed.length < 8 ? 1 : 2
    if (!most || Math.abs(typed.length - word.length) > most) return false
    let before = [], row = []
    for (let j = 0; j <= word.length; j++) row.push(j)
    for (let i = 1; i <= typed.length; i++) {
        const next = [i]
        for (let j = 1; j <= word.length; j++) {
            next.push(Math.min(row[j] + 1, next[j - 1] + 1, row[j - 1] + (typed[i - 1] === word[j - 1] ? 0 : 1)))
            if (i > 1 && j > 1 && typed[i - 1] === word[j - 2] && typed[i - 2] === word[j - 1]) next[j] = Math.min(next[j], before[j - 2] + 1)
        }
        before = row
        row = next
    }
    return row[word.length] <= most
}

// how well one typed word finds an entry, 0 = not at all
function score(typed, entry, loose) {
    const label = entry.plain.split(" ")
    if (label[0].startsWith(typed)) return label[0] === typed ? 70 : 65
    if (label.indexOf(typed) >= 0) return 60
    if (label.some(w => w.startsWith(typed))) return 50
    if (entry.words.indexOf(typed) >= 0) return 30
    if (entry.words.some(w => w.startsWith(typed))) return 20
    if (entry.parents.some(w => w.startsWith(typed))) return 10
    if (typed.length > 2 && entry.plain.indexOf(typed) >= 0) return 8
    if (!loose) return 0
    return label.some(w => near(typed, w)) ? 6 : entry.words.concat(entry.parents).some(w => near(typed, w)) ? 3 : 0
}

// every place of `sections`: { where, label, under, icon }
function places(sections) {
    const out = []
    const add = (where, item, icon, above) => out.push({
        where: where, label: item.label, icon: icon, under: above.join(" › "),
        plain: plain(item.label), words: plain(item.words || "").split(" "), parents: plain(above.join(" ")).split(" ")
    })
    for (const s of sections) {
        add(s.id, s, s.icon, [])
        for (const p of s.pages) {
            add(s.id + "/" + p.id, p, p.icon, [s.label])
            for (const part of p.parts || []) add(s.id + "/" + p.id + "/" + part.id, part, p.icon, [s.label, p.label])
        }
    }
    return out
}

// the places that answer to every word of `query`, the best first; a misspelled word counts only when nothing else does
function find(sections, query) {
    const typed = plain(query).split(" ").filter(w => w)
    if (!typed.length) return []
    const all = places(sections)
    for (const loose of [false, true]) {
        const found = []
        all.forEach((entry, order) => {
            let total = entry.plain === typed.join(" ") || entry.plain.replace(/ /g, "") === typed.join("") ? 100 : 0
            for (const w of typed) {
                const s = score(w, entry, loose)
                if (!s && total < 100) return
                total += s
            }
            found.push({ entry: entry, total: total, order: order })
        })
        if (found.length) return found.sort((a, b) => b.total - a.total || a.order - b.order).map(f => f.entry)
    }
    return []
}
