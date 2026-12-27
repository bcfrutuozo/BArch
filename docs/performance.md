# Performance

Every game is recorded by itself, on Windows and on Linux, so the two systems (and each Linux kernel) can be compared on what
was really played. BArch Control's **Performance** section shows it: **Sessions** (one session along the time, each chart
marked with its system) and **Windows × Linux** (one game's sessions put together, kernel by kernel or system by system).
`barch perf` prints the comparison, `barch perf browse` opens it.

## What is recorded

- **What it ran on:** Windows' build or Linux's kernel (`uname -r`), NVIDIA driver, Proton, the game's version, the window's size,
  refresh rate, HDR.
- **Each second:** frames and the longest one; the game's processor use (in cores) and memory; the whole processor and its busiest
  core; the graphics card's use, clock, power, temperature and memory. On Linux the recorder reads only the game's own side: the
  machine's is what `barch-sensors` tells everyone ([monitor.md](monitor.md#one-reader-for-all)), kept from the start of the session to its end.
- **Each minute:** how many frames took how long, in bins 1% wide. The averages and the 1% and 0.1% lows come from them, over one
  session or over many. The frames themselves are not kept.

The averages count only the time with the game in front. A frame longer than a second is a loading screen and does not count; a
hitch is a frame over 25 ms and over two and a half times the usual one. With frame generation, what is counted is what the game
hands over. The graphics card's use at 95% or more is told as "full": below it, the processor or a limit was holding the frames.

Everyday play is not a benchmark: the page says how far apart one system's own sessions are, and what was not alike (driver,
resolution, HDR, game version). A smaller difference means nothing.

## What it costs

It lives in `barch-lightsd`, which runs anyway: no process of its own. With no game open it sleeps until Windows or Hyprland says
another program came to the front. With one open it wakes once a second, at the lowest priority, and writes a few KB once a minute.

- **Windows:** the frames come from ETW, asked for the "Present" event of that one process, filtered before it is written. In a
  240 FPS test it agreed with PresentMon (237.65 and 237.61 FPS, 1% low 116 and 115) without using enough processor for Windows to
  count, where PresentMon took 0.6% of a core. It needs an Administrator, which the "BArch Lights" task is.
- **Linux:** `tools/vk-frames`, an implicit Vulkan layer loaded by `BARCH_FRAMES=1` (Steam, Battle.net and 3DMark's launchers):
  one clock read and one store a frame, in `/dev/shm/barch-frames-<pid>`. With `vkcube` it told 419.6 FPS where the layer's own
  count gave 419.3, the recorder taking 0.1% of a core. `BARCH_FRAMES_DISABLE=1` turns it off for a game.

## Files

`BArch/performance` on the games' disk, which both systems see (`~/.local/state/barch/performance` without it), one file a session,
JSON lines (`control/src/perf/session.h`): the system, a line a minute, the end. About 0.3 MB an hour; after 90 days the seconds
become one row a minute, the frame times stay exact. A session under 45 seconds is not kept; a crash loses the last minute.

`~/.config/barch/performance.json`: `record` (the switch on the page), `never` (programs left out, "Stop recording this game"),
`also` (programs to record that are not recognized as games). On Windows a game is what the Game Bar recognized or what is in a Steam
library; on Linux, what draws through the layer. It records only while the lights' service runs (Machine, Lighting).
