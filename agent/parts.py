#!/usr/bin/env python3
"""agent/parts.py: a card or a chip of this machine that is no longer there.

    python3 agent/parts.py     what is on PCIe now, as barch-events counts it

The Wi-Fi card was gone from the bus for three days before anyone saw it (2026-12-26): the kernel says nothing of what
it does not find. barch-events remembers what the machine has and says it when something is missing, once in each boot.
Addresses change when a card goes, so they are counted by their ids. `changes()` is pure (agent/tests/test_parts.py).
"""
from __future__ import annotations

from collections import Counter
from pathlib import Path

PCI = Path("/sys/bus/pci/devices")
FORGET_DAYS = 14          # taken out on purpose: said for so long, then it is no longer one of the machine's
KINDS = {"01": "disk", "02": "network", "03": "graphics", "04": "sound", "0c": "USB or bus", "0d": "wireless"}


def present(root: Path = PCI) -> Counter:
    """{"17cb:1107 0280": 1}: every device but the bridges and what is inside the processor and the chipset (no kind of KINDS)."""
    out: Counter = Counter()
    for d in root.iterdir():
        try:
            cls, vendor, device = ((d / f).read_text().strip()[2:] for f in ("class", "vendor", "device"))
        except OSError:          # it went away between the two
            continue
        if cls[:2] in KINDS:
            out[f"{vendor}:{device} {cls[:4]}"] += 1
    return out


def name(key: str) -> str:
    """Its name by the list of ids of the system, which knows it with or without the card there."""
    ids, cls = key.split()
    vendor, device = ids.split(":")
    said = ""
    try:
        for line in Path("/usr/share/hwdata/pci.ids").read_text(errors="replace").splitlines():
            if line.startswith(vendor + "  "):
                said = line[6:].split(",")[0].strip()
            elif said and line.startswith("\t" + device + "  "):
                return f"{said} {line[7:].strip()}"
            elif said and line[:1] not in ("\t", "#", ""):
                break
    except OSError:
        pass
    return (said + " " + ids).strip()


def is_wifi(key: str) -> bool:
    return key.split()[1] in ("0280", "0d11", "0d20", "0d21")


def changes(now: Counter, state: dict, boot: str, ts: float) -> list[tuple[str, dict]]:
    """part.missing and part.back. `state` keeps {key: {n, seen, said}}: how many there were, when they were last all
    there, and the boot in which their absence was already said."""
    out = []
    known = state.setdefault("parts", {})
    for key, n in now.items():
        old = known.setdefault(key, {"n": n, "seen": ts, "said": ""})
        if n >= old["n"]:
            if old["said"]:
                out.append(("part.back", {"id": key.split()[0], "wifi": "yes" if is_wifi(key) else "no"}))
            old.update(n=n, seen=ts, said="")
    for key in list(known):
        old = known[key]
        if now.get(key, 0) >= old["n"]:
            continue
        if ts - old["seen"] > FORGET_DAYS * 86400:
            if key in now:
                old.update(n=now[key], seen=ts, said="")
            else:
                del known[key]
        elif old["said"] != boot:
            old["said"] = boot
            out.append(("part.missing", {"id": key.split()[0], "wifi": "yes" if is_wifi(key) else "no",
                                         "kind": KINDS[key.split()[1][:2]], "days": int((ts - old["seen"]) / 86400)}))
    return out


def boot_id() -> str:
    return Path("/proc/sys/kernel/random/boot_id").read_text().strip()


if __name__ == "__main__":
    try:
        for k, c in sorted(present().items()):
            print(k, f"x{c}" if c > 1 else "  ", name(k))
    except BrokenPipeError:
        pass
