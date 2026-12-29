# BArch Monitor

Who uses the machine, how it is doing and what it is made of (`control/src/monitor`, `control/qml/monitor`; a click on "Open BArch Monitor" in the bar's
system monitor or its right click, "Monitor" in the launcher, `barch monitor [cpu|memory|gpu|disk|net]`). On Linux and
Windows ([what differs there](#on-windows)).

Four pages: Ctrl+1 to Ctrl+4, or `barch monitor performance|sensors|hardware`.

## One reader for all

`barch-sensors.service` (`control/src/sensors`) is the only thing that reads the machine's use and sensors: the processor, memory, the graphics card (NVML),
hwmon, disks, network, the power supply over USB and what the UPS's service leaves in its file. The bar, this Monitor, Control's GPU and Power supply pages, the
board's screen, the games' recorder and the history (`barch-events`) listen to it over a socket (`$XDG_RUNTIME_DIR/barch-sensors.sock`, a JSON a line),
so any number of windows costs one reading.

- Each listener says what it wants (`basic`, the bar's few numbers; `all`; `card`; `psu`) and how often. It reads at the pace of the most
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
- **Test** (Ctrl+T) measures from that moment until it is ended: the charts and their averages then stay on that period, and **Copy** gives the
  result as text. A period goes back to now: up to 1 h from what `barch-sensors` remembers; **6 h, 24 h and 7 d** from the history `barch-events` keeps, for the
  readings that are in it (the others say that only their last hour is kept).

## Sensors

Every reading of the machine with its lowest, highest and average since the window opened: the processor, the board, the memory sticks, the graphics
card, the SSDs, the power supply (over USB) and the UPS. Ctrl+click or two clicks keep the chart of one beside the list, Shift+click those of all from the last one clicked to it, and
**Clear** takes them away. They can be started again, copied, and recorded to a file while something runs.

The processor's watts (RAPL) need a udev rule, and the fans and voltages of the board's own chip the `nct6683` module; without them they are not in the list. A fan
header with nothing in it is left out, and so is a card reader or a stick until something is read from it or written to it.

## Hardware

What the machine is made of, all of it one below the other (**Everything**) or a part alone. It can be searched, copied or saved, to ask for help or compare; no serial number nor address is in it.
A click picks a row, the arrows move between them, **Ctrl+C** (or a right click) copies the value under it.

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

**A logo** sits above the system, the processor, the board, the graphics card, each screen and (where the maker is known) a memory stick, disk, network card, sound or USB or PCIe device
(`picture.cpp`, `agent/hardware_pics.py`): its maker's or product line's own mark (Arch Linux, Ryzen, GeForce, MSI, Dell, Realtek, Logitech…), not a photo of the exact item — nobody's exact
board, stick or disk has a reliable, unblocked photo online, and even an article that names the exact model is no guarantee its own photo is the right variant (a real case: Wikipedia's
picture for "AMD Ryzen 9 9950X3D" was of a different, rare dual-die SKU). A logo has no such risk. It is looked for once per brand or product line ever seen here and kept in
`~/.local/share/barch/hardware-pics/` (never in the repo), one file per brand in its `manifest.json`; opening the page again never fetches it twice, and every part of the same brand
shares the one logo. The source is Wikidata's own "logo image" property, picked by hand once per brand rather than found by a loose search (`WIKIDATA_SUBJECTS`; G.Skill has none there, so
its own site's header logo is used instead) — a short list, so an unfamiliar maker (an ASMedia controller, the UPS's own brand…) is simply left without one; there is no way to set one by
hand. The sidebar's own icon becomes the logo too, for a part that is a single thing (the system, the processor, the board, the card) and for Memory when every stick fitted happens to be
the one brand; one made of several possibly different brands, such as Disks, Screens, Network, Sound, USB or PCIe, keeps its plain icon in the sidebar, with the logo only beside each of
its own rows.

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
