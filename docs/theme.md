# Theme and wallpapers

One theme for everything: the palettes, what is generated from them, and the wallpapers drawn in their colors.

`quickshell/.config/quickshell/theme/palettes.json` holds the palettes and `theme/Theme.qml`
derives everything from them. A palette is ten tones (`crust`, `base`, `surface`, `overlay`,
`subtext`, `text`, `accent`, `green`, `yellow`, `red`, the Catppuccin names) plus a label and,
optionally, sixteen official terminal colors (`ansi`); without them the terminal colors are
derived (`palette/palette.js`, shared with the editor). It ships with forty, each with the
official colors of its theme: twenty-six dark (OLED, Dracula, Catppuccin Mocha / Macchiato /
Frappé, Tokyo Night and Storm, Nord, Gruvbox, Solarized, Rosé Pine and Moon, Everforest,
Kanagawa and Dragon, One Dark, Ayu Dark and Mirage, GitHub Dark, Monokai Pro, Flexoki, Night
Owl, Palenight, Oxocarbon, Horizon, Nightfox) and fourteen light (Catppuccin Latte, Nord Light,
Snow, Paper, Solarized Light, Rosé Pine Dawn, Everforest Light, One Light, Ayu Light, GitHub
Light, Flexoki Light, Gruvbox Light, Tokyo Night Day, Dayfox). A tone that failed the editor's
contrast checks with its official value was moved in lightness just enough to pass (mostly
accents and yellows of the light ones). Whether a palette is dark comes from its `base`. One
of each side is pinned: the dark one is what Dark mode shows, the light one what Light mode
shows. The **Themes** tile in the Control Center lists them in the two groups with their colors;
a click pins it (`barch theme dark nord`, `barch theme light snow`, `barch theme palettes`; saved
in `~/.local/state/quickshell/flavors.json`).

