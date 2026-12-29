# BArch: agent guide

This repository is Bruno's whole Arch Linux desktop. Everything here is live: the usual paths
(`~/.config/hypr`, `~/.config/quickshell`, ...) are symlinks into this repo, so an edit here
changes the running system immediately. Talk to Bruno in Brazilian Portuguese; code, comments,
commit messages and everything the desktop shows (apps, panels, notifications) stay in English, like the rest of the repo.

@README.md

The README is the overview; each area has its page in `docs/` (`docs/music.md`, `docs/agent.md`,
`docs/cli.md`...). Read the page of the area you are about to touch before changing it.

## Hard rules

- **Never run anything with sudo yourself.** When a step needs root (`/etc`, `/boot`,
  `/usr/local/bin`, pacman), show the exact command and let Bruno run it.
- **Never update the system by hand** (`pacman -Syu`, `paru -Syu`, `claude update`). Updates only
  happen through the bar's Update All (`run-update.sh`, under `quickshell/`).
  Installing a single new package with `paru -S` is fine once Bruno agrees.
- **Kernel:** `linux-cachyos` is built by `bin/.local/bin/kernel-update` and is in `IgnorePkg`.
  Do not install, remove or rebuild kernels, and do not touch the UKI, Limine, Secure Boot
  (sbctl), LUKS, TPM enrolment or `/etc/kernel/cmdline` unless Bruno asks for that specifically.
- **Saving = `./scripts/sync.sh "message"`**, never `git commit`/`git push` directly. It refreshes
  the package lists and the `system/` snapshot, scans for secrets, commits and pushes. Do not run
  it without Bruno's go-ahead (it asks for his sudo password). `scripts/autosync.sh` also commits and pushes by itself what is
  left uncommitted at a logoff (`docs/agent.md`): leave nothing half done in the tree at the end of a session.
- **No secrets in the repo.** Passwords (`~/.config/barch`, etc.) stay outside. Never add
  `~/.claude` contents other than `settings.json`, `CLAUDE.md` and skills that live in this repo.
- **The repo is public: no domain, public address or hostname of Bruno's** (his domain and its URLs,
  the WAN IPs). They live in `~/.config/barch/*.json`; code and docs use `example.com` placeholders.
  `sync.sh` refuses a commit that matches `~/.config/barch/private.txt`.

## Controlling the desktop: `barch`

Prefer `barch` (`bin/.local/bin/barch`, its commands in `bin/.local/lib/barch/<area>.sh`, see
`barch help`) over editing state files, calling `hyprctl`/`gsettings` or `notify-send` whenever a
subcommand exists: notifications, theme, HDR and
SDR brightness, side monitor, caffeine, night light, Do Not Disturb, system health, Claude plan usage, agent tasks,
AUR review, safety snapshots, voice control (`barch voice`). Use `--json` to
read state and check the exit code (`3` = the bar is not running). A new bar feature that scripts
should reach gets an `IpcHandler` function answering JSON (`{"ok": ...}`) plus a `barch` subcommand,
reusing the widget's own functions.

## Agent infrastructure

- **Safety snapshot:** sessions started in `~/BArch` get a snapper pre/post pair of `/` (the
  SessionStart hook tells you the pre number). If the hook reports that the snapshot failed, say
  so before touching anything outside the repo.
- **Failures:** `barch failure` saves logs to `~/.local/state/barch/failures/`. A session opened
  from **Investigate** starts with one of those logs: diagnose, then propose the fix and wait.
- **Shared memory** (`server/ai-memory/README.md`): ai-memory on the NAS is the one memory of both systems. A note of yours that is
  new or corrected goes there too (`ai-memory write-page --path notes/<name>.md --body -`), never with a secret in it. To know where
  the other system stopped: the summary that comes at the start of a session, or `memory_handoff_list` and `memory_recent`.
- **UPS:** `agent/ups.py` (`barch ups status`, `barch-ups.service`) reads it through NUT's `ragtech` driver, read only. On Windows
  `agent/ups_win.py` reads it, run by `barch-reportd`: only read requests may ever be in it. Never pass
  the driver `allow_shutdown` nor send it a command: this UPS does not switch itself on again. `parse()`, `summarize()`, `track()` and
  `changes()` are pure and covered by `agent/tests`.
