# BArch

Bruno's Arch Linux desktop: Hyprland (Lua config), a Quickshell bar that replaces most of a
desktop environment, one theme for everything (Dracula at night, Catppuccin Latte by day), and
the system pieces that make this machine boot, update and recover the way it does.

## Everyday use

```bash
cd ~/BArch && ./scripts/sync.sh "what changed"     # never with sudo; it asks where needed
```

On Windows (the other side of the dual boot) the same command runs in Git Bash: the checks that need Linux
(systemd, qmllint, the rules' lint, test modules importing Linux-only modules) are reported as skipped, BArch
Control's tests are added (`control/test-windows.bat`), and the package lists and system files are left to a sync
on Linux. It needs Python, jq, ShellCheck and Lua from winget (`winget install Python.Python.3.14 jqlang.jq
koalaman.shellcheck DEVCOM.Lua`) and `~/.config/barch/private.txt` copied from Linux: without it no commit leaves
Windows.

Runs `scripts/check.sh` first (bash -n and shellcheck on every script, `luac -p` on the Lua
config, `scripts/qml-check.sh` on the QML (every qmldir complete, no broken links, the part of
qmllint that is reliable with Quickshell's types), jq on the JSON files, `systemd-analyze verify`
on the user units, every agent task has its timer listed, the unit tests, `hyprctl configerrors`; it stops on the first problem, `BARCH_NO_CHECK=1`
skips it), then refreshes the package lists and the system snapshot (`system/files`), refuses to
commit anything that matches `~/.config/barch/private.txt` (`scripts/private-scan.sh`: one regex per
line, kept on this machine: the domain, the public addresses, since the repo is public), commits
and pushes. Updates are done from the bar (**Update All**), not by hand: it shows unread Arch news first,
has Claude review the PKGBUILD changes of the AUR updates (and asks before going on if anything
looks suspicious), runs `paru -Syu` and then `kernel-update` when there is a new CachyOS kernel.

## What's inside

Each top-level folder is a [GNU Stow](https://www.gnu.org/software/stow/) package that mirrors
`$HOME`. The real files live here and their usual paths are symlinks, so editing
`~/.config/hypr/...` edits the repo. The list lives in `scripts/lib.sh` (`PACKAGES`).

| Folder | Goes to | What it is |
|---|---|---|
| `hypr/` | `~/.config/hypr` | Hyprland (Lua, split in `conf/`), hypridle, `scripts/lock.sh` (locks; starts and supervises the resident lock process); `settings.json` is what BArch Control's Hyprland section saved ([docs/apps.md](docs/apps.md#hyprland-settings)) |
| `quickshell/` | `~/.config/quickshell` | The bar and everything around it (below and [docs/bar.md](docs/bar.md)); `theme/palettes.json` + `theme/Theme.qml` are the central theme, `palette/` the palette editor, `mixer/`, `player/` (the music player) and `clip/` (the video editor) the apps with their own window, `hypr/`, `center/`, `backup/`, `packages/`, `music/`, `books/`, `video/` and `torrents/` the pages of BArch Control's sections (`control/`), `armory/` the pages of the World of Warcraft character's own program (built there too), `voice/` the voice control daemon, `ui/` the controls they all share (linked into each) |
| `foot/` | `~/.config/foot`, `~/.config/xdg-terminals.list` | Terminal; also the one `xdg-terminal-exec` picks for `Terminal=true` apps (BArch Files opening a `.txt` in nvim), else it picked cmux, which ignores `-e` |
| `ghostty/` | `~/.config/ghostty/config.ghostty` | Ghostty config as cmux reads it (it embeds libghostty): Ctrl+C copies a selection (^C without one), Ctrl+V pastes, Ctrl+Shift+C/V send the originals, like foot |
| `nvim/` | `~/.config/nvim` | Neovim for C#/Avalonia and C++ (LSP, debug, build/run/test) |
| `mpv/` | `~/.config/mpv` | Video player (HDR, NVDEC) |
| `fastfetch/` | `~/.config/fastfetch` | The machine at a glance in every new terminal, beside a block of ciphertext ([docs/machine.md](docs/machine.md), Terminal) |
| `git/`, `tealdeer/` | `~/.config/git/config`, `~/.config/tealdeer` | git's diffs through delta (no identity here: that is `~/.gitconfig`), and `tldr` keeping its pages fresh ([docs/machine.md](docs/machine.md), Terminal) |
| `grc/` | `~/.config/grc` | Our color rules for `free` and `lsblk`, over the ones of the grc package ([docs/machine.md](docs/machine.md), Terminal) |
| `bash/` | `~/.bash_profile`, `~/.hushlogin`, `~/.bashrc`, `~/.config/bash` | The prompt: green on this machine, orange on another, red for root ([docs/machine.md](docs/machine.md), Terminal). Starts Hyprland (uwsm) on the tty1 autologin, with nothing written on the screen |
| `uwsm/`, `environment/` | `~/.config/uwsm`, `~/.config/environment.d`, `~/.XCompose` | Session environment (Qt theme, cursor), what the accent keys write (`'c` is ç: [docs/machine.md](docs/machine.md)) |
| `fcitx5/` | `~/.config/fcitx5`, `~/.config/autostart` | fcitx5 only as the composer of accents, for the browsers ([docs/machine.md](docs/machine.md), Accents) |
| `systemd/` | `~/.config/systemd/user` | User services (cliphist, replay, NAS mount, voice control, BArch Drop) |
| `bin/` | `~/.local/bin` | `barch` (CLI: the command list and globals; each area's commands in `.local/lib/barch/<area>.sh`, sourced from the repo, not stowed; [docs/cli.md](docs/cli.md)), `kernel-update`, `theme-auto`, `apps-theme`, `papirus-accent`, `nas-mount`, `keyring-wait`, `gsr-replay-saved` (the notification after a replay or recording is saved) |
| `claude/` | `~/.claude/settings.json` | Claude Code settings: the hooks that take the safety snapshots ([docs/agent.md](docs/agent.md)) |
| `games/` | `~/Games/battle.net/run.sh`, `~/Games/3dmark/run.sh`, `~/.config/gamemode.ini`, `~/.local/share/applications/steam.desktop`, `Superposition.desktop`, `3dmark.desktop` | Battle.net launcher (umu + Proton-GE), 3DMark standalone on the same Proton (the UL key does not unlock the Steam app; `run.sh setup` installs from the unzipped download), gamemode rules, Superposition benchmark launcher with Qt scaling off (unscaled, its Qt5 opened 8192 px wide off screen), Steam launcher without `GDK_SCALE` (Steam would scale twice) and with `MANGOHUD=1` (the Game HUD switch shows it in every game) |
| `clip/` | `~/.local/share/applications/barch-clip.desktop` | "Open with → BArch Clip" on any video in BArch Files (hidden from menus; the launcher has its own entry); `install.sh` pins mpv as the player, or GIO would pick this entry by name |
| `spotify/` | `~/.local/share/applications/spotify-launcher.desktop` | Spotify launcher without `GDK_SCALE` (it runs under Xwayland and already scales by `Xft.dpi`, so it scaled twice, like Steam) |
| `apps/` | `~/.local/share/applications/barch-{armory,control,files,view,shot,monitor,notes,disks}.desktop`, their icons in `~/.local/share/icons/hicolor` | Name and icon of BArch's own programs (drawn in `control/icons`), hidden from menus: the launcher has its own entries |
| `whatsapp/` | `~/.local/share/applications/barch-whatsapp.desktop` | WhatsApp in a Brave Origin window, resident in the tray ([docs/apps.md](docs/apps.md#whatsapp)) |
| `browser/` | `~/.config/{brave-origin,chromium,helium-browser}-flags.conf` | Brave Origin, Chromium and Helium without their HDR output, whose white stayed at 203 nits ([docs/machine.md](docs/machine.md)) |
| `obs/` | `~/.local/share/applications/obs-stream.desktop`, `obs-guitarra.desktop` | OBS launchers: **OBS Stream** (profile "Stream YouTube", scenes "Jogo": screen + BRIO corner, mic, PC audio) and **OBS Guitarra** (BRIO 1080p60, the room through the fifine, HEVC); the profiles and scenes go in the backup, the recordings in `~/Videos/OBS` do not |
| `calendar/` | `~/.config/khal` | khal, which the bar's agenda reads; the mail server's calendar comes with `barch calendar connect` (address and password stay out of the repo) |
| `audio/` | `~/.config/pipewire`, `~/.config/wireplumber` | PipeWire rates and resampler, onboard output at 32-bit/192 kHz, Bluetooth output-only at AAC ([docs/bar.md](docs/bar.md)), fifine mic as input only |
| `backup/` | — | `barch backup`: what restic saves to the NAS (`include.txt`, `exclude.txt`), and `windows.sh` with its own lists for the Windows side, see [docs/backup.md](docs/backup.md) |
| `finance/` | — | `barch finance import`: C6 Bank statements into Firefly III (data stays in `~/.config/firefly`) |
| `agent/` | — | Scheduled agent tasks (`tasks/`), the reactive rules (`rules.json`) and their daemon (`events.py`), the NAS health collector (`nas.py`), the iPhone receiver (`drop.py`), the failure ignore list and the upstream watch list; used by `barch` |
| `server/` | NAS | `music/`: the music pipeline (its own container, `barch-music`), downloads to `/music` in the library's style with a review queue (`barch music`, see [docs/music.md](docs/music.md)) and the catalog of `/music` the Player reads (`catalog.py`); `unraid/`: the SMBus driver OpenRGB needs there, built per Unraid kernel (see [docs/nas.md](docs/nas.md)); `books/`: the book stack's Unraid templates (Shelfmark requests, Calibre-Web-Automated for ebooks, Audiobookshelf), its README; `video/`: what Radarr and Sonarr accept (2160p HEVC HDR, a 1080p profile for what never came out in 4K, Recyclarr) and the pipeline that muxes the PT-BR dub from another release into each movie and episode, subtitles shifted along (`barch video`, its README); `torrents/`: qBittorrent's counters sampled every five minutes into SQLite (its own container, `barch-torrents`), so ratio, upload and download have a history (`barch torrents`, its README); `qbrouter/`: one qBittorrent address for Shelfmark that sends torrents of trackers banning VPNs (SAPIbr) to a second client without VPN and the rest to the PIA one, and stops any of those found in the VPN client (`barch-qbrouter`, its README); `collector/`: the history of the NAS, the firewalls and what each PC sends about itself, whichever system it runs (`barch-collector`, its README); `frigate/`: the cameras recorded around the clock on the NAS (its README); `ai-memory/`: the memory every AI shares, on both systems (Akita's ai-memory: its Unraid template and README); `lgtv/`: the daily User Script that keeps the LG TV's Developer Mode (YouTube without ads) alive (see [docs/nas.md](docs/nas.md)) |
| `tools/` | — | Generators: wallpapers (`photo_wallpapers.py` made the photos of `wallpapers/`, `make_wallpapers.py` puts them in `~/Pictures/Wallpapers`), Limine theme (`limine-theme.py`, `limine-wallpaper.py`); `plymouth/`, the boot screen ([docs/machine.md](docs/machine.md)); `vk-frames/`, the Vulkan layer that notes the time of each frame ([docs/performance.md](docs/performance.md)); `vk-format-fix/`, the Vulkan layer that keeps HDR games' red and blue in place on NVIDIA ([docs/machine.md](docs/machine.md)) |
| `control/` | — | BArch Control (`barch control`), the one window for the system, Hyprland, the machine, packages, backup, the NAS and the media, the same on Windows (without this Arch's sections) and Linux, `barch-lightsd` (the machine's lights, the board's screen and the mouse's buttons on both), and the Windows-only pieces: the theme tray, the report daemon and the dictation (`dictation/`, Win+D); its README |
| `wallpapers/` | — | The wallpapers in 4K, five photos for the night and five for the day, and their catalog (`scenes.json`) ([docs/theme.md](docs/theme.md#wallpapers)) |
| `docs/` | — | One page per area (below): what the README used to hold in full |
| `system/` | `/etc`, `/boot`, `/usr/local/bin` | Snapshot of system files (copied, never linked); list in `SYSTEM_FILES` |
| `packages/` | — | Explicitly installed packages (`pacman.txt`, `aur.txt`, `aur-ignore.txt`) |
| `scripts/` | — | `sync.sh` (save), `update.sh` (is GitHub newer, and bringing it here), `autosync.sh` (both by itself at logon and logoff: [docs/agent.md](docs/agent.md)), `check.sh` (static checks; `qml-check.sh` for the QML), `collect-system.sh` / `apply-system.sh` (`system/`), `update-packages.sh`, `lib.sh` (`PACKAGES`, `SYSTEM_FILES`, services); `bootstrap.sh` adopts configs that already exist on a configured machine into the repo (`--dry-run` first); `hw-report.sh` is a read-only hardware and kernel-log report that also runs from the Arch ISO ([docs/new-machine.md](docs/new-machine.md)) |

Folders that don't exist on a machine are simply skipped.

## The bar (Quickshell)

Press **Super+/** for the full, always up-to-date list of shortcuts (Hyprland and Neovim tabs).
The bar replaces most of a desktop environment; each piece is described in [docs/bar.md](docs/bar.md):
workspaces with app icons, Alt+Tab with live previews and the workspace overview, the launcher
(Super+Space: apps, windows, clipboard, projects, files, emoji, web, calculator, Claude, wallpapers),
window tools (minimize, pin, tabbed groups, zoom), the Control Center, the notification server with
history and DND, the lock screen, the Claude plan's usage, the Inbox of what waits for a decision,
system health, the volume OSD and the smaller widgets (system monitor, disks, VMs, AirPods, the iPhone, media).

Around it, BArch Control, the few tools with their own window and services, each with its page:

| Page | What |
|---|---|
| [docs/apps.md](docs/apps.md) | BArch Control, the one window for the system, Hyprland, the machine, packages, backup, the NAS and the media; Audio Mixer, Clip (video editor), World of Warcraft (fight plan, Armory), BArch Drop (files from the iPhone) |
| [docs/files.md](docs/files.md) | BArch Files, the file manager (Super+E, Linux and Windows): its copy engine, archives, preview, search inside files, earlier versions of a file, the other programs' open and save dialogs, send to the iPhone |
| [docs/view.md](docs/view.md), [docs/shot.md](docs/shot.md) | BArch View, pictures (HEIC, AVIF, camera raw) and PDFs, forms filled and signed; BArch Shot, a capture and what is drawn on it (Print) |
| [docs/monitor.md](docs/monitor.md), [docs/disks.md](docs/disks.md) | BArch Monitor (Linux and Windows), who uses the machine, every sensor and what it is made of; BArch Disks, partitions (resize, another file system with the files kept), health, speed, and writing an image on a stick |
| [docs/notes.md](docs/notes.md) | BArch Notes, Markdown in one folder, the bar's Quick Notes included (Super+Shift+N) |
| [docs/network.md](docs/network.md) | systemd-networkd, iwd and systemd-resolved (no NetworkManager), NTP from the pfSense, the root helper of the VPN |
| [docs/privacy.md](docs/privacy.md) | Anonymous Mode, the nftables firewall and kill switch, the PIA VPN |
| [docs/theme.md](docs/theme.md) | Palettes, the palette editor, what is generated from them, RGB lighting, the wallpapers |
| [docs/music.md](docs/music.md) | The music pipeline on the NAS and the Music app (review, covers, library, artists) |
| [docs/performance.md](docs/performance.md) | Every game recorded by itself (frames, processor, memory, graphics card), Windows against each Linux kernel |
| [docs/player.md](docs/player.md) | The Player: the NAS library played here through mpv, with Plex/Tautulli scrobbling |
| [docs/books.md](docs/books.md), [docs/video.md](docs/video.md), [docs/torrents.md](docs/torrents.md) | The book stack, Radarr/Sonarr with the PT-BR dub pipeline, qBittorrent statistics |
| [docs/voice.md](docs/voice.md) | Voice commands (Super+B: the table, Claude, or an agent in a terminal), dictation (Super+D), whisper.cpp, Piper |
| [docs/agent.md](docs/agent.md) | Claude on its own: failures, safety snapshots, scheduled tasks; the event bus, metrics and rules |
| [docs/nas.md](docs/nas.md) | NAS health through Unraid's API, the pfSense firewalls, the NAS's SMBus driver |
| [docs/backup.md](docs/backup.md) | restic to the NAS and the Backup Browser |
| [docs/finance.md](docs/finance.md) | C6 Bank statements into Firefly III |
| [docs/cli.md](docs/cli.md) | Every `barch` subcommand |
| [docs/machine.md](docs/machine.md) | True for this machine only: CPU core, kernel, boot, disk, monitors, games, NAS shares |
| [docs/new-machine.md](docs/new-machine.md) | Validating the AM5 build inside its return window: known X870E Linux problems, the day-1 USB stick test, the week-1 stress list |

## barch CLI

`barch` is the stable command line for scripts (and agents): it asks the bar over Quickshell IPC,
so it does exactly what the Control Center does. `barch help` lists everything, [docs/cli.md](docs/cli.md)
too. Every command takes `--json`. Exit codes: `0` ok, `1` the bar refused, `2` usage, `3` bar not
reachable.

## Fresh install

1. Install Arch with the layout of this machine: **[INSTALL.md](INSTALL.md)**, step by step (GPT +
   LUKS2, btrfs subvolumes, snapper, the systemd initramfs, UKIs with Limine, Secure Boot with
   sbctl, the TPM unlock), including which files of `system/` must not be applied to other
   hardware. Its steps 10–14 overlap with the ones below.
2. Then:

```bash
sudo pacman -S --needed git github-cli openssh
gh auth login                                    # SSH, upload a new key (in a test VM: -p https -w)
git clone git@github.com:bcfrutuozo/BArch.git ~/BArch
cd ~/BArch
./install.sh                    # packages (+ paru), configs, wallpapers, AirPods daemon, user services
./scripts/apply-system.sh       # system files one by one, with a diff and a prompt; services
```

3. After `apply-system.sh`: rebuild the boot images (`sudo limine-update`), re-enroll the TPM
   ([docs/machine.md](docs/machine.md)), reboot. Fill in anything marked `REDACTED`.
4. Build the kernel: `kernel-update -f`.
5. Secrets and app state: with the NAS mounted and the restic password (Bitwarden) in
   `~/.config/barch/backup/password` (mode 600; not `barch backup init`, the repository exists), pick
   this machine's last snapshot in `barch backup list` (the repository holds every machine's, so
   `latest` may be another one's), `barch backup restore <ID> ~/.ssh ~/.gnupg ~/.config/pia ...`
   (see [docs/backup.md](docs/backup.md)) and move the files into place. The calendar comes
   back with `~/.config/barch/calendar` (or `barch calendar connect`); until then its timer does nothing.

`install.sh` asks which GPU drivers to install (NVIDIA, Intel, AMD, several or none; the default is what
it detects) and `apply-system.sh` reuses the answer, so a machine without NVIDIA gets none of its
packages or files. Both detect virtual machines: there they skip the CachyOS kernel and every
disk/boot file, so the repo can be tested in a KVM guest without breaking it.

## Not stored here

SSH/GPG keys, Secure Boot keys, Wi-Fi passwords, SMB credentials, the calendar password
(`~/.config/barch/calendar/password`) and anything else secret. `collect-system.sh` skips
secret-looking files, redacts inline passwords and warns about suspicious lines. Most of these
are in the encrypted NAS backup instead (see [docs/backup.md](docs/backup.md)); the restic password itself is only in
Bitwarden and on this machine.
