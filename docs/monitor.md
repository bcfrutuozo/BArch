# BArch Monitor

Who uses the machine, how it is doing and what it is made of (`control/src/monitor`, `control/qml/monitor`; a click on "Open BArch Monitor" in the bar's
system monitor or its right click, "Monitor" in the launcher, `barch monitor [cpu|memory|gpu|disk|net]`). On Linux and
Windows ([what differs there](#on-windows)).

Five pages: Ctrl+1 to Ctrl+5, or `barch monitor overview|processes|performance|sensors|hardware`. Each part of the machine has one color on all of them, and in
Control's charts ([theme.md](theme.md#the-apps-look)).

## Overview

The machine as it is inside the case, working, and the power that goes through it. A click on a part opens its charts; the pointer over it says more.

- **The board:** the processor by its chiplets, each core lit by its load, one bar a thread, with its clock; the four slots of memory, filled as it is used; the graphics card, with its own fans
  (it tells of two of the three: the outer ones are drawn together); each disk and network card with what goes in and out; the chipset and the case's fans, turning twenty times slower than
  the real ones. Around the processor and the card there is a glow, as strong as the watts they take.
- **The power:** wall, UPS, power supply and where it goes, by the power supply's own readings. The cables are thicker and their lights faster the more goes through; on the
  graphics card's plug, the six wires with the amperes of each. "Board, fans, lights, USB" is what is left once the card's and the processor's own numbers are taken; the UPS says a load, not watts, so none are shown.
- Things move only while the window is the one in use, thirty times a second; otherwise the numbers change and nothing turns.
- What a machine does not say is not drawn: on Windows the case's fans, and the power without a power supply on USB.

### Case

The other view of the Overview (the two buttons at the right, `barch monitor case`; the last one used is kept): the machine as it stands in its MSI Maestro 900R, seen from the front.
It is a drawing of this machine, so it is offered only with this board (`Case.qml`).

- **Heat:** each part takes the color of how near it is to its own limit, not of its degrees: the same 80 °C is little for the processor and a lot for a disk. The list at the right has them all; the pointer
  over one shows where it is, a click opens its charts. The power supply is behind the board, so it is only in the list.
- **Air:** the fans turn at their speed, and the dots go from where the air comes in to where it leaves. It is a drawing of the way, not a measure. The board only numbers its fans, so a click on a group says
  which one it is and whether it blows in or out (kept in `~/.local/state/barch/monitor.json`).
- **Lights:** the colors of `rgb.json`, turning when the effect is the rainbow; near the real ones, not the same light by light.

## One reader for all

`barch-sensors.service` (`control/src/sensors`) is the only thing that reads the machine's use and sensors: the processor, memory, the graphics card (NVML),
hwmon, disks, network, the power supply over USB and what the UPS's service leaves in its file. The bar, this Monitor, Control's GPU and Power supply pages, the
board's screen, the games' recorder and the history (`barch-events`) listen to it over a socket (`$XDG_RUNTIME_DIR/barch-sensors.sock`, a JSON a line),
so any number of windows costs one reading.

- Each listener says what it wants (`basic`, the bar's few numbers; `all`; `some`, the sensors named in `keys`; `card`; `psu`) and how often. It reads at the pace of the most
  hurried one, only what somebody waits for, and tells the slower ones the average since their last time. With nobody listening it does nothing.
- The disks come from one read of `/proc/diskstats`, however many they are; `basic` has them summed (`disk_read`, `disk_write`), and the
  busiest one (`disk_busy`, `disk_busiest`, `disk_wait`: how long programs waited for a disk).
- It keeps the last hour in memory, a point every five seconds or more, so the charts are already drawn when the window opens.
- `barch sensors` says who is listening, how often, and the processor time it has used. Measured on 2026-12-27, of one thread of the 32: 0.1 % with the bar
  alone, 1.5 % with the bar, the Monitor, Control's GPU and power supply pages and the board's screen at once.
- Without the service the Monitor reads by itself and says so at the top, the history and Control's power supply page read by themselves; the bar and the GPU page wait for it.
- What stays apart, because nothing else reads it: each process (Processes), the graphics card's use by program on Control's GPU page, and `barch psu`, which asks
  the power supply when it is called.

## Processes

- **Programs** gathers the processes of each one (by the scope `uwsm app` gave it), **Processes** is every one alone, Tab changes. A click on
  a tile or a column sorts by it. While the pointer is over the list the order holds still, so nothing slips from under a click.
- The numbers: the processor where 100 % is one thread; memory a program has for itself, without what it shares; the graphics card and its
  memory by process (NVML); the disk; the network by process over TCP (UDP, such as video calls, is only in the total).
- Beside each name, what it does, said short (`plain()` in `table.cpp`): "tab", "sound", "drawing" of a browser, the script and not its interpreter, no folders. The pointer
  over the row shows **the whole command** it was started with, and the list still finds by it. At the right, the last minute and a half of what the list is sorted by.
- The side panel has the last minutes of the selected one, its command, folder, unit and when it began.
- **Del** asks it to close, **Shift+Del** forces it, P pauses. It asks first, and says when it is part of the desktop: ending those needs
  "yes" typed. The kernel's threads are never touched, and it makes sure the process is still the same one before acting. With a filter
  typed, a program's row stands only for the processes shown.
- It reads `/proc` in a thread of its own, some 20 ms each time, and stops while nobody looks at the window.
- A Steam game has its own name, whatever its program is called.

## Performance

Charts of the last minutes: every thread of the processor, by CCD, with its clocks; memory and swap; the graphics card, its clocks, watts and
**why it goes no faster** (at its power limit, its temperature…); each disk and each network card.

- **Their size** is the window's: few charts fill it, many get smaller, down to 220 pixels, and then the page scrolls. What comes below
  them (each core, the other numbers) stays in sight when there is room. Only the charts in sight are drawn, and none while the page scrolls.
- **Several at once:** Ctrl+click on a part, or the + in its corner, puts its charts beside the others'; Shift+click takes all from
  the last one clicked to it (with Ctrl too, added to the ones there), Ctrl+A every part. The pin of a chart keeps it there
  whatever else is chosen: the load of the card, the watts of the power supply and the processor's temperature, only those, side by side.
- All of them share the same time, and the pointer over one shows that moment in every one. Each says its average, least and most of the period.
- **The clocks** go up and down many times a second: they are their average, in a band from the least to the most of each moment.
- **What happened** is a line across the charts, with its name: a game opened or closed, the mains gone, the machine started, a service that failed (from what `barch-events` noted), and the
  graphics card held back by its power or its heat (since the window opened).
- **The cores over time:** a row each, by chiplet, the stronger the busier; the pointer says which, how much and when, and the charts above show that moment. The last hour at most.
- **Test** (Ctrl+T) measures from that moment until it is ended: the charts and their averages then stay on that period, and **Copy** gives the
  result as text. A period goes back to now: up to 1 h from what `barch-sensors` remembers; **6 h, 24 h and 7 d** from the history `barch-events` keeps, for the
  readings that are in it (the others say that only their last hour is kept).

## Sensors

Every reading of the machine with its lowest, highest and average since the window opened: the processor, the board, the memory sticks, the graphics
card, the SSDs, the power supply (over USB) and the UPS. The bar of each is where it is now between the lowest and the highest, in the
color of its part, yellow or red only near its limit. A folded group says itself in a line. The star of a row (or Ctrl+click, or two clicks) makes it a **favorite**: on top of the list, with its chart beside it.
The same click takes it away, and Shift+click does the same to all from the last one clicked to it. **Clear**, on the line of Favorites, takes all of them away and **Bring back** undoes it.
The buttons above the list are **sets** of favorites: Game, Temperatures, Power and Fans come ready, **Save as a set** keeps the ones of now with a name, and a
right click changes or deletes one. **Show it in the bar** (right click, Linux) puts up to three beside the bar's system monitor. They can be started again, copied, and recorded to a file while something runs.

The processor's watts (RAPL) need a udev rule, and the fans and voltages of the board's own chip the `nct6683` module; without them they are not in the list. A fan
header with nothing in it is left out, and so is a card reader or a stick until something is read from it or written to it.

## Hardware

What the machine is made of: a card for each part (**Everything**), or one part alone, with what matters most of it first and the rest below; the processor's chiplets and caches and the memory's
slots are drawn. What a part has many of (disks, USB, PCIe…) is a card each, with what it is (a microphone, the lights, a receiver: `sortOf()`), and a click opens all it says. USB is by where each hangs: the machine's own ports, or behind which hub, for those share one cable. Above them it is drawn (Linux): the chips on the left, the hubs, and each thing at the end of its cable, thicker the
faster (`wiresOf()`; the two halves of a USB 3 hub are one). Over one, its way lights up; a click opens its card. Where on the case a port is, the machine does not say. A PCIe link is drawn by its lanes, stronger the newer. It can be searched, copied or saved, to ask for help or compare; no serial number nor address is in it.
A right click copies a value; in what was searched the arrows move and **Ctrl+C** copies.

- **Processor:** design, caches and their ways, chiplets, its best cores, every instruction set and protection it has, by its own word (CPUID, `chip.cpp`).
- **Memory:** what runs now, and each DDR5 stick by its SPD (`memory.cpp`): who made it and when, whose chips are in it and how they are organized, its regulator, and its JEDEC, EXPO and XMP profiles with
  their timings and voltages. A stick slower than its profile is marked. On Linux the SPD comes from the kernel (`spd5118`, no root); on Windows from `barch-lightsd`, which also reads the timings the memory controller
  runs at (`deep::timings`, the same numbers as ZenTimings; Zen 4 and 5). Linux has no way to those without root.
- **Board:** BIOS and its chip, and on Windows the plugs and slots with what is in each: on Linux only root reads those tables.
- **Graphics card:** who assembled it, design, memory and its bandwidth, limits of clock, power and temperature, Resizable BAR, link.
- **Screens:** size, range of refresh, how much of sRGB and DCI-P3 it covers and its kinds of HDR, all by the screen's own EDID.
- **Disks:** the health of each NVMe (`nvme.cpp`): life used, written and read, hours, temperature, spare blocks, errors; on Windows also its power, its limits of heat and what it can do. On Linux they are the
  numbers `barch-disk-health` wrote in the last hour.
- **Network, sound, USB, PCIe:** each device with its driver and version, its ids, where it is and at which speed.

**A logo** (or the maker's name, where there is none), always in the same room and on a light ground (black ones are seen by night too), sits beside the system, the processor, the board, the graphics card, each screen and (where the maker is known) a memory stick, disk, network card, sound or USB or PCIe device
(`picture.cpp`, `agent/hardware_pics.py`): its maker's or product line's own mark (Arch Linux, Ryzen, GeForce, MSI, Dell, Realtek, Logitech…), not a photo of the exact item — nobody's exact
board, stick or disk has a reliable, unblocked photo online, and even an article that names the exact model is no guarantee its own photo is the right variant (a real case: Wikipedia's
picture for "AMD Ryzen 9 9950X3D" was of a different, rare dual-die SKU). A logo has no such risk. It is looked for once per brand or product line ever seen here and kept in
`~/.local/share/barch/hardware-pics/` (never in the repo), one file per brand in its `manifest.json`; opening the page again never fetches it twice, and every part of the same brand
shares the one logo. The source is Wikidata's own "logo image" property, picked by hand once per brand rather than found by a loose search (`WIKIDATA_SUBJECTS`; G.Skill has none there, so
its own site's header logo is used instead) — a short list, so an unfamiliar maker (an ASMedia controller, the UPS's own brand…) is simply left without one; there is no way to set one by
hand. The sidebar keeps plain icons, where a logo would be too small to read; a device without a logo has only the icon of what it is.

## On Windows

The same window, pages and names (`barch-monitor`, "BArch Monitor" in the Start menu); what reads the machine is `*_win.cpp`, beside the `*_linux.cpp` of the same thing.

- **No service:** only the Monitor shows all of it there, so it reads by itself, once a second and only while its window is open. The charts begin when it opens;
  6 h, 24 h and 7 d come from the collector on the NAS, for what `barch-reportd` sends it (the graphics card, the power supply, the UPS).
- **What only an Administrator may read** comes from `barch-lightsd`, which is one: the processor's temperature and each chiplet's (PawnIO's signed `AMDFamily17` module, only its
  read), the memory sticks', what is written in these and their timings (Hardware), and the network by program (the kernel's tracing, UDP too, without what stays in the machine). It answers over a pipe (`src/deep`): a question is one letter, an answer only numbers.
  The one thing it writes is the stick's page register (MR11, lost with the power), which chooses which 128 of its 1024 bytes are shown, and it goes back to the first.
  Ten seconds after the last question it puts all of it away. With the lights off those readings are not there, and the rest is.
- **Programs:** nothing in Windows says which program a process belongs to. It is the one that started it, until a Steam game, or one with a window of its own from another folder (`whose()`).
  The services are together as "Windows services", each with its name.
- **Close** asks its windows, as their X does; a program with none is only ended by force, and it says so. What Windows cannot live without is never touched, and what runs as an administrator cannot be.
- The disk of a program is everything it reads and writes, what was already in memory too: Windows tells no more without an Administrator.
- Not there: the board's fans and voltages, how long programs waited, the load average.

`tests/test_monitor.cpp` covers the reading, the hardware's tables (a real stick's SPD), the grouping, what is dangerous, the sensors, what `barch-sensors` tells and averages, and ending a process of its own; `tests/test_deep.cpp` the numbers of `src/deep`. `BARCH_LOOK=1` makes both print what this machine says.
