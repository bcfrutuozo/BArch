# Theme and wallpapers

One theme for everything: the palettes, what is generated from them, and the wallpapers.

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
bar (`theme save`, the bar is the only writer of `palettes.json`) and pins it on its
side; **Close** puts everything back. **From an image…**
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
every ten seconds whether it still is in software mode). The keyboard answers every color: when it stops, its lights are
stuck (the keys still work) and a notification says to unplug it. The keyboard has no known way back to its own lighting from the PC:
turning the control off leaves it in the last color until it is unplugged or its own lighting keys are used (Fn + F1 is its rainbow).
The rest of the machine follows the same color from the same service, without MSI Center or Armoury Crate: the
board (MEG X870E GODLIKE) with what hangs on its headers (the Arctic Liquid Freeze III and the bottom fans), the MSI
EZ120 fan hub (which also hands the fans' speed to the board: the BIOS's curve), the ASUS TUF RTX 5090 and the two
Trident Z5 RGB sticks, in the color or (Lighting, Effect) the rainbow each of them runs by itself, at a speed of 1-5
(the hub hands its fans to the board's ARGB header it is cabled to, so they are part of the board's wave instead of
drifting from it; the mouse holds the color, and the keyboard is sent nothing, so it stays in the rainbow it powers
up in: after a color, Fn + F1 on it (or a replug) goes back to it, and `flash` leaves it out). The keyboard and the mouse have a
brightness of their own (Keyboard and mouse): the color's tone as bright as they go, scaled, so a dim color for the
machine (#000011) still shows on them. The page offers the theme's tones, eighteen ready colors and one of your own. A color is chosen as the screen shows it and corrected for the LEDs (`effect::lit`,
gamma 2.2 on the tone, the brightness untouched): sent as it is, the theme's `#ff5555` came out pink. No effect is played from this PC: a synced breathing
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
from `barch-theme`, `control/cursors`). The wallpapers follow only the mode (see [Wallpapers](#wallpapers)). Generated files inside the repo are git-ignored.

**On Windows** the same choice paints what Windows lets be painted: `barch-theme` (`control/`) takes the pinned palette
of the mode in use to the accent color (taskbar, Start, title bars, every app's accent; automatic accent off), to
Windows Terminal (the schemes "BArch Dark" and "BArch Light" in a fragment of their own, the profiles' `colorScheme`
following the Windows mode), to the wallpaper (the same photos, `make_wallpapers.py` run there with numpy and Pillow
from pip, `primary.png` on landscape monitors and `secondary.png` on portrait ones) and to the BArch apps. BArch
Control's **Look** section picks them: **Theme** pins a palette on its side, **Wallpaper** each mode's photo (the
same `flavors.json` and `wallpaper.json`; on Linux it goes through `barch theme` and `barch wallpaper`). Explorer,
menus and classic windows keep Windows' own light or dark: recoloring them would take patched system themes.

## The apps' look

Every program of BArch (Control, Files, View, Shot, Monitor, Notes, Disks, the Armory, the Mixer, the Player, Clip, the palette editor) takes its look from `quickshell/ui/Ui.qml` and the
controls beside it, and the small programs also from `control/qml/kit`. A change of look is made there, never in one app alone, so all of them keep one identity:

- **Ground and cards:** by day the ground is a shade darker than the palette's and the cards are its white; by night the cards are a little lighter than the ground. A card is `Card` or the kit's `Panel`.
- **One color for each part of the machine**, in every palette (`Ui.parts`: processor blue, graphics card green, memory violet, disks cyan, network pink, power gold, the board gray); a chart of metrics
  takes its lines' colors from `Ui.inks(metrics)`. Yellow and red are left for what is near or past its limit.
- **Movement:** `Ui.quick` (120 ms) for what answers the hand, `Ui.calm` (260 ms) for what changes by itself. Numbers have digits of one width.

## Room Light

The fourth appearance of the Control Center (`barch theme room`) follows the light in the room instead of the hour: a rainy
afternoon or a closed window turns the desktop dark, the lamp lit at 21:00 turns it light. Linux only.

There is no light sensor, so `agent/ambient.py` uses the webcam: every five minutes (and when it is chosen, when the bar starts and
after an unlock) it holds the camera's exposure still for a second and a half, takes the average brightness of a 160x120 frame and
gives the camera back. The frame stays in memory; only the number is kept (`~/.local/state/barch/ambient.json`, the last 300).
The camera's light blinks at each reading, and there are none while the session is locked.

- Two readings in a row must agree, so a change takes five to ten minutes. `barch theme look` reads now, and that one decides.
- The hours of `theme-auto` say how much light counts as bright: more at night (`DAY` and `NIGHT` at the top of `ambient.py`, each a
  line to go dark and a higher one to go light). `agent/ambient.py read` gives one reading, to calibrate them.
- A mode picked by hand (the shortcut, `theme toggle`) stays until the room changes.
- Camera in use by another program: it is left alone and the mode stays. No camera, or its cover closed: the hours decide
  (a black picture within eight hours of a dark room is still that dark room).

## Wallpapers

Ten photos (since 2026-12-25; before, scenes drawn in the colors of each palette), five for each mode, graded like in a
darkroom: light, split toning, a little film grain. Some are two pictures in one scene.

| Night | Day |
|---|---|
| Moon in the mist (`moonmist`) | Forest in the mist (`mistwood`) |
| Moon over the Alps (`alpsmoon`) | Snow crest (`snowcrest`) |
| Mountain in the mist (`mistpeak`) | Hillside (`hillside`) |
| Ember forest (`ember`) | Sea of clouds (`cloudsea`) |
| Moonlit sea (`moonsea`, Aivazovsky, 1885) | Peak and day Moon (`paledaymoon`) |

**Each mode has its own choice**: all of its photos in turn, a new one every half hour (the default), or one that stays. When
the mode changes, the other mode's photo of that moment is there at once. Pick it in BArch Control's Wallpaper page
(Look), the launcher's `b ` mode (also the Control Center's Wallpaper tile; Enter asks for desktop, lock screen or both,
Shift+Enter does both) or with `barch wallpaper <photo>` and `barch wallpaper rotate [--night|--day]`. It is kept in
`~/.local/state/quickshell/wallpaper.json`: `{"desktop": {"dark": "ember", "light": "rotate"}, "lock": {...}}`.

**Your own photos** join either mode: *Add photos…* at the end of its card (or drop the files on it), or `barch wallpaper add
--night|--day <picture>`. From there they are like the others: a click keeps one on the screen, or it takes turns. The round
arrows over a photo take it out of the rotation, the ten included (it can still be chosen; one has to stay), and the bin removes one of yours.
JPEG, PNG, WebP, AVIF or TIFF, 720 pixels at least on the short side; each monitor gets it cropped around its middle, so a landscape
picture loses its sides on the portrait one. `tools/my_wallpapers.py` keeps a copy (upright, sRGB, without the camera's data, such as
the place) in `~/.local/share/barch/wallpapers`, with the list in `mine.json`: outside the repo, which is public, in the backup, and
handed to the other system sealed, like the settings (`settingsync.h`).

Nobody writes down which photo is up: it comes from the clock (half hours since 1970, modulo the mode's photos), by the
same rule in `quickshell/wallpaper/pick.js` (the bar, and the lock screen through a link) and
`control/src/themetray/scenepick.h` (BArch Control and Windows; `tests/test_scenepick.cpp`), so the desktop, the lock screen and Windows
agree and the settings shared with Windows do not change every half hour. Change the two together.

The finished 4K pictures are in the repo, `wallpapers/<photo>/` (`primary.jpg` for the main monitor, `secondary.jpg` for the
portrait one), with the catalog, `wallpapers/scenes.json` (`side`, and the `minutes` of each turn).
`tools/make_wallpapers.py ~/Pictures/Wallpapers` adds the grain and makes from them the PNGs in use, the small
pre-blurred `*-lock.png` of the lock screen and `thumb.png`; the bar and Windows' `barch-theme` run it at each start, and it only makes what is
missing or older than the repo's. `tools/photo_wallpapers.py [photo...]` is how the pictures were made, needed only
to change one: it downloads the originals (CC0 photos of Unsplash through Wikimedia Commons, NASA/GSFC/Arizona State
University's Moon, a public domain painting).

The bar shows them on every monitor (a background layer, no hyprpaper), with a crossfade at each change. On the way in
(until it is up) and on the way out (once it is gone) there is none: Hyprland's own wallpapers, logo and splash are off
(`misc` in `hypr/conf/look.lua`) and the screen is black, from which the first image fades in. On Windows `barch-theme`
puts the `lock` choice on the lock screen too.