- **Scheduled tasks** live in `agent/tasks/`: `<task>.md` (frontmatter `description`, `tools`,
  `notify: always|issues|never`, optional `model`; the body is the prompt), an optional
  `<task>.sh` (`prepare <rundir>` writes `context.md`, exit 75 = nothing to do; `finish <rundir>
  <result.json> <report>`), an optional `<task>.schema.json`, and a timer
  `systemd/.config/systemd/user/barch-agent@<task>.timer` listed in `packages/user-services.txt`.
  Tasks are read-only (`dontAsk` + an allow list): gather facts in the `.sh`, not by widening
  `tools`. Reports: `barch agent report <task>`.
- **Reactive rules and metrics:** `agent/events.py` (`barch-events.service`) samples the machine
  into `~/.local/state/barch/metrics.db`, turns Hyprland/VPN/network/AirPods/lock/failure changes
  into events and runs `agent/rules.json` (`barch rules|events|metrics`, `docs/agent.md` "Automation").
  A new automatic reaction is a rule there, not a new timer or script; a new source of events or
  metrics is a sampler in `events.py` (and its name in the `_doc` of `rules.json`). The NAS is one:
  `agent/nas.py` (`barch nas status`) reads Unraid's API, read only; `summarize()` and `changes()`
  are pure and covered by `agent/tests` (run them when either changes). Never probe the NAS's
  ports 80/443 by address: that is SWAG, and a handful of 403s gets this desktop banned by its
  fail2ban for ten minutes; Unraid's interface is on the URL in `~/.config/barch/nas.json`.
  The firewalls are another: `agent/pfsense.py` (`barch fw status`) reads both pfSense through their
  REST API with the keys in `~/.config/barch/pfsense.json`, read only; `summarize()`, `changes()` and the
  log parsing are pure and covered by `agent/tests`. Never call that API with a guessed or stale key: its
  login protection bans this desktop after a few refusals (the daemon backs off for an hour on a 401/403).

## How the repo works

- **Stow packages** are the top-level folders listed in `PACKAGES` in `scripts/lib.sh`
  (`[name]="paths it owns under $HOME"`). A new package needs an entry there, or a fresh install
  will not link it. List file paths (not the parent folder) when the target folder also holds
  local state, as `claude` does with `.claude/settings.json`.
- **`system/`** is a *copy* of files from `/etc`, `/boot` and `/usr/local/bin` (list in
  `SYSTEM_FILES`), collected by `scripts/collect-system.sh` and restored by
  `scripts/apply-system.sh`. Editing `system/files/...` does nothing to the live system: change
  the real file (Bruno, with sudo), then `sync.sh` collects it.
- **Packages:** `packages/pacman.txt` and `aur.txt` are regenerated by `sync.sh`; edit
  `aur-ignore.txt` to exclude something. User services go in `packages/user-services.txt`.
- **Hyprland config is Lua** (0.57, `hl.*` API, stubs in `/usr/share/hypr/stubs/hl.meta.lua`).
  There is no `hyprctl keyword`: live changes go through `hyprctl eval` + `hl.config{}`. The
  Hyprland section of BArch Control (`quickshell/hypr/`, `barch hypr`) never edits `conf/*.lua`: it writes
  `hypr/.config/hypr/settings.json`, applied by `conf/settings.lua` on top of the files
  (`BArch.settings.apply`). To change an option for Bruno, prefer `barch hypr set <opt> <value>`
  over editing the Lua by hand when it is a one-off; hand-written files stay the base.
- **BArch Control's sections** (`quickshell/center` (System, and House's NAS and firewalls), `hypr`, `packages`, `backup`, `books`,
  `music`, `video`, `torrents`) have no window of their own: their pages and `Store.qml` are compiled into `control/`
  (`barch_section()` in its `CMakeLists.txt`), so an edit shows only after `barch control build`. `barch hypr|center|packages`,
  `barch backup|music|books|video|torrents browse` open their section (`control_open`). A Store asks only while `active`,
  and finds the repo in `Quickshell.env("BARCH_REPO")`. Only the Quickshell types in `control/src/compat` exist there. To look
  at a page: `QT_QPA_PLATFORM=offscreen control/build/linux/barch-control --page system/gpu --grab out.png`.
