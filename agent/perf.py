#!/usr/bin/env python3
"""The games' sessions barch-lightsd recorded (control/src/perf, docs/performance.md), for BArch Control's Performance pages.

    perf.py list                 every session, summed up, and the systems each game was played on, as JSON
    perf.py show ID              one session along the time
    perf.py delete ID
    perf.py record on|off        whether games are recorded
    perf.py skip|unskip EXE      a program that is never recorded
    perf.py text                 the comparison of every game, to read in a terminal

A session is a file of JSON lines in BArch/performance on the games' disk, which both systems see: what it was played on, a line
a minute, the end. The sums are kept in ~/.local/state/barch/performance-index.json, so a file is read once. After 90 days
its seconds become one row a minute; frame times stay exact, being counted in bins. Everything but the files' part is pure:
agent/tests/test_perf.py.
"""
from __future__ import annotations

import collections
import json
import os
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))       # python3 -I leaves it out
import wow_place  # noqa: E402

FIRST_BIN, RATIO = 0.5, 1.01                     # control/src/perf/session.h
SECONDS_KEPT_DAYS = 90
POINTS = 600                                     # of each line of a session on the screen
LIVE_S = 150                                     # a file without its end, written this recently: still being recorded
INDEX_V = 1
COLUMNS = ("fps", "worst", "cpu", "all", "core", "ram", "gpu", "mhz", "watts", "temp", "vram")
GAMES = {"wow.exe": "World of Warcraft", "d2r.exe": "Diablo II: Resurrected", "diablo iv.exe": "Diablo IV", "overwatch.exe": "Overwatch",
         "doomthedarkages.exe": "DOOM: The Dark Ages", "doometernalx64vk.exe": "DOOM Eternal", "re9.exe": "Resident Evil Requiem"}
ID = re.compile(r"[0-9]{8}-[0-9]{6}-(windows|linux)-[a-z0-9-]+")


def game_name(exe: str, path: str = "") -> str:
    """The game's name: known, its folder in a Steam library, or the program's."""
    if exe.lower() in GAMES:
        return GAMES[exe.lower()]
    m = re.search(r"/steamapps/common/([^/]+)/", path.replace("\\", "/"), re.I)
    return m.group(1) if m else re.sub(r"\.exe$", "", exe, flags=re.I)


def ms_of(b: int) -> float:
    return FIRST_BIN * RATIO ** (b + 0.5)


def low(bins: dict[int, int], part: float) -> float | None:
    """The frame rate of the slowest frames, that part of them all: the 1% low is low(bins, .01)."""
    left = want = max(1, round(sum(bins.values()) * part))
    if not bins:
        return None
    ms = 0.0
    for b in sorted(bins, reverse=True):
        n = min(left, bins[b])
        ms, left = ms + n * ms_of(b), left - n
        if not left:
            break
    return 1000 * want / ms


def parse(text: str) -> tuple[dict, list[dict], bool]:
    """The head, the minutes and whether it ended; a last line cut by a crash is dropped."""
    head, minutes, ended = {}, [], False
    for line in text.splitlines():
        try:
            o = json.loads(line)
        except ValueError:
            continue
        if not isinstance(o, dict):
            continue
        if "began" in o:
            head = o
        elif "bins" in o:
            minutes.append(o)
        elif "end" in o:
            ended = True
    return head, minutes, ended


def rows(minutes: list[dict]):
    """Every row: when, how many seconds it stands for, and its columns by name."""
    for m in minutes:
        n = len(m["at"])
        each = m.get("seconds") or [1] * n
        columns = {c: m[c] for c in (*COLUMNS, "front") if len(m.get(c, ())) == n}
        for i in range(n):
            yield m["at"][i], each[i], {c: v[i] for c, v in columns.items() if v[i] is not None}


def add_bins(into: collections.Counter, m: dict):
    for b, n in m["bins"].items():
        into[int(b)] += n


