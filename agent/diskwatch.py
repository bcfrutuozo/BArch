#!/usr/bin/env python3
"""agent/diskwatch.py: what the kernel says about the local disks, the moment it says it, and whether each one is mounted.

    python3 agent/diskwatch.py [--json]      the mounts of /etc/fstab that are missing or read-only now

agent/disk.py reads the counters, an hour late and only what the disk or btrfs counts; an IO_PAGE_FAULT or a /games that did
not mount is in neither. barch-events follows the kernel's journal through `classify()` (disk.kernel) and looks at the mounts
through `mounts()` and `changes()` (mount.missing, mount.readonly, mount.back). Those and the other functions of the first part
are pure, covered by agent/tests/test_diskwatch.py. On Windows agent/disk_win.py does the same with the Event Log.
"""
from __future__ import annotations

import json
import re
import subprocess
import sys
from pathlib import Path

GAMES = "/games"                                          # what `barch disk repair` knows how to repair
REPAIR = Path("/usr/local/bin/barch-games-repair")
REMOTE = ("cifs", "nfs", "nfs4", "sshfs", "fuse.sshfs")

# (kind, what matches, its group 1 being the device), the first that matches wins
DEV = r"((?:nvme\d+(?:n\d+)?(?:p\d+)?|sd[a-z]+\d*|dm-\d+))"
KERNEL = [(kind, re.compile(rx)) for kind, rx in (
    ("iommu", r"^nvme ([0-9a-f]{4}:[0-9a-f]{2}:[0-9a-f]{2}\.\d): .*IO_PAGE_FAULT"),
    ("readonly", rf"^BTRFS.*\(device {DEV}[^)]*\).*forced readonly"),
    ("btrfs", rf"^BTRFS (?:error|critical|alert|emergency) \(device {DEV}[^)]*\)"),
    ("btrfs", rf"^BTRFS warning \(device {DEV}[^)]*\): .*(?:csum failed|checksum (?:error|verify failed))"),
    ("controller", r"^nvme (nvme\d+): (?:controller is down|.*timeout, |.*reset controller|Removing after probe|Disabling device|Device not ready)"),
    ("io", rf"^{DEV}: .*I/O Error \("),
    ("io", rf"(?:I/O|critical \w+) error, dev {DEV}, (?!.*DISCARD)"),
    ("io", rf"^Buffer I/O error on dev(?:ice)? {DEV}"),
    ("ntfs", rf"^ntfs3\({DEV}\): .*(?:NTFS errors|corrupt|[Ff]ailed to (?:read|sync|load))"),
)]
SAYS = {
    "iommu": "the disk read memory it was not given (IO_PAGE_FAULT), which can corrupt data",
    "readonly": "btrfs stopped writing to protect the data: the filesystem is read-only now",
    "btrfs": "btrfs found an error",
    "controller": "the disk stopped answering and was reset",
    "io": "a read or a write failed",
    "ntfs": "the NTFS filesystem has an error",
}


# ---------------------------------------------------------------- pure

def classify(msg: str) -> tuple[str, str] | None:
    """A kernel line as (kind, device): nvme0n1p1, dm-0, or the PCI address of an NVMe; None when it is no disk error."""
    for kind, rx in KERNEL:
        m = rx.search(msg)
        if m:
            return kind, m.group(1)
    return None


def whole(dev: str) -> str:
    """nvme0n1p1 → nvme0, sda1 → sda: one disk is one name."""
    m = re.match(r"(nvme\d+|sd[a-z]+)", dev)
    return m.group(1) if m else dev


def message(kind: str, name: str, count: int, line: str) -> dict:
    """The disk.kernel event."""
    times = f" ({count} times)" if count > 1 else ""
    return {"kind": kind, "disk": name, "count": count, "line": line[:300], "text": f"{name}: {SAYS[kind]}{times}"}


def expected(fstab: str) -> list[dict]:
    """The local filesystems that must be mounted: not the network's, not those mounted on demand, not a stick that may be
    unplugged (those have x-systemd.device-timeout in this fstab)."""
    out = []
    for line in fstab.splitlines():
        f = line.split()
        if len(f) < 4 or f[0].startswith("#"):
            continue
        opts = f[3].split(",")
        if f[2] in REMOTE or f[2] == "swap" or not f[1].startswith("/") or f[2] == "tmpfs":
            continue
        if {"noauto", "_netdev", "x-systemd.automount"} & set(opts) or any(o.startswith("x-systemd.device-timeout") for o in opts):
            continue
        out.append({"mount": f[1], "source": f[0], "type": f[2], "ro": "ro" in opts})
    return out


