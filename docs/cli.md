# barch CLI

Every subcommand; `barch help` prints the same with more detail.

`barch` is the stable command line for scripts (and agents). It only asks the bar over Quickshell
IPC, so it does exactly what the Control Center does; the bar has to be running.

```bash
barch notify "Backup" "Finished in 4 min" [--critical|--low] [--app NAME] [--action "Label=command"]
barch theme light|dark|auto|room|look|status   barch theme dark|light <palette>   barch theme palettes
barch theme edit [<palette>]       # the palette editor (own window), live preview on the whole desktop
barch theme from-image <image> [--id ID] [--label NAME] [--dark|--light]   # a palette from a picture → editor
barch theme delete|export <palette>
barch wallpaper list|status        barch wallpaper <photo> [--lock|--desktop]   # stays, in its own mode (night or day); both by default
barch wallpaper rotate [--night|--day]   # all of a mode's photos in turn, half an hour each
barch wallpaper add --night|--day [--name NAME] <picture>...   # your own, into that mode's rotation
barch wallpaper remove <photo> | turn <photo> on|off           # one of yours; whether any photo takes turns
barch wallpaper render             # makes the files that are missing (the bar does it at each start)
barch hypr [edit] [<page>]         # Control's Hyprland section (every option of the installed version, monitors, binds…)
barch hypr get|set|reset|list|status [<option>] [<value>]   # the same file from a shell (see apps.md)
barch center [<page>]              # Control's System section: GPU, UPS, services, timers, failures, agent, snapshots, journal (nas, firewalls: its House section)
barch backup browse [<page>]       # Control's Backup section: snapshots, files, restore into ~/Restore
barch packages [<page>]            # Control's Packages section: installed, orphans, updates, pacnew, repo lists, history
barch mixer [<page>]               # Audio Mixer: devices, per-app volume and routing, sample rate
barch files [<folder or file>]    # BArch Files, the file manager (docs/files.md); an open window takes it in a new tab
barch files inside <archive>      # a zip, 7z, tar... opened as a folder
barch files integrate [on|off|status]   # the other programs' open and save dialogs, "show in folder" and folders go to it
barch view [<file>]               # BArch View: pictures and PDFs (docs/view.md)
barch shot region|window|screen [<seconds>]   # a capture, saved and opened to draw on (docs/shot.md)
barch shot pin [<seconds>]        # an area, kept on the screen over the other windows
barch shot [<picture>]            # draws on that one; without it, the captures already taken
barch monitor [cpu|memory|gpu|disk|net]   # BArch Monitor: who uses the machine (docs/monitor.md)
barch monitor overview|case|performance|sensors|hardware   # the machine drawn with its power, or as it stands in its case, its charts, every sensor, what the machine is made of
barch notes [new|today|tasks|<title or file>]   # BArch Notes: Markdown notes in one folder (docs/notes.md)
barch disks [<disk or image>]     # BArch Disks: partitions, health, speed, format, write an image (docs/disks.md)
barch armory [<mode>]             # WoW character against the top 50 of its spec: raid|mm|solo|2v2|3v3|blitz; explain [<mode>]: told by Claude
barch armory week [--force]       # reads the best of all 40 WoW specs for the week, and what changed since the last (Tuesdays, by itself)
barch armory vault                # what is left of the week: Great Vault, quests to hand in; key: a Warcraft Logs key, for the top 50 raiders
barch armory logs [pack|unpack NAME]  # the combat logs: list, pack the old ones (some 17 times smaller, nothing lost), one back as a text
barch perf [browse] | on | off     # every game's recorded sessions, Windows against each Linux kernel; browse: BArch Control's pages
barch armory sim                  # SimulationCraft over every set I can make of what I own; simc: (re)build it; addon: its addon into the game
barch clip [<file>]                # Clip: crop, turn, mirror and trim a video, preview it, save it (see apps.md)
barch clip info <file>             # size as displayed, fps, codec, HDR, rotation, audio
barch clip export <file> [--crop W:H:X:Y] [--rotate 90|180|270] [--flip h|v|hv] [--from T] [--to T] [-o OUT] [--replace]
barch hdr on|off|status            barch sdr <nits>|status
barch monitor side on|off|status   barch caffeine on|off|status
barch nightlight on|off|status     barch dnd on|off|status
barch hud on|off|toggle|status     # MangoHud in games (Ctrl+Alt+P, the Control Center's Game HUD)
barch peek on|off|status           # the bar in front of everything, a fullscreen game included (tapping Super twice)
barch anon on [region]|off|toggle|status   # Anonymous Mode: VPN + kill switch + Mullvad Browser as default + hostname out of DHCP
barch vpn on [region]|off|toggle|status|regions|region <id>|auto
barch gamepad [status]|rumble [address]|disconnect [address]   # Bluetooth gamepads: battery, vibrate (which one is it), disconnect
barch iphone [status]|reconnect|sound [pc|phone|toggle]|open   # the iPhone (BlueFerry): battery, what is connected, its sound here or on it; its messages window
barch spotify [status]|connect <client id>|seek <s>   # Spotify's Web API: the cover and the seeking of what the iPhone plays in it (bar.md)
barch phone info [--show]|see|trust   # everything the phone connected here tells, iPhone or Android; see: its page in BArch Control (see bar.md)
barch health [--refresh]           # .pacnew, failed services, TPM, backup, cleanup
barch health dismiss check|backup|cleanup   # hide that alert until it happens again (cleanup: skip this month)
barch tray [list] | order <key>... | reset | arrange [on|off]   # the right island's icons (tray apps and widgets) in the order kept; arrange: drag them
barch inbox [--refresh]            # what waits for a decision: music/video review, library, books, failures, health, agents
barch claude [--refresh]           # the Claude plan's usage: 5-hour session, week, Fable share, resets, plan, agents' spend
barch control [page] | build | sync       # BArch Control on a section or page (machine/lighting, system/gpu, house/nas, books...); one window, brought to the front
barch rgb [status]|apply|on|off|control on|off|color <tone|#hex>|brightness <0-100>|effect static|rainbow|flash [tone] [n]   # the machine's lights (see theme.md)
barch drop [status]|setup|open     # BArch Drop: files and links from the iPhone (see apps.md); setup = QR + Shortcut
barch whatsapp [show]|<link>|hide|toggle|status|quit   # WhatsApp in a Brave window, resident in the tray (see apps.md)
barch voice on|off|toggle|status   # the voice service (see voice.md)
barch voice command [start|stop|toggle|cancel]   # a voice command (Super+B) · confirm yes|no: the confirmation window
barch voice match "abre o terminal"  # which command a sentence hits, running nothing · test "..." runs it
barch voice say "texto"            # speak · reload (commands.json) · log · setup [--install]
barch voice lang [<code>|list]     # the language of the commands (pt, en, es, auto…)
barch voice dictate [start|stop|toggle|cancel]   # dictation (Super+D): typed in the focused window
barch voice dictate lang [<code>|follow|list]     # its language; follow = the commands' one
barch backup init|run|check [--full]|status|list|restore [SNAPSHOT] <path>...   # restic to the NAS, verified weekly (see backup.md)
barch bootstick status|update [--force]|init <mount>   # the Arch live USB on the newest monthly ISO, its signed boot file asks a password (see machine.md)
barch rules list|test <event> [k=v..]|fire <id>|enable|disable <id>|lint|edit   # agent/rules.json (see agent.md)
barch events status|log [n] [--filter x] [--since 7d]   # the daemon and what happened (windows, VPN, boots, costs…)
barch metrics list|series <metric> [--since 24h]|summary   # metrics.db: temperatures, load, boots, failures, Claude cost
barch nas status [--no-certs]|setup   # the NAS now, through Unraid's API: array, disks, pools, containers, Unraid's warnings, certificates
barch disk repair                  # /games when it did not mount: repaired (ntfsfix) if NTFS refuses it, then mounted
barch disk status                  # the local disks: SMART (temperature, wear, spare, media errors, self-test), btrfs counters, last scrub
barch mouse status                 # the Scimitar's battery over USB (through barch-lightsd while it runs): receiver, cable, asleep
barch ups status | battery YYYY-MM  # the UPS over USB: battery, mains, load, power cuts (see bar.md); the month its battery was put in
barch ups saver on|off|settle|status  # the graphics card held down, as a power cut does by itself; settle: off unless still on battery
barch sensors                      # who listens to barch-sensors, the one reader of the machine, and what it costs (see monitor.md)
barch psu status|watch [seconds]   # the MSI power supply over USB: power, efficiency, temperature, each 12V-2x6 wire (see machine.md)
barch repo status|update           # BArch against GitHub: what is new there or only here; fast-forward to it (see agent.md)
barch fw status|clients|blocked [site] [n]|setup   # the pfSense firewalls through their REST API: gateways, IPsec, DNSBL, leases, blocks (see nas.md)
barch agent ask "why is X slow?"   # Claude in a terminal in ~/BArch (the launcher's "a ")
barch agent list|run|report|continue <task>   # scheduled tasks (see agent.md)
barch agent dismiss [<task>|all]   # a warn/alert report stops counting in the Center and the Inbox (it stays in the history)
barch failure <unit> [--system]    # what OnFailure= calls: log + notification (see agent.md)
barch failure list [<unit>] · dismiss|delete [<unit>|all]   # the saved logs: seen (kept, no longer counted) or removed
barch snapshot list                # safety snapshot pairs of the agent sessions
barch aur review                   # verdict on the pending AUR updates
barch wow [last|list|arena|show|hide]  # World of Warcraft: the last boss fights and arena match, from the combat log (see apps.md)
barch calendar connect|sync|event|edit|new|delete   # the mail server's calendar (CalDAV) in the bar's agenda (see bar.md)
barch finance import [--dry-run]   # C6 Bank statements → Firefly (see finance.md)
barch player [browse] [albums|artists|tracks|genres|queue|favorites|recent|lyrics|stats|viz|eq|settings]   # the Player (see player.md)
barch player play|pause|toggle|next|prev|stop|status · volume <0-100|±n> · seek <s|±s> · like · shuffle [on|off] · repeat [off|all|one]
barch player album|play-album|queue-album "<Artist/Album>" · playlist <name> · search "<text>" · catalog [status|refresh [--full]]
barch player eq [on|off|toggle|<preset>|band <1-10> <dB>|preamp <dB>]   # the equalizer; no argument: its state and the presets
barch player plex [status|sessions]   # what was told to Plex (Tautulli's source) and Plex's Now Playing
barch player show|hide|quit            # the window back · closed with the music on (the bar gets a button) · stop everything
barch music status|browse|list|show|resolve|retry|reject|scan   # the NAS music pipeline and its review queue (see music.md)
barch music accept-year [--dry-run] [--older-than DAYS]   # the review albums waiting only on a year-only date: all resolved as YYYY-01-01
barch music library [list|show|compare|tag|skip|retry] "<Artist/Album>" [<release>]   # the Library tab from a shell (see music.md)
barch music library reorder "<Artist/Album>" <release>   # the same songs in another order: files renumbered and renamed to MusicBrainz's, tagged
barch music library delete "<Artist/Album>" [<release>]  # the files out of /music (/music/.library-trash, 30 days); Lidarr searches the album again
barch music library fix "<Artist/Album>" ["hint"]   # Claude ties one library album to MusicBrainz (compare, then tag)
barch music artists [all] · show "<folder>" · find "<name>"   # the artist folders against Lidarr's artists (the Artists tab)
barch music artists link "<folder>" <mbid> · move "<folder>" "<into>" [--replace] · add <mbid> · remove <id> · skip "<folder>"
barch music agent-sweep [library|review|all] [--parallel N] [--limit N] · status · stop   # Claude over everything waiting, detached
barch music covers check [artist]|list|apply|undo|keep|pick|propose <Artist/Album>   # scans with a frame -> the clean artwork
barch music covers ask <Artist/Album> "keep the red frame"   # Claude adapts one or finds another, as a proposal
barch music cover <id> <file|URL> [label]   # the cover you found for an album waiting on it: checked, then the album runs
barch music cover-ask <id> ["hint"]   # Claude searches the web for it and runs the album (the music-cover rule does this alone)
barch music fix <id> ["hint"]         # Fix with Agent: Claude takes the album over (release, date, cover, merge) until it is in
barch music rescan <id>               # the download taken in again from scratch (a torrent split wrong by an older version)
barch music retitle "<Artist/Album>" "<title>"   # the ALBUM tag (as given) and the folder of an album in /music; Plex and Lidarr told
barch music mb-add <id>               # an edition MusicBrainz lacks: its release editor opens in the browser filled in from the download
barch music lidarr-artists|lidarr-albums <artist>|lidarr-search <ids>|lidarr-profile <name> ...|lidarr-list <Type> <name> field=value..
                                   # what Lidarr tracks, search albums, metadata profiles (studio albums only), import lists
barch music seeds [days] [--live]|check   # seeding until ratio 3 / 90 days (music and video), and what the removed ones seeded, per tracker
barch music lidarr-queue|lidarr-queue-remove <ids>|all|lidarr-commands|lidarr-cancel <id>   # what Lidarr is downloading and running
barch music lidarr-enforce         # the library's rule on every artist now: BArch profile, every album without a file monitored (hourly by itself)
barch music lidarr-artist-set all|<ids> --new-albums all|new|none [--monitored on|off]   # what happens to an album that shows up later
barch books browse [search|shelf|requests|rejected|downloads]   # Control's Books section (see books.md)
barch video browse [search|movies|series|downloads|dub]   # Control's Video section: add, checklist, releases, queue, dub
barch torrents browse [overview|sources|torrents]   # Control's Torrents section: qBittorrent's ratio, upload and download over time
barch torrents status|summary [range]|sources [indexer|category|tracker] [range]|top [range] [n]   # the same numbers in a shell (range: 24h, 7d, 30d, 1y, all)
barch torrents sample|restart|install   # read qBittorrent now · restart the service · copy it to the NAS (server/torrents)
barch books search <query> · shelf · want|unwant <id> · sync   # Hardcover through Shelfmark, Want to Read
barch books requests [status] · show|releases <id> [--query Q] [--source S] · fulfil <id> --pick N · accept <id> · reject|reopen <id>
barch books fix <id> ["hint"]         # Claude takes a request no source matched and downloads the right release
barch video status|list [state]|show <id>   # the PT-BR pipeline on the NAS (server/video): dub muxed into each movie and episode (s<id>x<season>)
barch video retry|skip|unskip <id> · use <id> <guid> · search <id> "query" · add <id> <url> · fix <id> ["hint"] · scan · digest · install
barch video foreign · audit [--foreign]   # files with audio beyond the original and PT-BR (the pipeline trims them)
barch mic toggle|start|stop|status   # record the microphone into ~/Recording (Super+R)
barch replay share [file] [--from 12 --to 40]
                                   # newest replay (or FILE) → <name>-share.mp4 for WhatsApp status:
                                   # H.264 ≤1080p30, HDR tone mapped to SDR, at most 60 s
```

Every command takes `--json`. Exit codes: `0` ok, `1` the bar refused, `2` usage, `3` bar not reachable.
On the QML side these are the `IpcHandler`s `control`, `theme`, `wallpaper`, `notifs`, `health`, `inbox`, `claude`, `vpn`, `anon`, `gamepad`, `iphone` and `voice` (`qs ipc show`).
