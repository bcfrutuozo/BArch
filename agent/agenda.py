#!/usr/bin/env python3
"""The bar's agenda as barch-events watches it: a notice before each event and another when it starts.

upcoming() asks khal (repeating events and time zones are its business); due() is pure: which notices are to be given
now. All-day and cancelled events give none.
"""
from __future__ import annotations

import json
import subprocess
from datetime import datetime
from pathlib import Path

DATA = Path.home() / ".local/share/calendars"
LATE_S = 600          # the machine was asleep at the start: still worth saying for this long


def stamp() -> float:
    """Changes when an event is created, edited or deleted here."""
    try:
        return max([p.stat().st_mtime for p in DATA.glob("*/*")], default=0.0)
    except OSError:
        return 0.0


def upcoming() -> list[dict]:
    r = subprocess.run(["khal", "list", *(a for f in ("title", "start-long", "all-day", "location", "cancelled")
                                          for a in ("--json", f)), "today", "2d"],
                       stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=20)
    if r.returncode != 0:
        raise RuntimeError(r.stderr.strip()[-200:] or "khal failed")
    return parse(r.stdout)


def parse(out: str) -> list[dict]:
    """khal's answer, one JSON list per day."""
    events = {}
    for line in out.splitlines():
        if not line.startswith("["):
            continue
        for e in json.loads(line):
            if str(e.get("all-day")) == "True" or e.get("cancelled"):
                continue
            start = datetime.strptime(e["start-long"], "%d/%m/%Y %H:%M")
            title = e.get("title") or "(sem título)"
            events[(title, start)] = {"title": title, "start": start, "place": " ".join((e.get("location") or "").split())}
    return list(events.values())


def due(events: list[dict], now: datetime, said: dict, before_s: int) -> list[tuple[str, dict]]:
    """[(event name, its fields)] to emit now; what was given goes into `said` (key: time), old ones leave it.

    The key is title and start, not the uid: the iPhone gives an edited event a new one."""
    for k in [k for k, ts in said.items() if now.timestamp() - ts > 2 * 86400]:
        del said[k]
    out = []
    for e in events:
        left = (e["start"] - now).total_seconds()
        if 0 < left <= before_s:
            name, minutes = "calendar.soon", max(1, round(left / 60))
            text = f"Falta{'m' if minutes > 1 else ''} {minutes} minuto{'s' if minutes > 1 else ''}, às {e['start']:%H:%M}"
        elif -LATE_S < left <= 0:
            name, minutes = "calendar.start", int(-left // 60)
            text = f"Começou há {minutes} minuto{'s' if minutes > 1 else ''}" if minutes else "Começa agora"
        else:
            continue
        key = f"{name}|{e['start']:%Y-%m-%d %H:%M}|{e['title']}"
        if key in said:
            continue
        said[key] = now.timestamp()
        out.append((name, {"title": e["title"], "time": f"{e['start']:%H:%M}", "place": e["place"], "minutes": minutes,
                           "text": text + (f" · {e['place']}" if e["place"] else "")}))
    return out