- **Apps with their own window** (`quickshell/mixer`, `player`, `clip`, `palette`) run as `qs -p <dir>` and cannot import
  outside their folder: the shared controls live in `quickshell/ui/` and are symlinked into each app (and into each section
  above, for qmllint; `ln -s ../ui/X.qml`), and every component must be listed in the folder's `qmldir`. Closing the window
  quits the process; `barch mixer|player|clip` start a new one. In their shell commands resolve the repo
  with `readlink -f` (`Quickshell.shellDir/../../../..` only works physically, the shell dir is a symlink).
  `hypridle.conf` and `hyprsunset.conf` are edited by the Hyprland section's Idle and Night
  light pages (hyprlang parser in `hypr/hypr.js`, comments kept).
- **BArch Files** (`barch files`, `docs/files.md`): the file manager, a program of `control/` (`src/files`, `qml/files`) on Linux and
  Windows. What touches files is the engine (`src/files/engine`, C++ with no Qt: any change runs `tests/engine.sh` on two real disks too) and
  `trash.cpp`, called only through `Ops`; `Folder` only reads. Nothing that touches a disk runs in the window's thread (`background.h`: a dead share must not hold it, and a
  `QJSValue` is never copied outside it), and `core.cpp` stays pure (`tests/test_files.cpp`). In QML take the selection with `picks()`: the property itself changes under a question left open.
  `barch-files --pick` is the other programs' dialog (`pick.h`, `bus/`, `barch files integrate`): try it on a bus of its own, never first on the live one.
  Earlier versions are `agent/versions.py`. To look at it: `QT_QPA_PLATFORM=offscreen barch-files <folder> --show grid|two|look|commands --grab out.png`.
- **The small programs** (`docs/view.md`, `shot`, `monitor`, `notes`, `disks`; `control/src/<name>`, `qml/<name>`, Linux only but for the Monitor): `barch_app()` builds each over `BArch.Kit` (`qml/kit`,
  `src/kit`: the shared controls, `Sys`, `Keep`, `main()`); `src/picture` reads any picture. To look: `QT_QPA_PLATFORM=offscreen barch-<name> [where] --grab out.png`.
  `barch-pin` (`src/pin`) is the captures kept on the screen.
  **Disks erases disks**: what may be written over is `disks::` in `disk.cpp`; any change there or in `change`, `probe`, `raw`, `udisks`, `store` runs `tests/disks-vm.sh <build>` (a VM with fake sticks), never a real disk.
  Never drive Monitor's window by keys to test it: it would end the session's own programs (`tests/test_monitor.cpp` ends a child of its own).
- **One reader of the machine** (`control/src/sensors`, `barch-sensors.service`, `barch sensors`, `docs/monitor.md`): processor, memory, graphics card, hwmon, disks,
  network and power supply are read there and nowhere else. A new window, widget or metric that needs one of them listens to its socket (`feed.h` in C++, `agent/sensors.py`,
  a `Socket` in the bar, `barch-sensors --follow` where only a process can run): never a new `nvidia-smi` loop, `/proc/stat` timer or USB read. A new reading goes in
  `src/monitor/sensors.cpp`; to be kept in the history it gets a name in `metricOf()`. `hub.cpp`'s `Sum`, `due()` and `remember()` are pure (`tests/test_monitor.cpp`).
  On Windows the Monitor reads by itself (`*_win.cpp`), and asks `barch-lightsd` for what takes an Administrator (`src/deep`): only reads (but for the page register of a memory stick), and nothing while nobody asks.
- **WoW Armory** (`barch armory`): a program of `control/` (`src/armory`, `qml/armory`) on Linux and Windows, its pages in
  `quickshell/armory/` compiled like a section's. `agent/wow_armory.py` works it out and must stay portable: the game's folder
  comes from `agent/wow_place.py`, no Linux-only module. To look at it: `barch-armory raid/gear --size 520x940 --mouse "105,110" --grab out.png`, off screen
  (`--mouse` hovers, `x,y!` clicks: tooltips too).
  Its simulations are `agent/wow_sim.py` over SimulationCraft (GPL 3, source and build in `~/.local/share/barch/simc`, never in the
  repo; `barch armory simc` updates it). Only the lines of a `/simc` text in its allow list may reach the simulator, whose
  options read and write files; talents come from the game or the log, since the official page can mark another loadout as active.
  The week (`agent/wow_week.py`, `barch-armory.timer`, Tuesdays after the reset): a snapshot of every spec and what changed.
  Raid has no top 50: the only current source is the Warcraft Logs API, which needs a key.
