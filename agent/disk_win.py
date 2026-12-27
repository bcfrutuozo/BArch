"""agent/disk_win.py: on Windows, what agent/diskwatch.py is on Linux: disk errors as they are logged, and the games' disk.

    python disk_win.py serve     what barch-reportd runs: a line of JSON for each event, until its input closes
    python disk_win.py           one look, for a person: the last disk errors of the System log

It reads the System log through wevtutil (any user may) once a minute, from the last record it saw, so what was logged right
before a crash is said at the next logon. Windows does not know Linux's btrfs, but both systems share the SSD it is on: a disk
error here is a warning for it as well. The games' disk is the one with a BArch folder; it is missed only after it was seen
once. BArch/needs-chkdsk is left there by /usr/local/bin/barch-games-repair (Linux). Nothing here writes to a disk but its own
state and the removal of that file. `query()`, `parse()`, `news()` and `gone()` are pure, covered by agent/tests/test_disk_win.py.
"""
from __future__ import annotations

import json
import subprocess
import sys
import threading
import time
import xml.etree.ElementTree as ET
from pathlib import Path

STATE = Path.home() / ".local/state/barch/disk-win.json"
EVERY_S = 60
AGAIN_S = 3600
SAYS = {
    ("disk", 7): "a bad block: part of the disk cannot be read",
    ("disk", 11): "the disk's controller reported an error",
    ("disk", 51): "a read or a write failed",
    ("disk", 52): "the disk says it is about to fail: back it up now",
    ("disk", 153): "a read or a write had to be tried again",
    ("disk", 154): "a read or a write failed in the hardware",
    ("stornvme", 11): "the NVMe's controller reported an error",
    ("stornvme", 129): "the NVMe stopped answering and was reset",
    ("storahci", 11): "the SATA controller reported an error",
    ("storahci", 129): "a SATA disk stopped answering and was reset",
    ("ntfs", 50): "data could not be saved and was lost",
    ("ntfs", 55): "the filesystem is damaged: run chkdsk /f on it",
    ("ntfs", 98): "the filesystem needs a check: run chkdsk /f on it",
    ("ntfs", 140): "data could not be written to the disk",
}
PROVIDERS = {"disk": "disk", "stornvme": "stornvme", "storahci": "storahci", "ntfs": "ntfs", "microsoft-windows-ntfs": "ntfs"}


# ---------------------------------------------------------------- pure

def query(after: int) -> str:
    """The XPath of the errors after a record. Level 1 to 3: Ntfs 98 is also how a healthy volume is reported (level 4)."""
    names = " or ".join(f"@Name='{n}'" for n in ("disk", "stornvme", "storahci", "Ntfs", "Microsoft-Windows-Ntfs"))
    ids = " or ".join(f"EventID={i}" for i in sorted({i for _, i in SAYS}))
    return f"*[System[Provider[{names}] and (Level=1 or Level=2 or Level=3) and ({ids}) and EventRecordID>{after}]]"


def parse(xml: str) -> list[dict]:
    """wevtutil's XML as [{record, source, id, where}], the oldest first."""
    if not xml.strip():
        return []
    out = []
    for e in ET.fromstring(xml).iter():
        if e.tag.rsplit("}", 1)[-1] != "Event":
            continue
        d = {"record": 0, "source": "", "id": 0, "where": ""}
        for x in e.iter():
            tag, text = x.tag.rsplit("}", 1)[-1], (x.text or "").strip()
            if tag == "Provider":
                d["source"] = PROVIDERS.get(x.get("Name", "").lower(), "")
            elif tag == "EventID":
                d["id"] = int(text or 0)
            elif tag == "EventRecordID":
                d["record"] = int(text or 0)
            elif tag == "Data" and not d["where"] and (text.startswith("\\Device\\") or (len(text) in (2, 3) and text[1] == ":")):
                d["where"] = text.replace("\\Device\\", "").rstrip("\\")
        if (d["source"], d["id"]) in SAYS:
            out.append(d)
    return sorted(out, key=lambda d: d["record"])


