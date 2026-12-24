#!/usr/bin/env python3
"""The old combat logs made small: the same lines take some seventeen times less, so the history stays and the disk does not fill.

    wow_archive.py pack              packs the logs nobody wrote to for three days, one JSON line about it
    wow_archive.py unpack NAME       a packed one back as the text it was, in Logs/Archive (for an upload to Warcraft Logs)
    wow_archive.py list              every log, as JSON

A log is only removed after its packed copy was read back and is the same, byte for byte. The newest is never touched: the
game may be writing it. They go to Logs/Archive; what is packed is never deleted, a text
unpacked there goes away after three days. Tests in agent/tests/test_wow_archive.py.
"""
from __future__ import annotations

import hashlib
import json
import os
import shutil
import sys
import time
from compression import zstd
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))       # python3 -I leaves it out
import wow  # noqa: E402
import wow_cores  # noqa: E402

DAYS = 3                                        # as a text for this long: that is when it is uploaded
LEVEL = 10
BLOCK = 1 << 20


def ripe(logs: list[tuple[str, float]], now: float, days: float = DAYS) -> list[str]:
    """[(name, last written)]: the ones to pack, never the newest. Pure."""
    newest = max((at for _, at in logs), default=0)
    return [name for name, at in logs if at < newest and now - at > days * 86400]


def digest(file) -> str:
    h = hashlib.sha256()
    while block := file.read(BLOCK):
        h.update(block)
    return h.hexdigest()


def pack(log: Path, folder: Path) -> tuple[int, int]:
    """(size before, size after). Any doubt raises and leaves the log where it is."""
    folder.mkdir(exist_ok=True)
    was = log.stat()
    out, tmp = folder / (log.name + ".zst"), folder / f"{log.name}.{os.getpid()}.tmp"
    try:
        h = hashlib.sha256()
        with open(log, "rb") as a, open(tmp, "wb") as raw:
            with zstd.open(raw, "wb", level=LEVEL) as b:
                while block := a.read(BLOCK):
                    h.update(block)
                    b.write(block)
            raw.flush()
            os.fsync(raw.fileno())
        with zstd.open(tmp, "rb") as back:
            if digest(back) != h.hexdigest():
                raise OSError(f"the packed copy of {log.name} is not the same")
        now = log.stat()
        if (now.st_size, now.st_mtime_ns) != (was.st_size, was.st_mtime_ns):
            raise OSError(f"{log.name} was written to meanwhile")
        os.utime(tmp, ns=(was.st_atime_ns, was.st_mtime_ns))
        tmp.replace(out)
    finally:
        tmp.unlink(missing_ok=True)
    log.unlink()
    return was.st_size, out.stat().st_size


def unpack(name: str, logs: Path) -> Path:
    name = Path(name).name.removesuffix(".zst")
    packed, out = logs / "Archive" / (name + ".zst"), logs / "Archive" / name       # not among the game's: it would be the newest
    if out.exists():
        return out
    tmp = out.with_name(f"{name}.{os.getpid()}.tmp")
    try:
        with zstd.open(packed, "rb") as a, open(tmp, "wb") as b:
            shutil.copyfileobj(a, b, BLOCK)
        tmp.replace(out)
    finally:
        tmp.unlink(missing_ok=True)
    return out


def tidy(folder: Path, now: float):
    """The texts unpacked days ago, whose packed copy is right there."""
    for f in folder.glob("WoWCombatLog*.txt"):
        if now - f.stat().st_mtime > DAYS * 86400 and f.with_name(f.name + ".zst").exists():
            f.unlink()


def found(logs: Path) -> list[dict]:
    out = [{"name": f.name.removesuffix(".zst"), "packed": f.suffix == ".zst", "size": f.stat().st_size, "at": int(f.stat().st_mtime)}
           for f in [*logs.glob("WoWCombatLog*.txt"), *(logs / "Archive").glob("WoWCombatLog*.txt.zst")]]
    return sorted(out, key=lambda x: x["at"])


def main(argv: list[str]) -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    logs = Path(wow.LOGS)
    if argv == ["pack"]:
        wow_cores.step_aside()
        before = after = count = 0
        errors = []
        for name in ripe([(f.name, f.stat().st_mtime) for f in logs.glob("WoWCombatLog*.txt")], time.time()):
            try:
                a, b = pack(logs / name, logs / "Archive")
                before, after, count = before + a, after + b, count + 1
            except OSError as e:
                errors.append(str(e))
        tidy(logs / "Archive", time.time())
        print(json.dumps({"ok": not errors, "count": count, "before": before, "after": after, "error": "; ".join(errors)}, ensure_ascii=False))
        return 1 if errors else 0
    if argv == ["list"]:
        print(json.dumps({"ok": True, "logs": found(logs)}, ensure_ascii=False))
        return 0
    if len(argv) == 2 and argv[0] == "unpack":
        try:
            print(json.dumps({"ok": True, "file": str(unpack(argv[1], logs))}, ensure_ascii=False))
            return 0
        except (OSError, zstd.ZstdError) as e:
            print(json.dumps({"ok": False, "error": f"cannot unpack it: {e}"}, ensure_ascii=False))
            return 1
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