Everything that opens over the windows (the bar's panels, notifications, launcher, menus, OSD) takes its edge from
`popupBorder` and `popupBorderWidth` in `Theme.qml`: 2 px of the accent softened into the background. The plain
`border`, for what is inside them, is almost the background's color and vanished over a window of the same theme.

**Palette editor** (`quickshell/palette/`, its own Quickshell window: **Edit palettes…** in the
Themes tile, `barch theme edit [palette]`, or "Palette Editor" in the launcher): the ten tones
with hex fields and hue / saturation / lightness sliders, contrast checks (text, subtext and
accent on base, crust on accent, the three state colors), a sample (bar island, buttons, the
sixteen terminal colors, a focused border) and the window itself painted with the draft. Every
change goes to the bar as `theme preview`, so the bar, the Hyprland borders, GTK and the lock
show the draft live (a light draft is shown even in Dark mode); **Save** writes it through the
bar (`theme save`, the bar is the only writer of `palettes.json`), pins it on its side and
renders its wallpapers in the background; **Close** puts everything back. **From an image…**
(also `barch theme from-image photo.jpg --id praia`) runs `tools/palette_from_image.py`: the
picture's dominant colors become the background ramp, the most present saturated color the
accent, the nearest hues the green / yellow / red, each pushed to the minimum contrast, and the
result opens in the editor unsaved. Delete refuses a pinned palette. Custom palettes live in the
same `palettes.json`, so they are saved with the repo.

From the pinned pair it generates the colors for
foot, Neovim, the lock screen, the Hyprland borders, GTK 3 (`BArch-dark/light` themes over adw-gtk3),
GTK 4/libadwaita, qt6ct, fontconfig and MangoHud. The keyboard (NZXT Function 2, ANSI) and the mouse (Corsair
Scimitar Elite Wireless SE, through its Slipstream receiver or its cable) follow it too. On Windows `barch-lightsd`
(`control/`) paints them over USB, without NZXT CAM or iCUE: again when the theme or the settings change, when a device
is plugged in, after a resume and when the mouse wakes up (it goes back to its own profile while asleep, and is asked
every ten seconds whether it still is in software mode). The keyboard has no known way back to its own lighting from the PC:
turning the control off leaves it in the last color until it is unplugged or its own lighting keys are used (Fn + F1 is its rainbow).
The rest of the machine follows the same color from the same service, without MSI Center or Armoury Crate: the
board (MEG X870E GODLIKE) with what hangs on its headers (the Arctic Liquid Freeze III and the bottom fans), the MSI
EZ120 fan hub (which also hands the fans' speed to the board: the BIOS's curve), the ASUS TUF RTX 5090 and the two
Trident Z5 RGB sticks, in the color or (Lighting, Effect) the rainbow each of them runs by itself, at a speed of 1-5
(the hub hands its fans to the board's ARGB header it is cabled to, so they are part of the board's wave instead of
drifting from it; the mouse holds the color, and the keyboard is sent nothing, so it stays in the rainbow it powers
up in: after a color, Fn + F1 on it (or a replug) goes back to it, and `flash` leaves it out). The keyboard and the mouse have a
brightness of their own (Keyboard and mouse): the color's tone as bright as they go, scaled, so a dim color for the
machine (#000011) still shows on them. No effect is played from this PC: a synced breathing
or wave cost up to a sixth of a core, the memory's SMBus most of it. Nothing is saved to any of them: powered off, they show their own profile until the service
paints them again. The memory is reached through PawnIO, which needs Administrator, so the service runs as the
elevated task "BArch Lights" (`control/README.md`). On Linux it is the user service `barch-lightsd.service`,
with the devices opened by udev (`70-barch-control.rules` in `system/`), no root. `barch-rgb info` (`control/build/`) lists what answers.
The board's own screen (the Dynamic Dashboard III) is BArch Control's Board screen page: monitoring (here CPU and DDR
voltage, CPU fan, CPU, GPU and RAM use under the firmware's own CPU core and chipset header), one of its clocks or
animations, or a video of yours, previewed in the page and sent only when asked. It shows its clock from shutdown until
the service feeds it again, and after a full power loss its factory layout until then (`control/README.md`).
BArch Control is the same on both systems (`barch control`, or the launcher), and so are its files: `rgb.json` and
`dashboard.json` in `~/.local/state/barch`, `keys.json` in `~/.config/barch`, the same on both through
`/games/BArch/settings`, encrypted (`control/README.md`, `settingsync.*`). From the terminal (`agent/rgb.py`, which
only writes `rgb.json`): `barch rgb control on|off`, `color green` (a tone of the palette or a hex), `brightness`,
`effect static|rainbow`, `on|off`; `barch rgb flash red 4` blinks the keyboard and the mouse and goes
back, which the `vpn-dropped` rule does. Changing the pinned palette of the mode in use
repaints the bar, the borders, the lock and the open GTK apps at once; terminals, Neovim and Qt
apps already open keep their colors until reopened. `theme-auto` switches the Hyprland theme,
the apps (`apps-theme`: GTK theme, Papirus icons, cursor: Bibata Modern Classic, black with a white edge, when light
and Bibata Modern Ice, white with a black edge, when dark, from `bibata-cursor-theme-bin`; Windows gets the same pair
from `barch-theme`, `control/cursors`); the wallpapers are drawn in the colors
of the palette in use (see [Wallpapers](#wallpapers)). Generated files inside the repo are git-ignored.

**On Windows** the same choice paints what Windows lets be painted: `barch-theme` (`control/`) takes the pinned palette
of the mode in use to the accent color (taskbar, Start, title bars, every app's accent; automatic accent off), to
Windows Terminal (the schemes "BArch Dark" and "BArch Light" in a fragment of their own, the profiles' `colorScheme`
following the Windows mode), to the wallpaper (the same scenes, `make_wallpapers.py` run there with numpy and Pillow
from pip, `primary.png` on landscape monitors and `secondary.png` on portrait ones) and to the BArch apps. BArch
Control's **Look** section picks them: **Theme** pins a palette on its side, **Wallpaper** the desktop's scene (the
same `flavors.json` and `wallpaper.json`; on Linux it goes through `barch theme` and `barch wallpaper`). A palette's
wallpapers are drawn in the background the first time it is pinned, the other side's ahead of the turn. Explorer,
menus and classic windows keep Windows' own light or dark: recoloring them would take patched system themes.

## Wallpapers

The bar draws them, so on the way in (until it is up) and on the way out (once it is gone) there is none: Hyprland's own
wallpapers, logo and splash are off (`misc` in `hypr/conf/look.lua`) and the screen is black, from which the first image
fades in.

**Wallpapers** on every monitor (a background layer, no hyprpaper), drawn by
`tools/make_wallpapers.py` in the colors of every palette of the theme: it reads the palettes
from `theme/palettes.json` and derives sky, light, water, trees and so on from their ten tones, so
a dark palette renders the night (moon, stars) and a light one the day (sun). Twenty-three scenes
(Mountains, Waves, Dunes, Forest, City, Aurora, Lake, Hills, Clouds, Mesa, Retro, Polygons, Mesh,
Nebula, Bokeh, Contours, and the less minimal Sumi-e (ink-wash mountains on paper), Papercut
(layered paper hills with soft shadows), Pixel (a 320x180 pixel-art valley with ordered dithering,
in 12 px blocks at 4K), Lighthouse (its beam at night), Flow field (thousands of lines following
the wind), plus two of one side only: Rain (drops on a window, city lights behind: dark palettes)
and Sunflowers (light palettes). Those two are a pair: in a palette of the other side their folder
holds a copy of the pair, so rain picked at night turns into sunflowers by day and nothing (bar,
lock screen, Windows) looks for a file that is not there, while the pickers list only the scenes of
the side in use (`only` and `pair` in the catalog, `SIDES` in the script). Each in `~/Pictures/Wallpapers/<palette>/<scene>/` as `primary.png`
(main monitor), `secondary.png` (portrait), the small pre-blurred `*-lock.png` copies for the lock
screen and a `thumb.png`. The bar shows the folder of the palette in use, crossfading when the
mode or the pinned palette changes; a palette without a folder yet uses Dracula or Latte
meanwhile and gets rendered in the background the first time it is pinned (about a minute,
a notification only if it fails; `barch wallpaper render [palette|all]` does it by hand). The launcher's `b `
mode (also the Wallpaper tile in the Control Center) lists the scenes with thumbnails and marks
the ones in use; Enter asks where to apply it (desktop and lock screen, desktop only, lock
screen only), Shift+Enter applies it to both. The choice lives in
`~/.local/state/quickshell/wallpaper.json` (`barch wallpaper`), which the lock screen watches,
so the two can differ; a click in BArch Control's Wallpaper page sets both. On Windows `barch-theme` puts the
`lock` scene on Windows' lock screen too, in the palette of the mode, so it turns with it like the desktop. `make_wallpapers.py ~/Pictures/Wallpapers [-p palette]... [scene...]`
regenerates them (a new scene is a function in `SCENES`, approved only after a look at it in every palette; a new palette in `palettes.json` is
enough, and a palette saved in the editor renders its set by itself).
