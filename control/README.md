# BArch Control

One window that controls the machine, the same on Linux and Windows: C++ and Qt Quick, always drawn
with Vulkan (no fallback to another API). Each area is a section in the sidebar; Torrents is the first.

- `src/main.cpp`: the window, Vulkan, fonts. `--page torrents/sources` opens a page, `--grab file.png`
  draws the window, saves it and quits.
- `src/compat/`: the few Quickshell types the shared pages use (`Singleton`, `Quickshell.env`,
  `FileView`, `Process`, `StdioCollector`), only as much of each as they need.
- `src/machine/`: the power supply over USB (`psu.*`, `agent/psu.py` in C++: read only, its requests are a closed
  list), the HID transport of each system, and `barch-psu`, one reading in the terminal. `tests/`: `ctest`.
  Also the Corsair K95 and Scimitar lights (`corsair.*`, `barch-rgb`): the page (`lightsmodel.*`) only writes
  `rgb.json` (`lightsettings.h`). On Windows `src/lightsd/` (`barch-lightsd`, no window, at logon while the lights are
  controlled) follows it over USB, with
  only commands the devices forget when unplugged (`allowed()`), and only the light key and the bindable ones report to it; on Linux
  `barch-rgb.service` follows through ckb-next.
  And what their bindable keys do (Keys and buttons; Windows only, on Linux ckb-next's window does it): the twelve side
  buttons, the top two and the wheel's click, G1-G6, the profile and the lock key (`corsair::kButtons`), each a shortcut, a
  macro, a text or something to open, everywhere or while one program is in front. The page (`bindsmodel.*`) only writes
  `~/.config/barch/keys.json` (`bindsettings.h`; key names are ckb-next's, positions and not letters: `keynames.cpp`);
  `barch-lightsd` plays it (`lightsd/keyengine.*`, `binds.*`). In software mode these keys give nothing by themselves,
  which is why the lights and the binds are one switch. They go in with SendInput, not elevated: a program running as
  administrator does not get them.
- `qml/house/`: the NAS, the firewalls and the history, from the collector on the NAS (`server/collector`,
  `~/.config/barch/collector.json`). The first two pages are the System Center's; `Store.qml` gives them the same names.
- `src/reportd/` (`barch-reportd`, Windows, no window, at logon while turned on in History): the power supply every five
  seconds, one average a minute (with minimum and maximum) to the collector. The collector's events come back as Windows
  notifications (`notices.h`), and so does its silence: three minutes without an answer is the NAS gone.
- `src/themetray/` (`barch-theme`, Windows, no Qt): Light / Dark / Auto in the tray for the Windows theme, the
  Control Center's choice. Auto is light from 8 to 18 (`schedule.h`, the hours of `theme-auto`); a change made in
  between stays until the next turn. One timer for that turn, checked again on resume and unlock. The first run
  registers it at logon; `barch-theme light|dark|auto` tells the running one.
  At logon it also looks for a newer BArch on GitHub (`update.h`, `docs/agent.md`).
- `dictation/` (Windows, .NET, elevated): Win+D dictation, the Windows half of `docs/voice.md`'s Super+D. Not part of the
  CMake build: `dictation/install.ps1`, as administrator, builds and installs it. Its tray icon follows the taskbar's theme.
- `qml/`: the sidebar and what surrounds a section's pages.
- The pages, `Store.qml` and the shared controls are the ones in `../quickshell`, not copies:
  `barch_section()` in `CMakeLists.txt` builds a QML module out of an app's files. A change there
  reaches the Quickshell app and this one. Such files stay clear of Hyprland and Wayland types and
  of names Qt 6.10 reserves (`long` as a parameter).

A new section: its `barch_section()`, an entry in `sections` in `Main.qml` and its component.

## Build

Linux: `qt6-base qt6-declarative qt6-shadertools cmake ninja`, then

```bash
cmake --preset linux && cmake --build --preset linux    # build/linux/barch-control
```

Windows: Visual Studio with C++ and Qt 6.10.3 (msvc2022_64) in `C:\Qt`, then `build-windows.bat`:
`build\windows\dist\barch-control.exe`, with Qt next to it. The icon and mono fonts are downloaded
(Nerd Fonts 3.5.1) and embedded; Segoe UI stands in for SF Pro.

## Configuration

Torrents reads `~/.config/barch/torrents.json` (URL and token, see `docs/torrents.md`); on Windows
that is `%USERPROFILE%\.config\barch\torrents.json`. The theme comes from
`~/.local/state/quickshell/theme.json`, Dracula when there is none.

## Cost

What is not on the screen does not run: a page reads or asks only while it is shown and the window is not
minimized (the lights paint once per change, device or resume, never in a loop). Measure it when adding a section;
minimized, the app should use no CPU worth counting and make no request.