def mounts(want: list[dict], proc: str) -> dict[str, str]:
    """{mount: "missing" | "readonly"} of the expected ones, against /proc/self/mounts."""
    now = {}
    for line in proc.splitlines():
        f = line.split()
        if len(f) >= 4:
            now[f[1]] = f[3].split(",")          # the last one mounted there is the one seen
    bad = {}
    for w in want:
        if w["mount"] not in now:
            bad[w["mount"]] = "missing"
        elif "ro" in now[w["mount"]] and not w["ro"]:
            bad[w["mount"]] = "readonly"
    return bad


def changes(bad: dict[str, str], st: dict) -> list[tuple[str, str]]:
    """[(event, mount)] since the last look; `st` is {mount: [state, looks]}. A state counts at its second look in a row: a
    mount in progress, or one being remounted, is not a problem."""
    out = []
    for mount in sorted(set(bad) | set(st)):
        state, (old, looks) = bad.get(mount), st.get(mount, ["", 0])
        if state is None:
            del st[mount]
            if looks >= 2:
                out.append(("mount.back", mount))
        elif state != old:
            st[mount] = [state, 1]
        else:
            st[mount] = [state, looks + 1]
            if looks == 1:
                out.append((f"mount.{state}", mount))
    return out


# ---------------------------------------------------------------- this machine

def usb(dev: str) -> bool:
    """A stick: pulled out while in use it gives I/O errors that say nothing of its health."""
    p = Path("/sys/class/block") / dev
    return dev.startswith("sd") and (not p.exists() or "/usb" in str(p.resolve()))


def name(dev: str) -> str:
    """What a person calls it: "WD_BLACK SN770 1TB (nvme0)", "btrfs arch" for the encrypted one."""
    try:
        if ":" in dev:
            ctrl = next(Path(f"/sys/bus/pci/devices/{dev}/nvme").glob("nvme*"))
            return f"{(ctrl / 'model').read_text().strip()} ({ctrl.name})"
        if dev.startswith("dm-"):
            return (Path("/sys/block") / dev / "dm/name").read_text().strip()
        disk = whole(dev)
        model = Path(f"/sys/class/nvme/{disk}/model") if disk.startswith("nvme") else Path(f"/sys/block/{disk}/device/model")
        return f"{model.read_text().strip()} ({disk})"
    except (OSError, StopIteration):          # it is gone
        return dev


def device(source: str) -> Path:
    for tag, folder in (("UUID=", "by-uuid"), ("LABEL=", "by-label"), ("PARTUUID=", "by-partuuid"), ("PARTLABEL=", "by-partlabel")):
        if source.startswith(tag):
            return Path("/dev/disk") / folder / source[len(tag):].strip('"')
    return Path(source)


def why(want: dict) -> str:
    """absent, dirty or failed: why a mount is missing."""
    dev = device(want["source"])
    if not dev.exists():
        return "absent"
    if want["type"].startswith("ntfs"):
        try:
            r = subprocess.run(["journalctl", "-k", "-b", "-q", "--no-pager", "-o", "cat", "-n", "1", "-g", "volume is dirty"],
                               capture_output=True, text=True, timeout=10)
            if f"({dev.resolve().name})" in r.stdout:
                return "dirty"
        except (OSError, subprocess.TimeoutExpired):
            pass
    return "failed"


def look() -> tuple[list[dict], dict[str, str]]:
    want = expected(Path("/etc/fstab").read_text())
    return want, mounts(want, Path("/proc/self/mounts").read_text())


def describe(event: str, want: dict) -> dict:
    """The data of a mount.* event."""
    m = want["mount"]
    d = {"mount": m, "reason": "", "repair": "no"}
    if event == "mount.back":
        return d | {"text": f"{m} is mounted and writable again"}
    if event == "mount.readonly":
        return d | {"text": f"{m} is read-only: nothing is being saved there"}
    d["reason"] = why(want)
    if m == GAMES and d["reason"] != "absent" and REPAIR.exists():
        d["repair"] = "yes"
    return d | {"text": {
        "absent": f"{m} is not mounted: its disk was not found",
        "dirty": f"{m} is not mounted: it was not closed properly the last time (a power cut or a forced shutdown)",
        "failed": f"{m} is not mounted: the system could not open it"}[d["reason"]]}


def problems() -> list[str]:
    want, bad = look()
    return [describe(f"mount.{bad[w['mount']]}", w)["text"] for w in want if w["mount"] in bad]


if __name__ == "__main__":
    found = problems()
    print(json.dumps(found, ensure_ascii=False) if "--json" in sys.argv else "\n".join(found) or "every disk is mounted and writable")
    sys.exit(1 if found else 0)
