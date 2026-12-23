"""Where World of Warcraft is on this machine. The games' disk is the same on both systems of the dual boot: /games
here, a drive letter on Windows, where the installer's registry key is asked first."""
from __future__ import annotations

import os
import sys
from pathlib import Path

ON_DISK = "Battle.net/World of Warcraft/_retail_"          # from the root of the games' disk
KEY = r"SOFTWARE\WOW6432Node\Blizzard Entertainment\World of Warcraft"


def candidates(env, windows: bool, registry: str = "", drives=()) -> list[str]:
    """Every place to look at, the surest first. Pure."""
    asked = env.get("BARCH_WOW_DIR")
    if asked:
        return [asked]
    if not windows:
        return ["/games/" + ON_DISK]
    found = []
    if registry:                                           # the game's folder, or its _retail_
        at = registry.replace("\\", "/").rstrip("/")
        found.append(at if at.lower().endswith("/_retail_") else at + "/_retail_")
    for drive in drives:
        root = drive.replace("\\", "/").rstrip("/") + "/"
        found += [root + ON_DISK, root + "World of Warcraft/_retail_", root + "Program Files (x86)/World of Warcraft/_retail_"]
    return found


def registered() -> str:
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, KEY) as k:
            return str(winreg.QueryValueEx(k, "InstallPath")[0])
    except (ImportError, OSError):
        return ""


def fixed_drives() -> list[str]:
    """Local disks only: a network drive that is off takes long to answer."""
    try:
        import ctypes
        kernel = ctypes.windll.kernel32
        return [f"{c}:/" for c in "CDEFGHIJKLMNOPQRSTUVWXYZ" if kernel.GetDriveTypeW(f"{c}:\\") == 3]
    except (ImportError, AttributeError):
        return []


def game_dir() -> str:
    windows = sys.platform == "win32"
    places = candidates(os.environ, windows, registered() if windows else "", fixed_drives() if windows else ())
    return next((p for p in places if Path(p).is_dir()), places[0] if places else "")
