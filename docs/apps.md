# The desktop apps

The windows of this desktop and the smaller services next to them. They open tiled like any other window (`hypr/conf/rules.lua`,
`barch-programs`); Super+F floats one. Only the file dialogs open floating.

**BArch Control** (`control/`, `barch control [section[/page]]`, "BArch Control" in the launcher) is the one window for
everything that is a system: System, Hyprland, Machine (power supply, lights, the board's screen, the mouse's buttons),
Look (theme, wallpaper), Packages, Backup, House (NAS, firewalls), Torrents, Music, Video and Books. The **search** above
the sections (Ctrl+K or Ctrl+F) finds a page by its name or by what is on it, in English or Portuguese ("wallpaper", "papel de parede",
"blur"), and forgives a typo; arrows choose, Enter opens it with its section, Esc clears. Until 2026-12-22 most
of these were Quickshell apps with a window each; their names in the launcher, their `barch` commands and the voice
commands still work and open their section. There is one window: a second call brings it to the front on the page asked
for. A section reads nothing while it is not on the screen. System, Hyprland and Packages exist only on Linux.
The pages still live in `quickshell/<app>/` and are compiled into the program: after changing one, `barch control build`.
Music, Books, Video, Torrents and Backup have their own pages here; the program itself is in `control/README.md`.

What stays apart, being tools and not systems: Audio Mixer and Clip (below), the [Player](player.md) and the
[palette editor](theme.md), Quickshell windows (`qs -p <dir>`, closing the window quits the process), and the WoW Armory
(below), a program of its own that runs on Windows too.

## Hyprland Settings