def news(found: list[dict], said: dict, now: float) -> list[dict]:
    """The events to say: the same error of the same disk once an hour, with how many there were."""
    groups: dict[str, list[dict]] = {}
    for d in found:
        groups.setdefault(f"{d['source']}:{d['id']}:{d['where']}", []).append(d)
    out = []
    for key, ds in groups.items():
        if now - said.get(key, 0) < AGAIN_S:
            continue
        said[key] = int(now)
        d = ds[0]
        times = f" ({len(ds)} times)" if len(ds) > 1 else ""
        out.append({"event": "disk.kernel", "title": "Disk error", "urgent": True,
                    "text": f"{(d['where'] or d['source']).rstrip(':')}: {SAYS[d['source'], d['id']]}{times}."})
    return out


def gone(drive: str, st: dict) -> list[dict]:
    """The games' disk (its letter, "" when it is not there): missed at the second look in a row, once."""
    if drive:
        back = st.get("missed", 0) >= 2
        st["games"], st["missed"] = drive, 0
        return [{"event": "mount.back", "title": "Games disk", "text": f"{drive} is there again.", "urgent": False}] if back else []
    if not st.get("games"):
        return []
    st["missed"] = st.get("missed", 0) + 1
    if st["missed"] != 2:
        return []
    return [{"event": "mount.missing", "title": "Games disk missing", "urgent": True,
             "text": f"{st['games']} is not there: Windows did not find the games' disk. Look for it in Disk Management."}]


# ---------------------------------------------------------------- Windows

def wevtutil(*args: str) -> str:
    r = subprocess.run(["wevtutil", "qe", "System", "/f:xml", "/e:Events", "/uni:true", *args], capture_output=True,
                       stdin=subprocess.DEVNULL, timeout=60, creationflags=0x08000000)          # no console window
    if r.returncode:
        raise OSError(f"wevtutil: {r.returncode}")
    raw = r.stdout
    return (raw.decode("utf-16", "replace") if raw[:2] == b"\xff\xfe" else raw.decode("utf-16-le", "replace")
            if raw[1:2] == b"\0" else raw.decode("utf-8", "replace")).lstrip("\ufeff")


def newest() -> int:
    """The last record of the log, whatever it is about."""
    for x in ET.fromstring(wevtutil("/rd:true", "/c:1")).iter():
        if x.tag.rsplit("}", 1)[-1] == "EventRecordID":
            return int(x.text or 0)
    return 0


def games() -> str:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import wow_place
    return next((d.rstrip("/") for d in wow_place.fixed_drives() if Path(d, "BArch").is_dir()), "")


def chkdsk(drive: str) -> list[dict]:
    """Linux repaired the volume in a hurry: said once."""
    mark = Path(drive + "/", "BArch", "needs-chkdsk")
    if not drive or not mark.exists():
        return []
    mark.unlink()
    return [{"event": "disk.check", "title": "Check the games' disk", "urgent": False,
             "text": f"Linux had to repair {drive} to open it. With no game open, run as administrator: chkdsk {drive} /f"}]


def look(st: dict) -> list[dict]:
    out = []
    last = newest()
    if not 0 <= st.get("record", -1) <= last:          # the first time, or the log was started again
        st["record"] = last
    elif last > st["record"]:
        out += news(parse(wevtutil(f"/q:{query(st['record'])}")), st.setdefault("said", {}), time.time())
        st["record"] = last
    return out


def serve() -> int:
    stop = threading.Event()
    threading.Thread(target=lambda: (sys.stdin.read(), stop.set()), daemon=True).start()          # barch-reportd is gone
    try:
        st = json.loads(STATE.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        st = {}
    st["missed"] = 0
    while not stop.is_set():
        before, out = json.dumps(st), []
        for step in (lambda: look(st), lambda: gone(games(), st), lambda: chkdsk(st["games"] if not st.get("missed") and st.get("games") else "")):
            try:
                out += step()
            except (OSError, ValueError, ET.ParseError, subprocess.SubprocessError) as e:
                print(f"disk: {e}", file=sys.stderr, flush=True)
        if json.dumps(st) != before:
            STATE.parent.mkdir(parents=True, exist_ok=True)
            tmp = STATE.with_suffix(".tmp")
            tmp.write_text(json.dumps(st), encoding="utf-8")
            tmp.replace(STATE)
        for e in out:
            print(json.dumps(e), flush=True)
        stop.wait(EVERY_S)
    return 0


if __name__ == "__main__":
    if "serve" in sys.argv[1:]:
        sys.exit(serve())
    for d_ in parse(wevtutil("/q:" + query(0), "/rd:true", "/c:20")):
        print(d_["record"], d_["where"], SAYS[d_["source"], d_["id"]])
    print("games' disk:", games() or "not found")
