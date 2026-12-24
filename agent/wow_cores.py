"""Where a helper runs while the game plays: at a low priority, on the cores without the big cache (an X3D's other half),
which the game has the least use for. A processor with one cache for all, or a system that does not say, keeps every core."""
from __future__ import annotations

import os
import re
import sys
from pathlib import Path

RELATION_CACHE = 2
BELOW_NORMAL = 0x4000


def spare(caches: list[tuple[int, set[int]]]) -> set[int]:
    """[(size, its cores)] of the last level: the cores of the smaller ones; none when all are the same. Pure."""
    sizes = {size for size, _ in caches}
    return set().union(*(cores for size, cores in caches if size < max(sizes))) if len(sizes) > 1 else set()


def linux(root: Path = Path("/sys/devices/system/cpu")) -> list[tuple[int, set[int]]]:
    out: dict[int, set[int]] = {}
    for c in root.glob("cpu[0-9]*/cache/index3/size"):
        out.setdefault(int(re.sub(r"\D", "", c.read_text())), set()).add(int(re.sub(r"\D", "", c.parts[-4])))
    return list(out.items())


def read_windows(raw: bytes) -> list[tuple[int, set[int]]]:
    """GetLogicalProcessorInformationEx's records: the third level caches of the first group of cores. Pure."""
    out, at = [], 0
    while at + 8 <= len(raw):
        relation, size = int.from_bytes(raw[at:at + 4], "little"), int.from_bytes(raw[at + 4:at + 8], "little")
        if size < 8:
            break
        r = raw[at + 8:at + size]                   # Level, Associativity, LineSize, CacheSize, Type, Reserved[18], GroupCount, {Mask, Group}
        if relation == RELATION_CACHE and len(r) >= 42 and r[0] == 3 and int.from_bytes(r[40:42], "little") == 0:
            mask = int.from_bytes(r[32:40], "little")
            out.append((int.from_bytes(r[4:8], "little"), {i for i in range(64) if mask >> i & 1}))
        at += size
    return out


def windows() -> list[tuple[int, set[int]]]:
    import ctypes
    from ctypes import wintypes
    call = ctypes.WinDLL("kernel32", use_last_error=True).GetLogicalProcessorInformationEx
    call.argtypes = [ctypes.c_int, ctypes.c_void_p, ctypes.POINTER(wintypes.DWORD)]
    size = wintypes.DWORD(0)
    call(RELATION_CACHE, None, ctypes.byref(size))
    raw = ctypes.create_string_buffer(size.value)
    return read_windows(raw.raw) if call(RELATION_CACHE, raw, ctypes.byref(size)) else []


def step_aside() -> set[int]:
    """This process from now on; the cores it keeps to (none: all of them)."""
    try:
        if sys.platform == "win32":
            import ctypes
            kernel = ctypes.WinDLL("kernel32", use_last_error=True)
            kernel.GetCurrentProcess.restype = ctypes.c_void_p
            kernel.SetPriorityClass.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
            kernel.SetProcessAffinityMask.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
            me, cores = kernel.GetCurrentProcess(), spare(windows())
            kernel.SetPriorityClass(me, BELOW_NORMAL)
            if cores and not kernel.SetProcessAffinityMask(me, sum(1 << c for c in cores)):
                return set()
            return cores
        os.nice(10)
        cores = spare(linux())
        if cores:
            os.sched_setaffinity(0, cores)
        return cores
    except (OSError, AttributeError, ValueError):
        return set()