def summary(head: dict, minutes: list[dict]) -> dict:
    """A session in one row: only what happened with the game in front."""
    bins = collections.Counter()
    for m in minutes:
        add_bins(bins, m)
    frames, ms = sum(m["frames"] for m in minutes), sum(m["ms"] for m in minutes)
    sums, seconds, top, full, known = collections.defaultdict(lambda: [0.0, 0]), 0, collections.defaultdict(float), 0, 0
    for _, n, r in rows(minutes):
        if not r.get("front", 1):
            continue
        seconds += n
        for c, v in r.items():
            sums[c][0] += v * n
            sums[c][1] += n
            top[c] = max(top[c], v)
        if "gpu" in r:
            known += n
            full += n * (r["gpu"] >= 95)
    out = {k: head.get(k) for k in ("began", "exe", "system", "os", "kernel", "driver", "gpu", "version", "width", "height", "hz", "hdr", "proton")}
    out |= {"card": out.pop("gpu"), "game": game_name(head.get("exe", ""), head.get("path", "")), "seconds": seconds, "frames": frames, "ms": round(ms, 1),
            "fps": 1000 * frames / ms if ms else None, "low1": low(bins, .01), "low01": low(bins, .001), "hitches": sum(m["hitched"] for m in minutes),
            "gpu_full": 100 * full / known if known else None, "bins": {str(b): bins[b] for b in sorted(bins)}}
    for c in ("cpu", "all", "ram", "gpu", "mhz", "watts", "temp", "vram"):
        out[c] = sums[c][0] / sums[c][1] if sums[c][1] else None
    out["ram_top"], out["temp_top"] = top.get("ram"), top.get("temp")
    return out


def on(s: dict, by: str) -> tuple[str, str]:
    """What a session counts for: its system, or the very kernel or build."""
    name = "Linux" if s["system"] == "linux" else "Windows"
    return (s["system"], name if by == "system" else f"{name} {s.get('kernel') or '?'}")


def compare(sessions: list[dict], by: str = "kernel") -> list[dict]:
    """One game's sessions put together by what they ran on, the newest first: the frames all in one count, the rest by time."""
    groups: dict[tuple, list[dict]] = collections.defaultdict(list)
    for s in sessions:
        if s["frames"]:
            groups[on(s, by)].append(s)
    out = []
    for (system, name), ss in groups.items():
        bins = collections.Counter()
        for s in ss:
            for b, n in s["bins"].items():
                bins[int(b)] += n
        seconds, frames, ms = (sum(s[k] for s in ss) for k in ("seconds", "frames", "ms"))
        row = {"system": system, "name": name, "sessions": len(ss), "seconds": seconds, "fps": 1000 * frames / ms, "low1": low(bins, .01), "low01": low(bins, .001),
               "fps_from": min(s["fps"] for s in ss), "fps_to": max(s["fps"] for s in ss), "last": max(s["began"] for s in ss),
               "hitches_hour": 3600 * sum(s["hitches"] for s in ss) / seconds if seconds else None, "ram_top": max((s["ram_top"] or 0 for s in ss), default=0) or None}
        for c in ("cpu", "all", "ram", "gpu", "watts", "temp", "vram", "gpu_full"):
            have = [s for s in ss if s[c] is not None]
            time_ = sum(s["seconds"] for s in have)
            row[c] = sum(s[c] * s["seconds"] for s in have) / time_ if time_ else None
        out.append(row)
    return sorted(out, key=lambda r: -r["last"])


def differences(sessions: list[dict]) -> list[str]:
    """What else changed between the systems, so the numbers are not only the system's: said when no session of one is alike."""
    kinds = {"resolution": lambda s: f"{s['width']}×{s['height']}" if s.get("width") else None, "HDR": lambda s: None if s.get("hdr") is None else "on" if s["hdr"] else "off",
             "NVIDIA driver": lambda s: s.get("driver"), "game version": lambda s: s.get("version")}
    out = []
    for what, of in kinds.items():
        seen: dict[str, set] = collections.defaultdict(set)
        for s in sessions:
            if s["frames"] and of(s):
                seen[s["system"]].add(of(s))
        if len(seen) > 1 and not set.intersection(*seen.values()):
            out.append(f"{what}: " + ", ".join(f"{' / '.join(sorted(v))} on {'Linux' if k == 'linux' else 'Windows'}" for k, v in sorted(seen.items())))
    return out