**Hyprland Settings** (BArch Control's Hyprland section, pages in `quickshell/hypr/`: "Hyprland Settings" in the
launcher, `barch hypr edit [page]`): every config option of the Hyprland version installed, read from
`hyprctl descriptions` (name, description, default, current value, range, enum) and typed with
the Lua stubs Hyprland ships (`/usr/share/hypr/stubs/hl.meta.lua`), so nothing is hardcoded
and a new release shows its new options by itself. Sections in a list, search across all of
them, and each option gets the control its type asks for: switch, slider + field, enum,
color (hex + hue/saturation/lightness/alpha popup), gradient (stops + angle), gaps (one or four
values), vec2, text with the choices the description lists. Every row says where the value
comes from (`conf/look.lua:9`), what Hyprland's default is, whether the bar's theme owns it
(border colors, rounding, background: change those in the palette editor) and has a reset.
More pages: **Monitors** (every field of `hl.monitor` per output, with the modes the output
reports), **Key binds** (everything `hyprctl binds` knows; add binds that run a command or a
Lua dispatcher, with flags and the `Group|Name` description of the shortcut sheet; turn a
bind of the files off with `hl.unbind`), **Animations** (the tree with enabled/speed/curve/style,
the bezier curves drawn, new beziers and springs), **Rules** (window, layer and workspace: the
files' ones read-only with their line, the app's ones editable as match + properties),
**Devices** (`hl.device` per input device), **Startup** (commands at session start, environment,
gestures), **Idle & lock** (`hypridle.conf`: lock, sleep and inhibit commands, the listeners
with their timeouts, presets for lock / screen off / suspend; edited in place, comments kept,
hypridle restarted), **Night light** (`hyprsunset.conf`: the profiles by time of day, no filter /
temperature / gamma, hyprsunset restarted) and **Files** (the Lua files, config errors, the
app's own file).
The hand-written Lua is never edited: what you change goes to `hypr/.config/hypr/settings.json`
(saved with the repo) and `conf/settings.lua`, required by `hyprland.lua`, applies it on top of
the files, so a reload or a fresh install keeps it; a reset removes the entry and the files'
value is back. Options, monitors, animations and devices apply live (`hyprctl eval` into
`BArch.settings.apply`, since the Lua config has no `hyprctl keyword`); binds, rules and
gestures reload Hyprland; environment waits for the next start. `barch hypr get|set|reset|list|status`
does the same from a shell (`barch hypr set general:gaps_out 10`, `barch hypr reset all`), and
the app follows the file while open.

## System Center

**System Center** (BArch Control's System section, pages in `quickshell/center/`: "System Center" in the launcher, `barch center [page]`):
the agent infrastructure and systemd in one place. **Overview** (the bar's health check with a
Check now, failed units, failures in the last day, the latest report of every agent task, the
next timers), **NAS** (in the House section, `barch center nas`; what the collector on the NAS last read, asked every minute: array, parity check, every
disk with status, temperature and usage, the pools, containers down or with an update, Unraid's unread
warnings, the days left on each certificate, and the `nas.*` metrics over 24 h, 7 d or 30 d),
**Firewalls** (House too, `barch center firewalls`; what the collector knows about omni and chaos, asked every
minute: WAN latency and loss, interfaces, the IPsec tunnel, the DNSBL check, clients online, what each firewall
blocked by interface, the DHCP leases by network with a filter, and the `fw.*` metrics over time), **GPU**
(`barch center gpu`: the card live from `barch-sensors` ([monitor.md](monitor.md#one-reader-for-all)), every second while the page is open:
load, temperature and its distance to the slowdown point, power against the limit, core and memory clocks, VRAM,
fan, the PCIe link, NVENC/NVDEC; what is holding the clock back right now (power limit, thermal, power brake),
the last two minutes charted, VRAM per program, the offsets `barch-gpu` applied, and the `gpu.*` metrics with the
12V-2x6 cable, total and per wire, over 1 h to 30 d), **UPS** (`barch center ups`: charge, load, mains, battery
voltage and age, every power cut kept with the lowest voltage it reached, in red under 21 V (a worn battery sinks there in
seconds, whatever the charge says), the month of a new battery, and the `ups.*` metrics), **Services** (user and system units with state and enabled state, journal, start /
stop / restart / reset-failed / enable / disable; system units go through polkit, so the bar's
agent asks the password), **Timers** (both scopes, next and last run, run the service now),
**Failures** (the logs `barch failure` saved, grouped by unit: view, Investigate with Claude,
delete; **Dismiss** per unit or **Dismiss all** keeps the logs and takes them out of the sidebar's
count, **Delete all** (click twice) removes them; the ignore list `agent/failure-ignore` editable),
**Agent** (ask Claude, each task with
its timer, last result, Run now, the report in a side panel, Continue the session, history of
reports; a report that asks for attention counts in the sidebar until its **Dismiss**, or the
Overview's and this page's **Dismiss all**: the report stays, the task's next run starts clean), **Automation** (the rules of `agent/rules.json` with a switch each, Run now, when
each fired last, and the event log of `barch-events`, see [Automation](agent.md#automation)), **Metrics** (`barch center history`)
(the machine over time from `metrics.db`: boot time, failures per week, what Claude cost,
temperatures, load, GPU power, network latency, disk, any metric, in 1 h to 30 d ranges; a chart spans
the whole range and its lines stop where the sampling stopped, a night asleep is a hole, not a straight line),
**Snapshots** (the pre/post pairs of the Claude sessions: Status and Undo open a
terminal with the `sudo snapper` command, copy it, resume that session) and **Journal** (this
boot, by priority, unit and regex). Nothing is reimplemented: it runs `systemctl`, `journalctl`
and `barch --json …` and refreshes every 30 s.

## Packages

**Packages** (BArch Control's Packages section, pages in `quickshell/packages/`, "Packages" in the launcher, `barch packages`): what pacman
knows. **Installed**: explicit, AUR, orphans or everything, with description, size, install date,
details and file list on the right; remove (`pkexec pacman -Rns`, with the list of what would go
first; polkit asks the password), mark as explicit / dependency, install through paru in a
terminal. **Updates & lists**: pending updates (checkupdates and paru -Qua; Update All is the
bar's flow), `.pacnew` files (pacdiff in a terminal) and whether `packages/pacman.txt` and
`aur.txt` match what is explicitly installed, with a button that regenerates them (the
removal does it by itself). **History**: the pacman log, newest first, by action and name.

## Audio Mixer

**Audio Mixer** (`quickshell/mixer/`, "Audio Mixer" in the launcher, `barch mixer`): PipeWire through
`Quickshell.Services.Pipewire`. **Devices**: outputs and inputs with volume, mute, a peak
meter, their format (`s32le 2ch 192000Hz`) and the default. **Apps**: every stream playing or
recording with its own volume and a combo that moves it to another device (`pactl
move-sink-input` with the object serial, which WirePlumber remembers for that app).
**Settings**: the graph rate and a forced sample rate or quantum (`pw-metadata` settings,
live, until PipeWire restarts; the permanent values stay in `audio/`), the Bluetooth codec and
profile of a connected headset, pavucontrol / qpwgraph if installed.

## Clip

**Clip** (`quickshell/clip/`, "Clip" in the launcher, `barch clip [file]`, "Open with" in BArch Files, or a video dropped
on the window): a video editor in the spirit of the iPhone's. The frame with a crop rectangle over it (corners
and edges to drag, the inside to move it, a rule-of-thirds grid, the rest dimmed), aspect chips (free, the
original, square, 16:9, 9:16, 4:3, 3:4, 3:2, 2:3), turn left / right and mirror, and a filmstrip of the video
below with a grip at each end to trim and a playhead to scrub (the frame follows; `I`/`O` mark the start and
end at the playhead, arrows step one frame, Shift+arrows one second, `R` turns, `0` resets). Nothing plays
inside the window (no Qt Multimedia here): **Preview** (Space) runs the edit through the same ffmpeg command
the export uses, as fast as the GPU can, piped into an mpv window, so what it shows is what will be saved,
HDR included. **Save** (Ctrl+S) asks for a new file next to the original (`<name>-clip.<ext>`, `-2`, `-3` when
taken) or **Replace original** (the old file goes to the trash, or stays as `<name>.orig.<ext>` where there is no
trash), with a progress bar, speed and the encoder in the footer, Cancel, then Play / Show in folder / Open the
result. `clip.py` next to it is the ffmpeg side, shared with `barch clip export`: `ffprobe` for what the file
is (size as displayed, since a phone's video carries its rotation as a tag and ffmpeg turns it by itself),
frames and the filmstrip as JPEGs in `~/.cache/barch/clip/` (HDR tone mapped for the screen), and the
export: the crop is measured on the frame as displayed (after the file's rotation, the turn and the mirror),
rounded to even numbers; the video is re-encoded with NVENC (H.264 stays H.264, AV1 stays AV1, everything
else becomes HEVC, 10-bit kept 10-bit, the color tags and the HDR10 metadata kept; `libx264`/`libx265`
where there is no NVENC), decoded on the GPU, audio and subtitles copied, the container kept, chapters
dropped. `barch clip info <file>` shows what it sees; `tests/test_clip.py` covers the crop math, the filter
chains, the encoder choice, the probe summary and the progress lines.

## BArch Drop

**BArch Drop** (`agent/drop.py`, `barch-drop.service`, `barch drop`): AirDrop from the iPhone without
AirDrop (the AWDL radio it needs is out of reach of this Intel card). Share → **Send to BArch**, a Shortcut
that posts each item over the LAN (`Get Contents of URL`, form field `file`, the token as
`Authorization: Bearer`), or the page the service serves at `http://<desktop>:8350/` in Safari (any size,
with progress; Add to Home Screen makes it an app). Files land in `~/Downloads/iPhone` (never overwritten:
`name-2.ext`), streamed to disk, with one notification per batch (Open, Show in folder); a text or link
(form field `text`, the second Shortcut **Copy to BArch**) goes to the clipboard, with Open for a link.
`barch drop setup` prints the page's link as a QR code and the Shortcut step by step; the token, port,
folder and allowed networks are in `~/.config/barch/drop.json` (mode 600, made on the first run). The other way, BArch Files' **iPhone** button (`drop.py offer`) puts files behind a
random link good for 15 minutes and shows it as a QR code. The
firewall opens TCP 8350 to this LAN only (`100.100.0.0/24`), and the service checks the address again.

## WhatsApp

**WhatsApp** (`barch-whatsapp.service`, `bin/.local/lib/barch/whatsapp.py`, `barch whatsapp`, "WhatsApp" in the
launcher): WhatsApp Web in an app window of a Brave Origin of its own (`--app`, no tabs or address bar), kept like the Windows
app. It starts hidden at login, once the lock screen has opened the keyring, and stays in the bar's tray: click
shows it in the current workspace or hides it, right click has Show / Hide, Reload and Quit, and the icon (the
app's own green one) gets a red dot with new messages until the window gets the focus (counted from Brave's notifications as they reach the bar, since
WhatsApp leaves its title empty). **Super+C hides it** instead of closing; a window
closed another way (Ctrl+W) is opened again, hidden, because a closed page receives nothing. Quit
closes it until the next login or `barch whatsapp`.

That Brave is a separate instance (`whatsapp_page.py`, data in `~/.local/share/barch/whatsapp`, in the backup with the login: the QR
code, once), since 2026-12-27: in the normal profile the browser brought the window back with its own session, a second page
that logs the first one out. Closing or restarting the browser does not touch it, and a link in a conversation opens in the
browser. The daemon holds it by Chromium's debugging pipe (no port), so it ends with the daemon.

**Every time it starts, the pictures it kept are thrown away** (login, Quit and open, the menu's Reload; not Super+C, which only hides
it): the browser's cache, WhatsApp's media cache and its table of profile photos, so all of them come again from the server
and who blocked you has no photo any more. The login and the conversations stay. A photo or video that is no longer on WhatsApp's servers
is asked of the phone. `journalctl --user -u barch-whatsapp` says what was thrown away.

**Links to WhatsApp open here**: the pages of `wa.me`, `api.whatsapp.com` and `chat.whatsapp.com` ask the system for `whatsapp://`, which is
this app (`barch whatsapp <link>` does the same). The conversation opens with the text written and not sent; an invitation shows its
group. The browser asks once for each of those sites: tick "Always allow". Opening one loads the page again, a few seconds.

Notifications are Brave's, already allowed there; the bar shows them
as WhatsApp's (its name and icon, the contact's photo when there is one, no site address; `webApps` in
`notifications/Notifs.qml`), and a click opens the WhatsApp window. Hidden means Hyprland's `special:minimized` workspace
(the window rule `whatsapp-tray` opens it there); the bar's minimized list and the session restore leave it out.
Not at login: `systemctl --user disable barch-whatsapp.service`.

## World of Warcraft

During a boss fight the panel is the **plan**: the next button with its countdown (Divine Protection two seconds before a
heavy hit, Word of Glory when it is not back yet, Avenging Wrath and the potion, held for the windows where the boss
takes more), and the three things after it. It runs on the clock from the pull (`agent/wow_plan.py`), with the times of the
Heroic Venomous Abyss in `agent/wow_plans.json`: `source` says which were measured in our own kills (`log`) and which only
come from the boss timers (`timers`). Phases that begin by the boss's health are marked as estimated. The game may hold its
log until the fight ends, so corrections (a phase that began, cooldowns pressed) come only when it writes them. What hurt
the raid most in tonight's last tries joins the next plan; a boss without a plan gets that and the cooldowns.

After each boss fight a panel on the side monitor (`quickshell/wow/`) says up to three things to do better, with
the damage and its place in the raid, the Holy Power lost, the lowest health, the potion, the cooldowns used out of those that
fitted, what killed you and the comparison with the previous try; the plan takes its place at the next pull. `agent/wow.py` reads the text file the
game writes (the BArch Export addon keeps it on, see below), as Warcraft Logs does, and nothing of the
game itself; the bar runs it only while the game is open. Fights under 20 seconds are left out; the last 1000 are kept in
`~/.local/state/barch/wow/history.jsonl` (`barch wow list`). The bar's log says how
late the game wrote the end of the fight. The advice is written for a Retribution paladin and for healers: these get (`agent/wow_heal.py`)
their healing and overhealing next to the other healers of the raid, the mana, the cooldowns that fitted and who died while one that
saves was ready; the plan leaves out the burst.

After an **arena** match (2v2, 3v3, and each round of a Solo Shuffle) the panel says what killed you, which defensives were still ready,
what you were controlled by and for how long (`agent/wow_arena.py`, `barch wow arena`); matches go to `arenas.jsonl`. "Ready" goes by the
guides' cooldowns and by what was seen pressed: a talent not taken cannot be told.

**The log itself**: the BArch Export addon turns the combat log on (advanced logging included) at the login and checks it at each loading
screen, so `/combatlog` is never typed (typed by habit, it turns it off until the next one). A log nobody wrote to for three days is
packed into `Logs/Archive` when the Armory opens (`agent/wow_archive.py`): the same lines in some seventeen times less, read back and compared
before the text is removed, and kept for good. Up to then it is a text, for the Warcraft Logs uploader; `barch armory logs` lists them
all and `barch armory logs unpack NAME` brings one back.

### Armory

**WoW Armory** (`quickshell/armory/`, "WoW Armory" in the launcher, `barch armory`): the character that played last on this
machine, against the top 50 of its spec, for raid, Mythic+, Solo Shuffle, 2v2, 3v3 and Blitz, for every spec of the class.
**Summary** lists what to change, the heaviest first (enchantments, gems, the season's set, pieces, item level, secondary
stats) and, on **Explain**, has Claude tell the whole of it; the other tabs are each slot, what to buy and carry (food, flask,
potions, weapon oil and rune of the spec, with the guide's conditions, and those of the class's other specs; enchantments and gems), the talents (with builds to copy) and where the spec stands in the patch.

`agent/wow_armory.py` works it out, with no key: the official character page (gear, talents, ratings; the game updates it
at logout), the set worn at the last pull from the combat log, murlok.io (top 50, Mythic+ and PvP), method.gg (raid,
consumables, what changed) and Wowhead's tooltips. murlok.io names its pieces without their numbers: Wowhead's search is asked
for each by name, one a second, and what it does not answer is asked again at the timer's next run. Only the official page is
asked by the character's name. The last PvE and PvP sets of
each spec are kept in `~/.local/state/barch/wow/sets.json`, so the raid advice survives a logout in PvP gear. Nobody
publishes a readable top 50 of raiders: there the lists are Method's and the counts are Mythic+'s, and the window says so.
The secondary stats compare with either of two: SimulationCraft's own raid profile or the top 50 in Mythic+; the mode's comes first.

**This week**: the game resets every Tuesday, and `agent/wow_week.py` then reads again what the best of all 40 specs play: the
top 50 in Mythic+, Solo Shuffle, 2v2, 3v3 and Blitz, and for raid Method's guide and SimulationCraft's profile. The tab shows
what changed since the week before (hero tree, talents, stats, pieces, enchantments, gems, consumables), the best of the spec now
and how each spec moved among those of its role, for mine or any other of the game. Fewer than 8 of the 50 players changing
their minds is not told. It also brings SimulationCraft up to date and simulates again the characters already simulated, saying
when another set or build became the best. `barch-armory.timer` does it on Tuesdays at 15:30 UTC and after a boot, and a
notification tells what changed in the specs I play; on Windows (and whenever it is late) the window does it on opening. It takes
some ten minutes, one page a second to each site; 26 weeks stay in `~/.local/state/barch/wow/weeks/`. `barch armory week` runs it by hand.

**Live** is a damage meter outside the game (`agent/wow_live.py`), for the other monitor: it counts the combat log as soon as the
game writes it, in a process of its own at a low priority on the cores without the big cache (`agent/wow_cores.py`), so nothing of it is
paid in the game's frames. The game writes the log in blocks, some in the middle of a fight (a minute apart on a training dummy)
and one as the combat ends: during the pull the meter to look at is the game's own, and here the numbers are exact once it is over.
It tells: damage, healing (without what was too much, shields counted), damage taken, interrupts and dispels of everybody with pets under their owners; the deaths with their last twelve seconds; and of the player clicked (me at first) the line over time
against the average of the others of the same job, each spell (hits, criticals, average, biggest, casts on the mouse) and the targets. A fight is a boss, an arena match or any other pull
(training dummies too) until nobody hits anything for eight seconds. The last 80 bosses, 30 matches and 12 pulls stay in
`~/.local/state/barch/wow/live/`, in the list at the top; what was logged with the Armory closed is read when the tab opens.

**Deep dive**, on any of those fights, is the long version (`agent/wow_deep.py`, read again from the log each time, packed ones too, so nothing more
is kept): the lines of up to six players over the whole fight, each second or averaged, with the enemies' health and the deaths under them.
Dragging over the lines takes a stretch, and every number below is then of it: everyone (active time, casts a minute, criticals, best ten seconds) and who
did it when; me side by side with another, spell by spell (at first who shares my spec) and target by target; the casts of both under the enemies'; how
long each buff and debuff was on, against the other's; what hit me next to the middle player of the group; and what to improve, with the
cooldowns, the pauses and the resources wasted. `python3 agent/wow_live.py import` lists the fights of the logs already in the game's folder.

**Progress** puts the nights together (`agent/wow_progress.py`): each boss try by try, the mistakes that come back and whether the later
half of the fights still has them; in the arena modes, the record against each composition. The fights are read on Linux, so on Windows it is empty.

What each addon costs in a boss fight (ms per frame, the frames it held) comes from the same addon (`Perf.lua`, the game's own
profiler, the last 40 fights): `python3 agent/wow_perf.py` prints it after a `/reload` or a logout.

**My week** and **Collection** come from the BArch Export addon (`agent/wow_addon/BArchExport/Collection.lua`, read by
`agent/wow_collection.py`), written by the game at `/reload` and at logout. My week: the Great Vault, raids done, keystone, weekly quests
and capped currencies of each character of the highest level. Collection: the mounts that drop in raids and dungeons with who can still try
this week, the other mounts missing, and the achievements at 40% or more. The account's part is read once a session, half a minute after
entering the world, a little at each frame and never in combat; `/barchexport` does it at once. Eighteen hours before the reset, `wow.week`
(`barch-events`) notifies what is left, of the characters that played that week; `barch armory vault` prints it.

**The top 50 raiders**: Warcraft Logs is the only source of one and needs a free key. `barch armory key` asks for it, tries it and keeps it
in `~/.config/barch/warcraftlogs.json`; the raid mode then counts what those players wear (Mythic, or Heroic while few did it), read once a
day by class and spec, never by character (`agent/wow_logs.py`), and that count comes before the guide's list. Enchantments, gems and talents stay Mythic+'s, and This week does not use it.

**Following the game**: an addon cannot send anything out while the game runs; the game writes its file only when the interface reloads or at
logout. `/barch` in the game (or a macro with it on the action bar) reads the character and reloads at once, and an open Armory sees the
file and refreshes every tab, the pieces to simulate included. Not in combat. A set with four PvP pieces or more counts as the PvP one, so
changing gear never mixes the two.

**Simulation** answers it with the character's own pieces, through [SimulationCraft](https://github.com/simulationcraft/simc)
(GPL 3; `agent/wow_simc.py` fetches its official source and builds it in `~/.local/share/barch/simc`: `barch armory simc`, again
after each patch). `agent/wow_sim.py` runs eight fights (raid: one target, movement, two targets, waves of adds; Mythic+: a
stretch of dungeon, five targets, ten, the boss) and in each tries the loadouts saved in the game and the guide's builds, each
piece by itself (the Great Vault's too), every allowed combination (over 2500, the pieces that lose most are left out, and
**Details** says so), the best ones again with more precision, then the potions, the flasks and what a point of each stat is
worth. It ends with one set for the whole raid and one for the dungeon. New pieces get the enchantment and gem of the one they
replace; no more than two embellishments, one unique gem. While the game runs it stays, at the lowest priority, on the cores
without the big cache. Under half a percent is noise, and the simulator plays without a mistake.

What the character owns comes from two addons (`barch armory addon` puts them in the game, which loads them when it starts): the
official Simulationcraft one and BArch Export (`agent/wow_addon`), which keeps its text for the game to write at `/reload` or
logout, the bank included once it was opened. Without them, **Paste /simc** takes the text from the clipboard, and with neither
the simulation uses what was worn at the last pull, talents included, without the bags. When that text was written in PvP gear (four pieces or more), the
simulation starts from the last PvE set seen and the PvP pieces count as bags. The last result is kept in
`~/.local/state/barch/wow/sim-*.json`; `barch armory sim` runs it from a terminal. SimulationCraft does not cover healers or PvP.

The side bar has every character of the account with its portrait, the specs by their icons, the modes with the score of each and
the raid progress. The arrow at its top closes it to a column of pictures (kept between runs); in a window narrower than 860
pixels it is always closed and the arrow opens it over the page. With less than 700 beside it, the tabs become icons; narrower
still, the cards go to one column. What does not fit scrolls sideways: the tabs with the wheel over them, the page (when it has
less than 360 pixels) with Shift and the wheel, a touchpad or the bar at the bottom. The mouse over an item, a gem or a talent opens its tooltip: items from Wowhead with the exact piece's level, enchantment and gems,
talents from murlok.io.

The window is a program of its own, `barch-armory`, built with BArch Control (`barch control build`; on Windows
`control\build-windows.bat`, which leaves **WoW Armory** in the Start menu), from the same pages on both systems. The game is
found by `agent/wow_place.py`: `/games` here; on Windows its registry key, then the local disks (`BARCH_WOW_DIR` to say
where). Windows needs Python (winget), and Claude Code for **Explain**; `build-windows.bat` builds SimulationCraft too (needs git). Each system keeps its own `sets.json`.
Opening it asks the character page again; the other pages are kept 8 to 24 hours in `~/.cache/barch/wow`. When a site changes
its page, that part comes empty: the parsers (`read_*`) are the place to fix, with their tests in `agent/tests`.