- **MangoHud's settings** are written only by `agent/hud.py` (called by `Theme.qml`), never while a game is open: writing the file ends
  the game (0.8.4). A live change goes through its socket (`control=mangohud-%p`).
- **Voice control** (`quickshell/voice/`): `voice.py` is the daemon, `commands.json` the intents in
  Portuguese (regex on normalized text: lower case, no accents); `languages.json` the other languages
  it can listen in (`barch voice lang`), which skip the table and go straight to Claude. Test a sentence with
  `barch voice match "..."` (prints what would run, runs nothing); `barch voice test "..."` runs it
  for real on the live desktop, so never use it on a list of examples.
- **Music pipeline** (`server/music/`): runs on the NAS in its own container (`barch-music`), not on this machine;
  `barch music install` copies it there. It also serves the **Player's catalog** (`catalog.py`, `/api/catalog`):
  the Player (`quickshell/player`) never scans `/music` itself and plays the files from the share
  (`/mnt/NASfrutuozo/media/music`) with an mpv of its own (`player/mpv.sh`, never `~/.config/mpv`). The naming rules are in `style.py` and were measured over
  the whole library: change them only with `tests/test_style.py` passing. Never write to `/music`
  from here (the share is read only for this user); fixes go through scripts run in the container.
- **Video** (`server/video/`): Recyclarr keeps Radarr/Sonarr's "BArch 4K" profile (2160p HEVC HDR,
  one quality step, 250 MB/min cap, PT-BR preferred, no audio language beyond the original and PT-BR) and the PT-BR pipeline (`barch-video` container, movies and series,
  `barch video`) muxes a dub from another release into each 4K file and trims audio in other languages
  (with or without PT-BR yet). Change `sync.py` only with
  `tests/` passing and a real pair checked (`python3 -m barch_video mux` in the container writes a
  `.barch.mkv` next to the reference, nothing replaced). Never delete movie files with Radarr's
  `moviefile/bulk` (6.4 leaves them on disk); one by one, and check the disk.
