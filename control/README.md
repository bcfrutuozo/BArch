# BArch Control

One window that controls the machine, the same on Linux and Windows: C++ and Qt Quick, always drawn
with Vulkan (no fallback to another API). Each area is a section in the sidebar, which opens to its pages: System,
Hyprland, Machine, Look, Packages, Backup, House, Torrents, Music, Video, Books. The first two and Packages are
about this Arch: `linux: true` in `qml/sections.js`, neither built nor shown on Windows. What each one does is in `docs/`.

- `src/main.cpp`: the window, Vulkan, fonts. `--page torrents/sources` opens a page (`section/page`, and `hypr/options/input`
  one of the options' sections), `--grab file.png` draws the window, saves it and quits (`QT_QPA_PLATFORM=offscreen` for
  no window at all). One instance: a second start hands its page to the open window (`QLocalServer`) and quits.
- `src/compat/`: the few Quickshell types the shared pages use (`Singleton`, `Quickshell.env`,
  `Quickshell.clipboardText`, `Quickshell.execDetached`, `FileView`, `Process`, `StdioCollector`, `SplitParser`,
  Hyprland's `rawEvent`), only as much of each as they need. On Windows
  `Process` maps the Linux commands the Stores run (`platformCommand`): `sh` to Git for Windows' bash (never
  System32's, WSL's), `python3` to `python -X utf8` (UTF-8 output, which `-I` would not take from `PYTHONUTF8`), and `~/.local/bin/barch` to the repo's `barch` run by that bash.
