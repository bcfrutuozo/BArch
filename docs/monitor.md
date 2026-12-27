# BArch Monitor

Who uses the machine, and what to do about it (`control/src/monitor`, `control/qml/monitor`; a click on "Open BArch Monitor" in the bar's
system monitor or its right click, "Monitor" in the launcher, `barch monitor [cpu|memory|gpu|disk|net]`). Linux only.

- **Programs** gathers the processes of each one (by the scope `uwsm app` gave it), **Processes** is every one alone, Tab changes. A click on
  a tile or a column sorts by it. While the pointer is over the list the order holds still, so nothing slips from under a click.
- The numbers: the processor where 100 % is one thread; memory a program has for itself, without what it shares; the graphics card and its
  memory by process (NVML); the disk; the network by process over TCP (UDP, such as video calls, is only in the total).
- The side panel has the last minutes of the selected one, its command, folder, unit and when it began.
- **Del** asks it to close, **Shift+Del** forces it, P pauses. It asks first, and says when it is part of the desktop: ending those needs
  "yes" typed. The kernel's threads are never touched, and it makes sure the process is still the same one before acting. With a filter
  typed, a program's row stands only for the processes shown.
- It reads `/proc` in a thread of its own, some 20 ms each time, and stops while nobody looks at the window.

`tests/test_monitor.cpp` covers the reading, the grouping, what is dangerous, and ending a process of its own.
