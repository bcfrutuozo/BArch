# BArch Monitor

Who uses the machine, how it is doing and what it is made of (`control/src/monitor`, `control/qml/monitor`; a click on "Open BArch Monitor" in the bar's
system monitor or its right click, "Monitor" in the launcher, `barch monitor [cpu|memory|gpu|disk|net]`). Linux only.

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

What the machine is made of, all of it one below the other (**Everything**) or a part alone: processor and caches, board and BIOS, each memory stick, graphics card, monitors, disks, what hangs from PCIe and at which
speed, USB. It can be copied or saved, to ask for help or compare.

`tests/test_monitor.cpp` covers the reading, the grouping, what is dangerous, the sensors, what `barch-sensors` tells and averages, and ending a process of its own.