- `src/machine/`: the power supply over USB (`psu.*`, `agent/psu.py` in C++: read only, its requests are a closed
  list), the HID transport of each system, and `barch-psu`, one reading in the terminal. `tests/`: `ctest`.
  Also the lights of the NZXT Function 2 keyboard (`nzxt.*`: one lighting frame, every key in one color) and of the
  Corsair Scimitar Elite Wireless SE (`corsair.*`: Corsair's Bragi protocol, through the Slipstream receiver or the
  cable), the MSI board with what hangs on its headers and the MSI EZ120 fan hub (`msi.*`: feature reports; the hub
  also hands the fans' speed to the board, the BIOS's curve), the ASUS TUF RTX 5090 and the G.Skill Trident Z5 RGB
  sticks (`ene.*`, ENE controllers over `smbus.*`: NvAPI's I2C for the card, PawnIO's SmbusPIIX4 module for the
  memory), and `barch-rgb` to try them: the page (`lightsmodel.*`) only writes `rgb.json` (`lightsettings.h`).
  `src/lightsd/` (`barch-lightsd`, no window) follows it, with only commands the devices forget when unplugged or powered
  off (`allowed()`, `writeAllowed()`: nothing is ever saved to them; the keyboard keeps the last frame, having no known
  way back to its own lighting but its own Fn + F1 or a replug, so in the rainbow it is sent none). On Windows it runs as the task "BArch Lights" (at logon, elevated: PawnIO opens only as
  Administrator), which BArch Control registers once, asking UAC; declined, it runs from the Run key without the memory.
  `build-windows.bat` fetches `SmbusPIIX4.bin` and, for the Monitor's temperatures and memory timings, `AMDFamily17.bin` (PawnIO.Modules 0.2.12, its hash checked) next to it. On Linux
  it is the user service `barch-lightsd.service` (`main_linux.cpp`: SIGTERM and logind's sleep instead of the window
  messages, the kernel's uevents for what is plugged in), with no root: udev opens the hidraw nodes, the two I2C buses
  (`smbus_linux.cpp`, i2c-dev) and uinput (`70-barch-control.rules`). A file `rgb-flash.json` next to `rgb.json` makes
  the keyboard and the mouse blink (`barch rgb flash`).
  The board's own screen, the Dynamic Dashboard III (Board screen page, `screenmodel.*`; `dashboard.*` for the protocol,
  read from MSI Center's API and checked on the board;
  its commands only go on the control pipe, on Linux as feature reports: one on the interrupt endpoint, which hidraw picks
  for an output report, and it takes nothing more until a USB reset): what it shows is drafted and drawn in the page, composed from
  MSI's own pictures kept outside the repo in `~/.local/share/barch/dashboard-previews`, and only Send writes
  `~/.local/state/barch/dashboard.json` (`dashboardsettings.h`), which `barch-lightsd` follows. Monitoring is up to five
  pages of six items under a header the firmware draws by itself (CPU core and chipset A, not choosable); temperatures,
  fans and voltages the screen reads itself, CPU, GPU and RAM use are this PC's (`lightsd/sysload.*`: GetSystemTimes and
  GlobalMemoryStatusEx, or /proc; NVML) once a second: no sensor knows them, the firmware draws whatever number it is given (its
  last four digits). Before the system shuts down, restarts, logs off or sleeps the service turns it to its own clock
  (WM_ENDSESSION, PBT_APMSUSPEND; SIGTERM, PrepareForSleep), so the firmware, the boot loader and the other system show the time and nothing
  stale (a screen that stops taking commands is left alone until something new is sent, it is plugged in again or the
  machine wakes); back to the monitoring when it starts or the machine wakes. Modes and data live in the screen's RAM: with no
  power at all it comes back on its factory layout (checked), never written. A video or image of yours is converted by
  ffmpeg (H.264 baseline, 400x864, up to a minute) and uploaded once, when sent; saving or deleting its files,
  resetting it, its settings files and its firmware are refused (`dashboard::allowed()`).
  And what the mouse's bindable buttons do (Keys and buttons): the twelve side buttons, the wheel's click
  and the DPI button (`corsair::kButtons`), each a shortcut, a macro, a text or something to open, everywhere or while
  one program is in front. The page (`bindsmodel.*`) only writes `~/.config/barch/keys.json` (`bindsettings.h`; key
  names are ckb-next's, positions and not letters: `keynames.cpp`); `barch-lightsd` plays it (`lightsd/keyengine.*`,
  `binds.*`). In software mode the side buttons give nothing by themselves, and the wheel's click and the DPI button
  neither once bound (the wheel still clicks where it is bound only for another program), which is why the lights and
  the binds are one switch. On Windows they go in with SendInput, not elevated: a program
  running as administrator does not get them. On Linux (`keyout_linux.h`), through a keyboard and a pointer of our own in
  uinput, a text through `wtype` and what is opened through `uwsm app`; the program in front is Hyprland's
  (`programs_linux.h`), a Wine game under its `.exe`, and `x.exe` and `x` are one program, so one `keys.json` serves both.
  The page also shows the mouse's battery (both systems): `barch-lightsd` reads it along with its ten-second check, and
  at once when the kernel says the cable came or went (`mouseCable()`), and
  writes `~/.local/state/barch/mouse.json` (`mousestate.h`, covered by `tests/test_mousestate.cpp`; written when it
  changes and every five minutes, so a reading older than fifteen means the service stopped); on Linux `agent/mouse.py`
  (`barch mouse status`, run by the bar's mouse widget) reads that file while the service runs and asks the mouse itself,
  writing the same file, while it does not.
- `src/machine/settingsync.*`: one set of settings for both systems: `keys.json`, `dashboard.json` (with its video and
  MSI's preview pictures), `rgb.json`, `flavors.json`, `wallpaper.json`, and the pipelines' `music.json`, `video.json` and
  `torrents.json`. They meet in `BArch/settings` on the games' disk, which Windows and Linux both see (`/games` here):
  never in the repo, which is public. That disk is not encrypted, so every file there is (`sealed.*`: AES-256-GCM, OpenSSL
  or CNG); the key is `~/.config/barch/settings.key` on each system's own encrypted disk, made the first time from the
  collector's token both have. If one system says it cannot open the files, copy that file over from the other. Synced by
  `barch-lightsd` as it starts and at every change, by BArch Control as it opens and closes, and on Linux by
  `barch-settings.service` at login and logout (`barch control sync` by hand), so a change is there when the other system
  starts; a change on both sides keeps the newest and leaves the other as `.bak`. Without the folder nothing is synced.
  Keys only Linux uses (the firewalls, the NAS, ...) are not in it. What a button opens is a path of one system only.
  On Windows it also leaves the system's version in `BArch/windows-version`, plain, for Limine's menu (`docs/machine.md`).
  `tests/test_settingsync.cpp`.
- `qml/house/`: the NAS, the firewalls and the history, from the collector on the NAS (`server/collector`,
  `~/.config/barch/collector.json`). The first two pages are in `quickshell/center`; `Store.qml` gives them the same names.
- `src/reportd/` (`barch-reportd`, Windows, no window, at logon while turned on in History): the power supply every five
  seconds and the graphics card every second (`gpusample.*`, NVML: `gpu.clock`, `gpu.mem_clock`, `gpu.power`, `gpu.temp`,
  `gpu.util`, `gpu.vram_pct`, `gpu.pstate`, the names of `agent/events.py` on Linux; `gpu.errors`, the nvlddmkm errors and
  Display 4101 recoveries in the System log, so a crash shows next to the clock it ran at), one average a minute (with
  minimum and maximum) to the collector. History draws them under "GPU clock", "GPU clock, peaks" and "GPU driver errors". The collector's events come back as Windows
  notifications (`notices.h`), and so does its silence: three minutes without an answer is the NAS gone.
  It also runs `agent/ups.py serve`, the UPS (`docs/bar.md`, UPS), and says its events; the page is `quickshell/center/UpsPage.qml`, in House here.
  And `agent/disk_win.py serve`: disk and NTFS errors of the System log, and the games' disk when it is missing (`docs/agent.md`, Automation).
- `src/saver/`, `qml/saver/` (`barch-saver`, Windows): the Linux lock screen (`quickshell/lock/LockScreen.qml`, its shaders and all) as the
  screensaver (`docs/bar.md`, Lock screen). `Main.qml` is its `ctl`, what `Lock.qml` is on Linux: a property `LockScreen.qml` starts to use goes in both.
  It only draws: it never asks for a password. `barch-saver --on` makes it Windows' screensaver (once; `--off` undoes it), `--lock` starts it,
  `--grab out.png [--rest]` takes a picture. Windows runs the copy named `barch-saver.scr`.
- `src/perf/`: every game's frames and what it takes of the machine, recorded by `barch-lightsd` in a thread of its own
  ([docs/performance.md](../docs/performance.md)); `barch-perf` does it in a terminal. `tests/test_perf.cpp`. The pages are in
  `qml/performance`, told by `agent/perf.py`.
- `src/gpu/` (`barch-gpu`, Windows and Linux, no Qt, nothing left running): the graphics card's clock offsets and clock
  limit, in place of Afterburner: the offsets through NVAPI on Windows and NVML on Linux (as LACT does), the limit
  through NVML on both (`nvidia-smi -lgc 0,<max>`'s). `barch-gpu status` reads the offsets; `apply --core <MHz> --mem
  <MHz> [--max <MHz>]` (Administrator, root on Linux) sets them in Afterburner's units (+2500 on the memory takes
  nvidia-smi's 13801 MHz to 16301); `reset` undoes both. The driver forgets them at every boot and driver reset, so a
  boot task applies them (`--log <file>` keeps what it did), on Windows:
  `schtasks /create /tn "BArch GPU" /tr "\"<dist>\barch-gpu.exe\" apply --core 350 --mem 2500 --max 3000" /sc onstart /delay 0000:30 /ru SYSTEM /rl HIGHEST /f`.
  Afterburner must not apply its own offsets as well: NVML does not see them, and the two may add up. The values are
  this RTX 5090's, found in [docs/machine.md](../docs/machine.md). On Linux `install-gpu.sh` puts it in `/usr/local/bin`
  with `barch-gpu.service` (boot and resume, `nvidia-persistenced`), the same values, enabled by hand. `tests/test_gpu.cpp` covers the command line.
- `src/themetray/` (`barch-theme`, Windows, no Qt): Light / Dark / Auto in the tray for the Windows theme, the
  Control Center's choice. Auto is light from 8 to 18 (`schedule.h`, the hours of `theme-auto`); a change made in
  between stays until the next turn. One timer for that turn, checked again on resume and unlock. The first run
  registers it at logon; `barch-theme light|dark|auto` tells the running one.
  At logon it also brings a newer BArch from GitHub (`update.h`, `docs/agent.md`).
  It also keeps the other apps' tray icons (`traykeep.h`): Windows 11 has no "show all icons", and an app that
  updates to another path (WindowsApps' `Name_<version>_...`, Discord's `app-<version>`) comes back as a new icon,
  hidden and last. Watching `HKCU\Control Panel\NotifyIconSettings`, a new icon is shown (`IsPromoted`, live) and
  a new version takes its old one's place in `UIOrderList` and its shown or hidden state; the old key goes when its
  executable is gone from disk. Explorer reads that order only as it starts, so the place shows at the next logon.
  It also remembers each app apart from its version (`tray-apps`: shown or hidden, left to right, kept after the
  app's keys are gone), so a version that shows up after Windows already dropped the old key, or while
  `barch-theme` was not running, still goes back after the app it followed and keeps the state you gave it.
  An icon you hide by hand stays hidden, and so do its next versions.
  What it did: `~/.local/state/barch/tray.log`; the icons it has seen: `tray-known` there (the first run only
  takes note, so whatever is hidden then stays hidden).
  It is also what the bar's Theme.qml is on Linux for the BArch apps: it writes `~/.local/state/quickshell/theme.json`
  (`palette.h`) from the repo's `palettes.json` for the mode the apps are in (flavors.json's palettes if any, else
  Dracula and Latte), at start and whenever the mode turns, so every `Ui.qml` here (BArch Control) follows light and
  dark live. The pointer follows the same mode: `cursors/classic` (Bibata, black with a white edge) while the apps are
  light, `cursors/ice` (white, black edge) while dark, written to `HKCU\Control Panel\Cursors`, as `apps-theme` does on
  Linux. And the palette of that mode on Windows (`winlook.h`): the accent and its shades, Windows Terminal's "BArch Dark" and
  "BArch Light" (a fragment under `%LOCALAPPDATA%\Microsoft\Windows Terminal\Fragments\BArch`) and the wallpaper on each
  monitor and on the lock screen (wallpaper.json's `lock` choice, WinRT's `LockScreen`), so both turn with the mode
  and, when all of the photos take turns, every half hour (`scenepick.h`); `barch-theme apply` has the running one read the choice
  again (`docs/theme.md`). The choice is made in the **Look** section (`qml/ThemePage.qml`, `qml/WallpaperPage.qml`,
  `src/machine/lookmodel.*`).
- `src/claudetray/` (`barch-claude`, Windows, Qt Quick and a Widgets tray icon): the Claude plan's usage, the
  bar's robot of `quickshell/claude` (`docs/bar.md`). The robot has the bar's color (`levels.h`: green to
  red as the five-hour window goes, red from 90 % of any limit, in the palette of the mode); its tooltip has the session and the week; a click opens
  `qml/claude/Panel.qml` above it (each limit with its reset, the plan, where the week went, extra usage). The panel is
  Windows 11's own look, not the bar's palette: a flyout like the volume and network ones (WinUI's sizes and colors,
  Segoe UI Variable and Segoe Fluent Icons, the system's light or dark and its accent, `look.h`), on the solid
  background flyouts fall back to, with the round corners, border and shadow DWM draws (DWM's acrylic is not applied
  to a tool popup: it showed gray). It asks Anthropic's OAuth usage endpoint with
  this machine's Claude Code login (`~/.claude/.credentials.json`; the token never leaves `model.cpp` and is never
  refreshed here: when it has expired, it has Claude Code renew it with a one-word Haiku request, no tools, nothing
  saved, at most once in 30 minutes) every five minutes; `usage.h` turns the answer into what the panel reads, as `usage.py` does.
  The first run registers it at logon (**Start with Windows** in its menu); `barch-claude` again opens the panel.
- `src/inboxtray/` (`barch-inbox`, Windows, a Widgets tray icon, no QML): what waits for a decision in the music and
  video pipelines, the music and video lines of the bar's Inbox (`quickshell/inbox`, `docs/bar.md`): the music review
  queue, the library albums to decide, the dub jobs in review; and the Scimitar's battery from `mouse.json`, one thing
  to do at 20% or under, always in the menu, with a warning at 20% and at 10% once each per discharge.
  The mouse also has its own icon while it answers, in the color of its battery as in the bar (faded asleep, a bolt on the cable;
  a click opens the Keys page), and so has the UPS (`upsicon.h`; a click opens House › UPS). The total on the accent over inbox-arrow-down, only while
  there is something; the tooltip lists each source, a click opens BArch Control on the first one with something (the
  menu on any), and a notification says what grew. Every two minutes with `music.json` and `video.json` (read each
  time); `inbox.h` is the counting, covered by `tests/test_inbox.cpp`. The first run registers it at logon (**Start
  with Windows** in its menu); `barch-inbox` again asks now.
- `dictation/` (Windows, .NET, elevated): Win+D dictation, the Windows half of `docs/voice.md`'s Super+D. Not part of the
  CMake build: `dictation/install.ps1`, as administrator, builds and installs it. Its tray icon follows the taskbar's theme.
- `src/appwindow.*`: what the programs with a window share: Vulkan, fonts, the repo's folder, one window per program, `--grab`.
- `src/files/`, `qml/files/` (`barch-files`, Linux and Windows): the file manager (`docs/files.md`); `core.*` are its pure rules, `folder.*` a pane, `tests/test_files.cpp` covers both
- `src/kit/`, `qml/kit/` (`BArch.Kit`): what the programs with a window of their own share; `src/picture/`: any picture into a QImage
- `src/view`, `src/shot`, `src/monitor`, `src/notes`, `src/disks` and their `qml/`: BArch View, Shot, Monitor, Notes and Disks (`docs/`), Linux only but for the Monitor, each with its `tests/test_<name>.cpp`
- `src/armory/`, `qml/armory/` (`barch-armory`, Linux and Windows): the World of Warcraft Armory (`docs/apps.md`), its pages in
  `../quickshell/armory`, its work in `../agent/wow_armory.py`
  and, for the Simulation tab, `../agent/wow_sim.py` (SimulationCraft itself is built by `../agent/wow_simc.py`, outside the repo), and for This week `../agent/wow_week.py`. `barch-armory raid/gear` opens a mode and a tab; with `--grab`, `--size 520x940` and `--mouse "30,26! 105,110"` (`!` clicks) draw any window size and the tooltips.
- `icons/`: the programs' icons, `.svg` for Linux (the `apps` stow package links them) and `.ico` for Windows.
- `qml/`: the sidebar and what surrounds a section's pages. `sections.js` is the list of sections and pages and the sidebar's search
  over it (`tests/test_sections.cpp`): a page's `words` are what else finds it, in English and Portuguese, and `parts` the places
  inside it. `--find text` starts with that search typed, for a `--grab`.
- The pages, `Store.qml` and the shared controls are the ones in `../quickshell`, not copies:
  `barch_section()` in `CMakeLists.txt` builds a QML module out of an app's files. These folders
  have no window of their own any more (`qmldir` and the links to `ui/` stay for qmllint): a change shows after a build.
  Files of sections Windows has too stay clear of Hyprland and Wayland types and of names Qt 6.10 reserves (`long` as a parameter).

A new section: its `barch_section()` (inside `if(NOT WIN32)` when it is this Arch's), an entry in
`qml/sections.js` with its pages and their search `words` (`linux: true` for the same reason), its component (`qml/`, `qml/linux/`) with `page`, `title`,
`navigate()` and, for the counts in the sidebar, `marks`, and its folder in the build patterns of `scripts/update.sh`. A
Store asks only while its `active` is true, bound by the component to the window being visible; the repo is
`Quickshell.env("BARCH_REPO")`.

## Build

Linux: `qt6-base qt6-declarative qt6-shadertools openssl cmake ninja`, then

```bash
./build-linux.sh    # build/linux/barch-control and barch-lightsd (restarted if running); also `barch control build`
```

Windows: Visual Studio with C++ and Qt 6.10.3 (msvc2022_64) in `C:\Qt`, then `build-windows.bat`:
`build\windows\dist\barch-control.exe`, with Qt next to it. It also keeps **BArch Control** in the Start menu, pointing there. The icon and mono fonts are downloaded
(Nerd Fonts 3.5.1) and embedded; Segoe UI stands in for Noto Sans.

## Configuration

Torrents reads `~/.config/barch/torrents.json` (URL and token, see `docs/torrents.md`); on Windows
that is `%USERPROFILE%\.config\barch\torrents.json`. Music reads `music.json` and Video `video.json` there (copied
from Linux; `docs/music.md`, `docs/video.md`); Video runs the repo's `video.py` (`BARCH_VIDEO_PY`, set at start). The theme comes from
`~/.local/state/quickshell/theme.json`, Dracula when there is none.

## Cost

What is not on the screen does not run: a page reads or asks only while it is shown and the window is not
minimized (the lights paint once per change, device or resume, never in a loop). Measure it when adding a section;
minimized, the app should use no CPU worth counting and make no request.
