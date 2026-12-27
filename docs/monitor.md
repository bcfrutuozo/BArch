# BArch Monitor

Who uses the machine, how it is doing and what it is made of (`control/src/monitor`, `control/qml/monitor`; a click on "Open BArch Monitor" in the bar's
system monitor or its right click, "Monitor" in the launcher, `barch monitor [cpu|memory|gpu|disk|net]`). Linux only.

Four pages: Ctrl+1 to Ctrl+4, or `barch monitor performance|sensors|hardware`.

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

- **Several at once:** Ctrl+click on a part, or the + in its corner, puts its charts beside the others'. The pin of a chart keeps it there
  whatever else is chosen: the load of the card, the watts of the power supply and the processor's temperature, only those, side by side.
- All of them share the same time, and the pointer over one shows that moment in every one. Each says its average, least and most of the period.
- **Test** (Ctrl+T) measures from that moment until it is ended: the charts and their averages then stay on that period, and **Copy** gives the
  result as text. A period (1 min to 1 h) goes back to now. An hour is kept at most.

## Sensors

Every reading of the machine with its lowest, highest and average since the window opened: the processor, the board, the memory sticks, the graphics
card, the SSDs, the power supply (over USB) and the UPS. Ctrl+click or two clicks keep the chart of one beside the list, as many as wanted. They can be started again, copied, and recorded to a file while something runs.

Three things only root reads, and are missing until allowed: the processor's watts (RAPL), its registers, and the fans and voltages of the
board's own chip.

## Hardware

What the machine is made of: processor and caches, board and BIOS, each memory stick, graphics card, monitors, disks, what hangs from PCIe and at which
speed, USB. It can be copied or saved, to ask for help or compare.

`tests/test_monitor.cpp` covers the reading, the grouping, what is dangerous, the sensors, and ending a process of its own.