- **Torrent statistics** (`server/torrents/`): its own container on the NAS (`barch-torrents`, port 8340), read only
  towards qBittorrent: `store.py` is the SQLite schema and every query (change it only with `tests/` passing; a
  schema change must migrate `data/torrents.db`, the history cannot be rebuilt), `service.py` the sampler and the
  API, which Control's Torrents section (`quickshell/torrents`, `barch torrents`) reads. Never store an announce URL, only
  its host (a private tracker's carries the passkey). `quickshell/ui/Chart.qml` (lines) and `Bars.qml` are shared
  with the System section.
- **Collector** (`server/collector/`): its own container on the NAS (`barch-collector`, port 8341), the history of the
  NAS and the firewalls and of what each PC pushes (Windows and Linux under one name). `store.py` is the SQLite schema
  and every query (change it only with `tests/` passing; a schema change must migrate `data/collector.db`, it cannot be
  rebuilt), `watch.py` samples with `agent/nas.py` and `agent/pfsense.py` (copied by `install.sh`, never written again).
  Everything it keeps expires; a refused firewall key waits its hour in the database, across restarts.
- **Books** (`server/books/`): no Readarr. Shelfmark (requests) -> qBittorrent/slskd/NZBGet -> Calibre-Web-Automated's
  ingest folder (ebooks, `/mnt/user/media/books`) or Audiobookshelf (`/mnt/user/media/audiobooks`). The Unraid
  templates in `templates/` are the configuration; keys go in the Unraid form, never in them. Control's Books section
  (`quickshell/books/`, `barch books`) talks only to Shelfmark's API (`books.py`, key in `~/.config/barch/books.json`).
- **BArch Control** (`control/`, `barch control`, its README): C++/Qt, one program for Linux and Windows; build with
  `control/build-linux.sh`, `ctest` in `control/build/linux`. `barch-lightsd` (user service) lights the machine, feeds the
  board's screen and plays the mouse's buttons from `rgb.json`, `dashboard.json` and `keys.json`: pages and `barch rgb` only
  write those files. The settings shared with Windows go sealed through `/games/BArch/settings` (`settingsync.*`): never plain there. Never add a device command that saves to flash (`allowed()`, `writeAllowed()`).
- **Performance** (`docs/performance.md`): `control/src/perf` records every game by itself inside `barch-lightsd`, the same on
  both systems but for `game_win.cpp` (ETW, this process's presents only) and `game_linux.cpp` (`tools/vk-frames`, a Vulkan layer);
  `agent/perf.py` reads the files (pure, `agent/tests`), `control/qml/performance` shows them. It runs while playing: nothing there
  may poll with no game open, wake more than once a second or write more than once a minute. `barch-perf` tries it in a terminal.
- **NAS kernel module** (`server/unraid/`): the `i2c-nct6793` build script for OpenRGB on the NAS
  (`docs/nas.md`). It runs on the NAS, never here; the package is per Unraid kernel.
- **One look for every app** (`docs/theme.md`, "The apps' look"): a change of theme or UI goes in `quickshell/ui` (`Ui.qml`: `parts`, `inks()`, `quick`, `calm`) or `control/qml/kit`, never in one app
  alone, and is looked at in all of them, light and dark.
- **Theme:** `quickshell/.config/quickshell/theme/palettes.json` holds the palettes (ten tones
  each) and `theme/Theme.qml` derives everything else from them. Change colors there (or with
  `barch theme edit`), never in the generated files (they are git-ignored and get overwritten).
  The bar is the only writer of `palettes.json` (`theme save`/`remove` over IPC).
- **Fresh install / VM:** `install.sh` + `scripts/apply-system.sh` must keep working on a clean
  Arch and inside a KVM VM (they detect a VM and skip NVIDIA, the CachyOS kernel and disk/boot
  files). Any new dependency goes into the package lists; any new user service into
  `user-services.txt`.

## Verifying a change

- Hyprland: `hyprctl reload`, then `hyprctl configerrors` must be empty. Live values:
  `hyprctl -j monitors`, `hyprctl binds -j`, `hyprctl eval '...'` (e.g. `BArch.monitors`).
- Quickshell reloads QML on save; check its log for errors after every QML change.
  `./scripts/qml-check.sh` checks every qmldir and the reliable part of qmllint (`-v`: all of it).
  Every QML file outside `lock/` starts with `pragma ComponentBehavior: Bound`: a delegate declares
  `required property var modelData` / `int index` (without them it throws once created) and
  children reach a property of an outer object through its id, never bare or through `parent` (in
  an Animation, `parent` is the file root's parent). Never name a property or function after one
  of the base type (`state`, `children`, `palette`).
- Shell scripts: `bash -n` and, if installed, `shellcheck`. `./scripts/check.sh` runs every static
  check of the repo at once (scripts, barch's modules, QML, Lua, JSON, user units, agent timers,
  the unit tests, `hyprctl configerrors`); `sync.sh` runs it before committing.
- Keybindings: a new bind needs a `"Group|Description"` in `binds.lua` so it shows in the
  shortcut sheet (Super+/); group `Hidden` keeps it out.
- When a user-visible feature changes, update its page in `docs/` in the same change (and the
  README's summary when it is a new piece or app).
- Lock screen: look at it only through `quickshell/lock/preview.sh` (own Shell ID). Never start,
  kill or reload the real lock (`lock/shell.qml`): it is a resident process and may be what is
  holding the session. It does not watch files, so an edit under `lock/` only applies after
  `hypr/scripts/lock.sh --relaunch`, which Bruno runs (safe while unlocked).

## Machine

Ryzen + 64 GB RAM, NVIDIA RTX 4080 (`nvidia-open-dkms`), Alienware AW3225QF (4K QD-OLED, HDR,
DisplayPort) plus a side monitor, btrfs on LUKS2 with Snapper (`snap-pac`), zram, PipeWire,
Hyprland under uwsm with autologin on tty1 and the Quickshell lock screen (`quickshell/lock/`) at
session start (no other locker: `hypr/scripts/lock.sh` starts the resident lock process, tells it
to lock and restarts it if it dies).