def along(minutes: list[dict], began: float, points: int = POINTS) -> dict:
    """The lines of one session, each point a stretch of it: means, and the worst frame of the stretch."""
    all_rows = list(rows(minutes))
    if not all_rows:
        return {}
    first, last = all_rows[0][0], all_rows[-1][0]
    step = max(1, -(-(last - first + 1) // points))
    lines: dict[str, dict[int, list]] = collections.defaultdict(dict)
    for at, n, r in all_rows:
        front = r.pop("front", 1)
        for c, v in r.items():
            if c in ("fps", "worst") and not front:
                continue                         # behind another window it may be held back
            p = lines[c].setdefault((at - first) // step, [0.0, 0, 0.0])
            p[0], p[1], p[2] = p[0] + v * n, p[1] + n, max(p[2], v)
    return {c: [{"t": round(began + first + (i + .5) * step, 1), "v": round(p[2] if c == "worst" else p[0] / p[1], 2)} for i, p in sorted(line.items())] for c, line in lines.items()}


def thin(minutes: list[dict]) -> list[dict]:
    """A minute's seconds as one row; the bins, the frames and the hitches as they were."""
    out = []
    for m in minutes:
        if "seconds" in m:
            out.append(m)
            continue
        for behind in (False, True):             # apart, or a minute half in front would count for neither
            part = [(at, r) for at, _, r in rows([m]) if bool(r.get("front", 1)) != behind]
            if not part:
                continue
            row = {"at": [part[0][0]], "seconds": [len(part)], "front": [0 if behind else 1]}
            mine = not behind
            row |= {"frames": m["frames"] if mine else 0, "ms": m["ms"] if mine else 0, "bins": m["bins"] if mine else {}, "hitched": m["hitched"] if mine else 0,
                    "hitches": m["hitches"] if mine else []}
            for c in COLUMNS:
                v = [r[c] for _, r in part if c in r]
                if v:
                    row[c] = [round(max(v) if c == "worst" else sum(v) / len(v), 2)]
            out.append(row)
    return out


# ---- the files

def folder() -> Path:
    asked = os.environ.get("BARCH_PERF_DIR")
    if asked:
        return Path(asked)
    roots = [d.rstrip("/") for d in wow_place.fixed_drives()] if sys.platform == "win32" else ["/games"]
    for root in roots:
        if Path(root + "/BArch/settings").is_dir():
            return Path(root + "/BArch/performance")
    return Path.home() / ".local/state/barch/performance"


def state() -> Path:
    return Path(os.environ.get("XDG_STATE_HOME") or Path.home() / ".local/state") / "barch"


def conf_path() -> Path:
    return Path(os.environ.get("BARCH_PERF_CONF") or Path.home() / ".config/barch/performance.json")


def read_json(p: Path) -> dict:
    try:
        o = json.loads(p.read_text(encoding="utf-8"))
        return o if isinstance(o, dict) else {}
    except (OSError, ValueError):
        return {}


def write(p: Path, text: str):
    p.parent.mkdir(parents=True, exist_ok=True)
    part = p.with_name(f"{p.name}.{os.getpid()}.part")
    part.write_text(text, encoding="utf-8", newline="\n")
    os.replace(part, p)


def sessions(now: float | None = None) -> list[dict]:
    """Every session, newest first; only the files that changed are read again."""
    now = now or time.time()
    index = state() / "performance-index.json"
    kept = read_json(index)
    kept = kept.get("sessions", {}) if kept.get("v") == INDEX_V else {}
    out, changed = {}, False
    for p in folder().glob("*.jsonl"):
        if not ID.fullmatch(p.stem):
            continue
        try:
            st = p.stat()
            stamp = [st.st_size, int(st.st_mtime)]
            old = kept.get(p.stem)
            if old and old["stamp"] == stamp:
                out[p.stem] = old
                continue
            head, minutes, ended = parse(p.read_text(encoding="utf-8", errors="replace"))
        except OSError:
            continue
        if not head:
            continue
        changed = True
        out[p.stem] = {"stamp": stamp, "ended": ended, **summary(head, minutes)}
    for i, s in out.items():
        if now - s["began"] > SECONDS_KEPT_DAYS * 86400 and not s.get("thin"):
            try:
                p = folder() / f"{i}.jsonl"
                head, minutes, _ = parse(p.read_text(encoding="utf-8", errors="replace"))
                write(p, "\n".join(json.dumps(o, separators=(",", ":")) for o in (head, *thin(minutes), {"end": 0})) + "\n")
                st = p.stat()
                s |= {"thin": True, "stamp": [st.st_size, int(st.st_mtime)]}
                changed = True
            except OSError:
                pass
    if changed or len(out) != len(kept):
        write(index, json.dumps({"v": INDEX_V, "sessions": out}, separators=(",", ":")))
    rows_ = [{"id": i, "live": not s["ended"] and now - s["stamp"][1] < LIVE_S} | s for i, s in out.items()]
    return sorted(rows_, key=lambda s: -s["began"])


def listing() -> dict:
    ss = sessions()
    games: dict[str, list[dict]] = {}
    for s in ss:
        games.setdefault(s["game"], []).append(s)
    conf = read_json(conf_path())
    return {"ok": True, "record": conf.get("record", True), "never": conf.get("never", []), "folder": str(folder()),
            "sessions": [{k: v for k, v in s.items() if k not in ("bins", "stamp")} for s in ss],
            "games": [{"game": g, "sessions": len(v), "system": compare(v, "system"), "kernel": compare(v, "kernel"), "differences": differences(v)} for g, v in games.items()]}


def file_of(i: str) -> Path:
    if not ID.fullmatch(i):
        raise SystemExit(json.dumps({"ok": False, "error": "no such session"}))
    return folder() / f"{i}.jsonl"


def show(i: str) -> dict:
    try:
        head, minutes, _ = parse(file_of(i).read_text(encoding="utf-8", errors="replace"))
    except OSError as e:
        return {"ok": False, "error": e.strerror or str(e)}
    hitches = sorted(((ms, at) for m in minutes for at, ms in m["hitches"]), reverse=True)[:12]
    s = summary(head, minutes)
    s.pop("bins")
    return {"ok": True, "id": i, "summary": s, "lines": along(minutes, head["began"]), "hitches": [{"t": head["began"] + at, "ms": ms} for ms, at in hitches]}


def configure(change) -> dict:
    conf = read_json(conf_path())
    change(conf)
    write(conf_path(), json.dumps(conf, indent=2) + "\n")
    return {"ok": True}


def text() -> str:
    def n(v, d=0):
        return "—" if v is None else f"{v:.{d}f}"
    out = []
    for g in listing()["games"]:
        out.append(f"{g['game']}\n  {'':34} {'hours':>6} {'FPS':>7} {'1% low':>7} {'0.1%':>6} {'hitch/h':>8} {'cores':>6} {'RAM MB':>7} {'GPU %':>6} {'W':>5}")
        out += [f"  {r['name']:34} {r['seconds'] / 3600:6.1f} {n(r['fps'], 1):>7} {n(r['low1']):>7} {n(r['low01']):>6} {n(r['hitches_hour']):>8} {n(r['cpu'], 1):>6} {n(r['ram']):>7} "
                f"{n(r['gpu']):>6} {n(r['watts']):>5}" for r in g["kernel"]]
        out += [f"  not alike: {d}" for d in g["differences"]]
    return "\n".join(out) or "No game recorded yet: play one for a minute."


def main(args: list[str]) -> int:
    match args:
        case ["list"]:
            answer = listing()
        case ["show", i]:
            answer = show(i)
        case ["delete", i]:
            file_of(i).unlink(missing_ok=True)
            answer = {"ok": True}
        case ["record", ("on" | "off") as v]:
            answer = configure(lambda c: c.update(record=v == "on"))
        case ["skip", exe]:
            answer = configure(lambda c: c.update(never=sorted({*c.get("never", []), exe.lower()})))
        case ["unskip", exe]:
            answer = configure(lambda c: c.update(never=[x for x in c.get("never", []) if x != exe.lower()]))
        case ["text"]:
            print(text())
            return 0
        case _:
            print(__doc__, file=sys.stderr)
            return 2
    print(json.dumps(answer, separators=(",", ":")))
    return 0 if answer["ok"] else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
